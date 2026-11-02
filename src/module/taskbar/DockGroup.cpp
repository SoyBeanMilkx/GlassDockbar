#include "DockGroup.h"
#include "DockLayout.h"
#include "utils/Logging.h"
#include <algorithm>
#include <cmath>

namespace glass {

DockGroup::DockGroup(ElementRegistry &elements, Element frame, Element tray,
                     std::function<void()> invalidate)
    : m_elements(elements), m_frame(std::move(frame)), m_tray(std::move(tray)),
      m_invalidate(std::move(invalidate)), m_trayLayout(elements, m_invalidate), m_surface(m_invalidate),
      m_weather(elements, m_invalidate) {}

DockGroup::~DockGroup() { Restore(); }

bool DockGroup::Matches(const Element &tray) const {
    ElementInfo frameInfo, trayInfo, current, rootInfo;
    if (!tray.Id() && !m_tray.Id() && SUCCEEDED(m_frame.Describe(frameInfo))) {
        return frameInfo.parent == m_parent.Id();
    }
    return tray.Id() == m_tray.Id() && SUCCEEDED(m_frame.Describe(frameInfo)) &&
           SUCCEEDED(m_tray.Describe(trayInfo)) && SUCCEEDED(m_parent.Describe(current)) &&
           SUCCEEDED(m_trayRoot.Describe(rootInfo)) && m_elements.HasAncestor(rootInfo.id, m_tray.Id()) &&
           frameInfo.parent == current.id && trayInfo.parent == current.id;
}

HRESULT DockGroup::Set(const Element &element, const std::wstring &property, const std::wstring &value,
                       bool objectValue) {
    HRESULT hr = m_properties.Ensure(element, property, value, objectValue);
    if (FAILED(hr)) {
        Log(L"Dock group property: " + property, hr);
    }
    return hr;
}

HRESULT DockGroup::Initialize() {
    ElementInfo frameInfo, trayInfo;
    HRESULT hr = m_frame.Describe(frameInfo);
    if (SUCCEEDED(hr) && m_tray.Id()) {
        hr = m_tray.Describe(trayInfo);
    }
    if (FAILED(hr) || (m_tray.Id() && (!frameInfo.parent || frameInfo.parent != trayInfo.parent))) {
        return FAILED(hr) ? hr : E_INVALIDARG;
    }
    m_parent = m_elements.Get(frameInfo.parent);
    if (!m_tray.Id()) {
        hr = m_frameSize.Attach(m_frame, m_invalidate);
        if (SUCCEEDED(hr) && m_parent.Id()) {
            hr = m_parentSize.Attach(m_parent, m_invalidate);
        }
        m_initialized = SUCCEEDED(hr);
        return hr;
    }
    ElementQuery query;
    query.ancestor = m_tray.Id();
    query.name = L"SystemTrayFrameGrid";
    auto roots = m_elements.Find(query);
    if (roots.empty()) {
        return HRESULT_FROM_WIN32(ERROR_NOT_READY);
    }
    m_trayRoot = roots.front();
    hr = m_parentLayout.Apply(m_parent, {L"*", L"Auto", std::to_wstring(DockSectionGap), L"Auto", L"*"});
    if (SUCCEEDED(hr)) {
        hr = m_parentSize.Attach(m_parent, m_invalidate);
    }
    if (SUCCEEDED(hr)) {
        hr = m_frameSize.Attach(m_frame, m_invalidate);
    }
    if (SUCCEEDED(hr)) {
        hr = m_traySize.Attach(m_tray, m_invalidate);
    }
    m_initialized = SUCCEEDED(hr);
    return hr;
}

HRESULT DockGroup::Arrange() {
    if (!m_tray.Id()) {
        return S_OK;
    }
    HRESULT hr = Set(m_frame, L"Grid.Column", L"1");
    if (SUCCEEDED(hr)) {
        hr = Set(m_tray, L"Grid.Column", L"3");
    }
    if (SUCCEEDED(hr)) {
        hr = Set(m_tray, L"FrameworkElement.HorizontalAlignment", L"Left");
    }
    return FAILED(hr) ? hr : Set(m_tray, L"FrameworkElement.Margin", L"0");
}

void DockGroup::OnChanged(ElementChange change, const Element &element) {
    m_weather.OnChanged(change, element);
    m_trayLayout.OnChanged(change, element);
    ElementInfo info;
    if (SUCCEEDED(element.Describe(info)) && info.type == L"Taskbar.AugmentedEntryPointButton") {
        m_weatherResult = S_OK;
    }
    if (change != ElementChange::Added) {
        m_properties.Retire(element);
    }
}

HRESULT DockGroup::Apply(const Settings &settings) {
    HRESULT hr = m_initialized ? S_OK : Initialize();
    if (FAILED(hr)) {
        return hr;
    }
    hr = m_properties.RestoreRetired();
    if (SUCCEEDED(hr)) {
        hr = Arrange();
    }
    if (FAILED(hr)) {
        return hr;
    }
    ElementSize frameSize, traySize, parentSize;
    m_frame.Size(frameSize);
    m_tray.Size(traySize);
    m_parent.Size(parentSize);
    TrayMetrics metrics;
    metrics.height = std::max(32.0, frameSize.height - settings.bottomGap);
    if (m_tray.Id()) {
        hr = m_surface.Apply(m_parent, m_trayRoot, settings, metrics.height);
        if (FAILED(hr)) {
            return hr;
        }
        if (SUCCEEDED(m_weatherResult)) {
            m_weatherResult = m_weather.Apply(m_frame, m_trayRoot, metrics.clock);
            if (FAILED(m_weatherResult)) {
                Log(L"Compact weather unavailable; keeping native weather", m_weatherResult);
            }
        }
        if (FAILED(m_weatherResult)) {
            hr = m_weather.Restore();
            if (FAILED(hr)) {
                return hr;
            }
        }
        hr = m_trayLayout.Apply(m_trayRoot, metrics);
        if (FAILED(hr)) {
            return hr;
        }
    }
    double gap = m_tray.Id() ? DockSectionGap : 0;
    if (parentSize.width > 0) {
        double available = std::max(160.0, parentSize.width - traySize.width - gap - 2 * settings.padding);
        hr = Set(m_frame, L"FrameworkElement.MaxWidth", std::to_wstring(std::floor(available)));
        if (FAILED(hr)) {
            return hr;
        }
    }
    ElementQuery query;
    query.ancestor = m_frame.Id();
    query.name = L"BackgroundFill";
    for (const auto &background : m_elements.Find(query)) {
        ElementInfo info;
        background.Describe(info);
        bool taskbarBackground = false;
        for (unsigned depth = 0; info.parent && depth < 16; ++depth) {
            if (FAILED(m_elements.Get(info.parent).Describe(info))) {
                break;
            }
            if (info.type == L"Taskbar.TaskbarBackground") {
                taskbarBackground = true;
                break;
            }
        }
        if (!taskbarBackground) {
            continue;
        }
        if (m_tray.Id()) {
            hr = Set(background, L"UIElement.Visibility", L"Collapsed");
        } else {
            auto margin = std::to_wstring(-settings.padding) + L",0," + std::to_wstring(-settings.padding) +
                          L"," + std::to_wstring(settings.bottomGap);
            hr = Set(background, L"FrameworkElement.Margin", margin);
        }
        if (FAILED(hr)) {
            return hr;
        }
    }
    auto controls = m_elements.Find({L"", L"ControlCenterButton", m_trayRoot.Id()});
    m_surface.Anchor(controls.empty() ? Element{} : controls.front());
    return S_OK;
}

HRESULT DockGroup::Restore() {
    m_parentSize.Reset();
    m_frameSize.Reset();
    m_traySize.Reset();
    HRESULT tray = m_trayLayout.Restore();
    HRESULT result = m_weather.Restore();
    if (FAILED(tray)) {
        result = tray;
    }
    HRESULT surface = m_surface.Restore();
    if (FAILED(surface)) {
        result = surface;
    }
    HRESULT restored = m_properties.RestoreAll();
    if (FAILED(restored)) {
        result = restored;
    }
    HRESULT layout = m_parentLayout.Restore();
    if (FAILED(layout)) {
        result = layout;
    }
    if (SUCCEEDED(result)) {
        m_weatherResult = S_OK;
        m_initialized = false;
    }
    return result;
}

} // namespace glass
