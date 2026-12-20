#pragma once
#include <stdint.h>
#include "../engine/format.hpp"
constexpr unsigned HyperTag = 0x41525948u;
constexpr unsigned Hz = 30;
constexpr int MaxBodies = 384, MaxStarts = 80, MaxAreas = 16, MaxBots = 10, MaxFx = 12;
struct Start {
    int16_t x, y, r, team;
};
struct Area {
    int16_t x, y, w, h, letter, team;
};
enum GameMode : uint8_t { Defusal, GunFree, GunTeams, PcDefusal, QuickTest };
constexpr int MaxProfiles = 32, MaxMovers = 48, MaxTextures = 10, TileSide = 32;
constexpr uint16_t LevelMagic = 0x534a;
struct BodySpec {
    float x, y, angle;
    uint16_t w, h;
    uint8_t profile, flip;
};
struct BodyProfile {
    uint16_t w, h;
    uint8_t kind, material, texture, points, indices;
    uint8_t is_static, is_walk_through, is_see_through, is_throw_through, is_melee_throw_through,
        is_shoot_through;
    float density, friction, bounciness, penetrability, linear_damping, angular_damping,
        collision_sound_sensitivity;
    float vertices[32][2];
    uint8_t partition[128];
};
struct MovingBody {
    int16_t x, y, ux, uy;
    uint16_t index;
};
struct Level {
    uint16_t magic, width, height, count, nstarts, nareas, quota, seconds, weapon;
    uint8_t team, mode;
    Start starts[MaxStarts];
    Area areas[MaxAreas];
    uint16_t profiles;
    BodyProfile profile[MaxProfiles];
    BodySpec walls[MaxBodies];
};
template <class Floor> struct LevelAtlas {
    Level level;
    uint16_t w, h, scale, mode;
    uint16_t palette[256];
    uint16_t tiles[MaxTextures][TileSide][TileSide];
    uint8_t walkable[Cells];
    Floor ground;
};
using Atlas = LevelAtlas<uint8_t[MapW * MapH]>;
struct ActorView {
    int16_t x, y, ux, uy, hp, ammo, team, weapon, offhand, offAmmo, kills, deaths;
    int16_t level, protectedSpawn, swing;
    char name[16];
};
struct Cue {
    uint16_t id;
    uint8_t gain, pitch;
};
constexpr int StockCount = 45, AmmoId = 44, BombId = 45, MaxCarry = 16;
constexpr unsigned EmptyHands = 64, SelectFirst = 65;
constexpr int SpellCount = 6, MaxRings = 12;
constexpr unsigned BuySpell = 48, CastSpell = 56, SelectSecond = 81, SwapHands = 97;
struct Shockwave {
    int16_t x, y, start, end, innerStart, innerEnd;
    uint16_t duration, color;
};
struct Ability {
    uint16_t price, energy;
    uint8_t learned, wait, available, reserved;
};
constexpr unsigned HotCount = 10, SwapHot = 128, PairHot = SwapHot + HotCount * HotCount;
struct EquipmentView {
    Ability spell[SpellCount];
    int16_t energy;
    int8_t secondary;
    int16_t price[StockCount], time, freeze;
    uint8_t item[MaxCarry], count, in_zone;
    int8_t equipped;
    // Cinco bytes de reserva transportam dez indices de quatro bits.
    // O sexto indica o formato e a quantidade. Mantem a ABI do Frame.
    int hotCount() const {
        unsigned n = spell[5].reserved ^ 0xa0;
        return n <= HotCount && n <= count ? int(n) : -1;
    }
    int hotSlot(int key) const {
        if (key < 0 || key >= hotCount())
            return -1;
        int slot = (spell[key / 2].reserved >> (4 * (key % 2))) & 15;
        return slot < count && slot < MaxCarry ? slot : -1;
    }
};
static_assert(MaxCarry == 16 && SpellCount == 6 && HotCount == 10);
// Unidades de mundo do Cosmos. O painel recebe indices e geometria, nunca ponteiros.
constexpr int MaxLoose = 64;
struct LooseItem {
    int16_t x, y;
    int8_t ux, uy;
    uint8_t item, scale, height, fuse;
};
struct BulletTrace {
    int16_t ax, ay, bx, by;
    uint16_t color;
    uint8_t width;
};
// Tela em unidades de 1/16 de pixel. A origem da camera e a mesma nos dois nucleos.
constexpr int ViewW = 512, ViewH = 300, MaxSight = 256;
struct SightPoint {
    int16_t x, y;
};
struct SightEdge {
    SightPoint a, b;
};
struct Sight {
    SightPoint eye;
    uint16_t count;
    uint8_t active, overflow;
    SightEdge edges[MaxSight];
};
enum class Result : uint8_t { Playing, Resistance, Metropolis, Halftime, Final };
struct Frame {
    Sight sight;
    int16_t aimX, aimY;
    uint16_t dashMs;
    uint8_t stamina, silent;
    int16_t warmup, lastLevel, nextWeapon, mode;
    unsigned request;
    int16_t bombX, bombY, carrier;
    EquipmentView gear;
    uint32_t keys;
    int16_t dx, dy;
    uint32_t tick, round, score[2], actors, missiles;
    unsigned moving;
    MovingBody bodies[MaxMovers];
    ActorView actor[MaxBots];
    BulletTrace shots[Shots];
    LooseItem loose[MaxLoose];
    uint8_t looseCount;
    int8_t pickup;
    uint8_t heldFuse;
    Result result;
    int32_t seconds, credits, critical;
    uint32_t events, summary;
    Cue cues[MaxFx];
    unsigned rings;
    Shockwave ring[MaxRings];
};
static_assert(sizeof(Frame) == 4900 && __builtin_offsetof(Frame, seconds) == 4636);
