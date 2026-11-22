#include "Element.h"
#include "module/xaml/XamlGeometry.h"
#include <roapi.h>
#include <winstring.h>

namespace glass {

ElementId Element::Id() const { return m_state ? m_state->info.id : 0; }

DWORD Element::ThreadId() const { return m_state ? m_state->info.threadId : 0; }

HRESULT Element::Check() const {
    if (!m_state) {
        return ElementExpired;
    }
    if (GetCurrentThreadId() != ThreadId()) {
        return RPC_E_WRONG_THREAD;
    }
    return m_state->alive ? S_OK : ElementExpired;
}

HRESULT Element::Describe(ElementInfo &info) const {
    HRESULT hr = Check();
    if (SUCCEEDED(hr)) {
        info = m_state->info;
    }
    return hr;
}

HRESULT Element::Resolve(REFIID interfaceId, void **object) const {
    if (!object) {
        return E_POINTER;
    }
    *object = nullptr;
    HRESULT hr = Check();
    if (FAILED(hr)) {
        return hr;
    }
    if (!m_state->object) {
        return m_state->retained ? m_state->retained->QueryInterface(interfaceId, object) : E_NOINTERFACE;
    }
    ComPtr<IInspectable> instance;
    hr = m_state->object->Resolve(__uuidof(IInspectable), instance.GetAddressOf());
    if (FAILED(hr)) {
        return hr;
    }
    return instance ? instance->QueryInterface(interfaceId, object) : ElementExpired;
}

HRESULT Element::Read(xaml::IDependencyProperty *property, ComPtr<IInspectable> &value) const {
    if (!property) {
        return E_INVALIDARG;
    }
    ComPtr<xaml::IDependencyObject> object;
    HRESULT hr = Resolve(xaml::DependencyObjectId, reinterpret_cast<void **>(object.GetAddressOf()));
    return FAILED(hr) ? hr : object->GetValue(property, value.ReleaseAndGetAddressOf());
}

HRESULT Element::Write(xaml::IDependencyProperty *property, IInspectable *value) const {
    if (!property) {
        return E_INVALIDARG;
    }
    ComPtr<xaml::IDependencyObject> object;
    HRESULT hr = Resolve(xaml::DependencyObjectId, reinterpret_cast<void **>(object.GetAddressOf()));
    return FAILED(hr) ? hr : object->SetValue(property, value);
}

HRESULT Element::Size(ElementSize &size) const {
    ComPtr<xaml::IFrameworkElement> object;
    HRESULT hr = Resolve(xaml::FrameworkElementId, reinterpret_cast<void **>(object.GetAddressOf()));
    if (SUCCEEDED(hr)) {
        hr = object->get_ActualWidth(&size.width);
    }
    return FAILED(hr) ? hr : object->get_ActualHeight(&size.height);
}

HRESULT Element::LayoutSlot(ElementBounds& bounds) const {
    ComPtr<xaml::IFrameworkElement> element;
    HRESULT hr = Resolve(xaml::FrameworkElementId, reinterpret_cast<void**>(element.GetAddressOf()));
    constexpr wchar_t type[] = L"Windows.UI.Xaml.Controls.Primitives.LayoutInformation";
    HSTRING_HEADER header{};
    HSTRING name = nullptr;
    if (SUCCEEDED(hr))
        hr = WindowsCreateStringReference(type, std::size(type) - 1, &header, &name);
    ComPtr<xaml::ILayoutInformationStatics> layout;
    if (SUCCEEDED(hr))
        hr = RoGetActivationFactory(name, xaml::LayoutInformationId,
                                    reinterpret_cast<void**>(layout.GetAddressOf()));
    xaml::Rect slot{};
    if (SUCCEEDED(hr))
        hr = layout->GetLayoutSlot(element.Get(), &slot);
    if (SUCCEEDED(hr))
        bounds = {slot.x, slot.y, slot.width, slot.height};
    return hr;
}

HRESULT Element::Bounds(ElementBounds &bounds) const { return Bounds(bounds, {}); }

HRESULT Element::Bounds(ElementBounds &bounds, const Element &relative) const {
    ElementSize size;
    HRESULT hr = Size(size);
    ComPtr<xaml::IUIElement> object;
    if (SUCCEEDED(hr)) {
        hr = Resolve(xaml::UIElementId, reinterpret_cast<void **>(object.GetAddressOf()));
    }
    ComPtr<xaml::IGeneralTransform> transform;
    ComPtr<xaml::IUIElement> reference;
    if (SUCCEEDED(hr) && relative.Id()) {
        hr = relative.Resolve(xaml::UIElementId, reinterpret_cast<void **>(reference.GetAddressOf()));
    }
    if (SUCCEEDED(hr)) {
        hr = object->TransformToVisual(reference.Get(), transform.GetAddressOf());
    }
    xaml::Rect transformed{};
    if (SUCCEEDED(hr)) {
        hr = transform->TransformBounds(
            {0, 0, static_cast<float>(size.width), static_cast<float>(size.height)}, &transformed);
    }
    if (SUCCEEDED(hr)) {
        bounds = {transformed.x, transformed.y, transformed.width, transformed.height};
    }
    return hr;
}

HRESULT Element::Loaded(bool &loaded) const {
    ComPtr<xaml::IFrameworkElement7> object;
    HRESULT hr = Resolve(xaml::FrameworkElement7Id, reinterpret_cast<void **>(object.GetAddressOf()));
    BYTE value = FALSE;
    if (SUCCEEDED(hr)) {
        hr = object->get_IsLoaded(&value);
    }
    loaded = value != FALSE;
    return hr;
}

} // namespace glass
