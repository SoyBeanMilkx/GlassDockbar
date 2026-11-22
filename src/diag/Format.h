#pragma once
#include "Event.h"
#include <string>

namespace glass::diag {

std::string Utf8(std::wstring_view value);
std::string Quote(std::string_view value);
std::string Hex(std::uint64_t value);
std::string Sanitize(std::wstring_view value);
std::string Format(const Record& record, std::uint64_t processStart, std::string_view module);

}
