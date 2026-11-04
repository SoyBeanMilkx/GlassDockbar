#pragma once
#include "elements/ElementRegistry.h"
#include <Protocol.h>
#include <functional>
#include <memory>

namespace glass {
class EffectHost {
public:
    static bool IsRootType(std::wstring_view type);
    EffectHost(ElementRegistry& elements, std::function<void()> invalidate);
    ~EffectHost();
    HRESULT Restore();
    HRESULT Apply(const Settings& settings, std::uint32_t flags, HRESULT previous = S_OK);
    unsigned FrameCount() const;
    unsigned StyledCount() const;
    unsigned Failures() const;

private:
    struct State;
    std::unique_ptr<State> m_state;
};
} // namespace glass
