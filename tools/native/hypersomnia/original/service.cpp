#include "game/modes/arena_mode.hpp"
#include "game/modes/test_mode.h"
#include <memory>
#include "game/cosmos/solvers/standard_solver.h"
#include "setup.hpp"
#include "bridge.hpp"
#include "game/detail/calc_ammo_info.hpp"
#include "game/detail/entity_handle_mixins/inventory_mixin.hpp"
#include "game/messages/start_sound_effect.h"
#include "game/messages/start_particle_effect.h"
#include "game/messages/changed_identities_message.h"
#include "game/cosmos/logic_step.h"
#include <cstring>
#include "inventory.hpp"
#include "game/messages/exploding_ring_effect.h"
#include "generated/gun_game.hpp"
#include "world_view.hpp"
#include "sight.hpp"
#include "flash.hpp"
#include "routes.hpp"
#include "spectator.hpp"
#include "view/mode_gui/arena/arena_spectator_gui.h"
#include "game/detail/sentience/sentience_getters.h"
#include "generated/spectator.inc"
#include "game/detail/damage_origin.hpp"
#include "game/components/torso_component.hpp"

static gait::Pose readGait(const auto &h, float angle, const vec2 &direction) {
    const auto &m = h.template get<components::movement>();
    auto cycle = m.four_ways_animation;
    if (m.was_walk_effective)
        cycle.index = 0;
    unsigned phase = cycle.get_multi_way_index(gait::Frames);
    // O primeiro quadro das duas sequencias e transparente.
    if (!phase || phase >= gait::Frames)
        return {};
    const auto &torso = h.template get<invariants::torso>();
    const auto stance = calc_stance_id(h, h.get_wielded_items(), true);
    // Offsets de caminhada de ambas as equipes, em unidades do Cosmos.
    if (stance == item_holding_stance::PISTOL_LIKE)
        angle -= 90.f;
    auto legs = torso.calc_leg_anim(h.get_effective_velocity(), angle);
    auto axis = vec2::from_degrees(legs.rotation);
    gait::Pose out{};
    out.ux = short(axis.x * 256);
    out.uy = short(axis.y * 256);
    if (stance == item_holding_stance::RIFLE_LIKE) {
        out.x = int8_t(std::round(-2 * (direction.x + direction.y)));
        out.y = int8_t(std::round(2 * (direction.x - direction.y)));
    }
    out.phase = phase;
    if (legs.id == torso.strafe_legs)
        out.flags = gait::Pose::Strafe | (cycle.flip ? gait::Pose::FlipX : 0);
    else if (cycle.flip)
        out.flags = gait::Pose::FlipY;
    if (legs.flip_vertically)
        out.flags ^= gait::Pose::FlipY;
    return out;
}

struct Runtime {
    struct TestSession {
        test_mode mode;
        test_mode_ruleset rules;
        bool refill = false;
    };
    std::unique_ptr<TestSession> test;
    ArenaRoutes routes;
    MobileSet moving;
    Equipment equipment;
    cosmos world;
    arena_mode arena;
    arena_spectator_gui spectator;
    synced_dynamic_vars vars;
    arena_mode_ruleset rules;
    cosmos_solvable_significant clean;
    mode_entropy input;
    SightQuery vision;
    muzzle::System flashes;
    Runtime(const Level &level, bool water = false) : vision(level) {
        world.set_clock_timing(Hz, 1, 1);
        load_map(world, level, moving, water);
        if (level.mode == QuickTest) {
            test = std::make_unique<TestSession>();
            const auto index = editor_markers::lookup(level) - editor_markers::maps;
            pc_mode::configure_test(test->rules, index, level.weapon);
            rules.enable_item_shop = false;
        } else
            clean = world.get_solvable().significant;
        if (level.mode == PcDefusal) {
            pc_mode::configure_defusal(rules, level.seconds);
            rules.view.bomb_soon_explodes_theme = {};
        } else if (level.mode == GunFree || level.mode == GunTeams) {
            pc_mode::configure(rules, level.mode == GunFree);
        } else if (level.mode == Defusal) {
            rules.warmup_secs = 0;
            if (level.weapon)
                rules.freeze_secs = 0;
            rules.round_end_secs = 2;
            rules.enable_item_shop = true;
            rules.round_secs = level.seconds;
            rules.view.bomb_soon_explodes_theme = {};

            for (auto f : {faction_type::RESISTANCE, faction_type::METROPOLIS}) {
                auto &eq = rules.factions[f].round_start_eq;

                if (level.weapon)
                    eq.weapon = to_entity_flavour_id(test_shootable_weapons(level.weapon - 1));
                eq.num_given_ammo_pieces = 3;
            }
        }
        rules.game_commencing_seconds = 0;
        rules.allow_game_commencing = false;
        rules.default_bot_quota = level.quota;
        input.general.added_player = {mode_player_id::first(), "S31",
                                      level.team ? faction_type::METROPOLIS : faction_type::RESISTANCE};
    }
    unsigned held = 0;
    entity_id last;
    entity_id controlled() const {
        const auto id = mode_player_id::first();
        return test ? test->mode.lookup(id) : arena.lookup(id);
    }
    void controls(Frame &frame) {
        auto id = controlled();
        auto h = world[id];
        if (!h)
            return;
        if (last != id) {
            held = 0;
            equipment.bar.clearHistory();
            last = id;
        }
        equipment.command(h, input, frame.request);
        auto &entropy = input.cosmic[id];
        using I = game_intent_type;
        static constexpr I keys[] = {I::MOVE_LEFT,
                                     I::MOVE_RIGHT,
                                     I::MOVE_FORWARD,
                                     I::MOVE_BACKWARD,
                                     I::SHOOT,
                                     I::RELOAD,
                                     I::SPRINT,
                                     I::INTERACT,
                                     I::WIELD_BOMB,
                                     I::DROP,
                                     I::SHOOT_SECONDARY,
                                     I::THROW,
                                     I::DASH,
                                     I::WALK_SILENTLY,
                                     I::THROW_FORCE_GRENADE,
                                     I::THROW_PED_GRENADE,
                                     I::THROW_INTERFERENCE_GRENADE,
                                     I::THROW_FLASHBANG,
                                     I::THROW_KNIFE,
                                     I::THROW_TWO_KNIVES};
        for (unsigned i = 0; i < std::size(keys); ++i) {
            const auto bit = 1u << i;
            if ((frame.keys ^ held) & bit)
                entropy.commands.intents.push_back(
                    {keys[i], frame.keys & bit ? intent_change::PRESSED : intent_change::RELEASED});
        }
        held = frame.keys;
        if (frame.dx || frame.dy) {
            if (auto c = h.find_crosshair()) {
                entropy.settings.crosshair_sensitivity = vec2(1, 1);
                entropy.commands.motions[game_motion_type::MOVE_CROSSHAIR] = raw_game_motion_offset_type(
                    short(frame.dx - c->base_offset.x), short(frame.dy - c->base_offset.y));
            }
        }
    }
    int toolIndex(const damage_origin &origin) const {
        // A arma que o autor tem na mao agora pode ser outra (tiro em voo ou Gun Game).
        return origin.on_tool_used(world, [&](const auto &tool) -> int {
            using T = remove_cref<decltype(tool)>;
            if constexpr (is_spell_v<T>)
                return feed::SpellBase + spell_id::get_index_of<T>();
            else if constexpr (std::is_convertible_v<T, item_flavour_id>) {
                item_flavour_id item = tool;
                for (int i = 0; i < 40; ++i)
                    if (equipment.items[i] == item)
                        return i;
                if (item == to_entity_flavour_id(test_hand_explosives::BOMB))
                    return BombId;
            }
            return -1;
        });
    }
    void readHistory(feed::History &out) const {
        const auto &kos = arena.get_current_round().knockouts;
        const auto &clock = world.get_clock();
        out.count = 0;
        auto participant = [](const knockout_participant &p) {
            feed::Participant result{};
            if (p.id == mode_player_id::first())
                result.flags |= feed::Participant::Local;
            if (p.faction == faction_type::METROPOLIS)
                result.flags |= feed::Participant::Metro;
            for (unsigned i = 0; i + 1 < sizeof result.name && i < p.name.size(); ++i) {
                char c = p.name[i];
                result.name[i] = c >= 'a' && c <= 'z' ? c - 32 : c;
            }
            return result;
        };
        // Mesma janela de arena_mode_gui. O relogio para junto com a simulacao.
        for (auto i = kos.size(); i && out.count < feed::Limit;) {
            const auto &ko = kos[--i];
            if (clock.diff_real_seconds(ko.when) >= 8.f)
                break;
            auto &entry = out.entries[out.count++];
            entry.killer = participant(ko.knockouter);
            entry.assist = participant(ko.assist);
            entry.victim = participant(ko.victim);
            entry.tool = toolIndex(ko.origin);
            const auto &c = ko.origin.circumstances;
            entry.flags = (c.headshot ? feed::Entry::Headshot : 0) |
                          (c.wallbang ? feed::Entry::Wallbang : 0) |
                          (ko.knockouter.id == ko.victim.id ? feed::Entry::Suicide : 0);
        }
    }
    unsigned advance(Frame &frame, gait::Pose *steps = nullptr, feed::History *recent = nullptr,
                     spectate::Camera *camera = nullptr, belt::Bar *bar = nullptr,
                     sparks::Events *particles = nullptr, muzzle::Lights *lights = nullptr) {
        if (bar)
            *bar = {};
        const auto pressed = frame.keys & ~held;
        controls(frame);
        frame.request = 0;
        frame.rings = frame.events = 0;
        // A fila pertence ao passo do solver. O painel recebe apenas IDs e parametros.
        auto sounds = [&](const_logic_step step) {
            if (lights)
                flashes.capture(step);
            if (particles) {
                auto scale = [](float f) { return uint8_t(std::clamp(int(f * 32 + .5f), 0, 255)); };
                for (auto &msg : step.get_queue<messages::start_particle_effect>()) {
                    if (particles->count == std::size(particles->data))
                        break;
                    const auto &fx = msg.payload.input;
                    if (!fx.id.is_set() || fx.id.indirection_index >= 256)
                        continue;
                    const auto &where = msg.payload.start.positioning;
                    auto pose = where.offset;
                    if (where.target.is_set()) {
                        const auto target = world[where.target];
                        if (!target)
                            continue;
                        pose = target.get_logic_transform() * pose;
                    }
                    const auto &m = fx.modifier;
                    const auto c = m.color;
                    particles->data[particles->count++] = {
                        short(pose.pos.x),
                        short(pose.pos.y),
                        short(pose.rotation),
                        uint16_t((c.r >> 3) << 11 | (c.g >> 2) << 5 | (c.b >> 3)),
                        uint8_t(fx.id.indirection_index),
                        c.a,
                        scale(m.scale_amounts),
                        scale(m.scale_lifetimes),
                        scale(m.scale_velocities),
                        scale(m.scale_sizes),
                        scale(m.scale_spread),
                        scale(m.scale_stream_lifetimes)};
                }
            }
            // Uma troca de identidade no Cosmos deve preservar as duas
            // referencias da selecao anterior, como no cliente do PC.
            for (const auto &change : step.get_queue<messages::changed_identities_message>())
                for (auto &id : equipment.bar.last_setup.hand_selections)
                    if (auto it = change.changes.find(id); it != change.changes.end())
                        id = it->second;
            for (auto &message : step.get_queue<messages::exploding_ring_effect>()) {
                auto &r = message.payload;
                if (frame.rings == MaxRings)
                    break;
                if (!r.draw_color_rings || r.maximum_duration_seconds <= 0)
                    continue;
                auto c = r.color;
                frame.ring[frame.rings++] = {
                    short(r.center.x),
                    short(r.center.y),
                    short(r.outer_radius_start_value),
                    short(r.outer_radius_end_value),
                    short(r.inner_radius_start_value),
                    short(r.inner_radius_end_value),
                    uint16_t(std::clamp(int(r.maximum_duration_seconds * Hz + .5f), 1, 180)),
                    uint16_t((c.r >> 3) << 11 | (c.g >> 2) << 5 | (c.b >> 3))};
            }
            auto emit = [&](const sound_effect_input &fx, const sound_effect_start_input &at) {
                if (!fx.id.is_set() || frame.events >= MaxFx)
                    return;
                auto &mod = fx.modifier;
                float gain = mod.gain;
                if (!last.is_set() || at.direct_listener != last) {
                    auto pos = at.positioning.offset.pos;
                    if (auto target = world[at.positioning.target])
                        pos = target.get_logic_transform().pos;
                    if (auto me = world[last]) {
                        float distance = (me.get_logic_transform().pos - pos).length();
                        if (distance > mod.max_distance)
                            return;
                        gain *= .65f * std::min(1.f, mod.reference_distance / std::max(1.f, distance));
                    }
                }
                if (gain > .015f)
                    frame.cues[frame.events++] = {uint16_t(fx.id.indirection_index),
                                                  uint8_t(std::clamp(gain * 96.f, 1.f, 200.f)),
                                                  uint8_t(std::clamp(mod.pitch * 128.f, 48.f, 240.f))};
            };
            for (auto &s : step.get_queue<messages::start_sound_effect>())
                emit(s.payload.input, s.payload.start);
            for (auto &s : step.get_queue<messages::start_multi_sound_effect>())
                for (auto &fx : s.payload.inputs)
                    emit(fx, s.payload.start);
        };
        auto gg = std::get_if<gun_game_rules>(&rules.subrules);
        entity_id owner, viewer;
        const auto local = mode_player_id::first();
        if (camera)
            *camera = {};
        frame.bombX = frame.bombY = frame.carrier = -1;
        if (test) {
            test_mode::input session{vars, test->rules, world};
            if (test->refill)
                test->mode.infinite_ammo_for = controlled();
            test->mode.advance(session, input, solver_callbacks(default_solver_callback{}, sounds),
                               solve_settings{});
            frame.mode = QuickTest;
            frame.gear.time = frame.gear.freeze = frame.warmup = frame.lastLevel = 0;
            frame.nextWeapon = frame.critical = -1;
            frame.round = frame.score[0] = frame.score[1] = 0;
            frame.seconds = std::max(0, int(std::ceil(test->mode.get_round_seconds_left(session))));
            frame.summary = test->rules.round_secs && frame.seconds == 0;
            frame.result = frame.summary ? Result::Final : Result::Playing;
        } else {
            arena_mode::input session{vars, rules, clean, world};
            ArenaRoutes::active = &routes;
            arena.advance(session, std::move(input), solver_callbacks(default_solver_callback{}, sounds),
                          solve_settings{});
            ArenaRoutes::active = nullptr;
            frame.gear.time = std::max(0, int(std::ceil(arena.get_buy_seconds_left(session))));
            frame.gear.freeze = std::max(0, int(std::ceil(arena.get_freeze_seconds_left(session))));
            frame.summary = arena.is_match_summary();
            frame.warmup = std::max(0, int(std::ceil(arena.get_warmup_seconds_left(session))));
            auto countdown = arena.get_match_begins_in_seconds(session);
            const bool training = arena.get_state() == arena_mode_state::WARMUP;
            if (rules.is_gun_game() || training)
                frame.gear.freeze = std::max(0, int(std::ceil(countdown)));
            frame.mode = gg ? (rules.is_ffa() ? GunFree : GunTeams) : Defusal;
            frame.lastLevel = gg ? gg->get_final_level() : 0;
            frame.nextWeapon = -1;
            if (gg)
                frame.gear.time = 0;
            frame.seconds = int(std::ceil(arena.get_round_seconds_left(session)));
            if (!gg && rules.warmup_secs && (training || frame.gear.freeze))
                frame.seconds = rules.round_secs;
            frame.result = Result::Playing;
            if (!gg && frame.summary) {
                frame.result = arena.is_halftime_summary(session) ? Result::Halftime : Result::Final;
                frame.seconds = std::max(0, int(std::ceil(arena.get_match_summary_seconds_left(session))));
            } else if (!gg && arena.get_state() == arena_mode_state::ROUND_END_DELAY) {
                const auto winner = arena.get_current_round().last_win.winner;
                frame.result = winner == faction_type::RESISTANCE ? Result::Resistance : Result::Metropolis;
                frame.seconds = std::max(0, int(std::ceil(arena.get_round_end_seconds_left(session))));
            }
            frame.critical = int(std::ceil(arena.get_critical_seconds_left(session)));
            frame.round = arena.get_current_round_number();
            frame.score[0] = arena.get_faction_score(faction_type::RESISTANCE);
            frame.score[1] = arena.get_faction_score(faction_type::METROPOLIS);
            if (camera) {
                const auto click = spectator.accept_inputs ? pressed : 0u;
                spectator.key_requested_offset = click & 16 ? 1 : click & 1024 ? -1 : 0;
                spectator.advance(local, arena, session, false);
                camera->acceptsInput = spectator.accept_inputs;
            }
            arena.on_bomb_entity(session, [&](const auto &bomb) {
                if constexpr (!is_nullopt_v<decltype(bomb)>) {
                    auto subject = bomb.get_owning_transfer_capability();
                    if (subject)
                        owner = subject.get_id();
                    else {
                        auto pos = bomb.get_logic_transform().pos;
                        frame.bombX = short(pos.x);
                        frame.bombY = short(pos.y);
                    }
                }
            });
        }
        input = {};
        frame.dashMs = frame.stamina = frame.silent = 0;
        frame.tick = world.get_total_steps_passed();
        frame.actors = frame.missiles = 0;
        frame.gear.count = frame.gear.in_zone = 0;
        frame.gear.secondary = frame.gear.equipped = -1;
        auto readPlayers = [&](const auto &players) {
            for (auto &[id, p] : players) {
                if (frame.actors == MaxBots)
                    break;
                entity_handle h = world[p.controlled_character_id];
                if (!h)
                    continue;
                if (h.get_id() == owner)
                    frame.carrier = frame.actors;
                auto &v = frame.actor[frame.actors++];
                auto tr = h.get_logic_transform();
                v.x = short(tr.pos.x);
                v.y = short(tr.pos.y);
                auto dir = vec2::from_degrees(tr.rotation);
                v.ux = short(dir.x * 256);
                v.uy = short(dir.y * 256);
                v.team = p.get_faction() == faction_type::METROPOLIS;
                v.hp = short(h.get<components::sentience>().get<health_meter_instance>().value);
                if (camera && id != local && spectator.active && spectator.now_spectating == id) {
                    camera->index = frame.actors - 1;
                    viewer = h.get_id();
                    camera->hideDetails = rules.should_hide_details_when_spectating_enemies() &&
                                          (rules.is_ffa() || v.team != frame.actor[0].team);
                    camera->lastAlive = sentient_and_conscious(h) &&
                                        arena.num_conscious_players_in(world, p.get_faction()) == 1;
                }
                if (steps)
                    steps[frame.actors - 1] = v.hp > 0 ? readGait(h, tr.rotation, dir) : gait::Pose{};
                v.ammo = 0;
                v.weapon = -1;
                v.kills = p.stats.knockouts;
                v.deaths = p.stats.deaths;
                v.level = p.get_gun_game_level();
                v.swing = melee_data::pose(h.get<components::melee_fighter>());
                v.protectedSpawn =
                    h.get<components::sentience>().spawn_protection_cooldown.lasts(world.get_clock());
                if (id == mode_player_id::first()) {
                    viewer = h.get_id();
                    auto &motion = h.get<components::movement>();
                    frame.dashMs = uint16_t(std::clamp(int(std::ceil(motion.dash_cooldown_ms)), 0, 65535));
                    frame.silent = motion.flags.walking;
                    auto &cp = h.get<components::sentience>().get<consciousness_meter_instance>();
                    frame.stamina = uint8_t(std::clamp(int(cp.get_ratio() * 100.f + .5f), 0, 100));
                    if (gg && v.level >= 0 && v.level < frame.lastLevel) {
                        auto &eq = gg->final_eq[p.get_faction()];
                        frame.nextWeapon = v.level + 1 == frame.lastLevel
                                               ? 28 + eq.weapon.raw.indirection_index
                                               : gg->progression[v.level + 1].raw.indirection_index;
                    }
                    frame.credits = p.stats.money;
                    equipment.read(h, frame, rules, bar);
                }
                auto &nick = p.get_nickname();
                unsigned n = std::min<unsigned>(sizeof(v.name) - 1, nick.size());
                for (unsigned i = 0; i < n; i++) {
                    char c = nick[i];
                    v.name[i] = (c >= 'a' && c <= 'z') ? c - 32 : c;
                }
                v.name[n] = 0;
                for (int hand = 0; hand < 2; hand++) {
                    auto item = h.get_if_any_item_in_hand_no(hand);
                    auto &weapon = hand ? v.offhand : v.weapon;
                    auto &ammo = hand ? v.offAmmo : v.ammo;
                    weapon = -1;
                    ammo = 0;
                    if (!item)
                        continue;
                    int index = item.get_flavour_id().raw.indirection_index;
                    if (item.find<invariants::gun>()) {
                        weapon = index;
                        ammo = calc_ammo_info(item).total_charges;
                    } else if (is_like_plantable_bomb(item))
                        weapon = BombId;
                    else if (item.find<invariants::melee>())
                        weapon = 28 + index;
                    else if (item.find<invariants::hand_fuse>())
                        weapon = 36 + index;
                }
            }
        };
        if (test) {
            readPlayers(test->mode.get_players());
            if (recent)
                *recent = {};
        } else {
            readPlayers(arena.get_players());
            if (recent)
                readHistory(*recent);
        }
        moving.read(world, frame);
        read_world(world, frame, last);
        vision.read(world, viewer, test ? test->rules.view.fog_of_war : rules.view.fog_of_war, frame,
                    camera ? camera->index : 0);
        if (lights) {
            const unsigned index = camera && camera->index < frame.actors ? camera->index : 0;
            flashes.read(world, vision, frame.actor[index], *lights);
        }
        return frame.tick;
    }
};
static Runtime *active;
static void *owner;
extern "C" unsigned hyper_call(void *token, int cmd, void *arg) {
    if (!token || (owner && token != owner))
        return 0;
    if (cmd == -1) {
        delete active;
        active = nullptr;
        owner = nullptr;
        return 0;
    }
    if (cmd == 6)
        return 15;
    if (cmd == gait::Query)
        return gait::Version;
    if (cmd == feed::Query)
        return feed::Version;
    if (cmd == spectate::Query)
        return spectate::Version;
    if (cmd == practice::Query)
        return practice::Version;
    if (cmd == belt::Query)
        return belt::Version;
    if (cmd == recall::Query)
        return recall::Version;
    if (cmd == aquarium::Query)
        return aquarium::Version;
    if (cmd == sparks::Query)
        return sparks::Version;
    if (cmd == muzzle::Query)
        return muzzle::Version;
    if (cmd == practice::Refill && active && active->test) {
        active->test->refill = true;
        return 1;
    }
    if (!arg)
        return 0;
    if ((cmd == 1 || cmd == aquarium::Open) && !active) {
        auto level = static_cast<Level *>(arg);
        if (!valid_obstacles(*level) || level->nareas > MaxAreas || level->nstarts > MaxStarts ||
            level->width < 2048 || level->height < 1200 || level->width > 9000 || level->height > 9000 ||
            level->team > 1 || level->mode > QuickTest ||
            (level->mode == QuickTest ? level->quota != 1 || !editor_markers::lookup(*level)
                                      : level->quota < 2 || level->quota > MaxBots) ||
            (level->mode == PcDefusal && (level->weapon || !level->seconds || level->seconds > 3600)) ||
            level->weapon > unsigned(test_shootable_weapons::COUNT))
            return 0;
        active = new Runtime(*level, cmd == aquarium::Open);
        owner = token;
        return sizeof(Runtime);
    }
    if (cmd == backpack::Read && active) {
        auto h = active->world[active->controlled()];
        if (!h)
            return 0;
        active->equipment.describe(h, *static_cast<backpack::Page *>(arg));
        return backpack::Version;
    }
    if (cmd == 2 && active)
        return active->advance(*static_cast<Frame *>(arg));
    if (cmd == gait::Step && active) {
        auto &snapshot = *static_cast<gait::Snapshot *>(arg);
        return active->advance(snapshot, snapshot.steps);
    }
    if (cmd == feed::Step && active) {
        auto &snapshot = *static_cast<feed::Snapshot *>(arg);
        return active->advance(snapshot, snapshot.steps, &snapshot.recent);
    }
    if (cmd == spectate::Step && active) {
        auto &snapshot = *static_cast<spectate::Snapshot *>(arg);
        return active->advance(snapshot, snapshot.steps, &snapshot.recent, &snapshot.camera);
    }
    if (cmd == belt::Step && active) {
        auto &snapshot = *static_cast<belt::Snapshot *>(arg);
        return active->advance(snapshot, snapshot.steps, &snapshot.recent, &snapshot.camera, &snapshot.bar);
    }
    if (cmd == muzzle::Step && active) {
        auto &s = *static_cast<muzzle::Snapshot *>(arg);
        s.particles = {};
        const auto result =
            active->advance(s, s.steps, &s.recent, &s.camera, &s.bar, &s.particles, &s.lights);
        aquarium::read(active->world, s.water);
        return result;
    }
    if (cmd == sparks::Step && active) {
        auto &s = *static_cast<sparks::Snapshot *>(arg);
        s.particles = {};
        const auto result = active->advance(s, s.steps, &s.recent, &s.camera, &s.bar, &s.particles);
        aquarium::read(active->world, s.water);
        return result;
    }
    if (cmd == aquarium::Step && active) {
        auto &s = *static_cast<aquarium::Snapshot *>(arg);
        const auto result = active->advance(s, s.steps, &s.recent, &s.camera, &s.bar);
        aquarium::read(active->world, s.water);
        return result;
    }
    return 0;
}
