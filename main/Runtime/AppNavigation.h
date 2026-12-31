#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdlib>

// Uma unica geometria em pixels para o desenho, a reserva e o toque.
// Somente o dedo primario entra aqui. Nao sequestrar um drag iniciado no app.
// A borda inferior e da navegacao (nunca dos paineis): com a barra oculta, o
// toque que nasce nela revela os botoes em vez de chegar ao app.
struct AppNavigation {
    enum Button : uint8_t { None, Back, Home, Recent };
    enum Capture : uint8_t { Free, Reveal, Press };
    int width, height, bar, pitch, edge;
    bool fixed, down, shown, backHandler, backPending;
    Capture capture;
    Button hot;
    int startX, startY;
    uint32_t lastTouch;

    // edge = espessura da borda inferior do sistema (px). Com a barra oculta e
    // a faixa inteira que revela: o dedo pousa em qualquer ponto dela.
    void reset(int w, int h, int target, bool pin, int edgePx) {
        *this = {};
        width = w;
        height = h;
        bar = std::clamp(target, 36, std::max(36, h / 7));
        pitch = std::min(w / 4, bar * 3);
        edge = std::clamp(edgePx, 1, bar);
        fixed = pin;
    }
    int center(int i) const { return width / 2 + (i - Home) * pitch; }
    int top() const { return height - bar; }
    Button hit(int x, int y) const {
        if (y < top() || y >= height) return None;
        for (int i = Back; i <= Recent; ++i)
            if (x >= center(i) - pitch/2 && x < center(i) + pitch/2) return Button(i);
        return None;
    }
    bool visible(bool native) const { return (fixed && !native) || shown; }
    void reveal(uint32_t now) { shown = true; lastTouch = now; }
    void expire(uint32_t now) {
        if (capture == Free && now - lastTouch >= 3000) shown = false;
    }
    // Retorno true = a sequencia pertence ao sistema, inclusive se cancelada.
    bool poll(bool pressed, int x, int y, bool native, uint32_t now, Button& action) {
        action = None;
        const bool began = pressed && !down;
        down = pressed;
        if (began) {
            startX = x;
            startY = y;
            if (visible(native) && y >= top()) {
                capture = Press;
                hot = hit(x, y);
            } else if (!visible(native) && y >= height - edge) {
                capture = Reveal;
            }
        }
        if (capture == Free) return false;
        lastTouch = now;
        if (!pressed) {
            action = hot;
            capture = Free;
            hot = None;
        } else if (capture == Reveal) {
            if (startY - y >= bar/2 && std::abs(x - startX) < startY - y) reveal(now);
        } else if (hit(x, y) != hot || std::abs(x - startX) > bar/2 || std::abs(y - startY) > bar/2) {
            hot = None;  // arrastar entre botoes cancela ate o release
        }
        return true;
    }
    bool takeBack() {
        bool pending = backPending;
        backPending = false;
        return pending;
    }
};
