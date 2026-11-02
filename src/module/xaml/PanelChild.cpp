#include "PanelChild.h"
#include "XamlGeometry.h"
#include "utils/Logging.h"

namespace glass {

struct NativePanel : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Children(xaml::IElementVector** value) = 0;
};

HRESULT ChildrenOf(IInspectable* object, ComPtr<xaml::IElementVector>& children) {
    if (!object) {
        return E_POINTER;
    }
    constexpr IID panelId = {0xa50a4bbd, 0x8361, 0x469c, {0x90, 0xda, 0xe9, 0xa4, 0x0c, 0x74, 0x74, 0xdf}};
    ComPtr<NativePanel> panel;
    HRESULT hr = object->QueryInterface(panelId, reinterpret_cast<void**>(panel.GetAddressOf()));
    return FAILED(hr) ? hr : panel->get_Children(children.ReleaseAndGetAddressOf());
}

PanelChild::~PanelChild() {
    HRESULT hr = Reset();
    if (FAILED(hr)) {
        Log(L"Cannot remove owned XAML element", hr);
    }
}

HRESULT PanelChild::Attach(const Element& parent, IInspectable* child) {
    if (!child) {
        return E_POINTER;
    }
    HRESULT hr = Reset();
    ComPtr<IInspectable> owner;
    if (SUCCEEDED(hr)) {
        hr = parent.Resolve(__uuidof(IInspectable), reinterpret_cast<void**>(owner.GetAddressOf()));
    }
    if (SUCCEEDED(hr)) {
        hr = ChildrenOf(owner.Get(), m_children);
    }
    if (SUCCEEDED(hr)) {
        hr = child->QueryInterface(xaml::UIElementId, reinterpret_cast<void**>(m_child.GetAddressOf()));
    }
    return FAILED(hr) ? hr : Ensure();
}

HRESULT PanelChild::Ensure() {
    if (!m_children || !m_child) {
        return E_UNEXPECTED;
    }
    unsigned index = 0;
    BYTE found = FALSE;
    HRESULT hr = m_children->IndexOf(m_child.Get(), &index, &found);
    return FAILED(hr) || found ? hr : m_children->Append(m_child.Get());
}

HRESULT PanelChild::Reset() {
    HRESULT hr = S_OK;
    if (m_children && m_child) {
        unsigned index = 0;
        BYTE found = FALSE;
        hr = m_children->IndexOf(m_child.Get(), &index, &found);
        if (SUCCEEDED(hr) && found) {
            hr = m_children->RemoveAt(index);
        }
    }
    if (SUCCEEDED(hr) || hr == ElementExpired) {
        m_children.Reset();
        m_child.Reset();
    }
    return hr == ElementExpired ? S_OK : hr;
}

}
