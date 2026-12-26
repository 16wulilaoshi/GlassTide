// Render all IME labels with the system font.
#pragma once

#include <d2d1_1.h>
#include <dwrite.h>
#include <winrt/base.h>

#include <map>
#include <string>

namespace atrium {

// Cached outline geometries scoped to a painter's lifetime (not thread-local, so COM releases before teardown).
struct ImeGlyphCache {
    winrt::com_ptr<ID2D1Factory> factory;
    std::map<wchar_t, winrt::com_ptr<ID2D1PathGeometry>> byLetter;

    void Clear()
    {
        byLetter.clear();
        factory = nullptr;
    }
};

// Whether `text` has a built-in outline (no text layout needed).
bool HasImeOutline(const std::wstring& text);

// `text` centred on `area` at `format`'s size, in `color` faded to `alpha`. Sets `brush`'s colour.
void DrawImeGlyph(ID2D1DeviceContext* d2d, IDWriteFactory* dwrite, IDWriteTextFormat* format, const std::wstring& text, D2D1_RECT_F area,
                  ID2D1SolidColorBrush* brush, D2D1_COLOR_F color, float alpha, ImeGlyphCache* cache = nullptr);

} // namespace atrium
