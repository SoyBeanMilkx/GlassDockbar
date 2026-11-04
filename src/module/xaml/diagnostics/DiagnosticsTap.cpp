#include "module/xaml/XamlValue.h"
#include <Protocol.h>
#include "module/Module.h"
#include <atomic>
#include <new>
#include <ocidl.h>

namespace glass {
namespace {

class DiagnosticsTap final : public IObjectWithSite {
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** value) override {
        if (!value) {
            return E_POINTER;
        }
        *value = nullptr;
        if (id == IID_IUnknown || id == IID_IObjectWithSite) {
            *value = static_cast<IObjectWithSite*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++m_references;
    }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG count = --m_references;
        if (!count) {
            delete this;
        }
        return count;
    }
    HRESULT STDMETHODCALLTYPE SetSite(IUnknown* site) override {
        if (!site) {
            return S_OK;
        }
        try {
            m_site = site;
            return StartModule(site);
        } catch (...) {
            return E_FAIL;
        }
    }
    HRESULT STDMETHODCALLTYPE GetSite(REFIID id, void** value) override {
        if (!value) {
            return E_POINTER;
        }
        *value = nullptr;
        return m_site ? m_site->QueryInterface(id, value) : E_FAIL;
    }

private:
    std::atomic<ULONG> m_references{1};
    ComPtr<IUnknown> m_site;
};

class TapFactory final : public IClassFactory {
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** value) override {
        if (!value) {
            return E_POINTER;
        }
        *value = nullptr;
        if (id == IID_IUnknown || id == IID_IClassFactory) {
            *value = static_cast<IClassFactory*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++m_references;
    }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG count = --m_references;
        if (!count) {
            delete this;
        }
        return count;
    }
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer, REFIID id, void** value) override {
        if (!value) {
            return E_POINTER;
        }
        *value = nullptr;
        if (outer) {
            return CLASS_E_NOAGGREGATION;
        }
        auto* tap = new (std::nothrow) DiagnosticsTap;
        if (!tap) {
            return E_OUTOFMEMORY;
        }
        HRESULT result = tap->QueryInterface(id, value);
        tap->Release();
        return result;
    }
    HRESULT STDMETHODCALLTYPE LockServer(BOOL) override {
        return S_OK;
    }

private:
    std::atomic<ULONG> m_references{1};
};

}
}

extern "C" HRESULT WINAPI DllGetClassObject(REFCLSID clsid, REFIID id, void** value) {
    if (!value) {
        return E_POINTER;
    }
    *value = nullptr;
    if (clsid != glass::TapClsid) {
        return CLASS_E_CLASSNOTAVAILABLE;
    }
    auto* factory = new (std::nothrow) glass::TapFactory;
    if (!factory) {
        return E_OUTOFMEMORY;
    }
    HRESULT result = factory->QueryInterface(id, value);
    factory->Release();
    return result;
}

extern "C" HRESULT WINAPI DllCanUnloadNow() {
    return S_FALSE;
}
