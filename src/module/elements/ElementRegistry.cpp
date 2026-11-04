#include "ElementRegistry.h"
#include "module/xaml/XamlGeometry.h"
#include "utils/Logging.h"
#include <algorithm>
#include <atomic>
#include <stdexcept>

namespace glass {
HRESULT ElementRegistry::LayoutBounds(const Element& element, ElementBounds& bounds) const {
    ElementSize size;
    HRESULT hr = element.Size(size);
    if (FAILED(hr))
        return hr;
    bounds = {0, 0, size.width, size.height};
    for (Element current = element; current.Id();) {
        ComPtr<xaml::IUIElement10> layout;
        hr = current.Resolve(xaml::UIElement10Id, reinterpret_cast<void**>(layout.GetAddressOf()));
        if (hr == E_NOINTERFACE)
            break; // Window/DesktopWindowXamlSource ends the visual ancestor chain.
        xaml::Vector3 offset{};
        if (SUCCEEDED(hr))
            hr = layout->get_ActualOffset(&offset);
        ElementInfo info;
        if (SUCCEEDED(hr))
            hr = current.Describe(info);
        if (FAILED(hr))
            return hr;
        bounds.x += offset.x;
        bounds.y += offset.y;
        current = Get(info.parent);
    }
    return S_OK;
}

namespace {

std::atomic<ElementId> nextId{1};

template <class Index, class Key> void EraseIndex(Index& index, const Key& key, ElementId id) {
    auto found = index.find(key);
    if (found != index.end()) {
        found->second.erase(id);
        if (found->second.empty()) {
            index.erase(found);
        }
    }
}

}

ElementRegistry::~ElementRegistry() {
    for (auto& [id, element] : m_elements) {
        element.m_state->alive = false;
        element.m_state->retained.Reset();
    }
}

void ElementRegistry::CheckThread() const {
    if (GetCurrentThreadId() != m_threadId) {
        throw std::logic_error("ElementRegistry must be accessed on its UI thread");
    }
}

void ElementRegistry::Notify(ElementChange change, const Element& element) {
    m_notifying = true;
    struct Guard {
        bool& value;
        ~Guard() {
            value = false;
        }
    } guard{m_notifying};
    auto observers = m_observers;
    for (const auto& [id, observer] : observers) {
        if (!m_observers.contains(id)) {
            continue;
        }
        try {
            observer(change, element);
        } catch (...) {
            Log(L"Element observer failed", E_FAIL);
        }
    }
}

void ElementRegistry::CheckMutation() const {
    CheckThread();
    if (m_notifying) {
        throw std::logic_error("Queue tree mutations after the observer callback");
    }
}

void ElementRegistry::Index(const Element& element) {
    const auto& state = *element.m_state;
    m_children[state.parentSource].insert(element.Id());
    m_types[state.info.type].insert(element.Id());
    m_names[state.info.name].insert(element.Id());
}

void ElementRegistry::Unindex(const Element& element) {
    const auto& state = *element.m_state;
    EraseIndex(m_children, state.parentSource, element.Id());
    EraseIndex(m_types, state.info.type, element.Id());
    EraseIndex(m_names, state.info.name, element.Id());
}

void ElementRegistry::Add(std::uint64_t source, std::uint64_t parent, unsigned childIndex, std::wstring type,
                          std::wstring name, IInspectable* object) {
    CheckMutation();
    if (!source || parent == source) {
        return;
    }
    auto previous = m_sources.find(source);
    for (auto ancestor = parent; ancestor;) {
        if (ancestor == source) {
            throw std::logic_error("Element parent would create a cycle");
        }
        auto found = m_sources.find(ancestor);
        if (found == m_sources.end()) {
            break;
        }
        ancestor = m_elements.at(found->second).m_state->parentSource;
    }
    if (previous != m_sources.end()) {
        Element old = Get(previous->second);
        ComPtr<IUnknown> identity;
        ComPtr<IUnknown> incoming;
        if (object) {
            object->QueryInterface(IID_PPV_ARGS(incoming.GetAddressOf()));
        }
        if (SUCCEEDED(old.Resolve(IID_PPV_ARGS(identity.GetAddressOf()))) && identity == incoming) {
            auto& state = *old.m_state;
            if (state.parentSource == parent && state.childIndex == childIndex && state.info.type == type &&
                state.info.name == name) {
                return;
            }
            Unindex(old);
            state.parentSource = parent;
            state.info.parent = m_sources.contains(parent) ? m_sources.at(parent) : 0;
            state.childIndex = childIndex;
            state.info.type = std::move(type);
            state.info.name = std::move(name);
            Index(old);
            Notify(ElementChange::Updated, old);
            return;
        }
        Remove(source);
    }
    auto state = std::make_shared<Element::State>();
    state->info = {nextId++,        m_sources.contains(parent) ? m_sources.at(parent) : 0,
                   source,          m_threadId,
                   std::move(type), std::move(name)};
    state->parentSource = parent;
    state->childIndex = childIndex;
    if (object) {
        ComPtr<IWeakReferenceSource> weak;
        if (SUCCEEDED(object->QueryInterface(IID_PPV_ARGS(weak.GetAddressOf())))) {
            HRESULT hr = weak->GetWeakReference(state->object.GetAddressOf());
            if (FAILED(hr)) {
                Log(L"Cannot obtain element weak reference", hr);
            }
        } else {
            state->retained = object;
        }
    }
    Element element(state);
    m_elements.emplace(element.Id(), element);
    m_sources.emplace(source, element.Id());
    Index(element);
    std::vector<Element> adopted;
    if (auto children = m_children.find(source); children != m_children.end()) {
        for (auto id : children->second) {
            auto& candidate = m_elements.at(id);
            candidate.m_state->info.parent = element.Id();
            adopted.push_back(candidate);
        }
    }
    Notify(ElementChange::Added, element);
    for (const auto& child : adopted) {
        Notify(ElementChange::Updated, child);
    }
}

Element ElementRegistry::Get(ElementId id) const {
    CheckThread();
    auto found = m_elements.find(id);
    return found == m_elements.end() ? Element{} : found->second;
}

std::vector<Element> ElementRegistry::Children(ElementId id) const {
    CheckThread();
    std::vector<Element> result;
    if (!id) {
        for (const auto& [key, element] : m_elements) {
            if (!element.m_state->info.parent) {
                result.push_back(element);
            }
        }
    } else if (auto parent = m_elements.find(id); parent != m_elements.end()) {
        auto children = m_children.find(parent->second.m_state->info.source);
        if (children != m_children.end()) {
            for (auto child : children->second) {
                result.push_back(m_elements.at(child));
            }
        }
    }
    std::sort(result.begin(), result.end(), [](const auto& left, const auto& right) {
        return left.m_state->childIndex < right.m_state->childIndex;
    });
    return result;
}

void ElementRegistry::Remove(std::uint64_t source) {
    CheckMutation();
    auto found = m_sources.find(source);
    if (found == m_sources.end()) {
        return;
    }
    Element element = Get(found->second);
    for (const auto& child : Children(element.Id())) {
        Remove(child.m_state->info.source);
    }
    if (element.m_state->retained && m_retired.size() == m_retired.capacity()) {
        m_retired.reserve(std::max<std::size_t>(8, m_retired.size() * 2));
    }
    Notify(ElementChange::Removing, element);
    Unindex(element);
    element.m_state->alive = false;
    if (element.m_state->retained) {
        m_retired.push_back(std::move(element.m_state->retained));
    }
    m_elements.erase(element.Id());
    m_sources.erase(source);
}

void ElementRegistry::Clear() {
    CheckMutation();
    while (!m_elements.empty()) {
        Remove(m_elements.begin()->second.m_state->info.source);
    }
}

void ElementRegistry::Prune(bool all) {
    CheckMutation();
    std::vector<std::uint64_t> dead;
    auto inspect = [&](const Element& element) {
        if (IsRoot(element)) {
            bool loaded = false;
            if (SUCCEEDED(element.Loaded(loaded))) {
                if (!loaded && element.m_state->wasLoaded) {
                    dead.push_back(element.m_state->info.source);
                }
                element.m_state->wasLoaded |= loaded;
            }
        }
        if (!element.m_state->object) {
            return;
        }
        ComPtr<IInspectable> object;
        if (element.Resolve(__uuidof(IInspectable), reinterpret_cast<void**>(object.GetAddressOf())) ==
            ElementExpired) {
            dead.push_back(element.m_state->info.source);
        }
    };
    if (all) {
        for (const auto& [id, element] : m_elements) {
            inspect(element);
        }
    } else if (m_root) {
        for (const auto& [type, ids] : m_types) {
            if (m_root(type)) {
                for (auto id : ids) {
                    inspect(m_elements.at(id));
                }
            }
        }
    }
    for (auto source : dead) {
        Remove(source);
    }
}

bool ElementRegistry::ContainsSource(std::uint64_t source) const {
    CheckThread();
    return m_sources.contains(source);
}

void ElementRegistry::ReleaseRetired() {
    CheckMutation();
    auto retired = std::move(m_retired);
    m_retired.clear();
}

bool ElementRegistry::IsRoot(const Element& element) const {
    return m_root && m_root(element.m_state->info.type);
}

bool ElementRegistry::IsInScope(ElementId id) const {
    CheckThread();
    if (!m_root) {
        return m_elements.contains(id);
    }
    for (std::size_t depth = 0; id && depth <= m_elements.size(); ++depth) {
        auto found = m_elements.find(id);
        if (found == m_elements.end()) {
            break;
        }
        if (IsRoot(found->second)) {
            return true;
        }
        id = found->second.m_state->info.parent;
    }
    return false;
}

bool ElementRegistry::HasAncestor(ElementId id, ElementId ancestor) const {
    CheckThread();
    for (std::size_t depth = 0; id && depth <= m_elements.size(); ++depth) {
        if (id == ancestor) {
            return true;
        }
        auto found = m_elements.find(id);
        if (found == m_elements.end()) {
            break;
        }
        id = found->second.m_state->info.parent;
    }
    return false;
}

std::vector<Element> ElementRegistry::Find(const ElementQuery& query) const {
    CheckThread();
    std::vector<Element> result;
    auto collect = [&](const Element& element) {
        auto id = element.Id();
        const auto& info = element.m_state->info;
        if ((!query.type.empty() && query.type != info.type) ||
            (!query.name.empty() && query.name != info.name) || (query.scopedOnly && !IsInScope(id)) ||
            (query.ancestor && !HasAncestor(id, query.ancestor))) {
            return;
        }
        result.push_back(element);
    };
    const std::unordered_set<ElementId>* candidates = nullptr;
    for (const auto& [index, key] : {std::pair{&m_types, &query.type}, std::pair{&m_names, &query.name}}) {
        if (key->empty()) {
            continue;
        }
        auto found = index->find(*key);
        if (found == index->end()) {
            return result;
        }
        if (!candidates || found->second.size() < candidates->size()) {
            candidates = &found->second;
        }
    }
    if (candidates) {
        for (auto id : *candidates) {
            collect(m_elements.at(id));
        }
    } else if (query.ancestor) {
        std::vector<ElementId> pending{query.ancestor};
        while (!pending.empty()) {
            auto id = pending.back();
            pending.pop_back();
            auto found = m_elements.find(id);
            if (found == m_elements.end()) {
                continue;
            }
            collect(found->second);
            auto children = m_children.find(found->second.m_state->info.source);
            if (children != m_children.end()) {
                pending.insert(pending.end(), children->second.begin(), children->second.end());
            }
        }
    } else {
        for (const auto& [id, element] : m_elements) {
            collect(element);
        }
    }
    std::sort(result.begin(), result.end(),
              [](const auto& left, const auto& right) { return left.Id() < right.Id(); });
    return result;
}

std::uint64_t ElementRegistry::Subscribe(Observer observer) {
    CheckThread();
    auto id = ++m_nextObserver;
    m_observers.emplace(id, std::move(observer));
    return id;
}

void ElementRegistry::Unsubscribe(std::uint64_t subscription) {
    CheckThread();
    m_observers.erase(subscription);
}

}
