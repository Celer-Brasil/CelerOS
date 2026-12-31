#!/usr/bin/env python3
"""Ferramenta de publicacao no CelerOS Hub (os.celer.tec.br).

Subcomandos:
  publish      <pasta> [pasta...]      valida e publica pacotes (app.json+main.js[+icon.png],
                                       ou app.json+main.clrn: jogo APP1 nativo)
  publish-dep  <arquivo.js>            publica dependencia JS no repo do hub
                                       (nome = arquivo; versao lida do modulo)
  list                               lista o catalogo do hub e compara com o repo
  delete       <packageName>           remove um app do hub
  whoami                              confere o token/escopo

Autenticacao: CELER_HUB_TOKEN no ambiente (veja CelerOS-Server/env/env.sh).
Hub: --hub ou CELER_HUB (padrao https://os.celer.tec.br).

Exemplos:
  source ../CelerOS-Server/env/env.sh
  python3 tools/celerhub.py publish data/apps/Terminal open_apps/apps/2048
  python3 tools/celerhub.py publish-dep tools/sdk/engine/celeros.engine.js --min-api 28
  python3 tools/celerhub.py list
  python3 tools/celerhub.py delete celeros.minhaapp --yes
"""

import argparse
import hashlib
import json
import os
import re
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path
from urllib import error, request


def _read_api_level():
    # API level maximo que os devices entendem — fonte unica: main/CMakeLists.txt
    cmake = Path(__file__).resolve().parent.parent / "main" / "CMakeLists.txt"
    m = re.search(r"CELEROS_API_LEVEL=(\d+)", cmake.read_text(encoding="utf-8"))
    if not m:
        die(f"{cmake}: CELEROS_API_LEVEL nao encontrado")
    return int(m.group(1))


MAX_API_LEVEL = _read_api_level()
# Teto do hub (download streaming via Net.download, sem limite de 32KB).
# Acima de STREAM_SAFE o app precisa declarar api >= 6: firmwares antigos
# instalavam via Net.get, que trunca o corpo em 32KB.
# Teto em 2 niveis: sem PSRAM o main.js inteiro (mais o heap Duktape e os
# temporarios do compile) tem que caber na RAM interna — medido na CYD
# (ENGINE_NOTES rodada 4): 61KB cru (52KB enxuto) roda, 82KB cru nao
# compila. A migracao C++->JS da rodada 2 liberou ~20KB na CYD, entao o
# teto passou de 48KB para 64KB (2026-10-28) — apps perto do teto devem
# ser validados no aparelho.
# Declarando
# "psram" em requires o app sobe para MAX_MAIN_JS_PSRAM: as placas S3
# com PSRAM (smartdisplay, dog, watch) compilam sem limite runtime
# (dukHeapBudgetOk passa direto; o fonte cru vai num bloco so de PSRAM
# no launch, ~6-7MB contiguos livres). 1MB = 1/8 da PSRAM: cabe com
# folga — o preco de um app que use isso e a abertura (compile linear,
# ~12x o maior app de 2026-10) e ~30% da littlefs de 3,5MB do
# SmartDisplay. O teto e permissivo, nao um alvo.
MAX_MAIN_JS = 64 * 1024
# Espelha o SERVIDOR (CelerOS-Server stacks/.celeros-hub/api/app.py, hub
# 0.9.0+): 1MB com requires psram. Os dois sobem juntos — com o cliente em
# 1MB e o hub em 128KB o --dry passava e o upload voltava 413 (Detona 0.6.0,
# 2026-10-09). O publish manda os .js enxutos (jsstrip): a soma conta o que
# o aparelho compila de fato.
MAX_MAIN_JS_PSRAM = 1024 * 1024
STREAM_SAFE_MAIN_JS = 30 * 1024
VALID_REQUIRES = ("psram", "native")
# Pacote multi-arquivo (modulos .js + assets): flat, sem subpastas; mesmas
# regras do servidor (CelerOS-Server app.py). O hub computa o campo gerenciado
# "files" {nome: {size, md5}} no publish — nunca setar a mao. Modulos contam
# na SOMA do teto de compile; assets (nao-.js) tem tetos proprios.
# .sh = install.sh do Installer (API 42): roda 1x por versao no sh restrito.
# .clrn = modulo APP1 (API 70): jogo Godot compilado pelo GDNC, sem Duktape.
ASSET_EXTS = (".js", ".png", ".wav", ".qoa", ".json", ".bin", ".sh", ".clrn")
CLRN_MAGIC = b"CLRN"
CLRN_APP_V1 = 0x31505041  # marca no offset 112 de um modulo APP1 (celer_app.h)
# \Z e nao $: "$" casa antes de um \n final — "1.0.0\n" passaria como
# versao valida e "x\n.png" como nome de asset (app.json/hostil com
# nome armado no meio do publish)
FILE_NAME_RE = re.compile(r"^[A-Za-z0-9._-]{1,64}\Z")
MAX_ASSET_FILE = 128 * 1024
MAX_ASSETS_TOTAL = 256 * 1024
MAX_EXTRA_FILES = 16
# CLRN fora do total de assets. O teto soma os arquivos completos
# (cabecalhos e relocs inclusos). So o pacote exclusivo RV32 da S31
# com native e psram recebe o teto maior, como no hub 0.15.16.
MAX_NATIVE_TOTAL = 512 * 1024
S31_NATIVE_TOTAL = 12 * 1024 * 1024
MAX_NATIVE_SPAN = 4 * 1024 * 1024  # imagem + BSS por modulo (JsNative.cpp)
REQUIRED = ("name", "packageName", "version", "author", "description")
PKG_RE = re.compile(r"^[a-z0-9]+(\.[a-z0-9]+)+\Z")
VER_RE = re.compile(r"^\d+\.\d+\.\d+\Z")
# Dependencias compartilhadas (mesmas regras do servidor): nome com ponto
# tipo celeros.engine, range "^x.y.z" (major) ou versao exata.
DEP_NAME_RE = re.compile(r"^[a-z0-9]+(\.[a-z0-9-]+)+\Z")
DEP_RANGE_RE = re.compile(r"^\^?\d+\.\d+\.\d+\Z")
MAX_APP_DEPS = 8


def vtuple(v):
    return tuple(int(p) for p in v.split("."))


def read_dep_version(text, origin="modulo"):
    """Versao semver declarada no modulo (`var X = { version: 'x.y.z' }` ou
    atribuicao `E.version = 'x.y.z'` no shim de compatibilidade). Aceita
    aspas simples OU dupla; versoes DISTINTAS no mesmo arquivo sao
    ambiguidade — antes a primeira `version: '...'` vencia calada e o
    publish subia a versao errada."""
    found = re.findall(r"version\s*[:=]\s*(['\"])(\d+\.\d+\.\d+)\1", text)
    if not found:
        die(f"{origin}: sem `version: 'x.y.z'` declarado (ou use --version)")
    vers = sorted({v for _, v in found}, key=vtuple)
    if len(vers) > 1:
        die(f"{origin}: versoes distintas no arquivo ({', '.join(vers)}) — "
            f"deixe so a do objeto exportado")
    return vers[0]


def local_engine_deps(engine_dir=None):
    """({nome: (versao, Path)}, [Path sem versao]) de cada tools/sdk/engine/
    *.js — a arvore local canonica das deps compartilhadas. Modulo sem
    `version:` (WIP em construcao) NAO mata o deps-status: entra na segunda
    lista e o chamador mostra como nota — morrer aqui escondia o drift das
    outras deps atras de um arquivo pela metade."""
    d = Path(engine_dir) if engine_dir else \
        Path(__file__).resolve().parent / "sdk" / "engine"
    out, sem_versao = {}, []
    for f in sorted(d.glob("*.js")):
        try:
            ver = read_dep_version(f.read_text(encoding="utf-8"), f.name)
        except SystemExit:
            sem_versao.append(f)
            continue
        out[f.stem] = (ver, f)
    return out, sem_versao


def deps_status_report(local, hub, divergent=None):
    """Drift repo x hub, logica pura (testavel): devolve (linhas, drift).
    `local` = {nome: versao}; `hub` = {nome: {versao: meta}} do indice
    /store/deps.json; `divergent` = nomes com mesma versao no hub mas
    conteudo diferente — set (divergencia REAL: edicao sem bump) ou dict
    {nome: "wip"|"real"} (o cmd_deps_status tria pelo HEAD: quando o HEAD
    bate com o hub, a diferenca e WIP nao commitado na arvore e o remendio
    e COMMITAR — --force substituiria o hub pelo WIP).
    Vereditos: REPO NAO PUBLICADO (a versao do repo nunca foi ao hub — o
    resolve do install segue servindo a antiga), REPO ATRASADO, CONTEUDO
    DIVERGE (edicao sem bump; so --force cobre), WIP NAO COMMITADO, ok."""
    div = dict(divergent) if isinstance(divergent, dict) \
        else {n: "real" for n in (divergent or set())}
    linhas, drift = [], 0
    for name in sorted(local):
        lv = local[name]
        versions = hub.get(name) or {}
        if not versions:
            linhas.append(f"{name:22} {lv:8} {'-':8} NAO PUBLICADA no hub")
            drift += 1
            continue
        hv = max(versions, key=vtuple)
        if vtuple(lv) > vtuple(hv):
            linhas.append(f"{name:22} {lv:8} {hv:8} REPO NAO PUBLICADO "
                          f"(hub serve a {hv}): publish-dep {name}.js")
            drift += 1
        elif vtuple(lv) < vtuple(hv):
            linhas.append(f"{name:22} {lv:8} {hv:8} REPO ATRASADO (hub na frente)")
            drift += 1
        elif name in div:
            if div[name] == "wip":
                linhas.append(f"{name:22} {lv:8} {hv:8} WIP NAO COMMITADO em "
                              f"arvore (o HEAD bate com o hub {hv}): commite — "
                              "NAO use --force (substituiria o hub pelo WIP)")
            else:
                linhas.append(f"{name:22} {lv:8} {hv:8} CONTEUDO DIVERGE na mesma "
                              f"versao (edicao sem bump): publish-dep --force")
            drift += 1
        else:
            linhas.append(f"{name:22} {lv:8} {hv:8} ok")
    for name in sorted(set(hub) - set(local)):
        linhas.append(f"{name:22} {'-':8} {max(hub[name], key=vtuple):8} "
                      f"sem fonte local em tools/sdk/engine")
    return linhas, drift


def range_satisfies(rng, version):
    """'^x.y.z' = mesma major, >= base; sem '^' = exata."""
    if not DEP_RANGE_RE.match(rng) or not VER_RE.match(version):
        return False
    if not rng.startswith("^"):
        return rng == version
    b, v = vtuple(rng[1:]), vtuple(version)
    return v[0] == b[0] and v >= b


def _passada_fecho(sementes, hub_deps):
    """Uma passada do fecho: BFS semeando {nome: [ranges]}, re-escolhendo o
    pick a cada visita e enfileirando as arestas do pick corrente. Devolve
    (wanted, picks); die() se algo nao satisfaz. O re-pick por visita e o
    que garante "maior satisfazendo todos os caminhos" dentro da passada."""
    wanted, seen, queue = {}, set(), list(sementes.items())
    while queue:
        n, rs = queue.pop(0)
        novo = [r for r in rs if (n, r) not in seen]
        if not novo:
            continue
        for r in novo:
            seen.add((n, r))
        wanted.setdefault(n, []).extend(novo)
        versions = hub_deps.get(n) or {}
        ok = [v for v in versions
              if all(range_satisfies(r, v) for r in wanted[n])]
        if not ok:
            die(f"dep '{n}' sem versao que satisfaca {' / '.join(wanted[n])} no hub")
        for d, rr in (versions[max(ok, key=vtuple)].get("deps") or {}).items():
            queue.append((str(d), [str(rr)]))
    picks = {}
    for n, rs in wanted.items():
        versions = hub_deps.get(n) or {}
        ok = [v for v in versions if all(range_satisfies(r, v) for r in rs)]
        if not ok:
            die(f"dep '{n}' sem versao que satisfaca {' / '.join(rs)} no hub")
        picks[n] = max(ok, key=vtuple)
    return wanted, picks


def resolve_dep_ranges(app_deps, hub_deps):
    """nome -> versao resolvida (maior satisfazendo TODOS os ranges que
    chegam ao nome, diretos ou transitivos). die() se algo nao resolve ou
    o fecho nao converge.

    E um ponto fixo, nao um BFS unico: no meio do caminho um range que
    chega depois pode SUBIR o pick de um nome, e as arestas coletadas do
    pick velho vazavam no grafo — sobrava pino de versao que o pick final
    nem usa e FALTAVA aresta que so o pick novo traz (modulo nunca baixado,
    require quebra em runtime). Converge repetindo a passada com diretas +
    arestas dos picks finais, ate os ranges que cada pick exige serem
    EXATAMENTE os que o limitaram (pino de pick vencido nao fica para
    tras). 32 passadas e teto de seguranca; grafos reais convergem em 2."""
    direct = {str(n): str(r) for n, r in app_deps.items()}
    sementes = {n: [r] for n, r in direct.items()}
    for _ in range(32):
        wanted, picks = _passada_fecho(sementes, hub_deps)
        exigidas, prox = {}, {}
        for n, v in picks.items():
            for d, rr in (hub_deps.get(n, {}).get(v, {}).get("deps") or {}).items():
                exigidas.setdefault(str(d), set()).add(str(rr))
                prox.setdefault(str(d), []).append(str(rr))
        exato = True
        for n in set(wanted) | set(exigidas):
            base = set(exigidas.get(n, set()))
            if n in direct:
                base.add(direct[n])
            if sorted(wanted.get(n, [])) != sorted(base):
                exato = False
                break
        if exato:
            return picks
        sementes = {n: list(rs) for n, rs in prox.items()}
        for n, r in direct.items():
            sementes.setdefault(n, [])
            if r not in sementes[n]:
                sementes[n].append(r)
    die("fecho de deps nao convergiu (ranges em briga entre versoes do grafo)")


def die(msg, code=1):
    print(f"erro: {msg}", file=sys.stderr)
    sys.exit(code)


def hub_url(args):
    return (args.hub or os.environ.get("CELER_HUB") or "https://os.celer.tec.br").rstrip("/")


def token_or_die(args):
    tok = args.token or os.environ.get("CELER_HUB_TOKEN") or ""
    if not tok:
        die("sem token: export CELER_HUB_TOKEN=... (CelerOS-Server/env/env.sh)")
    return tok


def user_token(args):
    """Token se houver (sem morrer): leituras que mudam com credencial, como
    o catalogo (app privado aparece so com token do tenant)."""
    return args.token or os.environ.get("CELER_HUB_TOKEN") or ""


def deps_index(args, tok=""):
    """Indice /store/deps.json do hub. Com token as deps PRIVADAS do tenant
    entram (mesmo contrato do catalogo /store/all.json) — sem ele o publish
    de app que usa dep privada morria em "sem versao que satisfaca", o
    pre-flight de anti-downgrade do publish-dep pulava calado (o hub
    recusava la com 409 sem mensagem) e o deps-status cravava "NAO
    PUBLICADA" em dep publicada. Token recusado cai para o indice anonimo:
    e conveniencia (o hub reforca no upload) e nao pode derrubar o comando."""
    if tok:
        try:
            _, idx = http("GET", f"{hub_url(args)}/store/deps.json", token=tok)
            return idx
        except SystemExit:
            print("aviso: indice de deps com token recusado; seguindo anonimo "
                  "(deps privadas ficam de fora)", file=sys.stderr)
    _, idx = http("GET", f"{hub_url(args)}/store/deps.json")
    return idx


def http(method, url, token=None, data=None, headers=None, timeout=30):
    req = request.Request(url, data=data, method=method)
    if token:
        req.add_header("Authorization", f"Bearer {token}")
    # Cloudflare na frente do hub bloqueia o UA default do urllib (erro 1010)
    req.add_header("User-Agent", "celeroshub-cli/1.0 (celeros tools)")
    for k, v in (headers or {}).items():
        req.add_header(k, v)
    try:
        with request.urlopen(req, timeout=timeout) as resp:
            body = resp.read().decode()
            try:
                return resp.status, json.loads(body)
            except ValueError:
                return resp.status, body
    except error.HTTPError as e:
        detail = e.read().decode(errors="replace")
        try:
            detail = json.loads(detail)
        except ValueError:
            pass
        die(f"servidor recusou ({e.code}): {detail}")
    except error.URLError as e:
        die(f"falha de rede: {e.reason}")


# --------------------------------------------------------------- validacao -
def strip_js(path: Path, code: bytes | None = None, reserved=None, legacy=False,
             modulo=None) -> bytes:
    """Fonte enxuto do jeito que o aparelho compila (tools/sdk/lib/jsstrip.js).
    Sem comentarios/indentacao e, agora, MINIFICADO (jsmin: mangle de locais +
    espacamento minimo, quebras de linha preservadas — a linha do erro no
    device continua batendo com o repo). O strip do firmware e idempotente
    nessa saida, entao o custo que o hub mede e o custo real de compile.
    `code`: enxuta ESSES bytes (arquivo temporario) em vez de reler `path`.
    `reserved`: nomes globais que OUTROS .js do pacote leem — a entrada nao
    pode renomear esses (o topo dela e o escopo global do app).
    Modulos sao embrulhados pelo loader em function(module,exports,require):
    o topo deles e local e pode manglar. `modulo`: None = pelo nome
    (arquivo != main.js); o publish passa False para uma entrada com outro
    nome e True para os modulos."""
    tool = Path(__file__).resolve().parent / "sdk" / "lib" / "jsstrip.js"
    alvo = path
    td = None
    if code is not None:
        td = tempfile.TemporaryDirectory()
        alvo = Path(td.name) / path.name
        alvo.write_bytes(code)
    cmd = ["node", str(tool), str(alvo)]
    if not legacy:
        cmd.append("--min")
        eh_modulo = path.name != "main.js" if modulo is None else modulo
        if eh_modulo:
            cmd.append("--top")
        if reserved:
            cmd.extend(["--reserved", ",".join(sorted(reserved))])
    try:
        out = subprocess.run(cmd, capture_output=True, timeout=60)
    except FileNotFoundError:
        die("node nao encontrado no PATH: necessario para enxugar o .js (ou --sem-strip)")
    except subprocess.TimeoutExpired:
        die(f"jsstrip demorou demais em {path.name} (60s): node travado?")
    finally:
        if td is not None:
            td.cleanup()
    # entrada nao-vazia que enxuta para VAZIO e falha de strip (o jsstrip
    # comeu tudo): a comparacao era `bytes > 0` — TypeError exatamente no
    # caso que o check existe para pegar, em vez do die com o motivo
    enxutou_vazio = (not out.stdout and
                     (len(code) if code is not None else path.stat().st_size) > 0)
    if out.returncode != 0 or enxutou_vazio:
        die(f"jsstrip falhou em {path.name}: {out.stderr.decode('utf-8', 'replace').strip()}")
    if out.stderr:
        # aviso de fallback (jsmin recusou) nao pode virar silencio
        print(out.stderr.decode("utf-8", "replace").strip())
    return out.stdout


def free_names(paths) -> set:
    """Nomes que os .js dados LEEM sem declarar (resolvem no escopo global).
    Um main.js nao pode renomear um top-level que um irmao le por esse nome.
    Cada item de `paths` pode ser Path OU bytes (snapshot do publish: os
    nomes livres saem do MESMO conteudo que sobe, nao de uma releitura do
    disco que pode ter andado)."""
    temps = []
    files = []
    try:
        for p in paths:
            if isinstance(p, bytes):
                td = tempfile.TemporaryDirectory()
                temps.append(td)
                f = Path(td.name) / "modulo.js"
                f.write_bytes(p)
            elif p and Path(p).is_file():
                f = p
            else:
                continue
            files.append(str(f))
        if not files:
            return set()
        tool = Path(__file__).resolve().parent / "sdk" / "lib" / "jsstrip.js"
        try:
            out = subprocess.run(["node", str(tool), "--free-names"] + files,
                                 capture_output=True, timeout=60)
        except FileNotFoundError:
            return set()
    finally:
        for td in temps:
            td.cleanup()
    if out.returncode != 0:
        return set()
    try:
        return set(json.loads(out.stdout.decode("utf-8") or "[]"))
    except ValueError:
        return set()


def git_dirty_files(paths) -> list:
    """Paths com conteudo NAO commitado no repo (WIP em arvore) — exatamente
    o que um publish subiria sem nunca ter passado por commit/CI. Nasceu do
    incidente real: a engine 1.2.3 foi ao hub com 2 linhas do WIP do autor
    (salvas na arvore entre o `git status` do operador e o upload).
    IGNORADOS contam junto (--ignored=matching): arquivo do pacote que o
    .gitignore esconde nunca sera commitado — publica-lo e subir WIP
    disfarcado (o filtro de extensoes do publish nao salva ninguem sozinho).
    Fora de um repo git (ou sem git no PATH) devolve [] — o fluxo nao
    trava."""
    alvos = [Path(p).expanduser().resolve() for p in paths if p]
    if not alvos:
        return []
    try:
        probe = subprocess.run(
            ["git", "-C", str(alvos[0].parent), "rev-parse", "--show-toplevel"],
            capture_output=True, text=True, timeout=10)
    except (FileNotFoundError, subprocess.TimeoutExpired):
        return []
    if probe.returncode != 0:
        return []
    try:
        st = subprocess.run(
            ["git", "-C", probe.stdout.strip(), "status", "--porcelain",
             "--ignored=matching", "--"] + [str(p) for p in alvos],
            capture_output=True, text=True, timeout=10)
    except (FileNotFoundError, subprocess.TimeoutExpired):
        return []
    if st.returncode != 0:
        return []
    sujas = []
    for linha in st.stdout.splitlines():
        parte = linha[3:].strip() if len(linha) > 3 else ""
        if " -> " in parte:               # renomeado: o destino e o que sobe
            parte = parte.split(" -> ", 1)[1]
        parte = parte.strip('"').strip()
        if parte:
            sujas.append(parte)
    return sujas


def strip_md5s(path: Path, code: bytes | None = None, modulo=None) -> set:
    """md5 do .js nos dois modos (strip legado e minificado). O hub guarda o
    md5 do que subiu; deps publicadas antes do jsmin tem o md5 do strip
    antigo, entao a comparacao aceita os dois."""
    out = set()
    for legacy in (False, True):
        try:
            out.add(hashlib.md5(strip_js(path, code, legacy=legacy,
                                         modulo=modulo)).hexdigest())
        except SystemExit:
            raise
        except Exception:
            pass
    return out


def head_strip_md5(path: Path):
    """md5 do ENXUTO do arquivo como esta no HEAD (None se o repo/git nao
    tiver o arquivo — novo, ainda sem commit). O deps-status usa para
    distinguir divergencia REAL (HEAD != hub) de WIP nao commitado na
    arvore (HEAD == hub: o remendio certo e commitar, NAO --force)."""
    try:
        rel = subprocess.run(
            ["git", "-C", str(path.parent), "rev-parse", "--show-prefix"],
            capture_output=True, text=True, timeout=10)
        if rel.returncode != 0:
            return None
        blob = subprocess.run(
            ["git", "-C", str(path.parent), "show", f"HEAD:{rel.stdout.strip()}{path.name}"],
            capture_output=True, timeout=10)
        if blob.returncode != 0:
            return None
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td) / path.name
            tmp.write_bytes(blob.stdout)
            return strip_md5s(tmp)
    except (FileNotFoundError, subprocess.TimeoutExpired):
        return None


def run_app_lint(folder: Path):
    """Lint estatico do app (tools/app_lint): parser ES5 de verdade + checagem
    da API do firmware (funcoes, aridades, permissoes, niveis). Erros bloqueiam.
    Requer Node no PATH (mesmo do harness). Devolve avisos como strings."""
    lint = Path(__file__).resolve().parent / "app_lint" / "lint.js"
    if not lint.is_file():
        die("tools/app_lint/lint.js ausente")
    try:
        out = subprocess.run(
            ["node", str(lint), "--json", str(folder)],
            capture_output=True, text=True, timeout=120,
        )
    except FileNotFoundError:
        die("node nao encontrado no PATH: necessario para o lint do app")
    except subprocess.TimeoutExpired:
        die("lint do app demorou demais (120s)")
    if out.returncode == 2:
        die(f"lint falhou: {(out.stderr or out.stdout).strip()}")
    try:
        r = json.loads(out.stdout)
    except ValueError:
        die(f"saida inesperada do lint: {out.stdout[:200]!r}")
    diags = [d for a in r.get("apps", []) for d in a.get("diagnostics", [])]
    erros = [d for d in diags if d.get("severity") == "erro"]
    if erros:
        for d in erros:
            print(f"erro: {d['file']}:{d['line']}:{d['col']} {d['message']}", file=sys.stderr)
        die(f"{folder}: {len(erros)} erro(s) no lint — node tools/app_lint/lint.js {folder}")
    return [f"lint: {d['file']}:{d['line']} {d['message']}" for d in diags]


def entry_name(meta: dict) -> str:
    """Arquivo de entrada declarado no app.json (API 56): main.js por padrao,
    ou o modulo APP1 (.clrn) de um jogo nativo sem Duktape. A mesma regra do
    hub (_entry_name) — nome fora do padrao cai em main.js."""
    name = str(meta.get("main") or "main.js")
    return name if FILE_NAME_RE.match(name) else "main.js"


def clrn_header(b: bytes, app: bool = False) -> tuple:
    """Sanity do cabecalho CLRN, igual ao loader do device (JsNative.cpp) e ao
    hub (_clrn_header). Devolve (ok, chip, fim do BSS, rotulo do cabecalho).
    app=True exige o perfil APP1: cabecalho v2 de 128 bytes, chip S31, marca
    CELER_APP_V1 no offset 112 e uma unica entrada."""
    if len(b) < 96 or b[:4] != CLRN_MAGIC:
        return False, 0, 0, "sem a assinatura CLRN"
    u32 = lambda off: int.from_bytes(b[off:off + 4], "little")  # noqa: E731
    hsize, bsize, chip, bapi, cnt = u32(4), u32(8), u32(12), u32(16), u32(20)
    label = (f"hsize={hsize} blob={bsize} chip={chip} api={bapi} entradas={cnt}; "
             f"max api {MAX_API_LEVEL}")
    if app and (hsize != 128 or chip != 2):
        return False, chip, 0, "APP1 exige cabecalho v2 de 128 bytes e chip S31; " + label
    # ESP32-S31: globais relativos ao PC, sem .bss movel (fastSize).
    chip_ok = chip in (0, 1) or (chip == 2 and hsize == 128 and u32(76) == 0)
    if not (hsize in (96, 128) and chip_ok and bapi <= MAX_API_LEVEL and 1 <= cnt <= 8):
        return False, chip, 0, label
    if hsize == 96:
        # v1 (computacao pura): so a imagem
        if bsize != len(b) - 96:
            return False, chip, 0, "tamanho da imagem fora do cabecalho; " + label
        return True, chip, 0, ""
    # v2 (relocavel): imagem + tabela de relocs no fim do arquivo
    bss_off, bss_size, reloc_off, reloc_n = u32(56), u32(60), u32(64), u32(68)
    bss_end = bss_off + bss_size if bss_size else 0
    if not (reloc_n <= 16384 and bsize == len(b) - 128 - 4 * reloc_n
            and reloc_off == 128 + bsize and bss_off >= bsize):
        return False, chip, bss_end, "tabela de relocs fora do lugar; " + label
    if app and not (u32(112) == CLRN_APP_V1 and cnt == 1):
        return False, chip, bss_end, "sem a marca APP1 (offset 112) ou com mais de uma entrada"
    return True, chip, bss_end, ""


def package_files(folder: Path, entry: str = "main.js"):
    """Extras do pacote (modulos .js + assets), FLAT: tudo na raiz da pasta
    que passa nome/extensao e nao e dev-only ou lixo de editor. Devolve
    {nome: Path}. app.json/entrada/icon.png ficam de fora (tem tratamento
    proprio); o celerctl apps install e o app_lint excluem os mesmos nomes."""
    out = {}
    for p in sorted(folder.iterdir()):
        n = p.name
        if not p.is_file() or n in ("app.json", "icon.png", "test.js", entry):
            continue
        # artefatos do scaffold do SDK (celer.js new): dev-only
        if n in ("README.md", "jsconfig.json") or n.endswith(".d.ts"):
            continue
        if n.startswith(".") or n.endswith((".dev", ".part", ".new", "~", ".swp")):
            continue
        out[n] = p
    return out


def validate(folder: Path, strip=True, snapshot=None):
    """Confere o pacote localmente; devolve (meta, avisos, size, extras).
    Devolve erros via die. `strip`: a soma dos .js (e os tetos de
    stream-safe) contam o tamanho ENXUTO, como o publish sobe e o aparelho
    compila — o cru tem comentario/indentacao e bloqueava com mensagem
    errada ANTES do strip provar o contrario (main.js de 60KB cru que vira
    40KB enxuto morria com "acima de 64KB").
    `snapshot`: {"app.json": bytes, <entrada>: bytes} — quando dado, meta e
    teto saem DESSES bytes e nao de uma segunda leitura do disco: o publish
    valida exatamente o conteudo que vai no zip (app.json trocado no meio
    do publish nao valida uma versao e sobe outra). A entrada e o `main` do
    app.json (main.js, ou o modulo APP1 main.clrn)."""
    snap = snapshot or {}
    avisos = []
    meta_path, icon_path = folder / "app.json", folder / "icon.png"
    if not meta_path.is_file():
        die(f"{folder}: precisa conter app.json e main.js")
    meta_text = snap["app.json"].decode("utf-8") if "app.json" in snap \
        else meta_path.read_text(encoding="utf-8")
    try:
        meta = json.loads(meta_text)
    except ValueError as e:
        die(f"{folder}: app.json invalido: {e}")
    for f in REQUIRED:
        if not str(meta.get(f) or "").strip():
            die(f"{folder}: app.json sem campo obrigatorio: {f}")
    if not PKG_RE.match(meta["packageName"]):
        die(f"{folder}: packageName invalido (ex.: celeros.meuapp)")
    if not VER_RE.match(meta["version"]):
        die(f"{folder}: version deve ser semver x.y.z")
    if "files" in meta:
        die(f"{folder}: campo \"files\" e computado pelo hub: nunca setar a mao")
    try:
        api = int(meta.get("api") or 1)
    except (TypeError, ValueError):
        die(f"{folder}: api deve ser um numero inteiro no app.json "
            f"(veio {meta.get('api')!r})")
    if api > MAX_API_LEVEL:
        die(f"{folder}: api {api} > {MAX_API_LEVEL} (device nao instala)")
    # Entrada: main.js, ou o modulo APP1 declarado em "main" (API 70) — o
    # jogo nativo nao leva JS: nenhuma linha passa pelo Duktape
    entry = entry_name(meta)
    code_path = folder / entry
    if not code_path.is_file():
        die(f"{folder}: precisa conter app.json e {entry}")
    app1 = entry.endswith(".clrn")
    if app1:
        # O firmware so aceita esse nome literal (AppManifest.h: validEntryName)
        if entry != "main.clrn":
            die(f"{folder}: APP1: a entrada tem que se chamar main.clrn (veio {entry})")
        if api < 70:
            die(f"{folder}: APP1 ({entry}) exige api >= 70 no app.json")
        if "main.js" in snap or (folder / "main.js").is_file():
            die(f"{folder}: APP1 com {entry} nao leva main.js")
    main_src = ""
    if not app1:
        main_src = snap[entry].decode("utf-8", "replace") if entry in snap \
            else code_path.read_text(encoding="utf-8", errors="replace")
    if api == 5 and "keypad" not in main_src:
        avisos.append("declara api 5 mas nao usa keypad*")

    # Lint estatico (ES5 real + API do firmware): erros bloqueiam o publish
    avisos.extend(run_app_lint(folder))

    # Requisitos de hardware declarados (o app_lint e o servidor validam os
    # mesmos valores; a loja usa o campo p/ badge "Requer PSRAM" + bloqueio).
    requires = meta.get("requires") or []
    if not isinstance(requires, list) or any(r not in VALID_REQUIRES for r in requires):
        die(f"{folder}: requires invalido (valores: {', '.join(VALID_REQUIRES)})")

    # Teto em 2 niveis pela SOMA dos .js (main.js + modulos): e a soma que
    # ocupa a RAM de compile no device. Contada pelo tamanho ENXUTO (como o
    # publish sobe e o aparelho compila) — ver docstring. Assets (nao-.js)
    # tem tetos proprios.
    extras = package_files(folder, entry)
    if len(extras) > MAX_EXTRA_FILES:
        die(f"{folder}: {len(extras)} arquivos extras (max {MAX_EXTRA_FILES})")

    def fonte_de(n, p):
        """Bytes do SNAPSHOT quando o publish os trouxe; o Path do disco caso
        contrario (validate direto, --dry sem snapshot). O publish passa os
        EXTRAS junto com app.json/entrada: validar tetos/lint sobre bytes do
        disco e subir bytes de outro instante reabria o TOCTOU pela metade."""
        return snap[n] if n in snap else p

    js_fontes = [] if app1 else [(entry, fonte_de(entry, code_path), code_path)]
    js_fontes += [(n, fonte_de(n, p), p) for n, p in extras.items()
                  if n.endswith(".js")]
    # globais que os modulos do pacote leem: o main.js nao pode renomea-los
    # (free_names sai do mesmo conteudo: bytes do snapshot quando houver)
    reserved = free_names([f for _, f, _ in js_fontes[1:]]) if strip else set()
    js_por_nome = {}
    for nome, fonte, caminho in js_fontes:
        modulo = nome != entry  # so a entrada tem o topo no escopo global
        if isinstance(fonte, bytes):  # snapshot do publish: enxuta esses bytes
            js_por_nome[nome] = len(strip_js(caminho, fonte, reserved=reserved,
                                             modulo=modulo)) \
                if strip else len(fonte)
        else:
            js_por_nome[nome] = len(strip_js(fonte, reserved=reserved,
                                             modulo=modulo)) if strip \
                else fonte.stat().st_size
    main_enxuto = js_por_nome.get(entry, 0)
    js_sum = sum(js_por_nome.values())
    assets_total = 0
    native_total = 0
    largest_bss_end = 0
    s31_only = "psram" in requires and meta.get("boards") == ["guition-s31"]
    if app1:
        # A entrada E o modulo nativo do jogo: cabecalho APP1 sao, requires
        # native+psram e exclusivo da S31 — as mesmas regras do hub 0.15.18
        raw_entry = snap.get(entry)
        ok, _chip, bss_end, why = clrn_header(
            raw_entry if raw_entry is not None else code_path.read_bytes(), app=True)
        if not ok:
            die(f"{folder}: {entry} e modulo APP1 invalido ({why})")
        for need in ("native", "psram"):
            if need not in requires:
                die(f"{folder}: {entry} e modulo APP1 mas o app.json nao declara "
                    'requires: ["psram", "native"]')
        if meta.get("boards") != ["guition-s31"]:
            die(f"{folder}: APP1 e exclusivo da Guition S31: declare "
                'boards ["guition-s31"] no app.json')
        s31_only = True
        native_total = len(raw_entry) if raw_entry is not None else code_path.stat().st_size
        largest_bss_end = bss_end
    for n, p in extras.items():
        if not FILE_NAME_RE.match(n) or p.suffix.lower() not in ASSET_EXTS:
            die(f"{folder}: arquivo extra invalido: {n} "
                f"(nome [A-Za-z0-9._-], extensoes: {', '.join(ASSET_EXTS)})")
        raw_n = snap.get(n)
        size_n = len(raw_n) if raw_n is not None else p.stat().st_size
        # Blob nativo (API 57): .bin/.clrn com magic "CLRN" ganha teto proprio
        # e sai do total de assets; exige requires "native" e cabecalho sao
        # (o mesmo sanity que o loader faz no device — recusar no publish
        # poupa o autor de descobrir no aparelho)
        if n.lower().endswith((".bin", ".clrn")) and size_n >= 96:
            blob_n = raw_n if raw_n is not None else p.read_bytes()
            if blob_n[:4] == CLRN_MAGIC:
                ok_h, chip, bss_end, why = clrn_header(blob_n)
                if bss_end:
                    largest_bss_end = max(largest_bss_end, bss_end)
                if not ok_h:
                    die(f"{folder}: {n} e blob CLRN com cabecalho invalido ({why})")
                if "native" not in requires:
                    die(f"{folder}: {n} e blob nativo (CLRN) mas o app.json "
                        f"nao declara requires: [\"native\"]")
                s31_only = s31_only and chip == 2
                native_total += size_n
                continue
        if n.lower().endswith(".clrn"):
            die(f"{folder}: {n} sem a assinatura CLRN")
        if size_n > MAX_ASSET_FILE:
            die(f"{folder}: {n} tem {size_n}B (max {MAX_ASSET_FILE}B)")
        if n.endswith(".js"):
            if js_por_nome[n] > STREAM_SAFE_MAIN_JS and api < 6:
                die(f"{folder}: {n} enxuto > {STREAM_SAFE_MAIN_JS}B exige api >= 6 "
                    f"(firmware antigo trunca o download em 32KB)")
        else:
            assets_total += size_n
    if assets_total > MAX_ASSETS_TOTAL:
        die(f"{folder}: assets somam {assets_total}B (max {MAX_ASSETS_TOTAL}B)")
    # Um unico modulo Xtensa em qualquer posicao restaura o teto comum.
    native_limit = S31_NATIVE_TOTAL if s31_only else MAX_NATIVE_TOTAL
    if native_total > native_limit:
        die(f"{folder}: blobs nativos somam {native_total}B "
            f"(max {native_limit}B)")
    span_limit = S31_NATIVE_TOTAL if s31_only else MAX_NATIVE_SPAN
    if largest_bss_end > span_limit:
        die(f"{folder}: modulo excede {span_limit} B de imagem + BSS")

    # Dependencias compartilhadas (API 30): formato local; existencia no hub
    # e a soma das deps no teto sao checadas no cmd_publish com o indice
    # real (o servidor refaz a validacao no upload).
    deps = meta.get("deps")
    if deps is not None:
        if not isinstance(deps, dict) or not deps:
            die(f"{folder}: deps deve ser objeto {{nome: \"^x.y.z\"}} nao-vazio")
        if api < 30:
            die(f"{folder}: deps exige api >= 30 no app.json (o require so "
                f"resolve dependencia na API 30)")
        if len(deps) > MAX_APP_DEPS:
            die(f"{folder}: deps com {len(deps)} entradas (max {MAX_APP_DEPS})")
        for d, r in deps.items():
            if not DEP_NAME_RE.match(str(d)):
                die(f"{folder}: dep com nome invalido: {d} (use prefixo.nome)")
            if not DEP_RANGE_RE.match(str(r)):
                die(f"{folder}: dep {d}: versao deve ser \"^1.0.0\" ou \"1.0.0\"")
            if f"{d}.js" in extras:
                avisos.append(f"deps declara {d} mas {d}.js esta na pasta: "
                              f"a copia local vence no require (vendoring desnecessario)")

    if js_sum > MAX_MAIN_JS_PSRAM:
        die(f"{folder}: soma dos .js enxutos ({js_sum}B) acima do teto absoluto "
            f"({MAX_MAIN_JS_PSRAM}B)")
    if js_sum > MAX_MAIN_JS and "psram" not in requires:
        die(f"{folder}: soma dos .js enxutos ({js_sum}B): acima de {MAX_MAIN_JS}B exige "
            f"\"psram\" em requires no app.json (sem PSRAM a RAM interna "
            f"nao fecha o compile)")
    if main_enxuto > STREAM_SAFE_MAIN_JS and api < 6:
        die(f"{folder}: {entry} enxuto > {STREAM_SAFE_MAIN_JS}B exige api >= 6 no "
            f"app.json (firmware antigo trunca o download em 32KB)")
    if icon_path.is_file():
        isz = icon_path.stat().st_size
        if isz > 10 * 1024:
            avisos.append(f"icon.png grande ({isz}B); o pipeline gera ~2-5KB")
    elif not str(meta.get("icon") or "").strip():
        # app que declara `icon` usa o icone do sistema (data/icons/<id>.png):
        # nao ter icon.png no pacote e o esperado, nao um aviso (WiFi e os
        # apps assim caiam aqui e o aviso dizia o contrario do contrato)
        avisos.append("sem icon.png (o launcher usa gradiente+inicial)")
    return meta, avisos, js_sum, extras


# ------------------------------------------------------------- deps-status -
def cmd_deps_status(args):
    """Drift das deps compartilhadas: tools/sdk/engine/*.js (canonica do
    repo) x o indice do hub. Nasceu do buraco real: engine 1.2.2 commitada
    no repo (d4e4d53) enquanto o hub resolve ^1.2.0 para a 1.2.1 — nenhum
    comando apontava, e a bancada testava uma engine que os devices nunca
    recebiam. Exit 1 quando ha drift (servivel de CI/gate)."""
    local, sem_versao = local_engine_deps(args.engine_dir)
    if not local:
        die("tools/sdk/engine sem *.js versionado — nada a comparar")
    if sem_versao:
        nomes = ", ".join(f.name for f in sem_versao)
        print(f"nota: sem version: (WIP?): {nomes} — fora do drift ate "
              "declararem versao")
    if args.index:
        idx = json.loads(Path(args.index).read_text(encoding="utf-8"))
    else:
        idx = deps_index(args, user_token(args))
    hub = idx.get("deps", {})
    # mesma versao no hub mas bytes diferentes: o md5 do hub e do .js
    # ENXUTO (e assim que o publish-dep sobe). Triagem pelo HEAD: HEAD
    # bate com o hub -> a diferenca e WIP nao commitado na arvore (commite
    # em vez de --force); HEAD diverge -> edicao sem bump de verdade
    divergent = {}
    for name, (lv, f) in local.items():
        dmeta = (hub.get(name) or {}).get(lv)
        if not dmeta or not dmeta.get("md5"):
            continue
        if dmeta["md5"] in strip_md5s(f):
            continue
        head = head_strip_md5(f)
        # HEAD igual ao hub -> WIP nao commitado (commite). HEAD SEM o
        # arquivo (novo, nunca commitado; git ausente da None igual) tambem
        # pede COMMIT — sugerir --force aqui subiria o nao-commitado
        head_ok = head is None or dmeta["md5"] in head
        divergent[name] = "wip" if head_ok else "real"
    linhas, drift = deps_status_report({n: v for n, (v, _) in local.items()},
                                       hub, divergent)
    print(f"{'dep':22} {'local':8} {'hub':8} veredito")
    for l in linhas:
        print(l)
    total = len(local)
    if drift:
        print(f"drift: {drift} de {total} dep(s) — publish-dep resolve")
        sys.exit(1)
    print(f"ok: {total} dep(s) em paridade com o hub")


# ---------------------------------------------------------- publish-pending
# A regra do repo e dura e repetida em todo lugar: "mudanca de app ou de dep
# so esta pronta com bump + publish no hub; fix commitado sem publish nao
# chega a nenhum device". Os detectores que existiam eram PASSIVOS — o
# `deps-status` compara a versao DECLARADA no repo com a do hub, entao uma
# tarde inteira editando a engine sem bumpar nao acusava nada. Este subcomando
# compara o CONTEUDO: o md5 enxuto (o mesmo que o hub guarda) do arquivo no
# HEAD contra o que o hub tem naquela versao. Divergiu sem bump, aponta.

def app_package_dirs(root=None, include_board_only=False):
    """[(packageName, pasta, meta)] de data/apps, hub_apps, open_apps/apps e boards/*/data/apps.

    Os apps de `boards/<b>/data/apps` sao de FABRICA: eles entram na imagem
    daquela placa pelo `flash_data.sh` e nao existem no catalogo do hub (ver
    data/AGENTS.md, "board-only factory apps ship via flash_data.sh"). Por
    isso ficam de fora do padrao do publish-pending — senao todo dog/watch
    apareceria como "nunca publicado" para sempre. `include_board_only` os
    traz para quem quer auditar a imagem de fabrica.
    """
    root = Path(root) if root else Path(__file__).resolve().parent.parent
    out = []
    bases = [root / "data" / "apps", root / "hub_apps", root / "open_apps" / "apps"]
    if include_board_only:
        bases += sorted((root / "boards").glob("*/data/apps"))
    for base in bases:
        if not base.is_dir():
            continue
        for pkg in sorted(base.iterdir()):
            mp = pkg / "app.json"
            if not mp.is_file():
                continue
            try:
                meta = json.loads(mp.read_text(encoding="utf-8"))
            except (OSError, ValueError):
                continue
            name = meta.get("packageName")
            ver = meta.get("version")
            if name and ver:
                out.append((name, pkg, meta))
    return out


def app_js_md5s(folder):
    """md5 do main.js ENXUTO nos dois modos de strip (canonico e legado) — o
    mesmo par que o deps-status usa. O hub guarda o md5 do que subiu; apps
    publicados antes do jsmin tem o md5 do strip antigo, entao a comparacao
    aceita os dois. Set vazio = sem main.js. App APP1 (entrada main.clrn) sobe
    cru: um md5 so, o do modulo.
    """
    entry = "main.js"
    try:
        entry = entry_name(json.loads((Path(folder) / "app.json").read_text(encoding="utf-8")))
    except (OSError, ValueError):
        pass
    main = Path(folder) / entry
    if not main.is_file():
        return set()
    if entry.lower().endswith(".clrn"):
        return {hashlib.md5(main.read_bytes()).hexdigest()}
    return strip_md5s(main, modulo=False)


def pending_apps(hub_apps, local_apps, md5s_of=app_js_md5s):
    """Logica pura: (pendentes, em_dia) comparando conteudo x versao do hub.

    hub_apps: {packageName: {"version": v, "md5": m}} do catalogo.
    local_apps: [(packageName, pasta, meta)].
    Um app esta em dia quando a versao local ja esta no hub E o md5 do
    main.js local (enxuto) bate com o publicado nela. Sem md5 no hub (catalogo
    antigo), cai para a comparacao de versao.
    """
    pendentes, em_dia = [], []
    for name, folder, meta in local_apps:
        ver = str(meta.get("version") or "")
        hub = hub_apps.get(name)
        if hub is None:
            pendentes.append((name, folder, ver, "nunca publicado no hub"))
            continue
        hv = str(hub.get("version") or "")
        try:
            mais_novo = vtuple(ver) > vtuple(hv)
            mais_velho = vtuple(ver) < vtuple(hv)
        except ValueError:
            pendentes.append((name, folder, ver, f"versao nao semver (hub {hv})"))
            continue
        if mais_novo:
            pendentes.append((name, folder, ver, f"repo {ver} > hub {hv} (bump sem publish)"))
            continue
        if mais_velho:
            pendentes.append((name, folder, ver, f"repo {ver} < hub {hv} (hub a frente)"))
            continue
        hm = str(hub.get("md5") or "")
        if hm:
            locais = md5s_of(folder)
            if locais and hm not in locais:
                pendentes.append((name, folder, ver,
                                  f"conteudo mudou e a versao continua {ver}"))
                continue
        em_dia.append((name, ver))
    return pendentes, em_dia


def cmd_publish_pending(args):
    """Lista o que mudou desde o que esta no hub, com o proximo bump sugerido."""
    if args.root is None and not (Path(__file__).resolve().parents[1] / "open_apps/apps").is_dir():
        sys.exit("Apps ausentes. Rode git submodule update --init open_apps antes de conferir a Loja.")
    tok = user_token(args)
    _, data = http("GET", f"{hub_url(args)}/store/all.json", token=tok or None)
    apps = data.get("apps", {})
    hub_apps = {}
    for pkg, a in apps.items():
        hub_apps[pkg] = {"version": a.get("version"), "md5": a.get("md5")}
    local = app_package_dirs(args.root, include_board_only=args.board_only)
    pendentes, em_dia = pending_apps(hub_apps, local)
    if args.json:
        print(json.dumps({"pending": [
            {"package": n, "folder": str(f), "version": v, "reason": r}
            for n, f, v, r in pendentes], "in_sync": len(em_dia)},
            ensure_ascii=False, indent=2))
        return 0 if not pendentes else 1
    if not pendentes:
        print(f"nada pendente: {len(em_dia)} app(s) publicados e em dia")
        return 0
    print(f"{len(pendentes)} app(s) para publicar:")
    for name, folder, ver, reason in pendentes:
        prox = _next_patch(ver) if ver else "?"
        print(f"  {name:<34} {ver:<8} -> {prox:<8} {reason}")
        print(f"    {folder}")
    if args.dry_run:
        print()
        print("(dry-run: nada foi publicado nem bumpado)")
    return 1


def _next_patch(v):
    """x.y.z -> x.y.(z+1); devolve o proprio v se nao for semver."""
    if not VER_RE.match(str(v or "")):
        return v
    x, y, z = (int(p) for p in v.split("."))
    return f"{x}.{y}.{z + 1}"


def cmd_bump(args):
    """Sobe a versao no app.json (e no CMake PROJECT_VER do app, se houver).

    Bumpar a mao e onde a pressa erra: a versao vive em dois lugares no app
    nativo e o hub recusa republicar a mesma. Este comando muda os dois e
    imprime o diff para o commit.
    """
    partes = args.part
    alvos = args.targets
    mudou = 0
    for alvo in alvos:
        p = Path(alvo)
        if not p.is_dir():
            die(f"{alvo}: nao e uma pasta")
        aj = p / "app.json"
        if not aj.is_file():
            die(f"{alvo}: sem app.json")
        raw = aj.read_text(encoding="utf-8")
        m = re.search(r'("version"\s*:\s*")(\d+\.\d+\.\d+)(")', raw)
        if not m:
            die(f"{aj}: sem campo version x.y.z")
        atual = m.group(2)
        novo = _bump_semver(atual, partes)
        if args.dry_run:
            print(f"{p.name}: {atual} -> {novo} (dry-run)")
            continue
        raw = raw[:m.start(2)] + novo + raw[m.end(2):]
        aj.write_text(raw, encoding="utf-8")
        print(f"{p.name}: app.json {atual} -> {novo}")
        mudou += 1
        cm = p / "CMakeLists.txt"
        if cm.is_file():
            c = cm.read_text(encoding="utf-8")
            c2 = re.sub(r'(set\(PROJECT_VER\s+")[^"]+("\))',
                        lambda x: x.group(1) + novo + x.group(2), c, count=1)
            if c2 != c:
                cm.write_text(c2, encoding="utf-8")
                print(f"{p.name}: CMakeLists PROJECT_VER -> {novo}")
    return 0 if (mudou or args.dry_run) else 1


def _bump_semver(v, part):
    if not VER_RE.match(str(v or "")):
        die(f"versao {v!r} nao e semver x.y.z")
    x, y, z = (int(p) for p in v.split("."))
    if part == "major":
        return f"{x + 1}.0.0"
    if part == "minor":
        return f"{x}.{y + 1}.0"
    return f"{x}.{y}.{z + 1}"


# ----------------------------------------------------------------- publish -
def cmd_publish(args):
    tok = "" if args.dry else token_or_die(args)  # dry roda offline
    # versao publicada no hub: base do anti-downgrade local (o hub reforca).
    # COM o token: app privado nao existe no catalogo anonimo e o downgrade
    # dele passava batido aqui (so descobria no 409 do upload)
    hub_ver = {}
    hub_deps = None
    if not args.dry:
        try:
            _, data = http("GET", f"{hub_url(args)}/store/all.json",
                           token=tok or None)
        except SystemExit:
            # catalogo com token recusado (token invalido/expirado): cai para
            # o anonimo — o anti-downgrade local e conveniencia (apps privados
            # ficam de fora nessa rodada) e o hub reforca no upload mesmo assim
            _, data = http("GET", f"{hub_url(args)}/store/all.json")
        hub_ver = {pkg: a.get("version", "0.0.0")
                   for pkg, a in data.get("apps", {}).items()}

    def uma_pasta(folder):
        """Publica UMA pasta do lote; devolve True. die() de dentro (validate,
        guarda de arvore suja, anti-downgrade...) sobe como SystemExit para o
        chamador seguir com as demais pastas."""
        nonlocal hub_deps
        folder = Path(folder).expanduser().resolve()
        if not (folder / "app.json").is_file():
            # antes do read_bytes cru: sem isto era FileNotFoundError com
            # traceback em vez da mensagem do validate
            die(f"{folder}: precisa conter app.json e main.js")
        raw_meta = (folder / "app.json").read_bytes()
        # entrada = "main" do app.json (main.js por padrao, main.clrn no APP1);
        # app.json ilegivel cai em main.js e o validate morre com o motivo
        try:
            entry = entry_name(json.loads(raw_meta.decode("utf-8")))
        except (UnicodeDecodeError, ValueError):
            entry = "main.js"
        code_path = folder / entry
        if not code_path.is_file():
            die(f"{folder}: precisa conter app.json e {entry}")
        # SNAPSHOT de app.json/entrada: UMA leitura cada, ANTES de tudo —
        # validate, guarda de arvore suja, tetos e zip trabalham sobre os
        # MESMOS bytes (a bancada anda em voo: app.json trocado no meio do
        # publish nao pode validar uma versao e subir outra)
        raw_main = code_path.read_bytes()
        # EXTRAS no mesmo snapshot (uma leitura cada, antes do validate):
        # tetos, free-names e zip saem dos bytes que sobem — validar sobre
        # uma leitura do disco e subir outra reabria o TOCTOU pela metade
        raw_extras = {n: p.read_bytes() for n, p in package_files(folder, entry).items()}
        meta, avisos, js_sum, extras = validate(folder, strip=not args.no_strip,
                                                snapshot={"app.json": raw_meta,
                                                          entry: raw_main,
                                                          **raw_extras})
        # fecha o TOCTOU: qualquer mutacao entre a leitura e aqui (bancada
        # paralela, editor salvando) aborta — o que sobe e o que foi checado.
        # O dict INTEIRO de agora contra o snapshot: arquivo que apareceu
        # (KeyError na leitura item a item) ou sumiu (FileNotFoundError)
        # abortava com traceback em vez da mensagem do publish
        try:
            agora_extras = {n: p.read_bytes() for n, p in extras.items()}
        except OSError:
            agora_extras = None
        if (folder / "app.json").read_bytes() != raw_meta or \
                code_path.read_bytes() != raw_main or \
                agora_extras != raw_extras:
            die(f"{folder.name}: app.json/{entry}/extras mudaram durante o publish — rode de novo")
        # enxuto sai do SNAPSHOT, nao de nova leitura do arquivo (modulo APP1
        # nao tem JS: sobe cru)
        enxutos = {}
        if not args.no_strip:
            if not entry.lower().endswith(".clrn"):
                enxutos[entry] = strip_js(
                    code_path, code=raw_main, modulo=False,
                    reserved=free_names([raw_extras[n] for n in extras
                                         if n.endswith(".js")]))
            for n, p in extras.items():
                if n.endswith(".js"):
                    enxutos[n] = strip_js(p, code=raw_extras[n])
            js_sum = sum(len(b) for b in enxutos.values())
        blobs = {"app.json": raw_meta,
                 entry: raw_main}
        # --private/--tenant: o app.json versionado continua publico (o repo
        # publico nao carrega visibilidade de vertical); a CLI injeta na
        # COPIA que sobe — o hub grava em content/private e exige token.
        private = bool(getattr(args, "private", False))
        tenant = getattr(args, "tenant", "") or ""
        if tenant and not private:
            die(f"{folder.name}: --tenant exige --private")
        if private:
            # Hub antigo ignora "visibility" e publicaria o pacote como
            # publico — confere a versao minima antes de subir.
            if not args.dry:
                _, info = http("GET", f"{hub_url(args)}/api/info")
                hv = str(info.get("version") or "0.0.0")
                if vtuple(hv) < (0, 14, 0):
                    die(f"{folder.name}: hub {hv} nao suporta app privado "
                        f"(minimo 0.14.0) — atualize o hub")
            try:
                doc = json.loads(blobs["app.json"])
            except ValueError:
                die(f"{folder.name}: app.json invalido")
            doc["visibility"] = "private"
            if tenant:
                doc["tenant"] = tenant
            blobs["app.json"] = (
                json.dumps(doc, ensure_ascii=False, indent=2) + "\n").encode()
        if (folder / "icon.png").is_file():
            blobs["icon.png"] = (folder / "icon.png").read_bytes()
        for n, p in extras.items():
            if n not in enxutos:
                blobs[n] = raw_extras[n]
        # guarda de arvore suja (mesma do publish-dep): so sobe conteudo
        # COMMITADO — publish de app com WIP no main.js embarcaria trabalho
        # que o autor nem terminou (quase aconteceu com o Arrasa 1.0.0)
        sobem = [folder / "app.json", code_path] + \
                [folder / n for n in extras] + \
                ([folder / "icon.png"] if (folder / "icon.png").is_file() else [])
        suja = git_dirty_files(sobem)
        if suja:
            if args.dry:
                print(f"aviso: {folder.name}: edicao NAO commitada em "
                      f"{', '.join(suja[:3])} — o upload seria do WIP")
            elif not args.force:
                die(f"{folder.name}: edicao NAO commitada ({', '.join(suja[:3])}"
                    f"{' e mais' if len(suja) > 3 else ''}) — commite antes, ou "
                    "use --force consciente (a loja receberia o WIP)")
        deps = meta.get("deps") or {}
        # deps: resolve contra o indice do hub (existencia + teto com a soma
        # das deps — o mesmo calculo que o servidor faz no upload)
        if deps:
            if args.dry:
                for a in [f"deps {d} {r}: existencia no hub nao checada (dry)"
                          for d, r in deps.items()]:
                    avisos.append(a)
            else:
                if hub_deps is None:
                    hub_deps = deps_index(args, tok).get("deps", {})
                resolved = resolve_dep_ranges(deps, hub_deps)
                for dname, dver in resolved.items():
                    dmeta = hub_deps[dname][dver]
                    js_sum += int(dmeta.get("size") or 0)
                    dmin = int(dmeta.get("minApi") or 1)
                    if int(meta.get("api") or 1) < dmin:
                        die(f"{folder}: dep {dname}@{dver} exige api >= {dmin} "
                            f"(app declara {meta.get('api')})")
        requires = meta.get("requires") or []
        if js_sum > MAX_MAIN_JS_PSRAM:
            die(f"{folder}: soma dos .js + deps ({js_sum}B) acima do teto "
                f"absoluto ({MAX_MAIN_JS_PSRAM}B)")
        if js_sum > MAX_MAIN_JS and "psram" not in requires:
            die(f"{folder}: soma dos .js + deps ({js_sum}B): acima de "
                f"{MAX_MAIN_JS}B exige \"psram\" em requires no app.json")
        for a in avisos:
            print(f"aviso: {folder.name}: {a}")
        hv = hub_ver.get(meta["packageName"])
        if hv and vtuple(meta["version"]) <= vtuple(hv) and not args.force:
            die(f"{folder}: v{meta['version']} <= publicada no hub (v{hv}); "
                f"suba a version ou use --force")
        if args.dry:
            nextra = f" + {len(extras)} extra(s)" if extras else ""
            ndeps = f" + {len(deps)} dep(s)" if deps else ""
            tamanho = f"{len(raw_main)}B de modulo nativo" \
                if entry.lower().endswith(".clrn") else f"{js_sum}B de .js"
            print(f"[dry] {meta['packageName']} v{meta['version']} "
                  f"({tamanho}{ndeps}{nextra}) ok")
            return True

        with tempfile.TemporaryDirectory() as td:
            zpath = Path(td) / "app.zip"
            with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as zf:
                # tudo do SNAPSHOT (blobs/enxutos): nada relido da arvore
                zf.writestr("app.json", blobs["app.json"])
                if entry in enxutos:
                    zf.writestr(entry, enxutos[entry])
                else:
                    zf.writestr(entry, blobs[entry])
                if "icon.png" in blobs:
                    zf.writestr("icon.png", blobs["icon.png"])
                for n in extras:
                    if n in enxutos:
                        zf.writestr(n, enxutos[n])
                    else:
                        zf.writestr(n, blobs[n])
            blob = zpath.read_bytes()

        boundary = "----celeroshub7d1f2c"
        part = (
            f"--{boundary}\r\n"
            "Content-Disposition: form-data; name=\"file\"; filename=\"app.zip\"\r\n"
            "Content-Type: application/zip\r\n\r\n"
        ).encode()
        force_part = (
            f"--{boundary}\r\n"
            "Content-Disposition: form-data; name=\"force\"\r\n\r\n"
            f"{'1' if args.force else '0'}\r\n"
        ).encode()
        _, out = http("POST", f"{hub_url(args)}/admin/apps", token=tok,
                      data=part + blob + b"\r\n" + force_part +
                      f"--{boundary}--\r\n".encode(),
                      headers={"Content-Type": f"multipart/form-data; boundary={boundary}"})
        print(f"ok: {out.get('package')} v{out.get('version')} publicado "
              f"({out.get('size', '?')}B, md5 {str(out.get('md5', '?'))[:8]}..., "
              f"{out.get('store', {}).get('apps')} apps no catalogo)")
        return True

    rc = 0
    falhas = 0
    for folder in args.folders:
        try:
            uma_pasta(folder)
        except SystemExit as e:
            # UMA pasta ruim nao aborta o lote: as demais seguem (o die de
            # dentro ja imprimiu o motivo) e o exit reflete a falha — o rc
            # daqui era codigo morto (sempre 0) e o 1o erro encerrava tudo
            falhas += 1
            rc = e.code if isinstance(e.code, int) and e.code else 1
    if falhas:
        # resumo do lote: as mensagens de cada pasta rolaram na saida, mas o
        # rc so faz sentido acompanhado do placar
        print(f"erro: lote terminou com {falhas} pasta(s) falhada(s) "
              f"de {len(args.folders)}")
    sys.exit(rc)


# ------------------------------------------------------------- publish-dep -
def cmd_publish_dep(args):
    """Publica um modulo JS como dependencia compartilhada do hub.

    Nome = nome do arquivo sem .js (tools/sdk/engine/celeros.engine.js ->
    dep "celeros.engine"); versao lida do `version: 'x.y.z'` do modulo;
    --min-api e o CELEROS_API_LEVEL minimo do device que roda a dep.
    Transitivas: --dep nome=range (repetivel).

    Sobe o modulo ENXUTO (tools/sdk/lib/jsstrip.js, porte 1:1 do JsStripper
    do firmware): sem comentarios/indentacao, com as quebras de linha
    preservadas (o "line N" do erro bate com o fonte do repo). O hub mede o
    .js recebido no teto de compile e o aparelho enxuga do mesmo jeito antes
    de compilar — o tamanho medido vira o custo real em RAM (a engine 1.2
    cai de 54 KB crus para 32 KB). --sem-strip sobe o fonte como esta.
    --dry roda offline (valida sintaxe/versao e mostra o que subiria)."""
    tok = "" if args.dry else token_or_die(args)  # dry roda offline
    private = bool(getattr(args, "private", False))
    tenant = getattr(args, "tenant", "") or ""
    if tenant and not private:
        die("--tenant exige --private")
    if private and not args.dry:
        _, info = http("GET", f"{hub_url(args)}/api/info")
        hv = str(info.get("version") or "0.0.0")
        if vtuple(hv) < (0, 14, 0):
            die(f"hub {hv} nao suporta dep privada (minimo 0.14.0) — atualize o hub")
    src = Path(args.file).expanduser().resolve()
    if not src.is_file():
        die(f"{src}: arquivo nao encontrado")
    name = args.name or src.stem
    if not DEP_NAME_RE.match(name):
        die(f"nome de dep invalido: {name} (use prefixo.nome, ex: celeros.engine)")
    # SNAPSHOT: uma unica leitura do arquivo — versao, lint, enxuto e upload
    # saem todos dos MESMOS bytes (a arvore anda em voo na bancada: reler
    # depois da guarda de git sujo e como o incidente da 1.2.3 renasce)
    code = src.read_bytes()
    text = code.decode("utf-8", "replace")
    version = args.version or read_dep_version(text, src.name)
    if not VER_RE.match(version or ""):
        die(f"versao invalida: {version!r} (declare no modulo "
            f"version: 'x.y.z' ou use --version)")
    sub = {}
    for pair in args.dep or []:
        if "=" not in pair:
            die(f"--dep deve ser nome=range (veio {pair!r})")
        d, r = pair.split("=", 1)
        if not DEP_NAME_RE.match(d) or not DEP_RANGE_RE.match(r):
            die(f"--dep invalida: {pair}")
        sub[d] = r
    # sem --dep, modulo da engine herda as arestas do tools/sdk/engine/
    # index.json (a fonte que o harness e o celerctl --deps-local usam):
    # a world 1.0.1 subiu sem --dep, o hub serviu deps {} e o install da
    # Lenda de Celer perdeu o celeros.game.level do fecho (require quebrado)
    if not args.dep:
        idx_p = Path(__file__).resolve().parent / "sdk" / "engine" / "index.json"
        if src.parent == idx_p.parent and idx_p.is_file():
            try:
                arestas = (json.loads(idx_p.read_text()).get(name) or {}).get("deps") or {}
            except ValueError:
                arestas = {}
            if arestas:
                sub = dict(arestas)
                print(f"{name}: arestas do index.json -> {json.dumps(sub)}")
    # guarda de arvore suja: o upload tem que ser de conteudo COMMITADO —
    # a engine 1.2.3 foi ao hub uma vez com 2 linhas do WIP do autor (o
    # git status do operador era de minutos antes; a arvore andou)
    suja = git_dirty_files([src])
    if suja:
        if args.dry:
            print(f"aviso: {src.name} tem edicao NAO commitada — o upload "
                  "seria do WIP, nao do HEAD")
        elif not args.force:
            die(f"{src.name}: edicao NAO commitada ({', '.join(suja[:3])}"
                f"{' e mais' if len(suja) > 3 else ''}) — commite antes, ou "
                "use --force consciente (o hub receberia o WIP)")
    # sintaxe de verdade antes de subir: dep quebrada quebra TODOS os apps
    # que a require (cache publico compartilhado). O app_lint parseia com
    # acorn ES5 (mesmo perfil do Duktape do device); o node --check aceitava
    # ES6 que o aparelho rejeitaria na hora de compilar a dep. Linta o
    # SNAPSHOT (arquivo temp), nao a arvore viva
    lint_js = Path(__file__).resolve().parent / "app_lint" / "lint.js"
    with tempfile.TemporaryDirectory() as td:
        snap = Path(td) / src.name
        snap.write_bytes(code)
        chk = subprocess.run(["node", str(lint_js), str(snap)], capture_output=True, text=True)
        if chk.returncode != 0:
            erros = [l.strip() for l in (chk.stdout or chk.stderr or "").splitlines()
                     if " erro[" in l]
            die(f"{src.name}: sintaxe invalida no lint ES5 (app_lint): "
                f"{erros[0] if erros else 'sem detalhe'}")
        # pre-flight contra o indice, MESMA regra do servidor (409): versao
        # ja existente so passa com --force; versao <= topo do hub tambem
        # exige --force (anti-rebaixamento) — antes o cliente so via a
        # "ja existente" e um publish mais antigo que o topo passava aqui e
        # morria la com mensagem vazia
        if not args.dry and not args.force:
            idx = deps_index(args, tok)
            vers = (idx.get("deps", {}).get(name) or {})
            if vers.get(version):
                die(f"dep {name} v{version} ja esta no hub — suba a version no "
                    f"modulo ou use --force para substituir")
            topo = max(vers, key=vtuple) if vers else None
            if topo is not None and vtuple(version) <= vtuple(topo):
                die(f"dep {name} v{version} nao passa do topo do hub (v{topo}) "
                    f"— suba a version ou use --force (rebaixamento)")
        # enxuta o SNAPSHOT: o que sobe e o que foi lintado
        if not args.no_strip:
            enxuto = strip_js(snap)
            print(f"{name}: {len(code)}B -> {len(enxuto)}B minificado (linhas preservadas)")
            code = enxuto
    md5_local = hashlib.md5(code).hexdigest()

    if args.dry:
        sub_s = json.dumps(sub) if sub else "-"
        print(f"[dry] dep {name} v{version}: {len(code)}B, md5 {md5_local[:8]}..., "
              f"minApi {args.min_api}, deps {sub_s}")
        print(f"      iria para {hub_url(args)}/admin/deps (token dispensado no dry)")
        return

    with tempfile.TemporaryDirectory() as td:
        zpath = Path(td) / "dep.zip"
        dmeta = {"name": name, "version": version,
                 "minApi": args.min_api, "deps": sub}
        if private:
            dmeta["visibility"] = "private"
            if tenant:
                dmeta["tenant"] = tenant
        with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as zf:
            zf.writestr("dep.json", json.dumps(dmeta))
            zf.writestr(f"{name}.js", code)
        blob = zpath.read_bytes()  # depois do with: zip fechado tem o central directory

    boundary = "----celeroshub7d1f2c"
    part = (
        f"--{boundary}\r\n"
        "Content-Disposition: form-data; name=\"file\"; filename=\"dep.zip\"\r\n"
        "Content-Type: application/zip\r\n\r\n"
    ).encode()
    force_part = (
        f"--{boundary}\r\n"
        "Content-Disposition: form-data; name=\"force\"\r\n\r\n"
        f"{'1' if args.force else '0'}\r\n"
    ).encode()
    # CRLF entre o corpo do arquivo e a proxima fronteira (sem ele o campo
    # force chegava fundido ao zip e o --force nunca valia: o 409 da
    # republicacao — mesmo bug do publish de app, corrigido la em 0981e32)
    _, out = http("POST", f"{hub_url(args)}/admin/deps", token=tok,
                  data=part + blob + b"\r\n" + force_part + f"--{boundary}--\r\n".encode(),
                  headers={"Content-Type": f"multipart/form-data; boundary={boundary}"})
    print(f"ok: dep {out.get('dep')} v{out.get('version')} publicada "
          f"({out.get('size', '?')}B, md5 {str(out.get('md5', '?'))[:8]}...)")
    if str(out.get("md5", "")) != md5_local:
        print(f"aviso: md5 do hub diverge do enviado — republice ou investigue")
    print(f"    {out.get('url')}")


# -------------------------------------------------------------------- list -
def local_packages():
    return {name: meta["version"] for name, _, meta in app_package_dirs()}


def cmd_list(args):
    _, cats = http("GET", f"{hub_url(args)}/store/index.json")
    # o catalogo muda com o token: app privado so aparece para quem tem
    # credencial do tenant. Sem token a lista e a publica (comportamento de
    # antes); com token, os que so existem la sao marcados "privado" — a
    # vertical ficava invisivel no `list` mesmo depois do publish --private.
    tok = user_token(args)
    try:
        _, data = http("GET", f"{hub_url(args)}/store/all.json", token=tok or None)
    except SystemExit:
        if not tok:
            raise
        # token morto nao pode apagar a listagem inteira (recuperava o
        # catalogo anonimo antes do fix do app privado): cai para o anonimo
        print("aviso: catalogo com token recusado; listando o publico",
              file=sys.stderr)
        tok = ""
        _, data = http("GET", f"{hub_url(args)}/store/all.json")
    _, info = http("GET", f"{hub_url(args)}/api/info")
    apps = data.get("apps", {})
    privados = set()
    if tok:
        try:
            _, pub = http("GET", f"{hub_url(args)}/store/all.json")
            privados = set(apps) - set(pub.get("apps") or {})
        except SystemExit:
            privados = set()   # leitura anonima bloqueada: lista sem marca
    downloads = info.get("downloads", {})
    local = local_packages()
    print(f"CelerOS Hub ({hub_url(args)}) - {len(apps)} apps em "
          f"{len(cats.get('categories', {}))} categorias")
    if privados:
        print(f"{len(privados)} privado(s) visiveis com o token: "
              f"{', '.join(sorted(privados))}")
    print()
    print(f"{'pacote':40} {'v':8} {'api':4} {'tam':7} {'down':5} {'categoria':12} local")
    for pkg in sorted(apps):
        a = apps[pkg]
        lv = local.get(pkg)
        hv = a.get("version", "?")
        if lv is None:
            mark = "-"
        elif lv == hv:
            mark = "igual"
        elif vtuple(lv) > vtuple(hv):
            mark = f"local v{lv} (hub atrasado)"
        else:
            mark = f"hub v{hv} (device tem update)"
        if pkg in privados:
            mark = "privado " + mark
        size = a.get("size")
        size_s = f"{size // 1024}KB" if size else "-"
        print(f"{pkg:40} {hv:8} {a.get('api', '?'):4} {size_s:7} "
              f"{downloads.get(pkg, 0):<5} {a.get('category', '?'):12} {mark}")
    # pacotes locais que ainda nao estao no hub
    for pkg, lv in sorted(local.items()):
        if pkg not in apps:
            print(f"{pkg:40} {'-':8} {'-':4} {'-':7} {'-':5} {'-':12} "
                  f"local v{lv} (nao publicado)")


# ------------------------------------------------------------------- delete -
def cmd_delete(args):
    tok = token_or_die(args)
    if not args.yes:
        die(f"delete e destrutivo: confirme com --yes (alvo: {args.package})")
    _, out = http("DELETE", f"{hub_url(args)}/admin/apps/{args.package}", token=tok)
    print(f"ok: {out.get('deleted', args.package)} removido "
          f"({out.get('store', {}).get('apps')} apps no catalogo)")


# ------------------------------------------------------------------ whoami -
def cmd_whoami(args):
    tok = token_or_die(args)
    _, out = http("GET", f"{hub_url(args)}/admin/whoami", token=tok)
    print(f"agente: {out.get('name')}  escopos: {', '.join(out.get('scopes', []))}")


# -------------------------------------------------------------------- main -
def main():
    ap = argparse.ArgumentParser(description="publicacao no CelerOS Hub")
    ap.add_argument("--hub", default=None, help="URL do hub (ou CELER_HUB)")
    ap.add_argument("--token", default=None, help="bearer (ou CELER_HUB_TOKEN)")
    sub = ap.add_subparsers(dest="cmd", required=True)

    p = sub.add_parser("publish", help="publica um ou mais pacotes")
    p.add_argument("folders", nargs="+",
                   help="pastas com app.json + main.js (ou main.clrn, jogo APP1)")
    p.add_argument("--dry", action="store_true", help="so valida, nao envia")
    p.add_argument("--force", action="store_true",
                   help="republica mesmo com version <= a do hub")
    p.add_argument("--sem-strip", action="store_true", dest="no_strip",
                   help="sobe os .js com comentarios (padrao: enxutos como o aparelho compila)")
    p.add_argument("--private", action="store_true",
                   help="app privado: fora do catalogo publico, leitura exige token")
    p.add_argument("--tenant", default="",
                   help="tenant do app privado (ex.: vertical1)")
    p.set_defaults(fn=cmd_publish)

    p = sub.add_parser("publish-dep", help="publica dependencia JS no repo do hub")
    p.add_argument("file", help="arquivo <nome>.js da dep (ex: tools/sdk/engine/celeros.engine.js)")
    p.add_argument("--name", default=None, help="nome da dep (default: arquivo sem .js)")
    p.add_argument("--version", default=None, help="versao semver (default: lida do modulo)")
    p.add_argument("--min-api", type=int, default=1, dest="min_api",
                   help="CELEROS_API_LEVEL minimo do device (default: 1)")
    p.add_argument("--dep", action="append", metavar="NOME=RANGE",
                   help="dep transitiva (repetivel)")
    p.add_argument("--dry", action="store_true",
                   help="mostra o que subiria (nome/versao/tamanho/md5), sem enviar")
    p.add_argument("--force", action="store_true", help="republica a versao")
    p.add_argument("--sem-strip", action="store_true", dest="no_strip",
                   help="sobe o fonte com comentarios (padrao: enxuto como o aparelho compila)")
    p.add_argument("--private", action="store_true",
                   help="dep privada: fora do indice publico, leitura exige token")
    p.add_argument("--tenant", default="",
                   help="tenant da dep privada (ex.: vertical1)")
    p.set_defaults(fn=cmd_publish_dep)

    p = sub.add_parser("deps-status", help="drift tools/sdk/engine x hub (exit 1 se houver)")
    p.add_argument("--index", default=None,
                   help="deps.json local em vez do hub (offline/testes)")
    p.add_argument("--engine-dir", default=None, dest="engine_dir",
                   help="diretorio de fontes (default: tools/sdk/engine)")
    p.set_defaults(fn=cmd_deps_status)

    p = sub.add_parser("list", help="lista o catalogo e compara com o repo")
    p.set_defaults(fn=cmd_list)

    p = sub.add_parser("publish-pending",
                       help="apps cujo CONTEUDO mudou sem bump/publish (exit 1)")
    p.add_argument("--dry-run", action="store_true", dest="dry_run",
                   help="nao faz diferenca hoje: o comando so LE (mantido para "
                        "o habito de conferir antes)")
    p.add_argument("--json", action="store_true", help="saida em JSON")
    p.add_argument("--board-only", action="store_true", dest="board_only",
                   help="inclui boards/*/data/apps (apps de fabrica: entram "
                        "pelo flash_data.sh, nao pelo hub)")
    p.add_argument("--root", default=None, help="raiz do repo (default: este)")
    p.set_defaults(fn=cmd_publish_pending)

    p = sub.add_parser("bump", help="sobe a versao no app.json (+ PROJECT_VER)")
    p.add_argument("targets", nargs="+", help="pastas de app")
    p.add_argument("--part", choices=("patch", "minor", "major"), default="patch")
    p.add_argument("--dry-run", action="store_true", dest="dry_run")
    p.set_defaults(fn=cmd_bump)

    p = sub.add_parser("delete", help="remove um app do hub")
    p.add_argument("package", help="packageName")
    p.add_argument("--yes", action="store_true")
    p.set_defaults(fn=cmd_delete)

    p = sub.add_parser("whoami", help="confere token/escopo")
    p.set_defaults(fn=cmd_whoami)

    args = ap.parse_args()
    args.fn(args)


if __name__ == "__main__":
    main()
