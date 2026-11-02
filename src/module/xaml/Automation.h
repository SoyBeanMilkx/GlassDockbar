#pragma once

#include "module/elements/Element.h"

namespace glass {

HRESULT GetActivationProvider(const Element& element, ComPtr<IInspectable>& provider);
HRESULT ActivateProvider(IInspectable* provider);
HRESULT ActivateElement(const Element& element);

}
