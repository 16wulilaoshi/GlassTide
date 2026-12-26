// Pointer light for the deck's glass. All motion is in page DIPs; only the
// brushes and the shared analytic corner masks use physical pixels.
#pragma once

#include "ui/surface.h"
#include "ui/deck_elastic.h"
#include "ui/deck_neck_mask.h"
#include "render/continuous_corners.h"

#include <algorithm>
#include <cmath>

namespace atrium::deck {

struct Liquid {
    void Update(Canvas& c, D2D1_POINT_2F point, bool inside, bool down, int lifted)
    {
        // Don't integrate an idle interval as motion at a newly arrived point.
        const double elapsed = c.now - lastMs_;
        const float dt = elapsed > 0 && elapsed < 100 ? float(elapsed * .001) : 1.f / 120.f;
        lastMs_ = c.now;
        bool moving = false;
        auto follow = [&](float& x, float target, float speed, float epsilon) {
            x += (target - x) * (1.f - std::exp(-speed * dt));
            if (std::abs(x - target) < epsilon)
                x = target;
            else
                moving = true;
        };

        if (inside) {
            if (light_ == 0 || std::hypot(point.x - centre_.x, point.y - centre_.y) > 145.f)
                centre_ = point;
            follow(centre_.x, point.x, 38.f, .16f);
            follow(centre_.y, point.y, 38.f, .16f);
            // On white glass it is the shaded lip, not more white, that reads.
            const auto sample = D2D1::RectF(point.x - 12, point.y - 12, point.x + 12, point.y + 12);
            follow(bright_, c.DarkAt(sample), 19.f, .01f);
        }
        follow(light_, inside ? 1.f : 0.f, inside ? 26.f : 17.f, .004f);

        // Exact damped spring. The contact stays on the original tile, so a
        // slider drag cannot depress the shortcuts that the pointer crosses.
        if (down && (!down_ || (lifted >= 0 && lifted != lifted_))) {
            lifted_ = lifted;
            armed_ = inside;
            contact_ = point;
            if (armed_)
                velocity_ = 7.f; // even a very short tap has a visible response
        }
        down_ = down;
        const float target = armed_ && down && inside ? 1.f : 0.f;
        deforming_ = pressure_ != target || velocity_ != 0;
        if (deforming_) {
            constexpr float decay = 18.f, wave = 23.f;
            const float e = std::exp(-decay * dt), a = std::cos(wave * dt), b = std::sin(wave * dt) / wave;
            const float x = pressure_ - target;
            pressure_ = target + e * (x * a + (velocity_ + decay * x) * b);
            velocity_ = e * (velocity_ * a - (decay * velocity_ + (decay * decay + wave * wave) * x) * b);
            if (std::abs(pressure_ - target) < .004f && std::abs(velocity_) < .12f)
                pressure_ = target, velocity_ = 0;
            else
                moving = true;
        }
        if (moving)
            c.Continue();
    }

    bool Deforming() const { return deforming_; }

    enum class Pass { Board, Tile, Coating };
    template<class Drop>
    [[nodiscard]] NeckMask::Layer Mask(Canvas& c, const Drop& drop, int index, D2D1_RECT_F raw, Pass pass = Pass::Board)
    {
        if (index < 0 || c.panel)
            return NeckMask::Layer{};
        const float influence = drop.Influence(index);
        if (influence <= .001f)
            return NeckMask::Layer{};
        const auto shown = pass == Pass::Board ? raw : Lens(raw, index, lifted_ >= 0);
        return neck_.Push(c, raw, shown, drop.Center(), drop.Radius(), drop.Melt(), influence, pass == Pass::Coating);
    }

    D2D1_RECT_F Lens(D2D1_RECT_F r, int index, bool editing) const
    {
        if (editing && (index != lifted_ || lifted_ < 0))
            return r;
        if (!editing && lifted_ >= 0)
            return r;
        return ElasticLens(r, editing ? pressure_ : Pressure(r), editing ? centre_ : contact_, centre_, editing);
    }

    // Map artwork, ink and the fill as one unit. Performing layout on the
    // uncompressed bounds avoids changing responsive breakpoints mid-press.
    static bool BeginLens(Canvas& c, D2D1_RECT_F raw, D2D1_RECT_F shown)
    {
        if (raw.left == shown.left && raw.top == shown.top && raw.right == shown.right && raw.bottom == shown.bottom)
            return false;
        const float sx = (shown.right - shown.left) / (raw.right - raw.left);
        const float sy = (shown.bottom - shown.top) / (raw.bottom - raw.top);
        c.BeginGroup(1.f, 1.f, 0, 0);
        D2D1_MATRIX_3X2_F base;
        c.D2D()->GetTransform(&base);
        const auto local = D2D1::Matrix3x2F::Scale(sx, sy, D2D1::Point2F(raw.left*c.scale, raw.top*c.scale)) *
                           D2D1::Matrix3x2F::Translation((shown.left-raw.left)*c.scale, (shown.top-raw.top)*c.scale);
        c.D2D()->SetTransform(local * base);
        return true;
    }

    // Circular toolbar buttons use a uniform squeeze.
    float Scale(D2D1_RECT_F bounds) const
    {
        const float span = std::max(bounds.right - bounds.left, bounds.bottom - bounds.top);
        return span > 0 ? 1.f - Pressure(bounds) * std::min(.046f, 3.6f / span) : 1.f;
    }

    void Paint(Canvas& c, D2D1_RECT_F bounds, float radius)
    {
        if (light_ == 0 || bounds.left >= bounds.right || bounds.top >= bounds.bottom || c.scale <= 0)
            return;
        const float dx = centre_.x - std::clamp(centre_.x, bounds.left, bounds.right);
        const float dy = centre_.y - std::clamp(centre_.y, bounds.top, bounds.bottom);
        if (dx * dx + dy * dy >= 72.f * 72.f)
            return;
        auto* dc = c.D2D();
        if (!dc || !Prepare(dc))
            return;

        const float nearEdge = 1.f - std::sqrt(dx * dx + dy * dy) / 72.f;
        const float glow = light_ * nearEdge * nearEdge * (3.f - 2.f * nearEdge);
        const float press = Pressure(bounds);
        const float s = c.scale;
        const auto rect = c.Px(bounds);
        const auto pass = [&](ID2D1RadialGradientBrush* brush, float x, float y, float rx, float ry, float opacity, float widthPx) {
            if (opacity < .003f)
                return;
            brush->SetCenter(D2D1::Point2F((centre_.x + x) * s, (centre_.y + y) * s));
            brush->SetRadiusX(rx * s);
            brush->SetRadiusY(ry * s);
            brush->SetOpacity(opacity);
            PaintContinuousRect(dc, rect, radius * s, brush, widthPx);
        };
        // A soft pair of offset lobes implies a displaced reflection. Pull
        // them together on contact; let the damped return open the lens again.
        const float shift = 1.f - .54f * press;
        const float body = glow * nearEdge * nearEdge;
        pass(shade_.get(), 13 * shift, 16 * shift, 79, 64, body * (.032f + .05f * bright_ + .055f * press), 0);
        pass(shine_.get(), -9 * shift, -13 * shift, 74 - 11 * press, 56 - 8 * press, body * (.087f - .032f * bright_ + .044f * press), 0);

        // Fixed stroke widths reuse the G3 edge stamps while the light moves.
        // Both strokes are inset, so the effect never spills into the gaps.
        pass(shade_.get(), 7, 9, 109, 98, glow * (.054f + .115f * bright_ + .055f * press), std::max(2.f, 2.45f * s));
        pass(shine_.get(), -4 * shift, -6 * shift, 109, 99, glow * (.48f - .12f * bright_ + .13f * press), std::max(1.f, 1.05f * s));
    }

private:
    NeckMask neck_;

    float Pressure(D2D1_RECT_F r) const
    {
        return contact_.x >= r.left && contact_.x < r.right && contact_.y >= r.top && contact_.y < r.bottom
                   ? std::clamp(pressure_, -.12f, 1.12f) : 0.f;
    }

    using Radial = winrt::com_ptr<ID2D1RadialGradientBrush>;

    bool Prepare(ID2D1DeviceContext* dc)
    {
        // Brushes belong to a D2D resource domain, not to a particular DPI or
        // tile. Rebuild on device loss, never per mouse move or per card.
        winrt::com_ptr<ID2D1Device> device;
        dc->GetDevice(device.put());
        if (device.get() == device_.get() && shine_ && shade_)
            return true;
        device_ = device;
        auto make = [&](Radial& brush, UINT32 rgb) {
            brush = nullptr;
            const D2D1_GRADIENT_STOP stops[] = {{0.f, D2D1::ColorF(rgb)}, {.21f, D2D1::ColorF(rgb, .88f)},
                                                {.55f, D2D1::ColorF(rgb, .38f)}, {.82f, D2D1::ColorF(rgb, .07f)},
                                                {1.f, D2D1::ColorF(rgb, 0.f)}};
            winrt::com_ptr<ID2D1GradientStopCollection> ramp;
            const auto props = D2D1::RadialGradientBrushProperties({}, {}, 1.f, 1.f);
            return SUCCEEDED(dc->CreateGradientStopCollection(stops, 5, ramp.put())) &&
                   SUCCEEDED(dc->CreateRadialGradientBrush(props, ramp.get(), brush.put()));
        };
        return make(shine_, 0xECF9FF) && make(shade_, 0x132849);
    }

    winrt::com_ptr<ID2D1Device> device_;
    Radial shine_, shade_;
    D2D1_POINT_2F centre_{}, contact_{};
    double lastMs_ = 0;
    float light_ = 0, bright_ = 0, pressure_ = 0, velocity_ = 0;
    int lifted_ = -1;
    bool down_ = false, armed_ = false, deforming_ = false;
};

} // namespace atrium::deck
