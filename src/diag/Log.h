#pragma once
#include "Event.h"
#include <source_location>

namespace glass::diag {

void Start() noexcept;
bool Enabled(Level level) noexcept;
void Write(Level level, std::string_view component, std::string_view event, Code code = {},
           std::wstring_view detail = {}) noexcept;
Context Current() noexcept;
Context NewContext() noexcept;
bool Flush(DWORD timeout = 2000) noexcept;
void Stop() noexcept;

class Activity {
public:
    explicit Activity(Context context = NewContext()) noexcept;
    ~Activity();
    Activity(const Activity&) = delete;
    Activity& operator=(const Activity&) = delete;

private:
    Context m_previous;
};

void Interface(std::string_view name, REFIID iid, HRESULT result, std::wstring_view source,
               bool required = true) noexcept;

}

namespace glass {

void Log(std::wstring_view message, HRESULT result = S_OK,
         std::source_location source = std::source_location::current()) noexcept;

}
