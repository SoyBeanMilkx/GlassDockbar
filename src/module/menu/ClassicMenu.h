#pragma once
#include <memory>
#include <unordered_map>
#include <windows.h>

namespace glass::menu {
class ClassicMenu {
public:
    explicit ClassicMenu(HWND desktop);
    ~ClassicMenu();
    void Observe(const CWPSTRUCT& call);
    bool Dispatch(UINT message, WPARAM argument);

private:
    struct Popup;
    void Sync(HWND window);
    HWND m_desktop;
    std::unordered_map<HWND, std::shared_ptr<Popup>> m_popups;
};
}
