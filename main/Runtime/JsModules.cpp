// Modulos JS (API 23): require("nome") carrega <pasta do app>/nome.js.
//
// CommonJS enxuto: o fonte do modulo e compilado embrulhado como
//   function(module, exports, require){ ... }
// e executado com duk_pcall — o modulo popula module.exports (ou exports,
// alias criado junto) e o require devolve esse objeto. O require do corpo e
// o MESMO global, entao modulos requerem modulos (resolvidos sempre da
// pasta do app corrente, sem caminhos relativos).
//
// Linhas do erro: o wrapper abre NA MESMA linha do primeiro codigo do
// modulo e o JsStripper preserva quebras — o "line N" do Duktape bate com a
// linha N do arquivo do modulo.
//
// Cache no global stash de cada execucao do app ou servico. A entrada e gravada
// ANTES do eval (ciclo recebe exports parciais, padrao CommonJS) e
// atualizada DEPOIS (module.exports pode ter sido trocado). Falha de
// compile/eval remove a entrada — retry recarrega do disco.
//
// Dependencias compartilhadas (API 30): se o arquivo NAO esta na pasta do
// app e o deps.json dela referencia o nome, o require cai para o cache
// publico /local/modules/<nome>/<versao>/<nome>.js — a engine/fisica do
// hub instaladas pela loja. Precedencia da pasta local (vendoring) e o
// deps.json e gravado pelo installer (loja/celerctl) com a versao
// RESOLVIDA do range declarado no app.json; o GC do launcher (scanLocalApps)
// remove versoes sem app referenciando.
//
// Sem gate de permissao: e codigo do proprio app e a resolucao e restrita a
// s_appDir (nome [A-Za-z0-9_.-], sem "..", sem subpasta), entao o jail do FS
// nem entra. noteAppYield antes do eval renova a janela do exec-timeout
// (padrao do fix 4b5b9ce: carregar N modulos no boot nao pode virar
// RangeError).

#include "JsInternal.h"
#include "../Kernel/Core/CelerKernel.h"
#include "../Boards/Board.h"
#include "../Utils/JsStrip.h"
#include "../Utils/Mem.h"
#include "../FileSystem/FileSystem.h"
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include "esp_heap_caps.h"

// Pasta do app em execucao (dirname do main.js; vazia p/ .js avulso do
// shell). Alimentada pelo CelerKernel::runFile, lida pelo require.
std::string s_appDir;

namespace {

// O compile+eval do modulo roda dentro do pcall do app: cada nivel de
// require aninhado soma C-stack da task (20KB na CYD; pico medido do
// compile ~8,5KB). Teto explicito e baixo em vez de stack overflow.
constexpr int kMaxRequireDepth = 8;
int g_depth = 0;
// Deps compartilhadas do app corrente (deps.json resolvido no install). O
// deps.json guarda o FECHO transitivo — uma aventura da CelerGame passa de
// 19 modulos. Ate a API 43 o teto era 8 e o resto do fecho sumia (require
// "modulo nao encontrado"); API 44: 32. A tabela vive no heap SO enquanto
// o app tem deps (PSRAM primeiro): nenhuma RAM fixa na CYD.
constexpr int kMaxSharedDeps = 32;
struct SharedDep {
    char name[64];
    char ver[24];
};
// Tabela ATIVA (quem executa agora) e a SALVA durante o dispatch de um
// servico do svchost (jsDepsSvcBegin/jsDepsSvcEnd). A troca e so de ponteiro:
// o deps.json de cada ocupante e lido da flash UMA vez, na carga (runFile do
// app, jsDepsLoad do servico) — nunca dentro do callback. A tabela salva e
// emprestada (dono: o ocupante de fora); quem carrega/libera cada uma:
// jsLoadAppDeps (app) e jsDepsLoad/jsDepsFree (servico).
SharedDep* s_sharedDeps = nullptr;
int s_sharedDepCount = 0;
// Pilha de save do dispatch aninhado (top-level do loadService -> JS
// bloqueante -> present -> pump -> slot de outro servico): 1 nivel era
// sobrescrito pelo Begin interno e o End externo restaurava NULO. Profundidade
// real chega a 2; 4 sao cinta, o 5o reusa o slot 3 (inatingivel).
static SharedDep* s_savedDeps[4] = {nullptr, nullptr, nullptr, nullptr};
static int s_savedDepCount[4] = {0, 0, 0, 0};
static int s_savedDepsN = 0;

// Nome de modulo: [A-Za-z0-9_.-], 1..63 chars (sufixo ".js" opcional). O
// ponto entrou com as deps compartilhadas (identidade "celeros.engine");
// nome so de pontuacao ("..") e barrado na hora.
bool validModuleName(const char* s, size_t n) {
    if (n == 0 || n > 63) return false;
    bool hasAlnum = false;
    for (size_t i = 0; i < n; i++) {
        char c = s[i];
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
        if (!ok) return false;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) hasAlnum = true;
    }
    return hasAlnum;
}

// Versao de dep no path: so digitos e pontos ("1.0.0"), ao menos 1 digito.
bool validDepVersion(const char* s) {
    bool hasDigit = false;
    for (const char* p = s; *p; p++) {
        if (*p >= '0' && *p <= '9') { hasDigit = true; continue; }
        if (*p != '.') return false;
    }
    return hasDigit;
}

// Sem RAM para o arquivo aberto o fopen falha com ENOMEM, e o app via "modulo
// ausente" com o modulo no disco. O GC devolve o lixo do compile anterior.
FILE* openModule(duk_context* ctx, const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f && errno == ENOMEM) {
        duk_gc(ctx, 0);
        f = fopen(path, "rb");
    }
    return f;
}

// O buffer de leitura fica na pilha so durante a leitura. Nao o mantenha
// por nivel de require enquanto o Duktape compila e executa outros modulos.
[[gnu::noinline]] bool readModule(FILE* f, size_t size, char* out, size_t& len) {
    celer::JsStripper strip(out, size);
    char chunk[256];
    size_t got = 0;
    while (got < size) {
        const size_t left = size - got;
        const size_t n = fread(chunk, 1, left < sizeof(chunk) ? left : sizeof(chunk), f);
        if (n == 0) return false;
        strip.feed(chunk, n);
        got += n;
    }
    if (fgetc(f) != EOF || ferror(f)) return false;
    len = strip.finish();
    return len <= size;
}

const SharedDep* findSharedDep(const char* mod) {
    for (int i = 0; i < s_sharedDepCount; i++) {
        if (strcmp(s_sharedDeps[i].name, mod) == 0) return &s_sharedDeps[i];
    }
    return nullptr;
}

// Le o deps.json de appDir para a tabela dada (usado pelo app no runFile e
// pelo servico na carga). So memoria: pares em new nothrow, tabela em
// mem::alloc (PSRAM primeiro); sem RAM = tabela vazia (o require devolve o
// erro claro "modulo nao encontrado"/"reinstale o app").
void depsParseInto(const char* appDir, SharedDep** outDeps, int* outCount) {
    *outDeps = nullptr;
    *outCount = 0;
    if (appDir == nullptr || appDir[0] == '\0') return;
    std::string json = FileSystem::readTextFile((std::string(appDir) + "/deps.json").c_str());
    if (json.empty()) return;
    // pares no heap (32 x 2 std::string nao cabem com folga na pilha da
    // task do app, 20KB na CYD); sem memoria = sem deps (erro claro no require)
    JsonStringPair* pairs = new (std::nothrow) JsonStringPair[kMaxSharedDeps];
    if (!pairs) return;
    int n = FileSystem::parseJsonStringMap(json, pairs, kMaxSharedDeps);
    if (n > 0) {
        size_t sz = sizeof(SharedDep) * (size_t)n;
        *outDeps = (SharedDep*)mem::alloc(sz, mem::Want::Psram);
    }
    if (!*outDeps) n = 0;
    for (int i = 0; i < n && *outCount < kMaxSharedDeps; i++) {
        const char* nm = pairs[i].key.c_str();
        const char* vr = pairs[i].value.c_str();
        if (!validModuleName(nm, strlen(nm))) continue;
        if (!validDepVersion(vr) || strlen(vr) >= sizeof(SharedDep::ver)) continue;
        SharedDep& d = (*outDeps)[(*outCount)++];
        strncpy(d.name, nm, sizeof(d.name) - 1);
        d.name[sizeof(d.name) - 1] = '\0';
        strcpy(d.ver, vr);
    }
    delete[] pairs;
}

}  // namespace

// Identidade do servico no svchost (API 42): o dispatch do AppServices troca
// a pasta base do require() para a do servico corrente e restaura depois.
void jsModulesSetAppDir(const char* appDir) { s_appDir = appDir ? appDir : ""; }
const std::string& jsModulesGetAppDir() { return s_appDir; }

void jsLoadAppDeps(const char* appDir) {
    // Mapa nome->versao do deps.json (gravado pelo installer com a versao
    // RESOLVIDA do range do app.json). Chamado no runFile junto com o
    // s_appDir; sem pasta/deps.json = nenhuma dep (vendoring puro). So roda
    // fora de dispatch de servico (a tabela salva emprestada nao existe aqui).
    if (s_sharedDeps) {
        heap_caps_free(s_sharedDeps);
        s_sharedDeps = nullptr;
    }
    s_sharedDepCount = 0;
    depsParseInto(appDir, &s_sharedDeps, &s_sharedDepCount);
}

// ---- Tabela de deps por ocupante do svchost ----
// O servico carrega a SUA tabela na carga (jsDepsLoad, leitura de flash na
// task do pump — o mesmo contexto dos outros reads do loadService) e o
// dispatch (svcSlotBegin/svcSlotEnd) so troca ponteiro via jsDepsSvcBegin/
// jsDepsSvcEnd. Sem isto, require("celeros.engine") num servico resolvia
// contra a tabela do ULTIMO app em foreground (versao errada ou "modulo nao
// encontrado" no boot, antes do 1o app). Contrato JS inalterado: require
// sempre existiu no servico — o que muda e a tabela que ele consulta.

void jsDepsLoad(const char* appDir, void** table, int* count) {
    if (table == nullptr || count == nullptr) return;
    if (*table != nullptr) heap_caps_free(*table);
    depsParseInto(appDir, (SharedDep**)table, count);
}

void jsDepsFree(void** table) {
    if (table == nullptr || *table == nullptr) return;
    heap_caps_free(*table);
    *table = nullptr;
}

// Ativa a tabela do servico guardando a corrente (a do app). Emparelhado com
// jsDepsSvcEnd; o save e PILHA — o dispatch pode aninhar (callback/top-level
// de servico chama binding bloqueante -> present -> pump -> outro dispatch).
void jsDepsSvcBegin(const void* table, int count) {
    if (s_savedDepsN < 4) {
        s_savedDeps[s_savedDepsN] = s_sharedDeps;
        s_savedDepCount[s_savedDepsN] = s_sharedDepCount;
    }
    s_savedDepsN++;
    s_sharedDeps = (SharedDep*)table;
    s_sharedDepCount = count;
}

void jsDepsSvcEnd() {
    if (s_savedDepsN > 0) s_savedDepsN--;
    if (s_savedDepsN < 4) {
        s_sharedDeps = s_savedDeps[s_savedDepsN];
        s_sharedDepCount = s_savedDepCount[s_savedDepsN];
    }
}

// Prepara a pilha do modulo: [name stash cache] -> module, exports, path.
// Toda alocacao do Duktape entre a leitura do fonte e o compile mora aqui,
// sob duk_safe_call: sem RAM ela lanca, e o buffer nativo do fonte vazava ate
// o reboot. A entrada no cache e a ultima operacao: falha nao deixa rastro.
struct ModulePrep { const char* path; const char* key; };
static duk_ret_t modulePrepare(duk_context* ctx, void* udata) {
    const ModulePrep* p = (const ModulePrep*)udata;
    duk_push_object(ctx);                  // 3: module
    duk_push_object(ctx);                  // 4: exports (alias de module.exports)
    duk_push_string(ctx, p->path);         // 5: nome do arquivo para o compile
    duk_dup(ctx, 4);
    duk_put_prop_string(ctx, 3, "exports");
    duk_dup(ctx, 4);
    duk_put_prop_string(ctx, 2, p->key);   // cache parcial (ciclo CommonJS)
    return 3;
}

duk_ret_t JSBindings::js_require(duk_context* ctx) {
    duk_size_t nlen;
    const char* name = duk_require_lstring(ctx, 0, &nlen);
    if (nlen > 3 && memcmp(name + nlen - 3, ".js", 3) == 0) nlen -= 3;

    if (!validModuleName(name, nlen)) {
        // NAO ecoa o nome no duk_error: texto do app viraria format-string
        // (require("%d") = heap corrompido; padrao do guard duk_error)
        duk_error(ctx, DUK_ERR_ERROR,
                  "require: nome de modulo invalido (use [A-Za-z0-9_.-], sem caminho)");
    }
    if (s_appDir.empty()) {
        duk_error(ctx, DUK_ERR_ERROR,
                  "require: sem pasta de app (so funciona dentro de um app)");
    }

    // A chave preserva a pasta do app e o nome normalizado do modulo.
    char path[192];
    char cacheKey[sizeof(path) - 3];  // deixa espaco para ".js" no caminho
    const size_t dirLen = s_appDir.size();
    const size_t keyLen = dirLen + 1 + nlen;
    if (keyLen >= sizeof(cacheKey)) {
        duk_error(ctx, DUK_ERR_ERROR, "require: caminho de modulo longo demais");
    }
    memcpy(cacheKey, s_appDir.data(), dirLen);
    cacheKey[dirLen] = '/';
    const char* mod = cacheKey + dirLen + 1;
    memcpy(cacheKey + dirLen + 1, name, nlen);
    cacheKey[keyLen] = '\0';

    // Cada thread de servico tem seu proprio ambiente global. O heap
    // compartilhado sobreviveria ao stop e reteria os exports e closures
    // antigos na recarga. Pilha: [.. name(0) stash(1) cache(2)].
    duk_push_global_stash(ctx);
    duk_get_prop_string(ctx, -1, "modules");
    if (!duk_is_object(ctx, -1)) {
        duk_pop(ctx);
        duk_push_object(ctx);
        duk_dup(ctx, -1);
        duk_put_prop_string(ctx, -3, "modules");
    }
    // O retorno indica presenca mesmo se o modulo exportou undefined.
    if (duk_get_prop_lstring(ctx, 2, cacheKey, keyLen)) return 1;
    duk_pop(ctx);  // undefined da consulta sem resultado

    // Antes de ler e de gravar o cache: recusar depois deixava o exports
    // parcial memoizado, e o require seguinte devolvia o modulo vazio.
    if (g_depth >= kMaxRequireDepth) {
        duk_error(ctx, DUK_ERR_ERROR,
                  "require: profundidade maxima (ciclo sem caso base?)");
    }

    char err[160];
    memcpy(path, cacheKey, keyLen);
    memcpy(path + keyLen, ".js", 4);

    // Le o fonte ja enxuto (JsStripper: linhas preservadas). O
    // wrapper abre na mesma linha do primeiro codigo do modulo.
    static const char kWrapA[] = "function(module,exports,require){";
    const size_t pre = sizeof(kWrapA) - 1;
    FILE* f = openModule(ctx, path);
    if (!f) {
        // Dep compartilhada (API 30): arquivo nao esta na pasta do app e o
        // deps.json referencia o nome -> cache publico do hub em
        // /local/modules/<nome>/<versao>/ (instalado pela loja)
        const SharedDep* dep = findSharedDep(mod);
        if (dep) {
            snprintf(path, sizeof(path), "/local/modules/%s/%s/%s.js",
                     dep->name, dep->ver, dep->name);
            f = openModule(ctx, path);
        }
        if (!f && errno == ENOMEM) duk_error(ctx, DUK_ERR_ERROR, "require: sem memoria p/ o modulo");
        if (!f) {
            if (dep)
                snprintf(err, sizeof(err),
                         "require: dependencia %s %s ausente — reinstale o app pela loja",
                         dep->name, dep->ver);
            else
                snprintf(err, sizeof(err), "require: modulo nao encontrado: %s.js", mod);
            jsThrowMsg(ctx, DUK_ERR_ERROR, err);
        }
    }
    fseek(f, 0, SEEK_END);
    long fsz = ftell(f);
    fseek(f, 0, SEEK_SET);
    // Teto: modulo enorme no compile do Duktape vira fatal (reboot). 256 KB
    // cobre o engine; acima disso o app ve o erro em vez de derrubar o OS.
    if (fsz > 256 * 1024) {
        fclose(f);
        snprintf(err, sizeof(err), "require: modulo %s acima de 256 KB", mod);
        jsThrowMsg(ctx, DUK_ERR_ERROR, err);
    }
    const size_t need = fsz < 0 ? 0 : pre + (size_t)fsz + 2;
    char* src = nullptr;
    uint32_t caps = MALLOC_CAP_DEFAULT;
    // Sem PSRAM o fonte vai para a IRAM acessivel a byte, como o main.js: a
    // DRAM fica para o bytecode e para o Wi-Fi.
    if (need && !Board::profile().hasPsram) {
        src = (char*)heap_caps_malloc(need, MALLOC_CAP_IRAM_8BIT);
        if (src) caps = MALLOC_CAP_IRAM_8BIT;
    }
    if (need && !src) src = (char*)malloc(need);
    if (!src) {
        fclose(f);
        duk_error(ctx, DUK_ERR_ERROR, "require: sem memoria p/ o modulo");
    }
    size_t len = 0;
    const bool complete = readModule(f, (size_t)fsz, src + pre, len);
    fclose(f);
    if (!complete) {
        free(src);
        duk_error(ctx, DUK_ERR_ERROR, "require: leitura incompleta do modulo");
    }
    src[pre + len] = '\n';
    src[pre + len + 1] = '}';
    const size_t srcLen = pre + len + 2;
    memcpy(src, kWrapA, pre);
    // O bloco nasceu do tamanho CRU. Enxugar devolve o miolo ao heap antes
    // do compile (pico = fonte enxuto + bytecode, nao o arquivo com comentario).
    if (srcLen < pre + (size_t)fsz + 2) {
        char* shrunk = (char*)heap_caps_realloc(src, srcLen, caps);
        if (shrunk != nullptr) src = shrunk;
    }

    ModulePrep prep{path, cacheKey};
    duk_int_t rc = duk_safe_call(ctx, modulePrepare, &prep, 0, 3);
    if (rc != DUK_EXEC_SUCCESS) {
        free(src);
        duk_pop_2(ctx);          // os dois undefined que completam os 3 retornos
        return duk_throw(ctx);
    }

    // compile: [name stash cache module(3) exports(4) path(5)] -> fn no topo.
    // DUK_COMPILE_FUNCTION: o fonte E uma expressao de funcao. Com flags 0
    // (programa) o Duktape le "function(" como DECLARACAO sem nome e lanca
    // "SyntaxError: function name required" — todo require falhava no
    // aparelho (o harness Node nao compila com o Duktape e nao via isso).
    rc = duk_pcompile_lstring_filename(ctx, DUK_COMPILE_FUNCTION, src, srcLen);
    free(src);  // bytecode no heap: o fonte sai antes do eval
    if (rc != 0) {
        // a entrada parcial foi gravada sob cacheKey (pasta + nome): apagar
        // "mod" nao removia nada e o retry devolvia exports quebrado
        duk_del_prop_string(ctx, 2, cacheKey);  // falha nao memoiza
        return duk_throw(ctx);             // erro de sintaxe propagado ao app
    }
    // fn(5) -> vira idx 3, acima de module/exports; require por ultimo:
    // pcall(3) chama fn(module, exports, require)
    duk_insert(ctx, 3);
    duk_get_global_string(ctx, "require");
    // preserva o module ABAIXO da chamada p/ ler o exports final depois
    duk_dup(ctx, 4);      // module ref
    duk_insert(ctx, 3);   // [module(3) fn(4) module(5) exports(6) require(7)]

    g_depth++;
    CelerKernel::noteAppYield();  // eval do modulo = bytecode: renova a janela
    rc = duk_pcall(ctx, 3);
    g_depth--;
    if (rc != 0) {
        // memoizacao parcial vive sob cacheKey (pasta + nome), nao sob "mod":
        // a chave errada deixava exports quebrado no cache e o retry
        // devolvia o objeto pela metade em vez de reavaliar do disco
        duk_del_prop_string(ctx, 2, cacheKey);  // retry recarrega do disco
        return duk_throw(ctx);             // erro do modulo propagado ao app
    }
    duk_pop(ctx);  // resultado do eval (undefined) nao interessa

    // cache e retorno = module.exports FINAL (o modulo pode ter trocado)
    duk_get_prop_string(ctx, 3, "exports");  // final
    duk_dup(ctx, 4);
    duk_put_prop_string(ctx, 2, cacheKey);   // cache atualizado (pasta/nome)
    return 1;
}
