#include "ExplorerService.h"
#include "ExplorerMonitor.h"
#include "ModuleFile.h"
#include "diag/Log.h"
#include <ExplorerProtocol.h>
#include <bit>

namespace glass {
namespace {

std::wstring StopName() {
    DWORD session = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &session);
    return L"Local\\GlassDockbar.Explorer.Stop." + std::to_wstring(session);
}

HRESULT Restore() {
    HRESULT status = S_OK;
    for (HWND window : ExplorerWindows()) {
        if (!GetPropW(window, explorer::WindowProperty))
            continue;
        DWORD_PTR result = 0;
        if (!SendMessageTimeoutW(window, explorer::ControlMessage(), explorer::Disable, 0,
                                 SMTO_ABORTIFHUNG | SMTO_BLOCK, 10000, &result))
            status = HRESULT_FROM_WIN32(ERROR_TIMEOUT);
        else if (FAILED(static_cast<HRESULT>(result)))
            status = static_cast<HRESULT>(result);
    }
    return status;
}

}

ExplorerService::~ExplorerService() {
    Stop();
}

HRESULT ExplorerService::Start(const std::filesystem::path& path, const GlassSettings& glass,
                               const CornerSettings& corners) {
    if (!glass.IsValid() || !corners.IsValid())
        return E_INVALIDARG;
    Stop();
    Handle stop(CreateEventW(nullptr, TRUE, FALSE, StopName().c_str()));
    if (!stop)
        return HRESULT_FROM_WIN32(GetLastError());
    if (GetLastError() == ERROR_ALREADY_EXISTS)
        return S_FALSE;
    HRESULT restored = Restore();
    if (FAILED(restored))
        return restored;
    std::filesystem::path staged;
    HRESULT prepared = PrepareModuleFile(GetCurrentProcessId(), path, staged);
    if (FAILED(prepared)) {
        Log(L"Explorer module preparation failed: " + path.wstring(), prepared);
        return prepared;
    }
    HMODULE module = LoadLibraryW(staged.c_str());
    auto hook = module ? std::bit_cast<HOOKPROC>(GetProcAddress(module, "ExplorerHook")) : nullptr;
    if (!hook) {
        HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
        if (module)
            FreeLibrary(module);
        Log(L"Explorer module loading failed: " + staged.wstring(), hr);
        return hr;
    }
    try {
        m_thread = std::thread([this, module, hook, glass, corners, event = stop.Get()] {
            HRESULT hr = E_FAIL;
            try {
                hr = WatchExplorer(module, hook, event, glass, corners);
            } catch (...) {
                Log(L"Explorer service failed", E_FAIL);
            }
            try {
                HRESULT restored = Restore();
                if (FAILED(restored))
                    hr = restored;
            } catch (...) {
                hr = E_FAIL;
            }
            if (FAILED(hr))
                Log(L"Explorer service stopped", hr);
            m_result = hr;
            FreeLibrary(module);
            SetEvent(event);
        });
    } catch (...) {
        FreeLibrary(module);
        return E_OUTOFMEMORY;
    }
    m_stop = std::move(stop);
    return S_OK;
}

void ExplorerService::RequestStop() {
    if (m_stop)
        SetEvent(m_stop.Get());
}

void ExplorerService::Wait() {
    if (m_stop)
        WaitForSingleObject(m_stop.Get(), INFINITE);
}

HRESULT ExplorerService::Stop() {
    RequestStop();
    if (m_thread.joinable())
        m_thread.join();
    m_stop.Reset();
    return std::exchange(m_result, S_OK);
}

HRESULT ExplorerService::Disable() {
    Handle event(OpenEventW(EVENT_MODIFY_STATE, FALSE, StopName().c_str()));
    if (event)
        SetEvent(event.Get());
    return Restore();
}

bool ExplorerService::IsRunning() {
    Handle event(OpenEventW(SYNCHRONIZE, FALSE, StopName().c_str()));
    return event && WaitForSingleObject(event.Get(), 0) == WAIT_TIMEOUT;
}

}
