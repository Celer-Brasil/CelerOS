#pragma once
#include "aquarium_frame.hpp"

/** Eventos do solver em coordenadas de mundo. Escalas em unidades de 1/32. */
namespace sparks {
struct Event {
    int16_t x, y, degrees;
    uint16_t color;
    uint8_t id, alpha, amount, lifetime, speed, size, spread, duration;
};
struct Events {
    Event data[32];
    unsigned count;
};
struct Snapshot : aquarium::Snapshot {
    Events particles;
};
static_assert(sizeof(Snapshot) == 6080);
} // namespace sparks
