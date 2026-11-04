#include "TaskbarInstance.h"
#include "utils/Logging.h"

namespace glass {

bool TaskbarInstance::IsRootType(std::wstring_view type) {
    return type == L"Taskbar.TaskbarFrame" || type == L"SystemTray.SystemTrayFrame" ||
           type == L"SystemTray.NotificationAreaOverflow";
}

TaskbarInstance::TaskbarInstance(ElementRegistry& elements, std::function<void()> invalidate)
    : m_elements(elements), m_invalidate(std::move(invalidate)) {
    m_subscription =
        elements.Subscribe([this](auto change, const auto& element) { OnChanged(change, element); });
}

TaskbarInstance::~TaskbarInstance() {
    m_elements.Unsubscribe(m_subscription);
    Restore();
}

void TaskbarInstance::OnChanged(ElementChange change, const Element& element) {
    for (auto& [id, group] : m_groups) {
        group->OnChanged(change, element);
    }
    if (change == ElementChange::Removing) {
        m_properties.Retire(element);
        m_applied.erase(element.Id());
    }
    if (change != ElementChange::Added) {
        m_failed.erase(element.Id());
    }
}

ElementRole TaskbarInstance::Role(const Element& element) const {
    ElementInfo info;
    if (FAILED(element.Describe(info))) {
        return ElementRole::None;
    }
    if (info.type == L"Taskbar.TaskbarFrame") {
        return ElementRole::Frame;
    }
    if (info.type == L"SearchUx.SearchUI.SearchButtonControl") {
        return ElementRole::Hidden;
    }
    ElementInfo parent;
    if (info.name == L"RootGrid" && SUCCEEDED(m_elements.Get(info.parent).Describe(parent)) &&
        parent.type == L"Taskbar.TaskbarFrame") {
        return ElementRole::Root;
    }
    if (info.name != L"BackgroundFill" && info.name != L"BackgroundStroke") {
        if (info.name != L"BackgroundElement" || info.type != L"Windows.UI.Xaml.Controls.Border") {
            return ElementRole::None;
        }
        for (unsigned depth = 0; info.parent && depth < 16; ++depth) {
            if (FAILED(m_elements.Get(info.parent).Describe(info))) {
                break;
            }
            if (info.type == L"Taskbar.AugmentedEntryPointButton") {
                return ElementRole::WeatherHover;
            }
        }
        return ElementRole::None;
    }
    bool background = false;
    for (unsigned depth = 0; info.parent && depth < 16; ++depth) {
        if (FAILED(m_elements.Get(info.parent).Describe(info))) {
            break;
        }
        background |= info.type == L"Taskbar.TaskbarBackground";
        if (info.type == L"Taskbar.TaskbarFrame") {
            ElementInfo target;
            element.Describe(target);
            if (background) {
                return target.name == L"BackgroundFill" ? ElementRole::Background : ElementRole::Stroke;
            }
            break;
        }
    }
    return ElementRole::None;
}

HRESULT TaskbarInstance::Apply(const Settings& settings, bool dockEnabled) {
    if (m_applying) {
        return S_OK;
    }
    m_applying = true;
    struct Guard {
        bool& value;
        ~Guard() {
            value = false;
        }
    } guard{m_applying};
    HRESULT hr = dockEnabled ? ApplyDock(settings) : RestoreDock();
    if (FAILED(hr))
        return hr;
    if (!dockEnabled)
        return m_position.Restore();
    double height = settings.height;
    for (const auto& [id, group] : m_groups)
        height = std::max(height, group->Height());
    return m_position.Apply(settings.bottomDistance, height);
}

HRESULT TaskbarInstance::ApplyDock(const Settings& settings) {
    for (auto it = m_applied.begin(); it != m_applied.end();) {
        Element element = m_elements.Get(it->first);
        if (!m_elements.IsInScope(it->first) || Role(element) != it->second) {
            m_properties.Retire(element);
            it = m_applied.erase(it);
        } else {
            ++it;
        }
    }
    HRESULT result = m_properties.RestoreRetired();
    if (FAILED(result)) {
        return result;
    }
    for (const auto& element : m_elements.Find()) {
        if (m_applied.contains(element.Id()) || m_failed.contains(element.Id())) {
            continue;
        }
        auto role = Role(element);
        if (role == ElementRole::None) {
            continue;
        }
        HRESULT hr = S_OK;
        for (const auto& rule : DockStyles(role, settings)) {
            hr = m_properties.Set(element, rule.property, rule.value, rule.objectValue);
            if (FAILED(hr)) {
                break;
            }
        }
        if (FAILED(hr)) {
            m_failed.insert(element.Id());
            ++m_failures;
            result = hr;
            Log(L"Cannot style taskbar element", hr);
            m_properties.Restore(element.Id());
        } else {
            m_applied.emplace(element.Id(), role);
        }
    }
    if (SUCCEEDED(result)) {
        result = ApplyGroups(settings);
    }
    if (SUCCEEDED(result))
        result = ApplyOverflows(settings);
    return result;
}

HRESULT TaskbarInstance::ApplyOverflows(const Settings& settings) {
    std::unordered_set<ElementId> active;
    for (const auto& root : m_elements.Find({L"SystemTray.NotificationAreaOverflow", L""})) {
        for (const auto& background : m_elements.Find(
                 {L"Windows.UI.Xaml.Controls.Border", L"OverflowFlyoutBackgroundBorder", root.Id()})) {
            active.insert(background.Id());
            auto& surface = m_overflows[background.Id()];
            if (!surface)
                surface = std::make_unique<OverflowSurface>(m_elements, background, m_invalidate);
            HRESULT hr = surface->Apply(settings);
            if (FAILED(hr))
                return hr;
        }
    }
    for (auto it = m_overflows.begin(); it != m_overflows.end();) {
        if (!active.contains(it->first)) {
            HRESULT hr = it->second->Restore();
            if (FAILED(hr))
                return hr;
            it = m_overflows.erase(it);
        } else {
            ++it;
        }
    }
    return S_OK;
}

HRESULT TaskbarInstance::ApplyGroups(const Settings& settings) {
    ElementQuery query;
    query.type = L"Taskbar.TaskbarFrame";
    auto frames = m_elements.Find(query);
    query.type = L"SystemTray.SystemTrayFrame";
    auto trays = m_elements.Find(query);
    std::unordered_set<ElementId> active;
    for (const auto& frame : frames) {
        ElementInfo frameInfo;
        frame.Describe(frameInfo);
        Element tray;
        for (const auto& candidate : trays) {
            ElementInfo info;
            if (SUCCEEDED(candidate.Describe(info)) && info.parent == frameInfo.parent) {
                tray = candidate;
                break;
            }
        }
        active.insert(frame.Id());
        auto found = m_groups.find(frame.Id());
        if (found != m_groups.end() && !found->second->Matches(tray)) {
            HRESULT hr = found->second->Restore();
            if (FAILED(hr)) {
                return hr;
            }
            m_groups.erase(found);
        }
        auto& group = m_groups[frame.Id()];
        if (!group) {
            group = std::make_unique<DockGroup>(m_elements, frame, tray, m_invalidate);
        }
        HRESULT hr = group->Apply(settings);
        if (FAILED(hr)) {
            Log(L"Cannot arrange Dock group", hr);
            return hr;
        }
    }
    for (auto it = m_groups.begin(); it != m_groups.end();) {
        if (!active.contains(it->first)) {
            HRESULT hr = it->second->Restore();
            if (FAILED(hr)) {
                return hr;
            }
            it = m_groups.erase(it);
        } else {
            ++it;
        }
    }
    return S_OK;
}

HRESULT TaskbarInstance::Restore() {
    if (m_applying) {
        return HRESULT_FROM_WIN32(ERROR_BUSY);
    }
    HRESULT dock = RestoreDock();
    HRESULT position = m_position.Restore();
    return FAILED(dock) ? dock : position;
}

HRESULT TaskbarInstance::RestoreDock() {
    HRESULT result = S_OK;
    for (auto& [id, surface] : m_overflows) {
        HRESULT hr = surface->Restore();
        if (FAILED(hr))
            result = hr;
    }
    for (auto& [id, group] : m_groups) {
        HRESULT hr = group->Restore();
        if (FAILED(hr)) {
            result = hr;
        }
    }
    if (FAILED(result)) {
        return result;
    }
    m_groups.clear();
    m_overflows.clear();
    result = m_properties.RestoreAll();
    if (SUCCEEDED(result)) {
        m_applied.clear();
        m_failed.clear();
        m_failures = 0;
    }
    return result;
}

unsigned TaskbarInstance::FrameCount() const {
    ElementQuery query;
    query.type = L"Taskbar.TaskbarFrame";
    return static_cast<unsigned>(m_elements.Find(query).size());
}

unsigned TaskbarInstance::StyledCount() const {
    unsigned count = 0;
    for (const auto& element : m_elements.Find()) {
        bool styled = m_properties.Contains(element.Id());
        for (const auto& [id, group] : m_groups) {
            styled |= group->Contains(element.Id());
        }
        if (auto found = m_overflows.find(element.Id()); found != m_overflows.end())
            styled |= found->second->Styled();
        count += styled;
    }
    return count;
}

}
