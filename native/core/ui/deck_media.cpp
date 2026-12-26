#include "ui/deck_media.h"

#include "clock.h"
#include "shell/deck_player.h"
#include "log.h"
#include "posted.h"
#include "ui/now_playing_card.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace atrium
{
namespace
{

constexpr UINT kSnapshot = WM_APP + 0x390;
constexpr UINT_PTR kProgress = 0xD390;

bool CanScrub(const MediaSnapshot &s)
{
    // Windows uses signed 100-ns ticks. Only the seek command needs this
    // conversion; a player may supply a real timeline without supporting seek.
    return s.active && s.canSeek && s.timeline.Seekable() && s.timeline.startUs >= 0 &&
           s.timeline.endUs <= std::numeric_limits<int64_t>::max() / 10 && s.state != MediaPlaybackState::Changing;
}

bool Enabled(const MediaSnapshot &s, const std::wstring &id)
{
    return s.active &&
           ((id == DeckMedia::kSeek && CanScrub(s)) || (id == L"media:previous" && s.canPrevious) || (id == L"media:play" && s.canPlayPause) ||
            (id == L"media:next" && s.canNext) || (id == L"media:cycle" && s.sessionCount > 1) || id == L"media:app");
}

bool SameTrack(const MediaSnapshot &a, const MediaSnapshot &b)
{
    // Ignore the moving clock and late-arriving artwork.
    return a.sessionId == b.sessionId && a.appId == b.appId && a.title == b.title && a.artist == b.artist && a.album == b.album;
}

D2D1_COLOR_F Opacity(D2D1_COLOR_F color, float amount)
{
    color.a *= amount;
    return color;
}

// All geometry is local to the card. The painted bands are also the interaction
// bands, so a resized/moved card never needs a second layout for hit testing.
struct MediaLayout
{
    D2D1_RECT_F art{}, info{}, change{}, controls{}, track{};
    bool strip = false, inlineControls = false, portrait = false, sourceRow = false;
};

MediaLayout LayoutFor(float w, float h, bool multiple)
{
    using D2D1::RectF;
    MediaLayout m;
    const bool narrow = w < 210.f;
    m.strip = h < 116.f;
    m.inlineControls = m.strip && w >= 304.f;
    m.portrait = narrow && h >= 205.f;
    const float pad = m.strip ? (narrow ? 10.f : 11.f) : narrow ? 13.f : std::clamp(h * .11f, 14.f, 18.f);
    const float right = w - pad;
    const float button = m.strip || narrow ? 25.f : 32.f;
    if (m.strip)
    {
        // One grid row: keep all three transport keys, even at two columns.
        const float side = std::min(h - pad * 2, narrow ? 49.f : 62.f), top = (h - side) * .5f;
        m.art = RectF(pad, top, pad + side, top + side);
        const float start = m.art.right + (narrow ? 8.f : 11.f);
        if (m.inlineControls)
        {
            const float split = right - 111.f, y = h - 18.f;
            m.info = RectF(start, 5.f, split - 8.f, y - 11.f);
            m.controls = RectF(split, m.info.top, right, m.info.bottom);
            m.track = RectF(start + 43.f, y - 10.f, right - 48.f, y + 10.f);
        }
        else
        {
            const float split = h * (narrow ? .45f : .515f);
            m.info = RectF(start, narrow ? 9.f : 5.f, right, split);
            m.controls = RectF(start, split, right, h - 7.f);
        }
    }
    else
    {
        // Two rows use an artwork/header row above the keys. On wide cards the
        // sleeve can instead occupy the full left column. Three rows give the
        // sleeve more space and bring transport and timeline back to full width.
        const bool landscape = w >= 300.f && h < 205.f;
        const float y = h - pad - 20.f, keys = std::clamp(h * .28f, 32.f, 54.f);
        const float bottom = y - 12.f, head = bottom - keys;
        const float gap = narrow ? 8.f : 13.f;
        float start = pad;
        if (landscape)
        {
            const float side = std::min(h - 2 * pad, w * .39f), top = (h - side) * .5f;
            m.art = RectF(pad, top, pad + side, top + side);
            start = m.art.right + gap;
            m.info = RectF(start, pad - 4.f, right, head);
        }
        else if (m.portrait)
        {
            const float side = std::min(w - 2 * (pad + (multiple ? button + 4.f : 0.f)), head - pad - 50.f);
            m.art = RectF((w - side) * .5f, pad, (w + side) * .5f, pad + side);
            m.info = RectF(pad, m.art.bottom + 3.f, right, head - 3.f);
        }
        else
        {
            const float top = pad - 2.f, base = head - 3.f;
            const float side = std::min(base - top, w * (narrow ? .28f : .40f));
            const float artY = (base + top - side) * .5f;
            m.art = RectF(pad, artY, pad + side, artY + side);
            m.info = RectF(m.art.right + gap, top, right, base);
            m.sourceRow = !narrow && base - top >= 88.f;
        }
        m.controls = RectF(start, head, right, bottom);
        m.track = RectF(start, y - 11.f, right, y + 11.f);
    }
    if (multiple)
    {
        const float y = m.portrait ? pad : m.sourceRow ? m.info.top : (m.info.top + m.info.bottom - button) * .5f;
        m.change = RectF(m.info.right - button, y, m.info.right, y + button);
        if (!m.portrait && !m.sourceRow)
            m.info.right = m.change.left - 4.f;
    }
    return m;
}

void PaintAlbumLight(Canvas &c, const deck::AlbumTransition &transition, const MediaLayout &layout, float w, float h, float radius)
{
    const auto light = transition.At(c.now);
    if (transition.Running(c.now))
        c.Continue();
    if (light.strength <= 0)
        return;

    // Already in the card's translated group. Use the same continuous corners as
    // the glass, inset just enough to leave its specular rim untouched. These
    // brushes obey parent opacity during page transitions and need no blur pass.
    constexpr float inset = 1.25f;
    const auto bounds = D2D1::RectF(inset, inset, w - inset, h - inset);
    const float corner = std::max(0.f, std::min(radius, std::min(w, h) * .5f) - inset);
    const auto &art = layout.art;
    const float x = (art.left + art.right) * .5f, y = (art.top + art.bottom) * .5f;
    const float headInk = c.DarkAt(layout.info), keysInk = c.DarkAt(layout.controls);
    const bool down = layout.portrait || (!layout.strip && layout.controls.left < art.right);
    const auto primary = deck::AlbumLight(light.primary, headInk, light.strength);
    const auto accent = deck::AlbumLight(light.secondary, keysInk, light.strength);
    c.Gradient(bounds, corner, Opacity(primary, .285f), Opacity(accent, .115f), down);

    // Keep the bright part of each radial falloff just inside an edge. The
    // larger pool follows the sleeve, the smaller one lights the opposite rim.
    const float d = std::hypot(w, h);
    c.Ripple(bounds, corner, down ? x : -.39f * d, down ? -.39f * d : y, .27f, Opacity(primary, .36f));
    c.Ripple(bounds, corner, w + .22f * d, h + .22f * d, .215f, Opacity(accent, .24f));
}

} // namespace

DeckMedia::~DeckMedia()
{
    SetVisible(nullptr, false);
}

void DeckMedia::SetVisible(HWND target, bool visible)
{
    if (!visible)
        target = nullptr;
    if (target == target_)
        return;
    CancelPress();
    if (target_)
    {
        if (ticking_)
            KillTimer(target_, kProgress);
        ticking_ = false;
        watcher_.reset(); // stop the producer before reclaiming queued snapshots
        MSG msg{};
        while (PeekMessageW(&msg, target_, kSnapshot, kSnapshot, PM_REMOVE))
            TakePosted<MediaSnapshot>(msg.lParam).reset();
        session_ = {};
        cover_ = {};
        albumLight_ = {};
        coverKey_.clear();
    }
    target_ = target;
    if (!target_)
        return;
    watcher_ = std::make_unique<MediaSessionWatcher>(target_, kSnapshot, nullptr, true);
    // No high-frequency animation meter; window fallback reads only its own app's level.
    watcher_->SetSamplingActive(false);
    watcher_->SetFilter(true, L"all", {});
}

bool DeckMedia::OnMessage(UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_TIMER && w == kProgress)
    {
        if (target_ && ticking_)
            InvalidateRect(target_, nullptr, FALSE);
        return true;
    }
    if (m != kSnapshot)
        return false;
    auto snapshot = TakePosted<MediaSnapshot>(l);
    if (!snapshot || !target_ || !watcher_)
        return true;
    if (Pressed() &&
        (!SameTrack(session_, *snapshot) || !Enabled(*snapshot, pressed_) ||
         (pressed_ == kSeek && (session_.timeline.startUs != snapshot->timeline.startUs || session_.timeline.endUs != snapshot->timeline.endUs))))
        CancelPress();
    if (session_.artwork != snapshot->artwork)
    {
        const auto &art = snapshot->artwork;
        albumLight_.Set(art ? deck::SampleAlbum(*art) : deck::AlbumPalette{}, ClockMs());
        cover_ = art && !art->Empty() ? RoundArtwork(*art, 0.23f) : IconImage{};
        // Canvas caches by key. A fresh watcher can restart artworkVersion at 1.
        coverKey_ = L"media:cover:" + std::to_wstring(++coverSerial_);
    }
    if (snapshot->active && (!session_.active || session_.sessionId != snapshot->sessionId || session_.state != snapshot->state))
        Log(L"deck media: source=%s title=%d artist=%d playing=%d", snapshot->sessionId == kCloudWindowId ? L"window" : L"system",
            int(!snapshot->title.empty()), int(!snapshot->artist.empty()), int(snapshot->state == MediaPlaybackState::Playing));
    if (snapshot->active && ((!session_.artwork && snapshot->artwork) || (!session_.canSeek && snapshot->canSeek)))
        Log(L"deck media: cover=%d timeline=%d seek=%d controls=%d", int(bool(snapshot->artwork)), int(snapshot->timeline.Seekable()),
            int(snapshot->canSeek), int(snapshot->canPlayPause));
    session_ = std::move(*snapshot);
    const bool tick = session_.active && session_.state == MediaPlaybackState::Playing && session_.timeline.Seekable();
    if (tick && !ticking_)
        ticking_ = SetTimer(target_, kProgress, 350, nullptr) != 0;
    else if (!tick && ticking_)
    {
        KillTimer(target_, kProgress);
        ticking_ = false;
    }
    InvalidateRect(target_, nullptr, FALSE);
    return true;
}

bool DeckMedia::BeginPress(const std::wstring &id)
{
    CancelPress();
    if (!target_ || !watcher_ || !Enabled(session_, id))
        return false;
    pressed_ = id;
    return true;
}

void DeckMedia::UpdateSeek(float x, D2D1_RECT_F track, bool commit)
{
    if (pressed_ != kSeek || !target_ || GetCapture() != target_ || !watcher_ || !CanScrub(session_) || !(track.right > track.left))
        return;
    const auto &tl = session_.timeline;
    const double fraction = std::clamp((double(x) - track.left) / (double(track.right) - track.left), 0., 1.);
    previewUs_ = std::clamp(tl.startUs + int64_t(std::llround(double(tl.endUs - tl.startUs) * fraction)), tl.startUs, tl.endUs);
    if (commit)
    {
        // Consume before dispatch. A subsequent capture change or button-up cannot replay this command.
        CancelPress();
        watcher_->DeckCommand(session_, MediaCommand::Seek, previewUs_);
    }
}

void DeckMedia::Paint(Canvas &c, const Theme &t, D2D1_RECT_F card, const std::wstring &hover,
                      const std::function<void(D2D1_RECT_F, const std::wstring &)> &hit, float cardRadius)
{
    using D2D1::RectF;
    const float width = card.right - card.left, height = card.bottom - card.top;
    if (!(width > 0 && height > 0))
        return;
    const bool active = session_.active;
    const bool playing = active && session_.state == MediaPlaybackState::Playing;
    const bool multiple = active && session_.sessionCount > 1;
    // The grid normally supplies at least two cells by one. A shrinking drag
    // preview can be smaller: keep its proportions and hit coordinates in sync.
    const float scale = std::min({1.f, width / 165.f, height / 77.5f});
    const auto layout = LayoutFor(width / scale, height / scale, multiple);
    const auto &art = layout.art;
    const float side = art.right - art.left, corner = side * .23f;
    c.BeginGroup(1.f, scale, 0.f, 0.f, card.left, card.top);
    const float glassRadius = cardRadius > 0 ? cardRadius / scale : layout.strip ? height * .5f / scale : 32.f;
    PaintAlbumLight(c, albumLight_, layout, width / scale, height / scale, glassRadius);
    auto target = [&](D2D1_RECT_F r, const std::wstring &id) {
        if (hit)
            hit(RectF(card.left + r.left * scale, card.top + r.top * scale, card.left + r.right * scale, card.top + r.bottom * scale), id);
    };
    auto over = [&](const std::wstring &id) { return hit && hover == id; };

    if (active && !cover_.Empty())
        c.Image(coverKey_, cover_, art);
    else if (session_.sessionId == kCloudWindowId)
    {
        // A record sleeve for a caption-only player, not a guessed album cover.
        const float x = art.left + side * .5f, y = art.top + side * .5f;
        c.Gradient(art, corner, D2D1::ColorF(0xFF7974, .86f), D2D1::ColorF(0xB61E47, .91f));
        c.Circle(x, y, side * .385f, D2D1::ColorF(0x191421, .94f));
        for (const float f : {.345f, .30f, .255f, .215f})
        {
            const float r = side * f;
            c.Stroke(RectF(x - r, y - r, x + r, y + r), r, D2D1::ColorF(0xFFFFFF, .095f), .9f);
        }
        c.Circle(x, y, side * .16f, D2D1::ColorF(0xF3525A));
        c.Circle(x, y, side * .032f, D2D1::ColorF(0xFFF3E2));
        c.Stroke(art, corner, D2D1::ColorF(0xFFFFFF, .26f), .85f);
    }
    else
    {
        c.Gradient(art, corner, Opacity(t.text, .16f), Opacity(t.text, .055f));
        c.Glyph(L"\uE8D6", art, std::clamp(side * .37f, 16.f, 40.f), Opacity(t.text, .64f));
    }
    if (active)
    {
        target(art, L"media:app");
        if (over(L"media:app"))
            c.Fill(art, corner, pressed_ == hover ? t.press : t.hover);
    }

    auto info = layout.info;
    const auto &change = layout.change;
    const std::wstring number = multiple ? std::to_wstring(session_.sessionIndex + 1) + L"/" + std::to_wstring(session_.sessionCount) : L"";
    const std::wstring title = active && !session_.title.empty()     ? session_.title
                               : active && !session_.appName.empty() ? session_.appName
                                                                     : L"未在播放";
    if (layout.sourceRow && active && (multiple || (!session_.appName.empty() && title != session_.appName)))
    {
        // Extra space on tall cards gets a dedicated source row, off the artwork.
        const float end = multiple ? change.left - 6.f : info.right;
        const auto row = RectF(info.left, info.top, end, info.top + 32.f);
        if (multiple)
            c.Text(number, row, 11.f, t.subtext, DWRITE_FONT_WEIGHT_MEDIUM, 2);
        if (!session_.appName.empty() && title != session_.appName)
            c.Text(session_.appName, RectF(row.left, row.top, multiple ? end - 32.f : end, row.bottom), 12.f, t.subtext, DWRITE_FONT_WEIGHT_MEDIUM);
        info.top = row.bottom;
    }
    else if (multiple && side >= 43.f)
    {
        const bool label = side >= 82.f;
        const float inset = label ? 5.f : 3.f, bar = label ? 23.f : 16.f;
        const auto plate = RectF(art.left + inset, art.bottom - inset - bar, art.right - inset, art.bottom - inset);
        c.Fill(plate, bar * .5f, D2D1::ColorF(0x0E1019, .73f));
        const bool halo = c.halo;
        c.halo = false;
        const auto white = D2D1::ColorF(0xFFFFFF, .98f);
        if (label)
            c.Text(session_.appName, RectF(plate.left + 7, plate.top, plate.right - 32, plate.bottom), 10.5f, white, DWRITE_FONT_WEIGHT_MEDIUM);
        c.Text(number, label ? RectF(plate.right - 32, plate.top, plate.right - 6, plate.bottom) : plate, 10.f, white,
               DWRITE_FONT_WEIGHT_SEMI_BOLD, label ? 2 : 1);
        c.halo = halo;
    }
    if (multiple)
    {
        const float r = (change.right - change.left) * .5f;
        c.Fill(change, r, over(L"media:cycle") ? (pressed_ == hover ? t.press : t.hover) : Opacity(t.text, .1f));
        c.Glyph(L"\uE8B1", change, r * .95f, t.text);
        target(change, L"media:cycle");
    }
    const bool compact = layout.strip || info.right - info.left < 94.f;
    const int align = layout.portrait ? 1 : 0;
    const float size = compact ? 13.5f : layout.sourceRow ? 17.f : 15.5f;
    const float center = (info.top + info.bottom) * .5f;
    const std::wstring byline = !active ? L"" : !session_.artist.empty() ? session_.artist
                                  : layout.sourceRow || session_.appName == title ? L"" : session_.appName;
    if (!byline.empty() && info.bottom - info.top >= 33.f)
    {
        const float split = center + 2.f;
        const float half = std::min((info.bottom - info.top) * .5f, layout.sourceRow ? 25.f : 21.f);
        c.Text(title, RectF(info.left, center - half, info.right, split), size, t.text, DWRITE_FONT_WEIGHT_SEMI_BOLD, align);
        c.Text(byline, RectF(info.left, split, info.right, center + half), compact ? 11.f : 12.f, t.subtext, DWRITE_FONT_WEIGHT_NORMAL, align);
    }
    else
        c.Text(title, info, size, t.text, DWRITE_FONT_WEIGHT_SEMI_BOLD, align);

    const auto &keys = layout.controls;
    const float step = (keys.right - keys.left) / 3.f;
    const float markScale = std::min({1.f, step / 37.f, (keys.bottom - keys.top) / 37.f});
    auto transport = [&](int index, const std::wstring &id) {
        const float left = keys.left + step * float(index + 1);
        const auto box = RectF(left, keys.top, left + step, keys.bottom);
        const auto pos = D2D1::Point2F(left + step * .5f, (keys.top + keys.bottom) * .5f);
        const bool enabled = Enabled(session_, id);
        const bool down = enabled && pressed_ == id && over(id);
        if (enabled)
        {
            target(box, id);
            if (over(id))
                c.Circle(pos.x, pos.y, markScale * 18.f, down ? t.press : t.hover);
        }
        c.BeginGroup(1.f, markScale * (down ? .87f : 1.f), pos.x, pos.y);
        PaintMediaMark(c, pos, index == 0, playing, index, enabled ? t.text : Opacity(t.text, .45f));
        c.EndGroup();
    };
    transport(-1, L"media:previous");
    transport(0, L"media:play");
    transport(1, L"media:next");
    const auto &track = layout.track;
    if (track.right <= track.left)
    {
        c.EndGroup();
        return;
    }
    const float start = track.left, right = track.right, mid = (start + right) * .5f;
    const float trackY = (track.top + track.bottom) * .5f;
    const auto &timeline = session_.timeline;
    if (active && !timeline.Seekable())
    {
        const auto footer = layout.inlineControls ? RectF(info.left, track.top, keys.right, track.bottom)
                                                  : RectF(start, track.top, right, track.bottom + 13.f);
        const bool cloud = session_.sessionId == kCloudWindowId;
        const std::wstring reason = cloud && !session_.canPlayPause ? L"暂未取得播放进度" : L"暂无进度信息";
        const bool shortLabel = session_.appName.empty() || footer.right - footer.left < 176.f || layout.sourceRow;
        if (!shortLabel && cloud && session_.canPlayPause)
        {
            c.Circle(footer.left + 5.f, (footer.top + footer.bottom) * .5f, 3.5f, playing ? D2D1::ColorF(0x36D596) : Opacity(t.text, .42f));
            c.Text(session_.appName + L"  ·  " + reason, RectF(footer.left + 15.f, footer.top, footer.right, footer.bottom), 11.5f, t.subtext);
        }
        else
            c.Text(shortLabel ? reason : session_.appName + L"  ·  " + reason, footer, 11.5f, t.subtext, DWRITE_FONT_WEIGHT_MEDIUM, 1);
        c.EndGroup();
        return;
    }
    const bool scrub = CanScrub(session_), dragging = hit && pressed_ == kSeek;
    const bool hot = scrub && (dragging || over(kSeek));
    if (scrub)
        target(track, kSeek);
    std::wstring elapsed = L"–:––", remaining = L"–:––";
    const float radius = hot ? 3.25f : 2.5f;
    c.Fill(RectF(start, trackY - radius, right, trackY + radius), radius, Opacity(t.text, hot ? .31f : .21f));
    if (active && timeline.Seekable())
    {
        const double now = double(dragging ? previewUs_ : timeline.PositionUs(c.now)), first = double(timeline.startUs),
                     last = double(timeline.endUs);
        const float fraction = std::clamp(float((now - first) / std::max(last - first, 1.)), 0.f, 1.f);
        const float knob = start + (right - start) * fraction;
        if (fraction > 0)
            c.Fill(RectF(start, trackY - radius, std::max(start + 2 * radius, knob), trackY + radius), radius, t.text);
        if (scrub)
        {
            const float thumb = dragging ? 6.5f : hot ? 5.5f : 3.5f;
            c.Circle(knob, trackY, thumb + 1, D2D1::ColorF(0, 0, 0, .18f));
            c.Circle(knob, trackY, thumb, t.text);
        }
        const auto time = [](double us) {
            const auto sec = static_cast<long long>(std::max(0., us) / 1e6);
            const auto mm = sec / 60;
            return (mm >= 60 ? std::to_wstring(mm / 60) + L":" + (mm % 60 < 10 ? L"0" : L"") : L"") + std::to_wstring(mm % 60) +
                   (sec % 60 < 10 ? L":0" : L":") + std::to_wstring(sec % 60);
        };
        elapsed = time(now - first);
        remaining = L"−" + time(last - now);
    }
    const auto firstTime = layout.inlineControls ? RectF(info.left, track.top, start - 8.f, track.bottom)
                                                 : RectF(start, trackY + 7.f, mid, trackY + 25.f);
    const auto lastTime = layout.inlineControls ? RectF(right + 8.f, track.top, keys.right, track.bottom)
                                                : RectF(mid, trackY + 7.f, right, trackY + 25.f);
    const float timeSize = layout.inlineControls ? 10.f : 11.f;
    c.Text(elapsed, firstTime, timeSize, hot ? t.text : t.subtext);
    c.Text(remaining, lastTime, timeSize, hot ? t.text : t.subtext, DWRITE_FONT_WEIGHT_NORMAL, 2);
    c.EndGroup();
}

bool DeckMedia::Click(const std::wstring &id)
{
    if (!id.starts_with(L"media:"))
        return false;
    if (!watcher_ || !session_.active)
        return true;
    if (id == L"media:cycle" && session_.sessionCount > 1)
        watcher_->DeckCommand(session_, MediaCommand::NextSession);
    else if (id == L"media:app")
        watcher_->DeckCommand(session_, MediaCommand::ActivateApp);
    else if (id == L"media:previous" && session_.canPrevious)
        watcher_->DeckCommand(session_, MediaCommand::Previous);
    else if (id == L"media:play" && session_.canPlayPause)
        watcher_->DeckCommand(session_, MediaCommand::PlayPause);
    else if (id == L"media:next" && session_.canNext)
        watcher_->DeckCommand(session_, MediaCommand::Next);
    return true;
}

} // namespace atrium
