#pragma once
namespace rv_display {
// Consome as duas filas de um quadro atrasado. O relogio para durante a pausa.
struct Wave {
    Shockwave ring;
    unsigned start;
};
static Wave waves[MaxRings * 2];
static unsigned cursor;
static void trackEffects() {
    for (unsigned i = 0; i < state.rings && i < MaxRings; i++)
        waves[cursor++ % (MaxRings * 2)] = {state.ring[i], updates};
}
static void effects() {
    for (auto &wave : waves) {
        auto &r = wave.ring;
        int elapsed = int(updates - wave.start);
        if (!r.duration || elapsed < 0 || elapsed >= r.duration)
            continue;
        int x = r.x / 4 - layer.x, y = r.y / 4 - layer.y;
        auto radius = [&](int a, int b) {
            return std::clamp((a + (b - a) * (elapsed + 1) / r.duration) / 4, 1, 768);
        };
        int outer = radius(r.start, r.end), inner = radius(r.innerStart, r.innerEnd);
        if (x + outer < 0 || x - outer >= W || y + outer < 0 || y - outer >= H)
            continue;
        int edge = std::max(inner, outer - std::max(1, 4 - 4 * elapsed / r.duration));
        for (int j = std::max(-outer, -y); j <= std::min(outer, H - y - 1); j++) {
            int dx = int(std::sqrt(float(outer * outer - j * j)));
            int left = std::min(dx, int(std::sqrt(float(std::max(0, edge * edge - j * j)))));
            rect(x + left, y + j, dx - left + 1, 1, r.color);
            rect(x - dx, y + j, dx - left + 1, 1, r.color);
        }
    }
}
} // namespace rv_display
