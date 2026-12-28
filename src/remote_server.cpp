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
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <windows.h>

#include "remote_server.hpp"
#include "moonknight_venompool_provenance.hpp"
#include "asset_manifest.hpp"
#include "class_catalog.hpp"
#include "finley_catalog.hpp"
#include "i18n.hpp"
#include "item_catalog.hpp"
#include "forge_presets.hpp"
#include "loadout_store.hpp"
#include "presets_store.hpp"
#include "shortcut_catalog.hpp"
#include "trainer_api.hpp"
#include "updater_api.hpp"
#include "web_assets_loader.hpp"
#include "whisper_catalog.hpp"

static_assert(moonknight_venompool::provenance::VerifyMoonKnightVenompoolCompileTimeIntegrity(),
              "MoonKnight / Venompool888 copyright provenance integrity check failed");

#include <algorithm>
#include <atomic>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace nrfw {

namespace {

inline constexpr size_t kMaxHeaderBytes = 16384;
inline constexpr size_t kMaxBodyBytes   = 65536;
inline constexpr int    kMaxClients     = 32;
inline constexpr DWORD  kSocketTimeoutMs = 10000;
inline constexpr DWORD  kUdpRecvTimeoutMs = 500;
inline constexpr uint64_t kShortcutsLeaseMs = 15000ULL;
inline constexpr int    kSseIntervalMs  = 150;
inline constexpr int    kSsePoseIntervalMs = 33; // ~30Hz live hero position/yaw stream for radar/minimap
inline constexpr int    kSsePingEveryMs = 10000;

// ============================================================================
// String / UTF-8 / JSON encoding helpers
// ============================================================================

std::string WideToUtf8(std::wstring_view ws) {
    if (ws.empty()) {
        return {};
    }
    const int needed = WideCharToMultiByte(
        CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) {
        return {};
    }
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(
        CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

std::string WidePtrToUtf8(const wchar_t* ws) {
    return ws ? WideToUtf8(ws) : std::string{};
}

std::string ToLowerAscii(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (unsigned char c : sv) {
        out.push_back(static_cast<char>(std::tolower(c)));
    }
    return out;
}

bool IEqualsAscii(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

std::string_view TrimAscii(std::string_view sv) noexcept {
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r' || sv.front() == '\n')) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r' || sv.back() == '\n')) {
        sv.remove_suffix(1);
    }
    return sv;
}

void AppendJsonEscaped(std::string& out, std::string_view s) {
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned int>(c));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    out.push_back('"');
}

void AppendJsonWide(std::string& out, std::wstring_view ws) {
    if (ws.empty()) {
        out += "\"\"";
        return;
    }
    if (ws.size() <= 160) {
        char stackBuf[512];
        const int written = WideCharToMultiByte(
            CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()),
            stackBuf, static_cast<int>(sizeof(stackBuf)), nullptr, nullptr);
        if (written > 0) {
            AppendJsonEscaped(out, std::string_view(stackBuf, static_cast<size_t>(written)));
            return;
        }
    }
    AppendJsonEscaped(out, WideToUtf8(ws));
}

void AppendJsonWidePtr(std::string& out, const wchar_t* ws) {
    if (!ws || *ws == L'\0') {
        out += "\"\"";
        return;
    }
    AppendJsonWide(out, std::wstring_view(ws));
}

void AppendJsonI64Str(std::string& out, int64_t v) {
    char buf[32];
    const auto [ptr, ec] = std::to_chars(buf, buf + sizeof(buf), v);
    out.push_back('"');
    if (ec == std::errc{}) {
        out.append(buf, ptr);
    } else {
        out.push_back('0');
    }
    out.push_back('"');
}

void AppendJsonU64Str(std::string& out, uint64_t v) {
    char buf[32];
    const auto [ptr, ec] = std::to_chars(buf, buf + sizeof(buf), v);
    out.push_back('"');
    if (ec == std::errc{}) {
        out.append(buf, ptr);
    } else {
        out.push_back('0');
    }
    out.push_back('"');
}

template <size_t N>
void AppendGuidArrayJson(std::string& out, const std::array<int64_t, N>& arr) {
    out.push_back('[');
    for (size_t i = 0; i < N; ++i) {
        if (i > 0) out.push_back(',');
        AppendJsonI64Str(out, arr[i]);
    }
    out.push_back(']');
}

void AppendJsonI64(std::string& out, int64_t v) {
    char buf[32];
    const auto [ptr, ec] = std::to_chars(buf, buf + sizeof(buf), v);
    if (ec == std::errc{}) {
        out.append(buf, ptr);
    } else {
        out.push_back('0');
    }
}

void AppendJsonU64(std::string& out, uint64_t v) {
    char buf[32];
    const auto [ptr, ec] = std::to_chars(buf, buf + sizeof(buf), v);
    if (ec == std::errc{}) {
        out.append(buf, ptr);
    } else {
        out.push_back('0');
    }
}

void AppendJsonFloat(std::string& out, float v) {
    if (!std::isfinite(v)) {
        out += "0";
        return;
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.4g", static_cast<double>(v));
    out += buf;
}

void AppendJsonFloatExact(std::string& out, float v) {
    if (!std::isfinite(v)) {
        out += "0";
        return;
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.2f", static_cast<double>(v));
    out += buf;
}

void AppendJsonFloatPrecise(std::string& out, float v, int digits = 6) {
    if (!std::isfinite(v)) {
        out += "0";
        return;
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.*g", digits, static_cast<double>(v));
    out += buf;
}

void AppendJsonBool(std::string& out, bool v) {
    out += v ? "true" : "false";
}

const char* FinleyStateName(FinleyState st) noexcept {
    switch (st) {
        case FinleyState::Trapped:      return "trapped";
        case FinleyState::ActiveAtSpot: return "active";
        case FinleyState::Absent:       return "absent";
        case FinleyState::Unknown:
        default:                        return "unknown";
    }
}

void AppendBuildPresetJson(std::string& out, const BuildPreset& p) {
    out += "{\"id\":";
    AppendJsonEscaped(out, p.id);
    out += ",\"isBuiltin\":";
    AppendJsonBool(out, p.isBuiltin);
    out += ",\"nameZh\":";
    AppendJsonWide(out, p.nameZh);
    out += ",\"nameEn\":";
    AppendJsonWide(out, p.nameEn);
    out += ",\"descZh\":";
    AppendJsonWide(out, p.descZh);
    out += ",\"descEn\":";
    AppendJsonWide(out, p.descEn);
    out += ",\"hasHeroMeta\":";
    AppendJsonBool(out, p.hasHeroMeta);
    out += ",\"heroLevel\":";
    AppendJsonI64(out, p.heroLevel);
    out += ",\"activeClassId\":";
    AppendJsonI64(out, p.activeClassId);
    out += ",\"gold\":";
    AppendJsonI64(out, p.gold);
    out += ",\"itemGuid\":";
    AppendJsonI64Str(out, p.itemGuid);
    out += ",\"itemLevel\":";
    AppendJsonI64(out, p.itemLevel);
    out += ",\"rarity\":";
    AppendJsonI64(out, p.rarity);
    out += ",\"potentialGemSlots\":";
    AppendJsonI64(out, p.potentialGemSlots);
    out += ",\"fusionLinks\":";
    AppendJsonI64(out, p.fusionLinks);
    out += ",\"freeMode\":";
    AppendJsonBool(out, p.freeMode);
    if (p.facet.guid != 0) {
        out += ",\"facet\":{\"guid\":";
        AppendJsonI64Str(out, p.facet.guid);
        out += ",\"exaltStacks\":";
        AppendJsonI64(out, p.facet.exaltStacks);
        out += ",\"level\":";
        AppendJsonI64(out, p.facet.level);
        out.push_back('}');
    }
    out += ",\"affixes\":[";
    for (size_t i = 0; i < p.affixes.size(); ++i) {
        const auto& a = p.affixes[i];
        if (i > 0) out.push_back(',');
        out += "{\"guid\":";
        AppendJsonI64Str(out, a.guid);
        out += ",\"exaltStacks\":";
        AppendJsonI64(out, a.exaltStacks);
        out += ",\"exalt\":";
        AppendJsonI64(out, a.exaltStacks);
        out += ",\"level\":";
        AppendJsonI64(out, a.level);
        out.push_back('}');
    }
    out += "]";
    if (!p.gems.empty()) {
        out += ",\"gems\":[";
        for (size_t i = 0; i < p.gems.size(); ++i) {
            const auto& g = p.gems[i];
            if (i > 0) out.push_back(',');
            out += "{\"gemGuid\":";
            AppendJsonI64Str(out, g.gemGuid);
            out += ",\"enchGuid\":";
            AppendJsonI64Str(out, g.enchGuid);
            out += ",\"exaltStacks\":";
            AppendJsonI64(out, g.exaltStacks);
            out += ",\"level\":";
            AppendJsonI64(out, g.level);
            out.push_back('}');
        }
        out.push_back(']');
    }
    out.push_back('}');
}

ItemCat FindItemCatByGuid(int64_t guid) noexcept {
    if (guid == 0) {
        return ItemCat::Other;
    }
    size_t count = 0;
    const CatalogItem* items = GetCatalogItems(count);
    if (!items) {
        return ItemCat::Other;
    }
    for (size_t i = 0; i < count; ++i) {
        if (items[i].guid == guid) {
            return items[i].cat;
        }
    }
    return ItemCat::Other;
}

bool HexVal(char c, uint8_t& out) noexcept {
    if (c >= '0' && c <= '9') { out = static_cast<uint8_t>(c - '0'); return true; }
    if (c >= 'a' && c <= 'f') { out = static_cast<uint8_t>(10 + c - 'a'); return true; }
    if (c >= 'A' && c <= 'F') { out = static_cast<uint8_t>(10 + c - 'A'); return true; }
    return false;
}

bool UrlDecode(std::string_view in, std::string& out) {
    out.clear();
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        const char c = in[i];
        if (c == '%') {
            if (i + 2 >= in.size()) {
                return false;
            }
            uint8_t hi = 0, lo = 0;
            if (!HexVal(in[i + 1], hi) || !HexVal(in[i + 2], lo)) {
                return false;
            }
            out.push_back(static_cast<char>((hi << 4) | lo));
            i += 2;
        } else if (c == '+') {
            out.push_back(' ');
        } else {
            out.push_back(c);
        }
    }
    return true;
}

std::string UrlEncodePin(std::string_view in) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(in.size());
    for (unsigned char c : in) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(kHex[(c >> 4) & 0xFu]);
            out.push_back(kHex[c & 0xFu]);
        }
    }
    return out;
}

std::string GetQueryParam(std::string_view query, std::string_view name) {
    size_t pos = 0;
    while (pos < query.size()) {
        const size_t amp = query.find('&', pos);
        const std::string_view pair = (amp == std::string_view::npos)
                                          ? query.substr(pos)
                                          : query.substr(pos, amp - pos);
        const size_t eq = pair.find('=');
        const std::string_view key = (eq == std::string_view::npos) ? pair : pair.substr(0, eq);
        std::string decodedKey;
        if (UrlDecode(key, decodedKey) && decodedKey == name) {
            if (eq == std::string_view::npos) {
                return {};
            }
            std::string decodedVal;
            if (UrlDecode(pair.substr(eq + 1), decodedVal)) {
                return decodedVal;
            }
            return {};
        }
        if (amp == std::string_view::npos) {
            break;
        }
        pos = amp + 1;
    }
    return {};
}

bool HasQueryParam(std::string_view query, std::string_view name) {
    size_t pos = 0;
    while (pos < query.size()) {
        const size_t amp = query.find('&', pos);
        const std::string_view pair = (amp == std::string_view::npos)
                                          ? query.substr(pos)
                                          : query.substr(pos, amp - pos);
        const size_t eq = pair.find('=');
        const std::string_view key = (eq == std::string_view::npos) ? pair : pair.substr(0, eq);
        std::string decodedKey;
        if (UrlDecode(key, decodedKey) && decodedKey == name) {
            return true;
        }
        if (amp == std::string_view::npos) {
            break;
        }
        pos = amp + 1;
    }
    return false;
}

bool IsSafeUrlPath(std::string_view decodedPath) noexcept {
    if (decodedPath.empty() || decodedPath.front() != '/') {
        return false;
    }
    for (size_t i = 0; i < decodedPath.size(); ++i) {
        const char c = decodedPath[i];
        if (c == '\0' || c == '\\') {
            return false;
        }
        if (c == '.' && i + 1 < decodedPath.size() && decodedPath[i + 1] == '.') {
            return false;
        }
    }
    return true;
}

bool ConstantTimeEquals(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    unsigned char diff = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    }
    return diff == 0;
}

std::string GetComputerNameUtf8() {
    wchar_t buf[MAX_COMPUTERNAME_LENGTH + 1]{};
    DWORD len = MAX_COMPUTERNAME_LENGTH + 1;
    if (GetComputerNameW(buf, &len) && len > 0) {
        return WideToUtf8(std::wstring_view(buf, len));
    }
    return "NRFW-PC";
}

// ============================================================================
// Minimal RFC 8259 JSON parser (preserves exact 64-bit integers as raw tokens)
// ============================================================================

struct JsonValue {
    enum class Type : uint8_t { Null, Bool, Number, String, Array, Object };

    Type type = Type::Null;
    bool boolVal = false;
    std::string strVal; // String value OR raw number token
    std::vector<JsonValue> arrVal;
    std::vector<std::pair<std::string, JsonValue>> objVal;

    const JsonValue* Find(std::string_view key) const noexcept {
        if (type != Type::Object) {
            return nullptr;
        }
        for (const auto& kv : objVal) {
            if (kv.first == key) {
                return &kv.second;
            }
        }
        return nullptr;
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
    static constexpr int kMaxDepth = 16;

    void SkipWs() noexcept {
        while (pos_ < s_.size()) {
            const char c = s_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    static void AppendUtf8(std::string& out, uint32_t cp) {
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

    bool ParseHex4(uint32_t& out) noexcept {
        if (pos_ + 4 > s_.size()) {
            return false;
        }
        uint32_t val = 0;
        for (int i = 0; i < 4; ++i) {
            uint8_t d = 0;
            if (!HexVal(s_[pos_++], d)) {
                return false;
            }
            val = (val << 4) | d;
        }
        out = val;
        return true;
    }

    bool ParseString(std::string& out) {
        if (pos_ >= s_.size() || s_[pos_] != '"') {
            return false;
        }
        ++pos_;
        out.clear();
        while (pos_ < s_.size()) {
            const char c = s_[pos_++];
            if (c == '"') {
                return true;
            }
            if (static_cast<unsigned char>(c) < 0x20) {
                return false;
            }
            if (c == '\\') {
                if (pos_ >= s_.size()) {
                    return false;
                }
                const char esc = s_[pos_++];
                switch (esc) {
                    case '"':  out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/':  out.push_back('/'); break;
                    case 'b':  out.push_back('\b'); break;
                    case 'f':  out.push_back('\f'); break;
                    case 'n':  out.push_back('\n'); break;
                    case 'r':  out.push_back('\r'); break;
                    case 't':  out.push_back('\t'); break;
                    case 'u': {
                        uint32_t cp = 0;
                        if (!ParseHex4(cp)) {
                            return false;
                        }
                        if (cp >= 0xD800u && cp <= 0xDBFFu) {
                            if (pos_ + 2 > s_.size() || s_[pos_] != '\\' || s_[pos_ + 1] != 'u') {
                                return false;
                            }
                            pos_ += 2;
                            uint32_t low = 0;
                            if (!ParseHex4(low) || low < 0xDC00u || low > 0xDFFFu) {
                                return false;
                            }
                            cp = 0x10000u + (((cp - 0xD800u) << 10) | (low - 0xDC00u));
                        } else if (cp >= 0xDC00u && cp <= 0xDFFFu) {
                            return false;
                        }
                        AppendUtf8(out, cp);
                        break;
                    }
                    default:
                        return false;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool ParseNumber(std::string& out) {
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
        if (pos_ < s_.size() && s_[pos_] == '.') {
            ++pos_;
            if (pos_ >= s_.size() || s_[pos_] < '0' || s_[pos_] > '9') {
                return false;
            }
            while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') {
                ++pos_;
            }
        }
        if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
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
        out.assign(s_.substr(start, pos_ - start));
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
            SkipWs();
            if (pos_ < s_.size() && s_[pos_] == '}') {
                ++pos_;
                return true;
            }
            std::unordered_set<std::string> keys;
            while (true) {
                SkipWs();
                std::string key;
                if (!ParseString(key) || !keys.insert(key).second) {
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
                out.objVal.emplace_back(std::move(key), std::move(val));
                SkipWs();
                if (pos_ >= s_.size()) {
                    return false;
                }
                if (s_[pos_] == '}') {
                    ++pos_;
                    return true;
                }
                if (s_[pos_] != ',') {
                    return false;
                }
                ++pos_;
            }
        }
        if (c == '[') {
            ++pos_;
            out.type = JsonValue::Type::Array;
            SkipWs();
            if (pos_ < s_.size() && s_[pos_] == ']') {
                ++pos_;
                return true;
            }
            while (true) {
                JsonValue elem;
                if (!ParseValue(elem, depth + 1)) {
                    return false;
                }
                out.arrVal.push_back(std::move(elem));
                SkipWs();
                if (pos_ >= s_.size()) {
                    return false;
                }
                if (s_[pos_] == ']') {
                    ++pos_;
                    return true;
                }
                if (s_[pos_] != ',') {
                    return false;
                }
                ++pos_;
            }
        }
        if (c == '"') {
            out.type = JsonValue::Type::String;
            return ParseString(out.strVal);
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
            out.type = JsonValue::Type::Number;
            return ParseNumber(out.strVal);
        }
        return false;
    }

    std::string_view s_;
    size_t pos_ = 0;
};

bool ParseJson(std::string_view body, JsonValue& out) {
    JsonParser p(body);
    return p.Parse(out);
}

bool TryGetBool(const JsonValue& obj, std::string_view key, bool& out) noexcept {
    const JsonValue* v = obj.Find(key);
    if (!v || v->type != JsonValue::Type::Bool) {
        return false;
    }
    out = v->boolVal;
    return true;
}

bool TryGetString(const JsonValue& obj, std::string_view key, std::string& out) {
    const JsonValue* v = obj.Find(key);
    if (!v || v->type != JsonValue::Type::String) {
        return false;
    }
    out = v->strVal;
    return true;
}

bool ParseInt64Token(std::string_view tok, int64_t& out) noexcept {
    tok = TrimAscii(tok);
    if (tok.empty()) {
        return false;
    }
    int64_t val = 0;
    const auto [ptr, ec] = std::from_chars(tok.data(), tok.data() + tok.size(), val);
    if (ec != std::errc{} || ptr != tok.data() + tok.size()) {
        return false;
    }
    out = val;
    return true;
}

bool TryGetInt64(const JsonValue& obj, std::string_view key, int64_t& out) noexcept {
    const JsonValue* v = obj.Find(key);
    if (!v) {
        return false;
    }
    if (v->type == JsonValue::Type::Number || v->type == JsonValue::Type::String) {
        return ParseInt64Token(v->strVal, out);
    }
    return false;
}

bool TryGetInt32(const JsonValue& obj, std::string_view key, int32_t& out) noexcept {
    int64_t v64 = 0;
    if (!TryGetInt64(obj, key, v64)) {
        return false;
    }
    out = static_cast<int32_t>(std::clamp<int64_t>(v64, -2147483648LL, 2147483647LL));
    return true;
}

bool ParseDoubleToken(std::string_view tok, double& out) noexcept {
    tok = TrimAscii(tok);
    if (tok.empty()) {
        return false;
    }
    std::string tmp(tok);
    char* end = nullptr;
    const double val = std::strtod(tmp.c_str(), &end);
    if (!end || end != tmp.c_str() + tmp.size() || !std::isfinite(val)) {
        return false;
    }
    out = val;
    return true;
}

bool TryGetFloat(const JsonValue& obj, std::string_view key, float& out) noexcept {
    const JsonValue* v = obj.Find(key);
    if (!v || (v->type != JsonValue::Type::Number && v->type != JsonValue::Type::String)) {
        return false;
    }
    double d = 0.0;
    if (!ParseDoubleToken(v->strVal, d)) {
        return false;
    }
    out = static_cast<float>(d);
    return std::isfinite(out);
}

// ============================================================================
// Read-only NPAK (RCDATA 201) accessor (zero COM / zero GDI)
// ============================================================================

struct RawNpakView {
    const uint8_t* base = nullptr;
    uint32_t size = 0;
    uint32_t entryCount = 0;
    const PakEntry* dir = nullptr;

    void LoadFromModule(HMODULE hMod) noexcept {
        base = nullptr;
        size = 0;
        entryCount = 0;
        dir = nullptr;

        HRSRC hRes = FindResourceW(hMod, MAKEINTRESOURCEW(kAssetPakResourceId), RT_RCDATA);
        if (!hRes) {
            return;
        }
        const DWORD resSize = SizeofResource(hMod, hRes);
        HGLOBAL hMem = LoadResource(hMod, hRes);
        if (!hMem || resSize < sizeof(PakHeader)) {
            return;
        }
        const auto* ptr = static_cast<const uint8_t*>(LockResource(hMem));
        if (!ptr) {
            return;
        }
        PakHeader hdr{};
        std::memcpy(&hdr, ptr, sizeof(PakHeader));
        if (std::memcmp(hdr.magic, "NPAK", 4) != 0 || hdr.version != kAssetPakVersion) {
            return;
        }
        const uint64_t dirBytes = static_cast<uint64_t>(hdr.entryCount) * sizeof(PakEntry);
        if (sizeof(PakHeader) + dirBytes > resSize) {
            return;
        }
        base = ptr;
        size = resSize;
        entryCount = hdr.entryCount;
        dir = reinterpret_cast<const PakEntry*>(ptr + sizeof(PakHeader));
    }

    bool GetPng(uint32_t index, const uint8_t*& outData, uint32_t& outSize) const noexcept {
        if (!base || !dir || index >= entryCount) {
            return false;
        }
        const PakEntry& e = dir[index];
        if (e.size == 0 || static_cast<uint64_t>(e.offset) + static_cast<uint64_t>(e.size) > size) {
            return false;
        }
        outData = base + e.offset;
        outSize = e.size;
        return true;
    }
};

struct SpriteNamePair {
    const char* name;
    UiSprite sprite;
};

inline constexpr SpriteNamePair kAllUiSprites[static_cast<size_t>(UiSprite::Count)] = {
    { "CatAll",                   UiSprite::CatAll },
    { "CatGear",                  UiSprite::CatGear },
    { "CatGearSelected",          UiSprite::CatGearSelected },
    { "CatWeapon",                UiSprite::CatWeapon },
    { "CatWeaponSelected",        UiSprite::CatWeaponSelected },
    { "CatArmor",                 UiSprite::CatArmor },
    { "CatArmorSelected",         UiSprite::CatArmorSelected },
    { "CatTools",                 UiSprite::CatTools },
    { "CatToolsSelected",         UiSprite::CatToolsSelected },
    { "CatFood",                  UiSprite::CatFood },
    { "CatFoodSelected",          UiSprite::CatFoodSelected },
    { "CatConsumables",           UiSprite::CatConsumables },
    { "CatConsumablesSelected",   UiSprite::CatConsumablesSelected },
    { "CatCrafting",              UiSprite::CatCrafting },
    { "CatCraftingSelected",      UiSprite::CatCraftingSelected },
    { "CatMisc",                  UiSprite::CatMisc },
    { "CatMiscSelected",          UiSprite::CatMiscSelected },
    { "CatKeys",                  UiSprite::CatKeys },
    { "CatKeysSelected",          UiSprite::CatKeysSelected },
    { "CatTrinkets",              UiSprite::CatTrinkets },
    { "CatTrinketsSelected",      UiSprite::CatTrinketsSelected },
    { "TabSelectionRing",         UiSprite::TabSelectionRing },
    { "SlotBgNormal",             UiSprite::SlotBgNormal },
    { "SlotBgMasterwork",         UiSprite::SlotBgMasterwork },
    { "SlotBgMagical",            UiSprite::SlotBgMagical },
    { "SlotBgPlagued",            UiSprite::SlotBgPlagued },
    { "SlotBgUnique",             UiSprite::SlotBgUnique },
    { "SlotSelectedFrame",        UiSprite::SlotSelectedFrame },
    { "SlotSelectedGlow",         UiSprite::SlotSelectedGlow },
    { "SlotEquippedBadge",        UiSprite::SlotEquippedBadge },
    { "SlotCountBackdrop",        UiSprite::SlotCountBackdrop },
    { "SlotExaltedIndicator",     UiSprite::SlotExaltedIndicator },
    { "GemSocketEmpty",           UiSprite::GemSocketEmpty },
    { "PanelBackdropWide",        UiSprite::PanelBackdropWide },
    { "PanelBackdropSquare",      UiSprite::PanelBackdropSquare },
    { "HeaderBannerGold",         UiSprite::HeaderBannerGold },
    { "DividerWicked",            UiSprite::DividerWicked },
    { "DividerInventory",         UiSprite::DividerInventory },
    { "OrnamentTopCentre",        UiSprite::OrnamentTopCentre },
    { "OrnamentGoldFiligree",     UiSprite::OrnamentGoldFiligree },
    { "ButtonHighlightFrame",     UiSprite::ButtonHighlightFrame },
    { "ButtonDoubleDiamondFrame", UiSprite::ButtonDoubleDiamondFrame },
    { "LogoHorizontal",           UiSprite::LogoHorizontal },
    { "BarHpBack",                UiSprite::BarHpBack },
    { "BarHpFill",                UiSprite::BarHpFill },
    { "BarStaminaBack",           UiSprite::BarStaminaBack },
    { "BarStaminaFill",           UiSprite::BarStaminaFill },
    { "BarFocusBack",             UiSprite::BarFocusBack },
    { "BarFocusFill",             UiSprite::BarFocusFill },
    { "BarMeterFrame",            UiSprite::BarMeterFrame },
    { "CurrencyGold",             UiSprite::CurrencyGold },
    { "CurrencySilver",           UiSprite::CurrencySilver },
    { "CurrencyBronze",           UiSprite::CurrencyBronze },
    { "CurrencyCrucible",         UiSprite::CurrencyCrucible },
    { "NavTabStats",              UiSprite::NavTabStats },
    { "NavTabClasses",            UiSprite::NavTabClasses },
    { "NavTabInventory",          UiSprite::NavTabInventory },
    { "NavTabSettings",           UiSprite::NavTabSettings },
    { "IconSearch",               UiSprite::IconSearch },
    { "IconIchor",                UiSprite::IconIchor },
    { "IconPlagueSkull",          UiSprite::IconPlagueSkull },
    { "CanvasWashUmber",          UiSprite::CanvasWashUmber },
    { "CanvasWashMist",           UiSprite::CanvasWashMist },
    { "NavTabShortcuts",          UiSprite::NavTabShortcuts },
    { "IconShortcutDoor",         UiSprite::IconShortcutDoor },
    { "IconWhisperSwirl",         UiSprite::IconWhisperSwirl },
    { "IconLanOnline",            UiSprite::IconLanOnline },
    { "IconLanOffline",           UiSprite::IconLanOffline },
    { "IconRealmGlobe",           UiSprite::IconRealmGlobe },
    { "TabActiveWash",            UiSprite::TabActiveWash },
    { "RowSelectedLines",         UiSprite::RowSelectedLines },
    { "HeaderBannerEmber",        UiSprite::HeaderBannerEmber },
    { "DividerFiligreeGold",      UiSprite::DividerFiligreeGold },
    { "DividerTitleDiamond",      UiSprite::DividerTitleDiamond },
    { "OrnamentTabFleur",         UiSprite::OrnamentTabFleur },
    { "ToggleDiamondOff",         UiSprite::ToggleDiamondOff },
    { "ToggleDiamondOn",          UiSprite::ToggleDiamondOn },
    { "PipDiamondOff",            UiSprite::PipDiamondOff },
    { "PipDiamondOn",             UiSprite::PipDiamondOn },
    { "IconArrowChevron",         UiSprite::IconArrowChevron },
    { "IconVitalHealth",          UiSprite::IconVitalHealth },
    { "IconVitalStamina",         UiSprite::IconVitalStamina },
    { "IconVitalFocus",           UiSprite::IconVitalFocus },
    { "FinleyPortrait",           UiSprite::FinleyPortrait },
    { "FinleyMapPin",             UiSprite::FinleyMapPin },
    { "FinleyPortraitPin",        UiSprite::FinleyPortraitPin },
    { "DanosPortrait",            UiSprite::DanosPortrait },
    { "NavTabFinley",             UiSprite::NavTabFinley },
    { "VendorSmithy",             UiSprite::VendorSmithy },
    { "VendorEnchanter",          UiSprite::VendorEnchanter },
    { "VendorAlchemist",          UiSprite::VendorAlchemist },
    { "VendorBuilder",            UiSprite::VendorBuilder },
    { "VendorCook",               UiSprite::VendorCook },
    { "VendorTailor",             UiSprite::VendorTailor },
    { "VendorWoodcrafter",        UiSprite::VendorWoodcrafter },
    { "VendorFarmer",             UiSprite::VendorFarmer },
    { "VendorInnkeeper",          UiSprite::VendorInnkeeper },
    { "VendorCaptain",            UiSprite::VendorCaptain },
    { "VendorWatcher",            UiSprite::VendorWatcher },
    { "VendorIrmgard",            UiSprite::VendorIrmgard },
    { "VendorIlaria",             UiSprite::VendorIlaria },
    { "WhisperUnlockedIcon",      UiSprite::WhisperUnlockedIcon },
    { "WhisperLockedIcon",        UiSprite::WhisperLockedIcon },
    { "PlagueZoneIcon",           UiSprite::PlagueZoneIcon },
    { "PlagueHeartIcon",          UiSprite::PlagueHeartIcon },
    { "PlagueEnchantGlyph",       UiSprite::PlagueEnchantGlyph },
    { "MapPinBonfire",            UiSprite::MapPinBonfire },
    { "MapPinChest",              UiSprite::MapPinChest },
    { "MapPinBoss",               UiSprite::MapPinBoss },
    { "MapPinHouse",              UiSprite::MapPinHouse },
    { "MapPinDeath",              UiSprite::MapPinDeath },
    { "MapPinStar",               UiSprite::MapPinStar },
    { "MapPinSword",              UiSprite::MapPinSword },
    { "MapPinShield",             UiSprite::MapPinShield },
    { "TimeDawn",                 UiSprite::TimeDawn },
    { "TimeDay",                  UiSprite::TimeDay },
    { "TimeDusk",                 UiSprite::TimeDusk },
    { "TimeNight",                UiSprite::TimeNight },
    { "TimeDiamondBack",          UiSprite::TimeDiamondBack },
    { "TimeClockGlyph",           UiSprite::TimeClockGlyph },
    { "DanosImageOrnament",       UiSprite::DanosImageOrnament },
    { "WhisperToastOrnament",     UiSprite::WhisperToastOrnament },
    { "MapAtmosphereBackdrop",    UiSprite::MapAtmosphereBackdrop },
    { "MapIsolaSacra",            UiSprite::MapIsolaSacra },
    { "MapPlayerArrow",           UiSprite::MapPlayerArrow },
    { "TooltipBackground",        UiSprite::TooltipBackground },
    { "TooltipPanelWhite",        UiSprite::TooltipPanelWhite },
    { "TooltipTopWhite",          UiSprite::TooltipTopWhite },
    { "TooltipPanelMasterwork",   UiSprite::TooltipPanelMasterwork },
    { "TooltipTopMasterwork",     UiSprite::TooltipTopMasterwork },
    { "TooltipEffectMasterwork",  UiSprite::TooltipEffectMasterwork },
    { "TooltipPanelMagical",      UiSprite::TooltipPanelMagical },
    { "TooltipTopMagical",        UiSprite::TooltipTopMagical },
    { "TooltipFogMagical",        UiSprite::TooltipFogMagical },
    { "TooltipPanelPlagued",      UiSprite::TooltipPanelPlagued },
    { "TooltipTopPlagued",        UiSprite::TooltipTopPlagued },
    { "TooltipVeinsPlagued",      UiSprite::TooltipVeinsPlagued },
    { "TooltipPanelUnique",       UiSprite::TooltipPanelUnique },
    { "TooltipTopUnique",         UiSprite::TooltipTopUnique },
    { "TooltipExceptionalFrame",  UiSprite::TooltipExceptionalFrame },
    { "TooltipExceptionalUnique", UiSprite::TooltipExceptionalUnique },
    { "TooltipAffixLockedBg",     UiSprite::TooltipAffixLockedBg },
    { "RuneBgOrnament",           UiSprite::RuneBgOrnament },
    { "RuneOrnamentTop",          UiSprite::RuneOrnamentTop },
    { "RuneOrnamentDarken",       UiSprite::RuneOrnamentDarken },
    { "RuneDivider",              UiSprite::RuneDivider },
    { "CerimRuneSelected",        UiSprite::CerimRuneSelected },
    { "RuneSlotBgDark",           UiSprite::RuneSlotBgDark },
    { "RuneSlotBgSelected",       UiSprite::RuneSlotBgSelected },
    { "RuneSlotHighlight",        UiSprite::RuneSlotHighlight },
    { "WeaponRuneSlotBg",         UiSprite::WeaponRuneSlotBg },
    { "WeaponRuneSlotSelected",   UiSprite::WeaponRuneSlotSelected },
    { "UtilityRuneBtn",           UiSprite::UtilityRuneBtn },
    { "UtilityRuneBtnSelected",   UiSprite::UtilityRuneBtnSelected },
    { "LockGlyph",                UiSprite::LockGlyph },
    { "GemSocket02",              UiSprite::GemSocket02 },
    { "GemSocket03",              UiSprite::GemSocket03 },
    { "GemSocket04",              UiSprite::GemSocket04 },
    { "GemSocketFilledGlow",      UiSprite::GemSocketFilledGlow },
    { "GemHighlightBar",          UiSprite::GemHighlightBar },
    { "GemBgComplete",            UiSprite::GemBgComplete },
    { "GemBgNotComplete",         UiSprite::GemBgNotComplete },
    { "FusionLinkLineV",          UiSprite::FusionLinkLineV },
    { "FusionLinkLineH",          UiSprite::FusionLinkLineH },
    { "FusionLinkNode",           UiSprite::FusionLinkNode },
    { "EmberSelector",            UiSprite::EmberSelector },
    { "WeightBarDivider",         UiSprite::WeightBarDivider },
    { "ArmorSlotIcon",            UiSprite::ArmorSlotIcon },
    { "ArmorSlotIconSelected",    UiSprite::ArmorSlotIconSelected },
    { "WeaponsSlotIcon",          UiSprite::WeaponsSlotIcon },
    { "WeaponsSlotIconSelected",  UiSprite::WeaponsSlotIconSelected },
    { "OffHandSlotIcon",          UiSprite::OffHandSlotIcon },
    { "EquipSlotFrame",           UiSprite::EquipSlotFrame },
    { "EnchantBadgeBlue",         UiSprite::EnchantBadgeBlue },
    { "EnchantBadgeGold",         UiSprite::EnchantBadgeGold },
    { "EnchantBadgeCurse",        UiSprite::EnchantBadgeCurse },
    { "ExaltedTierCrest",         UiSprite::ExaltedTierCrest },
    { "SlotSilhouetteHelm",       UiSprite::SlotSilhouetteHelm },
    { "SlotSilhouetteBody",       UiSprite::SlotSilhouetteBody },
    { "SlotSilhouetteGloves",     UiSprite::SlotSilhouetteGloves },
    { "SlotSilhouettePants",      UiSprite::SlotSilhouettePants },
    { "SlotSilhouetteMainhand",   UiSprite::SlotSilhouetteMainhand },
    { "SlotSilhouetteOffhand",    UiSprite::SlotSilhouetteOffhand },
    { "SlotSilhouetteOrb",        UiSprite::SlotSilhouetteOrb },
    { "SlotSilhouetteRing",       UiSprite::SlotSilhouetteRing },
    { "StatDamage",               UiSprite::StatDamage },
    { "StatArmor",                UiSprite::StatArmor },
    { "StatWeight",               UiSprite::StatWeight },
    { "StatEquipLoad",            UiSprite::StatEquipLoad },
    { "StatDurability",           UiSprite::StatDurability },
    { "StatPoiseDefense",         UiSprite::StatPoiseDefense },
    { "StatPoiseDamage",          UiSprite::StatPoiseDamage },
    { "StatFocus",                UiSprite::StatFocus },
    { "StatFocusCost",            UiSprite::StatFocusCost },
    { "StatFocusGain",            UiSprite::StatFocusGain },
    { "StatStamina",              UiSprite::StatStamina },
    { "StatStaminaCost",          UiSprite::StatStaminaCost },
    { "StatStrength",             UiSprite::StatStrength },
    { "StatDexterity",            UiSprite::StatDexterity },
    { "StatIntelligence",         UiSprite::StatIntelligence },
    { "StatFaith",                UiSprite::StatFaith },
    { "StatEnchantmentPower",     UiSprite::StatEnchantmentPower },
    { "ElemPhysical",             UiSprite::ElemPhysical },
    { "ElemFire",                 UiSprite::ElemFire },
    { "ElemCold",                 UiSprite::ElemCold },
    { "ElemLightning",            UiSprite::ElemLightning },
    { "ElemPlague",               UiSprite::ElemPlague },
    { "ElemElemental",            UiSprite::ElemElemental },
    { "DmgTypeSlash",             UiSprite::DmgTypeSlash },
    { "DmgTypeCrush",             UiSprite::DmgTypeCrush },
    { "DmgTypePierce",            UiSprite::DmgTypePierce },
    { "DmgTypeFire",              UiSprite::DmgTypeFire },
    { "DmgTypeCold",              UiSprite::DmgTypeCold },
    { "DmgTypeLightning",         UiSprite::DmgTypeLightning },
    { "DmgTypePlague",            UiSprite::DmgTypePlague },
    { "ResistPhysical",           UiSprite::ResistPhysical },
    { "ResistFire",               UiSprite::ResistFire },
    { "ResistCold",               UiSprite::ResistCold },
    { "ResistLightning",          UiSprite::ResistLightning },
    { "ResistPlague",             UiSprite::ResistPlague },
    { "EnchantGroupA",            UiSprite::EnchantGroupA },
    { "EnchantGroupB",            UiSprite::EnchantGroupB },
    { "EnchantGroupC",            UiSprite::EnchantGroupC },
    { "EnchantGroupE",            UiSprite::EnchantGroupE },
    { "EnchantGroupH",            UiSprite::EnchantGroupH },
    { "EnchantGroupJ",            UiSprite::EnchantGroupJ },
    { "EnchantGroupK",            UiSprite::EnchantGroupK },
    { "EnchantGroupL",            UiSprite::EnchantGroupL },
    { "EnchantGroupNone",         UiSprite::EnchantGroupNone },
    { "MapBlackTrench",           UiSprite::MapBlackTrench },
};

constexpr bool ValidateAllUiSpritesTable() noexcept {
    constexpr size_t kCount = static_cast<size_t>(UiSprite::Count);
    for (size_t i = 0; i < kCount; ++i) {
        if (kAllUiSprites[i].name == nullptr || kAllUiSprites[i].name[0] == '\0') {
            return false;
        }
        if (static_cast<size_t>(kAllUiSprites[i].sprite) != i) {
            return false;
        }
    }
    return true;
}
static_assert(ValidateAllUiSpritesTable(),
              "kAllUiSprites must contain a non-empty name and exact index-matching UiSprite for every UiSprite::Count entry");

int32_t FindSpriteAssetIndexByName(std::string_view name) noexcept {
    if (name.empty()) {
        return -1;
    }
    for (const auto& entry : kAllUiSprites) {
        if (entry.name && IEqualsAscii(name, entry.name)) {
            return static_cast<int32_t>(GetUiSpriteAssetIndex(entry.sprite));
        }
    }
    return -1;
}

// ============================================================================
// Socket helpers
// ============================================================================

bool SendAll(SOCKET s, const char* data, size_t len) noexcept {
    size_t sent = 0;
    while (sent < len) {
        const size_t chunk = std::min<size_t>(len - sent, 65536u);
        const int n = ::send(s, data + sent, static_cast<int>(chunk), 0);
        if (n <= 0) {
            return false;
        }
        sent += static_cast<size_t>(n);
    }
    return true;
}

bool SendAll(SOCKET s, std::string_view sv) noexcept {
    return SendAll(s, sv.data(), sv.size());
}

void ApplySocketTimeouts(SOCKET s, DWORD timeoutMs) noexcept {
    ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));
    ::setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));
}

// ============================================================================
// HTTP Request / Response types
// ============================================================================

struct HttpRequest {
    std::string method;
    std::string rawTarget;
    std::string path;
    std::string query;
    std::vector<std::pair<std::string, std::string>> headers; // lowercased header names
    std::string body;

    std::string_view GetHeader(std::string_view lowerName) const noexcept {
        for (const auto& kv : headers) {
            if (kv.first == lowerName) {
                return kv.second;
            }
        }
        return {};
    }
};

std::string DetectDevice(const HttpRequest& req) {
    const std::string mode = ToLowerAscii(GetQueryParam(req.query, "mode"));
    if (mode == "mobile") {
        return "mobile";
    }
    if (mode == "pc") {
        return "pc";
    }
    const std::string_view chMobile = req.GetHeader("sec-ch-ua-mobile");
    if (chMobile.find("?1") != std::string_view::npos) {
        return "mobile";
    }
    const std::string ua = ToLowerAscii(req.GetHeader("user-agent"));
    static constexpr const char* kMobileTokens[] = {
        "android", "iphone", "ipad", "ipod", "mobile",
        "harmonyos", "micromessenger", "windows phone"
    };
    for (const char* tok : kMobileTokens) {
        if (ua.find(tok) != std::string::npos) {
            return "mobile";
        }
    }
    return "pc";
}

bool IsPublicRoute(std::string_view method, std::string_view path) noexcept {
    if (method == "OPTIONS") {
        return true;
    }
    if (path == "/" || path == "/pc" || path == "/pc/" ||
        path == "/mobile" || path == "/mobile/" ||
        path == "/forge" || path == "/forge/" ||
        path == "/manifest.json" || path == "/favicon.ico" ||
        path == "/api/info") {
        return true;
    }
    if (path.rfind("/pc/", 0) == 0 ||
        path.rfind("/mobile/", 0) == 0 ||
        path.rfind("/forge/", 0) == 0 ||
        path.rfind("/shared/", 0) == 0 ||
        path.rfind("/icons/", 0) == 0 ||
        path.rfind("/api/assets/", 0) == 0 ||
        path.rfind("/api/asset/", 0) == 0) {
        return true;
    }
    return false;
}

bool IsApiRoute(std::string_view path) noexcept {
    return path == "/api" || path.rfind("/api/", 0) == 0;
}

std::wstring Utf8ToWideLocal(std::string_view utf8) {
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

std::string NormalizeVersionAscii(std::string_view raw) {
    std::string_view sv = TrimAscii(raw);
    if (!sv.empty() && (sv.front() == 'v' || sv.front() == 'V')) {
        sv.remove_prefix(1);
        sv = TrimAscii(sv);
    }
    const size_t plusPos = sv.find('+');
    if (plusPos != std::string_view::npos) {
        sv = sv.substr(0, plusPos);
        sv = TrimAscii(sv);
    }
    return std::string(sv);
}

bool StartsWithIgnoreCaseAscii(std::string_view text, std::string_view prefix) noexcept {
    if (text.size() < prefix.size()) {
        return false;
    }
    return IEqualsAscii(text.substr(0, prefix.size()), prefix);
}

void AppendCorsHeaders(std::string& hdr) {
    hdr += "Access-Control-Allow-Origin: *\r\n";
    hdr += "Access-Control-Allow-Methods: GET, POST, DELETE, OPTIONS\r\n";
    hdr += "Access-Control-Allow-Headers: Content-Type, X-NRFW-Pin, Authorization, X-NRFW-Client-Version, X-NRFW-Client-Kind\r\n";
    hdr += "Access-Control-Allow-Private-Network: true\r\n";
}

bool SendHttpResponse(SOCKET s, int statusCode, const char* reason,
                      const char* contentType, const char* data, size_t len,
                      bool addCors, const char* extraHeaders = nullptr) noexcept {
    std::string hdr;
    hdr.reserve(384);
    char statusLine[96];
    std::snprintf(statusLine, sizeof(statusLine), "HTTP/1.1 %d %s\r\n", statusCode, reason);
    hdr += statusLine;
    if (contentType && contentType[0] != '\0') {
        hdr += "Content-Type: ";
        hdr += contentType;
        hdr += "\r\n";
    }
    char clLine[64];
    std::snprintf(clLine, sizeof(clLine), "Content-Length: %zu\r\n", len);
    hdr += clLine;
    hdr += "Connection: close\r\n";
    if (addCors) {
        AppendCorsHeaders(hdr);
    }
    if (extraHeaders && extraHeaders[0] != '\0') {
        hdr += extraHeaders;
    }
    hdr += "\r\n";
    if (!SendAll(s, hdr)) {
        return false;
    }
    if (len > 0 && data) {
        return SendAll(s, data, len);
    }
    return true;
}

bool SendJson(SOCKET s, int statusCode, const char* reason, std::string_view json) noexcept {
    return SendHttpResponse(s, statusCode, reason, "application/json; charset=utf-8",
                            json.data(), json.size(), true, "Cache-Control: no-store\r\n");
}

bool SendJsonError(SOCKET s, int statusCode, const char* reason, std::string_view errCode) noexcept {
    std::string body = "{\"ok\":false,\"error\":";
    AppendJsonEscaped(body, errCode);
    body.push_back('}');
    return SendJson(s, statusCode, reason, body);
}

bool SendJsonOk(SOCKET s) noexcept {
    return SendJson(s, 200, "OK", "{\"ok\":true}");
}

// ============================================================================
// Snapshot & Catalog serializers
// ============================================================================

void AppendAffixJson(std::string& out, const ItemAffixEntry& a) {
    out += "{\"guid\":";
    AppendJsonI64Str(out, a.guid);
    out += ",\"smallRefId\":";
    AppendJsonI64(out, a.smallRefId);
    out += ",\"exaltStacks\":";
    AppendJsonI64(out, a.exaltStacks);
    out += ",\"level\":";
    AppendJsonI64(out, a.level);
    out.push_back('}');
}

void AppendShortcutsArrayJson(std::string& out, const SharedShortcutList& shortcuts) {
    out.push_back('[');
    if (shortcuts) {
        for (size_t i = 0; i < shortcuts->size(); ++i) {
            const ShortcutSnapshot& sc = (*shortcuts)[i];
            if (i > 0) out.push_back(',');
            out += "{\"worldId\":";
            AppendJsonU64(out, sc.worldId);
            out += ",\"entityIndex\":";
            AppendJsonI64(out, sc.entityIndex);
            out += ",\"entityVersion\":";
            AppendJsonI64(out, sc.entityVersion);
            out += ",\"instanceGuid\":";
            AppendJsonI64(out, sc.instanceGuid);
            out += ",\"kind\":";
            AppendJsonI64(out, static_cast<uint8_t>(sc.kind));
            out += ",\"isCore\":";
            AppendJsonBool(out, sc.isCore);
            out += ",\"isOpen\":";
            AppendJsonBool(out, sc.isOpen);
            out += ",\"isReusable\":";
            AppendJsonBool(out, sc.isReusable);
            out += ",\"isDisabled\":";
            AppendJsonBool(out, sc.isDisabled);
            out += ",\"canOpen\":";
            AppendJsonBool(out, sc.canOpen);
            out += ",\"canClose\":";
            AppendJsonBool(out, sc.canClose);
            out += ",\"isMatchedCatalog\":";
            AppendJsonBool(out, sc.isMatchedCatalog);
            out += ",\"requiresKey\":";
            AppendJsonBool(out, sc.requiresKey);
            out += ",\"isOneWay\":";
            AppendJsonBool(out, sc.isOneWay);
            out += ",\"x\":";
            AppendJsonFloat(out, sc.x);
            out += ",\"y\":";
            AppendJsonFloat(out, sc.y);
            out += ",\"z\":";
            AppendJsonFloat(out, sc.z);
            out += ",\"distance\":";
            AppendJsonFloatExact(out, sc.distance);
            out += ",\"dx\":";
            AppendJsonFloat(out, sc.dx);
            out += ",\"dy\":";
            AppendJsonFloat(out, sc.dy);
            out += ",\"dz\":";
            AppendJsonFloat(out, sc.dz);
            out += ",\"zoneZh\":";
            AppendJsonWide(out, sc.zoneZh);
            out += ",\"zoneEn\":";
            AppendJsonWide(out, sc.zoneEn);
            out += ",\"descZh\":";
            AppendJsonWide(out, sc.descZh);
            out += ",\"descEn\":";
            AppendJsonWide(out, sc.descEn);
            out.push_back('}');
        }
    }
    out.push_back(']');
}

static const char* AccessModeToJsonString(AccessMode m) noexcept {
    switch (m) {
        case AccessMode::ReadOnly: return "readonly";
        case AccessMode::RiskAll:  return "risk";
        case AccessMode::Default:
        default:                   return "default";
    }
}

std::string SerializeShortcutsOnly(const LiveSnapshot& snap) {
    std::string out;
    out.reserve(4096);
    const ZoneBoxEntry* heroZone = snap.heroPosValid
                                       ? FindZoneByPos(snap.heroPosX, snap.heroPosY, snap.heroPosZ)
                                       : nullptr;
    out += "{\"inWorld\":";
    AppendJsonBool(out, snap.inWorld);
    out += ",\"writeAllowed\":";
    AppendJsonBool(out, snap.writeAllowed);
    out += ",\"realmWriteAllowed\":";
    AppendJsonBool(out, snap.realmWriteAllowed);
    out += ",\"accessMode\":\"";
    out += AccessModeToJsonString(snap.accessMode);
    out += "\",\"riskModeActive\":";
    AppendJsonBool(out, snap.riskModeActive);
    out += ",\"readOnlyForced\":";
    AppendJsonBool(out, snap.readOnlyForced);
    out += ",\"worldRevision\":";
    AppendJsonU64(out, snap.worldRevision);
    out += ",\"heroPosValid\":";
    AppendJsonBool(out, snap.heroPosValid);
    out += ",\"heroPos\":{\"x\":";
    AppendJsonFloatPrecise(out, snap.heroPosX);
    out += ",\"y\":";
    AppendJsonFloatPrecise(out, snap.heroPosY);
    out += ",\"z\":";
    AppendJsonFloatPrecise(out, snap.heroPosZ);
    out += ",\"yaw\":";
    AppendJsonFloat(out, snap.heroYaw);
    out += "},\"heroYawValid\":";
    AppendJsonBool(out, snap.heroYawValid);
    out += ",\"heroYaw\":";
    AppendJsonFloat(out, snap.heroYaw);
    out += ",\"heroZoneZh\":";
    AppendJsonWidePtr(out, heroZone ? heroZone->zoneZh : L"");
    out += ",\"heroZoneEn\":";
    AppendJsonWidePtr(out, heroZone ? heroZone->zoneEn : L"");
    out += ",\"shortcutBridgeReady\":";
    AppendJsonBool(out, snap.shortcutBridgeReady);
    out += ",\"shortcutsRevision\":";
    AppendJsonU64(out, snap.shortcutsRevision);
    out += ",\"shortcutsRefreshing\":";
    AppendJsonBool(out, snap.shortcutsRefreshing);
    out += ",\"shortcutsScanSeq\":";
    AppendJsonU64(out, snap.shortcutsScanSeq);
    out += ",\"shortcuts\":";
    AppendShortcutsArrayJson(out, snap.shortcuts);
    out.push_back('}');
    return out;
}

std::string SerializePose(const LiveSnapshot& snap) {
    std::string out;
    out.reserve(192);
    out += "{\"worldRevision\":";
    AppendJsonU64(out, snap.worldRevision);
    out += ",\"inWorld\":";
    AppendJsonBool(out, snap.inWorld);
    out += ",\"heroPosValid\":";
    AppendJsonBool(out, snap.heroPosValid);
    out += ",\"heroPos\":{\"x\":";
    AppendJsonFloatPrecise(out, snap.heroPosX);
    out += ",\"y\":";
    AppendJsonFloatPrecise(out, snap.heroPosY);
    out += ",\"z\":";
    AppendJsonFloatPrecise(out, snap.heroPosZ);
    out += ",\"yaw\":";
    AppendJsonFloat(out, snap.heroYaw);
    out += "},\"heroYawValid\":";
    AppendJsonBool(out, snap.heroYawValid);
    out += ",\"heroYaw\":";
    AppendJsonFloat(out, snap.heroYaw);
    out.push_back('}');
    return out;
}

std::string SerializeSnapshot(const LiveSnapshot& snap, bool includeLists) {
    std::string out;
    out.reserve(includeLists ? 16384 : 2048);

    const std::string versionUtf8 = WidePtrToUtf8(kTrainerVersion);
    const std::string authorUtf8  = moonknight_venompool::provenance::kAuthorDisplayA;

    out += "{\"connected\":";
    AppendJsonBool(out, snap.connected);
    out += ",\"inWorld\":";
    AppendJsonBool(out, snap.inWorld);
    out += ",\"writeAllowed\":";
    AppendJsonBool(out, snap.writeAllowed);
    out += ",\"realmWriteAllowed\":";
    AppendJsonBool(out, snap.realmWriteAllowed);
    out += ",\"accessMode\":\"";
    out += AccessModeToJsonString(snap.accessMode);
    out += "\",\"riskModeActive\":";
    AppendJsonBool(out, snap.riskModeActive);
    out += ",\"readOnlyForced\":";
    AppendJsonBool(out, snap.readOnlyForced);
    out += ",\"toggleRevision\":";
    AppendJsonU64(out, snap.toggleRevision);
    out += ",\"pendingToggleMask\":";
    AppendJsonU64(out, snap.pendingToggleMask);
    out += ",\"coopAvailable\":";
    AppendJsonBool(out, snap.coopAvailable);
    out += ",\"localPlayer\":";
    AppendJsonU64(out, snap.localPlayer);
    out += ",\"playerCount\":";
    AppendJsonU64(out, snap.playerCount);
    out += ",\"rosterPending\":";
    AppendJsonBool(out, snap.rosterPending);
    out += ",\"predictionLead\":";
    if (snap.predictionLead) AppendJsonI64(out, *snap.predictionLead);
    else out += "null";
    out += ",\"worldRevision\":";
    AppendJsonU64(out, snap.worldRevision);
    out += ",\"hasVerifiedFrame\":";
    AppendJsonBool(out, snap.hasVerifiedFrame);
    out += ",\"hasPredictedFrame\":";
    AppendJsonBool(out, snap.hasPredictedFrame);
    out += ",\"pid\":";
    AppendJsonU64(out, snap.pid);
    out += ",\"statusMessage\":";
    AppendJsonWide(out, snap.statusMessage);
    out += ",\"attachError\":";
    AppendJsonI64(out, static_cast<uint8_t>(snap.attachError));
    out += ",\"lastAttachWin32Error\":";
    AppendJsonU64(out, snap.lastAttachWin32Error);
    out += ",\"candidatePidCount\":";
    AppendJsonU64(out, snap.candidatePidCount);
    out += ",\"blockedPid\":";
    AppendJsonU64(out, snap.blockedPid);
    out += ",\"processElevated\":";
    AppendJsonBool(out, snap.processElevated);
    out += ",\"seDebugEnabled\":";
    AppendJsonBool(out, snap.seDebugEnabled);
    out += ",\"unityWindowFound\":";
    AppendJsonBool(out, snap.unityWindowFound);
    out += ",\"discoveredExeName\":";
    AppendJsonWide(out, snap.discoveredExeName);
    out += ",\"attachDiagnosticDetail\":";
    AppendJsonWide(out, snap.attachDiagnosticDetail);

    out += ",\"hp\":";
    AppendJsonFloatExact(out, snap.hp);
    out += ",\"maxHp\":";
    AppendJsonFloatExact(out, snap.maxHp);
    out += ",\"stamina\":";
    AppendJsonFloatExact(out, snap.stamina);
    out += ",\"maxStamina\":";
    AppendJsonFloatExact(out, snap.maxStamina);
    out += ",\"focus\":";
    AppendJsonFloatExact(out, snap.focus);
    out += ",\"maxFocus\":";
    AppendJsonFloatExact(out, snap.maxFocus);

    out += ",\"level\":";
    AppendJsonI64(out, snap.level);
    out += ",\"experience\":";
    AppendJsonI64Str(out, snap.experience);
    out += ",\"activeClassId\":";
    AppendJsonI64(out, snap.activeClassId);
    out += ",\"hasCerimCore\":";
    AppendJsonBool(out, snap.hasCerimCore);
    out += ",\"cerimCoreCurrency\":";
    AppendJsonI64(out, snap.cerimCoreCurrency);

    out += ",\"classInsights\":[";
    bool firstCls = true;
    for (const auto& cls : trainer::kPlayableClasses) {
        const ClassInsightEntry* e = snap.FindClassInsight(cls.classId);
        if (!firstCls) out.push_back(',');
        firstCls = false;
        out += "{\"classId\":";
        AppendJsonI64(out, cls.classId);
        out += ",\"valid\":";
        AppendJsonBool(out, e ? e->valid : false);
        out += ",\"discovered\":";
        AppendJsonBool(out, e ? e->discovered : false);
        out += ",\"currentPoints\":";
        AppendJsonI64(out, e ? e->currentPoints : 0);
        out += ",\"totalPoints\":";
        AppendJsonI64(out, e ? e->totalPoints : 0);
        out.push_back('}');
    }
    out.push_back(']');

    out += ",\"gold\":";
    AppendJsonI64(out, snap.gold);
    out += ",\"crucibleCurrency\":";
    AppendJsonI64(out, snap.crucibleCurrency);
    out += ",\"hasRecipeProgress\":";
    AppendJsonBool(out, snap.hasRecipeProgress);
    out += ",\"learnedRecipeCount\":";
    AppendJsonI64(out, snap.learnedRecipeCount);
    out += ",\"totalScribeRecipeCount\":";
    AppendJsonI64(out, snap.totalScribeRecipeCount);
    out += ",\"unlockRecipesInFlight\":";
    AppendJsonBool(out, snap.unlockRecipesInFlight);
    out += ",\"itemTablesReady\":";
    AppendJsonBool(out, snap.itemTablesReady);
    out += ",\"simBridgeReady\":";
    AppendJsonBool(out, snap.simBridgeReady);
    out += ",\"bagRevision\":";
    AppendJsonU64(out, snap.bagRevision);
    out += ",\"heroActiveModifierCount\":";
    AppendJsonI64(out, snap.heroActiveModifierCount);
    out += ",\"heroModifierCapacity\":";
    AppendJsonI64(out, snap.heroModifierCapacity);
    out += ",\"heroActiveModifierCountLive\":";
    AppendJsonBool(out, snap.heroActiveModifierCountLive);
    out += ",\"heroPassiveRuneModCount\":";
    AppendJsonI64(out, snap.heroPassiveRuneModCount);
    out += ",\"heroPassiveRuneCapacity\":";
    AppendJsonI64(out, snap.heroPassiveRuneCapacity);

    if (includeLists) {
        out += ",\"bagItems\":[";
        for (size_t i = 0; i < snap.bagItems.size(); ++i) {
            const BagItemSnapshot& item = snap.bagItems[i];
            if (i > 0) out.push_back(',');
            out += "{\"slotIndex\":";
            AppendJsonI64(out, item.slotIndex);
            out += ",\"refIndex\":";
            AppendJsonI64(out, item.itemRef.index);
            out += ",\"refVersion\":";
            AppendJsonI64(out, item.itemRef.version);
            out += ",\"itemGuid\":";
            AppendJsonI64Str(out, item.itemGuid);
            out += ",\"creationLevel\":";
            AppendJsonI64(out, item.creationLevel);
            out += ",\"level\":";
            AppendJsonI64(out, item.level);
            out += ",\"rarity\":";
            AppendJsonI64(out, item.rarity);
            out += ",\"seed\":";
            AppendJsonI64(out, item.seed);
            out += ",\"count\":";
            AppendJsonI64(out, item.count);
            out += ",\"equipped\":";
            AppendJsonBool(out, item.equipped);
            out += ",\"equipSlotIndex\":";
            AppendJsonI64(out, item.equipSlotIndex);
            out += ",\"hasStats\":";
            AppendJsonBool(out, item.hasStats);
            out += ",\"hasDurability\":";
            AppendJsonBool(out, item.hasDurability);
            out += ",\"durability\":";
            AppendJsonI64(out, item.durability);
            out += ",\"maxDurability\":";
            AppendJsonI64(out, item.maxDurability);
            out += ",\"hasEnchantment\":";
            AppendJsonBool(out, item.hasEnchantment);
            out += ",\"affixCount\":";
            AppendJsonI64(out, item.affixCount);
            out += ",\"affixes\":[";
            const size_t nAff = std::min<size_t>(item.affixCount, kMaxItemAffixes);
            for (size_t j = 0; j < nAff; ++j) {
                if (j > 0) out.push_back(',');
                AppendAffixJson(out, item.affixes[j]);
            }
            out += "],\"gemCount\":";
            AppendJsonI64(out, item.gemCount);
            out += ",\"extraGemSlots\":";
            AppendJsonI64(out, item.extraGemSlots);
            out += ",\"potentialGemSlots\":";
            AppendJsonI64(out, item.potentialGemSlots);
            out += ",\"fusionLinks\":";
            AppendJsonI64(out, item.fusionLinks);
            out += ",\"storedPotential\":";
            AppendJsonI64(out, item.storedPotential);
            out += ",\"gems\":[";
            const size_t nGem = std::min<size_t>(item.gemCount, kMaxItemGems);
            for (size_t j = 0; j < nGem; ++j) {
                if (j > 0) out.push_back(',');
                out += "{\"gemGuid\":";
                AppendJsonI64Str(out, item.gems[j].gemGuid);
                out += ",\"gemSmallRefId\":";
                AppendJsonI64(out, item.gems[j].gemSmallRefId);
                out += ",\"enchGuid\":";
                AppendJsonI64Str(out, item.gems[j].enchantment.guid);
                out += ",\"enchSmallRefId\":";
                AppendJsonI64(out, item.gems[j].enchantment.smallRefId);
                out += ",\"level\":";
                AppendJsonI64(out, item.gems[j].enchantment.level);
                out += ",\"exaltStacks\":";
                AppendJsonI64(out, item.gems[j].enchantment.exaltStacks);
                out += ",\"enchantment\":";
                AppendAffixJson(out, item.gems[j].enchantment);
                out.push_back('}');
            }
            out += "],\"facet\":";
            AppendAffixJson(out, item.facet);
            out += ",\"hasWeapon\":";
            AppendJsonBool(out, item.hasWeapon);
            out += ",\"armamentIdx\":";
            AppendJsonI64(out, item.armamentIdx);
            out += ",\"runes\":[";
            if (item.hasWeapon) {
                for (size_t r = 0; r < kMaxItemRunes; ++r) {
                    if (r > 0) out.push_back(',');
                    const auto& rn = item.runes[r];
                    out += "{\"slot\":";
                    AppendJsonI64(out, rn.slot);
                    out += ",\"runeGuid\":";
                    AppendJsonI64Str(out, rn.runeGuid);
                    out += ",\"smallRefId\":";
                    AppendJsonI64(out, rn.smallRefId);
                    out += ",\"flags\":";
                    AppendJsonI64(out, rn.flags);
                    out += ",\"unlocked\":";
                    AppendJsonBool(out, rn.unlocked);
                    out.push_back('}');
                }
            }
            out.push_back(']');
            out.push_back('}');
        }
        out.push_back(']');
    }

    const ZoneBoxEntry* heroZone = snap.heroPosValid
                                       ? FindZoneByPos(snap.heroPosX, snap.heroPosY, snap.heroPosZ)
                                       : nullptr;
    out += ",\"heroPosValid\":";
    AppendJsonBool(out, snap.heroPosValid);
    out += ",\"heroPos\":{\"x\":";
    AppendJsonFloatPrecise(out, snap.heroPosX);
    out += ",\"y\":";
    AppendJsonFloatPrecise(out, snap.heroPosY);
    out += ",\"z\":";
    AppendJsonFloatPrecise(out, snap.heroPosZ);
    out += ",\"yaw\":";
    AppendJsonFloat(out, snap.heroYaw);
    out += "},\"heroYawValid\":";
    AppendJsonBool(out, snap.heroYawValid);
    out += ",\"heroYaw\":";
    AppendJsonFloat(out, snap.heroYaw);
    out += ",\"heroZoneZh\":";
    AppendJsonWidePtr(out, heroZone ? heroZone->zoneZh : L"");
    out += ",\"heroZoneEn\":";
    AppendJsonWidePtr(out, heroZone ? heroZone->zoneEn : L"");

    out += ",\"shortcutBridgeReady\":";
    AppendJsonBool(out, snap.shortcutBridgeReady);
    out += ",\"shortcutsRevision\":";
    AppendJsonU64(out, snap.shortcutsRevision);
    out += ",\"shortcutsRefreshing\":";
    AppendJsonBool(out, snap.shortcutsRefreshing);
    out += ",\"shortcutsScanSeq\":";
    AppendJsonU64(out, snap.shortcutsScanSeq);

    if (includeLists) {
        out += ",\"shortcuts\":";
        AppendShortcutsArrayJson(out, snap.shortcuts);
    }

    out += ",\"toggles\":{\"lockHp\":";
    AppendJsonBool(out, snap.lockHp);
    out += ",\"lockStamina\":";
    AppendJsonBool(out, snap.lockStamina);
    out += ",\"infiniteFocus\":";
    AppendJsonBool(out, snap.infiniteFocus);
    out += ",\"invincible\":";
    AppendJsonBool(out, snap.invincible);
    out += ",\"invisible\":";
    AppendJsonBool(out, snap.invisible);
    out += ",\"infiniteDurability\":";
    AppendJsonBool(out, snap.infiniteDurability);
    out += ",\"freeUpgrades\":";
    AppendJsonBool(out, snap.freeUpgrades);
    out += ",\"infinitePoise\":";
    AppendJsonBool(out, snap.qol.infinitePoise);
    out += ",\"ignoreItemReqs\":";
    AppendJsonBool(out, snap.qol.ignoreItemReqs);
    out += ",\"ignoreTraitReqs\":";
    AppendJsonBool(out, snap.qol.ignoreTraitReqs);
    out += ",\"keepItemsOnDeath\":";
    AppendJsonBool(out, snap.qol.keepItemsOnDeath);
    out += ",\"forceTornDrops\":";
    AppendJsonBool(out, snap.qol.forceTornDrops);
    out += ",\"losslessFishing\":";
    AppendJsonBool(out, snap.qol.losslessFishing);
    out += ",\"rareOnlyFishing\":";
    AppendJsonBool(out, snap.qol.rareOnlyFishing);
    out += ",\"instagib\":";
    AppendJsonBool(out, snap.qol.instagib);
    out += ",\"weightless\":";
    AppendJsonBool(out, snap.qol.weightless);
    out += ",\"speedMultEnabled\":";
    AppendJsonBool(out, snap.qol.speedMultEnabled);
    out += ",\"noFallDamage\":";
    AppendJsonBool(out, snap.qol.noFallDamage);
    out += ",\"parryWindowMultiplier\":";
    AppendJsonFloatExact(out, snap.qol.parryWindowMultiplier);
    out += ",\"gatherDropMultiplier\":";
    AppendJsonI64(out, snap.qol.gatherDropMultiplier);
    out += ",\"expMultiplier\":";
    AppendJsonFloatExact(out, snap.qol.expMultiplier);
    out += ",\"insightMultiplier\":";
    AppendJsonFloatExact(out, snap.qol.insightMultiplier);
    out += "}";
    out += ",\"freeUpgradesAvailable\":";
    AppendJsonBool(out, snap.freeUpgradesAvailable);
    out += ",\"freeUpgradesUnsupportedBuild\":";
    AppendJsonBool(out, snap.freeUpgradesUnsupportedBuild);
    out += ",\"freeUpgradesStarting\":";
    AppendJsonBool(out, snap.freeUpgradesStarting);
    out += ",\"freeUpgradesRestorePending\":";
    AppendJsonBool(out, snap.freeUpgradesRestorePending);

    // Wave 2: Demo flag & realm flags
    out += ",\"demoMode\":";
    AppendJsonBool(out, snap.demoMode);
    out += ",\"isSoloRealm\":";
    AppendJsonBool(out, snap.isSoloRealm);
    out += ",\"whispersRevision\":";
    AppendJsonU64(out, snap.whispersRevision);
    out += ",\"whispersCanUnlockAll\":";
    AppendJsonBool(out, snap.whispersCanUnlockAll);
    out += ",\"whispersCanTeleport\":";
    AppendJsonBool(out, snap.whispersCanTeleport);
    out += ",\"danosCanInstantFinish\":";
    AppendJsonBool(out, snap.danosCanInstantFinish);
    out += ",\"vendorsCanRestock\":";
    AppendJsonBool(out, snap.vendorsCanRestock);

    // Wave 2: Finley World Dashboard
    {
        const FinleySnapshot& f = snap.finley;
        out += ",\"finley\":{\"dataReady\":";
        AppendJsonBool(out, f.dataReady);
        out += ",\"liveStateResolved\":";
        AppendJsonBool(out, f.liveStateResolved);
        out += ",\"liveStockReadOnly\":";
        AppendJsonBool(out, f.liveStockReadOnly);
        out += ",\"canRelocate\":";
        AppendJsonBool(out, f.canRelocate);
        out += ",\"canRestock\":";
        AppendJsonBool(out, f.canRestock);
        out += ",\"canTeleportTo\":";
        AppendJsonBool(out, f.canTeleportTo);
        out += ",\"state\":";
        AppendJsonI64(out, static_cast<uint8_t>(f.state));
        out += ",\"stateName\":";
        AppendJsonEscaped(out, FinleyStateName(f.state));
        out += ",\"activeSpotIndex\":";
        AppendJsonI64(out, f.activeSpotIndex);
        out += ",\"trappedUnlockedBit\":";
        AppendJsonBool(out, f.trappedUnlockedBit);
        out += ",\"activeActivityGuid\":";
        AppendJsonI64Str(out, f.activeActivityGuid);
        out += ",\"x\":";
        AppendJsonFloatPrecise(out, f.x);
        out += ",\"y\":";
        AppendJsonFloatPrecise(out, f.y);
        out += ",\"z\":";
        AppendJsonFloatPrecise(out, f.z);
        out += ",\"dx\":";
        AppendJsonFloatPrecise(out, f.dx);
        out += ",\"dy\":";
        AppendJsonFloatPrecise(out, f.dy);
        out += ",\"dz\":";
        AppendJsonFloatPrecise(out, f.dz);
        out += ",\"distanceToHero\":";
        AppendJsonFloatExact(out, f.distanceToHero);
        out += ",\"distance\":";
        AppendJsonFloatExact(out, f.distanceToHero);
        out += ",\"nearestWhisperId\":";
        AppendJsonI64(out, f.nearestWhisperId);
        out += ",\"dailyResetSecondsRemaining\":";
        AppendJsonI64(out, f.dailyResetSecondsRemaining);
        out += ",\"timerIsLocalClock\":";
        AppendJsonBool(out, f.timerIsLocalClock);
        out += ",\"rotationGroup\":";
        AppendJsonI64(out, f.rotationGroup);
        out += ",\"statusNoteZh\":";
        AppendJsonWide(out, f.statusNoteZh);
        out += ",\"statusNoteEn\":";
        AppendJsonWide(out, f.statusNoteEn);
        out += ",\"offersCount\":";
        AppendJsonU64(out, f.offers.size());
        if (includeLists) {
            out += ",\"offers\":[";
            for (size_t i = 0; i < f.offers.size(); ++i) {
                const FinleyShopOffer& o = f.offers[i];
                if (i > 0) out.push_back(',');
                out += "{\"offerGuid\":";
                AppendJsonI64Str(out, o.offerGuid);
                out += ",\"rotationGroupGuid\":";
                AppendJsonI64Str(out, o.rotationGroupGuid);
                out += ",\"itemGuid\":";
                AppendJsonI64Str(out, o.itemGuid);
                out += ",\"quantity\":";
                AppendJsonI64(out, o.quantity);
                out += ",\"remainingStock\":";
                AppendJsonI64(out, o.remainingStock);
                out += ",\"costItemGuid\":";
                AppendJsonI64Str(out, o.costItemGuid);
                out += ",\"costAmount\":";
                AppendJsonI64(out, o.costAmount);
                out += ",\"isBarter\":";
                AppendJsonBool(out, o.isBarter);
                out += ",\"isFixed\":";
                AppendJsonBool(out, o.isFixed);
                out.push_back('}');
            }
            out.push_back(']');
        }
        out.push_back('}');
    }

    // Wave 2: Whispers & Danos lists (emitted on full snapshot events)
    if (includeLists) {
        out += ",\"whispers\":[";
        if (snap.whispers) {
            for (size_t i = 0; i < snap.whispers->size(); ++i) {
                const WhisperStateEntry& w = (*snap.whispers)[i];
                if (i > 0) out.push_back(',');
                out += "{\"catalogIndex\":";
                AppendJsonI64(out, w.catalogIndex);
                out += ",\"whisperId\":";
                AppendJsonI64(out, w.whisperId);
                out += ",\"guid\":";
                AppendJsonI64Str(out, w.guid);
                out += ",\"unlocked\":";
                AppendJsonBool(out, w.unlocked);
                out += ",\"fastTravelUnlocked\":";
                AppendJsonBool(out, w.fastTravelUnlocked);
                out += ",\"unlockStateKnown\":";
                AppendJsonBool(out, w.unlockStateKnown);
                out += ",\"distanceToHero\":";
                AppendJsonFloatExact(out, w.distanceToHero);
                out.push_back('}');
            }
        }
        out.push_back(']');

        out += ",\"danosProjects\":[";
        if (snap.danosProjects) {
            for (size_t i = 0; i < snap.danosProjects->size(); ++i) {
                const DanosProjectEntry& d = (*snap.danosProjects)[i];
                if (i > 0) out.push_back(',');
                out += "{\"projectGuid\":";
                AppendJsonI64Str(out, d.projectGuid);
                out += ",\"nameZh\":";
                AppendJsonWide(out, d.nameZh);
                out += ",\"nameEn\":";
                AppendJsonWide(out, d.nameEn);
                out += ",\"remainingSeconds\":";
                AppendJsonI64(out, d.remainingSeconds);
                out += ",\"stage\":";
                AppendJsonI64(out, d.stage);
                out += ",\"completed\":";
                AppendJsonBool(out, d.completed);
                out.push_back('}');
            }
        }
        out.push_back(']');
    }

    // Wave 2: Pestilence
    {
        const PestilenceSnapshot& p = snap.pestilence;
        out += ",\"pestilence\":{\"available\":";
        AppendJsonBool(out, p.available);
        out += ",\"active\":";
        AppendJsonBool(out, p.active);
        out += ",\"outbreakActive\":";
        AppendJsonBool(out, p.outbreakActive);
        out += ",\"cleanseAvailable\":";
        AppendJsonBool(out, p.cleanseAvailable);
        out += ",\"activeOutbreakCount\":";
        AppendJsonI64(out, p.activeOutbreakCount);
        out += ",\"globalPlagueLevel\":";
        AppendJsonI64(out, p.globalPlagueLevel);
        out += ",\"globalPlagueLevelExact\":";
        AppendJsonFloatExact(out, p.globalPlagueLevelExact);
        out += ",\"lastSpreadTickTime\":";
        AppendJsonI64Str(out, p.lastSpreadTickTime);
        out += ",\"zoneZh\":";
        AppendJsonWide(out, p.zoneZh);
        out += ",\"zoneEn\":";
        AppendJsonWide(out, p.zoneEn);
        out += ",\"stage\":";
        AppendJsonI64(out, p.stage);
        out += ",\"corruptionPct\":";
        AppendJsonFloatExact(out, p.corruptionPct);
        out += ",\"bossAlive\":";
        AppendJsonBool(out, p.bossAlive);
        out.push_back('}');
    }

    // Wave 2: Realm Time-of-Day
    {
        const RealmTimeSnapshot& rt = snap.realmTime;
        out += ",\"realmTime\":{\"available\":";
        AppendJsonBool(out, rt.available);
        out += ",\"writable\":";
        AppendJsonBool(out, rt.writable);
        out += ",\"paused\":";
        AppendJsonBool(out, rt.paused);
        out += ",\"normalizedTime\":";
        AppendJsonFloat(out, rt.normalizedTime);
        out += ",\"hourOfDay\":";
        AppendJsonFloatExact(out, rt.hourOfDay);
        out += ",\"dayIndex\":";
        AppendJsonI64Str(out, rt.dayIndex);
        out += ",\"phaseZh\":";
        AppendJsonWide(out, rt.phaseZh);
        out += ",\"phaseEn\":";
        AppendJsonWide(out, rt.phaseEn);
        out.push_back('}');
    }

    // Wave 2: Dynamic Weather
    {
        const WeatherSnapshot& w = snap.weather;
        out += ",\"weather\":{\"available\":";
        AppendJsonBool(out, w.available);
        out += ",\"writable\":";
        AppendJsonBool(out, w.writable);
        out += ",\"dynamicEnabled\":";
        AppendJsonBool(out, w.dynamicEnabled);
        out += ",\"presetId\":";
        AppendJsonI64(out, w.presetId);
        out += ",\"cloudCover\":";
        AppendJsonFloatExact(out, w.cloudCover);
        out += ",\"fogginess\":";
        AppendJsonFloatExact(out, w.fogginess);
        out += ",\"plagued\":";
        AppendJsonFloatExact(out, w.plagued);
        out += ",\"precipitation\":";
        AppendJsonFloatExact(out, w.precipitation);
        out += ",\"temperature\":";
        AppendJsonFloatExact(out, w.temperature);
        out += ",\"thunderness\":";
        AppendJsonFloatExact(out, w.thunderness);
        out += ",\"windDirection\":";
        AppendJsonFloatExact(out, w.windDirection);
        out += ",\"windStrength\":";
        AppendJsonFloatExact(out, w.windStrength);
        out += ",\"channels\":[";
        AppendJsonFloatExact(out, w.cloudCover); out.push_back(',');
        AppendJsonFloatExact(out, w.fogginess); out.push_back(',');
        AppendJsonFloatExact(out, w.plagued); out.push_back(',');
        AppendJsonFloatExact(out, w.precipitation); out.push_back(',');
        AppendJsonFloatExact(out, w.temperature); out.push_back(',');
        AppendJsonFloatExact(out, w.thunderness); out.push_back(',');
        AppendJsonFloatExact(out, w.windDirection); out.push_back(',');
        AppendJsonFloatExact(out, w.windStrength);
        out += "],\"presetNameZh\":";
        AppendJsonWide(out, w.presetNameZh);
        out += ",\"presetNameEn\":";
        AppendJsonWide(out, w.presetNameEn);
        out.push_back('}');
    }

    // Wave 2: Compact world scalar summary (does not duplicate whispers/danos arrays)
    {
        out += ",\"world\":{\"isSoloRealm\":";
        AppendJsonBool(out, snap.isSoloRealm);
        out += ",\"realmDifficulty\":";
        AppendJsonI64(out, snap.combat.realmDifficulty);
        out += ",\"simTick\":";
        AppendJsonI64(out, snap.combat.simTick);
        out += ",\"gameTimeScale\":";
        AppendJsonFloatExact(out, snap.combat.gameTimeScale);
        out += ",\"activeZoneZh\":";
        AppendJsonWide(out, snap.combat.activeZoneZh);
        out += ",\"activeZoneEn\":";
        AppendJsonWide(out, snap.combat.activeZoneEn);
        out += ",\"globalPlagueLevel\":";
        AppendJsonI64(out, snap.pestilence.globalPlagueLevel);
        out += ",\"globalPlagueLevelExact\":";
        AppendJsonFloatExact(out, snap.pestilence.globalPlagueLevelExact);
        out += ",\"clockPaused\":";
        AppendJsonBool(out, snap.realmTime.paused);
        out += ",\"hourOfDay\":";
        AppendJsonFloatExact(out, snap.realmTime.hourOfDay);
        out += ",\"normalizedTime\":";
        AppendJsonFloat(out, snap.realmTime.normalizedTime);
        out += ",\"weatherEnabled\":";
        AppendJsonBool(out, snap.weather.dynamicEnabled);
        out += ",\"whispersCanUnlockAll\":";
        AppendJsonBool(out, snap.whispersCanUnlockAll);
        out += ",\"whispersCanTeleport\":";
        AppendJsonBool(out, snap.whispersCanTeleport);
        out += ",\"danosCanInstantFinish\":";
        AppendJsonBool(out, snap.danosCanInstantFinish);
        out += ",\"pestilenceCanCleanse\":";
        AppendJsonBool(out, snap.pestilence.cleanseAvailable);
        out += ",\"vendorsCanRestock\":";
        AppendJsonBool(out, snap.vendorsCanRestock);
        out.push_back('}');
    }

    // Wave 2: Extended Hero Combat Telemetry (canonical exact LiveSnapshot::combat)
    {
        const CombatTelemetry& c = snap.combat;
        out += ",\"combat\":{\"available\":";
        AppendJsonBool(out, c.available);
        out += ",\"armor\":";
        AppendJsonFloatExact(out, c.armor);
        out += ",\"physicalArmor\":";
        AppendJsonFloatExact(out, c.physicalArmor);
        out += ",\"elementalArmor\":";
        AppendJsonFloatExact(out, c.elementalArmor);
        out += ",\"fireArmor\":";
        AppendJsonFloatExact(out, c.fireArmor);
        out += ",\"iceArmor\":";
        AppendJsonFloatExact(out, c.iceArmor);
        out += ",\"lightningArmor\":";
        AppendJsonFloatExact(out, c.lightningArmor);
        out += ",\"plagueArmor\":";
        AppendJsonFloatExact(out, c.plagueArmor);
        out += ",\"damageReduction\":";
        AppendJsonFloatExact(out, c.damageReduction);
        out += ",\"poise\":";
        AppendJsonFloatExact(out, c.poise);
        out += ",\"maxPoise\":";
        AppendJsonFloatExact(out, c.maxPoise);
        out += ",\"poiseDefense\":";
        AppendJsonFloatExact(out, c.poiseDefense);
        out += ",\"equipLoad\":";
        AppendJsonFloatExact(out, c.equipLoad);
        out += ",\"maxEquipLoad\":";
        AppendJsonFloatExact(out, c.maxEquipLoad);
        out += ",\"equipLoadRatio\":";
        AppendJsonFloat(out, c.equipLoadRatio);
        out += ",\"weightClass\":";
        AppendJsonI64(out, c.weightClass);
        out += ",\"weightClassValid\":";
        AppendJsonBool(out, c.weightClassValid);
        out += ",\"critChancePct\":";
        AppendJsonFloatExact(out, c.critChancePct);
        out += ",\"critMultiplier\":";
        AppendJsonFloatExact(out, c.critMultiplier);
        out += ",\"attackSpeed\":";
        AppendJsonFloatExact(out, c.attackSpeed);
        out += ",\"moveSpeed\":";
        AppendJsonFloatExact(out, c.moveSpeed);
        out += ",\"moveSpeedMult\":";
        AppendJsonFloatExact(out, c.moveSpeedMult);
        out += ",\"expMult\":";
        AppendJsonFloatExact(out, c.expMult);
        out += ",\"damage\":";
        AppendJsonFloatExact(out, c.damage);
        out += ",\"incomingExpBonus\":";
        AppendJsonFloatExact(out, c.incomingExpBonus);
        out += ",\"itemDropBonus\":";
        AppendJsonFloatExact(out, c.itemDropBonus);
        out += ",\"realmDifficulty\":";
        AppendJsonI64(out, c.realmDifficulty);
        out += ",\"gameTimeScale\":";
        AppendJsonFloatExact(out, c.gameTimeScale);
        out += ",\"simTick\":";
        AppendJsonI64(out, c.simTick);
        out += ",\"activeZoneZh\":";
        AppendJsonWide(out, c.activeZoneZh);
        out += ",\"activeZoneEn\":";
        AppendJsonWide(out, c.activeZoneEn);
        out.push_back('}');
    }

    // Wave 2: Safe Restorable QoL Toggles & capability flags
    {
        const QolToggles& q = snap.qol;
        out += ",\"qol\":{\"infinitePoise\":";
        AppendJsonBool(out, q.infinitePoise);
        out += ",\"infinitePoiseAvailable\":";
        AppendJsonBool(out, q.infinitePoiseAvailable);
        out += ",\"ignoreItemReqs\":";
        AppendJsonBool(out, q.ignoreItemReqs);
        out += ",\"ignoreItemReqsAvailable\":";
        AppendJsonBool(out, q.ignoreItemReqsAvailable);
        out += ",\"ignoreTraitReqs\":";
        AppendJsonBool(out, q.ignoreTraitReqs);
        out += ",\"ignoreTraitReqsAvailable\":";
        AppendJsonBool(out, q.ignoreTraitReqsAvailable);
        out += ",\"keepItemsOnDeath\":";
        AppendJsonBool(out, q.keepItemsOnDeath);
        out += ",\"keepItemsOnDeathAvailable\":";
        AppendJsonBool(out, q.keepItemsOnDeathAvailable);
        out += ",\"forceTornDrops\":";
        AppendJsonBool(out, q.forceTornDrops);
        out += ",\"forceTornDropsAvailable\":";
        AppendJsonBool(out, q.forceTornDropsAvailable);
        out += ",\"losslessFishing\":";
        AppendJsonBool(out, q.losslessFishing);
        out += ",\"losslessFishingAvailable\":";
        AppendJsonBool(out, q.losslessFishingAvailable);
        out += ",\"rareOnlyFishing\":";
        AppendJsonBool(out, q.rareOnlyFishing);
        out += ",\"rareOnlyFishingAvailable\":";
        AppendJsonBool(out, q.rareOnlyFishingAvailable);
        out += ",\"instagib\":";
        AppendJsonBool(out, q.instagib);
        out += ",\"instagibAvailable\":";
        AppendJsonBool(out, q.instagibAvailable);
        out += ",\"weightless\":";
        AppendJsonBool(out, q.weightless);
        out += ",\"weightlessAvailable\":";
        AppendJsonBool(out, q.weightlessAvailable);
        out += ",\"speedMultEnabled\":";
        AppendJsonBool(out, q.speedMultEnabled);
        out += ",\"speedMultAvailable\":";
        AppendJsonBool(out, q.speedMultAvailable);
        out += ",\"speedMultiplier\":";
        AppendJsonFloatExact(out, q.speedMultiplier);
        out += ",\"noFallDamage\":";
        AppendJsonBool(out, q.noFallDamage);
        out += ",\"noFallDamageAvailable\":";
        AppendJsonBool(out, q.noFallDamageAvailable);
        out += ",\"parryWindowMultiplier\":";
        AppendJsonFloatExact(out, q.parryWindowMultiplier);
        out += ",\"parryWindowAvailable\":";
        AppendJsonBool(out, q.parryWindowAvailable);
        out += ",\"gatherDropMultiplier\":";
        AppendJsonI64(out, q.gatherDropMultiplier);
        out += ",\"gatherDropAvailable\":";
        AppendJsonBool(out, q.gatherDropAvailable);
        out += ",\"expMultiplier\":";
        AppendJsonFloatExact(out, q.expMultiplier);
        out += ",\"expMultiplierAvailable\":";
        AppendJsonBool(out, q.expMultiplierAvailable);
        out += ",\"insightMultiplier\":";
        AppendJsonFloatExact(out, q.insightMultiplier);
        out += ",\"insightMultiplierAvailable\":";
        AppendJsonBool(out, q.insightMultiplierAvailable);
        out.push_back('}');
    }

    // P2: One-click Loadouts state (emitted on both full snapshot & vitals)
    out += ",\"loadoutsAvailable\":";
    AppendJsonBool(out, snap.loadoutsAvailable);
    out += ",\"inCombat\":";
    AppendJsonBool(out, snap.inCombat);
    out += ",\"activeHandIndex\":";
    AppendJsonI64(out, snap.activeHandIndex);
    out += ",\"activeOffhandIndex\":";
    AppendJsonI64(out, snap.activeOffhandIndex);
    out += ",\"equippedCores\":";
    AppendGuidArrayJson(out, snap.equippedCores);
    out += ",\"utilityRunes\":";
    AppendGuidArrayJson(out, snap.utilityRunes);
    out += ",\"classTraits\":";
    AppendGuidArrayJson(out, snap.classTraits);

    out += ",\"lastActionSeq\":";
    AppendJsonU64(out, snap.lastActionSeq);
    out += ",\"lastActionSuccess\":";
    AppendJsonBool(out, snap.lastActionSuccess);
    out += ",\"lastActionMessage\":";
    AppendJsonWide(out, snap.lastActionMessage);
    out += ",\"version\":";
    AppendJsonEscaped(out, versionUtf8);
    out += ",\"author\":";
    AppendJsonEscaped(out, authorUtf8);
    out.push_back('}');
    return out;
}

void AppendChannelStatusJson(std::string& out, const ChannelUpdateStatus& c) {
    out += "{\"channel\":";
    AppendJsonI64(out, static_cast<uint8_t>(c.channel));
    out += ",\"phase\":";
    AppendJsonI64(out, static_cast<uint8_t>(c.phase));
    out += ",\"localVersion\":";
    AppendJsonWide(out, c.localVersion);
    out += ",\"remoteVersion\":";
    AppendJsonWide(out, c.remoteVersion);
    out += ",\"publishedAt\":";
    AppendJsonWide(out, c.publishedAt);
    out += ",\"changelog\":";
    AppendJsonWide(out, c.changelog);
    out += ",\"externalUrl\":";
    AppendJsonWide(out, c.externalUrl);
    out += ",\"externalLabel\":";
    AppendJsonWide(out, c.externalLabel);
    out += ",\"githubUrl\":";
    AppendJsonWide(out, c.githubUrl);
    out += ",\"packageName\":";
    AppendJsonWide(out, c.packageName);
    out += ",\"packageSizeBytes\":";
    AppendJsonU64(out, c.packageSizeBytes);
    out += ",\"packageSha256\":";
    AppendJsonWide(out, c.packageSha256);
    out += ",\"zhUpdateKind\":";
    AppendJsonI64(out, static_cast<uint8_t>(c.zhUpdateKind));
    out += ",\"githubReachable\":";
    AppendJsonBool(out, c.githubReachable);
    out += ",\"checkedViaFallback\":";
    AppendJsonBool(out, c.checkedViaFallback);
    out += ",\"directDownloadReady\":";
    AppendJsonBool(out, c.directDownloadReady);
    out += ",\"updateAvailable\":";
    AppendJsonBool(out, c.updateAvailable);
    out += ",\"zhPatchDetected\":";
    AppendJsonBool(out, c.zhPatchDetected);
    out += ",\"progressPercent\":";
    AppendJsonI64(out, c.progressPercent);
    out += ",\"progressStage\":";
    AppendJsonWide(out, c.progressStage);
    out += ",\"waitingForGameClose\":";
    AppendJsonBool(out, c.waitingForGameClose);
    out += ",\"selfUpdateRestartPending\":";
    AppendJsonBool(out, c.selfUpdateRestartPending);
    out += ",\"statusSeq\":";
    AppendJsonU64(out, c.statusSeq);
    out += ",\"lastSuccess\":";
    AppendJsonBool(out, c.lastSuccess);
    out += ",\"statusMessage\":";
    AppendJsonWide(out, c.statusMessage);
    out.push_back('}');
}

std::string SerializeUpdaterStatus(const UpdaterSnapshot& us) {
    std::string out;
    out.reserve(2048);
    const char* srcStr = (us.config.updateSource == UpdateSourcePref::GitHub) ? "github"
                       : (us.config.updateSource == UpdateSourcePref::Quark)  ? "quark" : "auto";
    const char* routeStr = (us.effectiveRoute == NetworkRoute::DirectGitHub)   ? "github"
                         : (us.effectiveRoute == NetworkRoute::DomesticQuark)  ? "quark"
                         : (us.effectiveRoute == NetworkRoute::Offline)        ? "offline" : "unknown";
    out += "{\"ok\":true,\"detectedGameDir\":";
    AppendJsonWide(out, us.detectedGameDir);
    out += ",\"gameRunning\":";
    AppendJsonBool(out, us.gameRunning);
    out += ",\"effectiveRoute\":\"";
    out += routeStr;
    out += "\",\"outboundOk\":";
    AppendJsonBool(out, us.outboundOk);
    out += ",\"isChinaRegion\":";
    AppendJsonBool(out, us.isChinaRegion);
    out += ",\"proxyDetected\":";
    AppendJsonBool(out, us.proxyDetected);
    out += ",\"config\":{\"gameDirOverride\":";
    AppendJsonWide(out, us.config.gameDirOverride);
    out += ",\"language\":";
    AppendJsonWide(out, us.config.language);
    out += ",\"updateSource\":\"";
    out += srcStr;
    out += "\"},\"trainer\":";
    AppendChannelStatusJson(out, us.trainer);
    out += ",\"zhPatch\":";
    AppendChannelStatusJson(out, us.zhPatch);
    out.push_back('}');
    return out;
}

std::string BuildItemsCatalogJson() {
    size_t count = 0;
    const CatalogItem* items = GetCatalogItems(count);
    std::string out;
    out.reserve(count * 220u + 64u);
    out += "{\"count\":";
    AppendJsonU64(out, count);
    out += ",\"items\":[";
    for (size_t i = 0; i < count; ++i) {
        const CatalogItem& it = items[i];
        if (i > 0) out.push_back(',');
        const ItemCapabilities cap = QueryItemCapabilities(it.guid, it.cat);
        const int32_t icon = FindItemIconAssetIndex(it.guid);
        out += "{\"guid\":";
        AppendJsonI64Str(out, it.guid);
        out += ",\"cat\":";
        AppendJsonI64(out, static_cast<uint8_t>(it.cat));
        out += ",\"dropLevel\":";
        AppendJsonI64(out, it.dropLevel);
        out += ",\"nameZh\":";
        AppendJsonWidePtr(out, it.nameZh);
        out += ",\"nameEn\":";
        AppendJsonWidePtr(out, it.nameEn);
        out += ",\"subTag\":";
        AppendJsonWidePtr(out, it.subTag);
        out += ",\"maxStack\":";
        AppendJsonI64(out, it.maxStack);
        out += ",\"isUnique\":";
        AppendJsonBool(out, it.isUnique);
        if (it.isUnique) {
            out += ",\"uniqueRarity\":";
            AppendJsonI64(out, it.uniqueRarity);
        }
        out += ",\"weaponClass\":";
        AppendJsonI64(out, it.weaponClass);
        out += ",\"charClass\":";
        AppendJsonI64(out, it.charClass);
        out += ",\"isTwoHanded\":";
        AppendJsonBool(out, it.isTwoHanded);
        if (it.hasEquippedModifier) {
            out += ",\"hasEquippedModifier\":true";
        }
        out += ",\"icon\":";
        AppendJsonI64(out, icon);
        out += ",\"cap\":{\"stackable\":";
        AppendJsonBool(out, cap.isStackable);
        out += ",\"enchantable\":";
        AppendJsonBool(out, cap.isEnchantable);
        out += ",\"simEnchantable\":";
        AppendJsonBool(out, cap.isSimEnchantable);
        out += ",\"canHaveGems\":";
        AppendJsonBool(out, cap.canHaveGems);
        out += ",\"stats\":";
        AppendJsonBool(out, cap.hasStatsAndDurability);
        out += ",\"potential\":";
        AppendJsonBool(out, cap.usesPotential);
        out += ",\"links\":";
        AppendJsonBool(out, cap.canAddFusionLinks);
        out += ",\"sockets\":";
        AppendJsonBool(out, cap.canHaveSockets);
        out += ",\"maxRarity\":";
        AppendJsonI64(out, cap.maxSafeForcedRarity);
        out += "}}";
    }
    out += "]}";
    return out;
}

std::string BuildAffixesCatalogJson() {
    size_t count = 0;
    const CatalogAffix* affixes = GetCatalogAffixes(count);
    std::string out;
    out.reserve(count * 160u + 64u);
    out += "{\"count\":";
    AppendJsonU64(out, count);
    out += ",\"affixes\":[";
    for (size_t i = 0; i < count; ++i) {
        const CatalogAffix& a = affixes[i];
        if (i > 0) out.push_back(',');
        out += "{\"guid\":";
        AppendJsonI64Str(out, a.guid);
        out += ",\"groupType\":";
        AppendJsonI64(out, a.groupType);
        out += ",\"enchType\":";
        AppendJsonI64(out, a.enchType);
        out += ",\"nameZh\":";
        AppendJsonWidePtr(out, a.nameZh);
        out += ",\"nameEn\":";
        AppendJsonWidePtr(out, a.nameEn);
        out += ",\"internalName\":";
        AppendJsonWidePtr(out, a.internalName);
        out.push_back('}');
    }
    out += "]}";
    return out;
}

std::string BuildClassesCatalogJson() {
    std::string out;
    out.reserve(3072);
    out += "{\"classes\":[";
    for (size_t i = 0; i < trainer::kPlayableClasses.size(); ++i) {
        const auto& c = trainer::kPlayableClasses[i];
        if (i > 0) out.push_back(',');
        out += "{\"classId\":";
        AppendJsonI64(out, c.classId);
        out += ",\"nameZh\":";
        AppendJsonWidePtr(out, c.nameZh);
        out += ",\"nameEn\":";
        AppendJsonWidePtr(out, c.nameEn);
        out += ",\"factionId\":";
        AppendJsonI64(out, c.factionId);
        out += ",\"factionZh\":";
        AppendJsonWidePtr(out, c.factionZh);
        out += ",\"factionEn\":";
        AppendJsonWidePtr(out, c.factionEn);
        out += ",\"icon\":";
        AppendJsonI64(out, FindClassIconAssetIndex(c.classId));
        out.push_back('}');
    }
    out += "]}";
    return out;
}

std::string BuildSpritesManifestJson(uint32_t entryCount) {
    std::string out;
    out.reserve(2560);
    out += "{\"sprites\":{";
    bool firstSprite = true;
    for (size_t i = 0; i < std::size(kAllUiSprites); ++i) {
        const auto& entry = kAllUiSprites[i];
        if (!entry.name || !entry.name[0]) continue;
        if (!firstSprite) out.push_back(',');
        firstSprite = false;
        AppendJsonEscaped(out, entry.name);
        out.push_back(':');
        AppendJsonU64(out, GetUiSpriteAssetIndex(entry.sprite));
    }
    out += "},\"classIcons\":{";
    bool first = true;
    for (const auto& c : trainer::kPlayableClasses) {
        const int32_t idx = FindClassIconAssetIndex(c.classId);
        if (idx < 0) continue;
        if (!first) out.push_back(',');
        first = false;
        char kbuf[16];
        std::snprintf(kbuf, sizeof(kbuf), "\"%d\":", c.classId);
        out += kbuf;
        AppendJsonI64(out, idx);
    }
    const int32_t cerimIdx = FindClassIconAssetIndex(42);
    if (cerimIdx >= 0) {
        if (!first) out.push_back(',');
        out += "\"42\":";
        AppendJsonI64(out, cerimIdx);
    }
    out += "},\"entryCount\":";
    AppendJsonU64(out, entryCount > 0 ? entryCount : GetTotalPackedAssetCount());
    out.push_back('}');
    return out;
}

// Keep the transform and the catalog coordinates at float round-trip precision.
void AppendIsolaProjection(std::string& out) {
    out += "{\"scale\":";
    AppendJsonFloatPrecise(out, kIsolaMapScale, 9);
    out += ",\"offsetU\":";
    AppendJsonFloatPrecise(out, kIsolaMapOffsetU, 9);
    out += ",\"offsetV\":";
    AppendJsonFloatPrecise(out, kIsolaMapOffsetV, 9);
    out += ",\"mapWidth\":";
    AppendJsonU64(out, kIsolaMapPixels);
    out += ",\"mapHeight\":";
    AppendJsonU64(out, kIsolaMapPixels);
    out += "}";
}

std::string BuildFinleyCatalogJson() {
    size_t spotCount = 0;
    const FinleySpotEntry* spots = GetFinleySpots(&spotCount);
    size_t offerCount = 0;
    const FinleyOfferEntry* offers = GetFinleyOffers(&offerCount);

    std::string out;
    out.reserve(16384);
    out += "{\"projection\":";
    AppendIsolaProjection(out);
    out += ",\"constants\":{\"roamingSpotCount\":";
    AppendJsonU64(out, kFinleyRoamingSpotCount);
    out += ",\"encounterTemplateGuid\":";
    AppendJsonI64Str(out, kFinleyEncounterTemplateGuid);
    out += ",\"trappedNpcGuid\":";
    AppendJsonI64Str(out, kFinleyTrappedNpcGuid);
    out += ",\"vendorNpcGuid\":";
    AppendJsonI64Str(out, kFinleyVendorNpcGuid);
    out += ",\"vendorDataGuid\":";
    AppendJsonI64Str(out, kFinleyVendorDataGuid);
    out += ",\"restockActivityGuid\":";
    AppendJsonI64Str(out, kFinleyRestockActivityGuid);
    out += ",\"tradeOfferStockGuid\":";
    AppendJsonI64Str(out, kFinleyTradeOfferStockGuid);
    out += ",\"interactionStatesEventGuid\":";
    AppendJsonI64Str(out, kFinleyInteractionStatesEventGuid);
    out += ",\"openedCellDoorBit\":";
    AppendJsonU64(out, kFinleyOpenedCellDoorBit);
    out += ",\"openedCellDoorMask\":";
    AppendJsonU64(out, kFinleyOpenedCellDoorMask);
    out += ",\"freedNuggetGuid\":";
    AppendJsonI64Str(out, kFinleyFreedNuggetGuid);
    out += ",\"rareItemMerchantStateEntityGuid\":";
    AppendJsonI64Str(out, kRareItemMerchantStateEntityGuid);
    out += ",\"vendorRestockStateEntityGuid\":";
    AppendJsonI64Str(out, kVendorRestockStateEntityGuid);
    out += ",\"dailyContentResetHour\":";
    AppendJsonI64(out, kDailyContentResetHour);
    out += "},\"spotCount\":";
    AppendJsonU64(out, spotCount);
    out += ",\"spots\":[";
    for (size_t i = 0; i < spotCount; ++i) {
        const FinleySpotEntry& s = spots[i];
        if (i > 0) out.push_back(',');
        const char* kindStr = (s.kind == FinleySpotKind::TrappedCell) ? "trapped"
                            : (s.kind == FinleySpotKind::SacramentSign) ? "sacrament_sign"
                            : "roaming";
        out += "{\"index\":";
        AppendJsonI64(out, s.index);
        out += ",\"kind\":";
        AppendJsonEscaped(out, kindStr);
        out += ",\"regionKey\":";
        AppendJsonEscaped(out, s.regionKey ? s.regionKey : "");
        out += ",\"nameZh\":";
        AppendJsonWidePtr(out, s.nameZh);
        out += ",\"nameEn\":";
        AppendJsonWidePtr(out, s.nameEn);
        out += ",\"regionZh\":";
        AppendJsonWidePtr(out, s.regionZh);
        out += ",\"regionEn\":";
        AppendJsonWidePtr(out, s.regionEn);
        out += ",\"landmarkTipZh\":";
        AppendJsonWidePtr(out, s.landmarkTipZh);
        out += ",\"landmarkTipEn\":";
        AppendJsonWidePtr(out, s.landmarkTipEn);
        out += ",\"activityGuid\":";
        AppendJsonI64Str(out, s.activityGuid);
        out += ",\"strategyGuid\":";
        AppendJsonI64Str(out, s.strategyGuid);
        out += ",\"nuggetGuid\":";
        AppendJsonI64Str(out, s.nuggetGuid);
        out += ",\"absentNuggetGuid\":";
        AppendJsonI64Str(out, s.absentNuggetGuid);
        out += ",\"bucketGuid\":";
        AppendJsonI64Str(out, s.bucketGuid);
        out += ",\"discoveryGuid\":";
        AppendJsonI64(out, s.discoveryGuid);
        out += ",\"instanceGuid\":";
        AppendJsonI64(out, s.instanceGuid);
        out += ",\"chunkGuid\":";
        AppendJsonI64(out, s.chunkGuid);
        out += ",\"x\":";
        AppendJsonFloatPrecise(out, s.x, 9);
        out += ",\"y\":";
        AppendJsonFloatPrecise(out, s.y);
        out += ",\"z\":";
        AppendJsonFloatPrecise(out, s.z, 9);
        out += ",\"rotation\":";
        AppendJsonFloat(out, s.rotation);
        out += ",\"discoveryX\":";
        AppendJsonFloat(out, s.discoveryX);
        out += ",\"discoveryY\":";
        AppendJsonFloat(out, s.discoveryY);
        out += ",\"discoveryZ\":";
        AppendJsonFloat(out, s.discoveryZ);
        out += ",\"mapU\":";
        AppendJsonFloatPrecise(out, s.mapU, 9);
        out += ",\"mapV\":";
        AppendJsonFloatPrecise(out, s.mapV, 9);
        out += ",\"isUnderground\":";
        AppendJsonBool(out, s.isUnderground);
        out += ",\"isInterior\":";
        AppendJsonBool(out, s.isInterior);
        out += ",\"nearestWhisperId\":";
        AppendJsonI64(out, s.nearestWhisperId);
        out += ",\"questGateZh\":";
        AppendJsonWidePtr(out, s.questGateZh);
        out += ",\"questGateEn\":";
        AppendJsonWidePtr(out, s.questGateEn);
        out.push_back('}');
    }
    out += "],\"offerCount\":";
    AppendJsonU64(out, offerCount);
    out += ",\"offers\":[";
    for (size_t i = 0; i < offerCount; ++i) {
        const FinleyOfferEntry& o = offers[i];
        if (i > 0) out.push_back(',');
        out += "{\"offerGuid\":";
        AppendJsonI64Str(out, o.offerGuid);
        out += ",\"rotationGroupGuid\":";
        AppendJsonI64Str(out, o.rotationGroupGuid);
        out += ",\"offerKey\":";
        AppendJsonEscaped(out, o.offerKey ? o.offerKey : "");
        out += ",\"rotationGroupKey\":";
        AppendJsonEscaped(out, o.rotationGroupKey ? o.rotationGroupKey : "");
        out += ",\"isFixed\":";
        AppendJsonBool(out, o.isFixed);
        out += ",\"costItemGuid\":";
        AppendJsonI64Str(out, o.costItemGuid);
        out += ",\"costItemNameZh\":";
        AppendJsonWidePtr(out, o.costItemNameZh);
        out += ",\"costItemNameEn\":";
        AppendJsonWidePtr(out, o.costItemNameEn);
        out += ",\"costCount\":";
        AppendJsonI64(out, o.costCount);
        out += ",\"costIcon\":";
        AppendJsonI64(out, FindItemIconAssetIndex(o.costItemGuid));
        out += ",\"rewardItemGuid\":";
        AppendJsonI64Str(out, o.rewardItemGuid);
        out += ",\"rewardItemNameZh\":";
        AppendJsonWidePtr(out, o.rewardItemNameZh);
        out += ",\"rewardItemNameEn\":";
        AppendJsonWidePtr(out, o.rewardItemNameEn);
        out += ",\"rewardCount\":";
        AppendJsonI64(out, o.rewardCount);
        out += ",\"rewardIcon\":";
        AppendJsonI64(out, FindItemIconAssetIndex(o.rewardItemGuid));
        out += ",\"questGateZh\":";
        AppendJsonWidePtr(out, o.questGateZh);
        out += ",\"questGateEn\":";
        AppendJsonWidePtr(out, o.questGateEn);
        out.push_back('}');
    }
    out += "]}";
    return out;
}

std::string BuildWhispersCatalogJson() {
    size_t count = 0;
    const WhisperCatalogEntry* whispers = GetWhispers(&count);

    std::string out;
    out.reserve(count * 260u + 192u);
    out += "{\"projection\":";
    AppendIsolaProjection(out);
    out += ",\"count\":";
    AppendJsonU64(out, count);
    out += ",\"whispers\":[";
    for (size_t i = 0; i < count; ++i) {
        const WhisperCatalogEntry& w = whispers[i];
        if (i > 0) out.push_back(',');
        out += "{\"catalogIndex\":";
        AppendJsonU64(out, i);
        out += ",\"id\":";
        AppendJsonI64(out, w.id);
        out += ",\"nameZh\":";
        AppendJsonWidePtr(out, w.nameZh);
        out += ",\"nameEn\":";
        AppendJsonWidePtr(out, w.nameEn);
        out += ",\"regionZh\":";
        AppendJsonWidePtr(out, w.regionZh);
        out += ",\"regionEn\":";
        AppendJsonWidePtr(out, w.regionEn);
        out += ",\"x\":";
        AppendJsonFloatPrecise(out, w.x, 9);
        out += ",\"y\":";
        AppendJsonFloat(out, w.y);
        out += ",\"z\":";
        AppendJsonFloatPrecise(out, w.z, 9);
        out += ",\"mapU\":";
        AppendJsonFloatPrecise(out, w.mapU, 9);
        out += ",\"mapV\":";
        AppendJsonFloatPrecise(out, w.mapV, 9);
        out += ",\"isUnderground\":";
        AppendJsonBool(out, w.isUnderground);
        out += ",\"isInterior\":";
        AppendJsonBool(out, w.isInterior);
        out += ",\"isPrimary\":";
        AppendJsonBool(out, w.isPrimary);
        out += ",\"allowWarpToSacrament\":";
        AppendJsonBool(out, w.allowWarpToSacrament);
        out += ",\"isActive\":";
        AppendJsonBool(out, w.isActive);
        out += ",\"mapGuid\":";
        AppendJsonI64Str(out, w.mapGuid);
        out += ",\"chunkGuid\":";
        AppendJsonI64Str(out, w.chunkGuid);
        out += ",\"condition\":";
        AppendJsonWidePtr(out, w.condition);
        out.push_back('}');
    }
    out += "]}";
    return out;
}

std::string BuildPresetsListJson() {
    const auto list = PresetsStore::ListPresets(true);
    std::string out;
    out.reserve(list.size() * 512u + 64u);
    out += "{\"ok\":true,\"count\":";
    AppendJsonU64(out, list.size());
    out += ",\"presets\":[";
    for (size_t i = 0; i < list.size(); ++i) {
        if (i > 0) out.push_back(',');
        AppendBuildPresetJson(out, list[i]);
    }
    out += "]}";
    return out;
}

template <size_t N>
size_t CountNonZeroGuids(const std::array<int64_t, N>& arr) noexcept {
    size_t n = 0;
    for (int64_t v : arr) {
        if (v != 0) ++n;
    }
    return n;
}

void AppendLoadoutPresetJson(std::string& out, const LoadoutPreset& p, int64_t updatedAtMs) {
    size_t equipCount = 0;
    for (const auto& eq : p.equipment) {
        if (!eq.empty && eq.itemGuid != 0) {
            ++equipCount;
        }
    }
    out += "{\"schemaVersion\":";
    AppendJsonI64(out, p.schemaVersion > 0 ? p.schemaVersion : 1);
    out += ",\"id\":";
    AppendJsonEscaped(out, p.id);
    out += ",\"name\":";
    AppendJsonWide(out, p.name);
    out += ",\"boundClassId\":";
    AppendJsonI64(out, p.boundClassId);
    out += ",\"activeHandIndex\":";
    AppendJsonI64(out, std::clamp(p.activeHandIndex, 0, 2));
    out += ",\"includeTraits\":";
    AppendJsonBool(out, p.includeTraits);
    out += ",\"equipmentCount\":";
    AppendJsonU64(out, equipCount);
    out += ",\"coreCount\":";
    AppendJsonU64(out, CountNonZeroGuids(p.cores));
    out += ",\"runeCount\":";
    AppendJsonU64(out, CountNonZeroGuids(p.utilityRunes));
    out += ",\"traitCount\":";
    AppendJsonU64(out, CountNonZeroGuids(p.classTraits));
    out += ",\"updatedAt\":";
    AppendJsonI64(out, updatedAtMs);
    out += ",\"equipment\":[";
    for (size_t i = 0; i < p.equipment.size(); ++i) {
        const auto& eq = p.equipment[i];
        if (i > 0) out.push_back(',');
        out += "{\"slot\":";
        AppendJsonI64(out, eq.slot);
        out += ",\"empty\":";
        AppendJsonBool(out, eq.empty);
        out += ",\"itemRef\":{\"index\":";
        AppendJsonI64(out, eq.itemRef.index);
        out += ",\"version\":";
        AppendJsonI64(out, eq.itemRef.version);
        out += "},\"itemGuid\":";
        AppendJsonI64Str(out, eq.itemGuid);
        out += ",\"level\":";
        AppendJsonI64(out, eq.level);
        out += ",\"rarity\":";
        AppendJsonI64(out, eq.rarity);
        out += ",\"affixSig\":";
        AppendJsonU64Str(out, eq.affixSig);
        out.push_back('}');
    }
    out += "],\"cores\":";
    AppendGuidArrayJson(out, p.cores);
    out += ",\"utilityRunes\":";
    AppendGuidArrayJson(out, p.utilityRunes);
    out += ",\"classTraits\":";
    AppendGuidArrayJson(out, p.classTraits);
    out.push_back('}');
}

// ============================================================================
// LAN / VPN Endpoint Enumeration & mDNS Helpers
// ============================================================================

bool ContainsAnyTokenWide(const std::wstring& lower, const wchar_t* const* tokens, size_t count) noexcept {
    for (size_t i = 0; i < count; ++i) {
        if (lower.find(tokens[i]) != std::wstring::npos) {
            return true;
        }
    }
    return false;
}

std::wstring ToLowerWideLocal(const wchar_t* s) {
    if (!s) return {};
    std::wstring out;
    for (size_t i = 0; s[i] != L'\0'; ++i) {
        out.push_back(static_cast<wchar_t>(std::towlower(static_cast<wint_t>(s[i]))));
    }
    return out;
}

std::string MakeSafeDnsHost(std::string_view raw) {
    std::string out;
    out.reserve(std::min<size_t>(raw.size(), 48));
    bool prevDash = false;
    for (unsigned char c : raw) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
            out.push_back(static_cast<char>(c));
            prevDash = false;
        } else if (!out.empty() && !prevDash) {
            out.push_back('-');
            prevDash = true;
        }
        if (out.size() >= 48) {
            break;
        }
    }
    while (!out.empty() && out.back() == '-') {
        out.pop_back();
    }
    return out.empty() ? std::string("NRFW-PC") : out;
}

std::vector<NetworkEndpoint> EnumerateNetworkEndpoints() {
    std::vector<NetworkEndpoint> results;

    ULONG bufLen = 16384;
    std::vector<uint8_t> buf(bufLen);
    ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    DWORD ret = GetAdaptersAddresses(AF_INET, flags, nullptr,
                                     reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buf.data()), &bufLen);
    if (ret == ERROR_BUFFER_OVERFLOW) {
        buf.resize(bufLen);
        ret = GetAdaptersAddresses(AF_INET, flags, nullptr,
                                   reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buf.data()), &bufLen);
    }
    if (ret != NO_ERROR) {
        return results;
    }

    static constexpr const wchar_t* kVpnTokens[] = {
        L"tailscale", L"zerotier", L"wireguard", L"wintun", L"tap",
        L"openvpn", L"radmin", L"hamachi", L"clash", L"mihomo", L"vpn", L"utun"
    };
    static constexpr const wchar_t* kVirtualExcludeTokens[] = {
        L"wsl", L"hyper-v", L"vethernet", L"docker", L"vmware", L"virtualbox",
        L"vbox", L"loopback", L"teredo", L"isatap", L"npcap", L"bluetooth", L"pseudo"
    };

    for (auto* aa = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buf.data()); aa != nullptr; aa = aa->Next) {
        if (aa->OperStatus != IfOperStatusUp) {
            continue;
        }
        if (aa->IfType == IF_TYPE_SOFTWARE_LOOPBACK) {
            continue;
        }
        const std::wstring friendlyLower = ToLowerWideLocal(aa->FriendlyName);
        const std::wstring descLower = ToLowerWideLocal(aa->Description);
        const std::string adapterName = aa->FriendlyName ? WidePtrToUtf8(aa->FriendlyName)
                                                         : WidePtrToUtf8(aa->Description);

        const bool nameIsVpn = ContainsAnyTokenWide(friendlyLower, kVpnTokens, std::size(kVpnTokens)) ||
                               ContainsAnyTokenWide(descLower, kVpnTokens, std::size(kVpnTokens));
        const bool typeIsVpn = (aa->IfType == IF_TYPE_TUNNEL ||
                                aa->IfType == IF_TYPE_PROP_VIRTUAL ||
                                aa->IfType == IF_TYPE_PPP);
        const bool isVirtualExclude = ContainsAnyTokenWide(friendlyLower, kVirtualExcludeTokens, std::size(kVirtualExcludeTokens)) ||
                                      ContainsAnyTokenWide(descLower, kVirtualExcludeTokens, std::size(kVirtualExcludeTokens));
        const bool isPhysicalLanType = (aa->IfType == IF_TYPE_ETHERNET_CSMACD ||
                                        aa->IfType == IF_TYPE_IEEE80211);

        for (auto* ua = aa->FirstUnicastAddress; ua != nullptr; ua = ua->Next) {
            if (!ua->Address.lpSockaddr || ua->Address.lpSockaddr->sa_family != AF_INET) {
                continue;
            }
            const auto* sin = reinterpret_cast<const sockaddr_in*>(ua->Address.lpSockaddr);
            const uint32_t ipNet = sin->sin_addr.S_un.S_addr;
            const uint8_t b0 = static_cast<uint8_t>(ipNet & 0xFFu);
            const uint8_t b1 = static_cast<uint8_t>((ipNet >> 8) & 0xFFu);
            if (b0 == 127) {
                continue; // loopback
            }
            if (b0 == 169 && b1 == 254) {
                continue; // APIPA link-local
            }
            char ipBuf[INET_ADDRSTRLEN]{};
            if (!inet_ntop(AF_INET, &sin->sin_addr, ipBuf, sizeof(ipBuf))) {
                continue;
            }

            const bool isCgnat = (b0 == 100 && b1 >= 64 && b1 <= 127);
            std::string kind = "other";
            int priority = 20;

            if (isCgnat || typeIsVpn || nameIsVpn) {
                kind = "vpn";
                priority = isCgnat ? 80 : 70;
            } else if (isPhysicalLanType && !isVirtualExclude) {
                kind = "lan";
                if (b0 == 192 && b1 == 168) {
                    priority = 150;
                } else if (b0 == 10) {
                    priority = 130;
                } else if (b0 == 172 && b1 >= 16 && b1 <= 31) {
                    priority = 110;
                } else {
                    priority = 90;
                }
            } else {
                kind = "other";
                priority = 20;
            }

            bool dup = false;
            for (const auto& existing : results) {
                if (existing.ip == ipBuf) {
                    dup = true;
                    break;
                }
            }
            if (!dup) {
                results.push_back(NetworkEndpoint{ ipBuf, adapterName, std::move(kind), priority });
            }
        }
    }

    std::sort(results.begin(), results.end(), [](const NetworkEndpoint& a, const NetworkEndpoint& b) {
        if (a.priority != b.priority) return a.priority > b.priority;
        return a.ip < b.ip;
    });
    return results;
}

std::vector<NetworkEndpoint> OrderEndpointsWithPreferred(std::vector<NetworkEndpoint> eps,
                                                         std::string_view preferredIp) {
    if (!preferredIp.empty()) {
        for (size_t i = 0; i < eps.size(); ++i) {
            if (eps[i].ip == preferredIp) {
                if (i > 0) {
                    NetworkEndpoint chosen = std::move(eps[i]);
                    eps.erase(eps.begin() + static_cast<ptrdiff_t>(i));
                    eps.insert(eps.begin(), std::move(chosen));
                }
                break;
            }
        }
    }
    return eps;
}

// ============================================================================
// Minimal RFC 6762 / RFC 6763 DNS-SD / mDNS Wire Codec
// ============================================================================

inline constexpr const char* kMdnsMulticastIp = "224.0.0.251";
inline constexpr const char* kMdnsServicesPtr = "_services._dns-sd._udp.local.";
inline constexpr uint16_t kDnsTypeA   = 1;
inline constexpr uint16_t kDnsTypePTR = 12;
inline constexpr uint16_t kDnsTypeTXT = 16;
inline constexpr uint16_t kDnsTypeSRV = 33;
inline constexpr uint16_t kDnsTypeANY = 255;
inline constexpr uint16_t kDnsClassIN = 0x0001;
inline constexpr uint16_t kDnsClassINFlush = 0x8001;
inline constexpr uint32_t kMdnsDefaultTtl = 120;

void WriteU16BE(std::vector<uint8_t>& buf, uint16_t v) {
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    buf.push_back(static_cast<uint8_t>(v & 0xFFu));
}

void WriteU32BE(std::vector<uint8_t>& buf, uint32_t v) {
    buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    buf.push_back(static_cast<uint8_t>(v & 0xFFu));
}

uint16_t ReadU16BE(const uint8_t* p) noexcept {
    return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}

void WriteDnsName(std::vector<uint8_t>& buf, std::string_view name) {
    while (!name.empty() && name.back() == '.') {
        name.remove_suffix(1);
    }
    size_t pos = 0;
    while (pos < name.size()) {
        const size_t dot = name.find('.', pos);
        const std::string_view label = (dot == std::string_view::npos)
                                           ? name.substr(pos)
                                           : name.substr(pos, dot - pos);
        if (!label.empty()) {
            const size_t len = std::min<size_t>(label.size(), 63u);
            buf.push_back(static_cast<uint8_t>(len));
            buf.insert(buf.end(), label.data(), label.data() + len);
        }
        if (dot == std::string_view::npos) {
            break;
        }
        pos = dot + 1;
    }
    buf.push_back(0u);
}

void AppendDnsRR(std::vector<uint8_t>& buf, std::string_view name,
                 uint16_t type, uint16_t cls, uint32_t ttl,
                 const std::vector<uint8_t>& rdata) {
    WriteDnsName(buf, name);
    WriteU16BE(buf, type);
    WriteU16BE(buf, cls);
    WriteU32BE(buf, ttl);
    WriteU16BE(buf, static_cast<uint16_t>(rdata.size()));
    buf.insert(buf.end(), rdata.begin(), rdata.end());
}

void AppendDnsPtrRR(std::vector<uint8_t>& buf, std::string_view owner,
                    std::string_view target, uint32_t ttl) {
    std::vector<uint8_t> rdata;
    WriteDnsName(rdata, target);
    // Shared PTR records MUST NOT set cache-flush bit.
    AppendDnsRR(buf, owner, kDnsTypePTR, kDnsClassIN, ttl, rdata);
}

void AppendDnsSrvRR(std::vector<uint8_t>& buf, std::string_view owner,
                    uint16_t port, std::string_view targetHost, uint32_t ttl) {
    std::vector<uint8_t> rdata;
    WriteU16BE(rdata, 0); // priority
    WriteU16BE(rdata, 0); // weight
    WriteU16BE(rdata, port);
    WriteDnsName(rdata, targetHost);
    AppendDnsRR(buf, owner, kDnsTypeSRV, kDnsClassINFlush, ttl, rdata);
}

void AppendTxtPair(std::vector<uint8_t>& rdata, std::string_view kv) {
    if (kv.empty()) return;
    const size_t len = std::min<size_t>(kv.size(), 255u);
    rdata.push_back(static_cast<uint8_t>(len));
    rdata.insert(rdata.end(), kv.data(), kv.data() + len);
}

void AppendDnsTxtRR(std::vector<uint8_t>& buf, std::string_view owner,
                    const std::vector<std::string>& pairs, uint32_t ttl) {
    std::vector<uint8_t> rdata;
    for (const auto& kv : pairs) {
        AppendTxtPair(rdata, kv);
    }
    if (rdata.empty()) {
        rdata.push_back(0u);
    }
    AppendDnsRR(buf, owner, kDnsTypeTXT, kDnsClassINFlush, ttl, rdata);
}

void AppendDnsARRs(std::vector<uint8_t>& buf, std::string_view owner,
                   const std::vector<NetworkEndpoint>& eps, uint32_t ttl) {
    size_t added = 0;
    for (const auto& ep : eps) {
        if (added >= 6) break;
        in_addr ina{};
        if (inet_pton(AF_INET, ep.ip.c_str(), &ina) != 1) {
            continue;
        }
        const auto* bytes = reinterpret_cast<const uint8_t*>(&ina.S_un.S_addr);
        std::vector<uint8_t> rdata(bytes, bytes + 4);
        AppendDnsRR(buf, owner, kDnsTypeA, kDnsClassINFlush, ttl, rdata);
        ++added;
    }
}

bool ReadDnsName(const uint8_t* pkt, size_t pktLen, size_t offset,
                 std::string& outName, size_t& outNextOffset) {
    outName.clear();
    outNextOffset = offset;
    bool jumped = false;
    size_t cur = offset;
    int jumps = 0;

    while (cur < pktLen) {
        const uint8_t len = pkt[cur];
        if (len == 0) {
            if (!jumped) {
                outNextOffset = cur + 1;
            }
            return true;
        }
        if ((len & 0xC0u) == 0xC0u) {
            if (cur + 1 >= pktLen || ++jumps > 16) {
                return false;
            }
            const size_t ptr = ((static_cast<size_t>(len) & 0x3Fu) << 8) | pkt[cur + 1];
            if (ptr >= pktLen) {
                return false;
            }
            if (!jumped) {
                outNextOffset = cur + 2;
                jumped = true;
            }
            cur = ptr;
            continue;
        }
        if ((len & 0xC0u) != 0) {
            return false; // reserved label type
        }
        if (cur + 1 + len > pktLen) {
            return false;
        }
        if (!outName.empty()) {
            outName.push_back('.');
        }
        outName.append(reinterpret_cast<const char*>(pkt + cur + 1), len);
        cur += 1 + len;
    }
    return false;
}

std::string NormalizeDnsName(std::string_view n) {
    while (!n.empty() && n.back() == '.') {
        n.remove_suffix(1);
    }
    return ToLowerAscii(n);
}

} // namespace

// ============================================================================
// RemoteServer::Impl
// ============================================================================

struct RemoteServer::Impl {
    TrainerEngine* engine = nullptr;
    UpdateManager* updater = nullptr;

    std::atomic<bool> running{false};
    std::atomic<bool> mdnsRunning{false};
    std::atomic<bool> stop{false};
    std::atomic<uint16_t> port{kDefaultPort};
    std::atomic<bool> englishUi{false};
    std::atomic<uint64_t> shortcutsLeaseUntilMs{0};
    std::atomic<int> activeClients{0};

    mutable std::mutex stateMu;
    std::string pin;
    std::string preferredIp;
    std::function<void(bool)> langCallback;

    std::mutex mdnsMu;
    std::vector<uint32_t> mdnsJoinedIfaces; // network byte order IPv4 addresses

    bool wsaStarted = false;
    SOCKET listenSock = INVALID_SOCKET;
    SOCKET mdnsSock = INVALID_SOCKET;
    std::thread acceptThread;
    std::thread mdnsThread;

    std::mutex clientsMu;
    std::condition_variable clientsCv;
    std::vector<SOCKET> activeSockets;

    WebAssetsLoader webAssets;
    RawNpakView npak;
    std::string hostName;
    std::string mdnsSafeHost;

    std::once_flag itemsOnce;
    std::string itemsJson;
    std::once_flag affixesOnce;
    std::string affixesJson;
    std::once_flag classesOnce;
    std::string classesJson;
    std::once_flag spritesOnce;
    std::string spritesJson;
    std::once_flag finleyOnce;
    std::string finleyJson;
    std::once_flag whispersOnce;
    std::string whispersJson;

    mutable std::mutex loadoutsMu;
    std::wstring loadoutsPath; // Empty = default GetLoadoutsFilePath()
    std::unordered_map<std::string, int64_t> loadoutUpdatedAtMs;

    mutable std::mutex forgePresetsMutex;
    forge::Catalog forgeCatalog;
    bool forgeCatalogAttempted = false;
    bool forgeCatalogReady = false;

    const forge::Catalog* GetForgeCatalogLocked() {
        if (!forgeCatalogAttempted) {
            forgeCatalogAttempted = true;
            forgeCatalogReady = forgeCatalog.Load();
        }
        return forgeCatalogReady ? &forgeCatalog : nullptr;
    }

    static int64_t CurrentEpochMs() noexcept {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::system_clock::now().time_since_epoch())
            .count();
    }

    void SetLoadoutsPath(std::wstring path) {
        std::lock_guard<std::mutex> lock(loadoutsMu);
        loadoutsPath = std::move(path);
        loadoutUpdatedAtMs.clear();
    }

    void AppendLoadoutsArrayJsonLocked(std::string& out, const std::vector<LoadoutPreset>& list) const {
        out.push_back('[');
        for (size_t i = 0; i < list.size(); ++i) {
            if (i > 0) out.push_back(',');
            int64_t updated = 0;
            const auto it = loadoutUpdatedAtMs.find(list[i].id);
            if (it != loadoutUpdatedAtMs.end()) {
                updated = it->second;
            }
            AppendLoadoutPresetJson(out, list[i], updated);
        }
        out.push_back(']');
    }

    std::string BuildLoadoutsListJson() const {
        std::lock_guard<std::mutex> lock(loadoutsMu);
        const std::vector<LoadoutPreset> list = LoadLoadouts(loadoutsPath);
        std::string out;
        out.reserve(list.size() * 768u + 64u);
        out += "{\"ok\":true,\"count\":";
        AppendJsonU64(out, list.size());
        out += ",\"loadouts\":";
        AppendLoadoutsArrayJsonLocked(out, list);
        out.push_back('}');
        return out;
    }

    Impl(TrainerEngine* e, UpdateManager* u) : engine(e), updater(u) {
        hostName = GetComputerNameUtf8();
        mdnsSafeHost = MakeSafeDnsHost(hostName);
    }

    std::string GetPreferredIpCopy() const {
        std::lock_guard<std::mutex> lock(stateMu);
        return preferredIp;
    }

    void SetPreferredIpValue(const std::string& ip) {
        std::lock_guard<std::mutex> lock(stateMu);
        preferredIp = ip;
    }

    std::vector<NetworkEndpoint> GetOrderedEndpoints() const {
        return OrderEndpointsWithPreferred(EnumerateNetworkEndpoints(), GetPreferredIpCopy());
    }

    std::string GetPinCopy() const {
        std::lock_guard<std::mutex> lock(stateMu);
        return pin;
    }

    void SetPinValue(const std::string& p) {
        std::lock_guard<std::mutex> lock(stateMu);
        pin = p;
    }

    static bool IsAndroidCompanionOrigin(const HttpRequest& req) noexcept {
        constexpr std::string_view kOrigin = "https://nrfw.local";
        const std::string_view origin = TrimAscii(req.GetHeader("origin"));
        if (StartsWithIgnoreCaseAscii(origin, kOrigin)) {
            if (origin.size() == kOrigin.size() || origin[kOrigin.size()] == '/' || origin[kOrigin.size()] == ':') {
                return true;
            }
        }
        const std::string_view referer = TrimAscii(req.GetHeader("referer"));
        if (StartsWithIgnoreCaseAscii(referer, kOrigin)) {
            if (referer.size() == kOrigin.size() || referer[kOrigin.size()] == '/' || referer[kOrigin.size()] == ':') {
                return true;
            }
        }
        return false;
    }

    bool CheckClientVersion(const HttpRequest& req, std::string& outErrorJson) const {
        std::string rawClientVer(TrimAscii(req.GetHeader("x-nrfw-client-version")));
        if (rawClientVer.empty()) {
            rawClientVer = std::string(TrimAscii(GetQueryParam(req.query, "clientVersion")));
        }
        std::string clientKind(TrimAscii(req.GetHeader("x-nrfw-client-kind")));
        if (clientKind.empty()) {
            clientKind = std::string(TrimAscii(GetQueryParam(req.query, "clientKind")));
        }
        const bool hasClientVer = !rawClientVer.empty();
        const bool isMobileClient = IsAndroidCompanionOrigin(req) ||
            IEqualsAscii(clientKind, "android-companion") ||
            IEqualsAscii(clientKind, "mobile-web");
        if (!hasClientVer && !isMobileClient) {
            return true;
        }
        const std::string normClient = NormalizeVersionAscii(rawClientVer);
        const std::string normServer = NormalizeVersionAscii(WidePtrToUtf8(kTrainerVersion));
        if (!normClient.empty() && IEqualsAscii(normClient, normServer)) {
            return true;
        }
        const char* outdatedSide = "unknown";
        if (normClient.empty()) {
            outdatedSide = "mobile";
        } else {
            const int cmp = UpdateManager::CompareSemVer(
                Utf8ToWideLocal(normClient), Utf8ToWideLocal(normServer));
            if (cmp < 0) outdatedSide = "mobile";
            else if (cmp > 0) outdatedSide = "trainer";
            else outdatedSide = "unknown";
        }
        const bool en = englishUi.load(std::memory_order_relaxed);
        std::string msg;
        if (std::strcmp(outdatedSide, "mobile") == 0 && normClient.empty()) {
            msg = en
                ? "Mobile companion is outdated for PC trainer (v" + normServer + "). Upgrade the mobile app to v" + normServer + "."
                : "手机伴侣版本过旧，与 PC 修改器 (v" + normServer + ") 不匹配，无法使用。请升级手机端 APK 至 v" + normServer + "。";
        } else if (std::strcmp(outdatedSide, "mobile") == 0) {
            msg = en
                ? "Version mismatch: mobile (v" + normClient + ") is older than trainer (v" + normServer + "). Upgrade mobile to v" + normServer + "."
                : "版本不匹配：手机端 (v" + normClient + ") 低于修改器 (v" + normServer + ")，无法使用。请升级手机端至 v" + normServer + "。";
        } else if (std::strcmp(outdatedSide, "trainer") == 0) {
            msg = en
                ? "Version mismatch: trainer (v" + normServer + ") is older than mobile (v" + normClient + "). Upgrade the PC trainer to v" + normClient + "."
                : "版本不匹配：修改器 (v" + normServer + ") 低于手机端 (v" + normClient + ")，无法使用。请升级电脑端修改器至 v" + normClient + "。";
        } else {
            msg = en
                ? "Version mismatch (mobile: " + normClient + " / trainer: v" + normServer + "). Update both sides to the same latest version."
                : "版本不匹配（手机端: " + normClient + " / 修改器: v" + normServer + "），请将两端更新至相同最新版。";
        }
        outErrorJson.clear();
        outErrorJson.reserve(320);
        outErrorJson += "{\"ok\":false,\"error\":\"version_mismatch\",\"clientVersion\":";
        AppendJsonEscaped(outErrorJson, normClient);
        outErrorJson += ",\"serverVersion\":";
        AppendJsonEscaped(outErrorJson, normServer);
        outErrorJson += ",\"outdatedSide\":";
        AppendJsonEscaped(outErrorJson, outdatedSide);
        outErrorJson += ",\"message\":";
        AppendJsonEscaped(outErrorJson, msg);
        outErrorJson.push_back('}');
        return false;
    }

    bool CheckRequestPin(const HttpRequest& req) const {
        const std::string expected = GetPinCopy();
        if (expected.empty()) {
            return true;
        }
        const std::string_view hdrPin = req.GetHeader("x-nrfw-pin");
        if (!hdrPin.empty() && ConstantTimeEquals(TrimAscii(hdrPin), expected)) {
            return true;
        }
        const std::string_view auth = req.GetHeader("authorization");
        if (auth.size() > 7 && IEqualsAscii(auth.substr(0, 7), "bearer ")) {
            const std::string_view token = TrimAscii(auth.substr(7));
            if (ConstantTimeEquals(token, expected)) {
                return true;
            }
        }
        const std::string qPin = GetQueryParam(req.query, "pin");
        if (!qPin.empty() && ConstantTimeEquals(qPin, expected)) {
            return true;
        }
        return false;
    }

    void RegisterClientSocket(SOCKET s) {
        std::lock_guard<std::mutex> lock(clientsMu);
        activeSockets.push_back(s);
    }

    void UnregisterClientSocket(SOCKET s) {
        std::lock_guard<std::mutex> lock(clientsMu);
        auto it = std::find(activeSockets.begin(), activeSockets.end(), s);
        if (it != activeSockets.end()) {
            activeSockets.erase(it);
        }
    }

    void ShutdownClientSockets() {
        // Each worker owns the close. Closing here too could close a reused handle.
        std::lock_guard<std::mutex> lock(clientsMu);
        for (SOCKET s : activeSockets) {
            ::shutdown(s, SD_BOTH);
        }
    }

    bool ReadHttpRequest(SOCKET s, HttpRequest& req, int& outErrStatus, const char*& outErrReason) const {
        outErrStatus = 400;
        outErrReason = "Bad Request";

        std::string buf;
        buf.reserve(2048);
        size_t headerEnd = std::string::npos;

        while (headerEnd == std::string::npos) {
            if (stop.load(std::memory_order_relaxed)) {
                return false;
            }
            char tmp[2048];
            const int n = ::recv(s, tmp, sizeof(tmp), 0);
            if (n <= 0) {
                return false;
            }
            buf.append(tmp, static_cast<size_t>(n));
            headerEnd = buf.find("\r\n\r\n");
            if (headerEnd == std::string::npos && buf.size() > kMaxHeaderBytes) {
                outErrStatus = 431;
                outErrReason = "Request Header Fields Too Large";
                return false;
            }
        }
        if (headerEnd > kMaxHeaderBytes) {
            outErrStatus = 431;
            outErrReason = "Request Header Fields Too Large";
            return false;
        }

        const std::string_view headerBlock(buf.data(), headerEnd);
        const size_t firstLineEnd = headerBlock.find("\r\n");
        const std::string_view requestLine = (firstLineEnd == std::string_view::npos)
                                                 ? headerBlock
                                                 : headerBlock.substr(0, firstLineEnd);

        const size_t sp1 = requestLine.find(' ');
        if (sp1 == std::string_view::npos) {
            return false;
        }
        const size_t sp2 = requestLine.find(' ', sp1 + 1);
        if (sp2 == std::string_view::npos) {
            return false;
        }
        req.method.assign(requestLine.substr(0, sp1));
        req.rawTarget.assign(requestLine.substr(sp1 + 1, sp2 - sp1 - 1));

        // Parse headers
        if (firstLineEnd != std::string_view::npos) {
            size_t pos = firstLineEnd + 2;
            while (pos < headerBlock.size()) {
                const size_t eol = headerBlock.find("\r\n", pos);
                const std::string_view line = (eol == std::string_view::npos)
                                                  ? headerBlock.substr(pos)
                                                  : headerBlock.substr(pos, eol - pos);
                const size_t colon = line.find(':');
                if (colon != std::string_view::npos) {
                    std::string name = ToLowerAscii(TrimAscii(line.substr(0, colon)));
                    std::string val(TrimAscii(line.substr(colon + 1)));
                    req.headers.emplace_back(std::move(name), std::move(val));
                }
                if (eol == std::string_view::npos) {
                    break;
                }
                pos = eol + 2;
            }
        }

        // Split target into path + query and validate against traversal
        if (req.rawTarget == "*" && req.method == "OPTIONS") {
            req.path = "*";
            req.query.clear();
        } else {
            const size_t qPos = req.rawTarget.find('?');
            const std::string_view rawPath = (qPos == std::string_view::npos)
                                                 ? std::string_view(req.rawTarget)
                                                 : std::string_view(req.rawTarget).substr(0, qPos);
            if (qPos != std::string_view::npos) {
                req.query.assign(std::string_view(req.rawTarget).substr(qPos + 1));
            }
            if (rawPath.find("..") != std::string_view::npos ||
                rawPath.find('\\') != std::string_view::npos) {
                outErrStatus = 400;
                outErrReason = "Bad Request";
                return false;
            }
            std::string decodedPath;
            if (!UrlDecode(rawPath, decodedPath) || !IsSafeUrlPath(decodedPath)) {
                outErrStatus = 400;
                outErrReason = "Bad Request";
                return false;
            }
            req.path = std::move(decodedPath);
        }

        // Read optional body via Content-Length
        size_t contentLength = 0;
        const std::string_view clHdr = req.GetHeader("content-length");
        if (!clHdr.empty()) {
            const std::string_view trimmed = TrimAscii(clHdr);
            int64_t parsed = -1;
            if (!ParseInt64Token(trimmed, parsed) || parsed < 0) {
                outErrStatus = 400;
                outErrReason = "Bad Request";
                return false;
            }
            if (static_cast<uint64_t>(parsed) > kMaxBodyBytes) {
                outErrStatus = 413;
                outErrReason = "Payload Too Large";
                return false;
            }
            contentLength = static_cast<size_t>(parsed);
        }

        const size_t bodyStart = headerEnd + 4;
        if (buf.size() > bodyStart) {
            req.body.assign(buf.data() + bodyStart, buf.size() - bodyStart);
        }
        if (req.body.size() > contentLength) {
            req.body.resize(contentLength);
        }
        while (req.body.size() < contentLength) {
            if (stop.load(std::memory_order_relaxed)) {
                return false;
            }
            char tmp[4096];
            const size_t remain = contentLength - req.body.size();
            const int toRead = static_cast<int>(std::min<size_t>(remain, sizeof(tmp)));
            const int n = ::recv(s, tmp, toRead, 0);
            if (n <= 0) {
                return false;
            }
            req.body.append(tmp, static_cast<size_t>(n));
        }

        return true;
    }

    void HandleSse(SOCKET s) {
        std::string hdr;
        hdr.reserve(384);
        hdr += "HTTP/1.1 200 OK\r\n";
        hdr += "Content-Type: text/event-stream; charset=utf-8\r\n";
        hdr += "Cache-Control: no-cache\r\n";
        hdr += "Connection: keep-alive\r\n";
        hdr += "X-Accel-Buffering: no\r\n";
        AppendCorsHeaders(hdr);
        hdr += "\r\n";
        if (!SendAll(s, hdr)) {
            return;
        }

        auto sendEvent = [&](const char* eventName, const std::string& json) -> bool {
            std::string frame;
            frame.reserve(json.size() + 32);
            frame += "event: ";
            frame += eventName;
            frame += "\ndata: ";
            frame += json;
            frame += "\n\n";
            return SendAll(s, frame);
        };

        uint64_t lastSnapSeq = engine ? engine->GetSnapshotSeq() : 0;
        LiveSnapshot snap = engine ? engine->GetSnapshot() : LiveSnapshot{};
        uint64_t lastBagRev = snap.bagRevision;
        uint64_t lastShortRev = snap.shortcutsRevision;
        uint64_t lastShortScanSeq = snap.shortcutsScanSeq;
        uint64_t lastWhispersRev = snap.whispersRevision;
        uint64_t lastWorldRev = snap.worldRevision;
        uint64_t lastAction = snap.lastActionSeq;
        int32_t lastFinleySpot = snap.finley.activeSpotIndex;
        size_t lastFinleyOffers = snap.finley.offers.size();

        if (!sendEvent("snapshot", SerializeSnapshot(snap, true))) {
            return;
        }

        auto lastPing = std::chrono::steady_clock::now();
        auto lastSend = lastPing;
        auto lastPoseSend = lastPing;
        float lastPoseX = snap.heroPosX;
        float lastPoseY = snap.heroPosY;
        float lastPoseZ = snap.heroPosZ;
        float lastPoseYaw = snap.heroYaw;
        bool lastPoseValid = snap.heroPosValid;
        bool lastPoseYawValid = snap.heroYawValid;
        while (!stop.load(std::memory_order_relaxed)) {
            const auto beforeWait = std::chrono::steady_clock::now();
            const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(beforeWait - lastSend).count();
            const auto poseElapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(beforeWait - lastPoseSend).count();
            const int targetWaitMs = (snap.inWorld && snap.heroPosValid) ? kSsePoseIntervalMs : kSseIntervalMs;
            const auto minElapsed = (snap.inWorld && snap.heroPosValid)
                                        ? std::min(elapsedMs, poseElapsedMs)
                                        : elapsedMs;
            const uint32_t waitMs = (minElapsed >= targetWaitMs)
                                        ? 1u
                                        : static_cast<uint32_t>(targetWaitMs - minElapsed);
            if (engine) {
                lastSnapSeq = engine->WaitForSnapshotSeq(lastSnapSeq, waitMs);
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(waitMs));
            }
            if (stop.load(std::memory_order_relaxed)) {
                break;
            }

            LiveSnapshot candidate = engine ? engine->GetSnapshot() : LiveSnapshot{};
            // Co-op rewards need not change the bag or originate in this trainer.
            const bool progressChanged = snap.activeClassId != candidate.activeClassId ||
                snap.classInsights != candidate.classInsights || snap.hasRecipeProgress != candidate.hasRecipeProgress ||
                snap.learnedRecipeCount != candidate.learnedRecipeCount || snap.playerCount != candidate.playerCount ||
                snap.rosterPending != candidate.rosterPending || snap.gold != candidate.gold ||
                snap.crucibleCurrency != candidate.crucibleCurrency ||
                snap.activeHandIndex != candidate.activeHandIndex ||
                snap.activeOffhandIndex != candidate.activeOffhandIndex ||
                snap.equippedCores != candidate.equippedCores ||
                snap.utilityRunes != candidate.utilityRunes ||
                snap.classTraits != candidate.classTraits;
            const bool capabilityChanged = snap.inWorld != candidate.inWorld ||
                snap.writeAllowed != candidate.writeAllowed ||
                snap.realmWriteAllowed != candidate.realmWriteAllowed ||
                snap.accessMode != candidate.accessMode ||
                snap.riskModeActive != candidate.riskModeActive ||
                snap.readOnlyForced != candidate.readOnlyForced ||
                snap.shortcutBridgeReady != candidate.shortcutBridgeReady ||
                snap.loadoutsAvailable != candidate.loadoutsAvailable ||
                snap.inCombat != candidate.inCombat;
            const bool fullSnapshotNeeded = progressChanged || capabilityChanged ||
                candidate.bagRevision != lastBagRev || candidate.shortcutsRevision != lastShortRev ||
                candidate.shortcutsScanSeq != lastShortScanSeq ||
                candidate.whispersRevision != lastWhispersRev || candidate.worldRevision != lastWorldRev ||
                candidate.lastActionSeq != lastAction ||
                candidate.finley.state != snap.finley.state ||
                candidate.finley.activeSpotIndex != lastFinleySpot ||
                candidate.finley.offers.size() != lastFinleyOffers;

            const auto now = std::chrono::steady_clock::now();
            const auto sinceLastSendMs = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastSend).count();
            const auto sinceLastPoseMs = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastPoseSend).count();
            const bool poseChanged = candidate.inWorld && candidate.heroPosValid && (
                !lastPoseValid ||
                candidate.heroYawValid != lastPoseYawValid ||
                std::fabs(candidate.heroPosX - lastPoseX) > 0.015f ||
                std::fabs(candidate.heroPosY - lastPoseY) > 0.05f ||
                std::fabs(candidate.heroPosZ - lastPoseZ) > 0.015f ||
                std::fabs(candidate.heroYaw - lastPoseYaw) > 0.015f);
            if (fullSnapshotNeeded) {
                snap = std::move(candidate);
                lastAction = snap.lastActionSeq;
                lastBagRev = snap.bagRevision;
                lastShortRev = snap.shortcutsRevision;
                lastShortScanSeq = snap.shortcutsScanSeq;
                lastWhispersRev = snap.whispersRevision;
                lastWorldRev = snap.worldRevision;
                lastFinleySpot = snap.finley.activeSpotIndex;
                lastFinleyOffers = snap.finley.offers.size();
                lastSend = now;
                lastPoseSend = now;
                lastPoseX = snap.heroPosX;
                lastPoseY = snap.heroPosY;
                lastPoseZ = snap.heroPosZ;
                lastPoseYaw = snap.heroYaw;
                lastPoseValid = snap.heroPosValid;
                lastPoseYawValid = snap.heroYawValid;
                if (!sendEvent("snapshot", SerializeSnapshot(snap, true))) {
                    break;
                }
            } else if (sinceLastSendMs >= kSseIntervalMs) {
                snap = std::move(candidate);
                lastSend = now;
                lastPoseSend = now;
                lastPoseX = snap.heroPosX;
                lastPoseY = snap.heroPosY;
                lastPoseZ = snap.heroPosZ;
                lastPoseYaw = snap.heroYaw;
                lastPoseValid = snap.heroPosValid;
                lastPoseYawValid = snap.heroYawValid;
                if (!sendEvent("vitals", SerializeSnapshot(snap, false))) {
                    break;
                }
            } else if (poseChanged && sinceLastPoseMs >= kSsePoseIntervalMs) {
                lastPoseSend = now;
                lastPoseX = candidate.heroPosX;
                lastPoseY = candidate.heroPosY;
                lastPoseZ = candidate.heroPosZ;
                lastPoseYaw = candidate.heroYaw;
                lastPoseValid = candidate.heroPosValid;
                lastPoseYawValid = candidate.heroYawValid;
                if (!sendEvent("pose", SerializePose(candidate))) {
                    break;
                }
            }

            if (std::chrono::duration_cast<std::chrono::milliseconds>(now - lastPing).count() >= kSsePingEveryMs) {
                lastPing = now;
                if (!SendAll(s, ": ping\n\n")) {
                    break;
                }
            }
        }
    }

    static void SendRedirect302(SOCKET s, const std::string& location) noexcept {
        std::string hdr;
        hdr.reserve(256);
        hdr += "HTTP/1.1 302 Found\r\nLocation: ";
        hdr += location;
        hdr += "\r\nContent-Length: 0\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n";
        SendAll(s, hdr);
    }

    static std::string SanitizeQueryForRedirect(std::string_view q) {
        std::string out;
        out.reserve(q.size());
        for (unsigned char c : q) {
            if (c >= 0x21u && c <= 0x7Eu) {
                out.push_back(static_cast<char>(c));
            }
        }
        return out;
    }

    void HandleStatic(SOCKET s, const HttpRequest& req) {
        if (req.path == "/pc" || req.path == "/mobile" || req.path == "/forge") {
            std::string location = req.path;
            location.push_back('/');
            if (!req.query.empty()) {
                const std::string safeQ = SanitizeQueryForRedirect(req.query);
                if (!safeQ.empty()) {
                    location.push_back('?');
                    location += safeQ;
                }
            }
            SendRedirect302(s, location);
            return;
        }

        std::string lookup;
        if (req.path == "/pc/") {
            lookup = "pc/index.html";
        } else if (req.path == "/mobile/") {
            lookup = "mobile/index.html";
        } else if (req.path == "/forge/") {
            lookup = "forge/index.html";
        } else if (!req.path.empty() && req.path.front() == '/') {
            lookup = req.path.substr(1);
        }

        const WebAssetView view = webAssets.Find(lookup);
        if (!view.valid()) {
            if (req.path == "/favicon.ico") {
                const WebAssetView fav = webAssets.Find("icons/icon-192.png");
                if (fav.valid()) {
                    SendHttpResponse(s, 200, "OK", fav.contentType,
                                     reinterpret_cast<const char*>(fav.data), fav.size, false,
                                     "Cache-Control: public, max-age=86400\r\n");
                    return;
                }
                const uint8_t* pngData = nullptr;
                uint32_t pngSize = 0;
                if (npak.GetPng(GetUiSpriteAssetIndex(UiSprite::IconIchor), pngData, pngSize)) {
                    SendHttpResponse(s, 200, "OK", "image/png",
                                     reinterpret_cast<const char*>(pngData), pngSize, false,
                                     "Cache-Control: public, max-age=86400\r\n");
                } else {
                    SendHttpResponse(s, 204, "No Content", nullptr, nullptr, 0, false,
                                     "Cache-Control: public, max-age=86400\r\n");
                }
                return;
            }
            const char* msg = "Not Found";
            SendHttpResponse(s, 404, "Not Found", "text/plain; charset=utf-8",
                             msg, std::strlen(msg), false, "Cache-Control: no-store\r\n");
            return;
        }

        const bool isAudio = (std::strstr(view.contentType, "audio/") != nullptr);
        const char* cacheHdr = isAudio ? "Cache-Control: public, max-age=86400\r\n"
                                       : "Cache-Control: no-cache\r\n";
        SendHttpResponse(s, 200, "OK", view.contentType,
                         reinterpret_cast<const char*>(view.data), view.size, isAudio, cacheHdr);
    }

    void HandleApiAssets(SOCKET s, const HttpRequest& req) {
        if (req.path == "/api/assets/sprites.json") {
            std::call_once(spritesOnce, [this]() {
                spritesJson = BuildSpritesManifestJson(npak.entryCount);
            });
            SendHttpResponse(s, 200, "OK", "application/json; charset=utf-8",
                             spritesJson.data(), spritesJson.size(), true,
                             "Cache-Control: public, max-age=3600\r\n");
            return;
        }

        const std::string_view itemPrefix = "/api/assets/item/";
        if (req.path.size() > itemPrefix.size() &&
            std::string_view(req.path).substr(0, itemPrefix.size()) == itemPrefix) {
            std::string_view guidStr = std::string_view(req.path).substr(itemPrefix.size());
            if (guidStr.size() > 4 && IEqualsAscii(guidStr.substr(guidStr.size() - 4), ".png")) {
                guidStr.remove_suffix(4);
            }
            int64_t guid = 0;
            if (!ParseInt64Token(guidStr, guid) || guid == 0) {
                SendJsonError(s, 400, "Bad Request", "invalid_item_guid");
                return;
            }
            const int32_t idx = FindItemIconAssetIndex(guid);
            if (idx < 0) {
                SendJsonError(s, 404, "Not Found", "asset_not_found");
                return;
            }
            const uint8_t* pngData = nullptr;
            uint32_t pngSize = 0;
            if (!npak.GetPng(static_cast<uint32_t>(idx), pngData, pngSize)) {
                SendJsonError(s, 404, "Not Found", "asset_not_found");
                return;
            }
            SendHttpResponse(s, 200, "OK", "image/png",
                             reinterpret_cast<const char*>(pngData), pngSize, true,
                             "Cache-Control: public, max-age=31536000, immutable\r\n");
            return;
        }

        const std::string_view prefix = "/api/assets/";
        if (req.path.size() < prefix.size() || std::string_view(req.path).substr(0, prefix.size()) != prefix) {
            SendJsonError(s, 404, "Not Found", "asset_not_found");
            return;
        }
        std::string_view rest = std::string_view(req.path).substr(prefix.size());
        if (rest.size() <= 4 || rest.substr(rest.size() - 4) != ".png") {
            SendJsonError(s, 404, "Not Found", "asset_not_found");
            return;
        }
        rest.remove_suffix(4);
        int64_t idx = -1;
        if (!ParseInt64Token(rest, idx) || idx < 0 || idx > 0x7FFFFFFFLL) {
            SendJsonError(s, 400, "Bad Request", "invalid_asset_index");
            return;
        }
        const uint8_t* pngData = nullptr;
        uint32_t pngSize = 0;
        if (!npak.GetPng(static_cast<uint32_t>(idx), pngData, pngSize)) {
            SendJsonError(s, 404, "Not Found", "asset_not_found");
            return;
        }
        SendHttpResponse(s, 200, "OK", "image/png",
                         reinterpret_cast<const char*>(pngData), pngSize, true,
                         "Cache-Control: public, max-age=31536000, immutable\r\n");
    }

    void HandleApiAssetByName(SOCKET s, const HttpRequest& req) {
        const std::string_view prefix = "/api/asset/";
        if (req.path.size() < prefix.size() || std::string_view(req.path).substr(0, prefix.size()) != prefix) {
            SendJsonError(s, 404, "Not Found", "asset_not_found");
            return;
        }
        std::string_view name = std::string_view(req.path).substr(prefix.size());
        if (name.size() > 4 && IEqualsAscii(name.substr(name.size() - 4), ".png")) {
            name.remove_suffix(4);
        }
        const int32_t idx = FindSpriteAssetIndexByName(name);
        if (idx < 0) {
            SendJsonError(s, 404, "Not Found", "asset_not_found");
            return;
        }
        const uint8_t* pngData = nullptr;
        uint32_t pngSize = 0;
        if (!npak.GetPng(static_cast<uint32_t>(idx), pngData, pngSize)) {
            SendJsonError(s, 404, "Not Found", "asset_not_found");
            return;
        }
        SendHttpResponse(s, 200, "OK", "image/png",
                         reinterpret_cast<const char*>(pngData), pngSize, true,
                         "Cache-Control: public, max-age=86400, immutable\r\n");
    }

    void HandleApiInfo(SOCKET s, const HttpRequest& req) {
        const auto endpoints = GetOrderedEndpoints();
        const std::string expectedPin = GetPinCopy();
        const bool pinRequired = !expectedPin.empty();
        const bool pinValid = CheckRequestPin(req);
        const std::string device = DetectDevice(req);
        const bool demoMode = engine ? engine->IsDemoMode() : false;
        const LiveSnapshot snap = engine ? engine->GetSnapshot() : LiveSnapshot{};

        std::string out;
        out.reserve(2048);
        out += "{\"version\":";
        AppendJsonWidePtr(out, kTrainerVersion);
        out += ",\"author\":";
        AppendJsonEscaped(out, moonknight_venompool::provenance::kAuthorDisplayA);
        out += ",\"freewareNoticeZh\":";
        AppendJsonWidePtr(out, moonknight_venompool::provenance::kFreewareBannerZh);
        out += ",\"freewareNoticeEn\":";
        AppendJsonWidePtr(out, moonknight_venompool::provenance::kFreewareBannerEn);
        out += ",\"hostName\":";
        AppendJsonEscaped(out, hostName);
        out += ",\"port\":";
        AppendJsonU64(out, port.load(std::memory_order_relaxed));
        out += ",\"lanIps\":[";
        for (size_t i = 0; i < endpoints.size(); ++i) {
            if (i > 0) out.push_back(',');
            AppendJsonEscaped(out, endpoints[i].ip);
        }
        out += "],\"endpoints\":[";
        for (size_t i = 0; i < endpoints.size(); ++i) {
            if (i > 0) out.push_back(',');
            out += "{\"ip\":";
            AppendJsonEscaped(out, endpoints[i].ip);
            out += ",\"adapterName\":";
            AppendJsonEscaped(out, endpoints[i].adapterName);
            out += ",\"kind\":";
            AppendJsonEscaped(out, endpoints[i].kind);
            out.push_back('}');
        }
        out += "],\"mdnsService\":";
        AppendJsonEscaped(out, kMdnsServiceType);
        out += ",\"discoveryMode\":\"mdns\"";
        out += ",\"requireVersionMatch\":true";
        out += ",\"pinRequired\":";
        AppendJsonBool(out, pinRequired);
        out += ",\"pinValid\":";
        AppendJsonBool(out, pinValid);
        out += ",\"defaultLang\":";
        AppendJsonEscaped(out, englishUi.load(std::memory_order_relaxed) ? "en" : "zh");
        out += ",\"detectedDevice\":";
        AppendJsonEscaped(out, device);
        out += ",\"demoMode\":";
        AppendJsonBool(out, demoMode);
        out += ",\"capabilities\":";
        AppendCapabilitiesObjectJson(out, snap);
        out.push_back('}');
        SendJson(s, 200, "OK", out);
    }

    static void AppendCapabilitiesObjectJson(std::string& out, const LiveSnapshot& snap) {
        out += "{\"freeUpgradesAvailable\":";
        AppendJsonBool(out, snap.freeUpgradesAvailable);
        out += ",\"freeUpgradesUnsupportedBuild\":";
        AppendJsonBool(out, snap.freeUpgradesUnsupportedBuild);
        out += ",\"finleyCanRestock\":";
        AppendJsonBool(out, snap.finley.canRestock);
        out += ",\"finleyCanRelocate\":";
        AppendJsonBool(out, snap.finley.canRelocate);
        out += ",\"finleyCanTeleportTo\":";
        AppendJsonBool(out, snap.finley.canTeleportTo);
        out += ",\"whispersCanUnlockAll\":";
        AppendJsonBool(out, snap.whispersCanUnlockAll);
        out += ",\"whispersCanTeleport\":";
        AppendJsonBool(out, snap.whispersCanTeleport);
        out += ",\"danosCanInstantFinish\":";
        AppendJsonBool(out, snap.danosCanInstantFinish);
        out += ",\"pestilenceCanCleanse\":";
        AppendJsonBool(out, snap.pestilence.cleanseAvailable);
        out += ",\"vendorsCanRestock\":";
        AppendJsonBool(out, snap.vendorsCanRestock);
        out += ",\"realmTimeWritable\":";
        AppendJsonBool(out, snap.realmTime.writable);
        out += ",\"weatherWritable\":";
        AppendJsonBool(out, snap.weather.writable);
        out += ",\"loadoutsAvailable\":";
        AppendJsonBool(out, snap.loadoutsAvailable);
        out += ",\"loadouts\":";
        AppendJsonBool(out, snap.loadoutsAvailable);
        out += ",\"diagnosticsLog\":true";
        out += ",\"spriteCount\":";
        AppendJsonU64(out, static_cast<size_t>(UiSprite::Count));
        out += ",\"qol\":{\"infinitePoise\":";
        AppendJsonBool(out, snap.qol.infinitePoiseAvailable);
        out += ",\"ignoreItemReqs\":";
        AppendJsonBool(out, snap.qol.ignoreItemReqsAvailable);
        out += ",\"ignoreTraitReqs\":";
        AppendJsonBool(out, snap.qol.ignoreTraitReqsAvailable);
        out += ",\"keepItemsOnDeath\":";
        AppendJsonBool(out, snap.qol.keepItemsOnDeathAvailable);
        out += ",\"forceTornDrops\":";
        AppendJsonBool(out, snap.qol.forceTornDropsAvailable);
        out += ",\"losslessFishing\":";
        AppendJsonBool(out, snap.qol.losslessFishingAvailable);
        out += ",\"rareOnlyFishing\":";
        AppendJsonBool(out, snap.qol.rareOnlyFishingAvailable);
        out += ",\"instagib\":";
        AppendJsonBool(out, snap.qol.instagibAvailable);
        out += ",\"weightless\":";
        AppendJsonBool(out, snap.qol.weightlessAvailable);
        out += ",\"speedMult\":";
        AppendJsonBool(out, snap.qol.speedMultAvailable);
        out += ",\"noFallDamage\":";
        AppendJsonBool(out, snap.qol.noFallDamageAvailable);
        out += ",\"parryWindow\":";
        AppendJsonBool(out, snap.qol.parryWindowAvailable);
        out += ",\"gatherDrop\":";
        AppendJsonBool(out, snap.qol.gatherDropAvailable);
        out += ",\"expMultiplier\":";
        AppendJsonBool(out, snap.qol.expMultiplierAvailable);
        out += ",\"insightMultiplier\":";
        AppendJsonBool(out, snap.qol.insightMultiplierAvailable);
        out += "}}";
    }

    void HandleApiCapabilities(SOCKET s) {
        const LiveSnapshot snap = engine ? engine->GetSnapshot() : LiveSnapshot{};
        std::string out;
        out.reserve(512);
        out += "{\"ok\":true,\"demoMode\":";
        AppendJsonBool(out, engine ? engine->IsDemoMode() : snap.demoMode);
        out += ",\"loadouts\":";
        AppendJsonBool(out, snap.loadoutsAvailable);
        out += ",\"diagnosticsLog\":true";
        out += ",\"capabilities\":";
        AppendCapabilitiesObjectJson(out, snap);
        out.push_back('}');
        SendJson(s, 200, "OK", out);
    }

    void HandleApiDiagnosticsLog(SOCKET s) {
        if (!engine) {
            SendJsonError(s, 503, "Service Unavailable", "engine_unavailable");
            return;
        }
        std::string extra;
        extra.reserve(320);
        extra += "LAN.running: ";
        extra += running.load(std::memory_order_acquire) ? "yes" : "no";
        extra += "\r\nLAN.port: " + std::to_string(port.load(std::memory_order_acquire));
        extra += "\r\nLAN.pinEnabled: ";
        extra += GetPinCopy().empty() ? "no" : "yes";
        extra += "\r\nLAN.activeClients: " + std::to_string(activeClients.load(std::memory_order_acquire));
        extra += "\r\n";
        if (updater) {
            const UpdaterSnapshot us = updater->GetSnapshot();
            const char* srcStr = (us.config.updateSource == UpdateSourcePref::GitHub) ? "github"
                               : (us.config.updateSource == UpdateSourcePref::Quark)  ? "quark" : "auto";
            const char* routeStr = (us.effectiveRoute == NetworkRoute::DirectGitHub)   ? "github"
                                 : (us.effectiveRoute == NetworkRoute::DomesticQuark)  ? "quark"
                                 : (us.effectiveRoute == NetworkRoute::Offline)        ? "offline" : "unknown";
            const std::wstring gameDir = !us.config.gameDirOverride.empty()
                ? us.config.gameDirOverride : us.detectedGameDir;
            extra += "GameDir: ";
            extra += gameDir.empty() ? std::string("(none)") : WideToUtf8(gameDir);
            extra += "\r\nUpdater.source: ";
            extra += srcStr;
            extra += "\r\nUpdater.route: ";
            extra += routeStr;
            extra += "\r\nUpdater.gameRunning: ";
            extra += us.gameRunning ? "yes" : "no";
            extra += "\r\nUpdater.trainerPhase: " + std::to_string(static_cast<unsigned>(us.trainer.phase));
            if (!us.trainer.remoteVersion.empty()) {
                extra += " remote=" + WideToUtf8(us.trainer.remoteVersion);
            }
            extra += "\r\nUpdater.zhPhase: " + std::to_string(static_cast<unsigned>(us.zhPatch.phase));
            if (!us.zhPatch.localVersion.empty()) {
                extra += " local=" + WideToUtf8(us.zhPatch.localVersion);
            }
            if (!us.zhPatch.remoteVersion.empty()) {
                extra += " remote=" + WideToUtf8(us.zhPatch.remoteVersion);
            }
            extra += "\r\n";
        }
        const std::string report = engine->BuildDiagnosticReportUtf8(extra);
        SYSTEMTIME st{};
        GetLocalTime(&st);
        char hdr[320]{};
        std::snprintf(
            hdr, sizeof(hdr),
            "Content-Disposition: attachment; filename=\"nrfw_diag_%04u%02u%02u_%02u%02u%02u.log\"\r\n"
            "Access-Control-Expose-Headers: Content-Disposition\r\n"
            "Cache-Control: no-store\r\n"
            "X-Content-Type-Options: nosniff\r\n",
            static_cast<unsigned>(st.wYear), static_cast<unsigned>(st.wMonth), static_cast<unsigned>(st.wDay),
            static_cast<unsigned>(st.wHour), static_cast<unsigned>(st.wMinute), static_cast<unsigned>(st.wSecond));
        SendHttpResponse(s, 200, "OK", "text/plain; charset=utf-8",
                         report.data(), report.size(), true, hdr);
    }

    static bool ParseQolField(const std::string& key, const JsonValue& value, QolPatch& patch) {
        if (key == "speedMultiplier") {
            double speed = 0;
            if (patch.speedMultiplier || (value.type != JsonValue::Type::Number && value.type != JsonValue::Type::String) ||
                !ParseDoubleToken(value.strVal, speed)) return false;
            patch.speedMultiplier = static_cast<float>(std::clamp(speed, 1.0, 2.5));
            return true;
        }
        if (key == "parryWindowMultiplier") {
            double mult = 1.0;
            if (patch.parryWindowMultiplier || (value.type != JsonValue::Type::Number && value.type != JsonValue::Type::String) ||
                !ParseDoubleToken(value.strVal, mult)) return false;
            float clamped = static_cast<float>(std::clamp(mult, 1.0, 3.0));
            if (clamped < 1.005f) clamped = 1.0f;
            patch.parryWindowMultiplier = clamped;
            return true;
        }
        if (key == "gatherDropMultiplier") {
            int64_t mult = 1;
            if (patch.gatherDropMultiplier || (value.type != JsonValue::Type::Number && value.type != JsonValue::Type::String) ||
                !ParseInt64Token(value.strVal, mult)) return false;
            patch.gatherDropMultiplier = static_cast<int32_t>(std::clamp<int64_t>(
                mult, kMinGatherDropMultiplier, kMaxGatherDropMultiplier));
            return true;
        }
        if (key == "expMultiplier") {
            double mult = 1.0;
            if (patch.expMultiplier || (value.type != JsonValue::Type::Number && value.type != JsonValue::Type::String) ||
                !ParseDoubleToken(value.strVal, mult)) return false;
            patch.expMultiplier = SnapProgressionMultiplier(mult);
            return true;
        }
        if (key == "insightMultiplier") {
            double mult = 1.0;
            if (patch.insightMultiplier || (value.type != JsonValue::Type::Number && value.type != JsonValue::Type::String) ||
                !ParseDoubleToken(value.strVal, mult)) return false;
            patch.insightMultiplier = SnapProgressionMultiplier(mult);
            return true;
        }
        if (value.type != JsonValue::Type::Bool) return false;
        std::optional<bool>* field = nullptr;
        if (key == "infinitePoise") field = &patch.infinitePoise;
        else if (key == "ignoreItemReqs") field = &patch.ignoreItemReqs;
        else if (key == "ignoreTraitReqs") field = &patch.ignoreTraitReqs;
        else if (key == "keepItemsOnDeath") field = &patch.keepItemsOnDeath;
        else if (key == "forceTornDrops") field = &patch.forceTornDrops;
        else if (key == "losslessFishing") field = &patch.losslessFishing;
        else if (key == "rareOnlyFishing") field = &patch.rareOnlyFishing;
        else if (key == "instagib") field = &patch.instagib;
        else if (key == "weightless") field = &patch.weightless;
        else if (key == "noFallDamage") field = &patch.noFallDamage;
        else if (key == "speedMultEnabled") field = &patch.speedMultEnabled;
        if (!field || field->has_value()) return false;
        *field = value.boolVal;
        return true;
    }

    void HandleApiPost(SOCKET s, const HttpRequest& req) {
        std::string versionErrJson;
        if (!CheckClientVersion(req, versionErrJson)) {
            SendJson(s, 426, "Upgrade Required", versionErrJson);
            return;
        }
        const std::string_view path = req.path;
        const bool needsEngine =
            path != "/api/updater/check" &&
            path != "/api/updater/source" &&
            path != "/api/updater/apply-trainer" &&
            path != "/api/updater/apply-zh" &&
            path != "/api/updater/cancel-zh" &&
            path != "/api/updater/game-dir" &&
            path != "/api/zh-patch/hot-reload" &&
            path != "/api/lang" &&
            path != "/api/presets/save" &&
            path != "/api/presets/delete" &&
            path != "/api/forge/presets" &&
            path != "/api/forge/presets/save" &&
            path != "/api/forge/presets/delete" &&
            path != "/api/loadouts/delete";
        if (!engine && needsEngine) {
            SendJsonError(s, 503, "Service Unavailable", "engine_unavailable");
            return;
        }

        JsonValue root;
        if (req.body.empty()) {
            root.type = JsonValue::Type::Object;
        } else if (!ParseJson(req.body, root) || root.type != JsonValue::Type::Object) {
            SendJsonError(s, 400, "Bad Request", "invalid_json");
            return;
        }

        uint64_t revision = 0;
        LiveSnapshot postSnap{};
        const bool editsGame = needsEngine && path != "/api/inventory/refresh" && path != "/api/shortcuts/scan" &&
            path != "/api/shortcuts/refresh" && path != "/api/whispers/refresh" &&
            path != "/api/loadouts/save" && path != "/api/loadouts/delete" &&
            path != "/api/access-mode";
        if (editsGame) {
            postSnap = engine->GetSnapshot();
            const LiveSnapshot& snap = postSnap;
            if (!snap.writeAllowed) {
                SendJsonError(s, 409, "Conflict", WideToUtf8(snap.statusMessage));
                return;
            }
            auto isPersonalQolRequest = [](const JsonValue& obj) -> bool {
                bool hasPersonal = false;
                for (const auto& [k, v] : obj.objVal) {
                    (void)v;
                    if (k == "worldRevision") continue;
                    if (k == "expMultiplier" || k == "insightMultiplier") {
                        hasPersonal = true;
                        continue;
                    }
                    return false;
                }
                return hasPersonal;
            };
            if (!snap.realmWriteAllowed && (path.starts_with("/api/world/") || path.starts_with("/api/finley/") ||
                path.starts_with("/api/whispers/") ||
                (path == "/api/qol" && !isPersonalQolRequest(root)) ||
                path == "/api/shortcuts/trigger" ||
                path == "/api/shortcuts/close" || path == "/api/loadouts/apply" ||
                (path == "/api/toggles" && root.Find("freeUpgrades")))) {
                SendJsonError(s, 409, "Conflict", englishUi.load() ? "Solo realm only" : "此操作会影响王国，仅限单人");
                return;
            }
            revision = snap.worldRevision;
            int64_t origin = 0;
            bool revisionOk = false;
            if (path == "/api/loadouts/apply") {
                const bool hasWorldRev = root.Find("worldRevision") != nullptr;
                const bool hasRev = root.Find("revision") != nullptr;
                if (hasWorldRev || hasRev) {
                    revisionOk = true;
                    if (hasWorldRev) {
                        revisionOk = revisionOk && TryGetInt64(root, "worldRevision", origin) &&
                            origin > 0 && static_cast<uint64_t>(origin) == revision;
                    }
                    if (hasRev) {
                        int64_t revVal = 0;
                        revisionOk = revisionOk && TryGetInt64(root, "revision", revVal) &&
                            revVal > 0 && static_cast<uint64_t>(revVal) == revision;
                    }
                }
            } else {
                revisionOk = TryGetInt64(root, "worldRevision", origin) &&
                    origin > 0 && static_cast<uint64_t>(origin) == revision;
            }
            // A delayed request without a revision cannot be attributed to a character.
            if (!revisionOk) {
                SendJsonError(s, 409, "Conflict", englishUi.load()
                    ? "Session changed or companion outdated. Refresh or update the companion."
                    : "会话已变化或伴侣版本过旧，请刷新页面或更新伴侣");
                return;
            }
        }

        if (path == "/api/toggles" || path == "/api/qol") {
            // A mixed or malformed request must never turn on a subset.
            TogglePatch patch{};
            size_t fields = 0;
            QolPatch qol{};
            bool hasQol = false;
            for (const auto& [key, val] : root.objVal) {
                if (key == "worldRevision") continue;
                if (ParseQolField(key, val, qol)) { hasQol = true; continue; }
                std::optional<bool>* field = nullptr;
                if (key == "lockHp") field = &patch.lockHp;
                else if (key == "lockStamina") field = &patch.lockStamina;
                else if (key == "infiniteFocus") field = &patch.infiniteFocus;
                else if (key == "invincible") field = &patch.invincible;
                else if (key == "invisible") field = &patch.invisible;
                else if (key == "infiniteDurability") field = &patch.infiniteDurability;
                else if (key == "freeUpgrades") field = &patch.freeUpgrades;
                if (path == "/api/qol" || !field || field->has_value() || val.type != JsonValue::Type::Bool) {
                    SendJsonError(s, 400, "Bad Request", "invalid_toggle");
                    return;
                }
                *field = val.boolVal;
                ++fields;
            }
            if (hasQol) patch.qol = qol;
            if (!fields && !hasQol) {
                SendJsonError(s, 400, "Bad Request", "missing_toggle");
            } else if (!postSnap.realmWriteAllowed && (patch.freeUpgrades.has_value() || (hasQol && qol.HasRealmFields()))) {
                SendJsonError(s, 409, "Conflict", englishUi.load() ? "Solo realm only" : "此操作会影响王国，仅限单人");
            } else if (patch.freeUpgrades.value_or(false) && !postSnap.freeUpgradesAvailable) {
                SendJsonError(s, 409, "Conflict", "free_upgrades_unavailable");
            } else if (!engine->SetToggles(revision, patch)) {
                SendJsonError(s, 409, "Conflict", "request_rejected");
            } else {
                // Acknowledge the UI request, never the gameplay effect. The
                // client can distinguish older queued vitals from this post.
                SendJson(s, 200, "OK", "{\"ok\":true,\"toggleRevision\":" +
                         std::to_string(engine->GetSnapshot().toggleRevision) + "}");
            }
            return;
        }

        if (path == "/api/level") {
            int32_t level = 0;
            int32_t delta = 0;
            bool ok = false;
            if (TryGetInt32(root, "level", level)) {
                level = std::clamp(level, kMinLevel, kMaxLevel);
                ok = engine->RequestSetLevel(revision, level);
            } else if (TryGetInt32(root, "delta", delta)) {
                const LiveSnapshot snap = engine->GetSnapshot();
                const int64_t next = std::clamp<int64_t>(
                    static_cast<int64_t>(snap.level) + delta, kMinLevel, kMaxLevel);
                ok = engine->RequestSetLevel(revision, static_cast<int32_t>(next));
            } else {
                SendJsonError(s, 400, "Bad Request", "missing_level_or_delta");
                return;
            }
            if (ok) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "request_rejected");
            return;
        }

        if (path == "/api/cerim-core") {
            int32_t amount = 0;
            int32_t delta = 0;
            bool unlockAll = false;
            bool ok = false;
            if (TryGetBool(root, "unlockAll", unlockAll) && unlockAll) {
                ok = engine->RequestUnlockAllCerimCores(revision);
            } else if (TryGetInt32(root, "amount", amount)) {
                amount = std::clamp(amount, 0, kMaxCerimCoreCurrency);
                ok = engine->RequestSetCerimCoreCurrency(revision, amount);
            } else if (TryGetInt32(root, "delta", delta)) {
                delta = std::clamp(delta, -kMaxCerimCoreCurrency, kMaxCerimCoreCurrency);
                ok = engine->RequestAddCerimCoreCurrency(revision, delta);
            } else {
                SendJsonError(s, 400, "Bad Request", "missing_amount_or_delta");
                return;
            }
            if (ok) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "request_rejected");
            return;
        }

        if (path == "/api/action/unlock-all-cores") {
            if (engine->RequestUnlockAllCerimCores(revision)) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "request_rejected");
            return;
        }

        if (path == "/api/classes/insight") {
            std::string mode;
            if (!TryGetString(root, "mode", mode)) {
                SendJsonError(s, 400, "Bad Request", "missing_mode");
                return;
            }
            bool ok = false;
            if (mode == "set") {
                int32_t classId = 0, points = 0;
                bool discovered = true;
                if (!TryGetInt32(root, "classId", classId) || !TryGetInt32(root, "points", points)) {
                    SendJsonError(s, 400, "Bad Request", "missing_classId_or_points");
                    return;
                }
                TryGetBool(root, "discovered", discovered);
                if (classId < 1 || classId > kMaxClassId) {
                    SendJsonError(s, 400, "Bad Request", "invalid_class_id");
                    return;
                }
                points = std::clamp(points, 0, kMaxInsightPoints);
                ok = engine->RequestSetClassInsight(revision, classId, points, discovered);
            } else if (mode == "add") {
                int32_t classId = 0, delta = 0;
                if (!TryGetInt32(root, "classId", classId) || !TryGetInt32(root, "delta", delta)) {
                    SendJsonError(s, 400, "Bad Request", "missing_classId_or_delta");
                    return;
                }
                if (classId < 1 || classId > kMaxClassId) {
                    SendJsonError(s, 400, "Bad Request", "invalid_class_id");
                    return;
                }
                delta = std::clamp(delta, -kMaxInsightPoints, kMaxInsightPoints);
                ok = engine->RequestAddClassInsight(revision, classId, delta);
            } else if (mode == "addAll") {
                int32_t delta = 0;
                if (!TryGetInt32(root, "delta", delta)) {
                    SendJsonError(s, 400, "Bad Request", "missing_delta");
                    return;
                }
                delta = std::clamp(delta, -kMaxInsightPoints, kMaxInsightPoints);
                ok = engine->RequestAddAllClassesInsight(revision, delta);
            } else if (mode == "unlockAll") {
                ok = engine->RequestUnlockAllClasses(revision);
            } else {
                SendJsonError(s, 400, "Bad Request", "invalid_mode");
                return;
            }
            if (ok) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "request_rejected");
            return;
        }

        if (path == "/api/currency/gold") {
            int64_t val = 0;
            bool ok = false;
            if (TryGetInt64(root, "deltaCopper", val)) {
                val = std::clamp<int64_t>(val, -kMaxCurrency, kMaxCurrency);
                ok = engine->RequestAddGold(revision, static_cast<int32_t>(val));
            } else if (root.Find("gold") || root.Find("silver")) {
                int64_t g = 0, sv = 0, c = 0;
                if ((root.Find("gold") && !TryGetInt64(root, "gold", g)) ||
                    (root.Find("silver") && !TryGetInt64(root, "silver", sv)) ||
                    (root.Find("copper") && !TryGetInt64(root, "copper", c))) {
                    SendJsonError(s, 400, "Bad Request", "invalid_currency");
                    return;
                }
                g = std::clamp<int64_t>(g, 0, kMaxCurrency);
                sv = std::clamp<int64_t>(sv, 0, 99999);
                c = std::clamp<int64_t>(c, 0, 99999);
                const int64_t total = std::clamp<int64_t>(
                    g * 10000LL + sv * 100LL + c, 0, kMaxCurrency);
                ok = engine->RequestSetGold(revision, static_cast<int32_t>(total));
            } else if (TryGetInt64(root, "copper", val)) {
                val = std::clamp<int64_t>(val, 0, kMaxCurrency);
                ok = engine->RequestSetGold(revision, static_cast<int32_t>(val));
            } else {
                SendJsonError(s, 400, "Bad Request", "missing_gold_params");
                return;
            }
            if (ok) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "request_rejected");
            return;
        }

        if (path == "/api/currency/crucible") {
            int32_t amount = 0;
            if (!TryGetInt32(root, "amount", amount)) {
                SendJsonError(s, 400, "Bad Request", "missing_amount");
                return;
            }
            amount = std::clamp(amount, 0, kMaxCurrency);
            if (engine->RequestSetCrucibleCurrency(revision, amount)) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "request_rejected");
            return;
        }

        if (path == "/api/recipes/unlock-all") {
            if (engine->RequestUnlockAllScribeRecipes(revision)) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "request_rejected");
            return;
        }

        if (path == "/api/inventory/refresh") {
            engine->RequestRefreshBag();
            SendJsonOk(s);
            return;
        }

        if (path == "/api/inventory/give") {
            GiveItemRequest reqBody{};
            if (!TryGetInt64(root, "itemGuid", reqBody.itemGuid) || reqBody.itemGuid == 0) {
                SendJsonError(s, 400, "Bad Request", "missing_itemGuid");
                return;
            }
            int32_t cat = static_cast<int32_t>(ItemCat::Other);
            TryGetInt32(root, "category", cat);
            reqBody.category = static_cast<ItemCat>(std::clamp(cat, 0, 15));

            int32_t count = 1;
            TryGetInt32(root, "count", count);
            const ItemCapabilities cap = QueryItemCapabilities(reqBody.itemGuid, reqBody.category);
            reqBody.count = std::clamp(count, 1, cap.isStackable ? 9999 : 50);

            TryGetBool(root, "overrideLevel", reqBody.overrideLevel);
            int32_t lvl = 1;
            if (TryGetInt32(root, "level", lvl)) {
                reqBody.level = static_cast<uint8_t>(std::clamp(lvl, kMinItemLevel, kMaxItemLevel));
            }
            TryGetBool(root, "overrideRarity", reqBody.overrideRarity);
            int32_t rar = 0;
            if (TryGetInt32(root, "rarity", rar)) {
                reqBody.rarity = static_cast<uint8_t>(std::clamp(rar, 0, 3));
            }

            if (engine->RequestGiveItem(revision, reqBody)) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "request_rejected");
            return;
        }

        // A transform can retain the original reference. Bind the request
        // to the selected item GUID as well as its handle and world.
        auto pinItem = [&](ItemRefHandle ref, int64_t& expected) {
            const auto current = engine->GetSnapshot();
            const auto* item = current.FindBagItem(ref);
            if (current.worldRevision != revision || !item ||
                !TryGetInt64(root, "expectedGuid", expected) || !expected || expected != item->itemGuid) {
                SendJsonError(s, 409, "Conflict", englishUi.load()
                    ? "Item changed. Reopen the inventory." : "物品已变化，请重新打开背包");
                return false;
            }
            return true;
        };

        if (path == "/api/inventory/transform") {
            TransformItemRequest tr{};
            if (!TryGetInt32(root, "refIndex", tr.itemRef.index) ||
                !TryGetInt32(root, "refVersion", tr.itemRef.version) ||
                !TryGetInt64(root, "targetGuid", tr.targetGuid) ||
                tr.targetGuid == 0) {
                SendJsonError(s, 400, "Bad Request", "missing_transform_params");
                return;
            }
            if (!pinItem(tr.itemRef, tr.expectedGuid)) return;
            int32_t curCat = static_cast<int32_t>(ItemCat::Other);
            int32_t tgtCat = static_cast<int32_t>(ItemCat::Other);
            TryGetInt32(root, "currentCategory", curCat);
            TryGetInt32(root, "targetCategory", tgtCat);
            tr.currentCategory = static_cast<ItemCat>(std::clamp(curCat, 0, 15));
            tr.targetCategory = static_cast<ItemCat>(std::clamp(tgtCat, 0, 15));

            int32_t lvl = 0;
            if (TryGetInt32(root, "level", lvl) && lvl > 0) {
                tr.level = static_cast<uint8_t>(std::clamp(lvl, kMinItemLevel, kMaxItemLevel));
            }
            int32_t rar = 0xFF;
            if (TryGetInt32(root, "rarity", rar) && rar >= 0 && rar <= 3) {
                tr.rarity = static_cast<uint8_t>(rar);
            } else {
                tr.rarity = 0xFF;
            }
            int32_t cnt = 0;
            if (TryGetInt32(root, "count", cnt) && cnt > 0) {
                tr.count = static_cast<uint16_t>(std::clamp(cnt, 1, 9999));
            }
            TryGetBool(root, "resetAffixes", tr.resetAffixes);
            TryGetBool(root, "freeMode", tr.freeMode);
            TryGetBool(root, "clearIncompatibleRunes", tr.clearIncompatibleRunes);

            if (engine->RequestTransformBagItem(revision, tr)) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "request_rejected");
            return;
        }

        if (path == "/api/inventory/edit-stats") {
            EditItemStatsRequest es{};
            if (!TryGetInt32(root, "refIndex", es.itemRef.index) ||
                !TryGetInt32(root, "refVersion", es.itemRef.version)) {
                SendJsonError(s, 400, "Bad Request", "missing_item_ref");
                return;
            }

            if (!pinItem(es.itemRef, es.expectedGuid)) return;
            TryGetBool(root, "freeMode", es.freeMode);
            // A checked field needs its own valid value. Never substitute a
            // default level or apply just the valid half of a malformed edit.
            auto readField = [&](const char* key, const char* flag, bool& enabled, auto& dest, int lo, int hi) {
                const bool present = root.Find(key) != nullptr;
                enabled = present;
                if (root.Find(flag) && !TryGetBool(root, flag, enabled)) return false;
                if (!present) return !enabled;
                int32_t value = 0;
                if (!TryGetInt32(root, key, value)) return false;
                dest = std::clamp(value, lo, hi);
                return true;
            };
            auto readRawInt32 = [&](const char* key, const char* flag, bool& enabled, int32_t& dest) {
                const bool present = root.Find(key) != nullptr;
                enabled = present;
                if (root.Find(flag) && !TryGetBool(root, flag, enabled)) return false;
                if (!present) return !enabled;
                return TryGetInt32(root, key, dest);
            };
            if (!readField("level", "setLevel", es.setLevel, es.level, kMinItemLevel, kMaxItemLevel) ||
                !readField("creationLevel", "setCreationLevel", es.setCreationLevel, es.creationLevel, kMinItemLevel, kMaxItemLevel) ||
                !readRawInt32("seed", "setSeed", es.setSeed, es.seed) ||
                !readField("rarity", "setRarity", es.setRarity, es.rarity, 0, 3) ||
                !readField("count", "setCount", es.setCount, es.count, 1, 9999) ||
                !readField("durability", "setDurability", es.setDurability, es.durability, 0, 100000) ||
                !readField("extraGemSlots", "setExtraGemSlots", es.setExtraGemSlots, es.extraGemSlots, 0, kMaxExtraGemSlots) ||
                !readField("potentialGemSlots", "setPotentialGemSlots", es.setPotentialGemSlots, es.potentialGemSlots, 0, kMaxPotentialGemSlots) ||
                !readField("fusionLinks", "setFusionLinks", es.setFusionLinks, es.fusionLinks, 0, kMaxFusionLinks) ||
                !readField("storedPotential", "setStoredPotential", es.setStoredPotential, es.storedPotential, 0, kMaxStoredPotential) ||
                (root.Find("repairDurability") && !TryGetBool(root, "repairDurability", es.repairDurability)) ||
                !(es.setLevel || es.setCreationLevel || es.setSeed || es.setRarity || es.setCount ||
                  es.setDurability || es.setExtraGemSlots || es.setPotentialGemSlots ||
                  es.setFusionLinks || es.setStoredPotential || es.repairDurability)) {
                SendJsonError(s, 400, "Bad Request", "invalid_item_stats");
                return;
            }

            if (engine->RequestEditBagItemStats(revision, es)) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "request_rejected");
            return;
        }

        auto parseAffixSpec = [&](const JsonValue& v, EditAffixSpec& out) {
            int32_t ex = 0, legacy = 0, lv = kMaxAffixTier;
            if (v.type != JsonValue::Type::Object || !TryGetInt64(v, "guid", out.guid) ||
                (v.Find("exaltStacks") && !TryGetInt32(v, "exaltStacks", ex)) ||
                (v.Find("exalt") && !TryGetInt32(v, "exalt", legacy)) ||
                (v.Find("level") && !TryGetInt32(v, "level", lv))) return false;
            if (v.Find("exalt")) {
                if (v.Find("exaltStacks") && ex != legacy) return false;
                ex = legacy;
            }
            if (path == "/api/presets/save" &&
                (lv < kMinAffixTier || lv > kMaxAffixTier || ex < 0 || ex > kMaxAffixExalt)) return false;
            out.level = static_cast<int16_t>(std::clamp(lv, kMinAffixTier, kMaxAffixTier));
            out.exaltStacks = static_cast<int16_t>(std::clamp(ex, 0, kMaxAffixExalt));
            return true;
        };

        // A missing or broken list must never be silently interpreted as "clear all".
        auto parseAffixes = [&](std::vector<EditAffixSpec>& dest) {
            const JsonValue* arr = root.Find("affixes");
            if (!arr || arr->type != JsonValue::Type::Array || arr->arrVal.size() > kMaxItemAffixes) {
                SendJsonError(s, 400, "Bad Request", "invalid_affixes");
                return false;
            }
            for (const auto& elem : arr->arrVal) {
                EditAffixSpec spec{};
                if (!parseAffixSpec(elem, spec) || !spec.guid) {
                    SendJsonError(s, 400, "Bad Request", "invalid_affix");
                    return false;
                }
                dest.push_back(spec);
            }
            return true;
        };

        if (path == "/api/inventory/edit-affixes") {
            EditItemAffixesRequest ea{};
            if (!TryGetInt32(root, "refIndex", ea.itemRef.index) ||
                !TryGetInt32(root, "refVersion", ea.itemRef.version)) {
                SendJsonError(s, 400, "Bad Request", "missing_item_ref");
                return;
            }
            if (!pinItem(ea.itemRef, ea.expectedGuid)) return;
            TryGetBool(root, "freeMode", ea.freeMode);
            TryGetBool(root, "autoUpgradeRarity", ea.autoUpgradeRarity);

            const JsonValue* facet = root.Find("facet");
            ea.setFacet = (facet != nullptr && facet->type != JsonValue::Type::Null);
            if ((root.Find("setFacet") && !TryGetBool(root, "setFacet", ea.setFacet)) ||
                (ea.setFacet && (!facet || (facet->type != JsonValue::Type::Null && !parseAffixSpec(*facet, ea.facet))))) {
                SendJsonError(s, 400, "Bad Request", "invalid_facet");
                return;
            }
            if (ea.setFacet && facet && facet->type == JsonValue::Type::Null) {
                ea.facet = {};
            }

            if (!parseAffixes(ea.affixes)) return;
            if (engine->RequestSetBagItemAffixes(revision, ea)) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "request_rejected");
            return;
        }

        auto parseRuneList = [&](const JsonValue& arr, std::vector<EditRuneSpec>& dest) {
            if (arr.type != JsonValue::Type::Array || arr.arrVal.size() > kMaxItemRunes) {
                SendJsonError(s, 400, "Bad Request", "invalid_runes");
                return false;
            }
            for (const auto& elem : arr.arrVal) {
                if (elem.type != JsonValue::Type::Object) {
                    SendJsonError(s, 400, "Bad Request", "invalid_rune");
                    return false;
                }
                int32_t slot = -1;
                int64_t runeGuid = 0;
                bool unlocked = true;
                if (!TryGetInt32(elem, "slot", slot) || slot < 0 || slot >= static_cast<int32_t>(kMaxItemRunes) ||
                    (elem.Find("runeGuid") && !TryGetInt64(elem, "runeGuid", runeGuid)) ||
                    (elem.Find("unlocked") && !TryGetBool(elem, "unlocked", unlocked))) {
                    SendJsonError(s, 400, "Bad Request", "invalid_rune");
                    return false;
                }
                dest.push_back({static_cast<uint8_t>(slot), runeGuid, unlocked});
            }
            return true;
        };

        auto parseGemList = [&](const JsonValue& arr, std::vector<EditGemSpec>& dest) {
            if (arr.type != JsonValue::Type::Array || arr.arrVal.size() > kMaxItemGems) {
                SendJsonError(s, 400, "Bad Request", "invalid_gems");
                return false;
            }
            for (const auto& elem : arr.arrVal) {
                if (elem.type != JsonValue::Type::Object) {
                    SendJsonError(s, 400, "Bad Request", "invalid_gem");
                    return false;
                }
                EditGemSpec g{};
                int32_t lv = 0, ex = 0;
                if (!TryGetInt64(elem, "gemGuid", g.gemGuid) ||
                    !TryGetInt64(elem, "enchGuid", g.enchGuid) ||
                    (elem.Find("level") && !TryGetInt32(elem, "level", lv)) ||
                    (elem.Find("exaltStacks") && !TryGetInt32(elem, "exaltStacks", ex))) {
                    SendJsonError(s, 400, "Bad Request", "invalid_gem");
                    return false;
                }
                g.level = static_cast<int16_t>(std::clamp(lv, kMinGemTier, kMaxAffixTier));
                g.exaltStacks = static_cast<int16_t>(std::clamp(ex, 0, kMaxAffixExalt));
                dest.push_back(g);
            }
            return true;
        };

        if (path == "/api/inventory/edit-runes") {
            EditItemRunesRequest er{};
            if (!TryGetInt32(root, "refIndex", er.itemRef.index) ||
                !TryGetInt32(root, "refVersion", er.itemRef.version)) {
                SendJsonError(s, 400, "Bad Request", "missing_item_ref");
                return;
            }
            if (!pinItem(er.itemRef, er.expectedGuid)) return;
            TryGetBool(root, "freeMode", er.freeMode);
            const JsonValue* arr = root.Find("runes");
            if (!arr || !parseRuneList(*arr, er.runes)) return;
            if (engine->RequestSetBagItemRunes(revision, er)) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "request_rejected");
            return;
        }

        if (path == "/api/inventory/edit-gems") {
            EditItemGemsRequest eg{};
            if (!TryGetInt32(root, "refIndex", eg.itemRef.index) ||
                !TryGetInt32(root, "refVersion", eg.itemRef.version)) {
                SendJsonError(s, 400, "Bad Request", "missing_item_ref");
                return;
            }
            if (!pinItem(eg.itemRef, eg.expectedGuid)) return;
            TryGetBool(root, "freeMode", eg.freeMode);
            const JsonValue* arr = root.Find("gems");
            if (!arr || !parseGemList(*arr, eg.gems)) return;
            if (engine->RequestSetBagItemGems(revision, eg)) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "request_rejected");
            return;
        }

        if (path == "/api/inventory/customize-gear") {
            CustomizeGearRequest cg{};
            if (!TryGetString(root, "mode", cg.mode) ||
                (cg.mode != "edit" && cg.mode != "transform" && cg.mode != "grant_and_forge")) {
                SendJsonError(s, 400, "Bad Request", "invalid_mode");
                return;
            }
            TryGetBool(root, "freeMode", cg.freeMode);
            TryGetBool(root, "clearIncompatibleRunes", cg.clearIncompatibleRunes);
            if (cg.mode == "edit" || cg.mode == "transform") {
                if (!TryGetInt32(root, "refIndex", cg.itemRef.index) ||
                    !TryGetInt32(root, "refVersion", cg.itemRef.version)) {
                    SendJsonError(s, 400, "Bad Request", "missing_item_ref");
                    return;
                }
                if (!pinItem(cg.itemRef, cg.expectedGuid)) return;
            }
            if (cg.mode == "transform" || cg.mode == "grant_and_forge") {
                if (!TryGetInt64(root, "targetGuid", cg.targetGuid) || cg.targetGuid == 0) {
                    SendJsonError(s, 400, "Bad Request", "missing_target_guid");
                    return;
                }
            }
            int32_t v = 0;
            cg.setLevel = (root.Find("level") != nullptr);
            if (cg.setLevel) {
                if (!TryGetInt32(root, "level", v)) { SendJsonError(s, 400, "Bad Request", "invalid_level"); return; }
                cg.level = static_cast<uint8_t>(std::clamp(v, kMinItemLevel, kMaxItemLevel));
            }
            cg.setCreationLevel = (root.Find("creationLevel") != nullptr);
            if (cg.setCreationLevel) {
                if (!TryGetInt32(root, "creationLevel", v)) { SendJsonError(s, 400, "Bad Request", "invalid_creation_level"); return; }
                cg.creationLevel = static_cast<uint8_t>(std::clamp(v, kMinItemLevel, kMaxItemLevel));
            }
            cg.setSeed = (root.Find("seed") != nullptr);
            if (cg.setSeed) {
                if (!TryGetInt32(root, "seed", cg.seed)) { SendJsonError(s, 400, "Bad Request", "invalid_seed"); return; }
            }
            cg.setCount = (root.Find("count") != nullptr);
            if (cg.setCount) {
                if (!TryGetInt32(root, "count", v)) { SendJsonError(s, 400, "Bad Request", "invalid_count"); return; }
                cg.count = static_cast<uint16_t>(std::clamp(v, 1, 9999));
            }
            cg.setRarity = (root.Find("rarity") != nullptr);
            if (cg.setRarity) {
                if (!TryGetInt32(root, "rarity", v)) { SendJsonError(s, 400, "Bad Request", "invalid_rarity"); return; }
                cg.rarity = static_cast<uint8_t>(std::clamp(v, 0, 3));
            }
            if (root.Find("repairDurability") && !TryGetBool(root, "repairDurability", cg.repairDurability)) {
                SendJsonError(s, 400, "Bad Request", "invalid_repair");
                return;
            }
            cg.setDurability = (root.Find("durability") != nullptr);
            if (cg.setDurability) {
                if (!TryGetInt32(root, "durability", v)) { SendJsonError(s, 400, "Bad Request", "invalid_durability"); return; }
                cg.durability = std::clamp(v, 0, 100000);
            }
            cg.setPotentialGemSlots = (root.Find("potentialGemSlots") != nullptr);
            if (cg.setPotentialGemSlots) {
                if (!TryGetInt32(root, "potentialGemSlots", v)) { SendJsonError(s, 400, "Bad Request", "invalid_potential_slots"); return; }
                cg.potentialGemSlots = static_cast<uint8_t>(std::clamp(v, 0, kMaxPotentialGemSlots));
            }
            cg.setFusionLinks = (root.Find("fusionLinks") != nullptr);
            if (cg.setFusionLinks) {
                if (!TryGetInt32(root, "fusionLinks", v)) { SendJsonError(s, 400, "Bad Request", "invalid_fusion_links"); return; }
                cg.fusionLinks = static_cast<uint8_t>(std::clamp(v, 0, kMaxFusionLinks));
            }
            cg.setStoredPotential = (root.Find("storedPotential") != nullptr);
            if (cg.setStoredPotential) {
                if (!TryGetInt32(root, "storedPotential", v)) { SendJsonError(s, 400, "Bad Request", "invalid_stored_potential"); return; }
                cg.storedPotential = std::clamp(v, 0, kMaxStoredPotential);
            }
            cg.setExtraGemSlots = (root.Find("extraGemSlots") != nullptr);
            if (cg.setExtraGemSlots) {
                if (!TryGetInt32(root, "extraGemSlots", v)) { SendJsonError(s, 400, "Bad Request", "invalid_extra_gem_slots"); return; }
                cg.extraGemSlots = static_cast<uint8_t>(std::clamp(v, 0, kMaxExtraGemSlots));
            }
            if (root.Find("affixes")) {
                cg.setAffixes = true;
                if (!parseAffixes(cg.affixes)) return;
            }
            if (const JsonValue* facet = root.Find("facet")) {
                if (facet->type == JsonValue::Type::Null) {
                    if (cg.mode != "grant_and_forge") {
                        cg.hasFacet = true;
                        cg.facet = {};
                    }
                } else {
                    cg.hasFacet = true;
                    if (!parseAffixSpec(*facet, cg.facet)) {
                        SendJsonError(s, 400, "Bad Request", "invalid_facet");
                        return;
                    }
                }
            }
            if (const JsonValue* gems = root.Find("gems")) {
                cg.setGems = true;
                if (!parseGemList(*gems, cg.gems)) return;
            }
            if (const JsonValue* runes = root.Find("runes")) {
                cg.setRunes = true;
                if (!parseRuneList(*runes, cg.runes)) return;
            }
            if (engine->RequestCustomizeGear(revision, cg)) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "request_rejected");
            return;
        }

        if (path == "/api/shortcuts/scan") {
            bool enabled = true;
            TryGetBool(root, "enabled", enabled);
            if (enabled) {
                shortcutsLeaseUntilMs.store(GetTickCount64() + kShortcutsLeaseMs, std::memory_order_release);
            } else {
                shortcutsLeaseUntilMs.store(0, std::memory_order_release);
            }
            engine->SetShortcutsScanEnabled(enabled);
            SendJsonOk(s);
            return;
        }

        if (path == "/api/shortcuts/refresh") {
            if (shortcutsLeaseUntilMs.load(std::memory_order_acquire) != 0) {
                shortcutsLeaseUntilMs.store(GetTickCount64() + kShortcutsLeaseMs, std::memory_order_release);
            }
            engine->RequestRefreshShortcuts();
            SendJson(s, 200, "OK", "{\"ok\":true,\"shortcutsRefreshing\":true}");
            return;
        }

        if (path == "/api/shortcuts/trigger" || path == "/api/shortcuts/close") {
            // Legacy /trigger with no action always means Open. A misspelled or
            // contradictory action must never silently invoke the opposite method.
            for (const auto key : {"action", "instanceGuid", "entityIndex", "entityVersion", "worldId"}) {
                if (std::count_if(root.objVal.begin(), root.objVal.end(),
                        [key](const auto& entry) { return entry.first == key; }) > 1) {
                    SendJsonError(s, 400, "Bad Request", "ambiguous_shortcut_request");
                    return;
                }
            }
            const bool closeRoute = path == "/api/shortcuts/close";
            std::string action = closeRoute ? "close" : "open";
            if (root.Find("action") &&
                (!TryGetString(root, "action", action) ||
                 (action != "open" && action != "close") || (closeRoute && action != "close"))) {
                SendJsonError(s, 400, "Bad Request", "invalid_shortcut_action");
                return;
            }
            int64_t guid = 0, index = -1, version = 0, worldId = 0;
            if (root.Find("worldId") && (!TryGetInt64(root, "worldId", worldId) || worldId <= 0)) {
                SendJsonError(s, 400, "Bad Request", "invalid_shortcut_world");
                return;
            }
            if (!TryGetInt64(root, "instanceGuid", guid) || !guid || guid < INT32_MIN || guid > INT32_MAX) {
                SendJsonError(s, 400, "Bad Request", "invalid_shortcut_id");
                return;
            }
            if ((root.Find("entityIndex") || root.Find("entityVersion")) &&
                (!TryGetInt64(root, "entityIndex", index) || !TryGetInt64(root, "entityVersion", version) ||
                 !((index == -1 && version == 0) ||
                   (index >= 0 && index <= INT32_MAX && version >= INT32_MIN && version < 0)))) {
                SendJsonError(s, 400, "Bad Request", "invalid_shortcut_entity");
                return;
            }
            const bool ok = engine->RequestTriggerShortcut(
                revision, static_cast<int32_t>(guid), static_cast<int32_t>(index), static_cast<int32_t>(version),
                action == "close" ? ShortcutAction::Close : ShortcutAction::Open, static_cast<uint64_t>(worldId));
            if (ok) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "request_rejected");
            return;
        }

        if (path == "/api/updater/check") {
            if (!updater) {
                SendJsonError(s, 503, "Service Unavailable", "updater_unavailable");
                return;
            }
            std::string channel = "all";
            TryGetString(root, "channel", channel);
            bool started = false;
            if (channel == "trainer") {
                started = updater->CheckForUpdateAsync(UpdateChannel::Trainer);
            } else if (channel == "zh" || channel == "zhPatch") {
                started = updater->CheckForUpdateAsync(UpdateChannel::ZhPatch);
            } else {
                started = updater->CheckAllAsync();
            }
            if (started) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "check_in_flight");
            return;
        }

        if (path == "/api/updater/source") {
            if (!updater) {
                SendJsonError(s, 503, "Service Unavailable", "updater_unavailable");
                return;
            }
            std::string src = "auto";
            TryGetString(root, "source", src);
            UpdateSourcePref pref = UpdateSourcePref::Auto;
            if (src == "github") pref = UpdateSourcePref::GitHub;
            else if (src == "quark") pref = UpdateSourcePref::Quark;
            updater->SetUpdateSourcePref(pref);
            SendJson(s, 200, "OK", SerializeUpdaterStatus(updater->GetSnapshot()));
            return;
        }

        if (path == "/api/updater/apply-trainer") {
            if (!updater) {
                SendJsonError(s, 503, "Service Unavailable", "updater_unavailable");
                return;
            }
            if (updater->StartTrainerSelfUpdateAsync()) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "update_in_flight");
            return;
        }

        if (path == "/api/updater/apply-zh") {
            if (!updater) {
                SendJsonError(s, 503, "Service Unavailable", "updater_unavailable");
                return;
            }
            bool allowWait = true;
            if (const JsonValue* aw = root.Find("allowWait"); aw && aw->type == JsonValue::Type::Bool) {
                allowWait = aw->boolVal;
            }
            if (updater->StartZhPatchUpdateAsync(allowWait)) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "update_in_flight");
            return;
        }

        if (path == "/api/updater/cancel-zh") {
            if (!updater) {
                SendJsonError(s, 503, "Service Unavailable", "updater_unavailable");
                return;
            }
            updater->CancelZhPatchWaiting();
            SendJsonOk(s);
            return;
        }

        if (path == "/api/updater/game-dir") {
            if (!updater) {
                SendJsonError(s, 503, "Service Unavailable", "updater_unavailable");
                return;
            }
            std::string dir;
            TryGetString(root, "gameDir", dir);
            const bool saved = updater->SetGameDirOverride(detail_loadouts::Utf8ToWide(dir));
            if (saved) SendJson(s, 200, "OK", SerializeUpdaterStatus(updater->GetSnapshot()));
            else SendJsonError(s, 500, "Internal Server Error", "save_failed");
            return;
        }

        if (path == "/api/zh-patch/hot-reload") {
            if (!updater) {
                SendJsonError(s, 503, "Service Unavailable", "updater_unavailable");
                return;
            }
            if (updater->TriggerZhPatchHotReloadAsync()) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "hot_reload_failed");
            return;
        }

        if (path == "/api/access-mode") {
            std::string modeStr;
            if (!TryGetString(root, "mode", modeStr) ||
                (modeStr != "default" && modeStr != "readonly" && modeStr != "risk")) {
                SendJsonError(s, 400, "Bad Request", "invalid_access_mode");
                return;
            }
            AccessMode targetMode = AccessMode::Default;
            if (modeStr == "readonly") {
                targetMode = AccessMode::ReadOnly;
            } else if (modeStr == "risk") {
                bool ack = false;
                if (!TryGetBool(root, "acknowledgeRisk", ack) || !ack) {
                    SendJsonError(s, 400, "Bad Request", englishUi.load()
                        ? "Risk acknowledgement required to enable Risk Mode"
                        : "启用风险模式必须先确认风险自负");
                    return;
                }
                targetMode = AccessMode::RiskAll;
            }
            engine->SetAccessMode(targetMode);
            std::string resp = "{\"ok\":true,\"accessMode\":\"";
            resp += AccessModeToJsonString(targetMode);
            resp += "\",\"riskModeActive\":";
            AppendJsonBool(resp, targetMode == AccessMode::RiskAll);
            resp += ",\"readOnlyForced\":";
            AppendJsonBool(resp, targetMode == AccessMode::ReadOnly);
            resp.push_back('}');
            SendJson(s, 200, "OK", resp);
            return;
        }

        if (path == "/api/lang") {
            std::string lang;
            if (!TryGetString(root, "lang", lang) || (lang != "zh" && lang != "en")) {
                SendJsonError(s, 400, "Bad Request", "invalid_lang");
                return;
            }
            const bool en = (lang == "en");
            englishUi.store(en, std::memory_order_release);
            if (engine) {
                engine->SetEnglishUi(en);
            }
            if (updater) {
                updater->SetEnglishUi(en);
            }
            std::function<void(bool)> cb;
            {
                std::lock_guard<std::mutex> lock(stateMu);
                cb = langCallback;
            }
            if (cb) {
                cb(en);
            }
            SendJsonOk(s);
            return;
        }

        // ---- Wave 2: Finley World Dashboard & Vendors ----
        if (path == "/api/finley/restock" ||
            path == "/api/world/restock-vendors" ||
            path == "/api/world/vendors-restock") {
            if (engine->RequestRestockAllVendors(revision)) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "request_rejected");
            return;
        }

        if (path == "/api/finley/relocate") {
            int32_t spotIndex = -1;
            if (!TryGetInt32(root, "spotIndex", spotIndex) || spotIndex < 0 || spotIndex >= static_cast<int32_t>(kFinleyRoamingSpotCount)) {
                SendJsonError(s, 400, "Bad Request", "invalid_spot_index");
                return;
            }
            if (engine->RequestRelocateFinley(revision, spotIndex)) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "request_rejected");
            return;
        }

        if (path == "/api/finley/teleport") {
            if (engine->RequestTeleportToFinley(revision)) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "request_rejected");
            return;
        }

        // ---- Wave 2: Whispers ----
        if (path == "/api/whispers/refresh") {
            engine->RequestRefreshWhispers();
            SendJsonOk(s);
            return;
        }

        if (path == "/api/whispers/unlock-all") {
            if (engine->RequestUnlockAllWhispers(revision)) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "request_rejected");
            return;
        }

        if (path == "/api/whispers/teleport") {
            int32_t idx = -1;
            if (!TryGetInt32(root, "catalogIndex", idx) || idx < 0) {
                SendJsonError(s, 400, "Bad Request", "invalid_whisper_index");
                return;
            }
            if (engine->RequestTeleportToWhisper(revision, idx)) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "request_rejected");
            return;
        }

        // ---- Wave 2: World Systems (Danos, Pestilence, Time-of-Day, Dynamic Weather) ----
        if (path == "/api/world/danos-finish") {
            if (engine->RequestFinishDanosProjects(revision)) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "request_rejected");
            return;
        }

        if (path == "/api/world/cleanse-pestilence") {
            if (!postSnap.pestilence.cleanseAvailable) {
                SendJsonError(s, 409, "Conflict", "cleanse_unavailable");
                return;
            }
            if (engine->RequestCleansePestilence(revision)) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "request_rejected");
            return;
        }

        if (path == "/api/world/time") {
            bool any = false;
            bool ok = true;
            bool hasHour = false;
            float hour = 0.0f;
            bool hasNorm = false;
            float norm = 0.0f;
            bool hasPaused = false;
            bool paused = false;

            if (root.Find("paused")) {
                if (!TryGetBool(root, "paused", paused)) {
                    SendJsonError(s, 400, "Bad Request", "invalid_paused");
                    return;
                }
                hasPaused = true;
            }
            if (root.Find("hour")) {
                if (!TryGetFloat(root, "hour", hour)) {
                    SendJsonError(s, 400, "Bad Request", "invalid_hour");
                    return;
                }
                hour = std::clamp(hour, 0.0f, 24.0f);
                hasHour = true;
            } else if (root.Find("normalizedTime")) {
                if (!TryGetFloat(root, "normalizedTime", norm)) {
                    SendJsonError(s, 400, "Bad Request", "invalid_normalized_time");
                    return;
                }
                norm = std::clamp(norm, 0.0f, 1.0f);
                hasNorm = true;
            } else if (root.Find("preset")) {
                std::string preset;
                if (!TryGetString(root, "preset", preset)) {
                    SendJsonError(s, 400, "Bad Request", "invalid_time_preset");
                    return;
                }
                const std::string p = ToLowerAscii(preset);
                if (p == "dawn") { norm = 0.25f; hasNorm = true; }
                else if (p == "noon" || p == "day") { norm = 0.50f; hasNorm = true; }
                else if (p == "dusk") { norm = 0.75f; hasNorm = true; }
                else if (p == "night" || p == "midnight") { norm = 0.0f; hasNorm = true; }
                else {
                    SendJsonError(s, 400, "Bad Request", "invalid_time_preset");
                    return;
                }
            }

            if (!hasHour && !hasNorm && !hasPaused) {
                SendJsonError(s, 400, "Bad Request", "missing_time_params");
                return;
            }
            if (hasHour) {
                any = true;
                ok = engine->RequestSetTimeOfDayHour(revision, hour) && ok;
            } else if (hasNorm) {
                any = true;
                ok = engine->RequestSetTimeOfDay(revision, norm) && ok;
            }
            if (hasPaused) {
                any = true;
                ok = engine->RequestSetClockPaused(revision, paused) && ok;
            }
            if (any && ok) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "request_rejected");
            return;
        }

        if (path == "/api/world/weather") {
            bool hasEnabled = false;
            bool enabled = true;
            bool hasPreset = false;
            int32_t presetId = 0;
            bool hasChannels = false;
            WeatherSnapshot target = engine->GetSnapshot().weather;

            if (root.Find("enabled")) {
                if (!TryGetBool(root, "enabled", enabled)) {
                    SendJsonError(s, 400, "Bad Request", "invalid_weather_enabled");
                    return;
                }
                hasEnabled = true;
            }
            if (const JsonValue* pv = root.Find("preset")) {
                if (pv->type == JsonValue::Type::Number) {
                    if (!TryGetInt32(root, "preset", presetId) || !IsWeatherPresetId(presetId)) {
                        SendJsonError(s, 400, "Bad Request", "invalid_weather_preset");
                        return;
                    }
                    hasPreset = true;
                } else if (pv->type == JsonValue::Type::String) {
                    const std::string p = ToLowerAscii(pv->strVal);
                    if (p == "auto") presetId = 0;
                    else if (p == "clear" || p == "sunny") presetId = 1;
                    else if (p == "rain" || p == "lightrain" || p == "light_rain") presetId = 2;
                    else if (p == "storm" || p == "heavystorm" || p == "heavy_storm") presetId = 3;
                    else if (p == "fog" || p == "densefog" || p == "dense_fog") presetId = 4;
                    else if (p == "plague" || p == "plaguesky" || p == "plague_sky") presetId = 5;
                    else if (p == "snow") presetId = 6;
                    else if (p == "heavyrain" || p == "heavy_rain" || p == "heavy rain") presetId = 7;
                    else {
                        SendJsonError(s, 400, "Bad Request", "invalid_weather_preset");
                        return;
                    }
                    hasPreset = true;
                } else {
                    SendJsonError(s, 400, "Bad Request", "invalid_weather_preset");
                    return;
                }
            }

            if (const JsonValue* ch = root.Find("channels")) {
                if (ch->type != JsonValue::Type::Array || ch->arrVal.size() > 8) {
                    SendJsonError(s, 400, "Bad Request", "invalid_weather_channels");
                    return;
                }
                float* fields[8] = {
                    &target.cloudCover, &target.fogginess, &target.plagued, &target.precipitation,
                    &target.temperature, &target.thunderness, &target.windDirection, &target.windStrength
                };
                for (size_t i = 0; i < ch->arrVal.size(); ++i) {
                    const JsonValue& elem = ch->arrVal[i];
                    if (elem.type == JsonValue::Type::Null) continue;
                    double d = 0.0;
                    if ((elem.type != JsonValue::Type::Number && elem.type != JsonValue::Type::String) ||
                        !ParseDoubleToken(elem.strVal, d)) {
                        SendJsonError(s, 400, "Bad Request", "invalid_weather_channels");
                        return;
                    }
                    *fields[i] = std::clamp(static_cast<float>(d), 0.0f, 1.0f);
                    hasChannels = true;
                }
            }

            struct ChanField { const char* name; float WeatherSnapshot::* ptr; float minV; float maxV; };
            const ChanField namedFields[] = {
                { "cloudCover",    &WeatherSnapshot::cloudCover,    0.0f, 1.0f },
                { "fogginess",     &WeatherSnapshot::fogginess,     0.0f, 1.0f },
                { "plagued",       &WeatherSnapshot::plagued,       0.0f, 1.0f },
                { "precipitation", &WeatherSnapshot::precipitation, 0.0f, 1.0f },
                { "temperature",   &WeatherSnapshot::temperature,   0.0f, 1.0f },
                { "thunderness",   &WeatherSnapshot::thunderness,   0.0f, 1.0f },
                { "windDirection", &WeatherSnapshot::windDirection, 0.0f, 1.0f },
                { "windStrength",  &WeatherSnapshot::windStrength,  0.0f, 1.0f },
            };
            for (const auto& nf : namedFields) {
                if (root.Find(nf.name)) {
                    float val = 0.0f;
                    if (!TryGetFloat(root, nf.name, val)) {
                        SendJsonError(s, 400, "Bad Request", "invalid_weather_channel");
                        return;
                    }
                    target.*(nf.ptr) = std::clamp(val, nf.minV, nf.maxV);
                    hasChannels = true;
                }
            }

            if (!hasEnabled && !hasPreset && !hasChannels) {
                SendJsonError(s, 400, "Bad Request", "missing_weather_params");
                return;
            }
            bool ok = true;
            if (hasEnabled) {
                target.dynamicEnabled = enabled;
                ok = engine->RequestSetWeatherEnabled(revision, enabled) && ok;
            }
            if (hasPreset) {
                ok = engine->RequestSetWeatherPreset(revision, presetId) && ok;
            }
            if (hasChannels) {
                ok = engine->RequestSetWeather(revision, target) && ok;
            }
            if (ok) SendJsonOk(s);
            else SendJsonError(s, 409, "Conflict", "request_rejected");
            return;
        }

        // ---- Wave 2: God-Roll Forge ----
        if (path == "/api/inventory/forge") {
            ItemRefHandle ref{};
            if (!TryGetInt32(root, "refIndex", ref.index) ||
                !TryGetInt32(root, "refVersion", ref.version)) {
                SendJsonError(s, 400, "Bad Request", "missing_item_ref");
                return;
            }
            int64_t expectedGuid = 0;
            if (!pinItem(ref, expectedGuid)) return;
            int32_t lvl = kMaxItemLevel;
            int32_t rar = 2;
            int32_t slots = 2;
            int32_t links = 0;
            if ((root.Find("level") && !TryGetInt32(root, "level", lvl)) ||
                (root.Find("rarity") && !TryGetInt32(root, "rarity", rar)) ||
                (root.Find("potentialGemSlots") && !TryGetInt32(root, "potentialGemSlots", slots)) ||
                (root.Find("fusionLinks") && !TryGetInt32(root, "fusionLinks", links))) {
                SendJsonError(s, 400, "Bad Request", "invalid_forge_params");
                return;
            }
            lvl = std::clamp(lvl, kMinItemLevel, kMaxItemLevel);
            rar = std::clamp(rar, 0, 3);
            slots = std::clamp(slots, 0, kMaxPotentialGemSlots);
            links = std::clamp(links, 0, kMaxFusionLinks);

            std::vector<EditAffixSpec> affixes;
            if (!parseAffixes(affixes)) return;
            if (engine->RequestForgeGodRoll(revision, ref, expectedGuid, static_cast<uint8_t>(lvl), static_cast<uint8_t>(rar),
                                            static_cast<uint8_t>(slots), static_cast<uint8_t>(links), affixes)) {
                SendJsonOk(s);
            } else {
                SendJsonError(s, 409, "Conflict", "request_rejected");
            }
            return;
        }

        // ---- Unified Gear Forge 2.0 Presets (Full Item Designs + Cross-Item Templates + JSON Import/Export) ----
        if (path == "/api/forge/presets" || path == "/api/forge/presets/save") {
            std::lock_guard<std::mutex> lock(forgePresetsMutex);
            const forge::Catalog* rulesPtr = GetForgeCatalogLocked();
            forge::Designs store;
            auto parseValI64 = [](const JsonValue& v, int64_t& out) -> bool {
                if (v.type != JsonValue::Type::String && v.type != JsonValue::Type::Number) return false;
                if (v.strVal.empty()) return false;
                const auto [ptr, ec] = std::from_chars(v.strVal.data(), v.strVal.data() + v.strVal.size(), out);
                return ec == std::errc{} && ptr == v.strVal.data() + v.strVal.size();
            };
            auto parseValI32 = [&](const JsonValue& v, int32_t& out) -> bool {
                int64_t tmp = 0;
                if (!parseValI64(v, tmp)) return false;
                out = static_cast<int32_t>(tmp);
                return true;
            };
            auto parseDesignObj = [&](const JsonValue& obj, forge::Design& d) -> bool {
                if (obj.type != JsonValue::Type::Object) return false;
                std::string tmp;
                if (TryGetString(obj, "id", tmp)) d.id = detail_presets::SanitizePresetId(tmp);
                if (TryGetString(obj, "kind", tmp)) d.kind = (tmp == "template") ? "template" : "design";
                if (!TryGetString(obj, "name", tmp) || tmp.empty()) return false;
                d.name = detail_presets::Utf8ToWide(tmp);
                int64_t gid = 0;
                if (TryGetInt64(obj, "guid", gid) || TryGetInt64(obj, "itemGuid", gid)) d.guid = gid;
                if (d.guid == 0) d.kind = "template";
                TryGetBool(obj, "freeMode", d.freeMode);
                int32_t iv = 0;
                if (TryGetInt32(obj, "level", iv)) d.gear.level = std::clamp(iv, kMinItemLevel, kMaxItemLevel);
                if (TryGetInt32(obj, "creationLevel", iv)) d.gear.creationLevel = std::clamp(iv, kMinItemLevel, kMaxItemLevel);
                else d.gear.creationLevel = d.gear.level;
                if (TryGetInt32(obj, "seed", iv)) d.gear.seed = iv;
                if (TryGetInt32(obj, "durability", iv)) d.gear.durability = std::clamp(iv, 0, 100000);
                if (TryGetInt32(obj, "count", iv)) d.gear.count = std::clamp(iv, 1, 9999);
                if (TryGetInt32(obj, "rarity", iv)) d.gear.rarity = std::clamp(iv, 0, 3);
                if (TryGetInt32(obj, "sockets", iv) || TryGetInt32(obj, "potentialGemSlots", iv)) d.gear.sockets = std::clamp(iv, 0, int(kMaxItemGems));
                if (TryGetInt32(obj, "links", iv) || TryGetInt32(obj, "fusionLinks", iv)) d.gear.links = std::clamp(iv, 0, kMaxFusionLinks);
                if (TryGetInt32(obj, "points", iv) || TryGetInt32(obj, "storedPotential", iv)) d.gear.points = std::clamp(iv, 0, kMaxStoredPotential);
                if (const JsonValue* fv = obj.Find("facet")) {
                    if (fv->type == JsonValue::Type::Object) {
                        parseAffixSpec(*fv, d.gear.facet);
                    } else if (fv->type == JsonValue::Type::Array && fv->arrVal.size() >= 3) {
                        int64_t fid = 0; int32_t flv = 1, fex = 0;
                        parseValI64(fv->arrVal[0], fid);
                        parseValI32(fv->arrVal[1], flv);
                        parseValI32(fv->arrVal[2], fex);
                        d.gear.facet = {fid, static_cast<int16_t>(std::clamp(fex, 0, kMaxAffixExalt)),
                                        static_cast<int16_t>(std::clamp(flv, kMinAffixTier, kMaxAffixTier))};
                    }
                }
                if (const JsonValue* av = obj.Find("affixes"); av && av->type == JsonValue::Type::Array) {
                    for (const auto& el : av->arrVal) {
                        if (d.gear.affixes.size() >= kMaxItemAffixes) break;
                        EditAffixSpec spec{};
                        if (el.type == JsonValue::Type::Object && parseAffixSpec(el, spec) && spec.guid) {
                            d.gear.affixes.push_back(spec);
                        } else if (el.type == JsonValue::Type::Array && el.arrVal.size() >= 3) {
                            int64_t aid = 0; int32_t alv = 10, aex = 0;
                            parseValI64(el.arrVal[0], aid);
                            parseValI32(el.arrVal[1], alv);
                            parseValI32(el.arrVal[2], aex);
                            if (aid) d.gear.affixes.push_back({aid, static_cast<int16_t>(std::clamp(aex, 0, kMaxAffixExalt)),
                                                               static_cast<int16_t>(std::clamp(alv, kMinAffixTier, kMaxAffixTier))});
                        }
                    }
                }
                if (const JsonValue* gv = obj.Find("gems"); gv && gv->type == JsonValue::Type::Array) {
                    for (const auto& el : gv->arrVal) {
                        if (d.gear.gems.size() >= kMaxItemGems) break;
                        EditGemSpec gs{};
                        if (el.type == JsonValue::Type::Object) {
                            int32_t glv = 0, gex = 0;
                            if (TryGetInt64(el, "gemGuid", gs.gemGuid) && gs.gemGuid) {
                                TryGetInt64(el, "enchGuid", gs.enchGuid);
                                TryGetInt32(el, "level", glv);
                                TryGetInt32(el, "exaltStacks", gex);
                                gs.level = static_cast<int16_t>(std::clamp(glv, kMinGemTier, kMaxAffixTier));
                                gs.exaltStacks = static_cast<int16_t>(std::clamp(gex, 0, kMaxAffixExalt));
                                d.gear.gems.push_back(gs);
                            }
                        } else if (el.type == JsonValue::Type::Array && el.arrVal.size() >= 3) {
                            int64_t gg = 0, eg = 0; int32_t glv = 0, gex = 0;
                            parseValI64(el.arrVal[0], gg);
                            parseValI32(el.arrVal[1], glv);
                            parseValI32(el.arrVal[2], gex);
                            if (el.arrVal.size() >= 4) parseValI64(el.arrVal[3], eg);
                            if (gg) d.gear.gems.push_back({gg, eg, static_cast<int16_t>(std::clamp(glv, kMinGemTier, kMaxAffixTier)),
                                                           static_cast<int16_t>(std::clamp(gex, 0, kMaxAffixExalt))});
                        }
                    }
                }
                if (const JsonValue* rv = obj.Find("runes"); rv && rv->type == JsonValue::Type::Array) {
                    for (size_t i = 0; i < rv->arrVal.size() && i < kMaxItemRunes; ++i) {
                        const auto& el = rv->arrVal[i];
                        if (el.type == JsonValue::Type::Object) {
                            int32_t slot = static_cast<int32_t>(i);
                            int64_t rguid = 0; bool unl = true;
                            TryGetInt32(el, "slot", slot);
                            TryGetInt64(el, "runeGuid", rguid);
                            TryGetBool(el, "unlocked", unl);
                            if (slot >= 0 && slot < static_cast<int32_t>(kMaxItemRunes)) {
                                d.gear.runes[slot] = {static_cast<uint8_t>(slot), rguid, unl};
                            }
                        } else if (el.type == JsonValue::Type::Array && el.arrVal.size() >= 2) {
                            int64_t rguid = 0; bool unl = false;
                            parseValI64(el.arrVal[0], rguid);
                            if (el.arrVal[1].type == JsonValue::Type::Bool) unl = el.arrVal[1].boolVal;
                            d.gear.runes[i] = {static_cast<uint8_t>(i), rguid, unl};
                        }
                    }
                }
                if (rulesPtr && !d.IsTemplate()) {
                    if (const auto* prof = rulesPtr->Item(d.guid)) {
                        for (auto& gm : d.gear.gems) {
                            if (!gm.enchGuid) {
                                if (const auto* gdef = forge::Lookup(rulesPtr->gems, gm.gemGuid)) {
                                    gm.enchGuid = gdef->affix[prof->GemIndex()];
                                }
                            }
                        }
                    }
                }
                return true;
            };
            // Batch JSON import: {"presets":[...], "merge":true}
            if (const JsonValue* batch = root.Find("presets"); batch && batch->type == JsonValue::Type::Array) {
                bool merge = true;
                TryGetBool(root, "merge", merge);
                if (!store.LoadOpt(rulesPtr)) {
                    SendJsonError(s, 500, "Internal Server Error", "forge_presets_load_failed");
                    return;
                }
                std::vector<forge::Design> updated = merge ? store.rows : std::vector<forge::Design>{};
                size_t imported = 0;
                for (const auto& item : batch->arrVal) {
                    forge::Design d;
                    if (!parseDesignObj(item, d)) {
                        SendJsonError(s, 400, "Bad Request", "invalid_forge_preset");
                        return;
                    }
                    if (d.id.empty()) d.id = forge::Designs::GenerateId();
                    bool replaced = false;
                    for (auto& row : updated) {
                        if (row.id == d.id) { row = d; replaced = true; break; }
                    }
                    if (!replaced) updated.push_back(std::move(d));
                    ++imported;
                }
                if (!store.SaveOpt(std::move(updated), rulesPtr)) {
                    SendJsonError(s, 400, "Bad Request", "forge_presets_validation_failed");
                    return;
                }
                std::string out = "{\"ok\":true,\"imported\":";
                AppendJsonU64(out, imported);
                out += ",\"count\":";
                AppendJsonU64(out, store.rows.size());
                out.push_back('}');
                SendJson(s, 200, "OK", out);
                return;
            }
            // Single upsert (supports both Design::Encode format and friendly object format)
            forge::Design d;
            if (!parseDesignObj(root, d)) {
                SendJsonError(s, 400, "Bad Request", "invalid_forge_preset");
                return;
            }
            std::string savedId;
            if (!store.Upsert(d, rulesPtr, &savedId)) {
                SendJsonError(s, 400, "Bad Request", "forge_preset_save_failed");
                return;
            }
            std::string out = "{\"ok\":true,\"id\":";
            AppendJsonEscaped(out, savedId);
            out.push_back('}');
            SendJson(s, 200, "OK", out);
            return;
        }

        if (path == "/api/forge/presets/delete") {
            std::string id;
            if (!TryGetString(root, "id", id) || id.empty()) {
                SendJsonError(s, 400, "Bad Request", "missing_preset_id");
                return;
            }
            std::lock_guard<std::mutex> lock(forgePresetsMutex);
            const forge::Catalog* rulesPtr = GetForgeCatalogLocked();
            forge::Designs store;
            if (!store.RemoveById(id, rulesPtr)) {
                SendJsonError(s, 404, "Not Found", "preset_not_found");
                return;
            }
            SendJsonOk(s);
            return;
        }

        // ---- Wave 2: Build Presets & God-Roll Templates ----
        if (path == "/api/presets/save") {
            BuildPreset p;
            std::string tmp;
            if (root.Find("id") && (!TryGetString(root, "id", p.id) ||
                                    detail_presets::SanitizePresetId(p.id) != p.id)) {
                SendJsonError(s, 400, "Bad Request", "invalid_preset_id");
                return;
            }
            if (TryGetString(root, "nameZh", tmp)) p.nameZh = detail_presets::Utf8ToWide(tmp);
            if (TryGetString(root, "nameEn", tmp)) p.nameEn = detail_presets::Utf8ToWide(tmp);
            if (TryGetString(root, "descZh", tmp)) p.descZh = detail_presets::Utf8ToWide(tmp);
            if (TryGetString(root, "descEn", tmp)) p.descEn = detail_presets::Utf8ToWide(tmp);
            if (p.nameZh.empty() && !p.nameEn.empty()) p.nameZh = p.nameEn;
            if (p.nameEn.empty() && !p.nameZh.empty()) p.nameEn = p.nameZh;
            if (p.nameZh.empty()) {
                SendJsonError(s, 400, "Bad Request", "missing_preset_name");
                return;
            }
            auto readInt = [&](const char* key, auto& target, int lo, int hi) {
                if (!root.Find(key)) return true;
                int32_t n = 0;
                if (!TryGetInt32(root, key, n) || n < lo || n > hi) return false;
                target = n;
                return true;
            };
            // Import may replace an existing template. Reject malformed fields
            // before SavePreset rather than silently storing default values.
            if ((root.Find("hasHeroMeta") && !TryGetBool(root, "hasHeroMeta", p.hasHeroMeta)) ||
                (root.Find("freeMode") && !TryGetBool(root, "freeMode", p.freeMode)) ||
                (root.Find("itemGuid") && !TryGetInt64(root, "itemGuid", p.itemGuid)) ||
                !readInt("heroLevel", p.heroLevel, kMinLevel, kMaxLevel) ||
                !readInt("activeClassId", p.activeClassId, 0, kMaxClassId) ||
                !readInt("gold", p.gold, 0, kMaxCurrency) ||
                !readInt("itemLevel", p.itemLevel, kMinItemLevel, kMaxItemLevel) ||
                !readInt("rarity", p.rarity, 0, 3) ||
                !readInt("potentialGemSlots", p.potentialGemSlots, 0, kMaxPotentialGemSlots) ||
                !readInt("fusionLinks", p.fusionLinks, 0, kMaxFusionLinks)) {
                SendJsonError(s, 400, "Bad Request", "invalid_preset");
                return;
            }

            if (const JsonValue* fv = root.Find("facet")) {
                if (fv->type == JsonValue::Type::Object && !parseAffixSpec(*fv, p.facet)) {
                    SendJsonError(s, 400, "Bad Request", "invalid_facet");
                    return;
                }
            }
            if (root.Find("affixes") && !parseAffixes(p.affixes)) return;
            if (const JsonValue* gv = root.Find("gems")) {
                if (!parseGemList(*gv, p.gems)) return;
            }

            std::string savedId;
            if (!PresetsStore::SavePreset(p, &savedId)) {
                SendJsonError(s, 500, "Internal Server Error", "preset_save_failed");
                return;
            }
            std::string out = "{\"ok\":true,\"id\":";
            AppendJsonEscaped(out, savedId);
            out.push_back('}');
            SendJson(s, 200, "OK", out);
            return;
        }

        if (path == "/api/presets/delete") {
            std::string id;
            if (!TryGetString(root, "id", id) || id.empty()) {
                SendJsonError(s, 400, "Bad Request", "missing_preset_id");
                return;
            }
            if (id.rfind("builtin_", 0) == 0) {
                SendJsonError(s, 409, "Conflict", "cannot_delete_builtin");
                return;
            }
            if (!PresetsStore::DeletePreset(id)) {
                SendJsonError(s, 404, "Not Found", "preset_not_found");
                return;
            }
            SendJsonOk(s);
            return;
        }

        if (path == "/api/presets/apply") {
            std::string id;
            if (!TryGetString(root, "id", id) || id.empty()) {
                SendJsonError(s, 400, "Bad Request", "missing_preset_id");
                return;
            }
            BuildPreset p;
            if (!PresetsStore::LoadPreset(id, p)) {
                SendJsonError(s, 404, "Not Found", "preset_not_found");
                return;
            }

            bool applyHeroMeta = false;
            if (root.Find("applyHeroMeta") && !TryGetBool(root, "applyHeroMeta", applyHeroMeta)) {
                SendJsonError(s, 400, "Bad Request", "invalid_hero_meta");
                return;
            }
            // A targeted preset is never a grant. Validate before queueing even hero edits.
            ItemRefHandle ref{};
            int64_t expectedGuid = 0;
            const bool hasRef = root.Find("refIndex") || root.Find("refVersion") || root.Find("expectedGuid");
            if (hasRef) {
                if (!TryGetInt32(root, "refIndex", ref.index) || !TryGetInt32(root, "refVersion", ref.version)) {
                    SendJsonError(s, 400, "Bad Request", "missing_item_ref");
                    return;
                }
                if (!pinItem(ref, expectedGuid)) return;
            } else if (!p.itemGuid && !(applyHeroMeta && p.hasHeroMeta)) {
                SendJsonError(s, 400, "Bad Request", "missing_preset_target");
                return;
            }
            bool appliedLevel = false;
            bool appliedGold = false;
            bool forged = false;
            bool given = false;
            bool ok = true;

            if (applyHeroMeta && p.hasHeroMeta) {
                appliedLevel = engine->RequestSetLevel(revision, p.heroLevel);
                ok = ok && appliedLevel;
                if (p.gold > 0) {
                    appliedGold = engine->RequestSetGold(revision, p.gold);
                    ok = ok && appliedGold;
                }
            }

            if (hasRef) {
                forged = engine->RequestForgeGodRoll(revision, ref, expectedGuid, p.itemLevel, p.rarity,
                                                     p.potentialGemSlots, p.fusionLinks, p.affixes);
                ok = ok && forged;
            } else if (p.itemGuid != 0) {
                GiveItemRequest g{};
                g.itemGuid = p.itemGuid;
                g.category = FindItemCatByGuid(p.itemGuid);
                g.count = 1;
                g.overrideLevel = true;
                g.level = p.itemLevel;
                g.overrideRarity = true;
                g.rarity = p.rarity;
                given = engine->RequestGiveItem(revision, g);
                ok = ok && given;
            }

            if (!ok) {
                SendJsonError(s, 409, "Conflict", "request_rejected");
                return;
            }
            std::string out = "{\"ok\":true,\"id\":";
            AppendJsonEscaped(out, p.id);
            out += ",\"applied\":{\"level\":";
            AppendJsonBool(out, appliedLevel);
            out += ",\"gold\":";
            AppendJsonBool(out, appliedGold);
            out += ",\"forged\":";
            AppendJsonBool(out, forged);
            out += ",\"given\":";
            AppendJsonBool(out, given);
            out += "}}";
            SendJson(s, 200, "OK", out);
            return;
        }

        // ---- P2: Build Loadouts (One-Click Class / Gear / Cores / Runes / Traits) ----
        if (path == "/api/loadouts/save") {
            const LiveSnapshot snap = engine->GetSnapshot();
            if (!snap.inWorld) {
                SendJsonError(s, 409, "Conflict", "not_in_world");
                return;
            }
            std::string rawName;
            if (!TryGetString(root, "name", rawName)) {
                SendJsonError(s, 400, "Bad Request", "missing_loadout_name");
                return;
            }
            const std::string_view trimmedName = TrimAscii(rawName);
            if (trimmedName.empty()) {
                SendJsonError(s, 400, "Bad Request", "missing_loadout_name");
                return;
            }
            std::string cleanId;
            if (const JsonValue* idVal = root.Find("id")) {
                if (idVal->type != JsonValue::Type::Null) {
                    if (idVal->type != JsonValue::Type::String) {
                        SendJsonError(s, 400, "Bad Request", "invalid_loadout_id");
                        return;
                    }
                    const std::string_view trimmedId = TrimAscii(idVal->strVal);
                    if (!trimmedId.empty()) {
                        cleanId = detail_loadouts::SanitizeId(trimmedId);
                        if (cleanId.empty() || cleanId != trimmedId) {
                            SendJsonError(s, 400, "Bad Request", "invalid_loadout_id");
                            return;
                        }
                    }
                }
            }
            bool includeTraits = true;
            if (const JsonValue* traitsVal = root.Find("includeTraits")) {
                if (traitsVal->type != JsonValue::Type::Bool) {
                    SendJsonError(s, 400, "Bad Request", "invalid_include_traits");
                    return;
                }
                includeTraits = traitsVal->boolVal;
            }

            const std::wstring wideName = detail_loadouts::Utf8ToWide(trimmedName);
            const LoadoutPreset preset = CaptureLoadoutFromSnapshot(snap, wideName, cleanId, includeTraits);

            std::string savedId;
            std::string out;
            {
                std::lock_guard<std::mutex> lock(loadoutsMu);
                if (!SaveLoadout(preset, &savedId, loadoutsPath)) {
                    SendJsonError(s, 500, "Internal Server Error", "loadout_save_failed");
                    return;
                }
                loadoutUpdatedAtMs[savedId] = CurrentEpochMs();
                const std::vector<LoadoutPreset> list = LoadLoadouts(loadoutsPath);
                const std::string msg = englishUi.load(std::memory_order_relaxed)
                    ? ("Saved loadout \"" + std::string(trimmedName) + "\"")
                    : ("\xE5\xB7\xB2\xE4\xBF\x9D\xE5\xAD\x98\xE9\x85\x8D\xE8\xA3\x85\xE3\x80\x8C" +
                       std::string(trimmedName) + "\xE3\x80\x8D");
                out.reserve(list.size() * 768u + 160u);
                out += "{\"ok\":true,\"id\":";
                AppendJsonEscaped(out, savedId);
                out += ",\"message\":";
                AppendJsonEscaped(out, msg);
                out += ",\"loadouts\":";
                AppendLoadoutsArrayJsonLocked(out, list);
                out.push_back('}');
            }
            SendJson(s, 200, "OK", out);
            return;
        }

        if (path == "/api/loadouts/apply") {
            std::string rawId;
            if (!TryGetString(root, "id", rawId)) {
                SendJsonError(s, 400, "Bad Request", "missing_loadout_id");
                return;
            }
            const std::string_view trimmedId = TrimAscii(rawId);
            if (trimmedId.empty()) {
                SendJsonError(s, 400, "Bad Request", "missing_loadout_id");
                return;
            }
            const std::string cleanId = detail_loadouts::SanitizeId(trimmedId);
            if (cleanId.empty() || cleanId != trimmedId) {
                SendJsonError(s, 400, "Bad Request", "invalid_loadout_id");
                return;
            }

            LoadoutPreset found{};
            bool exists = false;
            {
                std::lock_guard<std::mutex> lock(loadoutsMu);
                const std::vector<LoadoutPreset> list = LoadLoadouts(loadoutsPath);
                for (const auto& item : list) {
                    if (item.id == cleanId) {
                        found = item;
                        exists = true;
                        break;
                    }
                }
            }
            if (!exists) {
                SendJsonError(s, 404, "Not Found", "loadout_not_found");
                return;
            }

            const LiveSnapshot snap = engine->GetSnapshot();
            if (!snap.inWorld) {
                SendJsonError(s, 409, "Conflict", "not_in_world");
                return;
            }
            if (!snap.loadoutsAvailable) {
                SendJsonError(s, 409, "Conflict", "loadouts_unavailable");
                return;
            }
            if (snap.inCombat) {
                SendJsonError(s, 409, "Conflict", "in_combat");
                return;
            }
            if (!engine->RequestApplyLoadout(revision, found)) {
                SendJsonError(s, 409, "Conflict", "request_rejected");
                return;
            }

            const std::string nameUtf8 = WideToUtf8(found.name);
            const std::string msg = englishUi.load(std::memory_order_relaxed)
                ? ("Loadout swap requested: \"" + nameUtf8 + "\"")
                : ("\xE5\xB7\xB2\xE6\x8F\x90\xE4\xBA\xA4\xE9\x85\x8D\xE8\xA3\x85\xE5\x88\x87\xE6\x8D\xA2\xE3\x80\x8C" +
                   nameUtf8 + "\xE3\x80\x8D");
            std::string out = "{\"ok\":true,\"id\":";
            AppendJsonEscaped(out, found.id);
            out += ",\"message\":";
            AppendJsonEscaped(out, msg);
            out.push_back('}');
            SendJson(s, 200, "OK", out);
            return;
        }

        if (path == "/api/loadouts/delete") {
            std::string rawId;
            if (!TryGetString(root, "id", rawId)) {
                SendJsonError(s, 400, "Bad Request", "missing_loadout_id");
                return;
            }
            const std::string_view trimmedId = TrimAscii(rawId);
            if (trimmedId.empty()) {
                SendJsonError(s, 400, "Bad Request", "missing_loadout_id");
                return;
            }
            const std::string cleanId = detail_loadouts::SanitizeId(trimmedId);
            if (cleanId.empty() || cleanId != trimmedId) {
                SendJsonError(s, 400, "Bad Request", "invalid_loadout_id");
                return;
            }

            std::string out;
            {
                std::lock_guard<std::mutex> lock(loadoutsMu);
                if (!DeleteLoadout(cleanId, loadoutsPath)) {
                    SendJsonError(s, 404, "Not Found", "loadout_not_found");
                    return;
                }
                loadoutUpdatedAtMs.erase(cleanId);
                const std::vector<LoadoutPreset> list = LoadLoadouts(loadoutsPath);
                const std::string msg = englishUi.load(std::memory_order_relaxed)
                    ? "Loadout deleted"
                    : "\xE5\xB7\xB2\xE5\x88\xA0\xE9\x99\xA4\xE9\x85\x8D\xE8\xA3\x85";
                out.reserve(list.size() * 768u + 160u);
                out += "{\"ok\":true,\"id\":";
                AppendJsonEscaped(out, cleanId);
                out += ",\"message\":";
                AppendJsonEscaped(out, msg);
                out += ",\"loadouts\":";
                AppendLoadoutsArrayJsonLocked(out, list);
                out.push_back('}');
            }
            SendJson(s, 200, "OK", out);
            return;
        }

        SendJsonError(s, 404, "Not Found", "route_not_found");
    }

    void HandleClient(SOCKET s) {
        ApplySocketTimeouts(s, kSocketTimeoutMs);

        HttpRequest req;
        int errStatus = 400;
        const char* errReason = "Bad Request";
        std::string versionErrJson;
        if (!ReadHttpRequest(s, req, errStatus, errReason)) {
            if (!stop.load(std::memory_order_relaxed)) {
                SendJsonError(s, errStatus, errReason,
                              errStatus == 413 ? "body_too_large" :
                              errStatus == 431 ? "headers_too_large" : "bad_request");
            }
        } else if (req.method == "OPTIONS") {
            std::string hdr = "HTTP/1.1 204 No Content\r\nContent-Length: 0\r\nConnection: close\r\n";
            AppendCorsHeaders(hdr);
            hdr += "\r\n";
            SendAll(s, hdr);
        } else if (!IsPublicRoute(req.method, req.path) && !CheckClientVersion(req, versionErrJson)) {
            SendJson(s, 426, "Upgrade Required", versionErrJson);
        } else if (!IsPublicRoute(req.method, req.path) && !CheckRequestPin(req)) {
            SendJsonError(s, 401, "Unauthorized", "pin_required");
        } else if (req.method == "GET" && req.path == "/") {
            const std::string device = DetectDevice(req);
            std::string location = (device == "mobile") ? "/mobile/" : "/pc/";
            if (HasQueryParam(req.query, "pin")) {
                const std::string pinVal = GetQueryParam(req.query, "pin");
                location += "?pin=" + UrlEncodePin(pinVal);
            }
            SendRedirect302(s, location);
        } else if (req.method == "GET" && req.path == "/api/info") {
            HandleApiInfo(s, req);
        } else if (req.method == "GET" && req.path.rfind("/api/assets/", 0) == 0) {
            HandleApiAssets(s, req);
        } else if (req.method == "GET" && req.path.rfind("/api/asset/", 0) == 0) {
            HandleApiAssetByName(s, req);
        } else if (req.method == "GET" && req.path == "/api/catalog/items") {
            std::call_once(itemsOnce, [this]() { itemsJson = BuildItemsCatalogJson(); });
            SendHttpResponse(s, 200, "OK", "application/json; charset=utf-8",
                             itemsJson.data(), itemsJson.size(), true,
                             "Cache-Control: public, max-age=3600\r\n");
        } else if (req.method == "GET" && req.path == "/api/catalog/affixes") {
            std::call_once(affixesOnce, [this]() { affixesJson = BuildAffixesCatalogJson(); });
            SendHttpResponse(s, 200, "OK", "application/json; charset=utf-8",
                             affixesJson.data(), affixesJson.size(), true,
                             "Cache-Control: public, max-age=3600\r\n");
        } else if (req.method == "GET" && req.path == "/api/catalog/classes") {
            std::call_once(classesOnce, [this]() { classesJson = BuildClassesCatalogJson(); });
            SendHttpResponse(s, 200, "OK", "application/json; charset=utf-8",
                             classesJson.data(), classesJson.size(), true,
                             "Cache-Control: public, max-age=3600\r\n");
        } else if (req.method == "GET" && req.path == "/api/catalog/finley") {
            std::call_once(finleyOnce, [this]() { finleyJson = BuildFinleyCatalogJson(); });
            SendHttpResponse(s, 200, "OK", "application/json; charset=utf-8",
                             finleyJson.data(), finleyJson.size(), true,
                             "Cache-Control: public, max-age=3600\r\n");
        } else if (req.method == "GET" && req.path == "/api/catalog/whispers") {
            std::call_once(whispersOnce, [this]() { whispersJson = BuildWhispersCatalogJson(); });
            SendHttpResponse(s, 200, "OK", "application/json; charset=utf-8",
                             whispersJson.data(), whispersJson.size(), true,
                             "Cache-Control: public, max-age=3600\r\n");
        } else if (req.method == "GET" && req.path == "/api/presets") {
            SendJson(s, 200, "OK", BuildPresetsListJson());
        } else if (req.method == "GET" && req.path == "/api/forge/presets") {
            std::lock_guard<std::mutex> lock(forgePresetsMutex);
            const forge::Catalog* rulesPtr = GetForgeCatalogLocked();
            forge::Designs store;
            if (!store.LoadOpt(rulesPtr)) {
                SendJsonError(s, 500, "Internal Server Error", "forge_presets_load_failed");
            } else {
                std::string out = "{\"ok\":true,\"count\":";
                AppendJsonU64(out, store.rows.size());
                out += ",\"presets\":";
                out += store.ExportAllJson();
                out.push_back('}');
                SendJson(s, 200, "OK", out);
            }
        } else if (req.method == "DELETE" && req.path == "/api/forge/presets") {
            std::string id = GetQueryParam(req.query, "id");
            if (id.empty() && !req.body.empty()) {
                JsonValue delRoot;
                if (ParseJson(req.body, delRoot) && delRoot.type == JsonValue::Type::Object) {
                    TryGetString(delRoot, "id", id);
                }
            }
            if (id.empty()) {
                SendJsonError(s, 400, "Bad Request", "missing_preset_id");
            } else {
                std::lock_guard<std::mutex> lock(forgePresetsMutex);
                const forge::Catalog* rulesPtr = GetForgeCatalogLocked();
                forge::Designs store;
                if (!store.RemoveById(id, rulesPtr)) {
                    SendJsonError(s, 404, "Not Found", "preset_not_found");
                } else {
                    SendJsonOk(s);
                }
            }
        } else if (req.method == "GET" && req.path == "/api/loadouts") {
            SendJson(s, 200, "OK", BuildLoadoutsListJson());
        } else if (req.method == "GET" && req.path == "/api/capabilities") {
            HandleApiCapabilities(s);
        } else if (req.method == "GET" && req.path == "/api/snapshot") {
            const LiveSnapshot snap = engine ? engine->GetSnapshot() : LiveSnapshot{};
            const std::string json = SerializeSnapshot(snap, true);
            SendJson(s, 200, "OK", json);
        } else if (req.method == "GET" && req.path == "/api/diagnostics/log") {
            HandleApiDiagnosticsLog(s);
        } else if (req.method == "GET" && req.path == "/api/shortcuts") {
            const LiveSnapshot snap = engine ? engine->GetSnapshot() : LiveSnapshot{};
            const std::string json = SerializeShortcutsOnly(snap);
            SendJson(s, 200, "OK", json);
        } else if (req.method == "GET" && req.path == "/api/events") {
            HandleSse(s);
        } else if (req.method == "GET" && req.path == "/api/updater/status") {
            if (!updater) {
                SendJsonError(s, 503, "Service Unavailable", "updater_unavailable");
            } else {
                SendJson(s, 200, "OK", SerializeUpdaterStatus(updater->GetSnapshot()));
            }
        } else if (req.method == "POST" && IsApiRoute(req.path)) {
            HandleApiPost(s, req);
        } else if (req.method == "GET" && !IsApiRoute(req.path)) {
            HandleStatic(s, req);
        } else if (IsApiRoute(req.path)) {
            SendJsonError(s, 404, "Not Found", "route_not_found");
        } else {
            const char* msg = "Method Not Allowed";
            SendHttpResponse(s, 405, "Method Not Allowed", "text/plain; charset=utf-8",
                             msg, std::strlen(msg), false);
        }

        UnregisterClientSocket(s);
        ::shutdown(s, SD_BOTH);
        ::closesocket(s);

        // Keep Stop() from destroying the condition variable during notification.
        std::lock_guard<std::mutex> lock(clientsMu);
        activeClients.fetch_sub(1, std::memory_order_acq_rel);
        clientsCv.notify_all();
    }

    void AcceptLoop() {
        while (!stop.load(std::memory_order_relaxed)) {
            sockaddr_in clientAddr{};
            int addrLen = sizeof(clientAddr);
            SOCKET clientSock = ::accept(listenSock, reinterpret_cast<sockaddr*>(&clientAddr), &addrLen);
            if (clientSock == INVALID_SOCKET) {
                if (stop.load(std::memory_order_relaxed)) {
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }

            const int prev = activeClients.fetch_add(1, std::memory_order_acq_rel);
            if (prev >= kMaxClients) {
                activeClients.fetch_sub(1, std::memory_order_acq_rel);
                SendJsonError(clientSock, 503, "Service Unavailable", "too_many_clients");
                ::shutdown(clientSock, SD_BOTH);
                ::closesocket(clientSock);
                continue;
            }

            // Disable Nagle for snappy API/SSE delivery.
            int nodelay = 1;
            ::setsockopt(clientSock, IPPROTO_TCP, TCP_NODELAY,
                         reinterpret_cast<const char*>(&nodelay), sizeof(nodelay));

            try {
                RegisterClientSocket(clientSock);
                std::thread([this, clientSock]() {
                    HandleClient(clientSock);
                }).detach();
            } catch (...) {
                UnregisterClientSocket(clientSock);
                activeClients.fetch_sub(1, std::memory_order_acq_rel);
                clientsCv.notify_all();
                ::closesocket(clientSock);
            }
        }
    }

    std::string GetMdnsInstanceName() const {
        return mdnsSafeHost + "." + kMdnsServiceType;
    }

    std::string GetMdnsHostFqdn() const {
        return mdnsSafeHost + ".local.";
    }

    std::vector<std::string> BuildMdnsTxtPairs(const std::vector<NetworkEndpoint>& eps) const {
        const bool pinReq = !GetPinCopy().empty();
        const LiveSnapshot snap = engine ? engine->GetSnapshot() : LiveSnapshot{};
        const char* gameState = snap.inWorld ? "online" : (snap.connected ? "waiting" : "offline");

        std::string ipsCsv;
        const size_t maxIps = std::min<size_t>(eps.size(), 4u);
        for (size_t i = 0; i < maxIps; ++i) {
            if (i > 0) ipsCsv.push_back(',');
            ipsCsv += eps[i].ip;
        }

        std::vector<std::string> txt;
        txt.push_back("v=1");
        txt.push_back("ver=" + WidePtrToUtf8(kTrainerVersion));
        txt.push_back(pinReq ? "pin=1" : "pin=0");
        txt.push_back(std::string("game=") + gameState);
        txt.push_back("host=" + hostName);
        txt.push_back("author=MoonKnight");
        if (!ipsCsv.empty()) {
            txt.push_back("ips=" + ipsCsv);
        }
        return txt;
    }

    void SendMdnsMulticastPacket(const std::vector<uint8_t>& pkt) {
        if (pkt.empty()) return;
        std::lock_guard<std::mutex> lock(mdnsMu);
        if (mdnsSock == INVALID_SOCKET) return;

        sockaddr_in dst{};
        dst.sin_family = AF_INET;
        dst.sin_port = htons(kMdnsPort);
        inet_pton(AF_INET, kMdnsMulticastIp, &dst.sin_addr);

        if (mdnsJoinedIfaces.empty()) {
            ::sendto(mdnsSock, reinterpret_cast<const char*>(pkt.data()),
                     static_cast<int>(pkt.size()), 0,
                     reinterpret_cast<const sockaddr*>(&dst), sizeof(dst));
            return;
        }
        for (uint32_t ifaceNet : mdnsJoinedIfaces) {
            in_addr ifAddr{};
            ifAddr.S_un.S_addr = ifaceNet;
            ::setsockopt(mdnsSock, IPPROTO_IP, IP_MULTICAST_IF,
                         reinterpret_cast<const char*>(&ifAddr), sizeof(ifAddr));
            ::sendto(mdnsSock, reinterpret_cast<const char*>(pkt.data()),
                     static_cast<int>(pkt.size()), 0,
                     reinterpret_cast<const sockaddr*>(&dst), sizeof(dst));
        }
    }

    void SendMdnsUnicastPacket(const std::vector<uint8_t>& pkt, const sockaddr_in& dst) {
        if (pkt.empty()) return;
        std::lock_guard<std::mutex> lock(mdnsMu);
        if (mdnsSock == INVALID_SOCKET) return;
        ::sendto(mdnsSock, reinterpret_cast<const char*>(pkt.data()),
                 static_cast<int>(pkt.size()), 0,
                 reinterpret_cast<const sockaddr*>(&dst), sizeof(dst));
    }

    void SendMdnsAnnouncement(uint32_t ttl) {
        const uint16_t boundPort = port.load(std::memory_order_acquire);
        if (boundPort == 0) return;

        const auto eps = GetOrderedEndpoints();
        const std::string instanceName = GetMdnsInstanceName();
        const std::string hostFqdn = GetMdnsHostFqdn();
        const auto txtPairs = BuildMdnsTxtPairs(eps);

        std::vector<uint8_t> answers;
        if (ttl > 0) {
            AppendDnsPtrRR(answers, kMdnsServicesPtr, kMdnsServiceType, ttl);
        }
        AppendDnsPtrRR(answers, kMdnsServiceType, instanceName, ttl);
        AppendDnsSrvRR(answers, instanceName, boundPort, hostFqdn, ttl);
        AppendDnsTxtRR(answers, instanceName, txtPairs, ttl);
        const size_t beforeA = answers.size();
        AppendDnsARRs(answers, hostFqdn, eps, ttl);

        uint16_t anCount = static_cast<uint16_t>((ttl > 0 ? 4 : 3));
        // Count actual A records appended (6 bytes header overhead + 4 bytes data + encoded name)
        if (answers.size() > beforeA) {
            size_t aCount = 0;
            size_t added = 0;
            for (const auto& ep : eps) {
                if (added >= 6) break;
                in_addr ina{};
                if (inet_pton(AF_INET, ep.ip.c_str(), &ina) == 1) {
                    ++aCount;
                    ++added;
                }
            }
            anCount = static_cast<uint16_t>(anCount + aCount);
        }

        std::vector<uint8_t> pkt;
        pkt.reserve(12 + answers.size());
        WriteU16BE(pkt, 0x0000); // ID
        WriteU16BE(pkt, 0x8400); // QR=1, AA=1
        WriteU16BE(pkt, 0);      // QDCOUNT
        WriteU16BE(pkt, anCount);// ANCOUNT
        WriteU16BE(pkt, 0);      // NSCOUNT
        WriteU16BE(pkt, 0);      // ARCOUNT
        pkt.insert(pkt.end(), answers.begin(), answers.end());
        SendMdnsMulticastPacket(pkt);
    }

    void HandleMdnsQuery(const uint8_t* data, size_t len, const sockaddr_in& sender) {
        if (len < 12) return;
        const uint16_t flags = ReadU16BE(data + 2);
        if ((flags & 0x8000u) != 0) return; // Ignore responses (QR == 1)
        const uint16_t qdCount = ReadU16BE(data + 4);
        if (qdCount == 0 || qdCount > 32) return;

        const std::string servicesNorm = NormalizeDnsName(kMdnsServicesPtr);
        const std::string typeNorm = NormalizeDnsName(kMdnsServiceType);
        const std::string instName = GetMdnsInstanceName();
        const std::string instNorm = NormalizeDnsName(instName);
        const std::string hostFqdn = GetMdnsHostFqdn();
        const std::string hostNorm = NormalizeDnsName(hostFqdn);

        bool wantServicesPtr = false;
        bool wantServicePtr = false;
        bool wantSrv = false;
        bool wantTxt = false;
        bool wantA = false;
        bool unicastReply = false;

        size_t off = 12;
        for (uint16_t q = 0; q < qdCount; ++q) {
            std::string qname;
            size_t nextOff = off;
            if (!ReadDnsName(data, len, off, qname, nextOff) || nextOff + 4 > len) {
                return;
            }
            const uint16_t qtype = ReadU16BE(data + nextOff);
            const uint16_t qclassRaw = ReadU16BE(data + nextOff + 2);
            const bool qu = (qclassRaw & 0x8000u) != 0;
            const uint16_t qclass = static_cast<uint16_t>(qclassRaw & 0x7FFFu);
            off = nextOff + 4;

            if (qclass != kDnsClassIN && qclass != kDnsTypeANY) {
                continue;
            }
            const std::string qNorm = NormalizeDnsName(qname);
            if (qNorm == servicesNorm && (qtype == kDnsTypePTR || qtype == kDnsTypeANY)) {
                wantServicesPtr = true;
                if (qu) unicastReply = true;
            } else if (qNorm == typeNorm && (qtype == kDnsTypePTR || qtype == kDnsTypeANY)) {
                wantServicePtr = true;
                if (qu) unicastReply = true;
            } else if (qNorm == instNorm) {
                if (qtype == kDnsTypeSRV || qtype == kDnsTypeANY) wantSrv = true;
                if (qtype == kDnsTypeTXT || qtype == kDnsTypeANY) wantTxt = true;
                if (qu && (wantSrv || wantTxt)) unicastReply = true;
            } else if (qNorm == hostNorm && (qtype == kDnsTypeA || qtype == kDnsTypeANY)) {
                wantA = true;
                if (qu) unicastReply = true;
            }
        }

        if (!wantServicesPtr && !wantServicePtr && !wantSrv && !wantTxt && !wantA) {
            return;
        }

        const uint16_t boundPort = port.load(std::memory_order_acquire);
        if (boundPort == 0) return;

        const auto eps = GetOrderedEndpoints();
        const auto txtPairs = BuildMdnsTxtPairs(eps);

        std::vector<uint8_t> answers;
        std::vector<uint8_t> additionals;
        uint16_t anCount = 0;
        uint16_t arCount = 0;

        auto countValidA = [&]() -> uint16_t {
            uint16_t c = 0;
            for (const auto& ep : eps) {
                if (c >= 6) break;
                in_addr ina{};
                if (inet_pton(AF_INET, ep.ip.c_str(), &ina) == 1) ++c;
            }
            return c;
        };
        const uint16_t aCount = countValidA();

        if (wantServicesPtr) {
            AppendDnsPtrRR(answers, kMdnsServicesPtr, kMdnsServiceType, kMdnsDefaultTtl);
            ++anCount;
        }
        if (wantServicePtr) {
            AppendDnsPtrRR(answers, kMdnsServiceType, instName, kMdnsDefaultTtl);
            ++anCount;
        }
        if (wantSrv) {
            AppendDnsSrvRR(answers, instName, boundPort, hostFqdn, kMdnsDefaultTtl);
            ++anCount;
        }
        if (wantTxt) {
            AppendDnsTxtRR(answers, instName, txtPairs, kMdnsDefaultTtl);
            ++anCount;
        }
        if (wantA && aCount > 0) {
            AppendDnsARRs(answers, hostFqdn, eps, kMdnsDefaultTtl);
            anCount = static_cast<uint16_t>(anCount + aCount);
        }

        // Attach companion SRV/TXT/A as additionals per RFC 6763 §12.
        if (wantServicePtr) {
            if (!wantSrv) {
                AppendDnsSrvRR(additionals, instName, boundPort, hostFqdn, kMdnsDefaultTtl);
                ++arCount;
            }
            if (!wantTxt) {
                AppendDnsTxtRR(additionals, instName, txtPairs, kMdnsDefaultTtl);
                ++arCount;
            }
            if (!wantA && aCount > 0) {
                AppendDnsARRs(additionals, hostFqdn, eps, kMdnsDefaultTtl);
                arCount = static_cast<uint16_t>(arCount + aCount);
            }
        } else if ((wantSrv || wantTxt) && !wantA && aCount > 0) {
            AppendDnsARRs(additionals, hostFqdn, eps, kMdnsDefaultTtl);
            arCount = static_cast<uint16_t>(arCount + aCount);
        }

        std::vector<uint8_t> pkt;
        pkt.reserve(12 + answers.size() + additionals.size());
        WriteU16BE(pkt, 0x0000);
        WriteU16BE(pkt, 0x8400); // QR=1, AA=1
        WriteU16BE(pkt, 0);
        WriteU16BE(pkt, anCount);
        WriteU16BE(pkt, 0);
        WriteU16BE(pkt, arCount);
        pkt.insert(pkt.end(), answers.begin(), answers.end());
        pkt.insert(pkt.end(), additionals.begin(), additionals.end());

        if (unicastReply) {
            SendMdnsUnicastPacket(pkt, sender);
        } else {
            SendMdnsMulticastPacket(pkt);
        }
    }

    void SleepInterruptibleMs(int totalMs) const {
        int remaining = totalMs;
        while (remaining > 0 && !stop.load(std::memory_order_relaxed)) {
            const int slice = std::min(remaining, 50);
            std::this_thread::sleep_for(std::chrono::milliseconds(slice));
            remaining -= slice;
        }
    }

    void MdnsLoop() {
        // Send 3 unsolicited announcements on start: 0ms, 400ms, 1200ms.
        SendMdnsAnnouncement(kMdnsDefaultTtl);
        SleepInterruptibleMs(400);
        if (!stop.load(std::memory_order_relaxed)) {
            SendMdnsAnnouncement(kMdnsDefaultTtl);
        }
        SleepInterruptibleMs(800);
        if (!stop.load(std::memory_order_relaxed)) {
            SendMdnsAnnouncement(kMdnsDefaultTtl);
        }

        uint8_t rxBuf[1500];
        while (!stop.load(std::memory_order_relaxed)) {
            sockaddr_in sender{};
            int senderLen = sizeof(sender);
            const SOCKET s = mdnsSock;
            if (s == INVALID_SOCKET) {
                break;
            }
            const int n = ::recvfrom(s, reinterpret_cast<char*>(rxBuf), sizeof(rxBuf), 0,
                                     reinterpret_cast<sockaddr*>(&sender), &senderLen);
            if (n <= 0) {
                if (stop.load(std::memory_order_relaxed)) {
                    break;
                }
                continue;
            }
            HandleMdnsQuery(rxBuf, static_cast<size_t>(n), sender);
        }
    }
};

// ============================================================================
// RemoteServer public API
// ============================================================================

RemoteServer::RemoteServer(TrainerEngine* engine, UpdateManager* updater)
    : impl_(std::make_unique<Impl>(engine, updater)) {}

RemoteServer::~RemoteServer() {
    Stop();
}

bool RemoteServer::Start(uint16_t port, const std::string& pin) {
    Stop();

    if (!IsValidPort(static_cast<int>(port))) {
        return false;
    }

    WSADATA wsa{};
    if (::WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        return false;
    }
    impl_->wsaStarted = true;

    impl_->webAssets.Initialize(GetModuleHandleW(nullptr), kWebPakResourceId);
    impl_->npak.LoadFromModule(GetModuleHandleW(nullptr));

    SOCKET ls = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (ls == INVALID_SOCKET) {
        Stop();
        return false;
    }
    int reuse = 1;
    ::setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.S_un.S_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port);

    if (::bind(ls, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR ||
        ::listen(ls, 16) == SOCKET_ERROR) {
        ::closesocket(ls);
        Stop();
        return false;
    }

    sockaddr_in boundAddr{};
    int boundLen = sizeof(boundAddr);
    if (::getsockname(ls, reinterpret_cast<sockaddr*>(&boundAddr), &boundLen) == SOCKET_ERROR) {
        ::closesocket(ls);
        Stop();
        return false;
    }
    const uint16_t actualPort = ntohs(boundAddr.sin_port);

    impl_->listenSock = ls;
    impl_->port.store(actualPort, std::memory_order_release);
    impl_->SetPinValue(pin);
    impl_->stop.store(false, std::memory_order_release);
    impl_->running.store(true, std::memory_order_release);

    // Best-effort mDNS / DNS-SD responder on UDP 5353 (224.0.0.251).
    impl_->mdnsJoinedIfaces.clear();
    SOCKET ms = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (ms != INVALID_SOCKET) {
        ::setsockopt(ms, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
        ApplySocketTimeouts(ms, kUdpRecvTimeoutMs);

        sockaddr_in maddr{};
        maddr.sin_family = AF_INET;
        maddr.sin_addr.S_un.S_addr = htonl(INADDR_ANY);
        maddr.sin_port = htons(kMdnsPort);

        if (::bind(ms, reinterpret_cast<const sockaddr*>(&maddr), sizeof(maddr)) == SOCKET_ERROR) {
            ::closesocket(ms);
            impl_->mdnsRunning.store(false, std::memory_order_release);
        } else {
            DWORD ttl = 255;
            DWORD loop = 1;
            ::setsockopt(ms, IPPROTO_IP, IP_MULTICAST_TTL, reinterpret_cast<const char*>(&ttl), sizeof(ttl));
            ::setsockopt(ms, IPPROTO_IP, IP_MULTICAST_LOOP, reinterpret_cast<const char*>(&loop), sizeof(loop));

            const auto eps = impl_->GetOrderedEndpoints();
            for (const auto& ep : eps) {
                ip_mreq mreq{};
                inet_pton(AF_INET, kMdnsMulticastIp, &mreq.imr_multiaddr);
                if (inet_pton(AF_INET, ep.ip.c_str(), &mreq.imr_interface) != 1) {
                    continue;
                }
                if (::setsockopt(ms, IPPROTO_IP, IP_ADD_MEMBERSHIP,
                                 reinterpret_cast<const char*>(&mreq), sizeof(mreq)) == 0) {
                    impl_->mdnsJoinedIfaces.push_back(mreq.imr_interface.S_un.S_addr);
                }
            }
            if (impl_->mdnsJoinedIfaces.empty()) {
                ip_mreq mreq{};
                inet_pton(AF_INET, kMdnsMulticastIp, &mreq.imr_multiaddr);
                mreq.imr_interface.S_un.S_addr = htonl(INADDR_ANY);
                ::setsockopt(ms, IPPROTO_IP, IP_ADD_MEMBERSHIP,
                             reinterpret_cast<const char*>(&mreq), sizeof(mreq));
            }

            std::lock_guard<std::mutex> lock(impl_->mdnsMu);
            impl_->mdnsSock = ms;
            impl_->mdnsRunning.store(true, std::memory_order_release);
        }
    }

    impl_->acceptThread = std::thread([this]() { impl_->AcceptLoop(); });
    if (impl_->mdnsRunning.load(std::memory_order_acquire)) {
        impl_->mdnsThread = std::thread([this]() { impl_->MdnsLoop(); });
    }
    return true;
}

void RemoteServer::Stop() {
    impl_->stop.store(true, std::memory_order_release);
    impl_->running.store(false, std::memory_order_release);
    impl_->shortcutsLeaseUntilMs.store(0, std::memory_order_release);

    // Send mDNS Goodbye (TTL=0) before tearing down the socket.
    if (impl_->mdnsRunning.load(std::memory_order_acquire)) {
        impl_->SendMdnsAnnouncement(0);
    }
    impl_->mdnsRunning.store(false, std::memory_order_release);

    if (impl_->listenSock != INVALID_SOCKET) {
        ::shutdown(impl_->listenSock, SD_BOTH);
        ::closesocket(impl_->listenSock);
    }
    if (impl_->acceptThread.joinable()) impl_->acceptThread.join();
    impl_->listenSock = INVALID_SOCKET;
    // Registration is complete before the accept thread exits, even for
    // connections whose detached worker has yet to start.
    impl_->ShutdownClientSockets();
    if (impl_->mdnsThread.joinable()) impl_->mdnsThread.join();
    {
        std::lock_guard<std::mutex> lock(impl_->mdnsMu);
        if (impl_->mdnsSock != INVALID_SOCKET) {
            ::closesocket(impl_->mdnsSock);
            impl_->mdnsSock = INVALID_SOCKET;
        }
        impl_->mdnsJoinedIfaces.clear();
    }

    {
        std::unique_lock<std::mutex> lock(impl_->clientsMu);
        impl_->clientsCv.wait(lock, [this]() {
            return impl_->activeClients.load(std::memory_order_acquire) == 0;
        });
    }
    impl_->shortcutsLeaseUntilMs.store(0, std::memory_order_release);

    if (impl_->wsaStarted) {
        ::WSACleanup();
        impl_->wsaStarted = false;
    }
}

bool RemoteServer::IsRunning() const noexcept {
    return impl_->running.load(std::memory_order_acquire);
}

bool RemoteServer::IsMdnsRunning() const noexcept {
    return impl_->mdnsRunning.load(std::memory_order_acquire);
}

uint16_t RemoteServer::GetPort() const noexcept {
    return impl_->port.load(std::memory_order_acquire);
}

std::string RemoteServer::GetPin() const {
    return impl_->GetPinCopy();
}

void RemoteServer::SetPin(const std::string& pin) {
    impl_->SetPinValue(pin);
}

std::vector<NetworkEndpoint> RemoteServer::GetNetworkEndpoints() const {
    return impl_->GetOrderedEndpoints();
}

std::vector<std::string> RemoteServer::GetLanIps() const {
    const auto eps = impl_->GetOrderedEndpoints();
    std::vector<std::string> ips;
    ips.reserve(eps.size());
    for (const auto& ep : eps) {
        ips.push_back(ep.ip);
    }
    return ips;
}

std::string RemoteServer::GetBestLanIp() const {
    const auto eps = impl_->GetOrderedEndpoints();
    if (!eps.empty()) {
        return eps.front().ip;
    }
    return "127.0.0.1";
}

void RemoteServer::SetPreferredIp(const std::string& ip) {
    impl_->SetPreferredIpValue(ip);
}

std::string RemoteServer::GetPreferredIp() const {
    return impl_->GetPreferredIpCopy();
}

std::string RemoteServer::GetConnectUrl() const {
    const auto eps = impl_->GetOrderedEndpoints();
    const std::string primary = eps.empty() ? std::string("127.0.0.1") : eps.front().ip;
    const uint16_t p = impl_->port.load(std::memory_order_acquire);
    const std::string curPin = impl_->GetPinCopy();

    std::string url = "http://" + primary + ":" + std::to_string(p) + "/";
    std::vector<std::string> params;
    if (!curPin.empty()) {
        params.push_back("pin=" + UrlEncodePin(curPin));
    }

    std::string altIps;
    size_t altCount = 0;
    for (const auto& ep : eps) {
        if (ep.ip == primary) continue;
        if (ep.kind != "lan" && ep.kind != "vpn") continue;
        if (altCount >= 3) break;
        if (!altIps.empty()) altIps.push_back(',');
        altIps += ep.ip;
        ++altCount;
    }
    if (!altIps.empty()) {
        params.push_back("ips=" + altIps);
    }

    for (size_t i = 0; i < params.size(); ++i) {
        url += (i == 0 ? "?" : "&");
        url += params[i];
    }
    return url;
}

void RemoteServer::AnnounceMdnsNow() {
    if (impl_->mdnsRunning.load(std::memory_order_acquire)) {
        impl_->SendMdnsAnnouncement(kMdnsDefaultTtl);
    }
}

bool RemoteServer::IsRemoteShortcutsActive() const noexcept {
    const uint64_t until = impl_->shortcutsLeaseUntilMs.load(std::memory_order_acquire);
    return until != 0 && GetTickCount64() < until;
}

int RemoteServer::GetActiveClientCount() const noexcept {
    return impl_->activeClients.load(std::memory_order_acquire);
}

void RemoteServer::SetEnglishUi(bool english) {
    impl_->englishUi.store(english, std::memory_order_release);
}

void RemoteServer::SetLangCallback(std::function<void(bool english)> cb) {
    std::lock_guard<std::mutex> lock(impl_->stateMu);
    impl_->langCallback = std::move(cb);
}

} // namespace nrfw
