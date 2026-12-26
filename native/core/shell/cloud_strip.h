// Bottom transport strip of NetEase Desktop. No desktop capture or focus changes.
#pragma once
#include "shell/media_snapshot.h"
#include <windows.h>
#include <string_view>
#include <vector>

namespace atrium
{
struct CloudTransport
{
    int width = 0, height = 0, cx = 0, cy = 0, step = 0, trackY = 0, fill = 0;
    bool playing = false;
    bool fromTray = false;
    static CloudTransport Tray(HWND player);
    static bool MinimizedCanvas(const WINDOWPLACEMENT &placement, UINT dpi, RECT &out);
    static void Remember(HWND player, const CloudTransport &observed);

    bool Send(HWND player, MediaCommand action, double position, std::wstring_view expectedCaption) const;
    bool Valid() const { return width > 0 && height > 0 && cx > 0 && cy > 0 && step > 0; }
    bool Seekable() const { return Valid() && trackY > 0 && fill > 0 && fill <= width; }
};
struct CloudStrip
{
    CloudTransport Detect() const;
    int w = 0, h = 0, top = 0;
    UINT dpi = 96;
    std::vector<unsigned> rgb;
    unsigned At(int x, int y) const
    {
        if (x < 0 || y < 0 || x >= w || y >= h)
            return 0;
        return rgb[size_t(y) * w + x] & 0x00ffffff;
    }
    bool Read(HWND wPlayer);
};
} // namespace atrium
