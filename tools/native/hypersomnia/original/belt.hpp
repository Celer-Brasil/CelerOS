#pragma once
#include "spectator.hpp"
#include "inventory_page.hpp"

/** A barra usa posicoes da mochila completa. IDs do Cosmos ficam no servico. */
namespace belt {
constexpr unsigned Select = backpack::Secondary + backpack::Cells;
constexpr unsigned Previous = Select + HotCount, Activate = Previous + 1;
struct Button {
    uint16_t slot;
    uint8_t item, copies;
};
struct Bar {
    Button buttons[HotCount];
    uint16_t depleted;
    uint8_t count;
    int8_t primary, secondary;
    uint8_t reserved;
};
struct Snapshot : spectate::Snapshot {
    alignas(4) Bar bar;
};
static_assert(sizeof(Snapshot) == 5240);
} // namespace belt
