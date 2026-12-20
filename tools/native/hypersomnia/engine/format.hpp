#pragma once
// Perfil fixo do registro de entidades. IDs 1..4 sao jogadores, 5..68 projeteis.
// As paredes tem ID 0. Nenhum ponteiro de corpo sai do modulo.
constexpr int Players = 4, Shots = 64, MaxWalls = 80;
constexpr float Radius = 40;
struct Rect {
    int16_t x, y, w, h, angle;
};
struct Arena {
    uint16_t magic, width, height, count;
    int16_t spawns[Players][2];
    Rect walls[MaxWalls];
};
static_assert(sizeof(Arena) == 824);
constexpr int MapW = 1408, MapH = 768, GridW = 88, GridH = 48, Cells = GridW * GridH;
constexpr int Sw = 56, Sh = 36;
struct Scene {
    Arena arena;
    uint8_t walkable[Cells];
    uint16_t ground[MapH][MapW];
    uint16_t sprites[2][10][Sh][Sw];
};

// Separado da cena para manter a arena do SD compativel com a versao 0.3.
constexpr int WeaponCount = 3, IconW = 116, IconH = 28;
struct Gear {
    uint16_t poses[WeaponCount - 1][8][Sh][Sw];
    uint16_t icons[WeaponCount][IconH][IconW];
};
