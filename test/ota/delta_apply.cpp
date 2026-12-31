// Aplica um delta no PC com o mesmo OtaDelta.h do firmware (test/test_ota_delta.py).
// uso: delta_apply base delta saida pedaco     -> 0 ok, 1 recusado
//      delta_apply --fuzz base delta rodadas   -> 0 se nada saiu do limite
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wextra"
#include "../../components/LovyanGFX/src/lgfx/utility/lgfx_miniz.c"
#pragma GCC diagnostic pop
#include "../../main/OTA/OtaDelta.h"

using Bytes = std::vector<uint8_t>;

static Bytes load(const char* p) {
    Bytes b;
    FILE* f = fopen(p, "rb");
    if (!f) { perror(p); exit(2); }
    uint8_t buf[65536];
    for (size_t n; (n = fread(buf, 1, sizeof buf, f)) > 0;) b.insert(b.end(), buf, buf + n);
    fclose(f);
    return b;
}

struct Job {
    const Bytes& base;
    size_t limit;  // tamanho do "slot"
    Bytes out;
};

static bool run(Job& j, const Bytes& d, size_t step) {
    const OtaDelta::Io io = {
        &j,
        [](void* c, const OtaDeltaHeader& h) {
            Job& j = *(Job*)c;
            return h.baseLen == j.base.size() && h.targetLen <= j.limit;
        },
        [](void* c, uint32_t off, void* dst, size_t n) {
            Job& j = *(Job*)c;
            if (off > j.base.size() || n > j.base.size() - off) { puts("LEITURA FORA DA BASE"); abort(); }
            memcpy(dst, j.base.data() + off, n);
            return true;
        },
        [](void* c, const void* src, size_t n) {
            Job& j = *(Job*)c;
            if (n > j.limit - j.out.size()) { puts("ESCRITA FORA DO SLOT"); abort(); }
            j.out.insert(j.out.end(), (const uint8_t*)src, (const uint8_t*)src + n);
            return true;
        }};
    auto inf = std::make_unique<lgfx_tinfl_decompressor>();
    auto win = std::make_unique<uint8_t[]>(OtaDelta::kWindow);
    auto delta = std::make_unique<OtaDelta>(io, inf.get(), win.get());
    for (size_t i = 0; i < d.size(); i += step)
        if (!delta->feed(d.data() + i, step < d.size() - i ? step : d.size() - i)) return false;
    return delta->finished();
}

int main(int argc, char** argv) {
    if (argc != 5) return 2;
    const bool fuzz = !strcmp(argv[1], "--fuzz");
    const Bytes base = load(argv[fuzz ? 2 : 1]), delta = load(argv[fuzz ? 3 : 2]);
    const size_t slot = 0x640000;
    if (!fuzz) {
        Job j{base, slot, {}};
        if (!run(j, delta, (size_t)atoi(argv[4]))) return 1;
        FILE* f = fopen(argv[3], "wb");
        if (!f || fwrite(j.out.data(), 1, j.out.size(), f) != j.out.size() || fclose(f)) return 2;
        return 0;
    }
    srand(1);
    for (int i = atoi(argv[4]); i > 0; i--) {
        Bytes d = delta;
        for (int k = 1 + rand() % 6; k > 0; k--) d[68 + rand() % (d.size() - 68)] = (uint8_t)rand();
        if (rand() % 4 == 0) d.resize(80 + rand() % (d.size() - 80));
        Job j{base, slot, {}};
        run(j, d, 1 + rand() % 3000);
    }
    return 0;
}
