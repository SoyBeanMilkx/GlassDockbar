#pragma once
#include "XamlGeometry.h"

#include "module/elements/Element.h"

namespace glass {
namespace xaml {

struct IElementVector : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetAt(unsigned index, IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Size(unsigned* size) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetView(IInspectable** value) = 0;
    virtual HRESULT STDMETHODCALLTYPE IndexOf(IInspectable* value, unsigned* index, BYTE* found) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetAt(unsigned index, IInspectable* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE InsertAt(unsigned index, IInspectable* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveAt(unsigned index) = 0;
    virtual HRESULT STDMETHODCALLTYPE Append(IInspectable* value) = 0;
};

}

HRESULT ChildrenOf(IInspectable* object, ComPtr<xaml::IElementVector>& children);

class PanelChild {
public:
    ~PanelChild();
    PanelChild() = default;
    PanelChild(const PanelChild&) = delete;
    PanelChild& operator=(const PanelChild&) = delete;
    HRESULT Attach(const Element& parent, IInspectable* child);
    HRESULT Ensure();
    HRESULT Reset();
    xaml::IUIElement* Object() const {
        return m_child.Get();
    }

private:
    ComPtr<xaml::IElementVector> m_children;
    ComPtr<xaml::IUIElement> m_child;
};

}
