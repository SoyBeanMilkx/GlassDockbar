#pragma once

#include "diag/Log.h"
#include "module/elements/Element.h"

namespace glass {

inline HRESULT LayoutError(std::string_view stage, const Element& element, HRESULT hr,
                           std::wstring_view property = {}) {
    ElementInfo info;
    element.Describe(info);
    auto detail = L"type=" + info.type + L" id=" + std::to_wstring(element.Id()) +
                  L" parent=" + std::to_wstring(info.parent);
    if (!property.empty())
        detail.append(L" property=").append(property);
    diag::Write(diag::Level::Error, "dock.layout", stage, diag::Code::HResult(hr), detail);
    return hr;
}

}
