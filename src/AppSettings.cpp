#include "AppSettings.h"
#include <cerrno>
#include <cwchar>
#include <stdexcept>
#include <system_error>
#include <windows.h>

namespace glass {
namespace {

std::wstring Read(const std::filesystem::path& path, const wchar_t* key, const wchar_t* fallback,
                  const wchar_t* section = L"Dock") {
    wchar_t value[128]{};
    DWORD length = GetPrivateProfileStringW(section, key, fallback, value, std::size(value), path.c_str());
    if (length == std::size(value) - 1) {
        throw std::runtime_error("Configuration value is too long");
    }
    return value;
}

double ReadNumber(const std::filesystem::path& path, const wchar_t* key, const wchar_t* fallback,
                  const wchar_t* section = L"Dock") {
    auto text = Read(path, key, fallback, section);
    wchar_t* end = nullptr;
    errno = 0;
    double value = std::wcstod(text.c_str(), &end);
    if (errno || end == text.c_str() || *end) {
        throw std::runtime_error("Invalid numeric configuration value");
    }
    return value;
}

std::uint32_t ReadColor(const std::wstring& text, const char* error) {
    if (text.size() != 7 || text.front() != L'#' ||
        text.find_first_not_of(L"0123456789abcdefABCDEF", 1) != std::wstring::npos)
        throw std::runtime_error(error);
    return std::stoul(text.substr(1), nullptr, 16);
}

}

std::filesystem::path ExecutableDirectory() {
    std::wstring path(32768, L'\0');
    DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (!length || length >= path.size()) {
        throw std::runtime_error("Cannot resolve executable path");
    }
    path.resize(length);
    return std::filesystem::path(path).parent_path();
}

AppSettings LoadSettings(const std::filesystem::path& path) {
    AppSettings config;
    auto mask = Read(path, L"MaskColor", L"auto", L"Glass");
    if (mask != L"auto")
        config.glass.maskColor = ReadColor(mask, "Glass.MaskColor must be auto or #RRGGBB");
    double opacity = ReadNumber(path, L"MaskOpacity", L"0.08", L"Glass");
    if (!std::isfinite(opacity) || opacity < 0 || opacity > 1)
        throw std::runtime_error("Glass.MaskOpacity must be between 0 and 1");
    config.glass.maskOpacity = static_cast<float>(opacity);
    auto explorer = Read(path, L"ExplorerGlass", L"1", L"Features");
    if (explorer != L"0" && explorer != L"1")
        throw std::runtime_error("ExplorerGlass must be 0 or 1");
    config.explorerGlass = explorer == L"1";
    auto menu = Read(path, L"ContextMenuGlass", L"1", L"Features");
    if (menu != L"0" && menu != L"1")
        throw std::runtime_error("ContextMenuGlass must be 0 or 1");
    config.contextMenuGlass = menu == L"1";
    auto& settings = config.dock;
    settings.cornerRadius = ReadNumber(path, L"CornerRadius", L"18");
    settings.bottomGap = ReadNumber(path, L"BottomGap", L"2");
    settings.padding = ReadNumber(path, L"Padding", L"12");
    settings.tintOpacity = ReadNumber(path, L"TintOpacity", L"0.35");
    settings.lift = ReadNumber(path, L"Lift", L"10");
    settings.tintColor = ReadColor(Read(path, L"TintColor", L"#202028"), "TintColor must be #RRGGBB");
    if (!settings.IsValid()) {
        throw std::runtime_error("Configuration value is outside the allowed range");
    }
    auto mode = Read(path, L"MaximizeMode", L"above");
    if (mode == L"cover")
        config.desktop.mode = window::MaximizeMode::CoverDock;
    else if (mode == L"overlay")
        config.desktop.mode = window::MaximizeMode::OverlayDock;
    else if (mode != L"above")
        throw std::runtime_error("MaximizeMode must be cover, overlay or above");
    config.desktop.gap = ReadNumber(path, L"WindowGap", L"8");
    if (!std::isfinite(config.desktop.gap) || config.desktop.gap < 0 || config.desktop.gap > 64)
        throw std::runtime_error("WindowGap must be between 0 and 64 DIP");
    return config;
}

void SaveSettings(const std::filesystem::path& path, const AppSettings& settings) {
    if (!settings.IsValid())
        throw std::runtime_error("Configuration value is outside the allowed range");
    auto target = std::filesystem::absolute(path);
    wchar_t temporary[MAX_PATH]{};
    if (!GetTempFileNameW(target.parent_path().c_str(), L"gdb", 0, temporary))
        throw std::system_error(GetLastError(), std::system_category(), "Create configuration file");
    struct Cleanup {
        const wchar_t* path;
        ~Cleanup() {
            DeleteFileW(path);
        }
    } cleanup{temporary};
    if (std::filesystem::exists(target))
        std::filesystem::copy_file(target, temporary, std::filesystem::copy_options::overwrite_existing);
    auto write = [&](const wchar_t* section, const wchar_t* key, const std::wstring& value) {
        if (!WritePrivateProfileStringW(section, key, value.c_str(), temporary))
            throw std::system_error(GetLastError(), std::system_category(), "Write configuration");
    };
    auto number = [&](const wchar_t* section, const wchar_t* key, double value) {
        wchar_t text[32]{};
        std::swprintf(text, std::size(text), L"%.9g", value);
        write(section, key, text);
    };
    auto color = [](std::uint32_t value) {
        wchar_t text[8]{};
        std::swprintf(text, std::size(text), L"#%06X", static_cast<unsigned>(value));
        return std::wstring(text);
    };
    const auto& dock = settings.dock;
    number(L"Dock", L"CornerRadius", dock.cornerRadius);
    number(L"Dock", L"BottomGap", dock.bottomGap);
    number(L"Dock", L"Lift", dock.lift);
    number(L"Dock", L"Padding", dock.padding);
    number(L"Dock", L"WindowGap", settings.desktop.gap);
    number(L"Dock", L"TintOpacity", dock.tintOpacity);
    write(L"Dock", L"TintColor", color(dock.tintColor));
    write(L"Dock", L"MaximizeMode",
          settings.desktop.mode == window::MaximizeMode::CoverDock     ? L"cover"
          : settings.desktop.mode == window::MaximizeMode::OverlayDock ? L"overlay"
                                                                       : L"above");
    write(L"Glass", L"MaskColor",
          settings.glass.maskColor == GlassSettings::AutoColor ? L"auto" : color(settings.glass.maskColor));
    number(L"Glass", L"MaskOpacity", settings.glass.maskOpacity);
    write(L"Features", L"ExplorerGlass", settings.explorerGlass ? L"1" : L"0");
    write(L"Features", L"ContextMenuGlass", settings.contextMenuGlass ? L"1" : L"0");
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, temporary);
    if (!MoveFileExW(temporary, target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        throw std::system_error(GetLastError(), std::system_category(), "Save configuration");
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, target.c_str());
}

}
