#include "CaptureService.h"
#include "CaptureChannel.h"
#include "DesktopBackdrop.h"
#include "SceneEvent.h"
#include "utils/Handle.h"
#include "utils/Logging.h"
#include <algorithm>
#include <atomic>
#include <d3d11_4.h>
#include <dxgi1_2.h>
#include <roapi.h>
#include <sddl.h>
#include <thread>

namespace glass::material::win32 {
using namespace d3d11;
namespace {

struct SceneEvents {
    HANDLE wake = nullptr;
    bool dirty = true;
};
thread_local SceneEvents* currentScene = nullptr;

void CALLBACK SceneChanged(HWINEVENTHOOK, DWORD event, HWND window, LONG object, LONG child, DWORD, DWORD) {
    if (currentScene && currentScene->wake && ChangesScene(event, window, object, child)) {
        currentScene->dirty = true;
        SetEvent(currentScene->wake);
    }
}

struct SharedFrame {
    HANDLE process = nullptr;
    HANDLE remote = nullptr;
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<IDXGIKeyedMutex> mutex;

    ~SharedFrame() {
        Reset();
    }
    void Reset() {
        if (remote) {
            HANDLE local = nullptr;
            if (DuplicateHandle(process, remote, GetCurrentProcess(), &local, 0, FALSE,
                                DUPLICATE_CLOSE_SOURCE))
                CloseHandle(local);
            remote = nullptr;
        }
        mutex.Reset();
        texture.Reset();
    }

    HRESULT Copy(ID3D11Device* device, ID3D11DeviceContext* context, const BackdropFrame& frame,
                 CaptureResponse& response) {
        ComPtr<ID3D11Resource> source;
        frame.view->GetResource(source.GetAddressOf());
        ComPtr<ID3D11Texture2D> sourceTexture;
        HRESULT hr = source.As(&sourceTexture);
        if (FAILED(hr))
            return hr;
        D3D11_TEXTURE2D_DESC desc{}, previous{};
        sourceTexture->GetDesc(&desc);
        if (texture)
            texture->GetDesc(&previous);
        if (!texture || previous.Width != desc.Width || previous.Height != desc.Height) {
            Reset();
            desc.MiscFlags = D3D11_RESOURCE_MISC_SHARED_NTHANDLE | D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX;
            hr = device->CreateTexture2D(&desc, nullptr, texture.GetAddressOf());
            ComPtr<IDXGIResource1> resource;
            HANDLE handle = nullptr;
            if (SUCCEEDED(hr))
                hr = texture.As(&resource);
            if (SUCCEEDED(hr))
                hr = resource->CreateSharedHandle(
                    nullptr, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, nullptr, &handle);
            Handle shared(handle);
            if (SUCCEEDED(hr) && !DuplicateHandle(GetCurrentProcess(), shared.Get(), process, &remote, 0,
                                                  FALSE, DUPLICATE_SAME_ACCESS))
                hr = HRESULT_FROM_WIN32(GetLastError());
            if (SUCCEEDED(hr))
                hr = texture.As(&mutex);
            if (FAILED(hr))
                return hr;
            response.texture = reinterpret_cast<UINT_PTR>(remote);
        }
        hr = mutex->AcquireSync(0, 1000);
        if (hr != S_OK)
            return FAILED(hr) ? hr : HRESULT_FROM_WIN32(ERROR_TIMEOUT);
        context->CopyResource(texture.Get(), source.Get());
        context->Flush();
        return mutex->ReleaseSync(1);
    }
};

HRESULT CreateDevice(LUID luid, ID3D11Device** device, ID3D11DeviceContext** context) {
    ComPtr<IDXGIFactory1> factory;
    HRESULT hr = CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()));
    if (FAILED(hr))
        return hr;
    for (UINT i = 0;; ++i) {
        ComPtr<IDXGIAdapter1> adapter;
        hr = factory->EnumAdapters1(i, adapter.GetAddressOf());
        if (FAILED(hr))
            return hr;
        DXGI_ADAPTER_DESC1 desc{};
        hr = adapter->GetDesc1(&desc);
        if (SUCCEEDED(hr) && desc.AdapterLuid.HighPart == luid.HighPart &&
            desc.AdapterLuid.LowPart == luid.LowPart) {
            hr = D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr,
                                   D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, device,
                                   nullptr, context);
            ComPtr<ID3D11Multithread> protection;
            if (SUCCEEDED(hr))
                hr = (*context)->QueryInterface(IID_PPV_ARGS(protection.GetAddressOf()));
            if (SUCCEEDED(hr))
                protection->SetMultithreadProtected(TRUE);
            return hr;
        }
    }
}

void Serve(HANDLE pipe, HANDLE process, DWORD processId, HANDLE stop) {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    DesktopBackdrop backdrop;
    SharedFrame shared;
    shared.process = process;
    Handle wake;
    SceneEvents scene;
    currentScene = &scene;
    HWINEVENTHOOK objects = SetWinEventHook(EVENT_OBJECT_CREATE, EVENT_OBJECT_UNCLOAKED, nullptr,
                                            SceneChanged, 0, 0, WINEVENT_OUTOFCONTEXT);
    HWINEVENTHOOK foreground = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                                               SceneChanged, 0, 0, WINEVENT_OUTOFCONTEXT);
    struct Hooks {
        HWINEVENTHOOK objects, foreground;
        ~Hooks() {
            if (objects)
                UnhookWinEvent(objects);
            if (foreground)
                UnhookWinEvent(foreground);
            currentScene = nullptr;
        }
    } hooks{objects, foreground};
    HRESULT ready = objects && foreground ? RequestBorderlessCapture(stop) : E_FAIL;
    while (WaitForSingleObject(stop, 0) != WAIT_OBJECT_0) {
        CaptureRequest request;
        if (FAILED(CaptureTransfer(pipe, &request, sizeof(request), false, stop, INFINITE)))
            break;
        CaptureResponse response;
        if (request.version != 1 || request.command > CaptureCommand::Suspend)
            break;
        if (request.command == CaptureCommand::Suspend) {
            backdrop.Suspend();
            shared.Reset();
            scene.dirty = true;
        } else {
            HWND host = reinterpret_cast<HWND>(request.window);
            DWORD owner = 0;
            GetWindowThreadProcessId(host, &owner);
            const auto& r = request.region;
            bool valid = owner == processId && r.right > r.left && r.bottom > r.top &&
                         r.right - static_cast<long long>(r.left) <= 16384 &&
                         r.bottom - static_cast<long long>(r.top) <= 16384;
            response.result = valid ? ready : E_INVALIDARG;
            if (SUCCEEDED(response.result) && !device) {
                response.result =
                    CreateDevice(request.adapter, device.GetAddressOf(), context.GetAddressOf());
                if (SUCCEEDED(response.result))
                    response.result = backdrop.Initialize(device.Get());
                HANDLE event = nullptr;
                if (SUCCEEDED(response.result) &&
                    !DuplicateHandle(process, reinterpret_cast<HANDLE>(request.wake), GetCurrentProcess(),
                                     &event, EVENT_MODIFY_STATE, FALSE, 0))
                    response.result = HRESULT_FROM_WIN32(GetLastError());
                wake.Reset(event);
                scene.wake = wake.Get();
                ready = response.result;
            }
            bool fresh = false;
            if (SUCCEEDED(response.result))
                response.result = backdrop.Update(host, r, wake.Get(), fresh,
                                                  request.sceneChanged || std::exchange(scene.dirty, false),
                                                  request.matchDisplayRate);
            response.captures = backdrop.CaptureCount();
            response.allocations = backdrop.Allocations();
            if (response.result == S_OK) {
                auto frame = backdrop.Frame();
                response.updated = fresh || !shared.texture;
                response.revision = frame.revision;
                response.originX = frame.originX;
                response.originY = frame.originY;
                if (response.updated)
                    response.result = shared.Copy(device.Get(), context.Get(), frame, response);
            }
        }
        if (FAILED(CaptureTransfer(pipe, &response, sizeof(response), true, stop)))
            break;
    }
}

}

struct CaptureService::State {
    struct Client {
        std::shared_ptr<std::atomic<bool>> done;
        std::thread thread;
    };
    DWORD processId = 0;
    std::wstring name;
    Handle process;
    Handle stop{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    PSECURITY_DESCRIPTOR security = nullptr;
    std::thread listener;
    std::vector<Client> clients;

    ~State() {
        SetEvent(stop.Get());
        if (listener.joinable())
            listener.join();
        for (auto& client : clients)
            if (client.thread.joinable())
                client.thread.join();
        LocalFree(security);
    }

    Handle NewPipe() {
        SECURITY_ATTRIBUTES attributes{sizeof(attributes), security, FALSE};
        return Handle(
            CreateNamedPipeW(name.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
                             PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 8,
                             4096, 4096, 0, &attributes));
    }

    void Listen(Handle pipe) {
        while (pipe && WaitForSingleObject(stop.Get(), 0) != WAIT_OBJECT_0) {
            Handle event(CreateEventW(nullptr, TRUE, FALSE, nullptr));
            OVERLAPPED operation{};
            operation.hEvent = event.Get();
            BOOL connected = ConnectNamedPipe(pipe.Get(), &operation);
            DWORD error = connected ? ERROR_SUCCESS : GetLastError();
            if (error == ERROR_IO_PENDING) {
                HANDLE events[]{stop.Get(), event.Get(), process.Get()};
                if (WaitForMultipleObjects(3, events, FALSE, INFINITE) != WAIT_OBJECT_0 + 1) {
                    CancelIoEx(pipe.Get(), &operation);
                    DWORD count = 0;
                    GetOverlappedResult(pipe.Get(), &operation, &count, TRUE);
                    break;
                }
                DWORD count = 0;
                connected = GetOverlappedResult(pipe.Get(), &operation, &count, FALSE);
            } else
                connected = connected || error == ERROR_PIPE_CONNECTED;
            ULONG clientId = 0;
            std::erase_if(clients, [](auto& client) {
                if (!client.done->load())
                    return false;
                client.thread.join();
                return true;
            });
            if (connected && GetNamedPipeClientProcessId(pipe.Get(), &clientId) && clientId == processId &&
                clients.size() < 8) {
                auto done = std::make_shared<std::atomic<bool>>(false);
                clients.push_back({done, std::thread([this, done, channel = std::move(pipe)] {
                                       HRESULT apartment = RoInitialize(RO_INIT_MULTITHREADED);
                                       if (SUCCEEDED(apartment)) {
                                           SetThreadDpiAwarenessContext(
                                               DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
                                           try {
                                               Serve(channel.Get(), process.Get(), processId, stop.Get());
                                           } catch (...) {
                                               Log(L"Background capture client failed", E_FAIL);
                                           }
                                           RoUninitialize();
                                       }
                                       *done = true;
                                   })});
            }
            pipe = NewPipe();
        }
    }
};

CaptureService::CaptureService() = default;
CaptureService::~CaptureService() {
    Stop();
}

HRESULT CaptureService::Start(DWORD processId, const std::wstring& container) {
    Stop();
    auto state = std::make_unique<State>();
    state->processId = processId;
    state->process.Reset(OpenProcess(PROCESS_DUP_HANDLE | SYNCHRONIZE, FALSE, processId));
    if (!state->process || !state->stop)
        return HRESULT_FROM_WIN32(GetLastError());
    state->name = CapturePipe(processId, container);
    std::wstring descriptor = L"D:P(A;;GA;;;SY)(A;;GA;;;OW)";
    if (!container.empty())
        descriptor += L"(A;;GRGW;;;" + container + L")S:(ML;;NW;;;LW)";
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(descriptor.c_str(), SDDL_REVISION_1,
                                                              &state->security, nullptr))
        return HRESULT_FROM_WIN32(GetLastError());
    auto pipe = state->NewPipe();
    if (!pipe)
        return HRESULT_FROM_WIN32(GetLastError());
    state->listener = std::thread([self = state.get(), pipe = std::move(pipe)]() mutable {
        try {
            self->Listen(std::move(pipe));
        } catch (...) {
            Log(L"Background capture listener failed", E_FAIL);
        }
    });
    m_state = std::move(state);
    return S_OK;
}

void CaptureService::Stop() {
    m_state.reset();
}

}
