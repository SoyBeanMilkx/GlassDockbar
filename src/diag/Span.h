#pragma once
#include "Log.h"
#include <cstdio>

namespace glass::diag {

class Span {
public:
    Span(std::string_view component, std::string_view event, DWORD target = 0) noexcept
        : m_component(component), m_event(event), m_target(target), m_begin(GetTickCount64()) {}
    ~Span() {
        auto elapsed = GetTickCount64() - m_begin;
        Level level = m_expected         ? Level::Trace
                      : FAILED(m_result) ? Level::Error
                      : elapsed >= 100   ? Level::Info
                                         : Level::Trace;
        if (!Enabled(level))
            return;
        wchar_t detail[128]{};
        std::swprintf(detail, std::size(detail), L"target_pid=%lu elapsed_ms=%llu", m_target, elapsed);
        Write(level, m_component, m_event, Code::HResult(m_result), detail);
    }
    HRESULT End(HRESULT result, bool expected = false) noexcept {
        m_expected = expected;
        return m_result = result;
    }

private:
    std::string_view m_component, m_event;
    DWORD m_target;
    ULONGLONG m_begin;
    HRESULT m_result = S_OK;
    bool m_expected = false;
};

}
