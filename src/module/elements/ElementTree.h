#pragma once

#include "ElementRegistry.h"

namespace glass {

HRESULT SaveElementTree(const ElementRegistry& elements);
std::wstring ElementTreePath(DWORD processId, DWORD threadId);

}
