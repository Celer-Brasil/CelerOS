#pragma once

#include <algorithm>
#include <cmath>

namespace UI {

// Geometria fisica e logica do sistema. O canvas legado 240x320 e seus
// conversores continuam independentes da escala escolhida para o sistema.
struct DisplayMetrics {
    enum Scale { Compact, Normal, Large };
    enum Labels { Auto, SmallText, LargeText };

    int w = 0, h = 0, diagonal100 = 0, ppi = 0;
    int dpi = 160, widthDp = 0, heightDp = 0;
    int target = 48, header = 0, footer = 0, gridTop = 0, gridHeight = 0;
    int columns = 1, rows = 1;
    bool wide = false, bigLabels = false;
    Scale scale = Normal;
    Labels labels = Auto;

    int dp(int value) const { return (value * dpi + 80) / 160; }
    int margin() const { return std::clamp(dp(wide ? 24 : 16), 12, w / 16 + 12); }
    int gap() const { return std::clamp(dp(10), 7, 16); }

    void measure(int width, int height, int inches100) {
        w = width;
        h = height;
        diagonal100 = inches100;
        // Uma raiz por inicializacao. Sem vidro ou diagonal conhecida,
        // manter ppi desconhecido e usar a densidade logica de referencia.
        ppi = w > 0 && h > 0 && inches100 > 0
            ? int(std::sqrt(float(w)*w + float(h)*h) * 100 / inches100 + 0.5f) : 0;
        configure(scale, labels);
    }

    void configure(Scale size, Labels text) {
        scale = size;
        labels = text;
        const int physical = ppi ? ppi : 160;
        const int pct = size == Compact ? 85 : size == Large ? 120 : 100;
        dpi = std::max(1, (physical * pct + 50) / 100);
        widthDp = w * 160 / dpi;
        heightDp = h * 160 / dpi;
        // Uma janela larga precisa de espaco logico e de proporcao para
        // duas colunas. Uma tela quadrada em alta resolucao nao vira tablet.
        wide = widthDp >= 600 && w * 4 >= h * 5;
        bigLabels = text == LargeText || (text == Auto && (wide ? size != Compact : size == Large));
        // Compactar nao encolhe o alvo abaixo de 48 dp na densidade fisica.
        target = std::min(std::max(dp(48), (physical * 48 + 80) / 160), std::max(1, h / 7));
        header = std::clamp(dp(84), 80, std::max(80, h / 5));
        footer = std::max(target, std::min(dp(54), h / 7));
        gridTop = header + std::min(dp(8), 12);
        gridHeight = std::max(1, h - gridTop - footer);
        // Icones nativos de 64 px, duas fontes rasterizadas e uma folga
        // para o realce. A divisao acontece na troca de escala, nunca no drag.
        const int cellW = std::max(bigLabels ? 112 : 88, dp(wide ? 150 : 110));
        const int cellH = std::max(bigLabels ? 108 : 100, dp(102));
        columns = std::clamp(w / cellW, 1, 10);
        rows = std::clamp(gridHeight / cellH, 1, 8);
    }
};

#if CONFIG_CELEROS_LAUNCHER_HOME
inline DisplayMetrics metrics;
#endif

// Compartilhar limites entre composicao, toque, foco e testes de bancada.
template<class Rect>
struct HomeLayout {
    const DisplayMetrics& m;

    int buttonH() const { return std::max(m.target, std::min(m.dp(62), m.h / 8)); }
    int buttonY() const { return m.h - buttonH() - m.gap() * 2; }
    int headingH() const { return std::clamp(m.dp(38), 32, m.h / 12); }
    int sectionH() const { return (buttonY() - m.gap() - m.header) / 2; }
    int heading(int row) const { return m.header + row * sectionH() + headingH() / 2; }
    Rect row(int index) const {
        return {m.margin(), m.header + index * sectionH() + headingH(),
                m.w - 2 * m.margin(), sectionH() - headingH()};
    }
    Rect slot(int i) const {
        if (i < 8) {
            const Rect r = row(i / 4);
            const int width = r.w / 4;
            return {r.x + i % 4 * width, r.y, width, r.h};
        }
        const int h = buttonH(), y = buttonY();
        const int w = (m.w - 2 * m.margin() - h - 3 * m.gap()) / 3;
        if (i == 11) return {m.w - m.margin() - h, y, h, h};
        return {m.margin() + (i - 8) * (w + m.gap()), y, w, h};
    }
    Rect search() const {
        const int width = std::min(m.w / 2, m.dp(440));
        const int height = std::min(m.header - 10, std::max(m.target, m.dp(56)));
        return {(m.w - width) / 2, (m.header - height) / 2, width, height};
    }
};

template<class Rect>
struct AppearanceLayout {
    const DisplayMetrics& m;
    // Uma linha por preferencia de "Tela inicial" (o rodape da borda inferior
    // nao e mais opcao: a borda de baixo e sempre navegacao).
    enum { rows = 3 };
    int top() const { return std::max(m.target + 24, m.h / 6); }
    int rowH() const { return (m.h - top() - 12) / rows; }
    int left() const { return m.wide ? m.w * 2 / 5 : m.margin(); }
    Rect done() const { return {m.w - m.margin() - 116, (top() - m.target)/2, 116, m.target}; }
    Rect choice(int row, int col) const {
        const int n = row < 2 ? 3 : 2;
        const int width = (m.w - left() - m.margin() - (n-1)*m.gap()) / n;
        const int height = std::max(m.target, rowH() / 2);
        return {left() + col * (width + m.gap()), top() + (row+1)*rowH() - height - 5, width, height};
    }
};
}  // namespace UI
