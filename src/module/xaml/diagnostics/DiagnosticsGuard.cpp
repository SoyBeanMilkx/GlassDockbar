#include "DiagnosticsGuard.h"
#include "module/hooks/HookManager.h"
#include <bit>
#include <cstring>

namespace glass {
namespace {

thread_local bool readingDiagnostics = false;
thread_local HKEY diagnosticsKey = nullptr;
decltype(&RegOpenKeyExW) openKey = nullptr;
decltype(&RegQueryValueExW) queryValue = nullptr;

LSTATUS WINAPI OpenKey(HKEY root, LPCWSTR path, DWORD options, REGSAM access, PHKEY key) {
    LSTATUS result = openKey(root, path, options, access, key);
    if (!readingDiagnostics || root != HKEY_LOCAL_MACHINE || !path ||
        _wcsicmp(path, L"Software\\Microsoft\\XAML\\Debug") != 0) {
        return result;
    }
    if (result != ERROR_SUCCESS) {
        result = openKey(root, L"Software", options, access, key);
    }
    if (result == ERROR_SUCCESS && key) {
        diagnosticsKey = *key;
    }
    return result;
}

LSTATUS WINAPI QueryValue(HKEY key, LPCWSTR name, LPDWORD reserved, LPDWORD type, LPBYTE data, LPDWORD size) {
    if (!readingDiagnostics || key != diagnosticsKey || !name ||
        _wcsicmp(name, L"DisableCompositionDiag") != 0) {
        return queryValue(key, name, reserved, type, data, size);
    }
    if (reserved || (data && !size)) {
        return ERROR_INVALID_PARAMETER;
    }
    if (type) {
        *type = REG_DWORD;
    }
    if (data && *size < sizeof(DWORD)) {
        *size = sizeof(DWORD);
        return ERROR_MORE_DATA;
    }
    constexpr DWORD disabled = 1;
    if (data) {
        std::memcpy(data, &disabled, sizeof(disabled));
    }
    if (size) {
        *size = sizeof(disabled);
    }
    return ERROR_SUCCESS;
}

}

HRESULT DiagnosticsGuard::Install() {
    // The pinned module retains these forwarding hooks until Explorer exits.
    static auto* hooks = new HookManager;
    static HRESULT result = [&] {
        HMODULE kernel = GetModuleHandleW(L"kernelbase.dll");
        if (!kernel) {
            return HRESULT_FROM_WIN32(GetLastError());
        }
        auto target = GetProcAddress(kernel, "RegOpenKeyExW");
        HRESULT hr = hooks->Add(std::bit_cast<void*>(target), std::bit_cast<void*>(&OpenKey),
                                reinterpret_cast<void**>(&openKey));
        if (FAILED(hr)) {
            return hr;
        }
        target = GetProcAddress(kernel, "RegQueryValueExW");
        hr = hooks->Add(std::bit_cast<void*>(target), std::bit_cast<void*>(&QueryValue),
                        reinterpret_cast<void**>(&queryValue));
        return hr;
    }();
    return result;
}

DiagnosticsGuard::DiagnosticsGuard() : m_previous(readingDiagnostics) {
    readingDiagnostics = true;
    diagnosticsKey = nullptr;
}

DiagnosticsGuard::~DiagnosticsGuard() {
    readingDiagnostics = m_previous;
    diagnosticsKey = nullptr;
}

}
