#pragma once
#include "format.hpp"
static bool valid(const Arena &a) {
    if (a.magic != 0x5348 || a.width != 5632 || a.height != 3072 || a.count > MaxWalls)
        return false;
    for (int i = 0; i < a.count; i++) {
        auto b = a.walls[i];
        if (b.w < 10 || b.h < 10 || b.w > 6000 || b.h > 3500 || b.x + b.w / 2 < 0 ||
            b.x + b.w / 2 > a.width || b.y + b.h / 2 < 0 || b.y + b.h / 2 > a.height || b.angle < -360 ||
            b.angle > 360)
            return false;
    }
    for (int i = 0; i < Players; i++) {
        auto p = a.spawns[i];
        if (p[0] < Radius || p[0] > a.width - Radius || p[1] < Radius || p[1] > a.height - Radius)
            return false;
        for (int j = 0; j < i; ++j)
            if (vec2(p[0] - a.spawns[j][0], p[1] - a.spawns[j][1]).length_sq() < 4 * Radius * Radius)
                return false;
        for (int j = 0; j < a.count; j++) {
            auto b = a.walls[j];
            const auto axis = vec2::from_degrees(float(b.angle));
            const vec2 offset{p[0] - b.x - b.w * .5f, p[1] - b.y - b.h * .5f};
            if (std::fabs(offset.dot(axis)) < b.w * .5f + Radius &&
                std::fabs(offset.cross(axis)) < b.h * .5f + Radius)
                return false;
        }
    }
    return true;
}

namespace invariants {
struct crosshair {
    damping_input recoil_damping;
};
struct sentience {
    float max_inertia_when_rotation_possible = 150;
};
} // namespace invariants
namespace components {
struct sentience {
    float rotation_inertia_ms = 0;
};
} // namespace components
#include "balance.hpp"
template <bool C, class T> using maybe_const_ref_t = std::conditional_t<C, const T &, T &>;
template <class T> using remove_cref = std::remove_cv_t<std::remove_reference_t<T>>;
template <class T, int N> struct Buffer {
    T items[N]{};
    int used = 0;
    T *begin() { return items; }
    T *end() { return items + used; }
    const T *begin() const { return items; }
    const T *end() const { return items + used; }
    void add(const T &x) {
        assert(used < N);
        if (used < N)
            items[used++] = x;
    }
};
struct PlayerInput {
    struct {
        Buffer<game_intent, 8> intents;
        Buffer<std::pair<game_motion_type, vec2>, 1> motions;
    } commands;
    per_character_input_settings settings;
};
struct cosmic_entropy {
    std::array<std::pair<entity_id, PlayerInput>, Players> players;
};
namespace messages {
struct will_soon_be_deleted {
    entity_id id;
};
struct queue_deletion {
    entity_id id;
    queue_deletion(entity_id v = 0) : id(v) {}
};
struct hit {
    entity_id shot, victim;
};
struct wound {
    entity_id victim;
    float amount;
};
struct shot {
    int owner;
    vec2 direction;
    float speed;
};
} // namespace messages
struct data_living_one_step {
    struct Queues {
        Buffer<::messages::intent_message, Players * 8> intents;
        Buffer<::messages::motion_message, Players> motion;
        Buffer<::messages::shot, Players> fire;
        Buffer<::messages::hit, Shots> hits;
        Buffer<::messages::wound, Shots> damage;
        Buffer<::messages::queue_deletion, Shots> removed;
        template <class T> auto &get_queue() {
            if constexpr (std::is_same_v<T, ::messages::intent_message>)
                return intents;
            else if constexpr (std::is_same_v<T, ::messages::motion_message>)
                return motion;
            else if constexpr (std::is_same_v<T, ::messages::shot>)
                return fire;
            else if constexpr (std::is_same_v<T, ::messages::hit>)
                return hits;
            else if constexpr (std::is_same_v<T, ::messages::wound>)
                return damage;
            else
                return removed;
        }
        template <class T> void post(const T &x) { get_queue<T>().add(x); }
    } messages;
    void flush_everything() {
        messages.intents.used = messages.motion.used = messages.fire.used = 0;
        messages.hits.used = messages.damage.used = messages.removed.used = 0;
    }
};
struct Slot {
    components::gun gun;
    augs::stepped_cooldown reload;
    int ammo = 0;
};
struct Character {
    components::movement move;
    components::crosshair aim;
    components::sentience mind;

    invariants::crosshair sight;
    invariants::sentience state;
    invariants::movement motor;
    b2Body *body = nullptr;
    vec2 pos, vel;
    value_meter health;
    Slot slots[WeaponCount];
    int equipped = 0, hurt = 0, flash = 0;
    const Weapon &weapon() const { return weapons[equipped]; }
    Slot &slot() { return slots[equipped]; }
    const Slot &slot() const { return slots[equipped]; }
    void equip(int id) {
        if (id == equipped || unsigned(id) >= WeaponCount)
            return;
        slot().reload = {};
        equipped = id;
        flash = 0;
    }
    bool trigger = false;
};
struct Handle {
    Character *p;
    bool dead() const { return !p || !p->health.is_positive(); }
    auto find_crosshair() const { return &p->aim; }
    template <class T> T &get() const {
        if constexpr (std::is_same_v<T, components::movement>)
            return p->move;
        else if constexpr (std::is_same_v<T, components::crosshair>)
            return p->aim;
        else if constexpr (std::is_same_v<T, invariants::crosshair>)
            return p->sight;
        else if constexpr (std::is_same_v<T, components::sentience>)
            return p->mind;
        else if constexpr (std::is_same_v<T, invariants::sentience>)
            return p->state;
        else if constexpr (std::is_same_v<T, invariants::movement>)
            return p->motor;
    }
    template <class T> T *find() const { return dead() ? nullptr : &get<T>(); }
};
struct Projectile {
    b2Body *body = nullptr;
    int ticks = 0;
    float damage = 0;
    bool struck = false;
    entity_id owner = 0;
};
struct Physics : b2ContactListener {
    b2World world{{0, 0}};
    b2World *b2world = &world;
    Buffer<::messages::hit, Shots> pending;
    Projectile shots[Shots];
    void BeginContact(b2Contact *c) override {
        auto a = c->GetFixtureA()->GetBody()->GetUserData();
        auto b = c->GetFixtureB()->GetBody()->GetUserData();
        if (a < b)
            std::swap(a, b);
        if (a <= Players || a > Players + Shots)
            return;
        auto &s = shots[a - Players - 1];
        if (!s.struck) {
            s.struck = true;
            pending.add({a, b});
        }
    }
};
class cosmos {
  public:
    Arena arena;
    cosmos_clock clk;
    Character actors[Players];
    Physics physics;
    unsigned get_total_steps_passed() const { return clk.now.step; }
    const auto &get_clock() const { return clk; }
    auto get_fixed_delta() const { return clk.dt; }
    Handle operator[](entity_id i) { return {i >= 1 && i <= Players ? &actors[i - 1] : nullptr}; }
    template <class F> void operator()(entity_id i, F f) { f((*this)[i]); }
    template <class T, class F> void for_each_having(F f) {
        for (auto &p : actors)
            if (p.health.is_positive())
                f(Handle{&p});
    }
    void readback() {
        for (auto &p : actors) {
            p.pos = vec2(p.body->GetPosition()) * 100.f;
            p.vel = vec2(p.body->GetLinearVelocity()) * 100.f;
        }
    }
    void start(const Arena &);
    void respawn();
};
namespace cosmic {
void increment_step(cosmos &c) { ++c.clk.now.step; }
} // namespace cosmic
struct item_system {
    void handle_reload_intents(logic_step);
    void advance_reloading_contexts(logic_step);
};
struct sentience_system {
    void process_damages_and_generate_health_events(logic_step);
};
