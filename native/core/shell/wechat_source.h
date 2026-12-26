#pragma once
#include "notice.h"
#include <windows.h>
#include <map>
#include <string>
namespace atrium {
class WeChatSource {
public:
    WeChatSource(HWND, UINT, UINT = 0) noexcept {}
    void Wake(DWORD = 0) const noexcept {}
    bool Reading() const noexcept { return false; }
    bool ReadingPid(DWORD) const noexcept { return false; }
    int Unread() const noexcept { return 0; }
    int UnreadForPid(DWORD) const noexcept { return 0; }
    bool HasOtherPid(DWORD) const noexcept { return false; }
    std::map<DWORD, int> UnreadSnapshot() const { return {}; }
    void SetBlockOfficial(bool) const noexcept {}
    void SetPostCards(bool) const noexcept {}
    void SetReadDb(bool) const noexcept {}
    void OpenChat(const std::wstring&, DWORD = 0) const noexcept {}
    void OnForegroundChanged() const noexcept {}
};
} // namespace atrium
