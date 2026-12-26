// Transactional direct manipulation for the standalone control center.
// The editor owns a draft until Done; no playback, launch or slider commands
// are routed while a tile is being manipulated.
#include "ui/control_center.h"
#include "clock.h"
#include "log.h"
#include <algorithm>
#include <cmath>

namespace atrium
{

D2D1_POINT_2F ControlCenter::LocalPoint(POINT pt) const
{
    const float s = surface_.Scale();
    return D2D1::Point2F(float(pt.x) / s, float(pt.y) / s - cardTop_);
}

int ControlCenter::TileAt(POINT pt) const
{
    if (page_ != Page::Main)
        return -1;
    const auto p = LocalPoint(pt);
    const auto &grid = Tiles();
    // Match the paint order during a swap. A released tile stays in front
    // until it lands, and can be grabbed again before it has settled.
    const int front = editor_.Foreground();
    if (front >= 0 && size_t(front) < grid.size() && grid[size_t(front)].page == int(deckPage_) &&
        deck::Contains(TileBounds(size_t(front)), p))
        return front;
    for (size_t i = grid.size(); i-- > 0;)
        if (grid[i].page == int(deckPage_) && deck::Contains(TileBounds(i), p))
            return int(i);
    return -1;
}

void ControlCenter::StopHold()
{
    if (!editor_.hold.pending)
        return;
    KillTimer(surface_.Hwnd(), kArrangeTimer);
    editor_.hold = {};
    if (surface_.Visible())
        InvalidateRect(surface_.Hwnd(), nullptr, FALSE);
}

bool ControlCenter::FinishHold(POINT pt, bool beginDrag)
{
    const auto hold = editor_.hold;
    if (!hold.Due(ClockMs()))
        return false;
    StopHold();
    if (page_ != Page::Main || !surface_.Visible() || editor_.Active() || !glassDown_ || !dragging_.empty() ||
        GetCapture() != surface_.Hwnd() || !hold.Within(pt, surface_.Scale()))
        return false;
    const auto p = LocalPoint(pt);
    if (!deck::Contains({0, 0, deck::kWidth, shownH_}, p) || TileAt(pt) != hold.tile ||
        !deck::LayoutHold::Eligible(hold.tile, HitAt(pt)))
        return false;
    // StartLayout consumes the original tile/button press. Never let its
    // button-up also launch an application, toggle a radio or change playback.
    StartLayout();
    if (beginDrag && hold.tile >= 0)
        BeginTileDrag(hold.tile, pt, false);
    return true;
}

void ControlCenter::StartLayout()
{
    if (page_ != Page::Main || editor_.Active() || !surface_.Visible())
        return;
    StopHold();
    ReleasePointer();
    glassDown_ = false;
    editor_ = {};
    editor_.draft = deckItems_.Layout();
    editor_.originalPage = int(deckPage_);
    deckNote_.clear();
    deckZoomNote_.clear();
    hover_.clear();
    hits_.clear();
    liquid_ = {};
    surface_.Invalidate();
    Log(L"control: editing layout");
}

void ControlCenter::BeginTileDrag(int index, POINT pt, bool resize)
{
    if (!editor_.Active() || editor_.Dragging() || index < 0 || size_t(index) >= editor_.draft.size())
        return;
    SetCapture(surface_.Hwnd());
    if (GetCapture() != surface_.Hwnd())
        return;
    editor_.grabbed = TileBounds(size_t(index));
    editor_.before = editor_.draft;
    editor_.moving = index;
    editor_.resize = resize;
    editor_.down = pt;
    editor_.grabTop = cardTop_;
    editor_.rise = 0;
    editor_.dx = editor_.dy = 0;
    deckNote_.clear();
    pressed_.clear();
    hover_.clear();
    glassDown_ = true;
    SetCursor(LoadCursorW(nullptr, resize ? IDC_SIZENWSE : IDC_SIZEALL));
    surface_.Invalidate();
}

void ControlCenter::UpdateTileDrag(POINT pt)
{
    if (!editor_.Dragging() || GetCapture() != surface_.Hwnd())
        return;
    const size_t index = size_t(editor_.moving);
    editor_.dx = float(pt.x - editor_.down.x) / surface_.Scale();
    editor_.dy = float(pt.y - editor_.down.y) / surface_.Scale();
    const auto offset = editor_.GrabDelta();
    const auto desired = deck::DragTarget(index, editor_.before[index], editor_.dx + offset.x, editor_.TargetDy() + offset.y,
                                           editor_.resize, int(deckPage_));
    if (desired != editor_.draft[index])
    {
        // Always reflow from mouse-down, never accumulate swaps while crossing cells.
        auto next = editor_.before;
        if (deck::PlaceTile(next, index, desired))
        {
            editor_.draft.swap(next);
            deckPage_ = size_t(editor_.draft[index].page);
        }
    }
    surface_.Invalidate();
}

void ControlCenter::EndTileDrag(bool accept, bool release)
{
    if (!editor_.Dragging())
        return;
    editor_.FinishDrag(accept, deckPage_);
    glassDown_ = false;
    if (release && GetCapture() == surface_.Hwnd())
        ReleaseCapture();
    hits_.clear();
    hover_.clear();
    surface_.Invalidate();
}

bool ControlCenter::LayoutAction(const std::wstring &id)
{
    if (!editor_.Active())
    {
        if (id != L"deck:arrange")
            return false;
        StartLayout();
        return true;
    }
    if (editor_.Dragging())
        return true;
    if (id == L"deck:layout-undo" || id == L"deck:layout-redo")
    {
        if (!editor_.Restore(id == L"deck:layout-redo", deckPage_))
            return true;
        deckNote_.clear();
    }
    else if (id == L"deck:layout-reset")
    {
        auto defaults = deck::DefaultGrid(deckItems_.Items().size());
        editor_.history.Record(editor_.draft, deckPage_, defaults, 0);
        editor_.draft.swap(defaults);
        deckPage_ = 0;
        deckNote_ = L"已还原 · 待保存";
    }
    else if (id == L"deck:layout-cancel" || id == L"deck:layout-save")
    {
        const bool save = id == L"deck:layout-save";
        if (save && editor_.draft != deckItems_.Layout() && !deckItems_.SaveLayout(editor_.draft))
        {
            deckNote_ = L"保存失败";
            surface_.Invalidate();
            return true;
        }
        if (!save)
            deckPage_ = size_t(editor_.originalPage);
        editor_ = {};
        deckNote_.clear();
        Log(save ? L"control: layout accepted" : L"control: layout cancelled");
    }
    else if (id == L"deck:prev" || id == L"deck:next")
    {
        const auto pages = size_t(deck::GridPages(editor_.draft));
        deckPage_ = (deckPage_ + (id == L"deck:next" ? 1 : pages - 1)) % pages;
        deckNote_.clear();
    }
    else
        return true;
    hover_.clear();
    hits_.clear();
    surface_.Invalidate();
    return true;
}

void ControlCenter::PaintLayoutHeader(Canvas &c, const Theme &t)
{
    using namespace deck;
    const auto button = [&](Rect r, const wchar_t *id, const wchar_t *label, bool primary) {
        const bool hot = hover_ == id;
        if (primary)
            c.Fill(r, 21, D2D1::ColorF(hot ? 0x0068DD : 0x0077F7, .97f));
        else if (hot)
            c.Fill(r, 21, t.hover);
        c.Text(label, r, 13.f, primary ? D2D1::ColorF(0xFFFFFF) : t.text, DWRITE_FONT_WEIGHT_SEMI_BOLD, 1);
        hits_.push_back({r, id});
    };
    button(kCancel, L"deck:layout-cancel", L"取消", false);
    button(kResetButton, L"deck:layout-reset", L"还原", false);
    c.Capsule(100, 12, 100, 30, t.divider, 1.f);
    const auto historyButton = [&](Rect r, const wchar_t *id, bool redo, bool available) {
        const bool enabled = available && !editor_.Dragging();
        const float cx = (r.left + r.right) * .5f;
        if (enabled)
        {
            if (pressed_ == id || hover_ == id)
                c.Circle(cx, 21, 15, pressed_ == id ? t.press : t.hover);
            hits_.push_back({r, id});
        }
        // Matched return arrows, independent of the installed symbol font.
        auto ink = t.text;
        if (!enabled)
            ink.a *= .30f;
        const float side = redo ? 1.f : -1.f;
        const float x = cx - side, tip = cx + 7.f * side;
        c.BeginInkArea(r);
        c.Arc(x, 22.5f, 6.25f, redo ? 48.f : -90.f, redo ? 270.f : 132.f, ink, 1.9f);
        c.Capsule(x, 16.25f, tip, 16.25f, ink, 1.9f);
        c.Capsule(tip, 16.25f, tip - side * 4.f, 12.25f, ink, 1.9f);
        c.Capsule(tip, 16.25f, tip - side * 4.f, 20.25f, ink, 1.9f);
        c.EndInkArea();
    };
    historyButton(kUndo, L"deck:layout-undo", false, editor_.history.CanUndo());
    historyButton(kRedo, L"deck:layout-redo", true, editor_.history.CanRedo());
    button(kDone, L"deck:layout-save", L"完成", true);
    const int pages = GridPages(editor_.draft);
    std::wstring hint = deckNote_;
    if (editor_.Dragging())
    {
        const auto &a = editor_.draft[size_t(editor_.moving)];
        hint = std::to_wstring(a.w) + L" × " + std::to_wstring(a.h);
    }
    else if (hover_ == L"deck:layout-undo")
        hint = pages > 1 ? L"撤销" : L"撤销  Ctrl+Z";
    else if (hover_ == L"deck:layout-redo")
        hint = pages > 1 ? L"重做" : L"重做  Ctrl+Y";
    else if (hint.empty())
        hint = pages > 1 ? std::to_wstring(deckPage_ + 1) + L" / " + std::to_wstring(pages) : L"拖动 · 拉角缩放";
    else if (pages > 1 && hint == L"已还原 · 待保存")
        hint = L"已还原";
    auto label = kStatus;
    if (pages > 1)
    {
        const Rect prev{kStatus.left, 0, kStatus.left + 27, 42}, next{kStatus.right - 27, 0, kStatus.right, 42};
        c.Glyph(L"\uE76B", prev, 12, t.text);
        c.Glyph(L"\uE76C", next, 12, t.text);
        hits_.push_back({prev, L"deck:prev"});
        hits_.push_back({next, L"deck:next"});
        label.left += 27;
        label.right -= 27;
    }
    c.Text(hint, label, 12.f, t.text, DWRITE_FONT_WEIGHT_SEMI_BOLD, 1);
    // Low-contrast dot guides occupy vacant slots only, not the live controls.
    for (int y = 0; y < 7; ++y)
        for (int x = 0; x < 4; ++x)
        {
            const bool used = std::ranges::any_of(
                editor_.draft, [&](Cell a) { return a.page == int(deckPage_) && x >= a.x && x < a.x + a.w && y >= a.y && y < a.y + a.h; });
            if (used)
                continue;
            auto r = TileRect({x, y, 1, 1});
            const float cx = r.left + kDiameter / 2, cy = r.top + kDiameter / 2;
            float opacity = 1.f;
            if (droplet_.Blend() > 0)
            {
                const auto p = droplet_.Center();
                const float q = std::clamp(std::hypot(cx - p.x, cy - p.y) / droplet_.Radius(), 0.f, 1.f);
                opacity -= droplet_.Blend() * (1.f - q * q * (3.f - 2.f * q));
            }
            c.Circle(cx, cy, 3.25f, D2D1::ColorF(0x111B2C, .32f * opacity));
            c.Circle(cx, cy, 1.9f, D2D1::ColorF(0xFFFFFF, .78f * opacity));
        }
    if (editor_.Dragging())
    {
        const Cell a = editor_.draft[size_t(editor_.moving)];
        const auto r = TileRect(a);
        const auto mask = liquid_.Mask(c, droplet_, editor_.moving, r);
        c.Fill(r, Radius(a), D2D1::ColorF(0x278BFF, .15f));
        c.Stroke(r, Radius(a), D2D1::ColorF(0x64CCFF, .95f), 1.7f);
    }
}
} // namespace atrium
