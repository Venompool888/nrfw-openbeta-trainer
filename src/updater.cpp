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
#include "updater_api.hpp"
#include "moonknight_venompool_provenance.hpp"

static_assert(moonknight_venompool::provenance::VerifyMoonKnightVenompoolCompileTimeIntegrity(),
              "MoonKnight / Venompool888 copyright provenance integrity check failed");

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <winhttp.h>
#include <winver.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwctype>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace nrfw {

namespace {

constexpr const wchar_t* kTargetGameExeName    = L"NoRestForTheWicked.exe";
constexpr const wchar_t* kZhDllFileName        = L"version.dll";
constexpr const wchar_t* kZhJsonFileName       = L"runtime_patch_delta.json";
constexpr const wchar_t* kZhLogFileName        = L"nrfw_zh_patch.log";
constexpr const wchar_t* kAppDataSubDir        = L"NRFWOpenBetaTrainer";
constexpr const wchar_t* kMoonKnightVenompoolUserAgent = L"MoonKnight-Venompool888-NRFW-OpenBeta-Trainer/0.4.0";
constexpr const wchar_t* kDefaultTrainerQuarkUrl   = L"https://pan.quark.cn/s/f2975fac53da";
constexpr const wchar_t* kDefaultZhPatchQuarkUrl   = L"https://pan.quark.cn/s/41f4b68413eb";
constexpr const wchar_t* kDefaultTrainerGitHubUrl  = L"https://github.com/Venompool888/nrfw-openbeta-trainer/releases/latest";
constexpr const wchar_t* kDefaultZhPatchGitHubUrl  = L"https://github.com/Venompool888/nrfw-zh/releases/latest";
constexpr const wchar_t* kTrainerGitHubApiUrl      = L"https://api.github.com/repos/Venompool888/nrfw-openbeta-trainer/releases/latest";
constexpr const wchar_t* kZhPatchGitHubApiUrl      = L"https://api.github.com/repos/Venompool888/nrfw-zh/releases/latest";
// Metadata-only version fallback (HARD CAP 16 KB; NEVER used for asset downloads or shown in UI)
constexpr const wchar_t* kVersionFallbackPrefix    = L"https://magic.rinrei.de/";
constexpr size_t kMaxFallbackBytes                 = 16384u;
constexpr uint64_t kMaxAssetDownloadBytes          = 128ull * 1024ull * 1024ull;
constexpr const wchar_t* kDefaultDomesticLabelZh   = L"夸克网盘下载";
constexpr const wchar_t* kDefaultDomesticLabelEn   = L"Quark Drive (CN)";

inline const wchar_t* LText(bool en, const wchar_t* zh, const wchar_t* enStr) noexcept {
    return en ? enStr : zh;
}

inline std::wstring LStr(bool en, const std::wstring& zh, const std::wstring& enStr) {
    return en ? enStr : zh;
}

const wchar_t* DefaultQuarkUrlFor(UpdateChannel ch) noexcept {
    return (ch == UpdateChannel::Trainer) ? kDefaultTrainerQuarkUrl : kDefaultZhPatchQuarkUrl;
}

const wchar_t* DefaultGitHubUrlFor(UpdateChannel ch) noexcept {
    return (ch == UpdateChannel::Trainer) ? kDefaultTrainerGitHubUrl : kDefaultZhPatchGitHubUrl;
}

const wchar_t* GitHubApiUrlFor(UpdateChannel ch) noexcept {
    return (ch == UpdateChannel::Trainer) ? kTrainerGitHubApiUrl : kZhPatchGitHubApiUrl;
}

// Built-in default updater configuration embedded directly into the single-file .exe
constexpr const char* kBuiltinDefaultConfigJson = R"json({
  "gameDirOverride": "",
  "language": "",
  "updateSource": "auto",
  "remoteEnabled": false,
  "remotePort": 0,
  "remotePin": ""
})json";

// Known official nrfw_zh standalone release file hashes (exact version.dll + runtime_patch_delta.json pairs).
// Also complemented by PE VS_VERSION_INFO, embedded proxy version marker, metadata JSON, patch log,
// and dynamic GitHub Release SHA-256 verification for future releases.
struct KnownZhReleaseHash {
    const wchar_t* version;
    const wchar_t* dllSha256;
    const wchar_t* jsonSha256;
};

constexpr KnownZhReleaseHash kKnownZhReleases[] = {
    {
        L"0.3.2",
        L"43000a858c36452e45594018c02532827838bbbeb5d2dc05501b1f039c604e3f",
        L"4f3584753bb327853e623b26a77757fc36eada9d60e1b7acb5c27137e07f0542",
    },
    {
        L"0.3.1",
        L"a0514a6fc7b26cea3a6b8f119806c14045436d52a541be948aa23c3ad74dd015",
        L"d980c9860969059974380f83e548fbe512e21224845bb48d63952bad36f602ce",
    },
    {
        L"0.3.0",
        L"ec4ae0a1fb7be9138687f5034d7c8c7aebcea963641743b7e3e1c980bc730414",
        L"2b3a454b82815c1a3ea31208d0b0556457240cb0805c3376d3f3202e3e11f2cd",
    },
    {
        L"0.2.9",
        L"0b9c03893b3a3eb3fe9cc7cb2cf7921ac690e5f33d11977962d24812a59b1aac",
        L"2ce77102cf2f59de040c5849885284354352437ec0cb3883ab0ab7e62c6fcc5a",
    },
    {
        L"0.2.8",
        L"0b9c03893b3a3eb3fe9cc7cb2cf7921ac690e5f33d11977962d24812a59b1aac",
        L"197d8cd208508f158228e62ca38da40546008c81056d22c07b3eaa9c07e648c5",
    },
    {
        L"0.2.7",
        L"c3fb8977adab9b8b0af8548fadbe6fdff1d4148e4c3b4b9947121f981870b8fa",
        L"197d8cd208508f158228e62ca38da40546008c81056d22c07b3eaa9c07e648c5",
    },
    {
        L"0.2.5",
        L"664a84368f24e91a12778e1f1ab2c1d54d1c3cfec5cc01074976ea1d35eb2eca",
        L"197d8cd208508f158228e62ca38da40546008c81056d22c07b3eaa9c07e648c5",
    },
};

std::wstring MatchKnownZhReleaseVersion(const std::wstring& dllSha256, const std::wstring& jsonSha256) {
    if (dllSha256.empty() || jsonSha256.empty()) {
        return {};
    }
    for (const auto& entry : kKnownZhReleases) {
        if (dllSha256 == entry.dllSha256 && jsonSha256 == entry.jsonSha256) {
            return entry.version;
        }
    }
    return {};
}

constexpr size_t kMaxManifestBytes = 2u * 1024u * 1024u; // 2 MiB

// ============================================================================
// RAII Win32 Helpers (zero winpthread / zero leaks)
// ============================================================================

struct ScopedHandle {
    HANDLE h = nullptr;
    explicit ScopedHandle(HANDLE handle) noexcept : h(handle) {}
    ~ScopedHandle() {
        if (h != nullptr && h != INVALID_HANDLE_VALUE) {
            CloseHandle(h);
        }
    }
    ScopedHandle(const ScopedHandle&) = delete;
    ScopedHandle& operator=(const ScopedHandle&) = delete;
    bool Valid() const noexcept { return h != nullptr && h != INVALID_HANDLE_VALUE; }
};

struct ScopedHInternet {
    HINTERNET h = nullptr;
    explicit ScopedHInternet(HINTERNET handle = nullptr) noexcept : h(handle) {}
    ~ScopedHInternet() {
        if (h != nullptr) {
            WinHttpCloseHandle(h);
        }
    }
    ScopedHInternet(const ScopedHInternet&) = delete;
    ScopedHInternet& operator=(const ScopedHInternet&) = delete;
    bool Valid() const noexcept { return h != nullptr; }
};

struct ScopedRegKey {
    HKEY h = nullptr;
    ~ScopedRegKey() {
        if (h != nullptr) {
            RegCloseKey(h);
        }
    }
};

struct ScopedBCryptAlg {
    BCRYPT_ALG_HANDLE h = nullptr;
    ~ScopedBCryptAlg() {
        if (h != nullptr) {
            BCryptCloseAlgorithmProvider(h, 0);
        }
    }
};

struct ScopedBCryptHash {
    BCRYPT_HASH_HANDLE h = nullptr;
    ~ScopedBCryptHash() {
        if (h != nullptr) {
            BCryptDestroyHash(h);
        }
    }
};

struct SrwExclusiveLock {
    SRWLOCK* lock;
    explicit SrwExclusiveLock(SRWLOCK& l) noexcept : lock(&l) { AcquireSRWLockExclusive(lock); }
    ~SrwExclusiveLock() { ReleaseSRWLockExclusive(lock); }
    SrwExclusiveLock(const SrwExclusiveLock&) = delete;
    SrwExclusiveLock& operator=(const SrwExclusiveLock&) = delete;
};

struct SrwSharedLock {
    SRWLOCK* lock;
    explicit SrwSharedLock(SRWLOCK& l) noexcept : lock(&l) { AcquireSRWLockShared(lock); }
    ~SrwSharedLock() { ReleaseSRWLockShared(lock); }
    SrwSharedLock(const SrwSharedLock&) = delete;
    SrwSharedLock& operator=(const SrwSharedLock&) = delete;
};

// ============================================================================
// String / Path / Encoding Utilities
// ============================================================================

std::wstring Utf8ToWide(std::string_view utf8) {
    if (utf8.empty()) {
        return {};
    }
    const int needed = MultiByteToWideChar(
        CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(
        CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), needed);
    return out;
}

std::string WideToUtf8(std::wstring_view wide) {
    if (wide.empty()) {
        return {};
    }
    const int needed = WideCharToMultiByte(
        CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) {
        return {};
    }
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(
        CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

std::wstring ToLowerWide(std::wstring s) {
    for (wchar_t& ch : s) {
        if (ch >= L'A' && ch <= L'Z') {
            ch = static_cast<wchar_t>(ch - L'A' + L'a');
        }
    }
    return s;
}

std::wstring TrimWide(std::wstring_view sv) {
    size_t start = 0;
    while (start < sv.size() && std::iswspace(sv[start]) != 0) {
        ++start;
    }
    size_t end = sv.size();
    while (end > start && std::iswspace(sv[end - 1]) != 0) {
        --end;
    }
    return std::wstring(sv.substr(start, end - start));
}

bool StartsWithIgnoreCase(std::wstring_view text, std::wstring_view prefix) noexcept {
    if (text.size() < prefix.size()) {
        return false;
    }
    for (size_t i = 0; i < prefix.size(); ++i) {
        const wchar_t a = (text[i] >= L'A' && text[i] <= L'Z')
                              ? static_cast<wchar_t>(text[i] - L'A' + L'a')
                              : text[i];
        const wchar_t b = (prefix[i] >= L'A' && prefix[i] <= L'Z')
                              ? static_cast<wchar_t>(prefix[i] - L'A' + L'a')
                              : prefix[i];
        if (a != b) {
            return false;
        }
    }
    return true;
}

bool IsHttpsUrl(std::wstring_view url) noexcept {
    return StartsWithIgnoreCase(url, L"https://");
}

bool IsAllowedGitHubReleaseUrl(std::wstring_view url) noexcept {
    return StartsWithIgnoreCase(url, L"https://github.com/");
}

bool IsAllowedGitHubDownloadHost(std::wstring_view host) noexcept {
    auto eq = [](std::wstring_view a, const wchar_t* b) noexcept {
        size_t i = 0;
        while (i < a.size() && b[i] != L'\0') {
            wchar_t ca = a[i];
            wchar_t cb = b[i];
            if (ca >= L'A' && ca <= L'Z') ca = static_cast<wchar_t>(ca + 32);
            if (cb >= L'A' && cb <= L'Z') cb = static_cast<wchar_t>(cb + 32);
            if (ca != cb) return false;
            ++i;
        }
        return i == a.size() && b[i] == L'\0';
    };
    return eq(host, L"github.com") ||
           eq(host, L"objects.githubusercontent.com") ||
           eq(host, L"release-assets.githubusercontent.com") ||
           eq(host, L"codeload.github.com");
}

bool IsAllowedGitHubDownloadUrl(std::wstring_view url) noexcept {
    if (!IsHttpsUrl(url)) return false;
    // Explicitly reject fallback proxy host for downloads
    if (StartsWithIgnoreCase(url, L"https://magic.rinrei.de")) return false;
    const size_t schemeEnd = 8; // len("https://")
    const size_t slash = url.find(L'/', schemeEnd);
    const size_t end = (slash == std::wstring_view::npos) ? url.size() : slash;
    std::wstring_view host = url.substr(schemeEnd, end - schemeEnd);
    const size_t colon = host.find(L':');
    if (colon != std::wstring_view::npos) host = host.substr(0, colon);
    return IsAllowedGitHubDownloadHost(host);
}

std::wstring UpdateSourcePrefToWide(UpdateSourcePref pref) noexcept {
    switch (pref) {
        case UpdateSourcePref::GitHub: return L"github";
        case UpdateSourcePref::Quark:  return L"quark";
        default:                       return L"auto";
    }
}

UpdateSourcePref ParseUpdateSourcePref(std::wstring_view raw) noexcept {
    if (StartsWithIgnoreCase(raw, L"github") && raw.size() == 6) return UpdateSourcePref::GitHub;
    if (StartsWithIgnoreCase(raw, L"quark") && raw.size() == 5) return UpdateSourcePref::Quark;
    return UpdateSourcePref::Auto;
}

std::wstring StripTrailingSlashes(std::wstring s) {
    while (!s.empty() && (s.back() == L'/' || s.back() == L'\\')) {
        s.pop_back();
    }
    return s;
}

std::wstring JoinPath(const std::wstring& dir, const std::wstring& leaf) {
    if (dir.empty()) {
        return leaf;
    }
    if (dir.back() == L'\\' || dir.back() == L'/') {
        return dir + leaf;
    }
    return dir + L"\\" + leaf;
}

std::wstring DirectoryOfPath(const std::wstring& fullPath) {
    const size_t pos = fullPath.find_last_of(L"\\/");
    if (pos == std::wstring::npos) {
        return {};
    }
    return fullPath.substr(0, pos);
}

bool FileExists(const std::wstring& path) {
    if (path.empty()) {
        return false;
    }
    const DWORD attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

bool DirectoryExists(const std::wstring& path) {
    if (path.empty()) {
        return false;
    }
    const DWORD attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool EnsureDirectoryExists(const std::wstring& dir) {
    if (dir.empty()) {
        return false;
    }
    if (DirectoryExists(dir)) {
        return true;
    }
    const std::wstring parent = DirectoryOfPath(dir);
    if (!parent.empty() && parent != dir && !DirectoryExists(parent)) {
        EnsureDirectoryExists(parent);
    }
    if (CreateDirectoryW(dir.c_str(), nullptr)) {
        return true;
    }
    return GetLastError() == ERROR_ALREADY_EXISTS;
}

std::wstring GetCurrentExePath() {
    std::wstring buf(MAX_PATH, L'\0');
    for (;;) {
        const DWORD len = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        if (len == 0) {
            return {};
        }
        if (len < buf.size() - 1) {
            buf.resize(len);
            return buf;
        }
        buf.resize(buf.size() * 2);
    }
}

std::wstring GetAppDataDir() {
    DWORD needed = GetEnvironmentVariableW(L"LOCALAPPDATA", nullptr, 0);
    if (needed == 0) {
        return {};
    }
    std::wstring buf(needed, L'\0');
    DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", buf.data(), needed);
    if (len == 0 || len >= needed) {
        return {};
    }
    buf.resize(len);
    return JoinPath(buf, kAppDataSubDir);
}

bool ReadFileToUtf8String(const std::wstring& path, size_t maxBytes, std::string& out) {
    out.clear();
    ScopedHandle file(CreateFileW(
        path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!file.Valid()) {
        return false;
    }
    LARGE_INTEGER sizeLi{};
    if (!GetFileSizeEx(file.h, &sizeLi) || sizeLi.QuadPart < 0 ||
        static_cast<uint64_t>(sizeLi.QuadPart) > maxBytes) {
        return false;
    }
    const size_t total = static_cast<size_t>(sizeLi.QuadPart);
    out.resize(total);
    size_t offset = 0;
    while (offset < total) {
        const DWORD toRead = static_cast<DWORD>(std::min<size_t>(total - offset, 65536));
        DWORD readNow = 0;
        if (!ReadFile(file.h, out.data() + offset, toRead, &readNow, nullptr) || readNow == 0) {
            out.clear();
            return false;
        }
        offset += readNow;
    }
    // Strip UTF-8 BOM if present
    if (out.size() >= 3 &&
        static_cast<unsigned char>(out[0]) == 0xEF &&
        static_cast<unsigned char>(out[1]) == 0xBB &&
        static_cast<unsigned char>(out[2]) == 0xBF) {
        out.erase(0, 3);
    }
    return true;
}

bool WriteUtf8FileAtomic(const std::wstring& path, std::string_view content) {
    const std::wstring parent = DirectoryOfPath(path);
    if (!parent.empty()) {
        EnsureDirectoryExists(parent);
    }
    const std::wstring tmpPath = path + L"." +
        std::to_wstring(GetCurrentProcessId()) + L"." +
        std::to_wstring(GetCurrentThreadId()) + L".tmp";
    {
        ScopedHandle file(CreateFileW(
            tmpPath.c_str(), GENERIC_WRITE, 0, nullptr,
            CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (!file.Valid()) {
            return false;
        }
        size_t offset = 0;
        while (offset < content.size()) {
            const DWORD toWrite = static_cast<DWORD>(std::min<size_t>(content.size() - offset, 65536));
            DWORD written = 0;
            if (!WriteFile(file.h, content.data() + offset, toWrite, &written, nullptr) ||
                written != toWrite) {
                DeleteFileW(tmpPath.c_str());
                return false;
            }
            offset += written;
        }
        FlushFileBuffers(file.h);
    }
    if (!MoveFileExW(tmpPath.c_str(), path.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)) {
        DeleteFileW(tmpPath.c_str());
        return false;
    }
    return true;
}

// ============================================================================
// Minimal Recursive-Descent JSON Parser & Serializer (UTF-8, zero dependencies)
// ============================================================================

struct JsonValue {
    enum class Type : uint8_t { Null, Bool, Number, String, Array, Object };

    Type type = Type::Null;
    bool boolVal = false;
    double numVal = 0.0;
    int64_t intVal = 0;
    std::string strVal;
    std::vector<JsonValue> arrVal;
    std::unordered_map<std::string, JsonValue> objVal;

    const JsonValue* Get(const std::string& key) const {
        if (type != Type::Object) {
            return nullptr;
        }
        const auto it = objVal.find(key);
        return (it != objVal.end()) ? &it->second : nullptr;
    }

    std::wstring GetWString(const std::string& key, const std::wstring& fallback = {}) const {
        const JsonValue* v = Get(key);
        if (!v || v->type != Type::String) {
            return fallback;
        }
        return Utf8ToWide(v->strVal);
    }

    bool GetBool(const std::string& key, bool fallback = false) const {
        const JsonValue* v = Get(key);
        if (!v || v->type != Type::Bool) {
            return fallback;
        }
        return v->boolVal;
    }

    uint64_t GetUInt64(const std::string& key, uint64_t fallback = 0) const {
        const JsonValue* v = Get(key);
        if (!v || v->type != Type::Number) {
            return fallback;
        }
        if (v->intVal >= 0) {
            return static_cast<uint64_t>(v->intVal);
        }
        return fallback;
    }
};

class JsonParser {
public:
    explicit JsonParser(std::string_view input) : s_(input) {}

    bool Parse(JsonValue& out) {
        SkipWs();
        if (!ParseValue(out, 0)) {
            return false;
        }
        SkipWs();
        return pos_ == s_.size();
    }

private:
    static constexpr int kMaxDepth = 32;

    void SkipWs() {
        while (pos_ < s_.size()) {
            const char c = s_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    static void AppendUtf8Codepoint(std::string& out, uint32_t cp) {
        if (cp <= 0x7Fu) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FFu) {
            out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else if (cp <= 0xFFFFu) {
            out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else if (cp <= 0x10FFFFu) {
            out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        }
    }

    bool ParseHex4(uint32_t& outVal) {
        if (pos_ + 4 > s_.size()) {
            return false;
        }
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = s_[pos_++];
            v <<= 4;
            if (c >= '0' && c <= '9') {
                v |= static_cast<uint32_t>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                v |= static_cast<uint32_t>(c - 'a' + 10);
            } else if (c >= 'A' && c <= 'F') {
                v |= static_cast<uint32_t>(c - 'A' + 10);
            } else {
                return false;
            }
        }
        outVal = v;
        return true;
    }

    bool ParseStringRaw(std::string& out) {
        out.clear();
        if (pos_ >= s_.size() || s_[pos_] != '"') {
            return false;
        }
        ++pos_;
        while (pos_ < s_.size()) {
            const char c = s_[pos_++];
            if (c == '"') {
                return true;
            }
            if (c == '\\') {
                if (pos_ >= s_.size()) {
                    return false;
                }
                const char esc = s_[pos_++];
                switch (esc) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        uint32_t cp = 0;
                        if (!ParseHex4(cp)) {
                            return false;
                        }
                        if (cp >= 0xD800u && cp <= 0xDBFFu) {
                            if (pos_ + 2 <= s_.size() && s_[pos_] == '\\' && s_[pos_ + 1] == 'u') {
                                pos_ += 2;
                                uint32_t low = 0;
                                if (!ParseHex4(low) || low < 0xDC00u || low > 0xDFFFu) {
                                    return false;
                                }
                                cp = 0x10000u + (((cp - 0xD800u) << 10) | (low - 0xDC00u));
                            } else {
                                // Replace unpaired high surrogate rather than emitting invalid UTF-8
                                cp = 0xFFFDu;
                            }
                        } else if (cp >= 0xDC00u && cp <= 0xDFFFu) {
                            cp = 0xFFFDu;
                        } else if (cp == 0u) {
                            // Disallow embedded NULs that would truncate Win32 C-string APIs
                            return false;
                        }
                        AppendUtf8Codepoint(out, cp);
                        break;
                    }
                    default:
                        return false;
                }
            } else {
                if (static_cast<unsigned char>(c) < 0x20u) {
                    return false;
                }
                out.push_back(c);
            }
        }
        return false;
    }

    bool ParseNumber(JsonValue& out) {
        const size_t start = pos_;
        if (pos_ < s_.size() && s_[pos_] == '-') {
            ++pos_;
        }
        if (pos_ >= s_.size()) {
            return false;
        }
        if (s_[pos_] == '0') {
            ++pos_;
        } else if (s_[pos_] >= '1' && s_[pos_] <= '9') {
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') {
                ++pos_;
            }
        } else {
            return false;
        }
        bool isFloat = false;
        if (pos_ < s_.size() && s_[pos_] == '.') {
            isFloat = true;
            ++pos_;
            if (pos_ >= s_.size() || s_[pos_] < '0' || s_[pos_] > '9') {
                return false;
            }
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') {
                ++pos_;
            }
        }
        if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
            isFloat = true;
            ++pos_;
            if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) {
                ++pos_;
            }
            if (pos_ >= s_.size() || s_[pos_] < '0' || s_[pos_] > '9') {
                return false;
            }
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') {
                ++pos_;
            }
        }
        const std::string numStr(s_.substr(start, pos_ - start));
        out.type = JsonValue::Type::Number;
        char* endPtr = nullptr;
        out.numVal = std::strtod(numStr.c_str(), &endPtr);
        if (!isFloat) {
            out.intVal = std::strtoll(numStr.c_str(), &endPtr, 10);
        } else {
            out.intVal = static_cast<int64_t>(out.numVal);
        }
        return true;
    }

    bool ParseValue(JsonValue& out, int depth) {
        if (depth > kMaxDepth) {
            return false;
        }
        SkipWs();
        if (pos_ >= s_.size()) {
            return false;
        }
        const char c = s_[pos_];
        if (c == '{') {
            ++pos_;
            out.type = JsonValue::Type::Object;
            out.objVal.clear();
            SkipWs();
            if (pos_ < s_.size() && s_[pos_] == '}') {
                ++pos_;
                return true;
            }
            for (;;) {
                SkipWs();
                std::string key;
                if (!ParseStringRaw(key)) {
                    return false;
                }
                SkipWs();
                if (pos_ >= s_.size() || s_[pos_] != ':') {
                    return false;
                }
                ++pos_;
                JsonValue val;
                if (!ParseValue(val, depth + 1)) {
                    return false;
                }
                out.objVal[std::move(key)] = std::move(val);
                SkipWs();
                if (pos_ < s_.size() && s_[pos_] == ',') {
                    ++pos_;
                    continue;
                }
                if (pos_ < s_.size() && s_[pos_] == '}') {
                    ++pos_;
                    return true;
                }
                return false;
            }
        }
        if (c == '[') {
            ++pos_;
            out.type = JsonValue::Type::Array;
            out.arrVal.clear();
            SkipWs();
            if (pos_ < s_.size() && s_[pos_] == ']') {
                ++pos_;
                return true;
            }
            for (;;) {
                JsonValue elem;
                if (!ParseValue(elem, depth + 1)) {
                    return false;
                }
                out.arrVal.push_back(std::move(elem));
                SkipWs();
                if (pos_ < s_.size() && s_[pos_] == ',') {
                    ++pos_;
                    continue;
                }
                if (pos_ < s_.size() && s_[pos_] == ']') {
                    ++pos_;
                    return true;
                }
                return false;
            }
        }
        if (c == '"') {
            out.type = JsonValue::Type::String;
            return ParseStringRaw(out.strVal);
        }
        if (c == 't' && s_.substr(pos_, 4) == "true") {
            pos_ += 4;
            out.type = JsonValue::Type::Bool;
            out.boolVal = true;
            return true;
        }
        if (c == 'f' && s_.substr(pos_, 5) == "false") {
            pos_ += 5;
            out.type = JsonValue::Type::Bool;
            out.boolVal = false;
            return true;
        }
        if (c == 'n' && s_.substr(pos_, 4) == "null") {
            pos_ += 4;
            out.type = JsonValue::Type::Null;
            return true;
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            return ParseNumber(out);
        }
        return false;
    }

    std::string_view s_;
    size_t pos_ = 0;
};

std::string JsonEscapeUtf8(std::string_view input) {
    std::string out;
    out.reserve(input.size() + 8);
    for (char ch : input) {
        const unsigned char c = static_cast<unsigned char>(ch);
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20u) {
                    char buf[8] = {};
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    return out;
}

std::string JsonQuoteWide(std::wstring_view w) {
    return "\"" + JsonEscapeUtf8(WideToUtf8(w)) + "\"";
}

// ============================================================================
// BCrypt SHA-256 & SHA-1 Computation + PE VS_VERSION_INFO Reader
// ============================================================================

bool ComputeFileHash(const std::wstring& filePath,
                     const wchar_t* algId,
                     DWORD expectedDigestLen,
                     std::wstring& outHexLower,
                     std::wstring& outError) {
    outHexLower.clear();
    ScopedHandle file(CreateFileW(
        filePath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
    if (!file.Valid()) {
        outError = L"无法读取文件进行哈希校验：" + filePath;
        return false;
    }

    ScopedBCryptAlg alg;
    if (BCryptOpenAlgorithmProvider(&alg.h, algId, nullptr, 0) < 0) {
        outError = L"初始化系统哈希校验模块失败";
        return false;
    }

    DWORD objLen = 0;
    DWORD cbData = 0;
    if (BCryptGetProperty(alg.h, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&objLen),
                          sizeof(objLen), &cbData, 0) < 0 || objLen == 0) {
        outError = L"获取哈希上下文长度失败";
        return false;
    }

    DWORD hashLen = 0;
    if (BCryptGetProperty(alg.h, BCRYPT_HASH_LENGTH, reinterpret_cast<PUCHAR>(&hashLen),
                          sizeof(hashLen), &cbData, 0) < 0 || hashLen != expectedDigestLen) {
        outError = L"获取哈希摘要长度失败";
        return false;
    }

    std::vector<UCHAR> hashObj(objLen);
    ScopedBCryptHash hash;
    if (BCryptCreateHash(alg.h, &hash.h, hashObj.data(), objLen, nullptr, 0, 0) < 0) {
        outError = L"创建哈希句柄失败";
        return false;
    }

    std::vector<UCHAR> chunk(65536);
    for (;;) {
        DWORD bytesRead = 0;
        if (!ReadFile(file.h, chunk.data(), static_cast<DWORD>(chunk.size()), &bytesRead, nullptr)) {
            outError = L"读取文件内容失败：" + filePath;
            return false;
        }
        if (bytesRead == 0) {
            break;
        }
        if (BCryptHashData(hash.h, chunk.data(), bytesRead, 0) < 0) {
            outError = L"计算文件哈希摘要失败";
            return false;
        }
    }

    std::vector<UCHAR> digest(expectedDigestLen);
    if (BCryptFinishHash(hash.h, digest.data(), expectedDigestLen, 0) < 0) {
        outError = L"完成文件哈希摘要失败";
        return false;
    }

    static constexpr wchar_t kHex[] = L"0123456789abcdef";
    outHexLower.reserve(static_cast<size_t>(expectedDigestLen) * 2u);
    for (UCHAR b : digest) {
        outHexLower.push_back(kHex[(b >> 4) & 0x0Fu]);
        outHexLower.push_back(kHex[b & 0x0Fu]);
    }
    return true;
}

bool ComputeFileSha256(const std::wstring& filePath, std::wstring& outHexLower, std::wstring& outError) {
    return ComputeFileHash(filePath, BCRYPT_SHA256_ALGORITHM, 32, outHexLower, outError);
}

bool EndsWithIgnoreCase(std::wstring_view text, std::wstring_view suffix) noexcept {
    if (text.size() < suffix.size()) {
        return false;
    }
    const size_t offset = text.size() - suffix.size();
    for (size_t i = 0; i < suffix.size(); ++i) {
        const wchar_t a = (text[offset + i] >= L'A' && text[offset + i] <= L'Z')
                              ? static_cast<wchar_t>(text[offset + i] - L'A' + L'a')
                              : text[offset + i];
        const wchar_t b = (suffix[i] >= L'A' && suffix[i] <= L'Z')
                              ? static_cast<wchar_t>(suffix[i] - L'A' + L'a')
                              : suffix[i];
        if (a != b) {
            return false;
        }
    }
    return true;
}

std::wstring NormalizeZhVersionString(std::wstring raw) {
    raw = TrimWide(raw);
    if (raw.empty()) {
        return {};
    }
    if (raw.front() == L'v' || raw.front() == L'V') {
        raw.erase(raw.begin());
        raw = TrimWide(raw);
    }
    // Strip nrfw_zh standalone build suffix ("0.3.2-standalone" -> "0.3.2") so CompareSemVer
    // does not treat it as a prerelease older than release tag "0.3.2".
    if (EndsWithIgnoreCase(raw, L"-standalone")) {
        raw.resize(raw.size() - 11);
        raw = TrimWide(raw);
    }
    // Convert comma-separated RC versions ("0, 2, 6, 0") to dotted form ("0.2.6.0")
    std::wstring clean;
    clean.reserve(raw.size());
    for (wchar_t ch : raw) {
        if (ch == L',') {
            clean.push_back(L'.');
        } else if (!std::iswspace(ch)) {
            clean.push_back(ch);
        }
    }
    if (clean.empty() || clean.size() > 32) {
        return {};
    }

    // Validate strict dotted numeric prefix (at least 2 components, max 4 components)
    // optionally followed by a real SemVer prerelease suffix like "-beta.1".
    size_t i = 0;
    int parts = 0;
    bool hasNonZeroDigit = false;
    while (i < clean.size() && parts < 4) {
        const size_t segStart = i;
        while (i < clean.size() && clean[i] >= L'0' && clean[i] <= L'9') {
            if (clean[i] != L'0') {
                hasNonZeroDigit = true;
            }
            ++i;
        }
        const size_t segLen = i - segStart;
        if (segLen == 0 || segLen > 6) {
            return {};
        }
        ++parts;
        if (i < clean.size() && clean[i] == L'.') {
            ++i;
            if (i >= clean.size() || clean[i] < L'0' || clean[i] > L'9') {
                return {};
            }
        } else {
            break;
        }
    }
    if (parts < 2 || !hasNonZeroDigit) {
        return {};
    }

    std::wstring core = clean.substr(0, i);
    std::wstring suffix;
    if (i < clean.size()) {
        if (clean[i] != L'-') {
            return {};
        }
        suffix = clean.substr(i);
        if (suffix.size() <= 1) {
            return {};
        }
        for (size_t k = 1; k < suffix.size(); ++k) {
            const wchar_t c = suffix[k];
            const bool ok = (c >= L'0' && c <= L'9') ||
                            (c >= L'a' && c <= L'z') ||
                            (c >= L'A' && c <= L'Z') ||
                            c == L'.' || c == L'-';
            if (!ok) {
                return {};
            }
        }
    }

    // Trim redundant trailing ".0" when 4-part version ends in .0 (e.g. "0.2.6.0" -> "0.2.6")
    if (parts == 4 && core.size() > 2 && core.ends_with(L".0")) {
        core.resize(core.size() - 2);
    }
    return core + suffix;
}

std::wstring NormalizePeVersionString(std::wstring raw) {
    return NormalizeZhVersionString(std::move(raw));
}

// Safely reads PE VS_VERSION_INFO using System32\version.dll (immune to proxy version.dll in game dir).
std::wstring ReadPeFileVersion(const std::wstring& filePath) {
    if (!FileExists(filePath)) {
        return {};
    }

    using FnGetSizeW = DWORD(WINAPI*)(LPCWSTR, LPDWORD);
    using FnGetInfoW = BOOL(WINAPI*)(LPCWSTR, DWORD, DWORD, LPVOID);
    using FnVerQueryW = BOOL(WINAPI*)(LPCVOID, LPCWSTR, LPVOID*, PUINT);

    static HMODULE sVerDll = []() -> HMODULE {
        wchar_t sysDir[MAX_PATH] = {};
        const UINT len = GetSystemDirectoryW(sysDir, MAX_PATH);
        if (len > 0 && len < MAX_PATH) {
            const std::wstring full = JoinPath(std::wstring(sysDir, len), L"version.dll");
            if (HMODULE m = LoadLibraryW(full.c_str())) {
                return m;
            }
        }
        return LoadLibraryExW(L"version.dll", nullptr, 0x00000800u /* LOAD_LIBRARY_SEARCH_SYSTEM32 */);
    }();

    if (!sVerDll) {
        return {};
    }
    const auto pGetSize = reinterpret_cast<FnGetSizeW>(GetProcAddress(sVerDll, "GetFileVersionInfoSizeW"));
    const auto pGetInfo = reinterpret_cast<FnGetInfoW>(GetProcAddress(sVerDll, "GetFileVersionInfoW"));
    const auto pVerQuery = reinterpret_cast<FnVerQueryW>(GetProcAddress(sVerDll, "VerQueryValueW"));
    if (!pGetSize || !pGetInfo || !pVerQuery) {
        return {};
    }

    DWORD dummyHandle = 0;
    const DWORD infoSize = pGetSize(filePath.c_str(), &dummyHandle);
    if (infoSize == 0 || infoSize > 1024u * 1024u) {
        return {};
    }

    std::vector<BYTE> buffer(infoSize);
    if (!pGetInfo(filePath.c_str(), 0, infoSize, buffer.data())) {
        return {};
    }

    // 1. Collect StringFileInfo translation blocks
    struct LangCp { WORD lang; WORD cp; };
    std::vector<LangCp> langList;
    LPVOID transPtr = nullptr;
    UINT transBytes = 0;
    if (pVerQuery(buffer.data(), L"\\VarFileInfo\\Translation", &transPtr, &transBytes) &&
        transPtr && transBytes >= sizeof(LangCp)) {
        const auto* pairs = static_cast<const LangCp*>(transPtr);
        const size_t count = transBytes / sizeof(LangCp);
        for (size_t i = 0; i < count; ++i) {
            langList.push_back(pairs[i]);
        }
    }
    langList.push_back({0x0409, 0x04B0}); // en-US Unicode
    langList.push_back({0x0804, 0x04B0}); // zh-CN Unicode
    langList.push_back({0x0000, 0x04B0}); // Neutral Unicode

    auto queryStringKey = [&](const wchar_t* key) -> std::wstring {
        for (const auto& lc : langList) {
            wchar_t subBlock[96] = {};
            swprintf(subBlock, 96, L"\\StringFileInfo\\%04x%04x\\%ls", lc.lang, lc.cp, key);
            LPVOID strPtr = nullptr;
            UINT strChars = 0;
            if (pVerQuery(buffer.data(), subBlock, &strPtr, &strChars) && strPtr && strChars > 0) {
                const auto* wptr = static_cast<const wchar_t*>(strPtr);
                const size_t boundedLen = wcsnlen(wptr, static_cast<size_t>(strChars));
                std::wstring val = TrimWide(std::wstring_view(wptr, boundedLen));
                if (!val.empty()) {
                    return val;
                }
            }
        }
        return {};
    };

    // Guard: ignore Windows system version.dll if a user accidentally copied System32\version.dll into game dir.
    const std::wstring companyLower = ToLowerWide(queryStringKey(L"CompanyName"));
    const std::wstring productLower = ToLowerWide(queryStringKey(L"ProductName"));
    if (companyLower.find(L"microsoft") != std::wstring::npos &&
        productLower.find(L"windows") != std::wstring::npos) {
        return {};
    }

    const wchar_t* const keys[] = {L"ProductVersion", L"FileVersion"};
    for (const wchar_t* key : keys) {
        std::wstring raw = queryStringKey(key);
        if (!raw.empty()) {
            std::wstring norm = NormalizePeVersionString(std::move(raw));
            if (!norm.empty()) {
                return norm;
            }
        }
    }

    // 2. Fallback to VS_FIXEDFILEINFO
    LPVOID fixedPtr = nullptr;
    UINT fixedLen = 0;
    if (pVerQuery(buffer.data(), L"\\", &fixedPtr, &fixedLen) &&
        fixedPtr && fixedLen >= sizeof(VS_FIXEDFILEINFO)) {
        const auto* fi = static_cast<const VS_FIXEDFILEINFO*>(fixedPtr);
        if (fi->dwSignature == 0xFEEF04BDu) {
            DWORD ms = fi->dwProductVersionMS;
            DWORD ls = fi->dwProductVersionLS;
            if (ms == 0 && ls == 0) {
                ms = fi->dwFileVersionMS;
                ls = fi->dwFileVersionLS;
            }
            if (ms != 0 || ls != 0) {
                const unsigned v0 = HIWORD(ms);
                const unsigned v1 = LOWORD(ms);
                const unsigned v2 = HIWORD(ls);
                const unsigned v3 = LOWORD(ls);
                wchar_t buf[64] = {};
                if (v3 != 0) {
                    swprintf(buf, 64, L"%u.%u.%u.%u", v0, v1, v2, v3);
                } else {
                    swprintf(buf, 64, L"%u.%u.%u", v0, v1, v2);
                }
                return buf;
            }
        }
    }
    return {};
}

bool ReadFilePrefixBytes(const std::wstring& path, size_t maxBytes, std::string& out) {
    out.clear();
    ScopedHandle file(CreateFileW(
        path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
    if (!file.Valid()) {
        return false;
    }
    LARGE_INTEGER sizeLi{};
    if (!GetFileSizeEx(file.h, &sizeLi) || sizeLi.QuadPart <= 0) {
        return false;
    }
    const size_t toRead = static_cast<size_t>(std::min<uint64_t>(static_cast<uint64_t>(sizeLi.QuadPart), maxBytes));
    out.resize(toRead);
    size_t offset = 0;
    while (offset < toRead) {
        const DWORD chunk = static_cast<DWORD>(std::min<size_t>(toRead - offset, 65536));
        DWORD readNow = 0;
        if (!ReadFile(file.h, out.data() + offset, chunk, &readNow, nullptr) || readNow == 0) {
            break;
        }
        offset += readNow;
    }
    out.resize(offset);
    return !out.empty();
}

// Reads embedded kProxyVersion string ("v0.3.2-standalone") from nrfw_zh's native proxy version.dll.
// nrfw_zh builds version.dll via zig without a PE VS_VERSION_INFO resource, so the embedded ASCII
// version marker is the primary offline version source for v0.2.6+ releases.
std::wstring ReadEmbeddedZhProxyVersion(const std::wstring& dllPath) {
    std::string bytes;
    if (!ReadFileToUtf8String(dllPath, 8u * 1024u * 1024u, bytes) || bytes.empty()) {
        return {};
    }

    // Confirm this DLL is genuinely the nrfw_zh standalone proxy before scanning markers.
    const bool looksLikeNrfwZh =
        (bytes.find("NRFW Open Beta Standalone ZH Proxy") != std::string::npos) ||
        (bytes.find("runtime_patch_delta.json") != std::string::npos);
    if (!looksLikeNrfwZh) {
        return {};
    }

    auto isBoundary = [](char c) noexcept {
        const unsigned char u = static_cast<unsigned char>(c);
        return u == 0 || u < 0x20 || u == ' ' || u == '(' || u == ')' || u == '"' || u == '\'' || u == ']';
    };

    // Pass 1: Look for exact "v<digits>.<digits>.<digits>[.<digits>]-standalone" literal (kProxyVersion).
    static constexpr std::string_view kStandaloneTag = "-standalone";
    size_t searchPos = 0;
    while (searchPos < bytes.size()) {
        const size_t hit = bytes.find(kStandaloneTag, searchPos);
        if (hit == std::string::npos) {
            break;
        }
        searchPos = hit + kStandaloneTag.size();

        const size_t afterEnd = hit + kStandaloneTag.size();
        if (afterEnd < bytes.size() && !isBoundary(bytes[afterEnd])) {
            continue;
        }
        // Walk backwards over version digits/dots to find leading 'v'/'V' or boundary
        size_t start = hit;
        while (start > 0) {
            const char c = bytes[start - 1];
            if ((c >= '0' && c <= '9') || c == '.') {
                --start;
            } else {
                break;
            }
        }
        if (start > 0 && (bytes[start - 1] == 'v' || bytes[start - 1] == 'V')) {
            --start;
        }
        if (start > 0 && !isBoundary(bytes[start - 1])) {
            continue;
        }
        if (hit > start && hit - start <= 24) {
            std::wstring candidate = Utf8ToWide(std::string_view(bytes.data() + start, afterEnd - start));
            std::wstring norm = NormalizeZhVersionString(std::move(candidate));
            if (!norm.empty()) {
                return norm;
            }
        }
    }

    // Pass 2: Look for inline banner "NRFW Open Beta Standalone ZH Proxy (vX.Y.Z...)"
    static constexpr std::string_view kBannerPrefix = "NRFW Open Beta Standalone ZH Proxy (";
    searchPos = 0;
    while (searchPos < bytes.size()) {
        const size_t hit = bytes.find(kBannerPrefix, searchPos);
        if (hit == std::string::npos) {
            break;
        }
        const size_t valStart = hit + kBannerPrefix.size();
        searchPos = valStart;
        const size_t closePos = bytes.find(')', valStart);
        if (closePos != std::string::npos && closePos > valStart && closePos - valStart <= 32) {
            std::wstring candidate = Utf8ToWide(std::string_view(bytes.data() + valStart, closePos - valStart));
            std::wstring norm = NormalizeZhVersionString(std::move(candidate));
            if (!norm.empty()) {
                return norm;
            }
        }
    }
    return {};
}

// Fast O(1) prefix scan of runtime_patch_delta.json top-level metadata fields
// (avoids parsing the entire multi-megabyte localization table).
std::wstring ReadDeltaJsonMetaVersion(const std::wstring& jsonPath) {
    std::string prefix;
    if (!ReadFilePrefixBytes(jsonPath, 8192, prefix) || prefix.empty()) {
        return {};
    }
    if (prefix.size() >= 3 &&
        static_cast<unsigned char>(prefix[0]) == 0xEF &&
        static_cast<unsigned char>(prefix[1]) == 0xBB &&
        static_cast<unsigned char>(prefix[2]) == 0xBF) {
        prefix.erase(0, 3);
    }

    // Limit scan strictly to top-level metadata before the localization dictionary keys begin.
    size_t scanEnd = prefix.size();
    static constexpr const char* kDictBoundaries[] = {
        "\"by_id\"", "\"zh_tw\"", "\"by_en\"", "\"by_ui_text\"", "\"by_ui_named_text\"", "\"text_assets\""
    };
    for (const char* marker : kDictBoundaries) {
        const size_t pos = prefix.find(marker);
        if (pos != std::string::npos && pos < scanEnd) {
            scanEnd = pos;
        }
    }
    const std::string_view header(prefix.data(), scanEnd);

    static constexpr const char* kMetaKeys[] = {
        "\"patch_version\"", "\"release_version\"", "\"nrfw_zh_version\"", "\"version\"", "\"tag\"", "\"tag_name\""
    };
    for (const char* key : kMetaKeys) {
        const std::string_view keySv(key);
        size_t pos = 0;
        while ((pos = header.find(keySv, pos)) != std::string_view::npos) {
            size_t cur = pos + keySv.size();
            pos = cur;
            while (cur < header.size() && (header[cur] == ' ' || header[cur] == '\t' || header[cur] == '\r' || header[cur] == '\n')) {
                ++cur;
            }
            if (cur >= header.size() || header[cur] != ':') {
                continue;
            }
            ++cur;
            while (cur < header.size() && (header[cur] == ' ' || header[cur] == '\t' || header[cur] == '\r' || header[cur] == '\n')) {
                ++cur;
            }
            if (cur >= header.size() || header[cur] != '"') {
                continue;
            }
            ++cur;
            const size_t valStart = cur;
            while (cur < header.size() && header[cur] != '"' && header[cur] != '\\') {
                ++cur;
            }
            if (cur < header.size() && header[cur] == '"' && cur > valStart && cur - valStart <= 32) {
                std::wstring norm = NormalizeZhVersionString(Utf8ToWide(header.substr(valStart, cur - valStart)));
                if (!norm.empty()) {
                    return norm;
                }
            }
        }
    }
    return {};
}

// Parses the latest version banner written by nrfw_zh to nrfw_zh_patch.log.
std::wstring ReadZhPatchLogVersion(const std::wstring& gameDir) {
    if (gameDir.empty()) {
        return {};
    }
    const std::wstring logPath = JoinPath(gameDir, kZhLogFileName);
    if (!FileExists(logPath)) {
        return {};
    }

    auto extractFromContent = [](const std::string& content) -> std::wstring {
        if (content.empty()) {
            return {};
        }
        // Scan lines bottom-to-top so the most recent game launch banner wins.
        size_t end = content.size();
        while (end > 0) {
            size_t lineStart = content.rfind('\n', end - 1);
            if (lineStart == std::string::npos) {
                lineStart = 0;
            } else {
                ++lineStart;
            }
            const std::string_view line(content.data() + lineStart, end - lineStart);

            // Pattern 1: "=== NRFW Open Beta Standalone ZH Proxy (v0.3.2-standalone) ==="
            static constexpr std::string_view kBanner = "NRFW Open Beta Standalone ZH Proxy (";
            const size_t bpos = line.find(kBanner);
            if (bpos != std::string_view::npos) {
                const size_t vStart = bpos + kBanner.size();
                const size_t vEnd = line.find(')', vStart);
                if (vEnd != std::string_view::npos && vEnd > vStart && vEnd - vStart <= 32) {
                    std::wstring norm = NormalizeZhVersionString(Utf8ToWide(line.substr(vStart, vEnd - vStart)));
                    if (!norm.empty()) {
                        return norm;
                    }
                }
            }

            // Pattern 2: "nrfw_zh v0.3.2" / "nrfw_zh/0.3.2"
            std::string lowLine(line.size(), '\0');
            for (size_t i = 0; i < line.size(); ++i) {
                const char c = line[i];
                lowLine[i] = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
            }
            const size_t zpos = lowLine.find("nrfw_zh");
            if (zpos != std::string::npos) {
                size_t p = zpos + 7;
                while (p < lowLine.size() && (lowLine[p] == ' ' || lowLine[p] == ':' || lowLine[p] == '/' || lowLine[p] == '-')) {
                    ++p;
                }
                if (p < lowLine.size() && (lowLine[p] == 'v' || (lowLine[p] >= '0' && lowLine[p] <= '9'))) {
                    size_t q = p;
                    while (q < lowLine.size() && !std::isspace(static_cast<unsigned char>(lowLine[q])) &&
                           lowLine[q] != ')' && lowLine[q] != ']' && lowLine[q] != ',') {
                        ++q;
                    }
                    if (q > p && q - p <= 32) {
                        std::wstring norm = NormalizeZhVersionString(Utf8ToWide(line.substr(p, q - p)));
                        if (!norm.empty()) {
                            return norm;
                        }
                    }
                }
            }

            if (lineStart == 0) {
                break;
            }
            end = lineStart - 1;
        }
        return {};
    };

    // Read full file if <= 256 KiB; otherwise check tail (latest session) then head (startup banner).
    std::string content;
    if (ReadFileToUtf8String(logPath, 256u * 1024u, content)) {
        return extractFromContent(content);
    }

    // Large log: read tail up to 128 KiB, then head 16 KiB if needed
    {
        ScopedHandle file(CreateFileW(
            logPath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (file.Valid()) {
            LARGE_INTEGER sizeLi{};
            if (GetFileSizeEx(file.h, &sizeLi) && sizeLi.QuadPart > 0) {
                const uint64_t total = static_cast<uint64_t>(sizeLi.QuadPart);
                const uint64_t tailBytes = std::min<uint64_t>(total, 128u * 1024u);
                LARGE_INTEGER seekPos{};
                seekPos.QuadPart = static_cast<LONGLONG>(total - tailBytes);
                if (SetFilePointerEx(file.h, seekPos, nullptr, FILE_BEGIN)) {
                    std::string tail(static_cast<size_t>(tailBytes), '\0');
                    DWORD readNow = 0;
                    if (ReadFile(file.h, tail.data(), static_cast<DWORD>(tailBytes), &readNow, nullptr) && readNow > 0) {
                        tail.resize(readNow);
                        std::wstring ver = extractFromContent(tail);
                        if (!ver.empty()) {
                            return ver;
                        }
                    }
                }
            }
        }
    }

    std::string head;
    if (ReadFilePrefixBytes(logPath, 16384, head)) {
        return extractFromContent(head);
    }
    return {};
}

// Extracts a 64-hex SHA-256 digest for targetFileName from GitHub Release markdown tables
// (e.g. "| `version.dll` | 347648 字节 | `4300...` |") or SHA256SUMS.txt lines ("<sha256>  version.dll").
std::wstring ExtractSha256ForFileFromText(const std::wstring& text, const std::wstring& targetFileName) {
    if (text.empty() || targetFileName.empty()) {
        return {};
    }
    const std::wstring lowTarget = ToLowerWide(targetFileName);
    auto isHex = [](wchar_t c) noexcept {
        return (c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'f') || (c >= L'A' && c <= L'F');
    };
    auto isFileBoundaryBefore = [](wchar_t c) noexcept {
        return std::iswspace(c) != 0 || c == L'`' || c == L'|' || c == L'/' || c == L'\\' || c == L'*' || c == L'"' || c == L'\'';
    };
    auto isFileBoundaryAfter = [](wchar_t c) noexcept {
        return std::iswspace(c) != 0 || c == L'`' || c == L'|' || c == L':' || c == L')' || c == L'"' || c == L'\'' || c == L',';
    };

    size_t pos = 0;
    while (pos < text.size()) {
        size_t eol = text.find(L'\n', pos);
        if (eol == std::wstring::npos) {
            eol = text.size();
        }
        std::wstring line = ToLowerWide(text.substr(pos, eol - pos));
        pos = (eol < text.size()) ? (eol + 1) : text.size();

        // Check if this line mentions targetFileName with clean token boundaries
        bool fileMatched = false;
        size_t search = 0;
        while ((search = line.find(lowTarget, search)) != std::wstring::npos) {
            const bool okBefore = (search == 0) || isFileBoundaryBefore(line[search - 1]);
            const size_t after = search + lowTarget.size();
            const bool okAfter = (after == line.size()) || isFileBoundaryAfter(line[after]);
            if (okBefore && okAfter) {
                fileMatched = true;
                break;
            }
            search = after;
        }
        if (!fileMatched) {
            continue;
        }

        // Scan for a standalone 64-hex-character SHA-256 token on this line
        size_t i = 0;
        while (i < line.size()) {
            if (!isHex(line[i])) {
                ++i;
                continue;
            }
            const size_t runStart = i;
            while (i < line.size() && isHex(line[i])) {
                ++i;
            }
            if (i - runStart == 64) {
                return line.substr(runStart, 64);
            }
        }
    }
    return {};
}

// ============================================================================
// WinHTTP Client Helpers (HTTPS/TLS 1.2+, streaming, zero external DLLs)
// ============================================================================

struct ParsedUrl {
    bool isHttps = true;
    std::wstring host;
    INTERNET_PORT port = INTERNET_DEFAULT_HTTPS_PORT;
    std::wstring pathAndQuery;
};

bool ParseHttpUrl(const std::wstring& url, ParsedUrl& out) {
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    uc.dwSchemeLength = static_cast<DWORD>(-1);
    uc.dwHostNameLength = static_cast<DWORD>(-1);
    uc.dwUrlPathLength = static_cast<DWORD>(-1);
    uc.dwExtraInfoLength = static_cast<DWORD>(-1);

    if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &uc)) {
        return false;
    }
    if (uc.nScheme != INTERNET_SCHEME_HTTPS && uc.nScheme != INTERNET_SCHEME_HTTP) {
        return false;
    }
    if (!uc.lpszHostName || uc.dwHostNameLength == 0) {
        return false;
    }

    out.isHttps = (uc.nScheme == INTERNET_SCHEME_HTTPS);
    out.host.assign(uc.lpszHostName, uc.dwHostNameLength);
    out.port = uc.nPort;
    out.pathAndQuery.clear();
    if (uc.lpszUrlPath && uc.dwUrlPathLength > 0) {
        out.pathAndQuery.append(uc.lpszUrlPath, uc.dwUrlPathLength);
    } else {
        out.pathAndQuery = L"/";
    }
    if (uc.lpszExtraInfo && uc.dwExtraInfoLength > 0) {
        out.pathAndQuery.append(uc.lpszExtraInfo, uc.dwExtraInfoLength);
    }
    return true;
}

// Thread-safe cancellable HINTERNET tracker covering session, connect, and request handles.
// Ensures Shutdown() immediately aborts blocking WinHTTP calls without double-close races.
class CancellableHttpSlot {
public:
    static constexpr size_t kMaxHandles = 3; // 0=session, 1=connect, 2=request

    bool Attach(size_t idx, HINTERNET h) noexcept {
        if (idx >= kMaxHandles) {
            if (h != nullptr) WinHttpCloseHandle(h);
            return false;
        }
        SrwExclusiveLock guard(lock_);
        if (aborted_) {
            if (h != nullptr) {
                WinHttpCloseHandle(h);
            }
            handles_[idx] = nullptr;
            return false;
        }
        handles_[idx] = h;
        return h != nullptr;
    }

    void DetachAndClose(size_t idx) noexcept {
        if (idx >= kMaxHandles) return;
        HINTERNET toClose = nullptr;
        {
            SrwExclusiveLock guard(lock_);
            toClose = handles_[idx];
            handles_[idx] = nullptr;
        }
        if (toClose != nullptr) {
            WinHttpCloseHandle(toClose);
        }
    }

    void Abort() noexcept {
        HINTERNET toClose[kMaxHandles] = {};
        {
            SrwExclusiveLock guard(lock_);
            aborted_ = true;
            for (size_t i = 0; i < kMaxHandles; ++i) {
                toClose[i] = handles_[i];
                handles_[i] = nullptr;
            }
        }
        // Close deepest child handle first (request -> connect -> session)
        for (size_t i = kMaxHandles; i-- > 0;) {
            if (toClose[i] != nullptr) {
                WinHttpCloseHandle(toClose[i]);
            }
        }
    }

    void Reset() noexcept {
        SrwExclusiveLock guard(lock_);
        aborted_ = false;
        for (size_t i = 0; i < kMaxHandles; ++i) {
            handles_[i] = nullptr;
        }
    }

    bool IsAborted() const noexcept {
        SrwSharedLock guard(lock_);
        return aborted_;
    }

private:
    mutable SRWLOCK lock_ = SRWLOCK_INIT;
    HINTERNET handles_[kMaxHandles] = {};
    bool aborted_ = false;
};

struct ScopedTrackedHandle {
    CancellableHttpSlot* slot = nullptr;
    size_t idx = 0;
    HINTERNET h = nullptr;

    ScopedTrackedHandle(CancellableHttpSlot& s, size_t slotIdx, HINTERNET handle) noexcept
        : slot(&s), idx(slotIdx) {
        if (s.Attach(slotIdx, handle)) {
            h = handle;
        }
    }
    ~ScopedTrackedHandle() {
        if (slot != nullptr) {
            slot->DetachAndClose(idx);
        }
    }
    ScopedTrackedHandle(const ScopedTrackedHandle&) = delete;
    ScopedTrackedHandle& operator=(const ScopedTrackedHandle&) = delete;
    bool Valid() const noexcept { return h != nullptr; }
};

HINTERNET CreateWinHttpSessionWithProxy(const std::wstring& namedProxy,
                                         DWORD resolveMs = 4000,
                                         DWORD connectMs = 5000,
                                         DWORD sendMs = 5000,
                                         DWORD recvMs = 7000) {
    HINTERNET h = nullptr;
    if (!namedProxy.empty()) {
        h = WinHttpOpen(
            kMoonKnightVenompoolUserAgent, WINHTTP_ACCESS_TYPE_NAMED_PROXY,
            namedProxy.c_str(), L"<local>", 0);
    }
    if (!h) {
        h = WinHttpOpen(
            kMoonKnightVenompoolUserAgent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
            WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    }
    if (!h) {
        h = WinHttpOpen(
            kMoonKnightVenompoolUserAgent, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
            WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    }
    if (h) {
        WinHttpSetTimeouts(h, resolveMs, connectMs, sendMs, recvMs);
        DWORD protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | 0x00002000u;
        if (!WinHttpSetOption(h, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols))) {
            protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
            WinHttpSetOption(h, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols));
        }
    }
    return h;
}

bool DetectIeProxyString(std::wstring& outProxy) {
    outProxy.clear();
    WINHTTP_CURRENT_USER_IE_PROXY_CONFIG ie{};
    if (!WinHttpGetIEProxyConfigForCurrentUser(&ie)) {
        return false;
    }
    if (ie.lpszProxy && ie.lpszProxy[0] != L'\0') {
        outProxy = TrimWide(ie.lpszProxy);
    }
    if (ie.lpszAutoConfigUrl) GlobalFree(ie.lpszAutoConfigUrl);
    if (ie.lpszProxy) GlobalFree(ie.lpszProxy);
    if (ie.lpszProxyBypass) GlobalFree(ie.lpszProxyBypass);
    return !outProxy.empty();
}

struct ScopedWsa {
    bool ok = false;
    ScopedWsa() noexcept {
        WSADATA wsa{};
        ok = (WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
    }
    ~ScopedWsa() {
        if (ok) WSACleanup();
    }
};

bool ProbeLoopbackPort(uint16_t port, int timeoutMs) noexcept {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return false;
    u_long nonBlock = 1;
    ioctlsocket(s, FIONBIO, &nonBlock);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    const int rc = connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
    bool open = false;
    if (rc == 0) {
        open = true;
    } else if (WSAGetLastError() == WSAEWOULDBLOCK) {
        fd_set wfds;
        FD_ZERO(&wfds);
        FD_SET(s, &wfds);
        timeval tv{};
        tv.tv_sec = timeoutMs / 1000;
        tv.tv_usec = (timeoutMs % 1000) * 1000;
        if (select(0, nullptr, &wfds, nullptr, &tv) > 0) {
            int soErr = 0;
            int optLen = sizeof(soErr);
            if (getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&soErr), &optLen) == 0 && soErr == 0) {
                open = true;
            }
        }
    }
    closesocket(s);
    return open;
}

bool DetectLocalProxyPort(int& outPort) noexcept {
    outPort = 0;
    ScopedWsa wsa;
    if (!wsa.ok) return false;
    // Common Clash Verge / Clash / v2rayN / Sing-box / Mihomo / SSR HTTP proxy ports
    constexpr uint16_t kPorts[] = { 7897, 7890, 10809, 20171, 2080, 1081 };
    for (uint16_t p : kPorts) {
        if (ProbeLoopbackPort(p, 80)) {
            outPort = static_cast<int>(p);
            return true;
        }
    }
    return false;
}

bool DetectLocalChinaEnvironment() noexcept {
    // GEOCLASS_NATION: 45 = China (CN)
    const GEOID geo = GetUserGeoID(GEOCLASS_NATION);
    if (geo == 45) return true;
    TIME_ZONE_INFORMATION tz{};
    const DWORD tzId = GetTimeZoneInformation(&tz);
    const bool utcPlus8 = (tzId != TIME_ZONE_ID_INVALID && tz.Bias == -480);
    const LANGID lang = GetUserDefaultUILanguage();
    const bool zhCn = (lang == 0x0804);
    return utcPlus8 && zhCn;
}

std::wstring FormatWinHttpError(DWORD err, bool en) {
    switch (err) {
        case ERROR_WINHTTP_NAME_NOT_RESOLVED:
            return LText(en, L"无法解析 GitHub 域名（请检查网络或代理）", L"DNS resolution failed for GitHub");
        case ERROR_WINHTTP_CANNOT_CONNECT:
            return LText(en, L"无法连接到 GitHub（请检查网络或代理）", L"Cannot connect to GitHub");
        case ERROR_WINHTTP_TIMEOUT:
            return LText(en, L"连接 GitHub 超时", L"GitHub request timed out");
        case ERROR_WINHTTP_SECURE_FAILURE:
            return LText(en, L"HTTPS/TLS 安全证书校验失败", L"HTTPS/TLS certificate validation failed");
        case ERROR_WINHTTP_OPERATION_CANCELLED:
            return LText(en, L"网络请求已取消", L"Request canceled");
        default:
            return en ? (L"HTTP request error (" + std::to_wstring(err) + L")")
                      : (L"网络请求失败（错误码 " + std::to_wstring(err) + L"）");
    }
}

bool HttpGetToStringEx(const std::wstring& url, size_t maxBytes,
                       const std::atomic<bool>& cancelFlag,
                       CancellableHttpSlot& cancelSlot,
                       bool en,
                       std::string& outBody, std::wstring& outError,
                       const wchar_t* extraHeaders,
                       const std::wstring& namedProxy,
                       DWORD timeoutMs,
                       DWORD* outStatusCode = nullptr,
                       bool allow204Or206 = false) {
    outBody.clear();
    if (outStatusCode) *outStatusCode = 0;
    if (cancelFlag.load(std::memory_order_acquire) || cancelSlot.IsAborted()) {
        outError = LText(en, L"网络请求已取消", L"Request canceled");
        return false;
    }

    ParsedUrl parsed{};
    if (!ParseHttpUrl(url, parsed) || !parsed.isHttps) {
        outError = LText(en, L"更新地址必须使用 https:// 协议", L"Update URL must use HTTPS");
        return false;
    }

    ScopedTrackedHandle session(cancelSlot, 0,
        CreateWinHttpSessionWithProxy(namedProxy, timeoutMs, timeoutMs, timeoutMs, timeoutMs));
    if (!session.Valid()) {
        outError = cancelSlot.IsAborted()
                       ? LText(en, L"网络请求已取消", L"Request canceled")
                       : LText(en, L"初始化 WinHTTP 网络引擎失败", L"Failed to initialize WinHTTP");
        return false;
    }

    ScopedTrackedHandle connect(
        cancelSlot, 1, WinHttpConnect(session.h, parsed.host.c_str(), parsed.port, 0));
    if (!connect.Valid()) {
        outError = cancelSlot.IsAborted()
                       ? LText(en, L"网络请求已取消", L"Request canceled")
                       : FormatWinHttpError(GetLastError(), en);
        return false;
    }

    const DWORD flags = WINHTTP_FLAG_SECURE;
    ScopedTrackedHandle request(
        cancelSlot, 2,
        WinHttpOpenRequest(connect.h, L"GET", parsed.pathAndQuery.c_str(), nullptr,
                           WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags));
    if (!request.Valid()) {
        outError = cancelSlot.IsAborted()
                       ? LText(en, L"网络请求已取消", L"Request canceled")
                       : FormatWinHttpError(GetLastError(), en);
        return false;
    }

    DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    WinHttpSetOption(request.h, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));

    const wchar_t* headers = extraHeaders ? extraHeaders : L"Cache-Control: no-cache\r\n";
    if (!WinHttpSendRequest(request.h, headers, static_cast<DWORD>(-1L),
                            WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.h, nullptr)) {
        outError = (cancelFlag.load(std::memory_order_acquire) || cancelSlot.IsAborted())
                       ? LText(en, L"网络请求已取消", L"Request canceled")
                       : FormatWinHttpError(GetLastError(), en);
        return false;
    }

    DWORD statusCode = 0;
    DWORD statusSize = sizeof(statusCode);
    if (!WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize,
                             WINHTTP_NO_HEADER_INDEX)) {
        outError = LText(en, L"无法读取服务器 HTTP 状态码", L"Failed to read HTTP status code");
        return false;
    }
    if (outStatusCode) *outStatusCode = statusCode;
    if (statusCode == 403) {
        outError = LText(en, L"GitHub API 触发频率限制 (HTTP 403)", L"GitHub API rate limit reached (HTTP 403)");
        return false;
    }
    const bool okStatus = (statusCode == 200) || (allow204Or206 && (statusCode == 204 || statusCode == 206));
    if (!okStatus) {
        outError = en ? (L"GitHub API returned HTTP " + std::to_wstring(statusCode))
                      : (L"更新服务器返回 HTTP " + std::to_wstring(statusCode));
        return false;
    }
    if (statusCode == 204 || maxBytes == 0) {
        return true;
    }

    std::vector<char> chunk(16384);
    for (;;) {
        if (cancelFlag.load(std::memory_order_acquire) || cancelSlot.IsAborted()) {
            outError = LText(en, L"网络请求已取消", L"Request canceled");
            return false;
        }
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(request.h, &avail)) {
            outError = cancelSlot.IsAborted()
                           ? LText(en, L"网络请求已取消", L"Request canceled")
                           : FormatWinHttpError(GetLastError(), en);
            return false;
        }
        if (avail == 0) {
            break;
        }
        if (avail > chunk.size()) {
            chunk.resize(std::min<DWORD>(avail, 65536));
        }
        DWORD readNow = 0;
        if (!WinHttpReadData(request.h, chunk.data(),
                             static_cast<DWORD>(std::min<size_t>(avail, chunk.size())), &readNow)) {
            outError = cancelSlot.IsAborted()
                           ? LText(en, L"网络请求已取消", L"Request canceled")
                           : FormatWinHttpError(GetLastError(), en);
            return false;
        }
        if (readNow == 0) {
            break;
        }
        if (outBody.size() + readNow > maxBytes) {
            outError = LText(en, L"更新清单体积超过安全上限", L"Release response exceeded size limit");
            return false;
        }
        outBody.append(chunk.data(), readNow);
    }

    if (outBody.size() >= 3 &&
        static_cast<unsigned char>(outBody[0]) == 0xEF &&
        static_cast<unsigned char>(outBody[1]) == 0xBB &&
        static_cast<unsigned char>(outBody[2]) == 0xBF) {
        outBody.erase(0, 3);
    }
    return true;
}

bool HttpGetToString(const std::wstring& url, size_t maxBytes,
                     const std::atomic<bool>& cancelFlag,
                     CancellableHttpSlot& cancelSlot,
                     bool en,
                     std::string& outBody, std::wstring& outError,
                     const wchar_t* extraHeaders = L"Accept: application/json\r\nCache-Control: no-cache\r\n",
                     const std::wstring& namedProxy = {}) {
    return HttpGetToStringEx(url, maxBytes, cancelFlag, cancelSlot, en, outBody, outError,
                             extraHeaders, namedProxy, 5500, nullptr, false);
}

bool ProbeAsset1Byte(const std::wstring& url,
                     const std::atomic<bool>& cancelFlag,
                     CancellableHttpSlot& cancelSlot,
                     const std::wstring& namedProxy) {
    if (!IsAllowedGitHubDownloadUrl(url)) return false;
    std::string body;
    std::wstring err;
    DWORD status = 0;
    const bool ok = HttpGetToStringEx(
        url, 4096, cancelFlag, cancelSlot, false, body, err,
        L"Range: bytes=0-0\r\nCache-Control: no-cache\r\n",
        namedProxy, 3000, &status, true);
    return ok && (status == 206 || status == 200);
}

bool HttpDownloadToFile(const std::wstring& url,
                        const std::wstring& destPath,
                        uint64_t expectedSize,
                        const std::atomic<bool>& cancelFlag,
                        CancellableHttpSlot& cancelSlot,
                        bool en,
                        const std::wstring& namedProxy,
                        const std::function<void(int pct, uint64_t got, uint64_t total)>& onProgress,
                        std::wstring& outError) {
    if (!IsAllowedGitHubDownloadUrl(url)) {
        outError = LText(en, L"拒绝从非官方 GitHub 地址下载文件", L"Refused download from non-GitHub host");
        return false;
    }
    if (cancelFlag.load(std::memory_order_acquire) || cancelSlot.IsAborted()) {
        outError = LText(en, L"下载已取消", L"Download canceled");
        return false;
    }

    ParsedUrl parsed{};
    if (!ParseHttpUrl(url, parsed) || !parsed.isHttps) {
        outError = LText(en, L"下载地址必须使用 https:// 协议", L"Download URL must use HTTPS");
        return false;
    }

    ScopedTrackedHandle session(cancelSlot, 0,
        CreateWinHttpSessionWithProxy(namedProxy, 5000, 6000, 8000, 15000));
    if (!session.Valid()) {
        outError = LText(en, L"初始化下载引擎失败", L"Failed to initialize WinHTTP");
        return false;
    }

    ScopedTrackedHandle connect(
        cancelSlot, 1, WinHttpConnect(session.h, parsed.host.c_str(), parsed.port, 0));
    if (!connect.Valid()) {
        outError = FormatWinHttpError(GetLastError(), en);
        return false;
    }

    ScopedTrackedHandle request(
        cancelSlot, 2,
        WinHttpOpenRequest(connect.h, L"GET", parsed.pathAndQuery.c_str(), nullptr,
                           WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
    if (!request.Valid()) {
        outError = FormatWinHttpError(GetLastError(), en);
        return false;
    }

    DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    WinHttpSetOption(request.h, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));

    const wchar_t* headers = L"Accept: application/octet-stream\r\nCache-Control: no-cache\r\n";
    if (!WinHttpSendRequest(request.h, headers, static_cast<DWORD>(-1L),
                            WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.h, nullptr)) {
        outError = (cancelFlag.load(std::memory_order_acquire) || cancelSlot.IsAborted())
                       ? LText(en, L"下载已取消", L"Download canceled")
                       : FormatWinHttpError(GetLastError(), en);
        return false;
    }

    DWORD statusCode = 0;
    DWORD statusSize = sizeof(statusCode);
    if (!WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize,
                             WINHTTP_NO_HEADER_INDEX) ||
        statusCode != 200) {
        outError = en ? (L"Download returned HTTP " + std::to_wstring(statusCode))
                      : (L"下载服务器返回 HTTP " + std::to_wstring(statusCode));
        return false;
    }

    uint64_t totalSize = expectedSize;
    wchar_t clBuf[64] = {};
    DWORD clSize = sizeof(clBuf);
    if (WinHttpQueryHeaders(request.h, WINHTTP_QUERY_CONTENT_LENGTH,
                            WINHTTP_HEADER_NAME_BY_INDEX, clBuf, &clSize,
                            WINHTTP_NO_HEADER_INDEX)) {
        wchar_t* endP = nullptr;
        const unsigned long long parsedLen = wcstoull(clBuf, &endP, 10);
        if (parsedLen > 0) totalSize = static_cast<uint64_t>(parsedLen);
    }
    if (totalSize > kMaxAssetDownloadBytes) {
        outError = LText(en, L"安装包体积超过安全上限", L"Asset size exceeds safety limit");
        return false;
    }

    DeleteFileW(destPath.c_str());
    ScopedHandle outFile(CreateFileW(
        destPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
    if (!outFile.Valid()) {
        outError = LText(en, L"无法创建临时下载文件", L"Failed to create temp download file");
        return false;
    }

    std::vector<char> chunk(32768);
    uint64_t downloaded = 0;
    int lastPct = -1;
    bool ok = true;
    for (;;) {
        if (cancelFlag.load(std::memory_order_acquire) || cancelSlot.IsAborted()) {
            outError = LText(en, L"下载已取消", L"Download canceled");
            ok = false;
            break;
        }
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(request.h, &avail)) {
            outError = FormatWinHttpError(GetLastError(), en);
            ok = false;
            break;
        }
        if (avail == 0) break;
        const DWORD toRead = static_cast<DWORD>(std::min<size_t>(avail, chunk.size()));
        DWORD readNow = 0;
        if (!WinHttpReadData(request.h, chunk.data(), toRead, &readNow)) {
            outError = FormatWinHttpError(GetLastError(), en);
            ok = false;
            break;
        }
        if (readNow == 0) break;
        if (downloaded + readNow > kMaxAssetDownloadBytes) {
            outError = LText(en, L"下载数据超过安全上限", L"Downloaded data exceeded limit");
            ok = false;
            break;
        }
        DWORD written = 0;
        if (!WriteFile(outFile.h, chunk.data(), readNow, &written, nullptr) || written != readNow) {
            outError = LText(en, L"写入临时下载文件失败（检查磁盘空间）", L"Failed writing temp file");
            ok = false;
            break;
        }
        downloaded += readNow;
        if (onProgress) {
            const int pct = (totalSize > 0)
                ? static_cast<int>(std::min<uint64_t>(100, (downloaded * 100ull) / totalSize))
                : 50;
            if (pct != lastPct) {
                lastPct = pct;
                onProgress(pct, downloaded, totalSize);
            }
        }
    }

    if (!ok) {
        if (outFile.Valid()) {
            CloseHandle(outFile.h);
            outFile.h = nullptr;
        }
        DeleteFileW(destPath.c_str());
        return false;
    }
    if (downloaded == 0) {
        if (outFile.Valid()) {
            CloseHandle(outFile.h);
            outFile.h = nullptr;
        }
        DeleteFileW(destPath.c_str());
        outError = LText(en, L"下载文件为空", L"Downloaded file is empty");
        return false;
    }
    return true;
}

std::wstring FormatBytesHuman(uint64_t bytes) {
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

std::wstring EscapePsSingleQuote(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size() + 4);
    for (wchar_t c : s) {
        if (c == L'\'') out += L"''";
        else out.push_back(c);
    }
    return out;
}

std::wstring GetTempDirPath() {
    wchar_t buf[MAX_PATH] = {};
    const DWORD n = GetTempPathW(MAX_PATH, buf);
    if (n == 0 || n >= MAX_PATH) return {};
    return StripTrailingSlashes(std::wstring(buf, n));
}

bool FindFileRecursive(const std::wstring& dir, const wchar_t* targetName, std::wstring& outPath) {
    if (dir.empty()) return false;
    const std::wstring pattern = JoinPath(dir, L"*");
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool found = false;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        const std::wstring full = JoinPath(dir, fd.cFileName);
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            if (FindFileRecursive(full, targetName, outPath)) {
                found = true;
                break;
            }
        } else if (_wcsicmp(fd.cFileName, targetName) == 0) {
            outPath = full;
            found = true;
            break;
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return found;
}

void DeleteDirectoryRecursive(const std::wstring& dir) {
    if (dir.empty()) return;
    const std::wstring pattern = JoinPath(dir, L"*");
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) {
        RemoveDirectoryW(dir.c_str());
        return;
    }
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        const std::wstring full = JoinPath(dir, fd.cFileName);
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            DeleteDirectoryRecursive(full);
        } else {
            DeleteFileW(full.c_str());
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    RemoveDirectoryW(dir.c_str());
}

bool ExtractZipWithSystemTar(const std::wstring& zipPath, const std::wstring& outDir) {
    if (!DirectoryExists(outDir) && !CreateDirectoryW(outDir.c_str(), nullptr)) {
        if (GetLastError() != ERROR_ALREADY_EXISTS) return false;
    }
    const std::wstring tarExe = L"C:\\Windows\\System32\\tar.exe";
    if (!FileExists(tarExe)) return false;
    std::wstring cmd = L"\"" + tarExe + L"\" -xf \"" + zipPath + L"\" -C \"" + outDir + L"\"";
    std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back(L'\0');
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(tarExe.c_str(), cmdBuf.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, outDir.c_str(), &si, &pi)) {
        return false;
    }
    const DWORD waitRes = WaitForSingleObject(pi.hProcess, 30000);
    DWORD exitCode = 1;
    if (waitRes == WAIT_OBJECT_0) {
        GetExitCodeProcess(pi.hProcess, &exitCode);
    } else {
        TerminateProcess(pi.hProcess, 1);
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return (waitRes == WAIT_OBJECT_0 && exitCode == 0);
}

// ============================================================================
// Steam & Process Game Directory Detection
// ============================================================================

bool IsValidGameDirectory(const std::wstring& dir) {
    if (dir.empty()) {
        return false;
    }
    return FileExists(JoinPath(dir, kTargetGameExeName));
}

bool FindRunningGameProcess(DWORD& outPid, std::wstring& outDir) {
    outPid = 0;
    outDir.clear();
    ScopedHandle snap(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    if (!snap.Valid()) {
        return false;
    }
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (!Process32FirstW(snap.h, &pe)) {
        return false;
    }
    do {
        if (_wcsicmp(pe.szExeFile, kTargetGameExeName) == 0) {
            outPid = pe.th32ProcessID;
            ScopedHandle proc(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID));
            if (proc.Valid()) {
                wchar_t pathBuf[1024] = {};
                DWORD chars = static_cast<DWORD>(std::size(pathBuf));
                if (QueryFullProcessImageNameW(proc.h, 0, pathBuf, &chars) && chars > 0) {
                    const std::wstring dir = DirectoryOfPath(std::wstring(pathBuf, chars));
                    if (IsValidGameDirectory(dir)) {
                        outDir = dir;
                    }
                }
            }
            return true;
        }
    } while (Process32NextW(snap.h, &pe));
    return false;
}

bool TryFindRunningGameDir(std::wstring& outDir) {
    DWORD pid = 0;
    return FindRunningGameProcess(pid, outDir) && !outDir.empty();
}

struct FindGameWindowCtx {
    DWORD pid = 0;
    HWND unityHwnd = nullptr;
    HWND fallbackHwnd = nullptr;
};

BOOL CALLBACK EnumGameWindowsProc(HWND hwnd, LPARAM lParam) {
    auto* ctx = reinterpret_cast<FindGameWindowCtx*>(lParam);
    DWORD wndPid = 0;
    GetWindowThreadProcessId(hwnd, &wndPid);
    if (wndPid != ctx->pid) {
        return TRUE;
    }
    wchar_t cls[64] = {};
    if (GetClassNameW(hwnd, cls, static_cast<int>(std::size(cls))) > 0 &&
        _wcsicmp(cls, L"UnityWndClass") == 0) {
        ctx->unityHwnd = hwnd;
        return FALSE; // Exact match found
    }
    if (!ctx->fallbackHwnd && IsWindowVisible(hwnd) && GetWindow(hwnd, GW_OWNER) == nullptr) {
        ctx->fallbackHwnd = hwnd;
    }
    return TRUE;
}

HWND FindGameWindowForPid(DWORD pid) {
    FindGameWindowCtx ctx{};
    ctx.pid = pid;
    EnumWindows(&EnumGameWindowsProc, reinterpret_cast<LPARAM>(&ctx));
    return ctx.unityHwnd ? ctx.unityHwnd : ctx.fallbackHwnd;
}

uint64_t GetFileSizeBytes(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) ||
        (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        return 0;
    }
    return (static_cast<uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
}

bool ReadFileTailUtf8(const std::wstring& path, uint64_t fromOffset, std::string& out) {
    out.clear();
    ScopedHandle file(CreateFileW(
        path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!file.Valid()) {
        return false;
    }
    LARGE_INTEGER sizeLi{};
    if (!GetFileSizeEx(file.h, &sizeLi) || sizeLi.QuadPart <= 0) {
        return false;
    }
    const uint64_t totalSize = static_cast<uint64_t>(sizeLi.QuadPart);
    const uint64_t readFrom = (totalSize < fromOffset) ? 0ull : fromOffset;
    if (totalSize == readFrom) {
        return false;
    }
    const uint64_t toRead64 = std::min<uint64_t>(totalSize - readFrom, 65536ull);
    LARGE_INTEGER seekPos{};
    seekPos.QuadPart = static_cast<LONGLONG>(totalSize - toRead64);
    if (!SetFilePointerEx(file.h, seekPos, nullptr, FILE_BEGIN)) {
        return false;
    }
    out.resize(static_cast<size_t>(toRead64));
    DWORD readNow = 0;
    if (!ReadFile(file.h, out.data(), static_cast<DWORD>(toRead64), &readNow, nullptr) || readNow == 0) {
        out.clear();
        return false;
    }
    out.resize(readNow);
    return true;
}

std::wstring ReadRegString(HKEY root, const wchar_t* subKey, const wchar_t* valueName) {
    ScopedRegKey key;
    if (RegOpenKeyExW(root, subKey, 0, KEY_READ, &key.h) != ERROR_SUCCESS) {
        return {};
    }
    DWORD type = 0;
    DWORD bytes = 0;
    if (RegQueryValueExW(key.h, valueName, nullptr, &type, nullptr, &bytes) != ERROR_SUCCESS ||
        (type != REG_SZ && type != REG_EXPAND_SZ) || bytes < sizeof(wchar_t)) {
        return {};
    }
    std::wstring val(bytes / sizeof(wchar_t), L'\0');
    if (RegQueryValueExW(key.h, valueName, nullptr, &type,
                         reinterpret_cast<LPBYTE>(val.data()), &bytes) != ERROR_SUCCESS) {
        return {};
    }
    while (!val.empty() && val.back() == L'\0') {
        val.pop_back();
    }
    // Normalize forward slashes used by SteamPath
    for (wchar_t& ch : val) {
        if (ch == L'/') {
            ch = L'\\';
        }
    }
    return StripTrailingSlashes(val);
}

std::vector<std::wstring> ParseSteamLibraryFoldersVdf(const std::wstring& vdfPath) {
    std::vector<std::wstring> libs;
    std::string content;
    if (!ReadFileToUtf8String(vdfPath, 1024 * 1024, content)) {
        return libs;
    }

    size_t pos = 0;
    auto readQuoted = [&](std::string& out) -> bool {
        while (pos < content.size() && content[pos] != '"') {
            ++pos;
        }
        if (pos >= content.size()) {
            return false;
        }
        ++pos;
        out.clear();
        while (pos < content.size()) {
            const char c = content[pos++];
            if (c == '\\' && pos < content.size()) {
                out.push_back(content[pos++]);
            } else if (c == '"') {
                return true;
            } else {
                out.push_back(c);
            }
        }
        return false;
    };

    std::string key;
    std::string val;
    while (readQuoted(key)) {
        if (_stricmp(key.c_str(), "path") == 0) {
            if (readQuoted(val) && !val.empty()) {
                std::wstring w = Utf8ToWide(val);
                for (wchar_t& ch : w) {
                    if (ch == L'/') {
                        ch = L'\\';
                    }
                }
                libs.push_back(StripTrailingSlashes(w));
            }
        }
    }
    return libs;
}

// ============================================================================
// GitHub Releases API & Local Metadata Parsing
// ============================================================================

struct ParsedChannelManifest {
    std::wstring version;
    std::wstring publishedAt;
    std::wstring changelog;
    std::wstring externalUrl;
    std::wstring externalLabel;
    std::wstring githubUrl;
    std::wstring remoteDllSha256;
    std::wstring remoteJsonSha256;
    std::wstring remoteZipSha256;

    // Resolved official GitHub asset URLs (never magic.rinrei.de)
    std::wstring trainerExeName;
    std::wstring trainerExeUrl;
    uint64_t trainerExeSize = 0;
    std::wstring trainerExeSha256;

    std::wstring zhDllUrl;
    uint64_t zhDllSize = 0;
    std::wstring zhJsonUrl;
    uint64_t zhJsonSize = 0;
    std::wstring zhZipName;
    std::wstring zhZipUrl;
    uint64_t zhZipSize = 0;
};

bool MoonKnightFetchGitHubRelease(UpdateChannel ch,
                        const std::atomic<bool>& cancelFlag,
                        CancellableHttpSlot& cancelSlot,
                        bool en,
                        const std::wstring& namedProxy,
                        ParsedChannelManifest& out,
                        std::wstring& outError) {
    out = {};
    const std::wstring apiUrl = GitHubApiUrlFor(ch);
    const wchar_t* ghHeaders =
        L"Accept: application/vnd.github+json\r\n"
        L"X-GitHub-Api-Version: 2022-11-28\r\n"
        L"Cache-Control: no-cache\r\n";

    std::string body;
    if (!HttpGetToString(apiUrl, kMaxManifestBytes, cancelFlag, cancelSlot, en, body, outError, ghHeaders, namedProxy)) {
        return false;
    }

    JsonValue root;
    JsonParser parser(body);
    if (!parser.Parse(root) || root.type != JsonValue::Type::Object) {
        outError = LText(en, L"GitHub Releases API 返回 JSON 无效", L"Invalid JSON from GitHub Releases API");
        return false;
    }

    std::wstring tag = TrimWide(root.GetWString("tag_name"));
    if (!tag.empty() && (tag.front() == L'v' || tag.front() == L'V')) {
        tag.erase(tag.begin());
    }
    if (tag.empty()) {
        outError = LText(en, L"GitHub Releases API 缺少 tag_name", L"Missing tag_name in GitHub Releases API");
        return false;
    }

    std::wstring pub = TrimWide(root.GetWString("published_at"));
    if (pub.size() >= 10) {
        pub.resize(10); // YYYY-MM-DD
    }

    const std::wstring fullNotes = TrimWide(root.GetWString("body"));
    const JsonValue* assets = root.Get("assets");
    std::wstring checksumUrl;
    std::wstring manifestUrl;

    if (assets && assets->type == JsonValue::Type::Array) {
        for (const auto& asset : assets->arrVal) {
            if (asset.type != JsonValue::Type::Object) continue;
            const std::wstring nameRaw = TrimWide(asset.GetWString("name"));
            const std::wstring nameLow = ToLowerWide(nameRaw);
            const std::wstring dlUrl = TrimWide(asset.GetWString("browser_download_url"));
            const uint64_t sz = asset.GetUInt64("size", 0);
            if (!IsAllowedGitHubDownloadUrl(dlUrl)) continue;

            if (ch == UpdateChannel::Trainer) {
                if (StartsWithIgnoreCase(nameLow, L"nrfw_openbeta_trainer_v") &&
                    EndsWithIgnoreCase(nameLow, L".exe") &&
                    nameLow.find(L"_dev") == std::wstring::npos) {
                    out.trainerExeName = nameRaw;
                    out.trainerExeUrl = dlUrl;
                    out.trainerExeSize = sz;
                }
            } else {
                if (nameLow == L"nrfw_zh_manifest.json") {
                    manifestUrl = dlUrl;
                } else if (nameLow == L"runtime_patch_delta.json") {
                    out.zhJsonUrl = dlUrl;
                    out.zhJsonSize = sz;
                } else if (nameLow == L"version.dll") {
                    out.zhDllUrl = dlUrl;
                    out.zhDllSize = sz;
                } else if (EndsWithIgnoreCase(nameLow, L".zip") &&
                           nameLow.find(L"standalone") != std::wstring::npos) {
                    out.zhZipName = nameRaw;
                    out.zhZipUrl = dlUrl;
                    out.zhZipSize = sz;
                }
            }

            if (checksumUrl.empty()) {
                const bool isChecksumFile =
                    (nameLow == L"sha256sums.txt" || nameLow == L"sha256sums" ||
                     nameLow == L"checksums.txt" ||
                     (nameLow.find(L"sha256") != std::wstring::npos &&
                      (EndsWithIgnoreCase(nameLow, L".txt") || nameLow.find(L'.') == std::wstring::npos)));
                if (isChecksumFile) checksumUrl = dlUrl;
            }
        }
    }

    if (ch == UpdateChannel::Trainer) {
        if (!out.trainerExeName.empty()) {
            out.trainerExeSha256 = ExtractSha256ForFileFromText(fullNotes, out.trainerExeName);
        }
        if (out.trainerExeSha256.empty() && !checksumUrl.empty() && !out.trainerExeName.empty()) {
            std::string sumRaw;
            std::wstring sumErr;
            if (HttpGetToString(checksumUrl, 65536, cancelFlag, cancelSlot, en, sumRaw, sumErr,
                                L"Accept: text/plain\r\nCache-Control: no-cache\r\n", namedProxy)) {
                out.trainerExeSha256 = ExtractSha256ForFileFromText(Utf8ToWide(sumRaw), out.trainerExeName);
            }
        }
    } else {
        // Way 1: Prefer nrfw_zh_manifest.json if attached (<= 16 KB)
        if (!manifestUrl.empty()) {
            std::string mfRaw;
            std::wstring mfErr;
            if (HttpGetToString(manifestUrl, 16384, cancelFlag, cancelSlot, en, mfRaw, mfErr,
                                L"Accept: application/json\r\nCache-Control: no-cache\r\n", namedProxy)) {
                JsonValue mf;
                JsonParser mfParser(mfRaw);
                if (mfParser.Parse(mf) && mf.type == JsonValue::Type::Object) {
                    if (const JsonValue* dllObj = mf.Get("dll"); dllObj && dllObj->type == JsonValue::Type::Object) {
                        const std::wstring sha = ToLowerWide(TrimWide(dllObj->GetWString("sha256")));
                        if (sha.size() == 64) out.remoteDllSha256 = sha;
                        if (out.zhDllSize == 0) out.zhDllSize = dllObj->GetUInt64("size", 0);
                    }
                    if (const JsonValue* jsonObj = mf.Get("json"); jsonObj && jsonObj->type == JsonValue::Type::Object) {
                        const std::wstring sha = ToLowerWide(TrimWide(jsonObj->GetWString("sha256")));
                        if (sha.size() == 64) out.remoteJsonSha256 = sha;
                        if (out.zhJsonSize == 0) out.zhJsonSize = jsonObj->GetUInt64("size", 0);
                    }
                }
            }
        }

        if (out.remoteDllSha256.empty()) {
            out.remoteDllSha256 = ExtractSha256ForFileFromText(fullNotes, kZhDllFileName);
        }
        if (out.remoteJsonSha256.empty()) {
            out.remoteJsonSha256 = ExtractSha256ForFileFromText(fullNotes, kZhJsonFileName);
        }
        if (!out.zhZipName.empty()) {
            out.remoteZipSha256 = ExtractSha256ForFileFromText(fullNotes, out.zhZipName);
        }

        if ((out.remoteDllSha256.empty() || out.remoteJsonSha256.empty()) && !checksumUrl.empty()) {
            std::string sumRaw;
            std::wstring sumErr;
            if (HttpGetToString(checksumUrl, 65536, cancelFlag, cancelSlot, en, sumRaw, sumErr,
                                L"Accept: text/plain\r\nCache-Control: no-cache\r\n", namedProxy)) {
                const std::wstring sumText = Utf8ToWide(sumRaw);
                if (out.remoteDllSha256.empty()) {
                    out.remoteDllSha256 = ExtractSha256ForFileFromText(sumText, kZhDllFileName);
                }
                if (out.remoteJsonSha256.empty()) {
                    out.remoteJsonSha256 = ExtractSha256ForFileFromText(sumText, kZhJsonFileName);
                }
                if (out.remoteZipSha256.empty() && !out.zhZipName.empty()) {
                    out.remoteZipSha256 = ExtractSha256ForFileFromText(sumText, out.zhZipName);
                }
            }
        }
    }

    std::wstring notes = fullNotes;
    if (notes.size() > 600) {
        size_t cut = 600;
        if (notes[cut - 1] >= 0xD800u && notes[cut - 1] <= 0xDBFFu) {
            --cut;
        }
        notes.resize(cut);
        notes += L"...";
    }

    std::wstring htmlUrl = TrimWide(root.GetWString("html_url"));
    if (!IsAllowedGitHubReleaseUrl(htmlUrl)) {
        htmlUrl = DefaultGitHubUrlFor(ch);
    }

    out.version = std::move(tag);
    out.publishedAt = std::move(pub);
    out.changelog = std::move(notes);
    out.externalUrl = DefaultQuarkUrlFor(ch);
    out.externalLabel = en ? kDefaultDomesticLabelEn : kDefaultDomesticLabelZh;
    out.githubUrl = std::move(htmlUrl);
    return true;
}

// Strict metadata-only fallback via magic.rinrei.de.
// Hard cap: 16 KB. Reads ONLY tag_name from github.com/<owner>/<repo>/releases/latest.
// NEVER used for asset downloads and NEVER exposed in UI/links.
bool FetchVersionViaFallback(UpdateChannel ch,
                             const std::atomic<bool>& cancelFlag,
                             CancellableHttpSlot& cancelSlot,
                             bool en,
                             std::wstring& outTagVersion) {
    outTagVersion.clear();
    const std::wstring fallbackUrl = std::wstring(kVersionFallbackPrefix) + DefaultGitHubUrlFor(ch);
    std::string body;
    std::wstring err;
    DWORD status = 0;
    if (!HttpGetToStringEx(
            fallbackUrl, kMaxFallbackBytes, cancelFlag, cancelSlot, en, body, err,
            L"Accept: application/json\r\nCache-Control: no-cache\r\n",
            {}, 5000, &status, false)) {
        return false;
    }
    JsonValue root;
    JsonParser parser(body);
    if (!parser.Parse(root) || root.type != JsonValue::Type::Object) {
        return false;
    }
    std::wstring tag = TrimWide(root.GetWString("tag_name"));
    if (!tag.empty() && (tag.front() == L'v' || tag.front() == L'V')) {
        tag.erase(tag.begin());
    }
    if (tag.empty()) return false;
    outTagVersion = std::move(tag);
    return true;
}

bool WriteZhVersionMetaFile(const std::wstring& gameDir,
                            const std::wstring& version,
                            const std::wstring& dllSha256,
                            const std::wstring& jsonSha256) {
    if (gameDir.empty() || version.empty()) return false;
    std::string json = "{\n";
    json += "  \"version\": " + JsonQuoteWide(version) + ",\n";
    json += "  \"gameDir\": " + JsonQuoteWide(StripTrailingSlashes(gameDir)) + ",\n";
    json += "  \"dllSha256\": " + JsonQuoteWide(ToLowerWide(dllSha256)) + ",\n";
    json += "  \"jsonSha256\": " + JsonQuoteWide(ToLowerWide(jsonSha256)) + "\n";
    json += "}\n";
    return WriteUtf8FileAtomic(JoinPath(gameDir, kZhVersionMetaFileName), json);
}

std::wstring ReadZhMetaFileVersion(const std::wstring& metaPath,
                                   const std::wstring& expectedGameDir,
                                   const std::wstring& localDllSha256,
                                   const std::wstring& localJsonSha256,
                                   bool requireScopeMatch) {
    std::string raw;
    if (!ReadFileToUtf8String(metaPath, 65536, raw)) {
        return {};
    }
    JsonValue root;
    JsonParser parser(raw);
    if (!parser.Parse(root) || root.type != JsonValue::Type::Object) {
        return {};
    }

    bool scopeMatched = false;
    const std::wstring metaDir = StripTrailingSlashes(TrimWide(root.GetWString("gameDir")));
    if (!metaDir.empty()) {
        if (!expectedGameDir.empty() &&
            ToLowerWide(metaDir) != ToLowerWide(StripTrailingSlashes(TrimWide(expectedGameDir)))) {
            return {}; // Stale metadata belonging to a different game directory
        }
        scopeMatched = true;
    }

    if (const JsonValue* files = root.Get("files"); files && files->type == JsonValue::Type::Object) {
        const std::wstring metaDllHash = ToLowerWide(TrimWide(files->GetWString("version.dll")));
        const std::wstring metaJsonHash = ToLowerWide(TrimWide(files->GetWString("runtime_patch_delta.json")));
        if (!metaDllHash.empty() && !localDllSha256.empty() && metaDllHash != localDllSha256) {
            return {}; // Stale metadata: version.dll on disk has changed
        }
        if (!metaJsonHash.empty() && !localJsonSha256.empty() && metaJsonHash != localJsonSha256) {
            return {}; // Stale metadata: runtime_patch_delta.json on disk has changed
        }
        if ((!metaDllHash.empty() && metaDllHash == localDllSha256) ||
            (!metaJsonHash.empty() && metaJsonHash == localJsonSha256)) {
            scopeMatched = true;
        }
    }

    if (requireScopeMatch && !scopeMatched) {
        return {};
    }

    static constexpr const char* kKeys[] = {"version", "patch_version", "release_version", "tag"};
    for (const char* key : kKeys) {
        std::wstring norm = NormalizeZhVersionString(root.GetWString(key));
        if (!norm.empty()) {
            return norm;
        }
    }
    return {};
}

std::wstring ReadLocalZhMetaVersion(const std::wstring& gameDir,
                                    const std::wstring& localDllSha256,
                                    const std::wstring& localJsonSha256,
                                    bool includeAppData = true) {
    if (!gameDir.empty()) {
        std::wstring ver = ReadZhMetaFileVersion(
            JoinPath(gameDir, kZhVersionMetaFileName), gameDir, localDllSha256, localJsonSha256, false);
        if (!ver.empty()) {
            return ver;
        }
    }
    if (includeAppData) {
        const std::wstring appDir = GetAppDataDir();
        if (!appDir.empty()) {
            std::wstring ver = ReadZhMetaFileVersion(
                JoinPath(appDir, kZhVersionMetaFileName), gameDir, localDllSha256, localJsonSha256, true);
            if (!ver.empty()) {
                return ver;
            }
        }
    }
    return {};
}

} // namespace

// ============================================================================
// UpdateManager::Impl
// ============================================================================

enum class ZhLocalState : uint8_t {
    NotFound = 0,
    NotInstalled = 1,
    Incomplete = 2,
    InstalledUnknown = 3,
    InstalledKnown = 4,
};

std::wstring FormatZhLocalVersion(ZhLocalState st, const std::wstring& knownVer, bool en) {
    switch (st) {
        case ZhLocalState::NotFound:         return LText(en, L"未检测到游戏目录", L"Game Folder Not Found");
        case ZhLocalState::NotInstalled:     return LText(en, L"未安装", L"Not Installed");
        case ZhLocalState::Incomplete:       return LText(en, L"文件不完整", L"Incomplete");
        case ZhLocalState::InstalledUnknown: return LText(en, L"已安装 (版本未识别)", L"Installed (Version Unverified)");
        case ZhLocalState::InstalledKnown:   return knownVer;
    }
    return LText(en, L"未安装", L"Not Installed");
}

struct SharedState {
    mutable SRWLOCK lock = SRWLOCK_INIT;
    UpdaterSnapshot snapshot{};
    std::wstring moonknightConfigFilePath;

    // Cached local nrfw_zh state & file hashes so SetEnglishUi never runs SHA-256 on the UI thread
    // and RunCheck can dynamically verify local files against GitHub Release SHA-256 checksums.
    ZhLocalState zhLocalState = ZhLocalState::NotFound;
    std::wstring zhCachedVersion;
    std::wstring zhCachedDllSha256;
    std::wstring zhCachedJsonSha256;

    // Cached remote asset details from direct GitHub Release check
    std::wstring zhRemoteDllUrl;
    uint64_t zhRemoteDllSize = 0;
    std::wstring zhRemoteDllSha256;
    std::wstring zhRemoteJsonUrl;
    uint64_t zhRemoteJsonSize = 0;
    std::wstring zhRemoteJsonSha256;
    std::wstring zhRemoteZipUrl;
    uint64_t zhRemoteZipSize = 0;
    std::wstring zhRemoteZipSha256;

    // Cached silent network/region/proxy probe (60s TTL)
    ULONGLONG lastProbeTick = 0;
    std::wstring workingNamedProxy;
    bool cachedOutboundOk = false;
    bool cachedIsChina = false;
    bool cachedProxyDetected = false;

    std::atomic<bool> cancelRequested{false};
    std::atomic<bool> englishUi{false};
    std::atomic<bool> trainerBusy{false};
    std::atomic<bool> zhPatchBusy{false};
    std::atomic<bool> f9Busy{false};
    CancellableHttpSlot trainerHttpSlot;
    CancellableHttpSlot zhPatchHttpSlot;
    HANDLE trainerThread = nullptr;
    HANDLE zhPatchThread = nullptr;
    HANDLE f9Thread = nullptr;

    void ComputeEffectiveRouteLocked() noexcept {
        if (snapshot.config.updateSource == UpdateSourcePref::GitHub) {
            snapshot.effectiveRoute = NetworkRoute::DirectGitHub;
            return;
        }
        if (snapshot.config.updateSource == UpdateSourcePref::Quark) {
            snapshot.effectiveRoute = NetworkRoute::DomesticQuark;
            return;
        }
        const bool directOk = snapshot.trainer.directDownloadReady ||
                              snapshot.zhPatch.directDownloadReady ||
                              (snapshot.outboundOk &&
                               (snapshot.trainer.githubReachable || snapshot.zhPatch.githubReachable));
        if (directOk) {
            snapshot.effectiveRoute = NetworkRoute::DirectGitHub;
        } else if (snapshot.isChinaRegion) {
            snapshot.effectiveRoute = NetworkRoute::DomesticQuark;
        } else {
            snapshot.effectiveRoute = NetworkRoute::Offline;
        }
    }

    std::wstring ProbeNetworkEnvironment(bool forceRefresh,
                                         CancellableHttpSlot& slot,
                                         bool& outOutboundOk,
                                         bool& outIsChina,
                                         bool& outProxyDetected) {
        const ULONGLONG now = GetTickCount64();
        {
            SrwSharedLock guard(lock);
            if (!forceRefresh && lastProbeTick != 0 && (now - lastProbeTick) < 60000ull) {
                outOutboundOk = cachedOutboundOk;
                outIsChina = cachedIsChina;
                outProxyDetected = cachedProxyDetected;
                return workingNamedProxy;
            }
        }

        // 1. Detect system IE proxy or common local proxy software ports (Clash/v2rayN/Sing-box)
        std::wstring ieProxy;
        const bool hasIeProxy = DetectIeProxyString(ieProxy);
        int localPort = 0;
        const bool hasLocalPort = DetectLocalProxyPort(localPort);
        const bool proxyFound = hasIeProxy || hasLocalPort;
        std::wstring fallbackProxy = ieProxy;
        if (fallbackProxy.empty() && hasLocalPort && localPort > 0) {
            const std::wstring hp = L"127.0.0.1:" + std::to_wstring(localPort);
            fallbackProxy = L"http=" + hp + L";https=" + hp;
        }

        // 2. Silent outbound 204 probe (Google/YouTube generate_204; zero payload, hidden from UI)
        auto try204 = [&](const std::wstring& proxy) -> bool {
            std::string body;
            std::wstring err;
            DWORD status = 0;
            if (HttpGetToStringEx(L"https://www.gstatic.com/generate_204", 0,
                                  cancelRequested, slot, false, body, err,
                                  L"Cache-Control: no-cache\r\n", proxy, 2500, &status, true) &&
                (status == 204 || status == 200)) {
                return true;
            }
            if (HttpGetToStringEx(L"https://www.youtube.com/generate_204", 0,
                                  cancelRequested, slot, false, body, err,
                                  L"Cache-Control: no-cache\r\n", proxy, 2500, &status, true) &&
                (status == 204 || status == 200)) {
                return true;
            }
            return false;
        };

        std::wstring chosenProxy;
        bool outboundOk = try204({});
        if (!outboundOk && !fallbackProxy.empty()) {
            outboundOk = try204(fallbackProxy);
            if (outboundOk) {
                chosenProxy = fallbackProxy;
            }
        }

        // 3. Region detection: local Windows geo/tz/lang refined by Cloudflare trace / ipinfo country
        bool isChina = DetectLocalChinaEnvironment();
        {
            std::string traceBody;
            std::wstring traceErr;
            DWORD status = 0;
            if (HttpGetToStringEx(L"https://1.1.1.1/cdn-cgi/trace", 4096,
                                  cancelRequested, slot, false, traceBody, traceErr,
                                  L"Cache-Control: no-cache\r\n", chosenProxy, 2000, &status, false) &&
                status == 200) {
                const size_t pos = traceBody.find("loc=");
                if (pos != std::string::npos && pos + 6 <= traceBody.size()) {
                    std::string code = traceBody.substr(pos + 4, 2);
                    for (char& c : code) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                    if (code.size() == 2 && std::isalpha(static_cast<unsigned char>(code[0])) &&
                        std::isalpha(static_cast<unsigned char>(code[1]))) {
                        isChina = (code == "CN");
                    }
                }
            } else if (HttpGetToStringEx(L"https://ipinfo.io/country", 128,
                                         cancelRequested, slot, false, traceBody, traceErr,
                                         L"Cache-Control: no-cache\r\n", chosenProxy, 2000, &status, false) &&
                       status == 200 && traceBody.size() >= 2) {
                size_t p = 0;
                while (p < traceBody.size() && std::isspace(static_cast<unsigned char>(traceBody[p]))) ++p;
                if (p + 2 <= traceBody.size()) {
                    std::string code = traceBody.substr(p, 2);
                    for (char& c : code) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                    if (std::isalpha(static_cast<unsigned char>(code[0])) &&
                        std::isalpha(static_cast<unsigned char>(code[1]))) {
                        isChina = (code == "CN");
                    }
                }
            }
        }

        {
            SrwExclusiveLock guard(lock);
            lastProbeTick = GetTickCount64();
            workingNamedProxy = chosenProxy;
            cachedOutboundOk = outboundOk;
            cachedIsChina = isChina;
            cachedProxyDetected = proxyFound;
            snapshot.outboundOk = outboundOk;
            snapshot.isChinaRegion = isChina;
            snapshot.proxyDetected = proxyFound;
            ComputeEffectiveRouteLocked();
        }
        outOutboundOk = outboundOk;
        outIsChina = isChina;
        outProxyDetected = proxyFound;
        return chosenProxy;
    }

    CancellableHttpSlot& HttpSlotRef(UpdateChannel ch) noexcept {
        return (ch == UpdateChannel::Trainer) ? trainerHttpSlot : zhPatchHttpSlot;
    }

    ChannelUpdateStatus& ChannelRefLocked(UpdateChannel ch) noexcept {
        return (ch == UpdateChannel::Trainer) ? snapshot.trainer : snapshot.zhPatch;
    }

    std::atomic<bool>& BusyFlag(UpdateChannel ch) noexcept {
        return (ch == UpdateChannel::Trainer) ? trainerBusy : zhPatchBusy;
    }

    HANDLE& ThreadHandleRef(UpdateChannel ch) noexcept {
        return (ch == UpdateChannel::Trainer) ? trainerThread : zhPatchThread;
    }

    void LoadConfigLocked() {
        const std::wstring exeDir = DirectoryOfPath(GetCurrentExePath());
        const std::wstring exeCfg = JoinPath(exeDir, kDefaultConfigFileName);
        const std::wstring appDir = GetAppDataDir();
        const std::wstring appCfg = appDir.empty() ? std::wstring{} : JoinPath(appDir, kDefaultConfigFileName);

        std::wstring chosenPath;
        std::string raw;
        if (FileExists(exeCfg) && ReadFileToUtf8String(exeCfg, 128 * 1024, raw)) {
            chosenPath = exeCfg;
        } else if (!appCfg.empty() && FileExists(appCfg) && ReadFileToUtf8String(appCfg, 128 * 1024, raw)) {
            chosenPath = appCfg;
        } else {
            raw = kBuiltinDefaultConfigJson;
            chosenPath = !appCfg.empty() ? appCfg : exeCfg;
        }
        moonknightConfigFilePath = chosenPath;

        UpdaterConfig cfg{};
        if (!raw.empty()) {
            JsonValue root;
            JsonParser parser(raw);
            if (parser.Parse(root) && root.type == JsonValue::Type::Object) {
                cfg.gameDirOverride = StripTrailingSlashes(TrimWide(root.GetWString("gameDirOverride")));
                const std::wstring langNorm = ToLowerWide(TrimWide(root.GetWString("language")));
                if (langNorm == L"zh" || langNorm == L"en") {
                    cfg.language = langNorm;
                } else {
                    cfg.language.clear();
                }
                cfg.updateSource = ParseUpdateSourcePref(TrimWide(root.GetWString("updateSource")));
                cfg.remoteEnabled = root.GetBool("remoteEnabled", false);
                const uint64_t rawPort = root.GetUInt64("remotePort", 0);
                if (rawPort == 0 || (rawPort >= 1024 && rawPort <= 65535)) {
                    cfg.remotePort = static_cast<int>(rawPort);
                } else {
                    cfg.remotePort = 0;
                }
                if (const JsonValue* pv = root.Get("remotePin"); pv && pv->type == JsonValue::Type::String) {
                    std::string pin = pv->strVal;
                    while (!pin.empty() && std::isspace(static_cast<unsigned char>(pin.front()))) pin.erase(pin.begin());
                    while (!pin.empty() && std::isspace(static_cast<unsigned char>(pin.back()))) pin.pop_back();
                    if (pin.size() > 8) pin.resize(8);
                    cfg.remotePin = std::move(pin);
                } else {
                    cfg.remotePin.clear();
                }
            }
        }
        snapshot.config = std::move(cfg);
    }

    bool SaveConfigLocked() {
        std::string json = "{\n";
        json += "  \"gameDirOverride\": " + JsonQuoteWide(snapshot.config.gameDirOverride) + ",\n";
        json += "  \"language\": " + JsonQuoteWide(snapshot.config.language) + ",\n";
        json += "  \"updateSource\": " + JsonQuoteWide(UpdateSourcePrefToWide(snapshot.config.updateSource)) + ",\n";
        json += std::string("  \"remoteEnabled\": ") + (snapshot.config.remoteEnabled ? "true" : "false") + ",\n";
        json += "  \"remotePort\": " + std::to_string(snapshot.config.remotePort) + ",\n";
        json += "  \"remotePin\": \"" + JsonEscapeUtf8(snapshot.config.remotePin) + "\"\n";
        json += "}\n";

        const std::wstring exeDir = DirectoryOfPath(GetCurrentExePath());
        const std::wstring exeCfg = JoinPath(exeDir, kDefaultConfigFileName);
        if (FileExists(exeCfg)) {
            if (WriteUtf8FileAtomic(exeCfg, json)) {
                moonknightConfigFilePath = exeCfg;
                return true;
            }
            // Do NOT silently fall back to %LOCALAPPDATA%, because LoadConfigLocked prefers exeCfg on next start.
            return false;
        }
        const std::wstring appDir = GetAppDataDir();
        if (!appDir.empty()) {
            const std::wstring appCfg = JoinPath(appDir, kDefaultConfigFileName);
            if (WriteUtf8FileAtomic(appCfg, json)) {
                moonknightConfigFilePath = appCfg;
                return true;
            }
        }
        if (WriteUtf8FileAtomic(exeCfg, json)) {
            moonknightConfigFilePath = exeCfg;
            return true;
        }
        return false;
    }

    void RefreshLocalStateInternal() {
        std::wstring overrideDir;
        {
            SrwSharedLock guard(lock);
            overrideDir = snapshot.config.gameDirOverride;
        }

        std::wstring gameDir;
        if (!overrideDir.empty() && IsValidGameDirectory(overrideDir)) {
            gameDir = overrideDir;
        } else {
            gameDir = UpdateManager::DetectGameDirectory();
        }
        const bool running = UpdateManager::IsGameProcessRunning();

        const bool en = englishUi.load(std::memory_order_acquire);
        bool zhDetected = false;
        ZhLocalState st = ZhLocalState::NotFound;
        std::wstring knownVer;
        std::wstring dllHash;
        std::wstring jsonHash;

        if (!gameDir.empty()) {
            const std::wstring dllPath = JoinPath(gameDir, kZhDllFileName);
            const std::wstring jsonPath = JoinPath(gameDir, kZhJsonFileName);
            const bool hasDll = FileExists(dllPath);
            const bool hasJson = FileExists(jsonPath);
            if (hasDll && hasJson) {
                zhDetected = true;
                std::wstring dummyErr;
                ComputeFileSha256(dllPath, dllHash, dummyErr);
                ComputeFileSha256(jsonPath, jsonHash, dummyErr);

                // Layered local version resolution:
                // 1. Exact known (version.dll, runtime_patch_delta.json) SHA-256 release pair
                // 2. PE VS_VERSION_INFO on version.dll (future-proof if .rc is added)
                // 3. Embedded kProxyVersion ("vX.Y.Z-standalone") in version.dll (v0.2.6..v0.3.2+)
                // 4. Local nrfw_zh_version.json inside gameDir
                // 5. Top-level metadata fields in runtime_patch_delta.json
                // 6. Latest startup banner in nrfw_zh_patch.log
                // 7. %LOCALAPPDATA%\NRFWOpenBetaTrainer\nrfw_zh_version.json fallback
                std::wstring resolved = MatchKnownZhReleaseVersion(dllHash, jsonHash);
                if (resolved.empty()) {
                    resolved = ReadPeFileVersion(dllPath);
                }
                if (resolved.empty()) {
                    resolved = ReadEmbeddedZhProxyVersion(dllPath);
                }
                if (resolved.empty()) {
                    resolved = ReadLocalZhMetaVersion(gameDir, dllHash, jsonHash, false);
                }
                if (resolved.empty()) {
                    resolved = ReadDeltaJsonMetaVersion(jsonPath);
                }
                if (resolved.empty()) {
                    resolved = ReadZhPatchLogVersion(gameDir);
                }
                if (resolved.empty()) {
                    resolved = ReadLocalZhMetaVersion(gameDir, dllHash, jsonHash, true);
                }

                if (!resolved.empty()) {
                    st = ZhLocalState::InstalledKnown;
                    knownVer = std::move(resolved);
                } else {
                    st = ZhLocalState::InstalledUnknown;
                }
            } else if (hasDll || hasJson) {
                zhDetected = false;
                st = ZhLocalState::Incomplete;
            } else {
                zhDetected = false;
                st = ZhLocalState::NotInstalled;
            }
        }

        SrwExclusiveLock guard(lock);
        zhLocalState = st;
        zhCachedVersion = knownVer;
        zhCachedDllSha256 = zhDetected ? std::move(dllHash) : std::wstring{};
        zhCachedJsonSha256 = zhDetected ? std::move(jsonHash) : std::wstring{};
        snapshot.detectedGameDir = std::move(gameDir);
        snapshot.gameRunning = running;
        snapshot.trainer.channel = UpdateChannel::Trainer;
        snapshot.trainer.localVersion = kTrainerVersion;
        snapshot.zhPatch.channel = UpdateChannel::ZhPatch;
        snapshot.zhPatch.zhPatchDetected = zhDetected;
        snapshot.zhPatch.localVersion = FormatZhLocalVersion(st, knownVer, en);
    }

    void SetChannelError(UpdateChannel ch, const std::wstring& msg) {
        SrwExclusiveLock guard(lock);
        auto& st = ChannelRefLocked(ch);
        st.phase = UpdatePhase::Error;
        st.lastSuccess = false;
        st.statusMessage = msg;
        st.statusSeq++;
    }

    void RunCheck(UpdateChannel ch) {
        RefreshLocalStateInternal();
        const bool en = englishUi.load(std::memory_order_acquire);

        std::wstring localVer;
        bool zhDetected = false;
        ZhLocalState zhState = ZhLocalState::NotFound;
        std::wstring localDllSha256;
        std::wstring localJsonSha256;
        {
            SrwExclusiveLock guard(lock);
            auto& st = ChannelRefLocked(ch);
            localVer = (ch == UpdateChannel::Trainer) ? std::wstring(kTrainerVersion) : zhCachedVersion;
            zhDetected = st.zhPatchDetected;
            zhState = zhLocalState;
            localDllSha256 = zhCachedDllSha256;
            localJsonSha256 = zhCachedJsonSha256;
            st.phase = UpdatePhase::Checking;
            st.lastSuccess = true;
            st.progressPercent = 0;
            st.progressStage.clear();
            st.waitingForGameClose = false;
            st.statusMessage = (ch == UpdateChannel::Trainer)
                                   ? LText(en, L"正在检测修改器最新版本...", L"Checking latest trainer release...")
                                   : LText(en, L"正在检测汉化包最新版本...", L"Checking latest ZH patch release...");
            st.statusSeq++;
        }

        // Silent background probe: proxy/TUN, outbound 204, region
        bool outboundOk = false;
        bool isChina = false;
        bool proxyDetected = false;
        const std::wstring namedProxy = ProbeNetworkEnvironment(
            false, HttpSlotRef(ch), outboundOk, isChina, proxyDetected);

        ParsedChannelManifest parsed{};
        std::wstring ghErr;
        if (!MoonKnightFetchGitHubRelease(ch, cancelRequested, HttpSlotRef(ch), en, namedProxy, parsed, ghErr)) {
            // Strict metadata-only fallback via magic.rinrei.de (tag_name ONLY, <= 16 KB, zero downloads!)
            std::wstring fallbackTag;
            const bool gotFallback = !cancelRequested.load(std::memory_order_acquire) &&
                                     FetchVersionViaFallback(ch, cancelRequested, HttpSlotRef(ch), en, fallbackTag);
            const bool enNow = englishUi.load(std::memory_order_acquire);
            SrwExclusiveLock guard(lock);
            auto& st = ChannelRefLocked(ch);
            st.githubReachable = false;
            st.directDownloadReady = false;
            st.downloadUrl.clear();
            st.secondaryDownloadUrl.clear();
            st.secondarySha256.clear();
            st.checkedViaFallback = gotFallback;
            if (gotFallback) {
                st.remoteVersion = fallbackTag;
                bool hasUpd = false;
                if (ch == UpdateChannel::Trainer) {
                    hasUpd = (UpdateManager::CompareSemVer(kTrainerVersion, fallbackTag) < 0);
                } else {
                    hasUpd = !zhDetected || (zhState == ZhLocalState::InstalledKnown &&
                                             UpdateManager::CompareSemVer(localVer, fallbackTag) < 0);
                }
                st.updateAvailable = hasUpd;
                st.phase = hasUpd ? UpdatePhase::UpdateAvailable : UpdatePhase::UpToDate;
                st.lastSuccess = true;
                st.statusMessage = hasUpd
                    ? LStr(enNow,
                           L"发现新版本 v" + fallbackTag + L"（直连受限，请前往官方夸克网盘下载）",
                           L"New version v" + fallbackTag + L" available (direct GitHub unreachable)")
                    : LStr(enNow,
                           L"已是最新版本 (v" + st.localVersion + L")",
                           L"Up to date (v" + st.localVersion + L")");
            } else {
                st.updateAvailable = false;
                st.phase = UpdatePhase::Error;
                st.lastSuccess = false;
                if (cancelRequested.load(std::memory_order_acquire)) {
                    st.statusMessage = LText(enNow, L"检测更新已取消", L"Update check canceled");
                } else if (!ghErr.empty()) {
                    st.statusMessage = LStr(enNow,
                                            ghErr + L"（可前往官方夸克网盘下载最新版）",
                                            ghErr + L" — check your network or Quark Drive link");
                } else {
                    st.statusMessage = LStr(enNow,
                                            L"暂无法连接到更新服务器，请使用夸克网盘链接",
                                            L"Update server unreachable — check your network");
                }
            }
            ComputeEffectiveRouteLocked();
            st.statusSeq++;
            return;
        }

        // Determine primary asset URL & ZH update kind (Way 1 manifest + ZIP fallback)
        std::wstring primaryUrl;
        std::wstring pkgName;
        uint64_t pkgSize = 0;
        std::wstring pkgSha;
        std::wstring secUrl;
        std::wstring secSha;
        ZhUpdateKind zhKind = ZhUpdateKind::None;

        bool hasUpdate = false;
        bool matchedRemoteReleaseHash = false;
        bool zhUnverifiedInstalled = false;

        if (ch == UpdateChannel::Trainer) {
            hasUpdate = (UpdateManager::CompareSemVer(kTrainerVersion, parsed.version) < 0);
            primaryUrl = parsed.trainerExeUrl;
            pkgName = !parsed.trainerExeName.empty()
                          ? parsed.trainerExeName
                          : (L"NRFW_OpenBeta_Trainer_v" + parsed.version + L".exe");
            pkgSize = parsed.trainerExeSize;
            pkgSha = parsed.trainerExeSha256;
        } else {
            if (zhDetected) {
                const bool haveRemoteDll = !parsed.remoteDllSha256.empty();
                const bool haveRemoteJson = !parsed.remoteJsonSha256.empty();
                const bool dllMatches = haveRemoteDll && !localDllSha256.empty() &&
                                        localDllSha256 == parsed.remoteDllSha256;
                const bool jsonMatches = haveRemoteJson && !localJsonSha256.empty() &&
                                         localJsonSha256 == parsed.remoteJsonSha256;
                if (haveRemoteDll && haveRemoteJson) {
                    matchedRemoteReleaseHash = (dllMatches && jsonMatches);
                } else if (haveRemoteDll && zhState == ZhLocalState::InstalledUnknown) {
                    matchedRemoteReleaseHash = dllMatches;
                } else if (haveRemoteJson && zhState == ZhLocalState::InstalledUnknown) {
                    matchedRemoteReleaseHash = jsonMatches;
                }
            }

            if (matchedRemoteReleaseHash) {
                zhState = ZhLocalState::InstalledKnown;
                localVer = parsed.version;
                hasUpdate = false;
            } else if (!zhDetected) {
                hasUpdate = true;
            } else if (zhState == ZhLocalState::InstalledKnown) {
                hasUpdate = (UpdateManager::CompareSemVer(localVer, parsed.version) < 0);
            } else {
                zhUnverifiedInstalled = true;
                hasUpdate = false;
            }

            if (hasUpdate || zhUnverifiedInstalled) {
                const bool localDllMatchesRemote =
                    zhDetected && !localDllSha256.empty() &&
                    !parsed.remoteDllSha256.empty() &&
                    localDllSha256 == parsed.remoteDllSha256;
                if (localDllMatchesRemote && !parsed.zhJsonUrl.empty()) {
                    zhKind = ZhUpdateKind::JsonOnly;
                    pkgName = kZhJsonFileName;
                    pkgSize = parsed.zhJsonSize;
                    pkgSha = parsed.remoteJsonSha256;
                    primaryUrl = parsed.zhJsonUrl;
                } else if (!parsed.zhDllUrl.empty() && !parsed.zhJsonUrl.empty()) {
                    zhKind = ZhUpdateKind::CoreDll;
                    pkgName = L"version.dll + runtime_patch_delta.json";
                    pkgSize = parsed.zhDllSize + parsed.zhJsonSize;
                    pkgSha = parsed.remoteDllSha256;
                    primaryUrl = parsed.zhDllUrl;
                    secUrl = parsed.zhJsonUrl;
                    secSha = parsed.remoteJsonSha256;
                } else if (!parsed.zhZipUrl.empty()) {
                    zhKind = ZhUpdateKind::CoreDll;
                    pkgName = !parsed.zhZipName.empty() ? parsed.zhZipName : L"NRFW_OpenBeta_ZH_Standalone.zip";
                    pkgSize = parsed.zhZipSize;
                    pkgSha = parsed.remoteZipSha256;
                    primaryUrl = parsed.zhZipUrl;
                }
            }
        }

        // Silent 1-byte GitHub CDN asset probe to verify downloads won't stall
        bool assetProbeOk = false;
        if (outboundOk && !primaryUrl.empty() && !cancelRequested.load(std::memory_order_acquire)) {
            assetProbeOk = ProbeAsset1Byte(primaryUrl, cancelRequested, HttpSlotRef(ch), namedProxy);
        }
        const bool directReady = outboundOk && (primaryUrl.empty() ? true : assetProbeOk);

        const bool enNow = englishUi.load(std::memory_order_acquire);
        SrwExclusiveLock guard(lock);
        if (ch == UpdateChannel::ZhPatch) {
            if (matchedRemoteReleaseHash) {
                zhLocalState = ZhLocalState::InstalledKnown;
                zhCachedVersion = parsed.version;
            }
            zhRemoteDllUrl = parsed.zhDllUrl;
            zhRemoteDllSize = parsed.zhDllSize;
            zhRemoteDllSha256 = parsed.remoteDllSha256;
            zhRemoteJsonUrl = parsed.zhJsonUrl;
            zhRemoteJsonSize = parsed.zhJsonSize;
            zhRemoteJsonSha256 = parsed.remoteJsonSha256;
            zhRemoteZipUrl = parsed.zhZipUrl;
            zhRemoteZipSize = parsed.zhZipSize;
            zhRemoteZipSha256 = parsed.remoteZipSha256;
        }
        auto& st = ChannelRefLocked(ch);
        st.localVersion = (ch == UpdateChannel::Trainer)
                              ? std::wstring(kTrainerVersion)
                              : FormatZhLocalVersion(zhLocalState, zhCachedVersion, enNow);
        st.remoteVersion = parsed.version;
        st.publishedAt = parsed.publishedAt;
        st.changelog = parsed.changelog;
        st.externalUrl = DefaultQuarkUrlFor(ch);
        st.externalLabel = enNow ? kDefaultDomesticLabelEn : kDefaultDomesticLabelZh;
        st.githubUrl = parsed.githubUrl;
        st.packageName = pkgName;
        st.packageSizeBytes = pkgSize;
        st.packageSha256 = pkgSha;
        st.downloadUrl = primaryUrl;
        st.secondaryDownloadUrl = secUrl;
        st.secondarySha256 = secSha;
        st.zhUpdateKind = zhKind;
        st.githubReachable = true;
        st.checkedViaFallback = false;
        st.directDownloadReady = directReady;
        st.updateAvailable = hasUpdate;
        st.lastSuccess = true;
        st.progressPercent = 0;
        st.progressStage.clear();

        if (zhUnverifiedInstalled) {
            st.phase = UpdatePhase::Idle;
            st.statusMessage = LStr(
                enNow,
                L"已检测到本地汉化包（版本未识别），最新为 v" + parsed.version,
                L"Local ZH patch detected (unverified); latest is v" + parsed.version);
        } else if (!hasUpdate) {
            st.phase = UpdatePhase::UpToDate;
            st.statusMessage = (ch == UpdateChannel::Trainer)
                                   ? LStr(enNow,
                                          L"修改器已是最新版本 (v" + st.localVersion + L")",
                                          L"Trainer is up to date (v" + st.localVersion + L")")
                                   : LStr(enNow,
                                          L"汉化包已是最新版本 (v" + st.localVersion + L")",
                                          L"ZH patch is up to date (v" + st.localVersion + L")");
        } else {
            st.phase = UpdatePhase::UpdateAvailable;
            if (ch == UpdateChannel::Trainer) {
                st.statusMessage = LStr(enNow,
                                        L"发现修改器新版本 v" + parsed.version,
                                        L"Trainer v" + parsed.version + L" available");
            } else if (zhKind == ZhUpdateKind::JsonOnly) {
                st.statusMessage = LStr(enNow,
                                        L"发现词库热更新 v" + parsed.version + L"（免关游戏，自动 F9 重载）",
                                        L"ZH JSON hot-update v" + parsed.version + L" available (live F9 reload)");
            } else {
                st.statusMessage = LStr(enNow,
                                        L"发现汉化核心更新 v" + parsed.version + L"（含 version.dll，需先关游戏）",
                                        L"ZH core update v" + parsed.version + L" available (close game first)");
            }
        }
        ComputeEffectiveRouteLocked();
        st.statusSeq++;
    }

    void RunTrainerSelfUpdate() {
        const bool en = englishUi.load(std::memory_order_acquire);
        std::wstring url;
        std::wstring expectedSha;
        std::wstring remoteVer;
        uint64_t expectedSize = 0;
        std::wstring proxy;
        {
            SrwExclusiveLock guard(lock);
            auto& st = snapshot.trainer;
            url = st.downloadUrl;
            expectedSha = ToLowerWide(st.packageSha256);
            remoteVer = st.remoteVersion;
            expectedSize = st.packageSizeBytes;
            proxy = workingNamedProxy;
            if (!IsAllowedGitHubDownloadUrl(url) || remoteVer.empty()) {
                st.phase = UpdatePhase::Error;
                st.lastSuccess = false;
                st.statusMessage = LText(en, L"未找到官方 GitHub 安装包地址，请先重新检测或使用夸克网盘",
                                         L"Official GitHub installer asset not found — recheck or use Quark Drive");
                st.statusSeq++;
                return;
            }
            st.phase = UpdatePhase::Downloading;
            st.progressPercent = 4;
            st.progressStage = LText(en, L"正在连接 GitHub 下载安装包...", L"Connecting to GitHub...");
            st.lastSuccess = true;
            st.statusSeq++;
        }

        const std::wstring tempDir = GetTempDirPath();
        const DWORD pid = GetCurrentProcessId();
        const std::wstring stagedExe = JoinPath(tempDir, L"NRFW_Trainer_Update_" + std::to_wstring(pid) + L".exe");
        const std::wstring dlErrPrefix = LText(en, L"下载失败：", L"Download failed: ");
        std::wstring err;
        const bool dlOk = HttpDownloadToFile(
            url, stagedExe, expectedSize, cancelRequested, trainerHttpSlot, en, proxy,
            [&](int pct, uint64_t got, uint64_t total) {
                SrwExclusiveLock guard(lock);
                auto& st = snapshot.trainer;
                st.progressPercent = 5 + (pct * 75) / 100;
                st.progressStage = en
                    ? (L"Downloading installer (" + FormatBytesHuman(got) +
                       (total > 0 ? L" / " + FormatBytesHuman(total) : L"") + L")...")
                    : (L"正在下载安装包 (" + FormatBytesHuman(got) +
                       (total > 0 ? L" / " + FormatBytesHuman(total) : L"") + L")...");
                st.statusSeq++;
            },
            err);
        if (!dlOk) {
            DeleteFileW(stagedExe.c_str());
            SetChannelError(UpdateChannel::Trainer, dlErrPrefix + err);
            return;
        }

        // Verify size >= 1 MB, MZ header, and SHA-256
        {
            SrwExclusiveLock guard(lock);
            snapshot.trainer.phase = UpdatePhase::Verifying;
            snapshot.trainer.progressPercent = 85;
            snapshot.trainer.progressStage = LText(en, L"正在校验安装包完整性与 SHA-256...", L"Verifying SHA-256...");
            snapshot.trainer.statusSeq++;
        }
        if (GetFileSizeBytes(stagedExe) < 1024ull * 1024ull) {
            DeleteFileW(stagedExe.c_str());
            SetChannelError(UpdateChannel::Trainer,
                            LText(en, L"下载的安装包体积异常，已中止升级", L"Downloaded installer is too small"));
            return;
        }
        {
            ScopedHandle fh(CreateFileW(stagedExe.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
            char mz[2] = {};
            DWORD rd = 0;
            if (!fh.Valid() || !ReadFile(fh.h, mz, 2, &rd, nullptr) || rd != 2 || mz[0] != 'M' || mz[1] != 'Z') {
                DeleteFileW(stagedExe.c_str());
                SetChannelError(UpdateChannel::Trainer,
                                LText(en, L"下载文件不是有效的 Windows 可执行文件", L"Downloaded file is not a valid PE executable"));
                return;
            }
        }
        if (expectedSha.size() == 64) {
            std::wstring actualSha;
            std::wstring shaErr;
            if (!ComputeFileSha256(stagedExe, actualSha, shaErr) || actualSha != expectedSha) {
                DeleteFileW(stagedExe.c_str());
                SetChannelError(UpdateChannel::Trainer,
                                LText(en, L"SHA-256 校验失败，已删除损坏文件", L"SHA-256 verification failed"));
                return;
            }
        }

        RestartWithVerifiedTrainer(stagedExe, remoteVer);
    }

    void RestartWithVerifiedTrainer(const std::wstring& stagedExe, const std::wstring& remoteVer) {
        const bool en = englishUi.load(std::memory_order_acquire);
        const DWORD pid = GetCurrentProcessId();
        const std::wstring tempDir = DirectoryOfPath(stagedExe);
        const std::wstring curExe = GetCurrentExePath();
        const std::wstring curDir = DirectoryOfPath(curExe);
        const size_t slash = curExe.find_last_of(L"\\/");
        const std::wstring curBase = (slash == std::wstring::npos) ? curExe : curExe.substr(slash + 1);
        const bool isVersionedName = StartsWithIgnoreCase(curBase, L"NRFW_OpenBeta_Trainer_v") &&
                                     curBase.find(L"_DEV") == std::wstring::npos;
        const std::wstring targetExe = isVersionedName
            ? JoinPath(curDir, L"NRFW_OpenBeta_Trainer_v" + remoteVer + L".exe")
            : curExe;
        const std::wstring eventName = L"Local\\NRFW_UpdateReady_" + std::to_wstring(pid) +
                                       L"_" + std::to_wstring(GetTickCount64());
        ScopedHandle ready(CreateEventW(nullptr, TRUE, FALSE, eventName.c_str()));
        wchar_t sysDir[MAX_PATH]{};
        const UINT sysLen = GetSystemDirectoryW(sysDir, MAX_PATH);
        if (!ready.Valid() || sysLen == 0 || sysLen >= MAX_PATH || curDir.empty()) {
            DeleteFileW(stagedExe.c_str());
            SetChannelError(UpdateChannel::Trainer,
                            LText(en, L"无法准备更新重启程序", L"Could not prepare the update helper"));
            return;
        }
        const std::wstring helperPs1 = JoinPath(tempDir, L"nrfw_apply_update_" + std::to_wstring(pid) + L".ps1");
        std::wstring ps = L"$ErrorActionPreference = 'Stop'\r\n";
        ps += L"$parentId = " + std::to_wstring(pid) + L"\r\n";
        ps += L"$eventName = '" + eventName + L"'\r\n";
        ps += L"$src = '" + EscapePsSingleQuote(stagedExe) + L"'\r\n";
        ps += L"$dst = '" + EscapePsSingleQuote(targetExe) + L"'\r\n";
        ps += L"$old = '" + EscapePsSingleQuote(curExe) + L"'\r\n";
        // Stage beside the destination before allowing the UI to close. This also
        // keeps the final rename on one volume when TEMP is on another drive.
        ps += LR"ps(
$dir = [IO.Path]::GetDirectoryName($dst)
$pending = [IO.Path]::Combine($dir, [IO.Path]::GetRandomFileName())
$backup = $pending + '.bak'
try {
    $parent = [Diagnostics.Process]::GetProcessById($parentId)
    if ([IO.Directory]::Exists($dst)) { throw 'Invalid update destination' }
    if ($old -ne $dst -and [IO.File]::Exists($dst)) {
        [IO.File]::Open($dst, 'Open', 'ReadWrite', 'None').Dispose()
    }
    [IO.File]::Move($src, $pending)
    $ready = [Threading.EventWaitHandle]::OpenExisting($eventName)
    [void]$ready.Set()
    $ready.Dispose()
    if (!$parent.WaitForExit(30000)) { throw 'Trainer did not exit' }

    if ([IO.File]::Exists($dst)) {
        [IO.File]::Replace($pending, $dst, $backup)
    } else {
        [IO.File]::Move($pending, $dst)
    }
    try {
        Start-Process -FilePath $dst -WorkingDirectory $dir -WindowStyle Normal
    } catch {
        if ([IO.File]::Exists($backup)) { [IO.File]::Replace($backup, $dst, $pending) }
        throw
    }
    if ($old -ne $dst) { Remove-Item -LiteralPath $old -Force -ErrorAction SilentlyContinue }
    Remove-Item -LiteralPath $backup -Force -ErrorAction SilentlyContinue
} finally {
    Remove-Item -LiteralPath $pending -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $PSCommandPath -Force -ErrorAction SilentlyContinue
}
)ps";

        std::string psUtf8 = "\xEF\xBB\xBF" + WideToUtf8(ps);
        if (!WriteUtf8FileAtomic(helperPs1, psUtf8)) {
            DeleteFileW(stagedExe.c_str());
            SetChannelError(UpdateChannel::Trainer,
                            LText(en, L"无法创建升级重启脚本", L"Failed to create update helper script"));
            return;
        }

        const std::wstring psExe = JoinPath(sysDir, L"WindowsPowerShell\\v1.0\\powershell.exe");
        std::wstring cmdLine = L"\"" + psExe + L"\" -NoProfile -NonInteractive -ExecutionPolicy Bypass -WindowStyle Hidden -File \"" + helperPs1 + L"\"";
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION pi{};
        // DETACHED_PROCESS can make Windows PowerShell exit 0 without running -File.
        if (!CreateProcessW(psExe.c_str(), cmdLine.data(), nullptr, nullptr, FALSE,
                            CREATE_NO_WINDOW, nullptr, tempDir.c_str(), &si, &pi)) {
            DeleteFileW(helperPs1.c_str());
            DeleteFileW(stagedExe.c_str());
            SetChannelError(UpdateChannel::Trainer,
                            LText(en, L"启动升级重启脚本失败", L"Failed to launch update helper"));
            return;
        }
        CloseHandle(pi.hThread);
        ScopedHandle helper(pi.hProcess);
        const HANDLE waits[] = {helper.h, ready.h};
        if (WaitForMultipleObjects(2, waits, FALSE, 10000) != WAIT_OBJECT_0 + 1) {
            DeleteFileW(helperPs1.c_str());
            DeleteFileW(stagedExe.c_str());
            SetChannelError(UpdateChannel::Trainer,
                            LText(en, L"更新脚本未就绪，请检查目录写入权限或手动下载新版",
                                      L"Update helper not ready. Check folder permissions or download manually."));
            return;
        }

        SrwExclusiveLock guard(lock);
        snapshot.trainer.phase = UpdatePhase::Restarting;
        snapshot.trainer.progressPercent = 100;
        snapshot.trainer.progressStage = LText(en, L"校验通过，正在自动关闭并启动新版...", L"Verified — restarting into new version...");
        snapshot.trainer.selfUpdateRestartPending = true;
        snapshot.trainer.lastSuccess = true;
        snapshot.trainer.statusMessage = LStr(en,
            L"修改器即将自动重启至 v" + remoteVer,
            L"Restarting trainer into v" + remoteVer);
        snapshot.trainer.statusSeq++;
    }

    void RunZhPatchUpdate(bool allowWaitForGameClose) {
        RefreshLocalStateInternal();
        const bool en = englishUi.load(std::memory_order_acquire);
        std::wstring gameDir;
        ZhUpdateKind kind = ZhUpdateKind::None;
        std::wstring remoteVer;
        std::wstring jsonUrl, jsonSha, dllUrl, dllSha, zipUrl, zipSha;
        uint64_t jsonSize = 0, dllSize = 0, zipSize = 0;
        std::wstring proxy;
        std::wstring localDllSha;
        bool gameRunning = false;
        {
            SrwSharedLock guard(lock);
            gameDir = snapshot.detectedGameDir;
            kind = snapshot.zhPatch.zhUpdateKind;
            remoteVer = snapshot.zhPatch.remoteVersion;
            jsonUrl = zhRemoteJsonUrl;
            jsonSize = zhRemoteJsonSize;
            jsonSha = ToLowerWide(zhRemoteJsonSha256);
            dllUrl = zhRemoteDllUrl;
            dllSize = zhRemoteDllSize;
            dllSha = ToLowerWide(zhRemoteDllSha256);
            zipUrl = zhRemoteZipUrl;
            zipSize = zhRemoteZipSize;
            zipSha = ToLowerWide(zhRemoteZipSha256);
            proxy = workingNamedProxy;
            localDllSha = zhCachedDllSha256;
            gameRunning = snapshot.gameRunning;
        }

        if (gameDir.empty() || !IsValidGameDirectory(gameDir)) {
            SetChannelError(UpdateChannel::ZhPatch,
                            LText(en, L"未找到游戏目录，请先在右侧手动指定 NoRestForTheWicked 路径",
                                  L"Game folder not found — set NoRestForTheWicked path first"));
            return;
        }

        const std::wstring tempDir = GetTempDirPath();
        const DWORD pid = GetCurrentProcessId();

        // Case 1: Way 1 JSON-only hot update (safe while game is running!)
        if (kind == ZhUpdateKind::JsonOnly && IsAllowedGitHubDownloadUrl(jsonUrl)) {
            {
                SrwExclusiveLock guard(lock);
                auto& st = snapshot.zhPatch;
                st.phase = UpdatePhase::Downloading;
                st.waitingForGameClose = false;
                st.progressPercent = 8;
                st.progressStage = LText(en, L"正在下载 runtime_patch_delta.json...", L"Downloading runtime_patch_delta.json...");
                st.lastSuccess = true;
                st.statusSeq++;
            }
            const std::wstring stagedJson = JoinPath(tempDir, L"nrfw_zh_delta_" + std::to_wstring(pid) + L".json");
            std::wstring err;
            if (!HttpDownloadToFile(
                    jsonUrl, stagedJson, jsonSize, cancelRequested, zhPatchHttpSlot, en, proxy,
                    [&](int pct, uint64_t, uint64_t) {
                        SrwExclusiveLock guard(lock);
                        snapshot.zhPatch.progressPercent = 8 + (pct * 64) / 100;
                        snapshot.zhPatch.statusSeq++;
                    },
                    err)) {
                DeleteFileW(stagedJson.c_str());
                SetChannelError(UpdateChannel::ZhPatch,
                                LStr(en, L"词库下载失败：" + err, L"JSON download failed: " + err));
                return;
            }
            {
                SrwExclusiveLock guard(lock);
                snapshot.zhPatch.phase = UpdatePhase::Verifying;
                snapshot.zhPatch.progressPercent = 78;
                snapshot.zhPatch.progressStage = LText(en, L"正在校验词库 JSON...", L"Verifying JSON...");
                snapshot.zhPatch.statusSeq++;
            }
            std::string rawCheck;
            if (!ReadFileToUtf8String(stagedJson, 32u * 1024u * 1024u, rawCheck) || rawCheck.empty()) {
                DeleteFileW(stagedJson.c_str());
                SetChannelError(UpdateChannel::ZhPatch, LText(en, L"词库文件无效或为空", L"Invalid JSON file"));
                return;
            }
            size_t ws = 0;
            while (ws < rawCheck.size() && (rawCheck[ws] == ' ' || rawCheck[ws] == '\r' || rawCheck[ws] == '\n' || rawCheck[ws] == '\t' || static_cast<unsigned char>(rawCheck[ws]) >= 0xEF)) ++ws;
            if (ws >= rawCheck.size() || (rawCheck[ws] != '{' && rawCheck[ws] != '[')) {
                DeleteFileW(stagedJson.c_str());
                SetChannelError(UpdateChannel::ZhPatch, LText(en, L"下载的词库不是有效 JSON", L"Downloaded file is not JSON"));
                return;
            }
            std::wstring actualJsonSha;
            std::wstring shaErr;
            if (!ComputeFileSha256(stagedJson, actualJsonSha, shaErr) ||
                (jsonSha.size() == 64 && actualJsonSha != jsonSha)) {
                DeleteFileW(stagedJson.c_str());
                SetChannelError(UpdateChannel::ZhPatch, LText(en, L"词库 SHA-256 校验失败", L"JSON SHA-256 mismatch"));
                return;
            }
            {
                SrwExclusiveLock guard(lock);
                snapshot.zhPatch.phase = UpdatePhase::Applying;
                snapshot.zhPatch.progressPercent = 90;
                snapshot.zhPatch.progressStage = LText(en, L"正在写入游戏目录...", L"Replacing runtime_patch_delta.json...");
                snapshot.zhPatch.statusSeq++;
            }
            const std::wstring destJson = JoinPath(gameDir, kZhJsonFileName);
            if (!MoveFileExW(stagedJson.c_str(), destJson.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)) {
                DeleteFileW(stagedJson.c_str());
                SetChannelError(UpdateChannel::ZhPatch, LText(en, L"写入游戏目录失败（请检查目录权限）", L"Failed to write game folder"));
                return;
            }
            WriteZhVersionMetaFile(gameDir, remoteVer, localDllSha, actualJsonSha);
            std::wstring reloadMsg;
            bool reloaded = false;
            if (UpdateManager::IsGameProcessRunning()) {
                {
                    SrwExclusiveLock guard(lock);
                    snapshot.zhPatch.progressPercent = 96;
                    snapshot.zhPatch.progressStage = LText(en, L"正在发送 F9 热重载指令...", L"Sending F9 hot-reload...");
                    snapshot.zhPatch.statusSeq++;
                }
                reloaded = UpdateManager::SendF9HotReloadToGame(&reloadMsg, gameDir, en);
            }
            RefreshLocalStateInternal();
            SrwExclusiveLock guard(lock);
            auto& st = snapshot.zhPatch;
            st.phase = UpdatePhase::UpToDate;
            st.updateAvailable = false;
            st.waitingForGameClose = false;
            st.zhUpdateKind = ZhUpdateKind::None;
            st.localVersion = remoteVer;
            st.progressPercent = 100;
            st.progressStage.clear();
            st.lastSuccess = true;
            st.statusMessage = reloaded
                ? LText(en, L"已完成游戏内 F9 热重载，无需重启，可继续游玩",
                        L"Live F9 hot-reload complete — keep playing")
                : LText(en, L"词库 JSON 已更新至最新，可直接启动游戏",
                        L"ZH JSON updated — ready to launch game");
            st.statusSeq++;
            return;
        }

        // Case 2: CoreDll update (requires game to be closed before replacing version.dll)
        if (allowWaitForGameClose && (gameRunning || UpdateManager::IsGameProcessRunning())) {
            SrwExclusiveLock guard(lock);
            auto& st = snapshot.zhPatch;
            st.phase = UpdatePhase::WaitingGameClose;
            st.waitingForGameClose = true;
            st.progressPercent = 0;
            st.progressStage.clear();
            st.lastSuccess = true;
            st.statusMessage = LText(en, L"请先关闭《恶意不息》，再点击「继续更新」替换 version.dll",
                                     L"Close No Rest for the Wicked first, then click Continue");
            st.statusSeq++;
            return;
        }
        if (UpdateManager::IsGameProcessRunning()) {
            SetChannelError(UpdateChannel::ZhPatch,
                            LText(en, L"检测到游戏仍在运行，无法替换 version.dll",
                                  L"Game is still running — cannot replace version.dll"));
            return;
        }

        const std::wstring stagedDll = JoinPath(tempDir, L"nrfw_zh_dll_" + std::to_wstring(pid) + L".dll");
        const std::wstring stagedJson = JoinPath(tempDir, L"nrfw_zh_delta_" + std::to_wstring(pid) + L".json");
        const std::wstring stagedZip = JoinPath(tempDir, L"nrfw_zh_pkg_" + std::to_wstring(pid) + L".zip");
        const std::wstring extractDir = JoinPath(tempDir, L"nrfw_zh_extract_" + std::to_wstring(pid));
        std::wstring useDllPath;
        std::wstring useJsonPath;

        if (IsAllowedGitHubDownloadUrl(dllUrl) && IsAllowedGitHubDownloadUrl(jsonUrl)) {
            {
                SrwExclusiveLock guard(lock);
                snapshot.zhPatch.phase = UpdatePhase::Downloading;
                snapshot.zhPatch.waitingForGameClose = false;
                snapshot.zhPatch.progressPercent = 8;
                snapshot.zhPatch.progressStage = LText(en, L"正在下载 version.dll...", L"Downloading version.dll...");
                snapshot.zhPatch.statusSeq++;
            }
            std::wstring err;
            if (!HttpDownloadToFile(
                    dllUrl, stagedDll, dllSize, cancelRequested, zhPatchHttpSlot, en, proxy,
                    [&](int pct, uint64_t, uint64_t) {
                        SrwExclusiveLock guard(lock);
                        snapshot.zhPatch.progressPercent = 8 + (pct * 52) / 100;
                        snapshot.zhPatch.statusSeq++;
                    },
                    err)) {
                DeleteFileW(stagedDll.c_str());
                SetChannelError(UpdateChannel::ZhPatch, LStr(en, L"核心文件下载失败：" + err, L"DLL download failed: " + err));
                return;
            }
            {
                SrwExclusiveLock guard(lock);
                snapshot.zhPatch.progressPercent = 62;
                snapshot.zhPatch.progressStage = LText(en, L"正在下载 runtime_patch_delta.json...", L"Downloading JSON...");
                snapshot.zhPatch.statusSeq++;
            }
            if (!HttpDownloadToFile(
                    jsonUrl, stagedJson, jsonSize, cancelRequested, zhPatchHttpSlot, en, proxy,
                    [&](int pct, uint64_t, uint64_t) {
                        SrwExclusiveLock guard(lock);
                        snapshot.zhPatch.progressPercent = 62 + (pct * 18) / 100;
                        snapshot.zhPatch.statusSeq++;
                    },
                    err)) {
                DeleteFileW(stagedDll.c_str());
                DeleteFileW(stagedJson.c_str());
                SetChannelError(UpdateChannel::ZhPatch, LStr(en, L"词库下载失败：" + err, L"JSON download failed: " + err));
                return;
            }
            useDllPath = stagedDll;
            useJsonPath = stagedJson;
        } else if (IsAllowedGitHubDownloadUrl(zipUrl)) {
            {
                SrwExclusiveLock guard(lock);
                snapshot.zhPatch.phase = UpdatePhase::Downloading;
                snapshot.zhPatch.waitingForGameClose = false;
                snapshot.zhPatch.progressPercent = 6;
                snapshot.zhPatch.progressStage = LText(en, L"正在下载汉化包整包...", L"Downloading ZH standalone package...");
                snapshot.zhPatch.statusSeq++;
            }
            std::wstring err;
            if (!HttpDownloadToFile(
                    zipUrl, stagedZip, zipSize, cancelRequested, zhPatchHttpSlot, en, proxy,
                    [&](int pct, uint64_t, uint64_t) {
                        SrwExclusiveLock guard(lock);
                        snapshot.zhPatch.progressPercent = 6 + (pct * 66) / 100;
                        snapshot.zhPatch.statusSeq++;
                    },
                    err)) {
                DeleteFileW(stagedZip.c_str());
                SetChannelError(UpdateChannel::ZhPatch, LStr(en, L"汉化包下载失败：" + err, L"Package download failed: " + err));
                return;
            }
            {
                SrwExclusiveLock guard(lock);
                snapshot.zhPatch.phase = UpdatePhase::Verifying;
                snapshot.zhPatch.progressPercent = 76;
                snapshot.zhPatch.progressStage = LText(en, L"正在解压汉化包...", L"Extracting package...");
                snapshot.zhPatch.statusSeq++;
            }
            if (zipSha.size() == 64) {
                std::wstring actualZipSha, shaErr;
                if (!ComputeFileSha256(stagedZip, actualZipSha, shaErr) || actualZipSha != zipSha) {
                    DeleteFileW(stagedZip.c_str());
                    SetChannelError(UpdateChannel::ZhPatch, LText(en, L"汉化压缩包 SHA-256 校验失败", L"ZIP SHA-256 mismatch"));
                    return;
                }
            }
            DeleteDirectoryRecursive(extractDir);
            const bool extracted = ExtractZipWithSystemTar(stagedZip, extractDir);
            DeleteFileW(stagedZip.c_str());
            if (!extracted ||
                !FindFileRecursive(extractDir, kZhDllFileName, useDllPath) ||
                !FindFileRecursive(extractDir, kZhJsonFileName, useJsonPath)) {
                DeleteDirectoryRecursive(extractDir);
                SetChannelError(UpdateChannel::ZhPatch, LText(en, L"解压汉化包失败或缺少必要文件", L"Failed to extract ZH patch"));
                return;
            }
        } else {
            SetChannelError(UpdateChannel::ZhPatch,
                            LText(en, L"未找到官方 GitHub 下载附件，请前往夸克网盘下载",
                                  L"No official GitHub asset found — use Quark Drive"));
            return;
        }

        // Verify hashes & atomically replace both files
        {
            SrwExclusiveLock guard(lock);
            snapshot.zhPatch.phase = UpdatePhase::Verifying;
            snapshot.zhPatch.progressPercent = 84;
            snapshot.zhPatch.progressStage = LText(en, L"正在校验 SHA-256...", L"Verifying SHA-256...");
            snapshot.zhPatch.statusSeq++;
        }
        std::wstring actualDllSha, actualJsonSha, shaErr;
        if (!ComputeFileSha256(useDllPath, actualDllSha, shaErr) ||
            (dllSha.size() == 64 && actualDllSha != dllSha)) {
            DeleteFileW(stagedDll.c_str());
            DeleteFileW(stagedJson.c_str());
            DeleteDirectoryRecursive(extractDir);
            SetChannelError(UpdateChannel::ZhPatch, LText(en, L"version.dll SHA-256 校验失败", L"DLL SHA-256 mismatch"));
            return;
        }
        if (!ComputeFileSha256(useJsonPath, actualJsonSha, shaErr) ||
            (jsonSha.size() == 64 && actualJsonSha != jsonSha)) {
            DeleteFileW(stagedDll.c_str());
            DeleteFileW(stagedJson.c_str());
            DeleteDirectoryRecursive(extractDir);
            SetChannelError(UpdateChannel::ZhPatch, LText(en, L"词库 JSON SHA-256 校验失败", L"JSON SHA-256 mismatch"));
            return;
        }

        {
            SrwExclusiveLock guard(lock);
            snapshot.zhPatch.phase = UpdatePhase::Applying;
            snapshot.zhPatch.progressPercent = 92;
            snapshot.zhPatch.progressStage = LText(en, L"正在替换游戏目录文件...", L"Installing ZH patch files...");
            snapshot.zhPatch.statusSeq++;
        }
        const bool okDll = MoveFileExW(useDllPath.c_str(), JoinPath(gameDir, kZhDllFileName).c_str(),
                                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED) != FALSE;
        const bool okJson = MoveFileExW(useJsonPath.c_str(), JoinPath(gameDir, kZhJsonFileName).c_str(),
                                        MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED) != FALSE;
        DeleteFileW(stagedDll.c_str());
        DeleteFileW(stagedJson.c_str());
        DeleteDirectoryRecursive(extractDir);
        if (!okDll || !okJson) {
            SetChannelError(UpdateChannel::ZhPatch,
                            LText(en, L"替换文件失败，请确认游戏已完全退出且目录可写",
                                  L"Failed to replace files — ensure game is closed"));
            return;
        }
        WriteZhVersionMetaFile(gameDir, remoteVer, actualDllSha, actualJsonSha);
        RefreshLocalStateInternal();
        SrwExclusiveLock guard(lock);
        auto& st = snapshot.zhPatch;
        st.phase = UpdatePhase::UpToDate;
        st.updateAvailable = false;
        st.waitingForGameClose = false;
        st.zhUpdateKind = ZhUpdateKind::None;
        st.localVersion = remoteVer;
        st.progressPercent = 100;
        st.progressStage.clear();
        st.lastSuccess = true;
        st.statusMessage = LText(en, L"核心汉化已更新完成，现在可以启动游戏",
                                 L"Core ZH patch updated — ready to launch game");
        st.statusSeq++;
    }
};

struct CheckThreadTask {
    std::shared_ptr<SharedState> state;
    UpdateChannel channel = UpdateChannel::Trainer;
};

struct F9ThreadTask {
    std::shared_ptr<SharedState> state;
    std::wstring gameDirHint;
};

DWORD WINAPI CheckWorkerThreadProc(LPVOID param) {
    std::unique_ptr<CheckThreadTask> task(static_cast<CheckThreadTask*>(param));
    auto st = std::move(task->state);
    const UpdateChannel ch = task->channel;
    st->RunCheck(ch);
    st->BusyFlag(ch).store(false, std::memory_order_release);
    return 0;
}

DWORD WINAPI F9WorkerThreadProc(LPVOID param) {
    std::unique_ptr<F9ThreadTask> task(static_cast<F9ThreadTask*>(param));
    auto st = std::move(task->state);
    if (!st->cancelRequested.load(std::memory_order_acquire)) {
        const bool en = st->englishUi.load(std::memory_order_acquire);
        std::wstring msg;
        const bool ok = UpdateManager::SendF9HotReloadToGame(&msg, task->gameDirHint, en);
        SrwExclusiveLock guard(st->lock);
        auto& ch = st->snapshot.zhPatch;
        ch.lastSuccess = ok;
        ch.statusMessage = std::move(msg);
        ch.statusSeq++;
    }
    st->f9Busy.store(false, std::memory_order_release);
    return 0;
}

struct ApplyTrainerThreadTask {
    std::shared_ptr<SharedState> state;
};

struct ApplyZhThreadTask {
    std::shared_ptr<SharedState> state;
    bool allowWaitForGameClose = true;
};

DWORD WINAPI ApplyTrainerWorkerThreadProc(LPVOID param) {
    std::unique_ptr<ApplyTrainerThreadTask> task(static_cast<ApplyTrainerThreadTask*>(param));
    auto st = std::move(task->state);
    st->RunTrainerSelfUpdate();
    st->BusyFlag(UpdateChannel::Trainer).store(false, std::memory_order_release);
    return 0;
}

DWORD WINAPI ApplyZhWorkerThreadProc(LPVOID param) {
    std::unique_ptr<ApplyZhThreadTask> task(static_cast<ApplyZhThreadTask*>(param));
    auto st = std::move(task->state);
    st->RunZhPatchUpdate(task->allowWaitForGameClose);
    st->BusyFlag(UpdateChannel::ZhPatch).store(false, std::memory_order_release);
    return 0;
}

struct UpdateManager::Impl {
    std::shared_ptr<SharedState> state = std::make_shared<SharedState>();

    bool LaunchApplyTrainerTask() {
        auto st = state;
        bool expected = false;
        if (!st->BusyFlag(UpdateChannel::Trainer).compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
            return false;
        }
        {
            SrwExclusiveLock guard(st->lock);
            if (st->trainerThread != nullptr) {
                CloseHandle(st->trainerThread);
                st->trainerThread = nullptr;
            }
            st->trainerHttpSlot.Reset();
        }
        auto* task = new ApplyTrainerThreadTask{st};
        HANDLE h = CreateThread(nullptr, 0, &ApplyTrainerWorkerThreadProc, task, 0, nullptr);
        if (!h) {
            delete task;
            st->BusyFlag(UpdateChannel::Trainer).store(false, std::memory_order_release);
            return false;
        }
        SrwExclusiveLock guard(st->lock);
        if (st->trainerThread != nullptr) CloseHandle(st->trainerThread);
        st->trainerThread = h;
        return true;
    }

    bool LaunchApplyZhTask(bool allowWaitForGameClose) {
        auto st = state;
        bool expected = false;
        if (!st->BusyFlag(UpdateChannel::ZhPatch).compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
            return false;
        }
        {
            SrwExclusiveLock guard(st->lock);
            if (st->zhPatchThread != nullptr) {
                CloseHandle(st->zhPatchThread);
                st->zhPatchThread = nullptr;
            }
            st->zhPatchHttpSlot.Reset();
        }
        auto* task = new ApplyZhThreadTask{st, allowWaitForGameClose};
        HANDLE h = CreateThread(nullptr, 0, &ApplyZhWorkerThreadProc, task, 0, nullptr);
        if (!h) {
            delete task;
            st->BusyFlag(UpdateChannel::ZhPatch).store(false, std::memory_order_release);
            return false;
        }
        SrwExclusiveLock guard(st->lock);
        if (st->zhPatchThread != nullptr) CloseHandle(st->zhPatchThread);
        st->zhPatchThread = h;
        return true;
    }

    bool LaunchChannelTask(UpdateChannel ch) {
        auto st = state;
        bool expected = false;
        if (!st->BusyFlag(ch).compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
            return false;
        }

        const bool en = st->englishUi.load(std::memory_order_acquire);
        {
            SrwExclusiveLock guard(st->lock);
            HANDLE& hRef = st->ThreadHandleRef(ch);
            if (hRef != nullptr) {
                CloseHandle(hRef);
                hRef = nullptr;
            }
            st->HttpSlotRef(ch).Reset();
            auto& chSt = st->ChannelRefLocked(ch);
            chSt.phase = UpdatePhase::Checking;
            chSt.lastSuccess = true;
            chSt.statusMessage = (ch == UpdateChannel::Trainer)
                                     ? LText(en, L"正在连接 GitHub 检测修改器版本...", L"Checking GitHub Releases for trainer...")
                                     : LText(en, L"正在连接 GitHub 检测汉化包版本...", L"Checking GitHub Releases for ZH patch...");
            chSt.statusSeq++;
        }

        auto* task = new CheckThreadTask{st, ch};
        HANDLE h = CreateThread(nullptr, 0, &CheckWorkerThreadProc, task, 0, nullptr);
        if (!h) {
            delete task;
            st->BusyFlag(ch).store(false, std::memory_order_release);
            st->SetChannelError(ch, LText(en, L"启动后台检测线程失败", L"Failed to start background check thread"));
            return false;
        }
        {
            SrwExclusiveLock guard(st->lock);
            HANDLE& hRef = st->ThreadHandleRef(ch);
            if (hRef != nullptr) CloseHandle(hRef);
            hRef = h;
        }
        return true;
    }

    bool LaunchF9Task() {
        auto st = state;
        bool expected = false;
        if (!st->f9Busy.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
            return false;
        }
        std::wstring gameDir;
        {
            SrwExclusiveLock guard(st->lock);
            if (st->f9Thread != nullptr) {
                CloseHandle(st->f9Thread);
                st->f9Thread = nullptr;
            }
            gameDir = st->snapshot.detectedGameDir;
        }
        auto* task = new F9ThreadTask{st, std::move(gameDir)};
        HANDLE h = CreateThread(nullptr, 0, &F9WorkerThreadProc, task, 0, nullptr);
        if (!h) {
            delete task;
            st->f9Busy.store(false, std::memory_order_release);
            return false;
        }
        {
            SrwExclusiveLock guard(st->lock);
            if (st->f9Thread != nullptr) CloseHandle(st->f9Thread);
            st->f9Thread = h;
        }
        return true;
    }
};

// ============================================================================
// UpdateManager Public API
// ============================================================================

UpdateManager::UpdateManager() : impl_(std::make_unique<Impl>()) {}

UpdateManager::~UpdateManager() {
    Shutdown();
}

bool UpdateManager::Initialize() {
    auto st = impl_->state;
    {
        SrwExclusiveLock guard(st->lock);
        const bool en = st->englishUi.load(std::memory_order_acquire);
        st->cancelRequested.store(false, std::memory_order_release);
        st->trainerHttpSlot.Reset();
        st->zhPatchHttpSlot.Reset();
        st->snapshot = {};
        st->snapshot.trainer.channel = UpdateChannel::Trainer;
        st->snapshot.trainer.localVersion = kTrainerVersion;
        st->snapshot.trainer.externalUrl = kDefaultTrainerQuarkUrl;
        st->snapshot.trainer.externalLabel = en ? kDefaultDomesticLabelEn : kDefaultDomesticLabelZh;
        st->snapshot.trainer.githubUrl = kDefaultTrainerGitHubUrl;
        st->snapshot.trainer.githubReachable = false;
        st->snapshot.trainer.statusMessage = LText(
            en, L"正在检测 GitHub 最新版本（下方可直接前往夸克网盘下载）",
            L"Checking GitHub Releases (Quark Drive link always available below)");
        st->snapshot.zhPatch.channel = UpdateChannel::ZhPatch;
        st->snapshot.zhPatch.externalUrl = kDefaultZhPatchQuarkUrl;
        st->snapshot.zhPatch.externalLabel = en ? kDefaultDomesticLabelEn : kDefaultDomesticLabelZh;
        st->snapshot.zhPatch.githubUrl = kDefaultZhPatchGitHubUrl;
        st->snapshot.zhPatch.githubReachable = false;
        st->snapshot.zhPatch.statusMessage = LText(
            en, L"正在检测 GitHub 最新版本（下方可直接前往夸克网盘下载）",
            L"Checking GitHub Releases (Quark Drive link always available below)");
        st->LoadConfigLocked();
        st->cachedIsChina = DetectLocalChinaEnvironment();
        st->snapshot.isChinaRegion = st->cachedIsChina;
        st->ComputeEffectiveRouteLocked();
    }
    st->RefreshLocalStateInternal();
    return true;
}

void UpdateManager::Shutdown() {
    if (!impl_ || !impl_->state) {
        return;
    }
    auto st = impl_->state;
    st->cancelRequested.store(true, std::memory_order_release);
    // Abort all tracked WinHTTP handles (session/connect/request) so workers unwind fast.
    st->trainerHttpSlot.Abort();
    st->zhPatchHttpSlot.Abort();

    HANDLE handles[3] = {};
    DWORD count = 0;
    {
        SrwExclusiveLock guard(st->lock);
        if (st->trainerThread != nullptr) {
            handles[count++] = st->trainerThread;
            st->trainerThread = nullptr;
        }
        if (st->zhPatchThread != nullptr) {
            handles[count++] = st->zhPatchThread;
            st->zhPatchThread = nullptr;
        }
        if (st->f9Thread != nullptr) {
            handles[count++] = st->f9Thread;
            st->f9Thread = nullptr;
        }
    }
    if (count > 0) {
        // On timeout, detach cleanly: workers hold their own shared_ptr<SharedState>, so zero UAF.
        WaitForMultipleObjects(count, handles, TRUE, 3000);
        for (DWORD i = 0; i < count; ++i) {
            CloseHandle(handles[i]);
        }
    }
}

UpdaterSnapshot UpdateManager::GetSnapshot() const {
    auto st = impl_->state;
    SrwSharedLock guard(st->lock);
    return st->snapshot;
}

void UpdateManager::RefreshLocalState() {
    impl_->state->RefreshLocalStateInternal();
}

bool UpdateManager::SetGameDirOverride(const std::wstring& gameDir) {
    auto st = impl_->state;
    bool saved = false;
    {
        SrwExclusiveLock guard(st->lock);
        st->snapshot.config.gameDirOverride = StripTrailingSlashes(TrimWide(gameDir));
        saved = st->SaveConfigLocked();
    }
    st->RefreshLocalStateInternal();
    return saved;
}

bool UpdateManager::SetLanguagePreference(const std::wstring& lang) {
    auto st = impl_->state;
    const std::wstring norm = ToLowerWide(TrimWide(lang));
    std::wstring validLang;
    if (norm == L"zh" || norm == L"en") {
        validLang = norm;
    }
    bool saved = false;
    {
        SrwExclusiveLock guard(st->lock);
        st->snapshot.config.language = validLang;
        saved = st->SaveConfigLocked();
    }
    if (validLang == L"en") {
        SetEnglishUi(true);
    } else if (validLang == L"zh") {
        SetEnglishUi(false);
    }
    return saved;
}

bool UpdateManager::SetRemoteConfig(bool enabled, int port, const std::string& pin) {
    auto st = impl_->state;
    const int validPort = (port == 0 || (port >= 1024 && port <= 65535)) ? port : 0;
    std::string cleanPin = pin;
    while (!cleanPin.empty() && std::isspace(static_cast<unsigned char>(cleanPin.front()))) cleanPin.erase(cleanPin.begin());
    while (!cleanPin.empty() && std::isspace(static_cast<unsigned char>(cleanPin.back()))) cleanPin.pop_back();
    if (cleanPin.size() > 8) cleanPin.resize(8);
    bool saved = false;
    {
        SrwExclusiveLock guard(st->lock);
        st->snapshot.config.remoteEnabled = enabled;
        st->snapshot.config.remotePort = validPort;
        st->snapshot.config.remotePin = std::move(cleanPin);
        saved = st->SaveConfigLocked();
    }
    return saved;
}

void UpdateManager::SetEnglishUi(bool english) {
    auto st = impl_->state;
    st->englishUi.store(english, std::memory_order_release);
    SrwExclusiveLock guard(st->lock);
    st->snapshot.zhPatch.localVersion = FormatZhLocalVersion(st->zhLocalState, st->zhCachedVersion, english);
    auto refreshChannelText = [&](ChannelUpdateStatus& ch, bool isTrainer) {
        ch.externalLabel = english ? kDefaultDomesticLabelEn : kDefaultDomesticLabelZh;
        if (ch.phase == UpdatePhase::Idle) {
            if (!isTrainer && st->zhLocalState == ZhLocalState::InstalledUnknown &&
                ch.githubReachable && !ch.remoteVersion.empty()) {
                ch.statusMessage = LStr(
                    english,
                    L"已检测到本地汉化包（版本未识别）；GitHub 最新版本为 v" + ch.remoteVersion + L"（可点击 GitHub Release 或夸克网盘核对）",
                    L"Local ZH patch detected (version unverified); GitHub latest is v" + ch.remoteVersion);
            } else {
                ch.statusMessage = isTrainer
                    ? LText(english, L"点击“检测更新”连接 GitHub 检查最新版本", L"Click \"Check Update\" to check GitHub Releases")
                    : LText(english, L"点击“检测更新”连接 GitHub 检查汉化包版本", L"Click \"Check Update\" to check GitHub Releases");
            }
            ch.statusSeq++;
        } else if (ch.phase == UpdatePhase::UpToDate && !ch.localVersion.empty()) {
            ch.statusMessage = isTrainer
                ? LStr(english, L"修改器已是最新版本 (v" + ch.localVersion + L")", L"Trainer is up to date (v" + ch.localVersion + L")")
                : LStr(english, L"汉化包已是最新版本 (v" + ch.localVersion + L")", L"ZH patch is up to date (v" + ch.localVersion + L")");
            ch.statusSeq++;
        } else if (ch.phase == UpdatePhase::UpdateAvailable && !ch.remoteVersion.empty()) {
            ch.statusMessage = isTrainer
                ? LStr(english, L"发现修改器新版本 v" + ch.remoteVersion, L"Trainer v" + ch.remoteVersion + L" available")
                : LStr(english, L"发现汉化包新版本 v" + ch.remoteVersion, L"ZH patch v" + ch.remoteVersion + L" available");
            ch.statusSeq++;
        } else if (ch.phase == UpdatePhase::Error && !ch.githubReachable) {
            ch.statusMessage = LText(english,
                                     L"GitHub 暂不可达，请直接使用夸克网盘链接获取最新版本",
                                     L"GitHub unreachable — use the Quark Drive link or check your network");
            ch.statusSeq++;
        }
    };
    refreshChannelText(st->snapshot.trainer, true);
    refreshChannelText(st->snapshot.zhPatch, false);
}

bool UpdateManager::ReloadConfig() {
    auto st = impl_->state;
    {
        SrwExclusiveLock guard(st->lock);
        st->LoadConfigLocked();
        st->cachedIsChina = DetectLocalChinaEnvironment();
        st->snapshot.isChinaRegion = st->cachedIsChina;
        st->ComputeEffectiveRouteLocked();
    }
    st->RefreshLocalStateInternal();
    return true;
}

std::wstring UpdateManager::GetConfigFilePath() const {
    auto st = impl_->state;
    SrwSharedLock guard(st->lock);
    return st->moonknightConfigFilePath;
}

bool UpdateManager::SetUpdateSourcePref(UpdateSourcePref pref) {
    auto st = impl_->state;
    bool saved = false;
    {
        SrwExclusiveLock guard(st->lock);
        st->snapshot.config.updateSource = pref;
        st->ComputeEffectiveRouteLocked();
        st->snapshot.trainer.statusSeq++;
        saved = st->SaveConfigLocked();
    }
    return saved;
}

bool UpdateManager::CheckForUpdateAsync(UpdateChannel channel) {
    return impl_->LaunchChannelTask(channel);
}

bool UpdateManager::CheckAllAsync() {
    {
        auto st = impl_->state;
        SrwExclusiveLock guard(st->lock);
        st->lastProbeTick = 0; // Force fresh silent network probe on manual Check All
    }
    const bool a = CheckForUpdateAsync(UpdateChannel::Trainer);
    const bool b = CheckForUpdateAsync(UpdateChannel::ZhPatch);
    return a || b;
}

bool UpdateManager::StartTrainerSelfUpdateAsync() {
    return impl_->LaunchApplyTrainerTask();
}

bool UpdateManager::StartZhPatchUpdateAsync(bool allowWaitForGameClose) {
    return impl_->LaunchApplyZhTask(allowWaitForGameClose);
}

bool UpdateManager::CancelZhPatchWaiting() {
    auto st = impl_->state;
    SrwExclusiveLock guard(st->lock);
    auto& z = st->snapshot.zhPatch;
    if (!z.waitingForGameClose && z.phase != UpdatePhase::WaitingGameClose) {
        return false;
    }
    z.waitingForGameClose = false;
    z.phase = z.updateAvailable ? UpdatePhase::UpdateAvailable : UpdatePhase::Idle;
    z.statusSeq++;
    return true;
}

bool UpdateManager::OpenExternalDownloadLink(UpdateChannel channel) {
    auto st = impl_->state;
    const bool en = st->englishUi.load(std::memory_order_acquire);
    std::wstring url;
    {
        SrwSharedLock guard(st->lock);
        url = st->ChannelRefLocked(channel).externalUrl;
    }
    if (!IsHttpsUrl(url)) {
        url = DefaultQuarkUrlFor(channel);
    }
    const HINSTANCE res = ShellExecuteW(
        nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(res) <= 32) {
        st->SetChannelError(channel, LText(en, L"打开默认浏览器失败", L"Failed to open default browser"));
        return false;
    }
    SrwExclusiveLock guard(st->lock);
    auto& ch = st->ChannelRefLocked(channel);
    ch.lastSuccess = true;
    ch.statusMessage = LText(en, L"已在默认浏览器打开夸克网盘下载页", L"Opened Quark Drive download page in browser");
    ch.statusSeq++;
    return true;
}

bool UpdateManager::OpenGitHubReleaseLink(UpdateChannel channel) {
    auto st = impl_->state;
    const bool en = st->englishUi.load(std::memory_order_acquire);
    std::wstring url;
    {
        SrwSharedLock guard(st->lock);
        url = st->ChannelRefLocked(channel).githubUrl;
    }
    if (!IsAllowedGitHubReleaseUrl(url)) {
        url = DefaultGitHubUrlFor(channel);
    }
    const HINSTANCE res = ShellExecuteW(
        nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(res) <= 32) {
        st->SetChannelError(channel, LText(en, L"打开 GitHub Release 页面失败", L"Failed to open GitHub Release page"));
        return false;
    }
    SrwExclusiveLock guard(st->lock);
    auto& ch = st->ChannelRefLocked(channel);
    ch.lastSuccess = true;
    ch.statusMessage = LText(en, L"已在默认浏览器打开 GitHub Release 下载页", L"Opened GitHub Releases page in browser");
    ch.statusSeq++;
    return true;
}

bool UpdateManager::TriggerZhPatchHotReload(std::wstring* outMessage) {
    auto st = impl_->state;
    const bool en = st->englishUi.load(std::memory_order_acquire);
    std::wstring gameDir;
    {
        SrwSharedLock guard(st->lock);
        gameDir = st->snapshot.detectedGameDir;
    }
    if (gameDir.empty()) {
        st->RefreshLocalStateInternal();
        SrwSharedLock guard(st->lock);
        gameDir = st->snapshot.detectedGameDir;
    }

    std::wstring msg;
    const bool ok = SendF9HotReloadToGame(&msg, gameDir, en);
    if (outMessage) {
        *outMessage = msg;
    }
    SrwExclusiveLock guard(st->lock);
    auto& ch = st->snapshot.zhPatch;
    ch.lastSuccess = ok;
    ch.statusMessage = msg;
    ch.statusSeq++;
    return ok;
}

bool UpdateManager::TriggerZhPatchHotReloadAsync() {
    return impl_->LaunchF9Task();
}

bool UpdateManager::SendF9HotReloadToGame(std::wstring* outMessage,
                                          const std::wstring& gameDirHint,
                                          bool english) {
    auto setMsg = [&](const std::wstring& m) {
        if (outMessage) {
            *outMessage = m;
        }
    };

    DWORD gamePid = 0;
    std::wstring procGameDir;
    if (!FindRunningGameProcess(gamePid, procGameDir) || gamePid == 0) {
        setMsg(LText(english,
                     L"游戏未运行（未检测到 NoRestForTheWicked.exe），请先启动游戏后再热重载",
                     L"Game is not running (NoRestForTheWicked.exe not found); launch the game first"));
        return false;
    }

    std::wstring gameDir = !gameDirHint.empty() && IsValidGameDirectory(gameDirHint)
                               ? gameDirHint
                               : (!procGameDir.empty() ? procGameDir : DetectGameDirectory());
    if (gameDir.empty() || !FileExists(JoinPath(gameDir, kZhDllFileName))) {
        setMsg(LText(english,
                     L"未检测到游戏目录下的 version.dll 汉化补丁",
                     L"ZH patch version.dll not found in the game folder"));
        return false;
    }

    HWND gameHwnd = FindGameWindowForPid(gamePid);
    if (!gameHwnd) {
        setMsg(LText(english,
                     L"已检测到游戏进程，但尚未找到游戏主窗口（可能仍在启动中），请稍后再试",
                     L"Game process detected, but main window is not ready yet; try again shortly"));
        return false;
    }

    const std::wstring logPath = JoinPath(gameDir, kZhLogFileName);
    const uint64_t logSizeBefore = GetFileSizeBytes(logPath);

    constexpr LPARAM kF9DownLParam = 0x00430001;
    constexpr LPARAM kF9UpLParam   = static_cast<LPARAM>(0xC0430001u);
    if (!PostMessageW(gameHwnd, WM_KEYDOWN, VK_F9, kF9DownLParam)) {
        setMsg(LText(english,
                     L"向游戏窗口发送 F9 热重载指令失败（若游戏以管理员权限运行，请以管理员身份运行修改器）",
                     L"Failed to post F9 reload to game window (try running trainer as Administrator)"));
        return false;
    }
    Sleep(20);
    PostMessageW(gameHwnd, WM_KEYUP, VK_F9, kF9UpLParam);

    bool confirmedInLog = false;
    for (int attempt = 0; attempt < 16; ++attempt) {
        Sleep(50);
        std::string tail;
        if (ReadFileTailUtf8(logPath, logSizeBefore, tail) && !tail.empty()) {
            if (tail.find("[Hotkey F9]") != std::string::npos ||
                tail.find("[Refresh]") != std::string::npos ||
                tail.find("runtime_patch_delta.json") != std::string::npos) {
                confirmedInLog = true;
                break;
            }
        }
    }

    if (confirmedInLog) {
        setMsg(LText(english,
                     L"已向游戏发送 F9 热重载指令并确认汉化刷新完成",
                     L"Sent F9 hot-reload to game and confirmed ZH patch refresh"));
    } else {
        setMsg(LText(english,
                     L"已向游戏窗口发送 F9 热重载指令（请切回游戏查看汉化刷新效果）",
                     L"Sent F9 hot-reload signal to game window"));
    }
    return true;
}

int UpdateManager::CompareSemVer(const std::wstring& a, const std::wstring& b) noexcept {
    auto parse = [](const std::wstring& raw, uint64_t (&nums)[4], std::wstring_view& pre) {
        nums[0] = nums[1] = nums[2] = nums[3] = 0;
        pre = {};
        size_t i = 0;
        while (i < raw.size() && std::iswspace(raw[i]) != 0) {
            ++i;
        }
        if (i < raw.size() && (raw[i] == L'v' || raw[i] == L'V')) {
            ++i;
        }
        int part = 0;
        while (i < raw.size() && part < 4) {
            if (raw[i] >= L'0' && raw[i] <= L'9') {
                uint64_t val = 0;
                while (i < raw.size() && raw[i] >= L'0' && raw[i] <= L'9') {
                    if (val < 1000000000ull) {
                        val = val * 10ull + static_cast<uint64_t>(raw[i] - L'0');
                    }
                    ++i;
                }
                nums[part++] = val;
                if (i < raw.size() && raw[i] == L'.') {
                    ++i;
                } else {
                    break;
                }
            } else {
                break;
            }
        }
        while (i < raw.size() && raw[i] != L'-' && raw[i] != L'+') {
            ++i;
        }
        if (i < raw.size() && raw[i] == L'-') {
            ++i;
            const size_t start = i;
            while (i < raw.size() && raw[i] != L'+' && std::iswspace(raw[i]) == 0) {
                ++i;
            }
            pre = std::wstring_view(raw.data() + start, i - start);
        }
    };

    uint64_t na[4] = {}, nb[4] = {};
    std::wstring_view preA, preB;
    parse(a, na, preA);
    parse(b, nb, preB);

    for (int k = 0; k < 4; ++k) {
        if (na[k] != nb[k]) {
            return (na[k] < nb[k]) ? -1 : 1;
        }
    }
    if (preA.empty() != preB.empty()) {
        return preA.empty() ? 1 : -1; // 1.0.0-beta < 1.0.0
    }
    if (!preA.empty()) {
        // SemVer 2.0 dot-separated prerelease identifier comparison
        size_t pa = 0, pb = 0;
        while (pa < preA.size() && pb < preB.size()) {
            const size_t dotA = preA.find(L'.', pa);
            const size_t dotB = preB.find(L'.', pb);
            const std::wstring_view tokA = preA.substr(pa, (dotA == std::wstring_view::npos) ? preA.size() - pa : dotA - pa);
            const std::wstring_view tokB = preB.substr(pb, (dotB == std::wstring_view::npos) ? preB.size() - pb : dotB - pb);

            auto isDigits = [](std::wstring_view s) noexcept {
                if (s.empty()) return false;
                for (wchar_t c : s) {
                    if (c < L'0' || c > L'9') return false;
                }
                return true;
            };
            const bool numA = isDigits(tokA);
            const bool numB = isDigits(tokB);
            if (numA && numB) {
                uint64_t va = 0, vb = 0;
                for (wchar_t c : tokA) if (va < 1000000000ull) va = va * 10ull + static_cast<uint64_t>(c - L'0');
                for (wchar_t c : tokB) if (vb < 1000000000ull) vb = vb * 10ull + static_cast<uint64_t>(c - L'0');
                if (va != vb) return (va < vb) ? -1 : 1;
            } else if (numA != numB) {
                return numA ? -1 : 1; // Numeric identifiers have lower precedence than non-numeric
            } else {
                const int cmp = tokA.compare(tokB);
                if (cmp != 0) return (cmp < 0) ? -1 : 1;
            }

            if (dotA == std::wstring_view::npos && dotB == std::wstring_view::npos) break;
            if (dotA == std::wstring_view::npos) return -1;
            if (dotB == std::wstring_view::npos) return 1;
            pa = dotA + 1;
            pb = dotB + 1;
        }
    }
    return 0;
}

std::wstring UpdateManager::DetectGameDirectory() {
    // 1. Live running NoRestForTheWicked.exe process path
    std::wstring dir;
    if (TryFindRunningGameDir(dir)) {
        return dir;
    }

    // 2. Steam registry + libraryfolders.vdf
    std::vector<std::wstring> steamRoots;
    auto addRoot = [&](std::wstring p) {
        if (!p.empty()) {
            steamRoots.push_back(std::move(p));
        }
    };
    addRoot(ReadRegString(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath"));
    addRoot(ReadRegString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath"));
    addRoot(ReadRegString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Valve\\Steam", L"InstallPath"));

    const std::wstring relGamePath = L"steamapps\\common\\NoRestForTheWicked";
    for (const std::wstring& root : steamRoots) {
        const std::wstring directCandidate = JoinPath(root, relGamePath);
        if (IsValidGameDirectory(directCandidate)) {
            return directCandidate;
        }
        const std::wstring vdfPath = JoinPath(root, L"steamapps\\libraryfolders.vdf");
        if (FileExists(vdfPath)) {
            for (const std::wstring& lib : ParseSteamLibraryFoldersVdf(vdfPath)) {
                const std::wstring cand = JoinPath(lib, relGamePath);
                if (IsValidGameDirectory(cand)) {
                    return cand;
                }
            }
        }
    }

    // 3. Common Steam library fallback paths across C..G
    for (wchar_t drive = L'C'; drive <= L'G'; ++drive) {
        const std::wstring drv(1, drive);
        const std::wstring candidates[] = {
            drv + L":\\SteamLibrary\\" + relGamePath,
            drv + L":\\Steam\\" + relGamePath,
            drv + L":\\Program Files (x86)\\Steam\\" + relGamePath,
            drv + L":\\Games\\SteamLibrary\\" + relGamePath,
        };
        for (const std::wstring& cand : candidates) {
            if (IsValidGameDirectory(cand)) {
                return cand;
            }
        }
    }

    return {};
}

bool UpdateManager::IsGameProcessRunning() {
    ScopedHandle snap(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    if (!snap.Valid()) {
        return false;
    }
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (!Process32FirstW(snap.h, &pe)) {
        return false;
    }
    do {
        if (_wcsicmp(pe.szExeFile, kTargetGameExeName) == 0) {
            return true;
        }
    } while (Process32NextW(snap.h, &pe));
    return false;
}

} // namespace nrfw
