#pragma once
#include "bridge.hpp"
#include "game/detail/crosshair_math.hpp"
#include "game/enums/filters.h"
#include "game/stateless_systems/visibility_system.h"
#include "augs/math/sector_aabb.h"
#include <cstring>

// O Cosmos calcula as sombras. No lugar do shader, recortamos os segmentos
// contra os dois lados do campo de visao antes de transferir o leque.
struct SightQuery {
    int width, height;
    explicit SightQuery(const Level &level) : width(level.width), height(level.height) {}
    static bool trim(vec2 &a, vec2 &b, vec2 normal) {
        const float da = normal.cross(a), db = normal.cross(b);
        if (da < 0 && db < 0)
            return false;
        if ((da < 0) != (db < 0)) {
            vec2 intersection = a + (b - a) * (da / (da - db));
            (da < 0 ? a : b) = intersection;
        }
        return true;
    }
    void solve(const cosmos &world, entity_id viewer, transformr eye, vec2 direction,
               const fog_of_war_settings &fog, Sight &out) const {
        out.count = out.overflow = 0;
        out.active = fog.is_enabled();
        if (!out.active)
            return;
        const int x = std::clamp(int(eye.pos.x) / 4 - ViewW / 2, 0, width / 4 - ViewW);
        const int y = std::clamp(int(eye.pos.y) / 4 - ViewH / 2, 0, height / 4 - ViewH);
        const vec2 origin(x * 4, y * 4);
        auto project = [origin](vec2 p) {
            p = (p - origin) * 4.f;
            return SightPoint{short(std::round(p.x)), short(std::round(p.y))};
        };
        out.eye = project(eye.pos);
        const auto size = fog.get_real_size();
        auto needed = ltrb::center_and_size(eye.pos, size);
        if (!needed.clip_by(ltrb(origin, vec2(ViewW * 4, ViewH * 4))))
            return;
        auto bounds = augs::calc_sector_within_rect_aabb(eye.pos, direction, fog.angle / 2 + 3, needed);
        bounds.contain(ltrb::center_and_size(eye.pos, vec2::square(128.f)));
        visibility_request request;
        request.eye_transform = eye;
        request.filter = predefined_queries::line_of_sight();
        request.queried_rect = size;
        request.only_within = bounds;
        request.subject = viewer;
        auto &response = thread_local_visibility_response();
        visibility_system().calc_visibility(world, request, response);
        auto sector = [&](float start, float end) {
            const vec2 left = vec2(direction).rotate(start), right = -vec2(direction).rotate(end);
            for (const auto &edge : response.edges) {
                vec2 a = edge.first - eye.pos, b = edge.second - eye.pos;
                if (!trim(a, b, left) || !trim(a, b, right))
                    continue;
                if (out.count == MaxSight) {
                    out.overflow = 1;
                    return;
                }
                out.edges[out.count++] = {project(eye.pos + a), project(eye.pos + b)};
            }
        };
        const auto half = fog.angle / 2;
        if (half > 90) {
            sector(-half, 0);
            sector(0, half);
        } else
            sector(-half, half);
    }

    // Geometria estatica durante a partida. Qualquer deslocamento de um
    // movel no quadro invalida a consulta, mesmo com o jogador parado.
    Sight cached{};
    MovingBody bodies[MaxMovers];
    unsigned count = 0, round = 0;
    vec2 previous, look;
    entity_id subject;
    void read(const cosmos &world, entity_id viewer, const fog_of_war_settings &fog, Frame &frame,
              unsigned subjectIndex = 0) {
        auto h = world[viewer];
        frame.aimX = frame.aimY = 0;
        if (!h || subjectIndex >= frame.actors || frame.actor[subjectIndex].hp <= 0) {
            cached.active = frame.sight.active = 0;
            frame.sight.count = frame.sight.overflow = 0;
            return;
        }
        auto displacement = ::calc_crosshair_displacement(h);
        frame.aimX = short(displacement.x);
        frame.aimY = short(displacement.y);
        auto eye = h.get_logic_transform();
        vec2 dir = ::calc_look_direction(h).normalize();
        const auto bytes = frame.moving * sizeof(MovingBody);
        if (!cached.active || subject != viewer || round != frame.round || previous != eye.pos ||
            look != dir || count != frame.moving || std::memcmp(bodies, frame.bodies, bytes)) {
            solve(world, viewer, eye, dir, fog, cached);
            previous = eye.pos;
            look = dir;
            count = frame.moving;
            subject = viewer;
            round = frame.round;
            std::memcpy(bodies, frame.bodies, bytes);
        }
        std::memcpy(&frame.sight, &cached, offsetof(Sight, edges) + cached.count * sizeof(SightEdge));
    }
};
