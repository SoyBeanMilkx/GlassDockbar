#pragma once

#include "module/elements/Element.h"
#include <vector>

namespace glass {

class GridLayout {
public:
    ~GridLayout();
    GridLayout() = default;
    GridLayout(const GridLayout&) = delete;
    GridLayout& operator=(const GridLayout&) = delete;
    static HRESULT Supports(const Element& element, bool& supported);
    HRESULT Apply(const Element& grid, const std::vector<std::wstring>& columns,
                  const std::vector<std::wstring>& rows = {});
    HRESULT Restore();

private:
    struct DefinitionList {
        ComPtr<IInspectable> collection;
        std::vector<ComPtr<IInspectable>> original;
    };
    HRESULT Replace(DefinitionList& list, IInspectable* collection, bool columns,
                    const std::vector<std::wstring>& lengths);
    DefinitionList m_columns;
    DefinitionList m_rows;
};

}
