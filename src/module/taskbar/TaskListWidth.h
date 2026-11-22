#pragma once

#include "module/elements/ElementRegistry.h"
#include "module/xaml/Callback.h"
#include "module/xaml/XamlGeometry.h"

namespace glass {

class TaskListWidth {
public:
    TaskListWidth() = default;
    ~TaskListWidth();
    TaskListWidth(const TaskListWidth&) = delete;
    TaskListWidth& operator=(const TaskListWidth&) = delete;
    HRESULT Observe(const Element& list, const ElementRegistry& elements,
                    const std::function<void()>& changed);
    void Reset();
    double Width() const {
        return m_width;
    }

private:
    HRESULT Measure(const ElementRegistry& elements, const std::function<void()>& changed);
    Element m_list;
    ComPtr<xaml::IUIElement> m_ui;
    ComPtr<xaml::IFrameworkElement> m_layout;
    std::shared_ptr<CallbackState> m_callback;
    INT64 m_token = 0;
    double m_width = 0;
};

}
