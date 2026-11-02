#pragma once

#include <cstdint>

namespace glass::explorer {
enum class UiWork { Placement, Layout, Refresh, Styles, Tree, IslandPaint, Text, ScrollBar, Count };

void ProfileUi(bool enabled);

class UiTiming {
public:
    explicit UiTiming(UiWork work, bool sample = true);
    ~UiTiming();
    UiTiming(const UiTiming&) = delete;
    UiTiming& operator=(const UiTiming&) = delete;

private:
    UiWork m_work;
    std::int64_t m_begin = 0;
};
}
