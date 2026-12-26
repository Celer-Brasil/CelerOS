#pragma once

namespace kui {

/** Duas metades de 3/8 da tela, com margem so na borda externa. */
struct SplitKeyboard {
    int width, margin, gap;

    int side() const { return width * 3 / 8; }
    int keyWidth() const { return (side() - margin - 4 * gap) / 5; }
    bool inGap(int x) const { return x >= side() && x < width - side(); }

    enum Row { Normal, Space, Dial };

    // Em linhas impares, os dois polegares alcancam a tecla do meio
    // (G, V, espaco). O discador conserva o 3x3 completo de cada lado.
    template<class Emit>
    void row(int count, Row type, Emit emit) const {
        const int n = type == Dial ? count : (count + 1) / 2;
        const int slots = type == Space ? n + 1 : n;
        const int span = side() - margin + gap;
        for (int right = 0; right < 2; ++right) {
            const int origin = right ? width - side() : margin;
            const int first = right ? count - n : 0;
            int slot = 0;
            for (int i = first; i < first + n; ++i) {
                const int x = slot * span / slots;
                // A barra de espaco vale duas teclas em cada metade.
                slot += type == Space && i == count / 2 ? 2 : 1;
                emit(i, origin + x, slot * span / slots - x - gap);
            }
        }
    }
};

}  // namespace kui
