#pragma once

#include <array>
#include <stdint.h>

namespace kui {

/// Passo de inercia das listas nativas e da UI JS. So existem 51 valores
/// de dt: calcula o atrito em compilacao e dispensa powf em cada quadro.
inline void advanceScroll(float& offset, float& velocity, uint32_t dt) {
    constexpr uint32_t maxMs = 50;
    static constexpr auto decay = [] {
        std::array<float, maxMs + 1> table{};
        double factor = 1;
        for (auto& entry : table) {
            entry = (float)factor;
            factor *= 0.995f;  // preserva a base float, arredonda so na tabela
        }
        return table;
    }();
    if (dt > maxMs) dt = maxMs;
    offset += velocity * (float)dt;
    velocity *= decay[dt];
}

}  // namespace kui
