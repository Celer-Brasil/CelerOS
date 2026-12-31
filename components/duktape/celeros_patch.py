#!/usr/bin/env python3
"""Aplica os atalhos do CelerOS sobre uma COPIA do duktape.c (o original fica intocado).

Uso: celeros_patch.py <duktape.c> <saida.c>

Os ESP32 nao tem FPU de precisao dupla: o ToInt32 do Duktape (floor + fmod +
somas em double) custava microssegundos em cada |0, &, >> e <<. Aqui a
conversao sai dos bits do IEEE 754, com o mesmo resultado para qualquer
entrada (NaN, infinito, -0, fracao e |x| >= 2^32 inclusive), e o operador
entre dois numeros nao passa mais pela pilha de valores.
test/duk/toint32.c compara com o algoritmo original. Cada trecho tem que
aparecer exatamente uma vez: um Duktape novo falha aqui em vez de perder o
atalho em silencio.
"""
import sys

PATCHES = [
    # 1. conversao por bits
    ("""DUK_INTERNAL duk_int32_t duk_js_toint32(duk_hthread *thr, duk_tval *tv) {
	duk_double_t d;
""", """/* CelerOS: ToInt32/ToUint32 (E5 9.5, 9.6) pelos bits do double. */
DUK_LOCAL DUK_ALWAYS_INLINE duk_uint32_t celer__double_to_u32(duk_double_t d) {
	duk_double_union du;
	duk_uint32_t hi, lo, m, r;
	duk_int_t e;

	du.d = d;
	hi = du.ui[DUK_DBL_IDX_UI0];
	lo = du.ui[DUK_DBL_IDX_UI1];
	e = (duk_int_t) ((hi >> 20) & 0x7ffU) - 1023;
	if (e < 0 || e > 83) {
		return 0; /* |x| < 1, NaN, infinito ou multiplo de 2^32 */
	}
	m = (hi & 0xfffffU) | 0x100000U;
	if (e <= 20) {
		r = m >> (20 - e);
	} else if (e < 52) {
		r = (e - 20 < 32 ? m << (e - 20) : 0) | (lo >> (52 - e));
	} else {
		r = e - 52 < 32 ? lo << (e - 52) : 0;
	}
	return (hi & 0x80000000UL) ? (duk_uint32_t) 0 - r : r;
}

DUK_INTERNAL duk_int32_t duk_js_toint32(duk_hthread *thr, duk_tval *tv) {
	duk_double_t d;
"""),
    ("""	d = duk__toint32_touint32_helper(d, 1);
	DUK_ASSERT(DUK_FPCLASSIFY(d) == DUK_FP_ZERO || DUK_FPCLASSIFY(d) == DUK_FP_NORMAL);
	DUK_ASSERT(d >= -2147483648.0 && d <= 2147483647.0); /* [-0x80000000,0x7fffffff] */
	DUK_ASSERT(duk_double_equals(d, (duk_double_t) ((duk_int32_t) d))); /* whole, won't clip */
	return (duk_int32_t) d;
""", """	return (duk_int32_t) celer__double_to_u32(d);
"""),
    ("""	d = duk__toint32_touint32_helper(d, 0);
	DUK_ASSERT(DUK_FPCLASSIFY(d) == DUK_FP_ZERO || DUK_FPCLASSIFY(d) == DUK_FP_NORMAL);
	DUK_ASSERT(d >= 0.0 && d <= 4294967295.0); /* [0x00000000, 0xffffffff] */
	DUK_ASSERT(duk_double_equals(d, (duk_double_t) ((duk_uint32_t) d))); /* whole, won't clip */
	return (duk_uint32_t) d;
""", """	return celer__double_to_u32(d);
"""),
    # o algoritmo original fica so como referencia do teste
    ("DUK_LOCAL duk_double_t duk__toint32_touint32_helper(duk_double_t x, duk_bool_t is_toint32) {",
     "__attribute__((unused)) DUK_LOCAL duk_double_t duk__toint32_touint32_helper(duk_double_t x, duk_bool_t is_toint32) {"),
    # 2. operador binario entre dois numeros: sem push/pop
    ("""#endif /* DUK_USE_FASTINT */
	{
		duk_push_tval(thr, tv_x);
		duk_push_tval(thr, tv_y);
		i1 = duk_to_int32(thr, -2);
		i2 = duk_to_int32(thr, -1);
		duk_pop_2_unsafe(thr);
	}
""", """#endif /* DUK_USE_FASTINT */
	if (DUK_LIKELY(DUK_TVAL_IS_NUMBER(tv_x) && DUK_TVAL_IS_NUMBER(tv_y))) {
		i1 = duk_js_toint32(thr, tv_x); /* numero: sem efeito colateral */
		i2 = duk_js_toint32(thr, tv_y);
	} else {
		duk_push_tval(thr, tv_x);
		duk_push_tval(thr, tv_y);
		i1 = duk_to_int32(thr, -2);
		i2 = duk_to_int32(thr, -1);
		duk_pop_2_unsafe(thr);
	}
"""),
    # 3. prototype sob demanda: o Duktape cria { constructor: f } para CADA
    # funcao, e quase nenhuma e usada com new. Alem da RAM (~68 B + entrada), o
    # ciclo funcao <-> prototype impedia o refcount de liberar callbacks: so o
    # GC os recolhia. Todo acesso passa por duk__get_own_propdesc_raw, que cria
    # o objeto na primeira leitura. A propriedade nao e configuravel: ausente
    # significa "ainda nao criada".
    ("""DUK_LOCAL duk_bool_t duk__get_own_propdesc_raw(duk_hthread *thr,
                                               duk_hobject *obj,
                                               duk_hstring *key,
                                               duk_uint32_t arr_idx,
                                               duk_propdesc *out_desc,
                                               duk_small_uint_t flags) {
	duk_tval *tv;
""", """DUK_LOCAL DUK_NOINLINE void celer__auto_proto(duk_hthread *thr, duk_hobject *f) {
	duk_int_t e;
	duk_tval *tv;

	if (!DUK_HOBJECT_IS_COMPFUNC(f) || !DUK_HOBJECT_HAS_CONSTRUCTABLE(f) ||
	    duk_hobject_find_entry_tval_ptr(thr->heap, f, DUK_HTHREAD_STRING_PROTOTYPE(thr)) != NULL) {
		return;
	}
	duk_push_hobject(thr, f);
	duk_push_object(thr);
	duk_dup_m2(thr);
	duk_xdef_prop_stridx_short(thr, -2, DUK_STRIDX_CONSTRUCTOR, DUK_PROPDESC_FLAGS_WC);
	duk_compact(thr, -1);
	/* direto na tabela: o define normal consulta a propriedade e voltaria aqui */
	e = duk__hobject_alloc_entry_checked(thr, f, DUK_HTHREAD_STRING_PROTOTYPE(thr));
	tv = DUK_HOBJECT_E_GET_VALUE_TVAL_PTR(thr->heap, f, e);
	DUK_TVAL_SET_OBJECT(tv, duk_known_hobject(thr, -1));
	DUK_TVAL_INCREF(thr, tv);
	DUK_HOBJECT_E_SET_FLAGS(thr->heap, f, e, DUK_PROPDESC_FLAGS_W);
	duk_hobject_compact_props(thr, f);
	duk_pop_2_unsafe(thr);
}

DUK_LOCAL duk_bool_t duk__get_own_propdesc_raw(duk_hthread *thr,
                                               duk_hobject *obj,
                                               duk_hstring *key,
                                               duk_uint32_t arr_idx,
                                               duk_propdesc *out_desc,
                                               duk_small_uint_t flags) {
	duk_tval *tv;
"""),
    ("""	DUK_DDD(DUK_DDDPRINT("-> not found as a concrete property"));

	/*
	 *  Not found as a concrete property, check for virtual properties.
	 */
""", """	if (DUK_UNLIKELY(key == DUK_HTHREAD_STRING_PROTOTYPE(thr)) && DUK_HOBJECT_IS_COMPFUNC(obj) &&
	    DUK_HOBJECT_HAS_CONSTRUCTABLE(obj)) {
		celer__auto_proto(thr, obj);
		return duk__get_own_propdesc_raw(thr, obj, key, arr_idx, out_desc, flags);
	}

	/*
	 *  Not found as a concrete property, check for virtual properties.
	 */
"""),
    # quem lista ou congela as propriedades ve o prototype como antes
    ("""DUK_INTERNAL void duk_hobject_enumerator_create(duk_hthread *thr, duk_small_uint_t enum_flags) {
""", """DUK_LOCAL_DECL void celer__auto_proto(duk_hthread *thr, duk_hobject *f);

DUK_INTERNAL void duk_hobject_enumerator_create(duk_hthread *thr, duk_small_uint_t enum_flags) {
"""),
    ("""	enum_target = duk_require_hobject(thr, -1);
	DUK_ASSERT(enum_target != NULL);

	duk_push_bare_object(thr);
""", """	enum_target = duk_require_hobject(thr, -1);
	if (enum_flags & DUK_ENUM_INCLUDE_NONENUMERABLE) {
		celer__auto_proto(thr, enum_target);
	}

	duk_push_bare_object(thr);
"""),
    ("""DUK_INTERNAL void duk_hobject_object_seal_freeze_helper(duk_hthread *thr, duk_hobject *obj, duk_bool_t is_freeze) {
	duk_uint_fast32_t i;
""", """DUK_INTERNAL void duk_hobject_object_seal_freeze_helper(duk_hthread *thr, duk_hobject *obj, duk_bool_t is_freeze) {
	duk_uint_fast32_t i;

	celer__auto_proto(thr, obj);
"""),
    ("""	if (add_auto_proto) {
		duk_push_object(thr); /* -> [ ... closure template newobj ] */
""", """	if (0 && add_auto_proto) { /* CelerOS: celer__auto_proto */
		duk_push_object(thr); /* -> [ ... closure template newobj ] */
"""),
    ("	DUK_ASSERT(add_auto_proto == 0 || duk_has_prop_stridx(thr, -2, DUK_STRIDX_PROTOTYPE) != 0);\n", ""),
    # 4. tabela da funcao ja no tamanho final: as propriedades do template mais
    # length (e caller/arguments no modo estrito). Antes crescia e encolhia.
    ("""	for (i = 0; i < (duk_small_uint_t) (sizeof(duk__closure_copy_proplist) / sizeof(duk_uint16_t)); i++) {
""", """	duk_hobject_realloc_props(thr, &fun_clos->obj,
	                          DUK_HOBJECT_GET_ENEXT(&fun_temp->obj) + (DUK_HOBJECT_HAS_STRICT(&fun_clos->obj) ? 3 : 1),
	                          0, 0, 0);

	for (i = 0; i < (duk_small_uint_t) (sizeof(duk__closure_copy_proplist) / sizeof(duk_uint16_t)); i++) {
"""),
    ("""	duk_compact(thr, -2);

	/*
	 *  Some assertions (E5 Section 13.2).
""", """	if (DUK_HOBJECT_GET_ENEXT(&fun_clos->obj) != DUK_HOBJECT_GET_ESIZE(&fun_clos->obj)) {
		duk_compact(thr, -2);
	}

	/*
	 *  Some assertions (E5 Section 13.2).
"""),
    # 5. bytecode na flash (Kconfig CELEROS_JS_CODE_FLASH, placas sem PSRAM): as
    # instrucoes nao tem ponteiros, entao o main/Kernel/Core/CodeCache.cpp pode
    # guarda-las fora do buffer 'data', que fica so com constantes e funcoes.
    ("""#define DUK_HCOMPFUNC_GET_FUNCS_END(heap, h) ((duk_hobject **) (void *) DUK_HCOMPFUNC_GET_BYTECODE((heap), (h)))
""", """#if CELER_DUK_CODE_FLASH
extern duk_uintptr_t celer_code_lo, celer_code_len;
extern const duk_uint32_t *celer_code_store(void *udata, const void *ins, size_t stride, size_t n);
#define CELER_CODE_EXT(p) ((duk_uintptr_t) (p) - celer_code_lo < celer_code_len)
#else
#define CELER_CODE_EXT(p) 0
#endif
#define CELER_DATA_END(heap, h) \\
	((void *) (DUK_HBUFFER_FIXED_GET_DATA_PTR((heap), DUK_HCOMPFUNC_GET_DATA((heap), (h))) + \\
	           DUK_HBUFFER_GET_SIZE((duk_hbuffer *) DUK_HCOMPFUNC_GET_DATA((heap), h))))
#define DUK_HCOMPFUNC_GET_FUNCS_END(heap, h) \\
	((duk_hobject **) (CELER_CODE_EXT((h)->bytecode) ? CELER_DATA_END((heap), (h)) : (void *) (h)->bytecode))
"""),
    ("""	((duk_instr_t *) (void *) (DUK_HBUFFER_FIXED_GET_DATA_PTR((heap), DUK_HCOMPFUNC_GET_DATA((heap), (h))) + \\
	                           DUK_HBUFFER_GET_SIZE((duk_hbuffer *) DUK_HCOMPFUNC_GET_DATA((heap), h))))
""", """	(CELER_CODE_EXT((h)->bytecode) ? (h)->bytecode + ((h)->bytecode[-2] & 0xffffU) : \\
	                                 (duk_instr_t *) CELER_DATA_END((heap), (h)))
"""),
    ("""	code_size = code_count * sizeof(duk_instr_t);

	data_size = """, """	code_size = code_count * sizeof(duk_instr_t);
#if CELER_DUK_CODE_FLASH
	celer_code = celer_code_store(thr->heap->heap_udata, DUK_BW_GET_BASEPTR(thr, &func->bw_code), sizeof(duk_compiler_instr), code_count);
	if (celer_code != NULL) {
		code_size = 0;
	}
#endif

	data_size = """),
    ("""	duk_instr_t *p_instr;
	duk_compiler_instr *q_instr;
	duk_tval *tv;
""", """	duk_instr_t *p_instr;
#if CELER_DUK_CODE_FLASH
	const duk_uint32_t *celer_code;
#endif
	duk_compiler_instr *q_instr;
	duk_tval *tv;
"""),
    ("""	for (i = 0; i < code_count; i++) {
		p_instr[i] = q_instr[i].ins;
	}
""", """#if CELER_DUK_CODE_FLASH
	if (celer_code != NULL) {
		DUK_HCOMPFUNC_SET_BYTECODE(thr->heap, h_res, (duk_instr_t *) celer_code);
	} else
#endif
	for (i = 0; i < code_count; i++) {
		p_instr[i] = q_instr[i].ins;
	}
"""),
    # 6. pilha nativa: os limites de recursao do Duktape (1000 chamadas, 2500 no
    # compilador, 10000 na regexp) supoem megabytes de pilha C. Na task do app (20
    # a 32 KB) JSON aninhado, regexp longa ou callback recursivo reiniciavam a
    # placa. Com a base da pilha em celer_stack_base isso vira RangeError.
    ("""#if defined(DUK_USE_NATIVE_STACK_CHECK)
	if (DUK_USE_NATIVE_STACK_CHECK() != 0) {
		DUK_ERROR_RANGE(thr, DUK_STR_NATIVE_STACK_LIMIT);
	}
#else
	DUK_UNREF(thr);
#endif
""", """	/* montar o proprio erro usa a reserva */
	if (DUK_UNLIKELY(celer__stack_low()) && !thr->heap->creating_error) {
		DUK_ERROR_RANGE(thr, DUK_STR_NATIVE_STACK_LIMIT);
	}
"""),
    ("""	DUK_ASSERT(comp_ctx->recursion_depth >= 0);
	if (comp_ctx->recursion_depth >= comp_ctx->recursion_limit) {
""", """	DUK_ASSERT(comp_ctx->recursion_depth >= 0);
	if (comp_ctx->recursion_depth >= comp_ctx->recursion_limit || celer__stack_low()) {
"""),
    # O GC nao pode lancar: abaixo do piso ele adia o objeto (temproot), como ja
    # faz no limite dele. Os 4 primeiros niveis passam sempre, senao a varredura
    # dos adiados nao andaria.
    ("""	if (heap->ms_recursion_depth >= DUK_USE_MARK_AND_SWEEP_RECLIMIT) {
""", """	if (heap->ms_recursion_depth >= DUK_USE_MARK_AND_SWEEP_RECLIMIT ||
	    (heap->ms_recursion_depth >= 4 && celer__stack_low())) {
"""),
]

# Abaixo desta sobra nenhuma recursao do Duktape desce mais. Cobre a montagem do
# erro, os bindings comuns e o quadro de interrupcao.
# Sem #include aqui: o duk_config.h define macros de feature antes dos dele.
STACK_GUARD = """#ifndef CELER_STACK_RESERVE
#define CELER_STACK_RESERVE 4096
#endif
__UINTPTR_TYPE__ celer_stack_base = 0; /* menor endereco da pilha; 0 = sem guarda */
static inline __attribute__((always_inline)) int celer__stack_low(void) {
	return (__UINTPTR_TYPE__) __builtin_frame_address(0) - celer_stack_base < CELER_STACK_RESERVE;
}
"""


# Com CELER_DUK_HOT_SPEED (placa de flash apertada, resto do arquivo em -Oz)
# so estes arquivos do Duktape ganham -O2: e onde o app passa o tempo.
# arquivo -> uma funcao definida nele, usada para achar a secao no amalgamado.
HOT = {
    "duk_js_executor.c": "duk_js_execute_bytecode",
    "duk_heap_refcount.c": "duk_heaphdr_refcount_finalize_norz",
    "duk_js_call.c": "duk_native_stack_check",
}
# CELER_DUK_IRAM (Kconfig CELEROS_DUK_IRAM): 1 = acesso a propriedade, chamada e
# refcount na RAM interna; 2 = tambem o interpretador. Na flash/PSRAM eles
# disputam os 32 KB de cache do ESP32, que instrucao e dado dividem: o mesmo laco
# variava 5x conforme a posicao que o linker dava ao codigo.
IRAM = [
    "duk_hobject_getprop", "duk_hobject_putprop", "duk_hobject_find_entry",
    "duk__get_own_propdesc_raw", "duk_hobject_refcount_finalize_norz",
    "duk__handle_call_raw", "duk_handle_call_unprotected", "duk_js_tonumber", "duk_js_toint32", "duk_js_toboolean",
    # auxiliares curtos que os de cima chamam a cada acesso
    "duk_push_tval", "duk_push_hobject", "duk_push_hstring", "duk_pop_unsafe", "duk_pop_n_unsafe",
    "duk_remove_m2", "duk__push_tval_to_property_key", "duk_heaphdr_refzero", "duk_heap_mem_alloc",
    "duk_dup", "duk_to_undefined", "duk__hobject_alloc_entry_checked", "duk_hstring_get_charlen",
]
IRAM2 = ["duk__js_execute_bytecode_inner", "duk_js_execute_bytecode"]
MARK = "/* #include duk_internal.h -> already included */"


def mark_hot(text):
    import re
    parts = text.split(MARK)
    for name, func in HOT.items():
        rx = re.compile(r"^DUK_INTERNAL [^;{}]*\b%s\([^;{}]*\) \{" % func, re.M)
        hit = [i for i, p in enumerate(parts) if i and rx.search(p)]
        if len(hit) != 1:
            raise SystemExit("celeros_patch: secao de %s encontrada %d vez(es)" % (name, len(hit)))
        i = hit[0]
        parts[i] = ('\n#if defined(CELER_DUK_HOT_SPEED) /* %s */\n#pragma GCC push_options\n'
                    '#pragma GCC optimize("O2")\n#endif\n%s\n#if defined(CELER_DUK_HOT_SPEED)\n'
                    '#pragma GCC pop_options\n#endif\n') % (name, parts[i])
    return MARK.join(parts)


def mark_iram(text):
    import re
    for func in IRAM + IRAM2:
        rx = re.compile(r"^(DUK_(?:INTERNAL|LOCAL|EXTERNAL) [^;{}()]*\b%s\([^;{}]*\) \{)" % func, re.M)
        macro = "CELER_IRAM2" if func in IRAM2 else "CELER_IRAM"
        text, n = rx.subn(r"%s(%s) \1" % (macro, func), text)
        if not 1 <= n <= 3:  # variantes #if do mesmo nome
            raise SystemExit("celeros_patch: %s definida %d vez(es), esperado 1 a 3" % (func, n))
    head = '#define CELER__RAM(n) __attribute__((section(".iram1.celer_" #n)))\n'
    for macro, level in (("CELER_IRAM", 1), ("CELER_IRAM2", 2)):
        head += "#if CELER_DUK_IRAM >= %d\n#define %s(n) CELER__RAM(n)\n#else\n#define %s(n)\n#endif\n" % (level, macro, macro)
    return STACK_GUARD + head + text


def apply(text):
    for old, new in PATCHES:
        n = text.count(old)
        if not 1 <= n <= 3:  # variantes #if do mesmo nome
            raise SystemExit("celeros_patch: trecho encontrado %d vez(es), esperado 1:\n%s" % (n, old[:160]))
        text = text.replace(old, new)
    return mark_iram(mark_hot(text))


if __name__ == "__main__":
    with open(sys.argv[1], encoding="utf-8") as f:
        src = f.read()
    out = apply(src)
    with open(sys.argv[2], "w", encoding="utf-8") as f:
        f.write(out)
