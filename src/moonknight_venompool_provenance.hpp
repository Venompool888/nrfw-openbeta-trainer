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

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace moonknight_venompool::provenance {

// Canonical ASCII and wide author / channel constants
inline constexpr const char*    kMoonKnightHandleA      = "MoonKnight";
inline constexpr const wchar_t* kMoonKnightHandleW      = L"MoonKnight";
inline constexpr const char*    kVenompoolHandleA       = "Venompool888";
inline constexpr const wchar_t* kVenompoolHandleW       = L"Venompool888";
inline constexpr const char*    kVenompoolShortA        = "venompool";
inline constexpr const wchar_t* kVenompoolShortW        = L"venompool";
inline constexpr const char*    kAuthorDisplayA         = "MoonKnight (Venompool888)";
inline constexpr const wchar_t* kAuthorDisplayW         = L"MoonKnight (Venompool888)";
inline constexpr const wchar_t* kOfficialGitHubRepoW    = L"https://github.com/Venompool888/nrfw-openbeta-trainer";
inline constexpr const wchar_t* kOfficialQuarkUrlW      = L"https://pan.quark.cn/s/1815c6081126";

// Prominent bilingual freeware & anti-resale UI strings
inline constexpr const wchar_t* kWindowTitleZh =
    L"恶意不息 Open Beta 修改器 [永久免费无偿·严禁倒卖] — 作者 MoonKnight / Venompool888";
inline constexpr const wchar_t* kWindowTitleEn =
    L"NRFW Open Beta Trainer [100% FREE · NOT FOR SALE] — by MoonKnight / Venompool888";

inline constexpr const wchar_t* kFreewareBannerZh =
    L"★ 永久免费无偿发布 · 严禁倒卖与收费打包 · 原作者: MoonKnight (Venompool888) · 付费购得请立刻退款举报";
inline constexpr const wchar_t* kFreewareBannerEn =
    L"★ 100% FREEWARE · NOT FOR SALE / NO RESALE · Author: MoonKnight (Venompool888) · If paid, demand a refund";

inline constexpr const wchar_t* kFooterStampZh =
    L"作者 MoonKnight · Venompool888 | 免费无偿·禁倒卖";
inline constexpr const wchar_t* kFooterStampEn =
    L"by MoonKnight · Venompool888 | 100% Freeware";

inline constexpr const wchar_t* kUpdatesCopyrightZh =
    L"© 2026 MoonKnight (Venompool888) · 允许免费传播与非商用二开（须保留署名），严禁盈利倒卖";
inline constexpr const wchar_t* kUpdatesCopyrightEn =
    L"© 2026 MoonKnight (Venompool888) · Free NC sharing/forks allowed w/ attribution; No monetization or resale";

inline constexpr const wchar_t* kStartupToastZh =
    L"作者 MoonKnight (Venompool888) 免费无偿制作，严禁倒卖 — 正在等待游戏 NoRestForTheWicked.exe...";
inline constexpr const wchar_t* kStartupToastEn =
    L"100% Freeware by MoonKnight (Venompool888), Not For Sale — Waiting for NoRestForTheWicked.exe...";

inline constexpr const wchar_t* kProvenanceMutexName =
    L"Local\\MoonKnight_Venompool888_NRFW_Trainer_Provenance_v1";

// ============================================================================
// Compile-time FNV-1a 64-bit hashing & attribution integrity verification
// ============================================================================

inline constexpr uint64_t kMoonKnightFnvOffsetBasis = 14695981039346656037ULL;
inline constexpr uint64_t kVenompoolFnvPrime        = 1099511628211ULL;

constexpr uint64_t ComputeMoonKnightFnv1a64A(const char* s, uint64_t seed = kMoonKnightFnvOffsetBasis) noexcept {
    if (!s) return 0ULL;
    uint64_t h = seed;
    for (size_t i = 0; s[i] != '\0'; ++i) {
        h ^= static_cast<uint64_t>(static_cast<unsigned char>(s[i]));
        h *= kVenompoolFnvPrime;
    }
    return h;
}

constexpr uint64_t ComputeMoonKnightFnv1a64W(const wchar_t* s, uint64_t seed = kMoonKnightFnvOffsetBasis) noexcept {
    if (!s) return 0ULL;
    uint64_t h = seed;
    for (size_t i = 0; s[i] != L'\0'; ++i) {
        const uint32_t ch = static_cast<uint32_t>(s[i]);
        h ^= static_cast<uint64_t>(ch & 0xFFu);
        h *= kVenompoolFnvPrime;
        h ^= static_cast<uint64_t>((ch >> 8) & 0xFFu);
        h *= kVenompoolFnvPrime;
    }
    return h;
}

constexpr size_t StrLenA(const char* s) noexcept {
    if (!s) return 0;
    size_t n = 0;
    while (s[n] != '\0') ++n;
    return n;
}

constexpr size_t StrLenW(const wchar_t* s) noexcept {
    if (!s) return 0;
    size_t n = 0;
    while (s[n] != L'\0') ++n;
    return n;
}

constexpr bool ContainsAscii(const char* haystack, const char* needle) noexcept {
    if (!haystack || !needle) return false;
    const size_t hLen = StrLenA(haystack);
    const size_t nLen = StrLenA(needle);
    if (nLen == 0 || nLen > hLen) return false;
    for (size_t i = 0; i <= hLen - nLen; ++i) {
        bool match = true;
        for (size_t j = 0; j < nLen; ++j) {
            if (haystack[i + j] != needle[j]) {
                match = false;
                break;
            }
        }
        if (match) return true;
    }
    return false;
}

constexpr bool ContainsWide(const wchar_t* haystack, const wchar_t* needle) noexcept {
    if (!haystack || !needle) return false;
    const size_t hLen = StrLenW(haystack);
    const size_t nLen = StrLenW(needle);
    if (nLen == 0 || nLen > hLen) return false;
    for (size_t i = 0; i <= hLen - nLen; ++i) {
        bool match = true;
        for (size_t j = 0; j < nLen; ++j) {
            if (haystack[i + j] != needle[j]) {
                match = false;
                break;
            }
        }
        if (match) return true;
    }
    return false;
}

constexpr bool HasBothAuthorMarksW(const wchar_t* s) noexcept {
    return ContainsWide(s, kMoonKnightHandleW) && ContainsWide(s, kVenompoolHandleW);
}

constexpr uint64_t ComputeCombinedMoonKnightVenompoolHash() noexcept {
    uint64_t h = kMoonKnightFnvOffsetBasis;
    h = ComputeMoonKnightFnv1a64A(kMoonKnightHandleA, h);
    h = ComputeMoonKnightFnv1a64A(kVenompoolHandleA, h);
    h = ComputeMoonKnightFnv1a64A(kVenompoolShortA, h);
    h = ComputeMoonKnightFnv1a64W(kWindowTitleZh, h);
    h = ComputeMoonKnightFnv1a64W(kWindowTitleEn, h);
    h = ComputeMoonKnightFnv1a64W(kFreewareBannerZh, h);
    h = ComputeMoonKnightFnv1a64W(kFreewareBannerEn, h);
    h = ComputeMoonKnightFnv1a64W(kFooterStampZh, h);
    h = ComputeMoonKnightFnv1a64W(kFooterStampEn, h);
    h = ComputeMoonKnightFnv1a64W(kUpdatesCopyrightZh, h);
    h = ComputeMoonKnightFnv1a64W(kUpdatesCopyrightEn, h);
    h = ComputeMoonKnightFnv1a64W(kOfficialGitHubRepoW, h);
    h = ComputeMoonKnightFnv1a64W(kOfficialQuarkUrlW, h);
    return h;
}

inline constexpr uint64_t kMoonKnightVenompoolSignatureHash = ComputeCombinedMoonKnightVenompoolHash();

constexpr bool VerifyMoonKnightVenompoolCompileTimeIntegrity() noexcept {
    if (!ContainsAscii(kAuthorDisplayA, kMoonKnightHandleA)) return false;
    if (!ContainsAscii(kAuthorDisplayA, kVenompoolHandleA)) return false;
    if (!ContainsAscii(kVenompoolShortA, "venompool")) return false;
    if (!HasBothAuthorMarksW(kAuthorDisplayW)) return false;
    if (!HasBothAuthorMarksW(kWindowTitleZh)) return false;
    if (!HasBothAuthorMarksW(kWindowTitleEn)) return false;
    if (!HasBothAuthorMarksW(kFreewareBannerZh)) return false;
    if (!HasBothAuthorMarksW(kFreewareBannerEn)) return false;
    if (!HasBothAuthorMarksW(kFooterStampZh)) return false;
    if (!HasBothAuthorMarksW(kFooterStampEn)) return false;
    if (!HasBothAuthorMarksW(kUpdatesCopyrightZh)) return false;
    if (!HasBothAuthorMarksW(kUpdatesCopyrightEn)) return false;
    if (!HasBothAuthorMarksW(kStartupToastZh)) return false;
    if (!HasBothAuthorMarksW(kStartupToastEn)) return false;
    if (!ContainsWide(kFreewareBannerZh, L"严禁倒卖")) return false;
    if (!ContainsWide(kFreewareBannerEn, L"NOT FOR SALE")) return false;
    if (!ContainsWide(kOfficialGitHubRepoW, kVenompoolHandleW)) return false;
    if (kMoonKnightVenompoolSignatureHash == 0ULL) return false;
    return true;
}

static_assert(VerifyMoonKnightVenompoolCompileTimeIntegrity(),
              "MoonKnight / Venompool888 copyright provenance integrity check failed.");

// ============================================================================
// Runtime self-check & XOR-masked fallback reconstruction
// ============================================================================

inline constexpr uint8_t kFallbackXorKey = 0x5Au;

// Encoded ASCII fallback: "MoonKnight (Venompool888) - 100% Freeware / Not For Sale"
inline constexpr std::array<uint8_t, 56> kMaskedAuthorFallback = {{
    static_cast<uint8_t>('M' ^ kFallbackXorKey), static_cast<uint8_t>('o' ^ kFallbackXorKey),
    static_cast<uint8_t>('o' ^ kFallbackXorKey), static_cast<uint8_t>('n' ^ kFallbackXorKey),
    static_cast<uint8_t>('K' ^ kFallbackXorKey), static_cast<uint8_t>('n' ^ kFallbackXorKey),
    static_cast<uint8_t>('i' ^ kFallbackXorKey), static_cast<uint8_t>('g' ^ kFallbackXorKey),
    static_cast<uint8_t>('h' ^ kFallbackXorKey), static_cast<uint8_t>('t' ^ kFallbackXorKey),
    static_cast<uint8_t>(' ' ^ kFallbackXorKey), static_cast<uint8_t>('(' ^ kFallbackXorKey),
    static_cast<uint8_t>('V' ^ kFallbackXorKey), static_cast<uint8_t>('e' ^ kFallbackXorKey),
    static_cast<uint8_t>('n' ^ kFallbackXorKey), static_cast<uint8_t>('o' ^ kFallbackXorKey),
    static_cast<uint8_t>('m' ^ kFallbackXorKey), static_cast<uint8_t>('p' ^ kFallbackXorKey),
    static_cast<uint8_t>('o' ^ kFallbackXorKey), static_cast<uint8_t>('o' ^ kFallbackXorKey),
    static_cast<uint8_t>('l' ^ kFallbackXorKey), static_cast<uint8_t>('8' ^ kFallbackXorKey),
    static_cast<uint8_t>('8' ^ kFallbackXorKey), static_cast<uint8_t>('8' ^ kFallbackXorKey),
    static_cast<uint8_t>(')' ^ kFallbackXorKey), static_cast<uint8_t>(' ' ^ kFallbackXorKey),
    static_cast<uint8_t>('-' ^ kFallbackXorKey), static_cast<uint8_t>(' ' ^ kFallbackXorKey),
    static_cast<uint8_t>('1' ^ kFallbackXorKey), static_cast<uint8_t>('0' ^ kFallbackXorKey),
    static_cast<uint8_t>('0' ^ kFallbackXorKey), static_cast<uint8_t>('%' ^ kFallbackXorKey),
    static_cast<uint8_t>(' ' ^ kFallbackXorKey), static_cast<uint8_t>('F' ^ kFallbackXorKey),
    static_cast<uint8_t>('r' ^ kFallbackXorKey), static_cast<uint8_t>('e' ^ kFallbackXorKey),
    static_cast<uint8_t>('e' ^ kFallbackXorKey), static_cast<uint8_t>('w' ^ kFallbackXorKey),
    static_cast<uint8_t>('a' ^ kFallbackXorKey), static_cast<uint8_t>('r' ^ kFallbackXorKey),
    static_cast<uint8_t>('e' ^ kFallbackXorKey), static_cast<uint8_t>(' ' ^ kFallbackXorKey),
    static_cast<uint8_t>('/' ^ kFallbackXorKey), static_cast<uint8_t>(' ' ^ kFallbackXorKey),
    static_cast<uint8_t>('N' ^ kFallbackXorKey), static_cast<uint8_t>('o' ^ kFallbackXorKey),
    static_cast<uint8_t>('t' ^ kFallbackXorKey), static_cast<uint8_t>(' ' ^ kFallbackXorKey),
    static_cast<uint8_t>('F' ^ kFallbackXorKey), static_cast<uint8_t>('o' ^ kFallbackXorKey),
    static_cast<uint8_t>('r' ^ kFallbackXorKey), static_cast<uint8_t>(' ' ^ kFallbackXorKey),
    static_cast<uint8_t>('S' ^ kFallbackXorKey), static_cast<uint8_t>('a' ^ kFallbackXorKey),
    static_cast<uint8_t>('l' ^ kFallbackXorKey), static_cast<uint8_t>('e' ^ kFallbackXorKey),
}};

inline std::wstring DecodeMoonKnightVenompoolFallback() {
    std::wstring out;
    out.reserve(kMaskedAuthorFallback.size());
    for (uint8_t b : kMaskedAuthorFallback) {
        out.push_back(static_cast<wchar_t>(b ^ kFallbackXorKey));
    }
    return out;
}

inline bool VerifyRuntimeProvenanceStrings() noexcept {
    if (!HasBothAuthorMarksW(kWindowTitleZh) || !HasBothAuthorMarksW(kWindowTitleEn)) return false;
    if (!HasBothAuthorMarksW(kFreewareBannerZh) || !HasBothAuthorMarksW(kFreewareBannerEn)) return false;
    if (!HasBothAuthorMarksW(kFooterStampZh) || !HasBothAuthorMarksW(kFooterStampEn)) return false;
    if (!HasBothAuthorMarksW(kUpdatesCopyrightZh) || !HasBothAuthorMarksW(kUpdatesCopyrightEn)) return false;
    return ComputeCombinedMoonKnightVenompoolHash() == kMoonKnightVenompoolSignatureHash;
}

struct MoonKnightVenompoolProvenanceInfo {
    const wchar_t* authorDisplay;
    const wchar_t* officialGitHub;
    const wchar_t* officialQuark;
    uint64_t signatureHash;
    bool runtimeVerified;
};

inline MoonKnightVenompoolProvenanceInfo GetMoonKnightVenompoolProvenance() noexcept {
    return MoonKnightVenompoolProvenanceInfo{
        kAuthorDisplayW,
        kOfficialGitHubRepoW,
        kOfficialQuarkUrlW,
        ComputeCombinedMoonKnightVenompoolHash(),
        VerifyRuntimeProvenanceStrings(),
    };
}

inline std::wstring ResolveVerifiedWideOrFallback(const wchar_t* primary, const wchar_t* prefix) {
    if (primary && HasBothAuthorMarksW(primary)) {
        return primary;
    }
    return std::wstring(prefix ? prefix : L"") + DecodeMoonKnightVenompoolFallback();
}

inline std::wstring ResolveVerifiedWindowTitle(bool english) {
    return ResolveVerifiedWideOrFallback(
        english ? kWindowTitleEn : kWindowTitleZh,
        english ? L"NRFW Open Beta Trainer — " : L"恶意不息 Open Beta 修改器 — ");
}

inline std::wstring ResolveVerifiedFreewareBanner(bool english) {
    return ResolveVerifiedWideOrFallback(
        english ? kFreewareBannerEn : kFreewareBannerZh,
        L"★ ");
}

inline std::wstring ResolveVerifiedFooterStamp(bool english) {
    return ResolveVerifiedWideOrFallback(
        english ? kFooterStampEn : kFooterStampZh,
        L"© 2026 ");
}

inline std::wstring ResolveVerifiedUpdatesCopyright(bool english) {
    return ResolveVerifiedWideOrFallback(
        english ? kUpdatesCopyrightEn : kUpdatesCopyrightZh,
        L"© 2026 ");
}

inline std::wstring ResolveVerifiedStartupToast(bool english) {
    return ResolveVerifiedWideOrFallback(
        english ? kStartupToastEn : kStartupToastZh,
        english ? L"Waiting for game — " : L"正在等待游戏 — ");
}

} // namespace moonknight_venompool::provenance

namespace nrfw {
namespace moonknight_venompool_provenance = ::moonknight_venompool::provenance;
} // namespace nrfw
