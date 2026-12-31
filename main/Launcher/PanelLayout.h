#pragma once

#include "../Display/DisplayMetrics.h"

namespace panels {

// Mesma geometria para o desenho, o toque e a area de atualizacao parcial.
template<class Rect>
struct Layout {
    const UI::DisplayMetrics& m;
    bool wide() const { return m.wide; }
    int margin() const { return m.margin(); }
    int gap() const { return m.gap(); }
    // Unidade dos glifos originais. Conservar a legibilidade da fonte fixa.
    int sy(int v) const { return (v * std::clamp(m.dp(16), 15, 19) + 5) / 10; }

    Rect close() const {
        const int d = std::max(m.target, m.dp(52));
        return {m.w - margin() - d, gap(), d, d};
    }
    Rect toggle() const {
        const int width = std::max(138, m.dp(wide() ? 168 : 128));
        return {close().x - gap() - width, close().y, width, close().h};
    }
    int tileTop() const { return close().h + 2*gap(); }
    Rect tile(int slot, bool expanded) const {
        const int cols = expanded ? 2 : 4;
        const int width = (m.w - 2 * margin() - (cols - 1) * gap()) / cols;
        const int available = m.h - tileTop() - (wide() ? 4 : 5)*gap();
        // Na pilha vertical reservar a faixa de toque e o rotulo do medidor.
        const int pair = wide() ? available / 3 : std::min(available / 4, available / 2 - m.target - 32);
        const int height = expanded ? pair : std::max(68, m.dp(wide() ? 72 : 64));
        return {margin() + slot % cols * (width + gap()),
                tileTop() + slot / cols * (height + gap()), width, height};
    }
    Rect meter(int slot) const {
        const int width = wide() ? tile(0, true).w : m.w - 2 * margin();
        const int top = tile(2, true).y + tile(2, true).h + gap();
        const int height = (m.h - top - (wide() ? 2 : 3)*gap()) / (wide() ? 1 : 2);
        return {margin() + (wide() ? slot * (width + gap()) : 0),
                top + (wide() ? 0 : slot * (height + gap())), width, height};
    }
    Rect track(int slot, bool mute) const {
        const Rect r = meter(slot);
        const int pad = sy(18), extra = mute ? m.target : 0;
        const int height = std::max(m.target, r.h/2);
        return {r.x + pad + extra, r.y + r.h - height - 3, r.w - 2*pad - extra, height};
    }
    Rect clear() const {
        const int width = std::max(132, m.dp(136));
        return {m.w - margin() - width, tileTop() + tile(0, false).h + gap(), width, m.target};
    }
    int listTop() const { return clear().y + clear().h + gap(); }
    int bottom() const { return m.h - gap(); }
    int rowHeight(bool open) const {
        return open ? std::min(bottom() - listTop(), std::max(176, m.dp(188)))
                    : std::max(76, m.dp(86));
    }
};

enum class Action { None, Expand, Collapse, Close };

// O gesto que chega ao topo rolando a lista nao pode tambem expandir.
// Usar a posicao no PRESS. Soltar sobre um atalho nao e clicar nele.
// Como no Android: arrastar para cima fecha a bandeja mesmo com a lista
// rolavel, desde que o dedo pouse com ela ja no fim.
inline Action vertical(bool expanded, bool down, bool inList, bool atTop, bool scrollable,
                       bool atBottom = false) {
    if (expanded) return down ? Action::None : Action::Collapse;
    if (down) return !inList || atTop ? Action::Expand : Action::None;
    return !inList || !scrollable || atBottom ? Action::Close : Action::None;
}

inline int reveal(int scroll, int top, int height, int viewport) {
    if (top < scroll) return top;
    if (top + height > scroll + viewport) return top + height - viewport;
    return scroll;
}

}  // namespace panels
