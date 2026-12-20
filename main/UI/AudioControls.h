#pragma once
#include "Kui.h"
#include "../Bluetooth/BtAudio.h"
#include "../Hardware/BoardIO.h"
#include <cstdio>
#include <cstring>

namespace AudioControls {
using BtAudio::Route;

/** Estado da saida para o launcher e os ajustes. O nome pode chegar depois do enlace. */
struct Output {
    Route route = Route::Speaker;
    BtAudio::Peer peer{};
    int volume = -1;

    bool refresh() {
        BtAudio::Peer p;
        const auto next = BtAudio::route(&p);
        const int pct = BoardIO::volumePct();
        if (volume == pct && route == next && !strcmp(p.name, peer.name) && !strcmp(p.addr, peer.addr))
            return false;
        volume = pct;
        route = next;
        peer = p;
        return true;
    }

    const char* label() const {
        switch (route) {
            case Route::Scanning: return "Buscando fones...";
            case Route::Connecting: return "Conectando...";
            case Route::Disconnecting: return "Desconectando...";
            case Route::Headphones: return peer.name[0] ? peer.name : "Fones Bluetooth";
            default: return "Alto-falante";
        }
    }
    uint32_t color() const {
        return route == Route::Headphones ? THEME_ACCENT : route == Route::Speaker ? THEME_TEXT_DIM : THEME_WARN;
    }
};

inline void headphones(kui::Canvas& c, int x, int y, int r, uint32_t color) {
    const int t = r / 4;
    c.fillArc(x, y, r - t, r, 180, 360, color);
    for (int side : {-1, 1})
        c.fillRoundRect({x + side * (r - t) - t, y - t, 2 * t + 1, r}, t, color);
}

inline void speaker(kui::Canvas& c, int x, int y, int r, int pct) {
    const uint32_t col = pct ? THEME_TEXT : THEME_WARN;
    const int t = r / 4;
    c.fillRect({x - r, y - 2*t, 3*t, 4*t}, col);
    c.fillTriangle(x - r, y, x - t, y - r, x - t, y + r, col);
    if (!pct) {
        for (int i = 0; i < t; ++i) {
            c.drawLine(x + t, y - 2*t + i, x + r, y + 2*t + i, col);
            c.drawLine(x + t, y + 2*t + i, x + r, y - 2*t + i, col);
        }
    } else {
        c.fillArc(x - t, y, 2*t, 3*t, 315, 405, col);
        if (pct > 50) c.fillArc(x - t, y, 4*t, 5*t, 315, 405, col);
    }
}

inline void percent(kui::Canvas& c, int right, int y, int pct) {
    char b[12];
    snprintf(b, sizeof(b), "%d%%", pct);
    c.text(b, right, y, kui::type::caption(), pct ? THEME_TEXT : THEME_WARN, MR_DATUM);
}

/** Somente toques do usuario. Um app sem permissao nao altera o nivel de retorno. */
inline int toggleMute(int current) {
    static int previous = 25;
    if (!current) return previous;
    previous = current;
    return 0;
}
}  // namespace AudioControls
