#pragma once

#include "window/DesktopLayout.h"
#include <GlassSettings.h>
#include <Settings.h>
#include <filesystem>

namespace glass {

struct AppSettings {
    Settings dock;
    GlassSettings glass;
    window::DesktopOptions desktop;
    bool explorerGlass = true;
    bool contextMenuGlass = true;

    bool IsValid() const {
        return dock.IsValid() && glass.IsValid() && std::isfinite(desktop.gap) && desktop.gap >= 0 &&
               desktop.gap <= 64 &&
               (desktop.mode == window::MaximizeMode::AboveDock ||
                desktop.mode == window::MaximizeMode::CoverDock ||
                desktop.mode == window::MaximizeMode::OverlayDock);
    }
};

std::filesystem::path ExecutableDirectory();
AppSettings LoadSettings(const std::filesystem::path& path);
void SaveSettings(const std::filesystem::path& path, const AppSettings& settings);

}
