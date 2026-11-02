#pragma once
#include "module/elements/ElementRegistry.h"

namespace glass {

struct XamlHost {
    HWND window = nullptr;
    HWND island = nullptr;
};

HRESULT ResolveXamlHost(const ElementRegistry& elements, const Element& element, XamlHost& host);

}
