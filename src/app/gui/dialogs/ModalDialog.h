#pragma once
#include "theme/SettingsTheme.h"
#include "controls/PaintBuffer.h"
#include <exception>

namespace glass::gui {
class ModalDialog {
public:
    virtual ~ModalDialog() = default;
    INT_PTR Run(HWND owner, const wchar_t* title, int width, int height);

protected:
    HWND window = nullptr;
    SettingsTheme theme;
    HWND Add(const wchar_t* type, const wchar_t* text, int id, DWORD style = 0);
    void Button(const wchar_t* text, int id, bool primary = false);
    void Place(int id, RECT area);
    RECT Rect(int x, int y, int width, int height) const;
    RECT Bounds() const;
    virtual void Create() = 0;
    virtual void Layout() = 0;
    virtual void Paint(HDC dc) = 0;
    virtual void Command(int id, int notification);
    virtual bool Message(UINT, WPARAM, LPARAM) {
        return false;
    }

private:
    static INT_PTR CALLBACK Procedure(HWND, UINT, WPARAM, LPARAM) noexcept;
    void Initialize(HWND handle);
    void Render(HDC dc);
    controls::PaintBuffer m_buffer;
    std::exception_ptr m_error;
    HWND m_owner = nullptr;
    const wchar_t* m_title = nullptr;
    int m_width = 0, m_height = 0;
    bool m_ready = false;
};
}
