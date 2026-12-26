#include "shell/quick_button.h"
#include "shell/shell_taskbar.h"
#include "shell/uia_client.h"

#include <string_view>

namespace atrium::quick {
namespace {

bool Any(std::wstring_view text, std::initializer_list<const wchar_t*> words)
{
    for (auto word : words)
        if (text.find(word) != std::wstring_view::npos)
            return true;
    return false;
}

// In 26H2 both icons (and the adjacent clock/notification buttons) have the
// same AutomationId, SystemTrayIcon. Never use that id as a hit target alone.
Part Classify(std::wstring_view cls, std::wstring_view label)
{
    if (cls != L"SystemTray.AccentButton" && !cls.starts_with(L"SystemTray.OmniButton"))
        return Part::None;
    if (Any(label, {L"时钟", L"通知中心", L"日期和时间", L"电池", L"Clock", L"Notification Center", L"Battery"}))
        return Part::None;
    const bool sound = Any(label, {L"音量", L"扬声器", L"静音", L"耳机", L"Volume", L"Speakers", L"Headphones", L"Muted"});
    const bool net = Any(label, {L"网络", L"以太网", L"无线局域网", L"Internet", L"Wi-Fi", L"Network", L"Ethernet"});
    if (net == sound)
        return Part::None;
    return net ? Part::Network : Part::Volume;
}

struct Reader {
    winrt::com_ptr<IUIAutomation> uia;
    winrt::com_ptr<IUIAutomationCondition> condition;
    winrt::com_ptr<IUIAutomationCacheRequest> cache;

    bool Initialize()
    {
        if (uia && condition && cache)
            return true;
        uia = nullptr;
        condition = nullptr;
        cache = nullptr;
        if (FAILED(CoCreateInstance(__uuidof(CUIAutomation8), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(uia.put()))))
            return false;
        if (auto options = uia.try_as<IUIAutomation2>()) {
            options->put_ConnectionTimeout(250);
            options->put_TransactionTimeout(250);
        }
        VARIANT id{};
        id.vt = VT_BSTR;
        id.bstrVal = SysAllocString(L"SystemTrayIcon");
        if (!id.bstrVal)
            return false;
        const HRESULT hr = uia->CreatePropertyCondition(UIA_AutomationIdPropertyId, id, condition.put());
        VariantClear(&id);
        return SUCCEEDED(hr) && SUCCEEDED(CreateRawCache(uia.get(),
            {UIA_BoundingRectanglePropertyId, UIA_IsOffscreenPropertyId, UIA_IsEnabledPropertyId, UIA_ProcessIdPropertyId,
             UIA_ClassNamePropertyId, UIA_NamePropertyId, UIA_ControlTypePropertyId}, cache));
    }

    // Read the two small button rectangles in one cross-process operation.
    // Labels never leave this routine or enter the log.
    bool Read(Button& b)
    {
        b = {};
        HWND tray = ShellTaskbar();
        DWORD desktopPid = 0, trayPid = 0;
        if (!tray || !IsWindowVisible(tray) || !GetWindowThreadProcessId(GetShellWindow(), &desktopPid) ||
            !GetWindowThreadProcessId(tray, &trayPid) || !desktopPid || trayPid != desktopPid ||
            !GetWindowRect(tray, &b.bounds) || !Initialize())
            return false;
        const int dpi = int(GetDpiForWindow(tray));
        winrt::com_ptr<IUIAutomationElement> root;
        winrt::com_ptr<IUIAutomationElementArray> matches;
        if (dpi < 72 || FAILED(uia->ElementFromHandle(tray, root.put())) || !root ||
            FAILED(root->FindAllBuildCache(TreeScope_Descendants, condition.get(), cache.get(), matches.put())) || !matches)
            return false;
        int n = 0;
        if (FAILED(matches->get_Length(&n)) || n < 2 || n > 128)
            return false;
        for(int i = 0; i < n; ++i) {
            winrt::com_ptr<IUIAutomationElement> el;
            int pid = 0, type = 0;
            BOOL off = TRUE, enabled = FALSE;
            RECT r{}, clipped{};
            if (FAILED(matches->GetElement(i, el.put())) || !el || FAILED(el->get_CachedProcessId(&pid)) || DWORD(pid) != trayPid ||
                FAILED(el->get_CachedControlType(&type)) || type != UIA_ButtonControlTypeId ||
                FAILED(el->get_CachedIsOffscreen(&off)) || off || FAILED(el->get_CachedIsEnabled(&enabled)) || !enabled ||
                FAILED(el->get_CachedBoundingRectangle(&r)) || !IntersectRect(&clipped, &r, &b.bounds) || !EqualRect(&r, &clipped))
                continue;
            BSTR name = nullptr, cls = nullptr;
            el->get_CachedClassName(&cls);
            el->get_CachedName(&name);
            const Part part = Classify(cls ? cls : L"", name ? name : L"");
            SysFreeString(name);
            SysFreeString(cls);
            if (part == Part::None)
                continue;
            RECT& dst = part == Part::Network ? b.network : b.volume;
            if (!IsRectEmpty(&dst) || r.right - r.left < MulDiv(12, dpi, 96) || r.right - r.left > MulDiv(88, dpi, 96) ||
                r.bottom - r.top < MulDiv(14, dpi, 96) || r.bottom - r.top > MulDiv(130, dpi, 96))
                return false;
            dst = r;
        }
        const RECT& a = b.network;
        const RECT& v = b.volume;
        if (IsRectEmpty(&a) || IsRectEmpty(&v) || a.right > v.left || v.left - a.right > MulDiv(18, dpi, 96) ||
            std::abs(a.top - v.top) > MulDiv(8, dpi, 96) || std::abs(a.bottom - v.bottom) > MulDiv(8, dpi, 96))
            return false;
        b.taskbar = tray;
        b.pid = trayPid;
        b.observed = GetTickCount64();
        return true;
    }
};
} // namespace

bool Locate(Button& out)
{
    return Reader{}.Read(out);
}

Part Hit(const Button& b, POINT pt, ULONGLONG now)
{
    if (!b.taskbar || now - b.observed > 1600)
        return Part::None;
    const Part p = PtInRect(&b.network, pt) ? Part::Network : PtInRect(&b.volume, pt) ? Part::Volume : Part::None;
    if (p == Part::None)
        return p;
    RECT current{};
    DWORD pid = 0;
    const HWND under = WindowFromPoint(pt);
    if (!under || GetAncestor(under, GA_ROOT) != b.taskbar || !IsWindowVisible(b.taskbar) ||
        !GetWindowThreadProcessId(b.taskbar, &pid) || pid != b.pid ||
        !GetWindowRect(b.taskbar, &current) || !EqualRect(&current, &b.bounds))
        return Part::None;
    return p;
}

Press::Result Press::Update(WPARAM message, Part hit)
{
    if (message == WM_LBUTTONDOWN) {
        pending = hit;
        return hit != Part::None ? Result::Eat : Result::Pass;
    }
    if (message != WM_LBUTTONUP || pending == Part::None)
        return Result::Pass;
    const bool same = hit == pending;
    pending = Part::None;
    return same ? Result::Toggle : Result::Eat;
}

namespace {
// Project the source icon pair onto the facing edge of the panel. Protect
// diagonal approaches too, without marking the whole taskbar as "inside".
bool InBridge(POINT pt, RECT from, RECT to)
{
    if (IsRectEmpty(&from) || IsRectEmpty(&to))
        return false;
    const auto between = [](LONG axis, LONG cross, double start, double end, LONG a, LONG b, LONG c, LONG d) {
        if (start == end)
            return false;
        const double t = (axis - start) / (end - start);
        return t >= 0 && t <= 1 && cross >= a + (c - a) * t && cross <= b + (d - b) * t;
    };
    if (from.top >= to.bottom || from.bottom <= to.top)
        return between(pt.y, pt.x, (double(from.top) + from.bottom) / 2, from.top >= to.bottom ? to.bottom : to.top,
                       from.left, from.right, to.left, to.right);
    if (from.left >= to.right || from.right <= to.left)
        return between(pt.x, pt.y, (double(from.left) + from.right) / 2, from.left >= to.right ? to.right : to.left,
                       from.top, from.bottom, to.top, to.bottom);
    return false;
}
} // namespace

bool Leave::Update(POINT pt, RECT panel, RECT trigger, bool held, ULONGLONG now, ULONGLONG dwell)
{
    if (IsRectEmpty(&panel) || held) {
        Cancel();
        return false;
    }
    const bool inside = PtInRect(&panel, pt);
    if (inside)
        entered = true;
    // Protect both directions across the bridge. A shortcut launch has no
    // trigger, so wait for the first visit before starting the exit timer.
    if (inside || (!entered && IsRectEmpty(&trigger)) ||
        PtInRect(&trigger, pt) || InBridge(pt, trigger, panel)) {
        Cancel();
        return false;
    }
    // As with hover, don't count sleep or a stalled UI thread as dwell.
    if (!counting || now - last > 250) {
        counting = true;
        since = now;
    }
    last = now;
    if (now - since < dwell)
        return false;
    Cancel();
    return true;
}

void Hover::Latch(RECT pair)
{
    area = pair;
    latched = true;
    tracking = false;
}

bool Hover::Update(POINT pt, RECT pair, bool hit, bool suppress, ULONGLONG now, ULONGLONG dwell)
{
    if (latched && PtInRect(&area, pt))
        return false;
    latched = false;
    if (!hit || !PtInRect(&pair, pt)) {
        Cancel();
        return false;
    }
    if (suppress) {
        Latch(pair);
        return false;
    }
    // An interrupted UI thread / sleep is not evidence of continuous hover.
    if (!tracking || !EqualRect(&area, &pair) || now - last > 250) {
        area = pair;
        since = now;
        tracking = true;
    }
    last = now;
    if (now - since < dwell)
        return false;
    Latch(pair);
    return true;
}
} // namespace atrium::quick

// Cache accessibility results on an MTA worker. No UIA or synchronous messages in
// the input path. A stale/invalid/covered target is left completely to Explorer.
#include "shell/keyboard_hook.h"
#include <mutex>
#include <thread>

namespace atrium::quick {
namespace {
std::mutex cacheMutex;
Button cache;
std::atomic<HWND> destination{};
std::atomic_bool interceptedDown{};
Hover hover;
Leave leave;
UINT openDelay = UINT(kHoverMs);
int closeDelay = int(kLeaveMs);
bool fastPoll = false;
RECT trigger{};
HANDLE wake{};
std::thread readerThread;

RECT PairArea(const Button& b)
{
    RECT r{};
    UnionRect(&r, &b.network, &b.volume);
    return r;
}

bool MouseBusy()
{
    // A consumed network/volume press need not reach GetAsyncKeyState.
    if (interceptedDown.load() || GetCapture())
        return true;
    for (int key : {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2})
        if (GetAsyncKeyState(key) & 0x8000)
            return true;
    GUITHREADINFO info{sizeof(info)};
    return !GetGUIThreadInfo(0, &info) || info.hwndCapture ||
           (info.flags & (GUI_INMOVESIZE | GUI_INMENUMODE | GUI_POPUPMENUMODE | GUI_SYSTEMMENUMODE)) != 0;
}

void Watch()
{
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {
        Log(L"quick: UIA apartment unavailable, using Windows Quick Settings");
        return;
    }
    {
        Reader reader;
        bool previous = false, first = true;
        do {
            Button next{};
            bool valid = false;
            try {
                valid = reader.Read(next);
            } catch (...) {
                valid = false;
            }
            {
                const std::lock_guard lock(cacheMutex);
                cache = valid ? next : Button{};
            }
            if (first || valid != previous) {
                Log(valid ? L"quick: native network and volume buttons ready" : L"quick: no unique target, Windows handles the click");
                previous = valid;
                first = false;
            }
            if (WaitForSingleObject(wake, valid ? 500 : 1000) != WAIT_TIMEOUT)
                break;
        } while (destination.load());
    }
    CoUninitialize();
}
} // namespace
void SetTiming(UINT openMs, int closeMs)
{
    if (openDelay != openMs)
        hover.Cancel();
    if (closeDelay != closeMs)
        leave.Cancel();
    openDelay = openMs;
    closeDelay = closeMs;
}
void Start(HWND host)
{
    if (!host || readerThread.joinable())
        return;
    wake = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!wake)
        return;
    destination.store(host);
    try {
        readerThread = std::thread(Watch);
        KeyboardHook::Instance().EnableQuickButtons(true);
        if (!SetTimer(host, kHoverTimer, 50, nullptr))
            Log(L"quick: hover timer unavailable, click only");
    } catch (...) {
        Stop();
        Log(L"quick: could not start, using Windows Quick Settings");
    }
}
void Stop()
{
    const HWND host = destination.exchange(nullptr);
    if (!host)
        return;
    KillTimer(host, kHoverTimer);
    SetEvent(wake);
    KeyboardHook::Instance().EnableQuickButtons(false);
    if (readerThread.joinable())
        readerThread.join();
    CloseHandle(wake);
    wake = nullptr;
    hover = {};
    fastPoll = false;
    BeginPanel(nullptr);
    interceptedDown.store(false);
    const std::lock_guard lock(cacheMutex);
    cache = {};
}

bool Route(WPARAM message, POINT pt)
{
    // This function runs only on the app's existing mouse thread.
    thread_local Press press;
    if (message == WM_LBUTTONUP && press.pending == Part::None)
        return false;
    const HWND host = destination.load();
    Button b{};
    if (host) {
        const std::unique_lock lock(cacheMutex, std::try_to_lock);
        if (lock.owns_lock())
            b = cache;
    }
    Part part = Hit(b, pt, GetTickCount64());
    if (part != Part::None && (!IsWindow(host) || IsHungAppWindow(host)))
        part = Part::None;
    const auto action = press.Update(message, part);
    interceptedDown.store(press.pending != Part::None);
    if (action == Press::Result::Toggle)
        PostMessageW(host, kToggle, static_cast<WPARAM>(part), 0);
    return action != Press::Result::Pass;
}

bool TakeAnchor(WPARAM which, RECT& anchor)
{
    if (which != static_cast<WPARAM>(Part::Network) && which != static_cast<WPARAM>(Part::Volume))
        return false;
    const std::lock_guard lock(cacheMutex);
    if (!cache.taskbar || GetTickCount64() - cache.observed > 1600)
        return false;
    anchor = which == static_cast<WPARAM>(Part::Network) ? cache.network : cache.volume;
    hover.Latch(PairArea(cache));
    return true;
}

void BeginPanel(const RECT* nativeAnchor)
{
    leave = {};
    trigger = nativeAnchor ? *nativeAnchor : RECT{};
}

PointerAction PointerTick(bool visible, RECT panel, RECT& anchor)
{
    // Sample more often while visible to catch brief returns to the panel.
    const HWND host = destination.load();
    if (host && visible != fastPoll && SetTimer(host, kHoverTimer, visible ? USER_TIMER_MINIMUM : 50, nullptr))
        fastPoll = visible;
    POINT pt{};
    if (!host || !GetCursorPos(&pt)) {
        hover.Cancel();
        leave.Cancel();
        return PointerAction::None;
    }
    Button b{};
    {
        const std::lock_guard lock(cacheMutex);
        b = cache;
    }
    const ULONGLONG now = GetTickCount64();
    const Part part = Hit(b, pt, now);
    const RECT pair = PairArea(b);
    CURSORINFO cursor{sizeof(cursor)};
    const bool valid = part != Part::None && GetCursorInfo(&cursor) && cursor.flags == CURSOR_SHOWING &&
                       PtInRect(part == Part::Network ? &b.network : &b.volume, cursor.ptScreenPos);
    if (openDelay && hover.Update(pt, pair, valid, valid && (visible || MouseBusy()), now, openDelay)) {
        anchor = part == Part::Network ? b.network : b.volume;
        return PointerAction::Open;
    }
    if (visible) {
        if (!IsRectEmpty(&trigger) && b.taskbar && now - b.observed <= 1600 && !IsRectEmpty(&pair))
            trigger = pair;
        if (closeDelay >= 0 && leave.Update(pt, panel, trigger, GetCapture() != nullptr, now, ULONGLONG(closeDelay)))
            return PointerAction::Close;
    }
    return PointerAction::None;
}
} // namespace atrium::quick
