// Simula o saldo da regiao preferida e conta as varreduras dos heaps do IDF.
#include <cassert>
#include <cstddef>
#include <cstdint>

enum : uint32_t {
    MALLOC_CAP_8BIT = 1, MALLOC_CAP_IRAM_8BIT = 2,
    MALLOC_CAP_INTERNAL = 4, MALLOC_CAP_SPIRAM = 8
};
namespace Board {
struct Profile { bool hasPsram; };
static Profile board;
static const Profile& profile() { return board; }
}
namespace CelerKernel {
static char tag;
static void* const kBackgroundHeap = &tag;
}
static size_t freeBytes;
static int reads;
static size_t heap_caps_get_free_size(uint32_t caps) {
    assert(caps == (Board::board.hasPsram ? MALLOC_CAP_INTERNAL : MALLOC_CAP_8BIT));
    ++reads;
    return freeBytes;
}
#include "heap_caps_body.inc"

static void check(size_t size, uint32_t first, uint32_t second) {
    uint32_t a, b;
    duk_caps(nullptr, size, &a, &b);
    assert(a == first && b == second);
}

// Heap de fundo com PSRAM (e o do app quando a placa pede): nunca gasta a
// RAM interna nem consulta o saldo. Sem PSRAM a politica e a mesma do app.
static void alwaysPsram(void* udata) {
    uint32_t a, b;
    Board::board.hasPsram = true;
    freeBytes = 1024 * 1024;
    reads = 0;
    for (int i = 0; i < 200; ++i) {
        duk_caps(udata, 64, &a, &b);
        assert(a == (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) && b == MALLOC_CAP_8BIT);
    }
    assert(reads == 0);
}

static void exercise(bool psram) {
    Board::board.hasPsram = psram;
    const size_t reserve = psram ? kInternalReserve : kDramReserve;
    const uint32_t spill = psram ? MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT : MALLOC_CAP_IRAM_8BIT;
    const uint32_t fallback = psram ? MALLOC_CAP_8BIT : MALLOC_CAP_IRAM_8BIT;
    s_capsCalls = kCapsRefresh;
    reads = 0;
    freeBytes = reserve;
    for (int i = 0; i < 64; ++i) check(32, spill, MALLOC_CAP_8BIT);
    assert(reads == 8);
    freeBytes += 8192;
    for (int i = 0; i < 64; ++i) check(32, MALLOC_CAP_8BIT, fallback);
    assert(reads == 9);

    // A reserva foi consumida por outra task. Um bloco grande logo apos
    // o transbordo deve perceber a recuperacao sem esperar mais 7 blocos.
    freeBytes = reserve - 1;
    check(32, spill, MALLOC_CAP_8BIT);
    freeBytes = reserve + 1024;
    check(512, MALLOC_CAP_8BIT, fallback);
    assert(reads == 11);
    freeBytes = reserve;
    check(512, spill, MALLOC_CAP_8BIT);
    assert(reads == 12);

    // Mesmo sem A2DP a reserva precisa sobreviver a um bloco grande.
    freeBytes = reserve + 64;
    check(512, spill, MALLOC_CAP_8BIT);
    assert(reads == 13);
    // Folga pequena: nao varrer todos os heaps a cada bloco do compile.
    reads = 0;
    for (int i = 0; i < 64; ++i) check(128, spill, MALLOC_CAP_8BIT);
    assert(reads == 8);
    check(64, spill, MALLOC_CAP_8BIT);
    check(32, MALLOC_CAP_8BIT, fallback);
    check(32, spill, MALLOC_CAP_8BIT);
    freeBytes = reserve + 4096;
    check(2048, MALLOC_CAP_8BIT, fallback);
}

int main() {
    exercise(false);
    alwaysPsram(CelerKernel::kBackgroundHeap);
    if (kJsHeapPsram) alwaysPsram(nullptr);
    else exercise(true);
}
