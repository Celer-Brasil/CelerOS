"""Extrai marcadores do editor ausentes no atlas v12 do SD."""

import json

from levels import NAMES


def tables(content):
    code = []
    maps = []
    for name in NAMES:
        arena = json.loads((content / "arenas" / name / (name + ".json")).read_text())
        settings = arena["settings"]
        nodes = {n["id"]: n for n in arena["nodes"]}
        island = next(n for n in nodes.values() if n["type"] == "nav_island")
        w, h = map(int, island["size"])
        ox, oy = (s // 2 - round(p) for s, p in zip((w, h), island["pos"]))
        mode = settings["bot_waypoints"]["mode"]
        if mode not in ("RANDOM_EVERY_ROUND", "YOURS_AND_GENERATED"):
            raise ValueError(name + " modo de patrulha desconhecido")
        teams, solo, patrol = [], [], []
        team_layers = set()
        # build_arena_from_editor_project percorre tanto camadas como nos ao contrario.
        for layer in reversed(arena["layers"]):
            for key in reversed(layer.get("nodes", [])):
                n = nodes[key]
                if not settings.get("include_disabled_nodes") and (
                    not layer.get("active", True) or not n.get("active", True)
                ):
                    continue
                t = n["type"]
                if t not in ("ffa_spawn", "team_spawn", "bot_waypoint_patrol", "bot_waypoint_push"):
                    continue
                if n.get("playtest_spawn"):
                    continue
                x, y = (round(v) + offset for v, offset in zip(n["pos"], (ox, oy)))
                rotation = n.get("rotation", 0)
                if t == "team_spawn":
                    team_layers.add(layer["id"])
                    team = int(n.get("faction") == "METROPOLIS")
                    teams.append(f"{{{x},{y},{round(rotation)},{team}}}")
                elif t == "ffa_spawn":
                    if rotation != round(rotation):
                        raise ValueError(name + " rotacao fracionaria de nascimento")
                    solo.append(f"{{{x},{y},{round(rotation)}}}")
                elif mode != "RANDOM_EVERY_ROUND" and layer["id"] != "random_waypoints":
                    faction = {"ANY": 0, "RESISTANCE": 1, "METROPOLIS": 2}[n.get("faction", "ANY")]
                    letter = "ABCDEFGHIJKLMNOPQRSTUVWXYZ".index(n.get("letter", "A"))
                    push = int(t == "bot_waypoint_push")
                    camp = int(n.get("camp", False))
                    far = int(n.get("camp_look_far", False))
                    low, high = n.get("camp_secs_min", 2), n.get("camp_secs_max", 10)
                    patrol.append(
                        f"{{{x},{y},{float(rotation)}f,{faction},{letter},{push},{camp},{far},"
                        f"{float(low)}f,{float(high)}f}}"
                    )
        # O v12 gravou os nascimentos de equipe em uma camada por mapa,
        # na ordem do JSON. A lista e tambem a assinatura para reconhecer o atlas.
        if len(team_layers) != 1 or not solo:
            raise ValueError(name + " verificar camada de nascimentos")
        code.append(f"static constexpr Start team_{name}[] = {{{','.join(reversed(teams))}}};")
        code.append(f"static constexpr Spawn solo_{name}[] = {{{','.join(solo)}}};")
        if patrol:
            code.append(f"static constexpr Waypoint points_{name}[] = {{{','.join(patrol)}}};")
        points = "points_" + name if patrol else "nullptr"
        maps.append(
            f"{{{w},{h},{len(teams)},{len(solo)},{len(patrol)},"
            f"bot_waypoints_mode::{mode},team_{name},solo_{name},{points}}}"
        )
    code.append("static constexpr Map maps[] = {" + ",\n".join(maps) + "};")
    return "\n".join(code) + "\n"
