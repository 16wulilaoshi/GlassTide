#include "render/ui_font.h"

#include "log.h"
#include "win32_path.h"

#include <windows.h>

#include <winrt/base.h>

#include <algorithm>
#include <mutex>

namespace atrium {

const wchar_t* IconFontFamily()
{
    static const wchar_t* family = [] {
        winrt::com_ptr<IDWriteFactory> dw;
        winrt::com_ptr<IDWriteFontCollection> fonts;
        UINT32 index = 0;
        BOOL exists = FALSE;
        if (SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(dw.put()))) &&
            SUCCEEDED(dw->GetSystemFontCollection(fonts.put())) && SUCCEEDED(fonts->FindFamilyName(L"Segoe Fluent Icons", &index, &exists)) && exists)
            return L"Segoe Fluent Icons";
        Log(L"font: no Segoe Fluent Icons, icons in Segoe MDL2 Assets");
        return L"Segoe MDL2 Assets";
    }();
    return family;
}

namespace {

struct Face {
    winrt::com_ptr<IDWriteFontCollection> collection; // null: the system's fonts
    winrt::com_ptr<IDWriteTypography> tabular;
};

std::once_flag g_faceOnce;
Face g_face;

const Face& TheFace()
{
    std::call_once(g_faceOnce, [] {
        winrt::com_ptr<IDWriteFactory> dw;
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                       reinterpret_cast<IUnknown**>(dw.put()))))
            return;
        winrt::com_ptr<IDWriteTypography> tabular;
        if (SUCCEEDED(dw->CreateTypography(tabular.put())))
            tabular->AddFontFeature({DWRITE_FONT_FEATURE_TAG_TABULAR_FIGURES, 1});
        g_face.tabular = tabular;
    });
    return g_face;
}

} // namespace

void ShutdownUiFont()
{
    g_face.collection = nullptr;
    g_face.tabular = nullptr;
}

HRESULT UiTextFormat(IDWriteFactory* dw, float px, DWRITE_FONT_WEIGHT weight, IDWriteTextFormat** out)
{
    if (!dw || !out)
        return E_POINTER;
    return dw->CreateTextFormat(L"Segoe UI Variable Text", nullptr, weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, px, L"", out);
}

HRESULT UiTextLayout(IDWriteFactory* dw, const std::wstring& s, IDWriteTextFormat* f, float width, float height, IDWriteTextLayout** out)
{
    if (!dw || !f || !out)
        return E_POINTER;
    const Face& face = TheFace();
    const bool hasIsolate = face.collection && std::ranges::any_of(s, [](wchar_t ch) { return ch >= 0x2060 && ch <= 0x2069; });
    const std::wstring stripped = hasIsolate ? StripInvisibleUiChars(s) : std::wstring{};
    const std::wstring& rendered = hasIsolate ? stripped : s;
    HRESULT hr = dw->CreateTextLayout(rendered.c_str(), UINT32(rendered.size()), f, width, height, out);
    if (SUCCEEDED(hr) && face.tabular)
        (*out)->SetTypography(face.tabular.get(), {0, UINT32(rendered.size())});
    return hr;
}

float MeasureUiText(IDWriteFactory* dw, const std::wstring& s, float px, DWRITE_FONT_WEIGHT weight)
{
    if (!dw)
        return px * float(s.size()) * 0.6f;
    winrt::com_ptr<IDWriteTextFormat> f;
    winrt::com_ptr<IDWriteTextLayout> layout;
    if (FAILED(UiTextFormat(dw, px, weight, f.put())) || FAILED(UiTextLayout(dw, s, f.get(), 100000, 1000, layout.put())))
        return px * float(s.size()) * 0.6f;
    DWRITE_TEXT_METRICS m{};
    layout->GetMetrics(&m);
    return m.widthIncludingTrailingWhitespace;
}

void DrawUiText(ID2D1RenderTarget* rt, IDWriteFactory* dw, const std::wstring& s, IDWriteTextFormat* f, D2D1_RECT_F r, ID2D1Brush* b,
                D2D1_DRAW_TEXT_OPTIONS options)
{
    if (!rt || !dw || !f || !b)
        return;
    const Face& face = TheFace();
    const bool hasIsolate = face.collection && std::ranges::any_of(s, [](wchar_t ch) { return ch >= 0x2060 && ch <= 0x2069; });
    const std::wstring stripped = hasIsolate ? StripInvisibleUiChars(s) : std::wstring{};
    const std::wstring& rendered = hasIsolate ? stripped : s;
    bool digits = std::ranges::any_of(rendered, [](wchar_t c) { return c >= L'0' && c <= L'9'; });
    winrt::com_ptr<IDWriteTextLayout> layout;
    if (!digits || !face.tabular || FAILED(UiTextLayout(dw, rendered, f, r.right - r.left, r.bottom - r.top, layout.put()))) {
        rt->DrawText(rendered.c_str(), UINT32(rendered.size()), f, r, b, options);
        return;
    }
    const bool clip = (options & D2D1_DRAW_TEXT_OPTIONS_CLIP) != 0;
    if (clip)
        rt->PushAxisAlignedClip(r, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    rt->DrawTextLayout(D2D1::Point2F(r.left, r.top), layout.get(), b, options);
    if (clip)
        rt->PopAxisAlignedClip();
}

} // namespace atrium
