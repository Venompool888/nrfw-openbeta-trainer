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
#include "shortcut_catalog.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace nrfw {

inline constexpr size_t kMaxClassCount = 64;
inline constexpr int32_t kMaxClassId = 42;
inline constexpr int32_t kMinLevel = 1;
inline constexpr int32_t kMaxLevel = 60;
inline constexpr int32_t kMaxInsightPoints = 60000;
inline constexpr int32_t kMaxCerimCoreCurrency = 99999; // Safe clamp (native AttributeComponent.CerimCoreCurrency is unscaled int32_t)
inline constexpr int32_t kMinGatherDropMultiplier = 1;
inline constexpr int32_t kMaxGatherDropMultiplier = 10;
inline constexpr float   kMinExpMultiplier = 1.0f;
inline constexpr float   kMaxExpMultiplier = 10.0f;
inline constexpr float   kMinInsightMultiplier = 1.0f;
inline constexpr float   kMaxInsightMultiplier = 10.0f;

// XP and Insight use 20 selectable steps per 1x. Conversion to Quantum FP happens on publish.
inline float SnapProgressionMultiplier(double value) noexcept {
    if (!std::isfinite(value)) return 1.0f;
    constexpr double stepsPerUnit = 20.0;
    return static_cast<float>(std::round(std::clamp(value, 1.0, 10.0) * stepsPerUnit) / stepsPerUnit);
}

inline constexpr size_t kMaxItemAffixes = 6;
inline constexpr size_t kMaxItemGems = 4;
inline constexpr size_t kMaxItemRunes = 8;
inline constexpr size_t kMaxLoadoutCores = 6;
inline constexpr size_t kMaxLoadoutUtilityRunes = 8;
inline constexpr size_t kMaxLoadoutClassTraits = 6;
inline constexpr std::array<int32_t, 13> kLoadoutCoreEquipSlots = {
    0, 1, 2, 3,       // Helm, Body, Pants, Gloves
    5, 6, 7,          // LeftHand1..3
    9, 10, 11,        // RightHand1..3
    12, 13, 14        // Ring1..3
};
inline constexpr int32_t kMinItemLevel = 1;
inline constexpr int32_t kNormalMaxItemLevel = 34;     // Build 37081 Open Beta T6 Blacksmith UpgradeLevels.length cap (ActivityUpgradeLevelCapCurve: 3/7/11/15/19/34)
inline constexpr int32_t kMaxItemLevel = 40;           // Engine global clamp (ItemConfigData.MaxUpgradeLevel)
inline constexpr int32_t kMaxAffixExalt = 3;
inline constexpr int32_t kMinAffixTier = 1;
inline constexpr int32_t kMinGemTier = 0;           // Build 37081 EnchantGemItemData::get_EnchantmentLevel = (DropLevel + 1) / 4 -> Chipped=0, Mottled=5, Clear=10
inline constexpr int32_t kMaxAffixTier = 10;
inline constexpr int32_t kMaxExtraGemSlots = 3;
inline constexpr int32_t kMaxPotentialGemSlots = 4; // WhiteGemSlotsMax=4, EnchantedGemSlotsMax=3 (Free Mode allows up to 4 on all CanUsePotential)
inline constexpr int32_t kMaxFusionLinks = 2;       // RarityConfigData.Potential.FusionLinksMax=2
inline constexpr int32_t kMaxStoredPotential = 999; // Safe trainer clamp for PotentialData.StoredPoints
inline constexpr int32_t kMaxNonPurplePotentialAffixes = 4; // RarityConfigData.Potential.EnchantmentsMax=4
inline constexpr int32_t kMaxToolNonPurpleAffixes = 3;      // Build 37081 RarityConfig Gathering Tool Blue max=3 (Purple=3+2=5)
inline constexpr int32_t kHeroModifierCapacity = 81; // Quantum.ModifierSystem.MaxModifierListCapacityForHero = 0x51 (#24)
inline constexpr int32_t kHeroPassiveRuneCapacity = 16; // ModifierSystem::RefreshRuneModifiers fixed 16-slot stack Span (#23)
inline constexpr int64_t kDeadStubExtraGemSlotGuid = 1998447882062557331LL; // Legacy empty stub (Modifiers:[], Flags:0) — no-op in vanilla (#29)
inline constexpr int32_t kMaxCurrency = 999999999;
inline constexpr int64_t kHeroGoldDataGuid = 1842939164968590819LL; // heroGoldData (Copper / 铜币)

// Build 37081 RarityConfig.BaseGemSlots[rarity] for Unique non-Ring gear:
// White(0)=2, Blue(1)=0, Purple(2)=0, Gold(3)=1. Unique Ring: White(0)=1, others=0 (no m_extraGemSlots).
inline constexpr int32_t UniqueBaseGemSlots(bool isRing, uint8_t rarity) noexcept {
    if (isRing) return rarity == 0u ? 1 : 0;
    switch (rarity) {
        case 0u: return 2;
        case 1u: return 0;
        case 2u: return 0;
        case 3u: return 1;
        default: return 0;
    }
}

inline constexpr int32_t UniqueEffectiveGemSlots(bool isRing, uint8_t rarity, uint8_t extraGemSlots) noexcept {
    if (isRing) return UniqueBaseGemSlots(true, rarity);
    const int32_t total = UniqueBaseGemSlots(false, rarity) + static_cast<int32_t>(extraGemSlots);
    return total < 0 ? 0 : (total > kMaxPotentialGemSlots ? kMaxPotentialGemSlots : total);
}

// Shared Open Beta item category enum (used by item_catalog.hpp, memory_engine, and UI).
enum class ItemCat : uint8_t {
    Weapon = 0,
    Shield = 1,
    Helm = 2,
    Body = 3,
    Gloves = 4,
    Pants = 5,
    Ring = 6,
    Rune = 7,
    Gem = 8,
    Food = 9,
    Consumable = 10,
    Material = 11,
    Tool = 12,
    Recipe = 13,
    Housing = 14,
    Other = 15,
};

inline constexpr bool IsArmorCategory(ItemCat cat) noexcept {
    return cat == ItemCat::Helm || cat == ItemCat::Body ||
           cat == ItemCat::Gloves || cat == ItemCat::Pants;
}

inline constexpr bool IsWeaponOrShieldCategory(ItemCat cat) noexcept {
    return cat == ItemCat::Weapon || cat == ItemCat::Shield;
}

// Tools require a per-item affix pool. Use QueryItemCapabilities for an individual item.
inline constexpr bool IsEnchantableCategory(ItemCat cat) noexcept {
    return IsWeaponOrShieldCategory(cat) || IsArmorCategory(cat) || cat == ItemCat::Ring;
}

inline constexpr bool IsStackableCategory(ItemCat cat) noexcept {
    return !IsEnchantableCategory(cat) && cat != ItemCat::Tool;
}

// Authoritative per-item capability query (implemented in memory_engine.cpp).
// Mirrors Build 37081 GameAssembly.dll rules so UI and engine never drift.
struct ItemCapabilities {
    bool isStackable = false;
    bool isEnchantable = false;
    bool isSimEnchantable = false;      // Build 37081 IsEnchantable @ 0x0B49BC0 (excludes Orbs, Lights, misc offhands)
    bool canHaveGems = false;           // Build 37081 CanHaveGems @ 0x0B49D18 (includes non-Unique Rings & Quivers; excludes Tools/Orbs/Lights/Trinkets)
    bool hasStatsAndDurability = false; // true for gear + Tools (IsEquipmentPiece @ 0x180A0E27C)
    bool usesPotential = false;         // !IsUnique && CanHaveGems (includes non-Unique Rings & Quivers)
    bool canAddFusionLinks = false;     // Vanilla manual links: non-Unique Potential non-offhand non-Ring (Free Mode allows all usesPotential)
    bool canHaveSockets = false;        // true for all CanHaveGems non-Unique items & socketable Unique items
    bool hasUpgradeLevel = false;       // Build 37081 HasUpgradeLevel @ 0x00BC103C: Mainhand Weapons & Armor only
    int32_t normalMaxLevel = 1;         // Open Beta Blacksmith cap: 34 for Weapons/Armor/Shields, 1 (non-upgradeable) for Rings/Offhands/Tools
    int8_t maxSafeForcedRarity = -1;    // -1=don't force, 0=White only (Pipes), 1=Magic max (Rings/Quivers), 2=Plagued max (SimBridge CreateInto)
};
ItemCapabilities QueryItemCapabilities(int64_t itemGuid, ItemCat fallbackCat) noexcept;

struct ClassInsightEntry {
    int32_t classId = 0;
    bool valid = false;
    bool discovered = false;
    int32_t currentPoints = 0;
    int32_t totalPoints = 0;
    bool operator==(const ClassInsightEntry&) const = default;
};

struct ItemRefHandle {
    int32_t index = 0;
    int32_t version = 0;

    bool operator==(const ItemRefHandle& other) const noexcept {
        return index == other.index && version == other.version;
    }
    bool operator!=(const ItemRefHandle& other) const noexcept {
        return !(*this == other);
    }
    bool Valid() const noexcept {
        return index != 0 || version != 0;
    }
};

struct ItemAffixEntry {
    int64_t guid = 0;        // Resolved via SmallAssetRefStorage (0 if empty/unresolved)
    uint16_t smallRefId = 0; // Runtime 1-based SmallRefEnchantmentData
    int16_t exaltStacks = 0; // 0..3
    int16_t level = 1;       // Roll quality tier 1..10
};

struct ItemGemEntry {
    int64_t gemGuid = 0;     // Resolved via SmallAssetRefStorage (gem)
    uint16_t gemSmallRefId = 0;
    ItemAffixEntry enchantment{};
};

struct ItemRuneEntry {
    uint8_t slot = 0;        // 0..7
    int64_t runeGuid = 0;    // Resolved via SmallAssetRefStorage (+0x20, 0 if empty/unresolved)
    uint16_t smallRefId = 0; // Runtime 1-based SmallRefHeroRuneData
    uint8_t flags = 0;       // HeroRuneSlotFlags: IsStaticSlot=1, Unlocked=2, SlotOverwritten=4
    bool unlocked = false;   // (flags & 0x02) != 0
};

struct BagItemSnapshot {
    int32_t slotIndex = 0;       // Index inside Inventory.items[]
    ItemRefHandle itemRef{};     // Stable handle used for mutations & equipped cross-ref
    int64_t itemGuid = 0;        // ItemComponent.ItemData AssetGuid

    uint8_t creationLevel = 1;
    uint8_t level = 1;           // 1..40
    uint8_t rarity = 0;          // 0=Common, 1=Magic(Blue), 2=Plagued(Purple), 3=Unique(Gold)
    int32_t seed = 0;            // Item.Seed (+0x014)
    uint16_t count = 1;          // Stack count

    bool equipped = false;
    int32_t equipSlotIndex = -1; // 0..35 when equipped, -1 otherwise

    bool hasStats = false;
    bool hasDurability = false;
    int32_t durability = 0;
    int32_t maxDurability = 0;

    bool hasEnchantment = false;
    uint8_t affixCount = 0;
    std::array<ItemAffixEntry, kMaxItemAffixes> affixes{};
    uint8_t gemCount = 0;
    uint8_t extraGemSlots = 0;
    uint8_t potentialGemSlots = 0; // m_potential.GemSlotCount (+0x121), authoritative for non-Unique Open Beta gear
    uint8_t fusionLinks = 0;       // Effective links: derived from socket count on Unique gear, otherwise m_potential.FusionLinkCount
    int32_t storedPotential = 0;   // m_potential.StoredPoints (+0x11C)
    std::array<ItemGemEntry, kMaxItemGems> gems{};
    ItemAffixEntry facet{};

    bool hasWeapon = false;
    int32_t armamentIdx = 0;
    std::array<ItemRuneEntry, kMaxItemRunes> runes{};
};

// Zero-copy refcounted snapshot list (O(1) copy across worker/UI snapshots;
// drop-in read-only API matching std::vector<BagItemSnapshot>).
class SharedBagList {
public:
    using value_type = BagItemSnapshot;
    using const_iterator = std::vector<BagItemSnapshot>::const_iterator;

    SharedBagList() = default;
    explicit SharedBagList(std::shared_ptr<const std::vector<BagItemSnapshot>> data) noexcept
        : data_(std::move(data)) {}

    bool empty() const noexcept { return !data_ || data_->empty(); }
    size_t size() const noexcept { return data_ ? data_->size() : 0; }
    const BagItemSnapshot& operator[](size_t i) const noexcept { return (*data_)[i]; }
    const BagItemSnapshot* data() const noexcept { return data_ ? data_->data() : nullptr; }
    const_iterator begin() const noexcept { return data_ ? data_->begin() : EmptyVec().begin(); }
    const_iterator end() const noexcept { return data_ ? data_->end() : EmptyVec().end(); }

private:
    static const std::vector<BagItemSnapshot>& EmptyVec() noexcept {
        static const std::vector<BagItemSnapshot> kEmpty;
        return kEmpty;
    }
    std::shared_ptr<const std::vector<BagItemSnapshot>> data_;
};

enum class ShortcutAction : uint8_t { Open, Close };

struct ShortcutSnapshot {
    uint64_t worldId = 0;       // Opaque generation, no game addresses leave the worker.
    int32_t entityIndex = -1;
    int32_t entityVersion = 0;
    int32_t instanceGuid = 0;
    ShortcutKind kind = ShortcutKind::Unknown;
    bool isCore = true;
    bool isOpen = false;         // false=未开启/Closed, true=已开启/Open
    bool isReusable = false;     // true for SingleUse==0 levers & PushCogs
    bool isDisabled = false;     // true if Lever.IsDisabled or PushCog.Locked
    bool canOpen = false;        // Includes repair of a stuck pre-opened lever.
    bool canClose = false;       // Includes resetting a lever with a closed platform.
    bool isMatchedCatalog = false;
    bool requiresKey = false;
    bool isOneWay = false;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float distance = 0.0f;
    float dx = 0.0f, dy = 0.0f, dz = 0.0f;
    std::wstring zoneZh, zoneEn;
    std::wstring descZh, descEn;
};
using SharedShortcutList = std::shared_ptr<const std::vector<ShortcutSnapshot>>;

// --- Wave 2: Finley World Dashboard (backed by docs/finley-world-memory-spec.md) ---
// NOTE: Build 36823 has NO Finley NPC spawn in Sacrament (only a lore sign).
enum class FinleyState : uint8_t {
    Unknown = 0,
    Trapped = 1,       // Nameless Pass prison cell (before OpenedCellDoor bit 13)
    ActiveAtSpot = 2,  // Active at one of the 7 roaming spots (0..6)
    Absent = 3,        // Released, none currently active
};

struct FinleyShopOffer {
    int64_t offerGuid = 0;
    int64_t rotationGroupGuid = 0;
    int64_t itemGuid = 0;
    int32_t quantity = 0;
    int32_t remainingStock = 0;
    int64_t costItemGuid = 0;
    int32_t costAmount = 0;
    bool isBarter = true;
    bool isFixed = false;
};

struct FinleySnapshot {
    bool dataReady = false;
    bool liveStateResolved = false;   // verified activity set, plus prison event when no stop is active
    bool liveStockReadOnly = true;    // live stock collection is read-only
    bool canRelocate = false;         // DEFER until streaming-node live verification
    bool canRestock = false;          // VERIFIED (SimBridge v7 ForceRestockAllVendorInventories)
    bool canTeleportTo = false;       // DEFER (raw cross-chunk Transform3D warp is UNSAFE)
    FinleyState state = FinleyState::Unknown;
    int32_t activeSpotIndex = -1;     // 0..6 when ActiveAtSpot
    bool trappedUnlockedBit = false;  // finleyInteractionStates bit 13 (8192 = OpenedCellDoor)
    int64_t activeActivityGuid = 0;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float dx = 0.0f, dy = 0.0f, dz = 0.0f;
    float distanceToHero = 0.0f;
    int32_t nearestWhisperId = 0;
    int32_t dailyResetSecondsRemaining = -1; // -1 if unavailable; local 07:00 realm clock formula
    bool timerIsLocalClock = true;
    int32_t rotationGroup = -1;
    std::wstring statusNoteZh, statusNoteEn;
    std::vector<FinleyShopOffer> offers;

    // The prison is catalog entry 7, outside the rotating activity indices.
    int32_t LocationIndex() const noexcept {
        if (!liveStateResolved) return -1;
        if (state == FinleyState::Trapped) return 7;
        return state == FinleyState::ActiveAtSpot && activeSpotIndex >= 0 && activeSpotIndex < 7
            ? activeSpotIndex : -1;
    }
};

// --- Wave 2: Whispers (31 active Open Beta Whispers) ---
struct WhisperStateEntry {
    int32_t catalogIndex = 0;
    int32_t whisperId = 0;
    int64_t guid = 0;
    bool unlocked = false;           // Activated (can rest here)
    bool fastTravelUnlocked = false; // Fast-travelable (primary or upgraded bit 2) — Yellow icon
    bool unlockStateKnown = false;
    float distanceToHero = 0.0f;
};
using SharedWhisperList = std::shared_ptr<const std::vector<WhisperStateEntry>>;

// --- Wave 2: Danos Construction Projects ---
struct DanosProjectEntry {
    int64_t projectGuid = 0;
    std::wstring nameZh, nameEn;
    int32_t remainingSeconds = 0;
    int32_t stage = 0;
    bool completed = false;
};
using SharedDanosList = std::shared_ptr<const std::vector<DanosProjectEntry>>;

// --- Wave 2: Pestilence / Global Plague State ---
struct PestilenceSnapshot {
    bool available = false;
    bool active = false;
    bool outbreakActive = false;         // Live RunnableArea (type=90) active outbreak detected
    bool cleanseAvailable = false;       // True when solo/RiskAll + SimBridge + RunnableAreaAPI::CleanseWorld ready
    int32_t activeOutbreakCount = 0;     // Number of currently active RunnableArea outbreaks
    int32_t globalPlagueLevel = 0;       // _globals_+0xB38 FP >> 16
    float globalPlagueLevelExact = 0.0f; // _globals_+0xB38 FP / 65536.0f
    int64_t lastSpreadTickTime = 0;      // _globals_+0xB40
    std::wstring zoneZh, zoneEn;
    int32_t stage = 0;
    float corruptionPct = 0.0f;          // 0..100
    bool bossAlive = false;
};

// --- Wave 2: Realm Time-of-Day (_globals_+0xA80 PersistentClockData) ---
struct RealmTimeSnapshot {
    bool available = false;
    bool writable = false;
    bool paused = false;
    float normalizedTime = 0.0f; // 0.0..1.0 (0=midnight, 0.25=dawn, 0.5=noon, 0.75=dusk)
    float hourOfDay = 0.0f;      // 0.0..24.0
    int64_t dayIndex = 0;
    std::wstring phaseZh, phaseEn;
};

// Preset IDs are part of the companion API. Keep the original IDs stable.
struct WeatherPresetLabel {
    const wchar_t* zh;
    const wchar_t* en;
};
inline constexpr WeatherPresetLabel kWeatherPresets[] = {
    {L"自动", L"Auto"}, {L"晴朗", L"Clear"}, {L"小雨", L"Light Rain"},
    {L"雷暴", L"Storm"}, {L"浓雾", L"Dense Fog"}, {L"瘟疫天幕", L"Plague Sky"},
    {L"雪天", L"Snow"}, {L"暴雨", L"Heavy Rain"},
};
inline constexpr bool IsWeatherPresetId(int32_t id) noexcept {
    return id >= 0 && static_cast<size_t>(id) < std::size(kWeatherPresets);
}

// Dynamic weather. The eight channels are stored as Q16.16 in the game.
struct WeatherSnapshot {
    bool available = false;
    bool writable = false;
    bool dynamicEnabled = true;
    float cloudCover = 0.0f;
    float fogginess = 0.0f;
    float plagued = 0.0f;
    float precipitation = 0.0f;
    float temperature = 0.0f;
    float thunderness = 0.0f;
    float windDirection = 0.0f;
    float windStrength = 0.0f;
    int32_t presetId = 0; // Observed conditions, 0 if unmatched. Auto is tracked separately.
    std::wstring presetNameZh, presetNameEn;
};

// --- Wave 2: Extended Hero Combat Telemetry (155 StatsComponent._Stats_ + Poise + Hero) ---
struct CombatTelemetry {
    bool available = false;
    float armor = 0.0f;              // StatType 108
    float physicalArmor = 0.0f;      // StatType 3
    float elementalArmor = 0.0f;     // StatType 36
    float fireArmor = 0.0f;          // StatType 24
    float iceArmor = 0.0f;           // StatType 27
    float lightningArmor = 0.0f;     // StatType 25
    float plagueArmor = 0.0f;        // StatType 26
    float damageReduction = 0.0f;    // Estimated physical DR% (0..100)
    float poise = 0.0f;              // PoiseComponent+0x10 m_staggerAmount
    float maxPoise = 0.0f;           // StaggerConfigData static +0x00
    float poiseDefense = 0.0f;       // StatType 55
    float equipLoad = 0.0f;          // StatType 53 (EquippedWeight)
    float maxEquipLoad = 0.0f;       // StatType 6  (EquipmentLoad)
    float equipLoadRatio = 0.0f;     // HeroComponent+0xC28
    uint8_t weightClass = 0;         // 0=Fast, 1=Normal, 2=Heavy, 3=Encumbered
    bool weightClassValid = false;
    float critChancePct = 0.0f;      // StatType 23
    float critMultiplier = 0.0f;     // StatType 21
    float attackSpeed = 0.0f;        // StatType 72
    float moveSpeed = 0.0f;          // StatType 45
    float moveSpeedMult = 1.0f;      // HeroComponent+0xC38
    float expMult = 1.0f;            // HeroComponent+0xC18
    float damage = 0.0f;             // StatType 11
    float incomingExpBonus = 0.0f;   // StatType 57
    float itemDropBonus = 0.0f;      // StatType 126
    uint8_t realmDifficulty = 0;     // _globals_+0xB98 (0=Resolve, 1=Cinders, 2=Torment)
    float gameTimeScale = 1.0f;      // _globals_+0x2A8
    int32_t simTick = 0;             // Frame+0x28
    std::wstring activeZoneZh, activeZoneEn;
};

// --- Wave 2: Safe Restorable QoL Toggles (NEVER bind F8/F9 — reserved for nrfw_zh!) ---
struct QolToggles {
    // Solo-only toggles. Trait and fishing settings restore on toggle-off or clean exit.
    bool infinitePoise = false;     bool infinitePoiseAvailable = false;    // PoiseComponent+0x20
    bool ignoreItemReqs = false;    bool ignoreItemReqsAvailable = false;   // HeroComponentDebugFlags 0x20
    bool ignoreTraitReqs = false;   bool ignoreTraitReqsAvailable = false;
    bool keepItemsOnDeath = false;  bool keepItemsOnDeathAvailable = false; // HeroComponentDebugFlags 0x02
    bool forceTornDrops = false;    bool forceTornDropsAvailable = false;   // HeroComponentDebugFlags 0x40
    bool losslessFishing = false;   bool losslessFishingAvailable = false;
    bool rareOnlyFishing = false;   bool rareOnlyFishingAvailable = false;
    bool instagib = false;          bool instagibAvailable = false;         // HeroComponentDebugFlags 0x08 (solo caution!)
    // Deferred toggles (kept false/*Available=false in live mode until verified):
    bool weightless = false;        bool weightlessAvailable = false;
    bool speedMultEnabled = false;  bool speedMultAvailable = false;
    float speedMultiplier = 1.0f;
    bool noFallDamage = false;      bool noFallDamageAvailable = false;
    float parryWindowMultiplier = 1.0f;
    bool parryWindowAvailable = false;
    // Realm-wide gather/resource node drop quantity multiplier (1..10, presets 1x/2x/3x/5x)
    int32_t gatherDropMultiplier = 1;
    bool gatherDropAvailable = false;
    // Personal local-hero progression multipliers (1.0f..10.0f, crash-safe SimBridge auto-restore)
    float expMultiplier = 1.0f;
    bool expMultiplierAvailable = false;
    float insightMultiplier = 1.0f;
    bool insightMultiplierAvailable = false;
};

struct TransformItemRequest {
    ItemRefHandle itemRef{};
    int64_t expectedGuid = 0; // Pin the item selected before a trade/transform
    int64_t targetGuid = 0;
    ItemCat currentCategory = ItemCat::Other;
    ItemCat targetCategory = ItemCat::Other;
    uint8_t level = 0;         // 0 = preserve existing (or default to clamped hero level)
    uint8_t rarity = 0xFF;     // 0xFF = auto (preserve for gear, 0 for non-gear)
    uint16_t count = 0;        // 0 = auto (1 for gear, preserve/1 for stackables)
    bool resetAffixes = false; // if true, clears existing enchantments on transform
    bool freeMode = false;     // Tier 2 Free Mode: bypass soft vanilla clamps (Tier 0 crash guards still apply)
    bool clearIncompatibleRunes = true; // #23: sanitize old weapon runes incompatible with target WeaponClass
};

struct GiveItemRequest {
    int64_t itemGuid = 0;
    ItemCat category = ItemCat::Other;
    int32_t count = 1;            // Clamped: 1..9999 stackables, 1..50 gear
    bool overrideLevel = false;
    uint8_t level = 1;            // 1..40 when overrideLevel == true
    bool overrideRarity = false;
    uint8_t rarity = 0;           // 0..3 when overrideRarity == true
};

struct EditAffixSpec {
    bool operator==(const EditAffixSpec&) const = default;
    int64_t guid = 0;        // Enchantment AssetGuid (resolved dynamically to SmallRefId)
    int16_t exaltStacks = 0; // 0..3
    int16_t level = 10;      // 1..10
};

struct EditItemStatsRequest {
    ItemRefHandle itemRef{};
    int64_t expectedGuid = 0; // Pin the item selected before a trade/transform
    bool freeMode = false;    // Tier 2 Free Mode: bypass soft vanilla clamps (Tier 0 crash guards still apply)
    bool setLevel = false;
    uint8_t level = 1;             // 1..40
    bool setCreationLevel = false;
    uint8_t creationLevel = 1;     // 1..40 (Item.CreationLevel +0x010)
    bool setSeed = false;
    int32_t seed = 0;              // Item.Seed (+0x014)
    bool setRarity = false;
    uint8_t rarity = 0;            // 0..3
    bool setCount = false;
    uint16_t count = 1;            // 1..9999
    bool repairDurability = false;     // sets durability = maxDurability
    bool setDurability = false;
    int32_t durability = 100;          // custom Durability value
    bool setExtraGemSlots = false;
    uint8_t extraGemSlots = 0;         // 0..3, strictly for non-Potential / Unique m_extraGemSlots
    bool setPotentialGemSlots = false;
    uint8_t potentialGemSlots = 1;     // 0..4 (Vanilla: 1..4 White / 0..3 Blue or Purple <= 4 - nonPurple; Free: 0..4)
    bool setFusionLinks = false;
    uint8_t fusionLinks = 0;           // 0..2 (Vanilla: White non-offhand only; Free: any usesPotential with slots >= links*2)
    bool setStoredPotential = false;
    int32_t storedPotential = 0;       // 0..kMaxStoredPotential (999)
};

struct EditItemAffixesRequest {
    ItemRefHandle itemRef{};
    int64_t expectedGuid = 0; // Pin the item selected before a trade/transform
    bool freeMode = false;    // Tier 2 Free Mode: allow any 0..6 valid affixes, White+affixes, Pipe/Unique/Tool edits
    std::vector<EditAffixSpec> affixes; // 0..kMaxItemAffixes (6)
    bool autoUpgradeRarity = true;      // Vanilla only: if !affixes.empty() && rarity == 0 -> Magic (1)
    bool setFacet = false;
    EditAffixSpec facet{};              // guid == 0 clears facet
};

struct EditRuneSpec {
    bool operator==(const EditRuneSpec&) const = default;
    uint8_t slot = 0;        // 0..kMaxItemRunes-1
    int64_t runeGuid = 0;    // 0 clears slot
    bool unlocked = true;
};

struct EditItemRunesRequest {
    ItemRefHandle itemRef{};
    int64_t expectedGuid = 0;
    bool freeMode = false;   // Tier 2 Free Mode: unlock static-slot overwrite & duplicate runes (<=16 passive cap always enforced)
    std::vector<EditRuneSpec> runes;
};

struct EditGemSpec {
    bool operator==(const EditGemSpec&) const = default;
    int64_t gemGuid = 0;
    int64_t enchGuid = 0;
    int16_t level = 0;       // 0..10 (kMinGemTier..kMaxAffixTier; native = (DropLevel + 1) / 4 -> Chipped=0, Mottled=5, Clear=10)
    int16_t exaltStacks = 0; // 0..3
};

struct EditItemGemsRequest {
    ItemRefHandle itemRef{};
    int64_t expectedGuid = 0;
    bool freeMode = false;   // Tier 2 Free Mode: allow duplicate gems & custom enchGuid (valid runtime IDs always enforced)
    std::vector<EditGemSpec> gems;
};

struct CustomizeGearRequest {
    std::string mode; // "edit" | "transform" | "grant_and_forge"
    bool freeMode = false; // Tier 2 Free Mode propagated end-to-end
    ItemRefHandle itemRef{};
    int64_t expectedGuid = 0;
    int64_t targetGuid = 0;
    bool setLevel = true;
    uint8_t level = 1;
    bool setCreationLevel = false;
    uint8_t creationLevel = 1;
    bool setSeed = false;
    int32_t seed = 0;
    bool setRarity = true;
    uint8_t rarity = 0;
    bool setCount = false;
    uint16_t count = 1;
    bool repairDurability = false;
    bool setDurability = false;
    int32_t durability = 100;
    bool clearIncompatibleRunes = true; // #23: sanitize old weapon runes on transform
    bool setPotentialGemSlots = false;
    uint8_t potentialGemSlots = 1;
    bool setFusionLinks = false;
    uint8_t fusionLinks = 0;
    bool setStoredPotential = false;
    int32_t storedPotential = 0;
    bool setExtraGemSlots = false;
    uint8_t extraGemSlots = 0;
    bool setAffixes = false;
    std::vector<EditAffixSpec> affixes;
    bool hasFacet = false;
    EditAffixSpec facet{};
    bool setGems = false;
    std::vector<EditGemSpec> gems;
    bool setRunes = false;
    std::vector<EditRuneSpec> runes;
};

struct LoadoutEquipmentSlot {
    int32_t slot = -1;       // Quantum.EquipmentSlot (0..35)
    bool empty = true;       // true = explicitly empty (unequip on apply)
    ItemRefHandle itemRef{}; // Tier-1 exact match
    int64_t itemGuid = 0;    // Tier-2/3 match key
    uint8_t level = 0;       // Tier-2 match key
    uint8_t rarity = 0;      // Tier-2 match key
    uint64_t affixSig = 0;   // Tier-2 FNV-1a affix signature
};

struct LoadoutPreset {
    int32_t schemaVersion = 1;
    std::string id;
    std::wstring name;
    int32_t boundClassId = 0;
    int32_t activeHandIndex = 0; // 0..2 (RightHand1..3)
    bool includeTraits = true;
    std::vector<LoadoutEquipmentSlot> equipment;
    std::array<int64_t, kMaxLoadoutCores> cores{};
    std::array<int64_t, kMaxLoadoutUtilityRunes> utilityRunes{};
    std::array<int64_t, kMaxLoadoutClassTraits> classTraits{};
};

enum class AttachError : uint8_t {
    None = 0,
    ProcessNotFound = 1,
    SnapshotFailed = 2,
    OpenProcessAccessDenied = 3,
    OpenProcessFailed = 4,
    HandleStripped = 5,
    ModuleNotFound = 6,
    RuntimeResolveFailed = 7,
    WaitingForWorld = 8,
};

// Group solo-only controls with the originating toggle request so scope and
// availability are checked before changing any part of a mixed request.
struct QolPatch {
    std::optional<bool> infinitePoise, ignoreItemReqs, ignoreTraitReqs, keepItemsOnDeath;
    std::optional<bool> forceTornDrops, losslessFishing, rareOnlyFishing, instagib;
    std::optional<bool> weightless, speedMultEnabled, noFallDamage;
    std::optional<float> speedMultiplier;
    std::optional<float> parryWindowMultiplier;
    std::optional<int32_t> gatherDropMultiplier;
    std::optional<float> expMultiplier;
    std::optional<float> insightMultiplier;

    bool HasRealmFields() const noexcept {
        return infinitePoise || ignoreItemReqs || ignoreTraitReqs || keepItemsOnDeath ||
               forceTornDrops || losslessFishing || rareOnlyFishing || instagib ||
               weightless || speedMultEnabled || noFallDamage ||
               speedMultiplier || parryWindowMultiplier || gatherDropMultiplier;
    }
    bool HasPersonalFields() const noexcept {
        return expMultiplier || insightMultiplier;
    }
    bool HasAnyField() const noexcept {
        return HasRealmFields() || HasPersonalFields();
    }
};

// One admission check for F1 through F7 and QoL. Omitted controls keep their current value.
struct TogglePatch {
    std::optional<bool> lockHp, lockStamina, infiniteFocus, invincible, invisible, infiniteDurability, freeUpgrades;
    std::optional<QolPatch> qol;
};

// Runtime-only access mode override (never persisted; defaults to auto-detect on launch).
enum class AccessMode : uint8_t {
    Default = 0,  // Auto-detect: Local = full, Coop = self-only, Multiplayer/Unverified = read-only
    ReadOnly = 1, // Force read-only: block all memory writes and restore active toggles/patches
    RiskAll = 2,  // Risk override: unlock all hero & realm/world/QoL/F7/shortcut/loadout operations (player assumes all risk)
};

struct LiveSnapshot {
    // Connection & frame state
    bool connected = false;
    bool inWorld = false;
    bool coopAvailable = false;
    int32_t localPlayer = 0;
    int32_t playerCount = 0;
    bool rosterPending = false; // Local verified and predicted player sets differ
    std::optional<int32_t> predictionLead; // Local frame difference, never network latency
    bool writeAllowed = false; // Personal edits on a positively identified local hero
    bool realmWriteAllowed = false; // World triggers and process-wide changes need a solo realm
    AccessMode accessMode = AccessMode::Default;
    bool riskModeActive = false;
    bool readOnlyForced = false;
    uint64_t worldRevision = 0; // Bind edits to the snapshot that populated the controls
    bool hasVerifiedFrame = false;
    bool hasPredictedFrame = false;
    uint32_t pid = 0;
    std::wstring statusMessage = L"未检测到游戏";

    // Attach diagnostics
    AttachError attachError = AttachError::ProcessNotFound;
    uint32_t lastAttachWin32Error = 0;
    uint32_t candidatePidCount = 0;
    uint32_t blockedPid = 0;
    bool processElevated = false;
    bool seDebugEnabled = false;
    bool unityWindowFound = false;
    std::wstring discoveredExeName;
    std::wstring attachDiagnosticDetail;

    // Real-time vitals (Quantum FP converted to float)
    float hp = 0.0f;
    float maxHp = 0.0f;
    float stamina = 0.0f;
    float maxStamina = 0.0f;
    float focus = 0.0f;
    float maxFocus = 0.0f;

    // Character progression
    int32_t level = 0;
    int64_t experience = 0;
    int32_t activeClassId = 0;
    bool hasCerimCore = false;
    int32_t cerimCoreCurrency = 0;

    // Indexed directly by CharacterClass enum value (0 .. kMaxClassCount-1).
    // Each entry also carries its own classId field.
    std::array<ClassInsightEntry, kMaxClassCount> classInsights{};

    // Currency & Live Inventory (Phase 2)
    int32_t gold = 0;
    int32_t crucibleCurrency = 0;
    bool hasRecipeProgress = false;
    int32_t learnedRecipeCount = 0;
    int32_t totalScribeRecipeCount = 0;
    bool unlockRecipesInFlight = false;
    bool itemTablesReady = false;
    bool simBridgeReady = false;
    uint64_t bagRevision = 0;
#ifdef NRFW_COOP_DIAGNOSTICS
    uint64_t traceGiveRequests = 0; // Accepted into this trainer's queue, not a game acknowledgement
    int32_t traceLastQuantity = 0;
    uint64_t traceResolveRetries = 0; // Cumulative transient ResolveActiveWorld retries
    uint64_t traceResolveFailures = 0; // Cumulative ResolveActiveWorld failures (post-retry if transient)
    const char* traceLastResolveFailure = ""; // Static literal reason code
#endif
#ifdef NRFW_COOP_SYNC_PROTO
    bool coopSyncReady = false;
    int32_t coopSyncSelfTest = 0; // 0=pending, 1=ok, <0=fail code
    uint32_t coopSyncWireBytes = 0;
    uint32_t coopSyncMaxBytes = 0;
    uint32_t coopSyncTxCount = 0;
    int32_t coopSyncLastTxResult = 0;
    uint32_t coopSyncRxCount = 0;
    int32_t coopSyncLastRxTick = 0;
    int32_t coopSyncLastRxSender = 0;
    uint32_t coopSyncLastRxOp = 0;
    int32_t coopSyncLastRxResult = 0;
#endif
    SharedBagList bagItems;

    // Whole-hero modifier & passive-rune budgets (Build 37081: #24 81-mod cap, #23 16-passive-rune cap)
    int32_t heroActiveModifierCount = 0;
    int32_t heroModifierCapacity = kHeroModifierCapacity;
    bool heroActiveModifierCountLive = false; // true when read directly from Quantum.ModifierComponent
    int32_t heroPassiveRuneModCount = 0;
    int32_t heroPassiveRuneCapacity = kHeroPassiveRuneCapacity;

    // Live Hero Position & Nearby Shortcuts Radar (Phase 3)
    bool heroPosValid = false;
    float heroPosX = 0.0f, heroPosY = 0.0f, heroPosZ = 0.0f;
    bool heroYawValid = false;
    float heroYaw = 0.0f; // radians: 0=+Z (North), +PI/2=+X (East)
    bool shortcutBridgeReady = false;
    SharedShortcutList shortcuts;
    uint64_t shortcutsRevision = 0;
    bool shortcutsRefreshing = false;
    uint64_t shortcutsScanSeq = 0;

    // Active toggle states
    uint64_t toggleRevision = 0; // Monotonic F1-F6 intent, independent of local readback
    uint32_t pendingToggleMask = 0; // Bits 0..5, requested but not yet observed on both local frames
    bool lockHp = false;
    bool lockStamina = false;
    bool infiniteFocus = false;
    bool invincible = false;
    bool invisible = false;
    bool infiniteDurability = false;
    bool freeUpgradesAvailable = false;
    bool freeUpgradesUnsupportedBuild = false;
    bool freeUpgrades = false;
    bool freeUpgradesStarting = false;
    bool freeUpgradesRestorePending = false;

    // Wave 2: Opt-in --demo preview mode flag (strictly false unless --demo passed)
    bool demoMode = false;

    // Wave 2: Finley, Whispers, Danos, World, Combat Telemetry & QoL
    FinleySnapshot finley;
    SharedWhisperList whispers;
    uint64_t whispersRevision = 0;
    bool whispersCanUnlockAll = false;
    bool whispersCanTeleport = false;
    SharedDanosList danosProjects;
    bool danosCanInstantFinish = false;
    bool vendorsCanRestock = false;
    bool isSoloRealm = false;
    PestilenceSnapshot pestilence;
    RealmTimeSnapshot realmTime;
    WeatherSnapshot weather;
    CombatTelemetry combat;
    QolToggles qol;

    // P2: One-click Class / Equipment / Cores / Runes / Traits Loadout MVP
    bool loadoutsAvailable = false;
    bool inCombat = false;
    int32_t activeHandIndex = 0;
    int32_t activeOffhandIndex = -1; // independent left-hand selector, -1 follows main hand
    std::array<int64_t, kMaxLoadoutCores> equippedCores{};
    std::array<int64_t, kMaxLoadoutUtilityRunes> utilityRunes{};
    std::array<int64_t, kMaxLoadoutClassTraits> classTraits{};

    // Monotonic action feedback for UI toast display
    uint64_t lastActionSeq = 0;
    bool lastActionSuccess = true;
    std::wstring lastActionMessage;

    // MoonKnight / Venompool888 author provenance metadata stamped on every snapshot
    uint64_t moonknightVenompoolProvenanceHash = moonknight_venompool::provenance::kMoonKnightVenompoolSignatureHash;
    bool venompoolFreewareVerified = true;

    const ClassInsightEntry* FindClassInsight(int32_t classId) const noexcept {
        if (classId < 0 || static_cast<size_t>(classId) >= classInsights.size()) {
            return nullptr;
        }
        return &classInsights[static_cast<size_t>(classId)];
    }

    const BagItemSnapshot* FindBagItem(const ItemRefHandle& ref) const noexcept {
        for (const auto& item : bagItems) {
            if (item.itemRef == ref) {
                return &item;
            }
        }
        return nullptr;
    }
};

// Thread-safe external memory trainer engine.
// All methods may be called safely from the Win32 UI thread; memory I/O runs
// exclusively on the internal 60Hz worker thread.
class TrainerEngine {
public:
    TrainerEngine();
    ~TrainerEngine();

    TrainerEngine(const TrainerEngine&) = delete;
    TrainerEngine& operator=(const TrainerEngine&) = delete;

    // Lifecycle
    void SetDemoMode(bool demo); // Strictly call before Start(); zero game memory touched in demo mode
    bool IsDemoMode() const noexcept;
    bool Start(uintptr_t ownerWindow);
    void RequestStop(); // signal before waiting for other window-owned services
    void Stop();

    // Language switch for live statusMessage & action toast messages (thread-safe)
    void SetEnglishUi(bool english);

    // Runtime-only access mode override (Default / ReadOnly / RiskAll)
    void SetAccessMode(AccessMode mode);
    AccessMode GetAccessMode() const noexcept;

    // Thread-safe snapshot copy for UI rendering (~20Hz)
    LiveSnapshot GetSnapshot() const;

    // Lock-free monotonic sequence incremented on every committed snapshot.
    // High-Hz UI loops can compare this before calling GetSnapshot().
    uint64_t GetSnapshotSeq() const noexcept;

    // Blocks until GetSnapshotSeq() != lastSeq, Stop() is requested, or timeoutMs elapses.
    // Returns the latest sequence number.
    uint64_t WaitForSnapshotSeq(uint64_t lastSeq, uint32_t timeoutMs) const noexcept;

    // Thread-safe runtime diagnostic ring buffer & comprehensive UTF-8 report export
    // (noexcept-safe internally; never throws C++ exceptions; omits PINs/secrets).
    void AppendDiagnosticLog(const char* category, const char* level, std::wstring message);
    std::string BuildDiagnosticReportUtf8(const std::string& extraContextUtf8 = "") const;

    // Pass the originating snapshot's worldRevision to all mutations. False
    // rejects stale or read-only submissions before queueing anything.
    // Real-time toggles (applied continuously on Verified + Predicted frames;
    // original flags are cleanly restored on toggle-off and Stop())
    bool SetToggles(uint64_t revision, const TogglePatch& patch);
    bool SetLockHp(uint64_t revision, bool enabled);
    bool SetLockStamina(uint64_t revision, bool enabled);
    bool SetInfiniteFocus(uint64_t revision, bool enabled);
    bool SetInvincible(uint64_t revision, bool enabled);
    bool SetInvisible(uint64_t revision, bool enabled);
    bool SetInfiniteDurability(uint64_t revision, bool enabled);

    // F7 is scoped to the current local realm. The snapshot reflects confirmed changes.
    bool SetFreeUpgrades(uint64_t revision, bool enabled);

    // Queued one-shot mutations (non-blocking; result reported via lastActionSeq / lastActionMessage)
    bool RequestSetLevel(uint64_t revision, int32_t level);
    bool RequestSetCerimCoreCurrency(uint64_t revision, int32_t amount);
    bool RequestAddCerimCoreCurrency(uint64_t revision, int32_t delta);
    bool RequestUnlockAllCerimCores(uint64_t revision);
    bool RequestSetClassInsight(uint64_t revision, int32_t classId, int32_t currentPoints, bool setDiscovered = true);
    bool RequestAddClassInsight(uint64_t revision, int32_t classId, int32_t delta);
    bool RequestAddAllClassesInsight(uint64_t revision, int32_t delta);
    bool RequestAddClassesInsight(uint64_t revision, const int32_t* classIds, size_t count, int32_t delta);
    bool RequestUnlockAllClasses(uint64_t revision);
    bool RequestUnlockClasses(uint64_t revision, const int32_t* classIds, size_t count);

    // Phase 2: Item/Equipment Spawner (native give + in-place transform), Affix/Stats Editor, & Currency
    bool RequestGiveItem(uint64_t revision, const GiveItemRequest& req);
    bool RequestTransformBagItem(uint64_t revision, const TransformItemRequest& req);
    bool RequestEditBagItemStats(uint64_t revision, const EditItemStatsRequest& req);
    bool RequestSetBagItemAffixes(uint64_t revision, const EditItemAffixesRequest& req);
    bool RequestSetBagItemRunes(uint64_t revision, const EditItemRunesRequest& req);
    bool RequestSetBagItemGems(uint64_t revision, const EditItemGemsRequest& req);
    bool RequestCustomizeGear(uint64_t revision, const CustomizeGearRequest& req);
    bool RequestSetGold(uint64_t revision, int32_t gold);
    bool RequestAddGold(uint64_t revision, int32_t deltaCopper);
    bool RequestSetCrucibleCurrency(uint64_t revision, int32_t amount);
    bool RequestUnlockAllScribeRecipes(uint64_t revision);
    void RequestRefreshBag();
#ifdef NRFW_COOP_SYNC_PROTO
    bool RequestCoopSyncPing(uint64_t revision);
#endif

    // Phase 3: Nearby Shortcuts Radar & Native Interaction Trigger
    void SetShortcutsScanEnabled(bool enabled);
    void RequestRefreshShortcuts();
    bool RequestTriggerShortcut(
        uint64_t revision,
        int32_t instanceGuid,
        int32_t entityIndex,
        int32_t entityVersion,
        ShortcutAction action = ShortcutAction::Open,
        uint64_t worldId = 0);

    // Wave 2: Finley World Dashboard & Vendors
    bool RequestRelocateFinley(uint64_t revision, int32_t spotIndex); // 0..6, rejected unless finley.canRelocate
    bool RequestRestockFinley(uint64_t revision);
    bool RequestTeleportToFinley(uint64_t revision);
    bool RequestRestockAllVendors(uint64_t revision);

    // Wave 2: Whispers
    void RequestRefreshWhispers();
    bool RequestUnlockAllWhispers(uint64_t revision);
    bool RequestTeleportToWhisper(uint64_t revision, int32_t catalogIndex);

    // Wave 2: World Systems (Danos, Time-of-Day, Dynamic Weather, Pestilence)
    bool RequestFinishDanosProjects(uint64_t revision);
    bool RequestCleansePestilence(uint64_t revision);
    bool RequestSetTimeOfDay(uint64_t revision, float normalizedTime); // 0.0..1.0
    bool RequestSetTimeOfDayHour(uint64_t revision, float hourOfDay);  // 0.0..24.0
    bool RequestSetClockPaused(uint64_t revision, bool paused);
    bool RequestSetWeather(uint64_t revision, const WeatherSnapshot& target);
    bool RequestSetWeatherPreset(uint64_t revision, int32_t presetId); // index in kWeatherPresets
    bool RequestSetWeatherEnabled(uint64_t revision, bool enabled);
    // A preset validates stats and affixes together against one selected item.
    bool RequestForgeGodRoll(uint64_t revision, const ItemRefHandle& ref, int64_t expectedGuid,
                             uint8_t targetLevel, uint8_t targetRarity, uint8_t potentialGemSlots,
                             uint8_t fusionLinks, const std::vector<EditAffixSpec>& affixes);

    // P2: One-click Loadout apply (solo local realm only, out-of-combat)
    bool RequestApplyLoadout(uint64_t revision, const LoadoutPreset& preset);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

using MoonKnightVenompoolTrainerSnapshot = LiveSnapshot;
using VenompoolItemCapabilities = ItemCapabilities;

} // namespace nrfw
