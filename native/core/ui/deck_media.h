#pragma once

#include "shell/media_session.h"
#include "ui/deck_palette.h"
#include "ui/popup_theme.h"

#include <functional>
#include <memory>
#include <string>

namespace atrium
{

class Canvas;

// A media-session view inside the control centre. UI-thread lifetime; the
// owner's Surface must outlive this member so pending snapshots can be drained.
class DeckMedia
{
  public:
    DeckMedia() = default;
    ~DeckMedia();
    DeckMedia(const DeckMedia &) = delete;
    DeckMedia &operator=(const DeckMedia &) = delete;

    void SetVisible(HWND target, bool visible);
    bool OnMessage(UINT m, WPARAM w, LPARAM l);
    void Paint(Canvas &c, const Theme &t, D2D1_RECT_F card, const std::wstring &hover,
               const std::function<void(D2D1_RECT_F, const std::wstring &)> &hit, float cardRadius = 0.f);
    static constexpr wchar_t kSeek[] = L"media:seek";
    bool BeginPress(const std::wstring &id);
    bool Pressed() const { return !pressed_.empty(); }
    void CancelPress() { pressed_.clear(); }
    // Track bounds and x are both page DIPs, including any horizontal page animation.
    void UpdateSeek(float x, D2D1_RECT_F track, bool commit);
    bool Click(const std::wstring &id);

  private:
    HWND target_ = nullptr;
    std::unique_ptr<MediaSessionWatcher> watcher_;
    MediaSnapshot session_;
    std::wstring pressed_;
    int64_t previewUs_ = 0;
    IconImage cover_;
    deck::AlbumTransition albumLight_;
    uint64_t coverSerial_ = 0;
    std::wstring coverKey_;
    bool ticking_ = false;
};

} // namespace atrium
