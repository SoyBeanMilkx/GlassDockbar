#include "PropertyStore.h"
#include "utils/Logging.h"
#include <algorithm>
#include <cmath>
#include <winstring.h>

namespace glass {
namespace {

bool IsBinding(IInspectable* value) {
    HSTRING name = nullptr;
    if (!value || FAILED(value->GetRuntimeClassName(&name))) {
        return false;
    }
    const wchar_t* text = WindowsGetStringRawBuffer(name, nullptr);
    bool result = text && std::wstring_view(text).find(L"BindingExpression") != std::wstring_view::npos;
    WindowsDeleteString(name);
    return result;
}

}

PropertyStore::~PropertyStore() {
    HRESULT hr = RestoreAll();
    if (FAILED(hr)) {
        Log(L"Cannot restore effect properties", hr);
    }
}

HRESULT PropertyStore::Set(const Element& element, const std::wstring& property, const std::wstring& value,
                           bool objectValue) {
    return Apply(element, property, value, objectValue, true);
}

HRESULT PropertyStore::Ensure(const Element& element, const std::wstring& property, const std::wstring& value,
                              bool objectValue) {
    return Apply(element, property, value, objectValue, false);
}

HRESULT PropertyStore::HoldNumber(const Element& element, const std::wstring& property, double value) {
    if (GetCurrentThreadId() != m_threadId)
        return RPC_E_WRONG_THREAD;
    if (std::isinf(value))
        return E_INVALIDARG;
    auto previous = m_entries.find(element.Id());
    if (previous != m_entries.end()) {
        for (auto& saved : previous->second.values) {
            if (saved.name == property && saved.held) {
                if (saved.held->number == value || (std::isnan(saved.held->number) && std::isnan(value)))
                    return S_OK;
                saved.held.reset();
            }
        }
    }
    PropertyValue parsed;
    auto text = std::isnan(value) ? L"Auto" : std::to_wstring(value);
    HRESULT hr = ParseSetter(property, text, false, parsed);
    if (SUCCEEDED(hr))
        hr = Ensure(element, property, text);
    if (FAILED(hr))
        return hr;
    auto& values = m_entries.at(element.Id()).values;
    auto saved =
        std::find_if(values.begin(), values.end(), [&](const auto& entry) { return entry.name == property; });
    auto held = std::make_shared<NumericOverride>();
    held->number = value;
    held->value = parsed.value;
    hr = held->observer.Attach(element, parsed.property.Get(),
                               [this, id = element.Id(), property] { RepairNumber(id, property); });
    if (SUCCEEDED(hr))
        saved->held = std::move(held);
    return hr;
}

void PropertyStore::RepairNumber(ElementId id, const std::wstring& property) {
    auto found = m_entries.find(id);
    if (found == m_entries.end())
        return;
    for (auto& saved : found->second.values) {
        if (saved.name != property || !saved.held || saved.held->writing)
            continue;
        ComPtr<IInspectable> current;
        double number = 0;
        auto held = saved.held;
        if (FAILED(found->second.element.Read(saved.property.Get(), current)) ||
            FAILED(DoubleValue(current.Get(), number)) || number == held->number ||
            (std::isnan(number) && std::isnan(held->number)))
            return;
        if (!saved.binding) {
            saved.original = current;
            saved.unset = false;
        }
        held->writing = true;
        HRESULT hr = found->second.element.Write(saved.property.Get(), held->value.Get());
        held->writing = false;
        if (FAILED(hr))
            Log(L"Cannot retain " + property, hr);
        return;
    }
}

HRESULT PropertyStore::Apply(const Element& element, const std::wstring& property, const std::wstring& value,
                             bool objectValue, bool force) {
    if (GetCurrentThreadId() != m_threadId) {
        return RPC_E_WRONG_THREAD;
    }
    ComPtr<xaml::IDependencyObject> object;
    HRESULT hr = element.Resolve(xaml::DependencyObjectId, reinterpret_cast<void**>(object.GetAddressOf()));
    if (FAILED(hr)) {
        return hr;
    }
    auto key = property + (objectValue ? L":object=" : L":value=") + value;
    if (auto found = m_entries.find(element.Id()); !force && found != m_entries.end()) {
        for (const auto& previous : found->second.values) {
            if (previous.name == property && previous.applied == key) {
                return S_OK;
            }
        }
    }
    auto cached = m_cache.find(key);
    if (cached == m_cache.end()) {
        PropertyValue parsed;
        hr = ParseSetter(property, value, objectValue, parsed);
        if (FAILED(hr)) {
            Log(L"Cannot parse " + property, hr);
            return hr;
        }
        if (m_cache.size() >= 128) {
            m_cache.clear();
        }
        cached = m_cache.emplace(key, std::move(parsed)).first;
    }
    auto parsed = cached->second;
    auto [found, inserted] = m_entries.try_emplace(element.Id(), Entry{element, {}, {}});
    auto& entry = found->second;
    auto saved = std::find_if(entry.values.begin(), entry.values.end(),
                              [&](const auto& previous) { return previous.property == parsed.property; });
    if (saved == entry.values.end()) {
        ComPtr<IInspectable> original;
        hr = object->ReadLocalValue(parsed.property.Get(), original.GetAddressOf());
        if (FAILED(hr)) {
            return hr;
        }
        ComPtr<IInspectable> binding;
        if (IsBinding(original.Get())) {
            ComPtr<xaml::IBindingExpression> expression;
            ComPtr<IInspectable> parent;
            hr = original->QueryInterface(xaml::BindingExpressionId,
                                          reinterpret_cast<void**>(expression.GetAddressOf()));
            if (SUCCEEDED(hr)) {
                hr = expression->get_ParentBinding(parent.GetAddressOf());
            }
            if (SUCCEEDED(hr) && parent) {
                hr = parent->QueryInterface(xaml::BindingBaseId,
                                            reinterpret_cast<void**>(binding.GetAddressOf()));
            }
            if (FAILED(hr) || !binding) {
                Log(L"Cannot preserve binding for " + property, hr);
                return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
            }
        }
        ComPtr<IInspectable> unset;
        hr = GetUnsetValue(unset);
        if (FAILED(hr)) {
            return hr;
        }
        entry.values.push_back({parsed.property, original, binding, original == unset, property, {}, {}});
        saved = std::prev(entry.values.end());
    }
    saved->name = property;
    saved->applied = key;
    hr = object->SetValue(parsed.property.Get(), parsed.value.Get());
    if (FAILED(hr)) {
        for (auto& previous : entry.values) {
            if (previous.name == property && previous.applied == key) {
                previous.applied.clear();
            }
        }
    }
    return hr;
}

void PropertyStore::Retire(const Element& element) {
    if (GetCurrentThreadId() != m_threadId) {
        return;
    }
    auto found = m_entries.find(element.Id());
    if (found != m_entries.end() && !found->second.retired) {
        for (auto& value : found->second.values)
            value.held.reset();
        element.Resolve(xaml::DependencyObjectId,
                        reinterpret_cast<void**>(found->second.retired.GetAddressOf()));
    }
}

HRESULT PropertyStore::Restore(ElementId id) {
    if (GetCurrentThreadId() != m_threadId) {
        return RPC_E_WRONG_THREAD;
    }
    auto found = m_entries.find(id);
    if (found == m_entries.end()) {
        return S_OK;
    }
    auto& entry = found->second;
    for (auto& value : entry.values)
        value.held.reset();
    ComPtr<xaml::IDependencyObject> object = entry.retired;
    HRESULT hr = object ? S_OK
                        : entry.element.Resolve(xaml::DependencyObjectId,
                                                reinterpret_cast<void**>(object.GetAddressOf()));
    if (hr == ElementExpired) {
        m_entries.erase(id);
        return S_OK;
    }
    if (FAILED(hr)) {
        return hr;
    }
    HRESULT result = S_OK;
    for (auto it = entry.values.rbegin(); it != entry.values.rend(); ++it) {
        if (it->binding) {
            ComPtr<xaml::IFrameworkElement> framework;
            hr = object->QueryInterface(xaml::FrameworkElementId,
                                        reinterpret_cast<void**>(framework.GetAddressOf()));
            if (SUCCEEDED(hr)) {
                hr = framework->SetBinding(it->property.Get(), it->binding.Get());
            }
        } else {
            hr = it->unset ? object->ClearValue(it->property.Get())
                           : object->SetValue(it->property.Get(), it->original.Get());
        }
        if (hr == ElementExpired) {
            m_entries.erase(id);
            return S_OK;
        }
        if (FAILED(hr)) {
            result = hr;
        }
    }
    if (SUCCEEDED(result)) {
        m_entries.erase(id);
    }
    return result;
}

HRESULT PropertyStore::RestoreRetired() {
    if (GetCurrentThreadId() != m_threadId) {
        return RPC_E_WRONG_THREAD;
    }
    std::vector<ElementId> ids;
    for (const auto& [id, entry] : m_entries) {
        if (entry.retired) {
            ids.push_back(id);
        }
    }
    HRESULT result = S_OK;
    for (auto id : ids) {
        HRESULT hr = Restore(id);
        if (FAILED(hr)) {
            result = hr;
        }
    }
    return result;
}

HRESULT PropertyStore::RestoreAll() {
    if (GetCurrentThreadId() != m_threadId) {
        return RPC_E_WRONG_THREAD;
    }
    std::vector<ElementId> ids;
    for (const auto& [id, entry] : m_entries) {
        ids.push_back(id);
    }
    HRESULT result = S_OK;
    for (auto id : ids) {
        HRESULT hr = Restore(id);
        if (FAILED(hr)) {
            result = hr;
        }
    }
    if (m_entries.empty()) {
        m_cache.clear();
    }
    return result;
}

}
