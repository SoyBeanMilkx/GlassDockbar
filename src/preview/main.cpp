#include "material/d3d11/GlassRenderer.h"
#include <chrono>
#include <cstdio>
#include <d3dcompiler.h>
#include <dxgi.h>
#include <windows.h>

using namespace glass::material;
using namespace glass::material::d3d11;

namespace {

constexpr char PreviewShader[] = R"(
Texture2D image : register(t0);
SamplerState linearClamp : register(s0);
cbuffer Clock : register(b0) { float time; float3 padding; };
struct Vertex { float4 position : SV_POSITION; float2 uv : TEXCOORD0; };
Vertex VS(uint index : SV_VertexID) {
    Vertex v;
    v.uv = float2((index << 1) & 2, index & 2);
    v.position = float4(v.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return v;
}
float4 Background(Vertex v) : SV_TARGET {
    float2 p = v.uv;
    float3 color = lerp(float3(0.05, 0.12, 0.26), float3(0.1, 0.56, 0.68), p.y);
    float disc = 1 - smoothstep(0.15, 0.155, length((p - float2(0.36 + 0.12 * sin(time), 0.49)) * float2(1.7, 1)));
    color = lerp(color, float3(1, 0.34, 0.12), disc);
    float band = step(0.47, frac((p.x + p.y * 0.2 + time * 0.025) * 14));
    color = lerp(color, float3(0.85, 0.92, 0.75), band * 0.3);
    float2 grid = abs(frac(p * float2(24, 14)) - 0.5);
    color = lerp(color, float3(0.85, 0.95, 1), step(0.485, max(grid.x, grid.y)) * 0.3);
    return float4(color, 1);
}
float4 Copy(Vertex v) : SV_TARGET { return image.Sample(linearClamp, v.uv); }
)";

class Preview {
public:
    HRESULT Initialize(HWND window) {
        DXGI_SWAP_CHAIN_DESC swap{};
        swap.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        swap.SampleDesc.Count = 1;
        swap.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        swap.BufferCount = 2;
        swap.OutputWindow = window;
        swap.Windowed = TRUE;
        HRESULT hr = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
            D3D11_SDK_VERSION, &swap, m_swap.GetAddressOf(), m_device.GetAddressOf(), nullptr,
            m_context.GetAddressOf());
        if (SUCCEEDED(hr)) {
            hr = m_renderer.Initialize(m_device.Get());
        }
        if (FAILED(hr)) {
            std::fprintf(stderr, "Material initialization: %s\n", m_renderer.Error().c_str());
            return hr;
        }
        ComPtr<ID3DBlob> code;
        hr = Compile("VS", "vs_5_0", code);
        if (SUCCEEDED(hr)) {
            hr = m_device->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr,
                                              m_vertex.GetAddressOf());
        }
        for (auto [name, shader] :
             {std::pair{"Background", m_background.GetAddressOf()}, {"Copy", m_copy.GetAddressOf()}}) {
            if (FAILED(hr)) {
                return hr;
            }
            code.Reset();
            hr = Compile(name, "ps_5_0", code);
            if (SUCCEEDED(hr)) {
                hr = m_device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr,
                                                 shader);
            }
        }
        D3D11_SAMPLER_DESC sampler{};
        sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sampler.MaxLOD = D3D11_FLOAT32_MAX;
        if (SUCCEEDED(hr)) {
            hr = m_device->CreateSamplerState(&sampler, m_sampler.GetAddressOf());
        }
        D3D11_BLEND_DESC blend{};
        auto& target = blend.RenderTarget[0];
        target.BlendEnable = TRUE;
        target.SrcBlend = target.SrcBlendAlpha = D3D11_BLEND_ONE;
        target.DestBlend = target.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        target.BlendOp = target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
        target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        if (SUCCEEDED(hr)) {
            hr = m_device->CreateBlendState(&blend, m_blend.GetAddressOf());
        }
        D3D11_BUFFER_DESC constants{};
        constants.ByteWidth = 16;
        constants.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        return FAILED(hr) ? hr : m_device->CreateBuffer(&constants, nullptr, m_clock.GetAddressOf());
    }

    HRESULT Render(HWND window) {
        RECT client{};
        GetClientRect(window, &client);
        UINT width = client.right, height = client.bottom;
        if (!width || !height || IsIconic(window)) {
            return S_FALSE;
        }
        if (m_paused && !m_changed) {
            return S_FALSE;
        }
        HRESULT hr = S_OK;
        if (width != m_backdrop.Width() || height != m_backdrop.Height()) {
            m_context->OMSetRenderTargets(0, nullptr, nullptr);
            m_target.Reset();
            hr = m_swap->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
            ComPtr<ID3D11Texture2D> back;
            if (SUCCEEDED(hr)) {
                hr = m_swap->GetBuffer(0, IID_PPV_ARGS(back.GetAddressOf()));
            }
            if (SUCCEEDED(hr)) {
                hr = m_device->CreateRenderTargetView(back.Get(), nullptr, m_target.GetAddressOf());
            }
            if (SUCCEEDED(hr)) {
                hr = m_backdrop.Resize(m_device.Get(), width, height);
            }
        }
        if (FAILED(hr)) {
            return hr;
        }
        float seconds = std::chrono::duration<float>(std::chrono::steady_clock::now() - m_start).count();
        float clock[4]{m_paused ? m_frozen : seconds, 0, 0, 0};
        if (!m_paused) {
            m_frozen = seconds;
        }
        if (!m_paused || m_revision == 0 || m_changed) {
            m_context->UpdateSubresource(m_clock.Get(), 0, nullptr, clock, 0, 0);
            m_context->PSSetConstantBuffers(0, 1, m_clock.GetAddressOf());
            Draw(m_background.Get(), m_backdrop.Target(), nullptr, 0, 0, width, height, false);
            ++m_revision;
        }
        Draw(m_copy.Get(), m_target.Get(), m_backdrop.View(), 0, 0, width, height, false);
        GlassSurface surface;
        surface.width = width * 0.76f;
        surface.height = 64;
        surface.x = (width - surface.width) * 0.5f;
        surface.y = height * 0.7f;
        surface.radii = {22, 22, 22, 22};
        hr = m_panel.Resize(m_device.Get(), static_cast<UINT>(surface.width), 64);
        BackdropFrame frame{m_backdrop.View(), m_revision};
        if (SUCCEEDED(hr)) {
            hr = m_renderer.Render(frame, surface, m_style, m_panel.Target(), m_panel.Width(),
                                   m_panel.Height());
        }
        if (FAILED(hr)) {
            return hr;
        }
        Draw(m_copy.Get(), m_target.Get(), m_panel.View(), surface.x, surface.y, surface.width,
             surface.height, true);
        surface = {width * 0.58f, height * 0.16f, width * 0.26f, height * 0.38f, {30, 30, 30, 30}};
        hr = m_card.Resize(m_device.Get(), static_cast<UINT>(surface.width),
                           static_cast<UINT>(surface.height));
        if (SUCCEEDED(hr)) {
            hr = m_renderer.Render(frame, surface, m_style, m_card.Target(), m_card.Width(), m_card.Height());
        }
        if (FAILED(hr)) {
            return hr;
        }
        Draw(m_copy.Get(), m_target.Get(), m_card.View(), surface.x, surface.y, surface.width, surface.height,
             true);
        m_changed = false;
        return m_swap->Present(1, 0);
    }

    void Pause() {
        m_paused = !m_paused;
    }
    void Changed() {
        m_changed = true;
    }

private:
    HRESULT Compile(const char* entry, const char* profile, ComPtr<ID3DBlob>& code) {
        ComPtr<ID3DBlob> error;
        HRESULT hr =
            D3DCompile(PreviewShader, sizeof(PreviewShader) - 1, "Preview", nullptr, nullptr, entry, profile,
                       D3DCOMPILE_ENABLE_STRICTNESS, 0, code.GetAddressOf(), error.GetAddressOf());
        if (FAILED(hr) && error) {
            std::fprintf(stderr, "%s\n", static_cast<const char*>(error->GetBufferPointer()));
        }
        return hr;
    }

    void Draw(ID3D11PixelShader* shader, ID3D11RenderTargetView* target, ID3D11ShaderResourceView* source,
              float x, float y, float width, float height, bool blend) {
        D3D11_VIEWPORT viewport{x, y, width, height, 0, 1};
        m_context->RSSetViewports(1, &viewport);
        m_context->OMSetRenderTargets(1, &target, nullptr);
        m_context->OMSetBlendState(blend ? m_blend.Get() : nullptr, nullptr, 0xffffffff);
        m_context->IASetInputLayout(nullptr);
        m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        m_context->VSSetShader(m_vertex.Get(), nullptr, 0);
        m_context->PSSetShader(shader, nullptr, 0);
        m_context->PSSetSamplers(0, 1, m_sampler.GetAddressOf());
        m_context->PSSetShaderResources(0, 1, &source);
        m_context->Draw(3, 0);
        source = nullptr;
        m_context->PSSetShaderResources(0, 1, &source);
        m_context->OMSetRenderTargets(0, nullptr, nullptr);
    }

    ComPtr<ID3D11Device> m_device;
    ComPtr<ID3D11DeviceContext> m_context;
    ComPtr<IDXGISwapChain> m_swap;
    ComPtr<ID3D11RenderTargetView> m_target;
    ComPtr<ID3D11VertexShader> m_vertex;
    ComPtr<ID3D11PixelShader> m_background, m_copy;
    ComPtr<ID3D11SamplerState> m_sampler;
    ComPtr<ID3D11BlendState> m_blend;
    ComPtr<ID3D11Buffer> m_clock;
    Texture m_backdrop, m_panel, m_card;
    GlassRenderer m_renderer;
    GlassStyle m_style;
    std::uint64_t m_revision = 0;
    bool m_paused = false;
    bool m_changed = true;
    float m_frozen = 0;
    std::chrono::steady_clock::time_point m_start = std::chrono::steady_clock::now();
};

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    auto* preview = reinterpret_cast<Preview*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    } else if (message == WM_TIMER && preview) {
        HRESULT hr = preview->Render(window);
        if (FAILED(hr)) {
            std::fprintf(stderr, "Render failed: 0x%08lx\n", static_cast<unsigned long>(hr));
            DestroyWindow(window);
        }
        return 0;
    } else if (message == WM_SIZE && preview) {
        preview->Changed();
    } else if (message == WM_KEYDOWN && wparam == VK_SPACE && preview) {
        preview->Pause();
    } else if (message == WM_DESTROY) {
        KillTimer(window, 1);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WNDCLASSW type{};
    type.hInstance = instance;
    type.lpszClassName = L"GlassMaterialPreview";
    type.lpfnWndProc = WindowProc;
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (!RegisterClassW(&type)) {
        return 1;
    }
    Preview preview;
    HWND window = CreateWindowExW(
        0, type.lpszClassName, L"Liquid Glass — D3D11 material preview | Space: pause", WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1000, 620, nullptr, nullptr, instance, &preview);
    HRESULT hr = window ? preview.Initialize(window) : E_FAIL;
    if (FAILED(hr)) {
        std::fprintf(stderr, "Initialization failed: 0x%08lx\n", static_cast<unsigned long>(hr));
        if (window) {
            DestroyWindow(window);
        }
        return 1;
    }
    ShowWindow(window, show);
    SetTimer(window, 1, 16, nullptr);
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return 0;
}
