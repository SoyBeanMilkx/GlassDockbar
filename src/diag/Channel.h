#pragma once
#include "Event.h"
#include <array>
#include <atomic>

namespace glass::diag {

class Channel {
public:
    bool Push(const Record& record) noexcept;
    bool Pop(Record& record) noexcept;
    std::uint64_t Dropped() noexcept {
        return m_dropped.exchange(0);
    }
    std::uint64_t Repeated() noexcept {
        return m_repeated.exchange(0);
    }

private:
    struct Recent {
        std::uint64_t hash = 0, ticks = 0;
    };
    SRWLOCK m_lock = SRWLOCK_INIT;
    std::array<Record, 288> m_records{};
    std::array<Recent, 64> m_recent{};
    size_t m_head = 0, m_count = 0;
    std::atomic<std::uint64_t> m_dropped{0}, m_repeated{0};
};

}
