#include "AlphaText.h"
#include "UiMetrics.h"
#include <algorithm>
#include <uxtheme.h>

namespace glass::explorer {
namespace {
struct BufferedThread {
    HRESULT result = BufferedPaintInit();
    ~BufferedThread() {
        if (SUCCEEDED(result))
            BufferedPaintUnInit();
    }
};
}

BOOL DrawAlphaText(decltype(&ExtTextOutW) draw, HDC dc, int x, int y, UINT options, const RECT* clip,
                   LPCWSTR text, UINT count, const INT* spacing) {
    UiTiming timing(UiWork::Text);
    auto fallback = [&] { return draw(dc, x, y, options, clip, text, count, spacing); };
    if (!text || !count || GetMapMode(dc) != MM_TEXT || (GetTextAlign(dc) & TA_UPDATECP))
        return fallback();
    thread_local BufferedThread painting;
    if (FAILED(painting.result))
        return fallback();
    SIZE size{};
    BOOL measured =
        options & ETO_GLYPH_INDEX
            ? GetTextExtentPointI(dc, reinterpret_cast<WORD*>(const_cast<LPWSTR>(text)), count, &size)
            : GetTextExtentPoint32W(dc, text, count, &size);
    if (!measured)
        return fallback();
    if (spacing) {
        int width = 0, dy = 0;
        for (UINT i = 0; i < count; ++i) {
            width += spacing[i * ((options & ETO_PDY) ? 2 : 1)];
            if (options & ETO_PDY)
                dy += spacing[i * 2 + 1];
        }
        size.cx = std::max<LONG>(size.cx, width);
        size.cy += std::abs(dy);
    }
    UINT align = GetTextAlign(dc);
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    int left = x, top = y;
    if ((align & TA_CENTER) == TA_CENTER)
        left -= size.cx / 2;
    else if (align & TA_RIGHT)
        left -= size.cx;
    if ((align & TA_BASELINE) == TA_BASELINE)
        top -= metrics.tmAscent;
    else if (align & TA_BOTTOM)
        top -= size.cy;
    RECT bounds{left - metrics.tmOverhang - 2, top - 2, left + size.cx + metrics.tmOverhang + 2,
                top + size.cy + 2};
    if ((options & ETO_CLIPPED) && clip)
        IntersectRect(&bounds, &bounds, clip);
    if (IsRectEmpty(&bounds))
        return TRUE;
    if (bounds.right - bounds.left > 32768 || bounds.bottom - bounds.top > 4096)
        return fallback();
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    BP_PAINTPARAMS parameters{sizeof(parameters), BPPF_ERASE, nullptr, &blend};
    HDC mask = nullptr;
    HPAINTBUFFER buffer = BeginBufferedPaint(dc, &bounds, BPBF_TOPDOWNDIB, &parameters, &mask);
    if (!buffer)
        return fallback();
    auto font = SelectObject(mask, GetCurrentObject(dc, OBJ_FONT));
    SetTextAlign(mask, align);
    SetLayout(mask, GetLayout(dc));
    SetBkMode(mask, TRANSPARENT);
    SetTextColor(mask, RGB(255, 255, 255));
    BOOL result = draw(mask, x, y, options & ~ETO_OPAQUE, clip, text, count, spacing);
    SelectObject(mask, font);
    RGBQUAD* pixels = nullptr;
    int stride = 0;
    if (!result || FAILED(GetBufferedPaintBits(buffer, &pixels, &stride))) {
        EndBufferedPaint(buffer, FALSE);
        return fallback();
    }
    COLORREF color = GetTextColor(dc);
    for (int row = 0; row < bounds.bottom - bounds.top; ++row) {
        for (int col = 0; col < bounds.right - bounds.left; ++col) {
            auto& pixel = pixels[row * stride + col];
            unsigned alpha = (pixel.rgbRed + 2u * pixel.rgbGreen + pixel.rgbBlue) / 4;
            pixel = {BYTE(GetBValue(color) * alpha / 255), BYTE(GetGValue(color) * alpha / 255),
                     BYTE(GetRValue(color) * alpha / 255), BYTE(alpha)};
        }
    }
    return SUCCEEDED(EndBufferedPaint(buffer, TRUE));
}
}
