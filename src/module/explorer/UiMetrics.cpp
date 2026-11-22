#include "UiMetrics.h"
#include "diag/Log.h"
#include <algorithm>
#include <array>
#include <string>
#include <windows.h>

namespace glass::explorer {
namespace {
struct Sample {
    std::uint64_t count = 0, total = 0, maximum = 0;
};
thread_local bool profiling = false;
thread_local std::array<Sample, static_cast<unsigned>(UiWork::Count)> samples{};
std::int64_t Ticks() {
    LARGE_INTEGER value{};
    QueryPerformanceCounter(&value);
    return value.QuadPart;
}
}

void ProfileUi(bool enabled) {
    profiling = enabled;
    if (enabled) {
        samples = {};
        return;
    }
    constexpr const wchar_t* names[]{L"placement",     L"native layout", L"refresh",    L"styles",
                                     L"tree callback", L"island paint",  L"alpha text", L"scroll bar"};
    LARGE_INTEGER frequency{};
    QueryPerformanceFrequency(&frequency);
    double micros = 1000000.0 / frequency.QuadPart;
    for (unsigned i = 0; i < samples.size(); ++i) {
        const auto& value = samples[i];
        Log(std::wstring(L"UI profile ") + names[i] + L" count=" + std::to_wstring(value.count) +
            L" total_ms=" + std::to_wstring(value.total * micros / 1000) + L" mean_us=" +
            std::to_wstring(value.count ? value.total * micros / value.count : 0) + L" max_us=" +
            std::to_wstring(value.maximum * micros));
    }
}

UiTiming::UiTiming(UiWork work, bool sample) : m_work(work) {
    if (profiling && sample)
        m_begin = Ticks();
}

UiTiming::~UiTiming() {
    if (!m_begin || !profiling)
        return;
    auto elapsed = static_cast<std::uint64_t>(Ticks() - m_begin);
    auto& value = samples[static_cast<unsigned>(m_work)];
    ++value.count;
    value.total += elapsed;
    value.maximum = std::max(value.maximum, elapsed);
}
}
