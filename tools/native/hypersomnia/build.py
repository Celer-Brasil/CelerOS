#!/usr/bin/env python3
"""Compila o perfil de bancada do Hypersomnia para o CelerOS da Guition S31."""
from pathlib import Path
import json
import os
import shutil
import subprocess
import sys
import zipfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
BUILD = ROOT / 'build-hypersomnia'
UP = BUILD / 'upstream'
SRC = UP / 'src'
INC = BUILD / 'include'
APP = BUILD / 'Hypersomnia'
URL = 'https://github.com/TeamHypersomnia/Hypersomnia.git'
REV = 'fd812be1053eaead68a06f30fd3717cfaa9a6caf'


def run(*args):
    subprocess.run(args, cwd=ROOT, check=True)


def prepare():
    BUILD.mkdir(exist_ok=True)
    os.environ['TMPDIR'] = str(BUILD)
    if not UP.exists():
        run('git', 'init', '-q', UP)
        run('git', '-C', UP, 'remote', 'add', 'origin', URL)
        run('git', '-C', UP, 'sparse-checkout', 'set', 'src')
        run('git', '-C', UP, 'fetch', '--depth=1', '--filter=blob:none', 'origin', REV)
        run('git', '-C', UP, 'checkout', '--detach', REV)
    if subprocess.check_output(['git', '-C', UP, 'rev-parse', 'HEAD'], text=True).strip() != REV:
        sys.exit('Revisao divergente em ' + str(UP))
    run('git', '-C', UP, 'diff', '--exit-code', 'HEAD', '--', 'src', 'LICENSE.md')


def overlay(path, *edits):
    # Adaptacoes somente na arvore de build. A revisao original fica intacta.
    text = (SRC / path).read_text()
    for old, new in edits:
        if text.count(old) != 1:
            sys.exit(f'Trecho inesperado em {path}: {old}')
        text = text.replace(old, new)
    dest = INC / path
    dest.parent.mkdir(exist_ok=True, parents=True)
    dest.write_text('// Adaptacao CelerOS S31, Hypersomnia ' + REV + '\n' + text)


def adapt():
    overlay('augs/templates/algorithm_templates.h', ('#include "augs/templates/reversion_wrapper.h"', ''))
    # O perfil local nao carrega os recursos do editor, som e particulas.
    overlay('game/components/movement_component.h',
            ('#include "game/container_sizes.h"', ''),
            ('#include "game/cosmos/entity_id.h"', ''),
            ('#include "game/detail/view_input/particle_effect_input.h"', ''),
            ('#include "game/detail/view_input/sound_effect_input.h"', ''),
            ('particle_effect_input dash_particles;', ''), ('sound_effect_input dash_sound;', ''))
    overlay('game/components/movement_component.cpp',
            ('#include "movement_component.h"', '#include "game/components/movement_component.h"'))
    overlay('game/assets/recoil_player.h',
            ('#include "game/assets/ids/asset_ids.h"', ''),
            ('assets::recoil_player_id id;', ''),
            ('std::vector<real32>', 'std::array<real32, 8>'),
            ('std::string name;', 'const char* name = nullptr;'))
    overlay('game/assets/recoil_player.cpp', ('#include "augs/misc/randomization.h"', ''))
    overlay('augs/math/physics_structs.h',
            ('bool operator==(const impulse_amount_def& b) const = default;', ''))
    overlay('game/modes/detail/fog_of_war_settings.h',
            ('bool operator==(const fog_of_war_settings& b) const = default;', ''))
    # Componentes completos de estado, sem as definicoes de recursos graficos.
    for name, marker, headers in [
            ('gun', 'enum class gun_special_state', '#include "augs/misc/enum/enum_boolset.h"\n'
             '#include "game/enums/weapon_action_type.h"\n'),
            ('crosshair', 'enum class crosshair_orbit_type', '')]:
        path = f'game/components/{name}_component.h'
        src = (SRC / path).read_text()
        overlay(path, (src[:src.index(marker)], '#pragma once\n' + headers),
                (src[src.index('namespace invariants'):], ''))
    # Aproveita a sobrecarga generica do bot, sem o contexto do editor.
    ai = 'game/modes/ai/tasks/interpolate_crosshair.hpp'
    src = (SRC / ai).read_text()
    overlay(ai, (src[:src.index('/*')], '#pragma once\n#include "game/modes/difficulty_type.h"\n'),
            (src[src.index('/*\n\tOverload'):], ''))
    # O restante de gun_system depende do registro de entidades de desktop.
    gun = (SRC / 'game/stateless_systems/gun_system.cpp').read_text()
    start = gun.index('template <class T>\nbool gun_try_to_fire_and_reset')
    (INC / 'gun_interval.hpp').write_text(gun[start:gun.index('\n}', start) + 2] + '\n')
    rng = (SRC / 'augs/misc/randomization.cpp').read_text()
    (INC / 'seed.hpp').write_text(rng[rng.index('uint64_t next_seed'):rng.index('uint64_t portable_hash')])
    overlay('augs/misc/value_meter.cpp', ('#include "augs/ensure.h"', '#define ensure(x) assert(x)'))


def build():
    prepare()
    adapt()
    APP.mkdir(exist_ok=True)
    includes = [INC, SRC, SRC / '3rdparty']
    run('g++', '-std=c++17', '-O2', '-ffunction-sections', '-Wl,--gc-sections', '-Wall', '-Wextra', '-Werror', '-DHOST',
        *['-I' + str(i) for i in includes], HERE / 'test.cpp', '-o', BUILD / 'test')
    run(BUILD / 'test')
    run(sys.executable, HERE.parent / 'build_core.py', '--target', 'esp32s31',
        '--compact', 'core_hyper', '--src', HERE / 'port.cpp', '--src', HERE.parent / 'runtime.c',
        *[arg for i in includes for arg in ('--include', i)],
        '--out', APP / 'core.bin', '--keep-elf', BUILD / 'core.elf')
    for name in ['app.json', 'main.js']:
        shutil.copyfile(HERE / 'app' / name, APP / name)
    credits = {'Hypersomnia': URL, 'revision': REV, 'AGPL-3.0': (UP / 'LICENSE.md').read_text(),
               'Box2D': (SRC / '3rdparty/Box2D/Collision/b2Collision.cpp').read_text().split('*/')[0] + '*/'}
    (APP / 'credits.json').write_text(json.dumps(credits, ensure_ascii=False))
    run('node', 'tools/app_lint/lint.js', APP)
    package = BUILD / 'Hypersomnia-S31.zip'
    with zipfile.ZipFile(package, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for f in sorted(APP.iterdir()):
            z.write(f, 'apps/Hypersomnia/' + f.name)
    print(f'App {sum(f.stat().st_size for f in APP.iterdir())} B, zip {package.stat().st_size} B')


if __name__ == '__main__':
    build()
