#pragma once

#include "SizeObserver.h"

namespace glass {

class ContentScale {
public:
    ~ContentScale();
    HRESULT Attach(const Element& element, std::function<void()> invalidate);
    HRESULT Apply(double height);
    HRESULT Restore();

private:
    struct Vector {
        float x, y, z;
    };
    Element m_element;
    ComPtr<IInspectable> m_visual;
    SizeObserver m_size;
    Vector m_scale{}, m_center{};
    ElementSize m_measured;
    double m_height = -1;
};

}
