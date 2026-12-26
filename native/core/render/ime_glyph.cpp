#include "ime_glyph.h"

namespace atrium {
bool HasImeOutline(const std::wstring&) { return false; }

void DrawImeGlyph(ID2D1DeviceContext* d2d, IDWriteFactory* dwrite, IDWriteTextFormat* format, const std::wstring& text, D2D1_RECT_F area,
                  ID2D1SolidColorBrush* brush, D2D1_COLOR_F color, float alpha, ImeGlyphCache* cache)
{
    if (text.empty() || alpha <= 0.003f || !format)
        return;
    color.a *= alpha;
    brush->SetColor(color);
    const float w = area.right - area.left, h = area.bottom - area.top;
    (void)cache;
    winrt::com_ptr<IDWriteTextLayout> layout;
    if (FAILED(dwrite->CreateTextLayout(text.c_str(), UINT32(text.size()), format, w, h, layout.put())))
        return;
    // Centred by its ink, as the tray's icons are.
    DWRITE_OVERHANG_METRICS over{};
    layout->GetOverhangMetrics(&over);
    d2d->DrawTextLayout(D2D1::Point2F(area.left, area.top + (over.top - over.bottom) / 2), layout.get(), brush);
}

} // namespace atrium
