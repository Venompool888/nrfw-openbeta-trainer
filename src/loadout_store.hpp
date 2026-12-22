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
#include "trainer_api.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace nrfw {

enum class LoadoutMatchTier : uint8_t {
    None = 0,
    ExactRef = 1,       // Tier 1: itemRef == target.itemRef && itemGuid == target.itemGuid
    ExactRoll = 2,      // Tier 2: itemGuid + rarity + level + affixSig match
    FallbackBestLv = 3, // Tier 3: same itemGuid, highest level
};

struct LoadoutMatchResult {
    LoadoutMatchTier tier = LoadoutMatchTier::None;
    ItemRefHandle resolvedRef{};
    int32_t bagIndex = -1;
};

// Deterministic 64-bit FNV-1a signature over an item's affixes + facet (zero exceptions).
inline uint64_t ComputeBagItemAffixSignature(const BagItemSnapshot& item) noexcept {
    constexpr uint64_t kOffsetBasis = 14695981039346656037ULL;
    constexpr uint64_t kPrime = 1099511628211ULL;
    auto mix = [](uint64_t h, uint64_t v) noexcept {
        for (int i = 0; i < 8; ++i) {
            h ^= (v >> (i * 8)) & 0xFFu;
            h *= kPrime;
        }
        return h;
    };
    uint64_t h = kOffsetBasis;
    const size_t n = std::min<size_t>(item.affixCount, kMaxItemAffixes);
    h = mix(h, static_cast<uint64_t>(n));
    for (size_t i = 0; i < n; ++i) {
        const auto& a = item.affixes[i];
        const uint64_t key = (a.guid != 0)
            ? static_cast<uint64_t>(a.guid)
            : static_cast<uint64_t>(a.smallRefId);
        h = mix(h, key);
        const uint64_t roll = (static_cast<uint64_t>(static_cast<uint16_t>(a.exaltStacks)) << 16) |
                              static_cast<uint64_t>(static_cast<uint16_t>(a.level));
        h = mix(h, roll);
    }
    const uint64_t facetKey = (item.facet.guid != 0)
        ? static_cast<uint64_t>(item.facet.guid)
        : static_cast<uint64_t>(item.facet.smallRefId);
    h = mix(h, facetKey);
    return h;
}

// 3-tier bag item matcher for Loadout application:
//  Tier 1: Exact itemRef + itemGuid
//  Tier 2: Exact itemGuid + rarity + level + affixSig
//  Tier 3: Same itemGuid, highest level (tie-break: rarity, then earliest bag slot)
// Skips any ItemRefHandle already present in usedRefs to prevent duplicate slot binding.
inline LoadoutMatchResult MatchLoadoutItemInBag(
    const LoadoutEquipmentSlot& target,
    const BagItemSnapshot* bag,
    size_t bagCount,
    const std::vector<ItemRefHandle>& usedRefs) noexcept {
    LoadoutMatchResult res{};
    if (!bag || bagCount == 0 || target.empty || target.itemGuid == 0) {
        return res;
    }
    auto isUsed = [&](const ItemRefHandle& ref) noexcept {
        for (const auto& u : usedRefs) {
            if (u == ref) return true;
        }
        return false;
    };

    // Tier 1: exact ItemRef + ItemGuid
    if (target.itemRef.Valid()) {
        for (size_t i = 0; i < bagCount; ++i) {
            const auto& it = bag[i];
            if (it.itemRef == target.itemRef && it.itemGuid == target.itemGuid && !isUsed(it.itemRef)) {
                res.tier = LoadoutMatchTier::ExactRef;
                res.resolvedRef = it.itemRef;
                res.bagIndex = static_cast<int32_t>(i);
                return res;
            }
        }
    }

    // Tier 2: itemGuid + rarity + level + affixSig
    for (size_t i = 0; i < bagCount; ++i) {
        const auto& it = bag[i];
        if (!it.itemRef.Valid() || isUsed(it.itemRef)) continue;
        if (it.itemGuid == target.itemGuid &&
            it.rarity == target.rarity &&
            it.level == target.level &&
            ComputeBagItemAffixSignature(it) == target.affixSig) {
            res.tier = LoadoutMatchTier::ExactRoll;
            res.resolvedRef = it.itemRef;
            res.bagIndex = static_cast<int32_t>(i);
            return res;
        }
    }

    // Tier 3: same itemGuid, highest level (tie-break: rarity, then earliest slotIndex)
    int32_t bestIdx = -1;
    for (size_t i = 0; i < bagCount; ++i) {
        const auto& it = bag[i];
        if (!it.itemRef.Valid() || it.itemGuid != target.itemGuid || isUsed(it.itemRef)) continue;
        if (bestIdx < 0) {
            bestIdx = static_cast<int32_t>(i);
            continue;
        }
        const auto& cur = bag[static_cast<size_t>(bestIdx)];
        if (it.level > cur.level ||
            (it.level == cur.level && it.rarity > cur.rarity) ||
            (it.level == cur.level && it.rarity == cur.rarity && it.slotIndex < cur.slotIndex)) {
            bestIdx = static_cast<int32_t>(i);
        }
    }
    if (bestIdx >= 0) {
        res.tier = LoadoutMatchTier::FallbackBestLv;
        res.resolvedRef = bag[static_cast<size_t>(bestIdx)].itemRef;
        res.bagIndex = bestIdx;
    }
    return res;
}

namespace detail_loadouts {

inline std::wstring Utf8ToWide(std::string_view s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

inline std::string WideToUtf8(std::wstring_view s) {
    if (s.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n, nullptr, nullptr);
    return out;
}

inline std::string JsonEscape(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
        case '\"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char buf[8];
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

inline std::string SanitizeId(std::string_view raw) {
    std::string out;
    out.reserve(raw.size());
    for (unsigned char c : raw) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_') {
            out.push_back(static_cast<char>(c));
        } else if (c == ' ' || c == '.') {
            out.push_back('_');
        }
        if (out.size() >= 64) break;
    }
    return out;
}

inline void AppendUtf8Codepoint(std::string& out, uint32_t cp) {
    if (cp <= 0x7Fu) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | ((cp >> 6) & 0x1Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | ((cp >> 12) & 0x0Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0x10FFFFu) {
        out.push_back(static_cast<char>(0xF0u | ((cp >> 18) & 0x07u)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}

struct JsonCursor {
    const char* p = nullptr;
    const char* end = nullptr;

    void SkipWs() noexcept {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
    }

    bool Consume(char ch) noexcept {
        SkipWs();
        if (p < end && *p == ch) {
            ++p;
            return true;
        }
        return false;
    }

    bool ParseHex4(uint32_t& out) noexcept {
        if (end - p < 4) return false;
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            char c = p[i];
            uint32_t d = 0;
            if (c >= '0' && c <= '9') d = static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') d = static_cast<uint32_t>(10 + (c - 'a'));
            else if (c >= 'A' && c <= 'F') d = static_cast<uint32_t>(10 + (c - 'A'));
            else return false;
            v = (v << 4) | d;
        }
        p += 4;
        out = v;
        return true;
    }

    bool ParseString(std::string& out) {
        out.clear();
        SkipWs();
        if (p >= end || *p != '\"') return false;
        ++p;
        while (p < end) {
            char c = *p++;
            if (c == '\"') return true;
            if (c == '\\') {
                if (p >= end) return false;
                char esc = *p++;
                switch (esc) {
                case '\"': out.push_back('\"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    uint32_t cp = 0;
                    if (!ParseHex4(cp)) return false;
                    if (cp >= 0xD800u && cp <= 0xDBFFu && end - p >= 6 && p[0] == '\\' && p[1] == 'u') {
                        p += 2;
                        uint32_t low = 0;
                        if (ParseHex4(low) && low >= 0xDC00u && low <= 0xDFFFu) {
                            cp = 0x10000u + (((cp - 0xD800u) << 10) | (low - 0xDC00u));
                        }
                    }
                    AppendUtf8Codepoint(out, cp);
                    break;
                }
                default: out.push_back(esc); break;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool ParseInt64(int64_t& out) {
        SkipWs();
        if (p >= end) return false;
        if (*p == '\"') {
            std::string s;
            if (!ParseString(s)) return false;
            if (s.empty()) { out = 0; return true; }
            char* stop = nullptr;
            out = std::strtoll(s.c_str(), &stop, 10);
            return stop != s.c_str();
        }
        char* stop = nullptr;
        out = std::strtoll(p, &stop, 10);
        if (stop == p || stop > end) return false;
        p = stop;
        return true;
    }

    bool ParseUint64(uint64_t& out) {
        SkipWs();
        if (p >= end) return false;
        if (*p == '\"') {
            std::string s;
            if (!ParseString(s)) return false;
            if (s.empty()) { out = 0; return true; }
            char* stop = nullptr;
            out = std::strtoull(s.c_str(), &stop, 10);
            return stop != s.c_str();
        }
        char* stop = nullptr;
        out = std::strtoull(p, &stop, 10);
        if (stop == p || stop > end) return false;
        p = stop;
        return true;
    }

    bool ParseBool(bool& out) noexcept {
        SkipWs();
        if (end - p >= 4 && std::memcmp(p, "true", 4) == 0) {
            out = true;
            p += 4;
            return true;
        }
        if (end - p >= 5 && std::memcmp(p, "false", 5) == 0) {
            out = false;
            p += 5;
            return true;
        }
        return false;
    }

    bool SkipValue() {
        SkipWs();
        if (p >= end) return false;
        if (*p == '\"') {
            std::string dummy;
            return ParseString(dummy);
        }
        if (*p == '{') {
            ++p;
            SkipWs();
            if (p < end && *p == '}') { ++p; return true; }
            while (p < end) {
                std::string k;
                if (!ParseString(k) || !Consume(':') || !SkipValue()) return false;
                if (Consume(',')) continue;
                return Consume('}');
            }
            return false;
        }
        if (*p == '[') {
            ++p;
            SkipWs();
            if (p < end && *p == ']') { ++p; return true; }
            while (p < end) {
                if (!SkipValue()) return false;
                if (Consume(',')) continue;
                return Consume(']');
            }
            return false;
        }
        if (end - p >= 4 && std::memcmp(p, "true", 4) == 0) { p += 4; return true; }
        if (end - p >= 5 && std::memcmp(p, "false", 5) == 0) { p += 5; return true; }
        if (end - p >= 4 && std::memcmp(p, "null", 4) == 0) { p += 4; return true; }
        char* stop = nullptr;
        (void)std::strtod(p, &stop);
        if (stop == p || stop > end) return false;
        p = stop;
        return true;
    }
};

inline bool EnsureDirectoryRecursive(const std::wstring& dir) {
    if (dir.empty()) return false;
    const DWORD attrs = GetFileAttributesW(dir.c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY)) return true;
    const size_t sep = dir.find_last_of(L"\\/");
    if (sep != std::wstring::npos && sep > 2) {
        EnsureDirectoryRecursive(dir.substr(0, sep));
    }
    return CreateDirectoryW(dir.c_str(), nullptr) != 0 || GetLastError() == ERROR_ALREADY_EXISTS;
}

inline bool ReadWholeFile(const std::wstring& path, std::string& out) {
    out.clear();
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart < 0 || sz.QuadPart > 4 * 1024 * 1024) {
        CloseHandle(h);
        return false;
    }
    out.resize(static_cast<size_t>(sz.QuadPart));
    DWORD read = 0;
    const BOOL ok = out.empty() ? TRUE : ReadFile(h, out.data(), static_cast<DWORD>(out.size()), &read, nullptr);
    CloseHandle(h);
    return ok && read == out.size();
}

inline bool WriteWholeFileAtomic(const std::wstring& path, std::string_view data) {
    const size_t sep = path.find_last_of(L"\\/");
    if (sep != std::wstring::npos && sep > 0) {
        if (!EnsureDirectoryRecursive(path.substr(0, sep))) return false;
    }
    const std::wstring tmpPath = path + L".tmp";
    HANDLE h = CreateFileW(tmpPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const BOOL ok = data.empty() ? TRUE : WriteFile(h, data.data(), static_cast<DWORD>(data.size()), &written, nullptr);
    if (ok) {
        FlushFileBuffers(h);
    }
    CloseHandle(h);
    if (!ok || written != data.size()) {
        DeleteFileW(tmpPath.c_str());
        return false;
    }
    if (!MoveFileExW(tmpPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmpPath.c_str());
        return false;
    }
    return true;
}

template <size_t N>
inline bool ParseGuidArray(JsonCursor& c, std::array<int64_t, N>& out) {
    out.fill(0);
    if (!c.Consume('[')) return false;
    c.SkipWs();
    if (c.p < c.end && *c.p == ']') {
        ++c.p;
        return true;
    }
    size_t idx = 0;
    while (c.p < c.end) {
        int64_t v = 0;
        if (!c.ParseInt64(v)) return false;
        if (idx < N) out[idx] = v;
        ++idx;
        if (c.Consume(',')) continue;
        return c.Consume(']');
    }
    return false;
}

inline bool ParseEquipmentArray(JsonCursor& c, std::vector<LoadoutEquipmentSlot>& out) {
    out.clear();
    if (!c.Consume('[')) return false;
    c.SkipWs();
    if (c.p < c.end && *c.p == ']') {
        ++c.p;
        return true;
    }
    while (c.p < c.end) {
        if (!c.Consume('{')) return false;
        LoadoutEquipmentSlot slot{};
        c.SkipWs();
        if (c.p < c.end && *c.p == '}') {
            ++c.p;
        } else {
            while (c.p < c.end) {
                std::string k;
                if (!c.ParseString(k) || !c.Consume(':')) return false;
                if (k == "slot") {
                    int64_t v = -1;
                    if (!c.ParseInt64(v)) return false;
                    slot.slot = static_cast<int32_t>(v);
                } else if (k == "empty") {
                    if (!c.ParseBool(slot.empty)) return false;
                } else if (k == "itemRef") {
                    if (!c.Consume('{')) return false;
                    c.SkipWs();
                    if (c.p < c.end && *c.p == '}') {
                        ++c.p;
                    } else {
                        while (c.p < c.end) {
                            std::string rk;
                            if (!c.ParseString(rk) || !c.Consume(':')) return false;
                            if (rk == "index") {
                                int64_t v = 0;
                                if (!c.ParseInt64(v)) return false;
                                slot.itemRef.index = static_cast<int32_t>(v);
                            } else if (rk == "version") {
                                int64_t v = 0;
                                if (!c.ParseInt64(v)) return false;
                                slot.itemRef.version = static_cast<int32_t>(v);
                            } else {
                                if (!c.SkipValue()) return false;
                            }
                            if (c.Consume(',')) continue;
                            if (!c.Consume('}')) return false;
                            break;
                        }
                    }
                } else if (k == "itemGuid") {
                    if (!c.ParseInt64(slot.itemGuid)) return false;
                } else if (k == "level") {
                    int64_t v = 0;
                    if (!c.ParseInt64(v)) return false;
                    slot.level = static_cast<uint8_t>(std::clamp<int64_t>(v, 0, kMaxItemLevel));
                } else if (k == "rarity") {
                    int64_t v = 0;
                    if (!c.ParseInt64(v)) return false;
                    slot.rarity = static_cast<uint8_t>(std::clamp<int64_t>(v, 0, 3));
                } else if (k == "affixSig") {
                    if (!c.ParseUint64(slot.affixSig)) return false;
                } else {
                    if (!c.SkipValue()) return false;
                }
                if (c.Consume(',')) continue;
                if (!c.Consume('}')) return false;
                break;
            }
        }
        if (slot.slot >= 0 && slot.slot < 36 && out.size() < 36) {
            out.push_back(slot);
        }
        if (c.Consume(',')) continue;
        return c.Consume(']');
    }
    return false;
}

inline bool ParseOneLoadout(JsonCursor& c, LoadoutPreset& out) {
    LoadoutPreset p{};
    if (!c.Consume('{')) return false;
    c.SkipWs();
    if (c.p < c.end && *c.p == '}') {
        ++c.p;
        return false;
    }
    while (c.p < c.end) {
        std::string k;
        if (!c.ParseString(k) || !c.Consume(':')) return false;
        if (k == "schemaVersion") {
            int64_t v = 1;
            if (!c.ParseInt64(v)) return false;
            p.schemaVersion = static_cast<int32_t>(v);
        } else if (k == "id") {
            std::string s;
            if (!c.ParseString(s)) return false;
            p.id = SanitizeId(s);
        } else if (k == "name") {
            std::string s;
            if (!c.ParseString(s)) return false;
            p.name = Utf8ToWide(s);
        } else if (k == "boundClassId") {
            int64_t v = 0;
            if (!c.ParseInt64(v)) return false;
            p.boundClassId = static_cast<int32_t>(std::clamp<int64_t>(v, 0, kMaxClassId));
        } else if (k == "activeHandIndex") {
            int64_t v = 0;
            if (!c.ParseInt64(v)) return false;
            p.activeHandIndex = static_cast<int32_t>(std::clamp<int64_t>(v, 0, 2));
        } else if (k == "includeTraits") {
            if (!c.ParseBool(p.includeTraits)) return false;
        } else if (k == "equipment") {
            if (!ParseEquipmentArray(c, p.equipment)) return false;
        } else if (k == "cores") {
            if (!ParseGuidArray(c, p.cores)) return false;
        } else if (k == "utilityRunes") {
            if (!ParseGuidArray(c, p.utilityRunes)) return false;
        } else if (k == "classTraits") {
            if (!ParseGuidArray(c, p.classTraits)) return false;
        } else {
            if (!c.SkipValue()) return false;
        }
        if (c.Consume(',')) continue;
        if (!c.Consume('}')) return false;
        break;
    }
    if (p.id.empty()) return false;
    out = std::move(p);
    return true;
}

template <size_t N>
inline void AppendGuidArrayJson(std::string& j, const std::array<int64_t, N>& arr) {
    j += "[";
    for (size_t i = 0; i < N; ++i) {
        if (i > 0) j += ", ";
        j += "\"";
        j += std::to_string(arr[i]);
        j += "\"";
    }
    j += "]";
}

} // namespace detail_loadouts

inline std::wstring GetLoadoutsFilePath() {
    wchar_t appData[MAX_PATH] = {};
    const DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", appData, MAX_PATH);
    std::wstring base = (len > 0 && len < MAX_PATH) ? std::wstring(appData, len) : L".";
    if (!base.empty() && base.back() != L'\\' && base.back() != L'/') base.push_back(L'\\');
    base += L"NRFWOpenBetaTrainer\\loadouts.json";
    return base;
}

inline std::string SerializeLoadoutsJson(const std::vector<LoadoutPreset>& list) {
    using namespace detail_loadouts;
    std::string j;
    j.reserve(256 + list.size() * 768);
    j += "{\n  \"schemaVersion\": 1,\n  \"loadouts\": [\n";
    for (size_t idx = 0; idx < list.size(); ++idx) {
        const auto& p = list[idx];
        if (idx > 0) j += ",\n";
        j += "    {\n";
        j += "      \"schemaVersion\": " + std::to_string(p.schemaVersion > 0 ? p.schemaVersion : 1) + ",\n";
        j += "      \"id\": \"" + JsonEscape(p.id) + "\",\n";
        j += "      \"name\": \"" + JsonEscape(WideToUtf8(p.name)) + "\",\n";
        j += "      \"boundClassId\": " + std::to_string(p.boundClassId) + ",\n";
        j += "      \"activeHandIndex\": " + std::to_string(std::clamp(p.activeHandIndex, 0, 2)) + ",\n";
        j += "      \"includeTraits\": " + std::string(p.includeTraits ? "true" : "false") + ",\n";
        j += "      \"equipment\": [";
        for (size_t ei = 0; ei < p.equipment.size(); ++ei) {
            const auto& eq = p.equipment[ei];
            if (ei > 0) j += ", ";
            j += "{\"slot\":" + std::to_string(eq.slot) +
                 ",\"empty\":" + std::string(eq.empty ? "true" : "false") +
                 ",\"itemRef\":{\"index\":" + std::to_string(eq.itemRef.index) +
                 ",\"version\":" + std::to_string(eq.itemRef.version) + "}" +
                 ",\"itemGuid\":\"" + std::to_string(eq.itemGuid) + "\"" +
                 ",\"level\":" + std::to_string(eq.level) +
                 ",\"rarity\":" + std::to_string(eq.rarity) +
                 ",\"affixSig\":\"" + std::to_string(eq.affixSig) + "\"}";
        }
        j += "],\n";
        j += "      \"cores\": ";
        AppendGuidArrayJson(j, p.cores);
        j += ",\n      \"utilityRunes\": ";
        AppendGuidArrayJson(j, p.utilityRunes);
        j += ",\n      \"classTraits\": ";
        AppendGuidArrayJson(j, p.classTraits);
        j += "\n    }";
    }
    j += "\n  ]\n}\n";
    return j;
}

inline bool ParseLoadoutsJson(std::string_view json, std::vector<LoadoutPreset>& out) {
    using namespace detail_loadouts;
    out.clear();
    JsonCursor c{json.data(), json.data() + json.size()};
    if (!c.Consume('{')) return false;
    c.SkipWs();
    if (c.p < c.end && *c.p == '}') {
        ++c.p;
        return true;
    }
    while (c.p < c.end) {
        std::string key;
        if (!c.ParseString(key) || !c.Consume(':')) return false;
        if (key == "loadouts") {
            if (!c.Consume('[')) return false;
            c.SkipWs();
            if (c.p < c.end && *c.p == ']') {
                ++c.p;
            } else {
                while (c.p < c.end) {
                    LoadoutPreset p{};
                    if (!ParseOneLoadout(c, p)) return false;
                    out.push_back(std::move(p));
                    if (c.Consume(',')) continue;
                    if (!c.Consume(']')) return false;
                    break;
                }
            }
        } else {
            if (!c.SkipValue()) return false;
        }
        if (c.Consume(',')) continue;
        if (!c.Consume('}')) return false;
        break;
    }
    return true;
}

inline std::vector<LoadoutPreset> LoadLoadouts(const std::wstring& customPath = L"") {
    const std::wstring path = customPath.empty() ? GetLoadoutsFilePath() : customPath;
    std::string raw;
    std::vector<LoadoutPreset> list;
    if (!detail_loadouts::ReadWholeFile(path, raw)) {
        return list;
    }
    if (!ParseLoadoutsJson(raw, list)) {
        list.clear();
    }
    return list;
}

inline bool SaveLoadout(const LoadoutPreset& input, std::string* outId = nullptr, const std::wstring& customPath = L"") {
    const std::wstring path = customPath.empty() ? GetLoadoutsFilePath() : customPath;
    std::vector<LoadoutPreset> list = LoadLoadouts(path);

    LoadoutPreset copy = input;
    copy.schemaVersion = 1;
    copy.activeHandIndex = std::clamp(copy.activeHandIndex, 0, 2);
    copy.id = detail_loadouts::SanitizeId(copy.id);
    if (copy.id.empty()) {
        static uint32_t seq = 0;
        char gen[64];
        std::snprintf(gen, sizeof(gen), "loadout_%llu_%u",
                      static_cast<unsigned long long>(GetTickCount64()), ++seq);
        copy.id = gen;
    }
    if (copy.name.empty()) {
        copy.name = detail_loadouts::Utf8ToWide(copy.id);
    }

    bool replaced = false;
    for (auto& existing : list) {
        if (existing.id == copy.id) {
            existing = copy;
            replaced = true;
            break;
        }
    }
    if (!replaced) {
        list.push_back(copy);
    }

    const std::string json = SerializeLoadoutsJson(list);
    if (!detail_loadouts::WriteWholeFileAtomic(path, json)) {
        return false;
    }
    if (outId) *outId = copy.id;
    return true;
}

inline bool DeleteLoadout(std::string_view id, const std::wstring& customPath = L"") {
    const std::string clean = detail_loadouts::SanitizeId(id);
    if (clean.empty()) return false;
    const std::wstring path = customPath.empty() ? GetLoadoutsFilePath() : customPath;
    std::vector<LoadoutPreset> list = LoadLoadouts(path);
    const size_t before = list.size();
    list.erase(
        std::remove_if(list.begin(), list.end(), [&](const LoadoutPreset& p) { return p.id == clean; }),
        list.end());
    if (list.size() == before) return false;
    return detail_loadouts::WriteWholeFileAtomic(path, SerializeLoadoutsJson(list));
}

inline bool RenameLoadout(std::string_view id, const std::wstring& newName, const std::wstring& customPath = L"") {
    const std::string clean = detail_loadouts::SanitizeId(id);
    if (clean.empty() || newName.empty()) return false;
    const std::wstring path = customPath.empty() ? GetLoadoutsFilePath() : customPath;
    std::vector<LoadoutPreset> list = LoadLoadouts(path);
    bool found = false;
    for (auto& p : list) {
        if (p.id == clean) {
            p.name = newName;
            found = true;
            break;
        }
    }
    if (!found) return false;
    return detail_loadouts::WriteWholeFileAtomic(path, SerializeLoadoutsJson(list));
}

inline LoadoutPreset CaptureLoadoutFromSnapshot(
    const LiveSnapshot& snap,
    const std::wstring& name,
    std::string_view id = {},
    bool includeTraits = true) {
    LoadoutPreset p{};
    p.schemaVersion = 1;
    p.id = detail_loadouts::SanitizeId(id);
    p.name = name;
    p.boundClassId = snap.activeClassId;
    p.activeHandIndex = std::clamp(snap.activeHandIndex, 0, 2);
    p.includeTraits = includeTraits;
    p.cores = snap.equippedCores;
    p.utilityRunes = snap.utilityRunes;
    p.classTraits = snap.classTraits;

    p.equipment.reserve(kLoadoutCoreEquipSlots.size());
    for (int32_t slot : kLoadoutCoreEquipSlots) {
        LoadoutEquipmentSlot entry{};
        entry.slot = slot;
        entry.empty = true;
        for (const auto& bagItem : snap.bagItems) {
            if (bagItem.equipped && bagItem.equipSlotIndex == slot) {
                entry.empty = false;
                entry.itemRef = bagItem.itemRef;
                entry.itemGuid = bagItem.itemGuid;
                entry.level = bagItem.level;
                entry.rarity = bagItem.rarity;
                entry.affixSig = ComputeBagItemAffixSignature(bagItem);
                break;
            }
        }
        p.equipment.push_back(entry);
    }
    return p;
}

} // namespace nrfw
