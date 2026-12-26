// Window music is opt-in for the standalone control center. The current queue supplies cover and duration.
#pragma once
#include "shell/media_snapshot.h"
#include <unknwn.h>
#include <windows.h>
#include <string_view>

namespace atrium
{
class AudioPeakMeter;
inline constexpr wchar_t kCloudWindowId[] = L"deck:window:cloudmusic";

bool ParseCloudCaption(std::wstring_view caption, std::wstring &title, std::wstring &artist);

class CloudWindowPlayer
{
  public:
    // Called on the watcher's MTA, not on the window thread.
    MediaSnapshot Read(AudioPeakMeter &meter);
    void Command(MediaCommand command, int64_t positionUs = 0) const;

  private:
    HWND window_ = nullptr;
    HWND trackWindow_ = nullptr;
    std::wstring title_, artist_;
    int64_t trackLength_ = 0;
    MediaTimeline lastSample_{};
    DWORD pid_ = 0;
    ULONGLONG lastSound_ = 0;
};
} // namespace atrium
