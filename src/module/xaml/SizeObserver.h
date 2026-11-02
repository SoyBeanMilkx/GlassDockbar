#pragma once

#include "module/elements/Element.h"
#include <functional>

namespace glass {

class SizeObserver {
public:
    struct State {
        std::function<void()> action;
    };
    SizeObserver() = default;
    ~SizeObserver();
    SizeObserver(const SizeObserver&) = delete;
    SizeObserver& operator=(const SizeObserver&) = delete;
    HRESULT Attach(const Element& element, std::function<void()> action);
    HRESULT Attach(IInspectable* element, std::function<void()> action);
    void Reset();

private:
    ComPtr<IWeakReference> m_source;
    std::shared_ptr<State> m_state;
    INT64 m_token = 0;
    bool m_attached = false;
};

}
