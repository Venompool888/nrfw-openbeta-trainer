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
#include "memory_engine.hpp"
#include "demo_data.hpp"
#include "finley_catalog.hpp"
#include "il2cpp_resolver.hpp"
#include "instagib.hpp"
#include "item_catalog.hpp"
#include "loadout_store.hpp"
#include "moonknight_venompool_provenance.hpp"
#include "resource_loot_catalog.hpp"
#include "scribe_recipe_catalog.hpp"
#include "shortcut_catalog.hpp"
#include "trainer_api.hpp"
#include "whisper_catalog.hpp"
#include "whisper_routing.hpp"
#include <bit>
#include "upgrade_guard.hpp"
#include "updater_api.hpp"

static_assert(moonknight_venompool::provenance::VerifyMoonKnightVenompoolCompileTimeIntegrity(),
              "MoonKnight / Venompool888 copyright provenance integrity check failed");

#include <tlhelp32.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <deque>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace nrfw {

namespace {

struct ScopedHandle {
    HANDLE h = nullptr;
    ScopedHandle() noexcept = default;
    explicit ScopedHandle(HANDLE handle) noexcept : h(handle) {}
    ~ScopedHandle() {
        Reset();
    }
    ScopedHandle(const ScopedHandle&) = delete;
    ScopedHandle& operator=(const ScopedHandle&) = delete;
    void Reset(HANDLE newHandle = nullptr) noexcept {
        if (h != nullptr && h != INVALID_HANDLE_VALUE) {
            CloseHandle(h);
        }
        h = newHandle;
    }
    HANDLE Release() noexcept {
        HANDLE tmp = h;
        h = nullptr;
        return tmp;
    }
    bool Valid() const noexcept { return h != nullptr && h != INVALID_HANDLE_VALUE; }
};

struct SrwExclusiveLock {
    SRWLOCK* lock;
    explicit SrwExclusiveLock(SRWLOCK& l) noexcept : lock(&l) { AcquireSRWLockExclusive(lock); }
    ~SrwExclusiveLock() { ReleaseSRWLockExclusive(lock); }
    SrwExclusiveLock(const SrwExclusiveLock&) = delete;
    SrwExclusiveLock& operator=(const SrwExclusiveLock&) = delete;
};

struct SrwSharedLock {
    SRWLOCK* lock;
    explicit SrwSharedLock(SRWLOCK& l) noexcept : lock(&l) { AcquireSRWLockShared(lock); }
    ~SrwSharedLock() { ReleaseSRWLockShared(lock); }
    SrwSharedLock(const SrwSharedLock&) = delete;
    SrwSharedLock& operator=(const SrwSharedLock&) = delete;
};

bool EqualsIgnoreCase(const wchar_t* a, const wchar_t* b) noexcept {
    if (!a || !b) {
        return false;
    }
    return _wcsicmp(a, b) == 0;
}

std::string WideToUtf8Diag(const std::wstring& ws) {
    if (ws.empty()) {
        return {};
    }
    const int needed = WideCharToMultiByte(CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()),
                                           nullptr, 0, nullptr, nullptr);
    if (needed <= 0) {
        return {};
    }
    std::string out(static_cast<size_t>(needed), '\0');
    const int written = WideCharToMultiByte(CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()),
                                            out.data(), needed, nullptr, nullptr);
    if (written <= 0) {
        return {};
    }
    return out;
}

std::wstring SanitizeSingleLineW(std::wstring msg) {
    for (wchar_t& ch : msg) {
        if (ch == L'\r' || ch == L'\n' || ch == L'\t') {
            ch = L' ';
        }
    }
    return msg;
}

std::string FormatHex32(uint32_t v) {
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "0x%08X", static_cast<unsigned>(v));
    return std::string(buf);
}

std::string FormatHex64(uint64_t v) {
    char buf[24]{};
    std::snprintf(buf, sizeof(buf), "0x%llX", static_cast<unsigned long long>(v));
    return std::string(buf);
}

std::string FormatFourCc(uint32_t tag) {
    char c[5]{};
    for (int i = 0; i < 4; ++i) {
        const unsigned char b = static_cast<unsigned char>((tag >> (i * 8)) & 0xFFu);
        c[i] = (b >= 32 && b < 127) ? static_cast<char>(b) : '.';
    }
    char buf[32]{};
    std::snprintf(buf, sizeof(buf), "0x%08X (\"%s\")", static_cast<unsigned>(tag), c);
    return std::string(buf);
}

const char* AttachErrorName(AttachError e) noexcept {
    switch (e) {
    case AttachError::None: return "None";
    case AttachError::ProcessNotFound: return "ProcessNotFound";
    case AttachError::SnapshotFailed: return "SnapshotFailed";
    case AttachError::OpenProcessAccessDenied: return "OpenProcessAccessDenied";
    case AttachError::OpenProcessFailed: return "OpenProcessFailed";
    case AttachError::HandleStripped: return "HandleStripped";
    case AttachError::ModuleNotFound: return "ModuleNotFound";
    case AttachError::RuntimeResolveFailed: return "RuntimeResolveFailed";
    case AttachError::WaitingForWorld: return "WaitingForWorld";
    }
    return "Unknown";
}

std::wstring DirectoryOfPath(const std::wstring& fullPath) {
    const size_t pos = fullPath.find_last_of(L"\\/");
    if (pos == std::wstring::npos) {
        return {};
    }
    return fullPath.substr(0, pos);
}

int64_t ComputeEffectiveMax(int64_t maxAmount, int64_t cap) noexcept {
    if (maxAmount <= 0) {
        return 0;
    }
    if (cap <= 0 || cap == kFpOne) {
        return maxAmount;
    }
    const __int128 prod = static_cast<__int128>(maxAmount) * static_cast<__int128>(cap) + 0x8000;
    if ((prod >> 16) > INT64_MAX) return 0;
    return static_cast<int64_t>(prod >> 16);
}

uint64_t Fnv1a64(const void* data, size_t len, uint64_t seed = 14695981039346656037ULL) noexcept {
    const auto* bytes = static_cast<const uint8_t*>(data);
    uint64_t h = seed;
    for (size_t i = 0; i < len; ++i) {
        h ^= static_cast<uint64_t>(bytes[i]);
        h *= 1099511628211ULL;
    }
    return h;
}

constexpr const wchar_t* kTargetProcessName = L"NoRestForTheWicked.exe";
constexpr const wchar_t* kGameAssemblyName  = L"GameAssembly.dll";
constexpr DWORD kActiveTickIntervalMs       = 16; // ~60 Hz while toggles or a fee change are active
constexpr DWORD kIdleTickIntervalMs         = 80; // ~12.5 Hz when all toggles are OFF (wakes instantly on command/toggle)

// ============================================================================
// Verified Open Beta Quantum Offsets (docs/quantum-memory-spec.md & item-spawner-spec.md)
// ============================================================================

constexpr size_t kOffSessionHandlerBoundHandle = 0x28;
constexpr size_t kOffSessionState              = 0x14; // int32_t: 4 == Running
constexpr int32_t kSessionStateRunning         = 4;
constexpr size_t kOffSessionInsertedPlayer     = 0x400; // uint8_t: 1 == player in world
// Build 36880. See docs/multiplayer.md for session, local player and transport checks.
constexpr size_t kOffSessionHandleId           = 0x18;
constexpr size_t kOffSessionDefinitionType     = 0x2B4; // inline SessionDefinition.Type
constexpr size_t kOffSessionOnlineHandler      = 0x3D0;
constexpr size_t kOffSessionDeterministic      = 0x450;
constexpr size_t kOffQuantumLocalPlayerMap     = 0x10;
constexpr size_t kOffQuantumNetwork            = 0x48;
constexpr size_t kOffQuantumMode               = 0x90;
constexpr size_t kOffQuantumGame               = 0x108;
constexpr size_t kOffLocalNetworkSession       = 0x18;
constexpr size_t kOffPlayerMapPlayers          = 0x10; // List<PlayerRef>
constexpr size_t kOffPlayersGame               = 0x18;
constexpr size_t kOffSessionGame               = 0x448;
constexpr size_t kOffGameCurrentFrames         = 0x10;
constexpr size_t kOffGameAssetResolver         = 0x288;
constexpr size_t kOffFramesVerified            = 0x10;
constexpr size_t kOffFramesPredicted           = 0x18;

constexpr size_t kOffPlayersLocalPlayerState   = 0x48;
constexpr size_t kOffPlayerViewHeroEnt         = 0x18;
constexpr size_t kOffPlayerViewPlayerRef       = 0x20;

// Quantum.Core.FrameBase / Quantum.Frame offsets
constexpr size_t kOffFrameVerified             = 0x18; // uint8_t (1 = Verified, 0 = Predicted)
constexpr size_t kOffFrameNumber               = 0x28; // int32_t (> 0)
constexpr size_t kOffFrameContext              = 0x30; // Fallback SmallAssetRefs chain
constexpr size_t kOffFrameHeap                 = 0x58; // Frame._frameHeap -> +0x10 BlockBasedHeap*
constexpr size_t kOffFrameCapacity             = 0x94; // int32_t (start of 0x40-byte ECS header block)
constexpr size_t kOffFrameInfo                 = 0xA0; // EntityInfo* (stride 0x10)
constexpr size_t kOffFrameComponentMasks       = 0xB0; // uint64_t*
constexpr size_t kOffFrameComponentMaskShift   = 0xBC; // uint32_t
constexpr size_t kOffFrameSparseSets           = 0xC8; // ComponentDataSparseSet* (stride 0x60)
constexpr size_t kOffFrameSparseSetsLength     = 0xD0; // int32_t
constexpr size_t kFrameEcsHeaderSize           = 0x40; // 0x94 .. 0xD3 inclusive
constexpr size_t kOffFrameSharedPredictedData  = 0x1B0;
constexpr size_t kOffFrameVerifiedData         = 0x198;
constexpr size_t kOffFrameInstanceDataStorage  = 0x220; // InstanceDataStorageSystem*
constexpr size_t kOffFrameArmamentSystem       = 0x238;
constexpr size_t kOffVerifiedDataRealmContents = 0x1E8; // SerializationSystemState.RealmContents
constexpr size_t kOffRealmPrimeStates          = 0x28;
constexpr size_t kOffPrimeStatesValues         = 0x10;
constexpr size_t kOffFrameActivePlayers        = 0x354; // uint32_t
constexpr size_t kOffFrameGlobals              = 0x368; // Quantum._globals_*
constexpr size_t kOffFrameRuntimeConfig        = 0x378; // Quantum.RuntimeConfig*

// Wave 2: Quantum._globals_ verified Build 36880 unboxed offsets (zero hardcoded RVAs)
[[maybe_unused]] constexpr size_t kOffGlobalsGameTick           = 0x298; // int32_t
constexpr size_t kOffGlobalsGameTimeScale      = 0x2A8; // FP (int64_t)
constexpr size_t kOffGlobalsWeatherState       = 0xA80; // WeatherSystemState (0x60B)
constexpr size_t kOffWeatherSnapshot           = 0x30;  // _globals_+0xAB0: 8x int32_t Q16.16
constexpr size_t kOffWeatherEnabled            = 0x5C;  // _globals_+0xADC: uint8_t
constexpr size_t kOffGlobalsPersistentClock    = 0xAE0; // PersistentClockData (0x28B)
constexpr size_t kOffClockGameTimeBase         = 0x00;  // int64_t (100ns .NET ticks)
[[maybe_unused]] constexpr size_t kOffClockRealTimeOffset       = 0x08;  // int64_t
[[maybe_unused]] constexpr size_t kOffClockRealmRunTimeBase     = 0x10;  // int64_t
constexpr size_t kOffClockGameTimeBaseFrame    = 0x18;  // int32_t
[[maybe_unused]] constexpr size_t kOffClockSessionStartFrame    = 0x1C;  // int32_t
constexpr size_t kOffClockIsPaused             = 0x20;  // uint8_t
constexpr size_t kOffGlobalsPlagueState        = 0xB38; // PlagueSystemState (0x10B)
constexpr size_t kOffGlobalsRealmDifficulty    = 0xBA0; // uint8_t (0=Resolve, 1=Cinders, 2=Torment)
constexpr size_t kOffGlobalsIgnoreTraitReqs    = 0xBA4; // uint8_t
constexpr size_t kOffGlobalsLosslessFishing    = 0xBA5; // uint8_t
constexpr size_t kOffGlobalsRareOnlyFishing    = 0xBA6; // uint8_t

// Wave 2: PoiseComponent & HeroComponent extended offsets (Build 36880)
constexpr size_t kPoiseComponentSize           = 0x28;
[[maybe_unused]] constexpr size_t kOffPoiseInterruption         = 0x00;  // FP (int64_t)
constexpr size_t kOffPoiseStagger              = 0x10;  // FP (int64_t)
constexpr size_t kOffPoiseInfiniteEnabled      = 0x20;  // uint8_t

constexpr size_t kOffHeroExpMultiplier         = 0xC18; // FP (int64_t)
constexpr size_t kOffHeroLoadRatio             = 0xC28; // FP (int64_t)
constexpr size_t kOffHeroMoveSpeedMult         = 0xC38; // FP (int64_t)
constexpr size_t kOffHeroFlags                 = 0xCA4; // uint32_t (SelfInCombat=0x1000)
constexpr uint32_t kHeroFlagSelfInCombat       = 0x1000u;
constexpr size_t kOffHeroDebugFlags            = 0xCA8; // uint32_t
constexpr size_t kOffHeroWeightClass           = 0xCB0; // int32_t (0=Fast, 1=Normal, 2=Heavy, 3=Encumbered)
constexpr size_t kOffHeroUtilityRuneSlots      = 0xCB4; // HeroRuneSlot[8] (8 * 4B)
constexpr uint8_t kHeroDebugKeepItemsOnDeath   = 0x02;
constexpr uint8_t kHeroDebugInstagib           = 0x08;
constexpr uint8_t kHeroDebugIgnoreItemReqs     = 0x20;  // Build 36823 verified (NOT 0x10!)
constexpr uint8_t kHeroDebugForceTornDrops     = 0x40;

// The combat panel reads the common prefix of the stats array. The
// update flag after the full array is resolved separately for each build.
constexpr size_t kStatsArrayCount              = 155;
constexpr size_t kStatsArrayBytes              = kStatsArrayCount * 8; // 0x4D8
constexpr size_t kOffStatsIncomingClassInsight = 0x81 * 8; // StatType::IncomingClassInsight (129) -> 0x408

// Wave 2: .NET tick constants for PersistentClock / Finley daily 07:00 reset
constexpr int64_t kDotNetTicksPerSecond        = 10000000LL;
constexpr int64_t kDotNetTicksPerHour          = 36000000000LL;
constexpr int64_t kDotNetTicksPerDay           = 864000000000LL;
constexpr int32_t kFinleyDailyResetHour        = 7;

// Disassembly-verified PackedStatValue.Unpack (Build 36823 @ 0x805AA0)
inline double EvalPackedStatDisplay(uint64_t raw8) noexcept {
    const uint32_t b = static_cast<uint32_t>(raw8 & 0xFFFFFFFFULL);
    int64_t base = static_cast<int64_t>(b & 0x03FFFFFFU) << ((b >> 26) & 0x1FU);
    if (b & 0x80000000U) base = -base;

    const uint16_t cp = static_cast<uint16_t>((raw8 >> 32) & 0xFFFFU);
    int64_t comp = static_cast<int64_t>(cp & 0x07FFU) << ((cp >> 11) & 0x0FU);
    if (cp & 0x8000U) comp = -comp;

    const uint16_t p = static_cast<uint16_t>((raw8 >> 48) & 0xFFFFU);
    int64_t pct = static_cast<int64_t>(p & 0x07FFU) << ((p >> 11) & 0x0FU);
    if (p & 0x8000U) pct = -pct;

    double v = static_cast<double>(base) / 65536.0;
    v *= static_cast<double>(kFpOne + pct) / 65536.0;
    v *= static_cast<double>(kFpOne + comp) / 65536.0;
    return v;
}

// Disassembly-verified PackedStatValue::PackField (GameAssembly.dll 0x959FD8 / 0x3B06A44):
// 16-bit offset field (sign:1, exp:4, mant:11), max magnitude = 2047 << 15 = 67,076,096 (+1023.5 -> 1024.5x).
inline constexpr int64_t kPackedStatOffsetMaxDeltaFp = (2047LL << 15); // 0x3FF8000

inline int64_t UnpackStatOffsetField16(uint16_t bits) noexcept {
    const uint64_t mant = bits & 0x07FFu;
    const uint32_t exp = (bits >> 11) & 0x0Fu;
    int64_t delta = static_cast<int64_t>(mant << exp);
    if (bits & 0x8000u) delta = -delta;
    return delta;
}

inline uint16_t PackStatOffsetField16(int64_t deltaFp) noexcept {
    if (deltaFp > kPackedStatOffsetMaxDeltaFp) deltaFp = kPackedStatOffsetMaxDeltaFp;
    if (deltaFp < -kPackedStatOffsetMaxDeltaFp) deltaFp = -kPackedStatOffsetMaxDeltaFp;
    if (deltaFp == 0) return 0;
    const uint16_t signBit = (deltaFp < 0) ? 0x8000u : 0u;
    const uint64_t absVal = static_cast<uint64_t>(deltaFp < 0 ? -deltaFp : deltaFp);
    const int msb = 63 - std::countl_zero(absVal);
    int shift = msb - 10; // (msb + 1) - 11
    if (shift <= 0) {
        return static_cast<uint16_t>(signBit | (absVal & 0x07FFu));
    }
    const uint64_t halfMinus1 = (1ULL << (shift - 1)) - 1ULL;
    const uint64_t lsb = (absVal >> shift) & 1ULL;
    uint64_t rounded = (absVal + halfMinus1 + lsb) >> shift;
    if (rounded >= 0x800ULL) {
        rounded >>= 1;
        ++shift;
        if (shift > 15) {
            shift = 15;
            rounded = 0x7FFULL;
        }
    }
    return static_cast<uint16_t>(signBit | (static_cast<uint16_t>(shift) << 11) | static_cast<uint16_t>(rounded & 0x07FFu));
}

// Scales ONLY the upper 16-bit compoundingPercentage field of PackedStatValue by multFp (Q16.16),
// preserving baseValue[0..31] and percentage[32..47] untouched (matches NrfwMultiplierUpdate in toggle_update.S).
inline uint64_t ScalePackedStatCompounding(uint64_t packed, int64_t multFp) noexcept {
    const uint16_t cp16 = static_cast<uint16_t>((packed >> 48) & 0xFFFFu);
    const int64_t vanillaCompFp = kFpOne + UnpackStatOffsetField16(cp16);
    const int64_t scaledCompFp = (vanillaCompFp * multFp + 0x8000LL) >> 16;
    const uint16_t newCp16 = PackStatOffsetField16(scaledCompFp - kFpOne);
    return (packed & 0x0000FFFFFFFFFFFFULL) | (static_cast<uint64_t>(newCp16) << 48);
}

// Strict eligibility predicate for Cerim Core Unlock-All (verified across all 82 Open Beta AttributeCoreMeta assets):
//   - Allows 39 public shop cores (!HideFromShop && UnlockCurrencyCosts > 0 && UnlockIchorItem == 0; sumCost = 39)
//   - Allows 9 Boss Ichor cores (UnlockIchorItem != 0 && UnlockCurrencyCosts == 0; sumCost = 0)
//   - Rejects 15 unreleased hidden cores (HideFromShop && UnlockIchorItem == 0; phantom cost = 20 that wipes currency)
//   - Rejects 19 ExtraConditions faction/world-event cores (must never be in PurchasedCores)
struct AttributeCoreFilterInfo {
    bool hideFromShop = false;
    int32_t unlockCurrencyCosts = 0;
    int64_t unlockIchorItem = 0;
    bool hasExtraConditions = false;
};

inline bool IsEligibleCerimCoreForUnlockAll(const AttributeCoreFilterInfo& c) noexcept {
    if (c.hasExtraConditions) return false;
    const bool isPublicShopCore = !c.hideFromShop && c.unlockCurrencyCosts > 0 && c.unlockIchorItem == 0;
    const bool isBossIchorCore = c.unlockIchorItem != 0 && c.unlockCurrencyCosts == 0;
    return isPublicShopCore || isBossIchorCore;
}

// Positive whitelist of stackable Quantum.LootItemFilter enum values (verified from global-metadata.dat v39).
// Excludes Weapons (1..22, 92..99, 106..112, 143), Armor (23..27), Tools (62..66, 83..84, 144),
// Rings/Trinkets (67..69), Recipes (81..82), Runes (34, 113), Quest/Keys (28, 33), Furniture (114..117).
inline bool IsStackableGatherLootFilter(int32_t filter) noexcept {
    if (filter >= 29 && filter <= 32) return true;  // Potion, WeaponOil, Bomb, Resources
    if (filter >= 35 && filter <= 40) return true;  // Seeds, Consumable, Usable, Food, Ingredient, Component
    if (filter >= 47 && filter <= 60) return true;  // Meat..Foraged, Meals, Wood, Ore, Rock, Gem
    if (filter >= 71 && filter <= 80) return true;  // Root..Brick
    if (filter >= 85 && filter <= 90) return true;  // Cooking, Crafting, Cloth/Leather/Mesh/PlateMaterial
    if (filter == 103) return true;                 // Ember
    if (filter >= 119 && filter <= 142) return true;// EndgameCurrency, all 21 Gems (120..140), Coal, Sap
    if (filter == 145 || filter == 146) return true;// Farming, FarmCure
    return false;
}

inline int32_t FloatToQ16(float v) noexcept {
    const float c = std::clamp(v, -16.0f, 16.0f);
    return static_cast<int32_t>(std::llround(static_cast<double>(c) * 65536.0));
}

inline float Q16ToFloat(int32_t v) noexcept {
    return static_cast<float>(static_cast<double>(v) / 65536.0);
}

inline void ClassifyTimePhase(float hourOfDay, std::wstring& zh, std::wstring& en) {
    if (hourOfDay >= 5.0f && hourOfDay < 8.0f) {
        zh = L"黎明"; en = L"Dawn";
    } else if (hourOfDay >= 8.0f && hourOfDay < 17.0f) {
        zh = L"白昼"; en = L"Day";
    } else if (hourOfDay >= 17.0f && hourOfDay < 20.5f) {
        zh = L"黄昏"; en = L"Dusk";
    } else {
        zh = L"黑夜"; en = L"Night";
    }
}

inline int32_t ClassifyWeatherPreset(const WeatherSnapshot& w) noexcept {
    // DynamicWeatherSnapshot.IsSnowing uses a strict temperature threshold.
    // Both snow and light rain have 0.25 precipitation in the game data.
    constexpr float stormThreshold = 0xB336 / 65536.0f;
    if (w.plagued >= 0.45f) return 5;
    if (w.precipitation > 0.0f && w.temperature < 0.5f) return 6;
    if (w.precipitation >= 0.5f)
        return (w.thunderness >= 0.5f || w.windStrength >= stormThreshold) ? 3 : 7;
    if (w.precipitation > 0.0f) return 2;
    if (w.fogginess >= 0.5f) return 4;
    return w.cloudCover >= stormThreshold ? 0 : 1;
}

inline WeatherPresetLabel WeatherConditionLabel(int32_t id) noexcept {
    return id > 0 && IsWeatherPresetId(id) ? kWeatherPresets[id] : WeatherPresetLabel{L"阴天", L"Overcast"};
}

inline void DescribeWeather(WeatherSnapshot& w) {
    w.presetId = ClassifyWeatherPreset(w);
    const auto label = WeatherConditionLabel(w.presetId);
    w.presetNameZh = label.zh;
    w.presetNameEn = label.en;
}

inline void FillWeatherPreset(int32_t presetId, WeatherSnapshot& w) {
    w.dynamicEnabled = (presetId == 0);
    if (w.dynamicEnabled) return; // Auto resumes generation without replacing the current channels.
    w.cloudCover = 0.0f;
    w.fogginess = 0.0f;
    w.plagued = 0.0f;
    w.precipitation = 0.0f;
    w.temperature = 0.55f;
    w.thunderness = 0.0f;
    w.windDirection = 0.25f;
    w.windStrength = 0.15f;
    switch (presetId) {
        case 1: // Clear
            w.cloudCover = 0.12f;
            w.windStrength = 0.12f;
            break;
        case 2: // LightRain
        case 6: // Snow
        case 7: // HeavyRain
            // WeatherPresetData.Snapshot, identical in 36880, 37072 and 37081.
            w.cloudCover = 0.5f;
            w.precipitation = presetId == 7 ? 0.75f : 0.25f;
            w.temperature = presetId == 6 ? 0.0f : 1.0f;
            w.windDirection = Q16ToFloat(44315);
            w.windStrength = Q16ToFloat(22938);
            break;
        case 3: // ThunderStorm
            w.cloudCover = 1.0f;
            w.precipitation = 1.0f;
            w.temperature = 1.0f;
            w.thunderness = 1.0f;
            w.windDirection = Q16ToFloat(44315);
            w.windStrength = Q16ToFloat(58982);
            break;
        case 4: // Dense Fog
            w.cloudCover = 0.72f;
            w.fogginess = 0.92f;
            w.temperature = 0.40f;
            w.windStrength = 0.18f;
            break;
        case 5: // Plague Sky
            w.cloudCover = 0.85f;
            w.fogginess = 0.58f;
            w.plagued = 0.90f;
            w.precipitation = 0.20f;
            w.windStrength = 0.45f;
            break;
    }
    DescribeWeather(w);
}

// RuntimeCharacterData / KnownItemsCollection (Build 27544212 verified)
constexpr size_t kOffHeroCharacterRef          = 0xCAC; // int32_t inside HeroComponent
constexpr size_t kOffVerifiedDataCharList      = 0x1F0; // ReadOnlySpan/List { items*, int32 count }
constexpr size_t kOffCharEntryRef              = 0x38;  // int32_t charRef
constexpr size_t kOffCharEntryContents         = 0x40;  // RuntimeCharacterDataContents*
constexpr size_t kOffCharContentsKnownItems    = 0x68;  // KnownItemsCollection*
constexpr size_t kOffKnownItemsList            = 0x10;  // List<SerializedKnownItemEntry>*
constexpr size_t kOffListItems                 = 0x10;  // T[]
constexpr size_t kOffListSize                  = 0x18;  // int32_t
constexpr size_t kSerializedKnownItemStride    = 0x10;  // { int64_t guid; uint8_t flags; pad[7]; }
constexpr uint8_t kKnownItemFlagRecipeLearned  = 0x01;
constexpr size_t kOffRuntimeCfgDefaultRecipes  = 0xE8;  // starter recipes container -> +0x10 AssetRef[]

constexpr size_t kOffGlobalsItemsPendingStats  = 0xB90; // QListPtr<ItemRef>

constexpr size_t kSparseSetStride              = 0x60;
constexpr size_t kEntityInfoStride             = 0x10;
constexpr uint32_t kEntityActiveBit            = 0x80000000U;

// Component unboxed offsets (Phase 1)
constexpr size_t kHealthComponentSize          = 0x50;
constexpr size_t kOffHealthAmount              = 0x00; // FP (int64_t)
constexpr size_t kOffHealthCap                 = 0x08; // FP (int64_t)
constexpr size_t kOffHealthMaxAmount           = 0x28; // FP (int64_t)
constexpr size_t kOffHealthPreventDeath        = 0x40; // uint32_t
constexpr size_t kOffHealthInfiniteEnabled     = 0x48; // uint8_t
constexpr uint32_t kPreventDeathDebugFlag      = 0x00000008U;

constexpr size_t kStaminaComponentSize         = 0x40;
constexpr size_t kOffStaminaAmount             = 0x00; // FP (int64_t)
constexpr size_t kOffStaminaCap                = 0x10; // FP (int64_t)
constexpr size_t kOffStaminaMaxAmount          = 0x20; // FP (int64_t)
constexpr size_t kOffStaminaWeightClassRegen   = 0x30; // FP (int64_t)
constexpr size_t kOffStaminaInfiniteEnabled    = 0x3C; // uint8_t

constexpr size_t kFocusComponentSize           = 0x30;
constexpr size_t kOffFocusAmount               = 0x00; // FP (int64_t)
constexpr size_t kOffFocusCap                  = 0x08; // FP (int64_t)
constexpr size_t kOffFocusMaxAmount            = 0x10; // FP (int64_t)
constexpr size_t kOffFocusInfiniteEnabled      = 0x28; // uint8_t

constexpr size_t kLevelComponentSize           = 0x18;
constexpr size_t kOffLevelExperience           = 0x00; // FP (int64_t)
constexpr size_t kOffLevelValue                = 0x10; // int32_t

constexpr size_t kOffStatsEquippedWeight       = 53 * 8; // StatsComponent._Stats_[53] (uint64_t PackedStatValue)
constexpr size_t kOffStatsUpdateRequested      = 0x4DC; // uint8_t
constexpr size_t kOffStatsUpdateRequested37072 = 0x514;
constexpr int64_t kWeightlessMoveSpeedMult     = 72090LL; // Featherweight 1.10x FP (Q48.16)
constexpr int64_t kWeightlessStaminaRegen      = 65536LL; // Featherweight 1.00x FP (Q48.16)

constexpr size_t kClassComponentSize           = 0x2F0;
constexpr size_t kClassSlotStride              = 0x10;
constexpr size_t kClassSlotCount               = 43; // indices 0..42
constexpr size_t kOffClassPackedData           = 0x00; // uint64_t (bit 63 = Discovered)
constexpr size_t kOffClassCurrentPoints        = 0x08; // uint16_t (0..60000)
constexpr size_t kOffClassTotalPoints          = 0x0A; // uint16_t (0..60000)
constexpr size_t kOffClassTraits               = 0x2B0; // AssetRef<CharacterClassTraitData>[6] (6 * 8B)
constexpr size_t kOffClassActiveId             = 0x2E8; // int32_t
constexpr size_t kOffClassRefresh              = 0x2EC; // uint8_t
constexpr uint64_t kClassDiscoveredBit         = 0x8000000000000000ULL;

constexpr size_t kOffSpecialStateFlags         = 0x00; // uint64_t
constexpr uint64_t kSpecialStateInvincible     = 0x0000000000000010ULL;

constexpr size_t kOffAiTargetableReasons       = 0xB0; // uint16_t
constexpr uint16_t kNonTargetableDebugBit      = 0x0008U;

constexpr size_t kOffPlayerCtrlHero            = 0x1E8; // EntityRef
constexpr size_t kOffPlayerCtrlPlayerRef       = 0x248; // int32_t

// Inventory / Equipment / Currency offsets (Phase 2 — item-spawner-spec.md)
constexpr size_t kOffInvCompInventoryRef       = 0x18; // InventoryRef { uint32_t Index; uint32_t Version; }
constexpr size_t kOffHeroInvCrucible           = 0x10; // int32_t
constexpr size_t kOffHeroInvGold               = 0x14; // int32_t
constexpr size_t kOffEquipCompItems            = 0x18; // ItemRef[36]
constexpr size_t kOffEquipCurrentLeftHand      = 0x13C; // int32_t (0..2)
constexpr size_t kOffEquipCurrentRightHand     = 0x140; // int32_t (0..2)
constexpr size_t kEquipSlotCount               = 36;

constexpr size_t kOffItemPendingDestroy        = 0x000; // uint8_t
constexpr size_t kOffItemRef                   = 0x004; // ItemRefHandle (8B)
constexpr size_t kOffItemCreationLevel         = 0x010; // uint8_t
constexpr size_t kOffItemLevel                 = 0x011; // uint8_t
constexpr size_t kOffItemRarity                = 0x012; // uint8_t
constexpr size_t kOffItemSeed                  = 0x014; // int32_t
constexpr size_t kOffItemIsNew                 = 0x018; // uint32_t
constexpr size_t kOffItemCount                 = 0x01C; // uint16_t
constexpr size_t kOffItemDataGuid              = 0x020; // int64_t
constexpr size_t kOffItemHasStats              = 0x028; // uint8_t
constexpr size_t kOffItemStatsComp             = 0x02C;
constexpr size_t kItemEnchantmentCompSize      = 0x5C;
constexpr size_t kItemGemEnchantmentsSize      = 0x20;
constexpr size_t kItemWeaponCompSize           = 0x28;

// InventoryItem embeds ItemDescription. In 37072 its ItemStatsComponent
// grew by 64 bytes. All following nullable components moved together.
struct InventoryLayout {
    size_t statsSize;
    size_t inventoryValueOffset; // offset inside Nullable<InventoryItemComponent>
    size_t hasDurability = kOffItemStatsComp + statsSize;
    size_t durability = hasDurability + 4;
    size_t maxDurability = durability + 4;
    size_t hasEnchantment = maxDurability + 4;
    size_t enchantmentComp = hasEnchantment + 4;
    size_t potentialStoredPoints = enchantmentComp + 0x04;
    size_t potentialFusionLinks = enchantmentComp + 0x08;
    size_t potentialGemSlots = enchantmentComp + 0x09;
    size_t enchantments = enchantmentComp + 0x0C;
    size_t gemEnchantments = enchantmentComp + 0x30;
    size_t facet = enchantmentComp + 0x50;
    size_t enchantCount = enchantmentComp + 0x56;
    size_t gemCount = enchantmentComp + 0x57;
    size_t extraGemSlots = enchantmentComp + 0x58;
    size_t hasWeapon = enchantmentComp + kItemEnchantmentCompSize;
    size_t weaponComp = hasWeapon + 4;
    size_t weaponArmamentIdx = weaponComp + 0x20;
    size_t hasInventory = weaponComp + kItemWeaponCompSize;
    size_t inventoryOwner = hasInventory + inventoryValueOffset;
    size_t lastTransfer = inventoryOwner + 8;
    size_t stride = hasInventory + 0x18;
};
// Keep the legacy reader intact. On 37072 the nullable value starts at
// +8, as confirmed by ItemDescription.GetHashCode's owner/time reads.
constexpr InventoryLayout kItems36880{0xDC, 4}, kItems37072{0x11C, 8};
static_assert(kItems36880.stride == 0x1B8 && kItems37072.stride == 0x1F8);
static_assert(kItems37072.hasDurability == 0x148 && kItems37072.hasEnchantment == 0x154 &&
              kItems37072.hasWeapon == 0x1B4 && kItems37072.hasInventory == 0x1E0);
static_assert(kItems37072.inventoryOwner == 0x1E8 && kItems37072.lastTransfer + 8 == kItems37072.stride);

// IL2CPP array / SmallAssetRefStorage / ArmamentSystem
constexpr size_t kOffIl2CppArrLength           = 0x18;
constexpr size_t kOffIl2CppArrData             = 0x20;
constexpr size_t kOffAssetObjectGuid           = 0x18;
constexpr size_t kOffSmallRefGems              = 0x10;
constexpr size_t kOffSmallRefEnchantments      = 0x18;

// Phase 3: Nearby Shortcuts ECS & StaticInstanceData offsets (verified live on Build 36880)
constexpr size_t kOffStorageLinkedEntityData   = 0x48; // InstanceDataStorageSystem.m_storageLinkedEntityInstanceData
constexpr size_t kOffStorageEntityData         = 0xD8; // InstanceDataStorageSystem.m_storageEntityData
constexpr size_t kOffTransformLPosition        = 0x00; // 3 x int32_t (Q16.16 fixed-point meters)
constexpr size_t kOffTransformLQuatW           = 0x0C; // int32_t Q16.16 (0 in 2D mode; W in 3D mode)
constexpr size_t kOffTransformLQuatX           = 0x10; // int32_t Q16.16 (0 in 2D mode; X in 3D mode)
constexpr size_t kOffTransformLQuatY           = 0x14; // int32_t Q16.16 (yaw rad in 2D mode; Y in 3D mode)
constexpr size_t kOffTransformLQuatZ           = 0x18; // int32_t Q16.16 (0 in 2D mode; Z in 3D mode)
constexpr size_t kOffTransformFlags            = 0x1C; // uint32_t (bit 0 = Has3DRotation)
constexpr size_t kTransformCompSize            = 0x20; // verified live on Build 36823 (stride=32)
constexpr size_t kOffEntityCompData            = 0x18; // int32_t EntityDataId (1-based)
constexpr size_t kOffLinkedCompId              = 0x00; // int64_t (sign-extended int32_t InstanceGuid)
constexpr size_t kOffLinkedCompDataIndex       = 0x08; // int32_t (1-based)

// Unboxed inline *InstanceData offsets inside EntityInstanceData128Component (+0x00)
constexpr size_t kEntityInstData128Size        = 0x80;
constexpr size_t kOffLadderInstKickedDown      = 0x29; // uint8_t (0=Closed, 1=Open)
constexpr size_t kOffDoorInstIsOpen            = 0x28; // uint8_t (0=Closed, 1=Open)
constexpr size_t kOffLeverInstState            = 0x20; // int32_t (0=Pulled, 1=Pushed)
constexpr size_t kOffLeverInstHasCompleted     = 0x24; // uint8_t
constexpr size_t kOffLeverInstIsDisabled       = 0x25; // uint8_t
constexpr size_t kOffPushCogInstTargetAngle    = 0x40; // NullableFP { int64_t hasValue; int64_t fpDeg; }
constexpr size_t kOffPushCogInstAngle          = 0x50; // FP (int64_t) degrees
constexpr size_t kOffPushCogInstLocked         = 0x6A; // uint8_t

// Managed *StaticInstanceData object field offsets (includes 0x10 Il2CppObject header)
constexpr size_t kOffLadderStaticType          = 0x68; // int32_t (0=Normal, 1=KickDown, 2=NotAccessible)
constexpr size_t kOffDoorStaticRequiredKey     = 0xC0; // int64_t AssetGuid
constexpr size_t kOffDoorStaticOpenMode        = 0x128; // int32_t (0=Normal, 1=Trigger, 2=Kick/Drawbridge)
constexpr size_t kOffDoorStaticInteractSide    = 0x130; // int32_t (0=Both, 1=FrontOnly, 2=BackOnly)
constexpr size_t kOffLeverStaticInitialState   = 0x60; // int32_t (0=Pulled, 1=Pushed)
constexpr size_t kOffLeverStaticSingleUse      = 0x64; // uint8_t
constexpr size_t kOffLeverStaticDisableInter   = 0x65; // uint8_t
constexpr size_t kOffLeverStaticLinkedGuids    = 0x68; // Int32[] LinkedEntitiesInstanceGuids
constexpr size_t kOffMovingPlatformState       = 0x1C; // A, B, A->B, B->A
constexpr size_t kOffPushCogStaticStartRot     = 0x70; // FP rotations (* 360 = deg)
constexpr size_t kOffPushCogStaticConstrained  = 0x90; // uint8_t
constexpr size_t kOffPushCogStaticMinRot       = 0x98; // FP rotations
constexpr size_t kOffPushCogStaticMaxRot       = 0xA0; // FP rotations

constexpr int64_t kAssetGuidRopeData           = 2624078171217019104LL;
constexpr int64_t kAssetGuidBridgeData         = 1438473810674099959LL;
constexpr int64_t kAssetGuidTrapDoorData       = 4244125983229661696LL;

enum class ShortcutStaticKind : uint8_t {
    Other = 0,
    Ladder = 1,
    Door = 2,
    Lever = 3,
    PushCog = 4,
    MovingPlatform = 5,
    Puzzle = 6,
};

// These are copied into local values before use. Keep natural alignment
// so map lookups can bind references to their 16-bit small-reference keys.
struct RawEnchantment {
    int16_t exaltStacks;
    int16_t level;
    uint16_t smallRefId;
};
static_assert(sizeof(RawEnchantment) == 6, "RawEnchantment must be 6 bytes");

struct RawGemEnchantment {
    RawEnchantment ench;
    uint16_t gemSmallRefId;
};
static_assert(sizeof(RawGemEnchantment) == 8, "RawGemEnchantment must be 8 bytes");

struct RawRuneSlot {
    uint16_t runeSmallRefId;
    uint8_t flags;
    uint8_t pad;
};
static_assert(sizeof(RawRuneSlot) == 4, "RawRuneSlot must be 4 bytes");
static_assert(alignof(RawEnchantment) >= alignof(uint16_t) && offsetof(RawEnchantment, smallRefId) == 4);
static_assert(alignof(RawGemEnchantment) >= alignof(uint16_t) && offsetof(RawGemEnchantment, gemSmallRefId) == 6);
static_assert(alignof(RawRuneSlot) >= alignof(uint16_t) && offsetof(RawRuneSlot, flags) == 2);

struct ArmamentDictEntry {
    int32_t hashCode;
    int32_t next;
    int64_t weaponGuid;
    int32_t armamentIdx;
    int32_t pad;
};
static_assert(sizeof(ArmamentDictEntry) == 0x18, "ArmamentDictEntry must be 0x18 bytes");

struct QListHeader {
    int32_t count;
    int32_t capacity;
    int32_t elementSize;
    uint32_t itemsPtr;
};
static_assert(sizeof(QListHeader) == 16, "QListHeader must be 16 bytes");

struct InventoryRef {
    uint32_t index;
    uint32_t version;
};
static_assert(sizeof(InventoryRef) == 8, "InventoryRef must be 8 bytes");

struct EntityRef {
    int32_t index = 0;
    int32_t version = 0;

    bool IsActive() const noexcept {
        return index >= 0 && (static_cast<uint32_t>(version) & kEntityActiveBit) != 0;
    }
    bool operator==(const EntityRef& other) const noexcept {
        return index == other.index && version == other.version;
    }
    bool operator!=(const EntityRef& other) const noexcept {
        return !(*this == other);
    }
};
static_assert(sizeof(EntityRef) == 8, "EntityRef must be 8 bytes");

struct ComponentLoc {
    uintptr_t addr = 0;
    uintptr_t denseBlockChangedPtr = 0;
    int32_t denseBlockIdx = -1;
    uint8_t trackChanges = 0;
    uintptr_t ownerSlot = 0;
    EntityRef owner{};

    bool Valid() const noexcept { return ProcessMemory::IsValidUserAddress(addr); }

    // Hero fields and solo-only scene actions must retain their original
    // entity. The simulation may recycle a dense slot after lookup.
    bool StillOwned(const ProcessMemory& proc) const {
        EntityRef actual{};
        return Valid() && owner.IsActive() && ProcessMemory::IsValidUserAddress(ownerSlot) &&
               proc.Read(ownerSlot, actual) && actual == owner;
    }
};

#pragma pack(push, 1)
struct SparseSetRaw {
    int32_t componentId;          // +0x00
    int32_t componentStride;      // +0x04
    int32_t componentFlags;       // +0x08
    int32_t denseBlockCapacity;   // +0x0C
    int32_t denseBlockSize;       // +0x10
    int32_t denseBlockOffset;     // +0x14
    uint64_t lookupPtr;           // +0x18
    uint8_t pad20[0x18];          // +0x20..0x37
    uint64_t denseBlockArray;     // +0x38
    int32_t denseBlockArrayCount; // +0x40
    uint32_t pad44;               // +0x44
    uint64_t denseBlockChanged;   // +0x48
    int32_t count;                // +0x50
    uint8_t pad54[0x09];          // +0x54..0x5C
    uint8_t trackChanges;         // +0x5D
    uint8_t pad5E[0x02];          // +0x5E..0x5F
};
#pragma pack(pop)
static_assert(sizeof(SparseSetRaw) == kSparseSetStride, "SparseSetRaw must be 0x60 bytes");

// Per-frame ECS header + validated Hero mask cache (read ONCE per frame per tick,
// cutting component lookup syscalls from 12 RPMs down to 4 RPMs).
struct FrameEcsCache {
    uintptr_t frame = 0;
    int32_t capacity = 0;
    uintptr_t pInfo = 0;
    uintptr_t pMasks = 0;
    uint32_t maskShift = 0;
    uintptr_t pSparseSets = 0;
    int32_t ssLen = 0;

    EntityRef hero{};
    std::array<EntityRef, 32> controlledHeroes{};
    uint64_t heroMaskWords[8]{};
    size_t heroMaskWordCount = 0;
    bool valid = false;
    bool heroValid = false;
};

struct ComponentIds {
    int32_t aiTargetable = -1;
    int32_t attribute = -1;
    int32_t classComp = -1;
    int32_t equipment = -1;
    int32_t focus = -1;
    int32_t health = -1;
    int32_t hero = -1;
    int32_t heroInventory = -1;
    int32_t inventory = -1;
    int32_t level = -1;
    int32_t playerController = -1;
    int32_t specialState = -1;
    int32_t stamina = -1;
    int32_t stats = -1;

    // Optional Phase 3 shortcut radar components (never gate AllCoreValid())
    int32_t transformComp = -1;
    int32_t entityComp = -1;
    int32_t linkedEntity = -1;
    int32_t entityInstData128 = -1;
    int32_t interactable = -1;
    int32_t movingPlatformComp = -1;

    // Optional Wave 2 telemetry / QoL components (never gate AllCoreValid())
    int32_t poise = -1;
    int32_t activityAttachments = -1;
    int32_t cerimWhisperInstanceData = -1;
    int32_t lootContainer = -1;
    int32_t respawnableEntity = -1;
    int32_t modifier = -1; // Quantum.ModifierComponent (#24 live 81-cap telemetry)

    void Reset() noexcept {
        *this = {};
    }

    bool AllCoreValid() const noexcept {
        return aiTargetable > 0 && classComp > 0 && focus > 0 && health > 0 &&
               hero > 0 && level > 0 && playerController > 0 &&
               specialState > 0 && stamina > 0 && stats > 0;
    }

    bool InventoryValid() const noexcept {
        return inventory > 0 && heroInventory > 0 && equipment > 0;
    }

    bool ShortcutsValid() const noexcept {
        return transformComp > 0 && linkedEntity > 0 && entityInstData128 > 0;
    }
};

enum class WorldAccess { Unavailable, Local, Multiplayer, Unverified, Coop };

constexpr bool CanEditHero(WorldAccess access) noexcept {
    return access == WorldAccess::Local || access == WorldAccess::Coop;
}

// Frame pointers may rotate within a session. Entity indices alone can be recycled
// across characters, realms and reconnects.
struct WorldIdentity {
    uintptr_t session = 0;
    uintptr_t quantum = 0;
    uintptr_t transport = 0;
    int32_t realmType = -1;
    uintptr_t game = 0;
    int32_t handleId = 0;
    int32_t playerRef = 0;
    EntityRef hero{};
    int32_t characterRef = 0;
    bool operator==(const WorldIdentity&) const = default;
};

struct ActiveWorldContext : WorldIdentity {
    WorldAccess access = WorldAccess::Unavailable;
    const wchar_t* unverifiedReason = nullptr;
    int32_t playerCount = 0;
    bool rosterPending = false;
    uintptr_t verifiedFrame = 0;
    uintptr_t predictedFrame = 0;
    FrameEcsCache verEcs{};
    FrameEcsCache predEcs{};
    ComponentLoc verHealthLoc{};
    ComponentLoc predHealthLoc{};

    // An inventory owner may also be a container. Only reject a positively
    // identified other player's hero, in either local frame.
    bool IsPeerHero(EntityRef owner) const {
        if (!owner.IsActive() || owner == hero) return false;
        for (const auto* frame : {&verEcs, &predEcs}) {
            const auto& refs = frame->controlledHeroes;
            if (std::find(refs.begin(), refs.end(), owner) != refs.end()) return true;
        }
        return false;
    }
};

struct ResolvedInventory {
    uintptr_t invPtr = 0;
    uintptr_t itemsPtr = 0;
    int32_t count = 0;
    int32_t capacity = 0;
    uint32_t versionDirty = 0;
    uint32_t inventoryIndex = 0;
    uint32_t inventoryVersion = 0;
    bool operator==(const ResolvedInventory&) const = default;

    bool Valid() const noexcept {
        return ProcessMemory::IsValidUserAddress(invPtr) &&
               ProcessMemory::IsValidUserAddress(itemsPtr) &&
               count >= 0 && count <= 2048 && capacity >= count;
    }
};

struct RuntimeItemTables {
    uintptr_t cachedGame = 0;
    uintptr_t cachedArmamentSys = 0;
    bool ready = false;
    std::unordered_map<uint16_t, int64_t> enchIdToGuid;
    std::unordered_map<int64_t, uint16_t> enchGuidToId;
    std::unordered_map<uint16_t, int32_t> enchIdToRawType;
    std::unordered_map<int64_t, int32_t> enchGuidToRawType;
    std::unordered_map<uint16_t, int64_t> gemIdToGuid;
    std::unordered_map<int64_t, uint16_t> gemGuidToId;
    std::unordered_map<uint16_t, int64_t> heroRuneIdToGuid;
    std::unordered_map<int64_t, uint16_t> heroRuneGuidToId;
    std::unordered_map<int64_t, int32_t> weaponGuidToArmamentIdx;

    void Reset() {
        cachedGame = 0;
        cachedArmamentSys = 0;
        ready = false;
        enchIdToGuid.clear();
        enchGuidToId.clear();
        enchIdToRawType.clear();
        enchGuidToRawType.clear();
        gemIdToGuid.clear();
        gemGuidToId.clear();
        heroRuneIdToGuid.clear();
        heroRuneGuidToId.clear();
        weaponGuidToArmamentIdx.clear();
    }
};

int32_t LookupComponentId(
    const std::unordered_map<std::string, int32_t>& map,
    const char* shortName) {
    if (auto it = map.find(shortName); it != map.end()) {
        return it->second;
    }
    const std::string qualified = std::string("Quantum.") + shortName;
    if (auto it = map.find(qualified); it != map.end()) {
        return it->second;
    }
    const std::string suffix = std::string(".") + shortName;
    for (const auto& [key, id] : map) {
        if (key.size() > suffix.size() &&
            key.compare(key.size() - suffix.size(), suffix.size(), suffix) == 0) {
            return id;
        }
    }
    return -1;
}

bool InitFrameEcsHeader(const ProcessMemory& proc, uintptr_t frame, FrameEcsCache& out) {
    out = {};
    out.frame = frame;
    if (!ProcessMemory::IsValidUserAddress(frame)) {
        return false;
    }
    uint8_t hdr[kFrameEcsHeaderSize]{};
    if (!proc.ReadBytes(frame + kOffFrameCapacity, hdr, sizeof(hdr))) {
        return false;
    }
    std::memcpy(&out.capacity, hdr + (kOffFrameCapacity - kOffFrameCapacity), sizeof(out.capacity));
    std::memcpy(&out.pInfo, hdr + (kOffFrameInfo - kOffFrameCapacity), sizeof(out.pInfo));
    std::memcpy(&out.pMasks, hdr + (kOffFrameComponentMasks - kOffFrameCapacity), sizeof(out.pMasks));
    std::memcpy(&out.maskShift, hdr + (kOffFrameComponentMaskShift - kOffFrameCapacity), sizeof(out.maskShift));
    std::memcpy(&out.pSparseSets, hdr + (kOffFrameSparseSets - kOffFrameCapacity), sizeof(out.pSparseSets));
    std::memcpy(&out.ssLen, hdr + (kOffFrameSparseSetsLength - kOffFrameCapacity), sizeof(out.ssLen));

    if (out.capacity <= 0 || out.capacity > 1048576 ||
        !ProcessMemory::IsValidUserAddress(out.pInfo) ||
        !ProcessMemory::IsValidUserAddress(out.pMasks) ||
        out.maskShift > 16 ||
        !ProcessMemory::IsValidUserAddress(out.pSparseSets) ||
        out.ssLen <= 0 || out.ssLen > 4096) {
        return false;
    }
    out.valid = true;
    return true;
}

bool BindHeroToFrameCache(const ProcessMemory& proc, FrameEcsCache& cache, EntityRef hero) {
    cache.heroValid = false;
    cache.hero = {};
    cache.heroMaskWordCount = 0;
    if (!cache.valid || !hero.IsActive() || hero.index < 0 || hero.index >= cache.capacity) {
        return false;
    }
    EntityRef live{};
    if (!proc.Read<EntityRef>(cache.pInfo + static_cast<size_t>(hero.index) * kEntityInfoStride, live) ||
        live.version != hero.version) {
        return false;
    }
    const size_t wordsPerEnt = static_cast<size_t>(1ULL << cache.maskShift);
    const size_t toRead = std::min<size_t>(wordsPerEnt, std::size(cache.heroMaskWords));
    const uintptr_t maskBase = cache.pMasks + (static_cast<size_t>(hero.index) << cache.maskShift) * sizeof(uint64_t);
    if (!proc.ReadBytes(maskBase, cache.heroMaskWords, toRead * sizeof(uint64_t))) {
        return false;
    }
    cache.hero = hero;
    cache.heroMaskWordCount = toRead;
    cache.heroValid = true;
    return true;
}

ComponentLoc GetHeroComponentLoc(
    const ProcessMemory& proc,
    const FrameEcsCache& cache,
    int32_t compId,
    int32_t minExpectedStride = 4) {
    if (!cache.heroValid || compId <= 0 || compId >= cache.ssLen) {
        return {};
    }

    const size_t maskWordIdx = static_cast<size_t>(compId >> 6);
    if (maskWordIdx >= (size_t{1} << cache.maskShift)) {
        return {};
    }
    uint64_t maskWord = 0;
    if (maskWordIdx < cache.heroMaskWordCount) {
        maskWord = cache.heroMaskWords[maskWordIdx];
    } else {
        const size_t wordOffset =
            (static_cast<size_t>(cache.hero.index) << cache.maskShift) + maskWordIdx;
        if (!proc.Read<uint64_t>(cache.pMasks + wordOffset * sizeof(uint64_t), maskWord)) {
            return {};
        }
    }
    if ((maskWord & (1ULL << (compId & 63))) == 0) {
        return {};
    }

    SparseSetRaw ss{};
    if (!proc.Read<SparseSetRaw>(cache.pSparseSets + static_cast<size_t>(compId) * kSparseSetStride, ss)) {
        return {};
    }
    // A hero component cannot be a singleton. Bound both the EntityRef
    // header and the payload with widened arithmetic before following lookup.
    if (ss.componentId != compId || (ss.componentFlags & 1) ||
        ss.componentStride < minExpectedStride || ss.count <= 0 ||
        ss.denseBlockCapacity <= 0 ||
        ss.denseBlockOffset < int64_t(ss.denseBlockCapacity) * int64_t(sizeof(EntityRef)) ||
        ss.denseBlockSize < int64_t(ss.denseBlockOffset) + int64_t(ss.denseBlockCapacity) * ss.componentStride ||
        ss.denseBlockArrayCount <= 0 ||
        !ProcessMemory::IsValidUserAddress(static_cast<uintptr_t>(ss.lookupPtr)) ||
        !ProcessMemory::IsValidUserAddress(static_cast<uintptr_t>(ss.denseBlockArray))) {
        return {};
    }

    uint16_t denseIdx = 0xFFFF;
    if (!proc.Read<uint16_t>(
            static_cast<uintptr_t>(ss.lookupPtr) + static_cast<size_t>(cache.hero.index) * sizeof(uint16_t),
            denseIdx) ||
        denseIdx == 0xFFFF || denseIdx >= ss.count) {
        return {};
    }

    const int32_t blockIdx = static_cast<int32_t>(denseIdx) / ss.denseBlockCapacity;
    const int32_t slot = static_cast<int32_t>(denseIdx) % ss.denseBlockCapacity;
    if (blockIdx < 0 || blockIdx >= ss.denseBlockArrayCount) {
        return {};
    }

    uintptr_t blockPtr = 0;
    if (!proc.ReadPointer(
            static_cast<uintptr_t>(ss.denseBlockArray) + static_cast<size_t>(blockIdx) * sizeof(uintptr_t),
            blockPtr) ||
        !ProcessMemory::IsValidUserAddress(blockPtr)) {
        return {};
    }

    EntityRef blockEnt{};
    if (!proc.Read<EntityRef>(blockPtr + static_cast<size_t>(slot) * sizeof(EntityRef), blockEnt) ||
        blockEnt != cache.hero) {
        return {};
    }

    const uintptr_t compAddr =
        blockPtr + static_cast<size_t>(ss.denseBlockOffset) +
        static_cast<size_t>(slot) * static_cast<size_t>(ss.componentStride);
    if (!ProcessMemory::IsValidUserAddress(compAddr)) {
        return {};
    }

    ComponentLoc loc{};
    loc.addr = compAddr;
    loc.ownerSlot = blockPtr + static_cast<size_t>(slot) * sizeof(EntityRef);
    loc.owner = cache.hero;
    loc.denseBlockChangedPtr = static_cast<uintptr_t>(ss.denseBlockChanged);
    loc.denseBlockIdx = blockIdx;
    loc.trackChanges = ss.trackChanges;
    return loc;
}

// Generic single-entity ECS component lookup (validates EntityRef + component bitmask + SparseSet).
ComponentLoc GetEntityComponentLoc(
    const ProcessMemory& proc,
    const FrameEcsCache& cache,
    EntityRef ent,
    int32_t compId,
    int32_t minExpectedStride = 4) {
    if (!cache.valid || !ent.IsActive() || ent.index < 0 || ent.index >= cache.capacity ||
        compId <= 0 || compId >= cache.ssLen) {
        return {};
    }

    EntityRef live{};
    if (!proc.Read<EntityRef>(cache.pInfo + static_cast<size_t>(ent.index) * kEntityInfoStride, live) ||
        live.version != ent.version) {
        return {};
    }

    const size_t wordOffset =
        (static_cast<size_t>(ent.index) << cache.maskShift) + static_cast<size_t>(compId >> 6);
    uint64_t maskWord = 0;
    if (!proc.Read<uint64_t>(cache.pMasks + wordOffset * sizeof(uint64_t), maskWord) ||
        (maskWord & (1ULL << (compId & 63))) == 0) {
        return {};
    }

    SparseSetRaw ss{};
    if (!proc.Read<SparseSetRaw>(cache.pSparseSets + static_cast<size_t>(compId) * kSparseSetStride, ss)) {
        return {};
    }
    if (ss.componentId != compId ||
        ss.componentStride < minExpectedStride ||
        ss.denseBlockCapacity <= 0 ||
        ss.denseBlockOffset < 0 ||
        ss.denseBlockArrayCount <= 0 ||
        !ProcessMemory::IsValidUserAddress(static_cast<uintptr_t>(ss.lookupPtr)) ||
        !ProcessMemory::IsValidUserAddress(static_cast<uintptr_t>(ss.denseBlockArray))) {
        return {};
    }

    const int32_t lookupIdx = (ss.componentFlags & 1) ? 0 : ent.index;
    uint16_t denseIdx = 0xFFFF;
    if (!proc.Read<uint16_t>(
            static_cast<uintptr_t>(ss.lookupPtr) + static_cast<size_t>(lookupIdx) * sizeof(uint16_t),
            denseIdx) ||
        denseIdx == 0xFFFF) {
        return {};
    }

    const int32_t blockIdx = static_cast<int32_t>(denseIdx) / ss.denseBlockCapacity;
    const int32_t slot = static_cast<int32_t>(denseIdx) % ss.denseBlockCapacity;
    if (blockIdx < 0 || blockIdx >= ss.denseBlockArrayCount) {
        return {};
    }

    uintptr_t blockPtr = 0;
    if (!proc.ReadPointer(
            static_cast<uintptr_t>(ss.denseBlockArray) + static_cast<size_t>(blockIdx) * sizeof(uintptr_t),
            blockPtr) ||
        !ProcessMemory::IsValidUserAddress(blockPtr)) {
        return {};
    }

    if ((ss.componentFlags & 1) == 0) {
        EntityRef blockEnt{};
        if (!proc.Read<EntityRef>(blockPtr + static_cast<size_t>(slot) * sizeof(EntityRef), blockEnt) ||
            blockEnt != ent) {
            return {};
        }
    }

    const uintptr_t compAddr =
        blockPtr + static_cast<size_t>(ss.denseBlockOffset) +
        static_cast<size_t>(slot) * static_cast<size_t>(ss.componentStride);
    if (!ProcessMemory::IsValidUserAddress(compAddr)) {
        return {};
    }

    ComponentLoc loc{};
    loc.addr = compAddr;
    if ((ss.componentFlags & 1) == 0 && denseIdx < ss.count) {
        loc.ownerSlot = blockPtr + static_cast<size_t>(slot) * sizeof(EntityRef);
        loc.owner = ent;
    }
    loc.denseBlockChangedPtr = static_cast<uintptr_t>(ss.denseBlockChanged);
    loc.denseBlockIdx = blockIdx;
    loc.trackChanges = ss.trackChanges;
    return loc;
}

// Cached bulk SparseSet reader: loads lookup table & block pointers in 3 RPMs so
// batch scanning hundreds of entities costs ~1 RPM per touched dense block instead of 2 RPMs per entity.
struct SparseSetReader {
    SparseSetRaw ss{};
    std::vector<uint16_t> lookup;
    std::vector<uintptr_t> blockPtrs;
    bool valid = false;
    bool useBlockCache = false;

    struct CachedBlock {
        bool attempted = false;
        bool ok = false;
        int32_t slots = 0;
        size_t compOffset = 0;
        std::vector<uint8_t> raw;
    };
    mutable std::vector<CachedBlock> blockCache;

    void InvalidateBlocks() const {
        for (auto& b : blockCache) {
            b.attempted = false;
            b.ok = false;
        }
    }

    bool Load(const ProcessMemory& proc, const FrameEcsCache& cache, int32_t compId, int32_t minExpectedStride,
              bool enableBlockCache = false) {
        valid = false;
        useBlockCache = enableBlockCache;
        lookup.clear();
        blockPtrs.clear();
        if (!cache.valid || compId <= 0 || compId >= cache.ssLen || cache.capacity <= 0 || cache.capacity > 262144) {
            return false;
        }
        if (!proc.Read<SparseSetRaw>(cache.pSparseSets + static_cast<size_t>(compId) * kSparseSetStride, ss)) {
            return false;
        }
        if (ss.componentId != compId ||
            ss.componentStride < minExpectedStride ||
            ss.denseBlockCapacity <= 0 ||
            ss.denseBlockOffset < 0 ||
            ss.denseBlockArrayCount <= 0 ||
            ss.denseBlockArrayCount > 8192 ||
            !ProcessMemory::IsValidUserAddress(static_cast<uintptr_t>(ss.lookupPtr)) ||
            !ProcessMemory::IsValidUserAddress(static_cast<uintptr_t>(ss.denseBlockArray))) {
            return false;
        }
        lookup.resize(static_cast<size_t>(cache.capacity));
        if (!proc.ReadBytes(
                static_cast<uintptr_t>(ss.lookupPtr),
                lookup.data(),
                lookup.size() * sizeof(uint16_t))) {
            return false;
        }
        blockPtrs.resize(static_cast<size_t>(ss.denseBlockArrayCount));
        if (!proc.ReadBytes(
                static_cast<uintptr_t>(ss.denseBlockArray),
                blockPtrs.data(),
                blockPtrs.size() * sizeof(uintptr_t))) {
            return false;
        }
        if (useBlockCache) {
            blockCache.resize(blockPtrs.size());
            InvalidateBlocks();
        }
        valid = true;
        return true;
    }

    const CachedBlock* EnsureBlock(const ProcessMemory& proc, int32_t blockIdx) const {
        if (blockIdx < 0 || static_cast<size_t>(blockIdx) >= blockPtrs.size()) {
            return nullptr;
        }
        if (blockCache.size() < blockPtrs.size()) {
            blockCache.resize(blockPtrs.size());
        }
        auto& cb = blockCache[static_cast<size_t>(blockIdx)];
        if (cb.attempted) {
            return cb.ok ? &cb : nullptr;
        }
        cb.attempted = true;
        cb.ok = false;

        const uintptr_t blockPtr = blockPtrs[static_cast<size_t>(blockIdx)];
        if (!ProcessMemory::IsValidUserAddress(blockPtr)) {
            return nullptr;
        }
        const int32_t blockStart = blockIdx * ss.denseBlockCapacity;
        if (blockStart < 0 || blockStart >= ss.count) {
            return nullptr;
        }
        const int32_t slots = std::min<int32_t>(ss.denseBlockCapacity, ss.count - blockStart);
        if (slots <= 0) {
            return nullptr;
        }
        const size_t entsBytes = static_cast<size_t>(slots) * sizeof(EntityRef);
        const size_t compsBytes = static_cast<size_t>(slots) * static_cast<size_t>(ss.componentStride);
        const size_t off = static_cast<size_t>(ss.denseBlockOffset);
        if (off >= entsBytes && off <= entsBytes + 4096 && off + compsBytes <= 262144) {
            cb.raw.resize(off + compsBytes);
            if (!proc.ReadBytes(blockPtr, cb.raw.data(), cb.raw.size())) {
                return nullptr;
            }
            cb.compOffset = off;
        } else {
            cb.raw.resize(entsBytes + compsBytes);
            if (!proc.ReadBytes(blockPtr, cb.raw.data(), entsBytes) ||
                !proc.ReadBytes(blockPtr + off, cb.raw.data() + entsBytes, compsBytes)) {
                return nullptr;
            }
            cb.compOffset = entsBytes;
        }
        cb.slots = slots;
        cb.ok = true;
        return &cb;
    }

    bool ReadCompBytes(const ProcessMemory& proc, EntityRef ent, size_t fieldOffset, void* out, size_t size) const {
        if (!valid || !ent.IsActive() || ent.index < 0 ||
            static_cast<size_t>(ent.index) >= lookup.size() ||
            fieldOffset + size > static_cast<size_t>(ss.componentStride)) {
            return false;
        }
        if (!useBlockCache) {
            const uintptr_t addr = ResolveCompAddr(proc, ent);
            return addr != 0 && proc.ReadBytes(addr + fieldOffset, out, size);
        }
        const uint16_t denseIdx = (ss.componentFlags & 1) ? lookup[0] : lookup[static_cast<size_t>(ent.index)];
        if (denseIdx == 0xFFFF || denseIdx >= ss.count) {
            return false;
        }
        const int32_t blockIdx = static_cast<int32_t>(denseIdx) / ss.denseBlockCapacity;
        const int32_t slot = static_cast<int32_t>(denseIdx) % ss.denseBlockCapacity;
        const CachedBlock* cb = EnsureBlock(proc, blockIdx);
        if (!cb || slot < 0 || slot >= cb->slots) {
            return false;
        }
        if ((ss.componentFlags & 1) == 0) {
            EntityRef blockEnt{};
            std::memcpy(&blockEnt, cb->raw.data() + static_cast<size_t>(slot) * sizeof(EntityRef), sizeof(EntityRef));
            if (blockEnt != ent) {
                return false;
            }
        }
        std::memcpy(
            out,
            cb->raw.data() + cb->compOffset +
                static_cast<size_t>(slot) * static_cast<size_t>(ss.componentStride) + fieldOffset,
            size);
        return true;
    }

    template <typename T>
    bool ReadComp(const ProcessMemory& proc, EntityRef ent, size_t fieldOffset, T& out) const {
        static_assert(std::is_trivially_copyable_v<T>, "T must be trivially copyable");
        return ReadCompBytes(proc, ent, fieldOffset, &out, sizeof(T));
    }

    uintptr_t ResolveCompAddr(const ProcessMemory& proc, EntityRef ent) const {
        if (!valid || !ent.IsActive() || ent.index < 0 ||
            static_cast<size_t>(ent.index) >= lookup.size()) {
            return 0;
        }
        const uint16_t denseIdx = (ss.componentFlags & 1) ? lookup[0] : lookup[static_cast<size_t>(ent.index)];
        if (denseIdx == 0xFFFF || denseIdx >= ss.count) {
            return 0;
        }
        const int32_t blockIdx = static_cast<int32_t>(denseIdx) / ss.denseBlockCapacity;
        const int32_t slot = static_cast<int32_t>(denseIdx) % ss.denseBlockCapacity;
        if (blockIdx < 0 || static_cast<size_t>(blockIdx) >= blockPtrs.size()) {
            return 0;
        }
        const uintptr_t blockPtr = blockPtrs[static_cast<size_t>(blockIdx)];
        if (!ProcessMemory::IsValidUserAddress(blockPtr)) {
            return 0;
        }
        if ((ss.componentFlags & 1) == 0) {
            EntityRef blockEnt{};
            if (!proc.Read<EntityRef>(blockPtr + static_cast<size_t>(slot) * sizeof(EntityRef), blockEnt) ||
                blockEnt != ent) {
                return 0;
            }
        }
        const uintptr_t compAddr =
            blockPtr + static_cast<size_t>(ss.denseBlockOffset) +
            static_cast<size_t>(slot) * static_cast<size_t>(ss.componentStride);
        return ProcessMemory::IsValidUserAddress(compAddr) ? compAddr : 0;
    }
};

void MarkComponentDirty(const ProcessMemory& proc, const ComponentLoc& loc) {
    if (loc.trackChanges == 0 ||
        !ProcessMemory::IsValidUserAddress(loc.denseBlockChangedPtr) ||
        loc.denseBlockIdx < 0) {
        return;
    }
    const uintptr_t wordAddr =
        loc.denseBlockChangedPtr + static_cast<size_t>(loc.denseBlockIdx >> 6) * sizeof(uint64_t);
    uint64_t word = 0;
    if (!proc.Read<uint64_t>(wordAddr, word)) {
        return;
    }
    const uint64_t bit = 1ULL << (loc.denseBlockIdx & 63);
    if ((word & bit) == 0) {
        proc.Write<uint64_t>(wordAddr, word | bit);
    }
}

template <typename T>
bool WriteComponentField(
    const ProcessMemory& proc,
    const ComponentLoc& loc,
    size_t fieldOffset,
    const T& value) {
    if (!loc.StillOwned(proc)) return false;
    if (!proc.Write<T>(loc.addr + fieldOffset, value)) {
        return false;
    }
    MarkComponentDirty(proc, loc);
    return true;
}

uintptr_t ResolveBlockHeapPtr(const ProcessMemory& proc, uintptr_t frame, uint32_t qptr) {
    if (!ProcessMemory::IsValidUserAddress(frame) || qptr == 0) {
        return 0;
    }
    uintptr_t frameHeap = 0;
    uintptr_t heap = 0;
    uintptr_t blocksList = 0;
    uint32_t blockSize = 0;
    uint32_t blockShift = 0;
    if (!proc.ReadPointer(frame + kOffFrameHeap, frameHeap) ||
        !proc.ReadPointer(frameHeap + 0x10, heap) ||
        !proc.ReadPointer(heap + 0x10, blocksList) ||
        !proc.Read<uint32_t>(heap + 0x38, blockSize) ||
        !proc.Read<uint32_t>(heap + 0x44, blockShift)) {
        return 0;
    }
    if (blockSize < 0x1000 || (blockSize & (blockSize - 1)) != 0 || blockShift > 30 ||
        !ProcessMemory::IsValidUserAddress(blocksList)) {
        return 0;
    }

    uintptr_t listData = 0;
    int32_t listCount = 0;
    int32_t listStride = 0;
    if (!proc.ReadPointer(blocksList + 0x00, listData) ||
        !proc.Read<int32_t>(blocksList + 0x08, listCount) ||
        !proc.Read<int32_t>(blocksList + 0x0C, listStride)) {
        return 0;
    }
    if (!ProcessMemory::IsValidUserAddress(listData) ||
        listCount <= 0 || listCount > 4096 ||
        listStride < 8 || listStride > 64) {
        return 0;
    }

    const uint32_t blockIdx = qptr >> blockShift;
    const uint32_t offInBlock = qptr & (blockSize - 1);
    if (blockIdx >= static_cast<uint32_t>(listCount)) {
        return 0;
    }

    uintptr_t blockBase = 0;
    if (!proc.ReadPointer(listData + static_cast<size_t>(blockIdx) * static_cast<size_t>(listStride), blockBase) ||
        !ProcessMemory::IsValidUserAddress(blockBase)) {
        return 0;
    }
    return blockBase + offInBlock;
}

// P0-5: Leave 1-slot capacity headroom & skip duplicate ItemRef on rapid edits
bool PushItemPendingStatsUpdate(const ProcessMemory& proc, uintptr_t frame, ItemRefHandle itemRef) {
    if (!ProcessMemory::IsValidUserAddress(frame) || !itemRef.Valid()) {
        return false;
    }
    uintptr_t globals = 0;
    uint32_t qlistPtr = 0;
    if (!proc.ReadPointer(frame + kOffFrameGlobals, globals) ||
        !proc.Read<uint32_t>(globals + kOffGlobalsItemsPendingStats, qlistPtr) ||
        qlistPtr == 0) {
        return false;
    }
    const uintptr_t hdrAddr = ResolveBlockHeapPtr(proc, frame, qlistPtr);
    if (!ProcessMemory::IsValidUserAddress(hdrAddr)) {
        return false;
    }
    QListHeader hdr{};
    if (!proc.Read<QListHeader>(hdrAddr, hdr)) {
        return false;
    }
    if (hdr.elementSize != 8 || hdr.count < 0 || hdr.capacity <= 1 ||
        hdr.capacity > 4096 || hdr.count >= hdr.capacity - 1 || hdr.itemsPtr == 0) {
        return false;
    }
    const uintptr_t itemsAddr = ResolveBlockHeapPtr(proc, frame, hdr.itemsPtr);
    if (!ProcessMemory::IsValidUserAddress(itemsAddr)) {
        return false;
    }
    if (hdr.count > 0) {
        const size_t existingCount = static_cast<size_t>(hdr.count);
        std::vector<ItemRefHandle> existing(existingCount);
        if (proc.ReadBytes(itemsAddr, existing.data(), existing.size() * sizeof(ItemRefHandle))) {
            for (const auto& e : existing) {
                if (e == itemRef) {
                    return true; // Already queued on this frame
                }
            }
        }
    }
    if (!proc.Write<ItemRefHandle>(itemsAddr + static_cast<size_t>(hdr.count) * sizeof(ItemRefHandle), itemRef)) {
        return false;
    }
    return proc.Write<int32_t>(hdrAddr, hdr.count + 1);
}

struct InventoryTableView {
    uintptr_t entriesArr = 0;
    uint64_t arrLen = 0;
    bool valid = false;

    bool Load(const ProcessMemory& proc, uintptr_t frame) {
        valid = false;
        entriesArr = 0;
        arrLen = 0;
        uintptr_t sharedPred = 0;
        uintptr_t invList = 0;
        if (!proc.ReadPointer(frame + kOffFrameSharedPredictedData, sharedPred) ||
            !proc.ReadPointer(sharedPred + 0x18, invList) ||
            !proc.ReadPointer(invList + 0x10, entriesArr) ||
            !proc.Read<uint64_t>(entriesArr + kOffIl2CppArrLength, arrLen) ||
            arrLen == 0 || arrLen > 65536) {
            return false;
        }
        valid = true;
        return true;
    }
};

bool ResolveInventoryByRef(
    const ProcessMemory& proc,
    const InventoryTableView& table,
    InventoryRef invRef,
    ResolvedInventory& out) {
    out = {};
    if (!table.valid || invRef.index >= table.arrLen) {
        return false;
    }

    const uintptr_t entryPtr = table.entriesArr + kOffIl2CppArrData + static_cast<size_t>(invRef.index) * 0x20;
    uint64_t hdr = 0;
    if (!proc.Read<uint64_t>(entryPtr, hdr) || hdr != static_cast<uint64_t>(invRef.version) * 2ULL) {
        return false;
    }

    const uintptr_t invPtr = entryPtr + 0x08;
    uint32_t versionDirty = 0;
    uintptr_t itemsPtr = 0;
    int32_t count = 0;
    int32_t capacity = 0;
    if (!proc.Read<uint32_t>(invPtr + 0x04, versionDirty) ||
        !proc.ReadPointer(invPtr + 0x08, itemsPtr) ||
        !proc.Read<int32_t>(invPtr + 0x10, count) ||
        !proc.Read<int32_t>(invPtr + 0x14, capacity)) {
        return false;
    }

    out.invPtr = invPtr;
    out.itemsPtr = itemsPtr;
    out.count = count;
    out.capacity = capacity;
    out.versionDirty = versionDirty;
    out.inventoryIndex = invRef.index;
    out.inventoryVersion = invRef.version;
    return out.Valid();
}

bool ResolveHeroInventory(
    const ProcessMemory& proc,
    const FrameEcsCache& ecs,
    int32_t invCompId,
    ResolvedInventory& out) {
    out = {};
    if (invCompId <= 0) {
        return false;
    }
    const ComponentLoc invComp = GetHeroComponentLoc(proc, ecs, invCompId, 0x20);
    if (!invComp.Valid()) {
        return false;
    }
    InventoryRef invRef{};
    if (!proc.Read<InventoryRef>(invComp.addr + kOffInvCompInventoryRef, invRef)) {
        return false;
    }

    InventoryTableView table{};
    return table.Load(proc, ecs.frame) && ResolveInventoryByRef(proc, table, invRef, out);
}

bool ReadEquipmentSlots(
    const ProcessMemory& proc,
    const FrameEcsCache& ecs,
    int32_t equipCompId,
    std::array<ItemRefHandle, kEquipSlotCount>& outSlots) {
    outSlots = {};
    if (equipCompId <= 0) {
        return false;
    }
    const ComponentLoc eqComp = GetHeroComponentLoc(proc, ecs, equipCompId, 0x138);
    if (!eqComp.Valid()) {
        return false;
    }
    return proc.ReadBytes(eqComp.addr + kOffEquipCompItems, outSlots.data(), sizeof(outSlots));
}

int32_t FindEquipSlotIndex(
    const std::array<ItemRefHandle, kEquipSlotCount>& slots,
    ItemRefHandle ref) noexcept {
    if (!ref.Valid()) {
        return -1;
    }
    for (size_t i = 0; i < slots.size(); ++i) {
        if (slots[i] == ref) {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

uintptr_t FindInventoryItemAddrByRef(
    const ProcessMemory& proc,
    const InventoryLayout& itemLayout,
    const ResolvedInventory& inv,
    ItemRefHandle targetRef,
    std::vector<uint8_t>* outRawSlot = nullptr) {
    if (!inv.Valid() || !targetRef.Valid() || inv.count <= 0) {
        return 0;
    }
    std::vector<uint8_t> raw(static_cast<size_t>(inv.count) * itemLayout.stride);
    if (!proc.ReadBytes(inv.itemsPtr, raw.data(), raw.size())) {
        return 0;
    }
    uintptr_t found = 0;
    for (int32_t i = 0; i < inv.count; ++i) {
        const uint8_t* slot = raw.data() + static_cast<size_t>(i) * itemLayout.stride;
        if (slot[kOffItemPendingDestroy] != 0) {
            continue;
        }
        ItemRefHandle ref{};
        std::memcpy(&ref, slot + kOffItemRef, sizeof(ref));
        if (ref == targetRef) {
            if (outRawSlot) {
                outRawSlot->assign(slot, slot + itemLayout.stride);
            }
            if (found) return 0; // Ambiguous even if the first match is valid.
            found = inv.itemsPtr + static_cast<size_t>(i) * itemLayout.stride;
        }
    }
    return found;
}

void BumpInventoryDirtyVersion(const ProcessMemory& proc, const ResolvedInventory& inv, bool isVerifiedFrame) {
    if (!ProcessMemory::IsValidUserAddress(inv.invPtr)) {
        return;
    }
    uint32_t cur = 0;
    if (!proc.Read<uint32_t>(inv.invPtr + 0x04, cur)) {
        return;
    }
    const uint32_t next = isVerifiedFrame ? (cur + 1U) : (cur | 0x80000000U);
    proc.Write<uint32_t>(inv.invPtr + 0x04, next);
}

template<typename T>
T ReadSlot(const uint8_t* data, size_t offset) {
    T value{};
    std::memcpy(&value, data + offset, sizeof(value));
    return value;
}

struct ItemIdentity {
    ItemRefHandle ref{};
    int64_t guid = 0;
    bool hasOwner = false;
    EntityRef owner{};
    int64_t lastTransfer = 0;
    bool operator==(const ItemIdentity&) const = default;

    static ItemIdentity From(const uint8_t* data, const InventoryLayout& itemLayout) {
        ItemIdentity item{};
        item.ref = ReadSlot<ItemRefHandle>(data, kOffItemRef);
        item.guid = ReadSlot<int64_t>(data, kOffItemDataGuid);
        // The optional owner may be a container. Compare it as a transfer
        // marker, never infer that the owner is the local hero from it.
        item.hasOwner = data[itemLayout.hasInventory] != 0;
        if (item.hasOwner) {
            item.owner = ReadSlot<EntityRef>(data, itemLayout.inventoryOwner);
            item.lastTransfer = ReadSlot<int64_t>(data, itemLayout.lastTransfer);
        }
        return item;
    }
};

// Stage only the requested fields, including overlapping clears and overrides.
// The full slot is never written back: the simulation owns its other bytes.
struct ItemMutation {
    const InventoryLayout& itemLayout;
    std::array<uint8_t, kItems37072.stride> bytes{}, touched{};
    bool valid = true;

    void WriteBytes(size_t offset, const void* data, size_t size) {
        if (offset > itemLayout.stride || size > itemLayout.stride - offset) {
            valid = false;
            return;
        }
        std::memcpy(bytes.data() + offset, data, size);
        std::memset(touched.data() + offset, 1, size);
    }
    template<typename T>
    void Write(size_t offset, T value) { WriteBytes(offset, &value, sizeof(value)); }

    bool Apply(const ProcessMemory& proc, uintptr_t addr) const {
        if (!valid) return false;
        bool any = false;
        for (size_t i = 0; i < itemLayout.stride;) {
            if (!touched[i]) { ++i; continue; }
            const size_t start = i;
            while (i < itemLayout.stride && touched[i]) ++i;
            if (!proc.WriteBytes(addr + start, bytes.data() + start, i - start)) return false;
            any = true;
        }
        return any;
    }

    bool Confirm(const ProcessMemory& proc, uintptr_t addr, ItemIdentity expected) const {
        if (touched[kOffItemDataGuid]) expected.guid = ReadSlot<int64_t>(bytes.data(), kOffItemDataGuid);
        uint8_t slot[kItems37072.stride]{};
        if (!proc.ReadBytes(addr, slot, itemLayout.stride) || slot[kOffItemPendingDestroy] ||
            ItemIdentity::From(slot, itemLayout) != expected) return false;
        for (size_t i = 0; i < itemLayout.stride; ++i)
            if (touched[i] && slot[i] != bytes[i]) return false;
        return true;
    }
};

bool VerifyItemIdentity(const ProcessMemory& proc, const InventoryLayout& itemLayout,
                        uintptr_t addr, const ItemIdentity& expected) {
    uint8_t current[kItems37072.stride]{};
    return ProcessMemory::IsValidUserAddress(addr) && proc.ReadBytes(addr, current, itemLayout.stride) &&
           !current[kOffItemPendingDestroy] && ItemIdentity::From(current, itemLayout) == expected;
}

// Forward declarations (defined below near ItemCapabilities helpers).
bool CountsTowardPotentialAffixCap(int64_t enchGuid) noexcept;
bool IsPurpleAffixStaticFallback(int64_t enchGuid) noexcept;

bool CountsTowardPotentialAffixCapRuntime(
    uint16_t smallRefId,
    int64_t enchGuid,
    const RuntimeItemTables& tables) noexcept {
    if (smallRefId != 0) {
        if (auto it = tables.enchIdToRawType.find(smallRefId); it != tables.enchIdToRawType.end()) {
            return it->second != 1 && it->second != 2;
        }
    }
    if (enchGuid != 0) {
        if (auto it = tables.enchGuidToRawType.find(enchGuid); it != tables.enchGuidToRawType.end()) {
            return it->second != 1 && it->second != 2;
        }
    }
    if (enchGuid == 0 && smallRefId != 0) {
        if (auto it = tables.enchIdToGuid.find(smallRefId); it != tables.enchIdToGuid.end()) {
            return CountsTowardPotentialAffixCap(it->second);
        }
        return true;
    }
    return CountsTowardPotentialAffixCap(enchGuid);
}

bool IsPurpleAffixRuntime(
    uint16_t smallRefId,
    int64_t enchGuid,
    const RuntimeItemTables& tables) noexcept {
    if (smallRefId != 0) {
        if (auto it = tables.enchIdToRawType.find(smallRefId); it != tables.enchIdToRawType.end()) {
            return it->second == 1 || it->second == 2;
        }
    }
    if (enchGuid != 0) {
        if (auto it = tables.enchGuidToRawType.find(enchGuid); it != tables.enchGuidToRawType.end()) {
            return it->second == 1 || it->second == 2;
        }
    }
    return IsPurpleAffixStaticFallback(enchGuid);
}

int32_t CountNonPurpleAffixesInRawSlot(
    const InventoryLayout& itemLayout,
    const std::vector<uint8_t>& rawSlot,
    const RuntimeItemTables& tables) {
    if (rawSlot.size() < itemLayout.stride || rawSlot[itemLayout.hasEnchantment] == 0) {
        return 0;
    }
    const uint8_t count = std::min<uint8_t>(rawSlot[itemLayout.enchantCount], static_cast<uint8_t>(kMaxItemAffixes));
    int32_t regular = 0;
    for (uint8_t k = 0; k < count; ++k) {
        RawEnchantment raw{};
        std::memcpy(&raw, rawSlot.data() + itemLayout.enchantments + static_cast<size_t>(k) * sizeof(RawEnchantment), sizeof(raw));
        const uint16_t sid = raw.smallRefId;
        if (sid == 0) {
            continue;
        }
        auto it = tables.enchIdToGuid.find(sid);
        const int64_t guid = (it != tables.enchIdToGuid.end()) ? it->second : 0;
        if (CountsTowardPotentialAffixCapRuntime(sid, guid, tables)) {
            ++regular;
        }
    }
    return regular;
}

bool LoadSmallRefArray(
    const ProcessMemory& proc,
    uintptr_t arrPtr,
    std::unordered_map<uint16_t, int64_t>& idToGuid,
    std::unordered_map<int64_t, uint16_t>& guidToId,
    int32_t rawTypeFieldOff = -1,
    std::unordered_map<uint16_t, int32_t>* idToRawType = nullptr,
    std::unordered_map<int64_t, int32_t>* guidToRawType = nullptr) {
    idToGuid.clear();
    guidToId.clear();
    if (idToRawType) idToRawType->clear();
    if (guidToRawType) guidToRawType->clear();
    if (!ProcessMemory::IsValidUserAddress(arrPtr)) {
        return false;
    }
    uint64_t len = 0;
    if (!proc.Read<uint64_t>(arrPtr + kOffIl2CppArrLength, len) || len < 2 || len > 8192) {
        return false;
    }
    std::vector<uintptr_t> ptrs(static_cast<size_t>(len), 0);
    if (!proc.ReadBytes(arrPtr + kOffIl2CppArrData, ptrs.data(), ptrs.size() * sizeof(uintptr_t))) {
        return false;
    }
    for (size_t id = 1; id < ptrs.size(); ++id) {
        const uintptr_t assetPtr = ptrs[id];
        if (!ProcessMemory::IsValidUserAddress(assetPtr)) {
            continue;
        }
        int64_t guid = 0;
        if (proc.Read<int64_t>(assetPtr + kOffAssetObjectGuid, guid) && guid != 0) {
            const auto sid = static_cast<uint16_t>(id);
            idToGuid[sid] = guid;
            guidToId[guid] = sid;
            if (rawTypeFieldOff >= 0x10 && idToRawType && guidToRawType) {
                int32_t rawType = 0;
                if (proc.Read<int32_t>(assetPtr + static_cast<size_t>(rawTypeFieldOff), rawType)) {
                    (*idToRawType)[sid] = rawType;
                    (*guidToRawType)[guid] = rawType;
                }
            }
        }
    }
    return !idToGuid.empty();
}

bool LoadRuntimeItemTables(
    const ProcessMemory& proc,
    const ActiveWorldContext& world,
    RuntimeItemTables& tables,
    int32_t offEnchDataType = -1,
    int32_t offSmallRefHeroRunes = -1) {
    tables.Reset();

    uintptr_t smallRefStorage = 0;
    uintptr_t assetResolver = 0;
    if (proc.ReadPointer(world.game + kOffGameAssetResolver, assetResolver) &&
        ProcessMemory::IsValidUserAddress(assetResolver)) {
        proc.ReadPointer(assetResolver + 0x50, smallRefStorage);
    }
    if (!ProcessMemory::IsValidUserAddress(smallRefStorage)) {
        uintptr_t ctx = 0;
        uintptr_t resMgr = 0;
        if (proc.ReadPointer(world.verifiedFrame + kOffFrameContext, ctx) &&
            proc.ReadPointer(ctx + 0xF0, resMgr)) {
            proc.ReadPointer(resMgr + 0x50, smallRefStorage);
        }
    }
    if (!ProcessMemory::IsValidUserAddress(smallRefStorage)) {
        return false;
    }

    uintptr_t gemsArr = 0;
    uintptr_t enchArr = 0;
    if (!proc.ReadPointer(smallRefStorage + kOffSmallRefGems, gemsArr) ||
        !proc.ReadPointer(smallRefStorage + kOffSmallRefEnchantments, enchArr)) {
        return false;
    }
    if (!LoadSmallRefArray(
            proc, enchArr, tables.enchIdToGuid, tables.enchGuidToId,
            offEnchDataType, &tables.enchIdToRawType, &tables.enchGuidToRawType)) {
        return false;
    }
    LoadSmallRefArray(proc, gemsArr, tables.gemIdToGuid, tables.gemGuidToId);
    if (offSmallRefHeroRunes >= 0x10) {
        uintptr_t heroRunesArr = 0;
        if (proc.ReadPointer(smallRefStorage + static_cast<size_t>(offSmallRefHeroRunes), heroRunesArr)) {
            LoadSmallRefArray(proc, heroRunesArr, tables.heroRuneIdToGuid, tables.heroRuneGuidToId);
        }
    }

    uintptr_t armSys = 0;
    uintptr_t armDict = 0;
    uintptr_t entriesArr = 0;
    int32_t dictCount = 0;
    uint64_t arrMaxLen = 0;
    if (proc.ReadPointer(world.verifiedFrame + kOffFrameArmamentSystem, armSys) &&
        proc.ReadPointer(armSys + 0x50, armDict) &&
        proc.ReadPointer(armDict + 0x18, entriesArr) &&
        proc.Read<int32_t>(armDict + 0x20, dictCount) &&
        proc.Read<uint64_t>(entriesArr + kOffIl2CppArrLength, arrMaxLen) &&
        dictCount > 0 && dictCount <= 4096 && arrMaxLen > 0) {
        const size_t n = std::min<size_t>(static_cast<size_t>(dictCount), static_cast<size_t>(arrMaxLen));
        std::vector<ArmamentDictEntry> entries(n);
        if (proc.ReadBytes(entriesArr + kOffIl2CppArrData, entries.data(), entries.size() * sizeof(ArmamentDictEntry))) {
            for (const auto& e : entries) {
                if (e.hashCode >= 0 && e.weaponGuid != 0 && e.armamentIdx > 0) {
                    tables.weaponGuidToArmamentIdx[e.weaponGuid] = e.armamentIdx;
                }
            }
        }
    }

    tables.cachedGame = world.game;
    tables.cachedArmamentSys = armSys;
    tables.ready = !tables.enchIdToGuid.empty() && !tables.weaponGuidToArmamentIdx.empty();
    return tables.ready;
}

// ============================================================================
// Pure-External W^X Quantum Simulation Bridge (for native CreateInto / AddGold)
// ============================================================================

constexpr uint64_t kSimBridgeMagic   = 0x314E52545746524EULL; // "NRFWTRN1"
constexpr uint32_t kSimBridgeVersion = 13u;
#ifdef NRFW_COOP_SYNC_PROTO
constexpr uint32_t kSimBridgeLayout  = 0x454C4754u; // "TGLE": v13 instagib recovery + coop sync
constexpr size_t   kSimBridgeCodeSz  = 0x3000;      // 12 KB RX code page (proto ASM + 9-site UpgradeRecovery table)
constexpr size_t   kSimBridgeDataSz  = 0x1000;      // 4 KB RW mailbox page
constexpr size_t   kSimBridgePageSz  = kSimBridgeCodeSz; // offset of RW mailbox from remoteBase
constexpr size_t   kSimBridgeAllocSz = kSimBridgeCodeSz + kSimBridgeDataSz; // 0x4000
constexpr uint32_t kSimOpCoopSend    = 7;
constexpr uint32_t kCoopSyncOpPing       = 1;
constexpr uint32_t kCoopSyncOpSetToggles = 2;
constexpr uint32_t kCoopSyncOpGiveItem   = 3;
#else
constexpr uint32_t kSimBridgeLayout  = 0x444C4754u; // "TGLD": v13 instagib recovery
constexpr size_t   kSimBridgeCodeSz  = 0x2000;      // 8 KB RX code page
constexpr size_t   kSimBridgeDataSz  = 0x1000;      // 4 KB RW mailbox page
constexpr size_t   kSimBridgePageSz  = kSimBridgeCodeSz;
constexpr size_t   kSimBridgeAllocSz = kSimBridgeCodeSz + kSimBridgeDataSz; // 0x3000
#endif
static_assert((kSimBridgeCodeSz % 0x1000u) == 0 && kSimBridgeDataSz == 0x1000u &&
              kSimBridgePageSz == kSimBridgeCodeSz && kSimBridgePageSz - 7 <= 0x7FFFFFFFu);
constexpr size_t   kSimBridgeMaxRecipeBatch = 64u;
constexpr size_t   kSimBridgeMaxLoadoutFns  = 8u;
constexpr size_t   kSimBridgeMaxLoadoutOps  = 8u;

constexpr uint32_t kSimOpGiveItem                = 1;
constexpr uint32_t kSimOpGold                    = 2;
constexpr uint32_t kSimOpTriggerShortcut         = 3;
constexpr uint32_t kSimOpLearnRecipe             = 4;
constexpr uint32_t kSimOpUntriggerShortcut       = 5;
constexpr uint32_t kSimOpForceRestockAllVendors  = 6;
constexpr uint32_t kSimOpUnlockAllCores          = 8;
constexpr uint32_t kSimOpResolveAssets           = 9;
constexpr uint32_t kSimOpLoadoutBatch            = 10;
constexpr uint32_t kSimOpCleanseWorld            = 11;

constexpr uint32_t kLoadoutFnChangeEquipment       = 0;
constexpr uint32_t kLoadoutFnSetAttributeCoreAtSlot = 1;
constexpr uint32_t kLoadoutFnSetCerimRune          = 2;
constexpr uint32_t kLoadoutFnClearCerimRune        = 3;
constexpr uint32_t kLoadoutFnApplyClassTrait       = 4;
constexpr uint32_t kLoadoutFnRemoveClassTrait      = 5;
constexpr uint32_t kLoadoutFnSetWeaponRune         = 6;
constexpr uint32_t kLoadoutFnClearWeaponRune       = 7;

constexpr int32_t  kSimResOk           = 1;
constexpr int32_t  kSimResAssetMiss    = -1;
constexpr int32_t  kSimResGuidMismatch = -2;
constexpr int32_t  kSimResUnknownOp    = -3;
constexpr int32_t  kSimResCancelled    = -4;
constexpr int32_t  kSimResInvalidEnt   = -5;
constexpr int32_t  kSimResNotHeroItem  = -6;

constexpr int32_t  kItemSourceLoot                   = 3;    // Quantum.NewInventoryItemSource::Loot
constexpr uint8_t  kFallbackAllOrNothing             = 3;    // Quantum.TransferFallback::AllOrNothing
constexpr uint8_t  kFallbackDropBag                  = 1;    // Quantum.TransferFallback::DropBag
constexpr uint8_t  kTransferFlagsSkipDistributedLoot = 0x02; // Quantum.TransferFlags::SkipDistributedLoot

enum class SimInvokeStatus {
    Completed,
    NotReady,
    Busy,
    TimedOut,
    Cancelled,
};

bool HasSpaceToken(const wchar_t* str, const wchar_t* token) noexcept {
    if (!str || !token || token[0] == L'\0') {
        return false;
    }
    const size_t tokLen = std::wcslen(token);
    const wchar_t* p = str;
    while (*p != L'\0') {
        while (*p == L' ') {
            ++p;
        }
        const wchar_t* start = p;
        while (*p != L'\0' && *p != L' ') {
            ++p;
        }
        if (static_cast<size_t>(p - start) == tokLen && std::wcsncmp(start, token, tokLen) == 0) {
            return true;
        }
    }
    return false;
}

bool IsItemStackable(const CatalogItem* item, ItemCat fallbackCat) noexcept {
    if (item != nullptr) {
        return item->maxStack > 1;
    }
    return IsStackableCategory(fallbackCat);
}

// Returns true for weapons/offhands that Quantum.EnchantmentsAPI::IsPotentialOffhand
// (Build 36823 @ 0x180A5FE30) marks as offhands (excluded from FusionLinks).
bool IsPotentialOffhandItem(const CatalogItem* item, ItemCat fallbackCat) noexcept {
    const ItemCat cat = item ? item->cat : fallbackCat;
    if (cat == ItemCat::Shield) {
        return true;
    }
    if (cat == ItemCat::Weapon && item != nullptr && item->subTag != nullptr) {
        return HasSpaceToken(item->subTag, L"quivers") ||
               HasSpaceToken(item->subTag, L"tomes") ||
               HasSpaceToken(item->subTag, L"pipes") ||
               HasSpaceToken(item->subTag, L"lights") ||
               HasSpaceToken(item->subTag, L"orbs") ||
               HasSpaceToken(item->subTag, L"hooks") ||
               HasSpaceToken(item->subTag, L"plagueWhip") ||
               HasSpaceToken(item->subTag, L"whips") ||
               HasSpaceToken(item->subTag, L"trinkets");
    }
    return false;
}

// Build 37081 ItemTypeExtensions::CanHaveGems @ 0x0B49D18:
// ArmourType != 0 || IsMainhandWeapon || Shield || Quiver || Tome(38) || Pipe(39) || Ring(TrinketType==1).
// Returns false for Tools, Orbs(32), Lights(33), Offhand Trinkets(41), misc offhands (W=0,S=0,Q=0).
bool CanHaveGemsItem(const CatalogItem* item, ItemCat fallbackCat) noexcept {
    const ItemCat cat = item ? item->cat : fallbackCat;
    if (!IsEnchantableCategory(cat)) {
        return false;
    }
    if (cat == ItemCat::Weapon && item != nullptr && item->subTag != nullptr) {
        if (HasSpaceToken(item->subTag, L"lights") || HasSpaceToken(item->subTag, L"orbs") ||
            HasSpaceToken(item->subTag, L"hooks") || HasSpaceToken(item->subTag, L"plagueWhip") ||
            HasSpaceToken(item->subTag, L"whips") || HasSpaceToken(item->subTag, L"trinkets")) {
            return false;
        }
    }
    return true;
}

// Build 37081 ItemTypeExtensions::IsEnchantable @ 0x0B49BC0:
// True for Mainhand Weapons, Armor, Shields, Quivers, Tomes, Pipes, Rings, Offhand Trinkets(41), and Tools.
// False for Orbs(32), Lights(33), misc offhands (hooks/plagueWhip/whips), and non-equipment.
bool IsSimEnchantableItem(const CatalogItem* item, ItemCat fallbackCat) noexcept {
    const ItemCat cat = item ? item->cat : fallbackCat;
    if (cat == ItemCat::Tool) return true;
    if (!IsEnchantableCategory(cat)) return false;
    if (cat == ItemCat::Weapon && item != nullptr && item->subTag != nullptr) {
        if (HasSpaceToken(item->subTag, L"lights") || HasSpaceToken(item->subTag, L"orbs") ||
            HasSpaceToken(item->subTag, L"hooks") || HasSpaceToken(item->subTag, L"plagueWhip") ||
            HasSpaceToken(item->subTag, L"whips")) {
            return false;
        }
    }
    return true;
}

// Mirrors Build 37081 Quantum.EnchantmentsAPI::CanUsePotential @ 0x0B485FC:
// !itemData.IsUnique && CanHaveGems(itemType) — includes non-Unique Weapons, Shields, Armor, Rings, Quivers, Tomes, Pipes!
bool UsesPotentialGemSlots(const CatalogItem* item, ItemCat fallbackCat) noexcept {
    if (item != nullptr && item->isUnique) {
        return false;
    }
    return CanHaveGemsItem(item, fallbackCat);
}

bool CanSocketUnique(const CatalogItem* item, uint8_t rarity = 3u) noexcept {
    if (!item || !item->isUnique) return false;
    if (item->cat == ItemCat::Ring) return rarity == 0u;
    return CanHaveGemsItem(item, item->cat);
}

// Build 37081 GetFusionLinkCount @ 0x1A9999A:
// For Unique gear (CanUsePotential == false), returns GetGemSlotCount >= 2 ? 1 : 0
// where BaseGemSlots = { 0:2, 1:0, 2:0, 3:1 } + m_extraGemSlots (Unique Ring max 1 at White, 0 at Gold).
uint8_t EffectiveFusionLinks(const CatalogItem* item, uint8_t rarity, uint8_t extraGemSlots, uint8_t potentialLinks) noexcept {
    if (!item || !item->isUnique) return potentialLinks;
    if (item->cat == ItemCat::Ring || !CanSocketUnique(item, rarity)) return 0u;
    return UniqueEffectiveGemSlots(false, rarity, extraGemSlots) >= 2 ? 1u : 0u;
}

[[maybe_unused]] uint8_t EffectiveFusionLinks(const CatalogItem* item, uint8_t extraGemSlots, uint8_t potentialLinks) noexcept {
    return EffectiveFusionLinks(item, item ? item->uniqueRarity : 3u, extraGemSlots, potentialLinks);
}

int32_t CountDistinctPassiveModRunes(
    const std::array<int64_t, kMaxLoadoutUtilityRunes>& utilityRunes,
    const std::array<int64_t, kMaxItemRunes>& rhRunes,
    const std::array<int64_t, kMaxItemRunes>& lhRunes) noexcept {
    std::array<int64_t, kMaxLoadoutUtilityRunes + kMaxItemRunes * 2> seen{};
    size_t count = 0;
    auto push = [&](int64_t guid) {
        if (guid == 0 || !IsPassiveModifierRune(guid)) return;
        for (size_t i = 0; i < count; ++i) {
            if (seen[i] == guid) return;
        }
        if (count < seen.size()) seen[count++] = guid;
    };
    for (int64_t g : utilityRunes) push(g);
    for (int64_t g : rhRunes) push(g);
    for (int64_t g : lhRunes) push(g);
    return static_cast<int32_t>(count);
}

void StageEmptyEnchantment(ItemMutation& edit) {
    uint8_t empty[kItemEnchantmentCompSize]{};
    edit.Write<uint8_t>(edit.itemLayout.hasEnchantment, 1);
    edit.WriteBytes(edit.itemLayout.enchantmentComp, empty, sizeof(empty));
}

// Mirrors Quantum.EnchantmentsAPI::GetPotentialEnchantmentCount (Build 36823 @ 0x183A99948):
// Enchantments of Type 1 (Buff, including all 413 Class Traits mapped to catalog enchType=6)
// and Type 2 (Plagued Tradeoff/Curse) do NOT consume the 4-slot budget.
// Returns true conservatively if GUID is absent from catalog.
bool CountsTowardPotentialAffixCap(int64_t enchGuid) noexcept {
    const CatalogAffix* af = FindCatalogAffixByGuid(enchGuid);
    if (!af) {
        return true;
    }
    return af->enchType != 1u && af->enchType != 2u && af->enchType != 6u;
}

bool IsPurpleAffixStaticFallback(int64_t enchGuid) noexcept {
    const CatalogAffix* af = FindCatalogAffixByGuid(enchGuid);
    return af != nullptr && (af->enchType == 1u || af->enchType == 2u || af->enchType == 6u);
}

// Mirrors ProgressionConfigData.ItemUpgradeLevelProgressionCurve (Build 36823):
// Piecewise-linear keys: {(1, 1), (11, 4), (51, 20), (60, 34)}, clamped to [1, 40].
uint8_t EvalItemUpgradeLevelForHeroLevel(int32_t level) noexcept {
    if (level <= 1) {
        return static_cast<uint8_t>(kMinItemLevel);
    }
    if (level >= 60) {
        return 34u;
    }
    int32_t val = 1;
    if (level < 11) {
        val = 1 + ((level - 1) * (4 - 1)) / (11 - 1);
    } else if (level < 51) {
        val = 4 + ((level - 11) * (20 - 4)) / (51 - 11);
    } else {
        val = 20 + ((level - 51) * (34 - 20)) / (60 - 51);
    }
    return static_cast<uint8_t>(std::clamp(val, kMinItemLevel, kMaxItemLevel));
}

// Returns maximum safe forced Rarity for CreateItemParameters (0..2), or -1 if rarity
// must not be overridden:
//   - Unique items keep UniqueItemConfig.UniqueRarity (-1).
//   - Non-Potential offhands (lights/orbs/hooks/plagueWhip/whips/trinkets) skip forced rarity (-1).
//   - Pipes (WeaponType==39 -> 0x4000) have EMPTY T0/T1/T2 pools in Build 36823, and
//     RollPotential asserts + hits int 3 (0x1817F8318) on Rarity != 0 -> White ONLY (0).
//   - Rings & Quivers have empty T1/T2 pools -> Magic max (1).
//   - Tomes (W=38) & Bowguns (W=40) verified T0>0, T1>0, T2>0 -> Plagued max (2).
int32_t MaxSafeForcedRarity(const CatalogItem* item, ItemCat fallbackCat) noexcept {
    if (item != nullptr && item->isUnique) {
        return -1;
    }
    const ItemCat cat = item ? item->cat : fallbackCat;
    if (cat == ItemCat::Tool) return item ? item->toolMaxRarity : -1;
    if (!IsEnchantableCategory(cat)) {
        return -1;
    }
    if (cat == ItemCat::Ring) {
        return 1;
    }
    if (cat == ItemCat::Weapon && item != nullptr && item->subTag != nullptr) {
        if (HasSpaceToken(item->subTag, L"pipes")) {
            return 0;
        }
        if (HasSpaceToken(item->subTag, L"quivers")) {
            return 1;
        }
        if (HasSpaceToken(item->subTag, L"lights") || HasSpaceToken(item->subTag, L"orbs") ||
            HasSpaceToken(item->subTag, L"hooks") || HasSpaceToken(item->subTag, L"plagueWhip") ||
            HasSpaceToken(item->subTag, L"whips") || HasSpaceToken(item->subTag, L"trinkets")) {
            return -1;
        }
    }
    return 2;
}

// The worker publishes requested LAST, after binding an idle bridge. Only the
// simulation may set persistent bits, and it tracks ownership per live frame.
// Keep these offsets in sync with toggle_update.S.
enum ToggleBit : uint8_t {
    kToggleHp = 1 << 0,
    kToggleStamina = 1 << 1,
    kToggleFocus = 1 << 2,
    kTogglePreventDeath = 1 << 3,
    kToggleInvincible = 1 << 4,
    kToggleInvisible = 1 << 5,
};
static_assert((kToggleHp | kToggleStamina | kToggleFocus) == 0x07 &&
              kToggleHp == 1 && kTogglePreventDeath == 0x08); // toggle_update.S copy groups

struct ToggleField {
    int32_t component;
    uint8_t offset;
    uint8_t mask;
    uint8_t request;
    uint8_t reserved = 0;
};

struct ToggleBinding {
    uintptr_t getWindowThreadProcessId;
    uintptr_t window;
    DWORD pid;
    DWORD tid;
    EntityRef hero;
    uintptr_t frames[2];
    ToggleField fields[6];
};

// The window check handles process exit on the next update. This separate
// budget covers a stalled worker or a lost process handle with the UI alive.
// Count callbacks, not frame numbers (rollback) or wall time (pause).
constexpr uint32_t kToggleUpdateBudget = 1024;
struct alignas(8) BridgeToggles {
    uint32_t requested;              // enabled | Predicted clear << 8 | remaining updates << 16
    uint8_t owned[2];
    uint8_t pendingCopy;             // Verified changed these before Predicted had a chance to run
    uint8_t upgradeActive;           // nonzero while upgradeMask may need restore
    ToggleBinding binding;
    uint32_t upgradeBudget;
    uint32_t upgradeMask;            // F7 journal, one bit per known site

    bool ToggleBitsNeedRelease() const noexcept { return owned[0] || owned[1] || pendingCopy; }
    bool NeedsRelease() const noexcept { return ToggleBitsNeedRelease() || upgradeActive || upgradeMask; }
};
static_assert(sizeof(ToggleField) == 8 && offsetof(ToggleField, request) == 6);
static_assert(offsetof(BridgeToggles, owned) == 4 && offsetof(BridgeToggles, pendingCopy) == 6);
static_assert(offsetof(BridgeToggles, binding) == 8);
static_assert(offsetof(BridgeToggles, upgradeActive) == 7 && offsetof(BridgeToggles, upgradeBudget) == 104 &&
              offsetof(BridgeToggles, upgradeMask) == 108 && sizeof(BridgeToggles) == 112);
static_assert(offsetof(ToggleBinding, window) == 8 && offsetof(ToggleBinding, pid) == 16);
static_assert(offsetof(ToggleBinding, hero) == 24 && offsetof(ToggleBinding, frames) == 32);
static_assert(offsetof(ToggleBinding, fields) == 48 && sizeof(ToggleBinding) == 96);

// A single native trigger can toggle every output of a lever. Compare the
// observed inputs again in Verified Update, including all linked positions.
constexpr size_t kMaxShortcutLinks = 16;
struct ShortcutCheck {
    EntityRef ent;
    int32_t component;
    uint32_t offset;
    uint32_t expected;
    uint32_t mask;
};

struct ShortcutChecks {
    uintptr_t storage;
    uint32_t count;
    uint32_t reserved;
    // Parent identity, state and flags, then identity and position per output.
    ShortcutCheck fields[5 + 4 * kMaxShortcutLinks];
};
static_assert(sizeof(ShortcutCheck) == 24 && offsetof(ShortcutCheck, expected) == 16);
static_assert(offsetof(ShortcutChecks, fields) == 16 && std::size(ShortcutChecks{}.fields) == 69);

// Wave 2: Separate crash-safe QoL toggle block (supports uint16_t offsets like HeroComponent+0xCA8)
// Kept completely independent from BridgeToggles[6] so toggle_lifetime.cpp stays 100% intact.
enum QolToggleBit : uint8_t {
    kQolInfinitePoise   = 1 << 0, // PoiseComponent+0x20 mask 0x01
    kQolIgnoreItemReqs  = 1 << 1, // HeroComponent+0xCA8 mask 0x20 (Build 36823!)
    kQolKeepItemsDeath  = 1 << 2, // HeroComponent+0xCA8 mask 0x02
    kQolForceTornDrops  = 1 << 3, // HeroComponent+0xCA8 mask 0x40
    kQolInstagib        = 1 << 4, // HeroComponent+0xCA8 mask 0x08 (solo caution)
};

struct QolToggleField {
    int32_t component;
    uint16_t offset;
    uint8_t mask;
    uint8_t request;
};

struct QolToggleBinding {
    uintptr_t getWindowThreadProcessId;
    uintptr_t window;
    DWORD pid;
    DWORD tid;
    EntityRef hero;
    uintptr_t frames[2];
    QolToggleField fields[5];
};

struct alignas(8) BridgeQolToggles {
    uint32_t requested;
    uint8_t owned[2];
    uint8_t instagibOwned; // process-wide, restored even if the original frames have retired
    uint8_t instagibFailed;
    QolToggleBinding binding;
};
static_assert(offsetof(BridgeQolToggles, instagibOwned) == 6 && offsetof(BridgeQolToggles, instagibFailed) == 7);
static_assert(sizeof(QolToggleField) == 8 && offsetof(QolToggleField, offset) == 4 &&
              offsetof(QolToggleField, mask) == 6 && offsetof(QolToggleField, request) == 7);
static_assert(offsetof(BridgeQolToggles, owned) == 4 && offsetof(BridgeQolToggles, binding) == 8);
static_assert(offsetof(QolToggleBinding, window) == 8 && offsetof(QolToggleBinding, pid) == 16);
static_assert(offsetof(QolToggleBinding, hero) == 24 && offsetof(QolToggleBinding, frames) == 32);
static_assert(offsetof(QolToggleBinding, fields) == 48 && sizeof(QolToggleBinding) == 88);
static_assert(sizeof(BridgeQolToggles) == 96);

// P1 Weightless bridge block (96B, shares 0x00..0x37 header layout with BridgeQolToggles).
struct WeightlessBinding {
    uintptr_t getWindowThreadProcessId;
    uintptr_t window;
    DWORD pid;
    DWORD tid;
    EntityRef hero;
    uintptr_t frames[2];
    int32_t compStats;
    int32_t compHero;
    int32_t compStamina;
    uint16_t offStatsEquippedWeight;
    uint16_t offStatsUpdateRequested;
    uint16_t offHeroLoadRatio;
    uint16_t offHeroMoveSpeedMult;
    uint16_t offHeroWeightClass;
    uint16_t offStaminaWeightRegen;
    int64_t targetMoveSpeedMult;
    int64_t targetStaminaRegen;
};

struct alignas(8) BridgeWeightless {
    uint32_t requested;
    uint8_t owned[2];
    uint16_t reserved;
    WeightlessBinding binding;
};
static_assert(offsetof(BridgeWeightless, owned) == 4 && offsetof(BridgeWeightless, binding) == 8);
static_assert(offsetof(WeightlessBinding, window) == 8 && offsetof(WeightlessBinding, pid) == 16);
static_assert(offsetof(WeightlessBinding, hero) == 24 && offsetof(WeightlessBinding, frames) == 32);
static_assert(offsetof(WeightlessBinding, compStats) == 48 && offsetof(WeightlessBinding, compHero) == 52 &&
              offsetof(WeightlessBinding, compStamina) == 56);
static_assert(offsetof(WeightlessBinding, offStatsEquippedWeight) == 60 &&
              offsetof(WeightlessBinding, offStatsUpdateRequested) == 62 &&
              offsetof(WeightlessBinding, offHeroLoadRatio) == 64 &&
              offsetof(WeightlessBinding, offHeroMoveSpeedMult) == 66 &&
              offsetof(WeightlessBinding, offHeroWeightClass) == 68 &&
              offsetof(WeightlessBinding, offStaminaWeightRegen) == 70 &&
              offsetof(WeightlessBinding, targetMoveSpeedMult) == 72 &&
              offsetof(WeightlessBinding, targetStaminaRegen) == 80);
static_assert(sizeof(WeightlessBinding) == 88 && sizeof(BridgeWeightless) == 96);

// SimBridge v12 Personal Multipliers block (184B, shares 0x00..0x37 header layout with BridgeQolToggles/BridgeWeightless).
enum MultiplierBit : uint8_t {
    kMultExp     = 1 << 0, // HeroComponent.ExpMultiplier (int64_t Q16.16 FP)
    kMultInsight = 1 << 1, // StatsComponent._Stats_[0x81] IncomingClassInsight (PackedStatValue uint64_t)
};

struct MultiplierBinding {
    uintptr_t getWindowThreadProcessId; // +0x00 (Bridge +0x08)
    uintptr_t window;                   // +0x08 (+0x10)
    DWORD pid;                          // +0x10 (+0x18)
    DWORD tid;                          // +0x14 (+0x1C)
    EntityRef hero;                     // +0x18 (+0x20)
    uintptr_t frames[2];                // +0x20 (+0x28..0x37)
    int32_t compHero;                   // +0x30 (+0x38)
    int32_t compStats;                  // +0x34 (+0x3C)
    uint16_t offHeroExpMult;            // +0x38 (+0x40)
    uint16_t offStatsInsight;           // +0x3A (+0x42)
    uint16_t offStatsUpdateRequested;   // +0x3C (+0x44)
    uint16_t reserved46;                // +0x3E (+0x46)
    int64_t expMultFp;                  // +0x40 (+0x48)
    int64_t insightMultFp;              // +0x48 (+0x50)
    int64_t savedVanillaExp[2];         // +0x50 (+0x58..0x67)
    int64_t lastWrittenExp[2];          // +0x60 (+0x68..0x77)
    int64_t lastAppliedExpMult[2];      // +0x70 (+0x78..0x87)
    uint64_t savedVanillaInsight[2];    // +0x80 (+0x88..0x97)
    uint64_t lastWrittenInsight[2];     // +0x90 (+0x98..0xA7)
    int64_t lastAppliedInsightMult[2];  // +0xA0 (+0xA8..0xB7)
};

struct alignas(8) BridgeMultipliers {
    uint32_t requested;                 // +0x00: bit 0=exp, bit 1=insight
    uint8_t owned[2];                   // +0x04: per-frame owned bitmask (0=Ver, 1=Pred)
    uint16_t reserved;                  // +0x06
    MultiplierBinding binding;          // +0x08..0xB7
};
static_assert(offsetof(BridgeMultipliers, owned) == 4 && offsetof(BridgeMultipliers, binding) == 8);
static_assert(offsetof(MultiplierBinding, window) == 8 && offsetof(MultiplierBinding, pid) == 16);
static_assert(offsetof(MultiplierBinding, hero) == 24 && offsetof(MultiplierBinding, frames) == 32);
static_assert(offsetof(MultiplierBinding, compHero) == 0x30 && offsetof(MultiplierBinding, compStats) == 0x34);
static_assert(offsetof(MultiplierBinding, offHeroExpMult) == 0x38 && offsetof(MultiplierBinding, offStatsInsight) == 0x3A &&
              offsetof(MultiplierBinding, offStatsUpdateRequested) == 0x3C);
static_assert(offsetof(MultiplierBinding, expMultFp) == 0x40 && offsetof(MultiplierBinding, insightMultFp) == 0x48);
static_assert(offsetof(MultiplierBinding, savedVanillaExp) == 0x50 && offsetof(MultiplierBinding, lastWrittenExp) == 0x60 &&
              offsetof(MultiplierBinding, lastAppliedExpMult) == 0x70);
static_assert(offsetof(MultiplierBinding, savedVanillaInsight) == 0x80 && offsetof(MultiplierBinding, lastWrittenInsight) == 0x90 &&
              offsetof(MultiplierBinding, lastAppliedInsightMult) == 0xA0);
static_assert(sizeof(MultiplierBinding) == 0xB0 && sizeof(BridgeMultipliers) == 0xB8);

struct alignas(8) SimBridgeMailbox {
    uint64_t magic;                  // +0x00
    uint32_t stubVersion;            // +0x08
    uint32_t inHookCount;            // +0x0C

    uint64_t origUpdate;             // +0x10
    uint64_t fnFindAsset;            // +0x18
    uint64_t findAssetSlot;          // +0x20
    uint64_t fnCreateInto;           // +0x28
    uint64_t fnAddGold;              // +0x30
    uint64_t fnRemoveGold;           // +0x38

    uint32_t pendingSeq;             // +0x40
    uint32_t handledSeq;             // +0x44

    uint32_t op;                     // +0x48
    int32_t  count;                  // +0x4C
    int64_t  heroEntity;             // +0x50
    int64_t  itemGuid;               // +0x58
    int32_t  itemSource;             // +0x60
    uint8_t  fallback;               // +0x64
    uint8_t  flags;                  // +0x65
    uint8_t  suppressNotification;   // +0x66
    uint8_t  pad67;                  // +0x67
    int32_t  goldDelta;              // +0x68
    int32_t  goldSource;             // +0x6C

    uint8_t  createParams[0x40];     // +0x70: Nullable<CreateItemParameters>

    int32_t  resultCode;             // +0xB0
    int32_t  goldResult;             // +0xB4
    uint64_t resolvedAssetPtr;       // +0xB8
    uint8_t  transferStatus;         // +0xC0: 0=Nothing, 1=Partial, 2=Complete, 3=DuplicateKeyItem
    uint8_t  padC1[3];               // +0xC1
    int32_t  transferMoved;          // +0xC4
    int32_t  lastTargetIndex;        // +0xC8
    int32_t  lastTargetVersion;      // +0xCC
    int32_t  lastBagIndex;           // +0xD0
    int32_t  lastBagVersion;         // +0xD4

    uint64_t heroItemDataClass;      // +0xD8: cached Quantum.HeroItemData Il2CppClass*
    uint32_t cancelled;              // +0xE0: non-zero cancels pending op before execution
    uint32_t layoutTag;              // +0xE4, previously zero padding

    // v7 selects one native function + MethodInfo pair per request. The v6 toggle
    // binding starts immediately after recipeGuids and is never part of this payload.
    uint64_t fnShortcut;             // +0xE8: TriggerEntity or UntriggerEntity
    uint64_t miShortcut;             // +0xF0: matching MethodInfo*
    int64_t  shortcutLinkedId;       // +0xF8: sign-extended int32_t InstanceGuid
    int32_t  shortcutEntIndex;       // +0x100: target EntityRef.Index (required)
    int32_t  shortcutEntVersion;     // +0x104: target EntityRef.Version
    uint8_t  shortcutAllowTriggered; // +0x108: bool allowWhileTriggered (0 or 1)
    uint8_t  pad109[7];              // +0x109..0x10F

    // Version 5 additions: Scribe Table recipe unlock via RuntimeCharacterDataAPI::MarkItemKnown
    uint64_t fnMarkItemKnown;        // +0x110: Quantum.RuntimeCharacterDataAPI::MarkItemKnown(f, hero, item, flags)
    uint32_t recipeFlags;            // +0x118: KnownItemFlags (1 = RecipeLearned)
    uint32_t recipeLearnedCount;     // +0x11C: output count where MarkItemKnown returned true
    uint32_t recipeProcessedCount;   // +0x120: output count of non-zero GUIDs passed to MarkItemKnown
    uint32_t pad124;                 // +0x124
    int64_t  recipeGuids[kSimBridgeMaxRecipeBatch]; // +0x128: batch of craftable HeroItemData AssetGuids
    BridgeToggles toggles;           // independent of all one-shot command payloads
    ShortcutChecks shortcutChecks;   // v7, read only during shortcut dispatch
    // v8 additions: Finley + all vendors instant restock & crash-safe QoL toggles
    uint64_t fnForceRestockVendors;  // Quantum.VendorAPI::ForceRestockAllVendorInventories(Frame*, MethodInfo*)
    uint64_t miForceRestockVendors;  // matching MethodInfo*
    // v10 additions: One-click unlock all Cerim Cores via SelectionAPI + AttributesAPI
    uint64_t fnGetAttributeCores;       // Quantum.SelectionAPI::GetAttributeCores(Frame*, MethodInfo*)
    uint64_t miGetAttributeCores;       // matching MethodInfo*
    uint64_t fnTryUnlockCoreFromIchor;  // Quantum.AttributesAPI::TryUnlockCoreFromIchor(Frame*, EntityRef, AssetRef<ModifierData>, MethodInfo*)
    uint64_t miTryUnlockCoreFromIchor;  // matching MethodInfo*
    BridgeQolToggles qolToggles;     // v8, independent crash-safe QoL toggles (uint16_t offsets)
    BridgeWeightless weightless;     // v11, 5-field featherweight override + StatsSystem self-heal restore
    uint64_t loadoutFns[kSimBridgeMaxLoadoutFns]; // v11, whitelisted Quantum.*API loadout methods
    // v12 additions: Pestilence cleanse + crash-safe personal EXP & Class Insight multipliers
    uint64_t fnCleanseWorld;         // Quantum.RunnableAreaAPI::CleanseWorld(Frame*, MethodInfo*)
    uint64_t miCleanseWorld;         // matching MethodInfo*
    BridgeMultipliers multipliers;   // v12, non-compounding HeroComponent.ExpMultiplier + Stats._Stats_[0x81]
#ifdef NRFW_COOP_SYNC_PROTO
    struct alignas(8) CoopSyncProto {
        uint32_t enabled;                // +0x00
        int32_t  selfTestState;          // +0x04: 0=pending, 1=ok, <0=fail
        uint64_t game;                   // +0x08
        uint64_t moonCmdClass;           // +0x10
        uint64_t fnObjectNew;            // +0x18
        uint64_t fnMoonCmdCtor;          // +0x20
        uint64_t fnBitStreamReadUShort;  // +0x28
        uint64_t fnCheatCmdSerialize;    // +0x30
        uint64_t fnSendCommand;          // +0x38
        uint64_t fnGetCommandCount;      // +0x40
        uint64_t fnGetCommand;           // +0x48
        uint64_t fnFindAsset;            // +0x50
        uint64_t findAssetSlot;          // +0x58
        uint64_t fnCreateInto;           // +0x60
        uint64_t heroItemDataClass;      // +0x68
        int32_t  compPlayerController;   // +0x70
        int32_t  compHealth;             // +0x74
        int32_t  compStamina;            // +0x78
        int32_t  compFocus;              // +0x7C
        int32_t  compSpecialState;       // +0x80
        int32_t  compAiTargetable;       // +0x84
        int32_t  localPlayerRef;         // +0x88: 1-based; TX sends localPlayerRef - 1
        uint32_t txOp;                   // +0x8C: 1=Ping, 2=SetToggles, 3=GiveItem
        uint32_t txTargetPlayer;         // +0x90: 1-based PlayerRef
        uint32_t txMask;                 // +0x94: low=changeMask, high=stateMask
        uint64_t txParam1;               // +0x98: nonce / itemGuid
        uint32_t txParam2;               // +0xA0: count
        uint32_t txReserved;             // +0xA4
        uint32_t measuredWireBytes;      // +0xA8
        uint32_t maxCommandBytes;        // +0xAC
        uint32_t txCount;                // +0xB0
        uint32_t lastTxSeq;              // +0xB4
        int32_t  lastTxResult;           // +0xB8
        uint32_t lastTxNonce;            // +0xBC
        uint32_t rxCount;                // +0xC0
        int32_t  lastRxTick;             // +0xC4
        int32_t  lastRxSender;           // +0xC8
        uint32_t lastRxOp;               // +0xCC
        uint32_t lastRxTarget;           // +0xD0
        uint32_t lastRxMask;             // +0xD4
        uint64_t lastRxNonce;            // +0xD8
        int32_t  lastRxResult;           // +0xE0
        uint32_t lastRxParam2;           // +0xE4
        uint8_t  lastRxTransferStatus;   // +0xE8
        uint8_t  padE9[3];               // +0xE9
        int32_t  lastRxTransferMoved;    // +0xEC
        uint8_t  createParamsScratch[0x40]; // +0xF0..0x12F
        uint8_t  pad130[0x10];           // +0x130..0x13F
    } coopSync;
#endif
};

static_assert(sizeof(SimBridgeMailbox) <= kSimBridgeDataSz, "SimBridgeMailbox must fit in RW page");
#ifdef NRFW_COOP_SYNC_PROTO
static_assert(sizeof(SimBridgeMailbox::CoopSyncProto) == 0x140);
static_assert(offsetof(SimBridgeMailbox::CoopSyncProto, selfTestState) == 0x04);
static_assert(offsetof(SimBridgeMailbox::CoopSyncProto, game) == 0x08);
static_assert(offsetof(SimBridgeMailbox::CoopSyncProto, moonCmdClass) == 0x10);
static_assert(offsetof(SimBridgeMailbox::CoopSyncProto, fnObjectNew) == 0x18);
static_assert(offsetof(SimBridgeMailbox::CoopSyncProto, fnMoonCmdCtor) == 0x20);
static_assert(offsetof(SimBridgeMailbox::CoopSyncProto, fnBitStreamReadUShort) == 0x28);
static_assert(offsetof(SimBridgeMailbox::CoopSyncProto, fnCheatCmdSerialize) == 0x30);
static_assert(offsetof(SimBridgeMailbox::CoopSyncProto, fnSendCommand) == 0x38);
static_assert(offsetof(SimBridgeMailbox::CoopSyncProto, fnGetCommandCount) == 0x40);
static_assert(offsetof(SimBridgeMailbox::CoopSyncProto, fnGetCommand) == 0x48);
static_assert(offsetof(SimBridgeMailbox::CoopSyncProto, fnFindAsset) == 0x50);
static_assert(offsetof(SimBridgeMailbox::CoopSyncProto, fnCreateInto) == 0x60);
static_assert(offsetof(SimBridgeMailbox::CoopSyncProto, heroItemDataClass) == 0x68);
static_assert(offsetof(SimBridgeMailbox::CoopSyncProto, compPlayerController) == 0x70);
static_assert(offsetof(SimBridgeMailbox::CoopSyncProto, localPlayerRef) == 0x88);
static_assert(offsetof(SimBridgeMailbox::CoopSyncProto, txOp) == 0x8C);
static_assert(offsetof(SimBridgeMailbox::CoopSyncProto, txParam1) == 0x98);
static_assert(offsetof(SimBridgeMailbox::CoopSyncProto, measuredWireBytes) == 0xA8);
static_assert(offsetof(SimBridgeMailbox::CoopSyncProto, txCount) == 0xB0);
static_assert(offsetof(SimBridgeMailbox::CoopSyncProto, lastTxResult) == 0xB8);
static_assert(offsetof(SimBridgeMailbox::CoopSyncProto, rxCount) == 0xC0);
static_assert(offsetof(SimBridgeMailbox::CoopSyncProto, lastRxNonce) == 0xD8);
static_assert(offsetof(SimBridgeMailbox::CoopSyncProto, lastRxResult) == 0xE0);
static_assert(offsetof(SimBridgeMailbox::CoopSyncProto, lastRxTransferStatus) == 0xE8);
static_assert(offsetof(SimBridgeMailbox::CoopSyncProto, createParamsScratch) == 0xF0);
#endif

static_assert(offsetof(SimBridgeMailbox, magic) == 0x00, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, stubVersion) == 0x08, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, inHookCount) == 0x0C, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, origUpdate) == 0x10, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, fnFindAsset) == 0x18, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, findAssetSlot) == 0x20, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, fnCreateInto) == 0x28, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, fnAddGold) == 0x30, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, fnRemoveGold) == 0x38, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, pendingSeq) == 0x40, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, handledSeq) == 0x44, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, op) == 0x48, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, count) == 0x4C, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, heroEntity) == 0x50, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, itemGuid) == 0x58, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, itemSource) == 0x60, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, fallback) == 0x64, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, flags) == 0x65, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, suppressNotification) == 0x66, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, goldDelta) == 0x68, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, goldSource) == 0x6C, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, createParams) == 0x70, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, resultCode) == 0xB0, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, goldResult) == 0xB4, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, resolvedAssetPtr) == 0xB8, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, transferStatus) == 0xC0, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, transferMoved) == 0xC4, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, lastBagIndex) == 0xD0, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, lastBagVersion) == 0xD4, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, heroItemDataClass) == 0xD8, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, cancelled) == 0xE0, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, layoutTag) == 0xE4);
static_assert(offsetof(SimBridgeMailbox, toggles) == 0x328);
static_assert(offsetof(SimBridgeMailbox, fnShortcut) == 0xE8, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, miShortcut) == 0xF0, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, shortcutLinkedId) == 0xF8, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, shortcutEntIndex) == 0x100, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, shortcutEntVersion) == 0x104, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, shortcutAllowTriggered) == 0x108, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, fnMarkItemKnown) == 0x110, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, recipeFlags) == 0x118, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, recipeLearnedCount) == 0x11C, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, recipeProcessedCount) == 0x120, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, recipeProcessedCount) == offsetof(SimBridgeMailbox, recipeLearnedCount) + 4,
              "SimBridgeMailbox recipe counters must be contiguous");
static_assert(offsetof(SimBridgeMailbox, recipeGuids) == 0x128, "SimBridgeMailbox layout mismatch");

// Minimal x64 assembler with automatic rel32 label resolution (no manual jump arithmetic).
struct X64Emit {
    struct Label {
        size_t bound = static_cast<size_t>(-1);
        std::vector<size_t> fixups;
        std::vector<size_t> fixups8;
    };

    std::vector<uint8_t> code;
    bool overflow = false;

    void Emit8(uint8_t b) { code.push_back(b); }
    void Emit32(uint32_t v) {
        const size_t pos = code.size();
        code.resize(pos + 4);
        std::memcpy(code.data() + pos, &v, 4);
    }
    void Emit64(uint64_t v) {
        const size_t pos = code.size();
        code.resize(pos + 8);
        std::memcpy(code.data() + pos, &v, 8);
    }
    void EmitBytes(std::initializer_list<uint8_t> bs) {
        code.insert(code.end(), bs.begin(), bs.end());
    }
    void Bind(Label& lbl) {
        lbl.bound = code.size();
        for (size_t patchPos : lbl.fixups) {
            const int32_t rel = static_cast<int32_t>(
                static_cast<int64_t>(lbl.bound) - static_cast<int64_t>(patchPos + 4));
            std::memcpy(code.data() + patchPos, &rel, 4);
        }
        lbl.fixups.clear();
        for (size_t patchPos : lbl.fixups8) {
            const int64_t rel = static_cast<int64_t>(lbl.bound) - static_cast<int64_t>(patchPos + 1);
            if (rel < -128 || rel > 127) {
                overflow = true;
            } else {
                code[patchPos] = static_cast<uint8_t>(static_cast<int8_t>(rel));
            }
        }
        lbl.fixups8.clear();
    }
    void EmitRel32Ref(Label& lbl) {
        const size_t patchPos = code.size();
        Emit32(0);
        if (lbl.bound != static_cast<size_t>(-1)) {
            const int32_t rel = static_cast<int32_t>(
                static_cast<int64_t>(lbl.bound) - static_cast<int64_t>(patchPos + 4));
            std::memcpy(code.data() + patchPos, &rel, 4);
        } else {
            lbl.fixups.push_back(patchPos);
        }
    }
    void EmitRel8Ref(Label& lbl) {
        const size_t patchPos = code.size();
        Emit8(0);
        if (lbl.bound != static_cast<size_t>(-1)) {
            const int64_t rel = static_cast<int64_t>(lbl.bound) - static_cast<int64_t>(patchPos + 1);
            if (rel < -128 || rel > 127) {
                overflow = true;
            } else {
                code[patchPos] = static_cast<uint8_t>(static_cast<int8_t>(rel));
            }
        } else {
            lbl.fixups8.push_back(patchPos);
        }
    }
    void Jmp(Label& lbl)  { Emit8(0xE9); EmitRel32Ref(lbl); }
    void Jb(Label& lbl)   { EmitBytes({0x0F, 0x82}); EmitRel32Ref(lbl); }
    void Jae(Label& lbl)  { EmitBytes({0x0F, 0x83}); EmitRel32Ref(lbl); }
    void Jz(Label& lbl)   { EmitBytes({0x0F, 0x84}); EmitRel32Ref(lbl); }
    void Jne(Label& lbl)  { EmitBytes({0x0F, 0x85}); EmitRel32Ref(lbl); }
    void Js(Label& lbl)   { EmitBytes({0x0F, 0x88}); EmitRel32Ref(lbl); }
    void Jns(Label& lbl)  { EmitBytes({0x0F, 0x89}); EmitRel32Ref(lbl); }
    void Jle(Label& lbl)  { EmitBytes({0x0F, 0x8E}); EmitRel32Ref(lbl); }
    void Jg(Label& lbl)   { EmitBytes({0x0F, 0x8F}); EmitRel32Ref(lbl); }
    void Jmp8(Label& lbl) { Emit8(0xEB); EmitRel8Ref(lbl); }
    void Jb8(Label& lbl)  { Emit8(0x72); EmitRel8Ref(lbl); }
    void Jae8(Label& lbl) { Emit8(0x73); EmitRel8Ref(lbl); }
    void Jz8(Label& lbl)  { Emit8(0x74); EmitRel8Ref(lbl); }
    void Jne8(Label& lbl) { Emit8(0x75); EmitRel8Ref(lbl); }
    void Js8(Label& lbl)  { Emit8(0x78); EmitRel8Ref(lbl); }
    void Jge8(Label& lbl) { Emit8(0x7D); EmitRel8Ref(lbl); }
    void Jle8(Label& lbl) { Emit8(0x7E); EmitRel8Ref(lbl); }
    void Jg8(Label& lbl)  { Emit8(0x7F); EmitRel8Ref(lbl); }
};

extern "C" const uint8_t NrfwToggleUpdate[], NrfwToggleUpdateEnd[];
extern "C" const uint8_t NrfwQolToggleUpdate[], NrfwQolToggleUpdateEnd[];
extern "C" const uint8_t NrfwWeightlessUpdate[], NrfwWeightlessUpdateEnd[];
extern "C" const uint8_t NrfwMultiplierUpdate[], NrfwMultiplierUpdateEnd[];
extern "C" const uint8_t NrfwShortcutCheck[], NrfwShortcutCheckEnd[];
#ifdef NRFW_COOP_SYNC_PROTO
extern "C" const uint8_t NrfwCoopSyncProtoStart[], NrfwCoopSyncSelfTest[], NrfwCoopSyncSend[], NrfwCoopSyncRx[], NrfwCoopSyncProtoEnd[];
#endif

// The F7 fallback is restore-only. Only the matched image's nine sites
// are serialized. The profile pointer stays in the trainer.
struct UpgradeRecovery {
    uintptr_t image = 0;
    uintptr_t writeSelf = 0;
    uintptr_t flushSelf = 0;
    const upgrade_costs::Profile* profile = nullptr;

    void Append(X64Emit& e) const {
        using namespace upgrade_costs;
        static_assert(kSiteCount == 9 && kWindow == 40);
        e.Emit64(profile ? image : 0);
        e.Emit64(writeSelf);
        e.Emit64(flushSelf);
        if (!image || !profile) return;
        for (size_t i = 0; i < kSiteCount; ++i) {
            const auto& site = profile->sites[i];
            e.Emit32(site.rva);
            e.Emit8(static_cast<uint8_t>(site.original.size()));
            e.Emit8(static_cast<uint8_t>(site.offset));
            e.Emit8(static_cast<uint8_t>(site.replacement.size()));
            e.Emit8(static_cast<uint8_t>(i));
            std::array<uint8_t, kWindow> bytes{};
            std::memcpy(bytes.data(), site.original.data(), site.original.size());
            e.code.insert(e.code.end(), bytes.begin(), bytes.end());
            std::memcpy(bytes.data() + site.offset, site.replacement.data(), site.replacement.size());
            e.code.insert(e.code.end(), bytes.begin(), bytes.end());
        }
    }
};

std::vector<uint8_t> BuildSimBridgeStub(const UpgradeRecovery& recovery = {},
                                       const instagib::Site& damage = {}) {
    X64Emit e;
    X64Emit::Label lToggleUpdate, lQolToggleUpdate, lWeightlessUpdate, lMultiplierUpdate;
    X64Emit::Label lCheckCommand, lCheckQolToggle, lCheckWeightless, lCheckMultipliers, lShortcutCheck;
    constexpr auto toggleOff = static_cast<uint32_t>(offsetof(SimBridgeMailbox, toggles));
    constexpr auto qolToggleOff = static_cast<uint32_t>(offsetof(SimBridgeMailbox, qolToggles));
    constexpr auto weightlessOff = static_cast<uint32_t>(offsetof(SimBridgeMailbox, weightless));
    constexpr auto multipliersOff = static_cast<uint32_t>(offsetof(SimBridgeMailbox, multipliers));
    X64Emit::Label lTail, lSlow, lBail, lReleaseAndBail, lCheckGold, lCheckShortcut, lValidateShortcut, lCheckRecipe, lCheckRestock, lCheckUnlockCores, lCheckResolveAssets, lCheckLoadoutBatch, lCheckCleanseWorld, lUnknownOp;
    X64Emit::Label lErrCancelled, lErrInvalidEnt, lErrNotFound, lErrNotHeroItem, lErrGuid;
    X64Emit::Label lCountPos, lCountReady, lClampRarityMagic, lClampRarityWhite, lRarityOk;
    X64Emit::Label lDoAddGold, lRecipeCntOk, lRecipeLoop, lRecipeNext, lRecipeDone;
    X64Emit::Label lCoreEnumMode, lCoreEnumCntOk, lCoreEnumLoop, lCoreEnumStore, lCoreBatchCntOk, lCoreLoop, lCoreNext, lCoreDone, lCallFrameMi;
    X64Emit::Label lResolveCntOk, lResolveLoop, lResolveNext, lResolveDone;
    X64Emit::Label lLoadoutCntOk, lLoadoutLoop, lLoadoutNext, lLoadoutDone, lOk, lSetResult, lDone;
#ifdef NRFW_COOP_SYNC_PROTO
    constexpr auto coopSyncOff = static_cast<uint32_t>(offsetof(SimBridgeMailbox, coopSync));
    X64Emit::Label lCoopSelfTest, lCoopSend, lCoopRx, lCoopPost, lCoopAfterSelfTest, lCoopAfterRx, lCheckCoopSend;
#endif

    // Entry: Hook_Update(rcx=this, rdx=frame, r8=methodInfo); RSP % 16 == 8.
    // lea rax, [rip + (kSimBridgePageSz - 7)]  -> rax = remoteBase + kSimBridgePageSz = &mailbox
    e.EmitBytes({0x48, 0x8D, 0x05});
    e.Emit32(static_cast<uint32_t>(kSimBridgePageSz - 7));

    // test rdx, rdx ; jz lTail
    e.EmitBytes({0x48, 0x85, 0xD2});
    e.Jz8(lTail);

    // Both live frames service the toggles. Only Verified can consume commands.
    e.EmitBytes({0x44, 0x8B, 0x48, 0x40}); // mov r9d, [rax + pendingSeq]
    e.EmitBytes({0x4C, 0x8B, 0x90}); e.Emit32(toggleOff);      // mov r10, [rax + toggleOff]
    e.EmitBytes({0x4C, 0x0B, 0x90}); e.Emit32(qolToggleOff);   // or  r10, [rax + qolToggleOff]
    e.EmitBytes({0x4C, 0x0B, 0x90}); e.Emit32(weightlessOff);  // or  r10, [rax + weightlessOff]
    e.EmitBytes({0x4C, 0x0B, 0x90}); e.Emit32(multipliersOff); // or  r10, [rax + multipliersOff]
    e.Jne8(lSlow);
    e.EmitBytes({0x80, 0x7A, static_cast<uint8_t>(kOffFrameVerified), 0x00});
    e.Jz8(lTail);

    // cmp r9d, dword ptr [rax + 0x44] (handledSeq) ; jne lSlow
    e.EmitBytes({0x44, 0x3B, 0x48, 0x44});
    e.Jne8(lSlow);
#ifdef NRFW_COOP_SYNC_PROTO
    // When in-band Photon 0x17 sync proto is enabled, Verified frames also enter lSlow
    // to run the 1-shot self-test (if pending) and post-origUpdate RX dispatcher.
    e.EmitBytes({0x83, 0xB8}); e.Emit32(coopSyncOff); e.Emit8(0); // cmp dword ptr [rax + coopSync.enabled], 0
    e.Jne8(lSlow);
#endif

    // lTail: jmp qword ptr [rax + 0x10] (origUpdate)
    e.Bind(lTail);
    e.EmitBytes({0xFF, 0x60, 0x10});

    // lSlow:
    e.Bind(lSlow);
    // push rbx ; push rsi ; push rdi ; push r12 ; push r13 ; push r14 ; push r15 (7 pushes = 56B -> RSP % 16 == 0)
    e.EmitBytes({0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57});
    // sub rsp, 0x80  (maintains RSP % 16 == 0; shadow + stack args [rsp+0x20..0x48])
    e.EmitBytes({0x48, 0x81, 0xEC, 0x80, 0x00, 0x00, 0x00});

    // rbx=mailbox, rsi=this, rdi=frame, r12=methodInfo, r13d=pendingSeq
    e.EmitBytes({0x48, 0x89, 0xC3});       // mov rbx, rax
    e.EmitBytes({0x48, 0x89, 0xCE});       // mov rsi, rcx
    e.EmitBytes({0x48, 0x89, 0xD7});       // mov rdi, rdx
    e.EmitBytes({0x4D, 0x89, 0xC4});       // mov r12, r8
    e.EmitBytes({0x45, 0x89, 0xCD});       // mov r13d, r9d

    // Atomically claim exclusive slow-path execution slot (inHookCount: 0 -> 1).
    // Prevents duplicate execution if Update were ever entered concurrently or re-entrantly.
    e.EmitBytes({0x31, 0xC0});                   // xor eax, eax
    e.EmitBytes({0xB9, 0x01, 0x00, 0x00, 0x00}); // mov ecx, 1
    e.EmitBytes({0xF0, 0x0F, 0xB1, 0x4B, 0x0C}); // lock cmpxchg dword ptr [rbx + 0x0C], ecx
    e.Jne(lBail);
    e.EmitBytes({0x48, 0x8D, 0x8B}); e.Emit32(toggleOff); // rcx = &mailbox.toggles
    e.EmitBytes({0x48, 0x83, 0x39, 0x00});                // recheck under claim
    e.Jz8(lCheckQolToggle);
    e.EmitBytes({0x48, 0x89, 0xFA});                      // rdx = live frame
    e.Emit8(0xE8); e.EmitRel32Ref(lToggleUpdate);
    // A lost owner cannot cancel a pending command from the worker. Latch
    // cancellation even if Predicted discovers the exit before Verified.
    e.EmitBytes({0x85, 0xC0});                            // test eax, eax
    e.Jz8(lCheckQolToggle);
    e.EmitBytes({0xC7, 0x83});
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, cancelled)));
    e.Emit32(1);
    e.Bind(lCheckQolToggle);
    e.EmitBytes({0x48, 0x8D, 0x8B}); e.Emit32(qolToggleOff); // rcx = &mailbox.qolToggles
    e.EmitBytes({0x48, 0x83, 0x39, 0x00});                   // recheck under claim
    e.Jz8(lCheckWeightless);
    e.EmitBytes({0x48, 0x89, 0xFA});                         // rdx = live frame
    e.Emit8(0xE8); e.EmitRel32Ref(lQolToggleUpdate);
    e.Bind(lCheckWeightless);
    e.EmitBytes({0x48, 0x8D, 0x8B}); e.Emit32(weightlessOff); // rcx = &mailbox.weightless
    e.EmitBytes({0x48, 0x83, 0x39, 0x00});                    // recheck under claim
    e.Jz8(lCheckMultipliers);
    e.EmitBytes({0x48, 0x89, 0xFA});                          // rdx = live frame
    e.Emit8(0xE8); e.EmitRel32Ref(lWeightlessUpdate);
    e.Bind(lCheckMultipliers);
    e.EmitBytes({0x48, 0x8D, 0x8B}); e.Emit32(multipliersOff);// rcx = &mailbox.multipliers
    e.EmitBytes({0x48, 0x83, 0x39, 0x00});                    // recheck under claim
    e.Jz8(lCheckCommand);
    e.EmitBytes({0x48, 0x89, 0xFA});                          // rdx = live frame
    e.Emit8(0xE8); e.EmitRel32Ref(lMultiplierUpdate);
    e.Bind(lCheckCommand);
    e.EmitBytes({0x80, 0x7F, static_cast<uint8_t>(kOffFrameVerified), 0x00});
    e.Jz(lReleaseAndBail);
    // Re-check pendingSeq/handledSeq under exclusive claim.
#ifdef NRFW_COOP_SYNC_PROTO
    e.EmitBytes({0x44, 0x3B, 0x6B, 0x44});       // cmp r13d, dword ptr [rbx + 0x44] (handledSeq)
    e.Jz(lCoopPost);
    e.EmitBytes({0x44, 0x3B, 0x6B, 0x40});       // cmp r13d, dword ptr [rbx + 0x40] (pendingSeq)
    e.Jne(lCoopPost);
#else
    e.EmitBytes({0x44, 0x3B, 0x6B, 0x44});       // cmp r13d, dword ptr [rbx + 0x44] (handledSeq)
    e.Jz(lReleaseAndBail);
    e.EmitBytes({0x44, 0x3B, 0x6B, 0x40});       // cmp r13d, dword ptr [rbx + 0x40] (pendingSeq)
    e.Jne(lReleaseAndBail);
#endif

    // Zero result fields [rbx + 0xB0 .. 0xD4] (10 dwords = 5 qwords; stops before heroItemDataClass at +0xD8)
    // and recipe output counters ([rbx + 0x11C .. 0x123]) using 64-bit stores.
    e.EmitBytes({0x31, 0xC0}); // xor eax, eax
    for (uint32_t off : {0xB0u, 0xB8u, 0xC0u, 0xC8u, 0xD0u,
                         static_cast<uint32_t>(offsetof(SimBridgeMailbox, recipeLearnedCount))}) {
        e.EmitBytes({0x48, 0x89, 0x83}); // mov qword ptr [rbx + disp32], rax
        e.Emit32(off);
    }

    // Check cancelled flag ([rbx + 0xE0]) before executing any op
    // cmp dword ptr [rbx + 0xE0], 0 ; jne lErrCancelled
    e.EmitBytes({0x83, 0xBB});
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, cancelled)));
    e.Emit8(0x00);
    e.Jne(lErrCancelled);

#ifdef NRFW_COOP_SYNC_PROTO
    // kSimOpCoopSend (7) uses coopSync.localPlayerRef + SendCommand; no heroEntity gate needed.
    e.EmitBytes({0x83, 0x7B, 0x48, static_cast<uint8_t>(kSimOpCoopSend)});
    e.Jne8(lCheckCoopSend);
    e.EmitBytes({0x48, 0x8D, 0x8B}); e.Emit32(coopSyncOff); // lea rcx, [rbx + coopSync]
    e.EmitBytes({0x48, 0x89, 0xFA});                         // mov rdx, rdi (Verified Frame*)
    e.Emit8(0xE8); e.EmitRel32Ref(lCoopSend);
    e.Jmp(lSetResult);
    e.Bind(lCheckCoopSend);
#endif

    // Guard heroEntity ([rbx + 0x50]) validity on live Frame* (rdi) before calling any game API.
    // Matches verified Frame::Exists (Build 36823 @ 0x18075cc20):
    //   _capacity = dword [rdi + 0x94], _info = qword [rdi + 0xA0] (stride 0x10, version at +0x04).
    e.EmitBytes({0x8B, 0x43, 0x50});       // mov eax, dword ptr [rbx + 0x50] (index; zero-extended to rax)
    e.EmitBytes({0x8B, 0x4B, 0x54});       // mov ecx, dword ptr [rbx + 0x54] (version)
    e.EmitBytes({0x85, 0xC9});             // test ecx, ecx
    e.Jns(lErrInvalidEnt);                 // require kEntityActiveBit (bit 31) == 1
    e.EmitBytes({0x8B, 0x97});             // mov edx, dword ptr [rdi + 0x94] (_capacity)
    e.Emit32(static_cast<uint32_t>(kOffFrameCapacity));
    e.EmitBytes({0x85, 0xD2});             // test edx, edx
    e.Jle(lErrInvalidEnt);                 // require _capacity > 0
    e.EmitBytes({0x39, 0xD0});             // cmp eax, edx
    e.Jae(lErrInvalidEnt);                 // unsigned: require 0 <= index < _capacity
    e.EmitBytes({0x48, 0x8B, 0x97});       // mov rdx, qword ptr [rdi + 0xA0] (_info)
    e.Emit32(static_cast<uint32_t>(kOffFrameInfo));
    e.EmitBytes({0x48, 0x85, 0xD2});       // test rdx, rdx
    e.Jz(lErrInvalidEnt);
    e.EmitBytes({0x48, 0xC1, 0xE0, 0x04}); // shl rax, 4 (index * 0x10)
    e.EmitBytes({0x39, 0x4C, 0x02, 0x04}); // cmp dword ptr [rdx + rax + 0x04], ecx
    e.Jne(lErrInvalidEnt);

    // Dispatch op = dword ptr [rbx + 0x48]
    // cmp dword ptr [rbx + 0x48], 1 ; jne lCheckGold
    e.EmitBytes({0x83, 0x7B, 0x48, 0x01});
    e.Jne(lCheckGold);

    // ---- OP_GIVE_ITEM (1) ----
    // fnFindAsset(rcx=frame, rdx=itemGuid, r8=findAssetSlot)
    e.EmitBytes({0x48, 0x89, 0xF9});       // mov rcx, rdi
    e.EmitBytes({0x48, 0x8B, 0x53, 0x58}); // mov rdx, [rbx + 0x58]
    e.EmitBytes({0x4C, 0x8B, 0x43, 0x20}); // mov r8,  [rbx + 0x20]
    e.EmitBytes({0xFF, 0x53, 0x18});       // call qword ptr [rbx + 0x18]

    // mov [rbx + 0xB8], rax  (resolvedAssetPtr)
    e.EmitBytes({0x48, 0x89, 0x83});
    e.Emit32(0xB8);
    // test rax, rax ; jz lErrNotFound
    e.EmitBytes({0x48, 0x85, 0xC0});
    e.Jz(lErrNotFound);

    // Verify resolvedAssetPtr inherits Quantum.HeroItemData (matching AssetRef<HeroItemData>.Get
    // @ 0x180A0BFBD..0x180A0BFF3: Il2CppClass::typeHierarchyDepth +0x130, typeHierarchy +0xC8).
    e.EmitBytes({0x4C, 0x8B, 0x83});       // mov r8, qword ptr [rbx + 0xD8] (heroItemDataClass)
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, heroItemDataClass)));
    e.EmitBytes({0x4D, 0x85, 0xC0});       // test r8, r8
    e.Jz(lErrNotHeroItem);
    e.EmitBytes({0x48, 0x8B, 0x08});       // mov rcx, qword ptr [rax] (obj->klass)
    e.EmitBytes({0x48, 0x85, 0xC9});       // test rcx, rcx
    e.Jz(lErrNotHeroItem);
    e.EmitBytes({0x41, 0x0F, 0xB6, 0x90, 0x30, 0x01, 0x00, 0x00}); // movzx edx, byte ptr [r8 + 0x130]
    e.EmitBytes({0x85, 0xD2});             // test edx, edx
    e.Jz(lErrNotHeroItem);
    e.EmitBytes({0x38, 0x91, 0x30, 0x01, 0x00, 0x00}); // cmp byte ptr [rcx + 0x130], dl
    e.Jb(lErrNotHeroItem);
    e.EmitBytes({0x48, 0x8B, 0x89, 0xC8, 0x00, 0x00, 0x00}); // mov rcx, qword ptr [rcx + 0xC8]
    e.EmitBytes({0x48, 0x85, 0xC9});       // test rcx, rcx
    e.Jz(lErrNotHeroItem);
    e.EmitBytes({0x4C, 0x39, 0x44, 0xD1, 0xF8}); // cmp qword ptr [rcx + rdx*8 - 8], r8
    e.Jne(lErrNotHeroItem);

    // Verify AssetObject.Guid (+0x18) == itemGuid ([rbx + 0x58])
    e.EmitBytes({0x48, 0x8B, 0x48, 0x18}); // mov rcx, [rax + 0x18]
    e.EmitBytes({0x48, 0x3B, 0x4B, 0x58}); // cmp rcx, [rbx + 0x58]
    e.Jne(lErrGuid);

    // r9 = HeroItemData*
    e.EmitBytes({0x49, 0x89, 0xC1});       // mov r9, rax

    // Defense-in-depth: clamp count >= 1, and if HeroItemData.MaxItemsInStack ([r9 + 0x80]) <= 1,
    // clamp count to <= 50 to prevent multi-thousand single-frame CreateInto loops.
    e.EmitBytes({0x8B, 0x43, 0x4C});       // mov eax, [rbx + 0x4C] (count, zero-extended to rax)
    e.EmitBytes({0x85, 0xC0});             // test eax, eax
    e.Jg8(lCountPos);
    e.EmitBytes({0xB8, 0x01, 0x00, 0x00, 0x00}); // mov eax, 1
    e.Bind(lCountPos);
    e.EmitBytes({0x41, 0x83, 0xB9, 0x80, 0x00, 0x00, 0x00, 0x01}); // cmp dword ptr [r9 + 0x80], 1
    e.Jg8(lCountReady);
    e.EmitBytes({0x83, 0xF8, 0x32});       // cmp eax, 50
    e.Jle8(lCountReady);
    e.EmitBytes({0xB8, 0x32, 0x00, 0x00, 0x00}); // mov eax, 50
    e.Bind(lCountReady);
    e.EmitBytes({0x48, 0x89, 0x44, 0x24, 0x20}); // mov qword ptr [rsp + 0x20], rax

    // Defense-in-depth rarity clamp mirroring MaxSafeForcedRarity (Build 36823):
    //   - Pipes (WeaponType==39) -> 0 (White ONLY; empty T0/T1/T2 hits int 3 @ 0x1817F8318 on Rarity!=0!)
    //   - Non-Potential offhands (WeaponType 32/33/41) -> 0 (White safe fallback)
    //   - Rings (+0x4C != 0) & Quivers (+0x44 != 0) -> clamp Rarity >= 2 down to 1 (Magic)
    e.EmitBytes({0x80, 0x7B, 0x70, 0x00}); // cmp byte ptr [rbx + 0x70], 0 (createParams.HasValue)
    e.Jz8(lRarityOk);
    e.EmitBytes({0x80, 0x7B, 0x7E, 0x00}); // cmp byte ptr [rbx + 0x7E], 0 (createParams.Rarity)
    e.Jz8(lRarityOk);
    e.EmitBytes({0x41, 0x80, 0xB9, 0xB0, 0x00, 0x00, 0x00, 0x00}); // cmp byte ptr [r9 + 0xB0], 0 (IsUnique)
    e.Jne8(lRarityOk);
    e.EmitBytes({0x41, 0x8B, 0x41, 0x3C}); // mov eax, [r9 + 0x3C] (WeaponType)
    e.EmitBytes({0x83, 0xF8, 0x27}); e.Jz8(lClampRarityWhite); // 39 (Pipe)
    e.EmitBytes({0x83, 0xF8, 0x20}); e.Jz8(lClampRarityWhite); // 32 (Orb/frigidSkull)
    e.EmitBytes({0x83, 0xF8, 0x21}); e.Jz8(lClampRarityWhite); // 33 (Light/torch)
    e.EmitBytes({0x83, 0xF8, 0x29}); e.Jz8(lClampRarityWhite); // 41 (Offhand trinket)
    e.EmitBytes({0x80, 0x7B, 0x7E, 0x02}); // cmp byte ptr [rbx + 0x7E], 2
    e.Jb8(lRarityOk);
    e.EmitBytes({0x41, 0x83, 0x79, 0x4C, 0x00}); // cmp dword ptr [r9 + 0x4C], 0 (TrinketType != 0 -> Ring)
    e.Jne8(lClampRarityMagic);
    e.EmitBytes({0x41, 0x83, 0x79, 0x44, 0x00}); // cmp dword ptr [r9 + 0x44], 0 (QuiverType != 0 -> Quiver)
    e.Jne8(lClampRarityMagic);
    e.Jmp8(lRarityOk);
    e.Bind(lClampRarityWhite);
    e.EmitBytes({0xC6, 0x43, 0x7E, 0x00}); // mov byte ptr [rbx + 0x7E], 0 (White)
    e.Jmp8(lRarityOk);
    e.Bind(lClampRarityMagic);
    e.EmitBytes({0xC6, 0x43, 0x7E, 0x01}); // mov byte ptr [rbx + 0x7E], 1 (Magic)
    e.Bind(lRarityOk);

    // Call InventoryAPI.CreateInto(sret rcx=&transferStatus, rdx=frame, r8=heroEntity, r9=itemData,
    //                              [rsp+20]=count, [rsp+28]=source, [rsp+30]=fallback, [rsp+38]=flags,
    //                              [rsp+40]=&createParams, [rsp+48]=nullptr)
    e.EmitBytes({0x48, 0x8D, 0x8B});       // lea rcx, [rbx + 0xC0]
    e.Emit32(0xC0);
    e.EmitBytes({0x48, 0x89, 0xFA});       // mov rdx, rdi
    e.EmitBytes({0x4C, 0x8B, 0x43, 0x50}); // mov r8, [rbx + 0x50]

    e.EmitBytes({0x8B, 0x43, 0x60});       // mov eax, [rbx + 0x60] (itemSource, zero-extended to rax)
    e.EmitBytes({0x48, 0x89, 0x44, 0x24, 0x28}); // mov qword ptr [rsp + 0x28], rax
    e.EmitBytes({0x0F, 0xB6, 0x43, 0x64}); // movzx eax, byte ptr [rbx + 0x64] (fallback)
    e.EmitBytes({0x48, 0x89, 0x44, 0x24, 0x30}); // mov qword ptr [rsp + 0x30], rax
    e.EmitBytes({0x0F, 0xB6, 0x43, 0x65}); // movzx eax, byte ptr [rbx + 0x65] (flags)
    e.EmitBytes({0x48, 0x89, 0x44, 0x24, 0x38}); // mov qword ptr [rsp + 0x38], rax
    e.EmitBytes({0x48, 0x8D, 0x43, 0x70}); // lea rax, [rbx + 0x70] (&createParams)
    e.EmitBytes({0x48, 0x89, 0x44, 0x24, 0x40}); // mov qword ptr [rsp + 0x40], rax
    e.EmitBytes({0x48, 0xC7, 0x44, 0x24, 0x48, 0x00, 0x00, 0x00, 0x00}); // mov qword ptr [rsp+0x48], 0
    e.EmitBytes({0xFF, 0x53, 0x28});       // call qword ptr [rbx + 0x28] (fnCreateInto)

    e.Jmp(lOk);

    // lErrCancelled:
    e.Bind(lErrCancelled);
    e.Emit8(0xB8); e.Emit32(static_cast<uint32_t>(kSimResCancelled));
    e.Jmp(lSetResult);

    // lErrInvalidEnt:
    e.Bind(lErrInvalidEnt);
    e.Emit8(0xB8); e.Emit32(static_cast<uint32_t>(kSimResInvalidEnt));
    e.Jmp(lSetResult);

    // lErrNotFound:
    e.Bind(lErrNotFound);
    e.Emit8(0xB8); e.Emit32(static_cast<uint32_t>(kSimResAssetMiss));
    e.Jmp(lSetResult);

    // lErrNotHeroItem:
    e.Bind(lErrNotHeroItem);
    e.Emit8(0xB8); e.Emit32(static_cast<uint32_t>(kSimResNotHeroItem));
    e.Jmp(lSetResult);

    // lErrGuid:
    e.Bind(lErrGuid);
    e.Emit8(0xB8); e.Emit32(static_cast<uint32_t>(kSimResGuidMismatch));
    e.Jmp(lSetResult);

    // lCheckGold:
    e.Bind(lCheckGold);
    e.EmitBytes({0x83, 0x7B, 0x48, 0x02}); // cmp dword ptr [rbx + 0x48], 2
    e.Jne(lCheckShortcut);

    // ---- OP_GOLD (2) ----
    e.EmitBytes({0x8B, 0x43, 0x68});       // mov eax, [rbx + 0x68] (goldDelta)
    e.EmitBytes({0x85, 0xC0});             // test eax, eax
    e.Jz(lOk);
    e.Jg(lDoAddGold);

    // RemoveGold(rcx=frame, rdx=heroEntity, r8d=-goldDelta, r9=nullptr)
    e.EmitBytes({0x3D, 0x00, 0x00, 0x00, 0x80}); // cmp eax, INT32_MIN (guard neg overflow)
    e.Jz(lOk);
    e.EmitBytes({0xF7, 0xD8});             // neg eax
    e.EmitBytes({0x48, 0x89, 0xF9});       // mov rcx, rdi
    e.EmitBytes({0x48, 0x8B, 0x53, 0x50}); // mov rdx, [rbx + 0x50]
    e.EmitBytes({0x41, 0x89, 0xC0});       // mov r8d, eax
    e.EmitBytes({0x45, 0x31, 0xC9});       // xor r9d, r9d
    e.EmitBytes({0xFF, 0x53, 0x38});       // call qword ptr [rbx + 0x38] (fnRemoveGold)
    e.EmitBytes({0x89, 0x83}); e.Emit32(0xB4); // mov [rbx + 0xB4], eax
    e.Jmp(lOk);

    // lDoAddGold: AddGold(rcx=frame, rdx=heroEntity, r8d=goldDelta, r9d=goldSource,
    //                     [rsp+20]=suppressNotification, [rsp+28]=nullptr)
    e.Bind(lDoAddGold);
    e.EmitBytes({0x48, 0x89, 0xF9});       // mov rcx, rdi
    e.EmitBytes({0x48, 0x8B, 0x53, 0x50}); // mov rdx, [rbx + 0x50]
    e.EmitBytes({0x41, 0x89, 0xC0});       // mov r8d, eax
    e.EmitBytes({0x44, 0x8B, 0x4B, 0x6C}); // mov r9d, [rbx + 0x6C]
    e.EmitBytes({0x0F, 0xB6, 0x43, 0x66}); // movzx eax, byte ptr [rbx + 0x66]
    e.EmitBytes({0x48, 0x89, 0x44, 0x24, 0x20}); // mov [rsp + 0x20], rax
    e.EmitBytes({0x48, 0xC7, 0x44, 0x24, 0x28, 0x00, 0x00, 0x00, 0x00}); // mov qword ptr [rsp+0x28], 0
    e.EmitBytes({0xFF, 0x53, 0x30});       // call qword ptr [rbx + 0x30] (fnAddGold)
    e.EmitBytes({0x89, 0x83}); e.Emit32(0xB4); // mov [rbx + 0xB4], eax
    e.Jmp(lOk);

    // lCheckShortcut:
    e.Bind(lCheckShortcut);
    e.EmitBytes({0x83, 0x7B, 0x48, kSimOpTriggerShortcut});
    e.Jz(lValidateShortcut);
    e.EmitBytes({0x83, 0x7B, 0x48, kSimOpUntriggerShortcut});
    e.Jne(lCheckRecipe);

    // Both native methods take (Frame, Int64, Boolean). Require a live target,
    // including for Close, so a stale request cannot operate on unloaded save data.
    e.Bind(lValidateShortcut);
    e.EmitBytes({0x48, 0x8D, 0x8B});       // lea rcx, [rbx + shortcutChecks]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, shortcutChecks)));
    e.EmitBytes({0x48, 0x89, 0xFA});       // mov rdx, rdi
    e.Emit8(0xE8); e.EmitRel32Ref(lShortcutCheck);
    e.EmitBytes({0x85, 0xC0});             // test eax, eax
    e.Jz(lErrInvalidEnt);
    e.EmitBytes({0x4C, 0x8B, 0x93});       // mov r10, [rbx + fnShortcut]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, fnShortcut)));
    e.EmitBytes({0x4D, 0x85, 0xD2});       // test r10, r10
    e.Jz(lUnknownOp);
    e.EmitBytes({0x8B, 0x83});             // mov eax, dword ptr [rbx + 0x100] (index)
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, shortcutEntIndex)));
    e.EmitBytes({0x8B, 0x8B});             // mov ecx, dword ptr [rbx + 0x104] (version)
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, shortcutEntVersion)));
    e.EmitBytes({0x85, 0xC9});             // test ecx, ecx
    e.Jns(lErrInvalidEnt);                 // require kEntityActiveBit (bit 31) == 1
    e.EmitBytes({0x8B, 0x97});             // mov edx, dword ptr [rdi + 0x94] (_capacity)
    e.Emit32(static_cast<uint32_t>(kOffFrameCapacity));
    e.EmitBytes({0x85, 0xD2});             // test edx, edx
    e.Jle(lErrInvalidEnt);
    e.EmitBytes({0x39, 0xD0});             // cmp eax, edx
    e.Jae(lErrInvalidEnt);
    e.EmitBytes({0x48, 0x8B, 0x97});       // mov rdx, qword ptr [rdi + 0xA0] (_info)
    e.Emit32(static_cast<uint32_t>(kOffFrameInfo));
    e.EmitBytes({0x48, 0x85, 0xD2});       // test rdx, rdx
    e.Jz(lErrInvalidEnt);
    e.EmitBytes({0x48, 0xC1, 0xE0, 0x04}); // shl rax, 4 (index * 0x10)
    e.EmitBytes({0x39, 0x4C, 0x02, 0x04}); // cmp dword ptr [rdx + rax + 0x04], ecx
    e.Jne(lErrInvalidEnt);

    // rcx=frame, rdx=linkedEntityId, r8b=allowWhileTriggered, r9=MethodInfo
    e.EmitBytes({0x48, 0x89, 0xF9});       // mov rcx, rdi
    e.EmitBytes({0x48, 0x8B, 0x93});       // mov rdx, qword ptr [rbx + 0xF8]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, shortcutLinkedId)));
    e.EmitBytes({0x44, 0x0F, 0xB6, 0x83}); // movzx r8d, byte ptr [rbx + 0x108]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, shortcutAllowTriggered)));
    e.EmitBytes({0x4C, 0x8B, 0x8B});       // mov r9, qword ptr [rbx + 0xF0]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, miShortcut)));
    e.EmitBytes({0x41, 0xFF, 0xD2});        // call r10
    e.Jmp(lOk);

    // lCheckRecipe:
    e.Bind(lCheckRecipe);
    e.EmitBytes({0x83, 0x7B, 0x48, 0x04}); // cmp dword ptr [rbx + 0x48], 4 (kSimOpLearnRecipe)
    e.Jne(lCheckRestock);

    // ---- OP_LEARN_RECIPE (4) ----
    // Verify fnMarkItemKnown ([rbx + 0x110]) != 0
    e.EmitBytes({0x48, 0x8B, 0x83});
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, fnMarkItemKnown)));
    e.EmitBytes({0x48, 0x85, 0xC0});       // test rax, rax
    e.Jz(lUnknownOp);

    // Clamp batch count [rbx + 0x4C] to [0, kSimBridgeMaxRecipeBatch (64)]
    e.EmitBytes({0x44, 0x8B, 0x73, 0x4C}); // mov r14d, dword ptr [rbx + 0x4C]
    e.EmitBytes({0x45, 0x85, 0xF6});       // test r14d, r14d
    e.Jle8(lRecipeDone);
    e.EmitBytes({0x41, 0x83, 0xFE, static_cast<uint8_t>(kSimBridgeMaxRecipeBatch)}); // cmp r14d, 64
    e.Jle8(lRecipeCntOk);
    e.EmitBytes({0x41, 0xBE});
    e.Emit32(static_cast<uint32_t>(kSimBridgeMaxRecipeBatch)); // mov r14d, 64
    e.Bind(lRecipeCntOk);

    e.EmitBytes({0x45, 0x31, 0xFF});       // xor r15d, r15d (i = 0)
    e.Bind(lRecipeLoop);
    e.EmitBytes({0x45, 0x39, 0xF7});       // cmp r15d, r14d
    e.Jge8(lRecipeDone);

    // Load recipeGuids[i]; skip zero GUIDs safely.
    e.EmitBytes({0x4D, 0x63, 0xC7});       // movsxd r8, r15d
    e.EmitBytes({0x4E, 0x8B, 0x84, 0xC3}); // mov r8, qword ptr [rbx + r8*8 + 0x128]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, recipeGuids)));
    e.EmitBytes({0x4D, 0x85, 0xC0});       // test r8, r8
    e.Jz8(lRecipeNext);

    // Call RuntimeCharacterDataAPI::MarkItemKnown(rcx=frame, rdx=heroEntity, r8=itemGuid,
    //                                             r9b=recipeFlags, [rsp+0x20]=nullptr)
    e.EmitBytes({0x48, 0x89, 0xF9});       // mov rcx, rdi
    e.EmitBytes({0x48, 0x8B, 0x53, 0x50}); // mov rdx, qword ptr [rbx + 0x50]
    e.EmitBytes({0x44, 0x0F, 0xB6, 0x8B}); // movzx r9d, byte ptr [rbx + 0x118]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, recipeFlags)));
    e.EmitBytes({0x48, 0xC7, 0x44, 0x24, 0x20, 0x00, 0x00, 0x00, 0x00}); // mov qword ptr [rsp+0x20], 0
    e.EmitBytes({0xFF, 0x93});             // call qword ptr [rbx + 0x110]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, fnMarkItemKnown)));

    e.EmitBytes({0xFF, 0x83});             // inc dword ptr [rbx + 0x120] (recipeProcessedCount)
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, recipeProcessedCount)));
    e.EmitBytes({0x84, 0xC0});             // test al, al
    e.Jz8(lRecipeNext);
    e.EmitBytes({0xFF, 0x83});             // inc dword ptr [rbx + 0x11C] (recipeLearnedCount)
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, recipeLearnedCount)));

    e.Bind(lRecipeNext);
    e.EmitBytes({0x41, 0xFF, 0xC7});       // inc r15d
    e.Jmp8(lRecipeLoop);

    e.Bind(lRecipeDone);
    e.Jmp(lOk);

    // lCheckRestock:
    e.Bind(lCheckRestock);
    e.EmitBytes({0x83, 0x7B, 0x48, static_cast<uint8_t>(kSimOpForceRestockAllVendors)});
    e.Jne(lCheckUnlockCores);

    // ---- OP_FORCE_RESTOCK_ALL_VENDORS (6) ----
    // Calls Quantum.VendorAPI::ForceRestockAllVendorInventories(rcx=frame, rdx=MethodInfo*)
    e.EmitBytes({0x4C, 0x8B, 0x93}); // mov r10, qword ptr [rbx + fnForceRestockVendors]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, fnForceRestockVendors)));
    e.EmitBytes({0x48, 0x8B, 0x93}); // mov rdx, qword ptr [rbx + miForceRestockVendors]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, miForceRestockVendors)));
    e.Jmp(lCallFrameMi);

    // lCheckUnlockCores:
    e.Bind(lCheckUnlockCores);
    e.EmitBytes({0x83, 0x7B, 0x48, static_cast<uint8_t>(kSimOpUnlockAllCores)});
    e.Jne(lCheckResolveAssets);

    // ---- OP_UNLOCK_ALL_CORES (8) ----
    // Two modes controlled by mailbox.recipeFlags:
    //   recipeFlags == 1 (Enumerate + Resolve page):
    //     Calls SelectionAPI::GetAttributeCores(frame, mi) -> AssetRef<ModifierData>[], stores totalLen in
    //     recipeProcessedCount, and for up to 32 entries starting at mailbox.count writes pairs into recipeGuids[64]:
    //       recipeGuids[2*k + 0] = guid
    //       recipeGuids[2*k + 1] = Frame::FindAsset(frame, guid, findAssetSlot) (ModifierData*)
    //     Stores pairs written in recipeLearnedCount.
    //   recipeFlags == 0 (Filtered Unlock batch):
    //     Loops i = 0..min(mailbox.count, 64)-1 and calls AttributesAPI::TryUnlockCoreFromIchor(frame, hero, recipeGuids[i], mi).
    //     Counts non-zero GUIDs in recipeProcessedCount and successful calls in recipeLearnedCount.
    // Clear recipeLearnedCount / recipeProcessedCount (contiguous 8 bytes at +0x11C)
    e.EmitBytes({0x48, 0xC7, 0x83});
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, recipeLearnedCount)));
    e.Emit32(0);

    e.EmitBytes({0x83, 0xBB}); // cmp dword ptr [rbx + recipeFlags], 1
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, recipeFlags)));
    e.Emit8(0x01);
    e.Jz8(lCoreEnumMode);

    // Mode 0: Filtered unlock batch from recipeGuids[0..count-1]
    e.EmitBytes({0x48, 0x83, 0xBB});       // cmp qword ptr [rbx + fnTryUnlockCoreFromIchor], 0
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, fnTryUnlockCoreFromIchor)));
    e.Emit8(0x00);
    e.Jz(lUnknownOp);
    e.EmitBytes({0x44, 0x8B, 0x73, 0x4C}); // mov r14d, dword ptr [rbx + 0x4C] (count)
    e.EmitBytes({0x45, 0x85, 0xF6});       // test r14d, r14d
    e.Jle(lCoreDone);
    e.EmitBytes({0x41, 0x83, 0xFE, static_cast<uint8_t>(kSimBridgeMaxRecipeBatch)});
    e.Jle8(lCoreBatchCntOk);
    e.EmitBytes({0x41, 0xBE});
    e.Emit32(static_cast<uint32_t>(kSimBridgeMaxRecipeBatch));
    e.Bind(lCoreBatchCntOk);

    e.EmitBytes({0x45, 0x31, 0xFF});       // xor r15d, r15d (i = 0)
    e.Bind(lCoreLoop);
    e.EmitBytes({0x45, 0x39, 0xF7});       // cmp r15d, r14d
    e.EmitBytes({0x0F, 0x8D}); e.EmitRel32Ref(lCoreDone); // jge lCoreDone

    e.EmitBytes({0x4D, 0x63, 0xC7});       // movsxd r8, r15d
    e.EmitBytes({0x4E, 0x8B, 0x84, 0xC3}); // mov r8, qword ptr [rbx + r8*8 + recipeGuids]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, recipeGuids)));
    e.EmitBytes({0x4D, 0x85, 0xC0});       // test r8, r8
    e.Jz8(lCoreNext);
    e.EmitBytes({0xFF, 0x83});             // inc dword ptr [rbx + recipeProcessedCount]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, recipeProcessedCount)));

    e.EmitBytes({0x48, 0x89, 0xF9});       // mov rcx, rdi (Verified Frame*)
    e.EmitBytes({0x48, 0x8B, 0x53, 0x50}); // mov rdx, qword ptr [rbx + 0x50] (heroEntity)
    e.EmitBytes({0x4C, 0x8B, 0x8B});       // mov r9, qword ptr [rbx + miTryUnlockCoreFromIchor]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, miTryUnlockCoreFromIchor)));
    e.EmitBytes({0xFF, 0x93});             // call qword ptr [rbx + fnTryUnlockCoreFromIchor]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, fnTryUnlockCoreFromIchor)));
    e.EmitBytes({0x84, 0xC0});             // test al, al
    e.Jz8(lCoreNext);
    e.EmitBytes({0xFF, 0x83});             // inc dword ptr [rbx + recipeLearnedCount]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, recipeLearnedCount)));

    e.Bind(lCoreNext);
    e.EmitBytes({0x41, 0xFF, 0xC7});       // inc r15d
    e.Jmp8(lCoreLoop);

    // Mode 1: Enumerate + FindAsset page (up to 32 pairs starting at mailbox.count)
    e.Bind(lCoreEnumMode);
    e.EmitBytes({0x48, 0x8B, 0x83});       // mov rax, qword ptr [rbx + fnGetAttributeCores]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, fnGetAttributeCores)));
    e.EmitBytes({0x48, 0x85, 0xC0});       // test rax, rax
    e.Jz(lUnknownOp);
    e.EmitBytes({0x48, 0x83, 0x7B, 0x18, 0x00}); // cmp qword ptr [rbx + fnFindAsset], 0
    e.Jz(lUnknownOp);
    e.EmitBytes({0x48, 0x89, 0xF9});       // mov rcx, rdi
    e.EmitBytes({0x48, 0x8B, 0x93});       // mov rdx, qword ptr [rbx + miGetAttributeCores]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, miGetAttributeCores)));
    e.EmitBytes({0xFF, 0xD0});             // call rax
    e.EmitBytes({0x48, 0x85, 0xC0});       // test rax, rax
    e.Jz(lErrNotFound);

    e.EmitBytes({0x49, 0x89, 0xC6});       // mov r14, rax (Il2CppArray*)
    e.EmitBytes({0x41, 0x8B, 0x46, 0x18}); // mov eax, dword ptr [r14 + 0x18] (max_length)
    e.EmitBytes({0x85, 0xC0});             // test eax, eax
    e.Jle8(lCoreDone);
    e.Emit8(0x3D); e.Emit32(1024u);        // cmp eax, 1024
    e.Jle8(lCoreEnumCntOk);
    e.Emit8(0xB8); e.Emit32(1024u);        // mov eax, 1024
    e.Bind(lCoreEnumCntOk);
    e.EmitBytes({0x89, 0x83});             // mov dword ptr [rbx + recipeProcessedCount], eax (totalLen)
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, recipeProcessedCount)));

    e.EmitBytes({0x45, 0x31, 0xFF});       // xor r15d, r15d (k = 0..31)
    e.Bind(lCoreEnumLoop);
    e.EmitBytes({0x41, 0x83, 0xFF, 32});   // cmp r15d, 32
    e.Jge8(lCoreDone);
    e.EmitBytes({0x8B, 0x43, 0x4C});       // mov eax, dword ptr [rbx + 0x4C] (startIdx)
    e.EmitBytes({0x85, 0xC0});             // test eax, eax
    e.Js8(lCoreDone);
    e.EmitBytes({0x44, 0x01, 0xF8});       // add eax, r15d (idx = startIdx + k)
    e.EmitBytes({0x3B, 0x83});             // cmp eax, dword ptr [rbx + recipeProcessedCount]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, recipeProcessedCount)));
    e.Jae8(lCoreDone);

    // AssetRef<ModifierData>[] element stride is 0x20 (32B); AssetGuid is at +0x10 -> arr + idx*32 + 0x30.
    e.EmitBytes({0x48, 0x63, 0xC0});       // movsxd rax, eax
    e.EmitBytes({0x48, 0xC1, 0xE0, 0x05}); // shl rax, 5
    e.EmitBytes({0x49, 0x8B, 0x54, 0x06, 0x30}); // mov rdx, qword ptr [r14 + rax + 0x30] (guid)
    // Store guid at recipeGuids[2*k + 0], resolve ModifierData* (or 0) into recipeGuids[2*k + 1]
    e.EmitBytes({0x45, 0x89, 0xF8});       // mov r8d, r15d
    e.EmitBytes({0x49, 0xC1, 0xE0, 0x04}); // shl r8, 4 (k * 16 bytes = 2 qwords)
    e.EmitBytes({0x4A, 0x89, 0x94, 0x03}); // mov qword ptr [rbx + r8 + recipeGuids], rdx
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, recipeGuids)));
    e.EmitBytes({0x31, 0xC0});             // xor eax, eax (default ModifierData* = 0)
    e.EmitBytes({0x48, 0x85, 0xD2});       // test rdx, rdx
    e.Jz8(lCoreEnumStore);

    // Call fnFindAsset(rcx=rdi [Frame*], rdx=guid, r8=[rbx+0x20] findAssetSlot) -> ModifierData*
    e.EmitBytes({0x48, 0x89, 0xF9});       // mov rcx, rdi
    e.EmitBytes({0x4C, 0x8B, 0x43, 0x20}); // mov r8, qword ptr [rbx + 0x20]
    e.EmitBytes({0xFF, 0x53, 0x18});       // call qword ptr [rbx + 0x18]

    e.Bind(lCoreEnumStore);
    e.EmitBytes({0x45, 0x89, 0xF8});       // mov r8d, r15d
    e.EmitBytes({0x49, 0xC1, 0xE0, 0x04}); // shl r8, 4
    e.EmitBytes({0x4A, 0x89, 0x84, 0x03}); // mov qword ptr [rbx + r8 + recipeGuids + 8], rax
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, recipeGuids) + 8));
    e.EmitBytes({0xFF, 0x83});             // inc dword ptr [rbx + recipeLearnedCount]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, recipeLearnedCount)));
    e.EmitBytes({0x41, 0xFF, 0xC7});       // inc r15d
    e.Jmp8(lCoreEnumLoop);

    e.Bind(lCoreDone);
    e.Jmp(lOk);

    // lCheckResolveAssets:
    e.Bind(lCheckResolveAssets);
    e.EmitBytes({0x83, 0x7B, 0x48, static_cast<uint8_t>(kSimOpResolveAssets)});
    e.Jne8(lCheckLoadoutBatch);

    // ---- OP_RESOLVE_ASSETS (9) ----
    // Resolves recipeGuids[0..count-1] in place via Frame::FindAsset(frame, guid, findAssetSlot).
    e.EmitBytes({0x48, 0x83, 0x7B, 0x18, 0x00}); // cmp qword ptr [rbx + 0x18], 0
    e.Jz(lUnknownOp);
    e.EmitBytes({0x44, 0x8B, 0x73, 0x4C}); // mov r14d, dword ptr [rbx + 0x4C]
    e.EmitBytes({0x45, 0x85, 0xF6});       // test r14d, r14d
    e.Jle8(lResolveDone);
    e.EmitBytes({0x41, 0x83, 0xFE, static_cast<uint8_t>(kSimBridgeMaxRecipeBatch)});
    e.Jle8(lResolveCntOk);
    e.EmitBytes({0x41, 0xBE});
    e.Emit32(static_cast<uint32_t>(kSimBridgeMaxRecipeBatch));
    e.Bind(lResolveCntOk);

    e.EmitBytes({0x45, 0x31, 0xFF});       // xor r15d, r15d (i = 0)
    e.Bind(lResolveLoop);
    e.EmitBytes({0x45, 0x39, 0xF7});       // cmp r15d, r14d
    e.Jge8(lResolveDone);

    e.EmitBytes({0x4D, 0x63, 0xC7});       // movsxd r8, r15d
    e.EmitBytes({0x4A, 0x8B, 0x94, 0xC3}); // mov rdx, qword ptr [rbx + r8*8 + recipeGuids]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, recipeGuids)));
    e.EmitBytes({0x48, 0x85, 0xD2});       // test rdx, rdx
    e.Jz8(lResolveNext);

    e.EmitBytes({0x48, 0x89, 0xF9});       // mov rcx, rdi (Verified Frame*)
    e.EmitBytes({0x4C, 0x8B, 0x43, 0x20}); // mov r8, qword ptr [rbx + 0x20] (findAssetSlot)
    e.EmitBytes({0xFF, 0x53, 0x18});       // call qword ptr [rbx + 0x18] (fnFindAsset)
    e.EmitBytes({0x4D, 0x63, 0xC7});       // movsxd r8, r15d
    e.EmitBytes({0x4A, 0x89, 0x84, 0xC3}); // mov qword ptr [rbx + r8*8 + recipeGuids], rax
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, recipeGuids)));

    e.Bind(lResolveNext);
    e.EmitBytes({0x41, 0xFF, 0xC7});       // inc r15d
    e.Jmp8(lResolveLoop);

    e.Bind(lResolveDone);
    e.Jmp(lOk);

    // lCheckLoadoutBatch:
    e.Bind(lCheckLoadoutBatch);
    e.EmitBytes({0x83, 0x7B, 0x48, static_cast<uint8_t>(kSimOpLoadoutBatch)});
    e.Jne(lCheckCleanseWorld);

    // ---- OP_LOADOUT_BATCH (10) ----
    // Executes up to 8 whitelisted Quantum.*API calls packed into recipeGuids[64] (8 x 8 QWORDs):
    // [0]=fnIdx (0..7 -> loadoutFns[fnIdx]), [1..7]=a1..a7 (rcx=Frame*, rdx=a1, r8=a2, r9=a3, [rsp+0x20..0x38]=a4..a7).
    e.EmitBytes({0xC7, 0x83});
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, recipeProcessedCount)));
    e.Emit32(0);
    e.EmitBytes({0x44, 0x8B, 0x73, 0x4C}); // mov r14d, dword ptr [rbx + 0x4C]
    e.EmitBytes({0x45, 0x85, 0xF6});       // test r14d, r14d
    e.Jle8(lLoadoutDone);
    e.EmitBytes({0x41, 0x83, 0xFE, static_cast<uint8_t>(kSimBridgeMaxLoadoutOps)});
    e.Jle8(lLoadoutCntOk);
    e.EmitBytes({0x41, 0xBE});
    e.Emit32(static_cast<uint32_t>(kSimBridgeMaxLoadoutOps));
    e.Bind(lLoadoutCntOk);

    e.EmitBytes({0x45, 0x31, 0xFF});       // xor r15d, r15d (i = 0)
    e.Bind(lLoadoutLoop);
    e.EmitBytes({0x45, 0x39, 0xF7});       // cmp r15d, r14d
    e.Jge8(lLoadoutDone);

    e.EmitBytes({0x44, 0x89, 0xF8});       // mov eax, r15d
    e.EmitBytes({0x48, 0xC1, 0xE0, 0x06}); // shl rax, 6 (i * 64)
    e.EmitBytes({0x4C, 0x8D, 0x94, 0x03}); // lea r10, [rbx + rax + recipeGuids]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, recipeGuids)));
    e.EmitBytes({0x49, 0x8B, 0x02});       // mov rax, qword ptr [r10] (fnIdx)
    e.EmitBytes({0x48, 0x83, 0xF8, static_cast<uint8_t>(kSimBridgeMaxLoadoutFns)});
    e.Jae8(lLoadoutNext);
    e.EmitBytes({0x48, 0x8B, 0x84, 0xC3}); // mov rax, qword ptr [rbx + rax*8 + loadoutFns]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, loadoutFns)));
    e.EmitBytes({0x48, 0x85, 0xC0});       // test rax, rax
    e.Jz8(lLoadoutNext);

    // Copy a4..a7 ([r10+0x20..0x38]) -> [rsp+0x20..0x38] in a compact 4-iteration loop
    e.EmitBytes({0xB9, 0x04, 0x00, 0x00, 0x00});                   // mov ecx, 4
    e.EmitBytes({0x4D, 0x8B, 0x5C, 0xCA, 0x18});                   // mov r11, [r10 + rcx*8 + 0x18]
    e.EmitBytes({0x4C, 0x89, 0x5C, 0xCC, 0x18});                   // mov [rsp + rcx*8 + 0x18], r11
    e.EmitBytes({0xFF, 0xC9, 0x75, 0xF2});                         // dec ecx ; jnz -14
    e.EmitBytes({0x48, 0x89, 0xF9});                               // mov rcx, rdi (Verified Frame*)
    e.EmitBytes({0x49, 0x8B, 0x52, 0x08});                         // mov rdx, [r10 + 0x08] (a1)
    e.EmitBytes({0x4D, 0x8B, 0x42, 0x10});                         // mov r8,  [r10 + 0x10] (a2)
    e.EmitBytes({0x4D, 0x8B, 0x4A, 0x18});                         // mov r9,  [r10 + 0x18] (a3)
    e.EmitBytes({0xFF, 0xD0});                                     // call rax
    e.EmitBytes({0xFF, 0x83});             // inc dword ptr [rbx + recipeProcessedCount]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, recipeProcessedCount)));

    e.Bind(lLoadoutNext);
    e.EmitBytes({0x41, 0xFF, 0xC7});       // inc r15d
    e.Jmp8(lLoadoutLoop);

    e.Bind(lLoadoutDone);
    e.Jmp8(lOk);

    // lCheckCleanseWorld:
    e.Bind(lCheckCleanseWorld);
    e.EmitBytes({0x83, 0x7B, 0x48, static_cast<uint8_t>(kSimOpCleanseWorld)});
    e.Jne8(lUnknownOp);

    // ---- OP_CLEANSE_WORLD (11) ----
    // Calls Quantum.RunnableAreaAPI::CleanseWorld(Verified Frame*, MethodInfo*)
    e.EmitBytes({0x4C, 0x8B, 0x93}); // mov r10, qword ptr [rbx + fnCleanseWorld]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, fnCleanseWorld)));
    e.EmitBytes({0x48, 0x8B, 0x93}); // mov rdx, qword ptr [rbx + miCleanseWorld]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, miCleanseWorld)));

    // Shared 2-arg (Frame*, MethodInfo*) call tail for op 6 & op 11
    e.Bind(lCallFrameMi);
    e.EmitBytes({0x4D, 0x85, 0xD2}); // test r10, r10
    e.Jz8(lUnknownOp);
    e.EmitBytes({0x48, 0x89, 0xF9}); // mov rcx, rdi (Verified Frame*)
    e.EmitBytes({0x41, 0xFF, 0xD2}); // call r10
    e.Jmp8(lOk);

    // lUnknownOp:
    e.Bind(lUnknownOp);
    e.Emit8(0xB8); e.Emit32(static_cast<uint32_t>(kSimResUnknownOp));
    e.Jmp8(lSetResult);

    // lOk:
    e.Bind(lOk);
    e.Emit8(0xB8); e.Emit32(static_cast<uint32_t>(kSimResOk));

    // lSetResult:
    e.Bind(lSetResult);
    e.EmitBytes({0x89, 0x83}); e.Emit32(0xB0); // mov dword ptr [rbx + 0xB0], eax

    // lDone:
    e.Bind(lDone);
    e.EmitBytes({0x0F, 0xAE, 0xF8});       // sfence
    e.EmitBytes({0x44, 0x89, 0x6B, 0x44}); // mov dword ptr [rbx + 0x44], r13d (handledSeq = pendingSeq)

#ifdef NRFW_COOP_SYNC_PROTO
    e.Bind(lCoopPost);
    // If coopSync.enabled == 0, fall through to normal release + tail-call origUpdate.
    e.EmitBytes({0x83, 0xBB}); e.Emit32(coopSyncOff); e.Emit8(0);
    e.Jz8(lReleaseAndBail);
    // 1-shot startup self-test (runs once on first Verified frame, zero network send).
    e.EmitBytes({0x83, 0xBB}); e.Emit32(coopSyncOff + 4); e.Emit8(0); // selfTestState == 0?
    e.Jne8(lCoopAfterSelfTest);
    e.EmitBytes({0x48, 0x8D, 0x8B}); e.Emit32(coopSyncOff);
    e.EmitBytes({0x48, 0x89, 0xFA});
    e.Emit8(0xE8); e.EmitRel32Ref(lCoopSelfTest);
    e.Bind(lCoopAfterSelfTest);
    // Invoke origUpdate(this, frame, methodInfo) ONCE with inHookCount == 1 held.
    e.EmitBytes({0x48, 0x89, 0xF1});       // mov rcx, rsi
    e.EmitBytes({0x48, 0x89, 0xFA});       // mov rdx, rdi
    e.EmitBytes({0x4D, 0x89, 0xE0});       // mov r8,  r12
    e.EmitBytes({0xFF, 0x53, 0x10});       // call qword ptr [rbx + 0x10] (origUpdate)
    // Run RX dispatcher AFTER origUpdate returns (only when selfTestState == 1).
    e.EmitBytes({0x83, 0xBB}); e.Emit32(coopSyncOff + 4); e.Emit8(1);
    e.Jne8(lCoopAfterRx);
    e.EmitBytes({0x48, 0x8D, 0x8B}); e.Emit32(coopSyncOff);
    e.EmitBytes({0x48, 0x89, 0xFA});
    e.Emit8(0xE8); e.EmitRel32Ref(lCoopRx);
    e.Bind(lCoopAfterRx);
    e.EmitBytes({0xF0, 0xFF, 0x4B, 0x0C}); // lock dec dword ptr [rbx + 0x0C]
    e.EmitBytes({0x48, 0x81, 0xC4, 0x80, 0x00, 0x00, 0x00});
    e.EmitBytes({0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5D, 0x41, 0x5C, 0x5F, 0x5E, 0x5B});
    e.Emit8(0xC3);                         // ret
#endif

    // lReleaseAndBail:
    e.Bind(lReleaseAndBail);
    e.EmitBytes({0xF0, 0xFF, 0x4B, 0x0C}); // lock dec dword ptr [rbx + 0x0C] (inHookCount)

    // lBail: Restore original args & stack, then tail-call origUpdate
    e.Bind(lBail);
    e.EmitBytes({0x48, 0x89, 0xF1});       // mov rcx, rsi
    e.EmitBytes({0x48, 0x89, 0xFA});       // mov rdx, rdi
    e.EmitBytes({0x4D, 0x89, 0xE0});       // mov r8,  r12
    e.EmitBytes({0x48, 0x89, 0xD8});       // mov rax, rbx
    e.EmitBytes({0x48, 0x81, 0xC4, 0x80, 0x00, 0x00, 0x00}); // add rsp, 0x80
    e.EmitBytes({0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5D, 0x41, 0x5C, 0x5F, 0x5E, 0x5B}); // pop r15..r12, rdi, rsi, rbx
    e.EmitBytes({0xFF, 0x60, 0x10});       // jmp qword ptr [rax + 0x10]

    e.Bind(lToggleUpdate);
    e.code.insert(e.code.end(), NrfwToggleUpdate, NrfwToggleUpdateEnd);
    // The recovery table must immediately follow NrfwToggleUpdateEnd.
    recovery.Append(e);
    {
        const size_t qolBase = e.code.size();
        const size_t offWeightless = static_cast<size_t>(NrfwWeightlessUpdate - NrfwQolToggleUpdate);
        const size_t offMultipliers = static_cast<size_t>(NrfwMultiplierUpdate - NrfwQolToggleUpdate);
        e.Bind(lQolToggleUpdate);
        e.code.insert(e.code.end(), NrfwQolToggleUpdate, NrfwMultiplierUpdateEnd);
        // .LinstagibSite follows the shared QoL code. No writable mailbox
        // input can redirect the one-byte correction or change its contents.
        e.Emit64(damage.address);
        e.Emit64(damage.writeSelf);
        e.Emit64(damage.flushSelf);
        e.code.insert(e.code.end(), damage.original.begin(), damage.original.end());
        e.code.insert(e.code.end(), damage.enabled.begin(), damage.enabled.end());
        lWeightlessUpdate.bound = qolBase + offWeightless;
        for (size_t pos : lWeightlessUpdate.fixups) {
            const int32_t rel = static_cast<int32_t>(lWeightlessUpdate.bound) - static_cast<int32_t>(pos + 4);
            std::memcpy(e.code.data() + pos, &rel, 4);
        }
        lWeightlessUpdate.fixups.clear();
        lMultiplierUpdate.bound = qolBase + offMultipliers;
        for (size_t pos : lMultiplierUpdate.fixups) {
            const int32_t rel = static_cast<int32_t>(lMultiplierUpdate.bound) - static_cast<int32_t>(pos + 4);
            std::memcpy(e.code.data() + pos, &rel, 4);
        }
        lMultiplierUpdate.fixups.clear();
    }
    e.Bind(lShortcutCheck);
    e.code.insert(e.code.end(), NrfwShortcutCheck, NrfwShortcutCheckEnd);
#ifdef NRFW_COOP_SYNC_PROTO
    {
        const size_t base = e.code.size();
        const size_t offST = static_cast<size_t>(NrfwCoopSyncSelfTest - NrfwCoopSyncProtoStart);
        const size_t offTX = static_cast<size_t>(NrfwCoopSyncSend - NrfwCoopSyncProtoStart);
        const size_t offRX = static_cast<size_t>(NrfwCoopSyncRx - NrfwCoopSyncProtoStart);
        e.code.insert(e.code.end(), NrfwCoopSyncProtoStart, NrfwCoopSyncProtoEnd);
        lCoopSelfTest.bound = base + offST;
        for (size_t pos : lCoopSelfTest.fixups) {
            const int32_t rel = static_cast<int32_t>(lCoopSelfTest.bound) - static_cast<int32_t>(pos + 4);
            std::memcpy(e.code.data() + pos, &rel, 4);
        }
        lCoopSend.bound = base + offTX;
        for (size_t pos : lCoopSend.fixups) {
            const int32_t rel = static_cast<int32_t>(lCoopSend.bound) - static_cast<int32_t>(pos + 4);
            std::memcpy(e.code.data() + pos, &rel, 4);
        }
        lCoopRx.bound = base + offRX;
        for (size_t pos : lCoopRx.fixups) {
            const int32_t rel = static_cast<int32_t>(lCoopRx.bound) - static_cast<int32_t>(pos + 4);
            std::memcpy(e.code.data() + pos, &rel, 4);
        }
    }
#endif
    if (e.overflow) return {};
    return e.code;
}

std::wstring FormatCoinString(int32_t copperTotal, bool english) {
    const int32_t clamped = std::max(0, copperTotal);
    const int32_t g = clamped / 10000;
    const int32_t s = (clamped % 10000) / 100;
    const int32_t c = clamped % 100;
    if (english) {
        return std::to_wstring(g) + L"g " + std::to_wstring(s) + L"s " + std::to_wstring(c) + L"c";
    }
    return std::to_wstring(g) + L"金 " + std::to_wstring(s) + L"银 " + std::to_wstring(c) + L"铜";
}

const wchar_t* ShortcutKindFallbackZh(ShortcutKind kind) noexcept {
    switch (kind) {
        case ShortcutKind::KickdownLadder: return L"踢落梯子";
        case ShortcutKind::KickdownRope:   return L"踢落绳索";
        case ShortcutKind::Drawbridge:     return L"踢落吊桥";
        case ShortcutKind::OneWayDoor:     return L"单向捷径门";
        case ShortcutKind::GateLever:      return L"闸门拉杆";
        case ShortcutKind::BridgeLever:    return L"桥梁拉杆";
        case ShortcutKind::Trapdoor:       return L"活板门";
        case ShortcutKind::ElevatorLever:  return L"升降梯拉杆";
        case ShortcutKind::KeyLockedDoor:  return L"钥匙门";
        case ShortcutKind::PushCog:        return L"转动舵轮";
        case ShortcutKind::MechanismLever: return L"机关拉杆";
        case ShortcutKind::SpecialDoor:    return L"特殊门";
        default:                           return L"捷径机关";
    }
}

const wchar_t* ShortcutKindFallbackEn(ShortcutKind kind) noexcept {
    switch (kind) {
        case ShortcutKind::KickdownLadder: return L"Kick-down Ladder";
        case ShortcutKind::KickdownRope:   return L"Kick-down Rope";
        case ShortcutKind::Drawbridge:     return L"Drawbridge";
        case ShortcutKind::OneWayDoor:     return L"One-Way Shortcut Door";
        case ShortcutKind::GateLever:      return L"Gate Lever";
        case ShortcutKind::BridgeLever:    return L"Bridge Lever";
        case ShortcutKind::Trapdoor:       return L"Trapdoor";
        case ShortcutKind::ElevatorLever:  return L"Elevator Lever";
        case ShortcutKind::KeyLockedDoor:  return L"Key-Locked Door";
        case ShortcutKind::PushCog:        return L"Push-Cog Crank";
        case ShortcutKind::MechanismLever: return L"Mechanism Lever";
        case ShortcutKind::SpecialDoor:    return L"Special Door";
        default:                           return L"Shortcut";
    }
}

bool IsCoreShortcutKind(ShortcutKind kind) noexcept {
    switch (kind) {
        case ShortcutKind::KickdownLadder:
        case ShortcutKind::KickdownRope:
        case ShortcutKind::Drawbridge:
        case ShortcutKind::OneWayDoor:
        case ShortcutKind::GateLever:
        case ShortcutKind::BridgeLever:
        case ShortcutKind::Trapdoor:
            return true;
        default:
            return false;
    }
}

bool ReadManagedPointerList(
    const ProcessMemory& proc,
    uintptr_t storageHolderPtr,
    std::vector<uintptr_t>& outPtrs,
    int32_t maxCount) {
    outPtrs.clear();
    if (!ProcessMemory::IsValidUserAddress(storageHolderPtr)) {
        return false;
    }
    uintptr_t listPtr = 0;
    if (!proc.ReadPointer(storageHolderPtr + 0x10, listPtr) ||
        !ProcessMemory::IsValidUserAddress(listPtr)) {
        return false;
    }
    uintptr_t arrPtr = 0;
    int32_t count = 0;
    if (!proc.ReadPointer(listPtr + 0x10, arrPtr) ||
        !proc.Read<int32_t>(listPtr + 0x18, count) ||
        !ProcessMemory::IsValidUserAddress(arrPtr) ||
        count <= 0 || count > maxCount) {
        return false;
    }
    uint64_t arrLen = 0;
    if (!proc.Read<uint64_t>(arrPtr + kOffIl2CppArrLength, arrLen) || arrLen == 0) {
        return false;
    }
    if (static_cast<uint64_t>(count) > arrLen) return false;
    const size_t n = static_cast<size_t>(count);
    outPtrs.resize(n);
    uintptr_t current = 0;
    int32_t length = 0;
    if (!proc.ReadBytes(arrPtr + kOffIl2CppArrData, outPtrs.data(), n * sizeof(uintptr_t)) ||
        !proc.ReadPointer(storageHolderPtr + 0x10, current) || current != listPtr ||
        !proc.ReadPointer(listPtr + 0x10, current) || current != arrPtr ||
        !proc.Read(listPtr + 0x18, length) || length != count) {
        outPtrs.clear();
        return false;
    }
    return true;
}

std::wstring BaseNameOfPath(const std::wstring& fullPath) {
    const size_t pos = fullPath.find_last_of(L"\\/");
    if (pos == std::wstring::npos) {
        return fullPath;
    }
    return fullPath.substr(pos + 1);
}

bool ContainsAsciiIgnoreCase(const wchar_t* haystack, const wchar_t* asciiNeedle) noexcept {
    if (!haystack || !asciiNeedle || *asciiNeedle == L'\0') {
        return false;
    }
    const size_t needleLen = std::wcslen(asciiNeedle);
    for (const wchar_t* p = haystack; *p != L'\0'; ++p) {
        size_t i = 0;
        for (; i < needleLen; ++i) {
            wchar_t hc = p[i];
            if (hc == L'\0') {
                return false;
            }
            wchar_t nc = asciiNeedle[i];
            if (hc >= L'A' && hc <= L'Z') {
                hc = static_cast<wchar_t>(hc - L'A' + L'a');
            }
            if (nc >= L'A' && nc <= L'Z') {
                nc = static_cast<wchar_t>(nc - L'A' + L'a');
            }
            if (hc != nc) {
                break;
            }
        }
        if (i == needleLen) {
            return true;
        }
    }
    return false;
}

std::wstring QueryProcessImagePath(HANDLE h) {
    if (h == nullptr || h == INVALID_HANDLE_VALUE) {
        return {};
    }
    wchar_t pathBuf[1024]{};
    DWORD pathLen = static_cast<DWORD>(std::size(pathBuf));
    if (QueryFullProcessImageNameW(h, 0, pathBuf, &pathLen) && pathLen > 0) {
        const size_t safeLen = std::min<size_t>(static_cast<size_t>(pathLen), std::size(pathBuf) - 1);
        return std::wstring(pathBuf, safeLen);
    }
    return {};
}

bool QueryCurrentProcessElevated() noexcept {
    HANDLE rawToken = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &rawToken)) {
        return false;
    }
    ScopedHandle token(rawToken);
    TOKEN_ELEVATION elev{};
    DWORD cb = 0;
    if (!GetTokenInformation(token.h, TokenElevation, &elev, sizeof(elev), &cb)) {
        return false;
    }
    return elev.TokenIsElevated != 0;
}

bool EnableSeDebugPrivilege() noexcept {
    HANDLE rawToken = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &rawToken)) {
        return false;
    }
    ScopedHandle token(rawToken);
    LUID luid{};
    if (!LookupPrivilegeValueW(nullptr, SE_DEBUG_NAME, &luid)) {
        return false;
    }
    TOKEN_PRIVILEGES tp{};
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Luid = luid;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    SetLastError(ERROR_SUCCESS);
    if (!AdjustTokenPrivileges(token.h, FALSE, &tp, sizeof(tp), nullptr, nullptr)) {
        return false;
    }
    return GetLastError() == ERROR_SUCCESS;
}

int AttachErrorPriority(AttachError err) noexcept {
    switch (err) {
    case AttachError::HandleStripped:          return 4;
    case AttachError::OpenProcessAccessDenied: return 3;
    case AttachError::OpenProcessFailed:       return 2;
    case AttachError::SnapshotFailed:          return 1;
    default:                                   return 0;
    }
}

struct K32ModuleInfo {
    LPVOID lpBaseOfDll;
    DWORD SizeOfImage;
    LPVOID EntryPoint;
};
static_assert(sizeof(K32ModuleInfo) == 24, "K32ModuleInfo must match Win64 MODULEINFO");

using FnK32EnumProcessModulesEx = BOOL(WINAPI*)(HANDLE, HMODULE*, DWORD, LPDWORD, DWORD);
using FnK32GetModuleBaseNameW   = DWORD(WINAPI*)(HANDLE, HMODULE, LPWSTR, DWORD);
using FnK32GetModuleFileNameExW = DWORD(WINAPI*)(HANDLE, HMODULE, LPWSTR, DWORD);
using FnK32GetModuleInformation = BOOL(WINAPI*)(HANDLE, HMODULE, K32ModuleInfo*, DWORD);

struct K32PsapiFns {
    FnK32EnumProcessModulesEx enumModulesEx = nullptr;
    FnK32GetModuleBaseNameW getBaseNameW = nullptr;
    FnK32GetModuleFileNameExW getFileNameExW = nullptr;
    FnK32GetModuleInformation getModuleInfo = nullptr;
    bool ready = false;

    K32PsapiFns() noexcept {
        HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
        if (k32 == nullptr) {
            return;
        }
        enumModulesEx  = reinterpret_cast<FnK32EnumProcessModulesEx>(GetProcAddress(k32, "K32EnumProcessModulesEx"));
        getBaseNameW   = reinterpret_cast<FnK32GetModuleBaseNameW>(GetProcAddress(k32, "K32GetModuleBaseNameW"));
        getFileNameExW = reinterpret_cast<FnK32GetModuleFileNameExW>(GetProcAddress(k32, "K32GetModuleFileNameExW"));
        getModuleInfo  = reinterpret_cast<FnK32GetModuleInformation>(GetProcAddress(k32, "K32GetModuleInformation"));
        ready = (enumModulesEx != nullptr && getBaseNameW != nullptr && getModuleInfo != nullptr);
    }
};

bool EnumModulesViaK32(
    HANDLE queryHandle,
    const wchar_t* moduleName,
    ModuleInfo& out,
    DWORD& outErr) {
    outErr = ERROR_SUCCESS;
    if (queryHandle == nullptr || queryHandle == INVALID_HANDLE_VALUE || moduleName == nullptr) {
        outErr = ERROR_INVALID_HANDLE;
        return false;
    }
    static const K32PsapiFns kFns;
    if (!kFns.ready) {
        outErr = ERROR_PROC_NOT_FOUND;
        return false;
    }

    constexpr DWORD kListModulesAll = 0x03;
    std::vector<HMODULE> mods(512);
    DWORD cbNeeded = 0;
    bool enumerated = false;
    for (int attempt = 0; attempt < 3; ++attempt) {
        const DWORD cb = static_cast<DWORD>(mods.size() * sizeof(HMODULE));
        cbNeeded = 0;
        SetLastError(ERROR_SUCCESS);
        if (!kFns.enumModulesEx(queryHandle, mods.data(), cb, &cbNeeded, kListModulesAll)) {
            outErr = GetLastError();
            return false;
        }
        enumerated = true;
        if (cbNeeded <= cb) {
            break;
        }
        const size_t neededCount = std::min<size_t>(
            (static_cast<size_t>(cbNeeded) + sizeof(HMODULE) - 1) / sizeof(HMODULE),
            16384u);
        if (neededCount <= mods.size()) {
            break;
        }
        mods.resize(neededCount);
    }
    if (!enumerated) {
        outErr = ERROR_GEN_FAILURE;
        return false;
    }

    const size_t validBytes = std::min<size_t>(
        static_cast<size_t>(cbNeeded),
        mods.size() * sizeof(HMODULE));
    const size_t count = validBytes / sizeof(HMODULE);

    for (size_t i = 0; i < count; ++i) {
        wchar_t baseName[MAX_PATH]{};
        const DWORD nameLen = kFns.getBaseNameW(
            queryHandle,
            mods[i],
            baseName,
            static_cast<DWORD>(std::size(baseName)));
        if (nameLen == 0) {
            continue;
        }
        baseName[std::size(baseName) - 1] = L'\0';
        if (!EqualsIgnoreCase(baseName, moduleName)) {
            continue;
        }
        K32ModuleInfo mi{};
        if (!kFns.getModuleInfo(queryHandle, mods[i], &mi, sizeof(mi)) || mi.lpBaseOfDll == nullptr) {
            continue;
        }
        out.base = reinterpret_cast<uintptr_t>(mi.lpBaseOfDll);
        out.size = static_cast<uint32_t>(mi.SizeOfImage);
        if (kFns.getFileNameExW != nullptr) {
            wchar_t fullPath[MAX_PATH * 2]{};
            const DWORD pathLen = kFns.getFileNameExW(
                queryHandle,
                mods[i],
                fullPath,
                static_cast<DWORD>(std::size(fullPath)));
            if (pathLen > 0) {
                fullPath[std::size(fullPath) - 1] = L'\0';
                const size_t safeLen = std::min<size_t>(
                    static_cast<size_t>(pathLen),
                    std::size(fullPath) - 1);
                out.path.assign(fullPath, safeLen);
            }
        }
        outErr = ERROR_SUCCESS;
        return true;
    }

    outErr = ERROR_MOD_NOT_FOUND;
    return false;
}

bool GetModuleInfoForProcess(
    HANDLE hProc,
    uint32_t pid,
    const wchar_t* moduleName,
    ModuleInfo& out,
    uint32_t* outWin32Error = nullptr) {
    out = {};
    if (outWin32Error != nullptr) {
        *outWin32Error = ERROR_SUCCESS;
    }
    if (pid == 0 || moduleName == nullptr) {
        if (outWin32Error != nullptr) {
            *outWin32Error = ERROR_INVALID_PARAMETER;
        }
        return false;
    }

    // 1. Primary path: Toolhelp32 module snapshot with up to 4 retries on ERROR_BAD_LENGTH
    bool toolhelpEnumeratedOk = false;
    DWORD toolhelpErr = ERROR_SUCCESS;
    for (int attempt = 0; attempt < 4; ++attempt) {
        SetLastError(ERROR_SUCCESS);
        ScopedHandle snap(CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid));
        if (!snap.Valid()) {
            toolhelpErr = GetLastError();
            if (toolhelpErr == ERROR_BAD_LENGTH && attempt + 1 < 4) {
                Sleep(15);
                continue;
            }
            break;
        }

        MODULEENTRY32W me{};
        me.dwSize = sizeof(me);
        SetLastError(ERROR_SUCCESS);
        if (!Module32FirstW(snap.h, &me)) {
            toolhelpErr = GetLastError();
            if (toolhelpErr == ERROR_BAD_LENGTH && attempt + 1 < 4) {
                Sleep(15);
                continue;
            }
            break;
        }

        toolhelpEnumeratedOk = true;
        do {
            if (EqualsIgnoreCase(me.szModule, moduleName)) {
                out.base = reinterpret_cast<uintptr_t>(me.modBaseAddr);
                out.size = static_cast<uint32_t>(me.modBaseSize);
                out.path = me.szExePath;
                return true;
            }
        } while (Module32NextW(snap.h, &me));
        toolhelpErr = ERROR_MOD_NOT_FOUND;
        break;
    }

    if (toolhelpEnumeratedOk) {
        if (outWin32Error != nullptr) {
            *outWin32Error = ERROR_MOD_NOT_FOUND;
        }
        return false;
    }

    // 2. Fallback path: dynamically resolved K32EnumProcessModulesEx from kernel32.dll
    DWORD k32Err = ERROR_SUCCESS;
    if (hProc != nullptr && hProc != INVALID_HANDLE_VALUE) {
        if (EnumModulesViaK32(hProc, moduleName, out, k32Err)) {
            return true;
        }
        if (k32Err == ERROR_MOD_NOT_FOUND) {
            if (outWin32Error != nullptr) {
                *outWin32Error = ERROR_MOD_NOT_FOUND;
            }
            return false;
        }
    }

    if (hProc == nullptr || hProc == INVALID_HANDLE_VALUE || k32Err == ERROR_ACCESS_DENIED) {
        SetLastError(ERROR_SUCCESS);
        ScopedHandle tempQuery(OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid));
        if (tempQuery.Valid()) {
            if (EnumModulesViaK32(tempQuery.h, moduleName, out, k32Err)) {
                return true;
            }
            if (k32Err == ERROR_MOD_NOT_FOUND) {
                if (outWin32Error != nullptr) {
                    *outWin32Error = ERROR_MOD_NOT_FOUND;
                }
                return false;
            }
        } else {
            k32Err = GetLastError();
        }
    }

    if (outWin32Error != nullptr) {
        if (toolhelpErr == ERROR_ACCESS_DENIED && k32Err == ERROR_ACCESS_DENIED) {
            *outWin32Error = ERROR_ACCESS_DENIED;
        } else {
            *outWin32Error = (toolhelpErr != ERROR_SUCCESS) ? toolhelpErr : k32Err;
        }
    }
    return false;
}

enum class ReadProbeResult : uint8_t {
    ReadableMz = 0,
    AccessDenied = 1,
    OtherReadError = 2,
};

ReadProbeResult ProbePeHeaderRead(HANDLE hProc, uintptr_t moduleBase, DWORD& outErr) noexcept {
    outErr = ERROR_SUCCESS;
    if (hProc == nullptr || hProc == INVALID_HANDLE_VALUE || !ProcessMemory::IsValidUserAddress(moduleBase)) {
        outErr = ERROR_INVALID_ADDRESS;
        return ReadProbeResult::OtherReadError;
    }
    uint16_t mz = 0;
    SIZE_T bytesRead = 0;
    SetLastError(ERROR_SUCCESS);
    if (ReadProcessMemory(hProc, reinterpret_cast<LPCVOID>(moduleBase), &mz, sizeof(mz), &bytesRead) != FALSE &&
        bytesRead == sizeof(mz)) {
        return (mz == 0x5A4DU) ? ReadProbeResult::ReadableMz : ReadProbeResult::OtherReadError;
    }
    outErr = GetLastError();
    if (outErr == ERROR_ACCESS_DENIED) {
        return ReadProbeResult::AccessDenied;
    }
    return ReadProbeResult::OtherReadError;
}

struct UnityWindowDiscovery {
    bool unityWindowFound = false;
    std::wstring discoveredExeName;
    std::vector<DWORD> pids;
};

BOOL CALLBACK EnumUnityGameWindowsProc(HWND hwnd, LPARAM lParam) {
    auto* out = reinterpret_cast<UnityWindowDiscovery*>(lParam);
    if (out == nullptr) {
        return FALSE;
    }
    wchar_t cls[128]{};
    if (GetClassNameW(hwnd, cls, static_cast<int>(std::size(cls))) <= 0) {
        return TRUE;
    }
    if (!EqualsIgnoreCase(cls, L"UnityWndClass")) {
        return TRUE;
    }
    wchar_t title[512]{};
    const int titleLen = GetWindowTextW(hwnd, title, static_cast<int>(std::size(title)));
    if (titleLen <= 0 || !ContainsAsciiIgnoreCase(title, L"no rest for the wicked")) {
        return TRUE;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0 || pid == GetCurrentProcessId()) {
        return TRUE;
    }
    out->unityWindowFound = true;
    if (std::find(out->pids.begin(), out->pids.end(), pid) == out->pids.end()) {
        out->pids.push_back(pid);
    }
    if (out->discoveredExeName.empty()) {
        ScopedHandle qh(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid));
        if (qh.Valid()) {
            const std::wstring imgPath = QueryProcessImagePath(qh.h);
            if (!imgPath.empty()) {
                out->discoveredExeName = BaseNameOfPath(imgPath);
            }
        }
    }
    return TRUE;
}

} // namespace

// ============================================================================
// ProcessMemory (Pure external OpenProcess + Read/WriteProcessMemory)
// ============================================================================

bool ProcessMemory::EnsurePrivilegeState() {
    if (!privilegesInitialized_) {
        processElevated_ = QueryCurrentProcessElevated();
        seDebugEnabled_ = EnableSeDebugPrivilege();
        privilegesInitialized_ = true;
    } else if (processElevated_ && !seDebugEnabled_) {
        seDebugEnabled_ = EnableSeDebugPrivilege();
    }
    lastAttachDiag_.processElevated = processElevated_;
    lastAttachDiag_.seDebugEnabled = seDebugEnabled_;
    return seDebugEnabled_;
}

void ProcessMemory::ResetAttachDiagnostics() {
    EnsurePrivilegeState();
    lastAttachDiag_ = {};
    lastAttachDiag_.error = AttachError::ProcessNotFound;
    lastAttachDiag_.processElevated = processElevated_;
    lastAttachDiag_.seDebugEnabled = seDebugEnabled_;
}

void ProcessMemory::SetAttachDiagnostic(
    AttachError error,
    uint32_t win32Error,
    uint32_t blockedPid,
    std::wstring detailZh,
    std::wstring detailEn) {
    EnsurePrivilegeState();
    lastAttachDiag_.error = error;
    lastAttachDiag_.lastWin32Error = win32Error;
    lastAttachDiag_.blockedPid = blockedPid;
    lastAttachDiag_.processElevated = processElevated_;
    lastAttachDiag_.seDebugEnabled = seDebugEnabled_;
    lastAttachDiag_.detailZh = std::move(detailZh);
    lastAttachDiag_.detailEn = std::move(detailEn);
}

bool ProcessMemory::AttachByName(const wchar_t* processName) {
    Detach();
    EnsurePrivilegeState();

    AttachDiagnostics diag{};
    diag.error = AttachError::ProcessNotFound;
    diag.processElevated = processElevated_;
    diag.seDebugEnabled = seDebugEnabled_;

    if (processName == nullptr || *processName == L'\0') {
        lastAttachDiag_ = std::move(diag);
        return false;
    }

    // 1. Enumerate ALL matching PIDs via Toolhelp32 (retry up to 3x on transient failure)
    std::vector<DWORD> candidatePids;
    bool snapOk = false;
    DWORD snapErr = ERROR_SUCCESS;
    const DWORD selfPid = GetCurrentProcessId();

    for (int attempt = 0; attempt < 3; ++attempt) {
        candidatePids.clear();
        SetLastError(ERROR_SUCCESS);
        ScopedHandle snap(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
        if (!snap.Valid()) {
            snapErr = GetLastError();
            if (attempt + 1 < 3) {
                Sleep(15);
            }
            continue;
        }

        PROCESSENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        SetLastError(ERROR_SUCCESS);
        if (!Process32FirstW(snap.h, &entry)) {
            snapErr = GetLastError();
            if (attempt + 1 < 3) {
                Sleep(15);
            }
            continue;
        }

        snapOk = true;
        do {
            if (entry.th32ProcessID != 0 &&
                entry.th32ProcessID != selfPid &&
                EqualsIgnoreCase(entry.szExeFile, processName)) {
                if (std::find(candidatePids.begin(), candidatePids.end(), entry.th32ProcessID) == candidatePids.end()) {
                    candidatePids.push_back(entry.th32ProcessID);
                }
            }
        } while (Process32NextW(snap.h, &entry));
        break;
    }

    if (!snapOk) {
        diag.error = AttachError::SnapshotFailed;
        diag.lastWin32Error = snapErr;
        diag.detailZh = L"CreateToolhelp32Snapshot 连续重试失败 (Win32 E" + std::to_wstring(snapErr) + L")";
        diag.detailEn = L"CreateToolhelp32Snapshot failed after retries (Win32 E" + std::to_wstring(snapErr) + L")";
        lastAttachDiag_ = std::move(diag);
        return false;
    }

    // 2. Fallback discovery via EnumWindows when 0 exact executable matches were found
    bool requireGameAssembly = false;
    if (candidatePids.empty()) {
        UnityWindowDiscovery discovery{};
        EnumWindows(&EnumUnityGameWindowsProc, reinterpret_cast<LPARAM>(&discovery));
        diag.unityWindowFound = discovery.unityWindowFound;
        diag.discoveredExeName = discovery.discoveredExeName;
        if (!discovery.pids.empty()) {
            candidatePids = std::move(discovery.pids);
            requireGameAssembly = true;
        }
    } else {
        diag.discoveredExeName = processName;
    }

    diag.candidatePidCount = static_cast<uint32_t>(candidatePids.size());
    if (candidatePids.empty()) {
        diag.error = AttachError::ProcessNotFound;
        diag.detailZh = L"未找到运行中的 NoRestForTheWicked.exe 进程";
        diag.detailEn = L"No running NoRestForTheWicked.exe process found";
        lastAttachDiag_ = std::move(diag);
        return false;
    }

    // 3. Probe every candidate PID: skip dead zombies, prefer live PID with readable GameAssembly.dll
    AttachError bestErr = AttachError::None;
    DWORD bestWin32Err = ERROR_SUCCESS;
    DWORD bestBlockedPid = 0;
    auto recordError = [&](AttachError err, DWORD win32Err, DWORD pid) {
        if (AttachErrorPriority(err) > AttachErrorPriority(bestErr)) {
            bestErr = err;
            bestWin32Err = win32Err;
            bestBlockedPid = pid;
        }
    };

    ScopedHandle fallbackLiveHandle;
    DWORD fallbackLivePid = 0;
    uint32_t deadCandidateCount = 0;

    auto commitAttach = [&](ScopedHandle& handleToAdopt, DWORD targetPid) {
        moonknightVenompoolProcessHandle_ = handleToAdopt.Release();
        pid_ = targetPid;

        const std::wstring imgPath = QueryProcessImagePath(moonknightVenompoolProcessHandle_);
        if (!imgPath.empty()) {
            exeDir_ = DirectoryOfPath(imgPath);
            const std::wstring baseName = BaseNameOfPath(imgPath);
            if (!baseName.empty()) {
                diag.discoveredExeName = baseName;
            }
        }
        diag.error = AttachError::None;
        diag.lastWin32Error = 0;
        diag.blockedPid = 0;
        diag.detailZh = L"已附加到 PID " + std::to_wstring(targetPid);
        diag.detailEn = L"Attached to PID " + std::to_wstring(targetPid);
        lastAttachDiag_ = std::move(diag);
    };

    const DWORD primaryAccess = PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION |
                                PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE;
    const DWORD fallbackAccess = PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION |
                                 PROCESS_QUERY_INFORMATION | SYNCHRONIZE;

    for (const DWORD candPid : candidatePids) {
        SetLastError(ERROR_SUCCESS);
        HANDLE rawProc = OpenProcess(primaryAccess, FALSE, candPid);
        DWORD openErr = (rawProc == nullptr) ? GetLastError() : ERROR_SUCCESS;
        if (rawProc == nullptr) {
            SetLastError(ERROR_SUCCESS);
            rawProc = OpenProcess(fallbackAccess, FALSE, candPid);
            if (rawProc == nullptr) {
                const DWORD fallbackErr = GetLastError();
                if (openErr == ERROR_SUCCESS) {
                    openErr = fallbackErr;
                }
                if (openErr == ERROR_INVALID_PARAMETER) {
                    ++deadCandidateCount;
                } else if (openErr == ERROR_ACCESS_DENIED) {
                    recordError(AttachError::OpenProcessAccessDenied, openErr, candPid);
                } else {
                    recordError(AttachError::OpenProcessFailed, openErr, candPid);
                }
                continue;
            }
        }

        ScopedHandle procHandle(rawProc);

        // Liveness check via WaitForSingleObject (skips dead zombie PIDs cleanly)
        SetLastError(ERROR_SUCCESS);
        const DWORD waitRes = WaitForSingleObject(procHandle.h, 0);
        if (waitRes == WAIT_OBJECT_0) {
            ++deadCandidateCount;
            continue;
        }
        if (waitRes != WAIT_TIMEOUT) {
            const DWORD waitErr = GetLastError();
            if (waitErr == ERROR_ACCESS_DENIED) {
                recordError(AttachError::HandleStripped, waitErr, candPid);
                continue;
            }
            DWORD exitCode = 0;
            if (!GetExitCodeProcess(procHandle.h, &exitCode) || exitCode != STILL_ACTIVE) {
                ++deadCandidateCount;
                continue;
            }
        }

        // Probe GameAssembly.dll & read access
        ModuleInfo gaMod{};
        uint32_t modErr = ERROR_SUCCESS;
        if (GetModuleInfoForProcess(procHandle.h, candPid, kGameAssemblyName, gaMod, &modErr)) {
            DWORD readErr = ERROR_SUCCESS;
            const ReadProbeResult probe = ProbePeHeaderRead(procHandle.h, gaMod.base, readErr);
            if (probe == ReadProbeResult::ReadableMz) {
                commitAttach(procHandle, candPid);
                return true;
            }
            if (probe == ReadProbeResult::AccessDenied) {
                if (WaitForSingleObject(procHandle.h, 0) == WAIT_TIMEOUT) {
                    recordError(AttachError::HandleStripped, ERROR_ACCESS_DENIED, candPid);
                } else {
                    ++deadCandidateCount;
                }
                continue;
            }
            if (!requireGameAssembly && !fallbackLiveHandle.Valid()) {
                fallbackLiveHandle.Reset(procHandle.Release());
                fallbackLivePid = candPid;
            }
            continue;
        }

        if (modErr == ERROR_ACCESS_DENIED) {
            if (WaitForSingleObject(procHandle.h, 0) == WAIT_TIMEOUT) {
                recordError(AttachError::HandleStripped, ERROR_ACCESS_DENIED, candPid);
            } else {
                ++deadCandidateCount;
            }
            continue;
        }

        if (requireGameAssembly) {
            // Unity window fallback requires GameAssembly.dll to be loaded before attaching
            continue;
        }

        // Early game startup: GameAssembly.dll not loaded yet — check main exe MZ header if available
        ModuleInfo exeMod{};
        uint32_t exeModErr = ERROR_SUCCESS;
        if (GetModuleInfoForProcess(procHandle.h, candPid, processName, exeMod, &exeModErr)) {
            DWORD readErr = ERROR_SUCCESS;
            if (ProbePeHeaderRead(procHandle.h, exeMod.base, readErr) == ReadProbeResult::AccessDenied) {
                if (WaitForSingleObject(procHandle.h, 0) == WAIT_TIMEOUT) {
                    recordError(AttachError::HandleStripped, ERROR_ACCESS_DENIED, candPid);
                } else {
                    ++deadCandidateCount;
                }
                continue;
            }
        }

        if (!fallbackLiveHandle.Valid()) {
            fallbackLiveHandle.Reset(procHandle.Release());
            fallbackLivePid = candPid;
        }
    }

    if (fallbackLiveHandle.Valid()) {
        commitAttach(fallbackLiveHandle, fallbackLivePid);
        return true;
    }

    if (bestErr != AttachError::None) {
        diag.error = bestErr;
        diag.lastWin32Error = bestWin32Err;
        diag.blockedPid = bestBlockedPid;
        if (bestErr == AttachError::HandleStripped) {
            diag.detailZh = L"OpenProcess 成功但读取内存返回拒绝访问 (Win32 E" +
                            std::to_wstring(bestWin32Err) + L", PID " +
                            std::to_wstring(bestBlockedPid) +
                            L")；进程句柄权限可能已被杀毒软件/内核驱动拦截";
            diag.detailEn = L"OpenProcess succeeded but memory read returned Access Denied (Win32 E" +
                            std::to_wstring(bestWin32Err) + L", PID " +
                            std::to_wstring(bestBlockedPid) +
                            L"); handle rights were likely stripped by AV/kernel filter";
        } else if (bestErr == AttachError::OpenProcessAccessDenied) {
            if (!processElevated_) {
                diag.detailZh = L"OpenProcess 被拒绝 (Win32 E" + std::to_wstring(bestWin32Err) +
                                L", PID " + std::to_wstring(bestBlockedPid) +
                                L")；当前非管理员权限，请以管理员身份运行修改器";
                diag.detailEn = L"OpenProcess denied (Win32 E" + std::to_wstring(bestWin32Err) +
                                L", PID " + std::to_wstring(bestBlockedPid) +
                                L"); trainer is not elevated — run as Administrator";
            } else {
                diag.detailZh = L"已管理员运行但 OpenProcess 仍被拒绝 (Win32 E" +
                                std::to_wstring(bestWin32Err) + L", PID " +
                                std::to_wstring(bestBlockedPid) +
                                L")；可能被杀毒软件或反作弊拦截，请将修改器目录加入白名单";
                diag.detailEn = L"OpenProcess denied even as Admin (Win32 E" +
                                std::to_wstring(bestWin32Err) + L", PID " +
                                std::to_wstring(bestBlockedPid) +
                                L"); likely blocked by AV/anti-cheat — whitelist trainer folder";
            }
        } else {
            diag.detailZh = L"OpenProcess 失败 (Win32 E" + std::to_wstring(bestWin32Err) +
                            L", PID " + std::to_wstring(bestBlockedPid) + L")";
            diag.detailEn = L"OpenProcess failed (Win32 E" + std::to_wstring(bestWin32Err) +
                            L", PID " + std::to_wstring(bestBlockedPid) + L")";
        }
    } else {
        diag.error = AttachError::ProcessNotFound;
        if (diag.unityWindowFound && !diag.discoveredExeName.empty()) {
            diag.detailZh = L"未找到 NoRestForTheWicked.exe，但检测到 Unity 窗口进程: " +
                            diag.discoveredExeName + L"（未加载 GameAssembly.dll）";
            diag.detailEn = L"NoRestForTheWicked.exe not found, but detected Unity window process: " +
                            diag.discoveredExeName + L" (GameAssembly.dll not loaded)";
        } else if (deadCandidateCount > 0) {
            diag.detailZh = L"检测到 " + std::to_wstring(deadCandidateCount) +
                            L" 个已退出残留进程，等待存活的游戏进程";
            diag.detailEn = L"Found " + std::to_wstring(deadCandidateCount) +
                            L" exited/zombie process(es); waiting for a live game process";
        } else {
            diag.detailZh = L"未找到运行中的 NoRestForTheWicked.exe 进程";
            diag.detailEn = L"No running NoRestForTheWicked.exe process found";
        }
    }

    lastAttachDiag_ = std::move(diag);
    return false;
}

void ProcessMemory::Detach() {
    if (moonknightVenompoolProcessHandle_ != nullptr) {
        CloseHandle(moonknightVenompoolProcessHandle_);
        moonknightVenompoolProcessHandle_ = nullptr;
    }
    pid_ = 0;
    exeDir_.clear();
}

bool ProcessMemory::IsProcessAlive() const {
    if (moonknightVenompoolProcessHandle_ == nullptr) {
        return false;
    }
    const DWORD waitRes = WaitForSingleObject(moonknightVenompoolProcessHandle_, 0);
    if (waitRes == WAIT_TIMEOUT) {
        return true;
    }
    if (waitRes == WAIT_OBJECT_0) {
        return false;
    }
    DWORD exitCode = 0;
    if (!GetExitCodeProcess(moonknightVenompoolProcessHandle_, &exitCode)) {
        return false;
    }
    return exitCode == STILL_ACTIVE;
}

bool ProcessMemory::GetModuleInfo(const wchar_t* moduleName, ModuleInfo& out, uint32_t* outWin32Error) const {
    return GetModuleInfoForProcess(moonknightVenompoolProcessHandle_, pid_, moduleName, out, outWin32Error);
}

bool ProcessMemory::ReadBytes(uintptr_t address, void* buffer, size_t size) const {
    if (moonknightVenompoolProcessHandle_ == nullptr || buffer == nullptr || size == 0) {
        return false;
    }
    if (!IsValidUserAddress(address)) {
        return false;
    }
    if (address + size < address || !IsValidUserAddress(address + size - 1)) {
        return false;
    }
    SIZE_T bytesRead = 0;
    return ReadProcessMemory(
               moonknightVenompoolProcessHandle_,
               reinterpret_cast<LPCVOID>(address),
               buffer,
               size,
               &bytesRead) != FALSE &&
           bytesRead == size;
}

bool ProcessMemory::WriteBytes(uintptr_t address, const void* buffer, size_t size) const {
    if (moonknightVenompoolProcessHandle_ == nullptr || buffer == nullptr || size == 0) {
        return false;
    }
    if (!IsValidUserAddress(address)) {
        return false;
    }
    if (address + size < address || !IsValidUserAddress(address + size - 1)) {
        return false;
    }
    SIZE_T bytesWritten = 0;
    return WriteProcessMemory(
               moonknightVenompoolProcessHandle_,
               reinterpret_cast<LPVOID>(address),
               buffer,
               size,
               &bytesWritten) != FALSE &&
           bytesWritten == size;
}

// P1-3: Zero heap allocations for standard <= 256B C-strings during IL2CPP attach scan
bool ProcessMemory::ReadCString(uintptr_t address, std::string& out, size_t maxLen) const {
    out.clear();
    if (maxLen == 0 || !IsValidUserAddress(address)) {
        return false;
    }
    char stackBuf[256];
    std::vector<char> heapBuf;
    char* dst = stackBuf;
    if (maxLen > sizeof(stackBuf)) {
        heapBuf.resize(maxLen, '\0');
        dst = heapBuf.data();
    }

    size_t offset = 0;
    while (offset < maxLen) {
        const size_t chunk = std::min<size_t>(64, maxLen - offset);
        SIZE_T bytesRead = 0;
        if (!ReadProcessMemory(
                moonknightVenompoolProcessHandle_,
                reinterpret_cast<LPCVOID>(address + offset),
                dst + offset,
                chunk,
                &bytesRead) ||
            bytesRead == 0) {
            if (offset == 0) {
                return false;
            }
            break;
        }
        for (size_t i = 0; i < bytesRead; ++i) {
            if (dst[offset + i] == '\0') {
                out.assign(dst, offset + i);
                return true;
            }
        }
        offset += bytesRead;
    }
    out.assign(dst, offset);
    return !out.empty();
}

bool ProcessMemory::ReadModuleImage(const ModuleInfo& mod, std::vector<uint8_t>& out) const {
    out.clear();
    if (moonknightVenompoolProcessHandle_ == nullptr || mod.base == 0 || mod.size == 0) {
        return false;
    }
    out.resize(mod.size, 0);
    constexpr size_t kChunkSize = 0x10000;
    size_t anyRead = 0;
    for (size_t off = 0; off < mod.size; off += kChunkSize) {
        const size_t len = std::min<size_t>(kChunkSize, mod.size - off);
        SIZE_T bytesRead = 0;
        if (ReadProcessMemory(
                moonknightVenompoolProcessHandle_,
                reinterpret_cast<LPCVOID>(mod.base + off),
                out.data() + off,
                len,
                &bytesRead)) {
            anyRead += bytesRead;
        }
    }
    return anyRead > 0;
}

uintptr_t ProcessMemory::AllocRemoteMemory(size_t size, DWORD protect) const {
    if (moonknightVenompoolProcessHandle_ == nullptr || size == 0) {
        return 0;
    }
    void* mem = VirtualAllocEx(moonknightVenompoolProcessHandle_, nullptr, size, MEM_COMMIT | MEM_RESERVE, protect);
    return reinterpret_cast<uintptr_t>(mem);
}

bool ProcessMemory::FreeRemoteMemory(uintptr_t addr) const {
    if (moonknightVenompoolProcessHandle_ == nullptr || !IsValidUserAddress(addr)) {
        return false;
    }
    return VirtualFreeEx(moonknightVenompoolProcessHandle_, reinterpret_cast<LPVOID>(addr), 0, MEM_RELEASE) != FALSE;
}

bool ProcessMemory::ProtectRemoteMemory(uintptr_t addr, size_t size, DWORD newProtect, DWORD* oldProtect) const {
    if (moonknightVenompoolProcessHandle_ == nullptr || !IsValidUserAddress(addr) || size == 0) {
        return false;
    }
    DWORD dummyOld = 0;
    return VirtualProtectEx(
               moonknightVenompoolProcessHandle_,
               reinterpret_cast<LPVOID>(addr),
               size,
               newProtect,
               oldProtect != nullptr ? oldProtect : &dummyOld) != FALSE;
}

bool ProcessMemory::FlushRemoteInstructionCache(uintptr_t addr, size_t size) const {
    if (moonknightVenompoolProcessHandle_ == nullptr || !IsValidUserAddress(addr) || size == 0) {
        return false;
    }
    return FlushInstructionCache(moonknightVenompoolProcessHandle_, reinterpret_cast<LPCVOID>(addr), size) != FALSE;
}

// ============================================================================
// TrainerEngine::Impl
// ============================================================================

struct TrainerCommand {
    enum class Type {
        SetLevel,
        SetCerimCoreCurrency,
        AddCerimCoreCurrency,
        SetClassInsight,
        AddClassInsight,
        AddClassesInsight,
        UnlockClasses,
        TransformBagItem,
        EditBagItemStats,
        SetBagItemAffixes,
        SetBagItemRunes,
        SetBagItemGems,
        CustomizeGear,
        ForgeGodRoll,
        GiveItem,
        SetGold,
        AddGold,
        SetCrucibleCurrency,
        TriggerShortcut,
        UnlockAllScribeRecipes,
        ForceRestockAllVendors,
        UnlockAllCerimCores,
        RelocateFinley,
        TeleportToFinley,
        UnlockAllWhispers,
        TeleportToWhisper,
        FinishDanosProjects,
        CleansePestilence,
        SetTimeOfDayHour,
        SetClockPaused,
        SetWeather,
        SetWeatherPreset,
        SetWeatherEnabled,
        ApplyLoadout,
#ifdef NRFW_COOP_SYNC_PROTO
        CoopSyncPing,
#endif
    };

    Type type = Type::SetLevel;
    int32_t level = 1;
    int32_t classId = 0;
    int32_t value = 0;
    float floatVal = 0.0f;
    bool flag = false;
    std::vector<int32_t> classIds;
    WeatherSnapshot weatherReq{};

    TransformItemRequest transformReq{};
    EditItemStatsRequest statsReq{};
    EditItemAffixesRequest affixesReq{};
    EditItemRunesRequest runesReq{};
    EditItemGemsRequest gemsReq{};
    CustomizeGearRequest customizeReq{};
    GiveItemRequest giveReq{};
    LoadoutPreset loadoutReq{};

    uint64_t shortcutWorldId = 0;
    int32_t shortcutInstanceGuid = 0;
    int32_t shortcutEntIndex = -1;
    int32_t shortcutEntVersion = 0;
    ShortcutAction shortcutAction = ShortcutAction::Open;
};

struct TrainerEngine::Impl {
    mutable SRWLOCK snapshotLock = SRWLOCK_INIT;
    mutable CONDITION_VARIABLE snapshotCv = CONDITION_VARIABLE_INIT;
    std::atomic<uint64_t> snapshotSeq{0};
    LiveSnapshot snapshot{};

    SRWLOCK commandLock = SRWLOCK_INIT;
    std::deque<TrainerCommand> commandQueue;
    uint64_t writableRevision = 0; // protected by commandLock; zero closes admission
    uint64_t realmRevision = 0; // commandLock, solo-only operations
    WorldAccess admittedAccess = WorldAccess::Unavailable; // protected by commandLock
    uint64_t worldRevision = GetTickCount64(); // worker only
    WorldIdentity activeWorld{};
    struct FinleyLocation {
        FinleyState state = FinleyState::Unknown;
        const FinleySpotEntry* spot = nullptr; // static catalog, never a game pointer
    } finleyLocation{};
    ULONGLONG nextFinleyReadMs = 0;
    SharedWhisperList cachedWhispers;
    uint64_t cachedWhispersRev = 0;
    ULONGLONG nextWhispersReadMs = 0;
    std::atomic<bool> forceWhispersRefresh{false};
    WorldAccess activeAccess = WorldAccess::Unavailable;
    AccessMode activeAccessMode = AccessMode::Default;
    bool writeInvalidated = false; // sticky until the worker has discarded the entire batch
    bool unverifiedDuringWrite = false; // same solo binding, still abort this entire batch
    bool loadingDuringWrite = false;    // solo loading-pause failure during write refresh
    ActiveWorldContext loadingDuringWriteWorld{};

    std::atomic<bool> running{false};
    std::atomic<bool> stopRequested{false};
    std::atomic<bool> forceBagRefresh{true};
    std::atomic<bool> shortcutsScanEnabled{false};
    std::atomic<bool> forceShortcutRefresh{false};
    std::atomic<bool> manualShortcutRefresh{false};
    std::atomic<bool> shortcutsRefreshing{false};
    std::atomic<bool> englishUi{false};
    std::atomic<uint8_t> accessMode{static_cast<uint8_t>(AccessMode::Default)};
    std::atomic<bool> demoMode{false};
    ULONGLONG demoStartMs = 0;
    bool demoInitialized = false;
    LiveSnapshot demoSnap{};

    struct PendingGrantForge {
        bool active = false;
        uint64_t worldRevision = 0;
        int64_t targetGuid = 0;
        ULONGLONG deadlineMs = 0;
        std::vector<uint64_t> existingRefs;
        CustomizeGearRequest req{};
        void Clear() {
            active = false;
            worldRevision = 0;
            targetGuid = 0;
            deadlineMs = 0;
            existingRefs.clear();
            req = {};
        }
    } pendingGrantForge{};

    bool IsEnglish() const noexcept { return englishUi.load(); }
    const wchar_t* Tr(const wchar_t* zh, const wchar_t* en) const noexcept {
        return englishUi.load() ? en : zh;
    }

    // Toggle states requested by UI
    std::atomic<bool> lockHp{false};
    std::atomic<bool> lockStamina{false};
    std::atomic<bool> infiniteFocus{false};
    std::atomic<bool> invincible{false};
    std::atomic<bool> invisible{false};
    std::atomic<bool> infiniteDurability{false}; // F6: pure dual-frame refill (no native Hero debug flag)
    // Wave 2 safe restorable QoL toggles (NO F8/F9!)
    std::atomic<bool> qolInfinitePoise{false};
    std::atomic<bool> qolIgnoreItemReqs{false};
    std::atomic<bool> qolIgnoreTraitReqs{false};
    std::atomic<bool> qolKeepItemsOnDeath{false};
    std::atomic<bool> qolForceTornDrops{false};
    std::atomic<bool> qolLosslessFishing{false};
    std::atomic<bool> qolRareOnlyFishing{false};
    std::atomic<bool> qolInstagib{false};
    std::atomic<bool> qolWeightless{false};
    std::atomic<bool> qolSpeedMultEnabled{false};
    std::atomic<float> qolSpeedMultiplier{1.0f};
    std::atomic<bool> qolNoFallDamage{false};
    std::atomic<float> qolParryWindowMult{1.0f};
    std::atomic<int32_t> qolGatherDropMult{1};
    std::atomic<float> qolExpMult{1.0f};
    std::atomic<float> qolInsightMult{1.0f};

    struct GatherLootTarget {
        uintptr_t amountAddr = 0;
        int32_t origMin = 1;
        int32_t origMax = 1;
        int32_t lastMin = 1;
        int32_t lastMax = 1;
    };
    std::vector<GatherLootTarget> gatherLootTargets;
    std::unordered_set<int64_t> gatherLootResolvedSourceGuids;
    std::unordered_set<uintptr_t> gatherLootSeenAmtAddrs;
    bool gatherLootTargetsResolved = false; // true once all kResourceLootSourceCount sources resolved (or test fixture pre-populated)
    int32_t gatherLootAppliedMult = 1;
    size_t gatherLootDriftCursor = 0;
    ULONGLONG lastGatherLootResolveAttemptMs = 0;
    bool gatherLootOffsetsResolved = false;
    bool gatherLootOffsetWarned = false;
    bool gatherLootResolveWarned = false;
    uintptr_t clsSpecificItemLoot = 0;
    uintptr_t clsFilteredItemLoot = 0;
    uintptr_t clsGoldLoot = 0;
    int32_t offLootSourceEntries = 0x20;
    int32_t offLootEntryLoots = 0x38;
    int32_t offWeightLoot = 0x28;
    int32_t offLootProviderAmount = 0x10;
    int32_t offSpecificLootItem = 0x18;
    int32_t offFilteredLootFilter = 0x18;

    // Optional Plan B dynamic offsets & tracking for pre-rolled StaticPickup container scaling.
    // Never fatal to LootSourceData.Amount patching if absent on a future game build.
    bool staticPickupOffsetsResolved = false;
    bool staticPickupOffsetWarned = false;
    uintptr_t clsStaticPickupStaticInstanceData = 0;
    int32_t offStaticPickupLootSource = 0x58;         // managed class field (Quantum.LootSource struct)
    int32_t offLootSourceSources = 0x00;              // unboxed Quantum.LootSource.Sources (AssetRefLootSourceData[])
    int32_t offLootContainerRoll = 0x34;              // unboxed LootContainerComponent.Roll (int32)
    int32_t offRespawnLastDespawnRealTime = 0x08;     // unboxed RespawnableEntityComponent.LastDespawnRealTime (int64)
    int32_t offRespawnForcePending = 0x10;            // unboxed RespawnableEntityComponent.ForceRespawnPending (uint8)
    int32_t offLinkedDataIndexDyn = 0x08;             // unboxed LinkedEntityComponent.DataIndex (int32)
    int32_t offInvCompInventoryRefDyn = 0x18;         // unboxed InventoryComponent.InventoryRef (InventoryRef)

    struct ScaledPickupItem {
        EntityRef pickupEnt{};
        ItemRefHandle itemRef{};
        int64_t itemGuid = 0;
        uint16_t origCount = 1;
        uint16_t lastCount = 1;
        uint16_t maxStack = 99;
    };
    std::unordered_map<uint64_t, ScaledPickupItem> scaledPickupItems; // key = PackItemRefKey(itemRef)
    std::unordered_set<uint64_t> rolledWhileScaledPickups;            // key = PackEntityKey(pickupEnt)
    std::unordered_map<uintptr_t, bool> staticPickupWhitelistCache;
    int32_t lastPickupAppliedMult = 1;
    ULONGLONG lastPickupScaleScanMs = 0;
    bool gatherPickupSuppressInitialTransition = false;
    std::vector<uintptr_t> gatherLinkedObjsBuf;
    std::vector<uintptr_t> gatherLinkedBlkPtrsBuf;
    std::vector<uint8_t> gatherLinkedBlkRawBuf;
    std::vector<uint8_t> gatherPickupSlotBuf;

    bool attrCoreMetaOffsetsResolved = false;
    uintptr_t clsAttributeCoreMeta = 0;
    int32_t offModifierMeta = 0x38;
    int32_t offMetaCollectionList = 0x00;
    int32_t offCoreUnlockCost = 0x28;
    int32_t offCoreHideFromShop = 0x2C;
    int32_t offCoreUnlockIchor = 0x30;
    int32_t offCoreExtraConds = 0x38;

    struct ParryPatchTarget {
        uintptr_t startAddr = 0;
        uintptr_t endAddr = 0;
        int64_t origStart = 0;
        int64_t origEnd = 0;
    };
    std::vector<ParryPatchTarget> parryTargets;
    bool parryTargetsResolved = false;
    float parryAppliedMult = 1.0f;
    ULONGLONG lastParryResolveAttemptMs = 0;
    bool parryFieldOffsetsResolved = false;
    int32_t offParryTimelineData = 0xC8;
    int32_t offTimelineSections = 0x20;
    int32_t offSectionId = 0x10;
    int32_t offSectionStart = 0x18;
    int32_t offSectionEnd = 0x20;
    int32_t offParryPluginStart = 0x38;
    int32_t offParryPluginEnd = 0x40;
    int32_t offAttrPurchasedCores = -1;

    // Original _globals_ byte backup for clean restore on off/world-change/Stop()
    struct GlobalsByteBackup {
        bool saved = false;
        uint8_t origVer = 0;
        uint8_t origPred = 0;
        uintptr_t verGlobals = 0;
        uintptr_t predGlobals = 0;
    };
    GlobalsByteBackup bakIgnoreTraitReqs{};
    GlobalsByteBackup bakLosslessFishing{};
    GlobalsByteBackup bakRareOnlyFishing{};
    QolToggleBinding qolToggleBinding{};
    uint32_t publishedQolToggles = 0;
    WeightlessBinding weightlessBinding{};
    uint32_t publishedWeightless = 0;
    MultiplierBinding multipliersBinding{};
    uint32_t publishedMultipliers = 0;
    int64_t publishedExpMultFp = kFpOne;
    int64_t publishedInsightMultFp = kFpOne;
    uint16_t offHeroExpMultDyn = static_cast<uint16_t>(kOffHeroExpMultiplier);
    uint16_t offStatsInsightDyn = static_cast<uint16_t>(kOffStatsIncomingClassInsight);
    int32_t cachedActiveOutbreakCount = 0;
    ULONGLONG nextOutbreakReadMs = 0;
    int32_t offEnchDataType = -1;
    int32_t offSmallRefHeroRunes = -1;
    uint16_t offStatsEquippedWeightDyn = static_cast<uint16_t>(kOffStatsEquippedWeight);
    InventoryLayout itemLayout = kItems36880;
    uint16_t offStatsUpdateRequestedDyn = static_cast<uint16_t>(kOffStatsUpdateRequested);
    uint16_t offHeroLoadRatioDyn = static_cast<uint16_t>(kOffHeroLoadRatio);
    uint16_t offHeroMoveSpeedMultDyn = static_cast<uint16_t>(kOffHeroMoveSpeedMult);
    uint16_t offHeroWeightClassDyn = static_cast<uint16_t>(kOffHeroWeightClass);
    uint16_t offHeroFlagsDyn = static_cast<uint16_t>(kOffHeroFlags);
    uint16_t offHeroUtilityRuneSlotsDyn = static_cast<uint16_t>(kOffHeroUtilityRuneSlots);
    uint16_t offStaminaWeightRegenDyn = static_cast<uint16_t>(kOffStaminaWeightClassRegen);
    uint16_t offEquipLeftHandDyn = static_cast<uint16_t>(kOffEquipCurrentLeftHand);
    uint16_t offEquipRightHandDyn = static_cast<uint16_t>(kOffEquipCurrentRightHand);
    int32_t offAttrCoresDyn = 0;
    uint16_t offClassTraitsDyn = static_cast<uint16_t>(kOffClassTraits);
    uint16_t offRealmPrimeStatesDyn = static_cast<uint16_t>(kOffRealmPrimeStates);
    uint16_t offRealmSerializedStaticDataDyn = 0xF8;
    uint16_t offFrameStreamingSystemDyn = 0x228;
    uint16_t offStreamingLinkedLookupDyn = 0x58;
    uint16_t offWhisperCompUnlockedFeaturesDyn = 0x14;
    uint16_t offWhisperPersistUnlockedFeaturesDyn = 0x28;
    uint16_t offModifierCompListDyn = 0;
    bool hasModifierCompOffset = false;
    bool weightlessOffsetsResolved = false;
    uint32_t consecutiveTransientMisses = 0;
    static constexpr uint32_t kMaxTransientGraceTicks = 3;
    // Intent only. Never keep an old frame, write permission, queued command or F7 patch alive.
    struct PausedSoloControls {
        WorldIdentity world{};
        uint32_t controls = 0;
        QolToggles qol{};
        ULONGLONG expiresMs = 0;
    };
    static constexpr ULONGLONG kSoloResumeWindowMs = 30000;
    std::optional<PausedSoloControls> pausedSolo; // commandLock
    uintptr_t staggerCfgClass = 0;
    float cachedMaxPoise = 0.0f;
    bool staggerCfgTried = false;
    int32_t offFrameRuntimeConfigDyn = 0;
    bool runtimeCfgOffResolved = false;
    enum class CostRequest { None, Enable, Disable };
    std::atomic<CostRequest> costRequest{CostRequest::None};
    upgrade_costs::Guard upgradeGuard;
    struct UpgradeState {
        upgrade_costs::Changes changes;
        WorldIdentity world{};
        bool active = false;
        bool starting = false;
        bool available = false;
        bool unsupportedBuild = false;
        ULONGLONG lastProbe = 0;
    } upgrades;

    uintptr_t ownerWindow = 0;
    ToggleBinding toggleBinding{};
    bool toggleRequestPublished = false;
    bool toggleWarningShown = false;
    bool instagibWarningShown = false;
    bool pendingCopyCleanupArmed = false;
    ActiveWorldContext lastKnownWorld{};
    uint32_t confirmedControls = 0; // worker only, last local readback
    uint32_t unobservedControls = 0; // commandLock, re-enabled since worker sampled inputs

    static constexpr size_t kMaxDiagLogEntries = 512;
    struct DiagLogEntry {
        SYSTEMTIME ts{};
        ULONGLONG lastTickMs = 0;
        std::string category;
        std::string level;
        std::wstring message;
        uint32_t repeatCount = 1;
    };
    struct DiagRuntimeState {
        bool hasBridgeSnapshot = false;
        bool simBridgeInstalled = false;
        uintptr_t simRemoteBase = 0;
        uint32_t stubVersion = 0;
        uint32_t layoutTag = 0;
        uint32_t inHookCount = 0;
        uint32_t pendingSeq = 0;
        uint32_t handledSeq = 0;
        uint32_t cancelled = 0;
        uint32_t togglesRequested = 0;
        uint8_t togglesOwned[2]{};
        uint8_t togglesPendingCopy = 0;
        uint8_t upgradeActive = 0;
        uint32_t upgradeMask = 0;
        uint32_t qolRequested = 0;
        uint8_t qolOwned[2]{};
        uint32_t weightlessRequested = 0;
        uint8_t weightlessOwned[2]{};
        bool hasHeroFlags = false;
        uint8_t verHealthInf = 0, predHealthInf = 0;
        uint8_t verHealthPreventDeath = 0, predHealthPreventDeath = 0;
        uint8_t verStaminaInf = 0, predStaminaInf = 0;
        uint8_t verFocusInf = 0, predFocusInf = 0;
        uint8_t verSpecialState = 0, predSpecialState = 0;
        uint8_t verAiTargetable = 0, predAiTargetable = 0;
        bool hasWorld = false;
        WorldAccess access = WorldAccess::Unavailable;
        uintptr_t verifiedFrame = 0;
        uintptr_t predictedFrame = 0;
        bool toggleRequestPublished = false;
        uint32_t confirmedControls = 0;
        bool pendingCopyCleanupArmed = false;
        std::wstring lastBridgeDiag;
        std::wstring lastBindToggleDiag;
    };
    mutable SRWLOCK diagLogLock = SRWLOCK_INIT;
    std::deque<DiagLogEntry> diagLogEntries;
    DiagRuntimeState diagState{};
    ULONGLONG lastDiagStateUpdateMs = 0;
    bool lastDiagWorldInWorld = false;
    uint8_t lastDiagResolveFailureCode = 0;
    uint32_t lastDiagConfirmedMismatch = 0;
    uint32_t lastDiagResourceFlagMissing = 0;
    bool lastDiagRuntimeResolved = false;

    static const char* AccessModeName(AccessMode m) noexcept {
        switch (m) {
            case AccessMode::Default:  return "Default";
            case AccessMode::ReadOnly: return "ReadOnly";
            case AccessMode::RiskAll:  return "RiskAll";
        }
        return "Default";
    }

    AccessMode CurrentAccessMode() const noexcept {
        const uint8_t raw = accessMode.load(std::memory_order_acquire);
        if (raw == static_cast<uint8_t>(AccessMode::ReadOnly)) return AccessMode::ReadOnly;
        if (raw == static_cast<uint8_t>(AccessMode::RiskAll)) return AccessMode::RiskAll;
        return AccessMode::Default;
    }

    static constexpr bool EffectiveCanEditHero(WorldAccess access, AccessMode mode) noexcept {
        if (access == WorldAccess::Unavailable) return false;
        if (mode == AccessMode::ReadOnly) return false;
        if (mode == AccessMode::RiskAll) return true;
        return CanEditHero(access);
    }

    static constexpr bool EffectiveCanEditRealm(WorldAccess access, AccessMode mode) noexcept {
        if (access == WorldAccess::Unavailable) return false;
        if (mode == AccessMode::ReadOnly) return false;
        if (mode == AccessMode::RiskAll) return true;
        return access == WorldAccess::Local;
    }

    void SetAccessMode(AccessMode mode) {
        const uint8_t nextRaw = static_cast<uint8_t>(mode);
        const uint8_t prevRaw = accessMode.exchange(nextRaw, std::memory_order_acq_rel);
        if (prevRaw == nextRaw) return;
        const AccessMode prevMode = static_cast<AccessMode>(prevRaw);
        const char* prevName = AccessModeName(prevMode);
        const char* nextName = AccessModeName(mode);
        AppendDiag("ACCESS", "INFO",
                   L"AccessMode changed: " + std::wstring(prevName, prevName + std::strlen(prevName)) +
                   L" -> " + std::wstring(nextName, nextName + std::strlen(nextName)));
        bool revokeRealm = false;
        bool revokeHero = false;
        {
            SrwExclusiveLock guard(commandLock);
            CancelSoloResume();
            if (mode == AccessMode::ReadOnly) {
                writableRevision = realmRevision = 0;
                revokeRealm = revokeHero = true;
            } else if (mode == AccessMode::Default && prevMode == AccessMode::RiskAll &&
                       admittedAccess != WorldAccess::Local) {
                realmRevision = 0;
                revokeRealm = true;
                if (!CanEditHero(admittedAccess)) {
                    writableRevision = 0;
                    revokeHero = true;
                }
            }
        }
        {
            SrwExclusiveLock guard(snapshotLock);
            snapshot.accessMode = mode;
            snapshot.riskModeActive = (mode == AccessMode::RiskAll);
            snapshot.readOnlyForced = (mode == AccessMode::ReadOnly);
            if (revokeHero) {
                snapshot.writeAllowed = false;
            }
            if (revokeRealm) {
                snapshot.realmWriteAllowed = false;
                snapshot.isSoloRealm = false;
            }
            snapshotSeq.fetch_add(1, std::memory_order_release);
        }
        WakeAllConditionVariable(&snapshotCv);
        WakeWorker();
    }

    static const char* WorldAccessName(WorldAccess a) noexcept {
        switch (a) {
        case WorldAccess::Unavailable: return "Unavailable";
        case WorldAccess::Local: return "Local";
        case WorldAccess::Coop: return "Coop";
        case WorldAccess::Multiplayer: return "Multiplayer";
        case WorldAccess::Unverified: return "Unverified";
        }
        return "Unknown";
    }

    void AppendDiag(const char* category, const char* level, std::wstring message) noexcept {
        try {
            const char* safeCat = (category && category[0]) ? category : "GEN";
            const char* safeLvl = (level && level[0]) ? level : "INFO";
            std::wstring clean = SanitizeSingleLineW(std::move(message));
            SYSTEMTIME nowSt{};
            GetLocalTime(&nowSt);
            const ULONGLONG nowMs = GetTickCount64();
            SrwExclusiveLock guard(diagLogLock);
            if (!diagLogEntries.empty()) {
                auto& back = diagLogEntries.back();
                if (back.category == safeCat && back.level == safeLvl &&
                    back.message == clean && nowMs >= back.lastTickMs &&
                    (nowMs - back.lastTickMs) < 2000ULL) {
                    ++back.repeatCount;
                    back.lastTickMs = nowMs;
                    return;
                }
            }
            if (diagLogEntries.size() >= kMaxDiagLogEntries) {
                diagLogEntries.pop_front();
            }
            DiagLogEntry entry{};
            entry.ts = nowSt;
            entry.lastTickMs = nowMs;
            entry.category = safeCat;
            entry.level = safeLvl;
            entry.message = std::move(clean);
            entry.repeatCount = 1;
            diagLogEntries.push_back(std::move(entry));
        } catch (...) {
            // Never propagate exceptions from diagnostic logging.
        }
    }

    void SetBridgeDiag(std::wstring msg, const char* level = "WARN") noexcept {
        try {
            std::wstring clean = SanitizeSingleLineW(std::move(msg));
            {
                SrwExclusiveLock guard(diagLogLock);
                diagState.lastBridgeDiag = clean;
            }
            AppendDiag("BRIDGE", level, std::move(clean));
        } catch (...) {}
    }

    void SetBindToggleDiag(std::wstring msg, const char* level = "WARN") noexcept {
        try {
            std::wstring clean = SanitizeSingleLineW(std::move(msg));
            {
                SrwExclusiveLock guard(diagLogLock);
                diagState.lastBindToggleDiag = clean;
            }
            AppendDiag("TOGGLE", level, std::move(clean));
        } catch (...) {}
    }

    // Worker-thread only: caches bridge mailbox & hero flag readback for lock-free UI/HTTP export.
    void UpdateDiagRuntimeState(const ActiveWorldContext* world, const SimBridgeMailbox* mbOpt = nullptr) noexcept {
        try {
            DiagRuntimeState next{};
            {
                SrwSharedLock guard(diagLogLock);
                next.lastBridgeDiag = diagState.lastBridgeDiag;
                next.lastBindToggleDiag = diagState.lastBindToggleDiag;
            }
            next.simBridgeInstalled = simBridgeInstalled;
            next.simRemoteBase = simRemoteBase;
            next.toggleRequestPublished = toggleRequestPublished;
            next.confirmedControls = confirmedControls;
            next.pendingCopyCleanupArmed = pendingCopyCleanupArmed;

            SimBridgeMailbox mbBuf{};
            const SimBridgeMailbox* mb = mbOpt;
            if (!mb && simBridgeInstalled && ReadInstalledBridge(mbBuf)) {
                mb = &mbBuf;
            }
            if (mb) {
                next.hasBridgeSnapshot = true;
                next.stubVersion = mb->stubVersion;
                next.layoutTag = mb->layoutTag;
                next.inHookCount = mb->inHookCount;
                next.pendingSeq = mb->pendingSeq;
                next.handledSeq = mb->handledSeq;
                next.cancelled = mb->cancelled;
                next.togglesRequested = mb->toggles.requested;
                next.togglesOwned[0] = mb->toggles.owned[0];
                next.togglesOwned[1] = mb->toggles.owned[1];
                next.togglesPendingCopy = mb->toggles.pendingCopy;
                next.upgradeActive = mb->toggles.upgradeActive;
                next.upgradeMask = mb->toggles.upgradeMask;
                next.qolRequested = mb->qolToggles.requested;
                next.qolOwned[0] = mb->qolToggles.owned[0];
                next.qolOwned[1] = mb->qolToggles.owned[1];
                next.weightlessRequested = mb->weightless.requested;
                next.weightlessOwned[0] = mb->weightless.owned[0];
                next.weightlessOwned[1] = mb->weightless.owned[1];
            }

            if (world) {
                next.hasWorld = true;
                next.access = world->access;
                next.verifiedFrame = world->verifiedFrame;
                next.predictedFrame = world->predictedFrame;
                if (proc.IsAttached() && world->verEcs.heroValid && world->predEcs.heroValid) {
                    auto readByte = [&](const FrameEcsCache& ecs, int32_t compId, size_t off, uint8_t& out) {
                        const auto loc = GetHeroComponentLoc(proc, ecs, compId, off + 1);
                        return loc.Valid() && proc.Read(loc.addr + off, out);
                    };
                    bool ok = false;
                    ok |= readByte(world->verEcs, compIds.health, kOffHealthInfiniteEnabled, next.verHealthInf);
                    ok |= readByte(world->predEcs, compIds.health, kOffHealthInfiniteEnabled, next.predHealthInf);
                    ok |= readByte(world->verEcs, compIds.health, kOffHealthPreventDeath, next.verHealthPreventDeath);
                    ok |= readByte(world->predEcs, compIds.health, kOffHealthPreventDeath, next.predHealthPreventDeath);
                    ok |= readByte(world->verEcs, compIds.stamina, kOffStaminaInfiniteEnabled, next.verStaminaInf);
                    ok |= readByte(world->predEcs, compIds.stamina, kOffStaminaInfiniteEnabled, next.predStaminaInf);
                    ok |= readByte(world->verEcs, compIds.focus, kOffFocusInfiniteEnabled, next.verFocusInf);
                    ok |= readByte(world->predEcs, compIds.focus, kOffFocusInfiniteEnabled, next.predFocusInf);
                    ok |= readByte(world->verEcs, compIds.specialState, kOffSpecialStateFlags, next.verSpecialState);
                    ok |= readByte(world->predEcs, compIds.specialState, kOffSpecialStateFlags, next.predSpecialState);
                    ok |= readByte(world->verEcs, compIds.aiTargetable, kOffAiTargetableReasons, next.verAiTargetable);
                    ok |= readByte(world->predEcs, compIds.aiTargetable, kOffAiTargetableReasons, next.predAiTargetable);
                    next.hasHeroFlags = ok;
                }
            }
            {
                SrwExclusiveLock guard(diagLogLock);
                diagState = std::move(next);
            }
            lastDiagStateUpdateMs = GetTickCount64();
        } catch (...) {}
    }

    std::string BuildDiagnosticReportUtf8(const std::string& extraContextUtf8) const noexcept {
        try {
            LiveSnapshot snap{};
            {
                SrwSharedLock guard(snapshotLock);
                snap = snapshot;
            }
            DiagRuntimeState ds{};
            std::deque<DiagLogEntry> logs;
            {
                SrwSharedLock guard(diagLogLock);
                ds = diagState;
                logs = diagLogEntries;
            }
            const uint32_t reqCtrl = RequestedControls();

            SYSTEMTIME now{};
            GetLocalTime(&now);
            char tsBuf[64]{};
            std::snprintf(tsBuf, sizeof(tsBuf), "%04u-%02u-%02u %02u:%02u:%02u.%03u",
                          now.wYear, now.wMonth, now.wDay,
                          now.wHour, now.wMinute, now.wSecond, now.wMilliseconds);

            std::string out;
            out.reserve(8192);
            auto line = [&](const std::string& s) {
                out.append(s);
                out.append("\r\n");
            };
            char buf[512]{};

            line("=================================================================");
            line("NRFW Open Beta Trainer — Diagnostic Report");
            line("Author: MoonKnight (Venompool888 / venompool) — 100% Free / Non-Commercial");
            line("=================================================================");
            line("Version: " + WideToUtf8Diag(kTrainerVersion));
            line(std::string("Channel: ") + (kBuildIsDev ? "dev" : "release"));
            line("Commit: " + (kBuildGitSha[0] ? WideToUtf8Diag(kBuildGitSha) : std::string("unknown")));
            if (kBuildStampUtf8[0] != '\0') {
                line(std::string("Build: ") + kBuildStampUtf8);
            }
            line(std::string("Timestamp: ") + tsBuf);
            std::snprintf(buf, sizeof(buf), "Trainer PID: %lu | Elevated: %d | SeDebugPrivilege: %d",
                          static_cast<unsigned long>(GetCurrentProcessId()),
                          snap.processElevated ? 1 : 0,
                          snap.seDebugEnabled ? 1 : 0);
            line(buf);

            line("");
            line("[Session & World State]");
            std::snprintf(buf, sizeof(buf),
                          "connected=%d | pid=%u | inWorld=%d | access=%s | worldRevision=%llu",
                          snap.connected ? 1 : 0, snap.pid, snap.inWorld ? 1 : 0,
                          ds.hasWorld ? WorldAccessName(ds.access) : "Unknown",
                          static_cast<unsigned long long>(snap.worldRevision));
            line(buf);
            std::snprintf(buf, sizeof(buf),
                          "localPlayer=%d | playerCount=%d | rosterPending=%d | predictionLead=%s",
                          snap.localPlayer, snap.playerCount, snap.rosterPending ? 1 : 0,
                          snap.predictionLead.has_value() ? std::to_string(*snap.predictionLead).c_str() : "n/a");
            line(buf);
            std::snprintf(buf, sizeof(buf),
                          "writeAllowed=%d | realmWriteAllowed=%d | hasVerified=%d | hasPredicted=%d",
                          snap.writeAllowed ? 1 : 0, snap.realmWriteAllowed ? 1 : 0,
                          snap.hasVerifiedFrame ? 1 : 0, snap.hasPredictedFrame ? 1 : 0);
            line(buf);
            line("VerifiedFrame=" + FormatHex64(ds.verifiedFrame) +
                 " | PredictedFrame=" + FormatHex64(ds.predictedFrame));
            std::snprintf(buf, sizeof(buf),
                          "attachError=%s | lastAttachWin32Error=%u",
                          AttachErrorName(snap.attachError), snap.lastAttachWin32Error);
            line(buf);
            std::snprintf(buf, sizeof(buf),
                          "vitals: HP=%.1f/%.1f | Stamina=%.1f/%.1f | Focus=%.1f/%.1f",
                          snap.hp, snap.maxHp, snap.stamina, snap.maxStamina, snap.focus, snap.maxFocus);
            line(buf);

            line("");
            line("[Toggle & SimBridge Diagnostics]");
            std::snprintf(buf, sizeof(buf),
                          "requestedControls=0x%02X | confirmedControls=0x%02X | pendingToggleMask=0x%02X | toggleRevision=%llu | toggleRequestPublished=%d | pendingCopyCleanupArmed=%d",
                          reqCtrl, ds.confirmedControls, snap.pendingToggleMask,
                          static_cast<unsigned long long>(snap.toggleRevision),
                          ds.toggleRequestPublished ? 1 : 0,
                          ds.pendingCopyCleanupArmed ? 1 : 0);
            line(buf);
            std::snprintf(buf, sizeof(buf),
                          "F1(hp)=%d F2(stam)=%d F3(focus)=%d F4(inv)=%d F5(invis)=%d F6(dur)=%d F7(freeUpg)=%d(avail=%d,starting=%d,restore=%d)",
                          snap.lockHp ? 1 : 0, snap.lockStamina ? 1 : 0, snap.infiniteFocus ? 1 : 0,
                          snap.invincible ? 1 : 0, snap.invisible ? 1 : 0, snap.infiniteDurability ? 1 : 0,
                          snap.freeUpgrades ? 1 : 0, snap.freeUpgradesAvailable ? 1 : 0,
                          snap.freeUpgradesStarting ? 1 : 0, snap.freeUpgradesRestorePending ? 1 : 0);
            line(buf);
            const auto& q = snap.qol;
            std::snprintf(buf, sizeof(buf),
                          "QoL: poise=%d ignoreItem=%d ignoreTrait=%d keepItems=%d tornDrops=%d losslessFish=%d rareFish=%d instagib=%d weightless=%d speed=%d(%.2fx) noFall=%d parry=%.2fx",
                          q.infinitePoise ? 1 : 0, q.ignoreItemReqs ? 1 : 0, q.ignoreTraitReqs ? 1 : 0,
                          q.keepItemsOnDeath ? 1 : 0, q.forceTornDrops ? 1 : 0, q.losslessFishing ? 1 : 0,
                          q.rareOnlyFishing ? 1 : 0, q.instagib ? 1 : 0, q.weightless ? 1 : 0,
                          q.speedMultEnabled ? 1 : 0, q.speedMultiplier,
                          q.noFallDamage ? 1 : 0, q.parryWindowMultiplier);
            line(buf);
            line(std::string("simBridgeInstalled=") + (ds.simBridgeInstalled ? "1" : "0") +
                 " | simRemoteBase=" + FormatHex64(ds.simRemoteBase));
            if (!ds.lastBridgeDiag.empty()) {
                line("lastBridgeDiag: " + WideToUtf8Diag(ds.lastBridgeDiag));
            }
            if (!ds.lastBindToggleDiag.empty()) {
                line("lastBindToggleDiag: " + WideToUtf8Diag(ds.lastBindToggleDiag));
            }
            if (ds.hasBridgeSnapshot) {
                std::snprintf(buf, sizeof(buf),
                              "mailbox: stubVersion=%u | layoutTag=%s | inHookCount=%u | pendingSeq=%u | handledSeq=%u | cancelled=%u",
                              ds.stubVersion, FormatFourCc(ds.layoutTag).c_str(),
                              ds.inHookCount, ds.pendingSeq, ds.handledSeq, ds.cancelled);
                line(buf);
                std::snprintf(buf, sizeof(buf),
                              "mailbox.toggles: requested=%s | owned=[0x%02X, 0x%02X] | pendingCopy=0x%02X | upgradeActive=%u | upgradeMask=%s",
                              FormatHex32(ds.togglesRequested).c_str(),
                              ds.togglesOwned[0], ds.togglesOwned[1],
                              ds.togglesPendingCopy, ds.upgradeActive,
                              FormatHex32(ds.upgradeMask).c_str());
                line(buf);
                std::snprintf(buf, sizeof(buf),
                              "mailbox.qol: requested=%s | owned=[0x%02X, 0x%02X] | mailbox.weightless: requested=%s | owned=[0x%02X, 0x%02X]",
                              FormatHex32(ds.qolRequested).c_str(), ds.qolOwned[0], ds.qolOwned[1],
                              FormatHex32(ds.weightlessRequested).c_str(), ds.weightlessOwned[0], ds.weightlessOwned[1]);
                line(buf);
            } else {
                line("mailbox: <unavailable / not cached>");
            }
            if (ds.hasHeroFlags) {
                std::snprintf(buf, sizeof(buf),
                              "heroFlags(Ver/Pred): Health.infHp=%u/%u | Health.preventDeath=0x%02X/0x%02X | Stamina.inf=%u/%u | Focus.inf=%u/%u | SpecialState=0x%02X/0x%02X | AiTargetable=0x%02X/0x%02X",
                              ds.verHealthInf, ds.predHealthInf,
                              ds.verHealthPreventDeath, ds.predHealthPreventDeath,
                              ds.verStaminaInf, ds.predStaminaInf,
                              ds.verFocusInf, ds.predFocusInf,
                              ds.verSpecialState, ds.predSpecialState,
                              ds.verAiTargetable, ds.predAiTargetable);
                line(buf);
            } else {
                line("heroFlags(Ver/Pred): <unavailable>");
            }

            if (!extraContextUtf8.empty()) {
                line("");
                line("[Extra Context]");
                for (size_t pos = 0; pos < extraContextUtf8.size();) {
                    const size_t nl = extraContextUtf8.find('\n', pos);
                    std::string chunk = (nl == std::string::npos)
                        ? extraContextUtf8.substr(pos)
                        : extraContextUtf8.substr(pos, nl - pos);
                    if (!chunk.empty() && chunk.back() == '\r') {
                        chunk.pop_back();
                    }
                    line(chunk);
                    if (nl == std::string::npos) break;
                    pos = nl + 1;
                }
            }

            line("");
            std::snprintf(buf, sizeof(buf), "[Event Log (%zu entries)]", logs.size());
            line(buf);
            for (const auto& entry : logs) {
                char tbuf[32]{};
                std::snprintf(tbuf, sizeof(tbuf), "[%02u:%02u:%02u.%03u] ",
                              entry.ts.wHour, entry.ts.wMinute, entry.ts.wSecond, entry.ts.wMilliseconds);
                std::string row;
                row.reserve(160);
                row += tbuf;
                row += '[';
                row += entry.level;
                row += "] [";
                row += entry.category;
                row += "] ";
                row += WideToUtf8Diag(entry.message);
                if (entry.repeatCount > 1) {
                    char rbuf[24]{};
                    std::snprintf(rbuf, sizeof(rbuf), " (x%u)", entry.repeatCount);
                    row += rbuf;
                }
                line(row);
            }
            return out;
        } catch (...) {
            return "NRFW Open Beta Trainer — Diagnostic Report (internal formatting failure)\r\n";
        }
    }

    HANDLE threadHandle = nullptr;
    HANDLE wakeEvent = nullptr;

    ProcessMemory proc;
    ModuleInfo gameAssembly{};
    Il2CppResolver il2cpp;

    // Cached per-PID IL2CPP roots
    uintptr_t viewFrameClass = 0;
    uintptr_t localNetworkClass = 0;
    ULONGLONG lastNetworkLookupMs = 0;
    uintptr_t componentTypeIdClass = 0;
    int32_t offActiveViewFrame = 0x20;
    int32_t offViewFrameSessionHandler = 0x1B0;
    int32_t offViewFramePlayers = 0x70;
    int32_t offAttrCerimCoreCurrency = 0;
    int32_t minAttrCompStride = 0;
    bool attrFieldResolved = false;
    ULONGLONG lastAttrResolveAttemptMs = 0;
    ComponentIds compIds{};
    bool runtimeResolved = false;
    enum class RuntimeResolveStage : uint8_t {
        Pending = 0,
        Il2CppInit = 1,
        ViewFrameClass = 2,
        ComponentTypeIdClass = 3,
        ComponentIdsMap = 4,
    };
    RuntimeResolveStage lastResolveStage = RuntimeResolveStage::Pending;

    // Quantum simulation bridge (pure-external W^X vtable hook on CommandProcessingSystem.Update)
    struct SimBridgeTargets {
        UpgradeRecovery recovery{};
        instagib::Site instagibSite{};
        uintptr_t cmdSysClass = 0;
        uintptr_t invApiClass = 0;
        uintptr_t assetOptClass = 0;
        uintptr_t heroItemDataClass = 0;
        uintptr_t rcdaApiClass = 0;
        uintptr_t vtableSlotAddr = 0;
        uintptr_t origUpdate = 0;
        uintptr_t fnCreateInto = 0;
        uintptr_t fnAddGold = 0;
        uintptr_t fnRemoveGold = 0;
        uintptr_t fnMarkItemKnown = 0;
        uintptr_t findAssetSlot = 0;
        uintptr_t fnFindAsset = 0;
        uintptr_t triggerApiClass = 0;
        uintptr_t fnTriggerEntity = 0;
        uintptr_t miTriggerEntity = 0;
        uintptr_t fnUntriggerEntity = 0;
        uintptr_t miUntriggerEntity = 0;
        uintptr_t vendorApiClass = 0;
        uintptr_t fnForceRestockVendors = 0;
        uintptr_t miForceRestockVendors = 0;
        uintptr_t selectionApiClass = 0;
        uintptr_t attributesApiClass = 0;
        uintptr_t fnGetAttributeCores = 0;
        uintptr_t miGetAttributeCores = 0;
        uintptr_t fnTryUnlockCoreFromIchor = 0;
        uintptr_t miTryUnlockCoreFromIchor = 0;
        uintptr_t equipmentApiClass = 0;
        uintptr_t classApiClass = 0;
        uint64_t loadoutFns[kSimBridgeMaxLoadoutFns]{};
        uintptr_t runnableAreaApiClass = 0;
        uintptr_t fnCleanseWorld = 0;
        uintptr_t miCleanseWorld = 0;
        bool targetsResolved = false;
        bool shortcutReady = false;
        bool vendorRestockReady = false;
        bool coreUnlockReady = false;
        bool loadoutReady = false;
        bool cleanseWorldReady = false;
#ifdef NRFW_COOP_SYNC_PROTO
        uintptr_t moonCmdClass = 0;
        uintptr_t fnObjectNew = 0;
        uintptr_t fnMoonCmdCtor = 0;
        uintptr_t fnBitStreamReadUShort = 0;
        uintptr_t fnCheatCmdSerialize = 0;
        uintptr_t fnSendCommand = 0;
        uintptr_t fnGetCommandCount = 0;
        uintptr_t fnGetCommand = 0;
        bool coopSyncReady = false;
#endif
    } simTargets{};
#ifdef NRFW_COOP_SYNC_PROTO
    uint64_t coopSyncNonce = 1;
    uint64_t coopSyncLastWorldRev = 0;
    uint32_t coopSyncLastToggleMask = 0;
    SimBridgeMailbox::CoopSyncProto lastCoopSyncState{};
#endif
    uintptr_t simRemoteBase = 0;
    bool simBridgeInstalled = false;
    ULONGLONG lastSimBridgeAttemptMs = 0;

    // Reusable worker-thread scratch buffer for F6 60Hz inventory durability scans
    std::vector<uint8_t> durabilityScanBuf[2];

    // Cached per-game runtime item tables & O(1) refcounted bag snapshot
    RuntimeItemTables itemTables{};
    SharedBagList cachedBagItems{};
    int32_t cachedGold = 0;
    int32_t cachedCrucible = 0;
    bool cachedHasRecipeProgress = false;
    bool lastRecipeReadOk = false;
    int32_t cachedLearnedRecipes = 0;
    ULONGLONG lastRecipeReadMs = 0;
    std::atomic<bool> forceRecipeRefresh{true};
    std::atomic<bool> unlockRecipesInFlight{false};
    uint64_t lastBagHash = 0;
    uint64_t bagRevision = 0;
    uint32_t tickCounter = 0;

    // Phase 3: Nearby Shortcuts Radar cache & throttling
    std::unordered_map<uintptr_t, ShortcutStaticKind> staticClassKindCache;
    std::unordered_map<uintptr_t, ShortcutStaticKind> staticObjKindCache;
    std::unordered_map<uintptr_t, int64_t> entityDataGuidCache;
    std::vector<uintptr_t> shortcutLinkedObjsBuf;
    std::vector<uintptr_t> shortcutEntityDataObjsBuf;
    std::vector<uintptr_t> shortcutBlockPtrsBuf;
    std::vector<uint8_t> shortcutBlockRawBuf;
    struct ShortcutWorld {
        uintptr_t session = 0;
        uintptr_t game = 0;
        EntityRef hero{};
        bool operator==(const ShortcutWorld&) const = default;
    } shortcutWorld;
    uint64_t nextShortcutWorldId = GetTickCount64();
    std::atomic<uint64_t> shortcutWorldId{0};
    SharedShortcutList cachedShortcuts{};
    uint64_t lastShortcutsHash = 0;
    uint64_t shortcutsRevision = 0;
    uint64_t shortcutsScanSeq = 0;
    ULONGLONG lastShortcutScanMs = 0;
    ULONGLONG shortcutFollowUpRefreshMs = 0;

    uint64_t nextActionSeq = 0;
    ULONGLONG lastAttachAttemptMs = 0;
    ULONGLONG lastResolveAttemptMs = 0;
    ULONGLONG lastTablesAttemptMs = 0;

    Impl() {
        for (size_t i = 0; i < snapshot.classInsights.size(); ++i) {
            snapshot.classInsights[i].classId = static_cast<int32_t>(i);
        }
        proc.EnsurePrivilegeState();
        const auto& diag = proc.LastAttachDiagnostics();
        snapshot.attachError = AttachError::ProcessNotFound;
        snapshot.processElevated = diag.processElevated;
        snapshot.seDebugEnabled = diag.seDebugEnabled;
        snapshot.attachDiagnosticDetail = L"正在扫描游戏进程...";
    }

    ~Impl() {
        Stop();
    }

    bool Start(uintptr_t window) {
        if (running.load()) {
            return true;
        }
        ownerWindow = window;
        stopRequested.store(false);
        wakeEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (wakeEvent == nullptr) {
            return false;
        }
        running.store(true);
        threadHandle = CreateThread(nullptr, 0, &Impl::ThreadEntry, this, 0, nullptr);
        if (threadHandle == nullptr) {
            running.store(false);
            CloseHandle(wakeEvent);
            wakeEvent = nullptr;
            return false;
        }
        return true;
    }

    void RequestStop() {
        stopRequested.store(true);
        WakeWorker();
        WakeAllConditionVariable(&snapshotCv);
    }

    bool CanWork() const {
        DWORD pid = 0;
        return !stopRequested.load() && ownerWindow &&
               GetWindowThreadProcessId(reinterpret_cast<HWND>(ownerWindow), &pid) &&
               pid == GetCurrentProcessId();
    }

    void Stop() {
        if (!running.load() && threadHandle == nullptr) {
            return;
        }
        RequestStop();
        if (threadHandle != nullptr) {
            // Wait until the worker exits cleanly (worst-case tick is ~2s after stopRequested + wakeEvent).
            // Never close handles or destroy Impl while the worker thread may still touch it.
            WaitForSingleObject(threadHandle, INFINITE);
            CloseHandle(threadHandle);
            threadHandle = nullptr;
        }
        if (wakeEvent != nullptr) {
            CloseHandle(wakeEvent);
            wakeEvent = nullptr;
        }
        // Joining the worker and the UI's producers makes this the final
        // boundary for late events. Nothing queued during shutdown should
        // appear in the next session or the last snapshot.
        ownerWindow = 0;
        RestoreAllToggledFlags();
        demoInitialized = false;
        costRequest.store(CostRequest::None);
        unlockRecipesInFlight.store(false);
        pendingGrantForge.Clear();
        {
            SrwExclusiveLock guard(commandLock);
            writableRevision = realmRevision = 0;
            unobservedControls = 0;
            commandQueue.clear();
        }
        {
            SrwExclusiveLock guard(snapshotLock);
            snapshot = {};
            snapshotSeq.fetch_add(1, std::memory_order_release);
        }
        WakeAllConditionVariable(&snapshotCv);
        running.store(false);
    }

    void WakeWorker() const {
        if (wakeEvent != nullptr) {
            SetEvent(wakeEvent);
        }
    }

    const wchar_t* CannotEdit() const {
        return Tr(L"当前会话或本人角色已变化，请重新确认",
                  L"Session or local character changed. Check the current character.");
    }

    bool AcceptsEdits(uint64_t revision) const {
        return running.load() && !stopRequested.load() && revision != 0 && revision == writableRevision;
    }

    // commandLock serializes approval with session transitions and keeps a
    // mixed F-key/QoL request from applying its first half on a rejection.
    bool ApplyQolPatch(const QolPatch& patch, bool& changed) {
        SrwSharedLock guard(snapshotLock);
        const auto& q = snapshot.qol;
        if ((patch.infinitePoise.value_or(false) && !q.infinitePoiseAvailable) ||
            (patch.ignoreItemReqs.value_or(false) && !q.ignoreItemReqsAvailable) ||
            (patch.ignoreTraitReqs.value_or(false) && !q.ignoreTraitReqsAvailable) ||
            (patch.keepItemsOnDeath.value_or(false) && !q.keepItemsOnDeathAvailable) ||
            (patch.forceTornDrops.value_or(false) && !q.forceTornDropsAvailable) ||
            (patch.losslessFishing.value_or(false) && !q.losslessFishingAvailable) ||
            (patch.rareOnlyFishing.value_or(false) && !q.rareOnlyFishingAvailable) ||
            (patch.instagib.value_or(false) && !q.instagibAvailable) ||
            (patch.weightless.value_or(false) && !q.weightlessAvailable) ||
            (patch.noFallDamage.value_or(false) && !q.noFallDamageAvailable) ||
            (patch.speedMultEnabled.value_or(false) && !q.speedMultAvailable) ||
            (patch.speedMultiplier && (!q.speedMultAvailable || !std::isfinite(*patch.speedMultiplier))) ||
            (patch.parryWindowMultiplier && (!q.parryWindowAvailable || !std::isfinite(*patch.parryWindowMultiplier))) ||
            (patch.gatherDropMultiplier && !q.gatherDropAvailable) ||
            (patch.expMultiplier && (!q.expMultiplierAvailable || !std::isfinite(*patch.expMultiplier))) ||
            (patch.insightMultiplier && (!q.insightMultiplierAvailable || !std::isfinite(*patch.insightMultiplier)))) return false;
        auto set = [&](std::atomic<bool>& target, std::optional<bool> value) {
            if (value && target.exchange(*value) != *value) changed = true;
        };
        set(qolInfinitePoise, patch.infinitePoise);
        set(qolIgnoreItemReqs, patch.ignoreItemReqs);
        set(qolIgnoreTraitReqs, patch.ignoreTraitReqs);
        set(qolKeepItemsOnDeath, patch.keepItemsOnDeath);
        set(qolForceTornDrops, patch.forceTornDrops);
        set(qolLosslessFishing, patch.losslessFishing);
        set(qolRareOnlyFishing, patch.rareOnlyFishing);
        set(qolInstagib, patch.instagib);
        set(qolWeightless, patch.weightless);
        set(qolNoFallDamage, patch.noFallDamage);
        set(qolSpeedMultEnabled, patch.speedMultEnabled);
        if (patch.speedMultiplier) {
            const auto speed = std::clamp(*patch.speedMultiplier, 1.0f, 2.5f);
            if (qolSpeedMultiplier.exchange(speed) != speed) changed = true;
        }
        if (patch.parryWindowMultiplier) {
            float m = std::clamp(*patch.parryWindowMultiplier, 1.0f, 3.0f);
            if (m < 1.005f) m = 1.0f;
            if (qolParryWindowMult.exchange(m) != m) changed = true;
        }
        if (patch.gatherDropMultiplier) {
            const int32_t m = std::clamp(*patch.gatherDropMultiplier, kMinGatherDropMultiplier, kMaxGatherDropMultiplier);
            if (qolGatherDropMult.exchange(m) != m) changed = true;
        }
        if (patch.expMultiplier) {
            const float m = SnapProgressionMultiplier(*patch.expMultiplier);
            if (qolExpMult.exchange(m) != m) changed = true;
        }
        if (patch.insightMultiplier) {
            const float m = SnapProgressionMultiplier(*patch.insightMultiplier);
            if (qolInsightMult.exchange(m) != m) changed = true;
        }
        return true;
    }

    void CopyQolState(QolToggles& q) const {
        q.infinitePoise = qolInfinitePoise.load();
        q.ignoreItemReqs = qolIgnoreItemReqs.load();
        q.ignoreTraitReqs = qolIgnoreTraitReqs.load();
        q.keepItemsOnDeath = qolKeepItemsOnDeath.load();
        q.forceTornDrops = qolForceTornDrops.load();
        q.losslessFishing = qolLosslessFishing.load();
        q.rareOnlyFishing = qolRareOnlyFishing.load();
        q.instagib = qolInstagib.load();
        q.weightless = qolWeightless.load();
        q.noFallDamage = qolNoFallDamage.load();
        q.speedMultEnabled = qolSpeedMultEnabled.load();
        q.speedMultiplier = qolSpeedMultiplier.load();
        q.parryWindowMultiplier = std::clamp(qolParryWindowMult.load(), 1.0f, 3.0f);
        q.gatherDropMultiplier = std::clamp(qolGatherDropMult.load(), kMinGatherDropMultiplier, kMaxGatherDropMultiplier);
        q.expMultiplier = std::clamp(qolExpMult.load(), kMinExpMultiplier, kMaxExpMultiplier);
        q.insightMultiplier = std::clamp(qolInsightMult.load(), kMinInsightMultiplier, kMaxInsightMultiplier);
    }
    bool SetToggles(uint64_t revision, const TogglePatch& patch) {
        SrwExclusiveLock guard(commandLock);
        if (!AcceptsEdits(revision)) {
            AppendDiag("INPUT", "WARN", L"SetToggles rejected: revision=" + std::to_wstring(revision) +
                       L" != writableRevision=" + std::to_wstring(writableRevision));
            PublishActionFeedback(false, CannotEdit());
            return false;
        }
        if (patch.qol && patch.qol->HasRealmFields() && revision != realmRevision) {
            AppendDiag("INPUT", "WARN", L"SetToggles(qol) rejected: requires solo realm");
            PublishActionFeedback(false, Tr(L"额外开关仅限单人王国", L"Extra toggles require a solo realm."));
            return false;
        }
        if (patch.freeUpgrades && revision != realmRevision) {
            AppendDiag("INPUT", "WARN", L"SetToggles(freeUpgrades) rejected: requires solo realm");
            PublishActionFeedback(false, Tr(L"F7 会修改全局费用，仅限单人王国", L"F7 changes global costs. Solo realms only."));
            return false;
        }
        if (!patch.lockHp && !patch.lockStamina && !patch.infiniteFocus && !patch.invincible &&
            !patch.invisible && !patch.infiniteDurability && !patch.freeUpgrades &&
            !(patch.qol && patch.qol->HasAnyField())) return false;
        bool qolChanged = false;
        if (patch.qol && patch.qol->HasAnyField() &&
            ((patch.qol->HasRealmFields() && revision != realmRevision) || !ApplyQolPatch(*patch.qol, qolChanged))) {
            AppendDiag("INPUT", "WARN", L"SetToggles(qol) rejected: toggle unavailable in this session");
            PublishActionFeedback(false, Tr(L"当前王国暂不支持此开关", L"Toggle unavailable in this realm."));
            return false;
        }

        const uint32_t before = RequestedControls();
        if (patch.lockHp) lockHp = *patch.lockHp;
        if (patch.lockStamina) lockStamina = *patch.lockStamina;
        if (patch.infiniteFocus) infiniteFocus = *patch.infiniteFocus;
        if (patch.invincible) invincible = *patch.invincible;
        if (patch.invisible) invisible = *patch.invisible;
        if (patch.infiniteDurability) infiniteDurability = *patch.infiniteDurability;
        if (patch.freeUpgrades) costRequest.store(*patch.freeUpgrades ? CostRequest::Enable : CostRequest::Disable);
        const uint32_t requested = RequestedControls();
        if (qolChanged) PublishActionFeedback(true, Tr(L"已接收额外开关请求", L"Extra toggle request received."));
        if (before != requested || qolChanged) {
            // Publish intent before returning so a second input can cancel it
            // even while the worker is waiting for a command result.
            unobservedControls = (unobservedControls | ~before) & requested;
            {
                SrwExclusiveLock publish(snapshotLock);
                if (snapshot.worldRevision == revision) {
                    ++snapshot.toggleRevision;
                    CopyControlState(snapshot, requested, before & ~snapshot.pendingToggleMask);
                    if (qolChanged) CopyQolState(snapshot.qol);
                    snapshotSeq.fetch_add(1, std::memory_order_release);
                }
            }
            WakeAllConditionVariable(&snapshotCv);
        }
        WakeWorker();
        return true;
    }

    bool EnqueueCommand(uint64_t revision, TrainerCommand cmd) {
        SrwExclusiveLock guard(commandLock);
        if (!AcceptsEdits(revision)) {
            AppendDiag("INPUT", "WARN", L"EnqueueCommand rejected: type=" +
                       std::to_wstring(static_cast<int>(cmd.type)) +
                       L" rev=" + std::to_wstring(revision) +
                       L" writableRev=" + std::to_wstring(writableRevision));
            PublishActionFeedback(false, CannotEdit());
            return false;
        }
        if (cmd.type == TrainerCommand::Type::TriggerShortcut && revision != realmRevision) {
            AppendDiag("INPUT", "WARN", L"EnqueueCommand(TriggerShortcut) rejected: requires solo realm");
            PublishActionFeedback(false, Tr(L"机关会改变共享场景，仅限单人王国", L"World triggers require a solo realm."));
            return false;
        }
        if (cmd.type == TrainerCommand::Type::UnlockAllScribeRecipes &&
            unlockRecipesInFlight.exchange(true)) return false;
#ifdef NRFW_COOP_DIAGNOSTICS
        if (cmd.type == TrainerCommand::Type::GiveItem) {
            SrwExclusiveLock publish(snapshotLock);
            if (snapshot.coopAvailable && snapshot.worldRevision == revision) {
                ++snapshot.traceGiveRequests;
                snapshot.traceLastQuantity = cmd.giveReq.count;
                snapshotSeq.fetch_add(1, std::memory_order_release);
                WakeAllConditionVariable(&snapshotCv);
            }
        }
#endif
        commandQueue.push_back(std::move(cmd));
        WakeWorker();
        return true;
    }

    // Solo-realm-gated enqueue for Wave 2 world/Finley actions (also allowed in opt-in --demo mode).
    bool EnqueueWorldCommand(uint64_t revision, TrainerCommand cmd) {
        SrwExclusiveLock guard(commandLock);
        if (!running.load() || stopRequested.load()) {
            return false;
        }
        if (!AcceptsEdits(revision) || revision != realmRevision) {
            AppendDiag("INPUT", "WARN", L"EnqueueWorldCommand rejected: type=" +
                       std::to_wstring(static_cast<int>(cmd.type)) +
                       L" rev=" + std::to_wstring(revision) +
                       L" realmRev=" + std::to_wstring(realmRevision));
            PublishActionFeedback(false, Tr(L"世界与商人操作仅限已确认的单人王国",
                L"World and vendor actions require a verified solo realm."));
            return false;
        }
        commandQueue.push_back(std::move(cmd));
        WakeWorker();
        return true;
    }

    void PublishActionFeedback(bool success, std::wstring message) {
        {
            SrwExclusiveLock guard(snapshotLock);
            snapshot.lastActionSuccess = success;
            snapshot.lastActionMessage = std::move(message);
            snapshot.lastActionSeq = ++nextActionSeq;
            snapshotSeq.fetch_add(1, std::memory_order_release);
        }
        WakeAllConditionVariable(&snapshotCv);
    }

    static DWORD WINAPI ThreadEntry(LPVOID param) {
        auto* self = static_cast<Impl*>(param);
        self->WorkerLoop();
        return 0;
    }

    bool HasAnyActiveOrPendingToggle() const noexcept {
        // Recovery must keep ticking even if a new session is still loading.
        if (upgrades.starting || upgrades.changes.Pending() || costRequest.load() != CostRequest::None) return true;
        if (!EffectiveCanEditHero(activeAccess, activeAccessMode)) return false;
        return lockHp.load() || lockStamina.load() || infiniteFocus.load() ||
               invincible.load() || invisible.load() || infiniteDurability.load() ||
               qolInfinitePoise.load() || qolIgnoreItemReqs.load() || qolIgnoreTraitReqs.load() ||
               qolKeepItemsOnDeath.load() || qolForceTornDrops.load() || qolLosslessFishing.load() ||
               qolRareOnlyFishing.load() || qolInstagib.load() ||
               qolWeightless.load() || publishedWeightless != 0 ||
               qolParryWindowMult.load() > 1.005f || parryAppliedMult > 1.005f ||
               qolGatherDropMult.load() > 1 || gatherLootAppliedMult > 1 || !scaledPickupItems.empty() || !rolledWhileScaledPickups.empty() ||
               qolExpMult.load() > 1.0f || qolInsightMult.load() > 1.0f || publishedMultipliers != 0 ||
               bakIgnoreTraitReqs.saved || bakLosslessFishing.saved || bakRareOnlyFishing.saved ||
               publishedQolToggles != 0 || toggleRequestPublished;
    }

    static std::wstring FormatHexW(uint64_t v) {
        const std::string s = FormatHex64(v);
        return std::wstring(s.begin(), s.end());
    }

    static bool SameSoloCharacterSession(const WorldIdentity& a, const WorldIdentity& b) noexcept {
        return a.session == b.session &&
               a.quantum == b.quantum &&
               a.transport == b.transport &&
               a.realmType == b.realmType &&
               a.game == b.game &&
               a.handleId == b.handleId &&
               a.playerRef == b.playerRef &&
               a.characterRef != 0 &&
               a.characterRef == b.characterRef;
    }

    static std::wstring DescribeSoloIdentityDiff(const WorldIdentity& prev, const WorldIdentity& next) {
        std::wstring diff;
        auto add = [&](const wchar_t* tag) {
            if (!diff.empty()) diff += L",";
            diff += tag;
        };
        if (prev.session != next.session) add(L"session");
        if (prev.quantum != next.quantum) add(L"quantum");
        if (prev.transport != next.transport) add(L"transport");
        if (prev.realmType != next.realmType) add(L"realmType");
        if (prev.game != next.game) add(L"game");
        if (prev.handleId != next.handleId) add(L"handleId");
        if (prev.playerRef != next.playerRef) add(L"playerRef");
        if (prev.characterRef == 0 || prev.characterRef != next.characterRef) add(L"charRef");
        if (diff.empty() && prev.hero != next.hero) add(L"heroOnly");
        return diff.empty() ? L"none" : diff;
    }

    // Called with commandLock held. A cancelled pause must not leave the UI saying "paused".
    void CancelSoloResume(const wchar_t* reason = nullptr) {
        if (!pausedSolo) return;
        pausedSolo.reset();
        AppendDiag("WORLD", "INFO",
                   reason && reason[0]
                       ? (std::wstring(L"Solo toggle resume cancelled during loading: ") + reason)
                       : L"Solo toggle resume cancelled during loading");
        PublishActionFeedback(false, Tr(L"未能及时确认原单人会话，开关已关闭",
            L"Original solo session not confirmed. Toggles remain off."));
    }

    bool SameLoadingSession(const WorldIdentity& previous, const ActiveWorldContext& sample) const {
        if (sample.access == WorldAccess::Unverified) {
            // Both frames can be valid while scene unloading obscures the realm.
            // Compare every non-entity binding here; allow hero EntityRef recreation.
            // Only a subsequent Local SameSoloCharacterSession match may restore switches.
            WorldIdentity candidate = sample;
            candidate.realmType = previous.realmType;
            if (!candidate.transport) candidate.transport = previous.transport;
            return SameSoloCharacterSession(previous, candidate);
        }
        if (sample.access != WorldAccess::Unavailable) {
            return sample.access == WorldAccess::Local && SameSoloCharacterSession(previous, sample);
        }
        // Invalid frames can hide a change of session, local player or transport.
        // This partial check can veto a pause, never authorize a write or resume.
        if (previous.session != sample.session || previous.handleId != sample.handleId ||
            previous.game != sample.game || previous.quantum != sample.quantum ||
            (sample.characterRef && sample.characterRef != previous.characterRef)) return false;
        WorldIdentity probe = sample;
        if ((!probe.playerRef && !ReadLocalPlayerRef(probe.quantum, probe.playerRef)) ||
            probe.playerRef != previous.playerRef) return false;
        bool torn = false;
        const auto access = DetectAccess(probe, true, &torn);
        return torn || (access == WorldAccess::Unverified && (!probe.transport || probe.transport == previous.transport)) ||
                       (access == WorldAccess::Local && probe.realmType == previous.realmType &&
                        probe.transport == previous.transport);
    }

    void SetControlIntent(uint32_t mask, const QolToggles& q) {
        lockHp = (mask & 1u) != 0;
        lockStamina = (mask & 2u) != 0;
        infiniteFocus = (mask & 4u) != 0;
        invincible = (mask & 8u) != 0;
        invisible = (mask & 16u) != 0;
        infiniteDurability = (mask & 32u) != 0;
        unobservedControls = mask;
        qolInfinitePoise = q.infinitePoise;
        qolIgnoreItemReqs = q.ignoreItemReqs;
        qolIgnoreTraitReqs = q.ignoreTraitReqs;
        qolKeepItemsOnDeath = q.keepItemsOnDeath;
        qolForceTornDrops = q.forceTornDrops;
        qolLosslessFishing = q.losslessFishing;
        qolRareOnlyFishing = q.rareOnlyFishing;
        qolInstagib = q.instagib;
        qolWeightless = q.weightless;
        qolNoFallDamage = q.noFallDamage;
        qolSpeedMultEnabled = q.speedMultEnabled;
        qolSpeedMultiplier = q.speedMultiplier;
        qolParryWindowMult = q.parryWindowMultiplier;
        qolGatherDropMult = std::clamp(q.gatherDropMultiplier, kMinGatherDropMultiplier, kMaxGatherDropMultiplier);
        qolExpMult = std::clamp(q.expMultiplier, kMinExpMultiplier, kMaxExpMultiplier);
        qolInsightMult = std::clamp(q.insightMultiplier, kMinInsightMultiplier, kMaxInsightMultiplier);
    }

    void TransitionTo(const WorldIdentity& identity, WorldAccess access, const ActiveWorldContext* loading = nullptr) {
        const AccessMode mode = CurrentAccessMode();
        if (identity == activeWorld && access == activeAccess && mode == activeAccessMode) {
            if (access == WorldAccess::Unavailable || access == WorldAccess::Unverified) {
                bool cancelled = false;
                {
                    SrwExclusiveLock guard(commandLock);
                    if (pausedSolo) {
                        if (!loading) {
                            CancelSoloResume(L"loading context missing");
                            cancelled = true;
                        } else if (GetTickCount64() >= pausedSolo->expiresMs) {
                            CancelSoloResume(L"resume window expired");
                            cancelled = true;
                        } else if (!SameLoadingSession(pausedSolo->world, *loading)) {
                            CancelSoloResume(L"loading session mismatch");
                            cancelled = true;
                        }
                    }
                }
                if (cancelled) {
                    ClearGatherLootCache();
                }
            }
            return;
        }
        const std::string prevAcc = WorldAccessName(activeAccess);
        const std::string nextAcc = WorldAccessName(access);
        const std::string prevMode = AccessModeName(activeAccessMode);
        const std::string nextMode = AccessModeName(mode);
        AppendDiag("WORLD", "INFO",
                   L"TransitionTo: " + std::wstring(prevAcc.begin(), prevAcc.end()) +
                   L" -> " + std::wstring(nextAcc.begin(), nextAcc.end()) +
                   L" mode=" + std::wstring(prevMode.begin(), prevMode.end()) +
                   L"->" + std::wstring(nextMode.begin(), nextMode.end()) +
                   L" (rev " + std::to_wstring(worldRevision) + L" -> " + std::to_wstring(worldRevision + 1) +
                   L", pRef=" + std::to_wstring(identity.playerRef) +
                   L", realmType=" + std::to_wstring(identity.realmType) +
                   L", charRef=" + std::to_wstring(identity.characterRef) +
                   L", hero=" + std::to_wstring(identity.hero.index) + L":" + std::to_wstring(identity.hero.version) +
                   L", handleId=" + std::to_wstring(identity.handleId) +
                   L", session=" + FormatHexW(identity.session) +
                   L", quantum=" + FormatHexW(identity.quantum) +
                   L", game=" + FormatHexW(identity.game) +
                   L", transport=" + FormatHexW(identity.transport) + L")");
        // Close admission before releasing the previous world. A producer that
        // races this block either gets drained or fails the revision check.
        bool preservingSoloHeroRebind = false;
        bool pausedForSoloLoading = false;
        bool resumedSoloFromPause = false;
        {
            SrwExclusiveLock guard(commandLock);
            writableRevision = realmRevision = 0;
            admittedAccess = WorldAccess::Unavailable;
            costRequest.store(CostRequest::None);
            const bool togglesOn = RequestedControls() != 0 ||
                qolInfinitePoise || qolIgnoreItemReqs || qolIgnoreTraitReqs ||
                qolKeepItemsOnDeath || qolForceTornDrops || qolLosslessFishing ||
                qolRareOnlyFishing || qolInstagib || qolWeightless ||
                qolNoFallDamage || qolSpeedMultEnabled || qolParryWindowMult.load() > 1.005f ||
                qolGatherDropMult.load() > 1 || qolExpMult.load() > 1.0f || qolInsightMult.load() > 1.0f;
            const bool automatic = mode == AccessMode::Default && activeAccessMode == mode &&
                                   CurrentAccessMode() == mode && !stopRequested.load();
            if (automatic && loading && pausedSolo && GetTickCount64() < pausedSolo->expiresMs &&
                SameLoadingSession(pausedSolo->world, *loading)) {
                // Unverified <-> unavailable is still one pause. Keep its original deadline.
                SetControlIntent(0, {});
                pausedForSoloLoading = true;
            } else if (automatic && loading && activeAccess == WorldAccess::Local && togglesOn &&
                       SameLoadingSession(activeWorld, *loading)) {
                auto& paused = pausedSolo.emplace();
                paused.world = activeWorld;
                paused.controls = RequestedControls();
                CopyQolState(paused.qol);
                paused.expiresMs = GetTickCount64() + kSoloResumeWindowMs;
                SetControlIntent(0, {});
                pausedForSoloLoading = true;
                AppendDiag("WORLD", "INFO", loading->access == WorldAccess::Unverified
                    ? L"Solo toggles paused during access verification"
                    : L"Solo toggles paused after transient frame loss");
                PublishActionFeedback(false, Tr(L"单人读图中，已取消排队操作并暂停开关",
                    L"Solo loading. Pending edits cancelled and toggles paused."));
            } else if (automatic && activeAccess == WorldAccess::Local && access == WorldAccess::Local &&
                       togglesOn && SameSoloCharacterSession(activeWorld, identity)) {
                // Same solo character recreated its hero entity (e.g., Whisper teleport or respawn).
                // Preserve toggle/QoL intent while still draining queued commands, bumping worldRevision,
                // and tearing down/rebinding SimBridge and F7 cleanly for the new hero entity.
                const uint32_t savedControls = RequestedControls();
                QolToggles savedQol{};
                CopyQolState(savedQol);
                SetControlIntent(savedControls, savedQol);
                pausedSolo.reset();
                preservingSoloHeroRebind = true;
                AppendDiag("WORLD", "INFO",
                           L"Solo hero entity rebound for same character (hero " +
                           std::to_wstring(activeWorld.hero.index) + L":" + std::to_wstring(activeWorld.hero.version) +
                           L" -> " + std::to_wstring(identity.hero.index) + L":" + std::to_wstring(identity.hero.version) +
                           L"); toggle intent preserved");
            } else {
                if (automatic && access == WorldAccess::Local && pausedSolo &&
                    SameSoloCharacterSession(pausedSolo->world, identity) &&
                    GetTickCount64() < pausedSolo->expiresMs) {
                    const bool heroRebound = (pausedSolo->world.hero != identity.hero);
                    SetControlIntent(pausedSolo->controls, pausedSolo->qol);
                    resumedSoloFromPause = true;
                    AppendDiag("WORLD", "INFO", heroRebound
                        ? (L"Solo toggles resumed after hero entity rebound (hero " +
                           std::to_wstring(pausedSolo->world.hero.index) + L":" + std::to_wstring(pausedSolo->world.hero.version) +
                           L" -> " + std::to_wstring(identity.hero.index) + L":" + std::to_wstring(identity.hero.version) + L")")
                        : L"Solo toggles resumed after full identity match");
                    PublishActionFeedback(true, Tr(L"已确认原单人角色，恢复开关设置",
                        L"Same solo character confirmed. Toggle settings restored."));
                    pausedSolo.reset();
                } else {
                    SetControlIntent(0, {});
                    if (pausedSolo) {
                        std::wstring cancelReason;
                        if (!automatic) {
                            cancelReason = L"mode/stop not automatic";
                        } else if (access != WorldAccess::Local) {
                            cancelReason = L"returned access=" + std::wstring(nextAcc.begin(), nextAcc.end());
                        } else if (GetTickCount64() >= pausedSolo->expiresMs) {
                            cancelReason = L"resume window expired";
                        } else {
                            cancelReason = L"identity mismatch (" + DescribeSoloIdentityDiff(pausedSolo->world, identity) + L")";
                        }
                        CancelSoloResume(cancelReason.c_str());
                    } else if (!commandQueue.empty() || togglesOn) {
                        if (togglesOn && activeAccess == WorldAccess::Local) {
                            std::wstring skipReason;
                            if (!automatic) {
                                skipReason = L"mode/stop not automatic";
                            } else if (access == WorldAccess::Local) {
                                skipReason = L"identity mismatch (" + DescribeSoloIdentityDiff(activeWorld, identity) + L")";
                            } else if (!loading) {
                                skipReason = L"non-loading transition to " + std::wstring(nextAcc.begin(), nextAcc.end());
                            } else {
                                skipReason = L"SameLoadingSession rejected";
                            }
                            AppendDiag("WORLD", "INFO", L"Solo toggles reset (pause/preserve skipped): " + skipReason);
                        }
                        PublishActionFeedback(false, Tr(L"会话已变化，已取消排队操作并关闭保护",
                            L"Session changed. Pending edits cancelled and toggles switched off."));
                    }
                }
            }
            commandQueue.clear();
            pendingGrantForge.Clear();
            unlockRecipesInFlight = false;
        }
        // Restore F7 and solo globals toggles under the old binding before retiring that session.
        if (proc.IsAttached() && (upgrades.active || upgrades.starting || upgrades.changes.Pending())) {
            LiveSnapshot cleanup{};
            UpdateUpgradeCosts(nullptr, cleanup);
        }
        RestoreParryWindowTargets();
        parryTargets.clear();
        parryTargetsResolved = false;
        lastParryResolveAttemptMs = 0;
        if (preservingSoloHeroRebind) {
            // Same solo character keeps gatherDropMultiplier active across hero entity rebind:
            // preserve scaledPickupItems / rolledWhileScaledPickups so pickups are never double-scaled
            // and remain restorable on a later M -> 1 toggle.
            RestoreGatherLootAmountTargets();
            ClearGatherLootAmountCache();
            if (qolGatherDropMult.load() > 1) {
                gatherPickupSuppressInitialTransition = true;
            }
        } else if (pausedForSoloLoading) {
            // Pause restores LootSourceData.Amount and any readable scaled pickups, while retaining
            // pickup tracking so a retired/torn frame cannot cause M -> M^2 double-scaling on resume.
            RestoreGatherDropTargets(nullptr, /*preserveTracking=*/true);
            ClearGatherLootAmountCache();
            gatherPickupSuppressInitialTransition = true;
        } else if (resumedSoloFromPause) {
            // Returning to the same solo character from pause: keep preserved pickup tracking intact
            // and suppress a fresh 1 -> M initial-transition sweep if gatherDropMultiplier > 1.
            ClearGatherLootAmountCache();
            gatherPickupSuppressInitialTransition = (qolGatherDropMult.load() > 1);
            if (!gatherPickupSuppressInitialTransition) {
                ClearGatherLootCache();
            }
        } else {
            RestoreGatherDropTargets();
            ClearGatherLootCache();
        }
        RestoreGlobalsByteToggle(kOffGlobalsIgnoreTraitReqs, bakIgnoreTraitReqs);
        RestoreGlobalsByteToggle(kOffGlobalsLosslessFishing, bakLosslessFishing);
        RestoreGlobalsByteToggle(kOffGlobalsRareOnlyFishing, bakRareOnlyFishing);
        if (simBridgeInstalled) {
            ReleaseToggleRequest();
            ReleaseQolToggleRequest();
            ReleaseWeightlessRequest();
            ReleaseMultipliersRequest();
            UninstallSimBridge();
        }
        qolToggleBinding = {};
        publishedQolToggles = 0;
        weightlessBinding = {};
        publishedWeightless = 0;
        multipliersBinding = {};
        publishedMultipliers = 0;
        publishedExpMultFp = kFpOne;
        publishedInsightMultFp = kFpOne;
        cachedActiveOutbreakCount = 0;
        nextOutbreakReadMs = 0;
        consecutiveTransientMisses = 0;
        lastSimBridgeAttemptMs = 0;

        toggleBinding = {};
        toggleRequestPublished = false;
        toggleWarningShown = false;
        pendingCopyCleanupArmed = false;
        confirmedControls = 0;
#ifdef NRFW_COOP_SYNC_PROTO
        coopSyncLastToggleMask = 0;
        coopSyncLastWorldRev = 0;
        lastCoopSyncState = {};
#endif
        activeWorld = identity;
        finleyLocation = {};
        nextFinleyReadMs = 0;
        cachedWhispers.reset();
        cachedWhispersRev = 0;
        nextWhispersReadMs = 0;
        forceWhispersRefresh.store(false);
        activeAccess = access;
        activeAccessMode = mode;
        writeInvalidated = false;
        unverifiedDuringWrite = false;
        loadingDuringWrite = false;
        loadingDuringWriteWorld = {};
        lastDiagConfirmedMismatch = 0;
        lastDiagResourceFlagMissing = 0;
        ++worldRevision;
        itemTables.Reset();
        lastTablesAttemptMs = 0;
        cachedBagItems = SharedBagList{};
        lastBagHash = 0;
        cachedGold = cachedCrucible = cachedLearnedRecipes = 0;
        cachedHasRecipeProgress = lastRecipeReadOk = false;
        forceBagRefresh = forceRecipeRefresh = true;
        lastRecipeReadMs = 0;
        shortcutWorld = {};
        shortcutWorldId.store(0);
        staticObjKindCache.clear();
        entityDataGuidCache.clear();
        cachedShortcuts.reset();
        lastShortcutsHash = lastShortcutScanMs = shortcutFollowUpRefreshMs = 0;
        shortcutsRefreshing.store(false);
        manualShortcutRefresh.store(false);
        ++bagRevision;
        ++shortcutsRevision;
    }

    void ResetSessionState() {
        TransitionTo({}, WorldAccess::Unavailable);
        upgradeGuard.Close();
        upgrades = {};
        costRequest.store(CostRequest::None);
        gameAssembly = {};
        il2cpp.Reset();
        viewFrameClass = 0;
        localNetworkClass = 0;
        lastNetworkLookupMs = 0;
        componentTypeIdClass = 0;
        offActiveViewFrame = 0x20;
        offViewFrameSessionHandler = 0x1B0;
        offViewFramePlayers = 0x70;
        offAttrCerimCoreCurrency = 0;
        offAttrPurchasedCores = -1;
        minAttrCompStride = 0;
        attrFieldResolved = false;
        lastAttrResolveAttemptMs = 0;
        compIds.Reset();
        runtimeResolved = false;
        bakIgnoreTraitReqs = {};
        bakLosslessFishing = {};
        bakRareOnlyFishing = {};
        qolToggleBinding = {};
        publishedQolToggles = 0;
        weightlessBinding = {};
        publishedWeightless = 0;
        multipliersBinding = {};
        publishedMultipliers = 0;
        publishedExpMultFp = kFpOne;
        publishedInsightMultFp = kFpOne;
        offHeroExpMultDyn = static_cast<uint16_t>(kOffHeroExpMultiplier);
        offStatsInsightDyn = static_cast<uint16_t>(kOffStatsIncomingClassInsight);
        cachedActiveOutbreakCount = 0;
        nextOutbreakReadMs = 0;
        offEnchDataType = -1;
        offSmallRefHeroRunes = -1;
        offStatsEquippedWeightDyn = static_cast<uint16_t>(kOffStatsEquippedWeight);
        itemLayout = kItems36880;
        offStatsUpdateRequestedDyn = static_cast<uint16_t>(kOffStatsUpdateRequested);
        offHeroLoadRatioDyn = static_cast<uint16_t>(kOffHeroLoadRatio);
        offHeroMoveSpeedMultDyn = static_cast<uint16_t>(kOffHeroMoveSpeedMult);
        offHeroWeightClassDyn = static_cast<uint16_t>(kOffHeroWeightClass);
        offHeroFlagsDyn = static_cast<uint16_t>(kOffHeroFlags);
        offHeroUtilityRuneSlotsDyn = static_cast<uint16_t>(kOffHeroUtilityRuneSlots);
        offStaminaWeightRegenDyn = static_cast<uint16_t>(kOffStaminaWeightClassRegen);
        offEquipLeftHandDyn = static_cast<uint16_t>(kOffEquipCurrentLeftHand);
        offEquipRightHandDyn = static_cast<uint16_t>(kOffEquipCurrentRightHand);
        offAttrCoresDyn = 0;
        offClassTraitsDyn = static_cast<uint16_t>(kOffClassTraits);
        offRealmPrimeStatesDyn = static_cast<uint16_t>(kOffRealmPrimeStates);
        offRealmSerializedStaticDataDyn = 0xF8;
        offFrameStreamingSystemDyn = 0x228;
        offStreamingLinkedLookupDyn = 0x58;
        offWhisperCompUnlockedFeaturesDyn = 0x14;
        offWhisperPersistUnlockedFeaturesDyn = 0x28;
        offModifierCompListDyn = 0;
        hasModifierCompOffset = false;
        weightlessOffsetsResolved = false;
        consecutiveTransientMisses = 0;
        parryTargets.clear();
        parryTargetsResolved = false;
        parryAppliedMult = 1.0f;
        lastParryResolveAttemptMs = 0;
        parryFieldOffsetsResolved = false;
        ClearGatherLootCache();
        gatherLootOffsetsResolved = false;
        gatherLootOffsetWarned = false;
        clsSpecificItemLoot = 0;
        clsFilteredItemLoot = 0;
        clsGoldLoot = 0;
        staticPickupOffsetsResolved = false;
        staticPickupOffsetWarned = false;
        clsStaticPickupStaticInstanceData = 0;
        offStaticPickupLootSource = 0x58;
        offLootSourceSources = 0x00;
        offLootContainerRoll = 0x34;
        offRespawnLastDespawnRealTime = 0x08;
        offRespawnForcePending = 0x10;
        offLinkedDataIndexDyn = 0x08;
        offInvCompInventoryRefDyn = 0x18;
        attrCoreMetaOffsetsResolved = false;
        clsAttributeCoreMeta = 0;
        staggerCfgClass = 0;
        cachedMaxPoise = 0.0f;
        staggerCfgTried = false;
        offFrameRuntimeConfigDyn = 0;
        runtimeCfgOffResolved = false;
        lastResolveStage = RuntimeResolveStage::Pending;
        simTargets = {};
        simRemoteBase = 0;
        simBridgeInstalled = false;
        pendingCopyCleanupArmed = false;
        lastKnownWorld = {};
        lastDiagWorldInWorld = false;
        lastDiagResolveFailureCode = 0;
        lastDiagConfirmedMismatch = 0;
        lastDiagResourceFlagMissing = 0;
        lastDiagRuntimeResolved = false;
        lastSimBridgeAttemptMs = 0;
        lastResolveAttemptMs = 0;
        lastTablesAttemptMs = 0;
        itemTables.Reset();
        cachedBagItems = SharedBagList{};
        cachedGold = 0;
        cachedCrucible = 0;
        cachedHasRecipeProgress = false;
        lastRecipeReadOk = false;
        cachedLearnedRecipes = 0;
        lastRecipeReadMs = 0;
        forceRecipeRefresh.store(true);
        unlockRecipesInFlight.store(false);
        lastBagHash = 0;
        for (auto& buf : durabilityScanBuf) buf.clear();
        forceBagRefresh.store(true);
        staticClassKindCache.clear();
        staticObjKindCache.clear();
        entityDataGuidCache.clear();
        BindShortcutWorld(nullptr);
        forceShortcutRefresh.store(false);
        manualShortcutRefresh.store(false);
        shortcutsRefreshing.store(false);
        toggleBinding = {};
        toggleRequestPublished = false;
        toggleWarningShown = false;
    }

    bool EnsureRuntimeResolved() {
        if (runtimeResolved) {
            return true;
        }

        const ULONGLONG now = GetTickCount64();
        if (lastResolveAttemptMs != 0 && now - lastResolveAttemptMs < 500) {
            return false;
        }
        lastResolveAttemptMs = now;

        if (!il2cpp.IsInitialized()) {
            if (!il2cpp.Initialize(proc, gameAssembly)) {
                lastResolveStage = RuntimeResolveStage::Il2CppInit;
                return false;
            }
        }

        if (viewFrameClass == 0) {
            viewFrameClass = il2cpp.FindClass(proc, "__forsaken.dll", "Moon.TheLoop", "ViewFrame");
            if (viewFrameClass == 0) {
                viewFrameClass = il2cpp.FindClass(proc, "", "Moon.TheLoop", "ViewFrame");
            }
            if (viewFrameClass == 0) {
                lastResolveStage = RuntimeResolveStage::ViewFrameClass;
                return false;
            }

            int32_t dynOff = 0;
            if (il2cpp.GetFieldOffset(proc, viewFrameClass, "s_activeViewFrame", dynOff, false) &&
                dynOff >= 0 && dynOff < 0x1000) {
                offActiveViewFrame = dynOff;
            }
            if (il2cpp.GetFieldOffset(proc, viewFrameClass, "SessionHandler", dynOff, true) &&
                dynOff >= 0x10 && dynOff < 0x1000) {
                offViewFrameSessionHandler = dynOff;
            }
            if (il2cpp.GetFieldOffset(proc, viewFrameClass, "Players", dynOff, true) &&
                dynOff >= 0x10 && dynOff < 0x1000) {
                offViewFramePlayers = dynOff;
            }
        }

        if (componentTypeIdClass == 0) {
            componentTypeIdClass = il2cpp.FindClass(proc, "Quantum.Engine.dll", "Quantum", "ComponentTypeId");
            if (componentTypeIdClass == 0) {
                componentTypeIdClass = il2cpp.FindClass(proc, "", "Quantum", "ComponentTypeId");
            }
            if (componentTypeIdClass == 0) {
                lastResolveStage = RuntimeResolveStage::ComponentTypeIdClass;
                return false;
            }
        }

        if (!compIds.AllCoreValid()) {
            std::unordered_map<std::string, int32_t> idMap;
            if (!il2cpp.ReadComponentTypeIds(proc, componentTypeIdClass, idMap)) {
                lastResolveStage = RuntimeResolveStage::ComponentIdsMap;
                return false;
            }
            compIds.aiTargetable     = LookupComponentId(idMap, "AiTargetableComponent");
            compIds.attribute        = LookupComponentId(idMap, "AttributeComponent");
            compIds.classComp        = LookupComponentId(idMap, "ClassComponent");
            compIds.equipment        = LookupComponentId(idMap, "EquipmentComponent");
            compIds.focus            = LookupComponentId(idMap, "FocusComponent");
            compIds.health           = LookupComponentId(idMap, "HealthComponent");
            compIds.hero             = LookupComponentId(idMap, "HeroComponent");
            compIds.heroInventory    = LookupComponentId(idMap, "HeroInventoryComponent");
            compIds.inventory        = LookupComponentId(idMap, "InventoryComponent");
            compIds.level            = LookupComponentId(idMap, "LevelComponent");
            compIds.playerController = LookupComponentId(idMap, "PlayerControllerComponent");
            compIds.specialState     = LookupComponentId(idMap, "SpecialStateComponent");
            compIds.stamina          = LookupComponentId(idMap, "StaminaComponent");
            compIds.stats            = LookupComponentId(idMap, "StatsComponent");

            // Optional Phase 3 shortcut radar components
            compIds.transformComp     = LookupComponentId(idMap, "TransformComponent");
            compIds.entityComp        = LookupComponentId(idMap, "EntityComponent");
            compIds.linkedEntity      = LookupComponentId(idMap, "LinkedEntityComponent");
            compIds.entityInstData128 = LookupComponentId(idMap, "EntityInstanceData128Component");
            compIds.interactable      = LookupComponentId(idMap, "InteractableComponent");
            compIds.movingPlatformComp = LookupComponentId(idMap, "MovingPlatformComponent");
            compIds.poise              = LookupComponentId(idMap, "PoiseComponent");
            compIds.activityAttachments = LookupComponentId(idMap, "ActivityAttachments");
            compIds.cerimWhisperInstanceData = LookupComponentId(idMap, "CerimWhisperInstanceData");
            compIds.lootContainer      = LookupComponentId(idMap, "LootContainerComponent");
            compIds.respawnableEntity  = LookupComponentId(idMap, "RespawnableEntityComponent");
            compIds.modifier           = LookupComponentId(idMap, "ModifierComponent");

            if (!compIds.AllCoreValid()) {
                lastResolveStage = RuntimeResolveStage::ComponentIdsMap;
                return false;
            }
        }

        EnsureAttributeFieldResolved();
        ResolveDynamicComponentOffsets();

        runtimeResolved = true;
        return true;
    }

    void ConfigureInventoryLayout(const upgrade_costs::Profile* build, int32_t durabilityField) {
        // Boxed ItemDescription offsets include the same 0x10 prefix as
        // InventoryItem.ItemDesc. A loaded field can identify the layout on
        // hotfixes, but it never authorizes F7 for an unknown image.
        const bool expanded = build == &upgrade_costs::kBuild37072 || build == &upgrade_costs::kBuild37081 ||
            (!build && durabilityField == static_cast<int32_t>(kItems37072.hasDurability));
        itemLayout = expanded ? kItems37072 : kItems36880;
        offStatsUpdateRequestedDyn = static_cast<uint16_t>(
            expanded ? kOffStatsUpdateRequested37072 : kOffStatsUpdateRequested);
    }

    void ResolveDynamicComponentOffsets() {
        if (weightlessOffsetsResolved || !il2cpp.IsInitialized()) {
            return;
        }
        auto findQClass = [&](const char* name) -> uintptr_t {
            uintptr_t c = il2cpp.FindClass(proc, "moon.quantum.forsaken.dll", "Quantum", name);
            if (c == 0) c = il2cpp.FindClass(proc, "", "Quantum", name);
            return c;
        };
        int32_t dynOff = 0;
        const auto* build = upgrade_costs::FindProfile(proc, gameAssembly);
        int32_t durabilityField = 0;
        if (!build) {
            if (uintptr_t desc = findQClass("ItemDescription"))
                il2cpp.GetFieldOffset(proc, desc, "Durability", durabilityField, false);
        }
        ConfigureInventoryLayout(build, durabilityField);
        if (uintptr_t enchCls = findQClass("EnchantmentData")) {
            if (il2cpp.GetFieldOffset(proc, enchCls, "Type", dynOff, true) && dynOff >= 0x10 && dynOff < 0x200) {
                offEnchDataType = dynOff;
            }
        }
        if (uintptr_t srCls = findQClass("SmallAssetRefStorage")) {
            if (il2cpp.GetFieldOffset(proc, srCls, "m_storageHeroRuneData", dynOff, true) && dynOff >= 0x10 && dynOff < 0x400) {
                offSmallRefHeroRunes = dynOff;
            }
        }
        if (uintptr_t statsCls = findQClass("StatsComponent")) {
            if (il2cpp.GetFieldOffset(proc, statsCls, "_Stats_", dynOff, false) && dynOff >= 0x10 && dynOff < 0x400) {
                const uint16_t statsBase = static_cast<uint16_t>(dynOff - 0x10);
                offStatsEquippedWeightDyn = static_cast<uint16_t>(statsBase + 53 * 8);
                offStatsInsightDyn = static_cast<uint16_t>(statsBase + 0x81 * 8);
            }
            if (il2cpp.GetFieldOffset(proc, statsCls, "m_updateRequested", dynOff, false) && dynOff >= 0x10 && dynOff < 0x1000) {
                offStatsUpdateRequestedDyn = static_cast<uint16_t>(dynOff - 0x10);
            }
        }
        if (uintptr_t heroCls = findQClass("HeroComponent")) {
            if (il2cpp.GetFieldOffset(proc, heroCls, "ExpMultiplier", dynOff, false) && dynOff >= 0x10 && dynOff < 0x2000) {
                offHeroExpMultDyn = static_cast<uint16_t>(dynOff - 0x10);
            }
            if (il2cpp.GetFieldOffset(proc, heroCls, "LoadRatio", dynOff, false) && dynOff >= 0x10 && dynOff < 0x2000) {
                offHeroLoadRatioDyn = static_cast<uint16_t>(dynOff - 0x10);
            }
            if (il2cpp.GetFieldOffset(proc, heroCls, "MovementSpeedMultiplier", dynOff, false) && dynOff >= 0x10 && dynOff < 0x2000) {
                offHeroMoveSpeedMultDyn = static_cast<uint16_t>(dynOff - 0x10);
            }
            if (il2cpp.GetFieldOffset(proc, heroCls, "WeightClass", dynOff, false) && dynOff >= 0x10 && dynOff < 0x2000) {
                offHeroWeightClassDyn = static_cast<uint16_t>(dynOff - 0x10);
            }
            if (il2cpp.GetFieldOffset(proc, heroCls, "Flags", dynOff, false) && dynOff >= 0x10 && dynOff < 0x2000) {
                offHeroFlagsDyn = static_cast<uint16_t>(dynOff - 0x10);
            }
            if (il2cpp.GetFieldOffset(proc, heroCls, "_UtilityRuneSlots_", dynOff, false) && dynOff >= 0x10 && dynOff < 0x2000) {
                offHeroUtilityRuneSlotsDyn = static_cast<uint16_t>(dynOff - 0x10);
            }
        }
        if (uintptr_t stamCls = findQClass("StaminaComponent")) {
            if (il2cpp.GetFieldOffset(proc, stamCls, "m_weightClassRegen", dynOff, false) && dynOff >= 0x10 && dynOff < 0x200) {
                offStaminaWeightRegenDyn = static_cast<uint16_t>(dynOff - 0x10);
            }
        }
        if (uintptr_t eqCls = findQClass("EquipmentComponent")) {
            if (il2cpp.GetFieldOffset(proc, eqCls, "CurrentLeftHandItemIndex", dynOff, false) && dynOff >= 0x10 && dynOff < 0x400) {
                offEquipLeftHandDyn = static_cast<uint16_t>(dynOff - 0x10);
            }
            if (il2cpp.GetFieldOffset(proc, eqCls, "CurrentRightHandItemIndex", dynOff, false) && dynOff >= 0x10 && dynOff < 0x400) {
                offEquipRightHandDyn = static_cast<uint16_t>(dynOff - 0x10);
            }
        }
        if (uintptr_t clsCompCls = findQClass("ClassComponent")) {
            if (il2cpp.GetFieldOffset(proc, clsCompCls, "_Traits_", dynOff, false) && dynOff >= 0x10 && dynOff < 0x400) {
                offClassTraitsDyn = static_cast<uint16_t>(dynOff - 0x10);
            }
        }
        if (uintptr_t rcCls = findQClass("RealmContents")) {
            if (il2cpp.GetFieldOffset(proc, rcCls, "PrimeStates", dynOff, false) && dynOff >= 0x10 && dynOff < 0x400) {
                offRealmPrimeStatesDyn = static_cast<uint16_t>(dynOff);
            }
            if (il2cpp.GetFieldOffset(proc, rcCls, "SerializedStaticData", dynOff, false) && dynOff >= 0x10 && dynOff < 0x400) {
                offRealmSerializedStaticDataDyn = static_cast<uint16_t>(dynOff);
            }
        }
        if (uintptr_t frameCls = findQClass("Frame")) {
            if (il2cpp.GetFieldOffset(proc, frameCls, "<StreamingSystem>k__BackingField", dynOff, false) && dynOff >= 0x100 && dynOff < 0x600) {
                offFrameStreamingSystemDyn = static_cast<uint16_t>(dynOff);
            }
        }
        if (uintptr_t streamCls = findQClass("StreamingSystem")) {
            if (il2cpp.GetFieldOffset(proc, streamCls, "LinkedEntityLookup", dynOff, false) && dynOff >= 0x10 && dynOff < 0x200) {
                offStreamingLinkedLookupDyn = static_cast<uint16_t>(dynOff);
            }
        }
        if (uintptr_t whisperCompCls = findQClass("CerimWhisperInstanceData")) {
            if (il2cpp.GetFieldOffset(proc, whisperCompCls, "UnlockedFeatures", dynOff, false) && dynOff >= 0x10 && dynOff < 0x100) {
                offWhisperCompUnlockedFeaturesDyn = static_cast<uint16_t>(dynOff - 0x10);
            }
        }
        // Note: multiple nested classes are named EcsPersistentData; keep verified 0x28 fallback
        // unless GetFieldOffset confirms UnlockedFeatures within [0x10, 0x80].
        {
            uintptr_t persistCls = il2cpp.FindClass(proc, "moon.quantum.forsaken.dll", "", "EcsPersistentData");
            if (persistCls != 0 && il2cpp.GetFieldOffset(proc, persistCls, "UnlockedFeatures", dynOff, false) &&
                dynOff >= 0x10 && dynOff < 0x80) {
                offWhisperPersistUnlockedFeaturesDyn = static_cast<uint16_t>(dynOff);
            }
        }
        if (uintptr_t modCls = findQClass("ModifierComponent")) {
            if ((il2cpp.GetFieldOffset(proc, modCls, "m_modifiers", dynOff, false) ||
                 il2cpp.GetFieldOffset(proc, modCls, "Modifiers", dynOff, false)) &&
                dynOff >= 0x10 && dynOff < 0x400) {
                offModifierCompListDyn = static_cast<uint16_t>(dynOff - 0x10);
                hasModifierCompOffset = true;
            }
        }
        weightlessOffsetsResolved = true;
        ResolveGatherLootFieldOffsets();
    }

    bool EnsureAttributeFieldResolved() {
        if (attrFieldResolved) {
            return true;
        }
        if (compIds.attribute <= 0 || !il2cpp.IsInitialized()) {
            return false;
        }
        const ULONGLONG now = GetTickCount64();
        if (lastAttrResolveAttemptMs != 0 && now - lastAttrResolveAttemptMs < 1000) {
            return false;
        }
        lastAttrResolveAttemptMs = now;

        uintptr_t attrClass = il2cpp.FindClass(proc, "moon.quantum.forsaken.dll", "Quantum", "AttributeComponent");
        if (attrClass == 0) {
            attrClass = il2cpp.FindClass(proc, "", "Quantum", "AttributeComponent");
        }
        if (attrClass == 0) {
            return false;
        }
        int32_t boxedOff = 0;
        if (!il2cpp.GetFieldOffset(proc, attrClass, "CerimCoreCurrency", boxedOff, false) ||
            boxedOff < 0x10 || boxedOff >= 0x200) {
            return false;
        }
        const int32_t unboxedOff = boxedOff - 0x10;
        if ((unboxedOff % static_cast<int32_t>(sizeof(int32_t))) != 0) {
            return false;
        }
        offAttrCerimCoreCurrency = unboxedOff;
        minAttrCompStride = unboxedOff + static_cast<int32_t>(sizeof(int32_t));
        int32_t boxedPurch = 0;
        if (il2cpp.GetFieldOffset(proc, attrClass, "PurchasedCores", boxedPurch, false) &&
            boxedPurch >= 0x10 && boxedPurch < 0x200) {
            offAttrPurchasedCores = boxedPurch - 0x10;
            minAttrCompStride = std::max(minAttrCompStride, offAttrPurchasedCores + static_cast<int32_t>(sizeof(uint32_t)));
        }
        int32_t boxedCores = 0;
        if (il2cpp.GetFieldOffset(proc, attrClass, "_Cores_", boxedCores, false) &&
            boxedCores >= 0x10 && boxedCores < 0x200) {
            offAttrCoresDyn = boxedCores - 0x10;
            minAttrCompStride = std::max(minAttrCompStride, offAttrCoresDyn + static_cast<int32_t>(kMaxLoadoutCores * sizeof(int64_t)));
        }
        attrFieldResolved = true;
        return true;
    }

    bool ResolveShortcutTriggerTarget() {
        if (simTargets.shortcutReady) {
            return true;
        }
        if (!il2cpp.IsInitialized()) {
            return false;
        }
        if (simTargets.triggerApiClass == 0) {
            simTargets.triggerApiClass = il2cpp.FindClass(
                proc, "moon.quantum.forsaken.dll", "Quantum", "TriggerEntityApi");
            if (simTargets.triggerApiClass == 0) {
                simTargets.triggerApiClass = il2cpp.FindClass(proc, "", "Quantum", "TriggerEntityApi");
            }
        }
        if (simTargets.triggerApiClass == 0) return false;
        // Both names also have EntityRef overloads with the same IL2CPP_TYPE_VALUETYPE (0x11) code,
        // so match exact byval_arg.data handles for (Frame, PureRefLinkedEntityInstanceData, bool).
        uintptr_t frameClass = il2cpp.FindClass(proc, "Quantum.Engine.dll", "Quantum", "Frame");
        if (frameClass == 0) {
            frameClass = il2cpp.FindClass(proc, "", "Quantum", "Frame");
        }
        uintptr_t pureRefClass = il2cpp.FindClass(
            proc, "moon.quantum.forsaken.dll", "Quantum", "PureRefLinkedEntityInstanceData");
        if (pureRefClass == 0) {
            pureRefClass = il2cpp.FindClass(proc, "", "Quantum", "PureRefLinkedEntityInstanceData");
        }
        uintptr_t frameData = 0, pureRefData = 0;
        uint8_t frameType = 0, pureRefType = 0;
        if (!il2cpp.GetClassByValType(proc, frameClass, frameData, frameType) ||
            !il2cpp.GetClassByValType(proc, pureRefClass, pureRefData, pureRefType)) {
            return false;
        }
        constexpr uint8_t boolType = 0x02;
        auto resolve = [&](const char* name, uintptr_t& fn, uintptr_t& mi) {
            if (fn && mi) return;
            Il2CppMethodDesc method{};
            if (il2cpp.FindMethodWithParamSpecs(proc, simTargets.triggerApiClass, name, 3,
                    {frameType, pureRefType, boolType}, {frameData, pureRefData, 0}, method)) {
                fn = method.methodPointer;
                mi = method.methodInfo;
            }
        };
        resolve("TriggerEntity", simTargets.fnTriggerEntity, simTargets.miTriggerEntity);
        resolve("UntriggerEntity", simTargets.fnUntriggerEntity, simTargets.miUntriggerEntity);
        simTargets.shortcutReady = simTargets.fnTriggerEntity && simTargets.fnUntriggerEntity;
        return simTargets.shortcutReady;
    }

    // Resolves Quantum simulation bridge targets dynamically (zero hardcoded RVAs).
    // Kept separate from EnsureRuntimeResolved() so attaching on the Main Menu before
    // IL2CPP lazily populates CommandProcessingSystem/InventoryAPI methods retries cleanly in-world.
    bool ResolveVendorRestockTarget() {
        if (simTargets.vendorRestockReady) {
            return true;
        }
        if (!il2cpp.IsInitialized() || gameAssembly.base == 0 || gameAssembly.size == 0) {
            return false;
        }
        if (simTargets.vendorApiClass == 0) {
            simTargets.vendorApiClass = il2cpp.FindClass(
                proc, "moon.quantum.forsaken.dll", "Quantum", "VendorAPI");
            if (simTargets.vendorApiClass == 0) {
                simTargets.vendorApiClass = il2cpp.FindClass(proc, "", "Quantum", "VendorAPI");
            }
        }
        if (simTargets.vendorApiClass == 0) {
            return false;
        }
        Il2CppMethodDesc restock{};
        if (il2cpp.FindMethod(proc, simTargets.vendorApiClass, "ForceRestockAllVendorInventories", 1, restock) &&
            restock.methodPointer >= gameAssembly.base &&
            restock.methodPointer < gameAssembly.base + gameAssembly.size) {
            simTargets.fnForceRestockVendors = restock.methodPointer;
            simTargets.miForceRestockVendors = restock.methodInfo;
            simTargets.vendorRestockReady = true;
            return true;
        }
        return false;
    }

    bool ResolveCoreUnlockTargets() {
        if (simTargets.coreUnlockReady) {
            return true;
        }
        if (!il2cpp.IsInitialized() || gameAssembly.base == 0 || gameAssembly.size == 0) {
            return false;
        }
        if (simTargets.selectionApiClass == 0) {
            simTargets.selectionApiClass = il2cpp.FindClass(
                proc, "moon.quantum.forsaken.dll", "Quantum", "SelectionAPI");
            if (simTargets.selectionApiClass == 0) {
                simTargets.selectionApiClass = il2cpp.FindClass(proc, "", "Quantum", "SelectionAPI");
            }
        }
        if (simTargets.attributesApiClass == 0) {
            simTargets.attributesApiClass = il2cpp.FindClass(
                proc, "moon.quantum.forsaken.dll", "Quantum", "AttributesAPI");
            if (simTargets.attributesApiClass == 0) {
                simTargets.attributesApiClass = il2cpp.FindClass(proc, "", "Quantum", "AttributesAPI");
            }
        }
        if (simTargets.selectionApiClass == 0 || simTargets.attributesApiClass == 0) {
            return false;
        }
        Il2CppMethodDesc getCores{}, unlockCore{};
        if (il2cpp.FindMethod(proc, simTargets.selectionApiClass, "GetAttributeCores", 1, getCores) &&
            il2cpp.FindMethod(proc, simTargets.attributesApiClass, "TryUnlockCoreFromIchor", 3, unlockCore) &&
            getCores.methodPointer >= gameAssembly.base &&
            getCores.methodPointer < gameAssembly.base + gameAssembly.size &&
            unlockCore.methodPointer >= gameAssembly.base &&
            unlockCore.methodPointer < gameAssembly.base + gameAssembly.size) {
            simTargets.fnGetAttributeCores = getCores.methodPointer;
            simTargets.miGetAttributeCores = getCores.methodInfo;
            simTargets.fnTryUnlockCoreFromIchor = unlockCore.methodPointer;
            simTargets.miTryUnlockCoreFromIchor = unlockCore.methodInfo;
            simTargets.coreUnlockReady = true;
            return true;
        }
        return false;
    }

    bool ResolveLoadoutTargets() {
        if (simTargets.loadoutReady) {
            return true;
        }
        if (!il2cpp.IsInitialized() || gameAssembly.base == 0 || gameAssembly.size == 0) {
            return false;
        }
        auto findQClass = [&](const char* name) -> uintptr_t {
            uintptr_t c = il2cpp.FindClass(proc, "moon.quantum.forsaken.dll", "Quantum", name);
            if (c == 0) c = il2cpp.FindClass(proc, "", "Quantum", name);
            return c;
        };
        if (simTargets.equipmentApiClass == 0) simTargets.equipmentApiClass = findQClass("EquipmentAPI");
        if (simTargets.attributesApiClass == 0) simTargets.attributesApiClass = findQClass("AttributesAPI");
        if (simTargets.classApiClass == 0) simTargets.classApiClass = findQClass("ClassAPI");
        if (simTargets.equipmentApiClass == 0 || simTargets.attributesApiClass == 0 || simTargets.classApiClass == 0) {
            return false;
        }
        auto resolveFn = [&](uintptr_t cls, const char* name, int paramCount, uint32_t slot) {
            if (slot >= kSimBridgeMaxLoadoutFns || simTargets.loadoutFns[slot] != 0) return;
            Il2CppMethodDesc md{};
            if (il2cpp.FindMethod(proc, cls, name, paramCount, md) &&
                md.methodPointer >= gameAssembly.base &&
                md.methodPointer < gameAssembly.base + gameAssembly.size) {
                simTargets.loadoutFns[slot] = md.methodPointer;
            }
        };
        resolveFn(simTargets.equipmentApiClass,  "ChangeEquipment",        7, kLoadoutFnChangeEquipment);
        resolveFn(simTargets.attributesApiClass, "SetAttributeCoreAtSlot", 4, kLoadoutFnSetAttributeCoreAtSlot);
        resolveFn(simTargets.classApiClass,      "SetCerimRune",           4, kLoadoutFnSetCerimRune);
        resolveFn(simTargets.classApiClass,      "ClearCerimRune",         3, kLoadoutFnClearCerimRune);
        resolveFn(simTargets.classApiClass,      "ApplyClassTrait",        5, kLoadoutFnApplyClassTrait);
        resolveFn(simTargets.classApiClass,      "RemoveClassTrait",       4, kLoadoutFnRemoveClassTrait);
        resolveFn(simTargets.classApiClass,      "SetWeaponRune",          5, kLoadoutFnSetWeaponRune);
        resolveFn(simTargets.classApiClass,      "ClearWeaponRune",        4, kLoadoutFnClearWeaponRune);

        simTargets.loadoutReady =
            simTargets.loadoutFns[kLoadoutFnChangeEquipment] != 0 &&
            simTargets.loadoutFns[kLoadoutFnSetAttributeCoreAtSlot] != 0 &&
            simTargets.loadoutFns[kLoadoutFnSetCerimRune] != 0 &&
            simTargets.loadoutFns[kLoadoutFnClearCerimRune] != 0 &&
            simTargets.loadoutFns[kLoadoutFnApplyClassTrait] != 0 &&
            simTargets.loadoutFns[kLoadoutFnRemoveClassTrait] != 0;
        return simTargets.loadoutReady;
    }

    void ResolveParryFieldOffsets() {
        if (parryFieldOffsetsResolved || !il2cpp.IsInitialized()) {
            return;
        }
        auto findQClass = [&](const char* name) -> uintptr_t {
            uintptr_t c = il2cpp.FindClass(proc, "moon.quantum.forsaken.dll", "Quantum", name);
            if (c == 0) c = il2cpp.FindClass(proc, "", "Quantum", name);
            return c;
        };
        int32_t off = 0;
        if (uintptr_t parryCls = findQClass("ParryActionData")) {
            if (il2cpp.GetFieldOffset(proc, parryCls, "TimelineData", off, true) && off >= 0x10 && off < 0x400) {
                offParryTimelineData = off;
            }
        }
        if (uintptr_t tlCls = findQClass("TimelineData")) {
            if (il2cpp.GetFieldOffset(proc, tlCls, "Sections", off, true) && off >= 0x10 && off < 0x200) {
                offTimelineSections = off;
            }
        }
        if (uintptr_t secCls = findQClass("TimelineSection")) {
            if (il2cpp.GetFieldOffset(proc, secCls, "Id", off, true) && off >= 0x10 && off < 0x100) {
                offSectionId = off;
            }
            if (il2cpp.GetFieldOffset(proc, secCls, "Start", off, true) && off >= 0x10 && off < 0x100) {
                offSectionStart = off;
            }
            if (il2cpp.GetFieldOffset(proc, secCls, "End", off, true) && off >= 0x10 && off < 0x100) {
                offSectionEnd = off;
            }
        }
        if (uintptr_t plgCls = findQClass("ParryPlayerControllerPlugin")) {
            if (il2cpp.GetFieldOffset(proc, plgCls, "ParryWindowStart", off, true) && off >= 0x10 && off < 0x200) {
                offParryPluginStart = off;
            }
            if (il2cpp.GetFieldOffset(proc, plgCls, "ParryWindowEnd", off, true) && off >= 0x10 && off < 0x200) {
                offParryPluginEnd = off;
            }
        }
        parryFieldOffsetsResolved = true;
    }

    bool ResolveCleanseWorldTarget() {
        if (simTargets.cleanseWorldReady) {
            return true;
        }
        if (!il2cpp.IsInitialized() || gameAssembly.base == 0 || gameAssembly.size == 0) {
            return false;
        }
        if (simTargets.runnableAreaApiClass == 0) {
            simTargets.runnableAreaApiClass = il2cpp.FindClass(
                proc, "moon.quantum.forsaken.dll", "Quantum", "RunnableAreaAPI");
            if (simTargets.runnableAreaApiClass == 0) {
                simTargets.runnableAreaApiClass = il2cpp.FindClass(proc, "", "Quantum", "RunnableAreaAPI");
            }
        }
        if (simTargets.runnableAreaApiClass == 0) {
            return false;
        }
        Il2CppMethodDesc cleanse{};
        if (il2cpp.FindMethod(proc, simTargets.runnableAreaApiClass, "CleanseWorld", 1, cleanse) &&
            cleanse.methodPointer >= gameAssembly.base &&
            cleanse.methodPointer < gameAssembly.base + gameAssembly.size) {
            simTargets.fnCleanseWorld = cleanse.methodPointer;
            simTargets.miCleanseWorld = cleanse.methodInfo;
            simTargets.cleanseWorldReady = true;
            return true;
        }
        return false;
    }

    bool ResolveAttrCoreMetaOffsets() {
        if (attrCoreMetaOffsetsResolved) {
            return clsAttributeCoreMeta != 0;
        }
        if (!il2cpp.IsInitialized()) {
            return false;
        }
        auto findQClass = [&](const char* name) -> uintptr_t {
            uintptr_t c = il2cpp.FindClass(proc, "moon.quantum.forsaken.dll", "Quantum", name);
            if (c == 0) c = il2cpp.FindClass(proc, "", "Quantum", name);
            return c;
        };
        int32_t off = 0;
        int32_t tmpOffModifierMeta = 0;
        int32_t tmpOffMetaCollectionList = 0;
        int32_t tmpOffCoreUnlockCost = 0;
        int32_t tmpOffCoreHideFromShop = 0;
        int32_t tmpOffCoreUnlockIchor = 0;
        int32_t tmpOffCoreExtraConds = 0;

        const uintptr_t modCls = findQClass("ModifierData");
        const bool okModMeta = modCls != 0 &&
            il2cpp.GetFieldOffset(proc, modCls, "Meta", off, true) && off >= 0x10 && off < 0x200;
        if (okModMeta) tmpOffModifierMeta = off;

        const uintptr_t collCls = findQClass("ModifierMetaCollection");
        // ModifierMetaCollection is an inline ValueType inside ModifierData -> subtract 0x10 boxed header
        const bool okMetaList = collCls != 0 &&
            il2cpp.GetFieldOffset(proc, collCls, "MetaCollection", off, false) && off >= 0x10 && off < 0x100;
        if (okMetaList) tmpOffMetaCollectionList = off - 0x10;

        const uintptr_t coreMetaCls = findQClass("AttributeCoreMeta");
        const bool okUnlockCost = coreMetaCls != 0 &&
            il2cpp.GetFieldOffset(proc, coreMetaCls, "UnlockCurrencyCosts", off, true) && off >= 0x10 && off < 0x200;
        if (okUnlockCost) tmpOffCoreUnlockCost = off;

        const bool okHideFromShop = coreMetaCls != 0 &&
            il2cpp.GetFieldOffset(proc, coreMetaCls, "HideFromShop", off, true) && off >= 0x10 && off < 0x200;
        if (okHideFromShop) tmpOffCoreHideFromShop = off;

        const bool okUnlockIchor = coreMetaCls != 0 &&
            il2cpp.GetFieldOffset(proc, coreMetaCls, "UnlockIchorItem", off, true) && off >= 0x10 && off < 0x200;
        if (okUnlockIchor) tmpOffCoreUnlockIchor = off;

        const bool okExtraConds = coreMetaCls != 0 &&
            il2cpp.GetFieldOffset(proc, coreMetaCls, "ExtraConditions", off, true) && off >= 0x10 && off < 0x200;
        if (okExtraConds) tmpOffCoreExtraConds = off;

        if (!okModMeta || !okMetaList || !okUnlockCost || !okHideFromShop || !okUnlockIchor || !okExtraConds) {
            clsAttributeCoreMeta = 0;
            attrCoreMetaOffsetsResolved = false;
            return false;
        }
        clsAttributeCoreMeta = coreMetaCls;
        offModifierMeta = tmpOffModifierMeta;
        offMetaCollectionList = tmpOffMetaCollectionList;
        offCoreUnlockCost = tmpOffCoreUnlockCost;
        offCoreHideFromShop = tmpOffCoreHideFromShop;
        offCoreUnlockIchor = tmpOffCoreUnlockIchor;
        offCoreExtraConds = tmpOffCoreExtraConds;
        attrCoreMetaOffsetsResolved = true;
        return true;
    }

    void ClearGatherLootAmountCache() {
        gatherLootTargets.clear();
        gatherLootResolvedSourceGuids.clear();
        gatherLootSeenAmtAddrs.clear();
        gatherLootTargetsResolved = false;
        gatherLootAppliedMult = 1;
        gatherLootDriftCursor = 0;
        lastGatherLootResolveAttemptMs = 0;
        gatherLootResolveWarned = false;
    }

    void ClearGatherLootCache() {
        ClearGatherLootAmountCache();
        scaledPickupItems.clear();
        rolledWhileScaledPickups.clear();
        staticPickupWhitelistCache.clear();
        lastPickupAppliedMult = 1;
        lastPickupScaleScanMs = 0;
        gatherPickupSuppressInitialTransition = false;
    }

    void ResolveStaticPickupFieldOffsets() {
        if (staticPickupOffsetsResolved || !il2cpp.IsInitialized()) {
            return;
        }
        auto findQClass = [&](const char* name) -> uintptr_t {
            uintptr_t c = il2cpp.FindClass(proc, "moon.quantum.forsaken.dll", "Quantum", name);
            if (c == 0) c = il2cpp.FindClass(proc, "", "Quantum", name);
            return c;
        };
        int32_t off = 0;
        int32_t tmpSpLootSrc = 0x58;
        int32_t tmpSources = 0x00;
        int32_t tmpRoll = 0x34;
        int32_t tmpDespawnReal = 0x08;
        int32_t tmpForceRespawn = 0x10;
        int32_t tmpDataIdx = 0x08;
        int32_t tmpInvRef = 0x18;

        // StaticPickupStaticInstanceData is a managed reference class -> boxed offset directly.
        const uintptr_t spCls = findQClass("StaticPickupStaticInstanceData");
        const bool okSpLootSrc = spCls != 0 &&
            il2cpp.GetFieldOffset(proc, spCls, "LootSource", off, true) && off >= 0x10 && off < 0x200;
        if (okSpLootSrc) tmpSpLootSrc = off;

        // Quantum.LootSource, LootContainerComponent, RespawnableEntityComponent, LinkedEntityComponent,
        // InventoryComponent are Quantum ECS value-type structs -> subtract 0x10 from boxed GetFieldOffset.
        const uintptr_t lsStructCls = findQClass("LootSource");
        const bool okSources = lsStructCls != 0 &&
            il2cpp.GetFieldOffset(proc, lsStructCls, "Sources", off, false) && off >= 0x10 && off < 0x100;
        if (okSources) tmpSources = off - 0x10;

        const uintptr_t lcCls = findQClass("LootContainerComponent");
        const bool okRoll = lcCls != 0 &&
            il2cpp.GetFieldOffset(proc, lcCls, "Roll", off, false) && off >= 0x10 && off < 0x200;
        if (okRoll) tmpRoll = off - 0x10;

        const uintptr_t respCls = findQClass("RespawnableEntityComponent");
        const bool okDespawnReal = respCls != 0 &&
            il2cpp.GetFieldOffset(proc, respCls, "LastDespawnRealTime", off, false) && off >= 0x10 && off < 0x100;
        if (okDespawnReal) tmpDespawnReal = off - 0x10;

        const bool okForceRespawn = respCls != 0 &&
            il2cpp.GetFieldOffset(proc, respCls, "ForceRespawnPending", off, false) && off >= 0x10 && off < 0x100;
        if (okForceRespawn) tmpForceRespawn = off - 0x10;

        const uintptr_t linkCls = findQClass("LinkedEntityComponent");
        const bool okDataIdx = linkCls != 0 &&
            il2cpp.GetFieldOffset(proc, linkCls, "DataIndex", off, false) && off >= 0x10 && off < 0x100;
        if (okDataIdx) tmpDataIdx = off - 0x10;

        const uintptr_t invCls = findQClass("InventoryComponent");
        const bool okInvRef = invCls != 0 &&
            il2cpp.GetFieldOffset(proc, invCls, "InventoryRef", off, false) && off >= 0x10 && off < 0x100;
        if (okInvRef) tmpInvRef = off - 0x10;

        if (!okSpLootSrc || !okSources || !okRoll || !okDespawnReal || !okForceRespawn || !okDataIdx || !okInvRef) {
            clsStaticPickupStaticInstanceData = 0;
            staticPickupOffsetsResolved = false;
            if (!staticPickupOffsetWarned) {
                staticPickupOffsetWarned = true;
                std::wstring missing;
                if (!okSpLootSrc) missing += L" StaticPickupStaticInstanceData.LootSource";
                if (!okSources) missing += L" LootSource.Sources";
                if (!okRoll) missing += L" LootContainerComponent.Roll";
                if (!okDespawnReal) missing += L" RespawnableEntityComponent.LastDespawnRealTime";
                if (!okForceRespawn) missing += L" RespawnableEntityComponent.ForceRespawnPending";
                if (!okDataIdx) missing += L" LinkedEntityComponent.DataIndex";
                if (!okInvRef) missing += L" InventoryComponent.InventoryRef";
                AppendDiag("GATHER", "WARN",
                           L"StaticPickup ECS offsets unavailable (pre-rolled pickup scaling disabled); missing:" + missing);
            }
            return;
        }
        clsStaticPickupStaticInstanceData = spCls;
        offStaticPickupLootSource = tmpSpLootSrc;
        offLootSourceSources = tmpSources;
        offLootContainerRoll = tmpRoll;
        offRespawnLastDespawnRealTime = tmpDespawnReal;
        offRespawnForcePending = tmpForceRespawn;
        offLinkedDataIndexDyn = tmpDataIdx;
        offInvCompInventoryRefDyn = tmpInvRef;
        staticPickupOffsetsResolved = true;
        staticPickupOffsetWarned = false;
    }

    bool ResolveGatherLootFieldOffsets() {
        if (gatherLootOffsetsResolved) {
            if (!staticPickupOffsetsResolved && il2cpp.IsInitialized()) {
                ResolveStaticPickupFieldOffsets();
            }
            return clsSpecificItemLoot != 0 && clsFilteredItemLoot != 0 && clsGoldLoot != 0;
        }
        if (!il2cpp.IsInitialized()) {
            return false;
        }
        auto findQClass = [&](const char* name) -> uintptr_t {
            uintptr_t c = il2cpp.FindClass(proc, "moon.quantum.forsaken.dll", "Quantum", name);
            if (c == 0) c = il2cpp.FindClass(proc, "", "Quantum", name);
            return c;
        };
        int32_t off = 0;
        int32_t tmpOffLootSourceEntries = 0;
        int32_t tmpOffLootEntryLoots = 0;
        int32_t tmpOffWeightLoot = 0;
        int32_t tmpOffLootProviderAmount = 0;
        int32_t tmpOffSpecificLootItem = 0;
        int32_t tmpOffFilteredLootFilter = 0;

        const uintptr_t lsCls = findQClass("LootSourceData");
        const bool okEntries = lsCls != 0 &&
            il2cpp.GetFieldOffset(proc, lsCls, "LootEntries", off, true) && off >= 0x10 && off < 0x200;
        if (okEntries) tmpOffLootSourceEntries = off;

        const uintptr_t leCls = findQClass("LootEntry");
        const bool okLoots = leCls != 0 &&
            il2cpp.GetFieldOffset(proc, leCls, "Loots", off, true) && off >= 0x10 && off < 0x200;
        if (okLoots) tmpOffLootEntryLoots = off;

        const uintptr_t wlCls = findQClass("WeightSelectionLoot");
        const bool okWeightLoot = wlCls != 0 &&
            il2cpp.GetFieldOffset(proc, wlCls, "Loot", off, true) && off >= 0x10 && off < 0x200;
        if (okWeightLoot) tmpOffWeightLoot = off;

        const uintptr_t lpCls = findQClass("LootProvider");
        const bool okAmount = lpCls != 0 &&
            il2cpp.GetFieldOffset(proc, lpCls, "Amount", off, true) && off >= 0x10 && off < 0x100;
        if (okAmount) tmpOffLootProviderAmount = off;

        const uintptr_t specCls = findQClass("SpecificItemLoot");
        const bool okSpecificItem = specCls != 0 &&
            il2cpp.GetFieldOffset(proc, specCls, "SpecificItem", off, true) && off >= 0x10 && off < 0x100;
        if (okSpecificItem) tmpOffSpecificLootItem = off;

        const uintptr_t filtCls = findQClass("FilteredItemLoot");
        const bool okFilteredFilter = filtCls != 0 &&
            il2cpp.GetFieldOffset(proc, filtCls, "Filter", off, true) && off >= 0x10 && off < 0x100;
        if (okFilteredFilter) tmpOffFilteredLootFilter = off;

        const uintptr_t goldCls = findQClass("GoldLoot");

        if (!okEntries || !okLoots || !okWeightLoot || !okAmount || !okSpecificItem || !okFilteredFilter || goldCls == 0) {
            clsSpecificItemLoot = 0;
            clsFilteredItemLoot = 0;
            clsGoldLoot = 0;
            gatherLootOffsetsResolved = false;
            if (!gatherLootOffsetWarned) {
                gatherLootOffsetWarned = true;
                std::wstring missing;
                if (!okEntries) missing += L" LootSourceData.LootEntries";
                if (!okLoots) missing += L" LootEntry.Loots";
                if (!okWeightLoot) missing += L" WeightSelectionLoot.Loot";
                if (!okAmount) missing += L" LootProvider.Amount";
                if (!okSpecificItem) missing += L" SpecificItemLoot.SpecificItem";
                if (!okFilteredFilter) missing += L" FilteredItemLoot.Filter";
                if (goldCls == 0) missing += L" GoldLoot";
                AppendDiag("GATHER", "WARN",
                           L"ResolveGatherLootFieldOffsets failed; missing:" + missing);
            }
            return false;
        }
        offLootSourceEntries = tmpOffLootSourceEntries;
        offLootEntryLoots = tmpOffLootEntryLoots;
        offWeightLoot = tmpOffWeightLoot;
        offLootProviderAmount = tmpOffLootProviderAmount;
        offSpecificLootItem = tmpOffSpecificLootItem;
        offFilteredLootFilter = tmpOffFilteredLootFilter;
        clsSpecificItemLoot = specCls;
        clsFilteredItemLoot = filtCls;
        clsGoldLoot = goldCls;
        gatherLootOffsetsResolved = true;
        gatherLootOffsetWarned = false;
        ResolveStaticPickupFieldOffsets();
        return true;
    }

    bool ResolveSimTargets() {
        if (simTargets.targetsResolved) {
            ResolveShortcutTriggerTarget();
            ResolveVendorRestockTarget();
            ResolveCoreUnlockTargets();
            ResolveLoadoutTargets();
            ResolveCleanseWorldTarget();
            return true;
        }
        if (!il2cpp.IsInitialized()) {
            return false;
        }
        if (simTargets.cmdSysClass == 0) {
            simTargets.cmdSysClass = il2cpp.FindClass(
                proc, "moon.quantum.forsaken.dll", "Quantum", "CommandProcessingSystem");
            if (simTargets.cmdSysClass == 0) {
                simTargets.cmdSysClass = il2cpp.FindClass(proc, "", "Quantum", "CommandProcessingSystem");
            }
        }
        if (simTargets.invApiClass == 0) {
            simTargets.invApiClass = il2cpp.FindClass(
                proc, "moon.quantum.forsaken.dll", "Quantum", "InventoryAPI");
            if (simTargets.invApiClass == 0) {
                simTargets.invApiClass = il2cpp.FindClass(proc, "", "Quantum", "InventoryAPI");
            }
        }
        if (simTargets.assetOptClass == 0) {
            simTargets.assetOptClass = il2cpp.FindClass(
                proc, "moon.quantum.forsaken.dll", "Quantum", "AssetResolutionOptimization");
            if (simTargets.assetOptClass == 0) {
                simTargets.assetOptClass = il2cpp.FindClass(proc, "", "Quantum", "AssetResolutionOptimization");
            }
        }
        if (simTargets.heroItemDataClass == 0) {
            simTargets.heroItemDataClass = il2cpp.FindClass(
                proc, "moon.quantum.forsaken.dll", "Quantum", "HeroItemData");
            if (simTargets.heroItemDataClass == 0) {
                simTargets.heroItemDataClass = il2cpp.FindClass(proc, "", "Quantum", "HeroItemData");
            }
        }
        if (simTargets.rcdaApiClass == 0) {
            simTargets.rcdaApiClass = il2cpp.FindClass(
                proc, "moon.quantum.forsaken.dll", "Quantum", "RuntimeCharacterDataAPI");
            if (simTargets.rcdaApiClass == 0) {
                simTargets.rcdaApiClass = il2cpp.FindClass(proc, "", "Quantum", "RuntimeCharacterDataAPI");
            }
        }

        Il2CppMethodDesc upd{}, createInto{}, addGold{}, removeGold{}, markItemKnown{};
        uintptr_t slotAddr = 0, curSlotPtr = 0;
        if (simTargets.cmdSysClass != 0 &&
            simTargets.invApiClass != 0 &&
            simTargets.assetOptClass != 0 &&
            simTargets.heroItemDataClass != 0 &&
            il2cpp.FindMethod(proc, simTargets.cmdSysClass, "Update", 1, upd) &&
            upd.slot < 512 &&
            il2cpp.ResolveVtableSlotAddr(
                proc, simTargets.cmdSysClass, upd.slot, slotAddr, curSlotPtr, upd.methodInfo) &&
            il2cpp.FindMethod(proc, simTargets.invApiClass, "CreateInto", 8, createInto) &&
            il2cpp.FindMethod(proc, simTargets.invApiClass, "AddGold", 5, addGold) &&
            il2cpp.FindMethod(proc, simTargets.invApiClass, "RemoveGold", 3, removeGold)) {
            simTargets.vtableSlotAddr = slotAddr;
            simTargets.origUpdate = upd.methodPointer;
            simTargets.fnCreateInto = createInto.methodPointer;
            simTargets.fnAddGold = addGold.methodPointer;
            simTargets.fnRemoveGold = removeGold.methodPointer;
            if (simTargets.rcdaApiClass != 0 &&
                il2cpp.FindMethod(proc, simTargets.rcdaApiClass, "MarkItemKnown", 4, markItemKnown) &&
                ProcessMemory::IsValidUserAddress(markItemKnown.methodPointer)) {
                simTargets.fnMarkItemKnown = markItemKnown.methodPointer;
            }
            simTargets.targetsResolved = true;
            ResolveShortcutTriggerTarget();
            ResolveVendorRestockTarget();
            ResolveCoreUnlockTargets();
            ResolveLoadoutTargets();
            ResolveCleanseWorldTarget();
#ifdef NRFW_COOP_SYNC_PROTO
            ResolveCoopSyncTargets();
#endif
            return true;
        }
        return false;
    }

#ifdef NRFW_COOP_SYNC_PROTO
    bool ResolveCoopSyncTargets() {
        if (simTargets.coopSyncReady) return true;
        // Strict PE guard for verified Build 27544212 (36880) RVAs.
        if (upgrade_costs::FindProfile(proc, gameAssembly) != &upgrade_costs::kBuild36880) {
            return false;
        }
        if (simTargets.moonCmdClass == 0) {
            simTargets.moonCmdClass = il2cpp.FindClass(
                proc, "moon.quantum.forsaken.dll", "Quantum", "MoonQuantumCommand");
            if (simTargets.moonCmdClass == 0) {
                simTargets.moonCmdClass = il2cpp.FindClass(proc, "", "Quantum", "MoonQuantumCommand");
            }
        }
        uint32_t objNewRva = 0;
        if (simTargets.fnObjectNew == 0 &&
            il2cpp.FindExportRva(proc, gameAssembly.base, "il2cpp_object_new", objNewRva) &&
            objNewRva > 0 && objNewRva < gameAssembly.size) {
            simTargets.fnObjectNew = gameAssembly.base + objNewRva;
        }
        if (simTargets.moonCmdClass == 0 || simTargets.fnObjectNew == 0) {
            return false;
        }
        simTargets.fnMoonCmdCtor         = gameAssembly.base + 0xd28834u;
        simTargets.fnBitStreamReadUShort = gameAssembly.base + 0x1ae5e2cu;
        simTargets.fnCheatCmdSerialize   = gameAssembly.base + 0x8c67f8u;
        simTargets.fnSendCommand         = gameAssembly.base + 0x3a07bd8u;
        simTargets.fnGetCommandCount     = gameAssembly.base + 0x8c3e70u;
        simTargets.fnGetCommand          = gameAssembly.base + 0x8c4a1cu;
        simTargets.coopSyncReady = true;
        return true;
    }

    void FillCoopSyncConfig(SimBridgeMailbox::CoopSyncProto& p, const ActiveWorldContext* liveWorld) const {
        p.enabled               = simTargets.coopSyncReady ? 1u : 0u;
        p.game                  = liveWorld ? liveWorld->game : activeWorld.game;
        p.moonCmdClass          = simTargets.moonCmdClass;
        p.fnObjectNew           = simTargets.fnObjectNew;
        p.fnMoonCmdCtor         = simTargets.fnMoonCmdCtor;
        p.fnBitStreamReadUShort = simTargets.fnBitStreamReadUShort;
        p.fnCheatCmdSerialize   = simTargets.fnCheatCmdSerialize;
        p.fnSendCommand         = simTargets.fnSendCommand;
        p.fnGetCommandCount     = simTargets.fnGetCommandCount;
        p.fnGetCommand          = simTargets.fnGetCommand;
        p.fnFindAsset           = simTargets.fnFindAsset;
        p.findAssetSlot         = simTargets.findAssetSlot;
        p.fnCreateInto          = simTargets.fnCreateInto;
        p.heroItemDataClass     = simTargets.heroItemDataClass;
        p.compPlayerController  = compIds.playerController;
        p.compHealth            = compIds.health;
        p.compStamina           = compIds.stamina;
        p.compFocus             = compIds.focus;
        p.compSpecialState      = compIds.specialState;
        p.compAiTargetable      = compIds.aiTargetable;
        p.localPlayerRef        = liveWorld ? liveWorld->playerRef : activeWorld.playerRef;
    }

    bool RefreshCoopSyncState(const ActiveWorldContext* liveWorld = nullptr) {
        if (!simBridgeInstalled || !ProcessMemory::IsValidUserAddress(simRemoteBase)) {
            lastCoopSyncState = {};
            return false;
        }
        SimBridgeMailbox mb{};
        if (!ReadInstalledBridge(mb)) {
            return false;
        }
        // Keep game/localPlayerRef/asset targets synced when idle.
        if (mb.pendingSeq == mb.handledSeq && mb.inHookCount == 0 && simTargets.coopSyncReady && liveWorld) {
            if (mb.coopSync.game != liveWorld->game ||
                mb.coopSync.localPlayerRef != liveWorld->playerRef ||
                mb.coopSync.fnFindAsset != simTargets.fnFindAsset ||
                mb.coopSync.findAssetSlot != simTargets.findAssetSlot ||
                mb.coopSync.heroItemDataClass != simTargets.heroItemDataClass) {
                SimBridgeMailbox::CoopSyncProto updated = mb.coopSync;
                FillCoopSyncConfig(updated, liveWorld);
                // Never overwrite hook-owned selfTestState (+0x04)! Write game (+0x08)..txOp (+0x8C).
                constexpr size_t cfgStart = offsetof(SimBridgeMailbox::CoopSyncProto, game);
                constexpr size_t cfgLen = offsetof(SimBridgeMailbox::CoopSyncProto, txOp) - cfgStart;
                const uintptr_t coopBase = simRemoteBase + kSimBridgePageSz + offsetof(SimBridgeMailbox, coopSync);
                proc.WriteBytes(coopBase + cfgStart,
                                reinterpret_cast<const uint8_t*>(&updated) + cfgStart,
                                cfgLen);
                if (updated.enabled != mb.coopSync.enabled) {
                    proc.Write<uint32_t>(coopBase + offsetof(SimBridgeMailbox::CoopSyncProto, enabled),
                                         updated.enabled);
                }
                mb.coopSync.enabled = updated.enabled;
                std::memcpy(reinterpret_cast<uint8_t*>(&mb.coopSync) + cfgStart,
                            reinterpret_cast<const uint8_t*>(&updated) + cfgStart, cfgLen);
            }
        }
        lastCoopSyncState = mb.coopSync;
        return mb.coopSync.enabled != 0;
    }

    SimInvokeStatus SendCoopSyncCommand(
        const ActiveWorldContext& world,
        uint32_t txOp,
        uint32_t targetPlayer,
        uint32_t mask,
        uint64_t param1,
        uint32_t param2,
        SimBridgeMailbox& outMb) {
        if (!simTargets.coopSyncReady && !ResolveCoopSyncTargets()) {
            return SimInvokeStatus::NotReady;
        }
        SimBridgeMailbox req{};
        req.op = kSimOpCoopSend;
        std::memcpy(&req.heroEntity, &world.hero, sizeof(EntityRef));
        FillCoopSyncConfig(req.coopSync, &world);
        req.coopSync.txOp = txOp;
        req.coopSync.txTargetPlayer = targetPlayer;
        req.coopSync.txMask = mask;
        req.coopSync.txParam1 = param1;
        req.coopSync.txParam2 = param2;
        return InvokeSimBridge(req, outMb, 1500);
    }
#endif

    bool RefreshAssetLookupTarget() {
        if (!simTargets.targetsResolved || simTargets.assetOptClass == 0) {
            return false;
        }
        uintptr_t sf = 0;
        if (!il2cpp.GetStaticFields(proc, simTargets.assetOptClass, sf)) {
            return false;
        }
        uintptr_t slotPtr = 0;
        uintptr_t fnPtr = 0;
        if (!proc.ReadPointer(sf, slotPtr) || !ProcessMemory::IsValidUserAddress(slotPtr) ||
            !proc.ReadPointer(slotPtr, fnPtr) || !ProcessMemory::IsValidUserAddress(fnPtr)) {
            return false;
        }
        simTargets.findAssetSlot = slotPtr;
        simTargets.fnFindAsset = fnPtr;
        return true;
    }

    bool IsCurrentBridge(const SimBridgeMailbox& mb) const {
        return mb.magic == kSimBridgeMagic && mb.stubVersion == kSimBridgeVersion &&
               mb.layoutTag == kSimBridgeLayout && mb.origUpdate == simTargets.origUpdate;
    }

    bool SlotStillPointsTo(uintptr_t expected) const {
        uintptr_t live = 0;
        return ProcessMemory::IsValidUserAddress(expected) &&
               proc.ReadPointer(simTargets.vtableSlotAddr, live) && live == expected;
    }

    bool ReadInstalledBridge(SimBridgeMailbox& mb) const {
        if (!simBridgeInstalled || !SlotStillPointsTo(simRemoteBase) ||
            !proc.Read(simRemoteBase + kSimBridgePageSz, mb) || !IsCurrentBridge(mb)) {
            return false;
        }
        const auto& owner = mb.toggles.binding;
        if (!toggleBinding.window) {
            // We may have adopted an idle bridge but never bound a toggle.
            // Another window could have taken it over in the meantime.
            return !OtherOwnerIsLive(owner) &&
                   !OtherOwnerIsLive(mb.qolToggles.binding) &&
                   !OtherOwnerIsLive(mb.weightless.binding) &&
                   !OtherOwnerIsLive(mb.multipliers.binding);
        }
        return owner.window == toggleBinding.window && owner.pid == toggleBinding.pid &&
               owner.tid == toggleBinding.tid;
    }

    template<class BindingT>
    bool OtherOwnerIsLive(const BindingT& binding) const {
        if (!binding.window || !binding.tid || !binding.pid) {
            return false;
        }
        DWORD pid = 0;
        const DWORD tid = GetWindowThreadProcessId(reinterpret_cast<HWND>(binding.window), &pid);
        return tid == binding.tid && pid == binding.pid &&
               (binding.window != ownerWindow || pid != GetCurrentProcessId());
    }

    template<class BindingT>
    bool ToggleFrameRetired(const BindingT& old, size_t i, const ActiveWorldContext& world) const {
        const auto& ecs = i == 0 ? world.verEcs : world.predEcs;
        const auto frame = i == 0 ? world.verifiedFrame : world.predictedFrame;
        if (!ecs.heroValid || ecs.frame != frame || ecs.hero != world.hero) {
            return false;
        }
        if (old.frames[i] != frame) {
            return true;
        }
        if (old.hero == world.hero) {
            return false;
        }
        EntityRef live{};
        return !old.hero.IsActive() || old.hero.index >= ecs.capacity ||
            (proc.Read(ecs.pInfo + size_t(old.hero.index) * kEntityInfoStride, live) &&
             live.version != old.hero.version);
    }

    UpgradeRecovery ResolveUpgradeRecovery() const {
        const auto* profile = upgrade_costs::FindProfile(proc, gameAssembly);
        if (!profile) return {};
        ModuleInfo module{};
        uint32_t write = 0, flush = 0;
        if (!proc.GetModuleInfo(L"kernelbase.dll", module) ||
            !il2cpp.FindExportRva(proc, module.base, "WriteProcessMemory", write) ||
            !il2cpp.FindExportRva(proc, module.base, "FlushInstructionCache", flush) ||
            write >= module.size || flush >= module.size) return {};
        return {gameAssembly.base, module.base + write, module.base + flush, profile};
    }

    bool EnsureSimBridgeInstalled(const ActiveWorldContext* liveWorld = nullptr) {
        return InstallBridgeForSession(liveWorld, [this] { return StillWritable(); });
    }

    // Recheck the session at each publication boundary. Recovery tests supply
    // a fixed fixture identity independent of the live game session resolver.
    template<class ValidateSession>
    bool InstallBridgeForSession(const ActiveWorldContext* liveWorld, ValidateSession validSession) {
        if (!validSession()) {
            SetBridgeDiag(L"InstallBridge: session no longer valid");
            return false;
        }
        if (!simTargets.targetsResolved && !ResolveSimTargets()) {
            SetBridgeDiag(L"InstallBridge: ResolveSimTargets failed");
            return false;
        }
        if (!RefreshAssetLookupTarget()) {
            SetBridgeDiag(L"InstallBridge: RefreshAssetLookupTarget failed");
            return false;
        }
        if (simBridgeInstalled && ProcessMemory::IsValidUserAddress(simRemoteBase)) {
            // Do NOT tear fnFindAsset/findAssetSlot while an op may be in flight;
            // InvokeSimBridge() refreshes them strictly after pendingSeq == handledSeq && inHookCount == 0.
            SimBridgeMailbox mb{};
            if (ReadInstalledBridge(mb)) {
                return true;
            }
            SetBridgeDiag(L"InstallBridge: installed bridge no longer readable/current; reinstalling");
            simBridgeInstalled = false;
            simRemoteBase = 0;
        }

        uintptr_t curVtablePtr = 0;
        simTargets.recovery = ResolveUpgradeRecovery();
        if (gameAssembly.base) {
            simTargets.instagibSite = simTargets.recovery.profile
                ? instagib::Resolve(proc, il2cpp, gameAssembly,
                    simTargets.recovery.writeSelf, simTargets.recovery.flushSelf)
                : instagib::Site{};
        }
        toggleBinding = {};
        toggleRequestPublished = false;
        qolToggleBinding = {};
        publishedQolToggles = 0;
        weightlessBinding = {};
        publishedWeightless = 0;
        multipliersBinding = {};
        publishedMultipliers = 0;
        publishedExpMultFp = kFpOne;
        publishedInsightMultFp = kFpOne;
        if (!proc.ReadPointer(simTargets.vtableSlotAddr, curVtablePtr) ||
            !ProcessMemory::IsValidUserAddress(curVtablePtr)) {
            SetBridgeDiag(L"InstallBridge: failed reading vtableSlotAddr");
            return false;
        }

        if (!validSession()) {
            SetBridgeDiag(L"InstallBridge: session invalidated before vtable inspection");
            return false;
        }
        // Never detach a previous update callback while it is still the only
        // path that can undo an effect. Retry on the next installation tick.
        if (curVtablePtr != simTargets.origUpdate) {
            uintptr_t mbAddr = curVtablePtr + kSimBridgePageSz;
            SimBridgeMailbox old{};
            bool matched = proc.Read(mbAddr, old) && old.magic == kSimBridgeMagic &&
                           old.origUpdate == simTargets.origUpdate;
            auto tryProbe = [&](size_t off, uint32_t minVer, uint32_t maxVer, uint32_t reqLayout) {
                if (matched || off == kSimBridgePageSz) return;
                const uintptr_t candAddr = curVtablePtr + off;
                SimBridgeMailbox cand{};
                if (proc.Read(candAddr, cand) &&
                    cand.magic == kSimBridgeMagic &&
                    cand.origUpdate == simTargets.origUpdate &&
                    cand.stubVersion >= minVer && cand.stubVersion <= maxVer &&
                    (reqLayout == 0u || cand.layoutTag == reqLayout)) {
                    mbAddr = candAddr;
                    old = cand;
                    matched = true;
                }
            };
            // Drain compatibility across v3-v9 (+0x1000), standard (+0x2000), and proto (+0x3000).
            tryProbe(0x1000u, 3u, 9u, 0u);
            tryProbe(0x2000u, 10u, kSimBridgeVersion, 0u);
            tryProbe(0x3000u, 12u, 12u, 0x434C4754u);
            tryProbe(0x3000u, 13u, 13u, 0x454C4754u);
            if (!matched || old.inHookCount != 0) {
                SetBridgeDiag(matched ? (L"InstallBridge: old bridge busy inHookCount=" + std::to_wstring(old.inHookCount))
                                      : L"InstallBridge: unknown vtable hook (magic/origUpdate mismatch)");
                return false;
            }
            const bool current = IsCurrentBridge(old);
            const bool legacy = (old.stubVersion >= 3 && old.stubVersion <= 7 && old.layoutTag == 0) ||
                                (old.stubVersion == 8 && (old.layoutTag == 0x334C4754u || old.layoutTag == 0x344C4754u)) ||
                                (old.stubVersion == 9 && (old.layoutTag == 0x354C4754u || old.layoutTag == 0x364C4754u)) ||
                                (old.stubVersion == 10 && (old.layoutTag == 0x374C4754u || old.layoutTag == 0x384C4754u)) ||
                                (old.stubVersion == 11 && (old.layoutTag == 0x394C4754u || old.layoutTag == 0x414C4754u)) ||
                                (old.stubVersion == 12 && (old.layoutTag == 0x424C4754u || old.layoutTag == 0x434C4754u)) ||
                                (old.stubVersion == 13 && (old.layoutTag == 0x444C4754u || old.layoutTag == 0x454C4754u));
            if (!current && !legacy) {
                SetBridgeDiag(L"InstallBridge: rejected unknown stubVersion=" + std::to_wstring(old.stubVersion) +
                              L" layoutTag=" + std::to_wstring(old.layoutTag));
                return false;
            }
            // In the alternate v6 layout the first 16 bytes at +0x328 hold
            // two shortcut pointers. It has no bound window or toggle state.
            const bool hasToggleBinding = old.stubVersion >= 6 && old.toggles.binding.window != 0;
            BridgeQolToggles oldQol{};
            const bool hasQolBlock = old.stubVersion >= 8 && old.stubVersion <= kSimBridgeVersion;
            if (hasQolBlock) {
                if (old.stubVersion == 8 || old.stubVersion == 9) {
                    // v8/v9 predated fnGetAttributeCores..miTryUnlockCoreFromIchor (32B before qolToggles).
                    std::memcpy(&oldQol,
                                reinterpret_cast<const uint8_t*>(&old) + offsetof(SimBridgeMailbox, fnGetAttributeCores),
                                sizeof(oldQol));
                } else {
                    oldQol = old.qolToggles;
                }
            }
            const bool hasQolBinding = hasQolBlock && oldQol.binding.window != 0;
            const bool hasWeightlessBinding = old.stubVersion >= 11 &&
                                              old.weightless.binding.window != 0;
            const bool hasMultipliersBinding = old.stubVersion >= 12 &&
                                               old.multipliers.binding.window != 0;
            if ((hasToggleBinding && OtherOwnerIsLive(old.toggles.binding)) ||
                (hasQolBinding && OtherOwnerIsLive(oldQol.binding)) ||
                (hasWeightlessBinding && OtherOwnerIsLive(old.weightless.binding)) ||
                (hasMultipliersBinding && OtherOwnerIsLive(old.multipliers.binding))) {
                SetBridgeDiag(L"InstallBridge: another live owner window holds the bridge");
                return false;
            }
            if (!validSession() || !SlotStillPointsTo(curVtablePtr)) {
                SetBridgeDiag(L"InstallBridge: session/slot changed before old bridge handling");
                return false;
            }
            if (old.pendingSeq != old.handledSeq) {
                // Do not let a paused request from a dead owner run on resume.
                proc.Write<uint32_t>(mbAddr + offsetof(SimBridgeMailbox, cancelled), 1);
                SetBridgeDiag(L"InstallBridge: old bridge has pendingSeq=" + std::to_wstring(old.pendingSeq) +
                              L" != handledSeq=" + std::to_wstring(old.handledSeq) + L"; marked cancelled");
                return false;
            }
            if (old.stubVersion >= 13 && oldQol.instagibOwned) {
                proc.Write<uint32_t>(mbAddr + offsetof(SimBridgeMailbox, qolToggles), 0);
                SetBridgeDiag(L"InstallBridge: waiting for previous instagib release");
                return false;
            }
            bool replacedCurrent = false;
            if (current) {
                // Reuse only the same implementation, even if another build
                // happens to share our version and structure layout.
                const auto expected = BuildSimBridgeStub(simTargets.recovery, simTargets.instagibSite);
                std::vector<uint8_t> actual(expected.size());
                const bool readOk = !expected.empty() && expected.size() <= kSimBridgePageSz &&
                                    proc.ReadBytes(curVtablePtr, actual.data(), actual.size());
                if (!readOk || !validSession() || !SlotStillPointsTo(curVtablePtr)) {
                    SetBridgeDiag(readOk ? L"InstallBridge: session/slot changed during stub verify"
                                         : L"InstallBridge: failed reading existing stub bytes");
                    return false;
                }
                if (actual == expected) {
                    proc.Write<uint32_t>(mbAddr + offsetof(SimBridgeMailbox, qolToggles), 0);
                    proc.Write<uint32_t>(mbAddr + offsetof(SimBridgeMailbox, weightless), 0);
                    proc.Write<uint32_t>(mbAddr + offsetof(SimBridgeMailbox, multipliers), 0);
                    proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, fnForceRestockVendors), simTargets.fnForceRestockVendors);
                    proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, miForceRestockVendors), simTargets.miForceRestockVendors);
                    proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, fnGetAttributeCores), simTargets.fnGetAttributeCores);
                    proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, miGetAttributeCores), simTargets.miGetAttributeCores);
                    proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, fnTryUnlockCoreFromIchor), simTargets.fnTryUnlockCoreFromIchor);
                    proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, miTryUnlockCoreFromIchor), simTargets.miTryUnlockCoreFromIchor);
                    proc.WriteBytes(mbAddr + offsetof(SimBridgeMailbox, loadoutFns), simTargets.loadoutFns, sizeof(simTargets.loadoutFns));
                    proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, fnCleanseWorld), simTargets.fnCleanseWorld);
                    proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, miCleanseWorld), simTargets.miCleanseWorld);
                    // Preserve owned bits and deferred copies until each live
                    // frame has acknowledged the release. BindToggles enforces it.
                    if (!proc.Write<uint32_t>(mbAddr + offsetof(SimBridgeMailbox, toggles), 0) ||
                        !proc.Write<uint32_t>(mbAddr + offsetof(SimBridgeMailbox, toggles) +
                                                  offsetof(BridgeToggles, upgradeBudget), 0)) {
                        SetBridgeDiag(L"InstallBridge: failed clearing reused toggles header");
                        return false;
                    }
                    // ResolveSimTargets returned the same process's static game
                    // functions. InvokeSimBridge refreshes dynamic pointers at idle.
                    if (!proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, fnCreateInto), simTargets.fnCreateInto) ||
                        !proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, fnAddGold), simTargets.fnAddGold) ||
                        !proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, fnRemoveGold), simTargets.fnRemoveGold)) {
                        SetBridgeDiag(L"InstallBridge: failed refreshing reused function pointers");
                        return false;
                    }
                    simRemoteBase = curVtablePtr;
                    simBridgeInstalled = true;
                    pendingCopyCleanupArmed = (old.toggles.pendingCopy != 0);
                    SetBridgeDiag(L"InstallBridge: reused current v" + std::to_wstring(old.stubVersion) +
                                  L" bridge (pendingCopy=" + std::to_wstring(old.toggles.pendingCopy) + L")", "INFO");
                    UpdateDiagRuntimeState(liveWorld, &old);
                    return true;
                }
                replacedCurrent = true;
                AppendDiag("BRIDGE", "INFO",
                           L"InstallBridge: current v" + std::to_wstring(old.stubVersion) +
                           L" stub bytes differ from expected; draining and replacing");
            }
            // The v6/v7+ owner checks clear requests themselves. Neither overlay
            // the old toggle storage nor disconnect it before every active block drains.
            if (hasToggleBinding) {
                // A v12 -> v13 upgrade must also drain an F7-only callback.
                // Its per-frame flag masks can all be empty during recovery.
                if (old.stubVersion >= 8 && (old.toggles.upgradeActive || old.toggles.upgradeMask)) {
                    proc.Write<uint32_t>(mbAddr + offsetof(SimBridgeMailbox, toggles) +
                                         offsetof(BridgeToggles, upgradeBudget), 0);
                    SetBridgeDiag(L"InstallBridge: waiting for previous F7 release");
                    return false;
                }
                if (old.toggles.requested) {
                    SetBridgeDiag(L"InstallBridge: old bridge still has toggles.requested=" +
                                  std::to_wstring(old.toggles.requested));
                    return false;
                }
                for (size_t i = 0; i < 2; ++i) {
                    if (old.toggles.owned[i] &&
                        (!liveWorld || !ToggleFrameRetired(old.toggles.binding, i, *liveWorld))) {
                        SetBridgeDiag(L"InstallBridge: old bridge owned[" + std::to_wstring(i) + L"]=" +
                                      std::to_wstring(old.toggles.owned[i]) + L" not yet retired");
                        return false;
                    }
                }
                if (!old.toggles.owned[0] && !old.toggles.owned[1] && old.toggles.pendingCopy != 0) {
                    if (!liveWorld) {
                        SetBridgeDiag(L"InstallBridge: old bridge has pendingCopy=" +
                                      std::to_wstring(old.toggles.pendingCopy) + L" without liveWorld");
                        return false;
                    }
                    const uint8_t remaining = PruneCleanPendingCopy(
                        mbAddr + offsetof(SimBridgeMailbox, toggles), old, *liveWorld);
                    if (remaining != 0 && !ToggleFrameRetired(old.toggles.binding, 1, *liveWorld)) {
                        SetBridgeDiag(L"InstallBridge: old bridge pendingCopy=" +
                                      std::to_wstring(remaining) + L" still dirty and frame not retired");
                        return false;
                    }
                }
            }
            if (hasQolBinding) {
                if (oldQol.requested) {
                    SetBridgeDiag(L"InstallBridge: old bridge still has qolToggles.requested=" +
                                  std::to_wstring(oldQol.requested));
                    return false;
                }
                for (size_t i = 0; i < 2; ++i) {
                    if (oldQol.owned[i] &&
                        (!liveWorld || !ToggleFrameRetired(oldQol.binding, i, *liveWorld))) {
                        SetBridgeDiag(L"InstallBridge: old bridge qolToggles.owned[" + std::to_wstring(i) + L"]=" +
                                      std::to_wstring(oldQol.owned[i]) + L" not yet retired");
                        return false;
                    }
                }
            }
            if (hasWeightlessBinding) {
                if (old.weightless.requested) {
                    SetBridgeDiag(L"InstallBridge: old bridge still has weightless.requested=" +
                                  std::to_wstring(old.weightless.requested));
                    return false;
                }
                for (size_t i = 0; i < 2; ++i) {
                    if (old.weightless.owned[i] &&
                        (!liveWorld || !ToggleFrameRetired(old.weightless.binding, i, *liveWorld))) {
                        SetBridgeDiag(L"InstallBridge: old bridge weightless.owned[" + std::to_wstring(i) + L"]=" +
                                      std::to_wstring(old.weightless.owned[i]) + L" not yet retired");
                        return false;
                    }
                }
            }
            if (hasMultipliersBinding) {
                if (old.multipliers.requested) {
                    SetBridgeDiag(L"InstallBridge: old bridge still has multipliers.requested=" +
                                  std::to_wstring(old.multipliers.requested));
                    return false;
                }
                for (size_t i = 0; i < 2; ++i) {
                    if (old.multipliers.owned[i] &&
                        (!liveWorld || !ToggleFrameRetired(old.multipliers.binding, i, *liveWorld))) {
                        SetBridgeDiag(L"InstallBridge: old bridge multipliers.owned[" + std::to_wstring(i) + L"]=" +
                                      std::to_wstring(old.multipliers.owned[i]) + L" not yet retired");
                        return false;
                    }
                }
            }
            if (!validSession() || !SlotStillPointsTo(curVtablePtr) ||
                !proc.Write<uintptr_t>(simTargets.vtableSlotAddr, simTargets.origUpdate)) {
                SetBridgeDiag(L"InstallBridge: failed restoring origUpdate during drain-and-replace");
                return false;
            }
            AppendDiag("BRIDGE", "INFO",
                       replacedCurrent ? L"InstallBridge: detached mismatched current bridge for replacement"
                                       : (L"InstallBridge: detached legacy v" + std::to_wstring(old.stubVersion) + L" bridge for replacement"));
        }

        const std::vector<uint8_t> stub = BuildSimBridgeStub(simTargets.recovery, simTargets.instagibSite);
        if (stub.empty() || stub.size() > kSimBridgePageSz) {
            SetBridgeDiag(L"InstallBridge: BuildSimBridgeStub returned invalid size");
            return false;
        }

        const uintptr_t remote = proc.AllocRemoteMemory(kSimBridgeAllocSz, PAGE_READWRITE);
        if (!ProcessMemory::IsValidUserAddress(remote)) {
            SetBridgeDiag(L"InstallBridge: AllocRemoteMemory failed");
            return false;
        }

        std::vector<uint8_t> codePage(kSimBridgePageSz, 0xCC);
        std::memcpy(codePage.data(), stub.data(), stub.size());

        SimBridgeMailbox mb{};
        mb.magic = kSimBridgeMagic;
        mb.stubVersion = kSimBridgeVersion;
        mb.layoutTag = kSimBridgeLayout;
        mb.origUpdate = simTargets.origUpdate;
        mb.fnFindAsset = simTargets.fnFindAsset;
        mb.findAssetSlot = simTargets.findAssetSlot;
        mb.fnCreateInto = simTargets.fnCreateInto;
        mb.fnAddGold = simTargets.fnAddGold;
        mb.fnRemoveGold = simTargets.fnRemoveGold;
        mb.heroItemDataClass = simTargets.heroItemDataClass;
        mb.fnMarkItemKnown = simTargets.fnMarkItemKnown;
        mb.fnForceRestockVendors = simTargets.fnForceRestockVendors;
        mb.miForceRestockVendors = simTargets.miForceRestockVendors;
        mb.fnGetAttributeCores = simTargets.fnGetAttributeCores;
        mb.miGetAttributeCores = simTargets.miGetAttributeCores;
        mb.fnTryUnlockCoreFromIchor = simTargets.fnTryUnlockCoreFromIchor;
        mb.miTryUnlockCoreFromIchor = simTargets.miTryUnlockCoreFromIchor;
        std::memcpy(mb.loadoutFns, simTargets.loadoutFns, sizeof(mb.loadoutFns));
        mb.fnCleanseWorld = simTargets.fnCleanseWorld;
        mb.miCleanseWorld = simTargets.miCleanseWorld;
        mb.cancelled = 0;
#ifdef NRFW_COOP_SYNC_PROTO
        FillCoopSyncConfig(mb.coopSync, liveWorld);
#endif

        if (!proc.WriteBytes(remote, codePage.data(), codePage.size()) ||
            !proc.Write<SimBridgeMailbox>(remote + kSimBridgePageSz, mb) ||
            !proc.ProtectRemoteMemory(remote, kSimBridgePageSz, PAGE_EXECUTE_READ) ||
            !proc.FlushRemoteInstructionCache(remote, kSimBridgePageSz)) {
            proc.FreeRemoteMemory(remote);
            SetBridgeDiag(L"InstallBridge: failed writing/protecting remote stub");
            return false;
        }

        if (!validSession() || !SlotStillPointsTo(simTargets.origUpdate) ||
            !proc.Write<uintptr_t>(simTargets.vtableSlotAddr, remote)) {
            proc.FreeRemoteMemory(remote);
            SetBridgeDiag(L"InstallBridge: failed publishing vtable slot");
            return false;
        }

        simRemoteBase = remote;
        simBridgeInstalled = true;
        pendingCopyCleanupArmed = false;
        SetBridgeDiag(L"InstallBridge: installed new v" + std::to_wstring(kSimBridgeVersion) + L" bridge", "INFO");
        UpdateDiagRuntimeState(liveWorld, &mb);
        return true;
    }

    void UninstallSimBridge() {
        SimBridgeMailbox current{};
        if (!proc.IsAttached() || !proc.IsProcessAlive() || !ReadInstalledBridge(current)) {
            simBridgeInstalled = false;
            simRemoteBase = 0;
            pendingCopyCleanupArmed = false;
            return;
        }
        // Allow Update to undo our bits before disconnecting it. A paused game
        // cannot acknowledge yet. Leave the cancelled bridge in place in that
        // case so the first update on resume can still finish the release.
        const uintptr_t mbAddr = simRemoteBase + kSimBridgePageSz;
        proc.Write<uint32_t>(mbAddr + offsetof(SimBridgeMailbox, cancelled), 1);
        proc.Write<uint32_t>(ToggleAddress(), 0);
        proc.Write<uint32_t>(ToggleAddress() + offsetof(BridgeToggles, upgradeBudget), 0);
        proc.Write<uint32_t>(QolToggleAddress(), 0);
        proc.Write<uint32_t>(WeightlessAddress(), 0);
        proc.Write<uint32_t>(MultipliersAddress(), 0);
        bool restored = false;
        SimBridgeMailbox lastMb{};
        const ULONGLONG start = GetTickCount64();
        do {
            SimBridgeMailbox mb{};
            if (!ReadInstalledBridge(mb)) {
                break;
            }
            if (!mb.inHookCount && !mb.toggles.requested && mb.toggles.pendingCopy != 0 &&
                !mb.toggles.owned[0] && !mb.toggles.owned[1] &&
                lastKnownWorld.predictedFrame != 0 &&
                mb.toggles.binding.frames[1] == lastKnownWorld.predictedFrame &&
                mb.toggles.binding.hero == lastKnownWorld.hero) {
                ActiveWorldContext probe = lastKnownWorld;
                probe.predEcs = {};
                if (InitFrameEcsHeader(proc, probe.predictedFrame, probe.predEcs) &&
                    BindHeroToFrameCache(proc, probe.predEcs, probe.hero)) {
                    PruneCleanPendingCopy(ToggleAddress(), mb, probe);
                    if (!ReadInstalledBridge(mb)) {
                        break;
                    }
                }
            }
            lastMb = mb;
            if (!mb.inHookCount && !mb.toggles.requested && !mb.toggles.NeedsRelease() &&
                !mb.qolToggles.requested && !mb.qolToggles.owned[0] && !mb.qolToggles.owned[1] &&
                !mb.qolToggles.instagibOwned &&
                !mb.weightless.requested && !mb.weightless.owned[0] && !mb.weightless.owned[1] &&
                !mb.multipliers.requested && !mb.multipliers.owned[0] && !mb.multipliers.owned[1]) {
                if (SlotStillPointsTo(simRemoteBase)) {
                    restored = proc.Write(simTargets.vtableSlotAddr, simTargets.origUpdate);
                }
                break;
            }
            Sleep(5);
        } while (GetTickCount64() - start < 300);

        if (restored) {
            AppendDiag("BRIDGE", "INFO", L"UninstallSimBridge: cleanly restored origUpdate");
        } else {
            AppendDiag("BRIDGE", "WARN",
                       L"UninstallSimBridge: drain timed out (inHook=" + std::to_wstring(lastMb.inHookCount) +
                       L" req=" + std::to_wstring(lastMb.toggles.requested) +
                       L" owned=[" + std::to_wstring(lastMb.toggles.owned[0]) + L"," + std::to_wstring(lastMb.toggles.owned[1]) +
                       L"] pendingCopy=" + std::to_wstring(lastMb.toggles.pendingCopy) +
                       L" upg=" + std::to_wstring(lastMb.toggles.upgradeActive) + L"/" + std::to_wstring(lastMb.toggles.upgradeMask) +
                       L" qol=" + std::to_wstring(lastMb.qolToggles.requested) + L"/" + std::to_wstring(lastMb.qolToggles.owned[0]) + L"," + std::to_wstring(lastMb.qolToggles.owned[1]) +
                       L" wl=" + std::to_wstring(lastMb.weightless.requested) + L"/" + std::to_wstring(lastMb.weightless.owned[0]) + L"," + std::to_wstring(lastMb.weightless.owned[1]) +
                       L" mult=" + std::to_wstring(lastMb.multipliers.requested) + L"/" + std::to_wstring(lastMb.multipliers.owned[0]) + L"," + std::to_wstring(lastMb.multipliers.owned[1]) + L")");
        }

        // A paused thread may still be in the fast path or epilogue with
        // inHookCount == 0. As before, never free a published 8 KB bridge.
        simBridgeInstalled = false;
        simRemoteBase = 0;
        pendingCopyCleanupArmed = false;
    }

    bool AllowsCoopBridgeRequest(const SimBridgeMailbox& request) const noexcept {
#ifdef NRFW_COOP_SYNC_PROTO
        if (request.op == kSimOpCoopSend) return true;
#endif
        // RiskAll grants realm actions. The local hero and inventory constraints
        // still apply in a shared realm, even if the UI hides the co-op badge.
        EntityRef target{};
        std::memcpy(&target, &request.heroEntity, sizeof(target));
        if (target != activeWorld.hero) return false;
        switch (request.op) {
            case kSimOpLearnRecipe:
            case kSimOpGold:
            case kSimOpUnlockAllCores:
                return true;
            case kSimOpGiveItem:
                return request.fallback == kFallbackAllOrNothing &&
                       (request.flags & kTransferFlagsSkipDistributedLoot);
            case kSimOpTriggerShortcut:
            case kSimOpUntriggerShortcut:
            case kSimOpForceRestockAllVendors:
            case kSimOpLoadoutBatch:
            case kSimOpResolveAssets: // Parry window & resource node drop multiplier
            case kSimOpCleanseWorld:  // Realm-wide Pestilence outbreak cleanse
                return EffectiveCanEditRealm(activeAccess, activeAccessMode);
            default:
                return false;
        }
    }

    SimInvokeStatus InvokeSimBridge(const SimBridgeMailbox& prepared, SimBridgeMailbox& outMb, DWORD timeoutMs = 1500) {
        if (!CanWork() || (activeAccess == WorldAccess::Coop && !AllowsCoopBridgeRequest(prepared)))
            return SimInvokeStatus::Cancelled;
        if (!EnsureSimBridgeInstalled()) {
            const SimInvokeStatus st = writeInvalidated ? SimInvokeStatus::Cancelled : SimInvokeStatus::NotReady;
            AppendDiag("BRIDGE", "WARN", L"InvokeSimBridge op=" + std::to_wstring(prepared.op) +
                       L" failed: EnsureSimBridgeInstalled returned false (" +
                       (writeInvalidated ? L"Cancelled)" : L"NotReady)"));
            return st;
        }
        const uintptr_t mbAddr = simRemoteBase + kSimBridgePageSz;

        // Wait up to 300ms if a previous operation is still in flight on the game thread;
        // never overwrite payload or function pointers while pendingSeq != handledSeq || inHookCount != 0.
        SimBridgeMailbox curMb{};
        const ULONGLONG busyWaitStart = GetTickCount64();
        while (true) {
            if (!CanWork() || !ReadInstalledBridge(curMb)) {
                AppendDiag("BRIDGE", "WARN", L"InvokeSimBridge op=" + std::to_wstring(prepared.op) +
                           L" failed: NotReady during idle wait");
                return SimInvokeStatus::NotReady;
            }
            if (curMb.pendingSeq == curMb.handledSeq && curMb.inHookCount == 0) {
                break;
            }
            ActiveWorldContext current{};
            if (!RefreshCommandWorld(current)) {
                AppendDiag("BRIDGE", "WARN", L"InvokeSimBridge op=" + std::to_wstring(prepared.op) +
                           L" cancelled during idle wait");
                return SimInvokeStatus::Cancelled;
            }
            if (GetTickCount64() - busyWaitStart >= 300) {
                AppendDiag("BRIDGE", "WARN", L"InvokeSimBridge op=" + std::to_wstring(prepared.op) +
                           L" busy timeout (pending=" + std::to_wstring(curMb.pendingSeq) +
                           L" handled=" + std::to_wstring(curMb.handledSeq) +
                           L" inHook=" + std::to_wstring(curMb.inHookCount) + L")");
                return SimInvokeStatus::Busy;
            }
            Sleep(10);
        }

        if (!StillWritable()) return SimInvokeStatus::Cancelled;
        // Safely refresh dynamic asset lookup targets & HeroItemData class ONLY while completely idle.
        if (curMb.fnFindAsset != simTargets.fnFindAsset ||
            curMb.findAssetSlot != simTargets.findAssetSlot) {
            if (!proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, fnFindAsset), simTargets.fnFindAsset) ||
                !proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, findAssetSlot), simTargets.findAssetSlot)) {
                return SimInvokeStatus::NotReady;
            }
        }
        if (curMb.heroItemDataClass != simTargets.heroItemDataClass) {
            if (!proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, heroItemDataClass), simTargets.heroItemDataClass)) {
                return SimInvokeStatus::NotReady;
            }
        }
        if (curMb.fnMarkItemKnown != simTargets.fnMarkItemKnown) {
            if (!proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, fnMarkItemKnown), simTargets.fnMarkItemKnown)) {
                return SimInvokeStatus::NotReady;
            }
        }

        const uint32_t seq = (curMb.handledSeq + 1u == 0u) ? 1u : (curMb.handledSeq + 1u);

        // Clear cancelled flag and write request payload fields (op..createParams + v4 shortcut / v5 recipe payload) while idle,
        // then publish pendingSeq last.
        const uint32_t zeroCancel = 0;
        if (!proc.Write<uint32_t>(mbAddr + offsetof(SimBridgeMailbox, cancelled), zeroCancel)) {
            return SimInvokeStatus::NotReady;
        }
        const size_t payloadOff = offsetof(SimBridgeMailbox, op);
        const size_t payloadSize = offsetof(SimBridgeMailbox, resultCode) - payloadOff;
        if (!proc.WriteBytes(
                mbAddr + payloadOff,
                reinterpret_cast<const uint8_t*>(&prepared) + payloadOff,
                payloadSize)) {
            return SimInvokeStatus::NotReady;
        }
        if (prepared.op == kSimOpTriggerShortcut || prepared.op == kSimOpUntriggerShortcut) {
            const bool reset = prepared.op == kSimOpUntriggerShortcut;
            SimBridgeMailbox sc = prepared;
            sc.fnShortcut = reset ? simTargets.fnUntriggerEntity : simTargets.fnTriggerEntity;
            sc.miShortcut = reset ? simTargets.miUntriggerEntity : simTargets.miTriggerEntity;
            constexpr size_t start = offsetof(SimBridgeMailbox, fnShortcut);
            constexpr size_t length = offsetof(SimBridgeMailbox, fnMarkItemKnown) - start;
            if (!sc.fnShortcut || !sc.miShortcut ||
                !proc.Write(mbAddr + offsetof(SimBridgeMailbox, shortcutChecks), sc.shortcutChecks) ||
                !proc.WriteBytes(mbAddr + start, reinterpret_cast<const uint8_t*>(&sc) + start, length)) {
                return SimInvokeStatus::NotReady;
            }
        }
        if (prepared.op == kSimOpLearnRecipe || prepared.op == kSimOpResolveAssets) {
            const uint32_t safeCnt = static_cast<uint32_t>(
                std::clamp<int32_t>(prepared.count, 0, static_cast<int32_t>(kSimBridgeMaxRecipeBatch)));
            if (prepared.op == kSimOpLearnRecipe &&
                !proc.Write<uint32_t>(mbAddr + offsetof(SimBridgeMailbox, recipeFlags), prepared.recipeFlags)) {
                return SimInvokeStatus::NotReady;
            }
            if (safeCnt > 0 &&
                !proc.WriteBytes(
                    mbAddr + offsetof(SimBridgeMailbox, recipeGuids),
                    prepared.recipeGuids,
                    static_cast<size_t>(safeCnt) * sizeof(int64_t))) {
                return SimInvokeStatus::NotReady;
            }
        }
        if (prepared.op == kSimOpForceRestockAllVendors) {
            if (!simTargets.fnForceRestockVendors) {
                return SimInvokeStatus::NotReady;
            }
            if (!proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, fnForceRestockVendors), simTargets.fnForceRestockVendors) ||
                !proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, miForceRestockVendors), simTargets.miForceRestockVendors)) {
                return SimInvokeStatus::NotReady;
            }
        }
        if (prepared.op == kSimOpUnlockAllCores) {
            if (!simTargets.fnGetAttributeCores || !simTargets.fnTryUnlockCoreFromIchor) {
                return SimInvokeStatus::NotReady;
            }
            if (!proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, fnGetAttributeCores), simTargets.fnGetAttributeCores) ||
                !proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, miGetAttributeCores), simTargets.miGetAttributeCores) ||
                !proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, fnTryUnlockCoreFromIchor), simTargets.fnTryUnlockCoreFromIchor) ||
                !proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, miTryUnlockCoreFromIchor), simTargets.miTryUnlockCoreFromIchor) ||
                !proc.Write<uint32_t>(mbAddr + offsetof(SimBridgeMailbox, recipeFlags), prepared.recipeFlags)) {
                return SimInvokeStatus::NotReady;
            }
            if (prepared.recipeFlags == 0u) {
                const uint32_t safeCnt = static_cast<uint32_t>(
                    std::clamp<int32_t>(prepared.count, 0, static_cast<int32_t>(kSimBridgeMaxRecipeBatch)));
                if (safeCnt > 0 &&
                    !proc.WriteBytes(
                        mbAddr + offsetof(SimBridgeMailbox, recipeGuids),
                        prepared.recipeGuids,
                        static_cast<size_t>(safeCnt) * sizeof(int64_t))) {
                    return SimInvokeStatus::NotReady;
                }
            }
        }
        if (prepared.op == kSimOpCleanseWorld) {
            if (!simTargets.fnCleanseWorld) {
                return SimInvokeStatus::NotReady;
            }
            if (!proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, fnCleanseWorld), simTargets.fnCleanseWorld) ||
                !proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, miCleanseWorld), simTargets.miCleanseWorld)) {
                return SimInvokeStatus::NotReady;
            }
        }
        if (prepared.op == kSimOpLoadoutBatch) {
            if (!simTargets.loadoutFns[kLoadoutFnChangeEquipment]) {
                return SimInvokeStatus::NotReady;
            }
            if (!proc.WriteBytes(mbAddr + offsetof(SimBridgeMailbox, loadoutFns),
                                 simTargets.loadoutFns, sizeof(simTargets.loadoutFns))) {
                return SimInvokeStatus::NotReady;
            }
            const uint32_t safeCnt = static_cast<uint32_t>(
                std::clamp<int32_t>(prepared.count, 0, static_cast<int32_t>(kSimBridgeMaxLoadoutOps)));
            if (safeCnt > 0 &&
                !proc.WriteBytes(
                    mbAddr + offsetof(SimBridgeMailbox, recipeGuids),
                    prepared.recipeGuids,
                    static_cast<size_t>(safeCnt) * 8u * sizeof(int64_t))) {
                return SimInvokeStatus::NotReady;
            }
        }
#ifdef NRFW_COOP_SYNC_PROTO
        if (prepared.op == kSimOpCoopSend) {
            const size_t coopOff = mbAddr + offsetof(SimBridgeMailbox, coopSync);
            if (!proc.WriteBytes(coopOff + offsetof(SimBridgeMailbox::CoopSyncProto, localPlayerRef),
                                 &prepared.coopSync.localPlayerRef,
                                 offsetof(SimBridgeMailbox::CoopSyncProto, measuredWireBytes) -
                                 offsetof(SimBridgeMailbox::CoopSyncProto, localPlayerRef))) {
                return SimInvokeStatus::NotReady;
            }
        }
#endif
        if (!StillWritable()) {
            AppendDiag("BRIDGE", "WARN", L"InvokeSimBridge op=" + std::to_wstring(prepared.op) +
                       L" cancelled before publishing pendingSeq");
            return SimInvokeStatus::Cancelled;
        }
        if (!CanWork() || !ReadInstalledBridge(curMb) ||
            curMb.pendingSeq != curMb.handledSeq ||
            !proc.Write<uint32_t>(mbAddr + offsetof(SimBridgeMailbox, pendingSeq), seq)) {
            AppendDiag("BRIDGE", "WARN", L"InvokeSimBridge op=" + std::to_wstring(prepared.op) +
                       L" failed publishing pendingSeq=" + std::to_wstring(seq));
            return SimInvokeStatus::NotReady;
        }

        const ULONGLONG start = GetTickCount64();
        while (CanWork() && GetTickCount64() - start < timeoutMs) {
            ActiveWorldContext current{};
            if (!RefreshCommandWorld(current) || !ReadInstalledBridge(outMb)) {
                if (ReadInstalledBridge(curMb) && curMb.pendingSeq == seq && curMb.handledSeq != seq) {
                    proc.Write<uint32_t>(mbAddr + offsetof(SimBridgeMailbox, cancelled), 1u);
                }
                AppendDiag("BRIDGE", "WARN", L"InvokeSimBridge op=" + std::to_wstring(prepared.op) +
                           L" cancelled while awaiting seq=" + std::to_wstring(seq));
                return SimInvokeStatus::Cancelled;
            }
            if (outMb.handledSeq == seq) {
                return SimInvokeStatus::Completed;
            }
            Sleep(8);
        }

        // Timeout: mark op cancelled so the stub skips execution when simulation resumes
        // (preventing phantom delayed item spawns or double gold on unpause).
        if (ReadInstalledBridge(curMb) && curMb.pendingSeq == seq && curMb.handledSeq != seq) {
            proc.Write<uint32_t>(mbAddr + offsetof(SimBridgeMailbox, cancelled), 1);
        }
        // Re-check once in case the stub finished on the exact timeout boundary.
        if (CanWork() && StillWritable() && ReadInstalledBridge(outMb) &&
            outMb.handledSeq == seq &&
            outMb.resultCode != kSimResCancelled) {
            return SimInvokeStatus::Completed;
        }
        AppendDiag("BRIDGE", "WARN", L"InvokeSimBridge op=" + std::to_wstring(prepared.op) +
                   L" timed out after " + std::to_wstring(timeoutMs) + L"ms (seq=" + std::to_wstring(seq) + L")");
        return SimInvokeStatus::TimedOut;
    }

    // P0-4: Key RuntimeItemTables on BOTH world.game AND live ArmamentSystem pointer
    void EnsureItemTablesResolved(const ActiveWorldContext& world) {
        uintptr_t curArmSys = 0;
        proc.ReadPointer(world.verifiedFrame + kOffFrameArmamentSystem, curArmSys);
        if (itemTables.ready) {
            if (itemTables.cachedGame == world.game && itemTables.cachedArmamentSys == curArmSys &&
                ProcessMemory::IsValidUserAddress(curArmSys)) return;
            // Backoff only delays rebuilding. A changed registry retires the
            // old IDs immediately, even when map sizes happen to match.
            itemTables.Reset();
            lastBagHash = 0;
            forceBagRefresh = true;
        }
        const ULONGLONG now = GetTickCount64();
        if (lastTablesAttemptMs != 0 && now - lastTablesAttemptMs < 1000) {
            return;
        }
        lastTablesAttemptMs = now;
        LoadRuntimeItemTables(proc, world, itemTables, offEnchDataType, offSmallRefHeroRunes);
    }

    bool ReadLocalPlayerRef(uintptr_t quantum, int32_t& player) const {
        uintptr_t map = 0, players = 0, items = 0;
        int32_t count = 0;
        uintptr_t capacity = 0;
        return proc.ReadPointer(quantum + kOffQuantumLocalPlayerMap, map) &&
               ProcessMemory::IsValidUserAddress(map) &&
               proc.ReadPointer(map + kOffPlayerMapPlayers, players) &&
               ProcessMemory::IsValidUserAddress(players) &&
               proc.Read(players + 0x18, count) && count == 1 &&
               proc.ReadPointer(players + 0x10, items) && ProcessMemory::IsValidUserAddress(items) &&
               proc.ReadPointer(items + 0x18, capacity) && capacity > 0 &&
               proc.Read(items + 0x20, player) && player >= 1 && player <= 32;
    }

    WorldAccess DetectAccess(WorldIdentity& id, bool solePlayer, bool* outTorn = nullptr, bool finalAttempt = true,
                             const wchar_t** unverifiedReason = nullptr) const {
        if (outTorn) *outTorn = false;
        int32_t mode = -1, type = -1;
        uintptr_t online = 0, network = 0, networkClass = 0, owner = 0;
        if (!proc.Read(id.quantum + kOffQuantumMode, mode) ||
            !proc.Read(id.session + kOffSessionDefinitionType, type) ||
            !proc.ReadPointer(id.session + kOffSessionOnlineHandler, online)) {
            if (outTorn) *outTorn = true;
            return WorldAccess::Unverified;
        }
        // A shared realm can have just one player. The startup connectivity
        // flag and presence of a network object are both true even in solo.
        // Recognized live network simulation. Shared by itself is insufficient
        // during replay, reconnection and incomplete startup.
        if (mode == 0 && localNetworkClass && (type == 0 || type == 2 || type == 5 || type == 6) &&
            proc.ReadPointer(id.quantum + kOffQuantumNetwork, network) &&
            ProcessMemory::IsValidUserAddress(network) && proc.ReadPointer(network, networkClass) &&
            ProcessMemory::IsValidUserAddress(networkClass) && networkClass != localNetworkClass) {
            id.realmType = type;
            id.transport = network;
            return WorldAccess::Coop;
        }
        // Local simulation (mode == 1 && online == 0): a transient predictedPlayers or
        // PlayerController count tear can temporarily make solePlayer false. Retry via
        // AccessReadTorn before falling back to read-only Multiplayer on the final attempt.
        if (mode == 1 && online == 0 && type != 2 && type != 7 && !solePlayer) {
            if (!finalAttempt && outTorn) {
                *outTorn = true;
                return WorldAccess::Unverified;
            }
            return WorldAccess::Multiplayer;
        }
        if (mode == 0 || type == 2 || type == 7 || online != 0 || !solePlayer) {
            return WorldAccess::Multiplayer;
        }
        // Local simulation + Private/Prologue/Encounter/Crucible realm only.
        if (mode != 1 || (type != 1 && type != 3 && type != 5 && type != 6) || !localNetworkClass) {
            if (unverifiedReason) *unverifiedReason = mode != 1 ? L"simulation mode" :
                (!localNetworkClass ? L"local network class unavailable" : L"realm type");
            if (proc.ReadPointer(id.quantum + kOffQuantumNetwork, network) && ProcessMemory::IsValidUserAddress(network))
                id.transport = network;
            return WorldAccess::Unverified;
        }
        if (!proc.ReadPointer(id.quantum + kOffQuantumNetwork, network) ||
            !ProcessMemory::IsValidUserAddress(network) ||
            !proc.ReadPointer(network, networkClass) ||
            !proc.ReadPointer(network + kOffLocalNetworkSession, owner)) {
            if (outTorn) *outTorn = true;
            return WorldAccess::Unverified;
        }
        if (networkClass != localNetworkClass || owner != id.quantum) {
            if (unverifiedReason) *unverifiedReason = networkClass != localNetworkClass
                ? L"network class mismatch" : L"network owner mismatch";
            id.transport = network;
            return WorldAccess::Unverified;
        }
        id.realmType = type;
        id.transport = network;
        return WorldAccess::Local;
    }

    // PlayerViewsAPI.m_localPlayerState can be null even during normal solo
    // play. Only the local player map may designate a controller in that case.
    bool FindLocalHero(FrameEcsCache& ecs, int32_t player, EntityRef& hero,
                       int32_t& character, bool& solePlayer, bool& emptyControllers) const {
        SparseSetRaw ss{};
        if (compIds.playerController <= 0 || compIds.playerController >= ecs.ssLen ||
            !proc.Read(ecs.pSparseSets + static_cast<size_t>(compIds.playerController) * kSparseSetStride, ss) ||
            ss.componentId != compIds.playerController || ss.componentStride < 0x24C ||
            ss.denseBlockCapacity <= 0 || ss.denseBlockOffset < 0 ||
            ss.count < 0 || ss.count > 32 || ss.denseBlockArrayCount <= 0 ||
            !ProcessMemory::IsValidUserAddress(ss.denseBlockArray)) {
            return false;
        }
        if (ss.count == 0) {
            emptyControllers = true;
            return false;
        }
        solePlayer = solePlayer && ss.count == 1;
        auto& controlled = ecs.controlledHeroes;
        controlled.fill(EntityRef{});
        bool found = false;
        for (int32_t i = 0; i < ss.count; ++i) {
            const int32_t block = i / ss.denseBlockCapacity;
            uintptr_t data = 0;
            if (block >= ss.denseBlockArrayCount ||
                !proc.ReadPointer(ss.denseBlockArray + block * sizeof(uintptr_t), data) ||
                !ProcessMemory::IsValidUserAddress(data)) {
                return false;
            }
            const uintptr_t ctrl = data + ss.denseBlockOffset +
                static_cast<size_t>(i % ss.denseBlockCapacity) * ss.componentStride;
            int32_t owner = 0;
            if (!proc.Read(ctrl + kOffPlayerCtrlPlayerRef, owner)) return false;
            if (!proc.Read(ctrl + kOffPlayerCtrlHero, controlled[i])) return false;
            if (owner != player) continue;
            if (found) return false;
            hero = controlled[i];
            found = true;
        }
        if (!found || std::count(controlled.begin(), controlled.begin() + ss.count, hero) != 1 ||
            !BindHeroToFrameCache(proc, ecs, hero)) return false;
        const auto loc = GetHeroComponentLoc(proc, ecs, compIds.hero, kOffHeroCharacterRef + 4);
        return loc.Valid() && proc.Read(loc.addr + kOffHeroCharacterRef, character) && character > 0;
    }

    enum class WorldResolveFailure : uint8_t {
        None = 0,
        // Definite / non-transient: fail closed immediately without retrying
        NotInitialized,
        SessionUnavailable,
        SessionNotRunning,
        SessionChanged,
        // Potentially transient cross-process mid-tick read mismatches
        PlayerNotInserted,
        FramesInvalid,
        FrameFlagsMismatch,
        EcsHeaderInvalid,
        PlayerLinkMismatch,
        LocalBitMissing,
        HeroMismatch,
        LocalViewMismatch,
        HealthInvalid,
        RecheckFramesChanged,
        AccessReadTorn,
        ControllerUnavailable,
    };

    static constexpr int kResolveMaxAttempts = 6;

    static constexpr bool IsTransientWorldResolveFailure(WorldResolveFailure f) noexcept {
        switch (f) {
            case WorldResolveFailure::PlayerNotInserted:
            case WorldResolveFailure::FramesInvalid:
            case WorldResolveFailure::FrameFlagsMismatch:
            case WorldResolveFailure::EcsHeaderInvalid:
            case WorldResolveFailure::PlayerLinkMismatch:
            case WorldResolveFailure::ControllerUnavailable:
            case WorldResolveFailure::LocalBitMissing:
            case WorldResolveFailure::HeroMismatch:
            case WorldResolveFailure::LocalViewMismatch:
            case WorldResolveFailure::HealthInvalid:
            case WorldResolveFailure::RecheckFramesChanged:
            case WorldResolveFailure::AccessReadTorn:
                return true;
            default:
                return false;
        }
    }

    // Pure mid-tick frame/ECS read tears eligible for solo multi-tick grace.
    // Ownership/identity mismatches (HeroMismatch/LocalViewMismatch/PlayerLinkMismatch)
    // and PlayerNotInserted never get multi-tick write-grace.
    static constexpr bool IsSoloGraceableFailure(WorldResolveFailure f) noexcept {
        switch (f) {
            case WorldResolveFailure::FramesInvalid:
            case WorldResolveFailure::FrameFlagsMismatch:
            case WorldResolveFailure::EcsHeaderInvalid:
            case WorldResolveFailure::LocalBitMissing:
            case WorldResolveFailure::HealthInvalid:
            case WorldResolveFailure::RecheckFramesChanged:
            case WorldResolveFailure::AccessReadTorn:
                return true;
            default:
                return false;
        }
    }

    // Failures eligible for solo loading-pause (intent saved, writes/bridge stopped,
    // strictly gated by SameLoadingSession; never grants write grace).
    static constexpr bool IsSoloLoadingPauseFailure(WorldResolveFailure f) noexcept {
        return IsSoloGraceableFailure(f) ||
               f == WorldResolveFailure::ControllerUnavailable ||
               f == WorldResolveFailure::PlayerNotInserted ||
               f == WorldResolveFailure::HeroMismatch ||
               f == WorldResolveFailure::LocalViewMismatch;
    }

    static const char* WorldResolveFailureName(WorldResolveFailure f) noexcept {
        switch (f) {
            case WorldResolveFailure::None:                 return "";
            case WorldResolveFailure::NotInitialized:       return "NotInitialized";
            case WorldResolveFailure::SessionUnavailable:   return "SessionUnavailable";
            case WorldResolveFailure::SessionNotRunning:    return "SessionNotRunning";
            case WorldResolveFailure::SessionChanged:       return "SessionChanged";
            case WorldResolveFailure::PlayerNotInserted:    return "PlayerNotInserted";
            case WorldResolveFailure::FramesInvalid:        return "FramesInvalid";
            case WorldResolveFailure::FrameFlagsMismatch:   return "FrameFlagsMismatch";
            case WorldResolveFailure::EcsHeaderInvalid:     return "EcsHeaderInvalid";
            case WorldResolveFailure::PlayerLinkMismatch:   return "PlayerLinkMismatch";
            case WorldResolveFailure::LocalBitMissing:      return "LocalBitMissing";
            case WorldResolveFailure::HeroMismatch:         return "HeroMismatch";
            case WorldResolveFailure::ControllerUnavailable: return "ControllerUnavailable";
            case WorldResolveFailure::LocalViewMismatch:    return "LocalViewMismatch";
            case WorldResolveFailure::HealthInvalid:        return "HealthInvalid";
            case WorldResolveFailure::RecheckFramesChanged: return "RecheckFramesChanged";
            case WorldResolveFailure::AccessReadTorn:       return "AccessReadTorn";
        }
        return "";
    }

#ifdef NRFW_COOP_DIAGNOSTICS
    uint64_t traceResolveRetries = 0;
    uint64_t traceResolveFailures = 0;
    WorldResolveFailure traceLastResolveFailure = WorldResolveFailure::None;
    void (*resolveAttemptHook)(void*, int) = nullptr;
    void* resolveAttemptHookCtx = nullptr;
#endif

    bool ResolveActiveWorld(ActiveWorldContext& out, bool& outHasVerified, bool& outHasPredicted,
                            WorldResolveFailure* outFailure = nullptr,
                            bool finalAttempt = false) const {
        auto fail = [outFailure](WorldResolveFailure r) noexcept {
            if (outFailure) *outFailure = r;
            return false;
        };
        if (outFailure) *outFailure = WorldResolveFailure::None;
        out = {};
        outHasVerified = false;
        outHasPredicted = false;

        if (!runtimeResolved || viewFrameClass == 0) {
            return fail(WorldResolveFailure::NotInitialized);
        }

        uintptr_t viewStatic = 0;
        if (!il2cpp.GetStaticFields(proc, viewFrameClass, viewStatic)) {
            return fail(WorldResolveFailure::SessionUnavailable);
        }
        uintptr_t viewFrame = 0;
        if (!proc.ReadPointer(viewStatic + static_cast<size_t>(offActiveViewFrame), viewFrame) ||
            !ProcessMemory::IsValidUserAddress(viewFrame)) {
            return fail(WorldResolveFailure::SessionUnavailable);
        }
        uintptr_t sessionHandler = 0;
        if (!proc.ReadPointer(viewFrame + static_cast<size_t>(offViewFrameSessionHandler), sessionHandler) ||
            !ProcessMemory::IsValidUserAddress(sessionHandler)) {
            return fail(WorldResolveFailure::SessionUnavailable);
        }

        uintptr_t session = 0;
        if (!proc.ReadPointer(sessionHandler + kOffSessionHandlerBoundHandle, session) ||
            !ProcessMemory::IsValidUserAddress(session)) {
            return fail(WorldResolveFailure::SessionUnavailable);
        }
        int32_t sessionState = 0;
        uint8_t insertedPlayer = 0;
        if (!proc.Read<int32_t>(session + kOffSessionState, sessionState) ||
            sessionState != kSessionStateRunning ||
            !proc.Read<uint8_t>(session + kOffSessionInsertedPlayer, insertedPlayer)) {
            return fail(WorldResolveFailure::SessionNotRunning);
        }

        uintptr_t game = 0;
        uintptr_t framesContainer = 0;
        uintptr_t verifiedFrame = 0;
        uintptr_t predictedFrame = 0;
        if (insertedPlayer != 1) {
            // Session is still Running while the player is briefly uninserted (e.g. Whisper streaming).
            // Populate readable session bindings so SameLoadingSession can validate a solo loading pause.
            out.session = session;
            proc.Read(session + kOffSessionHandleId, out.handleId);
            uintptr_t q = 0, boundGame = 0;
            if (proc.ReadPointer(session + kOffSessionGame, game) &&
                ProcessMemory::IsValidUserAddress(game)) {
                out.game = game;
            }
            if (proc.ReadPointer(session + kOffSessionDeterministic, q) &&
                ProcessMemory::IsValidUserAddress(q) &&
                proc.ReadPointer(q + kOffQuantumGame, boundGame) && boundGame == out.game && out.game != 0) {
                out.quantum = q;
            }
            return fail(WorldResolveFailure::PlayerNotInserted);
        }
        if (!proc.ReadPointer(session + kOffSessionGame, game) ||
            !ProcessMemory::IsValidUserAddress(game) ||
            !proc.ReadPointer(game + kOffGameCurrentFrames, framesContainer) ||
            !ProcessMemory::IsValidUserAddress(framesContainer)) {
            return fail(WorldResolveFailure::SessionUnavailable);
        }
        // Keep the session binding available even if the frame pair is temporarily missing.
        out.game = game;
        out.session = session;
        uintptr_t boundGame = 0;
        if (!proc.Read(session + kOffSessionHandleId, out.handleId) ||
            !proc.ReadPointer(session + kOffSessionDeterministic, out.quantum) ||
            !ProcessMemory::IsValidUserAddress(out.quantum) ||
            !proc.ReadPointer(out.quantum + kOffQuantumGame, boundGame) || boundGame != game) {
            return fail(WorldResolveFailure::SessionUnavailable);
        }
        if (!proc.ReadPointer(framesContainer + kOffFramesVerified, verifiedFrame) ||
            !proc.ReadPointer(framesContainer + kOffFramesPredicted, predictedFrame) ||
            !ProcessMemory::IsValidUserAddress(verifiedFrame) ||
            !ProcessMemory::IsValidUserAddress(predictedFrame) ||
            verifiedFrame == predictedFrame) {
            return fail(WorldResolveFailure::FramesInvalid);
        }

        uint8_t verFlag = 0;
        uint8_t predFlag = 1;
        int32_t frameNum = 0;
        uint32_t activePlayers = 0;
        if (!proc.Read<uint8_t>(verifiedFrame + kOffFrameVerified, verFlag) ||
            !proc.Read<uint8_t>(predictedFrame + kOffFrameVerified, predFlag) ||
            !proc.Read<int32_t>(verifiedFrame + kOffFrameNumber, frameNum) ||
            !proc.Read<uint32_t>(verifiedFrame + kOffFrameActivePlayers, activePlayers)) {
            return fail(WorldResolveFailure::FrameFlagsMismatch);
        }
        outHasVerified = (verFlag == 1);
        outHasPredicted = (predFlag == 0);
        if (!outHasVerified || !outHasPredicted || frameNum <= 0 || activePlayers == 0) {
            return fail(WorldResolveFailure::FrameFlagsMismatch);
        }

        // Initialize cached ECS headers ONCE per frame for the entire tick
        if (!InitFrameEcsHeader(proc, verifiedFrame, out.verEcs) ||
            !InitFrameEcsHeader(proc, predictedFrame, out.predEcs)) {
            return fail(WorldResolveFailure::EcsHeaderInvalid);
        }

        uintptr_t playersApi = 0, localView = 0;
        uint32_t predictedPlayers = 0;
        if (!ReadLocalPlayerRef(out.quantum, out.playerRef) ||
            !proc.ReadPointer(viewFrame + static_cast<size_t>(offViewFramePlayers), playersApi) ||
            !ProcessMemory::IsValidUserAddress(playersApi) ||
            !proc.ReadPointer(playersApi + kOffPlayersGame, boundGame) || boundGame != game ||
            !proc.ReadPointer(playersApi + kOffPlayersLocalPlayerState, localView) ||
            !proc.Read(predictedFrame + kOffFrameActivePlayers, predictedPlayers)) {
            return fail(WorldResolveFailure::PlayerLinkMismatch);
        }
        const uint32_t localBit = 1u << (out.playerRef - 1);
        if ((activePlayers & predictedPlayers & localBit) == 0) {
            return fail(WorldResolveFailure::LocalBitMissing);
        }
        bool solePlayer = activePlayers == localBit && predictedPlayers == localBit;
        EntityRef predictedHero{};
        int32_t predictedCharacter = 0;
        bool emptyControllers = false;
        if (!FindLocalHero(out.verEcs, out.playerRef, out.hero, out.characterRef, solePlayer, emptyControllers) ||
            !FindLocalHero(out.predEcs, out.playerRef, predictedHero, predictedCharacter, solePlayer, emptyControllers) ||
            out.hero != predictedHero || out.characterRef != predictedCharacter) {
            if (solePlayer && emptyControllers) return fail(WorldResolveFailure::ControllerUnavailable);
            return fail(WorldResolveFailure::HeroMismatch);
        }
        if (localView != 0) {
            int32_t viewPlayer = 0;
            EntityRef viewHero{};
            if (!ProcessMemory::IsValidUserAddress(localView) ||
                !proc.Read(localView + kOffPlayerViewPlayerRef, viewPlayer) || viewPlayer != out.playerRef ||
                !proc.Read(localView + kOffPlayerViewHeroEnt, viewHero) || viewHero != out.hero) {
                return fail(WorldResolveFailure::LocalViewMismatch);
            }
        }
        out.playerCount = std::popcount(activePlayers & predictedPlayers);
        out.rosterPending = activePlayers != predictedPlayers;
        bool accessTorn = false;
        const auto access = DetectAccess(out, solePlayer, &accessTorn, finalAttempt, &out.unverifiedReason);
        if (accessTorn) {
            return fail(WorldResolveFailure::AccessReadTorn);
        }
        out.access = access;

        // Gate 7: Resolve & cache HealthComponent on BOTH frames (reused by toggles & snapshot)
        out.verHealthLoc = GetHeroComponentLoc(proc, out.verEcs, compIds.health, 0x49);
        out.predHealthLoc = GetHeroComponentLoc(proc, out.predEcs, compIds.health, 0x49);
        if (!out.verHealthLoc.Valid() || !out.predHealthLoc.Valid()) {
            return fail(WorldResolveFailure::HealthInvalid);
        }
        int64_t rawMaxHp = 0;
        if (!proc.Read<int64_t>(out.verHealthLoc.addr + kOffHealthMaxAmount, rawMaxHp) ||
            rawMaxHp <= kFpOne || rawMaxHp > (10000000LL * kFpOne)) {
            return fail(WorldResolveFailure::HealthInvalid);
        }

        // Cross-process reads are not atomic. Reject a world that was
        // unbound or recycled while we scanned the two controller sets.
        uintptr_t current = 0;
        int32_t handle = 0;
        int32_t currentPlayer = 0;
        if (!ReadLocalPlayerRef(out.quantum, currentPlayer) || currentPlayer != out.playerRef) {
            return fail(WorldResolveFailure::PlayerLinkMismatch);
        }
        if (!proc.ReadPointer(game + kOffGameCurrentFrames, current) || current != framesContainer ||
            !proc.ReadPointer(framesContainer + kOffFramesVerified, current) || current != verifiedFrame ||
            !proc.ReadPointer(framesContainer + kOffFramesPredicted, current) || current != predictedFrame) {
            return fail(WorldResolveFailure::RecheckFramesChanged);
        }
        if (!proc.ReadPointer(sessionHandler + kOffSessionHandlerBoundHandle, current) || current != session ||
            !proc.Read(session + kOffSessionHandleId, handle) || handle != out.handleId ||
            !proc.ReadPointer(session + kOffSessionGame, current) || current != game ||
            !proc.ReadPointer(session + kOffSessionDeterministic, current) || current != out.quantum ||
            !proc.Read(session + kOffSessionState, sessionState) || sessionState != kSessionStateRunning) {
            return fail(WorldResolveFailure::SessionChanged);
        }
        out.verifiedFrame = verifiedFrame;
        out.predictedFrame = predictedFrame;
        return true;
    }

    // Retry transient cross-process mid-tick read mismatches before treating
    // the poll as leaving the world. Definite session exits fail closed immediately.
    template<class Yield = decltype(&SwitchToThread)>
    bool ResolveActiveWorldWithRetry(ActiveWorldContext& out, bool& outHasVerified, bool& outHasPredicted,
                                     WorldResolveFailure* outLastFailure = nullptr,
                                     Yield yield = &SwitchToThread) {
        static constexpr DWORD kBackoffMs[kResolveMaxAttempts - 1] = {0, 2, 4, 8, 16};
        WorldResolveFailure lastFailure = WorldResolveFailure::None;
        if (outLastFailure) *outLastFailure = WorldResolveFailure::None;
        for (int attempt = 0; attempt < kResolveMaxAttempts; ++attempt) {
#ifdef NRFW_COOP_DIAGNOSTICS
            if (resolveAttemptHook) resolveAttemptHook(resolveAttemptHookCtx, attempt);
#endif
            WorldResolveFailure failure = WorldResolveFailure::None;
            const bool isFinal = (attempt + 1 >= kResolveMaxAttempts);
            if (ResolveActiveWorld(out, outHasVerified, outHasPredicted, &failure, isFinal)) {
#ifdef NRFW_COOP_DIAGNOSTICS
                if (attempt > 0) {
                    traceResolveRetries += static_cast<uint64_t>(attempt);
                    traceLastResolveFailure = lastFailure;
                }
#endif
                return true;
            }
            lastFailure = failure;
            if (outLastFailure) *outLastFailure = lastFailure;
            if (!IsTransientWorldResolveFailure(failure)) {
#ifdef NRFW_COOP_DIAGNOSTICS
                if (attempt > 0) traceResolveRetries += static_cast<uint64_t>(attempt);
                ++traceResolveFailures;
                traceLastResolveFailure = failure;
#endif
                return false;
            }
            if (!isFinal) {
                if (stopRequested.load()) break;
                if constexpr (std::is_same_v<std::decay_t<Yield>, decltype(&SwitchToThread)>) {
                    const DWORD delayMs = kBackoffMs[attempt];
#ifdef NRFW_COOP_DIAGNOSTICS
                    if (resolveAttemptHook == nullptr && delayMs > 0) {
                        Sleep(delayMs);
                    } else {
                        SwitchToThread();
                    }
#else
                    if (delayMs > 0) {
                        Sleep(delayMs);
                    } else {
                        SwitchToThread();
                    }
#endif
                } else {
                    yield();
                }
            }
        }
#ifdef NRFW_COOP_DIAGNOSTICS
        traceResolveRetries += static_cast<uint64_t>(kResolveMaxAttempts - 1);
        ++traceResolveFailures;
        traceLastResolveFailure = lastFailure;
#endif
        return false;
    }

    bool RefreshWritableWorld(ActiveWorldContext& world, WorldResolveFailure* outFailure = nullptr) {
        bool verified = false, predicted = false;
        if (outFailure) *outFailure = WorldResolveFailure::None;
        if (writeInvalidated) return false;
        if (!CanWork() || !EffectiveCanEditHero(activeAccess, activeAccessMode)) {
            writeInvalidated = true;
            return false;
        }
        WorldResolveFailure failure = WorldResolveFailure::None;
        if (!ResolveActiveWorldWithRetry(world, verified, predicted, &failure)) {
            if (outFailure) *outFailure = failure;
            const bool writeGraceLoading =
                IsSoloGraceableFailure(failure) || failure == WorldResolveFailure::ControllerUnavailable;
            const bool sameSoloLoading =
                activeAccess == WorldAccess::Local && CurrentAccessMode() == activeAccessMode &&
                SameLoadingSession(activeWorld, world);
            if (!writeGraceLoading || !sameSoloLoading) {
                writeInvalidated = true;
                if (IsSoloLoadingPauseFailure(failure) && sameSoloLoading) {
                    loadingDuringWrite = true;
                    loadingDuringWriteWorld = world;
                }
            }
            const char* why = WorldResolveFailureName(failure);
            AppendDiag("WORLD", "WARN", L"Write cancelled during refresh: " + std::wstring(why, why + std::strlen(why)));
            return false;
        }
        const bool valid = world.access == activeAccess && world == activeWorld &&
                           CurrentAccessMode() == activeAccessMode;
        if (!valid) {
            writeInvalidated = true;
            unverifiedDuringWrite = activeAccess == WorldAccess::Local && world.access == WorldAccess::Unverified &&
                                    CurrentAccessMode() == activeAccessMode && SameLoadingSession(activeWorld, world);
            if (!unverifiedDuringWrite &&
                activeAccess == WorldAccess::Local && world.access == WorldAccess::Local &&
                CurrentAccessMode() == activeAccessMode && SameSoloCharacterSession(activeWorld, world)) {
                loadingDuringWrite = true;
                loadingDuringWriteWorld = world;
            }
            if (unverifiedDuringWrite && world.unverifiedReason)
                AppendDiag("WORLD", "WARN", std::wstring(L"Write cancelled during access verification: ") + world.unverifiedReason);
        }
        return valid;
    }

    bool StillWritable() {
        ActiveWorldContext current{};
        return RefreshWritableWorld(current);
    }

    // Build 36823: an empty shared realm can have only one player too.
    // Require both the local deterministic transport and a local session type.
    bool LocalUpgradeSession(const ActiveWorldContext& w) const {
        if (activeAccessMode == AccessMode::ReadOnly || w.access == WorldAccess::Unavailable) return false;
        // Only the legacy 36880 profile supports the override. Keep all
        // newer and unknown builds local-only regardless of the UI mode.
        const bool riskOverride = activeAccessMode == AccessMode::RiskAll &&
                                  simTargets.recovery.profile == &upgrade_costs::kBuild36880;
        uintptr_t online = 0, quantum = 0, game = 0, network = 0, klass = 0, owner = 0;
        int32_t type = -1, mode = -1, sessionState = 0;
        uint8_t inserted = 0;
        if (!proc.Read(w.session + kOffSessionState, sessionState) || sessionState != kSessionStateRunning ||
            !proc.Read(w.session + kOffSessionInsertedPlayer, inserted) || inserted != 1 ||
            !proc.ReadPointer(w.session + kOffSessionGame, game) || game != w.game ||
            !proc.ReadPointer(w.session + kOffSessionDeterministic, quantum) ||
            !ProcessMemory::IsValidUserAddress(quantum) || quantum != w.quantum) return false;
        if (!riskOverride) {
            if (w.access != WorldAccess::Local || !localNetworkClass ||
                !proc.Read(w.session + kOffSessionDefinitionType, type) || // SessionDefinition.Type
                (type != 1 && type != 3 && type != 5 && type != 6) ||
                !proc.ReadPointer(w.session + kOffSessionOnlineHandler, online) || online ||
                !proc.Read(quantum + kOffQuantumMode, mode) || mode != 1 ||
                !proc.ReadPointer(quantum + kOffQuantumGame, game) || game != w.game ||
                !proc.ReadPointer(quantum + kOffQuantumNetwork, network) || !ProcessMemory::IsValidUserAddress(network) ||
                !proc.ReadPointer(network, klass) || klass != localNetworkClass ||
                !proc.ReadPointer(network + kOffLocalNetworkSession, owner) || owner != quantum) return false;
        }

        // Dual-frame ActivePlayers & HeroComponent reads can transiently tear during Frame::CopyFrom.
        // Retry up to 2 short times while still failing closed immediately if VendorCheat (bit 0) is set.
        for (int attempt = 0; attempt < 3; ++attempt) {
            uint32_t verified = 0, predicted = 0;
            const bool playersOk =
                proc.Read(w.verifiedFrame + kOffFrameActivePlayers, verified) &&
                proc.Read(w.predictedFrame + kOffFrameActivePlayers, predicted) &&
                verified != 0 && (riskOverride || ((verified & (verified - 1)) == 0 && verified == predicted));
            if (playersOk) {
                bool heroOk = true;
                // Leave an existing global VendorCheat alone, including its effect
                // on the Seneschal, who shares Danos' contribution command.
                for (const auto* ecs : {&w.verEcs, &w.predEcs}) {
                    const auto loc = GetHeroComponentLoc(proc, *ecs, compIds.hero, 0xCAC);
                    uint32_t flags = 0;
                    if (!loc.Valid() || !proc.Read(loc.addr + 0xCA8, flags)) {
                        heroOk = false;
                        break;
                    }
                    if (flags & 1u) {
                        return false;
                    }
                }
                if (heroOk) return true;
            }
            if (attempt < 2) {
                if (attempt == 0) SwitchToThread();
                else Sleep(2);
            }
        }
        return false;
    }

    // Mirror ownership BEFORE each F7 write. The guard handles ordinary
    // crashes while paused. The update callback covers loss of the whole job.
    struct UpgradeLog {
        Impl& owner;
        bool Publish(uint32_t mask) const {
            auto* journal = owner.upgradeGuard.Record();
            const uint32_t prev = journal ? journal->Read() : 0;
            SimBridgeMailbox mb{};
            if ((mask & ~prev) != 0) {
                if (!journal || !owner.ReadInstalledBridge(mb) ||
                    !owner.proc.Write<uint32_t>(owner.ToggleAddress() + offsetof(BridgeToggles, upgradeMask),
                                                mask) ||
                    !owner.proc.Write<uint8_t>(owner.ToggleAddress() + offsetof(BridgeToggles, upgradeActive),
                                               1)) {
                    return false;
                }
                return journal->Publish(mask);
            }
            if (journal) journal->Publish(mask);
            if (owner.ReadInstalledBridge(mb)) {
                owner.proc.Write<uint32_t>(owner.ToggleAddress() + offsetof(BridgeToggles, upgradeMask),
                                           mask);
                if (mask == 0) {
                    owner.proc.Write<uint8_t>(owner.ToggleAddress() + offsetof(BridgeToggles, upgradeActive),
                                              0);
                }
            }
            return true;
        }
    };

    bool RefreshUpgradeRecovery() {
        SimBridgeMailbox mb{};
        auto* journal = upgradeGuard.Record();
        if (!CanWork() || !journal || !ReadInstalledBridge(mb) ||
            mb.toggles.upgradeMask != journal->Read()) return false;
        return mb.toggles.upgradeBudget > kToggleUpdateBudget / 2 ||
               proc.Write<uint32_t>(ToggleAddress() + offsetof(BridgeToggles, upgradeBudget),
                                    kToggleUpdateBudget);
    }

    void UpdateUpgradeCosts(const ActiveWorldContext* world, LiveSnapshot& next) {
        using namespace upgrade_costs;
        auto& u = upgrades;
        UpgradeLog log{*this};
        const auto request = costRequest.exchange(CostRequest::None);
        const bool sameWorld = world && *world == u.world;
        const bool enable = request == CostRequest::Enable && sameWorld && u.available;
        const auto base = gameAssembly.base;
        const auto now = GetTickCount64();

        // Probe idle availability at most once a second. Never rely on the
        // cached result to authorize a write or keep it active after a swap.
        if (u.starting || u.active || request != CostRequest::None || !sameWorld || now - u.lastProbe >= 1000) {
            u.lastProbe = now;
            const auto* profile = world ? FindProfile(proc, gameAssembly) : nullptr;
            u.unsupportedBuild = world && base && !profile;
            const bool supported = profile && simBridgeInstalled && simTargets.recovery.image == base &&
                                   simTargets.recovery.profile == profile;
            u.available = supported && LocalUpgradeSession(*world) &&
                          profile->Matches(proc, base, u.active ? State::Free : State::Original);
        }

        const auto cancelled = [&] {
            return !CanWork() || request == CostRequest::Disable ||
                   costRequest.load() == CostRequest::Disable;
        };
        const bool wasActive = u.active;
        if (u.active && (!u.available || !sameWorld || !upgradeGuard.Alive() || cancelled() ||
                         !RefreshUpgradeRecovery()))
            u.active = false;

        if (!u.active && u.changes.Pending()) {
            if (u.changes.Restore(proc, base, &log)) {
                PublishActionFeedback(true, Tr(L"F7 已关闭，已恢复原费用，请重新打开商人界面",
                                               L"F7 off. Normal costs restored. Reopen the vendor screen."));
            } else if (wasActive) {
                PublishActionFeedback(false, Tr(L"F7 费用还原未完成，正在重试，请暂停操作",
                                                L"F7 restore incomplete. Please pause purchases while it retries."));
            }
        } else if (u.starting) {
            // The worker has resolved a fresh world on this tick. Never use
            // cached frame pointers from before the guard process launched.
            if (cancelled()) {
                u.starting = false;
                PublishActionFeedback(true, Tr(L"已取消开启 F7", L"F7 activation cancelled."));
            } else if (!sameWorld || !u.available || !upgradeGuard.Alive() || upgradeGuard.TimedOut()) {
                u.starting = false;
                u.available = false;
                PublishActionFeedback(false, Tr(L"F7 未开启，单人王国或还原进程状态已改变",
                                                L"F7 not activated. The local realm or recovery process changed."));
            } else if (upgradeGuard.Ready()) {
                u.starting = false;
                if (BindToggles(*world) && RefreshUpgradeRecovery() &&
                    u.changes.Enable(proc, base, *simTargets.recovery.profile, &log) &&
                    upgradeGuard.Alive() && !cancelled()) {
                    u.active = true;
                    PublishActionFeedback(true, Tr(L"F7 已开启，升级、附魔与达诺斯建造免费，请重新打开商人界面",
                                                   L"F7 on. Free upgrades, enchants and Danos projects. Reopen the vendor screen."));
                } else {
                    u.available = false;
                    const bool restored = u.changes.Restore(proc, base, &log);
                    PublishActionFeedback(false, restored
                        ? Tr(L"F7 开启已中止，费用未更改", L"F7 activation stopped. Costs unchanged.")
                        : Tr(L"F7 未能完整还原，正在重试，请暂停操作", L"F7 rollback incomplete. Retrying. Please pause purchases."));
                }
            }
        } else if (request == CostRequest::Enable && !u.active) {
            u.starting = enable && u.available && !cancelled() && upgradeGuard.Launch(proc.Pid());
            if (!u.starting) {
                u.available = false;
                PublishActionFeedback(false, Tr(L"F7 未开启，请检查游戏版本及单人王国状态",
                                                L"F7 unavailable. Check the game build and local realm."));
            }
        }
        if (!u.starting && !u.changes.Pending()) upgradeGuard.Close();
        u.world = world ? static_cast<const WorldIdentity&>(*world) : WorldIdentity{};
        next.freeUpgrades = u.active;
        next.freeUpgradesStarting = u.starting;
        next.freeUpgradesRestorePending = !u.active && u.changes.Pending();
        next.freeUpgradesAvailable = u.available && !next.freeUpgradesRestorePending;
        next.freeUpgradesUnsupportedBuild = u.unsupportedBuild;
    }

    uintptr_t ToggleAddress() const {
        return simRemoteBase + kSimBridgePageSz + offsetof(SimBridgeMailbox, toggles);
    }

    uint8_t PruneCleanPendingCopy(uintptr_t toggleAddr, const SimBridgeMailbox& mb,
                                  const ActiveWorldContext& world) {
        if (mb.inHookCount != 0 || mb.toggles.requested != 0 || mb.toggles.pendingCopy == 0 ||
            !world.predEcs.heroValid ||
            mb.toggles.binding.frames[1] != world.predictedFrame ||
            mb.toggles.binding.hero != world.hero) {
            return mb.toggles.pendingCopy;
        }
        uint8_t remaining = mb.toggles.pendingCopy;
        for (const auto& field : mb.toggles.binding.fields) {
            if (!(remaining & field.request) ||
                (mb.toggles.owned[0] & field.request) ||
                (mb.toggles.owned[1] & field.request)) {
                continue;
            }
            const auto loc = GetHeroComponentLoc(proc, world.predEcs, field.component, field.offset + 1);
            uint8_t flags = 0;
            if (loc.Valid() && proc.Read(loc.addr + field.offset, flags) && !(flags & field.mask)) {
                remaining = static_cast<uint8_t>(remaining & ~field.request);
            }
        }
        if (remaining != mb.toggles.pendingCopy) {
            if (!proc.Write<uint8_t>(toggleAddr + offsetof(BridgeToggles, pendingCopy), remaining)) {
                AppendDiag("TOGGLE", "WARN", L"PruneCleanPendingCopy: failed writing pendingCopy");
                return mb.toggles.pendingCopy;
            }
            AppendDiag("TOGGLE", "INFO",
                       L"PruneCleanPendingCopy: pruned 0x" + std::to_wstring(mb.toggles.pendingCopy) +
                       L" -> 0x" + std::to_wstring(remaining));
        }
        return remaining;
    }

    void TryCleanupPendingCopy(const ActiveWorldContext& world) {
        if (!simBridgeInstalled || !pendingCopyCleanupArmed || !world.predEcs.heroValid) {
            return;
        }
        SimBridgeMailbox mb{};
        if (!ReadInstalledBridge(mb)) {
            return;
        }
        if (mb.inHookCount != 0 || mb.toggles.requested != 0 ||
            mb.toggles.owned[0] != 0 || mb.toggles.owned[1] != 0) {
            return;
        }
        if (mb.toggles.pendingCopy == 0 || PruneCleanPendingCopy(ToggleAddress(), mb, world) == 0) {
            pendingCopyCleanupArmed = false;
        }
    }

    bool ReleaseToggleRequest() {
        if (!toggleRequestPublished) {
            return true;
        }
        SimBridgeMailbox mb{};
        if (!ReadInstalledBridge(mb) || !proc.Write<uint32_t>(ToggleAddress(), 0)) {
            SetBindToggleDiag(L"ReleaseToggleRequest: failed reading bridge or clearing requested");
            return false;
        }
        toggleRequestPublished = false;
        pendingCopyCleanupArmed = true;
        return true;
    }

    bool BindToggles(const ActiveWorldContext& world) {
        if (toggleBinding.hero == world.hero &&
            toggleBinding.frames[0] == world.verifiedFrame &&
            toggleBinding.frames[1] == world.predictedFrame) {
            return true;
        }
        if (!ReleaseToggleRequest()) {
            return false;
        }

        // An idle first word keeps Update on the fast path during a rebind.
        // A previous owner may still have cleanup pending after a crash.
        SimBridgeMailbox mb{};
        if (!ReadInstalledBridge(mb) || mb.inHookCount || mb.toggles.requested) {
            SetBindToggleDiag(L"BindToggles: bridge busy/unreadable (inHook=" +
                              std::to_wstring(mb.inHookCount) + L" req=" +
                              std::to_wstring(mb.toggles.requested) + L")");
            return false;
        }
        if (mb.toggles.ToggleBitsNeedRelease()) {
            // A new world or respawn can retire a frame or an entity before
            // it gets another Update. Only forget a demonstrably stale entry.
            // A failed read is transient and leaves cleanup armed.
            bool retiredAny = false;
            for (size_t i = 0; i < 2; ++i) {
                if (!mb.toggles.owned[i] && !(i == 1 && mb.toggles.pendingCopy)) {
                    continue;
                }
                if (ToggleFrameRetired(mb.toggles.binding, i, world)) {
                    proc.Write<uint8_t>(ToggleAddress() + offsetof(BridgeToggles, owned) + i, 0);
                    if (i == 1) {
                        proc.Write<uint8_t>(ToggleAddress() + offsetof(BridgeToggles, pendingCopy), 0);
                    }
                    retiredAny = true;
                }
            }
            if (!retiredAny && mb.toggles.pendingCopy != 0 &&
                !mb.toggles.owned[0] && !mb.toggles.owned[1]) {
                PruneCleanPendingCopy(ToggleAddress(), mb, world);
                if (ReadInstalledBridge(mb) && !mb.inHookCount &&
                    !mb.toggles.requested && !mb.toggles.ToggleBitsNeedRelease()) {
                    // All stale pendingCopy bits verified clean; fall through and bind immediately.
                } else {
                    SetBindToggleDiag(L"BindToggles: pendingCopy still needs release (owned=[" +
                                      std::to_wstring(mb.toggles.owned[0]) + L"," +
                                      std::to_wstring(mb.toggles.owned[1]) + L"] pendingCopy=" +
                                      std::to_wstring(mb.toggles.pendingCopy) + L" upg=" +
                                      std::to_wstring(mb.toggles.upgradeActive) + L"/" +
                                      std::to_wstring(mb.toggles.upgradeMask) + L")");
                    return false;
                }
            } else {
                SetBindToggleDiag(retiredAny
                    ? L"BindToggles: retired stale frame bits; awaiting next tick"
                    : (L"BindToggles: ToggleBitsNeedRelease (owned=[" +
                       std::to_wstring(mb.toggles.owned[0]) + L"," +
                       std::to_wstring(mb.toggles.owned[1]) + L"] pendingCopy=" +
                       std::to_wstring(mb.toggles.pendingCopy) + L" upg=" +
                       std::to_wstring(mb.toggles.upgradeActive) + L"/" +
                       std::to_wstring(mb.toggles.upgradeMask) + L")"));
                return false;
            }
        }

        ToggleBinding next{};
        next.window = ownerWindow;
        next.tid = GetWindowThreadProcessId(reinterpret_cast<HWND>(ownerWindow), &next.pid);
        if (!next.tid || next.pid != GetCurrentProcessId()) {
            SetBindToggleDiag(L"BindToggles: ownerWindow invalid or foreign pid");
            return false;
        }
        // Never assume a local function pointer is valid in the game.
        ModuleInfo remote{};
        uint32_t rva = 0;
        if (!proc.GetModuleInfo(L"user32.dll", remote) ||
            !il2cpp.FindExportRva(proc, remote.base, "GetWindowThreadProcessId", rva) ||
            rva >= remote.size) {
            SetBindToggleDiag(L"BindToggles: failed resolving user32!GetWindowThreadProcessId");
            return false;
        }
        next.getWindowThreadProcessId = remote.base + rva;
        next.hero = world.hero;
        next.frames[0] = world.verifiedFrame;
        next.frames[1] = world.predictedFrame;
        next.fields[0] = {compIds.health, kOffHealthInfiniteEnabled, 1, kToggleHp};
        next.fields[1] = {compIds.stamina, kOffStaminaInfiniteEnabled, 1, kToggleStamina};
        next.fields[2] = {compIds.focus, kOffFocusInfiniteEnabled, 1, kToggleFocus};
        next.fields[3] = {compIds.health, kOffHealthPreventDeath, kPreventDeathDebugFlag, kTogglePreventDeath};
        next.fields[4] = {compIds.specialState, kOffSpecialStateFlags, kSpecialStateInvincible, kToggleInvincible};
        next.fields[5] = {compIds.aiTargetable, kOffAiTargetableReasons, kNonTargetableDebugBit, kToggleInvisible};
        const bool upgradeLive = mb.toggles.upgradeActive != 0 || mb.toggles.upgradeMask != 0;
        if (upgradeLive) {
            // While F7 is active, NrfwToggleUpdate still executes .Lwindow on every
            // Update even when requested == 0. Verify ownership matches and update
            // only the tail (hero/frames/fields) so .Lwindow never sees torn fields.
            const auto& cur = mb.toggles.binding;
            if (cur.getWindowThreadProcessId != next.getWindowThreadProcessId ||
                cur.window != next.window || cur.pid != next.pid || cur.tid != next.tid) {
                SetBindToggleDiag(L"BindToggles: active F7 owned by mismatched window/pid/tid");
                return false;
            }
            constexpr size_t kTailOff = offsetof(ToggleBinding, hero);
            static_assert(kTailOff == 24 && kTailOff < sizeof(ToggleBinding));
            const auto* tailPtr = reinterpret_cast<const uint8_t*>(&next) + kTailOff;
            if (!proc.WriteBytes(ToggleAddress() + offsetof(BridgeToggles, binding) + kTailOff,
                                 tailPtr, sizeof(ToggleBinding) - kTailOff)) {
                SetBindToggleDiag(L"BindToggles: failed writing binding tail while F7 active");
                return false;
            }
        } else if (!proc.Write(ToggleAddress() + offsetof(BridgeToggles, binding), next)) {
            SetBindToggleDiag(L"BindToggles: failed writing binding to mailbox");
            return false;
        }
        toggleBinding = next;
        SetBindToggleDiag(upgradeLive
            ? L"BindToggles: rebound hero/frames cleanly while F7 active"
            : L"BindToggles: bound hero/frames cleanly", "INFO");
        return true;
    }

    bool PublishToggles(const ActiveWorldContext& world, uint32_t wanted) {
        if (!wanted) {
            return ReleaseToggleRequest();
        }
        if (!simBridgeInstalled || !BindToggles(world)) {
            if (!simBridgeInstalled) {
                SetBindToggleDiag(L"PublishToggles: simBridge not installed");
            }
            return false;
        }
        SimBridgeMailbox mb{};
        if (!ReadInstalledBridge(mb)) {
            SetBindToggleDiag(L"PublishToggles: ReadInstalledBridge failed; clearing installed flag");
            simBridgeInstalled = false;
            return false;
        }
        const uint32_t active = mb.toggles.requested & 0xFFFF;
        if ((active & 0xFF) == wanted && (mb.toggles.requested >> 16) > kToggleUpdateBudget / 2) {
            toggleRequestPublished = true;
            return true;
        }
        uint32_t clear = (active >> 8) & wanted;
        const uint32_t rising = wanted & ~active;
        if (rising) {
            // Verified can be copied to Predicted between callbacks. Capture
            // only rising edges, before either frame can mutate the new bits.
            // Unknown or pre-existing flags must never be inferred as copies.
            for (const auto& field : toggleBinding.fields) {
                if (!(rising & field.request)) {
                    continue;
                }
                const auto loc = GetHeroComponentLoc(
                    proc, world.predEcs, field.component, field.offset + 1);
                uint8_t flags = 0;
                if (loc.Valid() && proc.Read(loc.addr + field.offset, flags) && !(flags & field.mask)) {
                    clear |= field.request;
                }
            }
        }
        const uint32_t request = wanted | (clear << 8) | (kToggleUpdateBudget << 16);
        if (!CanWork() || !ReadInstalledBridge(mb) || !proc.Write(ToggleAddress(), request)) {
            SetBindToggleDiag(L"PublishToggles: failed writing requested word");
            return false;
        }
        toggleRequestPublished = true;
        return true;
    }

    // Confirm local effects separately from the request. Both frames can be
    // replaced by rollback and an accepted mailbox can still be pending.
    using PersonalComponents = std::array<ComponentLoc, 2>;

    // Preflight both images before a refill. Maxima can differ for a frame
    // (equipment, a temporary cap or rollback), so derive each independently.
    template<size_t CapOffset, size_t MaxOffset>
    bool RefillPair(const PersonalComponents& pair) {
        static_assert(CapOffset < MaxOffset && CapOffset % 8 == 0 && MaxOffset % 8 == 0);
        static_assert(kOffHealthAmount == 0 && kOffStaminaAmount == 0 && kOffFocusAmount == 0);
        int64_t current[2]{}, target[2]{};
        for (int i = 0; i < 2; ++i) {
            int64_t values[MaxOffset / sizeof(int64_t) + 1]{};
            if (!pair[i].StillOwned(proc) || !proc.ReadBytes(pair[i].addr, values, sizeof(values))) return false;
            current[i] = values[0];
            target[i] = ComputeEffectiveMax(values[MaxOffset / 8], values[CapOffset / 8]);
            if (target[i] <= 0 || target[i] > 10000000LL * kFpOne) return false;
        }
        for (int i = 0; i < 2; ++i) {
            if (current[i] != target[i] && !WriteComponentField(proc, pair[i], 0, target[i])) return false;
        }
        for (int i = 0; i < 2; ++i) {
            int64_t actual = 0;
            if (!pair[i].StillOwned(proc) || !proc.Read(pair[i].addr, actual) || actual != target[i]) return false;
        }
        return true;
    }

    // UI order F1..F6 differs from the native flag layout (F4 needs two reasons).
    uint32_t RequestedControls() const noexcept {
        return uint32_t(lockHp.load()) | (uint32_t(lockStamina.load()) << 1) |
               (uint32_t(infiniteFocus.load()) << 2) | (uint32_t(invincible.load()) << 3) |
               (uint32_t(invisible.load()) << 4) | (uint32_t(infiniteDurability.load()) << 5);
    }

    static void CopyControlState(LiveSnapshot& snap, uint32_t requested, uint32_t confirmed) {
        snap.lockHp = (requested & 1u) != 0;
        snap.lockStamina = (requested & 2u) != 0;
        snap.infiniteFocus = (requested & 4u) != 0;
        snap.invincible = (requested & 8u) != 0;
        snap.invisible = (requested & 16u) != 0;
        snap.infiniteDurability = (requested & 32u) != 0;
        snap.pendingToggleMask = requested & ~confirmed;
    }

    uint32_t SampleControls(uint32_t mask) {
        SrwExclusiveLock guard(commandLock);
        // A second press between this sample and CommitSnapshot invalidates
        // only that control's acknowledgement, including off -> on cycles.
        unobservedControls &= ~mask;
        return RequestedControls() & mask;
    }

    ULONGLONG lastRefillMs = 0;
    uint32_t ApplyRefills(const ActiveWorldContext& world, uint32_t controls) {
        lastRefillMs = GetTickCount64();
        uint32_t confirmed = controls;
        if ((controls & 1) && !RefillPair<kOffHealthCap, kOffHealthMaxAmount>(
                {world.verHealthLoc, world.predHealthLoc})) confirmed &= ~1u;
        PersonalComponents pair{};
        if ((controls & 2) && (!PersonalPair(world, compIds.stamina, kOffStaminaInfiniteEnabled + 1, pair) ||
            !RefillPair<kOffStaminaCap, kOffStaminaMaxAmount>(pair))) confirmed &= ~2u;
        if ((controls & 4) && (!PersonalPair(world, compIds.focus, kOffFocusInfiniteEnabled + 1, pair) ||
            !RefillPair<kOffFocusCap, kOffFocusMaxAmount>(pair))) confirmed &= ~4u;
        return confirmed;
    }

    // Waiting on a command must not suspend F1-F3 for the duration of a
    // recipe batch or a slow simulation tick. Reuse the fresh owner check.
    // No nested command, bridge change or inventory write from this path.
    bool RefreshCommandWorld(ActiveWorldContext& current) {
        if (!RefreshWritableWorld(current)) return false;
        if (GetTickCount64() - lastRefillMs < kActiveTickIntervalMs) return true;
        const uint32_t resources = SampleControls(7u);
        if (resources) confirmedControls = (confirmedControls & ~7u) | ApplyRefills(current, resources);
        else lastRefillMs = GetTickCount64();
        if (simBridgeInstalled && toggleRequestPublished &&
            toggleBinding.hero == current.hero &&
            toggleBinding.frames[0] == current.verifiedFrame &&
            toggleBinding.frames[1] == current.predictedFrame) {
            const uint32_t controls = RequestedControls();
            const uint32_t wanted = (controls & 7u) |
                (controls & 8u ? kTogglePreventDeath | kToggleInvincible : 0u) |
                (controls & 16u ? kToggleInvisible : 0u);
            if (wanted != 0) {
                PublishToggles(current, wanted);
            }
        }
        if (upgrades.active && simBridgeInstalled) {
            RefreshUpgradeRecovery();
        }
        return true;
    }

    uintptr_t QolToggleAddress() const {
        return simRemoteBase + kSimBridgePageSz + offsetof(SimBridgeMailbox, qolToggles);
    }

    bool ReleaseQolToggleRequest() {
        if (publishedQolToggles == 0) {
            return true;
        }
        if (!simBridgeInstalled || !proc.Write<uint32_t>(QolToggleAddress(), 0)) {
            return false;
        }
        publishedQolToggles = 0;
        return true;
    }

    bool BindQolToggles(const ActiveWorldContext& world) {
        if (qolToggleBinding.hero == world.hero &&
            qolToggleBinding.frames[0] == world.verifiedFrame &&
            qolToggleBinding.frames[1] == world.predictedFrame) {
            return true;
        }
        if (!ReleaseQolToggleRequest()) {
            return false;
        }
        SimBridgeMailbox mb{};
        if (!proc.Read(simRemoteBase + kSimBridgePageSz, mb) ||
            mb.magic != kSimBridgeMagic || mb.stubVersion != kSimBridgeVersion ||
            mb.inHookCount != 0 || mb.qolToggles.requested != 0 || mb.qolToggles.instagibOwned) {
            return false;
        }
        if (mb.qolToggles.owned[0] || mb.qolToggles.owned[1]) {
            for (size_t i = 0; i < 2; ++i) {
                if (!mb.qolToggles.owned[i]) continue;
                const auto& ecs = i == 0 ? world.verEcs : world.predEcs;
                const auto frame = i == 0 ? world.verifiedFrame : world.predictedFrame;
                const auto oldHero = mb.qolToggles.binding.hero;
                bool retired = mb.qolToggles.binding.frames[i] != frame;
                if (!retired && oldHero != world.hero) {
                    EntityRef live{};
                    retired = !oldHero.IsActive() || oldHero.index >= ecs.capacity ||
                        (proc.Read(ecs.pInfo + size_t(oldHero.index) * kEntityInfoStride, live) &&
                         live.version != oldHero.version);
                }
                if (retired) {
                    proc.Write<uint8_t>(QolToggleAddress() + offsetof(BridgeQolToggles, owned) + i, 0);
                }
            }
            return false;
        }
        QolToggleBinding next{};
        next.window = ownerWindow;
        next.tid = GetWindowThreadProcessId(reinterpret_cast<HWND>(ownerWindow), &next.pid);
        if (!next.tid || next.pid != GetCurrentProcessId()) {
            return false;
        }
        ModuleInfo remote{};
        uint32_t rva = 0;
        if (!proc.GetModuleInfo(L"user32.dll", remote) ||
            !il2cpp.FindExportRva(proc, remote.base, "GetWindowThreadProcessId", rva) ||
            rva >= remote.size) {
            return false;
        }
        next.getWindowThreadProcessId = remote.base + rva;
        next.hero = world.hero;
        next.frames[0] = world.verifiedFrame;
        next.frames[1] = world.predictedFrame;
        next.fields[0] = {compIds.poise, static_cast<uint16_t>(kOffPoiseInfiniteEnabled), 0x01, kQolInfinitePoise};
        next.fields[1] = {compIds.hero,  static_cast<uint16_t>(kOffHeroDebugFlags), kHeroDebugIgnoreItemReqs, kQolIgnoreItemReqs};
        next.fields[2] = {compIds.hero,  static_cast<uint16_t>(kOffHeroDebugFlags), kHeroDebugKeepItemsOnDeath, kQolKeepItemsDeath};
        next.fields[3] = {compIds.hero,  static_cast<uint16_t>(kOffHeroDebugFlags), kHeroDebugForceTornDrops, kQolForceTornDrops};
        next.fields[4] = {compIds.hero,  static_cast<uint16_t>(kOffHeroDebugFlags), kHeroDebugInstagib, kQolInstagib};
        if (!proc.Write(QolToggleAddress() + offsetof(BridgeQolToggles, binding), next)) {
            return false;
        }
        qolToggleBinding = next;
        return true;
    }

    bool PublishQolToggles(const ActiveWorldContext& world, uint32_t wanted) {
        if (!wanted) {
            return ReleaseQolToggleRequest();
        }
        if (!simBridgeInstalled || !BindQolToggles(world)) {
            return false;
        }
        // As for F1-F5, remember whether a Verified -> Predicted copy can
        // safely be released. Never assume a pre-existing bit belongs to us.
        constexpr uint32_t predClear = kQolInstagib << 8;
        if (wanted & kQolInstagib) {
            if (publishedQolToggles & kQolInstagib) {
                wanted |= publishedQolToggles & predClear;
            } else {
                const auto hero = GetHeroComponentLoc(proc, world.predEcs, compIds.hero, kOffHeroDebugFlags + 1);
                uint8_t flags = 0;
                if (hero.Valid() && proc.Read(hero.addr + kOffHeroDebugFlags, flags) &&
                    !(flags & kHeroDebugInstagib)) wanted |= predClear;
            }
        }
        if (publishedQolToggles != wanted) {
            if (!proc.Write(QolToggleAddress(), wanted)) {
                return false;
            }
            publishedQolToggles = wanted;
        }
        return true;
    }

    uintptr_t WeightlessAddress() const {
        return simRemoteBase + kSimBridgePageSz + offsetof(SimBridgeMailbox, weightless);
    }

    bool ReleaseWeightlessRequest() {
        if (!publishedWeightless) {
            return true;
        }
        if (!simBridgeInstalled || !proc.Write<uint32_t>(WeightlessAddress(), 0)) {
            return false;
        }
        publishedWeightless = 0;
        return true;
    }

    bool BindWeightless(const ActiveWorldContext& world) {
        if (weightlessBinding.hero == world.hero &&
            weightlessBinding.frames[0] == world.verifiedFrame &&
            weightlessBinding.frames[1] == world.predictedFrame) {
            return true;
        }
        if (!ReleaseWeightlessRequest()) {
            return false;
        }
        SimBridgeMailbox mb{};
        if (!proc.Read(simRemoteBase + kSimBridgePageSz, mb) ||
            mb.magic != kSimBridgeMagic || mb.stubVersion != kSimBridgeVersion ||
            mb.inHookCount != 0 || mb.weightless.requested != 0) {
            return false;
        }
        if (mb.weightless.owned[0] || mb.weightless.owned[1]) {
            for (size_t i = 0; i < 2; ++i) {
                if (!mb.weightless.owned[i]) continue;
                const auto& ecs = i == 0 ? world.verEcs : world.predEcs;
                const auto frame = i == 0 ? world.verifiedFrame : world.predictedFrame;
                const auto oldHero = mb.weightless.binding.hero;
                bool retired = mb.weightless.binding.frames[i] != frame;
                if (!retired && oldHero != world.hero) {
                    EntityRef live{};
                    retired = !oldHero.IsActive() || oldHero.index >= ecs.capacity ||
                        (proc.Read(ecs.pInfo + size_t(oldHero.index) * kEntityInfoStride, live) &&
                         live.version != oldHero.version);
                }
                if (retired) {
                    proc.Write<uint8_t>(WeightlessAddress() + offsetof(BridgeWeightless, owned) + i, 0);
                }
            }
            return false;
        }
        WeightlessBinding next{};
        next.window = ownerWindow;
        next.tid = GetWindowThreadProcessId(reinterpret_cast<HWND>(ownerWindow), &next.pid);
        if (!next.tid || next.pid != GetCurrentProcessId()) {
            return false;
        }
        ModuleInfo remote{};
        uint32_t rva = 0;
        if (!proc.GetModuleInfo(L"user32.dll", remote) ||
            !il2cpp.FindExportRva(proc, remote.base, "GetWindowThreadProcessId", rva) ||
            rva >= remote.size) {
            return false;
        }
        next.getWindowThreadProcessId = remote.base + rva;
        next.hero = world.hero;
        next.frames[0] = world.verifiedFrame;
        next.frames[1] = world.predictedFrame;
        next.compStats = compIds.stats;
        next.compHero = compIds.hero;
        next.compStamina = compIds.stamina;
        next.offStatsEquippedWeight = offStatsEquippedWeightDyn;
        next.offStatsUpdateRequested = offStatsUpdateRequestedDyn;
        next.offHeroLoadRatio = offHeroLoadRatioDyn;
        next.offHeroMoveSpeedMult = offHeroMoveSpeedMultDyn;
        next.offHeroWeightClass = offHeroWeightClassDyn;
        next.offStaminaWeightRegen = offStaminaWeightRegenDyn;
        next.targetMoveSpeedMult = kWeightlessMoveSpeedMult;
        next.targetStaminaRegen = kWeightlessStaminaRegen;
        if (!proc.Write(WeightlessAddress() + offsetof(BridgeWeightless, binding), next)) {
            return false;
        }
        weightlessBinding = next;
        return true;
    }

    bool PublishWeightless(const ActiveWorldContext& world, bool wanted) {
        if (!wanted) {
            return ReleaseWeightlessRequest();
        }
        if (!simBridgeInstalled || compIds.stats <= 0 || compIds.hero <= 0 || compIds.stamina <= 0 ||
            !BindWeightless(world)) {
            return false;
        }
        if (publishedWeightless != 1u) {
            if (!proc.Write<uint32_t>(WeightlessAddress(), 1u)) {
                return false;
            }
            publishedWeightless = 1u;
        }
        return true;
    }

    uintptr_t MultipliersAddress() const {
        return simRemoteBase + kSimBridgePageSz + offsetof(SimBridgeMailbox, multipliers);
    }

    bool ReleaseMultipliersRequest() {
        if (!publishedMultipliers) {
            return true;
        }
        if (!simBridgeInstalled || !proc.Write<uint32_t>(MultipliersAddress(), 0)) {
            return false;
        }
        publishedMultipliers = 0;
        publishedExpMultFp = kFpOne;
        publishedInsightMultFp = kFpOne;
        return true;
    }

    bool BindMultipliers(const ActiveWorldContext& world) {
        if (multipliersBinding.hero == world.hero &&
            multipliersBinding.frames[0] == world.verifiedFrame &&
            multipliersBinding.frames[1] == world.predictedFrame) {
            return true;
        }
        if (!ReleaseMultipliersRequest()) {
            return false;
        }
        SimBridgeMailbox mb{};
        if (!proc.Read(simRemoteBase + kSimBridgePageSz, mb) ||
            mb.magic != kSimBridgeMagic || mb.stubVersion != kSimBridgeVersion ||
            mb.inHookCount != 0 || mb.multipliers.requested != 0) {
            return false;
        }
        if (mb.multipliers.owned[0] || mb.multipliers.owned[1]) {
            for (size_t i = 0; i < 2; ++i) {
                if (!mb.multipliers.owned[i]) continue;
                const auto& ecs = i == 0 ? world.verEcs : world.predEcs;
                const auto frame = i == 0 ? world.verifiedFrame : world.predictedFrame;
                const auto oldHero = mb.multipliers.binding.hero;
                bool retired = mb.multipliers.binding.frames[i] != frame;
                if (!retired && oldHero != world.hero) {
                    EntityRef live{};
                    retired = !oldHero.IsActive() || oldHero.index >= ecs.capacity ||
                        (proc.Read(ecs.pInfo + size_t(oldHero.index) * kEntityInfoStride, live) &&
                         live.version != oldHero.version);
                }
                if (retired) {
                    proc.Write<uint8_t>(MultipliersAddress() + offsetof(BridgeMultipliers, owned) + i, 0);
                }
            }
            return false;
        }
        MultiplierBinding next{};
        next.window = ownerWindow;
        next.tid = GetWindowThreadProcessId(reinterpret_cast<HWND>(ownerWindow), &next.pid);
        if (!next.tid || next.pid != GetCurrentProcessId()) {
            return false;
        }
        ModuleInfo remote{};
        uint32_t rva = 0;
        if (!proc.GetModuleInfo(L"user32.dll", remote) ||
            !il2cpp.FindExportRva(proc, remote.base, "GetWindowThreadProcessId", rva) ||
            rva >= remote.size) {
            return false;
        }
        next.getWindowThreadProcessId = remote.base + rva;
        next.hero = world.hero;
        next.frames[0] = world.verifiedFrame;
        next.frames[1] = world.predictedFrame;
        next.compHero = compIds.hero;
        next.compStats = compIds.stats;
        next.offHeroExpMult = offHeroExpMultDyn;
        next.offStatsInsight = offStatsInsightDyn;
        next.offStatsUpdateRequested = offStatsUpdateRequestedDyn;
        next.expMultFp = kFpOne;
        next.insightMultFp = kFpOne;
        if (!proc.Write(MultipliersAddress() + offsetof(BridgeMultipliers, binding), next)) {
            return false;
        }
        multipliersBinding = next;
        publishedExpMultFp = kFpOne;
        publishedInsightMultFp = kFpOne;
        return true;
    }

    bool PublishMultipliers(const ActiveWorldContext& world, float expMult, float insightMult) {
        const float clampedExp = std::clamp(expMult, kMinExpMultiplier, kMaxExpMultiplier);
        const float clampedIns = std::clamp(insightMult, kMinInsightMultiplier, kMaxInsightMultiplier);
        const bool wantExp = clampedExp > 1.0f && compIds.hero > 0;
        const bool wantIns = clampedIns > 1.0f && compIds.stats > 0;
        const uint32_t wanted = (wantExp ? kMultExp : 0u) | (wantIns ? kMultInsight : 0u);
        if (!wanted) {
            return ReleaseMultipliersRequest();
        }
        if (!simBridgeInstalled && !EnsureSimBridgeInstalled(&world)) {
            return false;
        }
        if (!BindMultipliers(world)) {
            return false;
        }
        const int64_t expFp = wantExp
            ? std::clamp<int64_t>(static_cast<int64_t>(std::llround(static_cast<double>(clampedExp) * 65536.0)),
                                  kFpOne, static_cast<int64_t>(kMaxExpMultiplier) * kFpOne)
            : kFpOne;
        const int64_t insFp = wantIns
            ? std::clamp<int64_t>(static_cast<int64_t>(std::llround(static_cast<double>(clampedIns) * 65536.0)),
                                  kFpOne, static_cast<int64_t>(kMaxInsightMultiplier) * kFpOne)
            : kFpOne;
        const uintptr_t bindBase = MultipliersAddress() + offsetof(BridgeMultipliers, binding);
        if (publishedExpMultFp != expFp) {
            if (!proc.Write<int64_t>(bindBase + offsetof(MultiplierBinding, expMultFp), expFp)) {
                return false;
            }
            publishedExpMultFp = expFp;
        }
        if (publishedInsightMultFp != insFp) {
            if (!proc.Write<int64_t>(bindBase + offsetof(MultiplierBinding, insightMultFp), insFp)) {
                return false;
            }
            publishedInsightMultFp = insFp;
        }
        if (publishedMultipliers != wanted) {
            if (!proc.Write<uint32_t>(MultipliersAddress(), wanted)) {
                return false;
            }
            publishedMultipliers = wanted;
        }
        return true;
    }

    void ApplyOneGlobalsByteToggle(
        uintptr_t verGlobals,
        uintptr_t predGlobals,
        size_t offset,
        bool enabled,
        bool soloAllowed,
        GlobalsByteBackup& backup) {
        if (!enabled || !soloAllowed || !ProcessMemory::IsValidUserAddress(verGlobals) ||
            !ProcessMemory::IsValidUserAddress(predGlobals)) {
            RestoreGlobalsByteToggle(offset, backup);
            return;
        }
        if (!backup.saved || backup.verGlobals != verGlobals || backup.predGlobals != predGlobals) {
            RestoreGlobalsByteToggle(offset, backup);
            // The two frames can start in different states. Never borrow
            // the verified value for the predicted frame on release.
            if (!proc.Read<uint8_t>(verGlobals + offset, backup.origVer) ||
                !proc.Read<uint8_t>(predGlobals + offset, backup.origPred)) {
                return;
            }
            backup.verGlobals = verGlobals;
            backup.predGlobals = predGlobals;
            backup.saved = true;
        }
        uint8_t curVer = 0, curPred = 0;
        if (proc.Read<uint8_t>(verGlobals + offset, curVer) && curVer != 1) {
            proc.Write<uint8_t>(verGlobals + offset, 1);
        }
        if (proc.Read<uint8_t>(predGlobals + offset, curPred) && curPred != 1) {
            proc.Write<uint8_t>(predGlobals + offset, 1);
        }
    }

    void RestoreGlobalsByteToggle(size_t offset, GlobalsByteBackup& backup) {
        if (!backup.saved) return;
        if (ProcessMemory::IsValidUserAddress(backup.verGlobals)) {
            proc.Write<uint8_t>(backup.verGlobals + offset, backup.origVer);
        }
        if (backup.predGlobals != backup.verGlobals && ProcessMemory::IsValidUserAddress(backup.predGlobals)) {
            proc.Write<uint8_t>(backup.predGlobals + offset, backup.origPred);
        }
        backup = {};
    }

    bool CanUseInstagib(const ActiveWorldContext& world) const {
        return simBridgeInstalled && simTargets.instagibSite.address && compIds.hero > 0 &&
               activeAccessMode != AccessMode::ReadOnly && IsSoloLocalRealm(world);
    }

    void ApplyRealTimeToggles(const ActiveWorldContext& world) {
        if (!CanWork()) {
            ReleaseToggleRequest();
            ReleaseQolToggleRequest();
            return;
        }
        const uint32_t controls = SampleControls(0x3fu);
#ifdef NRFW_COOP_SYNC_PROTO
        if (world.access == WorldAccess::Coop && simTargets.coopSyncReady) {
            RefreshCoopSyncState(&world);
            // Skip local-only 16ms Verified polling writes for F1-F5 in Co-op proto mode
            // so local writes never race Photon checksum verification.
            ReleaseToggleRequest();
            ReleaseQolToggleRequest();
            ReleaseWeightlessRequest();
            ReleaseMultipliersRequest();
            if (lastCoopSyncState.selfTestState == 1) {
                if (coopSyncLastWorldRev != worldRevision) {
                    coopSyncLastWorldRev = worldRevision;
                    coopSyncLastToggleMask = 0;
                }
                const uint32_t desired = controls & 0x1Fu;
                const uint32_t changeMask = desired ^ coopSyncLastToggleMask;
                if (changeMask != 0) {
                    SimBridgeMailbox resp{};
                    const auto st = SendCoopSyncCommand(
                        world, kCoopSyncOpSetToggles,
                        static_cast<uint32_t>(world.playerRef),
                        changeMask | (desired << 8),
                        ++coopSyncNonce, 0, resp);
                    if (st == SimInvokeStatus::Completed && resp.resultCode == 1) {
                        coopSyncLastToggleMask = desired;
                    } else {
                        PublishActionFeedback(false, Tr(
                            L"双端同帧开关发送失败（等待自检或 Photon 发送失败）",
                            L"Co-op sync toggle send failed"));
                    }
                }
                confirmedControls = (confirmedControls & ~0x1Fu) | coopSyncLastToggleMask;
            }
            if (controls & 32u) {
                if (ApplyInfiniteDurabilityToggle(world)) confirmedControls |= 32u;
                else confirmedControls &= ~32u;
            } else {
                confirmedControls &= ~32u;
            }
            return;
        }
#endif
        const uint32_t wanted = (controls & 7) |
            (controls & 8 ? kTogglePreventDeath | kToggleInvincible : 0) |
            (controls & 16 ? kToggleInvisible : 0);
        const bool published = PublishToggles(world, wanted);
        if (published) {
            if (toggleWarningShown) {
                AppendDiag("TOGGLE", "INFO", L"ApplyRealTimeToggles: protection flags warning cleared");
                UpdateDiagRuntimeState(&world);
            }
            toggleWarningShown = false;
        } else if (!toggleWarningShown) {
            toggleWarningShown = true;
            AppendDiag("TOGGLE", "WARN", L"ApplyRealTimeToggles: PublishToggles failed; warning shown");
            UpdateDiagRuntimeState(&world);
            PublishActionFeedback(false, Tr(
                L"保护标志尚未生效，正在重试。生命、体力、专注独立回读",
                L"Waiting for protection flags. Resource refills are checked separately."));
        }

        // Wave 2: Solo-gated crash-safe QoL toggles (unlocked in RiskAll mode)
        const bool isSolo = EffectiveCanEditRealm(world.access, activeAccessMode);
        // The damage correction is process-wide. RiskAll must never extend it
        // to a shared realm, even when only the local player is present.
        // A resumed solo session may need another tick to drain its old
        // bridge. Preserve the user's intent while waiting for installation.
        bool instagibOn = qolInstagib.load() && simBridgeInstalled;
        if (instagibOn) {
            uint8_t failed = 0;
            if (!CanUseInstagib(world) ||
                !proc.Read(QolToggleAddress() + offsetof(BridgeQolToggles, instagibFailed), failed) || failed) {
                instagibOn = false;
                qolInstagib.store(false);
                PublishActionFeedback(false, Tr(
                    L"一击必杀已关闭，请检查本地单人状态和游戏版本，或其他修改器是否冲突",
                    L"Instagib disabled. Check the local solo session, game build and other trainers."));
            }
        }
        const uint32_t qolWanted = isSolo ? (
            (qolInfinitePoise.load() && compIds.poise > 0 ? kQolInfinitePoise : 0u) |
            (qolIgnoreItemReqs.load() ? kQolIgnoreItemReqs : 0u) |
            (qolKeepItemsOnDeath.load() ? kQolKeepItemsDeath : 0u) |
            (qolForceTornDrops.load() ? kQolForceTornDrops : 0u) |
            (instagibOn ? kQolInstagib : 0u)) : 0u;
        const bool qolPublished = PublishQolToggles(world, qolWanted);
        if (instagibOn && !qolPublished && !instagibWarningShown) {
            PublishActionFeedback(false, Tr(L"一击必杀尚未生效，正在重试",
                                            L"Waiting for Instagib. Retrying."));
        }
        instagibWarningShown = instagibOn && !qolPublished;
        PublishWeightless(world, isSolo && qolWeightless.load());
        // Personal local-hero progression multipliers (solo & local-hero co-op; unlocked in RiskAll; blocked in ReadOnly)
        const bool canEditPersonal = EffectiveCanEditHero(world.access, activeAccessMode);
        PublishMultipliers(world, canEditPersonal ? qolExpMult.load() : 1.0f,
                           canEditPersonal ? qolInsightMult.load() : 1.0f);

        // Wave 2: Verified _globals_ byte toggles with original-value backup & restore
        uintptr_t verGlobals = 0, predGlobals = 0;
        const bool hasGlobals =
            proc.ReadPointer(world.verifiedFrame + kOffFrameGlobals, verGlobals) &&
            ProcessMemory::IsValidUserAddress(verGlobals) &&
            proc.ReadPointer(world.predictedFrame + kOffFrameGlobals, predGlobals) &&
            ProcessMemory::IsValidUserAddress(predGlobals);
        ApplyOneGlobalsByteToggle(verGlobals, predGlobals, kOffGlobalsIgnoreTraitReqs, qolIgnoreTraitReqs.load(), isSolo && hasGlobals, bakIgnoreTraitReqs);
        ApplyOneGlobalsByteToggle(verGlobals, predGlobals, kOffGlobalsLosslessFishing, qolLosslessFishing.load(), isSolo && hasGlobals, bakLosslessFishing);
        ApplyOneGlobalsByteToggle(verGlobals, predGlobals, kOffGlobalsRareOnlyFishing, qolRareOnlyFishing.load(), isSolo && hasGlobals, bakRareOnlyFishing);
        ApplyParryWindowMultiplier(world, isSolo);
        ApplyGatherDropMultiplier(world, isSolo);

        uint32_t confirmed = ApplyRefills(world, controls);
        auto flag = [&](const ComponentLoc& loc, size_t offset, uint8_t mask) {
            uint8_t value = 0;
            return published && loc.StillOwned(proc) && proc.Read(loc.addr + offset, value) && (value & mask) == mask;
        };
        for (const auto* ecs : {&world.verEcs, &world.predEcs}) {
            const auto& health = ecs == &world.verEcs ? world.verHealthLoc : world.predHealthLoc;
            if ((controls & 8) && (!flag(health, kOffHealthPreventDeath, kPreventDeathDebugFlag) ||
                !flag(GetHeroComponentLoc(proc, *ecs, compIds.specialState, 8), kOffSpecialStateFlags,
                      kSpecialStateInvincible))) confirmed &= ~8u;
            if ((controls & 16) && !flag(GetHeroComponentLoc(proc, *ecs, compIds.aiTargetable,
                kOffAiTargetableReasons + 2), kOffAiTargetableReasons, kNonTargetableDebugBit)) confirmed &= ~16u;
        }
        if ((controls & 32) && !ApplyInfiniteDurabilityToggle(world)) confirmed &= ~32u;
        confirmedControls = confirmed;
        uint32_t resourceFlagMissing = 0;
        if (simBridgeInstalled && (controls & 7u) != 0) {
            if (!published) {
                resourceFlagMissing |= 0x100u;
            }
            const uint32_t refilledRes = controls & confirmed & 7u;
            if (refilledRes != 0) {
                for (int fi = 0; fi < 2; ++fi) {
                    const auto& ecs = (fi == 0) ? world.verEcs : world.predEcs;
                    const auto& health = (fi == 0) ? world.verHealthLoc : world.predHealthLoc;
                    const uint32_t shift = static_cast<uint32_t>(fi * 4);
                    if ((refilledRes & 1u) && !flag(health, kOffHealthInfiniteEnabled, 1)) {
                        resourceFlagMissing |= (1u << shift);
                    }
                    if ((refilledRes & 2u) &&
                        !flag(GetHeroComponentLoc(proc, ecs, compIds.stamina, kOffStaminaInfiniteEnabled + 1),
                              kOffStaminaInfiniteEnabled, 1)) {
                        resourceFlagMissing |= (2u << shift);
                    }
                    if ((refilledRes & 4u) &&
                        !flag(GetHeroComponentLoc(proc, ecs, compIds.focus, kOffFocusInfiniteEnabled + 1),
                              kOffFocusInfiniteEnabled, 1)) {
                        resourceFlagMissing |= (4u << shift);
                    }
                }
            }
        }
        if (resourceFlagMissing != lastDiagResourceFlagMissing) {
            lastDiagResourceFlagMissing = resourceFlagMissing;
            AppendDiag("TOGGLE", resourceFlagMissing ? "WARN" : "INFO",
                       L"Resource infinite-flag state changed while ApplyRefills confirmed: published=" +
                       std::to_wstring(published ? 1 : 0) +
                       L" missingMask=" + FormatHexW(resourceFlagMissing) +
                       L" (verBits=" + FormatHexW(resourceFlagMissing & 0x7u) +
                       L" predBits=" + FormatHexW((resourceFlagMissing >> 4) & 0x7u) + L")");
            UpdateDiagRuntimeState(&world);
        }
        const uint32_t mismatch = controls & ~confirmed;
        if (mismatch != lastDiagConfirmedMismatch) {
            lastDiagConfirmedMismatch = mismatch;
            AppendDiag("TOGGLE", mismatch ? "WARN" : "INFO",
                       L"Confirmed controls mismatch changed: requested=0x" + std::to_wstring(controls) +
                       L" confirmed=0x" + std::to_wstring(confirmed) +
                       L" mismatch=0x" + std::to_wstring(mismatch));
            UpdateDiagRuntimeState(&world);
        }
    }

    bool InventoryPairStillCurrent(const ActiveWorldContext& bound,
                                   const ResolvedInventory& verified, const ResolvedInventory& predicted,
                                   EntityRef itemOwner = {}) {
        ActiveWorldContext current{};
        if (!RefreshWritableWorld(current) || current.verifiedFrame != bound.verifiedFrame ||
            current.predictedFrame != bound.predictedFrame || bound.IsPeerHero(itemOwner) ||
            current.IsPeerHero(itemOwner)) return false;
        ResolvedInventory a{}, b{};
        return ResolveHeroInventory(proc, current.verEcs, compIds.inventory, a) && a == verified &&
               ResolveHeroInventory(proc, current.predEcs, compIds.inventory, b) && b == predicted &&
               a.inventoryIndex == b.inventoryIndex && a.inventoryVersion == b.inventoryVersion;
    }

    bool RejectStaleItem() {
        forceBagRefresh = true;
        PublishActionFeedback(false, Tr(L"背包、装备或物品归属已变化，请核对本人背包后重试",
            L"Inventory, equipment or ownership changed. Review your bag before retrying."));
        return false;
    }

    bool ApplyItemMutation(const ActiveWorldContext& w, const ResolvedInventory& ver, const ResolvedInventory& pred,
                           const uintptr_t (&targets)[2], const std::vector<uint8_t>& original,
                           int64_t expectedGuid, bool equipped, const ItemMutation& edit) {
        forceBagRefresh = true;
        if (original.size() != itemLayout.stride || edit.itemLayout.stride != itemLayout.stride)
            return RejectStaleItem();
        const auto source = ItemIdentity::From(original.data(), itemLayout);
        if (!targets[0] || !targets[1] || !source.guid || (expectedGuid && source.guid != expectedGuid) ||
            (w.access == WorldAccess::Coop && !expectedGuid) || !InventoryPairStillCurrent(w, ver, pred, source.owner)) return RejectStaleItem();
        // Decisions about sockets, enchants, rarity and repairs depend on the
        // original layout. Durability itself may differ during prediction.
        auto unchanged = [&](int k) {
            uint8_t slot[kItems37072.stride]{};
            std::array<ItemRefHandle, kEquipSlotCount> slots{};
            if (!proc.ReadBytes(targets[k], slot, itemLayout.stride) || slot[kOffItemPendingDestroy] ||
                ItemIdentity::From(slot, itemLayout) != source ||
                !ReadEquipmentSlots(proc, k ? w.predEcs : w.verEcs, compIds.equipment, slots) ||
                (FindEquipSlotIndex(slots, source.ref) >= 0) != equipped) return false;
            for (auto off : {kOffItemHasStats, itemLayout.hasDurability, itemLayout.hasEnchantment, itemLayout.hasWeapon,
                             kOffItemRarity, kOffItemLevel}) {
                if (slot[off] != original[off]) return false;
            }
            if (slot[itemLayout.hasDurability] && ReadSlot<int32_t>(slot, itemLayout.maxDurability) !=
                ReadSlot<int32_t>(original.data(), itemLayout.maxDurability)) return false;
            return !slot[itemLayout.hasEnchantment] || !std::memcmp(slot + itemLayout.enchantmentComp,
                original.data() + itemLayout.enchantmentComp, kItemEnchantmentCompSize);
        };
        if (!unchanged(0) || !unchanged(1)) return RejectStaleItem();
        auto unconfirmed = [&] {
            PublishActionFeedback(false, Tr(L"未能在两帧确认全部修改，请先刷新本人背包核对",
                L"Could not confirm the full edit in both frames. Refresh and check your bag."));
            return false;
        };
        for (int k = 0; k < 2; ++k) {
            if (k && targets[1] == targets[0]) break;
            if (!InventoryPairStillCurrent(w, ver, pred, source.owner) || !unchanged(k) ||
                !edit.Apply(proc, targets[k])) return unconfirmed();
        }
        if (!InventoryPairStillCurrent(w, ver, pred, source.owner) || !edit.Confirm(proc, targets[0], source) ||
            !edit.Confirm(proc, targets[1], source)) return unconfirmed();
        FinalizeItemMutation(w, ver, pred, source.ref, equipped);
        return true;
    }

    // Inventory array positions may differ while the predicted view reorders.
    // Collect both images before any repair. Only a unique common item may
    // receive durability, even if an old slot remains readable after a trade.
    bool ApplyInfiniteDurabilityToggle(const ActiveWorldContext& world) {
        if (!compIds.InventoryValid()) return false;
        ResolvedInventory inv[2]{};
        bool needsRepair = false;
        for (int k = 0; k < 2; ++k) {
            auto& buf = durabilityScanBuf[k];
            if (!ResolveHeroInventory(proc, k ? world.predEcs : world.verEcs, compIds.inventory, inv[k])) return false;
            buf.resize(size_t(inv[k].count) * itemLayout.stride);
            if (!buf.empty() && !proc.ReadBytes(inv[k].itemsPtr, buf.data(), buf.size())) return false;
            for (size_t off = 0; off < buf.size(); off += itemLayout.stride) {
                const uint8_t* slot = buf.data() + off;
                if (slot[kOffItemPendingDestroy] || !slot[itemLayout.hasDurability]) continue;
                if (ReadSlot<int32_t>(slot, itemLayout.maxDurability) > ReadSlot<int32_t>(slot, itemLayout.durability)) {
                    needsRepair = true;
                    break;
                }
            }
        }
        if (!needsRepair) return true;
        if (!InventoryPairStillCurrent(world, inv[0], inv[1])) return false;

        struct SlotPair { const uint8_t* slot[2]{}; bool ambiguous = false; };
        std::unordered_map<uint64_t, SlotPair> items;
        for (int k = 0; k < 2; ++k) {
            const auto& buf = durabilityScanBuf[k];
            for (size_t off = 0; off < buf.size(); off += itemLayout.stride) {
                const auto* slot = buf.data() + off;
                if (slot[kOffItemPendingDestroy]) continue;
                auto& item = items[ReadSlot<uint64_t>(slot, kOffItemRef)];
                if (item.slot[k]) item.ambiguous = true;
                item.slot[k] = slot;
            }
        }

        bool ready = true;
        std::vector<ItemRefHandle> changed[2];
        for (const auto& entry : items) {
            const auto& pair = entry.second;
            const auto* a = pair.slot[0];
            const auto* b = pair.slot[1];
            if (!(a && a[itemLayout.hasDurability]) && !(b && b[itemLayout.hasDurability])) continue;
            if (!a || !b || !a[itemLayout.hasDurability] || !b[itemLayout.hasDurability] || pair.ambiguous) {
                ready = false;
                continue;
            }
            const ItemIdentity source = ItemIdentity::From(a, itemLayout);
            const int32_t limit = ReadSlot<int32_t>(a, itemLayout.maxDurability);
            if (source != ItemIdentity::From(b, itemLayout) || !source.ref.Valid() || limit <= 0 ||
                world.IsPeerHero(source.owner) || (world.access == WorldAccess::Coop && !source.guid) ||
                limit != ReadSlot<int32_t>(b, itemLayout.maxDurability)) {
                ready = false;
                continue;
            }
            if (ReadSlot<int32_t>(a, itemLayout.durability) >= limit &&
                ReadSlot<int32_t>(b, itemLayout.durability) >= limit) continue;
            const uintptr_t addr[] = {
                inv[0].itemsPtr + (a - durabilityScanBuf[0].data()),
                inv[1].itemsPtr + (b - durabilityScanBuf[1].data())
            };
            if (!InventoryPairStillCurrent(world, inv[0], inv[1], source.owner) ||
                !VerifyItemIdentity(proc, itemLayout, addr[0], source) || !VerifyItemIdentity(proc, itemLayout, addr[1], source)) {
                ready = false;
                break;
            }
            for (int k = 0; k < 2; ++k) {
                if (ReadSlot<int32_t>(pair.slot[k], itemLayout.durability) >= limit) continue;
                int32_t actual = 0, max = 0;
                if (!proc.Read(addr[k] + itemLayout.maxDurability, max) || max != limit ||
                    !proc.Read(addr[k] + itemLayout.durability, actual)) {
                    ready = false;
                    continue;
                }
                if (actual >= limit) continue;
                if (!proc.Write(addr[k] + itemLayout.durability, limit) ||
                    !proc.Read(addr[k] + itemLayout.durability, actual) || actual != limit) {
                    ready = false;
                    continue;
                }
                changed[k].push_back(source.ref);
            }
        }
        if (changed[0].empty() && changed[1].empty()) return ready;
        forceBagRefresh = true;
        if (!InventoryPairStillCurrent(world, inv[0], inv[1])) return false;
        for (int k = 0; k < 2; ++k) {
            if (changed[k].empty()) continue;
            const auto& ecs = k ? world.predEcs : world.verEcs;
            std::array<ItemRefHandle, kEquipSlotCount> slots{};
            const bool haveEquipment = ReadEquipmentSlots(proc, ecs, compIds.equipment, slots);
            bool refreshStats = false;
            for (const auto& ref : changed[k]) {
                PushItemPendingStatsUpdate(proc, ecs.frame, ref);
                if (haveEquipment && FindEquipSlotIndex(slots, ref) >= 0) refreshStats = true;
            }
            BumpInventoryDirtyVersion(proc, inv[k], !k);
            if (refreshStats) {
                const auto loc = GetHeroComponentLoc(proc, ecs, compIds.stats, offStatsUpdateRequestedDyn + 1);
                if (loc.Valid()) WriteComponentField(proc, loc, offStatsUpdateRequestedDyn, uint8_t{1});
            }
        }
        return ready;
    }

    void RestoreAllToggledFlags() {
        lockHp.store(false);
        lockStamina.store(false);
        infiniteFocus.store(false);
        invincible.store(false);
        invisible.store(false);
        infiniteDurability.store(false);
        qolInfinitePoise.store(false);
        qolIgnoreItemReqs.store(false);
        qolIgnoreTraitReqs.store(false);
        qolKeepItemsOnDeath.store(false);
        qolForceTornDrops.store(false);
        qolLosslessFishing.store(false);
        qolRareOnlyFishing.store(false);
        qolInstagib.store(false);
        qolWeightless.store(false);
        qolNoFallDamage.store(false);
        qolSpeedMultEnabled.store(false);
        qolSpeedMultiplier.store(1.0f);
        qolParryWindowMult.store(1.0f);
        qolGatherDropMult.store(1);
        qolExpMult.store(1.0f);
        qolInsightMult.store(1.0f);
        RestoreParryWindowTargets();
        RestoreGatherDropTargets();
        RestoreGlobalsByteToggle(kOffGlobalsIgnoreTraitReqs, bakIgnoreTraitReqs);
        RestoreGlobalsByteToggle(kOffGlobalsLosslessFishing, bakLosslessFishing);
        RestoreGlobalsByteToggle(kOffGlobalsRareOnlyFishing, bakRareOnlyFishing);
        ReleaseToggleRequest();
        ReleaseQolToggleRequest();
        ReleaseWeightlessRequest();
        ReleaseMultipliersRequest();
    }

    void FinalizeItemMutation(
        const ActiveWorldContext& world,
        const ResolvedInventory& verInv,
        const ResolvedInventory& predInv,
        ItemRefHandle itemRef,
        bool isEquipped) {
        PushItemPendingStatsUpdate(proc, world.verifiedFrame, itemRef);
        BumpInventoryDirtyVersion(proc, verInv, true);
        if (predInv.Valid()) {
            PushItemPendingStatsUpdate(proc, world.predictedFrame, itemRef);
            if (predInv.invPtr != verInv.invPtr) BumpInventoryDirtyVersion(proc, predInv, false);
        }
        if (isEquipped) {
            const FrameEcsCache* ecsFrames[2] = {&world.verEcs, &world.predEcs};
            for (const FrameEcsCache* ecs : ecsFrames) {
                const ComponentLoc stats = GetHeroComponentLoc(proc, *ecs, compIds.stats, offStatsUpdateRequestedDyn + 1);
                if (stats.Valid()) {
                    const uint8_t req = 1;
                    WriteComponentField<uint8_t>(proc, stats, offStatsUpdateRequestedDyn, req);
                }
            }
        }
        forceBagRefresh.store(true);
    }

    bool EnsureMarkItemKnownResolved() {
        if (simTargets.fnMarkItemKnown != 0) {
            return true;
        }
        if (!il2cpp.IsInitialized()) {
            return false;
        }
        if (simTargets.rcdaApiClass == 0) {
            simTargets.rcdaApiClass = il2cpp.FindClass(
                proc, "moon.quantum.forsaken.dll", "Quantum", "RuntimeCharacterDataAPI");
            if (simTargets.rcdaApiClass == 0) {
                simTargets.rcdaApiClass = il2cpp.FindClass(proc, "", "Quantum", "RuntimeCharacterDataAPI");
            }
        }
        Il2CppMethodDesc markItemKnown{};
        if (simTargets.rcdaApiClass != 0 &&
            il2cpp.FindMethod(proc, simTargets.rcdaApiClass, "MarkItemKnown", 4, markItemKnown) &&
            ProcessMemory::IsValidUserAddress(markItemKnown.methodPointer)) {
            simTargets.fnMarkItemKnown = markItemKnown.methodPointer;
            return true;
        }
        return false;
    }

    static bool IsScribeRecipeGuid(int64_t guid) noexcept {
        return std::binary_search(
            std::begin(kScribeRecipeGuids), std::end(kScribeRecipeGuids), guid);
    }

    bool ReadRecipeProgress(const ActiveWorldContext& world, int32_t& outLearned) const {
        outLearned = 0;
        if (compIds.hero <= 0) {
            return false;
        }
        const ComponentLoc heroLoc = GetHeroComponentLoc(proc, world.verEcs, compIds.hero, kOffHeroCharacterRef + 4);
        if (!heroLoc.Valid()) {
            return false;
        }
        int32_t charRef = 0;
        if (!proc.Read<int32_t>(heroLoc.addr + kOffHeroCharacterRef, charRef) || charRef <= 0 || charRef != world.characterRef) {
            return false;
        }

        // Collect learned recipe GUIDs (deduplicated against kScribeRecipeGuids).
        std::vector<int64_t> matched;
        matched.reserve(kScribeRecipeCount);

        // 1. Starter / default known recipes from Frame.RuntimeConfig (+0x378 -> +0xE8 -> +0x10).
        uintptr_t rtCfg = 0;
        uintptr_t defCont = 0;
        uintptr_t defArr = 0;
        uint64_t defLen = 0;
        if (!proc.ReadPointer(world.verifiedFrame + kOffFrameRuntimeConfig, rtCfg) ||
            !ProcessMemory::IsValidUserAddress(rtCfg) ||
            !proc.ReadPointer(rtCfg + kOffRuntimeCfgDefaultRecipes, defCont) ||
            !ProcessMemory::IsValidUserAddress(defCont) ||
            !proc.ReadPointer(defCont + 0x10, defArr) ||
            !ProcessMemory::IsValidUserAddress(defArr) ||
            !proc.Read(defArr + kOffIl2CppArrLength, defLen) || defLen > 2048) return false;
        std::vector<int64_t> defGuids(static_cast<size_t>(defLen));
        if (defLen && !proc.ReadBytes(defArr + kOffIl2CppArrData, defGuids.data(),
                                      defGuids.size() * sizeof(int64_t))) return false;
        for (int64_t g : defGuids) {
            if (g && IsScribeRecipeGuid(g)) matched.push_back(g);
        }

        // 2. Character KnownItemsCollection via VerifiedData (+0x198 -> +0x1F0).
        uintptr_t verData = 0;
        uintptr_t listArr = 0;
        int32_t listCount = 0;
        if (!proc.ReadPointer(world.verifiedFrame + kOffFrameVerifiedData, verData) ||
            !ProcessMemory::IsValidUserAddress(verData) ||
            !proc.ReadPointer(verData + kOffVerifiedDataCharList, listArr) ||
            !proc.Read<int32_t>(verData + kOffVerifiedDataCharList + 0x08, listCount) ||
            !ProcessMemory::IsValidUserAddress(listArr) ||
            listCount < 0 || listCount > 256) {
            return false;
        }

        // In co-op, the remote character can arrive first or be the only
        // populated entry while local data is loading. Never count defaults alone.
        uint64_t listArrLen = 0;
        if (!listCount || !proc.Read(listArr + kOffIl2CppArrLength, listArrLen) ||
            listArrLen < static_cast<uint64_t>(listCount)) return false;
        std::vector<uintptr_t> charEntries(static_cast<size_t>(listCount));
        if (!proc.ReadBytes(listArr + kOffIl2CppArrData, charEntries.data(),
                            charEntries.size() * sizeof(uintptr_t))) return false;
        uintptr_t mine = 0;
        for (uintptr_t entry : charEntries) {
            if (!entry) continue;
            int32_t ref = 0;
            if (!ProcessMemory::IsValidUserAddress(entry) || !proc.Read(entry + kOffCharEntryRef, ref)) return false;
            if (ref != charRef) continue;
            if (mine) return false;
            mine = entry;
        }
        uintptr_t contents = 0, knownItems = 0, entriesList = 0, itemsArr = 0;
        int32_t size = 0;
        if (!mine || !proc.ReadPointer(mine + kOffCharEntryContents, contents) ||
            !ProcessMemory::IsValidUserAddress(contents) ||
            !proc.ReadPointer(contents + kOffCharContentsKnownItems, knownItems) ||
            !ProcessMemory::IsValidUserAddress(knownItems) ||
            !proc.ReadPointer(knownItems + kOffKnownItemsList, entriesList) ||
            !ProcessMemory::IsValidUserAddress(entriesList) ||
            !proc.Read(entriesList + kOffListSize, size) || size < 0 || size > 8192) return false;
        if (size) {
            uint64_t itemsArrLen = 0;
            std::vector<uint8_t> raw(static_cast<size_t>(size) * kSerializedKnownItemStride);
            if (!proc.ReadPointer(entriesList + kOffListItems, itemsArr) ||
                !ProcessMemory::IsValidUserAddress(itemsArr) ||
                !proc.Read(itemsArr + kOffIl2CppArrLength, itemsArrLen) ||
                itemsArrLen < static_cast<uint64_t>(size) ||
                !proc.ReadBytes(itemsArr + kOffIl2CppArrData, raw.data(), raw.size())) return false;
            for (int32_t i = 0; i < size; ++i) {
                const uint8_t* p = raw.data() + static_cast<size_t>(i) * kSerializedKnownItemStride;
                int64_t guid = 0;
                std::memcpy(&guid, p, sizeof(guid));
                if ((p[8] & kKnownItemFlagRecipeLearned) && IsScribeRecipeGuid(guid)) matched.push_back(guid);
            }
        }
        int32_t current = 0;
        if (!proc.Read(entriesList + kOffListSize, current) || current != size ||
            !proc.Read(mine + kOffCharEntryRef, current) || current != charRef ||
            !proc.Read(heroLoc.addr + kOffHeroCharacterRef, current) || current != charRef) return false;

        std::sort(matched.begin(), matched.end());
        matched.erase(std::unique(matched.begin(), matched.end()), matched.end());
        outLearned = static_cast<int32_t>(matched.size());
        return true;
    }

    void ExecuteUnlockAllScribeRecipes(const ActiveWorldContext& world) {
        struct InFlightGuard {
            std::atomic<bool>& flag;
            ~InFlightGuard() { flag.store(false); }
        } inFlightGuard{unlockRecipesInFlight};

        int32_t learnedBefore = 0;
        const int32_t total = static_cast<int32_t>(kScribeRecipeCount);
        const bool readBefore = ReadRecipeProgress(world, learnedBefore);
        if (world.access == WorldAccess::Coop && !readBefore) {
            forceRecipeRefresh.store(true);
            PublishActionFeedback(false, Tr(L"未找到唯一的本人配方记录，等待角色载入后重试",
                L"Waiting for your own recipe list to finish loading."));
            return;
        }
        if (readBefore && learnedBefore == total) {
            forceRecipeRefresh.store(true);
            PublishActionFeedback(true, Tr(L"本人已掌握全部抄写台配方", L"All Scribe recipes already learned."));
            return;
        }
        if (!EnsureMarkItemKnownResolved()) {
            PublishActionFeedback(
                false,
                Tr(L"解锁配方失败：未解析到 RuntimeCharacterDataAPI::MarkItemKnown",
                   L"Unlock recipes failed: RuntimeCharacterDataAPI::MarkItemKnown not resolved"));
            return;
        }

        const EntityRef initialHero = world.hero;
        uint32_t totalNewlyUnlocked = 0;
        uint32_t totalProcessed = 0;
        size_t offset = 0;

        while (offset < kScribeRecipeCount) {
            if (stopRequested.load()) {
                return;
            }
            if (offset > 0) {
                ActiveWorldContext checkWorld{};
                int32_t progress = 0;
                if (!RefreshCommandWorld(checkWorld) ||
                    (world.access == WorldAccess::Coop && !ReadRecipeProgress(checkWorld, progress))) {
                    forceRecipeRefresh.store(true);
                    if (totalNewlyUnlocked > 0) {
                        PublishActionFeedback(
                            false,
                            IsEnglish()
                                ? (L"Recipe unlock stopped (scene or character changed): +" +
                                   std::to_wstring(totalNewlyUnlocked) + L" unlocked so far (" +
                                   std::to_wstring(offset) + L"/" + std::to_wstring(kScribeRecipeCount) + L" checked)")
                                : (L"解锁配方中断（场景或角色已切换）：已新解锁 " +
                                   std::to_wstring(totalNewlyUnlocked) + L" 项（已检查 " +
                                   std::to_wstring(offset) + L"/" + std::to_wstring(kScribeRecipeCount) + L"）"));
                    } else {
                        PublishActionFeedback(
                            false,
                            Tr(L"解锁配方中断：场景或角色已切换",
                               L"Recipe unlock aborted: scene or character changed"));
                    }
                    return;
                }
            }
            const size_t batchCount = std::min<size_t>(kSimBridgeMaxRecipeBatch, kScribeRecipeCount - offset);

            SimBridgeMailbox req{};
            req.op = kSimOpLearnRecipe;
            req.count = static_cast<int32_t>(batchCount);
            std::memcpy(&req.heroEntity, &initialHero, sizeof(EntityRef));
            req.recipeFlags = kKnownItemFlagRecipeLearned;
            for (size_t i = 0; i < batchCount; ++i) {
                req.recipeGuids[i] = kScribeRecipeGuids[offset + i];
            }

            SimBridgeMailbox resp{};
            const SimInvokeStatus simStatus = InvokeSimBridge(req, resp, 1500);
            if (simStatus != SimInvokeStatus::Completed || resp.resultCode != kSimResOk) {
                forceRecipeRefresh.store(true);
                const std::wstring reason =
                    (simStatus == SimInvokeStatus::Cancelled) ? CannotEdit()
                    : (simStatus == SimInvokeStatus::TimedOut)
                        ? Tr(L"游戏模拟帧未响应（已取消，请确认游戏未暂停）", L"simulation tick timed out (cancelled)")
                    : (simStatus == SimInvokeStatus::Busy)
                        ? Tr(L"上一条模拟指令仍在执行", L"previous simulation op still in flight")
                    : (simStatus == SimInvokeStatus::Completed && resp.resultCode == kSimResInvalidEnt)
                        ? Tr(L"角色实体已切换或切图", L"hero entity changed")
                        : Tr(L"模拟桥未就绪", L"simulation bridge not ready");
                if (totalNewlyUnlocked > 0) {
                    PublishActionFeedback(
                        false,
                        IsEnglish()
                            ? (L"Recipe unlock stopped (" + reason + L"): +" +
                               std::to_wstring(totalNewlyUnlocked) + L" unlocked so far (" +
                               std::to_wstring(offset) + L"/" + std::to_wstring(kScribeRecipeCount) + L" checked)")
                            : (L"解锁配方中断（" + reason + L"）：已新解锁 " +
                               std::to_wstring(totalNewlyUnlocked) + L" 项（已检查 " +
                               std::to_wstring(offset) + L"/" + std::to_wstring(kScribeRecipeCount) + L"）"));
                } else {
                    PublishActionFeedback(
                        false,
                        IsEnglish()
                            ? (L"Unlock recipes failed: " + reason)
                            : (L"解锁配方失败：" + reason));
                }
                return;
            }

            if (resp.recipeProcessedCount != batchCount || resp.recipeLearnedCount > resp.recipeProcessedCount) {
                forceRecipeRefresh.store(true);
                PublishActionFeedback(false, Tr(L"配方批次未完整确认，已停止。请核对本人已掌握的配方",
                    L"Recipe batch incomplete. Stopped. Check your learned recipes."));
                return;
            }
            totalNewlyUnlocked += resp.recipeLearnedCount;
            totalProcessed += resp.recipeProcessedCount;
            offset += batchCount;

            if (offset < kScribeRecipeCount) {
                Sleep(16);
            }
        }

        int32_t learnedAfter = 0;
        ActiveWorldContext postWorld{};
        const bool postWorldValid = RefreshWritableWorld(postWorld);
        const bool postReadOk = postWorldValid && ReadRecipeProgress(postWorld, learnedAfter);
        if (postReadOk) {
            cachedLearnedRecipes = learnedAfter;
            cachedHasRecipeProgress = true;
            lastRecipeReadOk = true;
            lastRecipeReadMs = GetTickCount64();
        }
        forceRecipeRefresh.store(true);

        if (!postReadOk || learnedAfter != total || totalProcessed != kScribeRecipeCount) {
            const auto progress = postReadOk ? std::to_wstring(learnedAfter) : std::wstring(L"?");
            PublishActionFeedback(false, IsEnglish()
                ? L"Personal recipes confirmed " + progress + L"/" + std::to_wstring(total) + L". Check progress before retrying."
                : L"本人配方已确认 " + progress + L"/" + std::to_wstring(total) + L"，请先核对进度");
            return;
        }
        const auto added = readBefore ? learnedAfter - learnedBefore : static_cast<int32_t>(totalNewlyUnlocked);
        PublishActionFeedback(true, IsEnglish()
            ? L"All " + std::to_wstring(total) + L" Scribe recipes confirmed (+" + std::to_wstring(added) + L")"
            : L"本人已掌握全部 " + std::to_wstring(total) + L" 项抄写台配方（新增 " + std::to_wstring(added) + L" 项）");
    }

    // Resolve both copies before touching either. A disappearing predicted
    // component must not produce a one-sided mutation followed by "success".
    bool PersonalPair(const ActiveWorldContext& w, int id, int stride, PersonalComponents& out) const {
        out[0] = GetHeroComponentLoc(proc, w.verEcs, id, stride);
        out[1] = GetHeroComponentLoc(proc, w.predEcs, id, stride);
        return out[0].Valid() && out[1].Valid();
    }

    template<class T>
    bool ConfirmValue(const PersonalComponents& pair, size_t offset, T expected) const {
        for (const auto& loc : pair) {
            T actual{};
            if (!loc.StillOwned(proc) || !proc.Read(loc.addr + offset, actual) || actual != expected) return false;
        }
        return true;
    }

    template<class T>
    bool SetPersonalValue(const PersonalComponents& pair, size_t offset, T value) {
        if (!pair[0].StillOwned(proc) || !pair[1].StillOwned(proc)) return false;
        for (const auto& loc : pair) {
            if (!WriteComponentField(proc, loc, offset, value)) return false;
        }
        return ConfirmValue(pair, offset, value);
    }

    bool ChangeLevel(const ActiveWorldContext& w, int32_t level) {
        PersonalComponents levels{}, stats{};
        if (!PersonalPair(w, compIds.level, 0x18, levels) ||
            (compIds.stats > 0 && !PersonalPair(w, compIds.stats, offStatsUpdateRequestedDyn + 1, stats))) return false;
        if (!SetPersonalValue(levels, kOffLevelValue, level) ||
            !SetPersonalValue(levels, kOffLevelExperience, int64_t{0})) return false;
        for (const auto& st : stats) {
            if (st.Valid() && !WriteComponentField(proc, st, offStatsUpdateRequestedDyn, uint8_t{1})) return false;
        }
        return true;
    }

    void ChangeCores(const ActiveWorldContext& world, bool add, int32_t amount) {
        PersonalComponents attributes{};
        if (compIds.attribute <= 0 || !EnsureAttributeFieldResolved() ||
            !PersonalPair(world, compIds.attribute, minAttrCompStride, attributes)) {
            PublishActionFeedback(false, Tr(L"尚未确认两帧的角色核心数据", L"Waiting for both copies of Cerim Cores."));
            return;
        }
        const size_t offset = static_cast<size_t>(offAttrCerimCoreCurrency);
        int32_t previous = 0;
        if (add && (!proc.Read(attributes[0].addr + offset, previous) ||
                    !ConfirmValue(attributes, offset, previous))) {
            PublishActionFeedback(false, Tr(L"核心数量变化中，请刷新后重试", L"Cerim Cores changed. Refresh and retry."));
            return;
        }
        const int32_t target = static_cast<int32_t>(std::clamp<int64_t>(
            int64_t(previous) + amount, 0, kMaxCerimCoreCurrency));
        if (SetPersonalValue(attributes, offset, target)) {
            PublishActionFeedback(true, Tr(L"本人塞利姆核心已设为 ", L"Cerim Cores set to ") + std::to_wstring(target) +
                Tr(L"（重开核心界面刷新）", L" (reopen the Core UI)"));
        } else {
            PublishActionFeedback(false, Tr(L"未能确认两帧的核心数量，请核对", L"Could not confirm both Cerim Core balances."));
        }
    }

    bool ChangeClasses(const ActiveWorldContext& world, const TrainerCommand& cmd) {
        using Kind = TrainerCommand::Type;
        const bool unlock = cmd.type == Kind::UnlockClasses;
        const bool set = cmd.type == Kind::SetClassInsight;
        const bool discover = unlock || (set ? cmd.flag : cmd.value > 0);
        const bool single = set || cmd.type == Kind::AddClassInsight;
        const auto list = single ? std::vector<int32_t>{cmd.classId} : cmd.classIds;
        if (list.empty() || std::any_of(list.begin(), list.end(), [](int id) { return id < 1 || id > kMaxClassId; }))
            return false;

        PersonalComponents classes{};
        if (!PersonalPair(world, compIds.classComp, kClassComponentSize, classes)) return false;
        std::array<bool, kMaxClassId + 1> visited{};
        int count = 0;
        uint16_t current = 0, total = 0;
        for (int id : list) {
            if (visited[id]) continue;
            visited[id] = true;
            // A multi-class request can span a respawn or sparse-set relocation.
            if (count > 0) {
                ActiveWorldContext fresh{};
                if (!RefreshWritableWorld(fresh) ||
                    !PersonalPair(fresh, compIds.classComp, kClassComponentSize, classes)) return false;
            }
            const size_t slot = static_cast<size_t>(id) * kClassSlotStride;
            if (!unlock) {
                uint16_t oldCurrent = 0, oldTotal = 0;
                if (!proc.Read(classes[0].addr + slot + kOffClassCurrentPoints, oldCurrent) ||
                    !proc.Read(classes[0].addr + slot + kOffClassTotalPoints, oldTotal) ||
                    !ConfirmValue(classes, slot + kOffClassCurrentPoints, oldCurrent) ||
                    !ConfirmValue(classes, slot + kOffClassTotalPoints, oldTotal)) return false;
                const auto delta = static_cast<int64_t>(cmd.value);
                current = static_cast<uint16_t>(std::clamp<int64_t>((set ? 0 : oldCurrent) + delta, 0, kMaxInsightPoints));
                total = static_cast<uint16_t>(std::clamp<int64_t>(
                    oldTotal + (set ? 0 : std::max<int64_t>(delta, 0)), current, kMaxInsightPoints));
            }
            if (discover) {
                for (const auto& cls : classes) {
                    uint64_t packed = 0;
                    if (!proc.Read(cls.addr + slot + kOffClassPackedData, packed)) return false;
                    if (!(packed & kClassDiscoveredBit) &&
                        !WriteComponentField(proc, cls, slot + kOffClassPackedData, packed | kClassDiscoveredBit)) return false;
                    if (!proc.Read(cls.addr + slot + kOffClassPackedData, packed) || !(packed & kClassDiscoveredBit)) return false;
                }
            }
            if (!unlock && (!SetPersonalValue(classes, slot + kOffClassCurrentPoints, current) ||
                            !SetPersonalValue(classes, slot + kOffClassTotalPoints, total))) return false;
            ++count;
        }
        for (const auto& cls : classes) {
            if (!WriteComponentField(proc, cls, kOffClassRefresh, uint8_t{1})) return false;
        }
        if (single) {
            PublishActionFeedback(true, Tr(L"职业洞察已更新为 ", L"Class insights updated to ") +
                std::to_wstring(current) + Tr(L" / 累计 ", L" / Total ") + std::to_wstring(total));
        } else {
            PublishActionFeedback(true, IsEnglish()
                ? (std::to_wstring(count) + (unlock ? L" classes discovered" : L" classes updated"))
                : (L"已" + std::wstring(unlock ? L"解锁 " : L"更新 ") + std::to_wstring(count) + L" 个职业"));
        }
        return count > 0;
    }

    void ExecuteGoldChange(const ActiveWorldContext& world, bool isSet, int32_t value) {
        PersonalComponents balances{};
        if (!PersonalPair(world, compIds.heroInventory, 0x18, balances)) {
            PublishActionFeedback(false, Tr(L"修改金钱失败：未找到 HeroInventoryComponent", L"Money edit failed: HeroInventoryComponent not found"));
            return;
        }
        int32_t curGold = 0;
        if (!proc.Read<int32_t>(balances[0].addr + kOffHeroInvGold, curGold) || curGold < 0 ||
            !ConfirmValue(balances, kOffHeroInvGold, curGold)) {
            PublishActionFeedback(false, Tr(L"修改金钱失败：无法读取当前金钱", L"Money edit failed: unable to read current gold"));
            return;
        }
        const int64_t target64 = isSet
            ? static_cast<int64_t>(value)
            : (static_cast<int64_t>(curGold) + static_cast<int64_t>(value));
        const int32_t target = static_cast<int32_t>(std::clamp<int64_t>(target64, 0, kMaxCurrency));
        const int32_t delta = target - curGold;
        if (delta == 0) {
            forceBagRefresh.store(true);
            PublishActionFeedback(
                true,
                IsEnglish()
                    ? (L"Money is already " + FormatCoinString(target, true))
                    : (L"当前金钱已是 " + FormatCoinString(target, false)));
            return;
        }

        SimBridgeMailbox req{};
        req.op = kSimOpGold;
        std::memcpy(&req.heroEntity, &world.hero, sizeof(EntityRef));
        req.goldDelta = delta;
        req.goldSource = kItemSourceLoot;
        req.suppressNotification = 0;

        SimBridgeMailbox resp{};
        const SimInvokeStatus simStatus = InvokeSimBridge(req, resp, 1500);
        bool usedNative = false;

        if (simStatus == SimInvokeStatus::Completed) {
            if (resp.resultCode == kSimResOk && resp.goldResult > 0) {
                usedNative = true;
            } else if (resp.resultCode == kSimResInvalidEnt) {
                PublishActionFeedback(
                    false,
                    Tr(L"修改金钱失败：角色实体已刷新或切图，请重试",
                       L"Money edit failed: hero entity changed; please retry"));
                return;
            } else {
                PublishActionFeedback(
                    false,
                    Tr(L"修改金钱失败：游戏未应用金钱变更（请确认角色处于可操作状态）",
                       L"Money edit failed: game rejected currency update (ensure hero is active)"));
                return;
            }
        } else if (simStatus == SimInvokeStatus::Cancelled) {
            PublishActionFeedback(false, CannotEdit());
            return;
        } else if (simStatus == SimInvokeStatus::TimedOut || simStatus == SimInvokeStatus::Busy) {
            // NEVER fall back to direct dual-frame writes after submitting a SimBridge op
            // (prevents double-applying gold if the game was paused and unpauses later).
            PublishActionFeedback(
                false,
                simStatus == SimInvokeStatus::Busy
                    ? Tr(L"修改金钱失败：上一条模拟指令仍在执行，请稍后重试",
                         L"Money edit failed: previous simulation op still in flight")
                    : Tr(L"修改金钱超时：游戏模拟帧未响应（已取消，请确认游戏未暂停）",
                         L"Money edit timed out: simulation tick did not respond (cancelled)"));
            return;
        } else {
            // Only a pre-submission failure permits fallback, and only on fresh local frames.
            ActiveWorldContext current{};
            if (!RefreshWritableWorld(current)) return;
            if (!PersonalPair(current, compIds.heroInventory, 0x18, balances) ||
                !ConfirmValue(balances, kOffHeroInvGold, curGold) ||
                !SetPersonalValue(balances, kOffHeroInvGold, target)) {
                forceBagRefresh = true;
                PublishActionFeedback(false, Tr(L"钱包已变化或未能完整写入，请核对最新余额",
                    L"Wallet changed or the write was incomplete. Check the current balance."));
                return;
            }
        }

        forceBagRefresh.store(true);
        if (usedNative) {
            ActiveWorldContext latest{};
            int32_t actual = 0;
            if (!RefreshWritableWorld(latest) || !PersonalPair(latest, compIds.heroInventory, 0x18, balances) ||
                !proc.Read(balances[0].addr + kOffHeroInvGold, actual) || actual != target) {
                PublishActionFeedback(false, Tr(L"钱包尚未确认目标金额，请核对余额，不会重复加钱",
                    L"Target balance unconfirmed. Check the wallet. No automatic retry."));
                return;
            }
        }
        const std::wstring coinStr = FormatCoinString(target, IsEnglish());
        PublishActionFeedback(
            true,
            IsEnglish()
                ? (L"Money set to " + coinStr + (usedNative ? L"" : L" (direct)"))
                : (L"已将金钱设为 " + coinStr + (usedNative ? L"" : L"（直写）")));
    }

    // Native transfer acknowledgements alone do not prove the local bag
    // received the item. Count the verified bag across all stacks, allowing
    // reallocation but never a different inventory or a mid-read trade.
    bool CountPersonalItem(const ActiveWorldContext& w, int64_t guid, ResolvedInventory& bag, int64_t& count) {
        ResolvedInventory pred{};
        if (!ResolveHeroInventory(proc, w.verEcs, compIds.inventory, bag) ||
            !ResolveHeroInventory(proc, w.predEcs, compIds.inventory, pred)) return false;
        count = 0;
        std::vector<uint8_t> data(size_t(bag.count) * itemLayout.stride);
        if (!data.empty() && !proc.ReadBytes(bag.itemsPtr, data.data(), data.size())) return false;
        for (size_t offset = 0; offset < data.size(); offset += itemLayout.stride) {
            const auto* slot = data.data() + offset;
            if (slot[kOffItemPendingDestroy] || ReadSlot<int64_t>(slot, kOffItemDataGuid) != guid) continue;
            const auto item = ItemIdentity::From(slot, itemLayout);
            if (!item.ref.Valid() || w.IsPeerHero(item.owner)) return false;
            count += ReadSlot<uint16_t>(slot, kOffItemCount);
        }
        return InventoryPairStillCurrent(w, bag, pred);
    }

    void ExecuteGiveItem(const ActiveWorldContext& world, const GiveItemRequest& req) {
        if (req.itemGuid == 0) {
            PublishActionFeedback(false, Tr(L"添加物品失败：无效物品 GUID", L"Give item failed: invalid item GUID"));
            return;
        }
        // Intercept heroGoldData (Copper / 铜币): InventoryAPI::CreateInto spawns unusable
        // dummy Copper slots instead of adding currency. Route cleanly to AddGold via kSimOpGold.
        if (req.itemGuid == kHeroGoldDataGuid) {
#ifdef NRFW_COOP_SYNC_PROTO
            if (world.access == WorldAccess::Coop && simTargets.coopSyncReady) {
                PublishActionFeedback(false, Tr(
                    L"双端同帧原型模式下已禁用本地铜币写入（防止联机不同步）",
                    L"Blocked local copper write in co-op sync proto mode"));
                return;
            }
#endif
            const int32_t addCopper = std::clamp(req.count, 1, kMaxCurrency);
            ExecuteGoldChange(world, false, addCopper);
            return;
        }
        if (!EnsureSimBridgeInstalled()) {
            PublishActionFeedback(
                false,
                Tr(L"添加物品失败：游戏模拟桥接未就绪（请确认已在世界内）",
                   L"Give item failed: simulation bridge not ready (ensure you are in-world)"));
            return;
        }

        const CatalogItem* cat = FindCatalogItemByGuid(req.itemGuid);
        const ItemCat effectiveCat = cat ? cat->cat : req.category;
        const bool stackable = IsItemStackable(cat, effectiveCat);
        const int32_t maxCnt = stackable ? 9999 : 50;
        const int32_t count = std::clamp(req.count, 1, maxCnt);

#ifdef NRFW_COOP_SYNC_PROTO
        if (world.access == WorldAccess::Coop && simTargets.coopSyncReady) {
            RefreshCoopSyncState(&world);
            if (lastCoopSyncState.selfTestState != 1) {
                PublishActionFeedback(false, Tr(
                    L"双端同帧协议自检未通过，已阻止本地添加物品（防止联机不同步）",
                    L"Co-op sync proto self-test not ready; blocked local GiveItem"));
                return;
            }
            SimBridgeMailbox resp{};
            const auto st = SendCoopSyncCommand(
                world, kCoopSyncOpGiveItem,
                static_cast<uint32_t>(world.playerRef),
                0, static_cast<uint64_t>(req.itemGuid),
                static_cast<uint32_t>(count), resp);
            if (st == SimInvokeStatus::Completed && resp.resultCode == 1) {
                PublishActionFeedback(true, Tr(
                    L"已通过 Photon 0x17 发送双端同帧添加物品请求",
                    L"Sent Photon 0x17 same-tick GiveItem request"));
            } else {
                PublishActionFeedback(false, Tr(
                    L"Photon 0x17 添加物品发送失败，错误码 ",
                    L"Photon 0x17 GiveItem send failed: ") + std::to_wstring(resp.resultCode));
            }
            return;
        }
#endif

        ResolvedInventory before{};
        int64_t previousCount = 0;
        if (world.access == WorldAccess::Coop &&
            !CountPersonalItem(world, req.itemGuid, before, previousCount)) {
            RejectStaleItem();
            return;
        }
        SimBridgeMailbox mb{};
        mb.op = kSimOpGiveItem;
        mb.count = count;
        std::memcpy(&mb.heroEntity, &world.hero, sizeof(EntityRef));
        mb.itemGuid = req.itemGuid;
        mb.itemSource = kItemSourceLoot;
        mb.fallback = world.access == WorldAccess::Coop ? kFallbackAllOrNothing : kFallbackDropBag;
        // SkipDistributedLoot (0x02) prevents unintended co-op loot duplication via DistributeLoot
        // while keeping kItemSourceLoot (3) so the local pickup toast still displays cleanly.
        mb.flags = kTransferFlagsSkipDistributedLoot;
        mb.suppressNotification = 0;

        std::memset(mb.createParams, 0, sizeof(mb.createParams));
        const bool canOverrideLevel  = IsEnchantableCategory(effectiveCat) || effectiveCat == ItemCat::Tool;
        const int32_t maxSafeRarity  = MaxSafeForcedRarity(cat, effectiveCat);
        const bool useLevel  = canOverrideLevel && req.overrideLevel;
        const bool useRarity = (maxSafeRarity >= 0) && req.overrideRarity;
        const bool autoGearUpgradeLevel = canOverrideLevel && !req.overrideLevel && IsEnchantableCategory(effectiveCat);
        if (useLevel || useRarity || autoGearUpgradeLevel) {
            // Nullable<CreateItemParameters>: +0x00 HasValue, +0x08 Count,
            // +0x0C UpgradeLevel.HasValue, +0x0D UpgradeLevel.Value, +0x0E Rarity, +0x10 Source
            // NOTE: Real drops (LootProvider::CreateLootItem) and crafting (VendorAPI::BuyItem)
            // always pass UpgradeLevel = GetUpgradeLevelForLevel(heroOrZoneLevel). Leaving it blank
            // caused CreateDescription to fall back to item.DropLevel (often 1 on weapons/offhands ->
            // 0 Potential points -> 100% locked at 1 gem slot).
            // Rarity is clamped to [0, maxSafeRarity] (never 3/Unique, never overridden on Unique
            // items, and clamped to <=1 on Rings/Quivers/Pipes whose Type 1/2 pools are empty).
            mb.createParams[0x00] = 1;
            std::memcpy(mb.createParams + 0x08, &count, sizeof(count));
            if (useLevel) {
                const uint8_t lv = static_cast<uint8_t>(std::clamp<int32_t>(req.level, kMinItemLevel, kMaxItemLevel));
                mb.createParams[0x0C] = 1;
                mb.createParams[0x0D] = lv;
            } else if (autoGearUpgradeLevel) {
                int32_t heroLvl = 1;
                const ComponentLoc lvlLoc = GetHeroComponentLoc(proc, world.verEcs, compIds.level, 0x18);
                if (lvlLoc.Valid()) {
                    proc.Read<int32_t>(lvlLoc.addr + kOffLevelValue, heroLvl);
                }
                const uint8_t heroUpgradeLv = EvalItemUpgradeLevelForHeroLevel(std::clamp(heroLvl, kMinLevel, kMaxLevel));
                const uint8_t dropUpgradeLv = EvalItemUpgradeLevelForHeroLevel(cat ? static_cast<int32_t>(cat->dropLevel) : 1);
                mb.createParams[0x0C] = 1;
                mb.createParams[0x0D] = std::max(heroUpgradeLv, dropUpgradeLv);
            }
            if (useRarity) {
                mb.createParams[0x0E] = static_cast<uint8_t>(std::clamp<int32_t>(req.rarity, 0, maxSafeRarity));
            }
            std::memcpy(mb.createParams + 0x10, &kItemSourceLoot, sizeof(kItemSourceLoot));
        }

        SimBridgeMailbox resp{};
        const SimInvokeStatus simStatus = InvokeSimBridge(mb, resp, 1500);
        if (simStatus == SimInvokeStatus::Cancelled) {
            PublishActionFeedback(false, CannotEdit());
            return;
        }
        if (simStatus != SimInvokeStatus::Completed) {
            PublishActionFeedback(
                false,
                simStatus == SimInvokeStatus::Busy
                    ? Tr(L"添加物品失败：上一条模拟指令仍在执行，请稍后重试",
                         L"Give item failed: previous simulation op still in flight")
                    : Tr(L"添加物品超时：游戏模拟帧未响应（已取消，请确认游戏未暂停在主菜单）",
                         L"Give item timed out: simulation tick did not respond (cancelled)"));
            return;
        }

        const std::wstring itemName = cat
            ? (IsEnglish() ? std::wstring(cat->nameEn) : std::wstring(cat->nameZh))
            : (L"GUID " + std::to_wstring(req.itemGuid));

        if (resp.resultCode == kSimResInvalidEnt) {
            PublishActionFeedback(
                false,
                Tr(L"添加失败：角色实体已刷新或切图，请重试",
                   L"Give item failed: hero entity changed; please retry"));
            return;
        }
        if (resp.resultCode == kSimResNotHeroItem) {
            PublishActionFeedback(
                false,
                IsEnglish()
                    ? (L"Failed to grant \"" + itemName + L"\": resolved asset is not a HeroItemData")
                    : (L"添加失败：目标资产不是有效的物品类型 [" + itemName + L"]"));
            return;
        }
        if (resp.resultCode == kSimResCancelled) {
            PublishActionFeedback(
                false,
                Tr(L"添加物品已取消（模拟帧超时）", L"Give item cancelled (simulation timed out)"));
            return;
        }
        if (resp.resultCode == kSimResAssetMiss) {
            PublishActionFeedback(
                false,
                IsEnglish()
                    ? (L"Failed to grant \"" + itemName + L"\": asset not loaded in game DB")
                    : (L"添加失败：游戏未加载资产 [" + itemName + L"]"));
            return;
        }
        if (resp.resultCode == kSimResGuidMismatch) {
            PublishActionFeedback(
                false,
                IsEnglish()
                    ? (L"Failed to grant \"" + itemName + L"\": resolved asset GUID mismatch")
                    : (L"添加失败：资产 GUID 校验不匹配 [" + itemName + L"]"));
            return;
        }
        if (resp.resultCode != kSimResOk) {
            PublishActionFeedback(
                false,
                IsEnglish()
                    ? (L"Failed to grant \"" + itemName + L"\" (code " + std::to_wstring(resp.resultCode) + L")")
                    : (L"添加失败：未知错误码 " + std::to_wstring(resp.resultCode)));
            return;
        }

        forceBagRefresh.store(true);
        const bool hasDropBag = (resp.lastBagIndex != 0 || resp.lastBagVersion != 0);

        if (resp.transferStatus == 3) {
            PublishActionFeedback(
                false,
                IsEnglish()
                    ? (L"Already own unique/key item \"" + itemName + L"\"")
                    : (L"已拥有唯一/关键物品 [" + itemName + L"]，无法重复获取"));
            return;
        }

        if (world.access == WorldAccess::Coop) {
            ActiveWorldContext latest{};
            ResolvedInventory after{};
            int64_t currentCount = 0;
            if (hasDropBag || resp.transferStatus != 2 || resp.transferMoved != count || !RefreshWritableWorld(latest) ||
                !CountPersonalItem(latest, req.itemGuid, after, currentCount) ||
                before.inventoryIndex != after.inventoryIndex || before.inventoryVersion != after.inventoryVersion ||
                currentCount - previousCount != count) {
                PublishActionFeedback(false, IsEnglish()
                    ? L"Personal transfer unconfirmed (reported " + std::to_wstring(resp.transferMoved) +
                      L"/" + std::to_wstring(count) + L"). Check the bag. No retry."
                    : L"本人背包未确认完整接收（返回 " + std::to_wstring(resp.transferMoved) +
                      L"/" + std::to_wstring(count) + L"），请核对背包，不会自动重发");
                return;
            }
        }
        if (resp.transferMoved >= count) {
            PublishActionFeedback(
                true,
                IsEnglish()
                    ? (L"Granted \"" + itemName + L"\" x" + std::to_wstring(resp.transferMoved) + L" into bag")
                    : (L"已添加 [" + itemName + L"] ×" + std::to_wstring(resp.transferMoved) + L" 到背包"));
            return;
        }

        if (resp.transferMoved > 0 && hasDropBag) {
            const int32_t dropped = count - resp.transferMoved;
            PublishActionFeedback(
                true,
                IsEnglish()
                    ? (L"Added \"" + itemName + L"\" x" + std::to_wstring(resp.transferMoved) +
                       L" to bag; overflow x" + std::to_wstring(dropped) + L" dropped at your feet!")
                    : (L"已放入背包 ×" + std::to_wstring(resp.transferMoved) +
                       L"，背包已满，超出 ×" + std::to_wstring(dropped) + L" 已掉落到脚下地面！"));
            return;
        }

        if (resp.transferMoved == 0 && hasDropBag) {
            PublishActionFeedback(
                true,
                IsEnglish()
                    ? (L"Bag full! Dropped \"" + itemName + L"\" x" + std::to_wstring(count) + L" on the ground at your feet")
                    : (L"背包已满！[" + itemName + L"] ×" + std::to_wstring(count) + L" 已直接掉落在脚下地面"));
            return;
        }

        if (resp.transferMoved > 0) {
            PublishActionFeedback(
                true,
                IsEnglish()
                    ? (L"Partially granted \"" + itemName + L"\" x" + std::to_wstring(resp.transferMoved) +
                       L" / " + std::to_wstring(count))
                    : (L"部分添加 [" + itemName + L"] ×" + std::to_wstring(resp.transferMoved) +
                       L" / " + std::to_wstring(count)));
            return;
        }

        PublishActionFeedback(
            false,
            IsEnglish()
                ? (L"Could not add \"" + itemName + L"\" (bag full and ground drop unavailable here)")
                : (L"无法添加 [" + itemName + L"]（背包已满且当前位置无法生成地面掉落袋）"));
    }

    void ExecuteTransformBagItem(const ActiveWorldContext& world, const TransformItemRequest& req) {
        if (!compIds.InventoryValid() || !req.itemRef.Valid() || req.targetGuid == 0) {
            PublishActionFeedback(false, Tr(L"替换物品失败：参数或背包组件无效", L"Transform failed: invalid parameters or inventory component"));
            return;
        }
        if (req.targetGuid == kHeroGoldDataGuid) {
            PublishActionFeedback(
                false,
                Tr(L"铜币属于货币，请直接使用上方「金钱栏」修改，不支持替换为背包物品",
                   L"Copper is currency — please use the Money Bar above instead of transforming a bag slot"));
            return;
        }
        EnsureItemTablesResolved(world);

        ResolvedInventory verInv{};
        ResolvedInventory predInv{};
        if (!ResolveHeroInventory(proc, world.verEcs, compIds.inventory, verInv)) {
            PublishActionFeedback(false, Tr(L"替换物品失败：无法解析角色背包", L"Transform failed: unable to resolve hero inventory"));
            return;
        }
        ResolveHeroInventory(proc, world.predEcs, compIds.inventory, predInv);

        std::vector<uint8_t> verSlot;
        const uintptr_t verItemAddr = FindInventoryItemAddrByRef(proc, itemLayout, verInv, req.itemRef, &verSlot);
        if (verItemAddr == 0 || verSlot.size() < itemLayout.stride) {
            PublishActionFeedback(false, Tr(L"替换物品失败：该背包槽位已失效，请刷新背包", L"Transform failed: bag slot expired, please refresh inventory"));
            return;
        }
        if (verSlot[kOffItemPendingDestroy] != 0) {
            PublishActionFeedback(false, Tr(L"替换物品失败：该槽位正在销毁中", L"Transform failed: slot is pending destruction"));
            return;
        }

        std::array<ItemRefHandle, kEquipSlotCount> eqSlots{};
        ReadEquipmentSlots(proc, world.verEcs, compIds.equipment, eqSlots);
        const bool isEquipped = (FindEquipSlotIndex(eqSlots, req.itemRef) >= 0);

        int64_t curGuid = 0;
        std::memcpy(&curGuid, verSlot.data() + kOffItemDataGuid, sizeof(curGuid));
        ItemCat curCat = req.currentCategory;
        if (const CatalogItem* curInfo = FindCatalogItemByGuid(curGuid)) {
            curCat = curInfo->cat;
        }
        ItemCat targetCat = req.targetCategory;
        const CatalogItem* targetInfo = FindCatalogItemByGuid(req.targetGuid);
        if (targetInfo) {
            targetCat = targetInfo->cat;
        }

        if (isEquipped && curCat != targetCat) {
            PublishActionFeedback(false, Tr(L"该物品已装备，请先在游戏内卸下后再替换为其他类型", L"Item is equipped: unequip in-game before cross-category transform"));
            return;
        }
        // #23 Tier 0 Hard Guard: Block in-place Transform of currently equipped weapons/shields
        // so EquipmentSystem rebuilds RuntimeArmamentView and avoids missing animations/HUD crashes.
        if (isEquipped && IsWeaponOrShieldCategory(curCat) && req.targetGuid != curGuid) {
            PublishActionFeedback(false, Tr(
                L"该武器/盾牌已装备，请先在游戏内卸下后再替换模板（防止攻击动作与界面异常 #23）",
                L"Weapon/shield is equipped: unequip in-game before replacing template to prevent broken animations/HUD (#23)"));
            return;
        }

        // P0-2: Guard BOTH Weapon AND Shield against missing ArmamentIdx
        int32_t armIdx = 0;
        if (IsWeaponOrShieldCategory(targetCat)) {
            if (auto it = itemTables.weaponGuidToArmamentIdx.find(req.targetGuid);
                it != itemTables.weaponGuidToArmamentIdx.end()) {
                armIdx = it->second;
            }
            if (armIdx <= 0) {
                PublishActionFeedback(false, Tr(L"该武器/盾牌未在运行时 ArmamentSystem 中注册，已中止替换以防异常", L"Weapon/shield not found in runtime ArmamentSystem; transform aborted"));
                return;
            }
        }

        uint8_t defaultLevel = verSlot[kOffItemLevel];
        if (defaultLevel < kMinItemLevel || defaultLevel > kMaxItemLevel) {
            int32_t heroLvl = 1;
            const ComponentLoc lvlLoc = GetHeroComponentLoc(proc, world.verEcs, compIds.level, 0x18);
            if (lvlLoc.Valid() && proc.Read<int32_t>(lvlLoc.addr + kOffLevelValue, heroLvl)) {
                defaultLevel = static_cast<uint8_t>(std::clamp(heroLvl, kMinItemLevel, kMaxItemLevel));
            } else {
                defaultLevel = 1;
            }
        }

        const ItemCapabilities targetCaps = QueryItemCapabilities(req.targetGuid, targetCat);
        const bool targetIsGear = targetCaps.isEnchantable || targetCaps.isSimEnchantable;
        const bool targetIsTool = (targetCat == ItemCat::Tool);
        const uint8_t newLevel = (req.level >= kMinItemLevel && req.level <= kMaxItemLevel)
                                     ? req.level
                                     : ((targetIsGear || targetIsTool) ? defaultLevel
                                                     : static_cast<uint8_t>(std::clamp<int32_t>(
                                                           targetInfo ? targetInfo->dropLevel : 1, 1, kMaxItemLevel)));
        uint8_t newRarity = 0;
        if (req.freeMode && req.rarity <= 3 && targetIsGear) {
            newRarity = req.rarity;
        } else if (targetInfo && targetInfo->isUnique) {
            newRarity = req.targetGuid == curGuid ? verSlot[kOffItemRarity] : targetInfo->uniqueRarity;
        } else if (req.rarity <= 3) {
            if (targetIsGear) {
                const int32_t maxR = std::max<int32_t>(0, targetCaps.maxSafeForcedRarity);
                newRarity = static_cast<uint8_t>(std::clamp<int32_t>(req.rarity, 0, maxR));
            } else {
                newRarity = 0;
            }
        } else if (targetIsGear) {
            const int32_t maxR = req.freeMode ? 3 : std::max<int32_t>(0, targetCaps.maxSafeForcedRarity);
            newRarity = static_cast<uint8_t>(std::clamp<int32_t>(verSlot[kOffItemRarity], 0, maxR));
        } else {
            newRarity = 0;
        }

        uint16_t curCount = 1;
        std::memcpy(&curCount, verSlot.data() + kOffItemCount, sizeof(curCount));
        uint16_t newCount = 1;
        if (!targetCaps.isStackable) {
            newCount = 1;
        } else if (req.count > 0) {
            newCount = std::clamp<uint16_t>(req.count, 1, 9999);
        } else {
            newCount = std::max<uint16_t>(1, curCount);
        }

        const uintptr_t predItemAddr =
            predInv.Valid() ? FindInventoryItemAddrByRef(proc, itemLayout, predInv, req.itemRef) : 0;
        const uintptr_t targets[2] = {verItemAddr, predItemAddr};
        const uint8_t prevHasStats = verSlot[kOffItemHasStats];
        const uint8_t prevHasDur = verSlot[itemLayout.hasDurability];
        const uint8_t prevHasEnch = verSlot[itemLayout.hasEnchantment];
        const uint8_t prevHasWep = verSlot[itemLayout.hasWeapon];
        const uint8_t prevRarity = verSlot[kOffItemRarity];
        const int32_t prevNonPurpleCount = CountNonPurpleAffixesInRawSlot(itemLayout, verSlot, itemTables);

        ItemMutation edit{itemLayout};
        edit.Write<int64_t>(kOffItemDataGuid, req.targetGuid);
        edit.Write<uint8_t>(kOffItemCreationLevel, newLevel);
        edit.Write<uint8_t>(kOffItemLevel, newLevel);
        edit.Write<uint8_t>(kOffItemRarity, newRarity);
        const uint32_t isNew = 1;
        edit.Write<uint32_t>(kOffItemIsNew, isNew);
        edit.Write<uint16_t>(kOffItemCount, newCount);

        if (IsWeaponOrShieldCategory(targetCat)) {
            const uint8_t one = 1;
            const uint8_t zero = 0;
            edit.Write<uint8_t>(kOffItemHasStats, one);
            // P0-3: Zero ItemStatsComponent when upgrading from non-stats slot
            if (prevHasStats == 0) {
                uint8_t statsZeros[kItems37072.statsSize]{};
                edit.WriteBytes(kOffItemStatsComp, statsZeros, itemLayout.statsSize);
            }
            edit.Write<uint8_t>(itemLayout.hasDurability, one);
            if (prevHasDur == 0) {
                const int32_t dur = 100;
                edit.Write<int32_t>(itemLayout.durability, dur);
                edit.Write<int32_t>(itemLayout.maxDurability, dur);
            }
            edit.Write<uint8_t>(itemLayout.hasEnchantment, one);
            if (prevHasEnch == 0 || req.resetAffixes) {
                uint8_t zeros[kItemEnchantmentCompSize]{};
                edit.WriteBytes(itemLayout.enchantmentComp, zeros, sizeof(zeros));
                if (targetCaps.usesPotential) {
                    const uint8_t baseGemSlot = 1;
                    edit.Write<uint8_t>(itemLayout.potentialGemSlots, baseGemSlot);
                }
            } else if (targetCaps.usesPotential) {
                uint8_t potSlots = std::min<uint8_t>(verSlot[itemLayout.potentialGemSlots], static_cast<uint8_t>(kMaxPotentialGemSlots));
                uint8_t links = std::min<uint8_t>(verSlot[itemLayout.potentialFusionLinks], static_cast<uint8_t>(kMaxFusionLinks));
                uint8_t gemCnt = std::min<uint8_t>(verSlot[itemLayout.gemCount], static_cast<uint8_t>(kMaxItemGems));
                if (req.freeMode) {
                    links = std::min<uint8_t>(links, static_cast<uint8_t>(potSlots / 2u));
                } else if (newRarity == 0) {
                    if (prevRarity != 0) {
                        uint8_t affZeros[kMaxItemAffixes * sizeof(RawEnchantment)]{};
                        edit.WriteBytes(itemLayout.enchantments, affZeros, sizeof(affZeros));
                        edit.Write<uint8_t>(itemLayout.enchantCount, zero);
                    }
                    potSlots = std::clamp<uint8_t>(potSlots, 1u, static_cast<uint8_t>(kMaxPotentialGemSlots));
                    if (!targetCaps.canAddFusionLinks) {
                        links = 0;
                    } else {
                        links = std::min<uint8_t>(links, static_cast<uint8_t>(potSlots / 2u));
                    }
                } else {
                    links = 0;
                    const uint8_t maxAllowed = static_cast<uint8_t>(
                        std::max<int32_t>(0, std::min<int32_t>(3, kMaxNonPurplePotentialAffixes - prevNonPurpleCount)));
                    potSlots = std::min<uint8_t>(potSlots, maxAllowed);
                }
                edit.Write<uint8_t>(itemLayout.potentialGemSlots, potSlots);
                edit.Write<uint8_t>(itemLayout.potentialFusionLinks, links);
                if (gemCnt > potSlots) {
                    for (uint8_t g = potSlots; g < gemCnt; ++g) {
                        RawGemEnchantment emptyGem{};
                        edit.Write<RawGemEnchantment>(
                            itemLayout.gemEnchantments + static_cast<size_t>(g) * sizeof(RawGemEnchantment),
                            emptyGem);
                    }
                    edit.Write<uint8_t>(itemLayout.gemCount, potSlots);
                }
            } else {
                // Clear stale PotentialData when transforming Potential gear into Unique or non-Potential offhand.
                const int32_t zeroPts = 0;
                edit.Write<int32_t>(itemLayout.potentialStoredPoints, zeroPts);
                edit.Write<uint8_t>(itemLayout.potentialFusionLinks, zero);
                edit.Write<uint8_t>(itemLayout.potentialGemSlots, zero);
            }
            edit.Write<uint8_t>(itemLayout.hasWeapon, one);
            // #23: Initialize 4 unlocked rune slots for 1H / 8 for 2H (Weapon::InitializeRuneSlots @ 0x0FF66B0)
            // and sanitize incompatible old runes when prevHasWep != 0 unless explicitly kept in Free Mode.
            const int targetUnlockedSlots = (targetInfo && targetInfo->isTwoHanded) ? 8 : 4;
            if (prevHasWep == 0) {
                uint8_t wepBuf[kItemWeaponCompSize]{};
                for (int r = 0; r < targetUnlockedSlots; ++r) {
                    wepBuf[static_cast<size_t>(r) * sizeof(RawRuneSlot) + 2] = 0x02;
                }
                edit.WriteBytes(itemLayout.weaponComp, wepBuf, sizeof(wepBuf));
            } else if (!req.freeMode || req.clearIncompatibleRunes) {
                std::array<RawRuneSlot, kMaxItemRunes> sanitized{};
                for (size_t r = 0; r < kMaxItemRunes; ++r) {
                    RawRuneSlot oldSlot{};
                    std::memcpy(&oldSlot, verSlot.data() + itemLayout.weaponComp + r * sizeof(RawRuneSlot), sizeof(oldSlot));
                    int64_t rGuid = 0;
                    if (oldSlot.runeSmallRefId != 0) {
                        if (auto rit = itemTables.heroRuneIdToGuid.find(oldSlot.runeSmallRefId); rit != itemTables.heroRuneIdToGuid.end()) {
                            rGuid = rit->second;
                        }
                    }
                    const bool compat = (rGuid != 0) && targetInfo &&
                        IsRuneCompatibleWithWeaponClass(rGuid, targetInfo->weaponClass);
                    if (compat) {
                        sanitized[r].runeSmallRefId = oldSlot.runeSmallRefId;
                        const uint8_t baseFlags = static_cast<uint8_t>(oldSlot.flags & ~0x01u);
                        sanitized[r].flags = static_cast<uint8_t>(r < static_cast<size_t>(targetUnlockedSlots) ? (baseFlags | 0x02u) : baseFlags);
                    } else {
                        sanitized[r].runeSmallRefId = 0;
                        sanitized[r].flags = (r < static_cast<size_t>(targetUnlockedSlots)) ? 0x02u : 0x00u;
                    }
                    edit.Write<RawRuneSlot>(itemLayout.weaponComp + r * sizeof(RawRuneSlot), sanitized[r]);
                }
            }
            edit.Write<int32_t>(itemLayout.weaponArmamentIdx, armIdx);
        } else if (IsArmorCategory(targetCat) || targetCat == ItemCat::Ring) {
            const uint8_t one = 1;
            const uint8_t zero = 0;
            const uint8_t wantDur = IsArmorCategory(targetCat) ? one : zero;
            edit.Write<uint8_t>(kOffItemHasStats, one);
            // P0-3: Zero ItemStatsComponent when upgrading from non-stats slot
            if (prevHasStats == 0) {
                uint8_t statsZeros[kItems37072.statsSize]{};
                edit.WriteBytes(kOffItemStatsComp, statsZeros, itemLayout.statsSize);
            }
            edit.Write<uint8_t>(itemLayout.hasDurability, wantDur);
            if (wantDur != 0 && prevHasDur == 0) {
                const int32_t dur = 100;
                edit.Write<int32_t>(itemLayout.durability, dur);
                edit.Write<int32_t>(itemLayout.maxDurability, dur);
            }
            edit.Write<uint8_t>(itemLayout.hasEnchantment, one);
            if (prevHasEnch == 0 || req.resetAffixes) {
                uint8_t zeros[kItemEnchantmentCompSize]{};
                edit.WriteBytes(itemLayout.enchantmentComp, zeros, sizeof(zeros));
                if (targetCaps.usesPotential) {
                    const uint8_t baseGemSlot = 1;
                    edit.Write<uint8_t>(itemLayout.potentialGemSlots, baseGemSlot);
                }
            } else if (targetCat == ItemCat::Ring && !req.freeMode) {
                // Vanilla Mode: clear stale socketed gems, extra gem slots, and PotentialData when transforming to Ring.
                uint8_t gemZeros[kItemGemEnchantmentsSize]{};
                const int32_t zeroPts = 0;
                edit.WriteBytes(itemLayout.gemEnchantments, gemZeros, sizeof(gemZeros));
                edit.Write<uint8_t>(itemLayout.gemCount, zero);
                edit.Write<uint8_t>(itemLayout.extraGemSlots, zero);
                edit.Write<int32_t>(itemLayout.potentialStoredPoints, zeroPts);
                edit.Write<uint8_t>(itemLayout.potentialFusionLinks, zero);
                edit.Write<uint8_t>(itemLayout.potentialGemSlots, zero);
            } else if (targetCaps.usesPotential) {
                uint8_t potSlots = std::min<uint8_t>(verSlot[itemLayout.potentialGemSlots], static_cast<uint8_t>(kMaxPotentialGemSlots));
                uint8_t links = std::min<uint8_t>(verSlot[itemLayout.potentialFusionLinks], static_cast<uint8_t>(kMaxFusionLinks));
                uint8_t gemCnt = std::min<uint8_t>(verSlot[itemLayout.gemCount], static_cast<uint8_t>(kMaxItemGems));
                if (req.freeMode) {
                    links = std::min<uint8_t>(links, static_cast<uint8_t>(potSlots / 2u));
                } else if (newRarity == 0) {
                    if (prevRarity != 0) {
                        uint8_t affZeros[kMaxItemAffixes * sizeof(RawEnchantment)]{};
                        edit.WriteBytes(itemLayout.enchantments, affZeros, sizeof(affZeros));
                        edit.Write<uint8_t>(itemLayout.enchantCount, zero);
                    }
                    potSlots = std::clamp<uint8_t>(potSlots, 1u, static_cast<uint8_t>(kMaxPotentialGemSlots));
                    links = std::min<uint8_t>(links, static_cast<uint8_t>(potSlots / 2u));
                } else {
                    links = 0;
                    const uint8_t maxAllowed = static_cast<uint8_t>(
                        std::max<int32_t>(0, std::min<int32_t>(3, kMaxNonPurplePotentialAffixes - prevNonPurpleCount)));
                    potSlots = std::min<uint8_t>(potSlots, maxAllowed);
                }
                edit.Write<uint8_t>(itemLayout.potentialGemSlots, potSlots);
                edit.Write<uint8_t>(itemLayout.potentialFusionLinks, links);
                if (gemCnt > potSlots) {
                    for (uint8_t g = potSlots; g < gemCnt; ++g) {
                        RawGemEnchantment emptyGem{};
                        edit.Write<RawGemEnchantment>(
                            itemLayout.gemEnchantments + static_cast<size_t>(g) * sizeof(RawGemEnchantment),
                            emptyGem);
                    }
                    edit.Write<uint8_t>(itemLayout.gemCount, potSlots);
                }
            } else {
                // Clear stale PotentialData when transforming Potential armor into Unique armor.
                const int32_t zeroPts = 0;
                edit.Write<int32_t>(itemLayout.potentialStoredPoints, zeroPts);
                edit.Write<uint8_t>(itemLayout.potentialFusionLinks, zero);
                edit.Write<uint8_t>(itemLayout.potentialGemSlots, zero);
            }
            edit.Write<uint8_t>(itemLayout.hasWeapon, zero);
        } else if (targetIsTool) {
            // ItemTypeExtensions::IsEquipmentPiece (Build 36823 @ 0x180A0E27C) returns true for ToolType != 0,
            // so CreateDescription initializes HasStats=1 and HasDurability=1 on Tools.
            const uint8_t one = 1;
            const uint8_t zero = 0;
            edit.Write<uint8_t>(kOffItemHasStats, one);
            if (prevHasStats == 0) {
                uint8_t statsZeros[kItems37072.statsSize]{};
                edit.WriteBytes(kOffItemStatsComp, statsZeros, itemLayout.statsSize);
            }
            edit.Write<uint8_t>(itemLayout.hasDurability, one);
            if (prevHasDur == 0) {
                const int32_t dur = 100;
                edit.Write<int32_t>(itemLayout.durability, dur);
                edit.Write<int32_t>(itemLayout.maxDurability, dur);
            }
            edit.Write<uint8_t>(itemLayout.hasEnchantment, zero);
            edit.Write<uint8_t>(itemLayout.hasWeapon, zero);
        } else {
            const uint8_t zero = 0;
            edit.Write<uint8_t>(kOffItemHasStats, zero);
            edit.Write<uint8_t>(itemLayout.hasDurability, zero);
            edit.Write<uint8_t>(itemLayout.hasEnchantment, zero);
            edit.Write<uint8_t>(itemLayout.hasWeapon, zero);
        }

        if (!ApplyItemMutation(world, verInv, predInv, targets, verSlot, req.expectedGuid, isEquipped, edit)) return;
        const std::wstring targetName =
            targetInfo ? std::wstring(IsEnglish() ? targetInfo->nameEn : targetInfo->nameZh)
                       : std::to_wstring(req.targetGuid);
        PublishActionFeedback(
            true,
            IsEnglish()
                ? (L"Transformed slot into \"" + targetName + L"\" (reopen bag to refresh icon)")
                : (L"已将槽位替换为「" + targetName + L"」（若背包已打开请重开以刷新图标）"));
    }

    void ExecuteEditBagItemStats(const ActiveWorldContext& world, const EditItemStatsRequest& req,
                                 const EditItemAffixesRequest* forge = nullptr) {
        if (!compIds.InventoryValid() || !req.itemRef.Valid()) {
            PublishActionFeedback(false, Tr(L"修改物品属性失败：无效槽位", L"Item edit failed: invalid slot"));
            return;
        }
        ResolvedInventory verInv{};
        ResolvedInventory predInv{};
        if (!ResolveHeroInventory(proc, world.verEcs, compIds.inventory, verInv)) {
            PublishActionFeedback(false, Tr(L"修改物品属性失败：无法解析角色背包", L"Item edit failed: unable to resolve hero inventory"));
            return;
        }
        ResolveHeroInventory(proc, world.predEcs, compIds.inventory, predInv);

        std::vector<uint8_t> verSlot;
        const uintptr_t verItemAddr = FindInventoryItemAddrByRef(proc, itemLayout, verInv, req.itemRef, &verSlot);
        if (verItemAddr == 0 || verSlot.size() < itemLayout.stride || verSlot[kOffItemPendingDestroy] != 0) {
            PublishActionFeedback(false, Tr(L"修改物品属性失败：槽位已失效", L"Item edit failed: slot expired"));
            return;
        }

        int64_t curGuid = 0;
        std::memcpy(&curGuid, verSlot.data() + kOffItemDataGuid, sizeof(curGuid));
        const CatalogItem* curInfo = FindCatalogItemByGuid(curGuid);
        const bool hasStats = (verSlot[kOffItemHasStats] != 0);
        const bool hasEnch = (verSlot[itemLayout.hasEnchantment] != 0);
        const bool hasDur = (verSlot[itemLayout.hasDurability] != 0);
        const uint8_t curRarity = verSlot[kOffItemRarity];
        const ItemCat curCat = curInfo ? curInfo->cat : ItemCat::Other;
        ItemCapabilities caps = QueryItemCapabilities(curGuid, curCat);
        if (!curInfo) {
            // Future-patch unknown GUID: infer safe capabilities from live ECS component presence.
            const bool isLiveUnique = (curRarity == 3u);
            caps.isEnchantable = hasEnch;
            caps.isSimEnchantable = hasEnch;
            caps.canHaveGems = hasEnch;
            caps.hasStatsAndDurability = hasStats || hasDur || hasEnch;
            caps.canHaveSockets = hasEnch;
            caps.usesPotential = hasEnch && !isLiveUnique;
            caps.canAddFusionLinks = caps.usesPotential;
            caps.maxSafeForcedRarity = (hasEnch && !isLiveUnique) ? 2 : -1;
        }
        const bool isUnique = curInfo ? curInfo->isUnique : (curRarity == 3u);
        const bool isRing = (curCat == ItemCat::Ring);
        const bool isNonStackable =
            !caps.isStackable ||
            hasStats ||
            hasEnch ||
            (verSlot[itemLayout.hasWeapon] != 0);

        const uint16_t clampedCnt = std::clamp<uint16_t>(req.count, 1, 9999);
        const bool hasOtherEdits =
            req.setLevel || req.setCreationLevel || req.setSeed || req.setRarity ||
            req.repairDurability || req.setDurability ||
            req.setExtraGemSlots || req.setPotentialGemSlots || req.setFusionLinks || req.setStoredPotential;
        const bool countOnlyReq = req.setCount && !hasOtherEdits;
        if (req.setCount && isNonStackable && clampedCnt != 1 && countOnlyReq) {
            PublishActionFeedback(false, Tr(L"该物品不可堆叠，数量固定为 1", L"This item is non-stackable (quantity fixed at 1)"));
            return;
        }
        const bool repairOnlyReq =
            (req.repairDurability || req.setDurability) && !req.setLevel && !req.setCreationLevel &&
            !req.setSeed && !req.setRarity && !req.setCount &&
            !req.setExtraGemSlots && !req.setPotentialGemSlots && !req.setFusionLinks && !req.setStoredPotential;
        if (repairOnlyReq && !hasDur) {
            PublishActionFeedback(false, Tr(L"该物品无耐久度属性", L"This item has no durability"));
            return;
        }
        const bool extraGemsOnlyReq =
            req.setExtraGemSlots && !req.setLevel && !req.setCreationLevel && !req.setSeed && !req.setRarity &&
            !req.setCount && !req.repairDurability && !req.setDurability &&
            !req.setPotentialGemSlots && !req.setFusionLinks && !req.setStoredPotential;
        const bool potOnlyReq =
            (req.setPotentialGemSlots || req.setFusionLinks || req.setStoredPotential) &&
            !req.setLevel && !req.setCreationLevel && !req.setSeed && !req.setRarity &&
            !req.setCount && !req.repairDurability && !req.setDurability && !req.setExtraGemSlots;

        const bool applyLevel = req.setLevel && (caps.hasStatsAndDurability || hasStats || hasEnch);
        const bool applyCreationLevel = req.setCreationLevel && (caps.hasStatsAndDurability || hasStats || hasEnch);
        const bool applySeed = req.setSeed;
        const bool applyRarity = req.freeMode
            ? (req.setRarity && (caps.isSimEnchantable || caps.isEnchantable || hasEnch))
            : (req.setRarity && caps.isEnchantable && !isUnique && caps.maxSafeForcedRarity >= 1);
        const bool applyCount = req.setCount && (!isNonStackable || clampedCnt == 1);
        const bool applyRepair = req.repairDurability && hasDur;
        const bool applyDurability = !applyRepair && req.setDurability && hasDur;

        const int32_t maxSafeRar = req.freeMode ? 3 : std::max<int32_t>(0, caps.maxSafeForcedRarity);
        uint8_t effRarity = curRarity;
        bool didClamp = false;
        if (applyRarity) {
            const int32_t reqRar = static_cast<int32_t>(req.rarity);
            const int32_t clampedRar = std::clamp<int32_t>(reqRar, 0, maxSafeRar);
            if (clampedRar != reqRar) didClamp = true;
            effRarity = static_cast<uint8_t>(clampedRar);
        }

        const bool initUniqueSockets = req.setExtraGemSlots && !hasEnch && CanSocketUnique(curInfo, effRarity);
        const bool initPotentialEnch = !hasEnch && req.freeMode && caps.usesPotential && caps.canHaveGems &&
            (req.setPotentialGemSlots || req.setFusionLinks || req.setStoredPotential);
        const bool hasEnchEffective = hasEnch || initUniqueSockets || initPotentialEnch;

        const bool applyExtraGems = req.setExtraGemSlots && hasEnchEffective && caps.canHaveGems && !caps.usesPotential && !isRing;
        if (extraGemsOnlyReq && !applyExtraGems) {
            PublishActionFeedback(
                false,
                caps.usesPotential
                    ? Tr(L"该装备使用潜能宝石孔，请使用潜能孔位控制", L"This item uses Potential gem sockets")
                    : Tr(L"该物品类型不支持额外宝石孔编辑", L"This item type does not support extra gem sockets"));
            return;
        }
        if (potOnlyReq && (!hasEnchEffective || !caps.usesPotential || (isRing && !req.freeMode))) {
            PublishActionFeedback(
                false,
                isRing
                    ? Tr(L"原版规则下戒指不开放潜能孔位（请切换深度自由模式）", L"Ring gem sockets require Free Mode")
                    : Tr(L"该物品不使用潜能系统（仅非独特且支持镶嵌的装备可用）", L"This item does not use the Potential system"));
            return;
        }

        const bool applyPotSlots = req.setPotentialGemSlots && hasEnchEffective && caps.usesPotential && (!isRing || req.freeMode);
        const bool applyLinks = req.setFusionLinks && hasEnchEffective && caps.usesPotential && (!isRing || req.freeMode);
        const bool applyStored = req.setStoredPotential && hasEnchEffective && caps.usesPotential;

        if (!req.freeMode && req.setRarity && isUnique && !applyLevel && !applyCreationLevel && !applySeed &&
            !applyCount && !applyRepair && !applyDurability && !applyExtraGems) {
            PublishActionFeedback(false, Tr(L"该装备的品质固定，不可更改（切换深度自由模式可解锁）", L"This item's rarity is fixed in Vanilla Mode (unlock in Free Mode)."));
            return;
        }
        if (!req.freeMode && req.setRarity && caps.isEnchantable && !isUnique && caps.maxSafeForcedRarity <= 0 &&
            !applyLevel && !applyCreationLevel && !applySeed && !applyCount && !applyRepair && !applyDurability &&
            !applyExtraGems && !applyPotSlots && !applyLinks && !applyStored) {
            PublishActionFeedback(false, Tr(L"该物品品质受原版规则锁定（切换深度自由模式可解锁）", L"Rarity is locked in Vanilla Mode (unlock in Free Mode)"));
            return;
        }
        if (!applyLevel && !applyCreationLevel && !applySeed && !applyRarity && !applyCount &&
            !applyRepair && !applyDurability && !applyExtraGems && !applyPotSlots && !applyLinks && !applyStored) {
            PublishActionFeedback(false, Tr(L"没有可应用于该物品的修改项", L"No requested edits apply to this item type"));
            return;
        }

        const uint8_t clampedLvl = static_cast<uint8_t>(std::clamp<int32_t>(req.level, kMinItemLevel, kMaxItemLevel));
        const uint8_t clampedCreationLvl = static_cast<uint8_t>(std::clamp<int32_t>(req.creationLevel, kMinItemLevel, kMaxItemLevel));
        if (req.setCount && isNonStackable && clampedCnt != 1) {
            didClamp = true;
        }
        if (!req.freeMode && req.setRarity && isUnique) {
            didClamp = true;
        }

        const uint8_t clampedExtraGems = static_cast<uint8_t>(std::clamp<int32_t>(req.extraGemSlots, 0, kMaxExtraGemSlots));
        const uint8_t curPotSlots = hasEnch ? verSlot[itemLayout.potentialGemSlots] : 0u;
        const uint8_t curLinks = hasEnch ? verSlot[itemLayout.potentialFusionLinks] : 0u;
        const uint8_t curGemCount = hasEnch
            ? std::min<uint8_t>(verSlot[itemLayout.gemCount], static_cast<uint8_t>(kMaxItemGems))
            : 0u;
        if (applyExtraGems && isUnique && hasEnch) {
            const int32_t uniqueCap = UniqueEffectiveGemSlots(isRing, effRarity, clampedExtraGems);
            if (curGemCount > static_cast<uint8_t>(uniqueCap)) {
                PublishActionFeedback(false, Tr(L"请先卸下多余宝石，再减少孔数", L"Remove excess gems before reducing sockets."));
                return;
            }
        }
        if (caps.usesPotential && hasEnch) {
            EnsureItemTablesResolved(world);
        }
        const int32_t nonPurpleCount = forge
            ? static_cast<int32_t>(std::count_if(forge->affixes.begin(), forge->affixes.end(),
                  [](const EditAffixSpec& spec) { return CountsTowardPotentialAffixCap(spec.guid); }))
            : (hasEnch ? CountNonPurpleAffixesInRawSlot(itemLayout, verSlot, itemTables) : 0);

        uint8_t newPotSlots = curPotSlots;
        uint8_t newLinks = curLinks;
        uint8_t newGemCount = curGemCount;
        bool writePotSlots = false;
        bool writeLinks = false;
        bool clearAffixesForWhite = false;
        bool writeStored = applyStored;
        const int32_t clampedStored = std::clamp<int32_t>(req.storedPotential, 0, kMaxStoredPotential);

        if (caps.usesPotential && hasEnchEffective) {
            const bool rarityChanged = (applyRarity && effRarity != curRarity);
            const bool revertingToWhite = (rarityChanged && effRarity == 0 && curRarity != 0);
            const bool promotingToEnchanted = (rarityChanged && effRarity != 0 && curRarity == 0);
            if (req.freeMode) {
                // Tier 2 Free Mode: allow 0..4 sockets and 0..2 fusion links on ANY CanUsePotential item/rarity;
                // never wipe affixes on White! Still enforce Tier 0 bounds (slots <= 4, links <= slots/2, gems <= slots).
                if (applyPotSlots) {
                    const int32_t wanted = static_cast<int32_t>(req.potentialGemSlots);
                    const int32_t clamped = std::clamp<int32_t>(wanted, 0, kMaxPotentialGemSlots);
                    if (clamped != wanted) didClamp = true;
                    newPotSlots = static_cast<uint8_t>(clamped);
                    writePotSlots = true;
                }
                if (newGemCount > newPotSlots) {
                    newGemCount = newPotSlots;
                    didClamp = true;
                }
                if (applyLinks) {
                    const int32_t maxLinksForSlots = std::min<int32_t>(kMaxFusionLinks, static_cast<int32_t>(newPotSlots) / 2);
                    const int32_t clamped = std::clamp<int32_t>(static_cast<int32_t>(req.fusionLinks), 0, maxLinksForSlots);
                    if (clamped != static_cast<int32_t>(req.fusionLinks)) didClamp = true;
                    newLinks = static_cast<uint8_t>(clamped);
                    writeLinks = true;
                } else if (static_cast<int32_t>(curLinks) * 2 > static_cast<int32_t>(newPotSlots)) {
                    newLinks = static_cast<uint8_t>(newPotSlots / 2u);
                    writeLinks = true;
                    didClamp = true;
                }
            } else if (!isRing) {
                // Tier 1 Vanilla Rules
                const int32_t effectiveNonPurple = revertingToWhite ? 0 : nonPurpleCount;
                if (revertingToWhite) {
                    clearAffixesForWhite = true;
                }
                const int32_t maxAllowedSlots = (effRarity == 0)
                    ? kMaxPotentialGemSlots
                    : std::max<int32_t>(0, std::min<int32_t>(3, kMaxNonPurplePotentialAffixes - effectiveNonPurple));
                const int32_t minAllowedSlots = (effRarity == 0) ? 1 : 0;

                if (applyPotSlots) {
                    const int32_t wanted = static_cast<int32_t>(req.potentialGemSlots);
                    const int32_t clamped = std::clamp<int32_t>(wanted, minAllowedSlots, maxAllowedSlots);
                    if (clamped != wanted) {
                        didClamp = true;
                    }
                    newPotSlots = static_cast<uint8_t>(clamped);
                    writePotSlots = true;
                } else if (promotingToEnchanted || revertingToWhite ||
                           (effRarity != 0 && curPotSlots > static_cast<uint8_t>(maxAllowedSlots))) {
                    const int32_t clamped = std::clamp<int32_t>(static_cast<int32_t>(curPotSlots), minAllowedSlots, maxAllowedSlots);
                    if (clamped != static_cast<int32_t>(curPotSlots)) {
                        didClamp = true;
                        newPotSlots = static_cast<uint8_t>(clamped);
                        writePotSlots = true;
                    }
                }

                if (newGemCount > newPotSlots) {
                    newGemCount = newPotSlots;
                    didClamp = true;
                }

                if (applyLinks) {
                    if (effRarity != 0 || !caps.canAddFusionLinks) {
                        if (req.fusionLinks != 0) {
                            if (potOnlyReq && !req.setPotentialGemSlots && !req.setStoredPotential) {
                                PublishActionFeedback(
                                    false,
                                    effRarity != 0
                                        ? Tr(L"融合链原版仅支持白色（普通）装备（深度自由模式可解锁）", L"Fusion links require Common (White) rarity in Vanilla Mode (unlock in Free Mode)")
                                        : Tr(L"副手装备原版不支持融合链（深度自由模式可解锁）", L"Offhand items cannot hold fusion links in Vanilla Mode (unlock in Free Mode)"));
                                return;
                            }
                            didClamp = true;
                        }
                        newLinks = 0;
                        writeLinks = true;
                    } else {
                        const int32_t maxLinksForSlots = std::min<int32_t>(kMaxFusionLinks, static_cast<int32_t>(newPotSlots) / 2);
                        const int32_t clamped = std::clamp<int32_t>(static_cast<int32_t>(req.fusionLinks), 0, maxLinksForSlots);
                        if (clamped != static_cast<int32_t>(req.fusionLinks)) {
                            didClamp = true;
                        }
                        newLinks = static_cast<uint8_t>(clamped);
                        writeLinks = true;
                    }
                } else if (effRarity != 0 || !caps.canAddFusionLinks) {
                    if (curLinks != 0) {
                        newLinks = 0;
                        writeLinks = true;
                        didClamp = true;
                    }
                } else if (static_cast<int32_t>(curLinks) * 2 > static_cast<int32_t>(newPotSlots)) {
                    newLinks = static_cast<uint8_t>(newPotSlots / 2u);
                    writeLinks = true;
                    didClamp = true;
                }
            }
        }

        int32_t maxDur = 100;
        std::memcpy(&maxDur, verSlot.data() + itemLayout.maxDurability, sizeof(maxDur));
        if (maxDur <= 0) {
            maxDur = 100;
        }
        const int32_t clampedDur = std::clamp<int32_t>(req.durability, 0, req.freeMode ? std::max<int32_t>(maxDur, 10000) : maxDur);

        std::array<ItemRefHandle, kEquipSlotCount> eqSlots{};
        ReadEquipmentSlots(proc, world.verEcs, compIds.equipment, eqSlots);
        const bool isEquipped = (FindEquipSlotIndex(eqSlots, req.itemRef) >= 0);

        const uintptr_t predItemAddr =
            predInv.Valid() ? FindInventoryItemAddrByRef(proc, itemLayout, predInv, req.itemRef) : 0;
        const uintptr_t targets[2] = {verItemAddr, predItemAddr};

        ItemMutation edit{itemLayout};
        if (applyLevel) {
            edit.Write<uint8_t>(kOffItemLevel, clampedLvl);
        }
        if (applyCreationLevel) {
            edit.Write<uint8_t>(kOffItemCreationLevel, clampedCreationLvl);
        }
        if (applySeed) {
            edit.Write<int32_t>(kOffItemSeed, req.seed);
        }
        if (applyRarity) {
            edit.Write<uint8_t>(kOffItemRarity, effRarity);
        }
        if (applyCount) {
            edit.Write<uint16_t>(kOffItemCount, clampedCnt);
        }
        if (applyRepair) {
            edit.Write<int32_t>(itemLayout.durability, maxDur);
        } else if (applyDurability) {
            edit.Write<int32_t>(itemLayout.durability, clampedDur);
            if (clampedDur > maxDur) {
                edit.Write<int32_t>(itemLayout.maxDurability, clampedDur);
            }
        }
        if (initUniqueSockets || initPotentialEnch) {
            StageEmptyEnchantment(edit);
        }
        if (clearAffixesForWhite) {
            const uint8_t zero = 0;
            uint8_t affZeros[kMaxItemAffixes * sizeof(RawEnchantment)]{};
            edit.WriteBytes(itemLayout.enchantments, affZeros, sizeof(affZeros));
            edit.Write<uint8_t>(itemLayout.enchantCount, zero);
        }
        if (applyExtraGems) {
            edit.Write<uint8_t>(itemLayout.extraGemSlots, clampedExtraGems);
        }
        if (writePotSlots) {
            edit.Write<uint8_t>(itemLayout.potentialGemSlots, newPotSlots);
        }
        if (newGemCount < curGemCount) {
            for (uint8_t g = newGemCount; g < curGemCount; ++g) {
                RawGemEnchantment emptyGem{};
                edit.Write<RawGemEnchantment>(
                    itemLayout.gemEnchantments + static_cast<size_t>(g) * sizeof(RawGemEnchantment),
                    emptyGem);
            }
            edit.Write<uint8_t>(itemLayout.gemCount, newGemCount);
        }
        if (writeLinks) {
            edit.Write<uint8_t>(itemLayout.potentialFusionLinks, newLinks);
        }
        if (writeStored) {
            edit.Write<int32_t>(itemLayout.potentialStoredPoints, clampedStored);
        }

        // A preset is one edit. Validate its affixes against the proposed
        // stats before committing any field, keeping the original for the
        // normal identity and consistency checks on both frames.
        std::wstring affixSummary;
        if (forge) {
            auto proposed = verSlot;
            MergeProposedSlot(proposed, edit);
            if (!StageItemAffixes(world, *forge, proposed, edit, affixSummary)) return;
        }
        if (!ApplyItemMutation(world, verInv, predInv, targets, verSlot, req.expectedGuid, isEquipped, edit)) return;
        std::wstring parts;
        auto addPart = [&](const std::wstring& s) {
            if (!parts.empty()) {
                parts += IsEnglish() ? L", " : L"、";
            }
            parts += s;
        };
        if (applyLevel) addPart(IsEnglish() ? (L"Lv." + std::to_wstring(clampedLvl)) : (L"等级 " + std::to_wstring(clampedLvl)));
        if (applyCreationLevel) addPart(IsEnglish() ? (L"InitLv." + std::to_wstring(clampedCreationLvl)) : (L"初始等级 " + std::to_wstring(clampedCreationLvl)));
        if (applySeed) addPart(IsEnglish() ? (L"Seed " + std::to_wstring(req.seed)) : (L"种子 " + std::to_wstring(req.seed)));
        if (applyRarity) addPart(IsEnglish() ? (L"Rarity " + std::to_wstring(effRarity)) : (L"稀有度 " + std::to_wstring(effRarity)));
        if (applyCount) addPart(IsEnglish() ? (L"Qty " + std::to_wstring(clampedCnt)) : (L"数量 " + std::to_wstring(clampedCnt)));
        if (applyRepair) addPart(Tr(L"耐久已修满", L"Repaired"));
        if (applyDurability) addPart(IsEnglish() ? (L"Dur " + std::to_wstring(clampedDur)) : (L"耐久 " + std::to_wstring(clampedDur)));
        if (applyExtraGems) addPart(IsEnglish() ? (L"Extra +" + std::to_wstring(clampedExtraGems) + L"S") : (L"额外孔 +" + std::to_wstring(clampedExtraGems)));
        if (writePotSlots) addPart(IsEnglish() ? (L"Sockets " + std::to_wstring(newPotSlots)) : (L"宝石孔 " + std::to_wstring(newPotSlots)));
        if (writeLinks) addPart(IsEnglish() ? (L"Links " + std::to_wstring(newLinks)) : (L"融合链 " + std::to_wstring(newLinks)));
        if (writeStored) addPart(IsEnglish() ? (L"Stored " + std::to_wstring(clampedStored)) : (L"潜能 " + std::to_wstring(clampedStored)));
        if (forge) addPart(affixSummary);
        else if (clearAffixesForWhite) addPart(Tr(L"已清空词条", L"affixes cleared"));
        if (didClamp) addPart(Tr(L"部分值已按规则夹紧", L"clamped to rule limits"));
        PublishActionFeedback(
            true,
            IsEnglish() ? (L"Updated: " + parts) : (L"已更新：" + parts));
    }

    void ExecuteSetBagItemAffixes(const ActiveWorldContext& world, const EditItemAffixesRequest& req) {
        if (!compIds.InventoryValid() || !req.itemRef.Valid()) {
            PublishActionFeedback(false, Tr(L"修改词条失败：无效槽位", L"Affix edit failed: invalid slot"));
            return;
        }
        ResolvedInventory verInv{};
        ResolvedInventory predInv{};
        if (!ResolveHeroInventory(proc, world.verEcs, compIds.inventory, verInv)) {
            PublishActionFeedback(false, Tr(L"修改词条失败：无法解析角色背包", L"Affix edit failed: unable to resolve hero inventory"));
            return;
        }
        ResolveHeroInventory(proc, world.predEcs, compIds.inventory, predInv);

        std::vector<uint8_t> verSlot;
        const uintptr_t verItemAddr = FindInventoryItemAddrByRef(proc, itemLayout, verInv, req.itemRef, &verSlot);
        if (verItemAddr == 0 || verSlot.size() < itemLayout.stride || verSlot[kOffItemPendingDestroy] != 0) {
            PublishActionFeedback(false, Tr(L"修改词条失败：槽位已失效", L"Affix edit failed: slot expired"));
            return;
        }

        ItemMutation edit{itemLayout};
        std::wstring summary;
        if (!StageItemAffixes(world, req, verSlot, edit, summary)) return;
        std::array<ItemRefHandle, kEquipSlotCount> eqSlots{};
        ReadEquipmentSlots(proc, world.verEcs, compIds.equipment, eqSlots);
        const bool isEquipped = (FindEquipSlotIndex(eqSlots, req.itemRef) >= 0);

        const uintptr_t predItemAddr =
            predInv.Valid() ? FindInventoryItemAddrByRef(proc, itemLayout, predInv, req.itemRef) : 0;
        const uintptr_t targets[2] = {verItemAddr, predItemAddr};

        if (!ApplyItemMutation(world, verInv, predInv, targets, verSlot, req.expectedGuid, isEquipped, edit)) return;
        PublishActionFeedback(true, std::move(summary));
    }

    static uint64_t PackItemRefKey(ItemRefHandle r) noexcept {
        return (static_cast<uint64_t>(static_cast<uint32_t>(r.index)) << 32) |
               static_cast<uint64_t>(static_cast<uint32_t>(r.version));
    }

    bool StageItemRunes(const ActiveWorldContext& world, const EditItemRunesRequest& req,
                        const std::vector<uint8_t>& proposed, ItemMutation& edit, std::wstring& summary) {
        if (proposed.size() < itemLayout.stride || proposed[itemLayout.hasWeapon] == 0) {
            PublishActionFeedback(false, Tr(L"修改符文失败：该物品无武器/盾牌符文槽", L"Rune edit failed: item has no weapon/shield rune slots"));
            return false;
        }
        EnsureItemTablesResolved(world);
        if (itemTables.heroRuneGuidToId.empty()) {
            PublishActionFeedback(false, Tr(L"修改符文失败：运行时符文索引表尚未就绪", L"Rune edit failed: runtime hero rune table not ready"));
            return false;
        }

        std::array<RawRuneSlot, kMaxItemRunes> slots{};
        std::array<int64_t, kMaxItemRunes> finalGuids{};
        for (size_t i = 0; i < kMaxItemRunes; ++i) {
            std::memcpy(&slots[i], proposed.data() + itemLayout.weaponComp + i * sizeof(RawRuneSlot), sizeof(RawRuneSlot));
            if (slots[i].runeSmallRefId != 0) {
                if (auto it = itemTables.heroRuneIdToGuid.find(slots[i].runeSmallRefId); it != itemTables.heroRuneIdToGuid.end()) {
                    finalGuids[i] = it->second;
                }
            }
        }

        uint8_t seenSlotMask = 0;
        for (const auto& spec : req.runes) {
            if (spec.slot >= kMaxItemRunes) {
                PublishActionFeedback(false, Tr(L"修改符文失败：符文槽位索引超出范围 (0..7)", L"Rune edit failed: slot index out of range (0..7)"));
                return false;
            }
            const uint8_t bit = static_cast<uint8_t>(1u << spec.slot);
            if ((seenSlotMask & bit) != 0) {
                PublishActionFeedback(false, Tr(L"修改符文失败：请求包含重复槽位", L"Rune edit failed: duplicate slot index in request"));
                return false;
            }
            seenSlotMask |= bit;

            const RawRuneSlot existing = slots[spec.slot];
            const bool isStatic = (existing.flags & 0x01u) != 0;
            if (spec.runeGuid == 0) {
                if (isStatic && !req.freeMode && existing.runeSmallRefId != 0) {
                    PublishActionFeedback(false, Tr(
                        L"原版规则下不可清空固有静态符文槽（切换深度自由模式可覆盖）",
                        L"Static rune slot is locked in Vanilla Mode (switch to Free Mode to overwrite)"));
                    return false;
                }
                slots[spec.slot].runeSmallRefId = 0;
                uint8_t f = existing.flags;
                if (isStatic) {
                    // #10.5 Free Mode static-slot clear: clear IsStaticSlot (0x01), set SlotOverwritten (0x04)
                    f = static_cast<uint8_t>((f & ~0x01u) | (spec.unlocked ? 0x02u : 0u) | 0x04u);
                } else {
                    f = spec.unlocked ? static_cast<uint8_t>(f | 0x02u) : static_cast<uint8_t>(f & ~0x02u);
                }
                slots[spec.slot].flags = f;
                finalGuids[spec.slot] = 0;
            } else {
                auto it = itemTables.heroRuneGuidToId.find(spec.runeGuid);
                if (it == itemTables.heroRuneGuidToId.end() || it->second == 0) {
                    PublishActionFeedback(false, Tr(L"所选符文未在游戏运行时符文表中找到，已中止写入", L"Selected rune not found in runtime table; write aborted"));
                    return false;
                }
                if (isStatic && !req.freeMode && existing.runeSmallRefId != it->second) {
                    PublishActionFeedback(false, Tr(
                        L"原版规则下不可覆盖固有静态符文槽（切换深度自由模式可覆盖）",
                        L"Static rune slot is locked in Vanilla Mode (switch to Free Mode to overwrite)"));
                    return false;
                }
                uint8_t f = existing.flags;
                if (isStatic && existing.runeSmallRefId != it->second) {
                    // #10.5 Free Mode static-slot overwrite: clear IsStaticSlot (0x01), set Unlocked (0x02) | SlotOverwritten (0x04)
                    f = static_cast<uint8_t>((f & ~0x01u) | 0x02u | 0x04u);
                } else {
                    // Inserting a rune always ensures Unlocked (0x02) bit is set.
                    f |= 0x02u;
                }
                slots[spec.slot].runeSmallRefId = it->second;
                slots[spec.slot].flags = f;
                finalGuids[spec.slot] = spec.runeGuid;
            }
        }

        // Tier 1 Vanilla: enforce no duplicate non-zero rune GUID across all 8 slots (WeaponComponent::TryFindRune).
        if (!req.freeMode) {
            for (size_t i = 0; i < kMaxItemRunes; ++i) {
                if (finalGuids[i] == 0) continue;
                for (size_t j = i + 1; j < kMaxItemRunes; ++j) {
                    if (finalGuids[j] == finalGuids[i]) {
                        PublishActionFeedback(false, Tr(L"原版规则下禁止在同一件装备的 8 个符文槽内镶嵌重复符文", L"Duplicate rune GUID rejected in Vanilla Mode"));
                        return false;
                    }
                }
            }
        }

        // #23 Tier 0 Hard Crash Guard (ALWAYS enforced): distinct passive-modifier (EquippedModifier) runes
        // across Utility(8) + active RH(8) + active LH(8) MUST be <= 16 (RefreshRuneModifiers fixed 16-slot Span -> int3).
        {
            std::array<int64_t, kMaxLoadoutUtilityRunes> utilRunes{};
            if (compIds.hero > 0) {
                const ComponentLoc heroLoc = GetHeroComponentLoc(
                    proc, world.verEcs, compIds.hero, static_cast<int32_t>(offHeroUtilityRuneSlotsDyn) + 32);
                uint8_t rawUtil[32]{};
                if (heroLoc.Valid() && proc.ReadBytes(heroLoc.addr + offHeroUtilityRuneSlotsDyn, rawUtil, sizeof(rawUtil))) {
                    for (size_t i = 0; i < kMaxLoadoutUtilityRunes; ++i) {
                        uint16_t sid = 0;
                        std::memcpy(&sid, rawUtil + i * 4u, sizeof(sid));
                        if (sid != 0) {
                            if (auto uit = itemTables.heroRuneIdToGuid.find(sid); uit != itemTables.heroRuneIdToGuid.end()) {
                                utilRunes[i] = uit->second;
                            }
                        }
                    }
                }
            }
            std::array<int64_t, kMaxItemRunes> rhRunes{};
            std::array<int64_t, kMaxItemRunes> lhRunes{};
            int32_t rhIdx = 0, lhIdx = -1;
            if (compIds.equipment > 0) {
                const ComponentLoc eqLoc = GetHeroComponentLoc(
                    proc, world.verEcs, compIds.equipment,
                    static_cast<int32_t>(std::max(offEquipRightHandDyn, offEquipLeftHandDyn)) + 4);
                if (eqLoc.Valid()) {
                    proc.Read<int32_t>(eqLoc.addr + offEquipRightHandDyn, rhIdx);
                    proc.Read<int32_t>(eqLoc.addr + offEquipLeftHandDyn, lhIdx);
                }
            }
            rhIdx = std::clamp(rhIdx, 0, 2);
            const int32_t activeRhSlot = 9 + rhIdx;
            const int32_t activeLhSlot = 5 + ((lhIdx >= 0 && lhIdx <= 2) ? lhIdx : rhIdx);
            bool substituted = false;
            for (const auto& bagItem : cachedBagItems) {
                if (!bagItem.equipped || !bagItem.hasWeapon) continue;
                if (bagItem.equipSlotIndex == activeRhSlot) {
                    if (bagItem.itemRef == req.itemRef) { rhRunes = finalGuids; substituted = true; }
                    else { for (size_t k = 0; k < kMaxItemRunes; ++k) rhRunes[k] = bagItem.runes[k].runeGuid; }
                } else if (bagItem.equipSlotIndex == activeLhSlot) {
                    if (bagItem.itemRef == req.itemRef) { lhRunes = finalGuids; substituted = true; }
                    else { for (size_t k = 0; k < kMaxItemRunes; ++k) lhRunes[k] = bagItem.runes[k].runeGuid; }
                }
            }
            if (!substituted) {
                // Even if unequipped right now, make sure this item alone + utility doesn't breach 16.
                rhRunes = finalGuids;
            }
            const int32_t totalPassive = CountDistinctPassiveModRunes(utilRunes, rhRunes, lhRunes);
            if (totalPassive > kHeroPassiveRuneCapacity) {
                PublishActionFeedback(false, Tr(
                    L"被动修饰符文总数超过游戏引擎 16 枚硬上限（超出将触发崩溃 #23），已中止写入",
                    L"Distinct passive-modifier runes exceed engine hard cap of 16 (prevents crash #23); write aborted"));
                return false;
            }
        }

        int32_t activeCount = 0;
        for (size_t i = 0; i < kMaxItemRunes; ++i) {
            if (slots[i].runeSmallRefId != 0) ++activeCount;
            edit.Write<RawRuneSlot>(itemLayout.weaponComp + i * sizeof(RawRuneSlot), slots[i]);
        }
        summary = IsEnglish()
            ? (L"Runes updated (" + std::to_wstring(activeCount) + L" socketed)")
            : (L"符文已更新（当前镶嵌 " + std::to_wstring(activeCount) + L" 枚）");
        return true;
    }

    bool StageItemGems(const ActiveWorldContext& world, const EditItemGemsRequest& req,
                       const std::vector<uint8_t>& proposed, ItemMutation& edit, std::wstring& summary) {
        if (proposed.size() < itemLayout.stride || proposed[itemLayout.hasEnchantment] == 0) {
            PublishActionFeedback(false, Tr(L"修改宝石失败：该物品无附魔/镶嵌组件", L"Gem edit failed: item has no enchantment component"));
            return false;
        }
        EnsureItemTablesResolved(world);
        if (!itemTables.ready || itemTables.gemGuidToId.empty()) {
            PublishActionFeedback(false, Tr(L"修改宝石失败：运行时宝石/附魔索引表尚未就绪", L"Gem edit failed: runtime gem/enchantment table not ready"));
            return false;
        }

        int64_t curGuid = 0;
        std::memcpy(&curGuid, proposed.data() + kOffItemDataGuid, sizeof(curGuid));
        const CatalogItem* curInfo = FindCatalogItemByGuid(curGuid);
        ItemCapabilities caps = QueryItemCapabilities(curGuid, curInfo ? curInfo->cat : ItemCat::Other);
        if (!curInfo) {
            const uint8_t curRarity = proposed[kOffItemRarity];
            caps.canHaveGems = true;
            caps.canHaveSockets = true;
            caps.usesPotential = (curRarity != 3u);
        }

        if (!caps.canHaveGems && !req.gems.empty()) {
            PublishActionFeedback(false, Tr(L"该物品类型引擎不支持宝石镶嵌（写入不会生效）", L"This item type cannot hold gems in simulation"));
            return false;
        }
        const bool unique = curInfo ? curInfo->isUnique : (proposed[kOffItemRarity] == 3u);
        const bool isRing = curInfo && curInfo->cat == ItemCat::Ring;
        if (isRing && !unique && !req.freeMode && !req.gems.empty()) {
            PublishActionFeedback(false, Tr(L"原版规则下戒指不可镶嵌宝石（请切换深度自由模式）", L"Rings cannot hold gems in Vanilla Mode (unlock in Free Mode)"));
            return false;
        }
        const size_t maxAllowed = caps.usesPotential
            ? std::min<size_t>(proposed[itemLayout.potentialGemSlots], kMaxItemGems)
            : unique
                ? static_cast<size_t>(UniqueEffectiveGemSlots(isRing, proposed[kOffItemRarity], proposed[itemLayout.extraGemSlots]))
                : 0u;
        if (req.gems.size() > maxAllowed) {
            PublishActionFeedback(
                false,
                IsEnglish()
                    ? (L"Gem count exceeds available sockets (" + std::to_wstring(maxAllowed) + L")")
                    : (L"宝石数量超过当前可用孔数（最多 " + std::to_wstring(maxAllowed) + L" 孔）"));
            return false;
        }

        std::array<RawGemEnchantment, kMaxItemGems> rawGems{};
        std::array<int64_t, kMaxItemGems> usedGemGuids{};
        uint8_t newCount = 0;
        for (const auto& spec : req.gems) {
            if (spec.gemGuid == 0 && spec.enchGuid == 0) continue;
            if (newCount >= kMaxItemGems) break;
            if (spec.gemGuid == 0 || spec.enchGuid == 0) {
                PublishActionFeedback(false, Tr(L"宝石修改失败：gemGuid 与 enchGuid 均须有效", L"Gem edit failed: both gemGuid and enchGuid must be non-zero"));
                return false;
            }
            if (!req.freeMode) {
                for (uint8_t p = 0; p < newCount; ++p) {
                    if (usedGemGuids[p] == spec.gemGuid) {
                        PublishActionFeedback(false, Tr(L"原版规则下禁止在同一件装备中重复镶嵌相同宝石", L"Duplicate gem GUID rejected in Vanilla Mode"));
                        return false;
                    }
                }
            }
            auto gIt = itemTables.gemGuidToId.find(spec.gemGuid);
            auto eIt = itemTables.enchGuidToId.find(spec.enchGuid);
            if (gIt == itemTables.gemGuidToId.end() || gIt->second == 0 ||
                eIt == itemTables.enchGuidToId.end() || eIt->second == 0) {
                PublishActionFeedback(false, Tr(L"所选宝石或词条未在游戏运行时索引表中找到，已中止写入", L"Selected gem or enchantment not found in runtime table; write aborted"));
                return false;
            }
            usedGemGuids[newCount] = spec.gemGuid;
            rawGems[newCount].gemSmallRefId = gIt->second;
            rawGems[newCount].ench.smallRefId = eIt->second;
            // #29 Save Persistence Guard: GemEnchantment::TryFromPersistent unconditionally resets
            // Enchantment.Level to gemData.get_EnchantmentLevel() = (DropLevel + 1) / 4 (Chipped=0, Mottled=5, Clear=10)
            // on every unmodded save reload. Always write the gem's native level so UI matches post-reload reality
            // (ExaltStacks 0..3 and custom enchGuid persist verbatim).
            const CatalogItem* gemCat = FindCatalogItemByGuid(spec.gemGuid);
            const int16_t nativeGemLevel = gemCat
                ? static_cast<int16_t>(std::clamp<int32_t>((static_cast<int32_t>(gemCat->dropLevel) + 1) / 4, kMinGemTier, kMaxAffixTier))
                : static_cast<int16_t>(std::clamp<int32_t>(spec.level, kMinGemTier, kMaxAffixTier));
            rawGems[newCount].ench.level = nativeGemLevel;
            rawGems[newCount].ench.exaltStacks = static_cast<int16_t>(std::clamp<int32_t>(spec.exaltStacks, 0, kMaxAffixExalt));
            ++newCount;
        }

        edit.WriteBytes(itemLayout.gemEnchantments, rawGems.data(), sizeof(rawGems));
        edit.Write<uint8_t>(itemLayout.gemCount, newCount);
        summary = IsEnglish()
            ? (L"Gems updated (" + std::to_wstring(newCount) + L" socketed)")
            : (L"宝石已更新（当前镶嵌 " + std::to_wstring(newCount) + L" 颗）");
        return true;
    }

    void ExecuteSetBagItemRunes(const ActiveWorldContext& world, const EditItemRunesRequest& req) {
        if (!compIds.InventoryValid() || !req.itemRef.Valid()) {
            PublishActionFeedback(false, Tr(L"修改符文失败：无效槽位", L"Rune edit failed: invalid slot"));
            return;
        }
        ResolvedInventory verInv{}, predInv{};
        if (!ResolveHeroInventory(proc, world.verEcs, compIds.inventory, verInv)) {
            PublishActionFeedback(false, Tr(L"修改符文失败：无法解析角色背包", L"Rune edit failed: unable to resolve hero inventory"));
            return;
        }
        ResolveHeroInventory(proc, world.predEcs, compIds.inventory, predInv);
        std::vector<uint8_t> verSlot;
        const uintptr_t verItemAddr = FindInventoryItemAddrByRef(proc, itemLayout, verInv, req.itemRef, &verSlot);
        if (verItemAddr == 0 || verSlot.size() < itemLayout.stride || verSlot[kOffItemPendingDestroy] != 0) {
            PublishActionFeedback(false, Tr(L"修改符文失败：槽位已失效", L"Rune edit failed: slot expired"));
            return;
        }
        ItemMutation edit{itemLayout};
        std::wstring summary;
        if (!StageItemRunes(world, req, verSlot, edit, summary)) return;
        std::array<ItemRefHandle, kEquipSlotCount> eqSlots{};
        ReadEquipmentSlots(proc, world.verEcs, compIds.equipment, eqSlots);
        const bool isEquipped = (FindEquipSlotIndex(eqSlots, req.itemRef) >= 0);
        const uintptr_t predItemAddr = predInv.Valid() ? FindInventoryItemAddrByRef(proc, itemLayout, predInv, req.itemRef) : 0;
        const uintptr_t targets[2] = {verItemAddr, predItemAddr};
        if (!ApplyItemMutation(world, verInv, predInv, targets, verSlot, req.expectedGuid, isEquipped, edit)) return;
        PublishActionFeedback(true, std::move(summary));
    }

    void ExecuteSetBagItemGems(const ActiveWorldContext& world, const EditItemGemsRequest& req) {
        if (!compIds.InventoryValid() || !req.itemRef.Valid()) {
            PublishActionFeedback(false, Tr(L"修改宝石失败：无效槽位", L"Gem edit failed: invalid slot"));
            return;
        }
        ResolvedInventory verInv{}, predInv{};
        if (!ResolveHeroInventory(proc, world.verEcs, compIds.inventory, verInv)) {
            PublishActionFeedback(false, Tr(L"修改宝石失败：无法解析角色背包", L"Gem edit failed: unable to resolve hero inventory"));
            return;
        }
        ResolveHeroInventory(proc, world.predEcs, compIds.inventory, predInv);
        std::vector<uint8_t> verSlot;
        const uintptr_t verItemAddr = FindInventoryItemAddrByRef(proc, itemLayout, verInv, req.itemRef, &verSlot);
        if (verItemAddr == 0 || verSlot.size() < itemLayout.stride || verSlot[kOffItemPendingDestroy] != 0) {
            PublishActionFeedback(false, Tr(L"修改宝石失败：槽位已失效", L"Gem edit failed: slot expired"));
            return;
        }
        ItemMutation edit{itemLayout};
        std::wstring summary;
        if (!StageItemGems(world, req, verSlot, edit, summary)) return;
        std::array<ItemRefHandle, kEquipSlotCount> eqSlots{};
        ReadEquipmentSlots(proc, world.verEcs, compIds.equipment, eqSlots);
        const bool isEquipped = (FindEquipSlotIndex(eqSlots, req.itemRef) >= 0);
        const uintptr_t predItemAddr = predInv.Valid() ? FindInventoryItemAddrByRef(proc, itemLayout, predInv, req.itemRef) : 0;
        const uintptr_t targets[2] = {verItemAddr, predItemAddr};
        if (!ApplyItemMutation(world, verInv, predInv, targets, verSlot, req.expectedGuid, isEquipped, edit)) return;
        PublishActionFeedback(true, std::move(summary));
    }

    static void MergeProposedSlot(std::vector<uint8_t>& proposed, const ItemMutation& edit) {
        for (size_t i = 0; i < edit.touched.size() && i < proposed.size(); ++i) {
            if (edit.touched[i]) proposed[i] = edit.bytes[i];
        }
    }

    bool ApplyCustomizeGearToRef(const ActiveWorldContext& world, ItemRefHandle targetRef,
                                 int64_t expectedGuid, const CustomizeGearRequest& req, bool allowTransform) {
        if (!compIds.InventoryValid() || !targetRef.Valid()) {
            PublishActionFeedback(false, Tr(L"定制失败：无效背包槽位", L"Customize gear failed: invalid bag slot"));
            return false;
        }
        ResolvedInventory verInv{}, predInv{};
        if (!ResolveHeroInventory(proc, world.verEcs, compIds.inventory, verInv)) {
            PublishActionFeedback(false, Tr(L"定制失败：无法解析角色背包", L"Customize gear failed: unable to resolve hero inventory"));
            return false;
        }
        ResolveHeroInventory(proc, world.predEcs, compIds.inventory, predInv);
        std::vector<uint8_t> verSlot;
        const uintptr_t verItemAddr = FindInventoryItemAddrByRef(proc, itemLayout, verInv, targetRef, &verSlot);
        if (verItemAddr == 0 || verSlot.size() < itemLayout.stride || verSlot[kOffItemPendingDestroy] != 0) {
            PublishActionFeedback(false, Tr(L"定制失败：槽位已失效", L"Customize gear failed: slot expired"));
            return false;
        }

        std::array<ItemRefHandle, kEquipSlotCount> eqSlots{};
        ReadEquipmentSlots(proc, world.verEcs, compIds.equipment, eqSlots);
        const bool isEquipped = (FindEquipSlotIndex(eqSlots, targetRef) >= 0);

        int64_t curGuid = 0;
        std::memcpy(&curGuid, verSlot.data() + kOffItemDataGuid, sizeof(curGuid));
        const CatalogItem* curInfo = FindCatalogItemByGuid(curGuid);
        ItemCat curCat = curInfo ? curInfo->cat : ItemCat::Other;
        int64_t finalGuid = curGuid;
        ItemCat finalCat = curCat;
        const CatalogItem* finalInfo = curInfo;

        EnsureItemTablesResolved(world);
        ItemMutation edit{itemLayout};
        std::vector<uint8_t> proposed = verSlot;

        const bool transforming = allowTransform && req.targetGuid != 0 && req.targetGuid != curGuid;
        if (transforming) {
            if (req.targetGuid == kHeroGoldDataGuid) {
                PublishActionFeedback(false, Tr(L"铜币不支持作为转换目标", L"Copper cannot be a transform target"));
                return false;
            }
            const CatalogItem* targetInfo = FindCatalogItemByGuid(req.targetGuid);
            const ItemCat targetCat = targetInfo ? targetInfo->cat : ItemCat::Other;
            if (isEquipped && curCat != targetCat) {
                PublishActionFeedback(false, Tr(L"该物品已装备，请先在游戏内卸下后再跨类型转换", L"Item is equipped: unequip before cross-category transform"));
                return false;
            }
            // #23 Tier 0 Hard Guard: Block in-place Transform of currently equipped weapons/shields.
            if (isEquipped && IsWeaponOrShieldCategory(curCat) && req.targetGuid != curGuid) {
                PublishActionFeedback(false, Tr(
                    L"该武器/盾牌已装备，请先在游戏内卸下后再替换模板（防止攻击动作与界面异常 #23）",
                    L"Weapon/shield is equipped: unequip in-game before replacing template to prevent broken animations/HUD (#23)"));
                return false;
            }
            int32_t armIdx = 0;
            if (IsWeaponOrShieldCategory(targetCat)) {
                if (auto it = itemTables.weaponGuidToArmamentIdx.find(req.targetGuid);
                    it != itemTables.weaponGuidToArmamentIdx.end()) {
                    armIdx = it->second;
                }
                if (armIdx <= 0) {
                    PublishActionFeedback(false, Tr(L"目标武器/盾牌未在 ArmamentSystem 中注册，已中止", L"Target weapon/shield missing from ArmamentSystem"));
                    return false;
                }
            }
            const uint8_t prevHasStats = verSlot[kOffItemHasStats];
            const uint8_t prevHasDur = verSlot[itemLayout.hasDurability];
            const uint8_t prevHasEnch = verSlot[itemLayout.hasEnchantment];
            const uint8_t prevHasWep = verSlot[itemLayout.hasWeapon];
            edit.Write<int64_t>(kOffItemDataGuid, req.targetGuid);
            const uint32_t isNew = 1;
            edit.Write<uint32_t>(kOffItemIsNew, isNew);
            edit.Write<uint16_t>(kOffItemCount, static_cast<uint16_t>(1));
            const uint8_t one = 1, zero = 0;
            if (IsWeaponOrShieldCategory(targetCat)) {
                edit.Write<uint8_t>(kOffItemHasStats, one);
                if (prevHasStats == 0) {
                    uint8_t z[kItems37072.statsSize]{};
                    edit.WriteBytes(kOffItemStatsComp, z, itemLayout.statsSize);
                }
                edit.Write<uint8_t>(itemLayout.hasDurability, one);
                if (prevHasDur == 0) {
                    const int32_t dur = 100;
                    edit.Write<int32_t>(itemLayout.durability, dur);
                    edit.Write<int32_t>(itemLayout.maxDurability, dur);
                }
                edit.Write<uint8_t>(itemLayout.hasEnchantment, one);
                if (prevHasEnch == 0) {
                    uint8_t z[kItemEnchantmentCompSize]{};
                    edit.WriteBytes(itemLayout.enchantmentComp, z, sizeof(z));
                }
                edit.Write<uint8_t>(itemLayout.hasWeapon, one);
                const int targetUnlockedSlots = (targetInfo && targetInfo->isTwoHanded) ? 8 : 4;
                if (prevHasWep == 0) {
                    uint8_t wepBuf[kItemWeaponCompSize]{};
                    for (int r = 0; r < targetUnlockedSlots; ++r) {
                        wepBuf[static_cast<size_t>(r) * sizeof(RawRuneSlot) + 2] = 0x02;
                    }
                    edit.WriteBytes(itemLayout.weaponComp, wepBuf, sizeof(wepBuf));
                } else if (!req.freeMode || req.clearIncompatibleRunes) {
                    // #23: Sanitize incompatible runes when prevHasWep == 1 on weapon transform
                    for (size_t r = 0; r < kMaxItemRunes; ++r) {
                        RawRuneSlot oldSlot{};
                        std::memcpy(&oldSlot, verSlot.data() + itemLayout.weaponComp + r * sizeof(RawRuneSlot), sizeof(oldSlot));
                        int64_t rGuid = 0;
                        if (oldSlot.runeSmallRefId != 0) {
                            if (auto rit = itemTables.heroRuneIdToGuid.find(oldSlot.runeSmallRefId); rit != itemTables.heroRuneIdToGuid.end()) {
                                rGuid = rit->second;
                            }
                        }
                        const bool compat = (rGuid != 0) && targetInfo &&
                            IsRuneCompatibleWithWeaponClass(rGuid, targetInfo->weaponClass);
                        RawRuneSlot nextSlot{};
                        if (compat) {
                            nextSlot.runeSmallRefId = oldSlot.runeSmallRefId;
                            const uint8_t baseFlags = static_cast<uint8_t>(oldSlot.flags & ~0x01u);
                            nextSlot.flags = static_cast<uint8_t>(r < static_cast<size_t>(targetUnlockedSlots) ? (baseFlags | 0x02u) : baseFlags);
                        } else {
                            nextSlot.runeSmallRefId = 0;
                            nextSlot.flags = (r < static_cast<size_t>(targetUnlockedSlots)) ? 0x02u : 0x00u;
                        }
                        edit.Write<RawRuneSlot>(itemLayout.weaponComp + r * sizeof(RawRuneSlot), nextSlot);
                    }
                }
                edit.Write<int32_t>(itemLayout.weaponArmamentIdx, armIdx);
            } else if (IsArmorCategory(targetCat) || targetCat == ItemCat::Ring) {
                const uint8_t wantDur = IsArmorCategory(targetCat) ? one : zero;
                edit.Write<uint8_t>(kOffItemHasStats, one);
                if (prevHasStats == 0) {
                    uint8_t z[kItems37072.statsSize]{};
                    edit.WriteBytes(kOffItemStatsComp, z, itemLayout.statsSize);
                }
                edit.Write<uint8_t>(itemLayout.hasDurability, wantDur);
                if (wantDur != 0 && prevHasDur == 0) {
                    const int32_t dur = 100;
                    edit.Write<int32_t>(itemLayout.durability, dur);
                    edit.Write<int32_t>(itemLayout.maxDurability, dur);
                }
                edit.Write<uint8_t>(itemLayout.hasEnchantment, one);
                if (prevHasEnch == 0) {
                    uint8_t z[kItemEnchantmentCompSize]{};
                    edit.WriteBytes(itemLayout.enchantmentComp, z, sizeof(z));
                }
                edit.Write<uint8_t>(itemLayout.hasWeapon, zero);
            }
            finalGuid = req.targetGuid;
            finalCat = targetCat;
            finalInfo = targetInfo;
            MergeProposedSlot(proposed, edit);
        }

        const bool hasStats = (proposed[kOffItemHasStats] != 0);
        const bool hasDur = (proposed[itemLayout.hasDurability] != 0);
        ItemCapabilities caps = QueryItemCapabilities(finalGuid, finalCat);
        // A newly granted Unique (or Free Mode Potential socket edit) can lack the optional enchantment component.
        // Initialize it before staging sockets so a later affix edit cannot zero them.
        if (!proposed[itemLayout.hasEnchantment] && caps.canHaveGems &&
            ((finalInfo && finalInfo->isUnique && req.setExtraGemSlots) ||
             (req.freeMode && caps.usesPotential && (req.setPotentialGemSlots || req.setFusionLinks || req.setStoredPotential)))) {
            StageEmptyEnchantment(edit);
            MergeProposedSlot(proposed, edit);
        }
        const bool hasEnch = (proposed[itemLayout.hasEnchantment] != 0);
        if (!finalInfo) {
            const bool isLiveUnique = (proposed[kOffItemRarity] == 3u);
            caps.isEnchantable = hasEnch;
            caps.isSimEnchantable = hasEnch;
            caps.canHaveGems = hasEnch;
            caps.hasStatsAndDurability = hasStats || hasDur || hasEnch;
            caps.canHaveSockets = hasEnch;
            caps.usesPotential = hasEnch && !isLiveUnique;
            caps.canAddFusionLinks = caps.usesPotential;
            caps.maxSafeForcedRarity = (hasEnch && !isLiveUnique) ? 2 : -1;
        }
        const bool isUnique = finalInfo ? finalInfo->isUnique : (proposed[kOffItemRarity] == 3u);
        const bool isRing = (finalCat == ItemCat::Ring);

        if (req.setLevel && (caps.hasStatsAndDurability || hasStats || hasEnch)) {
            const uint8_t lv = static_cast<uint8_t>(std::clamp<int32_t>(req.level, kMinItemLevel, kMaxItemLevel));
            edit.Write<uint8_t>(kOffItemLevel, lv);
            if (transforming && !req.setCreationLevel) {
                edit.Write<uint8_t>(kOffItemCreationLevel, lv);
            }
        }
        if (req.setCreationLevel && (caps.hasStatsAndDurability || hasStats || hasEnch)) {
            const uint8_t clv = static_cast<uint8_t>(std::clamp<int32_t>(req.creationLevel, kMinItemLevel, kMaxItemLevel));
            edit.Write<uint8_t>(kOffItemCreationLevel, clv);
        }
        if (req.setSeed) {
            edit.Write<int32_t>(kOffItemSeed, req.seed);
        }
        if (req.setCount && caps.isStackable && !hasStats && !hasEnch && proposed[itemLayout.hasWeapon] == 0) {
            const uint16_t cnt = std::clamp<uint16_t>(req.count, 1, 9999);
            edit.Write<uint16_t>(kOffItemCount, cnt);
        }
        uint8_t effRarity = proposed[kOffItemRarity];
        if (req.freeMode && req.setRarity && (caps.isSimEnchantable || caps.isEnchantable || hasEnch)) {
            effRarity = static_cast<uint8_t>(std::clamp<int32_t>(req.rarity, 0, 3));
            edit.Write<uint8_t>(kOffItemRarity, effRarity);
        } else if (isUnique) {
            // Fixed rolls exist at all four rarities. Keep a live copy's actual
            // color when editing its level, durability, sockets or affixes.
            if (finalInfo && (transforming || req.mode == "grant_and_forge") && effRarity != finalInfo->uniqueRarity) {
                effRarity = finalInfo->uniqueRarity;
                edit.Write<uint8_t>(kOffItemRarity, effRarity);
            }
        } else if (req.setRarity && caps.isEnchantable && caps.maxSafeForcedRarity >= 0) {
            const int32_t maxR = std::max<int32_t>(0, caps.maxSafeForcedRarity);
            effRarity = static_cast<uint8_t>(std::clamp<int32_t>(req.rarity, 0, maxR));
            edit.Write<uint8_t>(kOffItemRarity, effRarity);
        }
        if (hasDur) {
            int32_t maxDur = 100;
            std::memcpy(&maxDur, proposed.data() + itemLayout.maxDurability, sizeof(maxDur));
            if (maxDur <= 0) maxDur = 100;
            if (req.repairDurability) {
                edit.Write<int32_t>(itemLayout.durability, maxDur);
            } else if (req.setDurability) {
                const int32_t d = std::clamp<int32_t>(req.durability, 0, req.freeMode ? std::max<int32_t>(maxDur, 10000) : maxDur);
                edit.Write<int32_t>(itemLayout.durability, d);
                if (d > maxDur) edit.Write<int32_t>(itemLayout.maxDurability, d);
            }
        }
        if (hasEnch) {
            if (caps.usesPotential) {
                if (req.freeMode) {
                    uint8_t newSock = req.setPotentialGemSlots
                        ? static_cast<uint8_t>(std::clamp<int32_t>(req.potentialGemSlots, 0, kMaxPotentialGemSlots))
                        : static_cast<uint8_t>(std::clamp<int32_t>(proposed[itemLayout.potentialGemSlots], 0, kMaxPotentialGemSlots));
                    if (!req.setGems && proposed[itemLayout.gemCount] > newSock) {
                        PublishActionFeedback(false, Tr(L"请先卸下多余宝石，再减少孔数", L"Remove excess gems before reducing sockets."));
                        return false;
                    }
                    edit.Write<uint8_t>(itemLayout.potentialGemSlots, newSock);
                    const int32_t maxLinks = std::min<int32_t>(kMaxFusionLinks, static_cast<int32_t>(newSock) / 2);
                    uint8_t newLinks = req.setFusionLinks
                        ? static_cast<uint8_t>(std::clamp<int32_t>(req.fusionLinks, 0, maxLinks))
                        : static_cast<uint8_t>(std::clamp<int32_t>(proposed[itemLayout.potentialFusionLinks], 0, maxLinks));
                    edit.Write<uint8_t>(itemLayout.potentialFusionLinks, newLinks);
                    if (req.setStoredPotential) {
                        const int32_t pts = std::clamp<int32_t>(req.storedPotential, 0, kMaxStoredPotential);
                        edit.Write<int32_t>(itemLayout.potentialStoredPoints, pts);
                    }
                } else if (!isRing) {
                    const int32_t nonPurple = req.setAffixes
                        ? static_cast<int32_t>(std::count_if(req.affixes.begin(), req.affixes.end(),
                              [](const EditAffixSpec& s) { return s.guid != 0 && CountsTowardPotentialAffixCap(s.guid); }))
                        : CountNonPurpleAffixesInRawSlot(itemLayout, proposed, itemTables);
                    const int32_t maxSock = (effRarity == 0)
                        ? kMaxPotentialGemSlots
                        : std::max<int32_t>(0, std::min<int32_t>(3, kMaxNonPurplePotentialAffixes - nonPurple));
                    uint8_t newSock = req.setPotentialGemSlots
                        ? static_cast<uint8_t>(std::clamp<int32_t>(req.potentialGemSlots, effRarity == 0 ? 1 : 0, maxSock))
                        : static_cast<uint8_t>(std::clamp<int32_t>(proposed[itemLayout.potentialGemSlots], effRarity == 0 ? 1 : 0, maxSock));
                    if (!req.setGems && proposed[itemLayout.gemCount] > newSock) {
                        PublishActionFeedback(false, Tr(L"请先卸下多余宝石，再减少孔数", L"Remove excess gems before reducing sockets."));
                        return false;
                    }
                    edit.Write<uint8_t>(itemLayout.potentialGemSlots, newSock);
                    uint8_t newLinks = 0;
                    if (effRarity == 0 && caps.canAddFusionLinks) {
                        const int32_t maxLinks = std::min<int32_t>(kMaxFusionLinks, static_cast<int32_t>(newSock) / 2);
                        newLinks = req.setFusionLinks
                            ? static_cast<uint8_t>(std::clamp<int32_t>(req.fusionLinks, 0, maxLinks))
                            : static_cast<uint8_t>(std::clamp<int32_t>(proposed[itemLayout.potentialFusionLinks], 0, maxLinks));
                    }
                    edit.Write<uint8_t>(itemLayout.potentialFusionLinks, newLinks);
                    if (req.setStoredPotential) {
                        const int32_t pts = std::clamp<int32_t>(req.storedPotential, 0, kMaxStoredPotential);
                        edit.Write<int32_t>(itemLayout.potentialStoredPoints, pts);
                    }
                }
            } else {
                if (req.setExtraGemSlots && caps.canHaveGems && !isRing) {
                    const uint8_t ex = static_cast<uint8_t>(std::clamp<int32_t>(req.extraGemSlots, 0, kMaxExtraGemSlots));
                    const int32_t uniqueCap = UniqueEffectiveGemSlots(isRing, effRarity, ex);
                    if (isUnique && !req.setGems && proposed[itemLayout.gemCount] > static_cast<uint8_t>(uniqueCap)) {
                        PublishActionFeedback(false, Tr(L"请先卸下多余宝石，再减少孔数", L"Remove excess gems before reducing sockets."));
                        return false;
                    }
                    edit.Write<uint8_t>(itemLayout.extraGemSlots, ex);
                }
                if (transforming) {
                    const int32_t zeroPts = 0;
                    const uint8_t zero = 0;
                    edit.Write<int32_t>(itemLayout.potentialStoredPoints, zeroPts);
                    edit.Write<uint8_t>(itemLayout.potentialFusionLinks, zero);
                    edit.Write<uint8_t>(itemLayout.potentialGemSlots, zero);
                }
            }
        }
        MergeProposedSlot(proposed, edit);

        std::wstring summary = Tr(L"装备定制已应用", L"Gear customization applied");
        if (req.setAffixes || req.hasFacet) {
            EditItemAffixesRequest ar{};
            ar.itemRef = targetRef;
            ar.expectedGuid = expectedGuid;
            ar.freeMode = req.freeMode;
            ar.autoUpgradeRarity = false;
            if (req.setAffixes) {
                ar.affixes = req.affixes;
            } else {
                // Preserve existing affixes if only facet is being updated.
                const uint8_t cnt = std::min<uint8_t>(proposed[itemLayout.enchantCount], static_cast<uint8_t>(kMaxItemAffixes));
                for (uint8_t i = 0; i < cnt; ++i) {
                    RawEnchantment raw{};
                    std::memcpy(&raw, proposed.data() + itemLayout.enchantments + i * sizeof(RawEnchantment), sizeof(raw));
                    if (auto it = itemTables.enchIdToGuid.find(raw.smallRefId); it != itemTables.enchIdToGuid.end()) {
                        ar.affixes.push_back({it->second, raw.exaltStacks, raw.level});
                    }
                }
            }
            ar.setFacet = req.hasFacet;
            ar.facet = req.facet;
            std::wstring affSum;
            if (!StageItemAffixes(world, ar, proposed, edit, affSum)) return false;
            MergeProposedSlot(proposed, edit);
        }
        if (req.setGems) {
            EditItemGemsRequest gr{};
            gr.itemRef = targetRef;
            gr.expectedGuid = expectedGuid;
            gr.freeMode = req.freeMode;
            gr.gems = req.gems;
            std::wstring gemSum;
            if (!StageItemGems(world, gr, proposed, edit, gemSum)) return false;
            MergeProposedSlot(proposed, edit);
        }
        if (req.setRunes && proposed[itemLayout.hasWeapon] != 0) {
            EditItemRunesRequest rr{};
            rr.itemRef = targetRef;
            rr.expectedGuid = expectedGuid;
            rr.freeMode = req.freeMode;
            rr.runes = req.runes;
            std::wstring runeSum;
            if (!StageItemRunes(world, rr, proposed, edit, runeSum)) return false;
            MergeProposedSlot(proposed, edit);
        }

        const uintptr_t predItemAddr = predInv.Valid() ? FindInventoryItemAddrByRef(proc, itemLayout, predInv, targetRef) : 0;
        const uintptr_t targets[2] = {verItemAddr, predItemAddr};
        if (!ApplyItemMutation(world, verInv, predInv, targets, verSlot, expectedGuid, isEquipped, edit)) return false;
        PublishActionFeedback(true, std::move(summary));
        return true;
    }

    void ExecuteCustomizeGear(const ActiveWorldContext& world, const CustomizeGearRequest& req) {
        if (req.mode == "edit") {
            ApplyCustomizeGearToRef(world, req.itemRef, req.expectedGuid, req, false);
            return;
        }
        if (req.mode == "transform") {
            ApplyCustomizeGearToRef(world, req.itemRef, req.expectedGuid, req, true);
            return;
        }
        if (req.mode == "grant_and_forge") {
            if (req.targetGuid == 0 || req.targetGuid == kHeroGoldDataGuid) {
                PublishActionFeedback(false, Tr(L"生成并锻造失败：无效目标物品 GUID", L"Grant & Forge failed: invalid target item GUID"));
                return;
            }
            ResolvedInventory verInv{};
            if (!ResolveHeroInventory(proc, world.verEcs, compIds.inventory, verInv)) {
                PublishActionFeedback(false, Tr(L"生成并锻造失败：无法解析角色背包", L"Grant & Forge failed: unable to resolve hero inventory"));
                return;
            }
            std::vector<uint64_t> existing;
            if (verInv.count > 0 && verInv.count <= 256 && verInv.itemsPtr != 0) {
                std::vector<uint8_t> buf(static_cast<size_t>(verInv.count) * itemLayout.stride);
                if (proc.ReadBytes(verInv.itemsPtr, buf.data(), buf.size())) {
                    for (int32_t i = 0; i < verInv.count; ++i) {
                        const uint8_t* slot = buf.data() + static_cast<size_t>(i) * itemLayout.stride;
                        if (slot[kOffItemPendingDestroy] != 0) continue;
                        int64_t g = 0;
                        std::memcpy(&g, slot + kOffItemDataGuid, sizeof(g));
                        if (g == req.targetGuid) {
                            ItemRefHandle r{};
                            std::memcpy(&r, slot + kOffItemRef, sizeof(r));
                            existing.push_back(PackItemRefKey(r));
                        }
                    }
                }
            }
            const CatalogItem* info = FindCatalogItemByGuid(req.targetGuid);
            const ItemCat cat = info ? info->cat : ItemCat::Other;
            const ItemCapabilities caps = QueryItemCapabilities(req.targetGuid, cat);
            GiveItemRequest gr{};
            gr.itemGuid = req.targetGuid;
            gr.category = cat;
            gr.count = 1;
            gr.overrideLevel = req.setLevel;
            gr.level = static_cast<uint8_t>(std::clamp<int32_t>(req.level, kMinItemLevel, kMaxItemLevel));
            gr.overrideRarity = req.setRarity && caps.maxSafeForcedRarity >= 0;
            gr.rarity = static_cast<uint8_t>(std::clamp<int32_t>(req.rarity, 0, std::max<int32_t>(0, caps.maxSafeForcedRarity)));

            uint64_t prevSeq = 0;
            {
                SrwSharedLock guard(snapshotLock);
                prevSeq = snapshot.lastActionSeq;
            }
            ExecuteGiveItem(world, gr);
            bool spawnOk = false;
            {
                SrwSharedLock guard(snapshotLock);
                spawnOk = (snapshot.lastActionSeq != prevSeq && snapshot.lastActionSuccess);
            }
            if (!spawnOk) return; // ExecuteGiveItem already published failure toast.

            pendingGrantForge.active = true;
            pendingGrantForge.worldRevision = writableRevision;
            pendingGrantForge.targetGuid = req.targetGuid;
            pendingGrantForge.deadlineMs = GetTickCount64() + 5000ULL;
            pendingGrantForge.existingRefs = std::move(existing);
            pendingGrantForge.req = req;
            pendingGrantForge.req.expectedGuid = req.targetGuid;
            PublishActionFeedback(true, Tr(L"物品已生成，正在等待双帧就绪并自动写入定制属性…", L"Item spawned; waiting for dual-frame sync to apply forge customization..."));
            return;
        }
        PublishActionFeedback(false, Tr(L"定制失败：未知模式", L"Customize gear failed: unknown mode"));
    }

    void ProcessPendingGrantForge(const ActiveWorldContext& world) {
        if (!pendingGrantForge.active) return;
        if (writableRevision != pendingGrantForge.worldRevision) {
            pendingGrantForge.Clear();
            return;
        }
        if (GetTickCount64() > pendingGrantForge.deadlineMs) {
            pendingGrantForge.Clear();
            PublishActionFeedback(false, Tr(L"生成并锻造超时：未在背包双帧检测到新生成的物品（可能背包已满）",
                                            L"Grant & Forge timed out: new item did not appear in both frames (bag may be full)"));
            return;
        }
        ResolvedInventory verInv{}, predInv{};
        if (!ResolveHeroInventory(proc, world.verEcs, compIds.inventory, verInv) ||
            !ResolveHeroInventory(proc, world.predEcs, compIds.inventory, predInv)) {
            return;
        }
        if (verInv.count <= 0 || verInv.count > 256 || verInv.itemsPtr == 0) return;
        std::vector<uint8_t> buf(static_cast<size_t>(verInv.count) * itemLayout.stride);
        if (!proc.ReadBytes(verInv.itemsPtr, buf.data(), buf.size())) return;
        ItemRefHandle foundRef{};
        for (int32_t i = 0; i < verInv.count; ++i) {
            const uint8_t* slot = buf.data() + static_cast<size_t>(i) * itemLayout.stride;
            if (slot[kOffItemPendingDestroy] != 0) continue;
            int64_t g = 0;
            std::memcpy(&g, slot + kOffItemDataGuid, sizeof(g));
            if (g != pendingGrantForge.targetGuid) continue;
            ItemRefHandle r{};
            std::memcpy(&r, slot + kOffItemRef, sizeof(r));
            const uint64_t key = PackItemRefKey(r);
            if (std::find(pendingGrantForge.existingRefs.begin(), pendingGrantForge.existingRefs.end(), key) !=
                pendingGrantForge.existingRefs.end()) {
                continue;
            }
            if (FindInventoryItemAddrByRef(proc, itemLayout, predInv, r) != 0) {
                foundRef = r;
                break;
            }
        }
        if (!foundRef.Valid()) return;
        CustomizeGearRequest req = std::move(pendingGrantForge.req);
        const int64_t targetGuid = pendingGrantForge.targetGuid;
        pendingGrantForge.Clear();
        ApplyCustomizeGearToRef(world, foundRef, targetGuid, req, false);
    }

    bool StageItemAffixes(const ActiveWorldContext& world, const EditItemAffixesRequest& req,
                          const std::vector<uint8_t>& verSlot, ItemMutation& edit, std::wstring& summary) {
        EnsureItemTablesResolved(world);
        if (!itemTables.ready) {
            PublishActionFeedback(false, Tr(L"修改词条失败：运行时附魔索引表尚未就绪", L"Affix edit failed: runtime enchantment table not ready"));
            return false;
        }

        int64_t curGuid = 0;
        std::memcpy(&curGuid, verSlot.data() + kOffItemDataGuid, sizeof(curGuid));
        const CatalogItem* curInfo = FindCatalogItemByGuid(curGuid);
        const ItemCapabilities caps = QueryItemCapabilities(curGuid, curInfo ? curInfo->cat : ItemCat::Other);
        const bool tool = curInfo && curInfo->cat == ItemCat::Tool;
        const bool canEnchant = req.freeMode
            ? (caps.isSimEnchantable || (!tool && verSlot[itemLayout.hasEnchantment] != 0))
            : (caps.isEnchantable || (!tool && verSlot[itemLayout.hasEnchantment] != 0));
        if (!canEnchant) {
            PublishActionFeedback(false, Tr(L"该物品类型引擎不支持附魔词条（写入不会生效）", L"This item type is not enchantable in simulation"));
            return false;
        }

        std::array<RawEnchantment, kMaxItemAffixes> rawAffixes{};
        uint8_t newCount = 0;
        int32_t nonPurpleCount = 0;
        bool hasPurpleAffix = false;
        for (const auto& spec : req.affixes) {
            if (newCount >= kMaxItemAffixes) {
                break;
            }
            if (spec.guid == 0) {
                continue;
            }
            if (spec.guid == kDeadStubExtraGemSlotGuid) {
                PublishActionFeedback(false, Tr(
                    L"该词条（extraGemSlot）为原版空实现残留，在无 Mod 游戏中完全无效，已拦截",
                    L"Dead legacy stub affix (extraGemSlot) is a no-op in unmodded vanilla; blocked"));
                return false;
            }
            auto it = itemTables.enchGuidToId.find(spec.guid);
            if (it == itemTables.enchGuidToId.end() || it->second == 0) {
                PublishActionFeedback(false, Tr(L"所选词条未在游戏运行时附魔表中找到，已中止写入", L"Selected affix not found in runtime table; write aborted"));
                return false;
            }
            if (IsPurpleAffixRuntime(it->second, spec.guid, itemTables)) {
                hasPurpleAffix = true;
            }
            if (CountsTowardPotentialAffixCapRuntime(it->second, spec.guid, itemTables)) {
                ++nonPurpleCount;
            }
            rawAffixes[newCount].exaltStacks =
                static_cast<int16_t>(std::clamp<int32_t>(spec.exaltStacks, 0, kMaxAffixExalt));
            rawAffixes[newCount].level =
                static_cast<int16_t>(std::clamp<int32_t>(spec.level, kMinAffixTier, kMaxAffixTier));
            rawAffixes[newCount].smallRefId = it->second;
            ++newCount;
        }

        const bool isUnique = curInfo ? curInfo->isUnique : (verSlot[kOffItemRarity] == 3u);
        if (!req.freeMode) {
            if (tool && ((req.setFacet && req.facet.guid) || nonPurpleCount > kMaxToolNonPurpleAffixes ||
                         newCount - nonPurpleCount > (caps.maxSafeForcedRarity == 2 ? 2 : 0))) {
                PublishActionFeedback(false, Tr(L"原版规则下该工具最多 3 条常规词条（紫装可加 2 条紫词条，共 5/5；切换深度自由模式可解锁至 6 条）", L"Vanilla tool cap is 3 regular affixes (Purple: +2 = 5/5; unlock up to 6 in Free Mode)"));
                return false;
            }
            if (caps.usesPotential && caps.maxSafeForcedRarity == 0 && newCount > 0) {
                PublishActionFeedback(
                    false,
                    Tr(L"原版规则下烟斗仅支持宝石槽与潜能（切换深度自由模式可写入词条）",
                       L"Pipes are socket-only in Vanilla Mode (unlock affixes in Free Mode)"));
                return false;
            }
            if (!isUnique && caps.maxSafeForcedRarity < 0 && newCount > 0 && verSlot[itemLayout.hasEnchantment] == 0) {
                PublishActionFeedback(
                    false,
                    Tr(L"该非潜能副手物品不支持附魔词条", L"This non-Potential offhand item cannot hold affixes"));
                return false;
            }
            if (caps.usesPotential && nonPurpleCount > kMaxNonPurplePotentialAffixes) {
                PublishActionFeedback(
                    false,
                    Tr(L"原版规则下潜能装备非紫常规词条最多 4 条（切换深度自由模式可写满 6 条）",
                       L"Vanilla Potential gear allows at most 4 regular affixes (unlock up to 6 in Free Mode)"));
                return false;
            }
        }

        RawEnchantment rawFacet{};
        if (req.setFacet && req.facet.guid != 0) {
            if (req.facet.guid == kDeadStubExtraGemSlotGuid) {
                PublishActionFeedback(false, Tr(
                    L"无效空实现词条，已拦截",
                    L"Dead legacy stub affix blocked"));
                return false;
            }
            auto it = itemTables.enchGuidToId.find(req.facet.guid);
            if (it == itemTables.enchGuidToId.end() || it->second == 0) {
                PublishActionFeedback(false, Tr(L"所选刻面未在运行时附魔表中找到", L"Selected facet not found in runtime table"));
                return false;
            }
            rawFacet.exaltStacks =
                static_cast<int16_t>(std::clamp<int32_t>(req.facet.exaltStacks, 0, kMaxAffixExalt));
            rawFacet.level =
                static_cast<int16_t>(std::clamp<int32_t>(req.facet.level, kMinAffixTier, kMaxAffixTier));
            rawFacet.smallRefId = it->second;
        }

        const uint8_t prevHasEnch = verSlot[itemLayout.hasEnchantment];
        const uint8_t curRarity = verSlot[kOffItemRarity];
        uint8_t targetRarity = curRarity;
        if (!req.freeMode && req.autoUpgradeRarity && newCount > 0 && !isUnique && caps.maxSafeForcedRarity >= 1) {
            if (curRarity == 0u) {
                targetRarity = (hasPurpleAffix && caps.maxSafeForcedRarity >= 2) ? 2u : 1u;
            } else if (curRarity == 1u && hasPurpleAffix && caps.maxSafeForcedRarity >= 2) {
                targetRarity = 2u;
            }
        }
        const bool shouldWriteRarity = (targetRarity != curRarity);
        const uint8_t curPotSlots = (prevHasEnch != 0) ? verSlot[itemLayout.potentialGemSlots] : 0u;
        const uint8_t curLinks = (prevHasEnch != 0) ? verSlot[itemLayout.potentialFusionLinks] : 0u;
        const uint8_t curGemCount = (prevHasEnch != 0)
            ? std::min<uint8_t>(verSlot[itemLayout.gemCount], static_cast<uint8_t>(kMaxItemGems))
            : 0u;

        bool enforcePotClamp = false;
        bool clearedLinks = false;
        bool clampedGems = false;
        uint8_t newPotSlots = curPotSlots;
        uint8_t newGemCount = curGemCount;
        const bool isRing = curInfo && curInfo->cat == ItemCat::Ring;
        if (!req.freeMode && !isRing && caps.usesPotential && (targetRarity != 0u || newCount > 0)) {
            const uint8_t maxAllowed = static_cast<uint8_t>(
                std::max<int32_t>(0, std::min<int32_t>(3, kMaxNonPurplePotentialAffixes - nonPurpleCount)));
            if (curPotSlots > maxAllowed) {
                newPotSlots = maxAllowed;
                enforcePotClamp = true;
            }
            if (curLinks != 0) {
                clearedLinks = true;
            }
            if (newGemCount > newPotSlots) {
                newGemCount = newPotSlots;
                clampedGems = true;
            }
        }

        if (prevHasEnch == 0) StageEmptyEnchantment(edit);
        edit.WriteBytes(itemLayout.enchantments, rawAffixes.data(), sizeof(rawAffixes));
        edit.Write<uint8_t>(itemLayout.enchantCount, newCount);
        if (req.setFacet) {
            edit.Write<RawEnchantment>(itemLayout.facet, rawFacet);
        }
        if (shouldWriteRarity) {
            edit.Write<uint8_t>(kOffItemRarity, targetRarity);
        }
        if (enforcePotClamp) {
            edit.Write<uint8_t>(itemLayout.potentialGemSlots, newPotSlots);
        }
        if (clearedLinks) {
            const uint8_t zero = 0;
            edit.Write<uint8_t>(itemLayout.potentialFusionLinks, zero);
        }
        if (clampedGems) {
            for (uint8_t g = newGemCount; g < curGemCount; ++g) {
                RawGemEnchantment emptyGem{};
                edit.Write<RawGemEnchantment>(
                    itemLayout.gemEnchantments + static_cast<size_t>(g) * sizeof(RawGemEnchantment),
                    emptyGem);
            }
            edit.Write<uint8_t>(itemLayout.gemCount, newGemCount);
        }

        std::wstring note;
        if (enforcePotClamp) {
            note += IsEnglish()
                ? (L"; sockets clamped to " + std::to_wstring(newPotSlots))
                : (L"；宝石孔已夹紧为 " + std::to_wstring(newPotSlots));
        }
        if (clearedLinks) {
            note += Tr(L"；融合链已清零", L"; fusion links cleared");
        }
        if (clampedGems) {
            note += Tr(L"；超出宝石已移除", L"; overflow gems cleared");
        }
        summary = IsEnglish()
                ? (L"Updated affixes (" + std::to_wstring(newCount) + L" total" + note + L")")
                : (L"已更新装备词条（共 " + std::to_wstring(newCount) + L" 条" + note + L"）");
        return true;
    }

    bool ExecutePendingCommands(ActiveWorldContext& world) {
        std::deque<TrainerCommand> pending;
        {
            SrwExclusiveLock guard(commandLock);
            pending.swap(commandQueue);
        }
        if (pending.empty()) return true;
        for (const TrainerCommand& cmd : pending) {
            if (!CanWork() || !RefreshCommandWorld(world)) return false;
            if (cmd.type == TrainerCommand::Type::TriggerShortcut &&
                !EffectiveCanEditRealm(world.access, activeAccessMode)) return false;
            switch (cmd.type) {
                case TrainerCommand::Type::SetLevel: {
                    const auto target = std::clamp(cmd.level, kMinLevel, kMaxLevel);
                    if (ChangeLevel(world, target)) {
                        PublishActionFeedback(true, Tr(L"本人等级已设为 ", L"Hero level set to ") + std::to_wstring(target));
                    } else {
                        PublishActionFeedback(false, Tr(L"未能确认两帧的等级和经验，请核对",
                            L"Could not confirm level and experience in both frames."));
                    }
                    break;
                }

                case TrainerCommand::Type::SetCerimCoreCurrency:
                case TrainerCommand::Type::AddCerimCoreCurrency:
                    ChangeCores(world, cmd.type == TrainerCommand::Type::AddCerimCoreCurrency, cmd.value);
                    break;

                case TrainerCommand::Type::SetClassInsight:
                case TrainerCommand::Type::AddClassInsight:
                case TrainerCommand::Type::AddClassesInsight:
                case TrainerCommand::Type::UnlockClasses:
                    if (!ChangeClasses(world, cmd)) {
                        PublishActionFeedback(false, Tr(L"职业修改未全部确认，请先核对当前数据",
                            L"Class updates incomplete. Check current values before retrying."));
                    }
                    break;

                case TrainerCommand::Type::TransformBagItem:
                    ExecuteTransformBagItem(world, cmd.transformReq);
                    break;

                case TrainerCommand::Type::EditBagItemStats:
                    ExecuteEditBagItemStats(world, cmd.statsReq);
                    break;

                case TrainerCommand::Type::ForgeGodRoll:
                    ExecuteEditBagItemStats(world, cmd.statsReq, &cmd.affixesReq);
                    break;

                case TrainerCommand::Type::SetBagItemAffixes:
                    ExecuteSetBagItemAffixes(world, cmd.affixesReq);
                    break;

                case TrainerCommand::Type::SetBagItemRunes:
                    ExecuteSetBagItemRunes(world, cmd.runesReq);
                    break;

                case TrainerCommand::Type::SetBagItemGems:
                    ExecuteSetBagItemGems(world, cmd.gemsReq);
                    break;

                case TrainerCommand::Type::CustomizeGear:
                    ExecuteCustomizeGear(world, cmd.customizeReq);
                    break;

                case TrainerCommand::Type::GiveItem:
                    ExecuteGiveItem(world, cmd.giveReq);
                    break;

                case TrainerCommand::Type::SetGold:
                    ExecuteGoldChange(world, true, cmd.value);
                    break;

                case TrainerCommand::Type::AddGold:
                    ExecuteGoldChange(world, false, cmd.value);
                    break;

                case TrainerCommand::Type::SetCrucibleCurrency: {
                    const int32_t clamped = std::clamp(cmd.value, 0, kMaxCurrency);
                    PersonalComponents wallets{};
                    if (PersonalPair(world, compIds.heroInventory, 0x18, wallets) &&
                        SetPersonalValue(wallets, kOffHeroInvCrucible, clamped)) {
                        PublishActionFeedback(true, Tr(L"已将坩埚货币设为 ", L"Gloamseed set to ") + std::to_wstring(clamped));
                    } else {
                        PublishActionFeedback(false, Tr(L"未能确认两帧的坩埚货币，请核对", L"Could not confirm both Gloamseed balances."));
                    }
                    forceBagRefresh = true;
                    break;
                }

                case TrainerCommand::Type::TriggerShortcut:
                    ExecuteTriggerShortcut(world, cmd);
                    break;

                case TrainerCommand::Type::UnlockAllScribeRecipes:
                    ExecuteUnlockAllScribeRecipes(world);
                    break;

                case TrainerCommand::Type::ForceRestockAllVendors:
                    ExecuteForceRestockAllVendors(world);
                    break;

                case TrainerCommand::Type::UnlockAllCerimCores:
                    ExecuteUnlockAllCerimCores(world);
                    break;

                case TrainerCommand::Type::ApplyLoadout:
                    ExecuteApplyLoadout(world, cmd.loadoutReq);
                    break;
#ifdef NRFW_COOP_SYNC_PROTO
                case TrainerCommand::Type::CoopSyncPing: {
                    if (!EnsureSimBridgeInstalled(&world)) {
                        PublishActionFeedback(false, Tr(
                            L"双端同帧 Ping 失败：桥接未就绪",
                            L"Co-op sync Ping failed: bridge not ready"));
                        break;
                    }
                    RefreshCoopSyncState(&world);
                    SimBridgeMailbox resp{};
                    const auto st = SendCoopSyncCommand(
                        world, kCoopSyncOpPing,
                        static_cast<uint32_t>(world.playerRef),
                        0, ++coopSyncNonce, 0, resp);
                    if (st == SimInvokeStatus::Completed && resp.resultCode == 1) {
                        PublishActionFeedback(true, Tr(
                            L"已发送双端同帧 Ping（等待 Verified 帧回显）",
                            L"Sent Photon 0x17 same-tick Ping (awaiting Verified echo)"));
                    } else {
                        PublishActionFeedback(false, Tr(
                            L"双端同帧 Ping 发送失败，代码 ",
                            L"Co-op sync Ping failed: ") + std::to_wstring(resp.resultCode));
                    }
                    break;
                }
#endif

                case TrainerCommand::Type::SetTimeOfDayHour:
                    ExecuteSetTimeOfDayHour(world, cmd.floatVal);
                    break;

                case TrainerCommand::Type::SetClockPaused:
                    ExecuteSetClockPaused(world, cmd.flag);
                    break;

                case TrainerCommand::Type::SetWeather:
                    ExecuteSetWeather(world, cmd.weatherReq);
                    break;

                case TrainerCommand::Type::SetWeatherPreset: {
                    WeatherSnapshot w{};
                    FillWeatherPreset(cmd.value, w);
                    ExecuteSetWeather(world, w);
                    break;
                }

                case TrainerCommand::Type::SetWeatherEnabled:
                    ExecuteSetWeatherEnabled(world, cmd.flag);
                    break;

                case TrainerCommand::Type::RelocateFinley:
                    PublishActionFeedback(false, Tr(
                        L"迁移芬利位置暂为待验证状态 (DEFER)，避免流式节点不同步",
                        L"Relocate Finley is deferred (DEFER) pending live streaming verification"));
                    break;

                case TrainerCommand::Type::TeleportToFinley:
                    PublishActionFeedback(false, Tr(
                        L"跨区块传送暂未开放 (DEFER)，请参考最近低语坐标前往",
                        L"Cross-chunk warp is deferred (DEFER); use the nearest Whisper guidance"));
                    break;

                case TrainerCommand::Type::UnlockAllWhispers:
                    PublishActionFeedback(false, Tr(
                        L"一键解锁低语暂为待验证状态 (DEFER)，避免跳过任务与房屋条件",
                        L"Unlock all Whispers is deferred (DEFER) to preserve quest/housing guards"));
                    break;

                case TrainerCommand::Type::TeleportToWhisper:
                    PublishActionFeedback(false, Tr(
                        L"低语快速传送暂为待验证状态 (DEFER)",
                        L"Whisper fast-travel is deferred (DEFER) pending live streaming verification"));
                    break;

                case TrainerCommand::Type::FinishDanosProjects:
                    PublishActionFeedback(false, Tr(
                        L"达诺斯立即完工暂为待验证状态 (DEFER)；F7 免费建造已支持",
                        L"Instant-finish Danos project is deferred (DEFER); F7 free materials is live"));
                    break;

                case TrainerCommand::Type::CleansePestilence:
                    ExecuteCleansePestilence(world);
                    break;
            }
        }
        // A bridge operation can span many frames.
        return RefreshWritableWorld(world);
    }

    bool IsSoloLocalRealm(const ActiveWorldContext& world) const {
        if (world.access != WorldAccess::Local || world.playerRef < 1 || world.playerRef > 32) return false;
        const auto self = 1u << (world.playerRef - 1);
        uint32_t verified = 0, predicted = 0;
        return proc.Read(world.verifiedFrame + kOffFrameActivePlayers, verified) && verified == self &&
               proc.Read(world.predictedFrame + kOffFrameActivePlayers, predicted) && predicted == self;
    }

    bool CanEditRealmWorld(const ActiveWorldContext& world) const {
        if (activeAccessMode == AccessMode::ReadOnly || world.access == WorldAccess::Unavailable) return false;
        if (activeAccessMode == AccessMode::RiskAll) {
            return world.playerRef >= 1 && world.playerRef <= 32 &&
                   world.verifiedFrame != 0 && world.predictedFrame != 0;
        }
        return IsSoloLocalRealm(world);
    }

    void ExecuteForceRestockAllVendors(const ActiveWorldContext& world) {
        if (!CanEditRealmWorld(world)) {
            PublishActionFeedback(false, Tr(
                L"仅限单人本地王国补货所有商人",
                L"Vendor restock is restricted to solo local realms"));
            return;
        }
        if (!simBridgeInstalled && !EnsureSimBridgeInstalled()) {
            PublishActionFeedback(false, Tr(
                L"模拟桥尚未就绪，无法补货",
                L"Simulation bridge not ready for vendor restock"));
            return;
        }
        if (!simTargets.vendorRestockReady && !ResolveVendorRestockTarget()) {
            PublishActionFeedback(false, Tr(
                L"未能动态解析 VendorAPI::ForceRestockAllVendorInventories",
                L"Could not resolve VendorAPI::ForceRestockAllVendorInventories"));
            return;
        }
        SimBridgeMailbox req{};
        req.op = kSimOpForceRestockAllVendors;
        std::memcpy(&req.heroEntity, &world.hero, sizeof(world.hero));
        SimBridgeMailbox out{};
        const SimInvokeStatus st = InvokeSimBridge(req, out, 2000);
        if (st == SimInvokeStatus::Completed && out.resultCode == kSimResOk) {
            PublishActionFeedback(true, Tr(
                L"已立即补货芬利及圣城/马林村所有商人（零金币消耗，重开商店生效）",
                L"Restocked Finley & all Sacrament/Marin Village vendors (0 gold; reopen shop)"));
        } else {
            const std::wstring diag = L" (st=" + std::to_wstring(static_cast<int>(st)) +
                L", res=" + std::to_wstring(out.resultCode) + L")";
            PublishActionFeedback(false, (IsEnglish()
                ? L"Vendor restock call did not complete; ensure you are in-world"
                : L"商人补货调用未完成，请确认已在游戏世界内") + diag);
        }
    }

    void ExecuteCleansePestilence(const ActiveWorldContext& world) {
        if (!CanEditRealmWorld(world)) {
            PublishActionFeedback(false, Tr(
                L"仅限单人本地王国或风险模式清除瘟疫爆发",
                L"Cleansing Pestilence outbreaks requires a solo realm or Risk mode"));
            return;
        }
        if (!simBridgeInstalled && !EnsureSimBridgeInstalled(&world)) {
            PublishActionFeedback(false, Tr(
                L"模拟桥尚未就绪，无法清除瘟疫爆发",
                L"Simulation bridge not ready to cleanse Pestilence outbreaks"));
            return;
        }
        if (!simTargets.cleanseWorldReady && !ResolveCleanseWorldTarget()) {
            PublishActionFeedback(false, Tr(
                L"未能动态解析 RunnableAreaAPI::CleanseWorld",
                L"Could not resolve RunnableAreaAPI::CleanseWorld"));
            return;
        }
        SimBridgeMailbox req{}, out{};
        req.op = kSimOpCleanseWorld;
        std::memcpy(&req.heroEntity, &world.hero, sizeof(world.hero));
        const SimInvokeStatus st = InvokeSimBridge(req, out, 2500);
        nextOutbreakReadMs = 0; // force immediate outbreak count refresh
        if (st == SimInvokeStatus::Completed && out.resultCode == kSimResOk) {
            PublishActionFeedback(true, Tr(
                L"已清除所有活跃瘟疫爆发（已生成的瘟疫怪物可能保留至击杀或重进区域）",
                L"Cleansed all active Pestilence outbreaks (already-spawned enemies may persist until defeated or area reload)"));
        } else {
            const std::wstring diag = L" (st=" + std::to_wstring(static_cast<int>(st)) +
                L", res=" + std::to_wstring(out.resultCode) + L")";
            PublishActionFeedback(false, (IsEnglish()
                ? L"Cleanse Pestilence did not complete; ensure you are in-world"
                : L"清除瘟疫爆发未完成，请确认已在游戏世界内") + diag);
        }
    }

    struct LoadoutBatchCall {
        uint32_t fnIdx = 0;
        uint64_t a1 = 0, a2 = 0, a3 = 0, a4 = 0, a5 = 0, a6 = 0, a7 = 0;
    };

    bool DispatchLoadoutBatchCalls(const ActiveWorldContext& world, const std::vector<LoadoutBatchCall>& calls,
                                   uint32_t& outExecuted) {
        outExecuted = 0;
        if (calls.empty()) return true;
        for (size_t offset = 0; offset < calls.size(); offset += kSimBridgeMaxLoadoutOps) {
            const size_t chunk = std::min<size_t>(kSimBridgeMaxLoadoutOps, calls.size() - offset);
            SimBridgeMailbox req{};
            req.op = kSimOpLoadoutBatch;
            req.count = static_cast<int32_t>(chunk);
            std::memcpy(&req.heroEntity, &world.hero, sizeof(world.hero));
            for (size_t i = 0; i < chunk; ++i) {
                const auto& c = calls[offset + i];
                const size_t base = i * 8u;
                req.recipeGuids[base + 0] = static_cast<int64_t>(c.fnIdx);
                req.recipeGuids[base + 1] = static_cast<int64_t>(c.a1);
                req.recipeGuids[base + 2] = static_cast<int64_t>(c.a2);
                req.recipeGuids[base + 3] = static_cast<int64_t>(c.a3);
                req.recipeGuids[base + 4] = static_cast<int64_t>(c.a4);
                req.recipeGuids[base + 5] = static_cast<int64_t>(c.a5);
                req.recipeGuids[base + 6] = static_cast<int64_t>(c.a6);
                req.recipeGuids[base + 7] = static_cast<int64_t>(c.a7);
            }
            SimBridgeMailbox out{};
            const SimInvokeStatus st = InvokeSimBridge(req, out, 2500);
            if (st != SimInvokeStatus::Completed || out.resultCode != kSimResOk) {
                return false;
            }
            outExecuted += out.recipeProcessedCount;
        }
        return true;
    }

    void ExecuteApplyLoadout(const ActiveWorldContext& world, const LoadoutPreset& preset) {
        if (!CanEditRealmWorld(world)) {
            PublishActionFeedback(false, Tr(
                L"一键切换配装仅限单人本地王国",
                L"Loadout switching is restricted to solo local realms"));
            return;
        }
        // Out-of-combat check (HeroComponent.Flags bit 0x1000 = SelfInCombat)
        const ComponentLoc heroLoc = GetHeroComponentLoc(proc, world.verEcs, compIds.hero,
            static_cast<int32_t>(offHeroFlagsDyn) + 4);
        if (heroLoc.Valid()) {
            uint32_t heroFlags = 0;
            if (proc.Read<uint32_t>(heroLoc.addr + offHeroFlagsDyn, heroFlags) &&
                (heroFlags & kHeroFlagSelfInCombat) != 0) {
                PublishActionFeedback(false, Tr(
                    L"请脱战后再切换配装",
                    L"Leave combat before switching loadouts"));
                return;
            }
        }
        if (!simBridgeInstalled && !EnsureSimBridgeInstalled(&world)) {
            PublishActionFeedback(false, Tr(
                L"模拟桥尚未就绪，无法切换配装",
                L"Simulation bridge not ready for loadout switching"));
            return;
        }
        if (!simTargets.loadoutReady && !ResolveLoadoutTargets()) {
            PublishActionFeedback(false, Tr(
                L"未能动态解析配装切换所需的游戏 API",
                L"Could not resolve native loadout API methods"));
            return;
        }

        EnsureItemTablesResolved(world);
        RefreshBagAndCurrency(world);

        std::array<ItemRefHandle, kEquipSlotCount> curEqSlots{};
        ReadEquipmentSlots(proc, world.verEcs, compIds.equipment, curEqSlots);

        int32_t curActiveHand = 0;
        const ComponentLoc eqLoc = GetHeroComponentLoc(proc, world.verEcs, compIds.equipment,
            static_cast<int32_t>(offEquipRightHandDyn) + 4);
        if (eqLoc.Valid()) {
            int32_t rh = 0;
            if (proc.Read<int32_t>(eqLoc.addr + offEquipRightHandDyn, rh)) {
                curActiveHand = std::clamp(rh, 0, 2);
            }
        }

        std::array<int64_t, kMaxLoadoutCores> curCores{};
        if (compIds.attribute > 0 && EnsureAttributeFieldResolved()) {
            const ComponentLoc attrLoc = GetHeroComponentLoc(proc, world.verEcs, compIds.attribute,
                std::max(minAttrCompStride, offAttrCoresDyn + static_cast<int32_t>(sizeof(curCores))));
            if (attrLoc.Valid()) {
                proc.ReadBytes(attrLoc.addr + static_cast<size_t>(offAttrCoresDyn), curCores.data(), sizeof(curCores));
            }
        }

        std::array<int64_t, kMaxLoadoutUtilityRunes> curRunes{};
        const ComponentLoc heroRuneLoc = GetHeroComponentLoc(proc, world.verEcs, compIds.hero,
            static_cast<int32_t>(offHeroUtilityRuneSlotsDyn) + 32);
        if (heroRuneLoc.Valid()) {
            uint8_t rawRuneSlots[32]{};
            if (proc.ReadBytes(heroRuneLoc.addr + offHeroUtilityRuneSlotsDyn, rawRuneSlots, sizeof(rawRuneSlots))) {
                for (size_t i = 0; i < kMaxLoadoutUtilityRunes; ++i) {
                    uint16_t sid = 0;
                    std::memcpy(&sid, rawRuneSlots + i * 4u, sizeof(sid));
                    if (sid != 0) {
                        if (auto it = itemTables.heroRuneIdToGuid.find(sid); it != itemTables.heroRuneIdToGuid.end()) {
                            curRunes[i] = it->second;
                        }
                    }
                }
            }
        }

        std::array<int64_t, kMaxLoadoutClassTraits> curTraits{};
        const ComponentLoc clsLoc = GetHeroComponentLoc(proc, world.verEcs, compIds.classComp,
            static_cast<int32_t>(offClassTraitsDyn) + static_cast<int32_t>(sizeof(curTraits)));
        if (clsLoc.Valid()) {
            proc.ReadBytes(clsLoc.addr + offClassTraitsDyn, curTraits.data(), sizeof(curTraits));
        }

        uint64_t heroRaw = 0;
        std::memcpy(&heroRaw, &world.hero, sizeof(heroRaw));

        const int32_t targetHandIdx = std::clamp(preset.activeHandIndex, 0, 2);
        const int32_t activeMainHandSlot = 9 + targetHandIdx; // EquipmentSlot RightHand1..3

        std::vector<LoadoutBatchCall> equipCalls;
        std::optional<LoadoutBatchCall> deferredMainHandCall;
        std::vector<ItemRefHandle> usedRefs;
        int32_t equipTargetCount = 0;
        int32_t equipMatchedCount = 0;
        int32_t fallbackCount = 0;
        int32_t missingCount = 0;

        for (const auto& entry : preset.equipment) {
            if (entry.slot < 0 || entry.slot >= static_cast<int32_t>(kEquipSlotCount)) continue;
            if (entry.empty) {
                if (curEqSlots[static_cast<size_t>(entry.slot)].Valid()) {
                    // UnequipItem: item = {0, 0}, mode = 3, forceEquip = 0
                    LoadoutBatchCall c{};
                    c.fnIdx = kLoadoutFnChangeEquipment;
                    c.a1 = static_cast<uint64_t>(entry.slot);
                    c.a2 = 0;
                    c.a3 = heroRaw;
                    c.a4 = 0;
                    c.a5 = 3;
                    c.a6 = 0;
                    c.a7 = 0;
                    equipCalls.push_back(c);
                }
                continue;
            }

            ++equipTargetCount;
            const LoadoutMatchResult m = MatchLoadoutItemInBag(
                entry, cachedBagItems.data(), cachedBagItems.size(), usedRefs);
            if (m.tier == LoadoutMatchTier::None || !m.resolvedRef.Valid()) {
                ++missingCount;
                continue;
            }
            usedRefs.push_back(m.resolvedRef);
            ++equipMatchedCount;
            if (m.tier == LoadoutMatchTier::FallbackBestLv) {
                ++fallbackCount;
            }

            const bool isMainHand = (entry.slot == activeMainHandSlot);
            const bool alreadyInSlot = (curEqSlots[static_cast<size_t>(entry.slot)] == m.resolvedRef);
            if (alreadyInSlot && (!isMainHand || curActiveHand == targetHandIdx)) {
                continue;
            }

            uint64_t itemRaw = 0;
            std::memcpy(&itemRaw, &m.resolvedRef, sizeof(itemRaw));
            LoadoutBatchCall c{};
            c.fnIdx = kLoadoutFnChangeEquipment;
            c.a1 = static_cast<uint64_t>(entry.slot);
            c.a2 = isMainHand ? 1ULL : 0ULL; // makeItemCurrent=true on active main-hand triggers RefreshCurrentClass
            c.a3 = heroRaw;
            c.a4 = itemRaw;
            c.a5 = 3; // EquipmentSlotResolutionMode
            c.a6 = 0; // forceEquip=0 (respect game rules)
            c.a7 = 0; // MethodInfo*=0
            if (isMainHand) {
                deferredMainHandCall = c;
            } else {
                equipCalls.push_back(c);
            }
        }
        if (deferredMainHandCall.has_value()) {
            equipCalls.push_back(*deferredMainHandCall);
        }

        // Batch 2: Cerim Cores + Utility Runes + Class Traits
        std::vector<LoadoutBatchCall> buildCalls;
        int32_t coreNonEmpty = 0;
        for (size_t i = 0; i < kMaxLoadoutCores; ++i) {
            if (preset.cores[i] != 0) ++coreNonEmpty;
            if (preset.cores[i] != 0 && preset.cores[i] != curCores[i]) {
                buildCalls.push_back({kLoadoutFnSetAttributeCoreAtSlot, heroRaw, i,
                                      static_cast<uint64_t>(preset.cores[i]), 0, 0, 0, 0});
            }
        }
        for (size_t i = 0; i < kMaxLoadoutCores; ++i) {
            if (preset.cores[i] == 0 && curCores[i] != 0) {
                buildCalls.push_back({kLoadoutFnSetAttributeCoreAtSlot, heroRaw, i, 0, 0, 0, 0, 0});
            }
        }

        int32_t runeNonEmpty = 0;
        for (size_t i = 0; i < kMaxLoadoutUtilityRunes; ++i) {
            if (preset.utilityRunes[i] != 0) {
                ++runeNonEmpty;
                if (preset.utilityRunes[i] != curRunes[i]) {
                    buildCalls.push_back({kLoadoutFnSetCerimRune, heroRaw, i,
                                          static_cast<uint64_t>(preset.utilityRunes[i]), 0, 0, 0, 0});
                }
            } else if (curRunes[i] != 0) {
                buildCalls.push_back({kLoadoutFnClearCerimRune, heroRaw, i, 0, 0, 0, 0, 0});
            }
        }

        int32_t traitNonEmpty = 0;
        if (preset.includeTraits) {
            for (size_t i = 0; i < kMaxLoadoutClassTraits; ++i) {
                if (preset.classTraits[i] != 0) {
                    ++traitNonEmpty;
                    if (preset.classTraits[i] != curTraits[i]) {
                        buildCalls.push_back({kLoadoutFnApplyClassTrait, heroRaw, i,
                                              static_cast<uint64_t>(preset.classTraits[i]), 0, 0, 0, 0});
                    }
                } else if (curTraits[i] != 0) {
                    buildCalls.push_back({kLoadoutFnRemoveClassTrait, heroRaw, i, 0, 0, 0, 0, 0});
                }
            }
        }

        uint32_t exec1 = 0, exec2 = 0;
        const bool ok1 = DispatchLoadoutBatchCalls(world, equipCalls, exec1);
        const bool ok2 = ok1 && DispatchLoadoutBatchCalls(world, buildCalls, exec2);
        forceBagRefresh.store(true);

        const std::wstring label = preset.name.empty()
            ? (IsEnglish() ? L"Loadout" : L"配装")
            : preset.name;
        if (!ok1 || !ok2) {
            PublishActionFeedback(false, IsEnglish()
                ? (L"Loadout switch incomplete for '" + label + L"' (ensure out of combat and in solo realm)")
                : (L"配装「" + label + L"」切换未完整完成，请确认单人且已脱战"));
            return;
        }

        std::wstring msg;
        if (IsEnglish()) {
            msg = L"Applied loadout '" + label + L"': Gear " +
                  std::to_wstring(equipMatchedCount) + L"/" + std::to_wstring(equipTargetCount) +
                  L", Cores " + std::to_wstring(coreNonEmpty) +
                  L", Runes " + std::to_wstring(runeNonEmpty);
            if (preset.includeTraits) {
                msg += L", Traits " + std::to_wstring(traitNonEmpty);
            }
            if (fallbackCount > 0) {
                msg += L" (fallback x" + std::to_wstring(fallbackCount) + L")";
            }
            if (missingCount > 0) {
                msg += L" [missing " + std::to_wstring(missingCount) + L"]";
            }
        } else {
            msg = L"已切换配装「" + label + L"」：装备 " +
                  std::to_wstring(equipMatchedCount) + L"/" + std::to_wstring(equipTargetCount) +
                  L"、核心 " + std::to_wstring(coreNonEmpty) +
                  L"、实用符文 " + std::to_wstring(runeNonEmpty);
            if (preset.includeTraits) {
                msg += L"、特质 " + std::to_wstring(traitNonEmpty);
            }
            if (fallbackCount > 0) {
                msg += L"（回退匹配 " + std::to_wstring(fallbackCount) + L" 件）";
            }
            if (missingCount > 0) {
                msg += L"（缺件 " + std::to_wstring(missingCount) + L" 槽）";
            }
        }
        PublishActionFeedback(true, std::move(msg));
    }

    bool ReadPurchasedCoresCount(const ActiveWorldContext& world, int32_t& outCount) const {
        outCount = 0;
        if (compIds.attribute <= 0 || offAttrPurchasedCores < 0) return false;
        const ComponentLoc attr = GetHeroComponentLoc(proc, world.verEcs, compIds.attribute, minAttrCompStride);
        if (!attr.Valid()) return false;
        uint32_t qptr = 0;
        if (!proc.Read<uint32_t>(attr.addr + static_cast<size_t>(offAttrPurchasedCores), qptr)) return false;
        if (qptr == 0) {
            outCount = 0;
            return true;
        }
        const uintptr_t hdrAddr = ResolveBlockHeapPtr(proc, world.verifiedFrame, qptr);
        if (!ProcessMemory::IsValidUserAddress(hdrAddr)) return false;
        QListHeader hdr{};
        if (!proc.Read<QListHeader>(hdrAddr, hdr) || hdr.count < 0 || hdr.count > 4096) return false;
        outCount = hdr.count;
        return true;
    }

    // Reads a managed List<T> (items@+0x10, size@+0x18) OR raw T[] (bounds@+0x10==0, max_length@+0x18, data@+0x20)
    // of reference-type object pointers safely, capped at maxItems.
    bool ReadManagedRefListOrArray(uintptr_t containerObj, std::vector<uintptr_t>& outPtrs, int32_t maxItems = 512) const {
        outPtrs.clear();
        if (!ProcessMemory::IsValidUserAddress(containerObj) || maxItems <= 0) {
            return false;
        }
        uintptr_t field10 = 0;
        int32_t field18 = 0;
        if (!proc.ReadPointer(containerObj + 0x10, field10) ||
            !proc.Read<int32_t>(containerObj + 0x18, field18)) {
            return false;
        }
        uintptr_t arrObj = 0;
        int32_t count = 0;
        if (field10 == 0) {
            // 1D Il2CppArray: bounds == nullptr, max_length at +0x18, elements at +0x20
            if (field18 < 0 || field18 > 4096) return false;
            arrObj = containerObj;
            count = std::min(field18, maxItems);
        } else if (ProcessMemory::IsValidUserAddress(field10)) {
            // System.Collections.Generic.List<T>: _items at +0x10, _size at +0x18
            if (field18 < 0 || field18 > 4096) return false;
            int32_t arrLen = 0;
            if (!proc.Read<int32_t>(field10 + 0x18, arrLen) || arrLen < field18 || arrLen > 8192) {
                return false;
            }
            arrObj = field10;
            count = std::min(field18, maxItems);
        } else {
            return false;
        }
        if (count == 0) {
            return true;
        }
        outPtrs.resize(static_cast<size_t>(count), 0);
        return proc.ReadBytes(arrObj + kOffIl2CppArrData, outPtrs.data(), outPtrs.size() * sizeof(uintptr_t));
    }

    bool ReadAttributeCoreMetaFromModifier(uintptr_t modifierObj, AttributeCoreFilterInfo& outInfo) const {
        outInfo = {};
        if (!ProcessMemory::IsValidUserAddress(modifierObj) || clsAttributeCoreMeta == 0) {
            return false;
        }
        uintptr_t metaListObj = 0;
        if (!proc.ReadPointer(modifierObj + static_cast<size_t>(offModifierMeta + offMetaCollectionList), metaListObj) ||
            !ProcessMemory::IsValidUserAddress(metaListObj)) {
            return false;
        }
        std::vector<uintptr_t> metas;
        if (!ReadManagedRefListOrArray(metaListObj, metas, 32)) {
            return false;
        }
        for (uintptr_t metaObj : metas) {
            if (!ProcessMemory::IsValidUserAddress(metaObj)) continue;
            uintptr_t klass = 0;
            if (!proc.ReadPointer(metaObj, klass) || klass != clsAttributeCoreMeta) continue;
            int32_t cost = 0;
            uint8_t hide = 0;
            int64_t ichorGuid = 0;
            uintptr_t extraPtr = 0;
            if (!proc.Read<int32_t>(metaObj + static_cast<size_t>(offCoreUnlockCost), cost) ||
                !proc.Read<uint8_t>(metaObj + static_cast<size_t>(offCoreHideFromShop), hide) ||
                !proc.Read<int64_t>(metaObj + static_cast<size_t>(offCoreUnlockIchor), ichorGuid) ||
                !proc.ReadPointer(metaObj + static_cast<size_t>(offCoreExtraConds), extraPtr)) {
                return false;
            }
            bool hasExtra = false;
            if (ProcessMemory::IsValidUserAddress(extraPtr)) {
                // Both List<T> (_size) and T[] (max_length) store element count at +0x18
                // (verified in AttributeCoreMeta::get_HasExtraConditions @ 0x08552C7).
                int32_t extraCount = 0;
                if (proc.Read<int32_t>(extraPtr + 0x18, extraCount) && extraCount > 0) {
                    hasExtra = true;
                }
            }
            outInfo.hideFromShop = (hide != 0);
            outInfo.unlockCurrencyCosts = cost;
            outInfo.unlockIchorItem = ichorGuid;
            outInfo.hasExtraConditions = hasExtra;
            return true;
        }
        return false;
    }

    // NOTE on previously-injected invalid cores: Quantum.AttributesAPI exposes no single-core
    // remove API (only Reset(), which wipes all cores and equipped slots). Mutating the Quantum
    // Frame BlockHeap QList<AssetRef<ModifierData>> externally via WPM risks racing Verified->Predicted
    // heap copies and leaving equipped _Cores_ slots dangling, so we strictly prevent invalid
    // injections here rather than mutating QList internals externally.
    void ExecuteUnlockAllCerimCores(const ActiveWorldContext& world) {
        if (!simBridgeInstalled && !EnsureSimBridgeInstalled(&world)) {
            PublishActionFeedback(false, Tr(
                L"模拟桥尚未就绪，无法解锁塞利姆核心",
                L"Simulation bridge not ready for unlocking Cerim Cores"));
            return;
        }
        if (!simTargets.coreUnlockReady && !ResolveCoreUnlockTargets()) {
            PublishActionFeedback(false, Tr(
                L"未能动态解析核心解锁函数（SelectionAPI / AttributesAPI）",
                L"Could not resolve core unlock APIs (SelectionAPI / AttributesAPI)"));
            return;
        }
        if (!ResolveAttrCoreMetaOffsets()) {
            PublishActionFeedback(false, Tr(
                L"未能动态解析 AttributeCoreMeta 元数据布局，已中止以防注入未发布核心",
                L"Could not resolve AttributeCoreMeta layout; aborted to avoid injecting unreleased cores"));
            return;
        }

        // Step 1: Enumerate all cores from SelectionAPI::GetAttributeCores(frame) + Frame::FindAsset in 32-pair pages,
        // and filter strictly via live AttributeCoreMeta fields (zero hardcoded core GUIDs).
        std::vector<int64_t> eligibleGuids;
        eligibleGuids.reserve(64);
        int32_t totalFromGame = 0;
        int32_t eligibleShopCount = 0;
        int32_t eligibleIchorCount = 0;
        int32_t eligibleShopCostSum = 0;
        int32_t skippedCount = 0;

        for (int32_t startIdx = 0; ; startIdx += 32) {
            SimBridgeMailbox enumReq{}, enumOut{};
            enumReq.op = kSimOpUnlockAllCores;
            enumReq.recipeFlags = 1u; // Enumerate + FindAsset mode
            enumReq.count = startIdx;
            std::memcpy(&enumReq.heroEntity, &world.hero, sizeof(world.hero));
            const SimInvokeStatus st = InvokeSimBridge(enumReq, enumOut, 3000);
            if (st != SimInvokeStatus::Completed || enumOut.resultCode != kSimResOk) {
                PublishActionFeedback(false, Tr(
                    L"读取游戏核心目录失败，请确认已在游戏世界内",
                    L"Failed enumerating Cerim Core catalog; ensure you are in-world"));
                return;
            }
            totalFromGame = static_cast<int32_t>(enumOut.recipeProcessedCount);
            const int32_t gotPairs = std::clamp<int32_t>(static_cast<int32_t>(enumOut.recipeLearnedCount), 0, 32);
            for (int32_t k = 0; k < gotPairs; ++k) {
                const int64_t guid = enumOut.recipeGuids[static_cast<size_t>(k) * 2u + 0u];
                const uintptr_t modObj = static_cast<uintptr_t>(enumOut.recipeGuids[static_cast<size_t>(k) * 2u + 1u]);
                if (guid == 0 || !ProcessMemory::IsValidUserAddress(modObj)) {
                    ++skippedCount;
                    continue;
                }
                AttributeCoreFilterInfo info{};
                if (ReadAttributeCoreMetaFromModifier(modObj, info) && IsEligibleCerimCoreForUnlockAll(info)) {
                    eligibleGuids.push_back(guid);
                    if (info.unlockIchorItem != 0) {
                        ++eligibleIchorCount;
                    } else {
                        ++eligibleShopCount;
                        eligibleShopCostSum += info.unlockCurrencyCosts;
                    }
                } else {
                    ++skippedCount;
                }
            }
            if (gotPairs == 0 || startIdx + gotPairs >= totalFromGame || startIdx >= 1024) {
                break;
            }
        }

        if (eligibleGuids.empty()) {
            PublishActionFeedback(false, Tr(
                L"未筛选到可安全解锁的塞利姆核心（已中止）",
                L"No eligible Cerim Cores matched safe filter rules (aborted)"));
            return;
        }

        // Step 2: Snapshot CerimCoreCurrency and all 6 equipped _Cores_ slots on BOTH frames before unlock.
        EnsureAttributeFieldResolved();
        struct AttrFrameBackup {
            bool hasCurrency = false;
            int32_t currency = 0;
            bool hasCores = false;
            std::array<int64_t, kMaxLoadoutCores> cores{};
        };
        AttrFrameBackup beforeBackup[2]{};
        const FrameEcsCache* beforeFrames[2] = {&world.verEcs, &world.predEcs};
        if (compIds.attribute > 0 && attrFieldResolved) {
            for (size_t fi = 0; fi < 2; ++fi) {
                const ComponentLoc attr = GetHeroComponentLoc(proc, *beforeFrames[fi], compIds.attribute, minAttrCompStride);
                if (!attr.Valid()) continue;
                beforeBackup[fi].hasCurrency =
                    proc.Read<int32_t>(attr.addr + static_cast<size_t>(offAttrCerimCoreCurrency), beforeBackup[fi].currency);
                if (offAttrCoresDyn >= 0) {
                    beforeBackup[fi].hasCores =
                        proc.ReadBytes(attr.addr + static_cast<size_t>(offAttrCoresDyn),
                                       beforeBackup[fi].cores.data(), sizeof(beforeBackup[fi].cores));
                }
            }
        }

        int32_t beforeCount = 0;
        const bool hadBefore = ReadPurchasedCoresCount(world, beforeCount);

        // Step 3: Unlock ONLY the filtered eligible GUIDs (<= 64 per batch; 39 shop + 9 ichor = 48 fits in 1 batch).
        uint32_t totalProcessedOk = 0;
        bool batchFailed = false;
        for (size_t offset = 0; offset < eligibleGuids.size(); offset += kSimBridgeMaxRecipeBatch) {
            const size_t chunk = std::min<size_t>(kSimBridgeMaxRecipeBatch, eligibleGuids.size() - offset);
            SimBridgeMailbox req{}, out{};
            req.op = kSimOpUnlockAllCores;
            req.recipeFlags = 0u; // Filtered unlock batch mode
            req.count = static_cast<int32_t>(chunk);
            std::memcpy(&req.heroEntity, &world.hero, sizeof(world.hero));
            for (size_t i = 0; i < chunk; ++i) {
                req.recipeGuids[i] = eligibleGuids[offset + i];
            }
            const SimInvokeStatus st = InvokeSimBridge(req, out, 3000);
            if (st != SimInvokeStatus::Completed || out.resultCode != kSimResOk) {
                batchFailed = true;
                break;
            }
            totalProcessedOk += out.recipeLearnedCount;
        }

        // Step 4: Verify equipped _Cores_ and in-session CerimCoreCurrency preservation on both frames
        // (always runs even on partial-batch failure, falling back to Verified backup if Predicted wasn't readable).
        int32_t afterCount = 0;
        int32_t heroLevel = 0;
        ActiveWorldContext postWorld{};
        const bool refreshed = RefreshCommandWorld(postWorld);
        const bool hadAfter = refreshed && ReadPurchasedCoresCount(postWorld, afterCount);
        if (refreshed) {
            if (compIds.level > 0) {
                const ComponentLoc lv = GetHeroComponentLoc(proc, postWorld.verEcs, compIds.level, kLevelComponentSize);
                if (lv.Valid()) {
                    proc.Read<int32_t>(lv.addr + kOffLevelValue, heroLevel);
                }
            }
            if (compIds.attribute > 0 && attrFieldResolved) {
                const FrameEcsCache* postFrames[2] = {&postWorld.verEcs, &postWorld.predEcs};
                bool restoredSlot = false;
                for (size_t fi = 0; fi < 2; ++fi) {
                    const ComponentLoc attr = GetHeroComponentLoc(proc, *postFrames[fi], compIds.attribute, minAttrCompStride);
                    if (!attr.Valid()) continue;
                    const AttrFrameBackup& coresBak = beforeBackup[fi].hasCores ? beforeBackup[fi] : beforeBackup[0];
                    if (coresBak.hasCores && offAttrCoresDyn >= 0) {
                        std::array<int64_t, kMaxLoadoutCores> curCores{};
                        if (proc.ReadBytes(attr.addr + static_cast<size_t>(offAttrCoresDyn), curCores.data(), sizeof(curCores))) {
                            bool needRestore = false;
                            for (size_t s = 0; s < kMaxLoadoutCores; ++s) {
                                if (coresBak.cores[s] != 0 && curCores[s] == 0) {
                                    curCores[s] = coresBak.cores[s];
                                    needRestore = true;
                                }
                            }
                            if (needRestore) {
                                WriteComponentField(proc, attr, static_cast<size_t>(offAttrCoresDyn), curCores);
                                restoredSlot = true;
                            }
                        }
                    }
                    const AttrFrameBackup& currBak = beforeBackup[fi].hasCurrency ? beforeBackup[fi] : beforeBackup[0];
                    if (currBak.hasCurrency) {
                        int32_t curCurrency = 0;
                        if (proc.Read<int32_t>(attr.addr + static_cast<size_t>(offAttrCerimCoreCurrency), curCurrency) &&
                            curCurrency != currBak.currency) {
                            WriteComponentField<int32_t>(proc, attr, static_cast<size_t>(offAttrCerimCoreCurrency), currBak.currency);
                        }
                    }
                }
                if (restoredSlot) {
                    AppendDiag("CORE", "WARN", L"ExecuteUnlockAllCerimCores: restored equipped _Cores_ slot cleared during unlock");
                }
            }
        }
        if (batchFailed) {
            PublishActionFeedback(false, Tr(
                L"核心一键解锁未完成，请确认已在游戏世界内",
                L"Unlock all Cerim Cores failed; ensure you are in-world"));
            return;
        }

        // Warn when unlocked shop core cost exceeds level-earned currency (GetCerimCoreCurrencyForLevel = max(0, level - 1)).
        const int32_t earnedForLevel = (heroLevel > 0) ? std::max(0, heroLevel - 1) : -1;
        std::wstring reloadWarn;
        if (earnedForLevel >= 0 && eligibleShopCostSum > earnedForLevel) {
            reloadWarn = IsEnglish()
                ? (L" [Note: shop core cost " + std::to_wstring(eligibleShopCostSum) +
                   L" > Lv" + std::to_wstring(heroLevel) + L" earned " + std::to_wstring(earnedForLevel) +
                   L"; currency recomputes to 0 on next reload until Lv" + std::to_wstring(eligibleShopCostSum + 1) + L"+]")
                : (L"（提示：商店核心总耗 " + std::to_wstring(eligibleShopCostSum) +
                   L" > 当前 " + std::to_wstring(heroLevel) + L" 级可获 " + std::to_wstring(earnedForLevel) +
                   L" 点，下次重载存档后货币将按等级重算为 0，升至 " + std::to_wstring(eligibleShopCostSum + 1) + L" 级后恢复余额）");
        }

        AppendDiag("CORE", "INFO",
                   L"UnlockAllCerimCores: total=" + std::to_wstring(totalFromGame) +
                   L" eligible=" + std::to_wstring(eligibleGuids.size()) +
                   L" (shop=" + std::to_wstring(eligibleShopCount) +
                   L" ichor=" + std::to_wstring(eligibleIchorCount) +
                   L" shopCost=" + std::to_wstring(eligibleShopCostSum) +
                   L") skipped=" + std::to_wstring(skippedCount));

        if (hadBefore && hadAfter && afterCount >= beforeCount) {
            const int32_t added = afterCount - beforeCount;
            if (added > 0) {
                PublishActionFeedback(true, (IsEnglish()
                    ? (L"Unlocked " + std::to_wstring(added) + L" safe Cerim Cores (" +
                       std::to_wstring(eligibleShopCount) + L" shop + " + std::to_wstring(eligibleIchorCount) +
                       L" ichor; " + std::to_wstring(skippedCount) + L" hidden/faction skipped; reopen Core UI)")
                    : (L"已安全解锁 " + std::to_wstring(added) + L" 个塞利姆核心（" +
                       std::to_wstring(eligibleShopCount) + L" 商店 + " + std::to_wstring(eligibleIchorCount) +
                       L" Boss脓液；跳过 " + std::to_wstring(skippedCount) + L" 个未发布/条件核心；重开核心界面生效）")) + reloadWarn);
            } else {
                PublishActionFeedback(true, (IsEnglish()
                    ? (L"All " + std::to_wstring(eligibleGuids.size()) + L" safe Cerim Cores are already unlocked")
                    : (L"全部 " + std::to_wstring(eligibleGuids.size()) + L" 个合法塞利姆核心均已解锁")) + reloadWarn);
            }
        } else {
            PublishActionFeedback(true, (IsEnglish()
                ? (L"Unlocked safe Cerim Cores (" + std::to_wstring(totalProcessedOk) + L"/" +
                   std::to_wstring(eligibleGuids.size()) + L" processed; reopen Core UI)")
                : (L"已安全解锁塞利姆核心（处理 " + std::to_wstring(totalProcessedOk) + L"/" +
                   std::to_wstring(eligibleGuids.size()) + L" 个；重开核心界面生效）")) + reloadWarn);
        }
    }

    void RestoreParryWindowTargets() {
        if (!proc.IsAttached() || !proc.IsProcessAlive()) {
            parryTargets.clear();
            parryTargetsResolved = false;
            parryAppliedMult = 1.0f;
            return;
        }
        for (const auto& tgt : parryTargets) {
            int64_t curStart = 0, curEnd = 0;
            if (proc.Read<int64_t>(tgt.startAddr, curStart) && curStart == tgt.origStart &&
                proc.Read<int64_t>(tgt.endAddr, curEnd) && curEnd != tgt.origEnd) {
                proc.Write<int64_t>(tgt.endAddr, tgt.origEnd);
            }
        }
        parryAppliedMult = 1.0f;
    }

    bool EnsureParryTargetsResolved(const ActiveWorldContext& world) {
        if (parryTargetsResolved) {
            return !parryTargets.empty();
        }
        const ULONGLONG now = GetTickCount64();
        if (lastParryResolveAttemptMs != 0 && now - lastParryResolveAttemptMs < 500) {
            return false;
        }
        lastParryResolveAttemptMs = now;
        if (!simBridgeInstalled || simTargets.fnFindAsset == 0 || simTargets.findAssetSlot == 0) {
            return false;
        }
        ResolveParryFieldOffsets();

        static constexpr int64_t kParryActionGuids[] = {
            892619491985787317LL,   // OffhandBowParry
            1005934511851352315LL,  // 2HPoleSlashingParry
            1918842452171573627LL,  // UnarmedParry
            1956619381356224791LL,  // oneHandSharedParry
            2429117898545971080LL,  // smallShieldParryData
            2460775646520287535LL,  // 2HSlashingParry
            2462412253510092238LL,  // heroSpearParry
            3045711165214716607LL,  // mediumShieldParryData
            3170660010771199391LL,  // greatShieldParryData
            3287772362593057235LL,  // heroTorchParryData
            3557510381876495013LL,  // 2HCrushingParry
            4402750680365504350LL,  // 2HDualPiercingParry
        };
        static constexpr int64_t kParryPluginGuid = 2649344157635976578LL; // heroParryPlayerControllerPlugin
        constexpr size_t kActionCount = std::size(kParryActionGuids);

        SimBridgeMailbox req{}, out{};
        req.op = kSimOpResolveAssets;
        req.count = static_cast<int32_t>(kActionCount + 1);
        std::memcpy(&req.heroEntity, &world.hero, sizeof(world.hero));
        for (size_t i = 0; i < kActionCount; ++i) {
            req.recipeGuids[i] = kParryActionGuids[i];
        }
        req.recipeGuids[kActionCount] = kParryPluginGuid;

        if (InvokeSimBridge(req, out, 1500) != SimInvokeStatus::Completed || out.resultCode != kSimResOk) {
            return false;
        }

        std::vector<ParryPatchTarget> found;
        constexpr int64_t kMaxValidFp = 60LL * 65536LL;
        for (size_t i = 0; i < kActionCount; ++i) {
            const uintptr_t actionObj = static_cast<uintptr_t>(out.recipeGuids[i]);
            if (!ProcessMemory::IsValidUserAddress(actionObj)) continue;
            uintptr_t timelineObj = 0;
            if (!proc.ReadPointer(actionObj + static_cast<size_t>(offParryTimelineData), timelineObj) ||
                !ProcessMemory::IsValidUserAddress(timelineObj)) continue;
            uintptr_t listObj = 0;
            if (!proc.ReadPointer(timelineObj + static_cast<size_t>(offTimelineSections), listObj) ||
                !ProcessMemory::IsValidUserAddress(listObj)) continue;
            int32_t count = 0;
            uintptr_t itemsArr = 0;
            if (!proc.ReadPointer(listObj + 0x10, itemsArr) ||
                !ProcessMemory::IsValidUserAddress(itemsArr) ||
                !proc.Read<int32_t>(listObj + 0x18, count) ||
                count <= 0 || count > 64) continue;
            int32_t arrLen = 0;
            if (!proc.Read<int32_t>(itemsArr + 0x18, arrLen) || arrLen <= 0) continue;
            const int32_t safeCount = std::min(count, std::min(arrLen, 64));
            for (int32_t j = 0; j < safeCount; ++j) {
                uintptr_t secObj = 0;
                if (!proc.ReadPointer(itemsArr + 0x20 + static_cast<size_t>(j) * 8, secObj) ||
                    !ProcessMemory::IsValidUserAddress(secObj)) continue;
                int32_t secId = 0;
                if (!proc.Read<int32_t>(secObj + static_cast<size_t>(offSectionId), secId) || secId != 13) continue;
                int64_t startFp = 0, endFp = 0;
                const uintptr_t startAddr = secObj + static_cast<size_t>(offSectionStart);
                const uintptr_t endAddr = secObj + static_cast<size_t>(offSectionEnd);
                if (proc.Read<int64_t>(startAddr, startFp) && proc.Read<int64_t>(endAddr, endFp) &&
                    startFp >= 0 && endFp > startFp && endFp < kMaxValidFp) {
                    found.push_back({startAddr, endAddr, startFp, endFp});
                }
            }
        }

        const uintptr_t pluginObj = static_cast<uintptr_t>(out.recipeGuids[kActionCount]);
        if (ProcessMemory::IsValidUserAddress(pluginObj)) {
            int64_t startFp = 0, endFp = 0;
            const uintptr_t startAddr = pluginObj + static_cast<size_t>(offParryPluginStart);
            const uintptr_t endAddr = pluginObj + static_cast<size_t>(offParryPluginEnd);
            if (proc.Read<int64_t>(startAddr, startFp) && proc.Read<int64_t>(endAddr, endFp) &&
                startFp >= 0 && endFp > startFp && endFp < kMaxValidFp) {
                found.push_back({startAddr, endAddr, startFp, endFp});
            }
        }

        if (found.empty()) {
            return false;
        }
        parryTargets = std::move(found);
        parryTargetsResolved = true;
        return true;
    }

    void ApplyParryWindowMultiplier(const ActiveWorldContext& world, bool isSolo) {
        const float requested = isSolo ? std::clamp(qolParryWindowMult.load(), 1.0f, 3.0f) : 1.0f;
        const float effective = (requested <= 1.005f) ? 1.0f : requested;

        if (effective <= 1.005f) {
            if (parryAppliedMult > 1.005f) {
                RestoreParryWindowTargets();
            }
            return;
        }

        if (!parryTargetsResolved && !EnsureParryTargetsResolved(world)) {
            return;
        }
        if (parryTargets.empty()) {
            return;
        }

        bool needsWrite = std::fabs(parryAppliedMult - effective) > 0.002f;
        if (!needsWrite) {
            const auto& first = parryTargets.front();
            const int64_t expected0 = first.origStart +
                static_cast<int64_t>(std::llround(static_cast<double>(first.origEnd - first.origStart) *
                                                  static_cast<double>(effective)));
            int64_t curEnd0 = 0;
            if (!proc.Read<int64_t>(first.endAddr, curEnd0) || curEnd0 != expected0) {
                needsWrite = true;
            }
        }
        if (!needsWrite) {
            return;
        }

        for (const auto& tgt : parryTargets) {
            int64_t curStart = 0;
            if (!proc.Read<int64_t>(tgt.startAddr, curStart) || curStart != tgt.origStart) {
                // Asset reloaded or moved; invalidate cache cleanly before rewriting.
                parryTargets.clear();
                parryTargetsResolved = false;
                parryAppliedMult = 1.0f;
                return;
            }
            const int64_t dur = tgt.origEnd - tgt.origStart;
            const int64_t newEnd = tgt.origStart +
                static_cast<int64_t>(std::llround(static_cast<double>(dur) * static_cast<double>(effective)));
            proc.Write<int64_t>(tgt.endAddr, newEnd);
        }
        parryAppliedMult = effective;
    }

    static constexpr uint64_t PackEntityKey(EntityRef e) noexcept {
        return (static_cast<uint64_t>(static_cast<uint32_t>(e.version)) << 32) |
               static_cast<uint32_t>(e.index);
    }

    bool IsWhitelistedStaticPickupObject(uintptr_t staticObj) {
        if (!ProcessMemory::IsValidUserAddress(staticObj) || clsStaticPickupStaticInstanceData == 0) {
            return false;
        }
        if (auto it = staticPickupWhitelistCache.find(staticObj); it != staticPickupWhitelistCache.end()) {
            return it->second;
        }
        bool allowed = false;
        uintptr_t klass = 0;
        if (proc.ReadPointer(staticObj, klass) && klass == clsStaticPickupStaticInstanceData) {
            uintptr_t sourcesArr = 0;
            const size_t sourcesOff = static_cast<size_t>(offStaticPickupLootSource + offLootSourceSources);
            if (proc.ReadPointer(staticObj + sourcesOff, sourcesArr) &&
                ProcessMemory::IsValidUserAddress(sourcesArr)) {
                uintptr_t bounds = 0;
                int32_t len = 0;
                if (proc.ReadPointer(sourcesArr + 0x10, bounds) && bounds == 0 &&
                    proc.Read<int32_t>(sourcesArr + 0x18, len) && len >= 1 && len <= 16) {
                    int64_t guids[16]{};
                    if (proc.ReadBytes(sourcesArr + kOffIl2CppArrData, guids, static_cast<size_t>(len) * sizeof(int64_t))) {
                        bool anyNonZero = false;
                        bool allWhitelisted = true;
                        for (int32_t i = 0; i < len; ++i) {
                            if (guids[i] == 0) continue;
                            anyNonZero = true;
                            if (!IsResourceLootSourceGuid(guids[i])) {
                                allWhitelisted = false;
                                break;
                            }
                        }
                        allowed = anyNonZero && allWhitelisted;
                    }
                }
            }
        }
        if (staticPickupWhitelistCache.size() > 65536) {
            staticPickupWhitelistCache.clear();
        }
        staticPickupWhitelistCache[staticObj] = allowed;
        return allowed;
    }

    void RestoreScaledPickupItems(const ActiveWorldContext* world = nullptr, bool preserveTracking = false) {
        if (scaledPickupItems.empty() && rolledWhileScaledPickups.empty()) {
            if (!preserveTracking) gatherPickupSuppressInitialTransition = false;
            return;
        }
        if (!proc.IsAttached() || !proc.IsProcessAlive()) {
            scaledPickupItems.clear();
            rolledWhileScaledPickups.clear();
            lastPickupAppliedMult = 1;
            lastPickupScaleScanMs = 0;
            gatherPickupSuppressInitialTransition = false;
            return;
        }
        const ActiveWorldContext* w = (world && world->verEcs.valid)
            ? world
            : (lastKnownWorld.verEcs.valid ? &lastKnownWorld : nullptr);
        if (w != nullptr && compIds.inventory > 0 && !scaledPickupItems.empty()) {
            InventoryTableView verTable{}, predTable{};
            const bool hasVerTable = verTable.Load(proc, w->verifiedFrame);
            const bool hasPredTable = w->predEcs.valid && w->predEcs.frame == w->predictedFrame &&
                                      predTable.Load(proc, w->predictedFrame);
            const int32_t minInvStride = offInvCompInventoryRefDyn + static_cast<int32_t>(sizeof(InventoryRef));
            std::vector<uint8_t> rawSlot;
            if (hasVerTable) {
                for (auto& kv : scaledPickupItems) {
                    ScaledPickupItem& rec = kv.second;
                    if (rec.lastCount == rec.origCount) continue;
                    bool verRestored = false;
                    const ComponentLoc verLoc = GetEntityComponentLoc(
                        proc, w->verEcs, rec.pickupEnt, compIds.inventory, minInvStride);
                    InventoryRef verRef{};
                    ResolvedInventory verInv{};
                    if (verLoc.Valid() &&
                        proc.Read<InventoryRef>(verLoc.addr + static_cast<size_t>(offInvCompInventoryRefDyn), verRef) &&
                        ResolveInventoryByRef(proc, verTable, verRef, verInv)) {
                        rawSlot.clear();
                        const uintptr_t verItemAddr = FindInventoryItemAddrByRef(
                            proc, itemLayout, verInv, rec.itemRef, &rawSlot);
                        if (verItemAddr != 0 && rawSlot.size() >= itemLayout.stride &&
                            rawSlot[kOffItemPendingDestroy] == 0 &&
                            ReadSlot<int64_t>(rawSlot.data(), kOffItemDataGuid) == rec.itemGuid &&
                            ReadSlot<uint16_t>(rawSlot.data(), kOffItemCount) == rec.lastCount) {
                            if (proc.Write<uint16_t>(verItemAddr + kOffItemCount, rec.origCount)) {
                                BumpInventoryDirtyVersion(proc, verInv, true);
                                verRestored = true;
                            }
                        }
                    }
                    if (hasPredTable) {
                        const ComponentLoc predLoc = GetEntityComponentLoc(
                            proc, w->predEcs, rec.pickupEnt, compIds.inventory, minInvStride);
                        InventoryRef predRef{};
                        ResolvedInventory predInv{};
                        if (predLoc.Valid() &&
                            proc.Read<InventoryRef>(predLoc.addr + static_cast<size_t>(offInvCompInventoryRefDyn), predRef) &&
                            ResolveInventoryByRef(proc, predTable, predRef, predInv)) {
                            rawSlot.clear();
                            const uintptr_t predItemAddr = FindInventoryItemAddrByRef(
                                proc, itemLayout, predInv, rec.itemRef, &rawSlot);
                            if (predItemAddr != 0 && rawSlot.size() >= itemLayout.stride &&
                                rawSlot[kOffItemPendingDestroy] == 0 &&
                                ReadSlot<int64_t>(rawSlot.data(), kOffItemDataGuid) == rec.itemGuid &&
                                ReadSlot<uint16_t>(rawSlot.data(), kOffItemCount) == rec.lastCount) {
                                if (proc.Write<uint16_t>(predItemAddr + kOffItemCount, rec.origCount)) {
                                    BumpInventoryDirtyVersion(proc, predInv, false);
                                }
                            }
                        }
                    }
                    if (preserveTracking && verRestored) {
                        rec.lastCount = rec.origCount;
                    }
                }
            }
        }
        if (!preserveTracking) {
            scaledPickupItems.clear();
            rolledWhileScaledPickups.clear();
            gatherPickupSuppressInitialTransition = false;
        }
        lastPickupAppliedMult = 1;
        lastPickupScaleScanMs = 0;
    }

    void ApplyStaticPickupScaling(
        const ActiveWorldContext& world,
        int32_t requested,
        bool forceScan,
        bool isInitialTransition) {
        if (requested <= 1 || !staticPickupOffsetsResolved || clsStaticPickupStaticInstanceData == 0 ||
            compIds.linkedEntity <= 0 || compIds.lootContainer <= 0 || compIds.inventory <= 0 ||
            !world.verEcs.valid || world.verEcs.frame != world.verifiedFrame) {
            return;
        }
        const ULONGLONG now = GetTickCount64();
        if (!forceScan && lastPickupScaleScanMs != 0 && now - lastPickupScaleScanMs < 250) {
            return;
        }
        lastPickupScaleScanMs = now;

        const auto& verEcs = world.verEcs;
        uintptr_t storage = 0, holder = 0;
        if (compIds.linkedEntity >= verEcs.ssLen ||
            !proc.ReadPointer(world.verifiedFrame + kOffFrameInstanceDataStorage, storage) ||
            !ProcessMemory::IsValidUserAddress(storage) ||
            !proc.ReadPointer(storage + kOffStorageLinkedEntityData, holder) ||
            !ReadManagedPointerList(proc, holder, gatherLinkedObjsBuf, 65536)) {
            return;
        }

        SparseSetReader lootContReader{}, verInvReader{}, predInvReader{}, respawnReader{};
        const int32_t minRollStride = offLootContainerRoll + static_cast<int32_t>(sizeof(int32_t));
        const int32_t minInvStride = offInvCompInventoryRefDyn + static_cast<int32_t>(sizeof(InventoryRef));
        if (!lootContReader.Load(proc, verEcs, compIds.lootContainer, minRollStride, true) ||
            !verInvReader.Load(proc, verEcs, compIds.inventory, minInvStride, true)) {
            return;
        }
        if (compIds.respawnableEntity > 0) {
            const int32_t minRespStride = std::max<int32_t>(
                offRespawnLastDespawnRealTime + static_cast<int32_t>(sizeof(int64_t)),
                offRespawnForcePending + 1);
            respawnReader.Load(proc, verEcs, compIds.respawnableEntity, minRespStride, true);
        }
        InventoryTableView verInvTable{}, predInvTable{};
        if (!verInvTable.Load(proc, world.verifiedFrame)) {
            return;
        }
        const bool hasPred = world.predEcs.valid && world.predEcs.frame == world.predictedFrame &&
                             predInvReader.Load(proc, world.predEcs, compIds.inventory, minInvStride, true) &&
                             predInvTable.Load(proc, world.predictedFrame);

        SparseSetRaw ss{};
        if (!proc.Read<SparseSetRaw>(
                verEcs.pSparseSets + static_cast<size_t>(compIds.linkedEntity) * kSparseSetStride, ss)) {
            return;
        }
        const int32_t minLinkedStride = offLinkedDataIndexDyn + static_cast<int32_t>(sizeof(int32_t));
        if (ss.componentId != compIds.linkedEntity || ss.componentStride < minLinkedStride || ss.componentStride > 4096 ||
            ss.denseBlockCapacity <= 0 || ss.denseBlockCapacity > 4096 || ss.denseBlockOffset < 0 ||
            ss.count <= 0 || ss.count > 262144 || ss.denseBlockArrayCount <= 0 || ss.denseBlockArrayCount > 8192 ||
            !ProcessMemory::IsValidUserAddress(static_cast<uintptr_t>(ss.denseBlockArray))) {
            return;
        }

        gatherLinkedBlkPtrsBuf.resize(static_cast<size_t>(ss.denseBlockArrayCount));
        if (!proc.ReadBytes(
                static_cast<uintptr_t>(ss.denseBlockArray),
                gatherLinkedBlkPtrsBuf.data(),
                gatherLinkedBlkPtrsBuf.size() * sizeof(uintptr_t))) {
            return;
        }

        std::unordered_set<uint64_t> seenActivePickupEnts;
        std::unordered_set<uint64_t> seenItemKeys;
        const size_t objCount = gatherLinkedObjsBuf.size();
        const uintptr_t* objData = gatherLinkedObjsBuf.data();
        const size_t stride = static_cast<size_t>(ss.componentStride);
        const size_t blockOff = static_cast<size_t>(ss.denseBlockOffset);
        std::vector<uint8_t> predRawSlot;

        int32_t remaining = ss.count;
        for (int32_t b = 0; b < ss.denseBlockArrayCount && remaining > 0; ++b) {
            const uintptr_t blk = gatherLinkedBlkPtrsBuf[static_cast<size_t>(b)];
            const int32_t slots = std::min<int32_t>(ss.denseBlockCapacity, remaining);
            remaining -= slots;
            if (!ProcessMemory::IsValidUserAddress(blk)) continue;
            const size_t entsBytes = static_cast<size_t>(slots) * sizeof(EntityRef);
            const size_t compsBytes = static_cast<size_t>(slots) * stride;
            size_t compOffsetInBuf = 0;
            if (blockOff >= entsBytes && blockOff <= entsBytes + 4096 && blockOff + compsBytes <= 262144) {
                gatherLinkedBlkRawBuf.resize(blockOff + compsBytes);
                if (!proc.ReadBytes(blk, gatherLinkedBlkRawBuf.data(), gatherLinkedBlkRawBuf.size())) continue;
                compOffsetInBuf = blockOff;
            } else {
                gatherLinkedBlkRawBuf.resize(entsBytes + compsBytes);
                if (!proc.ReadBytes(blk, gatherLinkedBlkRawBuf.data(), entsBytes) ||
                    !proc.ReadBytes(blk + blockOff, gatherLinkedBlkRawBuf.data() + entsBytes, compsBytes)) continue;
                compOffsetInBuf = entsBytes;
            }
            const uint8_t* rawBase = gatherLinkedBlkRawBuf.data();
            const uint8_t* compsBase = rawBase + compOffsetInBuf;
            for (int32_t s = 0; s < slots; ++s) {
                EntityRef ent{};
                std::memcpy(&ent, rawBase + static_cast<size_t>(s) * sizeof(EntityRef), sizeof(EntityRef));
                if (!ent.IsActive() || ent.index < 0 || ent.index >= verEcs.capacity) continue;
                const uint8_t* compData = compsBase + static_cast<size_t>(s) * stride;
                int32_t dataIdx = 0;
                std::memcpy(&dataIdx, compData + static_cast<size_t>(offLinkedDataIndexDyn), sizeof(dataIdx));
                if (dataIdx <= 0 || static_cast<size_t>(dataIdx) > objCount) continue;
                const uintptr_t staticObj = objData[static_cast<size_t>(dataIdx - 1)];
                if (!IsWhitelistedStaticPickupObject(staticObj)) continue;

                int32_t roll = 0;
                if (!lootContReader.ReadComp<int32_t>(proc, ent, static_cast<size_t>(offLootContainerRoll), roll)) {
                    continue;
                }
                const uint64_t entKey = PackEntityKey(ent);
                seenActivePickupEnts.insert(entKey);

                // Layer 2 of 3-layer double-scale guard: any pickup with Roll != 0 while requested > 1
                // has not rolled yet and will be scaled by LootSourceData.Amount when approached.
                if (roll != 0) {
                    rolledWhileScaledPickups.insert(entKey);
                    continue;
                }
                if (rolledWhileScaledPickups.count(entKey) != 0) {
                    continue;
                }

                // Respect respawn state: skip currently despawned / collected pickups.
                if (respawnReader.valid) {
                    int64_t lastDespawnRealTime = 0;
                    uint8_t forceRespawnPending = 0;
                    if (respawnReader.ReadComp<int64_t>(
                            proc, ent, static_cast<size_t>(offRespawnLastDespawnRealTime), lastDespawnRealTime) &&
                        respawnReader.ReadComp<uint8_t>(
                            proc, ent, static_cast<size_t>(offRespawnForcePending), forceRespawnPending)) {
                        if (lastDespawnRealTime != 0 || forceRespawnPending != 0) {
                            continue;
                        }
                    }
                }

                InventoryRef verInvRef{};
                ResolvedInventory verInv{};
                if (!verInvReader.ReadComp<InventoryRef>(
                        proc, ent, static_cast<size_t>(offInvCompInventoryRefDyn), verInvRef) ||
                    !ResolveInventoryByRef(proc, verInvTable, verInvRef, verInv) ||
                    verInv.count <= 0) {
                    continue;
                }

                ResolvedInventory predInv{};
                bool hasPredInv = false;
                if (hasPred) {
                    InventoryRef predInvRef{};
                    if (predInvReader.ReadComp<InventoryRef>(
                            proc, ent, static_cast<size_t>(offInvCompInventoryRefDyn), predInvRef) &&
                        ResolveInventoryByRef(proc, predInvTable, predInvRef, predInv)) {
                        hasPredInv = true;
                    }
                }

                gatherPickupSlotBuf.resize(static_cast<size_t>(verInv.count) * itemLayout.stride);
                if (!proc.ReadBytes(verInv.itemsPtr, gatherPickupSlotBuf.data(), gatherPickupSlotBuf.size())) {
                    continue;
                }

                bool verDirty = false;
                bool predDirty = false;
                for (int32_t i = 0; i < verInv.count; ++i) {
                    const uint8_t* slot = gatherPickupSlotBuf.data() + static_cast<size_t>(i) * itemLayout.stride;
                    if (slot[kOffItemPendingDestroy] != 0) continue;
                    const ItemRefHandle itemRef = ReadSlot<ItemRefHandle>(slot, kOffItemRef);
                    if (!itemRef.Valid()) continue;
                    const int64_t itemGuid = ReadSlot<int64_t>(slot, kOffItemDataGuid);
                    const uint16_t curCount = ReadSlot<uint16_t>(slot, kOffItemCount);
                    if (itemGuid == 0 || curCount == 0) continue;

                    const CatalogItem* cat = FindCatalogItemByGuid(itemGuid);
                    if (cat == nullptr || !IsItemStackable(cat, cat->cat)) continue;
                    const uint16_t maxAllowed = static_cast<uint16_t>(std::clamp<uint32_t>(cat->maxStack, 1u, 99u));

                    const uint64_t itemKey = PackItemRefKey(itemRef);
                    seenItemKeys.insert(itemKey);

                    auto it = scaledPickupItems.find(itemKey);
                    if (it == scaledPickupItems.end()) {
                        // Layer 3 of 3-layer double-scale guard: for newly encountered Roll==0 pickups
                        // after LootSourceData.Amount is already scaled (M > 1) or preserved across
                        // solo hero recreation / loading resume, only scale if curCount < M.
                        if (!isInitialTransition &&
                            (gatherLootAppliedMult > 1 || gatherPickupSuppressInitialTransition) &&
                            curCount >= static_cast<uint16_t>(requested)) {
                            continue;
                        }
                        auto [inserted, ok] = scaledPickupItems.emplace(
                            itemKey,
                            ScaledPickupItem{ent, itemRef, itemGuid, curCount, curCount, maxAllowed});
                        if (!ok) continue;
                        it = inserted;
                    } else {
                        if (it->second.pickupEnt != ent || it->second.itemGuid != itemGuid ||
                            (curCount != it->second.origCount && curCount != it->second.lastCount)) {
                            continue;
                        }
                    }

                    const uint16_t targetCount = static_cast<uint16_t>(std::clamp<int32_t>(
                        static_cast<int32_t>(it->second.origCount) * requested,
                        1,
                        static_cast<int32_t>(it->second.maxStack)));
                    const uintptr_t verItemAddr = verInv.itemsPtr + static_cast<size_t>(i) * itemLayout.stride;
                    if (curCount != targetCount) {
                        if (!proc.Write<uint16_t>(verItemAddr + kOffItemCount, targetCount)) {
                            continue;
                        }
                        it->second.lastCount = targetCount;
                        verDirty = true;
                    }
                    if (hasPredInv) {
                        predRawSlot.clear();
                        const uintptr_t predItemAddr = FindInventoryItemAddrByRef(
                            proc, itemLayout, predInv, itemRef, &predRawSlot);
                        if (predItemAddr != 0 && predRawSlot.size() >= itemLayout.stride &&
                            predRawSlot[kOffItemPendingDestroy] == 0 &&
                            ReadSlot<int64_t>(predRawSlot.data(), kOffItemDataGuid) == itemGuid) {
                            const uint16_t predCount = ReadSlot<uint16_t>(predRawSlot.data(), kOffItemCount);
                            if (predCount != targetCount &&
                                (predCount == it->second.origCount || predCount == curCount || predCount == it->second.lastCount)) {
                                if (proc.Write<uint16_t>(predItemAddr + kOffItemCount, targetCount)) {
                                    predDirty = true;
                                }
                            }
                        }
                    }
                }
                if (verDirty) BumpInventoryDirtyVersion(proc, verInv, true);
                if (predDirty) BumpInventoryDirtyVersion(proc, predInv, false);
            }
        }

        // Prune tracked items/entities that were collected or unloaded.
        for (auto it = scaledPickupItems.begin(); it != scaledPickupItems.end();) {
            if (seenItemKeys.count(it->first) == 0) it = scaledPickupItems.erase(it);
            else ++it;
        }
        for (auto it = rolledWhileScaledPickups.begin(); it != rolledWhileScaledPickups.end();) {
            if (seenActivePickupEnts.count(*it) == 0) it = rolledWhileScaledPickups.erase(it);
            else ++it;
        }
        lastPickupAppliedMult = requested;
    }

    void RestoreGatherLootAmountTargets() {
        if (!proc.IsAttached() || !proc.IsProcessAlive()) {
            gatherLootTargets.clear();
            gatherLootResolvedSourceGuids.clear();
            gatherLootSeenAmtAddrs.clear();
            gatherLootTargetsResolved = false;
            gatherLootAppliedMult = 1;
            gatherLootDriftCursor = 0;
            return;
        }
        struct IntPair { int32_t minVal; int32_t maxVal; };
        for (auto& tgt : gatherLootTargets) {
            IntPair cur{};
            if (proc.Read<IntPair>(tgt.amountAddr, cur) &&
                ((cur.minVal == tgt.lastMin && cur.maxVal == tgt.lastMax) ||
                 (cur.minVal == tgt.origMin && cur.maxVal == tgt.origMax))) {
                if (cur.minVal != tgt.origMin || cur.maxVal != tgt.origMax) {
                    const IntPair orig{tgt.origMin, tgt.origMax};
                    proc.Write<IntPair>(tgt.amountAddr, orig);
                }
                tgt.lastMin = tgt.origMin;
                tgt.lastMax = tgt.origMax;
            }
        }
        gatherLootAppliedMult = 1;
    }

    void RestoreGatherDropTargets(const ActiveWorldContext* world = nullptr, bool preserveTracking = false) {
        RestoreScaledPickupItems(world, preserveTracking);
        RestoreGatherLootAmountTargets();
    }

    bool EnsureGatherLootTargetsResolved(const ActiveWorldContext& world) {
        if (gatherLootTargetsResolved) {
            return !gatherLootTargets.empty();
        }
        const ULONGLONG now = GetTickCount64();
        const ULONGLONG retryIntervalMs = gatherLootTargets.empty() ? 500ULL : 2000ULL;
        if (lastGatherLootResolveAttemptMs != 0 && now - lastGatherLootResolveAttemptMs < retryIntervalMs) {
            return !gatherLootTargets.empty();
        }
        lastGatherLootResolveAttemptMs = now;
        if (!simBridgeInstalled || simTargets.fnFindAsset == 0 || simTargets.findAssetSlot == 0) {
            if (!gatherLootResolveWarned) {
                gatherLootResolveWarned = true;
                AppendDiag("GATHER", "WARN",
                           L"EnsureGatherLootTargetsResolved: SimBridge/FindAsset not ready (installed=" +
                           std::to_wstring(simBridgeInstalled ? 1 : 0) + L")");
            }
            return !gatherLootTargets.empty();
        }
        if (!ResolveGatherLootFieldOffsets()) {
            return !gatherLootTargets.empty();
        }

        std::vector<int64_t> pendingGuids;
        pendingGuids.reserve(kResourceLootSourceCount);
        for (size_t i = 0; i < kResourceLootSourceCount; ++i) {
            const int64_t g = kResourceLootSources[i].guid;
            if (gatherLootResolvedSourceGuids.count(g) == 0) {
                pendingGuids.push_back(g);
            }
        }
        if (pendingGuids.empty()) {
            gatherLootTargetsResolved = true;
            return !gatherLootTargets.empty();
        }

        std::vector<std::pair<int64_t, uintptr_t>> newlyResolvedSources;
        newlyResolvedSources.reserve(pendingGuids.size());
        for (size_t offset = 0; offset < pendingGuids.size(); offset += kSimBridgeMaxRecipeBatch) {
            const size_t chunk = std::min<size_t>(kSimBridgeMaxRecipeBatch, pendingGuids.size() - offset);
            SimBridgeMailbox req{}, out{};
            req.op = kSimOpResolveAssets;
            req.count = static_cast<int32_t>(chunk);
            std::memcpy(&req.heroEntity, &world.hero, sizeof(world.hero));
            for (size_t i = 0; i < chunk; ++i) {
                req.recipeGuids[i] = pendingGuids[offset + i];
            }
            const SimInvokeStatus st = InvokeSimBridge(req, out, 1500);
            if (st != SimInvokeStatus::Completed || out.resultCode != kSimResOk) {
                if (!gatherLootResolveWarned) {
                    gatherLootResolveWarned = true;
                    AppendDiag("GATHER", "WARN",
                               L"EnsureGatherLootTargetsResolved: kSimOpResolveAssets failed (status=" +
                               std::to_wstring(static_cast<int>(st)) +
                               L", res=" + std::to_wstring(out.resultCode) + L")");
                }
                return !gatherLootTargets.empty();
            }
            for (size_t i = 0; i < chunk; ++i) {
                const uintptr_t ptr = static_cast<uintptr_t>(out.recipeGuids[i]);
                if (ProcessMemory::IsValidUserAddress(ptr)) {
                    newlyResolvedSources.emplace_back(pendingGuids[offset + i], ptr);
                }
            }
        }

        struct IntPair { int32_t minVal; int32_t maxVal; };
        std::vector<uintptr_t> entries, weightLoots;
        size_t addedTargets = 0;

        for (const auto& [srcGuid, lsObj] : newlyResolvedSources) {
            uintptr_t entriesContainer = 0;
            if (!proc.ReadPointer(lsObj + static_cast<size_t>(offLootSourceEntries), entriesContainer) ||
                !ReadManagedRefListOrArray(entriesContainer, entries, 256)) {
                continue;
            }
            gatherLootResolvedSourceGuids.insert(srcGuid);
            for (uintptr_t leObj : entries) {
                if (!ProcessMemory::IsValidUserAddress(leObj)) continue;
                uintptr_t lootsContainer = 0;
                if (!proc.ReadPointer(leObj + static_cast<size_t>(offLootEntryLoots), lootsContainer) ||
                    !ReadManagedRefListOrArray(lootsContainer, weightLoots, 256)) {
                    continue;
                }
                for (uintptr_t wlObj : weightLoots) {
                    if (!ProcessMemory::IsValidUserAddress(wlObj)) continue;
                    uintptr_t lpObj = 0;
                    if (!proc.ReadPointer(wlObj + static_cast<size_t>(offWeightLoot), lpObj) ||
                        !ProcessMemory::IsValidUserAddress(lpObj)) {
                        continue;
                    }
                    // Fail-closed whitelist: ONLY SpecificItemLoot (known stackable catalog item),
                    // FilteredItemLoot (stackable LootItemFilter), and GoldLoot are eligible.
                    uintptr_t lpClass = 0;
                    if (!proc.ReadPointer(lpObj, lpClass) || lpClass == 0) {
                        continue;
                    }
                    if (lpClass == clsSpecificItemLoot) {
                        int64_t itemGuid = 0;
                        if (!proc.Read<int64_t>(lpObj + static_cast<size_t>(offSpecificLootItem), itemGuid) || itemGuid == 0) {
                            continue;
                        }
                        const CatalogItem* catItem = FindCatalogItemByGuid(itemGuid);
                        if (catItem == nullptr || !IsItemStackable(catItem, catItem->cat)) {
                            continue;
                        }
                    } else if (lpClass == clsFilteredItemLoot) {
                        int32_t filterVal = 0;
                        if (!proc.Read<int32_t>(lpObj + static_cast<size_t>(offFilteredLootFilter), filterVal) ||
                            !IsStackableGatherLootFilter(filterVal)) {
                            continue;
                        }
                    } else if (lpClass == clsGoldLoot) {
                        // Gold drops are always stackable currency.
                    } else {
                        continue;
                    }
                    const uintptr_t amtAddr = lpObj + static_cast<size_t>(offLootProviderAmount);
                    if (!gatherLootSeenAmtAddrs.insert(amtAddr).second) {
                        continue;
                    }
                    IntPair amt{};
                    if (proc.Read<IntPair>(amtAddr, amt) &&
                        amt.minVal >= 1 && amt.maxVal >= amt.minVal && amt.maxVal <= 999) {
                        gatherLootTargets.push_back({amtAddr, amt.minVal, amt.maxVal, amt.minVal, amt.maxVal});
                        ++addedTargets;
                    }
                }
            }
        }

        if (gatherLootResolvedSourceGuids.size() >= kResourceLootSourceCount) {
            gatherLootTargetsResolved = true;
        }

        if (addedTargets > 0) {
            gatherLootResolveWarned = false;
            AppendDiag("GATHER", "INFO",
                       L"GatherLootTargets resolved: +" + std::to_wstring(addedTargets) +
                       L" (total " + std::to_wstring(gatherLootTargets.size()) +
                       L" stackable providers across " + std::to_wstring(gatherLootResolvedSourceGuids.size()) +
                       L"/" + std::to_wstring(kResourceLootSourceCount) + L" resource LootSources)");
        } else if (gatherLootTargets.empty() && !gatherLootResolveWarned) {
            gatherLootResolveWarned = true;
            AppendDiag("GATHER", "WARN",
                       L"EnsureGatherLootTargetsResolved: 0 stackable providers found (resolvedSources=" +
                       std::to_wstring(gatherLootResolvedSourceGuids.size()) +
                       L"/" + std::to_wstring(kResourceLootSourceCount) + L")");
        }
        return !gatherLootTargets.empty();
    }

    void ApplyGatherDropMultiplier(const ActiveWorldContext& world, bool isSolo) {
        const int32_t requested = isSolo
            ? std::clamp(qolGatherDropMult.load(), kMinGatherDropMultiplier, kMaxGatherDropMultiplier)
            : 1;
        if (requested <= 1) {
            if (gatherLootAppliedMult > 1 || !scaledPickupItems.empty() || !rolledWhileScaledPickups.empty() ||
                gatherPickupSuppressInitialTransition) {
                RestoreGatherDropTargets(&world);
            }
            return;
        }

        // Layer 1 of 3-layer double-scale guard: on genuine 1 -> M transition, snapshot/scale existing
        // Roll==0 StaticPickup containers BEFORE patching LootSourceData.Amount. Do not treat solo
        // hero recreation or loading-pause resume as a fresh 1 -> M transition.
        const bool isInitialTransition = (gatherLootAppliedMult <= 1) && !gatherPickupSuppressInitialTransition;
        const bool forcePickupScan = (requested != lastPickupAppliedMult);
        ApplyStaticPickupScaling(world, requested, forcePickupScan, isInitialTransition);

        const size_t prevTargetCount = gatherLootTargets.size();
        if (!gatherLootTargetsResolved && !EnsureGatherLootTargetsResolved(world)) {
            return;
        }
        if (gatherLootTargets.empty()) {
            return;
        }

        struct IntPair { int32_t minVal; int32_t maxVal; };
        bool needsWrite = (gatherLootAppliedMult != requested) || (gatherLootTargets.size() != prevTargetCount);
        if (!needsWrite) {
            // Rolling drift detection across ALL targets (32/tick -> sweeps ~860 targets every ~430ms at 60Hz).
            const size_t total = gatherLootTargets.size();
            const size_t batch = std::min<size_t>(total, 32u);
            if (gatherLootDriftCursor >= total) gatherLootDriftCursor = 0;
            for (size_t k = 0; k < batch; ++k) {
                const size_t idx = (gatherLootDriftCursor + k) % total;
                const auto& tgt = gatherLootTargets[idx];
                IntPair cur{};
                if (!proc.Read<IntPair>(tgt.amountAddr, cur) ||
                    cur.minVal != tgt.lastMin || cur.maxVal != tgt.lastMax) {
                    needsWrite = true;
                    break;
                }
            }
            gatherLootDriftCursor = (gatherLootDriftCursor + batch) % total;
        }
        if (!needsWrite) {
            return;
        }

        // Pass 1 (read-only validation): verify EVERY target matches orig or lastWritten before mutating any.
        std::vector<IntPair> currentVals(gatherLootTargets.size());
        for (size_t i = 0; i < gatherLootTargets.size(); ++i) {
            const auto& tgt = gatherLootTargets[i];
            IntPair cur{};
            if (!proc.Read<IntPair>(tgt.amountAddr, cur) ||
                !((cur.minVal == tgt.origMin && cur.maxVal == tgt.origMax) ||
                  (cur.minVal == tgt.lastMin && cur.maxVal == tgt.lastMax))) {
                // Asset reloaded or moved; restore any previously scaled siblings and invalidate cache cleanly.
                if (gatherLootAppliedMult > 1) {
                    RestoreGatherLootAmountTargets();
                }
                gatherLootTargets.clear();
                gatherLootResolvedSourceGuids.clear();
                gatherLootSeenAmtAddrs.clear();
                gatherLootTargetsResolved = false;
                gatherLootAppliedMult = 1;
                gatherLootDriftCursor = 0;
                return;
            }
            currentVals[i] = cur;
        }

        // Pass 2 (apply with full rollback on mid-loop write failure):
        for (size_t i = 0; i < gatherLootTargets.size(); ++i) {
            auto& tgt = gatherLootTargets[i];
            const int32_t newMin = std::clamp(tgt.origMin * requested, 1, 99);
            const int32_t newMax = std::clamp(std::max(newMin, tgt.origMax * requested), 1, 99);
            if (currentVals[i].minVal != newMin || currentVals[i].maxVal != newMax) {
                const IntPair scaled{newMin, newMax};
                if (!proc.Write<IntPair>(tgt.amountAddr, scaled)) {
                    for (size_t j = 0; j < i; ++j) {
                        const IntPair orig{gatherLootTargets[j].origMin, gatherLootTargets[j].origMax};
                        proc.Write<IntPair>(gatherLootTargets[j].amountAddr, orig);
                        gatherLootTargets[j].lastMin = gatherLootTargets[j].origMin;
                        gatherLootTargets[j].lastMax = gatherLootTargets[j].origMax;
                    }
                    for (size_t j = i + 1; j < gatherLootTargets.size(); ++j) {
                        if (currentVals[j].minVal != gatherLootTargets[j].origMin ||
                            currentVals[j].maxVal != gatherLootTargets[j].origMax) {
                            const IntPair orig{gatherLootTargets[j].origMin, gatherLootTargets[j].origMax};
                            proc.Write<IntPair>(gatherLootTargets[j].amountAddr, orig);
                            gatherLootTargets[j].lastMin = gatherLootTargets[j].origMin;
                            gatherLootTargets[j].lastMax = gatherLootTargets[j].origMax;
                        }
                    }
                    gatherLootTargets.clear();
                    gatherLootResolvedSourceGuids.clear();
                    gatherLootSeenAmtAddrs.clear();
                    gatherLootTargetsResolved = false;
                    gatherLootAppliedMult = 1;
                    gatherLootDriftCursor = 0;
                    return;
                }
            }
            tgt.lastMin = newMin;
            tgt.lastMax = newMax;
        }
        gatherLootAppliedMult = requested;
    }

    void ExecuteSetTimeOfDayHour(const ActiveWorldContext& world, float targetHour) {
        if (!CanEditRealmWorld(world)) {
            PublishActionFeedback(false, Tr(
                L"仅限单人本地王国修改时间",
                L"Time-of-day edits are restricted to solo local realms"));
            return;
        }
        const float clampedHour = std::clamp(targetHour, 0.0f, 23.999f);
        uintptr_t verGlobals = 0, predGlobals = 0;
        if (!proc.ReadPointer(world.verifiedFrame + kOffFrameGlobals, verGlobals) ||
            !ProcessMemory::IsValidUserAddress(verGlobals) ||
            !proc.ReadPointer(world.predictedFrame + kOffFrameGlobals, predGlobals) ||
            !ProcessMemory::IsValidUserAddress(predGlobals)) {
            PublishActionFeedback(false, Tr(L"无法读取 _globals_ 时钟", L"Failed to read _globals_ clock"));
            return;
        }
        int64_t curBase = 0;
        if (!proc.Read<int64_t>(verGlobals + kOffGlobalsPersistentClock + kOffClockGameTimeBase, curBase)) {
            PublishActionFeedback(false, Tr(L"读取当前游戏时间失败", L"Failed to read current GameTimeBase"));
            return;
        }
        const int64_t dayIndex = (curBase >= 0) ? (curBase / kDotNetTicksPerDay) : 0;
        const int64_t newBase = dayIndex * kDotNetTicksPerDay +
            static_cast<int64_t>(std::llround(static_cast<double>(clampedHour) * static_cast<double>(kDotNetTicksPerHour)));
        int32_t verFrameNum = 0, predFrameNum = 0;
        proc.Read<int32_t>(world.verifiedFrame + kOffFrameNumber, verFrameNum);
        proc.Read<int32_t>(world.predictedFrame + kOffFrameNumber, predFrameNum);
        const bool okVer =
            proc.Write<int64_t>(verGlobals + kOffGlobalsPersistentClock + kOffClockGameTimeBase, newBase) &&
            proc.Write<int32_t>(verGlobals + kOffGlobalsPersistentClock + kOffClockGameTimeBaseFrame, verFrameNum);
        const bool okPred =
            proc.Write<int64_t>(predGlobals + kOffGlobalsPersistentClock + kOffClockGameTimeBase, newBase) &&
            proc.Write<int32_t>(predGlobals + kOffGlobalsPersistentClock + kOffClockGameTimeBaseFrame, predFrameNum);
        if (okVer && okPred) {
            std::wstring pZh, pEn;
            ClassifyTimePhase(clampedHour, pZh, pEn);
            const int hh = static_cast<int>(clampedHour);
            const int mm = static_cast<int>((clampedHour - static_cast<float>(hh)) * 60.0f);
            wchar_t buf[32]{};
            std::swprintf(buf, 32, L"%02d:%02d", hh, mm);
            PublishActionFeedback(true, IsEnglish()
                ? (L"Time set to " + std::wstring(buf) + L" (" + pEn + L")")
                : (L"已将世界时间设为 " + std::wstring(buf) + L" (" + pZh + L")"));
        } else {
            PublishActionFeedback(false, Tr(L"写入世界时间失败", L"Failed to write time-of-day"));
        }
    }

    void ExecuteSetClockPaused(const ActiveWorldContext& world, bool paused) {
        if (!CanEditRealmWorld(world)) {
            PublishActionFeedback(false, Tr(
                L"仅限单人本地王国暂停/恢复时钟",
                L"Clock pause/resume is restricted to solo local realms"));
            return;
        }
        uintptr_t verGlobals = 0, predGlobals = 0;
        if (!proc.ReadPointer(world.verifiedFrame + kOffFrameGlobals, verGlobals) ||
            !ProcessMemory::IsValidUserAddress(verGlobals) ||
            !proc.ReadPointer(world.predictedFrame + kOffFrameGlobals, predGlobals) ||
            !ProcessMemory::IsValidUserAddress(predGlobals)) {
            PublishActionFeedback(false, Tr(L"无法读取 _globals_ 时钟", L"Failed to read _globals_ clock"));
            return;
        }
        const uint8_t v = paused ? 1u : 0u;
        const bool okVer = proc.Write<uint8_t>(verGlobals + kOffGlobalsPersistentClock + kOffClockIsPaused, v);
        const bool okPred = proc.Write<uint8_t>(predGlobals + kOffGlobalsPersistentClock + kOffClockIsPaused, v);
        if (okVer && okPred) {
            PublishActionFeedback(true, paused
                ? Tr(L"已冻结王国时钟", L"Realm clock paused")
                : Tr(L"已恢复王国时钟流动", L"Realm clock resumed"));
        } else {
            PublishActionFeedback(false, Tr(L"写入时钟状态失败", L"Failed to update clock pause state"));
        }
    }

    void ExecuteSetWeather(const ActiveWorldContext& world, const WeatherSnapshot& target) {
        if (!CanEditRealmWorld(world)) {
            PublishActionFeedback(false, Tr(
                L"仅限单人本地王国修改天气",
                L"Weather edits are restricted to solo local realms"));
            return;
        }
        uintptr_t verGlobals = 0, predGlobals = 0;
        if (!proc.ReadPointer(world.verifiedFrame + kOffFrameGlobals, verGlobals) ||
            !ProcessMemory::IsValidUserAddress(verGlobals) ||
            !proc.ReadPointer(world.predictedFrame + kOffFrameGlobals, predGlobals) ||
            !ProcessMemory::IsValidUserAddress(predGlobals)) {
            PublishActionFeedback(false, Tr(L"无法读取天气系统状态", L"Failed to read weather state"));
            return;
        }
        const int32_t snap[8] = {
            FloatToQ16(target.cloudCover),
            FloatToQ16(target.fogginess),
            FloatToQ16(target.plagued),
            FloatToQ16(target.precipitation),
            FloatToQ16(target.temperature),
            FloatToQ16(target.thunderness),
            FloatToQ16(target.windDirection),
            FloatToQ16(target.windStrength),
        };
        const uint8_t dyn = target.dynamicEnabled ? 1u : 0u;
        const bool okVer =
            proc.Write<uint8_t>(verGlobals + kOffGlobalsWeatherState + kOffWeatherEnabled, dyn) &&
            (target.dynamicEnabled || proc.WriteBytes(verGlobals + kOffGlobalsWeatherState + kOffWeatherSnapshot, snap, sizeof(snap)));
        const bool okPred =
            proc.Write<uint8_t>(predGlobals + kOffGlobalsWeatherState + kOffWeatherEnabled, dyn) &&
            (target.dynamicEnabled || proc.WriteBytes(predGlobals + kOffGlobalsWeatherState + kOffWeatherSnapshot, snap, sizeof(snap)));
        if (okVer && okPred) {
            const auto label = WeatherConditionLabel(ClassifyWeatherPreset(target));
            PublishActionFeedback(true, target.dynamicEnabled
                ? Tr(L"已恢复动态天气系统", L"Dynamic weather resumed")
                : (IsEnglish() ? std::wstring(L"Weather locked: ") + label.en : std::wstring(L"已锁定天气：") + label.zh));
        } else {
            PublishActionFeedback(false, Tr(L"写入天气状态失败", L"Failed to update weather state"));
        }
    }

    void ExecuteSetWeatherEnabled(const ActiveWorldContext& world, bool enabled) {
        if (!CanEditRealmWorld(world)) {
            PublishActionFeedback(false, Tr(
                L"仅限单人本地王国开关动态天气",
                L"Dynamic weather toggle is restricted to solo local realms"));
            return;
        }
        uintptr_t verGlobals = 0, predGlobals = 0;
        if (!proc.ReadPointer(world.verifiedFrame + kOffFrameGlobals, verGlobals) ||
            !ProcessMemory::IsValidUserAddress(verGlobals) ||
            !proc.ReadPointer(world.predictedFrame + kOffFrameGlobals, predGlobals) ||
            !ProcessMemory::IsValidUserAddress(predGlobals)) {
            return;
        }
        const uint8_t v = enabled ? 1u : 0u;
        const bool okVer = proc.Write<uint8_t>(verGlobals + kOffGlobalsWeatherState + kOffWeatherEnabled, v);
        const bool okPred = proc.Write<uint8_t>(predGlobals + kOffGlobalsWeatherState + kOffWeatherEnabled, v);
        if (okVer && okPred) {
            PublishActionFeedback(true, enabled
                ? Tr(L"已开启自动动态天气", L"Dynamic weather enabled")
                : Tr(L"已冻结当前天气", L"Weather frozen"));
        }
    }

    ShortcutStaticKind ClassifyStaticObject(uintptr_t staticObj, bool useObjCache = true) {
        if (!ProcessMemory::IsValidUserAddress(staticObj)) {
            return ShortcutStaticKind::Other;
        }
        if (useObjCache) {
            if (auto oit = staticObjKindCache.find(staticObj); oit != staticObjKindCache.end()) {
                return oit->second;
            }
        }
        uintptr_t klass = 0;
        if (!proc.ReadPointer(staticObj, klass) || !ProcessMemory::IsValidUserAddress(klass)) {
            return ShortcutStaticKind::Other;
        }
        ShortcutStaticKind kind = ShortcutStaticKind::Other;
        bool classified = false;
        if (auto it = staticClassKindCache.find(klass); it != staticClassKindCache.end()) {
            kind = it->second;
            classified = true;
        } else {
            uintptr_t namePtr = 0;
            std::string clsName;
            if (proc.ReadPointer(klass + 0x10, namePtr) && proc.ReadCString(namePtr, clsName, 96)) {
                if (clsName == "LadderStaticInstanceData") {
                    kind = ShortcutStaticKind::Ladder;
                } else if (clsName == "DoorStaticInstanceData") {
                    kind = ShortcutStaticKind::Door;
                } else if (clsName == "LeverStaticInstanceData") {
                    kind = ShortcutStaticKind::Lever;
                } else if (clsName == "PushCogStaticInstanceData") {
                    kind = ShortcutStaticKind::PushCog;
                } else if (clsName == "MovingPlatformStaticInstanceData") {
                    kind = ShortcutStaticKind::MovingPlatform;
                } else if (clsName == "PuzzleStaticInstanceData") {
                    kind = ShortcutStaticKind::Puzzle;
                }
                staticClassKindCache[klass] = kind;
                classified = true;
            }
        }
        if (useObjCache && classified) {
            if (staticObjKindCache.size() > 65536) {
                staticObjKindCache.clear();
            }
            staticObjKindCache[staticObj] = kind;
        }
        return kind;
    }

    static constexpr bool IsRadarShortcutStaticKind(ShortcutStaticKind kind) noexcept {
        return kind == ShortcutStaticKind::Ladder ||
               kind == ShortcutStaticKind::Door ||
               kind == ShortcutStaticKind::Lever ||
               kind == ShortcutStaticKind::PushCog;
    }

    struct ShortcutTarget {
        int32_t guid;
        EntityRef ent;
        uintptr_t object;
        ShortcutStaticKind kind;
        int32_t dataIndex;
        bool open = false;
    };

    struct ShortcutIndex {
        uintptr_t storage = 0;
        SparseSetReader instances, platforms;
        std::unordered_map<int32_t, ShortcutTarget> targets;
        std::vector<int32_t> radarGuids;
    };

    // Build the same live index for display and for execution. A command never
    // trusts a client-supplied kind, reuse flag, or a cached radar observation.
    bool LoadShortcutIndex(const ActiveWorldContext& world, ShortcutIndex& index, bool cacheBlocks = false) {
        const auto& ecs = world.verEcs;
        // Keep object-level classification cache synchronized whenever class cache is reset (e.g., world change or tests).
        if (staticClassKindCache.empty()) {
            staticObjKindCache.clear();
        }
        uintptr_t storage = 0, holder = 0;
        if (!compIds.ShortcutsValid() || compIds.linkedEntity >= ecs.ssLen ||
            !proc.ReadPointer(world.verifiedFrame + kOffFrameInstanceDataStorage, storage) ||
            !ProcessMemory::IsValidUserAddress(storage) ||
            !proc.ReadPointer(storage + kOffStorageLinkedEntityData, holder) ||
            !ReadManagedPointerList(proc, holder, shortcutLinkedObjsBuf, 65536) ||
            !index.instances.Load(proc, ecs, compIds.entityInstData128, kEntityInstData128Size, cacheBlocks)) {
            return false;
        }
        index.storage = storage;
        index.platforms.Load(proc, ecs, compIds.movingPlatformComp, 0x20, cacheBlocks);

        // Scan the linked components once, including actuators that have no radar row.
        SparseSetRaw ss{};
        if (!proc.Read<SparseSetRaw>(
                ecs.pSparseSets + static_cast<size_t>(compIds.linkedEntity) * kSparseSetStride, ss)) {
            return false;
        }
        if (ss.componentId != compIds.linkedEntity || ss.componentStride < 0x0C || ss.componentStride > 4096 ||
            ss.denseBlockCapacity <= 0 || ss.denseBlockCapacity > 4096 || ss.denseBlockOffset < 0 ||
            ss.count <= 0 || ss.count > 262144 || ss.denseBlockArrayCount <= 0 || ss.denseBlockArrayCount > 8192 ||
            !ProcessMemory::IsValidUserAddress(static_cast<uintptr_t>(ss.denseBlockArray))) {
            return false;
        }

        shortcutBlockPtrsBuf.resize(static_cast<size_t>(ss.denseBlockArrayCount));
        if (!proc.ReadBytes(
                static_cast<uintptr_t>(ss.denseBlockArray),
                shortcutBlockPtrsBuf.data(),
                shortcutBlockPtrsBuf.size() * sizeof(uintptr_t))) {
            return false;
        }

        index.targets.reserve(static_cast<size_t>(ss.count));
        index.radarGuids.reserve(256);

        const size_t objCount = shortcutLinkedObjsBuf.size();
        const uintptr_t* objData = shortcutLinkedObjsBuf.data();
        const size_t stride = static_cast<size_t>(ss.componentStride);
        const size_t blockOff = static_cast<size_t>(ss.denseBlockOffset);

        int32_t remaining = ss.count;
        for (int32_t b = 0; b < ss.denseBlockArrayCount && remaining > 0; ++b) {
            const uintptr_t blk = shortcutBlockPtrsBuf[static_cast<size_t>(b)];
            const int32_t slots = std::min<int32_t>(ss.denseBlockCapacity, remaining);
            remaining -= slots;
            if (!ProcessMemory::IsValidUserAddress(blk)) {
                return false;
            }
            const size_t entsBytes = static_cast<size_t>(slots) * sizeof(EntityRef);
            const size_t compsBytes = static_cast<size_t>(slots) * stride;
            size_t compOffsetInBuf = 0;
            if (blockOff >= entsBytes && blockOff <= entsBytes + 4096 && blockOff + compsBytes <= 262144) {
                shortcutBlockRawBuf.resize(blockOff + compsBytes);
                if (!proc.ReadBytes(blk, shortcutBlockRawBuf.data(), shortcutBlockRawBuf.size())) {
                    return false;
                }
                compOffsetInBuf = blockOff;
            } else {
                shortcutBlockRawBuf.resize(entsBytes + compsBytes);
                if (!proc.ReadBytes(blk, shortcutBlockRawBuf.data(), entsBytes) ||
                    !proc.ReadBytes(blk + blockOff, shortcutBlockRawBuf.data() + entsBytes, compsBytes)) {
                    return false;
                }
                compOffsetInBuf = entsBytes;
            }
            const uint8_t* rawBase = shortcutBlockRawBuf.data();
            const uint8_t* compsBase = rawBase + compOffsetInBuf;
            for (int32_t s = 0; s < slots; ++s) {
                EntityRef ent{};
                std::memcpy(&ent, rawBase + static_cast<size_t>(s) * sizeof(EntityRef), sizeof(EntityRef));
                if (!ent.IsActive() || ent.index >= ecs.capacity) continue;
                const uint8_t* data = compsBase + static_cast<size_t>(s) * stride;
                int64_t id = 0;
                int32_t idx = 0;
                std::memcpy(&id, data + kOffLinkedCompId, sizeof(id));
                std::memcpy(&idx, data + kOffLinkedCompDataIndex, sizeof(idx));
                if (!id || id != static_cast<int32_t>(id) || idx <= 0 ||
                    static_cast<size_t>(idx) > objCount) continue;
                const uintptr_t object = objData[static_cast<size_t>(idx - 1)];
                const auto guid = static_cast<int32_t>(id);
                const ShortcutStaticKind kind = ClassifyStaticObject(object, true);
                const ShortcutTarget target{guid, ent, object, kind, idx};
                auto [it, unique] = index.targets.emplace(guid, target);
                // A GUID-only native call cannot disambiguate two live instances.
                if (!unique) {
                    it->second.kind = ShortcutStaticKind::Other;
                } else if (IsRadarShortcutStaticKind(kind)) {
                    index.radarGuids.push_back(guid);
                }
            }
        }
        return remaining == 0;
    }

    struct ShortcutState {
        ShortcutSnapshot row;
        bool startsOpen = false;
        bool needsReset = false;
        uint32_t leverState = 0;
        uint8_t completed = 0;
        std::vector<ShortcutTarget> linked;
    };

    bool ReadLinkedTarget(const ShortcutIndex& index, ShortcutTarget& link, bool startsOpen) {
        if (link.kind == ShortcutStaticKind::MovingPlatform) {
            int32_t position = -1;
            if (!index.platforms.ReadComp(proc, link.ent, kOffMovingPlatformState, position) ||
                position < 0 || position > 1) return false;
            link.open = position == (startsOpen ? 0 : 1);
        } else if (link.kind == ShortcutStaticKind::Door || link.kind == ShortcutStaticKind::Ladder) {
            size_t offset = kOffDoorInstIsOpen;
            if (link.kind == ShortcutStaticKind::Ladder) {
                int32_t type = -1;
                if (!proc.Read(link.object + kOffLadderStaticType, type)) return false;
                if (type == 0) {
                    link.kind = ShortcutStaticKind::Other; // RevertKickDown damages normal ladders.
                    return true;
                }
                if (type != 1 && type != 2) return false;
                offset = kOffLadderInstKickedDown;
            }
            uint8_t flag = 0;
            if (!index.instances.ReadComp(proc, link.ent, offset, flag) || flag > 1) return false;
            link.open = flag != 0;
        } else {
            return false;
        }
        return true;
    }

    // A and B are stable positions. Moving platforms in either transition must
    // never be flipped again. Only managed puzzle controllers and ordinary
    // climbable ladders are deliberately ignored as linked targets.
    bool ReadLeverLinks(const ShortcutIndex& index, uintptr_t array, ShortcutState& state) {
        if (!array) return true;
        int32_t guids[kMaxShortcutLinks]{};
        uint64_t count = 0;
        if (!ProcessMemory::IsValidUserAddress(array) ||
            !proc.Read(array + kOffIl2CppArrLength, count) || count > std::size(guids) ||
            (count && !proc.ReadBytes(array + kOffIl2CppArrData, guids, count * sizeof(int32_t)))) {
            return false;
        }
        for (size_t i = 0; i < count; ++i) {
            if (std::find(guids, guids + i, guids[i]) != guids + i) continue;
            const auto it = index.targets.find(guids[i]);
            if (it == index.targets.end()) return false;
            auto link = it->second;
            if (link.kind == ShortcutStaticKind::Puzzle) continue;
            if (!ReadLinkedTarget(index, link, state.startsOpen)) return false;
            if (link.kind == ShortcutStaticKind::Other) continue;
            state.linked.push_back(link);
        }
        return true;
    }

    bool ReadShortcut(const ShortcutIndex& index, const ShortcutTarget& target,
                      int64_t assetGuid, ShortcutState& state,
                      const ShortcutCatalogEntry* preResolvedCat = nullptr,
                      bool hasPreResolvedCat = false) {
        const auto sKind = target.kind;
        if (sKind == ShortcutStaticKind::Other || sKind == ShortcutStaticKind::Puzzle ||
            sKind == ShortcutStaticKind::MovingPlatform) return false;
        const uintptr_t staticObj = target.object;
        uint8_t instBuf[kEntityInstData128Size]{};
        if (!index.instances.ReadCompBytes(proc, target.ent, 0, instBuf, sizeof(instBuf))) return false;

        // Position matches are useful for labels only. Puzzle variants can
        // share a position while having opposite polarity.
        const auto* cat = hasPreResolvedCat ? preResolvedCat : FindShortcutByGuid(target.guid);
        auto& row = state.row;
        row.instanceGuid = target.guid;
        row.entityIndex = target.ent.index;
        row.entityVersion = target.ent.version;
        if (sKind == ShortcutStaticKind::Ladder) {
            int32_t type = -1;
            if (!proc.Read(staticObj + kOffLadderStaticType, type) || type != 1) return false;
            row.isOpen = instBuf[kOffLadderInstKickedDown] != 0;
            row.kind = assetGuid == kAssetGuidRopeData ? ShortcutKind::KickdownRope : ShortcutKind::KickdownLadder;
        } else if (sKind == ShortcutStaticKind::Door) {
            // Single batched RPM covering RequiredKey (+0xC0), OpenMode (+0x128), InteractSide (+0x130).
            constexpr size_t kDoorSpan = (kOffDoorStaticInteractSide + sizeof(int32_t)) - kOffDoorStaticRequiredKey;
            uint8_t doorStatic[kDoorSpan]{};
            if (!proc.ReadBytes(staticObj + kOffDoorStaticRequiredKey, doorStatic, sizeof(doorStatic))) return false;
            int64_t reqKey = 0;
            int32_t mode = 0, side = 0;
            std::memcpy(&reqKey, doorStatic, sizeof(reqKey));
            std::memcpy(&mode, doorStatic + (kOffDoorStaticOpenMode - kOffDoorStaticRequiredKey), sizeof(mode));
            std::memcpy(&side, doorStatic + (kOffDoorStaticInteractSide - kOffDoorStaticRequiredKey), sizeof(side));
            if (!mode && !side && !reqKey && !cat) return false;
            row.isOpen = instBuf[kOffDoorInstIsOpen] != 0;
            row.requiresKey = reqKey != 0;
            row.isOneWay = side == 1 || side == 2;
            if (mode == 2 || assetGuid == kAssetGuidBridgeData) row.kind = ShortcutKind::Drawbridge;
            else if (row.isOneWay) row.kind = ShortcutKind::OneWayDoor;
            else if (row.requiresKey) row.kind = ShortcutKind::KeyLockedDoor;
            else row.kind = ShortcutKind::SpecialDoor;
        } else if (sKind == ShortcutStaticKind::Lever) {
            // Single batched 16-byte RPM covering InitialState (+0x60), SingleUse (+0x64),
            // DisableInter (+0x65), and LinkedGuids pointer (+0x68).
            constexpr size_t kLeverSpan = (kOffLeverStaticLinkedGuids + sizeof(uintptr_t)) - kOffLeverStaticInitialState;
            uint8_t leverStatic[kLeverSpan]{};
            if (!proc.ReadBytes(staticObj + kOffLeverStaticInitialState, leverStatic, sizeof(leverStatic))) return false;
            int32_t initial = 0, current = 0;
            uint8_t singleUse = 0, disabled = 0;
            uintptr_t linkedGuidsArr = 0;
            std::memcpy(&initial, leverStatic, sizeof(initial));
            singleUse = leverStatic[kOffLeverStaticSingleUse - kOffLeverStaticInitialState];
            disabled = leverStatic[kOffLeverStaticDisableInter - kOffLeverStaticInitialState];
            std::memcpy(&linkedGuidsArr, leverStatic + (kOffLeverStaticLinkedGuids - kOffLeverStaticInitialState), sizeof(linkedGuidsArr));
            std::memcpy(&current, instBuf + kOffLeverInstState, sizeof(current));
            if ((disabled && !cat) || (initial & ~1) || (current & ~1)) return false;
            row.isReusable = singleUse == 0;
            row.isDisabled = instBuf[kOffLeverInstIsDisabled] != 0;
            row.kind = assetGuid == kAssetGuidTrapDoorData ? ShortcutKind::Trapdoor :
                (row.isReusable ? ShortcutKind::ElevatorLever : ShortcutKind::GateLever);
            state.startsOpen = cat && cat->startsOpen;
            state.leverState = static_cast<uint32_t>(current);
            state.completed = instBuf[kOffLeverInstHasCompleted];
            state.needsReset = current != initial || state.completed != 0;
            row.isOpen = state.startsOpen ? !state.needsReset : current != initial;
            if (!ReadLeverLinks(index, linkedGuidsArr, state)) {
                row.isDisabled = true; // Incomplete or in motion. Never guess a toggle.
                return true;
            }
            const bool anyOpen = std::any_of(state.linked.begin(), state.linked.end(),
                [](const auto& link) { return link.open; });
            if (!state.linked.empty()) {
                row.isOpen = std::all_of(state.linked.begin(), state.linked.end(),
                    [](const auto& link) { return link.open; });
            }
            row.canOpen = !row.isDisabled && (!row.isOpen || (state.startsOpen && state.needsReset));
            row.canClose = !row.isDisabled && (anyOpen || (!state.startsOpen && state.needsReset));
            return true;
        } else if (sKind == ShortcutStaticKind::PushCog) {
            int64_t start = 0, angle = 0;
            if (!proc.Read(staticObj + kOffPushCogStaticStartRot, start)) return false;
            std::memcpy(&angle, instBuf + kOffPushCogInstAngle, sizeof(angle));
            row.isOpen = std::fabs(FpRawToFloat(angle) - FpRawToFloat(start) * 360.0f) > 15.0f;
            row.isReusable = true;
            row.isDisabled = instBuf[kOffPushCogInstLocked] != 0;
            row.kind = ShortcutKind::PushCog;
        }
        row.canOpen = !row.isDisabled && (!row.isOpen || sKind == ShortcutStaticKind::PushCog);
        row.canClose = !row.isDisabled && row.isOpen;
        return true;
    }

    void ClearShortcutList() {
        if (cachedShortcuts) {
            cachedShortcuts.reset();
            lastShortcutsHash = 0;
            ++shortcutsRevision;
        }
    }

    // GUIDs and full EntityRefs are repeatable across realms. Give each active
    // session/character its own generation, even when no menu tick is observed.
    void BindShortcutWorld(const ActiveWorldContext* world) {
        const ShortcutWorld next = world
            ? ShortcutWorld{world->session, world->game, world->hero} : ShortcutWorld{};
        if (next == shortcutWorld) return;
        shortcutWorld = next;
        shortcutWorldId.store(world ? ++nextShortcutWorldId : 0);
        staticObjKindCache.clear();
        entityDataGuidCache.clear();
        ClearShortcutList();
        lastShortcutScanMs = 0;
        shortcutFollowUpRefreshMs = 0;
    }

    void RefreshShortcuts(const ActiveWorldContext& world, bool heroPosValid, float hx, float hy, float hz,
                          bool forceRevisionBump = false) {
        ShortcutIndex index;
        SparseSetReader txReader, entReader;
        if (!heroPosValid || !LoadShortcutIndex(world, index, /*cacheBlocks=*/true) ||
            !txReader.Load(proc, world.verEcs, compIds.transformComp, 0x0C, /*enableBlockCache=*/true)) {
            ClearShortcutList();
            ++shortcutsScanSeq;
            return;
        }
        uintptr_t edHolder = 0;
        shortcutEntityDataObjsBuf.clear();
        if (compIds.entityComp > 0 &&
            ProcessMemory::IsValidUserAddress(index.storage) &&
            proc.ReadPointer(index.storage + kOffStorageEntityData, edHolder) &&
            ReadManagedPointerList(proc, edHolder, shortcutEntityDataObjsBuf, 32768)) {
            entReader.Load(proc, world.verEcs, compIds.entityComp, 0x1C, /*enableBlockCache=*/true);
        }

        const uint64_t worldId = shortcutWorldId.load();
        auto listPtr = std::make_shared<std::vector<ShortcutSnapshot>>();
        listPtr->reserve(std::min<size_t>(index.radarGuids.size(), 256));
        for (const int32_t instGuid : index.radarGuids) {
            const auto tit = index.targets.find(instGuid);
            if (tit == index.targets.end()) continue;
            const auto& target = tit->second;
            if (!IsRadarShortcutStaticKind(target.kind)) continue;
            const auto ent = target.ent;
            // Missing position is not a zero-distance candidate for Open Nearest.
            int32_t lpos[3]{};
            if (!txReader.ReadCompBytes(proc, ent, kOffTransformLPosition, lpos, sizeof(lpos))) continue;
            const float sx = static_cast<float>(lpos[0]) / 65536.0f;
            const float sy = static_cast<float>(lpos[1]) / 65536.0f;
            const float sz = static_cast<float>(lpos[2]) / 65536.0f;

            int64_t assetGuid = 0;
            if (entReader.valid && !shortcutEntityDataObjsBuf.empty()) {
                int32_t edIdx = 0;
                if (entReader.ReadComp(proc, ent, kOffEntityCompData, edIdx) &&
                    edIdx > 0 && static_cast<size_t>(edIdx) <= shortcutEntityDataObjsBuf.size()) {
                    const uintptr_t edObj = shortcutEntityDataObjsBuf[static_cast<size_t>(edIdx - 1)];
                    if (ProcessMemory::IsValidUserAddress(edObj)) {
                        if (auto git = entityDataGuidCache.find(edObj); git != entityDataGuidCache.end()) {
                            assetGuid = git->second;
                        } else if (proc.Read<int64_t>(edObj + kOffAssetObjectGuid, assetGuid)) {
                            if (entityDataGuidCache.size() > 32768) {
                                entityDataGuidCache.clear();
                            }
                            entityDataGuidCache[edObj] = assetGuid;
                        }
                    }
                }
            }

            const auto* guidCat = FindShortcutByGuid(instGuid);
            ShortcutState state{};
            if (!ReadShortcut(index, target, assetGuid, state, guidCat, true)) continue;
            auto& snap = state.row;
            snap.worldId = worldId;
            const auto kindHint = snap.kind;
            const auto* cat = guidCat ? guidCat : FindShortcutByPos(sx, sy, sz, kindHint, 3.0f, 1.5f);
            snap.x = sx;
            snap.y = sy;
            snap.z = sz;
            snap.dx = sx - hx;
            snap.dy = sy - hy;
            snap.dz = sz - hz;
            snap.distance = std::sqrt(snap.dx * snap.dx + snap.dy * snap.dy + snap.dz * snap.dz);

            if (cat != nullptr) {
                snap.isMatchedCatalog = true;
                snap.kind = cat->kind;
                snap.isCore = cat->isCore;
                snap.zoneZh = (cat->zoneZh != nullptr) ? cat->zoneZh : L"";
                snap.zoneEn = (cat->zoneEn != nullptr) ? cat->zoneEn : L"";
                snap.descZh = (cat->nameZh != nullptr) ? cat->nameZh : ShortcutKindFallbackZh(cat->kind);
                snap.descEn = (cat->nameEn != nullptr) ? cat->nameEn : ShortcutKindFallbackEn(cat->kind);
            } else {
                // Tier 3: dynamic zone AABB + kind fallback
                snap.isMatchedCatalog = false;
                snap.kind = kindHint;
                snap.isCore = IsCoreShortcutKind(kindHint);
                const ZoneBoxEntry* zb = FindZoneByPos(sx, sy, sz);
                snap.zoneZh = (zb && zb->zoneZh) ? zb->zoneZh : L"未知区域";
                snap.zoneEn = (zb && zb->zoneEn) ? zb->zoneEn : L"Unknown Area";
                snap.descZh = snap.zoneZh + L" · " + ShortcutKindFallbackZh(kindHint);
                snap.descEn = snap.zoneEn + L" · " + ShortcutKindFallbackEn(kindHint);
            }

            listPtr->push_back(std::move(snap));
        }

        std::sort(listPtr->begin(), listPtr->end(), [](const ShortcutSnapshot& a, const ShortcutSnapshot& b) {
            const int64_t da = static_cast<int64_t>(std::llround(static_cast<double>(a.distance) * 100.0));
            const int64_t db = static_cast<int64_t>(std::llround(static_cast<double>(b.distance) * 100.0));
            if (da != db) {
                return da < db;
            }
            return a.instanceGuid < b.instanceGuid;
        });

        // Hash quantized Hero position (0.5m) + shortcut list state to avoid spamming full UI/SSE rebuilds while walking.
        const int32_t qhx = static_cast<int32_t>(std::llround(hx * 2.0f));
        const int32_t qhy = static_cast<int32_t>(std::llround(hy * 2.0f));
        const int32_t qhz = static_cast<int32_t>(std::llround(hz * 2.0f));
        uint64_t h = Fnv1a64(&qhx, sizeof(qhx));
        h = Fnv1a64(&qhy, sizeof(qhy), h);
        h = Fnv1a64(&qhz, sizeof(qhz), h);
        const bool bridgeReady = EffectiveCanEditRealm(world.access, activeAccessMode) && simBridgeInstalled && simTargets.shortcutReady;
        h = Fnv1a64(&bridgeReady, sizeof(bridgeReady), h);
        const size_t cnt = listPtr->size();
        h = Fnv1a64(&cnt, sizeof(cnt), h);
        for (const auto& s : *listPtr) {
            h = Fnv1a64(&s.instanceGuid, sizeof(s.instanceGuid), h);
            h = Fnv1a64(&s.entityIndex, sizeof(s.entityIndex), h);
            h = Fnv1a64(&s.entityVersion, sizeof(s.entityVersion), h);
            h = Fnv1a64(&s.x, sizeof(s.x), h);
            h = Fnv1a64(&s.y, sizeof(s.y), h);
            h = Fnv1a64(&s.z, sizeof(s.z), h);
            h = Fnv1a64(&s.requiresKey, sizeof(s.requiresKey), h);
            h = Fnv1a64(&s.isOneWay, sizeof(s.isOneWay), h);
            const uint8_t bits = static_cast<uint8_t>(
                (s.isOpen ? 1u : 0u) |
                (s.isDisabled ? 2u : 0u) |
                (s.isReusable ? 4u : 0u) |
                (static_cast<uint8_t>(s.kind) << 3));
            h = Fnv1a64(&bits, sizeof(bits), h);
            h = Fnv1a64(&s.canOpen, sizeof(s.canOpen), h);
            h = Fnv1a64(&s.canClose, sizeof(s.canClose), h);
        }

        ++shortcutsScanSeq;
        if (forceRevisionBump || h != lastShortcutsHash || shortcutsRevision == 0) {
            cachedShortcuts = std::move(listPtr);
            lastShortcutsHash = h;
            ++shortcutsRevision;
        }
    }

    bool ShortcutStillLive(const ActiveWorldContext& world, const ShortcutTarget& target) const {
        const auto loc = GetEntityComponentLoc(proc, world.verEcs, target.ent, compIds.linkedEntity, 0x0C);
        int64_t id = 0;
        return loc.Valid() && proc.Read(loc.addr + kOffLinkedCompId, id) && id == target.guid;
    }

    bool InvokeShortcut(const ActiveWorldContext& world, const ShortcutIndex& index,
                        const ShortcutState& state, const ShortcutTarget& target, bool reset) {
        if (!ShortcutStillLive(world, target)) {
            PublishActionFeedback(false, Tr(L"捷径已变化，请刷新重试", L"Shortcut changed. Refresh and retry."));
            return false;
        }
        SimBridgeMailbox request{}, result{};
        request.op = reset ? kSimOpUntriggerShortcut : kSimOpTriggerShortcut;
        std::memcpy(&request.heroEntity, &world.hero, sizeof(world.hero));
        request.shortcutLinkedId = target.guid;
        request.shortcutEntIndex = target.ent.index;
        request.shortcutEntVersion = target.ent.version;
        const bool linked = target.guid != state.row.instanceGuid;
        request.shortcutAllowTriggered = reset || linked || state.row.isReusable;
        auto& checks = request.shortcutChecks;
        checks.storage = index.storage;
        auto checkIdentity = [&](const ShortcutTarget& entity) {
            const auto id = static_cast<uint64_t>(entity.guid);
            checks.fields[checks.count++] = {entity.ent, compIds.linkedEntity, kOffLinkedCompId,
                                             static_cast<uint32_t>(id), UINT32_MAX};
            checks.fields[checks.count++] = {entity.ent, compIds.linkedEntity, kOffLinkedCompId + 4,
                                             static_cast<uint32_t>(id >> 32), UINT32_MAX};
            checks.fields[checks.count++] = {entity.ent, compIds.linkedEntity, kOffLinkedCompDataIndex,
                                             static_cast<uint32_t>(entity.dataIndex), UINT32_MAX};
        };
        checkIdentity(target);
        auto checkOutput = [&](const ShortcutTarget& output, bool open) {
            if (output.kind == ShortcutStaticKind::MovingPlatform) {
                const uint32_t position = open != state.startsOpen;
                checks.fields[checks.count++] = {output.ent, compIds.movingPlatformComp,
                                                 kOffMovingPlatformState, position, UINT32_MAX};
            } else {
                const uint32_t offset = output.kind == ShortcutStaticKind::Door
                    ? kOffDoorInstIsOpen : kOffLadderInstKickedDown;
                checks.fields[checks.count++] = {output.ent, compIds.entityInstData128, offset, open, 0xFF};
            }
        };
        const auto parentIt = index.targets.find(state.row.instanceGuid);
        if (parentIt == index.targets.end()) {
            PublishActionFeedback(false, Tr(L"捷径已变化，请刷新重试", L"Shortcut changed. Refresh and retry."));
            return false;
        }
        const auto& parent = parentIt->second;
        if (linked) checkIdentity(parent);
        if (parent.kind == ShortcutStaticKind::Lever) {
            checks.fields[checks.count++] = {parent.ent, compIds.entityInstData128,
                                             kOffLeverInstState, state.leverState, UINT32_MAX};
            // HasCompleted and IsDisabled (must still be zero) are adjacent bytes.
            checks.fields[checks.count++] = {parent.ent, compIds.entityInstData128,
                                             kOffLeverInstHasCompleted, state.completed, 0xFFFF};
        }
        if (target.kind == ShortcutStaticKind::Lever) {
            for (const auto& output : state.linked) {
                checkIdentity(output);
                checkOutput(output, output.open);
            }
        } else {
            checkOutput(target, linked ? target.open : state.row.isOpen);
        }
        const auto status = InvokeSimBridge(request, result);
        if (status == SimInvokeStatus::Completed && result.resultCode == kSimResOk) return true;
        if (status == SimInvokeStatus::TimedOut) {
            PublishActionFeedback(false, Tr(L"捷径操作超时，请检查游戏是否暂停或正在加载",
                                             L"Shortcut timed out. Check for pause or loading."));
        } else if (status == SimInvokeStatus::Busy) {
            PublishActionFeedback(false, Tr(L"模拟桥忙碌，请稍后重试", L"Simulation bridge busy. Retry shortly."));
        } else if (status == SimInvokeStatus::NotReady) {
            PublishActionFeedback(false, Tr(L"捷径开关桥尚未就绪", L"Shortcut bridge not ready."));
        } else if (status == SimInvokeStatus::Cancelled || result.resultCode == kSimResCancelled) {
            PublishActionFeedback(false, Tr(L"捷径操作已取消，请检查当前王国、角色和操作权限",
                                             L"Shortcut cancelled. Check the current realm, hero and access mode."));
        } else if (status == SimInvokeStatus::Completed && result.resultCode == kSimResInvalidEnt) {
            PublishActionFeedback(false, Tr(L"捷径或联动状态已变化，已停止操作，请刷新检查",
                                             L"Shortcut state changed. Action stopped. Refresh and check."));
        } else {
            PublishActionFeedback(false, Tr(L"捷径操作未完成，请刷新后检查状态",
                                             L"Shortcut action incomplete. Refresh and check its state."));
        }
        return false;
    }

    void ExecuteTriggerShortcut(const ActiveWorldContext& world, const TrainerCommand& cmd) {
        if (!EffectiveCanEditRealm(world.access, activeAccessMode) ||
            !EffectiveCanEditRealm(activeAccess, activeAccessMode)) {
            PublishActionFeedback(false, Tr(L"场景操作仅限单人王国", L"World changes require a solo realm."));
            return;
        }
        forceShortcutRefresh.store(true);
        if (!cmd.shortcutWorldId || cmd.shortcutWorldId != shortcutWorldId.load()) {
            PublishActionFeedback(false, Tr(L"王国或角色已切换，请重新选择捷径", L"Realm or hero changed. Select the shortcut again."));
            return;
        }
        const bool close = cmd.shortcutAction == ShortcutAction::Close;
        ShortcutIndex index;
        ShortcutState state{};
        if (!cmd.shortcutInstanceGuid || !LoadShortcutIndex(world, index)) {
            PublishActionFeedback(false, Tr(L"无法读取捷径，请刷新重试", L"Unable to read shortcuts. Refresh and retry."));
            return;
        }
        const auto it = index.targets.find(cmd.shortcutInstanceGuid);
        const EntityRef hint{cmd.shortcutEntIndex, cmd.shortcutEntVersion};
        if (it == index.targets.end() || ((hint.index != -1 || hint.version) && hint != it->second.ent) ||
            ClassifyStaticObject(it->second.object, false) != it->second.kind ||
            !ShortcutStillLive(world, it->second) || !ReadShortcut(index, it->second, 0, state)) {
            PublishActionFeedback(false, Tr(L"捷径已卸载或不可操作，请刷新列表", L"Shortcut unloaded or unavailable. Refresh the list."));
            return;
        }
        const auto& target = it->second;
        const auto& row = state.row;
        const auto* cat = FindShortcutByGuid(target.guid);
        const std::wstring label = IsEnglish()
            ? (cat ? cat->nameEn : ShortcutKindFallbackEn(row.kind))
            : (cat ? cat->nameZh : ShortcutKindFallbackZh(row.kind));
        if (row.isDisabled) {
            PublishActionFeedback(false, Tr(L"机关已锁定、移动中或联动状态未知", L"Mechanism locked, moving or unavailable."));
            return;
        }
        if (close && state.startsOpen && state.linked.empty()) {
            PublishActionFeedback(false, Tr(L"此剧情捷径没有可安全关闭的机关", L"This puzzle has no reversible mechanism."));
            return;
        }
        if (close ? !row.canClose : !row.canOpen) {
            PublishActionFeedback(true, (close ? Tr(L"已关闭：", L"Already closed: ") :
                                                 Tr(L"已开启：", L"Already open: ")) + label);
            return;
        }

        shortcutFollowUpRefreshMs = GetTickCount64() + 350;
        if (target.kind == ShortcutStaticKind::PushCog) {
            const uintptr_t staticObj = target.object;
            const auto liveEnt = target.ent;
            const ComponentLoc verD128 = GetEntityComponentLoc(proc, world.verEcs, liveEnt, compIds.entityInstData128, 0x70);
            if (!verD128.Valid()) {
                PublishActionFeedback(false, Tr(L"无法读取舵轮实例状态", L"Failed to read PushCog instance state"));
                return;
            }
            uint8_t instBuf[kEntityInstData128Size]{};
            if (!proc.ReadBytes(verD128.addr, instBuf, sizeof(instBuf))) {
                PublishActionFeedback(false, Tr(L"无法读取舵轮角度", L"Failed to read PushCog angle"));
                return;
            }
            if (instBuf[kOffPushCogInstLocked] != 0) {
                PublishActionFeedback(
                    false,
                    IsEnglish() ? (L"Crank is locked: " + label) : (L"该舵轮已锁定：" + label));
                return;
            }
            int64_t curAngleFp = 0;
            std::memcpy(&curAngleFp, instBuf + kOffPushCogInstAngle, sizeof(curAngleFp));
            const float curDeg = FpRawToFloat(curAngleFp);

            // Single batched 56-byte RPM covering StartRot (+0x70), Constrained (+0x90), MinRot (+0x98), MaxRot (+0xA0).
            constexpr size_t kCogSpan = (kOffPushCogStaticMaxRot + sizeof(int64_t)) - kOffPushCogStaticStartRot;
            uint8_t cogStatic[kCogSpan]{};
            if (!proc.ReadBytes(staticObj + kOffPushCogStaticStartRot, cogStatic, sizeof(cogStatic))) {
                PublishActionFeedback(false, Tr(L"无法读取舵轮范围", L"Cannot read crank limits."));
                return;
            }
            int64_t startRotFp = 0, minRotFp = 0, maxRotFp = 0;
            std::memcpy(&startRotFp, cogStatic, sizeof(startRotFp));
            const uint8_t isConstrained = cogStatic[kOffPushCogStaticConstrained - kOffPushCogStaticStartRot];
            std::memcpy(&minRotFp, cogStatic + (kOffPushCogStaticMinRot - kOffPushCogStaticStartRot), sizeof(minRotFp));
            std::memcpy(&maxRotFp, cogStatic + (kOffPushCogStaticMaxRot - kOffPushCogStaticStartRot), sizeof(maxRotFp));
            float targetDeg = close ? FpRawToFloat(startRotFp) * 360.0f : curDeg + 90.0f;
            if (!close && isConstrained != 0) {
                const float minDeg = FpRawToFloat(minRotFp) * 360.0f;
                const float maxDeg = FpRawToFloat(maxRotFp) * 360.0f;
                targetDeg = (std::fabs(curDeg - minDeg) < std::fabs(curDeg - maxDeg)) ? maxDeg : minDeg;
            }

            struct RawNullableFp {
                int64_t hasValue;
                int64_t value;
            };
            ActiveWorldContext latest{};
            if (!RefreshWritableWorld(latest) || !EffectiveCanEditRealm(latest.access, activeAccessMode) ||
                latest.verifiedFrame != world.verifiedFrame || latest.predictedFrame != world.predictedFrame ||
                !ShortcutStillLive(latest, target)) {
                PublishActionFeedback(false, Tr(L"舵轮或会话已变化，请重新选择", L"Crank or session changed. Select it again."));
                return;
            }
            const RawNullableFp tgt{1LL, FloatToFpRaw(targetDeg)};

            int written = 0;
            const FrameEcsCache* frames[2] = {&latest.verEcs, &latest.predEcs};
            for (const FrameEcsCache* ecs : frames) {
                const ComponentLoc loc = GetEntityComponentLoc(proc, *ecs, liveEnt, compIds.entityInstData128, 0x70);
                if (loc.Valid() && WriteComponentField<RawNullableFp>(proc, loc, kOffPushCogInstTargetAngle, tgt)) {
                    ++written;
                }
            }
            if (written > 0) {
                forceShortcutRefresh.store(true);
                shortcutFollowUpRefreshMs = GetTickCount64() + 350;
                PublishActionFeedback(
                    true,
                    IsEnglish()
                        ? ((close ? L"Resetting crank: " : L"Turning crank: ") + label)
                        : ((close ? L"正在复位舵轮：" : L"正在转动舵轮：") + label));
            } else {
                PublishActionFeedback(false, Tr(L"写入舵轮目标角度失败", L"Failed to set PushCog target angle"));
            }
            return;
        }

        if (!simTargets.shortcutReady && !ResolveShortcutTriggerTarget()) {
            PublishActionFeedback(false, Tr(L"捷径开关桥尚未就绪", L"Shortcut bridge not ready."));
            return;
        }

        if (target.kind != ShortcutStaticKind::Lever) {
            if (!InvokeShortcut(world, index, state, target, close)) return;
        } else {
            // Reset via the game, never by clearing HasCompleted in process memory.
            // In particular, triggering a startsOpen lever would CLOSE the puzzle.
            if (state.needsReset) {
                if (!InvokeShortcut(world, index, state, target, true)) return;
                ShortcutState refreshed{};
                if (!ReadShortcut(index, target, 0, refreshed) || refreshed.row.isDisabled || refreshed.needsReset) {
                    PublishActionFeedback(false, Tr(L"拉杆尚未复位，请刷新检查", L"Lever reset not confirmed. Refresh and check."));
                    return;
                }
                state = std::move(refreshed);
            }

            const bool anyOpen = std::any_of(state.linked.begin(), state.linked.end(),
                [](const auto& link) { return link.open; });
            if (!close && !state.startsOpen && !anyOpen) {
                // Ordinary lever, all outputs closed. Preserve native puzzle events.
                if (!InvokeShortcut(world, index, state, target, false)) return;
            } else {
                // Mixed groups must not be flipped as a whole. A previous native
                // call may already have changed another output, so re-read each.
                for (auto link : state.linked) {
                    if (!ReadLinkedTarget(index, link, state.startsOpen) || !ShortcutStillLive(world, target)) {
                        PublishActionFeedback(false, Tr(L"联动状态已变化，请刷新检查", L"Linked state changed. Refresh and check."));
                        return;
                    }
                    if (link.kind == ShortcutStaticKind::Other || link.open != close) continue;
                    const bool reset = close && link.kind != ShortcutStaticKind::MovingPlatform;
                    if (!InvokeShortcut(world, index, state, link, reset)) return;
                }
            }
        }
        PublishActionFeedback(true, (close ? Tr(L"已请求关闭/还原：", L"Close requested: ") :
                                             Tr(L"已请求开启/修复：", L"Open requested: ")) + label);
    }

    bool RefreshBagAndCurrency(const ActiveWorldContext& world) {
        if (!compIds.InventoryValid()) {
            return false;
        }
        EnsureItemTablesResolved(world);

        int32_t gold = cachedGold;
        int32_t crucible = cachedCrucible;
        const ComponentLoc hi = GetHeroComponentLoc(proc, world.verEcs, compIds.heroInventory, 0x18);
        if (hi.Valid()) {
            int32_t currencies[2]{};
            if (proc.ReadBytes(hi.addr + kOffHeroInvCrucible, currencies, sizeof(currencies))) {
                // Trade can update the wallet before the inventory is readable.
                cachedCrucible = crucible = currencies[0];
                cachedGold = gold = currencies[1];
            }
        }

        std::array<ItemRefHandle, kEquipSlotCount> eqSlots{};
        ReadEquipmentSlots(proc, world.verEcs, compIds.equipment, eqSlots);

        ResolvedInventory inv{};
        if (!ResolveHeroInventory(proc, world.verEcs, compIds.inventory, inv)) {
            return false;
        }

        std::vector<uint8_t> rawItems;
        if (inv.count > 0) {
            rawItems.resize(static_cast<size_t>(inv.count) * itemLayout.stride);
            if (!proc.ReadBytes(inv.itemsPtr, rawItems.data(), rawItems.size())) {
                return false;
            }
        }

        // Check for concurrent loot, equipment and trade changes. A torn
        // snapshot must not be used for a later edit.
        ResolvedInventory after{};
        if (!ResolveHeroInventory(proc, world.verEcs, compIds.inventory, after) || after != inv) {
            forceBagRefresh = true;
            return false;
        }

        // Suppress stale traded slots in this private snapshot only. Include
        // visibility in the cache key even if only the controller set changed.
        if (world.access == WorldAccess::Coop) {
            for (size_t offset = 0; offset < rawItems.size(); offset += itemLayout.stride) {
                auto* slot = rawItems.data() + offset;
                if (world.IsPeerHero(ItemIdentity::From(slot, itemLayout).owner)) slot[kOffItemPendingDestroy] = 1;
            }
        }
        uint64_t h = Fnv1a64(&gold, sizeof(gold));
        h = Fnv1a64(&crucible, sizeof(crucible), h);
        h = Fnv1a64(eqSlots.data(), sizeof(eqSlots), h);
        if (!rawItems.empty()) {
            h = Fnv1a64(rawItems.data(), rawItems.size(), h);
        }
        h = Fnv1a64(&itemTables.ready, sizeof(itemTables.ready), h);
        const size_t enchTableSz = itemTables.enchIdToGuid.size();
        const size_t gemTableSz = itemTables.gemIdToGuid.size();
        h = Fnv1a64(&enchTableSz, sizeof(enchTableSz), h);
        h = Fnv1a64(&gemTableSz, sizeof(gemTableSz), h);

        if (h == lastBagHash && bagRevision != 0) {
            return true;
        }

        auto itemsPtr = std::make_shared<std::vector<BagItemSnapshot>>();
        itemsPtr->reserve(static_cast<size_t>(inv.count));
        for (int32_t i = 0; i < inv.count; ++i) {
            const uint8_t* slot = rawItems.data() + static_cast<size_t>(i) * itemLayout.stride;
            if (slot[kOffItemPendingDestroy] != 0) {
                continue;
            }
            ItemRefHandle ref{};
            std::memcpy(&ref, slot + kOffItemRef, sizeof(ref));
            int64_t itemGuid = 0;
            std::memcpy(&itemGuid, slot + kOffItemDataGuid, sizeof(itemGuid));
            if (itemGuid == 0) {
                continue;
            }

            BagItemSnapshot b{};
            b.slotIndex = i;
            b.itemRef = ref;
            b.itemGuid = itemGuid;
            b.creationLevel = slot[kOffItemCreationLevel];
            b.level = slot[kOffItemLevel];
            b.rarity = slot[kOffItemRarity];
            std::memcpy(&b.seed, slot + kOffItemSeed, sizeof(b.seed));
            std::memcpy(&b.count, slot + kOffItemCount, sizeof(b.count));

            b.equipSlotIndex = FindEquipSlotIndex(eqSlots, ref);
            b.equipped = (b.equipSlotIndex >= 0);

            b.hasStats = (slot[kOffItemHasStats] != 0);
            b.hasDurability = (slot[itemLayout.hasDurability] != 0);
            if (b.hasDurability) {
                std::memcpy(&b.durability, slot + itemLayout.durability, sizeof(b.durability));
                std::memcpy(&b.maxDurability, slot + itemLayout.maxDurability, sizeof(b.maxDurability));
            }

            b.hasEnchantment = (slot[itemLayout.hasEnchantment] != 0);
            if (b.hasEnchantment) {
                b.affixCount = std::min<uint8_t>(slot[itemLayout.enchantCount], static_cast<uint8_t>(kMaxItemAffixes));
                for (uint8_t k = 0; k < b.affixCount; ++k) {
                    RawEnchantment raw{};
                    std::memcpy(&raw, slot + itemLayout.enchantments + static_cast<size_t>(k) * sizeof(RawEnchantment), sizeof(raw));
                    auto& dst = b.affixes[k];
                    dst.smallRefId = raw.smallRefId;
                    dst.exaltStacks = raw.exaltStacks;
                    dst.level = raw.level;
                    if (auto it = itemTables.enchIdToGuid.find(raw.smallRefId); it != itemTables.enchIdToGuid.end()) {
                        dst.guid = it->second;
                    }
                }
                b.gemCount = std::min<uint8_t>(slot[itemLayout.gemCount], static_cast<uint8_t>(kMaxItemGems));
                std::memcpy(&b.storedPotential, slot + itemLayout.potentialStoredPoints, sizeof(b.storedPotential));
                b.potentialGemSlots = slot[itemLayout.potentialGemSlots];
                b.extraGemSlots = slot[itemLayout.extraGemSlots];
                b.fusionLinks = EffectiveFusionLinks(FindCatalogItemByGuid(itemGuid), b.rarity, b.extraGemSlots, slot[itemLayout.potentialFusionLinks]);
                for (uint8_t g = 0; g < b.gemCount; ++g) {
                    RawGemEnchantment rawG{};
                    std::memcpy(&rawG, slot + itemLayout.gemEnchantments + static_cast<size_t>(g) * sizeof(RawGemEnchantment), sizeof(rawG));
                    auto& dst = b.gems[g];
                    dst.gemSmallRefId = rawG.gemSmallRefId;
                    if (auto it = itemTables.gemIdToGuid.find(rawG.gemSmallRefId); it != itemTables.gemIdToGuid.end()) {
                        dst.gemGuid = it->second;
                    }
                    dst.enchantment.smallRefId = rawG.ench.smallRefId;
                    dst.enchantment.exaltStacks = rawG.ench.exaltStacks;
                    dst.enchantment.level = rawG.ench.level;
                    if (auto it = itemTables.enchIdToGuid.find(rawG.ench.smallRefId); it != itemTables.enchIdToGuid.end()) {
                        dst.enchantment.guid = it->second;
                    }
                }
                RawEnchantment rawF{};
                std::memcpy(&rawF, slot + itemLayout.facet, sizeof(rawF));
                if (rawF.smallRefId != 0) {
                    b.facet.smallRefId = rawF.smallRefId;
                    b.facet.exaltStacks = rawF.exaltStacks;
                    b.facet.level = rawF.level;
                    if (auto it = itemTables.enchIdToGuid.find(rawF.smallRefId); it != itemTables.enchIdToGuid.end()) {
                        b.facet.guid = it->second;
                    }
                }
            }

            b.hasWeapon = (slot[itemLayout.hasWeapon] != 0);
            if (b.hasWeapon) {
                std::memcpy(&b.armamentIdx, slot + itemLayout.weaponArmamentIdx, sizeof(b.armamentIdx));
                for (uint8_t r = 0; r < kMaxItemRunes; ++r) {
                    RawRuneSlot rawR{};
                    std::memcpy(&rawR, slot + itemLayout.weaponComp + static_cast<size_t>(r) * sizeof(RawRuneSlot), sizeof(rawR));
                    auto& dst = b.runes[r];
                    dst.slot = r;
                    dst.smallRefId = rawR.runeSmallRefId;
                    dst.flags = rawR.flags;
                    dst.unlocked = (rawR.flags & 0x02u) != 0;
                    if (rawR.runeSmallRefId != 0) {
                        if (auto it = itemTables.heroRuneIdToGuid.find(rawR.runeSmallRefId); it != itemTables.heroRuneIdToGuid.end()) {
                            dst.runeGuid = it->second;
                        }
                    }
                }
            }

            itemsPtr->push_back(b);
        }

        cachedBagItems = SharedBagList(std::move(itemsPtr));
        lastBagHash = h;
        ++bagRevision;
        return true;
    }

    // P1-1: Single bulk ReadBytes per component + reuse cached verHealthLoc
    void ReadHeroSnapshot(const ActiveWorldContext& world, LiveSnapshot& out) {
        // Health (already located in Gate 7 — 1 bulk RPM)
        if (world.verHealthLoc.Valid()) {
            uint8_t buf[kHealthComponentSize]{};
            if (proc.ReadBytes(world.verHealthLoc.addr, buf, sizeof(buf))) {
                int64_t rawAmt = 0;
                int64_t rawCap = kFpOne;
                int64_t rawMax = 0;
                std::memcpy(&rawAmt, buf + kOffHealthAmount, sizeof(rawAmt));
                std::memcpy(&rawCap, buf + kOffHealthCap, sizeof(rawCap));
                std::memcpy(&rawMax, buf + kOffHealthMaxAmount, sizeof(rawMax));
                out.hp = FpRawToFloat(rawAmt);
                out.maxHp = FpRawToFloat(ComputeEffectiveMax(rawMax, rawCap));
            }
        }

        // Stamina (1 bulk RPM)
        const ComponentLoc stam = GetHeroComponentLoc(proc, world.verEcs, compIds.stamina, 0x3D);
        if (stam.Valid()) {
            uint8_t buf[kStaminaComponentSize]{};
            if (proc.ReadBytes(stam.addr, buf, sizeof(buf))) {
                int64_t rawAmt = 0;
                int64_t rawCap = kFpOne;
                int64_t rawMax = 0;
                std::memcpy(&rawAmt, buf + kOffStaminaAmount, sizeof(rawAmt));
                std::memcpy(&rawCap, buf + kOffStaminaCap, sizeof(rawCap));
                std::memcpy(&rawMax, buf + kOffStaminaMaxAmount, sizeof(rawMax));
                out.stamina = FpRawToFloat(rawAmt);
                out.maxStamina = FpRawToFloat(ComputeEffectiveMax(rawMax, rawCap));
            }
        }

        // Focus (1 bulk RPM)
        const ComponentLoc foc = GetHeroComponentLoc(proc, world.verEcs, compIds.focus, 0x29);
        if (foc.Valid()) {
            uint8_t buf[kFocusComponentSize]{};
            if (proc.ReadBytes(foc.addr, buf, sizeof(buf))) {
                int64_t rawAmt = 0;
                int64_t rawCap = kFpOne;
                int64_t rawMax = 0;
                std::memcpy(&rawAmt, buf + kOffFocusAmount, sizeof(rawAmt));
                std::memcpy(&rawCap, buf + kOffFocusCap, sizeof(rawCap));
                std::memcpy(&rawMax, buf + kOffFocusMaxAmount, sizeof(rawMax));
                out.focus = FpRawToFloat(rawAmt);
                out.maxFocus = FpRawToFloat(ComputeEffectiveMax(rawMax, rawCap));
            }
        }

        // Level & Experience (1 bulk RPM)
        const ComponentLoc lvl = GetHeroComponentLoc(proc, world.verEcs, compIds.level, 0x18);
        if (lvl.Valid()) {
            uint8_t buf[kLevelComponentSize]{};
            if (proc.ReadBytes(lvl.addr, buf, sizeof(buf))) {
                int64_t rawExp = 0;
                int32_t levelVal = 0;
                std::memcpy(&rawExp, buf + kOffLevelExperience, sizeof(rawExp));
                std::memcpy(&levelVal, buf + kOffLevelValue, sizeof(levelVal));
                out.level = levelVal;
                out.experience = static_cast<int64_t>(std::llround(static_cast<double>(rawExp) / 65536.0));
            }
        }

        // Cerim Core Currency & Equipped Cores (AttributeComponent — dynamic offsets)
        if (compIds.attribute > 0 && EnsureAttributeFieldResolved()) {
            const int32_t neededStride = std::max(
                minAttrCompStride,
                offAttrCoresDyn + static_cast<int32_t>(sizeof(out.equippedCores)));
            const ComponentLoc attr = GetHeroComponentLoc(proc, world.verEcs, compIds.attribute, neededStride);
            if (attr.Valid()) {
                int32_t coreVal = 0;
                if (proc.Read<int32_t>(attr.addr + static_cast<size_t>(offAttrCerimCoreCurrency), coreVal)) {
                    out.hasCerimCore = true;
                    out.cerimCoreCurrency = coreVal;
                }
                proc.ReadBytes(
                    attr.addr + static_cast<size_t>(offAttrCoresDyn),
                    out.equippedCores.data(),
                    sizeof(out.equippedCores));
            }
        }

        // EquipmentComponent: Active right and left hand indices (0..2)
        if (compIds.equipment > 0) {
            const ComponentLoc eqLoc = GetHeroComponentLoc(
                proc, world.verEcs, compIds.equipment,
                static_cast<int32_t>(std::max(offEquipRightHandDyn, offEquipLeftHandDyn)) + 4);
            if (eqLoc.Valid()) {
                int32_t lh = -1;
                if (proc.Read<int32_t>(eqLoc.addr + offEquipLeftHandDyn, lh) && lh >= 0 && lh <= 2) {
                    out.activeOffhandIndex = lh;
                }
                int32_t rh = 0;
                if (proc.Read<int32_t>(eqLoc.addr + offEquipRightHandDyn, rh)) {
                    out.activeHandIndex = std::clamp(rh, 0, 2);
                }
            }
        }

        // ClassComponent (single bulk read of 0x2F0 bytes: insights + _Traits_[6] + activeId)
        const ComponentLoc cls = GetHeroComponentLoc(proc, world.verEcs, compIds.classComp, kClassComponentSize);
        if (cls.Valid()) {
            uint8_t clsBuf[kClassComponentSize]{};
            if (proc.ReadBytes(cls.addr, clsBuf, sizeof(clsBuf))) {
                int32_t activeId = 0;
                std::memcpy(&activeId, clsBuf + kOffClassActiveId, sizeof(activeId));
                if (activeId >= 0 && activeId <= kMaxClassId) {
                    out.activeClassId = activeId;
                }
                if (static_cast<size_t>(offClassTraitsDyn) + sizeof(out.classTraits) <= sizeof(clsBuf)) {
                    std::memcpy(out.classTraits.data(), clsBuf + offClassTraitsDyn, sizeof(out.classTraits));
                }
                for (size_t i = 0; i < kClassSlotCount && i < out.classInsights.size(); ++i) {
                    const uint8_t* slot = clsBuf + i * kClassSlotStride;
                    uint64_t packed = 0;
                    uint16_t curPts = 0;
                    uint16_t totPts = 0;
                    std::memcpy(&packed, slot + kOffClassPackedData, sizeof(packed));
                    std::memcpy(&curPts, slot + kOffClassCurrentPoints, sizeof(curPts));
                    std::memcpy(&totPts, slot + kOffClassTotalPoints, sizeof(totPts));

                    auto& entry = out.classInsights[i];
                    entry.classId = static_cast<int32_t>(i);
                    entry.valid = true;
                    entry.discovered = (packed & kClassDiscoveredBit) != 0;
                    entry.currentPoints = static_cast<int32_t>(curPts);
                    entry.totalPoints = static_cast<int32_t>(totPts);
                }
            }
        }

        // Bag & Currency (~6-10Hz or immediately on forceBagRefresh)
        const uint32_t bagPeriod = HasAnyActiveOrPendingToggle() ? 6u : 2u;
        if (forceBagRefresh.exchange(false) || (tickCounter % bagPeriod == 0)) {
            if (!RefreshBagAndCurrency(world) && !cachedBagItems.empty()) {
                // Inventory replacement can invalidate handles even before a
                // change of session. Drop stale selections and retry promptly.
                cachedBagItems = {};
                lastBagHash = 0;
                ++bagRevision;
                forceBagRefresh = true;
            }
        }
        // Scribe recipe progress (low-frequency ~0.5Hz when healthy, 500ms retry on read failure)
        const ULONGLONG recipeNow = GetTickCount64();
        const ULONGLONG recipeIntervalMs = lastRecipeReadOk ? 2000 : 500;
        if (forceRecipeRefresh.exchange(false) || lastRecipeReadMs == 0 || recipeNow - lastRecipeReadMs >= recipeIntervalMs) {
            lastRecipeReadMs = recipeNow;
            int32_t learned = 0;
            lastRecipeReadOk = ReadRecipeProgress(world, learned);
            cachedLearnedRecipes = lastRecipeReadOk ? learned : 0;
            cachedHasRecipeProgress = lastRecipeReadOk;
        }
        out.gold = cachedGold;
        out.crucibleCurrency = cachedCrucible;
        out.hasRecipeProgress = cachedHasRecipeProgress;
        out.learnedRecipeCount = cachedLearnedRecipes;
        out.totalScribeRecipeCount = static_cast<int32_t>(kScribeRecipeCount);
        out.unlockRecipesInFlight = unlockRecipesInFlight.load();
        out.itemTablesReady = itemTables.ready;
        out.simBridgeReady = simBridgeInstalled;
        out.bagRevision = bagRevision;
        out.bagItems = cachedBagItems; // O(1) refcount copy!

        // Phase 3: Hero TransformComponent world position & facing (single 32B RPM)
        if (compIds.transformComp > 0) {
            const ComponentLoc heroTx = GetHeroComponentLoc(proc, world.verEcs, compIds.transformComp, 0x0C);
            if (heroTx.Valid()) {
                uint8_t raw[kTransformCompSize]{};
                if (proc.ReadBytes(heroTx.addr, raw, sizeof(raw))) {
                    int32_t lpos[3]{};
                    std::memcpy(lpos, raw + kOffTransformLPosition, sizeof(lpos));
                    out.heroPosValid = true;
                    out.heroPosX = static_cast<float>(static_cast<double>(lpos[0]) / 65536.0);
                    out.heroPosY = static_cast<float>(static_cast<double>(lpos[1]) / 65536.0);
                    out.heroPosZ = static_cast<float>(static_cast<double>(lpos[2]) / 65536.0);

                    int32_t q0 = 0, q1 = 0, q2 = 0, q3 = 0;
                    uint32_t txFlags = 0;
                    std::memcpy(&q0, raw + kOffTransformLQuatW, sizeof(q0));
                    std::memcpy(&q1, raw + kOffTransformLQuatX, sizeof(q1));
                    std::memcpy(&q2, raw + kOffTransformLQuatY, sizeof(q2));
                    std::memcpy(&q3, raw + kOffTransformLQuatZ, sizeof(q3));
                    std::memcpy(&txFlags, raw + kOffTransformFlags, sizeof(txFlags));

                    if ((txFlags & 1u) != 0u) {
                        const double qw = static_cast<double>(q0);
                        const double qx = static_cast<double>(q1);
                        const double qy = static_cast<double>(q2);
                        const double qz = static_cast<double>(q3);
                        const double norm = std::sqrt(qw * qw + qx * qx + qy * qy + qz * qz);
                        if (norm > 1.0 && std::isfinite(norm)) {
                            const double nw = qw / norm, nx = qx / norm, ny = qy / norm, nz = qz / norm;
                            const double fwdX = 2.0 * (nx * nz + nw * ny);
                            const double fwdZ = 1.0 - 2.0 * (nx * nx + ny * ny);
                            if (std::fabs(fwdX) + std::fabs(fwdZ) > 1e-4) {
                                out.heroYawValid = true;
                                out.heroYaw = static_cast<float>(std::atan2(fwdX, fwdZ));
                            }
                        }
                    } else {
                        // 2D mode: +0x14 stores Q16.16 yaw angle in radians (0=+Z North, +PI/2=+X East)
                        const double rawYaw = static_cast<double>(q2) / 65536.0;
                        if (std::isfinite(rawYaw) && std::fabs(rawYaw) < 100.0) {
                            constexpr double kTwoPi = 6.28318530717958647692;
                            constexpr double kPi = 3.14159265358979323846;
                            double w = std::fmod(rawYaw + kPi, kTwoPi);
                            if (w < 0.0) w += kTwoPi;
                            out.heroYawValid = true;
                            out.heroYaw = static_cast<float>(w - kPi);
                        }
                    }
                } else {
                    int32_t lpos[3]{};
                    if (proc.ReadBytes(heroTx.addr + kOffTransformLPosition, lpos, sizeof(lpos))) {
                        out.heroPosValid = true;
                        out.heroPosX = static_cast<float>(static_cast<double>(lpos[0]) / 65536.0);
                        out.heroPosY = static_cast<float>(static_cast<double>(lpos[1]) / 65536.0);
                        out.heroPosZ = static_cast<float>(static_cast<double>(lpos[2]) / 65536.0);
                    }
                }
            }
        }

        // Phase 3: Nearby Shortcuts Radar (throttled ~2.5Hz when Shortcuts tab active, 0Hz when inactive; instant on manual refresh)
        if (!out.heroPosValid) {
            ClearShortcutList();
            lastShortcutScanMs = 0;
            forceShortcutRefresh.store(false);
            manualShortcutRefresh.store(false);
            shortcutsRefreshing.store(false);
        } else if (shortcutsScanEnabled.load() || forceShortcutRefresh.load() || shortcutFollowUpRefreshMs) {
            const ULONGLONG now = GetTickCount64();
            const bool forced = forceShortcutRefresh.exchange(false);
            const bool manual = manualShortcutRefresh.exchange(false);
            const bool followUpDue = (shortcutFollowUpRefreshMs != 0 && now >= shortcutFollowUpRefreshMs);
            if (followUpDue) {
                shortcutFollowUpRefreshMs = 0;
            }
            if (forced || manual || followUpDue || (shortcutsScanEnabled.load() && (lastShortcutScanMs == 0 || now - lastShortcutScanMs >= 400))) {
                lastShortcutScanMs = now;
                RefreshShortcuts(world, out.heroPosValid, out.heroPosX, out.heroPosY, out.heroPosZ, manual);
                if (!forceShortcutRefresh.load() && !manualShortcutRefresh.load()) {
                    shortcutsRefreshing.store(false);
                }
            }
        }
        out.shortcutBridgeReady = EffectiveCanEditRealm(world.access, activeAccessMode) && simBridgeInstalled && simTargets.shortcutReady;
        out.shortcuts = cachedShortcuts;
        out.shortcutsRevision = shortcutsRevision;
        out.shortcutsRefreshing = shortcutsRefreshing.load();
        out.shortcutsScanSeq = shortcutsScanSeq;

        // Wave 2: World State, Finley Countdown/Restock, Extended Combat Telemetry & QoL
        ReadWorldAndTelemetry(world, out);
    }

    // RealmContents.PrimeStates.Values stores {WorldEvent GUID, bit mask}.
    // LegacyQuestAPI returns zero for a missing key, but an unreadable or
    // changing collection is not evidence that the prison door is closed.
    bool ReadFinleyDoor(uintptr_t frame, bool& opened) const {
        uintptr_t data = 0, realm = 0, states = 0, list = 0;
        auto link = [&](uintptr_t from, size_t offset, uintptr_t& out) {
            return proc.ReadPointer(from + offset, out) && ProcessMemory::IsValidUserAddress(out);
        };
        struct ListHeader { uintptr_t items; int32_t size, version; } before{}, after{};
        uint64_t capacity = 0;
        if (!link(frame, kOffFrameVerifiedData, data) ||
            !link(data, kOffVerifiedDataRealmContents, realm) ||
            !link(realm, kOffRealmPrimeStates, states) ||
            !link(states, kOffPrimeStatesValues, list) ||
            !proc.Read(list + kOffListItems, before) || before.size <= 0 || before.size > 8192 ||
            !ProcessMemory::IsValidUserAddress(before.items) ||
            !proc.Read(before.items + kOffIl2CppArrLength, capacity) ||
            capacity < static_cast<uint64_t>(before.size)) return false;

        struct PrimeState { int64_t id; uint64_t value; };
        std::vector<PrimeState> records(static_cast<size_t>(before.size));
        if (!proc.ReadBytes(before.items + kOffIl2CppArrData, records.data(), records.size() * sizeof(PrimeState)) ||
            !proc.Read(list + kOffListItems, after) || before.items != after.items ||
            before.size != after.size || before.version != after.version) return false;
        bool found = false;
        opened = false;
        for (const auto& event : records) {
            if (event.id != kFinleyInteractionStatesEventGuid) continue;
            if (found) return false;
            found = true;
            opened = (event.value & kFinleyOpenedCellDoorMask) != 0;
        }
        return true;
    }

    // Read all seven activities, including those in streamed-out zones. Require
    // one complete set, never infer a spawn from a scheduled/inactive activity.
    FinleyLocation ReadFinleyLocation(const ActiveWorldContext& world) const {
        const auto& ecs = world.verEcs;
        const int id = compIds.activityAttachments;
        int32_t tick = 0, endTick = 0;
        SparseSetRaw ss{};
        struct Activity {
            uint8_t attachment[0x60];
            int64_t guid;
            int32_t status, type;
        };
        static_assert(sizeof(Activity) == 0x70);
        if (!ecs.valid || ecs.frame != world.verifiedFrame || id <= 0 || id >= ecs.ssLen ||
            !proc.Read(ecs.frame + kOffFrameNumber, tick) || tick <= 0 ||
            !proc.Read(ecs.pSparseSets + size_t(id) * kSparseSetStride, ss) ||
            ss.componentId != id || ss.componentStride != sizeof(Activity) ||
            ss.count < int(kFinleyRoamingSpotCount) || ss.count > 4096 || ss.count > ecs.capacity ||
            ss.denseBlockCapacity <= 0 || ss.denseBlockCapacity > 4096 ||
            ss.denseBlockOffset < 0 || ss.denseBlockOffset > 0x10000 ||
            !ProcessMemory::IsValidUserAddress(ss.denseBlockArray)) return {};
        const int blocks = (ss.count + ss.denseBlockCapacity - 1) / ss.denseBlockCapacity;
        if (blocks > ss.denseBlockArrayCount || blocks > 256) return {};
        std::vector<uintptr_t> pointers(blocks);
        if (!proc.ReadBytes(ss.denseBlockArray, pointers.data(), pointers.size() * sizeof(uintptr_t))) return {};

        constexpr int kRareItemMerchant = 40, kActive = 2;
        const FinleySpotEntry* active = nullptr;
        unsigned seen = 0;
        std::vector<Activity> rows(std::min(ss.count, ss.denseBlockCapacity));
        int remaining = ss.count;
        for (uintptr_t block : pointers) {
            const int count = std::min(remaining, ss.denseBlockCapacity);
            if (!ProcessMemory::IsValidUserAddress(block) ||
                !proc.ReadBytes(block + ss.denseBlockOffset, rows.data(), count * sizeof(Activity))) return {};
            remaining -= count;
            for (int i = 0; i < count; ++i) {
                const auto& row = rows[i];
                if (row.type != kRareItemMerchant) continue;
                const auto* spot = FindFinleySpotByActivityGuid(row.guid);
                if (!spot || spot->kind != FinleySpotKind::Roaming || row.status < 0 || row.status > 6) return {};
                const unsigned bit = 1u << spot->index;
                if (seen & bit) return {};
                seen |= bit;
                if (row.status == kActive) {
                    if (active) return {};
                    active = spot;
                }
            }
        }
        if (seen != (1u << kFinleyRoamingSpotCount) - 1u) return {};
        bool opened = false;
        if (!active && !ReadFinleyDoor(ecs.frame, opened)) return {};
        uint8_t verified = 0;
        if (!proc.Read(ecs.frame + kOffFrameVerified, verified) || verified != 1 ||
            !proc.Read(ecs.frame + kOffFrameNumber, endTick) || endTick != tick) return {};
        if (active) return {FinleyState::ActiveAtSpot, active};
        if (opened) return {FinleyState::Absent, nullptr};
        const auto* cell = GetFinleySpots() + kFinleyRoamingSpotCount;
        return {FinleyState::Trapped, cell};
    }

    // Read-only scan of Quantum.ActivityAttachments for active RunnableArea (Pestilence) outbreaks.
    // Verified in RunnableAreaAPI::AreAnyRunsActive (0x3BECAF0): type == 0x5A (90), status == 2 (Active).
    bool ReadActiveOutbreakCount(const ActiveWorldContext& world, int32_t& outCount) const {
        outCount = 0;
        const auto& ecs = world.verEcs;
        const int id = compIds.activityAttachments;
        struct Activity {
            uint8_t attachment[0x60];
            int64_t guid;
            int32_t status, type;
        };
        static_assert(sizeof(Activity) == 0x70);
        SparseSetRaw ss{};
        if (!ecs.valid || ecs.frame != world.verifiedFrame || id <= 0 || id >= ecs.ssLen ||
            !proc.Read(ecs.pSparseSets + size_t(id) * kSparseSetStride, ss) ||
            ss.componentId != id || ss.componentStride != sizeof(Activity)) {
            return false;
        }
        if (ss.count == 0) {
            outCount = 0;
            return true;
        }
        if (ss.count < 0 || ss.count > 4096 || ss.count > ecs.capacity ||
            ss.denseBlockCapacity <= 0 || ss.denseBlockCapacity > 4096 ||
            ss.denseBlockOffset < 0 || ss.denseBlockOffset > 0x10000 ||
            !ProcessMemory::IsValidUserAddress(ss.denseBlockArray)) {
            return false;
        }
        const int blocks = (ss.count + ss.denseBlockCapacity - 1) / ss.denseBlockCapacity;
        if (blocks > ss.denseBlockArrayCount || blocks > 256) return false;
        std::vector<uintptr_t> pointers(static_cast<size_t>(blocks));
        if (!proc.ReadBytes(ss.denseBlockArray, pointers.data(), pointers.size() * sizeof(uintptr_t))) {
            return false;
        }
        constexpr int32_t kRunnableAreaType = 0x5A; // 90
        constexpr int32_t kActiveStatus = 2;
        std::vector<Activity> rows(static_cast<size_t>(std::min(ss.count, ss.denseBlockCapacity)));
        int remaining = ss.count;
        int32_t activeRuns = 0;
        for (uintptr_t block : pointers) {
            const int count = std::min(remaining, ss.denseBlockCapacity);
            if (!ProcessMemory::IsValidUserAddress(block) ||
                !proc.ReadBytes(block + ss.denseBlockOffset, rows.data(), static_cast<size_t>(count) * sizeof(Activity))) {
                return false;
            }
            remaining -= count;
            for (int i = 0; i < count; ++i) {
                if (rows[static_cast<size_t>(i)].type == kRunnableAreaType &&
                    rows[static_cast<size_t>(i)].status == kActiveStatus) {
                    ++activeRuns;
                }
            }
        }
        outCount = activeRuns;
        return true;
    }

    bool ReadWhispersState(const ActiveWorldContext& world, std::vector<WhisperStateEntry>& outList) const {
        outList.clear();
        size_t wCount = 0;
        const WhisperCatalogEntry* catalog = GetWhispers(&wCount);
        if (!catalog || wCount == 0) {
            return false;
        }

        uintptr_t data = 0, realm = 0, states = 0, psList = 0;
        auto link = [&](uintptr_t from, size_t offset, uintptr_t& outPtr) {
            return proc.ReadPointer(from + offset, outPtr) && ProcessMemory::IsValidUserAddress(outPtr);
        };
        struct ListHeader { uintptr_t items; int32_t size, version; };
        ListHeader psBefore{}, psAfter{};
        uint64_t psCap = 0;
        if (!link(world.verifiedFrame, kOffFrameVerifiedData, data) ||
            !link(data, kOffVerifiedDataRealmContents, realm) ||
            !link(realm, offRealmPrimeStatesDyn, states) ||
            !link(states, kOffPrimeStatesValues, psList) ||
            !proc.Read(psList + kOffListItems, psBefore) ||
            psBefore.size <= 0 || psBefore.size > 16384 ||
            !ProcessMemory::IsValidUserAddress(psBefore.items) ||
            !proc.Read(psBefore.items + kOffIl2CppArrLength, psCap) ||
            psCap < static_cast<uint64_t>(psBefore.size)) {
            return false;
        }

        struct PrimeState { int64_t id; uint64_t value; };
        std::vector<PrimeState> psRecords(static_cast<size_t>(psBefore.size));
        if (!proc.ReadBytes(psBefore.items + kOffIl2CppArrData, psRecords.data(), psRecords.size() * sizeof(PrimeState)) ||
            !proc.Read(psList + kOffListItems, psAfter) ||
            psBefore.items != psAfter.items || psBefore.size != psAfter.size || psBefore.version != psAfter.version) {
            return false;
        }

        std::unordered_map<int64_t, uint64_t> primeMap;
        primeMap.reserve(psRecords.size());
        for (const auto& rec : psRecords) {
            primeMap[rec.id] = rec.value;
        }

        std::vector<uint32_t> featuresByIdx(wCount, 0u);

        // Persisted upgrade features in RealmContents.SerializedStaticData
        uintptr_t ssd = 0;
        if (link(realm, offRealmSerializedStaticDataDyn, ssd)) {
            ListHeader ssdBefore{}, ssdAfter{};
            uint64_t ssdCap = 0;
            if (proc.Read(ssd + kOffListItems, ssdBefore) &&
                ssdBefore.size >= 0 && ssdBefore.size <= 32768 &&
                (ssdBefore.size == 0 || (ProcessMemory::IsValidUserAddress(ssdBefore.items) &&
                 proc.Read(ssdBefore.items + kOffIl2CppArrLength, ssdCap) &&
                 ssdCap >= static_cast<uint64_t>(ssdBefore.size)))) {
                if (ssdBefore.size > 0) {
                    struct SsdEntry { int64_t id; uintptr_t obj; uint64_t pad; };
                    static_assert(sizeof(SsdEntry) == 0x18);
                    std::vector<SsdEntry> ssdRows(static_cast<size_t>(ssdBefore.size));
                    if (proc.ReadBytes(ssdBefore.items + kOffIl2CppArrData, ssdRows.data(), ssdRows.size() * sizeof(SsdEntry)) &&
                        proc.Read(ssd + kOffListItems, ssdAfter) &&
                        ssdBefore.items == ssdAfter.items && ssdBefore.size == ssdAfter.size && ssdBefore.version == ssdAfter.version) {
                        for (const auto& row : ssdRows) {
                            if (row.id < INT32_MIN || row.id > INT32_MAX) continue;
                            const int32_t idx = FindWhisperIndexById(static_cast<int32_t>(row.id));
                            if (idx < 0 || static_cast<size_t>(idx) >= wCount) continue;
                            if (!ProcessMemory::IsValidUserAddress(row.obj)) continue;
                            uint32_t feats = 0;
                            if (proc.Read<uint32_t>(row.obj + offWhisperPersistUnlockedFeaturesDyn, feats)) {
                                featuresByIdx[static_cast<size_t>(idx)] = feats;
                            }
                        }
                    }
                }
            }
        }

        // Streamed-in live override via StreamingSystem.LinkedEntityLookup -> CerimWhisperInstanceData
        if (compIds.cerimWhisperInstanceData > 0 && world.verEcs.valid && world.verEcs.frame == world.verifiedFrame) {
            uintptr_t streamSys = 0, lookupDict = 0, entriesArr = 0;
            int32_t dictCount = 0;
            uint64_t entriesCap = 0;
            if (link(world.verifiedFrame, offFrameStreamingSystemDyn, streamSys) &&
                link(streamSys, offStreamingLinkedLookupDyn, lookupDict) &&
                link(lookupDict, 0x18 /* _entries */, entriesArr) &&
                proc.Read<int32_t>(lookupDict + 0x20 /* _count */, dictCount) &&
                dictCount > 0 && dictCount <= 32768 &&
                proc.Read(entriesArr + kOffIl2CppArrLength, entriesCap) &&
                entriesCap >= static_cast<uint64_t>(dictCount)) {
                struct DictLongEntEntry { int32_t hashCode; int32_t next; int64_t key; EntityRef val; };
                static_assert(sizeof(DictLongEntEntry) == 0x18);
                std::vector<DictLongEntEntry> rows(static_cast<size_t>(dictCount));
                if (proc.ReadBytes(entriesArr + kOffIl2CppArrData, rows.data(), rows.size() * sizeof(DictLongEntEntry))) {
                    const int32_t minStride = static_cast<int32_t>(offWhisperCompUnlockedFeaturesDyn) + 4;
                    for (const auto& row : rows) {
                        if (row.hashCode < 0) continue;
                        if (row.key < INT32_MIN || row.key > INT32_MAX) continue;
                        const int32_t idx = FindWhisperIndexById(static_cast<int32_t>(row.key));
                        if (idx < 0 || static_cast<size_t>(idx) >= wCount) continue;
                        const ComponentLoc loc = GetEntityComponentLoc(
                            proc, world.verEcs, row.val, compIds.cerimWhisperInstanceData, minStride);
                        if (!loc.Valid()) continue;
                        uint32_t liveFeats = 0;
                        if (proc.Read<uint32_t>(loc.addr + offWhisperCompUnlockedFeaturesDyn, liveFeats)) {
                            featuresByIdx[static_cast<size_t>(idx)] = liveFeats;
                        }
                    }
                }
            }
        }

        outList.reserve(wCount);
        for (size_t i = 0; i < wCount; ++i) {
            const auto& w = catalog[i];
            WhisperStateEntry entry{};
            entry.catalogIndex = static_cast<int32_t>(i);
            entry.whisperId = w.id;
            entry.guid = w.mapGuid;
            const bool isSacrament = (w.id == -1015200351);
            auto it = primeMap.find(static_cast<int64_t>(w.id));
            const bool activated = isSacrament || (it != primeMap.end() && it->second >= 1);
            const bool fastTravel = activated && (w.isPrimary || ((featuresByIdx[i] & 2u) != 0u));
            entry.unlocked = activated;
            entry.fastTravelUnlocked = fastTravel;
            entry.unlockStateKnown = true;
            entry.distanceToHero = 0.0f;
            outList.push_back(entry);
        }
        return true;
    }

    void UpdateWhispersState(const ActiveWorldContext& world, LiveSnapshot& out) {
        const ULONGLONG now = GetTickCount64();
        const bool forced = forceWhispersRefresh.exchange(false);
        if (forced || !cachedWhispers || now >= nextWhispersReadMs) {
            std::vector<WhisperStateEntry> fresh;
            bool ok = ReadWhispersState(world, fresh);
            if (!ok) {
                ok = ReadWhispersState(world, fresh);
            }
            if (ok) {
                bool changed = (!cachedWhispers || cachedWhispers->size() != fresh.size());
                if (!changed) {
                    for (size_t i = 0; i < fresh.size(); ++i) {
                        const auto& a = (*cachedWhispers)[i];
                        const auto& b = fresh[i];
                        if (a.unlocked != b.unlocked ||
                            a.fastTravelUnlocked != b.fastTravelUnlocked ||
                            a.unlockStateKnown != b.unlockStateKnown) {
                            changed = true;
                            break;
                        }
                    }
                }
                if (changed) {
                    ++cachedWhispersRev;
                }
                cachedWhispers = std::make_shared<const std::vector<WhisperStateEntry>>(std::move(fresh));
                nextWhispersReadMs = now + 400;
            } else {
                nextWhispersReadMs = now + 100;
            }
        }

        if (cachedWhispers && out.heroPosValid) {
            size_t wCount = 0;
            const WhisperCatalogEntry* catalog = GetWhispers(&wCount);
            if (catalog && cachedWhispers->size() == wCount) {
                auto withDist = std::make_shared<std::vector<WhisperStateEntry>>(*cachedWhispers);
                for (size_t i = 0; i < wCount; ++i) {
                    const auto& w = catalog[i];
                    (*withDist)[i].distanceToHero = std::hypot(w.x - out.heroPosX, w.z - out.heroPosZ);
                }
                out.whispers = std::move(withDist);
            } else {
                out.whispers = cachedWhispers;
            }
        } else {
            out.whispers = cachedWhispers;
        }
        out.whispersRevision = cachedWhispersRev;
    }

    void UpdateFinleyLocation(const ActiveWorldContext& world, LiveSnapshot& out) {
        const auto now = GetTickCount64();
        if (now >= nextFinleyReadMs) {
            finleyLocation = ReadFinleyLocation(world);
            // The simulation can advance during the block reads. Retry once
            // before clearing the pin, then back off if the data is unavailable.
            if (finleyLocation.state == FinleyState::Unknown && compIds.activityAttachments > 0)
                finleyLocation = ReadFinleyLocation(world);
            nextFinleyReadMs = now + (finleyLocation.state == FinleyState::Unknown ? 100 : 400);
        }
        auto& f = out.finley;
        f.state = finleyLocation.state;
        f.liveStateResolved = f.state != FinleyState::Unknown;
        f.dataReady = f.liveStateResolved || f.dailyResetSecondsRemaining >= 0;
        f.trappedUnlockedBit = f.state == FinleyState::ActiveAtSpot || f.state == FinleyState::Absent;
        const auto* spot = finleyLocation.spot;
        f.activeSpotIndex = spot && f.state == FinleyState::ActiveAtSpot ? spot->index : -1;
        f.activeActivityGuid = spot ? spot->activityGuid : 0;
        if (spot) {
            const auto nearest = ResolveNearestFastTravelWhisper(spot, out);
            f.nearestWhisperId = nearest.whisper ? nearest.whisper->id : 0;
        } else {
            f.nearestWhisperId = 0;
        }
        f.x = spot ? spot->x : 0;
        f.y = spot ? spot->y : 0;
        f.z = spot ? spot->z : 0;
        f.dx = f.dy = f.dz = f.distanceToHero = 0;
        if (spot) {
            if (out.heroPosValid) {
                f.dx = f.x - out.heroPosX;
                f.dy = f.y - out.heroPosY;
                f.dz = f.z - out.heroPosZ;
                f.distanceToHero = std::hypot(f.dx, f.dy, f.dz);
            }
            f.statusNoteZh = spot->landmarkTipZh;
            f.statusNoteEn = spot->landmarkTipEn;
        } else if (f.state == FinleyState::Absent) {
            f.statusNoteZh = L"芬利已获救，当前没有激活的游荡点。";
            f.statusNoteEn = L"Finley has been rescued. No roaming stop is active.";
        } else {
            f.statusNoteZh = L"等待当前世界的芬利活动数据。";
            f.statusNoteEn = L"Waiting for Finley's activity data in this realm.";
        }
    }

    void ReadWorldAndTelemetry(const ActiveWorldContext& world, LiveSnapshot& out) {
        // A shared realm may contain only player 1. The mask alone cannot
        // establish that world edits or solo-only controls are available.
        const bool isSolo = CanEditRealmWorld(world);
        out.isSoloRealm = isSolo;

        int32_t frameNum = 0;
        proc.Read<int32_t>(world.verifiedFrame + kOffFrameNumber, frameNum);
        out.combat.simTick = frameNum;
        out.predictionLead.reset();
        if (world.access == WorldAccess::Coop && frameNum > 0) {
            // Only compare local frames while the verified tick remains stable.
            int32_t predicted = 0, end = 0;
            if (proc.Read(world.predictedFrame + kOffFrameNumber, predicted) && predicted >= frameNum &&
                proc.Read(world.verifiedFrame + kOffFrameNumber, end) && end == frameNum) {
                out.predictionLead = predicted - frameNum;
            }
        }

        uintptr_t globals = 0;
        const bool hasGlobals =
            proc.ReadPointer(world.verifiedFrame + kOffFrameGlobals, globals) &&
            ProcessMemory::IsValidUserAddress(globals);
        uintptr_t predictedGlobals = 0;
        const bool canEditGlobals = isSolo && hasGlobals &&
            proc.ReadPointer(world.predictedFrame + kOffFrameGlobals, predictedGlobals) &&
            ProcessMemory::IsValidUserAddress(predictedGlobals);

        if (hasGlobals) {
            // GameTimeScale & RealmDifficulty
            int64_t timeScaleFp = kFpOne;
            if (proc.Read<int64_t>(globals + kOffGlobalsGameTimeScale, timeScaleFp)) {
                out.combat.gameTimeScale = FpRawToFloat(timeScaleFp);
            }
            uint8_t diff = 0;
            if (proc.Read<uint8_t>(globals + kOffGlobalsRealmDifficulty, diff)) {
                out.combat.realmDifficulty = diff;
            }

            // Pestilence / Global Plague Level (_globals_+0xB38) + live RunnableArea outbreaks
            struct RawPlagueState { int64_t globalPlagueFp; int64_t lastSpreadTick; } plague{};
            if (proc.Read<RawPlagueState>(globals + kOffGlobalsPlagueState, plague)) {
                out.pestilence.available = true;
                out.pestilence.globalPlagueLevel = static_cast<int32_t>(plague.globalPlagueFp >> 16);
                out.pestilence.globalPlagueLevelExact = FpRawToFloat(plague.globalPlagueFp);
                out.pestilence.lastSpreadTickTime = plague.lastSpreadTick;
                out.pestilence.active = (out.pestilence.globalPlagueLevel > 0);
            }
            {
                const ULONGLONG now = GetTickCount64();
                if (now >= nextOutbreakReadMs) {
                    int32_t runs = 0;
                    if (ReadActiveOutbreakCount(world, runs)) {
                        cachedActiveOutbreakCount = runs;
                    }
                    nextOutbreakReadMs = now + 400;
                }
                out.pestilence.activeOutbreakCount = cachedActiveOutbreakCount;
                out.pestilence.outbreakActive = (cachedActiveOutbreakCount > 0);
                out.pestilence.cleanseAvailable = isSolo && simBridgeInstalled && simTargets.cleanseWorldReady;
                if (out.pestilence.outbreakActive) {
                    out.pestilence.available = true;
                    out.pestilence.active = true;
                }
            }

            // Realm Time-of-Day (_globals_+0xAE0 PersistentClockData)
            struct RawClockData {
                int64_t gameTimeBase;
                int64_t realTimeOffset;
                int64_t realmRunTimeBase;
                int32_t gameTimeBaseFrame;
                int32_t sessionStartFrame;
                uint8_t isPaused;
            } clock{};
            if (proc.Read<RawClockData>(globals + kOffGlobalsPersistentClock, clock)) {
                out.realmTime.available = true;
                out.realmTime.writable = canEditGlobals;
                out.realmTime.paused = (clock.isPaused != 0);
                // Frame delta ticks (~60Hz sim => 16.6667ms = 166667 .NET ticks per frame)
                int64_t curGameTime = clock.gameTimeBase;
                if (!out.realmTime.paused && frameNum > clock.gameTimeBaseFrame && (frameNum - clock.gameTimeBaseFrame) < 10000000) {
                    curGameTime += static_cast<int64_t>(frameNum - clock.gameTimeBaseFrame) * 166667LL;
                }
                const int64_t modDay = ((curGameTime % kDotNetTicksPerDay) + kDotNetTicksPerDay) % kDotNetTicksPerDay;
                out.realmTime.dayIndex = (curGameTime >= 0) ? (curGameTime / kDotNetTicksPerDay) : 0;
                out.realmTime.hourOfDay = static_cast<float>(static_cast<double>(modDay) / static_cast<double>(kDotNetTicksPerHour));
                out.realmTime.normalizedTime = std::clamp(out.realmTime.hourOfDay / 24.0f, 0.0f, 1.0f);
                ClassifyTimePhase(out.realmTime.hourOfDay, out.realmTime.phaseZh, out.realmTime.phaseEn);

                // Finley daily reset countdown formula (exact local .NET ticks, 07:00 realm local time)
                if (!runtimeCfgOffResolved && il2cpp.IsInitialized()) {
                    runtimeCfgOffResolved = true;
                    uintptr_t frameCls = il2cpp.FindClass(proc, "moon.quantum.forsaken.dll", "Quantum", "Frame");
                    if (frameCls == 0) frameCls = il2cpp.FindClass(proc, "", "Quantum", "Frame");
                    int32_t off = 0;
                    if (frameCls != 0 && il2cpp.GetFieldOffset(proc, frameCls, "_runtimeConfig", off, false) &&
                        off >= 0x300 && off < 0x3B0) {
                        offFrameRuntimeConfigDyn = off;
                    }
                }
                const size_t tryCfgOffs[2] = {
                    offFrameRuntimeConfigDyn > 0 ? static_cast<size_t>(offFrameRuntimeConfigDyn) : size_t(0x370),
                    kOffFrameRuntimeConfig
                };
                for (size_t cfgOff : tryCfgOffs) {
                    uintptr_t rtCfg = 0, userData = 0;
                    if (proc.ReadPointer(world.verifiedFrame + cfgOff, rtCfg) &&
                        ProcessMemory::IsValidUserAddress(rtCfg) &&
                        proc.ReadPointer(rtCfg + 0x10, userData) &&
                        ProcessMemory::IsValidUserAddress(userData)) {
                        int64_t sessionStart = 0, tzOffset = 0;
                        if (proc.Read<int64_t>(userData + 0xA8, sessionStart) &&
                            proc.Read<int64_t>(userData + 0xB0, tzOffset) &&
                            sessionStart > 600000000000000000LL &&
                            sessionStart < 700000000000000000LL) {
                            const int64_t curLocal = sessionStart + curGameTime + clock.realTimeOffset + tzOffset;
                            const int64_t ticksIntoDay = ((curLocal % kDotNetTicksPerDay) + kDotNetTicksPerDay) % kDotNetTicksPerDay;
                            const int64_t resetTick = static_cast<int64_t>(kFinleyDailyResetHour) * kDotNetTicksPerHour;
                            const int64_t remTicks = (ticksIntoDay < resetTick)
                                ? (resetTick - ticksIntoDay)
                                : (kDotNetTicksPerDay - ticksIntoDay + resetTick);
                            out.finley.dailyResetSecondsRemaining = static_cast<int32_t>(remTicks / kDotNetTicksPerSecond);
                            out.finley.timerIsLocalClock = true;
                            break;
                        }
                    }
                }
            }

            // Dynamic Weather (_globals_+0xA80 WeatherSystemState)
            int32_t wSnap[8]{};
            uint8_t wEnabled = 1;
            if (proc.ReadBytes(globals + kOffGlobalsWeatherState + kOffWeatherSnapshot, wSnap, sizeof(wSnap)) &&
                proc.Read<uint8_t>(globals + kOffGlobalsWeatherState + kOffWeatherEnabled, wEnabled)) {
                out.weather.available = true;
                out.weather.writable = canEditGlobals;
                out.weather.dynamicEnabled = (wEnabled != 0);
                out.weather.cloudCover = Q16ToFloat(wSnap[0]);
                out.weather.fogginess = Q16ToFloat(wSnap[1]);
                out.weather.plagued = Q16ToFloat(wSnap[2]);
                out.weather.precipitation = Q16ToFloat(wSnap[3]);
                out.weather.temperature = Q16ToFloat(wSnap[4]);
                out.weather.thunderness = Q16ToFloat(wSnap[5]);
                out.weather.windDirection = Q16ToFloat(wSnap[6]);
                out.weather.windStrength = Q16ToFloat(wSnap[7]);
                DescribeWeather(out.weather);
            }
        }

        // Extended Combat Telemetry: PoiseComponent
        if (compIds.poise > 0) {
            if (!staggerCfgTried && il2cpp.IsInitialized()) {
                staggerCfgTried = true;
                staggerCfgClass = il2cpp.FindClass(proc, "moon.quantum.forsaken.dll", "Quantum", "StaggerConfigData");
                if (staggerCfgClass == 0) {
                    staggerCfgClass = il2cpp.FindClass(proc, "", "Quantum", "StaggerConfigData");
                }
                uintptr_t sf = 0;
                int64_t maxStagFp = 0;
                if (staggerCfgClass != 0 && il2cpp.GetStaticFields(proc, staggerCfgClass, sf) &&
                    proc.Read<int64_t>(sf, maxStagFp) && maxStagFp > 0) {
                    cachedMaxPoise = FpRawToFloat(maxStagFp);
                }
            }
            const ComponentLoc poiseLoc = GetHeroComponentLoc(proc, world.verEcs, compIds.poise, kPoiseComponentSize);
            if (poiseLoc.Valid()) {
                int64_t stagFp = 0;
                if (proc.Read<int64_t>(poiseLoc.addr + kOffPoiseStagger, stagFp)) {
                    out.combat.available = true;
                    out.combat.poise = FpRawToFloat(stagFp);
                    out.combat.maxPoise = cachedMaxPoise;
                }
            }
        }

        // Extended Combat Telemetry + Loadout status: HeroComponent fields
        const int32_t heroNeededStride = std::max<int32_t>(
            static_cast<int32_t>(offHeroWeightClassDyn) + 4,
            static_cast<int32_t>(offHeroUtilityRuneSlotsDyn) + 32);
        const ComponentLoc heroLoc = GetHeroComponentLoc(proc, world.verEcs, compIds.hero, heroNeededStride);
        if (heroLoc.Valid()) {
            int64_t expMultFp = kFpOne, loadRatioFp = 0, moveMultFp = kFpOne;
            int32_t weightCls = 0;
            if (proc.Read<int64_t>(heroLoc.addr + offHeroExpMultDyn, expMultFp) &&
                proc.Read<int64_t>(heroLoc.addr + offHeroLoadRatioDyn, loadRatioFp) &&
                proc.Read<int64_t>(heroLoc.addr + offHeroMoveSpeedMultDyn, moveMultFp) &&
                proc.Read<int32_t>(heroLoc.addr + offHeroWeightClassDyn, weightCls)) {
                out.combat.available = true;
                out.combat.expMult = FpRawToFloat(expMultFp);
                out.combat.equipLoadRatio = FpRawToFloat(loadRatioFp);
                out.combat.moveSpeedMult = FpRawToFloat(moveMultFp);
                if (weightCls >= 0 && weightCls <= 3) {
                    out.combat.weightClass = static_cast<uint8_t>(weightCls);
                    out.combat.weightClassValid = true;
                }
            }
            uint32_t heroFlags = 0;
            if (proc.Read<uint32_t>(heroLoc.addr + offHeroFlagsDyn, heroFlags)) {
                out.inCombat = (heroFlags & kHeroFlagSelfInCombat) != 0;
            }
            uint8_t rawRuneSlots[32]{};
            if (proc.ReadBytes(heroLoc.addr + offHeroUtilityRuneSlotsDyn, rawRuneSlots, sizeof(rawRuneSlots))) {
                for (size_t i = 0; i < kMaxLoadoutUtilityRunes; ++i) {
                    uint16_t sid = 0;
                    std::memcpy(&sid, rawRuneSlots + i * 4u, sizeof(sid));
                    if (sid != 0) {
                        if (auto it = itemTables.heroRuneIdToGuid.find(sid); it != itemTables.heroRuneIdToGuid.end()) {
                            out.utilityRunes[i] = it->second;
                        }
                    }
                }
            }
        }

        // #23 & #24 Whole-Hero Modifier & Passive-Rune Budgets:
        // 1. Count distinct equipped passive-modifier runes across Utility(8) + active RH(8) + active LH(8) (hard cap 16).
        {
            std::array<int64_t, kMaxItemRunes> rhRunes{};
            std::array<int64_t, kMaxItemRunes> lhRunes{};
            const int32_t rhIdx = std::clamp(out.activeHandIndex, 0, 2);
            const int32_t activeRhSlot = 9 + rhIdx;
            const int32_t activeLhSlot = 5 + ((out.activeOffhandIndex >= 0 && out.activeOffhandIndex <= 2) ? out.activeOffhandIndex : rhIdx);
            for (const auto& it : out.bagItems) {
                if (!it.equipped || !it.hasWeapon) continue;
                if (it.equipSlotIndex == activeRhSlot) {
                    for (size_t k = 0; k < kMaxItemRunes; ++k) rhRunes[k] = it.runes[k].runeGuid;
                } else if (it.equipSlotIndex == activeLhSlot) {
                    for (size_t k = 0; k < kMaxItemRunes; ++k) lhRunes[k] = it.runes[k].runeGuid;
                }
            }
            out.heroPassiveRuneModCount = CountDistinctPassiveModRunes(out.utilityRunes, rhRunes, lhRunes);
            out.heroPassiveRuneCapacity = kHeroPassiveRuneCapacity;
        }
        // 2. Dynamically read Quantum.ModifierComponent.m_modifiers.Count (cap 81 = 0x51), with safe fallback estimate.
        out.heroModifierCapacity = kHeroModifierCapacity;
        out.heroActiveModifierCountLive = false;
        if (compIds.modifier > 0 && hasModifierCompOffset) {
            const ComponentLoc modLoc = GetHeroComponentLoc(
                proc, world.verEcs, compIds.modifier, static_cast<int32_t>(offModifierCompListDyn) + 4);
            uint32_t qlistPtr = 0;
            if (modLoc.Valid() && proc.Read<uint32_t>(modLoc.addr + offModifierCompListDyn, qlistPtr) && qlistPtr != 0) {
                const uintptr_t hdrAddr = ResolveBlockHeapPtr(proc, world.verifiedFrame, qlistPtr);
                QListHeader hdr{};
                if (hdrAddr != 0 && proc.Read<QListHeader>(hdrAddr, hdr) &&
                    hdr.count >= 0 && hdr.count <= 512 && hdr.capacity >= hdr.count && hdr.capacity <= 512) {
                    out.heroActiveModifierCount = hdr.count;
                    out.heroActiveModifierCountLive = true;
                    if (hdr.capacity > 0 && hdr.capacity <= 256) {
                        out.heroModifierCapacity = hdr.capacity;
                    }
                }
            }
        }
        if (!out.heroActiveModifierCountLive) {
            int32_t est = out.heroPassiveRuneModCount;
            for (int64_t tg : out.classTraits) if (tg != 0) ++est;
            for (const auto& it : out.bagItems) {
                if (!it.equipped) continue;
                est += static_cast<int32_t>(it.affixCount);
                if (it.facet.guid != 0 || it.facet.smallRefId != 0) ++est;
                est += static_cast<int32_t>(it.gemCount);
                est += std::min<int32_t>(it.fusionLinks, static_cast<int32_t>(it.gemCount / 2));
            }
            out.heroActiveModifierCount = est;
        }

        // Extended Combat Telemetry: common StatsComponent._Stats_ prefix.
        const ComponentLoc statsLoc = GetHeroComponentLoc(proc, world.verEcs, compIds.stats, kStatsArrayBytes);
        if (statsLoc.Valid()) {
            uint64_t rawStats[kStatsArrayCount]{};
            if (proc.ReadBytes(statsLoc.addr, rawStats, sizeof(rawStats))) {
                out.combat.available = true;
                out.combat.physicalArmor = static_cast<float>(EvalPackedStatDisplay(rawStats[3]));
                out.combat.maxEquipLoad = static_cast<float>(EvalPackedStatDisplay(rawStats[6]));
                out.combat.damage = static_cast<float>(EvalPackedStatDisplay(rawStats[11]));
                out.combat.critMultiplier = static_cast<float>(EvalPackedStatDisplay(rawStats[21]));
                out.combat.critChancePct = static_cast<float>(EvalPackedStatDisplay(rawStats[23]));
                out.combat.fireArmor = static_cast<float>(EvalPackedStatDisplay(rawStats[24]));
                out.combat.lightningArmor = static_cast<float>(EvalPackedStatDisplay(rawStats[25]));
                out.combat.plagueArmor = static_cast<float>(EvalPackedStatDisplay(rawStats[26]));
                out.combat.iceArmor = static_cast<float>(EvalPackedStatDisplay(rawStats[27]));
                out.combat.elementalArmor = static_cast<float>(EvalPackedStatDisplay(rawStats[36]));
                out.combat.moveSpeed = static_cast<float>(EvalPackedStatDisplay(rawStats[45]));
                out.combat.equipLoad = static_cast<float>(EvalPackedStatDisplay(rawStats[53]));
                out.combat.poiseDefense = static_cast<float>(EvalPackedStatDisplay(rawStats[55]));
                out.combat.incomingExpBonus = static_cast<float>(EvalPackedStatDisplay(rawStats[57]));
                out.combat.attackSpeed = static_cast<float>(EvalPackedStatDisplay(rawStats[72]));
                out.combat.armor = static_cast<float>(EvalPackedStatDisplay(rawStats[108]));
                out.combat.itemDropBonus = static_cast<float>(EvalPackedStatDisplay(rawStats[126]));
                if (out.combat.armor > 0.0f) {
                    out.combat.damageReduction = std::clamp(out.combat.armor / (out.combat.armor + 1000.0f) * 100.0f, 0.0f, 85.0f);
                }
            }
        }

        // Active Zone Name derived from Hero position via shortcut_catalog bounds
        if (out.heroPosValid) {
            if (const ZoneBoxEntry* z = FindZoneByPos(out.heroPosX, out.heroPosY, out.heroPosZ)) {
                out.combat.activeZoneZh = z->zoneZh ? z->zoneZh : L"";
                out.combat.activeZoneEn = z->zoneEn ? z->zoneEn : L"";
            }
        }

        // Whispers must be sampled BEFORE Finley so nearestWhisperId picks a fast-travel-unlocked (Yellow) Whisper.
        UpdateWhispersState(world, out);

        // Finley Snapshot (safe read-only status + verified SimBridge v8 restock capability)
        UpdateFinleyLocation(world, out);
        out.finley.liveStockReadOnly = true;
        out.finley.canRelocate = false;       // DEFER
        out.finley.canTeleportTo = false;     // DEFER (raw cross-chunk warp is UNSAFE)
        out.finley.canRestock = isSolo && simBridgeInstalled && simTargets.vendorRestockReady;
        out.vendorsCanRestock = out.finley.canRestock;

        // QoL Toggles state & live capability flags
        const bool qolBridgeOk = isSolo && simBridgeInstalled;
        out.qol.infinitePoiseAvailable = qolBridgeOk && (compIds.poise > 0);
        out.qol.ignoreItemReqsAvailable = qolBridgeOk;
        out.qol.ignoreTraitReqsAvailable = canEditGlobals;
        out.qol.keepItemsOnDeathAvailable = qolBridgeOk;
        out.qol.forceTornDropsAvailable = qolBridgeOk;
        out.qol.losslessFishingAvailable = canEditGlobals;
        out.qol.rareOnlyFishingAvailable = canEditGlobals;
        out.qol.instagibAvailable = CanUseInstagib(world);
        out.qol.weightless = qolWeightless.load();
        out.qol.weightlessAvailable = qolBridgeOk && compIds.stats > 0 && compIds.hero > 0 && compIds.stamina > 0;
        out.qol.speedMultEnabled = false;
        out.qol.speedMultAvailable = false;
        out.qol.speedMultiplier = 1.0f;
        out.qol.noFallDamage = false;
        out.qol.noFallDamageAvailable = false;
        out.qol.parryWindowMultiplier = std::clamp(qolParryWindowMult.load(), 1.0f, 3.0f);
        out.qol.parryWindowAvailable = qolBridgeOk && simTargets.fnFindAsset != 0 && simTargets.findAssetSlot != 0;
        out.qol.gatherDropMultiplier = std::clamp(qolGatherDropMult.load(), kMinGatherDropMultiplier, kMaxGatherDropMultiplier);
        if (!gatherLootOffsetsResolved && il2cpp.IsInitialized()) {
            ResolveGatherLootFieldOffsets();
        }
        out.qol.gatherDropAvailable = qolBridgeOk &&
            simTargets.fnFindAsset != 0 && simTargets.findAssetSlot != 0 &&
            gatherLootOffsetsResolved;
        const bool canEditPersonal = EffectiveCanEditHero(world.access, activeAccessMode);
        out.qol.expMultiplier = std::clamp(qolExpMult.load(), kMinExpMultiplier, kMaxExpMultiplier);
        out.qol.expMultiplierAvailable = canEditPersonal && compIds.hero > 0;
        out.qol.insightMultiplier = std::clamp(qolInsightMult.load(), kMinInsightMultiplier, kMaxInsightMultiplier);
        out.qol.insightMultiplierAvailable = canEditPersonal && compIds.stats > 0;
        out.loadoutsAvailable = isSolo && simBridgeInstalled && simTargets.loadoutReady;
    }

    void ApplyDemoCommands() {
        std::deque<TrainerCommand> pending;
        {
            SrwExclusiveLock guard(commandLock);
            pending.swap(commandQueue);
        }
        for (const auto& cmd : pending) {
            switch (cmd.type) {
                case TrainerCommand::Type::SetLevel:
                    demoSnap.level = std::clamp(cmd.level, kMinLevel, kMaxLevel);
                    PublishActionFeedback(true, IsEnglish()
                        ? (L"[DEMO] Level set to " + std::to_wstring(demoSnap.level))
                        : (L"[演示] 等级已设为 " + std::to_wstring(demoSnap.level)));
                    break;
                case TrainerCommand::Type::SetGold:
                    demoSnap.gold = std::clamp(cmd.value, 0, kMaxCurrency);
                    PublishActionFeedback(true, Tr(L"[演示] 金币已更新", L"[DEMO] Gold updated"));
                    break;
                case TrainerCommand::Type::AddGold:
                    demoSnap.gold = std::clamp<int64_t>(static_cast<int64_t>(demoSnap.gold) + cmd.value, 0, kMaxCurrency);
                    PublishActionFeedback(true, Tr(L"[演示] 金币已增减", L"[DEMO] Gold adjusted"));
                    break;
                case TrainerCommand::Type::SetCrucibleCurrency:
                    demoSnap.crucibleCurrency = std::clamp(cmd.value, 0, kMaxCurrency);
                    PublishActionFeedback(true, Tr(L"[演示] 试炼货币已更新", L"[DEMO] Crucible currency updated"));
                    break;
                case TrainerCommand::Type::SetCerimCoreCurrency:
                    demoSnap.cerimCoreCurrency = std::clamp(cmd.value, 0, kMaxCerimCoreCurrency);
                    PublishActionFeedback(true, Tr(L"[演示] 圣痕核心已更新", L"[DEMO] Cerim Core updated"));
                    break;
                case TrainerCommand::Type::AddCerimCoreCurrency:
                    demoSnap.cerimCoreCurrency = std::clamp<int64_t>(static_cast<int64_t>(demoSnap.cerimCoreCurrency) + cmd.value, 0, kMaxCerimCoreCurrency);
                    PublishActionFeedback(true, Tr(L"[演示] 圣痕核心已增减", L"[DEMO] Cerim Core adjusted"));
                    break;
                case TrainerCommand::Type::UnlockAllScribeRecipes:
                    demoSnap.learnedRecipeCount = demoSnap.totalScribeRecipeCount;
                    unlockRecipesInFlight = false;
                    PublishActionFeedback(true, Tr(L"[演示] 已模拟解锁配方", L"[DEMO] Recipe unlock simulated"));
                    break;
                case TrainerCommand::Type::ForceRestockAllVendors:
                    PublishActionFeedback(true, Tr(L"[演示] 已模拟补货芬利及全部商人", L"[DEMO] Simulated restock of Finley & all vendors"));
                    break;
                case TrainerCommand::Type::UnlockAllCerimCores:
                    PublishActionFeedback(true, Tr(
                        L"[演示] 已模拟安全解锁 48 个合法塞利姆核心（39 商店 + 9 Boss脓液）",
                        L"[DEMO] Simulated safe unlock of 48 Cerim Cores (39 shop + 9 boss ichor)"));
                    break;
                case TrainerCommand::Type::CleansePestilence:
                    demoSnap.pestilence.outbreakActive = false;
                    demoSnap.pestilence.activeOutbreakCount = 0;
                    PublishActionFeedback(true, Tr(
                        L"[演示] 已模拟清除所有活跃瘟疫爆发",
                        L"[DEMO] Simulated cleansing all active Pestilence outbreaks"));
                    break;
                case TrainerCommand::Type::TransformBagItem: {
                    const auto& req = cmd.transformReq;
                    auto updatedBag = std::make_shared<std::vector<BagItemSnapshot>>(
                        demoSnap.bagItems.begin(), demoSnap.bagItems.end());
                    bool found = false;
                    for (auto& it : *updatedBag) {
                        if (it.itemRef != req.itemRef) continue;
                        if (req.expectedGuid != 0 && it.itemGuid != req.expectedGuid) continue;
                        found = true;
                        const CatalogItem* curInfo = FindCatalogItemByGuid(it.itemGuid);
                        const CatalogItem* tgtInfo = FindCatalogItemByGuid(req.targetGuid);
                        const ItemCat curCat = curInfo ? curInfo->cat : req.currentCategory;
                        const ItemCat tgtCat = tgtInfo ? tgtInfo->cat : req.targetCategory;
                        if (it.equipped && (curCat != tgtCat || (IsWeaponOrShieldCategory(curCat) && req.targetGuid != it.itemGuid))) {
                            PublishActionFeedback(false, Tr(
                                L"[演示] 已装备武器/跨类型装备禁止就地替换（#23），请先卸下",
                                L"[DEMO] Unequip weapon or cross-category item before transform (#23)"));
                            break;
                        }
                        it.itemGuid = req.targetGuid;
                        if (req.level >= kMinItemLevel && req.level <= kMaxItemLevel) {
                            it.level = req.level;
                            it.creationLevel = req.level;
                        }
                        if (req.rarity <= 3) {
                            it.rarity = req.freeMode ? req.rarity
                                : (tgtInfo && tgtInfo->isUnique ? tgtInfo->uniqueRarity
                                   : static_cast<uint8_t>(std::clamp<int32_t>(req.rarity, 0, std::max<int32_t>(0, QueryItemCapabilities(req.targetGuid, tgtCat).maxSafeForcedRarity))));
                        }
                        if (req.resetAffixes) {
                            it.affixes = {};
                            it.affixCount = 0;
                        }
                        if (IsWeaponOrShieldCategory(tgtCat) && (!req.freeMode || req.clearIncompatibleRunes)) {
                            const int targetUnlocked = (tgtInfo && tgtInfo->isTwoHanded) ? 8 : 4;
                            for (size_t r = 0; r < kMaxItemRunes; ++r) {
                                const bool compat = it.runes[r].runeGuid != 0 && tgtInfo &&
                                    IsRuneCompatibleWithWeaponClass(it.runes[r].runeGuid, tgtInfo->weaponClass);
                                if (!compat) {
                                    it.runes[r].runeGuid = 0;
                                    it.runes[r].smallRefId = 0;
                                    it.runes[r].unlocked = (r < static_cast<size_t>(targetUnlocked));
                                    it.runes[r].flags = it.runes[r].unlocked ? 0x02u : 0x00u;
                                }
                            }
                        }
                        demoSnap.bagItems = SharedBagList(std::move(updatedBag));
                        ++bagRevision;
                        PublishActionFeedback(true, Tr(L"[演示] 物品模板已替换", L"[DEMO] Item template replaced"));
                        break;
                    }
                    if (!found) PublishActionFeedback(false, Tr(L"[演示] 未找到指定槽位", L"[DEMO] Bag slot not found"));
                    break;
                }
                case TrainerCommand::Type::SetBagItemAffixes: {
                    const auto& req = cmd.affixesReq;
                    auto updatedBag = std::make_shared<std::vector<BagItemSnapshot>>(
                        demoSnap.bagItems.begin(), demoSnap.bagItems.end());
                    bool found = false;
                    for (auto& it : *updatedBag) {
                        if (it.itemRef != req.itemRef) continue;
                        if (req.expectedGuid != 0 && it.itemGuid != req.expectedGuid) continue;
                        found = true;
                        it.hasEnchantment = true;
                        it.affixes = {};
                        size_t n = 0;
                        for (const auto& a : req.affixes) {
                            if (n >= kMaxItemAffixes || !a.guid) continue;
                            it.affixes[n] = {a.guid, static_cast<uint16_t>(n + 1),
                                static_cast<int16_t>(std::clamp<int32_t>(a.exaltStacks, 0, kMaxAffixExalt)),
                                static_cast<int16_t>(std::clamp<int32_t>(a.level, kMinAffixTier, kMaxAffixTier))};
                            ++n;
                        }
                        it.affixCount = static_cast<uint8_t>(n);
                        if (req.setFacet) {
                            it.facet = {req.facet.guid, req.facet.guid ? uint16_t(30) : uint16_t(0), req.facet.exaltStacks, req.facet.level};
                        }
                        demoSnap.bagItems = SharedBagList(std::move(updatedBag));
                        ++bagRevision;
                        PublishActionFeedback(true, Tr(L"[演示] 词条已更新", L"[DEMO] Affixes updated"));
                        break;
                    }
                    if (!found) PublishActionFeedback(false, Tr(L"[演示] 未找到指定槽位", L"[DEMO] Bag slot not found"));
                    break;
                }
                case TrainerCommand::Type::EditBagItemStats: {
                    const auto& req = cmd.statsReq;
                    auto updatedBag = std::make_shared<std::vector<BagItemSnapshot>>(
                        demoSnap.bagItems.begin(), demoSnap.bagItems.end());
                    bool found = false;
                    for (auto& it : *updatedBag) {
                        if (it.itemRef != req.itemRef) continue;
                        if (req.expectedGuid != 0 && it.itemGuid != req.expectedGuid) continue;
                        const CatalogItem* info = FindCatalogItemByGuid(it.itemGuid);
                        const ItemCat cat = info ? info->cat : ItemCat::Other;
                        const ItemCapabilities caps = QueryItemCapabilities(it.itemGuid, cat);
                        if (req.setLevel) {
                            it.level = static_cast<uint8_t>(std::clamp<int32_t>(req.level, kMinItemLevel, kMaxItemLevel));
                        }
                        if (req.setCreationLevel) {
                            it.creationLevel = static_cast<uint8_t>(std::clamp<int32_t>(req.creationLevel, kMinItemLevel, kMaxItemLevel));
                        }
                        if (req.setSeed) {
                            it.seed = req.seed;
                        }
                        if (req.setRarity) {
                            if (req.freeMode) it.rarity = static_cast<uint8_t>(std::clamp<int32_t>(req.rarity, 0, 3));
                            else if (info && info->isUnique) it.rarity = info->uniqueRarity;
                            else it.rarity = static_cast<uint8_t>(std::clamp<int32_t>(
                                req.rarity, 0, std::max<int32_t>(0, caps.maxSafeForcedRarity)));
                        }
                        if (req.setCount) {
                            it.count = static_cast<uint16_t>(std::clamp<int32_t>(req.count, 1, 9999));
                        }
                        if (req.repairDurability && it.hasDurability) {
                            it.durability = it.maxDurability > 0 ? it.maxDurability : 100;
                        } else if (req.setDurability && it.hasDurability) {
                            const int32_t capDur = req.freeMode ? std::max<int32_t>(it.maxDurability, 10000) : std::max<int32_t>(it.maxDurability, 100);
                            it.durability = std::clamp<int32_t>(req.durability, 0, capDur);
                            if (it.durability > it.maxDurability) it.maxDurability = it.durability;
                        }
                        if (req.setExtraGemSlots) {
                            it.extraGemSlots = static_cast<uint8_t>(std::clamp<int32_t>(req.extraGemSlots, 0, kMaxExtraGemSlots));
                        }
                        if (req.setPotentialGemSlots) {
                            it.potentialGemSlots = static_cast<uint8_t>(std::clamp<int32_t>(req.potentialGemSlots, 0, kMaxPotentialGemSlots));
                        }
                        if (req.setStoredPotential) {
                            it.storedPotential = std::clamp<int32_t>(req.storedPotential, 0, kMaxStoredPotential);
                        }
                        if (req.setFusionLinks || req.setExtraGemSlots) {
                            const uint8_t links = req.setFusionLinks
                                ? std::min<uint8_t>(req.fusionLinks, kMaxFusionLinks)
                                : it.fusionLinks;
                            it.fusionLinks = EffectiveFusionLinks(info, it.rarity, it.extraGemSlots, links);
                        }
                        demoSnap.bagItems = SharedBagList(std::move(updatedBag));
                        ++bagRevision;
                        PublishActionFeedback(true, Tr(L"[演示] 物品属性已更新", L"[DEMO] Item stats updated"));
                        found = true;
                        break;
                    }
                    if (!found) PublishActionFeedback(false, Tr(L"[演示] 未找到指定槽位", L"[DEMO] Bag slot not found"));
                    break;
                }
                case TrainerCommand::Type::SetBagItemRunes: {
                    auto updatedBag = std::make_shared<std::vector<BagItemSnapshot>>(
                        demoSnap.bagItems.begin(), demoSnap.bagItems.end());
                    bool found = false;
                    for (auto& it : *updatedBag) {
                        if (it.itemRef != cmd.runesReq.itemRef) continue;
                        if (!it.hasWeapon) {
                            PublishActionFeedback(false, Tr(L"[演示] 该物品无符文槽", L"[DEMO] Item has no rune slots"));
                            found = true;
                            break;
                        }
                        auto nextRunes = it.runes;
                        for (const auto& r : cmd.runesReq.runes) {
                            if (r.slot >= kMaxItemRunes) continue;
                            const bool wasStatic = (nextRunes[r.slot].flags & 0x01u) != 0;
                            nextRunes[r.slot].slot = r.slot;
                            nextRunes[r.slot].runeGuid = r.runeGuid;
                            nextRunes[r.slot].smallRefId = r.runeGuid ? static_cast<uint16_t>(r.slot + 1) : 0;
                            nextRunes[r.slot].unlocked = r.unlocked || (r.runeGuid != 0);
                            nextRunes[r.slot].flags = wasStatic && cmd.runesReq.freeMode
                                ? static_cast<uint8_t>((nextRunes[r.slot].unlocked ? 0x02u : 0u) | 0x04u)
                                : static_cast<uint8_t>(nextRunes[r.slot].unlocked ? 0x02u : 0x00u);
                        }
                        bool dup = false;
                        if (!cmd.runesReq.freeMode) {
                            for (size_t i = 0; i < kMaxItemRunes && !dup; ++i) {
                                if (!nextRunes[i].runeGuid) continue;
                                for (size_t j = i + 1; j < kMaxItemRunes; ++j) {
                                    if (nextRunes[j].runeGuid == nextRunes[i].runeGuid) { dup = true; break; }
                                }
                            }
                        }
                        if (dup) {
                            PublishActionFeedback(false, Tr(L"[演示] 原版模式禁止重复符文", L"[DEMO] Duplicate rune rejected in Vanilla Mode"));
                        } else {
                            it.runes = nextRunes;
                            demoSnap.bagItems = SharedBagList(std::move(updatedBag));
                            ++bagRevision;
                            PublishActionFeedback(true, Tr(L"[演示] 符文已更新", L"[DEMO] Runes updated"));
                        }
                        found = true;
                        break;
                    }
                    if (!found) PublishActionFeedback(false, Tr(L"[演示] 未找到指定槽位", L"[DEMO] Bag slot not found"));
                    break;
                }
                case TrainerCommand::Type::SetBagItemGems: {
                    auto updatedBag = std::make_shared<std::vector<BagItemSnapshot>>(
                        demoSnap.bagItems.begin(), demoSnap.bagItems.end());
                    bool found = false;
                    for (auto& it : *updatedBag) {
                        if (it.itemRef != cmd.gemsReq.itemRef) continue;
                        it.gems = {};
                        size_t n = 0;
                        for (const auto& g : cmd.gemsReq.gems) {
                            if (n >= kMaxItemGems) break;
                            if (!g.gemGuid || !g.enchGuid) continue;
                            it.gems[n].gemGuid = g.gemGuid;
                            it.gems[n].gemSmallRefId = static_cast<uint16_t>(n + 1);
                            it.gems[n].enchantment.guid = g.enchGuid;
                            it.gems[n].enchantment.smallRefId = static_cast<uint16_t>(100 + n);
                            const CatalogItem* gCat = FindCatalogItemByGuid(g.gemGuid);
                            const int16_t natLv = gCat
                                ? static_cast<int16_t>(std::clamp<int32_t>((static_cast<int32_t>(gCat->dropLevel) + 1) / 4, kMinGemTier, kMaxAffixTier))
                                : std::clamp<int16_t>(g.level, kMinGemTier, kMaxAffixTier);
                            it.gems[n].enchantment.level = natLv;
                            it.gems[n].enchantment.exaltStacks = std::clamp<int16_t>(g.exaltStacks, 0, kMaxAffixExalt);
                            ++n;
                        }
                        it.gemCount = static_cast<uint8_t>(n);
                        demoSnap.bagItems = SharedBagList(std::move(updatedBag));
                        ++bagRevision;
                        PublishActionFeedback(true, Tr(L"[演示] 宝石已更新", L"[DEMO] Gems updated"));
                        found = true;
                        break;
                    }
                    if (!found) PublishActionFeedback(false, Tr(L"[演示] 未找到指定槽位", L"[DEMO] Bag slot not found"));
                    break;
                }
                case TrainerCommand::Type::CustomizeGear: {
                    const auto& cr = cmd.customizeReq;
                    auto updatedBag = std::make_shared<std::vector<BagItemSnapshot>>(
                        demoSnap.bagItems.begin(), demoSnap.bagItems.end());
                    auto applyToDemoItem = [&](BagItemSnapshot& it, bool isNew) -> bool {
                        const bool transforming = cr.mode == "transform" && cr.targetGuid && cr.targetGuid != it.itemGuid;
                        if (transforming && it.equipped) {
                            const CatalogItem* curI = FindCatalogItemByGuid(it.itemGuid);
                            const CatalogItem* tgtI = FindCatalogItemByGuid(cr.targetGuid);
                            const ItemCat curC = curI ? curI->cat : ItemCat::Other;
                            const ItemCat tgtC = tgtI ? tgtI->cat : ItemCat::Other;
                            if (curC != tgtC || IsWeaponOrShieldCategory(curC)) {
                                PublishActionFeedback(false, Tr(
                                    L"[演示] 已装备武器/跨类型装备禁止就地替换（#23），请先卸下",
                                    L"[DEMO] Unequip weapon or cross-category item before transform (#23)"));
                                return false;
                            }
                        }
                        if (isNew || transforming) {
                            it.itemGuid = cr.targetGuid;
                        }
                        const CatalogItem* info = FindCatalogItemByGuid(it.itemGuid);
                        const ItemCat cat = info ? info->cat : ItemCat::Other;
                        const ItemCapabilities caps = QueryItemCapabilities(it.itemGuid, cat);
                        it.hasStats = true;
                        it.hasEnchantment = true;
                        it.hasDurability = (cat != ItemCat::Ring);
                        if (it.hasDurability && it.maxDurability <= 0) it.maxDurability = 100;
                        if (cr.setLevel) it.level = static_cast<uint8_t>(std::clamp<int32_t>(cr.level, kMinItemLevel, kMaxItemLevel));
                        if (cr.setCreationLevel) it.creationLevel = static_cast<uint8_t>(std::clamp<int32_t>(cr.creationLevel, kMinItemLevel, kMaxItemLevel));
                        if (cr.setSeed) it.seed = cr.seed;
                        if (cr.setCount && caps.isStackable) it.count = std::clamp<uint16_t>(cr.count, 1, 9999);
                        if (cr.freeMode && cr.setRarity) {
                            it.rarity = static_cast<uint8_t>(std::clamp<int32_t>(cr.rarity, 0, 3));
                        } else if (info && info->isUnique) {
                            if (isNew || transforming) it.rarity = info->uniqueRarity;
                        } else if (cr.setRarity) {
                            it.rarity = static_cast<uint8_t>(std::clamp<int32_t>(cr.rarity, 0, std::max<int32_t>(0, caps.maxSafeForcedRarity)));
                        }
                        if (cr.repairDurability && it.hasDurability) it.durability = it.maxDurability;
                        else if (cr.setDurability && it.hasDurability) {
                            const int32_t capDur = cr.freeMode ? std::max<int32_t>(it.maxDurability, 10000) : std::max<int32_t>(it.maxDurability, 100);
                            it.durability = std::clamp<int32_t>(cr.durability, 0, capDur);
                            if (it.durability > it.maxDurability) it.maxDurability = it.durability;
                        }
                        if (cr.setPotentialGemSlots) it.potentialGemSlots = static_cast<uint8_t>(std::clamp<int32_t>(cr.potentialGemSlots, 0, kMaxPotentialGemSlots));
                        if (cr.setStoredPotential) it.storedPotential = std::clamp<int32_t>(cr.storedPotential, 0, kMaxStoredPotential);
                        if (cr.setExtraGemSlots) it.extraGemSlots = static_cast<uint8_t>(std::clamp<int32_t>(cr.extraGemSlots, 0, kMaxExtraGemSlots));
                        const uint8_t links = cr.setFusionLinks ? std::min<uint8_t>(cr.fusionLinks, kMaxFusionLinks) : it.fusionLinks;
                        it.fusionLinks = EffectiveFusionLinks(info, it.rarity, it.extraGemSlots, links);
                        if (cr.setAffixes) {
                            it.affixes = {};
                            size_t n = 0;
                            for (const auto& a : cr.affixes) {
                                if (n >= kMaxItemAffixes || !a.guid) continue;
                                it.affixes[n] = {a.guid, static_cast<uint16_t>(n + 1), a.exaltStacks, a.level};
                                ++n;
                            }
                            it.affixCount = static_cast<uint8_t>(n);
                        }
                        if (cr.hasFacet) {
                            it.facet = {cr.facet.guid, cr.facet.guid ? uint16_t(30) : uint16_t(0), cr.facet.exaltStacks, cr.facet.level};
                        }
                        if (cr.setGems) {
                            it.gems = {};
                            size_t n = 0;
                            for (const auto& g : cr.gems) {
                                if (n >= kMaxItemGems || !g.gemGuid) continue;
                                it.gems[n].gemGuid = g.gemGuid;
                                it.gems[n].gemSmallRefId = static_cast<uint16_t>(n + 1);
                                const CatalogItem* gCat = FindCatalogItemByGuid(g.gemGuid);
                                const int16_t natLv = gCat
                                    ? static_cast<int16_t>(std::clamp<int32_t>((static_cast<int32_t>(gCat->dropLevel) + 1) / 4, kMinGemTier, kMaxAffixTier))
                                    : static_cast<int16_t>(std::clamp<int32_t>(g.level, kMinGemTier, kMaxAffixTier));
                                it.gems[n].enchantment = {g.enchGuid, static_cast<uint16_t>(100 + n), g.exaltStacks, natLv};
                                ++n;
                            }
                            it.gemCount = static_cast<uint8_t>(n);
                        }
                        if (IsWeaponOrShieldCategory(cat)) {
                            it.hasWeapon = true;
                            it.armamentIdx = 1;
                            if (transforming && (!cr.freeMode || cr.clearIncompatibleRunes)) {
                                const int targetUnlocked = (info && info->isTwoHanded) ? 8 : 4;
                                for (size_t r = 0; r < kMaxItemRunes; ++r) {
                                    const bool compat = it.runes[r].runeGuid != 0 && info &&
                                        IsRuneCompatibleWithWeaponClass(it.runes[r].runeGuid, info->weaponClass);
                                    if (!compat) {
                                        it.runes[r].runeGuid = 0;
                                        it.runes[r].smallRefId = 0;
                                        it.runes[r].unlocked = (r < static_cast<size_t>(targetUnlocked));
                                        it.runes[r].flags = it.runes[r].unlocked ? 0x02u : 0x00u;
                                    }
                                }
                            }
                        }
                        if (cr.setRunes && it.hasWeapon) {
                            for (const auto& r : cr.runes) {
                                if (r.slot >= kMaxItemRunes) continue;
                                it.runes[r.slot] = {r.slot, r.runeGuid, r.runeGuid ? static_cast<uint16_t>(r.slot + 1) : uint16_t(0),
                                                    static_cast<uint8_t>((r.unlocked || r.runeGuid) ? 0x02u : 0x00u),
                                                    r.unlocked || (r.runeGuid != 0)};
                            }
                        }
                        return true;
                    };
                    if (cr.mode == "grant_and_forge" && cr.targetGuid != 0) {
                        BagItemSnapshot ni{};
                        const int32_t nextSlot = static_cast<int32_t>(updatedBag->size());
                        ni.slotIndex = nextSlot;
                        ni.itemRef = {100 + nextSlot, 1};
                        ni.itemGuid = cr.targetGuid;
                        ni.count = 1;
                        ni.creationLevel = cr.setCreationLevel ? cr.creationLevel : (cr.setLevel ? cr.level : 40);
                        ni.level = cr.setLevel ? cr.level : 40;
                        ni.seed = cr.setSeed ? cr.seed : (200001 + nextSlot * 7919);
                        ni.durability = 100;
                        ni.maxDurability = 100;
                        for (uint8_t r = 0; r < kMaxItemRunes; ++r) {
                            ni.runes[r].slot = r;
                            ni.runes[r].unlocked = (r < 4);
                            ni.runes[r].flags = (r < 4) ? 0x02u : 0x00u;
                        }
                        if (applyToDemoItem(ni, true)) {
                            updatedBag->push_back(std::move(ni));
                            demoSnap.bagItems = SharedBagList(std::move(updatedBag));
                            ++bagRevision;
                            PublishActionFeedback(true, Tr(L"[演示] 已生成并锻造新装备", L"[DEMO] Granted and forged new item"));
                        }
                    } else {
                        bool found = false;
                        for (auto& it : *updatedBag) {
                            if (it.itemRef != cr.itemRef) continue;
                            if (applyToDemoItem(it, false)) {
                                demoSnap.bagItems = SharedBagList(std::move(updatedBag));
                                ++bagRevision;
                                PublishActionFeedback(true, Tr(L"[演示] 已应用装备定制", L"[DEMO] Gear customization applied"));
                            }
                            found = true;
                            break;
                        }
                        if (!found) PublishActionFeedback(false, Tr(L"[演示] 未找到指定槽位", L"[DEMO] Bag slot not found"));
                    }
                    break;
                }
                case TrainerCommand::Type::ApplyLoadout: {
                    const auto& preset = cmd.loadoutReq;
                    auto updatedBag = std::make_shared<std::vector<BagItemSnapshot>>(
                        demoSnap.bagItems.begin(), demoSnap.bagItems.end());
                    std::vector<ItemRefHandle> usedRefs;
                    int32_t matchedCount = 0;
                    int32_t targetCount = 0;
                    int32_t missingCount = 0;
                    for (const auto& eq : preset.equipment) {
                        if (eq.slot < 0 || eq.slot >= static_cast<int32_t>(kEquipSlotCount)) continue;
                        for (auto& item : *updatedBag) {
                            if (item.equipped && item.equipSlotIndex == eq.slot) {
                                item.equipped = false;
                                item.equipSlotIndex = -1;
                            }
                        }
                        if (eq.empty) continue;
                        ++targetCount;
                        const auto m = MatchLoadoutItemInBag(eq, updatedBag->data(), updatedBag->size(), usedRefs);
                        if (m.tier != LoadoutMatchTier::None && m.bagIndex >= 0) {
                            usedRefs.push_back(m.resolvedRef);
                            auto& picked = (*updatedBag)[static_cast<size_t>(m.bagIndex)];
                            picked.equipped = true;
                            picked.equipSlotIndex = eq.slot;
                            ++matchedCount;
                        } else {
                            ++missingCount;
                        }
                    }
                    demoSnap.bagItems = SharedBagList(std::move(updatedBag));
                    ++bagRevision;
                    demoSnap.activeHandIndex = std::clamp(preset.activeHandIndex, 0, 2);
                    if (preset.boundClassId >= 0 && preset.boundClassId <= kMaxClassId) {
                        demoSnap.activeClassId = preset.boundClassId;
                    }
                    demoSnap.equippedCores = preset.cores;
                    demoSnap.utilityRunes = preset.utilityRunes;
                    if (preset.includeTraits) {
                        demoSnap.classTraits = preset.classTraits;
                    }
                    const std::wstring label = preset.name.empty() ? L"Loadout" : preset.name;
                    PublishActionFeedback(true, IsEnglish()
                        ? (L"[DEMO] Applied loadout '" + label + L"' (" + std::to_wstring(matchedCount) + L"/" +
                           std::to_wstring(targetCount) + L" gear, missing " + std::to_wstring(missingCount) + L")")
                        : (L"[演示] 已切换配装「" + label + L"」（装备 " + std::to_wstring(matchedCount) + L"/" +
                           std::to_wstring(targetCount) + L"，缺件 " + std::to_wstring(missingCount) + L"）"));
                    break;
                }
                case TrainerCommand::Type::SetTimeOfDayHour:
                    demoSnap.realmTime.hourOfDay = std::clamp(cmd.floatVal, 0.0f, 23.99f);
                    demoSnap.realmTime.normalizedTime = demoSnap.realmTime.hourOfDay / 24.0f;
                    ClassifyTimePhase(demoSnap.realmTime.hourOfDay, demoSnap.realmTime.phaseZh, demoSnap.realmTime.phaseEn);
                    PublishActionFeedback(true, IsEnglish()
                        ? (L"[DEMO] Time set to " + demoSnap.realmTime.phaseEn)
                        : (L"[演示] 时间已切换至 " + demoSnap.realmTime.phaseZh));
                    break;
                case TrainerCommand::Type::SetClockPaused:
                    demoSnap.realmTime.paused = cmd.flag;
                    PublishActionFeedback(true, cmd.flag
                        ? Tr(L"[演示] 时钟已冻结", L"[DEMO] Clock paused")
                        : Tr(L"[演示] 时钟已恢复", L"[DEMO] Clock resumed"));
                    break;
                case TrainerCommand::Type::SetWeather:
                    demoSnap.weather = cmd.weatherReq;
                    demoSnap.weather.available = true;
                    demoSnap.weather.writable = true;
                    DescribeWeather(demoSnap.weather);
                    PublishActionFeedback(true, Tr(L"[演示] 天气已更新", L"[DEMO] Weather updated"));
                    break;
                case TrainerCommand::Type::SetWeatherPreset:
                    FillWeatherPreset(cmd.value, demoSnap.weather);
                    demoSnap.weather.available = true;
                    demoSnap.weather.writable = true;
                    PublishActionFeedback(true, demoSnap.weather.dynamicEnabled
                        ? Tr(L"[演示] 已恢复动态天气", L"[DEMO] Dynamic weather resumed")
                        : IsEnglish()
                        ? (L"[DEMO] Weather: " + demoSnap.weather.presetNameEn)
                        : (L"[演示] 天气：" + demoSnap.weather.presetNameZh));
                    break;
                case TrainerCommand::Type::SetWeatherEnabled:
                    demoSnap.weather.dynamicEnabled = cmd.flag;
                    PublishActionFeedback(true, cmd.flag
                        ? Tr(L"[演示] 已恢复动态天气", L"[DEMO] Dynamic weather resumed")
                        : Tr(L"[演示] 已冻结当前天气", L"[DEMO] Weather frozen"));
                    break;
                case TrainerCommand::Type::TriggerShortcut:
                    if (demoSnap.shortcuts) {
                        auto updated = std::make_shared<std::vector<ShortcutSnapshot>>(*demoSnap.shortcuts);
                        bool matched = false;
                        std::wstring label;
                        const bool close = cmd.shortcutAction == ShortcutAction::Close;
                        for (auto& sc : *updated) {
                            if (sc.instanceGuid == cmd.shortcutInstanceGuid) {
                                matched = true;
                                label = IsEnglish() ? sc.descEn : sc.descZh;
                                if (!sc.isDisabled) {
                                    sc.isOpen = !close;
                                    sc.canOpen = !sc.isOpen || sc.kind == ShortcutKind::PushCog;
                                    sc.canClose = sc.isOpen;
                                }
                                break;
                            }
                        }
                        if (matched) {
                            demoSnap.shortcuts = std::move(updated);
                            ++shortcutsRevision;
                            ++shortcutsScanSeq;
                            PublishActionFeedback(true, (close
                                ? Tr(L"[演示] 已关闭捷径：", L"[DEMO] Closed shortcut: ")
                                : Tr(L"[演示] 已开启捷径：", L"[DEMO] Opened shortcut: ")) + label);
                        } else {
                            PublishActionFeedback(false, Tr(L"[演示] 未找到目标捷径", L"[DEMO] Shortcut not found"));
                        }
                    }
                    break;
                default:
                    PublishActionFeedback(true, Tr(L"[演示] 已记录操作（未触碰游戏内存）", L"[DEMO] Action simulated (zero game memory touched)"));
                    break;
            }
        }
    }

    void TickDemoOnce() {
        const ULONGLONG now = GetTickCount64();
        if (!demoInitialized) {
            demoInitialized = true;
            ++worldRevision;
            demoStartMs = now;
            activeAccess = WorldAccess::Local;
            activeAccessMode = CurrentAccessMode();
            shortcutWorldId.store(1);
            bagRevision = 1;
            shortcutsRevision = 1;
            shortcutsScanSeq = 1;
            demoSnap = BuildDemoSnapshot(0, IsEnglish());
            if (demoSnap.shortcuts) {
                auto normalized = std::make_shared<std::vector<ShortcutSnapshot>>(*demoSnap.shortcuts);
                for (auto& sc : *normalized) {
                    if (sc.entityVersion >= 0) {
                        sc.entityVersion = INT32_MIN + 1;
                    }
                }
                demoSnap.shortcuts = std::move(normalized);
            }
        }
        const AccessMode desiredDemoMode = CurrentAccessMode();
        if (desiredDemoMode != activeAccessMode) {
            {
                SrwExclusiveLock guard(commandLock);
                commandQueue.clear();
                costRequest.store(CostRequest::None);
                if (desiredDemoMode == AccessMode::ReadOnly) {
                    lockHp = lockStamina = infiniteFocus = invincible = invisible = infiniteDurability = false;
                    qolInfinitePoise = qolIgnoreItemReqs = qolIgnoreTraitReqs = false;
                    qolKeepItemsOnDeath = qolForceTornDrops = qolLosslessFishing = false;
                    qolRareOnlyFishing = qolInstagib = false;
                    qolWeightless = qolNoFallDamage = qolSpeedMultEnabled = false;
                    qolSpeedMultiplier = 1.0f;
                    qolParryWindowMult = 1.0f;
                    qolGatherDropMult = 1;
                    qolExpMult = 1.0f;
                    qolInsightMult = 1.0f;
                    demoSnap.freeUpgrades = false;
                    writableRevision = realmRevision = 0;
                }
            }
            activeAccessMode = desiredDemoMode;
            ++worldRevision;
        }
        const bool forcedDemo = forceShortcutRefresh.exchange(false);
        const bool manualDemo = manualShortcutRefresh.exchange(false);
        if (forcedDemo || manualDemo) {
            ++shortcutsScanSeq;
            ++shortcutsRevision;
            shortcutsRefreshing.store(false);
        }
        if (activeAccessMode != AccessMode::ReadOnly) {
            ApplyDemoCommands();
            const auto costs = costRequest.exchange(CostRequest::None);
            if (costs != CostRequest::None) demoSnap.freeUpgrades = costs == CostRequest::Enable;
        } else {
            costRequest.store(CostRequest::None);
        }
        LiveSnapshot next = BuildDemoSnapshot(now - demoStartMs, IsEnglish());
        if (activeAccessMode == AccessMode::ReadOnly) {
            next.statusMessage = Tr(L"[演示] 只读模式", L"[DEMO] Read-only");
        } else if (activeAccessMode == AccessMode::RiskAll) {
            next.statusMessage = Tr(L"[演示] 风险模式（允许全部）", L"[DEMO] Risk mode (All allowed)");
        }
        // Preserve user-mutated demo state
        next.level = demoSnap.level;
        next.activeClassId = demoSnap.activeClassId;
        next.activeHandIndex = demoSnap.activeHandIndex;
        next.equippedCores = demoSnap.equippedCores;
        next.utilityRunes = demoSnap.utilityRunes;
        next.classTraits = demoSnap.classTraits;
        next.bagItems = demoSnap.bagItems;
        {
            std::array<int64_t, kMaxItemRunes> rhRunes{}, lhRunes{};
            const int32_t rhIdx = std::clamp(next.activeHandIndex, 0, 2);
            const int32_t activeRhSlot = 9 + rhIdx;
            const int32_t activeLhSlot = 5 + ((next.activeOffhandIndex >= 0 && next.activeOffhandIndex <= 2) ? next.activeOffhandIndex : rhIdx);
            for (const auto& it : next.bagItems) {
                if (!it.equipped || !it.hasWeapon) continue;
                if (it.equipSlotIndex == activeRhSlot) for (size_t k = 0; k < kMaxItemRunes; ++k) rhRunes[k] = it.runes[k].runeGuid;
                else if (it.equipSlotIndex == activeLhSlot) for (size_t k = 0; k < kMaxItemRunes; ++k) lhRunes[k] = it.runes[k].runeGuid;
            }
            next.heroPassiveRuneModCount = CountDistinctPassiveModRunes(next.utilityRunes, rhRunes, lhRunes);
            next.heroPassiveRuneCapacity = kHeroPassiveRuneCapacity;
            int32_t est = next.heroPassiveRuneModCount;
            for (int64_t tg : next.classTraits) if (tg != 0) ++est;
            for (const auto& it : next.bagItems) {
                if (!it.equipped) continue;
                est += static_cast<int32_t>(it.affixCount);
                if (it.facet.guid != 0 || it.facet.smallRefId != 0) ++est;
                est += static_cast<int32_t>(it.gemCount);
                est += std::min<int32_t>(it.fusionLinks, static_cast<int32_t>(it.gemCount / 2));
            }
            next.heroActiveModifierCount = est;
            next.heroModifierCapacity = kHeroModifierCapacity;
            next.heroActiveModifierCountLive = false;
        }
        next.gold = demoSnap.gold;
        next.crucibleCurrency = demoSnap.crucibleCurrency;
        next.cerimCoreCurrency = demoSnap.cerimCoreCurrency;
        next.realmTime = demoSnap.realmTime;
        next.weather = demoSnap.weather;
        next.pestilence.outbreakActive = demoSnap.pestilence.outbreakActive;
        next.pestilence.activeOutbreakCount = demoSnap.pestilence.activeOutbreakCount;
        next.pestilence.cleanseAvailable = (activeAccessMode != AccessMode::ReadOnly);
        if (demoSnap.shortcuts) {
            next.shortcuts = demoSnap.shortcuts;
        }
        next.bagRevision = bagRevision;
        next.shortcutsRevision = shortcutsRevision;
        next.shortcutsRefreshing = shortcutsRefreshing.load();
        next.shortcutsScanSeq = shortcutsScanSeq;
        next.heroYawValid = true;
        {
            constexpr double kTwoPi = 6.28318530717958647692;
            constexpr double kPi = 3.14159265358979323846;
            double w = std::fmod(static_cast<double>(now - demoStartMs) * 0.0005 + kPi, kTwoPi);
            if (w < 0.0) w += kTwoPi;
            next.heroYaw = static_cast<float>(w - kPi);
        }
        next.lockHp = lockHp.load();
        next.lockStamina = lockStamina.load();
        next.infiniteFocus = infiniteFocus.load();
        next.invincible = invincible.load();
        next.invisible = invisible.load();
        next.infiniteDurability = infiniteDurability.load();
        next.freeUpgrades = demoSnap.freeUpgrades;
        next.learnedRecipeCount = demoSnap.learnedRecipeCount;
        next.qol.infinitePoise = qolInfinitePoise.load();
        next.qol.ignoreItemReqs = qolIgnoreItemReqs.load();
        next.qol.ignoreTraitReqs = qolIgnoreTraitReqs.load();
        next.qol.keepItemsOnDeath = qolKeepItemsOnDeath.load();
        next.qol.forceTornDrops = qolForceTornDrops.load();
        next.qol.losslessFishing = qolLosslessFishing.load();
        next.qol.rareOnlyFishing = qolRareOnlyFishing.load();
        next.qol.instagib = qolInstagib.load();
        next.qol.weightless = qolWeightless.load();
        if (next.qol.weightless) {
            next.combat.equipLoad = 0.0f;
            next.combat.equipLoadRatio = 0.0f;
            next.combat.weightClass = 0;
            next.combat.moveSpeedMult = 1.10f;
        }
        next.qol.speedMultEnabled = qolSpeedMultEnabled.load();
        next.qol.speedMultiplier = qolSpeedMultiplier.load();
        next.qol.noFallDamage = qolNoFallDamage.load();
        next.qol.parryWindowMultiplier = qolParryWindowMult.load();
        next.qol.parryWindowAvailable = true;
        next.qol.gatherDropMultiplier = qolGatherDropMult.load();
        next.qol.gatherDropAvailable = true;
        next.qol.expMultiplier = qolExpMult.load();
        next.qol.expMultiplierAvailable = true;
        next.qol.insightMultiplier = qolInsightMult.load();
        next.qol.insightMultiplierAvailable = true;
        if (next.qol.expMultiplier > 1.0f) {
            next.combat.expMult *= next.qol.expMultiplier;
        }
        CommitSnapshot(next);
    }

    void WorkerLoop() {
        if (demoMode.load()) {
            while (CanWork()) {
                TickDemoOnce();
                WaitForSingleObject(wakeEvent, 100);
            }
            return;
        }
        while (CanWork()) {
            TickOnce();
            const DWORD waitMs = (HasAnyActiveOrPendingToggle() || shortcutsScanEnabled.load())
                                     ? kActiveTickIntervalMs
                                     : kIdleTickIntervalMs;
            WaitForSingleObject(wakeEvent, waitMs);
        }

        RestoreAllToggledFlags();
        if (proc.IsAttached() && proc.IsProcessAlive()) {
            // Restoration only needs the original process, even while loading.
            UpgradeLog log{*this};
            for (int i = 0; i < 4 && !upgrades.changes.Restore(proc, gameAssembly.base, &log); ++i) Sleep(10);
            UninstallSimBridge();
        }
        proc.Detach();
        ResetSessionState();
    }

    void PopulateCommonAttachDiag(LiveSnapshot& out) const {
        const auto& diag = proc.LastAttachDiagnostics();
        out.candidatePidCount = diag.candidatePidCount;
        out.processElevated = diag.processElevated;
        out.seDebugEnabled = diag.seDebugEnabled;
        out.unityWindowFound = diag.unityWindowFound;
        out.discoveredExeName = diag.discoveredExeName;
    }

    void PopulateNotAttachedSnapshot(LiveSnapshot& next) const {
        const auto& diag = proc.LastAttachDiagnostics();
        next.connected = false;
        next.inWorld = false;
        next.pid = 0;
        next.attachError = diag.error;
        next.lastAttachWin32Error = diag.lastWin32Error;
        next.candidatePidCount = diag.candidatePidCount;
        next.blockedPid = diag.blockedPid;
        next.processElevated = diag.processElevated;
        next.seDebugEnabled = diag.seDebugEnabled;
        next.unityWindowFound = diag.unityWindowFound;
        next.discoveredExeName = diag.discoveredExeName;
        next.attachDiagnosticDetail = IsEnglish() ? diag.detailEn : diag.detailZh;

        switch (diag.error) {
        case AttachError::OpenProcessAccessDenied:
            next.statusMessage = IsEnglish()
                ? (L"Process Access Denied (PID " + std::to_wstring(diag.blockedPid) +
                   L", E" + std::to_wstring(diag.lastWin32Error) + L")")
                : (L"进程访问被拒 (PID " + std::to_wstring(diag.blockedPid) +
                   L", E" + std::to_wstring(diag.lastWin32Error) + L")");
            break;
        case AttachError::HandleStripped:
            next.statusMessage = IsEnglish()
                ? (L"Process Handle Blocked by AV (PID " + std::to_wstring(diag.blockedPid) + L")")
                : (L"进程句柄被拦截 (PID " + std::to_wstring(diag.blockedPid) + L")");
            break;
        case AttachError::SnapshotFailed:
            next.statusMessage = IsEnglish()
                ? (L"Process Snapshot Failed (E" + std::to_wstring(diag.lastWin32Error) + L")")
                : (L"枚举进程快照失败 (E" + std::to_wstring(diag.lastWin32Error) + L")");
            break;
        case AttachError::OpenProcessFailed:
            next.statusMessage = IsEnglish()
                ? (L"OpenProcess Failed (PID " + std::to_wstring(diag.blockedPid) +
                   L", E" + std::to_wstring(diag.lastWin32Error) + L")")
                : (L"打开游戏进程失败 (PID " + std::to_wstring(diag.blockedPid) +
                   L", E" + std::to_wstring(diag.lastWin32Error) + L")");
            break;
        default:
            next.statusMessage = Tr(L"未检测到游戏", L"Game Not Detected");
            break;
        }
    }

    void HandlePostAttachStripped(LiveSnapshot& next, uint32_t strippedPid, uint32_t win32Err) {
        AppendDiag("ATTACH", "ERROR", L"HandlePostAttachStripped: PID " +
                   std::to_wstring(strippedPid) + L" Win32 E" + std::to_wstring(win32Err));
        ReleaseToggleRequest();
        proc.Detach();
        ResetSessionState();
        proc.SetAttachDiagnostic(
            AttachError::HandleStripped,
            win32Err,
            strippedPid,
            L"已附加到 PID " + std::to_wstring(strippedPid) +
                L" 但读取模块/内存返回拒绝访问 (Win32 E" + std::to_wstring(win32Err) +
                L")；进程句柄权限已被安全软件/内核驱动剥离",
            L"Attached to PID " + std::to_wstring(strippedPid) +
                L" but module/memory read returned Access Denied (Win32 E" + std::to_wstring(win32Err) +
                L"); handle rights were stripped by AV/kernel filter");
        lastAttachAttemptMs = GetTickCount64();
        PopulateNotAttachedSnapshot(next);
        CommitSnapshot(next);
    }

    template<class Yield = decltype(&SwitchToThread)>
    void TickOnce(Yield yield = &SwitchToThread) {
        ++tickCounter;
        proc.EnsurePrivilegeState();

        LiveSnapshot next{};
        for (size_t i = 0; i < next.classInsights.size(); ++i) {
            next.classInsights[i].classId = static_cast<int32_t>(i);
        }

        if (proc.IsAttached() && !proc.IsProcessAlive()) {
            AppendDiag("ATTACH", "INFO", L"Game process exited (PID " + std::to_wstring(proc.Pid()) + L"); detaching");
            proc.Detach();
            proc.ResetAttachDiagnostics();
            ResetSessionState();
            lastAttachAttemptMs = 0;
        }

        if (!proc.IsAttached()) {
            const ULONGLONG now = GetTickCount64();
            if (lastAttachAttemptMs == 0 || now - lastAttachAttemptMs >= 500) {
                lastAttachAttemptMs = now;
                if (proc.AttachByName(kTargetProcessName)) {
                    ResetSessionState();
                    AppendDiag("ATTACH", "INFO", L"Attached to game process PID " + std::to_wstring(proc.Pid()));
                }
            }
        }

        if (!proc.IsAttached()) {
            PopulateNotAttachedSnapshot(next);
            CommitSnapshot(next);
            return;
        }

        next.connected = true;
        next.pid = proc.Pid();
        PopulateCommonAttachDiag(next);

        if (gameAssembly.base == 0) {
            uint32_t modErr = 0;
            if (!proc.GetModuleInfo(kGameAssemblyName, gameAssembly, &modErr)) {
                if (modErr == ERROR_ACCESS_DENIED && proc.IsProcessAlive()) {
                    HandlePostAttachStripped(next, proc.Pid(), modErr);
                    return;
                }
                next.attachError = AttachError::ModuleNotFound;
                next.lastAttachWin32Error = modErr;
                next.blockedPid = 0;
                next.statusMessage = Tr(L"等待 GameAssembly.dll 加载", L"Waiting for GameAssembly.dll");
                next.attachDiagnosticDetail = IsEnglish()
                    ? (L"Attached to PID " + std::to_wstring(next.pid) +
                       L", waiting for GameAssembly.dll to load (Win32 E" + std::to_wstring(modErr) + L")")
                    : (L"已附加到 PID " + std::to_wstring(next.pid) +
                       L"，等待 GameAssembly.dll 加载 (Win32 E" + std::to_wstring(modErr) + L")");
                CommitSnapshot(next);
                return;
            }

            uint16_t mz = 0;
            SetLastError(ERROR_SUCCESS);
            if (!proc.Read<uint16_t>(gameAssembly.base, mz) || mz != 0x5A4DU) {
                const DWORD readErr = GetLastError();
                gameAssembly = {};
                if (readErr == ERROR_ACCESS_DENIED && proc.IsProcessAlive()) {
                    HandlePostAttachStripped(next, proc.Pid(), readErr);
                    return;
                }
                next.attachError = AttachError::ModuleNotFound;
                next.lastAttachWin32Error = readErr;
                next.blockedPid = 0;
                next.statusMessage = Tr(L"等待 GameAssembly.dll 加载", L"Waiting for GameAssembly.dll");
                next.attachDiagnosticDetail = IsEnglish()
                    ? (L"GameAssembly.dll found in PID " + std::to_wstring(next.pid) +
                       L", waiting for PE image to finish mapping (Win32 E" + std::to_wstring(readErr) + L")")
                    : (L"已在 PID " + std::to_wstring(next.pid) +
                       L" 发现 GameAssembly.dll，等待映像完成映射 (Win32 E" + std::to_wstring(readErr) + L")");
                CommitSnapshot(next);
                return;
            }
        }

        if (!EnsureRuntimeResolved()) {
            uint16_t mz = 0;
            SetLastError(ERROR_SUCCESS);
            if (!proc.Read<uint16_t>(gameAssembly.base, mz)) {
                const DWORD readErr = GetLastError();
                if (readErr == ERROR_ACCESS_DENIED && proc.IsProcessAlive()) {
                    HandlePostAttachStripped(next, proc.Pid(), readErr);
                    return;
                }
            }
            next.attachError = AttachError::RuntimeResolveFailed;
            next.lastAttachWin32Error = 0;
            next.blockedPid = 0;
            next.statusMessage = Tr(L"正在解析 IL2CPP 运行时...", L"Resolving IL2CPP runtime...");
            switch (lastResolveStage) {
            case RuntimeResolveStage::Il2CppInit:
                next.attachDiagnosticDetail = Tr(
                    L"已加载 GameAssembly.dll，正在解析 IL2CPP 导出表与程序集表",
                    L"GameAssembly.dll loaded; resolving IL2CPP exports and assembly table");
                break;
            case RuntimeResolveStage::ViewFrameClass:
                next.attachDiagnosticDetail = Tr(
                    L"IL2CPP 已初始化，正在查找 Moon.TheLoop.ViewFrame 类",
                    L"IL2CPP initialized; locating Moon.TheLoop.ViewFrame class");
                break;
            case RuntimeResolveStage::ComponentTypeIdClass:
                next.attachDiagnosticDetail = Tr(
                    L"已定位 ViewFrame，正在查找 Quantum.ComponentTypeId 类",
                    L"ViewFrame found; locating Quantum.ComponentTypeId class");
                break;
            case RuntimeResolveStage::ComponentIdsMap:
                next.attachDiagnosticDetail = Tr(
                    L"已定位 ComponentTypeId，等待游戏初始化组件 ID 映射表",
                    L"ComponentTypeId found; waiting for game to initialize component ID map");
                break;
            default:
                next.attachDiagnosticDetail = Tr(
                    L"正在解析 IL2CPP 运行时元数据...",
                    L"Resolving IL2CPP runtime metadata...");
                break;
            }
            CommitSnapshot(next);
            return;
        }

        if (!localNetworkClass && (lastNetworkLookupMs == 0 || GetTickCount64() - lastNetworkLookupMs >= 1000)) {
            lastNetworkLookupMs = GetTickCount64();
            localNetworkClass = il2cpp.FindClass(proc, "Quantum.Engine.dll", "Photon.Deterministic", "DeterministicNetworkLocal");
        }

        ActiveWorldContext world{};
        bool hasVerified = false;
        bool hasPredicted = false;
        WorldResolveFailure resolveFailure = WorldResolveFailure::None;
        if (!ResolveActiveWorldWithRetry(world, hasVerified, hasPredicted, &resolveFailure, yield)) {
            if (activeAccess == WorldAccess::Local &&
                CurrentAccessMode() == activeAccessMode &&
                IsSoloGraceableFailure(resolveFailure) &&
                consecutiveTransientMisses < kMaxTransientGraceTicks &&
                SameLoadingSession(activeWorld, world)) {
                ++consecutiveTransientMisses;
#ifdef NRFW_COOP_DIAGNOSTICS
                {
                    SrwExclusiveLock guard(snapshotLock);
                    snapshot.traceResolveRetries = traceResolveRetries;
                    snapshot.traceResolveFailures = traceResolveFailures;
                    snapshot.traceLastResolveFailure = WorldResolveFailureName(traceLastResolveFailure);
                    snapshotSeq.fetch_add(1, std::memory_order_release);
                }
                WakeAllConditionVariable(&snapshotCv);
#endif
                return;
            }
            consecutiveTransientMisses = 0;
            UpdateUpgradeCosts(nullptr, next);
            next.hasVerifiedFrame = hasVerified;
            next.hasPredictedFrame = hasPredicted;
            next.inWorld = false;
            next.attachError = AttachError::WaitingForWorld;
            next.lastAttachWin32Error = 0;
            next.blockedPid = 0;
            next.statusMessage = Tr(L"已连接游戏，等待进入世界", L"Attached, Waiting for World");
            next.attachDiagnosticDetail = Tr(
                L"已解析 IL2CPP 运行时，等待角色进入游戏世界",
                L"IL2CPP runtime resolved; waiting for character to enter the world");
            if (lastDiagWorldInWorld || lastDiagResolveFailureCode != static_cast<uint8_t>(resolveFailure)) {
                lastDiagWorldInWorld = false;
                lastDiagResolveFailureCode = static_cast<uint8_t>(resolveFailure);
                const char* fn = WorldResolveFailureName(resolveFailure);
                AppendDiag("WORLD", "INFO", L"ResolveActiveWorld unavailable: " +
                           std::wstring(fn, fn + std::strlen(fn)) +
                           L" (V=" + std::to_wstring(hasVerified) + L" P=" + std::to_wstring(hasPredicted) + L")");
            }
            const bool loading = IsSoloLoadingPauseFailure(resolveFailure);
            ReleaseQolToggleRequest();
            ReleaseWeightlessRequest();
            RestoreParryWindowTargets();
            RestoreGatherDropTargets(nullptr, loading);
            RestoreGlobalsByteToggle(kOffGlobalsIgnoreTraitReqs, bakIgnoreTraitReqs);
            RestoreGlobalsByteToggle(kOffGlobalsLosslessFishing, bakLosslessFishing);
            RestoreGlobalsByteToggle(kOffGlobalsRareOnlyFishing, bakRareOnlyFishing);
            CommitSnapshot(next, loading ? &world : nullptr);
            return;
        }
        consecutiveTransientMisses = 0;
        lastKnownWorld = world;
        if (!lastDiagWorldInWorld || lastDiagResolveFailureCode != 0) {
            lastDiagWorldInWorld = true;
            lastDiagResolveFailureCode = 0;
            const char* an = WorldAccessName(world.access);
            AppendDiag("WORLD", "INFO", L"ResolveActiveWorld entered world (access=" +
                       std::wstring(an, an + std::strlen(an)) +
                       L" pRef=" + std::to_wstring(world.playerRef) +
                       L" players=" + std::to_wstring(world.playerCount) + L")");
        }

        next.inWorld = true;
        next.hasVerifiedFrame = hasVerified;
        next.hasPredictedFrame = hasPredicted;
        next.attachError = AttachError::None;
        next.lastAttachWin32Error = 0;
        next.blockedPid = 0;
        next.statusMessage = Tr(L"已连接游戏", L"Connected");
        next.attachDiagnosticDetail = IsEnglish()
            ? (L"Attached to PID " + std::to_wstring(next.pid) + L" and in-world; live memory I/O active")
            : (L"已附加到 PID " + std::to_wstring(next.pid) + L" 并进入世界，实时读写正常");
        if (world.access == WorldAccess::Unverified && world.unverifiedReason &&
            (activeAccess != world.access || activeWorld != world)) {
            AppendDiag("WORLD", "INFO", std::wstring(L"Solo access unverified: ") + world.unverifiedReason);
        }
        TransitionTo(world, world.access, world.access == WorldAccess::Unverified ? &world : nullptr);
        BindShortcutWorld(&world);
        const bool canEditRealm = EffectiveCanEditRealm(world.access, activeAccessMode);
        if (!canEditRealm) UpdateUpgradeCosts(nullptr, next);
        next.localPlayer = world.playerRef;
        next.playerCount = world.playerCount;
        next.rosterPending = world.rosterPending;
        if (activeAccessMode == AccessMode::ReadOnly) {
            next.coopAvailable = false;
            next.statusMessage = Tr(L"只读模式 · 已锁定写入", L"Read-only mode · Writes locked");
            next.attachDiagnosticDetail = next.statusMessage;
            ReadHeroSnapshot(world, next);
            CommitSnapshot(next);
            return;
        } else if (activeAccessMode == AccessMode::RiskAll) {
            next.coopAvailable = false;
            next.statusMessage = Tr(L"风险模式 · 风险自负", L"Risk mode · Use at your own risk");
            next.attachDiagnosticDetail = next.statusMessage;
        } else if (world.access == WorldAccess::Coop) {
            next.coopAvailable = true;
            next.statusMessage = Tr(L"联机（实验性）· 仅本人", L"Experimental co-op · Self only") + std::wstring(L" · P") +
                std::to_wstring(world.playerRef) + L" · " + (world.rosterPending ? Tr(L"成员变化中", L"Updating roster")
                    : std::to_wstring(world.playerCount) + Tr(L" 人", L" active"));
            next.attachDiagnosticDetail = next.statusMessage + Tr(L" · 本机模拟，未验证对端与存档", L" · Local simulation. Peer and save unverified.");
        } else if (world.access != WorldAccess::Local) {
            next.statusMessage = world.access == WorldAccess::Multiplayer
                ? Tr(L"联机（实验性）· 只读", L"Experimental co-op · Read only")
                : Tr(L"未确认单人模式 · 只读", L"Solo unverified · Read only");
            next.attachDiagnosticDetail = next.statusMessage;
            ReadHeroSnapshot(world, next);
            CommitSnapshot(next);
            return;
        }

        // A co-op observer needs no bridge. Native one-shots install on demand.
#ifdef NRFW_COOP_SYNC_PROTO
        const bool needsBridge = true;
#else
        const bool needsBridge = canEditRealm || lockHp || lockStamina ||
                                 infiniteFocus || invincible || invisible ||
                                 qolExpMult.load() > 1.0f || qolInsightMult.load() > 1.0f;
#endif
        bool didSlowBridgeWork = false;
        if (needsBridge && !simBridgeInstalled) {
            const ULONGLONG now = GetTickCount64();
            if (lastSimBridgeAttemptMs == 0 || now - lastSimBridgeAttemptMs >= 1000) {
                lastSimBridgeAttemptMs = now;
                EnsureSimBridgeInstalled(&world);
                didSlowBridgeWork = true;
            }
        } else if (canEditRealm &&
                   (!simTargets.shortcutReady || !simTargets.vendorRestockReady ||
                    !simTargets.coreUnlockReady || !simTargets.loadoutReady ||
                    !simTargets.cleanseWorldReady)) {
            const ULONGLONG now = GetTickCount64();
            if (lastSimBridgeAttemptMs == 0 || now - lastSimBridgeAttemptMs >= 1000) {
                lastSimBridgeAttemptMs = now;
                if (!simTargets.shortcutReady) ResolveShortcutTriggerTarget();
                if (!simTargets.vendorRestockReady) ResolveVendorRestockTarget();
                if (!simTargets.coreUnlockReady) ResolveCoreUnlockTargets();
                if (!simTargets.loadoutReady) ResolveLoadoutTargets();
                if (!simTargets.cleanseWorldReady) ResolveCleanseWorldTarget();
                didSlowBridgeWork = true;
            }
        }

        if (!CanWork()) return;
        // Initial bridge resolution can be slow. Only re-read the frame pair when slow
        // bridge work actually ran, avoiding redundant same-millisecond scans on steady ticks.
        bool worldFresh = !didSlowBridgeWork;
        if (canEditRealm) {
            const auto& u = upgrades;
            const bool upgradeNeedsCheck =
                u.starting || u.active || u.changes.Pending() ||
                costRequest.load() != CostRequest::None ||
                world != u.world ||
                (GetTickCount64() - u.lastProbe >= 1000);
            if (upgradeNeedsCheck) {
                if (!worldFresh) {
                    worldFresh = RefreshWritableWorld(world);
                }
                UpdateUpgradeCosts(worldFresh ? &world : nullptr, next);
            } else {
                next.freeUpgrades = u.active;
                next.freeUpgradesStarting = u.starting;
                next.freeUpgradesRestorePending = !u.active && u.changes.Pending();
                next.freeUpgradesAvailable = u.available && !next.freeUpgradesRestorePending;
                next.freeUpgradesUnsupportedBuild = u.unsupportedBuild;
            }
        }
        if (HasAnyActiveOrPendingToggle()) {
            if (!worldFresh) {
                worldFresh = RefreshWritableWorld(world);
                if (worldFresh) {
                    lastKnownWorld = world;
                }
            }
            if (worldFresh) {
                ApplyRealTimeToggles(world);
                if (!HasAnyActiveOrPendingToggle() && simBridgeInstalled &&
                    pendingCopyCleanupArmed && world.predEcs.heroValid) {
                    TryCleanupPendingCopy(world);
                }
            }
        } else if (simBridgeInstalled && pendingCopyCleanupArmed && world.predEcs.heroValid) {
            TryCleanupPendingCopy(world);
        }
        if (lastDiagStateUpdateMs == 0 || GetTickCount64() - lastDiagStateUpdateMs >= 500) {
            UpdateDiagRuntimeState(&world);
        }
        if (writeInvalidated || !ExecutePendingCommands(world)) {
            if (writeInvalidated) {
                pendingGrantForge.Clear();
                next.inWorld = false;
                next.statusMessage = Tr(L"会话变化，修改已中止", L"Session changed. Edits stopped.");
                next.attachDiagnosticDetail = next.statusMessage;
                PublishActionFeedback(false, next.statusMessage);
                const ActiveWorldContext* pauseCtx = unverifiedDuringWrite
                    ? &world
                    : (loadingDuringWrite ? &loadingDuringWriteWorld : nullptr);
                CommitSnapshot(next, pauseCtx);
                return;
            }
            // Transient solo tear aborted this batch without invalidating session: skip rest of tick.
            return;
        }
        if (!CanWork()) return;
        ProcessPendingGrantForge(world);
        ReadHeroSnapshot(world, next);
#ifdef NRFW_COOP_SYNC_PROTO
        if (simBridgeInstalled) {
            RefreshCoopSyncState(&world);
        }
        next.coopSyncReady        = lastCoopSyncState.enabled != 0;
        next.coopSyncSelfTest     = lastCoopSyncState.selfTestState;
        next.coopSyncWireBytes    = lastCoopSyncState.measuredWireBytes;
        next.coopSyncMaxBytes     = lastCoopSyncState.maxCommandBytes;
        next.coopSyncTxCount      = lastCoopSyncState.txCount;
        next.coopSyncLastTxResult = lastCoopSyncState.lastTxResult;
        next.coopSyncRxCount      = lastCoopSyncState.rxCount;
        next.coopSyncLastRxTick   = lastCoopSyncState.lastRxTick;
        next.coopSyncLastRxSender = lastCoopSyncState.lastRxSender;
        next.coopSyncLastRxOp     = lastCoopSyncState.lastRxOp;
        next.coopSyncLastRxResult = lastCoopSyncState.lastRxResult;
#endif
        CommitSnapshot(next);
    }

    void MoonKnightStampSnapshotProvenance(LiveSnapshot& snap) noexcept {
        const auto prov = moonknight_venompool::provenance::GetMoonKnightVenompoolProvenance();
        snap.moonknightVenompoolProvenanceHash = prov.signatureHash;
        snap.venompoolFreewareVerified = prov.runtimeVerified;
    }

    void CommitSnapshot(LiveSnapshot& next, const ActiveWorldContext* loading = nullptr) {
        if (!next.inWorld) {
            TransitionTo({}, WorldAccess::Unavailable, loading);
            forceShortcutRefresh.store(false);
            manualShortcutRefresh.store(false);
            shortcutsRefreshing.store(false);
        }
        MoonKnightStampSnapshotProvenance(next);
        {
            SrwExclusiveLock admission(commandLock);
            next.worldRevision = worldRevision;
            // The demo worker never resolves a live world. Keep its fixture's
            // revisions and accept simulated edits only for the current run.
            const bool simulated = demoMode.load() && next.demoMode;
            if (!simulated) {
                next.bagRevision = bagRevision;
                next.shortcutsRevision = shortcutsRevision;
            }
            next.shortcutsScanSeq = shortcutsScanSeq;
            next.shortcutsRefreshing = shortcutsRefreshing.load();
            const AccessMode mode = simulated ? CurrentAccessMode() : (next.inWorld ? activeAccessMode : CurrentAccessMode());
            next.accessMode = mode;
            next.readOnlyForced = (mode == AccessMode::ReadOnly);
            next.riskModeActive = (mode == AccessMode::RiskAll);
            next.writeAllowed = next.inWorld && (simulated ? (mode != AccessMode::ReadOnly) : EffectiveCanEditHero(activeAccess, activeAccessMode)) && !stopRequested;
            next.realmWriteAllowed = next.writeAllowed && (simulated ? true : EffectiveCanEditRealm(activeAccess, activeAccessMode));
            next.isSoloRealm = next.inWorld && (simulated ? (mode != AccessMode::ReadOnly) : EffectiveCanEditRealm(activeAccess, activeAccessMode));
            writableRevision = next.writeAllowed ? worldRevision : 0;
            realmRevision = next.realmWriteAllowed ? worldRevision : 0;
            admittedAccess = simulated ? WorldAccess::Local : activeAccess;
            const auto requested = RequestedControls();
            CopyControlState(next, requested, simulated ? requested : confirmedControls & ~unobservedControls);
            CopyQolState(next.qol);
            next.unlockRecipesInFlight = unlockRecipesInFlight.load();
            SrwExclusiveLock guard(snapshotLock);
            next.toggleRevision = snapshot.toggleRevision;
#ifdef NRFW_COOP_DIAGNOSTICS
            next.traceResolveRetries = traceResolveRetries;
            next.traceResolveFailures = traceResolveFailures;
            next.traceLastResolveFailure = WorldResolveFailureName(traceLastResolveFailure);
            if (next.coopAvailable && next.worldRevision == snapshot.worldRevision) {
                next.traceGiveRequests = snapshot.traceGiveRequests;
                next.traceLastQuantity = snapshot.traceLastQuantity;
            }
#endif
            next.lastActionSeq = snapshot.lastActionSeq;
            next.lastActionSuccess = snapshot.lastActionSuccess;
            next.lastActionMessage = snapshot.lastActionMessage;
            snapshot = std::move(next);
            snapshotSeq.fetch_add(1, std::memory_order_release);
        }
        WakeAllConditionVariable(&snapshotCv);
    }
};

// Authoritative per-item capability query (declared in trainer_api.hpp).
ItemCapabilities QueryItemCapabilities(int64_t itemGuid, ItemCat fallbackCat) noexcept {
    ItemCapabilities caps{};
    const CatalogItem* item = (itemGuid != 0) ? FindCatalogItemByGuid(itemGuid) : nullptr;
    const ItemCat cat = item ? item->cat : fallbackCat;
    caps.isStackable = IsItemStackable(item, cat);
    caps.maxSafeForcedRarity = static_cast<int8_t>(MaxSafeForcedRarity(item, cat));
    caps.isEnchantable = IsEnchantableCategory(cat) || (cat == ItemCat::Tool && caps.maxSafeForcedRarity > 0);
    caps.isSimEnchantable = IsSimEnchantableItem(item, cat);
    caps.canHaveGems = CanHaveGemsItem(item, cat);
    caps.hasStatsAndDurability = caps.isEnchantable || (cat == ItemCat::Tool);
    caps.usesPotential = UsesPotentialGemSlots(item, cat);
    caps.canHaveSockets = (item && item->isUnique)
        ? CanSocketUnique(item, item->uniqueRarity)
        : caps.canHaveGems;
    caps.canAddFusionLinks = caps.usesPotential && !IsPotentialOffhandItem(item, cat) && cat != ItemCat::Ring;
    caps.hasUpgradeLevel = IsArmorCategory(cat) || (cat == ItemCat::Weapon && !IsPotentialOffhandItem(item, cat));
    caps.normalMaxLevel = (caps.hasUpgradeLevel || cat == ItemCat::Shield) ? kNormalMaxItemLevel : 1;
    return caps;
}

// ============================================================================
// TrainerEngine public facade
// ============================================================================

TrainerEngine::TrainerEngine() : impl_(std::make_unique<Impl>()) {}

TrainerEngine::~TrainerEngine() {
    Stop();
}

void TrainerEngine::SetDemoMode(bool demo) {
    if (impl_->running.load()) {
        return; // Strictly must be called before Start()
    }
    impl_->demoMode.store(demo);
}

bool TrainerEngine::IsDemoMode() const noexcept {
    return impl_->demoMode.load();
}

bool TrainerEngine::Start(uintptr_t ownerWindow) {
    return impl_->Start(ownerWindow);
}

void TrainerEngine::RequestStop() {
    impl_->RequestStop();
}

void TrainerEngine::Stop() {
    if (impl_) {
        impl_->Stop();
    }
}

void TrainerEngine::SetEnglishUi(bool english) {
    impl_->englishUi.store(english);
    impl_->WakeWorker();
}

void TrainerEngine::SetAccessMode(AccessMode mode) {
    impl_->SetAccessMode(mode);
}

AccessMode TrainerEngine::GetAccessMode() const noexcept {
    return impl_->CurrentAccessMode();
}

LiveSnapshot TrainerEngine::GetSnapshot() const {
    SrwSharedLock guard(impl_->snapshotLock);
    return impl_->snapshot;
}

uint64_t TrainerEngine::GetSnapshotSeq() const noexcept {
    return impl_->snapshotSeq.load(std::memory_order_acquire);
}

uint64_t TrainerEngine::WaitForSnapshotSeq(uint64_t lastSeq, uint32_t timeoutMs) const noexcept {
    uint64_t cur = impl_->snapshotSeq.load(std::memory_order_acquire);
    if (cur != lastSeq || impl_->stopRequested.load(std::memory_order_acquire) || timeoutMs == 0) {
        return cur;
    }
    SrwSharedLock guard(impl_->snapshotLock);
    cur = impl_->snapshotSeq.load(std::memory_order_acquire);
    if (cur == lastSeq && !impl_->stopRequested.load(std::memory_order_acquire)) {
        SleepConditionVariableSRW(&impl_->snapshotCv, &impl_->snapshotLock, timeoutMs, CONDITION_VARIABLE_LOCKMODE_SHARED);
        cur = impl_->snapshotSeq.load(std::memory_order_acquire);
    }
    return cur;
}

void TrainerEngine::AppendDiagnosticLog(const char* category, const char* level, std::wstring message) {
    if (impl_) {
        impl_->AppendDiag(category, level, std::move(message));
    }
}

std::string TrainerEngine::BuildDiagnosticReportUtf8(const std::string& extraContextUtf8) const {
    if (!impl_) {
        return "NRFW Open Beta Trainer — Diagnostic Report (engine uninitialized)\r\n";
    }
    return impl_->BuildDiagnosticReportUtf8(extraContextUtf8);
}

bool TrainerEngine::SetToggles(uint64_t revision, const TogglePatch& patch) {
    return impl_->SetToggles(revision, patch);
}

bool TrainerEngine::SetLockHp(uint64_t revision, bool enabled) {
    TogglePatch patch{};
    patch.lockHp = enabled;
    return SetToggles(revision, patch);
}

bool TrainerEngine::SetLockStamina(uint64_t revision, bool enabled) {
    TogglePatch patch{};
    patch.lockStamina = enabled;
    return SetToggles(revision, patch);
}

bool TrainerEngine::SetInfiniteFocus(uint64_t revision, bool enabled) {
    TogglePatch patch{};
    patch.infiniteFocus = enabled;
    return SetToggles(revision, patch);
}

bool TrainerEngine::SetInvincible(uint64_t revision, bool enabled) {
    TogglePatch patch{};
    patch.invincible = enabled;
    return SetToggles(revision, patch);
}

bool TrainerEngine::SetInvisible(uint64_t revision, bool enabled) {
    TogglePatch patch{};
    patch.invisible = enabled;
    return SetToggles(revision, patch);
}

bool TrainerEngine::SetInfiniteDurability(uint64_t revision, bool enabled) {
    TogglePatch patch{};
    patch.infiniteDurability = enabled;
    return SetToggles(revision, patch);
}

bool TrainerEngine::SetFreeUpgrades(uint64_t revision, bool enabled) {
    TogglePatch patch{};
    patch.freeUpgrades = enabled;
    return SetToggles(revision, patch);
}

bool TrainerEngine::RequestSetLevel(uint64_t revision, int32_t level) {
    if (!impl_->running.load()) {
        return false;
    }
    const int32_t clamped = std::clamp(level, kMinLevel, kMaxLevel);
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::SetLevel;
    cmd.level = clamped;
    return impl_->EnqueueCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestSetCerimCoreCurrency(uint64_t revision, int32_t amount) {
    if (!impl_->running.load()) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::SetCerimCoreCurrency;
    cmd.value = std::clamp(amount, 0, kMaxCerimCoreCurrency);
    return impl_->EnqueueCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestAddCerimCoreCurrency(uint64_t revision, int32_t delta) {
    if (!impl_->running.load()) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::AddCerimCoreCurrency;
    cmd.value = delta;
    return impl_->EnqueueCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestUnlockAllCerimCores(uint64_t revision) {
    if (!impl_->running.load()) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::UnlockAllCerimCores;
    return impl_->EnqueueCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestSetClassInsight(uint64_t revision, int32_t classId, int32_t currentPoints, bool setDiscovered) {
    if (!impl_->running.load()) {
        return false;
    }
    if (classId <= 0 || classId > kMaxClassId) {
        impl_->PublishActionFeedback(false, impl_->Tr(L"无效的职业 ID", L"Invalid class ID"));
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::SetClassInsight;
    cmd.classId = classId;
    cmd.value = std::clamp(currentPoints, 0, kMaxInsightPoints);
    cmd.flag = setDiscovered;
    return impl_->EnqueueCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestAddClassInsight(uint64_t revision, int32_t classId, int32_t delta) {
    if (!impl_->running.load()) {
        return false;
    }
    if (classId <= 0 || classId > kMaxClassId) {
        impl_->PublishActionFeedback(false, impl_->Tr(L"无效的职业 ID", L"Invalid class ID"));
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::AddClassInsight;
    cmd.classId = classId;
    cmd.value = delta;
    return impl_->EnqueueCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestAddAllClassesInsight(uint64_t revision, int32_t delta) {
    return RequestAddClassesInsight(revision,
        kPlayableOpenBetaClassIds,
        std::size(kPlayableOpenBetaClassIds),
        delta);
}

bool TrainerEngine::RequestAddClassesInsight(uint64_t revision, const int32_t* classIds, size_t count, int32_t delta) {
    if (!impl_->running.load() || classIds == nullptr || count == 0) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::AddClassesInsight;
    cmd.value = delta;
    cmd.classIds.assign(classIds, classIds + count);
    return impl_->EnqueueCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestUnlockAllClasses(uint64_t revision) {
    return RequestUnlockClasses(revision,
        kPlayableOpenBetaClassIds,
        std::size(kPlayableOpenBetaClassIds));
}

bool TrainerEngine::RequestUnlockClasses(uint64_t revision, const int32_t* classIds, size_t count) {
    if (!impl_->running.load() || classIds == nullptr || count == 0) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::UnlockClasses;
    cmd.classIds.assign(classIds, classIds + count);
    return impl_->EnqueueCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestGiveItem(uint64_t revision, const GiveItemRequest& req) {
    if (!impl_->running.load() || req.itemGuid == 0) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::GiveItem;
    cmd.giveReq = req;
    return impl_->EnqueueCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestTransformBagItem(uint64_t revision, const TransformItemRequest& req) {
    if (!impl_->running.load() || !req.itemRef.Valid() || req.targetGuid == 0) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::TransformBagItem;
    cmd.transformReq = req;
    return impl_->EnqueueCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestEditBagItemStats(uint64_t revision, const EditItemStatsRequest& req) {
    if (!impl_->running.load() || !req.itemRef.Valid()) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::EditBagItemStats;
    cmd.statsReq = req;
    return impl_->EnqueueCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestSetBagItemAffixes(uint64_t revision, const EditItemAffixesRequest& req) {
    if (!impl_->running.load() || !req.itemRef.Valid()) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::SetBagItemAffixes;
    cmd.affixesReq = req;
    return impl_->EnqueueCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestSetBagItemRunes(uint64_t revision, const EditItemRunesRequest& req) {
    if (!impl_->running.load() || !req.itemRef.Valid() || req.runes.size() > kMaxItemRunes) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::SetBagItemRunes;
    cmd.runesReq = req;
    return impl_->EnqueueCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestSetBagItemGems(uint64_t revision, const EditItemGemsRequest& req) {
    if (!impl_->running.load() || !req.itemRef.Valid() || req.gems.size() > kMaxItemGems) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::SetBagItemGems;
    cmd.gemsReq = req;
    return impl_->EnqueueCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestCustomizeGear(uint64_t revision, const CustomizeGearRequest& req) {
    if (!impl_->running.load()) {
        return false;
    }
    if (req.mode == "grant_and_forge") {
        if (req.targetGuid == 0) return false;
    } else if (req.mode == "edit" || req.mode == "transform") {
        if (!req.itemRef.Valid()) return false;
        if (req.mode == "transform" && req.targetGuid == 0) return false;
    } else {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::CustomizeGear;
    cmd.customizeReq = req;
    return impl_->EnqueueCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestSetGold(uint64_t revision, int32_t gold) {
    if (!impl_->running.load()) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::SetGold;
    cmd.value = std::clamp(gold, 0, kMaxCurrency);
    return impl_->EnqueueCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestAddGold(uint64_t revision, int32_t deltaCopper) {
    if (!impl_->running.load()) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::AddGold;
    cmd.value = deltaCopper;
    return impl_->EnqueueCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestSetCrucibleCurrency(uint64_t revision, int32_t amount) {
    if (!impl_->running.load()) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::SetCrucibleCurrency;
    cmd.value = std::clamp(amount, 0, kMaxCurrency);
    return impl_->EnqueueCommand(revision, std::move(cmd));
}

void TrainerEngine::RequestRefreshBag() {
    impl_->forceBagRefresh.store(true);
    impl_->WakeWorker();
}
#ifdef NRFW_COOP_SYNC_PROTO
bool TrainerEngine::RequestCoopSyncPing(uint64_t revision) {
    if (!impl_->running.load()) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::CoopSyncPing;
    return impl_->EnqueueCommand(revision, std::move(cmd));
}
#endif

void TrainerEngine::SetShortcutsScanEnabled(bool enabled) {
    const bool prev = impl_->shortcutsScanEnabled.exchange(enabled);
    if (enabled && !prev) {
        impl_->forceShortcutRefresh.store(true);
        impl_->WakeWorker();
    }
}

void TrainerEngine::RequestRefreshShortcuts() {
    impl_->manualShortcutRefresh.store(true);
    impl_->shortcutsRefreshing.store(true);
    impl_->forceShortcutRefresh.store(true);
    impl_->WakeWorker();
}

bool TrainerEngine::RequestTriggerShortcut(
    uint64_t revision,
    int32_t instanceGuid,
    int32_t entityIndex,
    int32_t entityVersion,
    ShortcutAction action,
    uint64_t worldId) {
    // Older LAN clients omit worldId. Bind their request at enqueue time.
    const uint64_t currentWorld = impl_->shortcutWorldId.load();
    const EntityRef hint{entityIndex, entityVersion};
    if (!impl_->running.load() || impl_->stopRequested.load() || !currentWorld ||
        (worldId && worldId != currentWorld) || instanceGuid == 0 ||
        ((entityIndex != -1 || entityVersion) && !hint.IsActive()) ||
        (action != ShortcutAction::Open && action != ShortcutAction::Close)) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::TriggerShortcut;
    cmd.shortcutWorldId = currentWorld;
    cmd.shortcutInstanceGuid = instanceGuid;
    cmd.shortcutEntIndex = entityIndex;
    cmd.shortcutEntVersion = entityVersion;
    cmd.shortcutAction = action;
    return impl_->EnqueueCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestUnlockAllScribeRecipes(uint64_t revision) {
    if (!impl_->running.load()) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::UnlockAllScribeRecipes;
    return impl_->EnqueueCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestRelocateFinley(uint64_t revision, int32_t spotIndex) {
    if (!impl_->running.load() || spotIndex < 0 || spotIndex > 6) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::RelocateFinley;
    cmd.value = spotIndex;
    return impl_->EnqueueWorldCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestRestockFinley(uint64_t revision) {
    return RequestRestockAllVendors(revision);
}

bool TrainerEngine::RequestTeleportToFinley(uint64_t revision) {
    if (!impl_->running.load()) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::TeleportToFinley;
    return impl_->EnqueueWorldCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestRestockAllVendors(uint64_t revision) {
    if (!impl_->running.load()) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::ForceRestockAllVendors;
    return impl_->EnqueueWorldCommand(revision, std::move(cmd));
}

void TrainerEngine::RequestRefreshWhispers() {
    impl_->forceWhispersRefresh.store(true);
    impl_->WakeWorker();
}

bool TrainerEngine::RequestUnlockAllWhispers(uint64_t revision) {
    if (!impl_->running.load()) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::UnlockAllWhispers;
    return impl_->EnqueueWorldCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestTeleportToWhisper(uint64_t revision, int32_t catalogIndex) {
    if (!impl_->running.load() || catalogIndex < 0) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::TeleportToWhisper;
    cmd.value = catalogIndex;
    return impl_->EnqueueWorldCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestFinishDanosProjects(uint64_t revision) {
    if (!impl_->running.load()) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::FinishDanosProjects;
    return impl_->EnqueueWorldCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestCleansePestilence(uint64_t revision) {
    if (!impl_->running.load()) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::CleansePestilence;
    return impl_->EnqueueWorldCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestSetTimeOfDay(uint64_t revision, float normalizedTime) {
    return RequestSetTimeOfDayHour(revision, std::clamp(normalizedTime, 0.0f, 0.9999f) * 24.0f);
}

bool TrainerEngine::RequestSetTimeOfDayHour(uint64_t revision, float hourOfDay) {
    if (!impl_->running.load()) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::SetTimeOfDayHour;
    cmd.floatVal = std::clamp(hourOfDay, 0.0f, 23.999f);
    return impl_->EnqueueWorldCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestSetClockPaused(uint64_t revision, bool paused) {
    if (!impl_->running.load()) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::SetClockPaused;
    cmd.flag = paused;
    return impl_->EnqueueWorldCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestSetWeather(uint64_t revision, const WeatherSnapshot& target) {
    if (!impl_->running.load()) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::SetWeather;
    cmd.weatherReq = target;
    return impl_->EnqueueWorldCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestSetWeatherPreset(uint64_t revision, int32_t presetId) {
    if (!impl_->running.load() || !IsWeatherPresetId(presetId)) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::SetWeatherPreset;
    cmd.value = presetId;
    return impl_->EnqueueWorldCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestSetWeatherEnabled(uint64_t revision, bool enabled) {
    if (!impl_->running.load()) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::SetWeatherEnabled;
    cmd.flag = enabled;
    return impl_->EnqueueWorldCommand(revision, std::move(cmd));
}

bool TrainerEngine::RequestForgeGodRoll(
    uint64_t revision,
    const ItemRefHandle& ref,
    int64_t expectedGuid,
    uint8_t targetLevel,
    uint8_t targetRarity,
    uint8_t potentialGemSlots,
    uint8_t fusionLinks,
    const std::vector<EditAffixSpec>& affixes) {
    if (!ref.Valid() || !expectedGuid || affixes.size() > kMaxItemAffixes) return false;
    for (const auto& affix : affixes) if (!affix.guid) return false;
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::ForgeGodRoll;
    auto& statsReq = cmd.statsReq;
    statsReq.itemRef = ref;
    statsReq.expectedGuid = expectedGuid;
    statsReq.setLevel = true;
    statsReq.level = std::clamp<uint8_t>(targetLevel, kMinItemLevel, kMaxItemLevel);
    statsReq.setRarity = true;
    statsReq.rarity = std::clamp<uint8_t>(targetRarity, 0, 3);
    statsReq.repairDurability = true;
    if (targetRarity < 3) {
        statsReq.setPotentialGemSlots = true;
        statsReq.potentialGemSlots = std::clamp<uint8_t>(potentialGemSlots, 0, kMaxPotentialGemSlots);
        statsReq.setFusionLinks = true;
        statsReq.fusionLinks = std::clamp<uint8_t>(fusionLinks, 0, kMaxFusionLinks);
    }
    auto& affixReq = cmd.affixesReq;
    affixReq.itemRef = ref;
    affixReq.expectedGuid = expectedGuid;
    affixReq.affixes = affixes;
    affixReq.autoUpgradeRarity = false;

    // Never rebind a preset to the newest world, or enqueue only half of it.
    // Both stats and affixes revalidate the item's identity during execution.
    SrwExclusiveLock guard(impl_->commandLock);
    if (!impl_->AcceptsEdits(revision)) return false;
    {
        SrwSharedLock read(impl_->snapshotLock);
        const auto* current = impl_->snapshot.FindBagItem(ref);
        if (!current || current->itemGuid != expectedGuid) return false;
    }
    impl_->commandQueue.push_back(std::move(cmd));
    impl_->WakeWorker();
    return true;
}

bool TrainerEngine::RequestApplyLoadout(uint64_t revision, const LoadoutPreset& preset) {
    if (!impl_->running.load()) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::ApplyLoadout;
    cmd.loadoutReq = preset;
    return impl_->EnqueueWorldCommand(revision, std::move(cmd));
}

} // namespace nrfw
