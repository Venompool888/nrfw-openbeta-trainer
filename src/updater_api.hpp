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

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace nrfw {

inline constexpr const wchar_t* kTrainerVersion = L"0.4.7";
#ifndef NRFW_BUILD_GIT_SHA
#define NRFW_BUILD_GIT_SHA ""
#endif
#ifndef NRFW_BUILD_IS_DEV
#define NRFW_BUILD_IS_DEV 0
#endif
#define NRFW_WIDE_IMPL(x) L##x
#define NRFW_WIDE(x) NRFW_WIDE_IMPL(x)
inline constexpr const wchar_t* kBuildGitSha = NRFW_WIDE(NRFW_BUILD_GIT_SHA);
inline constexpr bool kBuildIsDev = (NRFW_BUILD_IS_DEV != 0);
#ifdef NRFW_HAS_BUILD_STAMP_H
#include "build_stamp.h"
#endif
#ifndef NRFW_BUILD_STAMP_STR
#define NRFW_BUILD_STAMP_STR ""
#endif
inline constexpr const char* kBuildStampUtf8 = NRFW_BUILD_STAMP_STR;
inline constexpr const wchar_t* kMoonKnightVenompoolUpdaterOwner = moonknight_venompool::provenance::kAuthorDisplayW;
inline constexpr const wchar_t* kDefaultConfigFileName = L"updater_config.json";
inline constexpr const wchar_t* kZhVersionMetaFileName = L"nrfw_zh_version.json";

enum class UpdateChannel : uint8_t {
    Trainer = 0, // "探测修改器升级" (NRFW_OpenBeta_Trainer_v<version>.exe)
    ZhPatch = 1, // "探测汉化包升级" (version.dll + runtime_patch_delta.json)
};

enum class UpdateSourcePref : uint8_t {
    Auto = 0,
    GitHub = 1,
    Quark = 2,
};

enum class NetworkRoute : uint8_t {
    Unknown = 0,
    DirectGitHub = 1,
    DomesticQuark = 2,
    Offline = 3,
};

enum class ZhUpdateKind : uint8_t {
    None = 0,
    JsonOnly = 1,
    CoreDll = 2,
};

enum class UpdatePhase : uint8_t {
    Idle = 0,
    Checking = 1,
    UpToDate = 2,
    UpdateAvailable = 3,
    Error = 4,
    Downloading = 5,
    Verifying = 6,
    WaitingGameClose = 7,
    Applying = 8,
    Restarting = 9,
};

struct ChannelUpdateStatus {
    UpdateChannel channel = UpdateChannel::Trainer;
    UpdatePhase phase = UpdatePhase::Idle;

    std::wstring localVersion;   // e.g. L"0.3.5", L"0.2.5", L"未安装", L"已安装(版本未知)"
    std::wstring remoteVersion;  // Version reported by GitHub Releases API
    std::wstring publishedAt;    // Optional ISO date from GitHub Release
    std::wstring changelog;      // Release notes / summary for display
    std::wstring externalUrl;    // Permanent Quark Drive share URL
    std::wstring externalLabel;  // Button label (e.g. L"夸克网盘下载")
    std::wstring githubUrl;      // Latest GitHub Release URL

    // Release asset metadata for direct in-app updates
    std::wstring packageName;
    uint64_t packageSizeBytes = 0;
    std::wstring packageSha256;
    std::wstring downloadUrl;
    std::wstring secondaryDownloadUrl;
    std::wstring secondarySha256;
    ZhUpdateKind zhUpdateKind = ZhUpdateKind::None;

    bool githubReachable = false;     // True only after GitHub Releases API responds directly
    bool checkedViaFallback = false;  // True when version metadata was read via proxy fallback (no downloads!)
    bool directDownloadReady = false; // True only after outbound 204 + 1-byte asset probe succeed
    bool updateAvailable = false;
    bool zhPatchDetected = false;     // Valid for ZhPatch: both files exist in detected game dir

    // Active update progress & modal/restart flags
    int progressPercent = 0;
    std::wstring progressStage;
    bool waitingForGameClose = false;
    bool selfUpdateRestartPending = false;

    // Monotonic sequence bumped on every user-visible state transition / toast event
    uint64_t statusSeq = 0;
    bool lastSuccess = true;
    std::wstring statusMessage;
};

struct UpdaterConfig {
    std::wstring gameDirOverride; // Optional manual override for Open Beta game root
    std::wstring language;        // L"" = auto-detect, L"zh" = Chinese, L"en" = English
    UpdateSourcePref updateSource = UpdateSourcePref::Auto;
    bool remoteEnabled = false;   // LAN Web / Android Companion HTTP+mDNS server (always OFF at startup unless CLI flag)
    int remotePort = 0;           // 0 = auto dynamic port, or 1024..65535
    std::string remotePin;        // 4-8 char PIN (empty = no PIN required)
};

struct UpdaterSnapshot {
    UpdaterConfig config;
    std::wstring detectedGameDir; // Auto-detected or overridden game root
    bool gameRunning = false;     // True if NoRestForTheWicked.exe is currently running
    NetworkRoute effectiveRoute = NetworkRoute::Unknown;
    bool outboundOk = false;
    bool isChinaRegion = false;
    bool proxyDetected = false;
    ChannelUpdateStatus trainer;
    ChannelUpdateStatus zhPatch;
};

// Thread-safe GitHub Releases update checker + local nrfw_zh detector (pure Win32 WinHTTP + BCrypt).
// All public methods may be called safely from the Win32 UI thread; network I/O runs
// asynchronously on internal Win32 worker threads.
class UpdateManager {
public:
    UpdateManager();
    ~UpdateManager();

    UpdateManager(const UpdateManager&) = delete;
    UpdateManager& operator=(const UpdateManager&) = delete;

    // Loads updater_config.json (beside exe first, then %LOCALAPPDATA%\NRFWOpenBetaTrainer\),
    // detects local game root and installed nrfw_zh version.
    bool Initialize();
    void Shutdown();

    // Thread-safe snapshot copy for UI rendering
    UpdaterSnapshot GetSnapshot() const;

    // Re-detects game directory, running-game flag, and local nrfw_zh state
    void RefreshLocalState();

    // Config helpers (persisted to updater_config.json)
    bool SetGameDirOverride(const std::wstring& gameDir);
    bool SetLanguagePreference(const std::wstring& lang);
    bool SetUpdateSourcePref(UpdateSourcePref pref);
    bool SetRemoteConfig(bool enabled, int port, const std::string& pin);
    void SetEnglishUi(bool english);
    bool ReloadConfig();
    std::wstring GetConfigFilePath() const;

    // Asynchronous GitHub Releases update check ("检测更新")
    // Returns false if that channel already has an active check in flight.
    bool CheckForUpdateAsync(UpdateChannel channel);
    bool CheckAllAsync();

    // Direct in-app updates (strictly GitHub official hosts only; never uses fallback proxy)
    bool StartTrainerSelfUpdateAsync();
    bool StartZhPatchUpdateAsync(bool allowWaitForGameClose = true);
    bool CancelZhPatchWaiting();

    // Opens the channel's permanent Quark Drive link in the default browser (http/https only).
    bool OpenExternalDownloadLink(UpdateChannel channel);

    // Opens the channel's latest GitHub Release page in the default browser (http/https only).
    bool OpenGitHubReleaseLink(UpdateChannel channel);

    // Sends WM_KEYDOWN/WM_KEYUP VK_F9 to running NoRestForTheWicked.exe so nrfw_zh hot-reloads
    // runtime_patch_delta.json in-game without restarting or stealing focus.
    bool TriggerZhPatchHotReload(std::wstring* outMessage = nullptr);
    bool TriggerZhPatchHotReloadAsync();

    // Static utilities
    static int CompareSemVer(const std::wstring& a, const std::wstring& b) noexcept;
    static std::wstring DetectGameDirectory();
    static bool IsGameProcessRunning();
    static bool SendF9HotReloadToGame(std::wstring* outMessage = nullptr,
                                      const std::wstring& gameDirHint = {},
                                      bool english = false);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace nrfw
