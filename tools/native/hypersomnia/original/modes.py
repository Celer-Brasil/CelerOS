"""Extrai os modos do editor da revisao fixada, resolvendo recursos oficiais no build."""

import json
import re


def defusal_seconds(src):
    types = (
        src / "application/setups/editor/resources/editor_game_mode_resource.h"
    ).read_text()
    bomb = types.split("struct editor_bomb_defusal_mode {", 1)[1].split("};", 1)[0]
    return int(re.search(r"uint32_t round_time = (\d+);", bomb)[1])


def test_equipment(content):
    from levels import NAMES

    lines = []
    kinds = {
        "firearm": "shootable_weapons",
        "melee": "melee_weapons",
        "explosive": "hand_explosives",
    }
    for index, name in enumerate(NAMES):
        data = json.loads((content / "arenas" / name / (name + ".json")).read_text())
        config = data["game_modes"].get("quick_test", {})
        if config.keys() - {"equipment"} or any(
            n.get("playtest_spawn") for n in data["nodes"]
        ):
            raise ValueError(
                f"{name}: verificar parametros adicionais do modo de teste"
            )
        lines.append(f"case {index}:")
        for team, items in config.get("equipment", {}).items():
            if team not in ("resistance", "metropolis"):
                raise ValueError(team)
            for key, value in items.items():
                if key in kinds:
                    expr = "{}"
                    if value is not None:
                        if not re.fullmatch(r"[a-z0-9_]+", value):
                            raise ValueError(value)
                        expr = (
                            f"to_entity_flavour_id(test_{kinds[key]}::{value.upper()})"
                        )
                elif key == "backpack" and isinstance(value, bool):
                    expr = str(value).lower()
                else:
                    raise ValueError(key)
                lines.append(f"vars.equipment.{team}.{key} = {expr};")
        lines.append("break;")
    return "\n".join(lines)


def gun_game(src, content):
    editor = src / "application/setups/editor"
    types = (editor / "resources/editor_game_mode_resource.h").read_text()
    defaults = (editor / "defaults/editor_game_mode_defaults.h").read_text()
    setup = (editor / "editor_rebuild_game_mode.hpp").read_text()

    def between(text, start, end):
        i = text.index(start)
        return text[i : text.index(end, i)]

    # Os recursos deste perfil ja sao flavours. Dispensa o registro de projetos
    # e os nomes serializados usados pelo editor grafico.
    equipment = between(
        types,
        "struct editor_requested_equipment {",
        "struct editor_bomb_defusal_mode {",
    )
    mode = between(
        types, "struct editor_gun_game_mode {", "struct editor_quick_test_mode {"
    )
    test = between(
        types,
        "struct editor_quick_test_mode {",
        "struct editor_game_mode_resource_editable {",
    )
    training = between(
        defaults,
        "e.quick_test.equipment.metropolis.firearm =",
        "e.bomb_defusal.warmup_equipment.metropolis.firearm =",
    )
    training = re.sub(r"o\[(test_\w+::\w+)\]", r"to_entity_flavour_id(\1)", training)
    apply_test = between(
        setup,
        "rules.respawn_after_ms = vars.respawn_time_ms;",
        "apply_playtesting_overrides(rules);",
    )
    bomb = (
        between(
            types,
            "struct editor_bomb_defusal_mode {",
            "editor_shop_whitelist<editor_firearm_resource> shop_firearms;",
        )
        + "};"
    )
    declarations = re.sub(
        r"editor_typed_resource_id<\w+>", "item_flavour_id", equipment + mode + bomb
    )
    loadouts = between(
        defaults,
        "e.bomb_defusal.warmup_equipment.metropolis.firearm =",
        "e.gun_game.progression =",
    )
    loadouts = re.sub(r"o\[(test_\w+::\w+)\]", r"to_entity_flavour_id(\1)", loadouts)
    init = between(defaults, "e.gun_game.progression =", "\n}")
    init = re.sub(r"o\[(test_\w+::\w+)\]", r"to_entity_flavour_id(\1)", init)
    convert = between(setup, "requested_equipment result;", "\n}")
    common = between(
        setup,
        "rules.default_bot_quota = vars.default_bot_quota;",
        "if constexpr(subrules.has_economy())",
    )
    specific = between(
        setup,
        "for (const auto& firearm : vars.progression)",
        "\n\t\t}\n\n\t\trules.subrules",
    )
    if (
        init.count("test_shootable_weapons::") != 27
        or "spawn_protection_ms" not in common
    ):
        raise ValueError("Configuracao de Gun Game divergente")
    return f"""
namespace pc_mode {{
{declarations}
{test}
static item_flavour_id to_flavour(item_flavour_id id) {{return id;}}
static requested_equipment convert_eq(const editor_requested_equipment &requested, faction_type associated_faction){{
    {convert.replace("std::min(20u,", "std::min<uint32_t>(20u,")}
}}
template<class I> static void apply_rules(arena_mode_ruleset &rules, I &vars){{
    constexpr bool is_gun_game_v=std::is_same_v<I, editor_gun_game_mode>;
    auto for_factions=[](auto fn){{fn(faction_type::METROPOLIS); fn(faction_type::RESISTANCE);}};
    {common.replace("::for_each_faction(", "for_factions(").replace("::to_game_requested_equipment(", "convert_eq(").replace(", find_resource, f)", ", f)")}
    if constexpr(is_gun_game_v) {{
        {specific}
        rules.enable_item_shop=false;
    }} else {{
        rules.buy_secs_after_freeze=vars.buy_time;
    }}
    rules.subrules=std::move(subrules);
}}
static void configure_test(test_mode_ruleset &rules, unsigned map, unsigned gun){{
    struct {{editor_quick_test_mode quick_test;}} e;
    {training}
    auto &vars = e.quick_test;
    switch (map) {{
        {test_equipment(content)}
    }}
    auto for_factions=[](auto fn){{fn(faction_type::METROPOLIS); fn(faction_type::RESISTANCE);}};
    if (gun)
        for_factions([&](auto f){{vars.equipment[f].firearm = to_entity_flavour_id(test_shootable_weapons(gun-1));}});
    {apply_test.replace("::for_each_faction(", "for_factions(").replace("::to_game_requested_equipment(", "convert_eq(").replace(", find_resource, f)", ", f)")}
}}
static void configure(arena_mode_ruleset &rules, bool free_for_all){{
    struct {{editor_gun_game_mode gun_game;}} e;
    {init}
    e.gun_game.free_for_all=free_for_all;
    apply_rules(rules, e.gun_game);
}}
static void configure_defusal(arena_mode_ruleset &rules, uint32_t seconds){{
    struct {{editor_bomb_defusal_mode bomb_defusal;}} e;
    {loadouts}
    e.bomb_defusal.round_time=seconds;
    apply_rules(rules, e.bomb_defusal);
}}
}}
"""
