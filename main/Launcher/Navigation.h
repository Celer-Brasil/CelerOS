#pragma once

#include <cstdint>
#include "../Display/DisplayMetrics.h"

namespace launcher {

enum class Destination : uint8_t { None, Home, Recent };

// Reconhecedor do arrasto que nasce na borda inferior das telas nativas
// (hook de gestos): soltar rapido fica com a tela, segurar depois de subir
// abre Recentes. Contar a pausa depois de subir evita confundir um toque
// longo com Recentes.
struct BottomGesture {
    uint32_t crossed = 0;
    bool armed = false;

    void move(int dx, int dy, int threshold, uint32_t now) {
        if (-dy < threshold || dx >= -dy || -dx >= -dy) {
            armed = false;  // voltou para a borda ou virou o gesto
        } else if (!armed) {
            crossed = now;
            armed = true;
        }
    }
    Destination release(uint32_t now) {
        if (!armed) return Destination::None;
        armed = false;
        return now - crossed >= 320 ? Destination::Recent : Destination::Home;
    }
};

template<class Rect>
struct RecentLayout {
    const UI::DisplayMetrics& m;
    bool wide() const { return m.wide; }
    Rect card(int i, int count) const {
        const int gap = m.gap(), cols = wide() ? 4 : 2;
        const int width = (m.w - 2 * m.margin() - (cols - 1) * gap) / cols;
        const int available = home().y - clear().y - clear().h - 2*gap - 30;
        const int height = wide() ? available * 4/5 : (available - gap)/2;
        const int left = count >= cols ? m.margin() : (m.w - count * width - (count - 1) * gap) / 2;
        const int top = clear().y + clear().h + gap + (count <= cols ? (available - height)/2 : 0);
        return {left + i % cols * (width + gap), top + i / cols * (height + gap), width, height};
    }
    Rect dismiss(Rect r) const { return {r.x + r.w - m.target, r.y, m.target, m.target}; }
    Rect clear() const {
        const int width = std::max(138, m.dp(152));
        return {m.w - m.margin() - width, m.gap(), width, m.target};
    }
    Rect home() const {
        const int width = m.dp(156);
        return {(m.w - width)/2, m.h - m.target - 18, width, m.target};
    }
};

// A UI consome o destino somente quando o launcher voltou a ser o topo.
void navigate(Destination to);
Destination takeDestination();

}  // namespace launcher
