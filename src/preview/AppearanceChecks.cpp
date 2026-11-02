#include "AppSettings.h"
#include "material/Appearance.h"
#include "module/xaml/GlassBrush.h"
#include "utils/GlassMessage.h"
#include "utils/Handle.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <limits>
#include <stdexcept>

using namespace glass;

namespace {
void Require(bool condition, const char* message) {
    if (!condition)
        throw std::runtime_error(message);
}

struct Configuration {
    std::filesystem::path path = std::filesystem::temp_directory_path() /
                                 (L"GlassMask-" + std::to_wstring(GetCurrentProcessId()) + L".ini");
    ~Configuration() {
        std::error_code error;
        std::filesystem::remove(path, error);
        material::ConfigureGlass({});
    }
    AppSettings Read(const char* text) const {
        Handle file(CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr));
        DWORD written = 0, length = static_cast<DWORD>(std::strlen(text));
        Require(file && WriteFile(file.Get(), text, length, &written, nullptr) && written == length,
                "Write temporary glass configuration");
        file.Reset();
        WritePrivateProfileStringW(nullptr, nullptr, nullptr, path.c_str());
        return LoadSettings(path);
    }
};
}

void CheckGlassAppearance() {
    Configuration config;
    auto defaults = config.Read("[Dock]\nTintColor=#202028\n");
    Require(material::ConfigureGlass(defaults.glass), "Accept older INI without Glass section");
    material::GlassStyle original;
    Require(material::ResolveGlassStyle(original) == original, "Preserve default glass appearance");
    original.tint = {0.08f, 0.09f, 0.12f, 0.08f};
    Require(material::ResolveGlassStyle(original) == original, "Auto color preserves dark window preset");

    auto settings = config.Read("[Glass]\nMaskColor=#12aBef\nMaskOpacity=0.25\n").glass;
    Require(settings.maskColor == 0x12ABEF && settings.maskOpacity == 0.25f, "Read RGB and opacity");
    Require(material::ConfigureGlass(settings), "Configure custom mask");
    auto expected = original;
    expected.tint = {18 / 255.0f, 171 / 255.0f, 239 / 255.0f, 0.25f};
    Require(material::ResolveGlassStyle(original) == expected, "Only override material tint");
    Require(GlassTintMarkup(original) == L"<SolidColorBrush Color=\"#4012ABEF\"/>",
            "Fallback tint matches configured GPU tint");

    for (const auto& value :
         std::array{GlassSettings{}, settings, GlassSettings{0, 0}, GlassSettings{0xFFFFFF, 1}}) {
        GlassSettings decoded;
        Require(ReadGlassPayload(GlassPayload(value), decoded) && decoded.maskColor == value.maskColor &&
                    decoded.maskOpacity == value.maskOpacity,
                "Window enable payload preserves RGB, float opacity and transparent black");
    }
    GlassSettings legacy;
    Require(ReadGlassPayload(0, legacy) && legacy.maskColor == GlassSettings::AutoColor &&
                legacy.maskOpacity == 0.08f,
            "Legacy window enable uses default appearance");
    for (const auto& value :
         std::array{GlassSettings{0x1000000, 0.1f}, GlassSettings{0, -0.1f}, GlassSettings{0, 1.1f},
                    GlassSettings{0, std::numeric_limits<float>::quiet_NaN()}}) {
        GlassSettings decoded;
        Require(!ReadGlassPayload(GlassPayload(value), decoded) && !material::ConfigureGlass(value),
                "Reject invalid appearance before entering host");
    }
    Require(material::ResolveGlassStyle(original) == expected, "Invalid mask preserves active configuration");
    for (const char* text : {"MaskColor=#FFF", "MaskColor=#GG0000", "MaskColor=#80112233", "MaskOpacity=-0.1",
                             "MaskOpacity=1.000000001", "MaskOpacity=nan", "MaskOpacity=inf",
                             "MaskOpacity=bad", "MaskOpacity="}) {
        bool rejected = false;
        try {
            config.Read((std::string("[Glass]\n") + text + '\n').c_str());
        } catch (const std::runtime_error&) {
            rejected = true;
        }
        Require(rejected, "Reject malformed or out-of-range INI values");
    }
    Require(material::ConfigureGlass(config.Read("[Glass]\nMaskColor=#000000\nMaskOpacity=0\n").glass),
            "Allow fully transparent mask");
    Require(material::ResolveGlassStyle(original).tint[3] == 0, "Zero opacity removes mask");
    config.Read("[Extra]\nPreserve=custom\n");
    AppSettings saved;
    saved.dock = {24.5, 4, 16, 0.45, 12, 0x123456};
    saved.desktop = {window::MaximizeMode::OverlayDock, 9.5};
    saved.glass = {0xABCDEF, 0.27f};
    saved.explorerGlass = false;
    SaveSettings(config.path, saved);
    auto loaded = LoadSettings(config.path);
    Require(loaded.dock.cornerRadius == 24.5 && loaded.dock.bottomGap == 4 && loaded.dock.padding == 16 &&
                loaded.dock.tintOpacity == 0.45 && loaded.dock.lift == 12 &&
                loaded.dock.tintColor == 0x123456 &&
                loaded.desktop.mode == window::MaximizeMode::OverlayDock && loaded.desktop.gap == 9.5 &&
                loaded.glass.maskColor == 0xABCDEF && loaded.glass.maskOpacity == 0.27f &&
                !loaded.explorerGlass && loaded.contextMenuGlass,
            "Persist and reload all GUI configuration fields");
    wchar_t preserved[16]{};
    GetPrivateProfileStringW(L"Extra", L"Preserve", L"", preserved, std::size(preserved),
                             config.path.c_str());
    Require(std::wstring_view(preserved) == L"custom", "Preserve unknown INI settings when saving");
    saved.glass.maskColor = GlassSettings::AutoColor;
    SaveSettings(config.path, saved);
    Require(LoadSettings(config.path).glass.maskColor == GlassSettings::AutoColor, "Persist automatic color");
    saved.desktop.gap = std::numeric_limits<double>::quiet_NaN();
    bool rejected = false;
    try {
        SaveSettings(config.path, saved);
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    Require(rejected && LoadSettings(config.path).desktop.gap == 9.5,
            "Reject invalid saves without changing the existing configuration");
    std::puts("PASS: glass mask defaults, RGB/opacity validation, host payload and fallback consistency");
    std::puts("PASS: configuration save/reload, unknown keys and failed-save preservation");
}
