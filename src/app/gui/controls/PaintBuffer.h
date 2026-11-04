#pragma once
#include <algorithm>
#include <windows.h>

namespace glass::gui::controls {
class PaintBuffer {
public:
    PaintBuffer() = default;
    PaintBuffer(const PaintBuffer&) = delete;
    PaintBuffer& operator=(const PaintBuffer&) = delete;
    ~PaintBuffer() {
        if (m_dc)
            SelectObject(m_dc, m_original);
        if (m_bitmap)
            DeleteObject(m_bitmap);
        if (m_dc)
            DeleteDC(m_dc);
    }
    HDC Ensure(HDC source, int width, int height) {
        if (width <= 0 || height <= 0)
            return nullptr;
        if (m_bitmap && width <= m_width && height <= m_height)
            return m_dc;
        width = std::max(m_width, (width + 63) / 64 * 64);
        height = std::max(m_height, (height + 63) / 64 * 64);
        if (!m_dc)
            m_dc = CreateCompatibleDC(source);
        if (!m_dc)
            return nullptr;
        HBITMAP next = CreateCompatibleBitmap(source, width, height);
        if (!next)
            return nullptr;
        auto previous = SelectObject(m_dc, next);
        if (m_bitmap)
            DeleteObject(m_bitmap);
        else
            m_original = previous;
        m_bitmap = next;
        m_width = width;
        m_height = height;
        return m_dc;
    }

private:
    HDC m_dc = nullptr;
    HBITMAP m_bitmap = nullptr;
    HGDIOBJ m_original = nullptr;
    int m_width = 0, m_height = 0;
};
}
