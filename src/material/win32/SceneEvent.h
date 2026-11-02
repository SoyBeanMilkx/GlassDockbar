#pragma once
#include "SurfaceHost.h"
#include <windows.h>

namespace glass::material::win32 {

inline bool ChangesScene(DWORD event, HWND window, LONG object, LONG child) {
    if (!window || GetPropW(window, MaterialHostProperty))
        return false;
    if (event == EVENT_SYSTEM_FOREGROUND)
        return true;
    // Top-level Z-order changes are reported on the desktop's child collection.
    if (event == EVENT_OBJECT_REORDER && window == GetDesktopWindow())
        return true;
    if (object != OBJID_WINDOW || child != CHILDID_SELF)
        return false;
    if (event == EVENT_OBJECT_DESTROY)
        return true;
    return (event == EVENT_OBJECT_CREATE || event == EVENT_OBJECT_SHOW || event == EVENT_OBJECT_HIDE ||
            event == EVENT_OBJECT_REORDER || event == EVENT_OBJECT_LOCATIONCHANGE ||
            event == EVENT_OBJECT_CLOAKED || event == EVENT_OBJECT_UNCLOAKED) &&
           GetAncestor(window, GA_ROOT) == window;
}

}
