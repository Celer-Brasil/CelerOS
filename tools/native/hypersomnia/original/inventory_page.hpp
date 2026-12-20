#pragma once
#include "bridge.hpp"

/** Consulta opcional feita com a arena parada na barreira, sem ampliar o Frame. */
namespace backpack {
constexpr int Read = 16;
constexpr unsigned Version = 23, Cells = 12;
constexpr unsigned Primary = PairHot + HotCount * HotCount, Secondary = Primary + Cells;
enum Flags : uint8_t { First = 1, Second = 2, Magazine = 4, Low = 8 };
struct Row {
    uint8_t item, flags;
    uint16_t charges;
    char name[16];
};
struct Page {
    uint32_t offset, total;
    Row rows[Cells];
};
static_assert(sizeof(Page) == 248);
} // namespace backpack
