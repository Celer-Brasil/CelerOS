// Hypersomnia, perfil local S31. Modulos originais em build-hypersomnia/upstream.
#ifndef HOST
#define NDEBUG
#include <bits/c++config.h>
#undef _GLIBCXX_HOSTED
#define _GLIBCXX_HOSTED 1
#endif
#define FORCE_DISABLE_STREFLOP 1
#include <cassert>
#include <cstdint>
#include <limits>
#include <new>
#include "../common/celer_screen.h"
#include "augs/math/vec2.h"
#include "augs/misc/timing/stepped_timing.cpp"
#include "augs/misc/value_meter.cpp"
#include "game/components/movement_component.cpp"
#include "game/detail/movement/movement_snappiness.cpp"
#include "game/detail/movement/top_movement_speed.h"
#include "game/modes/ai/tasks/interpolate_crosshair.hpp"
#include "game/modes/ai/tasks/ai_field_of_view.h"
#include "Box2D/Collision/b2Collision.cpp"
#include "augs/misc/xorshift.hpp"
#include "seed.hpp"
using cosmos_clock = augs::stepped_clock;
#include "gun_interval.hpp"

// Mesmo gerador de recuo, com conversao para float usando 24 bits no RV32.
using rng_seed_type = uint32_t;
struct randomization {
    xorshift_state state;
    explicit randomization(uint64_t seed)
        : state{next_seed(seed), next_seed(seed), next_seed(seed), next_seed(seed)} {}
    float randval(float lo, float hi) {
        return lo + uint32_t(xoshiro256ss(&state) >> 40) * 0x1p-24f * (hi - lo);
    }
};
#include "game/assets/recoil_player.cpp"
#include "augs/math/simple_physics.h"
#include "game/components/gun_component.h"
#include "game/components/crosshair_component.h"

// Pista de bancada em coordenadas de 512 x 300, ampliada 2x no painel.
constexpr int W = 512, H = 300;
struct Box {
    int x, y, w, h;
};
constexpr Box cover[] = {{98, 66, 48, 26},  {98, 207, 48, 26},  {200, 98, 25, 34}, {287, 168, 25, 34},
                         {366, 66, 48, 26}, {366, 207, 48, 26}, {236, 43, 40, 18}, {236, 239, 40, 18}};

static b2AABB bounds(Box b, float pad = 0) {
    return {{b.x - pad, b.y - pad}, {b.x + b.w + pad, b.y + b.h + pad}};
}

static bool cast(b2AABB box, vec2 start, vec2 end, float &fraction) {
    b2RayCastOutput hit;
    if (!box.RayCast(&hit, {{start.x, start.y}, {end.x, end.y}, fraction}))
        return false;
    fraction = hit.fraction;
    return true;
}

static float clearPath(vec2 from, vec2 to) {
    float fraction = 1;
    for (Box b : cover)
        cast(bounds(b), from, to, fraction);
    return fraction;
}

static bool blocked(vec2 p) {
    if (p.x < 19 || p.x > W - 19 || p.y < 46 || p.y > H - 46)
        return true;
    for (Box b : cover) {
        auto a = bounds(b, 8);
        if (p.x >= a.lowerBound.x && p.x <= a.upperBound.x && p.y >= a.lowerBound.y && p.y <= a.upperBound.y)
            return true;
    }
    return false;
}

struct Pilot {
    simple_body body;
    components::movement movement;
    value_meter hp;
    components::gun gun;
    components::crosshair aim;
    augs::stepped_cooldown reload;
    vec2 muzzle, impact;
    float flash = 0, hurt = 0;
    int ammo = 24;

    void move(vec2 stick, float speed, const cosmos_clock &clock) {
        const float dt = clock.dt.in_seconds();
        invariants::movement def;
        def.input_acceleration_axes = {1, 1};
        def.standard_linear_damping = 14;
        def.acceleration_length = speed * def.standard_linear_damping;
        movement.flags.set_flags_from_target_direction(stick);
        auto force = movement.flags.get_force_requested_by_input(def.input_acceleration_axes);
        force.normalize();
        const float mult = calc_movement_snappiness_mult(movement, def, clock.logic_speed);
        const float drag = def.standard_linear_damping * mult;
        const float top =
            calc_top_movement_speed(def.acceleration_length, 1, def.standard_linear_damping, 1, false);
        body.apply({force * (dt * drag * top)});
        body.damp(dt, {{drag, drag}});
        const auto old = body.position;
        body.integrate(dt);
        if (blocked({body.position.x, old.y})) {
            body.position.x = old.x;
            body.linear_velocity.x = 0;
        }
        if (blocked(body.position)) {
            body.position.y = old.y;
            body.linear_velocity.y = 0;
        }
    }

    void fire(const cosmos_clock &clk, bool trigger, Pilot &enemy, bool bot) {
        const float ms = clk.dt.in_milliseconds();
        const recoil_player_instance_def def;
        augs::shrink(flash, ms);
        augs::shrink(hurt, ms);
        auto &cooldown = gun.fire_cooldown_object;
        const float interval = bot ? 570.f : 112.f;
        if (cooldown > -200.f)
            cooldown -= ms;
        if (!ammo && reload.is_ready(clk))
            ammo = 24;
        if (!trigger || !ammo) {
            if (clk.is_ready(interval, cooldown))
                gun.recoil.cooldown(def, clk.dt.in_seconds());
            return;
        }
        if (!gun_try_to_fire_and_reset(clk, interval, cooldown))
            return;
        gun.when_last_played_trigger_effect = clk.now;
        ++gun.num_fired_rounds;
        constexpr recoil_player pattern{{0, 0.14f, -0.32f, 0.57f, -0.47f, 0.65f, -0.7f, 0.3f}};
        const float kick = gun.recoil.shoot_and_get_impulse(def, pattern);
        vec2 dir = vec2(aim.base_offset).normalize();
        dir += vec2(-dir.y, dir.x) * (kick * (ammo % 2 ? 1.f : -1.f) * 0.035f);
        if (--ammo == 0)
            reload.set(1350, clk.now);
        muzzle = body.position;
        const auto end = muzzle + dir * 620.f;
        float fraction = clearPath(muzzle, end);
        const auto p = enemy.body.position;
        const vec2 r{10, 10};
        if ((p - muzzle).length_sq() < 100 ||
            cast({{p.x - r.x, p.y - r.y}, {p.x + r.x, p.y + r.y}}, muzzle, end, fraction)) {
            auto damage = enemy.hp.calc_damage_result(bot ? 8.f : 26.f);
            enemy.hp.set_value(enemy.hp.get_value() - damage.effective);
            enemy.hurt = 115;
            if ((p - muzzle).length_sq() < 100)
                fraction = 0;
        }
        impact = muzzle + (end - muzzle) * fraction;
        flash = 70;
    }
};

struct Range {
    cosmos_clock clk;
    Pilot player, bot;
    int ours = 0, theirs = 0, wait = 0, accum = 0, frames = 0, elapsed = 0, fps = 0;
    bool started = false, paused = false;
    vec2 stick, target;
    bool shooting = false;

    Range() { spawn(); }
    void spawn() {
        player = Pilot{};
        bot = Pilot{};
        player.body.position = {106, 150};
        player.aim.base_offset = {1, 0};
        bot.body.position = {406, 150};
        bot.aim.base_offset = {-300, 0};
        bot.gun.fire_cooldown_object = 1200;
        clk.now.step = 0;
    }
    void step() {
        if (wait > 0) {
            if (--wait == 0)
                spawn();
            return;
        }
        ++clk.now.step;
        player.move(stick, 108, clk);
        if (shooting && (target - player.body.position).length_sq() > 1)
            player.aim.base_offset = target - player.body.position;
        // Limita a patrulha ao corredor para o primeiro teste de mira.
        const auto t = clk.now.step % 360;
        const float dy = (t < 90 || t >= 270) ? 1.f : -1.f;
        bot.move({0, dy}, 24, clk);
        const auto offset = player.body.position - bot.body.position;
        constexpr auto difficulty = difficulty_type::VERY_EASY;
        const auto vision = calc_ai_field_of_view({}, BALANCE_ZOOM_OUT, get_bot_fov_mult(difficulty), false);
        const bool sees = vision.within_box(bot.body.position, player.body.position) &&
                          clearPath(bot.body.position, player.body.position) == 1.f;
        if (sees)
            interpolate_crosshair(&bot.aim, offset, clk.dt.in_seconds(), difficulty);
        player.fire(clk, shooting, bot, false);
        if (bot.hp.is_positive())
            bot.fire(clk, sees && (bot.aim.base_offset - offset).length_sq() < 64, player, true);
        if (!bot.hp.is_positive() || !player.hp.is_positive()) {
            if (!bot.hp.is_positive())
                ++ours;
            else
                ++theirs;
            wait = 75;
        }
    }
    void update(int ms, uint32_t input) {
        stick = {float(int(input & 3) - 1), float(int((input >> 2) & 3) - 1)};
        shooting = input & 16;
        target = {float((input >> 5) & 511), float((input >> 14) & 511)};
        if (input & (1 << 24))
            target = bot.body.position;
        if (input & (1 << 23))
            paused = !paused;
        if (paused)
            return;
        if (shooting || stick.length_sq() > 0)
            started = true;
        if (started) {
            accum += std::clamp(ms, 0, 150) * int(clk.tickrate);
            while (accum >= 1000) {
                step();
                accum -= 1000;
            }
        }
        elapsed += ms;
        frames++;
        if (elapsed >= 1000) {
            fps = frames * 1000 / elapsed;
            elapsed = frames = 0;
        }
    }
};

#include "video.hpp"
alignas(Range) static uint8_t storage[sizeof(Range)];
static Range *game;
extern "C" __attribute__((aligned(4))) uint32_t core_hyper(void *, int cmd, uintptr_t arg) {
    if (cmd == -1) {
        game = new (storage) Range;
        return 1;
    }
    if (!game)
        return 0;
    if (cmd == -2)
        return video::present(reinterpret_cast<CelerScreen *>(arg), *game);
    if (cmd >= 0)
        game->update(cmd, arg);
    return game->fps;
}

#ifndef HOST
// Libm nao esta disponivel no CLRN. fmodf so recebe o resto de um passo.
extern "C" float sqrtf(float x) {
    float out;
    asm("fsqrt.s %0, %1" : "=f"(out) : "f"(x));
    return out;
}
extern "C" float fmodf(float x, float y) { return x - int(x / y) * y; }
#endif
