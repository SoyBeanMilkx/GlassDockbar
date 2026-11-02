#include "Diagnostics.h"
#include "utils/Logging.h"

#include <atomic>
#include <bit>
#include <functional>
#include <mutex>
#include <ocidl.h>
#include <set>
#include <string>
#include <thread>
#include <vector>
#include <wrl/client.h>

namespace glass::winui {
using Microsoft::WRL::ComPtr;
std::atomic<unsigned> xamlUsers{0};
CLSID tapId{};
WatcherFactory watcherFactory = nullptr;
std::atomic<unsigned> connectionGeneration{0};
std::mutex connectionMutex;
std::mutex sessionMutex;
struct XamlSession {
    ComPtr<IVisualTreeService2> tree;
    ComPtr<IVisualTreeServiceCallback2> watcher;
};
std::vector<XamlSession> sessions;

void Background(std::function<void()> action) {
    std::thread([action = std::move(action)]() mutable {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (FAILED(hr)) {
            Log(L"WinUI COM worker initialization", hr);
            return;
        }
        try {
            action();
        } catch (...) {
            Log(L"WinUI COM worker failed", E_FAIL);
        }
        // Release captured COM interfaces while this worker's apartment is still alive.
        action = {};
        CoUninitialize();
    }).detach();
}

class XamlTap final : public IObjectWithSite {
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** value) override {
        if (!value)
            return E_POINTER;
        *value = nullptr;
        if (id != IID_IUnknown && id != IID_IObjectWithSite)
            return E_NOINTERFACE;
        *value = static_cast<IObjectWithSite*>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++m_refs;
    }
    ULONG STDMETHODCALLTYPE Release() override {
        auto refs = --m_refs;
        if (!refs)
            delete this;
        return refs;
    }
    HRESULT STDMETHODCALLTYPE GetSite(REFIID id, void** value) override {
        if (!value)
            return E_POINTER;
        *value = nullptr;
        return m_site ? m_site->QueryInterface(id, value) : E_FAIL;
    }
    HRESULT STDMETHODCALLTYPE SetSite(IUnknown* site) override {
        if (!site)
            return S_OK;
        try {
            m_site = site;
            ComPtr<IVisualTreeService2> tree;
            HRESULT hr = site->QueryInterface(IID_PPV_ARGS(tree.GetAddressOf()));
            if (FAILED(hr))
                return hr;
            Background([tree] {
                ComPtr<IVisualTreeServiceCallback2> watcher;
                watcher.Attach(watcherFactory(tree.Get()));
                HRESULT hr = tree->AdviseVisualTreeChange(watcher.Get());
                bool retained = false;
                if (SUCCEEDED(hr)) {
                    std::lock_guard lock(sessionMutex);
                    if (xamlUsers.load()) {
                        sessions.push_back({tree, watcher});
                        retained = true;
                    }
                }
                if (SUCCEEDED(hr) && !retained)
                    tree->UnadviseVisualTreeChange(watcher.Get());
                Log(L"WinUI observation started", hr);
            });
            return S_OK;
        } catch (...) {
            return E_FAIL;
        }
    }

private:
    std::atomic<ULONG> m_refs{1};
    ComPtr<IUnknown> m_site;
};

class XamlFactory final : public IClassFactory {
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** value) override {
        if (!value)
            return E_POINTER;
        *value = nullptr;
        if (id != IID_IUnknown && id != IID_IClassFactory)
            return E_NOINTERFACE;
        *value = static_cast<IClassFactory*>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++m_refs;
    }
    ULONG STDMETHODCALLTYPE Release() override {
        auto refs = --m_refs;
        if (!refs)
            delete this;
        return refs;
    }
    HRESULT STDMETHODCALLTYPE LockServer(BOOL) override {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer, REFIID id, void** value) override {
        if (!value)
            return E_POINTER;
        *value = nullptr;
        if (outer)
            return CLASS_E_NOAGGREGATION;
        auto* tap = new (std::nothrow) XamlTap;
        if (!tap)
            return E_OUTOFMEMORY;
        HRESULT hr = tap->QueryInterface(id, value);
        tap->Release();
        return hr;
    }

private:
    std::atomic<ULONG> m_refs{1};
};

void Connect(HMODULE module, REFCLSID tap, WatcherFactory factory) {
    static std::once_flag initialized;
    std::call_once(initialized, [&] {
        tapId = tap;
        watcherFactory = factory;
    });
    if (xamlUsers.fetch_add(1) == 0)
        ++connectionGeneration;
    Refresh(module);
}

void Refresh(HMODULE module) {
    static std::atomic<bool> pending = false;
    if (pending.exchange(true))
        return;
    static std::set<unsigned> attached;
    static unsigned attachedGeneration = 0;
    static bool blocked = false;
    Background([module] {
        struct Reset {
            ~Reset() {
                pending = false;
            }
        } reset;
        std::lock_guard connectionLock(connectionMutex);
        if (!xamlUsers.load())
            return;
        unsigned generation = connectionGeneration.load();
        if (attachedGeneration != generation) {
            attached.clear();
            attachedGeneration = generation;
            blocked = false;
        }
        if (blocked)
            return;
        auto runtime = GetModuleHandleW(L"Microsoft.Internal.FrameworkUdk.dll");
        if (!runtime)
            return;
        auto initialize = std::bit_cast<decltype(&InitializeXamlDiagnosticsEx)>(
            GetProcAddress(runtime, "InitializeXamlDiagnosticsEx"));
        wchar_t path[MAX_PATH]{};
        if (!initialize || !GetModuleFileNameW(module, path, MAX_PATH))
            return;
        unsigned missing = 0;
        bool found = false;
        for (unsigned i = 1; i <= 10000 && (!found || missing < 256); ++i) {
            if (!xamlUsers.load() || generation != connectionGeneration.load())
                break;
            if (attached.contains(i)) {
                found = true;
                missing = 0;
                continue;
            }
            auto name = L"WinUIVisualDiagConnection" + std::to_wstring(i);
            HRESULT hr = initialize(name.c_str(), GetCurrentProcessId(), L"", path, tapId, nullptr);
            if (hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND)) {
                ++missing;
                continue;
            }
            Log(L"WinUI connection", hr);
            if (FAILED(hr)) {
                blocked = true;
                break;
            }
            attached.insert(i);
            found = true;
            missing = 0;
        }
    });
}

void Disconnect() {

    if (xamlUsers.fetch_sub(1) != 1)
        return;
    std::vector<XamlSession> previous;
    {
        std::lock_guard lock(sessionMutex);
        previous.swap(sessions);
    }
    Background([previous = std::move(previous)] {
        for (const auto& session : previous) {
            Log(L"WinUI observation stopped", session.tree->UnadviseVisualTreeChange(session.watcher.Get()));
        }
    });
}
}

HRESULT glass::winui::ClassObject(REFCLSID clsid, REFIID id, void** value) {
    if (!value)
        return E_POINTER;
    *value = nullptr;
    if (clsid != tapId)
        return CLASS_E_CLASSNOTAVAILABLE;
    auto* factory = new (std::nothrow) XamlFactory;
    if (!factory)
        return E_OUTOFMEMORY;
    HRESULT hr = factory->QueryInterface(id, value);
    factory->Release();
    return hr;
}
