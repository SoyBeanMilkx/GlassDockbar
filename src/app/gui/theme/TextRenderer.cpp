#include "TextRenderer.h"
#include <algorithm>
#include <cmath>
#include <dwrite_2.h>
#include <vector>
#include <wrl/client.h>

namespace glass::gui {
using Microsoft::WRL::ComPtr;

struct TextRenderer::State : IDWriteTextRenderer {
    ComPtr<IDWriteFactory2> factory;
    ComPtr<IDWriteBitmapRenderTarget> target;
    ComPtr<IDWriteRenderingParams> smallText, largeText;
    ComPtr<IDWriteFontFallback> fallback;
    ComPtr<IDWriteFontCollection> fonts;
    struct Entry {
        std::wstring text;
        TextStyle style;
        float scale;
        int width, height;
        UINT alignment;
        ComPtr<IDWriteTextLayout> layout;
    };
    std::vector<Entry> entries;
    int width = 0, height = 0;
    COLORREF color = 0;
    float scale = 1;

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (!out)
            return E_POINTER;
        *out = nullptr;
        if (id != __uuidof(IUnknown) && id != __uuidof(IDWriteTextRenderer) &&
            id != __uuidof(IDWritePixelSnapping))
            return E_NOINTERFACE;
        *out = static_cast<IDWriteTextRenderer*>(this);
        AddRef();
        return S_OK;
    }
    // Owned by TextRenderer; layout drawing is synchronous and does not retain the renderer.
    ULONG STDMETHODCALLTYPE AddRef() override {
        return 1;
    }
    ULONG STDMETHODCALLTYPE Release() override {
        return 1;
    }
    HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void*, BOOL* disabled) override {
        *disabled = FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetCurrentTransform(void*, DWRITE_MATRIX* matrix) override {
        *matrix = {1, 0, 0, 1, 0, 0};
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void*, FLOAT* scale) override {
        *scale = this->scale;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DrawGlyphRun(void*, FLOAT x, FLOAT y, DWRITE_MEASURING_MODE mode,
                                           const DWRITE_GLYPH_RUN* run, const DWRITE_GLYPH_RUN_DESCRIPTION*,
                                           IUnknown*) override {
        // Symmetric smoothing softens tiny strokes. Keep small UI text grid-fitted;
        // use two-axis smoothing once the physical glyph size can support it.
        auto* parameters = run->fontEmSize * scale <= 16 ? smallText.Get() : largeText.Get();
        return target->DrawGlyphRun(x, y, mode, run, parameters, color, nullptr);
    }
    HRESULT STDMETHODCALLTYPE DrawUnderline(void*, FLOAT, FLOAT, const DWRITE_UNDERLINE*,
                                            IUnknown*) override {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DrawStrikethrough(void*, FLOAT, FLOAT, const DWRITE_STRIKETHROUGH*,
                                                IUnknown*) override {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DrawInlineObject(void* context, FLOAT x, FLOAT y, IDWriteInlineObject* object,
                                               BOOL sideways, BOOL rtl, IUnknown* effect) override {
        return object->Draw(context, this, x, y, sideways, rtl, effect);
    }

    bool Initialize(HDC dc) {
        if (target && smallText && largeText && fallback)
            return true;
        target.Reset();
        factory.Reset();
        width = height = 0;
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory2),
                                       reinterpret_cast<IUnknown**>(factory.GetAddressOf()))))
            return false;
        if (FAILED(factory->GetSystemFontCollection(fonts.ReleaseAndGetAddressOf())))
            return false;
        ComPtr<IDWriteGdiInterop> interop;
        if (FAILED(factory->GetGdiInterop(&interop)) ||
            FAILED(interop->CreateBitmapRenderTarget(dc, 1, 1, &target)))
            return false;
        ComPtr<IDWriteBitmapRenderTarget1> grayscale;
        if (FAILED(target.As(&grayscale)) ||
            FAILED(grayscale->SetTextAntialiasMode(DWRITE_TEXT_ANTIALIAS_MODE_GRAYSCALE)))
            return false;
        ComPtr<IDWriteRenderingParams> defaults;
        if (FAILED(factory->CreateRenderingParams(&defaults)))
            return false;
        ComPtr<IDWriteRenderingParams1> grayscaleDefaults;
        defaults.As(&grayscaleDefaults);
        // Grayscale stays neutral after remote-desktop compression. Preserve Windows' gamma
        // and contrast compensation, rather than making light strokes artificially thin.
        float contrast = grayscaleDefaults ? grayscaleDefaults->GetGrayscaleEnhancedContrast() : 1.f;
        auto parameters = [&](DWRITE_RENDERING_MODE mode, ComPtr<IDWriteRenderingParams>& result) {
            ComPtr<IDWriteRenderingParams2> params;
            HRESULT hr = factory->CreateCustomRenderingParams(
                defaults->GetGamma(), defaults->GetEnhancedContrast(), contrast, 0,
                DWRITE_PIXEL_GEOMETRY_FLAT, mode, DWRITE_GRID_FIT_MODE_ENABLED, &params);
            result = params;
            return SUCCEEDED(hr);
        };
        if (!parameters(DWRITE_RENDERING_MODE_NATURAL, smallText) ||
            !parameters(DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC, largeText))
            return false;
        ComPtr<IDWriteFontFallbackBuilder> builder;
        ComPtr<IDWriteFontFallback> system;
        if (FAILED(factory->CreateFontFallbackBuilder(&builder)) ||
            FAILED(factory->GetSystemFontFallback(&system)))
            return false;
        // Use the same CJK face throughout mixed Chinese/Latin UI; retain system fallback
        // for symbols and scripts outside that face's coverage.
        const DWRITE_UNICODE_RANGE ranges[]{{0x2e80, 0x9fff}, {0xf900, 0xfaff}, {0xff00, 0xffef}};
        const wchar_t* families[]{L"Microsoft YaHei UI"};
        return SUCCEEDED(builder->AddMapping(ranges, std::size(ranges), families, std::size(families),
                                             nullptr, L"zh-CN", nullptr, 1)) &&
               SUCCEEDED(builder->AddMappings(system.Get())) &&
               SUCCEEDED(builder->CreateFontFallback(&fallback));
    }

    float Baseline(TextStyle style) const {
        if (style.baseline > 0)
            return style.baseline;
        UINT32 index = 0;
        BOOL exists = FALSE;
        ComPtr<IDWriteFontFamily> family;
        ComPtr<IDWriteFont> font;
        if (FAILED(fonts->FindFamilyName(style.family, &index, &exists)) || !exists ||
            FAILED(fonts->GetFontFamily(index, &family)) ||
            FAILED(family->GetFirstMatchingFont(static_cast<DWRITE_FONT_WEIGHT>(style.weight),
                                                DWRITE_FONT_STRETCH_NORMAL, DWRITE_FONT_STYLE_NORMAL, &font)))
            return style.size;
        DWRITE_FONT_METRICS metrics{};
        font->GetMetrics(&metrics);
        return (style.lineHeight +
                style.size * (metrics.ascent - metrics.descent) / metrics.designUnitsPerEm) /
               2;
    }

    IDWriteTextLayout* Layout(std::wstring_view text, TextStyle style, int w, int h, UINT flags) {
        for (auto& entry : entries)
            if (entry.style == style && entry.scale == scale && entry.width == w && entry.height == h &&
                entry.alignment == flags && entry.text == text)
                return entry.layout.Get();
        ComPtr<IDWriteTextFormat> format;
        if (FAILED(factory->CreateTextFormat(
                style.family, nullptr, static_cast<DWRITE_FONT_WEIGHT>(style.weight),
                DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, style.size, L"zh-CN", &format)))
            return nullptr;
        format->SetWordWrapping(flags & DT_WORDBREAK ? DWRITE_WORD_WRAPPING_WRAP
                                                     : DWRITE_WORD_WRAPPING_NO_WRAP);
        format->SetTextAlignment(flags & DT_CENTER  ? DWRITE_TEXT_ALIGNMENT_CENTER
                                 : flags & DT_RIGHT ? DWRITE_TEXT_ALIGNMENT_TRAILING
                                                    : DWRITE_TEXT_ALIGNMENT_LEADING);
        format->SetParagraphAlignment(flags & DT_VCENTER ? DWRITE_PARAGRAPH_ALIGNMENT_CENTER
                                                         : DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
        if (style.lineHeight > 0) {
            // A shared, physical-pixel baseline prevents CJK fallback or a changed value
            // from moving a line. Never rescale a rasterized glyph bitmap for DPI changes.
            format->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM,
                                   std::round(style.lineHeight * scale) / scale,
                                   std::floor(Baseline(style) * scale) / scale);
        }
        ComPtr<IDWriteTextFormat1> format1;
        if (FAILED(format.As(&format1)) || FAILED(format1->SetFontFallback(fallback.Get())))
            return nullptr;
        if (flags & DT_END_ELLIPSIS) {
            ComPtr<IDWriteInlineObject> ellipsis;
            factory->CreateEllipsisTrimmingSign(format.Get(), &ellipsis);
            DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
            format->SetTrimming(&trimming, ellipsis.Get());
        }
        ComPtr<IDWriteTextLayout> layout;
        if (FAILED(factory->CreateTextLayout(text.data(), static_cast<UINT32>(text.size()), format.Get(),
                                             w / scale, h / scale, &layout)))
            return nullptr;
        ComPtr<IDWriteTextLayout1> layout1;
        if (SUCCEEDED(layout.As(&layout1))) {
            layout1->SetPairKerning(TRUE, {0, static_cast<UINT32>(text.size())});
            layout1->SetCharacterSpacing(style.tracking / 2, style.tracking / 2, 0,
                                         {0, static_cast<UINT32>(text.size())});
        }
        if (entries.size() == 192)
            entries.erase(entries.begin());
        entries.push_back({std::wstring(text), style, scale, w, h, flags, std::move(layout)});
        return entries.back().layout.Get();
    }
};

TextRenderer::TextRenderer() : m_state(std::make_unique<State>()) {}
TextRenderer::~TextRenderer() = default;
void TextRenderer::Reset() {
    m_state->entries.clear();
}

int TextRenderer::MeasureHeight(HDC dc, int width, std::wstring_view text, TextStyle style,
                                float pixelsPerDip) {
    auto& state = *m_state;
    if (width <= 0 || pixelsPerDip <= 0 || !state.Initialize(dc))
        return 0;
    state.scale = pixelsPerDip;
    auto* layout = state.Layout(text, style, width, 1, DT_WORDBREAK);
    DWRITE_TEXT_METRICS metrics{};
    return layout && SUCCEEDED(layout->GetMetrics(&metrics))
               ? static_cast<int>(std::ceil(metrics.height * pixelsPerDip))
               : 0;
}

bool TextRenderer::Draw(HDC dc, RECT area, std::wstring_view text, TextStyle style, float pixelsPerDip,
                        COLORREF color, UINT alignment) {
    int w = area.right - area.left, h = area.bottom - area.top;
    if (w <= 0 || h <= 0 || text.empty())
        return true;
    auto& state = *m_state;
    if (!state.Initialize(dc))
        return false;
    if (pixelsPerDip <= 0 || FAILED(state.target->SetPixelsPerDip(pixelsPerDip)))
        return false;
    state.scale = pixelsPerDip;
    if (w > state.width || h > state.height) {
        int width = std::max(w, state.width), height = std::max(h, state.height);
        if (FAILED(state.target->Resize(width, height)))
            return false;
        state.width = width;
        state.height = height;
    }
    auto* layout = state.Layout(text, style, w, h, alignment);
    if (!layout)
        return false;
    HDC buffer = state.target->GetMemoryDC();
    BitBlt(buffer, 0, 0, w, h, dc, area.left, area.top, SRCCOPY);
    state.color = color;
    if (FAILED(layout->Draw(nullptr, &state, 0, 0)))
        return false;
    BitBlt(dc, area.left, area.top, w, h, buffer, 0, 0, SRCCOPY);
    return true;
}

}
