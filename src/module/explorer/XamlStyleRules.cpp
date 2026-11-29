#include "XamlStyleRules.h"
#include <string_view>

namespace glass::explorer {
namespace {
constexpr std::wstring_view backgrounds[]{
    L"CommandBarControlRootGrid", L"FileExplorerCommandBar", L"FileExplorerSecondaryCommandBar",
    L"NavigationBarControlGrid",  L"HomeViewRootGrid",       L"GalleryRootGrid",
    L"DetailsViewControlRootGrid"};

bool IsBackground(std::wstring_view name) {
    for (auto value : backgrounds)
        if (name == value)
            return true;
    return false;
}

bool CommandBarBackground(const XamlNode& element, const XamlNodes& nodes) {
    if (!element.type.ends_with(L".Grid"))
        return false;
    auto parent = nodes.find(element.parent);
    if (parent == nodes.end())
        return false;
    if (parent->second.type == L"FileExplorerExtensions.CommandBarControl" ||
        parent->second.type == L"FileExplorerExtensions.CommandBarControl_Wave1")
        return true;
    if (element.name == L"ContentRoot" && parent->second.name == L"LayoutRoot" &&
        parent->second.type.ends_with(L".Grid"))
        parent = nodes.find(parent->second.parent);
    else if (element.name != L"LayoutRoot")
        return false;
    return parent != nodes.end() && parent->second.type.ends_with(L".CommandBar") &&
           (parent->second.name == L"FileExplorerCommandBar" ||
            parent->second.name == L"FileExplorerSecondaryCommandBar");
}
}

bool IsStyleCandidate(const XamlNode& node) {
    return IsBackground(node.name) || node.name == L"PART_LayoutRoot" || node.name == L"NormalModeGrid" ||
           node.name == L"BorderElement" || node.name == L"TabContainer" || node.name == L"RootGrid" ||
           node.type.ends_with(L".Grid") || node.type.ends_with(L".Canvas") ||
           node.type.ends_with(L".ItemsView") || node.type.ends_with(L".ScrollPresenter") ||
           node.type.ends_with(L".ScrollViewer");
}

std::vector<XamlStyle> StylesFor(InstanceHandle handle, const XamlNodes& nodes) {
    auto found = nodes.find(handle);
    if (found == nodes.end())
        return {};
    const auto& element = found->second;
    auto parent = nodes.find(element.parent);
    if (IsBackground(element.name) || CommandBarBackground(element, nodes))
        return {{L"Background"}};
    if (element.type.ends_with(L".Grid") && parent != nodes.end() &&
        parent->second.type == L"FileExplorerExtensions.GalleryViewControl")
        return {{L"Background"}};
    for (unsigned depth = 0; handle && depth < 32; ++depth) {
        auto ancestor = nodes.find(handle);
        if (ancestor == nodes.end())
            break;
        const auto& node = ancestor->second;
        if (node.type == L"FileExplorerExtensions.GalleryViewControl" &&
            (element.type.ends_with(L".ItemsView") || element.type.ends_with(L".ScrollPresenter") ||
             element.type.ends_with(L".ScrollViewer")))
            return {{L"Background"}};
        if ((element.name == L"PART_LayoutRoot" || element.name == L"NormalModeGrid") &&
            node.type == L"FileExplorerExtensions.AddressBarControl")
            return {{L"Background"}};
        if (element.name == L"BorderElement" && node.name == L"FileExplorerSearchBox")
            return {{L"Opacity", L"0.001"}};
        if (node.type.ends_with(L".TabViewItem")) {
            if (element.type.ends_with(L".Canvas") && parent != nodes.end() &&
                parent->second.name == L"LayoutRoot")
                return {{L"Opacity", L"0.20"}};
            if (element.name == L"TabContainer")
                return {{L"Background"}};
        }
        if (element.name == L"RootGrid" &&
            (node.name == L"FileExplorerCommandBar" || node.name == L"FileExplorerSecondaryCommandBar"))
            return {{L"Background"}};
        handle = node.parent;
    }
    return {};
}
}
