#pragma once

namespace rv_display {
static uint32_t changedDecor[Bands];
// A tela direta conserva pixels entre chamadas. Se a camera estiver parada,
// nao reescreva uma faixa sem atores, efeitos ou controles alterados.
// Mantenha o mapa de blocos para apagar o desenho antigo quando algo mudar.
struct ControlCache {
    bool valid;
    int data[10];
    template <class... Args> bool reuse(bool stable, int x0, int x1, int y0, int y1, Args... values) {
        static_assert(sizeof...(values) <= 10);
        const int next[10] = {int(values)...};
        return reuseKeys(stable, x0, x1, y0, y1, next);
    }
    bool reuseKeys(bool stable, int x0, int x1, int y0, int y1, const int (&next)[10]) {
        const unsigned mask = (~0u << (x0 / TileW)) & (~0u >> ((W - 1 - x1) / TileW));
        for (int j = y0 / TileH; j <= y1 / TileH; j++)
            if ((layer.tiles[j] | changedLight[j] | changedDecor[j]) & mask)
                stable = false;
        bool same = valid && stable && !__builtin_memcmp(data, next, sizeof data);
        valid = stable;
        if (!same) {
            __builtin_memcpy(data, next, sizeof data);
            return false;
        }
        for (int j = y0 / TileH; j <= y1 / TileH; j++) {
            retained.tiles[j] |= panelCache.last.tiles[j] & mask;
            panelCache.last.tiles[j] &= ~mask;
        }
        return true;
    }
    static inline Layers retained;
};
struct HudCache {
    ControlCache top, bottom, stick, fire, motion, throws, recall;
    ControlCache score, rate, menu, spells, store;
    ControlCache radar, clock, ranking, nextGun, secondary, bar, feed;
    ::feed::History displayed;
};
static HudCache hud;
} // namespace rv_display
