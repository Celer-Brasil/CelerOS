#pragma once
// Rodadas locais 2x2. O estado de cada jogador entra no solver como comandos.
constexpr int W = 512, H = 300;
static Scene scene;
static int cell(vec2 p) {
    return std::clamp(int(p.x / 64), 0, GridW - 1) + GridW * std::clamp(int(p.y / 64), 0, GridH - 1);
}
static vec2 center(int i) { return {float(i % GridW * 64 + 32), float(i / GridW * 64 + 32)}; }
static vec2 waypoint(vec2 from, vec2 to) {
    // Busca da celula acessivel mais proxima do destino. Buffers fora da pilha do JS.
    static uint16_t parent[Cells], todo[Cells];
    std::fill_n(parent, Cells, uint16_t(0xffff));
    int first = cell(from), best = first, end = cell(to), n = 1;
    todo[0] = parent[first] = first;
    float distance = (from - to).length_sq();
    for (int k = 0; k < n; ++k) {
        int i = todo[k];
        if (i == end) {
            best = i;
            break;
        }
        for (int j : {i - GridW, i + GridW, i - 1, i + 1}) {
            if ((i % GridW == 0 && j == i - 1) || (i % GridW == GridW - 1 && j == i + 1))
                continue;
            if (j < 0 || j >= Cells || parent[j] != 0xffff || !scene.walkable[j])
                continue;
            parent[j] = i;
            todo[n++] = j;
            float d = (center(j) - to).length_sq();
            if (d < distance) {
                best = j;
                distance = d;
            }
        }
    }
    if (best == first)
        return to;
    while (parent[best] != first)
        best = parent[best];
    return center(best);
}
struct Sight : b2RayCastCallback {
    bool clear = true;
    float ReportFixture(b2Fixture *f, const b2Vec2 &, const b2Vec2 &, float) override {
        if (f->GetBody()->GetUserData() != 0)
            return -1;
        clear = false;
        return 0;
    }
};
struct Match {
    cosmos c;
    cosmic_entropy input;
    solve_settings settings{};
    vec2 goals[Players]{};
    int score[2]{}, countdown = 0, winner = -1, frames = 0, elapsed = 0, fps = 0, accum = 0;
    bool started = false, paused = false, arsenal = false;
    uint32_t buttons = 5;
    int viewX() const { return std::clamp(int(c.actors[0].pos.x / 4) - W / 2, 0, MapW - W); }
    int viewY() const { return std::clamp(int(c.actors[0].pos.y / 4) - H / 2, 0, MapH - H); }
    void init() {
        c.start(scene.arena);
        for (int i = 0; i < Players; i++) {
            auto &p = input.players[i];
            p.first = i + 1;
            p.second.settings.crosshair_sensitivity = {1, 1};
        }
    }
    void command(int i) {
        auto &a = c.actors[i];
        auto &x = input.players[i].second.commands;
        x.intents.used = x.motions.used = 0;
        if (!a.health.is_positive())
            return;
        vec2 move, aim = a.aim.base_offset;
        int nearest = -1, seen = -1;
        float dn = 1e12f, ds = dn;
        auto level = bot_difficulty_for_casual_level(score[0]);
        const auto fov = calc_ai_field_of_view({}, BALANCE_ZOOM_OUT, get_bot_fov_mult(level), false);
        for (int j = 0; j < Players; j++) {
            const auto &enemy = c.actors[j];
            if (team(i) == team(j) || !enemy.health.is_positive())
                continue;
            float d = (enemy.pos - a.pos).length_sq();
            if (d < dn) {
                dn = d;
                nearest = j;
            }
            if (d >= ds || !fov.within_box(a.pos, enemy.pos))
                continue;
            Sight sight;
            if (d > 1)
                c.physics.world.RayCast(&sight, meters(a.pos), meters(enemy.pos));
            if (sight.clear) {
                ds = d;
                seen = j;
            }
        }
        bool fire = false, sprint = false;
        if (!i) {
            move = {float(int(buttons & 3) - 1), float(int((buttons >> 2) & 3) - 1)};
            fire = buttons & 16;
            if (fire && (buttons & (1 << 24))) {
                if (seen >= 0 || nearest >= 0)
                    aim = c.actors[seen >= 0 ? seen : nearest].pos - a.pos;
            } else if (fire) {
                vec2 p{float((buttons >> 5) & 511), float((buttons >> 14) & 511)};
                aim = (p + vec2(viewX(), viewY())) * 4.f - a.pos;
            }
            sprint = buttons & (1 << 25);
        } else if (nearest >= 0) {
            unsigned tick = c.clk.now.step;
            const auto &e = c.actors[seen >= 0 ? seen : nearest];
            if (seen < 0) {
                if (!tick || tick % 8 == unsigned(i) || goals[i].is_zero() ||
                    (a.pos - goals[i]).length_sq() < 24 * 24)
                    goals[i] = waypoint(a.pos, e.pos);
                move = goals[i] - a.pos;
                sprint = true;
            } else if (ds > 780.f * 780.f)
                move = e.pos - a.pos;
            else
                move = {0, ((tick / 50 + i) % 2) ? 1.f : -1.f};
            auto predicted = e.pos - a.pos + e.vel * ((e.pos - a.pos).length() / a.weapon().high);
            auto cursor = a.aim;
            interpolate_crosshair(&cursor, predicted, c.clk.dt.in_seconds(), level);
            aim = cursor.base_offset;
            fire = seen >= 0 && (aim - predicted).length_sq() < 110 * 110 && ((tick + i * 15) % 76) < 23;
            if (move.length_sq() > 1)
                move.normalize();
        }
        if (aim.length_sq() > 1)
            x.motions.add({game_motion_type::MOVE_CROSSHAIR, aim - a.aim.base_offset});
        auto send = [&](game_intent_type k, bool on) {
            x.intents.add({k, on ? intent_change::PRESSED : intent_change::RELEASED});
        };
        send(game_intent_type::MOVE_FORWARD, move.y < -.24f);
        send(game_intent_type::MOVE_BACKWARD, move.y > .24f);
        send(game_intent_type::MOVE_LEFT, move.x < -.24f);
        send(game_intent_type::MOVE_RIGHT, move.x > .24f);
        send(game_intent_type::SPRINT, sprint);
        send(game_intent_type::SHOOT, fire);
        send(game_intent_type::RELOAD, !i && (buttons & (1 << 26)));
    }
    void tick() {
        if (countdown) {
            if (!--countdown) {
                c.respawn();
                for (auto &g : goals)
                    g = {};
                if (score[0] >= 5 || score[1] >= 5) {
                    score[0] = score[1] = 0;
                    started = false;
                }
            }
            return;
        }
        for (int i = 0; i < Players; ++i)
            command(i);
        standard_solver{}({c, input, settings}, solver_callbacks());
        bool alive[2] = {};
        for (int i = 0; i < Players; ++i)
            if (c.actors[i].health.is_positive())
                alive[team(i)] = true;
        if (!alive[0] || !alive[1]) {
            winner = alive[0] ? 0 : alive[1] ? 1 : -1;
            if (winner >= 0)
                score[winner]++;
            countdown = 110;
        }
    }
    void update(int ms, uint32_t bits) {
        // O menu congela a partida sem mudar a pausa escolhida pelo jogador.
        if (arsenal || (bits & (1u << 27))) {
            buttons = 5;
            int choice = (bits >> 28) & 3;
            if (arsenal && choice) {
                c.actors[0].equip(choice - 1);
                arsenal = false;
            } else if (bits & (1u << 27))
                arsenal = !arsenal;
            return;
        }
        buttons = bits;
        if (bits & (1 << 23))
            paused = !paused;
        if (!paused) {
            if ((bits & 31) != 5)
                started = true;
            // Limite o trabalho entre leituras do painel, inclusive depois de uma captura.
            accum += std::min(4000, ms * int(c.clk.tickrate));
            while (accum >= 1000) {
                if (started)
                    tick();
                accum -= 1000;
            }
            elapsed += ms;
            frames++;
            if (elapsed >= 1000) {
                fps = 1000 * frames / elapsed;
                elapsed = frames = 0;
            }
        }
    }
};
