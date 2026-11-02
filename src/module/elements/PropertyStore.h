#pragma once

#include "Element.h"
#include "module/xaml/PropertyObserver.h"
#include <unordered_map>
#include <vector>

namespace glass {

class PropertyStore {
public:
    ~PropertyStore();
    PropertyStore() = default;
    PropertyStore(const PropertyStore&) = delete;
    PropertyStore& operator=(const PropertyStore&) = delete;
    HRESULT Set(const Element& element, const std::wstring& property, const std::wstring& value,
                bool objectValue = false);
    HRESULT Ensure(const Element& element, const std::wstring& property, const std::wstring& value,
                   bool objectValue = false);
    HRESULT HoldNumber(const Element& element, const std::wstring& property, double value);
    void Retire(const Element& element);
    HRESULT Restore(ElementId id);
    HRESULT RestoreRetired();
    HRESULT RestoreAll();
    bool Contains(ElementId id) const {
        return m_entries.contains(id);
    }
    unsigned Count() const {
        return static_cast<unsigned>(m_entries.size());
    }

private:
    struct NumericOverride {
        PropertyObserver observer;
        ComPtr<IInspectable> value;
        double number;
        bool writing = false;
    };
    struct SavedValue {
        ComPtr<xaml::IDependencyProperty> property;
        ComPtr<IInspectable> original;
        ComPtr<IInspectable> binding;
        bool unset;
        std::wstring name;
        std::wstring applied;
        std::shared_ptr<NumericOverride> held;
    };
    struct Entry {
        Element element;
        ComPtr<xaml::IDependencyObject> retired;
        std::vector<SavedValue> values;
    };
    HRESULT Apply(const Element& element, const std::wstring& property, const std::wstring& value,
                  bool objectValue, bool force);
    void RepairNumber(ElementId id, const std::wstring& property);
    std::unordered_map<ElementId, Entry> m_entries;
    std::unordered_map<std::wstring, PropertyValue> m_cache;
    DWORD m_threadId = GetCurrentThreadId();
};

}
