// Conversor de recursos do editor. Os objetos do Cosmos usam unidades do mapa original.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <vector>
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "stb/stb_image.h"
#include "lz4/lz4.h"
#include "bridge.hpp"
using namespace std;
struct Pixel {
    float c[3];
};
struct Sprite {
    unsigned char *pixels;
    int w, h;
    ~Sprite() { stbi_image_free(pixels); }
};
struct Piece {
    Sprite *s;
    float x, y, r;
    int w, h, flags, rgba[4], profile;
};
struct Light {
    float x, y, r, c[3], power;
};
static Atlas atlas;
static Pixel surface[MapW * MapH];
static bool mask[MapW * MapH], invisible[MapW * MapH];
static int rgb(Pixel p) {
    auto ch = [&](int i) { return clamp(int(p.c[i]), 0, 255); };
    return (ch(0) >> 3) << 11 | (ch(1) >> 2) << 5 | (ch(2) >> 3);
}
// Mediana ponderada pela quantidade de pixels. Cada mapa tem paleta propria.
static void quantize(int n) {
    vector<int> hist(65536), list, raw;
    vector<uint8_t> indices(65536);
    for (int i = 0; i < n; ++i) {
        int c = rgb(surface[i]);
        raw.push_back(c);
        if (!hist[c]++)
            list.push_back(c);
    }
    auto channel = [](int c, int k) { return k == 0 ? c >> 11 : k == 1 ? (c >> 5) & 63 : c & 31; };
    vector<vector<int>> groups(1, list);
    while (groups.size() < 256) {
        double best = 0;
        int pick = -1, axis = 0;
        for (int g = 0; g < int(groups.size()); ++g) {
            auto &v = groups[g];
            if (v.size() < 2)
                continue;
            int size = 0;
            for (int c : v)
                size += hist[c];
            for (int k = 0; k < 3; k++) {
                int lo = 64, hi = 0;
                for (int c : v) {
                    int t = channel(c, k);
                    lo = min(lo, t);
                    hi = max(hi, t);
                }
                double score = (hi - lo) * (k == 1 ? 1. : 1.75) * sqrt(double(size));
                if (score > best) {
                    pick = g;
                    axis = k;
                    best = score;
                }
            }
        }
        if (pick < 0)
            break;
        auto &v = groups[pick];
        sort(v.begin(), v.end(), [&](int a, int b) { return channel(a, axis) < channel(b, axis); });
        int left = 0, total = 0;
        for (int c : v)
            total += hist[c];
        size_t mid = 0;
        do {
            left += hist[v[mid++]];
        } while (2 * left < total && mid + 1 < v.size());
        vector<int> right(v.begin() + mid, v.end());
        v.resize(mid);
        groups.push_back(move(right));
    }
    for (unsigned i = 0; i < groups.size(); i++) {
        int sums[3] = {}, total = 0;
        for (int c : groups[i]) {
            indices[c] = i;
            total += hist[c];
            for (int k = 0; k < 3; k++)
                sums[k] += channel(c, k) * hist[c];
        }
        for (int k = 0; k < 3; k++)
            sums[k] = (sums[k] + total / 2) / total;
        atlas.palette[i] = sums[0] << 11 | sums[1] << 5 | sums[2];
    }
    for (int i = 0; i < n; i++)
        atlas.ground[i] = indices[raw[i]];
}
static void readProfile(istream &f, BodyProfile &p) {
    auto byte = [&]() {
        int v;
        f >> v;
        if (v < 0 || v > 255)
            throw runtime_error("Campo de perfil invalido");
        return uint8_t(v);
    };
    p.kind = byte();
    p.material = byte();
    f >> p.w >> p.h;
    p.is_static = byte();
    p.is_walk_through = byte();
    p.is_see_through = byte();
    p.is_throw_through = byte();
    p.is_melee_throw_through = byte();
    p.is_shoot_through = byte();
    f >> p.density >> p.friction >> p.bounciness >> p.penetrability >> p.linear_damping >>
        p.angular_damping >> p.collision_sound_sensitivity;
    p.points = byte();
    p.indices = byte();
    if (p.points > 32 || p.indices > 128)
        throw runtime_error("Poligono muito grande");
    for (int i = 0; i < p.points; i++)
        f >> p.vertices[i][0] >> p.vertices[i][1];
    for (int i = 0; i < p.indices; i++)
        p.partition[i] = byte();
}

// A mascara do radar segue o contorno local, inclusive nas pecas espelhadas.
static bool solid(const Piece &p, float u, float v) {
    auto &b = atlas.level.profile[p.profile];
    if (b.points == 0)
        return true;
    float x = (u / p.w - .5f) * b.w * (p.flags & 4 ? -1 : 1),
          y = (v / p.h - .5f) * b.h * (p.flags & 8 ? -1 : 1);
    bool inside = false;
    for (int i = 0, j = b.points - 1; i < b.points; j = i++) {
        auto a = b.vertices[i], z = b.vertices[j];
        if ((a[1] > y) != (z[1] > y) && x < (z[0] - a[0]) * (y - a[1]) / (z[1] - a[1]) + a[0])
            inside = !inside;
    }
    return inside;
}

static void saveTile(const Piece &p, int id) {
    auto &s = *p.s;
    for (int y = 0; y < TileSide; y++)
        for (int x = 0; x < TileSide; x++) {
            Pixel sum{};
            float weight = 0;
            for (int j = 0; j < 4; j++)
                for (int i = 0; i < 4; i++) {
                    int sx = (x * 8 + i * 2 + 1) * s.w / (8 * TileSide);
                    int sy = (y * 8 + j * 2 + 1) * s.h / (8 * TileSide);
                    auto pixel = s.pixels + 4 * (sy * s.w + sx);
                    for (int c = 0; c < 3; c++)
                        sum.c[c] += float(pixel[c]) * pixel[3] * p.rgba[c] / 255;
                    weight += pixel[3];
                }
            if (weight >= 16 * 72 && p.rgba[3]) {
                for (auto &v : sum.c)
                    v /= weight;
                atlas.tiles[id][y][x] = max(1, rgb(sum));
            }
        }
}

int main(int argc, char **argv) {
    if (argc != 4)
        return 1;
    ifstream f(argv[1]);
    f.exceptions(ios::failbit | ios::badbit);
    int scale = atlas.scale = stoi(argv[3]);
    auto &a = atlas.level;
    a.magic = LevelMagic;
    int textures = 0, movable = 0, polygons = 0;
    bool saved[MaxProfiles]{};
    Pixel ambient{};
    f >> a.width >> a.height >> a.quota >> a.seconds;
    for (auto &v : ambient.c)
        f >> v;
    int w = atlas.w = (a.width + scale - 1) / scale, h = atlas.h = (a.height + scale - 1) / scale;
    if (w * h > int(sizeof atlas.ground))
        throw runtime_error("Mapa excede o atlas");
    vector<Piece> parts;
    map<string, Sprite> images;
    vector<Light> lights;
    string op;
    while (f >> op && op != "end") {
        if (op == "spawn") {
            if (a.nstarts >= MaxStarts)
                return 2;
            auto &s = a.starts[a.nstarts++];
            f >> s.x >> s.y >> s.r >> s.team;
        } else if (op == "area") {
            if (a.nareas >= MaxAreas)
                return 3;
            auto &s = a.areas[a.nareas++];
            f >> s.x >> s.y >> s.w >> s.h >> s.letter >> s.team;
        } else if (op == "light") {
            Light l;
            f >> l.x >> l.y >> l.r >> l.c[0] >> l.c[1] >> l.c[2] >> l.power;
            if (l.r > 0)
                lights.push_back(l);
        } else if (op == "profile") {
            if (a.profiles == MaxProfiles)
                throw runtime_error("Excesso de perfis");
            readProfile(f, a.profile[a.profiles++]);
        } else if (op == "sprite") {
            string file;
            f >> quoted(file);
            auto &s = images[file];
            if (!s.pixels)
                s.pixels = stbi_load(file.c_str(), &s.w, &s.h, nullptr, 4);
            if (!s.pixels)
                throw runtime_error(file);
            Piece p{};
            p.s = &s;
            f >> p.x >> p.y >> p.r >> p.w >> p.h >> p.flags;
            for (int &i : p.rgba)
                f >> i;
            f >> p.profile;
            if (!p.w)
                p.w = s.w;
            if (!p.h)
                p.h = s.h;
            if (p.flags & 1) {
                if (a.count == MaxBodies)
                    return 4;
                if (p.profile < 0 || p.profile >= a.profiles || p.w <= 0 || p.h <= 0 || p.w > 32767 ||
                    p.h > 32767)
                    throw runtime_error("Geometria invalida");
                auto &b = a.profile[p.profile];
                if (!b.w)
                    b.w = s.w;
                if (!b.h)
                    b.h = s.h;
                a.walls[a.count++] = {p.x,
                                      p.y,
                                      p.r,
                                      uint16_t(p.w),
                                      uint16_t(p.h),
                                      uint8_t(p.profile),
                                      uint8_t((p.flags >> 2) & 3)};
                polygons += b.points > 0;
                if (!b.is_static) {
                    if (++movable > MaxMovers)
                        throw runtime_error("Excesso de moveis");
                    if (!saved[p.profile]) {
                        if (textures == MaxTextures)
                            throw runtime_error("Excesso de texturas");
                        saved[p.profile] = true;
                        b.texture = textures++;
                        saveTile(p, b.texture);
                    }
                    continue;
                }
            }
            parts.push_back(p);
        } else
            throw runtime_error(op);
    }
    for (int front : {0, 2})
        for (auto &p : parts) {
            if ((p.flags & 2) != front)
                continue;
            auto &s = *p.s;
            float angle = p.r * 3.14159265f / 180, cs = cos(angle), sn = sin(angle);
            int radius = (p.w + p.h) / 2 + scale;
            for (int y = max(0, int((p.y - radius) / scale)); y < min(h, int((p.y + radius) / scale) + 1);
                 y++)
                for (int x = max(0, int((p.x - radius) / scale)); x < min(w, int((p.x + radius) / scale) + 1);
                     x++) {
                    int idx = y * w + x;
                    Pixel sum{};
                    for (int j = 0; j < 4; j++)
                        for (int i = 0; i < 4; i++) {
                            float dx = (x + (i + .5f) / 4) * scale - p.x,
                                  dy = (y + (j + .5f) / 4) * scale - p.y;
                            float u = cs * dx + sn * dy + p.w * .5f, v = cs * dy - sn * dx + p.h * .5f;
                            Pixel t = surface[idx];
                            if (u >= 0 && u < p.w && v >= 0 && v < p.h) {
                                if ((p.flags & 1) && solid(p, u, v)) {
                                    mask[idx] = true;
                                    invisible[idx] = p.rgba[3] == 0;
                                }
                                int a = (p.flags & 16) ? min(s.w - 1, int(u * s.w / p.w)) : int(u) % s.w;
                                int b = (p.flags & 16) ? min(s.h - 1, int(v * s.h / p.h)) : int(v) % s.h;
                                if (p.flags & 4)
                                    a = s.w - 1 - a;
                                if (p.flags & 8)
                                    b = s.h - 1 - b;
                                auto src = s.pixels + (b * s.w + a) * 4;
                                float alpha = src[3] * p.rgba[3] / 65025.f;
                                for (int k = 0; k < 3; k++)
                                    t.c[k] += (src[k] * p.rgba[k] / 255.f - t.c[k]) * alpha;
                            }
                            for (int k = 0; k < 3; k++)
                                sum.c[k] += t.c[k] / 16;
                        }
                    surface[idx] = sum;
                }
        }
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int i = y * w + x;
            Pixel light = ambient;
            for (auto &l : lights) {
                float dx = x * scale - l.x, dy = y * scale - l.y;
                float d = dx * dx + dy * dy;
                if (d >= l.r * l.r)
                    continue;
                float fall = 1 - sqrt(d) / l.r;
                for (int k = 0; k < 3; k++)
                    light.c[k] += l.c[k] * l.power * fall * fall * 1.5f;
            }
            // Realca o contorno das paredes invisiveis no piso escuro.
            if (invisible[i] && x && y && x + 1 < w && y + 1 < h &&
                (!mask[i - 1] || !mask[i + 1] || !mask[i - w] || !mask[i + w]))
                for (int k = 0; k < 3; k++)
                    surface[i].c[k] = max(surface[i].c[k], 15.f + .32f * ambient.c[k]);
            bool shadow = !mask[i] && mask[max(0, y - 24 / scale) * w + max(0, x - 12 / scale)];
            for (int k = 0; k < 3; k++)
                surface[i].c[k] *= (mask[i] ? .5f : .22f) + light.c[k] / (shadow ? 540 : 240);
        }
    for (int j = 0; j < GridH; j++)
        for (int i = 0; i < GridW; i++)
            atlas.walkable[j * GridW + i] =
                !mask[((2 * j + 1) * h / (2 * GridH)) * w + (2 * i + 1) * w / (2 * GridW)];
    quantize(w * h);
    vector<char> packed(LZ4_compressBound(sizeof atlas));
    int n = LZ4_compress_default((char *)&atlas, packed.data(), sizeof atlas, packed.size());
    if (n <= 0 || n >= int(sizeof atlas))
        return 5;
    ofstream out(argv[2], ios::binary);
    out.write(packed.data(), n);
    cout << movable << " moveis, " << polygons << " formas, " << textures << " texturas, " << a.profiles
         << " perfis. ";
    cout << w << "x" << h << " " << a.count << " colisoes, " << a.nstarts << " spawns, " << a.nareas
         << " areas, " << n << " B\n";
    return !out;
}
