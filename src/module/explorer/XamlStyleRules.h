#pragma once

#include <string>
#include <unordered_map>
#include <vector>
#include <windows.h>
#include <wrl/client.h>
#include <xamlom.h>

namespace glass::explorer {
struct XamlNode {
    InstanceHandle parent = 0;
    std::wstring type, name;
    Microsoft::WRL::ComPtr<IVisualTreeService2> tree;
};
using XamlNodes = std::unordered_map<InstanceHandle, XamlNode>;

struct XamlStyle {
    const wchar_t* property;
    const wchar_t* value = nullptr;
};

bool IsStyleCandidate(const XamlNode& node);
std::vector<XamlStyle> StylesFor(InstanceHandle handle, const XamlNodes& nodes);
}
