// ============================================================================
// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/f2975fac53da
// Free non-commercial sharing & derivative works are permitted ONLY if 100%
// free with full MoonKnight / Venompool888 attribution preserved. Commercial
// use, monetization, resale, paid bundling, or removing author attribution
// (manually or via automated/AI tools) is strictly prohibited.
// See LICENSE and NOTICE in the repository root.
// ============================================================================
#pragma once

#include "moonknight_venompool_provenance.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <unknwn.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace nrfw {

namespace wv2_abi {

// Official Microsoft Edge WebView2 IIDs (verified against WebView2.idl / go-webview2)
inline constexpr GUID kIID_ICoreWebView2Environment =
    {0xb96d755e, 0x0319, 0x4e92, {0xa2, 0x96, 0x23, 0x43, 0x6f, 0x46, 0xa1, 0xfc}};
inline constexpr GUID kIID_ICoreWebView2Controller =
    {0x4d00c0d1, 0x9434, 0x4eb6, {0x80, 0x78, 0x86, 0x97, 0xa5, 0x60, 0x33, 0x4f}};
inline constexpr GUID kIID_ICoreWebView2Controller2 =
    {0xc979903e, 0xd4ca, 0x4228, {0x92, 0xeb, 0x47, 0xee, 0x3f, 0xa9, 0x6e, 0xab}};
inline constexpr GUID kIID_ICoreWebView2 =
    {0x76eceacb, 0x0462, 0x4d94, {0xac, 0x83, 0x42, 0x3a, 0x67, 0x93, 0x77, 0x5e}};
inline constexpr GUID kIID_ICoreWebView2Settings =
    {0xe562e4f0, 0xd7fa, 0x43ac, {0x8d, 0x71, 0xc0, 0x51, 0x50, 0x49, 0x9f, 0x00}};
inline constexpr GUID kIID_ICoreWebView2CreateEnvironmentCompletedHandler =
    {0x4e8a3389, 0xc9d8, 0x4bd2, {0xb6, 0xb5, 0x12, 0x4f, 0xee, 0x6c, 0xc1, 0x4d}};
inline constexpr GUID kIID_ICoreWebView2CreateControllerCompletedHandler =
    {0x6c4819f3, 0xc9b7, 0x4260, {0x81, 0x27, 0xc9, 0xf5, 0xbd, 0xe7, 0xf6, 0x8c}};
inline constexpr GUID kIID_ICoreWebView2NewWindowRequestedEventHandler =
    {0xd4c185fe, 0xc81c, 0x4989, {0x97, 0xaf, 0x2d, 0x3f, 0xa7, 0xab, 0x56, 0x51}};
inline constexpr GUID kIID_ICoreWebView2NewWindowRequestedEventArgs =
    {0x34acb11c, 0xfc37, 0x4418, {0x91, 0x32, 0xf9, 0xc2, 0x1d, 0x1e, 0xaf, 0xb9}};

struct EventRegistrationToken {
    int64_t value = 0;
};

struct CoreWebView2Color {
    BYTE A = 255;
    BYTE R = 0;
    BYTE G = 0;
    BYTE B = 0;
};
static_assert(sizeof(CoreWebView2Color) == 4, "CoreWebView2Color must be 4 bytes");

struct ICoreWebView2;
struct ICoreWebView2Controller;
struct ICoreWebView2Controller2;
struct ICoreWebView2Environment;
struct ICoreWebView2Settings;
struct ICoreWebView2NewWindowRequestedEventArgs;

struct ICoreWebView2CreateControllerCompletedHandler : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Invoke(HRESULT errorCode, ICoreWebView2Controller* createdController) = 0;
};

struct ICoreWebView2CreateEnvironmentCompletedHandler : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Invoke(HRESULT errorCode, ICoreWebView2Environment* createdEnvironment) = 0;
};

struct ICoreWebView2NewWindowRequestedEventHandler : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2* sender, ICoreWebView2NewWindowRequestedEventArgs* args) = 0;
};

struct ICoreWebView2ExecuteScriptCompletedHandler : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Invoke(HRESULT errorCode, LPCWSTR resultObjectAsJson) = 0;
};

struct ICoreWebView2NewWindowRequestedEventArgs : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE get_Uri(LPWSTR* uri) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_NewWindow(ICoreWebView2* newWindow) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_NewWindow(ICoreWebView2** newWindow) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Handled(BOOL handled) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Handled(BOOL* handled) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsUserInitiated(BOOL* isUserInitiated) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDeferral(IUnknown** deferral) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_WindowFeatures(IUnknown** value) = 0;
};

struct ICoreWebView2Settings : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE get_IsScriptEnabled(BOOL* isScriptEnabled) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsScriptEnabled(BOOL isScriptEnabled) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsWebMessageEnabled(BOOL* isWebMessageEnabled) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsWebMessageEnabled(BOOL isWebMessageEnabled) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AreDefaultScriptDialogsEnabled(BOOL* enabled) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_AreDefaultScriptDialogsEnabled(BOOL enabled) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsStatusBarEnabled(BOOL* enabled) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsStatusBarEnabled(BOOL enabled) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AreDevToolsEnabled(BOOL* enabled) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_AreDevToolsEnabled(BOOL enabled) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AreDefaultContextMenusEnabled(BOOL* enabled) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_AreDefaultContextMenusEnabled(BOOL enabled) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AreHostObjectsAllowed(BOOL* allowed) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_AreHostObjectsAllowed(BOOL allowed) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsZoomControlEnabled(BOOL* enabled) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsZoomControlEnabled(BOOL enabled) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsBuiltInErrorPageEnabled(BOOL* enabled) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsBuiltInErrorPageEnabled(BOOL enabled) = 0;
};

struct ICoreWebView2Environment : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE CreateCoreWebView2Controller(
        HWND parentWindow,
        ICoreWebView2CreateControllerCompletedHandler* handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateWebResourceResponse(
        IUnknown* content, int statusCode, LPCWSTR reasonPhrase, LPCWSTR headers, IUnknown** response) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BrowserVersionString(LPWSTR* versionInfo) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_NewBrowserVersionAvailable(IUnknown* handler, EventRegistrationToken* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_NewBrowserVersionAvailable(EventRegistrationToken token) = 0;
};

struct ICoreWebView2Controller : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE get_IsVisible(BOOL* isVisible) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_IsVisible(BOOL isVisible) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Bounds(RECT* bounds) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Bounds(RECT bounds) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ZoomFactor(double* zoomFactor) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_ZoomFactor(double zoomFactor) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_ZoomFactorChanged(IUnknown* handler, EventRegistrationToken* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_ZoomFactorChanged(EventRegistrationToken token) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetBoundsAndZoomFactor(RECT bounds, double zoomFactor) = 0;
    virtual HRESULT STDMETHODCALLTYPE MoveFocus(int reason) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_MoveFocusRequested(IUnknown* handler, EventRegistrationToken* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_MoveFocusRequested(EventRegistrationToken token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_GotFocus(IUnknown* handler, EventRegistrationToken* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_GotFocus(EventRegistrationToken token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_LostFocus(IUnknown* handler, EventRegistrationToken* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_LostFocus(EventRegistrationToken token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_AcceleratorKeyPressed(IUnknown* handler, EventRegistrationToken* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_AcceleratorKeyPressed(EventRegistrationToken token) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ParentWindow(HWND* parentWindow) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_ParentWindow(HWND parentWindow) = 0;
    virtual HRESULT STDMETHODCALLTYPE NotifyParentWindowPositionChanged() = 0;
    virtual HRESULT STDMETHODCALLTYPE Close() = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CoreWebView2(ICoreWebView2** coreWebView2) = 0;
};

struct ICoreWebView2Controller2 : public ICoreWebView2Controller {
    virtual HRESULT STDMETHODCALLTYPE get_DefaultBackgroundColor(CoreWebView2Color* backgroundColor) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_DefaultBackgroundColor(CoreWebView2Color backgroundColor) = 0;
};

struct ICoreWebView2 : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE get_Settings(ICoreWebView2Settings** settings) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Source(LPWSTR* uri) = 0;
    virtual HRESULT STDMETHODCALLTYPE Navigate(LPCWSTR uri) = 0;
    virtual HRESULT STDMETHODCALLTYPE NavigateToString(LPCWSTR htmlContent) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_NavigationStarting(IUnknown* handler, EventRegistrationToken* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_NavigationStarting(EventRegistrationToken token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_ContentLoading(IUnknown* handler, EventRegistrationToken* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_ContentLoading(EventRegistrationToken token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_SourceChanged(IUnknown* handler, EventRegistrationToken* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_SourceChanged(EventRegistrationToken token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_HistoryChanged(IUnknown* handler, EventRegistrationToken* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_HistoryChanged(EventRegistrationToken token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_NavigationCompleted(IUnknown* handler, EventRegistrationToken* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_NavigationCompleted(EventRegistrationToken token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_FrameNavigationStarting(IUnknown* handler, EventRegistrationToken* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_FrameNavigationStarting(EventRegistrationToken token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_FrameNavigationCompleted(IUnknown* handler, EventRegistrationToken* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_FrameNavigationCompleted(EventRegistrationToken token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_ScriptDialogOpening(IUnknown* handler, EventRegistrationToken* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_ScriptDialogOpening(EventRegistrationToken token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_PermissionRequested(IUnknown* handler, EventRegistrationToken* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_PermissionRequested(EventRegistrationToken token) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_ProcessFailed(IUnknown* handler, EventRegistrationToken* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_ProcessFailed(EventRegistrationToken token) = 0;
    virtual HRESULT STDMETHODCALLTYPE AddScriptToExecuteOnDocumentCreated(LPCWSTR javaScript, IUnknown* handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE RemoveScriptToExecuteOnDocumentCreated(LPCWSTR id) = 0;
    virtual HRESULT STDMETHODCALLTYPE ExecuteScript(LPCWSTR javaScript, ICoreWebView2ExecuteScriptCompletedHandler* handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE CapturePreview(int imageFormat, IUnknown* imageStream, IUnknown* handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE Reload() = 0;
    virtual HRESULT STDMETHODCALLTYPE PostWebMessageAsJson(LPCWSTR webMessageAsJson) = 0;
    virtual HRESULT STDMETHODCALLTYPE PostWebMessageAsString(LPCWSTR webMessageAsString) = 0;
    virtual HRESULT STDMETHODCALLTYPE add_WebMessageReceived(IUnknown* handler, EventRegistrationToken* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_WebMessageReceived(EventRegistrationToken token) = 0;
    virtual HRESULT STDMETHODCALLTYPE CallDevToolsProtocolMethod(LPCWSTR methodName, LPCWSTR parametersAsJson, IUnknown* handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BrowserProcessId(UINT32* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CanGoBack(BOOL* canGoBack) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_CanGoForward(BOOL* canGoForward) = 0;
    virtual HRESULT STDMETHODCALLTYPE GoBack() = 0;
    virtual HRESULT STDMETHODCALLTYPE GoForward() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDevToolsProtocolEventReceiver(LPCWSTR eventName, IUnknown** receiver) = 0;
    virtual HRESULT STDMETHODCALLTYPE Stop() = 0;
    virtual HRESULT STDMETHODCALLTYPE add_NewWindowRequested(ICoreWebView2NewWindowRequestedEventHandler* handler, EventRegistrationToken* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE remove_NewWindowRequested(EventRegistrationToken token) = 0;
};

using FnCreateWebViewEnvironmentWithOptionsInternal = HRESULT (STDMETHODCALLTYPE*)(
    bool checkRunningInstance,
    int runtimeType,
    PCWSTR userDataFolder,
    IUnknown* environmentOptions,
    ICoreWebView2CreateEnvironmentCompletedHandler* handler);

inline bool IsGuidEq(const GUID& a, const GUID& b) noexcept {
    return a.Data1 == b.Data1 && a.Data2 == b.Data2 && a.Data3 == b.Data3 &&
           a.Data4[0] == b.Data4[0] && a.Data4[1] == b.Data4[1] &&
           a.Data4[2] == b.Data4[2] && a.Data4[3] == b.Data4[3] &&
           a.Data4[4] == b.Data4[4] && a.Data4[5] == b.Data4[5] &&
           a.Data4[6] == b.Data4[6] && a.Data4[7] == b.Data4[7];
}

template <typename BaseInterface, const GUID* InterfaceIid, typename CallbackFn>
class SimpleComHandler final : public BaseInterface {
public:
    SimpleComHandler(std::shared_ptr<std::atomic<bool>> alive, CallbackFn fn)
        : alive_(std::move(alive)), fn_(std::move(fn)) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (IsGuidEq(riid, IID_IUnknown) || IsGuidEq(riid, *InterfaceIid)) {
            *ppv = static_cast<BaseInterface*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override {
        return refCount_.fetch_add(1, std::memory_order_relaxed) + 1;
    }

    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG n = refCount_.fetch_sub(1, std::memory_order_acq_rel) - 1;
        if (n == 0) delete this;
        return n;
    }

protected:
    std::atomic<ULONG> refCount_{1};
    std::shared_ptr<std::atomic<bool>> alive_;
    CallbackFn fn_;
};

class EnvCompletedHandler final : public ICoreWebView2CreateEnvironmentCompletedHandler {
public:
    EnvCompletedHandler(std::shared_ptr<std::atomic<bool>> alive,
                        std::function<void(HRESULT, ICoreWebView2Environment*)> fn)
        : alive_(std::move(alive)), fn_(std::move(fn)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (IsGuidEq(riid, IID_IUnknown) || IsGuidEq(riid, kIID_ICoreWebView2CreateEnvironmentCompletedHandler)) {
            *ppv = static_cast<ICoreWebView2CreateEnvironmentCompletedHandler*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return refCount_.fetch_add(1, std::memory_order_relaxed) + 1; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG n = refCount_.fetch_sub(1, std::memory_order_acq_rel) - 1;
        if (n == 0) delete this;
        return n;
    }
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT hr, ICoreWebView2Environment* env) override {
        if (alive_ && alive_->load(std::memory_order_acquire) && fn_) fn_(hr, env);
        return S_OK;
    }
private:
    std::atomic<ULONG> refCount_{1};
    std::shared_ptr<std::atomic<bool>> alive_;
    std::function<void(HRESULT, ICoreWebView2Environment*)> fn_;
};

class CtrlCompletedHandler final : public ICoreWebView2CreateControllerCompletedHandler {
public:
    CtrlCompletedHandler(std::shared_ptr<std::atomic<bool>> alive,
                         std::function<void(HRESULT, ICoreWebView2Controller*)> fn)
        : alive_(std::move(alive)), fn_(std::move(fn)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (IsGuidEq(riid, IID_IUnknown) || IsGuidEq(riid, kIID_ICoreWebView2CreateControllerCompletedHandler)) {
            *ppv = static_cast<ICoreWebView2CreateControllerCompletedHandler*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return refCount_.fetch_add(1, std::memory_order_relaxed) + 1; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG n = refCount_.fetch_sub(1, std::memory_order_acq_rel) - 1;
        if (n == 0) delete this;
        return n;
    }
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT hr, ICoreWebView2Controller* ctrl) override {
        if (alive_ && alive_->load(std::memory_order_acquire) && fn_) fn_(hr, ctrl);
        return S_OK;
    }
private:
    std::atomic<ULONG> refCount_{1};
    std::shared_ptr<std::atomic<bool>> alive_;
    std::function<void(HRESULT, ICoreWebView2Controller*)> fn_;
};

class NewWindowHandler final : public ICoreWebView2NewWindowRequestedEventHandler {
public:
    NewWindowHandler(std::shared_ptr<std::atomic<bool>> alive,
                     std::function<void(ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs*)> fn)
        : alive_(std::move(alive)), fn_(std::move(fn)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (IsGuidEq(riid, IID_IUnknown) || IsGuidEq(riid, kIID_ICoreWebView2NewWindowRequestedEventHandler)) {
            *ppv = static_cast<ICoreWebView2NewWindowRequestedEventHandler*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return refCount_.fetch_add(1, std::memory_order_relaxed) + 1; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG n = refCount_.fetch_sub(1, std::memory_order_acq_rel) - 1;
        if (n == 0) delete this;
        return n;
    }
    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2* sender, ICoreWebView2NewWindowRequestedEventArgs* args) override {
        if (alive_ && alive_->load(std::memory_order_acquire) && fn_) fn_(sender, args);
        return S_OK;
    }
private:
    std::atomic<ULONG> refCount_{1};
    std::shared_ptr<std::atomic<bool>> alive_;
    std::function<void(ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs*)> fn_;
};

} // namespace wv2_abi

// Pure loader-less embedded WebView2 host for the native Forge Studio tab.
// Zero static WebView2Loader.dll dependency, zero non-system PE imports, zero C++ exceptions.
class EmbeddedForgeWebView {
public:
    EmbeddedForgeWebView() = default;
    ~EmbeddedForgeWebView() { Shutdown(); }

    EmbeddedForgeWebView(const EmbeddedForgeWebView&) = delete;
    EmbeddedForgeWebView& operator=(const EmbeddedForgeWebView&) = delete;

    void SetStatusCallback(std::function<void()> cb) {
        onStatusChanged_ = std::move(cb);
    }

    bool EnsureCreated(HWND hostHwnd, const std::wstring& initialUrl) noexcept {
        if (!hostHwnd || !IsWindow(hostHwnd)) return false;
        hostHwnd_ = hostHwnd;
        pendingUrl_ = initialUrl;

        if (ready_) {
            if (!initialUrl.empty() && initialUrl != currentUrl_) {
                Navigate(initialUrl);
            }
            return true;
        }
        if (creating_) {
            return true;
        }
        if (failed_) {
            return false;
        }

        // Ensure STA COM apartment is initialized on the UI thread (idempotent).
        if (!comInitialized_) {
            const HRESULT hrCom = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            if (SUCCEEDED(hrCom)) {
                comInitialized_ = true;
                comOwned_ = true;
            } else if (hrCom == S_FALSE) {
                comInitialized_ = true;
            } else if (hrCom == RPC_E_CHANGED_MODE) {
                // Thread already initialized in MTA — don't call CoUninitialize later.
                comInitialized_ = true;
            }
        }

        if (!EnsureRuntimeLoaded()) {
            SetFailed(L"未检测到 Microsoft Edge WebView2 运行时 (EmbeddedBrowserWebView.dll)");
            return false;
        }

        const std::wstring udf = ResolveUserDataFolder();
        if (udf.empty()) {
            SetFailed(L"无法创建 WebView2 用户数据目录 (%LOCALAPPDATA%\\NRFWOpenBetaTrainer\\WebView2)");
            return false;
        }

        alive_ = std::make_shared<std::atomic<bool>>(true);
        creating_ = true;

        auto* envHandler = new (std::nothrow) wv2_abi::EnvCompletedHandler(
            alive_,
            [this](HRESULT hr, wv2_abi::ICoreWebView2Environment* env) {
                OnEnvironmentCreated(hr, env);
            });
        if (!envHandler) {
            creating_ = false;
            SetFailed(L"内存不足，无法初始化 WebView2 环境回调");
            return false;
        }

        const HRESULT hr = fnCreateEnv_(false, 0 /* Evergreen */, udf.c_str(), nullptr, envHandler);
        envHandler->Release();
        if (FAILED(hr)) {
            creating_ = false;
            SetFailed(L"CreateWebViewEnvironmentWithOptionsInternal 调用失败 (HR=" + FormatHexHr(hr) + L")");
            return false;
        }
        return true;
    }

    void Navigate(const std::wstring& url) noexcept {
        pendingUrl_ = url;
        if (webview_ && !url.empty()) {
            currentUrl_ = url;
            webview_->Navigate(url.c_str());
        }
    }

    void SetBounds(RECT rc) noexcept {
        lastBounds_ = rc;
        if (controller_) {
            controller_->put_Bounds(rc);
        }
    }

    void SetVisible(bool visible) noexcept {
        desiredVisible_ = visible;
        if (controller_) {
            controller_->put_IsVisible(visible ? TRUE : FALSE);
            if (visible) {
                controller_->put_Bounds(lastBounds_);
                controller_->NotifyParentWindowPositionChanged();
            }
        }
    }

    void ExecuteScript(const std::wstring& js) noexcept {
        if (webview_ && !js.empty()) {
            webview_->ExecuteScript(js.c_str(), nullptr);
        }
    }

    void NotifyParentMoved() noexcept {
        if (controller_) {
            controller_->NotifyParentWindowPositionChanged();
        }
    }

    bool IsReady() const noexcept { return ready_; }
    bool IsCreating() const noexcept { return creating_; }
    bool IsFailed() const noexcept { return failed_; }
    const std::wstring& ErrorText() const noexcept { return errorText_; }
    const std::wstring& CurrentUrl() const noexcept { return currentUrl_; }

    void Retry(HWND hostHwnd, const std::wstring& initialUrl) noexcept {
        if (creating_) return;
        failed_ = false;
        errorText_.clear();
        EnsureCreated(hostHwnd, initialUrl);
    }

    void Shutdown() noexcept {
        if (alive_) {
            alive_->store(false, std::memory_order_release);
        }
        if (webview_ && hasNewWindowToken_) {
            webview_->remove_NewWindowRequested(newWindowToken_);
            hasNewWindowToken_ = false;
        }
        if (controller_) {
            controller_->put_IsVisible(FALSE);
            controller_->Close();
        }
        if (webview_) {
            webview_->Release();
            webview_ = nullptr;
        }
        if (controller2_) {
            controller2_->Release();
            controller2_ = nullptr;
        }
        if (controller_) {
            controller_->Release();
            controller_ = nullptr;
        }
        if (env_) {
            env_->Release();
            env_ = nullptr;
        }
        ready_ = false;
        creating_ = false;
        currentUrl_.clear();
        alive_.reset();
        if (comOwned_) {
            CoUninitialize();
            comOwned_ = false;
            comInitialized_ = false;
        }
    }

private:
    static std::wstring FormatHexHr(HRESULT hr) noexcept {
        wchar_t buf[16]{};
        wsprintfW(buf, L"0x%08X", static_cast<unsigned int>(hr));
        return std::wstring(buf);
    }

    static bool FileExistsW(const std::wstring& path) noexcept {
        const DWORD attrs = GetFileAttributesW(path.c_str());
        return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
    }

    static bool ReadRegString(HKEY root, const wchar_t* subKey, const wchar_t* valName, std::wstring& out) noexcept {
        out.clear();
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(root, subKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS || !hKey) {
            return false;
        }
        DWORD type = 0;
        DWORD bytes = 0;
        LONG rc = RegQueryValueExW(hKey, valName, nullptr, &type, nullptr, &bytes);
        if (rc == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ) && bytes >= sizeof(wchar_t)) {
            out.resize(bytes / sizeof(wchar_t));
            rc = RegQueryValueExW(hKey, valName, nullptr, &type, reinterpret_cast<LPBYTE>(out.data()), &bytes);
            if (rc == ERROR_SUCCESS) {
                while (!out.empty() && out.back() == L'\0') out.pop_back();
            } else {
                out.clear();
            }
        }
        RegCloseKey(hKey);
        return !out.empty();
    }

    static bool TryProbeRuntimeKey(HKEY root, const wchar_t* clientKey, std::wstring& outDll) noexcept {
        std::wstring loc, pv;
        if (!ReadRegString(root, clientKey, L"location", loc) ||
            !ReadRegString(root, clientKey, L"pv", pv)) {
            return false;
        }
        if (pv.empty() || pv == L"0.0.0.0") return false;
        std::wstring candidate = loc;
        if (!candidate.empty() && candidate.back() != L'\\' && candidate.back() != L'/') {
            candidate.push_back(L'\\');
        }
        candidate += pv + L"\\EBWebView\\x64\\EmbeddedBrowserWebView.dll";
        if (FileExistsW(candidate)) {
            outDll = std::move(candidate);
            return true;
        }
        return false;
    }

    static bool TryScanProgramFiles(const wchar_t* baseDir, std::wstring& outDll) noexcept {
        if (!baseDir || !baseDir[0]) return false;
        const std::wstring pattern = std::wstring(baseDir) + L"\\*";
        WIN32_FIND_DATAW fd{};
        HANDLE hFind = FindFirstFileW(pattern.c_str(), &fd);
        if (hFind == INVALID_HANDLE_VALUE) return false;
        std::wstring best;
        do {
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) continue;
            if (fd.cFileName[0] == L'.') continue;
            const std::wstring cand = std::wstring(baseDir) + L"\\" + fd.cFileName +
                                      L"\\EBWebView\\x64\\EmbeddedBrowserWebView.dll";
            if (FileExistsW(cand) && cand > best) {
                best = cand;
            }
        } while (FindNextFileW(hFind, &fd));
        FindClose(hFind);
        if (!best.empty()) {
            outDll = std::move(best);
            return true;
        }
        return false;
    }

    static std::wstring DiscoverWebView2Dll() noexcept {
        static constexpr const wchar_t* kWv2Client =
            L"{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}";
        static constexpr const wchar_t* kEdgeClient =
            L"{56EB18F8-B008-4CBD-B6D2-8C97FE7E9062}";

        std::wstring dll;
        const wchar_t* roots[3] = {
            L"SOFTWARE\\WOW6432Node\\Microsoft\\EdgeUpdate\\Clients\\",
            L"SOFTWARE\\Microsoft\\EdgeUpdate\\Clients\\",
            L"Software\\Microsoft\\EdgeUpdate\\Clients\\",
        };
        const HKEY hives[3] = {HKEY_LOCAL_MACHINE, HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER};

        for (int pass = 0; pass < 2; ++pass) {
            const wchar_t* guid = (pass == 0) ? kWv2Client : kEdgeClient;
            for (int i = 0; i < 3; ++i) {
                std::wstring key = std::wstring(roots[i]) + guid;
                if (TryProbeRuntimeKey(hives[i], key.c_str(), dll)) return dll;
            }
        }

        if (TryScanProgramFiles(L"C:\\Program Files (x86)\\Microsoft\\EdgeWebView\\Application", dll)) return dll;
        if (TryScanProgramFiles(L"C:\\Program Files\\Microsoft\\EdgeWebView\\Application", dll)) return dll;
        return {};
    }

    static bool EnsureDirectoryTree(const std::wstring& path) noexcept {
        if (path.empty()) return false;
        const DWORD attrs = GetFileAttributesW(path.c_str());
        if (attrs != INVALID_FILE_ATTRIBUTES) {
            return (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
        }
        const size_t sep = path.find_last_of(L"\\/");
        if (sep != std::wstring::npos && sep > 2) {
            EnsureDirectoryTree(path.substr(0, sep));
        }
        CreateDirectoryW(path.c_str(), nullptr);
        const DWORD after = GetFileAttributesW(path.c_str());
        return after != INVALID_FILE_ATTRIBUTES && (after & FILE_ATTRIBUTE_DIRECTORY) != 0;
    }

    static std::wstring ResolveUserDataFolder() noexcept {
        wchar_t buf[MAX_PATH * 2]{};
        const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, static_cast<DWORD>(sizeof(buf) / sizeof(buf[0])));
        if (n == 0 || n >= sizeof(buf) / sizeof(buf[0])) return {};
        std::wstring dir(buf, n);
        if (!dir.empty() && dir.back() != L'\\' && dir.back() != L'/') dir.push_back(L'\\');
        dir += L"NRFWOpenBetaTrainer\\WebView2";
        if (!EnsureDirectoryTree(dir)) return {};
        return dir;
    }

    bool EnsureRuntimeLoaded() noexcept {
        if (fnCreateEnv_) return true;
        const std::wstring dllPath = DiscoverWebView2Dll();
        if (dllPath.empty()) return false;
        dll_ = LoadLibraryW(dllPath.c_str());
        if (!dll_) return false;
        auto* proc = GetProcAddress(dll_, "CreateWebViewEnvironmentWithOptionsInternal");
        if (!proc) {
            return false;
        }
        fnCreateEnv_ = reinterpret_cast<wv2_abi::FnCreateWebViewEnvironmentWithOptionsInternal>(proc);
        return true;
    }

    void SetFailed(std::wstring msg) noexcept {
        failed_ = true;
        creating_ = false;
        errorText_ = std::move(msg);
        if (onStatusChanged_) onStatusChanged_();
    }

    void OnEnvironmentCreated(HRESULT hr, wv2_abi::ICoreWebView2Environment* env) noexcept {
        if (FAILED(hr) || !env || !hostHwnd_ || !IsWindow(hostHwnd_)) {
            SetFailed(L"WebView2 环境创建失败 (HR=" + FormatHexHr(hr) + L")");
            return;
        }
        env_ = env;
        env_->AddRef();

        auto* ctrlHandler = new (std::nothrow) wv2_abi::CtrlCompletedHandler(
            alive_,
            [this](HRESULT cHr, wv2_abi::ICoreWebView2Controller* ctrl) {
                OnControllerCreated(cHr, ctrl);
            });
        if (!ctrlHandler) {
            SetFailed(L"内存不足，无法初始化 WebView2 控制器回调");
            return;
        }
        const HRESULT cRes = env_->CreateCoreWebView2Controller(hostHwnd_, ctrlHandler);
        ctrlHandler->Release();
        if (FAILED(cRes)) {
            SetFailed(L"CreateCoreWebView2Controller 调用失败 (HR=" + FormatHexHr(cRes) + L")");
        }
    }

    void OnControllerCreated(HRESULT hr, wv2_abi::ICoreWebView2Controller* ctrl) noexcept {
        creating_ = false;
        if (FAILED(hr) || !ctrl || !hostHwnd_ || !IsWindow(hostHwnd_)) {
            SetFailed(L"WebView2 控制器创建失败 (HR=" + FormatHexHr(hr) + L")");
            return;
        }
        controller_ = ctrl;
        controller_->AddRef();

        // Set matte obsidian background #131211 BEFORE showing so there is ZERO white flash.
        void* pCtrl2 = nullptr;
        if (SUCCEEDED(controller_->QueryInterface(wv2_abi::kIID_ICoreWebView2Controller2, &pCtrl2)) && pCtrl2) {
            controller2_ = static_cast<wv2_abi::ICoreWebView2Controller2*>(pCtrl2);
            controller2_->put_DefaultBackgroundColor({255, 19, 18, 17});
        }

        if (FAILED(controller_->get_CoreWebView2(&webview_)) || !webview_) {
            SetFailed(L"无法获取 ICoreWebView2 接口");
            return;
        }

        // Disable distracting status bar & zoom accelerator defaults while keeping JS/localStorage/WebAudio/scroll.
        wv2_abi::ICoreWebView2Settings* settings = nullptr;
        if (SUCCEEDED(webview_->get_Settings(&settings)) && settings) {
            settings->put_IsStatusBarEnabled(FALSE);
            settings->put_AreDefaultScriptDialogsEnabled(TRUE);
            settings->put_IsScriptEnabled(TRUE);
            settings->put_IsWebMessageEnabled(TRUE);
            settings->put_IsZoomControlEnabled(FALSE);
            settings->Release();
        }

        // Route target="_blank" / popout links safely to the system default browser.
        auto* nwHandler = new (std::nothrow) wv2_abi::NewWindowHandler(
            alive_,
            [this](wv2_abi::ICoreWebView2*, wv2_abi::ICoreWebView2NewWindowRequestedEventArgs* args) {
                if (!args) return;
                args->put_Handled(TRUE);
                LPWSTR uri = nullptr;
                if (SUCCEEDED(args->get_Uri(&uri)) && uri) {
                    const std::wstring u(uri);
                    CoTaskMemFree(uri);
                    if (u.rfind(L"http://", 0) == 0 || u.rfind(L"https://", 0) == 0) {
                        ShellExecuteW(hostHwnd_, L"open", u.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    }
                }
            });
        if (nwHandler) {
            if (SUCCEEDED(webview_->add_NewWindowRequested(nwHandler, &newWindowToken_))) {
                hasNewWindowToken_ = true;
            }
            nwHandler->Release();
        }

        RECT rc = lastBounds_;
        if (rc.right <= rc.left || rc.bottom <= rc.top) {
            GetClientRect(hostHwnd_, &rc);
            lastBounds_ = rc;
        }
        controller_->put_Bounds(rc);
        controller_->put_IsVisible(desiredVisible_ ? TRUE : FALSE);
        ready_ = true;

        if (!pendingUrl_.empty()) {
            currentUrl_ = pendingUrl_;
            webview_->Navigate(pendingUrl_.c_str());
        }
        if (onStatusChanged_) onStatusChanged_();
    }

    HWND hostHwnd_ = nullptr;
    HMODULE dll_ = nullptr;
    wv2_abi::FnCreateWebViewEnvironmentWithOptionsInternal fnCreateEnv_ = nullptr;

    wv2_abi::ICoreWebView2Environment* env_ = nullptr;
    wv2_abi::ICoreWebView2Controller* controller_ = nullptr;
    wv2_abi::ICoreWebView2Controller2* controller2_ = nullptr;
    wv2_abi::ICoreWebView2* webview_ = nullptr;
    wv2_abi::EventRegistrationToken newWindowToken_{};
    bool hasNewWindowToken_ = false;

    std::shared_ptr<std::atomic<bool>> alive_;
    std::function<void()> onStatusChanged_;

    bool comInitialized_ = false;
    bool comOwned_ = false;
    bool ready_ = false;
    bool creating_ = false;
    bool failed_ = false;
    bool desiredVisible_ = true;
    RECT lastBounds_{};
    std::wstring pendingUrl_;
    std::wstring currentUrl_;
    std::wstring errorText_;
};

} // namespace nrfw
