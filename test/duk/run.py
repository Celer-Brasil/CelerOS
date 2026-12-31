#!/usr/bin/env python3
"""Testes de bindings no Duktape REAL (host).

O harness Node (test/js_harness) emula a API em JS: nao compila com o
Duktape do firmware, entao diferencas de engine passam despercebidas (ex.:
o require() compilava o wrapper como PROGRAMA e o Duktape recusava
"function(" sem nome — todo require falhava no aparelho com os testes
verdes). Aqui o corpo de JSBindings::js_require e extraido VERBATIM de
main/Runtime/JsModules.cpp, compilado contra components/duktape/duktape.c
(mesma config do firmware) + o JsStripper real, e roda a fixture
test/js_harness/fixtures/modapp com as mesmas expectativas do harness.

Uso: python3 test/duk/run.py   (precisa de gcc/g++; ~20 s na 1a vez,
o duktape.o fica em cache em test/duk/.build)
"""
import os
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
BUILD = os.path.join(os.path.dirname(__file__), '.build')
DUK = os.path.join(ROOT, 'components', 'duktape')
FIXTURE = os.path.join(ROOT, 'test', 'js_harness', 'fixtures', 'modapp')

EXPECT = [
    'nota: tocando alerta',
    'dobra: 42',
    'beep: beep p/tocando x',
    'loads: 1', 'loads pos-cache: 1',
    'deep: profundo',
    'ciclo: parcial-ok',
    'quebrado capturado',
    'fantasma capturado',
]

DRIVER = r'''
#include <cstdio>
#include <cstdlib>
#include <cerrno>
#include <fcntl.h>
#include <cstring>
#include <string>
#include "duktape.h"
#include "Utils/JsStrip.h"
#include "Utils/JsonMap.h"
#include "Utils/JsThrow.h"
// shim do FileSystem (o require le o deps.json desde a API 30): mesmo
// parser do firmware (Utils/JsonMap.h), leitura por stdio
namespace FileSystem {
inline std::string readTextFile(const char* p) {
    std::string s; FILE* f = fopen(p, "rb"); if (!f) return s;
    char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
    fclose(f); return s;
}
inline int parseJsonStringMap(const std::string& j, JsonStringPair* o, int m) {
    return celer::parseJsonStringMap(j, o, m);
}
}
// shim do heap do IDF (API 44: a tabela de deps vive no heap so com deps)
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
// Donos nativos do require: todo malloc do corpo passa por aqui
static int s_native = 0;
static void* natAlloc(size_t n) { ++s_native; return malloc(n); }
static void natFree(void* p) { if (p) --s_native; free(p); }
#define malloc natAlloc
#define free natFree
inline void* heap_caps_malloc(size_t n, unsigned) { return malloc(n); }
inline void heap_caps_free(void* p) { free(p); }
#define MALLOC_CAP_DEFAULT 4
#define MALLOC_CAP_IRAM_8BIT 8
inline void* heap_caps_realloc(void* p, size_t n, unsigned) { return realloc(p, n); }
namespace Board { struct P { bool hasPsram; }; inline P profile() { return {false}; } }
// shim do mem::alloc (main/Utils/Mem.h e firmware-only: inclui esp_heap_caps.h)
namespace mem {
enum class Want : unsigned { Internal, Psram, Any };
inline void* alloc(size_t n, Want, Want = Want::Any) { return malloc(n); }
}
extern "C" duk_bool_t celer_exec_timeout_check(void* udata) { (void)udata; return 0; }
namespace CelerKernel { inline void noteAppYield() {} }
std::string s_appDir;
%BODY%
#undef malloc
#undef free
// Falta de RAM no pedido numero s_failAt e em todos os seguintes (o Duktape
// roda o GC e repete), ate o fim da chamada protegida.
static int s_failAt = 0, s_count = 0;
static bool refuse() { return s_failAt && ++s_count >= s_failAt; }
static void* oomAlloc(void*, duk_size_t n) { return n && !refuse() ? malloc(n) : nullptr; }
static void* oomRealloc(void*, void* p, duk_size_t n) {
    if (!n) { free(p); return nullptr; }
    return refuse() ? nullptr : realloc(p, n);
}
static void oomFree(void*, void* p) { free(p); }
static int openFiles() {
    int n = 0;
    for (int fd = 3; fd < 64; ++fd) n += fcntl(fd, F_GETFD) != -1;
    return n;
}
static int oomTest() {
    const int files = openFiles();
    for (int at = 1; at < 100000; ++at) {
        duk_context* ctx = duk_create_heap(oomAlloc, oomRealloc, oomFree, nullptr, nullptr);
        duk_push_c_lightfunc(ctx, js_require, 1, 1, 0);
        duk_put_global_string(ctx, "require");
        s_count = 0;
        s_failAt = at;
        const bool ok = duk_peval_string(ctx, "require('a')") == 0;
        const bool reached = s_count >= at;
        s_failAt = 0;
        if (s_native || openFiles() != files) {
            printf("VAZOU no pedido %d: %d bloco(s), %d arquivo(s)\n", at, s_native, openFiles() - files);
            return 1;
        }
        // com a RAM de volta o mesmo heap carrega o modulo inteiro
        if (duk_peval_string(ctx, "require('a').v === 42 && require('b').w === 7") != 0 || !duk_get_boolean(ctx, -1)) {
            printf("CACHE PARCIAL depois do pedido %d\n", at);
            return 1;
        }
        duk_destroy_heap(ctx);
        if (ok && !reached) { printf("oom ok %d\n", at - 1); return 0; }
    }
    return 1;
}
static duk_ret_t print(duk_context* ctx) { printf("%s\n", duk_safe_to_string(ctx, 0)); return 0; }
static duk_ret_t exitApp(duk_context* ctx) { return duk_error(ctx, DUK_ERR_ERROR, "app exit"); }
static duk_context* service(duk_context* heap) {
    duk_push_thread_new_globalenv(heap);
    auto* ctx = duk_get_context(heap, -1);
    duk_push_c_lightfunc(ctx, js_require, 1, 1, 0);
    duk_put_global_string(ctx, "require");
    return ctx;
}
static int serviceCache() {
    duk_context* heap = duk_create_heap_default();
    auto* other = service(heap);
    if (duk_peval_string(other, "require('dep.local').v = 7")) return 1;
    for (int i = 0; i < 10; ++i) {
        auto* ctx = service(heap);
        if (duk_peval_string(ctx, "var m = require('dep.local');"
            "if ('v' in m || m !== require('dep.local.js')) throw Error('cache antigo'); m.v = 9;"))
            return 2;
        duk_pop(heap);
        duk_gc(heap, 0);
    }
    if (duk_peval_string(other, "if (require('dep.local').v !== 7) throw Error('perdeu estado');"))
        return 3;
    duk_destroy_heap(heap);
    return 0;
}
int main(int argc, char** argv) {
    s_appDir = argv[1];
    if (argc > 2 && !strcmp(argv[2], "services")) return serviceCache();
    if (argc > 2) return oomTest();
    duk_context* ctx = duk_create_heap_default();
    duk_push_c_lightfunc(ctx, js_require, 1, 1, 0);
    duk_put_global_string(ctx, "require");
    duk_push_object(ctx);
    duk_push_c_lightfunc(ctx, print, 1, 1, 0);
    duk_put_prop_string(ctx, -2, "print");
    duk_push_c_lightfunc(ctx, exitApp, 0, 0, 0);
    duk_put_prop_string(ctx, -2, "exitApp");
    duk_put_global_string(ctx, "System");
    std::string src;
    FILE* f = fopen((s_appDir + "/main.js").c_str(), "rb");
    if (!f) return 2;
    char b[8192];
    size_t n;
    // leitura INTEIRA (um fread de 8KB truncava em silencio um main.js
    // maior: o teste passaria com metade do programa)
    while ((n = fread(b, 1, sizeof(b), f)) > 0) src.append(b, n);
    fclose(f);
    if (duk_peval_lstring(ctx, src.data(), src.size()) != 0) {
        const char* e = duk_safe_to_string(ctx, -1);
        if (strstr(e, "app exit") == nullptr) printf("ERRO: %s\n", e);
    }
    duk_destroy_heap(ctx);
    return 0;
}
'''


# ---- travanco da lista de builtins do app_lint (mesma prova) -------------
# O tools/app_lint/lint.js bana metodos ES6 "ausentes no device" a partir da
# MESMA probe (typeof X contra o duktape.c deste repo com a config do
# firmware). Se o Duktape/config subir e um item da lista AUSENTE passar a
# existir (ou um da lista PRESENTE sumir), o lint ficou mentindo — este teste
# falha e a tabela do lint tem que ser revisada no mesmo commit.
BUILTINS_AUSENTE = [
    "Array.from", "Array.of",
    "Object.values", "Object.entries", "Object.fromEntries",
    "Object.getOwnPropertyDescriptors", "Object.hasOwn",
    "String.raw",
    "Math.fround", "Math.sinh", "Math.cosh", "Math.tanh", "Math.expm1",
    "Math.log1p", "Math.asinh", "Math.acosh", "Math.atanh",
    "Number.toInteger",
    "Array.prototype.includes", "Array.prototype.find", "Array.prototype.findIndex",
    "Array.prototype.findLast", "Array.prototype.findLastIndex",
    "Array.prototype.fill", "Array.prototype.copyWithin",
    "Array.prototype.keys", "Array.prototype.values", "Array.prototype.entries",
    "Array.prototype.flat", "Array.prototype.flatMap", "Array.prototype.at",
    "Array.prototype.toSorted", "Array.prototype.toReversed", "Array.prototype.group",
    "String.prototype.padStart", "String.prototype.padEnd",
    "String.prototype.trimStart", "String.prototype.trimEnd",
    "String.prototype.trimLeft", "String.prototype.trimRight",
    "String.prototype.replaceAll", "String.prototype.matchAll",
    "String.prototype.normalize",
    "String.prototype.at",
    "WeakSet", "Map", "Set", "WeakMap", "Promise", "Symbol",
]
# O lint NAO bana (sao suportados pelo build): se um deles sumir do device,
# apps que o lint deixa passar comecam a quebrar em runtime.
BUILTINS_PRESENTE = [
    "Object.assign", "Object.setPrototypeOf", "Object.getOwnPropertySymbols",
    "Number.isInteger", "Number.parseFloat", "Number.parseInt",
    "Array.isArray",
    "String.prototype.includes", "String.prototype.startsWith",
    "String.prototype.endsWith", "String.prototype.repeat",
    "String.fromCodePoint", "String.prototype.codePointAt",
    "Math.trunc", "Math.sign", "Math.clz32", "Math.log2", "Math.log10",
    "Math.hypot", "Math.cbrt", "Math.imul",
    "JSON.stringify", "Date.now", "Function.prototype.bind",
]

BUILTINS_C = r'''
#include <stdio.h>
#include <string.h>
#include "duktape.h"
duk_bool_t celer_exec_timeout_check(void *udata) { (void)udata; return 0; }
static const char *AUSENTE[] = { %S_AUSENTE% NULL };
static const char *PRESENTE[] = { %S_PRESENTE% NULL };
int main(void) {
    duk_context *ctx = duk_create_heap_default();
    int fails = 0;
    for (int i = 0; AUSENTE[i]; i++) {
        char buf[128];
        snprintf(buf, sizeof buf, "typeof %s", AUSENTE[i]);
        if (duk_peval_string(ctx, buf) != 0) { printf("FALHA: %s nao avalia\n", AUSENTE[i]); duk_pop(ctx); fails++; continue; }
        if (strcmp(duk_get_string(ctx, -1), "undefined") != 0) {
            printf("FALHA: %s EXISTE no device — atualize BANNED_* de tools/app_lint/lint.js\n", AUSENTE[i]);
            fails++;
        }
        duk_pop(ctx);
    }
    for (int i = 0; PRESENTE[i]; i++) {
        char buf[128];
        snprintf(buf, sizeof buf, "typeof %s", PRESENTE[i]);
        if (duk_peval_string(ctx, buf) != 0) { printf("FALHA: %s nao avalia\n", PRESENTE[i]); duk_pop(ctx); fails++; continue; }
        if (strcmp(duk_get_string(ctx, -1), "undefined") == 0) {
            printf("FALHA: %s SUMIU do device — apps lintados com ele quebram em runtime\n", PRESENTE[i]);
            fails++;
        }
        duk_pop(ctx);
    }
    duk_destroy_heap(ctx);
    printf("builtins: %d divergencia(s)\n", fails);
    return fails ? 1 : 0;
}
'''


def run_builtins(duk_o):
    """Compila (rapido; duktape.o vem do cache) e roda a probe de builtins."""
    inc = os.path.join(BUILD, 'inc')
    drv = os.path.join(BUILD, 'builtins_test.c')
    au = "".join('"%s", ' % s for s in BUILTINS_AUSENTE)
    pr = "".join('"%s", ' % s for s in BUILTINS_PRESENTE)
    open(drv, 'w').write(BUILTINS_C.replace('%S_AUSENTE%', au).replace('%S_PRESENTE%', pr))
    exe = os.path.join(BUILD, 'builtins_test')
    run(['gcc', '-std=c11', '-O0', '-w', '-I', inc, '-I', DUK, '-o', exe, drv, duk_o, '-lm'])
    return run([exe])


def extract_require():
    s = open(os.path.join(ROOT, 'main', 'Runtime', 'JsModules.cpp')).read()
    body = s[s.index('namespace {'):]
    body = body.replace('#include "esp_heap_caps.h"', '')
    body = body.replace('duk_ret_t JSBindings::js_require(duk_context* ctx) {',
                        'static duk_ret_t js_require(duk_context* ctx) {')
    return body


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.stderr.write(r.stdout + r.stderr)
        sys.exit('falha: ' + ' '.join(cmd[:3]))
    return r.stdout


def run_cache(exe):
    # O getter do Duktape distingue chave ausente de exports undefined.
    # Confere tambem a normalizacao do nome e a remocao no erro de eval.
    with tempfile.TemporaryDirectory() as folder:
        modules = {
            'vazio.js': '++loads; module.exports = undefined;',
            'dep.local.js': 'module.exports = {};',
            # A barra do comentario e o asterisco caem em blocos distintos.
            'partido.js': ' ' * 255 + '/*' + 'x' * 512 + '*/ module.exports = require("interno");',
            'interno.js': 'module.exports = function() { return /a  b/.test("a  b"); };',
            'retry.js': 'if (++tries === 1) throw Error("falha"); module.exports = 42;',
            'main.js': r'''
                var loads = 0, tries = 0;
                if (!require("partido")()) throw Error("leitura em blocos");
                var dep = require("dep.local.js");
                for (var i = 0; i < 1000; ++i) {
                    if (require("dep.local") !== dep) throw Error("identidade");
                    if (require(i % 2 ? "vazio" : "vazio.js") !== undefined) throw Error("valor");
                }
                if (loads !== 1) throw Error("recarga");
                try { require("retry.js"); } catch (e) {}
                if (require("retry") !== 42 || tries !== 2) throw Error("retry");
                try { require("vazio\x00x"); } catch (e) { System.print("cache OK"); }
            ''',
        }
        for name, src in modules.items():
            with open(os.path.join(folder, name), 'w') as f:
                f.write(src)
        result = run([exe, folder])
        if result.strip() != 'cache OK':
            sys.exit('falha no cache de modulos: ' + result)
        run([exe, folder, 'services'])
        print('  PASS  require: recarga limpa sem invalidar o servico vizinho')


def run_oom(exe):
    # Falta de RAM em cada alocacao do require: nada nativo vaza e o cache
    # nao guarda modulo pela metade.
    with tempfile.TemporaryDirectory() as folder:
        for name, src in (('a.js', 'exports.v = 6 * require("b").w;'), ('b.js', 'exports.w = 7;')):
            with open(os.path.join(folder, name), 'w') as f:
                f.write(src)
        out = subprocess.run([exe, folder, 'oom'], capture_output=True, text=True)
        if out.returncode or 'oom ok' not in out.stdout:
            sys.exit('FAIL require sem RAM: %s%s' % (out.stdout, out.stderr))
        print('  PASS  require sem RAM: %s pontos de falha, sem vazamento' % out.stdout.split()[-1])


def run_stack(inc, duk_c):
    # Pilha de task (nao a de megabytes do host): recursao funda tem que virar
    # RangeError, e o GC tem que terminar.
    exe = os.path.join(BUILD, 'stack_test')
    duk_o = os.path.join(BUILD, 'duktape_stack.o')
    if not os.path.exists(duk_o) or os.path.getmtime(duk_o) < os.path.getmtime(duk_c):
        run(['gcc', '-c', '-O1', '-w', '-DCELER_STACK_RESERVE=16384', '-I', inc, '-I', DUK, '-o', duk_o, duk_c])
    run(['g++', '-std=c++17', '-O1', '-I', inc, '-I', DUK, os.path.join(ROOT, 'test', 'duk', 'stack.cpp'),
         duk_o, '-o', exe, '-lm', '-lpthread'])
    out = subprocess.run([exe], capture_output=True, text=True)
    if out.returncode:
        sys.exit('FAIL pilha nativa (rc=%d): %s%s' % (out.returncode, out.stdout, out.stderr))
    print('  PASS  pilha nativa: JSON, regexp, compilador, callbacks e GC sem estouro')


def run_heap_caps():
    # Mesma politica de alocacao do firmware, com leitura de heap controlada.
    with open(os.path.join(ROOT, 'main', 'Kernel', 'Core', 'CelerKernel.cpp')) as f:
        src = f.read()
    start = src.rindex('#if CONFIG_CELEROS_A2DP', 0, src.index('static constexpr size_t kInternalReserve'))
    end = src.index('\n}', src.index('static void duk_caps(', start)) + 2
    with open(os.path.join(BUILD, 'heap_caps_body.inc'), 'w') as f:
        f.write(src[start:end])
    exe = os.path.join(BUILD, 'heap_caps_test')
    for a2dp, js_psram in ((0, 0), (1, 0), (0, 1)):
        run(['g++', '-std=c++17', '-O2', '-I', BUILD, '-DCONFIG_CELEROS_A2DP=%d' % a2dp,
             '-DCONFIG_CELEROS_JS_HEAP_PSRAM=%d' % js_psram,
             os.path.join(ROOT, 'test', 'duk', 'heap_caps.cpp'), '-o', exe])
        run([exe])


def run_code_flash(exe, drv, inc, duk_c):
    """prototype sob demanda e bytecode fora da RAM (placas sem PSRAM)."""
    log = os.path.join(BUILD, 'codelog')
    run(['g++', '-std=c++17', '-O2', '-Wall', '-Wextra', '-I', os.path.join(ROOT, 'main'),
         os.path.join(ROOT, 'test', 'duk', 'codelog.cpp'), '-o', log])
    run([log])
    duk_o = os.path.join(BUILD, 'duktape_flash.o')
    if not os.path.exists(duk_o) or os.path.getmtime(duk_o) < os.path.getmtime(duk_c):
        run(['gcc', '-c', '-O1', '-w', '-DCELER_DUK_CODE_FLASH=1', '-I', inc, '-I', DUK, '-o', duk_o, duk_c])
    flash = os.path.join(BUILD, 'require_test_flash')
    run(['g++', '-std=c++17', '-O0', '-w', '-I', inc, '-I', DUK, '-I', os.path.join(ROOT, 'main'), '-o', flash,
         drv, os.path.join(ROOT, 'test', 'duk', 'codeflash_shim.cpp'), duk_o, '-lm'])
    proto = os.path.join(ROOT, 'test', 'duk', 'proto')
    for e in (exe, flash):
        out = run([e, proto])
        if 'prototype ok' not in out or 'ERRO' in out:
            raise SystemExit('FAIL prototype sob demanda (%s): %s' % (os.path.basename(e), out))
    if run([flash, FIXTURE]) != run([exe, FIXTURE]):
        raise SystemExit('FAIL bytecode na flash mudou a saida da fixture')
    print('  PASS  prototype sob demanda: 23 casos, bytecode na RAM e na flash')
    print('  PASS  CodeLog: reuso, log cheio, queda de energia em 211 pontos e lixo')


def main():
    os.makedirs(BUILD, exist_ok=True)
    inc = os.path.join(BUILD, 'inc')
    os.makedirs(inc, exist_ok=True)
    open(os.path.join(inc, 'sdkconfig.h'), 'w').close()  # duk_config.h inclui
    duk_o = os.path.join(BUILD, 'duktape.o')
    # mesma fonte do firmware: duktape.c + celeros_patch.py
    patch = os.path.join(DUK, 'celeros_patch.py')
    duk_src = os.path.join(DUK, 'duktape.c')
    duk_c = os.path.join(BUILD, 'duktape_celer.c')
    if not os.path.exists(duk_c) or os.path.getmtime(duk_c) < max(map(os.path.getmtime, (patch, duk_src))):
        run([sys.executable, patch, duk_src, duk_c])
    duk_inputs = [duk_c, os.path.join(DUK, 'duktape.h'), os.path.join(DUK, 'duk_config.h')]
    if not os.path.exists(duk_o) or os.path.getmtime(duk_o) < max(map(os.path.getmtime, duk_inputs)):
        run(['gcc', '-c', '-O1', '-w', '-I', inc, '-I', DUK, '-o', duk_o, duk_c])
    exe = os.path.join(BUILD, 'speech_test')
    run(['g++', '-std=c++17', '-O2', '-I', inc, '-I', DUK, '-I', os.path.join(ROOT, 'main'),
         os.path.join(ROOT, 'test', 'duk', 'speech.cpp'), duk_o, '-o', exe])
    run([exe])
    print('  PASS  AI.speak e AI.transcribe: voz, texto, idioma e limite do WAV')
    exe = os.path.join(BUILD, 'toint32')
    run(['gcc', '-O2', '-w', '-I', BUILD, '-I', inc, '-I', DUK,
         os.path.join(ROOT, 'test', 'duk', 'toint32.c'), '-o', exe, '-lm'])
    run([exe])
    print('  PASS  ToInt32 por bits igual ao algoritmo do Duktape (10M valores)')
    drv = os.path.join(os.path.dirname(__file__), '.build', 'require_test.cpp')
    open(drv, 'w').write(DRIVER.replace('%BODY%', extract_require()))
    exe = os.path.join(BUILD, 'require_test')
    run(['g++', '-std=c++17', '-O0', '-w', '-I', inc, '-I', DUK,
         '-I', os.path.join(ROOT, 'main'), '-o', exe, drv, duk_o, '-lm'])
    out = run([exe, FIXTURE])

    fails = 0
    print('Duktape real: require() (main/Runtime/JsModules.cpp)')
    ok = 'ERRO:' not in out
    print(('  PASS  ' if ok else '  FAIL  ') + 'fixture roda sem erro' + ('' if ok else '  << ' + out.strip()))
    fails += 0 if ok else 1
    for want in EXPECT:
        hit = want in out
        print(('  PASS  ' if hit else '  FAIL  ') + 'require: ' + want)
        fails += 0 if hit else 1
    run_cache(exe)
    print('  PASS  require: identidade, undefined, sufixo .js, retry e nome invalido')
    run_oom(exe)
    run_stack(inc, duk_c)
    run_code_flash(exe, drv, inc, duk_c)
    run_heap_caps()
    print('  PASS  alocador: consultas de heap, transbordo e retorno a DRAM')

    # travanco da tabela de builtins do app_lint (a lista "ausente no device"
    # tem que continuar verdadeira no build real deste repo)
    print('Duktape real: builtins ES6 x tabela do app_lint')
    bout = run_builtins(duk_o)
    for line in bout.splitlines():
        if line.startswith('FALHA:'):
            fails += 1
            print('  FAIL  ' + line[len('FALHA:'):].strip())
        elif line.startswith('builtins:'):
            n = int(line.split()[1])
            print(('  PASS  ' if n == 0 else '  FAIL  ') +
                  'tabela do lint bate com o device (%d metodos ausentes, %d presentes)' %
                  (len(BUILTINS_AUSENTE), len(BUILTINS_PRESENTE)))

    # Dois heaps com os alocadores e o interrupt do kernel, sem o IDF.
    with open(os.path.join(ROOT, 'main', 'Kernel', 'Core', 'CelerKernel.cpp')) as src:
        kernel = src.read()
    with open(os.path.join(BUILD, 'health_body.inc'), 'w') as body:
        for sig in ('static celer::ExecWindow ', 'static celer::AppMemory ',
                    'static uint32_t s_svcAllocFailures ', 'static uint8_t s_refused ',
                    'static constexpr size_t kSystemFloor '):
            start = kernel.index(sig)
            body.write(kernel[start:kernel.index('\n', start) + 1])
        for sig in ('void CelerKernel::noteAppYield()', 'extern "C" duk_bool_t celer_exec_timeout_check(',
                    'static void noteOom(', 'static void trackBlock(', 'static bool lastResort(',
                    'static bool underFloor(',
                    'static void *my_alloc(',
                    'static void *my_realloc(', 'static void my_free(void *udata,'):
            start = kernel.index(sig)
            body.write(kernel[start:kernel.index('\n}', start) + 2] + '\n')
    exe = os.path.join(BUILD, 'health_test')
    run(['g++', '-std=c++17', '-O2', '-I', inc, '-I', DUK, '-I', BUILD,
         os.path.join(ROOT, 'test', 'duk', 'health.cpp'), duk_o, '-o', exe])
    run([exe])
    print('  PASS  timeout e alocacoes isolados entre app e servico')

    # Duktape, roteamento de alocacoes e escolha de servico reais. Apenas
    # o hardware, o relogio e as interfaces do host ficam simulados.
    with open(os.path.join(ROOT, 'main', 'Kernel', 'AppServices.cpp')) as src:
        services = src.read()
    for name, sig, end in [('alloc', 'AppServices::ServiceArena s_arena;', '\n#endif'),
                           ('reclaim', 'bool reclaim(size_t request)', '\n#endif')]:
        start = services.index(sig)
        with open(os.path.join(BUILD, 'service_' + name + '.inc'), 'w') as body:
            body.write(services[start:services.index(end, start)])
    mocks = os.path.join(BUILD, 'memory_inc')
    os.makedirs(mocks, exist_ok=True)
    for header in ('multi_heap.h', 'esp_heap_caps.h'):
        open(os.path.join(mocks, header), 'w').close()
    exe = os.path.join(BUILD, 'memory_test')
    run(['g++', '-std=c++17', '-O2', '-I', mocks, '-I', inc, '-I', DUK, '-I', BUILD,
         os.path.join(ROOT, 'test', 'duk', 'memory.cpp'), duk_o, '-o', exe])
    run([exe])
    print('  PASS  memoria: falhas, arenas, selecao e retomada de servicos')

    # Compila o corpo real com millis/WDT de host (os includes de IDF ficam fora).
    timers = os.path.join(ROOT, 'main', 'Runtime', 'JsTimers.cpp')
    with open(timers) as src, open(os.path.join(BUILD, 'timers_body.inc'), 'w') as body:
        body.write(''.join(line for line in src if not line.startswith('#include')))
    with open(os.path.join(ROOT, 'main', 'Runtime', 'JsSystem.cpp')) as src:
        system = src.read()
    start = system.index('void JSBindings::appWait(')
    with open(os.path.join(BUILD, 'wait_body.inc'), 'w') as body:
        body.write(system[start:system.index('\n}', start) + 2])
    exe = os.path.join(BUILD, 'timers_test')
    run(['g++', '-std=c++17', '-O2', '-I', inc, '-I', DUK, '-I', BUILD,
         os.path.join(ROOT, 'test', 'duk', 'timers.cpp'), duk_o, '-o', exe])
    run([exe])
    print('  PASS  timers: ociosidade, atraso, wrap, reuso e servicos durante System.delay')

    # Corpos reais. O host fornece mutex, relogio, NVS e arquivo com falhas controladas.
    for path in ('Utils/Settings', 'Kernel/Notifications', 'Hardware/InputBus'):
        dest = os.path.join(BUILD, os.path.basename(path) + '.inc')
        with open(os.path.join(ROOT, 'main', path + '.cpp')) as src, open(dest, 'w') as body:
            body.writelines(line for line in src if not line.startswith('#include'))
    with open(os.path.join(ROOT, 'main', 'Runtime', 'JsSystemApps.cpp')) as src:
        apps = src.read()
    with open(os.path.join(BUILD, 'notifications_js.inc'), 'w') as body:
        start = apps.index('static duk_ret_t pushNotifications(')
        body.write(apps[start:apps.index('\n}', apps.index('duk_ret_t JSBindings::js_notifications(')) + 2])
    with open(os.path.join(ROOT, 'main', 'Kernel', 'DeviceStats.cpp')) as src:
        stats = src.read()
    with open(os.path.join(BUILD, 'frames.inc'), 'w') as body:
        body.write(stats[stats.index('static portMUX_TYPE s_frameMux'):stats.index('static std::atomic<uint32_t> s_svcTicks')])
        body.write(stats[stats.index('void noteLoopIter('):stats.index('void noteSvcTick(')])
        body.write('void readFrames(Snapshot& out) {\n')
        start = stats.index('    portENTER_CRITICAL(&s_frameMux)', stats.index('bool take('))
        body.write(stats[start:stats.index('    out.svcTicks', start)] + '}\n')
    exe = os.path.join(BUILD, 'core_services_test')
    run(['g++', '-std=c++17', '-O2', '-pthread', '-I', inc, '-I', DUK, '-I', BUILD,
         os.path.join(ROOT, 'test', 'duk', 'core_services.cpp'), duk_o, '-o', exe])
    run([exe])
    print('  PASS  servicos: notificacoes, filas, entrada e contadores concorrentes')

    print()
    if fails:
        print('FALHAS: %d' % fails)
        sys.exit(1)
    print('OK: todos os testes passaram')


if __name__ == '__main__':
    main()
