#pragma once
#include "knockouts.hpp"

namespace spectate {
// A posicao zero continua reservada ao jogador local. O alvo so muda a camera.
struct Camera {
    uint8_t index, acceptsInput, hideDetails, lastAlive;
};
struct Snapshot : feed::Snapshot {
    Camera camera;
};
static_assert(sizeof(Snapshot) == 5192);
} // namespace spectate
