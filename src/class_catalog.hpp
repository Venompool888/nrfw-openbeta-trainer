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

#include <array>
#include <cstdint>
#include <cstddef>

namespace trainer {

struct ClassCatalogEntry {
    int32_t classId;
    const wchar_t* nameZh;
    const wchar_t* nameEn;
    int32_t factionId;
    const wchar_t* factionZh;
    const wchar_t* factionEn;
};

// All 24 playable Open Beta classes extracted from open beta/diff/classes.tsv
// Ordered by faction (6 factions x 4 classes) for clean RPG browsing, with exact Open Beta classId values.
inline constexpr std::array<ClassCatalogEntry, 24> kPlayableClasses = {{
    // 猎人公会 (Hunter's Guild, faction 1)
    { 1,  L"掠夺者",   L"Marauder",     1, L"猎人公会",   L"Hunter's Guild" },
    { 21, L"狂战士",   L"Berserker",    1, L"猎人公会",   L"Hunter's Guild" },
    { 22, L"野蛮人",   L"Barbarian",    1, L"猎人公会",   L"Hunter's Guild" },
    { 24, L"弓箭手",   L"Archer",       1, L"猎人公会",   L"Hunter's Guild" },

    // 圣城卫队 (Sacrament Guard, faction 2)
    { 11, L"守护者",   L"Guardian",     2, L"圣城卫队",   L"Sacrament Guard" },
    { 17, L"龙骑兵",   L"Dragoon",      2, L"圣城卫队",   L"Sacrament Guard" },
    { 27, L"哨兵",     L"Sentinel",     2, L"圣城卫队",   L"Sacrament Guard" },
    { 30, L"骑士",     L"Knight",       2, L"圣城卫队",   L"Sacrament Guard" },

    // 本源神教团 (Born God Order, faction 3)
    { 4,  L"牧师",     L"Cleric",       3, L"本源神教团", L"Born God Order" },
    { 12, L"圣骑士",   L"Paladin",      3, L"本源神教团", L"Born God Order" },
    { 31, L"圣战骑士", L"Crusader",     3, L"本源神教团", L"Born God Order" },
    { 37, L"僧人",     L"Monk",         3, L"本源神教团", L"Born God Order" },

    // 赶海人 (Tidebreakers, faction 4)
    { 2,  L"割喉者",   L"Cutthroat",    4, L"赶海人",     L"Tidebreakers" },
    { 3,  L"剑斗士",   L"Fencer",       4, L"赶海人",     L"Tidebreakers" },
    { 10, L"蛮兵",     L"Brute",        4, L"赶海人",     L"Tidebreakers" },
    { 29, L"军阀",     L"Warlord",      4, L"赶海人",     L"Tidebreakers" },

    // 不言者 (Unspoken, faction 5)
    { 7,  L"炎术师",   L"Pyromancer",   5, L"不言者",     L"Unspoken" },
    { 8,  L"冰霜法师", L"Frost Mage",   5, L"不言者",     L"Unspoken" },
    { 9,  L"驭雷者",   L"Storm Bringer",5, L"不言者",     L"Unspoken" },
    { 40, L"瘟疫使者", L"Plaguebearer", 5, L"不言者",     L"Unspoken" },

    // 断手会 (Severed Hand, faction 6)
    { 15, L"刺客",     L"Assassin",     6, L"断手会",     L"Severed Hand" },
    { 16, L"幽魂",     L"Wraith",       6, L"断手会",     L"Severed Hand" },
    { 25, L"游侠",     L"Rogue",        6, L"断手会",     L"Severed Hand" },
    { 34, L"预言者",   L"Harbinger",    6, L"断手会",     L"Severed Hand" },
}};

inline constexpr const char* kMoonKnightVenompoolClassCatalogOwner = moonknight_venompool::provenance::kAuthorDisplayA;

inline constexpr size_t kPlayableClassCount = kPlayableClasses.size();

inline constexpr const ClassCatalogEntry* FindPlayableClass(int32_t classId) noexcept {
    for (const auto& entry : kPlayableClasses) {
        if (entry.classId == classId) {
            return &entry;
        }
    }
    return nullptr;
}

inline const wchar_t* GetClassNameZh(int32_t classId) noexcept {
    if (const auto* entry = FindPlayableClass(classId)) {
        return entry->nameZh;
    }
    switch (classId) {
        case 0:  return L"无职业";
        case 42: return L"塞利姆";
        default: return L"未知职业";
    }
}

inline const wchar_t* GetClassNameEn(int32_t classId) noexcept {
    if (const auto* entry = FindPlayableClass(classId)) {
        return entry->nameEn;
    }
    switch (classId) {
        case 0:  return L"None";
        case 42: return L"Cerim";
        default: return L"Unknown";
    }
}

inline const wchar_t* GetClassName(int32_t classId, bool en) noexcept {
    return en ? GetClassNameEn(classId) : GetClassNameZh(classId);
}

inline const wchar_t* GetClassFactionZh(int32_t classId) noexcept {
    if (const auto* entry = FindPlayableClass(classId)) {
        return entry->factionZh;
    }
    return L"—";
}

inline const wchar_t* GetClassFactionEn(int32_t classId) noexcept {
    if (const auto* entry = FindPlayableClass(classId)) {
        return entry->factionEn;
    }
    return L"—";
}

} // namespace trainer
