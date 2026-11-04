#pragma once

#include "Element.h"
#include <functional>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace glass {

enum class ElementChange { Added, Updated, Removing };

struct ElementQuery {
    std::wstring type;
    std::wstring name;
    ElementId ancestor = 0;
    bool scopedOnly = true;
};

class ElementRegistry {
public:
    using Observer = std::function<void(ElementChange, const Element&)>;
    using RootFilter = bool (*)(std::wstring_view);

    explicit ElementRegistry(RootFilter root = nullptr) : m_threadId(GetCurrentThreadId()), m_root(root) {}
    ~ElementRegistry();
    ElementRegistry(const ElementRegistry&) = delete;
    ElementRegistry& operator=(const ElementRegistry&) = delete;
    void Add(std::uint64_t source, std::uint64_t parent, unsigned childIndex, std::wstring type,
             std::wstring name, IInspectable* object);
    void Remove(std::uint64_t source);
    void Clear();
    void Prune(bool all = true);
    void ReleaseRetired();
    Element Get(ElementId id) const;
    HRESULT LayoutBounds(const Element& element, ElementBounds& bounds) const;
    std::vector<Element> Find(const ElementQuery& query = {}) const;
    std::vector<Element> Children(ElementId id) const;
    bool IsInScope(ElementId id) const;
    bool HasAncestor(ElementId id, ElementId ancestor) const;
    bool ContainsSource(std::uint64_t source) const;
    std::uint64_t Subscribe(Observer observer);
    void Unsubscribe(std::uint64_t subscription);

private:
    void CheckThread() const;
    void CheckMutation() const;
    void Notify(ElementChange change, const Element& element);
    void Index(const Element& element);
    void Unindex(const Element& element);
    bool IsRoot(const Element& element) const;
    DWORD m_threadId;
    RootFilter m_root;
    std::unordered_map<ElementId, Element> m_elements;
    std::unordered_map<std::uint64_t, ElementId> m_sources;
    std::unordered_map<std::uint64_t, std::unordered_set<ElementId>> m_children;
    std::unordered_map<std::wstring, std::unordered_set<ElementId>> m_types, m_names;
    std::unordered_map<std::uint64_t, Observer> m_observers;
    std::uint64_t m_nextObserver = 0;
    bool m_notifying = false;
    std::vector<ComPtr<IInspectable>> m_retired;
};

}
