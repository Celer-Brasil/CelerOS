#include <stdio.h>
#include <assert.h>
#include "common/celer_screen.h"
uint32_t core_smb(void *, int32_t, uintptr_t);
static uint16_t panel[600][1024];
static int16_t pcm[2048];

int main(void) {
    CelerScreen target = {&panel[0][192], 1024, 640, 600, 0, 1, NULL, NULL};
    assert(core_smb(pcm, 0, 4) == 1);
    int sound = 0;
    for (int i = 0; i < 1200; i++) {
        target.arg = (i >= 80 && i < 85 ? 8 : 0) | (i >= 290 ? 130 : 0) |
                     (i >= 320 && i % 50 < 25 ? 1 : 0);
        uint32_t n = core_smb(pcm, 1, (uintptr_t)&target);
        if (n < 1400 || n > 1500) { printf("Falha no quadro %d: %u\n", i, n); return 1; }
        for (unsigned j = 0; j < n/2; j++) if (pcm[j]) sound++;
        uint32_t pos = core_smb(pcm, 3, 0);
        if (i == 360) assert((pos & 65535) > 100 && (pos >> 16) < 432);
        if (i == 420) assert((pos & 65535) > 250);
    }
    assert(sound > 1000);
    for (unsigned w = 1; w <= 8; w++) for (unsigned l = 1; l <= 4; l++) {
        unsigned id = w * 256 + l;
        assert(core_smb(pcm, 0, 4) == 1 && core_smb(pcm, 5, id) == 1);
        for (int i = 0; i < 320; ++i) {
            target.arg = i == 80 ? 8 : 0;
            uint32_t n = i % 4 ? core_smb(pcm, 2, target.arg) : core_smb(pcm, 1, (uintptr_t)&target);
            assert(n >= 1400 && n <= 1500);
        }
        assert(core_smb(pcm, 6, 0) == id);
    }
    puts("OK: movimento, salto, PCM e inicio das 32 fases");
    return 0;
}
