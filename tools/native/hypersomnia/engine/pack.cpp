// Compilador de cena. O atlas, o mapa e as colisoes compartilham as coordenadas do editor.
#include <cassert>
#include <cstdint>
#include <cmath>
#include <vector>
#include <string>
#include <fstream>
#include <iostream>
#include <algorithm>
#include <map>
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "stb/stb_image.h"
#include "lz4/lz4.h"
#include "format.hpp"
using namespace std;
struct RGB {
    float v[3];
};
struct Texture {
    int w = 0, h = 0;
    unsigned char *data = nullptr;
    ~Texture() { stbi_image_free(data); }
    void paint(RGB &p, int x, int y, bool tile = false) const {
        if (tile) {
            x %= w;
            y %= h;
        }
        if (x < 0 || y < 0 || x >= w || y >= h)
            return;
        auto *s = data + (y * w + x) * 4;
        for (int i = 0; i < 3; i++)
            p.v[i] += (s[i] - p.v[i]) * (s[3] / 255.f);
    }
};
static Scene scene;
static Gear gear;
static RGB surface[MapH][MapW];
static bool solid[MapH][MapW];
static uint16_t rgb(RGB p) {
    auto ch = [&](int i) { return clamp(int(p.v[i]), 0, 255); };
    return ((ch(0) >> 3) << 11) | ((ch(1) >> 2) << 5) | (ch(2) >> 3);
}
struct Light {
    float x, y, r, c[3], power;
};
struct Element {
    Texture *t;
    int x, y, w, h, rot, layer;
};
int main(int argc, char **argv) {
    if (argc != 5)
        return 1;
    map<string, Texture> images;
    auto image = [&](string name) -> Texture & {
        auto &t = images[name];
        if (!t.data)
            t.data = stbi_load((string(argv[1]) + "/" + name).c_str(), &t.w, &t.h, nullptr, 4);
        if (!t.data)
            throw runtime_error("Imagem ausente " + name);
        return t;
    };
    ifstream f(argv[2]);
    f.exceptions(ios::failbit | ios::badbit);
    auto &a = scene.arena;
    a.magic = 0x5348;
    a.width = MapW * 4;
    a.height = MapH * 4;
    for (auto &p : a.spawns)
        f >> p[0] >> p[1];
    RGB ambient;
    for (auto &c : ambient.v)
        f >> c;
    vector<Element> parts;
    vector<Light> lights;
    string name;
    while (f >> name && name != "end") {
        if (name == "light") {
            Light l;
            f >> l.x >> l.y >> l.r >> l.c[0] >> l.c[1] >> l.c[2] >> l.power;
            lights.push_back(l);
            continue;
        }
        Element e{};
        e.t = &image(name);
        f >> e.x >> e.y >> e.w >> e.h >> e.rot >> e.layer;
        if (!e.w)
            e.w = e.t->w;
        if (!e.h)
            e.h = e.t->h;
        parts.push_back(e);
        if (e.layer == 2) {
            if (a.count == MaxWalls)
                throw runtime_error("Excesso de colisoes");
            a.walls[a.count++] = {int16_t(e.x - e.w / 2), int16_t(e.y - e.h / 2), int16_t(e.w), int16_t(e.h),
                                  int16_t(e.rot)};
        }
    }
    for (int layer = 0; layer <= 2; layer++)
        for (auto &e : parts)
            if (e.layer == layer) {
                float c = cos(e.rot * M_PI / 180), s = sin(e.rot * M_PI / 180);
                int r = (e.w + e.h) / 2 + 4;
                for (int j = max(0, (e.y - r) / 4); j < min(MapH, (e.y + r) / 4); j++)
                    for (int i = max(0, (e.x - r) / 4); i < min(MapW, (e.x + r) / 4); i++) {
                        int x = 4 * i + 2 - e.x, y = 4 * j + 2 - e.y;
                        float u = x * c + y * s + e.w * .5f, v = y * c - x * s + e.h * .5f;
                        if (u < 0 || v < 0 || u >= e.w || v >= e.h)
                            continue;
                        RGB p{};
                        for (int dx = 0; dx < 4; dx++)
                            for (int dy = 0; dy < 4; dy++) {
                                RGB q = surface[j][i];
                                e.t->paint(q, max(0, int(u) + dx - 2), max(0, int(v) + dy - 2), true);
                                for (int k = 0; k < 3; k++)
                                    p.v[k] += q.v[k] / 16;
                            }
                        surface[j][i] = p;
                        solid[j][i] = layer == 2;
                    }
            }
    for (int j = 0; j < MapH; j++)
        for (int i = 0; i < MapW; i++) {
            RGB p = surface[j][i], light = ambient;
            for (auto l : lights) {
                float dx = i * 4 - l.x, dy = j * 4 - l.y, fall = max(0.f, 1 - sqrt(dx * dx + dy * dy) / l.r);
                for (int k = 0; k < 3; k++)
                    light.v[k] += l.c[k] * l.power * fall * fall * 1.5f;
            }
            bool wall = solid[j][i], shadow = !wall && solid[max(0, j - 6)][max(0, i - 3)];
            for (int k = 0; k < 3; k++)
                p.v[k] *= (wall ? .5f : .14f) + light.v[k] / (shadow ? 560 : 240);
            scene.ground[j][i] = rgb(p);
        }
    for (int j = 0; j < GridH; j++)
        for (int i = 0; i < GridW; i++) {
            bool ok = i > 0 && j > 0 && i < GridW - 1 && j < GridH - 1;
            if (ok)
                for (int y = -11; y <= 11; y++)
                    for (int x = -11; x <= 11; x++)
                        if (solid[j * 16 + 8 + y][i * 16 + 8 + x])
                            ok = false;
            scene.walkable[j * GridW + i] = ok;
        }
    auto bake = [&](auto &team, Texture &gun, float anchorX, float anchorY) {
        for (auto &frame : team) {
            string body, head;
            float hx, hy, ax, ay;
            f >> body >> head >> hx >> hy >> ax >> ay;
            auto &b = image(body);
            auto &h = image(head);
            for (int j = 0; j < Sh; j++)
                for (int i = 0; i < Sw; i++) {
                    RGB p{};
                    int count = 0;
                    for (int y = 0; y < 4; y++)
                        for (int x = 0; x < 4; x++) {
                            int u = (i - Sw / 2) * 4 + x, v = (j - Sh / 2) * 4 + y;
                            RGB q{{-1, -1, -1}};
                            b.paint(q, u + b.w / 2, v + b.h / 2);
                            gun.paint(q, u - hx + gun.w / 2 + anchorX, v - hy + gun.h / 2 + anchorY);
                            h.paint(q, u - ax + h.w / 2, v - ay + h.h / 2);
                            if (q.v[0] >= 0) {
                                for (int k = 0; k < 3; k++)
                                    p.v[k] += q.v[k];
                                count++;
                            }
                        }
                    if (count >= 5) {
                        for (auto &v : p.v)
                            v = v / count * 1.28f + 7;
                        frame[j][i] = rgb(p) | 1;
                    }
                }
        }
    };
    auto icon = [](int id, const Texture &t) {
        if (t.w > IconW || t.h > IconH)
            throw runtime_error("Arma maior que o icone");
        for (int y = 0; y < t.h; y++)
            for (int x = 0; x < t.w; x++) {
                auto *s = t.data + 4 * (t.w * y + x);
                if (s[3] > 100)
                    gear.icons[id][y + (IconH - t.h) / 2][x + (IconW - t.w) / 2] =
                        rgb({{s[0] * 1.25f + 10, s[1] * 1.25f + 10, s[2] * 1.25f + 10}}) | 1;
            }
    };
    auto &smg = image("cyberspray.png");
    for (auto &team : scene.sprites)
        bake(team, smg, 0, 0);
    icon(0, smg);
    for (int i = 1; i < WeaponCount; i++) {
        string file;
        float x, y;
        f >> file >> x >> y;
        auto &gun = image(file);
        bake(gear.poses[i - 1], gun, x, y);
        icon(i, gun);
    }
    vector<char> packed(LZ4_compressBound(sizeof scene));
    int bytes = LZ4_compress_default((const char *)&scene, packed.data(), sizeof scene, packed.size());
    if (!bytes)
        return 2;
    ofstream out(argv[3], ios::binary);
    out.write(packed.data(), bytes);
    cout << "fy_minilab: " << a.count << " solidos, " << lights.size() << " luzes, " << images.size()
         << " imagens, " << sizeof scene << " -> " << bytes << " B\n";
    bytes = LZ4_compress_default((const char *)&gear, packed.data(), sizeof gear, packed.size());
    if (!bytes)
        return 2;
    ofstream extra(argv[4], ios::binary);
    extra.write(packed.data(), bytes);
    cout << "Arsenal: " << sizeof gear << " -> " << bytes << " B\n";
    return !out || !extra;
}
