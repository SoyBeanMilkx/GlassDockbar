#include "Channel.h"

namespace glass::diag {
namespace {

std::uint64_t Hash(const Record& record) {
    std::uint64_t hash = 14695981039346656037ULL;
    auto add = [&](auto* text) {
        for (; *text; ++text)
            hash = (hash ^ static_cast<std::uint64_t>(*text)) * 1099511628211ULL;
    };
    add(record.component);
    add(record.event);
    add(record.detail);
    return hash ^ record.code.value ^ static_cast<unsigned>(record.level) ^ record.context.operation;
}

}

bool Channel::Push(const Record& record) noexcept {
    if (!TryAcquireSRWLockExclusive(&m_lock)) {
        ++m_dropped;
        return false;
    }
    auto hash = Hash(record);
    auto& recent = m_recent[hash % m_recent.size()];
    bool repeated = recent.hash == hash && record.ticks - recent.ticks < 1000;
    if (repeated) {
        ++m_repeated;
    } else if (m_count >= (record.level >= Level::Warning ? m_records.size() : m_records.size() - 32)) {
        ++m_dropped;
    } else {
        recent = {hash, record.ticks};
        m_records[(m_head + m_count) % m_records.size()] = record;
        ++m_count;
        ReleaseSRWLockExclusive(&m_lock);
        return true;
    }
    ReleaseSRWLockExclusive(&m_lock);
    return false;
}

bool Channel::Pop(Record& record) noexcept {
    AcquireSRWLockExclusive(&m_lock);
    bool present = m_count != 0;
    if (present) {
        record = m_records[m_head];
        m_head = (m_head + 1) % m_records.size();
        --m_count;
    }
    ReleaseSRWLockExclusive(&m_lock);
    return present;
}

}
