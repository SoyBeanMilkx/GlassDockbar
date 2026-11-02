#include "PositionObserver.h"
#include "utils/Logging.h"
#include <cmath>
#include <roapi.h>
#include <weakreference.h>
#include <winstring.h>

namespace glass {

struct RenderingEvents : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE Add(IUnknown* handler, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE Remove(INT64 token) = 0;
};

HRESULT PositionOf(IInspectable* element, xaml::Point& position) {
    if (!element)
        return E_INVALIDARG;
    ComPtr<xaml::IUIElement> ui;
    HRESULT hr = element->QueryInterface(xaml::UIElementId, reinterpret_cast<void**>(ui.GetAddressOf()));
    ComPtr<xaml::IGeneralTransform> transform;
    if (SUCCEEDED(hr))
        hr = ui->TransformToVisual(nullptr, transform.GetAddressOf());
    return FAILED(hr) ? hr : transform->TransformPoint({0, 0}, &position);
}

PositionObserver::~PositionObserver() {
    Reset();
}

HRESULT PositionObserver::Attach(IInspectable* element, std::function<HRESULT(xaml::Point)> changed) {
    Reset();
    xaml::Point initial{};
    HRESULT hr = PositionOf(element, initial);
    ComPtr<IWeakReferenceSource> source;
    ComPtr<IWeakReference> weak;
    if (SUCCEEDED(hr))
        hr = element->QueryInterface(IID_PPV_ARGS(source.GetAddressOf()));
    if (SUCCEEDED(hr))
        hr = source->GetWeakReference(weak.GetAddressOf());
    if (FAILED(hr))
        return hr;
    constexpr IID factoryId = {0x2b1af03d, 0x1ed2, 0x4b59, {0xbd, 0x00, 0x75, 0x94, 0xee, 0x92, 0x83, 0x2b}};
    constexpr IID handlerId = {0xc50898f6, 0xc536, 0x5f47, {0x85, 0x83, 0x8b, 0x2c, 0x24, 0x38, 0xa1, 0x3b}};
    constexpr wchar_t type[] = L"Windows.UI.Xaml.Media.CompositionTarget";
    HSTRING name = nullptr;
    hr = WindowsCreateString(type, std::size(type) - 1, &name);
    if (SUCCEEDED(hr))
        hr = RoGetActivationFactory(name, factoryId, reinterpret_cast<void**>(m_factory.GetAddressOf()));
    WindowsDeleteString(name);
    if (FAILED(hr))
        return hr;
    m_callback = std::make_shared<CallbackState>();
    auto previous = std::make_shared<xaml::Point>(initial);
    m_callback->action = [weak, previous, changed = std::move(changed)] {
        ComPtr<IInspectable> element;
        HRESULT hr = weak->Resolve(xaml::UIElementId, element.GetAddressOf());
        if (FAILED(hr) || !element)
            return S_OK;
        xaml::Point current{};
        hr = PositionOf(element.Get(), current);
        if (FAILED(hr) ||
            (std::abs(current.x - previous->x) < 0.01f && std::abs(current.y - previous->y) < 0.01f))
            return S_OK;
        hr = changed(current);
        if (SUCCEEDED(hr))
            *previous = current;
        return hr;
    };
    ComPtr<Callback> handler;
    handler.Attach(new Callback(handlerId, m_callback));
    hr = static_cast<RenderingEvents*>(m_factory.Get())->Add(handler.Get(), &m_token);
    if (FAILED(hr)) {
        m_callback->action = {};
        m_callback.reset();
        m_factory.Reset();
    }
    return hr;
}

void PositionObserver::Reset() {
    if (m_callback)
        m_callback->action = {};
    if (m_factory) {
        HRESULT hr = static_cast<RenderingEvents*>(m_factory.Get())->Remove(m_token);
        if (FAILED(hr))
            Log(L"Cannot detach position observer", hr);
    }
    m_callback.reset();
    m_factory.Reset();
    m_token = 0;
}

} // namespace glass
