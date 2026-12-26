// Glass deck: the normal views and the integrated, local-only control library.
#include "ui/control_center.h"
#include "ui/deck_layout.h"
#include "app_runtime.h"
#include "shell/app_catalog.h"
#include <imm.h>
#include "localization.h"
#include <algorithm>
#include <cmath>
#include <cwchar>
#include <limits>
#include <utility>

namespace atrium
{
namespace
{
using D2D1::RectF;
using deck::Rect;
constexpr float width = deck::kWidth;
constexpr auto semibold = DWRITE_FONT_WEIGHT_SEMI_BOLD;
D2D1_COLOR_F Fade(D2D1_COLOR_F x, float a)
{
    x.a *= a;
    return x;
}
D2D1_COLOR_F White(float a)
{
    return D2D1::ColorF(1.f, 1.f, 1.f, a);
}
float MidX(Rect r)
{
    return (r.left + r.right) * 0.5f;
}
float MidY(Rect r)
{
    return (r.top + r.bottom) * 0.5f;
}
Rect Square(float x, float y, float side)
{
    return RectF(x - side * .5f, y - side * .5f, x + side * .5f, y + side * .5f);
}
const wchar_t *Symbol(const std::wstring &key)
{
    if (key == L"calculator")
        return L"\uE8EF";
    if (key == L"settings")
        return L"\uE713";
    if (key == L"screenshot")
        return L"\uE8C6";
    if (key == L"record")
        return L"\uE7C8";
    if (key == L"darkmode")
        return L"\uE708";
    if (key == L"airplane")
        return L"\uE709";
    if (key == L"hotspot")
        return L"\uE88A";
    if (key == L"hideicons")
        return L"\uED1A";
    if (key == L"energysaver")
        return L"\uEC0A";
    if (key == L"dnd")
        return L"\uE7ED";
    return L"\uECAA";
}
std::wstring Key(const wchar_t *prefix, size_t n)
{
    return std::wstring(prefix) + std::to_wstring(n);
}
constexpr size_t noIndex = std::numeric_limits<size_t>::max();
size_t ParseIndex(const std::wstring &id)
{
    const auto colon = id.rfind(L':');
    if (colon == std::wstring::npos || colon + 1 >= id.size())
        return noIndex;
    size_t value = 0;
    for (size_t i = colon + 1; i < id.size(); ++i)
    {
        if (id[i] < L'0' || id[i] > L'9' || value > 1000000)
            return noIndex;
        value = value * 10 + size_t(id[i] - L'0');
    }
    return value;
}
} // namespace

std::vector<ShapeDip> ControlCenter::MainShapes() const
{
    using namespace deck;
    std::vector<ShapeDip> shapes;
    if (editor_.Active())
        shapes = {{kCancel, 21}, {kReset, 21}, {kStatus, 21}, {kDone, 21}};
    else
        shapes = {{kGrip, 21}, {kAdd, 21}, {kInfo, 21}, {kPower, 21}};
    if (!editor_.Active())
        for (size_t i : {1u, 3u})
        {
            auto &button = shapes[i];
            const auto &r = button.rect;
            const float k = liquid_.Scale(r);
            if (k != 1.f)
            {
                button.radius *= k;
                button.rect = Square(MidX(r), MidY(r), 2.f * button.radius);
            }
        }
    const auto &grid = Tiles();
    const int front = editor_.Foreground();
    auto append = [&](size_t i) {
        const auto r = liquid_.Lens(TileBounds(i), int(i), editor_.Active());
        shapes.push_back({r, std::min(TileRadius(r), .5f * std::min(r.right-r.left, r.bottom-r.top))});
        shapes.back().deckIndex = int(i);
    };
    for (size_t i = 0; i < grid.size(); ++i)
        if (grid[i].page == int(deckPage_) && int(i) != front)
            append(i);
    if (front >= 0)
        append(size_t(front));
    return shapes;
}

void ControlCenter::PaintDeckSlider(Canvas &c, const Theme &t, Rect card, bool light)
{
    const float x = MidX(card), radius = std::min(card.right - card.left, card.bottom - card.top) * .5f;
    const bool shortRow = card.bottom - card.top < 90.f;
    const bool enabled = light ? CanSetBrightness() : status_.audio;
    const bool muted = !light && status_.muted;
    const int amount = std::clamp(light ? brightness_ : status_.volume, 0, 100);
    const std::wstring id = light ? L"bright" : L"slider";
    const bool more = light ? brightDisplays_.size() > 1 : status_.audio;
    const auto sub = light ? L"display-page" : L"sound-page";
    const float over = Hover(c, id, hover_ == id || dragging_ == id);
    const float y = card.bottom - (card.bottom - card.top) * float(amount) / 100.f;
    const bool fixedInk = c.fixedInk;
    {
        const auto mask = liquid_.Mask(c, droplet_, light ? 4 : 5, card, deck::Liquid::Pass::Coating);
        c.Fill(card, radius, D2D1::ColorF(0x0A1022, 0.20f + over * .06f));
        c.fixedInk = true; // the white fill is material, not a foreground glyph
        if (enabled && amount > 0)
        {
            c.Clip(RectF(card.left, y, card.right, card.bottom));
            c.Fill(card, radius, White(muted ? .54f : .96f));
            c.Unclip();
        }
    }
    const bool halo = c.halo;
    c.halo = false;
    const float mark = card.bottom - (shortRow ? 20.f : 32.f);
    const wchar_t *glyph = light ? L"\uE706" : muted || !enabled ? L"\uE74F" : amount < 34 ? L"\uE993" : amount < 67 ? L"\uE994" : L"\uE995";
    const auto dark = D2D1::ColorF(0x11182A, enabled ? .99f : .80f);
    const auto pale = White(enabled ? 1.f : .84f);
    const Rect icon = Square(x, mark, 40);
    // Colour each part against the fill that is actually below it, even
    // when the moving waterline bisects the speaker or sun.
    if (enabled && y < icon.bottom)
    {
        c.Clip(RectF(icon.left, std::max(icon.top, y), icon.right, icon.bottom));
        c.Glyph(glyph, icon, 24, dark);
        c.Unclip();
    }
    if (!enabled || y > icon.top)
    {
        c.Clip(RectF(icon.left, icon.top, icon.right, enabled ? std::min(y, icon.bottom) : icon.bottom));
        c.Glyph(glyph, icon, 24, c.DarkAt(icon) >= .5f ? dark : pale);
        c.Unclip();
    }
    const std::wstring amountText = enabled ? std::to_wstring(amount) + L"%" : L"不可用";
    const float cy = card.top + (shortRow ? 20.f : 25.f);
    const Rect head = RectF(card.left + 10, card.top + 6, card.right - 10, cy + 14);
    const Rect badge = RectF(head.left, cy - 12, head.right, cy + 12);
    const bool bright = (enabled && y < badge.bottom) || c.DarkAt(badge) >= .5f;
    const float hot = more ? Hover(c, sub, hover_ == sub) : 0.f;
    const auto foreground = bright ? dark : pale;
    c.Fill(badge, 12, bright ? White(.59f + hot * .18f) : D2D1::ColorF(0x090E1D, .38f + hot * .16f));
    c.Text(amountText, RectF(head.left + 1, cy - 10, head.right - (more ? 11 : 1), cy + 10), 11.5f, foreground, semibold, 1);
    if (more)
    {
        c.Glyph(L"\uE76C", Square(head.right - 10, cy, 12), 8, foreground);
        hits_.push_back({head, sub});
    }
    c.fixedInk = fixedInk;
    c.halo = halo;
    if (!enabled)
        return;
    // The visible fill is linear. A short margin on each end makes 0% and 100%
    // reachable with a drag even when the pointer is still inside the capsule.
    auto &track = light ? brightTrack_ : volumeTrack_;
    track = RectF(card.left, card.top + 6, card.right, card.bottom - 6);
    if (!light)
        hits_.push_back({Square(x, mark, 38), L"mute"});
    hits_.push_back({card, id});
    (void)t;
}

void ControlCenter::PaintDeckItem(Canvas &c, const Theme &t, const DeckItem &item, Rect r, bool compactIcon)
{
    const float x = MidX(r), y = MidY(r);
    if (item.app)
    {
        const float dip = compactIcon ? 26.f : std::clamp((r.right - r.left) * .54f, 34.f, 54.f);
        const int px = int(std::lround(dip * c.scale));
        const auto appIcon = deckItems_.Icon(item, px);
        if (!appIcon.Empty())
        {
            c.Image(L"deck:" + item.id + L":" + std::to_wstring(px), appIcon, Square(x, y, dip));
            return;
        }
        c.Glyph(L"\uECAA", r, compactIcon ? 17.f : 26.f, t.text);
        return;
    }
    bool known = false;
    const auto on = ModuleOn(item.id, known);
    const bool lit = !compactIcon && on.value_or(false);
    const bool halo = c.halo;
    if (lit)
    {
        c.Circle(x, y, (r.right - r.left) / 2, White(.97f));
        c.halo = false;
    }
    const auto ink = lit ? D2D1::ColorF(item.id == L"airplane" ? 0xF78724 : 0x007AFF) : !compactIcon && known && !on ? t.faint : t.text;
    c.Glyph(Symbol(item.id), r, compactIcon ? 17.f : 27.f, ink);
    c.halo = halo;
}

void ControlCenter::PaintTile(Canvas &c, const Theme &t, size_t index, Rect r, float radius)
{
    // Choose compact content from this frame's dimensions, never from an
    // expanded destination which has not yet made room for the label.
    const bool wide = r.right - r.left >= 128.f, tall = r.bottom - r.top >= 128.f;
    const bool moving = int(index) == editor_.moving;
    const float cx = MidX(r), cy = MidY(r);
    const size_t controls = hits_.size();
    if (moving)
    {
        const auto mask = liquid_.Mask(c, droplet_, int(index), r, deck::Liquid::Pass::Tile);
        c.Fill(r, radius, D2D1::ColorF(0x182536, .68f));
        c.Stroke(r, radius, D2D1::ColorF(0x70D8FF, .95f), 2.2f);
    }
    if (index == 0)
    {
        if (editor_.Active())
            deckMedia_.Paint(c, t, r, L"", {}, radius);
        else
            deckMedia_.Paint(c, t, r, hover_, [&](Rect hit, const std::wstring &id) { hits_.push_back({hit, id}); }, radius);
    }
    else if (index == 1)
    {
        PaintMainConnections(c, t, r, radius);
    }
    else if (index == 2 || index == 3)
    {
        const bool focus = index == 2;
        bool known = false;
        const bool active = focus && ModuleOn(L"dnd", known).value_or(dndOn_);
        const std::wstring id = focus ? L"mod:dnd" : L"cast";
        if (!focus && wide)
            PaintMainCast(c, t, r, radius);
        else
        {
            const bool lock = c.fixedInk;
            if (active)
            {
                const auto mask = liquid_.Mask(c, droplet_, int(index), r, deck::Liquid::Pass::Coating);
                c.fixedInk = true;
                c.Fill(r, radius, D2D1::ColorF(0x5748CA, .93f));
            }
            else if (hover_ == id)
            {
                const auto mask = liquid_.Mask(c, droplet_, int(index), r, deck::Liquid::Pass::Tile);
                c.Fill(r, radius, pressed_ == id ? t.press : t.hover);
            }
            const auto ink = active ? White(.99f) : t.text;
            const float ix = wide ? r.left + 34.f : cx, iy = !wide && tall ? cy - 13 : cy;
            if (focus)
            {
                if (wide)
                    c.Circle(ix, iy, 22, Fade(ink, .15f));
                c.Crescent(ix, iy, wide ? 11.f : 14.f, 5, -5, 10, ink);
            }
            else
                c.Glyph(L"\uE7F4", Square(ix, iy, 44), 25, ink);
            if (wide)
            {
                c.Text(L"勿扰模式", RectF(ix + 32, cy - 21, r.right - 8, cy + 3), 14, ink, semibold);
                c.Text(active ? L"已开启" : L"已关闭", RectF(ix + 32, cy + 2, r.right - 8, cy + 21), 11.5f, active ? White(.97f) : t.subtext);
            }
            else if (tall)
                c.Text(focus ? L"勿扰" : L"投屏", RectF(r.left + 5, cy + 8, r.right - 5, cy + 33), 12.f, ink, semibold, 1);
            c.fixedInk = lock;
            hits_.push_back({r, id});
        }
    }
    else if (index == 4 || index == 5)
        PaintDeckSlider(c, t, r, index == 4);
    else if (index - 6 < deckItems_.Items().size())
    {
        const auto &item = deckItems_.Items()[index - 6];
        const auto id = Key(L"deck:run:", index - 6);
        hits_.push_back({r, id});
        if (hover_ == id)
        {
            const auto mask = liquid_.Mask(c, droplet_, int(index), r, deck::Liquid::Pass::Tile);
            c.Fill(r, radius, pressed_ == id ? t.press : t.hover);
        }
        if (!wide && !tall)
            PaintDeckItem(c, t, item, r, false);
        else if (!tall)
        {
            PaintDeckItem(c, t, item, Square(r.left + 36, cy, 59), false);
            c.Text(item.label, RectF(r.left + 68, cy - 22, r.right - 14, cy + 22), 13.5f, t.text, semibold, 0, true);
        }
        else
        {
            PaintDeckItem(c, t, item, Square(cx, cy - 14, wide ? 91.f : 62.f), false);
            c.Text(item.label, RectF(r.left + 8, cy + 29, r.right - 8, cy + 61), wide ? 14.f : 11.5f, t.text, semibold, 1);
        }
    }
    if (!editor_.Active())
        return;

    // Never dispatch the underlying app, radio or media controls while editing.
    hits_.resize(controls);
    const bool hot = deck::Contains(r, glassPoint_) && glassInside_;
    {
        const auto mask = liquid_.Mask(c, droplet_, int(index), r, deck::Liquid::Pass::Tile);
        c.Stroke(r, radius, D2D1::ColorF(0xD5F1FF, hot || moving ? .90f : .44f), hot || moving ? 1.8f : 1.f);
    }
    const auto grip = deck::Handle(r);
    const float gx = MidX(grip) - 2.f, gy = MidY(grip) - 2.f;
    const bool activeGrip = (moving && editor_.resize) || (hot && deck::Contains(grip, glassPoint_));
    c.Circle(gx, gy, 13.3f, D2D1::ColorF(activeGrip ? 0x007BEE : 0x152B43, .92f));
    c.Stroke(Square(gx, gy, 26.6f), 13.3f, White(.82f), 1.2f);
    c.Capsule(gx - 5, gy + 3, gx + 3, gy - 5, White(1), 2.f);
    c.Capsule(gx - .5f, gy + 5, gx + 5, gy - .5f, White(1), 2.f);
}

void ControlCenter::PaintMain(Canvas &c, const Theme &t)
{
    using namespace deck;
    for (const ShapeDip &piece : MainShapes())
    {
        if (c.panel)
            c.Fill(piece.rect, piece.radius, t.panel);
        const auto mask = liquid_.Mask(c, droplet_, piece.deckIndex, piece.rect);
        c.Gradient(piece.rect, piece.radius, White(.085f), White(.018f));
        c.Stroke(piece.rect, piece.radius, White(.20f), .75f);
        liquid_.Paint(c, piece.rect, piece.radius);
    }
    if (editor_.Active())
    {
        PaintLayoutHeader(c, t);
    }
    else
    {
        auto tap = [&](Rect r, const std::wstring &id, float corner) {
            const float h = Hover(c, id, hover_ == id);
            if (h > 0 || pressed_ == id)
                c.Fill(r, corner, pressed_ == id ? t.press : Fade(t.hover, h));
            hits_.push_back({r, id});
        };
        tap(kGrip, kResize, 21);
        const bool resizing = deckResize_.preview != 0;
        const float lift = resizing ? 1.5f : hover_ == kResize ? 1.f : 0.f;
        const auto gripInk = Fade(t.text, (resizing || hover_ == kResize) ? 1.f : .86f);
        const D2D1_POINT_2F triangle[]{{12.f - lift, 12.f - lift}, {30.f - lift, 12.f - lift}, {12.f - lift, 30.f - lift}};
        c.Polygon(triangle, gripInk, 2.6f);
        c.Capsule(17, 30, 30, 17, gripInk, 2.25f);
        tap(kAdd, L"deck:edit", 21);
        c.BeginGroup(1, liquid_.Scale(kAdd), MidX(kAdd), MidY(kAdd));
        c.Capsule(MidX(kAdd) - 8, 21, MidX(kAdd) + 8, 21, t.text, 2.7f);
        c.Capsule(MidX(kAdd), 13, MidX(kAdd), 29, t.text, 2.7f);
        c.EndGroup();
        tap(kPower, L"battery", 21);
        c.BeginGroup(1, liquid_.Scale(kPower), MidX(kPower), MidY(kPower));
        c.Glyph(L"\uE7E8", kPower, 20, t.text);
        c.EndGroup();
        const size_t pages = size_t(GridPages(Tiles()));
        const auto &items = deckItems_.Items();
        const float hold = editor_.hold.Progress(c.now);
        std::wstring title;
        if (hold > 0)
            title = L"长按编辑布局";
        else if (resizing)
        {
            title = std::to_wstring(deckResize_.preview) + L"%";
            if (deckShownZoom_ < deckResize_.preview)
                title += L" · 实际 " + std::to_wstring(deckShownZoom_) + L"%";
            else
                title = L"缩放  " + title;
        }
        else if (!deckZoomNote_.empty())
            title = deckZoomNote_;
        else if (hover_ == kResize)
            title = L"拖动调整大小";
        else if (!deckNote_.empty())
            title = deckNote_;
        else
        {
            for (size_t i = 0; i < items.size(); ++i)
                if (hover_ == Key(L"deck:run:", i))
                    title = items[i].label;
            if (hover_ == L"deck:arrange")
                title = L"编辑布局";
            if (hover_ == L"deck:edit")
                title = L"添加控制 · 调整大小";
            if (hover_ == L"battery")
                title = L"电源设置";
            if (hover_ == L"media:cycle")
                title = L"切换播放器";
            if (hover_ == L"media:app")
                title = L"打开播放器";
            if (hover_ == L"mute")
                title = status_.muted ? L"取消静音" : L"静音";
            if (hover_ == L"sound-page")
                title = L"声音与输出设备";
            if (hover_ == L"display-page")
                title = L"显示器亮度";
        }
        const float inset = pages > 1 ? 34.f : 10.f;
        if (pages > 1)
        {
            const auto prev = RectF(kInfo.left, 0, kInfo.left + inset, 42);
            const auto next = RectF(kInfo.right - inset, 0, kInfo.right, 42);
            tap(prev, L"deck:prev", 17);
            tap(next, L"deck:next", 17);
            c.Glyph(L"\uE76B", prev, 13, t.text);
            c.Glyph(L"\uE76C", next, 13, t.text);
            if (title.empty())
                title = L"控制  " + std::to_wstring(deckPage_ + 1) + L" / " + std::to_wstring(pages);
        }
        if (title.empty())
        {
            SYSTEMTIME now{};
            GetLocalTime(&now);
            wchar_t buffer[64]{};
            swprintf_s(buffer, L"%02u:%02u    %u月%u日", unsigned(now.wHour), unsigned(now.wMinute), unsigned(now.wMonth), unsigned(now.wDay));
            title = buffer;
            if (status_.battery)
                title += L"    " + std::to_wstring(status_.batteryPercent) + L"%";
        }
        const Rect edit = RectF(kInfo.left + inset, 0, kInfo.right - inset, 42);
        tap(edit, L"deck:arrange", 18);
        const float penX = edit.right - 11;
        c.Glyph(L"\uE70F", Square(penX, 21, 20), 13, t.text);
        c.Text(title, RectF(edit.left, 0, penX - 13, 42), pages > 1 ? 12.f : 13.f, t.text, semibold, 1);
        if (hold > 0)
        {
            const float left = edit.left + 12, right = edit.right - 12;
            c.Capsule(left, 34, right, 34, Fade(t.text, .17f), 2.5f);
            c.Capsule(left, 34, left + (right - left) * hold, 34, t.text, 2.5f);
        }
    }

    const auto &tiles = Tiles();
    const int front = editor_.Foreground();
    auto draw = [&](size_t i) {
        const Rect r = TileBounds(i);
        const bool stretched = Liquid::BeginLens(c, r, liquid_.Lens(r, int(i), editor_.Active()));
        PaintTile(c, t, i, r, TileRadius(r));
        if (stretched)
            c.EndGroup();
    };
    for (size_t i = 0; i < tiles.size(); ++i)
        if (tiles[i].page == int(deckPage_) && int(i) != front)
            draw(i);
    if (front >= 0)
        draw(size_t(front));
}

size_t ControlCenter::DeckRows() const
{
    const float room = HeightOf(Page::Customize) - 188.f;
    return size_t(std::clamp(int(room / 52.f), 1, 7));
}
void ControlCenter::ScrollChoices(int rows)
{
    const int maxScroll = std::max(0, int(deckChoices_.size()) - int(DeckRows()));
    deckScroll_ = size_t(std::clamp(int(deckScroll_) + rows, 0, maxScroll));
    hover_.clear();
    pressed_.clear();
    hits_.clear();
    surface_.Invalidate();
}
void ControlCenter::RefreshChoices()
{
    if (deckTab_ == DeckTab::Preferences)
        deckChoices_.clear();
    else if (deckTab_ == DeckTab::Manage)
        deckChoices_ = deckItems_.Items();
    else
    {
        deckChoices_ = deckItems_.Choices(deckQuery_);
        std::erase_if(deckChoices_, [&](const DeckItem &v) { return v.app != (deckTab_ == DeckTab::Apps) || (!v.app && v.id == L"dnd"); });
    }
    ScrollChoices(0);
}
void ControlCenter::DeckCatalogChanged(bool catalogUpdated)
{
    if (!surface_.Visible())
        return;
    if (catalogUpdated && page_ == Page::Customize && deckTab_ == DeckTab::Apps && pressed_.empty())
    {
        RefreshChoices();
        return;
    }
    if (page_ == Page::Main || page_ == Page::Customize)
        InvalidateRect(surface_.Hwnd(), nullptr, FALSE); // coalesce icon arrivals
}

void ControlCenter::PlaceDeckIme()
{
    const HWND hwnd = surface_.Hwnd();
    if (HIMC imc = ImmGetContext(hwnd))
    {
        RECT win{};
        GetWindowRect(hwnd, &win);
        const RECT content = surface_.Rect();
        const float s = surface_.Scale();
        const POINT pos{content.left - win.left + LONG(deckCaretX_ * s), content.top - win.top + LONG((cardTop_ + 138.f) * s)};
        COMPOSITIONFORM form{};
        form.dwStyle = CFS_POINT;
        form.ptCurrentPos = pos;
        ImmSetCompositionWindow(imc, &form);
        CANDIDATEFORM cand{0, CFS_CANDIDATEPOS, pos, {}};
        ImmSetCandidateWindow(imc, &cand);
        ImmReleaseContext(hwnd, imc);
    }
}
void ControlCenter::PaintPreferences(Canvas &c, const Theme &t)
{
    using Pref = deck::Preferences;
    constexpr const wchar_t *titles[] = {L"水滴融合", L"液态手感", L"悬停打开", L"移出收起"};
    constexpr const wchar_t *options[][4] = {
        {L"悬停和拖动", L"仅拖动", L"关闭"},
        {L"轻盈", L"自然", L"黏稠"},
        {L"仅点击", L"0.3 秒", L"0.5 秒", L"1 秒"},
        {L"立即", L"0.5 秒", L"1 秒", L"手动"}};
    constexpr const wchar_t *hints[] = {L"沿两张卡片的缝隙移动", L"拖动卡片时触发", L"卡片保持独立",
                                      L"快速贴合", L"柔和回弹", L"拉丝更明显"};
    const float h = HeightOf(Page::Customize);
    const float row = std::min(88.f, (h - 170.f) / 4.f);
    for (size_t group = 0; group < Pref::Count; ++group) {
        const float y = 108 + row * float(group);
        const float dy = std::min(30.f, row * .4f);
        const float height = std::min(38.f, row * .54f);
        const auto selected = preferences_.choice[group];
        c.Text(titles[group], RectF(21,y,115,y+dy), 14, t.text, semibold);
        if (group < 2 && row > 60)
            c.Text(hints[3*group+selected], RectF(116,y,319,y+dy), 11.5f, t.subtext, DWRITE_FONT_WEIGHT_NORMAL, 2);
        const float segment = 306.f / float(Pref::sizes[group]);
        c.Fill(RectF(14, y+dy, 326, y+dy+height), height/2, Fade(t.text,.09f));
        for (unsigned i=0; i<Pref::sizes[group]; ++i) {
            const auto id = Key(L"deck:pref:",group*4+i);
            const float x = 17 + segment*float(i);
            const auto r = RectF(x,y+dy+3,x+segment,y+dy+height-3);
            hits_.push_back({r,id});
            const bool on = i == selected;
            if (on || hover_ == id || pressed_ == id)
                c.Fill(r, height/2-3, on ? D2D1::ColorF(0x0069D9, .96f) : pressed_ == id ? t.press : t.hover);
            c.Text(options[group][i],r,13,on ? White(1) : t.text,on ? semibold : DWRITE_FONT_WEIGHT_NORMAL,1);
        }
    }
    const auto reset = RectF(109,h-67,231,h-34);
    c.Fill(reset,16,hover_ == L"deck:pref-reset" ? t.hover : Fade(t.text,.09f));
    c.Text(L"恢复默认偏好",reset,13,t.text,semibold,1);
    hits_.push_back({reset,L"deck:pref-reset"});
    const auto &note = deckZoomNote_.empty() ? deckNote_ : deckZoomNote_;
    c.Text(note.empty() ? L"自动保存 · 不改变布局和应用" : note, RectF(12,h-33,328,h-3),12,t.subtext,DWRITE_FONT_WEIGHT_NORMAL,1);
}

void ControlCenter::PaintCustomize(Canvas &c, const Theme &t)
{
    const float h = HeightOf(Page::Customize);
    const bool managed = deckTab_ == DeckTab::Manage;
    auto button = [&](Rect r, const std::wstring &id, const std::wstring &glyph, float size, D2D1_COLOR_F colour, bool enabled = true) {
        if (enabled)
        {
            hits_.push_back({r, id});
            if (hover_ == id || pressed_ == id)
                c.Fill(r, 12, pressed_ == id ? t.press : t.hover);
        }
        c.Glyph(glyph, r, size, enabled ? colour : t.faint);
    };
    c.Text(deckTab_ == DeckTab::Preferences ? L"交互偏好" : L"添加控制", RectF(20, 12, 112, 52), 20, t.text, semibold);
    const Rect zoom = RectF(116, 14, 249, 49);
    c.Fill(zoom, 17.5f, Fade(t.text, .10f));
    c.Stroke(zoom, 17.5f, Fade(t.text, .10f), .75f);
    auto zoomButton = [&](float left, float right, const wchar_t *id, const std::wstring &text, float size, bool enabled) {
        const Rect r = RectF(left, zoom.top, right, zoom.bottom);
        if (enabled)
        {
            hits_.push_back({r, id});
            if (hover_ == id || pressed_ == id)
                c.Fill(RectF(left + 1, 16, right - 1, 47), 15.5f, pressed_ == id ? t.press : t.hover);
        }
        c.Text(text, r, size, enabled ? t.text : t.faint, semibold, 1);
    };
    zoomButton(116, 154, L"deck:zoom-out", L"−", 19, deckZoom_ > deck::kZoomMin);
    zoomButton(154, 211, L"deck:zoom-reset", std::to_wstring(deckZoom_) + L"%", 13.5f, true);
    zoomButton(211, 249, L"deck:zoom-in", L"+", 19, deckZoom_ < deck::kZoomMax);
    const Rect done = RectF(261, 14, 323, 49);
    c.Fill(done, 18, D2D1::ColorF(0x007AFF, hover_ == L"deck:done" ? .82f : 1.f));
    c.Text(L"完成", done, 14, White(1), semibold, 1);
    hits_.push_back({done, L"deck:done"});
    const Rect tabs = RectF(14, 60, 326, 98);
    c.Fill(tabs, 19, Fade(t.text, .09f));
    const std::wstring tabsText[] = {L"系统控制", L"应用", L"已添加 " + std::to_wstring(deckItems_.Items().size()), L"偏好"};
    for (size_t i = 0; i < std::size(tabsText); ++i)
    {
        const Rect r = RectF(17 + 76.5f * float(i), 63, 93.5f + 76.5f * float(i), 95);
        const bool active = i == size_t(deckTab_);
        const auto id = Key(L"deck:tab:", i);
        if (active || hover_ == id)
            c.Fill(r, 16, Fade(t.text, active ? .18f : .07f));
        c.Text(tabsText[i], r, 12.5f, active ? t.text : t.subtext, active ? semibold : DWRITE_FONT_WEIGHT_NORMAL, 1);
        hits_.push_back({r, id});
    }
    if (deckTab_ == DeckTab::Preferences) {
        PaintPreferences(c,t);
        return;
    }
    const Rect field = RectF(14, 109, 326, 145);
    if (managed)
    {
        c.Text(L"用箭头调整顺序，点减号移除", field, 12, t.subtext, DWRITE_FONT_WEIGHT_NORMAL, 1);
    }
    else
    {
        c.Fill(field, 18, Fade(t.text, .09f));
        c.Glyph(L"\uE721", RectF(19, 109, 50, 145), 15, t.subtext);
        const std::wstring prompt = deckTab_ == DeckTab::Apps ? L"直接输入应用名或拼音首字母" : L"搜索系统控制";
        std::wstring visible = deckQuery_;
        while (visible.size() > 1 && c.TextWidth(visible, 12.5f) > 228.f)
            visible.erase(0, IS_HIGH_SURROGATE(visible[0]) ? 2 : 1);
        deckCaretX_ = visible.empty() ? 52.f : 54.f + c.TextWidth(visible, 12.5f);
        c.Text(visible.empty() ? prompt : visible, RectF(54, 109, 287, 145), 12.5f, visible.empty() ? t.subtext : t.text);
        c.Capsule(deckCaretX_, 120, deckCaretX_, 134, t.accent, 1.5f);
        if (!deckQuery_.empty())
            button(RectF(287, 110, 324, 144), L"deck:clear", L"\uE711", 12, t.subtext);
    }
    const size_t count = deckChoices_.size(), rows = DeckRows(), end = std::min(count, deckScroll_ + rows);
    if (!count)
    {
        c.Glyph(managed ? L"\uE710" : L"\uE721", RectF(130, 211, 210, 265), 28, t.faint);
        c.Text(managed ? L"还没有添加控制" : L"没有匹配的项目", RectF(16, 260, 324, 297), 15, t.text, semibold, 1);
        c.Text(managed ? L"切换到应用或系统控制进行添加" : L"请换个关键词试试", RectF(16, 297, 324, 319), 12, t.subtext, DWRITE_FONT_WEIGHT_NORMAL,
               1);
    }
    for (size_t i = deckScroll_; i < end; ++i)
    {
        const DeckItem &item = deckChoices_[i];
        const float y = 177 + 52 * float(i - deckScroll_);
        const bool selected = managed || deckItems_.Has(item);
        const std::wstring action = Key(L"deck:pick:", i);
        const Rect row = RectF(12, y - 24, 324, y + 24);
        if (!managed && (hover_ == action || pressed_ == action))
            c.Fill(row, 14, pressed_ == action ? t.press : t.hover);
        c.Fill(Square(39, y, 36), 12, Fade(t.text, .09f));
        PaintDeckItem(c, t, item, Square(39, y, 36), true);
        c.Text(item.label, RectF(67, y - 17, managed ? 201.f : 270.f, y + 17), 13.5f, t.text, DWRITE_FONT_WEIGHT_MEDIUM);
        if (managed)
        {
            button(RectF(204, y - 19, 242, y + 19), Key(L"deck:up:", i), L"\uE70E", 14, t.text, i > 0);
            button(RectF(242, y - 19, 280, y + 19), Key(L"deck:down:", i), L"\uE70D", 14, t.text, i + 1 < count);
            button(RectF(282, y - 19, 320, y + 19), Key(L"deck:remove:", i), L"\uE738", 17, D2D1::ColorF(0xFF635E));
        }
        else
        {
            c.Circle(299, y, 14, selected ? D2D1::ColorF(0x087AFF) : Fade(t.text, .115f));
            c.Glyph(selected ? L"\uE73E" : L"\uE710", Square(299, y, 28), 13, selected ? White(1) : t.text);
            hits_.push_back({row, action});
        }
        if (i + 1 < end)
            c.Line(65, y + 26, 312, y + 26, Fade(t.text, .08f));
    }
    if (count > rows)
    {
        const float runway = 52.f * float(rows) - 12.f, len = std::max(22.f, runway * float(rows) / float(count));
        const float y = 157 + (runway - len) * float(deckScroll_) / float(count - rows);
        c.Fill(RectF(330, y, 333, y + len), 1.5f, Fade(t.text, .35f));
    }
    const float cy = h - 22;
    button(Square(34, cy, 36), L"deck:prior", L"\uE70E", 14, t.text, deckScroll_ > 0);
    button(Square(306, cy, 36), L"deck:later", L"\uE70D", 14, t.text, end < count);
    std::wstring note = deckZoomNote_;
    if (note.empty() && hover_.starts_with(L"deck:zoom-"))
        note = L"点数字还原 · 主面板 Ctrl+滚轮缩放";
    if (note.empty())
        note = deckNote_;
    if (note.empty())
    {
        if (count)
            note = std::to_wstring(deckScroll_ + 1) + L"–" + std::to_wstring(end) + L" / " + std::to_wstring(count) + L"   ·   ";
        note += deckShownZoom_ < deckZoom_ ? L"屏幕适配 " + std::to_wstring(deckShownZoom_) + L"%" : L"主面板 Ctrl+滚轮缩放";
    }
    c.Text(note, RectF(54, cy - 13, 286, cy + 13), 12, t.subtext, DWRITE_FONT_WEIGHT_NORMAL, 1);
}

bool ControlCenter::DeckWheel(POINT pt, int notches)
{
    if (page_ == Page::Customize)
    {
        if (notches && deckTab_ != DeckTab::Preferences)
        {
            deckNote_.clear();
            ScrollChoices(-notches * 3);
        }
        return true;
    }
    if (page_ != Page::Main || !notches || deck::GridPages(Tiles()) <= 1)
        return false;
    const auto hit = HitAt(surface_.ScreenToContent(pt));
    if (hit.starts_with(L"deck:run:") || hit == L"deck:prev" || hit == L"deck:next" || hit == L"deck:arrange" || hit.empty())
        return DeckAction(notches < 0 ? L"deck:next" : L"deck:prev");
    return false;
}

bool ControlCenter::DeckKey(UINT message, WPARAM key)
{
    if (message == WM_KEYDOWN)
    {
        if (key == VK_ESCAPE)
        {
            if (!deckQuery_.empty())
                return DeckAction(L"deck:clear");
            return DeckAction(L"deck:done");
        }
        if (key == VK_UP || key == VK_DOWN || key == VK_PRIOR || key == VK_NEXT)
        {
            ScrollChoices((key == VK_UP || key == VK_PRIOR ? -1 : 1) * (key == VK_PRIOR || key == VK_NEXT ? int(DeckRows()) : 1));
            return true;
        }
        return key == VK_BACK;
    }
    if (deckTab_ == DeckTab::Manage || deckTab_ == DeckTab::Preferences)
        return false;
    if (key == 22)
    { // WM_CHAR from Ctrl+V: accept a single plain-text search, never a command.
        if (OpenClipboard(surface_.Hwnd()))
        {
            if (HANDLE data = GetClipboardData(CF_UNICODETEXT))
            {
                const size_t count = GlobalSize(data) / sizeof(wchar_t);
                if (const auto *p = static_cast<const wchar_t *>(GlobalLock(data)))
                {
                    for (size_t i = 0; i < count && p[i] >= 32 && deckQuery_.size() < 48; ++i)
                        deckQuery_ += p[i];
                    GlobalUnlock(data);
                }
            }
            CloseClipboard();
        }
    }
    else if (key == VK_BACK)
    {
        if (!deckQuery_.empty())
        {
            const bool pair = deckQuery_.size() >= 2 && IS_LOW_SURROGATE(deckQuery_.back()) && IS_HIGH_SURROGATE(deckQuery_[deckQuery_.size() - 2]);
            deckQuery_.resize(deckQuery_.size() - (pair ? 2 : 1));
        }
    }
    else if (key == VK_RETURN)
    {
        if (deckChoices_.size() == 1 && !deckItems_.Has(deckChoices_[0]))
            return DeckAction(L"deck:pick:0");
        return true;
    }
    else if (key >= 32 && key <= 0xFFFF && deckQuery_.size() < 48)
        deckQuery_ += wchar_t(key);
    else
        return false;
    deckNote_.clear();
    deckScroll_ = 0;
    RefreshChoices();
    return true;
}

bool ControlCenter::DeckAction(const std::wstring &id)
{
    if (LayoutAction(id))
        return true;
    deckNote_.clear();
    deckZoomNote_.clear();
    if (id == L"deck:zoom-reset" || id == L"deck:zoom-in" || id == L"deck:zoom-out")
    {
        ChangeDeckZoom(id == L"deck:zoom-reset" ? deck::kZoomDefault : deckZoom_ + (id == L"deck:zoom-in" ? deck::kZoomStep : -deck::kZoomStep));
        return true;
    }
    const size_t index = ParseIndex(id);
    const auto &current = deckItems_.Items();

    if (id == L"deck:edit")
    {
        deckTab_ = DeckTab::Apps;
        deckQuery_.clear();
        deckScroll_ = 0;
        ShowPage(Page::Customize);
        RefreshChoices();
        if (g_app.catalog && g_app.catalog->Loaded())
            g_app.catalog->Refresh();
    }
    else if (id == L"deck:done")
    {
        deckQuery_.clear();
        deckPage_ = std::min(deckPage_, size_t(deck::GridPages(Tiles()) - 1));
        ReadModules();
        ShowPage(Page::Main);
    }
    else if (id == L"deck:prev" || id == L"deck:next")
    {
        const auto pages = size_t(deck::GridPages(Tiles()));
        deckPage_ = (deckPage_ + (id == L"deck:next" ? 1 : pages - 1)) % pages;
        hover_.clear();
        hits_.clear();
    }
    else if (id.starts_with(L"deck:run:") && index < current.size())
    {
        const auto item = current[index];
        if (item.app)
        {
            if (deckItems_.Launch(item))
                Close();
            else
                deckNote_ = L"应用不可用，请重新添加";
        }
        else
        {
            bool known = false;
            const auto state = ModuleOn(item.id, known);
            if (!state)
                deckNote_ = known ? L"此设备不支持该控制" : L"正在读取设备状态";
            else
                FlipModule(item.id);
        }
    }
    else if (id == L"deck:prior" || id == L"deck:later")
    {
        ScrollChoices((id == L"deck:later" ? 1 : -1) * int(DeckRows()));
    }
    else if (page_ == Page::Customize && deckTab_ == DeckTab::Preferences &&
             (id == L"deck:pref-reset" || id.starts_with(L"deck:pref:")))
        ChangePreference(index, id == L"deck:pref-reset");
    else if (id == L"deck:clear" || (id.starts_with(L"deck:tab:") && index < 4))
    {
        if (index < 4)
            deckTab_ = DeckTab(index);
        deckQuery_.clear();
        deckScroll_ = 0;
        RefreshChoices();
    }
    else if (id.starts_with(L"deck:pick:") && index < deckChoices_.size())
    {
        const auto item = deckChoices_[index];
        if (deckItems_.Has(item))
            deckNote_ = L"已添加，可在「已添加」中整理";
        else if (current.size() >= DeckItems::kMax)
            deckNote_ = L"已满 48 项，请先移除部分控制";
        else if (deckItems_.Add(item))
        {
            deckPage_ = size_t(Tiles().back().page);
            deckNote_ = L"已添加  " + item.label;
        }
        else
            deckNote_ = L"添加失败，请检查配置或应用";
    }
    else if (deckTab_ == DeckTab::Manage && index < current.size())
    {
        bool saved = false;
        size_t target = index;
        if (id.starts_with(L"deck:remove:"))
            saved = deckItems_.Remove(index);
        else if (id.starts_with(L"deck:up:") && index > 0)
            saved = deckItems_.Move(index, target = index - 1);
        else if (id.starts_with(L"deck:down:") && index + 1 < current.size())
            saved = deckItems_.Move(index, target = index + 1);
        if (saved)
        {
            deckPage_ = current.empty() ? 0 : size_t(Tiles()[6 + std::min(target, current.size() - 1)].page);
            if (target < deckScroll_)
                deckScroll_ = target;
            if (target >= deckScroll_ + DeckRows())
                deckScroll_ = target + 1 - DeckRows();
            deckNote_ = id.starts_with(L"deck:remove:") ? L"已移除" : L"顺序已保存";
        }
        else
            deckNote_ = L"保存失败，原设置已保留";
        RefreshChoices();
    }
    surface_.Invalidate();
    return true;
}
} // namespace atrium
