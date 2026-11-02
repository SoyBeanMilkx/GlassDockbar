#pragma once
#include "Element.h"
#include "module/xaml/Callback.h"
#include <unordered_map>

namespace glass::winui {
class PresentationGate {
public:
    explicit PresentationGate(HWND dispatcher);
    ~PresentationGate();
    void Opening(HWND window);
    void Ready(HWND window);
    void Tick();
    UINT_PTR Timer() const {
        return reinterpret_cast<UINT_PTR>(this);
    }

private:
    struct Pending {
        ULONGLONG deadline;
        bool ready = false;
    };
    void Reveal(bool rendered);
    HWND m_dispatcher;
    std::unordered_map<HWND, Pending> m_windows;
    std::shared_ptr<CallbackState> m_callback;
    ComPtr<IInspectable> m_rendering;
    INT64 m_token = 0;
};
}
