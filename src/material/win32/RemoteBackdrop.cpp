#include "RemoteBackdrop.h"
#include <d3d11_1.h>
#include <dxgi1_2.h>

namespace glass::material::win32 {
using namespace d3d11;

HRESULT RemoteBackdrop::Initialize(ID3D11Device* device, HANDLE stop) {
    m_device = device;
    device->GetImmediateContext(m_context.GetAddressOf());
    m_stop = stop;
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IDXGIAdapter> adapter;
    DXGI_ADAPTER_DESC description{};
    HRESULT hr = m_device.As(&dxgi);
    if (SUCCEEDED(hr))
        hr = dxgi->GetAdapter(adapter.GetAddressOf());
    if (SUCCEEDED(hr))
        hr = adapter->GetDesc(&description);
    if (FAILED(hr))
        return hr;
    m_adapter = description.AdapterLuid;
    return S_OK;
}

HRESULT RemoteBackdrop::Connect() {
    auto pipe = CapturePipe(GetCurrentProcessId());
    auto deadline = GetTickCount64() + 2000;
    do {
        if (m_stop && WaitForSingleObject(m_stop, 0) == WAIT_OBJECT_0)
            return HRESULT_FROM_WIN32(ERROR_CANCELLED);
        m_pipe.Reset(CreateFileW(pipe.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                                 FILE_FLAG_OVERLAPPED, nullptr));
        if (m_pipe)
            return S_OK;
        DWORD error = GetLastError();
        if (error != ERROR_PIPE_BUSY)
            return HRESULT_FROM_WIN32(error);
        WaitNamedPipeW(pipe.c_str(), 50);
    } while (GetTickCount64() < deadline);
    return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
}

HRESULT RemoteBackdrop::Exchange(CaptureRequest request) {
    HRESULT hr = CaptureTransfer(m_pipe.Get(), &request, sizeof(request), true, m_stop);
    if (SUCCEEDED(hr))
        hr = CaptureTransfer(m_pipe.Get(), &m_state, sizeof(m_state), false, m_stop);
    return FAILED(hr) ? hr : m_state.result;
}

HRESULT RemoteBackdrop::Update(HWND host, const RECT& region, HANDLE wake, bool& updated, bool sceneChanged,
                               bool matchDisplayRate) {
    updated = false;
    CaptureRequest request;
    request.command = CaptureCommand::Update;
    request.window = reinterpret_cast<UINT_PTR>(host);
    request.wake = reinterpret_cast<UINT_PTR>(wake);
    request.region = region;
    request.sceneChanged = sceneChanged;
    request.matchDisplayRate = matchDisplayRate;
    request.adapter = m_adapter;
    HRESULT hr = m_pipe ? S_OK : Connect();
    if (FAILED(hr))
        return hr;
    hr = Exchange(request);
    if (hr == S_OK && m_state.updated)
        hr = ReadFrame();
    if (FAILED(hr))
        Disconnect();
    updated = hr == S_OK && m_state.updated;
    return hr;
}

HRESULT RemoteBackdrop::ReadFrame() {
    HRESULT hr = S_OK;
    if (m_state.texture) {
        // The service owns this duplicated handle until the next allocation or disconnect.
        auto handle = reinterpret_cast<HANDLE>(m_state.texture);
        ComPtr<ID3D11Device1> device;
        hr = m_device.As(&device);
        m_shared.Reset();
        if (SUCCEEDED(hr))
            hr = device->OpenSharedResource1(handle, IID_PPV_ARGS(m_shared.GetAddressOf()));
        if (FAILED(hr))
            return hr;
    }
    if (!m_shared)
        return E_UNEXPECTED;
    D3D11_TEXTURE2D_DESC desc{};
    m_shared->GetDesc(&desc);
    hr = m_frame.Resize(m_device.Get(), desc.Width, desc.Height);
    ComPtr<IDXGIKeyedMutex> mutex;
    if (SUCCEEDED(hr))
        hr = m_shared.As(&mutex);
    if (SUCCEEDED(hr))
        hr = mutex->AcquireSync(1, 1000);
    if (hr != S_OK)
        return FAILED(hr) ? hr
                          : HRESULT_FROM_WIN32(hr == WAIT_TIMEOUT ? ERROR_TIMEOUT : ERROR_ABANDONED_WAIT_0);
    m_context->CopyResource(m_frame.Resource(), m_shared.Get());
    m_context->Flush();
    return mutex->ReleaseSync(0);
}

void RemoteBackdrop::Disconnect() {
    m_pipe.Reset();
    m_shared.Reset();
    m_frame = {};
    m_state = {};
}

void RemoteBackdrop::Suspend() {
    CaptureRequest request;
    request.command = CaptureCommand::Suspend;
    if (m_pipe && FAILED(Exchange(request)))
        m_pipe.Reset();
    m_state = {};
    m_shared.Reset();
    m_frame = {};
}

}
