#pragma once
namespace rv_display {
/** Soma saturada com canais separados para o brilho nao trocar de cor. */
static Ink illuminate(Ink dst, Ink light) {
    const unsigned red = std::min(31, (dst >> 11) + (light >> 11));
    const unsigned green = std::min(63, ((dst >> 5) & 63) + ((light >> 5) & 63));
    const unsigned blue = std::min(31, (dst & 31) + (light & 31));
    return (red << 11) | (green << 5) | blue;
}

static void drawFlashes() {
    const auto &batch = state.lights;
    // O outro campo sera reconstruido por visibility() antes da proxima troca.
    auto &lit = buffers[mask == buffers];
    unsigned first = 0;
    for (unsigned i = 0; i < batch.count; ++i) {
        const auto &l = batch.data[i];
        const int x = l.eye.x >> 4, y = l.eye.y >> 4, r = (l.radius + 2) / 4;
        unsigned begin = first;
        first = l.end;
        if (!r || (state.sight.active && !mask->intersects(x, y, r)))
            continue;
        const int top = std::max(0, y - r), bottom = std::min(H - 1, y + r);
        const int left = std::max(0, x - r), right = std::min(W - 1, x + r);
        if (top > bottom || left > right)
            continue;
        __builtin_memset(lit.bits[top], 0, sizeof(lit.bits[0]) * (bottom - top + 1));
        for (unsigned j = begin; j < first; ++j)
            lit.triangle(l.eye, batch.edges[j].a, batch.edges[j].b);
        // Curva fisica do PC em funcao da distancia ao quadrado.
        // Uma tabela por luz evita raiz e divisao por pixel.
        Ink ramp[128];
        const float inv = 1.f / (l.core * l.core);
        for (int n = 0; n < 128; ++n) {
            const float d2 = n / 128.f, window = 1.f - d2 * d2;
            const float gain = (l.alpha / 255.f) * window * window / (1.f + d2 * inv);
            auto scale = [&](int channel) { return int(channel * gain + .5f); };
            ramp[n] = (scale(l.color >> 11) << 11) | (scale((l.color >> 5) & 63) << 5) | scale(l.color & 31);
        }
        const int factor = (128 << 15) / (r * r);
        for (int j = top; j <= bottom; ++j) {
            const int dy = (j - y) * (j - y);
            for (int word = left / 32; word <= right / 32; ++word) {
                auto bits = lit.bits[j][word];
                if (state.sight.active)
                    bits &= mask->bits[j][word];
                if (!bits)
                    continue;
                const int start = word * 32;
                prepare(start + __builtin_ctz(bits), j, 32 - __builtin_clz(bits) - __builtin_ctz(bits), 1);
                while (bits) {
                    const int k = start + __builtin_ctz(bits);
                    bits &= bits - 1;
                    unsigned n = (unsigned(dy + (k - x) * (k - x)) * factor) >> 15;
                    if (n < 128 && ramp[n])
                        frame[j][k] = illuminate(frame[j][k], ramp[n]);
                }
            }
        }
    }
}
} // namespace rv_display
