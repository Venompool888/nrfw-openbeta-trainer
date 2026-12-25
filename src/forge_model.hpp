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
    int bit = 0, material = 0, weaponClass = 0, runeSlots = 0, durability = 0, maxRarity = 0;
    int uniqueRarity = 3;
    bool twoHanded = false, unique = false, sockets = false, links = false, potential = false;
    std::string cat;
    std::wstring subtype;
    double start = 0, growth = 0, weight = 0, poise = 0, damage = 0, focus = 0, stamina = 0;
    std::vector<int64_t> sets, innate;
    int Armor(int level) const { return int(std::lround(start + growth * level)); }
    bool Tool() const { return cat == "tool"; }
    bool CanSetFacet() const { return bit && !unique && !Tool(); }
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
        if (k == "handedness") {
            std::string hand;
            if (!c.ParseString(hand)) return false;
            twoHanded = hand == "2H";
            return true;
        }
        if (k == "enchantableBit") return c.ParseBounded(bit, 0, 1 << 22);
        if (k == "weaponClass") return c.ParseBounded(weaponClass, 0, 63);
        if (k == "materialType") return c.ParseBounded(material, 0, 4);
        if (k == "maxRuneSlots") return c.ParseBounded(runeSlots, 0, kMaxItemRunes);
        if (k == "isUnique") return c.ParseBool(unique);
        if (k == "uniqueRarity") return c.ParseBounded(uniqueRarity, 0, 3);
        if (k == "itemSet") return Ids(c, sets);
        if (k == "innateAffixes") return Ids(c, innate);
        if (k == "weight") return Number(c, weight);
        if (k == "armorStart") return Number(c, start);
        if (k == "armorGrowth") return Number(c, growth);
        if (k == "baseDamage") return Number(c, damage);
        if (k == "poise") return Number(c, poise);
        if (k == "staminaCost") return Number(c, stamina);
        if (k == "focusGain") return Number(c, focus);
        if (k == "durability") return c.ParseBounded(durability, 0, 100000);
        if (k == "capabilities") return Object(c, [&](const std::string& field) {
            if (field == "usesPotential") return c.ParseBool(potential);
            if (field == "canHaveSockets") return c.ParseBool(sockets);
            if (field == "canAddFusionLinks") return c.ParseBool(links);
            if (field == "maxSafeForcedRarity") return c.ParseBounded(maxRarity, -1, 2);
            return c.SkipValue();
        });
        return Named::Read(c, k);
    }
};

struct Effect : Named {
    int type = 0, enchType = 0, mask = 0, group = 0, familyA = 0, familyB = 0;
    bool percent = false, magnitude = false, doubleScaling = false, retired = false;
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
    bool Selectable() const { return !retired && mask && (type <= 2 || type == 6); }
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
        if (k == "uiType") return c.ParseBounded(type, 0, 6);
        if (k == "enchType") return c.ParseBounded(enchType, 0, 4);
        if (k == "groupType") return c.ParseBounded(group, 0, 255);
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
    double Value(int tier) const {
        if (keys.empty()) return 0;
        if (tier <= keys.front().first) return keys.front().second;
        for (size_t i = 1; i < keys.size(); ++i) {
            const auto [x, y] = keys[i];
            const auto [a, b] = keys[i - 1];
            if (tier <= x && x > a) return b + (y - b) * (tier - a) / (x - a);
        }
        return keys.back().second;
    }
    std::wstring Amount(int tier, double multiplier) const {
        if (keys.empty()) return L"—";
        double n = Value(tier) * multiplier * (percent ? 100 : 1);
        if (magnitude) n = std::abs(n);
        auto value = Decimal(percent && std::abs(n) >= 10 ? std::round(n) : n);
        if (percent) value += L"%";
        return value;
    }
    std::wstring Describe(bool en, int tier, double multiplier) const {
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
    bool Read(Cursor& c, const std::string& k) {
        if (k == "compatibleClasses") return Ids(c, classes);
        if (k == "focusCost") return Number(c, focus);
        return Named::Read(c, k);
    }
    bool Fits(const Profile& p) const {
        return p.runeSlots && p.weaponClass != 37 &&
            (classes.empty() || std::find(classes.begin(), classes.end(), p.weaponClass) != classes.end());
    }
};

struct Gem : Named {
    int family = 0, level = 1;
    std::array<int64_t, 8> affix{};
    bool Read(Cursor& c, const std::string& k) {
        if (k == "familyFlags") return c.ParseBounded(family, 0, 1 << 24);
        if (k == "dropLevel") return c.ParseBounded(level, 1, 100);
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

struct Gear {
    int level = 40, rarity = 0, sockets = 0, links = 0, points = 0;
    bool repair = false;
    std::vector<EditAffixSpec> affixes;
    EditAffixSpec facet{};
    std::vector<EditGemSpec> gems;
    std::array<EditRuneSpec, kMaxItemRunes> runes{};
    bool operator==(const Gear&) const = default;

    int MaxLinks(const Profile& p) const {
        return p.unique ? int(sockets >= 2) : p.links && rarity == 0 ? sockets / 2 : 0;
    }
    void SetSockets(const Profile& p, int count) {
        sockets = count;
        links = p.unique ? MaxLinks(p) : std::min(links, MaxLinks(p));
    }
    void Maximize() {
        level = kMaxItemLevel;
        for (auto& a : affixes) { a.level = kMaxAffixTier; a.exaltStacks = kMaxAffixExalt; }
        for (auto& g : gems) { g.level = kMaxAffixTier; g.exaltStacks = kMaxAffixExalt; }
        if (facet.guid) facet.exaltStacks = kMaxAffixExalt;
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
        return true;
    }

    std::wstring PieceBonuses(const Profile& p, bool en) const {
        std::wstring result;
        for (auto id : p.sets) if (auto s = Lookup(sets, id)) {
            if (!result.empty()) result += L"   ·   ";
            result += s->Name(en) + L" " + s->Amount();
        }
        return result;
    }
    double Scale(const Profile& p, const Effect& effect, int stacks) const {
        double scale = 1 + exalt[std::clamp(stacks, 0, kMaxAffixExalt)] / 100.0;
        if (p.twoHanded && effect.doubleScaling && effect.type != 3 && effect.type != 5) scale *= 2;
        return scale;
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
                // Fusion curves now use 0..10. Estimate from the two socket rolls.
                const auto tier = [&](size_t slot) {
                    return std::clamp<int>(g.gems[slot].level, kMinAffixTier, kMaxAffixTier);
                };
                const int average = (tier(link * 2) + tier(link * 2 + 1)) / 2;
                return (f.keys.empty() ? L"" : L"≈ ") + f.Describe(en, average, 1);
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
    int MaxSockets(const Profile& p, const Gear& g) const {
        if (!p.sockets) return 0;
        return p.unique || g.rarity == 0 ? 4 : std::clamp(4 - Regular(g), 0, 3);
    }

    bool Innate(const Profile& p, int64_t id) const {
        const auto def = Lookup(affixes, id);
        return (def && def->enchType == 3) || std::find(p.innate.begin(), p.innate.end(), id) != p.innate.end();
    }
    bool Editable(const Profile& p, int64_t id, bool strict) const {
        return !p.unique || (!strict && p.bit && !Innate(p, id));
    }
    // Fixed templates use a separate socket count. Free mode can fill the
    // remaining affix entries without changing the item's color or links.
    int AffixCapacity(const Profile& p, const Gear& g, bool strict) const {
        if (p.unique) return !strict && p.bit ? int(kMaxItemAffixes) : int(g.affixes.size());
        if (!p.bit || p.maxRarity < 1 || g.links || g.gems.size() >= kMaxItemGems) return 0;
        const int limit = p.maxRarity == 2 ? int(kMaxItemAffixes) : kMaxNonPurplePotentialAffixes;
        return std::max(0, limit - int(g.gems.size()));
    }
    bool AppendAffix(const Profile& p, Gear& g, int64_t id, bool strict) const {
        const auto def = Lookup(affixes, id);
        if (!def || !def->Selectable() || int(g.affixes.size()) >= AffixCapacity(p, g, strict)) return false;
        if (p.unique) {
            if (Innate(p, id)) return false;
            g.affixes.push_back({id, 0, 10});
            return true;
        }
        const int required = def->Purple() ? 2 : 1;
        if (required > p.maxRarity) return false;
        g.rarity = std::max(g.rarity, required);
        g.affixes.push_back({id, 0, 10});
        g.SetSockets(p, std::min(g.sockets, MaxSockets(p, g)));
        return true; // Check validates the complete candidate, including occupied sockets.
    }

    // Structural limits always apply. Strict mode also checks the game's
    // equipment masks, modifier groups, gem families and weapon classes.
    const wchar_t* Check(const Profile& p, const Gear& g, bool strict, bool en) const {
        if (g.level < 1 || g.level > kMaxItemLevel || g.points < 0 || g.points > kMaxStoredPotential ||
            (!p.unique && (g.rarity < 0 || g.rarity > std::max(0, p.maxRarity))))
            return en ? L"Invalid level, rarity or potential" : L"等级、品质或潜能超出范围";
        if (g.affixes.size() > kMaxItemAffixes || g.sockets < 0 || g.sockets > MaxSockets(p, g))
            return en ? L"Check affix and socket limits" : L"请检查词条与宝石孔位上限";
        if (int(g.gems.size()) > g.sockets || g.links < 0 || g.links > g.MaxLinks(p))
            return en ? L"Remove excess gems or links" : L"请先移除多余宝石或融合链接";
        if (!p.unique && (g.rarity == 0 ? !g.affixes.empty() :
            Regular(g) + g.sockets > 4 || int(g.affixes.size()) - Regular(g) > (g.rarity == 2 ? 2 : 0)))
            return en ? L"Check rarity and affix count" : L"词条数量与当前品质不匹配";
        std::array<bool, 256> groups{};
        auto conflict = [&](int group) {
            if (!strict || !group) return false;
            if (groups[group]) return true;
            groups[group] = true;
            return false;
        };
        if (g.facet.guid) {
            auto f = Lookup(affixes, g.facet.guid);
            if (p.Tool() || !f || f->type != 3 || (strict && !(f->mask & p.bit)))
                return en ? L"Incompatible facet" : L"切面与部位不匹配";
            conflict(f->group);
        }
        for (size_t i = 0; i < g.affixes.size(); ++i) {
            const auto& a = g.affixes[i];
            auto def = Lookup(affixes, a.guid);
            if (def && def->retired) return en ? L"Retired class trait" : L"该职业词条已退役";
            if (!def || (!p.unique && (!def->Selectable() || (strict && !(def->mask & p.bit)))))
                return en ? L"Incompatible affix" : L"词条与装备不匹配";
            // Fixed IDs cannot change in Strict mode (Draft::Validate).
            // Register their groups for gems, but keep pre-existing extras.
            if (conflict(def->group) && !p.unique) return en ? L"Conflicting modifiers" : L"存在互斥词条";
            for (size_t j = 0; j < i; ++j)
                if (g.affixes[j].guid == a.guid) return en ? L"Duplicate affix" : L"词条重复";
        }
        int families = 0;
        for (size_t i = 0; i < g.gems.size(); ++i) {
            const auto& gem = g.gems[i];
            auto m = Lookup(gems, gem.gemGuid);
            auto e = Lookup(affixes, gem.enchGuid);
            if (!m || !e || m->affix[p.GemIndex()] != gem.enchGuid || (strict && (families & m->family)) || conflict(e->group))
                return en ? L"Incompatible gem" : L"宝石或宝石效果冲突";
            families |= m->family;
            for (size_t j = 0; j < i; ++j)
                if (g.gems[j].gemGuid == gem.gemGuid) return en ? L"Duplicate gem" : L"宝石重复";
        }
        for (size_t i = 0; i < g.runes.size(); ++i) {
            const auto id = g.runes[i].runeGuid;
            if (!id) continue;
            auto rune = Lookup(runes, id);
            if (!rune || (strict && !rune->Fits(p))) return en ? L"Incompatible rune" : L"符文与武器不匹配";
            for (size_t j = 0; j < i; ++j)
                if (g.runes[j].runeGuid == id) return en ? L"Duplicate rune" : L"符文重复";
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

    void Select(const Profile& p, uint64_t revision, const BagItemSnapshot* live = nullptr) {
        *this = {};
        guid = p.guid;
        world = revision;
        if (live) {
            ref = live->itemRef;
            gear.level = std::clamp<int>(live->level, 1, kMaxItemLevel);
            gear.rarity = live->rarity;
            gear.SetSockets(p, !p.sockets ? 0 : p.unique ? 1 + live->extraGemSlots : live->potentialGemSlots);
            if (p.links && gear.rarity == 0) gear.links = live->fusionLinks;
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
            gear.rarity = p.unique ? p.uniqueRarity : std::max(0, p.maxRarity);
            gear.SetSockets(p, p.sockets ? (gear.rarity == 0 ? 4 : 1) : 0);
            gear.links = gear.MaxLinks(p);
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
    void Sync(const Profile& p, const LiveSnapshot& s) {
        if (world != s.worldRevision) { *this = {}; return; }
        if (New()) return;
        const auto* b = Live(s);
        if (!b) { stale = true; return; }
        Draft next;
        next.Select(p, world, b);
        // Repair is an action and has no equivalent field in the inventory.
        // Read back condition independently without throwing away a draft.
        auto expected = gear;
        if (gear.repair && b->hasDurability && b->maxDurability > 0 && b->durability == b->maxDurability)
            expected.repair = false;
        if (!Dirty() || next.gear == expected) *this = std::move(next);
        else stale = next.gear != original || next.unresolved;
    }
    // Presets and mode changes can bypass the picker. Compare identities
    // against the original so that tier and exalt edits remain possible.
    const wchar_t* Validate(const Catalog& rules, const Profile& p, bool strict, bool en) const {
        if (p.unique) {
            auto sameId = [](const auto& a, const auto& b) { return a.guid == b.guid; };
            const auto& before = original.affixes;
            const auto& after = gear.affixes;
            if (!std::equal(before.begin(), before.end(), after.begin(), after.end(), sameId)) {
                if (!p.bit) return en ? L"No enchantment slots" : L"该装备不支持追加词条";
                if (strict) return en ? L"Switch to Free mode to change affixes" : L"请切换到自由模式修改额外词条";
                auto missing = [&](const auto& a, const auto& list) {
                    return rules.Innate(p, a.guid) && std::none_of(list.begin(), list.end(),
                        [&](const auto& b) { return sameId(a, b); });
                };
                for (const auto& a : before)
                    if (missing(a, after)) return en ? L"Keep innate affixes" : L"请保留固有词条";
                for (const auto& a : after)
                    if (missing(a, before)) return en ? L"Cannot add innate affixes" : L"无法添加固有词条";
            }
        }
        return rules.Check(p, gear, strict, en);
    }
    CustomizeGearRequest Request(const Profile& p) const {
        CustomizeGearRequest r{};
        r.mode = New() ? "grant_and_forge" : "edit";
        r.itemRef = ref;
        r.expectedGuid = r.targetGuid = guid;
        r.setLevel = New() || gear.level != original.level;
        r.level = uint8_t(gear.level);
        r.setRarity = !p.unique && p.maxRarity >= 0 && (New() || gear.rarity != original.rarity);
        r.rarity = uint8_t(gear.rarity);
        r.repairDurability = gear.repair;
        r.setPotentialGemSlots = p.potential && p.sockets && (New() || gear.sockets != original.sockets);
        r.potentialGemSlots = uint8_t(gear.sockets);
        r.setExtraGemSlots = p.unique && p.sockets && (New() || gear.sockets != original.sockets);
        r.extraGemSlots = uint8_t(std::max(0, gear.sockets - 1));
        r.setFusionLinks = p.links && (New() || gear.links != original.links);
        r.fusionLinks = uint8_t(gear.links);
        r.setStoredPotential = p.potential && (New() || gear.points != original.points);
        r.storedPotential = gear.points;
        r.setAffixes = gear.affixes != original.affixes || (New() && !p.unique && p.maxRarity >= 1);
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
