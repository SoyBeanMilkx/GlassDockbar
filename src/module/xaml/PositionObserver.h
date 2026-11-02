#pragma once
#include "Callback.h"
#include "XamlGeometry.h"

namespace glass {

HRESULT PositionOf(IInspectable* element, xaml::Point& position);

class PositionObserver {
public:
    PositionObserver() = default;
    PositionObserver(const PositionObserver&) = delete;
    PositionObserver& operator=(const PositionObserver&) = delete;
    ~PositionObserver();
    HRESULT Attach(IInspectable* element, std::function<HRESULT(xaml::Point)> changed);
    void Reset();

private:
    ComPtr<IInspectable> m_factory;
    std::shared_ptr<CallbackState> m_callback;
    INT64 m_token = 0;
};

}
