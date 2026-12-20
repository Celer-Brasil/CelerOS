#pragma once
#include "bridge.hpp"
#include "gait_protocol.hpp"

namespace gait {
constexpr int Frames = 5, Width = 18, Height = 14;
struct Pose {
    int16_t ux, uy; // Eixo das pernas em Q8.
    int8_t x, y;    // Origem em unidades do Cosmos relativas ao centro.
    uint8_t phase, flags;
    enum : uint8_t { Strafe = 1, FlipX = 2, FlipY = 4 };
};
struct Snapshot : Frame {
    Pose steps[MaxBots];
};
static_assert(sizeof(Pose) == 8 && sizeof(Snapshot) == 4980);
} // namespace gait
