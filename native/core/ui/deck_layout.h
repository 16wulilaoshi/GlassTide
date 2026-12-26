// Control center layout. Values are DIPs relative to the top of the visible page.
#pragma once
#include <d2d1.h>
#include <algorithm>
#include <cstddef>
#include <string_view>

namespace atrium::deck
{
using Rect = D2D1_RECT_F;
constexpr float kWidth = 340, kHeader = 42, kMediaTop = 52, kMediaHeight = 130;
constexpr float kRadioTop = 192, kRadioBottom = 342, kGridTop = 352, kStep = 87.5f, kDiameter = 77.5f;
constexpr float kShort = kGridTop + 165, kTall = kShort + kStep, kPicker = 554;
constexpr int kZoomMin = 70, kZoomMax = 150, kZoomStep = 5, kZoomDefault = 100;
constexpr int ZoomPercent(int value)
{
    return ((std::clamp(value, kZoomMin, kZoomMax) + kZoomStep / 2) / kZoomStep) * kZoomStep;
}
// Only a supported integer, optionally followed by a single line ending.
constexpr int ParseZoom(std::wstring_view text)
{
    if (text.ends_with(L"\r\n"))
        text.remove_suffix(2);
    else if (text.ends_with(L'\n'))
        text.remove_suffix(1);
    if (text.size() < 2 || text.size() > 3 || text.front() == L'0')
        return 0;
    int value = 0;
    for (wchar_t ch : text)
    {
        if (ch < L'0' || ch > L'9')
            return 0;
        value = 10 * value + int(ch - L'0');
    }
    return value == ZoomPercent(value) ? value : 0;
}
// Fit the tallest page once, not the page currently shown. On a tiny work area
// only the displayed scale may fall below 70%; the user's preference is kept.
constexpr float FitZoom(int percent, float dpiScale, float roomWidthPx, float roomHeightPx, float pageHeight)
{
    if (!(dpiScale > 0 && roomWidthPx > 0 && roomHeightPx > 0 && pageHeight > 0))
        return 0.f;
    const float requested = float(ZoomPercent(percent)) / 100.f;
    // PopupRect rounds to whole pixels. Don't treat a rounded dimension as clipping.
    const auto fit = [=](float px, float dip) {
        return requested * dpiScale * dip < px + .5f ? requested : px / (dpiScale * dip);
    };
    return std::min(fit(roomWidthPx, kWidth), fit(roomHeightPx, pageHeight));
}
constexpr Rect kGrip{0, 0, 42, 42}, kAdd{52, 0, 94, 42}, kInfo{104, 0, 288, 42}, kPower{298, 0, 340, 42};
constexpr wchar_t kResize[] = L"deck:resize";
// Project screen displacement (monitor DIPs, not zoomed page coordinates) onto
// the line from the handle to the fixed bottom-right corner. Never accumulate
// rounded steps. On a fitted screen, shrinking starts at the visible size.
constexpr int DragZoom(int requested, int shown, float dxDip, float dyDip, float height)
{
    const float w = kWidth - kGrip.right / 2, h = height - kGrip.bottom / 2;
    const float delta = -100.f * (dxDip * w + dyDip * h) / (w * w + h * h);
    const int initial = ZoomPercent(requested);
    const int base = delta <= -kZoomStep * .5f ? std::clamp(shown, kZoomMin, initial) : initial;
    return ZoomPercent(int(std::clamp(float(base) + delta, float(kZoomMin), float(kZoomMax)) + .5f));
}
constexpr Rect kMedia{0, kMediaTop, kWidth, kMediaTop + kMediaHeight};
constexpr Rect kConnectivity{0, kRadioTop, 165, kRadioBottom};
constexpr Rect kFocus{175, kRadioTop, kWidth, kRadioTop + 70}, kCast{175, kRadioTop + 80, kWidth, kRadioBottom};
constexpr Rect kLight{0, kGridTop, kDiameter, kShort}, kSound{kStep, kGridTop, 165, kShort};
constexpr size_t PageSize(float available)
{
    return available > 0 && available < kTall ? 4 : 8;
}
constexpr size_t Pages(size_t count, size_t step)
{
    return count == 0 ? 1 : (count + step - 1) / step;
}
constexpr Rect Slot(size_t cell)
{
    const size_t col = cell < 4 ? 2 + cell % 2 : cell - 4, row = cell < 4 ? cell / 2 : 2;
    const float x = float(col) * kStep, y = kGridTop + float(row) * kStep;
    return {x, y, x + kDiameter, y + kDiameter};
}
constexpr float Fraction(float y, float top, float bottom)
{
    return bottom > top ? std::clamp((bottom - y) / (bottom - top), 0.f, 1.f) : 0.f;
}
} // namespace atrium::deck
