#include "AppSettings.h"
#include "ExplorerMonitor.h"
#include "ExplorerService.h"
#include "utils/Handle.h"
#include <ExplorerProtocol.h>
#include <filesystem>
#include <iostream>
#include <string_view>

namespace {
glass::ExplorerService service;
BOOL WINAPI Stop(DWORD reason) {
    if (reason == CTRL_C_EVENT || reason == CTRL_CLOSE_EVENT || reason == CTRL_BREAK_EVENT) {
        service.RequestStop();
        return TRUE;
    }
    return FALSE;
}

}

int wmain(int argc, wchar_t** argv) {
    if (argc == 2 &&
        (std::wstring_view(argv[1]) == L"--status" || std::wstring_view(argv[1]) == L"--inspect" ||
         std::wstring_view(argv[1]) == L"--profile-start" ||
         std::wstring_view(argv[1]) == L"--profile-stop")) {
        for (HWND window : glass::ExplorerWindows()) {
            if (!GetPropW(window, glass::explorer::WindowProperty))
                continue;
            auto read = [window](glass::explorer::Command command) {
                DWORD_PTR result = 0;
                SendMessageTimeoutW(window, glass::explorer::ControlMessage(), command, 0,
                                    SMTO_ABORTIFHUNG | SMTO_BLOCK, 1000, &result);
                return result;
            };
            if (std::wstring_view(argv[1]) == L"--profile-start" ||
                std::wstring_view(argv[1]) == L"--profile-stop") {
                read(std::wstring_view(argv[1]) == L"--profile-start" ? glass::explorer::ProfileStart
                                                                      : glass::explorer::ProfileStop);
                continue;
            }
            if (std::wstring_view(argv[1]) == L"--inspect")
                read(glass::explorer::Inspect);
            std::wcout << L"Window " << window << L" | frames " << read(glass::explorer::Frames)
                       << L" | worker CPU ms " << read(glass::explorer::CpuMicros) / 1000.0 << L" | captures "
                       << read(glass::explorer::Captures) << L" | material repaints "
                       << read(glass::explorer::Repaints) << L" | updates " << read(glass::explorer::Updates)
                       << L" | first frame ms " << read(glass::explorer::FirstFrameMicros) / 1000.0
                       << L" | submit ms " << read(glass::explorer::SubmitMicros) / 1000.0
                       << L" | present ms " << read(glass::explorer::PresentMicros) / 1000.0
                       << L" | geometry updates " << read(glass::explorer::GeometryUpdates)
                       << L" | buffer resizes " << read(glass::explorer::BufferResizes)
                       << L" | backdrop resizes " << read(glass::explorer::BackdropResizes) << L'\n';
        }
        return 0;
    }
    if (argc == 2 && std::wstring_view(argv[1]) == L"--disable") {
        return FAILED(glass::ExplorerService::Disable()) ? 1 : 0;
    }
    if (argc != 1) {
        std::wcerr
            << L"GlassExplorer [--disable | --status | --inspect | --profile-start | --profile-stop]\n";
        return 1;
    }
    wchar_t executable[32768]{};
    GetModuleFileNameW(nullptr, executable, std::size(executable));
    auto path = std::filesystem::path(executable).parent_path() / L"glassExplorer.dll";
    glass::AppSettings settings;
    try {
        settings = glass::LoadSettings(path.parent_path() / L"GlassDockbar.ini");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    HRESULT hr = service.Start(path, settings.glass[glass::GlassComponent::Explorer], settings.corners);
    if (hr != S_OK) {
        std::wcerr << (hr == S_FALSE ? L"Already running\n" : L"Cannot start Explorer glass\n");
        return 1;
    }
    SetConsoleCtrlHandler(Stop, TRUE);
    std::wcout << L"Explorer liquid glass started; --disable restores windows.\n" << std::flush;
    service.Wait();
    service.Stop();
    SetConsoleCtrlHandler(Stop, FALSE);
    return 0;
}
