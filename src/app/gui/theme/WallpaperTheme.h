#pragma once
#include "ThemePalette.h"
#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <optional>
#include <thread>

namespace glass::gui {
ThemePalette PaletteFromWallpaper(const std::filesystem::path& path, COLORREF background);

class WallpaperTheme {
public:
    static constexpr UINT Changed = WM_APP + 0x317;
    ~WallpaperTheme();
    void Request(HWND window);
    std::optional<ThemePalette> Take();

private:
    void Work();
    std::thread m_worker;
    std::mutex m_mutex;
    std::condition_variable m_wake;
    HWND m_window = nullptr;
    RECT m_monitor{};
    unsigned m_requested = 0;
    bool m_stop = false;
    std::optional<ThemePalette> m_result;
};
}
