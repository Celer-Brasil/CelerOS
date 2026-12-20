#pragma once
#include <algorithm>
#include <cstdlib>

namespace AudioControls {
/** Geometria em pixels do vidro. Os chips e o X tem prioridade sobre a barra. */
struct VolumeBar {
    int left = 0, right = 0, height = 0;
    int x0 = 0, y0 = 0;
    enum Gesture { Idle, Icon, Track, Drag, Cancelled } gesture = Idle;

    bool layout(int titleEnd, int limit, int h) {
        if (gesture != Idle) return true;  // coordenadas fixas ate o release
        height = h;
        right = limit - 2*h;
        left = std::max(titleEnd, right - 7*h);
        if (h <= 0 || right - left < 4*h) { height = 0; return false; }
        return true;
    }
    int start() const { return left + 2*height; }
    int width() const { return right - start(); }
    int percent(int x) const {
        return std::clamp(((x - start()) * 100 + width()/2) / width(), 0, 100);
    }
    bool begin(int x, int y) {
        if (!height || y >= height || x < left || x > right + height/3) return false;
        x0 = x;
        y0 = y;
        gesture = x < start() - height/2 ? Icon : Track;
        return true;
    }

    // Um gesto vertical ainda pode abrir um painel de borda. O slider so
    // altera o som ao confirmar o tap ou iniciar um arrasto horizontal.
    static constexpr int Unchanged = -1, Mute = -2;
    int update(bool down, int x, int y) {
        if (!down) {
            const auto end = gesture;
            gesture = Idle;
            return end == Icon ? Mute : end == Track ? percent(x0) : Unchanged;
        }
        if (gesture == Icon || gesture == Track) {
            if (std::abs(y - y0) > height/2) gesture = Cancelled;
            else if (std::abs(x - x0) > height/5) gesture = gesture == Track ? Drag : Cancelled;
        }
        return gesture == Drag ? percent(x) : Unchanged;
    }
};
}  // namespace AudioControls
