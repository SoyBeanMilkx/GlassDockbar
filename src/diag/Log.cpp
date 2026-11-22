#include "Log.h"
#include "Channel.h"
#include "Control.h"
#include "Format.h"
#include "LogStore.h"
#include "utils/FileHash.h"
#include <BuildInfo.h>
#include <Protocol.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <objbase.h>

namespace glass::diag {
namespace {

thread_local Context context;
std::atomic<std::uint64_t> operations{0};

struct State {
    Channel channel;
    Control control;
    Handle wake, flushed, thread;
    std::atomic<bool> stopping{false};
    std::atomic<bool> healthy{true};
    std::atomic<std::uint64_t> sequence{0}, requested{0}, completed{0};
    SRWLOCK flushLock = SRWLOCK_INIT;
    HMODULE module = nullptr;
    std::uint64_t processStart = 0;
};

std::atomic<State*> state{nullptr};
INIT_ONCE initialized = INIT_ONCE_STATIC_INIT;

template <class Char, size_t Size> bool Copy(Char (&target)[Size], std::basic_string_view<Char> source) {
    size_t size = std::min(Size - 1, source.size());
    std::copy_n(source.data(), size, target);
    target[size] = 0;
    return size != source.size();
}

Record Make(State& owner, Level level, std::string_view component, std::string_view event, Code code,
            std::wstring_view detail) {
    Record record;
    FILETIME utc{};
    GetSystemTimePreciseAsFileTime(&utc);
    record.utc = (static_cast<std::uint64_t>(utc.dwHighDateTime) << 32) | utc.dwLowDateTime;
    record.ticks = GetTickCount64();
    record.sequence = ++owner.sequence;
    record.context = context;
    record.thread = GetCurrentThreadId();
    record.level = level;
    record.code = code;
    record.truncated =
        Copy(record.component, component) | Copy(record.event, event) | Copy(record.detail, detail);
    return record;
}

DWORD WINAPI Worker(void* parameter) noexcept {
    auto& owner = *static_cast<State*>(parameter);
    try {
        wchar_t path[32768]{};
        GetModuleFileNameW(owner.module, path, std::size(path));
        auto image = std::filesystem::path(path);
        auto name = Utf8(image.filename().wstring());
        auto filename = image.stem().wstring() + L"-" + std::to_wstring(owner.processStart) + L".jsonl";
        LogStore store(HostDirectory(GetCurrentProcessId()) / filename);
        FileDigest digest{};
        auto hashResult = HashFile(image, digest);
        std::string build = std::string(Version) + " " + Revision;
        auto detail = L"build=" + std::wstring(build.begin(), build.end()) + L" protocol=" +
                      std::to_wstring(ProtocolVersion) + L" sha256=" + DigestText(digest);
        auto start = Make(owner, Level::Info, "diag", "stream.start", Code::HResult(hashResult), detail);
        owner.healthy = store.Append(Format(start, owner.processStart, name));
        store.Release();
        std::uint64_t lost = 0, repeated = 0, failures = 0, lastSummary = 0;
        for (;;) {
            WaitForSingleObject(owner.wake.Get(), INFINITE);
            auto requested = owner.requested.load();
            std::string batch;
            Record record;
            for (unsigned count = 0; count < 288 && owner.channel.Pop(record); ++count)
                batch += Format(record, owner.processStart, name);
            lost += owner.channel.Dropped();
            repeated += owner.channel.Repeated();
            if ((lost || repeated || failures) &&
                (GetTickCount64() - lastSummary >= 1000 || requested > owner.completed.load())) {
                auto message = L"dropped=" + std::to_wstring(lost) + L" repeated=" +
                               std::to_wstring(repeated) + L" storage_failures=" + std::to_wstring(failures);
                batch += Format(Make(owner, Level::Warning, "diag", "stream.loss", {}, message),
                                owner.processStart, name);
                lost = repeated = failures = 0;
                lastSummary = GetTickCount64();
            }
            if (!batch.empty()) {
                owner.healthy = store.Append(batch);
                if (!owner.healthy)
                    ++failures;
            }
            if (requested > owner.completed.load()) {
                if (!store.Flush())
                    owner.healthy = false;
                owner.completed = requested;
                SetEvent(owner.flushed.Get());
            }
            store.Release();
            if (owner.stopping)
                break;
        }
    } catch (...) {
        owner.healthy = false;
        OutputDebugStringW(L"GlassDockbar: diagnostic writer unavailable\n");
    }
    return 0;
}

BOOL CALLBACK Initialize(PINIT_ONCE, PVOID, PVOID*) {
    try {
        auto* owner = new State;
        owner->wake.Reset(CreateEventW(nullptr, FALSE, FALSE, nullptr));
        owner->flushed.Reset(CreateEventW(nullptr, TRUE, FALSE, nullptr));
        FILETIME created{}, exited{}, kernel{}, user{};
        GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user);
        owner->processStart =
            (static_cast<std::uint64_t>(created.dwHighDateTime) << 32) | created.dwLowDateTime;
        if (!owner->wake || !owner->flushed ||
            !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                                reinterpret_cast<LPCWSTR>(&Initialize), &owner->module)) {
            delete owner;
            return FALSE;
        }
        owner->control.Open();
        owner->thread.Reset(CreateThread(nullptr, 0, Worker, owner, 0, nullptr));
        if (!owner->thread) {
            delete owner;
            return FALSE;
        }
        state.store(owner);
        return TRUE;
    } catch (...) {
        return FALSE;
    }
}

}

void Start() noexcept {
    InitOnceExecuteOnce(&initialized, Initialize, nullptr, nullptr);
}

bool Enabled(Level level) noexcept {
    auto* owner = state.load();
    return level != Level::Trace || (owner && owner->control.Detailed());
}

void Write(Level level, std::string_view component, std::string_view event, Code code,
           std::wstring_view detail) noexcept {
    DWORD error = GetLastError();
    if (Enabled(level)) {
        Start();
        auto* owner = state.load();
        if (owner && !owner->stopping &&
            owner->channel.Push(Make(*owner, level, component, event, code, detail)))
            SetEvent(owner->wake.Get());
    }
    SetLastError(error);
}

Context Current() noexcept {
    return context;
}
Context NewContext() noexcept {
    GUID id{};
    std::uint64_t parts[2]{};
    if (SUCCEEDED(CoCreateGuid(&id))) {
        std::memcpy(parts, &id, sizeof(id));
        if (auto value = parts[0] ^ parts[1])
            return {value, context.operation};
    }
    return {(static_cast<std::uint64_t>(GetCurrentProcessId()) << 32) | ++operations, context.operation};
}
Activity::Activity(Context value) noexcept : m_previous(context) {
    context = value;
}
Activity::~Activity() {
    context = m_previous;
}

bool Flush(DWORD timeout) noexcept {
    auto* owner = state.load();
    if (!owner)
        return true;
    if (!TryAcquireSRWLockExclusive(&owner->flushLock))
        return false;
    ResetEvent(owner->flushed.Get());
    auto request = ++owner->requested;
    SetEvent(owner->wake.Get());
    auto deadline = GetTickCount64() + timeout;
    while (owner->completed.load() < request) {
        auto now = GetTickCount64();
        if (now >= deadline ||
            WaitForSingleObject(owner->flushed.Get(), static_cast<DWORD>(deadline - now)) != WAIT_OBJECT_0)
            break;
        ResetEvent(owner->flushed.Get());
    }
    bool completed = owner->completed.load() >= request && owner->healthy;
    ReleaseSRWLockExclusive(&owner->flushLock);
    return completed;
}

void Stop() noexcept {
    Flush();
    auto* owner = state.load();
    if (owner) {
        owner->stopping = true;
        SetEvent(owner->wake.Get());
        WaitForSingleObject(owner->thread.Get(), 2000);
    }
}

void Interface(std::string_view name, REFIID iid, HRESULT result, std::wstring_view source,
               bool required) noexcept {
    wchar_t id[64]{};
    std::swprintf(id, std::size(id), L"{%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}", iid.Data1,
                  iid.Data2, iid.Data3, iid.Data4[0], iid.Data4[1], iid.Data4[2], iid.Data4[3], iid.Data4[4],
                  iid.Data4[5], iid.Data4[6], iid.Data4[7]);
    wchar_t detail[512]{};
    std::swprintf(detail, std::size(detail), L"iid=%ls source=%.*ls required=%u", id,
                  static_cast<int>(std::min<size_t>(source.size(), 350)), source.data(), required);
    Write(FAILED(result) && required ? Level::Error : Level::Info, "com", name, Code::HResult(result),
          detail);
}

}

namespace glass {

void Log(std::wstring_view message, HRESULT result, std::source_location source) noexcept {
    std::string_view file(source.file_name());
    file.remove_prefix(file.find_last_of("/\\") + 1);
    diag::Write(FAILED(result) ? diag::Level::Error : diag::Level::Info, file, "message",
                diag::Code::HResult(result), message);
}

}
