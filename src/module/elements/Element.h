#pragma once

#include "module/xaml/XamlValue.h"
#include <cstdint>
#include <memory>
#include <weakreference.h>

namespace glass {

using ElementId = std::uint64_t;
inline constexpr HRESULT ElementExpired = static_cast<HRESULT>(0x80000013L);

struct ElementInfo {
    ElementId id = 0;
    ElementId parent = 0;
    std::uint64_t source = 0;
    DWORD threadId = 0;
    std::wstring type;
    std::wstring name;
};

struct ElementSize {
    double width = 0;
    double height = 0;
};

struct ElementBounds {
    double x = 0;
    double y = 0;
    double width = 0;
    double height = 0;
};

class ElementRegistry;

class Element {
  public:
    Element() = default;
    ElementId Id() const;
    DWORD ThreadId() const;
    HRESULT Describe(ElementInfo &info) const;
    HRESULT Resolve(REFIID interfaceId, void **object) const;
    HRESULT Read(xaml::IDependencyProperty *property, ComPtr<IInspectable> &value) const;
    HRESULT Write(xaml::IDependencyProperty *property, IInspectable *value) const;
    HRESULT Size(ElementSize &size) const;
    HRESULT LayoutSlot(ElementBounds &bounds) const;
    HRESULT Bounds(ElementBounds &bounds) const;
    HRESULT Bounds(ElementBounds &bounds, const Element &relative) const;
    HRESULT Loaded(bool &loaded) const;

  private:
    struct State {
        ElementInfo info;
        std::uint64_t parentSource = 0;
        unsigned childIndex = 0;
        ComPtr<IWeakReference> object;
        ComPtr<IInspectable> retained;
        bool alive = true;
        bool wasLoaded = false;
    };
    explicit Element(std::shared_ptr<State> state) : m_state(std::move(state)) {}
    HRESULT Check() const;
    std::shared_ptr<State> m_state;
    friend class ElementRegistry;
};

} // namespace glass
