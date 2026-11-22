#include "material/win32/CaptureService.h"
#include "material/win32/RemoteBackdrop.h"
#include "material/win32/SharedFrame.h"
#include <chrono>
#include <cstdio>
#include <future>
#include <stdexcept>
#include <vector>

using namespace glass;
using namespace glass::material::win32;
using namespace glass::material::d3d11;
using namespace std::chrono_literals;

namespace {
void Require(bool condition, const char* what) {
    if (!condition)
        throw std::runtime_error(what);
}

Handle Server() {
    Handle pipe(CreateNamedPipeW(CapturePipe(GetCurrentProcessId()).c_str(),
                                 PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED, PIPE_TYPE_BYTE, 4, 4096, 4096, 0,
                                 nullptr));
    Require(bool(pipe), "create fixture pipe");
    return pipe;
}

void Accept(HANDLE pipe) {
    Handle event(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    OVERLAPPED op{};
    op.hEvent = event.Get();
    if (ConnectNamedPipe(pipe, &op))
        return;
    DWORD error = GetLastError();
    if (error == ERROR_PIPE_CONNECTED)
        return;
    Require(error == ERROR_IO_PENDING, "accept fixture connection");
    DWORD bytes;
    if (WaitForSingleObject(event.Get(), 5000) != WAIT_OBJECT_0) {
        CancelIoEx(pipe, &op);
        GetOverlappedResult(pipe, &op, &bytes, TRUE);
        throw std::runtime_error("retry did not reconnect");
    }
    Require(GetOverlappedResult(pipe, &op, &bytes, FALSE), "complete fixture connection");
}

auto Reply(CaptureResponse response, bool late = false) {
    return std::async(std::launch::async, [pipe = Server(), response, late]() mutable {
        Accept(pipe.Get());
        CaptureRequest request;
        Require(CaptureTransfer(pipe.Get(), &request, sizeof(request), false, nullptr) == S_OK,
                "read update request");
        if (late)
            Sleep(2300);
        return CaptureTransfer(pipe.Get(), &response, sizeof(response), true, nullptr);
    });
}

void FrameRetry(ID3D11Device* device, ID3D11DeviceContext* context) {
    Texture source;
    Require(source.Resize(device, 16, 16) == S_OK, "create source texture");
    BackdropFrame frame{source.View(), 2, 16, 32};
    SharedFrame shared;
    CaptureResponse good;
    Handle restricted(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, GetCurrentProcessId()));
    Require(restricted &&
                shared.Copy(restricted.Get(), device, context, frame, good.texture) == E_ACCESSDENIED &&
                !good.texture && !shared.Ready(),
            "partial allocation must roll back on duplicate failure");
    Require(shared.Copy(GetCurrentProcess(), device, context, frame, good.texture) == S_OK && good.texture,
            "same-size allocation must retry");
    good.updated = TRUE;
    good.revision = frame.revision;
    good.originX = frame.originX;
    good.originY = frame.originY;
    RemoteBackdrop client;
    Require(client.Initialize(device, nullptr) == S_OK, "initialize remote backdrop");
    bool updated = true;
    auto update = [&] { return client.Update(nullptr, RECT{0, 0, 16, 16}, nullptr, updated, true, false); };
    CaptureResponse stale;
    stale.revision = 1;
    auto first = Reply(stale, true);
    Require(update() == HRESULT_FROM_WIN32(ERROR_TIMEOUT) && !updated && !client.Frame().view,
            "discard timed-out request");
    CaptureResponse invalid;
    invalid.revision = 99;
    invalid.updated = TRUE;
    invalid.texture = reinterpret_cast<UINT_PTR>(INVALID_HANDLE_VALUE);
    auto broken = Reply(invalid);
    Require(FAILED(update()) && !updated && !client.Frame().view && client.Frame().revision == 0,
            "unusable shared handle invalidates its channel");
    Require(broken.get() == S_OK, "deliver unusable texture");
    auto second = Reply(good);
    Require(update() == S_OK && updated && client.Frame().view && client.Frame().revision == 2 &&
                client.Frame().originY == 32,
            "retry must consume revision 2 on a fresh connection");
    Require(second.get() == S_OK && FAILED(first.get()), "late response cannot reach the new channel");
    client.Suspend();

    Require(shared.Copy(GetCurrentProcess(), device, context, frame, good.texture) == S_OK && !good.texture,
            "consumer returned the keyed mutex");
    Require(shared.Copy(GetCurrentProcess(), device, context, frame, good.texture) ==
                    HRESULT_FROM_WIN32(ERROR_TIMEOUT) &&
                !shared.Ready(),
            "unconsumed frame times out and invalidates the allocation");
    Require(shared.Copy(GetCurrentProcess(), device, context, frame, good.texture) == S_OK && good.texture,
            "retry publishes a fresh handle after mutex timeout");
}

Handle Client() {
    auto name = CapturePipe(GetCurrentProcessId());
    auto deadline = GetTickCount64() + 3000;
    do {
        Handle pipe(CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                                FILE_FLAG_OVERLAPPED, nullptr));
        if (pipe)
            return pipe;
        Sleep(5);
    } while (GetTickCount64() < deadline);
    throw std::runtime_error("service stopped accepting clients");
}

HRESULT Ping(HANDLE pipe) {
    CaptureRequest request;
    request.command = CaptureCommand::Suspend;
    CaptureResponse response;
    auto hr = CaptureTransfer(pipe, &request, sizeof(request), true, nullptr);
    if (SUCCEEDED(hr))
        hr = CaptureTransfer(pipe, &response, sizeof(response), false, nullptr, 5000);
    return FAILED(hr) ? hr : response.result;
}

void Capacity() {
    CaptureService service;
    Require(service.Start(GetCurrentProcessId(), {}) == S_OK, "start private service");
    std::vector<Handle> clients;
    for (unsigned i = 0; i < 8; ++i) {
        clients.push_back(Client());
        Require(Ping(clients.back().Get()) == S_OK, "occupy service slot");
    }
    for (auto& previous : clients) {
        auto next = Client();
        auto pending = std::async(std::launch::async, [&] { return Ping(next.Get()); });
        Require(pending.wait_for(60ms) == std::future_status::timeout, "ninth client must wait");
        previous.Reset();
        Require(pending.get() == S_OK, "serve queued client after a slot frees");
        previous = std::move(next);
    }
    auto waiting = Client();
    service.Stop();
    Require(FAILED(Ping(waiting.Get())), "stop cancels a queued connection");
    clients.clear();
    waiting.Reset();
    Require(service.Start(GetCurrentProcessId(), {}) == S_OK && Ping(Client().Get()) == S_OK,
            "restart after saturation");
}
}

int main() {
    try {
        ComPtr<ID3D11Device> device;
        ComPtr<ID3D11DeviceContext> context;
        Require(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr,
                                            D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION,
                                            device.GetAddressOf(), nullptr, context.GetAddressOf())),
                "create WARP device");
        FrameRetry(device.Get(), context.Get());
        Capacity();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
