// Adaptado de folkertvanverseveld/aoe (Apache-2.0), engine/grid.hpp,
// world/terrain.hpp e world/tgen/neighbors.cpp. S31: grades fixas sem heap.
#pragma once

#include <stddef.h>

#include <stdint.h>
#include <array>
namespace aoe {

template <typename T> class Vector2dView final {
    T *v;
    const size_t w;

  public:
    Vector2dView(T *v, size_t w) : v(v), w(w) {}

    T &at(size_t x, size_t y) { return v[idx(x, y)]; }

    constexpr size_t idx(size_t x, size_t y) const noexcept { return y * w + x; }
};

enum class TileType {
    unexplored,
    desert,
    grass,
    water,
    deepwater,
    grass_desert,
    water_desert,
    deepwater_water,
};

using tile_t = uint16_t;
struct Terrain {
    static constexpr tile_t tile_id(TileType type, unsigned subimage) noexcept {
        return ((unsigned)type & 0x7) | (subimage << 3);
    }

    static constexpr TileType tile_type(tile_t id) noexcept { return (TileType)(id & 0x7); }

    static constexpr unsigned tile_img(tile_t id) noexcept { return id >> 3; }

    static constexpr bool tile_hasoverlay(tile_t v) noexcept {
        TileType t = tile_type(v);
        return t == TileType::deepwater_water || t == TileType::grass_desert;
    }
};
std::array<TileType, 8> neighs(const tile_t *tiles, size_t w, size_t h, size_t x, size_t y, TileType f) {
    std::array<TileType, 8> n;
    n.fill(f);
    auto get = [&](size_t i) { return tiles[i]; };

    /*
    0 1 2  (-1,  1) (0,  1) (1,  1)
    3 X 4  (-1,  0)         (1,  0)
    5 6 7  (-1, -1) (0, -1) (1, -1)
    */

    // 5 6 7
    if (y > 0) {
        if (x > 0)
            n[5] = Terrain::tile_type(get((y - 1) * w + x - 1));
        n[6] = Terrain::tile_type(get((y - 1) * w + x));
        if (x < w - 1)
            n[7] = Terrain::tile_type(get((y - 1) * w + x + 1));
    }

    // 3 4
    if (x > 0)
        n[3] = Terrain::tile_type(get(y * w + x - 1));
    if (x < w - 1)
        n[4] = Terrain::tile_type(get(y * w + x + 1));

    // 0 1 2
    if (y < h - 1) {
        if (x > 0)
            n[0] = Terrain::tile_type(get((y + 1) * w + x - 1));
        n[1] = Terrain::tile_type(get((y + 1) * w + x));
        if (x < w - 1)
            n[2] = Terrain::tile_type(get((y + 1) * w + x + 1));
    }

    return n;
}

/** Find horizontal and vertical neighbors */
std::array<TileType, 4> fhvn(const tile_t *tiles, size_t w, size_t h, size_t x, size_t y, TileType f) {
    std::array<TileType, 4> n;
    n.fill(f);
    auto get = [&](size_t i) { return tiles[i]; };

    /*
      0            (0,  1)
    1 X 2  (-1, 0)         (1, 0)
      3            (0, -1)
    */

    if (y > 0)
        n[3] = Terrain::tile_type(get((y - 1) * w + x));
    if (x > 0)
        n[1] = Terrain::tile_type(get(y * w + x - 1));
    if (x < w - 1)
        n[2] = Terrain::tile_type(get(y * w + x + 1));
    if (y < h - 1)
        n[0] = Terrain::tile_type(get((y + 1) * w + x));

    return n;
}

} // namespace aoe
