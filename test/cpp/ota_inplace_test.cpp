// Simula a flash e corta a energia no aplicador in-place (main/OTA/OtaInPlace.h).
// uso: ota_inplace_test base novo ida volta modo [inicio passo]
#include <csetjmp>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

#include "../../components/LovyanGFX/src/lgfx/utility/lgfx_miniz.h"
#define IP_TINFL lgfx_tinfl_decompressor
#define ip_tinfl_init(r) lgfx_tinfl_init(r)
static int ip_tinfl(IP_TINFL* r, const uint8_t* in, size_t* inLen, uint8_t* base, uint8_t* out, size_t* outLen) {
    return (int)lgfx_tinfl_decompress(r, in, inLen, base, out, outLen, TINFL_FLAG_HAS_MORE_INPUT);
}
#include "../../main/OTA/OtaInPlace.h"

using Bytes = std::vector<uint8_t>;
static uint32_t kApp = 2048 * 1024, kUpd = 512 * 1024;  // CYD; main() passa para a 4848
static Bytes g_flash[2];
static long g_ops = 0, g_cut = -1;
static std::mt19937 g_rng(1);
static jmp_buf g_power;

static Bytes load(const char* p) {
    FILE* f = fopen(p, "rb");
    if (!f) { perror(p); exit(2); }
    fseek(f, 0, SEEK_END);
    Bytes b(ftell(f));
    rewind(f);
    if (fread(b.data(), 1, b.size(), f) != b.size()) exit(2);
    fclose(f);
    return b;
}
static bool rd(void*, int a, uint32_t o, void* d, uint32_t n) {
    if (o > g_flash[a].size() || n > g_flash[a].size() - o) { puts("LEITURA FORA"); exit(3); }
    memcpy(d, &g_flash[a][o], n);
    return true;
}
static bool wr(void*, int a, uint32_t o, const void* s, uint32_t n) {
    if (o % 4 || n % 4 || o > g_flash[a].size() || n > g_flash[a].size() - o) { puts("GRAVACAO FORA"); exit(3); }
    const uint8_t* p = (const uint8_t*)s;
    if (g_ops++ == g_cut) {  // prefixo gravado e o byte seguinte pela metade
        const uint32_t k = g_rng() % (n + 1);
        for (uint32_t i = 0; i < k; i++) g_flash[a][o + i] &= p[i];
        if (k < n) g_flash[a][o + k] &= p[k] | (uint8_t)g_rng();
        longjmp(g_power, 1);
    }
    for (uint32_t i = 0; i < n; i++) g_flash[a][o + i] &= p[i];
    return true;
}
static bool er(void*, int a, uint32_t o) {
    if (o % IP_SECTOR || o >= g_flash[a].size()) { puts("APAGAR FORA"); exit(3); }
    const bool cut = g_ops++ == g_cut;
    for (uint32_t i = 0; i < IP_SECTOR; i++) g_flash[a][o + i] |= cut ? (uint8_t)g_rng() : 0xFF;
    if (cut) longjmp(g_power, 1);
    return true;
}
static Bytes g_emit;
static bool emit(void*, const uint8_t* d, uint32_t n) { g_emit.insert(g_emit.end(), d, d + n); return true; }

static IpIo io = {nullptr, rd, wr, er, nullptr, nullptr, 0, 0};
static IpWork g_w;

static void arm(const Bytes& base, const Bytes& neu, const Bytes& f, const Bytes& r) {
    std::fill(g_flash[0].begin(), g_flash[0].end(), 0xA5);  // sobra do slot suja (cache de codigo JS)
    std::fill(g_flash[1].begin(), g_flash[1].end(), 0xFF);
    std::copy(base.begin(), base.end(), g_flash[0].begin());
    if (IP_BLOB_OFF + f.size() + r.size() > kUpd) { puts("PACOTE NAO CABE"); exit(4); }
    std::copy(f.begin(), f.end(), g_flash[1].begin() + IP_BLOB_OFF);
    std::copy(r.begin(), r.end(), g_flash[1].begin() + IP_BLOB_OFF + f.size());
    IpControl c = {{'C', 'I', 'P', '1'}, {0, (uint32_t)f.size(), (uint32_t)base.size(), (uint32_t)neu.size()},
                   {(uint32_t)f.size(), (uint32_t)r.size(), (uint32_t)neu.size(), (uint32_t)base.size()}, 0};
    c.crc = ip_crc(&c, offsetof(IpControl, crc));
    memcpy(&g_flash[1][0], &c, sizeof(c));
}
static bool is(const Bytes& b) { return std::equal(b.begin(), b.end(), g_flash[0].begin()); }

// Liga a placa ate o bootloader terminar. cuts = operacoes ate cada queda.
static bool boot(std::vector<long> cuts) {
    static size_t k;
    k = 0;
    static std::vector<long> c;
    c = cuts;
    (void)setjmp(g_power);
    g_ops = 0;
    g_cut = k < c.size() ? c[k++] : -1;
    return ip_boot(&g_w, &io);
}

int main(int n, char** a) {
    if (n < 6) return 2;
    const Bytes base = load(a[1]), neu = load(a[2]), f = load(a[3]), r = load(a[4]);
    const std::string mode = a[5];
    if (neu.size() > kApp) kApp = 4096 * 1024, kUpd = 1024 * 1024;
    io.appSize = kApp;
    io.updSize = kUpd;
    g_flash[0].resize(kApp);
    g_flash[1].resize(kUpd);
    const long from = n > 6 ? atol(a[6]) : 0, step = n > 7 ? atol(a[7]) : 1;
#define CHECK(x) do { if (!(x)) { printf("FALHOU %s (linha %d)\n", #x, __LINE__); return 1; } } while (0)
    if (mode == "normal") {
        arm(base, neu, f, r);
        IpIo dry = io;
        dry.emit = emit;
        dry.write = nullptr;
        dry.erase = nullptr;
        IpControl c;
        CHECK(ip_control(&io, &c) && ip_apply(&g_w, &dry, &c.fwd, 0) && g_emit.size() == neu.size() && is(base));
        FILE* o = n > 6 ? fopen(a[6], "wb") : nullptr;  // setores na ordem dos passos
        if (o) fwrite(g_emit.data(), 1, g_emit.size(), o), fclose(o);
        CHECK(boot({}) && is(neu));
        printf("ida %ld ", g_ops);
        const Bytes trial = g_flash[1];
        CHECK(ip_set(&io, IP_CONFIRMED) && boot({}) && is(neu));  // confirmado: fica no novo
        g_flash[1] = trial;
        CHECK(boot({}) && is(base));                              // sem confirmar: volta
        printf("volta %ld\n", g_ops);
        const Bytes after = g_flash[1];
        CHECK(boot({}) && is(base) && g_flash[1] == after);       // e nao tenta de novo
    } else if (mode == "corte") {  // uma queda em cada operacao, ida e volta
        long cases = 0;
        arm(base, neu, f, r);
        CHECK(boot({}));
        const long fwd = g_ops;
        const Bytes app1 = g_flash[0], upd1 = g_flash[1];
        CHECK(boot({}));
        const long rev = g_ops;
        for (long i = from; i < fwd; i += step, cases++) {
            g_rng.seed(i);
            arm(base, neu, f, r);
            CHECK(boot({i}));
            // queda ao marcar o teste pode antecipar a volta; nunca um meio-termo
            CHECK(is(neu) || (i >= fwd - 2 && is(base)));
        }
        for (long i = from; i < rev; i += step, cases++) {
            g_rng.seed(i);
            g_flash[0] = app1;
            g_flash[1] = upd1;
            CHECK(boot({i}) && is(base));
        }
        printf("%ld cortes\n", cases);
    } else if (mode == "azar") {  // muitas quedas seguidas, inclusive na retomada
        for (long i = 0; i < step; i++) {
            std::mt19937 q(from * 100000 + i);
            g_rng.seed(q());
            arm(base, neu, f, r);
            std::vector<long> c;
            for (int k = 3 + q() % 12; k--;) c.push_back(q() % (q() % 2 ? 12 : 400));
            CHECK(boot(c));
            CHECK(is(neu) || is(base));
            c.clear();
            for (int k = 3 + q() % 12; k--;) c.push_back(q() % (q() % 2 ? 12 : 400));
            CHECK(boot(c) && is(base));
        }
        printf("%ld sequencias\n", step);
    } else {  // fuzz: delta adulterado nunca le nem grava fora; o ensaio decide
        long passed = 0;
        for (long i = 0; i < step; i++) {
            std::mt19937 q(from * 100000 + i);
            Bytes bad = f;
            for (int k = 1 + q() % 4; k--;) bad[q() % bad.size()] ^= 1 << q() % 8;
            if (q() % 4 == 0) bad.resize(q() % bad.size());
            arm(base, neu, bad, r);
            IpIo dry = io;
            dry.emit = emit;
            g_emit.clear();
            IpControl c;
            ip_control(&io, &c);
            passed += ip_apply(&g_w, &dry, &c.fwd, 0);
            ip_apply(&g_w, &io, &c.fwd, IP_SECTOR);
        }
        printf("%ld adulterados, %ld decodificaram (barrados pelo hash)\n", step, passed);
    }
    return 0;
}
