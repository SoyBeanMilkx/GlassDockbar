#pragma once

#include "XamlValue.h"
#include <atomic>
#include <functional>
#include <memory>

namespace glass {

struct CallbackState {
    std::function<HRESULT()> action;
};

class Callback final : public IUnknown {
public:
    Callback(REFIID id, std::shared_ptr<CallbackState> state) : m_id(id), m_state(std::move(state)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** value) override {
        if (!value) {
            return E_POINTER;
        }
        *value = nullptr;
        if (id == IID_IUnknown || id == m_id) {
            *value = static_cast<IUnknown*>(this);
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
    virtual HRESULT STDMETHODCALLTYPE Invoke(IInspectable*, IInspectable*) noexcept {
        try {
            auto action = m_state->action;
            return action ? action() : S_OK;
        } catch (...) {
            return E_FAIL;
        }
    }

private:
    std::atomic<ULONG> m_references{1};
    IID m_id;
    std::shared_ptr<CallbackState> m_state;
};

}
