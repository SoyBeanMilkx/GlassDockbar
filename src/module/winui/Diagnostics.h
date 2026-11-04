#pragma once
#include <windows.h>
#include <xamlom.h>

namespace glass::winui {
using WatcherFactory = IVisualTreeServiceCallback2* (*)(IVisualTreeService2*);
HRESULT Connect(HMODULE module, WatcherFactory factory);
void Refresh(HMODULE module);
void Disconnect(WatcherFactory factory);
HRESULT ClassObject(REFCLSID clsid, REFIID id, void** value);
}
