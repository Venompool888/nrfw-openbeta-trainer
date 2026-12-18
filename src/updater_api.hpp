#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace nrfw {

inline constexpr const wchar_t* kTrainerVersion = L"0.2.3";
inline constexpr const wchar_t* kDefaultConfigFileName = L"updater_config.json";
inline constexpr const wchar_t* kZhVersionMetaFileName = L"nrfw_zh_version.json";

enum class UpdateChannel : uint8_t {
    Trainer = 0, // "探测修改器升级" (NRFW_OpenBeta_Trainer.exe)
    ZhPatch = 1, // "探测汉化包升级" (version.dll + runtime_patch_delta.json)
};

enum class UpdateMode : uint8_t {
    Unknown = 0,
    Direct = 1,       // Cloudflare Worker/R2 direct download + SHA-256 verify + auto-replace
    ExternalLink = 2, // External download link (Quark Drive / GitHub Release) opened in browser
};

enum class UpdatePhase : uint8_t {
    Idle = 0,
    Checking = 1,
    UpToDate = 2,
    UpdateAvailable = 3,
    Downloading = 4,
    Verifying = 5,
    Installing = 6,
    RestartRequired = 7, // Trainer self-update script launched; UI should exit cleanly
    Installed = 8,       // ZhPatch files verified & replaced successfully
    Error = 9,
};

struct UpdateFileInfo {
    std::wstring name;      // File basename (e.g. L"NRFW_OpenBeta_Trainer.exe", L"version.dll")
    std::wstring url;       // Resolved HTTPS/HTTP URL
    std::wstring sha256;    // Expected 64-hex SHA-256 digest (lowercase)
    uint64_t sizeBytes = 0; // Expected file size in bytes (0 if omitted in manifest)
};

struct ChannelUpdateStatus {
    UpdateChannel channel = UpdateChannel::Trainer;
    UpdatePhase phase = UpdatePhase::Idle;
    UpdateMode mode = UpdateMode::Unknown;

    std::wstring localVersion;   // e.g. L"1.0.0", L"0.2.5", L"未安装", L"已安装(版本未知)"
    std::wstring remoteVersion;  // Version reported by Worker manifest
    std::wstring publishedAt;    // Optional ISO date/timestamp from manifest
    std::wstring changelog;      // Release notes / summary for display
    std::wstring externalUrl;    // Domestic Quark Drive share URL (external_link or backup)
    std::wstring externalLabel;  // Button label (e.g. L"夸克网盘(国内)")
    std::wstring githubUrl;      // Overseas GitHub Releases URL
    std::vector<UpdateFileInfo> files;

    bool updateAvailable = false;
    bool zhPatchDetected = false; // Valid for ZhPatch: both files exist in detected game dir
    int32_t progressPercent = 0;  // 0..100
    uint64_t downloadedBytes = 0;
    uint64_t totalBytes = 0;

    // Monotonic sequence bumped on every user-visible state transition / toast event
    uint64_t statusSeq = 0;
    bool lastSuccess = true;
    std::wstring statusMessage;
};

struct UpdaterConfig {
    std::wstring workerBaseUrl;                 // e.g. L"https://update.example.com"
    std::wstring manifestPath = L"/manifest.json";
    std::wstring gameDirOverride;               // Optional manual override for Open Beta game root
    std::wstring language;                      // L"" = auto-detect, L"zh" = Chinese, L"en" = English
    bool autoCheckOnStartup = false;
};

struct UpdaterSnapshot {
    UpdaterConfig config;
    std::wstring detectedGameDir;         // Auto-detected or overridden game root
    bool gameRunning = false;             // True if NoRestForTheWicked.exe is currently running
    bool shouldExitForSelfUpdate = false; // True once self-replace helper is spawned -> UI should exit
    ChannelUpdateStatus trainer;
    ChannelUpdateStatus zhPatch;
};

// Thread-safe auto-updater manager (pure Win32 WinHTTP + BCrypt SHA-256, zero external DLLs).
// All public methods may be called safely from the Win32 UI thread; network and disk I/O run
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
    bool SetWorkerBaseUrl(const std::wstring& url);
    bool SetGameDirOverride(const std::wstring& gameDir);
    bool SetLanguagePreference(const std::wstring& lang);
    void SetEnglishUi(bool english);
    bool ReloadConfig();
    std::wstring GetConfigFilePath() const;

    // Asynchronous update check ("探测修改器升级" / "探测汉化包升级")
    // Returns false if that channel already has an active operation in flight.
    bool CheckForUpdateAsync(UpdateChannel channel);
    bool CheckAllAsync();

    // Asynchronous update apply:
    // - Direct mode (Trainer): downloads .new, verifies SHA-256 & PE magic, launches self-replace
    //   helper script, sets shouldExitForSelfUpdate=true & phase=RestartRequired.
    // - Direct mode (ZhPatch): blocks if game is running, downloads & verifies SHA-256 of all files,
    //   backs up existing files to .bak, atomically replaces them, writes nrfw_zh_version.json.
    // - ExternalLink mode: opens externalUrl in default browser via ShellExecuteW (HTTPS/HTTP only).
    bool ApplyUpdateAsync(UpdateChannel channel);

    // Opens the channel's domestic externalUrl (Quark Drive) in the default browser (http/https only).
    bool OpenExternalDownloadLink(UpdateChannel channel);

    // Opens the channel's overseas githubUrl (GitHub Releases) in the default browser (http/https only).
    bool OpenGitHubReleaseLink(UpdateChannel channel);

    // Sends WM_KEYDOWN/WM_KEYUP VK_F9 to running NoRestForTheWicked.exe so nrfw_zh hot-reloads
    // runtime_patch_delta.json in-game without restarting or stealing focus.
    bool TriggerZhPatchHotReload(std::wstring* outMessage = nullptr);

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
