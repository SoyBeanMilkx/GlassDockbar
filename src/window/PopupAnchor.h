#pragma once
#include <optional>
#include <windows.h>

namespace glass::window {

inline constexpr wchar_t ScreenPanelOverlay[] = L"GlassDockbar.ScreenPanelOverlay";

inline constexpr wchar_t QuickSettingsAnchor[] = L"GlassDockbar.QuickSettingsAnchor.v1";

class PopupAnchor {
public:
    ~PopupAnchor() {
        Reset();
    }
    void Publish(HWND window, POINT clientPoint);
    void Reset();
    static std::optional<POINT> Read(HMONITOR monitor);

private:
    HWND m_window = nullptr;
};

POINT PlaceAbove(POINT anchor, SIZE panel, RECT workArea, int gap);

} // namespace glass::window
