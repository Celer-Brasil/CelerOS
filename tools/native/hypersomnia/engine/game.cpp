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
#include "../../common/celer_screen.h"
#include "augs/math/vec2.h"
#include "augs/misc/timing/stepped_timing.cpp"
#include "augs/misc/value_meter.cpp"
#include "game/components/movement_component.cpp"
#include "game/detail/movement/movement_snappiness.cpp"
#include "game/detail/movement/top_movement_speed.h"
#include "game/modes/ai/tasks/interpolate_crosshair.hpp"
#include "game/modes/ai/tasks/ai_field_of_view.h"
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
#include "Box2D/Box2D.h"
#include "clrn.hpp"
#include "game/messages/intent_message.h"
#include "game/messages/motion_message.h"
#include "game/per_character_input_settings.h"
#include "game/stateless_systems/input_system.h"
#include "game/stateless_systems/movement_system.h"
#include "game/stateless_systems/crosshair_system.h"
#include "game/stateless_systems/physics_system.h"
#include "game/stateless_systems/gun_system.h"
#include "game/stateless_systems/missile_system.h"
#include "game/stateless_systems/deletion_system.h"
#include "game/cosmos/solvers/solver_callbacks.h"
#include "game/modes/casual_level_logic.h"
#include "solve_structs.hpp"
#include "local.hpp"
#include "step.hpp"
#include "solver.hpp"
#include "input.inc"
#include "physics.inc"
#include "combat.hpp"
#include "solve.inc"
#include "match.hpp"
#include "entry.hpp"
#include "world.inc"
