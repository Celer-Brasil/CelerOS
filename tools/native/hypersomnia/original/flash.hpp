#pragma once
#include "flash_frame.hpp"
#include "generated/flash.inc"

namespace muzzle {
/** Luzes temporarias ligadas ao cano ate o fim do efeito ou a remocao da arma. */
struct System {
    temporary_light pool[32]{};
    unsigned cursor = 0;
    void capture(const_logic_step step) {
        for (const auto &msg : step.get_queue<messages::start_temporary_light>())
            pool[cursor++ % std::size(pool)] = msg.light;
    }
    void read(const cosmos &world, const SightQuery &view, const ActorView &camera, Lights &out) {
        out = {};
        if (!cursor)
            return;
        const vec2 origin(4 * std::clamp(camera.x / 4 - ViewW / 2, 0, view.width / 4 - ViewW),
                          4 * std::clamp(camera.y / 4 - ViewH / 2, 0, view.height / 4 - ViewH));
        auto project = [origin](vec2 p) {
            p = (p - origin) * 4.f;
            return SightPoint{short(std::round(p.x)), short(std::round(p.y))};
        };
        unsigned used = 0;
        for (auto &flash : pool) {
            if (flash.is_dead())
                continue;
            // O quadro entregue ao painel representa o fim deste passo de 30 Hz.
            flash.current_lifetime_ms += 1000.f / Hz;
            if (flash.is_dead())
                continue;
            auto &where = flash.positioning;
            auto pose = where.offset;
            if (where.target.is_set()) {
                const auto target = world[where.target];
                if (!target)
                    continue;
                pose = target.get_logic_transform() * pose;
            }
            auto light = flash.to_light_component();
            const float r = light.falloff.radius;
            const auto local = pose.pos - origin;
            if (r < 4 || local.x + r < 0 || local.y + r < 0 || local.x - r >= 4 * ViewW ||
                local.y - r >= 4 * ViewH)
                continue;
            visibility_request request;
            request.eye_transform = pose;
            request.filter =
                flash.cast_shadow ? predefined_queries::muzzle_light() : predefined_queries::light();
            request.queried_rect = light.calc_reach();
            auto &response = thread_local_visibility_response();
            visibility_system().calc_visibility(world, request, response);
            if (response.edges.empty())
                continue;
            if (out.count == std::size(out.data) || used + response.edges.size() > std::size(out.edges)) {
                ++out.overflow;
                continue;
            }
            for (auto &edge : response.edges)
                out.edges[used++] = {project(edge.first), project(edge.second)};
            const auto c = light.color;
            out.data[out.count++] = {project(pose.pos),
                                     uint16_t(std::round(r)),
                                     uint16_t((c.r >> 3) << 11 | (c.g >> 2) << 5 | (c.b >> 3)),
                                     uint16_t(used),
                                     uint16_t(std::clamp(int(c.a * light.falloff.intensity + .5f), 0, 255)),
                                     light.falloff.calc_core()};
        }
    }
};
} // namespace muzzle
