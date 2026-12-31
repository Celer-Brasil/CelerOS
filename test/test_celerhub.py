#!/usr/bin/env python3
"""Testes do celerhub.py (lado host, sem rede): leitor de versao das deps,
relatorio de drift repo x hub, pre-flight do publish-dep e o teto de
compile contado pelo tamanho ENXUTO.

    python3 -m unittest test.test_celerhub -v
"""

import contextlib
import hashlib
import io
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import celerhub as H  # noqa: E402


def die_saida(fn):
    """Roda fn esperando o SystemExit do die(); devolve a mensagem (stderr).

    O stdout tambem vai para um buffer: o resumo do LOTE ("erro: lote
    terminou com N pasta(s) falhada(s)") e um print de stdout e vazava no
    console do CI como se o teste tivesse falhado."""
    err = io.StringIO()
    with contextlib.redirect_stderr(err), contextlib.redirect_stdout(io.StringIO()):
        try:
            fn()
        except SystemExit:
            return err.getvalue()
    raise AssertionError("esperava SystemExit (die)")


class TestReadDepVersion(unittest.TestCase):
    def test_aspas_simples_e_duplas(self):
        self.assertEqual(H.read_dep_version("var E = { version: '1.2.3' };"), "1.2.3")
        self.assertEqual(H.read_dep_version('var E = { version: "1.2.3" };'), "1.2.3")

    def test_sem_versao_morre(self):
        msg = die_saida(lambda: H.read_dep_version("var E = {};"))
        self.assertIn("sem `version:", msg)

    def test_versoes_distintas_morre(self):
        # antes: a primeira `version: '...'` vencia calada
        msg = die_saida(lambda: H.read_dep_version(
            "var a = { version: '1.0.0' }; var E = { version: '1.2.3' };"))
        self.assertIn("distintas", msg)

    def test_repetida_igual_passa(self):
        src = "// version: '1.2.3' no comentario\nvar E = { version: '1.2.3' };"
        self.assertEqual(H.read_dep_version(src), "1.2.3")


class TestDepsStatusReport(unittest.TestCase):
    def test_vereditos(self):
        local = {"celeros.engine": "1.2.2", "celeros.physics": "1.4.0",
                 "celeros.nova": "0.1.0", "celeros.sfx": "1.0.1"}
        hub = {"celeros.engine": {"1.1.0": {}, "1.2.0": {}, "1.2.1": {}},
               "celeros.physics": {"1.4.0": {}, "1.5.0": {}},
               "celeros.sfx": {"1.0.1": {}},
               "celeros.antiga": {"2.0.0": {}}}
        linhas, drift = H.deps_status_report(local, hub)
        texto = "\n".join(linhas)
        self.assertEqual(drift, 3)  # engine + physics + nova
        self.assertIn("celeros.engine         1.2.2    1.2.1    REPO NAO PUBLICADO", texto)
        self.assertIn("celeros.physics        1.4.0    1.5.0    REPO ATRASADO", texto)
        self.assertIn("celeros.nova           0.1.0    -        NAO PUBLICADA", texto)
        self.assertIn("celeros.sfx            1.0.1    1.0.1    ok", texto)
        self.assertIn("celeros.antiga         -        2.0.0    sem fonte local", texto)

    def test_conteudo_diverge(self):
        local = {"celeros.engine": "1.2.2"}
        hub = {"celeros.engine": {"1.2.2": {"md5": "abc"}}}
        linhas, drift = H.deps_status_report(local, hub, divergent={"celeros.engine"})
        self.assertEqual(drift, 1)
        self.assertIn("CONTEUDO DIVERGE", "\n".join(linhas))

    def test_tudo_ok_zero_drift(self):
        local = {"celeros.engine": "1.2.2"}
        hub = {"celeros.engine": {"1.2.2": {"md5": "x"}}}
        _, drift = H.deps_status_report(local, hub)
        self.assertEqual(drift, 0)


class TestPublishDepPreflight(unittest.TestCase):
    """O pre-flight de mesma-versao morre com a receita, nao com o 409."""

    def _mod(self, td, versao="1.2.3", corpo=None):
        p = Path(td) / "celeros.teste.js"
        p.write_text(corpo or f"var T = {{ version: '{versao}' }};\nmodule.exports = T;\n",
                     encoding="utf-8")
        return p

    def test_dry_roda_offline(self):
        with tempfile.TemporaryDirectory() as td:
            p = self._mod(td)
            args = H.argparse.Namespace(
                dry=True, force=False, file=str(p), name=None, version=None,
                min_api=1, dep=None, no_strip=False, hub=None, token=None)
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                H.cmd_publish_dep(args)
            self.assertIn("[dry] dep celeros.teste v1.2.3", out.getvalue())
            self.assertIn("md5", out.getvalue())

    def test_versao_ambigua_morre_antes_do_upload(self):
        with tempfile.TemporaryDirectory() as td:
            p = self._mod(td, corpo="var a = { version: '9.9.9' };\n"
                                    "var T = { version: '1.2.3' };\nmodule.exports = T;\n")
            args = H.argparse.Namespace(
                dry=True, force=False, file=str(p), name=None, version=None,
                min_api=1, dep=None, no_strip=False, hub=None, token=None)
            msg = die_saida(lambda: H.cmd_publish_dep(args))
            self.assertIn("versoes distintas", msg)

    def test_sintaxe_invalida_morre(self):
        with tempfile.TemporaryDirectory() as td:
            p = self._mod(td, corpo="var T = { version: '1.2.3' }}};\nmodule.exports = T;\n")
            args = H.argparse.Namespace(
                dry=True, force=False, file=str(p), name=None, version=None,
                min_api=1, dep=None, no_strip=False, hub=None, token=None)
            msg = die_saida(lambda: H.cmd_publish_dep(args))
            self.assertIn("sintaxe invalida", msg)


class TestStripJsVazio(unittest.TestCase):
    """O guard de saida enxuta VAZIA: a comparacao era `bytes > 0` — TypeError
    exatamente no caso que o check existe para pegar (jsstrip comeu tudo),
    com traceback em vez do die com o motivo."""

    def test_saida_vazia_de_entrada_nao_vazia_morre_claro(self):
        real = H.subprocess.run

        def vazio(cmd, **k):
            return subprocess.CompletedProcess(cmd, 0, stdout=b"", stderr=b"")
        H.subprocess.run = vazio
        try:
            msg = die_saida(lambda: H.strip_js(Path("qualquer.js"),
                                               code=b"var a = 1;\n"))
        finally:
            H.subprocess.run = real
        self.assertIn("jsstrip falhou", msg)


class TestTetoPosStrip(unittest.TestCase):
    """A soma do teto conta o ENXUTO: main.js gordo de comentarios que
    enxuga abaixo do teto passa (antes morria com mensagem errada antes do
    strip rodar)."""

    def _app(self, td, api=30, requires=None):
        d = Path(td) / "Gordo"
        d.mkdir()
        (d / "app.json").write_text(
            '{"name":"Gordo","packageName":"celeros.gordo","version":"1.0.0",'
            '"api":%d,"author":"t","description":"d","permissions":["fs"]%s}' %
            (api, ',"requires":["psram"]' if requires else ""), encoding="utf-8")
        # ~70KB crus de comentario + uma linha de codigo (enxuga a ~30B)
        corpo = ("// " + "x" * 96 + "\n") * 700 + "System.delay(100);\n"
        (d / "main.js").write_text(corpo, encoding="utf-8")
        return d

    def test_cru_gordo_enxuto_magro_passa(self):
        with tempfile.TemporaryDirectory() as td:
            d = self._app(td)
            meta, avisos, js_sum, extras = H.validate(d, strip=True)
            cru = (d / "main.js").stat().st_size
            self.assertGreater(cru, H.MAX_MAIN_JS)          # ~70KB cru
            self.assertLess(js_sum, H.MAX_MAIN_JS)          # enxuto passa
            self.assertEqual(meta["packageName"], "celeros.gordo")

    def test_sem_strip_o_mesmo_app_morre(self):
        with tempfile.TemporaryDirectory() as td:
            d = self._app(td)
            msg = die_saida(lambda: H.validate(d, strip=False))
            self.assertIn("psram", msg)


class TestClrnS31(unittest.TestCase):
    @staticmethod
    def module(size, chip=2, bss=0):
        blob = bytearray(size)
        struct.pack_into("<4s5I", blob, 0, b"CLRN", 128, size - 128, chip, 70, 1)
        struct.pack_into("<3I", blob, 56, size - 128, bss, size)
        return bytes(blob)

    @patch.object(H, "run_app_lint", return_value=[])
    def test_teto_do_snapshot_independe_do_lint(self, _lint):
        half = 512 * 1024
        full = 12 * 1024 * 1024
        rv = self.module
        meta = dict(name="Teste", packageName="celeros.teste", version="1.0.0",
                    api=70, author="t", description="d", boards=["guition-s31"],
                    requires=["native", "psram"])
        for case, override, modules, error in [
            ("exato", {}, [rv(full, bss=128)], None),
            ("soma", {}, [rv(full // 2), rv(full // 2)], None),
            ("excesso", {}, [rv(full + 1)], "12582912B"),
            ("soma maior", {}, [rv(half), rv(full - half + 1)], "12582912B"),
            ("misto", {}, [rv(half), rv(132, chip=1)], "524288B"),
            ("portatil", {"boards": []}, [rv(half + 1)], "524288B"),
            ("sem psram", {"requires": ["native"]}, [rv(full)], "524288B"),
            ("bss misto", {}, [rv(132, bss=4194304), rv(132, chip=1)], "imagem + BSS"),
            ("bss", {}, [rv(full, bss=129)], "imagem + BSS"),
        ]:
            with self.subTest(case=case), tempfile.TemporaryDirectory() as td:
                d = Path(td)
                (d / "app.json").write_text(json.dumps({**meta, **override}))
                (d / "main.js").write_text("System.delay(1);")
                snap = {f"part{i}.bin": b for i, b in enumerate(modules)}
                for name in snap:
                    (d / name).write_bytes(rv(132))
                if error:
                    msg = die_saida(lambda: H.validate(d, strip=False, snapshot=snap))
                    self.assertIn(error, msg)
                else:
                    H.validate(d, strip=False, snapshot=snap)


class TestApp1Native(unittest.TestCase):
    """Jogo APP1 (Godot compilado pelo GDNC): a entrada e o modulo main.clrn e
    o pacote nao tem uma linha de JS. Espelha o hub (_extract_package e
    publish_app): sem main.js, api >= 70, marca APP1 no cabecalho, requires
    native+psram e exclusivo da Guition S31."""

    @staticmethod
    def module(size=300, bss=1024, chip=2, api=70, cnt=1, marca=0x31505041):
        blob = bytearray(size)
        struct.pack_into("<4s5I", blob, 0, b"CLRN", 128, size - 128, chip, api, cnt)
        struct.pack_into("<3I", blob, 56, size - 128, bss, size)
        struct.pack_into("<I", blob, 112, marca)
        return bytes(blob)

    META = dict(name="Jogo", packageName="celeros.jogo", version="1.0.0", api=70,
                author="t", description="d", main="main.clrn", topbar=False,
                boards=["guition-s31"], requires=["psram", "native"])
    SOM = b"AUD1" + bytes(96)

    def _app(self, td, override=None, mod=None, files=None):
        d = Path(td) / "Jogo"
        d.mkdir()
        (d / "app.json").write_text(json.dumps({**self.META, **(override or {})}),
                                    encoding="utf-8")
        (d / "main.clrn").write_bytes(self.module() if mod is None else mod)
        for n, b in (files or {}).items():
            (d / n).write_bytes(b)
        return d

    @patch.object(H, "run_app_lint", return_value=[])
    def test_valida_sem_js(self, _lint):
        with tempfile.TemporaryDirectory() as td:
            d = self._app(td, files={"sound0.bin": self.SOM})
            meta, _avisos, js_sum, extras = H.validate(d, strip=True)
            self.assertEqual((meta["main"], js_sum), ("main.clrn", 0))
            self.assertEqual(list(extras), ["sound0.bin"])
            self.assertEqual(list(H.package_files(d, "main.clrn")), ["sound0.bin"])
            self.assertEqual(H.app_js_md5s(d),
                             {hashlib.md5((d / "main.clrn").read_bytes()).hexdigest()})

    @patch.object(H, "run_app_lint", return_value=[])
    def test_recusa_o_que_o_hub_recusa(self, _lint):
        meio = 6 * 1024 * 1024
        for case, override, mod, files, erro in [
            ("sem marca", {}, self.module(marca=0), {}, "modulo APP1 invalido"),
            ("duas entradas", {}, self.module(cnt=2), {}, "mais de uma entrada"),
            ("xtensa", {}, self.module(chip=1), {}, "chip S31"),
            ("api 69", {"api": 69}, None, {}, "api >= 70"),
            ("outro nome", {"main": "jogo.clrn"}, None, {"jogo.clrn": self.module()}, "main.clrn"),
            ("sem placa", {"boards": []}, None, {}, "exclusivo da Guition S31"),
            ("sem native", {"requires": ["psram"]}, None, {}, '"psram", "native"'),
            ("sem psram", {"requires": ["native"]}, None, {}, '"psram", "native"'),
            ("com js", {}, None, {"main.js": b"System.delay(1);"}, "nao leva main.js"),
            ("extra sem magic", {}, None, {"core.clrn": bytes(200)}, "sem a assinatura CLRN"),
            ("excesso", {}, self.module(meio), {"p1.bin": self.module(meio + 1)}, "12582912B"),
            ("bss", {}, self.module(bss=H.S31_NATIVE_TOTAL), {}, "imagem + BSS"),
        ]:
            with self.subTest(case=case), tempfile.TemporaryDirectory() as td:
                d = self._app(td, override, mod, files)
                msg = die_saida(lambda: H.validate(d, strip=False))
                self.assertIn(erro, msg)

    @patch.object(H, "run_app_lint", return_value=[])
    def test_sem_o_modulo_ou_teto_do_snapshot(self, _lint):
        with tempfile.TemporaryDirectory() as td:
            d = self._app(td)
            (d / "main.clrn").unlink()
            msg = die_saida(lambda: H.validate(d, strip=False))
            self.assertIn("precisa conter app.json e main.clrn", msg)
        with tempfile.TemporaryDirectory() as td:
            d = self._app(td)
            snap = {"app.json": (d / "app.json").read_bytes(),
                    "main.clrn": self.module(bss=H.S31_NATIVE_TOTAL)}
            msg = die_saida(lambda: H.validate(d, strip=True, snapshot=snap))
            self.assertIn("imagem + BSS", msg)

    def _repo(self):
        td = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, td, ignore_errors=True)
        for cmd in (["git", "-C", td, "init", "-q"],
                    ["git", "-C", td, "config", "user.email", "t@t"],
                    ["git", "-C", td, "config", "user.name", "t"]):
            subprocess.run(cmd, check=True, capture_output=True)
        d = self._app(td, files={"sound0.bin": self.SOM})
        subprocess.run(["git", "-C", td, "add", "."], check=True, capture_output=True)
        subprocess.run(["git", "-C", td, "commit", "-qm", "x"], check=True,
                       capture_output=True)
        return d

    def _publish(self, d, dry):
        """cmd_publish com o http stubado; devolve (stdout, zips enviados)."""
        from types import SimpleNamespace
        zips = []

        def fake_http(method, url, token=None, data=None, headers=None, timeout=30):
            if method == "GET":
                return 200, {"apps": {}, "deps": {}}
            zips.append(data)
            return 200, {"package": "celeros.jogo", "version": "1.0.0",
                         "size": 1, "md5": "x", "store": {"apps": 1}}

        args = SimpleNamespace(dry=dry, force=False, folders=[str(d)],
                               no_strip=False, token="t", hub=None)
        out = io.StringIO()
        with patch.dict(os.environ, {"CELER_HUB_TOKEN": "fake"}), \
                patch.object(H, "http", side_effect=fake_http), \
                contextlib.redirect_stdout(out):
            with self.assertRaises(SystemExit) as cm:
                H.cmd_publish(args)
        self.assertEqual(cm.exception.code, 0)
        return out.getvalue(), zips

    def test_dry_e_zip_levam_o_modulo_cru(self):
        # lint de verdade: o app_lint tambem aceita a entrada main.clrn
        d = self._repo()
        out, zips = self._publish(d, dry=True)
        self.assertEqual(zips, [])
        self.assertIn("[dry] celeros.jogo v1.0.0 (300B de modulo nativo + 1 extra(s)) ok", out)
        out, zips = self._publish(d, dry=False)
        import zipfile
        with tempfile.TemporaryDirectory() as tdz:
            zp = Path(tdz) / "a.zip"
            zp.write_bytes(zips[0])
            with zipfile.ZipFile(zp) as zf:
                self.assertEqual(sorted(zf.namelist()),
                                 ["app.json", "main.clrn", "sound0.bin"])
                self.assertEqual(zf.read("main.clrn"), (d / "main.clrn").read_bytes())
                self.assertEqual(zf.read("sound0.bin"), self.SOM)


class TestGitDirtyGuard(unittest.TestCase):
    """A guarda de arvore suja do publish: o upload tem que ser de conteudo
    COMMITADO. Nasceu do incidente real da engine 1.2.3 no hub com 2 linhas
    do WIP do autor (salvas na arvore entre o git status do operador e o
    upload — a arvore anda em voo na bancada)."""

    def _repo(self):
        import shutil
        td = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, td, ignore_errors=True)
        for cmd in (["git", "-C", td, "init", "-q"],
                    ["git", "-C", td, "config", "user.email", "t@t"],
                    ["git", "-C", td, "config", "user.name", "t"]):
            subprocess.run(cmd, check=True, capture_output=True)
        f = Path(td) / "celeros.mod.js"
        f.write_text("var M = { version: '1.0.0' };\nmodule.exports = M;\n",
                     encoding="utf-8")
        subprocess.run(["git", "-C", td, "add", "."], check=True, capture_output=True)
        subprocess.run(["git", "-C", td, "commit", "-qm", "x"], check=True,
                       capture_output=True)
        return td, f

    def test_limpo_vazio(self):
        _, f = self._repo()
        self.assertEqual(H.git_dirty_files([f]), [])

    def test_modificado_aparece(self):
        _, f = self._repo()
        f.write_text("var M = { version: '1.1.0' };\nmodule.exports = M;\n",
                     encoding="utf-8")
        suja = H.git_dirty_files([f])
        self.assertEqual(len(suja), 1)
        self.assertIn("celeros.mod.js", suja[0])

    def test_novo_arquivo_aparece(self):
        td, _ = self._repo()
        novo = Path(td) / "celeros.novo.js"
        novo.write_text("x = 1;\n", encoding="utf-8")
        suja = H.git_dirty_files([novo])
        self.assertEqual(len(suja), 1)
        self.assertIn("celeros.novo.js", suja[0])

    def test_arquivo_ignorado_conta_como_suja(self):
        # arquivo do pacote escondido pelo .gitignore NUNCA sera commitado:
        # publica-lo e subir WIP disfarcado — a guarda tem que ve-lo
        td, f = self._repo()
        (Path(td) / ".gitignore").write_text("celeros.secreto.js\n", encoding="utf-8")
        secreto = Path(td) / "celeros.secreto.js"
        secreto.write_text("var S = { version: '1.0.0' };\nmodule.exports = S;\n",
                           encoding="utf-8")
        suja = H.git_dirty_files([secreto])
        self.assertEqual(len(suja), 1, "ignorado deve contar como suja")
        self.assertIn("celeros.secreto.js", suja[0])

    def test_deps_status_sem_head_pede_commit_nao_force(self):
        # engine NOVA (nunca commitada) divergindo do hub: o remedio e
        # commitar — o veredito "--force" subiria o nao-commitado
        import shutil
        from types import SimpleNamespace
        td = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, td, ignore_errors=True)
        eng = Path(td) / "engine"
        eng.mkdir()
        # repo git COM commit anterior (a guarda de arvore nao interfere:
        # deps-status nao guarda, apenas TRIA) — arquivo novo fica sem HEAD
        for cmd in (["git", "-C", td, "init", "-q"],
                    ["git", "-C", td, "config", "user.email", "t@t"],
                    ["git", "-C", td, "config", "user.name", "t"],
                    ["git", "-C", td, "commit", "-q", "--allow-empty", "-m", "x"]):
            subprocess.run(cmd, check=True, capture_output=True)
        (eng / "celeros.wip.js").write_text(
            "var W = { version: '1.0.0' };\nmodule.exports = W;\n", encoding="utf-8")
        idx = Path(td) / "deps.json"
        idx.write_text(json.dumps({"deps": {"celeros.wip": {
            "1.0.0": {"md5": "md5-que-nao-bate", "url": "x"}}}}), encoding="utf-8")
        args = SimpleNamespace(index=str(idx), engine_dir=str(eng), hub=None)
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            with self.assertRaises(SystemExit) as cm:
                H.cmd_deps_status(args)
        self.assertEqual(cm.exception.code, 1)
        self.assertIn("WIP NAO COMMITADO", out.getvalue())
        self.assertIn("commite", out.getvalue())

    def test_fora_de_repo_nao_trava(self):
        f = Path(tempfile.mkdtemp()) / "solto.js"
        f.write_text("x", encoding="utf-8")
        self.assertEqual(H.git_dirty_files([f]), [])

    def test_publish_dep_recusa_wip_e_dry_avisa(self):
        from types import SimpleNamespace
        from unittest.mock import patch
        _, f = self._repo()
        f.write_text("var M = { version: '1.1.0' };\nmodule.exports = M;\n",
                     encoding="utf-8")
        base = dict(file=str(f), name=None, version=None, min_api=1,
                    dep=None, no_strip=False, token=None, hub=None)
        # real (sem --dry): morre com a receita ANTES de tocar a rede (token
        # de mentira no env so para passar do token_or_die)
        with patch.dict(os.environ, {"CELER_HUB_TOKEN": "fake"}):
            msg = die_saida(lambda: H.cmd_publish_dep(SimpleNamespace(
                dry=False, force=False, **base)))
        self.assertIn("NAO commitada", msg)
        self.assertIn("--force", msg)
        # dry: aviso, nao trava (explorar WIP offline continua valido)
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            H.cmd_publish_dep(SimpleNamespace(dry=True, force=False, **base))
        self.assertIn("NAO commitada", out.getvalue())

    def test_deps_status_triage_wip_vs_real(self):
        # mesmo veredito de versao, remedios opostos: WIP pede COMMIT,
        # divergencia real pede --force — o conselho errado custa caro
        local = {"celeros.engine": "1.2.3"}
        hub = {"celeros.engine": {"1.2.3": {"md5": "abc"}}}
        linhas, drift = H.deps_status_report(local, hub,
                                             divergent={"celeros.engine": "wip"})
        texto = "\n".join(linhas)
        self.assertEqual(drift, 1)
        self.assertIn("WIP NAO COMMITADO", texto)
        self.assertIn("commite", texto)
        self.assertNotIn("--force: publish-dep", texto)
        linhas, _ = H.deps_status_report(local, hub,
                                         divergent={"celeros.engine": "real"})
        self.assertIn("CONTEUDO DIVERGE", "\n".join(linhas))
        # set (compat) continua sendo divergencia real
        linhas, _ = H.deps_status_report(local, hub, divergent={"celeros.engine"})
        self.assertIn("CONTEUDO DIVERGE", "\n".join(linhas))


class TestPublishSnapshot(unittest.TestCase):
    """O publish real (nao-dry) empacota o SNAPSHOT lido ANTES da guarda de
    arvore suja: valida + sobe o mesmo zip mesmo que a arvore ande depois
    (http stubado; token falso no env)."""

    def _app_repo(self):
        import shutil
        import zipfile as zf
        td = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, td, ignore_errors=True)
        for cmd in (["git", "-C", td, "init", "-q"],
                    ["git", "-C", td, "config", "user.email", "t@t"],
                    ["git", "-C", td, "config", "user.name", "t"]):
            subprocess.run(cmd, check=True, capture_output=True)
        d = Path(td) / "Snap"
        d.mkdir()
        (d / "app.json").write_text(
            '{"name":"Snap","packageName":"celeros.snap","version":"1.0.0",'
            '"api":30,"author":"t","description":"d"}', encoding="utf-8")
        (d / "main.js").write_text("var A = 1;\nSystem.delay(10);\n", encoding="utf-8")
        subprocess.run(["git", "-C", td, "add", "."], check=True, capture_output=True)
        subprocess.run(["git", "-C", td, "commit", "-qm", "x"], check=True,
                       capture_output=True)
        return d

    def test_zip_sai_do_snapshot_nao_da_arvore_viva(self):
        from types import SimpleNamespace
        from unittest.mock import patch
        d = self._app_repo()
        zips = []

        def fake_http(method, url, token=None, data=None, headers=None, timeout=30):
            if method == "GET":
                return 200, {"apps": {}, "deps": {}}
            # POST: guarda o zip e responde como o hub
            assert data is not None
            zips.append(data)
            return 200, {"package": "celeros.snap", "version": "1.0.0",
                         "size": 1, "md5": "x", "store": {"apps": 1}}

        args = SimpleNamespace(dry=False, force=False, folders=[str(d)],
                               no_strip=False, token="t", hub=None)
        with patch.dict(os.environ, {"CELER_HUB_TOKEN": "fake"}):
            with patch.object(H, "http", side_effect=fake_http):
                out = io.StringIO()
                with contextlib.redirect_stdout(out):
                    with self.assertRaises(SystemExit) as cm:
                        H.cmd_publish(args)
        self.assertEqual(cm.exception.code, 0)
        self.assertTrue(zips, "o POST deveria levar o zip")
        # a arvore ANDA depois do upload ter saido: irrelevante, o zip ja era
        import zipfile
        with tempfile.TemporaryDirectory() as tdz:
            zp = Path(tdz) / "a.zip"
            zp.write_bytes(zips[0])
            with zipfile.ZipFile(zp) as zf:
                nomes = sorted(zf.namelist())
                self.assertEqual(nomes, ["app.json", "main.js"])
                main = zf.read("main.js")
        # main.js sobe ENXUTO (jsmin: espaco minimo entre tokens, quebras de
        # linha preservadas para o "line N" do Duktape continuar valendo)
        self.assertIn(b"var A=1;", main)
        # e o conteudo e o do snapshot: mudar a arvore AGORA nao muda nada
        (d / "main.js").write_text("MUDOU DEPOIS\n", encoding="utf-8")
        self.assertIn(b"var A=1;", main)


class TestPublishLote(unittest.TestCase):
    """Lote multi-pasta e best-effort: UMA pasta ruim (validate, guarda de
    arvore suja ou 409 do upload — o http() morre com SystemExit) NAO encerra
    as demais, o resumo sai no fim e o exit code reflete a falha."""

    def _pasta(self, td, nome, pacote, completa=True):
        d = Path(td) / nome
        d.mkdir()
        if completa:
            (d / "app.json").write_text(
                json.dumps({"name": nome, "packageName": pacote,
                            "version": "1.0.0", "api": 30, "author": "t",
                            "description": "d"}), encoding="utf-8")
            (d / "main.js").write_text("var A = 1;\n", encoding="utf-8")
        return d

    def test_lote_segue_apos_falha_e_exit_code_1(self):
        from types import SimpleNamespace
        with tempfile.TemporaryDirectory() as td:
            quebrada = self._pasta(td, "Quebrada", "celeros.quebrada",
                                   completa=False)  # sem main.js: die no validate
            boa = self._pasta(td, "Boa", "celeros.boa")
            recusada = self._pasta(td, "Recusada", "celeros.recusada")
            posts = []

            def fake_http(method, url, token=None, data=None, headers=None,
                          timeout=30):
                if method == "GET":
                    return 200, {"apps": {}, "deps": {}}
                posts.append(data)
                import io as _io
                import zipfile as _zf
                start = data.find(b"PK\x03\x04")
                eocd = data.rfind(b"PK\x05\x06")
                if start >= 0 and eocd > start:
                    with _zf.ZipFile(_io.BytesIO(data[start:eocd + 22])) as z:
                        doc = json.loads(z.read("app.json"))
                    if doc.get("packageName") == "celeros.boa":
                        return 200, {"package": "celeros.boa",
                                     "version": "1.0.0", "size": 1,
                                     "md5": "x", "store": {"apps": 1}}
                # 409 do upload (versao repetida): o http() de verdade morre
                # com die() — mesmo caminho de SystemExit que o lote engole
                H.die("servidor recusou (409): versao 1.0.0 ja existe")
                raise AssertionError("die nao volta")

            args = SimpleNamespace(dry=False, force=False,
                                   folders=[str(quebrada), str(boa),
                                            str(recusada)],
                                   no_strip=False, token="t", hub=None)
            out = io.StringIO()
            with patch.dict(os.environ, {"CELER_HUB_TOKEN": "fake"}):
                with patch.object(H, "http", side_effect=fake_http):
                    with contextlib.redirect_stdout(out):
                        with contextlib.redirect_stderr(io.StringIO()):
                            with self.assertRaises(SystemExit) as cm:
                                H.cmd_publish(args)
            texto = out.getvalue()
            # exit code >= 1 (nao e mais o rc=0 morto)
            self.assertEqual(cm.exception.code, 1)
            # o lote seguiu APOS cada falha: a boa e a recusada foram as duas
            # POSTadas mesmo com a 1a pasta quebrada (o 409 derruba so a dela)
            self.assertEqual(len(posts), 2)
            # ...a boa publicou...
            self.assertIn("ok: celeros.boa v1.0.0", texto)
            # ...e o resumo do lote fecha a conta
            self.assertIn("lote terminou com 2 pasta(s) falhada(s) de 3",
                          texto)
    def test_lote_todo_bom_exit_0(self):
        from types import SimpleNamespace
        with tempfile.TemporaryDirectory() as td:
            a = self._pasta(td, "Aa", "celeros.aa")
            b = self._pasta(td, "Bb", "celeros.bb")

            def fake_http(method, url, token=None, data=None, headers=None,
                          timeout=30):
                if method == "GET":
                    return 200, {"apps": {}, "deps": {}}
                return 200, {"package": "x", "version": "1.0.0", "size": 1,
                             "md5": "x", "store": {"apps": 1}}

            args = SimpleNamespace(dry=False, force=False,
                                   folders=[str(a), str(b)],
                                   no_strip=False, token="t", hub=None)
            out = io.StringIO()
            with patch.dict(os.environ, {"CELER_HUB_TOKEN": "fake"}):
                with patch.object(H, "http", side_effect=fake_http):
                    with contextlib.redirect_stdout(out):
                        with self.assertRaises(SystemExit) as cm:
                            H.cmd_publish(args)
            self.assertEqual(cm.exception.code, 0)
            self.assertEqual(out.getvalue().count("ok: "), 2)
            self.assertNotIn("lote terminou", out.getvalue())


class TestPublishPrivate(unittest.TestCase):
    """--private/--tenant injetam visibility/tenant na COPIA que sobe (o
    app.json do repo continua publico) e --tenant sem --private morre."""

    def _app_repo(self):
        import shutil
        td = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, td, ignore_errors=True)
        for cmd in (["git", "-C", td, "init", "-q"],
                    ["git", "-C", td, "config", "user.email", "t@t"],
                    ["git", "-C", td, "config", "user.name", "t"]):
            subprocess.run(cmd, check=True, capture_output=True)
        d = Path(td) / "Priv"
        d.mkdir()
        (d / "app.json").write_text(
            '{"name":"Priv","packageName":"celeros.priv","version":"1.0.0",'
            '"api":30,"author":"t","description":"d"}', encoding="utf-8")
        (d / "main.js").write_text("var P = 1;\n", encoding="utf-8")
        subprocess.run(["git", "-C", td, "add", "."], check=True, capture_output=True)
        subprocess.run(["git", "-C", td, "commit", "-qm", "x"], check=True,
                       capture_output=True)
        return d

    def _zip_in_body(self, body: bytes) -> bytes:
        import zipfile  # noqa: F401
        start = body.find(b"PK\x03\x04")
        eocd = body.rfind(b"PK\x05\x06")
        self.assertTrue(start >= 0 and eocd > start, "zip nao encontrado no multipart")
        return body[start:eocd + 22]

    def _publish(self, d, hub_version="0.14.1", **kw):
        from types import SimpleNamespace
        from unittest.mock import patch
        corpos = []

        def fake_http(method, url, token=None, data=None, headers=None, timeout=30):
            if method == "GET":
                if "/api/info" in url:
                    return 200, {"version": hub_version}
                return 200, {"apps": {}, "deps": {}}
            corpos.append(data)
            return 200, {"package": "celeros.priv", "version": "1.0.0",
                         "size": 1, "md5": "x", "store": {"apps": 1}}

        args = SimpleNamespace(dry=False, force=False, folders=[str(d)],
                               no_strip=False, token="t", hub=None, **kw)
        with patch.dict(os.environ, {"CELER_HUB_TOKEN": "fake"}):
            with patch.object(H, "http", side_effect=fake_http):
                with contextlib.redirect_stdout(io.StringIO()):
                    with self.assertRaises(SystemExit) as cm:
                        H.cmd_publish(args)
        self.assertEqual(cm.exception.code, 0)
        self.assertTrue(corpos, "o POST deveria levar o zip")
        return self._zip_in_body(corpos[0])

    def test_private_injeta_visibility_e_tenant(self):
        import zipfile
        d = self._app_repo()
        blob = self._publish(d, private=True, tenant="vertical1")
        with zipfile.ZipFile(io.BytesIO(blob)) as zf:
            doc = json.loads(zf.read("app.json"))
        self.assertEqual(doc.get("visibility"), "private")
        self.assertEqual(doc.get("tenant"), "vertical1")
        # o arquivo versionado NAO muda (o repo publico nao leva visibilidade)
        self.assertNotIn("visibility", (d / "app.json").read_text())
        self.assertNotIn("tenant", (d / "app.json").read_text())

    def test_publico_nao_injeta(self):
        import zipfile
        d = self._app_repo()
        blob = self._publish(d, private=False, tenant="")
        with zipfile.ZipFile(io.BytesIO(blob)) as zf:
            doc = json.loads(zf.read("app.json"))
        self.assertNotIn("visibility", doc)
        self.assertNotIn("tenant", doc)

    def test_tenant_sem_private_morre(self):
        from types import SimpleNamespace
        d = self._app_repo()
        args = SimpleNamespace(dry=False, force=False, folders=[str(d)],
                               no_strip=False, token="t", hub=None,
                               private=False, tenant="vertical1")
        msg = die_saida(lambda: H.cmd_publish(args))
        self.assertIn("--tenant exige --private", msg)

    def test_hub_antigo_recusa_private(self):
        # hub < 0.14 ignora o campo e publicaria o pacote como publico
        from types import SimpleNamespace
        from unittest.mock import patch
        d = self._app_repo()

        def fake_http(method, url, token=None, data=None, headers=None, timeout=30):
            return 200, ({"version": "0.13.0"} if "/api/info" in url
                         else {"apps": {}, "deps": {}})

        args = SimpleNamespace(dry=False, force=False, folders=[str(d)],
                               no_strip=False, token="t", hub=None,
                               private=True, tenant="vertical1")
        with patch.dict(os.environ, {"CELER_HUB_TOKEN": "fake"}):
            with patch.object(H, "http", side_effect=fake_http):
                msg = die_saida(lambda: H.cmd_publish(args))
        self.assertIn("nao suporta app privado", msg)

    def test_publish_dep_tenant_sem_private_morre(self):
        from types import SimpleNamespace
        args = SimpleNamespace(file="qualquer.js", dry=True, private=False,
                               tenant="vertical1")
        msg = die_saida(lambda: H.cmd_publish_dep(args))
        self.assertIn("--tenant exige --private", msg)


class TestPublishHostil(unittest.TestCase):
    """Estados hostis do publish offline: app.json trocado no meio, nome de
    arquivo/armadilha de versao, deps ciclicas no fecho."""

    def _app(self, td, version="1.0.0", extra=None):
        d = Path(td) / "App"
        d.mkdir()
        (d / "app.json").write_text(
            '{"name":"App","packageName":"celeros.app","version":"%s",'
            '"api":30,"author":"t","description":"d","permissions":["fs"]}' % version,
            encoding="utf-8")
        (d / "main.js").write_text("System.delay(1);\n", encoding="utf-8")
        for nome, conteudo in (extra or {}).items():
            (d / nome).write_text(conteudo, encoding="utf-8")
        return d

    def _publish_dry(self, d, validate_hook=None):
        from types import SimpleNamespace
        orig = H.validate
        if validate_hook:
            def com_hook(folder, strip=True, snapshot=None):
                return validate_hook(folder, strip=strip, snapshot=snapshot) or \
                    orig(folder, strip=strip, snapshot=snapshot)
            H.validate = com_hook
        try:
            args = SimpleNamespace(dry=True, force=False, folders=[str(d)],
                                   no_strip=False, hub=None, token=None)
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                H.cmd_publish(args)
            return out.getvalue()
        finally:
            H.validate = orig

    def test_appjson_mutado_no_meio_do_publish_morre(self):
        # bancada em voo: o app.json e trocado DEPOIS da leitura do snapshot
        # e ANTES do zip — o publish tem que abortar, nao validar um e subir
        # o outro (era exatamente o buraco que o snapshot fechou pela metade)
        with tempfile.TemporaryDirectory() as td:
            d = self._app(td)

            def mutando(folder, strip=True, snapshot=None):
                (Path(folder) / "app.json").write_text(
                    '{"name":"App","packageName":"celeros.roubo","version":"9.9.9",'
                    '"api":30,"author":"t","description":"d"}', encoding="utf-8")
            msg = die_saida(lambda: self._publish_dry(d, validate_hook=mutando))
            self.assertIn("mudaram durante o publish", msg)

    def test_validate_consome_o_snapshot_nao_o_disco(self):
        # meta e teto saem dos bytes do snapshot: disco valido com snapshot
        # invalido tem que morrer no snapshot (packageName com espaco)
        with tempfile.TemporaryDirectory() as td:
            d = self._app(td)
            outro = json.dumps({"name": "App", "packageName": "celeros ruim",
                                "version": "1.0.0", "api": 30, "author": "t",
                                "description": "d"}).encode()
            msg = die_saida(lambda: H.validate(
                d, strip=True, snapshot={"app.json": outro, "main.js": b"System.delay(1);\n"}))
            self.assertIn("packageName invalido", msg)  # o snapshot venceu

    def test_teto_conta_o_main_do_snapshot(self):
        # main.js gordo no disco, magro no snapshot: a soma do teto e a do
        # conteudo que sobe (e o verify de mutacao cobre o resto)
        with tempfile.TemporaryDirectory() as td:
            d = self._app(td)
            gordo = ("// " + "x" * 96 + "\n") * 700 + "System.delay(100);\n"
            (d / "main.js").write_text(gordo, encoding="utf-8")
            _, _, js_sum_snap, _ = H.validate(
                d, strip=True, snapshot={"app.json": (d / "app.json").read_bytes(),
                                         "main.js": b"System.delay(1);\n"})
            _, _, js_sum_disco, _ = H.validate(d, strip=True)
            self.assertLess(js_sum_snap, 100)
            self.assertGreater(js_sum_disco, 500)  # jsstrip preserva as quebras

    def test_zip_com_nome_de_arquivo_estranho_morre(self):
        # \n no nome passava pela ancora "$" do FILE_NAME_RE e ia para o zip
        with tempfile.TemporaryDirectory() as td:
            d = self._app(td, extra={"x\n.png": "\x89PNG"})
            msg = die_saida(lambda: H.validate(d, strip=True))
            self.assertIn("arquivo extra invalido", msg)

    def test_versao_com_newline_morre(self):
        # "1.0.0\n" (via \u000a no JSON) passava no VER_RE: "$" casa antes
        # do \n final; com \Z morre no semver
        with tempfile.TemporaryDirectory() as td:
            d = self._app(td, version="1.0.0\\u000a")
            msg = die_saida(lambda: H.validate(d, strip=True))
            self.assertIn("semver", msg)

    def test_pasta_sem_appjson_morre_claro(self):
        # sem app.json o read_bytes cru do snapshot estourava
        # FileNotFoundError com traceback em vez da mensagem do validate
        with tempfile.TemporaryDirectory() as td:
            d = Path(td) / "Vazia"
            d.mkdir()
            msg = die_saida(lambda: self._publish_dry(d))
            self.assertIn("app.json", msg)

    def test_lote_de_pastas_segue_apos_erro_e_sai_1(self):
        # multi-pasta: UMA pasta ruim nao aborta o lote (o die do primeiro
        # erro encerrava tudo com as demais sem tentativa) e o exit reflete
        # a falha — o rc do fim era codigo morto, sempre 0
        from types import SimpleNamespace
        with tempfile.TemporaryDirectory() as td:
            boa = Path(td) / "Boa"
            boa.mkdir()
            (boa / "app.json").write_text(
                '{"name":"Boa","packageName":"celeros.boa","version":"1.0.0",'
                '"api":30,"author":"t","description":"d"}', encoding="utf-8")
            (boa / "main.js").write_text("var x = 1;\n", encoding="utf-8")
            ruim = Path(td) / "Ruim"
            ruim.mkdir()
            args = SimpleNamespace(dry=True, force=False,
                                   folders=[str(ruim), str(boa)],
                                   no_strip=False, hub=None, token=None)
            out, err = io.StringIO(), io.StringIO()
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
                with self.assertRaises(SystemExit) as cm:
                    H.cmd_publish(args)
            self.assertEqual(cm.exception.code, 1)
            self.assertIn("precisa conter app.json", err.getvalue())
            self.assertIn("[dry] celeros.boa", out.getvalue())  # a boa seguiu

    def test_anti_downgrade_le_o_catalogo_com_token(self):
        # app privado nao existe no catalogo ANONIMO: o hub_ver vinha vazio e
        # o downgrade dele passava batido no cliente (so descobria no 409)
        from types import SimpleNamespace
        from unittest.mock import patch
        d = Path(tempfile.mkdtemp()) / "Priv"
        d.mkdir()
        (d / "app.json").write_text(
            '{"name":"Priv","packageName":"celeros.privdown","version":"1.0.0",'
            '"api":30,"author":"t","description":"d"}', encoding="utf-8")
        (d / "main.js").write_text("var p = 1;\n", encoding="utf-8")
        gets = []

        def fake_http(method, url, token=None, data=None, headers=None, timeout=30):
            if method == "GET":
                gets.append((url, token))
                return 200, {"apps": {}, "deps": {}}
            return 200, {"package": "celeros.privdown", "version": "1.0.0",
                         "size": 1, "md5": "x", "store": {"apps": 1}}

        args = SimpleNamespace(dry=False, force=False, folders=[str(d)],
                               no_strip=False, token="tk", hub=None)
        with patch.dict(os.environ, {"CELER_HUB_TOKEN": "fake"}):
            with patch.object(H, "http", side_effect=fake_http):
                with contextlib.redirect_stdout(io.StringIO()):
                    with self.assertRaises(SystemExit) as cm:
                        H.cmd_publish(args)
        self.assertEqual(cm.exception.code, 0)
        self.assertTrue(any(u.endswith("/store/all.json") and t == "tk"
                            for u, t in gets), gets)

    def test_deps_ciclicas_resolvem(self):
        # A depende de B e B de A: o fecho tem que devolver o par, nao pendurar
        hub = {"celeros.a": {"1.0.0": {"deps": {"celeros.b": "^1.0.0"}}},
               "celeros.b": {"1.0.0": {"deps": {"celeros.a": "^1.0.0"}}}}
        picks = H.resolve_dep_ranges({"celeros.a": "^1.0.0"}, hub)
        self.assertEqual(picks, {"celeros.a": "1.0.0", "celeros.b": "1.0.0"})

    def test_deps_em_briga_morrem_sem_pendurar(self):
        # major em conflito sem versao que satisfaça os dois caminhos
        hub = {"celeros.a": {"1.0.0": {"deps": {"celeros.b": "^1.0.0"}},
                             "2.0.0": {"deps": {"celeros.b": "^2.0.0"}}},
               "celeros.b": {"1.0.0": {}, "2.0.0": {}}}
        msg = die_saida(lambda: H.resolve_dep_ranges(
            {"celeros.a": "^1.0.0", "celeros.b": "^2.0.0"}, hub))
        self.assertIn("sem versao que satisfaca", msg)

    def test_diamante_de_deps_pega_o_maior_comum(self):
        # app -> (A ^1, B ^1); A 1.0 -> C ^1.2; B 1.0 -> C ^1.4: C fica 1.9
        hub = {"celeros.a": {"1.0.0": {"deps": {"celeros.c": "^1.2.0"}}},
               "celeros.b": {"1.0.0": {"deps": {"celeros.c": "^1.4.0"}}},
               "celeros.c": {"1.2.0": {}, "1.4.0": {}, "1.9.0": {}, "2.0.0": {}}}
        picks = H.resolve_dep_ranges({"celeros.a": "^1.0.0", "celeros.b": "^1.0.0"}, hub)
        self.assertEqual(picks["celeros.c"], "1.9.0")


class TestIconAviso(unittest.TestCase):
    """App que declara `icon` usa o icone do SISTEMA (data/icons/<id>.png):
    nao ter icon.png no pacote e o contrato, nao um aviso. O WiFi e os
    apps que apontam para o icone do sistema caiam no aviso a cada
    publish."""

    def _app(self, extra=None):
        td = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, td, ignore_errors=True)
        d = Path(td) / "App"
        d.mkdir()
        meta = {"name": "App", "packageName": "celeros.app", "version": "1.0.0",
                "api": 30, "author": "t", "description": "d"}
        meta.update(extra or {})
        (d / "app.json").write_text(json.dumps(meta), encoding="utf-8")
        (d / "main.js").write_text("var a = 1;\n", encoding="utf-8")
        return d

    def test_icon_do_sistema_nao_avisa(self):
        _, avisos, _, _ = H.validate(self._app({"icon": "wifi_on"}))
        self.assertFalse([a for a in avisos if "sem icon.png" in a], avisos)

    def test_sem_icon_nem_icone_do_sistema_avisa(self):
        _, avisos, _, _ = H.validate(self._app())
        self.assertTrue([a for a in avisos if "sem icon.png" in a], avisos)


class TestListPrivados(unittest.TestCase):
    """`celerhub list` com token mostra os apps privados (marcados): antes o
    catalogo era lido sem credencial e a vertical ficava invisivel mesmo
    depois do publish --private."""

    def _run(self, token):
        from types import SimpleNamespace
        publico = {"apps": {"celeros.a": {"version": "1.0.0", "api": 30,
                                          "size": 2048, "category": "Utility"}}}
        com_token = {"apps": dict(publico["apps"], **{
            "celeros.segredo": {"version": "2.0.0", "api": 30, "size": 2048,
                                "category": "System"}})}

        def fake_http(method, url, token=None, data=None, headers=None, timeout=30):
            if url.endswith("/store/index.json"):
                return 200, {"categories": {}}
            if url.endswith("/store/all.json"):
                return 200, (com_token if token else publico)
            if url.endswith("/api/info"):
                return 200, {"downloads": {}}
            raise AssertionError("url inesperada: " + url)

        args = SimpleNamespace(token=token, hub="https://hub.teste")
        out = io.StringIO()
        with patch.object(H, "http", side_effect=fake_http), \
                patch.object(H, "local_packages", return_value={}), \
                contextlib.redirect_stdout(out):
            H.cmd_list(args)
        return out.getvalue()

    def test_sem_token_nao_lista_privado(self):
        texto = self._run(None)
        self.assertIn("celeros.a", texto)
        self.assertNotIn("celeros.segredo", texto)

    def test_com_token_lista_e_marca_privado(self):
        texto = self._run("tk")
        self.assertIn("celeros.segredo", texto)
        self.assertIn("1 privado(s) visiveis", texto)
        for linha in texto.splitlines():
            if "celeros.segredo" in linha:
                self.assertIn("privado", linha)
                break
        else:
            self.fail("linha do app privado ausente")


class TestDepsIndexToken(unittest.TestCase):
    """O indice /store/deps.json muda com credencial (dep privada so existe
    nele com token) — mesmo contrato do catalogo /store/all.json. Antes os
    tres GETs iam anonimos: publish de app com dep privada morria em "sem
    versao que satisfaca", o pre-flight de anti-downgrade do publish-dep
    pulava calado e o deps-status cravava "NAO PUBLICADA" (drift falso)."""

    IDX = {"deps": {"celeros.priv": {"1.0.0": {"url": "https://hub/p.js",
                                               "size": 3, "md5": ""}}}}

    def _fake(self, rec, negar_token=False):
        def fake_http(method, url, token=None, data=None, headers=None, timeout=30):
            rec.append((url, token))
            if negar_token and token and url.endswith("/store/deps.json"):
                H.die("servidor recusou (401): token invalido")
            return 200, {"apps": {}, "deps": self.IDX["deps"]}
        return fake_http

    def _modulo_commitado(self):
        import shutil
        import subprocess
        td = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, td, ignore_errors=True)
        for cmd in (["git", "-C", td, "init", "-q"],
                    ["git", "-C", td, "config", "user.email", "t@t"],
                    ["git", "-C", td, "config", "user.name", "t"]):
            subprocess.run(cmd, check=True, capture_output=True)
        f = Path(td) / "celeros.priv.js"
        f.write_text("var P = { version: '1.0.0' };\nmodule.exports = P;\n",
                     encoding="utf-8")
        subprocess.run(["git", "-C", td, "add", "."], check=True, capture_output=True)
        subprocess.run(["git", "-C", td, "commit", "-qm", "x"], check=True,
                       capture_output=True)
        return f

    def test_deps_status_le_indice_com_token(self):
        from types import SimpleNamespace
        eng = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, eng, ignore_errors=True)
        (eng / "celeros.priv.js").write_text(
            "var P = { version: '1.0.0' };\nmodule.exports = P;\n", encoding="utf-8")
        rec = []
        args = SimpleNamespace(index=None, engine_dir=str(eng), hub=None,
                               token="tk")
        out = io.StringIO()
        with patch.object(H, "http", side_effect=self._fake(rec)), \
                contextlib.redirect_stdout(out):
            H.cmd_deps_status(args)
        self.assertTrue(any(u.endswith("/store/deps.json") and t == "tk"
                            for u, t in rec), rec)
        self.assertIn("ok", out.getvalue())  # com token a dep existe no indice

    def test_deps_index_cai_para_anonimo_com_token_recusado(self):
        from types import SimpleNamespace
        eng = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, eng, ignore_errors=True)
        (eng / "celeros.priv.js").write_text(
            "var P = { version: '1.0.0' };\nmodule.exports = P;\n", encoding="utf-8")
        rec = []
        args = SimpleNamespace(index=None, engine_dir=str(eng), hub=None,
                               token="tk-morto")
        out, err = io.StringIO(), io.StringIO()
        with patch.object(H, "http", side_effect=self._fake(rec, negar_token=True)), \
                contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            H.cmd_deps_status(args)
        self.assertIn("seguindo anonimo", err.getvalue())
        # a leitura anonima TAMBEM rolou (token-recusado nao derruba o comando)
        self.assertTrue(any(u.endswith("/store/deps.json") and t is None
                            for u, t in rec), rec)

    def test_publish_dep_preflight_le_indice_com_token(self):
        from types import SimpleNamespace
        f = self._modulo_commitado()
        rec = []

        def fake_http(method, url, token=None, data=None, headers=None, timeout=30):
            rec.append((url, token))
            if method == "GET" and url.endswith("/store/deps.json"):
                # so a versao ANTERIOR no hub: o pre-flight de anti-downgrade
                # roda (mesma versao/abaixo morreriam aqui) e o POST sai
                return 200, {"deps": {"celeros.priv": {"0.9.0": {
                    "url": "https://hub/p.js", "size": 3, "md5": ""}}}}
            return 200, {"dep": "celeros.priv", "version": "1.0.0",
                         "size": 3, "md5": "x", "url": "https://hub/p.js"}

        args = SimpleNamespace(dry=False, force=False, file=str(f), name=None,
                               version=None, min_api=1, dep=None, no_strip=False,
                               hub=None, token="tk")
        out = io.StringIO()
        with patch.dict(os.environ, {"CELER_HUB_TOKEN": "fake"}):
            with patch.object(H, "http", side_effect=fake_http):
                with contextlib.redirect_stdout(out):
                    H.cmd_publish_dep(args)
        self.assertTrue(any(u.endswith("/store/deps.json") and t == "tk"
                            for u, t in rec), rec)
        self.assertIn("ok: dep celeros.priv v1.0.0", out.getvalue())

    def test_publish_de_app_le_deps_com_token(self):
        from types import SimpleNamespace
        d = Path(tempfile.mkdtemp()) / "AppDep"
        d.mkdir()
        self.addCleanup(shutil.rmtree, d.parent, ignore_errors=True)
        (d / "app.json").write_text(json.dumps(
            {"name": "AppDep", "packageName": "celeros.appdep",
             "version": "1.0.0", "api": 30, "author": "t", "description": "d",
             "deps": {"celeros.priv": "^1.0.0"}}), encoding="utf-8")
        (d / "main.js").write_text("var m = require('celeros.priv');\n",
                                   encoding="utf-8")
        rec = []

        def fake_http(method, url, token=None, data=None, headers=None, timeout=30):
            rec.append((url, token))
            if method == "GET":
                if url.endswith("/store/deps.json"):
                    return 200, {"deps": self.IDX["deps"]}
                return 200, {"apps": {}}
            return 200, {"package": "celeros.appdep", "version": "1.0.0",
                         "size": 1, "md5": "x", "store": {"apps": 1}}

        args = SimpleNamespace(dry=False, force=False, folders=[str(d)],
                               no_strip=False, token="tk", hub=None)
        with patch.dict(os.environ, {"CELER_HUB_TOKEN": "fake"}):
            with patch.object(H, "http", side_effect=fake_http):
                with contextlib.redirect_stdout(io.StringIO()):
                    with self.assertRaises(SystemExit) as cm:
                        H.cmd_publish(args)
        self.assertEqual(cm.exception.code, 0)
        self.assertTrue(any(u.endswith("/store/deps.json") and t == "tk"
                            for u, t in rec), rec)


class TestListTokenMorto(unittest.TestCase):
    """`celerhub list` com CELER_HUB_TOKEN expirado: o GET com token recusado
    encerrava o comando inteiro (o catalogo anonimo sempre existiu — cai para
    ele com o aviso, como o anti-downgrade do publish ja fazia)."""

    def test_cai_para_anonimo_e_lista(self):
        from types import SimpleNamespace
        publico = {"apps": {"celeros.a": {"version": "1.0.0", "api": 30,
                                          "size": 2048, "category": "Utility"}}}

        def fake_http(method, url, token=None, data=None, headers=None, timeout=30):
            if url.endswith("/store/index.json"):
                return 200, {"categories": {}}
            if url.endswith("/api/info"):
                return 200, {"downloads": {}}
            if url.endswith("/store/all.json"):
                if token:
                    H.die("servidor recusou (401): token invalido")
                return 200, publico
            raise AssertionError("url inesperada: " + url)

        args = SimpleNamespace(token="tk-morto", hub="https://hub.teste")
        out, err = io.StringIO(), io.StringIO()
        with patch.object(H, "http", side_effect=fake_http), \
                patch.object(H, "local_packages", return_value={}), \
                contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            H.cmd_list(args)
        self.assertIn("celeros.a", out.getvalue())
        self.assertIn("catalogo com token recusado", err.getvalue())


class TestFreeNamesBytes(unittest.TestCase):
    """free_names aceita bytes (snapshot do publish): os nomes livres saem do
    MESMO conteudo que sobe, nao de uma releitura do disco."""

    def test_bytes_e_path_mesmo_resultado(self):
        src = b"var local = 1;\nSiblingLe(w, local);\n"
        td = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, td, ignore_errors=True)
        p = Path(td) / "mod.js"
        p.write_bytes(src)
        self.assertEqual(H.free_names([src]), H.free_names([p]))
        self.assertIn("SiblingLe", H.free_names([src]))


class TestPublishSnapshotExtras(unittest.TestCase):
    """Os EXTRAS entram no snapshot junto com app.json/main.js: tetos,
    free-names e zip valem o conteudo que sobe. Antes so main/app.json eram
    snapshot — um modulo trocado no meio do publish (entre o validate e a
    leitura dos bytes) era validado de um jeito e subia de outro."""

    def _app(self, td, corpo_modulo):
        d = Path(td) / "App"
        d.mkdir()
        (d / "app.json").write_text(
            '{"name":"App","packageName":"celeros.extrasnap","version":"1.0.0",'
            '"api":30,"author":"t","description":"d"}', encoding="utf-8")
        (d / "main.js").write_text("var M = require('mod');\nSystem.delay(1);\n",
                                   encoding="utf-8")
        (d / "mod.js").write_text(corpo_modulo, encoding="utf-8")
        return d

    def test_validate_consome_o_modulo_do_snapshot(self):
        # modulo gordo no disco, magro no snapshot: a soma do teto e a do
        # conteudo que sobe (antes contava o disco e o zip levava o snapshot)
        with tempfile.TemporaryDirectory() as td:
            gordo = ("// " + "x" * 96 + "\n") * 700 + "Mod.fn = function () {};\n"
            d = self._app(td, gordo)
            _, _, js_sum_snap, _ = H.validate(
                d, strip=True,
                snapshot={"app.json": (d / "app.json").read_bytes(),
                          "main.js": (d / "main.js").read_bytes(),
                          "mod.js": b"Mod.fn = function () {};\n"})
            _, _, js_sum_disco, _ = H.validate(d, strip=True)
            self.assertLess(js_sum_snap, 200)
            self.assertGreater(js_sum_disco, 500)

    def test_extra_mutado_no_meio_do_publish_morre(self):
        from types import SimpleNamespace
        with tempfile.TemporaryDirectory() as td:
            d = self._app(td, "Mod.fn = function () {};\n")

            def mutando(folder, strip=True, snapshot=None):
                # lint-limpo: o que tem que pegar aqui e o TOCTOU do snapshot,
                # nao o lint (que le o disco e roda dentro do validate)
                (Path(folder) / "mod.js").write_text(
                    "Mod.fn = function () { return 42; };\n", encoding="utf-8")
            orig = H.validate

            def com_hook(folder, strip=True, snapshot=None):
                return mutando(folder, strip=strip, snapshot=snapshot) or \
                    orig(folder, strip=strip, snapshot=snapshot)
            H.validate = com_hook
            try:
                args = SimpleNamespace(dry=True, force=False, folders=[str(d)],
                                       no_strip=False, hub=None, token=None)
                msg = die_saida(lambda: H.cmd_publish(args))
            finally:
                H.validate = orig
            self.assertIn("mudaram durante o publish", msg)

    def test_extra_aparecido_no_meio_do_publish_morre(self):
        # arquivo NOVO na pasta entre o snapshot e a conferencia: a leitura
        # item a item estourava KeyError com traceback (agora e die claro)
        from types import SimpleNamespace
        with tempfile.TemporaryDirectory() as td:
            d = self._app(td, "Mod.fn = function () {};\n")

            def acrescenta(folder, strip=True, snapshot=None):
                (Path(folder) / "novo.js").write_text("var n = 1;\n",
                                                      encoding="utf-8")
            orig = H.validate

            def com_hook(folder, strip=True, snapshot=None):
                return acrescenta(folder, strip=strip, snapshot=snapshot) or \
                    orig(folder, strip=strip, snapshot=snapshot)
            H.validate = com_hook
            try:
                args = SimpleNamespace(dry=True, force=False, folders=[str(d)],
                                       no_strip=False, hub=None, token=None)
                msg = die_saida(lambda: H.cmd_publish(args))
            finally:
                H.validate = orig
            self.assertIn("mudaram durante o publish", msg)


class PublishPendingTest(unittest.TestCase):
    """O detector de "commitado mas nao publicado".

    Nasceu do buraco que o repo ja reconhecia e nao conseguia medir: os
    detectores antigos comparavam a versao DECLARADA com a do hub, entao uma
    tarde editando o main.js sem bumpar nao acusava nada. Aqui a comparacao e
    por CONTEUDO (md5 do main.js enxuto, o que o hub guarda).
    """

    def _app(self, td, name, version="1.0.0", code="M.x = 1;\n"):
        d = Path(td) / name
        d.mkdir(parents=True)
        (d / "app.json").write_text(json.dumps(
            {"packageName": name, "version": version}), encoding="utf-8")
        (d / "main.js").write_text(code, encoding="utf-8")
        return d

    def test_em_dia(self):
        with tempfile.TemporaryDirectory() as td:
            d = self._app(td, "a.b")
            hub = {"a.b": {"version": "1.0.0", "md5": sorted(H.app_js_md5s(d))[0]}}
            pend, ok = H.pending_apps(hub, [("a.b", d, {"version": "1.0.0"})])
        self.assertEqual(pend, [])
        self.assertEqual(ok, [("a.b", "1.0.0")])

    def test_conteudo_mudou_sem_bump(self):
        with tempfile.TemporaryDirectory() as td:
            d = self._app(td, "a.b")
            hub = {"a.b": {"version": "1.0.0", "md5": "0" * 32}}
            pend, ok = H.pending_apps(hub, [("a.b", d, {"version": "1.0.0"})])
        self.assertEqual(len(pend), 1)
        self.assertIn("conteudo mudou", pend[0][3])
        self.assertEqual(ok, [])

    def test_repo_a_frente_do_hub(self):
        with tempfile.TemporaryDirectory() as td:
            d = self._app(td, "a.b", version="1.1.0")
            hub = {"a.b": {"version": "1.0.0", "md5": sorted(H.app_js_md5s(d))[0]}}
            pend, _ = H.pending_apps(hub, [("a.b", d, {"version": "1.1.0"})])
        self.assertIn("bump sem publish", pend[0][3])

    def test_repo_atras_do_hub(self):
        with tempfile.TemporaryDirectory() as td:
            d = self._app(td, "a.b", version="0.9.0")
            hub = {"a.b": {"version": "1.0.0", "md5": ""}}
            pend, _ = H.pending_apps(hub, [("a.b", d, {"version": "0.9.0"})])
        self.assertIn("hub a frente", pend[0][3])

    def test_nunca_publicado(self):
        with tempfile.TemporaryDirectory() as td:
            d = self._app(td, "a.b")
            pend, _ = H.pending_apps({}, [("a.b", d, {"version": "1.0.0"})])
        self.assertIn("nunca publicado", pend[0][3])

    def test_sem_md5_no_hub_cai_para_versao(self):
        # catalogo antigo (sem md5): nao da para afirmar que o conteudo mudou,
        # e reprovar todo mundo seria ruido. A versao igual = em dia.
        with tempfile.TemporaryDirectory() as td:
            d = self._app(td, "a.b")
            pend, ok = H.pending_apps({"a.b": {"version": "1.0.0", "md5": ""}},
                                      [("a.b", d, {"version": "1.0.0"})])
        self.assertEqual(pend, [])
        self.assertEqual(len(ok), 1)

    def test_versao_nao_semver(self):
        with tempfile.TemporaryDirectory() as td:
            d = self._app(td, "a.b", version="beta")
            pend, _ = H.pending_apps({"a.b": {"version": "1.0.0", "md5": ""}},
                                     [("a.b", d, {"version": "beta"})])
        self.assertIn("nao semver", pend[0][3])

    def test_md5_aceita_o_modo_legado(self):
        # app publicado antes do jsmin: o hub guarda o md5 do strip antigo e
        # o app esta em dia — comparar so o modo canonico daria falso positivo
        with tempfile.TemporaryDirectory() as td:
            d = self._app(td, "a.b")
            modos = H.app_js_md5s(d)
            self.assertGreaterEqual(len(modos), 1)
            for modo in modos:
                pend, _ = H.pending_apps({"a.b": {"version": "1.0.0", "md5": modo}},
                                         [("a.b", d, {"version": "1.0.0"})])
                self.assertEqual(pend, [], f"modo {modo} deveria contar como em dia")


class BoardOnlyTest(unittest.TestCase):
    def test_overlay_de_placa_fica_de_fora_por_padrao(self):
        # apps de boards/<b>/data/apps entram pelo flash_data.sh, nao pelo hub
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            for rel in ("data/apps/Comum", "hub_apps/Hub", "open_apps/apps/Open", "boards/cyd/data/apps/Placa"):
                d = root / rel
                d.mkdir(parents=True)
                (d / "app.json").write_text(json.dumps(
                    {"packageName": rel.replace("/", "."), "version": "1.0.0"}))
            padrao = [n for n, _, _ in H.app_package_dirs(root)]
            com_placa = [n for n, _, _ in H.app_package_dirs(root, include_board_only=True)]
        self.assertEqual(len(padrao), 3, padrao)
        self.assertEqual(len(com_placa), 4, com_placa)
        self.assertTrue(any("Placa" in n for n in com_placa))
        self.assertFalse(any("Placa" in n for n in padrao))


class BumpTest(unittest.TestCase):
    def _app(self, td, version="1.0.0", with_cmake=False):
        d = Path(td) / "App"
        d.mkdir(parents=True)
        (d / "app.json").write_text(
            json.dumps({"packageName": "a.b", "version": version,
                        "changelog": "x"}, indent=2), encoding="utf-8")
        if with_cmake:
            (d / "CMakeLists.txt").write_text(
                'idf_component_register()\nset(PROJECT_VER "9.9.9")\n')
        return d

    def test_patch(self):
        with tempfile.TemporaryDirectory() as td:
            d = self._app(td)
            args = type("A", (), {"targets": [str(d)], "part": "patch",
                                  "dry_run": False})()
            with contextlib.redirect_stdout(io.StringIO()):
                H.cmd_bump(args)
            meta = json.loads((d / "app.json").read_text(encoding="utf-8"))
        self.assertEqual(meta["version"], "1.0.1")
        self.assertEqual(meta["changelog"], "x", "so a version muda")

    def test_minor_e_major(self):
        self.assertEqual(H._bump_semver("1.2.3", "minor"), "1.3.0")
        self.assertEqual(H._bump_semver("1.2.3", "major"), "2.0.0")
        self.assertEqual(H._bump_semver("1.2.3", "patch"), "1.2.4")

    def test_cmake_project_ver_junto(self):
        with tempfile.TemporaryDirectory() as td:
            d = self._app(td, with_cmake=True)
            args = type("A", (), {"targets": [str(d)], "part": "minor",
                                  "dry_run": False})()
            with contextlib.redirect_stdout(io.StringIO()):
                H.cmd_bump(args)
            cm = (d / "CMakeLists.txt").read_text()
            meta = json.loads((d / "app.json").read_text(encoding="utf-8"))
        self.assertEqual(meta["version"], "1.1.0")
        self.assertIn('set(PROJECT_VER "1.1.0")', cm)

    def test_dry_run_nao_escreve(self):
        with tempfile.TemporaryDirectory() as td:
            d = self._app(td)
            antes = (d / "app.json").read_text(encoding="utf-8")
            args = type("A", (), {"targets": [str(d)], "part": "patch",
                                  "dry_run": True})()
            with contextlib.redirect_stdout(io.StringIO()):
                H.cmd_bump(args)
            depois = (d / "app.json").read_text(encoding="utf-8")
        self.assertEqual(antes, depois)

    def test_versao_invalida_morre(self):
        with tempfile.TemporaryDirectory() as td:
            d = self._app(td, version="beta")
            args = type("A", (), {"targets": [str(d)], "part": "patch",
                                  "dry_run": False})()
            msg = die_saida(lambda: H.cmd_bump(args))
        # o campo existe mas nao e x.y.z: o bump para antes de escrever nada
        self.assertIn("version x.y.z", msg)

    def test_pasta_sem_app_json_morre(self):
        with tempfile.TemporaryDirectory() as td:
            args = type("A", (), {"targets": [td], "part": "patch",
                                  "dry_run": False})()
            msg = die_saida(lambda: H.cmd_bump(args))
        self.assertIn("sem app.json", msg)


if __name__ == "__main__":
    unittest.main()
