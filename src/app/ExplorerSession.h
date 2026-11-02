#pragma once

#include "utils/Handle.h"
#include <string>

namespace glass {

DWORD FindExplorer();
Handle OpenExplorer(DWORD processId);
std::wstring SessionObjectName(const wchar_t* suffix);

}
