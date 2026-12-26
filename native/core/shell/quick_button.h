// Maps only the network/volume part of the Explorer taskbar to the local panel.
#pragma once
#include <windows.h>

namespace atrium::quick {
constexpr UINT kToggle = WM_APP + 32;
constexpr UINT_PTR kHoverTimer = 0x5148;
constexpr ULONGLONG kHoverMs = 500;
constexpr ULONGLONG kLeaveMs = 500;
enum class Part : unsigned { None, Network, Volume };
struct Button {
    HWND taskbar{};
    RECT network{}, volume{}, bounds{};
    ULONGLONG observed{};
    DWORD pid{};
};
bool Locate(Button& out);
Part Hit(const Button& b, POINT pt, ULONGLONG now);
struct Press {
    Part pending{};
    enum class Result { Pass, Eat, Toggle };
    Result Update(WPARAM message, Part hit);
};
// UI-thread only. Dwell needs a real hit, but the two icons share a leave
// boundary: crossing their narrow gap must not re-arm a dismissed popup.
struct Hover {
    bool Update(POINT pt, RECT pair, bool hit, bool suppress, ULONGLONG now, ULONGLONG dwell = kHoverMs);
    void Latch(RECT pair);
    void Cancel() { tracking = false; }
private:
    RECT area{};
    ULONGLONG since{}, last{};
    bool tracking{}, latched{};
};
// The two buttons, bridge and panel form one continuous hover region.
struct Leave {
    bool Update(POINT pt, RECT panel, RECT trigger, bool held, ULONGLONG now, ULONGLONG dwell = kLeaveMs);
    void Cancel() { counting = false; }
private:
    ULONGLONG since{}, last{};
    bool entered{}, counting{};
};
enum class PointerAction { None, Open, Close };
void BeginPanel(const RECT* nativeAnchor);
PointerAction PointerTick(bool visible, RECT panel, RECT& anchor);
void SetTiming(UINT openMs, int closeMs);
void Start(HWND host);
void Stop();
bool Route(WPARAM message, POINT pt);
bool TakeAnchor(WPARAM which, RECT& anchor);
} // namespace atrium::quick
