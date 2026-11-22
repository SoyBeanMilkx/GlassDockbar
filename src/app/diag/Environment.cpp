#include "AppSettings.h"
#include "Service.h"
#include "app/BundleResources.h"
#include "diag/Format.h"
#include "utils/FileHash.h"
#include "utils/Handle.h"
#include <BuildInfo.h>
#include <Protocol.h>
#include <bit>
#include <dxgi1_6.h>
#include <tlhelp32.h>
#include <vector>
#include <winternl.h>
#include <wrl/client.h>

namespace glass::diag {
using Microsoft::WRL::ComPtr;
namespace {

std::string FileVersion(const std::filesystem::path& path) {
    DWORD unused = 0;
    DWORD size = GetFileVersionInfoSizeW(path.c_str(), &unused);
    std::vector<BYTE> data(size);
    VS_FIXEDFILEINFO* info = nullptr;
    UINT length = 0;
    if (!size || !GetFileVersionInfoW(path.c_str(), 0, size, data.data()) ||
        !VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &length) ||
        length < sizeof(*info))
        return "unknown";
    return std::to_string(HIWORD(info->dwFileVersionMS)) + "." +
           std::to_string(LOWORD(info->dwFileVersionMS)) + "." +
           std::to_string(HIWORD(info->dwFileVersionLS)) + "." +
           std::to_string(LOWORD(info->dwFileVersionLS));
}

std::string Identity(const std::filesystem::path& path) {
    FileDigest hash{};
    HRESULT hr = HashFile(path, hash);
    return "{\"name\":" + Quote(Utf8(path.filename().wstring())) +
           ",\"version\":" + Quote(FileVersion(path)) +
           ",\"sha256\":" + Quote(SUCCEEDED(hr) ? Utf8(DigestText(hash)) : "unknown") +
           ",\"result\":" + Quote(Hex(static_cast<DWORD>(hr))) + "}";
}

std::string Hosts(const std::wstring& appName) {
    std::string result = "[";
    Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    PROCESSENTRY32W process{};
    process.dwSize = sizeof(process);
    DWORD session = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &session);
    for (BOOL more = Process32FirstW(snapshot.Get(), &process); more;
         more = Process32NextW(snapshot.Get(), &process)) {
        bool relevant = false;
        for (auto name : {L"explorer.exe", L"ShellExperienceHost.exe", L"ShellHost.exe", L"SearchHost.exe",
                          L"StartMenuExperienceHost.exe", appName.c_str()})
            relevant |= _wcsicmp(process.szExeFile, name) == 0;
        DWORD otherSession = 0;
        if (!relevant || !ProcessIdToSessionId(process.th32ProcessID, &otherSession) ||
            otherSession != session)
            continue;
        if (result.size() > 1)
            result += ',';
        result += "{\"name\":" + Quote(Utf8(process.szExeFile)) +
                  ",\"pid\":" + std::to_string(process.th32ProcessID);
        Handle handle(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process.th32ProcessID));
        FILETIME created{}, exited{}, kernel{}, user{};
        if (handle && GetProcessTimes(handle.Get(), &created, &exited, &kernel, &user))
            result += ",\"start\":" + Quote(Hex((static_cast<std::uint64_t>(created.dwHighDateTime) << 32) |
                                                created.dwLowDateTime));
        HANDLE raw = nullptr;
        if (handle && OpenProcessToken(handle.Get(), TOKEN_QUERY, &raw)) {
            Handle token(raw);
            DWORD container = 0, size = 0;
            TOKEN_ELEVATION elevation{};
            GetTokenInformation(token.Get(), TokenIsAppContainer, &container, sizeof(container), &size);
            GetTokenInformation(token.Get(), TokenElevation, &elevation, sizeof(elevation), &size);
            result += ",\"app_container\":" + std::to_string(container) +
                      ",\"elevated\":" + std::to_string(elevation.TokenIsElevated);
        }
        Handle modules(CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, process.th32ProcessID));
        result += ",\"modules_readable\":" + std::string(modules ? "true" : "false") + ",\"modules\":[";
        MODULEENTRY32W module{};
        module.dwSize = sizeof(module);
        bool first = true;
        for (BOOL more = Module32FirstW(modules.Get(), &module); more;
             more = Module32NextW(modules.Get(), &module)) {
            bool ours = _wcsnicmp(module.szModule, L"glass", 5) == 0;
            if (!ours && _wcsicmp(module.szModule, L"Windows.UI.Xaml.dll") &&
                _wcsicmp(module.szModule, L"Microsoft.UI.Xaml.dll") &&
                _wcsicmp(module.szModule, L"twinui.pcshell.dll"))
                continue;
            if (!first)
                result += ',';
            first = false;
            result += ours ? Identity(module.szExePath)
                           : "{\"name\":" + Quote(Utf8(module.szModule)) +
                                 ",\"version\":" + Quote(FileVersion(module.szExePath)) + "}";
        }
        result += "]}";
    }
    return result + ']';
}

std::string Displays() {
    std::string result = "[";
    ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()))))
        return "[]";
    for (UINT i = 0;; ++i) {
        ComPtr<IDXGIAdapter1> adapter;
        if (factory->EnumAdapters1(i, adapter.GetAddressOf()) != S_OK)
            break;
        DXGI_ADAPTER_DESC1 desc{};
        adapter->GetDesc1(&desc);
        LARGE_INTEGER driver{};
        HRESULT driverResult = adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &driver);
        if (i)
            result += ',';
        result += "{\"gpu\":" + Quote(Utf8(desc.Description)) +
                  ",\"vendor\":" + std::to_string(desc.VendorId) +
                  ",\"device\":" + std::to_string(desc.DeviceId) +
                  ",\"driver\":" + Quote(SUCCEEDED(driverResult) ? Hex(driver.QuadPart) : "unknown") +
                  ",\"outputs\":[";
        for (UINT j = 0;; ++j) {
            ComPtr<IDXGIOutput> output;
            if (adapter->EnumOutputs(j, output.GetAddressOf()) != S_OK)
                break;
            DXGI_OUTPUT_DESC screen{};
            output->GetDesc(&screen);
            DEVMODEW mode{};
            mode.dmSize = sizeof(mode);
            EnumDisplaySettingsW(screen.DeviceName, ENUM_CURRENT_SETTINGS, &mode);
            if (j)
                result += ',';
            result += "{\"rect\":[" + std::to_string(screen.DesktopCoordinates.left) + "," +
                      std::to_string(screen.DesktopCoordinates.top) + "," +
                      std::to_string(screen.DesktopCoordinates.right) + "," +
                      std::to_string(screen.DesktopCoordinates.bottom) +
                      "],\"hz\":" + std::to_string(mode.dmDisplayFrequency);
            ComPtr<IDXGIOutput6> hdr;
            if (SUCCEEDED(output->QueryInterface(IID_PPV_ARGS(hdr.GetAddressOf())))) {
                DXGI_OUTPUT_DESC1 extended{};
                if (SUCCEEDED(hdr->GetDesc1(&extended)))
                    result += ",\"color_space\":" + std::to_string(extended.ColorSpace) +
                              ",\"bits_per_color\":" + std::to_string(extended.BitsPerColor);
            }
            result += '}';
        }
        result += "]}";
    }
    return result + ']';
}

}

std::string Environment() {
    auto executable = ExecutablePath();
    RTL_OSVERSIONINFOW os{};
    os.dwOSVersionInfoSize = sizeof(os);
    auto version = std::bit_cast<LONG(WINAPI*)(PRTL_OSVERSIONINFOW)>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
    if (version)
        version(&os);
    DWORD revision = 0, size = sizeof(revision);
    RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"UBR",
                 RRF_RT_REG_DWORD, nullptr, &revision, &size);
    SYSTEM_INFO system{};
    GetNativeSystemInfo(&system);
    std::string result = "{\"schema\":1,\"application\":" + Quote(diag::Version) +
                         ",\"revision\":" + Quote(Revision) +
                         ",\"protocol\":" + std::to_string(ProtocolVersion) + ",\"windows\":" +
                         Quote(std::to_string(os.dwMajorVersion) + "." + std::to_string(os.dwMinorVersion) +
                               "." + std::to_string(os.dwBuildNumber) + "." + std::to_string(revision)) +
                         ",\"native_arch\":" + std::to_string(system.wProcessorArchitecture) +
                         ",\"process_bits\":64,\"remote_session\":" +
                         std::string(GetSystemMetrics(SM_REMOTESESSION) ? "true" : "false") +
                         ",\"system_dpi\":" + std::to_string(GetDpiForSystem()) +
                         ",\"binary\":" + Identity(executable);
    result += ",\"hosts\":" + Hosts(executable.filename().wstring()) + ",\"displays\":" + Displays();
    try {
        auto settings = LoadSettings(executable.parent_path() / L"GlassDockbar.ini");
        result += ",\"configuration\":{\"dock\":" + std::to_string(settings.dockEnabled) +
                  ",\"shell\":" + std::to_string(settings.shellGlass) +
                  ",\"explorer\":" + std::to_string(settings.explorerGlass) +
                  ",\"menu\":" + std::to_string(settings.contextMenuGlass) +
                  ",\"height\":" + std::to_string(settings.dock.height) +
                  ",\"bottom\":" + std::to_string(settings.dock.bottomDistance) +
                  ",\"width\":" + std::to_string(settings.dock.width) +
                  ",\"maximize\":" + std::to_string(static_cast<unsigned>(settings.desktop.mode)) +
                  ",\"materials\":[";
        for (unsigned i = 0; i < settings.glass.values.size(); ++i) {
            const auto& glass = settings.glass.values[i];
            if (i)
                result += ',';
            result += "{\"component\":" + Quote(Utf8(SurfaceSettings::Keys[i])) +
                      ",\"color\":" + Quote(Hex(glass.maskColor)) +
                      ",\"opacity\":" + std::to_string(glass.maskOpacity) +
                      ",\"blur\":" + std::to_string(glass.blurRadius) +
                      ",\"refraction\":" + std::to_string(glass.tuning.refraction) +
                      ",\"edge\":" + std::to_string(glass.tuning.edgeWidth) +
                      ",\"dispersion\":" + std::to_string(glass.tuning.dispersion) +
                      ",\"lighting\":" + std::to_string(glass.tuning.lighting) + "}";
        }
        result += "]}";
    } catch (...) {
        result += ",\"configuration\":{\"readable\":false}";
    }
    return result + "}\n";
}

}
