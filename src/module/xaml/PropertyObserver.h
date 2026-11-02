#pragma once

#include "Callback.h"
#include "module/elements/Element.h"

namespace glass {

class PropertyObserver {
public:
    ~PropertyObserver();
    PropertyObserver() = default;
    PropertyObserver(const PropertyObserver&) = delete;
    PropertyObserver& operator=(const PropertyObserver&) = delete;
    HRESULT Attach(const Element& element, xaml::IDependencyProperty* property, std::function<void()> action);
    void Reset();

private:
    ComPtr<IWeakReference> m_source;
    ComPtr<xaml::IDependencyProperty> m_property;
    std::shared_ptr<CallbackState> m_state;
    INT64 m_token = 0;
    bool m_attached = false;
};

}
