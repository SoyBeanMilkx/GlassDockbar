#pragma once

#include "Callback.h"
#include <weakreference.h>

namespace glass {

class ClickObserver {
public:
    ~ClickObserver();
    ClickObserver() = default;
    ClickObserver(const ClickObserver&) = delete;
    ClickObserver& operator=(const ClickObserver&) = delete;
    HRESULT Attach(IInspectable* button, std::function<HRESULT()> action);
    void Reset();

private:
    ComPtr<IWeakReference> m_source;
    std::shared_ptr<CallbackState> m_state;
    INT64 m_token = 0;
    bool m_attached = false;
};

}
