"""Gera o subconjunto de sistemas a partir da revisao fixada, sem alterar o clone."""

import re


def generate(src, emit):
    def read(path):
        return (src / path).read_text()

    def between(s, a, b):
        i = s.index(a)
        return s[i : s.index(b, i + len(a))]

    def function(s, sig):
        return between(s, sig, "\n}") + "\n}\n"

    def drop_headers(s):
        return re.sub(r"^#include .*$", "", s, flags=re.M)

    # Comandos e mensagens locais sem o mapeamento de teclas de janela.
    intent = read("game/enums/game_intent_type.h")
    emit(
        "game/enums/game_intent_type.h",
        """#pragma once
#include "augs/misc/basic_input_intent.h"
#include "augs/misc/basic_input_motion.h"
"""
        + between(intent, "enum class game_motion_type", "template <class T>")
        + between(intent, "enum class game_intent_type", "using game_intent_map")
        + between(intent, "using game_intent =", "using raw_game_motion_map"),
    )
    emit(
        "game/messages/message.h",
        "#pragma once\nnamespace messages {\n"
        + between(read("game/messages/message.h"), "struct message {", "struct predicted_message")
        + "}",
    )
    settings = read("game/per_character_input_settings.h")
    emit("game/per_character_input_settings.h", re.sub(r".*operator==.*", "", settings))
    emit("step.hpp", drop_headers(read("game/cosmos/logic_step.h")))
    emit("solver.hpp", drop_headers(read("game/cosmos/solvers/standard_solver.h")))
    emit(
        "solve_structs.hpp",
        drop_headers(read("game/cosmos/solvers/solve_structs.h"))
        .replace("effect_prediction_settings effect_prediction;", "")
        .replace("entity_id disable_knockouts;", "entity_id disable_knockouts{};")
        .replace("entity_id confirmed_death_of;", "entity_id confirmed_death_of{};"),
    )

    # O perfil local nao transfere identidades entre jogadores.
    inp = drop_headers(read("game/stateless_systems/input_system.cpp"))
    inp = inp.replace(between(inp, "const auto& changed_ids_queue", "for (const auto& p :"), "")
    inp = inp.replace(between(inp, "for (const auto& c : changed_ids_queue)", "const auto subject"), "")
    inp = inp.replace(between(inp, "if (const auto transfers", "for (const auto& intent"), "")
    move = read("game/stateless_systems/movement_system.cpp")
    cross = read("game/stateless_systems/crosshair_system.cpp")
    math = read("augs/math/math.cpp")
    emit(
        "input.inc",
        inp
        + "\n"
        + function(move, "void movement_system::set_movement_flags_from_input")
        + between(read("augs/math/math.h"), "struct intersection_output", "bool point_in_rect")
        + function(math, "intersection_output segment_segment_intersection")
        + function(math, "vec2 clamp_with_raycast")
        + cross[cross.index("void crosshair_system::") :],
    )

    # O readback da S31 le os corpos diretamente. Sem portais ou profiler de desktop.
    phys = read("game/stateless_systems/physics_system.cpp")
    step = between(
        phys,
        "void physics_system::step_and_set_new_transforms",
        "auto scope = measure_scope(performance.physics_readback)",
    )
    step = re.sub(r"^.*performance.*$", "", step, flags=re.M)
    step = step.replace("cosm.get_solvable_inferred({}).physics", "cosm.physics")
    emit("physics.inc", step + "cosm.readback();\n}\n")
    # Recorte explicito das fases presentes, sempre na ordem do standard_solve original.
    solver = read("game/cosmos/solvers/standard_solver.cpp")
    calls = [
        "input_system().make_input_messages(step);",
        "movement_system().set_movement_flags_from_input(step);",
        "movement_system().apply_movement_forces(step);",
        "crosshair_system().handle_crosshair_intents(step);",
        "crosshair_system().update_base_offsets(step);",
        "gun_system().launch_shots_due_to_pressed_triggers(step);",
        "item_system().handle_reload_intents(step);",
        "item_system().advance_reloading_contexts(step);",
        "physics_system().step_and_set_new_transforms(step);",
        "crosshair_system().integrate_crosshair_recoils(step);",
        "missile_system().detonate_colliding_missiles(step);",
        "missile_system().detonate_expired_missiles(step);",
        "sentience_system().process_damages_and_generate_health_events(step);",
        "cosmic::increment_step(cosm);",
    ]
    order = [solver.rindex(c) for c in calls]
    if order != sorted(order):
        raise ValueError("Ordem do solver mudou")
    emit(
        "solve.inc",
        "void standard_solve(const logic_step step) {\nauto& cosm=step.get_cosmos();\n"
        + "\n".join(solver[i : i + len(c)] for i, c in zip(order, calls))
        + "\n}",
    )
    # Valores do equipamento e do personagem calculados na compilacao.
    guns = read("test_scenes/ingredients/guns.cpp")

    def block(tag):
        return between(guns, "auto& meta = get_test_flavour(flavours, " + tag + ");", "\n\t\t}")

    def param(body, key):
        return re.search(re.escape(key) + r"\s*=\s*([0-9.]+)", body)[1]

    def space(body):
        return float(re.search(r'to_space_units\("([0-9.]+)"\)', body)[1])

    default_life = param(read("game/components/missile_component.h"), "max_lifetime_ms")
    rows = []
    for code in ("CYBERSPRAY", "BAKA47", "DEAGLE"):
        weapon = block("test_shootable_weapons::" + code)
        mag = block("test_container_items::" + code + "_MAGAZINE")
        # A Baka47 deriva a municao e o projetil da familia STEEL.
        family = "STEEL" if code == "BAKA47" else code
        missile = block("test_plain_missiles::" + family + "_ROUND")
        ammo = block("test_shootable_charges::" + family + "_CHARGE")
        speed = re.search(r"muzzle_velocity = \{([\d.]+)f, ([\d.]+)f", weapon)
        sprint = re.search(r"set_density_from_sprint_speed\(meta, ([\d.]+)f", weapon)[1]
        reload = re.search(r"make_default_gun_container\(meta, [^,]*, ([\d.]+)f", weapon)[1]
        life = (
            param(missile, "missile.max_lifetime_ms")
            if "missile.max_lifetime_ms" in missile
            else default_life
        )
        fields = [
            f'"{code}"',
            str(round(space(mag) / space(ammo))),
            param(weapon, "gun_def.shot_cooldown_ms"),
            reload,
            speed[1],
            speed[2],
            param(weapon, "gun_def.recoil_multiplier"),
            param(missile, "missile.damage.base") + " * " + param(weapon, "gun_def.damage_multiplier"),
            life,
            sprint,
        ]
        rows.append("    {" + ", ".join(fields) + "},")
    player = read("test_scenes/ingredients/wsad_player.cpp")
    movement = between(player, "movement.input_acceleration_axes.set", "movement.dash_particles")
    aim = between(player, "crosshair.recoil_damping.linear", "meta.set(crosshair)")
    emit(
        "balance.hpp",
        f"""
struct Weapon {{
    char name[12];
    int magazine;
    float interval, reload, low, high, recoil, damage, life, sprint;
}};
constexpr Weapon weapons[] = {{
{chr(10).join(rows)}
}};
static_assert(sizeof(weapons) / sizeof(Weapon) == WeaponCount);
inline void configure(invariants::movement& movement, invariants::crosshair& crosshair) {{
{movement}
{aim}
}}
""",
    )
