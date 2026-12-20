#pragma once
#include "particle_frame.hpp"

/** Apresentacao das emissoes do PC no painel RGB565. Tempo em passos do solver. */
namespace sparks {
struct Range {
    float lo, hi;
};
struct Emission {
    uint16_t start, count;
    uint8_t layer, flags;
    Range burst, hz, duration, speed, life, spread, angle, size, inner, outer;
    float x, y, delay;
};
struct Pattern {
    uint16_t color;
    uint8_t alpha, w, h, clip, smoke;
    uint16_t shrink;
    float drag, rate;
};
struct Source {
    int map, x, y, rotation;
    unsigned id;
};
#include "emissions.inc"

static constexpr float dt = 1.f / 30, ms = 1000.f / 30;
struct Dot {
    float x, y, speed, drag;
    float life, age;
    uint16_t pattern, color;
    uint8_t dir, alpha, w, h, phase;
};
struct Stream {
    Event at;
    unsigned index;
    float rest, rate, remaining, delay;
};
static Dot dots[768];
static Stream streams[24];
static unsigned used, smokeCount, nstreams, seed;
static float credit[sizeof(vents) / sizeof(*vents)];
static int lastX, lastY;
static void reset() {
    lastX = -1;
    used = smokeCount = nstreams = 0;
    seed = 0xff4a21b9;
    for (auto &v : credit)
        v = 0;
}
// Gerador local de apresentacao. Nao consome o sorteio de IA ou de armas.
static unsigned randomBits() {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed;
}
static float between(Range r) {
    return r.lo == r.hi ? r.lo : r.lo + (r.hi - r.lo) * float(randomBits() >> 16) * (1.f / 65536);
}
static uint16_t tint(uint16_t a, uint16_t b) {
    return ((((a >> 11) * (1 + (b >> 11))) >> 5) << 11) |
           (((((a >> 5) & 63) * (1 + ((b >> 5) & 63))) >> 6) << 5) | (((a & 31) * (1 + (b & 31))) >> 5);
}
static uint8_t phase(float degrees) { return uint8_t(int(degrees * (256.f / 360))); }
static float sn(unsigned dir) { return sine[dir & 255] * (1.f / 127); }
static float cs(unsigned dir) { return sn(dir + 64); }
static bool near(int x, int y) {
    const auto &cam = state.actor[state.camera.index];
    const auto &map = storage->data.level;
    int left = lastX < 0 ? std::clamp(int(cam.x) - 2 * W, 0, map.width - W * 4) : lastX;
    int top = lastX < 0 ? std::clamp(int(cam.y) - 2 * H, 0, map.height - H * 4) : lastY;
    return x >= left - 220 && x < left + W * 4 + 220 && y >= top - 220 && y < top + H * 4 + 220;
}
static void emit(const Event &a, const Emission &e, int n) {
    if (n <= 0 || !e.count)
        return;
    bool plain = e.flags & 2;
    const int base = e.flags & 4 ? 0 : a.degrees;
    auto rotation = phase(base);
    float px = a.x + cs(rotation) * e.x - sn(rotation) * e.y;
    float py = a.y + cs(rotation) * e.y + sn(rotation) * e.x;
    float mult = plain ? 1 : a.spread / 32.f;
    float spread = between(e.spread) * mult * .5f;
    float angle = base + between(e.angle);
    // Preserva a diversidade das formas sem saturar o painel nos tiros simultaneos.
    n = std::min(n, patterns[picks[e.start]].smoke ? (e.life.hi < 200 ? 6 : 3) : 16);
    for (int i = 0; i < n && used < sizeof(dots) / sizeof(*dots); ++i) {
        unsigned idx = picks[e.start + randomBits() % e.count];
        auto &p = patterns[idx];
        if (p.smoke && smokeCount >= 120)
            continue;
        Dot d{};
        d.pattern = idx;
        d.x = px;
        d.y = py;
        if (e.outer.hi > 0) {
            unsigned az = randomBits();
            float radius = between({between(e.inner), between(e.outer)}) * mult;
            d.x += radius * cs(az);
            d.y += radius * sn(az);
        }
        d.dir = phase(angle + between({-spread, spread}));
        float v = between(e.speed);
        d.speed = v * dt * (plain ? 1 : a.speed / 32.f);
        d.drag = p.drag * dt * dt;
        if ((e.flags & 1) && e.speed.hi > 0)
            d.drag *= v / e.speed.hi;
        d.life = between(e.life) * (plain ? 1 : a.lifetime / 32.f);
        if (!p.clip && d.life <= 0)
            continue;
        float size = between(e.size) * (plain ? 1 : a.size / 32.f);
        d.w = std::clamp(int(p.w * size * .25f + .5f), 1, 32);
        d.h = std::clamp(int(p.h * size * .25f + .5f), 1, 32);
        d.color = plain ? p.color : tint(p.color, a.color);
        d.alpha = plain ? p.alpha : (p.alpha * a.alpha + 127) / 255;
        if (d.alpha) {
            smokeCount += p.smoke;
            dots[used++] = d;
        }
    }
}
static bool advance(Dot &p) {
    const auto &shape = patterns[p.pattern];
    bool move = true;
    if (shape.clip) {
        const auto &clip = particleClips[shape.clip - 1];
        move = p.phase < clip.stop;
        p.age += ms * shape.rate;
        while (p.age >= particleImages[clip.base + p.phase].ms) {
            p.age -= particleImages[clip.base + p.phase].ms;
            if (++p.phase >= clip.count)
                return false;
        }
    } else {
        p.age += ms;
        if (p.age >= p.life)
            return false;
    }
    if (move && p.speed != 0) {
        p.x += p.speed * cs(p.dir);
        p.y += p.speed * sn(p.dir);
        p.speed = p.speed > 0 ? std::max(0.f, p.speed - p.drag) : std::min(0.f, p.speed + p.drag);
    }
    return true;
}
static void step() {
    for (unsigned i = 0; i < used;)
        if (!advance(dots[i])) {
            smokeCount -= patterns[dots[i].pattern].smoke;
            dots[i] = dots[--used];
        } else
            ++i;
    for (unsigned k = 0; k < state.particles.count; ++k) {
        const auto &a = state.particles.data[k];
        if (a.id + 1u >= sizeof(offsets) / sizeof(*offsets) || !near(a.x, a.y))
            continue;
        for (unsigned i = offsets[a.id]; i < offsets[a.id + 1]; ++i) {
            auto &e = emissions[i];
            if (!e.count)
                continue;
            float amount = e.flags & 2 ? 1 : a.amount / 32.f;
            int burst = int(between(e.burst) * amount);
            if (burst > 0)
                emit(a, e, burst);
            // As trilhas que seguem o projetil usam a posicao viva de drawTraces.
            if ((e.flags & 8) || !e.hz.hi || e.duration.hi > 3000 || nstreams == 24)
                continue;
            float duration = between(e.duration) * (e.flags & 2 ? 1 : a.duration / 32.f);
            if (duration > 0) {
                float limit = patterns[picks[e.start]].smoke ? 18.f : 90.f;
                streams[nstreams++] = {a, i, 0, std::min(limit, between(e.hz) * amount) * dt,
                                       duration, e.delay};
            }
        }
    }
    for (unsigned i = 0; i < nstreams;) {
        auto &s = streams[i];
        if (s.delay > 0) {
            s.delay -= ms;
            ++i;
            continue;
        }
        s.rest += s.rate * std::min(1.f, s.remaining / ms);
        int n = int(s.rest);
        s.rest -= n;
        emit(s.at, emissions[s.index], n);
        s.remaining -= ms;
        if (s.remaining <= 0)
            s = streams[--nstreams];
        else
            ++i;
    }
    if (!state.water.count)
        return;
    for (unsigned i = 0; i < sizeof(vents) / sizeof(*vents); ++i) {
        const auto &a = vents[i];
        if (a.map != (options & 3) || !near(a.x, a.y))
            continue;
        const auto &e = emissions[offsets[a.id]];
        credit[i] += between(e.hz) * dt;
        int n = int(credit[i]);
        credit[i] -= n;
        Event at{short(a.x),
                 short(a.y),
                 short(a.rotation),
                 0x87fc,
                 uint8_t(a.id),
                 uint8_t(a.id == Pump ? 200 : 255),
                 32,
                 32,
                 32,
                 32,
                 32,
                 32};
        emit(at, e, n);
    }
}
static uint16_t blend(uint16_t a, uint16_t b, unsigned alpha) {
    unsigned k = (alpha + 4) >> 3, l = 32 - k;
    unsigned rb = (((a & 0xf81f) * l + (b & 0xf81f) * k) >> 5) & 0xf81f;
    unsigned g = (((a & 0x7e0) * l + (b & 0x7e0) * k) >> 5) & 0x7e0;
    return rb | g;
}
static void draw(bool water) {
    using namespace rv_display;
    lastX = layer.x * 4;
    lastY = layer.y * 4;
    for (unsigned i = 0; i < used; ++i) {
        const auto &p = dots[i];
        auto &shape = patterns[p.pattern];
        if ((shape.clip > 0 && shape.clip <= 6) != water)
            continue;
        int x = int(p.x * .25f) - layer.x, y = int(p.y * .25f) - layer.y;
        if (unsigned(x) >= W || unsigned(y) >= H || (!water && !mask->seen(x, y)))
            continue;
        if (shape.clip) {
            auto &clip = particleClips[shape.clip - 1];
            auto &img = particleImages[clip.base + p.phase];
            int x0 = x - img.w / 2, y0 = y - img.h / 2;
            prepare(x0, y0, img.w, img.h);
            for (int j = std::max(0, y0); j < std::min(H, y0 + img.h); ++j)
                for (int k = std::max(0, x0); k < std::min(W, x0 + img.w); ++k) {
                    unsigned a = particleAlpha[img.offset + (j - y0) * img.w + (k - x0)];
                    if (!a || (!water && !mask->seen(k, j)))
                        continue;
                    auto &dst = frame[j][k];
                    dst = blend(dst, p.color, (a * p.alpha + 127) / 255);
                }
            continue;
        }
        unsigned alpha = p.alpha;
        if (shape.shrink && p.life - p.age < shape.shrink)
            alpha = unsigned(alpha * (p.life - p.age) / shape.shrink);
        if (alpha < 4)
            continue;
        if (shape.smoke) {
            int r = std::clamp(int(p.w) / 2, 1, 7);
            int rr = r * r;
            unsigned factor = (std::min(alpha, 88u) << 8) / rr;
            prepare(x - r, y - r, 2 * r + 1, 2 * r + 1);
            for (int j = std::max(0, y - r); j <= std::min(H - 1, y + r); ++j) {
                int fall = rr - (j - y) * (j - y);
                for (int k = std::max(0, x - r); k <= std::min(W - 1, x + r); ++k) {
                    int a = fall - (k - x) * (k - x);
                    if (a > 0 && mask->seen(k, j))
                        frame[j][k] = blend(frame[j][k], p.color, (a * factor) >> 8);
                }
            }
        } else {
            int n = std::min(14, std::max(int(p.w), int(p.h)));
            int u = sine[(p.dir + 64) & 255], v = sine[p.dir];
            prepare(x - n, y - n, 2 * n + 1, 2 * n + 1);
            for (int j = 0; j < n; ++j) {
                int k = x - ((j * u + 64) >> 7), l = y - ((j * v + 64) >> 7);
                if (unsigned(k) < W && unsigned(l) < H && mask->seen(k, l))
                    frame[l][k] = blend(frame[l][k], p.color, alpha);
            }
        }
    }
}
} // namespace sparks
