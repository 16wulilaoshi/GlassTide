// Read-only, opt-in native probe. No player commands, no track/artist names in output.
// Always use a fresh --development --data-dir under the build directory.
#include "posted.h"
#include "settings.h"
#include "shell/audio_meter.h"
#include "shell/deck_player.h"
#include "shell/cloud_strip.h"
#include "shell/netease_tracks.h"
#include "shell/media_session.h"
#include "ui/deck_layout.h"
#include "ui/deck_palette.h"
#include "render/deck_ink.h"
#include <winrt/base.h>
#include <filesystem>
#include <cstdio>
#include <string_view>
#include <cmath>

namespace
{
using namespace atrium;
constexpr UINT stateMessage = WM_APP + 0x390;
static_assert(deck::ZoomPercent(60) == 70 && deck::ZoomPercent(214) == 150 && deck::ZoomPercent(112) == 110);
static_assert(deck::ParseZoom(L"100") == 100 && deck::ParseZoom(L"70\r\n") == 70 && deck::ParseZoom(L"150\n") == 150);
static_assert(!deck::ParseZoom(L"99") && !deck::ParseZoom(L"101") && !deck::ParseZoom(L"100a") && !deck::ParseZoom(L"-5"));
static_assert(deck::FitZoom(125, 1.f, 1920, 1080, 704) == 1.25f && deck::FitZoom(150, 2.f, 680, 1408, 704) == 1.f);
static_assert(deck::FitZoom(150, 2.f, 1920, 704, 704) == .5f && deck::FitZoom(100, 1.25f, 425, 880, 704) == 1.f);
static_assert(!deck::ink::Dark(.18f, true) && deck::ink::Dark(.90f, false));
static_assert(deck::ink::Dark(.45f, true) && !deck::ink::Dark(.45f, false));
static_assert(!deck::ink::Wait(true, -1, 11, 10) && deck::ink::Wait(true, 1, 109, 10) && !deck::ink::Wait(true, 1, 110, 10));

bool CheckAlbumPalette()
{
    // Synthetic premultiplied BGRA only. No session, window, network or track data.
    const auto empty = deck::SampleAlbum(IconImage(1, 1, {0, 0, 0, 0}));
    const auto mono = deck::SampleAlbum(IconImage(1, 1, {90, 90, 90, 255}));
    const auto duo = deck::SampleAlbum(IconImage(4, 1, {0, 0, 128, 128, 0, 0, 255, 255, 255, 0, 0, 255, 0, 0, 0, 0}));
    const auto blue = deck::SampleAlbum(IconImage(1, 1, {255, 0, 0, 255}));
    if (empty.strength != 0 || mono.strength <= 0 || mono.strength >= duo.strength || mono.primary.r != mono.primary.b ||
        duo.primary.r < .99f || duo.primary.b > .01f || duo.secondary.b < .99f || duo.secondary.r > .01f)
        return false;
    const auto luma = [](D2D1_COLOR_F p) { return .2126f * p.r + .7152f * p.g + .0722f * p.b; };
    for (const auto hue : {duo.primary, duo.secondary, mono.primary, D2D1_COLOR_F{1.f, 1.f, 0.f, 1.f}})
        if (luma(deck::AlbumLight(hue, 0.f, 1.f)) > .321f || luma(deck::AlbumLight(hue, 1.f, 1.f)) < .699f)
            return false;

    deck::AlbumTransition fade;
    fade.Set(duo, 10.);
    const auto mid = fade.At(220.);
    if (fade.At(10.).strength != 0 || mid.strength <= 0 || mid.strength >= duo.strength || mid.primary.r < .99f)
        return false;
    fade.Set(blue, 220.); // An interrupted transition resumes at the colour already on screen.
    if (fade.At(220.).strength != mid.strength || fade.At(220.).primary.r != mid.primary.r || fade.At(430.).primary.b <= 0.f)
        return false;
    fade.Set({}, 700.);
    if (!fade.Running(910.) || fade.At(910.).primary.b < .99f || fade.At(1200.).strength != 0 || fade.Running(1200.))
        return false;
    std::puts("PASS: album colour, secondary hue, alpha, contrast, interrupted transition and fade-out");
    return true;
}

bool CheckDeckInk()
{
    // Left-aligned title, right-aligned time and a mixed line on one glass card.
    constexpr float split[] = {0, 0, 1, 1, 0, 0, 1, 1};
    for (const float scale : {.7f, 1.f, 1.2f, 1.5f, 2.f})
    {
        const auto choice = [&](float l, float r) {
            return deck::ink::Sample(split, 4, 2, 12 * scale, 12 * scale, l * scale, 2 * scale, r * scale, 18 * scale, false);
        };
        if (choice(1, 19).dark || choice(1, 19).mixed || !choice(32, 46).dark || choice(32, 46).mixed ||
            !choice(8, 40).mixed || choice(13, 25).dark || !choice(23, 35).dark)
            return false;
    }
    if (!deck::ink::Sample({}, 0, 0, 0, 0, 0, 0, 0, 0, true).dark)
        return false;
    std::puts("PASS: local ink, mixed backgrounds, hysteresis, update rate, zoom and fallback");
    return true;
}

bool CheckStrip()
{
    // Minimize to taskbar: both CEF children collapse. Only normal-size,
    // normal-DPI placements can stand in for the validated frameless canvas.
    WINDOWPLACEMENT wp{sizeof(WINDOWPLACEMENT)};
    wp.showCmd = SW_SHOWMINIMIZED;
    wp.rcNormalPosition = {-1200, -400, -143, 352};
    RECT restored{};
    if (!CloudTransport::MinimizedCanvas(wp, 96, restored) || restored.left || restored.top ||
        restored.right != 1057 || restored.bottom != 752 || CloudTransport::MinimizedCanvas(wp, 144, restored))
        return false;
    wp.flags = WPF_RESTORETOMAXIMIZED;
    if (CloudTransport::MinimizedCanvas(wp, 96, restored))
        return false;
    wp.flags = 0;
    wp.showCmd = SW_SHOWNORMAL;
    if (CloudTransport::MinimizedCanvas(wp, 96, restored))
        return false;
    wp.showCmd = SW_SHOWMINIMIZED;
    for (RECT invalid : {RECT{}, RECT{0,0,160,28}, RECT{0,0,1057,400}, RECT{0,0,8192,6000}})
    {
        wp.rcNormalPosition = invalid;
        if (CloudTransport::MinimizedCanvas(wp, 96, restored))
            return false;
    }
    std::puts("PASS: minimized player geometry, negative origin, DPI, title-bar and maximized rejection");
    CloudStrip img;
    img.w = 1057;
    img.h = 118;
    img.top = 634;
    img.rgb.resize(size_t(img.w) * img.h, 0xffffff);
    if (img.Detect().Valid())
        return false;
    for (int y = 0; y < img.h; ++y)
        for (int x = 0; x < img.w; ++x)
        {
            const int a = x - 529, b = y - 78;
            unsigned &px = img.rgb[size_t(y) * img.w + x];
            if (y >= 35 && y < 38)
                px = x < 385 ? 0xfc3c4f : 0xe7e9ea;
            if (a * a + b * b < 400 && !(std::abs(a) > 2 && std::abs(a) < 7 && std::abs(b) < 8))
                px = 0xfc3c4f;
            if (std::abs(std::abs(a) - 51) < 5 && std::abs(b) < 6)
                px = 0x535b6d;
        }
    const auto tr = img.Detect();
    if (!tr.Valid() || !tr.Seekable() || tr.fill != 385 || !tr.playing || std::abs(tr.trackY - 670) > 1)
        return false;
    // A hidden next button, for example a popup covering the controls, must disable dispatch.
    for (int y = 67; y < 90; ++y)
        for (int x = 570; x < 590; ++x)
            img.rgb[size_t(y) * img.w + x] = 0xffffff;
    if (img.Detect().Valid())
        return false;
    NeteaseQueueCache local;
    const auto input =
        LR"({"list":[{"track":{"name":"fixture","duration":180000,"artists":[{"name":"A"}],"album":{"picUrl":"http://p3.music.126.net/abcDEFGH/123.jpg"}}},{"track":{"name":"other","duration":100000,"artists":[{"name":"B"}],"album":{"picUrl":"https://p3.music.126.net.invalid/abcDEFGH/123.jpg"}}}]})";
    if (!local.Update(input, 1, 1) || local.FindCoverUrl(L"fixture", L"A") != L"https://p3.music.126.net/abcDEFGH/123.jpg?param=180y180" ||
        !local.FindCoverUrl(L"other", L"B").empty() || !local.FindCoverUrl(L"fixture", L"wrong").empty())
        return false;
    std::puts("PASS: transport geometry, position, layout rejection and album metadata validation");
    return true;
}
static_assert(deck::kGrip.right < deck::kAdd.left && deck::kAdd.right < deck::kInfo.left);
static_assert(deck::kInfo.right < deck::kPower.left && deck::kGrip.bottom < deck::kMedia.top);
static_assert(deck::DragZoom(100, 100, -31.9f, -49.6f, deck::kShort) == 110);
static_assert(deck::DragZoom(100, 100, 31.9f, 49.6f, deck::kShort) == 90);
static_assert(deck::DragZoom(150, 105, 0.f, 0.f, deck::kTall) == 150);
static_assert(deck::DragZoom(100, 100, -800.f, -800.f, deck::kTall) == 150);
static_assert(deck::DragZoom(100, 100, 800.f, 800.f, deck::kShort) == 70);
static_assert(deck::DragZoom(100, 100, 0.5f, -0.5f, deck::kShort) == 100);

void InspectCloudTray()
{
    for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, L"OrpheusBrowserHost", nullptr)) != nullptr;)
    {
        DWORD pid = 0;
        if (!GetWindowThreadProcessId(w, &pid) || ExeStemFolded(ProcessImagePath(pid)) != L"cloudmusic" || GetWindowTextLengthW(w) < 5)
            continue;
        const auto tray = CloudTransport::Tray(w);
        std::printf("NetEase: hidden=%d iconic=%d trayLayout=%d\n", !IsWindowVisible(w), !!IsIconic(w), int(tray.Valid()));
    }
}

bool Check()
{
    if (!CheckAlbumPalette() || !CheckDeckInk())
        return false;
    InspectCloudTray();
    if (!CheckStrip())
    {
        std::puts("FAIL: strip or metadata checks");
        return false;
    }
    for (int zoom = 70; zoom <= 150; zoom += 5)
        for (float dpi : {1.f, 1.25f, 1.5f, 2.f})
        {
            const auto scale = deck::FitZoom(zoom, dpi, 1100.f, 940.f, 704.f);
            if (scale <= 0 || std::lround(704.f * scale * dpi) > 940 || std::lround(340.f * scale * dpi) > 1100)
                return false;
        }
    std::wstring a, b;
    if (ParseCloudCaption(L"网易云音乐", a, b) || ParseCloudCaption(L"无关窗口 - 网易云音乐", a, b) ||
        !ParseCloudCaption(L" 控制中心测试 - 测试艺术家 - 网易云音乐 ", a, b) || a != L"控制中心测试" || b != L"测试艺术家")
        return false;
    std::vector<MediaSessionSummary> list{{L"native", L"app", L"test", MediaPlaybackState::Playing, true, 12.},
                                          {kCloudWindowId, L"cloudmusic.exe", L"test", MediaPlaybackState::Playing, false, 0.}};
    if (PickMediaSession(list, true, L"all", {}, L"") != 0 || PickMediaSession(list, true, L"all", {}, kCloudWindowId) != 1)
        return false;
    list[0].state = MediaPlaybackState::Paused;
    if (PickMediaSession(list, true, L"all", {}, L"") != 1 || PickMediaSession(list, true, L"block", {L"cloudmusic.exe"}, L"") != 0)
        return false;
    // An unrelated browser and desktop player need not even have a NetEase instance.
    std::vector<MediaSessionSummary> other{{L"desktop#1", L"desktop.exe", L"audio", MediaPlaybackState::Paused, false, 100.},
                                           {L"browser#3", L"browser.exe", L"video", MediaPlaybackState::Playing, true, 120.}};
    if (PickMediaSession(other, true, L"all", {}, L"") != 1 || PickMediaSession(other, true, L"all", {}, L"desktop#1") != 0 ||
        PickMediaSession(other, true, L"all", {}, L"removed#2") != 1 || PickMediaSession(other, true, L"allow", {L"desktop.exe"}, L"") != 0)
        return false;
    std::puts("PASS: multi-player selection, no cloud client required; fixed-corner resize and clamps");
    std::puts("PASS: captions, native priority, source switching, filters, zoom, DPI and monitor bounds");
    const HWND sink = CreateWindowExW(0, L"STATIC", L"DeckProbe", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!sink)
        return false;
    bool got = false, active = false;
    {
        MediaSessionWatcher watcher(sink, stateMessage, nullptr, true);
        watcher.SetSamplingActive(false);
        watcher.SetFilter(true, L"all", {});
        const auto start = GetTickCount64();
        MSG msg{};
        do
        {
            while (PeekMessageW(&msg, sink, stateMessage, stateMessage, PM_REMOVE))
            {
                const auto snap = TakePosted<MediaSnapshot>(msg.lParam);
                if (!snap)
                    continue;
                got = true;
                active = snap->active;
                std::printf("Received: source=%s active=%d title=%d artist=%d playing=%d eligible=%d\n",
                            !active                             ? "none"
                            : snap->sessionId == kCloudWindowId ? "window"
                                                                : "system",
                            int(active), int(!snap->title.empty()), int(!snap->artist.empty()), int(snap->state == MediaPlaybackState::Playing),
                            snap->sessionCount);
                if (snap->sessionId == kCloudWindowId)
                    std::printf("Window: art=%d timeline=%d seek=%d controls=%d\n", int(snap->artwork && !snap->artwork->Empty()),
                                int(snap->timeline.Seekable()), int(snap->canSeek), int(snap->canPlayPause));
                if (snap->sessionId == kCloudWindowId &&
                    (!active || snap->title.empty() || snap->artist.empty() || (snap->canSeek && !snap->timeline.Seekable())))
                    return false;
            }
            Sleep(25);
        } while (GetTickCount64() - start < 7150);
    }
    MSG msg{};
    while (PeekMessageW(&msg, sink, stateMessage, stateMessage, PM_REMOVE))
        TakePosted<MediaSnapshot>(msg.lParam).reset();
    DestroyWindow(sink);
    AudioPeakMeter meter;
    CloudWindowPlayer reader;
    auto direct = reader.Read(meter);
    std::printf("Window player available=%d; media watcher delivered=%d\n", int(direct.active), int(got));
    if (direct.active)
        printf("Window metadata: duration=%d coverSource=%d artwork=%d\n", int(NeteaseTrackLengthUs(direct.title, direct.artist) > 0),
               int(!NeteaseCoverUrl(direct.title, direct.artist).empty()), int(bool(direct.artwork)));
    return got && (active || !direct.active);
}
} // namespace

int wmain(int argc, wchar_t **argv)
{
    if (argc == 3 && std::wstring_view(argv[1]) == L"--development" && std::wstring_view(argv[2]) == L"--palette-only" && IsDevelopmentBuild())
        return CheckAlbumPalette() ? 0 : 1;
    if (argc != 4 || std::wstring_view(argv[1]) != L"--development" || std::wstring_view(argv[2]) != L"--data-dir")
        return 2;
    const auto dir = std::filesystem::path(argv[3]).lexically_normal();
    if (!dir.is_absolute() || !dir.filename().wstring().starts_with(L"media-check-") || dir.root_name().wstring().starts_with(L"\\") ||
        !CreateDirectoryW(dir.c_str(), nullptr) || !IsDevelopmentBuild() || std::filesystem::path(DataDirectory()) != dir)
        return 2;
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    const bool passed = Check();
    winrt::uninit_apartment();
    return passed ? 0 : 1;
}
