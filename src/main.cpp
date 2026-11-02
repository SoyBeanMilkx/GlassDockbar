#include "AppSettings.h"
#include "app/BundleResources.h"
#include "app/ExplorerService.h"
#include "app/ExplorerSession.h"
#include "app/MenuSession.h"
#include "app/ModuleFile.h"
#include "app/ModuleLoader.h"
#include "app/ShellLifecycle.h"
#include "app/ShellMonitor.h"
#include "app/gui/SettingsWindow.h"
#include "utils/Logging.h"
#include "utils/Pipe.h"
#include <cstdio>
#include <iostream>
#include <objbase.h>
#include <shellapi.h>
#include <string_view>

namespace {

HANDLE stopEvent = nullptr;

bool Pending(HRESULT result) {
    return result == HRESULT_FROM_WIN32(ERROR_NOT_FOUND) || result == HRESULT_FROM_WIN32(ERROR_NOT_READY) ||
           result == HRESULT_FROM_WIN32(ERROR_TIMEOUT);
}

BOOL WINAPI OnConsoleControl(DWORD control) {
    if (control == CTRL_C_EVENT || control == CTRL_BREAK_EVENT || control == CTRL_CLOSE_EVENT) {
        SetEvent(stopEvent);
        return TRUE;
    }
    return FALSE;
}

void PrintStatus(const glass::Response& response) {
    std::wcout << (response.enabled ? L"Enabled" : L"Disabled") << L" | taskbars: " << response.taskbars
               << L" | styled elements: " << response.styledElements << L" | errors: " << response.failures
               << L'\n';
    std::wcout << L"Watching: " << response.watching << L" | elements: " << response.elements << L" | added: "
               << response.created << L" | removed: " << response.removed << L'\n';
    std::wcout.flush();
}

int Run(int argc, wchar_t** argv) {
    using namespace glass;
    std::wstring_view option = argc > 1 ? argv[1] : L"--enable";
    if (argc > 2 || option == L"--help") {
        std::wcout << L"GlassDockbar [--gui | --enable | --inspect | --disable | --status | --tree | "
                      L"--verify | --help]\n"
                      L"Default: open settings. --enable runs the effects controller in the background.\n"
                      L"Settings: GlassDockbar.ini beside the executable.\n";
        return argc > 2 ? 1 : 0;
    }
    if (option == L"--verify") {
        for (int id : {IDR_MINHOOK_LICENSE, IDR_GLASS_LICENSE}) {
            HRSRC resource = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
            if (!resource || !SizeofResource(nullptr, resource)) {
                std::wcerr << L"Bundled license is missing.\n";
                return 1;
            }
        }
        auto directory = ExecutableDirectory();
        for (const auto* name :
             {L"GlassDockbar.Hook.dll", L"GlassExplorer.Hook.dll", L"GlassMenu.Hook.dll"}) {
            std::filesystem::path cached;
            HRESULT hr = PrepareModuleFile(GetCurrentProcessId(), directory / name, cached);
            if (FAILED(hr)) {
                std::wcerr << L"Cannot verify " << name << L": " << ErrorText(hr) << L'\n';
                return 1;
            }
            std::wcout << L"Verified " << name << L": " << cached.c_str() << L'\n';
        }
        return 0;
    }
    if (option != L"--enable" && option != L"--inspect" && option != L"--disable" && option != L"--status" &&
        option != L"--tree") {
        std::wcerr << L"Unknown argument. Use --help.\n";
        return 1;
    }
    DWORD processId = FindExplorer();
    if (option != L"--enable" && option != L"--inspect") {
        Request request;
        request.command = option == L"--disable" ? Command::Disable
                          : option == L"--tree"  ? Command::Dump
                                                 : Command::Status;
        HRESULT cleanup = S_OK;
        if (request.command == Command::Disable) {
            Handle event(OpenEventW(EVENT_MODIFY_STATE, FALSE, SessionObjectName(L"Stop").c_str()));
            if (event) {
                SetEvent(event.Get());
                ULONGLONG deadline = GetTickCount64() + 30000;
                for (;;) {
                    Handle controller(OpenMutexW(SYNCHRONIZE, FALSE, SessionObjectName(L"App").c_str()));
                    if (!controller)
                        break;
                    controller.Reset();
                    if (GetTickCount64() >= deadline) {
                        std::wcerr << L"Controller is still restoring effects; disable did not complete.\n";
                        return 1;
                    }
                    Sleep(50);
                }
            }
            HRESULT restored = ExplorerService::Disable();
            if (FAILED(restored)) {
                cleanup = restored;
                std::wcerr << L"Cannot restore Explorer: " << ErrorText(restored) << L'\n';
            }
            restored = MenuSession::Disable();
            if (FAILED(restored)) {
                cleanup = restored;
                std::wcerr << L"Cannot restore desktop menus: " << ErrorText(restored) << L'\n';
            }
        }
        Response response;
        HRESULT result =
            processId ? Exchange(processId, request, response) : HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        auto absent = [](HRESULT hr) {
            return hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) ||
                   hr == HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND) ||
                   hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        };
        if (request.command == Command::Disable && absent(result))
            result = S_OK;
        for (DWORD host : ShellHosts()) {
            if (request.command == Command::Disable)
                WakeShellHost(host);
            Response shell;
            HRESULT hr = Exchange(host, request, shell);
            if (SUCCEEDED(hr))
                std::wcout << L"Shell " << host << L": " << (shell.enabled ? L"enabled" : L"disabled")
                           << L" | errors: " << shell.failures << L'\n';
            else if (!absent(hr)) {
                if (request.command == Command::Disable)
                    cleanup = hr;
                std::wcerr << L"Shell " << host << L": " << ErrorText(hr) << L'\n';
            }
        }
        if (FAILED(result)) {
            std::wcerr << L"Module unavailable: " << ErrorText(result);
            return 1;
        }
        PrintStatus(response);
        std::wcout << L"Explorer glass service: " << (ExplorerService::IsRunning() ? L"running" : L"stopped")
                   << L'\n';
        if (request.command == Command::Dump) {
            std::wcout << L"Tree files: %LOCALAPPDATA%\\GlassDockbar\\tree-" << processId << L"-*.json\n";
        }
        return FAILED(cleanup) ? 1 : 0;
    }
    Handle instance(CreateMutexW(nullptr, FALSE, SessionObjectName(L"App").c_str()));
    if (!instance || GetLastError() == ERROR_ALREADY_EXISTS) {
        std::wcerr << L"GlassDockbar is already running. Stop it with --disable before restarting.\n";
        return 1;
    }
    Handle stopped(CreateEventW(nullptr, TRUE, FALSE, SessionObjectName(L"Stop").c_str()));
    if (!stopped) {
        return 1;
    }
    ResetEvent(stopped.Get());
    stopEvent = stopped.Get();
    SetConsoleCtrlHandler(OnConsoleControl, TRUE);
    auto directory = ExecutableDirectory();
    auto settings = LoadSettings(directory / L"GlassDockbar.ini");
    ExplorerService explorerService;
    if (option == L"--enable" && settings.explorerGlass) {
        HRESULT hr = explorerService.Start(directory / L"GlassExplorer.Hook.dll", settings.glass);
        if (FAILED(hr)) {
            std::wcerr << L"Cannot enable Explorer glass: " << ErrorText(hr) << L'\n';
            return 1;
        }
    }
    window::DesktopLayout desktop;
    MenuSession menus;
    Request request;
    request.command = option == L"--inspect" ? Command::Observe : Command::Enable;
    request.settings = settings.dock;
    request.glass = settings.glass;
    ShellMonitor shell;
    HRESULT shellResult = shell.Start(directory / L"GlassDockbar.Hook.dll", request);
    if (FAILED(shellResult))
        std::wcerr << L"Cannot monitor shell panels: " << ErrorText(shellResult) << L'\n';
    std::wcout << L"GlassDockbar starting. Ctrl+C or --disable restores the taskbar.\n";
    while (WaitForSingleObject(stopped.Get(), 0) != WAIT_OBJECT_0) {
        processId = FindExplorer();
        if (!processId) {
            WaitForSingleObject(stopped.Get(), 500);
            continue;
        }
        auto explorer = OpenExplorer(processId);
        HRESULT result = explorer ? S_OK : HRESULT_FROM_WIN32(GetLastError());
        Response response;
        if (explorer) {
            ULONGLONG deadline = GetTickCount64() + 15000;
            do {
                result = EnsureModule(processId, directory / L"GlassDockbar.Hook.dll", stopped.Get());
                if (SUCCEEDED(result)) {
                    result = Exchange(processId, request, response);
                }
                if (!Pending(result)) {
                    break;
                }
                if (WaitForSingleObject(stopped.Get(), 500) == WAIT_OBJECT_0) {
                    result = HRESULT_FROM_WIN32(ERROR_CANCELLED);
                    break;
                }
            } while (GetTickCount64() < deadline);
        }
        if (FAILED(result)) {
            if (WaitForSingleObject(stopped.Get(), 0) == WAIT_OBJECT_0)
                break;
            if (Pending(result) || FindExplorer() != processId) {
                std::wcout << L"Taskbar not ready; retrying: " << ErrorText(result) << L'\n' << std::flush;
                if (WaitForSingleObject(stopped.Get(), 1000) == WAIT_OBJECT_0)
                    break;
                continue;
            }
            std::wcerr << L"Cannot enable Dock: " << ErrorText(result) << L'\n';
            if (result == HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH))
                std::wcerr
                    << L"The host has a different DLL build loaded. Restart that host before updating.\n";
            Request disable;
            disable.command = Command::Disable;
            Response restored;
            Exchange(processId, disable, restored);
            return 1;
        }
        if (request.command == Command::Enable) {
            if (settings.contextMenuGlass) {
                HRESULT hr = menus.Start(processId, directory / L"GlassMenu.Hook.dll", settings.glass);
                if (FAILED(hr))
                    std::wcerr << L"Cannot enable desktop menu glass: " << ErrorText(hr) << L'\n';
            }
            result = desktop.Start(settings.desktop);
            if (FAILED(result)) {
                std::wcerr << L"Cannot configure maximized windows: " << ErrorText(result) << L'\n';
                Request disable;
                disable.command = Command::Disable;
                Exchange(processId, disable, response);
                return 1;
            }
        }
        PrintStatus(response);
        std::wcout << L"Ready.\n" << std::flush;
        HANDLE events[]{stopped.Get(), explorer.Get()};
        DWORD wait = WaitForMultipleObjects(2, events, FALSE, INFINITE);
        menus.Stop();
        result = desktop.Stop();
        if (FAILED(result))
            std::wcerr << L"Desktop restore failed: " << ErrorText(result) << L'\n';
        if (wait != WAIT_OBJECT_0 + 1) {
            break;
        }
        std::wcout << L"Explorer exited; waiting for its taskbar to return.\n";
        WaitForSingleObject(stopped.Get(), 500);
    }
    Request disable;
    disable.command = Command::Disable;
    explorerService.Stop();
    Response response;
    processId = FindExplorer();
    HRESULT result = processId ? Exchange(processId, disable, response) : S_OK;
    shell.Stop();
    SetConsoleCtrlHandler(OnConsoleControl, FALSE);
    if (FAILED(result)) {
        std::wcerr << L"Restore failed: " << ErrorText(result) << L'\n';
        return 1;
    }
    std::wcout << L"Taskbar restored.\n";
    return 0;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    bool gui = argc == 1 || (argc == 2 && std::wstring_view(argv[1]) == L"--gui");
    if (!gui) {
        auto missing = [](DWORD kind) {
            HANDLE value = GetStdHandle(kind);
            return !value || value == INVALID_HANDLE_VALUE;
        };
        bool output = missing(STD_OUTPUT_HANDLE), errors = missing(STD_ERROR_HANDLE);
        if ((output || errors) && AttachConsole(ATTACH_PARENT_PROCESS)) {
            if (output)
                std::freopen("CONOUT$", "w", stdout);
            if (errors)
                std::freopen("CONOUT$", "w", stderr);
        }
    }
    HRESULT apartment = CoInitializeEx(nullptr, gui ? COINIT_APARTMENTTHREADED : COINIT_MULTITHREADED);
    if (FAILED(apartment)) {
        return 1;
    }
    int result = 1;
    try {
        result = gui ? glass::gui::RunSettingsWindow() : Run(argc, argv);
    } catch (const std::exception& error) {
        if (gui)
            MessageBoxA(nullptr, error.what(), "GlassDockbar", MB_OK | MB_ICONERROR);
        else
            std::cerr << error.what() << '\n';
    }
    CoUninitialize();
    return result;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int count = 0;
    auto arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!arguments)
        return 1;
    int result = wmain(count, arguments);
    LocalFree(arguments);
    return result;
}
