// Local capillary bridge between two visible control-center tiles. This only
// edits the glass submission: hit testing, grid cells and D2D items stay separate.
#pragma once

#include "ui/surface.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace atrium::deck {

class Droplet {
    using Point = D2D1_POINT_2F;
    using Rect = D2D1_RECT_F;
    struct Pair {
        int a = -1, b = -1;
        bool operator==(const Pair&) const = default;
        bool Valid() const { return a >= 0 && b > a; }
    };
    struct Contact {
        Pair ids;
        Point point{};
        Point normal{};
        float target = 0, score = -1e6f, gap = 0;
    };
    // Exact step of x'' + 2*z*w*x' + w*w*(x-goal) = 0 (under-damped).
    // Keep the velocity across reversals; no frame-count-based easing.
    struct Spring {
        float x = 0, v = 0;
        bool Step(float goal, float omega, float z, float dt, float epsilon)
        {
            const float a = omega*z, b = omega*std::sqrt(1.f-z*z);
            const float e = std::exp(-a*dt), c = std::cos(b*dt), s = std::sin(b*dt)/b;
            const float d = x-goal;
            x = goal + e*(d*c + (v+a*d)*s);
            v = e*(v*c - (a*v+omega*omega*d)*s);
            if (std::abs(x-goal) > epsilon || std::abs(v) > epsilon*omega)
                return true;
            x = goal;
            v = 0;
            return false;
        }
    };
    Pair pair_{};
    Point centre_{};
    Spring fill_, stretch_, cx_, cy_;
    double lastMs_ = -1;
    size_t page_ = 0;
    float gap_ = 0;
    bool attached_ = false;

    static float Ease(float t) { return t * t * (3.f - 2.f * t); }
    static float Fall(float x, float full, float gone)
    {
        return 1.f - Ease(std::clamp((x - full) / (gone - full), 0.f, 1.f));
    }
    // The centreline of a rounded rectangle is its box inset by its radius.
    // Project onto the overlapping interval: the neck can glide along a long
    // flat edge, whereas between circular buttons it stays on their common axis.
    static void Axis(float a0, float a1, float b0, float b1, float mouse, float& a, float& b)
    {
        if (a1 < b0)
            a = a1, b = b0;
        else if (b1 < a0)
            a = a0, b = b1;
        else
            a = b = std::clamp(mouse, std::max(a0, b0), std::min(a1, b1));
    }
    static Contact Between(const ShapeDip& a, const ShapeDip& b, Point pointer, bool dragging, bool retained)
    {
        const Rect ar = a.rect, br = b.rect;
        const float ra = std::min(a.radius, .5f * std::min(ar.right-ar.left, ar.bottom-ar.top));
        const float rb = std::min(b.radius, .5f * std::min(br.right-br.left, br.bottom-br.top));
        if (ra <= 0 || rb <= 0)
            return {};
        Point p{}, q{};
        Axis(ar.left+ra, ar.right-ra, br.left+rb, br.right-rb, pointer.x, p.x, q.x);
        Axis(ar.top+ra, ar.bottom-ra, br.top+rb, br.bottom-rb, pointer.y, p.y, q.y);
        const float dx = q.x - p.x, dy = q.y - p.y, len = std::hypot(dx, dy);
        const float gap = len - ra - rb;
        if (len < .01f || gap > 32 || gap < -28)
            return {};
        const float nx = dx / len, ny = dy / len;
        const Point mid{p.x + nx * (ra + gap * .5f), p.y + ny * (ra + gap * .5f)};
        const float u = pointer.x - mid.x, v = pointer.y - mid.y;
        const float across = std::abs(u * nx + v * ny);
        const float along = std::abs(v * nx - u * ny);
        // Score visible contours, not bounding boxes: diagonal corners must
        // not join across a large empty hole. One pair only, never a chain.
        Contact result;
        result.ids = {std::min(a.deckIndex,b.deckIndex), std::max(a.deckIndex,b.deckIndex)};
        result.point = mid;
        result.normal = {nx,ny};
        result.gap = gap;
        // An existing filament can stretch beyond its capture distance.
        // A new pair cannot nucleate across a wide gap.
        const float reach = retained ? 30.f : 22.f;
        const float reachable = Fall(gap, retained ? 25.f : (dragging ? 16.f : 12.f), reach) * Fall(-gap, 9.f, 26.f);
        if (dragging) {
            result.target = reachable;
            result.score = 2.f * reachable - std::abs(gap) * .036f - std::min(150.f, std::hypot(u,v)) * .0035f;
        } else {
            result.target = reachable * Fall(across, 9.f, 31.f) * Fall(along, 11.f, 41.f);
            result.score = result.target - .008f * (across + along);
        }
        return result;
    }
    void PairGlass(std::vector<ShapeDip>& shapes) const
    {
        size_t low = shapes.size(), high = low;
        for (size_t i = 0; i < shapes.size(); ++i) {
            if (shapes[i].deckIndex == pair_.a || shapes[i].deckIndex == pair_.b) {
                if (low == shapes.size())
                    low = i;
                else
                    high = i;
            }
        }
        if (high == shapes.size())
            return;
        const auto& a = shapes[low];
        const auto& b = shapes[high];
        const Rect bounds{std::min(a.rect.left, b.rect.left), std::min(a.rect.top, b.rect.top),
                          std::max(a.rect.right, b.rect.right), std::max(a.rect.bottom, b.rect.bottom)};
        ShapeDip lens{bounds, std::min(a.radius,b.radius)};
        for (const auto* item : {&a, &b}) {
            const float r = item->radius;
            lens.parts.push_back({item->rect, {r, r, r, r}});
        }
        lens.melt = Melt();
        lens.neckX = centre_.x;
        lens.neckY = centre_.y;
        lens.neckRadius = Radius();
        lens.neckBlend = Blend();
        // Retain the foreground tile's z-order, never redraw two original
        // lenses underneath the union (that would leave a seam and shadows).
        shapes[high] = std::move(lens);
        shapes.erase(shapes.begin() + low);
    }

public:
    float Blend() const { return std::clamp(fill_.x, 0.f, 1.f); }
    float Influence(int index) const { return index >= 0 && (index == pair_.a || index == pair_.b) ? Blend() : 0.f; }
    float Radius() const
    {
        // Stretch trades width for length. Residual momentum briefly fattens
        // the neck again as the two surfaces move back together.
        return std::clamp(40.f + 19.f*fill_.x - 18.f*stretch_.x, 32.f, 65.f);
    }
    float Melt() const
    {
        // The two SDFs touch at k = 2*gap. While pulling an established
        // bridge, preserve just a thin filament before capillary break-up.
        const float k = std::max(46.f - 10.f*stretch_.x, 2.f*std::min(gap_,27.f) + 4.f);
        return k*std::clamp(fill_.x, 0.f, 1.08f);
    }
    Point Center() const { return centre_; }

    // Advance once per frame. Returns true only while another frame is due,
    // even when the cursor remains over a fully coalesced pair indefinitely.
    bool Advance(std::vector<ShapeDip>& shapes, Point point, bool inside, int moving, size_t page, double now, int feel = 1)
    {
        if (page != page_ || now < lastMs_) {
            *this = {};
            page_ = page;
        }
        const bool dragging = moving >= 0;
        const bool sample = lastMs_ >= 0 && now-lastMs_ <= 100;
        const float dt = float(sample ? std::clamp(now-lastMs_, 0., 100.) : 12.) * .001f;
        lastMs_ = now;
        Contact best, active;
        if (!inside && !pair_.Valid())
            return false;
        for (size_t i = 0; i < shapes.size(); ++i) {
            const auto& a = shapes[i];
            if (a.deckIndex < 0)
                continue;
            for (size_t j = i+1; j < shapes.size(); ++j) {
                const auto& b = shapes[j];
                if (b.deckIndex < 0 || a.deckIndex == b.deckIndex)
                    continue;
                const bool eligible = !dragging || moving == a.deckIndex || moving == b.deckIndex;
                if (!eligible && (!Influence(a.deckIndex) || !Influence(b.deckIndex)))
                    continue;
                const bool retained = attached_ && Influence(a.deckIndex) && Influence(b.deckIndex);
                auto contact = Between(a,b,point,dragging,retained);
                if (!contact.ids.Valid())
                    continue;
                if (pair_ == contact.ids) {
                    contact.score += dragging ? .17f : .095f; // hysteresis at a three-way junction
                    active = contact;
                }
                if (inside && eligible && contact.target > .025f && contact.score > best.score)
                    best = contact;
            }
        }
        if (!active.ids.Valid())
            ClearContact();
        const bool change = best.ids.Valid() && pair_.Valid() && best.ids != pair_;
        if (!pair_.Valid() && best.ids.Valid()) {
            pair_ = best.ids;
            centre_ = best.point;
            cx_ = {best.point.x};
            cy_ = {best.point.y};
            gap_ = best.gap;
            active = best;
        }
        if (!pair_.Valid())
            return false;

        // Raising viscosity lowers the natural frequency; all rates are in
        // seconds. Release remains brisk even when changing target midway.
        const float rate = feel == 0 ? 1.32f : feel == 2 ? .76f : 1.f;
        const float goal = best.ids == pair_ ? best.target : 0.f;
        if (goal == 0)
            fill_.v = std::min(0.f,fill_.v);
        bool animating = fill_.Step(goal, change ? 66.f : (goal == 0 ? 36.f : 33.f)*rate,
                                    goal == 0 ? .78f : .69f, dt, .0025f);
        if (fill_.x <= .0025f && goal == 0) {
            ClearContact();
            return best.ids.Valid();
        }
        const float speed = sample && dt > 0 ? (active.gap-gap_)/dt : 0;
        gap_ = active.gap;
        if (gap_ > 29 || goal == 0)
            attached_ = false;
        else if (Melt() > 2.f*gap_ + 1)
            attached_ = true;

        const float length = std::clamp((gap_-10.f)/17.f, 0.f, 1.f);
        const float tension = std::clamp(.83f*length + std::clamp(speed/510.f,-.42f,.75f), -.3f, 1.15f);
        animating |= stretch_.Step(tension, 42.f*rate, .59f, dt, .003f);
        // A sliding wet edge trails the pointer along the tangent. Limit
        // normal lag so that both ends remain anchored during fast pulls.
        const Point to = inside && !change ? active.point : centre_;
        animating |= cx_.Step(to.x, 48.f*rate, .76f, dt, .1f);
        animating |= cy_.Step(to.y, 48.f*rate, .76f, dt, .1f);
        const auto n = active.normal;
        const float dx = cx_.x-to.x, dy = cy_.x-to.y;
        const float normal = std::clamp(dx*n.x+dy*n.y, -1.75f, 1.75f);
        const float tangent = -dx*n.y+dy*n.x;
        centre_ = {to.x+normal*n.x-tangent*n.y, to.y+normal*n.y+tangent*n.x};
        if (Blend() > .001f)
            PairGlass(shapes);
        return animating;
    }
private:
    void ClearContact()
    {
        pair_ = {};
        fill_ = stretch_ = {};
        attached_ = false;
    }
};

} // namespace atrium::deck
