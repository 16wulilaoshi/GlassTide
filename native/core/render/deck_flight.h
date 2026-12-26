// An icon-sized launch and return for the control center only. The two DComp
// devices and pointer hit testing use exactly the same curves and QPC epoch.
#pragma once
#include <windows.h>
#include <dcomp.h>
#include <algorithm>
#include <cmath>

namespace atrium::deck {

struct Flight {
    struct Pose {
        float x, y, alpha;
    };
    static constexpr Pose folded{.095f, .038f, 0.f}, rest{1.f, 1.f, 1.f};
    static constexpr double kReturn = .205;
    static constexpr UINT kHideMs = 225; // final frame plus one composition interval
    LARGE_INTEGER start{};
    Pose from = folded;
    bool opening = true;

    // Polynomial with a specified initial velocity and zero end velocity.
    // The same coefficients go to DWM and the inverse mouse transform.
    struct Segment {
        double seconds;
        float a, b, c, d;
        Segment(double duration, float first, float last, float tangent) : seconds(duration), a(first)
        {
            const float h = float(duration), delta = last - first;
            b = tangent * delta / h;
            c = (3.f - 2.f * tangent) * delta / (h * h);
            d = (tangent - 2.f) * delta / (h * h * h);
        }
        float At(double secondsSinceStart) const
        {
            const float t = float(std::clamp(secondsSinceStart, 0., seconds));
            return a + t * (b + t * (c + t * d));
        }
        HRESULT Add(IDCompositionAnimation* animation, double offset) const
        {
            return animation->AddCubic(offset, a, b, c, d);
        }
    };
    struct Channel {
        Segment main;
        float peak, end;
        double settle;
        float At(double t) const
        {
            if (t < main.seconds)
                return main.At(t);
            if (t >= main.seconds + settle)
                return end;
            return Segment(settle, peak, end, 0.f).At(t - main.seconds);
        }
        bool Bind(IDCompositionAnimation* a, LARGE_INTEGER epoch) const
        {
            if (FAILED(a->SetAbsoluteBeginTime(epoch)) || FAILED(main.Add(a, 0)))
                return false;
            if (settle > 0 && FAILED(Segment(settle, peak, end, 0.f).Add(a, main.seconds)))
                return false;
            return SUCCEEDED(a->End(main.seconds + settle, end));
        }
    };
    Channel Axis(bool vertical) const
    {
        const float initial = vertical ? from.y : from.x;
        if (!opening) {
            const float last = vertical ? folded.y : folded.x;
            return {{kReturn, initial, last, vertical ? .64f : .33f}, last, last, 0.};
        }
        // Grow wide a little ahead of height. Limit overshoot to the shadow margin.
        const float peak = vertical ? 1.006f : 1.013f;
        return {{vertical ? .235 : .206, initial, peak, vertical ? 1.68f : 1.94f}, peak, 1.f, .126};
    }
    Channel Opacity() const
    {
        const float last = opening ? 1.f : 0.f;
        return {{opening ? .132 : kReturn, from.alpha, last, opening ? 2.25f : 0.f}, last, last, 0.};
    }
    Pose At(double t) const { return {Axis(false).At(t), Axis(true).At(t), Opacity().At(t)}; }
    static LARGE_INTEGER Now()
    {
        LARGE_INTEGER value{};
        QueryPerformanceCounter(&value);
        return value;
    }
    double Elapsed(LARGE_INTEGER now) const
    {
        static const double hz = [] { LARGE_INTEGER f{}; QueryPerformanceFrequency(&f); return double(f.QuadPart); }();
        return double(now.QuadPart - start.QuadPart) / hz;
    }
    void Begin(bool show, bool reverse, LARGE_INTEGER now)
    {
        from = reverse && start.QuadPart ? At(Elapsed(now)) : (show ? folded : rest);
        start = now;
        opening = show;
    }
    POINT ToLayout(POINT p, POINT origin, LARGE_INTEGER now) const
    {
        if (!start.QuadPart || !opening)
            return p;
        const double t = Elapsed(now);
        if (t >= .362)
            return p;
        const Pose k = At(t);
        return {origin.x + std::lround(float(p.x - origin.x) / k.x),
                origin.y + std::lround(float(p.y - origin.y) / k.y)};
    }
};

} // namespace atrium::deck
