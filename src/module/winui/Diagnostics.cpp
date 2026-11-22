#include "Diagnostics.h"
#include "diag/Log.h"
#include <ExplorerProtocol.h>

#include <algorithm>
#include <atomic>
#include <bit>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <ocidl.h>
#include <string>
#include <thread>
#include <vector>
#include <wrl/client.h>

namespace glass::winui {
using Microsoft::WRL::ComPtr;
namespace {
struct Client {
    WatcherFactory factory;
    DWORD thread;
    unsigned users = 1;
    std::atomic<bool> active{true};
};
std::mutex clientsMutex, workMutex;
std::vector<std::shared_ptr<Client>> clients;
std::deque<std::function<void()>> work;
bool working = false;
std::atomic<bool> pending{false};

auto Clients() {
    std::lock_guard lock(clientsMutex);
    return clients;
}

class Watchers final : public IVisualTreeServiceCallback2 {
public:
    Watchers(IVisualTreeService2* tree, const std::vector<std::shared_ptr<Client>>& clients) {
        for (auto& client : clients) {
            ComPtr<IVisualTreeServiceCallback2> watcher;
            watcher.Attach(client->factory(tree));
            m_entries.push_back({client, std::move(watcher)});
        }
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** value) override {
        if (!value)
            return E_POINTER;
        *value = nullptr;
        if (id != IID_IUnknown && id != __uuidof(IVisualTreeServiceCallback) &&
            id != __uuidof(IVisualTreeServiceCallback2))
            return E_NOINTERFACE;
        *value = static_cast<IVisualTreeServiceCallback2*>(this);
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
    HRESULT STDMETHODCALLTYPE OnVisualTreeChange(ParentChildRelation relation, VisualElement element,
                                                 VisualMutationType mutation) override {
        for (auto& entry : m_entries)
            if (Active(entry))
                entry.watcher->OnVisualTreeChange(relation, element, mutation);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnElementStateChanged(InstanceHandle element, VisualElementState state,
                                                    LPCWSTR context) override {
        for (auto& entry : m_entries)
            if (Active(entry))
                entry.watcher->OnElementStateChanged(element, state, context);
        return S_OK;
    }

private:
    struct Entry {
        std::shared_ptr<Client> client;
        ComPtr<IVisualTreeServiceCallback2> watcher;
    };
    static bool Active(const Entry& entry) {
        return entry.watcher && entry.client->active.load() && entry.client->thread == GetCurrentThreadId();
    }
    std::atomic<ULONG> m_refs{1};
    std::vector<Entry> m_entries;
};

struct XamlSession {
    ComPtr<IVisualTreeService2> tree;
    ComPtr<IVisualTreeServiceCallback2> watcher;
    std::vector<std::shared_ptr<Client>> clients;
};
std::vector<XamlSession> sessions;

void Background(std::function<void()> action) {
    std::lock_guard lock(workMutex);
    work.push_back(std::move(action));
    if (working)
        return;
    working = true;
    std::thread([] {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (FAILED(hr)) {
            Log(L"WinUI COM worker initialization", hr);
            std::lock_guard lock(workMutex);
            work.clear();
            working = false;
            pending = false;
            return;
        }
        for (;;) {
            std::function<void()> action;
            {
                std::lock_guard lock(workMutex);
                if (work.empty()) {
                    working = false;
                    break;
                }
                action = std::move(work.front());
                work.pop_front();
            }
            try {
                action();
            } catch (...) {
                Log(L"WinUI COM worker failed", E_FAIL);
            }
        }
        CoUninitialize();
    }).detach();
}

void Reconcile() {
    auto active = Clients();
    for (auto& session : sessions) {
        if (session.clients == active)
            continue;
        if (session.watcher) {
            HRESULT hr = session.tree->UnadviseVisualTreeChange(session.watcher.Get());
            Log(L"WinUI shared observation stopped", hr);
            if (FAILED(hr))
                continue;
            session.watcher.Reset();
            session.clients.clear();
        }
        if (active.empty())
            continue;
        ComPtr<IVisualTreeServiceCallback2> watcher;
        watcher.Attach(new Watchers(session.tree.Get(), active));
        HRESULT hr = session.tree->AdviseVisualTreeChange(watcher.Get());
        Log(L"WinUI shared observation started", hr);
        if (SUCCEEDED(hr)) {
            session.watcher = std::move(watcher);
            session.clients = active;
        } else {
            session.tree->UnadviseVisualTreeChange(watcher.Get());
        }
    }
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
            diag::Interface("IVisualTreeService2", __uuidof(IVisualTreeService2), hr, L"WinUI diagnostics site");
            if (FAILED(hr))
                return hr;
            Background([tree] {
                if (std::none_of(sessions.begin(), sessions.end(),
                                 [&](auto& session) { return session.tree == tree; }))
                    sessions.push_back({tree, {}, {}});
                Reconcile();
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

void Discover(HMODULE module) {
    static bool attached = false;
    if (attached || Clients().empty())
        return;
    auto runtime = GetModuleHandleW(L"Microsoft.Internal.FrameworkUdk.dll");
    if (!runtime)
        return;
    auto initialize = std::bit_cast<decltype(&InitializeXamlDiagnosticsEx)>(
        GetProcAddress(runtime, "InitializeXamlDiagnosticsEx"));
    wchar_t path[MAX_PATH]{};
    if (!initialize || !GetModuleFileNameW(module, path, MAX_PATH))
        return;
    for (unsigned i = 1; i <= 10000; ++i) {
        if (Clients().empty())
            break;
        auto name = L"WinUIVisualDiagConnection" + std::to_wstring(i);
        HRESULT hr = initialize(name.c_str(), GetCurrentProcessId(), L"", path, explorer::TapClsid, nullptr);
        if (hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND))
            continue;
        Log(L"WinUI connection", hr);
        attached = SUCCEEDED(hr);
        break;
    }
}
}

HRESULT Connect(HMODULE module, WatcherFactory factory) {
    if (!factory)
        return E_INVALIDARG;
    HMODULE pinned = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                            reinterpret_cast<LPCWSTR>(&Connect), &pinned))
        return HRESULT_FROM_WIN32(GetLastError());
    {
        std::lock_guard lock(clientsMutex);
        auto found = std::find_if(clients.begin(), clients.end(), [&](auto& client) {
            return client->factory == factory && client->thread == GetCurrentThreadId();
        });
        if (found != clients.end()) {
            ++(*found)->users;
        } else {
            auto client = std::make_shared<Client>();
            client->factory = factory;
            client->thread = GetCurrentThreadId();
            clients.push_back(std::move(client));
        }
    }
    Background(Reconcile);
    Refresh(module);
    return S_OK;
}

void Refresh(HMODULE module) {
    if (pending.exchange(true))
        return;
    Background([module] {
        pending = false;
        Discover(module);
        Reconcile();
    });
}

void Disconnect(WatcherFactory factory) {
    {
        std::lock_guard lock(clientsMutex);
        std::erase_if(clients, [&](auto& client) {
            if (client->factory != factory || client->thread != GetCurrentThreadId() || --client->users)
                return false;
            client->active = false;
            return true;
        });
    }
    Background(Reconcile);
}
}

HRESULT glass::winui::ClassObject(REFCLSID clsid, REFIID id, void** value) {
    if (!value)
        return E_POINTER;
    *value = nullptr;
    if (clsid != explorer::TapClsid)
        return CLASS_E_CLASSNOTAVAILABLE;
    auto* factory = new (std::nothrow) XamlFactory;
    if (!factory)
        return E_OUTOFMEMORY;
    HRESULT hr = factory->QueryInterface(id, value);
    factory->Release();
    return hr;
}

extern "C" __declspec(dllexport) HRESULT GlassConnectXaml(HMODULE module,
                                                          glass::winui::WatcherFactory factory) {
    return glass::winui::Connect(module, factory);
}
extern "C" __declspec(dllexport) void GlassDisconnectXaml(glass::winui::WatcherFactory factory) {
    glass::winui::Disconnect(factory);
}
extern "C" __declspec(dllexport) void GlassRefreshXaml(HMODULE module) {
    glass::winui::Refresh(module);
}
