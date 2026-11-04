#pragma once
#include <memory>
#include <string_view>
#include <windows.h>

namespace glass::gui {

struct TextStyle {
    const wchar_t* family;
    float size;
    int weight;
    float lineHeight = 0;
    float baseline = 0;
    float tracking = 0;
    bool operator==(const TextStyle&) const = default;
};

// DirectWrite outline text on opaque GDI surfaces, with grayscale antialiasing for remote displays.
class TextRenderer {
public:
    TextRenderer();
    ~TextRenderer();
    void Reset();
    int MeasureHeight(HDC dc, int width, std::wstring_view text, TextStyle style, float pixelsPerDip);
    bool Draw(HDC dc, RECT area, std::wstring_view text, TextStyle style, float pixelsPerDip, COLORREF color,
              UINT alignment);

private:
    struct State;
    std::unique_ptr<State> m_state;
};

}
