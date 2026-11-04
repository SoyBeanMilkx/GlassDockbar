#include "ContextMenus.h"
#include "material/PopupStyle.h"
#include "module/winui/Diagnostics.h"
#include "module/winui/Element.h"
#include "module/winui/MaterialSurface.h"
#include "module/winui/PresentationGate.h"
#include "module/xaml/Callback.h"
#include "utils/Logging.h"
#include <MenuProtocol.h>
#include <algorithm>
#include <commctrl.h>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include <weakreference.h>

namespace glass::menu {
namespace {
namespace abi = winui::abi;
using winui::Query;
constexpr IID LayoutHandlerId{0xc50898f6, 0xc536, 0x5f47, {0x85, 0x83, 0x8b, 0x2c, 0x24, 0x38, 0xa1, 0x3b}};
class ContextMenus;
thread_local ContextMenus* current = nullptr;
LRESULT CALLBACK PresentationHook(int code, WPARAM wParam, LPARAM lParam);

struct Node {
    InstanceHandle parent = 0;
    std::wstring type, name;
    ComPtr<IWeakReference> weak;
    ComPtr<IInspectable> Resolve() const {
        ComPtr<IInspectable> object;
        if (weak)
            weak->Resolve(__uuidof(IInspectable), object.GetAddressOf());
        return object;
    }
};

struct Surface {
    winui::MaterialSurface material;
    std::unordered_map<InstanceHandle, std::unique_ptr<winui::SurfaceFrame>> outlines;
    std::uint64_t outlineRevision = 0;
    ComPtr<abi::IFrameworkElement> frame;
    std::shared_ptr<CallbackState> callback;
    INT64 layoutToken = 0;
    bool started = false, retired = false;
    HRESULT result = S_FALSE;
    ~Surface() {
        if (callback)
            callback->action = {};
        if (frame && layoutToken)
            frame->remove_LayoutUpdated(layoutToken);
    }
};

class ContextMenus {
public:
    ContextMenus(HWND desktop, HMODULE module) : m_desktop(desktop), m_module(module), m_gate(desktop) {
        m_hook = SetWindowsHookExW(WH_CALLWNDPROC, PresentationHook, module, GetCurrentThreadId());
        m_shown = SetWinEventHook(
            EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, nullptr,
            [](HWINEVENTHOOK, DWORD, HWND window, LONG object, LONG child, DWORD, DWORD) {
                if (!current || object != OBJID_WINDOW || child != CHILDID_SELF)
                    return;
                wchar_t name[96]{};
                GetClassNameW(window, name, std::size(name));
                if (!wcscmp(name, L"Microsoft.UI.Content.PopupWindowSiteBridge")) {
                    winui::Refresh(current->m_module);
                    current->Schedule();
                }
            },
            GetCurrentProcessId(), GetCurrentThreadId(), WINEVENT_OUTOFCONTEXT);
    }
    ~ContextMenus() {
        if (m_hook)
            UnhookWindowsHookEx(m_hook);
        if (m_shown)
            UnhookWinEvent(m_shown);
        m_active->store(false);
        m_surfaces.clear();
    }
    void Opening(HWND window) {
        m_gate.Opening(window);
    }
    bool Tick(UINT_PTR timer) {
        if (timer != m_gate.Timer())
            return false;
        m_gate.Tick();
        return true;
    }
    void Schedule() {
        if (!m_pending.exchange(true) && !PostMessageW(m_desktop, RefreshMessage, 0, 0))
            m_pending = false;
    }
    void UpdateOutlines(Surface& surface, InstanceHandle root) {
        if (surface.outlineRevision == m_revision)
            return;
        const auto revision = m_revision;
        std::vector<std::pair<InstanceHandle, Node>> outlines;
        for (const auto& [handle, node] : m_nodes) {
            if (node.type != L"Microsoft.UI.Xaml.Controls.Border" &&
                node.type != L"Microsoft.UI.Xaml.Controls.Grid")
                continue;
            auto parent = m_nodes.find(node.parent);
            if (parent == m_nodes.end())
                continue;
            auto presenter = parent;
            if (parent->second.name == L"LayoutRoot")
                presenter = m_nodes.find(parent->second.parent);
            if (presenter == m_nodes.end() ||
                presenter->second.type != L"Microsoft.UI.Xaml.Controls.CommandBarOverflowPresenter")
                continue;
            auto ancestor = presenter;
            for (int depth = 0; ancestor != m_nodes.end() && depth < 32; ++depth) {
                if (ancestor->first == root) {
                    outlines.emplace_back(handle, node);
                    break;
                }
                ancestor = m_nodes.find(ancestor->second.parent);
            }
        }
        std::erase_if(surface.outlines, [&](auto& entry) {
            return std::none_of(outlines.begin(), outlines.end(),
                                [&](auto& outline) { return outline.first == entry.first; });
        });
        for (const auto& [handle, node] : outlines) {
            auto element = node.Resolve();
            if (!element)
                continue;
            auto& frame = surface.outlines[handle];
            if (!frame)
                frame = std::make_unique<winui::SurfaceFrame>();
            auto hr = frame->Apply(element.Get(), winui::SurfaceFrame::Role::Outline);
            if (FAILED(hr))
                Log(L"Context menu outline", hr);
        }
        surface.outlineRevision = revision;
    }
    void Change(IXamlDiagnostics* diagnostics, ParentChildRelation relation, VisualElement element,
                VisualMutationType mutation) {
        if (mutation == Remove) {
            ++m_revision;
            m_nodes.erase(element.Handle);
            m_candidates.erase(element.Handle);
            if (auto surface = m_surfaces.find(element.Handle); surface != m_surfaces.end())
                surface->second->retired = true;
            Schedule();
            return;
        }
        ComPtr<IInspectable> object;
        ComPtr<IWeakReferenceSource> source;
        if (FAILED(diagnostics->GetIInspectableFromHandle(element.Handle, object.GetAddressOf())) ||
            FAILED(object.As(&source)))
            return;
        Node node{relation.Parent, element.Type ? element.Type : L"", element.Name ? element.Name : L"", {}};
        if (FAILED(source->GetWeakReference(node.weak.GetAddressOf())))
            return;
        if (auto previous = m_nodes.find(element.Handle); previous != m_nodes.end()) {
            ComPtr<IUnknown> oldIdentity, identity;
            auto old = previous->second.Resolve();
            Query(old.Get(), IID_IUnknown, oldIdentity);
            Query(object.Get(), IID_IUnknown, identity);
            if (identity && oldIdentity == identity && previous->second.parent == node.parent &&
                previous->second.name == node.name && previous->second.type == node.type)
                return;
            if (auto surface = m_surfaces.find(element.Handle); surface != m_surfaces.end())
                surface->second->retired = true;
        }
        ++m_revision;
        if (node.name == L"OverflowPopupSystemBackdropRoot" ||
            node.name == L"PrimaryItemsSystemBackdropRoot" ||
            node.type == L"Microsoft.UI.Xaml.Controls.Border")
            m_candidates.insert(element.Handle);
        else
            m_candidates.erase(element.Handle);
        m_nodes.insert_or_assign(element.Handle, std::move(node));
        Schedule();
    }
    void Update() {
        m_pending = false;
        std::erase_if(m_surfaces, [](auto& entry) { return entry.second->retired; });
        struct Candidate {
            InstanceHandle handle;
            Node node, parent;
        };
        std::vector<Candidate> candidates;
        for (auto handle : m_candidates) {
            auto node = m_nodes.find(handle);
            if (node == m_nodes.end())
                continue;
            auto parent = m_nodes.find(node->second.parent);
            if (parent != m_nodes.end())
                candidates.push_back({handle, node->second, parent->second});
        }
        for (const auto& [handle, node, parent] : candidates) {
            bool backdrop = node.name == L"OverflowPopupSystemBackdropRoot" ||
                            node.name == L"PrimaryItemsSystemBackdropRoot";
            bool submenu = node.type == L"Microsoft.UI.Xaml.Controls.Border" &&
                           parent.type == L"Microsoft.UI.Xaml.Controls.MenuFlyoutPresenter";
            if (!backdrop && !submenu)
                continue;
            auto target = node.Resolve();
            auto geometry = parent.Resolve();
            if (submenu)
                geometry = target;
            if (!target || !geometry)
                continue;
            auto& entry = m_surfaces[handle];
            if (!entry) {
                entry = std::make_unique<Surface>();
                auto& surface = *entry;
                surface.callback = std::make_shared<CallbackState>();
                surface.callback->action = [this] {
                    Schedule();
                    return S_OK;
                };
                if (SUCCEEDED(Query(geometry.Get(), abi::IFrameworkElementId, surface.frame))) {
                    ComPtr<Callback> callback;
                    callback.Attach(new Callback(LayoutHandlerId, surface.callback));
                    surface.frame->add_LayoutUpdated(callback.Get(), &surface.layoutToken);
                }
            }
            auto& surface = *entry;
            if (FAILED(surface.result) && !surface.started)
                continue;
            HRESULT hr = S_OK;
            if (!surface.started) {
                ComPtr<IInspectable> backdropTarget;
                if (submenu) {
                    ComPtr<abi::IFrameworkElement> presenter;
                    auto object = parent.Resolve();
                    if (FAILED(Query(object.Get(), abi::IFrameworkElementId, presenter)) ||
                        FAILED(
                            presenter->get_Parent(reinterpret_cast<void**>(backdropTarget.GetAddressOf()))) ||
                        !backdropTarget)
                        continue;
                }
                auto active = m_active;
                auto desktop = m_desktop;
                hr = surface.material.Start(
                    target.Get(), geometry.Get(), material::PopupStyle(),
                    [active, desktop] {
                        if (active->load())
                            PostMessageW(desktop, RefreshMessage, 0, 0);
                    },
                    backdropTarget.Get());
                surface.started = hr == S_OK;
            }
            if (surface.started)
                hr = surface.material.Update();
            if (hr == S_OK && surface.started) {
                if (backdrop)
                    UpdateOutlines(surface, node.parent);
                m_gate.Ready(surface.material.Window());
            }
            if (FAILED(hr)) {
                surface.outlines.clear();
                surface.material.Stop();
                surface.started = false;
            }
            if (hr != surface.result) {
                Log(L"Context menu surface " + (submenu ? std::wstring(L"submenu") : node.name), hr);
                surface.result = hr;
            }
        }
    }

private:
    HWND m_desktop;
    HMODULE m_module;
    HWINEVENTHOOK m_shown = nullptr;
    HHOOK m_hook = nullptr;
    winui::PresentationGate m_gate;
    std::atomic<bool> m_pending{false};
    std::shared_ptr<std::atomic<bool>> m_active = std::make_shared<std::atomic<bool>>(true);
    std::unordered_map<InstanceHandle, Node> m_nodes;
    std::uint64_t m_revision = 1;
    std::unordered_set<InstanceHandle> m_candidates;
    std::unordered_map<InstanceHandle, std::unique_ptr<Surface>> m_surfaces;
};

LRESULT CALLBACK PresentationHook(int code, WPARAM wParam, LPARAM lParam) {
    if (code == HC_ACTION && current) {
        auto call = reinterpret_cast<CWPSTRUCT*>(lParam);
        if (call->message == WM_WINDOWPOSCHANGING &&
            (reinterpret_cast<WINDOWPOS*>(call->lParam)->flags & SWP_SHOWWINDOW)) {
            wchar_t name[96]{};
            GetClassNameW(call->hwnd, name, std::size(name));
            if (!wcscmp(name, L"Microsoft.UI.Content.PopupWindowSiteBridge")) {
                try {
                    current->Opening(call->hwnd);
                } catch (...) {
                }
            }
        }
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

class Watcher final : public IVisualTreeServiceCallback2 {
public:
    explicit Watcher(IVisualTreeService2* tree) {
        tree->QueryInterface(IID_PPV_ARGS(m_diagnostics.GetAddressOf()));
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
    HRESULT STDMETHODCALLTYPE OnElementStateChanged(InstanceHandle, VisualElementState, LPCWSTR) override {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnVisualTreeChange(ParentChildRelation relation, VisualElement element,
                                                 VisualMutationType mutation) override {
        try {
            if (current && m_diagnostics)
                current->Change(m_diagnostics.Get(), relation, element, mutation);
        } catch (...) {
            Log(L"Context menu observation failed", E_FAIL);
        }
        return S_OK;
    }

private:
    std::atomic<ULONG> m_refs{1};
    ComPtr<IXamlDiagnostics> m_diagnostics;
};

IVisualTreeServiceCallback2* CreateWatcher(IVisualTreeService2* tree) {
    return new Watcher(tree);
}

LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR) {
    try {
        if ((message == ControlMessage() && !wParam) || message == WM_NCDESTROY) {
            RemovePropW(window, WindowProperty);
            RemoveWindowSubclass(window, Procedure, id);
            auto previous = std::exchange(current, nullptr);
            delete previous;
            winui::Disconnect(CreateWatcher);
            if (message != WM_NCDESTROY)
                return S_OK;
        }
        if (message == RefreshMessage && current) {
            current->Update();
            return 0;
        }
        if (message == WM_TIMER && current && current->Tick(wParam))
            return 0;
    } catch (...) {
        Log(L"Context menu update failed", E_FAIL);
    }
    return DefSubclassProc(window, message, wParam, lParam);
}
}

HRESULT Configure(HWND desktop, HMODULE module, bool enabled) {
    if (!enabled || current)
        return S_OK;
    if (GetWindowThreadProcessId(desktop, nullptr) != GetCurrentThreadId())
        return RPC_E_WRONG_THREAD;
    auto instance = std::make_unique<ContextMenus>(desktop, module);
    if (!SetWindowSubclass(desktop, Procedure, reinterpret_cast<UINT_PTR>(&Procedure), 0))
        return HRESULT_FROM_WIN32(GetLastError());
    if (!SetPropW(desktop, WindowProperty, reinterpret_cast<HANDLE>(1))) {
        RemoveWindowSubclass(desktop, Procedure, reinterpret_cast<UINT_PTR>(&Procedure));
        return HRESULT_FROM_WIN32(GetLastError());
    }
    current = instance.release();
    HRESULT hr = winui::Connect(module, CreateWatcher);
    if (FAILED(hr)) {
        RemovePropW(desktop, WindowProperty);
        RemoveWindowSubclass(desktop, Procedure, reinterpret_cast<UINT_PTR>(&Procedure));
        delete std::exchange(current, nullptr);
    }
    return hr;
}
}
