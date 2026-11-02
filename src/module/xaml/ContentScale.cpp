#define ____FIReference_1_boolean_INTERFACE_DEFINED__
#include "ContentScale.h"
#include "CompositionVisual.h"
#include "utils/Logging.h"
#include <cmath>
#include <windows.ui.composition.h>

namespace glass {
using ABI::Windows::Foundation::Numerics::Vector3;
using ABI::Windows::UI::Composition::IVisual;

ContentScale::~ContentScale() {
    HRESULT hr = Restore();
    if (FAILED(hr))
        Log(L"Cannot restore content scale", hr);
}

HRESULT ContentScale::Attach(const Element& element, std::function<void()> invalidate) {
    HRESULT hr = Restore();
    ComPtr<IInspectable> object;
    ComPtr<IVisual> visual;
    if (SUCCEEDED(hr))
        hr = element.Resolve(IID_PPV_ARGS(object.GetAddressOf()));
    if (SUCCEEDED(hr))
        hr = VisualOf(object.Get(), m_visual);
    if (SUCCEEDED(hr))
        hr = m_visual.As(&visual);
    Vector3 scale{}, center{};
    if (SUCCEEDED(hr))
        hr = visual->get_Scale(&scale);
    if (SUCCEEDED(hr))
        hr = visual->get_CenterPoint(&center);
    if (FAILED(hr)) {
        m_visual.Reset();
        return hr;
    }
    m_scale = {scale.X, scale.Y, scale.Z};
    m_center = {center.X, center.Y, center.Z};
    m_element = element;
    hr = m_size.Attach(element, std::move(invalidate));
    if (FAILED(hr))
        Restore();
    return hr;
}

HRESULT ContentScale::Apply(double height) {
    ElementSize size;
    HRESULT hr = m_element.Size(size);
    if (FAILED(hr) || !std::isfinite(size.height) || !std::isfinite(size.width) || !std::isfinite(height) ||
        size.height <= 0 || size.width <= 0 || height <= 0)
        return FAILED(hr) ? hr : S_FALSE;
    if (m_height == height && m_measured.width == size.width && m_measured.height == size.height)
        return S_OK;
    ComPtr<IVisual> visual;
    hr = m_visual.As(&visual);
    float scale = static_cast<float>(height / size.height);
    if (SUCCEEDED(hr))
        hr = visual->put_CenterPoint(
            {static_cast<float>(size.width / 2), static_cast<float>(size.height / 2), m_center.z});
    if (SUCCEEDED(hr))
        hr = visual->put_Scale({m_scale.x * scale, m_scale.y * scale, m_scale.z});
    if (SUCCEEDED(hr)) {
        m_measured = size;
        m_height = height;
    }
    return hr;
}

HRESULT ContentScale::Restore() {
    m_size.Reset();
    HRESULT hr = S_OK;
    if (m_visual) {
        ComPtr<IVisual> visual;
        hr = m_visual.As(&visual);
        if (SUCCEEDED(hr))
            hr = visual->put_Scale({m_scale.x, m_scale.y, m_scale.z});
        if (SUCCEEDED(hr))
            hr = visual->put_CenterPoint({m_center.x, m_center.y, m_center.z});
    }
    if (SUCCEEDED(hr) || hr == ElementExpired) {
        m_visual.Reset();
        m_element = {};
        m_height = -1;
    }
    return hr == ElementExpired ? S_OK : hr;
}

}
