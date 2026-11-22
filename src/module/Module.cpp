#include "Module.h"
#include "diag/Log.h"
#include "material/Appearance.h"
#include "module/UiSession.h"
#include "utils/FileHash.h"
#include "utils/Handle.h"
#include "utils/Pipe.h"
#include "xaml/diagnostics/DiagnosticsSession.h"
#include <atomic>
#include <optional>
#include <roapi.h>

namespace glass {
namespace {

std::atomic<bool> started{false};
FileDigest moduleDigest{};

class ActiveModule {
public:
    HRESULT Acquire() {
        if (m_mutex)
            return S_OK;
        auto name = L"Local\\GlassDockbar.Xaml.Active." + std::to_wstring(GetCurrentProcessId());
        Handle mutex(CreateMutexW(nullptr, FALSE, name.c_str()));
        if (!mutex)
            return HRESULT_FROM_WIN32(GetLastError());
        DWORD wait = WaitForSingleObject(mutex.Get(), 0);
        if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED)
            return HRESULT_FROM_WIN32(wait == WAIT_TIMEOUT ? ERROR_BUSY : GetLastError());
        m_mutex = std::move(mutex);
        return S_OK;
    }
    void Release() {
        if (m_mutex)
            ReleaseMutex(m_mutex.Get());
        m_mutex.Reset();
    }
    ~ActiveModule() {
        Release();
    }

private:
    Handle m_mutex;
};

Response ProcessRequest(DiagnosticsSession& session, ActiveModule& active, const Request& request) {
    diag::Activity activity({request.operation, request.parent});
    if (request.command == Command::Enable || request.command == Command::Observe) {
        HRESULT hr = active.Acquire();
        if (SUCCEEDED(hr)) {
            if (request.command == Command::Enable) {
                material::ConfigureGlass(request.glass);
                material::ConfigureCorners(request.corners);
            }
            hr = session.Start();
            if (FAILED(hr))
                active.Release();
        }
        if (FAILED(hr)) {
            Response response;
            response.result = hr;
            return response;
        }
    }
    Response response = UiSession::Configure(request);
    if (request.command == Command::Disable && SUCCEEDED(response.result)) {
        response.result = session.Stop();
        if (SUCCEEDED(response.result)) {
            response.result = UiSession::ClearElements();
        }
        if (SUCCEEDED(response.result)) {
            response = UiSession::Configure(Request{});
            active.Release();
        }
    }
    response.watching = session.IsActive();
    if (response.result == S_FALSE && !response.watching)
        response.result = HRESULT_FROM_WIN32(ERROR_NOT_READY);
    return response;
}

void StopSession(DiagnosticsSession& session, ActiveModule& active) {
    Request disable;
    disable.command = Command::Disable;
    ProcessRequest(session, active, disable);
}

DWORD WINAPI RunModule(void* parameter) noexcept {
    Log(L"Module worker starting");
    ComPtr<IUnknown> site;
    site.Attach(static_cast<IUnknown*>(parameter));
    HRESULT apartment = RoInitialize(RO_INIT_MULTITHREADED);
    HRESULT result = apartment;
    std::optional<DiagnosticsSession> session;
    ActiveModule active;
    try {
        if (SUCCEEDED(result)) {
            session.emplace(site.Get());
            auto pipe = CreateControlPipe(GetCurrentProcessId());
            if (!pipe) {
                result = HRESULT_FROM_WIN32(GetLastError());
            }
            while (pipe) {
                Handle event(CreateEventW(nullptr, TRUE, FALSE, nullptr));
                if (!event) {
                    result = HRESULT_FROM_WIN32(GetLastError());
                    break;
                }
                OVERLAPPED operation{};
                operation.hEvent = event.Get();
                BOOL connected = ConnectNamedPipe(pipe.Get(), &operation);
                DWORD error = connected ? ERROR_SUCCESS : GetLastError();
                if (error == ERROR_IO_PENDING) {
                    DWORD count = 0;
                    connected = GetOverlappedResult(pipe.Get(), &operation, &count, TRUE);
                } else {
                    connected = connected || error == ERROR_PIPE_CONNECTED;
                }
                if (!connected) {
                    result = HRESULT_FROM_WIN32(GetLastError());
                    break;
                }
                Request request;
                Response response;
                result = Transfer(pipe.Get(), &request, sizeof(request), false);
                if (SUCCEEDED(result)) {
                    if (request.magic != ProtocolMagic || request.version != ProtocolVersion ||
                        request.command < Command::Enable || request.command > Command::Observe ||
                        (request.flags & ~EffectFlags) || !request.settings.IsValid() ||
                        !request.glass.IsValid() || !request.corners.IsValid()) {
                        response.result = E_INVALIDARG;
                    } else {
                        response = ProcessRequest(*session, active, request);
                        if (request.command == Command::Enable || request.command == Command::Disable ||
                            request.command == Command::Observe) {
                            Log(L"Control request " + std::to_wstring(static_cast<unsigned>(request.command)),
                                response.result);
                        }
                    }
                    response.moduleDigest = moduleDigest;
                    Transfer(pipe.Get(), &response, sizeof(response), true);
                }
                DisconnectNamedPipe(pipe.Get());
            }
        }
    } catch (...) {
        result = E_FAIL;
    }
    Log(L"Module control loop stopped", result);
    try {
        if (session) {
            StopSession(*session, active);
        }
    } catch (...) {
        Log(L"Module shutdown failed", E_FAIL);
    }
    session.reset();
    site.Reset();
    if (SUCCEEDED(apartment)) {
        RoUninitialize();
    }
    return 0;
}

} // namespace

HRESULT StartModule(IUnknown* site) {
    if (started.exchange(true)) {
        return HRESULT_FROM_WIN32(ERROR_ALREADY_INITIALIZED);
    }
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                            reinterpret_cast<LPCWSTR>(&StartModule), &module)) {
        started = false;
        return HRESULT_FROM_WIN32(GetLastError());
    }
    wchar_t path[32768]{};
    DWORD length = GetModuleFileNameW(module, path, std::size(path));
    Log(L"Reading module identity");
    HRESULT identity = length && length < std::size(path) ? HashFile(path, moduleDigest) : E_FAIL;
    if (FAILED(identity)) {
        Log(L"Cannot read module identity", identity);
        started = false;
        return identity;
    }
    Log(L"Module identity " + DigestText(moduleDigest));
    site->AddRef();
    Handle thread(CreateThread(nullptr, 0, RunModule, site, 0, nullptr));
    if (!thread) {
        site->Release();
        started = false;
        return HRESULT_FROM_WIN32(GetLastError());
    }
    return S_OK;
}

} // namespace glass
