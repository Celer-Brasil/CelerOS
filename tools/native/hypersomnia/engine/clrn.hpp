#pragma once
// Box2D usa b2Alloc e destrutores virtuais. Nao usa new alocador no modulo.
void *b2Alloc(int32 n) { return malloc(n); }
void b2Free(void *p) { free(p); }
void b2Log(const char *, ...) {}
#ifndef HOST
// std::sort do b2BroadPhase usa clz. RV32IMAFC nao tem a extensao Zbb.
extern "C" int __clzsi2(unsigned x) {
    int n = 0;
    while (n < 32 && !(x & 0x80000000u)) {
        n++;
        x <<= 1;
    }
    return n;
}
extern "C" void nes_arena_use(void *, uint32_t);
void operator delete(void *p) noexcept { free(p); }
void operator delete(void *p, size_t) noexcept { free(p); }
extern "C" float sqrtf(float x) {
    float out;
    asm("fsqrt.s %0, %1" : "=f"(out) : "f"(x));
    return out;
}
// Angulos limitados pela integracao do Box2D. Reducao ao intervalo +-pi/2.
extern "C" float floorf(float x) {
    float a = int(x);
    return a - (a > x);
}
extern "C" float fmodf(float x, float y) { return x - int(x / y) * y; }
extern "C" float sinf(float x) {
    constexpr float pi = PI<float>;
    x -= floorf((x + pi) / (2 * pi)) * (2 * pi);
    if (x > pi / 2)
        x = pi - x;
    if (x < -pi / 2)
        x = -pi - x;
    const float t = x * x;
    return x *
           (1.f + t * (-1.f / 6 + t * (1.f / 120 + t * (-1.f / 5040 + t * (1.f / 362880 - t / 39916800)))));
}
extern "C" float cosf(float x) { return sinf(x + PI<float> / 2); }
#endif
