#pragma once
#include <memory>
#include <windows.h>
namespace Gdiplus {
class Bitmap;
}

namespace glass::gui::preview {
class PreviewBackground {
public:
    PreviewBackground();
    ~PreviewBackground();
    void Reload();
    bool Draw(HWND window, HDC target, RECT bounds, float sceneScale);
    unsigned Revision() const {
        return m_revision;
    }

private:
    std::unique_ptr<Gdiplus::Bitmap> m_wallpaper, m_frame;
    RECT m_monitor{};
    float m_scale = 0;
    unsigned m_revision = 0;
};
} // namespace glass::gui::preview
