#pragma once
#include "../../tools/native/common/celer_app.h"

// Reuse the one Kui snapshot taken by the app loop. Chrome can consume the
// primary contact without taking any of the remaining contacts with it.
template<class Point>
static bool nativeTouchExit(CelerAppFrameTouches &api, const Point *points,
                            unsigned count, bool primaryVisible) {
    auto &frame = api.assets.jobs.base;
    const bool multi = api.requestTouches == CELER_APP_TOUCH_V1;
    if (!multi && count > 1) return true;
    const unsigned skip = count && !primaryVisible ? 1 : 0;
    const unsigned visible = count - skip;
    if (multi && visible == 2) {
        auto center = [&](const Point &p) {
            return p.x >= frame.width / 3 && p.x < 2 * frame.width / 3 &&
                   p.y >= frame.height / 3 && p.y < 2 * frame.height / 3;
        };
        if (center(points[skip]) && center(points[skip+1])) return true;
    }
    api.touchCount = visible;
    for (unsigned i = 0; i < visible; ++i) {
        const auto &p = points[i+skip];
        api.touches[i] = {p.x, p.y, p.id, p.size};
    }
    frame.touchX = visible ? int(api.touches[0].x) : -1;
    frame.touchY = visible ? int(api.touches[0].y) : -1;
    return false;
}
