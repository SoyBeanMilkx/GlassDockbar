#include "Diagnostics.h"
#include <ExplorerProtocol.h>
#include <bit>
#include <filesystem>

namespace glass::winui {
namespace {
struct Connection {
    HMODULE module = nullptr;
    decltype(&Connect) connect = nullptr;
    decltype(&Disconnect) disconnect = nullptr;
    decltype(&Refresh) refresh = nullptr;
    HRESULT result = E_FAIL;

    Connection() {
        HMODULE self = nullptr;
        wchar_t path[32768]{};
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                reinterpret_cast<LPCWSTR>(&Connect), &self) ||
            !GetModuleFileNameW(self, path, std::size(path))) {
            result = HRESULT_FROM_WIN32(GetLastError());
            return;
        }
        auto broker = std::filesystem::path(path).parent_path() / explorer::ModuleName;
        module = LoadLibraryExW(broker.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (!module) {
            result = HRESULT_FROM_WIN32(GetLastError());
            return;
        }
        connect = std::bit_cast<decltype(connect)>(GetProcAddress(module, "GlassConnectXaml"));
        disconnect = std::bit_cast<decltype(disconnect)>(GetProcAddress(module, "GlassDisconnectXaml"));
        refresh = std::bit_cast<decltype(refresh)>(GetProcAddress(module, "GlassRefreshXaml"));
        result = connect && disconnect && refresh ? S_OK : HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    }
    ~Connection() {
        if (module)
            FreeLibrary(module);
    }
};
Connection& Shared() {
    static Connection connection;
    return connection;
}
}

HRESULT Connect(HMODULE, WatcherFactory factory) {
    auto& connection = Shared();
    return FAILED(connection.result) ? connection.result : connection.connect(connection.module, factory);
}
void Disconnect(WatcherFactory factory) {
    auto& connection = Shared();
    if (SUCCEEDED(connection.result))
        connection.disconnect(factory);
}
void Refresh(HMODULE) {
    auto& connection = Shared();
    if (SUCCEEDED(connection.result))
        connection.refresh(connection.module);
}
}
