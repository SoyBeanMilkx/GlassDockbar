#include "XamlBackground.h"
#include "ExplorerWindow.h"
#include "UiMetrics.h"
#include "XamlStyleRules.h"
#include <ExplorerProtocol.h>
#include "diag/Log.h"
#include <atomic>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <wrl/client.h>
#include <xamlom.h>

namespace glass::explorer {
using Microsoft::WRL::ComPtr;

struct BackgroundProperty {
    ComPtr<IVisualTreeService2> tree;
    InstanceHandle element = 0, original = 0, desired = 0;
    unsigned index = 0;
    std::wstring name;
    bool local = false, applied = false;
};

struct XamlThread {
    XamlNodes nodes;
    std::unordered_set<InstanceHandle> candidates;
    std::unordered_map<InstanceHandle, std::vector<BackgroundProperty>> backgrounds;
    bool dirty = false;
};
thread_local XamlThread xaml;

struct PropertyChain {
    unsigned sourceCount = 0, valueCount = 0;
    PropertyChainSource* sources = nullptr;
    PropertyChainValue* values = nullptr;
    ~PropertyChain() {
        for (unsigned i = 0; i < sourceCount; ++i) {
            SysFreeString(sources[i].TargetType);
            SysFreeString(sources[i].Name);
            SysFreeString(sources[i].SrcInfo.FileName);
            SysFreeString(sources[i].SrcInfo.Hash);
        }
        for (unsigned i = 0; i < valueCount; ++i) {
            auto& value = values[i];
            SysFreeString(value.Type);
            SysFreeString(value.DeclaringType);
            SysFreeString(value.ValueType);
            SysFreeString(value.ItemType);
            SysFreeString(value.Value);
            SysFreeString(value.PropertyName);
        }
        CoTaskMemFree(sources);
        CoTaskMemFree(values);
    }
};

void CollectStyles() {
    UiTiming timing(UiWork::Styles);
    xaml.dirty = false;
    std::vector<InstanceHandle> candidates(xaml.candidates.begin(), xaml.candidates.end());
    for (auto handle : candidates) {
        auto entry = xaml.nodes.find(handle);
        if (entry == xaml.nodes.end() || xaml.backgrounds.contains(handle))
            continue;
        auto styles = StylesFor(handle, xaml.nodes);
        if (styles.empty())
            continue;
        auto tree = entry->second.tree;
        PropertyChain chain;
        HRESULT hr = tree->GetPropertyValuesChain(handle, &chain.sourceCount, &chain.sources,
                                                  &chain.valueCount, &chain.values);
        if (FAILED(hr))
            continue;
        std::vector<BackgroundProperty> properties;
        for (const auto& style : styles) {
            for (unsigned i = 0; i < chain.valueCount; ++i) {
                const auto& value = chain.values[i];
                if (!value.PropertyName || wcscmp(value.PropertyName, style.property) || value.Overridden)
                    continue;
                if (value.MetadataBits & IsValueBindingExpression)
                    break;
                BackgroundProperty property;
                property.tree = tree;
                property.element = handle;
                property.index = value.Index;
                property.name = style.property;
                property.local = value.PropertyChainIndex < chain.sourceCount &&
                                 chain.sources[value.PropertyChainIndex].Source == BaseValueSourceLocal;
                hr = tree->GetProperty(handle, property.index, &property.original);
                if (SUCCEEDED(hr) && style.value) {
                    BSTR text = SysAllocString(style.value);
                    hr = text ? tree->CreateInstance(value.Type, text, &property.desired) : E_OUTOFMEMORY;
                    SysFreeString(text);
                }
                if (SUCCEEDED(hr))
                    properties.push_back(std::move(property));
                else
                    Log(L"Explorer XAML style preparation", hr);
                break;
            }
        }
        auto current = xaml.nodes.find(handle);
        if (current != xaml.nodes.end() && current->second.tree == tree) {
            xaml.candidates.erase(handle);
            if (diag::Enabled(diag::Level::Trace))
                diag::Write(diag::Level::Trace, "explorer.xaml", "style.match", {},
                            current->second.type + L"#" + current->second.name + L" properties=" +
                                std::to_wstring(properties.size()));
            if (!properties.empty())
                xaml.backgrounds.emplace(handle, std::move(properties));
        }
    }
}

void UpdateXamlBackground(bool enabled) {
    if (enabled && xaml.dirty)
        CollectStyles();
    std::vector<BackgroundProperty> pending;
    for (auto& [handle, properties] : xaml.backgrounds)
        for (const auto& property : properties)
            if (enabled != property.applied)
                pending.push_back(property);
    for (const auto& property : pending) {
        auto handle = property.element;
        HRESULT hr;
        if (enabled) {
            hr = property.tree->SetProperty(handle, property.desired, property.index);
        } else if (property.local) {
            hr = property.tree->SetProperty(handle, property.original, property.index);
        } else {
            hr = property.tree->ClearProperty(handle, property.index);
        }
        auto entry = xaml.backgrounds.find(handle);
        if (SUCCEEDED(hr)) {
            if (entry != xaml.backgrounds.end())
                for (auto& current : entry->second)
                    if (current.index == property.index && current.tree == property.tree)
                        current.applied = enabled;
        } else if (hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND)) {
            xaml.backgrounds.erase(handle);
        } else
            Log(L"Explorer XAML background update", hr);
    }
}

HWND ExplorerOnThread() {
    thread_local HWND found = nullptr;
    if (found && IsWindow(found))
        return found;
    found = nullptr;
    EnumThreadWindows(
        GetCurrentThreadId(),
        [](HWND window, LPARAM data) -> BOOL {
            if (IsExplorerWindow(window)) {
                *reinterpret_cast<HWND*>(data) = window;
                return FALSE;
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&found));
    return found;
}

class XamlWatcher final : public IVisualTreeServiceCallback2 {
public:
    explicit XamlWatcher(IVisualTreeService2* tree) : m_tree(tree) {}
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
        UiTiming timing(UiWork::Tree);
        try {
            if (mutation == Remove) {
                xaml.nodes.erase(element.Handle);
                xaml.candidates.erase(element.Handle);
                xaml.backgrounds.erase(element.Handle);
                return S_OK;
            }
            HWND window = ExplorerOnThread();
            if (!window)
                return S_OK;
            auto [node, inserted] = xaml.nodes.insert_or_assign(
                element.Handle, XamlNode{relation.Parent, element.Type ? element.Type : L"",
                                         element.Name ? element.Name : L"", m_tree});
            if (IsStyleCandidate(node->second) && !xaml.backgrounds.contains(element.Handle))
                xaml.candidates.insert(element.Handle);
            bool pending = xaml.dirty;
            xaml.dirty = true;
            if (!pending && GetPropW(window, WindowProperty))
                PostMessageW(window, FrameMessage, 0, 0);
        } catch (...) {
            Log(L"Explorer XAML observation failed", E_FAIL);
        }
        return S_OK;
    }

private:
    std::atomic<ULONG> m_refs{1};
    ComPtr<IVisualTreeService2> m_tree;
};

IVisualTreeServiceCallback2* CreateXamlWatcher(IVisualTreeService2* tree) {
    return new XamlWatcher(tree);
}

void ClearXamlBackground() {
    UpdateXamlBackground(false);
    xaml.backgrounds.clear();
    xaml.nodes.clear();
    xaml.candidates.clear();
    xaml.dirty = false;
}

void InspectXamlBackground() {
    Log(L"XAML nodes=" + std::to_wstring(xaml.nodes.size()) + L" backgrounds=" +
        std::to_wstring(xaml.backgrounds.size()));
    for (auto& [handle, properties] : xaml.backgrounds) {
        for (const auto& property : properties) {
            InstanceHandle current = 0;
            HRESULT hr = property.tree->GetProperty(handle, property.index, &current);
            auto node = xaml.nodes.find(handle);
            Log((node == xaml.nodes.end() ? L"Unknown" : node->second.type + L"#" + node->second.name) +
                    L"." + property.name + L" applied=" + std::to_wstring(property.applied) + L" original=" +
                    std::to_wstring(property.original) + L" current=" + std::to_wstring(current) +
                    L" desired=" + std::to_wstring(property.desired),
                hr);
        }
    }
    auto nodes = xaml.nodes;
    for (const auto& [handle, node] : nodes) {
        bool relevant =
            node.name == L"BorderElement" || node.name == L"TabContainer" || node.type.ends_with(L".Canvas");
        auto ancestor = handle;
        for (unsigned depth = 0; ancestor && depth < 32; ++depth) {
            auto found = nodes.find(ancestor);
            if (found == nodes.end())
                break;
            relevant |= found->second.type == L"FileExplorerExtensions.GalleryViewControl";
            ancestor = found->second.parent;
        }
        if (!relevant)
            continue;
        PropertyChain chain;
        if (FAILED(node.tree->GetPropertyValuesChain(handle, &chain.sourceCount, &chain.sources,
                                                     &chain.valueCount, &chain.values)))
            continue;
        for (unsigned i = 0; i < chain.valueCount; ++i) {
            const auto& value = chain.values[i];
            std::wstring_view name = value.PropertyName ? value.PropertyName : L"";
            if (value.Overridden ||
                (name != L"Background" && name != L"Fill" && name != L"Opacity" && name != L"BorderBrush"))
                continue;
            Log(L"Style node=" + std::to_wstring(handle) + L" parent=" + std::to_wstring(node.parent) + L" " +
                node.type + L"#" + node.name + L"." + std::wstring(name) + L"=" +
                (value.Value ? value.Value : L"null") + L" source=" +
                std::to_wstring(value.PropertyChainIndex < chain.sourceCount
                                    ? chain.sources[value.PropertyChainIndex].Source
                                    : 0) +
                L" flags=" + std::to_wstring(value.MetadataBits));
        }
    }
}
}
