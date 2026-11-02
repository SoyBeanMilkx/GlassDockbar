#pragma once
#include "Element.h"
#include <memory>

namespace glass::winui {
class BackdropOverride {
public:
    BackdropOverride();
    ~BackdropOverride();
    HRESULT Apply(IInspectable* target);
    HRESULT ApplyPlacement(IInspectable* visual);
    void Restore();

private:
    struct State;
    std::unique_ptr<State> m_state;
};
}
