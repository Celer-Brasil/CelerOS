#pragma once
#include "gait.hpp"

namespace feed {
constexpr unsigned Limit = 5;
constexpr int SpellBase = BombId + 1;
struct Participant {
    char name[12];
    uint8_t flags;
    enum : uint8_t { Local = 1, Metro = 2 };
};
struct Entry {
    Participant killer, assist, victim;
    int8_t tool;
    uint8_t flags;
    enum : uint8_t { Headshot = 1, Wallbang = 2, Suicide = 4 };
};
struct History {
    Entry entries[Limit];
    uint8_t count;
};
struct Snapshot : gait::Snapshot {
    History recent;
};
static_assert(sizeof(Entry) == 41 && sizeof(Snapshot) == 5188);
} // namespace feed
