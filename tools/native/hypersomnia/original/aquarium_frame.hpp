#pragma once
#include "belt.hpp"

/** Dados de apresentacao dos organismos, sem referencias ao Cosmos. */
namespace aquarium {
struct Fish {
    int16_t x, y;
    int8_t ux, uy;
    uint8_t kind, image;
};
struct School {
    Fish fish[40];
    unsigned count;
};
struct Snapshot : belt::Snapshot {
    School water;
};
static_assert(sizeof(Snapshot) == 5564);
} // namespace aquarium
