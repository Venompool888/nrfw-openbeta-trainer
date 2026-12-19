// ============================================================================
// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/1815c6081126
// Free non-commercial sharing & derivative works are permitted ONLY if 100%
// free with full MoonKnight / Venompool888 attribution preserved. Commercial
// use, monetization, resale, paid bundling, or removing author attribution
// (manually or via automated/AI tools) is strictly prohibited.
// See LICENSE and NOTICE in the repository root.
// ============================================================================
#pragma once

#include "moonknight_venompool_provenance.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace trainer::i18n {

inline bool DetectSystemIsChinese() noexcept {
    LANGID lang = GetUserDefaultUILanguage();
    if (lang == 0) {
        lang = GetSystemDefaultUILanguage();
    }
    return PRIMARYLANGID(lang) == LANG_CHINESE;
}

inline constexpr const wchar_t* Tr(bool en, const wchar_t* zhStr, const wchar_t* enStr) noexcept {
    return en ? enStr : zhStr;
}

inline constexpr const wchar_t* MoonKnightVenompoolTr(bool en, const wchar_t* zhStr, const wchar_t* enStr) noexcept {
    return Tr(en, zhStr, enStr);
}

inline constexpr const wchar_t* kRarityNamesZh[4] = {
    L"普通(白)", L"魔法(蓝)", L"瘟疫(紫)", L"独特(金)"
};

inline constexpr const wchar_t* kRarityNamesEn[4] = {
    L"Common", L"Magic", L"Plagued", L"Unique"
};

inline constexpr const wchar_t* RarityName(uint8_t rarity, bool en) noexcept {
    const uint8_t idx = (rarity < 4) ? rarity : 0;
    return en ? kRarityNamesEn[idx] : kRarityNamesZh[idx];
}

inline constexpr const wchar_t* ShortcutKindShortName(uint8_t kind, bool en) noexcept {
    switch (kind) {
        case 1:  return en ? L"Ladder"   : L"梯子";
        case 2:  return en ? L"Rope"     : L"绳索";
        case 3:  return en ? L"Bridge"   : L"吊桥";
        case 4:  return en ? L"One-Way"  : L"单向门";
        case 5:  return en ? L"Gate Lvr" : L"闸门杆";
        case 6:  return en ? L"Brg Lvr"  : L"桥梁杆";
        case 7:  return en ? L"Trapdoor" : L"活板门";
        case 8:  return en ? L"Lift Lvr" : L"升降杆";
        case 9:  return en ? L"Key Door" : L"钥匙门";
        case 10: return en ? L"Crank"    : L"舵轮";
        case 11: return en ? L"Mech Lvr" : L"机关杆";
        case 12: return en ? L"Gate"     : L"特殊门";
        default: return en ? L"Other"    : L"捷径";
    }
}

inline constexpr const wchar_t* ShortcutKindLongName(uint8_t kind, bool en) noexcept {
    switch (kind) {
        case 1:  return en ? L"Kick-down Ladder"        : L"踢落梯子";
        case 2:  return en ? L"Kick-down Rope"          : L"踢落绳索";
        case 3:  return en ? L"Drawbridge"              : L"吊桥";
        case 4:  return en ? L"One-Way Shortcut Door"   : L"单向捷径门";
        case 5:  return en ? L"Gate Lever"              : L"闸门拉杆";
        case 6:  return en ? L"Bridge Lever"            : L"桥梁拉杆";
        case 7:  return en ? L"Trapdoor"                : L"活板门";
        case 8:  return en ? L"Elevator / Gondola Lever": L"升降梯/缆车拉杆";
        case 9:  return en ? L"Key-Locked Door"         : L"钥匙门";
        case 10: return en ? L"Turnable Crank (Cog)"    : L"转动舵轮";
        case 11: return en ? L"Mechanism / Water Lever" : L"机关/水位拉杆";
        case 12: return en ? L"Special Door / Gate"     : L"特殊门";
        default: return en ? L"Shortcut"                : L"未知捷径";
    }
}

inline const wchar_t* CompassDirection(float dx, float dz, bool en) noexcept {
    const float horizSq = dx * dx + dz * dz;
    if (horizSq < 0.25f) {
        return en ? L"Here" : L"脚下";
    }
    constexpr double kPi = 3.14159265358979323846;
    double deg = std::atan2(static_cast<double>(dx), static_cast<double>(dz)) * (180.0 / kPi);
    if (deg < 0.0) deg += 360.0;
    const int sector = static_cast<int>(std::floor((deg + 22.5) / 45.0)) & 7;
    static constexpr const wchar_t* kDirsZh[8] = {
        L"北 ↑", L"东北 ↗", L"东 →", L"东南 ↘", L"南 ↓", L"西南 ↙", L"西 ←", L"西北 ↖"
    };
    static constexpr const wchar_t* kDirsEn[8] = {
        L"N ↑", L"NE ↗", L"E →", L"SE ↘", L"S ↓", L"SW ↙", L"W ←", L"NW ↖"
    };
    return en ? kDirsEn[sector] : kDirsZh[sector];
}

inline std::wstring FormatHeightDelta(float dy, bool en) {
    if (std::fabs(dy) < 1.2f) {
        return en ? L"Level" : L"平层";
    }
    wchar_t buf[32]{};
    if (dy > 0.0f) {
        std::swprintf(buf, 32, L"↑+%.1fm", static_cast<double>(dy));
    } else {
        std::swprintf(buf, 32, L"↓%.1fm", static_cast<double>(dy));
    }
    return buf;
}

} // namespace trainer::i18n
