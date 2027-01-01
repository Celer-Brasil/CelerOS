#pragma once
#include <stdint.h>

// Passo fixo de 20 ms. Posicoes em mm, velocidade em mm/passo.
// Uma leitura imutavel permite dividir os agentes sem depender da ordem.
enum { CELER_SWARM_MAX = 512, CELER_SWARM_BATCH = 256 };
typedef struct {
    int16_t x, y, z, vx, vy, vz;
    uint16_t phase;   // uma volta em 65536 unidades
    int16_t bank;     // inclinacao da animacao em milesimos de radiano
} CelerAgent;

static inline int swarmLimit(int v, int limit) {
    return v < -limit ? -limit : v > limit ? limit : v;
}

// Arena x = +/-8000, y = +/-4300. Celulas de 1024 mm.
// Os agentes fora da arena entram na celula da borda ate o primeiro passo.
typedef struct {
    int16_t head[16*10], next[CELER_SWARM_MAX];
} CelerSwarmGrid;

static inline int swarmCell(int p, int half) {
    int c = (p + 32768) / 1024 - 32 + half;
    return c < 0 ? 0 : c >= 2*half ? 2*half-1 : c;
}

static inline void celerSwarmIndex(CelerSwarmGrid* g, const CelerAgent* src, unsigned n) {
    for (int k = 0; k < 160; ++k) g->head[k] = -1;
    for (int i = (int)n-1; i >= 0; --i) {
        int cell = swarmCell(src[i].y, 5)*16 + swarmCell(src[i].x, 8);
        g->next[i] = g->head[cell];
        g->head[cell] = (int16_t)i;
    }
}

// Os dois bandos (indices pares e impares) perseguem ou evitam o vizinho
// adversario mais proximo. Separacao por contato no plano de voo.
static inline void celerSwarmRange(const CelerSwarmGrid* g, const CelerAgent* src,
                                   unsigned first, unsigned end, CelerAgent* dst) {
    for (unsigned i = first; i < end; ++i) {
        CelerAgent a = src[i];
        int x = a.x, y = a.y, ax = 0, ay = 0, tx = 0, ty = 0;
        int cx = swarmCell(x, 8), cy = swarmCell(y, 5);
        uint32_t best = UINT32_MAX;
        int target = CELER_SWARM_MAX;
        // O primeiro quadrado cobre todos os contatos. Expandir em aneis
        // ate excluir alvos melhores. Empate sempre pelo menor indice.
        for (int r = 1; r <= 15; ++r) {
            for (int row = cy-r; row <= cy+r; ++row) {
                if ((unsigned)row >= 10) continue;
                int step = (r == 1 || row == cy-r || row == cy+r) ? 1 : 2*r;
                for (int col = cx-r; col <= cx+r; col += step) {
                    if ((unsigned)col >= 16) continue;
                    for (int j = g->head[row*16+col]; j >= 0; j = g->next[j]) {
                        int dx = src[j].x - x, dy = src[j].y - y;
                        uint32_t d = (uint32_t)dx * dx + (uint32_t)dy * dy;
                        if (d < 420u*420u) { ax -= dx; ay -= dy; }
                        if (((i ^ j) & 1u) && (d < best || (d == best && j < target))) {
                            best = d;
                            target = j;
                            tx = dx;
                            ty = dy;
                        }
                    }
                }
            }
            if (best < (uint32_t)(r*r)*1024u*1024u) break;
        }
        int chase = (i & 1) ? -1 : 1;
        int vx = swarmLimit(a.vx + swarmLimit(ax/32 + chase*tx/96 - x/1024, 12), 98);
        int vy = swarmLimit(a.vy + swarmLimit(ay/32 + chase*ty/96 - y/1024, 12), 98);
        x += vx;
        y += vy;
        if (x < -8000 || x > 8000) { x = swarmLimit(x, 8000); vx = -vx*7/8; }
        if (y < -4300 || y > 4300) { y = swarmLimit(y, 4300); vy = -vy*7/8; }
        // Salto balistico e impulso de decolagem ao tocar o solo.
        int vz = swarmLimit(a.vz - 4, 120);
        int z = a.z + vz;
        if (z <= 0) { z = 0; vz = 54 + (int)(i % 31); }
        if (z > 1800) { z = 1800; vz = -vz; }
        a.phase = (uint16_t)(a.phase + 2000 + 13*(vx < 0 ? -vx : vx));
        int flap = (a.phase < 32768 ? a.phase : 65535 - a.phase) / 32 - 512;
        a.bank = (int16_t)(flap + 4 * vx);
        a.x = (int16_t)x; a.y = (int16_t)y; a.z = (int16_t)z;
        a.vx = (int16_t)vx; a.vy = (int16_t)vy; a.vz = (int16_t)vz;
        dst[i-first] = a;
    }
}
