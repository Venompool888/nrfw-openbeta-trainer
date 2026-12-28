// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% FREE / NOT FOR SALE. See LICENSE and NOTICE.
#pragma once

#include "item_catalog.hpp"
#include "presets_store.hpp"
#include "web_assets_loader.hpp"
#include <array>
#include <cmath>
#include <cwctype>
#include <map>

namespace nrfw::forge {

// Decode only the data tables in the embedded resource, once on first use.
// Keep 64-bit asset IDs as integers throughout, including in user presets.
using Cursor = detail_presets::JsonCursor;
template<class Fn> bool Object(Cursor& c, Fn read) {
    if (!c.Consume('{')) return false;
    if (c.Consume('}')) return true;
    std::string key;
    do {
        if (!c.ParseString(key) || !c.Consume(':') || !read(key)) return false;
    } while (c.Consume(','));
    return c.Consume('}');
}
template<class Fn> bool Array(Cursor& c, Fn read) {
    if (!c.Consume('[')) return false;
    if (c.Consume(']')) return true;
    size_t i = 0;
    do {
        if (!read(i++)) return false;
    } while (c.Consume(','));
    return c.Consume(']');
}
inline bool Number(Cursor& c, double& n) {
    c.SkipWs();
    const auto [p, ec] = std::from_chars(c.p, c.end, n);
    if (ec != std::errc{} || !std::isfinite(n)) return false;
    c.p = p;
    return true;
}
inline bool Text(Cursor& c, std::wstring& w) {
    std::string s;
    if (!c.ParseString(s)) return false;
    w = detail_presets::Utf8ToWide(s);
    return true;
}
inline bool Ids(Cursor& c, std::vector<int64_t>& ids) {
    return Array(c, [&](size_t) { return c.ParseInt64(ids.emplace_back()); });
}
inline std::wstring Decimal(double n, bool keepZero = false) {
    wchar_t buf[48]{};
    std::swprintf(buf, 48, L"%.1f", std::round(n * 10) / 10);
    std::wstring s(buf);
    if (!keepZero && s.ends_with(L".0")) s.resize(s.size() - 2);
    return s;
}

struct Named {
    std::wstring zh, en, key;
    const std::wstring& Name(bool english) const {
        return english || zh.empty() ? en : zh;
    }
    bool Read(Cursor& c, const std::string& k) {
        if (k == "nameZh" || k == "templateZh") return Text(c, zh);
        if (k == "nameEn" || k == "templateEn") return Text(c, en);
        if (k == "internalName") return Text(c, key);
        return c.SkipValue();
    }
};

struct Profile : Named {
    int64_t guid = 0;
    int bit = 0, material = 0, weaponClass = 0, charClass = 0, runeSlots = 0, durability = 0, maxRarity = 0;
    int uniqueRarity = 3, dropLevel = 1, normalMaxLevel = 1;
    int maxAffixes = int(kMaxItemAffixes), maxNonPurple = kMaxNonPurplePotentialAffixes;
    uint32_t supportedItemStatMask = 0xFFFFFFFFu;
    bool twoHanded = false, unique = false, sockets = false, links = false, potential = false;
    bool canHaveGems = false, isSimEnchantable = false, canAttack = false, hasUpgradeLevel = false;
    std::string cat, hand;
    std::wstring subtype, descZh, descEn;
    double start = 0, growth = 0, weight = 0, poise = 0, damageBase = 0, damage = 0, focus = 0, stamina = 0;
    std::vector<int64_t> sets, innate;
    const std::wstring& Desc(bool english) const { return english || descZh.empty() ? descEn : descZh; }
    int Armor(int level) const { return int(std::lround(start + growth * level)); }
    bool Tool() const { return cat == "tool"; }
    bool IsRing() const { return cat == "ring"; }
    bool Upgradeable() const noexcept { return normalMaxLevel > 1; }
    // Exact Build 37081 ItemTooltip visibility rules (#38 / #41):
    // - Level Diamond (HasUpgradeLevel @ 0x00BC103C): Mainhand Weapons & Armor only
    // - Required Level (PopulateItemRequirements @ 0x04AD36CC): Mainhand Weapons, Armor & Tools only
    // - Weight (PopulateWeightInfo @ 0x04AD5F10): everything except Gathering Tools
    bool ShowLevelDiamond() const noexcept { return hasUpgradeLevel; }
    bool ShowRequiredLevel() const noexcept { return hasUpgradeLevel || Tool(); }
    bool ShowWeight() const noexcept { return !Tool(); }
    int MaxLevelForMode(bool strict) const noexcept {
        if (!Upgradeable()) return std::clamp(dropLevel, kMinItemLevel, kNormalMaxItemLevel);
        return strict ? normalMaxLevel : kMaxItemLevel;
    }
    bool CanSetFacet(bool strict = true) const {
        return strict ? (bit && !unique && !Tool()) : (isSimEnchantable || bit != 0);
    }
    int UniqueSockets(int rarity, int extra) const {
        return UniqueEffectiveGemSlots(IsRing(), static_cast<uint8_t>(std::clamp(rarity, 0, 3)),
                                       static_cast<uint8_t>(std::clamp(extra, 0, kMaxExtraGemSlots)));
    }
    int CategoryIndex() const { return Tool() ? 8 : GemIndex(); }
    int GemIndex() const {
        constexpr std::string_view names[] = {"weapon","shield","offhand","body","helm","pants","gloves","ring"};
        for (int i = 0; i < 8; ++i) if (cat == names[i]) return i;
        return 0;
    }
    bool Read(Cursor& c, const std::string& k) {
        if (k == "guid") return c.ParseInt64(guid);
        if (k == "cat") return c.ParseString(cat);
        if (k == "subType") return Text(c, subtype);
        if (k == "descZh") return Text(c, descZh);
        if (k == "descEn") return Text(c, descEn);
        if (k == "handedness") {
            if (!c.ParseString(hand)) return false;
            twoHanded = hand == "2H" || hand == "DualWield" || hand == "Ranged";
            return true;
        }
        if (k == "scaling") return Object(c, [&](const std::string& field) {
            return field == "charClass" ? c.ParseBounded(charClass, 0, 128) : c.SkipValue();
        });
        if (k == "enchantableBit") return c.ParseBounded(bit, 0, 1 << 22);
        if (k == "weaponClass") return c.ParseBounded(weaponClass, 0, 63);
        if (k == "materialType") return c.ParseBounded(material, 0, 4);
        if (k == "maxRuneSlots") return c.ParseBounded(runeSlots, 0, kMaxItemRunes);
        if (k == "dropLevel") return c.ParseBounded(dropLevel, 1, 100);
        if (k == "isUnique") return c.ParseBool(unique);
        if (k == "uniqueRarity") return c.ParseBounded(uniqueRarity, 0, 3);
        if (k == "itemSet") return Ids(c, sets);
        if (k == "innateAffixes") return Ids(c, innate);
        if (k == "weight") return Number(c, weight);
        if (k == "armorStart") return Number(c, start);
        if (k == "armorGrowth") return Number(c, growth);
        if (k == "damageBase") return Number(c, damageBase);
        if (k == "baseDamage") return Number(c, damage);
        if (k == "poise") return Number(c, poise);
        if (k == "staminaCost") return Number(c, stamina);
        if (k == "focusGain") return Number(c, focus);
        if (k == "durability") return c.ParseBounded(durability, 0, 100000);
        if (k == "capabilities") return Object(c, [&](const std::string& field) {
            if (field == "usesPotential") return c.ParseBool(potential);
            if (field == "canHaveSockets") return c.ParseBool(sockets);
            if (field == "canHaveGems") return c.ParseBool(canHaveGems);
            if (field == "isSimEnchantable") return c.ParseBool(isSimEnchantable);
            if (field == "canAttack") return c.ParseBool(canAttack);
            if (field == "hasUpgradeLevel") return c.ParseBool(hasUpgradeLevel);
            if (field == "normalMaxLevel") return c.ParseBounded(normalMaxLevel, 1, kMaxItemLevel);
            if (field == "maxAffixes") return c.ParseBounded(maxAffixes, 0, int(kMaxItemAffixes));
            if (field == "maxNonPurple") return c.ParseBounded(maxNonPurple, 0, int(kMaxItemAffixes));
            if (field == "supportedItemStatMask") {
                int64_t m = 0;
                if (!c.ParseInt64(m) || m < 0) return false;
                supportedItemStatMask = static_cast<uint32_t>(m);
                return true;
            }
            if (field == "canAddFusionLinks") return c.ParseBool(links);
            if (field == "maxSafeForcedRarity") return c.ParseBounded(maxRarity, -1, 2);
            return c.SkipValue();
        });
        return Named::Read(c, k);
    }
};

struct Effect : Named {
    int type = 0, enchType = 0, mask = 0, group = 0, exclusiveGroup = 0, familyA = 0, familyB = 0;
    uint32_t itemStatMask = 0;
    bool percent = false, magnitude = false, doubleScaling = false, retired = false;
    bool isDamageOverride = false, hasHeroModifier = true, deadStub = false;
    std::wstring detailZh, detailEn, keywordZh, keywordEn;
    std::vector<std::wstring> detailStatsZh, detailStatsEn;
    const std::wstring& Keyword(bool en) const { return en ? keywordEn : keywordZh; }
    std::wstring Detail(bool en) const {
        const auto& detail = en ? detailEn : detailZh;
        if (detail.empty() || Keyword(en).empty()) return detail;
        return Keyword(en) + (en ? L": " : L"：") + detail;
    }
    std::vector<std::pair<double, double>> keys;
    // Class traits have a separate display type but use a Plagued slot.
    bool Purple() const { return enchType == 1 || enchType == 2; }
    // Build 37081 unmodded vanilla activation gate: rejects dead stubs & slot-local ItemStat/DamageOverride no-ops.
    bool ActivatesOn(const Profile& p) const noexcept {
        if (deadStub) return false;
        if (isDamageOverride && !p.canAttack) return false;
        if ((itemStatMask & ~p.supportedItemStatMask) != 0u) return false;
        return true;
    }
    bool Selectable(bool strict = true, bool includeRetired = false) const {
        if (deadStub) return false;
        if (strict) return !retired && mask && (type <= 2 || type == 6);
        return (includeRetired || !retired) && (type <= 6);
    }
    bool Read(Cursor& c, const std::string& k) {
        if (k == "detailZh") return Text(c, detailZh);
        if (k == "detailEn") return Text(c, detailEn);
        if (k == "keywordZh") return Text(c, keywordZh);
        if (k == "keywordEn") return Text(c, keywordEn);
        if (k == "detailStatsZh" || k == "detailStatsEn") {
            auto& stats = k == "detailStatsEn" ? detailStatsEn : detailStatsZh;
            return Array(c, [&](size_t) { return Text(c, stats.emplace_back()); });
        }
        if (k == "retired") return c.ParseBool(retired);
        if (k == "deadStub") return c.ParseBool(deadStub);
        if (k == "isDamageOverride") return c.ParseBool(isDamageOverride);
        if (k == "hasHeroModifier") return c.ParseBool(hasHeroModifier);
        if (k == "itemStatMask") {
            int64_t m = 0;
            if (!c.ParseInt64(m) || m < 0) return false;
            itemStatMask = static_cast<uint32_t>(m);
            return true;
        }
        if (k == "uiType") return c.ParseBounded(type, 0, 6);
        if (k == "enchType") return c.ParseBounded(enchType, 0, 6);
        if (k == "groupType") return c.ParseBounded(group, 0, 255);
        if (k == "exclusiveGroup") return c.ParseBounded(exclusiveGroup, 0, 255);
        if (k == "allowedItemMask") return c.ParseBounded(mask, 0, 1 << 24);
        if (k == "twoHandedDoubleScaling") return c.ParseBool(doubleScaling);
        if (k == "familyMaskA") return c.ParseBounded(familyA, 0, 1 << 24);
        if (k == "familyMaskB") return c.ParseBounded(familyB, 0, 1 << 24);
        if (k == "valueCurve") {
            c.SkipWs();
            if (c.p == c.end || *c.p != '{') return c.SkipValue();
            return Object(c, [&](const std::string& field) {
                if (field == "u") {
                    std::string unit;
                    if (!c.ParseString(unit)) return false;
                    percent = unit == "%";
                    return true;
                }
                if (field == "magnitude") return c.ParseBool(magnitude);
                if (field == "k") return Array(c, [&](size_t) {
                    auto& [x, y] = keys.emplace_back();
                    return c.Consume('[') && Number(c, x) && c.Consume(',') && Number(c, y) && c.Consume(']');
                });
                return c.SkipValue();
            });
        }
        return Named::Read(c, k);
    }
    double Value(double tier) const {
        if (keys.empty()) return 0;
        if (tier <= keys.front().first) return keys.front().second;
        for (size_t i = 1; i < keys.size(); ++i) {
            const auto [x, y] = keys[i];
            const auto [a, b] = keys[i - 1];
            if (tier <= x && x > a) return b + (y - b) * (tier - a) / (x - a);
        }
        return keys.back().second;
    }
    std::wstring Amount(double tier, double multiplier) const {
        if (keys.empty()) return L"—";
        double n = Value(tier) * multiplier * (percent ? 100 : 1);
        if (magnitude) n = std::abs(n);
        auto value = Decimal(percent && std::abs(n) >= 10 ? std::round(n) : n);
        if (percent) value += L"%";
        return value;
    }
    std::wstring Describe(bool en, double tier, double multiplier) const {
        const auto& tpl = Name(en);
        const auto value = Amount(tier, multiplier);
        std::wstring result;
        bool hasValue = false;
        for (size_t i = 0; i < tpl.size(); ++i) {
            if (tpl[i] == L'{') {
                size_t end = tpl.find(L'}', i);
                if (end != std::wstring::npos) {
                    bool first = end == i + 2 && tpl[i + 1] == L'0';
                    result += first ? value : L"—";
                    hasValue = hasValue || first;
                    i = end;
                    continue;
                }
            }
            if (tpl[i] == L'X' && (!i || !std::iswalpha(tpl[i - 1]) || tpl[i - 1] > 127)
                && (i + 1 == tpl.size() || !std::iswalpha(tpl[i + 1]) || tpl[i + 1] > 127)) {
                result += value;
                hasValue = true;
            } else result += tpl[i];
        }
        if (!hasValue && type != 6 && !keys.empty()) result += L" (" + value + L")";
        return result;
    }
};

struct Rune : Named {
    std::vector<int64_t> classes;
    double focus = 0;
    bool hasEquippedModifier = false, isUtility = false, isCerim = false;
    std::string category, element;
    std::wstring descZh, descEn;
    const std::wstring& Desc(bool en) const { return en || descZh.empty() ? descEn : descZh; }
    bool Read(Cursor& c, const std::string& k) {
        if (k == "compatibleClasses") return Ids(c, classes);
        if (k == "focusCost") return Number(c, focus);
        if (k == "hasEquippedModifier") return c.ParseBool(hasEquippedModifier);
        if (k == "isUtility") return c.ParseBool(isUtility);
        if (k == "isCerim") return c.ParseBool(isCerim);
        if (k == "category") return c.ParseString(category);
        if (k == "element") return c.ParseString(element);
        if (k == "descZh") return Text(c, descZh);
        if (k == "descEn") return Text(c, descEn);
        return Named::Read(c, k);
    }
    bool Fits(const Profile& p) const {
        return p.runeSlots && p.weaponClass != 37 &&
            (classes.empty() || std::find(classes.begin(), classes.end(), p.weaponClass) != classes.end());
    }
};

struct Gem : Named {
    int family = 0, level = 1, tier = 1;
    std::string familyName;
    int64_t chippedGuid = 0, mottledGuid = 0, clearGuid = 0;
    std::array<int64_t, 8> affix{};
    // Build 37081 EnchantGemItemData::get_EnchantmentLevel = (DropLevel + 1) / 4 (Chipped=0, Mottled=5, Clear=10)
    int NativeEnchLevel() const { return std::clamp((level + 1) / 4, kMinGemTier, kMaxAffixTier); }
    int64_t SiblingForTier(int targetTier) const noexcept {
        if (targetTier <= 0) return chippedGuid ? chippedGuid : 0;
        if (targetTier == 1) return mottledGuid ? mottledGuid : 0;
        return clearGuid ? clearGuid : 0;
    }
    bool Read(Cursor& c, const std::string& k) {
        if (k == "familyFlags") return c.ParseBounded(family, 0, 1 << 24);
        if (k == "dropLevel") return c.ParseBounded(level, 1, 100);
        if (k == "tier") return c.ParseBounded(tier, 1, 3);
        if (k == "familyName") return c.ParseString(familyName);
        if (k == "chippedGuid") return c.ParseInt64(chippedGuid);
        if (k == "mottledGuid") return c.ParseInt64(mottledGuid);
        if (k == "clearGuid") return c.ParseInt64(clearGuid);
        if (k == "slotEnchMap") return Object(c, [&](const std::string& slot) {
            return slot.size() == 1 && slot[0] >= '0' && slot[0] <= '7' && c.ParseInt64(affix[slot[0] - '0']);
        });
        return Named::Read(c, k);
    }
};

struct SetBonus : Named {
    double pct = 0;
    int stat = -1;
    bool Read(Cursor& c, const std::string& k) {
        if (k == "piecePct") return Number(c, pct);
        if (k == "valueCurve") return Object(c, [&](const std::string& key) {
            return key == "s" ? c.ParseBounded(stat, -1, 255) : c.SkipValue();
        });
        return Named::Read(c, k);
    }
    std::wstring Amount() const { return (pct > 0 ? L"+" : L"") + Decimal(pct) + L"%"; }
};

enum class IssueSeverity : uint8_t { HardError = 0, SoftBlock = 1, Warning = 2 };

struct ValidationIssue {
    IssueSeverity severity = IssueSeverity::HardError;
    std::string code;
    std::wstring msgZh;
    std::wstring msgEn;
    const std::wstring& Msg(bool en) const { return en ? msgEn : msgZh; }
};

struct Gear {
    int level = kNormalMaxItemLevel, creationLevel = kNormalMaxItemLevel, rarity = 0, sockets = 0, links = 0, points = 0;
    int32_t seed = 0;
    int durability = 100, maxDurability = 100, count = 1;
    bool repair = false;
    std::vector<EditAffixSpec> affixes;
    EditAffixSpec facet{};
    std::vector<EditGemSpec> gems;
    std::array<EditRuneSpec, kMaxItemRunes> runes{};
    bool operator==(const Gear&) const = default;

    int MaxLinks(const Profile& p, bool strict = true) const {
        if (p.unique) return (!p.IsRing() && p.canHaveGems && sockets >= 2) ? 1 : 0;
        if (!strict) return p.potential ? std::min<int>(kMaxFusionLinks, sockets / 2) : 0;
        return (p.links && rarity == 0) ? std::min<int>(kMaxFusionLinks, sockets / 2) : 0;
    }
    void SetSockets(const Profile& p, int countVal, bool strict = true) {
        sockets = std::clamp(countVal, 0, int(kMaxItemGems));
        links = p.unique ? MaxLinks(p, strict) : std::min(links, MaxLinks(p, strict));
    }
    void Maximize() {
        level = kNormalMaxItemLevel;
        for (auto& a : affixes) { a.level = kMaxAffixTier; a.exaltStacks = kMaxAffixExalt; }
        // Keep gem.level at its native tier so reload persistence is preserved; max Exalt 3★ (which persists).
        // Prefer Catalog::MaximizeGear(profile, gear) to also upgrade socketed gems to Clear (T10) siblings.
        for (auto& g : gems) { g.exaltStacks = kMaxAffixExalt; }
        if (facet.guid) { facet.level = kMaxAffixTier; facet.exaltStacks = kMaxAffixExalt; }
    }
};

template<class T> const T* Lookup(const std::map<int64_t, T>& table, int64_t id) {
    const auto it = table.find(id);
    return it == table.end() ? nullptr : &it->second;
}
template<class T> bool Table(Cursor& c, std::map<int64_t, T>& table) {
    return Object(c, [&](const std::string& key) {
        int64_t id = 0;
        const auto [ptr, ec] = std::from_chars(key.data(), key.data() + key.size(), id);
        if (ec != std::errc{} || ptr != key.data() + key.size() || !id) return false;
        auto& row = table[id];
        return Object(c, [&](const std::string& field) { return row.Read(c, field); });
    });
}

struct Catalog {
    std::map<int64_t, Profile> items;
    std::map<int64_t, Effect> affixes;
    std::map<int64_t, Gem> gems;
    std::map<int64_t, Rune> runes;
    std::map<int64_t, SetBonus> sets;
    std::vector<Effect> fusions;
    std::array<int, kMaxItemLevel + 1> required{};
    std::array<int, kMaxAffixExalt + 1> exalt{};
    std::vector<std::pair<double, double>> weaponDamageCurve;
    std::map<int, Named> weaponClasses;
    const Profile* Item(int64_t guid) const { return Lookup(items, guid); }
    bool Load() {
        if (!items.empty()) return true;
        WebAssetsLoader data;
        if (!data.Initialize()) return false;
        const auto file = data.Find("forge/forge_rules.json");
        if (!file.valid()) return false;
        const char* start = reinterpret_cast<const char*>(file.data);
        Cursor c{start, start + file.size};
        bool ok = Object(c, [&](const std::string& key) {
            if (key == "items") return Table(c, items);
            if (key == "affixes") return Table(c, affixes);
            if (key == "gems") return Table(c, gems);
            if (key == "runes") return Table(c, runes);
            if (key == "itemSets") return Table(c, sets);
            if (key == "meta") return Object(c, [&](const std::string& name) {
                if (name == "requiredLevels") return Array(c, [&](size_t i) {
                    return i + 1 < required.size() && c.ParseBounded(required[i + 1], 0, 1000);
                });
                if (name == "exaltBonusPct") return Array(c, [&](size_t i) {
                    return i < exalt.size() && c.ParseBounded(exalt[i], 0, 1000);
                });
                if (name == "weaponDamageCurve") return Array(c, [&](size_t) {
                    auto& [x, y] = weaponDamageCurve.emplace_back();
                    return c.Consume('[') && Number(c, x) && c.Consume(',') && Number(c, y) && c.Consume(']');
                });
                if (name == "weaponClassLabels") return Object(c, [&](const std::string& k) {
                    int id = 0;
                    const auto [ptr, ec] = std::from_chars(k.data(), k.data() + k.size(), id);
                    if (ec != std::errc{} || ptr != k.data() + k.size()) return c.SkipValue();
                    auto& row = weaponClasses[id];
                    return Object(c, [&](const std::string& field) {
                        if (field == "zh") return Text(c, row.zh);
                        if (field == "en") return Text(c, row.en);
                        return c.SkipValue();
                    });
                });
                return c.SkipValue();
            });
            if (key == "fusionRecipes") return Array(c, [&](size_t) {
                auto& row = fusions.emplace_back();
                return Object(c, [&](const std::string& field) { return row.Read(c, field); });
            });
            return c.SkipValue();
        });
        if (!ok || items.empty() || affixes.empty() || gems.empty() || runes.empty() || required.back() == 0) {
            *this = {};
            return false;
        }
        for (auto& [gid, prof] : items) {
            if (!prof.canHaveGems && prof.sockets) prof.canHaveGems = true;
            if (!prof.isSimEnchantable && prof.bit != 0) prof.isSimEnchantable = true;
        }
        return true;
    }

    double WeaponDamageGrowth(int level) const {
        if (weaponDamageCurve.empty()) return 0;
        if (level <= weaponDamageCurve.front().first) return weaponDamageCurve.front().second;
        for (size_t i = 1; i < weaponDamageCurve.size(); ++i) {
            const auto [x, y] = weaponDamageCurve[i];
            const auto [a, b] = weaponDamageCurve[i - 1];
            if (level <= x && x > a) return b + (y - b) * (level - a) / (x - a);
        }
        return weaponDamageCurve.back().second;
    }
    int WeaponDamage(const Profile& p, int level) const {
        if (p.damageBase > 0) return int(std::lround(p.damageBase * (1.0 + WeaponDamageGrowth(level))));
        return int(std::lround(p.damage));
    }
    std::wstring WeaponClassName(int cls, bool en) const {
        const auto it = weaponClasses.find(cls);
        return it == weaponClasses.end() ? std::wstring{} : it->second.Name(en);
    }
    std::wstring PieceBonuses(const Profile& p, bool en) const {
        std::wstring result;
        for (auto id : p.sets) if (auto s = Lookup(sets, id)) {
            if (!result.empty()) result += L"   ·   ";
            result += s->Name(en) + L" " + s->Amount();
        }
        return result;
    }
    double Scale(const Profile&, const Effect&, int stacks) const {
        return 1 + exalt[std::clamp(stacks, 0, kMaxAffixExalt)] / 100.0;
    }
    std::wstring Format(const Profile& p, EditAffixSpec a, bool en) const {
        auto effect = Lookup(affixes, a.guid);
        if (!effect) return en ? L"Unknown effect" : L"未知词条";
        return effect->Describe(en, a.level, Scale(p, *effect, a.exaltStacks));
    }
    std::wstring Fusion(const Gear& g, int link, bool en) const {
        if (link < 0 || link >= g.links || 2 * link + 1 >= int(g.gems.size())) return {};
        auto a = Lookup(gems, g.gems[link * 2].gemGuid);
        auto b = Lookup(gems, g.gems[link * 2 + 1].gemGuid);
        if (!a || !b) return {};
        for (const auto& f : fusions) {
            if (((f.familyA & a->family) && (f.familyB & b->family)) ||
                ((f.familyB & a->family) && (f.familyA & b->family))) {
                // Build 37081 GetGemFusionInfo @ 0x0840DF0: exact FP mean of paired gems'
                // DropLevel-derived EnchantmentLevel ((DropLevel + 1) / 4: Chipped=0, Mottled=5, Clear=10).
                const double mean = (a->NativeEnchLevel() + b->NativeEnchLevel()) * 0.5;
                return f.Describe(en, mean, 1.0);
            }
        }
        return {};
    }
    int Regular(const Gear& g) const {
        int n = 0;
        for (const auto& a : g.affixes) {
            const auto def = Lookup(affixes, a.guid);
            if (!def || !def->Purple()) ++n;
        }
        return n;
    }
    int MaxSockets(const Profile& p, const Gear& g, bool strict = true) const {
        if (!p.canHaveGems) return 0;
        if (p.unique) return p.UniqueSockets(g.rarity, kMaxExtraGemSlots);
        if (!strict) return p.potential ? kMaxPotentialGemSlots : 0;
        if (p.IsRing()) return 0;
        return g.rarity == 0 ? 4 : std::clamp(4 - Regular(g), 0, 3);
    }

    bool Innate(const Profile& p, int64_t id) const {
        const auto def = Lookup(affixes, id);
        return (def && def->enchType == 3) || std::find(p.innate.begin(), p.innate.end(), id) != p.innate.end();
    }
    bool Editable(const Profile& p, int64_t /*id*/, bool strict) const {
        return !strict ? (p.isSimEnchantable || p.bit != 0) : !p.unique;
    }
    int AffixCapacity(const Profile& p, const Gear& g, bool strict) const {
        if (!strict) return (p.isSimEnchantable || p.bit != 0) ? int(kMaxItemAffixes) : 0;
        if (p.unique) return int(g.affixes.size());
        if (!p.bit || p.maxRarity < 1 || g.links || g.gems.size() >= kMaxItemGems) return 0;
        if (p.Tool()) return p.maxRarity == 2 ? 5 : kMaxToolNonPurpleAffixes;
        const int limit = p.maxRarity == 2 ? int(kMaxItemAffixes) : p.maxNonPurple;
        return std::max(0, limit - int(g.gems.size()));
    }
    // Exact Build 37081 UI_UpdateEnchantmentCount @ 0x04AD96E0 denominator.
    // Returns 0 for Unique gear (in-game shows plain "附魔" without X/Y counter).
    int TooltipAffixCap(const Profile& p, const Gear& g, bool strict) const noexcept {
        if (p.unique) return 0;
        if (!strict) return (p.isSimEnchantable || p.bit != 0) ? int(kMaxItemAffixes) : 0;
        if (g.rarity <= 0) return 0;
        if (p.Tool()) return g.rarity >= 2 ? 5 : kMaxToolNonPurpleAffixes; // Blue Tool=3/3, Purple Tool=5/5
        const int base = g.rarity >= 2 ? int(kMaxItemAffixes) : p.maxNonPurple;
        return std::max(0, base - g.sockets);
    }
    // Exact Build 37081 GetRequiredLevel @ 0x03C5A204.
    // Weapons/Armor: LevelRequirementsScalingCurve(CreationLevel). Gathering Tools: DropLevel. Rings/Shields/Offhands: 0 (hidden).
    int RequiredLevel(const Profile& p, const Gear& g) const noexcept {
        if (p.hasUpgradeLevel) {
            const int clv = std::clamp(g.creationLevel > 0 ? g.creationLevel : g.level, kMinItemLevel, kMaxItemLevel);
            return required[clv];
        }
        if (p.Tool()) return p.dropLevel;
        return 0;
    }
    // Persist-safe Gem Tier sibling lookup: targetTier 0=Chipped(T0), 1=Mottled(T5), 2=Clear(T10).
    int64_t GemTierSibling(int64_t gemGuid, int targetTier) const noexcept {
        const auto* g = Lookup(gems, gemGuid);
        if (!g) return 0;
        const int64_t sib = g->SiblingForTier(targetTier);
        return sib ? sib : gemGuid;
    }

    // Upgrades upgradeable gear level to Open Beta normal max (34, leaving Rings/Tools/Offhands untouched),
    // affixes & facet to T10 + 3★, and socketed gems to Clear (T10) + 3★ so every roll persists across reload.
    void MaximizeGear(const Profile& p, Gear& g) const {
        if (p.Upgradeable()) g.level = p.normalMaxLevel;
        for (auto& a : g.affixes) { a.level = kMaxAffixTier; a.exaltStacks = kMaxAffixExalt; }
        if (g.facet.guid) { g.facet.level = kMaxAffixTier; g.facet.exaltStacks = kMaxAffixExalt; }
        for (auto& m : g.gems) {
            const auto* cur = Lookup(gems, m.gemGuid);
            const int64_t clearId = GemTierSibling(m.gemGuid, 2);
            const auto* clearGem = Lookup(gems, clearId);
            if (clearGem) {
                const bool hadDefaultEnch = cur && m.enchGuid == cur->affix[p.GemIndex()];
                m.gemGuid = clearId;
                if (hadDefaultEnch || !m.enchGuid) m.enchGuid = clearGem->affix[p.GemIndex()];
                m.level = static_cast<int16_t>(clearGem->NativeEnchLevel());
            }
            m.exaltStacks = kMaxAffixExalt;
        }
    }

    bool AppendAffix(const Profile& p, Gear& g, int64_t id, bool strict) const {
        const auto def = Lookup(affixes, id);
        if (!def || !def->Selectable(strict) || !def->ActivatesOn(p) || int(g.affixes.size()) >= AffixCapacity(p, g, strict)) return false;
        if (!strict) {
            g.affixes.push_back({id, 0, 10});
            return true;
        }
        if (p.unique) return false;
        const int maxReg = p.Tool() ? kMaxToolNonPurpleAffixes : kMaxNonPurplePotentialAffixes;
        if (!def->Purple() && Regular(g) >= maxReg) return false;
        if (def->Purple() && (int(g.affixes.size()) - Regular(g) >= 2 || p.maxRarity < 2)) return false;
        const int requiredRarity = def->Purple() ? 2 : 1;
        if (requiredRarity > p.maxRarity) return false;
        g.rarity = std::max(g.rarity, requiredRarity);
        g.affixes.push_back({id, 0, 10});
        g.SetSockets(p, std::min(g.sockets, MaxSockets(p, g, true)), true);
        return true;
    }

    // Tier 0: Hard Engine Crash & Unmodded-Vanilla-Activation Guards (ALWAYS enforced in both Vanilla & Free Mode).
    std::vector<ValidationIssue> CheckHardLimits(const Profile& p, const Gear& g) const {
        std::vector<ValidationIssue> issues;
        auto add = [&](const char* code, const wchar_t* zh, const wchar_t* en) {
            issues.push_back({IssueSeverity::HardError, code, zh, en});
        };
        if (g.level < kMinItemLevel || g.level > kMaxItemLevel ||
            g.creationLevel < kMinItemLevel || g.creationLevel > kMaxItemLevel ||
            g.points < 0 || g.points > kMaxStoredPotential || g.rarity < 0 || g.rarity > 3) {
            add("invalid_base_range", L"等级、品质或潜能超出引擎范围", L"Level, rarity, or potential out of engine bounds");
        }
        if (g.affixes.size() > kMaxItemAffixes) {
            add("affix_limit", L"词条数量不能超过引擎上限 6 条", L"Affix count exceeds engine hard cap (6)");
        }
        if (!p.isSimEnchantable && !p.bit && !g.affixes.empty()) {
            add("not_enchantable", L"该物品引擎不可附魔（写入词条不会生效）", L"Item is not enchantable in simulation (affixes are no-op)");
        }
        const int hardMaxSock = p.canHaveGems
            ? (p.unique ? p.UniqueSockets(g.rarity, kMaxExtraGemSlots) : kMaxPotentialGemSlots)
            : 0;
        if (g.sockets < 0 || g.sockets > hardMaxSock) {
            add("socket_limit",
                hardMaxSock == 0 ? L"该物品当前品质不可镶嵌宝石" : L"宝石孔数量超出引擎上限",
                hardMaxSock == 0 ? L"Item cannot hold gem sockets at this rarity" : L"Gem socket count exceeds engine limit");
        }
        if (int(g.gems.size()) > g.sockets) {
            add("gems_exceed_sockets", L"已镶嵌宝石数量超过孔数，请先卸下多余宝石", L"Socketed gems exceed socket count");
        }
        const int hardMaxLinks = g.MaxLinks(p, false);
        if (g.links < 0 || g.links > hardMaxLinks || g.sockets < g.links * 2) {
            add("fusion_limit", L"融合链数量超出限制或宝石孔不足（每条链需 2 孔）", L"Fusion links exceed limit or need >= links*2 sockets");
        }
        std::array<bool, 256> seenExclusive{};
        bool reportedExcl = false;
        auto checkExcl = [&](const Effect& ef) {
            if (!ef.exclusiveGroup || ef.exclusiveGroup >= 256) return;
            if (seenExclusive[ef.exclusiveGroup] && !reportedExcl) {
                reportedExcl = true;
                add("vanilla_exclusive_group",
                    L"同件互斥组会互相覆盖导致失效",
                    L"Same-item ExclusiveGroup collision overrides modifier in vanilla");
            }
            seenExclusive[ef.exclusiveGroup] = true;
        };
        if (g.facet.guid) {
            auto f = Lookup(affixes, g.facet.guid);
            if (!f) {
                add("invalid_facet_guid", L"切面 GUID 无效", L"Invalid facet GUID");
            } else if (f->deadStub) {
                add("vanilla_dead_stub", L"无效空词条（原版无效果）", L"Dead legacy stub affix (no-op in vanilla)");
            } else if (!f->ActivatesOn(p)) {
                add("vanilla_slot_noop", L"原版无Mod下此切面在该部位不生效", L"Facet is a no-op on this item slot in unmodded vanilla");
            } else {
                checkExcl(*f);
            }
        }
        bool reportedBadAffix = false, reportedDead = false, reportedNoop = false, reportedDupHero = false;
        for (size_t i = 0; i < g.affixes.size(); ++i) {
            const auto& a = g.affixes[i];
            auto def = a.guid ? Lookup(affixes, a.guid) : nullptr;
            if (!def) {
                if (!reportedBadAffix) { reportedBadAffix = true; add("invalid_affix_guid", L"存在无效词条 GUID", L"Invalid affix GUID"); }
                continue;
            }
            if (def->deadStub) {
                if (!reportedDead) { reportedDead = true; add("vanilla_dead_stub", L"无效空词条（原版无效果）", L"Dead legacy stub affix (no-op in vanilla)"); }
                continue;
            }
            if (!def->ActivatesOn(p)) {
                if (!reportedNoop) { reportedNoop = true; add("vanilla_slot_noop", L"原版无Mod下此词条在该部位不生效", L"No-op on this item slot in unmodded vanilla"); }
            }
            checkExcl(*def);
            if (def->hasHeroModifier && !reportedDupHero) {
                for (size_t j = 0; j < i; ++j) {
                    if (g.affixes[j].guid == a.guid) {
                        reportedDupHero = true;
                        add("vanilla_dup_no_stack",
                            L"原版引擎同件重复角色词条不叠加",
                            L"Duplicate hero modifier on same item does not stack in unmodded vanilla");
                        break;
                    }
                }
            }
        }
        for (const auto& gem : g.gems) {
            auto m = Lookup(gems, gem.gemGuid);
            auto e = Lookup(affixes, gem.enchGuid);
            if (!m || !e) {
                add("invalid_gem_guid", L"存在无效宝石或宝石词条 GUID", L"Invalid gem or gem enchantment GUID");
                break;
            }
            if (e->deadStub) {
                add("vanilla_dead_stub", L"无效空词条（原版无效果）", L"Dead legacy stub affix (no-op in vanilla)");
                break;
            }
            if (!e->ActivatesOn(p)) {
                add("vanilla_slot_noop", L"原版无Mod下此宝石词条在该部位不生效", L"Gem affix is a no-op on this item slot in unmodded vanilla");
                break;
            }
            checkExcl(*e);
            if (gem.level != m->NativeEnchLevel() || gem.exaltStacks < 0 || gem.exaltStacks > kMaxAffixExalt) {
                add("gem_level_not_persistent",
                    L"宝石等级须与品阶一致（碎裂T0/斑驳T5/纯净T10，重读档会重置非原生等级）；请切换宝石品阶并强化★",
                    L"Gem level must match native tier (Chipped T0 / Mottled T5 / Clear T10) to persist across save reload");
                break;
            }
        }
        int passiveRunes = 0;
        for (const auto& r : g.runes) {
            if (!r.runeGuid) continue;
            auto def = Lookup(runes, r.runeGuid);
            if (!def) {
                add("invalid_rune_guid", L"存在无效符文 GUID", L"Invalid rune GUID");
                break;
            }
            if (def->hasEquippedModifier) ++passiveRunes;
        }
        if (passiveRunes > kHeroPassiveRuneCapacity) {
            add("passive_rune_cap", L"被动修饰符文总数超过 16 枚硬上限", L"Passive-modifier runes exceed 16 hard cap");
        }
        return issues;
    }

    // Tier 1: Vanilla Open Beta Soft Rules (enforced when strict == true, bypassed in Free Mode).
    std::vector<ValidationIssue> CheckVanillaRules(const Profile& p, const Gear& g) const {
        std::vector<ValidationIssue> issues;
        auto add = [&](const char* code, const wchar_t* zh, const wchar_t* en) {
            issues.push_back({IssueSeverity::SoftBlock, code, zh, en});
        };
        if (g.level > (p.Upgradeable() ? p.normalMaxLevel : kNormalMaxItemLevel)) {
            add("vanilla_level_cap",
                L"原版 Open Beta 最高正常强化等级为 34（切换自由模式可超限至 40）",
                L"Vanilla Open Beta normal max upgrade level is 34 (Free mode unlocks 35..40)");
        }
        if (!p.unique && g.rarity > std::max(0, p.maxRarity)) {
            add("rarity_pool_limit", L"原版规则下该底材不支持此稀有度", L"Rarity exceeds vanilla pool limit for this item");
        }
        if (p.unique && g.rarity != p.uniqueRarity) {
            add("unique_rarity_locked", L"原版规则下传奇/固定装备品质不可修改", L"Unique rarity is locked in Vanilla mode");
        }
        if (g.sockets > MaxSockets(p, g, true)) {
            add("vanilla_socket_limit",
                p.IsRing() ? L"原版规则下戒指不开放宝石孔" : L"原版规则下附魔装备限 3 孔且普通词条+孔位<=4",
                p.IsRing() ? L"Rings have 0 sockets in Vanilla mode" : L"Vanilla enchanted cap: <=3 sockets & regular+sockets<=4");
        }
        if (g.links > g.MaxLinks(p, true)) {
            add("vanilla_fusion_limit", L"原版规则仅非副手白色装备可手动融合", L"Vanilla manual fusion requires White non-offhand gear");
        }
        const int vanillaMaxNonPurple = p.Tool() ? kMaxToolNonPurpleAffixes : kMaxNonPurplePotentialAffixes;
        if (!p.unique && (g.rarity == 0 ? !g.affixes.empty() :
            Regular(g) + g.sockets > vanillaMaxNonPurple || int(g.affixes.size()) - Regular(g) > (g.rarity == 2 ? 2 : 0))) {
            add("rarity_affix_budget",
                p.Tool() ? L"原版规则下采集工具常规词条上限 3 条（蓝装 3/3，紫装 3+2=5/5）" : L"原版词条数量与当前品质/孔位不匹配",
                p.Tool() ? L"Vanilla gathering tools cap at 3 regular affixes (Blue 3/3, Purple 3+2=5/5)" : L"Affix count does not match vanilla rarity/socket budget");
        }
        std::array<bool, 256> groups{};
        auto conflict = [&](int group) {
            if (!group) return false;
            if (groups[group]) return true;
            groups[group] = true;
            return false;
        };
        if (g.facet.guid) {
            auto f = Lookup(affixes, g.facet.guid);
            if (!p.CanSetFacet(true) || !f || f->type != 3 || !(f->mask & p.bit)) {
                add("facet_incompatible", L"切面与该装备部位不匹配", L"Facet incompatible with item slot");
            } else {
                conflict(f->group);
            }
        }
        for (size_t i = 0; i < g.affixes.size(); ++i) {
            const auto& a = g.affixes[i];
            auto def = Lookup(affixes, a.guid);
            if (!def) continue;
            if (def->retired) { add("affix_retired", L"该职业词条已退役", L"Retired class trait"); continue; }
            if (!p.unique && (!def->Selectable(true) || !(def->mask & p.bit))) {
                add("affix_mask_mismatch", L"词条与装备部位或类型不匹配", L"Affix incompatible with item slot or pool");
            }
            if (!p.unique && conflict(def->group)) {
                add("affix_group_conflict", L"存在原版互斥词条组冲突", L"Conflicting affix modifier group");
            }
            for (size_t j = 0; j < i; ++j) {
                if (g.affixes[j].guid == a.guid) {
                    add("affix_duplicate", L"原版规则下禁止重复词条", L"Duplicate affix in Vanilla mode");
                    break;
                }
            }
        }
        int families = 0;
        for (size_t i = 0; i < g.gems.size(); ++i) {
            const auto& gem = g.gems[i];
            auto m = Lookup(gems, gem.gemGuid);
            auto e = Lookup(affixes, gem.enchGuid);
            if (!m || !e) continue;
            if (m->affix[p.GemIndex()] != gem.enchGuid) {
                add("gem_custom_ench", L"原版规则不允许替换宝石默认词条", L"Custom gem enchantment requires Free mode");
            }
            if ((families & m->family) || conflict(e->group)) {
                add("gem_family_conflict", L"宝石族或词条组冲突", L"Gem family or group conflict");
            }
            families |= m->family;
            for (size_t j = 0; j < i; ++j) {
                if (g.gems[j].gemGuid == gem.gemGuid) {
                    add("gem_duplicate", L"原版规则禁止重复镶嵌同款宝石", L"Duplicate gem in Vanilla mode");
                    break;
                }
            }
        }
        for (size_t i = 0; i < g.runes.size(); ++i) {
            const auto id = g.runes[i].runeGuid;
            if (!id) continue;
            auto rune = Lookup(runes, id);
            if (rune && !rune->Fits(p)) {
                add("rune_weapon_mismatch", L"符文与该武器职业不兼容", L"Rune incompatible with weapon class");
            }
            for (size_t j = 0; j < i; ++j) {
                if (g.runes[j].runeGuid == id) {
                    add("rune_duplicate", L"原版规则禁止重复符文", L"Duplicate rune in Vanilla mode");
                    break;
                }
            }
        }
        return issues;
    }

    // Non-blocking safety & mechanic notices for Free Mode & Whole-Hero Budgets (#19, #23, #24).
    std::vector<ValidationIssue> CollectWarnings(
        const Profile& p, const Gear& g, int heroActiveMods = 0, int heroPassiveRunes = 0) const {
        std::vector<ValidationIssue> out;
        auto warn = [&](const char* code, const wchar_t* zh, const wchar_t* en) {
            out.push_back({IssueSeverity::Warning, code, zh, en});
        };
        if (!p.unique && Regular(g) + g.sockets > kMaxNonPurplePotentialAffixes) {
            warn("npc_white_downgrade_trap",
                 L"注意：普通词条+宝石孔>4。请勿在游戏内 NPC/余烬处降回白装（会触发游戏断言崩溃），如需还原请用修改器操作。",
                 L"Warning: regular affixes + sockets > 4. Do NOT convert back to White at an in-game NPC/Ember (triggers assert crash); revert via Trainer.");
        }
        bool hasDupAffix = false;
        bool hasExclGroupDup = false;
        for (size_t i = 0; i < g.affixes.size(); ++i) {
            auto di = Lookup(affixes, g.affixes[i].guid);
            for (size_t j = i + 1; j < g.affixes.size(); ++j) {
                if (g.affixes[i].guid == g.affixes[j].guid) hasDupAffix = true;
                auto dj = Lookup(affixes, g.affixes[j].guid);
                if (di && dj && di->exclusiveGroup && di->exclusiveGroup == dj->exclusiveGroup) hasExclGroupDup = true;
            }
        }
        if (hasDupAffix || hasExclGroupDup) {
            warn("duplicate_affix_note",
                 L"提示：同装备重复词条/互斥组可正常写入（被动面板数值叠加，触发类 Modifier 通常受 MaxStacks=1 限制）。",
                 L"Note: duplicate affixes/exclusive groups are safe (passive stats sum; combat triggers usually cap at MaxStacks=1).");
        }
        for (size_t i = 0; i < g.runes.size(); ++i) {
            if (!g.runes[i].runeGuid) continue;
            auto rune = Lookup(runes, g.runes[i].runeGuid);
            if (rune && !rune->Fits(p)) {
                warn("rune_anim_risk",
                     L"提示：跨武器职业符文可能导致挥砍/施法动作异常（#23），请实机测试动作表现。",
                     L"Warning: cross-WeaponClass rune may cause broken animations/attacks (#23).");
                break;
            }
        }
        if (!p.twoHanded && p.runeSlots > 0) {
            for (size_t i = 4; i < g.runes.size(); ++i) {
                if (g.runes[i].runeGuid) {
                    warn("1h_rune_hud_hint",
                         L"提示：单手武器槽位 5–8 已写入，但游戏内单手技能 HUD 可能仅显示前 4 槽。",
                         L"Note: slots 5–8 on 1H weapons are saved, but in-game 1H HUD may only display slots 1–4.");
                    break;
                }
            }
        }
        if (heroActiveMods >= kHeroModifierCapacity) {
            warn("hero_mod_cap_reached",
                 L"警告：角色全身活跃效果已达 81 上限（#24），第 82 条起将被游戏引擎静默忽略！",
                 L"Alert: hero active modifiers reached 81 cap (#24); 82nd+ modifier will be dropped by engine!");
        } else if (heroActiveMods >= 68) {
            warn("hero_mod_budget_high",
                 L"提示：角色全身活跃效果接近 81 上限（#24），请注意总词条与宝石数。",
                 L"Notice: hero active modifiers approaching 81 cap (#24).");
        }
        if (heroPassiveRunes >= kHeroPassiveRuneCapacity) {
            warn("passive_rune_cap_high",
                 L"警告：全身被动修饰符文已达 16 枚硬上限（#23），超出将导致崩溃！",
                 L"Alert: hero passive-modifier runes at 16 hard cap (#23); exceeding crashes game!");
        }
        return out;
    }

    // Backward-compatible single-message check delegating to Tier 0 + (strict ? Tier 1 : none).
    const wchar_t* Check(const Profile& p, const Gear& g, bool strict, bool en) const {
        thread_local std::wstring lastMsg;
        auto hard = CheckHardLimits(p, g);
        if (!hard.empty()) {
            lastMsg = hard.front().Msg(en);
            return lastMsg.c_str();
        }
        if (strict) {
            auto soft = CheckVanillaRules(p, g);
            if (!soft.empty()) {
                lastMsg = soft.front().Msg(en);
                return lastMsg.c_str();
            }
        }
        return nullptr;
    }
};

struct Draft {
    ItemRefHandle ref{};
    uint64_t world = 0;
    int64_t guid = 0;
    Gear gear, original;
    bool stale = false, unresolved = false;
    bool Dirty() const { return gear != original; }
    bool New() const { return guid && !ref.Valid(); }

    void Select(const Profile& p, uint64_t revision, const BagItemSnapshot* live = nullptr, bool strict = true) {
        *this = {};
        guid = p.guid;
        world = revision;
        if (live) {
            ref = live->itemRef;
            gear.level = std::clamp<int>(live->level, 1, kMaxItemLevel);
            gear.creationLevel = std::clamp<int>(live->creationLevel ? live->creationLevel : live->level, 1, kMaxItemLevel);
            gear.seed = live->seed;
            gear.durability = live->hasDurability ? live->durability : p.durability;
            gear.maxDurability = live->hasDurability && live->maxDurability > 0 ? live->maxDurability : std::max(100, p.durability);
            gear.count = std::max<int>(1, live->count);
            gear.rarity = live->rarity;
            const int initSock = !p.canHaveGems ? 0
                : p.unique ? p.UniqueSockets(live->rarity, live->extraGemSlots)
                : live->potentialGemSlots;
            gear.SetSockets(p, initSock, strict);
            if (p.unique) gear.links = gear.MaxLinks(p, strict);
            else if (p.potential && (!strict || (p.links && gear.rarity == 0))) gear.links = std::min<int>(live->fusionLinks, gear.MaxLinks(p, strict));
            gear.points = p.potential ? live->storedPotential : 0;
            auto convert = [&](const ItemAffixEntry& a) {
                if (!a.guid && a.smallRefId) unresolved = true;
                return EditAffixSpec{a.guid, a.exaltStacks, a.level};
            };
            for (size_t i = 0; i < std::min<size_t>(live->affixCount, kMaxItemAffixes); ++i)
                gear.affixes.push_back(convert(live->affixes[i]));
            if (live->facet.guid || live->facet.smallRefId) gear.facet = convert(live->facet);
            for (size_t i = 0; i < std::min<size_t>(live->gemCount, kMaxItemGems); ++i) {
                const auto& g = live->gems[i];
                const auto a = convert(g.enchantment);
                unresolved |= !g.gemGuid || !a.guid;
                gear.gems.push_back({g.gemGuid, a.guid, a.level, a.exaltStacks});
            }
        } else {
            gear.level = p.Upgradeable() ? p.normalMaxLevel : std::clamp(p.dropLevel, kMinItemLevel, kNormalMaxItemLevel);
            gear.creationLevel = gear.level;
            gear.durability = std::max(100, p.durability);
            gear.maxDurability = gear.durability;
            gear.rarity = p.unique ? p.uniqueRarity : std::max(0, p.maxRarity);
            const int defaultSock = !p.canHaveGems ? 0
                : p.unique ? p.UniqueSockets(gear.rarity, 0)
                : (p.IsRing() && strict ? 0 : (gear.rarity == 0 ? 4 : 1));
            gear.SetSockets(p, defaultSock, strict);
            gear.links = gear.MaxLinks(p, strict);
            gear.repair = true;
            for (auto id : p.innate) gear.affixes.push_back({id, 0, 10});
        }
        for (uint8_t i = 0; i < kMaxItemRunes; ++i) {
            const auto r = live ? live->runes[i] : ItemRuneEntry{};
            unresolved |= r.smallRefId && !r.runeGuid;
            gear.runes[i] = {i, r.runeGuid, r.unlocked};
        }
        original = gear;
    }
    const BagItemSnapshot* Live(const LiveSnapshot& s) const {
        if (s.worldRevision != world || !ref.Valid()) return nullptr;
        auto b = s.FindBagItem(ref);
        return b && b->itemGuid == guid ? b : nullptr;
    }
    std::wstring Condition(const LiveSnapshot& s) const {
        auto b = Live(s);
        if (!b || !b->hasDurability || b->maxDurability <= 0) return {};
        return std::to_wstring(b->durability) + L"/" + std::to_wstring(b->maxDurability);
    }
    void Sync(const Profile& p, const LiveSnapshot& s, bool strict = true) {
        if (world != s.worldRevision) { *this = {}; return; }
        if (New()) return;
        const auto* b = Live(s);
        if (!b) { stale = true; return; }
        Draft next;
        next.Select(p, world, b, strict);
        // Live combat durability wear must not invalidate an in-progress draft when the user hasn't edited durability.
        if (gear.durability == original.durability && gear.maxDurability == original.maxDurability) {
            gear.durability = original.durability = next.gear.durability;
            gear.maxDurability = original.maxDurability = next.gear.maxDurability;
        }
        auto expected = gear;
        if (gear.repair && b->hasDurability && b->maxDurability > 0 && b->durability == b->maxDurability) {
            expected.repair = false;
            expected.durability = next.gear.durability;
            expected.maxDurability = next.gear.maxDurability;
        }
        if (!Dirty() || next.gear == expected) *this = std::move(next);
        else stale = next.gear != original || next.unresolved;
    }
    const wchar_t* Validate(const Catalog& rules, const Profile& p, bool strict, bool en) const {
        if (p.unique && strict) {
            auto sameId = [](const auto& a, const auto& b) { return a.guid == b.guid; };
            const auto& before = original.affixes;
            const auto& after = gear.affixes;
            if (!std::equal(before.begin(), before.end(), after.begin(), after.end(), sameId)) {
                return en ? L"Switch to Free mode to change Unique affixes" : L"请切换到自由模式修改传奇词条";
            }
        }
        return rules.Check(p, gear, strict, en);
    }
    CustomizeGearRequest Request(const Profile& p, bool freeMode = false, bool transformMode = false, int64_t transformTargetGuid = 0) const {
        CustomizeGearRequest r{};
        r.freeMode = freeMode;
        if (transformMode && ref.Valid() && transformTargetGuid != 0) {
            r.mode = "transform";
            r.itemRef = ref;
            r.expectedGuid = guid;
            r.targetGuid = transformTargetGuid;
        } else {
            r.mode = New() ? "grant_and_forge" : "edit";
            r.itemRef = ref;
            r.expectedGuid = r.targetGuid = guid;
        }
        r.setLevel = New() || gear.level != original.level;
        r.level = uint8_t(std::clamp(gear.level, kMinItemLevel, kMaxItemLevel));
        r.setCreationLevel = !New() && gear.creationLevel != original.creationLevel;
        r.creationLevel = uint8_t(std::clamp(gear.creationLevel, kMinItemLevel, kMaxItemLevel));
        r.setSeed = gear.seed != original.seed;
        r.seed = gear.seed;
        r.setCount = gear.count != original.count;
        r.count = uint16_t(std::clamp(gear.count, 1, 9999));
        r.setRarity = freeMode
            ? (New() || gear.rarity != original.rarity)
            : (!p.unique && p.maxRarity >= 0 && (New() || gear.rarity != original.rarity));
        r.rarity = uint8_t(std::clamp(gear.rarity, 0, 3));
        r.repairDurability = gear.repair;
        r.setDurability = !gear.repair && gear.durability != original.durability;
        r.durability = gear.durability;
        r.setPotentialGemSlots = p.potential && p.canHaveGems && (New() || gear.sockets != original.sockets);
        r.potentialGemSlots = uint8_t(std::clamp(gear.sockets, 0, kMaxPotentialGemSlots));
        r.setExtraGemSlots = p.unique && p.canHaveGems && !p.IsRing() && (New() || gear.sockets != original.sockets);
        const int baseUniqueSock = UniqueBaseGemSlots(p.IsRing(), uint8_t(std::clamp(gear.rarity, 0, 3)));
        r.extraGemSlots = uint8_t(std::clamp(gear.sockets - baseUniqueSock, 0, kMaxExtraGemSlots));
        r.setFusionLinks = (freeMode ? p.potential : p.links) && (New() || gear.links != original.links);
        r.fusionLinks = uint8_t(std::clamp(gear.links, 0, kMaxFusionLinks));
        r.setStoredPotential = p.potential && (New() || gear.points != original.points);
        r.storedPotential = std::clamp(gear.points, 0, kMaxStoredPotential);
        r.setAffixes = gear.affixes != original.affixes || (New() && !p.unique && (freeMode || p.maxRarity >= 1));
        if (r.setAffixes) r.affixes = gear.affixes;
        r.hasFacet = gear.facet != original.facet;
        if (r.hasFacet) r.facet = gear.facet;
        r.setGems = gear.gems != original.gems;
        if (r.setGems) r.gems = gear.gems;
        for (size_t i = 0; i < gear.runes.size(); ++i)
            if (gear.runes[i] != original.runes[i]) r.runes.push_back(gear.runes[i]);
        r.setRunes = !r.runes.empty();
        return r;
    }
};
} // namespace nrfw::forge
