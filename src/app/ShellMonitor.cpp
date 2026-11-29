#include "ShellMonitor.h"
#include "ModuleLoader.h"
#include "ShellHosts.h"
#include "ShellLifecycle.h"
#include "diag/Log.h"
#include "diag/Span.h"
#include "material/win32/CaptureService.h"
#include "utils/AppContainer.h"
#include "utils/Pipe.h"
#include <algorithm>
#include <objbase.h>

namespace glass {
namespace {
constexpr UINT ScanMessage = WM_APP + 0x235;

void CALLBACK HostEvent(HWINEVENTHOOK, DWORD, HWND window, LONG object, LONG child, DWORD, DWORD) {
    if (!window || object != OBJID_WINDOW || child != CHILDID_SELF)
        return;
    wchar_t type[64]{};
    GetClassNameW(window, type, std::size(type));
    if (!wcscmp(type, L"ControlCenterWindow") || !wcscmp(type, L"Windows.UI.Core.CoreWindow"))
        PostThreadMessageW(GetCurrentThreadId(), ScanMessage, 0, 0);
}

HRESULT Watch(const std::filesystem::path& module, const Request& request, HANDLE stop) {
    struct Host {
        DWORD id;
        Handle process;
        bool attached = false;
        unsigned attempts = 0;
        ULONGLONG retry = 0;
        std::unique_ptr<material::win32::CaptureService> capture;
    };
    std::vector<Host> hosts;
    MSG message{};
    PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE);
    HWINEVENTHOOK hook = SetWinEventHook(EVENT_OBJECT_CREATE, EVENT_OBJECT_SHOW, nullptr, HostEvent, 0, 0,
                                         WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    bool scan = true;
    bool activated = false;
    while (WaitForSingleObject(stop, 0) != WAIT_OBJECT_0) {
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == ScanMessage) {
                scan = true;
                activated = true;
            } else {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        }
        std::erase_if(hosts, [&](auto& host) {
            if (WaitForSingleObject(host.process.Get(), 0) != WAIT_OBJECT_0)
                return false;
            DWORD code = 0;
            GetExitCodeProcess(host.process.Get(), &code);
            diag::Write(diag::Level::Info, "shell", "host.exit", diag::Code::Exit(code),
                        L"target_pid=" + std::to_wstring(host.id));
            scan = true;
            return true;
        });
        if (scan) {
            for (auto& host : hosts) {
                if (activated && !host.attached && host.attempts >= 5)
                    host.attempts = 0;
            }
            for (DWORD id : ShellHosts()) {
                if (std::none_of(hosts.begin(), hosts.end(), [id](auto& host) { return host.id == id; })) {
                    Handle process(OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id));
                    if (process)
                        hosts.push_back({id, std::move(process), false, 0, 0, nullptr});
                }
            }
            scan = false;
            activated = false;
        }
        DWORD timeout = 3000;
        std::vector<HANDLE> events{stop};
        for (auto& host : hosts) {
            if (!host.attached && host.attempts < 5) {
                ULONGLONG now = GetTickCount64();
                if (now >= host.retry) {
                    if (!host.attempts)
                        WakeShellHost(host.id);
                    HRESULT hr = S_OK;
                    if (!host.capture) {
                        std::wstring container;
                        hr = AppContainerSid(host.id, container);
                        if (hr == S_OK) {
                            auto capture = std::make_unique<material::win32::CaptureService>();
                            hr = capture->Start(host.id, container);
                            if (SUCCEEDED(hr))
                                host.capture = std::move(capture);
                        }
                    }
                    if (SUCCEEDED(hr))
                        hr = EnsureModule(host.id, module, stop);
                    Response response;
                    if (SUCCEEDED(hr))
                        hr = Exchange(host.id, request, response);
                    host.attached = SUCCEEDED(hr);
                    ++host.attempts;
                    host.retry = GetTickCount64() + 2000;
                    if (host.attached || host.attempts == 5)
                        Log(L"Shell host " + std::to_wstring(host.id) +
                                (hr == S_FALSE ? L" watching for panel elements" : L""),
                            hr);
                }
                if (!host.attached && host.attempts < 5)
                    timeout = std::min(timeout, static_cast<DWORD>(2000));
            }
            events.push_back(host.process.Get());
        }
        DWORD wait = MsgWaitForMultipleObjectsEx(static_cast<DWORD>(events.size()), events.data(), timeout,
                                                 QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (wait == WAIT_FAILED)
            break;
        if (!hook || wait == WAIT_TIMEOUT)
            scan = true;
    }
    if (hook)
        UnhookWinEvent(hook);
    Request disable;
    disable.command = Command::Disable;
    HRESULT restored = S_OK;
    for (auto& host : hosts) {
        if (host.attached && WaitForSingleObject(host.process.Get(), 0) != WAIT_OBJECT_0) {
            WakeShellHost(host.id);
            Response response;
            HRESULT hr = Exchange(host.id, disable, response);
            if (FAILED(hr)) {
                Log(L"Cannot restore shell panels", hr);
                if (SUCCEEDED(restored))
                    restored = hr;
            }
        }
    }
    return restored;
}
} // namespace

ShellMonitor::~ShellMonitor() {
    Stop();
}

HRESULT ShellMonitor::Start(const std::filesystem::path& module, const Request& request) {
    Stop();
    m_stop.Reset(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    if (!m_stop)
        return HRESULT_FROM_WIN32(GetLastError());
    m_result = S_OK;
    m_thread = std::thread([this, module, request, stop = m_stop.Get()] {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        m_result = hr;
        if (SUCCEEDED(hr)) {
            try {
                m_result = Watch(module, request, stop);
            } catch (...) {
                m_result = E_FAIL;
                Log(L"Shell monitor failed", E_FAIL);
            }
            CoUninitialize();
        }
    });
    return S_OK;
}

HRESULT ShellMonitor::Stop() {
    diag::Span shutdown("shell", "monitor.stop");
    if (m_stop)
        SetEvent(m_stop.Get());
    if (m_thread.joinable())
        m_thread.join();
    m_stop.Reset();
    return shutdown.End(std::exchange(m_result, S_OK));
}

} // namespace glass
