#pragma once
#include "Kui.h"
#include "../Hardware/BoardIO.h"
#include <cstdio>

namespace kui {
/** Na paisagem larga ha espaco tambem para o estado sem leitura. */
inline bool wideBattery() {
    return UI::W >= 800 && UI::W > UI::H && Board::profile().batteryPin >= 0;
}

/** Largura ocupada pelo nivel, percentual e fonte externa na tela larga. */
inline int drawBatteryGlyph(Canvas& c, int pct, int st, int right, int cy, int room, int (*unit)(int)) {
    if (pct < 0 && !wideBattery()) return 0;
    const bool chg = st > 0 && (st & 1);
    const int bw = unit(20), bh = unit(10), tip = unit(2) > 1 ? unit(2) : 2;
    char b[16];
    if (pct < 0) snprintf(b, sizeof(b), "?");
    else snprintf(b, sizeof(b), "%d%%", pct);
    const auto f = kui::type::caption();
    const int tw = c.textWidth(b, f);
    const int width = bw + tip + unit(4) + tw;
    if (width > room) return 0;
    const int x = right - bw - tip, y = cy - bh / 2;
    c.drawRoundRect({x, y, bw, bh}, unit(2), THEME_TEXT_DIM);
    c.fillRect({x + bw, y + bh / 4, tip, bh / 2}, THEME_TEXT_DIM);
    const uint32_t col = chg ? THEME_OK : pct <= 15 ? THEME_ERR : pct <= 30 ? THEME_WARN : THEME_TEXT;
    const int inner = (bw - 4) * pct / 100;
    if (inner > 0) c.fillRect({x + 2, y + 2, inner, bh - 4}, col);
    if (chg) {  // raio por cima do nivel
        const int mx = x + bw / 2;
        c.fillTriangle(mx + unit(2), y - 1, mx - unit(4), cy + 1, mx, cy + 1, THEME_ON_ACCENT);
        c.fillTriangle(mx - unit(2), y + bh + 1, mx + unit(4), cy - 1, mx, cy - 1, THEME_ON_ACCENT);
    }
    c.text(b, x - unit(4), cy, f, chg ? THEME_OK : THEME_TEXT_DIM, MR_DATUM);
    if (wideBattery() && st > 0 && (st & (2 | 8))) {
        // A conexao por si so nao acende o raio de carga.
        const char* source = (st & 2) ? "USB" : "USB?";
        const int extra = unit(5) + c.textWidth(source, f);
        if (width + extra <= room) {
            c.text(source, right - width - unit(5), cy, f,
                   (st & 2) ? THEME_ACCENT : THEME_WARN, MR_DATUM);
            return width + extra;
        }
    }
    return width;
}
}  // namespace kui
