// One display-only spring per tile. Grid placement and saved cells never
// depend on frame rate or on an animation's intermediate rectangle.
#pragma once

#include "ui/deck_layout.h"
#include <algorithm>
#include <cmath>

namespace atrium::deck
{
struct TileMotion
{
    Rect frame{}, goal{}, velocity{};
    double lastMs = 0;
    bool visible = false;

    // Called once per painted frame. Follow a captured pointer 1:1. For
    // displaced tiles and drop snapping, first sample the previous trajectory
    // at 'now', then retarget without losing position or velocity.
    bool Advance(Rect target, double now, bool captured)
    {
        if (!visible || captured || now < lastMs)
        {
            frame = goal = target;
            velocity = {};
            lastMs = now;
            visible = true;
            return false;
        }
        constexpr float rate = 39.f;
        const float dt = float(std::min(now - lastMs, 350.) * .001);
        lastMs = now;
        const float e = std::exp(-rate * dt);
        bool moving = false;
        auto advance = [&](float &x, float &v, float prior, float next) {
            const float error = x - prior, b = v + rate * error;
            x = prior + (error + b * dt) * e;
            v = (v - rate * b * dt) * e;
            if (std::abs(x - next) < .065f && std::abs(v) < 3.f)
                x = next, v = 0;
            else
                moving = true;
        };
        advance(frame.left, velocity.left, goal.left, target.left);
        advance(frame.top, velocity.top, goal.top, target.top);
        advance(frame.right, velocity.right, goal.right, target.right);
        advance(frame.bottom, velocity.bottom, goal.bottom, target.bottom);
        goal = target;
        return moving;
    }
};

// The compact capsule and expanded card have different corner radii. Blend
// those with the actual size, not with a rounded, future cell count.
inline float TileRadius(Rect r)
{
    const float side = std::min(r.right - r.left, r.bottom - r.top);
    const float t = std::clamp((side - kDiameter) / kStep, 0.f, 1.f);
    return kDiameter * .5f + (32.f - kDiameter * .5f) * t * t * (3.f - 2.f * t);
}
} // namespace atrium::deck
