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
#include <objbase.h>

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace nrfw {

struct BuildPreset {
    std::string id;
    bool isBuiltin = false;
    std::wstring nameZh;
    std::wstring nameEn;
    std::wstring descZh;
    std::wstring descEn;

    // Optional character snapshot metadata (used when saving/applying full build presets)
    bool hasHeroMeta = false;
    int32_t heroLevel = 40;
    int32_t activeClassId = 12;
    int32_t gold = 0;

    // God-Roll Forge template fields (real Open Beta GUIDs)
    int64_t itemGuid = 0;
    uint8_t itemLevel = 40;
    uint8_t rarity = 2;             // 0=Common, 1=Magic, 2=Plagued, 3=Unique
    uint8_t potentialGemSlots = 2;
    uint8_t fusionLinks = 0;
    bool freeMode = false;
    EditAffixSpec facet{};
    std::vector<EditAffixSpec> affixes;
    std::vector<EditGemSpec> gems;
};

namespace detail_presets {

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

inline std::string SanitizePresetId(std::string_view raw) {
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
                default: return false;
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
            const auto [stop, error] = std::from_chars(s.data(), s.data() + s.size(), out);
            return error == std::errc{} && stop == s.data() + s.size();
        }
        const auto [stop, error] = std::from_chars(p, end, out);
        if (error != std::errc{}) return false;
        p = stop;
        return true;
    }

    template<class T>
    bool ParseBounded(T& dest, int lo, int hi) {
        int64_t n = 0;
        if (!ParseInt64(n) || n < lo || n > hi) return false;
        dest = static_cast<T>(n);
        return true;
    }

    bool ParseBool(bool& out) {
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
        double ignored;
        const auto [stop, error] = std::from_chars(p, end, ignored);
        if (error != std::errc{}) return false;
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
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart < 0 || sz.QuadPart > 1024 * 1024) {
        CloseHandle(h);
        return false;
    }
    out.resize(static_cast<size_t>(sz.QuadPart));
    DWORD read = 0;
    const BOOL ok = out.empty() ? TRUE : ReadFile(h, out.data(), static_cast<DWORD>(out.size()), &read, nullptr);
    CloseHandle(h);
    return ok && read == out.size();
}

inline std::wstring NewFileId() {
    GUID guid{};
    wchar_t text[39]{};
    if (FAILED(CoCreateGuid(&guid)) || !StringFromGUID2(guid, text, 39)) return {};
    return std::wstring(text + 1, 36); // omit braces
}

inline bool WriteWholeFile(const std::wstring& path, std::string_view data, bool replace = true) {
    if (data.empty() || data.size() > 1024 * 1024) return false;
    const auto unique = NewFileId();
    if (unique.empty()) return false;
    const auto tmp = path.substr(0, path.find_last_of(L"\\/") + 1) + unique + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const BOOL ok = WriteFile(h, data.data(), static_cast<DWORD>(data.size()), &written, nullptr);
    if (CloseHandle(h) && ok && written == data.size() &&
        MoveFileExW(tmp.c_str(), path.c_str(), replace ? MOVEFILE_REPLACE_EXISTING : 0)) return true;
    DeleteFileW(tmp.c_str());
    return false;
}

} // namespace detail_presets

class PresetsStore {
public:
    static std::wstring GetPresetsDirectory() {
        wchar_t appData[MAX_PATH] = {};
        const DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", appData, MAX_PATH);
        std::wstring base = (len > 0 && len < MAX_PATH) ? std::wstring(appData, len) : L".";
        if (!base.empty() && base.back() != L'\\' && base.back() != L'/') base.push_back(L'\\');
        base += L"NRFWOpenBetaTrainer\\presets";
        return base;
    }

    // 4 built-in meta God-Roll Forge templates using verified real Open Beta item & affix GUIDs.
    static std::vector<BuildPreset> GetBuiltinTemplates() {
        std::vector<BuildPreset> out;
        out.reserve(4);

        {
            BuildPreset p;
            p.id = "builtin_crit_greatsword";
            p.isBuiltin = true;
            p.nameZh = L"暴击大剑 · 暴行";
            p.nameEn = L"Crit Greatsword · Mayhem";
            p.descZh = L"高爆击/爆伤/破甲终局大剑模板 (Lv40 · 4词条满强化)";
            p.descEn = L"Endgame high-crit, armor-pen greatsword template (Lv40 · 4 maxed affixes)";
            p.hasHeroMeta = true;
            p.heroLevel = 40;
            p.activeClassId = 30; // Knight
            p.itemGuid = 1803458902118588703LL; // Mayhem / 暴行
            p.itemLevel = 40;
            p.rarity = 2;
            p.potentialGemSlots = 2;
            p.fusionLinks = 0;
            p.affixes = {
                {2322257165694503480LL, 3, 10}, // Critical Hit Chance
                {1497191308546585326LL, 3, 10}, // Critical Damage
                {1454564697787309264LL, 3, 10}, // Attack Damage
                {3492237639222721057LL, 3, 10}, // Armor Penetration
            };
            out.push_back(std::move(p));
        }

        {
            BuildPreset p;
            p.id = "builtin_plague_mage";
            p.isBuiltin = true;
            p.nameZh = L"瘟疫法师 · 毒咒巫婆";
            p.nameEn = L"Plague Mage · Cursed Crone";
            p.descZh = L"瘟疫/法术伤害与专注循环法杖模板 (Lv40 · 4词条满强化)";
            p.descEn = L"Plague & spell damage staff with focus loop (Lv40 · 4 maxed affixes)";
            p.hasHeroMeta = true;
            p.heroLevel = 40;
            p.activeClassId = 40; // Plaguebearer
            p.itemGuid = 663141184411472710LL; // Cursed Crone / 毒咒巫婆
            p.itemLevel = 40;
            p.rarity = 2;
            p.potentialGemSlots = 2;
            p.fusionLinks = 0;
            p.affixes = {
                {3585996220352672570LL, 3, 10}, // Plague Damage
                {4129145915823256658LL, 3, 10}, // Spell Damage
                {688592897021009747LL, 3, 10},  // Focus Gain
                {451295366120013860LL, 3, 10},  // Max Focus
            };
            out.push_back(std::move(p));
        }

        {
            BuildPreset p;
            p.id = "builtin_twin_dagger";
            p.isBuiltin = true;
            p.nameZh = L"双匕刺客 · 编织双匕";
            p.nameEn = L"Twin-Dagger Assassin · Braided Anelaces";
            p.descZh = L"背刺回复体力与专注、高暴击双匕首刺杀模板";
            p.descEn = L"Backstab stamina/focus sustain & high-crit twin-dagger build";
            p.hasHeroMeta = true;
            p.heroLevel = 40;
            p.activeClassId = 15; // Assassin
            p.itemGuid = 2501040380264599726LL; // Braided Anelaces / 编织双匕
            p.itemLevel = 40;
            p.rarity = 2;
            p.potentialGemSlots = 2;
            p.fusionLinks = 0;
            p.affixes = {
                {2322257165694503480LL, 3, 10}, // Critical Hit Chance
                {1497191308546585326LL, 3, 10}, // Critical Damage
                {4425643603318192696LL, 3, 10}, // Gain Stamina on Backstab
                {825688558733120311LL, 3, 10},  // Gain Focus on Backstab
            };
            out.push_back(std::move(p));
        }

        {
            BuildPreset p;
            p.id = "builtin_paladin_tank";
            p.isBuiltin = true;
            p.nameZh = L"不灭圣骑 · 残暴殴打";
            p.nameEn = L"Unkillable Paladin · Brutal Maul";
            p.descZh = L"高生命/护甲/格挡抗性与体力恢复坦战模板";
            p.descEn = L"High HP, armor, block DR & stamina recovery tank template";
            p.hasHeroMeta = true;
            p.heroLevel = 40;
            p.activeClassId = 12; // Paladin
            p.itemGuid = 2848412716860606663LL; // Brutal Maul / 残暴殴打
            p.itemLevel = 40;
            p.rarity = 2;
            p.potentialGemSlots = 2;
            p.fusionLinks = 0;
            p.affixes = {
                {703214062522711711LL, 3, 10},  // Max Health
                {3702441068638687988LL, 3, 10}, // Armor
                {972873567230501813LL, 3, 10},  // Damage Resistance while Blocking
                {1289996960710132261LL, 3, 10}, // Stamina Recovery
            };
            out.push_back(std::move(p));
        }

        return out;
    }

    static std::string ExportPresetJson(const BuildPreset& p) {
        using namespace detail_presets;
        std::string j;
        j.reserve(512);
        j += "{\n";
        j += "  \"id\": \"" + JsonEscape(p.id) + "\",\n";
        j += "  \"nameZh\": \"" + JsonEscape(WideToUtf8(p.nameZh)) + "\",\n";
        j += "  \"nameEn\": \"" + JsonEscape(WideToUtf8(p.nameEn)) + "\",\n";
        j += "  \"descZh\": \"" + JsonEscape(WideToUtf8(p.descZh)) + "\",\n";
        j += "  \"descEn\": \"" + JsonEscape(WideToUtf8(p.descEn)) + "\",\n";
        j += "  \"hasHeroMeta\": " + std::string(p.hasHeroMeta ? "true" : "false") + ",\n";
        j += "  \"heroLevel\": " + std::to_string(p.heroLevel) + ",\n";
        j += "  \"activeClassId\": " + std::to_string(p.activeClassId) + ",\n";
        j += "  \"gold\": " + std::to_string(p.gold) + ",\n";
        j += "  \"itemGuid\": \"" + std::to_string(p.itemGuid) + "\",\n";
        j += "  \"itemLevel\": " + std::to_string(p.itemLevel) + ",\n";
        j += "  \"rarity\": " + std::to_string(p.rarity) + ",\n";
        j += "  \"potentialGemSlots\": " + std::to_string(p.potentialGemSlots) + ",\n";
        j += "  \"fusionLinks\": " + std::to_string(p.fusionLinks) + ",\n";
        j += "  \"freeMode\": " + std::string(p.freeMode ? "true" : "false") + ",\n";
        if (p.facet.guid != 0) {
            j += "  \"facet\": {\"guid\":\"" + std::to_string(p.facet.guid) + "\",\"exalt\":" +
                 std::to_string(p.facet.exaltStacks) + ",\"level\":" + std::to_string(p.facet.level) + "},\n";
        }
        j += "  \"affixes\": [";
        for (size_t i = 0; i < p.affixes.size(); ++i) {
            const auto& a = p.affixes[i];
            if (i > 0) j += ", ";
            j += "{\"guid\":\"" + std::to_string(a.guid) + "\",\"exalt\":" +
                 std::to_string(a.exaltStacks) + ",\"level\":" + std::to_string(a.level) + "}";
        }
        j += "]";
        if (!p.gems.empty()) {
            j += ",\n  \"gems\": [";
            for (size_t i = 0; i < p.gems.size(); ++i) {
                const auto& g = p.gems[i];
                if (i > 0) j += ", ";
                j += "{\"gemGuid\":\"" + std::to_string(g.gemGuid) + "\",\"enchGuid\":\"" +
                     std::to_string(g.enchGuid) + "\",\"exalt\":" +
                     std::to_string(g.exaltStacks) + ",\"level\":" + std::to_string(g.level) + "}";
            }
            j += "]";
        }
        j += "\n}\n";
        return j;
    }

    static bool ImportPresetJson(std::string_view json, BuildPreset& out) {
        using namespace detail_presets;
        BuildPreset p;
        JsonCursor c{json.data(), json.data() + json.size()};
        if (!c.Consume('{')) return false;
        c.SkipWs();
        if (c.p < c.end && *c.p == '}') return false;
        std::unordered_set<std::string> fields;
        for (;;) {
            std::string key;
            if (!c.ParseString(key) || !fields.insert(key).second || !c.Consume(':')) return false;
            std::string s;
            int64_t n = 0;
            bool b = false;
            if (key == "id") {
                if (!c.ParseString(p.id) || SanitizePresetId(p.id) != p.id) return false;
            } else if (key == "nameZh") {
                if (!c.ParseString(s)) return false;
                p.nameZh = Utf8ToWide(s);
            } else if (key == "nameEn") {
                if (!c.ParseString(s)) return false;
                p.nameEn = Utf8ToWide(s);
            } else if (key == "descZh") {
                if (!c.ParseString(s)) return false;
                p.descZh = Utf8ToWide(s);
            } else if (key == "descEn") {
                if (!c.ParseString(s)) return false;
                p.descEn = Utf8ToWide(s);
            } else if (key == "hasHeroMeta") {
                if (!c.ParseBool(b)) return false;
                p.hasHeroMeta = b;
            } else if (key == "heroLevel") {
                if (!c.ParseBounded(p.heroLevel, kMinLevel, kMaxLevel)) return false;
            } else if (key == "activeClassId") {
                if (!c.ParseBounded(p.activeClassId, 0, kMaxClassId)) return false;
            } else if (key == "gold") {
                if (!c.ParseBounded(p.gold, 0, kMaxCurrency)) return false;
            } else if (key == "itemGuid") {
                if (!c.ParseInt64(n)) return false;
                p.itemGuid = n;
            } else if (key == "itemLevel") {
                if (!c.ParseBounded(p.itemLevel, kMinItemLevel, kMaxItemLevel)) return false;
            } else if (key == "rarity") {
                if (!c.ParseBounded(p.rarity, 0, 3)) return false;
            } else if (key == "potentialGemSlots") {
                if (!c.ParseBounded(p.potentialGemSlots, 0, kMaxPotentialGemSlots)) return false;
            } else if (key == "fusionLinks") {
                if (!c.ParseBounded(p.fusionLinks, 0, kMaxFusionLinks)) return false;
            } else if (key == "freeMode") {
                if (!c.ParseBool(p.freeMode)) return false;
            } else if (key == "facet") {
                if (!c.Consume('{')) return false;
                EditAffixSpec spec{};
                c.SkipWs();
                if (c.p < c.end && *c.p == '}') {
                    ++c.p;
                } else {
                    for (;;) {
                        std::string fk;
                        if (!c.ParseString(fk) || !c.Consume(':')) return false;
                        if (fk == "guid") { if (!c.ParseInt64(spec.guid)) return false; }
                        else if (fk == "exalt" || fk == "exaltStacks") { if (!c.ParseBounded(spec.exaltStacks, 0, kMaxAffixExalt)) return false; }
                        else if (fk == "level") { if (!c.ParseBounded(spec.level, kMinAffixTier, kMaxAffixTier)) return false; }
                        else if (!c.SkipValue()) return false;
                        if (c.Consume(',')) continue;
                        if (!c.Consume('}')) return false;
                        break;
                    }
                }
                p.facet = spec;
            } else if (key == "gems") {
                if (!c.Consume('[')) return false;
                c.SkipWs();
                if (c.p < c.end && *c.p == ']') {
                    ++c.p;
                } else {
                    for (;;) {
                        if (!c.Consume('{')) return false;
                        EditGemSpec spec{};
                        c.SkipWs();
                        if (c.p < c.end && *c.p == '}') {
                            ++c.p;
                        } else {
                            for (;;) {
                                std::string gk;
                                if (!c.ParseString(gk) || !c.Consume(':')) return false;
                                if (gk == "gemGuid") { if (!c.ParseInt64(spec.gemGuid)) return false; }
                                else if (gk == "enchGuid") { if (!c.ParseInt64(spec.enchGuid)) return false; }
                                else if (gk == "exalt" || gk == "exaltStacks") { if (!c.ParseBounded(spec.exaltStacks, 0, kMaxAffixExalt)) return false; }
                                else if (gk == "level") { if (!c.ParseBounded(spec.level, kMinGemTier, kMaxAffixTier)) return false; }
                                else if (!c.SkipValue()) return false;
                                if (c.Consume(',')) continue;
                                if (!c.Consume('}')) return false;
                                break;
                            }
                        }
                        if (!spec.gemGuid || p.gems.size() >= kMaxItemGems) return false;
                        p.gems.push_back(spec);
                        if (c.Consume(',')) continue;
                        if (!c.Consume(']')) return false;
                        break;
                    }
                }
            } else if (key == "affixes") {
                if (!c.Consume('[')) return false;
                c.SkipWs();
                if (c.p < c.end && *c.p == ']') {
                    ++c.p;
                } else {
                    for (;;) {
                        if (!c.Consume('{')) return false;
                        EditAffixSpec spec{};
                        std::unordered_set<std::string> affixFields;
                        c.SkipWs();
                        if (c.p < c.end && *c.p == '}') {
                            ++c.p;
                        } else {
                            for (;;) {
                                std::string ak;
                                if (!c.ParseString(ak) || !affixFields.insert(ak).second || !c.Consume(':')) return false;
                                if (ak == "guid") {
                                    if (!c.ParseInt64(spec.guid)) return false;
                                } else if (ak == "exalt" || ak == "exaltStacks") {
                                    int16_t stacks = 0;
                                    if (!c.ParseBounded(stacks, 0, kMaxAffixExalt)) return false;
                                    if (affixFields.contains("exalt") && affixFields.contains("exaltStacks") &&
                                        stacks != spec.exaltStacks) return false;
                                    spec.exaltStacks = stacks;
                                } else if (ak == "level") {
                                    if (!c.ParseBounded(spec.level, kMinAffixTier, kMaxAffixTier)) return false;
                                } else {
                                    if (!c.SkipValue()) return false;
                                }
                                if (c.Consume(',')) continue;
                                if (!c.Consume('}')) return false;
                                break;
                            }
                        }
                        if (!spec.guid || p.affixes.size() >= kMaxItemAffixes) return false;
                        p.affixes.push_back(spec);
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
        c.SkipWs();
        if (c.p != c.end || p.id.empty()) return false;
        p.isBuiltin = false;
        out = std::move(p);
        return true;
    }

    static std::vector<BuildPreset> ListPresets(bool includeBuiltins = true) {
        std::vector<BuildPreset> list;
        if (includeBuiltins) {
            list = GetBuiltinTemplates();
        }
        const std::wstring dir = GetPresetsDirectory();
        const std::wstring pattern = dir + L"\\*.json";
        WIN32_FIND_DATAW fd{};
        HANDLE hFind = FindFirstFileW(pattern.c_str(), &fd);
        if (hFind != INVALID_HANDLE_VALUE) {
            do {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                std::string raw;
                if (detail_presets::ReadWholeFile(dir + L"\\" + fd.cFileName, raw)) {
                    BuildPreset p;
                    if (ImportPresetJson(raw, p)) {
                        list.push_back(std::move(p));
                    }
                }
            } while (FindNextFileW(hFind, &fd));
            FindClose(hFind);
        }
        return list;
    }

    static bool LoadPreset(std::string_view id, BuildPreset& out) {
        for (auto& b : GetBuiltinTemplates()) {
            if (b.id == id) {
                out = std::move(b);
                return true;
            }
        }
        const std::string clean = detail_presets::SanitizePresetId(id);
        if (clean.empty() || clean != id) return false;
        const std::wstring path = GetPresetsDirectory() + L"\\" + detail_presets::Utf8ToWide(clean) + L".json";
        std::string raw;
        if (!detail_presets::ReadWholeFile(path, raw)) return false;
        return ImportPresetJson(raw, out);
    }

    static bool SavePreset(const BuildPreset& input, std::string* outId = nullptr) {
        BuildPreset copy = input;
        copy.isBuiltin = false;
        if (detail_presets::SanitizePresetId(copy.id) != copy.id) return false;
        // Desktop and companion imports may save several files in one clock tick.
        const bool replace = !copy.id.empty() && !copy.id.starts_with("builtin_");
        if (!replace) {
            const auto unique = detail_presets::NewFileId();
            if (unique.empty()) return false;
            copy.id = "preset_" + detail_presets::WideToUtf8(unique);
        }
        const std::wstring dir = GetPresetsDirectory();
        if (!detail_presets::EnsureDirectoryRecursive(dir)) return false;
        const std::wstring path = dir + L"\\" + detail_presets::Utf8ToWide(copy.id) + L".json";
        const std::string json = ExportPresetJson(copy);
        // Native snapshots do not pass through the HTTP import validator.
        // Never replace a usable file with one that the list cannot read back.
        BuildPreset checked;
        if (!ImportPresetJson(json, checked)) return false;
        if (!detail_presets::WriteWholeFile(path, json, replace)) return false;
        if (outId) *outId = copy.id;
        return true;
    }

    static bool DeletePreset(std::string_view id) {
        const std::string clean = detail_presets::SanitizePresetId(id);
        if (clean.empty() || clean != id || clean.rfind("builtin_", 0) == 0) return false;
        const std::wstring path = GetPresetsDirectory() + L"\\" + detail_presets::Utf8ToWide(clean) + L".json";
        return DeleteFileW(path.c_str()) != 0;
    }
};

} // namespace nrfw
