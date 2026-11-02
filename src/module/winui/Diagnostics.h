#pragma once
#include <windows.h>
#include <xamlom.h>

namespace glass::winui {
using WatcherFactory = IVisualTreeServiceCallback2* (*)(IVisualTreeService2*);
void Connect(HMODULE module, REFCLSID tap, WatcherFactory factory);
void Refresh(HMODULE module);
void Disconnect();
HRESULT ClassObject(REFCLSID clsid, REFIID id, void** value);
}
