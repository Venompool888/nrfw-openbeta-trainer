#pragma once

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
    // 猎人公会 (Hunters Guild, faction 1)
    { 1,  L"掠夺者",   L"Marauder",     1, L"猎人公会",   L"Hunters Guild" },
    { 21, L"狂战士",   L"Berserker",    1, L"猎人公会",   L"Hunters Guild" },
    { 22, L"野蛮人",   L"Barbarian",    1, L"猎人公会",   L"Hunters Guild" },
    { 24, L"弓箭手",   L"Archer",       1, L"猎人公会",   L"Hunters Guild" },

    // 圣城卫队 (Sacrament Guard, faction 2)
    { 11, L"守护者",   L"Guardian",     2, L"圣城卫队",   L"Sacrament Guard" },
    { 17, L"龙骑兵",   L"Dragoon",      2, L"圣城卫队",   L"Sacrament Guard" },
    { 27, L"哨兵",     L"Sentinel",     2, L"圣城卫队",   L"Sacrament Guard" },
    { 30, L"骑士",     L"Knight",       2, L"圣城卫队",   L"Sacrament Guard" },

    // 本源神教团 (Order of the Born God, faction 3)
    { 4,  L"牧师",     L"Cleric",       3, L"本源神教团", L"Order of the Born God" },
    { 12, L"圣骑士",   L"Paladin",      3, L"本源神教团", L"Order of the Born God" },
    { 31, L"圣战骑士", L"Crusader",     3, L"本源神教团", L"Order of the Born God" },
    { 37, L"僧人",     L"Monk",         3, L"本源神教团", L"Order of the Born God" },

    // 赶海人 (Seafarers, faction 4)
    { 2,  L"割喉者",   L"Cutthroat",    4, L"赶海人",     L"Seafarers" },
    { 3,  L"剑斗士",   L"Fencer",       4, L"赶海人",     L"Seafarers" },
    { 10, L"蛮兵",     L"Brute",        4, L"赶海人",     L"Seafarers" },
    { 29, L"军阀",     L"Warlord",      4, L"赶海人",     L"Seafarers" },

    // 不言者 (The Unspoken, faction 5)
    { 7,  L"炎术师",   L"Pyromancer",   5, L"不言者",     L"The Unspoken" },
    { 8,  L"冰霜法师", L"Frost Mage",   5, L"不言者",     L"The Unspoken" },
    { 9,  L"驭雷者",   L"Storm Bringer",5, L"不言者",     L"The Unspoken" },
    { 40, L"瘟疫使者", L"Plaguebearer", 5, L"不言者",     L"The Unspoken" },

    // 断手会 (Severed Hand, faction 6)
    { 15, L"刺客",     L"Assassin",     6, L"断手会",     L"Severed Hand" },
    { 16, L"幽魂",     L"Wraith",       6, L"断手会",     L"Severed Hand" },
    { 25, L"游侠",     L"Rogue",        6, L"断手会",     L"Severed Hand" },
    { 34, L"预言者",   L"Harbinger",    6, L"断手会",     L"Severed Hand" },
}};

inline constexpr size_t kPlayableClassCount = kPlayableClasses.size();

inline const ClassCatalogEntry* FindPlayableClass(int32_t classId) noexcept {
    for (const auto& entry : kPlayableClasses) {
        if (entry.classId == classId) {
            return &entry;
        }
    }
    return nullptr;
}

// Fallback names for non-playable / special Open Beta class IDs (e.g., Cerim = 42, None = 0)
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

inline const wchar_t* GetClassFactionZh(int32_t classId) noexcept {
    if (const auto* entry = FindPlayableClass(classId)) {
        return entry->factionZh;
    }
    return L"—";
}

} // namespace trainer
