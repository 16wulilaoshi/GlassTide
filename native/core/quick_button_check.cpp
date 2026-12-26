// Read-only smoke test against this Explorer build, plus pure gesture tests.
// No real mouse input is emitted, and no UI Automation action is invoked.
#include "shell/quick_button.h"
#include "render/deck_flight.h"
#include "ui/deck_elastic.h"
#include <winrt/base.h>
#include <objbase.h>
#include <cstdio>
#include <cstring>
#include <initializer_list>
using namespace atrium::quick;
static POINT Middle(RECT r) { return {(r.left+r.right)/2, (r.top+r.bottom)/2}; }

static bool CheckHover()
{
    Hover hover;
    constexpr RECT pair{-80, 30, -10, 60};
    constexpr POINT network{-60, 45}, volume{-24, 45}, gap{-45, 45}, outside{-10, 45};
    // Nothing before 500 ms, then exactly one open for the shared visit.
    for (ULONGLONG t = 0; t < 500; t += 50)
        if (hover.Update(t < 300 ? network : volume, pair, true, false, t))
            return false;
    if (hover.Update(volume, pair, true, false, 499) || !hover.Update(volume, pair, true, false, 500))
        return false;
    for (ULONGLONG t = 550; t <= 2400; t += 50)
        if (hover.Update(t == 1100 ? gap : network, pair, t != 1100, false, t))
            return false;
    if (hover.Update(outside, pair, false, false, 2450))
        return false;
    // Missed hits, changes in UIA geometry and a paused timer each restart the dwell.
    for (ULONGLONG t = 2500; t < 3400; t += 50)
        if (hover.Update(network, pair, t != 2900, false, t))
            return false;
    constexpr RECT moved{-82, 30, -12, 60};
    for (ULONGLONG t = 3400; t <= 3900; t += 50)
        if (hover.Update(network, moved, true, false, t) != (t == 3900))
            return false;
    for (bool click : {false, true}) {
        hover = {};
        if (click)
            hover.Latch(pair);
        for (ULONGLONG t = 0; t <= 2000; t += 50)
            if (hover.Update(t < 500 ? network : volume, t == 300 ? RECT{} : pair, t != 300, !click && t == 150, t))
                return false;
        if (hover.Update(outside, pair, false, false, 2050))
            return false;
        for (ULONGLONG t = 2100; t <= 2500; t += 50)
            if (hover.Update(network, pair, true, false, t))
                return false;
        for (ULONGLONG t = 4000; t <= 4500; t += 50)
            if (hover.Update(network, pair, true, false, t) != (t == 4500))
                return false;
    }
    return true;
}

static bool CheckLeave()
{
    constexpr RECT pair{2386, 1393, 2438, 1439}, panel{2208, 805, 2548, 1364};
    constexpr POINT inside{2310, 1244}, outside{1820, 1032}, icon{2398, 1416}, gap{2362, 1378};
    Leave state;
    // Each new excursion gets the full half-second, even after a near miss.
    ULONGLONG now = 0;
    auto nearMiss = [&](RECT trigger) {
        for (int dt : {0, 150, 300, 450, 499})
            if (state.Update(outside, panel, trigger, false, now + dt))
                return false;
        now += 499;
        return true;
    };
    for (POINT pt : {icon, gap, inside, gap, icon, gap, inside}) {
        if (!nearMiss(pair) || state.Update(pt, panel, pair, false, now))
            return false;
        ++now;
    }
    // Any motion outside the region, including over the clock, counts.
    if (!nearMiss(pair) || !state.Update({2500, 1420}, panel, pair, false, ++now))
        return false;
    // Capture, typing, empty geometry and interrupted sampling reset dwell.
    if (!nearMiss(pair) || state.Update(outside, panel, pair, true, now) ||
        !nearMiss(pair) || state.Update(outside, {}, pair, false, now) ||
        !nearMiss(pair))
        return false;
    now += 1000;
    if (!nearMiss(pair) || !state.Update(outside, panel, pair, false, ++now))
        return false;
    state = {};
    for (int i = 0; i < 10; ++i)
        if (state.Update(outside, panel, {}, false, now += 100))
            return false;
    if (state.Update(inside, panel, {}, false, now) || !nearMiss({}) ||
        !state.Update(outside, panel, {}, false, ++now))
        return false;
    state = {};
    // A slow diagonal journey in either direction, top taskbar and negative monitor origin.
    constexpr RECT top{-200, 0, -140, 50}, below{-340, 70, -10, 488};
    for (int i = 0; i <= 160; ++i) {
        const int u = i <= 80 ? i : 160 - i;
        if (state.Update({-170 - u * 145 / 80, 25 + u * 46 / 80}, below, top, false, now += 50))
            return false;
    }
    return true;
}

// No HWND creation or input. Probe the shared compositor timeline directly.
static bool CheckFlight()
{
    using atrium::deck::Flight;
    using atrium::deck::ElasticLens;
    Flight pop{};
    const auto start = Flight::Now();
    pop.Begin(true, false, start);
    const auto before = pop.At(0), end = pop.At(.4);
    if (before.x >= .13f || before.y >= .06f || before.alpha != 0 || end.x != 1 || end.y != 1 || end.alpha != 1)
        return false;
    LARGE_INTEGER hz{};
    QueryPerformanceFrequency(&hz);
    float peak = 0, alpha = 0;
    for (int i = 0; i <= 400; ++i) {
        const auto pose = pop.At(i * .001);
        if (pose.x <= 0 || pose.y <= 0 || pose.x > 1.014f || pose.y > 1.007f ||
            pose.alpha < alpha - .0001f || pose.alpha > 1.0001f)
            return false;
        peak = std::max(peak, pose.y);
        alpha = pose.alpha;
    }
    if (peak < 1.003f)
        return false;
    // A fast close and re-open start at the pose on screen, not full size.
    auto midway = start;
    midway.QuadPart += hz.QuadPart / 10;
    const auto at = pop.At(pop.Elapsed(midway));
    const POINT anchor{-128, 900};
    const POINT screen{anchor.x - std::lround(78 * at.x), anchor.y - std::lround(355 * at.y)};
    const auto local = pop.ToLayout(screen, anchor, midway);
    if (std::abs(local.x - (anchor.x - 78)) > 1 || std::abs(local.y - (anchor.y - 355)) > 1)
        return false;
    pop.Begin(false, true, midway);
    if (pop.At(0).x != at.x || pop.At(0).alpha != at.alpha || pop.At(.210).alpha != 0 ||
        pop.At(.210).y != Flight::folded.y)
        return false;
    midway.QuadPart += hz.QuadPart / 12;
    const auto interrupted = pop.At(pop.Elapsed(midway));
    pop.Begin(true, true, midway);
    if (pop.At(0).y != interrupted.y || pop.At(0).alpha != interrupted.alpha)
        return false;
    for (const D2D1_RECT_F r : {D2D1_RECT_F{0, 0, 77, 77}, D2D1_RECT_F{0, 0, 340, 163}}) {
        const auto released = ElasticLens(r, 0, {}, {}, false);
        const auto pressed = ElasticLens(r, 1, {15, 15}, {120, 14}, false);
        const auto bound = ElasticLens(r, -.12f, {15, 15}, {14, 23}, true);
        if (released.left || released.right != r.right || pressed.left <= 0 || pressed.right >= r.right ||
            pressed.bottom >= r.bottom || pressed.left <= r.right - pressed.right ||
            bound.right <= r.right || bound.left < -1.5f)
            return false;
    }
    winrt::com_ptr<IDCompositionDevice> device;
    winrt::com_ptr<IDCompositionVisual> visual;
    if (FAILED(DCompositionCreateDevice(nullptr, IID_PPV_ARGS(device.put()))) || FAILED(device->CreateVisual(visual.put())))
        return false;
    for (bool opening : {true, false}) {
        pop.Begin(opening, false, Flight::Now());
        winrt::com_ptr<IDCompositionAnimation> x, y, a;
        winrt::com_ptr<IDCompositionScaleTransform> scale;
        winrt::com_ptr<IDCompositionEffectGroup> effects;
        if (FAILED(device->CreateAnimation(x.put())) || FAILED(device->CreateAnimation(y.put())) ||
            FAILED(device->CreateAnimation(a.put())) || !pop.Axis(false).Bind(x.get(), pop.start) ||
            !pop.Axis(true).Bind(y.get(), pop.start) || !pop.Opacity().Bind(a.get(), pop.start) ||
            FAILED(device->CreateScaleTransform(scale.put())) || FAILED(scale->SetScaleX(x.get())) ||
            FAILED(scale->SetScaleY(y.get())) || FAILED(device->CreateEffectGroup(effects.put())) ||
            FAILED(effects->SetOpacity(a.get())) || FAILED(visual->SetTransform(scale.get())) ||
            FAILED(visual->SetEffect(effects.get())) || FAILED(device->Commit()))
            return false;
    }
    return true;
}

int main(int argc, char** argv)
{
    if (argc == 2 && std::strcmp(argv[1], "--motion-only") == 0) {
        const bool ok = CheckFlight();
        std::printf("%s: icon flight, reversal, hit transform, lens boundaries, DirectComposition commit\n", ok ? "PASS" : "FAIL");
        return ok ? 0 : 10;
    }
    {
        Hover h;
        Leave l;
        const RECT pair{10,110,90,130}, panel{0,0,100,100};
        if (h.Update({30,120},pair,true,false,0,300) || h.Update({30,120},pair,true,false,200,300) ||
            !h.Update({30,120},pair,true,false,300,300) || !l.Update({130,90},panel,pair,false,0,0))
            return 1;
        for (ULONGLONG t=0; t<=1000; t+=100)
            if (l.Update({150,90},panel,pair,false,t,1000) != (t == 1000))
                return 1;
        std::puts("PASS: configurable 300 ms open, immediate or 1 s leave");
    }
    if (!CheckLeave()) {
        std::puts("FAIL: panel exit or taskbar bridge");
        return 9;
    }
    std::puts("PASS: 499/500 ms exit, re-entry, two-way bridge, drag, transition, sleep, shortcut, clock, negative origin");
    if (!CheckHover()) {
        std::puts("FAIL: hover dwell, leave or suppression");
        return 8;
    }
    std::puts("PASS: 499/500 ms dwell, one-shot, shared pair, leave, cover, movement, drag, manual close and resume");
    if (argc == 2 && std::strcmp(argv[1], "--hover-only") == 0)
        return 0;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
        return 2;
    Button b{};
    const bool valid = Locate(b);
    CoUninitialize();
    if (!valid) {
        std::puts("No unique pair of Quick Settings buttons; pass through.");
        return 3;
    }
    const ULONGLONG now = GetTickCount64();
    const auto net = Hit(b, Middle(b.network), now), sound = Hit(b, Middle(b.volume), now);
    std::printf("Explorer=%lu Network=(%ld,%ld)-(%ld,%ld) Sound=(%ld,%ld)-(%ld,%ld)\n",
        b.pid,b.network.left,b.network.top,b.network.right,b.network.bottom,b.volume.left,b.volume.top,b.volume.right,b.volume.bottom);
    if(net!=Part::Network || sound!=Part::Volume) return 4;
    const LONG y=Middle(b.volume).y;
    if(Hit(b,{b.network.left-1,y},now)!=Part::None || Hit(b,{b.volume.right+12,y},now)!=Part::None ||
       Hit(b, Middle(b.network),now+3000)!=Part::None || Hit(b,{b.volume.left,b.volume.bottom},now)!=Part::None ||
       (b.network.right<b.volume.left && Hit(b,{b.network.right,y},now)!=Part::None)) return 5;
    Button shifted=b;
    shifted.bounds.left++;
    if(Hit(shifted,Middle(b.network),now)!=Part::None) return 6;
    using R=Press::Result;
    Press press;
    for(Part p : {net,sound}){
        if(press.Update(WM_LBUTTONDOWN,p)!=R::Eat || press.Update(WM_LBUTTONUP,p)!=R::Toggle ||
           press.Update(WM_RBUTTONDOWN,p)!=R::Pass || press.Update(WM_RBUTTONUP,p)!=R::Pass ||
           press.Update(WM_MOUSEWHEEL,p)!=R::Pass || press.Update(WM_MBUTTONDOWN,p)!=R::Pass ||
           press.Update(WM_LBUTTONDOWN,Part::None)!=R::Pass || press.Update(WM_LBUTTONUP,p)!=R::Pass ||
           press.Update(WM_LBUTTONDOWN,p)!=R::Eat || press.Update(WM_LBUTTONUP,Part::None)!=R::Eat ||
           press.Update(WM_LBUTTONUP,p)!=R::Pass) return 7;
    }
    puts("PASS: network + volume / adjacent clock, gap + IME / stale, moved / left click, drag cancel, right + wheel passthrough");
    return 0;
}
