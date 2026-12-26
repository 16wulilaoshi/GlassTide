#include "shell/cloud_strip.h"
#include "win32_path.h"
#include <algorithm>
#include <cmath>
#include <mutex>
#include <winver.h>

namespace atrium
{
// The supported borderless main window saves the client extent as its normal
// placement. An iconic 0x0 CEF child is not the tiny Explorer title-bar proxy.
bool CloudTransport::MinimizedCanvas(const WINDOWPLACEMENT &placement, UINT dpi, RECT &out)
{
    const RECT &r = placement.rcNormalPosition;
    const auto w = int64_t(r.right) - r.left, h = int64_t(r.bottom) - r.top;
    if (placement.showCmd != SW_SHOWMINIMIZED || (placement.flags & WPF_RESTORETOMAXIMIZED) || dpi != 96 ||
        w < 1000 || h < 650 || w > 8192 || h > 6000 || w * h > 16384000)
        return false;
    out = {0, 0, LONG(w), LONG(h)};
    return true;
}

namespace
{
bool SupportedPlayer(HWND window);

struct PlayerView
{
    HWND browser{}, view{};
    RECT canvas{};
    bool tray = false, collapsed = false;
    bool Bind(HWND player)
    {
        DWORD pid = 0;
        wchar_t cls[64]{};
        if (!player || !GetClassNameW(player, cls, 64) || wcscmp(cls, L"OrpheusBrowserHost") || !GetWindowThreadProcessId(player, &pid) || !pid ||
            IsHungAppWindow(player) || ExeStemFolded(ProcessImagePath(pid)) != L"cloudmusic" || !IsWindowEnabled(player))
            return false;
        browser = FindWindowExW(player, nullptr, L"CefBrowserWindow", nullptr);
        view = browser ? FindWindowExW(browser, nullptr, L"Chrome_WidgetWin_0", nullptr) : nullptr;
        if (!view || GetAncestor(view, GA_ROOT) != player || !GetClientRect(view, &canvas))
            return false;
        tray = IsIconic(player) || !IsWindowVisible(player);
        RECT root{};
        if (!GetClientRect(player, &root) || (!IsIconic(player) && !EqualRect(&root, &canvas)))
            return false;
        for (HWND part : {browser, view})
        {
            DWORD owner = 0;
            RECT client{};
            if (!GetWindowThreadProcessId(part, &owner) || owner != pid || !IsWindowEnabled(part) || (!tray && !IsWindowVisible(part)) ||
                !GetClientRect(part, &client) || !EqualRect(&client, &canvas))
                return false;
        }
        if (canvas.right == 0 && canvas.bottom == 0 && tray && IsIconic(player))
        {
            WINDOWPLACEMENT placement{sizeof(WINDOWPLACEMENT)};
            if (!GetWindowPlacement(player, &placement) ||
                !CloudTransport::MinimizedCanvas(placement, GetDpiForWindow(player), canvas) || !SupportedPlayer(player))
                return false;
            collapsed = true;
        }
        return canvas.right >= 640 && canvas.right <= 8192 && canvas.bottom >= 300 && canvas.bottom <= 6000 &&
               int64_t(canvas.right) * canvas.bottom <= 16384000;
    }
};

// A minimized player can leave both CEF children at 0x0. Its transport then
// ignores clicks even at the right coordinates. For one explicit command
// only, lay out the browser inside the still-iconic root; never show, resize
// or focus the root. No resizing on the polling or metadata path.
class ScopedCanvas
{
    static constexpr UINT flags = SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER;
    HWND root{}, browser{}, view{};
    DWORD pid{};
    RECT requested{};

    bool StillOwned() const
    {
        DWORD owner = 0;
        return IsIconic(root) && GetWindowThreadProcessId(root, &owner) && owner == pid && GetParent(browser) == root &&
               GetParent(view) == browser && GetWindowThreadProcessId(browser, &owner) && owner == pid &&
               GetWindowThreadProcessId(view, &owner) && owner == pid;
    }

  public:
    ScopedCanvas() = default;
    ScopedCanvas(const ScopedCanvas &) = delete;
    ScopedCanvas &operator=(const ScopedCanvas &) = delete;

    bool Prepare(HWND player, const PlayerView &binding, std::wstring_view expectedCaption)
    {
        if (!binding.collapsed)
            return true;
        root = player;
        browser = binding.browser;
        view = binding.view;
        requested = binding.canvas;
        RECT b{}, v{};
        if (expectedCaption.empty() || !GetWindowThreadProcessId(root, &pid) || !StillOwned() ||
            !GetClientRect(browser, &b) || !GetClientRect(view, &v) || b.right || b.bottom || v.right || v.bottom ||
            !SetWindowPos(browser, nullptr, 0, 0, requested.right, requested.bottom, flags))
        {
            root = nullptr;
            return false;
        }
        // Give CEF a layout pass on the media worker, not the popup thread.
        Sleep(120);
        PlayerView active;
        wchar_t current[1025]{};
        return StillOwned() && active.Bind(root) && !active.collapsed && active.browser == browser && active.view == view &&
               EqualRect(&active.canvas, &requested) && GetWindowTextW(root, current, 1025) && expectedCaption == current;
    }

    ~ScopedCanvas()
    {
        // A user restore or a changed layout takes precedence over cleanup.
        RECT r{};
        if (root && StillOwned() && GetClientRect(browser, &r) && EqualRect(&r, &requested))
            SetWindowPos(browser, nullptr, 0, 0, 0, 0, flags);
    }
};

struct ObservedLayout
{
    HWND player = nullptr;
    DWORD pid = 0;
    UINT dpi = 0;
    CloudTransport geometry;
};
ObservedLayout KnownLayout;
std::mutex layoutMutex;

bool SupportedPlayer(HWND window)
{
    DWORD pid = 0;
    if (!GetWindowThreadProcessId(window, &pid) || !pid)
        return false;
    const auto exe = ProcessImagePath(pid);
    DWORD ignored{};
    const DWORD size = GetFileVersionInfoSizeW(exe.c_str(), &ignored);
    if (!size || size > 1024 * 1024)
        return false;
    std::vector<BYTE> data(size);
    if (!GetFileVersionInfoW(exe.c_str(), 0, size, data.data()))
        return false;
    struct Translation
    {
        WORD language, code;
    };
    Translation *langs = nullptr;
    UINT bytes = 0;
    if (!VerQueryValueW(data.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<void **>(&langs), &bytes) || !langs)
        return false;
    for (UINT i = 0; i < bytes / sizeof(Translation); ++i)
    {
        wchar_t path[90]{};
        swprintf_s(path, L"\\StringFileInfo\\%04x%04x\\FileVersion", unsigned(langs[i].language), unsigned(langs[i].code));
        wchar_t *value = nullptr;
        UINT n = 0;
        if (VerQueryValueW(data.data(), path, reinterpret_cast<void **>(&value), &n) && value && n && wcscmp(value, L"3.1.44.205670") == 0)
            return true;
    }
    return false;
}
} // namespace

void CloudTransport::Remember(HWND player, const CloudTransport &observed)
{
    if (!observed.Seekable() || observed.fromTray || !IsWindowVisible(player) || IsIconic(player))
        return;
    DWORD owner = 0;
    if (!GetWindowThreadProcessId(player, &owner))
        return;
    std::lock_guard lock(layoutMutex);
    KnownLayout = {player, owner, GetDpiForWindow(player), observed};
    // Cache the geometry only, not a stale time or track.
    KnownLayout.geometry.fill = 0;
    KnownLayout.geometry.playing = false;
}

CloudTransport CloudTransport::Tray(HWND player)
{
    PlayerView binding;
    if (!binding.Bind(player) || !binding.tray)
        return {};
    DWORD pid = 0;
    if (!GetWindowThreadProcessId(player, &pid))
        return {};
    const auto dpi = GetDpiForWindow(player);
    const auto width = int(binding.canvas.right), height = int(binding.canvas.bottom);
    CloudTransport tr;
    {
        std::lock_guard lock(layoutMutex);
        if (KnownLayout.player == player && KnownLayout.pid == pid && KnownLayout.dpi == dpi && KnownLayout.geometry.width == width &&
            KnownLayout.geometry.height == height)
            tr = KnownLayout.geometry;
    }
    if (!tr.Valid())
    {
        // This release's standard 100% player layout, independently measured on
        // its visible client. Never apply this profile to other versions or mini views.
        if (dpi != 96 || width < 1000 || height < 650 || !SupportedPlayer(player))
            return {};
        tr.width = width;
        tr.height = height;
        tr.cx = (width + 1) / 2;
        tr.cy = height - 40;
        tr.step = 51;
        tr.trackY = height - 82;
    }
    tr.fromTray = true;
    return tr;
}
bool CloudStrip::Read(HWND window)
{
    PlayerView binding;
    if (!binding.Bind(window) || binding.tray)
        return false;
    const RECT r = binding.canvas;
    w = int(r.right);
    dpi = std::clamp(GetDpiForWindow(window), 96u, 384u);
    h = std::min(int(r.bottom), MulDiv(118, int(dpi), 96));
    top = int(r.bottom) - h;
    // Use the player's own client DC, cropped to the bottom before rendering;
    // no screen pixels, playlist imagery or text are exported.
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -int(r.bottom);
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    HDC dc = CreateCompatibleDC(nullptr);
    if (!dc)
        return false;
    void *data = nullptr;
    HBITMAP bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &data, nullptr, 0);
    if (!bm || !data)
    {
        if (bm)
            DeleteObject(bm);
        DeleteDC(dc);
        return false;
    }
    HGDIOBJ before = SelectObject(dc, bm);
    IntersectClipRect(dc, 0, top, w, int(r.bottom));
    const bool ok = PrintWindow(window, dc, PW_CLIENTONLY | 2) != FALSE;
    GdiFlush();
    if (ok)
        rgb.assign(static_cast<unsigned *>(data) + size_t(w) * top, static_cast<unsigned *>(data) + size_t(w) * r.bottom);
    SelectObject(dc, before);
    DeleteObject(bm);
    DeleteDC(dc);
    return ok;
}

namespace
{
bool Red(unsigned p)
{
    const int r = int(p >> 16), g = int((p >> 8) & 255), b = int(p & 255);
    return r >= 145 && r > g + 45 && r > b + 26;
}
int Distance(unsigned a, unsigned b)
{
    int result = 0;
    for (int i : {0, 8, 16})
        result = std::max(result, std::abs(int((a >> i) & 255) - int((b >> i) & 255)));
    return result;
}
} // namespace
CloudTransport CloudStrip::Detect() const
{
    CloudTransport out;
    if (rgb.size() != size_t(w) * h || w < 640 || h < 90)
        return out;
    const int cx = (w + 1) / 2;
    // Detect the lower-center red playback disc (not a single fixed pixel). Its
    // diameter gives us the player's own scale, which may differ from Windows.
    int topY = 0, endY = 0, most = 0;
    for (int y = h / 3; y < h - 3; ++y)
    {
        int red = 0;
        for (int x = cx - 48; x <= cx + 48; ++x)
            red += Red(At(x, y));
        if (red < 10)
            continue;
        int end = y;
        while (end < h - 2)
        {
            int hits = 0;
            for (int x = cx - 48; x <= cx + 48; ++x)
                hits += Red(At(x, end));
            if (hits < 10)
                break;
            ++end;
        }
        if (end - y > most)
        {
            topY = y;
            endY = end;
            most = end - y;
        }
        y = end;
    }
    if (most < 28 || most > 90)
        return out;
    const int cy = (topY + endY) / 2;
    const float scale = float(h - cy) / 40.f;
    if (scale < .72f || scale > 2.25f || std::abs(float(most) - 40.f * scale) > scale * 4.f)
        return out;
    const auto d = [&](int value) { return int(std::lround(float(value) * scale)); };
    for (int side : {-1, 1})
    {
        if (!Red(At(cx + side * d(15), cy)) || Red(At(cx + side * d(24), cy)))
            return out;
        if (!Red(At(cx, cy + side * d(16))) || Red(At(cx, cy + side * d(24))))
            return out;
        // Both transport glyphs must also be present. Refuse unknown pages,
        // overlays, themes, clients and mini layouts rather than blindly clicking.
        const unsigned bg = At(cx + side * d(33), cy);
        int ink = 0;
        for (int yy = -6; yy <= 6; ++yy)
            for (int xx = 42; xx < 59; ++xx)
                if (Distance(At(cx + side * d(xx), cy + d(yy)), bg) > 55)
                    ++ink;
        if (ink < 32 || ink > 210)
            return out;
    }
    out.width = w;
    out.height = top + h;
    out.cx = cx;
    out.cy = top + cy;
    out.step = d(51);
    const int y0 = cy - d(42);
    if (y0 < 4)
        return out;
    int maxRed = -1, bestDistance = 10000;
    for (int y = y0 - d(4); y <= y0 + d(4); ++y)
    {
        int red = 0, tail = 0, flat = 0;
        const unsigned bg = At(w - 8, y);
        for (int x = 1; x < w - 1; x++)
        {
            const unsigned p = At(x, y);
            if (Red(p))
            {
                ++red;
                tail = x;
            }
            else if (Distance(p, bg) < 6)
                ++flat;
        }
        if (red + flat < w * 92 / 100 || red < 2 || red < tail * 89 / 100)
            continue;
        if (Distance(bg, At(w - 8, y + 6)) < 7 && red < w - 12)
            continue;
        if (red > maxRed + 2 || (red >= maxRed - 2 && std::abs(y - y0) < bestDistance))
        {
            out.trackY = top + y;
            out.fill = tail + 1;
            maxRed = red;
            bestDistance = std::abs(y - y0);
        }
    }
    // The pause mark has red between its white bars; the play triangle has a
    // white centre. Sample away from the border, not the app's audio level.
    int redMiddle = 0;
    for (int dy = -3; dy <= 3; ++dy)
        redMiddle += Red(At(cx, cy + d(dy)));
    out.playing = redMiddle >= 4;
    return out;
}
bool CloudTransport::Send(HWND player, MediaCommand action, double position, std::wstring_view expectedCaption) const
{
    if (!Valid() || !IsWindowEnabled(player) || IsHungAppWindow(player))
        return false;
    int x = cx, y = cy;
    if (action == MediaCommand::Previous)
        x -= step;
    else if (action == MediaCommand::Next)
        x += step;
    else if (action == MediaCommand::Seek)
    {
        if ((!Seekable() && !(fromTray && trackY > 0)) || !(position >= 0.0 && position <= 1.0))
            return false;
        x = std::clamp(int(std::lround(position * width)), 2, width - 3);
        y = trackY;
    }
    else if (action != MediaCommand::PlayPause)
        return false;

    PlayerView binding;
    if (!binding.Bind(player) || binding.tray != fromTray || binding.canvas.right != width || binding.canvas.bottom != height || x < 0 || y < 0 ||
        x >= width || y >= height)
        return false;
    // A validated player view, not screen coordinates. An iconic root's size
    // and position refer to the shell placeholder rather than this child.
    const HWND view = binding.view;
    if (!IsIconic(player))
    {
        POINT p{LONG(x), LONG(y)};
        MapWindowPoints(player, view, &p, 1);
        if (p.x != x || p.y != y)
            return false;
    }
    ScopedCanvas temporary;
    if (!temporary.Prepare(player, binding, expectedCaption))
        return false;
    const auto xy = MAKELPARAM(x, y);
    if (!PostMessageW(view, WM_MOUSEMOVE, 0, xy) || !PostMessageW(view, WM_LBUTTONDOWN, MK_LBUTTON, xy))
        return false;
    if (!PostMessageW(view, WM_LBUTTONUP, 0, xy))
        return false;
    PostMessageW(view, WM_MOUSELEAVE, 0, 0);
    if (binding.collapsed)
        Sleep(100); // let the queued release reach the renderer before restoring 0x0
    return true;
}
} // namespace atrium
