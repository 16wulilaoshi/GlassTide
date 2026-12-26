// The glass shader joins two outlines. Remove only the D2D ornament at the
// join, before drawing icons, labels or handles. Never erase the scene below.
#pragma once

#include "ui/surface.h"
#include <algorithm>
#include <cmath>

namespace atrium::deck {

class NeckMask {
public:
    struct Layer {
        explicit Layer(ID2D1DeviceContext* dc = nullptr) : dc_(dc) {}
        Layer(const Layer&) = delete;
        Layer& operator=(const Layer&) = delete;
        ~Layer()
        {
            if (dc_)
                dc_->PopLayer();
        }

    private:
        ID2D1DeviceContext* dc_;
    };

    // raw is the tile's drawing space; shown is its actual glass boundary.
    // The layer inherits the current page and elastic-lens transforms, so
    // inverse-map the shared contact point and both radii into that space.
    [[nodiscard]] Layer Push(Canvas& c, D2D1_RECT_F raw, D2D1_RECT_F shown, D2D1_POINT_2F contact,
                             float support, float melt, float influence, bool material)
    {
        auto* dc = c.D2D();
        const float w = shown.right - shown.left, h = shown.bottom - shown.top;
        if (!dc || w <= 0 || h <= 0 || support <= 0 || melt <= .01f || influence <= .001f)
            return Layer{};
        const float radius = std::min(support, .72f * std::min(w, h));
        const float dx = contact.x - std::clamp(contact.x, shown.left, shown.right);
        const float dy = contact.y - std::clamp(contact.y, shown.top, shown.bottom);
        if (dx * dx + dy * dy >= radius * radius)
            return Layer{};

        // A painted state (white level, active switch) must still be readable.
        // The ornamental strokes themselves should disappear at full contact.
        const float t = std::clamp(influence, 0.f, 1.f);
        const float strength = t * (2.f - t) * (material ? .56f : 1.f);
        auto& slot = material ? coating_ : rim_;
        if (!slot.Prepare(dc, strength))
            return Layer{};

        const float sx = (raw.right - raw.left) / w, sy = (raw.bottom - raw.top) / h;
        const float x = raw.left + (contact.x - shown.left) * sx, y = raw.top + (contact.y - shown.top) * sy;
        slot.mask->SetCenter(D2D1::Point2F(x * c.scale, y * c.scale));
        slot.mask->SetRadiusX(radius * sx * c.scale);
        slot.mask->SetRadiusY(radius * sy * c.scale);
        // Bound the transient layer to a single tile. Keep the fractional
        // antialiasing fringe at the outer edge of the continuous corner mask.
        auto bounds = c.Px(raw);
        bounds.left -= 2;
        bounds.top -= 2;
        bounds.right += 2;
        bounds.bottom += 2;
        dc->PushLayer(D2D1::LayerParameters1(bounds, nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,
                                             D2D1::IdentityMatrix(), 1.f, slot.mask.get()), nullptr);
        return Layer{dc};
    }

private:
    // Reuse across both tiles, decoration passes and stationary frames. No
    // allocation or D2D state change on the ordinary, non-fusing path.
    struct Ramp {
        winrt::com_ptr<ID2D1Device> device;
        winrt::com_ptr<ID2D1RadialGradientBrush> mask;
        float depth = -1.f;

        bool Prepare(ID2D1DeviceContext* dc, float strength)
        {
            winrt::com_ptr<ID2D1Device> current;
            dc->GetDevice(current.put());
            if (mask && current.get() == device.get() && std::abs(depth - strength) < .002f)
                return true;
            const auto alpha = [&](float weight) { return D2D1::ColorF(0xFFFFFF, 1.f - weight * strength); };
            const D2D1_GRADIENT_STOP stops[] = {{0.f, alpha(1)}, {.35f, alpha(1)}, {.52f, alpha(.94f)},
                                                {.67f, alpha(.68f)}, {.82f, alpha(.24f)}, {.94f, alpha(.025f)}, {1.f, alpha(0)}};
            winrt::com_ptr<ID2D1GradientStopCollection> ramp;
            mask = nullptr;
            if (FAILED(dc->CreateGradientStopCollection(stops, 7, ramp.put())) ||
                FAILED(dc->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties({}, {}, 1.f, 1.f), ramp.get(), mask.put())))
                return false;
            device = current;
            depth = strength;
            return true;
        }
    };
    Ramp rim_, coating_;
};

} // namespace atrium::deck
