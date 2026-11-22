#include "SharedFrame.h"
#include "utils/Handle.h"

namespace glass::material::win32 {
using namespace d3d11;

SharedFrame::~SharedFrame() {
    Reset();
}

void SharedFrame::Reset() {
    if (m_remote) {
        HANDLE local = nullptr;
        if (DuplicateHandle(m_process, m_remote, GetCurrentProcess(), &local, 0, FALSE,
                            DUPLICATE_CLOSE_SOURCE))
            CloseHandle(local);
        m_remote = nullptr;
        m_process = nullptr;
    }
    m_texture.Reset();
    m_mutex.Reset();
}

HRESULT SharedFrame::Allocate(HANDLE process, ID3D11Device* device, D3D11_TEXTURE2D_DESC desc) {
    desc.MiscFlags = D3D11_RESOURCE_MISC_SHARED_NTHANDLE | D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX;
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<IDXGIKeyedMutex> mutex;
    ComPtr<IDXGIResource1> resource;
    HRESULT hr = device->CreateTexture2D(&desc, nullptr, texture.GetAddressOf());
    if (SUCCEEDED(hr))
        hr = texture.As(&mutex);
    if (SUCCEEDED(hr))
        hr = texture.As(&resource);
    HANDLE handle = nullptr;
    if (SUCCEEDED(hr))
        hr = resource->CreateSharedHandle(nullptr, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE,
                                          nullptr, &handle);
    if (FAILED(hr))
        return hr;
    Handle local(handle);
    HANDLE remote = nullptr;
    if (!DuplicateHandle(GetCurrentProcess(), handle, process, &remote, 0, FALSE, DUPLICATE_SAME_ACCESS))
        return HRESULT_FROM_WIN32(GetLastError());
    m_process = process;
    m_remote = remote;
    m_texture = std::move(texture);
    m_mutex = std::move(mutex);
    return S_OK;
}

HRESULT SharedFrame::Copy(HANDLE process, ID3D11Device* device, ID3D11DeviceContext* context,
                          const BackdropFrame& frame, std::uint64_t& handle) {
    handle = 0;
    ComPtr<ID3D11Resource> source;
    frame.view->GetResource(source.GetAddressOf());
    ComPtr<ID3D11Texture2D> texture;
    HRESULT hr = source.As(&texture);
    if (FAILED(hr))
        return hr;
    D3D11_TEXTURE2D_DESC desc{}, previous{};
    texture->GetDesc(&desc);
    if (m_texture)
        m_texture->GetDesc(&previous);
    bool allocate = !Ready() || process != m_process || previous.Width != desc.Width ||
                    previous.Height != desc.Height || previous.Format != desc.Format;
    if (allocate) {
        Reset();
        hr = Allocate(process, device, desc);
        if (FAILED(hr))
            return hr;
    }
    hr = m_mutex->AcquireSync(0, 1000);
    if (hr == S_OK) {
        context->CopyResource(m_texture.Get(), source.Get());
        context->Flush();
        hr = m_mutex->ReleaseSync(1);
    }
    if (hr != S_OK) {
        Reset();
        return FAILED(hr) ? hr
                          : HRESULT_FROM_WIN32(hr == WAIT_TIMEOUT ? ERROR_TIMEOUT : ERROR_ABANDONED_WAIT_0);
    }
    if (allocate)
        handle = reinterpret_cast<UINT_PTR>(m_remote);
    return S_OK;
}
}
