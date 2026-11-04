#pragma once

#include "DockGroup.h"
#include "DockLayout.h"
#include "OverflowSurface.h"
#include "TaskbarPosition.h"
#include "module/elements/ElementRegistry.h"
#include "module/elements/PropertyStore.h"
#include <unordered_map>
#include <unordered_set>

namespace glass {

class TaskbarInstance {
public:
    static bool IsRootType(std::wstring_view type);
    explicit TaskbarInstance(ElementRegistry& elements, std::function<void()> invalidate = {});
    ~TaskbarInstance();
    TaskbarInstance(const TaskbarInstance&) = delete;
    TaskbarInstance& operator=(const TaskbarInstance&) = delete;
    HRESULT Apply(const Settings& settings, bool dockEnabled = true);
    HRESULT Restore();
    unsigned FrameCount() const;
    unsigned StyledCount() const;
    unsigned Failures() const {
        return m_failures;
    }

private:
    ElementRole Role(const Element& element) const;
    void OnChanged(ElementChange change, const Element& element);
    HRESULT ApplyDock(const Settings& settings);
    HRESULT RestoreDock();
    HRESULT ApplyGroups(const Settings& settings);
    HRESULT ApplyOverflows(const Settings& settings);
    ElementRegistry& m_elements;
    PropertyStore m_properties;
    std::uint64_t m_subscription;
    std::unordered_map<ElementId, ElementRole> m_applied;
    std::unordered_set<ElementId> m_failed;
    unsigned m_failures = 0;
    bool m_applying = false;
    std::function<void()> m_invalidate;
    std::unordered_map<ElementId, std::unique_ptr<DockGroup>> m_groups;
    std::unordered_map<ElementId, std::unique_ptr<OverflowSurface>> m_overflows;
    TaskbarPosition m_position;
};

}
