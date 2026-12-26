/* ToInt32/ToUint32 por bits (celeros_patch.py) x algoritmo original do Duktape.
 * Inclui o duktape.c JA com o patch: as duas versoes ficam no mesmo arquivo. */
#include "duktape_celer.c"
#include <stdio.h>

duk_bool_t celer_exec_timeout_check(void *u) { (void) u; return 0; }

static unsigned long long s = 88172645463325252ULL;
static unsigned long long rnd(void) { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }

int main(void) {
	static const double edge[] = {0, -0.0, 0.5, -0.5, 1, -1, 0.999999, 2147483647, 2147483648.0,
	    -2147483648.0, -2147483649.0, 4294967295.0, 4294967296.0, 4294967297.5, -4294967297.5, 1e300,
	    -1e300, 9007199254740993.0, 54043195528445952.0, 1.0 / 0, -1.0 / 0, 0.0 / 0};
	union { double d; unsigned long long u; } x;
	for (long i = 0; i < 10000000; i++) {
		if (i < (long) (sizeof edge / sizeof *edge)) x.d = edge[i];
		else {
			x.u = rnd();
			/* a maioria perto de 2^-3..2^88, onde os ramos mudam */
			if (i % 4) x.u = (x.u & 0x800fffffffffffffULL) | ((unsigned long long) (1020 + rnd() % 92) << 52);
			if (i % 7 == 0) x.d = (double) (long long) (rnd() >> (rnd() % 60));
		}
		duk_uint32_t got = celer__double_to_u32(x.d);
		if ((duk_int32_t) got != (duk_int32_t) duk__toint32_touint32_helper(x.d, 1) ||
		    got != (duk_uint32_t) duk__toint32_touint32_helper(x.d, 0)) {
			printf("diferenca em %.17g\n", x.d);
			return 1;
		}
	}
	/* operador entre nao numeros continua coagindo na ordem certa */
	duk_context *ctx = duk_create_heap_default();
	duk_eval_string(ctx, "var l='';var a={valueOf:function(){l+='a';return 6}},b={valueOf:function(){l+='b';return 3}};"
	                     "[a&b,a|b,a^b,a<<b,a>>b,a>>>b,'7'&3,null|5,undefined|0,-1>>>0,1<<31,l].join()");
	const char *r = duk_get_string(ctx, -1);
	int ok = strcmp(r, "2,7,5,48,0,0,3,5,0,4294967295,-2147483648,abababababab") == 0;
	if (!ok) printf("operadores: %s\n", r);
	duk_destroy_heap(ctx);
	return !ok;
}
