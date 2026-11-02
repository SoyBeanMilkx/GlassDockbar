#pragma once

#include "XamlValue.h"
#include <vector>

namespace glass {

HRESULT VisualOf(IInspectable* object, ComPtr<IInspectable>& visual);
HRESULT AnimationKeys(IInspectable* visual, std::vector<std::wstring>& keys);

}
