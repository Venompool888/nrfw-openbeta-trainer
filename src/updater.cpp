#include "updater_api.hpp"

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
constexpr const wchar_t* kHttpUserAgent        = L"NRFW-OpenBeta-Trainer-Updater/0.2.1";
constexpr const wchar_t* kDefaultWorkerBaseUrl = L"https://nrfw-openbeta-update.venompool.fun";
constexpr const wchar_t* kQqShareHostPrefix    = L"https://qfile.qq.com/q/";

// Built-in default updater configuration embedded directly into the single-file .exe
constexpr const char* kBuiltinDefaultConfigJson = R"json({
  "workerBaseUrl": "https://nrfw-openbeta-update.venompool.fun",
  "manifestPath": "/manifest.json",
  "gameDirOverride": "",
  "autoCheckOnStartup": false
})json";

// Known v0.2.5 standalone patch hashes (auto-recognized when nrfw_zh_version.json is absent)
constexpr const wchar_t* kKnownV025VersionDllSha256 =
    L"664a84368f24e91a12778e1f1ab2c1d54d1c3cfec5cc01074976ea1d35eb2eca";
constexpr const wchar_t* kKnownV025DeltaJsonSha256 =
    L"197d8cd208508f158228e62ca38da40546008c81056d22c07b3eaa9c07e648c5";

constexpr size_t kMaxManifestBytes   = 2u * 1024u * 1024u;   // 2 MiB
constexpr uint64_t kMaxDownloadBytes = 128ull * 1024ull * 1024ull; // 128 MiB
constexpr uint64_t kMinExeBytes      = 64ull * 1024ull;      // 64 KiB sanity minimum for trainer .exe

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

bool IsHttpOrHttpsUrl(std::wstring_view url) noexcept {
    return StartsWithIgnoreCase(url, L"https://") || StartsWithIgnoreCase(url, L"http://");
}

bool IsPlaceholderBaseUrl(const std::wstring& url) {
    const std::wstring trimmed = ToLowerWide(TrimWide(url));
    if (trimmed.empty()) {
        return true;
    }
    if (trimmed.find(L"your-update-domain") != std::wstring::npos ||
        trimmed.find(L"your-domain.com") != std::wstring::npos ||
        trimmed.find(L"example.com") != std::wstring::npos ||
        trimmed.find(L"example.org") != std::wstring::npos) {
        return true;
    }
    return false;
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
    wchar_t buf[MAX_PATH] = {};
    const DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return {};
    }
    return JoinPath(std::wstring(buf, len), kAppDataSubDir);
}

std::wstring GetTempDir() {
    std::wstring buf(MAX_PATH, L'\0');
    DWORD len = GetTempPathW(static_cast<DWORD>(buf.size()), buf.data());
    if (len >= buf.size()) {
        buf.resize(len + 1, L'\0');
        len = GetTempPathW(static_cast<DWORD>(buf.size()), buf.data());
    }
    if (len > 0 && len < buf.size()) {
        buf.resize(len);
        return StripTrailingSlashes(buf);
    }
    const std::wstring appDir = GetAppDataDir();
    if (!appDir.empty()) {
        EnsureDirectoryExists(appDir);
        return appDir;
    }
    return DirectoryOfPath(GetCurrentExePath());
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
    const std::wstring tmpPath = path + L".tmp";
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

bool IsSafeFileBaseName(const std::wstring& name) {
    if (name.empty() || name == L"." || name == L".." || name.size() > 128) {
        return false;
    }
    for (wchar_t ch : name) {
        if (ch == L'/' || ch == L'\\' || ch == L':' || ch == L'*' || ch == L'?' ||
            ch == L'"' || ch == L'<' || ch == L'>' || ch == L'|' || ch < 0x20) {
            return false;
        }
    }
    return true;
}

bool IsValidSha256Hex(const std::wstring& s) {
    if (s.size() != 64) {
        return false;
    }
    for (wchar_t ch : s) {
        const bool isHex = (ch >= L'0' && ch <= L'9') ||
                           (ch >= L'a' && ch <= L'f') ||
                           (ch >= L'A' && ch <= L'F');
        if (!isHex) {
            return false;
        }
    }
    return true;
}

std::wstring FormatIsoUtcNow() {
    SYSTEMTIME st{};
    GetSystemTime(&st);
    wchar_t buf[32] = {};
    swprintf(buf, 32, L"%04u-%02u-%02uT%02u:%02u:%02uZ",
             st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return buf;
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
                            }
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
    for (unsigned char c : input) {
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

bool ComputeFileSha1(const std::wstring& filePath, std::wstring& outHexLower, std::wstring& outError) {
    return ComputeFileHash(filePath, BCRYPT_SHA1_ALGORITHM, 20, outHexLower, outError);
}

std::wstring NormalizePeVersionString(std::wstring raw) {
    raw = TrimWide(raw);
    if (raw.empty()) {
        return {};
    }
    if (raw.front() == L'v' || raw.front() == L'V') {
        raw.erase(raw.begin());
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
    // Trim redundant trailing ".0" when 4-part version ends in .0 (e.g. "0.2.6.0" -> "0.2.6")
    int dotCount = 0;
    for (wchar_t ch : clean) {
        if (ch == L'.') ++dotCount;
    }
    if (dotCount == 3 && clean.size() > 2 && clean.ends_with(L".0")) {
        clean.resize(clean.size() - 2);
    }
    // Reject all-zero versions like "0.0.0" or "0.0.0.0"
    bool hasNonZeroDigit = false;
    for (wchar_t ch : clean) {
        if (ch >= L'1' && ch <= L'9') {
            hasNonZeroDigit = true;
            break;
        }
    }
    return hasNonZeroDigit ? clean : std::wstring{};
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

    // 1. Try StringFileInfo (ProductVersion, then FileVersion) across translation blocks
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

    const wchar_t* const keys[] = {L"ProductVersion", L"FileVersion"};
    for (const wchar_t* key : keys) {
        for (const auto& lc : langList) {
            wchar_t subBlock[96] = {};
            swprintf(subBlock, 96, L"\\StringFileInfo\\%04x%04x\\%ls", lc.lang, lc.cp, key);
            LPVOID strPtr = nullptr;
            UINT strChars = 0;
            if (pVerQuery(buffer.data(), subBlock, &strPtr, &strChars) && strPtr && strChars > 0) {
                std::wstring val(static_cast<const wchar_t*>(strPtr));
                std::wstring norm = NormalizePeVersionString(std::move(val));
                if (!norm.empty()) {
                    return norm;
                }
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

std::wstring ResolveManifestUrl(const std::wstring& baseUrl, const std::wstring& maybeRelative) {
    const std::wstring trimmed = TrimWide(maybeRelative);
    if (trimmed.empty()) {
        return {};
    }
    if (IsHttpOrHttpsUrl(trimmed)) {
        return trimmed;
    }
    const std::wstring base = StripTrailingSlashes(TrimWide(baseUrl));
    if (base.empty()) {
        return {};
    }
    if (trimmed.front() == L'/') {
        ParsedUrl parsed{};
        if (ParseHttpUrl(base, parsed)) {
            std::wstring origin = parsed.isHttps ? L"https://" : L"http://";
            origin += parsed.host;
            const bool isDefaultPort =
                (parsed.isHttps && parsed.port == INTERNET_DEFAULT_HTTPS_PORT) ||
                (!parsed.isHttps && parsed.port == INTERNET_DEFAULT_HTTP_PORT);
            if (!isDefaultPort) {
                origin += L":" + std::to_wstring(parsed.port);
            }
            return origin + trimmed;
        }
        return base + trimmed;
    }
    return base + L"/" + trimmed;
}

// Thread-safe cancellable HINTERNET request tracker.
// Ensures Shutdown() immediately aborts any blocking WinHTTP call without double-close races.
class CancellableHttpSlot {
public:
    bool Attach(HINTERNET h) noexcept {
        SrwExclusiveLock guard(lock_);
        if (aborted_) {
            if (h != nullptr) {
                WinHttpCloseHandle(h);
            }
            handle_ = nullptr;
            return false;
        }
        handle_ = h;
        return h != nullptr;
    }

    void DetachAndClose() noexcept {
        HINTERNET toClose = nullptr;
        {
            SrwExclusiveLock guard(lock_);
            toClose = handle_;
            handle_ = nullptr;
        }
        if (toClose != nullptr) {
            WinHttpCloseHandle(toClose);
        }
    }

    void Abort() noexcept {
        HINTERNET toClose = nullptr;
        {
            SrwExclusiveLock guard(lock_);
            aborted_ = true;
            toClose = handle_;
            handle_ = nullptr;
        }
        if (toClose != nullptr) {
            WinHttpCloseHandle(toClose);
        }
    }

    void Reset() noexcept {
        SrwExclusiveLock guard(lock_);
        aborted_ = false;
        handle_ = nullptr;
    }

    bool IsAborted() const noexcept {
        SrwSharedLock guard(lock_);
        return aborted_;
    }

private:
    mutable SRWLOCK lock_ = SRWLOCK_INIT;
    HINTERNET handle_ = nullptr;
    bool aborted_ = false;
};

struct ScopedTrackedRequest {
    CancellableHttpSlot* slot = nullptr;
    HINTERNET h = nullptr;

    ScopedTrackedRequest(CancellableHttpSlot& s, HINTERNET handle) noexcept : slot(&s) {
        if (s.Attach(handle)) {
            h = handle;
        }
    }
    ~ScopedTrackedRequest() {
        if (slot != nullptr) {
            slot->DetachAndClose();
        }
    }
    ScopedTrackedRequest(const ScopedTrackedRequest&) = delete;
    ScopedTrackedRequest& operator=(const ScopedTrackedRequest&) = delete;
    bool Valid() const noexcept { return h != nullptr; }
};

ScopedHInternet OpenWinHttpSession() {
    HINTERNET h = WinHttpOpen(
        kHttpUserAgent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!h) {
        h = WinHttpOpen(
            kHttpUserAgent, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
            WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    }
    if (h) {
        // Crisp timeouts: resolve 5s, connect 8s, send 10s, receive 15s (prevents UI/shutdown hangs)
        WinHttpSetTimeouts(h, 5000, 8000, 10000, 15000);
        // Enable TLS 1.2 + TLS 1.3 where supported; fall back to TLS 1.2 only
        DWORD protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | 0x00002000u;
        if (!WinHttpSetOption(h, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols))) {
            protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
            WinHttpSetOption(h, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols));
        }
    }
    return ScopedHInternet(h);
}

std::wstring FormatWinHttpError(DWORD err) {
    switch (err) {
        case ERROR_WINHTTP_NAME_NOT_RESOLVED:
            return L"无法解析更新服务器域名（请检查网络、系统代理或自定义域名 DNS 配置）";
        case ERROR_WINHTTP_CANNOT_CONNECT:
            return L"无法连接到更新服务器（请检查网络、系统代理或 Cloudflare 自定义域名）";
        case ERROR_WINHTTP_TIMEOUT:
            return L"连接更新服务器超时，请稍后重试";
        case ERROR_WINHTTP_SECURE_FAILURE:
            return L"HTTPS/TLS 安全证书校验失败";
        case ERROR_WINHTTP_OPERATION_CANCELLED:
            return L"网络请求已取消";
        default:
            return L"网络请求失败（错误码 " + std::to_wstring(err) + L"）";
    }
}

bool HttpGetToString(const std::wstring& url, size_t maxBytes,
                     const std::atomic<bool>& cancelFlag,
                     CancellableHttpSlot& cancelSlot,
                     std::string& outBody, std::wstring& outError,
                     const wchar_t* extraHeaders = L"Accept: application/json\r\nCache-Control: no-cache\r\n") {
    outBody.clear();
    if (cancelFlag.load(std::memory_order_acquire) || cancelSlot.IsAborted()) {
        outError = L"网络请求已取消";
        return false;
    }

    ParsedUrl parsed{};
    if (!ParseHttpUrl(url, parsed)) {
        outError = L"更新地址格式无效（请以 https:// 开头）：" + url;
        return false;
    }

    ScopedHInternet session = OpenWinHttpSession();
    if (!session.Valid()) {
        outError = L"初始化 WinHTTP 网络引擎失败";
        return false;
    }

    ScopedHInternet connect(WinHttpConnect(session.h, parsed.host.c_str(), parsed.port, 0));
    if (!connect.Valid()) {
        outError = FormatWinHttpError(GetLastError());
        return false;
    }

    const DWORD flags = parsed.isHttps ? WINHTTP_FLAG_SECURE : 0u;
    ScopedTrackedRequest request(
        cancelSlot,
        WinHttpOpenRequest(connect.h, L"GET", parsed.pathAndQuery.c_str(), nullptr,
                           WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags));
    if (!request.Valid()) {
        outError = cancelSlot.IsAborted() ? L"网络请求已取消" : FormatWinHttpError(GetLastError());
        return false;
    }

    DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(request.h, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));

    const wchar_t* headers = extraHeaders ? extraHeaders : L"Cache-Control: no-cache\r\n";
    if (!WinHttpSendRequest(request.h, headers, static_cast<DWORD>(-1L),
                            WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.h, nullptr)) {
        outError = (cancelFlag.load(std::memory_order_acquire) || cancelSlot.IsAborted())
                       ? L"网络请求已取消"
                       : FormatWinHttpError(GetLastError());
        return false;
    }

    DWORD statusCode = 0;
    DWORD statusSize = sizeof(statusCode);
    if (!WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize,
                             WINHTTP_NO_HEADER_INDEX)) {
        outError = L"无法读取服务器 HTTP 状态码";
        return false;
    }
    if (statusCode != 200) {
        outError = L"更新服务器返回 HTTP " + std::to_wstring(statusCode);
        return false;
    }

    std::vector<char> chunk(16384);
    for (;;) {
        if (cancelFlag.load(std::memory_order_acquire) || cancelSlot.IsAborted()) {
            outError = L"网络请求已取消";
            return false;
        }
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(request.h, &avail)) {
            outError = cancelSlot.IsAborted() ? L"网络请求已取消" : FormatWinHttpError(GetLastError());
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
            outError = cancelSlot.IsAborted() ? L"网络请求已取消" : FormatWinHttpError(GetLastError());
            return false;
        }
        if (readNow == 0) {
            break;
        }
        if (outBody.size() + readNow > maxBytes) {
            outError = L"更新清单体积超过安全上限";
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

template <typename ProgressFn>
bool HttpDownloadToFile(const std::wstring& url,
                        const std::wstring& destPath,
                        uint64_t expectedSizeHint,
                        const std::atomic<bool>& cancelFlag,
                        CancellableHttpSlot& cancelSlot,
                        ProgressFn&& onProgress,
                        uint64_t& outBytesDownloaded,
                        std::wstring& outError) {
    outBytesDownloaded = 0;
    if (cancelFlag.load(std::memory_order_acquire) || cancelSlot.IsAborted()) {
        outError = L"下载已取消";
        return false;
    }

    ParsedUrl parsed{};
    if (!ParseHttpUrl(url, parsed)) {
        outError = L"下载地址无效：" + url;
        return false;
    }

    ScopedHInternet session = OpenWinHttpSession();
    if (!session.Valid()) {
        outError = L"初始化 WinHTTP 下载引擎失败";
        return false;
    }

    ScopedHInternet connect(WinHttpConnect(session.h, parsed.host.c_str(), parsed.port, 0));
    if (!connect.Valid()) {
        outError = FormatWinHttpError(GetLastError());
        return false;
    }

    const DWORD flags = parsed.isHttps ? WINHTTP_FLAG_SECURE : 0u;
    ScopedTrackedRequest request(
        cancelSlot,
        WinHttpOpenRequest(connect.h, L"GET", parsed.pathAndQuery.c_str(), nullptr,
                           WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags));
    if (!request.Valid()) {
        outError = cancelSlot.IsAborted() ? L"下载已取消" : FormatWinHttpError(GetLastError());
        return false;
    }

    DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(request.h, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));

    if (!WinHttpSendRequest(request.h, L"Cache-Control: no-cache\r\n", static_cast<DWORD>(-1L),
                            WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.h, nullptr)) {
        outError = (cancelFlag.load(std::memory_order_acquire) || cancelSlot.IsAborted())
                       ? L"下载已取消"
                       : FormatWinHttpError(GetLastError());
        return false;
    }

    DWORD statusCode = 0;
    DWORD statusSize = sizeof(statusCode);
    if (!WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize,
                             WINHTTP_NO_HEADER_INDEX)) {
        outError = L"无法读取下载响应状态码";
        return false;
    }
    if (statusCode != 200) {
        outError = L"下载文件失败，服务器返回 HTTP " + std::to_wstring(statusCode);
        return false;
    }

    uint64_t contentLength = expectedSizeHint;
    wchar_t lenBuf[32] = {};
    DWORD lenBufBytes = sizeof(lenBuf);
    if (WinHttpQueryHeaders(request.h, WINHTTP_QUERY_CONTENT_LENGTH,
                            WINHTTP_HEADER_NAME_BY_INDEX, lenBuf, &lenBufBytes,
                            WINHTTP_NO_HEADER_INDEX)) {
        const uint64_t parsedLen = std::wcstoull(lenBuf, nullptr, 10);
        if (parsedLen > 0) {
            contentLength = parsedLen;
        }
    }
    if (contentLength > kMaxDownloadBytes) {
        outError = L"下载文件体积超过安全上限（128 MB）";
        return false;
    }

    const std::wstring parent = DirectoryOfPath(destPath);
    if (!parent.empty()) {
        EnsureDirectoryExists(parent);
    }

    ScopedHandle file(CreateFileW(
        destPath.c_str(), GENERIC_WRITE, 0, nullptr,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!file.Valid()) {
        const DWORD lastErr = GetLastError();
        if (lastErr == ERROR_ACCESS_DENIED) {
            outError = L"目标目录无写入权限（请尝试“以管理员身份运行”或移至非系统保护目录）：" + destPath;
        } else {
            outError = L"无法创建临时下载文件（错误码 " + std::to_wstring(lastErr) + L"）：" + destPath;
        }
        return false;
    }

    std::vector<char> buf(65536);
    uint64_t downloaded = 0;
    for (;;) {
        if (cancelFlag.load(std::memory_order_acquire) || cancelSlot.IsAborted()) {
            outError = L"下载已取消";
            return false;
        }
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(request.h, &avail)) {
            outError = cancelSlot.IsAborted() ? L"下载已取消" : FormatWinHttpError(GetLastError());
            return false;
        }
        if (avail == 0) {
            break;
        }
        const DWORD toRead = static_cast<DWORD>(std::min<size_t>(avail, buf.size()));
        DWORD readNow = 0;
        if (!WinHttpReadData(request.h, buf.data(), toRead, &readNow)) {
            outError = cancelSlot.IsAborted() ? L"下载已取消" : FormatWinHttpError(GetLastError());
            return false;
        }
        if (readNow == 0) {
            break;
        }
        if (downloaded + readNow > kMaxDownloadBytes) {
            outError = L"下载流超过安全体积上限（128 MB）";
            return false;
        }
        DWORD written = 0;
        if (!WriteFile(file.h, buf.data(), readNow, &written, nullptr) || written != readNow) {
            outError = L"写入下载文件失败（磁盘空间不足或无权限）";
            return false;
        }
        downloaded += readNow;
        onProgress(downloaded, contentLength);
    }

    FlushFileBuffers(file.h);
    if (downloaded == 0) {
        outError = L"下载到的文件为空（0 字节）";
        return false;
    }
    outBytesDownloaded = downloaded;
    return true;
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
    if (totalSize <= fromOffset) {
        return false;
    }
    const uint64_t toRead64 = std::min<uint64_t>(totalSize - fromOffset, 65536ull);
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
// Self-Update Batch Script Helper
// ============================================================================

std::wstring EscapeBatchPercent(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size() + 4);
    for (wchar_t ch : s) {
        if (ch == L'%') {
            out += L"%%";
        } else {
            out.push_back(ch);
        }
    }
    return out;
}

bool VerifyPeExecutableFile(const std::wstring& path, std::wstring& outError) {
    ScopedHandle file(CreateFileW(
        path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!file.Valid()) {
        outError = L"无法打开新版本程序文件进行校验";
        return false;
    }
    LARGE_INTEGER sizeLi{};
    if (!GetFileSizeEx(file.h, &sizeLi) || static_cast<uint64_t>(sizeLi.QuadPart) < kMinExeBytes) {
        outError = L"下载的程序体积异常过小，已中止替换";
        return false;
    }
    char magic[2] = {};
    DWORD readNow = 0;
    if (!ReadFile(file.h, magic, 2, &readNow, nullptr) || readNow != 2 ||
        magic[0] != 'M' || magic[1] != 'Z') {
        outError = L"下载的文件不是有效的 Windows 可执行程序（缺少 MZ 头），已中止替换";
        return false;
    }
    return true;
}

bool LaunchSelfReplaceHelper(const std::wstring& currentExe,
                             const std::wstring& newExe,
                             std::wstring& outError) {
    const DWORD pid = GetCurrentProcessId();
    const std::wstring scriptPath = JoinPath(
        GetTempDir(), L"nrfw_trainer_update_" + std::to_wstring(pid) + L".cmd");

    const std::wstring targetDir = DirectoryOfPath(currentExe);
    const std::wstring bakExe = currentExe + L".old";
    std::wstring scriptW;
    scriptW += L"@echo off\r\n";
    scriptW += L"chcp 65001 >nul\r\n";
    scriptW += L"set \"PID=" + std::to_wstring(pid) + L"\"\r\n";
    scriptW += L"set \"TARGET=" + EscapeBatchPercent(currentExe) + L"\"\r\n";
    scriptW += L"set \"TARGETDIR=" + EscapeBatchPercent(targetDir) + L"\"\r\n";
    scriptW += L"set \"NEWFILE=" + EscapeBatchPercent(newExe) + L"\"\r\n";
    scriptW += L"set \"BAKFILE=" + EscapeBatchPercent(bakExe) + L"\"\r\n";
    scriptW += L"for /L %%i in (1,1,40) do (\r\n";
    scriptW += L"  tasklist /FI \"PID eq %PID%\" /FO CSV /NH 2>nul | findstr /C:\",\\\"%PID%\\\",\" >nul\r\n";
    scriptW += L"  if errorlevel 1 goto :replace\r\n";
    scriptW += L"  ping -n 2 127.0.0.1 >nul\r\n";
    scriptW += L")\r\n";
    scriptW += L":replace\r\n";
    scriptW += L"for /L %%r in (1,1,15) do (\r\n";
    scriptW += L"  if exist \"%BAKFILE%\" del /f /q \"%BAKFILE%\" >nul 2>&1\r\n";
    scriptW += L"  move /y \"%TARGET%\" \"%BAKFILE%\" >nul 2>&1\r\n";
    scriptW += L"  move /y \"%NEWFILE%\" \"%TARGET%\" >nul 2>&1\r\n";
    scriptW += L"  if exist \"%TARGET%\" if not exist \"%NEWFILE%\" goto :launch\r\n";
    scriptW += L"  ping -n 2 127.0.0.1 >nul\r\n";
    scriptW += L")\r\n";
    scriptW += L"if exist \"%BAKFILE%\" if not exist \"%TARGET%\" move /y \"%BAKFILE%\" \"%TARGET%\" >nul 2>&1\r\n";
    scriptW += L"goto :cleanup\r\n";
    scriptW += L":launch\r\n";
    scriptW += L"if exist \"%BAKFILE%\" del /f /q \"%BAKFILE%\" >nul 2>&1\r\n";
    scriptW += L"start \"\" /D \"%TARGETDIR%\" \"%TARGET%\"\r\n";
    scriptW += L":cleanup\r\n";
    scriptW += L"(goto) 2>nul & del /f /q \"%~f0\"\r\n";

    if (!WriteUtf8FileAtomic(scriptPath, WideToUtf8(scriptW))) {
        outError = L"无法创建自动替换辅助脚本：" + scriptPath;
        return false;
    }

    // Outer quotes around command string ensure cmd.exe handles spaces/Chinese/parentheses safely
    std::wstring cmdLine = L"cmd.exe /d /c \"\"" + scriptPath + L"\"\"";
    std::vector<wchar_t> cmdBuf(cmdLine.begin(), cmdLine.end());
    cmdBuf.push_back(L'\0');

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};

    const wchar_t* cwdPtr = targetDir.empty() ? nullptr : targetDir.c_str();
    const BOOL ok = CreateProcessW(
        nullptr, cmdBuf.data(), nullptr, nullptr, FALSE,
        CREATE_NO_WINDOW | DETACHED_PROCESS, nullptr, cwdPtr, &si, &pi);
    if (!ok) {
        DeleteFileW(scriptPath.c_str());
        outError = L"启动自动替换进程失败（错误码 " + std::to_wstring(GetLastError()) + L"）";
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

// ============================================================================
// Public QQ 闪传 SSR Metadata Inspector (Read-Only __NUXT_DATA__, Zero Auth/Bypass)
// ============================================================================

struct QqShareFileMeta {
    std::wstring name;
    std::wstring sha1Lower; // 40-char lowercase hex
    uint64_t sizeBytes = 0;
    uint64_t createTimestampMs = 0;
};

struct QqShareMetadata {
    bool valid = false;
    std::wstring filesetName;
    uint64_t lastUpdateMs = 0;
    std::vector<QqShareFileMeta> files;
};

std::wstring FormatEpochMsUtc8(uint64_t epochMs) {
    if (epochMs == 0) {
        return {};
    }
    // Convert Unix epoch ms + 8 hours (UTC+8 Beijing time) to Windows FILETIME (100ns since 1601-01-01)
    const uint64_t unixSecUtc8 = (epochMs / 1000ull) + 8ull * 3600ull;
    const uint64_t ftVal = (unixSecUtc8 + 11644473600ull) * 10000000ull;
    FILETIME ft{};
    ft.dwLowDateTime = static_cast<DWORD>(ftVal & 0xFFFFFFFFull);
    ft.dwHighDateTime = static_cast<DWORD>(ftVal >> 32);
    SYSTEMTIME st{};
    if (!FileTimeToSystemTime(&ft, &st)) {
        return {};
    }
    wchar_t buf[32] = {};
    swprintf(buf, 32, L"%04u-%02u-%02u %02u:%02u",
             st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
    return buf;
}

const JsonValue* NuxtResolveRef(const std::vector<JsonValue>& table, const JsonValue* v, int depth = 0) {
    if (!v || depth > 12) {
        return nullptr;
    }
    if (v->type == JsonValue::Type::Number && v->intVal >= 0 &&
        static_cast<size_t>(v->intVal) < table.size()) {
        return NuxtResolveRef(table, &table[static_cast<size_t>(v->intVal)], depth + 1);
    }
    if (v->type == JsonValue::Type::Array && v->arrVal.size() == 2 &&
        v->arrVal[0].type == JsonValue::Type::String &&
        (v->arrVal[0].strVal == "ShallowReactive" ||
         v->arrVal[0].strVal == "Reactive" ||
         v->arrVal[0].strVal == "Ref")) {
        return NuxtResolveRef(table, &v->arrVal[1], depth + 1);
    }
    return v;
}

std::string NuxtGetString(const std::vector<JsonValue>& table, const JsonValue* obj, const char* key) {
    if (!obj || obj->type != JsonValue::Type::Object) {
        return {};
    }
    const JsonValue* resolved = NuxtResolveRef(table, obj->Get(key));
    if (resolved && resolved->type == JsonValue::Type::String) {
        return resolved->strVal;
    }
    return {};
}

uint64_t NuxtGetUInt64(const std::vector<JsonValue>& table, const JsonValue* obj, const char* key) {
    if (!obj || obj->type != JsonValue::Type::Object) {
        return 0;
    }
    const JsonValue* resolved = NuxtResolveRef(table, obj->Get(key));
    if (!resolved) {
        return 0;
    }
    if (resolved->type == JsonValue::Type::Number && resolved->intVal > 0) {
        return static_cast<uint64_t>(resolved->intVal);
    }
    if (resolved->type == JsonValue::Type::String && !resolved->strVal.empty()) {
        return std::strtoull(resolved->strVal.c_str(), nullptr, 10);
    }
    return 0;
}

bool ParseQqShareNuxtHtml(std::string_view html, QqShareMetadata& out) {
    out = {};
    const size_t idPos = html.find("id=\"__NUXT_DATA__\"");
    if (idPos == std::string_view::npos) {
        return false;
    }
    const size_t openEnd = html.find('>', idPos);
    if (openEnd == std::string_view::npos) {
        return false;
    }
    const size_t closeStart = html.find("</script>", openEnd + 1);
    if (closeStart == std::string_view::npos || closeStart <= openEnd + 1) {
        return false;
    }
    const std::string_view jsonSlice = html.substr(openEnd + 1, closeStart - (openEnd + 1));

    JsonValue root;
    JsonParser parser(jsonSlice);
    if (!parser.Parse(root) || root.type != JsonValue::Type::Array || root.arrVal.empty()) {
        return false;
    }
    const auto& table = root.arrVal;
    const JsonValue* topObj = NuxtResolveRef(table, &table[0]);
    if (!topObj || topObj->type != JsonValue::Type::Object) {
        return false;
    }
    const JsonValue* dataObj = NuxtResolveRef(table, topObj->Get("data"));
    if (!dataObj || dataObj->type != JsonValue::Type::Object) {
        return false;
    }

    for (const auto& kv : dataObj->objVal) {
        if (kv.first.find("GetFileset") != std::string::npos) {
            const JsonValue* resp = NuxtResolveRef(table, &kv.second);
            const JsonValue* inner = resp ? NuxtResolveRef(table, resp->Get("data")) : nullptr;
            const JsonValue* fsObj = inner ? NuxtResolveRef(table, inner->Get("fileset")) : nullptr;
            if (fsObj && fsObj->type == JsonValue::Type::Object) {
                out.filesetName = Utf8ToWide(NuxtGetString(table, fsObj, "name"));
                uint64_t updMs = NuxtGetUInt64(table, fsObj, "update_timestamp");
                if (updMs == 0) {
                    const uint64_t appendSec = NuxtGetUInt64(table, fsObj, "last_append_time");
                    if (appendSec > 0) {
                        updMs = appendSec * 1000ull;
                    }
                }
                if (updMs > out.lastUpdateMs) {
                    out.lastUpdateMs = updMs;
                }
            }
        } else if (kv.first.find("GetFileList") != std::string::npos) {
            const JsonValue* resp = NuxtResolveRef(table, &kv.second);
            const JsonValue* inner = resp ? NuxtResolveRef(table, resp->Get("data")) : nullptr;
            const JsonValue* listsArr = inner ? NuxtResolveRef(table, inner->Get("file_lists")) : nullptr;
            if (listsArr && listsArr->type == JsonValue::Type::Array) {
                for (const JsonValue& listRef : listsArr->arrVal) {
                    const JsonValue* listObj = NuxtResolveRef(table, &listRef);
                    const JsonValue* flArr = listObj ? NuxtResolveRef(table, listObj->Get("file_list")) : nullptr;
                    if (!flArr || flArr->type != JsonValue::Type::Array) {
                        continue;
                    }
                    for (const JsonValue& fileRef : flArr->arrVal) {
                        const JsonValue* fObj = NuxtResolveRef(table, &fileRef);
                        if (!fObj || fObj->type != JsonValue::Type::Object) {
                            continue;
                        }
                        QqShareFileMeta meta;
                        meta.name = Utf8ToWide(NuxtGetString(table, fObj, "name"));
                        meta.sha1Lower = ToLowerWide(Utf8ToWide(NuxtGetString(table, fObj, "file_sha1")));
                        meta.sizeBytes = NuxtGetUInt64(table, fObj, "file_size");
                        meta.createTimestampMs = NuxtGetUInt64(table, fObj, "create_timestamp");
                        if (meta.createTimestampMs > out.lastUpdateMs) {
                            out.lastUpdateMs = meta.createTimestampMs;
                        }
                        if (!meta.name.empty() && meta.sha1Lower.size() == 40) {
                            out.files.push_back(std::move(meta));
                        }
                    }
                }
            }
        }
    }

    out.valid = !out.files.empty();
    return out.valid;
}

bool FetchQqShareMetadata(const std::wstring& shareUrl,
                          const std::atomic<bool>& cancelFlag,
                          CancellableHttpSlot& cancelSlot,
                          QqShareMetadata& out) {
    out = {};
    if (!StartsWithIgnoreCase(shareUrl, kQqShareHostPrefix)) {
        return false;
    }
    std::string html;
    std::wstring err;
    // Public read-only SSR HTML GET (no auth/CAPTCHA bypass)
    const wchar_t* htmlHeaders =
        L"Accept: text/html,application/xhtml+xml,application/xml;q=0.9,*/*;q=0.8\r\n"
        L"Accept-Language: zh-CN,zh;q=0.9\r\n"
        L"Cache-Control: no-cache\r\n";
    if (!HttpGetToString(shareUrl, 1024u * 1024u, cancelFlag, cancelSlot, html, err, htmlHeaders)) {
        return false;
    }
    return ParseQqShareNuxtHtml(html, out);
}

// ============================================================================
// Manifest & Metadata Parsing
// ============================================================================

struct ParsedChannelManifest {
    std::wstring version;
    std::wstring publishedAt;
    UpdateMode mode = UpdateMode::Unknown;
    std::wstring changelog;
    std::wstring externalUrl;
    std::wstring externalLabel;
    std::vector<UpdateFileInfo> files;
};

bool ParseChannelManifestObj(const JsonValue& obj,
                             const std::wstring& workerBaseUrl,
                             ParsedChannelManifest& out) {
    if (obj.type != JsonValue::Type::Object) {
        return false;
    }
    out = {};
    out.version = TrimWide(obj.GetWString("version"));
    out.publishedAt = TrimWide(obj.GetWString("publishedAt"));
    out.changelog = obj.GetWString("changelog");
    out.externalUrl = TrimWide(obj.GetWString("externalUrl"));
    out.externalLabel = TrimWide(obj.GetWString("externalLabel", L"前往下载"));
    if (out.externalLabel.empty()) {
        out.externalLabel = L"前往下载";
    }

    const std::wstring modeStr = ToLowerWide(TrimWide(obj.GetWString("mode")));
    if (modeStr == L"direct") {
        out.mode = UpdateMode::Direct;
    } else if (modeStr == L"external_link" || modeStr == L"external" || modeStr == L"link") {
        out.mode = UpdateMode::ExternalLink;
    } else {
        out.mode = UpdateMode::Unknown;
    }

    const JsonValue* filesVal = obj.Get("files");
    if (filesVal && filesVal->type == JsonValue::Type::Array) {
        for (const JsonValue& item : filesVal->arrVal) {
            if (item.type != JsonValue::Type::Object) {
                continue;
            }
            UpdateFileInfo fi;
            fi.name = TrimWide(item.GetWString("name"));
            fi.url = ResolveManifestUrl(workerBaseUrl, item.GetWString("url"));
            fi.sha256 = ToLowerWide(TrimWide(item.GetWString("sha256")));
            fi.sizeBytes = item.GetUInt64("size", item.GetUInt64("sizeBytes", 0));
            if (!fi.name.empty()) {
                out.files.push_back(std::move(fi));
            }
        }
    }

    // Fallback: infer mode if omitted
    if (out.mode == UpdateMode::Unknown) {
        if (!out.files.empty()) {
            out.mode = UpdateMode::Direct;
        } else if (!out.externalUrl.empty()) {
            out.mode = UpdateMode::ExternalLink;
        }
    }
    return !out.version.empty();
}

std::wstring ReadLocalZhMetaVersion(const std::wstring& gameDir) {
    auto tryRead = [](const std::wstring& metaPath) -> std::wstring {
        std::string raw;
        if (!ReadFileToUtf8String(metaPath, 65536, raw)) {
            return {};
        }
        JsonValue root;
        JsonParser parser(raw);
        if (!parser.Parse(root) || root.type != JsonValue::Type::Object) {
            return {};
        }
        return TrimWide(root.GetWString("version"));
    };

    if (!gameDir.empty()) {
        std::wstring ver = tryRead(JoinPath(gameDir, kZhVersionMetaFileName));
        if (!ver.empty()) {
            return ver;
        }
    }
    const std::wstring appDir = GetAppDataDir();
    if (!appDir.empty()) {
        std::wstring ver = tryRead(JoinPath(appDir, kZhVersionMetaFileName));
        if (!ver.empty()) {
            return ver;
        }
    }
    return {};
}

void SaveLocalZhMeta(const std::wstring& gameDir,
                     const std::wstring& version,
                     const std::vector<UpdateFileInfo>& files) {
    std::string json = "{\n";
    json += "  \"version\": " + JsonQuoteWide(version) + ",\n";
    json += "  \"updatedAt\": " + JsonQuoteWide(FormatIsoUtcNow()) + ",\n";
    json += "  \"gameDir\": " + JsonQuoteWide(gameDir) + ",\n";
    json += "  \"files\": {\n";
    for (size_t i = 0; i < files.size(); ++i) {
        json += "    " + JsonQuoteWide(files[i].name) + ": " + JsonQuoteWide(files[i].sha256);
        if (i + 1 < files.size()) {
            json += ",";
        }
        json += "\n";
    }
    json += "  }\n";
    json += "}\n";

    if (!gameDir.empty()) {
        WriteUtf8FileAtomic(JoinPath(gameDir, kZhVersionMetaFileName), json);
    }
    const std::wstring appDir = GetAppDataDir();
    if (!appDir.empty()) {
        WriteUtf8FileAtomic(JoinPath(appDir, kZhVersionMetaFileName), json);
    }
}

} // namespace

// ============================================================================
// UpdateManager::Impl
// ============================================================================

struct UpdateManager::Impl {
    mutable SRWLOCK lock = SRWLOCK_INIT;
    UpdaterSnapshot snapshot{};
    std::wstring configFilePath;

    std::atomic<bool> cancelRequested{false};
    std::atomic<bool> trainerBusy{false};
    std::atomic<bool> zhPatchBusy{false};
    CancellableHttpSlot trainerHttpSlot;
    CancellableHttpSlot zhPatchHttpSlot;
    HANDLE trainerThread = nullptr;
    HANDLE zhPatchThread = nullptr;

    struct ThreadTask {
        Impl* self = nullptr;
        UpdateChannel channel = UpdateChannel::Trainer;
        bool isApply = false;
    };

    CancellableHttpSlot& HttpSlotRef(UpdateChannel ch) noexcept {
        return (ch == UpdateChannel::Trainer) ? trainerHttpSlot : zhPatchHttpSlot;
    }

    ChannelUpdateStatus& ChannelRefLocked(UpdateChannel ch) noexcept {
        return (ch == UpdateChannel::Trainer) ? snapshot.trainer : snapshot.zhPatch;
    }

    const ChannelUpdateStatus& ChannelRefLocked(UpdateChannel ch) const noexcept {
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

        // Priority:
        //  (a) <exeDir>\updater_config.json (if user manually placed one beside the .exe)
        //  (b) %LOCALAPPDATA%\NRFWOpenBetaTrainer\updater_config.json (if saved via UI)
        //  (c) Built-in default config JSON embedded directly inside the .exe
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
        configFilePath = chosenPath;

        UpdaterConfig cfg{};
        cfg.workerBaseUrl = kDefaultWorkerBaseUrl;
        cfg.manifestPath = L"/manifest.json";
        if (!raw.empty()) {
            JsonValue root;
            JsonParser parser(raw);
            if (parser.Parse(root) && root.type == JsonValue::Type::Object) {
                const std::wstring loadedUrl = StripTrailingSlashes(TrimWide(root.GetWString("workerBaseUrl")));
                if (!loadedUrl.empty() && !IsPlaceholderBaseUrl(loadedUrl)) {
                    cfg.workerBaseUrl = loadedUrl;
                }
                std::wstring mp = TrimWide(root.GetWString("manifestPath", L"/manifest.json"));
                if (!mp.empty()) {
                    if (mp.front() != L'/') {
                        mp.insert(mp.begin(), L'/');
                    }
                    cfg.manifestPath = mp;
                }
                cfg.gameDirOverride = StripTrailingSlashes(TrimWide(root.GetWString("gameDirOverride")));
                cfg.autoCheckOnStartup = root.GetBool("autoCheckOnStartup", false);
            }
        }
        snapshot.config = std::move(cfg);
    }

    bool SaveConfigLocked() {
        std::string json = "{\n";
        json += "  \"workerBaseUrl\": " + JsonQuoteWide(snapshot.config.workerBaseUrl) + ",\n";
        json += "  \"manifestPath\": " + JsonQuoteWide(snapshot.config.manifestPath) + ",\n";
        json += "  \"gameDirOverride\": " + JsonQuoteWide(snapshot.config.gameDirOverride) + ",\n";
        json += "  \"autoCheckOnStartup\": ";
        json += (snapshot.config.autoCheckOnStartup ? "true" : "false");
        json += "\n}\n";

        // Keep the .exe directory 100% single-file clean: only write beside .exe if a user
        // already manually placed updater_config.json there; otherwise always save to %LOCALAPPDATA%.
        const std::wstring exeDir = DirectoryOfPath(GetCurrentExePath());
        const std::wstring exeCfg = JoinPath(exeDir, kDefaultConfigFileName);
        if (FileExists(exeCfg) && WriteUtf8FileAtomic(exeCfg, json)) {
            configFilePath = exeCfg;
            return true;
        }
        const std::wstring appDir = GetAppDataDir();
        if (!appDir.empty()) {
            const std::wstring appCfg = JoinPath(appDir, kDefaultConfigFileName);
            if (WriteUtf8FileAtomic(appCfg, json)) {
                configFilePath = appCfg;
                return true;
            }
        }
        if (WriteUtf8FileAtomic(exeCfg, json)) {
            configFilePath = exeCfg;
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

        bool zhDetected = false;
        std::wstring zhLocalVer = L"未安装";
        if (!gameDir.empty()) {
            const std::wstring dllPath = JoinPath(gameDir, kZhDllFileName);
            const std::wstring jsonPath = JoinPath(gameDir, kZhJsonFileName);
            const bool hasDll = FileExists(dllPath);
            const bool hasJson = FileExists(jsonPath);
            if (hasDll && hasJson) {
                zhDetected = true;
                // Priority 1: PE VS_VERSION_INFO embedded in <gameDir>\version.dll
                std::wstring peVer = ReadPeFileVersion(dllPath);
                if (!peVer.empty()) {
                    zhLocalVer = std::move(peVer);
                } else {
                    // Priority 2: local nrfw_zh_version.json metadata marker
                    std::wstring metaVer = ReadLocalZhMetaVersion(gameDir);
                    if (!metaVer.empty()) {
                        zhLocalVer = std::move(metaVer);
                    } else {
                        // Priority 3: known standalone SHA-256 fingerprint table (v0.2.5)
                        std::wstring dllHash, jsonHash, dummyErr;
                        if (ComputeFileSha256(dllPath, dllHash, dummyErr) &&
                            ComputeFileSha256(jsonPath, jsonHash, dummyErr) &&
                            dllHash == kKnownV025VersionDllSha256 &&
                            jsonHash == kKnownV025DeltaJsonSha256) {
                            zhLocalVer = L"0.2.5";
                        } else {
                            zhLocalVer = L"已安装(版本未知)";
                        }
                    }
                }
            } else if (hasDll || hasJson) {
                zhDetected = false;
                zhLocalVer = L"文件不完整";
            }
        } else {
            zhLocalVer = L"未检测到游戏目录";
        }

        SrwExclusiveLock guard(lock);
        snapshot.detectedGameDir = std::move(gameDir);
        snapshot.gameRunning = running;
        snapshot.trainer.channel = UpdateChannel::Trainer;
        snapshot.trainer.localVersion = kTrainerVersion;
        snapshot.zhPatch.channel = UpdateChannel::ZhPatch;
        snapshot.zhPatch.zhPatchDetected = zhDetected;
        snapshot.zhPatch.localVersion = std::move(zhLocalVer);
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

        UpdaterConfig cfg;
        std::wstring localVer;
        std::wstring gameDir;
        bool zhDetected = false;
        {
            SrwExclusiveLock guard(lock);
            cfg = snapshot.config;
            gameDir = snapshot.detectedGameDir;
            auto& st = ChannelRefLocked(ch);
            localVer = st.localVersion;
            zhDetected = st.zhPatchDetected;
            st.phase = UpdatePhase::Checking;
            st.progressPercent = 0;
            st.downloadedBytes = 0;
            st.totalBytes = 0;
            st.lastSuccess = true;
            st.statusMessage = (ch == UpdateChannel::Trainer)
                                   ? L"正在探测修改器新版本..."
                                   : L"正在探测汉化包新版本...";
            st.statusSeq++;
        }

        if (IsPlaceholderBaseUrl(cfg.workerBaseUrl)) {
            SetChannelError(
                ch, L"尚未配置更新服务器域名：请先部署 Cloudflare Worker 并在 updater_config.json 中填入 workerBaseUrl");
            return;
        }

        const std::wstring manifestUrl = ResolveManifestUrl(cfg.workerBaseUrl, cfg.manifestPath);
        std::string body;
        std::wstring err;
        if (!HttpGetToString(manifestUrl, kMaxManifestBytes, cancelRequested, HttpSlotRef(ch), body, err)) {
            SetChannelError(ch, L"探测更新失败：" + err);
            return;
        }

        JsonValue root;
        JsonParser parser(body);
        if (!parser.Parse(root) || root.type != JsonValue::Type::Object) {
            SetChannelError(ch, L"更新清单 JSON 格式无效，请检查 Cloudflare Worker 配置");
            return;
        }

        const char* channelKey = (ch == UpdateChannel::Trainer) ? "trainer" : "zh_patch";
        const JsonValue* channelsObj = root.Get("channels");
        const JsonValue* chVal = nullptr;
        if (channelsObj && channelsObj->type == JsonValue::Type::Object) {
            chVal = channelsObj->Get(channelKey);
        }
        if (!chVal) {
            chVal = root.Get(channelKey);
        }
        if (!chVal) {
            SetChannelError(ch, std::wstring(L"更新清单中缺少通道配置：") + Utf8ToWide(channelKey));
            return;
        }

        ParsedChannelManifest parsed{};
        if (!ParseChannelManifestObj(*chVal, cfg.workerBaseUrl, parsed)) {
            SetChannelError(ch, L"更新清单缺少有效版本号（version）");
            return;
        }

        bool hasUpdate = false;
        std::wstring effectiveLocalVer = localVer;
        std::wstring qqSummaryNote;

        if (ch == UpdateChannel::Trainer) {
            hasUpdate = (UpdateManager::CompareSemVer(kTrainerVersion, parsed.version) < 0);
        } else {
            // Check if local zh_patch files already exactly match remote manifest SHA-256s
            bool allHashesMatch = false;
            if (zhDetected && !gameDir.empty() && !parsed.files.empty()) {
                allHashesMatch = true;
                for (const auto& fi : parsed.files) {
                    if (!IsSafeFileBaseName(fi.name) || !IsValidSha256Hex(fi.sha256)) {
                        allHashesMatch = false;
                        break;
                    }
                    std::wstring actualHash, hashErr;
                    if (!ComputeFileSha256(JoinPath(gameDir, fi.name), actualHash, hashErr) ||
                        actualHash != fi.sha256) {
                        allHashesMatch = false;
                        break;
                    }
                }
            }

            if (allHashesMatch) {
                hasUpdate = false;
                effectiveLocalVer = parsed.version;
            } else if (!zhDetected) {
                hasUpdate = true;
            } else if (localVer == L"已安装(版本未知)") {
                hasUpdate = true;
            } else {
                hasUpdate = (UpdateManager::CompareSemVer(localVer, parsed.version) < 0);
            }

            // In external_link mode pointing to public QQ 闪传, inspect public SSR metadata
            // (file_sha1 + last upload timestamp) to detect newly uploaded files automatically.
            if (parsed.mode == UpdateMode::ExternalLink &&
                StartsWithIgnoreCase(parsed.externalUrl, kQqShareHostPrefix)) {
                QqShareMetadata qqMeta;
                if (FetchQqShareMetadata(parsed.externalUrl, cancelRequested, HttpSlotRef(ch), qqMeta) &&
                    qqMeta.valid) {
                    const std::wstring uploadTimeStr = FormatEpochMsUtc8(qqMeta.lastUpdateMs);
                    if (!uploadTimeStr.empty()) {
                        parsed.publishedAt = uploadTimeStr;
                    }

                    const QqShareFileMeta* qqDll = nullptr;
                    const QqShareFileMeta* qqJson = nullptr;
                    for (const auto& f : qqMeta.files) {
                        if (_wcsicmp(f.name.c_str(), kZhDllFileName) == 0) {
                            qqDll = &f;
                        } else if (_wcsicmp(f.name.c_str(), kZhJsonFileName) == 0) {
                            qqJson = &f;
                        }
                    }

                    if (qqDll || qqJson) {
                        std::vector<std::wstring> changedNames;
                        bool comparedAny = false;
                        auto checkOne = [&](const QqShareFileMeta* qf) {
                            if (!qf) return;
                            comparedAny = true;
                            if (gameDir.empty()) {
                                changedNames.push_back(qf->name);
                                return;
                            }
                            std::wstring localSha1, sha1Err;
                            if (!ComputeFileSha1(JoinPath(gameDir, qf->name), localSha1, sha1Err) ||
                                localSha1 != qf->sha1Lower) {
                                changedNames.push_back(qf->name);
                            }
                        };
                        checkOne(qqDll);
                        checkOne(qqJson);

                        if (comparedAny && changedNames.empty()) {
                            // Local files match QQ 闪传's exact SHA-1s byte-for-byte!
                            hasUpdate = false;
                            if (effectiveLocalVer == L"已安装(版本未知)") {
                                effectiveLocalVer = parsed.version;
                            }
                            if (!uploadTimeStr.empty()) {
                                qqSummaryNote = L"QQ 闪传文件校验一致（最近上传 " + uploadTimeStr + L"）";
                            }
                        } else if (!changedNames.empty()) {
                            hasUpdate = true;
                            std::wstring diffList;
                            for (size_t i = 0; i < changedNames.size(); ++i) {
                                if (i > 0) diffList += L"、";
                                diffList += changedNames[i];
                            }
                            qqSummaryNote = L"QQ 闪传检测到文件更新";
                            if (!uploadTimeStr.empty()) {
                                qqSummaryNote += L"（最近上传 " + uploadTimeStr + L"）";
                            }
                            qqSummaryNote += L"：" + diffList;
                            if (!parsed.changelog.empty()) {
                                parsed.changelog += L"\r\n[" + qqSummaryNote + L"]";
                            } else {
                                parsed.changelog = qqSummaryNote;
                            }
                        }
                    }
                }
            }
        }

        SrwExclusiveLock guard(lock);
        auto& st = ChannelRefLocked(ch);
        st.localVersion = effectiveLocalVer;
        st.remoteVersion = parsed.version;
        st.publishedAt = parsed.publishedAt;
        st.mode = parsed.mode;
        st.changelog = parsed.changelog;
        st.externalUrl = parsed.externalUrl;
        st.externalLabel = parsed.externalLabel;
        st.files = parsed.files;
        st.updateAvailable = hasUpdate;
        st.lastSuccess = true;
        st.progressPercent = 0;

        if (!hasUpdate) {
            st.phase = UpdatePhase::UpToDate;
            if (!qqSummaryNote.empty()) {
                st.statusMessage = L"汉化包已是最新 (v" + st.localVersion + L") · " + qqSummaryNote;
            } else {
                st.statusMessage = (ch == UpdateChannel::Trainer)
                                       ? (L"修改器已是最新版本 (v" + st.localVersion + L")")
                                       : (L"汉化包已是最新版本 (v" + st.localVersion + L")");
            }
        } else {
            st.phase = UpdatePhase::UpdateAvailable;
            const std::wstring modeHint = (parsed.mode == UpdateMode::ExternalLink)
                                              ? L"（外链下载）"
                                              : L"（支持一键自动升级）";
            if (ch == UpdateChannel::Trainer) {
                st.statusMessage = L"发现修改器新版本 v" + parsed.version + modeHint;
            } else if (!qqSummaryNote.empty()) {
                st.statusMessage = qqSummaryNote + L"，请点击前往下载";
            } else if (!zhDetected) {
                st.statusMessage = L"可一键安装汉化包 v" + parsed.version + modeHint;
            } else {
                st.statusMessage = L"发现汉化包新版本 v" + parsed.version + modeHint;
            }
        }
        st.statusSeq++;
    }

    void RunApplyTrainer() {
        ChannelUpdateStatus snapSt;
        {
            SrwSharedLock guard(lock);
            snapSt = snapshot.trainer;
        }

        if (snapSt.mode == UpdateMode::ExternalLink) {
            if (!IsHttpOrHttpsUrl(snapSt.externalUrl)) {
                SetChannelError(UpdateChannel::Trainer, L"外链下载地址无效（仅支持 http/https）");
                return;
            }
            const HINSTANCE res = ShellExecuteW(
                nullptr, L"open", snapSt.externalUrl.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            if (reinterpret_cast<INT_PTR>(res) <= 32) {
                SetChannelError(UpdateChannel::Trainer, L"无法打开浏览器下载链接");
                return;
            }
            SrwExclusiveLock guard(lock);
            auto& st = snapshot.trainer;
            st.lastSuccess = true;
            st.statusMessage = L"已在默认浏览器打开下载页面，请下载后替换当前程序";
            st.statusSeq++;
            return;
        }

        if (snapSt.files.empty()) {
            SetChannelError(UpdateChannel::Trainer, L"更新清单中未包含修改器下载文件信息");
            return;
        }

        const UpdateFileInfo& fi = snapSt.files.front();
        if (!IsHttpOrHttpsUrl(fi.url)) {
            SetChannelError(UpdateChannel::Trainer, L"修改器下载地址无效");
            return;
        }
        if (!IsValidSha256Hex(fi.sha256)) {
            SetChannelError(UpdateChannel::Trainer, L"更新清单缺少有效的 SHA-256 校验值，已拒绝自动替换");
            return;
        }

        const std::wstring currentExe = GetCurrentExePath();
        if (currentExe.empty()) {
            SetChannelError(UpdateChannel::Trainer, L"无法获取当前程序路径");
            return;
        }
        const std::wstring newExePath = currentExe + L".new";

        {
            SrwExclusiveLock guard(lock);
            auto& st = snapshot.trainer;
            st.phase = UpdatePhase::Downloading;
            st.progressPercent = 0;
            st.downloadedBytes = 0;
            st.totalBytes = fi.sizeBytes;
            st.statusMessage = L"正在下载修改器 v" + snapSt.remoteVersion + L"...";
            st.statusSeq++;
        }

        std::wstring err;
        uint64_t bytesDownloaded = 0;
        const bool dlOk = HttpDownloadToFile(
            fi.url, newExePath, fi.sizeBytes, cancelRequested, trainerHttpSlot,
            [this](uint64_t done, uint64_t total) {
                SrwExclusiveLock guard(lock);
                auto& st = snapshot.trainer;
                st.downloadedBytes = done;
                st.totalBytes = total;
                if (total > 0) {
                    st.progressPercent = static_cast<int32_t>(std::min<uint64_t>(99, (done * 100) / total));
                }
            },
            bytesDownloaded,
            err);
        if (!dlOk) {
            DeleteFileW(newExePath.c_str());
            SetChannelError(UpdateChannel::Trainer, L"下载失败：" + err);
            return;
        }

        {
            SrwExclusiveLock guard(lock);
            auto& st = snapshot.trainer;
            st.phase = UpdatePhase::Verifying;
            st.progressPercent = 99;
            st.statusMessage = L"正在校验 SHA-256 完整性...";
            st.statusSeq++;
        }

        std::wstring actualHash;
        if (!ComputeFileSha256(newExePath, actualHash, err)) {
            DeleteFileW(newExePath.c_str());
            SetChannelError(UpdateChannel::Trainer, err);
            return;
        }
        if (actualHash != fi.sha256) {
            DeleteFileW(newExePath.c_str());
            SetChannelError(UpdateChannel::Trainer, L"SHA-256 校验失败（文件可能损坏或被篡改），已取消升级");
            return;
        }
        if (!VerifyPeExecutableFile(newExePath, err)) {
            DeleteFileW(newExePath.c_str());
            SetChannelError(UpdateChannel::Trainer, err);
            return;
        }

        {
            SrwExclusiveLock guard(lock);
            auto& st = snapshot.trainer;
            st.phase = UpdatePhase::Installing;
            st.progressPercent = 100;
            st.statusMessage = L"校验通过，正在准备自动替换并重启...";
            st.statusSeq++;
        }

        if (!LaunchSelfReplaceHelper(currentExe, newExePath, err)) {
            DeleteFileW(newExePath.c_str());
            SetChannelError(UpdateChannel::Trainer, err);
            return;
        }

        SrwExclusiveLock guard(lock);
        snapshot.shouldExitForSelfUpdate = true;
        auto& st = snapshot.trainer;
        st.phase = UpdatePhase::RestartRequired;
        st.lastSuccess = true;
        st.progressPercent = 100;
        st.statusMessage = L"新版本已就绪，正在退出并自动启动 v" + snapSt.remoteVersion + L"...";
        st.statusSeq++;
    }

    void RunApplyZhPatch() {
        RefreshLocalStateInternal();

        ChannelUpdateStatus snapSt;
        std::wstring gameDir;
        bool running = false;
        {
            SrwSharedLock guard(lock);
            snapSt = snapshot.zhPatch;
            gameDir = snapshot.detectedGameDir;
            running = snapshot.gameRunning;
        }

        if (snapSt.mode == UpdateMode::ExternalLink) {
            if (!IsHttpOrHttpsUrl(snapSt.externalUrl)) {
                SetChannelError(UpdateChannel::ZhPatch, L"外链下载地址无效（仅支持 http/https）");
                return;
            }
            const HINSTANCE res = ShellExecuteW(
                nullptr, L"open", snapSt.externalUrl.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            if (reinterpret_cast<INT_PTR>(res) <= 32) {
                SetChannelError(UpdateChannel::ZhPatch, L"无法打开浏览器下载链接");
                return;
            }
            SrwExclusiveLock guard(lock);
            auto& st = snapshot.zhPatch;
            st.lastSuccess = true;
            st.statusMessage = L"已在默认浏览器打开汉化包下载页面，请关闭游戏后解压覆盖至游戏根目录";
            st.statusSeq++;
            return;
        }

        if (gameDir.empty() || !IsValidGameDirectory(gameDir)) {
            SetChannelError(
                UpdateChannel::ZhPatch,
                L"未自动检测到《恶意不息》游戏目录，请在 updater_config.json 的 gameDirOverride 中手动指定游戏根目录");
            return;
        }

        if (snapSt.files.empty()) {
            SetChannelError(UpdateChannel::ZhPatch, L"更新清单中未包含汉化包文件列表");
            return;
        }

        for (const auto& fi : snapSt.files) {
            if (!IsSafeFileBaseName(fi.name)) {
                SetChannelError(UpdateChannel::ZhPatch, L"更新清单包含不安全的文件名：" + fi.name);
                return;
            }
            if (!IsHttpOrHttpsUrl(fi.url)) {
                SetChannelError(UpdateChannel::ZhPatch, L"汉化包文件下载地址无效：" + fi.name);
                return;
            }
            if (!IsValidSha256Hex(fi.sha256)) {
                SetChannelError(UpdateChannel::ZhPatch, L"文件缺少有效的 SHA-256 校验值：" + fi.name);
                return;
            }
        }

        // Compare local SHA-256 against manifest so unchanged files (especially version.dll) are skipped!
        std::vector<UpdateFileInfo> changedFiles;
        bool needsDllUpdate = false;
        for (const auto& fi : snapSt.files) {
            std::wstring localHash, hashErr;
            const std::wstring targetPath = JoinPath(gameDir, fi.name);
            if (FileExists(targetPath) &&
                ComputeFileSha256(targetPath, localHash, hashErr) &&
                localHash == fi.sha256) {
                continue; // Already identical byte-for-byte
            }
            if (_wcsicmp(fi.name.c_str(), kZhDllFileName) == 0) {
                needsDllUpdate = true;
            }
            changedFiles.push_back(fi);
        }

        if (changedFiles.empty()) {
            SaveLocalZhMeta(gameDir, snapSt.remoteVersion, snapSt.files);
            SrwExclusiveLock guard(lock);
            auto& st = snapshot.zhPatch;
            st.phase = UpdatePhase::Installed;
            st.zhPatchDetected = true;
            st.localVersion = snapSt.remoteVersion;
            st.updateAvailable = false;
            st.progressPercent = 100;
            st.lastSuccess = true;
            st.statusMessage = L"本地汉化文件已是最新版本 (v" + snapSt.remoteVersion + L")，无需重复更新";
            st.statusSeq++;
            return;
        }

        const bool gameIsRunning = running || UpdateManager::IsGameProcessRunning();
        std::vector<UpdateFileInfo> filesToApply;
        bool deferredDllBecauseRunning = false;

        if (!gameIsRunning) {
            filesToApply = changedFiles;
        } else if (!needsDllUpdate) {
            // Zero-restart live JSON hot-update: version.dll is unchanged, safe to hot-swap JSON & F9!
            filesToApply = changedFiles;
        } else {
            // Game is running AND version.dll needs updating: hot-apply any non-DLL files (JSON) now,
            // then ask user to close the game to finish replacing version.dll.
            for (const auto& fi : changedFiles) {
                if (_wcsicmp(fi.name.c_str(), kZhDllFileName) != 0) {
                    filesToApply.push_back(fi);
                }
            }
            if (filesToApply.empty()) {
                SetChannelError(
                    UpdateChannel::ZhPatch,
                    L"检测到游戏正在运行（NoRestForTheWicked.exe），version.dll 正被占用无法替换，请先关闭游戏再点击升级！");
                return;
            }
            deferredDllBecauseRunning = true;
        }

        uint64_t totalExpected = 0;
        for (const auto& fi : filesToApply) {
            totalExpected += fi.sizeBytes;
        }

        // Prefer same-volume staging directory inside gameDir so MoveFileExW is an atomic NTFS rename;
        // fall back to %TEMP% only if gameDir rejects staging folder creation.
        std::wstring stageDir = JoinPath(
            gameDir, L".nrfw_zh_stage_" + std::to_wstring(GetCurrentProcessId()));
        if (!EnsureDirectoryExists(stageDir)) {
            stageDir = JoinPath(
                GetTempDir(), L"nrfw_zh_stage_" + std::to_wstring(GetCurrentProcessId()));
            EnsureDirectoryExists(stageDir);
        }

        auto cleanupStage = [&]() {
            for (const auto& fi : filesToApply) {
                DeleteFileW(JoinPath(stageDir, fi.name + L".part").c_str());
            }
            RemoveDirectoryW(stageDir.c_str());
        };

        // 1. Download files to staging directory
        uint64_t cumulativeDone = 0;
        for (size_t i = 0; i < filesToApply.size(); ++i) {
            const auto& fi = filesToApply[i];
            {
                SrwExclusiveLock guard(lock);
                auto& st = snapshot.zhPatch;
                st.phase = UpdatePhase::Downloading;
                st.totalBytes = totalExpected;
                st.statusMessage = L"正在下载汉化文件 (" + std::to_wstring(i + 1) + L"/" +
                                   std::to_wstring(filesToApply.size()) + L")：" + fi.name;
                st.statusSeq++;
            }

            const std::wstring partPath = JoinPath(stageDir, fi.name + L".part");
            std::wstring err;
            uint64_t fileDownloaded = 0;
            const bool ok = HttpDownloadToFile(
                fi.url, partPath, fi.sizeBytes, cancelRequested, zhPatchHttpSlot,
                [this, cumulativeDone, totalExpected, i, count = filesToApply.size()](uint64_t done, uint64_t fileTotal) {
                    SrwExclusiveLock guard(lock);
                    auto& st = snapshot.zhPatch;
                    st.downloadedBytes = cumulativeDone + done;
                    if (totalExpected > 0) {
                        st.progressPercent = static_cast<int32_t>(
                            std::min<uint64_t>(90, ((cumulativeDone + done) * 90) / totalExpected));
                    } else if (fileTotal > 0) {
                        const uint64_t basePct = (i * 90) / count;
                        const uint64_t slicePct = (done * (90 / count)) / fileTotal;
                        st.progressPercent = static_cast<int32_t>(std::min<uint64_t>(90, basePct + slicePct));
                    }
                },
                fileDownloaded,
                err);
            if (!ok) {
                cleanupStage();
                SetChannelError(UpdateChannel::ZhPatch, L"下载 " + fi.name + L" 失败：" + err);
                return;
            }
            cumulativeDone += fileDownloaded;
        }

        // 2. Verify SHA-256 (and PE header/version for version.dll) BEFORE touching any live game file
        {
            SrwExclusiveLock guard(lock);
            auto& st = snapshot.zhPatch;
            st.phase = UpdatePhase::Verifying;
            st.progressPercent = 92;
            st.statusMessage = L"正在校验汉化文件 SHA-256...";
            st.statusSeq++;
        }

        std::wstring downloadedDllPeVer;
        bool applyingDllNow = false;
        for (const auto& fi : filesToApply) {
            const std::wstring partPath = JoinPath(stageDir, fi.name + L".part");
            std::wstring actualHash, err;
            if (!ComputeFileSha256(partPath, actualHash, err)) {
                cleanupStage();
                SetChannelError(UpdateChannel::ZhPatch, err);
                return;
            }
            if (actualHash != fi.sha256) {
                cleanupStage();
                SetChannelError(UpdateChannel::ZhPatch,
                                L"文件 " + fi.name + L" SHA-256 校验失败，已安全中止（未修改游戏目录）");
                return;
            }
            if (_wcsicmp(fi.name.c_str(), kZhDllFileName) == 0) {
                applyingDllNow = true;
                if (!VerifyPeExecutableFile(partPath, err)) {
                    cleanupStage();
                    SetChannelError(UpdateChannel::ZhPatch, L"下载的 version.dll 非有效 PE 文件：" + err);
                    return;
                }
                downloadedDllPeVer = ReadPeFileVersion(partPath);
            }
        }

        // 3. Re-check running game right before atomic replacement ONLY if replacing version.dll
        if (applyingDllNow && UpdateManager::IsGameProcessRunning()) {
            cleanupStage();
            SetChannelError(
                UpdateChannel::ZhPatch,
                L"检测到游戏刚刚启动（NoRestForTheWicked.exe），已中止替换 version.dll，请关闭游戏后重试！");
            return;
        }

        {
            SrwExclusiveLock guard(lock);
            auto& st = snapshot.zhPatch;
            st.phase = UpdatePhase::Installing;
            st.progressPercent = 96;
            st.statusMessage = L"正在备份旧文件(.bak)并原子替换汉化文件...";
            st.statusSeq++;
        }

        // 4. Backup existing files to .bak and atomically replace, with rollback on failure
        struct SwapRecord {
            std::wstring target;
            std::wstring backup;
            bool hadOriginal = false;
            bool swapped = false;
        };
        std::vector<SwapRecord> records;
        records.reserve(filesToApply.size());

        bool swapFailed = false;
        std::wstring swapErr;

        for (const auto& fi : filesToApply) {
            SwapRecord rec;
            rec.target = JoinPath(gameDir, fi.name);
            rec.backup = rec.target + L".bak";
            rec.hadOriginal = FileExists(rec.target);

            if (rec.hadOriginal) {
                if (!CopyFileW(rec.target.c_str(), rec.backup.c_str(), FALSE)) {
                    swapFailed = true;
                    swapErr = L"无法备份旧文件 " + fi.name + L"（请检查目录写入权限或关闭杀毒软件拦截）";
                    break;
                }
            }

            const std::wstring partPath = JoinPath(stageDir, fi.name + L".part");
            if (!MoveFileExW(partPath.c_str(), rec.target.c_str(),
                             MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)) {
                swapFailed = true;
                swapErr = L"无法替换 " + fi.name + L"（文件可能被游戏占用或权限不足，错误码 " +
                          std::to_wstring(GetLastError()) + L"）";
                records.push_back(std::move(rec));
                break;
            }
            rec.swapped = true;
            records.push_back(std::move(rec));
        }

        if (swapFailed) {
            // Roll back any swapped or partially-overwritten files from .bak
            for (const auto& rec : records) {
                if (rec.hadOriginal && FileExists(rec.backup)) {
                    CopyFileW(rec.backup.c_str(), rec.target.c_str(), FALSE);
                } else if (rec.swapped && !rec.hadOriginal) {
                    DeleteFileW(rec.target.c_str());
                }
            }
            cleanupStage();
            SetChannelError(UpdateChannel::ZhPatch, swapErr);
            return;
        }

        cleanupStage();

        // 5. If game is running, trigger F9 hot-reload immediately so new JSON takes effect live!
        std::wstring hotReloadNote;
        if (UpdateManager::IsGameProcessRunning()) {
            UpdateManager::SendF9HotReloadToGame(&hotReloadNote, gameDir);
        }

        if (deferredDllBecauseRunning) {
            SrwExclusiveLock guard(lock);
            auto& st = snapshot.zhPatch;
            st.phase = UpdatePhase::UpdateAvailable;
            st.zhPatchDetected = true;
            st.updateAvailable = true;
            st.progressPercent = 100;
            st.lastSuccess = true;
            st.statusMessage = L"词库 JSON 已在线热更新并发送 F9 实时生效！但 version.dll 正被游戏占用，请关闭游戏后再次点击升级完成 DLL 替换";
            st.statusSeq++;
            return;
        }

        const std::wstring installedVer = !downloadedDllPeVer.empty() ? downloadedDllPeVer : snapSt.remoteVersion;
        SaveLocalZhMeta(gameDir, installedVer, snapSt.files);

        SrwExclusiveLock guard(lock);
        auto& st = snapshot.zhPatch;
        st.phase = UpdatePhase::Installed;
        st.zhPatchDetected = true;
        st.localVersion = installedVer;
        st.updateAvailable = false;
        st.progressPercent = 100;
        st.lastSuccess = true;
        if (!hotReloadNote.empty()) {
            st.statusMessage = L"汉化词库已在线热更新至 v" + installedVer + L"！" + hotReloadNote;
        } else if (!downloadedDllPeVer.empty()) {
            st.statusMessage = L"汉化包已成功升级至 v" + installedVer +
                               L"（PE 版本校验通过，旧文件已备份为 .bak）";
        } else {
            st.statusMessage = L"汉化包已成功升级至 v" + installedVer + L"（旧文件已备份为 .bak）";
        }
        st.statusSeq++;
    }

    static DWORD WINAPI WorkerThreadProc(LPVOID param) {
        std::unique_ptr<ThreadTask> task(static_cast<ThreadTask*>(param));
        Impl* self = task->self;
        const UpdateChannel ch = task->channel;
        if (task->isApply) {
            if (ch == UpdateChannel::Trainer) {
                self->RunApplyTrainer();
            } else {
                self->RunApplyZhPatch();
            }
        } else {
            self->RunCheck(ch);
        }
        self->BusyFlag(ch).store(false, std::memory_order_release);
        return 0;
    }

    bool LaunchChannelTask(UpdateChannel ch, bool isApply) {
        bool expected = false;
        if (!BusyFlag(ch).compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
            return false;
        }

        HANDLE& hRef = ThreadHandleRef(ch);
        if (hRef != nullptr) {
            CloseHandle(hRef);
            hRef = nullptr;
        }

        // Transition phase synchronously before spawning thread so callers see in-flight state immediately
        {
            SrwExclusiveLock guard(lock);
            auto& st = ChannelRefLocked(ch);
            if (!isApply) {
                st.phase = UpdatePhase::Checking;
                st.progressPercent = 0;
                st.downloadedBytes = 0;
                st.totalBytes = 0;
                st.lastSuccess = true;
                st.statusMessage = (ch == UpdateChannel::Trainer)
                                       ? L"正在探测修改器新版本..."
                                       : L"正在探测汉化包新版本...";
                st.statusSeq++;
            } else if (st.mode != UpdateMode::ExternalLink) {
                st.phase = UpdatePhase::Downloading;
                st.progressPercent = 0;
                st.downloadedBytes = 0;
                st.lastSuccess = true;
                st.statusMessage = (ch == UpdateChannel::Trainer)
                                       ? L"正在准备下载修改器更新..."
                                       : L"正在准备下载汉化包更新...";
                st.statusSeq++;
            }
        }

        auto* task = new ThreadTask{this, ch, isApply};
        HANDLE h = CreateThread(nullptr, 0, &Impl::WorkerThreadProc, task, 0, nullptr);
        if (!h) {
            delete task;
            BusyFlag(ch).store(false, std::memory_order_release);
            SetChannelError(ch, L"启动后台更新线程失败");
            return false;
        }
        hRef = h;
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
    {
        SrwExclusiveLock guard(impl_->lock);
        impl_->cancelRequested.store(false, std::memory_order_release);
        impl_->trainerHttpSlot.Reset();
        impl_->zhPatchHttpSlot.Reset();
        impl_->snapshot = {};
        impl_->snapshot.trainer.channel = UpdateChannel::Trainer;
        impl_->snapshot.trainer.localVersion = kTrainerVersion;
        impl_->snapshot.trainer.statusMessage = L"点击“探测修改器升级”检查最新版本";
        impl_->snapshot.zhPatch.channel = UpdateChannel::ZhPatch;
        impl_->snapshot.zhPatch.statusMessage = L"点击“探测汉化包升级”检查最新版本";
        impl_->LoadConfigLocked();
    }
    impl_->RefreshLocalStateInternal();
    return true;
}

void UpdateManager::Shutdown() {
    if (!impl_) {
        return;
    }
    impl_->cancelRequested.store(true, std::memory_order_release);
    // Immediately abort any blocking WinHTTP calls so worker threads unwind in milliseconds
    impl_->trainerHttpSlot.Abort();
    impl_->zhPatchHttpSlot.Abort();

    HANDLE handles[2] = {};
    DWORD count = 0;
    if (impl_->trainerThread != nullptr) {
        handles[count++] = impl_->trainerThread;
    }
    if (impl_->zhPatchThread != nullptr) {
        handles[count++] = impl_->zhPatchThread;
    }
    if (count > 0) {
        WaitForMultipleObjects(count, handles, TRUE, 5000);
    }
    if (impl_->trainerThread != nullptr) {
        CloseHandle(impl_->trainerThread);
        impl_->trainerThread = nullptr;
    }
    if (impl_->zhPatchThread != nullptr) {
        CloseHandle(impl_->zhPatchThread);
        impl_->zhPatchThread = nullptr;
    }
}

UpdaterSnapshot UpdateManager::GetSnapshot() const {
    SrwSharedLock guard(impl_->lock);
    return impl_->snapshot;
}

void UpdateManager::RefreshLocalState() {
    impl_->RefreshLocalStateInternal();
}

bool UpdateManager::SetWorkerBaseUrl(const std::wstring& url) {
    std::wstring cleaned = StripTrailingSlashes(TrimWide(url));
    // Auto-prepend https:// if user entered a bare custom domain (e.g. "update.mydomain.com")
    if (!cleaned.empty() && !IsHttpOrHttpsUrl(cleaned) &&
        cleaned.find(L"://") == std::wstring::npos &&
        cleaned.find(L'.') != std::wstring::npos) {
        cleaned = L"https://" + cleaned;
    }
    SrwExclusiveLock guard(impl_->lock);
    impl_->snapshot.config.workerBaseUrl = std::move(cleaned);
    return impl_->SaveConfigLocked();
}

bool UpdateManager::SetGameDirOverride(const std::wstring& gameDir) {
    bool saved = false;
    {
        SrwExclusiveLock guard(impl_->lock);
        impl_->snapshot.config.gameDirOverride = StripTrailingSlashes(TrimWide(gameDir));
        saved = impl_->SaveConfigLocked();
    }
    impl_->RefreshLocalStateInternal();
    return saved;
}

bool UpdateManager::ReloadConfig() {
    {
        SrwExclusiveLock guard(impl_->lock);
        impl_->LoadConfigLocked();
    }
    impl_->RefreshLocalStateInternal();
    return true;
}

std::wstring UpdateManager::GetConfigFilePath() const {
    SrwSharedLock guard(impl_->lock);
    return impl_->configFilePath;
}

bool UpdateManager::CheckForUpdateAsync(UpdateChannel channel) {
    return impl_->LaunchChannelTask(channel, false);
}

bool UpdateManager::CheckAllAsync() {
    const bool a = CheckForUpdateAsync(UpdateChannel::Trainer);
    const bool b = CheckForUpdateAsync(UpdateChannel::ZhPatch);
    return a || b;
}

bool UpdateManager::ApplyUpdateAsync(UpdateChannel channel) {
    return impl_->LaunchChannelTask(channel, true);
}

bool UpdateManager::OpenExternalDownloadLink(UpdateChannel channel) {
    std::wstring url;
    {
        SrwSharedLock guard(impl_->lock);
        url = impl_->ChannelRefLocked(channel).externalUrl;
    }
    if (!IsHttpOrHttpsUrl(url)) {
        impl_->SetChannelError(channel, L"当前没有可用的外链下载地址");
        return false;
    }
    const HINSTANCE res = ShellExecuteW(
        nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(res) <= 32) {
        impl_->SetChannelError(channel, L"打开默认浏览器失败");
        return false;
    }
    SrwExclusiveLock guard(impl_->lock);
    auto& st = impl_->ChannelRefLocked(channel);
    st.lastSuccess = true;
    st.statusMessage = L"已在默认浏览器打开外链下载页";
    st.statusSeq++;
    return true;
}

bool UpdateManager::TriggerZhPatchHotReload(std::wstring* outMessage) {
    std::wstring gameDir;
    {
        SrwSharedLock guard(impl_->lock);
        gameDir = impl_->snapshot.detectedGameDir;
    }
    if (gameDir.empty()) {
        impl_->RefreshLocalStateInternal();
        SrwSharedLock guard(impl_->lock);
        gameDir = impl_->snapshot.detectedGameDir;
    }

    std::wstring msg;
    const bool ok = SendF9HotReloadToGame(&msg, gameDir);
    if (outMessage) {
        *outMessage = msg;
    }
    SrwExclusiveLock guard(impl_->lock);
    auto& st = impl_->snapshot.zhPatch;
    st.lastSuccess = ok;
    st.statusMessage = msg;
    st.statusSeq++;
    return ok;
}

bool UpdateManager::SendF9HotReloadToGame(std::wstring* outMessage, const std::wstring& gameDirHint) {
    auto setMsg = [&](const std::wstring& m) {
        if (outMessage) {
            *outMessage = m;
        }
    };

    DWORD gamePid = 0;
    std::wstring procGameDir;
    if (!FindRunningGameProcess(gamePid, procGameDir) || gamePid == 0) {
        setMsg(L"游戏未运行（未检测到 NoRestForTheWicked.exe），请先启动游戏后再热重载");
        return false;
    }

    std::wstring gameDir = !gameDirHint.empty() && IsValidGameDirectory(gameDirHint)
                               ? gameDirHint
                               : (!procGameDir.empty() ? procGameDir : DetectGameDirectory());
    if (gameDir.empty() || !FileExists(JoinPath(gameDir, kZhDllFileName))) {
        setMsg(L"未检测到游戏目录下的 version.dll 汉化补丁");
        return false;
    }

    HWND gameHwnd = FindGameWindowForPid(gamePid);
    if (!gameHwnd) {
        setMsg(L"已检测到游戏进程，但尚未找到游戏主窗口（可能仍在启动中），请稍后再试");
        return false;
    }

    const std::wstring logPath = JoinPath(gameDir, kZhLogFileName);
    const uint64_t logSizeBefore = GetFileSizeBytes(logPath);

    // Bit 30 = 0 (first key press, non-repeat); scan code 0x43 = F9.
    // Posts directly to UnityWndClass without stealing focus from the trainer!
    constexpr LPARAM kF9DownLParam = 0x00430001;
    constexpr LPARAM kF9UpLParam   = static_cast<LPARAM>(0xC0430001u);
    if (!PostMessageW(gameHwnd, WM_KEYDOWN, VK_F9, kF9DownLParam)) {
        setMsg(L"向游戏窗口发送 F9 热重载指令失败（若游戏以管理员权限运行，请以管理员身份运行修改器）");
        return false;
    }
    Sleep(20);
    PostMessageW(gameHwnd, WM_KEYUP, VK_F9, kF9UpLParam);

    // Wait briefly (~300ms) for nrfw_zh's background reload thread + refresh to append to nrfw_zh_patch.log
    bool confirmedInLog = false;
    for (int attempt = 0; attempt < 7; ++attempt) {
        Sleep(50);
        std::string tail;
        if (ReadFileTailUtf8(logPath, logSizeBefore, tail) && !tail.empty()) {
            if (tail.find("[Hotkey F9]") != std::string::npos ||
                tail.find("[Refresh]") != std::string::npos ||
                tail.find("runtime_patch_delta.json") != std::string::npos ||
                tail.find("Loaded") != std::string::npos) {
                confirmedInLog = true;
                break;
            }
        }
    }

    if (confirmedInLog) {
        setMsg(L"已向游戏发送 F9 热重载指令并确认汉化刷新完成");
    } else {
        setMsg(L"已向游戏窗口发送 F9 热重载指令（请切回游戏查看汉化刷新效果）");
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
