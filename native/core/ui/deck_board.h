// Shared layout and hit testing: card-local DIPs, with a separate fixed toolbar.
#pragma once
#include "ui/deck_grid.h"
#include "ui/deck_history.h"
#include "ui/deck_layout.h"
#include "ui/deck_motion.h"
#include <cmath>
#include <string_view>

namespace atrium::deck
{
constexpr float kBoardHeight = kMediaTop + 7 * kStep - 10;
// Keep four separate glass pieces; reset and the history pair share one
// capsule, with a divider and independent, non-overlapping targets.
constexpr Rect kCancel{0, 0, 49, 42}, kReset{55, 0, 169, 42}, kStatus{175, 0, 282, 42}, kDone{288, 0, 340, 42};
constexpr Rect kResetButton{kReset.left, 0, 99, 42}, kUndo{101, 0, 135, 42}, kRedo{135, 0, kReset.right, 42};

constexpr Rect TileRect(Cell c)
{
    return {c.x * kStep, kMediaTop + c.y * kStep, (c.x + c.w) * kStep - 10, kMediaTop + (c.y + c.h) * kStep - 10};
}

constexpr float Radius(Cell c)
{
    if (c.h == 1 || c.w == 1)
        return kDiameter * .5f;
    return 32.f;
}

constexpr bool Contains(Rect r, D2D1_POINT_2F p)
{
    return p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom;
}
constexpr Rect Handle(Rect r)
{
    return {r.right - 36, r.bottom - 36, r.right, r.bottom};
}

// A pending press is independent of a drag: -1 is a valid target for the
// empty board, a gap, or the clock. These enter edit mode without moving a tile.
struct LayoutHold
{
    static constexpr double kDelayMs = 500, kRevealMs = 140;
    bool pending = false;
    int tile = -1;
    POINT origin{};
    double started = 0;

    static constexpr bool Eligible(int index, std::wstring_view hit)
    {
        if (hit.empty() || hit == L"deck:arrange")
            return true;
        return index >= 0 && hit != L"slider" && hit != L"bright" && hit != L"mute" && hit != L"media:seek" &&
               hit != kResize && hit != L"battery" && (!hit.starts_with(L"deck:") || hit.starts_with(L"deck:run:"));
    }
    bool Within(POINT pt, float scale) const
    {
        const double dx = double(pt.x) - origin.x, dy = double(pt.y) - origin.y;
        const double tolerance = std::max(7., 10. * scale);
        return pending && dx * dx + dy * dy <= tolerance * tolerance;
    }
    bool Due(double now) const { return pending && now - started >= kDelayMs; }
    float Progress(double now) const
    {
        return pending ? float(std::clamp((now - started - kRevealMs) / (kDelayMs - kRevealMs), 0., 1.)) : 0.f;
    }
};

struct Editor
{
    Grid draft, before;
    History history;
    LayoutHold hold;
    int moving = -1;
    POINT down{};
    bool resize = false;
    int originalPage = 0;
    float dx = 0, dy = 0;
    float grabTop = 0, rise = 0;
    Rect grabbed{};
    std::vector<TileMotion> motion;
    int motionPage = -1, raised = -1;
    bool Active() const { return !draft.empty(); }
    bool Dragging() const { return moving >= 0; }
    // Preview frames are transient. Only one accepted gesture is one edit.
    void FinishDrag(bool accept, size_t& page)
    {
        if (!Dragging())
            return;
        const auto index = size_t(moving);
        if (accept)
            history.Record(before, size_t(before[index].page), draft, size_t(draft[index].page));
        else
            draft.swap(before);
        page = size_t(draft[index].page);
        moving = -1;
        grabbed = {};
        before.clear();
        resize = false;
    }
    bool Restore(bool redo, size_t& page)
    {
        if (Dragging() || !history.Restore(redo, draft, page))
            return false;
        // Same-page springs retarget from the last painted frame. On another
        // page no old foreground or hit area may survive until the next paint.
        raised = -1;
        if (motionPage != int(page))
        {
            motion.clear();
            motionPage = -1;
        }
        return true;
    }
    int Foreground() const { return Dragging() ? moving : raised; }
    bool HasGrab() const { return grabbed.right > grabbed.left && grabbed.bottom > grabbed.top; }
    // If a moving tile is picked up again, start at the visible position,
    // not at the destination. A stationary click must not relocate the tile.
    D2D1_POINT_2F GrabDelta() const
    {
        if (!HasGrab() || !Dragging() || size_t(moving) >= before.size() || dx * dx + dy * dy <= 64.f)
            return {};
        const auto r = TileRect(before[size_t(moving)]);
        if (resize)
            return {(grabbed.right - grabbed.left) - (r.right - r.left), (grabbed.bottom - grabbed.top) - (r.bottom - r.top)};
        return {grabbed.left - r.left, grabbed.top - r.top};
    }
    // A short page grows upwards in edit mode. Keep the grabbed card under
    // the pointer, but never interpret the board animation itself as a move.
    float TargetDy() const { return dy + (!resize && dx * dx + dy * dy > 64.f ? rise : 0.f); }
    Rect Bounds(size_t i, Cell cell) const
    {
        if (int(i) != moving || i >= before.size())
            return TileRect(cell);
        const auto r = HasGrab() ? grabbed : TileRect(before[i]);
        if (resize)
        {
            // Free handle motion between snap points, using the exact same
            // size limits as the grid. Grow back into the board at a far edge.
            const auto lo = TileRect(ClampCell(i, {0, 0, 1, 1}));
            const auto hi = TileRect(ClampCell(i, {0, 0, 4, 7}));
            const float w = std::clamp(r.right - r.left + dx, lo.right - lo.left, hi.right - hi.left);
            const float h = std::clamp(r.bottom - r.top + dy, lo.bottom - lo.top, hi.bottom - hi.top);
            const float left = std::min(r.left, kWidth - w), top = std::min(r.top, kBoardHeight - h);
            return {left, top, left + w, top + h};
        }
        const float x = std::clamp(dx, -r.left, kWidth - r.right);
        const float y = std::clamp(dy + rise, kMediaTop - r.top, kBoardHeight - r.bottom);
        return {r.left + x, r.top + y, r.right + x, r.bottom + y};
    }

    Rect Frame(size_t i) const
    {
        return i < motion.size() && motion[i].visible && draft[i].page == motionPage ? motion[i].frame : Bounds(i, draft[i]);
    }

    // All consumers (glass, contents, resize handles and hit tests) read this
    // one snapshot. Never spring a tile in from another page.
    bool Animate(int page, double now)
    {
        if (motionPage != page || motion.size() != draft.size())
        {
            motion.assign(draft.size(), TileMotion{});
            motionPage = page;
            raised = -1;
        }
        if (Dragging())
            raised = moving;
        bool more = false;
        for (size_t i = 0; i < draft.size(); ++i)
        {
            const bool captured = int(i) == moving;
            auto &tile = motion[i];
            if (draft[i].page != page && !captured)
            {
                tile.visible = false;
                if (int(i) == raised)
                    raised = -1;
                continue;
            }
            if (tile.Advance(Bounds(i, draft[i]), now, captured))
                more = true;
            else if (!captured && int(i) == raised)
                raised = -1;
        }
        return more;
    }
};

inline Cell DragTarget(size_t i, Cell base, float dx, float dy, bool resize, int page)
{
    const int x = int(std::lround(dx / kStep)), y = int(std::lround(dy / kStep));
    if (resize)
    {
        base.w += x;
        base.h += y;
    }
    else
    {
        base.x += x;
        base.y += y;
    }
    base.page = page;
    return ClampCell(i, base);
}
} // namespace atrium::deck
