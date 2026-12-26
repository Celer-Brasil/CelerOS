// CodeLog (bytecode de apps na flash) contra uma NOR simulada: gravar so
// apaga bits, e a energia pode cair no meio de qualquer gravacao.
#include "Kernel/Core/CodeLog.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <vector>

static constexpr uint32_t W = 4096;
static uint32_t F[W];
static long g_budget = -1;  // palavras ate a "queda de energia" (-1 = nunca)
static int g_erases = 0, g_fail = 0;
static bool wr(uint32_t o, const uint32_t* d, uint32_t n) {
    if (o + n > W) { printf("FAIL gravou fora da area\n"); exit(1); }
    for (uint32_t i = 0; i < n; i++) {
        if (g_budget == 0) return true;  // o driver "retorna", a flash nao mudou
        if (g_budget > 0) g_budget--;
        F[o + i] &= d[i];
    }
    return true;
}
static bool er() { memset(F, 0xFF, sizeof F); g_erases++; return true; }
static const celer::CodeLog::Ops OPS = {wr, er};
#define CHECK(c) do { if (!(c)) { printf("FAIL linha %d: %s\n", __LINE__, #c); g_fail++; } } while (0)

struct Ins { uint32_t ins, line; };  // layout do duk_compiler_instr
static std::vector<Ins> fn(uint32_t seed, size_t n) {
    std::vector<Ins> v(n);
    for (size_t i = 0; i < n; i++) v[i] = {seed * 2654435761u + (uint32_t)i * 7919u, (uint32_t)i};
    return v;
}
static bool eq(const uint32_t* p, const std::vector<Ins>& v) {
    if (!p || celer::CodeLog::count(p) != v.size()) return false;
    for (size_t i = 0; i < v.size(); i++) if (p[i] != v[i].ins) return false;
    return true;
}
static const uint32_t* put(celer::CodeLog& l, const std::vector<Ins>& v) { return l.store(v.data(), sizeof(Ins), v.size()); }

int main() {
    er(); g_erases = 0;
    {   // grava, reaproveita na mesma sessao e apos "reboot"
        celer::CodeLog a; a.attach(F, W, OPS);
        CHECK(!a.begin(1, 1000));
        for (uint32_t i = 0; i < 20; i++) CHECK(eq(put(a, fn(i, 1 + i * 5)), fn(i, 1 + i * 5)));
        const uint32_t used = a.used();
        for (uint32_t i = 20; i-- > 0;) CHECK(eq(put(a, fn(i, 1 + i * 5)), fn(i, 1 + i * 5)));
        CHECK(a.used() == used);
        celer::CodeLog b; b.attach(F, W, OPS);
        CHECK(b.used() == used);
        CHECK(!b.begin(1, W));  // app conhecido nao apaga, por menor que seja a folga
        for (uint32_t i = 0; i < 20; i++) CHECK(eq(put(b, fn(i, 1 + i * 5)), fn(i, 1 + i * 5)));
        CHECK(b.used() == used && g_erases == 0);
        CHECK(b.begin(2, W) && g_erases == 1);  // app novo sem folga: recomeca
    }
    {   // cheio: devolve null, nao estraga; dois apps -> apaga; um so -> nao fica apagando
        er(); g_erases = 0;
        celer::CodeLog a; a.attach(F, W, OPS);
        a.begin(1, 100);
        uint32_t n = 0;
        while (put(a, fn(n, 200))) n++;
        CHECK(n == (W - 3) / 202);
        CHECK(!a.begin(1, 100) && g_erases == 0);
        CHECK(eq(put(a, fn(3, 200)), fn(3, 200)));
        er(); a.attach(F, W, OPS); g_erases = 0;
        a.begin(1, 100); put(a, fn(1, 200)); a.begin(2, 100);
        while (put(a, fn(++n, 200))) {}
        CHECK(a.begin(2, 100) && g_erases == 1);
    }
    // queda de energia em TODOS os pontos de uma gravacao, e retomada
    for (long cut = 0; cut <= 210; cut++) {
        er();
        celer::CodeLog a; a.attach(F, W, OPS);
        a.begin(1, 100); put(a, fn(1, 50));
        g_budget = cut;
        const uint32_t* p = put(a, fn(2, 200));
        g_budget = -1;
        CHECK(cut >= 202 ? eq(p, fn(2, 200)) : p == nullptr);
        CHECK(cut >= 202 || put(a, fn(9, 10)) == nullptr);  // sujo: so le ate apagar
        CHECK(eq(put(a, fn(1, 50)), fn(1, 50)));
        celer::CodeLog b; b.attach(F, W, OPS);
        b.begin(1, 100);
        for (uint32_t i = 1; i < 6; i++) { const uint32_t* q = put(b, fn(i, 200)); CHECK(q == nullptr || eq(q, fn(i, 200))); }
        b.begin(1, 100);
        for (uint32_t i = 1; i < 6; i++) CHECK(eq(put(b, fn(i, 200)), fn(i, 200)));
    }
    // lixo de uma imagem anterior: nunca devolve codigo diferente do pedido
    srand(7);
    for (int r = 0; r < 300; r++) {
        er();
        celer::CodeLog a; a.attach(F, W, OPS);
        a.begin(1, 100);
        for (uint32_t i = 0; i < 10; i++) put(a, fn(i, 60));
        for (int k = 0; k < 1 + r % 9; k++) F[rand() % W] ^= 1u << (rand() % 32);
        celer::CodeLog b; b.attach(F, W, OPS);
        b.begin(1, 100);
        for (uint32_t i = 0; i < 10; i++) { const uint32_t* q = put(b, fn(i, 60)); CHECK(q == nullptr || eq(q, fn(i, 60))); }
    }
    printf(g_fail ? "FAIL %d\n" : "ok\n", g_fail);
    return g_fail != 0;
}
