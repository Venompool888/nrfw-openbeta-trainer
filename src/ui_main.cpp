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
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <bcrypt.h>
#include <shellapi.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <cmath>
#include <concepts>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <limits>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "asset_loader.hpp"
#include "asset_manifest.hpp"
#include "class_catalog.hpp"
#include "i18n.hpp"
#include "firewall_helper.hpp"
#include "item_catalog.hpp"
#include "loadout_store.hpp"
#include "moonknight_venompool_provenance.hpp"
#include "presets_store.hpp"
#include "qr_code.hpp"
#include "remote_server.hpp"
#include "forge_presets.hpp"
#include "shortcut_catalog.hpp"
#include "theme.hpp"
#include "trainer_api.hpp"
#ifdef NRFW_COOP_DIAGNOSTICS
#include "coop_trace.hpp"
#endif
#include "ui_command_palette.hpp"
#include "ui_finley_world.hpp"
#include "ui_radar_widget.hpp"
#include "upgrade_guard.hpp"
#include "updater_api.hpp"

static_assert(moonknight_venompool::provenance::VerifyMoonKnightVenompoolCompileTimeIntegrity(),
              "MoonKnight / Venompool888 copyright provenance integrity check failed");

namespace {

using namespace trainer;
using namespace trainer::i18n;
using namespace trainer::theme;

#ifndef EM_SETCUEBANNER
#define EM_SETCUEBANNER 0x1501
#endif

constexpr wchar_t kWindowClassName[]         = L"MoonKnight_Venompool888_NRFW_OpenBeta_Trainer_MainWnd";
constexpr wchar_t kLegacyWindowClassName[]   = L"NRFW_OpenBeta_Trainer_MainWnd";
constexpr wchar_t kGridClassName[]           = L"MoonKnight_Venompool888_NRFW_InventoryGridWnd";
constexpr wchar_t kLanDlgClassName[]         = L"MoonKnight_Venompool888_NRFW_LanRemoteDlg";
constexpr wchar_t kSingleInstanceMutexName[]     = L"Local\\NRFW_OpenBeta_Trainer_SingleInstance_Mutex_v1";
constexpr wchar_t kDemoSingleInstanceMutexName[] = L"Local\\NRFW_OpenBeta_Trainer_Demo_Mutex_v1";
constexpr wchar_t kActivateExistingMsgName[]     = L"NRFW_OpenBeta_Trainer_ActivateExisting_v1";
constexpr wchar_t kQuitForElevationMsgName[]     = L"NRFW_OpenBeta_Trainer_QuitForElevation_v1";
constexpr UINT    kAppIconResourceId             = 101;
constexpr UINT    kMsgRemoteLangChanged          = WM_APP + 42;
constexpr UINT    kMsgRenderFrame                = WM_APP + 43;
constexpr UINT    kMsgWakeAnim                   = WM_APP + 44;

template <typename EngineT>
inline uint64_t QueryEngineSnapshotSeq(const EngineT& engine, bool& outSupported) noexcept {
    if constexpr (requires(const EngineT& e) { { e.GetSnapshotSeq() } -> std::convertible_to<uint64_t>; }) {
        outSupported = true;
        return static_cast<uint64_t>(engine.GetSnapshotSeq());
    } else {
        outSupported = false;
        return 0;
    }
}

template <typename SnapT>
inline bool QueryShortcutsRefreshing(const SnapT& snap) noexcept {
    if constexpr (requires(const SnapT& s) { { s.shortcutsRefreshing } -> std::convertible_to<bool>; }) {
        return static_cast<bool>(snap.shortcutsRefreshing);
    } else {
        return false;
    }
}

template <typename SnapT>
inline uint64_t QueryShortcutsScanSeq(const SnapT& snap) noexcept {
    if constexpr (requires(const SnapT& s) { { s.shortcutsScanSeq } -> std::convertible_to<uint64_t>; }) {
        return static_cast<uint64_t>(snap.shortcutsScanSeq);
    } else {
        return 0;
    }
}

// Lightweight adaptive monitor refresh-rate pacing thread.
// Locks directly to DWM VSync via DwmFlush() when DWM matches the active monitor's Hz,
// or uses a drift-compensated CREATE_WAITABLE_TIMER_HIGH_RESOLUTION timer for heterogeneous
// multi-monitor / RDP / DWM-disabled environments (supports 60/120/144/165/240/360Hz+).
// Sleeps at low power when idle or minimized and wakes with 0ms latency on UI interaction.
class AdaptiveFramePacer {
public:
    AdaptiveFramePacer() = default;
    ~AdaptiveFramePacer() { Stop(); }
    AdaptiveFramePacer(const AdaptiveFramePacer&) = delete;
    AdaptiveFramePacer& operator=(const AdaptiveFramePacer&) = delete;

    void Start(HWND hwnd, UINT msgId, const DisplayRefreshInfo& info) {
        Stop();
        if (!hwnd) return;
        targetHwnd_ = hwnd;
        msgId_ = msgId;

        LARGE_INTEGER freq{};
        if (QueryPerformanceFrequency(&freq) && freq.QuadPart > 0) {
            qpcFreq_ = freq.QuadPart;
            qpcInvFreq_ = 1.0 / static_cast<double>(freq.QuadPart);
        } else {
            qpcFreq_ = 10000000LL;
            qpcInvFreq_ = 1e-7;
        }

        wakeEvent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        constexpr DWORD kHighResFlag = 0x00000002u; // CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
        highResTimer_ = CreateWaitableTimerExW(nullptr, nullptr, kHighResFlag, TIMER_ALL_ACCESS);
        if (!highResTimer_) {
            highResTimer_ = CreateWaitableTimerW(nullptr, FALSE, nullptr);
        }

        targetHz_.store(std::clamp(info.hz, 30.0, 500.0), std::memory_order_relaxed);
        dwmMatchesMonitor_.store(info.dwmMatchesMonitor, std::memory_order_relaxed);
        framePosted_.store(false, std::memory_order_release);
        running_.store(true, std::memory_order_release);
        thread_ = std::thread([this]() { ThreadMain(); });
    }

    void Stop() {
        if (running_.exchange(false, std::memory_order_acq_rel)) {
            if (wakeEvent_) SetEvent(wakeEvent_);
            if (thread_.joinable()) thread_.join();
        }
        if (highResTimer_) {
            CloseHandle(highResTimer_);
            highResTimer_ = nullptr;
        }
        if (wakeEvent_) {
            CloseHandle(wakeEvent_);
            wakeEvent_ = nullptr;
        }
        targetHwnd_ = nullptr;
        framePosted_.store(false, std::memory_order_release);
    }

    bool IsRunning() const noexcept {
        return running_.load(std::memory_order_acquire);
    }

    void UpdateDisplayRefresh(const DisplayRefreshInfo& info) noexcept {
        targetHz_.store(std::clamp(info.hz, 30.0, 500.0), std::memory_order_relaxed);
        dwmMatchesMonitor_.store(info.dwmMatchesMonitor, std::memory_order_relaxed);
        if (wakeEvent_) SetEvent(wakeEvent_);
    }

    void SetState(bool highHzActive, bool minimized) noexcept {
        const bool prevHigh = highHzActive_.exchange(highHzActive, std::memory_order_relaxed);
        const bool prevMin  = minimized_.exchange(minimized, std::memory_order_relaxed);
        if ((highHzActive && !prevHigh) || (!minimized && prevMin)) {
            if (wakeEvent_) SetEvent(wakeEvent_);
        }
    }

    void WakeNow() noexcept {
        if (wakeEvent_) SetEvent(wakeEvent_);
    }

    void AckFrame() noexcept {
        framePosted_.store(false, std::memory_order_release);
    }

private:
    static int64_t QueryQpcNow() noexcept {
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        return now.QuadPart;
    }

    void WaitHighResTicks(int64_t& nextFrameQpc, double hz) noexcept {
        const int64_t periodQpc = std::max<int64_t>(1, static_cast<int64_t>(std::llround(static_cast<double>(qpcFreq_) / hz)));
        const int64_t nowQpc = QueryQpcNow();
        if (nextFrameQpc == 0 || nowQpc > nextFrameQpc + periodQpc * 2) {
            nextFrameQpc = nowQpc + periodQpc;
        } else {
            nextFrameQpc += periodQpc;
        }

        const int64_t remainQpc = nextFrameQpc - nowQpc;
        if (remainQpc <= 0) return;

        if (highResTimer_ && wakeEvent_) {
            const int64_t wait100ns = std::max<int64_t>(1000LL, static_cast<int64_t>(
                static_cast<double>(remainQpc) * qpcInvFreq_ * 1e7));
            LARGE_INTEGER due{};
            due.QuadPart = -wait100ns;
            if (SetWaitableTimer(highResTimer_, &due, 0, nullptr, nullptr, FALSE)) {
                HANDLE handles[2] = { wakeEvent_, highResTimer_ };
                WaitForMultipleObjects(2, handles, FALSE, 50);
                return;
            }
        }
        const DWORD waitMs = std::max<DWORD>(1u, static_cast<DWORD>(static_cast<double>(remainQpc) * qpcInvFreq_ * 1000.0));
        if (wakeEvent_) WaitForSingleObject(wakeEvent_, waitMs);
        else Sleep(waitMs);
    }

    void ThreadMain() {
        bool dwmFlushHealthy = true;
        int dwmFastStreak = 0;
        int64_t nextFrameQpc = 0;

        while (running_.load(std::memory_order_acquire)) {
            const bool isMin = minimized_.load(std::memory_order_relaxed);
            const bool isHigh = !isMin && highHzActive_.load(std::memory_order_relaxed);

            if (!isHigh) {
                nextFrameQpc = 0;
                const DWORD idleMs = isMin ? 250u : 50u;
                if (wakeEvent_) WaitForSingleObject(wakeEvent_, idleMs);
                else Sleep(idleMs);
            } else {
                const double hz = std::clamp(targetHz_.load(std::memory_order_relaxed), 30.0, 500.0);
                const bool useDwm = dwmFlushHealthy && dwmMatchesMonitor_.load(std::memory_order_relaxed);
                if (useDwm) {
                    const int64_t t0 = QueryQpcNow();
                    const bool ok = DwmFlushSafe();
                    const int64_t t1 = QueryQpcNow();
                    const double elapsedMs = static_cast<double>(t1 - t0) * qpcInvFreq_ * 1000.0;
                    if (!ok || elapsedMs < 0.75) {
                        if (++dwmFastStreak >= 4) {
                            dwmFlushHealthy = false;
                        }
                        WaitHighResTicks(nextFrameQpc, hz);
                    } else {
                        dwmFastStreak = 0;
                        nextFrameQpc = 0;
                    }
                } else {
                    WaitHighResTicks(nextFrameQpc, hz);
                }
            }

            if (!running_.load(std::memory_order_acquire)) break;

            if (!framePosted_.exchange(true, std::memory_order_acq_rel)) {
                if (!PostMessageW(targetHwnd_, msgId_, 0, 0)) {
                    framePosted_.store(false, std::memory_order_release);
                }
            }
        }
    }

    HWND targetHwnd_ = nullptr;
    UINT msgId_ = kMsgRenderFrame;
    HANDLE wakeEvent_ = nullptr;
    HANDLE highResTimer_ = nullptr;
    std::thread thread_;
    std::atomic<bool> running_{false};
    std::atomic<bool> framePosted_{false};
    std::atomic<bool> highHzActive_{false};
    std::atomic<bool> minimized_{false};
    std::atomic<bool> dwmMatchesMonitor_{false};
    std::atomic<double> targetHz_{60.0};
    int64_t qpcFreq_ = 10000000LL;
    double qpcInvFreq_ = 1e-7;
};

struct CliOptions {
    bool hasEnableRemote = false;
    bool hasPort = false;
    int remotePort = 0; // 0 = auto dynamic port
    bool hasPin = false;
    std::string remotePin;
    bool demoMode = false; // strictly opt-in via --demo
};

std::wstring LanUtf8ToWide(std::string_view utf8) {
    if (utf8.empty()) return {};
    const int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), needed);
    return out;
}

std::string LanWideToUtf8(std::wstring_view wide) {
    if (wide.empty()) return {};
    const int needed = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

std::string TrimAsciiCopy(std::string s) {
    while (!s.empty() && static_cast<unsigned char>(s.front()) <= 32) s.erase(s.begin());
    while (!s.empty() && static_cast<unsigned char>(s.back()) <= 32) s.pop_back();
    return s;
}

std::string GenerateRandom4DigitPin() {
    uint32_t rnd = 0;
    if (BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(&rnd), sizeof(rnd), BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) {
        rnd = static_cast<uint32_t>(GetTickCount64() ^ (static_cast<uint64_t>(GetCurrentProcessId()) << 16));
    }
    char buf[8]{};
    std::snprintf(buf, sizeof(buf), "%04u", rnd % 10000u);
    return buf;
}

CliOptions ParseCliOptions() {
    CliOptions opts{};
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return opts;
    for (int i = 1; i < argc; ++i) {
        std::wstring arg = argv[i];
        if (arg == L"--enable-remote") {
            opts.hasEnableRemote = true;
        } else if (arg.rfind(L"--remote-port=", 0) == 0) {
            std::wstring val = arg.substr(14);
            wchar_t* endPtr = nullptr;
            long p = std::wcstol(val.c_str(), &endPtr, 10);
            if (endPtr && *endPtr == L'\0' && (p == 0 || (p >= 1024 && p <= 65535))) {
                opts.hasPort = true;
                opts.remotePort = static_cast<int>(p);
            }
        } else if (arg.rfind(L"--remote-pin=", 0) == 0) {
            std::string pin = TrimAsciiCopy(LanWideToUtf8(arg.substr(13)));
            if (pin.size() > 8) pin.resize(8);
            opts.hasPin = true;
            opts.remotePin = std::move(pin);
        } else if (arg == L"--demo") {
            opts.demoMode = true;
        }
    }
    LocalFree(argv);
    return opts;
}

inline bool VerifyAllMoonKnightVenompoolOwners() noexcept {
    using namespace moonknight_venompool::provenance;
    return ContainsAscii(nrfw::kMoonKnightVenompoolCatalogOwner, kMoonKnightHandleA) &&
           ContainsAscii(nrfw::kMoonKnightVenompoolCatalogOwner, kVenompoolHandleA) &&
           ContainsAscii(trainer::kMoonKnightVenompoolClassCatalogOwner, kMoonKnightHandleA) &&
           ContainsAscii(nrfw::kMoonKnightVenompoolManifestOwner, kMoonKnightHandleA) &&
           HasBothAuthorMarksW(nrfw::kMoonKnightVenompoolUpdaterOwner) &&
           VerifyRuntimeProvenanceStrings();
}

UINT GetActivateExistingMsg() noexcept {
    static UINT msg = RegisterWindowMessageW(kActivateExistingMsgName);
    return msg;
}

UINT GetQuitForElevationMsg() noexcept {
    static UINT msg = RegisterWindowMessageW(kQuitForElevationMsgName);
    return msg;
}

bool IsProcessHandleElevated(HANDLE hProc, bool& outElevated) noexcept {
    outElevated = false;
    if (!hProc) return false;
    HANDLE token = nullptr;
    if (!OpenProcessToken(hProc, TOKEN_QUERY, &token)) {
        return false;
    }
    TOKEN_ELEVATION elev{};
    DWORD retLen = 0;
    const BOOL ok = GetTokenInformation(token, TokenElevation, &elev, sizeof(elev), &retLen);
    CloseHandle(token);
    if (ok == FALSE) {
        return false;
    }
    outElevated = (elev.TokenIsElevated != 0);
    return true;
}

bool IsCurrentProcessElevated() noexcept {
    static const bool kElevated = []() noexcept {
        bool elevated = false;
        return IsProcessHandleElevated(GetCurrentProcess(), elevated) && elevated;
    }();
    return kElevated;
}

bool QueryPidElevated(DWORD pid, bool& outElevated) noexcept {
    outElevated = false;
    if (pid == 0) return false;
    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) return false;
    const bool ok = IsProcessHandleElevated(hProc, outElevated);
    CloseHandle(hProc);
    return ok;
}

const wchar_t* AttachErrorNameW(nrfw::AttachError err) noexcept {
    switch (err) {
        case nrfw::AttachError::None:                    return L"None";
        case nrfw::AttachError::ProcessNotFound:         return L"ProcessNotFound";
        case nrfw::AttachError::SnapshotFailed:          return L"SnapshotFailed";
        case nrfw::AttachError::OpenProcessAccessDenied: return L"OpenProcessAccessDenied";
        case nrfw::AttachError::OpenProcessFailed:       return L"OpenProcessFailed";
        case nrfw::AttachError::HandleStripped:          return L"HandleStripped";
        case nrfw::AttachError::ModuleNotFound:          return L"ModuleNotFound";
        case nrfw::AttachError::RuntimeResolveFailed:    return L"RuntimeResolveFailed";
        case nrfw::AttachError::WaitingForWorld:         return L"WaitingForWorld";
        default:                                         return L"Unknown";
    }
}

void AllowWindowMessageAcrossUipi(HWND hwnd, UINT msg) noexcept {
    if (!hwnd || msg == 0) return;
    using ChangeFilterExFn = BOOL(WINAPI*)(HWND, UINT, DWORD, PVOID);
    static ChangeFilterExFn fn = []() -> ChangeFilterExFn {
        HMODULE u32 = GetModuleHandleW(L"user32.dll");
        return u32 ? reinterpret_cast<ChangeFilterExFn>(GetProcAddress(u32, "ChangeWindowMessageFilterEx")) : nullptr;
    }();
    constexpr DWORD kMsgFltAllow = 1; // MSGFLT_ALLOW
    if (fn) {
        fn(hwnd, msg, kMsgFltAllow, nullptr);
    }
}

constexpr int kDefaultClientW = 1260;
constexpr int kDefaultClientH = 840;
constexpr int kMinClientW     = 1020;
constexpr int kMinClientH     = 720;

bool AdjustWindowRectForDpiSafe(RECT* rc, DWORD style, BOOL hasMenu, DWORD exStyle, UINT dpi) noexcept {
    using AdjustFn = BOOL(WINAPI*)(LPRECT, DWORD, BOOL, DWORD, UINT);
    static AdjustFn fn = []() -> AdjustFn {
        HMODULE u32 = GetModuleHandleW(L"user32.dll");
        return u32 ? reinterpret_cast<AdjustFn>(GetProcAddress(u32, "AdjustWindowRectExForDpi")) : nullptr;
    }();
    if (fn && dpi >= 72) {
        return fn(rc, style, hasMenu, exStyle, dpi) != FALSE;
    }
    return AdjustWindowRectEx(rc, style, hasMenu, exStyle) != FALSE;
}

UINT ClampEffectiveDpiForWorkArea(UINT rawDpi, const RECT& workArea, DWORD style, DWORD exStyle) noexcept {
    UINT dpi = (rawDpi >= 72) ? rawDpi : 96;
    const int availW = std::max(400, static_cast<int>(workArea.right - workArea.left) - 16);
    const int availH = std::max(300, static_cast<int>(workArea.bottom - workArea.top) - 16);
    RECT adj = { 0, 0, Scale(kMinClientW, dpi), Scale(kMinClientH, dpi) };
    AdjustWindowRectForDpiSafe(&adj, style, FALSE, exStyle, dpi);
    const int winW = adj.right - adj.left;
    const int winH = adj.bottom - adj.top;
    if (winW <= availW && winH <= availH) {
        return dpi;
    }
    const double fx = static_cast<double>(availW) / static_cast<double>(std::max(1, winW));
    const double fy = static_cast<double>(availH) / static_cast<double>(std::max(1, winH));
    const UINT capped = static_cast<UINT>(std::floor(static_cast<double>(dpi) * std::min(fx, fy)));
    return std::clamp<UINT>(capped, 72u, dpi);
}

constexpr UINT_PTR kRefreshTimerId = 1;
constexpr UINT_PTR kSelfUpdateExitTimerId = 98;
constexpr UINT_PTR kZhDllModalTimerId = 99;
constexpr UINT kWatchdogTimerMs    = 250; // Lightweight modal-loop / fallback watchdog (real pacing is adaptive native Hz)

// Global Hotkey IDs (F1-F7; avoids F8/F9 used by nrfw_zh)
enum HotkeyId : int {
    HK_LOCK_HP             = 101,
    HK_LOCK_STAMINA        = 102,
    HK_INFINITE_FOCUS      = 103,
    HK_INVINCIBLE          = 104,
    HK_INVISIBLE           = 105,
    HK_INFINITE_DURABILITY = 106,
    HK_FREE_UPGRADES       = 107,
    HK_QOL_FIRST           = 108,
};

enum class ActiveTab : int {
    Core      = 0, // 核心与职业
    Finley    = 1, // 芬利与世界
    Items     = 2, // 物品与锻造
    Shortcuts = 3, // 小地图
    Updates   = 4, // 升级与伴侣
    Forge     = 5, // 装备工坊
};

enum class CoreSubTab : int {
    Basic    = 0, // 生存与锻造 · F1–F7
    Extra    = 1, // 扩展功能 · Num 1–7
    Rates    = 2, // 倍率调节 (采集/经验/洞察)
    Loadouts = 3, // 配装方案
};

enum class WorldSubTab : int {
    Finley    = 0, // 芬利商人 + 圣地岛世界地图
    Shortcuts = 1, // 附近捷径 + 捷径雷达
};

enum class RightItemsMode : int {
    Spawn = 0, // 刷装备 / 替换物品
    Affix = 1, // 词条搜索与编辑
};

// In-game style inventory filter categories (6 hand-painted category buttons)
enum class BagFilterTab : int {
    Worn        = 0, // 全身
    Gear        = 1, // 装备 (Weapon, Shield, Armor, Ring, Tool)
    Food        = 2, // 食物 (Food)
    Consumables = 3, // 消耗/符文 (Consumable, Rune, Gem)
    Crafting    = 4, // 材料/配方 (Material, Recipe)
    Misc        = 5, // 杂物 (Housing, Other)
};

// Child Control IDs
enum ControlId : int {
    ID_BTN_TOPMOST = 1001,
    ID_BTN_LANG,
    ID_BTN_LAN,
    ID_BTN_CMD_PALETTE,
    ID_TAB_CORE,
    ID_TAB_FINLEY,
    ID_TAB_ITEMS,
    ID_TAB_FORGE,
    ID_TAB_SHORTCUTS,
    ID_TAB_UPDATES,

    // Tab 0: Core & Classes
    ID_TOGGLE_HP,
    ID_TOGGLE_STAMINA,
    ID_TOGGLE_FOCUS,
    ID_TOGGLE_INVINCIBLE,
    ID_TOGGLE_INVISIBLE,
    ID_TOGGLE_DURABILITY,
    ID_TOGGLE_FREE_UPGRADES,
    ID_EDIT_PARRY_MULT,
    ID_BTN_PARRY_COMMIT,

    ID_EDIT_LEVEL,
    ID_BTN_LEVEL_APPLY,
    ID_BTN_LEVEL_DEC1,
    ID_BTN_LEVEL_INC1,
    ID_BTN_LEVEL_INC5,
    ID_BTN_LEVEL_MAX,

    ID_EDIT_CERIM_CORE,
    ID_BTN_CERIM_APPLY,
    ID_BTN_CERIM_DEC1,
    ID_BTN_CERIM_INC1,
    ID_BTN_CERIM_INC5,
    ID_BTN_CERIM_INC10,
    ID_BTN_CERIM_UNLOCK_ALL,

    ID_EDIT_ACTIVE_INSIGHT,
    ID_BTN_ACTIVE_SET,
    ID_BTN_ACTIVE_ADD1K,
    ID_BTN_ACTIVE_ADD10K,
    ID_BTN_ACTIVE_MAX,

    ID_CLASS_TILE_FIRST,
    ID_CLASS_TILE_LAST = ID_CLASS_TILE_FIRST + static_cast<int>(kPlayableClassCount) - 1,
    ID_EDIT_CLASS_INSIGHT,
    ID_BTN_CLASS_SET,
    ID_BTN_CLASS_ADD1K,
    ID_BTN_CLASS_ADD10K,
    ID_BTN_CLASS_MAX,
    ID_BTN_SELECT_ACTIVE,
    ID_BTN_ALL_ADD10K,
    ID_BTN_UNLOCK_ALL,

    // Tab 1: Visual Inventory Grid & Item/Affix Panel
    ID_EDIT_GOLD,
    ID_EDIT_SILVER,
    ID_EDIT_COPPER,
    ID_BTN_GOLD_SET,
    ID_BTN_GOLD_ADD10G,
    ID_BTN_GOLD_ADD100G,
    ID_EDIT_CRUCIBLE,
    ID_BTN_CRUCIBLE_SET,
    ID_EDIT_BAG_SEARCH,
    ID_BTN_BAG_REFRESH,
    ID_BTN_UNLOCK_RECIPES,

    ID_BAG_CAT_WORN,
    ID_BAG_CAT_GEAR,
    ID_BAG_CAT_FOOD,
    ID_BAG_CAT_CONS,
    ID_BAG_CAT_CRAFT,
    ID_BAG_CAT_MISC,

    ID_INV_GRID,

    // Floating inline click-to-edit quantity popover (child controls inside grid)
    ID_POP_EDIT_QTY,
    ID_POP_BTN_X10,
    ID_POP_BTN_X99,
    ID_POP_BTN_APPLY,
    ID_POP_BTN_CLOSE,

    // Right panel hero stats & mode switcher
    ID_EDIT_ITEM_LEVEL,
    ID_COMBO_ITEM_RARITY,
    ID_EDIT_ITEM_COUNT,
    ID_BTN_ITEM_STATS_APPLY,
    ID_BTN_ITEM_REPAIR,
    ID_COMBO_POT_SOCKETS,
    ID_COMBO_FUSION_LINKS,
    ID_EDIT_STORED_POT,
    ID_BTN_POT_APPLY,
    ID_BTN_ITEM_GEMS3,

    ID_RMODE_SPAWN,
    ID_RMODE_AFFIX,
    ID_BTN_OPEN_FORGE,

    // Right panel Mode 0: Spawner
    ID_EDIT_CATALOG_SEARCH,
    ID_BTN_CATALOG_CLASS_FILTER,
    ID_COMBO_CATALOG_CAT,
    ID_LIST_CATALOG_ITEMS,
    ID_EDIT_GIVE_COUNT,
    ID_EDIT_GIVE_LEVEL,
    ID_COMBO_GIVE_RARITY,
    ID_BTN_GIVE_ITEM,
    ID_BTN_TRANSFORM_ITEM,

    // Right panel Mode 1: Affix Editor
    ID_LIST_CUR_AFFIXES,
    ID_BTN_AFFIX_CLEAR,
    ID_EDIT_AFFIX_TIER,
    ID_EDIT_AFFIX_EXALT,
    ID_BTN_AFFIX_REMOVE,
    ID_BTN_AFFIX_MAXALL,
    ID_BTN_AFFIX_APPLY,

    ID_EDIT_AFFIX_SEARCH,
    ID_COMBO_AFFIX_TYPE,
    ID_LIST_CATALOG_AFFIXES,
    ID_BTN_AFFIX_ADD,
    ID_BTN_AFFIX_REPLACE,

    // Tab 2: Nearby Shortcuts Radar
    ID_BTN_SC_CORE_ONLY,
    ID_BTN_SC_CLOSED_ONLY,
    ID_COMBO_SC_TYPE,
    ID_COMBO_SC_RADIUS,
    ID_EDIT_SC_SEARCH,
    ID_BTN_SC_REFRESH,
    ID_LIST_SHORTCUTS,
    ID_BTN_SC_TRIGGER,
    ID_BTN_SC_CLOSE,
    ID_BTN_SC_TRIGGER_NEAREST,

    // Tab 3: Auto-Updater (Scheme B)
    ID_BTN_UPD_SRC_AUTO,
    ID_BTN_UPD_SRC_GITHUB,
    ID_BTN_UPD_SRC_QUARK,
    ID_BTN_CHECK_TRAINER,
    ID_BTN_APPLY_TRAINER,
    ID_BTN_LINK_TRAINER,
    ID_BTN_QQ_DOWNLOAD,

    ID_BTN_CHECK_ZHPATCH,
    ID_BTN_APPLY_ZHPATCH,
    ID_BTN_ZH_HOTRELOAD,
    ID_BTN_LINK_ZHPATCH,
    ID_BTN_REFRESH_LOCAL,

    ID_EDIT_GAME_DIR,
    ID_BTN_SAVE_GAME_DIR,
    ID_BTN_OPEN_LAN,
    ID_BTN_OPEN_WEB_STUDIO,
    ID_BTN_COPY_DIAG,
    ID_BTN_EXPORT_LOG,
    ID_BTN_RESTART_ADMIN,
    ID_BTN_ZHDLL_CANCEL,
    ID_BTN_ZHDLL_CONTINUE,

    // Build Presets & 1-Click God-Roll Forge
    ID_COMBO_PRESETS,
    ID_BTN_PRESET_FORGE,
    ID_BTN_PRESET_GIVE,
    ID_BTN_PRESET_SAVE,
    ID_BTN_PRESET_DEL,

    // Owned LAN Remote Companion dialog controls
    ID_LAN_BTN_TOGGLE,
    ID_LAN_EDIT_PORT,
    ID_LAN_EDIT_PIN,
    ID_LAN_BTN_GEN_PIN,
    ID_LAN_BTN_APPLY,
    ID_LAN_EDIT_URL,
    ID_LAN_BTN_COPY_URL,
    ID_LAN_BTN_OPEN_BROWSER,
    ID_LAN_COMBO_IP,
    ID_LAN_BTN_FW_ALLOW,
    ID_LAN_BTN_FW_REMOVE,
    ID_LAN_BTN_MDNS_ANNOUNCE,
    ID_CORE_BASIC, ID_CORE_EXTRA,
    ID_MAP_SHORTCUTS, ID_MAP_FINLEY, ID_MAP_MARKERS,
    ID_MAP_SPOT_FIRST,
    ID_QOL_FIRST = ID_MAP_SPOT_FIRST + 9,
#ifdef NRFW_COOP_SYNC_PROTO
    ID_BTN_COOP_SYNC_PING = ID_QOL_FIRST + 16,
    ID_LBL_COOP_SYNC_STATUS,
#endif
    ID_CORE_LOADOUTS = ID_QOL_FIRST + 24,
    ID_COMBO_LOADOUTS,
    ID_EDIT_LOADOUT_NAME,
    ID_BTN_LOADOUT_SAVE,
    ID_BTN_LOADOUT_APPLY,
    ID_BTN_LOADOUT_DEL,
    ID_BTN_LOADOUT_REFRESH,
    ID_CORE_RATES,
    ID_EDIT_RATE_FIRST,
    ID_BTN_RATE_COMMIT_FIRST = ID_EDIT_RATE_FIRST + 3,
    ID_BTN_RATE_CANCEL_FIRST = ID_BTN_RATE_COMMIT_FIRST + 3,
};

constexpr std::array<int32_t, 5> kRatePresets = { 1, 2, 3, 5, 10 };

constexpr size_t kQolCount = 7;
constexpr int kQolInstagibIndex = 5;
constexpr std::array<const wchar_t*, kQolCount> kQolKeys{
    L"Num 1", L"Num 2", L"Num 3", L"Num 4", L"Num 5", L"Num 6", L"Num 7"
};

// Game order, top to bottom in each faction. Keep catalog/API order independent.
constexpr int kClassColumns = 6;
constexpr int kClassRows = 4;
constexpr int kCatalogCatPillCount = 9;
struct ClassColumn {
    uint32_t banner;
    std::array<int32_t, kClassRows> ids;
};
constexpr std::array<ClassColumn, kClassColumns> kClassGrid{{
    { nrfw::class_art::BornGod,     {  4, 31, 37, 12 } },
    { nrfw::class_art::Hunters,     { 24, 22, 21,  1 } },
    { nrfw::class_art::Guards,      { 17, 11, 30, 27 } },
    { nrfw::class_art::Scuttlers,   { 10,  2,  3, 29 } },
    { nrfw::class_art::SeveredHand, { 15, 34, 25, 16 } },
    { nrfw::class_art::Unspoken,    {  8, 40,  7,  9 } },
}};
constexpr const ClassCatalogEntry& GridClass(size_t index) noexcept {
    return *FindPlayableClass(kClassGrid[index / kClassRows].ids[index % kClassRows]);
}
static_assert(kClassColumns * kClassRows == kPlayableClassCount);
static_assert([] {
    for (const auto& cls : kPlayableClasses) {
        int matches = 0;
        for (const auto& col : kClassGrid) matches += std::count(col.ids.begin(), col.ids.end(), cls.classId);
        if (matches != 1) return false;
    }
    return true;
}(), "Every playable class must have exactly one grid tile");

enum class ButtonStyle {
    Normal,
    PrimaryGold,
    AccentTonal,
    DangerTonal,
    TopmostPill,
    LangPill,
    LanPill,
    SearchPill,
    ToggleTile,
    ClassTile,
    NavTab,
    SubTab,
    InvCatTab,
};

struct ButtonMeta {
    ButtonStyle style = ButtonStyle::Normal;
    const wchar_t* hotkeyLabel = nullptr;
    std::wstring title;
    nrfw::UiSprite iconNormal = nrfw::UiSprite::Count;
    nrfw::UiSprite iconSelected = nrfw::UiSprite::Count;
    HWND hwnd = nullptr;
    bool hovered = false;
    bool active = false;
    bool pending = false;
    bool badgeDot = false;
    bool disabled = false;
    float hoverProgress = 0.0f;
    float toggleProgress = 0.0f;
    bool toggleProgressInit = false;
};

struct UiLayout {
    int clientW = 940;
    int clientH = 774;

    // Persistent chrome
    RECT headerRc{};
    RECT logoRc{};
    RECT statusPill{};
    RECT headerDivider{};
    RECT forgeHostRc{};
    RECT moonknightFreewareBannerRc{};
    RECT toastBar{};
    RECT venompoolStampRc{};

    // Tab 0 (Core & Combat — 2 columns)
    RECT vitalsCard{};
    RECT combatStripCard{};
    RECT togglesCard{};
    struct RateRowLayout {
        RECT cardRc{};
        RECT titleRc{};
        RECT badgeRc{};
        RECT valueRc{};
        RECT sliderRc{};
        RECT trackRc{};
        std::array<RECT, 5> chipRcs{};
    };
    std::array<RateRowLayout, 3> rateRows_{};
    RECT parryRowRc{};
    RECT parryLabelRc{};
    RECT parrySliderRc{};
    RECT parryTrackRc{};
    RECT parryEditFrame{};
    RECT parryUnitRc{};
    RECT loadoutSelLabelRc{};
    RECT loadoutNameLabelRc{};
    RECT loadoutNameFrame{};
    RECT loadoutSummaryRc{};
    RECT levelCard{};
    RECT insightsCard{};

    // Tab 1 (Finley & World)
    RECT finleyAreaRc{};

    // Tab 2 (Presets bar & Favorite Quick-Spawn strip inside right panel)
    RECT presetBarRc{};
    RECT favBarRc{};
    std::array<RECT, 4> favChipRects{};
    RECT favStarRc{};

    // Tab 3 (2D Radar Compass)
    RECT radarCardRc{}, finderRc{};

    RECT hpBarTrack{};
    RECT staminaBarTrack{};
    RECT focusBarTrack{};

    RECT activeBanner{};
    RECT classBoard{};
    std::array<RECT, kClassColumns> factionHeaders{};
    std::array<RECT, kPlayableClassCount> classTiles{};
    RECT classDetails{};
    RECT levelHeaderRc{};
    RECT levelEditFrame{};
    RECT cerimDivider{};
    RECT cerimHeaderRc{};
    RECT cerimEditFrame{};
    RECT levelNoteRc{};
    RECT activeEditFrame{};
    RECT classEditFrame{};

    // Tab 1 (Authentic Visual Inventory + Right Inspector/Spawner/Affixes)
    RECT invPanel{};
    RECT goldIconRc{};
    RECT goldEditFrame{};
    RECT silverIconRc{};
    RECT silverEditFrame{};
    RECT copperIconRc{};
    RECT copperEditFrame{};
    RECT crucibleIconRc{};
    RECT crucibleEditFrame{};
    RECT bagSearchIconRc{};
    RECT bagSearchFrame{};
    RECT invCatDivider{};
    RECT invGridFrame{};
    RECT scribeBar{};
    RECT scribeTextRc{};

    RECT heroCard{};
    RECT heroTileRc{};
    RECT itemLevelFrame{};
    RECT itemCountFrame{};
    RECT potSockRect{};
    RECT potLinkRect{};
    RECT potStoredFrame{};

    RECT rightDetailCard{};
    RECT catSearchFrame{};
    std::array<RECT, kCatalogCatPillCount> catalogPillRects_{};
    RECT catListFrame{};
    RECT giveCountFrame{};
    RECT giveLevelFrame{};
    RECT transformInfoRc{};
    RECT selectedSlotBarRc{};
    RECT selectedSlotIconRc{};
    RECT selectedSlotLabelRc{};

    RECT curAffixHeaderRc{};
    RECT curAffixListFrame{};
    RECT affixTierFrame{};
    RECT affixExaltFrame{};
    RECT affixDividerRc{};
    RECT affixSearchFrame{};
    RECT catAffixListFrame{};

    // Tab 2 (Nearby Shortcuts Radar)
    RECT shortcutFilterCard{};
    RECT scSearchIconRc{};
    RECT scSearchFrame{};
    RECT scCountRc{};
    RECT shortcutListCard{};
    RECT shortcutColHeader{};
    RECT shortcutListFrame{};
    RECT shortcutActionCard{};

    // Tab 3 (Updates — Scheme B: Top bar + Left primary stage + Right quiet utility rail)
    RECT updTopBarRc{};
    RECT updSegFrameRc{};

    RECT trainerUpdCard{};
    RECT trainerProgTrack{};
    RECT trainerChangelogBox{};

    RECT zhUpdCard{};
    RECT zhProgTrack{};
    RECT zhChangelogBox{};

    RECT configCard{};
    RECT gameDirEditFrame{};
    RECT configDirTitleRc{};
    int  configSep1Y = 0;
    RECT configLanTitleRc{};
    RECT configLanHintRc{};
    int  configSep2Y = 0;
    RECT configDiagTitleRc{};
    RECT configDiagHintRc{};
    int  configSep3Y = 0;
    RECT configCopyrightRc{};
    int  configLinksRight = 0;
};

inline COLORREF RarityColor(uint8_t rarity) noexcept {
    switch (rarity) {
        case 1:  return RGB(0x6C, 0xB4, 0xFF); // Blue Magic
        case 2:  return RGB(0xC8, 0x8A, 0xFF); // Purple Plagued
        case 3:  return RGB(0xEE, 0xC2, 0x64); // Gold Unique
        default: return kTextPrimary;
    }
}

inline nrfw::UiSprite RaritySlotSprite(uint8_t rarity) noexcept {
    switch (rarity) {
        case 1:  return nrfw::UiSprite::SlotBgMagical;
        case 2:  return nrfw::UiSprite::SlotBgPlagued;
        case 3:  return nrfw::UiSprite::SlotBgUnique;
        default: return nrfw::UiSprite::SlotBgNormal;
    }
}

inline COLORREF AffixTypeColor(uint8_t enchType) noexcept {
    switch (enchType) {
        case 2:  return RGB(0xE0, 0x6C, 0x75);
        case 3:  return RGB(0x61, 0xAF, 0xEF);
        case 4:  return RGB(0xEE, 0xC2, 0x64);
        case 5:  return RGB(0x56, 0xB6, 0xC2);
        case 6:  return RGB(0x98, 0xC3, 0x79);
        default: return kTextSecondary;
    }
}

inline COLORREF ShortcutKindColor(nrfw::ShortcutKind kind) noexcept {
    switch (kind) {
        case nrfw::ShortcutKind::KickdownLadder:
        case nrfw::ShortcutKind::KickdownRope:
            return RGB(0xE5, 0xC0, 0x7B);
        case nrfw::ShortcutKind::Drawbridge:
            return kAccentGold;
        case nrfw::ShortcutKind::OneWayDoor:
        case nrfw::ShortcutKind::SpecialDoor:
            return RGB(0x6C, 0xB4, 0xFF);
        case nrfw::ShortcutKind::KeyLockedDoor:
            return RGB(0xC8, 0x8A, 0xFF);
        case nrfw::ShortcutKind::GateLever:
        case nrfw::ShortcutKind::BridgeLever:
        case nrfw::ShortcutKind::Trapdoor:
        case nrfw::ShortcutKind::ElevatorLever:
        case nrfw::ShortcutKind::MechanismLever:
            return RGB(0x56, 0xB6, 0xC2);
        case nrfw::ShortcutKind::PushCog:
            return RGB(0xE0, 0x90, 0x60);
        default:
            return kTextSecondary;
    }
}

inline bool MatchesShortcutTypeFilter(int filterIdx, nrfw::ShortcutKind kind) noexcept {
    switch (filterIdx) {
        case 1: // Ladders & Ropes
            return kind == nrfw::ShortcutKind::KickdownLadder ||
                   kind == nrfw::ShortcutKind::KickdownRope;
        case 2: // Drawbridges
            return kind == nrfw::ShortcutKind::Drawbridge;
        case 3: // Doors & Gates
            return kind == nrfw::ShortcutKind::OneWayDoor ||
                   kind == nrfw::ShortcutKind::KeyLockedDoor ||
                   kind == nrfw::ShortcutKind::SpecialDoor;
        case 4: // Levers & Trapdoors
            return kind == nrfw::ShortcutKind::GateLever ||
                   kind == nrfw::ShortcutKind::BridgeLever ||
                   kind == nrfw::ShortcutKind::Trapdoor ||
                   kind == nrfw::ShortcutKind::ElevatorLever ||
                   kind == nrfw::ShortcutKind::MechanismLever;
        case 5: // Push-Cogs
            return kind == nrfw::ShortcutKind::PushCog;
        default:
            return true;
    }
}

inline float ShortcutRadiusMetersFromIndex(int idx) noexcept {
    switch (idx) {
        case 0:  return 5.0f;
        case 1:  return 20.0f;
        case 2:  return 50.0f;
        case 3:  return 100.0f;
        default: return 0.0f; // 0 = All Loaded
    }
}

bool MatchesBagFilterTab(BagFilterTab tab, nrfw::ItemCat cat) noexcept {
    switch (tab) {
        case BagFilterTab::Worn:
            return true;
        case BagFilterTab::Gear:
            return nrfw::IsWeaponOrShieldCategory(cat) || nrfw::IsArmorCategory(cat) ||
                   cat == nrfw::ItemCat::Ring || cat == nrfw::ItemCat::Tool;
        case BagFilterTab::Food:
            return cat == nrfw::ItemCat::Food;
        case BagFilterTab::Consumables:
            return cat == nrfw::ItemCat::Consumable || cat == nrfw::ItemCat::Rune || cat == nrfw::ItemCat::Gem;
        case BagFilterTab::Crafting:
            return cat == nrfw::ItemCat::Material || cat == nrfw::ItemCat::Recipe;
        case BagFilterTab::Misc:
            return cat == nrfw::ItemCat::Housing || cat == nrfw::ItemCat::Other;
        default:
            return true;
    }
}

std::wstring ToLowerAscii(const std::wstring& s) {
    std::wstring out = s;
    for (wchar_t& ch : out) {
        if (ch >= L'A' && ch <= L'Z') {
            ch = static_cast<wchar_t>(ch - L'A' + L'a');
        }
    }
    return out;
}

std::vector<std::wstring> SplitSearchTokens(const std::wstring& raw) {
    std::wstring lower = ToLowerAscii(raw);
    std::vector<std::wstring> tokens;
    size_t i = 0;
    while (i < lower.size()) {
        while (i < lower.size() && (lower[i] == L' ' || lower[i] == L'\t')) ++i;
        size_t start = i;
        while (i < lower.size() && lower[i] != L' ' && lower[i] != L'\t') ++i;
        if (i > start) tokens.push_back(lower.substr(start, i - start));
    }
    return tokens;
}

bool ContainsAsciiICase(const wchar_t* haystack, const std::wstring& needleLower) noexcept {
    if (!haystack || needleLower.empty()) return false;
    const size_t nLen = needleLower.size();
    for (const wchar_t* p = haystack; *p != L'\0'; ++p) {
        size_t j = 0;
        while (j < nLen && p[j] != L'\0') {
            wchar_t c = p[j];
            if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
            if (c != needleLower[j]) break;
            ++j;
        }
        if (j == nLen) return true;
    }
    return false;
}

std::wstring FormatNumberWithCommas(int64_t val) {
    bool neg = val < 0;
    uint64_t absVal = neg
        ? (static_cast<uint64_t>(0) - static_cast<uint64_t>(val))
        : static_cast<uint64_t>(val);
    std::wstring raw = std::to_wstring(absVal);
    std::wstring out;
    out.reserve(raw.size() + raw.size() / 3 + 1);
    if (neg) out.push_back(L'-');
    size_t len = raw.size();
    for (size_t i = 0; i < len; ++i) {
        if (i > 0 && (len - i) % 3 == 0) out.push_back(L',');
        out.push_back(raw[i]);
    }
    return out;
}

std::wstring FormatVitalPair(float cur, float maxVal, bool inWorld) {
    if (!inWorld || maxVal <= 0.0f) return L"— / —";
    wchar_t buf[64]{};
    std::swprintf(buf, 64, L"%.1f / %.1f", static_cast<double>(cur), static_cast<double>(maxVal));
    return buf;
}

std::wstring CurrentTimePrefix() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t buf[24]{};
    std::swprintf(buf, 24, L"[%02u:%02u:%02u] ", st.wHour, st.wMinute, st.wSecond);
    return buf;
}

std::wstring GetEditText(HWND hEdit) {
    int len = GetWindowTextLengthW(hEdit);
    if (len <= 0) return {};
    std::wstring buf(static_cast<size_t>(len) + 1, L'\0');
    GetWindowTextW(hEdit, buf.data(), len + 1);
    buf.resize(static_cast<size_t>(len));
    return buf;
}

bool ParseEditInt(HWND hEdit, int32_t& outVal) {
    wchar_t buf[32]{};
    GetWindowTextW(hEdit, buf, 32);
    if (buf[0] == L'\0') return false;
    errno = 0;
    wchar_t* endPtr = nullptr;
    long long v = std::wcstoll(buf, &endPtr, 10);
    if (endPtr == buf || *endPtr != L'\0' || errno == ERANGE ||
        v < std::numeric_limits<int32_t>::min() || v > std::numeric_limits<int32_t>::max()) {
        return false;
    }
    outVal = static_cast<int32_t>(v);
    return true;
}

bool ParseOptionalEditInt(HWND hEdit, int32_t& outVal, bool& outEmpty) {
    wchar_t buf[32]{};
    GetWindowTextW(hEdit, buf, 32);
    if (buf[0] == L'\0') {
        outVal = 0;
        outEmpty = true;
        return true;
    }
    outEmpty = false;
    return ParseEditInt(hEdit, outVal);
}

bool ParseEditDouble(HWND hEdit, double& outVal) {
    wchar_t buf[32]{};
    GetWindowTextW(hEdit, buf, 32);
    const wchar_t* p = buf;
    while (*p == L' ' || *p == L'\t') ++p;
    if (*p == L'\0') return false;
    errno = 0;
    wchar_t* endPtr = nullptr;
    const double v = std::wcstod(p, &endPtr);
    if (endPtr == p || errno == ERANGE || !std::isfinite(v)) return false;
    while (*endPtr == L' ' || *endPtr == L'\t') ++endPtr;
    if (*endPtr != L'\0') return false;
    outVal = v;
    return true;
}

std::wstring FormatParryMultText(float mult) {
    wchar_t buf[16]{};
    std::swprintf(buf, std::size(buf), L"%.2f", std::clamp(mult, 1.0f, 3.0f));
    return buf;
}

const wchar_t* UpdatePhaseBadge(const nrfw::ChannelUpdateStatus& st, bool en) noexcept {
    switch (st.phase) {
        case nrfw::UpdatePhase::Checking:         return Tr(en, L"检测中...",   L"Checking...");
        case nrfw::UpdatePhase::Downloading:      return Tr(en, L"下载中...",   L"Downloading...");
        case nrfw::UpdatePhase::Verifying:        return Tr(en, L"校验中...",   L"Verifying...");
        case nrfw::UpdatePhase::WaitingGameClose: return Tr(en, L"等待关游戏",  L"Close Game");
        case nrfw::UpdatePhase::Applying:         return Tr(en, L"正在应用...", L"Applying...");
        case nrfw::UpdatePhase::Restarting:       return Tr(en, L"即将重启...", L"Restarting...");
        case nrfw::UpdatePhase::UpToDate:         return Tr(en, L"已是最新版",  L"Up to Date");
        case nrfw::UpdatePhase::UpdateAvailable:  return Tr(en, L"发现新版本",  L"Update Ready");
        case nrfw::UpdatePhase::Error:            return st.githubReachable
                                                       ? Tr(en, L"操作异常", L"Error")
                                                       : Tr(en, L"直连受限", L"Offline");
        case nrfw::UpdatePhase::Idle:
        default:                                  return Tr(en, L"待检测",      L"Ready");
    }
}

bool IsChannelBusy(nrfw::UpdatePhase phase) noexcept {
    return phase == nrfw::UpdatePhase::Checking ||
           phase == nrfw::UpdatePhase::Downloading ||
           phase == nrfw::UpdatePhase::Verifying ||
           phase == nrfw::UpdatePhase::Applying ||
           phase == nrfw::UpdatePhase::Restarting;
}

constexpr wchar_t kPropOrigProc[]  = L"NRFW_OrigProc";
constexpr wchar_t kPropBtnMeta[]   = L"NRFW_BtnMeta";
constexpr wchar_t kPropEnterCmd[]  = L"NRFW_EnterCmd";
constexpr wchar_t kPropEscCmd[]    = L"NRFW_EscCmd";
constexpr wchar_t kPropNavList[]   = L"NRFW_NavList";
constexpr wchar_t kPropEscClear[]  = L"NRFW_EscClear";
constexpr wchar_t kPropComboHost[] = L"NRFW_ComboHost";
constexpr wchar_t kPropComboHover[]= L"NRFW_ComboHover";
constexpr wchar_t kPropCatalogHost[] = L"NRFW_CatalogHost";

LRESULT CALLBACK HoverButtonSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto origProc = reinterpret_cast<WNDPROC>(GetPropW(hwnd, kPropOrigProc));
    auto* meta = reinterpret_cast<ButtonMeta*>(GetPropW(hwnd, kPropBtnMeta));

    switch (msg) {
        case WM_KEYDOWN: {
            if (!meta || meta->style != ButtonStyle::ClassTile) break;
            const int id = GetDlgCtrlID(hwnd);
            const int row = (id - ID_CLASS_TILE_FIRST) % kClassRows;
            int target = id;
            switch (wParam) {
                case VK_LEFT:  target -= kClassRows; break;
                case VK_RIGHT: target += kClassRows; break;
                case VK_UP:    if (row > 0) --target; break;
                case VK_DOWN:  if (row + 1 < kClassRows) ++target; break;
                case VK_HOME:  target = ID_CLASS_TILE_FIRST; break;
                case VK_END:   target = ID_CLASS_TILE_LAST; break;
                default: return CallWindowProcW(origProc, hwnd, msg, wParam, lParam);
            }
            if (target != id && target >= ID_CLASS_TILE_FIRST && target <= ID_CLASS_TILE_LAST) {
                HWND tile = GetDlgItem(GetParent(hwnd), target);
                SetFocus(tile);
                SendMessageW(tile, BM_CLICK, 0, 0);
            }
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (meta && !meta->hovered) {
                meta->hovered = true;
                TRACKMOUSEEVENT tme{};
                tme.cbSize = sizeof(tme);
                tme.dwFlags = TME_LEAVE;
                tme.hwndTrack = hwnd;
                TrackMouseEvent(&tme);
                InvalidateRect(hwnd, nullptr, FALSE);
                if (HWND root = GetAncestor(hwnd, GA_ROOT)) {
                    PostMessageW(root, kMsgWakeAnim, 0, 0);
                }
            }
            break;
        }
        case WM_MOUSELEAVE: {
            if (meta && meta->hovered) {
                meta->hovered = false;
                InvalidateRect(hwnd, nullptr, FALSE);
                if (HWND root = GetAncestor(hwnd, GA_ROOT)) {
                    PostMessageW(root, kMsgWakeAnim, 0, 0);
                }
            }
            break;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_NCDESTROY: {
            RemovePropW(hwnd, kPropOrigProc);
            RemovePropW(hwnd, kPropBtnMeta);
            if (origProc) {
                SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(origProc));
                return CallWindowProcW(origProc, hwnd, msg, wParam, lParam);
            }
            break;
        }
        default:
            break;
    }
    return origProc ? CallWindowProcW(origProc, hwnd, msg, wParam, lParam)
                    : DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK EditEnterSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto origProc = reinterpret_cast<WNDPROC>(GetPropW(hwnd, kPropOrigProc));
    auto enterCmd = static_cast<int>(reinterpret_cast<intptr_t>(GetPropW(hwnd, kPropEnterCmd)));
    auto escCmd   = static_cast<int>(reinterpret_cast<intptr_t>(GetPropW(hwnd, kPropEscCmd)));
    auto navList  = reinterpret_cast<HWND>(GetPropW(hwnd, kPropNavList));
    auto escClear = (reinterpret_cast<intptr_t>(GetPropW(hwnd, kPropEscClear)) != 0);

    if (msg == WM_KEYDOWN) {
        if (wParam == VK_RETURN && enterCmd != 0) {
            SendMessageW(GetParent(hwnd), WM_COMMAND, MAKEWPARAM(enterCmd, BN_CLICKED), 0);
            return 0;
        }
        if (wParam == VK_ESCAPE) {
            if (escCmd != 0) {
                SendMessageW(GetParent(hwnd), WM_COMMAND, MAKEWPARAM(escCmd, BN_CLICKED), 0);
                return 0;
            }
            if (escClear && GetWindowTextLengthW(hwnd) > 0) {
                SetWindowTextW(hwnd, L"");
                return 0;
            }
        }
        if ((wParam == VK_DOWN || wParam == VK_UP) && navList && IsWindowVisible(navList)) {
            LRESULT count = SendMessageW(navList, LB_GETCOUNT, 0, 0);
            if (count > 0) {
                LRESULT cur = SendMessageW(navList, LB_GETCURSEL, 0, 0);
                LRESULT next = (wParam == VK_DOWN)
                    ? ((cur < 0) ? 0 : std::min<LRESULT>(count - 1, cur + 1))
                    : ((cur <= 0) ? 0 : cur - 1);
                if (next != cur) {
                    SendMessageW(navList, LB_SETCURSEL, static_cast<WPARAM>(next), 0);
                    SendMessageW(GetParent(navList), WM_COMMAND,
                                 MAKEWPARAM(GetDlgCtrlID(navList), LBN_SELCHANGE),
                                 reinterpret_cast<LPARAM>(navList));
                }
                return 0;
            }
        }
    }
    if (msg == WM_CHAR && (wParam == L'\r' || wParam == 27)) {
        return 0;
    }
    if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS) {
        HWND parent = GetParent(hwnd);
        if (parent) InvalidateRect(parent, nullptr, FALSE);
    }
    if (msg == WM_NCDESTROY) {
        RemovePropW(hwnd, kPropOrigProc);
        RemovePropW(hwnd, kPropEnterCmd);
        RemovePropW(hwnd, kPropEscCmd);
        RemovePropW(hwnd, kPropNavList);
        RemovePropW(hwnd, kPropEscClear);
        if (origProc) {
            SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(origProc));
            return CallWindowProcW(origProc, hwnd, msg, wParam, lParam);
        }
    }
    return origProc ? CallWindowProcW(origProc, hwnd, msg, wParam, lParam)
                    : DefWindowProcW(hwnd, msg, wParam, lParam);
}

#include "ui_forge.hpp"

class MoonKnightVenompoolTrainerWindow {
    friend class NativeForge<MoonKnightVenompoolTrainerWindow>;
public:
    MoonKnightVenompoolTrainerWindow() = default;
    ~MoonKnightVenompoolTrainerWindow() {
        Shutdown();
    }

    int Run(HINSTANCE hInstance, int nCmdShow, const CliOptions& cliOpts = {}) {
        hInst_ = hInstance;
        cliOpts_ = cliOpts;

        INITCOMMONCONTROLSEX icc{};
        icc.dwSize = sizeof(icc);
        icc.dwICC = ICC_STANDARD_CLASSES;
        InitCommonControlsEx(&icc);

        brushes_.Create();
        moonknightAssets_.Initialize(hInst_, nrfw::kAssetPakResourceId);

        const int bigIconW = std::max(32, GetSystemMetrics(SM_CXICON));
        const int bigIconH = std::max(32, GetSystemMetrics(SM_CYICON));
        const int smIconW  = std::max(16, GetSystemMetrics(SM_CXSMICON));
        const int smIconH  = std::max(16, GetSystemMetrics(SM_CYSMICON));
        hAppIconBig_ = static_cast<HICON>(LoadImageW(
            hInst_, MAKEINTRESOURCEW(kAppIconResourceId), IMAGE_ICON, bigIconW, bigIconH, LR_DEFAULTCOLOR));
        hAppIconSmall_ = static_cast<HICON>(LoadImageW(
            hInst_, MAKEINTRESOURCEW(kAppIconResourceId), IMAGE_ICON, smIconW, smIconH, LR_DEFAULTCOLOR));

        WNDCLASSEXW wc{};
        wc.cbSize        = sizeof(wc);
        wc.style         = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
        wc.lpfnWndProc   = StaticWndProc;
        wc.hInstance     = hInst_;
        wc.hIcon         = hAppIconBig_;
        wc.hIconSm       = hAppIconSmall_;
        wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = brushes_.bgWindow;
        wc.lpszClassName = kWindowClassName;
        if (!RegisterClassExW(&wc)) return 1;

        WNDCLASSEXW gc{};
        gc.cbSize        = sizeof(gc);
        gc.style         = CS_HREDRAW | CS_VREDRAW;
        gc.lpfnWndProc   = StaticGridWndProc;
        gc.hInstance     = hInst_;
        gc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
        gc.hbrBackground = brushes_.bgInput;
        gc.lpszClassName = kGridClassName;
        if (!RegisterClassExW(&gc)) return 1;

        WNDCLASSEXW lc{};
        lc.cbSize        = sizeof(lc);
        lc.style         = CS_HREDRAW | CS_VREDRAW;
        lc.lpfnWndProc   = StaticLanDlgWndProc;
        lc.hInstance     = hInst_;
        lc.hIcon         = hAppIconBig_;
        lc.hIconSm       = hAppIconSmall_;
        lc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
        lc.hbrBackground = brushes_.bgWindow;
        lc.lpszClassName = kLanDlgClassName;
        RegisterClassExW(&lc);

        POINT cursorPt{};
        GetCursorPos(&cursorPt);
        HMONITOR hMon = MonitorFromPoint(cursorPt, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        GetMonitorInfoW(hMon, &mi);

        DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
        rawDpi_ = GetWindowDpiSafe(nullptr);
        dpi_ = ClampEffectiveDpiForWorkArea(rawDpi_, mi.rcWork, style, 0);
        int desiredClientW = Scale(kDefaultClientW, dpi_);
        int desiredClientH = Scale(kDefaultClientH, dpi_);

        RECT adj = { 0, 0, desiredClientW, desiredClientH };
        AdjustWindowRectForDpiSafe(&adj, style, FALSE, 0, rawDpi_);
        int winW = adj.right - adj.left;
        int winH = adj.bottom - adj.top;

        RECT minAdj = { 0, 0, Scale(kMinClientW, dpi_), Scale(kMinClientH, dpi_) };
        AdjustWindowRectForDpiSafe(&minAdj, style, FALSE, 0, rawDpi_);
        int minWinW = minAdj.right - minAdj.left;
        int minWinH = minAdj.bottom - minAdj.top;

        int workW = mi.rcWork.right - mi.rcWork.left;
        int workH = mi.rcWork.bottom - mi.rcWork.top;
        if (winW > workW - 20) winW = std::max(minWinW, workW - 20);
        if (winH > workH - 20) winH = std::max(minWinH, workH - 20);

        int posX = mi.rcWork.left + (workW - winW) / 2;
        int posY = mi.rcWork.top + (workH - winH) / 2;

        isEn_ = !DetectSystemIsChinese();
        const std::wstring initTitle = BuildWindowTitle();
        hwnd_ = CreateWindowExW(
            0, kWindowClassName, initTitle.c_str(), style,
            posX, posY, winW, winH,
            nullptr, nullptr, hInst_, this);

        if (!hwnd_) return 1;

        if (hAppIconBig_)   SendMessageW(hwnd_, WM_SETICON, ICON_BIG,   reinterpret_cast<LPARAM>(hAppIconBig_));
        if (hAppIconSmall_) SendMessageW(hwnd_, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(hAppIconSmall_));

        ApplyDarkTitleBar(hwnd_);
        ShowWindow(hwnd_, nCmdShow);
        UpdateWindow(hwnd_);

        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (msg.message == WM_KEYDOWN && (GetKeyState(VK_CONTROL) & 0x8000) != 0) {
                HWND focused = GetFocus();
                HWND root = focused ? GetAncestor(focused, GA_ROOT) : nullptr;
                if (msg.wParam == 'K') {
                    ToggleCommandPalette();
                    continue;
                }
                if (root == hwnd_ && msg.wParam == 'F' && FocusActiveSearchBox()) {
                    continue;
                }
                if (root == hwnd_ && msg.wParam >= '1' && msg.wParam <= '5') {
                    static constexpr ActiveTab kVisualTabOrder[5] = {
                        ActiveTab::Core, ActiveTab::Finley, ActiveTab::Items,
                        ActiveTab::Forge, ActiveTab::Updates
                    };
                    SwitchTab(kVisualTabOrder[static_cast<size_t>(msg.wParam - '1')]);
                    continue;
                }
            }
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN &&
                IsWorldShortcutsActive() && GetFocus() == hListShortcuts_) {
                SendMessageW(hwnd_, WM_COMMAND, MAKEWPARAM(ID_BTN_SC_TRIGGER, BN_CLICKED), 0);
                continue;
            }
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_TAB) {
                HWND focused = GetFocus();
                HWND root = focused ? GetAncestor(focused, GA_ROOT) : nullptr;
                if (root == hwnd_) {
                    bool prev = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                    HWND tabContainer = (focused && GetParent(focused) == hInvGrid_) ? hInvGrid_ : hwnd_;
                    HWND startCtrl = (focused == tabContainer) ? nullptr : focused;
                    HWND nextCtrl = GetNextDlgTabItem(tabContainer, startCtrl, prev ? TRUE : FALSE);
                    if (nextCtrl) {
                        SetFocus(nextCtrl);
                        wchar_t cls[16]{};
                        if (GetClassNameW(nextCtrl, cls, 16) > 0 && lstrcmpiW(cls, L"Edit") == 0) {
                            SendMessageW(nextCtrl, EM_SETSEL, 0, -1);
                        }
                        continue;
                    }
                }
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        return static_cast<int>(msg.wParam);
    }

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        MoonKnightVenompoolTrainerWindow* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            self = reinterpret_cast<MoonKnightVenompoolTrainerWindow*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            self->hwnd_ = hwnd;
        } else {
            self = reinterpret_cast<MoonKnightVenompoolTrainerWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        return self ? self->WndProc(hwnd, msg, wParam, lParam) : DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    static LRESULT CALLBACK StaticGridWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        MoonKnightVenompoolTrainerWindow* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            self = reinterpret_cast<MoonKnightVenompoolTrainerWindow*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            self->hInvGrid_ = hwnd;
        } else {
            self = reinterpret_cast<MoonKnightVenompoolTrainerWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        return self ? self->GridWndProc(hwnd, msg, wParam, lParam) : DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    static LRESULT CALLBACK StaticLanDlgWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        MoonKnightVenompoolTrainerWindow* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            self = reinterpret_cast<MoonKnightVenompoolTrainerWindow*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            self->hLanDlg_ = hwnd;
        } else {
            self = reinterpret_cast<MoonKnightVenompoolTrainerWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        return self ? self->LanDlgWndProc(hwnd, msg, wParam, lParam) : DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    static LRESULT CALLBACK StaticCatalogListProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        auto origProc = reinterpret_cast<WNDPROC>(GetPropW(hwnd, kPropOrigProc));
        auto* self = reinterpret_cast<MoonKnightVenompoolTrainerWindow*>(GetPropW(hwnd, kPropCatalogHost));
        if (msg == WM_NCDESTROY) {
            RemovePropW(hwnd, kPropOrigProc);
            RemovePropW(hwnd, kPropCatalogHost);
            if (origProc) {
                SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(origProc));
                return CallWindowProcW(origProc, hwnd, msg, wParam, lParam);
            }
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        }
        if (!self) {
            return origProc ? CallWindowProcW(origProc, hwnd, msg, wParam, lParam) : DefWindowProcW(hwnd, msg, wParam, lParam);
        }
        auto hitTestCatalog = [&](int mx, int my, int& outRow, int& outIdx, int& outBtn) -> bool {
            outRow = -1;
            outIdx = -1;
            outBtn = 0;
            const LPARAM lpt = MAKELPARAM(mx, my);
            const DWORD res = static_cast<DWORD>(SendMessageW(hwnd, LB_ITEMFROMPOINT, 0, lpt));
            if (HIWORD(res) != 0) return false;
            const int row = static_cast<int>(LOWORD(res));
            if (row < 0) return false;
            RECT rowRc{};
            if (SendMessageW(hwnd, LB_GETITEMRECT, static_cast<WPARAM>(row), reinterpret_cast<LPARAM>(&rowRc)) == LB_ERR) return false;
            if (!PtInRect(&rowRc, { mx, my })) return false;
            RECT leftRc{}, rightRc{};
            self->CalcCatalogCardRects(rowRc.right - rowRc.left, rowRc.bottom - rowRc.top, leftRc, rightRc);
            OffsetRect(&leftRc, rowRc.left, rowRc.top);
            OffsetRect(&rightRc, rowRc.left, rowRc.top);
            int col = -1;
            RECT cardRc{};
            if (PtInRect(&leftRc, { mx, my })) { col = 0; cardRc = leftRc; }
            else if (PtInRect(&rightRc, { mx, my })) { col = 1; cardRc = rightRc; }
            else return false;
            const size_t idx = static_cast<size_t>(row) * 2 + static_cast<size_t>(col);
            if (idx >= self->filteredCatalogItems_.size()) return false;
            size_t total = 0;
            const auto* items = nrfw::GetCatalogItems(total);
            const size_t catIdx = self->filteredCatalogItems_[idx];
            if (!items || catIdx >= total) return false;
            const auto caps = nrfw::QueryItemCapabilities(items[catIdx].guid, items[catIdx].cat);
            RECT btn1Rc{}, btn10Rc{};
            self->CalcCatalogCardButtons(cardRc, caps.isStackable, btn1Rc, btn10Rc);
            outRow = row;
            outIdx = static_cast<int>(idx);
            if (caps.isStackable && PtInRect(&btn10Rc, { mx, my })) outBtn = 2;
            else if (PtInRect(&btn1Rc, { mx, my })) outBtn = 1;
            else outBtn = 0;
            return true;
        };
        auto invalidateRow = [&](int row) {
            if (row < 0) return;
            RECT r{};
            if (SendMessageW(hwnd, LB_GETITEMRECT, static_cast<WPARAM>(row), reinterpret_cast<LPARAM>(&r)) != LB_ERR) {
                InvalidateRect(hwnd, &r, FALSE);
            }
        };

        switch (msg) {
            case WM_MOUSEMOVE: {
                if (!self->catalogMouseTracked_) {
                    self->catalogMouseTracked_ = true;
                    TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
                    TrackMouseEvent(&tme);
                }
                int row = -1, idx = -1, btn = 0;
                hitTestCatalog(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), row, idx, btn);
                if (idx != self->catalogHoverIdx_ || btn != self->catalogHoverBtn_) {
                    const int prevRow = (self->catalogHoverIdx_ >= 0) ? (self->catalogHoverIdx_ / 2) : -1;
                    self->catalogHoverIdx_ = idx;
                    self->catalogHoverBtn_ = btn;
                    if (prevRow >= 0) invalidateRow(prevRow);
                    if (row >= 0 && row != prevRow) invalidateRow(row);
                }
                return 0;
            }
            case WM_MOUSELEAVE: {
                self->catalogMouseTracked_ = false;
                if (self->catalogHoverIdx_ != -1 || self->catalogHoverBtn_ != 0) {
                    const int prevRow = (self->catalogHoverIdx_ >= 0) ? (self->catalogHoverIdx_ / 2) : -1;
                    self->catalogHoverIdx_ = -1;
                    self->catalogHoverBtn_ = 0;
                    invalidateRow(prevRow);
                }
                return 0;
            }
            case WM_LBUTTONDOWN: {
                int row = -1, idx = -1, btn = 0;
                if (hitTestCatalog(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), row, idx, btn)) {
                    const int prevRow = (self->selectedCatalogIdx_ >= 0) ? (self->selectedCatalogIdx_ / 2) : -1;
                    self->selectedCatalogIdx_ = idx;
                    SendMessageW(hwnd, LB_SETCURSEL, static_cast<WPARAM>(row), 0);
                    self->UpdateSpawnerControlsForSelection();
                    if (prevRow >= 0) invalidateRow(prevRow);
                    if (row != prevRow) invalidateRow(row);
                    InvalidateRect(self->hwnd_, &self->layout_.rightDetailCard, FALSE);
                    if (btn == 1 || btn == 2) {
                        size_t total = 0;
                        const auto* items = nrfw::GetCatalogItems(total);
                        const size_t catIdx = self->filteredCatalogItems_[static_cast<size_t>(idx)];
                        if (items && catIdx < total) {
                            self->QuickSpawnCatalogItem(items[catIdx], (btn == 2) ? 10 : 1);
                        }
                    }
                }
                SetFocus(hwnd);
                return 0;
            }
            case WM_LBUTTONDBLCLK: {
                int row = -1, idx = -1, btn = 0;
                if (hitTestCatalog(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), row, idx, btn) && btn == 0) {
                    self->selectedCatalogIdx_ = idx;
                    SendMessageW(hwnd, LB_SETCURSEL, static_cast<WPARAM>(row), 0);
                    self->UpdateSpawnerControlsForSelection();
                    SendMessageW(self->hwnd_, WM_COMMAND, MAKEWPARAM(ID_BTN_GIVE_ITEM, BN_CLICKED), 0);
                    return 0;
                }
                return 0;
            }
            case WM_KEYDOWN: {
                const int count = static_cast<int>(self->filteredCatalogItems_.size());
                if (count <= 0) break;
                int cur = (self->selectedCatalogIdx_ >= 0 && self->selectedCatalogIdx_ < count) ? self->selectedCatalogIdx_ : 0;
                int next = cur;
                if (wParam == VK_LEFT)  next = std::max(0, cur - 1);
                else if (wParam == VK_RIGHT) next = std::min(count - 1, cur + 1);
                else if (wParam == VK_UP)    next = std::max(0, cur - 2);
                else if (wParam == VK_DOWN)  next = std::min(count - 1, cur + 2);
                else if (wParam == VK_RETURN) {
                    SendMessageW(self->hwnd_, WM_COMMAND, MAKEWPARAM(ID_BTN_GIVE_ITEM, BN_CLICKED), 0);
                    return 0;
                } else break;
                if (next != cur) {
                    const int prevRow = cur / 2;
                    const int nextRow = next / 2;
                    self->selectedCatalogIdx_ = next;
                    SendMessageW(hwnd, LB_SETCURSEL, static_cast<WPARAM>(nextRow), 0);
                    self->UpdateSpawnerControlsForSelection();
                    invalidateRow(prevRow);
                    if (nextRow != prevRow) invalidateRow(nextRow);
                    InvalidateRect(self->hwnd_, &self->layout_.rightDetailCard, FALSE);
                }
                return 0;
            }
            default:
                break;
        }
        return origProc ? CallWindowProcW(origProc, hwnd, msg, wParam, lParam) : DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    static LRESULT CALLBACK StaticDarkComboProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        auto origProc = reinterpret_cast<WNDPROC>(GetPropW(hwnd, kPropOrigProc));
        auto* self = reinterpret_cast<MoonKnightVenompoolTrainerWindow*>(GetPropW(hwnd, kPropComboHost));

        switch (msg) {
            case WM_ERASEBKGND:
                return 1;
            case WM_MOUSEMOVE: {
                if (reinterpret_cast<intptr_t>(GetPropW(hwnd, kPropComboHover)) == 0) {
                    SetPropW(hwnd, kPropComboHover, reinterpret_cast<HANDLE>(static_cast<intptr_t>(1)));
                    TRACKMOUSEEVENT tme{};
                    tme.cbSize = sizeof(tme);
                    tme.dwFlags = TME_LEAVE;
                    tme.hwndTrack = hwnd;
                    TrackMouseEvent(&tme);
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                break;
            }
            case WM_MOUSELEAVE: {
                if (reinterpret_cast<intptr_t>(GetPropW(hwnd, kPropComboHover)) != 0) {
                    SetPropW(hwnd, kPropComboHover, reinterpret_cast<HANDLE>(static_cast<intptr_t>(0)));
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                break;
            }
            case WM_PAINT: {
                if (self) {
                    self->PaintDarkComboBox(hwnd);
                    return 0;
                }
                break;
            }
            case WM_SETFOCUS:
            case WM_KILLFOCUS:
            case WM_ENABLE:
            case CB_SETCURSEL:
            case CB_RESETCONTENT: {
                LRESULT res = origProc ? CallWindowProcW(origProc, hwnd, msg, wParam, lParam)
                                       : DefWindowProcW(hwnd, msg, wParam, lParam);
                InvalidateRect(hwnd, nullptr, FALSE);
                return res;
            }
            case WM_NCDESTROY: {
                RemovePropW(hwnd, kPropOrigProc);
                RemovePropW(hwnd, kPropComboHost);
                RemovePropW(hwnd, kPropComboHover);
                if (origProc) {
                    SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(origProc));
                    return CallWindowProcW(origProc, hwnd, msg, wParam, lParam);
                }
                break;
            }
            default:
                break;
        }
        return origProc ? CallWindowProcW(origProc, hwnd, msg, wParam, lParam)
                        : DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    static std::wstring ReadComboItemText(HWND cb, int index) {
        if (!cb || index < 0) return {};
        const LRESULT len = SendMessageW(cb, CB_GETLBTEXTLEN, static_cast<WPARAM>(index), 0);
        if (len <= 0 || len == CB_ERR || len > 16384) return {};
        std::wstring text(static_cast<size_t>(len), L'\0');
        const LRESULT copied = SendMessageW(cb, CB_GETLBTEXT, static_cast<WPARAM>(index),
                                            reinterpret_cast<LPARAM>(text.data()));
        if (copied == CB_ERR) return {};
        if (copied >= 0 && static_cast<size_t>(copied) <= text.size()) {
            text.resize(static_cast<size_t>(copied));
        }
        return text;
    }

    void PaintDarkComboBox(HWND hwnd) {
        PAINTSTRUCT ps{};
        HDC targetDc = BeginPaint(hwnd, &ps);
        RECT cr{};
        GetClientRect(hwnd, &cr);
        const int w = cr.right - cr.left;
        const int h = cr.bottom - cr.top;
        if (w <= 0 || h <= 0) {
            EndPaint(hwnd, &ps);
            return;
        }

        HDC scratchDc = EnsureItemScratch(targetDc, w, h);
        HDC drawDc = scratchDc ? scratchDc : targetDc;

        RECT local = { 0, 0, w, h };
        FillSolidRect(drawDc, local, kBgCard);

        const bool enabled = (IsWindowEnabled(hwnd) != FALSE);
        const bool focused = (GetFocus() == hwnd);
        const bool dropped = (SendMessageW(hwnd, CB_GETDROPPEDSTATE, 0, 0) != FALSE);
        const bool hovered = (reinterpret_cast<intptr_t>(GetPropW(hwnd, kPropComboHover)) != 0);

        const COLORREF fill = enabled
            ? ((hovered && !dropped) ? RGB(0x19, 0x17, 0x14) : kBgInput)
            : RGB(0x16, 0x14, 0x12);
        const COLORREF border = ((focused || dropped) && enabled)
            ? kBorderGold
            : ((hovered && enabled) ? kBorderHover : CLR_INVALID);

        const int rad = S(5);
        DrawRoundRect(drawDc, local, rad, fill, border, (border != CLR_INVALID) ? 1 : 0);
        if (border == CLR_INVALID) {
            const int inset = std::max(2, rad);
            if (w > inset * 2) {
                DrawHLine(drawDc, inset, w - inset, h - 1,
                          enabled ? RGB(0x2B, 0x26, 0x20) : RGB(0x20, 0x1D, 0x19));
            }
        }

        const int ctlId = GetDlgCtrlID(hwnd);
        const LRESULT sel = SendMessageW(hwnd, CB_GETCURSEL, 0, 0);
        if (sel >= 0) {
            const std::wstring text = ReadComboItemText(hwnd, static_cast<int>(sel));
            COLORREF txtCol = kTextPrimary;
            if (!enabled) {
                txtCol = kTextMuted;
            } else if (ctlId == ID_COMBO_ITEM_RARITY && sel < 4) {
                txtCol = RarityColor(static_cast<uint8_t>(sel));
            } else if (ctlId == ID_COMBO_GIVE_RARITY && sel >= 1 && sel <= 3) {
                txtCol = RarityColor(static_cast<uint8_t>(sel - 1));
            }
            RECT txtRc = { S(7), 0, std::max(S(14), w - S(20)), h };
            DrawTextStyled(drawDc, text.c_str(), txtRc, venompoolFonts_.small, txtCol,
                           DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }

        // Minimal warm-stone downward chevron (zero harsh white button!)
        const int cx = w - S(10);
        const int cy = h / 2;
        const int arm = std::max(3, S(3));
        POINT tri[3] = {
            { cx - arm, cy - arm / 2 },
            { cx + arm, cy - arm / 2 },
            { cx,       cy + arm / 2 + 1 }
        };
        const COLORREF arrowCol = !enabled
            ? kTextMuted
            : ((focused || dropped || hovered) ? kAccentGold : kTextSecondary);
        HGDIOBJ oldBr  = SelectObject(drawDc, GetStockObject(DC_BRUSH));
        HGDIOBJ oldPen = SelectObject(drawDc, GetStockObject(NULL_PEN));
        SetDCBrushColor(drawDc, arrowCol);
        Polygon(drawDc, tri, 3);
        SelectObject(drawDc, oldBr);
        SelectObject(drawDc, oldPen);

        if (scratchDc) {
            BitBlt(targetDc, 0, 0, w, h, scratchDc, 0, 0, SRCCOPY);
        }
        EndPaint(hwnd, &ps);
    }

    int S(int px96) const noexcept {
        return Scale(px96, dpi_);
    }

    bool DrawUiSprite(HDC hdc, nrfw::UiSprite s, const RECT& rc, BYTE alpha = 255, bool keepAspect = true) {
        if (!moonknightAssets_.IsLoaded() || s == nrfw::UiSprite::Count) return false;
        return moonknightAssets_.DrawSprite(hdc, nrfw::GetUiSpriteAssetIndex(s), rc, alpha, keepAspect, true);
    }

    void DrawPainterlySurface(HDC hdc, const RECT& rc, int radius, COLORREF fill,
                              bool warmWash = true, BYTE washAlpha = 24) {
        DrawRoundRect(hdc, rc, radius, fill, CLR_INVALID, 0);
        if (moonknightAssets_.IsLoaded() && washAlpha > 0) {
            const nrfw::UiSprite washSp = warmWash
                ? nrfw::UiSprite::CanvasWashUmber
                : nrfw::UiSprite::CanvasWashMist;
            moonknightAssets_.DrawSpriteRoundedCover(
                hdc, nrfw::GetUiSpriteAssetIndex(washSp), rc, radius, washAlpha, true);
        }
    }

    void DrawPainterlyDivider(HDC hdc, const RECT& rc, BYTE alpha = 125) {
        if (!DrawUiSprite(hdc, nrfw::UiSprite::DividerInventory, rc, alpha, false)) {
            DrawHLine(hdc, rc.left, rc.right, (rc.top + rc.bottom) / 2, RGB(0x25, 0x21, 0x1D));
        }
    }

    int MeasureSingleLineWidth(HDC hdc, const wchar_t* text, HFONT font) const noexcept {
        if (!text || text[0] == L'\0') return 0;
        RECT calcRc = { 0, 0, 0, 0 };
        HGDIOBJ oldFont = SelectObject(hdc, font);
        DrawTextW(hdc, text, -1, &calcRc, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(hdc, oldFont);
        return std::max(0, static_cast<int>(calcRc.right - calcRc.left));
    }

    void DrawPainterlyCardHeader(HDC hdc, const RECT& rc,
                                 const wchar_t* title,
                                 const wchar_t* subtitle = nullptr,
                                 COLORREF subtitleColor = kTextMuted,
                                 HFONT subtitleFont = nullptr,
                                 nrfw::UiSprite titleIcon = nrfw::UiSprite::Count) {
        const int rad = S(10);
        DrawPainterlySurface(hdc, rc, rad, kBgCard, true, 22);

        const int padX = S(14);
        const int padY = S(9);
        int titleLeft = rc.left + padX;

        if (titleIcon != nrfw::UiSprite::Count && moonknightAssets_.IsLoaded()) {
            const int icSz = S(16);
            RECT icRc = { titleLeft, rc.top + padY + S(1), titleLeft + icSz, rc.top + padY + S(1) + icSz };
            DrawUiSprite(hdc, titleIcon, icRc, 215, true);
            titleLeft = icRc.right + S(6);
        } else if (moonknightAssets_.IsLoaded()) {
            const int pipSz = S(12);
            RECT pipRc = { titleLeft, rc.top + padY + S(3), titleLeft + pipSz, rc.top + padY + S(3) + pipSz };
            DrawUiSprite(hdc, nrfw::UiSprite::PipDiamondOn, pipRc, 205, true);
            titleLeft = pipRc.right + S(6);
        } else {
            const int dRad = std::max(3, S(3));
            DrawDiamond(hdc, titleLeft + dRad, rc.top + padY + S(9), dRad, kAccentGold);
            titleLeft += dRad * 2 + S(7);
        }

        const int innerR = rc.right - padX;
        const int availW = std::max(S(40), innerR - titleLeft);
        const int gap = S(12);
        HFONT subFont = subtitleFont ? subtitleFont : venompoolFonts_.small;

        int titleRight = innerR;
        if (subtitle && subtitle[0] != L'\0') {
            const int titleW = MeasureSingleLineWidth(hdc, title, venompoolFonts_.section) + S(4);
            const int subW   = MeasureSingleLineWidth(hdc, subtitle, subFont) + S(4);
            int allocTitleW = titleW;
            if (titleW + gap + subW > availW) {
                // Keep title generous while reserving space for subtitle
                const int maxTitleW = std::max(S(80), availW - std::min(subW, availW * 42 / 100) - gap);
                allocTitleW = std::min(titleW, maxTitleW);
            }
            titleRight = std::min(innerR, titleLeft + allocTitleW);
            RECT subRc = {
                std::min(innerR, titleRight + gap),
                rc.top + padY,
                innerR,
                rc.top + padY + S(19)
            };
            if (subRc.right > subRc.left + S(12)) {
                DrawTextStyled(hdc, subtitle, subRc, subFont, subtitleColor,
                               DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }
        }

        RECT titleRc = {
            titleLeft,
            rc.top + padY,
            titleRight,
            rc.top + padY + S(19)
        };
        DrawTextStyled(hdc, title, titleRc, venompoolFonts_.section, kTextSection,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        RECT divRc = { rc.left + padX, rc.top + S(31), rc.right - padX, rc.top + S(36) };
        DrawPainterlyDivider(hdc, divRc, 120);
    }

    static nrfw::ItemCapabilities QueryBagItemCapabilities(
        const nrfw::BagItemSnapshot& bagItem,
        const nrfw::CatalogItem* cat) noexcept {
        nrfw::ItemCapabilities caps = nrfw::QueryItemCapabilities(
            bagItem.itemGuid, cat ? cat->cat : nrfw::ItemCat::Other);
        if (!cat) {
            // Align with ExecuteEditBagItemStats fallback for catalog-absent future items.
            const bool isLiveUnique = (bagItem.rarity == 3u);
            caps.isEnchantable = bagItem.hasEnchantment;
            caps.hasStatsAndDurability = bagItem.hasStats || bagItem.hasDurability || bagItem.hasEnchantment;
            caps.canHaveSockets = bagItem.hasEnchantment;
            caps.usesPotential = bagItem.hasEnchantment && !isLiveUnique;
            caps.canAddFusionLinks = caps.usesPotential;
            caps.maxSafeForcedRarity = (bagItem.hasEnchantment && !isLiveUnique) ? 2 : -1;
        } else if (!bagItem.hasEnchantment && !cat->isUnique) {
            // Only a known socketable Unique can create its missing component.
            caps.canHaveSockets = false;
        }
        return caps;
    }

    static bool IsBagItemStackable(const nrfw::BagItemSnapshot& item) noexcept {
        if (item.hasEnchantment || item.hasWeapon || item.hasStats) return false;
        const auto* cat = nrfw::FindCatalogItemByGuid(item.itemGuid);
        return nrfw::QueryItemCapabilities(item.itemGuid, cat ? cat->cat : nrfw::ItemCat::Other).isStackable;
    }

    bool FocusActiveSearchBox() {
        if (activeTab_ == ActiveTab::Forge) return forge_.FocusSearch((GetKeyState(VK_SHIFT) & 0x8000) != 0);
        if (IsWorldShortcutsActive()) {
            if (hEditScSearch_ && IsWindowVisible(hEditScSearch_)) {
                SetFocus(hEditScSearch_);
                SendMessageW(hEditScSearch_, EM_SETSEL, 0, -1);
                return true;
            }
            return false;
        }
        if (activeTab_ != ActiveTab::Items) return false;
        HWND target = (rightMode_ == RightItemsMode::Spawn) ? hEditCatalogSearch_
                                                            : hEditAffixSearch_;
        if ((GetKeyState(VK_SHIFT) & 0x8000) != 0) {
            target = hEditBagSearch_;
        }
        if (target && IsWindowVisible(target)) {
            SetFocus(target);
            SendMessageW(target, EM_SETSEL, 0, -1);
            return true;
        }
        return false;
    }

    void DestroyCachedBuffers() noexcept {
        auto freeBuf = [](HDC& dc, HBITMAP& bmp, HGDIOBJ& oldBmp, int& w, int& h) {
            if (dc && oldBmp) {
                SelectObject(dc, oldBmp);
                oldBmp = nullptr;
            }
            if (bmp) {
                DeleteObject(bmp);
                bmp = nullptr;
            }
            if (dc) {
                DeleteDC(dc);
                dc = nullptr;
            }
            w = 0;
            h = 0;
        };
        freeBuf(mainBackDc_, mainBackBmp_, mainBackOldBmp_, mainBufW_, mainBufH_);
        freeBuf(mainBgDc_,   mainBgBmp_,   mainBgOldBmp_,   mainBgW_,  mainBgH_);
        freeBuf(gridBackDc_, gridBackBmp_, gridBackOldBmp_, gridBufW_, gridBufH_);
        freeBuf(gridBgDc_,   gridBgBmp_,   gridBgOldBmp_,   gridBgW_,  gridBgH_);
        freeBuf(itemScratchDc_, itemScratchBmp_, itemScratchOldBmp_, itemScratchW_, itemScratchH_);
        finleyWorldView_.InvalidateCache();
        radarWidget_.InvalidateCache();
    }

    HDC EnsureItemScratch(HDC refHdc, int w, int h) noexcept {
        if (w <= 0 || h <= 0) return nullptr;
        if (!itemScratchDc_) {
            itemScratchDc_ = CreateCompatibleDC(refHdc);
            if (!itemScratchDc_) return nullptr;
        }
        if (!itemScratchBmp_ || w > itemScratchW_ || h > itemScratchH_) {
            const int newW = std::max(w, itemScratchW_);
            const int newH = std::max(h, itemScratchH_);
            if (itemScratchOldBmp_) {
                SelectObject(itemScratchDc_, itemScratchOldBmp_);
                itemScratchOldBmp_ = nullptr;
            }
            if (itemScratchBmp_) {
                DeleteObject(itemScratchBmp_);
                itemScratchBmp_ = nullptr;
            }
            itemScratchBmp_ = CreateCompatibleBitmap(refHdc, newW, newH);
            if (!itemScratchBmp_) {
                itemScratchW_ = itemScratchH_ = 0;
                return nullptr;
            }
            itemScratchOldBmp_ = SelectObject(itemScratchDc_, itemScratchBmp_);
            itemScratchW_ = newW;
            itemScratchH_ = newH;
        }
        return itemScratchDc_;
    }

    bool EnsureMainBuffers(HDC refHdc, int cw, int ch) {
        if (cw <= 0 || ch <= 0) return false;
        if (mainBackDc_ && mainBackBmp_ && mainBgDc_ && mainBgBmp_ &&
            mainBufW_ == cw && mainBufH_ == ch) return true;

        auto resetOne = [&](HDC& dc, HBITMAP& bmp, HGDIOBJ& oldBmp) {
            if (dc && oldBmp) { SelectObject(dc, oldBmp); oldBmp = nullptr; }
            if (bmp) { DeleteObject(bmp); bmp = nullptr; }
            if (dc) { DeleteDC(dc); dc = nullptr; }
            dc = CreateCompatibleDC(refHdc);
            bmp = CreateCompatibleBitmap(refHdc, cw, ch);
            if (dc && bmp) oldBmp = SelectObject(dc, bmp);
        };
        resetOne(mainBackDc_, mainBackBmp_, mainBackOldBmp_);
        resetOne(mainBgDc_,   mainBgBmp_,   mainBgOldBmp_);
        mainBufW_ = mainBgW_ = cw;
        mainBufH_ = mainBgH_ = ch;

        if (!mainBackDc_ || !mainBackBmp_ || !mainBgDc_ || !mainBgBmp_) return false;

        // Pre-render calm atmospheric painterly backdrop ONCE per resize (zero 20Hz AlphaBlend stretch!)
        RECT full = { 0, 0, cw, ch };
        FillSolidRect(mainBgDc_, full, kBgWindow);
        if (moonknightAssets_.IsLoaded()) {
            moonknightAssets_.DrawSpriteCover(mainBgDc_, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::CanvasWashMist), full, 130, true);
            moonknightAssets_.DrawSpriteCover(mainBgDc_, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::CanvasWashUmber), full, 40, true);
        }
        return true;
    }

    bool EnsureGridBuffers(HDC refHdc, int gw, int gh) {
        if (gw <= 0 || gh <= 0) return false;
        if (gridBackDc_ && gridBackBmp_ && gridBgDc_ && gridBgBmp_ &&
            gridBufW_ == gw && gridBufH_ == gh) return true;

        auto resetOne = [&](HDC& dc, HBITMAP& bmp, HGDIOBJ& oldBmp) {
            if (dc && oldBmp) { SelectObject(dc, oldBmp); oldBmp = nullptr; }
            if (bmp) { DeleteObject(bmp); bmp = nullptr; }
            if (dc) { DeleteDC(dc); dc = nullptr; }
            dc = CreateCompatibleDC(refHdc);
            bmp = CreateCompatibleBitmap(refHdc, gw, gh);
            if (dc && bmp) oldBmp = SelectObject(dc, bmp);
        };
        resetOne(gridBackDc_, gridBackBmp_, gridBackOldBmp_);
        resetOne(gridBgDc_,   gridBgBmp_,   gridBgOldBmp_);
        gridBufW_ = gridBgW_ = gw;
        gridBufH_ = gridBgH_ = gh;

        if (!gridBackDc_ || !gridBackBmp_ || !gridBgDc_ || !gridBgBmp_) return false;

        RECT full = { 0, 0, gw, gh };
        FillSolidRect(gridBgDc_, full, kBgInput);
        if (moonknightAssets_.IsLoaded()) {
            moonknightAssets_.DrawSpriteCover(gridBgDc_, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::CanvasWashMist), full, 55, true);
            moonknightAssets_.DrawSpriteCover(gridBgDc_, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::CanvasWashUmber), full, 28, true);
        }
        return true;
    }

    HWND CreateCustomButton(HWND parent, int id, const wchar_t* text, ButtonStyle style,
                            const wchar_t* hotkeyLabel = nullptr,
                            nrfw::UiSprite iconNorm = nrfw::UiSprite::Count,
                            nrfw::UiSprite iconSel = nrfw::UiSprite::Count) {
        HWND btn = CreateWindowExW(
            0, L"BUTTON", text,
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
            0, 0, 10, 10,
            parent, reinterpret_cast<HMENU>(static_cast<intptr_t>(id)), hInst_, nullptr);

        auto& meta = buttonMeta_[id];
        meta.style = style;
        meta.hotkeyLabel = hotkeyLabel;
        meta.title = text ? text : L"";
        meta.iconNormal = iconNorm;
        meta.iconSelected = (iconSel != nrfw::UiSprite::Count) ? iconSel : iconNorm;
        meta.hwnd = btn;
        meta.hovered = false;
        meta.active = false;
        meta.badgeDot = false;
        meta.disabled = false;
        meta.hoverProgress = 0.0f;
        meta.toggleProgress = 0.0f;
        meta.toggleProgressInit = false;

        WNDPROC orig = reinterpret_cast<WNDPROC>(
            SetWindowLongPtrW(btn, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(HoverButtonSubclassProc)));
        SetPropW(btn, kPropOrigProc, reinterpret_cast<HANDLE>(orig));
        SetPropW(btn, kPropBtnMeta, reinterpret_cast<HANDLE>(&meta));
        return btn;
    }

    HWND CreateDarkEdit(HWND parent, int id, const wchar_t* initialText, int enterCmdId,
                        bool numericOnly, int maxLen, int escCmdId = 0, bool centerAlign = false) {
        DWORD flags = WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL;
        flags |= numericOnly ? (ES_NUMBER | ES_CENTER) : (centerAlign ? ES_CENTER : ES_LEFT);
        HWND edit = CreateWindowExW(
            0, L"EDIT", initialText, flags,
            0, 0, 10, 10,
            parent, reinterpret_cast<HMENU>(static_cast<intptr_t>(id)), hInst_, nullptr);
        SendMessageW(edit, EM_SETLIMITTEXT, static_cast<WPARAM>(maxLen), 0);
        WNDPROC orig = reinterpret_cast<WNDPROC>(
            SetWindowLongPtrW(edit, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(EditEnterSubclassProc)));
        SetPropW(edit, kPropOrigProc, reinterpret_cast<HANDLE>(orig));
        SetPropW(edit, kPropEnterCmd, reinterpret_cast<HANDLE>(static_cast<intptr_t>(enterCmdId)));
        SetPropW(edit, kPropEscCmd, reinterpret_cast<HANDLE>(static_cast<intptr_t>(escCmdId)));
        return edit;
    }

    HWND CreateVirtualListBox(int id) {
        HWND lb = CreateWindowExW(
            0, L"LISTBOX", L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL |
            LBS_OWNERDRAWFIXED | LBS_NODATA | LBS_NOINTEGRALHEIGHT | LBS_NOTIFY,
            0, 0, 10, 10,
            hwnd_, reinterpret_cast<HMENU>(static_cast<intptr_t>(id)), hInst_, nullptr);
        ApplyDarkControlTheme(lb);
        return lb;
    }

    HWND CreateDarkComboBoxOnParent(HWND parent, int id) {
        HWND cb = CreateWindowExW(
            0, L"COMBOBOX", L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL |
            CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS,
            0, 0, 10, 180,
            parent, reinterpret_cast<HMENU>(static_cast<intptr_t>(id)), hInst_, nullptr);
        ApplyDarkControlTheme(cb);
        WNDPROC orig = reinterpret_cast<WNDPROC>(
            SetWindowLongPtrW(cb, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(StaticDarkComboProc)));
        SetPropW(cb, kPropOrigProc, reinterpret_cast<HANDLE>(orig));
        SetPropW(cb, kPropComboHost, reinterpret_cast<HANDLE>(this));
        SetPropW(cb, kPropComboHover, reinterpret_cast<HANDLE>(static_cast<intptr_t>(0)));
        return cb;
    }

    HWND CreateDarkComboBox(int id) {
        return CreateDarkComboBoxOnParent(hwnd_, id);
    }

    void SetButtonTitleAndEnabled(int id, HWND hBtn, const std::wstring& newTitle, bool enabled) {
        auto it = buttonMeta_.find(id);
        if (it == buttonMeta_.end()) return;
        bool changed = false;
        if (it->second.title != newTitle) {
            it->second.title = newTitle;
            changed = true;
        }
        bool wantDisabled = !enabled;
        if (it->second.disabled != wantDisabled) {
            it->second.disabled = wantDisabled;
            EnableWindow(hBtn, enabled ? TRUE : FALSE);
            changed = true;
        }
        if (changed && hBtn) InvalidateRect(hBtn, nullptr, FALSE);
    }

    const wchar_t* T(const wchar_t* zh, const wchar_t* en) const noexcept {
        return Tr(isEn_, zh, en);
    }

    const wchar_t* CatName(nrfw::ItemCat cat) const noexcept {
        return isEn_ ? nrfw::ItemCatNameEn(cat) : nrfw::ItemCatNameZh(cat);
    }

    const wchar_t* AffixTypeName(uint8_t enchType) const noexcept {
        return isEn_ ? nrfw::AffixTypeNameEn(enchType) : nrfw::AffixTypeNameZh(enchType);
    }

    const wchar_t* ItemDisplayName(const nrfw::CatalogItem* it) const noexcept {
        if (!it) return T(L"未知物品", L"Unknown Item");
        if (isEn_) {
            return (it->nameEn && it->nameEn[0] != L'\0') ? it->nameEn : it->nameZh;
        }
        return (it->nameZh && it->nameZh[0] != L'\0') ? it->nameZh : it->nameEn;
    }

    const wchar_t* AffixDisplayName(const nrfw::CatalogAffix* af) const noexcept {
        if (!af) return T(L"未知词条", L"Unknown Affix");
        if (isEn_) {
            return (af->nameEn && af->nameEn[0] != L'\0') ? af->nameEn : af->nameZh;
        }
        return (af->nameZh && af->nameZh[0] != L'\0') ? af->nameZh : af->nameEn;
    }

    void RepopulateLocalizedCombos() {
        auto refill = [](HWND cb, const std::vector<std::wstring>& items) {
            if (!cb) return;
            LRESULT prev = SendMessageW(cb, CB_GETCURSEL, 0, 0);
            SendMessageW(cb, CB_RESETCONTENT, 0, 0);
            for (const auto& s : items) {
                SendMessageW(cb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s.c_str()));
            }
            if (!items.empty()) {
                LRESULT idx = (prev >= 0 && static_cast<size_t>(prev) < items.size()) ? prev : 0;
                SendMessageW(cb, CB_SETCURSEL, static_cast<WPARAM>(idx), 0);
            }
            InvalidateRect(cb, nullptr, FALSE);
        };

        std::vector<std::wstring> rarItems;
        for (uint8_t i = 0; i < 4; ++i) rarItems.emplace_back(RarityName(i, isEn_));
        refill(hComboItemRarity_, rarItems);

        std::vector<std::wstring> catItems;
        catItems.emplace_back(T(L"全部分类", L"All Types"));
        for (uint8_t c = 0; c <= static_cast<uint8_t>(nrfw::ItemCat::Other); ++c) {
            catItems.emplace_back(CatName(static_cast<nrfw::ItemCat>(c)));
        }
        refill(hComboCatalogCat_, catItems);

        std::vector<std::wstring> afItems;
        afItems.emplace_back(T(L"全部类型", L"All Types"));
        for (uint8_t t = 0; t <= 6; ++t) {
            afItems.emplace_back(AffixTypeName(t));
        }
        refill(hComboAffixType_, afItems);

        std::vector<std::wstring> scTypeItems = {
            T(L"全部类型", L"All Types"),
            T(L"梯子/绳索", L"Ladders/Ropes"),
            T(L"吊桥", L"Drawbridges"),
            T(L"捷径门/钥匙门", L"Doors/Gates"),
            T(L"拉杆/活板门", L"Levers/Trapdoors"),
            T(L"转动舵轮", L"Push-Cogs"),
        };
        refill(hComboScType_, scTypeItems);

        std::vector<std::wstring> scRadItems = {
            T(L"半径 5m", L"5m Radius"),
            T(L"半径 20m", L"20m Radius"),
            T(L"半径 50m", L"50m Radius"),
            T(L"半径 100m", L"100m Radius"),
            T(L"全图已加载", L"All Loaded"),
        };
        refill(hComboScRadius_, scRadItems);

        // Force capability-aware comboboxes to rebuild with updated language
        giveRarityComboCap_ = -99;
        potSocketsComboMode_ = -1;
    }

    std::wstring BuildWindowTitle() const {
        std::wstring title = moonknight_venompool::provenance::ResolveVerifiedWindowTitle(isEn_);
        if (cliOpts_.demoMode || snapshot_.demoMode) {
            title = T(L"[演示模式] ", L"[DEMO] ") + title;
        }
        title += L" v";
        title += nrfw::kTrainerVersion;
        if (nrfw::kBuildIsDev && nrfw::kBuildGitSha[0] != L'\0') {
            title += L" (";
            title += nrfw::kBuildGitSha;
            title += L")";
        }
#ifdef NRFW_COOP_DIAGNOSTICS
        if (!cliOpts_.demoMode) title += T(L" · 联机诊断版", L" · Co-op diagnostics");
#endif
#ifdef NRFW_COOP_SYNC_PROTO
        title += L" [CO-OP SYNC PROTO]";
#endif
        if (updaterSnap_.trainer.updateAvailable) {
            title += T(L"（有更新）", L" (Update available)");
        }
        return title;
    }

    void RefreshWindowTitle() {
        SetWindowTextW(hwnd_, BuildWindowTitle().c_str());
        titleShowsUpdate_ = updaterSnap_.trainer.updateAvailable;
    }

    void ApplyLanguage(bool english, bool persist) {
        isEn_ = english;
        moonknightEngine_.SetEnglishUi(isEn_);
        remoteServer_.SetEnglishUi(isEn_);
        if (persist) {
            venompoolUpdater_.SetLanguagePreference(isEn_ ? L"en" : L"zh");
        } else {
            venompoolUpdater_.SetEnglishUi(isEn_);
        }
        updaterSnap_ = venompoolUpdater_.GetSnapshot();
        RefreshWindowTitle();

        auto setBtn = [&](int id, HWND hBtn, const std::wstring& txt) {
            auto it = buttonMeta_.find(id);
            if (it != buttonMeta_.end()) {
                it->second.title = txt;
                if (hBtn) InvalidateRect(hBtn, nullptr, FALSE);
            }
        };

        // Top bar & 5 nav tabs
        setBtn(ID_BTN_LANG,        hBtnLang_,        isEn_ ? L"中文" : L"EN");
        setBtn(ID_BTN_LAN,         hBtnLan_,         T(L"网页", L"LAN"));
        setBtn(ID_BTN_CMD_PALETTE, hBtnCmdPalette_,  T(L"搜索  Ctrl+K", L"Search Ctrl+K"));
        if (hBtnTopmost_) InvalidateRect(hBtnTopmost_, nullptr, FALSE);
        if (hBtnLan_)     InvalidateRect(hBtnLan_, nullptr, FALSE);
        setBtn(ID_TAB_CORE,        hTabCore_,        T(L"核心与职业", L"Core"));
        setBtn(ID_TAB_FINLEY,      hTabFinley_,      T(L"世界与导航", L"World & Nav"));
        setBtn(ID_TAB_ITEMS,       hTabItems_,       T(L"物品与背包", L"Items & Bag"));
        setBtn(ID_TAB_FORGE,       hTabForge_,       T(L"装备工坊",   L"Forge"));
        setBtn(ID_TAB_UPDATES,     hTabUpdates_,     T(L"升级与伴侣", L"Updates"));
        setBtn(ID_BTN_PRESET_FORGE, hBtnPresetForge_, T(L"锻造选中", L"Forge"));
        setBtn(ID_BTN_PRESET_GIVE,  hBtnPresetGive_,  T(L"生成新件", L"Grant"));
        setBtn(ID_BTN_PRESET_SAVE,  hBtnPresetSave_,  T(L"保存",     L"Save"));
        setBtn(ID_BTN_PRESET_DEL,   hBtnPresetDel_,   T(L"删",       L"Del"));
        setBtn(ID_BTN_OPEN_WEB_STUDIO, hBtnOpenWebStudio_, T(L"打开网页端", L"Web Studio"));
        RefreshPresetsCombo();

        // Tab 0
        setBtn(ID_CORE_BASIC,    hCoreBasic_,    T(L"生存 · F1–7", L"Survival"));
        setBtn(ID_CORE_EXTRA,    hCoreExtra_,    T(L"扩展 · Num",  L"Extras"));
        setBtn(ID_CORE_RATES,    hCoreRates_,    T(L"倍率调节",    L"Rates"));
        setBtn(ID_CORE_LOADOUTS, hCoreLoadouts_, T(L"配装方案",    L"Loadouts"));
        setBtn(ID_BTN_LOADOUT_REFRESH, hBtnLoadoutRefresh_, T(L"刷新", L"Sync"));
        setBtn(ID_BTN_LOADOUT_SAVE,    hBtnLoadoutSave_,    T(L"保存当前", L"Save Cur"));
        setBtn(ID_BTN_LOADOUT_APPLY,   hBtnLoadoutApply_,   T(L"一键切换配装", L"Apply Loadout"));
        setBtn(ID_BTN_LOADOUT_DEL,     hBtnLoadoutDel_,     T(L"删除", L"Delete"));
        SyncExtraButtons();
        RefreshLoadoutsCombo(false);
        SyncLoadoutButtons();
        setBtn(ID_TOGGLE_HP,         hToggleHp_,         T(L"实时锁血",   L"Lock HP"));
        setBtn(ID_TOGGLE_STAMINA,    hToggleStamina_,    T(L"实时锁体力", L"Lock Stamina"));
        setBtn(ID_TOGGLE_FOCUS,      hToggleFocus_,      T(L"无限专注",   L"Infinite Focus"));
        setBtn(ID_TOGGLE_INVINCIBLE, hToggleInvincible_, T(L"无敌防死",   L"Invincible / No Death"));
        setBtn(ID_TOGGLE_INVISIBLE,  hToggleInvisible_,  T(L"隐身模式",   L"Invisibility"));
        setBtn(ID_TOGGLE_DURABILITY, hToggleDurability_, T(L"无限耐久",   L"Infinite Durability"));
        setBtn(ID_TOGGLE_FREE_UPGRADES, hToggleFreeUpgrades_, T(L"装备升级、附魔与达诺斯建造免费", L"Free upgrades, enchants & projects"));

        setBtn(ID_BTN_LEVEL_APPLY, hBtnLevelApply_, T(L"应用", L"Apply"));
        setBtn(ID_BTN_LEVEL_MAX,   hBtnLevelMax_,   T(L"60",   L"60"));
        setBtn(ID_BTN_CERIM_APPLY,      hBtnCerimApply_,     T(L"应用",   L"Apply"));
        setBtn(ID_BTN_CERIM_UNLOCK_ALL, hBtnCerimUnlockAll_, T(L"全解锁", L"All"));

        setBtn(ID_BTN_ACTIVE_SET,    hBtnActiveSet_,    T(L"设为",   L"Set"));
        setBtn(ID_BTN_ACTIVE_ADD1K,  hBtnActiveAdd1k_,  T(L"+1000",  L"+1K"));
        setBtn(ID_BTN_ACTIVE_ADD10K, hBtnActiveAdd10k_, T(L"+10000", L"+10K"));
        setBtn(ID_BTN_ACTIVE_MAX,    hBtnActiveMax_,    T(L"设满",   L"Max"));

        setBtn(ID_BTN_CLASS_SET,     hBtnClassSet_,     T(L"设为洞察",             L"Set"));
        setBtn(ID_BTN_CLASS_ADD1K,   hBtnClassAdd1k_,   T(L"+1000",                L"+1K"));
        setBtn(ID_BTN_CLASS_ADD10K,  hBtnClassAdd10k_,  T(L"+10000",               L"+10K"));
        setBtn(ID_BTN_CLASS_MAX,     hBtnClassMax_,     T(L"设满",                 L"Max"));
        setBtn(ID_BTN_SELECT_ACTIVE, hBtnSelectActive_, T(L"定位当前",             L"Active"));
        setBtn(ID_BTN_ALL_ADD10K,    hBtnAllAdd10k_,    T(L"全部职业 +10000 洞察", L"All 24 Classes +10,000"));
        setBtn(ID_BTN_UNLOCK_ALL,    hBtnUnlockAll_,    T(L"解锁全部职业发现",     L"Unlock All 24 Classes"));

        // Tab 1
        setBtn(ID_BTN_GOLD_SET,     hBtnGoldSet_,     T(L"设",     L"Set"));
        setBtn(ID_BTN_GOLD_ADD10G,  hBtnGoldAdd10G_,  T(L"+10金",  L"+10G"));
        setBtn(ID_BTN_GOLD_ADD100G, hBtnGoldAdd100G_, T(L"+100金", L"+100G"));
        setBtn(ID_BTN_CRUCIBLE_SET, hBtnCrucibleSet_, T(L"设",     L"Set"));
        setBtn(ID_BTN_BAG_REFRESH,  hBtnBagRefresh_,  T(L"刷新",   L"Sync"));
        setBtn(ID_BTN_UNLOCK_RECIPES, hBtnUnlockRecipes_,
               snapshot_.unlockRecipesInFlight
                   ? T(L"正在解锁配方…", L"Unlocking…")
                   : T(L"解锁配方", L"Unlock Recipes"));

        setBtn(ID_BAG_CAT_WORN,   hBagCatBtns_[0], T(L"全身", L"Worn"));
        setBtn(ID_BAG_CAT_GEAR,  hBagCatBtns_[1], T(L"装备", L"Gear"));
        setBtn(ID_BAG_CAT_FOOD,  hBagCatBtns_[2], T(L"食物", L"Food"));
        setBtn(ID_BAG_CAT_CONS,  hBagCatBtns_[3], T(L"消耗", L"Use"));
        setBtn(ID_BAG_CAT_CRAFT, hBagCatBtns_[4], T(L"材料", L"Mats"));
        setBtn(ID_BAG_CAT_MISC,  hBagCatBtns_[5], T(L"杂物", L"Misc"));

        setBtn(ID_POP_BTN_APPLY, hPopBtnApply_, T(L"确定", L"Apply"));

        setBtn(ID_BTN_ITEM_STATS_APPLY, hBtnItemStatsApply_, T(L"改数量",     L"Set Qty"));
        setBtn(ID_BTN_ITEM_REPAIR,      hBtnItemRepair_,     T(L"全包满耐久", L"Repair All"));
        setBtn(ID_BTN_POT_APPLY,        hBtnPotApply_,       T(L"应用潜能",   L"Set Pot"));
        setBtn(ID_BTN_ITEM_GEMS3,       hBtnItemGems3_,      T(L"满宝石槽",   L"Max Sock"));

        size_t totalCatItems = 0, totalCatAffixes = 0;
        nrfw::GetCatalogItems(totalCatItems);
        nrfw::GetCatalogAffixes(totalCatAffixes);
        setBtn(ID_RMODE_SPAWN, hBtnRModeSpawn_,
               (isEn_ ? L"Item Spawner (" : L"刷装备 · 添加/替换 (") + std::to_wstring(totalCatItems) + L")");
        setBtn(ID_RMODE_AFFIX, hBtnRModeAffix_,
               (isEn_ ? L"Affix Editor (" : L"词条搜索与编辑 (") + std::to_wstring(totalCatAffixes) + L")");
        setBtn(ID_BTN_OPEN_FORGE, hBtnOpenForge_,
               T(L"工坊精修 ↗", L"Forge ↗"));

        setBtn(ID_BTN_GIVE_ITEM,      hBtnGiveItem_,      T(L"添加到背包", L"Give Item"));
        setBtn(ID_BTN_TRANSFORM_ITEM, hBtnTransformItem_, T(L"替换模板",   L"Replace Tpl"));
        UpdateCatalogClassFilterButtonLabel();
        if (hEditCatalogSearch_) {
            SendMessageW(hEditCatalogSearch_, EM_SETCUEBANNER, TRUE,
                         reinterpret_cast<LPARAM>(T(L"搜中/英文/别名 (Ctrl+F)", L"Search name / alias (Ctrl+F)")));
        }
        if (hEditBagSearch_) {
            SendMessageW(hEditBagSearch_, EM_SETCUEBANNER, TRUE,
                         reinterpret_cast<LPARAM>(T(L"搜背包物品…", L"Search bag…")));
        }
        if (hEditGiveLevel_) {
            SendMessageW(hEditGiveLevel_, EM_SETCUEBANNER, TRUE,
                         reinterpret_cast<LPARAM>(T(L"默认", L"Auto")));
        }
        setBtn(ID_BTN_AFFIX_CLEAR,    hBtnAffixClear_,    T(L"清空",           L"Clear"));
        setBtn(ID_BTN_AFFIX_REMOVE,   hBtnAffixRemove_,   T(L"移除",           L"Del"));
        setBtn(ID_BTN_AFFIX_MAXALL,   hBtnAffixMaxAll_,   T(L"全满级升华",     L"Max All"));
        setBtn(ID_BTN_AFFIX_APPLY,    hBtnAffixApply_,    T(L"应用词条",       L"Apply"));
        setBtn(ID_BTN_AFFIX_ADD,      hBtnAffixAdd_,      T(L"添加选中词条",   L"Add Affix"));
        setBtn(ID_BTN_AFFIX_REPLACE,  hBtnAffixReplace_,  T(L"替换上方选中条", L"Replace Selected"));

        // Tab 2: Nearby Shortcuts
        SyncMapButtons();
        setBtn(ID_BTN_SC_REFRESH, hBtnScRefresh_, T(L"立即扫描", L"Scan Now"));

        // Tab 3: Updates
        setBtn(ID_BTN_ZH_HOTRELOAD,    hBtnZhHotReload_,  T(L"F9 热重载汉化", L"F9 Reload ZH"));
        setBtn(ID_BTN_REFRESH_LOCAL,   hBtnRefreshLocal_, T(L"刷新",      L"Refresh"));
        setBtn(ID_BTN_SAVE_GAME_DIR,   hBtnSaveGameDir_,  T(L"保存",      L"Save"));
        setBtn(ID_BTN_OPEN_LAN,        hBtnOpenLan_,      T(L"局域网伴侣", L"LAN Companion"));
        setBtn(ID_BTN_COPY_DIAG,       hBtnCopyDiag_,     T(L"复制诊断",  L"Diagnostics"));
        setBtn(ID_BTN_EXPORT_LOG,      hBtnExportLog_,    T(L"导出日志",  L"Export Log"));
        if (hLanDlg_) {
            UpdateLanDialogLabels();
            InvalidateRect(hLanDlg_, nullptr, FALSE);
        }
        forge_.Language();

        if (hEditScSearch_) {
            SendMessageW(hEditScSearch_, EM_SETCUEBANNER, TRUE,
                         reinterpret_cast<LPARAM>(T(L"搜地标 / 区域 / 类型 (Ctrl+F · Enter 开启选中)",
                                                    L"Filter landmark / zone / kind (Ctrl+F · Enter to open)")));
        }

        if (hEditGiveLevel_) {
            SendMessageW(hEditGiveLevel_, EM_SETCUEBANNER, TRUE,
                         reinterpret_cast<LPARAM>(T(L"默认", L"Auto")));
        }
        if (hEditBagSearch_) {
            SendMessageW(hEditBagSearch_, EM_SETCUEBANNER, TRUE,
                         reinterpret_cast<LPARAM>(T(L"搜名称/词条 (Shift+Ctrl+F)", L"Filter bag (Shift+Ctrl+F)")));
        }
        if (hEditCatalogSearch_) {
            SendMessageW(hEditCatalogSearch_, EM_SETCUEBANNER, TRUE,
                         reinterpret_cast<LPARAM>(T(L"中/英文/武器/别名 (Ctrl+F)", L"Name / type / alias (Ctrl+F)")));
        }
        if (hEditAffixSearch_) {
            SendMessageW(hEditAffixSearch_, EM_SETCUEBANNER, TRUE,
                         reinterpret_cast<LPARAM>(T(L"暴击/生命/攻击/专注 (Ctrl+F)", L"crit / health / attack (Ctrl+F)")));
        }
        if (hEditLoadoutName_) {
            SendMessageW(hEditLoadoutName_, EM_SETCUEBANNER, TRUE,
                         reinterpret_cast<LPARAM>(T(L"输入配装名（留空自动命名）", L"Loadout name (blank = auto)")));
        }
        if (hEditGameDir_) {
            SendMessageW(hEditGameDir_, EM_SETCUEBANNER, TRUE,
                         reinterpret_cast<LPARAM>(T(L"留空则自动检测 Steam 游戏目录", L"Leave blank for auto-detection")));
        }

        RepopulateLocalizedCombos();
        LoadSelectedBagItemIntoEditors(true);
        UpdateSpawnerControlsForSelection();
        SyncShortcutButtons();
        SyncUpdaterButtons();

        InvalidateRect(hwnd_, nullptr, FALSE);
        for (size_t i = 0; i < hClassTiles_.size(); ++i) {
            const auto& cls = GridClass(i);
            SetWindowTextW(hClassTiles_[i], isEn_ ? cls.nameEn : cls.nameZh);
            InvalidateRect(hClassTiles_[i], nullptr, FALSE);
        }
        if (hInvGrid_)            InvalidateRect(hInvGrid_, nullptr, FALSE);
        if (hListCatalogItems_)   InvalidateRect(hListCatalogItems_, nullptr, FALSE);
        if (hListCurAffixes_)     InvalidateRect(hListCurAffixes_, nullptr, FALSE);
        if (hListCatalogAffixes_) InvalidateRect(hListCatalogAffixes_, nullptr, FALSE);
        if (hListShortcuts_)      InvalidateRect(hListShortcuts_, nullptr, FALSE);
    }

    void OnCreate() {
        AllowWindowMessageAcrossUipi(hwnd_, GetActivateExistingMsg());
        AllowWindowMessageAcrossUipi(hwnd_, GetQuitForElevationMsg());
        rawDpi_ = GetWindowDpiSafe(hwnd_);
        DWORD style = static_cast<DWORD>(GetWindowLongPtrW(hwnd_, GWL_STYLE));
        DWORD exStyle = static_cast<DWORD>(GetWindowLongPtrW(hwnd_, GWL_EXSTYLE));
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        HMONITOR hMon = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
        if (hMon && GetMonitorInfoW(hMon, &mi)) {
            dpi_ = ClampEffectiveDpiForWorkArea(rawDpi_, mi.rcWork, style, exStyle);
        } else {
            dpi_ = rawDpi_;
        }
        venompoolFonts_.CreateForDpi(dpi_);

        // Persistent header navigation + command palette + language toggle + LAN + topmost
        hBtnTopmost_    = CreateCustomButton(hwnd_, ID_BTN_TOPMOST,     L"窗口置顶", ButtonStyle::TopmostPill);
        hBtnLang_       = CreateCustomButton(hwnd_, ID_BTN_LANG,        L"EN",       ButtonStyle::LangPill);
        hBtnLan_        = CreateCustomButton(hwnd_, ID_BTN_LAN,         L"网页",     ButtonStyle::LanPill, nullptr, nrfw::UiSprite::IconRealmGlobe, nrfw::UiSprite::IconLanOnline);
        hBtnCmdPalette_ = CreateCustomButton(hwnd_, ID_BTN_CMD_PALETTE, L"搜索  Ctrl+K", ButtonStyle::SearchPill, nullptr, nrfw::UiSprite::IconSearch);
        hTabCore_       = CreateCustomButton(hwnd_, ID_TAB_CORE,        L"核心与职业", ButtonStyle::NavTab, nullptr, nrfw::UiSprite::NavTabStats);
        hTabFinley_     = CreateCustomButton(hwnd_, ID_TAB_FINLEY,      L"世界与导航", ButtonStyle::NavTab, nullptr, nrfw::UiSprite::NavTabFinley);
        hTabItems_      = CreateCustomButton(hwnd_, ID_TAB_ITEMS,       L"物品与背包", ButtonStyle::NavTab, nullptr, nrfw::UiSprite::NavTabInventory);
        hTabForge_      = CreateCustomButton(hwnd_, ID_TAB_FORGE,       L"装备工坊",   ButtonStyle::NavTab, nullptr, nrfw::UiSprite::ExaltedTierCrest);
        hTabShortcuts_  = CreateCustomButton(hwnd_, ID_TAB_SHORTCUTS,   L"小地图", ButtonStyle::NavTab, nullptr, nrfw::UiSprite::NavTabShortcuts);
        hTabUpdates_    = CreateCustomButton(hwnd_, ID_TAB_UPDATES,     L"升级与伴侣", ButtonStyle::NavTab, nullptr, nrfw::UiSprite::NavTabSettings);
        buttonMeta_[ID_TAB_CORE].active = true;

        // ---------------- Tab 0: Core & Classes ----------------
        hToggleHp_         = CreateCustomButton(hwnd_, ID_TOGGLE_HP,         L"实时锁血",   ButtonStyle::ToggleTile, L"F1");
        hToggleStamina_    = CreateCustomButton(hwnd_, ID_TOGGLE_STAMINA,    L"实时锁体力", ButtonStyle::ToggleTile, L"F2");
        hToggleFocus_      = CreateCustomButton(hwnd_, ID_TOGGLE_FOCUS,      L"无限专注",   ButtonStyle::ToggleTile, L"F3");
        hToggleInvincible_ = CreateCustomButton(hwnd_, ID_TOGGLE_INVINCIBLE, L"无敌防死",   ButtonStyle::ToggleTile, L"F4");
        hToggleInvisible_  = CreateCustomButton(hwnd_, ID_TOGGLE_INVISIBLE,  L"隐身模式",   ButtonStyle::ToggleTile, L"F5");
        hToggleDurability_ = CreateCustomButton(hwnd_, ID_TOGGLE_DURABILITY, L"无限耐久",   ButtonStyle::ToggleTile, L"F6");
        hToggleFreeUpgrades_ = CreateCustomButton(hwnd_, ID_TOGGLE_FREE_UPGRADES, L"装备升级、附魔与达诺斯建造免费", ButtonStyle::ToggleTile, L"F7");

        hEditLevel_     = CreateDarkEdit(hwnd_, ID_EDIT_LEVEL, L"1", ID_BTN_LEVEL_APPLY, true, 4);
        hBtnLevelApply_ = CreateCustomButton(hwnd_, ID_BTN_LEVEL_APPLY, L"应用",    ButtonStyle::PrimaryGold);
        hBtnLevelDec1_  = CreateCustomButton(hwnd_, ID_BTN_LEVEL_DEC1,  L"-1",      ButtonStyle::Normal);
        hBtnLevelInc1_  = CreateCustomButton(hwnd_, ID_BTN_LEVEL_INC1,  L"+1",      ButtonStyle::Normal);
        hBtnLevelInc5_  = CreateCustomButton(hwnd_, ID_BTN_LEVEL_INC5,  L"+5",      ButtonStyle::Normal);
        hBtnLevelMax_   = CreateCustomButton(hwnd_, ID_BTN_LEVEL_MAX,   L"60",      ButtonStyle::Normal);

        hEditCerimCore_ = CreateDarkEdit(hwnd_, ID_EDIT_CERIM_CORE, L"0", ID_BTN_CERIM_APPLY, true, 6);
        hBtnCerimApply_ = CreateCustomButton(hwnd_, ID_BTN_CERIM_APPLY, L"应用",    ButtonStyle::AccentTonal);
        hBtnCerimDec1_  = CreateCustomButton(hwnd_, ID_BTN_CERIM_DEC1,  L"-1",      ButtonStyle::Normal);
        hBtnCerimInc1_  = CreateCustomButton(hwnd_, ID_BTN_CERIM_INC1,  L"+1",      ButtonStyle::Normal);
        hBtnCerimInc5_  = CreateCustomButton(hwnd_, ID_BTN_CERIM_INC5,  L"+5",      ButtonStyle::Normal);
        hBtnCerimInc10_ = CreateCustomButton(hwnd_, ID_BTN_CERIM_INC10, L"+10",     ButtonStyle::Normal);
        hBtnCerimUnlockAll_ = CreateCustomButton(hwnd_, ID_BTN_CERIM_UNLOCK_ALL, L"全解锁", ButtonStyle::PrimaryGold);

        hEditActiveInsight_ = CreateDarkEdit(hwnd_, ID_EDIT_ACTIVE_INSIGHT, L"10000", ID_BTN_ACTIVE_SET, true, 6);
        hBtnActiveSet_      = CreateCustomButton(hwnd_, ID_BTN_ACTIVE_SET,    L"设为",   ButtonStyle::PrimaryGold);
        hBtnActiveAdd1k_    = CreateCustomButton(hwnd_, ID_BTN_ACTIVE_ADD1K,  L"+1000",  ButtonStyle::Normal);
        hBtnActiveAdd10k_   = CreateCustomButton(hwnd_, ID_BTN_ACTIVE_ADD10K, L"+10000", ButtonStyle::Normal);
        hBtnActiveMax_      = CreateCustomButton(hwnd_, ID_BTN_ACTIVE_MAX,    L"设满",   ButtonStyle::Normal);

        CreateClassTiles();

        hEditClassInsight_ = CreateDarkEdit(hwnd_, ID_EDIT_CLASS_INSIGHT, L"10000", ID_BTN_CLASS_SET, true, 6);
        hBtnClassSet_      = CreateCustomButton(hwnd_, ID_BTN_CLASS_SET,     L"设为洞察", ButtonStyle::PrimaryGold);
        hBtnClassAdd1k_    = CreateCustomButton(hwnd_, ID_BTN_CLASS_ADD1K,   L"+1000",   ButtonStyle::Normal);
        hBtnClassAdd10k_   = CreateCustomButton(hwnd_, ID_BTN_CLASS_ADD10K,  L"+10000",  ButtonStyle::Normal);
        hBtnClassMax_      = CreateCustomButton(hwnd_, ID_BTN_CLASS_MAX,     L"设满",     ButtonStyle::Normal);
        hBtnSelectActive_  = CreateCustomButton(hwnd_, ID_BTN_SELECT_ACTIVE, L"定位当前", ButtonStyle::Normal);
        hBtnAllAdd10k_     = CreateCustomButton(hwnd_, ID_BTN_ALL_ADD10K,    L"全部职业 +10000 洞察", ButtonStyle::Normal);
        hBtnUnlockAll_     = CreateCustomButton(hwnd_, ID_BTN_UNLOCK_ALL,    L"解锁全部职业发现",     ButtonStyle::Normal);

        hCoreBasic_    = CreateCustomButton(hwnd_, ID_CORE_BASIC,    L"生存 · F1–7", ButtonStyle::SubTab);
        hCoreExtra_    = CreateCustomButton(hwnd_, ID_CORE_EXTRA,    L"扩展 · Num",  ButtonStyle::SubTab);
        hCoreRates_    = CreateCustomButton(hwnd_, ID_CORE_RATES,    L"倍率调节",    ButtonStyle::SubTab);
        hCoreLoadouts_ = CreateCustomButton(hwnd_, ID_CORE_LOADOUTS, L"配装方案",    ButtonStyle::SubTab);
        for (int i = 0; i < static_cast<int>(kQolCount); ++i)
            hQol_[static_cast<size_t>(i)] = CreateCustomButton(hwnd_, ID_QOL_FIRST + i, L"", ButtonStyle::ToggleTile, kQolKeys[static_cast<size_t>(i)]);
        for (int i = 0; i < 3; ++i) {
            hRateEdits_[i] = CreateDarkEdit(hwnd_, ID_EDIT_RATE_FIRST + i, L"1", ID_BTN_RATE_COMMIT_FIRST + i,
                                            i == 0, i == 0 ? 2 : 18, ID_BTN_RATE_CANCEL_FIRST + i, true);
        }
        hEditParryMult_ = CreateDarkEdit(hwnd_, ID_EDIT_PARRY_MULT, L"1.00", ID_BTN_PARRY_COMMIT, false, 5, 0, true);
        hComboLoadouts_     = CreateDarkComboBox(ID_COMBO_LOADOUTS);
        hBtnLoadoutRefresh_ = CreateCustomButton(hwnd_, ID_BTN_LOADOUT_REFRESH, L"刷新", ButtonStyle::Normal);
        hEditLoadoutName_   = CreateDarkEdit(hwnd_, ID_EDIT_LOADOUT_NAME, L"", ID_BTN_LOADOUT_SAVE, false, 48);
        hBtnLoadoutSave_    = CreateCustomButton(hwnd_, ID_BTN_LOADOUT_SAVE,    L"保存当前", ButtonStyle::AccentTonal);
        hBtnLoadoutApply_   = CreateCustomButton(hwnd_, ID_BTN_LOADOUT_APPLY,   L"一键切换配装", ButtonStyle::PrimaryGold);
        hBtnLoadoutDel_     = CreateCustomButton(hwnd_, ID_BTN_LOADOUT_DEL,     L"删除", ButtonStyle::DangerTonal);
        coreControls_ = {
            hCoreBasic_, hCoreExtra_, hCoreRates_, hCoreLoadouts_,
            hEditLevel_, hBtnLevelApply_, hBtnLevelDec1_, hBtnLevelInc1_, hBtnLevelInc5_, hBtnLevelMax_,
            hEditCerimCore_, hBtnCerimApply_, hBtnCerimDec1_, hBtnCerimInc1_, hBtnCerimInc5_, hBtnCerimInc10_, hBtnCerimUnlockAll_,
            hEditActiveInsight_, hBtnActiveSet_, hBtnActiveAdd1k_, hBtnActiveAdd10k_, hBtnActiveMax_,
            hEditClassInsight_, hBtnClassSet_, hBtnClassAdd1k_, hBtnClassAdd10k_,
            hBtnClassMax_, hBtnSelectActive_, hBtnAllAdd10k_, hBtnUnlockAll_
        };
        coreControls_.insert(coreControls_.end(), hClassTiles_.begin(), hClassTiles_.end());

        // ---------------- Tab 1: Authentic Visual Inventory + Inspector/Spawner/Affix ----------------
        hEditGold_      = CreateDarkEdit(hwnd_, ID_EDIT_GOLD,   L"0", ID_BTN_GOLD_SET, true, 5);
        hEditSilver_    = CreateDarkEdit(hwnd_, ID_EDIT_SILVER, L"0", ID_BTN_GOLD_SET, true, 2);
        hEditCopper_    = CreateDarkEdit(hwnd_, ID_EDIT_COPPER, L"0", ID_BTN_GOLD_SET, true, 2);
        hBtnGoldSet_    = CreateCustomButton(hwnd_, ID_BTN_GOLD_SET,     L"设",     ButtonStyle::PrimaryGold);
        hBtnGoldAdd10G_ = CreateCustomButton(hwnd_, ID_BTN_GOLD_ADD10G,  L"+10金",  ButtonStyle::Normal);
        hBtnGoldAdd100G_= CreateCustomButton(hwnd_, ID_BTN_GOLD_ADD100G, L"+100金", ButtonStyle::Normal);
        hEditCrucible_  = CreateDarkEdit(hwnd_, ID_EDIT_CRUCIBLE, L"0", ID_BTN_CRUCIBLE_SET, true, 9);
        hBtnCrucibleSet_= CreateCustomButton(hwnd_, ID_BTN_CRUCIBLE_SET, L"设", ButtonStyle::Normal);
        hEditBagSearch_ = CreateDarkEdit(hwnd_, ID_EDIT_BAG_SEARCH, L"", 0, false, 64);
        SetPropW(hEditBagSearch_, kPropEscClear, reinterpret_cast<HANDLE>(static_cast<intptr_t>(1)));
        hBtnBagRefresh_ = CreateCustomButton(hwnd_, ID_BTN_BAG_REFRESH, L"刷新", ButtonStyle::Normal);
        hBtnUnlockRecipes_ = CreateCustomButton(hwnd_, ID_BTN_UNLOCK_RECIPES, L"解锁配方", ButtonStyle::AccentTonal);

        // 6 Hand-Painted In-Game Category Buttons
        hBagCatBtns_[0] = CreateCustomButton(hwnd_, ID_BAG_CAT_WORN,   L"全身", ButtonStyle::InvCatTab, nullptr, nrfw::UiSprite::CatAll,         nrfw::UiSprite::CatAll);
        hBagCatBtns_[1] = CreateCustomButton(hwnd_, ID_BAG_CAT_GEAR,  L"装备", ButtonStyle::InvCatTab, nullptr, nrfw::UiSprite::CatGear,        nrfw::UiSprite::CatGearSelected);
        hBagCatBtns_[2] = CreateCustomButton(hwnd_, ID_BAG_CAT_FOOD,  L"食物", ButtonStyle::InvCatTab, nullptr, nrfw::UiSprite::CatFood,        nrfw::UiSprite::CatFoodSelected);
        hBagCatBtns_[3] = CreateCustomButton(hwnd_, ID_BAG_CAT_CONS,  L"消耗", ButtonStyle::InvCatTab, nullptr, nrfw::UiSprite::CatConsumables, nrfw::UiSprite::CatConsumablesSelected);
        hBagCatBtns_[4] = CreateCustomButton(hwnd_, ID_BAG_CAT_CRAFT, L"材料", ButtonStyle::InvCatTab, nullptr, nrfw::UiSprite::CatCrafting,    nrfw::UiSprite::CatCraftingSelected);
        hBagCatBtns_[5] = CreateCustomButton(hwnd_, ID_BAG_CAT_MISC,  L"杂物", ButtonStyle::InvCatTab, nullptr, nrfw::UiSprite::CatMisc,        nrfw::UiSprite::CatMiscSelected);
        buttonMeta_[ID_BAG_CAT_WORN].active = true;

        // Scrollable 5-column visual inventory grid
        hInvGrid_ = CreateWindowExW(
            0, kGridClassName, L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | WS_CLIPCHILDREN,
            0, 0, 10, 10,
            hwnd_, reinterpret_cast<HMENU>(static_cast<intptr_t>(ID_INV_GRID)), hInst_, this);
        ApplyDarkControlTheme(hInvGrid_);

        // Floating inline click-to-edit quantity popover controls (children of hInvGrid_)
        hPopEditQty_  = CreateDarkEdit(hInvGrid_, ID_POP_EDIT_QTY, L"1", ID_POP_BTN_APPLY, true, 5, ID_POP_BTN_CLOSE);
        hPopBtnX10_   = CreateCustomButton(hInvGrid_, ID_POP_BTN_X10,   L"×10",  ButtonStyle::Normal);
        hPopBtnX99_   = CreateCustomButton(hInvGrid_, ID_POP_BTN_X99,   L"×99",  ButtonStyle::Normal);
        hPopBtnApply_ = CreateCustomButton(hInvGrid_, ID_POP_BTN_APPLY, L"确定", ButtonStyle::PrimaryGold);
        hPopBtnClose_ = CreateCustomButton(hInvGrid_, ID_POP_BTN_CLOSE, L"✕",   ButtonStyle::Normal);
        HideQuantityPopover();

        // Right panel: Hero Preview quick stats
        hEditItemLevel_     = CreateDarkEdit(hwnd_, ID_EDIT_ITEM_LEVEL, L"1", ID_BTN_ITEM_STATS_APPLY, true, 3);
        hComboItemRarity_   = CreateDarkComboBox(ID_COMBO_ITEM_RARITY);
        for (uint8_t i = 0; i < 4; ++i) {
            SendMessageW(hComboItemRarity_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(RarityName(i, false)));
        }
        SendMessageW(hComboItemRarity_, CB_SETCURSEL, 0, 0);
        hEditItemCount_     = CreateDarkEdit(hwnd_, ID_EDIT_ITEM_COUNT, L"1", ID_BTN_ITEM_STATS_APPLY, true, 5);
        hBtnItemStatsApply_ = CreateCustomButton(hwnd_, ID_BTN_ITEM_STATS_APPLY, L"改数量",     ButtonStyle::Normal);
        hBtnItemRepair_     = CreateCustomButton(hwnd_, ID_BTN_ITEM_REPAIR,      L"全包满耐久", ButtonStyle::Normal);

        hComboPotSockets_   = CreateDarkComboBox(ID_COMBO_POT_SOCKETS);
        hComboFusionLinks_  = CreateDarkComboBox(ID_COMBO_FUSION_LINKS);
        for (int l = 0; l <= nrfw::kMaxFusionLinks; ++l) {
            SendMessageW(hComboFusionLinks_, CB_ADDSTRING, 0,
                         reinterpret_cast<LPARAM>(std::to_wstring(l).c_str()));
        }
        SendMessageW(hComboFusionLinks_, CB_SETCURSEL, 0, 0);
        hEditStoredPot_     = CreateDarkEdit(hwnd_, ID_EDIT_STORED_POT, L"0", ID_BTN_POT_APPLY, true, 3);
        hBtnPotApply_       = CreateCustomButton(hwnd_, ID_BTN_POT_APPLY, L"应用潜能", ButtonStyle::Normal);
        hBtnItemGems3_      = CreateCustomButton(hwnd_, ID_BTN_ITEM_GEMS3, L"满宝石槽", ButtonStyle::Normal);

        // Build Presets & 1-Click God-Roll Forge Bar
        hComboPresets_   = CreateDarkComboBox(ID_COMBO_PRESETS);
        hBtnPresetForge_ = CreateCustomButton(hwnd_, ID_BTN_PRESET_FORGE, L"锻造选中", ButtonStyle::PrimaryGold);
        hBtnPresetGive_  = CreateCustomButton(hwnd_, ID_BTN_PRESET_GIVE,  L"生成新件", ButtonStyle::AccentTonal);
        hBtnPresetSave_  = CreateCustomButton(hwnd_, ID_BTN_PRESET_SAVE,  L"保存",     ButtonStyle::Normal);
        hBtnPresetDel_   = CreateCustomButton(hwnd_, ID_BTN_PRESET_DEL,   L"删",       ButtonStyle::Normal);

        // Right panel mode switcher (counts derived live from catalog)
        size_t totalCatItems = 0, totalCatAffixes = 0;
        nrfw::GetCatalogItems(totalCatItems);
        nrfw::GetCatalogAffixes(totalCatAffixes);
        std::wstring spawnTabLbl = L"刷装备 / 替换物品 (" + std::to_wstring(totalCatItems) + L")";
        std::wstring affixTabLbl = L"词条搜索与编辑 (" + std::to_wstring(totalCatAffixes) + L")";
        hBtnRModeSpawn_ = CreateCustomButton(hwnd_, ID_RMODE_SPAWN, spawnTabLbl.c_str(), ButtonStyle::SubTab);
        hBtnRModeAffix_ = CreateCustomButton(hwnd_, ID_RMODE_AFFIX, affixTabLbl.c_str(), ButtonStyle::SubTab);
        hBtnOpenForge_  = CreateCustomButton(hwnd_, ID_BTN_OPEN_FORGE, L"工坊精修 ↗", ButtonStyle::AccentTonal);
        buttonMeta_[ID_RMODE_SPAWN].active = true;

        // Right panel Mode 0: Item Spawner
        hEditCatalogSearch_ = CreateDarkEdit(hwnd_, ID_EDIT_CATALOG_SEARCH, L"", 0, false, 64);
        hBtnCatalogClassFilter_ = CreateCustomButton(hwnd_, ID_BTN_CATALOG_CLASS_FILTER, L"职业/武器 ▾", ButtonStyle::Normal);
        hComboCatalogCat_   = CreateDarkComboBox(ID_COMBO_CATALOG_CAT);
        SendMessageW(hComboCatalogCat_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"全部分类"));
        for (uint8_t c = 0; c <= static_cast<uint8_t>(nrfw::ItemCat::Other); ++c) {
            SendMessageW(hComboCatalogCat_, CB_ADDSTRING, 0,
                         reinterpret_cast<LPARAM>(nrfw::ItemCatNameZh(static_cast<nrfw::ItemCat>(c))));
        }
        SendMessageW(hComboCatalogCat_, CB_SETCURSEL, 0, 0);
        hListCatalogItems_  = CreateVirtualListBox(ID_LIST_CATALOG_ITEMS);
        {
            WNDPROC origCat = reinterpret_cast<WNDPROC>(
                SetWindowLongPtrW(hListCatalogItems_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(StaticCatalogListProc)));
            SetPropW(hListCatalogItems_, kPropOrigProc, reinterpret_cast<HANDLE>(origCat));
            SetPropW(hListCatalogItems_, kPropCatalogHost, reinterpret_cast<HANDLE>(this));
        }
        SetPropW(hEditCatalogSearch_, kPropEscClear, reinterpret_cast<HANDLE>(static_cast<intptr_t>(1)));
        SetPropW(hEditCatalogSearch_, kPropNavList,  reinterpret_cast<HANDLE>(hListCatalogItems_));
        hEditGiveCount_     = CreateDarkEdit(hwnd_, ID_EDIT_GIVE_COUNT, L"1", ID_BTN_GIVE_ITEM, true, 4);
        hEditGiveLevel_     = CreateDarkEdit(hwnd_, ID_EDIT_GIVE_LEVEL, L"",  ID_BTN_GIVE_ITEM, true, 2);
        hComboGiveRarity_   = CreateDarkComboBox(ID_COMBO_GIVE_RARITY);
        SendMessageW(hComboGiveRarity_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"默认品质"));
        for (uint8_t i = 0; i < 3; ++i) {
            SendMessageW(hComboGiveRarity_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(RarityName(i, false)));
        }
        SendMessageW(hComboGiveRarity_, CB_SETCURSEL, 0, 0);
        hBtnGiveItem_       = CreateCustomButton(hwnd_, ID_BTN_GIVE_ITEM,      L"添加到背包", ButtonStyle::PrimaryGold);
        hBtnTransformItem_  = CreateCustomButton(hwnd_, ID_BTN_TRANSFORM_ITEM, L"替换模板",   ButtonStyle::Normal);

        // Right panel Mode 1: Affix Editor
        hListCurAffixes_     = CreateVirtualListBox(ID_LIST_CUR_AFFIXES);
        hBtnAffixClear_      = CreateCustomButton(hwnd_, ID_BTN_AFFIX_CLEAR,   L"清空",         ButtonStyle::Normal);
        hEditAffixTier_      = CreateDarkEdit(hwnd_, ID_EDIT_AFFIX_TIER,  L"10", 0, true, 2);
        hEditAffixExalt_     = CreateDarkEdit(hwnd_, ID_EDIT_AFFIX_EXALT, L"3",  0, true, 1);
        hBtnAffixRemove_     = CreateCustomButton(hwnd_, ID_BTN_AFFIX_REMOVE,  L"移除",         ButtonStyle::Normal);
        hBtnAffixMaxAll_     = CreateCustomButton(hwnd_, ID_BTN_AFFIX_MAXALL,  L"全满级升华",   ButtonStyle::Normal);
        hBtnAffixApply_      = CreateCustomButton(hwnd_, ID_BTN_AFFIX_APPLY,   L"应用词条",     ButtonStyle::PrimaryGold);

        hEditAffixSearch_    = CreateDarkEdit(hwnd_, ID_EDIT_AFFIX_SEARCH, L"", 0, false, 64);
        hComboAffixType_     = CreateDarkComboBox(ID_COMBO_AFFIX_TYPE);
        SendMessageW(hComboAffixType_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"全部类型"));
        for (uint8_t t = 0; t <= 6; ++t) {
            SendMessageW(hComboAffixType_, CB_ADDSTRING, 0,
                         reinterpret_cast<LPARAM>(nrfw::AffixTypeNameZh(t)));
        }
        SendMessageW(hComboAffixType_, CB_SETCURSEL, 0, 0);
        hListCatalogAffixes_ = CreateVirtualListBox(ID_LIST_CATALOG_AFFIXES);
        SetPropW(hEditAffixSearch_, kPropEscClear, reinterpret_cast<HANDLE>(static_cast<intptr_t>(1)));
        SetPropW(hEditAffixSearch_, kPropNavList,  reinterpret_cast<HANDLE>(hListCatalogAffixes_));
        hBtnAffixAdd_        = CreateCustomButton(hwnd_, ID_BTN_AFFIX_ADD,     L"添加选中词条", ButtonStyle::PrimaryGold);
        hBtnAffixReplace_    = CreateCustomButton(hwnd_, ID_BTN_AFFIX_REPLACE, L"替换上方选中条",ButtonStyle::Normal);

        itemBaseControls_ = {
            hEditGold_, hEditSilver_, hEditCopper_, hBtnGoldSet_, hBtnGoldAdd10G_, hBtnGoldAdd100G_,
            hEditCrucible_, hBtnCrucibleSet_, hEditBagSearch_, hBtnBagRefresh_,
            hBtnItemRepair_, hBtnUnlockRecipes_,
            hBagCatBtns_[0], hBagCatBtns_[1], hBagCatBtns_[2], hBagCatBtns_[3], hBagCatBtns_[4], hBagCatBtns_[5],
            hInvGrid_
        };
        itemSpawnControls_ = {
            hEditCatalogSearch_, hBtnCatalogClassFilter_, hListCatalogItems_,
            hEditGiveCount_, hEditGiveLevel_, hComboGiveRarity_, hBtnGiveItem_, hBtnTransformItem_
        };
        itemAffixControls_ = {
            hListCurAffixes_, hBtnAffixClear_, hEditAffixTier_, hEditAffixExalt_, hBtnAffixRemove_,
            hBtnAffixMaxAll_, hBtnAffixApply_, hEditAffixSearch_, hComboAffixType_,
            hListCatalogAffixes_, hBtnAffixAdd_, hBtnAffixReplace_
        };
        // Retired forge/preset/affix controls stay hidden (moved to Gear Forge Studio)
        for (HWND h : { hEditItemLevel_, hComboItemRarity_,
                        hComboPotSockets_, hComboFusionLinks_, hEditStoredPot_, hBtnPotApply_, hBtnItemGems3_,
                        hComboPresets_, hBtnPresetForge_, hBtnPresetGive_, hBtnPresetSave_, hBtnPresetDel_,
                        hBtnRModeSpawn_, hBtnRModeAffix_, hComboCatalogCat_ }) {
            if (h) ShowWindow(h, SW_HIDE);
        }
        for (HWND h : itemAffixControls_) if (h) ShowWindow(h, SW_HIDE);
        if (hEditItemCount_) ShowWindow(hEditItemCount_, SW_HIDE);
        if (hBtnItemStatsApply_) ShowWindow(hBtnItemStatsApply_, SW_HIDE);
        if (hBtnOpenForge_) ShowWindow(hBtnOpenForge_, SW_HIDE);

        RebuildCatalogItemFilter();
        RebuildCatalogAffixFilter();

        // ---------------- Tab 2: Nearby Shortcuts Radar ----------------
        hMapShortcuts_ = CreateCustomButton(hwnd_, ID_MAP_SHORTCUTS, L"捷径", ButtonStyle::SubTab);
        hMapFinley_ = CreateCustomButton(hwnd_, ID_MAP_FINLEY, L"芬利查找", ButtonStyle::SubTab);
        hMapMarkers_ = CreateCustomButton(hwnd_, ID_MAP_MARKERS, L"显示捷径", ButtonStyle::SubTab);
        for (int i = 0; i < 9; ++i)
            hMapSpots_[i] = CreateCustomButton(hwnd_, ID_MAP_SPOT_FIRST + i, L"", ButtonStyle::SubTab);
        hBtnScCoreOnly_   = CreateCustomButton(hwnd_, ID_BTN_SC_CORE_ONLY,   L"✓ 仅核心捷径", ButtonStyle::SubTab);
        hBtnScClosedOnly_ = CreateCustomButton(hwnd_, ID_BTN_SC_CLOSED_ONLY, L"仅未开启",     ButtonStyle::SubTab);
        buttonMeta_[ID_BTN_SC_CORE_ONLY].active = shortcutCoreOnly_;
        buttonMeta_[ID_BTN_SC_CLOSED_ONLY].active = shortcutClosedOnly_;

        hComboScType_ = CreateDarkComboBox(ID_COMBO_SC_TYPE);
        SendMessageW(hComboScType_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"全部类型"));
        SendMessageW(hComboScType_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"梯子/绳索"));
        SendMessageW(hComboScType_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"吊桥"));
        SendMessageW(hComboScType_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"捷径门/钥匙门"));
        SendMessageW(hComboScType_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"拉杆/活板门"));
        SendMessageW(hComboScType_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"转动舵轮"));
        SendMessageW(hComboScType_, CB_SETCURSEL, 0, 0);

        hComboScRadius_ = CreateDarkComboBox(ID_COMBO_SC_RADIUS);
        SendMessageW(hComboScRadius_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"半径 5m"));
        SendMessageW(hComboScRadius_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"半径 20m"));
        SendMessageW(hComboScRadius_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"半径 50m"));
        SendMessageW(hComboScRadius_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"半径 100m"));
        SendMessageW(hComboScRadius_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"全图已加载"));
        SendMessageW(hComboScRadius_, CB_SETCURSEL, 2, 0); // Default: 50m

        hBtnScRefresh_   = CreateCustomButton(hwnd_, ID_BTN_SC_REFRESH, L"立即扫描", ButtonStyle::Normal);
        hEditScSearch_   = CreateDarkEdit(hwnd_, ID_EDIT_SC_SEARCH, L"", ID_BTN_SC_TRIGGER, false, 64);
        hListShortcuts_  = CreateVirtualListBox(ID_LIST_SHORTCUTS);
        SetPropW(hEditScSearch_, kPropEscClear, reinterpret_cast<HANDLE>(static_cast<intptr_t>(1)));
        SetPropW(hEditScSearch_, kPropNavList,  reinterpret_cast<HANDLE>(hListShortcuts_));

        hBtnScTrigger_        = CreateCustomButton(hwnd_, ID_BTN_SC_TRIGGER,         L"开启捷径", ButtonStyle::PrimaryGold);
        hBtnScClose_          = CreateCustomButton(hwnd_, ID_BTN_SC_CLOSE,           L"关闭/还原", ButtonStyle::Normal);
        hBtnScTriggerNearest_ = CreateCustomButton(hwnd_, ID_BTN_SC_TRIGGER_NEAREST, L"开启最近未开捷径",       ButtonStyle::Normal);

        shortcutControls_ = {
            hBtnScCoreOnly_, hBtnScClosedOnly_, hComboScType_, hComboScRadius_,
            hBtnScRefresh_, hEditScSearch_, hListShortcuts_,
            hBtnScTrigger_, hBtnScClose_, hBtnScTriggerNearest_
        };

        // ---------------- Tab 3: Updates (Scheme B: Remembered Channel + Asymmetric Split) ----------------
        hBtnUpdSrcAuto_   = CreateCustomButton(hwnd_, ID_BTN_UPD_SRC_AUTO,   L"自动",     ButtonStyle::SubTab);
        hBtnUpdSrcGitHub_ = CreateCustomButton(hwnd_, ID_BTN_UPD_SRC_GITHUB, L"海外直连", ButtonStyle::SubTab);
        hBtnUpdSrcQuark_  = CreateCustomButton(hwnd_, ID_BTN_UPD_SRC_QUARK,  L"国内夸克", ButtonStyle::SubTab);

        hBtnCheckTrainer_ = CreateCustomButton(hwnd_, ID_BTN_CHECK_TRAINER, L"重新检测",     ButtonStyle::Normal);
        hBtnApplyTrainer_ = CreateCustomButton(hwnd_, ID_BTN_APPLY_TRAINER, L"更新并重启",   ButtonStyle::PrimaryGold);
        hBtnLinkTrainer_  = CreateCustomButton(hwnd_, ID_BTN_LINK_TRAINER,  L"GitHub Release", ButtonStyle::Normal);
        hBtnQQDownload_ = CreateCustomButton(hwnd_, ID_BTN_QQ_DOWNLOAD, L"QQ 闪传", ButtonStyle::Normal);

        hBtnCheckZh_      = CreateCustomButton(hwnd_, ID_BTN_CHECK_ZHPATCH, L"检测更新",     ButtonStyle::Normal);
        hBtnApplyZh_      = CreateCustomButton(hwnd_, ID_BTN_APPLY_ZHPATCH, L"立即热更新",   ButtonStyle::PrimaryGold);
        hBtnZhHotReload_  = CreateCustomButton(hwnd_, ID_BTN_ZH_HOTRELOAD,  L"F9 热重载",    ButtonStyle::Normal);
        hBtnLinkZh_       = CreateCustomButton(hwnd_, ID_BTN_LINK_ZHPATCH,  L"汉化发布说明", ButtonStyle::Normal);
        hBtnRefreshLocal_ = CreateCustomButton(hwnd_, ID_BTN_REFRESH_LOCAL, L"刷新",         ButtonStyle::Normal);

        hEditGameDir_      = CreateDarkEdit(hwnd_, ID_EDIT_GAME_DIR,   L"", ID_BTN_SAVE_GAME_DIR, false, 512);
        hBtnSaveGameDir_   = CreateCustomButton(hwnd_, ID_BTN_SAVE_GAME_DIR,   L"保存",         ButtonStyle::Normal);
        hBtnOpenLan_       = CreateCustomButton(hwnd_, ID_BTN_OPEN_LAN,        L"局域网伴侣",   ButtonStyle::Normal);
        hBtnOpenWebStudio_ = CreateCustomButton(hwnd_, ID_BTN_OPEN_WEB_STUDIO, L"打开网页端",   ButtonStyle::AccentTonal);
        hBtnCopyDiag_      = CreateCustomButton(hwnd_, ID_BTN_COPY_DIAG,       L"复制诊断",     ButtonStyle::Normal);
        hBtnExportLog_     = CreateCustomButton(hwnd_, ID_BTN_EXPORT_LOG,      L"导出日志",     ButtonStyle::AccentTonal);
        hBtnRestartAdmin_  = CreateCustomButton(hwnd_, ID_BTN_RESTART_ADMIN,   L"管理员重启",   ButtonStyle::Normal);
#ifdef NRFW_COOP_SYNC_PROTO
        hBtnCoopSyncPing_  = CreateCustomButton(hwnd_, ID_BTN_COOP_SYNC_PING,  T(L"双端同帧 Ping", L"Sync Ping"), ButtonStyle::PrimaryGold);
        hLblCoopSync_      = CreateWindowExW(
            0, L"STATIC", L"ST=WAIT W=0/0 TX=0 RX=0 T=0 P-",
            WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE | SS_ENDELLIPSIS,
            0, 0, 10, 10, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_LBL_COOP_SYNC_STATUS)),
            hInst_, nullptr);
#endif

        updateControls_ = {
            hBtnUpdSrcAuto_, hBtnUpdSrcGitHub_, hBtnUpdSrcQuark_,
            hBtnCheckTrainer_, hBtnApplyTrainer_, hBtnLinkTrainer_, hBtnQQDownload_,
            hBtnApplyZh_, hBtnZhHotReload_, hBtnLinkZh_, hBtnRefreshLocal_,
            hEditGameDir_, hBtnSaveGameDir_, hBtnOpenLan_, hBtnOpenWebStudio_,
            hBtnCopyDiag_, hBtnExportLog_, hBtnRestartAdmin_
        };

        ApplyFontsToControls();
        SwitchTab(ActiveTab::Core);
        LayoutControls();

        std::wstring failedKeys = RegisterGlobalHotkeys();

        venompoolUpdater_.Initialize();
        updaterSnap_ = venompoolUpdater_.GetSnapshot();
        SetWindowTextW(hEditGameDir_,
                       (!updaterSnap_.config.gameDirOverride.empty()
                            ? updaterSnap_.config.gameDirOverride
                            : updaterSnap_.detectedGameDir).c_str());

        // Resolve initial language: explicit config ("zh" / "en") or auto-detect Windows UI language
        bool startEnglish = isEn_;
        if (updaterSnap_.config.language == L"zh") {
            startEnglish = false;
        } else if (updaterSnap_.config.language == L"en") {
            startEnglish = true;
        }
        ApplyLanguage(startEnglish, false);
        venompoolUpdater_.CheckAllAsync();

        // Thread-safe language callback from RemoteServer HTTP worker threads
        remoteServer_.SetLangCallback([this](bool en) {
            if (hwnd_) {
                PostMessageW(hwnd_, kMsgRemoteLangChanged, en ? 1 : 0, 0);
            }
        });

        // Strictly OFF by default at normal startup — only start automatically when --enable-remote is passed
        if (cliOpts_.hasEnableRemote) {
            int initPort = cliOpts_.hasPort ? cliOpts_.remotePort : 0;
            if (initPort != 0 && (initPort < 1024 || initPort > 65535)) initPort = 0;
            std::string initPin = cliOpts_.hasPin ? cliOpts_.remotePin : updaterSnap_.config.remotePin;
            remoteServer_.Start(static_cast<uint16_t>(initPort), initPin);
        }
        SyncLanStatusButton();

        if (cliOpts_.demoMode) {
            moonknightEngine_.SetDemoMode(true);
        }
        if (moonknightEngine_.Start(reinterpret_cast<uintptr_t>(hwnd_))) {
            const bool ownersOk = VerifyAllMoonKnightVenompoolOwners();
            const std::wstring startupBase =
                moonknight_venompool::provenance::ResolveVerifiedStartupToast(isEn_);
            std::wstring extra;
#ifdef NRFW_COOP_DIAGNOSTICS
            if (!cliOpts_.demoMode) {
                extra += coopTrace_.Start(moonknightEngine_)
                    ? T(L" | 联机时在本机记录血量与背包变化", L" | Logging local co-op HP and bag changes")
                    : T(L" | 未能创建联机诊断记录", L" | Could not open co-op diagnostics");
            }
#endif
            if (!failedKeys.empty()) {
                extra += isEn_ ? (L" | Hotkeys in use: " + failedKeys) : (L" | 热键被占用: " + failedKeys);
            }
            if (remoteServer_.IsRunning()) {
                extra += isEn_
                    ? (L" | LAN :" + std::to_wstring(remoteServer_.GetPort()))
                    : (L" | 网页伴侣 :" + std::to_wstring(remoteServer_.GetPort()));
            }
            if (!extra.empty()) {
                SetToast(startupBase + extra, ownersOk);
            } else {
                SetToast(startupBase + Tr(isEn_,
                    L"（热键 F1–F7 · 小键盘 1–6）",
                    L" (F1–F7 · Num 1–6)"), ownersOk);
            }
        } else {
            SetToast(T(L"内存引擎启动失败，请尝试以与游戏相同的权限运行",
                       L"Failed to start memory engine — try running with the same elevation as the game"), false);
        }

        InitQpcClock();
        RefreshDisplayRefreshRate(false);
        framePacer_.Start(hwnd_, kMsgRenderFrame, displayRefresh_);
        SetTimer(hwnd_, kRefreshTimerId, kWatchdogTimerMs, nullptr);
        PollAllSnapshots();
        NotifyUiInteraction(0.6);
    }

    void CancelWorldDrag() {
        if (!finleyWorldView_.IsDragging()) return;
        InvalidateRect(hwnd_, &finleyWorldView_.GetPointerUpdateRect(), FALSE);
        finleyWorldView_.CancelDrag();
        if (GetCapture() == hwnd_) ReleaseCapture();
    }

    bool IsWorldFinleyActive() const noexcept {
        return activeTab_ == ActiveTab::Finley && worldSubTab_ == WorldSubTab::Finley;
    }
    bool IsWorldShortcutsActive() const noexcept {
        return activeTab_ == ActiveTab::Finley && worldSubTab_ == WorldSubTab::Shortcuts;
    }

    void SetWorldSubTab(WorldSubTab sub) {
        if (worldSubTab_ == sub && activeTab_ == ActiveTab::Finley) {
            SyncMapButtons();
            return;
        }
        if (worldSubTab_ == WorldSubTab::Finley && sub != WorldSubTab::Finley) {
            CancelWorldDrag();
            finleyWorldView_.OnMouseLeave();
        } else if (worldSubTab_ == WorldSubTab::Shortcuts && sub != WorldSubTab::Shortcuts) {
            radarWidget_.ClearHover();
        }
        worldSubTab_ = sub;
        findFinley_ = false;
        SyncMapButtons();
        UpdateShortcutsScanState();
        if (IsWorldShortcutsActive()) {
            RebuildShortcutFilter();
            moonknightEngine_.RequestRefreshShortcuts();
        }
        if (hwnd_) InvalidateRect(hwnd_, &layout_.finleyAreaRc, FALSE);
        NotifyUiInteraction(0.5);
    }

    void SwitchTab(ActiveTab tab, nrfw::ItemRefHandle forgeRef = {}) {
        // Route legacy ActiveTab::Shortcuts calls straight into the merged tab
        if (tab == ActiveTab::Shortcuts) {
            tab = ActiveTab::Finley;
            worldSubTab_ = WorldSubTab::Shortcuts;
            findFinley_ = false;
        }
        if (activeTab_ == ActiveTab::Finley && tab != activeTab_) {
            CancelWorldDrag();
            finleyWorldView_.OnMouseLeave();
            radarWidget_.ClearHover();
        }
        activeTab_ = tab;
        buttonMeta_[ID_TAB_CORE].active      = (tab == ActiveTab::Core);
        buttonMeta_[ID_TAB_FINLEY].active    = (tab == ActiveTab::Finley);
        buttonMeta_[ID_TAB_ITEMS].active     = (tab == ActiveTab::Items);
        buttonMeta_[ID_TAB_FORGE].active     = (tab == ActiveTab::Forge);
        buttonMeta_[ID_TAB_SHORTCUTS].active = false;
        buttonMeta_[ID_TAB_UPDATES].active   = (tab == ActiveTab::Updates);

        if (tab != ActiveTab::Items) {
            HideQuantityPopover();
        }

        const int showCore  = (tab == ActiveTab::Core)      ? SW_SHOW : SW_HIDE;
        const int showItems = (tab == ActiveTab::Items)     ? SW_SHOW : SW_HIDE;
        const int showUpd   = (tab == ActiveTab::Updates)   ? SW_SHOW : SW_HIDE;

        for (HWND h : coreControls_)      if (h) ShowWindow(h, showCore);
        ShowCorePage(coreSubTab_);
        for (HWND h : itemBaseControls_)  if (h) ShowWindow(h, showItems);
        for (HWND h : itemSpawnControls_) if (h) ShowWindow(h, showItems);
        for (HWND h : itemAffixControls_) if (h) ShowWindow(h, SW_HIDE);
        for (HWND h : { hEditItemLevel_, hComboItemRarity_,
                        hComboPotSockets_, hComboFusionLinks_, hEditStoredPot_, hBtnPotApply_, hBtnItemGems3_,
                        hComboPresets_, hBtnPresetForge_, hBtnPresetGive_, hBtnPresetSave_, hBtnPresetDel_,
                        hBtnRModeSpawn_, hBtnRModeAffix_, hComboCatalogCat_ }) {
            if (h) ShowWindow(h, SW_HIDE);
        }
        SyncSelectedSlotBarControls();
        SyncMapButtons();
        for (HWND h : updateControls_)    if (h) ShowWindow(h, showUpd);
        if (tab != ActiveTab::Updates) {
            if (hBtnCheckZh_) ShowWindow(hBtnCheckZh_, SW_HIDE);
        }

        if (tab == ActiveTab::Forge) forge_.Open(forgeRef);
        else forge_.Hide();

        UpdateShortcutsScanState();

        if (tab == ActiveTab::Items) {
            moonknightEngine_.RequestRefreshBag();
            RefreshPresetsCombo();
        } else if (IsWorldShortcutsActive()) {
            moonknightEngine_.RequestRefreshShortcuts();
            RebuildShortcutFilter();
        } else if (tab == ActiveTab::Updates) {
            venompoolUpdater_.RefreshLocalState();
            updaterSnap_ = venompoolUpdater_.GetSnapshot();
            SyncUpdaterButtons();
        }

        if (hTabCore_)      InvalidateRect(hTabCore_, nullptr, FALSE);
        if (hTabFinley_)    InvalidateRect(hTabFinley_, nullptr, FALSE);
        if (hTabItems_)     InvalidateRect(hTabItems_, nullptr, FALSE);
        if (hTabForge_)     InvalidateRect(hTabForge_, nullptr, FALSE);
        if (hTabShortcuts_) ShowWindow(hTabShortcuts_, SW_HIDE);
        if (hTabUpdates_)   InvalidateRect(hTabUpdates_, nullptr, FALSE);
        InvalidateRect(hwnd_, nullptr, FALSE);
        NotifyUiInteraction(0.6);
    }

    void SwitchRightItemsMode(RightItemsMode mode) {
        rightMode_ = mode;
        buttonMeta_[ID_RMODE_SPAWN].active = (mode == RightItemsMode::Spawn);
        buttonMeta_[ID_RMODE_AFFIX].active = (mode == RightItemsMode::Affix);

        if (activeTab_ == ActiveTab::Items) {
            const int showSpawn = (mode == RightItemsMode::Spawn) ? SW_SHOW : SW_HIDE;
            const int showAffix = (mode == RightItemsMode::Affix) ? SW_SHOW : SW_HIDE;
            for (HWND h : itemSpawnControls_) if (h) ShowWindow(h, showSpawn);
            for (HWND h : itemAffixControls_) if (h) ShowWindow(h, showAffix);
        }
        InvalidateRect(hBtnRModeSpawn_, nullptr, FALSE);
        InvalidateRect(hBtnRModeAffix_, nullptr, FALSE);
        InvalidateRect(hwnd_, &layout_.rightDetailCard, FALSE);
    }

    void SwitchBagCategory(BagFilterTab cat) {
        bagFilterTab_ = cat;
        HideQuantityPopover();
        for (size_t i = 0; i < hBagCatBtns_.size(); ++i) {
            buttonMeta_[ID_BAG_CAT_WORN + static_cast<int>(i)].active = (static_cast<size_t>(cat) == i);
            InvalidateRect(hBagCatBtns_[i], nullptr, FALSE);
        }
        gridScrollY_ = 0;
        gridTargetScrollY_ = 0;
        gridScrollYf_ = 0.0f;
        RebuildBagFilter();
    }

    void ApplyFontsToControls() {
        SendMessageW(hEditLevel_,         WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.monoBold), TRUE);
        SendMessageW(hEditCerimCore_,     WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.monoBold), TRUE);
        for (HWND edit : hRateEdits_) if (edit)
            SendMessageW(edit, WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.monoBold), TRUE);
        SendMessageW(hEditParryMult_,     WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.monoBold), TRUE);
        if (hEditLoadoutName_) {
            SendMessageW(hEditLoadoutName_, WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.small), TRUE);
        }
        SendMessageW(hEditActiveInsight_, WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.monoBold), TRUE);
        SendMessageW(hEditClassInsight_,  WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.monoBold), TRUE);

        SendMessageW(hEditBagSearch_,     WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.small),    TRUE);
        SendMessageW(hEditGold_,          WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.monoBold), TRUE);
        SendMessageW(hEditSilver_,        WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.monoBold), TRUE);
        SendMessageW(hEditCopper_,        WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.monoBold), TRUE);
        SendMessageW(hEditCrucible_,      WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.monoBold), TRUE);
        SendMessageW(hPopEditQty_,        WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.monoBold), TRUE);
        SendMessageW(hEditItemLevel_,     WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.monoBold), TRUE);
        SendMessageW(hEditItemCount_,     WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.monoBold), TRUE);
        SendMessageW(hEditStoredPot_,     WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.monoBold), TRUE);
        SendMessageW(hEditCatalogSearch_, WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.body),     TRUE);
        SendMessageW(hEditGiveCount_,     WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.monoBold), TRUE);
        SendMessageW(hEditGiveLevel_,     WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.monoBold), TRUE);
        SendMessageW(hEditAffixTier_,     WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.monoBold), TRUE);
        SendMessageW(hEditAffixExalt_,    WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.monoBold), TRUE);
        SendMessageW(hEditAffixSearch_,   WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.body),     TRUE);

        SendMessageW(hListCatalogItems_,   LB_SETITEMHEIGHT, 0, S(50));
        SendMessageW(hListCurAffixes_,     LB_SETITEMHEIGHT, 0, S(24));
        SendMessageW(hListCatalogAffixes_, LB_SETITEMHEIGHT, 0, S(24));
        SendMessageW(hListShortcuts_,      LB_SETITEMHEIGHT, 0, S(42));
        SendMessageW(hEditScSearch_,       WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.small), TRUE);

        auto setupCombo = [&](HWND cb) {
            SendMessageW(cb, WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.small), TRUE);
            SendMessageW(cb, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), S(20));
            SendMessageW(cb, CB_SETITEMHEIGHT, 0, S(22));
        };
        setupCombo(hComboItemRarity_);
        setupCombo(hComboPotSockets_);
        setupCombo(hComboFusionLinks_);
        setupCombo(hComboGiveRarity_);
        setupCombo(hComboCatalogCat_);
        setupCombo(hComboAffixType_);
        setupCombo(hComboScType_);
        setupCombo(hComboScRadius_);
        setupCombo(hComboPresets_);
        if (hComboLoadouts_) setupCombo(hComboLoadouts_);

        SendMessageW(hEditGameDir_,   WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.body), TRUE);
    }

    std::wstring RegisterGlobalHotkeys() {
        std::wstring failed;
        auto tryReg = [&](int id, UINT vk, const wchar_t* name, UINT modifiers = MOD_NOREPEAT) {
            if (!RegisterHotKey(hwnd_, id, modifiers, vk)) {
                if (!failed.empty()) failed += L"/";
                failed += name;
            }
        };
        tryReg(HK_LOCK_HP,        VK_F1, L"F1");
        tryReg(HK_LOCK_STAMINA,   VK_F2, L"F2");
        tryReg(HK_INFINITE_FOCUS, VK_F3, L"F3");
        tryReg(HK_INVINCIBLE,          VK_F4, L"F4");
        tryReg(HK_INVISIBLE,           VK_F5, L"F5");
        tryReg(HK_INFINITE_DURABILITY, VK_F6, L"F6");
        tryReg(HK_FREE_UPGRADES,       VK_F7, L"F7", MOD_NOREPEAT);
        hotkeysRegistered_ = true;
        return failed;
    }

    // Leave the numeric keypad available to editors and unrelated applications.
    void SyncNumpad(bool enable) {
        if (enable == numpadActive_) return;
        numpadActive_ = enable;
        std::wstring failed;
        for (int i = 0; i < static_cast<int>(kQolCount); ++i) {
            if (!enable) UnregisterHotKey(hwnd_, HK_QOL_FIRST + i);
            else if (!RegisterHotKey(hwnd_, HK_QOL_FIRST + i, MOD_NOREPEAT, VK_NUMPAD1 + i)) {
                if (!failed.empty()) failed += L", ";
                failed += kQolKeys[static_cast<size_t>(i)];
            }
        }
        if (!failed.empty()) SetToast(std::wstring(T(L"热键已占用 ", L"Hotkeys in use ")) + failed, false);
    }

    bool WantsNumpad() const {
        if (!snapshot_.inWorld || !snapshot_.realmWriteAllowed || !hotkeysRegistered_) return false;
        HWND fg = GetForegroundWindow();
        if (fg == hwnd_) {
            wchar_t cls[32]{};
            GetClassNameW(GetFocus(), cls, 32);
            return lstrcmpiW(cls, L"Edit") != 0;
        }
        DWORD pid = 0;
        GetWindowThreadProcessId(fg, &pid);
        return pid && pid == snapshot_.pid;
    }

    void UnregisterGlobalHotkeys() {
        if (!hotkeysRegistered_ || !hwnd_) return;
        SyncNumpad(false);
        UnregisterHotKey(hwnd_, HK_LOCK_HP);
        UnregisterHotKey(hwnd_, HK_LOCK_STAMINA);
        UnregisterHotKey(hwnd_, HK_INFINITE_FOCUS);
        UnregisterHotKey(hwnd_, HK_INVINCIBLE);
        UnregisterHotKey(hwnd_, HK_INVISIBLE);
        UnregisterHotKey(hwnd_, HK_INFINITE_DURABILITY);
        UnregisterHotKey(hwnd_, HK_FREE_UPGRADES);
        hotkeysRegistered_ = false;
    }

    void Shutdown() {
        if (shutdownDone_) return;
        shutdownDone_ = true;
        cmdPalette_.Destroy();
#ifdef NRFW_COOP_DIAGNOSTICS
        coopTrace_.Stop();
#endif
        moonknightEngine_.RequestStop();
        if (hLanDlg_) {
            DestroyWindow(hLanDlg_);
            hLanDlg_ = nullptr;
        }
        forge_.Destroy();
        remoteServer_.SetLangCallback(nullptr);
        remoteServer_.Stop();
        framePacer_.Stop();
        if (hwnd_) {
            KillTimer(hwnd_, kRefreshTimerId);
            UnregisterGlobalHotkeys();
        }
        venompoolUpdater_.Shutdown();
        moonknightEngine_.Stop();
        DestroyCachedBuffers();
        moonknightAssets_.Shutdown();
        venompoolFonts_.Destroy();
        brushes_.Destroy();
        if (hAppIconBig_) {
            DestroyIcon(hAppIconBig_);
            hAppIconBig_ = nullptr;
        }
        if (hAppIconSmall_) {
            DestroyIcon(hAppIconSmall_);
            hAppIconSmall_ = nullptr;
        }
    }

    // ==================== FLOATING INLINE QUANTITY POPOVER ====================

    void ShowQuantityPopoverForTile(size_t filteredRow) {
        if (filteredRow >= filteredBagIndices_.size()) return;
        const size_t bagIdx = filteredBagIndices_[filteredRow];
        if (bagIdx >= snapshot_.bagItems.size()) return;
        const auto& item = snapshot_.bagItems[bagIdx];

        RECT gridCr{};
        GetClientRect(hInvGrid_, &gridCr);
        const int gw = gridCr.right - gridCr.left;
        const int gh = gridCr.bottom - gridCr.top;
        if (gw <= 0 || gh <= 0) return;

        RECT tileRc = CalcGridTileRect(filteredRow, gw);

        const int popW = std::min(gw - S(12), S(268));
        const int popH = S(38);
        int popX = (tileRc.left + tileRc.right - popW) / 2;
        popX = std::clamp(popX, S(6), std::max(S(6), gw - popW - S(6)));

        int popY = tileRc.bottom + S(4);
        if (popY + popH > gh - S(6)) {
            popY = tileRc.top - popH - S(4);
        }
        popY = std::clamp(popY, S(6), std::max(S(6), gh - popH - S(6)));

        popoverRect_ = { popX, popY, popX + popW, popY + popH };
        popoverVisible_ = true;
        popoverTileIndex_ = filteredRow;

        const int innerY = popY + S(6);
        const int ctrlH = S(26);
        int x = popX + S(40); // space for "数量:" label
        const int wEdit = S(58);
        popoverEditFrame_ = { x, innerY, x + wEdit, innerY + ctrlH };
        MoveWindow(hPopEditQty_, x + S(3), innerY + S(5), wEdit - S(6), ctrlH - S(8), TRUE);
        x += wEdit + S(5);

        const int wQuick = S(36);
        const int wOk    = S(44);
        const int wClose = S(26);
        MoveWindow(hPopBtnX10_,   x, innerY, wQuick, ctrlH, TRUE);
        x += wQuick + S(4);
        MoveWindow(hPopBtnX99_,   x, innerY, wQuick, ctrlH, TRUE);
        x += wQuick + S(4);
        MoveWindow(hPopBtnApply_, x, innerY, wOk, ctrlH, TRUE);
        MoveWindow(hPopBtnClose_, popX + popW - S(6) - wClose, innerY, wClose, ctrlH, TRUE);

        SetWindowTextW(hPopEditQty_, std::to_wstring(item.count).c_str());
        ShowWindow(hPopEditQty_,  SW_SHOW);
        ShowWindow(hPopBtnX10_,   SW_SHOW);
        ShowWindow(hPopBtnX99_,   SW_SHOW);
        ShowWindow(hPopBtnApply_, SW_SHOW);
        ShowWindow(hPopBtnClose_, SW_SHOW);

        SetFocus(hPopEditQty_);
        SendMessageW(hPopEditQty_, EM_SETSEL, 0, -1);
        InvalidateRect(hInvGrid_, nullptr, FALSE);
    }

    void HideQuantityPopover() {
        popoverVisible_ = false;
        popoverTileIndex_ = static_cast<size_t>(-1);
        if (hPopEditQty_)  ShowWindow(hPopEditQty_,  SW_HIDE);
        if (hPopBtnX10_)   ShowWindow(hPopBtnX10_,   SW_HIDE);
        if (hPopBtnX99_)   ShowWindow(hPopBtnX99_,   SW_HIDE);
        if (hPopBtnApply_) ShowWindow(hPopBtnApply_, SW_HIDE);
        if (hPopBtnClose_) ShowWindow(hPopBtnClose_, SW_HIDE);
        if (hInvGrid_) InvalidateRect(hInvGrid_, nullptr, FALSE);
    }

    void ApplyQuantityFromPopover(int32_t qty) {
        if (!CanEditHero()) return;
        const auto* bagItem = GetSelectedBagItem();
        if (!snapshot_.inWorld || !bagItem) {
            SetToast(T(L"请先进入游戏世界并选中背包槽位", L"Enter the game world and select a bag slot first"), false);
            return;
        }
        if (!IsBagItemStackable(*bagItem)) {
            SetToast(T(L"该物品不可堆叠，数量固定为 1", L"This item cannot be stacked (count is fixed at 1)"), false);
            HideQuantityPopover();
            return;
        }
        qty = std::clamp(qty, 1, 9999);
        SetWindowTextW(hPopEditQty_, std::to_wstring(qty).c_str());
        SetWindowTextW(hEditItemCount_, std::to_wstring(qty).c_str());

        nrfw::EditItemStatsRequest req{};
        req.itemRef = bagItem->itemRef;
        req.expectedGuid = bagItem->itemGuid;
        req.setCount = true;
        req.count = static_cast<uint16_t>(qty);
        if (!moonknightEngine_.RequestEditBagItemStats(snapshot_.worldRevision, req)) return;

        const auto* cat = nrfw::FindCatalogItemByGuid(bagItem->itemGuid);
        std::wstring name = cat ? ItemDisplayName(cat)
                                : (std::wstring(T(L"槽位 #", L"Slot #")) + std::to_wstring(bagItem->slotIndex));
        SetToast(isEn_
            ? (L"Requested qty change for [" + name + L"] -> " + std::to_wstring(qty))
            : (L"已请求将 [" + name + L"] 数量修改为 " + std::to_wstring(qty)), true);
        HideQuantityPopover();
    }

    // ==================== 5-COLUMN INVENTORY GRID METRICS & WNDPROC ====================

    // In-game order: active hands, two armour rows, rings, two tool rows.
    // Empty positions are retained and never resolve to a selectable bag item.
    static constexpr size_t kWornCount = 15;
    static constexpr size_t kEmptyCell = static_cast<size_t>(-1);

    int WornCell(const nrfw::BagItemSnapshot& item) const noexcept {
        if (!item.equipped) return -1;
        const int slot = item.equipSlotIndex;
        const int right = std::clamp(snapshot_.activeHandIndex, 0, 2);
        const int left = snapshot_.activeOffhandIndex < 0 ? right : std::clamp(snapshot_.activeOffhandIndex, 0, 2);
        if (slot == 9 + right) return 0;
        if (slot == 5 + left) return 1;
        if (slot >= 0 && slot <= 3) return 2 + slot;
        if (slot >= 12 && slot <= 14) return 6 + slot - 12;
        if (slot >= 28 && slot <= 33) return 9 + slot - 28;
        return -1;
    }

    void DrawWornPlaceholder(HDC hdc, RECT tile, size_t index) {
        using Sprite = nrfw::UiSprite;
        static constexpr Sprite icons[] = {
            Sprite::SlotSilhouetteMainhand, Sprite::SlotSilhouetteOffhand,
            Sprite::SlotSilhouetteHelm, Sprite::SlotSilhouetteBody,
            Sprite::SlotSilhouettePants, Sprite::SlotSilhouetteGloves,
            Sprite::SlotSilhouetteRing, Sprite::SlotSilhouetteRing, Sprite::SlotSilhouetteRing
        };
        DrawRoundRect(hdc, tile, S(2), RGB(21, 23, 26), RGB(51, 54, 59), 1);
        if (index < std::size(icons)) {
            const int inset = (tile.right - tile.left) / 4;
            InflateRect(&tile, -inset, -inset);
            DrawUiSprite(hdc, icons[index], tile, 98, true);
        } else {
            const auto label = std::wstring(T(L"工具 ", L"Tool ")) + std::to_wstring(index - 8);
            DrawTextStyled(hdc, label.c_str(), tile, venompoolFonts_.small, kTextMuted,
                           DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }

    void GetGridMetrics(int gridClientW, int& outCols, int& outTileSize, int& outGap, int& outPadX) const noexcept {
        if (bagFilterTab_ == BagFilterTab::Worn) {
            RECT client{};
            if (hInvGrid_) GetClientRect(hInvGrid_, &client);
            outCols = 3;
            outGap = S(8);
            const int byWidth = (gridClientW - S(16) - 2 * outGap) / 3;
            const int byHeight = (static_cast<int>(client.bottom) - S(16) - 5 * outGap) / 6;
            outTileSize = std::max(1, std::min({byWidth, std::max(S(54), byHeight), S(112)}));
            outPadX = (gridClientW - 3 * outTileSize - 2 * outGap) / 2;
            return;
        }
        outCols = (gridClientW < S(400)) ? 4 : 5;
        outGap = S(6);
        outPadX = S(8);
        int avail = std::max(S(220), gridClientW - 2 * outPadX - (outCols - 1) * outGap);
        outTileSize = std::max(S(54), avail / outCols);
        // Center horizontally if spare pixels exist
        int used = outCols * outTileSize + (outCols - 1) * outGap;
        outPadX = std::max(S(6), (gridClientW - used) / 2);
    }

    RECT CalcGridTileRect(size_t idx, int gridClientW) const noexcept {
        int cols = 5, tile = 74, gap = 6, padX = 8;
        GetGridMetrics(gridClientW, cols, tile, gap, padX);
        // The first three rows use only the left two columns.
        if (bagFilterTab_ == BagFilterTab::Worn) idx += std::min<size_t>(idx / 2, 3);
        int r = static_cast<int>(idx / static_cast<size_t>(cols));
        int c = static_cast<int>(idx % static_cast<size_t>(cols));
        int x = padX + c * (tile + gap);
        int y = S(8) + r * (tile + gap) - gridScrollY_;
        return { x, y, x + tile, y + tile };
    }

    void UpdateGridScrollInfo() {
        if (!hInvGrid_) return;
        RECT cr{};
        GetClientRect(hInvGrid_, &cr);
        int gw = cr.right - cr.left;
        int gh = cr.bottom - cr.top;
        if (gw <= 0 || gh <= 0) return;

        int cols = 5, tile = 74, gap = 6, padX = 8;
        GetGridMetrics(gw, cols, tile, gap, padX);
        int rows = static_cast<int>((filteredBagIndices_.size() + static_cast<size_t>(cols) - 1) / static_cast<size_t>(cols));
        const int totalH = bagFilterTab_ == BagFilterTab::Worn
            ? S(16) + 6 * tile + 5 * gap : S(16) + rows * (tile + gap);

        int maxScroll = std::max(0, totalH - gh);
        gridScrollY_ = std::clamp(gridScrollY_, 0, maxScroll);
        gridTargetScrollY_ = std::clamp(gridTargetScrollY_, 0, maxScroll);
        gridScrollYf_ = std::clamp(gridScrollYf_, 0.0f, static_cast<float>(maxScroll));

        SCROLLINFO si{};
        si.cbSize = sizeof(si);
        si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
        si.nMin = 0;
        si.nMax = std::max(0, totalH - 1);
        si.nPage = static_cast<UINT>(gh);
        si.nPos = gridScrollY_;
        SetScrollInfo(hInvGrid_, SB_VERT, &si, TRUE);
    }

    int HitTestGridTile(int mx, int my) const noexcept {
        RECT cr{};
        GetClientRect(hInvGrid_, &cr);
        int gw = cr.right - cr.left;
        for (size_t i = 0; i < filteredBagIndices_.size(); ++i) {
            if (filteredBagIndices_[i] == kEmptyCell) continue;
            RECT tr = CalcGridTileRect(i, gw);
            if (mx >= tr.left && mx < tr.right && my >= tr.top && my < tr.bottom) {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    void PaintInventoryGrid(HDC targetHdc, const RECT& dirtyRc) {
        RECT cr{};
        GetClientRect(hInvGrid_, &cr);
        const int gw = cr.right - cr.left;
        const int gh = cr.bottom - cr.top;
        if (gw <= 0 || gh <= 0) return;

        if (!EnsureGridBuffers(targetHdc, gw, gh)) return;
        HDC hdc = gridBackDc_;

        RECT paintRc = dirtyRc;
        if (paintRc.right <= paintRc.left || paintRc.bottom <= paintRc.top) {
            paintRc = cr;
        }

        // Copy pre-blended painterly backdrop into backbuffer (zero stretch per frame!)
        BitBlt(hdc, paintRc.left, paintRc.top,
               paintRc.right - paintRc.left, paintRc.bottom - paintRc.top,
               gridBgDc_, paintRc.left, paintRc.top, SRCCOPY);

        int savedDc = SaveDC(hdc);
        IntersectClipRect(hdc, paintRc.left, paintRc.top, paintRc.right, paintRc.bottom);

        if (!snapshot_.inWorld) {
            DrawTextStyled(hdc, T(L"进入游戏世界后将自动显示实时物品栏网格",
                                  L"Enter the game world to inspect live inventory"),
                           cr, venompoolFonts_.body, kTextMuted, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        } else if (filteredBagIndices_.empty()) {
            DrawTextStyled(hdc, T(L"当前分类或搜索条件下暂无匹配物品",
                                  L"No matching items in this filter"),
                           cr, venompoolFonts_.body, kTextMuted, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        } else {
            for (size_t i = 0; i < filteredBagIndices_.size(); ++i) {
                RECT tr = CalcGridTileRect(i, gw);
                RECT hit{};
                RECT paddedTr = { tr.left - S(3), tr.top - S(3), tr.right + S(3), tr.bottom + S(3) };
                if (!IntersectRect(&hit, &paddedTr, &paintRc)) continue;

                const size_t bagIdx = filteredBagIndices_[i];
                const bool worn = bagFilterTab_ == BagFilterTab::Worn;
                if (worn && bagIdx == kEmptyCell) {
                    DrawWornPlaceholder(hdc, tr, i);
                    continue;
                }
                if (bagIdx >= snapshot_.bagItems.size()) continue;
                const auto& item = snapshot_.bagItems[bagIdx];
                const auto* cat = nrfw::FindCatalogItemByGuid(item.itemGuid);
                const bool isSelected = (item.itemRef == selectedBagRef_);
                const bool isHovered  = (static_cast<int>(i) == hoveredGridIdx_);

                // 1. Authentic painterly rarity tile background
                if (!DrawUiSprite(hdc, RaritySlotSprite(item.rarity), tr, 255, false)) {
                    DrawRoundRect(hdc, tr, S(5), kBgCard, kBorderSubtle, 1);
                }

                // 2. Exalted corner indicator if any affix has exaltStacks > 0
                bool exalted = false;
                const size_t ac = std::min<size_t>(item.affixCount, nrfw::kMaxItemAffixes);
                for (size_t k = 0; k < ac; ++k) {
                    if (item.affixes[k].exaltStacks > 0) { exalted = true; break; }
                }
                if (exalted) {
                    DrawUiSprite(hdc, nrfw::UiSprite::SlotExaltedIndicator, tr, 180, false);
                }

                // 3. Real embedded Open Beta item icon (LRU-cached, pin=false)
                const int pad = worn ? S(1) : S(7);
                RECT iconRc = { tr.left + pad, tr.top + pad, tr.right - pad, tr.bottom - pad };
                int32_t iconIdx = nrfw::FindItemIconAssetIndex(item.itemGuid);
                if (iconIdx >= 0 && moonknightAssets_.IsLoaded()) {
                    moonknightAssets_.DrawSprite(hdc, static_cast<uint32_t>(iconIdx), iconRc, 255, true, false);
                } else {
                    std::wstring fallback = cat ? std::wstring(ItemDisplayName(cat)).substr(0, 2) : L"?";
                    DrawTextStyled(hdc, fallback.c_str(), iconRc, venompoolFonts_.smallBold, RarityColor(item.rarity),
                                   DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                }

                // 4. Equipped corner crest badge (top-left)
                if (item.equipped && !worn) {
                    RECT eqRc = { tr.left + S(3), tr.top + S(3), tr.left + S(21), tr.top + S(21) };
                    if (!DrawUiSprite(hdc, nrfw::UiSprite::SlotEquippedBadge, eqRc, 240, true)) {
                        DrawCircle(hdc, eqRc.left + S(6), eqRc.top + S(6), S(4), kStatusConnected);
                    }
                }

                // 5. Stack count (bottom-right) or item level for gear
                if (worn) {
                    if (i < 6 && item.level > 0) {
                        const int r = std::clamp<int>((tr.right - tr.left) / 5, S(12), S(17));
                        const int x = tr.right - r, y = tr.bottom - r;
                        DrawDiamond(hdc, x, y, r, RGB(176, 158, 120));
                        DrawDiamond(hdc, x, y, r - S(1), RGB(21, 25, 27));
                        RECT badge = { x - r, y - r, x + r, y + r };
                        DrawTextStyled(hdc, std::to_wstring(item.level).c_str(), badge, venompoolFonts_.smallBold,
                                       kTextPrimary, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                    }
                } else if (IsBagItemStackable(item) || item.count > 1) {
                    RECT smudgeRc = { tr.right - S(38), tr.bottom - S(26), tr.right - S(1), tr.bottom - S(1) };
                    DrawUiSprite(hdc, nrfw::UiSprite::SlotCountBackdrop, smudgeRc, 220, false);
                    std::wstring cntStr = std::to_wstring(item.count);
                    RECT cntRc = { tr.left + S(4), tr.bottom - S(22), tr.right - S(6), tr.bottom - S(3) };
                    DrawTextShadowed(hdc, cntStr.c_str(), cntRc, venompoolFonts_.countBold, RGB(0xFF, 0xFD, 0xF7),
                                     DT_RIGHT | DT_BOTTOM | DT_SINGLELINE);
                } else if (item.level > 0) {
                    std::wstring lvStr = L"Lv." + std::to_wstring(item.level);
                    RECT lvRc = { tr.left + S(5), tr.bottom - S(18), tr.right - S(5), tr.bottom - S(3) };
                    DrawTextShadowed(hdc, lvStr.c_str(), lvRc, venompoolFonts_.small, kTextPrimary,
                                     DT_RIGHT | DT_BOTTOM | DT_SINGLELINE);
                }

                // 6. Hover glow & warm antique-gold Selection Halo
                if (isHovered && !isSelected) {
                    DrawUiSprite(hdc, nrfw::UiSprite::SlotSelectedGlow, tr, 210, false);
                }
                if (isSelected) {
                    DrawAlphaGlowDisc(hdc, (tr.left + tr.right) / 2, (tr.top + tr.bottom) / 2,
                                      static_cast<float>((tr.right - tr.left) / 2 + S(6)), kAccentGold, 48);
                    RECT frameRc = { tr.left - S(2), tr.top - S(2), tr.right + S(2), tr.bottom + S(2) };
                    if (!DrawUiSprite(hdc, nrfw::UiSprite::SlotSelectedFrame, frameRc, 255, false)) {
                        DrawRoundRect(hdc, tr, S(4), CLR_INVALID, kAccentGold, 2);
                    }
                }
                if (exalted) {
                    RECT starRc = { tr.right - S(16), tr.top + S(2), tr.right - S(2), tr.top + S(16) };
                    if (!DrawUiSprite(hdc, nrfw::UiSprite::MapPinStar, starRc, 240, true)) {
                        DrawTextShadowed(hdc, L"★", starRc, venompoolFonts_.smallBold, kAccentGold,
                                         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                    }
                }
            }
        }

        // Paint Floating Inline Click-to-Edit Quantity Popover Card
        if (popoverVisible_) {
            RECT shRc = popoverRect_;
            OffsetRect(&shRc, S(2), S(3));
            DrawRoundRect(hdc, shRc, S(8), RGB(0x07, 0x06, 0x05), CLR_INVALID, 0);

            DrawRoundRect(hdc, popoverRect_, S(8), kBgPopover, kBorderGold, 1);
            RECT lblRc = { popoverRect_.left + S(8), popoverRect_.top, popoverEditFrame_.left - S(2), popoverRect_.bottom };
            DrawTextStyled(hdc, T(L"数量:", L"Qty:"), lblRc, venompoolFonts_.smallBold, kAccentGold, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawInputWell(hdc, popoverEditFrame_, S(4), true, true);
        }

        RestoreDC(hdc, savedDc);

        BitBlt(targetHdc, paintRc.left, paintRc.top,
               paintRc.right - paintRc.left, paintRc.bottom - paintRc.top,
               hdc, paintRc.left, paintRc.top, SRCCOPY);
    }

    LRESULT GridWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        switch (msg) {
            case WM_SIZE:
                UpdateGridScrollInfo();
                return 0;

            case WM_VSCROLL: {
                SCROLLINFO si{};
                si.cbSize = sizeof(si);
                si.fMask = SIF_ALL;
                GetScrollInfo(hwnd, SB_VERT, &si);
                int oldPos = si.nPos;
                switch (LOWORD(wParam)) {
                    case SB_LINEUP:        si.nPos -= S(42); break;
                    case SB_LINEDOWN:      si.nPos += S(42); break;
                    case SB_PAGEUP:        si.nPos -= static_cast<int>(si.nPage); break;
                    case SB_PAGEDOWN:      si.nPos += static_cast<int>(si.nPage); break;
                    case SB_THUMBTRACK:
                    case SB_THUMBPOSITION: si.nPos = si.nTrackPos; break;
                    default: break;
                }
                int maxPos = std::max(0, si.nMax - static_cast<int>(si.nPage) + 1);
                gridScrollY_ = std::clamp(si.nPos, 0, maxPos);
                gridTargetScrollY_ = gridScrollY_;
                gridScrollYf_ = static_cast<float>(gridScrollY_);
                if (gridScrollY_ != oldPos) {
                    HideQuantityPopover();
                    SetScrollPos(hwnd, SB_VERT, gridScrollY_, TRUE);
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }

            case WM_MOUSEWHEEL: {
                int delta = GET_WHEEL_DELTA_WPARAM(wParam);
                int step = static_cast<int>(std::lround(static_cast<double>(delta) / static_cast<double>(WHEEL_DELTA) * static_cast<double>(S(72))));
                SCROLLINFO si{};
                si.cbSize = sizeof(si);
                si.fMask = SIF_ALL;
                GetScrollInfo(hwnd, SB_VERT, &si);
                int maxPos = std::max(0, si.nMax - static_cast<int>(si.nPage) + 1);
                int nextTarget = std::clamp(gridTargetScrollY_ - step, 0, maxPos);
                if (nextTarget != gridTargetScrollY_ || nextTarget != gridScrollY_) {
                    gridTargetScrollY_ = nextTarget;
                    HideQuantityPopover();
                    NotifyUiInteraction(0.6);
                }
                return 0;
            }

            case WM_MOUSEMOVE: {
                int mx = GET_X_LPARAM(lParam);
                int my = GET_Y_LPARAM(lParam);
                int hit = HitTestGridTile(mx, my);
                if (hit != hoveredGridIdx_) {
                    hoveredGridIdx_ = hit;
                    TRACKMOUSEEVENT tme{};
                    tme.cbSize = sizeof(tme);
                    tme.dwFlags = TME_LEAVE;
                    tme.hwndTrack = hwnd;
                    TrackMouseEvent(&tme);
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }

            case WM_MOUSELEAVE:
                if (hoveredGridIdx_ != -1) {
                    hoveredGridIdx_ = -1;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;

            case WM_LBUTTONDOWN: {
                int mx = GET_X_LPARAM(lParam);
                int my = GET_Y_LPARAM(lParam);
                int hit = HitTestGridTile(mx, my);
                if (hit >= 0 && static_cast<size_t>(hit) < filteredBagIndices_.size()) {
                    size_t bagIdx = filteredBagIndices_[static_cast<size_t>(hit)];
                    if (bagIdx < snapshot_.bagItems.size()) {
                        const auto& item = snapshot_.bagItems[bagIdx];
                        if (item.itemRef != selectedBagRef_ && workingAffixesDirty_) {
                            SetToast(T(L"注意：切换槽位，已丢弃未保存的词条暂存",
                                       L"Note: Switched slot; discarded unsaved staged affixes"), false);
                        }
                        selectedBagRef_ = item.itemRef;
                        LoadSelectedBagItemIntoEditors(false);
                        if (snapshot_.writeAllowed && IsBagItemStackable(item)) {
                            ShowQuantityPopoverForTile(static_cast<size_t>(hit));
                        } else {
                            // Non-stackable gear/tools: select cleanly without opening quantity popover
                            HideQuantityPopover();
                            InvalidateRect(hInvGrid_, nullptr, FALSE);
                        }
                    }
                } else {
                    HideQuantityPopover();
                }
                return 0;
            }

            case WM_COMMAND: {
                const int id = LOWORD(wParam);
                const int code = HIWORD(wParam);
                if (code == BN_CLICKED) {
                    if (id == ID_POP_BTN_X10) {
                        ApplyQuantityFromPopover(10);
                        return 0;
                    }
                    if (id == ID_POP_BTN_X99) {
                        ApplyQuantityFromPopover(99);
                        return 0;
                    }
                    if (id == ID_POP_BTN_APPLY) {
                        int32_t qty = 1;
                        if (!ParseEditInt(hPopEditQty_, qty) || qty < 1 || qty > 9999) {
                            SetToast(T(L"数量需在 1–9999 之间", L"Quantity must be between 1 and 9999"), false);
                            return 0;
                        }
                        ApplyQuantityFromPopover(qty);
                        return 0;
                    }
                    if (id == ID_POP_BTN_CLOSE) {
                        HideQuantityPopover();
                        return 0;
                    }
                }
                return 0;
            }

            case WM_CTLCOLOREDIT: {
                HDC hdc = reinterpret_cast<HDC>(wParam);
                SetTextColor(hdc, kTextPrimary);
                SetBkColor(hdc, kBgInput);
                return reinterpret_cast<LRESULT>(brushes_.bgInput);
            }

            case WM_DRAWITEM:
                DrawCustomButton(reinterpret_cast<const DRAWITEMSTRUCT*>(lParam));
                return TRUE;

            case WM_ERASEBKGND:
                return 1;

            case WM_PAINT: {
                PAINTSTRUCT ps{};
                HDC hdc = BeginPaint(hwnd, &ps);
                PaintInventoryGrid(hdc, ps.rcPaint);
                EndPaint(hwnd, &ps);
                return 0;
            }

            default:
                return DefWindowProcW(hwnd, msg, wParam, lParam);
        }
    }

    // ==================== LAYOUT ====================

    void LayoutControls() {
        RECT cr{};
        GetClientRect(hwnd_, &cr);
        const int cw = std::max(S(kMinClientW), static_cast<int>(cr.right - cr.left));
        const int ch = std::max(S(kMinClientH), static_cast<int>(cr.bottom - cr.top));
        layout_.clientW = cw;
        layout_.clientH = ch;

        const int M = S(16);

        // 1. Top Atmospheric Header (Logo | 5 Nav Tabs | Ctrl+K | Status Pill | LAN | Lang | Topmost)
        const int hdrH = S(48);
        layout_.headerRc = { M, S(8), cw - M, S(8) + hdrH };
        layout_.logoRc   = { M, S(12), M + S(86), S(12) + S(40) };

        const int topBtnW  = S(50);
        const int langBtnW = S(34);
        const int lanBtnW  = S(50);
        const int cmdBtnW  = S(92);
        const int topBtnH  = S(30);
        const int hdrMidY  = layout_.headerRc.top + (hdrH - topBtnH) / 2;
        int rightX = cw - M;
        MoveWindow(hBtnTopmost_, rightX - topBtnW, hdrMidY, topBtnW, topBtnH, TRUE);
        rightX -= topBtnW + S(4);
        MoveWindow(hBtnLang_, rightX - langBtnW, hdrMidY, langBtnW, topBtnH, TRUE);
        rightX -= langBtnW + S(4);
        MoveWindow(hBtnLan_, rightX - lanBtnW, hdrMidY, lanBtnW, topBtnH, TRUE);
        rightX -= lanBtnW + S(4);

        const int statusW = std::clamp(cw - S(950), S(132), S(196));
        layout_.statusPill = { rightX - statusW, hdrMidY, rightX, hdrMidY + topBtnH };
        rightX = layout_.statusPill.left - S(4);

        if (hBtnCmdPalette_) {
            MoveWindow(hBtnCmdPalette_, rightX - cmdBtnW, hdrMidY, cmdBtnW, topBtnH, TRUE);
            rightX -= cmdBtnW + S(6);
        }

        // 5 Navigation Tabs centered cleanly between Logo and Ctrl+K pill
        const int navLeft = layout_.logoRc.right + S(6);
        const int navRight = rightX;
        const int navAvail = std::max(S(440), navRight - navLeft);
        const int navGap = S(4);
        const int navW = std::min(S(124), (navAvail - 4 * navGap) / 5);
        const int navTotalW = 5 * navW + 4 * navGap;
        const int navStartX = navLeft + (navAvail - navTotalW) / 2;
        const int navH = S(34);
        const int navY = layout_.headerRc.top + (hdrH - navH) / 2;
        MoveWindow(hTabCore_,    navStartX,                         navY, navW, navH, TRUE);
        MoveWindow(hTabFinley_,  navStartX + 1 * (navW + navGap),   navY, navW, navH, TRUE);
        MoveWindow(hTabItems_,   navStartX + 2 * (navW + navGap),   navY, navW, navH, TRUE);
        MoveWindow(hTabForge_,   navStartX + 3 * (navW + navGap),   navY, navW, navH, TRUE);
        MoveWindow(hTabUpdates_, navStartX + 4 * (navW + navGap),   navY, navW, navH, TRUE);
        if (hTabShortcuts_) ShowWindow(hTabShortcuts_, SW_HIDE);

        // Official DividerWicked below header
        layout_.headerDivider = { M, layout_.headerRc.bottom + S(1), cw - M, layout_.headerRc.bottom + S(11) };

        // Always-visible MoonKnight / Venompool888 Quiet Freeware Whisper Strip
        const int bannerH = S(22);
        layout_.moonknightFreewareBannerRc = { M, layout_.headerDivider.bottom + S(3), cw - M, layout_.headerDivider.bottom + S(3) + bannerH };

        // Bottom Toast Bar with right-side persistent author stamp
        const int toastH = S(26);
        layout_.toastBar = { M, ch - S(10) - toastH, cw - M, ch - S(10) };
        const int stampW = std::min<int>(S(336), (cw - 2 * M) * 38 / 100);
        layout_.venompoolStampRc = { layout_.toastBar.right - stampW - S(8), layout_.toastBar.top, layout_.toastBar.right - S(8), layout_.toastBar.bottom };

        const int contentTop = layout_.moonknightFreewareBannerRc.bottom + S(8);
#ifdef NRFW_COOP_SYNC_PROTO
        const int protoBarH = S(26);
        const int protoBarY = layout_.toastBar.top - S(6) - protoBarH;
        const int pingBtnW = S(136);
        if (hBtnCoopSyncPing_) {
            MoveWindow(hBtnCoopSyncPing_, M, protoBarY, pingBtnW, protoBarH, TRUE);
        }
        if (hLblCoopSync_) {
            MoveWindow(hLblCoopSync_, M + pingBtnW + S(10), protoBarY, std::max(S(120), cw - 2 * M - pingBtnW - S(10)), protoBarH, TRUE);
        }
        const int contentBottom = protoBarY - S(8);
#else
        const int contentBottom = layout_.toastBar.top - S(10);
#endif
        const int contentH = std::max(S(440), contentBottom - contentTop);
        const int totalW = cw - 2 * M;
        layout_.forgeHostRc = { M, contentTop, cw - M, contentBottom };
        if (activeTab_ == ActiveTab::Forge) forge_.Layout();

        // ==================== TAB 0: CORE & CLASSES (2 COLUMNS) ====================
        {
            const int colGap = S(14);
            const int leftW = (totalW - colGap) * 44 / 100;
            const int rightW = totalW - colGap - leftW;
            const int lx = M;
            const int rx = M + leftW + colGap;

            int ly = contentTop;
            const int fullHeight = S(96) + S(44) + S(190) + S(104) + 4 * S(7) + S(170);
            const bool compactH = (contentH < fullHeight);
            const int vGap = compactH ? S(5) : S(7);
            const int vitalsH = compactH ? S(94) : S(104);
            layout_.vitalsCard = { lx, ly, lx + leftW, ly + vitalsH };
            {
                const int padX = S(14);
                const int lblW = S(88);
                const int valW = S(104);
                const int barX = lx + padX + lblW;
                const int barR = lx + leftW - padX - valW - S(6);
                const int barH = compactH ? S(11) : S(12);
                // The shared card header's divider ends at S(36), even in compact mode.
                const int r0 = ly + S(40);
                const int step = compactH ? S(17) : S(20);
                layout_.hpBarTrack      = { barX, r0 + S(1),          barR, r0 + S(1) + barH };
                layout_.staminaBarTrack = { barX, r0 + step + S(1),   barR, r0 + step + S(1) + barH };
                layout_.focusBarTrack   = { barX, r0 + 2*step + S(1), barR, r0 + 2*step + S(1) + barH };
            }
            ly += vitalsH + vGap;

            // Live Combat Telemetry Strip (Armor, Poise, Equip Load, Crit, Speed, Zone, Tick)
            const int combatH = compactH ? S(38) : S(44);
            layout_.combatStripCard = { lx, ly, lx + leftW, ly + combatH };
            ly += combatH + vGap;

            // Both pages share one area. Reserve the compact split level/core editor before sizing rows.
            const bool tightLv = contentH < S(640);
            const int levelH = tightLv ? S(124) : S(136);
            const int togglesH = contentBottom - ly - vGap - levelH;
            layout_.togglesCard = { lx, ly, lx + leftW, ly + togglesH };
            {
                const int pad = S(12), gap = S(4), tabH = S(30);
                const int tileW = leftW - pad * 2;
                const int qtrW = (tileW - 3 * gap) / 4;
                const int subX0 = lx + pad;
                const int subX1 = subX0 + qtrW + gap;
                const int subX2 = subX1 + qtrW + gap;
                const int subX3 = subX2 + qtrW + gap;
                MoveWindow(hCoreBasic_,    subX0, ly + S(8), qtrW, tabH, TRUE);
                MoveWindow(hCoreExtra_,    subX1, ly + S(8), qtrW, tabH, TRUE);
                MoveWindow(hCoreRates_,    subX2, ly + S(8), qtrW, tabH, TRUE);
                MoveWindow(hCoreLoadouts_, subX3, ly + S(8), std::max(S(40), lx + pad + tileW - subX3), tabH, TRUE);
                const int top = ly + S(44);
                const int footMargin = S(21);
                const int parryH = S(30);
                const int parryTop = ly + togglesH - footMargin - parryH;
                const int availSpan = std::max(S(1), parryTop - top - S(6));
                const int span = availSpan;
                auto arrange = [&](const auto& tiles) {
                    const int count = static_cast<int>(tiles.size());
                    for (int i = 0; i < count; ++i) {
                        const int y = top + span * i / count;
                        MoveWindow(tiles[i], lx + pad, y, tileW, top + span * (i+1) / count - S(2) - y, TRUE);
                    }
                };
                arrange(BasicTiles());
                arrange(hQol_);

                // Rates sub-page inside togglesCard (3 clean rows: Gather Drops, XP Gain, Class Insight Gain)
                // Clamped directly to availSpan so 3 * rH + 2 * rGap <= parryTop - top - S(6) even with protoBarH.
                {
                    const int rL = lx + pad;
                    const int rR = lx + leftW - pad;
                    const int rGap = (availSpan < S(156)) ? S(3) : S(5);
                    const int rH = std::min(S(78), std::max(S(1), (availSpan - 2 * rGap) / 3));
                    const int chipW = S(34);
                    const int chipGap = S(3);
                    const int chipsTotalW = 5 * chipW + 4 * chipGap;
                    const int valW = S(82);
                    const int badgeW = S(58);
                    for (int i = 0; i < 3; ++i) {
                        auto& rr = layout_.rateRows_[static_cast<size_t>(i)];
                        const int ry = top + i * (rH + rGap);
                        rr.cardRc = { rL, ry, rR, ry + rH };
                        const int inL = rL + S(8);
                        const int inR = rR - S(8);
                        const int vPad = (rH < S(48)) ? S(2) : S(4);
                        const int innerGap = (rH < S(44)) ? S(1) : S(2);
                        const int topLineY = ry + vPad;
                        const int topLineH = std::min(S(22), std::max(S(14), (rH - 2 * vPad - innerGap) / 2));
                        rr.valueRc = { inR - valW, topLineY, inR, topLineY + topLineH };
                        if (HWND edit = hRateEdits_[i]) {
                            const int editH = std::min(S(16), topLineH);
                            MoveWindow(edit, rr.valueRc.left + S(3), topLineY + (topLineH - editH) / 2,
                                       valW - S(19), editH, TRUE);
                        }
                        rr.badgeRc = { rr.valueRc.left - S(5) - badgeW, topLineY + S(1),
                                       rr.valueRc.left - S(5), topLineY + topLineH - S(1) };
                        rr.titleRc = { inL, topLineY, std::max<LONG>(inL + S(40), rr.badgeRc.left - S(5)), topLineY + topLineH };

                        const int botY = topLineY + topLineH + innerGap;
                        const int botH = std::min(S(24), std::max(S(14), ry + rH - vPad - botY));
                        const int chipsStartX = std::max(inL + S(60), inR - chipsTotalW);
                        for (int ci = 0; ci < 5; ++ci) {
                            const int cx = chipsStartX + ci * (chipW + chipGap);
                            rr.chipRcs[static_cast<size_t>(ci)] = { cx, botY, std::min<LONG>(inR, cx + chipW), botY + botH };
                        }
                        rr.sliderRc = { inL, botY, std::max<LONG>(inL + S(24), chipsStartX - S(8)), botY + botH };
                        const int trY = botY + botH / 2;
                        rr.trackRc = { rr.sliderRc.left + S(6), trY - S(3),
                                       std::max<LONG>(rr.sliderRc.left + S(12), rr.sliderRc.right - S(6)), trY + S(3) };
                    }
                }

                // Compact Loadouts sub-page inside togglesCard (shares body with Basic/Extra, zero overlap)
                const int rowL = lx + pad;
                const int rowR = lx + leftW - pad;
                const int lLblW = S(46);
                const int lGap = S(6);
                const int lRow0Y = top + S(2);
                const int lRow0H = S(24);
                const int lRefW = S(46);
                layout_.loadoutSelLabelRc = { rowL, lRow0Y, rowL + lLblW, lRow0Y + lRow0H };
                const int cbX = rowL + lLblW + S(4);
                const int cbW = std::max(S(80), rowR - lRefW - S(4) - cbX);
                MoveWindow(hComboLoadouts_, cbX, lRow0Y, cbW, S(180), TRUE);
                MoveWindow(hBtnLoadoutRefresh_, rowR - lRefW, lRow0Y, lRefW, lRow0H, TRUE);

                const int lRow1Y = lRow0Y + lRow0H + S(8);
                const int lRow1H = S(26);
                const int lSaveW = S(82);
                layout_.loadoutNameLabelRc = { rowL, lRow1Y, rowL + lLblW, lRow1Y + lRow1H };
                const int nmX = rowL + lLblW + S(4);
                const int nmW = std::max(S(80), rowR - lSaveW - lGap - nmX);
                layout_.loadoutNameFrame = { nmX, lRow1Y, nmX + nmW, lRow1Y + lRow1H };
                MoveWindow(hEditLoadoutName_, nmX + S(4), lRow1Y + S(5), std::max(S(24), nmW - S(8)), std::max(S(14), lRow1H - S(8)), TRUE);
                MoveWindow(hBtnLoadoutSave_, rowR - lSaveW, lRow1Y, lSaveW, lRow1H, TRUE);

                const int lRow2Y = lRow1Y + lRow1H + S(8);
                const int lRow2H = S(28);
                const int lDelW = S(74);
                const int lApplyW = std::max(S(100), tileW - lDelW - lGap);
                MoveWindow(hBtnLoadoutApply_, rowL, lRow2Y, lApplyW, lRow2H, TRUE);
                MoveWindow(hBtnLoadoutDel_, rowR - lDelW, lRow2Y, lDelW, lRow2H, TRUE);

                const int lSumTop = lRow2Y + lRow2H + S(8);
                const int lSumBot = std::max(lSumTop + S(48), ly + togglesH - footMargin - S(3));
                layout_.loadoutSummaryRc = { rowL, lSumTop, rowR, lSumBot };

                const int lblW = S(72);
                const int unitW = S(14);
                const int editW = S(54);
                const int editH = S(24);
                const int editPadY = S(4);
                const int editTrimH = S(7);
                const int editY = parryTop + (parryH - editH) / 2;
                const int editX = rowR - unitW - editW;
                layout_.parryRowRc    = { rowL, parryTop, rowR, parryTop + parryH };
                layout_.parryLabelRc  = { rowL, parryTop, rowL + lblW, parryTop + parryH };
                layout_.parrySliderRc = { layout_.parryLabelRc.right + S(4), parryTop, editX - S(8), parryTop + parryH };
                const int trMidY = parryTop + parryH / 2;
                layout_.parryTrackRc  = { layout_.parrySliderRc.left + S(6), trMidY - S(3), layout_.parrySliderRc.right - S(6), trMidY + S(3) };
                layout_.parryEditFrame= { editX, editY, editX + editW, editY + editH };
                layout_.parryUnitRc   = { editX + editW + S(2), parryTop, rowR, parryTop + parryH };
                MoveWindow(hEditParryMult_, editX + S(3), editY + editPadY, editW - S(6), editH - editTrimH, TRUE);
            }
            ly += togglesH + vGap;

            layout_.levelCard = { lx, ly, lx + leftW, contentBottom };
            {
                const int padX = S(12);
                const int centerGap = S(18);
                const int innerW = std::max(S(160), leftW - 2 * padX);
                const int halfW = std::max(S(70), (innerW - centerGap) / 2);
                const int leftColL = lx + padX;
                const int leftColR = leftColL + halfW;
                const int divX = leftColR + centerGap / 2;
                const int rightColL = lx + leftW - padX - halfW;
                const int rightColR = lx + leftW - padX;

                const int subY = ly + S(42);
                const int subH = tightLv ? S(14) : S(16);
                const int ctrlH = tightLv ? S(21) : S(24);
                const int rowGap = tightLv ? S(4) : S(5);
                const int editPadY = tightLv ? S(3) : S(4);
                const int editTrimH = tightLv ? S(5) : S(7);

                layout_.levelHeaderRc = { leftColL, subY, leftColR, subY + subH };
                layout_.cerimHeaderRc = { rightColL, subY, rightColR, subY + subH };

                const int r0 = subY + subH + (tightLv ? S(2) : S(3));
                const int r1 = r0 + ctrlH + rowGap;
                layout_.cerimDivider = { divX, subY, divX + 1, r1 + ctrlH };

                // Row 1 (both halves): numeric edit + Apply button
                const int r1Gap = S(6);
                const int applyW = std::clamp(halfW * 36 / 100, S(52), S(78));
                const int editW  = std::max(S(36), halfW - applyW - r1Gap);

                layout_.levelEditFrame = { leftColL, r0, leftColL + editW, r0 + ctrlH };
                MoveWindow(hEditLevel_, leftColL + S(3), r0 + editPadY, std::max(S(20), editW - S(6)), std::max(S(12), ctrlH - editTrimH), TRUE);
                MoveWindow(hBtnLevelApply_, leftColR - applyW, r0, applyW, ctrlH, TRUE);

                layout_.cerimEditFrame = { rightColL, r0, rightColL + editW, r0 + ctrlH };
                MoveWindow(hEditCerimCore_, rightColL + S(3), r0 + editPadY, std::max(S(20), editW - S(6)), std::max(S(12), ctrlH - editTrimH), TRUE);
                MoveWindow(hBtnCerimApply_, rightColR - applyW, r0, applyW, ctrlH, TRUE);

                // Row 2 left: -1, +1, +5, 60
                const int qGap = S(4);
                const int qW = std::max(S(18), (halfW - 3 * qGap) / 4);
                int qx = leftColL;
                MoveWindow(hBtnLevelDec1_, qx, r1, qW, ctrlH, TRUE); qx += qW + qGap;
                MoveWindow(hBtnLevelInc1_, qx, r1, qW, ctrlH, TRUE); qx += qW + qGap;
                MoveWindow(hBtnLevelInc5_, qx, r1, qW, ctrlH, TRUE); qx += qW + qGap;
                MoveWindow(hBtnLevelMax_,  qx, r1, std::max(S(18), leftColR - qx), ctrlH, TRUE);

                // Row 2 right: -1, +1, +5, +10, All
                const int cGap = S(3);
                const int unlockW = std::clamp(halfW * 26 / 100, S(44), S(62));
                const int cqW = std::max(S(18), (halfW - unlockW - 4 * cGap) / 4);
                qx = rightColL;
                MoveWindow(hBtnCerimDec1_,      qx, r1, cqW, ctrlH, TRUE); qx += cqW + cGap;
                MoveWindow(hBtnCerimInc1_,      qx, r1, cqW, ctrlH, TRUE); qx += cqW + cGap;
                MoveWindow(hBtnCerimInc5_,      qx, r1, cqW, ctrlH, TRUE); qx += cqW + cGap;
                MoveWindow(hBtnCerimInc10_,     qx, r1, cqW, ctrlH, TRUE); qx += cqW + cGap;
                MoveWindow(hBtnCerimUnlockAll_, qx, r1, std::max(S(24), rightColR - qx), ctrlH, TRUE);

                // Mathematically guaranteed NEVER to overlap r1
                const int noteH = tightLv ? S(13) : S(15);
                const int noteBotPad = tightLv ? S(2) : S(3);
                const int minNoteTop = r1 + ctrlH + S(2);
                const int desiredNoteTop = static_cast<int>(layout_.levelCard.bottom) - noteBotPad - noteH;
                const int noteTop = std::max(minNoteTop, desiredNoteTop);
                layout_.levelNoteRc = { leftColL, noteTop, rightColR, noteTop + noteH };
            }

            // Right column: Full-height 24-Class Insights Card
            layout_.insightsCard = { rx, contentTop, rx + rightW, contentBottom };
            {
                const int padX = S(14);
                const int innerL = rx + padX;
                const int innerR = rx + rightW - padX;
                const int innerW = innerR - innerL;

                layout_.activeBanner = { innerL, contentTop + S(40), innerR, contentTop + S(98) };
                const int abBtnH = S(26);
                const int abBtnY = layout_.activeBanner.top + (S(58) - abBtnH) / 2;
                const int wMax   = S(40);
                const int wAdd10 = S(54);
                const int wAdd1  = S(48);
                const int wSet   = S(40);
                const int wEdit  = S(52);
                const int gap    = S(5);
                // The painted arrow stretches with the banner width.
                int arx = innerR - std::max(S(28), innerW / 20);
                MoveWindow(hBtnActiveMax_,    arx - wMax,   abBtnY, wMax,   abBtnH, TRUE); arx -= wMax + gap;
                MoveWindow(hBtnActiveAdd10k_, arx - wAdd10, abBtnY, wAdd10, abBtnH, TRUE); arx -= wAdd10 + gap;
                MoveWindow(hBtnActiveAdd1k_,  arx - wAdd1,  abBtnY, wAdd1,  abBtnH, TRUE); arx -= wAdd1 + gap;
                MoveWindow(hBtnActiveSet_,    arx - wSet,   abBtnY, wSet,   abBtnH, TRUE); arx -= wSet + gap;
                layout_.activeEditFrame = { arx - wEdit, abBtnY, arx, abBtnY + abBtnH };
                MoveWindow(hEditActiveInsight_, layout_.activeEditFrame.left + S(3), abBtnY + S(5), wEdit - S(6), abBtnH - S(8), TRUE);

                const int rowH = S(26);
                const int batchY = contentBottom - S(10) - rowH;
                const int selY = batchY - S(7) - rowH;
                const int halfGap = S(10);
                const int halfW = (innerW - halfGap) / 2;
                MoveWindow(hBtnAllAdd10k_, innerL, batchY, halfW, rowH, TRUE);
                MoveWindow(hBtnUnlockAll_, innerL + halfW + halfGap, batchY, innerW - halfW - halfGap, rowH, TRUE);

                int sx = innerL + S(60);
                const int clsEditW = S(60);
                layout_.classEditFrame = { sx, selY, sx + clsEditW, selY + rowH };
                MoveWindow(hEditClassInsight_, sx + S(3), selY + S(5), clsEditW - S(6), rowH - S(8), TRUE);
                sx += clsEditW + S(6);

                const int wClsSet = S(66);
                MoveWindow(hBtnClassSet_, sx, selY, wClsSet, rowH, TRUE); sx += wClsSet + S(4);
                const int wCls1k = S(48);
                MoveWindow(hBtnClassAdd1k_, sx, selY, wCls1k, rowH, TRUE); sx += wCls1k + S(4);
                const int wCls10k = S(54);
                MoveWindow(hBtnClassAdd10k_, sx, selY, wCls10k, rowH, TRUE); sx += wCls10k + S(4);
                const int wClsMax = S(40);
                MoveWindow(hBtnClassMax_, sx, selY, wClsMax, rowH, TRUE);
                const int wLoc = S(62);
                MoveWindow(hBtnSelectActive_, innerR - wLoc, selY, wLoc, rowH, TRUE);

                LayoutClassTiles({ innerL, layout_.activeBanner.bottom, innerR, selY });
            }
        }

        // ==================== TAB 1: PROTOTYPE B — COMPACT BAG TRAY + WIDE 2-COL SPAWNER ====================
        {
            const int colGap = S(12);
            const int leftW = std::max(S(340), (totalW - colGap) * 40 / 100);
            const int rightW = totalW - colGap - leftW;
            const int lx = M;
            const int rx = M + leftW + colGap;
            const int rowH = S(26);

            // Left Panel (40%): Compact Bag Tray
            layout_.invPanel = { lx, contentTop, lx + leftW, contentBottom };
            {
                const int padX = S(10);
                const int inL = lx + padX;
                const int inR = lx + leftW - padX;
                const int inW = inR - inL;
                const int r0 = contentTop + S(10);

                // Row 0: Gold / Silver / Copper + compact quick buttons
                const int wAdd100 = S(50);
                const int wAdd10  = S(44);
                const int wSetM   = S(34);
                int mrx = inR;
                MoveWindow(hBtnGoldAdd100G_, mrx - wAdd100, r0, wAdd100, rowH, TRUE); mrx -= wAdd100 + S(3);
                MoveWindow(hBtnGoldAdd10G_,  mrx - wAdd10,  r0, wAdd10,  rowH, TRUE); mrx -= wAdd10 + S(3);
                MoveWindow(hBtnGoldSet_,     mrx - wSetM,   r0, wSetM,   rowH, TRUE); mrx -= wSetM + S(6);

                const int icoSz = S(18);
                layout_.goldIconRc = { inL, r0 + S(4), inL + icoSz, r0 + S(4) + icoSz };
                int cx = layout_.goldIconRc.right + S(3);
                const int availCoinW = std::max<int>(S(110), mrx - cx);
                const int wSC = std::max(S(24), std::min(S(28), (availCoinW - 2 * (icoSz + S(10))) / 3));
                const int wG  = std::max(S(38), availCoinW - 2 * (icoSz + S(6) + wSC) - S(4));
                layout_.goldEditFrame = { cx, r0, cx + wG, r0 + rowH };
                MoveWindow(hEditGold_, cx + S(2), r0 + S(5), wG - S(4), rowH - S(8), TRUE);
                cx += wG + S(4);

                layout_.silverIconRc = { cx, r0 + S(4), cx + icoSz, r0 + S(4) + icoSz };
                cx = layout_.silverIconRc.right + S(2);
                layout_.silverEditFrame = { cx, r0, cx + wSC, r0 + rowH };
                MoveWindow(hEditSilver_, cx + S(2), r0 + S(5), wSC - S(4), rowH - S(8), TRUE);
                cx += wSC + S(4);

                layout_.copperIconRc = { cx, r0 + S(4), cx + icoSz, r0 + S(4) + icoSz };
                cx = layout_.copperIconRc.right + S(2);
                layout_.copperEditFrame = { cx, r0, cx + wSC, r0 + rowH };
                MoveWindow(hEditCopper_, cx + S(2), r0 + S(5), wSC - S(4), rowH - S(8), TRUE);

                // Row 1: Crucible Currency + Bag Search + Refresh
                const int r1 = r0 + rowH + S(6);
                cx = inL;
                layout_.crucibleIconRc = { cx, r1 + S(4), cx + icoSz, r1 + S(4) + icoSz };
                cx = layout_.crucibleIconRc.right + S(3);
                const int wCruc = S(56);
                layout_.crucibleEditFrame = { cx, r1, cx + wCruc, r1 + rowH };
                MoveWindow(hEditCrucible_, cx + S(2), r1 + S(5), wCruc - S(4), rowH - S(8), TRUE);
                cx += wCruc + S(3);
                const int wSetTiny = S(26);
                MoveWindow(hBtnCrucibleSet_, cx, r1, wSetTiny, rowH, TRUE);
                cx += wSetTiny + S(8);

                const int wRef = S(42);
                MoveWindow(hBtnBagRefresh_, inR - wRef, r1, wRef, rowH, TRUE);
                layout_.bagSearchIconRc = { cx, r1 + S(5), cx + S(16), r1 + S(21) };
                layout_.bagSearchFrame  = { cx + S(18), r1, std::max<LONG>(cx + S(56), inR - wRef - S(5)), r1 + rowH };
                MoveWindow(hEditBagSearch_,
                           layout_.bagSearchFrame.left + S(3), r1 + S(5),
                           std::max<int>(S(20), static_cast<int>(layout_.bagSearchFrame.right - layout_.bagSearchFrame.left) - S(6)), rowH - S(8), TRUE);

                // 6-Category Icon Bar
                const int catY = r1 + rowH + S(8);
                const int catH = S(50);
                const int catGap = S(3);
                const int catW = (inW - 5 * catGap) / 6;
                for (size_t i = 0; i < hBagCatBtns_.size(); ++i) {
                    MoveWindow(hBagCatBtns_[i], inL + static_cast<int>(i) * (catW + catGap), catY, catW, catH, TRUE);
                }

                layout_.invCatDivider = { inL, catY + catH + S(2), inR, catY + catH + S(8) };

                // Two-Button Footer: Repair All | Unlock Recipes (x/y)
                const int footerH = S(30);
                const int footerTop = contentBottom - S(10) - footerH;
                const int fGap = S(6);
                const int wRepairAll = (inW - fGap) * 44 / 100;
                const int wUnlockRec = (inW - fGap) - wRepairAll;
                MoveWindow(hBtnItemRepair_,    inL, footerTop, wRepairAll, footerH, TRUE);
                MoveWindow(hBtnUnlockRecipes_, inL + wRepairAll + fGap, footerTop, wUnlockRec, footerH, TRUE);
                layout_.scribeBar = {};
                layout_.scribeTextRc = {};

                layout_.invGridFrame = { inL, layout_.invCatDivider.bottom + S(4), inR, footerTop - S(6) };
                MoveWindow(hInvGrid_,
                           layout_.invGridFrame.left + 1, layout_.invGridFrame.top + 1,
                           (layout_.invGridFrame.right - layout_.invGridFrame.left) - 2,
                           (layout_.invGridFrame.bottom - layout_.invGridFrame.top) - 2, TRUE);
                UpdateGridScrollInfo();
            }

            // Right Panel (60%): Wide 2-Column Item Spawner Workbench
            {
                const int padX = S(12);
                const int inL = rx + padX;
                const int inR = rx + rightW - padX;
                const int inW = inR - inL;

                layout_.heroCard = {};
                layout_.presetBarRc = {};
                layout_.rightDetailCard = { rx, contentTop, rx + rightW, contentBottom };

                // Header band with inline class/weapon filter (#35) + search box on right
                const int hdrY = contentTop + S(9);
                const int searchW = std::min(S(216), std::max(S(145), inW * 35 / 100));
                const int clsFilterW = std::min(S(110), std::max(S(84), inW * 18 / 100));
                layout_.catSearchFrame = { inR - searchW, hdrY, inR, hdrY + rowH };
                MoveWindow(hEditCatalogSearch_,
                           layout_.catSearchFrame.left + S(6), hdrY + S(5),
                           searchW - S(12), rowH - S(8), TRUE);
                if (hBtnCatalogClassFilter_) {
                    MoveWindow(hBtnCatalogClassFilter_,
                               layout_.catSearchFrame.left - S(6) - clsFilterW, hdrY + S(1),
                               clsFilterW, rowH - S(2), TRUE);
                }

                // 9 Horizontal Category Filter Pills
                const int pillY = contentTop + S(43);
                const int pillH = S(24);
                const int pGap = S(4);
                const int pAvail = std::max(S(200), inW - (kCatalogCatPillCount - 1) * pGap);
                // Weighted widths so "符文/宝石" / "Runes/Gems" never clips
                static constexpr int kWeights[kCatalogCatPillCount] = { 10, 10, 10, 10, 16, 10, 10, 10, 10 };
                int totalWeight = 0;
                for (int i = 0; i < kCatalogCatPillCount; ++i) totalWeight += kWeights[i];
                int px = inL;
                for (int i = 0; i < kCatalogCatPillCount; ++i) {
                    const int pw = (i == kCatalogCatPillCount - 1)
                        ? std::max(S(28), inR - px)
                        : std::max(S(28), pAvail * kWeights[i] / totalWeight);
                    layout_.catalogPillRects_[static_cast<size_t>(i)] = { px, pillY, px + pw, pillY + pillH };
                    px += pw + pGap;
                }

                // Bottom Unified Selected-Slot + Spawn/Replace Action Bar
                const int barH = S(36);
                const int barTop = contentBottom - S(10) - barH;
                layout_.selectedSlotBarRc = { inL, barTop, inR, barTop + barH };
                const int bBtnH = S(26);
                const int bBtnY = barTop + (barH - bBtnH) / 2;
                const int wGiveBtn = S(96);
                const int wTransBtn = S(76);
                int brx = inR - S(8);
                MoveWindow(hBtnGiveItem_, brx - wGiveBtn, bBtnY, wGiveBtn, bBtnH, TRUE); brx -= wGiveBtn + S(6);
                MoveWindow(hBtnTransformItem_, brx - wTransBtn, bBtnY, wTransBtn, bBtnH, TRUE); brx -= wTransBtn + S(10);

                // Context controls positioned cleanly left of Replace button
                const int ctxH = S(24);
                const int ctxY = barTop + (barH - ctxH) / 2;
                const int wForgeCtx = S(84);
                MoveWindow(hBtnOpenForge_, brx - wForgeCtx, ctxY, wForgeCtx, ctxH, TRUE);

                const int wQtyApply = S(54);
                const int wQtyEdit = S(46);
                MoveWindow(hBtnItemStatsApply_, brx - wQtyApply, ctxY, wQtyApply, ctxH, TRUE);
                const int qx = brx - wQtyApply - S(4) - wQtyEdit;
                layout_.itemCountFrame = { qx, ctxY, qx + wQtyEdit, ctxY + ctxH };
                MoveWindow(hEditItemCount_, qx + S(3), ctxY + S(4), wQtyEdit - S(6), ctxH - S(7), TRUE);

                const int ctxLeft = std::min(brx - wForgeCtx, qx);
                const int icSz = S(22);
                layout_.selectedSlotIconRc = { inL + S(8), barTop + (barH - icSz) / 2, inL + S(8) + icSz, barTop + (barH + icSz) / 2 };
                layout_.selectedSlotLabelRc = { layout_.selectedSlotIconRc.right + S(8), barTop, std::max<LONG>(layout_.selectedSlotIconRc.right + S(40), ctxLeft - S(8)), barTop + barH };

                // Spawn Options Row (Qty / Lv / Rarity + status hint)
                const int rGive = barTop - S(6) - rowH;
                int gx = inL + S(34);
                const int wCnt = S(40);
                layout_.giveCountFrame = { gx, rGive, gx + wCnt, rGive + rowH };
                MoveWindow(hEditGiveCount_, gx + S(2), rGive + S(5), wCnt - S(4), rowH - S(8), TRUE);
                gx += wCnt + S(36);

                const int wLv = S(34);
                layout_.giveLevelFrame = { gx, rGive, gx + wLv, rGive + rowH };
                MoveWindow(hEditGiveLevel_, gx + S(2), rGive + S(5), wLv - S(4), rowH - S(8), TRUE);
                gx += wLv + S(36);

                const int wGiveRar = S(86);
                MoveWindow(hComboGiveRarity_, gx, rGive, wGiveRar, S(140), TRUE);
                gx += wGiveRar + S(8);
                layout_.transformInfoRc = { gx, rGive, inR, rGive + rowH };

                // Favorite Items Quick-Spawn Strip above options row
                const int favH = S(26);
                const int favY = rGive - S(6) - favH;
                layout_.favBarRc = { inL, favY, inR, favY + favH };
                const int starBtnW = S(24);
                layout_.favStarRc = { inR - starBtnW, favY + S(1), inR, favY + favH - S(1) };
                const int chipsL = inL + S(48);
                const int chipsAvail = std::max<int>(S(100), static_cast<int>(layout_.favStarRc.left) - S(4) - chipsL);
                const int fGap = S(4);
                const int fChipW = (chipsAvail - 3 * fGap) / 4;
                for (int i = 0; i < 4; ++i) {
                    layout_.favChipRects[static_cast<size_t>(i)] = {
                        chipsL + i * (fChipW + fGap), favY + S(1),
                        chipsL + i * (fChipW + fGap) + fChipW, favY + favH - S(1)
                    };
                }

                // 2-Column Virtual Card Grid
                layout_.catListFrame = { inL, pillY + pillH + S(8), inR, std::max<LONG>(pillY + pillH + S(80), favY - S(6)) };
                MoveWindow(hListCatalogItems_,
                           layout_.catListFrame.left + 1, layout_.catListFrame.top + 1,
                           (layout_.catListFrame.right - layout_.catListFrame.left) - 2,
                           (layout_.catListFrame.bottom - layout_.catListFrame.top) - 2, TRUE);
                SyncSelectedSlotBarControls();
            }
        }

        // ==================== TAB 1: MERGED WORLD & NAVIGATION (SCHEME A) ====================
        layout_.finleyAreaRc = { M, contentTop, cw - M, contentBottom };
        finleyWorldView_.SetBounds(layout_.finleyAreaRc);
        {
            const int subTabH = S(32);
            const int leftTopOff = subTabH + S(8);
            RECT leftBodyRc{}, rightRc{}, stripRc{};
            finleyWorldView_.GetMainRegionRects(dpi_, leftTopOff, leftBodyRc, rightRc, stripRc);

            // Top-left sub-tab switcher: 芬利商人 | 附近捷径
            const int swGap = S(6);
            const int swW = (leftBodyRc.right - leftBodyRc.left - swGap) / 2;
            MoveWindow(hMapFinley_,    leftBodyRc.left,            contentTop, swW, subTabH, TRUE);
            MoveWindow(hMapShortcuts_, leftBodyRc.left + swW + swGap, contentTop, (leftBodyRc.right - leftBodyRc.left) - swW - swGap, subTabH, TRUE);

            // Right panel when in Shortcuts sub-tab: pure large Shortcut Radar
            layout_.radarCardRc = rightRc;
            radarWidget_.SetBounds(layout_.radarCardRc);
            layout_.finderRc = {};

            // Put "立即扫描" cleanly in the top-right header of the radar card
            const int wRef = S(68);
            MoveWindow(hBtnScRefresh_, rightRc.right - S(10) - wRef, rightRc.top + S(6), wRef, S(22), TRUE);

            // Compact left-column shortcut cards inside leftBodyRc
            const int scL = leftBodyRc.left;
            const int scR = leftBodyRc.right;
            const int padX = S(12);
            const int inL = scL + padX;
            const int inR = scR - padX;
            const int inW = std::max(S(160), inR - inL);
            const int rowH = S(26);

            const int filterH = S(116);
            layout_.shortcutFilterCard = { scL, leftBodyRc.top, scR, leftBodyRc.top + filterH };
            {
                const int r0 = leftBodyRc.top + S(28);
                const int halfGap = S(6);
                const int halfW = (inW - halfGap) / 2;
                MoveWindow(hBtnScCoreOnly_,   inL,                   r0, halfW, rowH, TRUE);
                MoveWindow(hBtnScClosedOnly_, inL + halfW + halfGap, r0, inW - halfW - halfGap, rowH, TRUE);

                const int r1 = r0 + rowH + S(6);
                const int typeW = (inW - halfGap) * 52 / 100;
                MoveWindow(hComboScType_,   inL,                   r1, typeW, S(200), TRUE);
                MoveWindow(hComboScRadius_, inL + typeW + halfGap, r1, inW - typeW - halfGap, S(200), TRUE);

                const int r2 = r1 + rowH + S(6);
                layout_.scSearchIconRc = { inL + S(2), r2 + S(5), inL + S(18), r2 + S(21) };
                layout_.scCountRc = {};
                layout_.scSearchFrame = { inL + S(22), r2, inR, r2 + rowH };
                MoveWindow(hEditScSearch_,
                           layout_.scSearchFrame.left + S(4), r2 + S(5),
                           std::max<int>(S(80), (layout_.scSearchFrame.right - layout_.scSearchFrame.left) - S(8)),
                           rowH - S(8), TRUE);
            }

            const int actionH = S(82);
            layout_.shortcutActionCard = { scL, leftBodyRc.bottom - actionH, scR, leftBodyRc.bottom };
            {
                const int halfGap = S(6);
                const int halfW = (inW - halfGap) / 2;
                const int topBtnY = layout_.shortcutActionCard.top + S(12);
                const int botBtnY = topBtnY + S(30) + S(6);
                MoveWindow(hBtnScTrigger_,        inL,                   topBtnY, halfW, S(30), TRUE);
                MoveWindow(hBtnScClose_,          inL + halfW + halfGap, topBtnY, inW - halfW - halfGap, S(30), TRUE);
                MoveWindow(hBtnScTriggerNearest_, inL,                   botBtnY, inW, S(26), TRUE);
            }

            const int listTop = layout_.shortcutFilterCard.bottom + S(8);
            const int listBot = layout_.shortcutActionCard.top - S(8);
            layout_.shortcutListCard = { scL, listTop, scR, std::max<LONG>(listTop + S(80), listBot) };
            {
                layout_.shortcutColHeader = { inL, listTop + S(32), inR, listTop + S(48) };
                layout_.shortcutListFrame = { inL, layout_.shortcutColHeader.bottom + S(2), inR, layout_.shortcutListCard.bottom - S(8) };
                MoveWindow(hListShortcuts_,
                           layout_.shortcutListFrame.left + 1, layout_.shortcutListFrame.top + 1,
                           std::max<int>(S(80), (layout_.shortcutListFrame.right - layout_.shortcutListFrame.left) - 2),
                           std::max<int>(S(40), (layout_.shortcutListFrame.bottom - layout_.shortcutListFrame.top) - 2), TRUE);
            }
        }

        // ==================== TAB 3: UPDATES (SCHEME B: TOP BAR + 68/32 SPLIT) ====================
        {
            const int topBarH = S(46);
            const int bodyTop = contentTop + topBarH + S(10);
            const int bodyH   = std::max(S(240), contentBottom - bodyTop);
            const int gapCol  = S(16);
            const int railW   = std::clamp((totalW * 31) / 100, S(248), S(316));
            const int leftW   = std::max(S(320), totalW - railW - gapCol);
            const int padX    = S(18);
            const int gapRow  = S(14);
            const int topH    = (bodyH - gapRow) / 2;

            layout_.updTopBarRc = { M, contentTop, cw - M, contentTop + topBarH };
            {
                const int btnH = S(28);
                const int btnY = contentTop + (topBarH - btnH) / 2;
                const int wRef = S(86);
                const int wAuto = S(54);
                const int wGh   = S(82);
                const int wQk   = S(82);
                const int segW  = wAuto + wGh + wQk + S(8);
                MoveWindow(hBtnCheckTrainer_, cw - M - wRef, btnY, wRef, btnH, TRUE);
                const int segR = cw - M - wRef - S(10);
                const int segL = segR - segW;
                layout_.updSegFrameRc = { segL, btnY - S(2), segR, btnY + btnH + S(2) };
                MoveWindow(hBtnUpdSrcAuto_,   segL + S(2), btnY, wAuto, btnH, TRUE);
                MoveWindow(hBtnUpdSrcGitHub_, segL + S(4) + wAuto, btnY, wGh, btnH, TRUE);
                MoveWindow(hBtnUpdSrcQuark_,  segL + S(6) + wAuto + wGh, btnY, wQk, btnH, TRUE);
            }

            // Left Primary Stage: Trainer card (top) + ZH Patch card (bottom)
            layout_.trainerUpdCard = { M, bodyTop, M + leftW, bodyTop + topH };
            layout_.trainerProgTrack = { M + padX, layout_.trainerUpdCard.bottom - S(58), M + leftW - padX, layout_.trainerUpdCard.bottom - S(52) };
            layout_.trainerChangelogBox = { M + padX, bodyTop + S(64), M + leftW - S(156), layout_.trainerUpdCard.bottom - S(62) };

            layout_.zhUpdCard = { M, bodyTop + topH + gapRow, M + leftW, contentBottom };
            layout_.zhProgTrack = { M + padX, layout_.zhUpdCard.bottom - S(58), M + leftW - padX, layout_.zhUpdCard.bottom - S(52) };
            layout_.zhChangelogBox = { M + padX, layout_.zhUpdCard.top + S(64), M + leftW - S(156), layout_.zhUpdCard.bottom - S(62) };

            if (hBtnCheckZh_) ShowWindow(hBtnCheckZh_, SW_HIDE);
            LayoutUpdaterActionButtons();

            // Right Quiet Utility Rail
            const int rx = M + leftW + gapCol;
            layout_.configCard = { rx, bodyTop, cw - M, contentBottom };
            {
                const int rPad = S(16);
                const int inL = rx + rPad;
                const int inR = cw - M - rPad;
                const int innerW = std::max(S(120), inR - inL);
                const int halfB = (innerW - S(8)) / 2;
                const int editH = S(28);
                const int btnH = S(28);
                const int titleH = S(20);
                const int hintH = S(32);
                const int secGap = S(16);
                int y = bodyTop + S(16);

                // Section 1: Game Folder
                layout_.configDirTitleRc = { inL, y, inR, y + titleH };
                y += titleH + S(6);
                layout_.gameDirEditFrame = { inL, y, inR, y + editH };
                MoveWindow(hEditGameDir_, inL + S(6), y + S(6), innerW - S(12), editH - S(10), TRUE);
                y += editH + S(8);
                MoveWindow(hBtnSaveGameDir_,  inL, y, halfB, btnH, TRUE);
                MoveWindow(hBtnRefreshLocal_, inL + halfB + S(8), y, innerW - halfB - S(8), btnH, TRUE);
                y += btnH + secGap;

                // Section 2: LAN & Companion
                layout_.configSep1Y = y;
                y += S(14);
                layout_.configLanTitleRc = { inL, y, inR, y + titleH };
                y += titleH + S(4);
                layout_.configLanHintRc = { inL, y, inR, y + hintH };
                y += hintH + S(6);
                MoveWindow(hBtnOpenWebStudio_, inL, y, halfB, btnH, TRUE);
                MoveWindow(hBtnOpenLan_,       inL + halfB + S(8), y, innerW - halfB - S(8), btnH, TRUE);
                y += btnH + secGap;

                // Section 3: Diagnostics & Elevation
                layout_.configSep2Y = y;
                y += S(14);
                layout_.configDiagTitleRc = { inL, y, inR, y + titleH };
                y += titleH + S(4);
                layout_.configDiagHintRc = { inL, y, inR, y + hintH };
                y += hintH + S(6);
                const int gap = S(6);
                const int thirdW = (innerW - 2 * gap) / 3;
                MoveWindow(hBtnCopyDiag_,     inL, y, thirdW, btnH, TRUE);
                MoveWindow(hBtnExportLog_,    inL + thirdW + gap, y, thirdW, btnH, TRUE);
                MoveWindow(hBtnRestartAdmin_, inL + 2 * (thirdW + gap), y, innerW - 2 * (thirdW + gap), btnH, TRUE);
                y += btnH + secGap;

                // Section 4: MoonKnight Attribution
                layout_.configSep3Y = y;
                y += S(14);
                layout_.configCopyrightRc = { inL, y, inR, std::max<LONG>(y + S(32), contentBottom - S(14)) };
                layout_.configLinksRight = inR;
            }
        }

        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void LayoutUpdaterActionButtons() {
        const int padX = S(18);
        const int primaryW = S(128);
        const int primaryH = S(32);
        const int secW = S(116);
        const int secH = S(26);

        if (layout_.trainerUpdCard.right > layout_.trainerUpdCard.left + 2 * padX) {
            const RECT& tc = layout_.trainerUpdCard;
            MoveWindow(hBtnApplyTrainer_, tc.right - padX - primaryW, tc.top + S(18), primaryW, primaryH, TRUE);
            MoveWindow(hBtnLinkTrainer_,  tc.right - padX - secW, tc.bottom - S(10) - secH, secW, secH, TRUE);
            MoveWindow(hBtnQQDownload_, tc.right - padX - secW - S(102), tc.bottom - S(10) - secH, S(96), secH, TRUE);
        }
        if (layout_.zhUpdCard.right > layout_.zhUpdCard.left + 2 * padX) {
            const RECT& zc = layout_.zhUpdCard;
            MoveWindow(hBtnApplyZh_,     zc.right - padX - primaryW, zc.top + S(18), primaryW, primaryH, TRUE);
            MoveWindow(hBtnZhHotReload_, zc.right - padX - primaryW, zc.top + S(18) + primaryH + S(6), primaryW, secH, TRUE);
            MoveWindow(hBtnLinkZh_,      zc.right - padX - secW, zc.bottom - S(10) - secH, secW, secH, TRUE);
        }
        if (hBtnCheckZh_) ShowWindow(hBtnCheckZh_, SW_HIDE);
    }

    void SetToast(const std::wstring& msg, bool success) {
        toastMessage_ = CurrentTimePrefix() + msg;
        toastSuccess_ = success;
        moonknightEngine_.AppendDiagnosticLog("UI", success ? "INFO" : "WARN", msg);
        InvalidateRect(hwnd_, &layout_.toastBar, FALSE);
    }

    // ==================== BAG / CATALOG / AFFIX DATA HELPERS ====================

    const nrfw::BagItemSnapshot* GetSelectedBagItem() const noexcept {
        if (!selectedBagRef_.Valid()) return nullptr;
        return snapshot_.FindBagItem(selectedBagRef_);
    }

    const nrfw::CatalogItem* GetSelectedCatalogItem() const noexcept {
        if (selectedCatalogIdx_ < 0 || static_cast<size_t>(selectedCatalogIdx_) >= filteredCatalogItems_.size()) return nullptr;
        size_t total = 0;
        const auto* items = nrfw::GetCatalogItems(total);
        size_t idx = filteredCatalogItems_[static_cast<size_t>(selectedCatalogIdx_)];
        return (items && idx < total) ? &items[idx] : nullptr;
    }

    void SyncSelectedSlotBarControls() {
        const bool onItems = (activeTab_ == ActiveTab::Items);
        const auto* bagItem = onItems ? GetSelectedBagItem() : nullptr;
        const bool hasSel = (bagItem != nullptr);
        const bool isStackable = hasSel && IsBagItemStackable(*bagItem);
        const bool showQty = onItems && hasSel && isStackable;
        const auto* gear = hasSel ? nrfw::FindCatalogItemByGuid(bagItem->itemGuid) : nullptr;
        const bool showForge = gear && nrfw::QueryItemCapabilities(gear->guid, gear->cat).isEnchantable;
        if (hEditItemCount_) ShowWindow(hEditItemCount_, showQty ? SW_SHOW : SW_HIDE);
        if (hBtnItemStatsApply_) ShowWindow(hBtnItemStatsApply_, showQty ? SW_SHOW : SW_HIDE);
        if (hBtnOpenForge_) ShowWindow(hBtnOpenForge_, showForge ? SW_SHOW : SW_HIDE);
        if (hBtnItemRepair_) {
            EnableWindow(hBtnItemRepair_, (snapshot_.inWorld && snapshot_.writeAllowed) ? TRUE : FALSE);
        }
    }

    void OpenSelectedItemInForge() {
        if (const auto* b = GetSelectedBagItem()) SwitchTab(ActiveTab::Forge, b->itemRef);
    }

    const nrfw::CatalogAffix* GetSelectedCatalogAffix() const noexcept {
        LRESULT sel = SendMessageW(hListCatalogAffixes_, LB_GETCURSEL, 0, 0);
        if (sel < 0 || static_cast<size_t>(sel) >= filteredCatalogAffixes_.size()) return nullptr;
        size_t total = 0;
        const auto* affixes = nrfw::GetCatalogAffixes(total);
        size_t idx = filteredCatalogAffixes_[static_cast<size_t>(sel)];
        return (affixes && idx < total) ? &affixes[idx] : nullptr;
    }

    void SyncPotSocketsComboForItem(const nrfw::BagItemSnapshot* bagItem,
                                    const nrfw::ItemCapabilities& caps,
                                    bool preserveFocus) {
        if (!hComboPotSockets_) return;
        const bool isFocused = preserveFocus &&
            (GetFocus() == hComboPotSockets_ || SendMessageW(hComboPotSockets_, CB_GETDROPPEDSTATE, 0, 0) != FALSE);
        // Mode: 0=none, 1=White Potential(1..4), 2=Enchanted Potential(0..3), 3=Unique/Legacy Extra(0..3)
        int mode = 0;
        if (bagItem && caps.canHaveSockets) {
            if (caps.usesPotential) {
                mode = (bagItem->rarity == 0) ? 1 : 2;
            } else {
                mode = 3;
            }
        }
        if (mode != potSocketsComboMode_) {
            SendMessageW(hComboPotSockets_, CB_RESETCONTENT, 0, 0);
            if (mode == 1) {
                for (int s = 1; s <= nrfw::kMaxPotentialGemSlots; ++s) {
                    SendMessageW(hComboPotSockets_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(std::to_wstring(s).c_str()));
                }
            } else if (mode == 2 || mode == 3) {
                for (int s = 0; s <= nrfw::kMaxExtraGemSlots; ++s) {
                    std::wstring lbl = (mode == 3) ? (L"+" + std::to_wstring(s)) : std::to_wstring(s);
                    SendMessageW(hComboPotSockets_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(lbl.c_str()));
                }
            } else {
                SendMessageW(hComboPotSockets_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"—"));
            }
            potSocketsComboMode_ = mode;
        }
        if (!isFocused) {
            if (mode == 1 && bagItem) {
                int sel = std::clamp<int>(bagItem->potentialGemSlots, 1, nrfw::kMaxPotentialGemSlots) - 1;
                SendMessageW(hComboPotSockets_, CB_SETCURSEL, static_cast<WPARAM>(sel), 0);
            } else if (mode == 2 && bagItem) {
                int sel = std::clamp<int>(bagItem->potentialGemSlots, 0, nrfw::kMaxExtraGemSlots);
                SendMessageW(hComboPotSockets_, CB_SETCURSEL, static_cast<WPARAM>(sel), 0);
            } else if (mode == 3 && bagItem) {
                int sel = std::clamp<int>(bagItem->extraGemSlots, 0, nrfw::kMaxExtraGemSlots);
                SendMessageW(hComboPotSockets_, CB_SETCURSEL, static_cast<WPARAM>(sel), 0);
            } else {
                SendMessageW(hComboPotSockets_, CB_SETCURSEL, 0, 0);
            }
        }
        EnableWindow(hComboPotSockets_, (mode != 0) ? TRUE : FALSE);
        InvalidateRect(hComboPotSockets_, nullptr, FALSE);
    }

    void LoadSelectedBagItemIntoEditors(bool preserveFocusedEdits = false) {
        const auto* bagItem = GetSelectedBagItem();
        HWND focused = GetFocus();
        const bool skipAffixReload = preserveFocusedEdits && workingAffixesDirty_;
        if (!skipAffixReload) {
            workingAffixes_.clear();
        }
        if (bagItem) {
            const auto* cat = nrfw::FindCatalogItemByGuid(bagItem->itemGuid);
            const auto caps = QueryBagItemCapabilities(*bagItem, cat);
            const bool isUnique = cat ? cat->isUnique : (bagItem->rarity == 3u);
            const bool stackable = IsBagItemStackable(*bagItem);

            if (!preserveFocusedEdits || focused != hEditItemLevel_) {
                SetWindowTextW(hEditItemLevel_, std::to_wstring(bagItem->level).c_str());
            }
            EnableWindow(hEditItemLevel_, caps.hasStatsAndDurability ? TRUE : FALSE);

            const bool rarDropped = (SendMessageW(hComboItemRarity_, CB_GETDROPPEDSTATE, 0, 0) != FALSE);
            if (!preserveFocusedEdits || (focused != hComboItemRarity_ && !rarDropped)) {
                SendMessageW(hComboItemRarity_, CB_SETCURSEL, static_cast<WPARAM>(std::min<int>(bagItem->rarity, 3)), 0);
            }
            EnableWindow(hComboItemRarity_, (caps.isEnchantable && !isUnique && caps.maxSafeForcedRarity >= 1) ? TRUE : FALSE);

            if (!preserveFocusedEdits || focused != hEditItemCount_) {
                SetWindowTextW(hEditItemCount_, std::to_wstring(bagItem->count).c_str());
            }
            EnableWindow(hEditItemCount_, stackable ? TRUE : FALSE);
            EnableWindow(hBtnItemRepair_, (snapshot_.inWorld && snapshot_.writeAllowed) ? TRUE : FALSE);

            // Potential / Socket controls
            SyncPotSocketsComboForItem(bagItem, caps, preserveFocusedEdits);
            const bool canLinks = bagItem->hasEnchantment && caps.usesPotential &&
                                  caps.canAddFusionLinks && (bagItem->rarity == 0);
            const bool linkDropped = (SendMessageW(hComboFusionLinks_, CB_GETDROPPEDSTATE, 0, 0) != FALSE);
            if (!preserveFocusedEdits || (focused != hComboFusionLinks_ && !linkDropped)) {
                int lSel = std::clamp<int>(bagItem->fusionLinks, 0, nrfw::kMaxFusionLinks);
                SendMessageW(hComboFusionLinks_, CB_SETCURSEL, static_cast<WPARAM>(lSel), 0);
            }
            EnableWindow(hComboFusionLinks_, canLinks ? TRUE : FALSE);

            if (!preserveFocusedEdits || focused != hEditStoredPot_) {
                SetWindowTextW(hEditStoredPot_, std::to_wstring(std::max<int32_t>(0, bagItem->storedPotential)).c_str());
            }
            EnableWindow(hEditStoredPot_, (bagItem->hasEnchantment && caps.usesPotential) ? TRUE : FALSE);
            SetButtonTitleAndEnabled(ID_BTN_POT_APPLY, hBtnPotApply_,
                                     isUnique ? T(L"应用孔位", L"Set Slots") : T(L"应用潜能", L"Set Pot"),
                                     caps.canHaveSockets);
            SetButtonTitleAndEnabled(ID_BTN_ITEM_GEMS3, hBtnItemGems3_,
                                     T(L"满宝石槽", L"Max Sock"),
                                     caps.canHaveSockets);

            if (!skipAffixReload) {
                const size_t n = std::min<size_t>(bagItem->affixCount, nrfw::kMaxItemAffixes);
                for (size_t i = 0; i < n; ++i) {
                    if (bagItem->affixes[i].guid != 0) {
                        nrfw::EditAffixSpec spec{};
                        spec.guid = bagItem->affixes[i].guid;
                        spec.exaltStacks = bagItem->affixes[i].exaltStacks;
                        spec.level = bagItem->affixes[i].level;
                        workingAffixes_.push_back(spec);
                    }
                }
            }
        } else {
            EnableWindow(hEditItemLevel_, FALSE);
            EnableWindow(hComboItemRarity_, FALSE);
            EnableWindow(hEditItemCount_, FALSE);
            EnableWindow(hBtnItemRepair_, (snapshot_.inWorld && snapshot_.writeAllowed) ? TRUE : FALSE);
            SyncPotSocketsComboForItem(nullptr, {}, false);
            EnableWindow(hComboFusionLinks_, FALSE);
            EnableWindow(hEditStoredPot_, FALSE);
            SetButtonTitleAndEnabled(ID_BTN_POT_APPLY, hBtnPotApply_, T(L"应用潜能", L"Set Pot"), false);
            SetButtonTitleAndEnabled(ID_BTN_ITEM_GEMS3, hBtnItemGems3_, T(L"满宝石槽", L"Max Sock"), false);
        }
        SyncSelectedSlotBarControls();
        if (!skipAffixReload) {
            workingAffixesDirty_ = false;
            lastWorkingAffixSel_ = -1;
            SendMessageW(hListCurAffixes_, LB_SETCOUNT, static_cast<WPARAM>(workingAffixes_.size()), 0);
            if (!workingAffixes_.empty()) {
                SendMessageW(hListCurAffixes_, LB_SETCURSEL, 0, 0);
                lastWorkingAffixSel_ = 0;
                SyncSelectedWorkingAffixInputs();
            } else {
                SetWindowTextW(hEditAffixTier_, L"10");
                SetWindowTextW(hEditAffixExalt_, L"3");
            }
            InvalidateRect(hListCurAffixes_, nullptr, FALSE);
        }
        InvalidateRect(hwnd_, &layout_.heroCard, FALSE);
        InvalidateRect(hwnd_, &layout_.rightDetailCard, FALSE);
    }

    void CommitCurrentWorkingAffixInputs() {
        if (lastWorkingAffixSel_ < 0 || static_cast<size_t>(lastWorkingAffixSel_) >= workingAffixes_.size()) {
            return;
        }
        auto& dst = workingAffixes_[static_cast<size_t>(lastWorkingAffixSel_)];
        int32_t tier = dst.level, exalt = dst.exaltStacks;
        if (ParseEditInt(hEditAffixTier_, tier)) {
            int16_t clamped = static_cast<int16_t>(std::clamp(tier, nrfw::kMinAffixTier, nrfw::kMaxAffixTier));
            if (clamped != dst.level) { dst.level = clamped; workingAffixesDirty_ = true; }
        }
        if (ParseEditInt(hEditAffixExalt_, exalt)) {
            int16_t clamped = static_cast<int16_t>(std::clamp(exalt, 0, nrfw::kMaxAffixExalt));
            if (clamped != dst.exaltStacks) { dst.exaltStacks = clamped; workingAffixesDirty_ = true; }
        }
    }

    void SyncSelectedWorkingAffixInputs() {
        LRESULT sel = SendMessageW(hListCurAffixes_, LB_GETCURSEL, 0, 0);
        if (sel >= 0 && static_cast<size_t>(sel) < workingAffixes_.size()) {
            const auto& a = workingAffixes_[static_cast<size_t>(sel)];
            SetWindowTextW(hEditAffixTier_, std::to_wstring(a.level).c_str());
            SetWindowTextW(hEditAffixExalt_, std::to_wstring(a.exaltStacks).c_str());
            lastWorkingAffixSel_ = static_cast<int>(sel);
        } else {
            lastWorkingAffixSel_ = -1;
        }
    }

    void RebuildBagFilter() {
        filteredBagIndices_.clear();
        const bool worn = bagFilterTab_ == BagFilterTab::Worn;
        if (worn) filteredBagIndices_.assign(kWornCount, kEmptyCell);
        auto tokens = SplitSearchTokens(GetEditText(hEditBagSearch_));

        for (size_t i = 0; i < snapshot_.bagItems.size(); ++i) {
            const auto& item = snapshot_.bagItems[i];
            const auto* catItem = nrfw::FindCatalogItemByGuid(item.itemGuid);
            nrfw::ItemCat itemCat = catItem ? catItem->cat : nrfw::ItemCat::Other;

            if (bagFilterTab_ == BagFilterTab::Gear && item.equipped) continue;
            const int cell = worn ? WornCell(item) : -1;
            if (worn ? cell < 0 : !MatchesBagFilterTab(bagFilterTab_, itemCat)) continue;

            if (!tokens.empty()) {
                bool allMatch = true;
                for (const auto& tok : tokens) {
                    bool matched = false;
                    if (catItem) {
                        if (ContainsAsciiICase(catItem->nameZh, tok) ||
                            ContainsAsciiICase(catItem->nameEn, tok) ||
                            ContainsAsciiICase(catItem->subTag, tok) ||
                            ContainsAsciiICase(nrfw::ItemCatNameZh(catItem->cat), tok) ||
                            ContainsAsciiICase(nrfw::ItemCatNameEn(catItem->cat), tok)) {
                            matched = true;
                        }
                    }
                    if (!matched && item.equipped && ContainsAsciiICase(L"已装备 equipped", tok)) {
                        matched = true;
                    }
                    if (!matched && item.hasEnchantment) {
                        const size_t ac = std::min<size_t>(item.affixCount, nrfw::kMaxItemAffixes);
                        for (size_t k = 0; k < ac; ++k) {
                            if (const auto* af = nrfw::FindCatalogAffixByGuid(item.affixes[k].guid)) {
                                if (ContainsAsciiICase(af->nameZh, tok) ||
                                    ContainsAsciiICase(af->nameEn, tok) ||
                                    ContainsAsciiICase(af->internalName, tok)) {
                                    matched = true;
                                    break;
                                }
                            }
                        }
                    }
                    if (!matched) { allMatch = false; break; }
                }
                if (!allMatch) continue;
            }
            if (worn) filteredBagIndices_[static_cast<size_t>(cell)] = i;
            else filteredBagIndices_.push_back(i);
        }

        // Keep selectedBagRef_ if still present; otherwise auto-select first visible slot
        size_t foundRow = static_cast<size_t>(-1);
        for (size_t row = 0; row < filteredBagIndices_.size(); ++row) {
            if (filteredBagIndices_[row] == kEmptyCell) continue;
            if (snapshot_.bagItems[filteredBagIndices_[row]].itemRef == selectedBagRef_) {
                foundRow = row;
                break;
            }
        }
        if (foundRow == static_cast<size_t>(-1)) {
            if (popoverVisible_) HideQuantityPopover();
            if (selectedBagRef_.Valid() && workingAffixesDirty_) {
                SetToast(T(L"注意：原选中物品已不在当前视图，未保存词条暂存已清空",
                           L"Note: Previous slot left the view; unsaved staged affixes cleared"), false);
            }
            const auto first = std::find_if(filteredBagIndices_.begin(), filteredBagIndices_.end(),
                                            [](size_t i) { return i != kEmptyCell; });
            if (first != filteredBagIndices_.end()) {
                selectedBagRef_ = snapshot_.bagItems[*first].itemRef;
            } else {
                selectedBagRef_ = {};
            }
            LoadSelectedBagItemIntoEditors(false);
        } else if (popoverVisible_ && foundRow != popoverTileIndex_) {
            HideQuantityPopover();
        }

        UpdateGridScrollInfo();
        InvalidateRect(hInvGrid_, nullptr, FALSE);
        InvalidateRect(hwnd_, &layout_.selectedSlotBarRc, FALSE);
        InvalidateRect(hwnd_, &layout_.transformInfoRc, FALSE);
    }

    void UpdateSpawnerControlsForSelection() {
        const auto* item = GetSelectedCatalogItem();
        const auto caps = item ? nrfw::QueryItemCapabilities(item->guid, item->cat) : nrfw::ItemCapabilities{};
        const bool canOverrideLevel = item && caps.hasStatsAndDurability;
        const int maxRar = item ? static_cast<int>(caps.maxSafeForcedRarity) : -1;
        const bool canOverrideRarity = (maxRar >= 1); // maxRar==0 (Pipes) is locked to White
        const bool isStackable = item ? caps.isStackable : true;

        if (hEditGiveLevel_) {
            EnableWindow(hEditGiveLevel_, canOverrideLevel ? TRUE : FALSE);
            InvalidateRect(hEditGiveLevel_, nullptr, FALSE);
        }
        if (hComboGiveRarity_) {
            if (giveRarityComboCap_ != maxRar || giveRarityComboEn_ != isEn_) {
                LRESULT prev = SendMessageW(hComboGiveRarity_, CB_GETCURSEL, 0, 0);
                SendMessageW(hComboGiveRarity_, CB_RESETCONTENT, 0, 0);
                if (maxRar == 0) {
                    // Pipes (W=39): Build 27503322 crashes on non-zero rarity; lock to Common/White
                    SendMessageW(hComboGiveRarity_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(RarityName(0, isEn_)));
                    SendMessageW(hComboGiveRarity_, CB_SETCURSEL, 0, 0);
                } else {
                    SendMessageW(hComboGiveRarity_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(T(L"默认品质", L"Auto")));
                    const int upper = (maxRar >= 1) ? std::min(maxRar, 2) : 0;
                    for (int i = 0; i <= upper; ++i) {
                        if (maxRar >= 0) {
                            SendMessageW(hComboGiveRarity_, CB_ADDSTRING, 0,
                                         reinterpret_cast<LPARAM>(RarityName(static_cast<uint8_t>(i), isEn_)));
                        }
                    }
                    LRESULT cnt = SendMessageW(hComboGiveRarity_, CB_GETCOUNT, 0, 0);
                    LRESULT sel = (prev >= 0 && prev < cnt) ? prev : 0;
                    SendMessageW(hComboGiveRarity_, CB_SETCURSEL, static_cast<WPARAM>(sel), 0);
                }
                giveRarityComboCap_ = maxRar;
                giveRarityComboEn_ = isEn_;
            }
            EnableWindow(hComboGiveRarity_, canOverrideRarity ? TRUE : FALSE);
            InvalidateRect(hComboGiveRarity_, nullptr, FALSE);
        }
        if (hBtnGiveItem_) {
            const bool allowGive = snapshot_.writeAllowed && (snapshot_.simBridgeReady || snapshot_.coopAvailable);
            SetButtonTitleAndEnabled(ID_BTN_GIVE_ITEM, hBtnGiveItem_,
                                     T(L"添加到背包", L"Give Item"), allowGive);
        }
        if (hBtnUnlockRecipes_) {
            const bool busy = snapshot_.unlockRecipesInFlight;
            const bool allowUnlock = !busy && (snapshot_.writeAllowed && (snapshot_.simBridgeReady || snapshot_.coopAvailable));
            std::wstring lbl;
            if (busy) {
                lbl = T(L"正在解锁配方…", L"Unlocking…");
            } else if (snapshot_.inWorld && snapshot_.hasRecipeProgress && snapshot_.totalScribeRecipeCount > 0) {
                const bool allDone = (snapshot_.learnedRecipeCount >= snapshot_.totalScribeRecipeCount);
                if (allDone) {
                    lbl = T(L"配方已全解锁", L"All Recipes");
                } else {
                    lbl = isEn_
                        ? (L"Recipes (" + std::to_wstring(snapshot_.learnedRecipeCount) + L"/" + std::to_wstring(snapshot_.totalScribeRecipeCount) + L")")
                        : (L"解锁配方 (" + std::to_wstring(snapshot_.learnedRecipeCount) + L"/" + std::to_wstring(snapshot_.totalScribeRecipeCount) + L")");
                }
            } else {
                lbl = T(L"解锁配方", L"Unlock Recipes");
            }
            SetButtonTitleAndEnabled(ID_BTN_UNLOCK_RECIPES, hBtnUnlockRecipes_, lbl.c_str(), allowUnlock);
        }
        if (hEditGiveCount_ && item) {
            if (!isStackable && lastSpawnerItemStackable_) {
                SetWindowTextW(hEditGiveCount_, L"1");
            } else if (!isStackable) {
                int32_t curCnt = 1;
                if (ParseEditInt(hEditGiveCount_, curCnt) && curCnt > 50) {
                    SetWindowTextW(hEditGiveCount_, L"1");
                }
            }
            lastSpawnerItemStackable_ = isStackable;
        }
        if (hwnd_) {
            InvalidateRect(hwnd_, &layout_.rightDetailCard, FALSE);
        }
    }

    static bool MatchesCatalogPill(nrfw::ItemCat cat, int pill) noexcept {
        switch (pill) {
            case 0: return true;
            case 1: return cat == nrfw::ItemCat::Weapon || cat == nrfw::ItemCat::Shield;
            case 2: return cat == nrfw::ItemCat::Helm || cat == nrfw::ItemCat::Body ||
                           cat == nrfw::ItemCat::Gloves || cat == nrfw::ItemCat::Pants;
            case 3: return cat == nrfw::ItemCat::Ring;
            case 4: return cat == nrfw::ItemCat::Rune || cat == nrfw::ItemCat::Gem;
            case 5: return cat == nrfw::ItemCat::Food;
            case 6: return cat == nrfw::ItemCat::Consumable;
            case 7: return cat == nrfw::ItemCat::Material;
            case 8: return cat == nrfw::ItemCat::Tool || cat == nrfw::ItemCat::Recipe ||
                           cat == nrfw::ItemCat::Housing || cat == nrfw::ItemCat::Other;
            default: return true;
        }
    }

    const wchar_t* CatalogPillLabel(int pill) const noexcept {
        switch (pill) {
            case 0: return T(L"全部",     L"All");
            case 1: return T(L"武器",     L"Weapons");
            case 2: return T(L"防具",     L"Armor");
            case 3: return T(L"戒指",     L"Rings");
            case 4: return T(L"符文/宝石", L"Runes/Gems");
            case 5: return T(L"食物",     L"Food");
            case 6: return T(L"消耗",     L"Use");
            case 7: return T(L"材料",     L"Mats");
            case 8: return T(L"其他",     L"Other");
            default: return L"";
        }
    }

    void CalcCatalogCardRects(int rowW, int rowH, RECT& leftRc, RECT& rightRc) const noexcept {
        const int padX = S(4);
        const int gap = S(6);
        const int cardW = std::max(S(100), (rowW - 2 * padX - gap) / 2);
        const int top = S(2);
        const int bot = std::max(top + S(24), rowH - S(4));
        leftRc  = { padX, top, padX + cardW, bot };
        rightRc = { padX + cardW + gap, top, rowW - padX, bot };
    }

    void CalcCatalogCardButtons(const RECT& cardRc, bool isStackable, RECT& btn1Rc, RECT& btn10Rc) const noexcept {
        const int btnH = S(22);
        const int by = (cardRc.top + cardRc.bottom - btnH) / 2;
        int rx = cardRc.right - S(6);
        if (isStackable) {
            btn10Rc = { rx - S(34), by, rx, by + btnH };
            rx -= S(34) + S(4);
        } else {
            btn10Rc = {};
        }
        btn1Rc = { rx - S(28), by, rx, by + btnH };
    }

    void QuickSpawnCatalogItem(const nrfw::CatalogItem& item, int32_t count) {
        if (!snapshot_.inWorld) { SetToast(T(L"请先进入游戏世界后再添加物品", L"Enter the game world first"), false); return; }
        if (!snapshot_.simBridgeReady && !snapshot_.coopAvailable) { SetToast(T(L"原生桥尚未就绪", L"Simulation bridge not ready"), false); return; }
        nrfw::GiveItemRequest req{};
        req.itemGuid = item.guid;
        req.category = item.cat;
        req.count = std::max<int32_t>(1, count);
        if (!RequestCatalogGrant(req)) return;
        SetToast(isEn_
            ? (L"+" + std::to_wstring(req.count) + L" " + std::wstring(ItemDisplayName(&item)))
            : (L"已请求添加 [" + std::wstring(ItemDisplayName(&item)) + L"] ×" + std::to_wstring(req.count)), true);
    }

    static const wchar_t* WeaponClassLabel(uint8_t wc, bool en) noexcept {
        switch (wc) {
        case 1:  return en ? L"Straight Sword" : L"单手剑";
        case 2:  return en ? L"Curved Sword" : L"曲剑";
        case 3:  return en ? L"Wakizashi" : L"胁差";
        case 4:  return en ? L"Rapier" : L"刺剑";
        case 5:  return en ? L"Spear" : L"长矛";
        case 6:  return en ? L"Club" : L"单手棍";
        case 7:  return en ? L"Axe" : L"单手斧";
        case 8:  return en ? L"Hammer" : L"单手锤";
        case 9:  return en ? L"Scythe" : L"镰刀";
        case 10: return en ? L"Halberd" : L"戟";
        case 11: return en ? L"Bo Staff" : L"长棍";
        case 12: return en ? L"Great Hammer" : L"巨锤";
        case 13: return en ? L"Great Axe" : L"巨斧";
        case 14: return en ? L"Great Sword" : L"大剑";
        case 15: return en ? L"Curved Greatsword" : L"大曲剑";
        case 16: return en ? L"Great Club" : L"大棍";
        case 17: return en ? L"Double Dagger" : L"双匕首";
        case 18: return en ? L"Gauntlet" : L"拳套";
        case 19: return en ? L"Unarmed" : L"徒手";
        case 20: return en ? L"Bow" : L"弓";
        case 21: return en ? L"Greatbow" : L"巨弓";
        case 22: return en ? L"Dagger" : L"匕首";
        case 23: return en ? L"Mace" : L"钉锤";
        case 24: return en ? L"Staff" : L"法杖";
        case 25: return en ? L"Wand" : L"魔杖";
        case 26: return en ? L"Torch" : L"火把";
        case 27: return en ? L"Knife" : L"小刀";
        case 29: return en ? L"Scepter" : L"权杖";
        case 30: return en ? L"Crossbow" : L"十字弩";
        case 31: return en ? L"Orb" : L"法球";
        case 32: return en ? L"Nunchaku" : L"双截棍";
        case 33: return en ? L"Whip" : L"鞭";
        case 34: return en ? L"Katana" : L"太刀";
        case 35: return en ? L"Tome" : L"典籍";
        case 36: return en ? L"Pipe" : L"烟斗";
        case 37: return en ? L"Bowgun" : L"弩机";
        case 38: return en ? L"Light Shield" : L"轻盾";
        case 39: return en ? L"Medium Shield" : L"中盾";
        case 40: return en ? L"Great Shield" : L"大盾";
        default: return en ? L"Other" : L"其他";
        }
    }

    void UpdateCatalogClassFilterButtonLabel() {
        if (!hBtnCatalogClassFilter_) return;
        std::wstring lbl;
        if (catalogCharClassFilter_ > 0) {
            lbl = std::wstring(isEn_ ? trainer::GetClassNameEn(catalogCharClassFilter_) : trainer::GetClassNameZh(catalogCharClassFilter_)) + L" ▾";
        } else if (catalogWeaponClassFilter_ > 0) {
            lbl = std::wstring(WeaponClassLabel(static_cast<uint8_t>(catalogWeaponClassFilter_), isEn_)) + L" ▾";
        } else {
            lbl = T(L"职业/武器 ▾", L"Class/Wep ▾");
        }
        auto it = buttonMeta_.find(ID_BTN_CATALOG_CLASS_FILTER);
        if (it != buttonMeta_.end()) {
            it->second.title = lbl;
            it->second.active = (catalogCharClassFilter_ > 0 || catalogWeaponClassFilter_ > 0);
        }
        SetWindowTextW(hBtnCatalogClassFilter_, lbl.c_str());
        InvalidateRect(hBtnCatalogClassFilter_, nullptr, FALSE);
    }

    void OpenCatalogClassFilterMenu() {
        HMENU menu = CreatePopupMenu();
        HMENU subChar = CreatePopupMenu();
        HMENU subWep = CreatePopupMenu();
        if (!menu || !subChar || !subWep) {
            if (menu) DestroyMenu(menu);
            if (subChar) DestroyMenu(subChar);
            if (subWep) DestroyMenu(subWep);
            return;
        }
        const bool isAll = (catalogCharClassFilter_ == 0 && catalogWeaponClassFilter_ == 0);
        AppendMenuW(menu, MF_STRING | (isAll ? MF_CHECKED : 0), 1, T(L"全部职业与武器", L"All Classes & Weapons"));
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

        for (const auto& cls : trainer::kPlayableClasses) {
            const UINT flags = MF_STRING | (catalogCharClassFilter_ == cls.classId ? MF_CHECKED : 0);
            AppendMenuW(subChar, flags, UINT_PTR(100 + cls.classId), isEn_ ? cls.nameEn : cls.nameZh);
        }
        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(subChar), T(L"按角色职业 (CharacterClass)", L"By Character Class"));

        size_t total = 0;
        const auto* items = nrfw::GetCatalogItems(total);
        std::array<bool, 64> seenWc{};
        if (items) {
            for (size_t i = 0; i < total; ++i) {
                if (items[i].weaponClass > 0 && items[i].weaponClass < seenWc.size()) {
                    seenWc[items[i].weaponClass] = true;
                }
            }
        }
        for (uint8_t wc = 1; wc < seenWc.size(); ++wc) {
            if (!seenWc[wc]) continue;
            const UINT flags = MF_STRING | (catalogWeaponClassFilter_ == wc ? MF_CHECKED : 0);
            AppendMenuW(subWep, flags, UINT_PTR(300 + wc), WeaponClassLabel(wc, isEn_));
        }
        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(subWep), T(L"按武器类型 (WeaponClass)", L"By Weapon Class"));

        RECT btnRc{};
        GetWindowRect(hBtnCatalogClassFilter_, &btnRc);
        const int picked = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, btnRc.left, btnRc.bottom, 0, hwnd_, nullptr);
        DestroyMenu(menu);
        if (picked == 1) {
            catalogCharClassFilter_ = 0;
            catalogWeaponClassFilter_ = 0;
        } else if (picked >= 100 && picked < 300) {
            catalogCharClassFilter_ = picked - 100;
            catalogWeaponClassFilter_ = 0;
        } else if (picked >= 300 && picked < 400) {
            catalogWeaponClassFilter_ = picked - 300;
            catalogCharClassFilter_ = 0;
        } else {
            return;
        }
        UpdateCatalogClassFilterButtonLabel();
        RebuildCatalogItemFilter();
    }

    void RebuildCatalogItemFilter() {
        filteredCatalogItems_.clear();
        size_t total = 0;
        const auto* items = nrfw::GetCatalogItems(total);
        if (!items) return;

        auto tokens = hEditCatalogSearch_ ? SplitSearchTokens(GetEditText(hEditCatalogSearch_)) : std::vector<std::wstring>{};

        filteredCatalogItems_.reserve(total);
        for (size_t i = 0; i < total; ++i) {
            const auto& it = items[i];
            if (!MatchesCatalogPill(it.cat, catalogCatPill_)) continue;
            if (catalogWeaponClassFilter_ > 0 && it.weaponClass != catalogWeaponClassFilter_) continue;
            if (catalogCharClassFilter_ > 0 && it.charClass != catalogCharClassFilter_) continue;
            if (!tokens.empty()) {
                bool ok = true;
                for (const auto& tok : tokens) {
                    if (!ContainsAsciiICase(it.nameZh, tok) &&
                        !ContainsAsciiICase(it.nameEn, tok) &&
                        !ContainsAsciiICase(it.subTag, tok) &&
                        !ContainsAsciiICase(nrfw::ItemCatNameZh(it.cat), tok) &&
                        !ContainsAsciiICase(nrfw::ItemCatNameEn(it.cat), tok) &&
                        !(it.weaponClass > 0 && (ContainsAsciiICase(WeaponClassLabel(it.weaponClass, false), tok) ||
                                                 ContainsAsciiICase(WeaponClassLabel(it.weaponClass, true), tok))) &&
                        !(it.charClass > 0 && (ContainsAsciiICase(trainer::GetClassNameZh(it.charClass), tok) ||
                                               ContainsAsciiICase(trainer::GetClassNameEn(it.charClass), tok)))) {
                        ok = false; break;
                    }
                }
                if (!ok) continue;
            }
            filteredCatalogItems_.push_back(i);
        }

        const size_t rowCount = (filteredCatalogItems_.size() + 1) / 2;
        if (hListCatalogItems_) {
            SendMessageW(hListCatalogItems_, LB_SETCOUNT, static_cast<WPARAM>(rowCount), 0);
        }
        if (!filteredCatalogItems_.empty()) {
            selectedCatalogIdx_ = 0;
            if (hListCatalogItems_) SendMessageW(hListCatalogItems_, LB_SETCURSEL, 0, 0);
        } else {
            selectedCatalogIdx_ = -1;
        }
        catalogHoverIdx_ = -1;
        catalogHoverBtn_ = 0;
        UpdateSpawnerControlsForSelection();
        if (hListCatalogItems_) InvalidateRect(hListCatalogItems_, nullptr, FALSE);
        if (hwnd_) InvalidateRect(hwnd_, &layout_.rightDetailCard, FALSE);
    }

    void RebuildCatalogAffixFilter() {
        filteredCatalogAffixes_.clear();
        size_t total = 0;
        const auto* affixes = nrfw::GetCatalogAffixes(total);
        if (!affixes) return;

        auto tokens = SplitSearchTokens(GetEditText(hEditAffixSearch_));
        LRESULT typeSel = SendMessageW(hComboAffixType_, CB_GETCURSEL, 0, 0);
        bool filterType = (typeSel > 0);
        uint8_t wantType = static_cast<uint8_t>(filterType ? (typeSel - 1) : 0);

        filteredCatalogAffixes_.reserve(total);
        for (size_t i = 0; i < total; ++i) {
            const auto& af = affixes[i];
            if (filterType && af.enchType != wantType) continue;
            if (!tokens.empty()) {
                bool ok = true;
                for (const auto& tok : tokens) {
                    if (!ContainsAsciiICase(af.nameZh, tok) &&
                        !ContainsAsciiICase(af.nameEn, tok) &&
                        !ContainsAsciiICase(af.internalName, tok) &&
                        !ContainsAsciiICase(nrfw::AffixTypeNameZh(af.enchType), tok) &&
                        !ContainsAsciiICase(nrfw::AffixTypeNameEn(af.enchType), tok)) {
                        ok = false; break;
                    }
                }
                if (!ok) continue;
            }
            filteredCatalogAffixes_.push_back(i);
        }

        SendMessageW(hListCatalogAffixes_, LB_SETCOUNT, static_cast<WPARAM>(filteredCatalogAffixes_.size()), 0);
        if (!filteredCatalogAffixes_.empty()) SendMessageW(hListCatalogAffixes_, LB_SETCURSEL, 0, 0);
        InvalidateRect(hListCatalogAffixes_, nullptr, FALSE);
    }

    // ==================== TAB 2: NEARBY SHORTCUTS HELPERS ====================

    const nrfw::ShortcutSnapshot* GetSelectedShortcut() const noexcept {
        if (!snapshot_.shortcuts) return nullptr;
        LRESULT sel = SendMessageW(hListShortcuts_, LB_GETCURSEL, 0, 0);
        if (sel < 0 || static_cast<size_t>(sel) >= filteredShortcuts_.size()) return nullptr;
        const size_t idx = filteredShortcuts_[static_cast<size_t>(sel)];
        return (idx < snapshot_.shortcuts->size()) ? &(*snapshot_.shortcuts)[idx] : nullptr;
    }

    bool ShortcutReady(const nrfw::ShortcutSnapshot& sc) const noexcept {
        return snapshot_.realmWriteAllowed && snapshot_.inWorld && (snapshot_.shortcutBridgeReady || sc.kind == nrfw::ShortcutKind::PushCog);
    }

    const nrfw::ShortcutSnapshot* FindNearestClosedShortcut() const noexcept {
        if (!snapshot_.shortcuts) return nullptr;
        for (size_t idx : filteredShortcuts_) {
            if (idx >= snapshot_.shortcuts->size()) continue;
            const auto& sc = (*snapshot_.shortcuts)[idx];
            if (!sc.isOpen && !sc.isDisabled && sc.canOpen && ShortcutReady(sc)) {
                return &sc;
            }
        }
        return nullptr;
    }

    void SyncShortcutButtons() {
        buttonMeta_[ID_BTN_SC_CORE_ONLY].active   = shortcutCoreOnly_;
        buttonMeta_[ID_BTN_SC_CLOSED_ONLY].active = shortcutClosedOnly_;
        SetButtonTitleAndEnabled(
            ID_BTN_SC_CORE_ONLY, hBtnScCoreOnly_,
            shortcutCoreOnly_ ? T(L"✓ 仅核心捷径", L"✓ Core Only") : T(L"全部机关", L"All Mechanisms"),
            true);
        SetButtonTitleAndEnabled(
            ID_BTN_SC_CLOSED_ONLY, hBtnScClosedOnly_,
            shortcutClosedOnly_ ? T(L"✓ 仅未开启", L"✓ Closed Only") : T(L"包含已开启", L"Show All States"),
            true);

        const auto* sel = GetSelectedShortcut();
        const bool cog = sel && sel->kind == nrfw::ShortcutKind::PushCog;
        const bool ready = sel && !sel->isDisabled && ShortcutReady(*sel);
        const bool repair = sel && !cog && sel->isOpen && sel->canOpen;
        const auto openLabel = cog ? T(L"转动舵轮", L"Turn crank") :
                               repair ? T(L"修复捷径", L"Repair") : T(L"开启捷径", L"Open");
        const auto closeLabel = cog ? T(L"复位舵轮", L"Reset") : T(L"关闭/还原", L"Close");
        SetButtonTitleAndEnabled(ID_BTN_SC_TRIGGER, hBtnScTrigger_, openLabel, ready && sel->canOpen);
        SetButtonTitleAndEnabled(ID_BTN_SC_CLOSE, hBtnScClose_, closeLabel, ready && sel->canClose);

        const auto* nearestClosed = FindNearestClosedShortcut();
        std::wstring nearLabel = T(L"开启最近未开捷径", L"Open Nearest Closed");
        if (nearestClosed) {
            wchar_t distBuf[32]{};
            std::swprintf(distBuf, 32, L" (%.1fm)", static_cast<double>(nearestClosed->distance));
            nearLabel += distBuf;
        }
        SetButtonTitleAndEnabled(ID_BTN_SC_TRIGGER_NEAREST, hBtnScTriggerNearest_, nearLabel, nearestClosed != nullptr);

        if (hBtnScRefresh_) {
            const bool scRefreshing = QueryShortcutsRefreshing(snapshot_);
            auto itRef = buttonMeta_.find(ID_BTN_SC_REFRESH);
            if (itRef != buttonMeta_.end() && itRef->second.pending != scRefreshing) {
                itRef->second.pending = scRefreshing;
                InvalidateRect(hBtnScRefresh_, nullptr, FALSE);
            }
            SetButtonTitleAndEnabled(
                ID_BTN_SC_REFRESH, hBtnScRefresh_,
                scRefreshing ? T(L"扫描中...", L"Scanning...") : T(L"立即扫描", L"Scan Now"),
                true);
        }
    }

    void RememberShortcutSelection() {
        const auto* sc = GetSelectedShortcut();
        selectedShortcutWorld_ = sc ? sc->worldId : 0;
        selectedShortcutGuid_ = sc ? sc->instanceGuid : 0;
        selectedShortcutEntIdx_ = sc ? sc->entityIndex : -1;
        selectedShortcutEntVersion_ = sc ? sc->entityVersion : 0;
    }

    void RebuildShortcutFilter(bool selectFirst = false) {
        filteredShortcuts_.clear();
        shortcutTotalInRadius_ = 0;
        shortcutClosedInRadius_ = 0;

        if (snapshot_.shortcuts && !snapshot_.shortcuts->empty()) {
            const auto& list = *snapshot_.shortcuts;
            const auto tokens = SplitSearchTokens(GetEditText(hEditScSearch_));
            const int typeSel = static_cast<int>(SendMessageW(hComboScType_, CB_GETCURSEL, 0, 0));
            const int radSel  = static_cast<int>(SendMessageW(hComboScRadius_, CB_GETCURSEL, 0, 0));
            const float maxRad = ShortcutRadiusMetersFromIndex(radSel);

            filteredShortcuts_.reserve(list.size());
            for (size_t i = 0; i < list.size(); ++i) {
                const auto& sc = list[i];
                if (maxRad > 0.0f && sc.distance > maxRad) continue;
                if (shortcutCoreOnly_ && !sc.isCore) continue;

                ++shortcutTotalInRadius_;
                if (!sc.isOpen && !sc.isDisabled) {
                    ++shortcutClosedInRadius_;
                }

                if (shortcutClosedOnly_ && sc.isOpen) continue;
                if (typeSel > 0 && !MatchesShortcutTypeFilter(typeSel, sc.kind)) continue;

                if (!tokens.empty()) {
                    const uint8_t kIdx = static_cast<uint8_t>(sc.kind);
                    bool allMatch = true;
                    for (const auto& tok : tokens) {
                        const bool hit =
                            ContainsAsciiICase(sc.descZh.c_str(), tok) ||
                            ContainsAsciiICase(sc.descEn.c_str(), tok) ||
                            ContainsAsciiICase(sc.zoneZh.c_str(), tok) ||
                            ContainsAsciiICase(sc.zoneEn.c_str(), tok) ||
                            ContainsAsciiICase(ShortcutKindShortName(kIdx, false), tok) ||
                            ContainsAsciiICase(ShortcutKindShortName(kIdx, true), tok) ||
                            ContainsAsciiICase(ShortcutKindLongName(kIdx, false), tok) ||
                            ContainsAsciiICase(ShortcutKindLongName(kIdx, true), tok);
                        if (!hit) { allMatch = false; break; }
                    }
                    if (!allMatch) continue;
                }
                filteredShortcuts_.push_back(i);
            }
        }

        // A refresh can remove a row or reuse a GUID. Never redirect a pending
        // Close click to a different gate just because it is now nearest.
        LRESULT keepSel = -1;
        if (snapshot_.shortcuts && selectedShortcutGuid_ != 0) {
            for (size_t row = 0; row < filteredShortcuts_.size(); ++row) {
                const auto& sc = (*snapshot_.shortcuts)[filteredShortcuts_[row]];
                if (sc.worldId == selectedShortcutWorld_ && sc.instanceGuid == selectedShortcutGuid_ &&
                    sc.entityIndex == selectedShortcutEntIdx_ && sc.entityVersion == selectedShortcutEntVersion_) {
                    keepSel = static_cast<LRESULT>(row);
                    break;
                }
            }
        }
        if (selectFirst && keepSel < 0 && !filteredShortcuts_.empty()) keepSel = 0;
        if (hListShortcuts_) {
            const LRESULT prevCount = SendMessageW(hListShortcuts_, LB_GETCOUNT, 0, 0);
            const LRESULT prevSel   = SendMessageW(hListShortcuts_, LB_GETCURSEL, 0, 0);
            const WPARAM newCount = static_cast<WPARAM>(filteredShortcuts_.size());
            if (prevCount != static_cast<LRESULT>(newCount)) {
                SendMessageW(hListShortcuts_, LB_SETCOUNT, newCount, 0);
                SendMessageW(hListShortcuts_, LB_SETCURSEL, static_cast<WPARAM>(keepSel), 0);
            } else if (prevSel != keepSel) {
                SendMessageW(hListShortcuts_, LB_SETCURSEL, static_cast<WPARAM>(keepSel), 0);
            }
        }
        RememberShortcutSelection();

        if (IsWorldShortcutsActive() && hListShortcuts_) {
            const bool wantShow = !filteredShortcuts_.empty();
            const bool curShow = (IsWindowVisible(hListShortcuts_) != FALSE);
            if (wantShow != curShow) {
                ShowWindow(hListShortcuts_, wantShow ? SW_SHOW : SW_HIDE);
            }
        }
        SyncShortcutButtons();
        if (IsWorldShortcutsActive()) {
            InvalidateRect(hListShortcuts_, nullptr, FALSE);
            InvalidateRect(hwnd_, &layout_.shortcutFilterCard, FALSE);
            InvalidateRect(hwnd_, &layout_.shortcutListCard, FALSE);
            InvalidateRect(hwnd_, &layout_.shortcutActionCard, FALSE);
            InvalidateRect(hwnd_, &layout_.radarCardRc, FALSE);
        }
    }

    void TriggerShortcutEntry(const nrfw::ShortcutSnapshot& sc,
                              nrfw::ShortcutAction action = nrfw::ShortcutAction::Open) {
        if (!snapshot_.realmWriteAllowed) {
            SetToast(T(L"机关会改变共享场景，仅限单人王国", L"Shared world triggers require a solo realm."), false);
            return;
        }
        if (!ShortcutReady(sc)) {
            SetToast(T(L"请进入游戏世界并等待模拟桥就绪", L"Enter the world and wait for the bridge"), false);
            return;
        }
        const bool close = action == nrfw::ShortcutAction::Close;
        if (sc.isDisabled) {
            SetToast(T(L"机关已锁定、移动中或联动状态未知", L"Mechanism locked, moving or unavailable"), false);
        } else if (close ? !sc.canClose : !sc.canOpen) {
            SetToast(close ? T(L"当前无法关闭", L"Cannot close now") : T(L"该捷径已开启", L"Already open"), false);
        } else if (!moonknightEngine_.RequestTriggerShortcut(snapshot_.worldRevision, sc.instanceGuid, sc.entityIndex, sc.entityVersion, action, sc.worldId)) {
            SetToast(T(L"捷径请求失败，请刷新列表", L"Request failed. Refresh the list."), false);
        }
    }

    // One tab stop for the whole grid. The arrow keys move within it.
    void SetClassTabStop(size_t index, bool enabled) {
        HWND tile = hClassTiles_[index];
        const auto style = GetWindowLongPtrW(tile, GWL_STYLE);
        SetWindowLongPtrW(tile, GWL_STYLE, enabled ? style | WS_TABSTOP : style & ~WS_TABSTOP);
    }

    void CreateClassTiles() {
        for (size_t i = 0; i < kPlayableClassCount; ++i) {
            const auto& cls = GridClass(i);
            hClassTiles_[i] = CreateCustomButton(hwnd_, ID_CLASS_TILE_FIRST + static_cast<int>(i),
                                                 isEn_ ? cls.nameEn : cls.nameZh, ButtonStyle::ClassTile);
            if (i != selectedClassIndex_) SetClassTabStop(i, false);
        }
    }

    void LayoutClassTiles(const RECT& area) {
        const int width = area.right - area.left;
        const int height = area.bottom - area.top - S(16);
        const int artWidth = std::min(width * 32 / 100, height * 2 / 3);
        const int spanX = width - artWidth;
        const int headerH = std::min(height / 4, spanX / kClassColumns * 4 / 5 + S(24));
        const int top = area.top + S(8) + headerH;
        const int spanY = height - headerH;
        layout_.classBoard = { area.left, area.top + S(8), area.left + spanX, area.bottom - S(8) };
        layout_.classDetails = { area.left + spanX, area.top + S(8), area.right, area.bottom - S(8) };
        for (int col = 0; col < kClassColumns; ++col) {
            const int x = area.left + col * spanX / kClassColumns;
            const int right = area.left + (col + 1) * spanX / kClassColumns;
            layout_.factionHeaders[col] = { x, layout_.classBoard.top, right, top };
            for (int row = 0; row < kClassRows; ++row) {
                const int index = col * kClassRows + row;
                const int y = top + row * spanY / kClassRows;
                const int bottom = top + (row + 1) * spanY / kClassRows;
                layout_.classTiles[index] = { x, y, right, bottom };
                MoveWindow(hClassTiles_[index], x, y, right - x, bottom - y, TRUE);
            }
        }
    }

    int32_t GetSelectedClassId() const {
        return GridClass(selectedClassIndex_).classId;
    }

    void SelectClassTile(size_t index) {
        if (index != selectedClassIndex_) {
            SetClassTabStop(selectedClassIndex_, false);
            InvalidateRect(hClassTiles_[selectedClassIndex_], nullptr, FALSE);
            selectedClassIndex_ = index;
            SetClassTabStop(index, true);
            InvalidateRect(hClassTiles_[index], nullptr, FALSE);
            InvalidateRect(hwnd_, &layout_.classDetails, FALSE);
        }
        classSelectionInitialized_ = snapshot_.inWorld;
        const auto* entry = snapshot_.FindClassInsight(GetSelectedClassId());
        const auto value = snapshot_.inWorld && entry && entry->valid
            ? std::to_wstring(entry->currentPoints) : L"";
        SetWindowTextW(hEditClassInsight_, value.c_str());
    }

    bool SelectActiveClass() {
        for (size_t i = 0; i < kPlayableClassCount; ++i) {
            if (GridClass(i).classId != snapshot_.activeClassId) continue;
            SelectClassTile(i);
            return true;
        }
        return false;
    }

    void SyncToggleButtonStates(const nrfw::LiveSnapshot& snap) {
        auto updateToggle = [&](int id, HWND hBtn, bool on) {
            auto& meta = buttonMeta_[id];
            const bool pending = id >= ID_TOGGLE_HP && id <= ID_TOGGLE_DURABILITY &&
                (snap.pendingToggleMask & (1u << (id - ID_TOGGLE_HP)));
            if (meta.active != on || meta.pending != pending) {
                meta.active = on;
                meta.pending = pending;
                InvalidateRect(hBtn, nullptr, FALSE);
            }
        };
        updateToggle(ID_TOGGLE_HP,         hToggleHp_,         snap.lockHp);
        updateToggle(ID_TOGGLE_STAMINA,    hToggleStamina_,    snap.lockStamina);
        updateToggle(ID_TOGGLE_FOCUS,      hToggleFocus_,      snap.infiniteFocus);
        updateToggle(ID_TOGGLE_INVINCIBLE, hToggleInvincible_, snap.invincible);
        updateToggle(ID_TOGGLE_INVISIBLE,  hToggleInvisible_,  snap.invisible);
        updateToggle(ID_TOGGLE_DURABILITY, hToggleDurability_, snap.infiniteDurability);
        updateToggle(ID_TOGGLE_FREE_UPGRADES, hToggleFreeUpgrades_, snap.freeUpgrades);
        const auto* costTitle = snap.freeUpgradesRestorePending
            ? T(L"正在还原费用，请暂停交易", L"Restoring costs. Pause purchases.")
            : snap.freeUpgradesStarting
                ? T(L"正在核验，再按一次取消", L"Checking realm. Press to cancel.")
                : snap.freeUpgradesUnsupportedBuild
                    ? T(L"免费升级暂不支持当前游戏版本", L"Free upgrades unavailable on this build")
                    : T(L"装备升级、附魔与达诺斯建造免费", L"Free upgrades, enchants & projects");
        SetButtonTitleAndEnabled(ID_TOGGLE_FREE_UPGRADES, hToggleFreeUpgrades_, costTitle,
                                 snap.realmWriteAllowed && (snap.freeUpgradesAvailable || snap.freeUpgrades || snap.freeUpgradesStarting));
    }

    void SyncUpdaterButtons() {
        const bool anyUpd = updaterSnap_.trainer.updateAvailable || updaterSnap_.zhPatch.updateAvailable;
        if (buttonMeta_[ID_TAB_UPDATES].badgeDot != anyUpd) {
            buttonMeta_[ID_TAB_UPDATES].badgeDot = anyUpd;
            InvalidateRect(hTabUpdates_, nullptr, FALSE);
        }

        const auto srcPref = updaterSnap_.config.updateSource;
        auto setActive = [&](int id, HWND h, bool active, const wchar_t* title) {
            if (!h) return;
            buttonMeta_[id].active = active;
            SetButtonTitleAndEnabled(id, h, title, true);
            InvalidateRect(h, nullptr, FALSE);
        };
        setActive(ID_BTN_UPD_SRC_AUTO,   hBtnUpdSrcAuto_,   srcPref == nrfw::UpdateSourcePref::Auto,   T(L"自动", L"Auto"));
        setActive(ID_BTN_UPD_SRC_GITHUB, hBtnUpdSrcGitHub_, srcPref == nrfw::UpdateSourcePref::GitHub, T(L"海外直连", L"GitHub"));
        setActive(ID_BTN_UPD_SRC_QUARK,  hBtnUpdSrcQuark_,  srcPref == nrfw::UpdateSourcePref::Quark,  T(L"国内夸克", L"Quark"));

        const bool useQuark = (updaterSnap_.effectiveRoute == nrfw::NetworkRoute::DomesticQuark);
        const bool anyChecking = (updaterSnap_.trainer.phase == nrfw::UpdatePhase::Checking) ||
                                 (updaterSnap_.zhPatch.phase == nrfw::UpdatePhase::Checking);
        SetButtonTitleAndEnabled(ID_BTN_CHECK_TRAINER, hBtnCheckTrainer_,
                                 anyChecking ? T(L"检测中...", L"Checking...") : T(L"重新检测", L"Recheck"), !anyChecking);

        // Trainer primary CTA + secondary link
        {
            const auto& t = updaterSnap_.trainer;
            const bool busy = IsChannelBusy(t.phase);
            if (t.phase == nrfw::UpdatePhase::UpToDate && !t.updateAvailable) {
                buttonMeta_[ID_BTN_APPLY_TRAINER].style = ButtonStyle::Normal;
                SetButtonTitleAndEnabled(ID_BTN_APPLY_TRAINER, hBtnApplyTrainer_, T(L"已是最新版", L"Up to Date"), false);
            } else if (busy) {
                buttonMeta_[ID_BTN_APPLY_TRAINER].style = ButtonStyle::Normal;
                SetButtonTitleAndEnabled(ID_BTN_APPLY_TRAINER, hBtnApplyTrainer_, UpdatePhaseBadge(t, isEn_), false);
            } else if (useQuark || !t.directDownloadReady) {
                buttonMeta_[ID_BTN_APPLY_TRAINER].style = t.updateAvailable ? ButtonStyle::PrimaryGold : ButtonStyle::Normal;
                SetButtonTitleAndEnabled(ID_BTN_APPLY_TRAINER, hBtnApplyTrainer_, T(L"前往夸克网盘", L"Quark Drive"), !t.externalUrl.empty());
            } else {
                buttonMeta_[ID_BTN_APPLY_TRAINER].style = t.updateAvailable ? ButtonStyle::PrimaryGold : ButtonStyle::Normal;
                SetButtonTitleAndEnabled(ID_BTN_APPLY_TRAINER, hBtnApplyTrainer_, T(L"更新并重启", L"Update & Restart"), t.updateAvailable);
            }
            SetButtonTitleAndEnabled(ID_BTN_QQ_DOWNLOAD, hBtnQQDownload_, T(L"QQ 闪传", L"QQ File"), true);
            SetButtonTitleAndEnabled(ID_BTN_LINK_TRAINER, hBtnLinkTrainer_,
                                     useQuark ? T(L"复制网盘链接", L"Copy Quark URL") : T(L"GitHub Release", L"GitHub Release"), true);
        }

        // ZH Patch primary CTA + secondary link
        {
            const auto& z = updaterSnap_.zhPatch;
            const bool busy = IsChannelBusy(z.phase);
            if (z.phase == nrfw::UpdatePhase::UpToDate && !z.updateAvailable) {
                buttonMeta_[ID_BTN_APPLY_ZHPATCH].style = ButtonStyle::Normal;
                SetButtonTitleAndEnabled(ID_BTN_APPLY_ZHPATCH, hBtnApplyZh_, T(L"已是最新版", L"Up to Date"), false);
            } else if (busy) {
                buttonMeta_[ID_BTN_APPLY_ZHPATCH].style = ButtonStyle::Normal;
                SetButtonTitleAndEnabled(ID_BTN_APPLY_ZHPATCH, hBtnApplyZh_, UpdatePhaseBadge(z, isEn_), false);
            } else if (useQuark || !z.directDownloadReady) {
                buttonMeta_[ID_BTN_APPLY_ZHPATCH].style = z.updateAvailable ? ButtonStyle::PrimaryGold : ButtonStyle::Normal;
                SetButtonTitleAndEnabled(ID_BTN_APPLY_ZHPATCH, hBtnApplyZh_, T(L"前往夸克网盘", L"Quark Drive"), !z.externalUrl.empty());
            } else {
                buttonMeta_[ID_BTN_APPLY_ZHPATCH].style = z.updateAvailable ? ButtonStyle::PrimaryGold : ButtonStyle::Normal;
                const wchar_t* lbl = (z.zhUpdateKind == nrfw::ZhUpdateKind::JsonOnly)
                    ? T(L"立即热更新", L"Hot-Update JSON")
                    : T(L"更新汉化核心", L"Update ZH Patch");
                SetButtonTitleAndEnabled(ID_BTN_APPLY_ZHPATCH, hBtnApplyZh_, lbl, z.updateAvailable);
            }
            SetButtonTitleAndEnabled(ID_BTN_ZH_HOTRELOAD, hBtnZhHotReload_, T(L"F9 热重载", L"F9 Reload"), true);
            SetButtonTitleAndEnabled(ID_BTN_LINK_ZHPATCH, hBtnLinkZh_,
                                     useQuark ? T(L"复制网盘链接", L"Copy Quark URL") : T(L"汉化发布说明", L"ZH Releases"), true);
        }

        SetButtonTitleAndEnabled(ID_BTN_SAVE_GAME_DIR, hBtnSaveGameDir_, T(L"保存", L"Save"), true);
        SetButtonTitleAndEnabled(ID_BTN_REFRESH_LOCAL, hBtnRefreshLocal_, T(L"刷新", L"Refresh"), true);
        SetButtonTitleAndEnabled(ID_BTN_OPEN_WEB_STUDIO, hBtnOpenWebStudio_, T(L"打开网页端", L"Web Studio"), true);
        SetButtonTitleAndEnabled(ID_BTN_OPEN_LAN, hBtnOpenLan_, T(L"局域网伴侣", L"LAN Companion"), true);
        SetButtonTitleAndEnabled(ID_BTN_COPY_DIAG, hBtnCopyDiag_, T(L"复制诊断", L"Diagnostics"), true);
        SetButtonTitleAndEnabled(ID_BTN_EXPORT_LOG, hBtnExportLog_, T(L"导出日志", L"Export Log"), true);
        {
            const bool elevated = IsCurrentProcessElevated();
            const bool urgeAdmin = !elevated && !snapshot_.connected &&
                (snapshot_.attachError == nrfw::AttachError::OpenProcessAccessDenied ||
                 snapshot_.attachError == nrfw::AttachError::HandleStripped);
            const ButtonStyle wantStyle = urgeAdmin ? ButtonStyle::PrimaryGold : ButtonStyle::Normal;
            auto itAdmin = buttonMeta_.find(ID_BTN_RESTART_ADMIN);
            bool styleChanged = false;
            if (itAdmin != buttonMeta_.end() && itAdmin->second.style != wantStyle) {
                itAdmin->second.style = wantStyle;
                styleChanged = true;
            }
            SetButtonTitleAndEnabled(
                ID_BTN_RESTART_ADMIN, hBtnRestartAdmin_,
                elevated ? T(L"已管理员运行", L"Admin Active")
                         : T(L"管理员重启",   L"Run as Admin"),
                !elevated);
            if (styleChanged && hBtnRestartAdmin_) {
                InvalidateRect(hBtnRestartAdmin_, nullptr, FALSE);
            }
        }

        LayoutUpdaterActionButtons();
    }

    void RefreshClassGrid(const nrfw::LiveSnapshot& next) {
        for (size_t i = 0; i < kPlayableClassCount; ++i) {
            const int id = GridClass(i).classId;
            const auto* prev = snapshot_.FindClassInsight(id);
            const auto* curr = next.FindClassInsight(id);
            const bool had = snapshot_.inWorld && prev && prev->valid;
            const bool has = next.inWorld && curr && curr->valid;
            const bool tileChanged = had != has || (had && has &&
                (prev->discovered != curr->discovered || prev->currentPoints != curr->currentPoints));
            if (tileChanged && activeTab_ == ActiveTab::Core) InvalidateRect(hClassTiles_[i], nullptr, FALSE);
            if (i != selectedClassIndex_) continue;
            if (!had && has && GetFocus() != hEditClassInsight_ && GetWindowTextLengthW(hEditClassInsight_) == 0) {
                SetWindowTextW(hEditClassInsight_, std::to_wstring(curr->currentPoints).c_str());
            }
            const bool equippedChanged = (snapshot_.inWorld && snapshot_.activeClassId == id) !=
                                         (next.inWorld && next.activeClassId == id);
            if (activeTab_ == ActiveTab::Core && (tileChanged || equippedChanged ||
                (had && has && prev->totalPoints != curr->totalPoints))) {
                InvalidateRect(hwnd_, &layout_.classDetails, FALSE);
            }
        }
    }

    void InitQpcClock() noexcept {
        LARGE_INTEGER freq{};
        if (QueryPerformanceFrequency(&freq) && freq.QuadPart > 0) {
            qpcInvFreq_ = 1.0 / static_cast<double>(freq.QuadPart);
        } else {
            qpcInvFreq_ = 1e-7;
        }
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        qpcStart_ = now.QuadPart;
        lastFrameQpcSec_ = 0.0;
    }

    double NowQpcSeconds() const noexcept {
        if (qpcStart_ == 0) return 0.0;
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        return static_cast<double>(now.QuadPart - qpcStart_) * qpcInvFreq_;
    }

    void RefreshDisplayRefreshRate(bool invalidateVitals = true) noexcept {
        const DisplayRefreshInfo next = QueryWindowRefreshRate(hwnd_);
        const bool hzChanged = std::fabs(next.hz - displayRefresh_.hz) > 0.25 ||
                               next.dwmMatchesMonitor != displayRefresh_.dwmMatchesMonitor;
        displayRefresh_ = next;
        lastMonitor_ = next.monitor;
        if (hzChanged) {
            framePacer_.UpdateDisplayRefresh(displayRefresh_);
            if (invalidateVitals && hwnd_ && activeTab_ == ActiveTab::Core) {
                InvalidateRect(hwnd_, &layout_.vitalsCard, FALSE);
            }
        }
    }

    void NotifyUiInteraction(double burstSec = 0.55) noexcept {
        const double nowSec = NowQpcSeconds();
        animBurstUntilSec_ = std::max(animBurstUntilSec_, nowSec + burstSec);
        UpdatePacerState(nowSec);
    }

    void UpdatePacerState(double nowSec) noexcept {
        const bool minimized = (hwnd_ && IsIconic(hwnd_) != FALSE);
        const bool liveVisual = snapshot_.inWorld || snapshot_.demoMode || cliOpts_.demoMode;
        const bool finleyActive = IsWorldFinleyActive() &&
            (liveVisual || finleyWorldView_.IsMapMotionActive() ||
             finleyWorldView_.IsOffersScrollActive() || finleyWorldView_.IsDragging());
        const bool radarActive = IsWorldShortcutsActive() && liveVisual;
        const bool highHz = !minimized &&
            (nowSec < animBurstUntilSec_ ||
             finleyActive ||
             radarActive ||
             hasActiveTrailAnim_ ||
             hasActiveGridScroll_ ||
             hasActiveButtonAnim_);
        framePacer_.SetState(highHz, minimized);
    }

    void StepAnimations(float dt, double nowSec) {
        animSeconds_ += static_cast<double>(dt);

        // 1. Frame-rate-independent vital damage-delta trail easing
        auto updateTrail = [&](float cur, float maxVal, float& trail, float& holdSec) -> bool {
            const float target = (snapshot_.inWorld && maxVal > 0.0f) ? std::clamp(cur / maxVal, 0.0f, 1.0f) : 0.0f;
            if (target >= trail) {
                const bool changed = (std::fabs(trail - target) > 0.001f);
                trail = target;
                holdSec = 0.0f;
                return changed;
            }
            if (holdSec < 0.28f) {
                holdSec += dt;
                return true;
            }
            const float diff = trail - target;
            if (diff < 0.002f) {
                trail = target;
                return true;
            }
            trail = target + diff * std::exp(-4.8f * dt);
            return true;
        };
        const bool tHp  = updateTrail(snapshot_.hp, snapshot_.maxHp, hpTrailRatio_, hpTrailHoldSec_);
        const bool tSta = updateTrail(snapshot_.stamina, snapshot_.maxStamina, staminaTrailRatio_, staminaTrailHoldSec_);
        const bool tFoc = updateTrail(snapshot_.focus, snapshot_.maxFocus, focusTrailRatio_, focusTrailHoldSec_);
        hasActiveTrailAnim_ = tHp || tSta || tFoc;
        if (hasActiveTrailAnim_ && activeTab_ == ActiveTab::Core && hwnd_) {
            InvalidateRect(hwnd_, &layout_.vitalsCard, FALSE);
        }

        // 2. Smooth high-Hz inventory grid scrolling
        hasActiveGridScroll_ = false;
        if (activeTab_ == ActiveTab::Items && hInvGrid_) {
            const float diff = static_cast<float>(gridTargetScrollY_) - gridScrollYf_;
            if (std::fabs(diff) > 0.35f) {
                const float k = 1.0f - std::exp(-18.0f * dt);
                gridScrollYf_ += diff * k;
                hasActiveGridScroll_ = true;
            } else if (std::fabs(diff) > 0.001f) {
                gridScrollYf_ = static_cast<float>(gridTargetScrollY_);
            }
            const int nextScroll = static_cast<int>(std::lround(gridScrollYf_));
            if (nextScroll != gridScrollY_) {
                gridScrollY_ = nextScroll;
                SetScrollPos(hInvGrid_, SB_VERT, gridScrollY_, TRUE);
                InvalidateRect(hInvGrid_, nullptr, FALSE);
            }
        }

        // 3. Smooth hover & toggle switch knob easing for visible buttons
        hasActiveButtonAnim_ = false;
        const float btnAlpha = 1.0f - std::exp(-18.0f * dt);
        for (auto& kv : buttonMeta_) {
            auto& meta = kv.second;
            if (!meta.hwnd || !IsWindowVisible(meta.hwnd)) {
                meta.hoverProgress = meta.hovered ? 1.0f : 0.0f;
                meta.toggleProgress = meta.active ? 1.0f : 0.0f;
                meta.toggleProgressInit = true;
                continue;
            }
            bool btnDirty = false;
            const float targetHover = (meta.hovered && !meta.disabled) ? 1.0f : 0.0f;
            if (std::fabs(targetHover - meta.hoverProgress) > 0.008f) {
                meta.hoverProgress += (targetHover - meta.hoverProgress) * btnAlpha;
                if (std::fabs(targetHover - meta.hoverProgress) <= 0.008f) {
                    meta.hoverProgress = targetHover;
                } else {
                    hasActiveButtonAnim_ = true;
                }
                btnDirty = true;
            } else if (meta.hoverProgress != targetHover) {
                meta.hoverProgress = targetHover;
                btnDirty = true;
            }

            if (meta.style == ButtonStyle::ToggleTile) {
                const float targetToggle = meta.active ? 1.0f : 0.0f;
                if (!meta.toggleProgressInit) {
                    meta.toggleProgress = targetToggle;
                    meta.toggleProgressInit = true;
                } else if (std::fabs(targetToggle - meta.toggleProgress) > 0.008f) {
                    meta.toggleProgress += (targetToggle - meta.toggleProgress) * btnAlpha;
                    if (std::fabs(targetToggle - meta.toggleProgress) <= 0.008f) {
                        meta.toggleProgress = targetToggle;
                    } else {
                        hasActiveButtonAnim_ = true;
                    }
                    btnDirty = true;
                } else if (meta.toggleProgress != targetToggle) {
                    meta.toggleProgress = targetToggle;
                    btnDirty = true;
                }
            }
            if (btnDirty) {
                InvalidateRect(meta.hwnd, nullptr, FALSE);
            }
        }

        // 4. Tab-specific continuous high-Hz animations (strict sub-rect invalidation!)
        const bool liveVisual = snapshot_.inWorld || snapshot_.demoMode || cliOpts_.demoMode;
        if (IsWorldFinleyActive()) {
            bool mapDirty = false;
            bool offersDirty = false;
            finleyWorldView_.StepAnimation(dt, mapDirty, offersDirty);
            const RECT& mapRc = finleyWorldView_.GetMapCanvasRect();
            const bool mapRectReady = (mapRc.right > mapRc.left && mapRc.bottom > mapRc.top);
            if (mapDirty || liveVisual) {
                InvalidateRect(hwnd_, mapRectReady ? &mapRc : &layout_.finleyAreaRc, FALSE);
            }
            if (offersDirty) {
                const RECT& offRc = finleyWorldView_.GetOffersListRect();
                if (offRc.right > offRc.left && offRc.bottom > offRc.top) {
                    InvalidateRect(hwnd_, &offRc, FALSE);
                } else {
                    InvalidateRect(hwnd_, &layout_.finleyAreaRc, FALSE);
                }
            }
        } else if (IsWorldShortcutsActive()) {
            if (liveVisual) {
                InvalidateRect(hwnd_, &layout_.radarCardRc, FALSE);
            }
        }

        // 5. Status pill live breathing pulse (native Hz when active, low-power when idle)
        if (liveVisual && hwnd_) {
            if (nowSec - lastStatusPulseSec_ >= 0.032 || nowSec < animBurstUntilSec_ ||
                activeTab_ == ActiveTab::Finley) {
                lastStatusPulseSec_ = nowSec;
                InvalidateRect(hwnd_, &layout_.statusPill, FALSE);
            }
        }
    }

    void OnRenderFrame() {
        if (!hwnd_ || shutdownDone_) return;
        SyncNumpad(WantsNumpad());

        const double nowSec = NowQpcSeconds();
        const float dt = (lastFrameQpcSec_ > 0.0)
            ? std::clamp(static_cast<float>(nowSec - lastFrameQpcSec_), 0.0005f, 0.05f)
            : static_cast<float>(1.0 / std::max(30.0, displayRefresh_.hz));
        lastFrameQpcSec_ = nowSec;

        const bool minimized = (IsIconic(hwnd_) != FALSE);
        if (minimized) {
            if (nowSec - lastSnapshotPollSec_ >= 0.22) {
                PollAllSnapshots(false);
                lastSnapshotPollSec_ = nowSec;
            }
            UpdatePacerState(nowSec);
            return;
        }

        // Decouple engine snapshot polling (worker runs at 60Hz) from high-Hz UI rendering (up to 360Hz+)
        bool seqSupported = false;
        const uint64_t curSeq = QueryEngineSnapshotSeq(moonknightEngine_, seqSupported);
        const bool engineDirty = seqSupported
            ? (curSeq != lastEngineSnapshotSeq_ && (nowSec - lastSnapshotPollSec_) >= 0.014)
            : ((nowSec - lastSnapshotPollSec_) >= ((snapshot_.inWorld || IsWorldShortcutsActive()) ? 0.016 : 0.050));
        const bool updaterDue = (nowSec - lastUpdaterPollSec_) >= 0.20;
        if (engineDirty || updaterDue) {
            if (seqSupported && engineDirty) {
                lastEngineSnapshotSeq_ = curSeq;
            }
            PollAllSnapshots(updaterDue);
            if (engineDirty) lastSnapshotPollSec_ = nowSec;
            if (updaterDue)  lastUpdaterPollSec_ = nowSec;
        }

        StepAnimations(dt, nowSec);
        UpdatePacerState(nowSec);

        // With WS_CLIPCHILDREN the parent cannot paint the space occupied by
        // controls. Finish pending child paints before another radar/map tick
        // can dirty the parent again. Do not invalidate clean controls.
        RedrawWindow(hwnd_, nullptr, nullptr, RDW_UPDATENOW | RDW_ALLCHILDREN);
    }

    void PollAllSnapshots(bool includeUpdater = true) {
        const bool minimized = (hwnd_ && IsIconic(hwnd_) != FALSE);
        if (minimized && includeUpdater) {
            if ((++minimizedTickCounter_ & 3u) != 0u) {
                return; // throttle while minimized
            }
        }

        bool seqSupported = false;
        const uint64_t curEngineSeq = QueryEngineSnapshotSeq(moonknightEngine_, seqSupported);
        if (seqSupported) {
            lastEngineSnapshotSeq_ = curEngineSeq;
        }

        nrfw::LiveSnapshot next = moonknightEngine_.GetSnapshot();
        const bool worldChanged = next.worldRevision != snapshot_.worldRevision;
        if (worldChanged) {
            findSpot_ = -1;
            lastObservedFinleySpot_ = -99;
            finleyWorldView_.SelectFinleySpot(-1);
            CancelWorldDrag();
            finleyWorldView_.ResetSessionControls();
            if (cmdPalette_.IsOpen()) cmdPalette_.Close();
            SyncMapButtons();
            HideQuantityPopover();
            selectedBagRef_ = {};
            workingAffixes_.clear();
            workingAffixesDirty_ = awaitingAffixApplyResult_ = false;
            lastWorkingAffixSel_ = -1;
            selectedShortcutGuid_ = 0;
            selectedShortcutEntIdx_ = -1;
            lastSyncedGold_ = lastSyncedCrucible_ = lastSyncedCerimCore_ = -1;
            levelAutoSynced_ = classSelectionInitialized_ = false;
            // A focused editor must not retain a previous character's amount.
            for (HWND edit : {hEditLevel_, hEditCerimCore_, hEditActiveInsight_, hEditClassInsight_,
                              hEditGold_, hEditSilver_, hEditCopper_, hEditCrucible_}) {
                if (GetFocus() == edit) SetFocus(hwnd_);
                SetWindowTextW(edit, edit == hEditActiveInsight_ ? L"10000" : L"");
            }
        }

        if (!worldChanged && next.bagRevision != snapshot_.bagRevision && selectedBagRef_.Valid()) {
            const auto* oldItem = snapshot_.FindBagItem(selectedBagRef_);
            const auto* item = next.FindBagItem(selectedBagRef_);
            if (!item || !oldItem || item->itemGuid != oldItem->itemGuid) {
                HideQuantityPopover();
                workingAffixes_.clear();
                workingAffixesDirty_ = awaitingAffixApplyResult_ = false;
                lastWorkingAffixSel_ = -1;
            }
        }

        if (next.lastActionSeq != lastEngineActionSeq_ && !next.lastActionMessage.empty()) {
            lastEngineActionSeq_ = next.lastActionSeq;
            SetToast(next.lastActionMessage, next.lastActionSuccess);
            if (awaitingAffixApplyResult_) {
                awaitingAffixApplyResult_ = false;
                if (next.lastActionSuccess) {
                    workingAffixesDirty_ = false;
                }
            }
        }

        if (next.inWorld) {
            if (next.level >= nrfw::kMinLevel && next.level <= nrfw::kMaxLevel) {
                if (!levelAutoSynced_ && GetFocus() != hEditLevel_) {
                    SetWindowTextW(hEditLevel_, std::to_wstring(next.level).c_str());
                    levelAutoSynced_ = true;
                }
            }
            HWND focused = GetFocus();
            const int32_t safeGold = std::max<int32_t>(0, next.gold);
            if (focused != hEditGold_ && focused != hEditSilver_ && focused != hEditCopper_) {
                if (lastSyncedGold_ != safeGold) {
                    const int32_t g = safeGold / 10000;
                    const int32_t s = (safeGold % 10000) / 100;
                    const int32_t c = safeGold % 100;
                    SetWindowTextW(hEditGold_,   std::to_wstring(g).c_str());
                    SetWindowTextW(hEditSilver_, std::to_wstring(s).c_str());
                    SetWindowTextW(hEditCopper_, std::to_wstring(c).c_str());
                    lastSyncedGold_ = safeGold;
                }
            }
            const int32_t safeCrucible = std::max<int32_t>(0, next.crucibleCurrency);
            if (focused != hEditCrucible_) {
                if (lastSyncedCrucible_ != safeCrucible) {
                    SetWindowTextW(hEditCrucible_, std::to_wstring(safeCrucible).c_str());
                    lastSyncedCrucible_ = safeCrucible;
                }
            }
            if (next.hasCerimCore) {
                const int32_t safeCerim = std::max<int32_t>(0, next.cerimCoreCurrency);
                if (focused != hEditCerimCore_ && lastSyncedCerimCore_ != safeCerim) {
                    SetWindowTextW(hEditCerimCore_, std::to_wstring(safeCerim).c_str());
                    lastSyncedCerimCore_ = safeCerim;
                }
            } else {
                lastSyncedCerimCore_ = -1;
            }
            const float liveParry = std::clamp(next.qol.parryWindowMultiplier, 1.0f, 3.0f);
            if (!parryDragging_ && focused != hEditParryMult_ &&
                (lastSyncedParryMult_ < 0.0f || std::fabs(lastSyncedParryMult_ - liveParry) > 0.004f)) {
                SetWindowTextW(hEditParryMult_, FormatParryMultText(liveParry).c_str());
                lastSyncedParryMult_ = liveParry;
            }
        } else {
            levelAutoSynced_ = false;
            classSelectionInitialized_ = false;
            lastSyncedGold_ = -1;
            lastSyncedCrucible_ = -1;
            lastSyncedCerimCore_ = -1;
            if (!parryDragging_ && GetFocus() != hEditParryMult_ && std::fabs(lastSyncedParryMult_ - 1.0f) > 0.004f) {
                SetWindowTextW(hEditParryMult_, L"1.00");
                lastSyncedParryMult_ = 1.0f;
            }
        }

        SyncToggleButtonStates(next);

        // Strict per-region diffing so idle frames trigger ZERO repaints!
        auto q10 = [](float v) -> int { return static_cast<int>(std::lround(v * 10.0f)); };
        const bool simBridgeChanged = (next.simBridgeReady != snapshot_.simBridgeReady);
        const bool attachDiagChanged =
            (next.attachError != snapshot_.attachError) ||
            (next.lastAttachWin32Error != snapshot_.lastAttachWin32Error) ||
            (next.blockedPid != snapshot_.blockedPid) ||
            (next.candidatePidCount != snapshot_.candidatePidCount) ||
            (next.processElevated != snapshot_.processElevated) ||
            (next.seDebugEnabled != snapshot_.seDebugEnabled) ||
            (next.unityWindowFound != snapshot_.unityWindowFound) ||
            (next.discoveredExeName != snapshot_.discoveredExeName);
        const bool permChanged =
            (next.writeAllowed != snapshot_.writeAllowed) ||
            (next.realmWriteAllowed != snapshot_.realmWriteAllowed) ||
            (next.accessMode != snapshot_.accessMode) ||
            (next.riskModeActive != snapshot_.riskModeActive) ||
            (next.readOnlyForced != snapshot_.readOnlyForced);
        const bool statusChanged = worldChanged || permChanged || next.statusMessage != snapshot_.statusMessage ||
            (next.connected != snapshot_.connected) ||
            (next.inWorld != snapshot_.inWorld) ||
            (next.pid != snapshot_.pid) ||
            (next.hasVerifiedFrame != snapshot_.hasVerifiedFrame) ||
            (next.hasPredictedFrame != snapshot_.hasPredictedFrame) ||
            attachDiagChanged ||
            simBridgeChanged;

        const bool vitalsChanged =
            (next.inWorld != snapshot_.inWorld) ||
            (attachDiagChanged && !next.inWorld) ||
            (q10(next.hp) != q10(snapshot_.hp)) ||
            (q10(next.maxHp) != q10(snapshot_.maxHp)) ||
            (q10(next.stamina) != q10(snapshot_.stamina)) ||
            (q10(next.maxStamina) != q10(snapshot_.maxStamina)) ||
            (q10(next.focus) != q10(snapshot_.focus)) ||
            (q10(next.maxFocus) != q10(snapshot_.maxFocus));

        const bool combatChanged =
            (next.inWorld != snapshot_.inWorld) ||
            (next.combat.available != snapshot_.combat.available) ||
            (q10(next.combat.armor) != q10(snapshot_.combat.armor)) ||
            (q10(next.combat.damageReduction) != q10(snapshot_.combat.damageReduction)) ||
            (q10(next.combat.poise) != q10(snapshot_.combat.poise)) ||
            (q10(next.combat.maxPoise) != q10(snapshot_.combat.maxPoise)) ||
            (q10(next.combat.equipLoadRatio * 100.0f) != q10(snapshot_.combat.equipLoadRatio * 100.0f)) ||
            (next.combat.weightClass != snapshot_.combat.weightClass) ||
            (next.combat.weightClassValid != snapshot_.combat.weightClassValid) ||
            (q10(next.combat.critChancePct) != q10(snapshot_.combat.critChancePct)) ||
            (q10(next.combat.critMultiplier * 10.0f) != q10(snapshot_.combat.critMultiplier * 10.0f)) ||
            (next.qol.infinitePoise != snapshot_.qol.infinitePoise);

        const bool qolChanged =
            (next.qol.infinitePoise != snapshot_.qol.infinitePoise) ||
            (next.qol.infinitePoiseAvailable != snapshot_.qol.infinitePoiseAvailable) ||
            (next.qol.ignoreItemReqs != snapshot_.qol.ignoreItemReqs) ||
            (next.qol.ignoreItemReqsAvailable != snapshot_.qol.ignoreItemReqsAvailable) ||
            (next.qol.forceTornDrops != snapshot_.qol.forceTornDrops) ||
            (next.qol.forceTornDropsAvailable != snapshot_.qol.forceTornDropsAvailable) ||
            (next.qol.losslessFishing != snapshot_.qol.losslessFishing) ||
            (next.qol.losslessFishingAvailable != snapshot_.qol.losslessFishingAvailable) ||
            (next.qol.rareOnlyFishing != snapshot_.qol.rareOnlyFishing) ||
            (next.qol.rareOnlyFishingAvailable != snapshot_.qol.rareOnlyFishingAvailable) ||
            (next.qol.instagib != snapshot_.qol.instagib) ||
            (next.qol.instagibAvailable != snapshot_.qol.instagibAvailable) ||
            (next.qol.weightless != snapshot_.qol.weightless) ||
            (next.qol.weightlessAvailable != snapshot_.qol.weightlessAvailable) ||
            (q10(next.qol.parryWindowMultiplier * 10.0f) != q10(snapshot_.qol.parryWindowMultiplier * 10.0f)) ||
            (next.qol.parryWindowAvailable != snapshot_.qol.parryWindowAvailable) ||
            (next.qol.gatherDropMultiplier != snapshot_.qol.gatherDropMultiplier) ||
            (next.qol.gatherDropAvailable != snapshot_.qol.gatherDropAvailable) ||
            (next.qol.expMultiplier != snapshot_.qol.expMultiplier) ||
            (next.qol.expMultiplierAvailable != snapshot_.qol.expMultiplierAvailable) ||
            (next.qol.insightMultiplier != snapshot_.qol.insightMultiplier) ||
            (next.qol.insightMultiplierAvailable != snapshot_.qol.insightMultiplierAvailable);

        const bool loadoutStateChanged =
            worldChanged ||
            (next.inWorld != snapshot_.inWorld) ||
            (next.realmWriteAllowed != snapshot_.realmWriteAllowed) ||
            (next.loadoutsAvailable != snapshot_.loadoutsAvailable) ||
            (next.inCombat != snapshot_.inCombat) ||
            (next.activeClassId != snapshot_.activeClassId) ||
            (next.bagRevision != snapshot_.bagRevision) ||
            (next.equippedCores != snapshot_.equippedCores) ||
            (next.utilityRunes != snapshot_.utilityRunes) ||
            (next.classTraits != snapshot_.classTraits);

        const bool finleyPanelChanged =
            (next.inWorld != snapshot_.inWorld) ||
            (next.realmWriteAllowed != snapshot_.realmWriteAllowed) ||
            (next.finley.state != snapshot_.finley.state) ||
            (next.finley.activeSpotIndex != snapshot_.finley.activeSpotIndex) ||
            (next.finley.dailyResetSecondsRemaining != snapshot_.finley.dailyResetSecondsRemaining) ||
            (next.finley.canRestock != snapshot_.finley.canRestock) ||
            (next.vendorsCanRestock != snapshot_.vendorsCanRestock) ||
            (next.realmTime.paused != snapshot_.realmTime.paused) ||
            (q10(next.realmTime.normalizedTime * 100.0f) != q10(snapshot_.realmTime.normalizedTime * 100.0f)) ||
            (next.weather.available != snapshot_.weather.available) ||
            (next.weather.writable != snapshot_.weather.writable) ||
            (next.weather.dynamicEnabled != snapshot_.weather.dynamicEnabled) ||
            (next.weather.presetId != snapshot_.weather.presetId) ||
            (next.pestilence.available != snapshot_.pestilence.available) ||
            (next.pestilence.outbreakActive != snapshot_.pestilence.outbreakActive) ||
            (next.pestilence.cleanseAvailable != snapshot_.pestilence.cleanseAvailable) ||
            (next.pestilence.activeOutbreakCount != snapshot_.pestilence.activeOutbreakCount) ||
            (next.pestilence.globalPlagueLevel != snapshot_.pestilence.globalPlagueLevel) ||
            (next.whispersRevision != snapshot_.whispersRevision);

        const bool levelChanged =
            (next.inWorld != snapshot_.inWorld) ||
            (next.level != snapshot_.level) ||
            (next.experience != snapshot_.experience) ||
            (next.hasCerimCore != snapshot_.hasCerimCore) ||
            (next.cerimCoreCurrency != snapshot_.cerimCoreCurrency);

        const auto* prevAct = snapshot_.FindClassInsight(snapshot_.activeClassId);
        const auto* nextAct = next.FindClassInsight(next.activeClassId);
        const bool activeBannerChanged =
            (next.inWorld != snapshot_.inWorld) ||
            (next.activeClassId != snapshot_.activeClassId) ||
            ((prevAct != nullptr) != (nextAct != nullptr)) ||
            (prevAct && nextAct && (prevAct->valid != nextAct->valid ||
                                    prevAct->currentPoints != nextAct->currentPoints ||
                                    prevAct->totalPoints != nextAct->totalPoints));

        RefreshClassGrid(next);
        const bool inWorldChanged = worldChanged || (next.inWorld != snapshot_.inWorld);
        const bool bagChanged  = (next.bagRevision != snapshot_.bagRevision) ||
                                 (bagFilterTab_ == BagFilterTab::Worn &&
                                  (next.activeHandIndex != snapshot_.activeHandIndex ||
                                   next.activeOffhandIndex != snapshot_.activeOffhandIndex)) ||
                                 inWorldChanged ||
                                 (next.itemTablesReady != snapshot_.itemTablesReady);
        auto q100 = [](float v) -> int {
            return std::isfinite(v) ? static_cast<int>(std::lround(v * 100.0f)) : 0;
        };
        const bool heroPosChanged =
            (next.heroPosValid != snapshot_.heroPosValid) ||
            (q10(next.heroPosX) != q10(snapshot_.heroPosX)) ||
            (q10(next.heroPosY) != q10(snapshot_.heroPosY)) ||
            (q10(next.heroPosZ) != q10(snapshot_.heroPosZ)) ||
            (next.heroYawValid != snapshot_.heroYawValid) ||
            (q100(next.heroYaw) != q100(snapshot_.heroYaw));
        const bool shortcutsListChanged =
            (next.shortcutsRevision != snapshot_.shortcutsRevision) ||
            (next.shortcutBridgeReady != snapshot_.shortcutBridgeReady) ||
            (next.realmWriteAllowed != snapshot_.realmWriteAllowed) ||
            inWorldChanged;
        const bool shortcutsRefreshStateChanged =
            (QueryShortcutsRefreshing(next) != QueryShortcutsRefreshing(snapshot_)) ||
            (QueryShortcutsScanSeq(next) != QueryShortcutsScanSeq(snapshot_));
        const bool recipeBusyChanged = (next.unlockRecipesInFlight != snapshot_.unlockRecipesInFlight);
        const bool recipeChanged = inWorldChanged || recipeBusyChanged ||
                                   (next.hasRecipeProgress != snapshot_.hasRecipeProgress) ||
                                   (next.learnedRecipeCount != snapshot_.learnedRecipeCount) ||
                                   (next.totalScribeRecipeCount != snapshot_.totalScribeRecipeCount);
        if (worldChanged || snapshot_.pendingToggleMask != next.pendingToggleMask ||
            snapshot_.predictionLead != next.predictionLead || snapshot_.rosterPending != next.rosterPending ||
            qolChanged || (coreSubTab_ == CoreSubTab::Loadouts && loadoutStateChanged)) {
            InvalidateRect(hwnd_, &layout_.togglesCard, FALSE);
        }
        if (worldChanged) {
            rateDragIdx_ = -1;
        }
        const bool forgeBudgetChanged =
            (next.heroActiveModifierCount != snapshot_.heroActiveModifierCount) ||
            (next.heroPassiveRuneModCount != snapshot_.heroPassiveRuneModCount);
        snapshot_ = std::move(next);
        if (activeTab_ == ActiveTab::Forge && (bagChanged || permChanged || simBridgeChanged || forgeBudgetChanged)) forge_.Sync();
        for (int row = 0; row < 3; ++row) {
            HWND edit = hRateEdits_[row];
            if (!edit) continue;
            const bool enabled = IsRateRowAvailable(row);
            if (worldChanged || !enabled || (rateDragIdx_ != row && !SendMessageW(edit, EM_GETMODIFY, 0, 0)))
                SetRateEditValue(row, GetLiveRateValue(row));
            if (IsWindowEnabled(edit) != enabled) EnableWindow(edit, enabled);
        }
        {
            const bool anyRateBoosted =
                snapshot_.qol.gatherDropMultiplier > nrfw::kMinGatherDropMultiplier ||
                snapshot_.qol.expMultiplier > 1.0f ||
                snapshot_.qol.insightMultiplier > 1.0f;
            auto& rm = buttonMeta_[ID_CORE_RATES];
            if (rm.badgeDot != anyRateBoosted) {
                rm.badgeDot = anyRateBoosted;
                if (hCoreRates_) InvalidateRect(hCoreRates_, nullptr, FALSE);
            }
        }
        finleyWorldView_.UpdateHeroPose(snapshot_);
        if (snapshot_.inWorld && !classSelectionInitialized_ && GetFocus() != hEditClassInsight_) {
            SelectActiveClass();
        }
        if (qolChanged || worldChanged) SyncExtraButtons();
        if (loadoutStateChanged) SyncLoadoutButtons();
        if (activeTab_ == ActiveTab::Core && coreSubTab_ == CoreSubTab::Loadouts) {
            PollLoadoutsDiskChange();
        }
        if (worldChanged || permChanged) SyncEditPermissions();
        if (hEditParryMult_) {
            const BOOL enableParry = (snapshot_.realmWriteAllowed && snapshot_.qol.parryWindowAvailable) ? TRUE : FALSE;
            if (IsWindowEnabled(hEditParryMult_) != enableParry) {
                EnableWindow(hEditParryMult_, enableParry);
            }
        }
#ifdef NRFW_COOP_SYNC_PROTO
        if (hLblCoopSync_) {
            std::wstring st = !snapshot_.coopSyncReady ? L"OFF"
                : snapshot_.coopSyncSelfTest == 1 ? L"OK"
                : snapshot_.coopSyncSelfTest == 0 ? L"WAIT"
                : (L"ERR(" + std::to_wstring(snapshot_.coopSyncSelfTest) + L")");
            std::wstring status = L"ST=" + st
                + L" W=" + std::to_wstring(snapshot_.coopSyncWireBytes)
                + L"/" + std::to_wstring(snapshot_.coopSyncMaxBytes)
                + L" TX=" + std::to_wstring(snapshot_.coopSyncTxCount)
                + L" RX=" + std::to_wstring(snapshot_.coopSyncRxCount)
                + L" T=" + std::to_wstring(snapshot_.coopSyncLastRxTick)
                + L" P" + (snapshot_.coopSyncLastRxSender > 0 ? std::to_wstring(snapshot_.coopSyncLastRxSender) : L"-");
            if (status != lastCoopSyncStatusText_) {
                lastCoopSyncStatusText_ = std::move(status);
                SetWindowTextW(hLblCoopSync_, lastCoopSyncStatusText_.c_str());
            }
        }
        if (hBtnCoopSyncPing_) {
            const std::wstring pingLabel = T(L"双端同帧 Ping", L"Sync Ping");
            auto it = buttonMeta_.find(ID_BTN_COOP_SYNC_PING);
            if (it != buttonMeta_.end() && it->second.title != pingLabel) {
                it->second.title = pingLabel;
                InvalidateRect(hBtnCoopSyncPing_, nullptr, FALSE);
            }
        }
#endif

        // One-time actionable attach-error toast (deduped until reconnect or error/PID changes)
        if (snapshot_.connected) {
            lastNotifiedAttachError_ = nrfw::AttachError::None;
            lastNotifiedBlockedPid_ = 0;
            lastNotifiedUnityWindowHint_ = false;
        } else if (snapshot_.attachError == nrfw::AttachError::OpenProcessAccessDenied ||
                   snapshot_.attachError == nrfw::AttachError::HandleStripped) {
            if (lastNotifiedAttachError_ != snapshot_.attachError ||
                lastNotifiedBlockedPid_ != snapshot_.blockedPid) {
                lastNotifiedAttachError_ = snapshot_.attachError;
                lastNotifiedBlockedPid_ = snapshot_.blockedPid;
                if (!snapshot_.processElevated) {
                    SetToast(
                        T(L"访问游戏进程被拒：请前往「检测升级」点击「以管理员重启」（或右键以管理员身份运行）",
                          L"Game access denied — open Updates tab and click 'Restart as Admin' (or run as Administrator)"),
                        false);
                } else {
                    SetToast(
                        T(L"管理员权限仍被拒绝(E5/句柄拦截)：多为杀软内核防护(360核晶/电脑管家/火绒/卡巴斯基)或后台反作弊(如 ACE SGuard64)拦截，请将本目录加入信任区",
                          L"Access denied even as Admin (E5/stripped handle): likely kernel AV or background anti-cheat (e.g. ACE SGuard64) — whitelist this folder"),
                        false);
                }
            }
        } else if (snapshot_.attachError == nrfw::AttachError::ProcessNotFound &&
                   snapshot_.unityWindowFound && !snapshot_.discoveredExeName.empty()) {
            if (!lastNotifiedUnityWindowHint_) {
                lastNotifiedUnityWindowHint_ = true;
                SetToast(
                    isEn_
                        ? (L"Unity window detected (" + snapshot_.discoveredExeName + L") — open Updates -> Copy Diagnostics")
                        : (L"检测到游戏窗口 (" + snapshot_.discoveredExeName + L") 但进程未附加，请到「检测升级」复制诊断信息反馈"),
                    false);
            }
        }

        if (bagChanged) {
            const nrfw::ItemRefHandle prevSelected = selectedBagRef_;
            RebuildBagFilter();
            if (selectedBagRef_ == prevSelected) {
                LoadSelectedBagItemIntoEditors(true);
            }
        }
        if (inWorldChanged) selectedShortcutGuid_ = 0;
        if (shortcutsListChanged && IsWorldShortcutsActive()) {
            RebuildShortcutFilter();
        } else if (shortcutsRefreshStateChanged && IsWorldShortcutsActive()) {
            SyncShortcutButtons();
        }
        if (simBridgeChanged || inWorldChanged || recipeBusyChanged) {
            UpdateSpawnerControlsForSelection();
        }

        bool updChanged = false;
        if (includeUpdater) {
            nrfw::UpdaterSnapshot nextUpd = venompoolUpdater_.GetSnapshot();
            if (nextUpd.trainer.statusSeq != lastTrainerUpdSeq_ && !nextUpd.trainer.statusMessage.empty()) {
                lastTrainerUpdSeq_ = nextUpd.trainer.statusSeq;
                SetToast(std::wstring(T(L"[修改器升级] ", L"[Trainer Update] ")) + nextUpd.trainer.statusMessage,
                         nextUpd.trainer.lastSuccess);
            }
            if (nextUpd.zhPatch.statusSeq != lastZhUpdSeq_ && !nextUpd.zhPatch.statusMessage.empty()) {
                lastZhUpdSeq_ = nextUpd.zhPatch.statusSeq;
                SetToast(std::wstring(T(L"[汉化包升级] ", L"[ZH Patch] ")) + nextUpd.zhPatch.statusMessage,
                         nextUpd.zhPatch.lastSuccess);
            }

            updChanged =
                (nextUpd.trainer.statusSeq != updaterSnap_.trainer.statusSeq) ||
                (nextUpd.trainer.phase != updaterSnap_.trainer.phase) ||
                (nextUpd.trainer.progressPercent != updaterSnap_.trainer.progressPercent) ||
                (nextUpd.trainer.githubReachable != updaterSnap_.trainer.githubReachable) ||
                (nextUpd.trainer.directDownloadReady != updaterSnap_.trainer.directDownloadReady) ||
                (nextUpd.trainer.updateAvailable != updaterSnap_.trainer.updateAvailable) ||
                (nextUpd.zhPatch.statusSeq != updaterSnap_.zhPatch.statusSeq) ||
                (nextUpd.zhPatch.phase != updaterSnap_.zhPatch.phase) ||
                (nextUpd.zhPatch.progressPercent != updaterSnap_.zhPatch.progressPercent) ||
                (nextUpd.zhPatch.githubReachable != updaterSnap_.zhPatch.githubReachable) ||
                (nextUpd.zhPatch.directDownloadReady != updaterSnap_.zhPatch.directDownloadReady) ||
                (nextUpd.zhPatch.updateAvailable != updaterSnap_.zhPatch.updateAvailable) ||
                (nextUpd.effectiveRoute != updaterSnap_.effectiveRoute) ||
                (nextUpd.config.updateSource != updaterSnap_.config.updateSource) ||
                (nextUpd.gameRunning != updaterSnap_.gameRunning) ||
                (nextUpd.detectedGameDir != updaterSnap_.detectedGameDir);
            updaterSnap_ = std::move(nextUpd);
            if (titleShowsUpdate_ != updaterSnap_.trainer.updateAvailable) {
                RefreshWindowTitle();
            }
            if (updChanged || attachDiagChanged || statusChanged) {
                SyncUpdaterButtons();
            }
            if (updaterSnap_.trainer.selfUpdateRestartPending && !selfUpdateExitArmed_) {
                selfUpdateExitArmed_ = true;
                SetTimer(hwnd_, kSelfUpdateExitTimerId, 450, nullptr);
            }
            if (updaterSnap_.zhPatch.waitingForGameClose && !hZhDllDlg_ && activeTab_ == ActiveTab::Updates) {
                ShowZhDllUpdateDialog();
            }
            if (hZhDllDlg_) {
                RefreshZhDllModalState();
            }
            if (activeTab_ == ActiveTab::Updates && updChanged) {
                InvalidateRect(hwnd_, &layout_.updTopBarRc, FALSE);
            }
        }

        UpdateShortcutsScanState();
        SyncLanStatusButton();
        if (hLanDlg_) {
            const bool runningNow = remoteServer_.IsRunning();
            const bool mdnsNow = remoteServer_.IsMdnsRunning();
            const int clientsNow = remoteServer_.GetActiveClientCount();
            const std::string urlNow = runningNow ? remoteServer_.GetConnectUrl() : std::string{};
            if (runningNow != lastRemoteRunning_ || mdnsNow != lastRemoteMdns_ || clientsNow != lastRemoteClients_ || urlNow != lastRemoteUrl_) {
                RefreshLanDialogState(false);
            }
        }

        if (minimized) return;

        // Delight #2: Finley arrival celebratory toast when spot index changes
        if (lastObservedFinleySpot_ == -99 && snapshot_.inWorld) {
            lastObservedFinleySpot_ = snapshot_.finley.activeSpotIndex;
        } else if (snapshot_.inWorld && snapshot_.finley.state == nrfw::FinleyState::ActiveAtSpot &&
                   snapshot_.finley.activeSpotIndex >= 0 && snapshot_.finley.activeSpotIndex < 7 &&
                   snapshot_.finley.activeSpotIndex != lastObservedFinleySpot_) {
            lastObservedFinleySpot_ = snapshot_.finley.activeSpotIndex;
            size_t fc = 0;
            if (const auto* fsp = nrfw::GetFinleySpots(&fc); fsp && static_cast<size_t>(lastObservedFinleySpot_) < fc) {
                const auto& sp = fsp[static_cast<size_t>(lastObservedFinleySpot_)];
                SetToast((isEn_ ? L"★ Finley arrived at " : L"★ 芬利已现身于 ") +
                         std::wstring(isEn_ ? sp.nameEn : sp.nameZh) +
                         L" (" + std::wstring(isEn_ ? sp.regionEn : sp.regionZh) + L")", true);
            }
        }

        // Keep live nav tab badge dot synced for merged World & Nav tab
        const bool nextFinleyDot = (snapshot_.finley.state == nrfw::FinleyState::ActiveAtSpot) || (shortcutClosedInRadius_ > 0);
        if (buttonMeta_[ID_TAB_FINLEY].badgeDot != nextFinleyDot) {
            buttonMeta_[ID_TAB_FINLEY].badgeDot = nextFinleyDot;
            if (hTabFinley_) InvalidateRect(hTabFinley_, nullptr, FALSE);
        }

        if (statusChanged) {
            InvalidateRect(hwnd_, &layout_.statusPill, FALSE);
        }
        if (activeTab_ == ActiveTab::Core) {
            if (vitalsChanged) {
                InvalidateRect(hwnd_, &layout_.vitalsCard, FALSE);
                NotifyUiInteraction(0.8);
            }
            if (combatChanged)       InvalidateRect(hwnd_, &layout_.combatStripCard, FALSE);
            if (levelChanged)        InvalidateRect(hwnd_, &layout_.levelCard, FALSE);
            if (activeBannerChanged) InvalidateRect(hwnd_, &layout_.activeBanner, FALSE);
        } else if (IsWorldFinleyActive()) {
            if (finleyPanelChanged) {
                InvalidateRect(hwnd_, &layout_.finleyAreaRc, FALSE);
            } else if (heroPosChanged) {
                const RECT& mapRc = finleyWorldView_.GetMapCanvasRect();
                if (mapRc.right > mapRc.left && mapRc.bottom > mapRc.top) {
                    InvalidateRect(hwnd_, &mapRc, FALSE);
                } else {
                    InvalidateRect(hwnd_, &layout_.finleyAreaRc, FALSE);
                }
            }
        } else if (IsWorldShortcutsActive()) {
            if (shortcutsListChanged) {
                InvalidateRect(hwnd_, &layout_.shortcutFilterCard, FALSE);
                InvalidateRect(hwnd_, &layout_.shortcutListCard, FALSE);
                InvalidateRect(hListShortcuts_, nullptr, FALSE);
                InvalidateRect(hwnd_, &layout_.shortcutActionCard, FALSE);
                InvalidateRect(hwnd_, &layout_.radarCardRc, FALSE);
                SyncMapButtons();
            } else if (heroPosChanged) {
                InvalidateRect(hwnd_, &layout_.shortcutFilterCard, FALSE);
                InvalidateRect(hwnd_, &layout_.radarCardRc, FALSE);
            }
            if (finleyPanelChanged) {
                RECT leftBodyRc{}, rightRc{}, stripRc{};
                finleyWorldView_.GetMainRegionRects(dpi_, S(40), leftBodyRc, rightRc, stripRc);
                InvalidateRect(hwnd_, &stripRc, FALSE);
            }
        } else if (activeTab_ == ActiveTab::Items && (bagChanged || simBridgeChanged || recipeChanged)) {
            if (bagChanged) {
                InvalidateRect(hInvGrid_, nullptr, FALSE);
                InvalidateRect(hwnd_, &layout_.heroCard, FALSE);
            }
            if (recipeChanged) {
                InvalidateRect(hwnd_, &layout_.scribeBar, FALSE);
            }
            if (bagChanged || simBridgeChanged) {
                InvalidateRect(hwnd_, &layout_.rightDetailCard, FALSE);
            }
        } else if (activeTab_ == ActiveTab::Updates && updChanged) {
            InvalidateRect(hwnd_, &layout_.trainerUpdCard, FALSE);
            InvalidateRect(hwnd_, &layout_.zhUpdCard, FALSE);
            InvalidateRect(hwnd_, &layout_.configCard, FALSE);
        }
    }

    void SyncEditPermissions() {
        // Leave selection, filters, refresh, LAN and updater actions available.
        for (int id : {ID_TOGGLE_HP, ID_TOGGLE_STAMINA, ID_TOGGLE_FOCUS, ID_TOGGLE_INVINCIBLE,
                       ID_TOGGLE_INVISIBLE, ID_TOGGLE_DURABILITY, ID_BTN_LEVEL_APPLY, ID_BTN_LEVEL_DEC1,
                       ID_BTN_LEVEL_INC1, ID_BTN_LEVEL_INC5, ID_BTN_LEVEL_MAX, ID_BTN_CERIM_APPLY,
                       ID_BTN_CERIM_DEC1, ID_BTN_CERIM_INC1, ID_BTN_CERIM_INC5, ID_BTN_CERIM_INC10,
                       ID_BTN_CERIM_UNLOCK_ALL,
                       ID_BTN_ACTIVE_SET, ID_BTN_ACTIVE_ADD1K, ID_BTN_ACTIVE_ADD10K, ID_BTN_ACTIVE_MAX,
                       ID_BTN_CLASS_SET, ID_BTN_CLASS_ADD1K, ID_BTN_CLASS_ADD10K, ID_BTN_CLASS_MAX,
                       ID_BTN_ALL_ADD10K, ID_BTN_UNLOCK_ALL, ID_BTN_GOLD_SET, ID_BTN_GOLD_ADD10G,
                       ID_BTN_GOLD_ADD100G, ID_BTN_CRUCIBLE_SET, ID_BTN_ITEM_STATS_APPLY,
                       ID_BTN_POT_APPLY, ID_BTN_ITEM_GEMS3, ID_BTN_TRANSFORM_ITEM, ID_BTN_AFFIX_APPLY}) {
            auto it = buttonMeta_.find(id);
            if (it != buttonMeta_.end())
                SetButtonTitleAndEnabled(id, GetDlgItem(hwnd_, id), it->second.title, snapshot_.writeAllowed);
        }
        if (hBtnItemRepair_) {
            EnableWindow(hBtnItemRepair_, (snapshot_.inWorld && snapshot_.writeAllowed) ? TRUE : FALSE);
        }
        SyncLoadoutButtons();
    }

    bool CanEditHero() {
        if (snapshot_.writeAllowed) return true;
        SetToast(snapshot_.statusMessage, false);
        return false;
    }

    void ToggleFeature(int controlId) {
        if (!CanEditHero()) return;
        // Use the same revision for the decision and the request. A pending
        // request may be cancelled with the same key before it is observed.
        const auto latest = moonknightEngine_.GetSnapshot();
        if (latest.worldRevision != snapshot_.worldRevision) {
            SetToast(T(L"会话已切换，请重新确认", L"Session changed. Check your character."), false);
            return;
        }
        auto logToggle = [&](const wchar_t* label, bool target) {
            moonknightEngine_.AppendDiagnosticLog(
                "UI", "INFO",
                std::wstring(L"Toggle ") + label + (target ? L" -> ON" : L" -> OFF"));
        };
        switch (controlId) {
            case ID_TOGGLE_HP:
                logToggle(L"F1 LockHP", !latest.lockHp);
                if (!moonknightEngine_.SetLockHp(latest.worldRevision, !latest.lockHp)) return;
                break;
            case ID_TOGGLE_STAMINA:
                logToggle(L"F2 LockStamina", !latest.lockStamina);
                if (!moonknightEngine_.SetLockStamina(latest.worldRevision, !latest.lockStamina)) return;
                break;
            case ID_TOGGLE_FOCUS:
                logToggle(L"F3 InfiniteFocus", !latest.infiniteFocus);
                if (!moonknightEngine_.SetInfiniteFocus(latest.worldRevision, !latest.infiniteFocus)) return;
                break;
            case ID_TOGGLE_INVINCIBLE:
                logToggle(L"F4 Invincible", !latest.invincible);
                if (!moonknightEngine_.SetInvincible(latest.worldRevision, !latest.invincible)) return;
                break;
            case ID_TOGGLE_INVISIBLE:
                logToggle(L"F5 Invisible", !latest.invisible);
                if (!moonknightEngine_.SetInvisible(latest.worldRevision, !latest.invisible)) return;
                break;
            case ID_TOGGLE_DURABILITY:
                logToggle(L"F6 InfiniteDurability", !latest.infiniteDurability);
                if (!moonknightEngine_.SetInfiniteDurability(latest.worldRevision, !latest.infiniteDurability)) return;
                break;
            case ID_TOGGLE_FREE_UPGRADES: {
                if (latest.freeUpgradesRestorePending) {
                    SetToast(T(L"F7 还原未完成，请暂停交易。若持续失败，请重启游戏。",
                               L"F7 restoration pending. Pause purchases and restart the game if this persists."), false);
                    break;
                }
                if (!latest.freeUpgradesAvailable && !latest.freeUpgrades && !latest.freeUpgradesStarting) {
                    SetToast(latest.freeUpgradesUnsupportedBuild
                        ? T(L"F7 暂不支持当前游戏版本，升级、附魔和建造仍会收费。",
                            L"F7 does not support this game build. Normal costs still apply.")
                        : T(L"F7 暂不可用，请进入受支持的离线单人王国",
                            L"F7 unavailable. Enter a supported offline realm."), false);
                    break;
                }
                const bool target = !latest.freeUpgrades && !latest.freeUpgradesStarting;
                logToggle(L"F7 FreeUpgrades", target);
                // The engine reports the result once the game state has been checked.
                if (!moonknightEngine_.SetFreeUpgrades(latest.worldRevision, target)) return;
                break;
            }
            default:
                break;
        }
        PollAllSnapshots();
    }

    void ApplyTargetLevel(int32_t level) {
        level = std::clamp(level, nrfw::kMinLevel, nrfw::kMaxLevel);
        std::wstring lvStr = std::to_wstring(level);
        SetWindowTextW(hEditLevel_, lvStr.c_str());

        if (!snapshot_.inWorld) {
            SetToast(T(L"请先进入游戏世界后再修改角色等级", L"Enter the game world before editing level"), false);
            return;
        }
        if (!moonknightEngine_.RequestSetLevel(snapshot_.worldRevision, level)) return;
        SetToast(isEn_ ? (L"Requested character level -> Lv." + lvStr)
                       : (L"已请求将角色等级设为 Lv." + lvStr), true);
    }

    void ApplyTargetCerimCore(int32_t amount) {
        amount = std::clamp(amount, 0, nrfw::kMaxCerimCoreCurrency);
        std::wstring valStr = std::to_wstring(amount);
        SetWindowTextW(hEditCerimCore_, valStr.c_str());
        lastSyncedCerimCore_ = -1;

        if (!snapshot_.inWorld) {
            SetToast(T(L"请先进入游戏世界后再修改塞利姆核心", L"Enter the game world before editing Cerim Cores"), false);
            return;
        }
        if (!moonknightEngine_.RequestSetCerimCoreCurrency(snapshot_.worldRevision, amount)) return;
        SetToast(isEn_ ? (L"Requested Cerim Cores -> " + valStr)
                       : (L"已请求将塞利姆核心设为 " + valStr), true);
    }

    void ApplyCerimCoreDelta(int32_t delta) {
        if (!snapshot_.inWorld) {
            SetToast(T(L"请先进入游戏世界后再修改塞利姆核心", L"Enter the game world before editing Cerim Cores"), false);
            return;
        }
        if (!moonknightEngine_.RequestAddCerimCoreCurrency(snapshot_.worldRevision, delta)) return;
        const std::wstring deltaStr = (delta >= 0 ? L"+" : L"") + std::to_wstring(delta);
        SetToast(isEn_ ? (L"Requested Cerim Cores " + deltaStr)
                       : (L"已请求调整塞利姆核心 " + deltaStr), true);
    }

    float ParryMultFromClientX(int mx) const noexcept {
        const int left = layout_.parryTrackRc.left;
        const int right = layout_.parryTrackRc.right;
        if (right <= left) return 1.0f;
        const double ratio = std::clamp(static_cast<double>(mx - left) / static_cast<double>(right - left), 0.0, 1.0);
        float mult = static_cast<float>(1.0 + ratio * 2.0);
        mult = std::round(mult * 20.0f) / 20.0f;
        if (mult < 1.005f) mult = 1.0f;
        return std::clamp(mult, 1.0f, 3.0f);
    }

    void CommitParryMultiplier(float rawMult, bool showToast) {
        float clamped = std::clamp(rawMult, 1.0f, 3.0f);
        clamped = std::round(clamped * 100.0f) / 100.0f;
        if (clamped < 1.005f) clamped = 1.0f;
        const std::wstring txt = FormatParryMultText(clamped);
        if (hEditParryMult_) {
            SetWindowTextW(hEditParryMult_, txt.c_str());
        }
        lastSyncedParryMult_ = clamped;
        if (!snapshot_.realmWriteAllowed || !snapshot_.qol.parryWindowAvailable) {
            if (showToast) {
                SetToast(T(L"弹反窗口调节仅限单人王国且需进入世界",
                           L"Parry window adjustment requires a solo realm in-world"), false);
            }
            return;
        }
        nrfw::TogglePatch patch{};
        patch.qol.emplace().parryWindowMultiplier = clamped;
        if (!moonknightEngine_.SetToggles(snapshot_.worldRevision, patch)) return;
        if (showToast) {
            SetToast(isEn_ ? (L"Parry window multiplier -> " + txt + L"x")
                           : (L"弹反窗口倍率 -> " + txt + L"×"), true);
        }
        NotifyUiInteraction(0.4);
    }

    void CommitParryEditBox(bool showToast) {
        if (!hEditParryMult_) return;
        double val = 1.0;
        if (!ParseEditDouble(hEditParryMult_, val)) {
            const float cur = std::clamp(snapshot_.qol.parryWindowMultiplier, 1.0f, 3.0f);
            SetWindowTextW(hEditParryMult_, FormatParryMultText(cur).c_str());
            if (showToast) {
                SetToast(T(L"请输入 1.00 到 3.00 之间的弹反倍率",
                           L"Enter a parry multiplier between 1.00 and 3.00"), false);
            }
            return;
        }
        CommitParryMultiplier(static_cast<float>(val), showToast);
    }

    bool IsRateRowAvailable(int row) const noexcept {
        switch (row) {
            case 0: return snapshot_.realmWriteAllowed && snapshot_.qol.gatherDropAvailable;
            case 1: return snapshot_.writeAllowed && snapshot_.qol.expMultiplierAvailable;
            case 2: return snapshot_.writeAllowed && snapshot_.qol.insightMultiplierAvailable;
            default: return false;
        }
    }

    float GetLiveRateValue(int row) const noexcept {
        switch (row) {
            case 0: return static_cast<float>(std::clamp(
                snapshot_.qol.gatherDropMultiplier, nrfw::kMinGatherDropMultiplier, nrfw::kMaxGatherDropMultiplier));
            case 1: return std::clamp(snapshot_.qol.expMultiplier, nrfw::kMinExpMultiplier, nrfw::kMaxExpMultiplier);
            case 2: return std::clamp(snapshot_.qol.insightMultiplier, nrfw::kMinInsightMultiplier, nrfw::kMaxInsightMultiplier);
            default: return 1.0f;
        }
    }

    float RateValFromClientX(int row, int mx) const noexcept {
        if (row < 0 || row >= 3) return 1.0f;
        const RECT& tr = layout_.rateRows_[static_cast<size_t>(row)].trackRc;
        if (tr.right <= tr.left) return 1.0f;
        const double ratio = std::clamp(static_cast<double>(mx - tr.left) / static_cast<double>(tr.right - tr.left), 0.0, 1.0);
        if (row == 0) {
            const int32_t span = nrfw::kMaxGatherDropMultiplier - nrfw::kMinGatherDropMultiplier;
            const int32_t v = nrfw::kMinGatherDropMultiplier + static_cast<int32_t>(std::lround(ratio * static_cast<double>(span)));
            return static_cast<float>(std::clamp(v, nrfw::kMinGatherDropMultiplier, nrfw::kMaxGatherDropMultiplier));
        }
        return nrfw::SnapProgressionMultiplier(1.0 + ratio * 9.0);
    }

    static std::wstring FormatRateValue(int row, float val) {
        if (row == 0) return std::to_wstring(static_cast<int>(val));
        wchar_t buf[16]{};
        std::swprintf(buf, 16, L"%.2f", static_cast<double>(nrfw::SnapProgressionMultiplier(val)));
        return buf;
    }

    void SetRateEditValue(int row, float value) {
        if (HWND edit = hRateEdits_[row]) {
            const auto text = FormatRateValue(row, value);
            if (GetEditText(edit) != text) SetWindowTextW(edit, text.c_str());
            SendMessageW(edit, EM_SETMODIFY, FALSE, 0);
        }
    }

    void FinishRateEdit(int row, bool cancel) {
        HWND edit = hRateEdits_[row];
        if (!edit || !SendMessageW(edit, EM_GETMODIFY, 0, 0)) return;
        double value = 1.0;
        const bool valid = !cancel && ParseEditDouble(edit, value) && (row != 0 || std::trunc(value) == value);
        SetRateEditValue(row, GetLiveRateValue(row));
        if (valid) CommitRateMultiplier(row, row == 0 ? static_cast<float>(std::clamp(value, 1.0, 10.0))
                                                     : nrfw::SnapProgressionMultiplier(value), true);
    }

    void CommitRateMultiplier(int row, float rawVal, bool showToast) {
        if (row < 0 || row >= 3) return;
        const auto latest = moonknightEngine_.GetSnapshot();
        if (latest.worldRevision != snapshot_.worldRevision) {
            if (showToast) {
                SetToast(T(L"会话已切换，请重新确认", L"Session changed. Check your character."), false);
            }
            return;
        }
        if (!IsRateRowAvailable(row)) {
            if (showToast) {
                if (row == 0) {
                    SetToast(T(L"采集掉落倍率仅限单人王国（或风险模式）",
                               L"Gather Drop Multiplier requires a solo realm (or Risk mode)"), false);
                } else {
                    SetToast(T(L"请先进入游戏世界后再调整个人倍率",
                               L"Enter a writable game session before adjusting personal multipliers"), false);
                }
            }
            return;
        }
        nrfw::TogglePatch patch{};
        auto& q = patch.qol.emplace();
        const float value = row == 0 ? std::round(std::clamp(rawVal, 1.0f, 10.0f))
                                     : nrfw::SnapProgressionMultiplier(rawVal);
        if (row == 0) q.gatherDropMultiplier = static_cast<int32_t>(value);
        else if (row == 1) q.expMultiplier = value;
        else q.insightMultiplier = value;
        if (!moonknightEngine_.SetToggles(latest.worldRevision, patch)) return;
        SetRateEditValue(row, value);
        if (showToast) {
            const wchar_t* nameZh = (row == 0) ? L"采集掉落倍率 -> " : (row == 1) ? L"经验获取倍率 -> " : L"职业洞察倍率 -> ";
            const wchar_t* nameEn = (row == 0) ? L"Gather Drop Multiplier -> " : (row == 1) ? L"XP Gain Multiplier -> " : L"Insight Gain Multiplier -> ";
            SetToast(std::wstring(isEn_ ? nameEn : nameZh) + FormatRateValue(row, value) + L"×", true);
        }
        PollAllSnapshots();
        NotifyUiInteraction(0.4);
    }

    void OnCommand(WPARAM wParam) {
        const int id = LOWORD(wParam);
        const int code = HIWORD(wParam);

        if (code == EN_SETFOCUS) SyncNumpad(false);
        if (code == EN_KILLFOCUS && id >= ID_EDIT_RATE_FIRST && id < ID_EDIT_RATE_FIRST + 3) {
            FinishRateEdit(id - ID_EDIT_RATE_FIRST, false);
            return;
        }
        if (code == BN_CLICKED && id >= ID_BTN_RATE_COMMIT_FIRST && id < ID_BTN_RATE_CANCEL_FIRST + 3) {
            const bool cancel = id >= ID_BTN_RATE_CANCEL_FIRST;
            FinishRateEdit(id - (cancel ? ID_BTN_RATE_CANCEL_FIRST : ID_BTN_RATE_COMMIT_FIRST), cancel);
            return;
        }
        if (code == EN_KILLFOCUS && id == ID_EDIT_PARRY_MULT) {
            if (!parryDragging_) CommitParryEditBox(false);
            return;
        }
        if (activeTab_ == ActiveTab::Finley && worldSubTab_ != WorldSubTab::Shortcuts &&
            (id == ID_LIST_SHORTCUTS || id == ID_BTN_SC_TRIGGER ||
             id == ID_BTN_SC_CLOSE || id == ID_BTN_SC_TRIGGER_NEAREST)) return;
        if (code == EN_CHANGE) {
            if (id == ID_EDIT_BAG_SEARCH)     { HideQuantityPopover(); RebuildBagFilter(); return; }
            if (id == ID_EDIT_CATALOG_SEARCH) { RebuildCatalogItemFilter(); return; }
            if (id == ID_EDIT_AFFIX_SEARCH)   { RebuildCatalogAffixFilter(); return; }
            if (id == ID_EDIT_SC_SEARCH)      { RebuildShortcutFilter(true); return; }
        }
        if (code == CBN_SELCHANGE) {
            if (id == ID_COMBO_CATALOG_CAT) { RebuildCatalogItemFilter(); return; }
            if (id == ID_COMBO_AFFIX_TYPE)  { RebuildCatalogAffixFilter(); return; }
            if (id == ID_COMBO_SC_TYPE || id == ID_COMBO_SC_RADIUS) { RebuildShortcutFilter(); return; }
            if (id == ID_COMBO_LOADOUTS) {
                SyncLoadoutButtons();
                if (activeTab_ == ActiveTab::Core && coreSubTab_ == CoreSubTab::Loadouts) {
                    InvalidateRect(hwnd_, &layout_.togglesCard, FALSE);
                }
                return;
            }
        }
        if (code == LBN_DBLCLK && id == ID_LIST_SHORTCUTS) {
            if (const auto* sc = GetSelectedShortcut()) {
                TriggerShortcutEntry(*sc);
            }
            return;
        }
        if (code == LBN_SELCHANGE) {
            if (id == ID_LIST_CATALOG_ITEMS) {
                const LRESULT row = SendMessageW(hListCatalogItems_, LB_GETCURSEL, 0, 0);
                if (row >= 0 && !filteredCatalogItems_.empty()) {
                    const int col = (selectedCatalogIdx_ >= 0) ? (selectedCatalogIdx_ % 2) : 0;
                    const int count = static_cast<int>(filteredCatalogItems_.size());
                    selectedCatalogIdx_ = std::min(count - 1, static_cast<int>(row) * 2 + col);
                } else {
                    selectedCatalogIdx_ = -1;
                }
                UpdateSpawnerControlsForSelection();
                InvalidateRect(hListCatalogItems_, nullptr, FALSE);
                InvalidateRect(hwnd_, &layout_.transformInfoRc, FALSE);
                return;
            }
            if (id == ID_LIST_CUR_AFFIXES) {
                CommitCurrentWorkingAffixInputs();
                SyncSelectedWorkingAffixInputs();
                InvalidateRect(hListCurAffixes_, nullptr, FALSE);
                return;
            }
            if (id == ID_LIST_CATALOG_AFFIXES) {
                InvalidateRect(hListCatalogAffixes_, nullptr, FALSE);
                return;
            }
            if (id == ID_LIST_SHORTCUTS) {
                RememberShortcutSelection();
                SyncShortcutButtons();
                InvalidateRect(hListShortcuts_, nullptr, FALSE);
                InvalidateRect(hwnd_, &layout_.shortcutActionCard, FALSE);
                return;
            }
        }

        if (code != BN_CLICKED) return;

        // Dismiss floating grid quantity popover on any main-window button click
        if (popoverVisible_) HideQuantityPopover();

        if (id >= ID_CLASS_TILE_FIRST && id <= ID_CLASS_TILE_LAST) {
            SelectClassTile(static_cast<size_t>(id - ID_CLASS_TILE_FIRST));
            return;
        }
        if (id == ID_MAP_FINLEY) {
            SetWorldSubTab(WorldSubTab::Finley);
            return;
        }
        if (id == ID_MAP_SHORTCUTS) {
            SetWorldSubTab(WorldSubTab::Shortcuts);
            return;
        }
        if (id >= ID_MAP_MARKERS && id < ID_QOL_FIRST) {
            return;
        }
        if (id >= ID_QOL_FIRST && id < ID_QOL_FIRST + static_cast<int>(kQolCount)) {
            ToggleQolIndex(id - ID_QOL_FIRST);
            return;
        }
        switch (id) {
            case ID_CORE_BASIC:    ShowCorePage(CoreSubTab::Basic); break;
            case ID_CORE_EXTRA:    ShowCorePage(CoreSubTab::Extra); break;
            case ID_CORE_RATES:    ShowCorePage(CoreSubTab::Rates); break;
            case ID_CORE_LOADOUTS: ShowCorePage(CoreSubTab::Loadouts); break;
            case ID_BTN_LOADOUT_REFRESH:
                RefreshLoadoutsCombo(true);
                SyncLoadoutButtons();
                InvalidateRect(hwnd_, &layout_.togglesCard, FALSE);
                SetToast(isEn_
                    ? (L"Reloaded " + std::to_wstring(loadoutsList_.size()) + L" loadouts from disk")
                    : (L"已从本地重新读取 " + std::to_wstring(loadoutsList_.size()) + L" 个配装方案"), true);
                break;
            case ID_BTN_LOADOUT_SAVE:  SaveCurrentLoadout(); break;
            case ID_BTN_LOADOUT_APPLY: ApplySelectedLoadout(); break;
            case ID_BTN_LOADOUT_DEL:   DeleteSelectedLoadout(); break;
#ifdef NRFW_COOP_SYNC_PROTO
            case ID_BTN_COOP_SYNC_PING: {
                if (!moonknightEngine_.RequestCoopSyncPing(snapshot_.worldRevision)) {
                    SetToast(T(L"无法发送 Ping：请先进入世界并等待连接就绪", L"Cannot send Ping: enter a world first"), false);
                } else {
                    SetToast(T(L"已排队双端同帧 Ping", L"Queued co-op sync Ping"), true);
                }
                break;
            }
#endif
            case ID_BTN_TOPMOST: {
                alwaysOnTop_ = !alwaysOnTop_;
                buttonMeta_[ID_BTN_TOPMOST].active = alwaysOnTop_;
                SetWindowPos(hwnd_, alwaysOnTop_ ? HWND_TOPMOST : HWND_NOTOPMOST,
                             0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                InvalidateRect(hBtnTopmost_, nullptr, FALSE);
                SetToast(alwaysOnTop_ ? T(L"已开启窗口置顶", L"Always on top enabled")
                                      : T(L"已取消窗口置顶", L"Always on top disabled"), true);
                break;
            }
            case ID_BTN_LANG: {
                ApplyLanguage(!isEn_, true);
                SetToast(isEn_ ? L"Switched UI language to English (preference saved)"
                               : L"已切换界面语言为简体中文（已保存偏好）", true);
                break;
            }
            case ID_BTN_LAN:
            case ID_BTN_OPEN_LAN: {
                OpenOrFocusLanDialog();
                break;
            }
            case ID_BTN_CMD_PALETTE: {
                ToggleCommandPalette();
                break;
            }
            case ID_BTN_OPEN_WEB_STUDIO: {
                OpenWebStudioInBrowser();
                break;
            }
            case ID_BTN_OPEN_FORGE: {
                OpenSelectedItemInForge();
                break;
            }
            case ID_BTN_PRESET_FORGE: ExecutePresetForge(false); break;
            case ID_BTN_PRESET_GIVE:  ExecutePresetForge(true);  break;
            case ID_BTN_PRESET_SAVE:  SaveCurrentItemAsPreset(); break;
            case ID_BTN_PRESET_DEL:   DeleteSelectedPreset();    break;
            case ID_TAB_CORE:      SwitchTab(ActiveTab::Core);      break;
            case ID_TAB_FINLEY:    SwitchTab(ActiveTab::Finley);    break;
            case ID_TAB_ITEMS:     SwitchTab(ActiveTab::Items);     break;
            case ID_TAB_FORGE:     SwitchTab(ActiveTab::Forge);     break;
            case ID_TAB_SHORTCUTS: SwitchTab(ActiveTab::Shortcuts); break;
            case ID_TAB_UPDATES:   SwitchTab(ActiveTab::Updates);   break;

            // ---------------- Tab 2: Nearby Shortcuts Commands ----------------
            case ID_BTN_SC_CORE_ONLY:
                shortcutCoreOnly_ = !shortcutCoreOnly_;
                RebuildShortcutFilter();
                break;
            case ID_BTN_SC_CLOSED_ONLY:
                shortcutClosedOnly_ = !shortcutClosedOnly_;
                RebuildShortcutFilter();
                break;
            case ID_BTN_SC_REFRESH:
                moonknightEngine_.RequestRefreshShortcuts();
                if (hBtnScRefresh_) {
                    buttonMeta_[ID_BTN_SC_REFRESH].pending = true;
                    InvalidateRect(hBtnScRefresh_, nullptr, FALSE);
                }
                NotifyUiInteraction(0.6);
                SetToast(T(L"已请求刷新附近捷径雷达", L"Requested nearby shortcuts scan"), true);
                break;
            case ID_BTN_SC_TRIGGER:
            case ID_BTN_SC_CLOSE:
                if (const auto* sc = GetSelectedShortcut()) {
                    TriggerShortcutEntry(*sc, id == ID_BTN_SC_CLOSE ? nrfw::ShortcutAction::Close
                                                                     : nrfw::ShortcutAction::Open);
                } else {
                    SetToast(T(L"请先在列表中选中一个捷径", L"Select a shortcut from the list first"), false);
                }
                break;
            case ID_BTN_SC_TRIGGER_NEAREST:
                if (const auto* sc = FindNearestClosedShortcut()) {
                    TriggerShortcutEntry(*sc);
                } else {
                    SetToast(T(L"当前筛选范围内没有未开启的捷径", L"No closed shortcuts found in current filter"), false);
                }
                break;

            case ID_BAG_CAT_WORN:   SwitchBagCategory(BagFilterTab::Worn);         break;
            case ID_BAG_CAT_GEAR:  SwitchBagCategory(BagFilterTab::Gear);        break;
            case ID_BAG_CAT_FOOD:  SwitchBagCategory(BagFilterTab::Food);        break;
            case ID_BAG_CAT_CONS:  SwitchBagCategory(BagFilterTab::Consumables); break;
            case ID_BAG_CAT_CRAFT: SwitchBagCategory(BagFilterTab::Crafting);    break;
            case ID_BAG_CAT_MISC:  SwitchBagCategory(BagFilterTab::Misc);        break;

            case ID_RMODE_SPAWN: SwitchRightItemsMode(RightItemsMode::Spawn); break;
            case ID_RMODE_AFFIX: SwitchRightItemsMode(RightItemsMode::Affix); break;

            case ID_TOGGLE_HP:
            case ID_TOGGLE_STAMINA:
            case ID_TOGGLE_FOCUS:
            case ID_TOGGLE_INVINCIBLE:
            case ID_TOGGLE_INVISIBLE:
            case ID_TOGGLE_DURABILITY:
            case ID_TOGGLE_FREE_UPGRADES:
                ToggleFeature(id);
                break;

            case ID_BTN_LEVEL_APPLY: {
                int32_t lv = 0;
                if (!ParseEditInt(hEditLevel_, lv)) {
                    SetToast(T(L"请输入有效的等级数字 (1–60)", L"Enter a valid level (1–60)"), false);
                    return;
                }
                ApplyTargetLevel(lv);
                break;
            }
            case ID_BTN_LEVEL_DEC1: ApplyTargetLevel(((snapshot_.inWorld && snapshot_.level >= 1) ? snapshot_.level : 1) - 1); break;
            case ID_BTN_LEVEL_INC1: ApplyTargetLevel(((snapshot_.inWorld && snapshot_.level >= 1) ? snapshot_.level : 1) + 1); break;
            case ID_BTN_LEVEL_INC5: ApplyTargetLevel(((snapshot_.inWorld && snapshot_.level >= 1) ? snapshot_.level : 1) + 5); break;
            case ID_BTN_LEVEL_MAX:  ApplyTargetLevel(nrfw::kMaxLevel); break;

            case ID_BTN_CERIM_APPLY: {
                int32_t val = 0;
                if (!ParseEditInt(hEditCerimCore_, val) || val < 0 || val > nrfw::kMaxCerimCoreCurrency) {
                    SetToast(isEn_
                        ? (L"Enter a valid Cerim Core count (0–" + std::to_wstring(nrfw::kMaxCerimCoreCurrency) + L")")
                        : (L"请输入有效的塞利姆核心数量 (0–" + std::to_wstring(nrfw::kMaxCerimCoreCurrency) + L")"),
                        false);
                    return;
                }
                ApplyTargetCerimCore(val);
                break;
            }
            case ID_BTN_CERIM_DEC1:  ApplyCerimCoreDelta(-1);  break;
            case ID_BTN_CERIM_INC1:  ApplyCerimCoreDelta(1);   break;
            case ID_BTN_CERIM_INC5:  ApplyCerimCoreDelta(5);   break;
            case ID_BTN_CERIM_INC10: ApplyCerimCoreDelta(10);  break;
            case ID_BTN_CERIM_UNLOCK_ALL: {
                if (!snapshot_.inWorld) {
                    SetToast(T(L"请先进入游戏世界后再解锁塞利姆核心",
                               L"Enter the game world before unlocking Cerim Cores"), false);
                    return;
                }
                if (!moonknightEngine_.RequestUnlockAllCerimCores(snapshot_.worldRevision)) return;
                SetToast(T(L"已请求解锁公开商店(39)+Boss脓液(9)核心（排除隐藏/阵营核心，保留已装备与当前数）",
                           L"Unlocking 39 shop + 9 Boss Ichor cores (excludes hidden/faction; keeps equipped & currency)"), true);
                break;
            }
            case ID_BTN_PARRY_COMMIT:
                CommitParryEditBox(true);
                break;

            case ID_BTN_ACTIVE_SET: {
                if (!snapshot_.inWorld || snapshot_.activeClassId <= 0) {
                    SetToast(T(L"尚未检测到当前装备的职业，请先进入游戏世界", L"Active class not detected — enter the world first"), false);
                    return;
                }
                const int32_t maxPts = std::min<int32_t>(nrfw::kMaxInsightPoints, 60000);
                int32_t pts = 0;
                if (!ParseEditInt(hEditActiveInsight_, pts) || pts < 0 || pts > maxPts) {
                    SetToast(isEn_ ? (L"Enter valid Insights (0–" + std::to_wstring(maxPts) + L")")
                                   : (L"请输入有效的洞察点数 (0–" + std::to_wstring(maxPts) + L")"), false);
                    return;
                }
                if (!moonknightEngine_.RequestSetClassInsight(snapshot_.worldRevision, snapshot_.activeClassId, pts, true)) return;
                SetToast(isEn_
                    ? (std::wstring(L"Requested [") + GetClassName(snapshot_.activeClassId, true) + L"] Insights -> " + std::to_wstring(pts))
                    : (std::wstring(L"已请求将当前职业 [") + GetClassNameZh(snapshot_.activeClassId) + L"] 洞察设为 " + std::to_wstring(pts)), true);
                break;
            }
            case ID_BTN_ACTIVE_ADD1K:
            case ID_BTN_ACTIVE_ADD10K: {
                if (!snapshot_.inWorld || snapshot_.activeClassId <= 0) {
                    SetToast(T(L"尚未检测到当前装备的职业，请先进入游戏世界", L"Active class not detected — enter the world first"), false);
                    return;
                }
                int32_t delta = (id == ID_BTN_ACTIVE_ADD1K) ? 1000 : 10000;
                if (!moonknightEngine_.RequestAddClassInsight(snapshot_.worldRevision, snapshot_.activeClassId, delta)) return;
                SetToast(isEn_
                    ? (std::wstring(L"Requested +") + std::to_wstring(delta) + L" Insights for [" + GetClassName(snapshot_.activeClassId, true) + L"]")
                    : (std::wstring(L"已请求为当前职业 [") + GetClassNameZh(snapshot_.activeClassId) + L"] 增加 +" + std::to_wstring(delta) + L" 洞察"), true);
                break;
            }
            case ID_BTN_ACTIVE_MAX: {
                if (!snapshot_.inWorld || snapshot_.activeClassId <= 0) {
                    SetToast(T(L"尚未检测到当前装备的职业，请先进入游戏世界", L"Active class not detected — enter the world first"), false);
                    return;
                }
                const int32_t maxPts = std::min<int32_t>(nrfw::kMaxInsightPoints, 60000);
                SetWindowTextW(hEditActiveInsight_, std::to_wstring(maxPts).c_str());
                if (!moonknightEngine_.RequestSetClassInsight(snapshot_.worldRevision, snapshot_.activeClassId, maxPts, true)) return;
                SetToast(isEn_
                    ? (std::wstring(L"Requested max Insights (") + std::to_wstring(maxPts) + L") for [" + GetClassName(snapshot_.activeClassId, true) + L"]")
                    : (std::wstring(L"已请求将当前职业 [") + GetClassNameZh(snapshot_.activeClassId) + L"] 洞察设满 (" + std::to_wstring(maxPts) + L")"), true);
                break;
            }

            case ID_BTN_CLASS_SET: {
                if (!snapshot_.inWorld) { SetToast(T(L"请先进入游戏世界后再修改职业洞察", L"Enter the game world before editing Insights"), false); return; }
                const int32_t maxPts = std::min<int32_t>(nrfw::kMaxInsightPoints, 60000);
                int32_t pts = 0;
                if (!ParseEditInt(hEditClassInsight_, pts) || pts < 0 || pts > maxPts) {
                    SetToast(isEn_ ? (L"Enter valid Insights (0–" + std::to_wstring(maxPts) + L")")
                                   : (L"请输入有效的洞察点数 (0–" + std::to_wstring(maxPts) + L")"), false);
                    return;
                }
                int32_t clsId = GetSelectedClassId();
                if (!moonknightEngine_.RequestSetClassInsight(snapshot_.worldRevision, clsId, pts, true)) return;
                SetToast(isEn_
                    ? (std::wstring(L"Requested [") + GetClassName(clsId, true) + L"] Insights -> " + std::to_wstring(pts))
                    : (std::wstring(L"已请求将 [") + GetClassNameZh(clsId) + L"] 洞察设为 " + std::to_wstring(pts)), true);
                break;
            }
            case ID_BTN_CLASS_ADD1K:
            case ID_BTN_CLASS_ADD10K: {
                if (!snapshot_.inWorld) { SetToast(T(L"请先进入游戏世界后再修改职业洞察", L"Enter the game world before editing Insights"), false); return; }
                int32_t delta = (id == ID_BTN_CLASS_ADD1K) ? 1000 : 10000;
                int32_t clsId = GetSelectedClassId();
                if (!moonknightEngine_.RequestAddClassInsight(snapshot_.worldRevision, clsId, delta)) return;
                SetToast(isEn_
                    ? (std::wstring(L"Requested +") + std::to_wstring(delta) + L" Insights for [" + GetClassName(clsId, true) + L"]")
                    : (std::wstring(L"已请求为 [") + GetClassNameZh(clsId) + L"] 增加 +" + std::to_wstring(delta) + L" 洞察"), true);
                break;
            }
            case ID_BTN_CLASS_MAX: {
                if (!snapshot_.inWorld) { SetToast(T(L"请先进入游戏世界后再修改职业洞察", L"Enter the game world before editing Insights"), false); return; }
                const int32_t maxPts = std::min<int32_t>(nrfw::kMaxInsightPoints, 60000);
                int32_t clsId = GetSelectedClassId();
                SetWindowTextW(hEditClassInsight_, std::to_wstring(maxPts).c_str());
                if (!moonknightEngine_.RequestSetClassInsight(snapshot_.worldRevision, clsId, maxPts, true)) return;
                SetToast(isEn_
                    ? (std::wstring(L"Requested max Insights (") + std::to_wstring(maxPts) + L") for [" + GetClassName(clsId, true) + L"]")
                    : (std::wstring(L"已请求将 [") + GetClassNameZh(clsId) + L"] 洞察设满 (" + std::to_wstring(maxPts) + L")"), true);
                break;
            }
            case ID_BTN_SELECT_ACTIVE: {
                if (!snapshot_.inWorld || snapshot_.activeClassId <= 0) {
                    SetToast(T(L"当前未检测到装备职业", L"No active class detected"), false);
                    return;
                }
                if (SelectActiveClass()) {
                    SetToast(isEn_
                        ? (std::wstring(L"Selected active class: ") + GetClassName(snapshot_.activeClassId, true))
                        : (std::wstring(L"已选中当前职业：") + GetClassNameZh(snapshot_.activeClassId)), true);
                } else {
                    SetToast(isEn_
                        ? (std::wstring(L"Active class [") + GetClassName(snapshot_.activeClassId, true) + L"] is not a playable class")
                        : (std::wstring(L"当前职业 [") + GetClassNameZh(snapshot_.activeClassId) + L"] 不属于 24 个可玩职业"), true);
                }
                break;
            }
            case ID_BTN_ALL_ADD10K: {
                if (!snapshot_.inWorld) { SetToast(T(L"请先进入游戏世界后再批量增加洞察", L"Enter the game world first"), false); return; }
                std::array<int32_t, kPlayableClassCount> ids{};
                for (size_t i = 0; i < kPlayableClassCount; ++i) ids[i] = kPlayableClasses[i].classId;
                if (!moonknightEngine_.RequestAddClassesInsight(snapshot_.worldRevision, ids.data(), ids.size(), 10000)) return;
                SetToast(T(L"已请求为全部 24 个职业各增加 +10000 洞察", L"Requested +10,000 Insights for all 24 classes"), true);
                break;
            }
            case ID_BTN_UNLOCK_ALL: {
                if (!snapshot_.inWorld) { SetToast(T(L"请先进入游戏世界后再解锁职业发现状态", L"Enter the game world first"), false); return; }
                std::array<int32_t, kPlayableClassCount> ids{};
                for (size_t i = 0; i < kPlayableClassCount; ++i) ids[i] = kPlayableClasses[i].classId;
                if (!moonknightEngine_.RequestUnlockClasses(snapshot_.worldRevision, ids.data(), ids.size())) return;
                SetToast(T(L"已请求解锁全部 24 个职业的发现状态", L"Requested discovery unlock for all 24 classes"), true);
                break;
            }

            // ---------------- Tab 1 Commands ----------------
            case ID_BTN_BAG_REFRESH:
                HideQuantityPopover();
                workingAffixesDirty_ = false;
                moonknightEngine_.RequestRefreshBag();
                SetToast(T(L"已请求刷新实时物品栏", L"Requested live inventory refresh"), true);
                break;

            case ID_BTN_GOLD_SET: {
                if (!snapshot_.inWorld) { SetToast(T(L"请先进入游戏世界后再修改金钱", L"Enter the game world first"), false); return; }
                int32_t g = 0, s = 0, c = 0;
                bool emptyG = false, emptyS = false, emptyC = false;
                if (!ParseOptionalEditInt(hEditGold_, g, emptyG) ||
                    !ParseOptionalEditInt(hEditSilver_, s, emptyS) ||
                    !ParseOptionalEditInt(hEditCopper_, c, emptyC)) {
                    SetToast(T(L"请输入有效的金/银/铜数值（银、铜 0–99）", L"Enter valid Gold / Silver(0-99) / Copper(0-99)"), false);
                    return;
                }
                if (emptyG && emptyS && emptyC) {
                    SetToast(T(L"请至少填写金、银、铜中的一项数值（如需清零请填 0）",
                               L"Enter at least one value for Gold, Silver, or Copper (enter 0 to clear)"), false);
                    return;
                }
                if (g < 0 || s < 0 || s > 99 || c < 0 || c > 99) {
                    SetToast(T(L"请输入有效的金/银/铜数值（银、铜 0–99）", L"Enter valid Gold / Silver(0-99) / Copper(0-99)"), false);
                    return;
                }
                const int64_t total64 = static_cast<int64_t>(g) * 10000LL + static_cast<int64_t>(s) * 100LL + static_cast<int64_t>(c);
                if (total64 < 0 || total64 > nrfw::kMaxCurrency) {
                    SetToast(T(L"总金钱超出上限（99,999 金 99 银 99 铜）", L"Total currency exceeds maximum (999,999,999 copper)"), false);
                    return;
                }
                const int32_t total = static_cast<int32_t>(total64);
                SetWindowTextW(hEditGold_,   std::to_wstring(g).c_str());
                SetWindowTextW(hEditSilver_, std::to_wstring(s).c_str());
                SetWindowTextW(hEditCopper_, std::to_wstring(c).c_str());
                if (!moonknightEngine_.RequestSetGold(snapshot_.worldRevision, total)) return;
                SetToast(isEn_
                    ? (L"Requested Money -> " + std::to_wstring(g) + L"g " + std::to_wstring(s) + L"s " + std::to_wstring(c) + L"c")
                    : (L"已请求将金钱设为 " + std::to_wstring(g) + L"金 " + std::to_wstring(s) + L"银 " + std::to_wstring(c) + L"铜"), true);
                break;
            }
            case ID_BTN_GOLD_ADD10G: {
                if (!snapshot_.inWorld) { SetToast(T(L"请先进入游戏世界后再增加金钱", L"Enter the game world first"), false); return; }
                if (!moonknightEngine_.RequestAddGold(snapshot_.worldRevision, 100000)) return;
                SetToast(T(L"已请求增加 +10 金", L"Requested +10 Gold"), true);
                break;
            }
            case ID_BTN_GOLD_ADD100G: {
                if (!snapshot_.inWorld) { SetToast(T(L"请先进入游戏世界后再增加金钱", L"Enter the game world first"), false); return; }
                if (!moonknightEngine_.RequestAddGold(snapshot_.worldRevision, 1000000)) return;
                SetToast(T(L"已请求增加 +100 金", L"Requested +100 Gold"), true);
                break;
            }
            case ID_BTN_CRUCIBLE_SET: {
                if (!snapshot_.inWorld) { SetToast(T(L"请先进入游戏世界后再修改坩埚货币", L"Enter the game world first"), false); return; }
                int32_t val = 0;
                if (!ParseEditInt(hEditCrucible_, val) || val < 0 || val > nrfw::kMaxCurrency) {
                    SetToast(T(L"请输入有效的坩埚货币数值 (0–999999999)", L"Enter valid Gloamseed amount (0–999,999,999)"), false);
                    return;
                }
                SetWindowTextW(hEditCrucible_, std::to_wstring(val).c_str());
                if (!moonknightEngine_.RequestSetCrucibleCurrency(snapshot_.worldRevision, val)) return;
                SetToast(isEn_ ? (L"Requested Gloamseed -> " + FormatNumberWithCommas(val))
                               : (L"已请求将坩埚货币设为 " + FormatNumberWithCommas(val)), true);
                break;
            }
            case ID_BTN_UNLOCK_RECIPES: {
                if (!snapshot_.inWorld) {
                    SetToast(T(L"请先进入游戏世界后再解锁抄写台配方", L"Enter the game world first to unlock Scribe recipes"), false);
                    return;
                }
                if (!snapshot_.simBridgeReady && !snapshot_.coopAvailable) {
                    SetToast(T(L"原生模拟桥尚未就绪，暂无法解锁配方", L"Native simulation bridge not ready yet"), false);
                    return;
                }
                if (snapshot_.unlockRecipesInFlight) {
                    return;
                }
                if (!moonknightEngine_.RequestUnlockAllScribeRecipes(snapshot_.worldRevision)) {
                    SetToast(T(L"正在解锁配方中，请稍候…", L"Recipe unlock already in progress…"), false);
                    return;
                }
                snapshot_.unlockRecipesInFlight = true;
                UpdateSpawnerControlsForSelection();
                SetToast(T(L"正在批量解锁抄写台配方，请勿暂停游戏…", L"Unlocking Scribe Table recipes (do not pause)…"), true);
                break;
            }
            case ID_BTN_ITEM_STATS_APPLY: {
                const auto* bagItem = GetSelectedBagItem();
                if (!snapshot_.inWorld || !bagItem) {
                    SetToast(T(L"请先在左侧物品栏点击选中一个槽位", L"Select an inventory slot on the left first"), false);
                    return;
                }
                if (!IsBagItemStackable(*bagItem)) {
                    SetToast(T(L"该物品不可堆叠，数量固定为 1", L"This item cannot be stacked (count is fixed at 1)"), false);
                    return;
                }
                int32_t cnt = bagItem->count;
                if (!ParseEditInt(hEditItemCount_, cnt) || cnt < 1 || cnt > 9999) {
                    SetToast(T(L"堆叠数量需在 1–9999 之间", L"Stack quantity must be between 1 and 9999"), false);
                    return;
                }
                if (static_cast<uint16_t>(cnt) == bagItem->count) {
                    SetToast(T(L"未检测到数量变更", L"No quantity change to apply"), true);
                    return;
                }
                nrfw::EditItemStatsRequest req{};
                req.itemRef = bagItem->itemRef;
                req.expectedGuid = bagItem->itemGuid;
                req.setCount = true;
                req.count = static_cast<uint16_t>(cnt);
                if (!moonknightEngine_.RequestEditBagItemStats(snapshot_.worldRevision, req)) return;
                SetToast(isEn_
                    ? (L"Requested qty change -> " + std::to_wstring(cnt))
                    : (L"已请求将数量修改为 ×" + std::to_wstring(cnt)), true);
                break;
            }
            case ID_BTN_ITEM_REPAIR: {
                if (!snapshot_.inWorld) {
                    SetToast(T(L"请先进入游戏世界", L"Enter the game world first"), false);
                    return;
                }
                int repairedCount = 0;
                for (const auto& item : snapshot_.bagItems) {
                    if (item.hasDurability && item.maxDurability > 0 && item.durability < item.maxDurability) {
                        nrfw::EditItemStatsRequest req{};
                        req.itemRef = item.itemRef;
                        req.expectedGuid = item.itemGuid;
                        req.repairDurability = true;
                        if (moonknightEngine_.RequestEditBagItemStats(snapshot_.worldRevision, req)) {
                            ++repairedCount;
                        }
                    }
                }
                if (repairedCount == 0) {
                    SetToast(T(L"背包内所有装备均已满耐久", L"All bag gear already at full durability"), true);
                } else {
                    SetToast(isEn_
                        ? (L"Requested full durability repair for " + std::to_wstring(repairedCount) + L" item(s)")
                        : (L"已请求修满 " + std::to_wstring(repairedCount) + L" 件装备耐久度"), true);
                }
                break;
            }
            case ID_BTN_POT_APPLY: {
                const auto* bagItem = GetSelectedBagItem();
                if (!snapshot_.inWorld || !bagItem) {
                    SetToast(T(L"请先选中一件支持宝石槽的装备", L"Select socket-capable gear first"), false);
                    return;
                }
                const auto* cat = nrfw::FindCatalogItemByGuid(bagItem->itemGuid);
                const auto caps = QueryBagItemCapabilities(*bagItem, cat);
                if (!caps.canHaveSockets) {
                    SetToast(T(L"该物品类型不支持宝石槽/潜能编辑", L"This item type does not support sockets/Potential"), false);
                    return;
                }
                nrfw::EditItemStatsRequest req{};
                req.itemRef = bagItem->itemRef;
                req.expectedGuid = bagItem->itemGuid;
                LRESULT sockSel = SendMessageW(hComboPotSockets_, CB_GETCURSEL, 0, 0);
                if (sockSel < 0) sockSel = 0;

                if (caps.usesPotential) {
                    const uint8_t sock = (bagItem->rarity == 0)
                        ? static_cast<uint8_t>(std::clamp<LRESULT>(sockSel + 1, 1, nrfw::kMaxPotentialGemSlots))
                        : static_cast<uint8_t>(std::clamp<LRESULT>(sockSel, 0, nrfw::kMaxExtraGemSlots));
                    bool anyChange = false;
                    if (sock != bagItem->potentialGemSlots) {
                        req.setPotentialGemSlots = true;
                        req.potentialGemSlots = sock;
                        anyChange = true;
                    }

                    if (caps.canAddFusionLinks && bagItem->rarity == 0) {
                        LRESULT linkSel = SendMessageW(hComboFusionLinks_, CB_GETCURSEL, 0, 0);
                        const uint8_t links = static_cast<uint8_t>(std::clamp<LRESULT>(linkSel, 0, nrfw::kMaxFusionLinks));
                        if (sock < static_cast<uint8_t>(links * 2)) {
                            SetToast(T(L"融合链限制：1 链至少需 2 孔，2 链至少需 4 孔",
                                       L"Fusion link rule: 1 link requires >=2 sockets, 2 links require >=4"), false);
                            return;
                        }
                        if (links != bagItem->fusionLinks) {
                            req.setFusionLinks = true;
                            req.fusionLinks = links;
                            anyChange = true;
                        }
                    }
                    int32_t pts = 0;
                    if (!ParseEditInt(hEditStoredPot_, pts) || pts < 0 || pts > nrfw::kMaxStoredPotential) {
                        SetToast(T(L"已存潜能需在 0–999 之间", L"Stored Potential must be 0–999"), false);
                        return;
                    }
                    if (pts != bagItem->storedPotential) {
                        req.setStoredPotential = true;
                        req.storedPotential = pts;
                        anyChange = true;
                    }
                    if (!anyChange) {
                        SetToast(T(L"未检测到潜能变更", L"No Potential changes to apply"), true);
                        return;
                    }
                    if (!moonknightEngine_.RequestEditBagItemStats(snapshot_.worldRevision, req)) return;
                    SetToast(T(L"已请求更新潜能属性...", L"Updating Potential attributes..."), true);
                } else {
                    const uint8_t extra = static_cast<uint8_t>(std::clamp<LRESULT>(sockSel, 0, nrfw::kMaxExtraGemSlots));
                    if (extra == bagItem->extraGemSlots) {
                        SetToast(T(L"未检测到额外宝石槽变更", L"No extra socket changes to apply"), true);
                        return;
                    }
                    req.setExtraGemSlots = true;
                    req.extraGemSlots = extra;
                    if (!moonknightEngine_.RequestEditBagItemStats(snapshot_.worldRevision, req)) return;
                    SetToast(T(L"已请求更新独特/非潜能装备额外宝石槽", L"Updating extra gem sockets"), true);
                }
                break;
            }
            case ID_BTN_ITEM_GEMS3: {
                const auto* bagItem = GetSelectedBagItem();
                if (!snapshot_.inWorld || !bagItem) {
                    SetToast(T(L"请先选中一件可附魔装备", L"Select an enchantable item first"), false); return;
                }
                const auto* cat = nrfw::FindCatalogItemByGuid(bagItem->itemGuid);
                const auto caps = QueryBagItemCapabilities(*bagItem, cat);
                if (!caps.canHaveSockets) {
                    SetToast(T(L"该物品类型不支持宝石槽", L"This item type does not support gem sockets"), false); return;
                }
                nrfw::EditItemStatsRequest req{};
                req.itemRef = bagItem->itemRef;
                req.expectedGuid = bagItem->itemGuid;
                if (caps.usesPotential) {
                    req.setPotentialGemSlots = true;
                    req.potentialGemSlots = (bagItem->rarity == 0)
                        ? static_cast<uint8_t>(nrfw::kMaxPotentialGemSlots)
                        : static_cast<uint8_t>(nrfw::kMaxExtraGemSlots);
                    if (!moonknightEngine_.RequestEditBagItemStats(snapshot_.worldRevision, req)) return;
                    SetToast(T(L"已请求解锁最大潜能宝石槽（白装4孔 / 附魔按规则≤3孔）",
                               L"Requested max Potential sockets (4 White / up to 3 Enchanted)"), true);
                } else {
                    req.setExtraGemSlots = true;
                    req.extraGemSlots = static_cast<uint8_t>(nrfw::kMaxExtraGemSlots);
                    if (!moonknightEngine_.RequestEditBagItemStats(snapshot_.worldRevision, req)) return;
                    SetToast(T(L"已请求解锁 3 个额外宝石槽（独特/非潜能）",
                               L"Requested 3 extra gem sockets (Unique / non-Potential)"), true);
                }
                break;
            }
            case ID_BTN_GIVE_ITEM: {
                const auto* targetItem = GetSelectedCatalogItem();
                if (!snapshot_.inWorld) { SetToast(T(L"请先进入游戏世界后再添加物品", L"Enter the game world first"), false); return; }
                if (!snapshot_.simBridgeReady && !snapshot_.coopAvailable) { SetToast(T(L"原生桥尚未就绪", L"Simulation bridge not ready"), false); return; }
                if (!targetItem) { SetToast(T(L"请在右侧物品库中选中要添加的物品", L"Select a target item from the catalog first"), false); return; }
                const auto caps = nrfw::QueryItemCapabilities(targetItem->guid, targetItem->cat);
                int32_t cnt = 1;
                if (!ParseEditInt(hEditGiveCount_, cnt) || cnt < 1) {
                    SetToast(T(L"请输入有效的添加数量（至少 1）", L"Enter a valid quantity (>= 1)"), false);
                    return;
                }
                const bool stackable = caps.isStackable;
                const int32_t maxCnt = stackable ? 9999 : 50;
                if (cnt > maxCnt) {
                    cnt = maxCnt;
                    SetWindowTextW(hEditGiveCount_, std::to_wstring(cnt).c_str());
                }

                nrfw::GiveItemRequest req{};
                req.itemGuid = targetItem->guid;
                req.category = targetItem->cat;
                req.count = cnt;

                if (caps.hasStatsAndDurability && IsWindowEnabled(hEditGiveLevel_)) {
                    std::wstring lvTxt = GetEditText(hEditGiveLevel_);
                    if (!lvTxt.empty()) {
                        int32_t lv = 0;
                        if (!ParseEditInt(hEditGiveLevel_, lv) || lv < nrfw::kMinItemLevel || lv > nrfw::kMaxItemLevel) {
                            SetToast(T(L"指定等级需在 1–40 之间（留空为默认）", L"Level must be 1–40 (leave blank for default)"), false);
                            return;
                        }
                        req.overrideLevel = true;
                        req.level = static_cast<uint8_t>(lv);
                    }
                }

                if (caps.maxSafeForcedRarity == 0) {
                    req.overrideRarity = true;
                    req.rarity = 0; // Pipes (W=39): enforce White-only safety
                } else if (caps.maxSafeForcedRarity >= 1 && IsWindowEnabled(hComboGiveRarity_)) {
                    LRESULT rarSel = SendMessageW(hComboGiveRarity_, CB_GETCURSEL, 0, 0);
                    if (rarSel >= 1 && rarSel <= caps.maxSafeForcedRarity + 1) {
                        req.overrideRarity = true;
                        req.rarity = static_cast<uint8_t>(rarSel - 1);
                    }
                }

                if (!moonknightEngine_.RequestGiveItem(snapshot_.worldRevision, req)) return;
                if (snapshot_.coopAvailable) {
                    SetToast(T(L"已请求放入本人背包，不请求地面掉落", L"Requested personal inventory only. No ground drop."), true);
                    break;
                }
                SetToast(isEn_
                    ? (std::wstring(L"Granting \"") + ItemDisplayName(targetItem) + L"\" x" + std::to_wstring(cnt) + L" (overflow drops to ground)...")
                    : (std::wstring(L"正在添加 [") + ItemDisplayName(targetItem) + L"] ×" + std::to_wstring(cnt) + L"（超出背包将掉落地面）..."), true);
                break;
            }
            case ID_BTN_CATALOG_CLASS_FILTER: {
                OpenCatalogClassFilterMenu();
                break;
            }
            case ID_BTN_TRANSFORM_ITEM: {
                const auto* bagItem = GetSelectedBagItem();
                const auto* targetItem = GetSelectedCatalogItem();
                if (!snapshot_.inWorld || !bagItem) { SetToast(T(L"请先在左侧物品栏选中要替换模板的槽位", L"Select a bag slot on the left first"), false); return; }
                if (!targetItem) { SetToast(T(L"请在右侧物品库中选中目标物品模板", L"Select a target item template from the catalog first"), false); return; }
                const auto* curCatItem = nrfw::FindCatalogItemByGuid(bagItem->itemGuid);
                nrfw::ItemCat curCat = curCatItem ? curCatItem->cat : nrfw::ItemCat::Other;
                if (bagItem->equipped && (curCat == nrfw::ItemCat::Weapon || curCat != targetItem->cat)) {
                    SetToast(T(L"安全拦截(#23)：已装备武器或跨类型槽位禁止原地替换模板！请先卸下装备，或选择未装备槽位",
                               L"Blocked (#23): Unequip weapon or cross-category slot before replacing template"), false);
                    return;
                }
                nrfw::TransformItemRequest req{};
                req.itemRef = bagItem->itemRef;
                req.expectedGuid = bagItem->itemGuid;
                req.targetGuid = targetItem->guid;
                req.currentCategory = curCat;
                req.targetCategory = targetItem->cat;
                req.level = 0;
                req.rarity = 0xFF;
                req.count = 0;
                req.resetAffixes = false;
                req.clearIncompatibleRunes = true;
                workingAffixesDirty_ = false;
                HideQuantityPopover();
                if (!moonknightEngine_.RequestTransformBagItem(snapshot_.worldRevision, req)) return;
                SetToast(isEn_
                    ? (L"Requested Replace Template (stats & weight change; not transmog) #" + std::to_wstring(bagItem->slotIndex) + L" -> [" + ItemDisplayName(targetItem) + L"] (reopen bag to refresh)")
                    : (std::wstring(L"已请求替换物品模板（非幻化，属性与重量会变化）#") + std::to_wstring(bagItem->slotIndex) + L" -> [" + ItemDisplayName(targetItem) + L"]（重开背包刷新图标）"), true);
                break;
            }
            case ID_BTN_AFFIX_ADD: {
                const auto* bagItem = GetSelectedBagItem();
                const auto* af = GetSelectedCatalogAffix();
                if (!bagItem) { SetToast(T(L"请先在左侧物品栏选中一件装备", L"Select a gear slot on the left first"), false); return; }
                if (!af) { SetToast(T(L"请在下方词条库选中要添加的属性词条", L"Select an affix from the catalog below"), false); return; }
                if (workingAffixes_.size() >= nrfw::kMaxItemAffixes) {
                    SetToast(T(L"装备最多拥有 6 条词条，请先移除或使用“替换上方选中条”",
                               L"Max 6 affixes reached — remove one or use Replace Selected"), false);
                    return;
                }
                CommitCurrentWorkingAffixInputs();
                int32_t tier = 10, exalt = 3;
                if (!ParseEditInt(hEditAffixTier_, tier)) tier = 10;
                if (!ParseEditInt(hEditAffixExalt_, exalt)) exalt = 3;
                nrfw::EditAffixSpec spec{};
                spec.guid = af->guid;
                spec.level = static_cast<int16_t>(std::clamp(tier, nrfw::kMinAffixTier, nrfw::kMaxAffixTier));
                spec.exaltStacks = static_cast<int16_t>(std::clamp(exalt, 0, nrfw::kMaxAffixExalt));
                workingAffixes_.push_back(spec);
                workingAffixesDirty_ = true;
                SendMessageW(hListCurAffixes_, LB_SETCOUNT, static_cast<WPARAM>(workingAffixes_.size()), 0);
                SendMessageW(hListCurAffixes_, LB_SETCURSEL, static_cast<WPARAM>(workingAffixes_.size() - 1), 0);
                lastWorkingAffixSel_ = static_cast<int>(workingAffixes_.size() - 1);
                SyncSelectedWorkingAffixInputs();
                InvalidateRect(hListCurAffixes_, nullptr, FALSE);
                InvalidateRect(hwnd_, &layout_.curAffixHeaderRc, FALSE);
                SetToast(isEn_
                    ? (std::wstring(L"Staged affix: ") + AffixDisplayName(af) + L" (click Apply to write)")
                    : (std::wstring(L"已暂存词条：") + AffixDisplayName(af) + L"（点击“应用词条”写入游戏）"), true);
                break;
            }
            case ID_BTN_AFFIX_REPLACE: {
                const auto* af = GetSelectedCatalogAffix();
                LRESULT sel = SendMessageW(hListCurAffixes_, LB_GETCURSEL, 0, 0);
                if (!af) { SetToast(T(L"请在词条库选中目标词条", L"Select a target affix below first"), false); return; }
                if (sel < 0 || static_cast<size_t>(sel) >= workingAffixes_.size()) {
                    SetToast(T(L"请先在上方当前词条列表中选中要替换的条目", L"Select an equipped affix row above to replace"), false);
                    return;
                }
                int32_t tier = 10, exalt = 3;
                if (!ParseEditInt(hEditAffixTier_, tier)) tier = 10;
                if (!ParseEditInt(hEditAffixExalt_, exalt)) exalt = 3;
                auto& dst = workingAffixes_[static_cast<size_t>(sel)];
                dst.guid = af->guid;
                dst.level = static_cast<int16_t>(std::clamp(tier, nrfw::kMinAffixTier, nrfw::kMaxAffixTier));
                dst.exaltStacks = static_cast<int16_t>(std::clamp(exalt, 0, nrfw::kMaxAffixExalt));
                lastWorkingAffixSel_ = static_cast<int>(sel);
                SyncSelectedWorkingAffixInputs();
                workingAffixesDirty_ = true;
                InvalidateRect(hListCurAffixes_, nullptr, FALSE);
                SetToast(isEn_
                    ? (L"Replaced affix #" + std::to_wstring(sel + 1) + L" (click Apply to write)")
                    : (std::wstring(L"已替换第 ") + std::to_wstring(sel + 1) + L" 条词条（点击“应用词条”生效）"), true);
                break;
            }
            case ID_BTN_AFFIX_REMOVE: {
                LRESULT sel = SendMessageW(hListCurAffixes_, LB_GETCURSEL, 0, 0);
                if (sel < 0 || static_cast<size_t>(sel) >= workingAffixes_.size()) {
                    SetToast(T(L"请先在当前词条列表中选中要移除的词条", L"Select an equipped affix row to remove"), false);
                    return;
                }
                lastWorkingAffixSel_ = -1;
                workingAffixes_.erase(workingAffixes_.begin() + static_cast<ptrdiff_t>(sel));
                workingAffixesDirty_ = true;
                SendMessageW(hListCurAffixes_, LB_SETCOUNT, static_cast<WPARAM>(workingAffixes_.size()), 0);
                if (!workingAffixes_.empty()) {
                    SendMessageW(hListCurAffixes_, LB_SETCURSEL,
                                 static_cast<WPARAM>(std::min<size_t>(static_cast<size_t>(sel), workingAffixes_.size() - 1)), 0);
                    SyncSelectedWorkingAffixInputs();
                } else {
                    SetWindowTextW(hEditAffixTier_, L"10");
                    SetWindowTextW(hEditAffixExalt_, L"3");
                }
                InvalidateRect(hListCurAffixes_, nullptr, FALSE);
                InvalidateRect(hwnd_, &layout_.curAffixHeaderRc, FALSE);
                SetToast(T(L"已移除选中词条（点击“应用词条”写入游戏）", L"Removed affix (click Apply to write)"), true);
                break;
            }
            case ID_BTN_AFFIX_CLEAR:
                workingAffixes_.clear();
                lastWorkingAffixSel_ = -1;
                SetWindowTextW(hEditAffixTier_, L"10");
                SetWindowTextW(hEditAffixExalt_, L"3");
                workingAffixesDirty_ = true;
                SendMessageW(hListCurAffixes_, LB_SETCOUNT, 0, 0);
                InvalidateRect(hListCurAffixes_, nullptr, FALSE);
                InvalidateRect(hwnd_, &layout_.curAffixHeaderRc, FALSE);
                SetToast(T(L"已清空暂存词条列表（点击“应用词条”写入游戏）", L"Cleared staged affixes (click Apply to write)"), true);
                break;

            case ID_BTN_AFFIX_MAXALL:
                if (workingAffixes_.empty()) { SetToast(T(L"当前没有可升华的词条", L"No affixes to max out"), false); return; }
                for (auto& a : workingAffixes_) {
                    a.level = static_cast<int16_t>(nrfw::kMaxAffixTier);
                    a.exaltStacks = static_cast<int16_t>(nrfw::kMaxAffixExalt);
                }
                SetWindowTextW(hEditAffixTier_, L"10");
                SetWindowTextW(hEditAffixExalt_, L"3");
                workingAffixesDirty_ = true;
                InvalidateRect(hListCurAffixes_, nullptr, FALSE);
                SetToast(T(L"已将全部当前词条设为 10 阶 + 3 层升华（点击“应用词条”生效）",
                           L"Set all affixes to Tier 10 + Exalt 3 (click Apply to write)"), true);
                break;

            case ID_BTN_AFFIX_APPLY: {
                const auto* bagItem = GetSelectedBagItem();
                if (!snapshot_.inWorld || !bagItem) { SetToast(T(L"请先在左侧物品栏选中装备", L"Select a gear slot first"), false); return; }
                if (!bagItem->hasEnchantment) {
                    SetToast(T(L"当前选中的物品不是可附魔装备（仅武器/盾牌/防具/戒指支持词条）",
                               L"Selected item cannot hold affixes (weapons, shields, armor, and rings only)"), false);
                    return;
                }
                LRESULT sel = SendMessageW(hListCurAffixes_, LB_GETCURSEL, 0, 0);
                if (sel >= 0 && static_cast<size_t>(sel) < workingAffixes_.size()) {
                    lastWorkingAffixSel_ = static_cast<int>(sel);
                    CommitCurrentWorkingAffixInputs();
                }
                nrfw::EditItemAffixesRequest req{};
                req.itemRef = bagItem->itemRef;
                req.expectedGuid = bagItem->itemGuid;
                req.affixes = workingAffixes_;
                req.autoUpgradeRarity = true;
                if (!moonknightEngine_.RequestSetBagItemAffixes(snapshot_.worldRevision, req)) return;
                awaitingAffixApplyResult_ = true;
                SetToast(isEn_
                    ? (L"Requested writing " + std::to_wstring(workingAffixes_.size()) + L" affix(es) and recalculating stats")
                    : (L"已请求写入 " + std::to_wstring(workingAffixes_.size()) + L" 条装备词条并重算属性"), true);
                break;
            }

            // ---------------- Tab 3 Commands (Scheme B Hot-Update + Channel Memory) ----------------
            case ID_BTN_UPD_SRC_AUTO:
                venompoolUpdater_.SetUpdateSourcePref(nrfw::UpdateSourcePref::Auto);
                updaterSnap_ = venompoolUpdater_.GetSnapshot();
                SyncUpdaterButtons();
                InvalidateRect(hwnd_, &layout_.updTopBarRc, FALSE);
                InvalidateRect(hwnd_, &layout_.trainerUpdCard, FALSE);
                InvalidateRect(hwnd_, &layout_.zhUpdCard, FALSE);
                SetToast(T(L"已记住更新渠道偏好：自动分流", L"Saved update source: Auto"), true);
                break;
            case ID_BTN_UPD_SRC_GITHUB:
                venompoolUpdater_.SetUpdateSourcePref(nrfw::UpdateSourcePref::GitHub);
                updaterSnap_ = venompoolUpdater_.GetSnapshot();
                SyncUpdaterButtons();
                InvalidateRect(hwnd_, &layout_.updTopBarRc, FALSE);
                InvalidateRect(hwnd_, &layout_.trainerUpdCard, FALSE);
                InvalidateRect(hwnd_, &layout_.zhUpdCard, FALSE);
                SetToast(T(L"已记住更新渠道偏好：海外直连 (GitHub)", L"Saved update source: GitHub"), true);
                break;
            case ID_BTN_UPD_SRC_QUARK:
                venompoolUpdater_.SetUpdateSourcePref(nrfw::UpdateSourcePref::Quark);
                updaterSnap_ = venompoolUpdater_.GetSnapshot();
                SyncUpdaterButtons();
                InvalidateRect(hwnd_, &layout_.updTopBarRc, FALSE);
                InvalidateRect(hwnd_, &layout_.trainerUpdCard, FALSE);
                InvalidateRect(hwnd_, &layout_.zhUpdCard, FALSE);
                SetToast(T(L"已记住更新渠道偏好：国内夸克网盘（免提取码）", L"Saved update source: Quark Drive"), true);
                break;
            case ID_BTN_CHECK_TRAINER: {
                if (!venompoolUpdater_.CheckAllAsync()) {
                    SetToast(T(L"更新检测正在进行中，请稍候", L"Update check already in progress"), true);
                } else {
                    SetToast(T(L"正在检测修改器与汉化包最新版本...", L"Checking trainer & ZH patch updates..."), true);
                }
                break;
            }
            case ID_BTN_APPLY_TRAINER: {
                const bool useQuark = (updaterSnap_.effectiveRoute == nrfw::NetworkRoute::DomesticQuark) ||
                                      !updaterSnap_.trainer.directDownloadReady;
                if (useQuark) {
                    if (venompoolUpdater_.OpenExternalDownloadLink(nrfw::UpdateChannel::Trainer)) {
                        SetToast(T(L"已在默认浏览器打开修改器夸克网盘页面", L"Opened Trainer Quark Drive page"), true);
                    } else {
                        SetToast(T(L"打开夸克网盘链接失败", L"Failed to open Quark Drive link"), false);
                    }
                } else if (updaterSnap_.trainer.updateAvailable) {
                    if (!venompoolUpdater_.StartTrainerSelfUpdateAsync()) {
                        SetToast(T(L"修改器更新正在进行中", L"Trainer update already running"), true);
                    }
                }
                break;
            }
            case ID_BTN_QQ_DOWNLOAD:
                if (reinterpret_cast<INT_PTR>(ShellExecuteW(hwnd_, L"open", L"https://qfile.qq.com/q/HEeMhTzJOW", nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
                    SetToast(T(L"无法打开 QQ 闪传链接", L"Could not open QQ File"), false);
                break;
            case ID_BTN_LINK_TRAINER: {
                const bool useQuark = (updaterSnap_.effectiveRoute == nrfw::NetworkRoute::DomesticQuark);
                if (useQuark) {
                    const std::wstring u = !updaterSnap_.trainer.externalUrl.empty()
                        ? updaterSnap_.trainer.externalUrl : L"https://pan.quark.cn/s/f2975fac53da";
                    CopyPlainTextToClipboard(u);
                    SetToast(T(L"已复制修改器夸克网盘链接（免提取码）", L"Copied Trainer Quark Drive URL"), true);
                } else if (venompoolUpdater_.OpenGitHubReleaseLink(nrfw::UpdateChannel::Trainer)) {
                    SetToast(T(L"已在默认浏览器打开修改器 GitHub Release 页面", L"Opened Trainer GitHub Release"), true);
                }
                break;
            }
            case ID_BTN_CHECK_ZHPATCH: {
                venompoolUpdater_.CheckForUpdateAsync(nrfw::UpdateChannel::ZhPatch);
                break;
            }
            case ID_BTN_APPLY_ZHPATCH: {
                const bool useQuark = (updaterSnap_.effectiveRoute == nrfw::NetworkRoute::DomesticQuark) ||
                                      !updaterSnap_.zhPatch.directDownloadReady;
                if (useQuark) {
                    if (venompoolUpdater_.OpenExternalDownloadLink(nrfw::UpdateChannel::ZhPatch)) {
                        SetToast(T(L"已在默认浏览器打开汉化包夸克网盘页面", L"Opened ZH Patch Quark Drive page"), true);
                    } else {
                        SetToast(T(L"打开夸克网盘链接失败", L"Failed to open Quark Drive link"), false);
                    }
                } else if (updaterSnap_.zhPatch.updateAvailable) {
                    if (updaterSnap_.zhPatch.zhUpdateKind == nrfw::ZhUpdateKind::CoreDll &&
                        nrfw::UpdateManager::IsGameProcessRunning()) {
                        ShowZhDllUpdateDialog();
                    } else if (!venompoolUpdater_.StartZhPatchUpdateAsync(true)) {
                        SetToast(T(L"汉化包更新正在进行中", L"ZH patch update already running"), true);
                    }
                }
                break;
            }
            case ID_BTN_ZH_HOTRELOAD: {
                if (venompoolUpdater_.TriggerZhPatchHotReloadAsync()) {
                    SetToast(T(L"正在后台向游戏发送 F9 热重载指令...", L"Sending F9 hot-reload signal to game..."), true);
                } else {
                    SetToast(T(L"F9 热重载指令正在执行中，请稍候", L"F9 hot-reload already in progress"), true);
                }
                break;
            }
            case ID_BTN_LINK_ZHPATCH: {
                const bool useQuark = (updaterSnap_.effectiveRoute == nrfw::NetworkRoute::DomesticQuark);
                if (useQuark) {
                    const std::wstring u = !updaterSnap_.zhPatch.externalUrl.empty()
                        ? updaterSnap_.zhPatch.externalUrl : L"https://pan.quark.cn/s/41f4b68413eb";
                    CopyPlainTextToClipboard(u);
                    SetToast(T(L"已复制汉化包夸克网盘链接（免提取码）", L"Copied ZH Patch Quark Drive URL"), true);
                } else if (venompoolUpdater_.OpenGitHubReleaseLink(nrfw::UpdateChannel::ZhPatch)) {
                    SetToast(T(L"已在默认浏览器打开汉化包 GitHub Release 页面", L"Opened ZH Patch GitHub Release"), true);
                }
                break;
            }
            case ID_BTN_REFRESH_LOCAL:
                venompoolUpdater_.RefreshLocalState();
                updaterSnap_ = venompoolUpdater_.GetSnapshot();
                if (GetFocus() != hEditGameDir_) {
                    SetWindowTextW(hEditGameDir_,
                                   (!updaterSnap_.config.gameDirOverride.empty()
                                        ? updaterSnap_.config.gameDirOverride
                                        : updaterSnap_.detectedGameDir).c_str());
                }
                SyncUpdaterButtons();
                InvalidateRect(hwnd_, &layout_.zhUpdCard, FALSE);
                InvalidateRect(hwnd_, &layout_.configCard, FALSE);
                SetToast(T(L"已刷新本地游戏目录与汉化包状态", L"Refreshed local game folder and ZH patch state"), true);
                break;
            case ID_BTN_SAVE_GAME_DIR: {
                std::wstring dir = GetEditText(hEditGameDir_);
                const bool saved = venompoolUpdater_.SetGameDirOverride(dir);
                updaterSnap_ = venompoolUpdater_.GetSnapshot();
                InvalidateRect(hwnd_, &layout_.zhUpdCard, FALSE);
                InvalidateRect(hwnd_, &layout_.configCard, FALSE);
                if (!saved) {
                    SetToast(T(L"保存游戏目录失败（配置文件可能为只读）", L"Failed to save game folder (config file may be read-only)"), false);
                } else if (dir.empty()) {
                    SetToast(T(L"已恢复自动检测游戏目录", L"Restored automatic game folder detection"), true);
                } else {
                    const std::wstring exeCheck = dir + L"\\NoRestForTheWicked.exe";
                    const DWORD attrs = GetFileAttributesW(exeCheck.c_str());
                    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                        SetToast(T(L"已保存路径，但未找到 NoRestForTheWicked.exe（仍使用自动检测）",
                                   L"Path saved, but NoRestForTheWicked.exe not found there (falling back to auto-detect)"), false);
                    } else {
                        SetToast(T(L"已保存自定义游戏目录并刷新汉化检测", L"Saved custom game folder and refreshed detection"), true);
                    }
                }
                break;
            }
            case ID_BTN_COPY_DIAG:
                CopyDiagnosticsToClipboard();
                break;
            case ID_BTN_EXPORT_LOG:
                ExportDiagnosticsLog();
                break;
            case ID_BTN_RESTART_ADMIN:
                RestartAsAdministrator();
                break;
            default:
                break;
        }
    }

    void OnHotKey(WPARAM wParam) {
        if (wParam >= HK_QOL_FIRST && wParam < HK_QOL_FIRST + static_cast<WPARAM>(kQolCount)) {
            if (WantsNumpad()) {
                const int idx = static_cast<int>(wParam) - HK_QOL_FIRST;
                moonknightEngine_.AppendDiagnosticLog("UI", "INFO", L"Hotkey QoL #" + std::to_wstring(idx));
                ToggleQolIndex(idx);
            }
            return;
        }
        const int hk = static_cast<int>(wParam);
        switch (hk) {
            case HK_LOCK_HP:             moonknightEngine_.AppendDiagnosticLog("UI", "INFO", L"Hotkey F1 LockHP"); ToggleFeature(ID_TOGGLE_HP); break;
            case HK_LOCK_STAMINA:        moonknightEngine_.AppendDiagnosticLog("UI", "INFO", L"Hotkey F2 LockStamina"); ToggleFeature(ID_TOGGLE_STAMINA); break;
            case HK_INFINITE_FOCUS:      moonknightEngine_.AppendDiagnosticLog("UI", "INFO", L"Hotkey F3 InfiniteFocus"); ToggleFeature(ID_TOGGLE_FOCUS); break;
            case HK_INVINCIBLE:          moonknightEngine_.AppendDiagnosticLog("UI", "INFO", L"Hotkey F4 Invincible"); ToggleFeature(ID_TOGGLE_INVINCIBLE); break;
            case HK_INVISIBLE:           moonknightEngine_.AppendDiagnosticLog("UI", "INFO", L"Hotkey F5 Invisible"); ToggleFeature(ID_TOGGLE_INVISIBLE); break;
            case HK_INFINITE_DURABILITY: moonknightEngine_.AppendDiagnosticLog("UI", "INFO", L"Hotkey F6 InfiniteDurability"); ToggleFeature(ID_TOGGLE_DURABILITY); break;
            case HK_FREE_UPGRADES:       moonknightEngine_.AppendDiagnosticLog("UI", "INFO", L"Hotkey F7 FreeUpgrades"); ToggleFeature(ID_TOGGLE_FREE_UPGRADES); break;
            default: break;
        }
    }

    // ==================== MAIN WINDOW PAINTING ====================

    void PaintMainWindow(HDC targetHdc, const RECT& dirtyRc) {
        RECT cr{};
        GetClientRect(hwnd_, &cr);
        const int cw = cr.right - cr.left;
        const int ch = cr.bottom - cr.top;
        if (cw <= 0 || ch <= 0) return;

        if (!EnsureMainBuffers(targetHdc, cw, ch)) return;
        HDC hdc = mainBackDc_;

        RECT paintRc = dirtyRc;
        if (paintRc.right <= paintRc.left || paintRc.bottom <= paintRc.top) {
            paintRc = cr;
        }

        // Blit ONLY the dirty region from the pre-blended painterly backdrop (zero stretch per frame!)
        BitBlt(hdc, paintRc.left, paintRc.top,
               paintRc.right - paintRc.left, paintRc.bottom - paintRc.top,
               mainBgDc_, paintRc.left, paintRc.top, SRCCOPY);

        int savedDc = SaveDC(hdc);
        IntersectClipRect(hdc, paintRc.left, paintRc.top, paintRc.right, paintRc.bottom);

        auto overlaps = [&](const RECT& rc) -> bool {
            RECT hit{};
            return IntersectRect(&hit, &rc, &paintRc) != FALSE;
        };

        RECT hdrBand = { layout_.headerRc.left, layout_.headerRc.top, layout_.headerRc.right, layout_.headerDivider.bottom };
        if (overlaps(hdrBand)) PaintHeader(hdc);
        if (overlaps(layout_.moonknightFreewareBannerRc)) PaintMoonKnightVenompoolBanner(hdc);

        if (activeTab_ == ActiveTab::Core) {
            if (overlaps(layout_.vitalsCard))      PaintVitalsCard(hdc);
            if (overlaps(layout_.combatStripCard)) PaintCombatStripCard(hdc);
            if (overlaps(layout_.togglesCard))     PaintTogglesCard(hdc);
            if (overlaps(layout_.levelCard))       PaintLevelCard(hdc);
            if (overlaps(layout_.insightsCard))    PaintInsightsCard(hdc);
        } else if (activeTab_ == ActiveTab::Finley) {
            const int leftTopOff = S(40);
            if (worldSubTab_ == WorldSubTab::Finley) {
                if (overlaps(layout_.finleyAreaRc)) {
                    finleyWorldView_.Paint(hdc, snapshot_, animSeconds_, isEn_, dpi_, venompoolFonts_,
                                           moonknightAssets_, &paintRc, leftTopOff, false);
                }
            } else {
                // Shortcuts mode: bottom world control strip + left shortcut list + right pure radar
                if (overlaps(layout_.finleyAreaRc)) {
                    finleyWorldView_.Paint(hdc, snapshot_, animSeconds_, isEn_, dpi_, venompoolFonts_,
                                           moonknightAssets_, &paintRc, leftTopOff, true);
                }
                if (overlaps(layout_.radarCardRc)) {
                    const float curRad = ShortcutRadiusMetersFromIndex(
                        hComboScRadius_ ? static_cast<int>(SendMessageW(hComboScRadius_, CB_GETCURSEL, 0, 0)) : 2);
                    radarWidget_.Paint(hdc, snapshot_, filteredShortcuts_, selectedShortcutGuid_,
                                       curRad, animSeconds_, isEn_, dpi_, venompoolFonts_, moonknightAssets_,
                                       /*showShortcuts=*/true, /*find=*/nullptr, /*rightHeaderReservePx=*/S(74));
                }
                PaintShortcutsTab(hdc, &paintRc);
            }
        } else if (activeTab_ == ActiveTab::Items) {
            PaintItemsTab(hdc, &paintRc);
        } else {
            PaintUpdatesTab(hdc, &paintRc);
        }

        if (overlaps(layout_.toastBar)) PaintToastBar(hdc);

        RestoreDC(hdc, savedDc);

        BitBlt(targetHdc, paintRc.left, paintRc.top,
               paintRc.right - paintRc.left, paintRc.bottom - paintRc.top,
               hdc, paintRc.left, paintRc.top, SRCCOPY);
    }

    void PaintHeader(HDC hdc) {
        if (!DrawUiSprite(hdc, nrfw::UiSprite::LogoHorizontal, layout_.logoRc, 245, true)) {
            DrawTextStyled(hdc, T(L"恶意不息 · Open Beta", L"NRFW · Open Beta"), layout_.logoRc, venompoolFonts_.title, kAccentGold,
                           DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }

        const RECT& sp = layout_.statusPill;

        COLORREF dotColor = kStatusOffline;
        std::wstring statusStr;
        bool isAttachAlert = false;
        if (snapshot_.demoMode || cliOpts_.demoMode) {
            if (snapshot_.riskModeActive) {
                dotColor = RGB(0xEF, 0x53, 0x50);
                statusStr = T(L"[演示] 风险模式", L"[DEMO] Risk Mode");
            } else if (snapshot_.readOnlyForced) {
                dotColor = kStatusWaiting;
                statusStr = T(L"[演示] 只读", L"[DEMO] Read-Only");
            } else {
                dotColor = kAccentGold;
                statusStr = T(L"[演示] 模拟世界", L"[DEMO] Simulated");
            }
        } else if (snapshot_.connected && snapshot_.inWorld) {
            if (snapshot_.riskModeActive) {
                dotColor = RGB(0xEF, 0x53, 0x50);
                statusStr = T(L"风险模式", L"Risk Mode");
            } else if (snapshot_.readOnlyForced) {
                dotColor = kStatusWaiting;
                statusStr = T(L"只读模式", L"Read-Only");
            } else {
                dotColor = snapshot_.writeAllowed || snapshot_.coopAvailable ? kStatusConnected : kStatusWaiting;
                statusStr = snapshot_.realmWriteAllowed ? T(L"单人", L"Solo") : snapshot_.statusMessage;
                if (snapshot_.coopAvailable) {
                    // Keep the player's slot visible in the narrowest status pill.
                    statusStr = std::wstring(T(L"联机测试 P", L"Co-op P")) + std::to_wstring(snapshot_.localPlayer) +
                        (snapshot_.rosterPending ? T(L" · 变化中", L" · …")
                            : L" · " + std::to_wstring(snapshot_.playerCount) + T(L" 人", L" active"));
                }
                if (snapshot_.realmWriteAllowed && snapshot_.pid > 0) {
                    statusStr += L" · PID " + std::to_wstring(snapshot_.pid);
                    if (snapshot_.simBridgeReady && snapshot_.hasVerifiedFrame && snapshot_.hasPredictedFrame) {
                        statusStr += L" · V+P";
                    }
                    statusStr += snapshot_.simBridgeReady
                        ? T(L" · 原生桥", L" · Sim")
                        : T(L" · 桥未就绪", L" · No Sim");
                }
            }
        } else if (snapshot_.connected) {
            dotColor = snapshot_.riskModeActive ? RGB(0xEF, 0x53, 0x50) : kStatusWaiting;
            statusStr = T(L"等待进图", L"Waiting");
            if (snapshot_.pid > 0) {
                statusStr += L" · PID " + std::to_wstring(snapshot_.pid);
            }
            if (snapshot_.riskModeActive) statusStr += T(L" · 风险", L" · Risk");
            else if (snapshot_.readOnlyForced) statusStr += T(L" · 只读", L" · Read-Only");
        } else {
            dotColor = kStatusOffline;
            const uint32_t errCode = snapshot_.lastAttachWin32Error;
            const uint32_t bPid = snapshot_.blockedPid;
            switch (snapshot_.attachError) {
                case nrfw::AttachError::OpenProcessAccessDenied:
                    isAttachAlert = true;
                    statusStr = T(L"权限被拒", L"Access Denied");
                    if (bPid > 0) statusStr += L" · PID " + std::to_wstring(bPid);
                    if (errCode > 0) statusStr += L" (E" + std::to_wstring(errCode) + L")";
                    break;
                case nrfw::AttachError::HandleStripped:
                    isAttachAlert = true;
                    statusStr = T(L"句柄被拦截", L"Blocked by AV");
                    if (bPid > 0) statusStr += L" · PID " + std::to_wstring(bPid);
                    break;
                case nrfw::AttachError::SnapshotFailed:
                    isAttachAlert = true;
                    statusStr = T(L"进程快照失败", L"Snapshot Failed");
                    if (errCode > 0) statusStr += L" (E" + std::to_wstring(errCode) + L")";
                    break;
                case nrfw::AttachError::OpenProcessFailed:
                    isAttachAlert = true;
                    statusStr = T(L"打开进程失败", L"Open Failed");
                    if (bPid > 0) statusStr += L" · PID " + std::to_wstring(bPid);
                    if (errCode > 0) statusStr += L" (E" + std::to_wstring(errCode) + L")";
                    break;
                case nrfw::AttachError::ProcessNotFound:
                default:
                    statusStr = T(L"未检测到游戏", L"Offline");
                    break;
            }
            if (snapshot_.riskModeActive) statusStr += T(L" · 风险", L" · Risk");
            else if (snapshot_.readOnlyForced) statusStr += T(L" · 只读", L" · Read-Only");
        }

        // Clickable tonal status pill with mode switcher menu indicator
        COLORREF pillBg = kBgCard;
        COLORREF pillBorder = statusPillHovered_ ? kBorderGold : CLR_INVALID;
        int pillBorderW = statusPillHovered_ ? 1 : 0;
        if (snapshot_.riskModeActive) {
            pillBg = RGB(0x32, 0x16, 0x16);
            pillBorder = statusPillHovered_ ? RGB(0xEF, 0x6C, 0x6C) : RGB(0xB8, 0x42, 0x42);
            pillBorderW = 1;
        } else if (snapshot_.readOnlyForced) {
            pillBg = RGB(0x24, 0x1F, 0x15);
            pillBorder = statusPillHovered_ ? kBorderGold : RGB(0x8C, 0x6B, 0x32);
            pillBorderW = 1;
        } else if (isAttachAlert) {
            pillBg = RGB(0x27, 0x18, 0x18);
        } else if (snapshot_.demoMode || cliOpts_.demoMode) {
            pillBg = RGB(0x26, 0x20, 0x14);
        } else if (snapshot_.inWorld) {
            pillBg = RGB(0x18, 0x20, 0x1A);
        }
        DrawRoundRect(hdc, sp, S(7), pillBg, pillBorder, pillBorderW);

        const int cy = (sp.top + sp.bottom) / 2;
        if (snapshot_.inWorld || snapshot_.demoMode || cliOpts_.demoMode || snapshot_.riskModeActive) {
            const float pulse = 0.5f + 0.5f * static_cast<float>(std::sin(animSeconds_ * 3.0));
            DrawAlphaGlowDisc(hdc, sp.left + S(12), cy, static_cast<float>(S(6) + pulse * S(3)), dotColor, 72);
        }
        DrawCircle(hdc, sp.left + S(12), cy, S(4), dotColor);

        RECT stRc = { sp.left + S(21), sp.top, sp.right - S(16), sp.bottom };
        const COLORREF stTextCol = snapshot_.riskModeActive
            ? RGB(0xFF, 0xCA, 0xC6)
            : (snapshot_.inWorld
                ? kTextPrimary
                : (isAttachAlert ? kTextAlert : kTextSecondary));
        DrawTextStyled(hdc, statusStr.c_str(), stRc, venompoolFonts_.smallBold,
                       stTextCol,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        RECT caretRc = { sp.right - S(16), sp.top, sp.right - S(4), sp.bottom };
        DrawTextStyled(hdc, L"▾", caretRc, venompoolFonts_.small,
                       statusPillHovered_ ? kTextPrimary : kTextSecondary,
                       DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        if (!DrawUiSprite(hdc, nrfw::UiSprite::DividerWicked, layout_.headerDivider, 155, false)) {
            DrawHLine(hdc, layout_.headerDivider.left, layout_.headerDivider.right,
                      (layout_.headerDivider.top + layout_.headerDivider.bottom) / 2, kBorderSubtle);
        }
    }

    void RequestSwitchAccessMode(nrfw::AccessMode target) {
        if (target == nrfw::AccessMode::RiskAll && snapshot_.accessMode != nrfw::AccessMode::RiskAll) {
            const wchar_t* title = T(L"启用风险模式？", L"Enable Risk Mode?");
            const wchar_t* body = T(
                L"风险模式会放宽联机或未确认会话的写入限制。在 37072 和 37081 中，F7 仍限本地单人王国。\n\n"
                L"启用后可能导致联机不同步、回滚、掉线、崩溃或存档异常，风险由玩家自行承担。\n"
                L"该设置仅在本次运行有效，重启修改器后自动恢复默认。\n\n"
                L"确定要切换到「风险模式」吗？",
                L"Risk Mode relaxes write restrictions in co-op or unverified sessions. On builds 37072 and 37081, F7 still requires a local solo realm.\n\n"
                L"Risk Mode can cause desync, rollbacks, disconnects, crashes, or save corruption. You assume all risk.\n"
                L"Restarting the trainer restores the default mode.\n\n"
                L"Switch to Risk Mode?");
            if (MessageBoxW(hwnd_, body, title, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
                return;
            }
        }
        moonknightEngine_.SetAccessMode(target);
        if (target == nrfw::AccessMode::ReadOnly) {
            SetToast(T(L"已切换为只读模式（已禁止所有写入）", L"Switched to Read-Only mode (all writes blocked)"), true);
        } else if (target == nrfw::AccessMode::RiskAll) {
            SetToast(T(L"已切换为风险模式（风险自负）", L"Switched to Risk Mode (at your own risk)"), false);
        } else {
            SetToast(T(L"已恢复默认自动检测模式", L"Restored default auto-detect mode"), true);
        }
        InvalidateRect(hwnd_, &layout_.statusPill, FALSE);
    }

    void ShowAccessModeMenu() {
        HMENU hMenu = CreatePopupMenu();
        if (!hMenu) return;

        const bool isDefaultReadOnlyWorld =
            snapshot_.accessMode == nrfw::AccessMode::Default && snapshot_.inWorld && !snapshot_.writeAllowed;
        const bool checkReadOnly = snapshot_.readOnlyForced || isDefaultReadOnlyWorld;
        const bool checkRisk = snapshot_.riskModeActive;

        AppendMenuW(hMenu, MF_STRING | (checkReadOnly ? MF_CHECKED : 0), 1,
                    T(L"只读（禁止所有写入）", L"Read-Only (Block all writes)"));
        AppendMenuW(hMenu, MF_STRING | (checkRisk ? MF_CHECKED : 0), 2,
                    T(L"风险（放宽写入限制 · 风险自负）", L"Risk (Fewer restrictions · At your own risk)"));

        const bool showDefault = (snapshot_.accessMode != nrfw::AccessMode::Default) || !isDefaultReadOnlyWorld;
        if (showDefault) {
            AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(hMenu, MF_STRING | (snapshot_.accessMode == nrfw::AccessMode::Default ? MF_CHECKED : 0), 3,
                        T(L"恢复默认（自动检测）", L"Auto Detect (Default)"));
        }

        POINT pt{ layout_.statusPill.right, layout_.statusPill.bottom + S(2) };
        ClientToScreen(hwnd_, &pt);
        const UINT cmd = TrackPopupMenuEx(hMenu, TPM_RIGHTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_NONOTIFY,
                                          pt.x, pt.y, hwnd_, nullptr);
        DestroyMenu(hMenu);

        if (cmd == 1) {
            RequestSwitchAccessMode(nrfw::AccessMode::ReadOnly);
        } else if (cmd == 2) {
            RequestSwitchAccessMode(nrfw::AccessMode::RiskAll);
        } else if (cmd == 3) {
            RequestSwitchAccessMode(nrfw::AccessMode::Default);
        }
    }

    void PaintMoonKnightVenompoolBanner(HDC hdc) {
        const RECT& rc = layout_.moonknightFreewareBannerRc;
        if (rc.right <= rc.left || rc.bottom <= rc.top) return;

        // Quiet, borderless tinted whisper strip — preserves 100% freeware attribution without visual clutter
        DrawRoundRect(hdc, rc, S(6), kMoonKnightBannerBg, CLR_INVALID, 0);
        if (moonknightAssets_.IsLoaded()) {
            moonknightAssets_.DrawSpriteStretchRounded(
                hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::TabActiveWash), rc, S(6), 24, true);
            const int pipSz = S(10);
            const int pipY = (rc.top + rc.bottom - pipSz) / 2;
            DrawUiSprite(hdc, nrfw::UiSprite::PipDiamondOff, { rc.left + S(10), pipY, rc.left + S(10) + pipSz, pipY + pipSz }, 115, true);
            DrawUiSprite(hdc, nrfw::UiSprite::PipDiamondOff, { rc.right - S(10) - pipSz, pipY, rc.right - S(10), pipY + pipSz }, 115, true);
        }

        std::wstring bannerText =
            moonknight_venompool::provenance::ResolveVerifiedFreewareBanner(isEn_);
        if (snapshot_.demoMode || cliOpts_.demoMode) {
            bannerText = (isEn_ ? L"[DEMO MODE — NO GAME MEMORY TOUCHED]  ·  " : L"[演示模式 — 未读取/修改任何游戏进程]  ·  ") + bannerText;
        }
        RECT txtRc = { rc.left + S(26), rc.top, rc.right - S(26), rc.bottom };
        DrawTextStyled(hdc, bannerText.c_str(), txtRc, venompoolFonts_.small,
                       kMoonKnightBannerText,
                       DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }

    void PaintVitalsCard(HDC hdc) {
        const RECT& rc = layout_.vitalsCard;
        std::wstring vitalsSub;
        COLORREF vitalsSubCol = kTextMuted;
        if (snapshot_.inWorld) {
            const int dispHz = std::max(30, static_cast<int>(std::lround(displayRefresh_.hz)));
            vitalsSub = std::to_wstring(dispHz) +
                        std::wstring(T(L"Hz 实时监控 · v", L"Hz Live · v")) + nrfw::kTrainerVersion;
            vitalsSubCol = kTextSecondary;
        } else if (snapshot_.connected && snapshot_.attachError == nrfw::AttachError::ModuleNotFound) {
            vitalsSub = std::wstring(T(L"等待 GameAssembly 加载 · v", L"Waiting for GameAssembly · v")) + nrfw::kTrainerVersion;
            vitalsSubCol = kStatusWaiting;
        } else if (snapshot_.connected && snapshot_.attachError == nrfw::AttachError::RuntimeResolveFailed) {
            vitalsSub = std::wstring(T(L"IL2CPP 元数据解析中 · v", L"Resolving IL2CPP Metadata · v")) + nrfw::kTrainerVersion;
            vitalsSubCol = kStatusWaiting;
        } else if (!snapshot_.connected && snapshot_.attachError == nrfw::AttachError::OpenProcessAccessDenied) {
            vitalsSub = std::wstring(T(L"进程权限被拒 (E", L"Access Denied (E")) +
                        std::to_wstring(snapshot_.lastAttachWin32Error) + L") · v" + nrfw::kTrainerVersion;
            vitalsSubCol = kTextAlert;
        } else if (!snapshot_.connected && snapshot_.attachError == nrfw::AttachError::HandleStripped) {
            vitalsSub = std::wstring(T(L"进程句柄被拦截 · v", L"Handle Blocked by AV · v")) + nrfw::kTrainerVersion;
            vitalsSubCol = kTextAlert;
        } else {
            vitalsSub = std::wstring(T(L"等待进入世界 · v", L"Waiting for World · v")) + nrfw::kTrainerVersion;
        }
        DrawPainterlyCardHeader(hdc, rc, T(L"实时状态", L"Live Vitals"), vitalsSub.c_str(), vitalsSubCol, venompoolFonts_.small);

        auto drawVital = [&](const wchar_t* label, const RECT& barRc,
                             float cur, float maxVal, float trailRatio,
                             nrfw::UiSprite glyphSp,
                             COLORREF fbMain, COLORREF fbTop, COLORREF trailCol) {
            const int midY = (barRc.top + barRc.bottom) / 2;
            int lblLeft = rc.left + S(14);
            if (moonknightAssets_.IsLoaded() && glyphSp != nrfw::UiSprite::Count) {
                const int gSz = S(15);
                RECT gRc = { lblLeft, midY - gSz / 2, lblLeft + gSz, midY - gSz / 2 + gSz };
                DrawUiSprite(hdc, glyphSp, gRc, 235, true);
                lblLeft = gRc.right + S(5);
            }
            RECT lblRc = { lblLeft, midY - S(10), barRc.left - S(4), midY + S(10) };
            DrawTextStyled(hdc, label, lblRc, venompoolFonts_.body, kTextPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            const float ratio = (snapshot_.inWorld && maxVal > 0.0f) ? std::clamp(cur / maxVal, 0.0f, 1.0f) : 0.0f;
            const float ghostRatio = std::clamp(trailRatio, ratio, 1.0f);
            DrawVitalBar(hdc, barRc, ratio, fbMain, fbTop, dpi_, ghostRatio, trailCol);

            std::wstring valStr = FormatVitalPair(cur, maxVal, snapshot_.inWorld);
            RECT valRc = { barRc.right + S(6), midY - S(10), rc.right - S(14), midY + S(10) };
            DrawTextStyled(hdc, valStr.c_str(), valRc, venompoolFonts_.monoBold,
                           snapshot_.inWorld ? kTextPrimary : kTextMuted,
                           DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        };

        drawVital(T(L"生命 HP", L"Health"),   layout_.hpBarTrack,      snapshot_.hp,      snapshot_.maxHp,      hpTrailRatio_,
                  nrfw::UiSprite::IconVitalHealth,  kHpColor,      kHpHighlight,      kHpTrail);
        drawVital(T(L"体力 STA", L"Stamina"), layout_.staminaBarTrack, snapshot_.stamina, snapshot_.maxStamina, staminaTrailRatio_,
                  nrfw::UiSprite::IconVitalStamina, kStaminaColor, kStaminaHighlight, kStaminaTrail);
        drawVital(T(L"专注 FOC", L"Focus"),   layout_.focusBarTrack,   snapshot_.focus,   snapshot_.maxFocus,   focusTrailRatio_,
                  nrfw::UiSprite::IconVitalFocus,   kFocusColor,   kFocusHighlight,   kFocusTrail);
    }

    void PaintTogglesCard(HDC hdc) {
        const RECT& rc = layout_.togglesCard;
        DrawRoundRect(hdc, rc, S(10), kBgCard, CLR_INVALID, 0);

        if (coreSubTab_ == CoreSubTab::Loadouts) {
            DrawTextStyled(hdc, T(L"方案:", L"Load:"), layout_.loadoutSelLabelRc,
                           venompoolFonts_.smallBold, kTextSecondary,
                           DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            DrawTextStyled(hdc, T(L"名称:", L"Name:"), layout_.loadoutNameLabelRc,
                           venompoolFonts_.smallBold, kTextSecondary,
                           DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            DrawInputWell(hdc, layout_.loadoutNameFrame, S(4), GetFocus() == hEditLoadoutName_, true);

            const RECT& sumRc = layout_.loadoutSummaryRc;
            if (sumRc.right > sumRc.left && sumRc.bottom > sumRc.top) {
                DrawRoundRect(hdc, sumRc, S(7), kBgCardElevated, kBorderSubtle, 1);
                const int padX = S(10);
                const int padY = S(7);
                const int inL = sumRc.left + padX;
                const int inR = sumRc.right - padX;
                const int inH = std::max(S(32), static_cast<int>(sumRc.bottom - sumRc.top) - padY * 2);
                const int lineH = std::max(S(15), std::min(S(24), inH / 5));
                int y = sumRc.top + padY;

                const auto* selPreset = GetSelectedLoadout();
                if (selPreset) {
                    const std::wstring clsName = (selPreset->boundClassId > 0)
                        ? GetClassName(selPreset->boundClassId, isEn_)
                        : std::wstring(T(L"未绑定职业", L"Any Class"));
                    const std::wstring title = L"★ " + selPreset->name + L"  ·  " + clsName;
                    DrawTextStyled(hdc, title.c_str(), { inL, y, inR, y + lineH },
                                   venompoolFonts_.bodyBold, kAccentGold,
                                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                    y += lineH + S(2);

                    size_t eqCount = 0;
                    for (const auto& eq : selPreset->equipment) {
                        if (!eq.empty && eq.itemGuid != 0) ++eqCount;
                    }
                    const size_t coreCnt = CountNonZeroGuids(selPreset->cores);
                    const size_t runeCnt = CountNonZeroGuids(selPreset->utilityRunes);
                    const size_t traitCnt = CountNonZeroGuids(selPreset->classTraits);
                    const std::wstring counts = isEn_
                        ? (L"Preset: Gear " + std::to_wstring(eqCount) + L"/13 · Cores " + std::to_wstring(coreCnt) +
                           L"/6 · Runes " + std::to_wstring(runeCnt) + L"/8 · Traits " + std::to_wstring(traitCnt) + L"/6")
                        : (L"方案内含: 装备 " + std::to_wstring(eqCount) + L"/13 · 核心 " + std::to_wstring(coreCnt) +
                           L"/6 · 符文 " + std::to_wstring(runeCnt) + L"/8 · 特质 " + std::to_wstring(traitCnt) + L"/6");
                    DrawTextStyled(hdc, counts.c_str(), { inL, y, inR, y + lineH },
                                   venompoolFonts_.small, kTextPrimary,
                                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                    y += lineH + S(4);
                } else {
                    DrawTextStyled(hdc, T(L"暂无已保存的配装方案", L"No saved loadouts yet"),
                                   { inL, y, inR, y + lineH },
                                   venompoolFonts_.bodyBold, kTextSecondary,
                                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                    y += lineH + S(2);
                    DrawTextStyled(hdc, T(L"进入游戏后点击「保存当前」即可记录整套装备/核心/符文/特质",
                                          L"Enter world & click Save Cur to snapshot gear, cores, runes & traits"),
                                   { inL, y, inR, y + lineH },
                                   venompoolFonts_.small, kTextMutedLift,
                                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                    y += lineH + S(4);
                }

                DrawHLine(hdc, inL, inR, y, kBorderSubtle);
                y += S(5);

                const size_t liveEq = CountEquippedCoreSlots(snapshot_);
                const size_t liveCores = CountNonZeroGuids(snapshot_.equippedCores);
                const size_t liveRunes = CountNonZeroGuids(snapshot_.utilityRunes);
                const size_t liveTraits = CountNonZeroGuids(snapshot_.classTraits);
                const std::wstring liveClass = (snapshot_.inWorld && snapshot_.activeClassId > 0)
                    ? GetClassName(snapshot_.activeClassId, isEn_)
                    : std::wstring(T(L"未进世界", L"Offline"));
                const std::wstring liveLine = isEn_
                    ? (L"Live (" + liveClass + L"): Gear " + std::to_wstring(liveEq) + L"/13 · Cores " +
                       std::to_wstring(liveCores) + L"/6 · Runes " + std::to_wstring(liveRunes) +
                       L"/8 · Traits " + std::to_wstring(liveTraits) + L"/6")
                    : (L"当前角色 (" + liveClass + L"): 装备 " + std::to_wstring(liveEq) + L"/13 · 核心 " +
                       std::to_wstring(liveCores) + L"/6 · 符文 " + std::to_wstring(liveRunes) +
                       L"/8 · 特质 " + std::to_wstring(liveTraits) + L"/6");
                DrawTextStyled(hdc, liveLine.c_str(), { inL, y, inR, y + lineH },
                               venompoolFonts_.small, snapshot_.inWorld ? kTextSecondary : kTextMuted,
                               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                y += lineH + S(3);

                const wchar_t* gateText = T(L"就绪 · 脱战即可一键切换装备/核心/符文/特质",
                                            L"Ready · Out-of-combat 1-click gear, core, rune & trait swap");
                COLORREF gateColor = kAccentSage;
                if (!snapshot_.inWorld) {
                    gateText = T(L"未进入世界 · 请先进入离线单人王国",
                                 L"Not in world · Enter an offline solo realm first");
                    gateColor = kTextMutedLift;
                } else if (!snapshot_.realmWriteAllowed) {
                    gateText = T(L"联机/非单人模式 · 已禁用一键换装（仅限离线单人王国）",
                                 L"Co-op / non-solo · Loadout apply disabled (solo realm only)");
                    gateColor = kTextAlert;
                } else if (!snapshot_.loadoutsAvailable) {
                    gateText = T(L"换装桥未就绪 · 等待游戏仿真帧同步…",
                                 L"Loadout bridge not ready · Waiting for simulation frame…");
                    gateColor = kAccentAmber;
                } else if (snapshot_.inCombat) {
                    gateText = T(L"战斗中 · 禁止切换配装，脱战后自动解锁",
                                 L"In combat · Switch locked until combat ends");
                    gateColor = kTextAlert;
                }
                const LONG gateBot = std::min<LONG>(sumRc.bottom - S(4), static_cast<LONG>(y + lineH + S(4)));
                if (gateBot > y) {
                    DrawTextStyled(hdc, gateText, { inL, y, inR, gateBot },
                                   venompoolFonts_.smallBold, gateColor,
                                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                }
            }

            RECT footRc = { rc.left + S(14), rc.bottom - S(19), rc.right - S(14), rc.bottom - S(3) };
            DrawTextStyled(hdc, T(L"本地 loadouts.json 持久化 · 与网页/手机端互通 · Ctrl+K 快捷切换",
                                  L"Saved to local loadouts.json · Shared with Web/Mobile · Ctrl+K quick swap"),
                           footRc, venompoolFonts_.small, kTextMutedLift, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            return;
        }

        if (coreSubTab_ == CoreSubTab::Rates) {
            const wchar_t* titlesZh[3] = { L"采集掉落倍率 (1–10×)", L"经验获取倍率 (1–10×)", L"职业洞察倍率 (1–10×)" };
            const wchar_t* titlesEn[3] = { L"Gather Drops (1–10×)", L"XP Gain (1–10×)", L"Insight Gain (1–10×)" };
            for (int i = 0; i < 3; ++i) {
                const auto& rr = layout_.rateRows_[static_cast<size_t>(i)];
                if (rr.cardRc.right <= rr.cardRc.left || rr.cardRc.bottom <= rr.cardRc.top) continue;
                const bool avail = IsRateRowAvailable(i);
                const float curVal = (rateDragIdx_ == i) ? ratePreviewVal_ : GetLiveRateValue(i);
                const bool boosted = curVal > 1.0f;
                const float minV = (i == 0) ? static_cast<float>(nrfw::kMinGatherDropMultiplier)
                                 : (i == 1) ? nrfw::kMinExpMultiplier : nrfw::kMinInsightMultiplier;
                const float maxV = (i == 0) ? static_cast<float>(nrfw::kMaxGatherDropMultiplier)
                                 : (i == 1) ? nrfw::kMaxExpMultiplier : nrfw::kMaxInsightMultiplier;
                const float ratio = std::clamp((curVal - minV) / std::max(0.001f, maxV - minV), 0.0f, 1.0f);

                DrawRoundRect(hdc, rr.cardRc, S(7),
                              boosted ? kToggleOnBg : kBgCardElevated,
                              boosted ? RGB(0x61, 0x4E, 0x2F) : kBorderSubtle, 1);

                DrawTextStyled(hdc, isEn_ ? titlesEn[i] : titlesZh[i], rr.titleRc,
                               venompoolFonts_.smallBold, avail ? kTextPrimary : kTextMuted,
                               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

                const bool isRealmRow = (i == 0);
                const wchar_t* badgeTxt = isRealmRow
                    ? (snapshot_.riskModeActive ? T(L"风险解锁", L"Risk") : T(L"仅单人", L"Solo"))
                    : T(L"个人可用", L"Personal");
                const COLORREF badgeBg = isRealmRow
                    ? (snapshot_.riskModeActive ? RGB(0x36, 0x26, 0x16) : RGB(0x28, 0x22, 0x1C))
                    : RGB(0x18, 0x26, 0x1C);
                const COLORREF badgeFg = !avail ? kTextMuted
                    : (isRealmRow ? (snapshot_.riskModeActive ? kAccentAmber : kAccentGold) : kAccentSage);
                DrawPillBadge(hdc, rr.badgeRc, badgeTxt, venompoolFonts_.small, badgeBg, badgeFg, CLR_INVALID, S(4));

                RECT frame = rr.valueRc;
                frame.right -= S(13);
                DrawInputWell(hdc, frame, S(4), GetFocus() == hRateEdits_[i], true);
                DrawTextStyled(hdc, L"×", rr.valueRc, venompoolFonts_.monoBold,
                               !avail ? kTextMuted : (boosted ? kAccentGold : kTextPrimary),
                               DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

                // Slider track
                const RECT& tr = rr.trackRc;
                if (tr.right > tr.left) {
                    DrawRoundRect(hdc, tr, S(3), RGB(32, 35, 44), RGB(58, 63, 76), 1);
                    const int trW = std::max(1, static_cast<int>(tr.right - tr.left));
                    const int thumbX = tr.left + static_cast<int>(std::lround(ratio * static_cast<float>(trW)));
                    const int thumbY = (tr.top + tr.bottom) / 2;
                    if (thumbX > tr.left) {
                        RECT fillRc = { tr.left, tr.top, std::min<LONG>(tr.right, static_cast<LONG>(thumbX + S(1))), tr.bottom };
                        DrawRoundRect(hdc, fillRc, S(3), avail ? (isRealmRow ? kAccentGold : kAccentSage) : kTextMuted, CLR_INVALID, 0);
                    }
                    const bool hot = (rateDragIdx_ == i || rateHoverSlider_ == i);
                    const int thumbR = hot ? S(6) : S(5);
                    if (hot && avail) {
                        DrawAlphaGlowDisc(hdc, thumbX, thumbY, static_cast<float>(thumbR + S(3)),
                                          isRealmRow ? kAccentGold : kAccentSage, 75);
                    }
                    DrawCircle(hdc, thumbX, thumbY, thumbR, avail ? kTextPrimary : kTextMuted);
                    DrawCircle(hdc, thumbX, thumbY, std::max(2, thumbR - S(2)),
                               avail ? (isRealmRow ? kAccentGold : kAccentSage) : RGB(90, 94, 108));
                }

                // 5 Preset chips (1x / 2x / 3x / 5x / 10x)
                for (int ci = 0; ci < 5; ++ci) {
                    const RECT& cRc = rr.chipRcs[static_cast<size_t>(ci)];
                    const int32_t presetVal = kRatePresets[static_cast<size_t>(ci)];
                    const bool isAct = (curVal == static_cast<float>(presetVal));
                    const bool isHov = avail && (rateHoverChipRow_ == i && rateHoverChipIdx_ == ci);
                    wchar_t cBuf[12]{};
                    std::swprintf(cBuf, 12, L"%d×", presetVal);
                    DrawRoundRect(hdc, cRc, S(4),
                                  !avail ? kBgInput : (isAct ? kAccentGoldDim : (isHov ? kBtnHover : kBtnBg)),
                                  !avail ? CLR_INVALID : (isAct ? kBorderGold : (isHov ? kBorderHover : CLR_INVALID)),
                                  (avail && (isAct || isHov)) ? 1 : 0);
                    DrawTextStyled(hdc, cBuf, cRc, venompoolFonts_.smallBold,
                                   !avail ? kTextMuted : (isAct ? kAccentGold : kTextSecondary),
                                   DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                }
            }
        }

        // Parry window multiplier slider + numeric input row
        if (layout_.parryRowRc.right > layout_.parryRowRc.left) {
            DrawHLine(hdc, layout_.parryRowRc.left, layout_.parryRowRc.right,
                      layout_.parryRowRc.top - S(3), kBorderSubtle);
            const bool parryReady = snapshot_.realmWriteAllowed && snapshot_.qol.parryWindowAvailable;
            const float curMult = std::clamp(
                parryDragging_ ? parryPreviewMult_ : snapshot_.qol.parryWindowMultiplier,
                1.0f, 3.0f);
            const float ratio = std::clamp((curMult - 1.0f) / 2.0f, 0.0f, 1.0f);

            DrawTextStyled(hdc, T(L"弹反窗口:", L"Parry Win:"),
                           layout_.parryLabelRc, venompoolFonts_.smallBold,
                           parryReady ? kTextSecondary : kTextMuted,
                           DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

            const RECT& tr = layout_.parryTrackRc;
            if (tr.right > tr.left) {
                DrawRoundRect(hdc, tr, S(3), RGB(32, 35, 44), RGB(58, 63, 76), 1);
                const int trW = std::max(1, static_cast<int>(tr.right - tr.left));
                const int thumbX = tr.left + static_cast<int>(std::lround(ratio * static_cast<float>(trW)));
                const int thumbY = (tr.top + tr.bottom) / 2;
                if (thumbX > tr.left) {
                    RECT fillRc = { tr.left, tr.top, std::min<LONG>(tr.right, static_cast<LONG>(thumbX + S(1))), tr.bottom };
                    DrawRoundRect(hdc, fillRc, S(3), parryReady ? kAccentGold : kTextMuted, CLR_INVALID, 0);
                }
                const int thumbR = (parryDragging_ || parryHovered_) ? S(7) : S(6);
                if (parryDragging_ || parryHovered_) {
                    DrawAlphaGlowDisc(hdc, thumbX, thumbY, static_cast<float>(thumbR + S(3)),
                                      parryReady ? kAccentGold : kTextMuted, 75);
                }
                DrawCircle(hdc, thumbX, thumbY, thumbR, parryReady ? kTextPrimary : kTextMuted);
                DrawCircle(hdc, thumbX, thumbY, std::max(2, thumbR - S(2)),
                           parryReady ? kAccentGold : RGB(90, 94, 108));
            }

            DrawInputWell(hdc, layout_.parryEditFrame, S(4), GetFocus() == hEditParryMult_, true);
            DrawTextStyled(hdc, L"×", layout_.parryUnitRc, venompoolFonts_.smallBold,
                           parryReady ? kTextSecondary : kTextMuted,
                           DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }

        RECT footRc = { rc.left + S(14), rc.bottom - S(19), rc.right - S(14), rc.bottom - S(3) };
        std::wstring coop = T(L"F1–F6 仅本人 · 可能回滚或不同步", L"F1–F6 self only · May roll back or desync");
        if (snapshot_.rosterPending) {
            coop = T(L"成员变化中 · 仅本人，可能回滚或不同步", L"Roster changing · Self only, rollback possible");
        } else if (snapshot_.predictionLead) {
            coop = std::wstring(T(L"本机预测 +", L"Local prediction +")) +
                std::to_wstring(*snapshot_.predictionLead) + T(L" 帧 · ", L" frames · ") + coop;
        }
        DrawTextStyled(hdc, coreSubTab_ == CoreSubTab::Rates
            ? T(L"采集限单人整数倍 · 经验和洞察每次调节 0.05× · 退出自动还原",
                L"Gather uses whole numbers in solo play · XP and Insight step by 0.05×")
            : coreSubTab_ == CoreSubTab::Extra
            ? (snapshot_.coopAvailable
                ? T(L"主机和队友均限 F1–F6，F7 和扩展仅限单人", L"Hosts and guests · F1–F6 only. F7 and extras require solo play.")
                : T(L"离线单人 · 开启 Num Lock 后使用小键盘 1–7", L"Offline solo · Enable Num Lock for Num 1–7"))
            : snapshot_.pendingToggleMask
            ? T(L"… 表示尚未在两帧确认，再按对应热键可取消", L"… Awaiting both frames. Press again to cancel.")
            : snapshot_.coopAvailable
            ? coop.c_str()
            : T(L"F7 仅限离线单人，免材料和金钱，关闭或退出后恢复原价",
                              L"F7 · Offline solo only · Includes Danos projects"),
                       footRc, venompoolFonts_.small, kTextMutedLift, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    void PaintCombatStripCard(HDC hdc) {
        const RECT& rc = layout_.combatStripCard;
        if (rc.right <= rc.left || rc.bottom <= rc.top) return;
        DrawRoundRect(hdc, rc, S(9), kBgCard, CLR_INVALID, 0);
        if (moonknightAssets_.IsLoaded()) {
            moonknightAssets_.DrawSpriteRoundedCover(
                hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::CanvasWashMist), rc, S(9), 28, true);
        }

        const auto& c = snapshot_.combat;
        const int padX = S(10);
        const int colW = (rc.right - rc.left - 2 * padX) / 4;
        const int topY = rc.top + S(5);
        const int midY = rc.top + (rc.bottom - rc.top) / 2;
        const int botY = rc.bottom - S(5);

        auto drawStat = [&](int col, const wchar_t* lbl, const std::wstring& val, COLORREF vCol) {
            const int x0 = rc.left + padX + col * colW;
            const int x1 = x0 + colW - S(6);
            if (col > 0) FillSolidRect(hdc, { x0 - S(4), rc.top + S(9), x0 - S(3), rc.bottom - S(9) }, RGB(0x28, 0x23, 0x1D));
            DrawTextStyled(hdc, lbl, { x0, topY, x1, midY + S(1) }, venompoolFonts_.small, kTextMutedLift,
                           DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawTextStyled(hdc, val.c_str(), { x0, midY - S(1), x1, botY }, venompoolFonts_.monoBold, vCol,
                           DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        };

        if (!snapshot_.inWorld || !c.available) {
            DrawTextStyled(hdc, T(L"战斗遥测 · 进入世界后自动显示护甲 / 韧性 / 负重 / 暴击 / 移速 / 区域",
                                  L"Combat Telemetry · Armor / Poise / Load / Crit / Speed sync in world"),
                           rc, venompoolFonts_.small, kTextMutedLift, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            return;
        }

        wchar_t buf[64]{};
        std::swprintf(buf, 64, L"%.0f (%.0f%%)", static_cast<double>(c.armor), static_cast<double>(c.damageReduction));
        drawStat(0, T(L"护甲 / 减伤", L"ARMOR / DR"), buf, kTextPrimary);

        std::swprintf(buf, 64, L"%.0f / %.0f", static_cast<double>(c.poise), static_cast<double>(c.maxPoise));
        drawStat(1, T(L"韧性 POISE", L"POISE"), buf, snapshot_.qol.infinitePoise ? kAccentGold : kAccentCyan);

        const wchar_t* wName = T(L"未知", L"—");
        COLORREF wCol = kTextPrimary;
        if (c.weightClassValid) {
            switch (c.weightClass) {
                case 0: wName = T(L"轻盈", L"Light");  wCol = kAccentSage; break;
                case 1: wName = T(L"适中", L"Normal"); wCol = kAccentGold; break;
                case 2: wName = T(L"沉重", L"Heavy");  wCol = kAccentAmber; break;
                default: wName = T(L"超重", L"Enc");   wCol = kTextAlert; break;
            }
        }
        std::swprintf(buf, 64, L"%.0f%% %ls", static_cast<double>(c.equipLoadRatio * 100.0f), wName);
        drawStat(2, T(L"负重 LOAD", L"EQUIP LOAD"), buf, wCol);

        std::swprintf(buf, 64, L"%.0f%% · %.2fx", static_cast<double>(c.critChancePct), static_cast<double>(c.critMultiplier));
        drawStat(3, T(L"暴击 · 区域", L"CRIT / DMG"), buf, kAccentGoldHover);
    }

    struct QolItemDesc {
        const wchar_t* zh;
        const wchar_t* en;
        bool on;
        bool avail;
    };

    std::array<QolItemDesc, kQolCount> GetQolItems() const noexcept {
        const auto& q = snapshot_.qol;
        return {{
            { L"无限韧性",       L"Infinite Poise",  q.infinitePoise,   q.infinitePoiseAvailable },
            { L"无视装备需求",   L"Ignore Item Req", q.ignoreItemReqs,  q.ignoreItemReqsAvailable },
            { L"必掉撕裂物",     L"Force Torn Drop", q.forceTornDrops,  q.forceTornDropsAvailable },
            { L"无损钓鱼",       L"Lossless Fish",   q.losslessFishing, q.losslessFishingAvailable },
            { L"仅钓稀有鱼",     L"Rare-Only Fish",  q.rareOnlyFishing, q.rareOnlyFishingAvailable },
            { L"秒杀(单人慎用)", L"Instagib(Solo!)", q.instagib,        q.instagibAvailable },
            { L"零负重(轻滚)",   L"Zero Weight",     q.weightless,      q.weightlessAvailable },
        }};
    }

    std::array<HWND, 7> BasicTiles() const noexcept {
        return {hToggleHp_, hToggleStamina_, hToggleFocus_, hToggleInvincible_,
                hToggleInvisible_, hToggleDurability_, hToggleFreeUpgrades_};
    }

    std::array<HWND, 6> LoadoutControls() const noexcept {
        return {hComboLoadouts_, hBtnLoadoutRefresh_, hEditLoadoutName_,
                hBtnLoadoutSave_, hBtnLoadoutApply_, hBtnLoadoutDel_};
    }

    template <size_t N>
    static size_t CountNonZeroGuids(const std::array<int64_t, N>& arr) noexcept {
        size_t n = 0;
        for (int64_t g : arr) if (g != 0) ++n;
        return n;
    }

    static size_t CountEquippedCoreSlots(const nrfw::LiveSnapshot& snap) noexcept {
        size_t n = 0;
        for (int32_t slot : nrfw::kLoadoutCoreEquipSlots) {
            for (const auto& item : snap.bagItems) {
                if (item.equipped && item.equipSlotIndex == slot) {
                    ++n;
                    break;
                }
            }
        }
        return n;
    }

    static bool QueryLoadoutsFileMtime(FILETIME& outMtime) noexcept {
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        const std::wstring path = nrfw::GetLoadoutsFilePath();
        if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) {
            outMtime = {};
            return false;
        }
        outMtime = fad.ftLastWriteTime;
        return true;
    }

    void PollLoadoutsDiskChange() {
        const ULONGLONG now = GetTickCount64();
        if (now - lastLoadoutsPollMs_ < 2500) return;
        lastLoadoutsPollMs_ = now;
        FILETIME ft{};
        const bool exists = QueryLoadoutsFileMtime(ft);
        const bool changed = (exists != loadoutsFileMtimeValid_) ||
            (exists && (ft.dwLowDateTime != loadoutsFileMtime_.dwLowDateTime ||
                        ft.dwHighDateTime != loadoutsFileMtime_.dwHighDateTime));
        if (changed) {
            RefreshLoadoutsCombo(true);
            SyncLoadoutButtons();
            if (activeTab_ == ActiveTab::Core && coreSubTab_ == CoreSubTab::Loadouts) {
                InvalidateRect(hwnd_, &layout_.togglesCard, FALSE);
            }
        }
    }

    const nrfw::LoadoutPreset* GetSelectedLoadout() const noexcept {
        if (!hComboLoadouts_ || loadoutsList_.empty()) return nullptr;
        const int sel = static_cast<int>(SendMessageW(hComboLoadouts_, CB_GETCURSEL, 0, 0));
        if (sel < 0 || static_cast<size_t>(sel) >= loadoutsList_.size()) return nullptr;
        return &loadoutsList_[static_cast<size_t>(sel)];
    }

    void RefreshLoadoutsCombo(bool forceReload, const std::string& selectId = {}) {
        std::string prevId = selectId;
        if (prevId.empty()) {
            if (const auto* cur = GetSelectedLoadout()) {
                prevId = cur->id;
            }
        }
        if (forceReload || !loadoutsLoaded_) {
            loadoutsList_ = nrfw::LoadLoadouts();
            loadoutsLoaded_ = true;
            loadoutsFileMtimeValid_ = QueryLoadoutsFileMtime(loadoutsFileMtime_);
            lastLoadoutsPollMs_ = GetTickCount64();
        }
        if (!hComboLoadouts_) return;
        SendMessageW(hComboLoadouts_, CB_RESETCONTENT, 0, 0);
        if (loadoutsList_.empty()) {
            SendMessageW(hComboLoadouts_, CB_ADDSTRING, 0,
                         reinterpret_cast<LPARAM>(T(L"（暂无已存配装）", L"(No saved loadouts)")));
            SendMessageW(hComboLoadouts_, CB_SETCURSEL, 0, 0);
            EnableWindow(hComboLoadouts_, FALSE);
            InvalidateRect(hComboLoadouts_, nullptr, FALSE);
            return;
        }
        int targetSel = 0;
        for (size_t i = 0; i < loadoutsList_.size(); ++i) {
            const auto& p = loadoutsList_[i];
            std::wstring label = p.name;
            if (p.boundClassId > 0) {
                label += L" · ";
                label += GetClassName(p.boundClassId, isEn_);
            }
            SendMessageW(hComboLoadouts_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
            if (!prevId.empty() && p.id == prevId) {
                targetSel = static_cast<int>(i);
            }
        }
        EnableWindow(hComboLoadouts_, TRUE);
        SendMessageW(hComboLoadouts_, CB_SETCURSEL, static_cast<WPARAM>(targetSel), 0);
        InvalidateRect(hComboLoadouts_, nullptr, FALSE);
    }

    void SyncLoadoutButtons() {
        const bool hasSel = (GetSelectedLoadout() != nullptr);
        const bool canSave = snapshot_.inWorld;
        const bool canApply = hasSel && snapshot_.inWorld && snapshot_.realmWriteAllowed &&
                              snapshot_.loadoutsAvailable && !snapshot_.inCombat;
        if (hBtnLoadoutSave_) {
            SetButtonTitleAndEnabled(ID_BTN_LOADOUT_SAVE, hBtnLoadoutSave_, T(L"保存当前", L"Save Cur"), canSave);
        }
        if (hBtnLoadoutApply_) {
            SetButtonTitleAndEnabled(ID_BTN_LOADOUT_APPLY, hBtnLoadoutApply_, T(L"一键切换配装", L"Apply Loadout"), canApply);
        }
        if (hBtnLoadoutDel_) {
            SetButtonTitleAndEnabled(ID_BTN_LOADOUT_DEL, hBtnLoadoutDel_, T(L"删除", L"Delete"), hasSel);
        }
    }

    static std::wstring TrimWideCopy(const std::wstring& s) {
        const size_t first = s.find_first_not_of(L" \t\r\n");
        if (first == std::wstring::npos) return {};
        const size_t last = s.find_last_not_of(L" \t\r\n");
        return s.substr(first, last - first + 1);
    }

    void SaveCurrentLoadout() {
        if (!snapshot_.inWorld) {
            SetToast(T(L"请先进入游戏世界后再保存当前配装", L"Enter the game world first to save a loadout"), false);
            return;
        }
        std::wstring name = hEditLoadoutName_ ? TrimWideCopy(GetEditText(hEditLoadoutName_)) : std::wstring{};
        if (name.empty()) {
            SYSTEMTIME st{};
            GetLocalTime(&st);
            wchar_t timeBuf[16]{};
            std::swprintf(timeBuf, 16, L"%02u:%02u", static_cast<unsigned>(st.wHour), static_cast<unsigned>(st.wMinute));
            const std::wstring base = (snapshot_.activeClassId > 0)
                ? GetClassName(snapshot_.activeClassId, isEn_)
                : std::wstring(T(L"配装", L"Build"));
            name = base + L" " + timeBuf;
        }
        nrfw::LoadoutPreset preset = nrfw::CaptureLoadoutFromSnapshot(snapshot_, name);
        std::string savedId;
        if (!nrfw::SaveLoadout(preset, &savedId)) {
            SetToast(T(L"保存配装失败，请检查本地写入权限", L"Failed to save loadout to disk"), false);
            return;
        }
        if (hEditLoadoutName_) SetWindowTextW(hEditLoadoutName_, L"");
        RefreshLoadoutsCombo(true, savedId);
        SyncLoadoutButtons();
        InvalidateRect(hwnd_, &layout_.togglesCard, FALSE);
        SetToast((isEn_ ? L"Saved loadout: " : L"已保存配装方案: ") + name, true);
    }

    void ApplyLoadoutPreset(const nrfw::LoadoutPreset& preset) {
        if (!snapshot_.inWorld) {
            SetToast(T(L"请先进入离线单人王国后再切换配装", L"Enter an offline solo realm first"), false);
            return;
        }
        if (!snapshot_.realmWriteAllowed) {
            SetToast(T(L"一键换装仅限离线单人王国（联机已禁用）", L"Loadout swap is offline solo only"), false);
            return;
        }
        if (!snapshot_.loadoutsAvailable) {
            SetToast(T(L"换装桥尚未就绪，请稍候重试", L"Loadout bridge not ready yet"), false);
            return;
        }
        if (snapshot_.inCombat) {
            SetToast(T(L"战斗中禁止切换配装，请脱战后重试", L"Cannot switch loadout while in combat"), false);
            return;
        }
        if (!moonknightEngine_.RequestApplyLoadout(snapshot_.worldRevision, preset)) {
            SetToast(T(L"提交配装切换失败，请确认当前会话未变化", L"Failed to queue loadout apply"), false);
            return;
        }
        NotifyUiInteraction(0.5);
        SetToast((isEn_ ? L"Applying loadout: " : L"正在切换配装: ") + preset.name, true);
    }

    void ApplySelectedLoadout() {
        const auto* sel = GetSelectedLoadout();
        if (!sel) {
            SetToast(T(L"请先选择一个已保存的配装方案", L"Select a saved loadout first"), false);
            return;
        }
        ApplyLoadoutPreset(*sel);
    }

    void DeleteSelectedLoadout() {
        const auto* sel = GetSelectedLoadout();
        if (!sel) {
            SetToast(T(L"没有可删除的配装方案", L"No loadout selected to delete"), false);
            return;
        }
        const std::wstring name = sel->name;
        if (!nrfw::DeleteLoadout(sel->id)) {
            SetToast(T(L"删除配装方案失败", L"Failed to delete loadout"), false);
            return;
        }
        RefreshLoadoutsCombo(true);
        SyncLoadoutButtons();
        InvalidateRect(hwnd_, &layout_.togglesCard, FALSE);
        SetToast((isEn_ ? L"Deleted loadout: " : L"已删除配装方案: ") + name, true);
    }

    void ShowCorePage(CoreSubTab tab) {
        const bool core = activeTab_ == ActiveTab::Core;
        if (rateDragIdx_ >= 0 && (!core || tab != CoreSubTab::Rates)) {
            rateDragIdx_ = -1;
            if (GetCapture() == hwnd_) ReleaseCapture();
        }
        coreSubTab_ = tab;
        buttonMeta_[ID_CORE_BASIC].active    = (tab == CoreSubTab::Basic);
        buttonMeta_[ID_CORE_EXTRA].active    = (tab == CoreSubTab::Extra);
        buttonMeta_[ID_CORE_RATES].active    = (tab == CoreSubTab::Rates);
        buttonMeta_[ID_CORE_LOADOUTS].active = (tab == CoreSubTab::Loadouts);
        const bool showBasic = core && tab == CoreSubTab::Basic;
        const bool showExtra = core && tab == CoreSubTab::Extra;
        const bool showLoadouts = core && tab == CoreSubTab::Loadouts;
        for (HWND h : BasicTiles()) if (h) ShowWindow(h, showBasic ? SW_SHOW : SW_HIDE);
        for (HWND h : hQol_) if (h) ShowWindow(h, showExtra ? SW_SHOW : SW_HIDE);
        for (HWND edit : hRateEdits_) if (edit) ShowWindow(edit, core && tab == CoreSubTab::Rates ? SW_SHOW : SW_HIDE);
        if (hEditParryMult_) ShowWindow(hEditParryMult_, (core && !showLoadouts) ? SW_SHOW : SW_HIDE);
        for (HWND h : LoadoutControls()) if (h) ShowWindow(h, showLoadouts ? SW_SHOW : SW_HIDE);
        if (showLoadouts) {
            if (!loadoutsLoaded_) {
                RefreshLoadoutsCombo(true);
            } else {
                lastLoadoutsPollMs_ = 0;
                PollLoadoutsDiskChange();
            }
            SyncLoadoutButtons();
        }
        if (core) {
            if (hCoreBasic_)    InvalidateRect(hCoreBasic_, nullptr, FALSE);
            if (hCoreExtra_)    InvalidateRect(hCoreExtra_, nullptr, FALSE);
            if (hCoreRates_)    InvalidateRect(hCoreRates_, nullptr, FALSE);
            if (hCoreLoadouts_) InvalidateRect(hCoreLoadouts_, nullptr, FALSE);
            InvalidateRect(hwnd_, &layout_.togglesCard, FALSE);
        }
    }

    void SyncExtraButtons() {
        const auto items = GetQolItems();
        for (size_t i = 0; i < kQolCount; ++i) {
            if (!hQol_[i]) continue;
            const auto& it = items[i];
            const int cid = ID_QOL_FIRST + static_cast<int>(i);
            auto& meta = buttonMeta_[cid];
            if (meta.active != it.on) {
                meta.active = it.on;
                InvalidateRect(hQol_[i], nullptr, FALSE);
            }
            SetButtonTitleAndEnabled(cid, hQol_[i], isEn_ ? it.en : it.zh, snapshot_.realmWriteAllowed && (it.avail || it.on));
        }
    }

    void ToggleQolIndex(int idx) {
        if (idx < 0 || idx >= static_cast<int>(kQolCount)) return;
        const auto latest = moonknightEngine_.GetSnapshot();
        const auto items = GetQolItems();
        const auto& item = items[static_cast<size_t>(idx)];
        if (!snapshot_.realmWriteAllowed || !latest.realmWriteAllowed ||
            latest.worldRevision != snapshot_.worldRevision || (!item.avail && !item.on)) {
            SetToast(T(L"请在单人王国中等待此开关就绪", L"Wait for this toggle in a solo realm."), false);
            return;
        }
        const bool next = !item.on;
        nrfw::TogglePatch patch{};
        auto& q = patch.qol.emplace();
        switch (idx) {
            case 0: q.infinitePoise = next; break;
            case 1: q.ignoreItemReqs = next; break;
            case 2: q.forceTornDrops = next; break;
            case 3: q.losslessFishing = next; break;
            case 4: q.rareOnlyFishing = next; break;
            case 5: q.instagib = next; break;
            case 6: q.weightless = next; break;
            default: return;
        }
        moonknightEngine_.AppendDiagnosticLog(
            "UI", "INFO",
            L"QoL toggle #" + std::to_wstring(idx) + (next ? L" -> ON" : L" -> OFF"));
        if (!moonknightEngine_.SetToggles(latest.worldRevision, patch)) return;
        PollAllSnapshots();
        NotifyUiInteraction(0.4);
    }

    void RefreshPresetsCombo(std::string selectId = {}) {
        if (hComboPresets_ && selectId.empty()) {
            const auto prev = SendMessageW(hComboPresets_, CB_GETCURSEL, 0, 0);
            if (prev >= 0 && static_cast<size_t>(prev) < presetsList_.size())
                selectId = presetsList_[static_cast<size_t>(prev)].id;
        }
        presetsList_ = nrfw::PresetsStore::ListPresets(true);
        if (!hComboPresets_) return;
        SendMessageW(hComboPresets_, CB_RESETCONTENT, 0, 0);
        LRESULT selected = selectId.empty() ? 0 : -1;
        for (const auto& p : presetsList_) {
            std::wstring label = isEn_ ? p.nameEn : p.nameZh;
            if (!p.isBuiltin) label = L"★ " + label;
            LRESULT row = SendMessageW(hComboPresets_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
            if (p.id == selectId) selected = row;
        }
        SendMessageW(hComboPresets_, CB_SETCURSEL, selected, 0);
    }

    void ExecutePresetForge(bool grantNew) {
        if (!CanEditHero()) return;
        if (!hComboPresets_ || presetsList_.empty()) return;
        const int sel = static_cast<int>(SendMessageW(hComboPresets_, CB_GETCURSEL, 0, 0));
        if (sel < 0 || static_cast<size_t>(sel) >= presetsList_.size()) return;
        const auto& p = presetsList_[static_cast<size_t>(sel)];
        if (grantNew) {
            if (p.itemGuid == 0) {
                SetToast(T(L"此预设没有指定物品 GUID", L"Preset has no item GUID"), false);
                return;
            }
            const auto* cat = nrfw::FindCatalogItemByGuid(p.itemGuid);
            nrfw::GiveItemRequest req{};
            req.itemGuid = p.itemGuid;
            req.category = cat ? cat->cat : nrfw::ItemCat::Weapon;
            req.count = 1;
            req.overrideLevel = true;
            req.level = p.itemLevel;
            req.overrideRarity = true;
            req.rarity = p.rarity;
            if (!RequestCatalogGrant(req)) return;
            SetToast((isEn_ ? L"Requested preset item: " : L"已请求生成预设物品: ") + (isEn_ ? p.nameEn : p.nameZh), true);
            return;
        }
        const auto* bagItem = GetSelectedBagItem();
        if (!bagItem) {
            SetToast(T(L"请先在左侧物品栏选中一件可锻造装备", L"Select a gear tile on the left first"), false);
            return;
        }
        if (!moonknightEngine_.RequestForgeGodRoll(snapshot_.worldRevision, bagItem->itemRef, bagItem->itemGuid,
                p.itemLevel, p.rarity, p.potentialGemSlots, p.fusionLinks, p.affixes)) {
            SetToast(T(L"无法提交锻造请求，请核对角色和装备", L"Forge request rejected. Check your character and item."), false);
            return;
        }
        SetToast((isEn_ ? L"Requested preset forge: " : L"已请求锻造预设: ") + (isEn_ ? p.nameEn : p.nameZh), true);
    }

    void SaveCurrentItemAsPreset() {
        const auto* bagItem = GetSelectedBagItem();
        if (!bagItem) {
            SetToast(T(L"请先选中一件物品再保存预设", L"Select an item first to save preset"), false);
            return;
        }
        const auto* cat = nrfw::FindCatalogItemByGuid(bagItem->itemGuid);
        nrfw::BuildPreset p;
        p.nameZh = cat ? std::wstring(cat->nameZh) : (L"自定义 #" + std::to_wstring(bagItem->slotIndex));
        p.nameEn = cat ? std::wstring(cat->nameEn) : (L"Custom #" + std::to_wstring(bagItem->slotIndex));
        p.descZh = L"从背包槽位保存的装备模板";
        p.descEn = L"Saved from inventory slot";
        p.itemGuid = bagItem->itemGuid;
        p.itemLevel = bagItem->level;
        p.rarity = bagItem->rarity;
        p.potentialGemSlots = bagItem->potentialGemSlots;
        p.fusionLinks = bagItem->fusionLinks;
        for (size_t i = 0; i < std::min<size_t>(bagItem->affixCount, nrfw::kMaxItemAffixes); ++i) {
            if (bagItem->affixes[i].guid != 0) {
                p.affixes.push_back({ bagItem->affixes[i].guid, bagItem->affixes[i].exaltStacks, bagItem->affixes[i].level });
            }
        }
        std::string savedId;
        if (nrfw::PresetsStore::SavePreset(p, &savedId)) {
            RefreshPresetsCombo(savedId);
            SetToast(T(L"已保存当前装备为 JSON 预设", L"Saved current item as JSON preset"), true);
        } else {
            SetToast(T(L"保存预设失败", L"Failed to save preset"), false);
        }
    }

    void DeleteSelectedPreset() {
        if (!hComboPresets_ || presetsList_.empty()) return;
        const int sel = static_cast<int>(SendMessageW(hComboPresets_, CB_GETCURSEL, 0, 0));
        if (sel < 0 || static_cast<size_t>(sel) >= presetsList_.size()) return;
        const auto& p = presetsList_[static_cast<size_t>(sel)];
        if (p.isBuiltin) {
            SetToast(T(L"内置精选预设不可删除", L"Built-in templates cannot be deleted"), false);
            return;
        }
        if (nrfw::PresetsStore::DeletePreset(p.id)) {
            RefreshPresetsCombo();
            SetToast(T(L"已删除自定义预设", L"Deleted custom preset"), true);
        }
    }

    void OpenWebStudioInBrowser() {
        if (!remoteServer_.IsRunning()) {
            OpenOrFocusLanDialog();
            SetToast(T(L"请先启动局域网网页伴侣服务", L"Start the LAN Web Companion server first"), true);
            return;
        }
        std::string url = remoteServer_.GetConnectUrl();
        const size_t qPos = url.find('?');
        std::string pcUrl = (qPos != std::string::npos)
            ? (url.substr(0, qPos) + "pc/" + url.substr(qPos))
            : (url + "pc/");
        const std::wstring wUrl = LanUtf8ToWide(pcUrl);
        ShellExecuteW(hwnd_, L"open", wUrl.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        SetToast(T(L"已在默认浏览器打开 PC Web Studio", L"Opened PC Web Studio in browser"), true);
    }

    void HandleFinleyAction(const FinleyWorldView::ActionEvent& ev) {
        const auto revision = snapshot_.worldRevision;
        const bool timeReady = snapshot_.realmWriteAllowed && snapshot_.realmTime.available && snapshot_.realmTime.writable;
        const bool weatherReady = FinleyWorldView::CanSetWeather(snapshot_);
        bool accepted = false;
        switch (ev.kind) {
            case FinleyWorldView::ActionKind::RestockAll:
                accepted = snapshot_.realmWriteAllowed && (snapshot_.vendorsCanRestock || snapshot_.finley.canRestock)
                           && moonknightEngine_.RequestRestockAllVendors(revision);
                if (accepted) SetToast(T(L"已发送补货请求（芬利与全部商人）", L"Restock request sent for Finley & all vendors"), true);
                break;
            case FinleyWorldView::ActionKind::CleansePestilence:
                accepted = snapshot_.realmWriteAllowed && snapshot_.pestilence.cleanseAvailable
                           && moonknightEngine_.RequestCleansePestilence(revision);
                if (accepted) SetToast(T(L"已请求消除灾地（仅消除灾地状态与词缀，已刷新怪物可能仍存在）",
                                         L"Cleanse requested (clears outbreak status & affixes; spawned enemies may remain)"), true);
                break;
            case FinleyWorldView::ActionKind::SetTimeNormalized:
                accepted = timeReady && moonknightEngine_.RequestSetTimeOfDay(revision, ev.floatVal);
                break;
            case FinleyWorldView::ActionKind::ToggleClockPause:
                accepted = timeReady && moonknightEngine_.RequestSetClockPaused(revision, ev.boolVal);
                break;
            case FinleyWorldView::ActionKind::SetWeatherPreset:
                accepted = weatherReady && moonknightEngine_.RequestSetWeatherPreset(revision, ev.intVal);
                break;
            case FinleyWorldView::ActionKind::ToggleDynamicWeather:
                accepted = weatherReady && moonknightEngine_.RequestSetWeatherEnabled(revision, ev.boolVal);
                break;
            case FinleyWorldView::ActionKind::ShowInfoToast:
                SetToast(ev.toastMsg, ev.toastOk);
                return;
            default:
                return;
        }
        if (!accepted) SetToast(T(L"操作未提交，请在单人王国中等待功能就绪",
                                  L"Request rejected. Wait until this action is available in a solo realm."), false);
        if (activeTab_ == ActiveTab::Finley) InvalidateRect(hwnd_, &layout_.finleyAreaRc, FALSE);
    }

    std::vector<PaletteCommand> BuildPaletteCommands() {
        std::vector<PaletteCommand> cmds;
        cmds.reserve(96);

        // 1. Tabs
        auto addTab = [&](const char* id, const wchar_t* zh, const wchar_t* en, const wchar_t* kw, const wchar_t* badge, ActiveTab t) {
            cmds.push_back({ id, L"页面", L"Tab", zh, en, L"切换页面", L"Switch tab", kw, badge, [this, t]() { SwitchTab(t); } });
        };
        addTab("tab_core",    L"核心与职业", L"Core & Combat",     L"core combat stats class f1 qol",     L"Ctrl+1", ActiveTab::Core);
        addTab("tab_finley",  L"世界与导航", L"World & Nav",       L"finley world map whisper radar shortcut 芬利 地图 雷达 捷径", L"Ctrl+2", ActiveTab::Finley);
        addTab("tab_items",   L"物品与背包", L"Items & Bag",       L"items bag spawn material food 物品 背包 刷物 材料", L"Ctrl+3", ActiveTab::Items);
        addTab("tab_forge",   L"装备工坊",   L"Forge Studio",      L"forge gear customizer rune gem affix 装备 定制 工坊 符文 宝石", L"Ctrl+4", ActiveTab::Forge);
        addTab("tab_updates", L"升级与伴侣", L"Updates & Companion", L"update lan qr web studio zh",      L"Ctrl+5", ActiveTab::Updates);
        cmds.push_back({ "tab_radar", L"导航", L"Nav",
                         L"打开附近捷径雷达", L"Open Nearby Shortcuts Radar",
                         L"切换至世界与导航 · 附近捷径", L"Switch to World & Nav · Shortcuts",
                         L"shortcut radar compass door lever 捷径 雷达 开关", L"NAV",
                         [this]() { SwitchTab(ActiveTab::Finley); SetWorldSubTab(WorldSubTab::Shortcuts); } });

        // 1b. Access Mode overrides (runtime-only)
        cmds.push_back({ "access_readonly", L"模式", L"Mode",
                         L"切换只读模式", L"Switch to Read-Only Mode",
                         L"禁止所有内存写入", L"Block all memory writes",
                         L"readonly read only mode 只读 锁定", L"MODE",
                         [this]() { RequestSwitchAccessMode(nrfw::AccessMode::ReadOnly); } });
        cmds.push_back({ "access_risk", L"模式", L"Mode",
                         L"切换风险模式", L"Switch to Risk Mode",
                         L"风险自负，37072 和 37081 的 F7 仍限本地单人", L"At your own risk. F7 on 37072 and 37081 requires local solo play.",
                         L"risk mode override unlock all 风险 解锁 全部", L"RISK",
                         [this]() { RequestSwitchAccessMode(nrfw::AccessMode::RiskAll); } });
        cmds.push_back({ "access_default", L"模式", L"Mode",
                         L"恢复默认自动检测", L"Restore Auto Detect Mode",
                         L"按会话自动判定权限", L"Automatic session permissions",
                         L"default auto detect 默认 自动", L"AUTO",
                         [this]() { RequestSwitchAccessMode(nrfw::AccessMode::Default); } });

        // 2. F1-F7 Toggles (never F8/F9!)
        auto forSession = [this, revision = snapshot_.worldRevision](auto fn) {
            return [this, revision, fn]() {
                if (revision != snapshot_.worldRevision) {
                    SetToast(T(L"会话已切换，请重新确认", L"Session changed. Check your character."), false);
                    return;
                }
                fn();
            };
        };
        auto addHk = [&](const char* id, const wchar_t* zh, const wchar_t* en, const wchar_t* kw, const wchar_t* hk, int ctrlId) {
            cmds.push_back({ id, L"热键开关", L"Toggle", zh, en, L"开启/关闭", L"Toggle", kw, hk, forSession([this, ctrlId]() { ToggleFeature(ctrlId); }) });
        };
        addHk("hk_hp",   L"实时锁血",   L"Lock HP",         L"hp health god",  L"F1", ID_TOGGLE_HP);
        addHk("hk_sta",  L"实时锁体力", L"Lock Stamina",    L"stamina sta",    L"F2", ID_TOGGLE_STAMINA);
        addHk("hk_foc",  L"无限专注",   L"Infinite Focus",  L"focus mana foc", L"F3", ID_TOGGLE_FOCUS);
        addHk("hk_inv",  L"无敌防死",   L"Invincible",      L"invincible god", L"F4", ID_TOGGLE_INVINCIBLE);
        addHk("hk_invs", L"隐身模式",   L"Invisibility",    L"invisible stealth", L"F5", ID_TOGGLE_INVISIBLE);
        addHk("hk_dur",  L"无限耐久",   L"Infinite Durability", L"durability repair", L"F6", ID_TOGGLE_DURABILITY);
        if (snapshot_.realmWriteAllowed) addHk("hk_f7",   L"升级附魔建造免费", L"Free Upgrades & Danos", L"free upgrade enchant danos", L"F7", ID_TOGGLE_FREE_UPGRADES);

        if (snapshot_.writeAllowed) {
            cmds.push_back({
                "unlock_cores", L"塞利姆核心", L"Cerim Cores",
                L"解锁全部塞利姆核心", L"Unlock All Cerim Cores",
                L"解锁公开商店(39)+Boss脓液(9)核心，排除隐藏/阵营核心并保留已装备与当前数",
                L"Unlock 39 shop + 9 Boss Ichor cores (excludes hidden/faction; keeps equipped & currency)",
                L"cerim core unlock all 核心 解锁", L"CORES",
                forSession([this, revision = snapshot_.worldRevision]() { moonknightEngine_.RequestUnlockAllCerimCores(revision); })
            });
            cmds.push_back({
                "rate_exp_1x", L"倍率调节", L"Rates",
                L"经验获取倍率 → 1× (还原)", L"XP Gain Multiplier → 1× (Default)",
                L"个人有效（单人/联机）", L"Personal (Solo & Co-op)",
                L"exp xp multiplier 经验 倍率 1x reset", L"1×",
                forSession([this]() { CommitRateMultiplier(1, 1.0f, true); })
            });
            cmds.push_back({
                "rate_exp_2x", L"倍率调节", L"Rates",
                L"经验获取倍率 → 2×", L"XP Gain Multiplier → 2×",
                L"个人有效（单人/联机）", L"Personal (Solo & Co-op)",
                L"exp xp multiplier 经验 倍率 2x", L"2×",
                forSession([this]() { CommitRateMultiplier(1, 2.0f, true); })
            });
            cmds.push_back({
                "rate_exp_5x", L"倍率调节", L"Rates",
                L"经验获取倍率 → 5×", L"XP Gain Multiplier → 5×",
                L"个人有效（单人/联机）", L"Personal (Solo & Co-op)",
                L"exp xp multiplier 经验 倍率 5x", L"5×",
                forSession([this]() { CommitRateMultiplier(1, 5.0f, true); })
            });
            cmds.push_back({
                "rate_ins_1x", L"倍率调节", L"Rates",
                L"职业洞察倍率 → 1× (还原)", L"Insight Gain Multiplier → 1× (Default)",
                L"个人有效（单人/联机）", L"Personal (Solo & Co-op)",
                L"insight class multiplier 洞察 职业 倍率 1x reset", L"1×",
                forSession([this]() { CommitRateMultiplier(2, 1.0f, true); })
            });
            cmds.push_back({
                "rate_ins_2x", L"倍率调节", L"Rates",
                L"职业洞察倍率 → 2×", L"Insight Gain Multiplier → 2×",
                L"个人有效（单人/联机）", L"Personal (Solo & Co-op)",
                L"insight class multiplier 洞察 职业 倍率 2x", L"2×",
                forSession([this]() { CommitRateMultiplier(2, 2.0f, true); })
            });
            cmds.push_back({
                "rate_ins_5x", L"倍率调节", L"Rates",
                L"职业洞察倍率 → 5×", L"Insight Gain Multiplier → 5×",
                L"个人有效（单人/联机）", L"Personal (Solo & Co-op)",
                L"insight class multiplier 洞察 职业 倍率 5x", L"5×",
                forSession([this]() { CommitRateMultiplier(2, 5.0f, true); })
            });
        }
        if (snapshot_.realmWriteAllowed) {
            cmds.push_back({
                "rate_gather_1x", L"倍率调节", L"Rates",
                L"采集掉落倍率 → 1× (还原)", L"Gather Drop Multiplier → 1× (Default)",
                L"仅限单人王国", L"Solo realm only",
                L"gather drop resource loot multiplier 采集 掉落 倍率 1x", L"1×",
                forSession([this]() { CommitRateMultiplier(0, 1.0f, true); })
            });
            cmds.push_back({
                "rate_gather_3x", L"倍率调节", L"Rates",
                L"采集掉落倍率 → 3×", L"Gather Drop Multiplier → 3×",
                L"仅限单人王国", L"Solo realm only",
                L"gather drop resource loot multiplier 采集 掉落 倍率 3x", L"3×",
                forSession([this]() { CommitRateMultiplier(0, 3.0f, true); })
            });
            cmds.push_back({
                "rate_gather_5x", L"倍率调节", L"Rates",
                L"采集掉落倍率 → 5×", L"Gather Drop Multiplier → 5×",
                L"仅限单人王国", L"Solo realm only",
                L"gather drop resource loot multiplier 采集 掉落 倍率 5x", L"5×",
                forSession([this]() { CommitRateMultiplier(0, 5.0f, true); })
            });
            // 3. QoL Toggles
            const auto qols = GetQolItems();
            for (int i = 0; i < static_cast<int>(kQolCount); ++i) {
                cmds.push_back({
                    "qol_" + std::to_string(i), L"扩展功能", L"Extras",
                    qols[static_cast<size_t>(i)].zh, qols[static_cast<size_t>(i)].en,
                    L"离线单人", L"Offline solo",
                    (i == 6) ? L"qol toggle numpad weightless zero weight 零负重 轻滚 体验增强"
                             : L"qol toggle numpad 小键盘 体验增强",
                    kQolKeys[static_cast<size_t>(i)],
                    [this, i, revision = snapshot_.worldRevision]() { if (revision == snapshot_.worldRevision) ToggleQolIndex(i); }
                });
            }
        }

        // 4. Finley & World Actions
        using WorldAction = FinleyWorldView::ActionKind;
        auto worldAction = [&](WorldAction kind, int value = 0) {
            return forSession([this, kind, value]() {
                FinleyWorldView::ActionEvent ev;
                ev.kind = kind;
                if (kind == WorldAction::SetTimeNormalized) ev.floatVal = value / 24.f;
                else ev.intVal = value;
                HandleFinleyAction(ev);
            });
        };
        if (snapshot_.realmWriteAllowed) {
            cmds.push_back({
                "restock_all", L"世界指令", L"World",
                L"补货芬利与全部商人", L"Restock Finley & All Vendors",
                L"刷新所有商店库存", L"Force restock vendors", L"finley restock vendor shop", L"CTA",
                worldAction(WorldAction::RestockAll)
            });
            cmds.push_back({
                "cleanse_pestilence", L"世界指令", L"World",
                L"一键消除灾地", L"Cleanse Pestilence",
                L"仅消除灾地状态与词缀，已刷新怪物可能仍存在", L"Clears outbreak status & affixes; spawned enemies may remain",
                L"pestilence plague cleanse outbreak 灾地 瘟疫 消除 净化", L"PLAGUE",
                worldAction(WorldAction::CleansePestilence)
            });
            cmds.push_back({ "tod_dawn",  L"时间", L"Time", L"切换至黎明 (06:00)", L"Time → Dawn",  L"06:00", L"06:00", L"time dawn morning",  L"06:00", worldAction(WorldAction::SetTimeNormalized, 6) });
            cmds.push_back({ "tod_noon",  L"时间", L"Time", L"切换至正午 (12:00)", L"Time → Noon",  L"12:00", L"12:00", L"time noon day",      L"12:00", worldAction(WorldAction::SetTimeNormalized, 12) });
            cmds.push_back({ "tod_dusk",  L"时间", L"Time", L"切换至黄昏 (18:00)", L"Time → Dusk",  L"18:00", L"18:00", L"time dusk evening",  L"18:00", worldAction(WorldAction::SetTimeNormalized, 18) });
            cmds.push_back({ "tod_night", L"时间", L"Time", L"切换至深夜 (01:00)", L"Time → Night", L"01:00", L"01:00", L"time night dark",    L"01:00", worldAction(WorldAction::SetTimeNormalized, 1) });
        }
        if (FinleyWorldView::CanSetWeather(snapshot_)) {
            auto addWeather = [&](int id, const char* key, const wchar_t* keywords) {
                const auto& label = nrfw::kWeatherPresets[id];
                cmds.push_back({
                    key, L"天气", L"Weather",
                    std::wstring(L"天气 → ") + label.zh, std::wstring(L"Weather → ") + label.en,
                    id == 0 ? L"恢复动态天气" : L"固定为此天气",
                    id == 0 ? L"Resume dynamic weather" : L"Lock to this weather",
                    keywords, L"WX", worldAction(WorldAction::SetWeatherPreset, id)
                });
            };
            addWeather(0, "wx_auto", L"weather auto dynamic 动态");
            addWeather(1, "wx_clear", L"weather clear sun");
            addWeather(2, "wx_rain", L"weather light rain 细雨");
            addWeather(3, "wx_storm", L"weather storm thunder 雷雨 暴风雨");
            addWeather(4, "wx_fog", L"weather dense fog");
            addWeather(5, "wx_plague", L"weather plague sky");
            addWeather(6, "wx_snow", L"weather snow snowfall 下雪 降雪");
            addWeather(7, "wx_heavy_rain", L"weather heavy rain downpour 大雨");
        }

        // 5. All 7 Finley Spots
        size_t fCnt = 0;
        const auto* spots = nrfw::GetFinleySpots(&fCnt);
        for (size_t i = 0; i < std::min<size_t>(fCnt, 7); ++i) {
            const auto& sp = spots[i];
            cmds.push_back({
                "fspot_" + std::to_string(i), L"芬利轮换点", L"Finley Spot",
                sp.nameZh, sp.nameEn, sp.regionZh, sp.regionEn,
                L"finley spot fl map", L"#" + std::to_wstring(i + 1),
                [this, i, sp]() {
                    SwitchTab(ActiveTab::Finley);
                    SetWorldSubTab(WorldSubTab::Finley);
                    finleyWorldView_.SelectFinleySpot(static_cast<int32_t>(i));
                    if (!sp.isUnderground && !sp.isInterior) finleyWorldView_.FocusWorldPoint(sp.x, sp.z, 2.0f);
                    InvalidateRect(hwnd_, &layout_.finleyAreaRc, FALSE);
                }
            });
        }

        // 6. All 31 Whispers
        size_t wCnt = 0;
        const auto* whispers = nrfw::GetWhispers(&wCnt);
        for (size_t i = 0; i < wCnt; ++i) {
            const auto& w = whispers[i];
            cmds.push_back({
                "wh_" + std::to_string(w.id), L"低语地标", L"Whisper",
                w.nameZh, w.nameEn, w.regionZh, w.regionEn,
                L"whisper ws map landmark", w.isUnderground ? L"UG" : L"MAP",
                [this, w]() {
                    SwitchTab(ActiveTab::Finley);
                    SetWorldSubTab(WorldSubTab::Finley);
                    finleyWorldView_.SelectWhisperId(w.id);
                    if (!w.isUnderground && !w.isInterior) finleyWorldView_.FocusWorldPoint(w.x, w.z, 2.2f);
                    InvalidateRect(hwnd_, &layout_.finleyAreaRc, FALSE);
                }
            });
        }

        // 7. Loadouts & Presets & Utilities
        if (!loadoutsLoaded_) RefreshLoadoutsCombo(true);
        cmds.push_back({
            "core_loadouts", L"配装方案", L"Loadouts",
            L"打开配装方案面板", L"Open Loadouts Panel",
            L"保存 / 一键切换配装", L"Save & 1-click swap builds",
            L"loadout build gear preset 配装 换装", L"TAB",
            [this]() {
                SwitchTab(ActiveTab::Core);
                ShowCorePage(CoreSubTab::Loadouts);
            }
        });
        if (snapshot_.inWorld && snapshot_.realmWriteAllowed && snapshot_.loadoutsAvailable && !snapshot_.inCombat) {
            for (size_t i = 0; i < loadoutsList_.size(); ++i) {
                const auto p = loadoutsList_[i];
                const std::wstring clsZh = p.boundClassId > 0 ? GetClassName(p.boundClassId, false) : L"通用配装";
                const std::wstring clsEn = p.boundClassId > 0 ? GetClassName(p.boundClassId, true) : L"Any Class";
                cmds.push_back({
                    "loadout_" + p.id, L"配装方案", L"Loadouts",
                    L"切换配装 · " + p.name, L"Apply Loadout · " + p.name,
                    clsZh, clsEn,
                    L"loadout build gear swap core rune trait 配装 换装", L"LOAD",
                    [this, p, revision = snapshot_.worldRevision]() {
                        if (revision == snapshot_.worldRevision) ApplyLoadoutPreset(p);
                    }
                });
            }
        }
        const auto* item = GetSelectedBagItem();
        const auto guid = item ? item->itemGuid : 0;
        for (size_t i = 0; i < presetsList_.size(); ++i) {
            const auto& p = presetsList_[i];
            cmds.push_back({
                "pre_" + p.id, L"极品预设", L"Preset",
                p.nameZh, p.nameEn, p.descZh, p.descEn,
                L"preset forge godroll build", L"FORGE",
                forSession([this, id = p.id, ref = selectedBagRef_, guid]() {
                    SwitchTab(ActiveTab::Items);
                    const auto* current = GetSelectedBagItem();
                    if (!current || current->itemRef != ref || current->itemGuid != guid) {
                        SetToast(T(L"请重新选择要锻造的装备", L"Reselect the item to forge."), false);
                        return;
                    }
                    const auto found = std::find_if(presetsList_.begin(), presetsList_.end(),
                                                    [&](const auto& preset) { return preset.id == id; });
                    if (found == presetsList_.end()) {
                        SetToast(T(L"预设已移除", L"Preset removed."), false);
                        return;
                    }
                    SendMessageW(hComboPresets_, CB_SETCURSEL, found - presetsList_.begin(), 0);
                    ExecutePresetForge(false);
                })
            });
        }
        cmds.push_back({ "util_lang", L"工具", L"Utility", L"切换语言 (中文 / EN)", L"Switch Language (ZH / EN)", L"", L"", L"lang chinese english", L"ZH/EN", [this]() { ApplyLanguage(!isEn_, true); } });
        cmds.push_back({ "util_web",   L"工具", L"Utility", L"打开 PC Web Studio", L"Open PC Web Studio", L"浏览器打开", L"Launch browser", L"web studio lan browser", L"WEB", [this]() { OpenWebStudioInBrowser(); } });
        cmds.push_back({ "util_forge", L"工坊 2.0", L"Forge 2.0", L"打开装备定制工坊 (Forge 2.0)", L"Open Gear Forge 2.0", L"原生符文/宝石/词条定制", L"Native Runes / Gems / Affixes", L"forge gear customizer rune gem affix 装备 定制 工坊 符文 宝石", L"FORGE", [this]() { SwitchTab(ActiveTab::Forge); } });
        cmds.push_back({ "forge_free", L"工坊 2.0", L"Forge 2.0", L"切换工坊模式：原版规则 / 深度自由", L"Toggle Forge: Vanilla / Free Mode", L"解除原版软限制(保留引擎崩溃保护)", L"Unlock soft vanilla limits (Tier 0 safe)", L"forge free mode strict vanilla 自由 严格 原版", L"MODE", [this]() { SwitchTab(ActiveTab::Forge); forge_.ToggleFreeMode(); } });
        cmds.push_back({ "forge_max", L"工坊 2.0", L"Forge 2.0", L"工坊一键拉满 (Lv34 / T10 / 3★)", L"Forge: Max All Rolls (Lv34 / T10 / 3★)", L"当前装备全部词条与宝石满强化", L"Max level (34), tier & exalt on current draft", L"forge max all tier exalt 满强化 拉满", L"MAX", [this]() { SwitchTab(ActiveTab::Forge); forge_.MaxAllCurrent(); } });
        cmds.push_back({ "forge_copy", L"工坊 2.0", L"Forge 2.0", L"工坊：复制当前词条/宝石方案", L"Forge: Copy Build to Clipboard", L"跨装备复制词条、切面与宝石", L"Copy affixes, facet & gems JSON", L"forge copy build template 复制 方案", L"COPY", [this]() { SwitchTab(ActiveTab::Forge); forge_.CopyCurrentBuild(); } });
        cmds.push_back({ "forge_paste", L"工坊 2.0", L"Forge 2.0", L"工坊：粘贴词条/宝石方案", L"Forge: Paste Build from Clipboard", L"应用剪贴板中的工坊模板", L"Apply build template to current item", L"forge paste build template 粘贴 方案", L"PASTE", [this]() { SwitchTab(ActiveTab::Forge); forge_.PasteCurrentBuild(); } });
        cmds.push_back({ "forge_gems", L"工坊 2.0", L"Forge 2.0", L"工坊：跳转到宝石镶嵌与融合", L"Forge: Jump to Gems & Fusion", L"21族宝石 / 融合链 / 自定义词条", L"21 gem families / fusion / custom fx", L"forge gem socket fusion 宝石 融合", L"GEMS", [this]() { SwitchTab(ActiveTab::Forge); forge_.OpenPage(3); } });
        cmds.push_back({ "forge_runes", L"工坊 2.0", L"Forge 2.0", L"工坊：跳转到符文槽位编辑 (0–7)", L"Forge: Jump to Rune Slots (0–7)", L"解锁槽位 / 自由覆盖 / 重排", L"Unlock / static overwrite / reorder", L"forge rune slot 符文 槽位", L"RUNE", [this]() { SwitchTab(ActiveTab::Forge); forge_.OpenPage(4); } });
        cmds.push_back({ "forge_presets", L"工坊 2.0", L"Forge 2.0", L"工坊：打开预设与跨装模板 (JSON导入/导出)", L"Forge: Open Saved Presets & Templates", L"与网页端同步 designs.json", L"Synced with Web designs.json", L"forge preset template json 预设 模板", L"SAVE", [this]() { SwitchTab(ActiveTab::Forge); forge_.OpenPage(5); } });
        cmds.push_back({ "util_lan",  L"工具", L"Utility", L"打开手机/网页伴侣设置", L"Open LAN Companion Dialog", L"二维码 / PIN", L"QR / PIN", L"lan qr mobile android", L"LAN", [this]() { OpenOrFocusLanDialog(); } });
        cmds.push_back({ "util_diag", L"工具", L"Utility", L"复制诊断信息", L"Copy Diagnostics", L"", L"", L"diag log copy", L"COPY", [this]() { CopyDiagnosticsToClipboard(); } });
        cmds.push_back({ "util_export_log", L"工具", L"Utility", L"导出诊断日志", L"Export Diagnostic Log", L"保存到本地并定位", L"Save to disk & reveal", L"diag log export bug 导出 日志", L"LOG", [this]() { ExportDiagnosticsLog(); } });
        cmds.push_back({ "util_f9",   L"工具", L"Utility", L"热重载汉化补丁 (F9)", L"Reload ZH Patch (F9)", L"发送 F9 到游戏", L"Send F9 to game", L"zh reload f9 patch", L"F9", [this]() { venompoolUpdater_.TriggerZhPatchHotReloadAsync(); } });
        return cmds;
    }

    void EnsureFavoritesLoaded() {
        if (favsLoaded_) return;
        favsLoaded_ = true;
        favItemGuids_.clear();
        std::string raw;
        const std::wstring path = GetFavoritesPath();
        if (nrfw::detail_presets::ReadWholeFile(path, raw)) {
            const char* p = raw.c_str();
            while (*p) {
                if ((*p >= '0' && *p <= '9') || (*p == '-' && p[1] >= '0' && p[1] <= '9')) {
                    char* end = nullptr;
                    const int64_t v = std::strtoll(p, &end, 10);
                    if (end && end != p && v != 0) {
                        if (std::find(favItemGuids_.begin(), favItemGuids_.end(), v) == favItemGuids_.end()) {
                            favItemGuids_.push_back(v);
                        }
                        p = end;
                        continue;
                    }
                }
                ++p;
            }
        } else {
            // Seed 4 iconic Open Beta items on first launch
            favItemGuids_ = { 1803458902118588703LL, 1255347419677630554LL, 4058128398977305389LL, 3422367516077842578LL };
        }
    }

    static std::wstring GetFavoritesPath() {
        wchar_t appData[MAX_PATH] = {};
        const DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", appData, MAX_PATH);
        std::wstring base = (len > 0 && len < MAX_PATH) ? std::wstring(appData, len) : L".";
        if (!base.empty() && base.back() != L'\\' && base.back() != L'/') base.push_back(L'\\');
        base += L"NRFWOpenBetaTrainer";
        nrfw::detail_presets::EnsureDirectoryRecursive(base);
        return base + L"\\favorites.json";
    }

    bool SaveFavorites() const {
        std::string j = "[";
        for (size_t i = 0; i < favItemGuids_.size(); ++i) {
            if (i > 0) j += ", ";
            j += "\"" + std::to_string(favItemGuids_[i]) + "\"";
        }
        j += "]\n";
        return nrfw::detail_presets::WriteWholeFile(GetFavoritesPath(), j);
    }

    void ToggleFavoriteSelectedCatalogItem() {
        const auto* target = GetSelectedCatalogItem();
        if (!target) {
            SetToast(T(L"请先在上方目录中选中一件物品", L"Select an item in the catalog first"), false);
            return;
        }
        const auto previous = favItemGuids_;
        auto it = std::find(favItemGuids_.begin(), favItemGuids_.end(), target->guid);
        const bool removing = it != favItemGuids_.end();
        if (removing) {
            favItemGuids_.erase(it);
        } else {
            favItemGuids_.insert(favItemGuids_.begin(), target->guid);
            if (favItemGuids_.size() > 8) favItemGuids_.resize(8);
        }
        if (!SaveFavorites()) {
            favItemGuids_ = previous;
            SetToast(T(L"无法保存收藏，请检查文件权限", L"Could not save favorites. Check file permissions."), false);
            return;
        }
        const auto prefix = removing ? T(L"已取消收藏: ", L"Unfavorited: ") : T(L"已加入常用收藏: ", L"Favorited: ");
        SetToast(prefix + std::wstring(ItemDisplayName(target)), true);
        InvalidateRect(hwnd_, &layout_.favBarRc, FALSE);
    }

    bool RequestCatalogGrant(const nrfw::GiveItemRequest& req) {
        if (!CanEditHero()) return false;
        if (!snapshot_.simBridgeReady && !snapshot_.coopAvailable) {
            SetToast(T(L"原生桥尚未就绪", L"Simulation bridge not ready"), false);
            return false;
        }
        if (!moonknightEngine_.RequestGiveItem(snapshot_.worldRevision, req)) {
            SetToast(T(L"无法提交物品请求，请核对当前角色", L"Grant request rejected. Check your character."), false);
            return false;
        }
        return true;
    }

    void QuickGiveFavorite(int64_t guid) {
        const auto* cat = nrfw::FindCatalogItemByGuid(guid);
        if (!cat) return;
        nrfw::GiveItemRequest req{};
        req.itemGuid = guid;
        req.category = cat->cat;
        req.count = 1;
        if (!RequestCatalogGrant(req)) return;
        SetToast((isEn_ ? L"★ Requested: " : L"★ 已请求发放: ") + std::wstring(ItemDisplayName(cat)), true);
    }

    void ToggleCommandPalette() {
        cmdPalette_.Toggle(hInst_, hwnd_, dpi_, isEn_, &venompoolFonts_, &moonknightAssets_,
                           [this]() { return BuildPaletteCommands(); });
    }

    void PaintLevelCard(HDC hdc) {
        const RECT& rc = layout_.levelCard;
        std::wstring liveLv = (snapshot_.inWorld && snapshot_.level > 0)
            ? (std::wstring(L"Lv.") + std::to_wstring(snapshot_.level) + L"  ·  XP: " + FormatNumberWithCommas(snapshot_.experience))
            : L"Lv.—  ·  XP: —";
        DrawPainterlyCardHeader(hdc, rc, T(L"等级与塞利姆核心", L"Level & Cerim Core"),
                                liveLv.c_str(), snapshot_.inWorld ? kTextPrimary : kTextMuted,
                                venompoolFonts_.monoBold);

        // Left half: Level (1-60)
        const RECT& lh = layout_.levelHeaderRc;
        const LONG lSplit = lh.left + (lh.right - lh.left) * 58 / 100;
        RECT lvTitleRc = { lh.left, lh.top, lSplit, lh.bottom };
        RECT lvValRc   = { lSplit, lh.top, lh.right, lh.bottom };
        DrawTextStyled(hdc, T(L"等级 (1–60)", L"Level (1–60)"),
                       lvTitleRc, venompoolFonts_.smallBold, kTextSection,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        std::wstring curLv = (snapshot_.inWorld && snapshot_.level > 0)
            ? (std::wstring(L"Lv.") + std::to_wstring(snapshot_.level))
            : L"Lv.—";
        DrawTextStyled(hdc, curLv.c_str(), lvValRc, venompoolFonts_.monoBold,
                       (snapshot_.inWorld && snapshot_.level > 0) ? kTextPrimary : kTextMuted,
                       DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        DrawInputWell(hdc, layout_.levelEditFrame, S(5), GetFocus() == hEditLevel_, true);

        // Subtle center vertical divider
        DrawVLine(hdc, static_cast<int>(layout_.cerimDivider.left),
                  static_cast<int>(layout_.cerimDivider.top),
                  static_cast<int>(layout_.cerimDivider.bottom),
                  RGB(0x2B, 0x26, 0x21));

        // Right half: Cerim Core
        const RECT& ch = layout_.cerimHeaderRc;
        const LONG cSplit = ch.left + (ch.right - ch.left) * 56 / 100;
        RECT cerimTitleRc = { ch.left, ch.top, cSplit, ch.bottom };
        RECT cerimValRc   = { cSplit, ch.top, ch.right, ch.bottom };
        DrawTextStyled(hdc, T(L"塞利姆核心", L"Cerim Core"),
                       cerimTitleRc, venompoolFonts_.smallBold, kTextSection,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        std::wstring liveCore = (snapshot_.inWorld && snapshot_.hasCerimCore)
            ? (std::wstring(T(L"当前 ", L"Cur ")) + FormatNumberWithCommas(snapshot_.cerimCoreCurrency))
            : T(L"当前 —", L"Cur —");
        DrawTextStyled(hdc, liveCore.c_str(), cerimValRc, venompoolFonts_.monoBold,
                       (snapshot_.inWorld && snapshot_.hasCerimCore) ? kAccentGold : kTextMuted,
                       DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        DrawInputWell(hdc, layout_.cerimEditFrame, S(5), GetFocus() == hEditCerimCore_, true);

        DrawTextStyled(hdc, T(L"改级自动重算；全解锁=39商店+9Boss脓液核心(保已装备，重进重算核心数)",
                              L"Stats update next tick; All = 39 shop + 9 Boss Ichor (keeps equipped; reload recomputes)"),
                       layout_.levelNoteRc, venompoolFonts_.small, kTextMuted,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }

    // Keep long labels inside their column even at the minimum window size.
    void DrawClassLabel(HDC hdc, const wchar_t* text, RECT rc, HFONT font, COLORREF color, bool wrap = false) {
        const int width = rc.right - rc.left;
        const int available = width - S(4);
        if (available <= 0) return;
        const int measured = MeasureSingleLineWidth(hdc, text, font);
        if (wrap && measured > available && std::wcschr(text, L' ')) {
            DrawTextShadowed(hdc, text, rc, font, color, DT_CENTER | DT_WORDBREAK);
            return;
        }
        const int saved = SaveDC(hdc);
        if (measured > available && SetGraphicsMode(hdc, GM_ADVANCED)) {
            const float sx = static_cast<float>(available) / measured;
            const float center = (rc.left + rc.right) * 0.5f;
            const XFORM scale{ sx, 0, 0, 1, center * (1 - sx), 0 };
            if (SetWorldTransform(hdc, &scale)) InflateRect(&rc, (measured - width) / 2 + S(3), 0);
        }
        DrawTextShadowed(hdc, text, rc, font, color, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        RestoreDC(hdc, saved);
    }

    void PaintInsightsCard(HDC hdc) {
        const RECT& rc = layout_.insightsCard;
        DrawPainterlyCardHeader(hdc, rc, T(L"职业洞察编辑 · 24 职业", L"Class Insights · 24"),
                                T(L"上限 60000 · 切换职业页刷新游戏内显示", L"Cap 60,000 · Reopen Class UI to refresh"),
                                kTextMuted, venompoolFonts_.small, nrfw::UiSprite::NavTabClasses);

        const RECT& ab = layout_.activeBanner;
        DrawRoundRect(hdc, ab, S(8), kBgCardElevated, CLR_INVALID, 0);
        if (moonknightAssets_.IsLoaded()) {
            moonknightAssets_.DrawSpriteStretchRounded(
                hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::HeaderBannerEmber), ab, S(8), 68, true);
        }

        RECT crestRc = { ab.left + S(10), ab.top + S(7), ab.left + S(54), ab.bottom - S(7) };
        int32_t activeCrest = (snapshot_.inWorld && snapshot_.activeClassId > 0)
            ? nrfw::FindClassIconAssetIndex(snapshot_.activeClassId)
            : -1;
        if (activeCrest >= 0 && moonknightAssets_.IsLoaded()) {
            moonknightAssets_.DrawSprite(hdc, static_cast<uint32_t>(activeCrest), crestRc, 255, true, true);
        } else {
            DrawUiSprite(hdc, nrfw::UiSprite::NavTabClasses, crestRc, 155, true);
        }

        std::wstring activeTitle = T(L"当前职业：未进入世界", L"Active Class: Not in World");
        std::wstring activePts   = T(L"洞察 — / —", L"Insights — / —");
        if (snapshot_.inWorld && snapshot_.activeClassId > 0) {
            activeTitle = std::wstring(T(L"★ 已装备 · ", L"★ Equipped · ")) +
                          GetClassName(snapshot_.activeClassId, isEn_);
            if (const auto* entry = snapshot_.FindClassInsight(snapshot_.activeClassId); entry && entry->valid) {
                activePts = std::wstring(T(L"洞察 ", L"Insights ")) + std::to_wstring(entry->currentPoints) +
                            L" / " + std::to_wstring(entry->totalPoints);
            }
        }

        const int textRight = layout_.activeEditFrame.left - S(6);
        RECT abTop = { crestRc.right + S(8), ab.top + S(8),  textRight, ab.top + S(30) };
        RECT abBot = { crestRc.right + S(8), ab.top + S(30), textRight, ab.bottom - S(6) };
        const auto titleFont = MeasureSingleLineWidth(hdc, activeTitle.c_str(), venompoolFonts_.bodyBold) > abTop.right - abTop.left
            ? venompoolFonts_.smallBold : venompoolFonts_.bodyBold;
        DrawTextStyled(hdc, activeTitle.c_str(), abTop, titleFont,
                       (snapshot_.inWorld && snapshot_.activeClassId > 0) ? kAccentGold : kTextMuted,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        DrawTextStyled(hdc, activePts.c_str(), abBot, venompoolFonts_.mono,
                       snapshot_.inWorld ? kTextPrimary : kTextMuted,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        DrawInputWell(hdc, layout_.activeEditFrame, S(4), GetFocus() == hEditActiveInsight_, true);

        if (RectVisible(hdc, &layout_.classBoard)) {
            moonknightAssets_.DrawSprite(hdc, nrfw::class_art::Board, layout_.classBoard, 255, false, true);
            for (int col = 0; col < kClassColumns; ++col) {
                const auto& first = GridClass(col * kClassRows);
                const RECT& header = layout_.factionHeaders[col];
                const wchar_t* faction = isEn_ ? first.factionEn : first.factionZh;
                const int labelH = isEn_ ? S(34) : S(24);
                const RECT flag{ header.left, header.top, header.right, header.bottom - labelH };
                moonknightAssets_.DrawSprite(hdc, kClassGrid[col].banner, flag, 255, true, true);
                const RECT label{ header.left, flag.bottom + S(2), header.right, header.bottom };
                const auto zhFont = header.right - header.left < S(70) ? venompoolFonts_.smallBold : venompoolFonts_.bodyBold;
                DrawClassLabel(hdc, faction, label, isEn_ ? venompoolFonts_.small : zhFont, kTextPrimary, isEn_);
            }
        }
        if (RectVisible(hdc, &layout_.classDetails)) PaintClassPortrait(hdc);

        RECT clsLblRc = { rc.left + S(14), layout_.classEditFrame.top, layout_.classEditFrame.left - S(4), layout_.classEditFrame.bottom };
        DrawTextStyled(hdc, T(L"洞察点数:", L"Insights:"), clsLblRc, venompoolFonts_.small, kTextSecondary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        DrawInputWell(hdc, layout_.classEditFrame, S(5), GetFocus() == hEditClassInsight_, true);
    }

    void PaintItemsTab(HDC hdc, const RECT* dirtyRc = nullptr) {
        auto overlapsDirty = [&](const RECT& rc) -> bool {
            if (!dirtyRc) return true;
            RECT hit{};
            return IntersectRect(&hit, &rc, dirtyRc) != FALSE;
        };
        if (overlapsDirty(layout_.invPanel)) {
            const RECT& rc = layout_.invPanel;
            DrawPainterlySurface(hdc, rc, S(10), kBgCard, true, 22);

            DrawUiSprite(hdc, nrfw::UiSprite::CurrencyGold,     layout_.goldIconRc,     255, true);
            DrawUiSprite(hdc, nrfw::UiSprite::CurrencySilver,   layout_.silverIconRc,   255, true);
            DrawUiSprite(hdc, nrfw::UiSprite::CurrencyBronze,   layout_.copperIconRc,   255, true);
            DrawUiSprite(hdc, nrfw::UiSprite::CurrencyCrucible, layout_.crucibleIconRc, 255, true);
            DrawUiSprite(hdc, nrfw::UiSprite::IconSearch,       layout_.bagSearchIconRc,205, true);

            DrawInputWell(hdc, layout_.goldEditFrame,     S(4), GetFocus() == hEditGold_,      true);
            DrawInputWell(hdc, layout_.silverEditFrame,   S(4), GetFocus() == hEditSilver_,    true);
            DrawInputWell(hdc, layout_.copperEditFrame,   S(4), GetFocus() == hEditCopper_,    true);
            DrawInputWell(hdc, layout_.crucibleEditFrame, S(4), GetFocus() == hEditCrucible_,  true);
            DrawInputWell(hdc, layout_.bagSearchFrame,    S(4), GetFocus() == hEditBagSearch_, true);

            DrawPainterlyDivider(hdc, layout_.invCatDivider, 135);

            DrawRoundRect(hdc, layout_.invGridFrame, S(6), kBgInput, CLR_INVALID, 0);
        }

        // Right Panel (60%): Prototype B Wide 2-Column Spawner Workbench
        if (!overlapsDirty(layout_.rightDetailCard)) return;
        const RECT& dc = layout_.rightDetailCard;
        {
            // Header row: title + match count + status tag (search input sits on right)
            const int hdrTop = layout_.catSearchFrame.top;
            const int hdrBot = layout_.catSearchFrame.bottom;
            RECT clsBtnRc{};
            int titleR = layout_.catSearchFrame.left - S(10);
            if (hBtnCatalogClassFilter_ && IsWindowVisible(hBtnCatalogClassFilter_)) {
                GetWindowRect(hBtnCatalogClassFilter_, &clsBtnRc);
                MapWindowPoints(HWND_DESKTOP, hwnd_, reinterpret_cast<LPPOINT>(&clsBtnRc), 2);
                titleR = clsBtnRc.left - S(8);
            }
            std::wstring hdrTitle = isEn_
                ? (L"Item Spawner (" + std::to_wstring(filteredCatalogItems_.size()) + L")")
                : (L"物品图鉴工作台 (" + std::to_wstring(filteredCatalogItems_.size()) + L")");
            const wchar_t* statusTag = T(L"未进图", L"Not in world");
            COLORREF statusCol = kTextMuted;
            if (snapshot_.coopAvailable) {
                statusTag = T(L"仅本人背包", L"Self only");
                statusCol = kStatusConnected;
            } else if (snapshot_.inWorld) {
                statusTag = snapshot_.simBridgeReady
                    ? T(L"原生桥就绪", L"Sim Ready")
                    : T(L"仅支持替换", L"Replace only");
                statusCol = snapshot_.simBridgeReady ? kStatusConnected : kStatusWaiting;
            }
            DrawPainterlySurface(hdc, dc, S(10), kBgCard, true, 22);
            RECT diamondRc = { dc.left + S(12), hdrTop, dc.left + S(26), hdrBot };
            DrawTextStyled(hdc, L"◆", diamondRc, venompoolFonts_.smallBold, kAccentGold, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            RECT titleRc = { dc.left + S(26), hdrTop, titleR - S(78), hdrBot };
            DrawTextStyled(hdc, hdrTitle.c_str(), titleRc, venompoolFonts_.bodyBold, kTextPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            RECT tagRc = { titleR - S(84), hdrTop, titleR, hdrBot };
            DrawTextStyled(hdc, statusTag, tagRc, venompoolFonts_.small, statusCol, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

            // Inline Search Box
            DrawInputWell(hdc, layout_.catSearchFrame, S(4), GetFocus() == hEditCatalogSearch_, true);

            // 9 Horizontal Category Filter Pills
            for (int pi = 0; pi < kCatalogCatPillCount; ++pi) {
                const RECT& prc = layout_.catalogPillRects_[static_cast<size_t>(pi)];
                const bool active = (catalogCatPill_ == pi);
                const bool hovered = (catalogHoverPill_ == pi);
                COLORREF bg = active ? RGB(0x36, 0x2B, 0x1A) : (hovered ? RGB(0x25, 0x20, 0x1B) : RGB(0x18, 0x15, 0x13));
                COLORREF bd = active ? kBorderGold : (hovered ? RGB(0x61, 0x50, 0x37) : RGB(0x2F, 0x28, 0x21));
                COLORREF tc = active ? kAccentGold : (hovered ? kTextPrimary : kTextSecondary);
                DrawRoundRect(hdc, prc, S(11), bg, bd, 1);
                DrawTextStyled(hdc, CatalogPillLabel(pi), prc,
                               active ? venompoolFonts_.smallBold : venompoolFonts_.small,
                               tc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }

            // 2-Column Catalog Card List Backdrop
            DrawRoundRect(hdc, layout_.catListFrame, S(6), kBgInput, CLR_INVALID, 0);

            // Favorite Items Quick-Spawn Strip
            EnsureFavoritesLoaded();
            DrawRoundRect(hdc, layout_.favBarRc, S(5), kBgInput, CLR_INVALID, 0);
            DrawTextStyled(hdc, T(L"常用:", L"Favs:"),
                           { layout_.favBarRc.left + S(6), layout_.favBarRc.top, layout_.favBarRc.left + S(46), layout_.favBarRc.bottom },
                           venompoolFonts_.smallBold, kAccentGold, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            for (size_t fi = 0; fi < 4; ++fi) {
                const RECT& frc = layout_.favChipRects[fi];
                if (fi >= favItemGuids_.size()) {
                    DrawRoundRect(hdc, frc, S(4), RGB(0x16, 0x14, 0x12), CLR_INVALID, 0);
                    DrawTextStyled(hdc, L"—", frc, venompoolFonts_.small, kTextMuted, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                    continue;
                }
                const int64_t fGuid = favItemGuids_[fi];
                const auto* fCat = nrfw::FindCatalogItemByGuid(fGuid);
                DrawRoundRect(hdc, frc, S(4), kBgCardElevated, RGB(0x36, 0x2F, 0x26), 1);
                int tx = frc.left + S(4);
                const int32_t icIdx = nrfw::FindItemIconAssetIndex(fGuid);
                if (icIdx >= 0 && moonknightAssets_.IsLoaded()) {
                    const int icSz = std::min(S(18), static_cast<int>(frc.bottom - frc.top - S(4)));
                    moonknightAssets_.DrawSprite(hdc, static_cast<uint32_t>(icIdx),
                                                 { tx, (frc.top + frc.bottom - icSz) / 2, tx + icSz, (frc.top + frc.bottom + icSz) / 2 },
                                                 255, true, false);
                    tx += icSz + S(3);
                }
                DrawTextStyled(hdc, fCat ? ItemDisplayName(fCat) : L"?",
                               { tx, frc.top, frc.right - S(3), frc.bottom },
                               venompoolFonts_.small, kTextPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }
            const auto* targetItem = GetSelectedCatalogItem();
            const bool curIsFav = (targetItem != nullptr) &&
                std::find(favItemGuids_.begin(), favItemGuids_.end(), targetItem->guid) != favItemGuids_.end();
            DrawRoundRect(hdc, layout_.favStarRc, S(4), curIsFav ? kAccentGoldDim : kBgCardElevated,
                          curIsFav ? kBorderGold : CLR_INVALID, curIsFav ? 1 : 0);
            DrawTextStyled(hdc, curIsFav ? L"★" : L"☆", layout_.favStarRc, venompoolFonts_.smallBold,
                           curIsFav ? kAccentGold : kTextMutedLift, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

            // Spawn Options Row (Qty / Lv / Rarity + concise warning/hint)
            DrawTextStyled(hdc, T(L"数量:", L"Qty:"), { dc.left + S(12), layout_.giveCountFrame.top, layout_.giveCountFrame.left - S(2), layout_.giveCountFrame.bottom },
                           venompoolFonts_.small, kTextSecondary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawInputWell(hdc, layout_.giveCountFrame, S(4), GetFocus() == hEditGiveCount_, true);

            const bool giveLvEnabled = hEditGiveLevel_ && IsWindowEnabled(hEditGiveLevel_);
            const bool giveRarEnabled = hComboGiveRarity_ && IsWindowEnabled(hComboGiveRarity_);
            DrawTextStyled(hdc, T(L"等级:", L"Lv:"), { layout_.giveLevelFrame.left - S(34), layout_.giveLevelFrame.top, layout_.giveLevelFrame.left - S(2), layout_.giveLevelFrame.bottom },
                           venompoolFonts_.small, giveLvEnabled ? kTextSecondary : kTextMuted, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            DrawInputWell(hdc, layout_.giveLevelFrame, S(4), GetFocus() == hEditGiveLevel_, giveLvEnabled);

            DrawTextStyled(hdc, T(L"品质:", L"Rar:"), { layout_.giveLevelFrame.right + S(4), layout_.giveLevelFrame.top, layout_.giveLevelFrame.right + S(34), layout_.giveLevelFrame.bottom },
                           venompoolFonts_.small, giveRarEnabled ? kTextSecondary : kTextMuted, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

            std::wstring infoText;
            COLORREF infoCol = kTextMuted;
            const auto* bagItem = GetSelectedBagItem();
            if (targetItem) {
                bool blockedReplace = false;
                if (bagItem) {
                    const auto* curCat = nrfw::FindCatalogItemByGuid(bagItem->itemGuid);
                    nrfw::ItemCat cCat = curCat ? curCat->cat : nrfw::ItemCat::Other;
                    if (bagItem->equipped && (cCat == nrfw::ItemCat::Weapon || cCat != targetItem->cat)) {
                        blockedReplace = true;
                    }
                }
                const auto tCaps = nrfw::QueryItemCapabilities(targetItem->guid, targetItem->cat);
                if (blockedReplace) {
                    infoText = T(L"⚠ 已装备武器/跨类禁原地替换 (#23)", L"⚠ Unequip weapon / cross-type first (#23)");
                    infoCol = kTextAlert;
                } else if (tCaps.maxSafeForcedRarity == 0) {
                    infoText = T(L"⚠ 烟斗原版仅白色(工坊自由模式可突破)", L"⚠ Pipe: White-only (Free Mode in Forge)");
                    infoCol = kStatusWaiting;
                } else if (targetItem->isUnique) {
                    infoText = std::wstring(T(L"固定品质 · ", L"Fixed rarity · ")) + RarityName(targetItem->uniqueRarity, isEn_);
                    infoCol = RarityColor(targetItem->uniqueRarity);
                } else if (bagItem) {
                    infoText = T(L"替换模板非幻化(属性与重量会变化)", L"Replace Tpl changes stats & weight");
                    infoCol = kTextMuted;
                } else {
                    infoText = T(L"双击卡片或点 +1/+10 快速发放", L"Dbl-click card or +1/+10");
                    infoCol = kTextMuted;
                }
            } else {
                infoText = T(L"支持多关键词搜索", L"Multi-keyword search supported");
            }
            DrawTextStyled(hdc, infoText.c_str(), layout_.transformInfoRc, venompoolFonts_.small, infoCol,
                           DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

            // Unified Bottom Action Bar (Selected Bag Slot + Context Action + Replace / Give)
            DrawRoundRect(hdc, layout_.selectedSlotBarRc, S(7), kBgCardElevated, RGB(0x36, 0x2E, 0x24), 1);
            if (bagItem) {
                const auto* bCat = nrfw::FindCatalogItemByGuid(bagItem->itemGuid);
                const bool stackable = IsBagItemStackable(*bagItem);
                const int32_t bIconIdx = nrfw::FindItemIconAssetIndex(bagItem->itemGuid);
                if (bIconIdx >= 0 && moonknightAssets_.IsLoaded()) {
                    moonknightAssets_.DrawSprite(hdc, static_cast<uint32_t>(bIconIdx), layout_.selectedSlotIconRc, 255, true, false);
                } else {
                    DrawRoundRect(hdc, layout_.selectedSlotIconRc, S(4), kBgInput, RarityColor(bagItem->rarity), 1);
                }
                std::wstring selTxt = (isEn_ ? L"Slot: " : L"选中: ") +
                    (bCat ? std::wstring(ItemDisplayName(bCat)) : (L"#" + std::to_wstring(bagItem->slotIndex)));
                DrawTextStyled(hdc, selTxt.c_str(), layout_.selectedSlotLabelRc, venompoolFonts_.smallBold,
                               RarityColor(bagItem->rarity), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                if (stackable && hEditItemCount_ && IsWindowVisible(hEditItemCount_)) {
                    DrawInputWell(hdc, layout_.itemCountFrame, S(4), GetFocus() == hEditItemCount_, IsWindowEnabled(hEditItemCount_) != FALSE);
                }
            } else {
                DrawTextStyled(hdc, T(L"未选中左侧背包槽位（仍可直接添加物品）", L"No bag slot selected (Give Item still works)"),
                               { layout_.selectedSlotBarRc.left + S(10), layout_.selectedSlotBarRc.top,
                                 layout_.selectedSlotLabelRc.right, layout_.selectedSlotBarRc.bottom },
                               venompoolFonts_.small, kTextMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }
        }
    }

    void PaintAffixEditorUnusedStub(HDC hdc, const RECT& dc) {
        if (false) {
            DrawPainterlyCardHeader(hdc, dc, T(L"装备词条搜索与编辑", L"Affix Search & Editor"),
                                    T(L"搜属性词条 (暴击/生命/攻击/专注/吸血)", L"Search stats (crit / health / attack / focus)"),
                                    kTextMuted, venompoolFonts_.small);

            std::wstring curHdr = std::wstring(T(L"当前装备词条 (", L"Equipped Affixes (")) +
                                  std::to_wstring(workingAffixes_.size()) + L"/6)";
            if (workingAffixesDirty_) curHdr += T(L" · 未保存", L" · Unsaved");
            DrawTextStyled(hdc, curHdr.c_str(), layout_.curAffixHeaderRc, venompoolFonts_.smallBold,
                           workingAffixesDirty_ ? kAccentGold : kTextSecondary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawRoundRect(hdc, layout_.curAffixListFrame, S(6), kBgInput, CLR_INVALID, 0);

            DrawTextStyled(hdc, T(L"阶:", L"T:"), { layout_.affixTierFrame.left - S(20), layout_.affixTierFrame.top, layout_.affixTierFrame.left - S(2), layout_.affixTierFrame.bottom },
                           venompoolFonts_.small, kTextSecondary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawInputWell(hdc, layout_.affixTierFrame, S(4), GetFocus() == hEditAffixTier_, true);

            DrawTextStyled(hdc, T(L"升华:", L"Ex:"), { layout_.affixExaltFrame.left - S(32), layout_.affixExaltFrame.top, layout_.affixExaltFrame.left - S(2), layout_.affixExaltFrame.bottom },
                           venompoolFonts_.small, kTextSecondary, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            DrawInputWell(hdc, layout_.affixExaltFrame, S(4), GetFocus() == hEditAffixExalt_, true);

            DrawPainterlyDivider(hdc, layout_.affixDividerRc, 125);

            DrawTextStyled(hdc, T(L"搜词条:", L"Affix:"), { dc.left + S(14), layout_.affixSearchFrame.top, layout_.affixSearchFrame.left - S(2), layout_.affixSearchFrame.bottom },
                           venompoolFonts_.small, kTextSecondary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawInputWell(hdc, layout_.affixSearchFrame, S(4), GetFocus() == hEditAffixSearch_, true);
            DrawRoundRect(hdc, layout_.catAffixListFrame, S(6), kBgInput, CLR_INVALID, 0);
        }
    }

    void SyncMapButtons() {
        const bool onWorldTab = (activeTab_ == ActiveTab::Finley);
        const bool onShortcuts = onWorldTab && (worldSubTab_ == WorldSubTab::Shortcuts);
        auto tab = [&](HWND h, int id, const std::wstring& label, bool selected, bool visible) {
            if (!h) return;
            buttonMeta_[id].active = selected;
            SetButtonTitleAndEnabled(id, h, label, true);
            ShowWindow(h, onWorldTab && visible ? SW_SHOW : SW_HIDE);
            InvalidateRect(h, nullptr, FALSE);
        };
        tab(hMapFinley_, ID_MAP_FINLEY, T(L"芬利商人", L"Finley"), !onShortcuts, true);
        std::wstring scLbl = T(L"附近捷径", L"Shortcuts");
        if (snapshot_.inWorld && shortcutClosedInRadius_ > 0) {
            scLbl += L" (" + std::to_wstring(shortcutClosedInRadius_) + L")";
        }
        tab(hMapShortcuts_, ID_MAP_SHORTCUTS, scLbl, onShortcuts, true);
        if (hMapMarkers_) ShowWindow(hMapMarkers_, SW_HIDE);
        for (int i = 0; i < 9; ++i) {
            if (hMapSpots_[i]) ShowWindow(hMapSpots_[i], SW_HIDE);
        }
        for (HWND h : shortcutControls_) if (h)
            ShowWindow(h, onShortcuts && (h != hListShortcuts_ || !filteredShortcuts_.empty()) ? SW_SHOW : SW_HIDE);
    }

    void PaintFinleyFinder(HDC dc, const RadarWidget::FinleyRoute& route) {
        const auto& rc = layout_.finderRc;
        const bool absent = snapshot_.finley.state == nrfw::FinleyState::Absent;
        const auto status = !snapshot_.inWorld ? T(L"等待进入游戏", L"Waiting for game") :
            route.confirmed && snapshot_.finley.state == nrfw::FinleyState::Trapped ? T(L"仍被困 · 已定位", L"Located · Trapped") :
            route.confirmed ? T(L"已确认位置", L"Confirmed") :
            !route.spot && absent ? T(L"本轮未出现", L"Absent") :
            !route.spot ? T(L"正在确认位置", L"Locating") :
                            T(L"手动查看 · 候选点", L"Manual · Candidate");
        DrawPainterlyCardHeader(dc, rc, T(L"芬利查找", L"Find Finley"), status,
                                route.confirmed ? kAccentGold : kAccentCyan);
        const int x = rc.left + S(18), y = rc.top + S(50), right = rc.right - S(18);
        DrawUiSprite(dc, nrfw::UiSprite::FinleyPortrait, {x, y, x+S(64), y+S(64)}, 255, true);
        const auto* sp = route.spot;
        std::wstring title = !snapshot_.inWorld ? T(L"等待进入游戏", L"Waiting for game") :
            absent ? T(L"本轮暂未出现", L"No active stop") : T(L"正在读取芬利位置", L"Locating Finley");
        if (sp) {
            title = T(sp->nameZh, sp->nameEn);
            if (sp->kind == nrfw::FinleySpotKind::Roaming)
                title = std::wstring(T(sp->regionZh, sp->regionEn)) + L" · " + title;
        }
        DrawTextStyled(dc, title.c_str(), {x+S(78), y, right, y+S(28)}, venompoolFonts_.title, kTextPrimary,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        std::wstring bearing = T(L"等待角色坐标", L"Waiting for position");
        if (route.canPoint) {
            wchar_t buf[100]{};
            std::swprintf(buf, 100, L"%ls · %.1f m", CompassDirection(route.x - snapshot_.heroPosX,
                          route.z - snapshot_.heroPosZ, isEn_), double(route.distance));
            bearing = route.distance < 2 ? T(L"已到达目标附近", L"Near destination") : buf;
            if (route.via) bearing += std::wstring(T(L" · 先前往低语 ", L" · Via Whisper ")) +
                                     T(route.via->nameZh, route.via->nameEn);
        } else if (snapshot_.heroPosValid) {
            bearing = sp ? T(L"不同场景 · 请按地标查找", L"Different scene · Use the landmark below")
                         : T(L"自动跟踪中", L"Auto tracking");
        }
        DrawTextStyled(dc, bearing.c_str(), {x+S(78), y+S(30), right, y+S(62)}, venompoolFonts_.bodyBold,
                       kAccentGoldHover, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        const auto tip = sp ? T(sp->landmarkTipZh, sp->landmarkTipEn)
                            : T(snapshot_.finley.statusNoteZh.c_str(), snapshot_.finley.statusNoteEn.c_str());
        DrawTextStyled(dc, tip, {x, y+S(78), right, y+S(156)}, venompoolFonts_.body, kTextSecondary,
                       DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS);
    }

    void PaintShortcutsTab(HDC hdc, const RECT* dirtyRc = nullptr) {
        auto overlapsDirty = [&](const RECT& rc) -> bool {
            if (!dirtyRc) return true;
            RECT hit{};
            return IntersectRect(&hit, &rc, dirtyRc) != FALSE;
        };

        // 1. Top Filter Card
        if (overlapsDirty(layout_.shortcutFilterCard)) {
            const RECT& rc = layout_.shortcutFilterCard;
            DrawPainterlyCardHeader(hdc, rc, T(L"附近捷径筛选", L"Shortcut Filter"),
                                    nullptr, kTextMuted, venompoolFonts_.small, nrfw::UiSprite::IconWhisperSwirl);

            DrawUiSprite(hdc, nrfw::UiSprite::IconSearch, layout_.scSearchIconRc, 205, true);
            DrawInputWell(hdc, layout_.scSearchFrame, S(4), GetFocus() == hEditScSearch_, true);
        }

        // 2. Middle Proximity List Card
        if (overlapsDirty(layout_.shortcutListCard)) {
            const RECT& rc = layout_.shortcutListCard;
            std::wstring subStr;
            if (!snapshot_.inWorld) {
                subStr = T(L"未进入游戏世界", L"Not in World");
            } else if (isEn_) {
                subStr = std::to_wstring(filteredShortcuts_.size()) + L"/" + std::to_wstring(shortcutTotalInRadius_) +
                         L" (" + std::to_wstring(shortcutClosedInRadius_) + L" closed)";
            } else {
                subStr = std::to_wstring(filteredShortcuts_.size()) + L"/" + std::to_wstring(shortcutTotalInRadius_) +
                         L"（未开 " + std::to_wstring(shortcutClosedInRadius_) + L"）";
            }
            DrawPainterlyCardHeader(hdc, rc, T(L"周围捷径", L"Nearby"),
                                    subStr.c_str(),
                                    shortcutClosedInRadius_ > 0 ? kAccentGold : kTextMuted,
                                    venompoolFonts_.small, nrfw::UiSprite::IconShortcutDoor);

            const RECT& ch = layout_.shortcutColHeader;
            const int baseX = layout_.shortcutListFrame.left + 1;
            const int listW = std::max(S(200), static_cast<int>(layout_.shortcutListFrame.right - layout_.shortcutListFrame.left) - S(12));
            const int colKind = baseX + S(8);
            const int colDesc = baseX + S(62);
            const int colStat = baseX + listW - S(72);

            DrawTextStyled(hdc, T(L"类型", L"Kind"),        { colKind, ch.top, colDesc - S(4), ch.bottom }, venompoolFonts_.small, kTextMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawTextStyled(hdc, T(L"名称 / 区域", L"Name"), { colDesc, ch.top, colStat - S(4), ch.bottom }, venompoolFonts_.small, kTextMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            DrawTextStyled(hdc, T(L"状态 / 距离", L"State"),{ colStat, ch.top, baseX + listW - S(4), ch.bottom }, venompoolFonts_.small, kTextMuted, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

            DrawRoundRect(hdc, layout_.shortcutListFrame, S(6), kBgInput, CLR_INVALID, 0);

            if (filteredShortcuts_.empty()) {
                const wchar_t* emptyMsg = !snapshot_.inWorld
                    ? T(L"尚未进入游戏世界", L"Not in game world yet")
                    : T(L"当前筛选无匹配捷径", L"No matching shortcuts");
                DrawTextStyled(hdc, emptyMsg, layout_.shortcutListFrame, venompoolFonts_.body, kTextMuted,
                               DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }
        }

        // 3. Bottom Compact Action Card (borderless elevated tonal card + left gold accent)
        if (overlapsDirty(layout_.shortcutActionCard)) {
            const RECT& rc = layout_.shortcutActionCard;
            DrawPainterlySurface(hdc, rc, S(10), kBgCardElevated, true, 28);
            RECT accentRc = { rc.left + S(1), rc.top + S(10), rc.left + S(4), rc.bottom - S(10) };
            FillSolidRect(hdc, accentRc, kAccentGold);
        }
    }

    void CopyPlainTextToClipboard(const std::wstring& text) {
        if (text.empty() || !OpenClipboard(hwnd_)) return;
        EmptyClipboard();
        const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
        if (HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
            if (void* p = GlobalLock(hMem)) {
                memcpy(p, text.c_str(), bytes);
                GlobalUnlock(hMem);
                SetClipboardData(CF_UNICODETEXT, hMem);
            } else {
                GlobalFree(hMem);
            }
        }
        CloseClipboard();
    }

    static LRESULT CALLBACK ZhDllModalWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        }
        auto* self = reinterpret_cast<MoonKnightVenompoolTrainerWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);
        switch (msg) {
            case WM_ERASEBKGND:
                return 1;
            case WM_TIMER:
                if (wParam == kZhDllModalTimerId) {
                    self->updaterSnap_ = self->venompoolUpdater_.GetSnapshot();
                    self->RefreshZhDllModalState();
                }
                return 0;
            case WM_DRAWITEM:
                self->OnDrawItem(reinterpret_cast<DRAWITEMSTRUCT*>(lParam));
                return TRUE;
            case WM_COMMAND: {
                const int id = LOWORD(wParam);
                if (id == ID_BTN_ZHDLL_CANCEL) {
                    if (!IsChannelBusy(self->updaterSnap_.zhPatch.phase)) {
                        self->venompoolUpdater_.CancelZhPatchWaiting();
                        DestroyWindow(hwnd);
                    }
                    return 0;
                }
                if (id == ID_BTN_ZHDLL_CONTINUE) {
                    const auto ph = self->updaterSnap_.zhPatch.phase;
                    if (ph == nrfw::UpdatePhase::UpToDate) {
                        DestroyWindow(hwnd);
                    } else if (!nrfw::UpdateManager::IsGameProcessRunning() && !IsChannelBusy(ph)) {
                        self->venompoolUpdater_.StartZhPatchUpdateAsync(false);
                        self->RefreshZhDllModalState();
                    }
                    return 0;
                }
                break;
            }
            case WM_PAINT: {
                PAINTSTRUCT ps{};
                HDC hdc = BeginPaint(hwnd, &ps);
                RECT rc{};
                GetClientRect(hwnd, &rc);
                FillSolidRect(hdc, rc, kBgCardElevated);
                DrawRoundRect(hdc, rc, self->S(8), CLR_INVALID, kBorderGold, 1);

                const int pad = self->S(20);
                DrawTextStyled(hdc, self->T(L"更新核心文件 version.dll", L"Update Core version.dll"),
                               { pad, self->S(16), rc.right - pad, self->S(40) },
                               self->venompoolFonts_.bodyBold, kTextPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

                const auto& z = self->updaterSnap_.zhPatch;
                const bool running = nrfw::UpdateManager::IsGameProcessRunning();
                const bool busy = IsChannelBusy(z.phase);
                const bool done = (z.phase == nrfw::UpdatePhase::UpToDate);

                const wchar_t* desc = done
                    ? self->T(L"核心汉化模块已更新完成，现在可以重新启动游戏。",
                              L"Core ZH patch updated. You can launch the game now.")
                    : running
                        ? self->T(L"本次更新包含 version.dll。游戏正在占用该文件，请先退出《恶意不息》，再点击「继续更新」。",
                                  L"This update includes version.dll. Close No Rest for the Wicked first, then click Continue.")
                        : self->T(L"游戏已关闭，文件占用已解除，可以安全替换 version.dll 与最新词库。",
                                  L"Game is closed. Ready to safely replace version.dll and JSON delta.");
                DrawTextStyled(hdc, desc, { pad, self->S(46), rc.right - pad, self->S(90) },
                               self->venompoolFonts_.small, kTextSecondary, DT_LEFT | DT_WORDBREAK);

                RECT statusRc = { pad, self->S(96), rc.right - pad, self->S(134) };
                DrawRoundRect(hdc, statusRc, self->S(6), kBgInput, CLR_INVALID, 0);
                if (busy || done) {
                    const std::wstring stTxt = done
                        ? self->T(L"version.dll 与最新词库已替换完成 (100%)", L"Update complete (100%)")
                        : (z.progressStage + L" (" + std::to_wstring(z.progressPercent) + L"%)");
                    DrawTextStyled(hdc, stTxt.c_str(), { statusRc.left + self->S(12), statusRc.top + self->S(4), statusRc.right - self->S(12), statusRc.top + self->S(22) },
                                   self->venompoolFonts_.small, done ? kStatusConnected : kTextPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                    RECT track = { statusRc.left + self->S(12), statusRc.top + self->S(25), statusRc.right - self->S(12), statusRc.top + self->S(31) };
                    DrawRoundRect(hdc, track, self->S(3), RGB(0x28, 0x24, 0x20), CLR_INVALID, 0);
                    const int fw = std::max<int>(self->S(4), static_cast<int>((track.right - track.left) * std::clamp(done ? 100 : z.progressPercent, 0, 100) / 100));
                    RECT fill = { track.left, track.top, track.left + fw, track.bottom };
                    DrawRoundRect(hdc, fill, self->S(3), done ? kStatusConnected : kAccentGold, CLR_INVALID, 0);
                } else {
                    DrawCircle(hdc, statusRc.left + self->S(14), (statusRc.top + statusRc.bottom) / 2, self->S(4),
                               running ? kStatusWaiting : kStatusConnected);
                    const wchar_t* stTxt = running
                        ? self->T(L"检测到游戏正在运行 (NoRestForTheWicked.exe)", L"Game running (NoRestForTheWicked.exe)")
                        : self->T(L"游戏已关闭，可立即更新", L"Game closed — ready to update");
                    DrawTextStyled(hdc, stTxt, { statusRc.left + self->S(26), statusRc.top, statusRc.right - self->S(10), statusRc.bottom },
                                   self->venompoolFonts_.small, kTextPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                }
                EndPaint(hwnd, &ps);
                return 0;
            }
            case WM_CLOSE:
                if (!IsChannelBusy(self->updaterSnap_.zhPatch.phase)) {
                    self->venompoolUpdater_.CancelZhPatchWaiting();
                    DestroyWindow(hwnd);
                }
                return 0;
            case WM_DESTROY:
                KillTimer(hwnd, kZhDllModalTimerId);
                self->hZhDllDlg_ = nullptr;
                self->hZhDllBtnCancel_ = nullptr;
                self->hZhDllBtnContinue_ = nullptr;
                if (self->hwnd_) {
                    EnableWindow(self->hwnd_, TRUE);
                    SetForegroundWindow(self->hwnd_);
                }
                return 0;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    void RefreshZhDllModalState() {
        if (!hZhDllDlg_) return;
        const auto& z = updaterSnap_.zhPatch;
        const bool running = nrfw::UpdateManager::IsGameProcessRunning();
        const bool busy = IsChannelBusy(z.phase);
        const bool done = (z.phase == nrfw::UpdatePhase::UpToDate);
        if (hZhDllBtnCancel_) {
            EnableWindow(hZhDllBtnCancel_, !busy);
            ShowWindow(hZhDllBtnCancel_, done ? SW_HIDE : SW_SHOW);
        }
        if (hZhDllBtnContinue_) {
            if (done) {
                buttonMeta_[ID_BTN_ZHDLL_CONTINUE].style = ButtonStyle::PrimaryGold;
                SetButtonTitleAndEnabled(ID_BTN_ZHDLL_CONTINUE, hZhDllBtnContinue_, T(L"完成并关闭", L"Done"), true);
            } else if (busy) {
                buttonMeta_[ID_BTN_ZHDLL_CONTINUE].style = ButtonStyle::Normal;
                SetButtonTitleAndEnabled(ID_BTN_ZHDLL_CONTINUE, hZhDllBtnContinue_, T(L"正在更新...", L"Updating..."), false);
            } else if (running) {
                buttonMeta_[ID_BTN_ZHDLL_CONTINUE].style = ButtonStyle::Normal;
                SetButtonTitleAndEnabled(ID_BTN_ZHDLL_CONTINUE, hZhDllBtnContinue_, T(L"请先关闭游戏", L"Close Game First"), false);
            } else {
                buttonMeta_[ID_BTN_ZHDLL_CONTINUE].style = ButtonStyle::PrimaryGold;
                SetButtonTitleAndEnabled(ID_BTN_ZHDLL_CONTINUE, hZhDllBtnContinue_, T(L"继续更新", L"Continue"), true);
            }
        }
        InvalidateRect(hZhDllDlg_, nullptr, FALSE);
    }

    void ShowZhDllUpdateDialog() {
        if (hZhDllDlg_) {
            RefreshZhDllModalState();
            SetForegroundWindow(hZhDllDlg_);
            return;
        }
        static bool registered = false;
        const wchar_t* kCls = L"NRFW_ZhDllModalClass";
        if (!registered) {
            WNDCLASSEXW wc{};
            wc.cbSize = sizeof(wc);
            wc.lpfnWndProc = &MoonKnightVenompoolTrainerWindow::ZhDllModalWndProc;
            wc.hInstance = hInst_;
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            wc.lpszClassName = kCls;
            if (RegisterClassExW(&wc)) registered = true;
        }
        const int dw = S(460);
        const int dh = S(196);
        RECT pr{};
        GetWindowRect(hwnd_, &pr);
        const int px = pr.left + ((pr.right - pr.left) - dw) / 2;
        const int py = pr.top + ((pr.bottom - pr.top) - dh) / 2;
        hZhDllDlg_ = CreateWindowExW(
            WS_EX_DLGMODALFRAME, kCls,
            T(L"更新核心文件 version.dll", L"Update Core version.dll"),
            WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN,
            px, py, dw, dh, hwnd_, nullptr, hInst_, this);
        if (!hZhDllDlg_) return;
        BOOL dark = TRUE;
        DwmSetWindowAttribute(hZhDllDlg_, 20, &dark, sizeof(dark));
        hZhDllBtnCancel_   = CreateCustomButton(hZhDllDlg_, ID_BTN_ZHDLL_CANCEL,   T(L"取消", L"Cancel"), ButtonStyle::Normal);
        hZhDllBtnContinue_ = CreateCustomButton(hZhDllDlg_, ID_BTN_ZHDLL_CONTINUE, T(L"请先关闭游戏", L"Close Game First"), ButtonStyle::Normal);
        MoveWindow(hZhDllBtnCancel_,   dw - S(20) - S(116) - S(8) - S(86), dh - S(18) - S(30), S(86), S(30), TRUE);
        MoveWindow(hZhDllBtnContinue_, dw - S(20) - S(116), dh - S(18) - S(30), S(116), S(30), TRUE);
        EnableWindow(hwnd_, FALSE);
        SetTimer(hZhDllDlg_, kZhDllModalTimerId, 400, nullptr);
        RefreshZhDllModalState();
    }

    static std::wstring FormatPkgSizeW(uint64_t bytes) {
        if (bytes == 0) return {};
        wchar_t buf[64] = {};
        if (bytes >= 1024ull * 1024ull) {
            swprintf_s(buf, L"%.2f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
        } else if (bytes >= 1024ull) {
            swprintf_s(buf, L"%.0f KB", static_cast<double>(bytes) / 1024.0);
        } else {
            swprintf_s(buf, L"%llu B", static_cast<unsigned long long>(bytes));
        }
        return buf;
    }

    static std::wstring CleanChangelogPreview(std::wstring_view raw, int maxLines = 2) {
        std::wstring out;
        size_t i = 0;
        int lines = 0;
        while (i < raw.size() && lines < maxLines) {
            size_t nl = raw.find(L'\n', i);
            size_t end = (nl == std::wstring_view::npos) ? raw.size() : nl;
            std::wstring_view ln = raw.substr(i, end - i);
            while (!ln.empty() && (ln.front() == L' ' || ln.front() == L'\t' || ln.front() == L'\r' || ln.front() == L'#' || ln.front() == L'-' || ln.front() == L'*' || ln.front() == L'>')) {
                ln.remove_prefix(1);
            }
            while (!ln.empty() && (ln.back() == L' ' || ln.back() == L'\r' || ln.back() == L'\t')) {
                ln.remove_suffix(1);
            }
            if (!ln.empty()) {
                if (!out.empty()) out += L"\r\n";
                out += L"· ";
                for (size_t k = 0; k < ln.size(); ++k) {
                    if (ln[k] == L'`' || (ln[k] == L'*' && k + 1 < ln.size() && ln[k + 1] == L'*')) {
                        if (ln[k] == L'*') ++k;
                        continue;
                    }
                    out.push_back(ln[k]);
                }
                ++lines;
            }
            if (nl == std::wstring_view::npos) break;
            i = nl + 1;
        }
        return out;
    }

    void PaintUpdateChannelCard(HDC hdc, const RECT& cardRc, const RECT& progRc, const RECT& logRc,
                                const wchar_t* title, const nrfw::ChannelUpdateStatus& st,
                                const std::wstring& extraInfoLine) {
        DrawRoundRect(hdc, cardRc, S(10), kBgCard, kBorderSubtle, 1);

        const int padX = S(18);
        const int inL = cardRc.left + padX;
        const int inR = cardRc.right - S(156); // keep clear of right primary button column

        // Title + inline version delta (Scheme B: clean typographic hierarchy, no nested boxes)
        SIZE tSz{};
        HFONT oldF = static_cast<HFONT>(SelectObject(hdc, venompoolFonts_.bodyBold));
        GetTextExtentPoint32W(hdc, title, static_cast<int>(wcslen(title)), &tSz);
        SelectObject(hdc, oldF);
        DrawTextStyled(hdc, title, { inL, cardRc.top + S(16), inR, cardRc.top + S(38) },
                       venompoolFonts_.bodyBold, kTextPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        std::wstring verDelta;
        COLORREF verCol = kTextSecondary;
        const std::wstring localV = st.localVersion.empty() ? L"0.0.0" : st.localVersion;
        if (st.phase == nrfw::UpdatePhase::UpToDate && !st.updateAvailable) {
            verDelta = L"v" + localV + T(L"  ·  已是最新版", L"  ·  Up to date");
            verCol = kStatusConnected;
        } else if (!st.remoteVersion.empty() && st.updateAvailable) {
            verDelta = L"v" + localV + L" → v" + st.remoteVersion;
            verCol = kAccentGold;
        } else if (st.phase == nrfw::UpdatePhase::Checking) {
            verDelta = T(L"检测中...", L"Checking...");
            verCol = kTextSecondary;
        } else {
            verDelta = L"v" + localV;
        }
        DrawTextStyled(hdc, verDelta.c_str(), { inL + tSz.cx + S(12), cardRc.top + S(16), inR, cardRc.top + S(38) },
                       venompoolFonts_.mono, verCol, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        // Package name + size line
        std::wstring metaLine;
        if (!st.packageName.empty()) {
            metaLine = st.packageName;
            const std::wstring sz = FormatPkgSizeW(st.packageSizeBytes);
            if (!sz.empty()) metaLine += L"  ·  " + sz;
        } else if (st.channel == nrfw::UpdateChannel::Trainer) {
            metaLine = L"NRFW_OpenBeta_Trainer_v" + (st.remoteVersion.empty() ? std::wstring(nrfw::kTrainerVersion) : st.remoteVersion) + L".exe";
        } else {
            metaLine = L"version.dll + runtime_patch_delta.json";
        }
        DrawTextStyled(hdc, metaLine.c_str(), { inL, cardRc.top + S(40), inR, cardRc.top + S(58) },
                       venompoolFonts_.small, kTextMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        // Body: concise mode hint + 2-bullet changelog preview (directly on card surface, no inner box!)
        std::wstring body;
        if (!extraInfoLine.empty()) {
            body = extraInfoLine;
        }
        const std::wstring preview = CleanChangelogPreview(st.changelog, 2);
        if (!preview.empty()) {
            if (!body.empty()) body += L"\r\n";
            body += preview;
        } else if (body.empty() && !st.statusMessage.empty()) {
            body = st.statusMessage;
        }
        DrawTextStyled(hdc, body.c_str(), logRc, venompoolFonts_.small,
                       st.lastSuccess ? kTextSecondary : kTextAlert,
                       DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS);

        // Inline progress bar ONLY when actively downloading / verifying / applying / restarting
        const bool showProg = (st.phase == nrfw::UpdatePhase::Downloading ||
                               st.phase == nrfw::UpdatePhase::Verifying ||
                               st.phase == nrfw::UpdatePhase::Applying ||
                               st.phase == nrfw::UpdatePhase::Restarting);
        if (showProg) {
            const std::wstring stage = st.progressStage + L"  " + std::to_wstring(st.progressPercent) + L"%";
            DrawTextStyled(hdc, stage.c_str(), { progRc.left, progRc.top - S(20), progRc.right, progRc.top - S(2) },
                           venompoolFonts_.small, kAccentGold, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            DrawRoundRect(hdc, progRc, S(3), RGB(0x28, 0x24, 0x20), CLR_INVALID, 0);
            const int pct = std::clamp(st.progressPercent, 0, 100);
            const int fw = std::max<int>(S(4), static_cast<int>((progRc.right - progRc.left) * pct / 100));
            RECT fill = { progRc.left, progRc.top, progRc.left + fw, progRc.bottom };
            DrawRoundRect(hdc, fill, S(3),
                          (st.channel == nrfw::UpdateChannel::ZhPatch && st.zhUpdateKind == nrfw::ZhUpdateKind::JsonOnly)
                              ? kStatusConnected : kAccentGold,
                          CLR_INVALID, 0);
        }

        // Bottom hairline + SHA-256 footer
        RECT footLine = { inL, cardRc.bottom - S(42), cardRc.right - padX, cardRc.bottom - S(41) };
        FillSolidRect(hdc, footLine, RGB(0x27, 0x23, 0x1E));
        std::wstring footTxt;
        if (updaterSnap_.effectiveRoute == nrfw::NetworkRoute::DomesticQuark) {
            footTxt = T(L"国内夸克永久网盘（免提取码·同步最新）", L"Permanent Quark Drive link (no passcode)");
        } else if (st.packageSha256.size() >= 24) {
            footTxt = L"SHA-256: " + st.packageSha256.substr(0, 14) + L"…" + st.packageSha256.substr(st.packageSha256.size() - 8);
        } else if (st.checkedViaFallback && st.updateAvailable) {
            footTxt = T(L"已通过备用通道检测到新版，请前往夸克网盘下载", L"Update detected; use Quark Drive to download");
        } else {
            footTxt = (st.channel == nrfw::UpdateChannel::Trainer)
                ? T(L"支持校验后自动关闭并重启为新版", L"Auto-closes and restarts into new version")
                : T(L"纯词库更新免关游戏，自动 F9 热重载", L"JSON-only updates hot-reload live via F9");
        }
        const int footerInset = st.channel == nrfw::UpdateChannel::Trainer ? 244 : 142;
        DrawTextStyled(hdc, footTxt.c_str(), { inL, cardRc.bottom - S(36), cardRc.right - S(footerInset), cardRc.bottom - S(10) },
                       venompoolFonts_.small, kTextMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }

    void PaintUpdatesTab(HDC hdc, const RECT* dirtyRc = nullptr) {
        auto overlapsDirty = [&](const RECT& rc) -> bool {
            if (!dirtyRc) return true;
            RECT hit{};
            return IntersectRect(&hit, &rc, dirtyRc) != FALSE;
        };

        // Top Bar: Title + Remembered Route Subtitle + Segmented Control Frame
        if (overlapsDirty(layout_.updTopBarRc)) {
            const RECT& tb = layout_.updTopBarRc;
            DrawTextStyled(hdc, T(L"软件与汉化更新", L"Software & ZH Patch Updates"),
                           { tb.left, tb.top + S(2), tb.right - S(330), tb.top + S(24) },
                           venompoolFonts_.bodyBold, kTextPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            const bool isQuark = (updaterSnap_.effectiveRoute == nrfw::NetworkRoute::DomesticQuark);
            const auto pref = updaterSnap_.config.updateSource;
            const wchar_t* sub = (pref == nrfw::UpdateSourcePref::Quark)
                ? T(L"已记住偏好：国内夸克网盘（免提取码）", L"Saved preference: Quark Drive (CN)")
                : (pref == nrfw::UpdateSourcePref::GitHub)
                    ? T(L"已记住偏好：海外 GitHub 直连", L"Saved preference: GitHub Direct")
                    : (isQuark
                        ? T(L"自动识别为国内直连环境，已切换夸克网盘通道", L"Auto-routed to Quark Drive (CN)")
                        : T(L"自动识别连接就绪，支持一键热更新", L"Auto-routed to GitHub direct hot-update"));
            DrawTextStyled(hdc, sub, { tb.left, tb.top + S(24), tb.right - S(330), tb.bottom - S(2) },
                           venompoolFonts_.small, kTextSecondary, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

            DrawRoundRect(hdc, layout_.updSegFrameRc, S(6), kBgInput, kBorderSubtle, 1);
            RECT sep = { tb.left, tb.bottom - 1, tb.right, tb.bottom };
            FillSolidRect(hdc, sep, RGB(0x27, 0x23, 0x1E));
        }

        if (overlapsDirty(layout_.trainerUpdCard)) {
            const std::wstring extra = updaterSnap_.trainer.updateAvailable
                ? ((updaterSnap_.effectiveRoute == nrfw::NetworkRoute::DomesticQuark || !updaterSnap_.trainer.directDownloadReady)
                    ? T(L"检测到新版本，点击右侧前往官方夸克网盘下载最新版", L"New version ready — open Quark Drive to download")
                    : T(L"点击后下载官方安装包并校验 SHA-256，自动关闭并重启", L"Downloads official installer, verifies SHA-256, and restarts"))
                : L"";
            PaintUpdateChannelCard(hdc, layout_.trainerUpdCard, layout_.trainerProgTrack, layout_.trainerChangelogBox,
                                   T(L"修改器本体", L"Trainer"),
                                   updaterSnap_.trainer, extra);
        }

        if (overlapsDirty(layout_.zhUpdCard)) {
            std::wstring zhExtra;
            const auto& z = updaterSnap_.zhPatch;
            if (z.updateAvailable && z.zhUpdateKind == nrfw::ZhUpdateKind::JsonOnly) {
                zhExtra = T(L"仅词库 JSON 更新 · 无需退出游戏，完成后自动 F9 热重载",
                            L"JSON-only delta · hot-reloads live in-game via F9");
            } else if (z.updateAvailable && z.zhUpdateKind == nrfw::ZhUpdateKind::CoreDll) {
                zhExtra = updaterSnap_.gameRunning
                    ? T(L"含核心 version.dll · 替换前需先关闭游戏", L"Core version.dll update · close game first")
                    : T(L"含核心 version.dll · 游戏未运行，可直接替换", L"Core version.dll update · game closed, ready");
            } else if (z.phase == nrfw::UpdatePhase::UpToDate && !z.statusMessage.empty()) {
                zhExtra = z.statusMessage;
            }
            PaintUpdateChannelCard(hdc, layout_.zhUpdCard, layout_.zhProgTrack, layout_.zhChangelogBox,
                                   T(L"nrfw_zh 汉化包", L"nrfw_zh Patch"),
                                   z, zhExtra);
        }

        if (!overlapsDirty(layout_.configCard)) return;
        const RECT& cfg = layout_.configCard;
        DrawRoundRect(hdc, cfg, S(10), kBgSubtleStrip, CLR_INVALID, 0);

        const int rPad = S(16);
        const int inL = cfg.left + rPad;
        const int inR = cfg.right - rPad;

        // Section 1: Game Folder
        DrawTextStyled(hdc, T(L"游戏根目录", L"Game Folder"), layout_.configDirTitleRc,
                       venompoolFonts_.bodyBold, kTextPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        DrawInputWell(hdc, layout_.gameDirEditFrame, S(5), GetFocus() == hEditGameDir_, true);

        FillSolidRect(hdc, { inL, layout_.configSep1Y, inR, layout_.configSep1Y + 1 }, RGB(0x27, 0x23, 0x1E));

        // Section 2: LAN & Companion
        DrawTextStyled(hdc, T(L"局域网 Web 与手机伴侣", L"LAN Web & Companion"), layout_.configLanTitleRc,
                       venompoolFonts_.bodyBold, kTextPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        const std::wstring lanHint = remoteServer_.IsRunning()
            ? T(L"局域网服务运行中，手机或浏览器可直接控制", L"LAN server active — ready for phone/browser")
            : T(L"默认关闭，点击下方按钮一键开启局域网伴侣", L"Off by default — click below to launch");
        DrawTextStyled(hdc, lanHint.c_str(), layout_.configLanHintRc,
                       venompoolFonts_.small, kTextSecondary, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS);

        FillSolidRect(hdc, { inL, layout_.configSep2Y, inR, layout_.configSep2Y + 1 }, RGB(0x27, 0x23, 0x1E));

        // Section 3: Diagnostics & Elevation
        DrawTextStyled(hdc, T(L"诊断与权限", L"Diagnostics & Admin"), layout_.configDiagTitleRc,
                       venompoolFonts_.bodyBold, kTextPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        DrawTextStyled(hdc, T(L"排查锁血/附加异常时可导出完整日志或尝试管理员运行", L"Export full diagnostic log or restart as Admin for troubleshooting"),
                       layout_.configDiagHintRc,
                       venompoolFonts_.small, kTextSecondary, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS);

        FillSolidRect(hdc, { inL, layout_.configSep3Y, inR, layout_.configSep3Y + 1 }, RGB(0x27, 0x23, 0x1E));

        // Section 4: MoonKnight Attribution
        const std::wstring copyrightLine =
            moonknight_venompool::provenance::ResolveVerifiedUpdatesCopyright(isEn_);
        DrawTextStyled(hdc, copyrightLine.c_str(), layout_.configCopyrightRc,
                       venompoolFonts_.small, kVenompoolStampGold, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS);
    }

    void PaintToastBar(HDC hdc) {
        const RECT& rc = layout_.toastBar;
        const COLORREF toastBg = toastSuccess_ ? kBgSubtleStrip : RGB(0x28, 0x17, 0x17);
        DrawRoundRect(hdc, rc, S(6), toastBg, CLR_INVALID, 0);

        const int cy = (rc.top + rc.bottom) / 2;
        DrawCircle(hdc, rc.left + S(12), cy, S(3), toastSuccess_ ? kAccentGold : kStatusOffline);

        const RECT& stampRc = layout_.venompoolStampRc;
        const int msgRight = (stampRc.left > rc.left + S(120)) ? (stampRc.left - S(10)) : (rc.right - S(10));
        RECT txtRc = { rc.left + S(22), rc.top, msgRight, rc.bottom };
        DrawTextStyled(hdc, toastMessage_.c_str(), txtRc, venompoolFonts_.small,
                       toastSuccess_ ? kTextSecondary : kTextAlert,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        if (stampRc.left > rc.left + S(120)) {
            RECT sepRc = { stampRc.left - S(6), rc.top + S(6), stampRc.left - S(5), rc.bottom - S(6) };
            FillSolidRect(hdc, sepRc, RGB(0x2B, 0x26, 0x20));
            const std::wstring stampText =
                moonknight_venompool::provenance::ResolveVerifiedFooterStamp(isEn_);
            DrawTextStyled(hdc, stampText.c_str(), stampRc, venompoolFonts_.small,
                           kVenompoolStampGold, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
    }

    // ==================== OWNER-DRAW CONTROLS ====================

    void OnDrawItem(const DRAWITEMSTRUCT* dis) {
        if (!dis) return;
        switch (dis->CtlID) {
            case ID_LIST_CATALOG_ITEMS:   DrawCatalogItemListItem(dis);  return;
            case ID_LIST_CUR_AFFIXES:     DrawCurAffixListItem(dis);     return;
            case ID_LIST_CATALOG_AFFIXES: DrawCatalogAffixListItem(dis); return;
            case ID_LIST_SHORTCUTS:       DrawShortcutListItem(dis);     return;
            case ID_COMBO_ITEM_RARITY:
            case ID_COMBO_POT_SOCKETS:
            case ID_COMBO_FUSION_LINKS:
            case ID_COMBO_GIVE_RARITY:
            case ID_COMBO_CATALOG_CAT:
            case ID_COMBO_AFFIX_TYPE:
            case ID_COMBO_SC_TYPE:
            case ID_COMBO_SC_RADIUS:
            case ID_COMBO_PRESETS:
            case ID_COMBO_LOADOUTS:
            case ID_LAN_COMBO_IP:         DrawDarkComboItem(dis);        return;
            default:                      DrawCustomButton(dis);         return;
        }
    }

    void DrawDarkComboItem(const DRAWITEMSTRUCT* dis) {
        const RECT& rc = dis->rcItem;
        if (rc.right <= rc.left || rc.bottom <= rc.top) return;

        bool selected = (dis->itemState & ODS_SELECTED) != 0;
        bool focused = (dis->itemState & ODS_FOCUS) != 0;
        bool comboEdit = (dis->itemState & ODS_COMBOBOXEDIT) != 0;
        bool disabled = (dis->itemState & ODS_DISABLED) != 0 || !IsWindowEnabled(dis->hwndItem);
        COLORREF bg = disabled ? kBgCard : (comboEdit ? kBgInput : (selected ? kBgRowSelected : kBgCardElevated));
        FillSolidRect(dis->hDC, rc, bg);
        if (focused && comboEdit && !disabled) {
            DrawRoundRect(dis->hDC, rc, S(3), CLR_INVALID, kBorderGold, 1);
        }

        if (dis->itemID != static_cast<UINT>(-1)) {
            const std::wstring text = ReadComboItemText(dis->hwndItem, static_cast<int>(dis->itemID));
            COLORREF col = kTextPrimary;
            if (disabled) {
                col = kTextMuted;
            } else if (dis->CtlID == ID_COMBO_ITEM_RARITY && dis->itemID < 4) {
                col = RarityColor(static_cast<uint8_t>(dis->itemID));
            } else if (dis->CtlID == ID_COMBO_GIVE_RARITY && dis->itemID >= 1 && dis->itemID <= 3) {
                col = RarityColor(static_cast<uint8_t>(dis->itemID - 1));
            } else if (selected && !comboEdit) {
                col = kAccentGold;
            }
            RECT txtRc = { rc.left + S(6), rc.top, rc.right - S(4), rc.bottom };
            DrawTextStyled(dis->hDC, text.c_str(), txtRc, venompoolFonts_.small, col, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
    }

    void DrawCustomButton(const DRAWITEMSTRUCT* dis) {
        const int id = static_cast<int>(dis->CtlID);
        auto it = buttonMeta_.find(id);
        if (it == buttonMeta_.end()) return;
        const ButtonMeta& meta = it->second;

        const RECT& rc = dis->rcItem;
        const int w = rc.right - rc.left;
        const int h = rc.bottom - rc.top;
        if (w <= 0 || h <= 0) return;

        HDC hdc = EnsureItemScratch(dis->hDC, w, h);
        if (!hdc) return;

        RECT local = { 0, 0, w, h };
        bool pressed = (dis->itemState & ODS_SELECTED) != 0;
        bool focused = (dis->itemState & ODS_FOCUS) != 0;
        bool disabled = meta.disabled || ((dis->itemState & ODS_DISABLED) != 0);

        const bool onMainCanvas =
            (meta.style == ButtonStyle::NavTab || meta.style == ButtonStyle::TopmostPill ||
             meta.style == ButtonStyle::LangPill || meta.style == ButtonStyle::LanPill ||
             meta.style == ButtonStyle::SearchPill ||
             id == ID_RMODE_SPAWN || id == ID_RMODE_AFFIX);

        bool paintedCanvasBg = false;
        if (onMainCanvas && mainBgDc_ && hwnd_) {
            POINT pt{ 0, 0 };
            MapWindowPoints(dis->hwndItem, hwnd_, &pt, 1);
            if (pt.x >= 0 && pt.y >= 0 && pt.x + w <= mainBgW_ && pt.y + h <= mainBgH_) {
                BitBlt(hdc, 0, 0, w, h, mainBgDc_, pt.x, pt.y, SRCCOPY);
                paintedCanvasBg = true;
            }
        }
        if (!paintedCanvasBg) {
            COLORREF parentBg = kBgCard;
            if (onMainCanvas || id == ID_LAN_BTN_COPY_URL || id == ID_LAN_BTN_OPEN_BROWSER) {
                parentBg = kBgWindow;
            } else if (id == ID_BTN_ACTIVE_SET || id == ID_BTN_ACTIVE_ADD1K ||
                       id == ID_BTN_ACTIVE_ADD10K || id == ID_BTN_ACTIVE_MAX ||
                       id == ID_BTN_SC_TRIGGER || id == ID_BTN_SC_CLOSE || id == ID_BTN_SC_TRIGGER_NEAREST) {
                parentBg = kBgCardElevated;
            } else if (id == ID_BTN_UNLOCK_RECIPES) {
                parentBg = kBgSubtleStrip;
            } else if (id == ID_POP_BTN_X10 || id == ID_POP_BTN_X99 || id == ID_POP_BTN_APPLY || id == ID_POP_BTN_CLOSE) {
                parentBg = kBgPopover;
            }
            FillSolidRect(hdc, local, parentBg);
        }

        if (meta.style == ButtonStyle::ClassTile) {
            DrawClassTile(hdc, id - ID_CLASS_TILE_FIRST, w, h, meta.hoverProgress, pressed, focused);
        } else if (meta.style == ButtonStyle::InvCatTab) {
            const int ringSz = std::min(w, S(44));
            RECT ringRc = { (w - ringSz) / 2, S(0), (w + ringSz) / 2, ringSz };
            if (meta.active) {
                DrawUiSprite(hdc, nrfw::UiSprite::TabSelectionRing, ringRc, 250, true);
            } else if (meta.hovered) {
                DrawUiSprite(hdc, nrfw::UiSprite::TabSelectionRing, ringRc, 95, true);
            }

            const int iconSz = S(28);
            RECT icoRc = { (w - iconSz) / 2, (ringSz - iconSz) / 2, (w + iconSz) / 2, (ringSz + iconSz) / 2 };
            nrfw::UiSprite sp = meta.active ? meta.iconSelected : meta.iconNormal;
            DrawUiSprite(hdc, sp, icoRc, meta.active ? 255 : (meta.hovered ? 225 : 165), true);

            RECT lblRc = { 0, ringSz - S(2), w, h };
            DrawTextStyled(hdc, meta.title.c_str(), lblRc,
                           meta.active ? venompoolFonts_.smallBold : venompoolFonts_.small,
                           meta.active ? kAccentGold : (meta.hovered ? kTextPrimary : kTextMuted),
                           DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        } else if (meta.style == ButtonStyle::NavTab) {
            // Borderless open painterly navigation tab: zero cage around inactive tabs!
            if (meta.active) {
                DrawRoundRect(hdc, local, S(7), RGB(0x21, 0x1D, 0x18), CLR_INVALID, 0);
                if (moonknightAssets_.IsLoaded()) {
                    moonknightAssets_.DrawSpriteStretchRounded(
                        hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::TabActiveWash), local, S(7), 95, true);
                }
                RECT underline = { S(16), h - S(3), w - S(16), h - S(1) };
                FillSolidRect(hdc, underline, kAccentGold);
                if (moonknightAssets_.IsLoaded()) {
                    const int pSz = S(9);
                    DrawUiSprite(hdc, nrfw::UiSprite::PipDiamondOn,
                                 { (w - pSz) / 2, h - pSz + S(1), (w + pSz) / 2, h + S(1) }, 235, true);
                }
            } else if (meta.hovered) {
                DrawRoundRect(hdc, local, S(7), RGB(0x1C, 0x19, 0x16), CLR_INVALID, 0);
                if (moonknightAssets_.IsLoaded()) {
                    moonknightAssets_.DrawSpriteStretchRounded(
                        hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::TabActiveWash), local, S(7), 38, true);
                }
            }

            int textX = S(4);
            if (meta.iconNormal != nrfw::UiSprite::Count && moonknightAssets_.IsLoaded()) {
                const int icSz = S(14);
                RECT icRc = { S(6), (h - icSz) / 2, S(6) + icSz, (h + icSz) / 2 };
                DrawUiSprite(hdc, meta.iconNormal, icRc, meta.active ? 255 : (meta.hovered ? 225 : 175), true);
                textX = icRc.right + S(3);
            }
            RECT txtRc = { textX, 0, w - S(4), h - S(1) };
            HFONT tabFont = meta.active ? venompoolFonts_.smallBold : venompoolFonts_.small;
            DrawTextStyled(hdc, meta.title.c_str(), txtRc, tabFont,
                           meta.active ? kAccentGold : (meta.hovered ? kTextPrimary : kTextSecondary),
                           DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

            if (meta.badgeDot) {
                DrawCircle(hdc, w - S(9), S(8), S(3), kAccentGold);
            }
        } else if (meta.style == ButtonStyle::SubTab) {
            const bool spot = id >= ID_MAP_SPOT_FIRST && id < ID_QOL_FIRST;
            const bool inCard = spot || id == ID_BTN_SC_CORE_ONLY || id == ID_BTN_SC_CLOSED_ONLY;
            COLORREF restBg = inCard ? kBtnBg : kBgCard;
            COLORREF fill = meta.active ? kToggleOnBg : (meta.hovered ? kBtnHover : restBg);
            DrawRoundRect(hdc, local, S(7), fill, CLR_INVALID, 0);
            if (meta.active) {
                if (moonknightAssets_.IsLoaded()) {
                    moonknightAssets_.DrawSpriteStretchRounded(
                        hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::TabActiveWash), local, S(7), 65, true);
                }
                RECT bar = { S(14), h - S(2), w - S(14), h };
                FillSolidRect(hdc, bar, kAccentGold);
            }
            RECT subTxtRc = { S(6), 0, w - S(6), h };
            DrawTextStyled(hdc, meta.title.c_str(), subTxtRc,
                           spot ? (meta.active ? venompoolFonts_.bodyBold : venompoolFonts_.body)
                                : (meta.active ? venompoolFonts_.smallBold : venompoolFonts_.small),
                           meta.active ? kAccentGold : (meta.hovered ? kTextPrimary : kTextSecondary),
                           DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            if (meta.badgeDot) {
                DrawCircle(hdc, w - S(7), S(7), S(3), kAccentGold);
            }
        } else if (meta.style == ButtonStyle::ToggleTile) {
            // Sleek borderless toggle row with official Open Beta diamond emblem & smoothly animated capsule switch
            const float ht = std::clamp(meta.hoverProgress, 0.0f, 1.0f);
            const float tt = meta.toggleProgressInit ? std::clamp(meta.toggleProgress, 0.0f, 1.0f)
                                                     : (meta.active ? 1.0f : 0.0f);
            COLORREF offBg = LerpColor(kToggleOffBg, kToggleOffHover, ht);
            COLORREF onBg  = LerpColor(kToggleOnBg, kToggleOnHover, ht);
            COLORREF fill  = LerpColor(offBg, onBg, tt);
            if (disabled) fill = kBgInput;
            else if (pressed) fill = kBtnPressed;
            DrawRoundRect(hdc, local, S(7), fill, CLR_INVALID, 0);
            if (tt > 0.02f) {
                if (moonknightAssets_.IsLoaded()) {
                    moonknightAssets_.DrawSpriteStretchRounded(
                        hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::TabActiveWash), local, S(7),
                        static_cast<BYTE>(52.0f * tt + 0.5f), true);
                }
                RECT accentBar = { S(1), S(4), S(4), h - S(4) };
                FillSolidRect(hdc, accentBar, LerpColor(fill, kAccentGold, tt));
            }

            // Official Open Beta diamond emblem (crisp hollow cream pip when OFF, burnished gold diamond when ON)
            int xCursor = S(9);
            if (moonknightAssets_.IsLoaded()) {
                const int dSz = std::min(h - S(6), S(15));
                RECT dRc = { xCursor, (h - dSz) / 2, xCursor + dSz, (h + dSz) / 2 };
                DrawUiSprite(hdc, meta.active ? nrfw::UiSprite::ToggleDiamondOn : nrfw::UiSprite::PipDiamondOff,
                             dRc, meta.active ? 255 : 165, true);
                xCursor = dRc.right + S(5);
            }

            // Quiet borderless hotkey chip
            const int hkPadY = (h <= S(24)) ? S(3) : S(5);
            const bool extra = id >= ID_QOL_FIRST && id < ID_QOL_FIRST + static_cast<int>(kQolCount);
            RECT hkRc = { xCursor, hkPadY, xCursor + S(extra ? 48 : 28), h - hkPadY };
            DrawRoundRect(hdc, hkRc, S(4), LerpColor(RGB(0x1E, 0x1B, 0x18), kAccentGoldDim, tt), CLR_INVALID, 0);
            DrawTextStyled(hdc, meta.pending ? L"..." : meta.hotkeyLabel ? meta.hotkeyLabel : L"", hkRc, venompoolFonts_.monoBold,
                           LerpColor(kTextMuted, kAccentGold, tt), DT_CENTER | DT_VCENTER | DT_SINGLELINE);

            const int swW = S(34), swH = S(17);
            RECT swRc = { w - S(10) - swW, (h - swH) / 2, w - S(10), (h + swH) / 2 };
            RECT lblRc = { hkRc.right + S(8), 0, swRc.left - S(6), h };
            DrawTextStyled(hdc, meta.title.c_str(), lblRc, meta.active ? venompoolFonts_.bodyBold : venompoolFonts_.body,
                           disabled ? kTextMuted : id == ID_QOL_FIRST + kQolInstagibIndex ? kTextAlert : LerpColor(kTextSecondary, kTextPrimary, std::max(tt, ht * 0.6f)),
                           DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

            DrawRoundRect(hdc, swRc, swH / 2, LerpColor(kSwitchTrackOff, kSwitchTrackOn, tt), CLR_INVALID, 0);
            const int knobR = (swH - S(5)) / 2;
            const int knobXOff = swRc.left + knobR + S(3);
            const int knobXOn  = swRc.right - knobR - S(3);
            const int knobX = knobXOff + static_cast<int>(static_cast<float>(knobXOn - knobXOff) * tt + 0.5f);
            DrawCircle(hdc, knobX, (swRc.top + swRc.bottom) / 2, knobR, disabled ? kTextMuted : kSwitchKnob);
        } else if (meta.style == ButtonStyle::TopmostPill) {
            COLORREF fill = meta.active ? (meta.hovered ? kToggleOnHover : kToggleOnBg)
                                        : (meta.hovered ? kBtnHover : RGB(0x1C, 0x1A, 0x17));
            if (pressed) fill = kBtnPressed;
            COLORREF border = meta.hovered ? kBorderHover : CLR_INVALID;
            DrawRoundRect(hdc, local, S(7), fill, border, (border != CLR_INVALID) ? 1 : 0);
            const wchar_t* label = meta.active ? T(L"★ 已置顶", L"★ Pinned") : T(L"☆ 置顶", L"☆ Pin");
            DrawTextStyled(hdc, label, local, venompoolFonts_.small,
                           meta.active ? kAccentGold : (meta.hovered ? kTextPrimary : kTextSecondary),
                           DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        } else if (meta.style == ButtonStyle::SearchPill) {
            COLORREF fill = pressed ? kBtnPressed : (meta.hovered ? kBtnHover : RGB(0x1B, 0x19, 0x16));
            COLORREF border = meta.hovered ? kBorderGold : RGB(0x31, 0x2B, 0x23);
            DrawRoundRect(hdc, local, S(7), fill, border, 1);
            int tx = S(8);
            if (moonknightAssets_.IsLoaded()) {
                const int icSz = S(13);
                DrawUiSprite(hdc, nrfw::UiSprite::IconSearch,
                             { tx, (h - icSz) / 2, tx + icSz, (h + icSz) / 2 },
                             meta.hovered ? 240 : 180, true);
                tx += icSz + S(4);
            }
            DrawTextStyled(hdc, meta.title.c_str(), { tx, 0, w - S(6), h }, venompoolFonts_.small,
                           meta.hovered ? kAccentGold : kTextMutedLift,
                           DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        } else if (meta.style == ButtonStyle::LangPill) {
            COLORREF fill = pressed ? kBtnPressed : (meta.hovered ? kBtnHover : RGB(0x1C, 0x1A, 0x17));
            COLORREF border = meta.hovered ? kBorderHover : CLR_INVALID;
            DrawRoundRect(hdc, local, S(7), fill, border, (border != CLR_INVALID) ? 1 : 0);
            DrawTextStyled(hdc, meta.title.c_str(), local, venompoolFonts_.smallBold,
                           meta.hovered ? kAccentGoldHover : kAccentGold,
                           DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        } else if (meta.style == ButtonStyle::LanPill) {
            COLORREF fill = meta.active ? (meta.hovered ? RGB(0x20, 0x31, 0x24) : RGB(0x18, 0x26, 0x1C))
                                        : (pressed ? kBtnPressed : (meta.hovered ? kBtnHover : RGB(0x1C, 0x1A, 0x17)));
            COLORREF border = meta.hovered ? kBorderHover : CLR_INVALID;
            DrawRoundRect(hdc, local, S(7), fill, border, (border != CLR_INVALID) ? 1 : 0);
            int txtLeft = S(18);
            if (moonknightAssets_.IsLoaded()) {
                const int gSz = S(15);
                RECT gRc = { S(7), (h - gSz) / 2, S(7) + gSz, (h + gSz) / 2 };
                DrawUiSprite(hdc, meta.active ? nrfw::UiSprite::IconLanOnline : nrfw::UiSprite::IconRealmGlobe,
                             gRc, meta.active ? 250 : (meta.hovered ? 230 : 190), true);
                if (meta.active) {
                    DrawCircle(hdc, gRc.right - S(1), gRc.bottom - S(2), S(2), kStatusConnected);
                }
                txtLeft = gRc.right + S(2);
            } else {
                const COLORREF dotCol = meta.active ? kStatusConnected : RGB(0x6E, 0x67, 0x5E);
                DrawCircle(hdc, local.left + S(12), (local.top + local.bottom) / 2, S(4), dotCol);
            }
            RECT txtRc = { txtLeft, local.top, local.right - S(5), local.bottom };
            DrawTextStyled(hdc, meta.title.c_str(), txtRc, venompoolFonts_.smallBold,
                           meta.active ? kTextPrimary : (meta.hovered ? kTextPrimary : kTextSecondary),
                           DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        } else if (meta.style == ButtonStyle::PrimaryGold) {
            DrawBurnishedBrassButton(hdc, local, S(6), meta.hovered, pressed, disabled);
            if (!disabled && !pressed && moonknightAssets_.IsLoaded()) {
                moonknightAssets_.DrawSpriteStretchRounded(
                    hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::TabActiveWash), local, S(6), meta.hovered ? 34 : 22, true);
            }
            COLORREF txtCol = disabled ? kTextMuted : kTextDark;
            DrawTextStyled(hdc, meta.title.c_str(), local, venompoolFonts_.smallBold, txtCol,
                           DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        } else if (meta.style == ButtonStyle::AccentTonal) {
            COLORREF fill = disabled ? RGB(0x17, 0x15, 0x13)
                                     : (pressed ? kBtnAccentPress : (meta.hovered ? kBtnAccentHover : kBtnAccentBg));
            COLORREF border = disabled ? CLR_INVALID
                                       : (pressed ? kBtnAccentBorder : (meta.hovered ? kBtnAccentBorderHover : kBtnAccentBorder));
            COLORREF txtCol = disabled ? kTextMuted : (meta.hovered ? kAccentGoldHover : kBtnAccentText);
            DrawRoundRect(hdc, local, S(6), fill, border, (border != CLR_INVALID) ? 1 : 0);
            if (!disabled && !pressed && (local.bottom - local.top) >= 6) {
                const int inset = std::max(2, S(3));
                AlphaFillRect(hdc, { local.left + inset, local.top + 1, local.right - inset, local.top + 2 },
                              kBtnPrimarySpecular, meta.hovered ? 48 : 30);
            }
            DrawTextStyled(hdc, meta.title.c_str(), local, venompoolFonts_.smallBold, txtCol,
                           DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        } else if (meta.style == ButtonStyle::DangerTonal) {
            COLORREF fill = disabled ? RGB(0x17, 0x15, 0x13)
                                     : (pressed ? kBtnDangerPress : (meta.hovered ? kBtnDangerHover : kBtnDangerBg));
            COLORREF border = disabled ? CLR_INVALID : kBtnDangerBorder;
            COLORREF txtCol = disabled ? kTextMuted : kBtnDangerText;
            DrawRoundRect(hdc, local, S(6), fill, border, (border != CLR_INVALID) ? 1 : 0);
            DrawTextStyled(hdc, meta.title.c_str(), local, venompoolFonts_.smallBold, txtCol,
                           DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        } else {
            const bool isAdminVerifiedBadge = (id == ID_BTN_RESTART_ADMIN && disabled);
            const float ht = std::clamp(meta.hoverProgress, 0.0f, 1.0f);
            COLORREF fill = isAdminVerifiedBadge
                ? RGB(0x18, 0x26, 0x1C)
                : (disabled ? RGB(0x17, 0x15, 0x13) : (pressed ? kBtnPressed : LerpColor(kBtnBg, kBtnHover, ht)));
            COLORREF border = (!disabled && !pressed && ht > 0.05f) ? LerpColor(fill, kBorderHover, ht) : CLR_INVALID;
            COLORREF txtCol = isAdminVerifiedBadge
                ? kStatusConnected
                : (disabled ? kTextMuted : (meta.pending ? kAccentGold : kTextPrimary));
            DrawRoundRect(hdc, local, S(6), fill, border, (border != CLR_INVALID) ? 1 : 0);
            DrawTextStyled(hdc, meta.title.c_str(), local,
                           isAdminVerifiedBadge ? venompoolFonts_.smallBold : venompoolFonts_.small, txtCol,
                           DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }

        if (focused && !disabled && meta.style != ButtonStyle::InvCatTab && meta.style != ButtonStyle::ClassTile) {
            RECT focusRc = { local.left + 1, local.top + 1, local.right - 1, local.bottom - 1 };
            DrawRoundRect(hdc, focusRc, S(5), CLR_INVALID, kBorderGold, 1);
        }

        BitBlt(dis->hDC, rc.left, rc.top, w, h, hdc, 0, 0, SRCCOPY);
    }

    void PaintClassPortrait(HDC hdc) {
        const auto& cls = GridClass(selectedClassIndex_);
        const auto* live = snapshot_.FindClassInsight(cls.classId);
        const bool valid = snapshot_.inWorld && live && live->valid;
        const RECT& rc = layout_.classDetails;
        const int h = rc.bottom - rc.top;
        const UINT line = DT_CENTER | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS;

        FillSolidRect(hdc, rc, RGB(14, 19, 29));
        moonknightAssets_.DrawSpriteCover(hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::CanvasWashMist), rc, 85);
        const int titleY = rc.bottom - std::clamp(h / 3, S(128), S(184));
        const RECT art{ rc.left, rc.top, rc.right, titleY };
        const int portrait = nrfw::FindClassPortraitAssetIndex(cls.classId);
        if (portrait < 0 || !moonknightAssets_.DrawSprite(hdc, static_cast<uint32_t>(portrait), art)) {
            const int crest = nrfw::FindClassIconAssetIndex(cls.classId);
            if (crest >= 0) moonknightAssets_.DrawSprite(hdc, static_cast<uint32_t>(crest), art);
        }

        const int space = (rc.bottom - titleY) / 6;
        auto row = [&](int n) -> RECT {
            return { rc.left + S(3), titleY + space * n, rc.right - S(3), titleY + space * (n + 1) };
        };
        const bool active = snapshot_.inWorld && snapshot_.activeClassId == cls.classId;
        DrawTextStyled(hdc, active ? T(L"★ 已装备", L"★ Equipped") : T(L"已选职业", L"Selected class"),
                       row(0), venompoolFonts_.small, kTextSecondary, line);
        DrawTextShadowed(hdc, isEn_ ? cls.nameEn : cls.nameZh, row(1), venompoolFonts_.title, kAccentGoldHover, line);
        DrawTextStyled(hdc, isEn_ ? cls.factionEn : cls.nameEn, row(2), venompoolFonts_.body, kTextPrimary, line);
        const wchar_t* state = !valid ? T(L"暂无数据", L"No data")
                                      : live->discovered ? T(L"已发现", L"Discovered") : T(L"未发现", L"Locked");
        DrawTextStyled(hdc, state, row(3), venompoolFonts_.smallBold,
                       valid && live->discovered ? kStatusConnected : kTextSecondary, line);
        DrawPainterlyDivider(hdc, { rc.left + S(10), row(4).top - S(3), rc.right - S(10), row(4).top + S(3) });
        DrawTextStyled(hdc, T(L"当前 / 累计洞察", L"Current / Total"), row(4), venompoolFonts_.small, kTextSecondary, line);
        const auto points = valid ? std::to_wstring(live->currentPoints) + L" / " + std::to_wstring(live->totalPoints) : L"— / —";
        DrawTextStyled(hdc, points.c_str(), row(5), venompoolFonts_.monoBold, kAccentGoldHover, line);
    }

    void DrawClassTile(HDC hdc, size_t index, int w, int h, float hover, bool pressed, bool focused) {
        const auto& cls = GridClass(index);
        const auto* live = snapshot_.FindClassInsight(cls.classId);
        const bool valid = snapshot_.inWorld && live && live->valid;
        const bool locked = valid && !live->discovered;
        const bool selected = selectedClassIndex_ == index;

        // Draw the same continuous cloth behind the child button and its faction flag.
        RECT backdrop = layout_.classBoard;
        const auto& tile = layout_.classTiles[index];
        OffsetRect(&backdrop, -tile.left, -tile.top);
        const int saved = SaveDC(hdc);
        IntersectClipRect(hdc, 0, 0, w, h);
        moonknightAssets_.DrawSprite(hdc, nrfw::class_art::Board, backdrop, 255, false, true);
        RestoreDC(hdc, saved);

        // Reserve the points line even when empty so all six badges stay aligned.
        const bool compact = h < S(86) || w < S(65);
        const int lineH = compact ? S(15) : S(18);
        const int size = std::min({ S(80), w * 3 / 5, h - 2 * lineH - S(10) });
        if (size <= 0) return;
        const int x = (w - size) / 2;
        const int y = (h - size - 2 * lineH) / 2;
        const RECT medal{ x, y, x + size, y + size };
        if (selected) DrawAlphaGlowDisc(hdc, w / 2, y + size / 2, size * 0.71f, kAccentGold, 110);
        const int badge = nrfw::FindClassBadgeAssetIndex(cls.classId);
        if (badge < 0 || !moonknightAssets_.DrawSprite(hdc, static_cast<uint32_t>(badge), medal,
                                                      locked ? 120 : 255, true, true)) {
            DrawUiSprite(hdc, nrfw::UiSprite::NavTabClasses, medal, 155, true);
        }
        if (selected || hover > 0 || pressed) {
            RECT halo = medal;
            InflateRect(&halo, size / 8, size / 8);
            const BYTE opacity = selected || pressed ? 255 : static_cast<BYTE>(hover * 130);
            moonknightAssets_.DrawSprite(hdc, nrfw::class_art::Selection, halo, opacity, true, true);
            if (selected) DrawAlphaRing(hdc, w / 2, y + size / 2, size * 0.47f, S(2), RGB(255, 249, 213), 215);
        }

        const wchar_t* name = isEn_ ? cls.nameEn : cls.nameZh;
        HFONT font = compact ? venompoolFonts_.small : venompoolFonts_.body;
        if (isEn_ && MeasureSingleLineWidth(hdc, name, font) > w - S(6)) font = venompoolFonts_.small;
        const RECT label{ 0, medal.bottom, w, medal.bottom + lineH };
        DrawClassLabel(hdc, name, label, font, selected ? RGB(255, 247, 213) : RGB(246, 246, 246));
        if (selected) {
            const int base = label.bottom;
            const int inset = S(8);
            const auto gold = focused ? RGB(255, 250, 220) : RGB(227, 208, 154);
            DrawHLine(hdc, inset, w - inset, base, gold);
            DrawDiamond(hdc, inset, base, S(2), gold);
            DrawDiamond(hdc, w - inset, base, S(2), gold);
        }
        if (valid && live->currentPoints > 0) {
            const RECT points{ 0, label.bottom + S(1), w, label.bottom + S(1) + lineH };
            const auto color = live->currentPoints < 100 ? RGB(255, 82, 36) : RGB(89, 221, 255);
            DrawClassLabel(hdc, std::to_wstring(live->currentPoints).c_str(), points,
                           compact ? venompoolFonts_.monoBold : venompoolFonts_.countBold, color);
        }
    }

    void DrawCatalogItemListItem(const DRAWITEMSTRUCT* dis) {
        if (dis->itemID == static_cast<UINT>(-1)) return;
        size_t total = 0;
        const auto* items = nrfw::GetCatalogItems(total);
        if (!items) return;

        const RECT& rc = dis->rcItem;
        const int w = rc.right - rc.left;
        const int h = rc.bottom - rc.top;
        if (w <= 0 || h <= 0) return;

        HDC hdc = EnsureItemScratch(dis->hDC, w, h);
        if (!hdc) return;

        FillSolidRect(hdc, { 0, 0, w, h }, kBgInput);

        RECT cardRcs[2]{};
        CalcCatalogCardRects(w, h, cardRcs[0], cardRcs[1]);

        for (int col = 0; col < 2; ++col) {
            const size_t itemPos = static_cast<size_t>(dis->itemID) * 2 + static_cast<size_t>(col);
            if (itemPos >= filteredCatalogItems_.size()) continue;
            const size_t idx = filteredCatalogItems_[itemPos];
            if (idx >= total) continue;
            const auto& it = items[idx];
            const RECT& cRc = cardRcs[col];
            const bool selected = (static_cast<int>(itemPos) == selectedCatalogIdx_);
            const bool hovered  = (static_cast<int>(itemPos) == catalogHoverIdx_);
            const auto caps = nrfw::QueryItemCapabilities(it.guid, it.cat);

            COLORREF bg = selected ? RGB(0x28, 0x22, 0x18) : (hovered ? RGB(0x22, 0x1E, 0x1A) : kBgCardElevated);
            COLORREF bd = selected ? kBorderGold : (hovered ? RGB(0x5A, 0x4A, 0x32) : RGB(0x2E, 0x28, 0x21));
            DrawRoundRect(hdc, cRc, S(6), bg, bd, 1);
            if (selected) {
                FillSolidRect(hdc, { cRc.left + 1, cRc.top + S(6), cRc.left + S(3), cRc.bottom - S(6) }, kAccentGold);
            }

            // Icon container (30x30)
            const int boxSz = S(30);
            const int bx = cRc.left + S(7);
            const int by = (cRc.top + cRc.bottom - boxSz) / 2;
            RECT boxRc = { bx, by, bx + boxSz, by + boxSz };
            DrawRoundRect(hdc, boxRc, S(4), RGB(0x13, 0x11, 0x0F), RGB(0x36, 0x2F, 0x26), 1);
            const int32_t iconIdx = nrfw::FindItemIconAssetIndex(it.guid);
            if (iconIdx >= 0 && moonknightAssets_.IsLoaded()) {
                moonknightAssets_.DrawSprite(hdc, static_cast<uint32_t>(iconIdx),
                                             { bx + S(2), by + S(2), bx + boxSz - S(2), by + boxSz - S(2) }, 255, true);
            }

            // Quick [+1] / [+10] buttons
            RECT btn1Rc{}, btn10Rc{};
            CalcCatalogCardButtons(cRc, caps.isStackable, btn1Rc, btn10Rc);
            const bool h1  = hovered && (catalogHoverBtn_ == 1);
            const bool h10 = hovered && (catalogHoverBtn_ == 2);
            DrawRoundRect(hdc, btn1Rc, S(4), h1 ? RGB(0x3D, 0x33, 0x26) : RGB(0x2A, 0x24, 0x1E),
                          h1 ? kBorderGold : RGB(0x45, 0x3A, 0x2C), 1);
            DrawTextStyled(hdc, L"+1", btn1Rc, venompoolFonts_.small, h1 ? kAccentGold : kTextPrimary,
                           DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            if (caps.isStackable) {
                DrawRoundRect(hdc, btn10Rc, S(4), h10 ? RGB(0x4A, 0x3A, 0x20) : RGB(0x30, 0x27, 0x1A),
                              h10 ? kBorderGold : RGB(0x73, 0x5B, 0x31), 1);
                DrawTextStyled(hdc, L"+10", btn10Rc, venompoolFonts_.small, h10 ? RGB(0xFF, 0xE7, 0xAA) : kAccentGold,
                               DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }

            // 2-line title & meta clipped strictly left of quick buttons
            const int tx = boxRc.right + S(7);
            const int tr = btn1Rc.left - S(5);
            if (tr > tx + S(20)) {
                const int midY = (cRc.top + cRc.bottom) / 2;
                DrawTextStyled(hdc, ItemDisplayName(&it), { tx, cRc.top + S(4), tr, midY + S(1) },
                               selected ? venompoolFonts_.bodyBold : venompoolFonts_.body,
                               it.isUnique ? RarityColor(it.uniqueRarity) : kTextPrimary,
                               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                std::wstring sub = std::wstring(CatName(it.cat)) + L" · " +
                                   ((it.dropLevel > 0) ? (L"Lv." + std::to_wstring(it.dropLevel))
                                                       : std::wstring(caps.isStackable ? T(L"堆叠", L"Stack") : L"—"));
                DrawTextStyled(hdc, sub.c_str(), { tx, midY - S(1), tr, cRc.bottom - S(4) },
                               venompoolFonts_.small, kTextMuted,
                               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }
        }

        BitBlt(dis->hDC, rc.left, rc.top, w, h, hdc, 0, 0, SRCCOPY);
    }

    void DrawCurAffixListItem(const DRAWITEMSTRUCT* dis) {
        if (dis->itemID == static_cast<UINT>(-1) || dis->itemID >= workingAffixes_.size()) return;
        const auto& spec = workingAffixes_[dis->itemID];
        const auto* af = nrfw::FindCatalogAffixByGuid(spec.guid);
        const bool selected = (dis->itemState & ODS_SELECTED) != 0;

        const RECT& rc = dis->rcItem;
        const int w = rc.right - rc.left;
        const int h = rc.bottom - rc.top;
        if (w <= 0 || h <= 0) return;

        HDC hdc = EnsureItemScratch(dis->hDC, w, h);
        if (!hdc) return;

        FillSolidRect(hdc, { 0, 0, w, h }, selected ? kBgRowSelected : ((dis->itemID % 2 == 0) ? kBgInput : kBgRowAlt));
        if (selected) {
            DrawUiSprite(hdc, nrfw::UiSprite::RowSelectedLines, { 0, 0, w, h }, 90, false);
            FillSolidRect(hdc, { 0, S(2), S(3), h - S(2) }, kAccentGold);
        }

        std::wstring label = std::to_wstring(dis->itemID + 1) + L". " +
                             (af ? std::wstring(AffixDisplayName(af))
                                 : (std::wstring(T(L"词条 #", L"Affix #")) + std::to_wstring(spec.guid)));
        std::wstring meta = L"T" + std::to_wstring(spec.level) + T(L"·升", L"·E") + std::to_wstring(spec.exaltStacks);

        const int metaW = S(60);
        DrawTextStyled(hdc, label.c_str(), { S(8), 0, w - metaW - S(6), h },
                       venompoolFonts_.small, (af && af->enchType == 2) ? kTextAlert : kTextPrimary,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        DrawTextStyled(hdc, meta.c_str(), { w - metaW - S(4), 0, w - S(6), h },
                       venompoolFonts_.mono, kAccentGold, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

        BitBlt(dis->hDC, rc.left, rc.top, w, h, hdc, 0, 0, SRCCOPY);
    }

    void DrawCatalogAffixListItem(const DRAWITEMSTRUCT* dis) {
        if (dis->itemID == static_cast<UINT>(-1) || dis->itemID >= filteredCatalogAffixes_.size()) return;
        size_t total = 0;
        const auto* affixes = nrfw::GetCatalogAffixes(total);
        const size_t idx = filteredCatalogAffixes_[dis->itemID];
        if (!affixes || idx >= total) return;
        const auto& af = affixes[idx];
        const bool selected = (dis->itemState & ODS_SELECTED) != 0;

        const RECT& rc = dis->rcItem;
        const int w = rc.right - rc.left;
        const int h = rc.bottom - rc.top;
        if (w <= 0 || h <= 0) return;

        HDC hdc = EnsureItemScratch(dis->hDC, w, h);
        if (!hdc) return;

        FillSolidRect(hdc, { 0, 0, w, h }, selected ? kBgRowSelected : ((dis->itemID % 2 == 0) ? kBgInput : kBgRowAlt));
        if (selected) {
            DrawUiSprite(hdc, nrfw::UiSprite::RowSelectedLines, { 0, 0, w, h }, 90, false);
            FillSolidRect(hdc, { 0, S(2), S(3), h - S(2) }, kAccentGold);
        }

        std::wstring tag = std::wstring(L"[") + AffixTypeName(af.enchType) + L"]";
        const int tagW = S(isEn_ ? 72 : 48);
        DrawTextStyled(hdc, tag.c_str(), { S(6), 0, S(6) + tagW, h }, venompoolFonts_.small, AffixTypeColor(af.enchType),
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        DrawTextStyled(hdc, AffixDisplayName(&af), { S(8) + tagW, 0, w - S(6), h },
                       venompoolFonts_.small, selected ? kAccentGold : kTextPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        BitBlt(dis->hDC, rc.left, rc.top, w, h, hdc, 0, 0, SRCCOPY);
    }

    void DrawShortcutListItem(const DRAWITEMSTRUCT* dis) {
        if (!snapshot_.shortcuts || dis->itemID == static_cast<UINT>(-1) ||
            dis->itemID >= filteredShortcuts_.size()) return;
        const size_t idx = filteredShortcuts_[dis->itemID];
        if (idx >= snapshot_.shortcuts->size()) return;
        const auto& sc = (*snapshot_.shortcuts)[idx];
        const bool selected = (dis->itemState & ODS_SELECTED) != 0;

        const RECT& rc = dis->rcItem;
        const int w = rc.right - rc.left;
        const int h = rc.bottom - rc.top;
        if (w <= 0 || h <= 0) return;

        HDC hdc = EnsureItemScratch(dis->hDC, w, h);
        if (!hdc) return;

        FillSolidRect(hdc, { 0, 0, w, h }, selected ? kBgRowSelected : ((dis->itemID % 2 == 0) ? kBgInput : kBgRowAlt));
        if (selected) {
            DrawUiSprite(hdc, nrfw::UiSprite::RowSelectedLines, { 0, 0, w, h }, 95, false);
        }

        COLORREF stripeCol = kStatusConnected;
        if (selected) stripeCol = kAccentGold;
        else if (sc.isDisabled) stripeCol = kTextMuted;
        else if (!sc.isOpen) stripeCol = kStatusWaiting;
        else if (sc.isReusable) stripeCol = RGB(0x56, 0xB6, 0xC2);
        FillSolidRect(hdc, { 0, S(4), S(3), h - S(4) }, stripeCol);

        // Compact 2-line layout tailored for the 340-460px left column
        const uint8_t kIdx = static_cast<uint8_t>(sc.kind);
        const int colKind = S(8);
        const int colDesc = S(62);
        const int rightColW = S(104);
        const int colRight = w - rightColW;

        // Borderless tonal kind pill
        RECT kindRc = { colKind, (h - S(22)) / 2, colDesc - S(6), (h + S(22)) / 2 };
        const COLORREF kCol = ShortcutKindColor(sc.kind);
        DrawRoundRect(hdc, kindRc, S(5), kBgCardElevated, CLR_INVALID, 0);
        DrawTextStyled(hdc, ShortcutKindShortName(kIdx, isEn_), kindRc, venompoolFonts_.smallBold, kCol,
                       DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        // Description (line 1) + Zone (line 2)
        const std::wstring& desc = isEn_ ? (sc.descEn.empty() ? sc.descZh : sc.descEn)
                                         : (sc.descZh.empty() ? sc.descEn : sc.descZh);
        const std::wstring& zone = isEn_ ? (sc.zoneEn.empty() ? sc.zoneZh : sc.zoneEn)
                                         : (sc.zoneZh.empty() ? sc.zoneEn : sc.zoneZh);

        std::wstring line1 = desc;
        if (sc.isOneWay)    line1 += T(L" [单]", L" [1W]");
        if (sc.requiresKey) line1 += T(L" [钥]", L" [K]");

        std::wstring line2 = zone.empty() ? std::wstring(T(L"未知区域", L"Unknown")) : zone;
        if (sc.isReusable) line2 += T(L" · 复用", L" · Reuse");

        const COLORREF descCol = sc.isDisabled ? kTextMuted
                                               : (sc.isOpen && !sc.isReusable ? kTextSecondary : kTextPrimary);
        DrawTextStyled(hdc, line1.c_str(), { colDesc, S(3), colRight - S(4), h / 2 + S(1) },
                       (!sc.isOpen || selected) ? venompoolFonts_.bodyBold : venompoolFonts_.body,
                       descCol, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        DrawTextStyled(hdc, line2.c_str(), { colDesc, h / 2, colRight - S(4), h - S(3) },
                       venompoolFonts_.small, kTextMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        // Right column: Status Pill (line 1) + Distance / Dir / ΔY (line 2)
        const int pillW = S(58);
        RECT pillRc = { w - S(8) - pillW, S(4), w - S(8), h / 2 };
        const wchar_t* stText = T(L"未开启", L"Closed");
        COLORREF stBg = RGB(0x2B, 0x22, 0x15);
        COLORREF stTx = kAccentGold;
        if (sc.isDisabled) {
            stText = T(L"不可用", L"Lock");
            stBg = kBgCard;
            stTx = kTextMuted;
        } else if (sc.isOpen && sc.canOpen && sc.kind != nrfw::ShortcutKind::PushCog) {
            stText = T(L"待修复", L"Repair");
            stBg = RGB(0x16, 0x28, 0x2C);
            stTx = RGB(0x78, 0xCC, 0xD8);
        } else if (sc.isOpen) {
            stText = T(L"已开启", L"Open");
            stBg = RGB(0x18, 0x28, 0x1D);
            stTx = RGB(0x78, 0xC6, 0x8C);
        }
        DrawRoundRect(hdc, pillRc, S(4), stBg, CLR_INVALID, 0);
        DrawTextStyled(hdc, stText, pillRc, venompoolFonts_.smallBold, stTx, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        wchar_t distLine[64]{};
        std::swprintf(distLine, 64, L"%.1fm %ls %ls",
                      static_cast<double>(sc.distance),
                      CompassDirection(sc.dx, sc.dz, isEn_),
                      FormatHeightDelta(sc.dy, isEn_).c_str());
        DrawTextStyled(hdc, distLine, { colRight, h / 2, w - S(8), h - S(3) },
                       venompoolFonts_.small, sc.distance <= 20.0f ? kAccentGold : kTextSecondary,
                       DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        BitBlt(dis->hDC, rc.left, rc.top, w, h, hdc, 0, 0, SRCCOPY);
    }

    // ==================== LAN REMOTE COMPANION DIALOG ====================

    bool UpdateShortcutsScanState() {
        const bool isMinimized = hwnd_ && (IsIconic(hwnd_) != FALSE);
        const bool wantScan = (!isMinimized && IsWorldShortcutsActive()) ||
                              remoteServer_.IsRemoteShortcutsActive();
        moonknightEngine_.SetShortcutsScanEnabled(wantScan);
        return wantScan;
    }

    void SyncLanStatusButton() {
        const bool running = remoteServer_.IsRunning();
        auto it = buttonMeta_.find(ID_BTN_LAN);
        if (it != buttonMeta_.end() && it->second.active != running) {
            it->second.active = running;
            if (hBtnLan_) InvalidateRect(hBtnLan_, nullptr, FALSE);
        }
    }

    void UpdateLanDialogLabels() {
        if (!hLanDlg_) return;
        SetWindowTextW(hLanDlg_, T(L"手机 / 网页伴侣 (LAN / VPN)", L"LAN / VPN Web & Android Companion"));
        auto setBtn = [&](int id, HWND hBtn, const std::wstring& txt) {
            auto it = buttonMeta_.find(id);
            if (it != buttonMeta_.end()) {
                it->second.title = txt;
                if (hBtn) InvalidateRect(hBtn, nullptr, FALSE);
            }
        };
        const bool running = remoteServer_.IsRunning();
        setBtn(ID_LAN_BTN_TOGGLE, hLanBtnToggle_, running ? T(L"停止服务", L"Stop Server") : T(L"启动服务", L"Start Server"));
        buttonMeta_[ID_LAN_BTN_TOGGLE].style = running ? ButtonStyle::DangerTonal : ButtonStyle::PrimaryGold;
        setBtn(ID_LAN_BTN_GEN_PIN, hLanBtnGenPin_, T(L"随机 PIN", L"New PIN"));
        setBtn(ID_LAN_BTN_APPLY, hLanBtnApply_, T(L"保存并应用", L"Save & Apply"));
        setBtn(ID_LAN_BTN_COPY_URL, hLanBtnCopyUrl_, T(L"复制链接", L"Copy URL"));
        setBtn(ID_LAN_BTN_OPEN_BROWSER, hLanBtnOpenBrowser_, T(L"浏览器打开", L"Open"));
        setBtn(ID_LAN_BTN_MDNS_ANNOUNCE, hLanBtnMdns_, T(L"重新广播 mDNS", L"Re-announce mDNS"));
        buttonMeta_[ID_LAN_BTN_MDNS_ANNOUNCE].disabled = !running;
        if (hLanBtnMdns_) InvalidateRect(hLanBtnMdns_, nullptr, FALSE);
        const bool fwOk = fwStatus_.tcpRuleAllowed && fwStatus_.mdnsRuleAllowed;
        setBtn(ID_LAN_BTN_FW_ALLOW, hLanBtnFwAllow_,
               fwOk ? T(L"重新配置防火墙", L"Re-allow Firewall") : T(L"申请放行防火墙 (UAC)", L"Allow Firewall (UAC)"));
        buttonMeta_[ID_LAN_BTN_FW_ALLOW].style = fwOk ? ButtonStyle::Normal : ButtonStyle::AccentTonal;
        setBtn(ID_LAN_BTN_FW_REMOVE, hLanBtnFwRemove_, T(L"移除放行规则", L"Remove Rule"));
        if (hLanEditPort_) {
            SendMessageW(hLanEditPort_, EM_SETCUEBANNER, TRUE,
                         reinterpret_cast<LPARAM>(T(L"0 = 自动端口", L"0 = Auto")));
        }
        if (hLanEditPin_) {
            SendMessageW(hLanEditPin_, EM_SETCUEBANNER, TRUE,
                         reinterpret_cast<LPARAM>(T(L"留空免密", L"Blank=no PIN")));
        }
    }

    void PopulateLanEndpointCombo() {
        if (!hLanComboIp_) return;
        lanEndpoints_ = remoteServer_.GetNetworkEndpoints();
        const std::string preferred = remoteServer_.GetPreferredIp();
        const std::string bestIp = remoteServer_.GetBestLanIp();
        const std::string targetIp = !preferred.empty() ? preferred : bestIp;

        SendMessageW(hLanComboIp_, CB_RESETCONTENT, 0, 0);
        int selIdx = -1;
        for (size_t i = 0; i < lanEndpoints_.size(); ++i) {
            const auto& ep = lanEndpoints_[i];
            std::wstring tag = L"[NET]";
            if (ep.kind == "lan") tag = L"[LAN]";
            else if (ep.kind == "vpn") tag = L"[VPN]";
            std::wstring label = tag + L" " + LanUtf8ToWide(ep.adapterName) + L" · " + LanUtf8ToWide(ep.ip);
            SendMessageW(hLanComboIp_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
            if (selIdx < 0 && ep.ip == targetIp) {
                selIdx = static_cast<int>(i);
            }
        }
        if (lanEndpoints_.empty()) {
            SendMessageW(hLanComboIp_, CB_ADDSTRING, 0,
                         reinterpret_cast<LPARAM>(T(L"未检测到局域网 / VPN 网卡", L"No LAN / VPN adapter detected")));
            SendMessageW(hLanComboIp_, CB_SETCURSEL, 0, 0);
        } else {
            SendMessageW(hLanComboIp_, CB_SETCURSEL, (selIdx >= 0) ? selIdx : 0, 0);
        }
    }

    void RefreshLanDialogState(bool overwriteEdits) {
        const bool running = remoteServer_.IsRunning();
        const bool mdnsOn = remoteServer_.IsMdnsRunning();
        const int clients = remoteServer_.GetActiveClientCount();
        const std::string url = running ? remoteServer_.GetConnectUrl() : std::string{};
        const bool urlChanged = (url != lastRemoteUrl_);
        lastRemoteRunning_ = running;
        lastRemoteMdns_ = mdnsOn;
        lastRemoteClients_ = clients;
        lastRemoteUrl_ = url;

        if (!hLanDlg_) return;
        if (overwriteEdits) {
            fwStatus_ = nrfw::QueryTrainerFirewallStatus();
            int port = updaterSnap_.config.remotePort;
            if (port != 0 && (port < 1024 || port > 65535)) port = 0;
            if (running && port == 0) {
                // Keep 0 in edit box to represent dynamic auto port, showing actual bound port in status header
                SetWindowTextW(hLanEditPort_, L"0");
            } else {
                SetWindowTextW(hLanEditPort_, std::to_wstring(port).c_str());
            }

            std::string pin = running ? remoteServer_.GetPin() : updaterSnap_.config.remotePin;
            if (!running && pin.empty() && !lanPinInitialized_) {
                pin = GenerateRandom4DigitPin();
                lanPinInitialized_ = true;
            }
            SetWindowTextW(hLanEditPin_, LanUtf8ToWide(pin).c_str());
            PopulateLanEndpointCombo();
        }
        if (hLanEditUrl_) {
            SetWindowTextW(hLanEditUrl_, running ? LanUtf8ToWide(url).c_str()
                                                 : T(L"服务未启动", L"Server stopped"));
        }
        if (urlChanged || overwriteEdits) {
            if (running && !url.empty()) {
                lanQrMatrix_ = nrfw::EncodeQrCode(url, nrfw::QrEcc::Medium);
            } else {
                lanQrMatrix_ = {};
            }
        }
        UpdateLanDialogLabels();
        InvalidateRect(hLanDlg_, nullptr, FALSE);
    }

    void OpenOrFocusLanDialog() {
        if (hLanDlg_ && IsWindow(hLanDlg_)) {
            ShowWindow(hLanDlg_, SW_SHOW);
            SetForegroundWindow(hLanDlg_);
            RefreshLanDialogState(true);
            return;
        }

        const int dlgW = S(564);
        const int dlgH = S(478);
        DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
        RECT adj = { 0, 0, dlgW, dlgH };
        AdjustWindowRectForDpiSafe(&adj, style, FALSE, 0, rawDpi_);
        const int winW = adj.right - adj.left;
        const int winH = adj.bottom - adj.top;

        RECT ownerRc{};
        GetWindowRect(hwnd_, &ownerRc);
        const int posX = ownerRc.left + ((ownerRc.right - ownerRc.left) - winW) / 2;
        const int posY = ownerRc.top + ((ownerRc.bottom - ownerRc.top) - winH) / 2;

        hLanDlg_ = CreateWindowExW(
            0, kLanDlgClassName,
            T(L"手机 / 网页伴侣 (LAN / VPN)", L"LAN / VPN Web & Android Companion"),
            style, posX, posY, winW, winH,
            hwnd_, nullptr, hInst_, this);
        if (!hLanDlg_) return;

        if (hAppIconBig_)   SendMessageW(hLanDlg_, WM_SETICON, ICON_BIG,   reinterpret_cast<LPARAM>(hAppIconBig_));
        if (hAppIconSmall_) SendMessageW(hLanDlg_, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(hAppIconSmall_));

        ApplyDarkTitleBar(hLanDlg_);

        // Create controls inside the dialog (single primary CTA: Start Server)
        hLanBtnToggle_      = CreateCustomButton(hLanDlg_, ID_LAN_BTN_TOGGLE,        L"启动服务",          ButtonStyle::PrimaryGold);
        hLanEditPort_       = CreateDarkEdit(hLanDlg_, ID_LAN_EDIT_PORT,             L"0",                 ID_LAN_BTN_APPLY, true, 5);
        hLanEditPin_        = CreateDarkEdit(hLanDlg_, ID_LAN_EDIT_PIN,              L"",                  ID_LAN_BTN_APPLY, false, 8);
        hLanBtnGenPin_      = CreateCustomButton(hLanDlg_, ID_LAN_BTN_GEN_PIN,       L"随机 PIN",          ButtonStyle::Normal);
        hLanBtnApply_       = CreateCustomButton(hLanDlg_, ID_LAN_BTN_APPLY,         L"保存并应用",        ButtonStyle::Normal);
        hLanComboIp_        = CreateDarkComboBoxOnParent(hLanDlg_, ID_LAN_COMBO_IP);
        hLanBtnMdns_        = CreateCustomButton(hLanDlg_, ID_LAN_BTN_MDNS_ANNOUNCE, L"重新广播 mDNS",     ButtonStyle::Normal);
        hLanBtnFwAllow_     = CreateCustomButton(hLanDlg_, ID_LAN_BTN_FW_ALLOW,      L"申请放行防火墙 (UAC)", ButtonStyle::AccentTonal);
        hLanBtnFwRemove_    = CreateCustomButton(hLanDlg_, ID_LAN_BTN_FW_REMOVE,     L"移除放行规则",      ButtonStyle::Normal);
        hLanEditUrl_        = CreateDarkEdit(hLanDlg_, ID_LAN_EDIT_URL,              L"",                  0, false, 512);
        SendMessageW(hLanEditUrl_, EM_SETREADONLY, TRUE, 0);
        hLanBtnCopyUrl_     = CreateCustomButton(hLanDlg_, ID_LAN_BTN_COPY_URL,      L"复制链接",          ButtonStyle::Normal);
        hLanBtnOpenBrowser_ = CreateCustomButton(hLanDlg_, ID_LAN_BTN_OPEN_BROWSER,  L"浏览器打开",        ButtonStyle::Normal);

        SendMessageW(hLanEditPort_, WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.monoBold), TRUE);
        SendMessageW(hLanEditPin_,  WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.monoBold), TRUE);
        SendMessageW(hLanComboIp_,  WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.small), TRUE);
        SendMessageW(hLanComboIp_,  CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), S(20));
        SendMessageW(hLanComboIp_,  CB_SETITEMHEIGHT, 0, S(22));
        SendMessageW(hLanEditUrl_,  WM_SETFONT, reinterpret_cast<WPARAM>(venompoolFonts_.mono), TRUE);

        // Layout dialog controls
        const int M = S(14);
        const int pad = S(12);
        const int innerL = M + pad;
        const int innerR = dlgW - M - pad;

        MoveWindow(hLanBtnToggle_, innerR - S(104), M + S(10), S(104), S(30), TRUE);

        const int bodyTop = M + S(56) + S(10);
        const int qrSize = S(212);
        const int rx = M + qrSize + S(12) + pad;
        const int rw = innerR - rx;

        const int editH = S(26);
        MoveWindow(hLanEditPort_, rx + S(56) + S(6), bodyTop + S(24) + S(4), S(78), editH - S(8), TRUE);
        MoveWindow(hLanEditPin_,  rx + S(56) + S(6), bodyTop + S(56) + S(4), S(78), editH - S(8), TRUE);
        MoveWindow(hLanBtnGenPin_, rx + S(56) + S(92), bodyTop + S(56), rw - S(56) - S(92), editH, TRUE);
        MoveWindow(hLanBtnApply_, rx, bodyTop + S(88), rw, S(26), TRUE);
        MoveWindow(hLanComboIp_,  rx, bodyTop + S(142), rw, S(160), TRUE);
        MoveWindow(hLanBtnMdns_,  rx, bodyTop + S(174), rw, S(26), TRUE);

        const int fwTop = bodyTop + qrSize + S(10);
        const int fwH = S(46);
        const int fwBtnAllowW = S(148);
        const int fwBtnRmW = S(94);
        MoveWindow(hLanBtnFwRemove_, innerR - fwBtnRmW, fwTop + S(10), fwBtnRmW, S(26), TRUE);
        MoveWindow(hLanBtnFwAllow_,  innerR - fwBtnRmW - S(6) - fwBtnAllowW, fwTop + S(10), fwBtnAllowW, S(26), TRUE);

        const int urlY = fwTop + fwH + S(10);
        const int btnCopyW = S(78);
        const int btnOpenW = S(84);
        const int urlEditW = (innerR - innerL) - btnCopyW - btnOpenW - S(12);
        MoveWindow(hLanEditUrl_, innerL + S(6), urlY + S(5), urlEditW - S(12), S(20), TRUE);
        MoveWindow(hLanBtnCopyUrl_, innerL + urlEditW + S(6), urlY, btnCopyW, S(28), TRUE);
        MoveWindow(hLanBtnOpenBrowser_, innerR - btnOpenW, urlY, btnOpenW, S(28), TRUE);

        RefreshLanDialogState(true);
        ShowWindow(hLanDlg_, SW_SHOW);
        UpdateWindow(hLanDlg_);
    }

    bool ReadLanDialogInputs(int& outPort, std::string& outPin) {
        std::wstring portText = GetEditText(hLanEditPort_);
        int32_t portVal = 0;
        if (portText.empty()) {
            portVal = 0;
        } else if (!ParseEditInt(hLanEditPort_, portVal) ||
                   (portVal != 0 && (portVal < 1024 || portVal > 65535))) {
            SetToast(T(L"端口填 0 表示自动随机端口，或填写 1024–65535",
                       L"Enter 0 for auto dynamic port, or 1024–65535"), false);
            return false;
        }
        std::string pin = TrimAsciiCopy(LanWideToUtf8(GetEditText(hLanEditPin_)));
        if (pin.size() > 8) pin.resize(8);
        outPort = static_cast<int>(portVal);
        outPin = std::move(pin);
        return true;
    }

    bool CopyTextToClipboard(const std::wstring& text) {
        if (text.empty() || !OpenClipboard(hwnd_)) return false;
        bool ok = false;
        EmptyClipboard();
        const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
        HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
        if (hMem) {
            void* ptr = GlobalLock(hMem);
            if (ptr) {
                std::memcpy(ptr, text.c_str(), bytes);
                GlobalUnlock(hMem);
                if (SetClipboardData(CF_UNICODETEXT, hMem) != nullptr) {
                    ok = true;
                } else {
                    GlobalFree(hMem);
                }
            } else {
                GlobalFree(hMem);
            }
        }
        CloseClipboard();
        return ok;
    }

    std::string BuildUiExtraDiagContextUtf8() const {
        std::string out;
        out.reserve(384);
        const std::wstring gameDir = !updaterSnap_.config.gameDirOverride.empty()
            ? updaterSnap_.config.gameDirOverride
            : updaterSnap_.detectedGameDir;
        const char* srcStr = (updaterSnap_.config.updateSource == nrfw::UpdateSourcePref::GitHub) ? "github"
                           : (updaterSnap_.config.updateSource == nrfw::UpdateSourcePref::Quark)  ? "quark" : "auto";
        const char* routeStr = (updaterSnap_.effectiveRoute == nrfw::NetworkRoute::DirectGitHub)   ? "github"
                             : (updaterSnap_.effectiveRoute == nrfw::NetworkRoute::DomesticQuark)  ? "quark"
                             : (updaterSnap_.effectiveRoute == nrfw::NetworkRoute::Offline)        ? "offline" : "unknown";
        out += "GameDir: ";
        out += gameDir.empty() ? std::string("(none)") : LanWideToUtf8(gameDir);
        out += "\r\nUpdater.source: ";
        out += srcStr;
        out += "\r\nUpdater.route: ";
        out += routeStr;
        out += "\r\nUpdater.gameRunning: ";
        out += updaterSnap_.gameRunning ? "yes" : "no";
        out += "\r\nUpdater.trainerPhase: " + std::to_string(static_cast<unsigned>(updaterSnap_.trainer.phase));
        if (!updaterSnap_.trainer.remoteVersion.empty()) {
            out += " remote=" + LanWideToUtf8(updaterSnap_.trainer.remoteVersion);
        }
        out += "\r\nUpdater.zhPhase: " + std::to_string(static_cast<unsigned>(updaterSnap_.zhPatch.phase));
        if (!updaterSnap_.zhPatch.localVersion.empty()) {
            out += " local=" + LanWideToUtf8(updaterSnap_.zhPatch.localVersion);
        }
        if (!updaterSnap_.zhPatch.remoteVersion.empty()) {
            out += " remote=" + LanWideToUtf8(updaterSnap_.zhPatch.remoteVersion);
        }
        out += "\r\nLAN.running: ";
        out += remoteServer_.IsRunning() ? "yes" : "no";
        out += "\r\nLAN.port: " + std::to_string(remoteServer_.GetPort());
        out += "\r\nLAN.pinEnabled: ";
        out += remoteServer_.GetPin().empty() ? "no" : "yes";
        out += "\r\nLastToast: ";
        out += toastMessage_.empty() ? std::string("(none)") : LanWideToUtf8(toastMessage_);
        out += "\r\n";
        return out;
    }

    void CopyDiagnosticsToClipboard() {
        const std::string reportUtf8 = moonknightEngine_.BuildDiagnosticReportUtf8(BuildUiExtraDiagContextUtf8());
        const std::wstring out = LanUtf8ToWide(reportUtf8);
        if (CopyTextToClipboard(out)) {
            SetToast(T(L"已复制诊断信息到剪贴板，可直接粘贴反馈",
                       L"Copied diagnostics to clipboard"), true);
        } else {
            SetToast(T(L"复制诊断信息失败（剪贴板可能被占用）",
                       L"Failed to copy diagnostics to clipboard"), false);
        }
    }

    void ExportDiagnosticsLog() {
        const std::string reportUtf8 = moonknightEngine_.BuildDiagnosticReportUtf8(BuildUiExtraDiagContextUtf8());
        auto ensureDir = [](const std::wstring& dir) -> bool {
            if (dir.empty()) return false;
            if (CreateDirectoryW(dir.c_str(), nullptr)) return true;
            return GetLastError() == ERROR_ALREADY_EXISTS;
        };

        std::wstring logDir;
        wchar_t appData[MAX_PATH]{};
        const DWORD envLen = GetEnvironmentVariableW(L"LOCALAPPDATA", appData, MAX_PATH);
        if (envLen > 0 && envLen < MAX_PATH) {
            std::wstring base(appData, envLen);
            if (!base.empty() && base.back() != L'\\' && base.back() != L'/') base.push_back(L'\\');
            const std::wstring rootDir = base + L"NRFWOpenBetaTrainer";
            const std::wstring candidate = rootDir + L"\\logs";
            if (ensureDir(rootDir) && ensureDir(candidate)) {
                logDir = candidate;
            }
        }
        if (logDir.empty()) {
            const std::wstring exePath = nrfw::fw_detail::GetCurrentExePath();
            const size_t slash = exePath.find_last_of(L"\\/");
            if (slash != std::wstring::npos) {
                const std::wstring candidate = exePath.substr(0, slash) + L"\\logs";
                if (ensureDir(candidate)) {
                    logDir = candidate;
                }
            }
        }
        if (logDir.empty()) {
            const DWORD err = GetLastError();
            SetToast(isEn_
                ? (L"Failed to create diagnostic log folder (Win32 " + std::to_wstring(err) + L")")
                : (L"创建诊断日志目录失败（错误码 " + std::to_wstring(err) + L"）"), false);
            return;
        }

        SYSTEMTIME st{};
        GetLocalTime(&st);
        wchar_t nameBuf[64]{};
        swprintf_s(nameBuf, L"nrfw_diag_%04u%02u%02u_%02u%02u%02u.log",
                   static_cast<unsigned>(st.wYear), static_cast<unsigned>(st.wMonth), static_cast<unsigned>(st.wDay),
                   static_cast<unsigned>(st.wHour), static_cast<unsigned>(st.wMinute), static_cast<unsigned>(st.wSecond));
        const std::wstring fileName(nameBuf);
        const std::wstring fullPath = logDir + L"\\" + fileName;

        HANDLE hFile = CreateFileW(fullPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                   CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hFile == INVALID_HANDLE_VALUE) {
            const DWORD err = GetLastError();
            SetToast(isEn_
                ? (L"Failed to create diagnostic log file (Win32 " + std::to_wstring(err) + L")")
                : (L"创建诊断日志文件失败（错误码 " + std::to_wstring(err) + L"）"), false);
            return;
        }

        auto writeAll = [hFile](const uint8_t* data, size_t size, DWORD& outErr) -> bool {
            size_t offset = 0;
            while (offset < size) {
                const DWORD chunk = static_cast<DWORD>(std::min<size_t>(size - offset, 0x100000u));
                DWORD written = 0;
                if (!WriteFile(hFile, data + offset, chunk, &written, nullptr) || written == 0) {
                    outErr = GetLastError();
                    return false;
                }
                offset += written;
            }
            return true;
        };

        const uint8_t bom[3] = { 0xEF, 0xBB, 0xBF };
        DWORD writeErr = 0;
        const bool ok = writeAll(bom, sizeof(bom), writeErr) &&
                        writeAll(reinterpret_cast<const uint8_t*>(reportUtf8.data()), reportUtf8.size(), writeErr);
        CloseHandle(hFile);

        if (!ok) {
            SetToast(isEn_
                ? (L"Failed to write diagnostic log (Win32 " + std::to_wstring(writeErr) + L")")
                : (L"写入诊断日志失败（错误码 " + std::to_wstring(writeErr) + L"）"), false);
            return;
        }

        CopyTextToClipboard(fullPath);
        moonknightEngine_.AppendDiagnosticLog("UI", "INFO", L"Exported diagnostic log: " + fullPath);
        SetToast(isEn_
            ? (L"Exported log: " + fileName)
            : (L"已导出诊断日志：" + fileName + L"（已定位文件）"), true);
        ShellExecuteW(hwnd_, L"open", L"explorer.exe", (L"/select,\"" + fullPath + L"\"").c_str(),
                      nullptr, SW_SHOWNORMAL);
    }

    void RestartAsAdministrator() {
        if (IsCurrentProcessElevated()) {
            SetToast(T(L"当前已以管理员身份运行", L"Already running as Administrator"), true);
            return;
        }
        const std::wstring exePath = nrfw::fw_detail::GetCurrentExePath();
        if (exePath.empty()) {
            SetToast(T(L"无法获取当前程序路径，请右键手动以管理员身份运行",
                       L"Could not resolve executable path — please right-click and Run as Administrator"), false);
            return;
        }
        const INT_PTR ret = reinterpret_cast<INT_PTR>(
            ShellExecuteW(hwnd_, L"runas", exePath.c_str(), L"", nullptr, SW_SHOWNORMAL));
        if (ret <= 32) {
            SetToast(T(L"已取消管理员提权（或 UAC 启动失败），当前窗口保持运行",
                       L"Admin elevation cancelled or failed — keeping current window open"), false);
            return;
        }
        SetToast(T(L"正在以管理员权限重启，当前窗口将自动关闭...",
                   L"Relaunching as Administrator — this window will close automatically..."), true);
    }

    void OnLanDlgCommand(WPARAM wParam) {
        const int id = LOWORD(wParam);
        const int code = HIWORD(wParam);
        if (id == ID_LAN_COMBO_IP && code == CBN_SELCHANGE) {
            const LRESULT sel = SendMessageW(hLanComboIp_, CB_GETCURSEL, 0, 0);
            if (sel >= 0 && static_cast<size_t>(sel) < lanEndpoints_.size()) {
                const auto& ep = lanEndpoints_[static_cast<size_t>(sel)];
                remoteServer_.SetPreferredIp(ep.ip);
                RefreshLanDialogState(false);
                SetToast(isEn_
                    ? (L"Selected endpoint: " + LanUtf8ToWide(ep.ip) + L" (" + LanUtf8ToWide(ep.kind) + L")")
                    : (L"已切换二维码网卡 IP: " + LanUtf8ToWide(ep.ip)), true);
            }
            return;
        }
        if (code != BN_CLICKED) return;

        switch (id) {
            case ID_LAN_BTN_TOGGLE: {
                if (remoteServer_.IsRunning()) {
                    remoteServer_.Stop();
                    venompoolUpdater_.SetRemoteConfig(false, updaterSnap_.config.remotePort, updaterSnap_.config.remotePin);
                    updaterSnap_ = venompoolUpdater_.GetSnapshot();
                    SetToast(T(L"已停止局域网远程服务", L"LAN Companion server stopped"), true);
                } else {
                    int port = 0;
                    std::string pin;
                    if (!ReadLanDialogInputs(port, pin)) break;
                    if (pin.empty() && updaterSnap_.config.remotePin.empty() && !lanPinInitialized_) {
                        pin = GenerateRandom4DigitPin();
                        lanPinInitialized_ = true;
                        SetWindowTextW(hLanEditPin_, LanUtf8ToWide(pin).c_str());
                    } else {
                        lanPinInitialized_ = true;
                    }
                    if (remoteServer_.Start(static_cast<uint16_t>(port), pin)) {
                        const uint16_t boundPort = remoteServer_.GetPort();
                        venompoolUpdater_.SetRemoteConfig(false, port, pin); // remoteEnabled stays false (always manual start)
                        updaterSnap_ = venompoolUpdater_.GetSnapshot();
                        SetToast(isEn_
                            ? (L"LAN Companion started on port " + std::to_wstring(boundPort))
                            : (L"远程服务已启动，实际端口 " + std::to_wstring(boundPort)), true);
                    } else {
                        SetToast(isEn_
                            ? (L"Failed to bind TCP port " + std::to_wstring(port) + L" (try 0 for auto)")
                            : (L"无法绑定端口 " + std::to_wstring(port) + L"（可填 0 使用自动端口）"), false);
                    }
                }
                SyncLanStatusButton();
                UpdateShortcutsScanState();
                RefreshLanDialogState(false);
                break;
            }
            case ID_LAN_BTN_GEN_PIN: {
                const std::string newPin = GenerateRandom4DigitPin();
                lanPinInitialized_ = true;
                SetWindowTextW(hLanEditPin_, LanUtf8ToWide(newPin).c_str());
                if (remoteServer_.IsRunning()) {
                    remoteServer_.SetPin(newPin);
                    venompoolUpdater_.SetRemoteConfig(false, updaterSnap_.config.remotePort, newPin);
                    updaterSnap_ = venompoolUpdater_.GetSnapshot();
                    RefreshLanDialogState(false);
                }
                SetToast(isEn_
                    ? (L"Generated new PIN: " + LanUtf8ToWide(newPin))
                    : (L"已生成新 PIN 码: " + LanUtf8ToWide(newPin)), true);
                break;
            }
            case ID_LAN_BTN_APPLY: {
                int port = 0;
                std::string pin;
                if (!ReadLanDialogInputs(port, pin)) break;
                lanPinInitialized_ = true;
                const bool wasRunning = remoteServer_.IsRunning();
                const int curPort = static_cast<int>(remoteServer_.GetPort());
                if (wasRunning && port != 0 && port != curPort) {
                    remoteServer_.Stop();
                    if (!remoteServer_.Start(static_cast<uint16_t>(port), pin)) {
                        SetToast(isEn_
                            ? (L"Failed to rebind port " + std::to_wstring(port))
                            : (L"切换端口 " + std::to_wstring(port) + L" 失败（可能被占用）"), false);
                    } else {
                        SetToast(T(L"已保存配置并重启远程服务", L"Saved settings and restarted LAN server"), true);
                    }
                } else if (wasRunning && port == 0 && updaterSnap_.config.remotePort != 0) {
                    remoteServer_.Stop();
                    if (remoteServer_.Start(0, pin)) {
                        SetToast(isEn_
                            ? (L"Switched to auto dynamic port " + std::to_wstring(remoteServer_.GetPort()))
                            : (L"已切换为自动端口 " + std::to_wstring(remoteServer_.GetPort())), true);
                    }
                } else {
                    if (wasRunning) {
                        remoteServer_.SetPin(pin);
                    }
                    SetToast(T(L"已保存远程服务配置", L"Saved LAN Companion settings"), true);
                }
                venompoolUpdater_.SetRemoteConfig(false, port, pin);
                updaterSnap_ = venompoolUpdater_.GetSnapshot();
                SyncLanStatusButton();
                RefreshLanDialogState(false);
                break;
            }
            case ID_LAN_BTN_MDNS_ANNOUNCE: {
                if (remoteServer_.IsRunning()) {
                    remoteServer_.AnnounceMdnsNow();
                    SetToast(T(L"已重新广播 mDNS 服务 (_nrfw-trainer._tcp.local.)",
                               L"Re-announced mDNS (_nrfw-trainer._tcp.local.)"), true);
                }
                break;
            }
            case ID_LAN_BTN_FW_ALLOW: {
                std::wstring msg;
                const bool ok = nrfw::RequestAllowTrainerFirewall(hLanDlg_, &msg);
                fwStatus_ = nrfw::QueryTrainerFirewallStatus();
                UpdateLanDialogLabels();
                InvalidateRect(hLanDlg_, nullptr, FALSE);
                SetToast(msg.empty()
                    ? (ok ? T(L"已放行 Windows 防火墙 (TCP + mDNS)", L"Allowed Windows Firewall (TCP + mDNS)")
                          : T(L"未完成防火墙放行（可能取消了 UAC）", L"Firewall allow cancelled or failed"))
                    : msg, ok);
                break;
            }
            case ID_LAN_BTN_FW_REMOVE: {
                std::wstring msg;
                const bool ok = nrfw::RequestRemoveTrainerFirewall(hLanDlg_, &msg);
                fwStatus_ = nrfw::QueryTrainerFirewallStatus();
                UpdateLanDialogLabels();
                InvalidateRect(hLanDlg_, nullptr, FALSE);
                SetToast(msg.empty()
                    ? (ok ? T(L"已移除防火墙放行规则", L"Removed Windows Firewall rules")
                          : T(L"移除防火墙规则失败", L"Failed to remove firewall rules"))
                    : msg, ok);
                break;
            }
            case ID_LAN_BTN_COPY_URL: {
                if (!remoteServer_.IsRunning()) {
                    SetToast(T(L"请先启动远程服务", L"Start the server first"), false);
                    break;
                }
                const std::wstring urlW = LanUtf8ToWide(remoteServer_.GetConnectUrl());
                CopyTextToClipboard(urlW);
                SetToast(T(L"已复制连接链接到剪贴板", L"Copied connection URL to clipboard"), true);
                break;
            }
            case ID_LAN_BTN_OPEN_BROWSER: {
                if (!remoteServer_.IsRunning()) {
                    SetToast(T(L"请先启动远程服务", L"Start the server first"), false);
                    break;
                }
                const std::wstring urlW = LanUtf8ToWide(remoteServer_.GetConnectUrl());
                if (urlW.rfind(L"http://", 0) == 0) {
                    ShellExecuteW(hLanDlg_, L"open", urlW.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                }
                break;
            }
            default: break;
        }
    }

    void PaintLanDialog(HDC targetHdc, RECT cr) {
        const int dlgW = cr.right - cr.left;
        const int dlgH = cr.bottom - cr.top;
        if (dlgW <= 0 || dlgH <= 0) return;

        HDC memDc = CreateCompatibleDC(targetHdc);
        HBITMAP memBmp = memDc ? CreateCompatibleBitmap(targetHdc, dlgW, dlgH) : nullptr;
        HGDIOBJ oldBmp = (memDc && memBmp) ? SelectObject(memDc, memBmp) : nullptr;
        HDC hdc = (memDc && memBmp) ? memDc : targetHdc;

        FillSolidRect(hdc, cr, kBgWindow);
        if (moonknightAssets_.IsLoaded()) {
            moonknightAssets_.DrawSpriteCover(hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::CanvasWashMist), cr, 115, true);
            moonknightAssets_.DrawSpriteCover(hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::CanvasWashUmber), cr, 34, true);
        }

        const int M = S(14);
        const int pad = S(12);
        const int innerL = M + pad;
        const int innerR = dlgW - M - pad;

        const bool running = remoteServer_.IsRunning();
        const bool mdnsOn = remoteServer_.IsMdnsRunning();
        const int clients = remoteServer_.GetActiveClientCount();

        // Top status panel (borderless tonal surface + official LAN globe icon)
        RECT statusCard = { M, M, dlgW - M, M + S(50) };
        DrawPainterlySurface(hdc, statusCard, S(9), kBgCard, true, 22);
        if (running) {
            FillSolidRect(hdc, { statusCard.left + S(1), statusCard.top + S(8), statusCard.left + S(4), statusCard.bottom - S(8) }, kStatusConnected);
        }
        const int scy = (statusCard.top + statusCard.bottom) / 2;
        int titleX = innerL + S(20);
        if (moonknightAssets_.IsLoaded()) {
            const int gSz = S(26);
            RECT gRc = { innerL, scy - gSz / 2, innerL + gSz, scy - gSz / 2 + gSz };
            DrawCircle(hdc, (gRc.left + gRc.right) / 2, (gRc.top + gRc.bottom) / 2,
                       gSz / 2 + S(2), running ? RGB(0x1E, 0x2A, 0x20) : RGB(0x27, 0x23, 0x1E));
            DrawUiSprite(hdc, running ? nrfw::UiSprite::IconLanOnline : nrfw::UiSprite::IconLanOffline,
                         gRc, 255, true);
            titleX = gRc.right + S(12);
        } else {
            DrawCircle(hdc, innerL + S(6), scy, S(5), running ? kStatusConnected : RGB(0x6E, 0x67, 0x5E));
        }

        std::wstring stTitle = running
            ? (isEn_ ? (L"Running · Port " + std::to_wstring(remoteServer_.GetPort()))
                     : (L"服务运行中 · 实际端口 " + std::to_wstring(remoteServer_.GetPort())))
            : T(L"服务已停止（默认关闭，需手动开启）", L"Server Stopped (OFF by default)");
        DrawTextStyled(hdc, stTitle.c_str(), { titleX, statusCard.top + S(6), innerR - S(114), scy + S(1) },
                       venompoolFonts_.bodyBold, running ? kTextPrimary : kTextSecondary,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        std::wstring mdnsTxt = running
            ? (mdnsOn ? T(L"mDNS: _nrfw-trainer._tcp.local. (正常)", L"mDNS: _nrfw-trainer._tcp.local. (OK)")
                      : T(L"mDNS 广播不可用，请扫码或输 IP 连接", L"mDNS unavailable — use QR or IP"))
            : T(L"支持动态端口、mDNS 零配置发现、LAN/VPN 自动回退", L"Dynamic port · mDNS discovery · LAN/VPN failover");
        std::wstring stSub = isEn_
            ? (L"Clients: " + std::to_wstring(clients) + L" · " + mdnsTxt)
            : (L"连接数: " + std::to_wstring(clients) + L" · " + mdnsTxt);
        DrawTextStyled(hdc, stSub.c_str(), { titleX, scy + S(1), innerR - S(114), statusCard.bottom - S(6) },
                       venompoolFonts_.small, (running && !mdnsOn) ? kStatusWaiting : kTextMuted,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        // Left QR Card
        const int bodyTop = M + S(56) + S(10);
        const int qrSize = S(212);
        RECT qrCard = { M, bodyTop, M + qrSize, bodyTop + qrSize };
        if (running && !lanQrMatrix_.empty()) {
            DrawRoundRect(hdc, qrCard, S(9), RGB(0xFA, 0xF8, 0xF4), CLR_INVALID, 0);
            const int quiet = 4;
            const int totalMods = lanQrMatrix_.size + quiet * 2;
            const int innerBox = qrSize - S(12);
            const int modPx = std::max(1, innerBox / totalMods);
            const int drawnSize = totalMods * modPx;
            const int ox = qrCard.left + (qrSize - drawnSize) / 2;
            const int oy = qrCard.top + (qrSize - drawnSize) / 2;
            for (int y = 0; y < lanQrMatrix_.size; ++y) {
                for (int x = 0; x < lanQrMatrix_.size; ++x) {
                    if (lanQrMatrix_.get(x, y)) {
                        RECT mr = {
                            ox + (x + quiet) * modPx,
                            oy + (y + quiet) * modPx,
                            ox + (x + quiet + 1) * modPx,
                            oy + (y + quiet + 1) * modPx
                        };
                        FillSolidRect(hdc, mr, RGB(0x10, 0x0E, 0x0C));
                    }
                }
            }
        } else {
            DrawPainterlySurface(hdc, qrCard, S(9), kBgCard, true, 22);
            if (moonknightAssets_.IsLoaded()) {
                // Keep 40x40 IconWhisperSwirl near 1:1 native pixel resolution so it stays razor-sharp at high DPI
                const int icSz = std::min(S(24), 48);
                const int icCx = (qrCard.left + qrCard.right) / 2;
                const int icCy = qrCard.top + S(74);
                DrawCircle(hdc, icCx, icCy, icSz / 2 + S(6), RGB(0x20, 0x1D, 0x19));
                RECT icRc = { icCx - icSz / 2, icCy - icSz / 2, icCx + icSz / 2, icCy + icSz / 2 };
                DrawUiSprite(hdc, nrfw::UiSprite::IconWhisperSwirl, icRc, 190, true);
            }
            RECT qrTxtRc = { qrCard.left + S(12), qrCard.top + S(112), qrCard.right - S(12), qrCard.bottom - S(16) };
            DrawTextStyled(hdc, T(L"点击右上角「启动服务」\n生成 LAN/VPN 扫码二维码", L"Click Start Server\nto generate LAN/VPN QR"),
                           qrTxtRc, venompoolFonts_.small, kTextMuted,
                           DT_CENTER | DT_TOP | DT_WORDBREAK);
        }

        // Right settings & Adapter selector card (borderless tonal panel + painterly divider)
        const int rightCardX = qrCard.right + S(12);
        RECT cfgCard = { rightCardX, bodyTop, dlgW - M, bodyTop + qrSize };
        DrawPainterlySurface(hdc, cfgCard, S(9), kBgCard, true, 22);

        const int rx = rightCardX + pad;
        const int rw = innerR - rx;
        DrawTextStyled(hdc, T(L"连接设置", L"Connection Settings"), { rx, bodyTop + S(4), rx + rw, bodyTop + S(20) },
                       venompoolFonts_.smallBold, kTextSection, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        DrawTextStyled(hdc, T(L"端口:", L"Port:"), { rx, bodyTop + S(24), rx + S(52), bodyTop + S(50) },
                       venompoolFonts_.small, kTextSecondary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        DrawInputWell(hdc, { rx + S(56), bodyTop + S(24), rx + S(140), bodyTop + S(50) }, S(4), GetFocus() == hLanEditPort_, true);
        DrawTextStyled(hdc, T(L"0=自动端口", L"0=Auto port"), { rx + S(148), bodyTop + S(24), rx + rw, bodyTop + S(50) },
                       venompoolFonts_.small, kTextMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        DrawTextStyled(hdc, T(L"PIN 码:", L"PIN:"), { rx, bodyTop + S(56), rx + S(52), bodyTop + S(82) },
                       venompoolFonts_.small, kTextSecondary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        DrawInputWell(hdc, { rx + S(56), bodyTop + S(56), rx + S(140), bodyTop + S(82) }, S(4), GetFocus() == hLanEditPin_, true);

        DrawPainterlyDivider(hdc, { rx, bodyTop + S(118), rx + rw, bodyTop + S(123) }, 120);
        DrawTextStyled(hdc, T(L"二维码网卡 / IP 选择 (LAN + VPN):", L"QR Adapter / IP (LAN + VPN):"),
                       { rx, bodyTop + S(125), rx + rw, bodyTop + S(141) },
                       venompoolFonts_.smallBold, kTextSecondary, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        // Windows Firewall Card (borderless tonal panel + soft left status accent)
        const int fwTop = bodyTop + qrSize + S(10);
        const int fwH = S(46);
        RECT fwCard = { M, fwTop, dlgW - M, fwTop + fwH };
        const bool fwOk = fwStatus_.tcpRuleAllowed && fwStatus_.mdnsRuleAllowed;
        DrawPainterlySurface(hdc, fwCard, S(9), kBgCard, true, 20);
        FillSolidRect(hdc, { fwCard.left + S(1), fwCard.top + S(8), fwCard.left + S(4), fwCard.bottom - S(8) },
                      fwOk ? kStatusConnected : kStatusWaiting);
        const int fcy = fwTop + fwH / 2;
        DrawCircle(hdc, innerL + S(6), fcy, S(4), fwOk ? kStatusConnected : kStatusWaiting);
        const wchar_t* fwTitle = fwOk
            ? T(L"防火墙：已放行 (TCP + mDNS)", L"Firewall: Allowed (TCP + mDNS)")
            : T(L"防火墙：未放行", L"Firewall: Not Allowed");
        const wchar_t* fwSub = fwOk
            ? T(L"当前程序已允许局域网/VPN 及 mDNS 入站", L"Inbound TCP & mDNS rules active for this exe")
            : T(L"建议放行以支持局域网 / Tailscale / VPN 访问", L"Allow inbound access for LAN / VPN devices");
        const int fwBtnAreaW = S(148) + S(6) + S(94) + S(10);
        DrawTextStyled(hdc, fwTitle, { innerL + S(16), fwTop + S(6), innerR - fwBtnAreaW, fcy },
                       venompoolFonts_.smallBold, fwOk ? kStatusConnected : kStatusWaiting,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        DrawTextStyled(hdc, fwSub, { innerL + S(16), fcy, innerR - fwBtnAreaW, fwTop + fwH - S(6) },
                       venompoolFonts_.small, kTextMuted,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        // URL recessed well
        const int urlY = fwTop + fwH + S(10);
        const int btnCopyW = S(78);
        const int btnOpenW = S(84);
        const int urlEditW = (innerR - innerL) - btnCopyW - btnOpenW - S(12);
        DrawInputWell(hdc, { innerL, urlY, innerL + urlEditW, urlY + S(28) }, S(5), GetFocus() == hLanEditUrl_, true);

        // Tip + Attribution footer
        DrawTextStyled(hdc,
                       T(L"二维码内已包含备用 LAN/VPN IP；手机端 App 会并行探测并自动连接最快线路。",
                         L"QR URL includes alternate LAN/VPN IPs; Android App probes all endpoints in parallel."),
                       { innerL, urlY + S(36), innerR, urlY + S(68) },
                       venompoolFonts_.small, kTextSecondary, DT_LEFT | DT_WORDBREAK);

        DrawPainterlyDivider(hdc, { innerL, cr.bottom - S(30), innerR, cr.bottom - S(26) }, 95);
        DrawTextStyled(hdc,
                       T(L"MoonKnight (Venompool888) · 免费开源工具，严禁倒卖",
                         L"MoonKnight (Venompool888) · 100% Freeware / Not For Sale"),
                       { innerL, cr.bottom - S(24), innerR, cr.bottom - S(6) },
                       venompoolFonts_.small, kVenompoolStampGold, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        if (memDc && memBmp) {
            BitBlt(targetHdc, 0, 0, dlgW, dlgH, memDc, 0, 0, SRCCOPY);
            SelectObject(memDc, oldBmp);
            DeleteObject(memBmp);
            DeleteDC(memDc);
        } else {
            if (memBmp) DeleteObject(memBmp);
            if (memDc) DeleteDC(memDc);
        }
    }

    LRESULT LanDlgWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        switch (msg) {
            case WM_COMMAND:
                OnLanDlgCommand(wParam);
                return 0;
            case WM_MEASUREITEM: {
                auto* mis = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
                if (mis && mis->CtlID == ID_LAN_COMBO_IP) {
                    mis->itemHeight = static_cast<UINT>(S(22));
                    return TRUE;
                }
                return DefWindowProcW(hwnd, msg, wParam, lParam);
            }
            case WM_DRAWITEM:
                OnDrawItem(reinterpret_cast<const DRAWITEMSTRUCT*>(lParam));
                return TRUE;
            case WM_CTLCOLORSTATIC:
            case WM_CTLCOLOREDIT:
            case WM_CTLCOLORLISTBOX: {
                HDC hdc = reinterpret_cast<HDC>(wParam);
                SetTextColor(hdc, kTextPrimary);
                SetBkColor(hdc, kBgInput);
                return reinterpret_cast<LRESULT>(brushes_.bgInput);
            }
            case WM_ERASEBKGND:
                return 1;
            case WM_PAINT: {
                PAINTSTRUCT ps{};
                HDC hdc = BeginPaint(hwnd, &ps);
                RECT cr{};
                GetClientRect(hwnd, &cr);
                PaintLanDialog(hdc, cr);
                EndPaint(hwnd, &ps);
                return 0;
            }
            case WM_CLOSE:
                DestroyWindow(hwnd);
                return 0;
            case WM_DESTROY:
                hLanDlg_ = nullptr;
                hLanBtnToggle_ = nullptr;
                hLanEditPort_ = nullptr;
                hLanEditPin_ = nullptr;
                hLanBtnGenPin_ = nullptr;
                hLanBtnApply_ = nullptr;
                hLanComboIp_ = nullptr;
                hLanBtnMdns_ = nullptr;
                hLanBtnFwAllow_ = nullptr;
                hLanBtnFwRemove_ = nullptr;
                hLanEditUrl_ = nullptr;
                hLanBtnCopyUrl_ = nullptr;
                hLanBtnOpenBrowser_ = nullptr;
                return 0;
            default:
                return DefWindowProcW(hwnd, msg, wParam, lParam);
        }
    }

    LRESULT WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        const UINT quitElevMsg = GetQuitForElevationMsg();
        if (quitElevMsg != 0 && msg == quitElevMsg) {
            DestroyWindow(hwnd);
            return 0;
        }

        const UINT actMsg = GetActivateExistingMsg();
        if (actMsg != 0 && msg == actMsg) {
            if (IsIconic(hwnd)) {
                ShowWindow(hwnd, SW_RESTORE);
            } else if (!IsWindowVisible(hwnd)) {
                ShowWindow(hwnd, SW_SHOW);
            }
            // Raise cleanly above normal windows even if foreground lock is active
            SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
            if (!alwaysOnTop_) {
                SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
            }
            BringWindowToTop(hwnd);
            SetForegroundWindow(hwnd);
            FlashWindow(hwnd, FALSE);
            SetToast(T(L"修改器已在运行中，已自动切换到当前窗口（禁止重复启动）",
                       L"Trainer is already running — switched to existing window"), true);
            return 0;
        }

        switch (msg) {
            case WM_CREATE:
                OnCreate();
                return 0;

            case WM_SIZE: {
                HideQuantityPopover();
                const bool isMinimized = (wParam == SIZE_MINIMIZED);
                const bool wantScan = UpdateShortcutsScanState();
                UpdatePacerState(NowQpcSeconds());
                if (isMinimized) {
                    return 0;
                }
                if (wantScan) {
                    moonknightEngine_.RequestRefreshShortcuts();
                }
                LayoutControls();
                NotifyUiInteraction(0.4);
                return 0;
            }

            case WM_DISPLAYCHANGE: {
                RefreshDisplayRefreshRate(true);
                NotifyUiInteraction(0.4);
                return 0;
            }

            case WM_WINDOWPOSCHANGED: {
                LRESULT res = DefWindowProcW(hwnd, msg, wParam, lParam);
                if (hwnd && !IsIconic(hwnd)) {
                    HMONITOR curMon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
                    if (curMon != lastMonitor_) {
                        RefreshDisplayRefreshRate(true);
                    }
                }
                return res;
            }

            case kMsgRenderFrame:
                OnRenderFrame();
                framePacer_.AckFrame();
                return 0;

            case kMsgWakeAnim:
                NotifyUiInteraction(0.5);
                return 0;

            case kMsgRemoteLangChanged: {
                const bool reqEn = (wParam != 0);
                if (reqEn != isEn_) {
                    ApplyLanguage(reqEn, true);
                    SetToast(isEn_ ? L"Switched UI language to English (from LAN Companion)"
                                   : L"已从手机/网页伴侣切换为简体中文", true);
                }
                return 0;
            }

            case WM_GETMINMAXINFO: {
                auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
                const UINT curRawDpi = hwnd ? GetWindowDpiSafe(hwnd) : rawDpi_;
                DWORD style = hwnd ? static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_STYLE))
                                   : (WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN);
                if (style == 0) style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
                DWORD exStyle = hwnd ? static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_EXSTYLE)) : 0;
                MONITORINFO mi{};
                mi.cbSize = sizeof(mi);
                HMONITOR hMon = hwnd ? MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST) : nullptr;
                UINT effDpi = curRawDpi;
                int maxW = 0, maxH = 0;
                if (hMon && GetMonitorInfoW(hMon, &mi)) {
                    effDpi = ClampEffectiveDpiForWorkArea(curRawDpi, mi.rcWork, style, exStyle);
                    maxW = std::max(400, static_cast<int>(mi.rcWork.right - mi.rcWork.left) - 16);
                    maxH = std::max(300, static_cast<int>(mi.rcWork.bottom - mi.rcWork.top) - 16);
                }
                RECT minAdj = { 0, 0, Scale(kMinClientW, effDpi), Scale(kMinClientH, effDpi) };
                AdjustWindowRectForDpiSafe(&minAdj, style, FALSE, exStyle, curRawDpi);
                int minX = minAdj.right - minAdj.left;
                int minY = minAdj.bottom - minAdj.top;
                if (maxW > 0) minX = std::min(minX, std::max(320, maxW - 24));
                if (maxH > 0) minY = std::min(minY, std::max(240, maxH - 24));
                mmi->ptMinTrackSize.x = minX;
                mmi->ptMinTrackSize.y = minY;
                return 0;
            }

            case WM_DPICHANGED: {
                rawDpi_ = HIWORD(wParam);
                const auto* suggested = reinterpret_cast<const RECT*>(lParam);
                DWORD style = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_STYLE));
                DWORD exStyle = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_EXSTYLE));
                MONITORINFO mi{};
                mi.cbSize = sizeof(mi);
                HMONITOR hMon = suggested ? MonitorFromRect(suggested, MONITOR_DEFAULTTONEAREST)
                                          : MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
                if (hMon && GetMonitorInfoW(hMon, &mi)) {
                    dpi_ = ClampEffectiveDpiForWorkArea(rawDpi_, mi.rcWork, style, exStyle);
                } else {
                    dpi_ = rawDpi_;
                }
                venompoolFonts_.CreateForDpi(dpi_);
                ApplyFontsToControls();
                HideQuantityPopover();
                DestroyCachedBuffers();
                if (suggested) {
                    int sw = suggested->right - suggested->left;
                    int sh = suggested->bottom - suggested->top;
                    if (mi.rcWork.right > mi.rcWork.left && mi.rcWork.bottom > mi.rcWork.top) {
                        sw = std::min(sw, static_cast<int>(mi.rcWork.right - mi.rcWork.left) - 16);
                        sh = std::min(sh, static_cast<int>(mi.rcWork.bottom - mi.rcWork.top) - 16);
                    }
                    SetWindowPos(hwnd, nullptr, suggested->left, suggested->top, sw, sh,
                                 SWP_NOZORDER | SWP_NOACTIVATE);
                }
                LayoutControls();
                RefreshDisplayRefreshRate(true);
                NotifyUiInteraction(0.5);
                return 0;
            }

            case WM_TIMER:
                if (wParam == kSelfUpdateExitTimerId) {
                    KillTimer(hwnd_, kSelfUpdateExitTimerId);
                    PostMessageW(hwnd_, WM_CLOSE, 0, 0);
                    return 0;
                }
                if (wParam == kRefreshTimerId) {
                    // Lightweight watchdog (active during modal move/size loops or if pacer is inactive)
                    if (!framePacer_.IsRunning()) {
                        PollAllSnapshots(true);
                    } else if (hwnd_ && !IsIconic(hwnd_)) {
                        const double nowSec = NowQpcSeconds();
                        if (nowSec - lastFrameQpcSec_ >= 0.22) {
                            OnRenderFrame();
                        }
                    }
                }
                return 0;

            case WM_HOTKEY:
                OnHotKey(wParam);
                return 0;

            case WM_COMMAND:
                OnCommand(wParam);
                return 0;

            case WM_CTLCOLORSTATIC: {
                HDC hdc = reinterpret_cast<HDC>(wParam);
                SetTextColor(hdc, kTextMuted);
                SetBkColor(hdc, kBgInput);
                return reinterpret_cast<LRESULT>(brushes_.bgInput);
            }

            case WM_CTLCOLOREDIT:
            case WM_CTLCOLORLISTBOX: {
                HDC hdc = reinterpret_cast<HDC>(wParam);
                SetTextColor(hdc, kTextPrimary);
                SetBkColor(hdc, kBgInput);
                return reinterpret_cast<LRESULT>(brushes_.bgInput);
            }

            case WM_MEASUREITEM: {
                auto* mis = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
                if (mis) {
                    switch (mis->CtlID) {
                        case ID_LIST_CATALOG_ITEMS:   mis->itemHeight = static_cast<UINT>(S(50)); return TRUE;
                        case ID_LIST_CUR_AFFIXES:
                        case ID_LIST_CATALOG_AFFIXES: mis->itemHeight = static_cast<UINT>(S(24)); return TRUE;
                        case ID_LIST_SHORTCUTS:       mis->itemHeight = static_cast<UINT>(S(42)); return TRUE;
                        case ID_COMBO_ITEM_RARITY:
                        case ID_COMBO_POT_SOCKETS:
                        case ID_COMBO_FUSION_LINKS:
                        case ID_COMBO_GIVE_RARITY:
                        case ID_COMBO_CATALOG_CAT:
                        case ID_COMBO_AFFIX_TYPE:
                        case ID_COMBO_SC_TYPE:
                        case ID_COMBO_SC_RADIUS:
                        case ID_COMBO_PRESETS:
                        case ID_COMBO_LOADOUTS:       mis->itemHeight = static_cast<UINT>(S(22)); return TRUE;
                        default: break;
                    }
                }
                return DefWindowProcW(hwnd, msg, wParam, lParam);
            }

            case WM_DRAWITEM:
                OnDrawItem(reinterpret_cast<const DRAWITEMSTRUCT*>(lParam));
                return TRUE;

            case WM_ERASEBKGND:
                return 1;

            case WM_SETCURSOR: {
                if (LOWORD(lParam) == HTCLIENT) {
                    POINT pt{};
                    if (GetCursorPos(&pt) && ScreenToClient(hwnd, &pt) &&
                        (PtInRect(&layout_.statusPill, pt) ||
                         (IsWorldShortcutsActive() && radarWidget_.IsPointerInteractive()))) {
                        SetCursor(LoadCursorW(nullptr, IDC_HAND));
                        return TRUE;
                    }
                }
                return DefWindowProcW(hwnd, msg, wParam, lParam);
            }

            case WM_MOUSEMOVE: {
                const int mx = GET_X_LPARAM(lParam);
                const int my = GET_Y_LPARAM(lParam);
                TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
                TrackMouseEvent(&tme);
                const bool overStatusPill = PtInRect(&layout_.statusPill, { mx, my }) != FALSE;
                if (overStatusPill != statusPillHovered_) {
                    statusPillHovered_ = overStatusPill;
                    InvalidateRect(hwnd_, &layout_.statusPill, FALSE);
                }
                if (activeTab_ == ActiveTab::Core && coreSubTab_ != CoreSubTab::Loadouts) {
                    if (rateDragIdx_ >= 0 && coreSubTab_ == CoreSubTab::Rates) {
                        ratePreviewVal_ = RateValFromClientX(rateDragIdx_, mx);
                        SetRateEditValue(rateDragIdx_, ratePreviewVal_);
                        const ULONGLONG now = GetTickCount64();
                        if (now - lastRateDragCommitMs_ >= 60) {
                            lastRateDragCommitMs_ = now;
                            CommitRateMultiplier(rateDragIdx_, ratePreviewVal_, false);
                        }
                        InvalidateRect(hwnd_, &layout_.rateRows_[static_cast<size_t>(rateDragIdx_)].cardRc, FALSE);
                        NotifyUiInteraction(0.4);
                        return 0;
                    }
                    if (parryDragging_) {
                        parryPreviewMult_ = ParryMultFromClientX(mx);
                        if (hEditParryMult_) {
                            SetWindowTextW(hEditParryMult_, FormatParryMultText(parryPreviewMult_).c_str());
                        }
                        const ULONGLONG now = GetTickCount64();
                        if (now - lastParryDragCommitMs_ >= 45) {
                            lastParryDragCommitMs_ = now;
                            CommitParryMultiplier(parryPreviewMult_, false);
                        }
                        InvalidateRect(hwnd_, &layout_.parryRowRc, FALSE);
                        NotifyUiInteraction(0.4);
                        return 0;
                    }
                    if (coreSubTab_ == CoreSubTab::Rates) {
                        int nextHoverSl = -1;
                        int nextChipRow = -1, nextChipIdx = -1;
                        for (int ri = 0; ri < 3; ++ri) {
                            const auto& rr = layout_.rateRows_[static_cast<size_t>(ri)];
                            if (PtInRect(&rr.sliderRc, { mx, my })) {
                                nextHoverSl = ri;
                                break;
                            }
                            for (int ci = 0; ci < 5; ++ci) {
                                if (PtInRect(&rr.chipRcs[static_cast<size_t>(ci)], { mx, my })) {
                                    nextChipRow = ri;
                                    nextChipIdx = ci;
                                    break;
                                }
                            }
                            if (nextChipRow >= 0) break;
                        }
                        if (nextHoverSl != rateHoverSlider_ || nextChipRow != rateHoverChipRow_ || nextChipIdx != rateHoverChipIdx_) {
                            rateHoverSlider_ = nextHoverSl;
                            rateHoverChipRow_ = nextChipRow;
                            rateHoverChipIdx_ = nextChipIdx;
                            InvalidateRect(hwnd_, &layout_.togglesCard, FALSE);
                        }
                    }
                    const bool overSlider = PtInRect(&layout_.parrySliderRc, { mx, my }) != FALSE;
                    if (overSlider != parryHovered_) {
                        parryHovered_ = overSlider;
                        InvalidateRect(hwnd_, &layout_.parryRowRc, FALSE);
                    }
                }
                if (IsWorldFinleyActive()) {
                    if (finleyWorldView_.OnMouseMove(mx, my, snapshot_, isEn_)) {
                        InvalidateRect(hwnd_, &finleyWorldView_.GetPointerUpdateRect(), FALSE);
                        NotifyUiInteraction(0.5);
                    }
                } else if (IsWorldShortcutsActive()) {
                    RECT leftBodyRc{}, rightRc{}, stripRc{};
                    finleyWorldView_.GetMainRegionRects(dpi_, S(40), leftBodyRc, rightRc, stripRc);
                    if (PtInRect(&stripRc, { mx, my }) || finleyWorldView_.IsDragging()) {
                        if (finleyWorldView_.OnMouseMove(mx, my, snapshot_, isEn_)) {
                            InvalidateRect(hwnd_, &stripRc, FALSE);
                            NotifyUiInteraction(0.5);
                        }
                    } else if (radarWidget_.OnMouseMove(mx, my)) {
                        InvalidateRect(hwnd_, &layout_.radarCardRc, FALSE);
                        NotifyUiInteraction(0.4);
                    }
                } else if (activeTab_ == ActiveTab::Items) {
                    int newHover = -1;
                    for (int pi = 0; pi < kCatalogCatPillCount; ++pi) {
                        if (PtInRect(&layout_.catalogPillRects_[static_cast<size_t>(pi)], { mx, my })) {
                            newHover = pi;
                            break;
                        }
                    }
                    if (newHover != catalogHoverPill_) {
                        const int prev = catalogHoverPill_;
                        catalogHoverPill_ = newHover;
                        if (prev >= 0) InvalidateRect(hwnd_, &layout_.catalogPillRects_[static_cast<size_t>(prev)], FALSE);
                        if (newHover >= 0) InvalidateRect(hwnd_, &layout_.catalogPillRects_[static_cast<size_t>(newHover)], FALSE);
                    }
                }
                return 0;
            }

            case WM_MOUSELEAVE: {
                if (statusPillHovered_) {
                    statusPillHovered_ = false;
                    InvalidateRect(hwnd_, &layout_.statusPill, FALSE);
                }
                if (activeTab_ == ActiveTab::Core && (parryHovered_ || rateHoverSlider_ >= 0 || rateHoverChipRow_ >= 0)) {
                    parryHovered_ = false;
                    rateHoverSlider_ = -1;
                    rateHoverChipRow_ = -1;
                    rateHoverChipIdx_ = -1;
                    InvalidateRect(hwnd_, &layout_.togglesCard, FALSE);
                }
                if (IsWorldFinleyActive() && finleyWorldView_.OnMouseLeave()) {
                    InvalidateRect(hwnd_, &layout_.finleyAreaRc, FALSE);
                } else if (IsWorldShortcutsActive()) {
                    finleyWorldView_.OnMouseLeave();
                    radarWidget_.ClearHover();
                    InvalidateRect(hwnd_, &layout_.finleyAreaRc, FALSE);
                } else if (activeTab_ == ActiveTab::Items && catalogHoverPill_ != -1) {
                    const int prev = catalogHoverPill_;
                    catalogHoverPill_ = -1;
                    InvalidateRect(hwnd_, &layout_.catalogPillRects_[static_cast<size_t>(prev)], FALSE);
                }
                return 0;
            }

            case WM_MOUSEWHEEL: {
                if (activeTab_ == ActiveTab::Forge) {
                    forge_.Wheel(wParam, lParam);
                    return 0;
                }
                if (IsWorldFinleyActive()) {
                    POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
                    ScreenToClient(hwnd, &pt);
                    if (finleyWorldView_.OnMouseWheel(pt.x, pt.y, GET_WHEEL_DELTA_WPARAM(wParam))) {
                        NotifyUiInteraction(0.7);
                        return 0;
                    }
                }
                return DefWindowProcW(hwnd, msg, wParam, lParam);
            }

            case WM_LBUTTONDOWN: {
                if (popoverVisible_) HideQuantityPopover();
                const int mx = GET_X_LPARAM(lParam);
                const int my = GET_Y_LPARAM(lParam);
                if (PtInRect(&layout_.statusPill, { mx, my })) {
                    ShowAccessModeMenu();
                    return 0;
                }
                if (activeTab_ == ActiveTab::Core && coreSubTab_ == CoreSubTab::Rates) {
                    for (int ri = 0; ri < 3; ++ri) {
                        const auto& rr = layout_.rateRows_[static_cast<size_t>(ri)];
                        if (PtInRect(&rr.sliderRc, { mx, my })) {
                            if (!IsRateRowAvailable(ri)) {
                                CommitRateMultiplier(ri, GetLiveRateValue(ri), true);
                                return 0;
                            }
                            rateDragIdx_ = ri;
                            SetCapture(hwnd);
                            ratePreviewVal_ = RateValFromClientX(ri, mx);
                            lastRateDragCommitMs_ = GetTickCount64();
                            CommitRateMultiplier(ri, ratePreviewVal_, false);
                            InvalidateRect(hwnd_, &rr.cardRc, FALSE);
                            NotifyUiInteraction(0.5);
                            return 0;
                        }
                        for (int ci = 0; ci < 5; ++ci) {
                            if (PtInRect(&rr.chipRcs[static_cast<size_t>(ci)], { mx, my })) {
                                CommitRateMultiplier(ri, static_cast<float>(kRatePresets[static_cast<size_t>(ci)]), true);
                                InvalidateRect(hwnd_, &rr.cardRc, FALSE);
                                return 0;
                            }
                        }
                    }
                }
                if (activeTab_ == ActiveTab::Core && coreSubTab_ != CoreSubTab::Loadouts &&
                    PtInRect(&layout_.parrySliderRc, { mx, my })) {
                    if (!snapshot_.realmWriteAllowed || !snapshot_.qol.parryWindowAvailable) {
                        SetToast(T(L"弹反窗口调节仅限单人王国且需进入世界",
                                   L"Parry window adjustment requires a solo realm in-world"), false);
                        return 0;
                    }
                    parryDragging_ = true;
                    SetCapture(hwnd);
                    parryPreviewMult_ = ParryMultFromClientX(mx);
                    lastParryDragCommitMs_ = GetTickCount64();
                    CommitParryMultiplier(parryPreviewMult_, false);
                    InvalidateRect(hwnd_, &layout_.parryRowRc, FALSE);
                    NotifyUiInteraction(0.5);
                    return 0;
                }
                if (IsWorldFinleyActive()) {
                    auto ev = finleyWorldView_.OnLButtonDown(mx, my, snapshot_, isEn_);
                    if (finleyWorldView_.IsDragging()) SetCapture(hwnd);
                    HandleFinleyAction(ev);
                    InvalidateRect(hwnd_, &layout_.finleyAreaRc, FALSE);
                    NotifyUiInteraction(0.7);
                    return 0;
                }
                if (IsWorldShortcutsActive()) {
                    RECT leftBodyRc{}, rightRc{}, stripRc{};
                    finleyWorldView_.GetMainRegionRects(dpi_, S(40), leftBodyRc, rightRc, stripRc);
                    if (PtInRect(&stripRc, { mx, my })) {
                        auto ev = finleyWorldView_.OnLButtonDown(mx, my, snapshot_, isEn_);
                        if (finleyWorldView_.IsDragging()) SetCapture(hwnd);
                        HandleFinleyAction(ev);
                        InvalidateRect(hwnd_, &stripRc, FALSE);
                        NotifyUiInteraction(0.6);
                        return 0;
                    }
                    if (radarWidget_.OnMapToggle(mx, my)) {
                        InvalidateRect(hwnd_, &layout_.radarCardRc, FALSE);
                        NotifyUiInteraction(0.4);
                        return 0;
                    }
                    int popRow = -1;
                    const auto popAct = radarWidget_.OnPopoverActionClick(mx, my, snapshot_, filteredShortcuts_, popRow);
                    if (popAct != RadarWidget::PopoverClickResult::None && popRow >= 0 && hListShortcuts_) {
                        SendMessageW(hListShortcuts_, LB_SETCURSEL, popRow, 0);
                        RememberShortcutSelection();
                        SyncShortcutButtons();
                        if (const auto* sc = GetSelectedShortcut()) {
                            TriggerShortcutEntry(*sc, popAct == RadarWidget::PopoverClickResult::Close
                                                          ? nrfw::ShortcutAction::Close
                                                          : nrfw::ShortcutAction::Open);
                        }
                        InvalidateRect(hListShortcuts_, nullptr, FALSE);
                        InvalidateRect(hwnd_, &layout_.radarCardRc, FALSE);
                        return 0;
                    }
                    const int row = radarWidget_.OnClick(mx, my, snapshot_, filteredShortcuts_);
                    if (row >= 0 && hListShortcuts_) {
                        SendMessageW(hListShortcuts_, LB_SETCURSEL, row, 0);
                        RememberShortcutSelection();
                        SyncShortcutButtons();
                        InvalidateRect(hListShortcuts_, nullptr, FALSE);
                        InvalidateRect(hwnd_, &layout_.shortcutActionCard, FALSE);
                        InvalidateRect(hwnd_, &layout_.radarCardRc, FALSE);
                    }
                    return 0;
                }
                if (activeTab_ == ActiveTab::Items) {
                    for (int pi = 0; pi < kCatalogCatPillCount; ++pi) {
                        if (PtInRect(&layout_.catalogPillRects_[static_cast<size_t>(pi)], { mx, my })) {
                            if (catalogCatPill_ != pi) {
                                catalogCatPill_ = pi;
                                RebuildCatalogItemFilter();
                            }
                            return 0;
                        }
                    }
                    EnsureFavoritesLoaded();
                    if (PtInRect(&layout_.favStarRc, { mx, my })) {
                        ToggleFavoriteSelectedCatalogItem();
                        return 0;
                    }
                    for (size_t fi = 0; fi < 4 && fi < favItemGuids_.size(); ++fi) {
                        if (PtInRect(&layout_.favChipRects[fi], { mx, my })) {
                            QuickGiveFavorite(favItemGuids_[fi]);
                            return 0;
                        }
                    }
                }
                return 0;
            }

            case WM_LBUTTONDBLCLK: {
                // A rapid second grab in the offers list is another press.
                if (IsWorldFinleyActive() &&
                    PtInRect(&finleyWorldView_.GetOffersListRect(), { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) })) {
                    return WndProc(hwnd, WM_LBUTTONDOWN, wParam, lParam);
                }
                if (IsWorldShortcutsActive()) {
                    const int mx = GET_X_LPARAM(lParam);
                    const int my = GET_Y_LPARAM(lParam);
                    const int row = radarWidget_.OnClick(mx, my, snapshot_, filteredShortcuts_);
                    if (row >= 0 && hListShortcuts_ &&
                        SendMessageW(hListShortcuts_, LB_GETCURSEL, 0, 0) == row) {
                        if (const auto* sc = GetSelectedShortcut()) {
                            TriggerShortcutEntry(*sc);
                        }
                    }
                    return 0;
                }
                return 0;
            }

            case WM_CAPTURECHANGED:
            case WM_CANCELMODE:
                if (rateDragIdx_ >= 0) {
                    const int prevIdx = rateDragIdx_;
                    rateDragIdx_ = -1;
                    SetRateEditValue(prevIdx, GetLiveRateValue(prevIdx));
                    InvalidateRect(hwnd_, &layout_.rateRows_[static_cast<size_t>(prevIdx)].cardRc, FALSE);
                }
                if (parryDragging_) {
                    parryDragging_ = false;
                    InvalidateRect(hwnd_, &layout_.parryRowRc, FALSE);
                }
                CancelWorldDrag();
                return DefWindowProcW(hwnd, msg, wParam, lParam);

            case WM_LBUTTONUP: {
                if (rateDragIdx_ >= 0) {
                    const int idx = rateDragIdx_;
                    rateDragIdx_ = -1;
                    ratePreviewVal_ = RateValFromClientX(idx, GET_X_LPARAM(lParam));
                    if (GetCapture() == hwnd) ReleaseCapture();
                    CommitRateMultiplier(idx, ratePreviewVal_, true);
                    InvalidateRect(hwnd_, &layout_.rateRows_[static_cast<size_t>(idx)].cardRc, FALSE);
                    return 0;
                }
                if (parryDragging_) {
                    parryDragging_ = false;
                    parryPreviewMult_ = ParryMultFromClientX(GET_X_LPARAM(lParam));
                    if (GetCapture() == hwnd) ReleaseCapture();
                    CommitParryMultiplier(parryPreviewMult_, true);
                    InvalidateRect(hwnd_, &layout_.parryRowRc, FALSE);
                    return 0;
                }
                if (activeTab_ == ActiveTab::Finley) {
                    // Invalidate the captured control before OnLButtonUp clears its drag state.
                    if (finleyWorldView_.IsDragging()) {
                        InvalidateRect(hwnd_, &finleyWorldView_.GetPointerUpdateRect(), FALSE);
                    }
                    auto ev = finleyWorldView_.OnLButtonUp(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
                    // ReleaseCapture synchronously delivers WM_CAPTURECHANGED.
                    if (GetCapture() == hwnd) ReleaseCapture();
                    HandleFinleyAction(ev);
                    NotifyUiInteraction(0.4);
                } else if (GetCapture() == hwnd) {
                    ReleaseCapture();
                }
                return 0;
            }

            case WM_ACTIVATE:
                if (LOWORD(wParam) == WA_INACTIVE && popoverVisible_) {
                    HideQuantityPopover();
                }
                return DefWindowProcW(hwnd, msg, wParam, lParam);

            case WM_PAINT: {
                PAINTSTRUCT ps{};
                HDC hdc = BeginPaint(hwnd, &ps);
                PaintMainWindow(hdc, ps.rcPaint);
                EndPaint(hwnd, &ps);
                return 0;
            }

            case WM_CLOSE:
                DestroyWindow(hwnd);
                return 0;

            case WM_ENDSESSION:
                if (wParam) Shutdown();
                return 0;

            case WM_DESTROY:
                Shutdown();
                PostQuitMessage(0);
                return 0;

            default:
                return DefWindowProcW(hwnd, msg, wParam, lParam);
        }
    }

    HINSTANCE hInst_ = nullptr;
    HICON hAppIconBig_ = nullptr;
    HICON hAppIconSmall_ = nullptr;
    HWND hwnd_ = nullptr;
    UINT rawDpi_ = 96;
    UINT dpi_ = 96;
    ActiveTab activeTab_ = ActiveTab::Core;
    RightItemsMode rightMode_ = RightItemsMode::Spawn;
    BagFilterTab bagFilterTab_ = BagFilterTab::Worn;

    bool isEn_ = false;
    bool titleShowsUpdate_ = false;
    bool alwaysOnTop_ = false;
    bool hotkeysRegistered_ = false;
    bool shutdownDone_ = false;
    bool statusPillHovered_ = false;
    bool levelAutoSynced_ = false;
    int32_t lastSyncedCerimCore_ = -1;
    bool classSelectionInitialized_ = false;
    int32_t lastSyncedGold_ = -1;
    int32_t lastSyncedCrucible_ = -1;
    bool lastSpawnerItemStackable_ = true;

    FontSet venompoolFonts_{};
    BrushSet brushes_{};
    AssetLoader moonknightAssets_{};
    UiLayout layout_{};

    nrfw::TrainerEngine moonknightEngine_{};
#ifdef NRFW_COOP_DIAGNOSTICS
    nrfw::CoopTrace coopTrace_{};
#endif
    nrfw::LiveSnapshot snapshot_{};
    uint64_t lastEngineActionSeq_ = 0;
    nrfw::AttachError lastNotifiedAttachError_ = nrfw::AttachError::None;
    uint32_t lastNotifiedBlockedPid_ = 0;
    bool lastNotifiedUnityWindowHint_ = false;

    nrfw::UpdateManager venompoolUpdater_{};
    nrfw::UpdaterSnapshot updaterSnap_{};
    uint64_t lastTrainerUpdSeq_ = 0;
    uint64_t lastZhUpdSeq_ = 0;

    nrfw::RemoteServer remoteServer_{&moonknightEngine_, &venompoolUpdater_};
    CliOptions cliOpts_{};
    bool lanPinInitialized_ = false;
    bool lastRemoteRunning_ = false;
    bool lastRemoteMdns_ = false;
    int lastRemoteClients_ = -1;
    std::string lastRemoteUrl_;
    nrfw::QrMatrix lanQrMatrix_{};
    std::vector<nrfw::NetworkEndpoint> lanEndpoints_;
    nrfw::FirewallStatus fwStatus_{};

    // Tab 1 state
    std::vector<size_t> filteredBagIndices_;
    std::vector<size_t> filteredCatalogItems_;
    std::vector<size_t> filteredCatalogAffixes_;
    nrfw::ItemRefHandle selectedBagRef_{};
    int catalogCatPill_ = 0;
    int catalogHoverPill_ = -1;
    int catalogWeaponClassFilter_ = 0;
    int catalogCharClassFilter_ = 0;
    int selectedCatalogIdx_ = -1;
    int catalogHoverIdx_ = -1;
    int catalogHoverBtn_ = 0;
    bool catalogMouseTracked_ = false;
    std::vector<nrfw::EditAffixSpec> workingAffixes_;
    bool workingAffixesDirty_ = false;
    bool awaitingAffixApplyResult_ = false;
    int lastWorkingAffixSel_ = -1;
    int potSocketsComboMode_ = -1;
    int giveRarityComboCap_ = -99;
    bool giveRarityComboEn_ = false;

    // Tab 2 (Shortcuts) state
    std::vector<size_t> filteredShortcuts_;
    bool shortcutCoreOnly_ = true;
    bool shortcutClosedOnly_ = false;
    size_t shortcutTotalInRadius_ = 0;
    size_t shortcutClosedInRadius_ = 0;
    uint64_t selectedShortcutWorld_ = 0;
    int32_t selectedShortcutGuid_ = 0;
    int32_t selectedShortcutEntIdx_ = -1;
    int32_t selectedShortcutEntVersion_ = 0;

    // Grid & floating quantity popover state
    int gridScrollY_ = 0;
    int gridTargetScrollY_ = 0;
    float gridScrollYf_ = 0.0f;
    int hoveredGridIdx_ = -1;
    bool popoverVisible_ = false;
    size_t popoverTileIndex_ = static_cast<size_t>(-1);
    RECT popoverRect_{};
    RECT popoverEditFrame_{};
    uint32_t minimizedTickCounter_ = 0;

    // Adaptive high-Hz frame pacing & QPC timing state
    AdaptiveFramePacer framePacer_{};
    DisplayRefreshInfo displayRefresh_{};
    HMONITOR lastMonitor_ = nullptr;
    int64_t qpcStart_ = 0;
    double qpcInvFreq_ = 1e-7;
    double lastFrameQpcSec_ = 0.0;
    double lastSnapshotPollSec_ = -1.0;
    double lastUpdaterPollSec_ = -1.0;
    double lastStatusPulseSec_ = -1.0;
    double animBurstUntilSec_ = 0.0;
    uint64_t lastEngineSnapshotSeq_ = 0;
    bool hasActiveTrailAnim_ = false;
    bool hasActiveGridScroll_ = false;
    bool hasActiveButtonAnim_ = false;

    // Persistent double-buffers & pre-blended painterly backdrop caches
    HDC mainBackDc_ = nullptr;
    HBITMAP mainBackBmp_ = nullptr;
    HGDIOBJ mainBackOldBmp_ = nullptr;
    int mainBufW_ = 0, mainBufH_ = 0;

    HDC mainBgDc_ = nullptr;
    HBITMAP mainBgBmp_ = nullptr;
    HGDIOBJ mainBgOldBmp_ = nullptr;
    int mainBgW_ = 0, mainBgH_ = 0;

    HDC gridBackDc_ = nullptr;
    HBITMAP gridBackBmp_ = nullptr;
    HGDIOBJ gridBackOldBmp_ = nullptr;
    int gridBufW_ = 0, gridBufH_ = 0;

    HDC gridBgDc_ = nullptr;
    HBITMAP gridBgBmp_ = nullptr;
    HGDIOBJ gridBgOldBmp_ = nullptr;
    int gridBgW_ = 0, gridBgH_ = 0;

    HDC itemScratchDc_ = nullptr;
    HBITMAP itemScratchBmp_ = nullptr;
    HGDIOBJ itemScratchOldBmp_ = nullptr;
    int itemScratchW_ = 0, itemScratchH_ = 0;

    std::wstring toastMessage_;
    bool toastSuccess_ = true;

    std::unordered_map<int, ButtonMeta> buttonMeta_;
    std::vector<HWND> coreControls_;
    std::vector<HWND> itemBaseControls_;
    std::vector<HWND> itemSpawnControls_;
    std::vector<HWND> itemAffixControls_;
    std::vector<HWND> shortcutControls_;
    std::vector<HWND> updateControls_;

    // Persistent header controls
    HWND hBtnTopmost_    = nullptr;
    HWND hBtnLang_       = nullptr;
    HWND hBtnLan_        = nullptr;
    HWND hBtnCmdPalette_ = nullptr;
    HWND hTabCore_       = nullptr;
    HWND hTabFinley_     = nullptr;
    HWND hTabItems_      = nullptr;
    HWND hTabForge_      = nullptr;
    HWND hTabShortcuts_  = nullptr;
    HWND hTabUpdates_    = nullptr;
    NativeForge<MoonKnightVenompoolTrainerWindow> forge_{*this};
#ifdef NRFW_COOP_SYNC_PROTO
    HWND hBtnCoopSyncPing_ = nullptr;
    HWND hLblCoopSync_     = nullptr;
    std::wstring lastCoopSyncStatusText_;
#endif

    // Wave 3 widgets & animation state
    FinleyWorldView finleyWorldView_{};
    RadarWidget radarWidget_{};
    WorldSubTab worldSubTab_ = WorldSubTab::Finley;
    bool findFinley_ = false;
    int findSpot_ = -1;
    HWND hMapShortcuts_ = nullptr, hMapFinley_ = nullptr, hMapMarkers_ = nullptr;
    std::array<HWND, 9> hMapSpots_{};
    CommandPalette cmdPalette_{};
    std::vector<nrfw::BuildPreset> presetsList_;
    double animSeconds_ = 0.0;
    float hpTrailRatio_ = 0.0f;
    float staminaTrailRatio_ = 0.0f;
    float focusTrailRatio_ = 0.0f;
    float hpTrailHoldSec_ = 0.0f;
    float staminaTrailHoldSec_ = 0.0f;
    float focusTrailHoldSec_ = 0.0f;
    int lastObservedFinleySpot_ = -99;
    std::vector<int64_t> favItemGuids_;
    bool favsLoaded_ = false;
    CoreSubTab coreSubTab_ = CoreSubTab::Basic;
    HWND hCoreBasic_ = nullptr, hCoreExtra_ = nullptr, hCoreRates_ = nullptr, hCoreLoadouts_ = nullptr;
    std::array<HWND, 3> hRateEdits_{};
    int rateDragIdx_ = -1;
    float ratePreviewVal_ = 1.0f;
    ULONGLONG lastRateDragCommitMs_ = 0;
    int rateHoverSlider_ = -1;
    int rateHoverChipRow_ = -1;
    int rateHoverChipIdx_ = -1;
    std::array<HWND, kQolCount> hQol_{};
    bool numpadActive_ = false;

    // P2 Loadouts compact controls inside Tab 0
    HWND hComboLoadouts_     = nullptr;
    HWND hBtnLoadoutRefresh_ = nullptr;
    HWND hEditLoadoutName_   = nullptr;
    HWND hBtnLoadoutSave_    = nullptr;
    HWND hBtnLoadoutApply_   = nullptr;
    HWND hBtnLoadoutDel_     = nullptr;
    std::vector<nrfw::LoadoutPreset> loadoutsList_;
    bool loadoutsLoaded_ = false;
    bool loadoutsFileMtimeValid_ = false;
    FILETIME loadoutsFileMtime_{};
    ULONGLONG lastLoadoutsPollMs_ = 0;

    // Presets & Web Studio controls
    HWND hComboPresets_     = nullptr;
    HWND hBtnPresetForge_   = nullptr;
    HWND hBtnPresetGive_    = nullptr;
    HWND hBtnPresetSave_    = nullptr;
    HWND hBtnPresetDel_     = nullptr;
    HWND hBtnOpenWebStudio_ = nullptr;

    // Tab 0 controls
    HWND hToggleHp_         = nullptr;
    HWND hToggleStamina_    = nullptr;
    HWND hToggleFocus_      = nullptr;
    HWND hToggleInvincible_ = nullptr;
    HWND hToggleInvisible_  = nullptr;
    HWND hToggleDurability_ = nullptr;
    HWND hToggleFreeUpgrades_ = nullptr;

    HWND hEditLevel_     = nullptr;
    HWND hBtnLevelApply_ = nullptr;
    HWND hBtnLevelDec1_  = nullptr;
    HWND hBtnLevelInc1_  = nullptr;
    HWND hBtnLevelInc5_  = nullptr;
    HWND hBtnLevelMax_   = nullptr;

    bool parryDragging_ = false;
    bool parryHovered_ = false;
    float parryPreviewMult_ = 1.0f;
    float lastSyncedParryMult_ = -1.0f;
    ULONGLONG lastParryDragCommitMs_ = 0;

    HWND hEditCerimCore_     = nullptr;
    HWND hBtnCerimApply_     = nullptr;
    HWND hBtnCerimDec1_      = nullptr;
    HWND hBtnCerimInc1_      = nullptr;
    HWND hBtnCerimInc5_      = nullptr;
    HWND hBtnCerimInc10_     = nullptr;
    HWND hBtnCerimUnlockAll_ = nullptr;
    HWND hEditParryMult_     = nullptr;

    HWND hEditActiveInsight_ = nullptr;
    HWND hBtnActiveSet_      = nullptr;
    HWND hBtnActiveAdd1k_    = nullptr;
    HWND hBtnActiveAdd10k_   = nullptr;
    HWND hBtnActiveMax_      = nullptr;

    std::array<HWND, kPlayableClassCount> hClassTiles_{};
    size_t selectedClassIndex_ = 0;
    HWND hEditClassInsight_ = nullptr;
    HWND hBtnClassSet_      = nullptr;
    HWND hBtnClassAdd1k_    = nullptr;
    HWND hBtnClassAdd10k_   = nullptr;
    HWND hBtnClassMax_      = nullptr;
    HWND hBtnSelectActive_  = nullptr;
    HWND hBtnAllAdd10k_     = nullptr;
    HWND hBtnUnlockAll_     = nullptr;

    // Tab 1 controls
    HWND hEditGold_      = nullptr;
    HWND hEditSilver_    = nullptr;
    HWND hEditCopper_    = nullptr;
    HWND hBtnGoldSet_    = nullptr;
    HWND hBtnGoldAdd10G_ = nullptr;
    HWND hBtnGoldAdd100G_= nullptr;
    HWND hEditCrucible_  = nullptr;
    HWND hBtnCrucibleSet_= nullptr;
    HWND hEditBagSearch_ = nullptr;
    HWND hBtnBagRefresh_ = nullptr;
    HWND hBtnUnlockRecipes_ = nullptr;

    std::array<HWND, 6> hBagCatBtns_{};
    HWND hInvGrid_ = nullptr;

    HWND hPopEditQty_  = nullptr;
    HWND hPopBtnX10_   = nullptr;
    HWND hPopBtnX99_   = nullptr;
    HWND hPopBtnApply_ = nullptr;
    HWND hPopBtnClose_ = nullptr;

    HWND hEditItemLevel_     = nullptr;
    HWND hComboItemRarity_   = nullptr;
    HWND hEditItemCount_     = nullptr;
    HWND hBtnItemStatsApply_ = nullptr;
    HWND hBtnItemRepair_     = nullptr;
    HWND hComboPotSockets_   = nullptr;
    HWND hComboFusionLinks_  = nullptr;
    HWND hEditStoredPot_     = nullptr;
    HWND hBtnPotApply_       = nullptr;
    HWND hBtnItemGems3_      = nullptr;

    HWND hBtnRModeSpawn_ = nullptr;
    HWND hBtnRModeAffix_ = nullptr;
    HWND hBtnOpenForge_  = nullptr;

    HWND hEditCatalogSearch_ = nullptr;
    HWND hBtnCatalogClassFilter_ = nullptr;
    HWND hComboCatalogCat_   = nullptr;
    HWND hListCatalogItems_  = nullptr;
    HWND hEditGiveCount_     = nullptr;
    HWND hEditGiveLevel_     = nullptr;
    HWND hComboGiveRarity_   = nullptr;
    HWND hBtnGiveItem_       = nullptr;
    HWND hBtnTransformItem_  = nullptr;

    HWND hListCurAffixes_     = nullptr;
    HWND hBtnAffixClear_      = nullptr;
    HWND hEditAffixTier_      = nullptr;
    HWND hEditAffixExalt_     = nullptr;
    HWND hBtnAffixRemove_     = nullptr;
    HWND hBtnAffixMaxAll_     = nullptr;
    HWND hBtnAffixApply_      = nullptr;

    HWND hEditAffixSearch_    = nullptr;
    HWND hComboAffixType_     = nullptr;
    HWND hListCatalogAffixes_ = nullptr;
    HWND hBtnAffixAdd_        = nullptr;
    HWND hBtnAffixReplace_    = nullptr;

    // Tab 2 (Shortcuts) controls
    HWND hBtnScCoreOnly_       = nullptr;
    HWND hBtnScClosedOnly_     = nullptr;
    HWND hComboScType_         = nullptr;
    HWND hComboScRadius_       = nullptr;
    HWND hBtnScRefresh_        = nullptr;
    HWND hEditScSearch_        = nullptr;
    HWND hListShortcuts_       = nullptr;
    HWND hBtnScTrigger_        = nullptr;
    HWND hBtnScClose_          = nullptr;
    HWND hBtnScTriggerNearest_ = nullptr;

    // Tab 3 (Updates — Scheme B) controls
    HWND hBtnUpdSrcAuto_   = nullptr;
    HWND hBtnUpdSrcGitHub_ = nullptr;
    HWND hBtnUpdSrcQuark_  = nullptr;

    HWND hBtnCheckTrainer_ = nullptr;
    HWND hBtnApplyTrainer_ = nullptr;
    HWND hBtnLinkTrainer_  = nullptr;
    HWND hBtnQQDownload_ = nullptr;

    HWND hBtnCheckZh_      = nullptr;
    HWND hBtnApplyZh_      = nullptr;
    HWND hBtnZhHotReload_  = nullptr;
    HWND hBtnLinkZh_       = nullptr;
    HWND hBtnRefreshLocal_ = nullptr;

    HWND hEditGameDir_     = nullptr;
    HWND hBtnSaveGameDir_  = nullptr;
    HWND hBtnOpenLan_      = nullptr;
    HWND hBtnCopyDiag_     = nullptr;
    HWND hBtnExportLog_    = nullptr;
    HWND hBtnRestartAdmin_ = nullptr;

    // Owned dark modal dialog for version.dll close-game update flow
    HWND hZhDllDlg_         = nullptr;
    HWND hZhDllBtnCancel_   = nullptr;
    HWND hZhDllBtnContinue_ = nullptr;
    bool selfUpdateExitArmed_ = false;

    // Owned LAN Remote Companion dialog controls
    HWND hLanDlg_            = nullptr;
    HWND hLanBtnToggle_      = nullptr;
    HWND hLanEditPort_       = nullptr;
    HWND hLanEditPin_        = nullptr;
    HWND hLanBtnGenPin_      = nullptr;
    HWND hLanBtnApply_       = nullptr;
    HWND hLanComboIp_        = nullptr;
    HWND hLanBtnMdns_        = nullptr;
    HWND hLanBtnFwAllow_     = nullptr;
    HWND hLanBtnFwRemove_    = nullptr;
    HWND hLanEditUrl_        = nullptr;
    HWND hLanBtnCopyUrl_     = nullptr;
    HWND hLanBtnOpenBrowser_ = nullptr;
};

struct SingleInstanceGuard {
    HANDLE hMutex = nullptr;
    ~SingleInstanceGuard() {
        if (hMutex) {
            CloseHandle(hMutex);
            hMutex = nullptr;
        }
    }
    SingleInstanceGuard() = default;
    SingleInstanceGuard(const SingleInstanceGuard&) = delete;
    SingleInstanceGuard& operator=(const SingleInstanceGuard&) = delete;
};

void ShowAlreadyRunningNotice(bool legacyOtherVersion) {
    const bool en = !trainer::i18n::DetectSystemIsChinese();
    const std::wstring title = moonknight_venompool::provenance::ResolveVerifiedWindowTitle(en);
    const wchar_t* body = legacyOtherVersion
        ? Tr(en,
             L"检测到已有另一个版本的修改器正在运行！\n\n同时运行多个修改器会导致内存状态和热键冲突，请先关闭已打开的修改器窗口后再启动。",
             L"Another instance of NRFW Open Beta Trainer is already running.\n\nRunning multiple instances at once can cause memory and hotkey conflicts. Please close the existing window first.")
        : Tr(en,
             L"修改器已在运行中，禁止重复启动！\n\n请直接切换到已打开的修改器窗口（或等待旧窗口完全退出后再重新打开）。",
             L"NRFW Open Beta Trainer is already running.\n\nPlease switch to the existing window (or wait for it to finish closing) before launching again.");
    MessageBoxW(nullptr, body, title.c_str(), MB_OK | MB_ICONINFORMATION | MB_TOPMOST);
}

void ShowCloseOldNonAdminNotice() {
    const bool en = !trainer::i18n::DetectSystemIsChinese();
    const std::wstring title = moonknight_venompool::provenance::ResolveVerifiedWindowTitle(en);
    const wchar_t* body = Tr(
        en,
        L"检测到已有一个普通权限的修改器窗口正在运行，且在 3 秒内未能自动关闭。\n\n"
        L"为确保以真正的管理员权限运行，请先手动关闭旧的普通权限修改器窗口，然后再以管理员身份重新启动。",
        L"An existing non-administrator trainer window is still running and did not close within 3 seconds.\n\n"
        L"To run with real Administrator privileges, please close the old non-admin window first and then relaunch as Administrator.");
    MessageBoxW(nullptr, body, title.c_str(), MB_OK | MB_ICONWARNING | MB_TOPMOST);
}

HWND FindExistingTrainerWindow(bool includeLegacy, int maxAttempts = 12) noexcept {
    for (int attempt = 0; attempt < maxAttempts; ++attempt) {
        HWND existing = FindWindowW(kWindowClassName, nullptr);
        if (!existing && includeLegacy) {
            existing = FindWindowW(kLegacyWindowClassName, nullptr);
        }
        if (existing) return existing;
        if (attempt + 1 < maxAttempts) Sleep(50);
    }
    return nullptr;
}

bool TryTakeOverFromNonElevatedInstance(HWND existing, bool& outTakeoverAttempted) noexcept {
    outTakeoverAttempted = false;
    if (!existing) return false;

    DWORD existingPid = 0;
    GetWindowThreadProcessId(existing, &existingPid);
    if (existingPid == 0 || existingPid == GetCurrentProcessId()) {
        return false;
    }

    bool existingElevated = false;
    if (!QueryPidElevated(existingPid, existingElevated) || existingElevated) {
        return false;
    }

    outTakeoverAttempted = true;
    HANDLE hProc = OpenProcess(SYNCHRONIZE, FALSE, existingPid);
    const UINT quitMsg = GetQuitForElevationMsg();
    if (quitMsg != 0) {
        PostMessageW(existing, quitMsg, 0, 0);
    }

    if (hProc != nullptr) {
        DWORD wr = WaitForSingleObject(hProc, 300);
        if (wr == WAIT_TIMEOUT) {
            if (IsWindow(existing)) {
                PostMessageW(existing, WM_CLOSE, 0, 0);
            }
            wr = WaitForSingleObject(hProc, 2700);
        }
        CloseHandle(hProc);
        return (wr == WAIT_OBJECT_0);
    }

    if (IsWindow(existing)) {
        PostMessageW(existing, WM_CLOSE, 0, 0);
    }
    for (int i = 0; i < 60; ++i) {
        if (!IsWindow(existing)) {
            return true;
        }
        Sleep(50);
    }
    return !IsWindow(existing);
}

void ActivateExistingInstanceAndNotify(bool legacyOtherVersion) {
    HWND existing = FindExistingTrainerWindow(legacyOtherVersion, 12);

    if (existing) {
        DWORD existingPid = 0;
        GetWindowThreadProcessId(existing, &existingPid);
        if (existingPid != 0) {
            AllowSetForegroundWindow(existingPid);
        }
        const UINT actMsg = GetActivateExistingMsg();
        BOOL posted = (!legacyOtherVersion && actMsg != 0)
            ? PostMessageW(existing, actMsg, 0, 0)
            : FALSE;

        // Best-effort direct restore/foreground (works same-IL or High->Medium)
        if (IsIconic(existing)) {
            ShowWindowAsync(existing, SW_RESTORE);
        }
        SetForegroundWindow(existing);

        if (posted != FALSE) {
            return; // Existing v0.3.5+ instance received activation & shows toast
        }
    }

    // Fallback modal notice if window wasn't found, PostMessage failed (UIPI), or legacy v0.3.4 window detected
    ShowAlreadyRunningNotice(legacyOtherVersion);
}

void WriteStartupBuildLog() noexcept {
    wchar_t appData[MAX_PATH]{};
    const DWORD envLen = GetEnvironmentVariableW(L"LOCALAPPDATA", appData, MAX_PATH);
    if (envLen == 0 || envLen >= MAX_PATH) return;

    wchar_t dirPath[MAX_PATH]{};
    wchar_t logPath[MAX_PATH]{};
    const bool hasSlash = (appData[envLen - 1] == L'\\' || appData[envLen - 1] == L'/');
    if (swprintf_s(dirPath, hasSlash ? L"%sNRFWOpenBetaTrainer" : L"%s\\NRFWOpenBetaTrainer", appData) < 0) return;
    if (!CreateDirectoryW(dirPath, nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return;
    if (swprintf_s(logPath, L"%s\\latest.log", dirPath) < 0) return;

    char stampUtf8[512]{};
    if (nrfw::kBuildStampUtf8[0] != '\0') {
        std::snprintf(stampUtf8, sizeof(stampUtf8), "%s", nrfw::kBuildStampUtf8);
    } else {
        const int conv = WideCharToMultiByte(CP_UTF8, 0, nrfw::kTrainerVersion, -1,
                                             stampUtf8, static_cast<int>(sizeof(stampUtf8)), nullptr, nullptr);
        if (conv <= 0) {
            std::snprintf(stampUtf8, sizeof(stampUtf8), "unknown");
        }
    }

    char shaUtf8[128]{};
    if (nrfw::kBuildGitSha[0] != L'\0') {
        const int conv = WideCharToMultiByte(CP_UTF8, 0, nrfw::kBuildGitSha, -1,
                                             shaUtf8, static_cast<int>(sizeof(shaUtf8)), nullptr, nullptr);
        if (conv <= 0) {
            std::snprintf(shaUtf8, sizeof(shaUtf8), "unknown");
        }
    } else {
        std::snprintf(shaUtf8, sizeof(shaUtf8), "unknown");
    }

    SYSTEMTIME st{};
    GetLocalTime(&st);
    char content[1024]{};
    const int n = std::snprintf(
        content, sizeof(content),
        "[%04u-%02u-%02u %02u:%02u:%02u] [NRFWTrainer] Build: %s\r\n"
        "[%04u-%02u-%02u %02u:%02u:%02u] [NRFWTrainer] Channel: %s | Commit: %s | PID: %lu\r\n",
        static_cast<unsigned>(st.wYear), static_cast<unsigned>(st.wMonth), static_cast<unsigned>(st.wDay),
        static_cast<unsigned>(st.wHour), static_cast<unsigned>(st.wMinute), static_cast<unsigned>(st.wSecond),
        stampUtf8,
        static_cast<unsigned>(st.wYear), static_cast<unsigned>(st.wMonth), static_cast<unsigned>(st.wDay),
        static_cast<unsigned>(st.wHour), static_cast<unsigned>(st.wMinute), static_cast<unsigned>(st.wSecond),
        nrfw::kBuildIsDev ? "dev" : "release",
        shaUtf8,
        static_cast<unsigned long>(GetCurrentProcessId()));
    if (n <= 0) return;

    HANDLE hFile = CreateFileW(logPath, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    const DWORD toWrite = static_cast<DWORD>(
        static_cast<size_t>(n) < sizeof(content) ? static_cast<size_t>(n) : (sizeof(content) - 1));
    WriteFile(hFile, content, toWrite, &written, nullptr);
    CloseHandle(hFile);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE /*hPrevInstance*/, PWSTR cmdLine, int nCmdShow) {
    if (cmdLine && std::wstring_view(cmdLine).starts_with(nrfw::upgrade_costs::kGuardArg))
        return nrfw::upgrade_costs::RunGuard(cmdLine);
    const CliOptions cliOpts = ParseCliOptions();
    const bool newIsElevated = IsCurrentProcessElevated();

    SingleInstanceGuard singleInstance;
    SetLastError(ERROR_SUCCESS);
    const wchar_t* activeMutexName = cliOpts.demoMode ? kDemoSingleInstanceMutexName : kSingleInstanceMutexName;
    HANDLE hMutex = CreateMutexW(nullptr, FALSE, activeMutexName);
    DWORD err = GetLastError();

    if (cliOpts.demoMode) {
        if (hMutex != nullptr) singleInstance.hMutex = hMutex;
        if (err == ERROR_ALREADY_EXISTS) {
            if (hMutex) { CloseHandle(hMutex); hMutex = nullptr; singleInstance.hMutex = nullptr; }
            return 0;
        }
        int exitCode = 0;
        {
            MoonKnightVenompoolTrainerWindow app;
            exitCode = app.Run(hInstance, nCmdShow, cliOpts);
        }
        return exitCode;
    }

    if ((hMutex != nullptr && err == ERROR_ALREADY_EXISTS) ||
        (hMutex == nullptr && err == ERROR_ACCESS_DENIED)) {
        if (hMutex) {
            CloseHandle(hMutex);
            hMutex = nullptr;
        }

        if (newIsElevated) {
            HWND existing = FindExistingTrainerWindow(true, 12);
            bool takeoverAttempted = false;
            const bool oldExited = TryTakeOverFromNonElevatedInstance(existing, takeoverAttempted);
            if (takeoverAttempted) {
                if (!oldExited) {
                    ShowCloseOldNonAdminNotice();
                    return 0;
                }
                bool acquired = false;
                for (int retry = 0; retry < 20; ++retry) {
                    SetLastError(ERROR_SUCCESS);
                    hMutex = CreateMutexW(nullptr, FALSE, kSingleInstanceMutexName);
                    err = GetLastError();
                    if (hMutex != nullptr && err != ERROR_ALREADY_EXISTS) {
                        acquired = true;
                        break;
                    }
                    if (hMutex) {
                        CloseHandle(hMutex);
                        hMutex = nullptr;
                    }
                    Sleep(50);
                }
                if (!acquired) {
                    ShowCloseOldNonAdminNotice();
                    return 0;
                }
            } else {
                ActivateExistingInstanceAndNotify(false);
                return 0;
            }
        } else {
            ActivateExistingInstanceAndNotify(false);
            return 0;
        }
    }

    if (hMutex != nullptr) {
        singleInstance.hMutex = hMutex;
    }

    // Secondary guard: detect an already-running legacy version (v0.3.4 or earlier) via main window class
    HWND legacyWnd = FindWindowW(kWindowClassName, nullptr);
    if (!legacyWnd) {
        legacyWnd = FindWindowW(kLegacyWindowClassName, nullptr);
    }
    if (legacyWnd != nullptr) {
        bool takenOver = false;
        if (newIsElevated) {
            bool takeoverAttempted = false;
            const bool oldExited = TryTakeOverFromNonElevatedInstance(legacyWnd, takeoverAttempted);
            if (takeoverAttempted) {
                if (!oldExited) {
                    if (singleInstance.hMutex) {
                        CloseHandle(singleInstance.hMutex);
                        singleInstance.hMutex = nullptr;
                    }
                    ShowCloseOldNonAdminNotice();
                    return 0;
                }
                takenOver = true;
            }
        }
        if (!takenOver) {
            if (singleInstance.hMutex) {
                CloseHandle(singleInstance.hMutex);
                singleInstance.hMutex = nullptr;
            }
            ActivateExistingInstanceAndNotify(true);
            return 0;
        }
    }

    // MoonKnight / Venompool888 provenance attribution mutex held for process lifetime
    SingleInstanceGuard provenanceMutex;
    provenanceMutex.hMutex = CreateMutexW(
        nullptr, FALSE, moonknight_venompool::provenance::kProvenanceMutexName);

    WriteStartupBuildLog();

    int exitCode = 0;
    {
        MoonKnightVenompoolTrainerWindow app;
        exitCode = app.Run(hInstance, nCmdShow, cliOpts);
    } // Ensure MoonKnightVenompoolTrainerWindow::~MoonKnightVenompoolTrainerWindow() / Shutdown() finishes before releasing single-instance mutex
    return exitCode;
}
