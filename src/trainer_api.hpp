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
#include "shortcut_catalog.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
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

inline constexpr size_t kMaxItemAffixes = 6;
inline constexpr size_t kMaxItemGems = 4;
inline constexpr int32_t kMinItemLevel = 1;
inline constexpr int32_t kMaxItemLevel = 40;
inline constexpr int32_t kMaxAffixExalt = 3;
inline constexpr int32_t kMinAffixTier = 1;
inline constexpr int32_t kMaxAffixTier = 10;
inline constexpr int32_t kMaxExtraGemSlots = 3;
inline constexpr int32_t kMaxPotentialGemSlots = 4; // WhiteGemSlotsMax=4, EnchantedGemSlotsMax=3
inline constexpr int32_t kMaxFusionLinks = 2;       // RarityConfigData.Potential.FusionLinksMax=2
inline constexpr int32_t kMaxStoredPotential = 999; // Safe trainer clamp for PotentialData.StoredPoints
inline constexpr int32_t kMaxNonPurplePotentialAffixes = 4; // RarityConfigData.Potential.EnchantmentsMax=4
inline constexpr int32_t kMaxCurrency = 999999999;
inline constexpr int64_t kHeroGoldDataGuid = 1842939164968590819LL; // heroGoldData (Copper / 铜币)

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

inline constexpr bool IsEnchantableCategory(ItemCat cat) noexcept {
    return IsWeaponOrShieldCategory(cat) || IsArmorCategory(cat) || cat == ItemCat::Ring;
}

inline constexpr bool IsStackableCategory(ItemCat cat) noexcept {
    return !IsEnchantableCategory(cat) && cat != ItemCat::Tool;
}

// Authoritative per-item capability query (implemented in memory_engine.cpp).
// Mirrors Build 27503322 (36823) GameAssembly.dll rules so UI and engine never drift.
struct ItemCapabilities {
    bool isStackable = false;
    bool isEnchantable = false;
    bool hasStatsAndDurability = false; // true for gear + Tools (IsEquipmentPiece @ 0x180A0E27C)
    bool usesPotential = false;         // false for Unique, Ring, lights, orbs, hooks, plagueWhip
    bool canAddFusionLinks = false;     // true for non-Unique Potential non-offhand (excludes Shields, Quivers, Tomes, Pipes)
    bool canHaveSockets = false;        // false for Ring & non-enchantable
    int8_t maxSafeForcedRarity = -1;    // -1=don't force, 0=White only (Pipes), 1=Magic max (Rings/Quivers), 2=Plagued max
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

struct BagItemSnapshot {
    int32_t slotIndex = 0;       // Index inside Inventory.items[]
    ItemRefHandle itemRef{};     // Stable handle used for mutations & equipped cross-ref
    int64_t itemGuid = 0;        // ItemComponent.ItemData AssetGuid

    uint8_t creationLevel = 1;
    uint8_t level = 1;           // 1..40
    uint8_t rarity = 0;          // 0=Common, 1=Magic(Blue), 2=Plagued(Purple), 3=Unique(Gold)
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
    uint8_t fusionLinks = 0;       // m_potential.FusionLinkCount (+0x120)
    int32_t storedPotential = 0;   // m_potential.StoredPoints (+0x11C)
    std::array<ItemGemEntry, kMaxItemGems> gems{};
    ItemAffixEntry facet{};

    bool hasWeapon = false;
    int32_t armamentIdx = 0;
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
    int64_t guid = 0;        // Enchantment AssetGuid (resolved dynamically to SmallRefId)
    int16_t exaltStacks = 0; // 0..3
    int16_t level = 10;      // 1..10
};

struct EditItemStatsRequest {
    ItemRefHandle itemRef{};
    int64_t expectedGuid = 0; // Pin the item selected before a trade/transform
    bool setLevel = false;
    uint8_t level = 1;             // 1..40
    bool setRarity = false;
    uint8_t rarity = 0;            // 0..3
    bool setCount = false;
    uint16_t count = 1;            // 1..9999
    bool repairDurability = false;     // sets durability = maxDurability
    bool setExtraGemSlots = false;
    uint8_t extraGemSlots = 0;         // 0..3, strictly for non-Potential / Unique m_extraGemSlots (+0x170)
    bool setPotentialGemSlots = false;
    uint8_t potentialGemSlots = 1;     // 1..4 White / 0..3 Blue or Purple (clamped <= 4 - nonPurpleAffixCount)
    bool setFusionLinks = false;
    uint8_t fusionLinks = 0;           // 0..2 (White non-offhand Potential gear only; gemSlots >= links*2)
    bool setStoredPotential = false;
    int32_t storedPotential = 0;       // 0..kMaxStoredPotential (999)
};

struct EditItemAffixesRequest {
    ItemRefHandle itemRef{};
    int64_t expectedGuid = 0; // Pin the item selected before a trade/transform
    std::vector<EditAffixSpec> affixes; // 0..kMaxItemAffixes (6)
    bool autoUpgradeRarity = true;      // if !affixes.empty() && rarity == 0 -> Magic (1)
    bool setFacet = false;
    EditAffixSpec facet{};              // guid == 0 clears facet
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

// F1 through F7 in UI order. Unspecified controls keep their current value.
struct TogglePatch {
    std::optional<bool> lockHp, lockStamina, infiniteFocus, invincible, invisible, infiniteDurability, freeUpgrades;
};

struct LiveSnapshot {
    // Connection & frame state
    bool connected = false;
    bool inWorld = false;
    bool coopAvailable = false;
    int32_t localPlayer = 0;
    int32_t playerCount = 0;
    bool writeAllowed = false; // Personal edits on a positively identified local hero
    bool realmWriteAllowed = false; // World triggers and process-wide changes need a solo realm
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
    SharedBagList bagItems;

    // Live Hero Position & Nearby Shortcuts Radar (Phase 3)
    bool heroPosValid = false;
    float heroPosX = 0.0f, heroPosY = 0.0f, heroPosZ = 0.0f;
    bool shortcutBridgeReady = false;
    SharedShortcutList shortcuts;
    uint64_t shortcutsRevision = 0;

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
    bool freeUpgrades = false;
    bool freeUpgradesStarting = false;
    bool freeUpgradesRestorePending = false;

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
    bool Start(uintptr_t ownerWindow);
    void RequestStop(); // signal before waiting for other window-owned services
    void Stop();

    // Language switch for live statusMessage & action toast messages (thread-safe)
    void SetEnglishUi(bool english);

    // Thread-safe snapshot copy for UI rendering (~20Hz)
    LiveSnapshot GetSnapshot() const;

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
    bool RequestSetGold(uint64_t revision, int32_t gold);
    bool RequestAddGold(uint64_t revision, int32_t deltaCopper);
    bool RequestSetCrucibleCurrency(uint64_t revision, int32_t amount);
    bool RequestUnlockAllScribeRecipes(uint64_t revision);
    void RequestRefreshBag();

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

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

using MoonKnightVenompoolTrainerSnapshot = LiveSnapshot;
using VenompoolItemCapabilities = ItemCapabilities;

} // namespace nrfw
