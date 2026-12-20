#pragma once
#include <Box2D/Dynamics/b2WorldCallbacks.h>
#ifdef HYPER_RAY_INDEX
#include "ray_index.hpp"
#endif
#ifdef HYPER_CHECK_RAYS
#include <cstdio>
#include <cstdlib>
#endif

/** Uma consulta por alvo. Mundo, origem e filtro ficam fixos durante a leitura dos vertices. */
class VertexVisibility final : public b2RayCastCallback {
    const physics_world_cache &physics;
    const si_scaling si;
    const vec2 origin;
    const b2Filter filter;
    b2Fixture *blocker = nullptr;

    bool ShouldRaycast(b2Fixture *fixture) override {
        return b2ContactFilter::ShouldCollide(&filter, &fixture->GetFilterData());
    }

    float32 ReportFixture(b2Fixture *fixture, const b2Vec2 &, const b2Vec2 &, float32) override {
        blocker = fixture;
        return 0.0f; // Basta saber se o segmento esta obstruido.
    }

    bool query(vec2 target) {
        const auto start = si.get_meters(origin);
        const auto end = si.get_meters(target);
        if (!((start - end).length_sq() > 0.f))
            return false;

        ++thread_physics_query_counters.ray_casts;
        // O obstaculo anterior e so um candidato. Testar de novo o segmento inteiro.
        if (blocker && blocker->GetShape()->GetChildCount() == 1) {
            b2RayCastOutput output;
            if (blocker->RayCast(&output, {b2Vec2(start), b2Vec2(end), 1.f}, 0))
                return true;
        }
        blocker = nullptr;
#ifdef HYPER_RAY_INDEX
        ray_index::Scope scope(this, filter);
#endif
        physics.get_b2world().RayCast(this, b2Vec2(start), b2Vec2(end));
        return blocker != nullptr;
    }

  public:
    VertexVisibility(const physics_world_cache &world, si_scaling scale, vec2 source, b2Filter mask)
        : physics(world), si(scale), origin(source), filter(mask) {}

    bool blocked(vec2 target) {
        const bool hit = query(target);
#ifdef HYPER_CHECK_RAYS
        if (hit != physics.ray_cast_px(si, origin, target, filter).hit) {
            std::fprintf(stderr, "Visibilidade divergente (%f,%f) -> (%f,%f)\n", origin.x, origin.y, target.x,
                         target.y);
            std::abort();
        }
#endif
        return hit;
    }
};
