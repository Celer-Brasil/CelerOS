#pragma once
// Adaptacao das fases que dependem do inventario, dos efeitos e dos caches de desktop.
static b2Vec2 meters(vec2 v) { return {v.x * .01f, v.y * .01f}; }
static vec2 pixels(const b2Body &b) { return vec2(b.GetPosition()) * 100.f; }
static int team(int index) { return index / 2; }
// O fork do Hypersomnia copia o sweep de b2BodyDef inclusive nas paredes.
// O construtor so inicia transform. O solver continuo precisa de ambos.
static void initSweep(b2BodyDef &def, float angle) {
    def.sweep.localCenter.SetZero();
    def.sweep.c0 = def.sweep.c = def.transform.p;
    def.sweep.a0 = def.sweep.a = angle;
    def.sweep.alpha0 = 0;
}
static void wall(b2World &world, Rect r) {
    b2BodyDef def;
    def.userData = 0;
    def.transform.p = meters({r.x + r.w * .5f, r.y + r.h * .5f});
    def.transform.q.Set(r.angle * DEG_TO_RAD<float>);
    initSweep(def, r.angle * DEG_TO_RAD<float>);
    b2PolygonShape shape;
    shape.SetAsBox(r.w * .005f, r.h * .005f);
    b2FixtureDef f;
    f.shape = &shape;
    f.userData = 0;
    world.CreateBody(&def)->CreateFixture(&f);
}
static b2Body *dynamic(b2World &world, int id, float radius, bool bullet, int side) {
    b2BodyDef d;
    initSweep(d, 0);
    d.userData = id;
    d.type = b2_dynamicBody;
    d.fixedRotation = true;
    d.active = false;
    d.bullet = bullet;
    if (bullet) {
        d.maxTranslation = b2_maxMissileTranslation;
        d.linearDamping = 2.f;
    }
    b2Body *body = world.CreateBody(&d);
    b2CircleShape shape;
    shape.m_radius = radius * .01f;
    b2FixtureDef f;
    f.userData = id;
    f.shape = &shape;
    f.friction = 0;
    f.density = bullet ? .04f : 1.f;
    // 1 cenario, 2/4 personagens, 8/16 projeteis. Sem fogo amigo.
    f.filter.categoryBits = (bullet ? 8 : 2) << side;
    f.filter.maskBits = bullet ? (1 | (2 << (1 - side))) : (7 | (8 << (1 - side)));
    body->CreateFixture(&f);
    return body;
}
void cosmos::start(const Arena &a) {
    arena = a;
    auto &w = physics.world;
    w.SetContactListener(&physics);
    for (int i = 0; i < a.count; i++)
        wall(w, a.walls[i]);
    wall(w, {-64, 0, 64, 3072, 0});
    wall(w, {5632, 0, 64, 3072, 0});
    wall(w, {0, -64, 5632, 64, 0});
    wall(w, {0, 3072, 5632, 64, 0});
    for (int i = 0; i < Players; i++)
        actors[i].body = dynamic(w, i + 1, Radius, false, team(i));
    for (int i = 0; i < Shots; i++)
        physics.shots[i].body = dynamic(w, i + Players + 1, 5, true, i % 2);
    respawn();
}
void cosmos::respawn() {
    physics.pending.used = 0;
    for (auto &s : physics.shots) {
        s.body->SetActive(false);
        s.ticks = 0;
        s.struck = false;
    }
    for (int i = 0; i < Players; i++) {
        auto &a = actors[i];
        auto *b = a.body;
        b->SetActive(false);
        int selected = a.equipped;
        a = Character{};
        a.equipped = selected;
        for (int j = 0; j < WeaponCount; j++)
            a.slots[j].ammo = weapons[j].magazine;
        a.body = b;
        configure(a.motor, a.sight);
        a.aim.base_offset = {team(i) ? -550.f : 550.f, 0};
        auto p = arena.spawns[i];
        b->SetTransform(meters({float(p[0]), float(p[1])}), 0);
        b->SetLinearVelocity({0, 0});
        b->SetActive(true);
        b->SetAwake(true);
    }
    readback();
}
static data_living_one_step queues;
data_living_one_step &standard_solver::get_thread_local_queues() {
    queues.flush_everything();
    return queues;
}
void movement_system::apply_movement_forces(const logic_step step) {
    auto &c = step.get_cosmos();
    c.for_each_having<components::movement>([&](Handle h) {
        auto &a = *h.p;
        auto &m = a.move;
        auto &def = a.motor;
        vec2 v = m.flags.get_force_requested_by_input(def.input_acceleration_axes);
        m.was_sprint_effective = m.flags.sprinting;
        float speed = calc_top_movement_speed(
            def.acceleration_length, 1, def.standard_linear_damping,
            calc_body_mass_for_top_movement_speed(def.acceleration_length, 1, def.standard_linear_damping,
                                                  a.weapon().sprint, true),
            m.was_sprint_effective);
        float damping =
            def.standard_linear_damping * (m.was_sprint_effective ? sprint_linear_damping_mult : 1.f);
        damping *= calc_movement_snappiness_mult(m, def, c.clk.logic_speed);
        if (!m.flags.any_moving_requested())
            damping += def.braking_damping;
        a.body->SetLinearDamping(damping);
        auto dv = v.normalize() * (damping * speed * step.get_delta().in_seconds());
        a.body->ApplyLinearImpulse(meters(dv * a.body->GetMass()), a.body->GetWorldCenter(), true);
        if (a.hurt)
            --a.hurt;
        if (a.flash)
            --a.flash;
    });
}
void gun_system::launch_shots_due_to_pressed_triggers(const logic_step step) {
    auto &c = step.get_cosmos();
    for (auto e : step.get_queue<messages::intent_message>())
        if (e.intent == game_intent_type::SHOOT)
            c[e.subject].p->trigger = e.was_pressed();
    const recoil_player_instance_def def;
    for (int i = 0; i < Players; i++) {
        auto &a = c.actors[i];
        if (!a.health.is_positive())
            continue;
        const auto &weapon = a.weapon();
        for (auto &slot : a.slots) {
            auto &time = slot.gun.fire_cooldown_object;
            if (time > -200.f)
                time -= c.clk.dt.in_milliseconds();
            if (&slot != &a.slot() && slot.gun.recoil.pattern_progress > 0)
                slot.gun.recoil.cooldown(def, c.clk.dt.in_seconds());
        }
        auto &gun = a.slot().gun;
        auto &delay = gun.fire_cooldown_object;
        if (!a.trigger || !a.slot().ammo || a.slot().reload.lasts(c.clk)) {
            if (delay <= 0)
                gun.recoil.cooldown(def, c.clk.dt.in_seconds());
            continue;
        }
        if (!gun_try_to_fire_and_reset(c.clk, weapon.interval, delay))
            continue;
        ++gun.num_fired_rounds;
        gun.when_last_played_trigger_effect = c.clk.now;
        a.slot().ammo--;
        a.flash = 3;
        constexpr recoil_player pattern{{0, .15f, .24f, .45f, .53f, .67f, .85f, .92f}};
        // No toque, separamos a dispersao da bala do impulso do cursor.
        float kick =
            gun.recoil.shoot_and_get_impulse(def, pattern) * (0.04f + (weapon.recoil - 0.04f) * 0.04f);
        vec2 dir = vec2(a.aim.base_offset + a.aim.recoil.position).normalize();
        if (dir.length_sq() < .5f)
            dir = {1, 0};
        vec2 side{-dir.y, dir.x};
        dir += side * step.step_rng.randval(-kick, kick);
        a.aim.recoil.apply(
            {side * step.step_rng.randval(-900.f, 900.f) * (1.f + weapon.recoil - weapons[0].recoil)});
        step.post_message(messages::shot{i, dir.normalize(), step.step_rng.randval(weapon.low, weapon.high)});
    }
}
void item_system::handle_reload_intents(const logic_step step) {
    auto &c = step.get_cosmos();
    for (auto e : step.get_queue<messages::intent_message>()) {
        if (e.intent != game_intent_type::RELOAD || !e.was_pressed())
            continue;
        auto &a = *c[e.subject].p;
        if (a.slot().ammo < a.weapon().magazine && a.slot().reload.is_ready(c.clk))
            a.slot().reload.set(a.weapon().reload, c.clk.now);
    }
}
void item_system::advance_reloading_contexts(const logic_step step) {
    auto &c = step.get_cosmos();
    for (auto &a : c.actors) {
        if (!a.slot().reload.is_ready(c.clk))
            continue;
        if (a.slot().reload.when_last_fired.was_set()) {
            a.slot().ammo = a.weapon().magazine;
            a.slot().reload.when_last_fired = {};
        } else if (!a.slot().ammo)
            a.slot().reload.set(a.weapon().reload, c.clk.now);
    }
}
void creation_system::flush_create_entity_requests(const logic_step step) {
    auto &c = step.get_cosmos();
    for (auto e : step.get_queue<messages::shot>()) {
        for (int i = team(e.owner); i < Shots; i += 2) {
            auto &s = c.physics.shots[i];
            if (s.body->IsActive())
                continue;
            const auto &weapon = c.actors[e.owner].weapon();
            s.damage = weapon.damage;
            s.ticks = int(weapon.life / c.clk.dt.in_milliseconds() + .5f);
            s.struck = false;
            s.owner = e.owner + 1;
            // Nasce dentro do personagem. O filtro de faccao impede contato proprio
            // e a deteccao continua impede atravessar a parede junto ao cano.
            s.body->SetTransform(meters(c.actors[e.owner].pos), 0);
            s.body->SetLinearVelocity(meters(e.direction * e.speed));
            s.body->SetActive(true);
            s.body->SetAwake(true);
            break;
        }
    }
}
void physics_system::post_and_clear_accumulated_collision_messages(const logic_step step) {
    auto &q = step.get_cosmos().physics.pending;
    for (auto e : q)
        step.post_message(e);
    q.used = 0;
}
void missile_system::detonate_colliding_missiles(const logic_step step) {
    for (auto e : step.get_queue<messages::hit>()) {
        if (e.victim >= 1 && e.victim <= Players)
            step.post_message(
                messages::wound{e.victim, step.get_cosmos().physics.shots[e.shot - Players - 1].damage});
        step.queue_deletion_of(e.shot, "impacto");
    }
}
void missile_system::detonate_expired_missiles(const logic_step step) {
    auto &c = step.get_cosmos();
    for (auto &s : c.physics.shots)
        if (!s.struck && s.ticks && --s.ticks == 0)
            step.queue_deletion_of(s.body->GetUserData(), "tempo");
}
void sentience_system::process_damages_and_generate_health_events(const logic_step step) {
    auto &c = step.get_cosmos();
    for (auto e : step.get_queue<messages::wound>()) {
        auto &a = *c[e.victim].p;
        if (!a.health.is_positive())
            continue;
        auto d = a.health.calc_damage_result(e.amount);
        a.health.set_value(a.health.get_value() - d.effective);
        a.hurt = 7;
        if (!a.health.is_positive())
            a.body->SetActive(false);
    }
}
void deletion_system::reverse_perform_deletions(const logic_step step) {
    auto &c = step.get_cosmos();
    for (auto e : step.get_queue<messages::queue_deletion>()) {
        auto &s = c.physics.shots[e.id - Players - 1];
        s.body->SetActive(false);
        s.ticks = 0;
    }
}
