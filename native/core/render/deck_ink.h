// Readability policy for the clear control center. Uses the compositor's
// existing luminance grid, never a separate screen capture.
#pragma once
#include <algorithm>
#include <cstddef>
#include <span>

namespace atrium::deck::ink {

// Hysteresis accounts for the small white highlight on top of the glass.
constexpr bool Dark(float luma, bool wasDark)
{
    return wasDark ? luma >= .41f : luma > .47f;
}

// Throttle publications, not changes: a playing video must not starve updates.
constexpr bool Wait(bool pending, int lastInk, double now, double published)
{
    return pending && lastInk >= 0 && now - published < 100.0;
}

struct Choice {
    bool dark, mixed;
};

// Weigh only the actual ink bounds, not the empty space in an alignment box.
// A sliver of a cell along a glyph must not overrule the rest of its area.
inline Choice Sample(std::span<const float> grid, int w, int h, float dx, float dy,
                     float left, float top, float right, float bottom, bool fallback)
{
    if (w <= 0 || h <= 0 || !(dx > 0 && dy > 0 && right > left && bottom > top) ||
        grid.size() != size_t(w) * size_t(h))
        return {fallback, false};
    const auto index = [](float x, float cell, int n) { return int(std::clamp(x / cell, 0.f, float(n - 1))); };
    const int x0 = index(left, dx, w), x1 = index(right, dx, w);
    const int y0 = index(top, dy, h), y1 = index(bottom, dy, h);
    float area = 0, bright = 0;
    for (int y = y0; y <= y1; ++y) {
        const float sy = std::min(bottom, (y + 1) * dy) - std::max(top, y * dy);
        for (int x = x0; x <= x1; ++x) {
            const float sx = std::min(right, (x + 1) * dx) - std::max(left, x * dx);
            if (sx <= 0 || sy <= 0)
                continue;
            area += sx * sy;
            bright += sx * sy * grid[size_t(y) * size_t(w) + size_t(x)];
        }
    }
    if (!(area > 0))
        return {fallback, false};
    const float share = bright / area;
    return {share >= .5f, share > .07f && share < .93f};
}

} // namespace atrium::deck::ink
