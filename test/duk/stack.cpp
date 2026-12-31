// Recursao funda numa pilha do tamanho da de uma task: RangeError, nunca estouro.
#include "duktape.h"
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

extern "C" uintptr_t celer_stack_base;
extern "C" duk_bool_t celer_exec_timeout_check(void*) { return 0; }

alignas(16) static char s_stack[128 * 1024];
static int s_fails = 0;

static void expect(duk_context* ctx, const char* name, const char* js, const char* want) {
    duk_peval_string(ctx, js);
    const char* got = duk_safe_to_string(ctx, -1);
    if (strncmp(got, want, strlen(want)) != 0) {
        printf("%s: %.80s (esperado %s)\n", name, got, want);
        ++s_fails;
    }
    duk_pop(ctx);
}

static void* task(void*) {
    celer_stack_base = (uintptr_t)s_stack;
    duk_context* ctx = duk_create_heap_default();
    duk_peval_string_noresult(ctx, "function rep(s,n){var r='';while(n--)r+=s;return r;}");
    expect(ctx, "callback", "(function f(){[1].forEach(f);})()", "RangeError");
    expect(ctx, "json", "JSON.parse(rep('[',900)+rep(']',900))", "RangeError");
    expect(ctx, "stringify", "var o={};for(var i=0;i<900;i++)o={a:o};JSON.stringify(o)", "RangeError");
    expect(ctx, "regexp", "/^(?:a|b)*$/.test(rep('ab',4000))", "RangeError");
    expect(ctx, "compilador", "eval(rep('(',2000)+'1'+rep(')',2000))", "RangeError");
    // capturado pelo app, a vida segue
    expect(ctx, "catch", "try{(function f(){[1].forEach(f);})()}catch(e){'pego'}", "pego");
    // Lista encadeada: o marcador do GC desce um nivel por no
    expect(ctx, "gc", "var l=null;for(var i=0;i<20000;i++)l={n:l};Duktape.gc();"
                      "var c=0;for(var p=l;p;p=p.n)c++;l=null;c", "20000");
    // com a guarda ja vencida na entrada o GC ainda termina
    celer_stack_base = (uintptr_t)__builtin_frame_address(0) - 4096;
    duk_gc(ctx, 0);
    celer_stack_base = (uintptr_t)s_stack;
    expect(ctx, "raso", "JSON.stringify(JSON.parse('[[[1]]]'))", "[[[1]]]");
    duk_destroy_heap(ctx);
    return nullptr;
}

int main() {
    pthread_attr_t a;
    pthread_t t;
    pthread_attr_init(&a);
    pthread_attr_setstack(&a, s_stack, sizeof(s_stack));
    if (pthread_create(&t, &a, task, nullptr) != 0) return 2;
    pthread_join(t, nullptr);
    return s_fails != 0;
}
