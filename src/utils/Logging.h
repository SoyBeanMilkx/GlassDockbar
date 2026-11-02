#pragma once

#include <string>
#include <string_view>
#include <windows.h>

namespace glass {

void Log(std::wstring_view message, HRESULT result = S_OK) noexcept;
std::wstring ErrorText(HRESULT result);

}
