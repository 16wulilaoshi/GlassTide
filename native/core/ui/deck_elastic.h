// Distort only the displayed lens. Logical cells, thresholds and finger-sized
// targets are stable under pressure, particularly while scrubbing a track.
#pragma once
#include <d2d1.h>
#include <algorithm>
#include <cmath>

namespace atrium::deck {

inline D2D1_RECT_F ElasticLens(D2D1_RECT_F r, float pressure, D2D1_POINT_2F contact, D2D1_POINT_2F pointer, bool lifted)
{
    if (pressure == 0)
        return r;
    const float w = r.right - r.left, h = r.bottom - r.top;
    if (w < 12 || h < 12)
        return r;
    const float p = std::clamp(pressure, -.15f, 1.12f);
    const float x = (r.left + r.right) * .5f, y = (r.top + r.bottom) * .5f;
    // The near edge gives a little more under a fingertip. A moving finger
    // stretches the leading edge, with the cross axis kept under tension.
    const auto pull = [&](float at, float mid, float point, float extent) {
        const float offset = (at - mid) / (extent * .5f);
        const float follow = (point - at) / 42.f;
        return std::clamp(lifted ? offset : .52f * offset + follow, -1.f, 1.f);
    };
    const float px = pull(contact.x, x, pointer.x, w), py = pull(contact.y, y, pointer.y, h);
    const float sx = std::min(3.4f, w * .029f) * p * (1.f - .38f * std::abs(px));
    const float sy = std::min(4.f, h * .044f) * p * (1.f - .34f * std::abs(py));
    const float dx = .86f * sx * px, dy = .86f * sy * py;
    return {r.left + sx + dx, r.top + sy + dy, r.right - sx + dx, r.bottom - sy + dy};
}

} // namespace atrium::deck
