#include "shell/deck_player.h"
#include "shell/audio_meter.h"
#include "shell/netease_tracks.h"
#include "shell/cloud_strip.h"
#include "clock.h"
#include "win32_path.h"
#include <cwctype>

namespace atrium
{
namespace
{
constexpr wchar_t kHost[] = L"OrpheusBrowserHost";
constexpr wchar_t kExe[] = L"cloudmusic.exe";

std::wstring_view Trim(std::wstring_view text)
{
    while (!text.empty() && std::iswspace(text.front()))
        text.remove_prefix(1);
    while (!text.empty() && std::iswspace(text.back()))
        text.remove_suffix(1);
    return text;
}

// Inspect only the music player's main window. Check its owner again on a click.
DWORD CloudOwner(HWND hwnd)
{
    wchar_t cls[80]{};
    DWORD pid = 0;
    if (!hwnd || !GetClassNameW(hwnd, cls, 80) || wcscmp(cls, kHost) || !GetWindowThreadProcessId(hwnd, &pid) || !pid)
        return 0;
    HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!proc)
        return 0;
    const auto path = ProcessImagePath(proc);
    CloseHandle(proc);
    const auto slash = path.find_last_of(L"\\/");
    return slash != std::wstring::npos && _wcsicmp(path.c_str() + slash + 1, kExe) == 0 ? pid : 0;
}
} // namespace

bool ParseCloudCaption(std::wstring_view line, std::wstring &title, std::wstring &artist)
{
    title.clear();
    artist.clear();
    line = Trim(line);
    if (line.empty() || line.size() > 1023 || line.find_first_of(L"\r\n\t") != std::wstring_view::npos)
        return false;
    constexpr std::wstring_view tail = L" - 网易云音乐";
    if (line.ends_with(tail))
        line = Trim(line.substr(0, line.size() - tail.size()));
    // The desktop player publishes "track - artist" as its main-window caption.
    // Reject its ordinary landing page and auxiliary windows.
    const auto pos = line.find(L" - ");
    if (pos == std::wstring_view::npos)
        return false;
    const auto a = Trim(line.substr(0, pos)), b = Trim(line.substr(pos + 3));
    if (a.empty() || b.empty() || a == L"网易云音乐" || a == L"NetEase Cloud Music" || b == L"网易云音乐")
        return false;
    title.assign(a);
    artist.assign(b);
    return true;
}

MediaSnapshot CloudWindowPlayer::Read(AudioPeakMeter &meter)
{
    MediaSnapshot snap;
    HWND best = nullptr;
    DWORD owner = 0;
    // FindWindowEx also finds a main window hidden in the system tray.
    for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, kHost, nullptr)) != nullptr;)
    {
        const auto pid = CloudOwner(w);
        if (!pid)
            continue;
        wchar_t caption[1025]{};
        const int n = GetWindowTextW(w, caption, 1025);
        std::wstring title, artist;
        if (n <= 0 || !ParseCloudCaption(std::wstring_view(caption, size_t(n)), title, artist))
            continue;
        best = w;
        owner = pid;
        snap.title = std::move(title);
        snap.artist = std::move(artist);
        if (IsWindowVisible(w))
            break;
    }
    if (window_ != best || pid_ != owner)
        lastSound_ = 0;
    window_ = best;
    pid_ = owner;
    if (!window_)
        return {};
    const ULONGLONG now = GetTickCount64();
    // Only the player-specific peak, never the master endpoint, another app or
    // the meter's synthetic exclusive-mode fallback. Bridge short quiet gaps.
    if (meter.Sample(kExe, false, true) > kAudioMeterSilenceThreshold)
        lastSound_ = now;
    const bool sounding = lastSound_ && now - lastSound_ < 1400;
    snap.active = true;
    snap.state = sounding ? MediaPlaybackState::Playing : MediaPlaybackState::Paused;
    snap.sessionId = kCloudWindowId;
    snap.appId = kExe;
    snap.appName = L"网易云音乐";
    snap.artwork = NeteaseCoverImage(snap.title, snap.artist);
    const int64_t duration = NeteaseTrackLengthUs(snap.title, snap.artist);
    const bool sameTrack = title_ == snap.title && artist_ == snap.artist && trackWindow_ == best;
    title_ = snap.title;
    artist_ = snap.artist;
    trackLength_ = duration;
    trackWindow_ = best;
    const bool background = IsIconic(window_) || !IsWindowVisible(window_);
    CloudTransport tr;
    if (background)
    {
        tr = CloudTransport::Tray(window_);
        trackLength_ = 0; // Background seek needs a native Windows timeline.
    }
    else
    {
        CloudStrip current;
        if (current.Read(window_))
            tr = current.Detect();
        CloudTransport::Remember(window_, tr);
    }
    if (!sameTrack || background)
        lastSample_ = {};
    if (tr.Valid() && !background)
    {
        snap.state = tr.playing ? MediaPlaybackState::Playing : MediaPlaybackState::Paused;
        if (tr.Seekable() && duration > 0)
        {
            const int64_t located = std::llround(double(tr.fill) * double(duration) / double(tr.width));
            const double at = ClockMs();
            // Smooth sub-second sampling/rounding jitter; a real scrub resets the clock.
            if (lastSample_.endUs != duration || lastSample_.playing != tr.playing ||
                std::abs(lastSample_.PositionUs(at) - located) > (tr.playing ? 700000 : 0))
                lastSample_ = {0, duration, located, at, 1.0, tr.playing};
            snap.timeline = lastSample_;
            snap.canSeek = true;
        }
    }
    snap.canPlayPause = snap.canPrevious = snap.canNext = tr.Valid();
    return snap;
}
void CloudWindowPlayer::Command(MediaCommand command, int64_t positionUs) const
{
    if (!pid_ || CloudOwner(window_) != pid_ || window_ != trackWindow_)
        return;
    wchar_t current[1025]{};
    std::wstring title, artist;
    if (!GetWindowTextW(window_, current, 1025) || !ParseCloudCaption(current, title, artist) || title != title_ || artist != artist_)
        return;

    if (command == MediaCommand::ActivateApp)
    {
        if (IsIconic(window_) || !IsWindowVisible(window_))
            ShowWindowAsync(window_, SW_RESTORE);
        SetForegroundWindow(window_);
        return;
    }
    CloudTransport layout;
    if (IsIconic(window_) || !IsWindowVisible(window_))
    {
        layout = CloudTransport::Tray(window_);
    }
    else
    {
        CloudStrip strip;
        if (!strip.Read(window_))
            return;
        layout = strip.Detect();
    }
    if (command == MediaCommand::Seek && (trackLength_ <= 0 || positionUs < 0 || positionUs > trackLength_))
        return;
    layout.Send(window_, command, command == MediaCommand::Seek ? double(positionUs) / double(trackLength_) : 0., current);
}
} // namespace atrium
