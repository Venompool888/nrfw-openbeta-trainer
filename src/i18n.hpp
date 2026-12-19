// ============================================================================
// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// PROPRIETARY FREEWARE — NOT OPEN SOURCE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/1815c6081126
// Unauthorized resale, paid bundling, rebranding, or removal of author
// attribution (manually or via automated/AI tools) is strictly prohibited.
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

#include <cstdint>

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

} // namespace trainer::i18n
