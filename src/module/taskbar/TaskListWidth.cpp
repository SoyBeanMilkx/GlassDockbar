#include "TaskListWidth.h"
#include <algorithm>

namespace glass {

TaskListWidth::~TaskListWidth() {
    Reset();
}

HRESULT TaskListWidth::Observe(const Element& list, const ElementRegistry& elements,
                               const std::function<void()>& changed) {
    if (m_list.Id() == list.Id())
        return S_OK;
    Reset();
    if (!list.Id())
        return S_OK;
    HRESULT hr = list.Resolve(xaml::UIElementId, reinterpret_cast<void**>(m_ui.GetAddressOf()));
    if (SUCCEEDED(hr))
        hr = list.Resolve(xaml::FrameworkElementId, reinterpret_cast<void**>(m_layout.GetAddressOf()));
    if (SUCCEEDED(hr)) {
        constexpr IID handlerId{0xc50898f6, 0xc536, 0x5f47, {0x85, 0x83, 0x8b, 0x2c, 0x24, 0x38, 0xa1, 0x3b}};
        m_callback = std::make_shared<CallbackState>();
        m_callback->action = [this, &elements, changed] { return Measure(elements, changed); };
        ComPtr<Callback> handler;
        handler.Attach(new Callback(handlerId, m_callback));
        hr = m_layout->add_LayoutUpdated(handler.Get(), &m_token);
    }
    if (FAILED(hr)) {
        Reset();
        return hr;
    }
    m_list = list;
    return Measure(elements, changed);
}

HRESULT TaskListWidth::Measure(const ElementRegistry& elements, const std::function<void()>& changed) {
    xaml::Size desired{};
    HRESULT hr = m_ui->get_DesiredSize(&desired);
    if (FAILED(hr))
        return hr;
    double width = desired.width;
    if (width < m_width) {
        // Exiting buttons keep their arranged slots until the repeater recycles them offscreen.
        double occupied = 0;
        for (const auto& child : elements.Children(m_list.Id())) {
            ElementBounds slot{};
            if (SUCCEEDED(child.LayoutSlot(slot)) && slot.y < desired.height && slot.y + slot.height > 0 &&
                slot.x + slot.width > 0)
                occupied += slot.width;
        }
        width = std::clamp(occupied, width, m_width);
    }
    if (m_width != width) {
        m_width = width;
        if (changed)
            changed();
    }
    return S_OK;
}

void TaskListWidth::Reset() {
    if (m_callback)
        m_callback->action = {};
    if (m_list.Id())
        m_layout->remove_LayoutUpdated(m_token);
    m_callback.reset();
    m_layout.Reset();
    m_ui.Reset();
    m_list = {};
    m_width = 0;
}

}
