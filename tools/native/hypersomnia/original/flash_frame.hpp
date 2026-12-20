#pragma once
#include "particle_frame.hpp"

/** Arestas compartilhadas por todas as luzes, na mesma escala do campo de visao. */
namespace muzzle {
struct Light {
    SightPoint eye;
    uint16_t radius, color, end, alpha;
    float core;
};
struct Lights {
    Light data[16];
    SightEdge edges[MaxSight];
    uint16_t count, overflow;
};
struct Snapshot : sparks::Snapshot {
    Lights lights;
};
static_assert(sizeof(Snapshot) == 8388);
} // namespace muzzle
