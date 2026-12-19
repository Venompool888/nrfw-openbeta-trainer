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
#include "memory_engine.hpp"
#include "il2cpp_resolver.hpp"
#include "item_catalog.hpp"
#include "moonknight_venompool_provenance.hpp"
#include "scribe_recipe_catalog.hpp"
#include "shortcut_catalog.hpp"
#include "trainer_api.hpp"
#include <bit>
#include "upgrade_guard.hpp"

static_assert(moonknight_venompool::provenance::VerifyMoonKnightVenompoolCompileTimeIntegrity(),
              "MoonKnight / Venompool888 copyright provenance integrity check failed");

#include <tlhelp32.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <deque>
#include <memory>
#include <string>
#include <unordered_map>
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
// Build 36823. See docs/multiplayer.md for session, local player and transport checks.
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
constexpr size_t kOffFrameActivePlayers        = 0x354; // uint32_t
constexpr size_t kOffFrameGlobals              = 0x368; // Quantum._globals_*
constexpr size_t kOffFrameRuntimeConfig        = 0x378; // Quantum.RuntimeConfig*

// RuntimeCharacterData / KnownItemsCollection (Build 27503322 verified)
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

constexpr size_t kOffGlobalsItemsPendingStats  = 0xB88; // QListPtr<ItemRef>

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
constexpr size_t kOffStaminaInfiniteEnabled    = 0x3C; // uint8_t

constexpr size_t kFocusComponentSize           = 0x30;
constexpr size_t kOffFocusAmount               = 0x00; // FP (int64_t)
constexpr size_t kOffFocusCap                  = 0x08; // FP (int64_t)
constexpr size_t kOffFocusMaxAmount            = 0x10; // FP (int64_t)
constexpr size_t kOffFocusInfiniteEnabled      = 0x28; // uint8_t

constexpr size_t kLevelComponentSize           = 0x18;
constexpr size_t kOffLevelExperience           = 0x00; // FP (int64_t)
constexpr size_t kOffLevelValue                = 0x10; // int32_t

constexpr size_t kOffStatsUpdateRequested      = 0x4DC; // uint8_t

constexpr size_t kClassComponentSize           = 0x2F0;
constexpr size_t kClassSlotStride              = 0x10;
constexpr size_t kClassSlotCount               = 43; // indices 0..42
constexpr size_t kOffClassPackedData           = 0x00; // uint64_t (bit 63 = Discovered)
constexpr size_t kOffClassCurrentPoints        = 0x08; // uint16_t (0..60000)
constexpr size_t kOffClassTotalPoints          = 0x0A; // uint16_t (0..60000)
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
constexpr size_t kEquipSlotCount               = 36;

constexpr size_t kInventoryItemStride          = 0x1B8;
constexpr size_t kOffItemPendingDestroy        = 0x000; // uint8_t
constexpr size_t kOffItemRef                   = 0x004; // ItemRefHandle (8B)
constexpr size_t kOffItemCreationLevel         = 0x010; // uint8_t
constexpr size_t kOffItemLevel                 = 0x011; // uint8_t
constexpr size_t kOffItemRarity                = 0x012; // uint8_t
constexpr size_t kOffItemIsNew                 = 0x018; // uint32_t
constexpr size_t kOffItemCount                 = 0x01C; // uint16_t
constexpr size_t kOffItemDataGuid              = 0x020; // int64_t
constexpr size_t kOffItemHasStats              = 0x028; // uint8_t
constexpr size_t kOffItemStatsComp             = 0x02C; // size 0xDC
constexpr size_t kItemStatsCompSize            = 0xDC;
constexpr size_t kOffItemHasDurability         = 0x108; // uint8_t
constexpr size_t kOffItemDurability            = 0x10C; // int32_t
constexpr size_t kOffItemMaxDurability         = 0x110; // int32_t
constexpr size_t kOffItemHasEnchantment        = 0x114; // uint8_t
constexpr size_t kOffItemEnchantmentComp       = 0x118; // size 0x5C
constexpr size_t kItemEnchantmentCompSize      = 0x5C;
constexpr size_t kOffItemPotentialStoredPoints = 0x11C; // int32_t (ItemEnchantmentComponent + 0x04)
constexpr size_t kOffItemPotentialFusionLinks  = 0x120; // uint8_t (ItemEnchantmentComponent + 0x08)
constexpr size_t kOffItemPotentialGemSlots     = 0x121; // uint8_t (ItemEnchantmentComponent + 0x09)
constexpr size_t kOffItemEnchantments          = 0x124; // Enchantment[6], stride 6
constexpr size_t kOffItemGemEnchantments       = 0x148; // GemEnchantment[4], stride 8 (32B)
constexpr size_t kItemGemEnchantmentsSize      = 0x20;
constexpr size_t kOffItemFacet                 = 0x168; // Enchantment (6B)
constexpr size_t kOffItemEnchantCount          = 0x16E; // uint8_t
constexpr size_t kOffItemGemCount              = 0x16F; // uint8_t
constexpr size_t kOffItemExtraGemSlots         = 0x170; // uint8_t
constexpr size_t kOffItemHasWeapon             = 0x174; // uint8_t
constexpr size_t kOffItemWeaponComp            = 0x178; // size 0x28
constexpr size_t kItemWeaponCompSize           = 0x28;
constexpr size_t kOffItemWeaponArmamentIdx     = 0x198; // int32_t

// IL2CPP array / SmallAssetRefStorage / ArmamentSystem
constexpr size_t kOffIl2CppArrLength           = 0x18;
constexpr size_t kOffIl2CppArrData             = 0x20;
constexpr size_t kOffAssetObjectGuid           = 0x18;
constexpr size_t kOffSmallRefGems              = 0x10;
constexpr size_t kOffSmallRefEnchantments      = 0x18;

// Phase 3: Nearby Shortcuts ECS & StaticInstanceData offsets (verified live on Build 36823)
constexpr size_t kOffStorageLinkedEntityData   = 0x48; // InstanceDataStorageSystem.m_storageLinkedEntityInstanceData
constexpr size_t kOffStorageEntityData         = 0xD8; // InstanceDataStorageSystem.m_storageEntityData
constexpr size_t kOffTransformLPosition        = 0x00; // 3 x int32_t (Q16.16 fixed-point meters)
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
};

#pragma pack(push, 1)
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
#pragma pack(pop)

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

    bool Valid() const noexcept { return ProcessMemory::IsValidUserAddress(addr); }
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
    int32_t playerCount = 0;
    uintptr_t verifiedFrame = 0;
    uintptr_t predictedFrame = 0;
    FrameEcsCache verEcs{};
    FrameEcsCache predEcs{};
    ComponentLoc verHealthLoc{};
    ComponentLoc predHealthLoc{};
};

struct ResolvedInventory {
    uintptr_t invPtr = 0;
    uintptr_t itemsPtr = 0;
    int32_t count = 0;
    int32_t capacity = 0;
    uint32_t versionDirty = 0;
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
    std::unordered_map<uint16_t, int64_t> gemIdToGuid;
    std::unordered_map<int64_t, uint16_t> gemGuidToId;
    std::unordered_map<int64_t, int32_t> weaponGuidToArmamentIdx;

    void Reset() {
        cachedGame = 0;
        cachedArmamentSys = 0;
        ready = false;
        enchIdToGuid.clear();
        enchGuidToId.clear();
        gemIdToGuid.clear();
        gemGuidToId.clear();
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
    if (ss.componentId != compId || (ss.componentFlags & 1) || ss.count <= 0 ||
        ss.componentStride < minExpectedStride ||
        ss.denseBlockCapacity <= 0 ||
        ss.denseBlockOffset < 0 ||
        ss.denseBlockArrayCount <= 0 ||
        !ProcessMemory::IsValidUserAddress(static_cast<uintptr_t>(ss.lookupPtr)) ||
        !ProcessMemory::IsValidUserAddress(static_cast<uintptr_t>(ss.denseBlockArray))) {
        return {};
    }

    const int32_t lookupIdx = cache.hero.index;
    uint16_t denseIdx = 0xFFFF;
    if (!proc.Read<uint16_t>(
            static_cast<uintptr_t>(ss.lookupPtr) + static_cast<size_t>(lookupIdx) * sizeof(uint16_t),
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

    if ((ss.componentFlags & 1) == 0) {
        EntityRef blockEnt{};
        if (!proc.Read<EntityRef>(blockPtr + static_cast<size_t>(slot) * sizeof(EntityRef), blockEnt) ||
            blockEnt != cache.hero) {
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
    loc.denseBlockChangedPtr = static_cast<uintptr_t>(ss.denseBlockChanged);
    loc.denseBlockIdx = blockIdx;
    loc.trackChanges = ss.trackChanges;
    return loc;
}

// Cached bulk SparseSet reader: loads lookup table & block pointers in 3 RPMs so
// batch scanning hundreds of entities costs ~1 RPM per matched entity.
struct SparseSetReader {
    SparseSetRaw ss{};
    std::vector<uint16_t> lookup;
    std::vector<uintptr_t> blockPtrs;
    bool valid = false;

    bool Load(const ProcessMemory& proc, const FrameEcsCache& cache, int32_t compId, int32_t minExpectedStride) {
        valid = false;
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
        valid = true;
        return true;
    }

    uintptr_t ResolveCompAddr(const ProcessMemory& proc, EntityRef ent) const {
        if (!valid || !ent.IsActive() || ent.index < 0 ||
            static_cast<size_t>(ent.index) >= lookup.size()) {
            return 0;
        }
        const uint16_t denseIdx = (ss.componentFlags & 1) ? lookup[0] : lookup[static_cast<size_t>(ent.index)];
        if (denseIdx == 0xFFFF) {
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
    if (!loc.Valid()) {
        return false;
    }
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

    uintptr_t sharedPred = 0;
    uintptr_t invList = 0;
    uintptr_t entriesArr = 0;
    uint64_t arrLen = 0;
    if (!proc.ReadPointer(ecs.frame + kOffFrameSharedPredictedData, sharedPred) ||
        !proc.ReadPointer(sharedPred + 0x18, invList) ||
        !proc.ReadPointer(invList + 0x10, entriesArr) ||
        !proc.Read<uint64_t>(entriesArr + kOffIl2CppArrLength, arrLen)) {
        return false;
    }
    if (invRef.index >= arrLen || arrLen > 65536) {
        return false;
    }

    const uintptr_t entryPtr = entriesArr + kOffIl2CppArrData + static_cast<size_t>(invRef.index) * 0x20;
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
    out.inventoryVersion = invRef.version;
    return out.Valid();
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
    const ResolvedInventory& inv,
    ItemRefHandle targetRef,
    std::vector<uint8_t>* outRawSlot = nullptr) {
    if (!inv.Valid() || !targetRef.Valid() || inv.count <= 0) {
        return 0;
    }
    std::vector<uint8_t> raw(static_cast<size_t>(inv.count) * kInventoryItemStride);
    if (!proc.ReadBytes(inv.itemsPtr, raw.data(), raw.size())) {
        return 0;
    }
    for (int32_t i = 0; i < inv.count; ++i) {
        const uint8_t* slot = raw.data() + static_cast<size_t>(i) * kInventoryItemStride;
        if (slot[kOffItemPendingDestroy] != 0) {
            continue;
        }
        ItemRefHandle ref{};
        std::memcpy(&ref, slot + kOffItemRef, sizeof(ref));
        if (ref == targetRef) {
            if (outRawSlot) {
                outRawSlot->assign(slot, slot + kInventoryItemStride);
            }
            return inv.itemsPtr + static_cast<size_t>(i) * kInventoryItemStride;
        }
    }
    return 0;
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

bool VerifyItemSlotUnchanged(
    const ProcessMemory& proc,
    uintptr_t itemAddr,
    ItemRefHandle expectedRef) {
    if (!ProcessMemory::IsValidUserAddress(itemAddr) || !expectedRef.Valid()) {
        return false;
    }
    uint8_t hdr[12]{};
    if (!proc.ReadBytes(itemAddr, hdr, sizeof(hdr))) {
        return false;
    }
    if (hdr[kOffItemPendingDestroy] != 0) {
        return false;
    }
    ItemRefHandle liveRef{};
    std::memcpy(&liveRef, hdr + kOffItemRef, sizeof(liveRef));
    return liveRef == expectedRef;
}

// Forward declaration (defined below near ItemCapabilities helpers).
bool CountsTowardPotentialAffixCap(int64_t enchGuid) noexcept;

int32_t CountNonPurpleAffixesInRawSlot(
    const std::vector<uint8_t>& rawSlot,
    const RuntimeItemTables& tables) {
    if (rawSlot.size() < kInventoryItemStride || rawSlot[kOffItemHasEnchantment] == 0) {
        return 0;
    }
    const uint8_t count = std::min<uint8_t>(rawSlot[kOffItemEnchantCount], static_cast<uint8_t>(kMaxItemAffixes));
    int32_t regular = 0;
    for (uint8_t k = 0; k < count; ++k) {
        RawEnchantment raw{};
        std::memcpy(&raw, rawSlot.data() + kOffItemEnchantments + static_cast<size_t>(k) * sizeof(RawEnchantment), sizeof(raw));
        if (raw.smallRefId == 0) {
            continue;
        }
        auto it = tables.enchIdToGuid.find(raw.smallRefId);
        if (it == tables.enchIdToGuid.end() || CountsTowardPotentialAffixCap(it->second)) {
            ++regular;
        }
    }
    return regular;
}

bool LoadSmallRefArray(
    const ProcessMemory& proc,
    uintptr_t arrPtr,
    std::unordered_map<uint16_t, int64_t>& idToGuid,
    std::unordered_map<int64_t, uint16_t>& guidToId) {
    idToGuid.clear();
    guidToId.clear();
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
        }
    }
    return !idToGuid.empty();
}

bool LoadRuntimeItemTables(
    const ProcessMemory& proc,
    const ActiveWorldContext& world,
    RuntimeItemTables& tables) {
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
    if (!LoadSmallRefArray(proc, enchArr, tables.enchIdToGuid, tables.enchGuidToId)) {
        return false;
    }
    LoadSmallRefArray(proc, gemsArr, tables.gemIdToGuid, tables.gemGuidToId);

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
constexpr uint32_t kSimBridgeVersion = 6u;
constexpr size_t   kSimBridgePageSz  = 0x1000;
constexpr size_t   kSimBridgeAllocSz = 0x2000;
constexpr size_t   kSimBridgeMaxRecipeBatch = 64u;

constexpr uint32_t kSimOpGiveItem        = 1;
constexpr uint32_t kSimOpGold            = 2;
constexpr uint32_t kSimOpTriggerShortcut = 3;
constexpr uint32_t kSimOpLearnRecipe     = 4;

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

// Mirrors Quantum.EnchantmentsAPI::CanUsePotential (Build 36823 @ 0x180A0AD54):
// All non-Unique weapons, shields, offhands, and armor (excluding Rings & non-gem offhands)
// use m_potential.GemSlotCount (+0x121) instead of m_extraGemSlots (+0x170).
bool UsesPotentialGemSlots(const CatalogItem* item, ItemCat fallbackCat) noexcept {
    if (item != nullptr && item->isUnique) {
        return false;
    }
    const ItemCat cat = item ? item->cat : fallbackCat;
    if (!IsEnchantableCategory(cat) || cat == ItemCat::Ring) {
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

// Mirrors Quantum.EnchantmentsAPI::GetPotentialEnchantmentCount (Build 36823 @ 0x1839D7BDC):
// Enchantments of Type 1 (Buff) and Type 2 (Plagued Tradeoff/Curse) do NOT consume the 4-slot budget.
// Returns true conservatively if GUID is absent from catalog.
bool CountsTowardPotentialAffixCap(int64_t enchGuid) noexcept {
    const CatalogAffix* af = FindCatalogAffixByGuid(enchGuid);
    if (!af) {
        return true;
    }
    return af->enchType != 1u && af->enchType != 2u;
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

struct alignas(8) BridgeToggles {
    uint32_t requested;
    uint8_t owned[2];
    uint16_t reserved;
    ToggleBinding binding;
};
static_assert(sizeof(ToggleField) == 8 && offsetof(ToggleField, request) == 6);
static_assert(offsetof(BridgeToggles, owned) == 4 && offsetof(BridgeToggles, binding) == 8);
static_assert(offsetof(ToggleBinding, window) == 8 && offsetof(ToggleBinding, pid) == 16);
static_assert(offsetof(ToggleBinding, hero) == 24 && offsetof(ToggleBinding, frames) == 32);
static_assert(offsetof(ToggleBinding, fields) == 48 && sizeof(ToggleBinding) == 96);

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
    uint32_t padE4;                  // +0xE4

    // Version 4 additions: Nearby Shortcuts native TriggerEntityApi.TriggerEntity(Frame, Int64, Boolean)
    uint64_t fnTriggerEntity;        // +0xE8: Quantum.TriggerEntityApi.TriggerEntity (3 params)
    uint64_t miTriggerEntity;        // +0xF0: MethodInfo* for TriggerEntity (passed in r9)
    int64_t  shortcutLinkedId;       // +0xF8: sign-extended int32_t InstanceGuid
    int32_t  shortcutEntIndex;       // +0x100: target EntityRef.Index (< 0 skips Frame::Exists check)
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
    BridgeToggles toggles;           // v6, independent of all one-shot command payloads
};

static_assert(sizeof(SimBridgeMailbox) <= kSimBridgePageSz, "SimBridgeMailbox must fit in RW page");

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
static_assert(offsetof(SimBridgeMailbox, fnTriggerEntity) == 0xE8, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, miTriggerEntity) == 0xF0, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, shortcutLinkedId) == 0xF8, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, shortcutEntIndex) == 0x100, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, shortcutEntVersion) == 0x104, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, shortcutAllowTriggered) == 0x108, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, fnMarkItemKnown) == 0x110, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, recipeFlags) == 0x118, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, recipeLearnedCount) == 0x11C, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, recipeProcessedCount) == 0x120, "SimBridgeMailbox layout mismatch");
static_assert(offsetof(SimBridgeMailbox, recipeGuids) == 0x128, "SimBridgeMailbox layout mismatch");

// Minimal x64 assembler with automatic rel32 label resolution (no manual jump arithmetic).
struct X64Emit {
    struct Label {
        size_t bound = static_cast<size_t>(-1);
        std::vector<size_t> fixups;
    };

    std::vector<uint8_t> code;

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
    void Jmp(Label& lbl)  { Emit8(0xE9); EmitRel32Ref(lbl); }
    void Jb(Label& lbl)   { EmitBytes({0x0F, 0x82}); EmitRel32Ref(lbl); }
    void Jae(Label& lbl)  { EmitBytes({0x0F, 0x83}); EmitRel32Ref(lbl); }
    void Jz(Label& lbl)   { EmitBytes({0x0F, 0x84}); EmitRel32Ref(lbl); }
    void Jne(Label& lbl)  { EmitBytes({0x0F, 0x85}); EmitRel32Ref(lbl); }
    void Js(Label& lbl)   { EmitBytes({0x0F, 0x88}); EmitRel32Ref(lbl); }
    void Jns(Label& lbl)  { EmitBytes({0x0F, 0x89}); EmitRel32Ref(lbl); }
    void Jle(Label& lbl)  { EmitBytes({0x0F, 0x8E}); EmitRel32Ref(lbl); }
    void Jg(Label& lbl)   { EmitBytes({0x0F, 0x8F}); EmitRel32Ref(lbl); }
};

extern "C" const uint8_t NrfwToggleUpdate[], NrfwToggleUpdateEnd[];

std::vector<uint8_t> BuildSimBridgeStub() {
    X64Emit e;
    X64Emit::Label lToggleUpdate, lCheckCommand;
    constexpr auto toggleOff = static_cast<uint32_t>(offsetof(SimBridgeMailbox, toggles));
    X64Emit::Label lTail, lSlow, lBail, lReleaseAndBail, lCheckGold, lCheckShortcut, lDoTrigger, lCheckRecipe, lUnknownOp;
    X64Emit::Label lErrCancelled, lErrInvalidEnt, lErrNotFound, lErrNotHeroItem, lErrGuid;
    X64Emit::Label lCountPos, lCountReady, lClampRarityMagic, lClampRarityWhite, lRarityOk;
    X64Emit::Label lDoAddGold, lGoldOk, lRecipeCntOk, lRecipeLoop, lRecipeNext, lRecipeDone, lDone;

    // Entry: Hook_Update(rcx=this, rdx=frame, r8=methodInfo); RSP % 16 == 8.
    // lea rax, [rip + (0x1000 - 7)]  -> rax = remoteBase + 0x1000 = &mailbox
    e.EmitBytes({0x48, 0x8D, 0x05});
    e.Emit32(static_cast<uint32_t>(kSimBridgePageSz - 7));

    // test rdx, rdx ; jz lTail
    e.EmitBytes({0x48, 0x85, 0xD2});
    e.Jz(lTail);

    // Both live frames service the toggles. Only Verified can consume commands.
    e.EmitBytes({0x44, 0x8B, 0x48, 0x40}); // mov r9d, [rax + pendingSeq]
    e.EmitBytes({0x48, 0x83, 0xB8}); e.Emit32(toggleOff); e.Emit8(0); // requested | owned
    e.Jne(lSlow);
    e.EmitBytes({0x80, 0x7A, static_cast<uint8_t>(kOffFrameVerified), 0x00});
    e.Jz(lTail);

    // cmp r9d, dword ptr [rax + 0x44] (handledSeq) ; jne lSlow
    e.EmitBytes({0x44, 0x3B, 0x48, 0x44});
    e.Jne(lSlow);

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
    e.Jz(lCheckCommand);
    e.EmitBytes({0x48, 0x89, 0xFA});                      // rdx = live frame
    e.Emit8(0xE8); e.EmitRel32Ref(lToggleUpdate);
    e.Bind(lCheckCommand);
    e.EmitBytes({0x80, 0x7F, static_cast<uint8_t>(kOffFrameVerified), 0x00});
    e.Jz(lReleaseAndBail);
    // Re-check pendingSeq/handledSeq under exclusive claim.
    e.EmitBytes({0x44, 0x3B, 0x6B, 0x44});       // cmp r13d, dword ptr [rbx + 0x44] (handledSeq)
    e.Jz(lReleaseAndBail);
    e.EmitBytes({0x44, 0x3B, 0x6B, 0x40});       // cmp r13d, dword ptr [rbx + 0x40] (pendingSeq)
    e.Jne(lReleaseAndBail);

    // Zero result fields [rbx + 0xB0 .. 0xD4] (10 dwords; stops before heroItemDataClass at +0xD8)
    for (uint8_t off = 0xB0; off <= 0xD4; off += 4) {
        // mov dword ptr [rbx + disp32], 0
        e.EmitBytes({0xC7, 0x83});
        e.Emit32(off);
        e.Emit32(0);
    }
    // Zero recipe output counters ([rbx + 0x11C], [rbx + 0x120])
    e.EmitBytes({0xC7, 0x83}); e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, recipeLearnedCount))); e.Emit32(0);
    e.EmitBytes({0xC7, 0x83}); e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, recipeProcessedCount))); e.Emit32(0);

    // Check cancelled flag ([rbx + 0xE0]) before executing any op
    // cmp dword ptr [rbx + 0xE0], 0 ; jne lErrCancelled
    e.EmitBytes({0x83, 0xBB});
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, cancelled)));
    e.Emit8(0x00);
    e.Jne(lErrCancelled);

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
    e.Jg(lCountPos);
    e.EmitBytes({0xB8, 0x01, 0x00, 0x00, 0x00}); // mov eax, 1
    e.Bind(lCountPos);
    e.EmitBytes({0x41, 0x83, 0xB9, 0x80, 0x00, 0x00, 0x00, 0x01}); // cmp dword ptr [r9 + 0x80], 1
    e.Jg(lCountReady);
    e.EmitBytes({0x83, 0xF8, 0x32});       // cmp eax, 50
    e.Jle(lCountReady);
    e.EmitBytes({0xB8, 0x32, 0x00, 0x00, 0x00}); // mov eax, 50
    e.Bind(lCountReady);
    e.EmitBytes({0x48, 0x89, 0x44, 0x24, 0x20}); // mov qword ptr [rsp + 0x20], rax

    // Defense-in-depth rarity clamp mirroring MaxSafeForcedRarity (Build 36823):
    //   - Pipes (WeaponType==39) -> 0 (White ONLY; empty T0/T1/T2 hits int 3 @ 0x1817F8318 on Rarity!=0!)
    //   - Non-Potential offhands (WeaponType 32/33/41) -> 0 (White safe fallback)
    //   - Rings (+0x4C != 0) & Quivers (+0x44 != 0) -> clamp Rarity >= 2 down to 1 (Magic)
    e.EmitBytes({0x80, 0x7B, 0x70, 0x00}); // cmp byte ptr [rbx + 0x70], 0 (createParams.HasValue)
    e.Jz(lRarityOk);
    e.EmitBytes({0x80, 0x7B, 0x7E, 0x00}); // cmp byte ptr [rbx + 0x7E], 0 (createParams.Rarity)
    e.Jz(lRarityOk);
    e.EmitBytes({0x41, 0x80, 0xB9, 0xB0, 0x00, 0x00, 0x00, 0x00}); // cmp byte ptr [r9 + 0xB0], 0 (IsUnique)
    e.Jne(lRarityOk);
    e.EmitBytes({0x41, 0x83, 0x79, 0x3C, 0x27}); // cmp dword ptr [r9 + 0x3C], 39 (Pipe)
    e.Jz(lClampRarityWhite);
    e.EmitBytes({0x41, 0x83, 0x79, 0x3C, 0x20}); // cmp dword ptr [r9 + 0x3C], 32 (Orb/frigidSkull)
    e.Jz(lClampRarityWhite);
    e.EmitBytes({0x41, 0x83, 0x79, 0x3C, 0x21}); // cmp dword ptr [r9 + 0x3C], 33 (Light/torch)
    e.Jz(lClampRarityWhite);
    e.EmitBytes({0x41, 0x83, 0x79, 0x3C, 0x29}); // cmp dword ptr [r9 + 0x3C], 41 (Offhand trinket)
    e.Jz(lClampRarityWhite);
    e.EmitBytes({0x80, 0x7B, 0x7E, 0x02}); // cmp byte ptr [rbx + 0x7E], 2
    e.Jb(lRarityOk);
    e.EmitBytes({0x41, 0x83, 0x79, 0x4C, 0x00}); // cmp dword ptr [r9 + 0x4C], 0 (TrinketType != 0 -> Ring)
    e.Jne(lClampRarityMagic);
    e.EmitBytes({0x41, 0x83, 0x79, 0x44, 0x00}); // cmp dword ptr [r9 + 0x44], 0 (QuiverType != 0 -> Quiver)
    e.Jne(lClampRarityMagic);
    e.Jmp(lRarityOk);
    e.Bind(lClampRarityWhite);
    e.EmitBytes({0xC6, 0x43, 0x7E, 0x00}); // mov byte ptr [rbx + 0x7E], 0 (White)
    e.Jmp(lRarityOk);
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

    // mov dword ptr [rbx + 0xB0], 1 (kSimResOk) ; jmp lDone
    e.EmitBytes({0xC7, 0x83}); e.Emit32(0xB0); e.Emit32(static_cast<uint32_t>(kSimResOk));
    e.Jmp(lDone);

    // lErrCancelled:
    e.Bind(lErrCancelled);
    e.EmitBytes({0xC7, 0x83}); e.Emit32(0xB0); e.Emit32(static_cast<uint32_t>(kSimResCancelled));
    e.Jmp(lDone);

    // lErrInvalidEnt:
    e.Bind(lErrInvalidEnt);
    e.EmitBytes({0xC7, 0x83}); e.Emit32(0xB0); e.Emit32(static_cast<uint32_t>(kSimResInvalidEnt));
    e.Jmp(lDone);

    // lErrNotFound:
    e.Bind(lErrNotFound);
    e.EmitBytes({0xC7, 0x83}); e.Emit32(0xB0); e.Emit32(static_cast<uint32_t>(kSimResAssetMiss));
    e.Jmp(lDone);

    // lErrNotHeroItem:
    e.Bind(lErrNotHeroItem);
    e.EmitBytes({0xC7, 0x83}); e.Emit32(0xB0); e.Emit32(static_cast<uint32_t>(kSimResNotHeroItem));
    e.Jmp(lDone);

    // lErrGuid:
    e.Bind(lErrGuid);
    e.EmitBytes({0xC7, 0x83}); e.Emit32(0xB0); e.Emit32(static_cast<uint32_t>(kSimResGuidMismatch));
    e.Jmp(lDone);

    // lCheckGold:
    e.Bind(lCheckGold);
    e.EmitBytes({0x83, 0x7B, 0x48, 0x02}); // cmp dword ptr [rbx + 0x48], 2
    e.Jne(lCheckShortcut);

    // ---- OP_GOLD (2) ----
    e.EmitBytes({0x8B, 0x43, 0x68});       // mov eax, [rbx + 0x68] (goldDelta)
    e.EmitBytes({0x85, 0xC0});             // test eax, eax
    e.Jz(lGoldOk);
    e.Jg(lDoAddGold);

    // RemoveGold(rcx=frame, rdx=heroEntity, r8d=-goldDelta, r9=nullptr)
    e.EmitBytes({0x3D, 0x00, 0x00, 0x00, 0x80}); // cmp eax, INT32_MIN (guard neg overflow)
    e.Jz(lGoldOk);
    e.EmitBytes({0xF7, 0xD8});             // neg eax
    e.EmitBytes({0x48, 0x89, 0xF9});       // mov rcx, rdi
    e.EmitBytes({0x48, 0x8B, 0x53, 0x50}); // mov rdx, [rbx + 0x50]
    e.EmitBytes({0x41, 0x89, 0xC0});       // mov r8d, eax
    e.EmitBytes({0x45, 0x31, 0xC9});       // xor r9d, r9d
    e.EmitBytes({0xFF, 0x53, 0x38});       // call qword ptr [rbx + 0x38] (fnRemoveGold)
    e.EmitBytes({0x89, 0x83}); e.Emit32(0xB4); // mov [rbx + 0xB4], eax
    e.Jmp(lGoldOk);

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

    e.Bind(lGoldOk);
    e.EmitBytes({0xC7, 0x83}); e.Emit32(0xB0); e.Emit32(static_cast<uint32_t>(kSimResOk));
    e.Jmp(lDone);

    // lCheckShortcut:
    e.Bind(lCheckShortcut);
    e.EmitBytes({0x83, 0x7B, 0x48, 0x03}); // cmp dword ptr [rbx + 0x48], 3 (kSimOpTriggerShortcut)
    e.Jne(lCheckRecipe);

    // ---- OP_TRIGGER_SHORTCUT (3) ----
    // Require fnTriggerEntity ([rbx + 0xE8]) != 0
    e.EmitBytes({0x4C, 0x8B, 0x93});       // mov r10, qword ptr [rbx + 0xE8]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, fnTriggerEntity)));
    e.EmitBytes({0x4D, 0x85, 0xD2});       // test r10, r10
    e.Jz(lUnknownOp);

    // If shortcutEntIndex ([rbx + 0x100]) >= 0, validate targetEntity via Frame::Exists on rdi (Frame*)
    e.EmitBytes({0x8B, 0x83});             // mov eax, dword ptr [rbx + 0x100] (index)
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, shortcutEntIndex)));
    e.EmitBytes({0x85, 0xC0});             // test eax, eax
    e.Js(lDoTrigger);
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

    // lDoTrigger: Quantum.TriggerEntityApi.TriggerEntity(rcx=frame, rdx=linkedEntityId,
    //                                                    r8b=allowWhileTriggered, r9=miTriggerEntity)
    e.Bind(lDoTrigger);
    e.EmitBytes({0x48, 0x89, 0xF9});       // mov rcx, rdi
    e.EmitBytes({0x48, 0x8B, 0x93});       // mov rdx, qword ptr [rbx + 0xF8]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, shortcutLinkedId)));
    e.EmitBytes({0x44, 0x0F, 0xB6, 0x83}); // movzx r8d, byte ptr [rbx + 0x108]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, shortcutAllowTriggered)));
    e.EmitBytes({0x4C, 0x8B, 0x8B});       // mov r9, qword ptr [rbx + 0xF0]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, miTriggerEntity)));
    e.EmitBytes({0xFF, 0x93});             // call qword ptr [rbx + 0xE8] (fnTriggerEntity)
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, fnTriggerEntity)));
    e.EmitBytes({0xC7, 0x83}); e.Emit32(0xB0); e.Emit32(static_cast<uint32_t>(kSimResOk));
    e.Jmp(lDone);

    // lCheckRecipe:
    e.Bind(lCheckRecipe);
    e.EmitBytes({0x83, 0x7B, 0x48, 0x04}); // cmp dword ptr [rbx + 0x48], 4 (kSimOpLearnRecipe)
    e.Jne(lUnknownOp);

    // ---- OP_LEARN_RECIPE (4) ----
    // Verify fnMarkItemKnown ([rbx + 0x110]) != 0
    e.EmitBytes({0x48, 0x8B, 0x83});
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, fnMarkItemKnown)));
    e.EmitBytes({0x48, 0x85, 0xC0});       // test rax, rax
    e.Jz(lUnknownOp);

    // Clamp batch count [rbx + 0x4C] to [0, kSimBridgeMaxRecipeBatch (64)]
    e.EmitBytes({0x44, 0x8B, 0x73, 0x4C}); // mov r14d, dword ptr [rbx + 0x4C]
    e.EmitBytes({0x45, 0x85, 0xF6});       // test r14d, r14d
    e.Jle(lRecipeDone);
    e.EmitBytes({0x41, 0x83, 0xFE, static_cast<uint8_t>(kSimBridgeMaxRecipeBatch)}); // cmp r14d, 64
    e.Jle(lRecipeCntOk);
    e.EmitBytes({0x41, 0xBE});
    e.Emit32(static_cast<uint32_t>(kSimBridgeMaxRecipeBatch)); // mov r14d, 64
    e.Bind(lRecipeCntOk);

    e.EmitBytes({0x45, 0x31, 0xFF});       // xor r15d, r15d (i = 0)
    e.Bind(lRecipeLoop);
    e.EmitBytes({0x45, 0x39, 0xF7});       // cmp r15d, r14d
    e.EmitBytes({0x0F, 0x8D}); e.EmitRel32Ref(lRecipeDone); // jge lRecipeDone

    // Load recipeGuids[i]; skip zero GUIDs safely.
    e.EmitBytes({0x4D, 0x63, 0xC7});       // movsxd r8, r15d
    e.EmitBytes({0x4E, 0x8B, 0x84, 0xC3}); // mov r8, qword ptr [rbx + r8*8 + 0x128]
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, recipeGuids)));
    e.EmitBytes({0x4D, 0x85, 0xC0});       // test r8, r8
    e.Jz(lRecipeNext);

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
    e.Jz(lRecipeNext);
    e.EmitBytes({0xFF, 0x83});             // inc dword ptr [rbx + 0x11C] (recipeLearnedCount)
    e.Emit32(static_cast<uint32_t>(offsetof(SimBridgeMailbox, recipeLearnedCount)));

    e.Bind(lRecipeNext);
    e.EmitBytes({0x41, 0xFF, 0xC7});       // inc r15d
    e.Jmp(lRecipeLoop);

    e.Bind(lRecipeDone);
    e.EmitBytes({0xC7, 0x83}); e.Emit32(0xB0); e.Emit32(static_cast<uint32_t>(kSimResOk));
    e.Jmp(lDone);

    // lUnknownOp:
    e.Bind(lUnknownOp);
    e.EmitBytes({0xC7, 0x83}); e.Emit32(0xB0); e.Emit32(static_cast<uint32_t>(kSimResUnknownOp));

    // lDone:
    e.Bind(lDone);
    e.EmitBytes({0x0F, 0xAE, 0xF8});       // sfence
    e.EmitBytes({0x44, 0x89, 0x6B, 0x44}); // mov dword ptr [rbx + 0x44], r13d (handledSeq = pendingSeq)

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
    const size_t n = std::min<size_t>(static_cast<size_t>(count), static_cast<size_t>(arrLen));
    outPtrs.resize(n);
    if (!proc.ReadBytes(arrPtr + kOffIl2CppArrData, outPtrs.data(), n * sizeof(uintptr_t))) {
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
        GiveItem,
        SetGold,
        AddGold,
        SetCrucibleCurrency,
        TriggerShortcut,
        UnlockAllScribeRecipes,
    };

    Type type = Type::SetLevel;
    int32_t level = 1;
    int32_t classId = 0;
    int32_t value = 0;
    bool flag = false;
    std::vector<int32_t> classIds;

    TransformItemRequest transformReq{};
    EditItemStatsRequest statsReq{};
    EditItemAffixesRequest affixesReq{};
    GiveItemRequest giveReq{};

    int32_t shortcutInstanceGuid = 0;
    int32_t shortcutEntIndex = -1;
    int32_t shortcutEntVersion = 0;
    ShortcutKind shortcutKind = ShortcutKind::Unknown;
    bool shortcutReusable = false;
};

struct TrainerEngine::Impl {
    mutable SRWLOCK snapshotLock = SRWLOCK_INIT;
    LiveSnapshot snapshot{};

    SRWLOCK commandLock = SRWLOCK_INIT;
    std::deque<TrainerCommand> commandQueue;
    uint64_t writableRevision = 0; // protected by commandLock; zero closes admission
    uint64_t realmRevision = 0; // commandLock, solo-only operations
    uint64_t worldRevision = GetTickCount64(); // worker only
    WorldIdentity activeWorld{};
    WorldAccess activeAccess = WorldAccess::Unavailable;
    bool writeInvalidated = false; // sticky until the worker has discarded the entire batch

    std::atomic<bool> running{false};
    std::atomic<bool> stopRequested{false};
    std::atomic<bool> forceBagRefresh{true};
    std::atomic<bool> shortcutsScanEnabled{false};
    std::atomic<bool> forceShortcutRefresh{false};
    std::atomic<bool> englishUi{false};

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
    enum class CostRequest { None, Enable, Disable };
    std::atomic<CostRequest> costRequest{CostRequest::None};
    upgrade_costs::Guard upgradeGuard;
    struct UpgradeState {
        upgrade_costs::Changes changes;
        WorldIdentity world{};
        bool active = false;
        bool starting = false;
        bool available = false;
        ULONGLONG lastProbe = 0;
    } upgrades;

    uintptr_t ownerWindow = 0;
    ToggleBinding toggleBinding{};
    uint32_t publishedToggles = 0;
    bool toggleWarningShown = false;
    uint32_t confirmedControls = 0; // worker only, last local readback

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
        bool targetsResolved = false;
        bool shortcutReady = false;
    } simTargets{};
    uintptr_t simRemoteBase = 0;
    bool simBridgeInstalled = false;
    ULONGLONG lastSimBridgeAttemptMs = 0;

    // Reusable worker-thread scratch buffer for F6 60Hz inventory durability scans
    std::vector<uint8_t> durabilityScanBuf;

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
    SharedShortcutList cachedShortcuts{};
    uint64_t lastShortcutsHash = 0;
    uint64_t shortcutsRevision = 0;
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

    void Stop() {
        if (!running.load() && threadHandle == nullptr) {
            return;
        }
        stopRequested.store(true);
        if (wakeEvent != nullptr) {
            SetEvent(wakeEvent);
        }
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

    bool SetToggles(uint64_t revision, const TogglePatch& patch) {
        SrwExclusiveLock guard(commandLock);
        if (!AcceptsEdits(revision)) {
            PublishActionFeedback(false, CannotEdit());
            return false;
        }
        if (patch.freeUpgrades && revision != realmRevision) {
            PublishActionFeedback(false, Tr(L"F7 会修改全局费用，仅限单人王国", L"F7 changes global costs. Solo realms only."));
            return false;
        }
        if (!patch.lockHp && !patch.lockStamina && !patch.infiniteFocus && !patch.invincible &&
            !patch.invisible && !patch.infiniteDurability && !patch.freeUpgrades) return false;

        if (patch.lockHp) lockHp = *patch.lockHp;
        if (patch.lockStamina) lockStamina = *patch.lockStamina;
        if (patch.infiniteFocus) infiniteFocus = *patch.infiniteFocus;
        if (patch.invincible) invincible = *patch.invincible;
        if (patch.invisible) invisible = *patch.invisible;
        if (patch.infiniteDurability) infiniteDurability = *patch.infiniteDurability;
        if (patch.freeUpgrades) costRequest.store(*patch.freeUpgrades ? CostRequest::Enable : CostRequest::Disable);
        WakeWorker();
        return true;
    }

    bool EnqueueCommand(uint64_t revision, TrainerCommand cmd) {
        SrwExclusiveLock guard(commandLock);
        if (!AcceptsEdits(revision)) {
            PublishActionFeedback(false, CannotEdit());
            return false;
        }
        if (cmd.type == TrainerCommand::Type::TriggerShortcut && revision != realmRevision) {
            PublishActionFeedback(false, Tr(L"机关会改变共享场景，仅限单人王国", L"World triggers require a solo realm."));
            return false;
        }
        if (cmd.type == TrainerCommand::Type::UnlockAllScribeRecipes &&
            unlockRecipesInFlight.exchange(true)) return false;
        commandQueue.push_back(std::move(cmd));
        WakeWorker();
        return true;
    }

    void PublishActionFeedback(bool success, std::wstring message) {
        SrwExclusiveLock guard(snapshotLock);
        snapshot.lastActionSuccess = success;
        snapshot.lastActionMessage = std::move(message);
        snapshot.lastActionSeq = ++nextActionSeq;
    }

    static DWORD WINAPI ThreadEntry(LPVOID param) {
        auto* self = static_cast<Impl*>(param);
        self->WorkerLoop();
        return 0;
    }

    bool HasAnyActiveOrPendingToggle() const noexcept {
        // Recovery must keep ticking even if a new session is still loading.
        if (upgrades.starting || upgrades.changes.Pending() || costRequest.load() != CostRequest::None) return true;
        if (!CanEditHero(activeAccess)) return false;
        return lockHp.load() || lockStamina.load() || infiniteFocus.load() ||
               invincible.load() || invisible.load() || infiniteDurability.load() ||
               publishedToggles != 0;
    }

    void TransitionTo(const WorldIdentity& identity, WorldAccess access) {
        if (identity == activeWorld && access == activeAccess) return;
        // Close admission before releasing the previous world. A producer that
        // races this block either gets drained or fails the revision check.
        {
            SrwExclusiveLock guard(commandLock);
            writableRevision = realmRevision = 0;
            costRequest.store(CostRequest::None);
            if (!commandQueue.empty() || lockHp || lockStamina || infiniteFocus ||
                invincible || invisible || infiniteDurability) {
                PublishActionFeedback(false, Tr(L"会话已变化，已取消排队操作并关闭保护",
                    L"Session changed. Pending edits cancelled and toggles switched off."));
            }
            commandQueue.clear();
            unlockRecipesInFlight = false;
            lockHp = lockStamina = infiniteFocus = invincible = invisible = infiniteDurability = false;
        }
        if (simBridgeInstalled) {
            ReleaseToggleRequest();
            UninstallSimBridge();
        }
        lastSimBridgeAttemptMs = 0;

        toggleBinding = {};
        publishedToggles = 0;
        toggleWarningShown = false;
        confirmedControls = 0;
        activeWorld = identity;
        activeAccess = access;
        writeInvalidated = false;
        ++worldRevision;
        itemTables.Reset();
        lastTablesAttemptMs = 0;
        cachedBagItems = SharedBagList{};
        lastBagHash = 0;
        cachedGold = cachedCrucible = cachedLearnedRecipes = 0;
        cachedHasRecipeProgress = lastRecipeReadOk = false;
        forceBagRefresh = forceRecipeRefresh = true;
        lastRecipeReadMs = 0;
        cachedShortcuts.reset();
        lastShortcutsHash = lastShortcutScanMs = shortcutFollowUpRefreshMs = 0;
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
        minAttrCompStride = 0;
        attrFieldResolved = false;
        lastAttrResolveAttemptMs = 0;
        compIds.Reset();
        runtimeResolved = false;
        lastResolveStage = RuntimeResolveStage::Pending;
        simTargets = {};
        simRemoteBase = 0;
        simBridgeInstalled = false;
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
        durabilityScanBuf.clear();
        forceBagRefresh.store(true);
        staticClassKindCache.clear();
        cachedShortcuts.reset();
        lastShortcutsHash = 0;
        lastShortcutScanMs = 0;
        shortcutFollowUpRefreshMs = 0;
        forceShortcutRefresh.store(false);
        toggleBinding = {};
        publishedToggles = 0;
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

            if (!compIds.AllCoreValid()) {
                lastResolveStage = RuntimeResolveStage::ComponentIdsMap;
                return false;
            }
        }

        EnsureAttributeFieldResolved();

        runtimeResolved = true;
        return true;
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
        Il2CppMethodDesc trig{};
        if (simTargets.triggerApiClass != 0 &&
            il2cpp.FindMethod(proc, simTargets.triggerApiClass, "TriggerEntity", 3, trig) &&
            ProcessMemory::IsValidUserAddress(trig.methodPointer)) {
            simTargets.fnTriggerEntity = trig.methodPointer;
            simTargets.miTriggerEntity = trig.methodInfo;
            simTargets.shortcutReady = true;
            return true;
        }
        return false;
    }

    // Resolves Quantum simulation bridge targets dynamically (zero hardcoded RVAs).
    // Kept separate from EnsureRuntimeResolved() so attaching on the Main Menu before
    // IL2CPP lazily populates CommandProcessingSystem/InventoryAPI methods retries cleanly in-world.
    bool ResolveSimTargets() {
        if (simTargets.targetsResolved) {
            ResolveShortcutTriggerTarget();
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
            return true;
        }
        return false;
    }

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

    bool EnsureSimBridgeInstalled() {
        if (!StillWritable()) return false;
        if (!simTargets.targetsResolved && !ResolveSimTargets()) {
            return false;
        }
        if (!RefreshAssetLookupTarget()) {
            return false;
        }
        if (simBridgeInstalled && ProcessMemory::IsValidUserAddress(simRemoteBase)) {
            // Do NOT tear fnFindAsset/findAssetSlot while an op may be in flight;
            // InvokeSimBridge() refreshes them strictly after pendingSeq == handledSeq && inHookCount == 0.
            const uintptr_t mbAddr = simRemoteBase + kSimBridgePageSz;
            SimBridgeMailbox mb{};
            if (proc.Read<SimBridgeMailbox>(mbAddr, mb) &&
                mb.magic == kSimBridgeMagic &&
                mb.stubVersion == kSimBridgeVersion) {
                return true;
            }
            simBridgeInstalled = false;
            simRemoteBase = 0;
        }

        uintptr_t curVtablePtr = 0;
        toggleBinding = {};
        publishedToggles = 0;
        if (!proc.ReadPointer(simTargets.vtableSlotAddr, curVtablePtr) ||
            !ProcessMemory::IsValidUserAddress(curVtablePtr)) {
            return false;
        }

        if (!StillWritable()) return false;
        // Crash / restart recovery: check if a previous trainer instance left a valid bridge in this vtable slot.
        if (curVtablePtr != simTargets.origUpdate) {
            SimBridgeMailbox oldMb{};
            if (proc.Read<SimBridgeMailbox>(curVtablePtr + kSimBridgePageSz, oldMb) &&
                oldMb.magic == kSimBridgeMagic &&
                oldMb.origUpdate == simTargets.origUpdate) {
                if (oldMb.stubVersion == kSimBridgeVersion) {
                    const uintptr_t mbAddr = curVtablePtr + kSimBridgePageSz;
                    // Never inherit requests from another window, including
                    // during an immediate restart while simulation is paused.
                    if (!proc.Write<uint32_t>(mbAddr + offsetof(SimBridgeMailbox, toggles), 0)) {
                        return false;
                    }
                    // Wait until idle before refreshing function pointers so we never tear an in-flight op.
                    const ULONGLONG waitStart = GetTickCount64();
                    while (oldMb.pendingSeq != oldMb.handledSeq || oldMb.inHookCount != 0) {
                        if (GetTickCount64() - waitStart >= 300) {
                            return false;
                        }
                        Sleep(10);
                        if (!proc.Read<SimBridgeMailbox>(mbAddr, oldMb)) {
                            return false;
                        }
                    }
                    if (!StillWritable()) return false;
                    const uint32_t zeroCancel = 0;
                    if (!proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, fnFindAsset), simTargets.fnFindAsset) ||
                        !proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, findAssetSlot), simTargets.findAssetSlot) ||
                        !proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, fnCreateInto), simTargets.fnCreateInto) ||
                        !proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, fnAddGold), simTargets.fnAddGold) ||
                        !proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, fnRemoveGold), simTargets.fnRemoveGold) ||
                        !proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, heroItemDataClass), simTargets.heroItemDataClass) ||
                        !proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, fnTriggerEntity), simTargets.fnTriggerEntity) ||
                        !proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, miTriggerEntity), simTargets.miTriggerEntity) ||
                        !proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, fnMarkItemKnown), simTargets.fnMarkItemKnown) ||
                        !proc.Write<uint32_t>(mbAddr + offsetof(SimBridgeMailbox, cancelled), zeroCancel)) {
                        return false;
                    }
                    simRemoteBase = curVtablePtr;
                    simBridgeInstalled = true;
                    return true;
                }
                // Different stub version: cancel pending op, restore original vtable pointer,
                // and wait for inHookCount == 0 (matching UninstallSimBridge) before installing fresh block.
                const uintptr_t oldMbAddr = curVtablePtr + kSimBridgePageSz;
                const uint32_t cancelFlag = 1;
                proc.Write<uint32_t>(oldMbAddr + offsetof(SimBridgeMailbox, cancelled), cancelFlag);
                if (!proc.Write<uintptr_t>(simTargets.vtableSlotAddr, simTargets.origUpdate)) {
                    return false;
                }
                bool drained = false;
                for (int attempt = 0; attempt < 15; ++attempt) {
                    uint32_t activeCount = 1;
                    if (proc.Read<uint32_t>(oldMbAddr + offsetof(SimBridgeMailbox, inHookCount), activeCount) &&
                        activeCount == 0) {
                        drained = true;
                        break;
                    }
                    Sleep(20);
                }
                if (!drained) {
                    return false;
                }
            } else {
                return false;
            }
        }

        const std::vector<uint8_t> stub = BuildSimBridgeStub();
        if (stub.empty() || stub.size() > kSimBridgePageSz) {
            return false;
        }

        const uintptr_t remote = proc.AllocRemoteMemory(kSimBridgeAllocSz, PAGE_READWRITE);
        if (!ProcessMemory::IsValidUserAddress(remote)) {
            return false;
        }

        std::vector<uint8_t> codePage(kSimBridgePageSz, 0xCC);
        std::memcpy(codePage.data(), stub.data(), stub.size());

        SimBridgeMailbox mb{};
        mb.magic = kSimBridgeMagic;
        mb.stubVersion = kSimBridgeVersion;
        mb.origUpdate = simTargets.origUpdate;
        mb.fnFindAsset = simTargets.fnFindAsset;
        mb.findAssetSlot = simTargets.findAssetSlot;
        mb.fnCreateInto = simTargets.fnCreateInto;
        mb.fnAddGold = simTargets.fnAddGold;
        mb.fnRemoveGold = simTargets.fnRemoveGold;
        mb.heroItemDataClass = simTargets.heroItemDataClass;
        mb.fnMarkItemKnown = simTargets.fnMarkItemKnown;
        mb.cancelled = 0;
        mb.fnTriggerEntity = simTargets.fnTriggerEntity;
        mb.miTriggerEntity = simTargets.miTriggerEntity;

        if (!proc.WriteBytes(remote, codePage.data(), codePage.size()) ||
            !proc.Write<SimBridgeMailbox>(remote + kSimBridgePageSz, mb) ||
            !proc.ProtectRemoteMemory(remote, kSimBridgePageSz, PAGE_EXECUTE_READ) ||
            !proc.FlushRemoteInstructionCache(remote, kSimBridgePageSz)) {
            proc.FreeRemoteMemory(remote);
            return false;
        }

        if (!StillWritable() || !proc.Write<uintptr_t>(simTargets.vtableSlotAddr, remote)) {
            proc.FreeRemoteMemory(remote);
            return false;
        }

        simRemoteBase = remote;
        simBridgeInstalled = true;
        return true;
    }

    void UninstallSimBridge() {
        if (!simBridgeInstalled || !proc.IsAttached() || !proc.IsProcessAlive()) {
            simBridgeInstalled = false;
            simRemoteBase = 0;
            return;
        }
        // Allow Update to undo our bits before disconnecting it. A paused game
        // cannot acknowledge yet. Leave the cancelled bridge in place in that
        // case so the first update on resume can still finish the release.
        const uintptr_t mbAddr = simRemoteBase + kSimBridgePageSz;
        proc.Write<uint32_t>(mbAddr + offsetof(SimBridgeMailbox, cancelled), 1);
        proc.Write<uint32_t>(ToggleAddress(), 0);
        const ULONGLONG start = GetTickCount64();
        do {
            SimBridgeMailbox mb{};
            if (!proc.Read(mbAddr, mb) || mb.magic != kSimBridgeMagic ||
                mb.stubVersion != kSimBridgeVersion) {
                break;
            }
            if (!mb.inHookCount && !mb.toggles.requested &&
                !mb.toggles.owned[0] && !mb.toggles.owned[1]) {
                uintptr_t cur = 0;
                if (proc.ReadPointer(simTargets.vtableSlotAddr, cur) && cur == simRemoteBase) {
                    proc.Write(simTargets.vtableSlotAddr, simTargets.origUpdate);
                }
                break;
            }
            Sleep(5);
        } while (GetTickCount64() - start < 300);

        // A paused thread may still be in the fast path or epilogue with
        // inHookCount == 0. As before, never free a published 8 KB bridge.
        simBridgeInstalled = false;
        simRemoteBase = 0;
    }

    SimInvokeStatus InvokeSimBridge(const SimBridgeMailbox& prepared, SimBridgeMailbox& outMb, DWORD timeoutMs = 1500) {
        if (activeAccess == WorldAccess::Coop) {
            EntityRef target{};
            std::memcpy(&target, &prepared.heroEntity, sizeof(target));
            // In co-op the original personal operations may only name our own hero.
            if (target != activeWorld.hero || (prepared.op != kSimOpLearnRecipe && prepared.op != kSimOpGold &&
                !(prepared.op == kSimOpGiveItem && prepared.fallback == kFallbackAllOrNothing &&
                  (prepared.flags & kTransferFlagsSkipDistributedLoot)))) return SimInvokeStatus::Cancelled;
        }
        if (!EnsureSimBridgeInstalled()) {
            return writeInvalidated ? SimInvokeStatus::Cancelled : SimInvokeStatus::NotReady;
        }
        const uintptr_t mbAddr = simRemoteBase + kSimBridgePageSz;

        // Wait up to 300ms if a previous operation is still in flight on the game thread;
        // never overwrite payload or function pointers while pendingSeq != handledSeq || inHookCount != 0.
        SimBridgeMailbox curMb{};
        const ULONGLONG busyWaitStart = GetTickCount64();
        while (true) {
            if (!proc.Read<SimBridgeMailbox>(mbAddr, curMb)) {
                return SimInvokeStatus::NotReady;
            }
            if (curMb.pendingSeq == curMb.handledSeq && curMb.inHookCount == 0) {
                break;
            }
            if (GetTickCount64() - busyWaitStart >= 300) {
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
        if (curMb.fnTriggerEntity != simTargets.fnTriggerEntity ||
            curMb.miTriggerEntity != simTargets.miTriggerEntity) {
            if (!proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, fnTriggerEntity), simTargets.fnTriggerEntity) ||
                !proc.Write<uint64_t>(mbAddr + offsetof(SimBridgeMailbox, miTriggerEntity), simTargets.miTriggerEntity)) {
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
        const size_t scPayloadOff = offsetof(SimBridgeMailbox, shortcutLinkedId);
        const size_t scPayloadSize = offsetof(SimBridgeMailbox, fnMarkItemKnown) - scPayloadOff;
        if (!proc.WriteBytes(
                mbAddr + scPayloadOff,
                reinterpret_cast<const uint8_t*>(&prepared) + scPayloadOff,
                scPayloadSize)) {
            return SimInvokeStatus::NotReady;
        }
        if (prepared.op == kSimOpLearnRecipe) {
            const uint32_t safeCnt = static_cast<uint32_t>(
                std::clamp<int32_t>(prepared.count, 0, static_cast<int32_t>(kSimBridgeMaxRecipeBatch)));
            if (!proc.Write<uint32_t>(mbAddr + offsetof(SimBridgeMailbox, recipeFlags), prepared.recipeFlags)) {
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
        if (!StillWritable()) return SimInvokeStatus::Cancelled;
        if (!proc.Write<uint32_t>(mbAddr + offsetof(SimBridgeMailbox, pendingSeq), seq)) {
            return SimInvokeStatus::NotReady;
        }

        const ULONGLONG start = GetTickCount64();
        while (GetTickCount64() - start < timeoutMs) {
            if (!StillWritable() || !proc.Read<SimBridgeMailbox>(mbAddr, outMb)) {
                proc.Write<uint32_t>(mbAddr + offsetof(SimBridgeMailbox, cancelled), 1u);
                return SimInvokeStatus::Cancelled;
            }
            if (outMb.handledSeq == seq) {
                return SimInvokeStatus::Completed;
            }
            Sleep(8);
        }

        // Timeout: mark op cancelled so the stub skips execution when simulation resumes
        // (preventing phantom delayed item spawns or double gold on unpause).
        const uint32_t cancelFlag = 1;
        proc.Write<uint32_t>(mbAddr + offsetof(SimBridgeMailbox, cancelled), cancelFlag);
        // Re-check once in case the stub finished on the exact timeout boundary.
        if (StillWritable() && proc.Read<SimBridgeMailbox>(mbAddr, outMb) &&
            outMb.handledSeq == seq &&
            outMb.resultCode != kSimResCancelled) {
            return SimInvokeStatus::Completed;
        }
        return SimInvokeStatus::TimedOut;
    }

    // P0-4: Key RuntimeItemTables on BOTH world.game AND live ArmamentSystem pointer
    void EnsureItemTablesResolved(const ActiveWorldContext& world) {
        uintptr_t curArmSys = 0;
        proc.ReadPointer(world.verifiedFrame + kOffFrameArmamentSystem, curArmSys);
        if (itemTables.ready &&
            itemTables.cachedGame == world.game &&
            itemTables.cachedArmamentSys == curArmSys &&
            ProcessMemory::IsValidUserAddress(curArmSys)) {
            return;
        }
        const ULONGLONG now = GetTickCount64();
        if (lastTablesAttemptMs != 0 && now - lastTablesAttemptMs < 1000) {
            return;
        }
        lastTablesAttemptMs = now;
        LoadRuntimeItemTables(proc, world, itemTables);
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

    WorldAccess DetectAccess(WorldIdentity& id, bool solePlayer) const {
        int32_t mode = -1, type = -1;
        uintptr_t online = 0, network = 0, networkClass = 0, owner = 0;
        if (!proc.Read(id.quantum + kOffQuantumMode, mode) ||
            !proc.Read(id.session + kOffSessionDefinitionType, type) ||
            !proc.ReadPointer(id.session + kOffSessionOnlineHandler, online)) {
            return WorldAccess::Unverified;
        }
        // A shared realm can have just one player. The startup connectivity
        // flag and presence of a network object are both true even in solo.
        // Recognized live network simulation. Shared by itself is insufficient
        // during replay, reconnection and incomplete startup.
        if (mode == 0 && (type == 0 || type == 2 || type == 5 || type == 6) &&
            proc.ReadPointer(id.quantum + kOffQuantumNetwork, network) &&
            ProcessMemory::IsValidUserAddress(network) && proc.ReadPointer(network, networkClass) &&
            ProcessMemory::IsValidUserAddress(networkClass) && networkClass != localNetworkClass) {
            id.realmType = type;
            id.transport = network;
            return WorldAccess::Coop;
        }
        if (mode == 0 || type == 2 || type == 7 || online != 0 || !solePlayer) {
            return WorldAccess::Multiplayer;
        }
        // Local simulation + Private/Prologue/Encounter/Crucible realm only.
        if (mode != 1 || (type != 1 && type != 3 && type != 5 && type != 6) ||
            !localNetworkClass ||
            !proc.ReadPointer(id.quantum + kOffQuantumNetwork, network) ||
            !ProcessMemory::IsValidUserAddress(network) ||
            !proc.ReadPointer(network, networkClass) || networkClass != localNetworkClass ||
            !proc.ReadPointer(network + kOffLocalNetworkSession, owner) || owner != id.quantum) {
            return WorldAccess::Unverified;
        }
        id.realmType = type;
        id.transport = network;
        return WorldAccess::Local;
    }

    // PlayerViewsAPI.m_localPlayerState can be null even during normal solo
    // play. Only the local player map may designate a controller in that case.
    bool FindLocalHero(FrameEcsCache& ecs, int32_t player, EntityRef& hero,
                       int32_t& character, bool& solePlayer) const {
        SparseSetRaw ss{};
        if (compIds.playerController <= 0 || compIds.playerController >= ecs.ssLen ||
            !proc.Read(ecs.pSparseSets + static_cast<size_t>(compIds.playerController) * kSparseSetStride, ss) ||
            ss.componentId != compIds.playerController || ss.componentStride < 0x24C ||
            ss.denseBlockCapacity <= 0 || ss.denseBlockOffset < 0 ||
            ss.count <= 0 || ss.count > 32 || ss.denseBlockArrayCount <= 0 ||
            !ProcessMemory::IsValidUserAddress(ss.denseBlockArray)) {
            return false;
        }
        solePlayer = solePlayer && ss.count == 1;
        std::array<EntityRef, 32> controlled{};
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

    bool ResolveActiveWorld(ActiveWorldContext& out, bool& outHasVerified, bool& outHasPredicted) const {
        out = {};
        outHasVerified = false;
        outHasPredicted = false;

        if (!runtimeResolved || viewFrameClass == 0) {
            return false;
        }

        uintptr_t viewStatic = 0;
        if (!il2cpp.GetStaticFields(proc, viewFrameClass, viewStatic)) {
            return false;
        }
        uintptr_t viewFrame = 0;
        if (!proc.ReadPointer(viewStatic + static_cast<size_t>(offActiveViewFrame), viewFrame) ||
            !ProcessMemory::IsValidUserAddress(viewFrame)) {
            return false;
        }
        uintptr_t sessionHandler = 0;
        if (!proc.ReadPointer(viewFrame + static_cast<size_t>(offViewFrameSessionHandler), sessionHandler) ||
            !ProcessMemory::IsValidUserAddress(sessionHandler)) {
            return false;
        }

        uintptr_t session = 0;
        if (!proc.ReadPointer(sessionHandler + kOffSessionHandlerBoundHandle, session) ||
            !ProcessMemory::IsValidUserAddress(session)) {
            return false;
        }
        int32_t sessionState = 0;
        uint8_t insertedPlayer = 0;
        if (!proc.Read<int32_t>(session + kOffSessionState, sessionState) ||
            sessionState != kSessionStateRunning ||
            !proc.Read<uint8_t>(session + kOffSessionInsertedPlayer, insertedPlayer) ||
            insertedPlayer != 1) {
            return false;
        }

        uintptr_t game = 0;
        uintptr_t framesContainer = 0;
        uintptr_t verifiedFrame = 0;
        uintptr_t predictedFrame = 0;
        if (!proc.ReadPointer(session + kOffSessionGame, game) ||
            !ProcessMemory::IsValidUserAddress(game) ||
            !proc.ReadPointer(game + kOffGameCurrentFrames, framesContainer) ||
            !ProcessMemory::IsValidUserAddress(framesContainer) ||
            !proc.ReadPointer(framesContainer + kOffFramesVerified, verifiedFrame) ||
            !proc.ReadPointer(framesContainer + kOffFramesPredicted, predictedFrame)) {
            return false;
        }
        if (!ProcessMemory::IsValidUserAddress(verifiedFrame) ||
            !ProcessMemory::IsValidUserAddress(predictedFrame) ||
            verifiedFrame == predictedFrame) {
            return false;
        }

        uint8_t verFlag = 0;
        uint8_t predFlag = 1;
        int32_t frameNum = 0;
        uint32_t activePlayers = 0;
        if (!proc.Read<uint8_t>(verifiedFrame + kOffFrameVerified, verFlag) ||
            !proc.Read<uint8_t>(predictedFrame + kOffFrameVerified, predFlag) ||
            !proc.Read<int32_t>(verifiedFrame + kOffFrameNumber, frameNum) ||
            !proc.Read<uint32_t>(verifiedFrame + kOffFrameActivePlayers, activePlayers)) {
            return false;
        }
        outHasVerified = (verFlag == 1);
        outHasPredicted = (predFlag == 0);
        if (!outHasVerified || !outHasPredicted || frameNum <= 0 || activePlayers == 0) {
            return false;
        }

        // Initialize cached ECS headers ONCE per frame for the entire tick
        if (!InitFrameEcsHeader(proc, verifiedFrame, out.verEcs) ||
            !InitFrameEcsHeader(proc, predictedFrame, out.predEcs)) {
            return false;
        }

        out.game = game;
        out.session = session;
        uintptr_t boundGame = 0, playersApi = 0, localView = 0;
        uint32_t predictedPlayers = 0;
        if (!proc.Read(session + kOffSessionHandleId, out.handleId) ||
            !proc.ReadPointer(session + kOffSessionDeterministic, out.quantum) ||
            !ProcessMemory::IsValidUserAddress(out.quantum) ||
            !proc.ReadPointer(out.quantum + kOffQuantumGame, boundGame) || boundGame != game ||
            !ReadLocalPlayerRef(out.quantum, out.playerRef) ||
            !proc.ReadPointer(viewFrame + static_cast<size_t>(offViewFramePlayers), playersApi) ||
            !ProcessMemory::IsValidUserAddress(playersApi) ||
            !proc.ReadPointer(playersApi + kOffPlayersGame, boundGame) || boundGame != game ||
            !proc.ReadPointer(playersApi + kOffPlayersLocalPlayerState, localView) ||
            !proc.Read(predictedFrame + kOffFrameActivePlayers, predictedPlayers)) {
            return false;
        }
        const uint32_t localBit = 1u << (out.playerRef - 1);
        if ((activePlayers & predictedPlayers & localBit) == 0) return false;
        bool solePlayer = activePlayers == localBit && predictedPlayers == localBit;
        EntityRef predictedHero{};
        int32_t predictedCharacter = 0;
        if (!FindLocalHero(out.verEcs, out.playerRef, out.hero, out.characterRef, solePlayer) ||
            !FindLocalHero(out.predEcs, out.playerRef, predictedHero, predictedCharacter, solePlayer) ||
            out.hero != predictedHero || out.characterRef != predictedCharacter) {
            return false;
        }
        if (localView != 0) {
            int32_t viewPlayer = 0;
            EntityRef viewHero{};
            if (!ProcessMemory::IsValidUserAddress(localView) ||
                !proc.Read(localView + kOffPlayerViewPlayerRef, viewPlayer) || viewPlayer != out.playerRef ||
                !proc.Read(localView + kOffPlayerViewHeroEnt, viewHero) || viewHero != out.hero) {
                return false;
            }
        }
        out.playerCount = std::popcount(activePlayers & predictedPlayers);
        out.access = DetectAccess(out, solePlayer);

        // Gate 7: Resolve & cache HealthComponent on BOTH frames (reused by toggles & snapshot)
        out.verHealthLoc = GetHeroComponentLoc(proc, out.verEcs, compIds.health, 0x49);
        out.predHealthLoc = GetHeroComponentLoc(proc, out.predEcs, compIds.health, 0x49);
        if (!out.verHealthLoc.Valid() || !out.predHealthLoc.Valid()) {
            return false;
        }
        int64_t rawMaxHp = 0;
        if (!proc.Read<int64_t>(out.verHealthLoc.addr + kOffHealthMaxAmount, rawMaxHp) ||
            rawMaxHp <= kFpOne || rawMaxHp > (10000000LL * kFpOne)) {
            return false;
        }

        // Cross-process reads are not atomic. Reject a world that was
        // unbound or recycled while we scanned the two controller sets.
        uintptr_t current = 0;
        int32_t handle = 0;
        int32_t currentPlayer = 0;
        if (!ReadLocalPlayerRef(out.quantum, currentPlayer) || currentPlayer != out.playerRef ||
            !proc.ReadPointer(game + kOffGameCurrentFrames, current) || current != framesContainer ||
            !proc.ReadPointer(framesContainer + kOffFramesVerified, current) || current != verifiedFrame ||
            !proc.ReadPointer(framesContainer + kOffFramesPredicted, current) || current != predictedFrame ||
            !proc.ReadPointer(sessionHandler + kOffSessionHandlerBoundHandle, current) || current != session ||
            !proc.Read(session + kOffSessionHandleId, handle) || handle != out.handleId ||
            !proc.ReadPointer(session + kOffSessionGame, current) || current != game ||
            !proc.ReadPointer(session + kOffSessionDeterministic, current) || current != out.quantum ||
            !proc.Read(session + kOffSessionState, sessionState) || sessionState != kSessionStateRunning) {
            return false;
        }
        out.verifiedFrame = verifiedFrame;
        out.predictedFrame = predictedFrame;
        return true;
    }

    bool RefreshWritableWorld(ActiveWorldContext& world) {
        bool verified = false, predicted = false;
        if (writeInvalidated) return false;
        const bool valid = !stopRequested && CanEditHero(activeAccess) &&
               ResolveActiveWorld(world, verified, predicted) &&
               world.access == activeAccess && world == activeWorld;
        writeInvalidated = !valid;
        return valid;
    }

    bool StillWritable() {
        ActiveWorldContext current{};
        return RefreshWritableWorld(current);
    }

    // Build 36823: an empty shared realm can have only one player too.
    // Require both the local deterministic transport and a local session type.
    bool LocalUpgradeSession(const ActiveWorldContext& w) const {
        uintptr_t online = 0, quantum = 0, game = 0, network = 0, klass = 0, owner = 0;
        int32_t type = -1, mode = -1, sessionState = 0;
        uint8_t inserted = 0;
        uint32_t verified = 0, predicted = 0;
        if (w.access != WorldAccess::Local || !localNetworkClass ||
            !proc.Read(w.session + kOffSessionState, sessionState) || sessionState != kSessionStateRunning ||
            !proc.Read(w.session + kOffSessionInsertedPlayer, inserted) || inserted != 1 ||
            !proc.ReadPointer(w.session + kOffSessionGame, game) || game != w.game ||
            !proc.Read(w.session + kOffSessionDefinitionType, type) || // SessionDefinition.Type
            (type != 1 && type != 3 && type != 5 && type != 6) ||
            !proc.ReadPointer(w.session + kOffSessionOnlineHandler, online) || online ||
            !proc.ReadPointer(w.session + kOffSessionDeterministic, quantum) || !ProcessMemory::IsValidUserAddress(quantum) || quantum != w.quantum ||
            !proc.Read(quantum + kOffQuantumMode, mode) || mode != 1 ||
            !proc.ReadPointer(quantum + kOffQuantumGame, game) || game != w.game ||
            !proc.ReadPointer(quantum + kOffQuantumNetwork, network) || !ProcessMemory::IsValidUserAddress(network) ||
            !proc.ReadPointer(network, klass) || klass != localNetworkClass ||
            !proc.ReadPointer(network + kOffLocalNetworkSession, owner) || owner != quantum ||
            !proc.Read(w.verifiedFrame + kOffFrameActivePlayers, verified) ||
            !proc.Read(w.predictedFrame + kOffFrameActivePlayers, predicted) ||
            !verified || (verified & (verified - 1)) != 0 || verified != predicted) return false;

        // Leave an existing global VendorCheat alone, including its effect
        // on the Seneschal, who shares Danos' contribution command.
        for (const auto* ecs : {&w.verEcs, &w.predEcs}) {
            const auto loc = GetHeroComponentLoc(proc, *ecs, compIds.hero, 0xCAC);
            uint32_t flags = 0;
            if (!loc.Valid() || !proc.Read(loc.addr + 0xCA8, flags) || (flags & 1)) return false;
        }
        return true;
    }

    void UpdateUpgradeCosts(const ActiveWorldContext* world, LiveSnapshot& next) {
        using namespace upgrade_costs;
        auto& u = upgrades;
        const auto request = costRequest.exchange(CostRequest::None);
        const bool sameWorld = world && *world == u.world;
        const bool enable = request == CostRequest::Enable && sameWorld && u.available;
        const auto base = gameAssembly.base;
        const auto now = GetTickCount64();

        // Probe idle availability at most once a second. Never rely on the
        // cached result to authorize a write or keep it active after a swap.
        if (u.starting || u.active || request != CostRequest::None || !sameWorld || now - u.lastProbe >= 1000) {
            u.lastProbe = now;
            const bool supported = world && IsSupportedImage(proc, gameAssembly);
            u.available = supported && LocalUpgradeSession(*world) &&
                          Changes::Matches(proc, base, u.active ? State::Free : State::Original);
        }

        const auto cancelled = [&] {
            return stopRequested.load() || request == CostRequest::Disable ||
                   costRequest.load() == CostRequest::Disable;
        };
        const bool wasActive = u.active;
        if (u.active && (!u.available || !sameWorld || !upgradeGuard.Alive() || cancelled()))
            u.active = false;

        if (!u.active && u.changes.Pending()) {
            if (u.changes.Restore(proc, base, upgradeGuard.Record())) {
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
                if (u.changes.Enable(proc, base, upgradeGuard.Record()) &&
                    upgradeGuard.Alive() && !cancelled()) {
                    u.active = true;
                    PublishActionFeedback(true, Tr(L"F7 已开启，升级、附魔与达诺斯建造免费，请重新打开商人界面",
                                                   L"F7 on. Free upgrades, enchants and Danos projects. Reopen the vendor screen."));
                } else {
                    u.available = false;
                    const bool restored = u.changes.Restore(proc, base, upgradeGuard.Record());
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
    }

    uintptr_t ToggleAddress() const {
        return simRemoteBase + kSimBridgePageSz + offsetof(SimBridgeMailbox, toggles);
    }

    bool ReleaseToggleRequest() {
        if (publishedToggles == 0) {
            return true;
        }
        if (!simBridgeInstalled || !proc.Write<uint32_t>(ToggleAddress(), 0)) {
            return false;
        }
        publishedToggles = 0;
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
        if (!proc.Read(simRemoteBase + kSimBridgePageSz, mb) ||
            mb.magic != kSimBridgeMagic || mb.stubVersion != kSimBridgeVersion ||
            mb.inHookCount != 0 || mb.toggles.requested != 0) {
            return false;
        }
        if (mb.toggles.owned[0] || mb.toggles.owned[1]) {
            // A new world or respawn can retire a frame or an entity before
            // it gets another Update. Only forget a demonstrably stale entry.
            // A failed read is transient and leaves cleanup armed.
            for (size_t i = 0; i < 2; ++i) {
                if (!mb.toggles.owned[i]) {
                    continue;
                }
                const auto& ecs = i == 0 ? world.verEcs : world.predEcs;
                const auto frame = i == 0 ? world.verifiedFrame : world.predictedFrame;
                const auto oldHero = mb.toggles.binding.hero;
                bool retired = mb.toggles.binding.frames[i] != frame;
                if (!retired && oldHero != world.hero) {
                    EntityRef live{};
                    retired = !oldHero.IsActive() || oldHero.index >= ecs.capacity ||
                        (proc.Read(ecs.pInfo + size_t(oldHero.index) * kEntityInfoStride, live) &&
                         live.version != oldHero.version);
                }
                if (retired) {
                    proc.Write<uint8_t>(ToggleAddress() + offsetof(BridgeToggles, owned) + i, 0);
                }
            }
            return false;
        }

        ToggleBinding next{};
        next.window = ownerWindow;
        next.tid = GetWindowThreadProcessId(reinterpret_cast<HWND>(ownerWindow), &next.pid);
        if (!next.tid || next.pid != GetCurrentProcessId()) {
            return false;
        }
        // Never assume a local function pointer is valid in the game.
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
        next.fields[0] = {compIds.health, kOffHealthInfiniteEnabled, 1, kToggleHp};
        next.fields[1] = {compIds.stamina, kOffStaminaInfiniteEnabled, 1, kToggleStamina};
        next.fields[2] = {compIds.focus, kOffFocusInfiniteEnabled, 1, kToggleFocus};
        next.fields[3] = {compIds.health, kOffHealthPreventDeath, kPreventDeathDebugFlag, kTogglePreventDeath};
        next.fields[4] = {compIds.specialState, kOffSpecialStateFlags, kSpecialStateInvincible, kToggleInvincible};
        next.fields[5] = {compIds.aiTargetable, kOffAiTargetableReasons, kNonTargetableDebugBit, kToggleInvisible};
        if (!proc.Write(ToggleAddress() + offsetof(BridgeToggles, binding), next)) {
            return false;
        }
        toggleBinding = next;
        return true;
    }

    bool PublishToggles(const ActiveWorldContext& world, uint32_t wanted) {
        if (!wanted) {
            return ReleaseToggleRequest();
        }
        if (!simBridgeInstalled || !BindToggles(world)) {
            return false;
        }
        if (publishedToggles != wanted) {
            if (!proc.Write(ToggleAddress(), wanted)) {
                return false;
            }
            publishedToggles = wanted;
        }
        return true;
    }

    // Confirm local effects separately from the request. Both frames can be
    // replaced by rollback and an accepted mailbox can still be pending.
    template<size_t CapOffset, size_t MaxOffset>
    bool Refill(const ComponentLoc& loc) {
        static_assert(CapOffset < MaxOffset && CapOffset % 8 == 0 && MaxOffset % 8 == 0);
        static_assert(kOffHealthAmount == 0 && kOffStaminaAmount == 0 && kOffFocusAmount == 0);
        int64_t values[MaxOffset / sizeof(int64_t) + 1]{};
        if (!loc.Valid() || !proc.ReadBytes(loc.addr, values, sizeof(values))) return false;
        const auto amount = ComputeEffectiveMax(values[MaxOffset / 8], values[CapOffset / 8]);
        if (amount <= 0 || amount > 10000000LL * kFpOne) return false;
        if (values[0] == amount) return true;
        int64_t after = 0;
        return WriteComponentField(proc, loc, 0, amount) && proc.Read(loc.addr, after) && after == amount;
    }

    // UI order F1..F6 differs from the native flag layout (F4 needs two reasons).
    uint32_t RequestedControls() const noexcept {
        return uint32_t(lockHp.load()) | (uint32_t(lockStamina.load()) << 1) |
               (uint32_t(infiniteFocus.load()) << 2) | (uint32_t(invincible.load()) << 3) |
               (uint32_t(invisible.load()) << 4) | (uint32_t(infiniteDurability.load()) << 5);
    }

    void ApplyRealTimeToggles(const ActiveWorldContext& world) {
        uint32_t controls = 0;
        {
            SrwSharedLock guard(commandLock);
            controls = RequestedControls();
        }
        const uint32_t wanted = (controls & 7) |
            (controls & 8 ? kTogglePreventDeath | kToggleInvincible : 0) |
            (controls & 16 ? kToggleInvisible : 0);
        const bool published = PublishToggles(world, wanted);
        if (published) {
            toggleWarningShown = false;
        } else if (!toggleWarningShown) {
            toggleWarningShown = true;
            PublishActionFeedback(false, Tr(
                L"保护标志尚未生效，正在重试。生命、体力、专注独立回读",
                L"Waiting for protection flags. Resource refills are checked separately."));
        }

        uint32_t confirmed = controls;
        auto flag = [&](const ComponentLoc& loc, size_t offset, uint8_t mask) {
            uint8_t value = 0;
            return published && loc.Valid() && proc.Read(loc.addr + offset, value) && (value & mask) == mask;
        };
        for (const auto* ecs : {&world.verEcs, &world.predEcs}) {
            const auto& health = ecs == &world.verEcs ? world.verHealthLoc : world.predHealthLoc;
            if ((controls & 1) && !Refill<kOffHealthCap, kOffHealthMaxAmount>(health)) confirmed &= ~1u;
            if ((controls & 2) && !Refill<kOffStaminaCap, kOffStaminaMaxAmount>(
                    GetHeroComponentLoc(proc, *ecs, compIds.stamina, 0x3D))) confirmed &= ~2u;
            if ((controls & 4) && !Refill<kOffFocusCap, kOffFocusMaxAmount>(
                    GetHeroComponentLoc(proc, *ecs, compIds.focus, 0x29))) confirmed &= ~4u;
            if ((controls & 8) && (!flag(health, kOffHealthPreventDeath, kPreventDeathDebugFlag) ||
                !flag(GetHeroComponentLoc(proc, *ecs, compIds.specialState, 8), kOffSpecialStateFlags,
                      kSpecialStateInvincible))) confirmed &= ~8u;
            if ((controls & 16) && !flag(GetHeroComponentLoc(proc, *ecs, compIds.aiTargetable,
                kOffAiTargetableReasons + 2), kOffAiTargetableReasons, kNonTargetableDebugBit)) confirmed &= ~16u;
        }
        if ((controls & 32) && !ApplyInfiniteDurabilityToggle(world)) confirmed &= ~32u;
        confirmedControls = confirmed;
    }

    bool ApplyInfiniteDurabilityToggle(const ActiveWorldContext& world) {
        if (!compIds.InventoryValid()) return false;
        bool ready = true;
        bool anyChanged = false;
        std::vector<ItemRefHandle> changedRefs;

        for (size_t i = 0; i < 2; ++i) {
            const bool isVerified = (i == 0);
            const FrameEcsCache& ecs = isVerified ? world.verEcs : world.predEcs;
            const uintptr_t frame = isVerified ? world.verifiedFrame : world.predictedFrame;

            ResolvedInventory inv{};
            if (!ResolveHeroInventory(proc, ecs, compIds.inventory, inv) || inv.count <= 0) {
                ready = false;
                continue;
            }

            const size_t totalBytes = static_cast<size_t>(inv.count) * kInventoryItemStride;
            durabilityScanBuf.resize(totalBytes);
            if (!proc.ReadBytes(inv.itemsPtr, durabilityScanBuf.data(), totalBytes)) {
                ready = false;
                continue;
            }

            if (!StillWritable()) return false;
            changedRefs.clear();
            for (int32_t s = 0; s < inv.count; ++s) {
                const uint8_t* slot = durabilityScanBuf.data() + static_cast<size_t>(s) * kInventoryItemStride;
                if (slot[kOffItemPendingDestroy] != 0 || slot[kOffItemHasDurability] == 0) {
                    continue;
                }

                int32_t curDur = 0;
                int32_t maxDur = 0;
                std::memcpy(&curDur, slot + kOffItemDurability, sizeof(curDur));
                std::memcpy(&maxDur, slot + kOffItemMaxDurability, sizeof(maxDur));
                if (maxDur <= 0 || curDur >= maxDur) {
                    continue; // Never clamp down items with curDur > maxDur
                }

                ItemRefHandle ref{};
                std::memcpy(&ref, slot + kOffItemRef, sizeof(ref));
                if (!ref.Valid()) {
                    continue;
                }

                const uintptr_t itemAddr = inv.itemsPtr + static_cast<size_t>(s) * kInventoryItemStride;
                int32_t after = 0;
                if (!VerifyItemSlotUnchanged(proc, itemAddr, ref) ||
                    !proc.Write<int32_t>(itemAddr + kOffItemDurability, maxDur) ||
                    !proc.Read(itemAddr + kOffItemDurability, after) || after != maxDur) {
                    ready = false;
                    continue;
                }
                changedRefs.push_back(ref);
            }

            // Zero-write fast path: skip all pending-stats, dirty-version, and StatsComponent writes.
            if (changedRefs.empty()) {
                continue;
            }
            anyChanged = true;

            for (const ItemRefHandle& ref : changedRefs) {
                PushItemPendingStatsUpdate(proc, frame, ref);
            }
            BumpInventoryDirtyVersion(proc, inv, isVerified);

            std::array<ItemRefHandle, kEquipSlotCount> eqSlots{};
            if (ReadEquipmentSlots(proc, ecs, compIds.equipment, eqSlots)) {
                bool equippedChanged = false;
                for (const ItemRefHandle& ref : changedRefs) {
                    if (FindEquipSlotIndex(eqSlots, ref) >= 0) {
                        equippedChanged = true;
                        break;
                    }
                }
                if (equippedChanged) {
                    const ComponentLoc stats = GetHeroComponentLoc(proc, ecs, compIds.stats, 0x4DD);
                    if (stats.Valid()) {
                        const uint8_t req = 1;
                        WriteComponentField<uint8_t>(proc, stats, kOffStatsUpdateRequested, req);
                    }
                }
            }
        }

        if (anyChanged) forceBagRefresh.store(true);
        return ready;
    }

    void RestoreAllToggledFlags() {
        lockHp.store(false);
        lockStamina.store(false);
        infiniteFocus.store(false);
        invincible.store(false);
        invisible.store(false);
        infiniteDurability.store(false);
        ReleaseToggleRequest();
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
            BumpInventoryDirtyVersion(proc, predInv, false);
        }
        if (isEquipped) {
            const FrameEcsCache* ecsFrames[2] = {&world.verEcs, &world.predEcs};
            for (const FrameEcsCache* ecs : ecsFrames) {
                const ComponentLoc stats = GetHeroComponentLoc(proc, *ecs, compIds.stats, 0x4DD);
                if (stats.Valid()) {
                    const uint8_t req = 1;
                    WriteComponentField<uint8_t>(proc, stats, kOffStatsUpdateRequested, req);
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
                if (!RefreshWritableWorld(checkWorld)) {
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

        const int32_t total = static_cast<int32_t>(kScribeRecipeCount);
        if (postReadOk) {
            if (totalNewlyUnlocked > 0) {
                PublishActionFeedback(
                    true,
                    IsEnglish()
                        ? (L"Scribe recipes unlocked: +" + std::to_wstring(totalNewlyUnlocked) +
                           L" new (" + std::to_wstring(learnedAfter) + L" / " + std::to_wstring(total) + L" learned)")
                        : (L"抄写台配方已解锁：新解锁 " + std::to_wstring(totalNewlyUnlocked) +
                           L" 项（共掌握 " + std::to_wstring(learnedAfter) + L" / " + std::to_wstring(total) + L" 项）"));
            } else {
                PublishActionFeedback(
                    true,
                    IsEnglish()
                        ? (L"All Scribe recipes already learned (" + std::to_wstring(learnedAfter) + L" / " + std::to_wstring(total) + L")")
                        : (L"所有抄写台配方均已解锁（" + std::to_wstring(learnedAfter) + L" / " + std::to_wstring(total) + L" 项）"));
            }
        } else if (totalNewlyUnlocked > 0) {
            PublishActionFeedback(
                true,
                IsEnglish()
                    ? (L"Scribe recipes unlocked: +" + std::to_wstring(totalNewlyUnlocked) +
                       L" new (" + std::to_wstring(totalProcessed) + L" / " + std::to_wstring(total) + L" processed; progress unverified)")
                    : (L"抄写台配方已解锁：新解锁 " + std::to_wstring(totalNewlyUnlocked) +
                       L" 项（已处理 " + std::to_wstring(totalProcessed) + L" / " + std::to_wstring(total) + L" 项，进度待校验）"));
        } else {
            PublishActionFeedback(
                true,
                IsEnglish()
                    ? (L"Scribe recipe unlock dispatched (" + std::to_wstring(totalProcessed) + L" / " + std::to_wstring(total) + L" processed; progress unverified)")
                    : (L"抄写台配方解锁请求已发送（已处理 " + std::to_wstring(totalProcessed) + L" / " + std::to_wstring(total) + L" 项，进度待校验）"));
        }
    }

    void ExecuteGoldChange(const ActiveWorldContext& world, bool isSet, int32_t value) {
        const ComponentLoc hiVer = GetHeroComponentLoc(proc, world.verEcs, compIds.heroInventory, 0x18);
        if (!hiVer.Valid()) {
            PublishActionFeedback(false, Tr(L"修改金钱失败：未找到 HeroInventoryComponent", L"Money edit failed: HeroInventoryComponent not found"));
            return;
        }
        int32_t curGold = 0;
        if (!proc.Read<int32_t>(hiVer.addr + kOffHeroInvGold, curGold)) {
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
            const FrameEcsCache* ecsFrames[2] = {&current.verEcs, &current.predEcs};
            int writtenFrames = 0;
            for (const FrameEcsCache* ecs : ecsFrames) {
                const ComponentLoc hi = GetHeroComponentLoc(proc, *ecs, compIds.heroInventory, 0x18);
                if (hi.Valid() && WriteComponentField<int32_t>(proc, hi, kOffHeroInvGold, target)) {
                    ++writtenFrames;
                }
            }
            if (writtenFrames == 0) {
                PublishActionFeedback(false, Tr(L"修改金钱失败：写入内存失败", L"Money edit failed: memory write failed"));
                return;
            }
        }

        forceBagRefresh.store(true);
        const std::wstring coinStr = FormatCoinString(target, IsEnglish());
        PublishActionFeedback(
            true,
            IsEnglish()
                ? (L"Money set to " + coinStr + (usedNative ? L"" : L" (direct)"))
                : (L"已将金钱设为 " + coinStr + (usedNative ? L"" : L"（直写）")));
    }

    void ExecuteGiveItem(const ActiveWorldContext& world, const GiveItemRequest& req) {
        if (req.itemGuid == 0) {
            PublishActionFeedback(false, Tr(L"添加物品失败：无效物品 GUID", L"Give item failed: invalid item GUID"));
            return;
        }
        // Intercept heroGoldData (Copper / 铜币): InventoryAPI::CreateInto spawns unusable
        // dummy Copper slots instead of adding currency. Route cleanly to AddGold via kSimOpGold.
        if (req.itemGuid == kHeroGoldDataGuid) {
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

        if (world.access == WorldAccess::Coop && (hasDropBag || resp.transferMoved != count)) {
            PublishActionFeedback(false, Tr(L"本人背包未完整接收，请核对数量和空位。已停止追加",
                L"Personal transfer incomplete. Check inventory space and count. No retry."));
            return;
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
        const uintptr_t verItemAddr = FindInventoryItemAddrByRef(proc, verInv, req.itemRef, &verSlot);
        if (verItemAddr == 0 || verSlot.size() < kInventoryItemStride) {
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
        const bool targetIsGear = targetCaps.isEnchantable;
        const bool targetIsTool = (targetCat == ItemCat::Tool);
        const uint8_t newLevel = (req.level >= kMinItemLevel && req.level <= kMaxItemLevel)
                                     ? req.level
                                     : ((targetIsGear || targetIsTool) ? defaultLevel
                                                     : static_cast<uint8_t>(std::clamp<int32_t>(
                                                           targetInfo ? targetInfo->dropLevel : 1, 1, kMaxItemLevel)));
        uint8_t newRarity = 0;
        if (targetInfo && targetInfo->isUnique) {
            // Unique items must always keep Rarity == 3 (Unique).
            newRarity = 3;
        } else if (req.rarity <= 3) {
            if (targetIsGear) {
                const int32_t maxR = std::max<int32_t>(0, targetCaps.maxSafeForcedRarity);
                newRarity = static_cast<uint8_t>(std::clamp<int32_t>(req.rarity, 0, maxR));
            } else {
                newRarity = 0;
            }
        } else if (targetIsGear) {
            const int32_t maxR = std::max<int32_t>(0, targetCaps.maxSafeForcedRarity);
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
            predInv.Valid() ? FindInventoryItemAddrByRef(proc, predInv, req.itemRef) : 0;
        const uintptr_t targets[2] = {verItemAddr, predItemAddr};
        const uint8_t prevHasStats = verSlot[kOffItemHasStats];
        const uint8_t prevHasDur = verSlot[kOffItemHasDurability];
        const uint8_t prevHasEnch = verSlot[kOffItemHasEnchantment];
        const uint8_t prevHasWep = verSlot[kOffItemHasWeapon];
        const uint8_t prevRarity = verSlot[kOffItemRarity];
        const int32_t prevNonPurpleCount = CountNonPurpleAffixesInRawSlot(verSlot, itemTables);

        int writtenFrames = 0;
        for (uintptr_t itemAddr : targets) {
            if (!StillWritable()) return;
            if (!VerifyItemSlotUnchanged(proc, itemAddr, req.itemRef)) {
                continue;
            }
            bool ok = true;
            ok &= proc.Write<int64_t>(itemAddr + kOffItemDataGuid, req.targetGuid);
            ok &= proc.Write<uint8_t>(itemAddr + kOffItemCreationLevel, newLevel);
            ok &= proc.Write<uint8_t>(itemAddr + kOffItemLevel, newLevel);
            ok &= proc.Write<uint8_t>(itemAddr + kOffItemRarity, newRarity);
            const uint32_t isNew = 1;
            ok &= proc.Write<uint32_t>(itemAddr + kOffItemIsNew, isNew);
            ok &= proc.Write<uint16_t>(itemAddr + kOffItemCount, newCount);

            if (IsWeaponOrShieldCategory(targetCat)) {
                const uint8_t one = 1;
                const uint8_t zero = 0;
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemHasStats, one);
                // P0-3: Zero ItemStatsComponent when upgrading from non-stats slot
                if (prevHasStats == 0) {
                    uint8_t statsZeros[kItemStatsCompSize]{};
                    ok &= proc.WriteBytes(itemAddr + kOffItemStatsComp, statsZeros, sizeof(statsZeros));
                }
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemHasDurability, one);
                if (prevHasDur == 0) {
                    const int32_t dur = 100;
                    ok &= proc.Write<int32_t>(itemAddr + kOffItemDurability, dur);
                    ok &= proc.Write<int32_t>(itemAddr + kOffItemMaxDurability, dur);
                }
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemHasEnchantment, one);
                if (prevHasEnch == 0 || req.resetAffixes) {
                    uint8_t zeros[kItemEnchantmentCompSize]{};
                    ok &= proc.WriteBytes(itemAddr + kOffItemEnchantmentComp, zeros, sizeof(zeros));
                    if (targetCaps.usesPotential) {
                        const uint8_t baseGemSlot = 1;
                        ok &= proc.Write<uint8_t>(itemAddr + kOffItemPotentialGemSlots, baseGemSlot);
                    }
                } else if (targetCaps.usesPotential) {
                    uint8_t potSlots = verSlot[kOffItemPotentialGemSlots];
                    uint8_t links = verSlot[kOffItemPotentialFusionLinks];
                    uint8_t gemCnt = std::min<uint8_t>(verSlot[kOffItemGemCount], static_cast<uint8_t>(kMaxItemGems));
                    if (newRarity == 0) {
                        if (prevRarity != 0) {
                            uint8_t affZeros[kMaxItemAffixes * sizeof(RawEnchantment)]{};
                            ok &= proc.WriteBytes(itemAddr + kOffItemEnchantments, affZeros, sizeof(affZeros));
                            ok &= proc.Write<uint8_t>(itemAddr + kOffItemEnchantCount, zero);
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
                    ok &= proc.Write<uint8_t>(itemAddr + kOffItemPotentialGemSlots, potSlots);
                    ok &= proc.Write<uint8_t>(itemAddr + kOffItemPotentialFusionLinks, links);
                    if (gemCnt > potSlots) {
                        for (uint8_t g = potSlots; g < gemCnt; ++g) {
                            RawGemEnchantment emptyGem{};
                            ok &= proc.Write<RawGemEnchantment>(
                                itemAddr + kOffItemGemEnchantments + static_cast<size_t>(g) * sizeof(RawGemEnchantment),
                                emptyGem);
                        }
                        ok &= proc.Write<uint8_t>(itemAddr + kOffItemGemCount, potSlots);
                    }
                } else {
                    // Clear stale PotentialData when transforming Potential gear into Unique or non-Potential offhand.
                    const int32_t zeroPts = 0;
                    ok &= proc.Write<int32_t>(itemAddr + kOffItemPotentialStoredPoints, zeroPts);
                    ok &= proc.Write<uint8_t>(itemAddr + kOffItemPotentialFusionLinks, zero);
                    ok &= proc.Write<uint8_t>(itemAddr + kOffItemPotentialGemSlots, zero);
                }
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemHasWeapon, one);
                if (prevHasWep == 0) {
                    uint8_t wepBuf[kItemWeaponCompSize]{};
                    for (int r = 0; r < 4; ++r) {
                        wepBuf[static_cast<size_t>(r) * sizeof(RawRuneSlot) + 2] = 0x02;
                    }
                    ok &= proc.WriteBytes(itemAddr + kOffItemWeaponComp, wepBuf, sizeof(wepBuf));
                }
                ok &= proc.Write<int32_t>(itemAddr + kOffItemWeaponArmamentIdx, armIdx);
            } else if (IsArmorCategory(targetCat) || targetCat == ItemCat::Ring) {
                const uint8_t one = 1;
                const uint8_t zero = 0;
                const uint8_t wantDur = IsArmorCategory(targetCat) ? one : zero;
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemHasStats, one);
                // P0-3: Zero ItemStatsComponent when upgrading from non-stats slot
                if (prevHasStats == 0) {
                    uint8_t statsZeros[kItemStatsCompSize]{};
                    ok &= proc.WriteBytes(itemAddr + kOffItemStatsComp, statsZeros, sizeof(statsZeros));
                }
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemHasDurability, wantDur);
                if (wantDur != 0 && prevHasDur == 0) {
                    const int32_t dur = 100;
                    ok &= proc.Write<int32_t>(itemAddr + kOffItemDurability, dur);
                    ok &= proc.Write<int32_t>(itemAddr + kOffItemMaxDurability, dur);
                }
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemHasEnchantment, one);
                if (prevHasEnch == 0 || req.resetAffixes) {
                    uint8_t zeros[kItemEnchantmentCompSize]{};
                    ok &= proc.WriteBytes(itemAddr + kOffItemEnchantmentComp, zeros, sizeof(zeros));
                    if (targetCaps.usesPotential) {
                        const uint8_t baseGemSlot = 1;
                        ok &= proc.Write<uint8_t>(itemAddr + kOffItemPotentialGemSlots, baseGemSlot);
                    }
                } else if (targetCat == ItemCat::Ring) {
                    // Clear stale socketed gems, extra gem slots, and PotentialData when transforming to Ring.
                    uint8_t gemZeros[kItemGemEnchantmentsSize]{};
                    const int32_t zeroPts = 0;
                    ok &= proc.WriteBytes(itemAddr + kOffItemGemEnchantments, gemZeros, sizeof(gemZeros));
                    ok &= proc.Write<uint8_t>(itemAddr + kOffItemGemCount, zero);
                    ok &= proc.Write<uint8_t>(itemAddr + kOffItemExtraGemSlots, zero);
                    ok &= proc.Write<int32_t>(itemAddr + kOffItemPotentialStoredPoints, zeroPts);
                    ok &= proc.Write<uint8_t>(itemAddr + kOffItemPotentialFusionLinks, zero);
                    ok &= proc.Write<uint8_t>(itemAddr + kOffItemPotentialGemSlots, zero);
                } else if (targetCaps.usesPotential) {
                    uint8_t potSlots = verSlot[kOffItemPotentialGemSlots];
                    uint8_t links = verSlot[kOffItemPotentialFusionLinks];
                    uint8_t gemCnt = std::min<uint8_t>(verSlot[kOffItemGemCount], static_cast<uint8_t>(kMaxItemGems));
                    if (newRarity == 0) {
                        if (prevRarity != 0) {
                            uint8_t affZeros[kMaxItemAffixes * sizeof(RawEnchantment)]{};
                            ok &= proc.WriteBytes(itemAddr + kOffItemEnchantments, affZeros, sizeof(affZeros));
                            ok &= proc.Write<uint8_t>(itemAddr + kOffItemEnchantCount, zero);
                        }
                        potSlots = std::clamp<uint8_t>(potSlots, 1u, static_cast<uint8_t>(kMaxPotentialGemSlots));
                        links = std::min<uint8_t>(links, static_cast<uint8_t>(potSlots / 2u));
                    } else {
                        links = 0;
                        const uint8_t maxAllowed = static_cast<uint8_t>(
                            std::max<int32_t>(0, std::min<int32_t>(3, kMaxNonPurplePotentialAffixes - prevNonPurpleCount)));
                        potSlots = std::min<uint8_t>(potSlots, maxAllowed);
                    }
                    ok &= proc.Write<uint8_t>(itemAddr + kOffItemPotentialGemSlots, potSlots);
                    ok &= proc.Write<uint8_t>(itemAddr + kOffItemPotentialFusionLinks, links);
                    if (gemCnt > potSlots) {
                        for (uint8_t g = potSlots; g < gemCnt; ++g) {
                            RawGemEnchantment emptyGem{};
                            ok &= proc.Write<RawGemEnchantment>(
                                itemAddr + kOffItemGemEnchantments + static_cast<size_t>(g) * sizeof(RawGemEnchantment),
                                emptyGem);
                        }
                        ok &= proc.Write<uint8_t>(itemAddr + kOffItemGemCount, potSlots);
                    }
                } else {
                    // Clear stale PotentialData when transforming Potential armor into Unique armor.
                    const int32_t zeroPts = 0;
                    ok &= proc.Write<int32_t>(itemAddr + kOffItemPotentialStoredPoints, zeroPts);
                    ok &= proc.Write<uint8_t>(itemAddr + kOffItemPotentialFusionLinks, zero);
                    ok &= proc.Write<uint8_t>(itemAddr + kOffItemPotentialGemSlots, zero);
                }
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemHasWeapon, zero);
            } else if (targetIsTool) {
                // ItemTypeExtensions::IsEquipmentPiece (Build 36823 @ 0x180A0E27C) returns true for ToolType != 0,
                // so CreateDescription initializes HasStats=1 and HasDurability=1 on Tools.
                const uint8_t one = 1;
                const uint8_t zero = 0;
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemHasStats, one);
                if (prevHasStats == 0) {
                    uint8_t statsZeros[kItemStatsCompSize]{};
                    ok &= proc.WriteBytes(itemAddr + kOffItemStatsComp, statsZeros, sizeof(statsZeros));
                }
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemHasDurability, one);
                if (prevHasDur == 0) {
                    const int32_t dur = 100;
                    ok &= proc.Write<int32_t>(itemAddr + kOffItemDurability, dur);
                    ok &= proc.Write<int32_t>(itemAddr + kOffItemMaxDurability, dur);
                }
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemHasEnchantment, zero);
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemHasWeapon, zero);
            } else {
                const uint8_t zero = 0;
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemHasStats, zero);
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemHasDurability, zero);
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemHasEnchantment, zero);
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemHasWeapon, zero);
            }

            if (ok) {
                ++writtenFrames;
            }
        }

        if (writtenFrames > 0) {
            FinalizeItemMutation(world, verInv, predInv, req.itemRef, isEquipped);
            const std::wstring targetName =
                targetInfo ? std::wstring(IsEnglish() ? targetInfo->nameEn : targetInfo->nameZh)
                           : std::to_wstring(req.targetGuid);
            PublishActionFeedback(
                true,
                IsEnglish()
                    ? (L"Transformed slot into \"" + targetName + L"\" (reopen bag to refresh icon)")
                    : (L"已将槽位替换为「" + targetName + L"」（若背包已打开请重开以刷新图标）"));
        } else {
            PublishActionFeedback(false, Tr(L"写入目标物品数据失败", L"Failed to write target item data"));
        }
    }

    void ExecuteEditBagItemStats(const ActiveWorldContext& world, const EditItemStatsRequest& req) {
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
        const uintptr_t verItemAddr = FindInventoryItemAddrByRef(proc, verInv, req.itemRef, &verSlot);
        if (verItemAddr == 0 || verSlot.size() < kInventoryItemStride || verSlot[kOffItemPendingDestroy] != 0) {
            PublishActionFeedback(false, Tr(L"修改物品属性失败：槽位已失效", L"Item edit failed: slot expired"));
            return;
        }

        int64_t curGuid = 0;
        std::memcpy(&curGuid, verSlot.data() + kOffItemDataGuid, sizeof(curGuid));
        const CatalogItem* curInfo = FindCatalogItemByGuid(curGuid);
        const bool hasStats = (verSlot[kOffItemHasStats] != 0);
        const bool hasEnch = (verSlot[kOffItemHasEnchantment] != 0);
        const bool hasDur = (verSlot[kOffItemHasDurability] != 0);
        const uint8_t curRarity = verSlot[kOffItemRarity];
        const ItemCat curCat = curInfo ? curInfo->cat : ItemCat::Other;
        ItemCapabilities caps = QueryItemCapabilities(curGuid, curCat);
        if (!curInfo) {
            // Future-patch unknown GUID: infer safe capabilities from live ECS component presence.
            const bool isLiveUnique = (curRarity == 3u);
            caps.isEnchantable = hasEnch;
            caps.hasStatsAndDurability = hasStats || hasDur || hasEnch;
            caps.canHaveSockets = hasEnch;
            caps.usesPotential = hasEnch && !isLiveUnique;
            caps.canAddFusionLinks = caps.usesPotential;
            caps.maxSafeForcedRarity = (hasEnch && !isLiveUnique) ? 2 : -1;
        }
        const bool isUnique = curInfo ? curInfo->isUnique : (curRarity == 3u);
        const bool isNonStackable =
            !caps.isStackable ||
            hasStats ||
            hasEnch ||
            (verSlot[kOffItemHasWeapon] != 0);

        const uint16_t clampedCnt = std::clamp<uint16_t>(req.count, 1, 9999);
        const bool countOnlyReq =
            req.setCount && !req.setLevel && !req.setRarity && !req.repairDurability &&
            !req.setExtraGemSlots && !req.setPotentialGemSlots && !req.setFusionLinks && !req.setStoredPotential;
        if (req.setCount && isNonStackable && clampedCnt != 1 && countOnlyReq) {
            PublishActionFeedback(false, Tr(L"该物品不可堆叠，数量固定为 1", L"This item is non-stackable (quantity fixed at 1)"));
            return;
        }
        const bool repairOnlyReq =
            req.repairDurability && !req.setLevel && !req.setRarity && !req.setCount &&
            !req.setExtraGemSlots && !req.setPotentialGemSlots && !req.setFusionLinks && !req.setStoredPotential;
        if (repairOnlyReq && !hasDur) {
            PublishActionFeedback(false, Tr(L"该物品无耐久度属性", L"This item has no durability"));
            return;
        }
        const bool extraGemsOnlyReq =
            req.setExtraGemSlots && !req.setLevel && !req.setRarity && !req.setCount &&
            !req.repairDurability && !req.setPotentialGemSlots && !req.setFusionLinks && !req.setStoredPotential;
        const bool potOnlyReq =
            (req.setPotentialGemSlots || req.setFusionLinks || req.setStoredPotential) &&
            !req.setLevel && !req.setRarity && !req.setCount && !req.repairDurability && !req.setExtraGemSlots;
        if (extraGemsOnlyReq && (!hasEnch || !caps.canHaveSockets || caps.usesPotential)) {
            PublishActionFeedback(
                false,
                caps.usesPotential
                    ? Tr(L"该装备使用潜能宝石孔，请使用潜能孔位控制", L"This item uses Potential gem sockets")
                    : Tr(L"该物品类型不支持额外宝石孔编辑", L"This item type does not support extra gem sockets"));
            return;
        }
        if (potOnlyReq && (!hasEnch || !caps.usesPotential)) {
            PublishActionFeedback(false, Tr(L"该物品不使用潜能系统（仅非独特且支持镶嵌的装备可用）", L"This item does not use the Potential system"));
            return;
        }

        const bool applyLevel = req.setLevel && (caps.hasStatsAndDurability || hasStats || hasEnch);
        const bool applyRarity = req.setRarity && caps.isEnchantable && !isUnique && caps.maxSafeForcedRarity >= 1;
        const bool applyCount = req.setCount && (!isNonStackable || clampedCnt == 1);
        const bool applyRepair = req.repairDurability && hasDur;
        const bool applyExtraGems = req.setExtraGemSlots && hasEnch && caps.canHaveSockets && !caps.usesPotential;
        const bool applyPotSlots = req.setPotentialGemSlots && hasEnch && caps.usesPotential;
        const bool applyLinks = req.setFusionLinks && hasEnch && caps.usesPotential;
        const bool applyStored = req.setStoredPotential && hasEnch && caps.usesPotential;

        if (req.setRarity && isUnique && !applyLevel && !applyCount && !applyRepair && !applyExtraGems) {
            PublishActionFeedback(false, Tr(L"独特装备稀有度固定为金色 (Unique)，不可更改", L"Unique item rarity is fixed at Gold"));
            return;
        }
        if (req.setRarity && caps.isEnchantable && !isUnique && caps.maxSafeForcedRarity <= 0 &&
            !applyLevel && !applyCount && !applyRepair && !applyExtraGems &&
            !applyPotSlots && !applyLinks && !applyStored) {
            PublishActionFeedback(false, Tr(L"该物品品质受安全规则锁定，不可修改稀有度", L"Rarity is locked by safety rules for this item type"));
            return;
        }
        if (!applyLevel && !applyRarity && !applyCount && !applyRepair &&
            !applyExtraGems && !applyPotSlots && !applyLinks && !applyStored) {
            PublishActionFeedback(false, Tr(L"没有可应用于该物品的修改项", L"No requested edits apply to this item type"));
            return;
        }

        const uint8_t clampedLvl = static_cast<uint8_t>(std::clamp<int32_t>(req.level, kMinItemLevel, kMaxItemLevel));
        const int32_t maxSafeRar = std::max<int32_t>(0, caps.maxSafeForcedRarity);
        uint8_t effRarity = curRarity;
        bool didClamp = false;
        if (applyRarity) {
            const int32_t reqRar = static_cast<int32_t>(req.rarity);
            const int32_t clampedRar = std::clamp<int32_t>(reqRar, 0, maxSafeRar);
            if (clampedRar != reqRar) {
                didClamp = true;
            }
            effRarity = static_cast<uint8_t>(clampedRar);
        }
        if (req.setCount && isNonStackable && clampedCnt != 1) {
            didClamp = true;
        }
        if (req.setRarity && isUnique) {
            didClamp = true;
        }

        const uint8_t clampedExtraGems = static_cast<uint8_t>(std::clamp<int32_t>(req.extraGemSlots, 0, kMaxExtraGemSlots));
        const uint8_t curPotSlots = verSlot[kOffItemPotentialGemSlots];
        const uint8_t curLinks = verSlot[kOffItemPotentialFusionLinks];
        const uint8_t curGemCount = std::min<uint8_t>(verSlot[kOffItemGemCount], static_cast<uint8_t>(kMaxItemGems));
        if (caps.usesPotential && hasEnch) {
            EnsureItemTablesResolved(world);
        }
        const int32_t nonPurpleCount = CountNonPurpleAffixesInRawSlot(verSlot, itemTables);

        uint8_t newPotSlots = curPotSlots;
        uint8_t newLinks = curLinks;
        uint8_t newGemCount = curGemCount;
        bool writePotSlots = false;
        bool writeLinks = false;
        bool clearAffixesForWhite = false;
        bool writeStored = applyStored;
        const int32_t clampedStored = std::clamp<int32_t>(req.storedPotential, 0, kMaxStoredPotential);

        if (caps.usesPotential && hasEnch) {
            const bool rarityChanged = (applyRarity && effRarity != curRarity);
            const bool revertingToWhite = (rarityChanged && effRarity == 0 && curRarity != 0);
            const bool promotingToEnchanted = (rarityChanged && effRarity != 0 && curRarity == 0);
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
                                    ? Tr(L"融合链仅支持白色（普通）装备", L"Fusion links require Common (White) rarity")
                                    : Tr(L"副手装备不支持融合链", L"Offhand items cannot hold fusion links"));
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

        int32_t maxDur = 100;
        std::memcpy(&maxDur, verSlot.data() + kOffItemMaxDurability, sizeof(maxDur));
        if (maxDur <= 0) {
            maxDur = 100;
        }

        std::array<ItemRefHandle, kEquipSlotCount> eqSlots{};
        ReadEquipmentSlots(proc, world.verEcs, compIds.equipment, eqSlots);
        const bool isEquipped = (FindEquipSlotIndex(eqSlots, req.itemRef) >= 0);

        const uintptr_t predItemAddr =
            predInv.Valid() ? FindInventoryItemAddrByRef(proc, predInv, req.itemRef) : 0;
        const uintptr_t targets[2] = {verItemAddr, predItemAddr};

        int writtenFrames = 0;
        for (uintptr_t itemAddr : targets) {
            if (!StillWritable()) return;
            if (!VerifyItemSlotUnchanged(proc, itemAddr, req.itemRef)) {
                continue;
            }
            bool ok = true;
            if (applyLevel) {
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemLevel, clampedLvl);
            }
            if (applyRarity) {
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemRarity, effRarity);
            }
            if (applyCount) {
                ok &= proc.Write<uint16_t>(itemAddr + kOffItemCount, clampedCnt);
            }
            if (applyRepair) {
                ok &= proc.Write<int32_t>(itemAddr + kOffItemDurability, maxDur);
            }
            if (clearAffixesForWhite) {
                const uint8_t zero = 0;
                uint8_t affZeros[kMaxItemAffixes * sizeof(RawEnchantment)]{};
                ok &= proc.WriteBytes(itemAddr + kOffItemEnchantments, affZeros, sizeof(affZeros));
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemEnchantCount, zero);
            }
            if (applyExtraGems) {
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemExtraGemSlots, clampedExtraGems);
            }
            if (writePotSlots) {
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemPotentialGemSlots, newPotSlots);
            }
            if (newGemCount < curGemCount) {
                for (uint8_t g = newGemCount; g < curGemCount; ++g) {
                    RawGemEnchantment emptyGem{};
                    ok &= proc.Write<RawGemEnchantment>(
                        itemAddr + kOffItemGemEnchantments + static_cast<size_t>(g) * sizeof(RawGemEnchantment),
                        emptyGem);
                }
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemGemCount, newGemCount);
            }
            if (writeLinks) {
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemPotentialFusionLinks, newLinks);
            }
            if (writeStored) {
                ok &= proc.Write<int32_t>(itemAddr + kOffItemPotentialStoredPoints, clampedStored);
            }
            if (ok) {
                ++writtenFrames;
            }
        }

        if (writtenFrames > 0) {
            FinalizeItemMutation(world, verInv, predInv, req.itemRef, isEquipped);
            std::wstring parts;
            auto addPart = [&](const std::wstring& s) {
                if (!parts.empty()) {
                    parts += IsEnglish() ? L", " : L"、";
                }
                parts += s;
            };
            if (applyLevel) addPart(IsEnglish() ? (L"Lv." + std::to_wstring(clampedLvl)) : (L"等级 " + std::to_wstring(clampedLvl)));
            if (applyRarity) addPart(IsEnglish() ? (L"Rarity " + std::to_wstring(effRarity)) : (L"稀有度 " + std::to_wstring(effRarity)));
            if (applyCount) addPart(IsEnglish() ? (L"Qty " + std::to_wstring(clampedCnt)) : (L"数量 " + std::to_wstring(clampedCnt)));
            if (applyRepair) addPart(Tr(L"耐久已修满", L"Repaired"));
            if (applyExtraGems) addPart(IsEnglish() ? (L"Extra +" + std::to_wstring(clampedExtraGems) + L"S") : (L"额外孔 +" + std::to_wstring(clampedExtraGems)));
            if (writePotSlots) addPart(IsEnglish() ? (L"Sockets " + std::to_wstring(newPotSlots)) : (L"宝石孔 " + std::to_wstring(newPotSlots)));
            if (writeLinks) addPart(IsEnglish() ? (L"Links " + std::to_wstring(newLinks)) : (L"融合链 " + std::to_wstring(newLinks)));
            if (writeStored) addPart(IsEnglish() ? (L"Stored " + std::to_wstring(clampedStored)) : (L"潜能 " + std::to_wstring(clampedStored)));
            if (clearAffixesForWhite) addPart(Tr(L"已清空词条", L"affixes cleared"));
            if (didClamp) addPart(Tr(L"部分值已按游戏规则夹紧", L"clamped to safe rule limits"));
            PublishActionFeedback(
                true,
                IsEnglish() ? (L"Updated: " + parts) : (L"已更新：" + parts));
        } else {
            PublishActionFeedback(false, Tr(L"写入物品属性失败", L"Failed to write item stats"));
        }
    }

    void ExecuteSetBagItemAffixes(const ActiveWorldContext& world, const EditItemAffixesRequest& req) {
        if (!compIds.InventoryValid() || !req.itemRef.Valid()) {
            PublishActionFeedback(false, Tr(L"修改词条失败：无效槽位", L"Affix edit failed: invalid slot"));
            return;
        }
        EnsureItemTablesResolved(world);
        if (!itemTables.ready) {
            PublishActionFeedback(false, Tr(L"修改词条失败：运行时附魔索引表尚未就绪", L"Affix edit failed: runtime enchantment table not ready"));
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
        const uintptr_t verItemAddr = FindInventoryItemAddrByRef(proc, verInv, req.itemRef, &verSlot);
        if (verItemAddr == 0 || verSlot.size() < kInventoryItemStride || verSlot[kOffItemPendingDestroy] != 0) {
            PublishActionFeedback(false, Tr(L"修改词条失败：槽位已失效", L"Affix edit failed: slot expired"));
            return;
        }

        int64_t curGuid = 0;
        std::memcpy(&curGuid, verSlot.data() + kOffItemDataGuid, sizeof(curGuid));
        const CatalogItem* curInfo = FindCatalogItemByGuid(curGuid);
        const bool canEnchant = (verSlot[kOffItemHasEnchantment] != 0) ||
                                (curInfo && IsEnchantableCategory(curInfo->cat));
        if (!canEnchant) {
            PublishActionFeedback(false, Tr(L"该物品类型不支持附魔词条", L"This item type does not support affixes"));
            return;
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
            auto it = itemTables.enchGuidToId.find(spec.guid);
            if (it == itemTables.enchGuidToId.end() || it->second == 0) {
                PublishActionFeedback(false, Tr(L"所选词条未在游戏运行时附魔表中找到，已中止写入", L"Selected affix not found in runtime table; write aborted"));
                return;
            }
            if (const CatalogAffix* af = FindCatalogAffixByGuid(spec.guid)) {
                if (af->enchType == 1u || af->enchType == 2u) {
                    hasPurpleAffix = true;
                }
            }
            if (CountsTowardPotentialAffixCap(spec.guid)) {
                ++nonPurpleCount;
            }
            rawAffixes[newCount].exaltStacks =
                static_cast<int16_t>(std::clamp<int32_t>(spec.exaltStacks, 0, kMaxAffixExalt));
            rawAffixes[newCount].level =
                static_cast<int16_t>(std::clamp<int32_t>(spec.level, kMinAffixTier, kMaxAffixTier));
            rawAffixes[newCount].smallRefId = it->second;
            ++newCount;
        }

        const ItemCapabilities caps = QueryItemCapabilities(curGuid, curInfo ? curInfo->cat : ItemCat::Other);
        const bool isUnique = curInfo ? curInfo->isUnique : (verSlot[kOffItemRarity] == 3u);
        if (caps.usesPotential && caps.maxSafeForcedRarity == 0 && newCount > 0) {
            PublishActionFeedback(
                false,
                Tr(L"烟斗在 Build 27503322 无附魔词条池，禁止写入词条（仅支持宝石槽与潜能）",
                   L"Pipes have no enchantment pool in Build 27503322 (sockets/Potential only)"));
            return;
        }
        if (!isUnique && caps.maxSafeForcedRarity < 0 && newCount > 0 && verSlot[kOffItemHasEnchantment] == 0) {
            PublishActionFeedback(
                false,
                Tr(L"该非潜能副手物品不支持附魔词条", L"This non-Potential offhand item cannot hold affixes"));
            return;
        }
        if (caps.usesPotential && nonPurpleCount > kMaxNonPurplePotentialAffixes) {
            PublishActionFeedback(
                false,
                Tr(L"潜能装备非紫常规词条最多 4 条（增益+负面紫词条不占名额，最多共 6 条）",
                   L"Potential gear allows at most 4 regular affixes (+2 purple = 6 max)"));
            return;
        }

        RawEnchantment rawFacet{};
        if (req.setFacet && req.facet.guid != 0) {
            auto it = itemTables.enchGuidToId.find(req.facet.guid);
            if (it == itemTables.enchGuidToId.end() || it->second == 0) {
                PublishActionFeedback(false, Tr(L"所选刻面未在运行时附魔表中找到", L"Selected facet not found in runtime table"));
                return;
            }
            rawFacet.exaltStacks =
                static_cast<int16_t>(std::clamp<int32_t>(req.facet.exaltStacks, 0, kMaxAffixExalt));
            rawFacet.level =
                static_cast<int16_t>(std::clamp<int32_t>(req.facet.level, kMinAffixTier, kMaxAffixTier));
            rawFacet.smallRefId = it->second;
        }

        std::array<ItemRefHandle, kEquipSlotCount> eqSlots{};
        ReadEquipmentSlots(proc, world.verEcs, compIds.equipment, eqSlots);
        const bool isEquipped = (FindEquipSlotIndex(eqSlots, req.itemRef) >= 0);

        const uint8_t prevHasEnch = verSlot[kOffItemHasEnchantment];
        const uint8_t curRarity = verSlot[kOffItemRarity];
        uint8_t targetRarity = curRarity;
        if (req.autoUpgradeRarity && newCount > 0 && !isUnique && caps.maxSafeForcedRarity >= 1) {
            if (curRarity == 0u) {
                targetRarity = (hasPurpleAffix && caps.maxSafeForcedRarity >= 2) ? 2u : 1u;
            } else if (curRarity == 1u && hasPurpleAffix && caps.maxSafeForcedRarity >= 2) {
                targetRarity = 2u;
            }
        }
        const bool shouldWriteRarity = (targetRarity != curRarity);
        const uint8_t curPotSlots = (prevHasEnch != 0) ? verSlot[kOffItemPotentialGemSlots] : 0u;
        const uint8_t curLinks = (prevHasEnch != 0) ? verSlot[kOffItemPotentialFusionLinks] : 0u;
        const uint8_t curGemCount = (prevHasEnch != 0)
            ? std::min<uint8_t>(verSlot[kOffItemGemCount], static_cast<uint8_t>(kMaxItemGems))
            : 0u;

        bool enforcePotClamp = false;
        bool clearedLinks = false;
        bool clampedGems = false;
        uint8_t newPotSlots = curPotSlots;
        uint8_t newGemCount = curGemCount;
        if (caps.usesPotential && (targetRarity != 0u || newCount > 0)) {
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

        const uintptr_t predItemAddr =
            predInv.Valid() ? FindInventoryItemAddrByRef(proc, predInv, req.itemRef) : 0;
        const uintptr_t targets[2] = {verItemAddr, predItemAddr};

        int writtenFrames = 0;
        for (uintptr_t itemAddr : targets) {
            if (!StillWritable()) return;
            if (!VerifyItemSlotUnchanged(proc, itemAddr, req.itemRef)) {
                continue;
            }
            bool ok = true;
            if (prevHasEnch == 0) {
                const uint8_t one = 1;
                uint8_t zeros[kItemEnchantmentCompSize]{};
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemHasEnchantment, one);
                ok &= proc.WriteBytes(itemAddr + kOffItemEnchantmentComp, zeros, sizeof(zeros));
            }
            ok &= proc.WriteBytes(itemAddr + kOffItemEnchantments, rawAffixes.data(), sizeof(rawAffixes));
            ok &= proc.Write<uint8_t>(itemAddr + kOffItemEnchantCount, newCount);
            if (req.setFacet) {
                ok &= proc.Write<RawEnchantment>(itemAddr + kOffItemFacet, rawFacet);
            }
            if (shouldWriteRarity) {
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemRarity, targetRarity);
            }
            if (enforcePotClamp) {
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemPotentialGemSlots, newPotSlots);
            }
            if (clearedLinks) {
                const uint8_t zero = 0;
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemPotentialFusionLinks, zero);
            }
            if (clampedGems) {
                for (uint8_t g = newGemCount; g < curGemCount; ++g) {
                    RawGemEnchantment emptyGem{};
                    ok &= proc.Write<RawGemEnchantment>(
                        itemAddr + kOffItemGemEnchantments + static_cast<size_t>(g) * sizeof(RawGemEnchantment),
                        emptyGem);
                }
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemGemCount, newGemCount);
            }
            if (ok) {
                ++writtenFrames;
            }
        }

        if (writtenFrames > 0) {
            FinalizeItemMutation(world, verInv, predInv, req.itemRef, isEquipped);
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
            PublishActionFeedback(
                true,
                IsEnglish()
                    ? (L"Updated affixes (" + std::to_wstring(newCount) + L" total" + note + L")")
                    : (L"已更新装备词条（共 " + std::to_wstring(newCount) + L" 条" + note + L"）"));
        } else {
            PublishActionFeedback(false, Tr(L"写入装备词条失败", L"Failed to write item affixes"));
        }
    }

    bool ExecutePendingCommands(ActiveWorldContext& world) {
        std::deque<TrainerCommand> pending;
        {
            SrwExclusiveLock guard(commandLock);
            pending.swap(commandQueue);
        }
        if (pending.empty()) return true;
        for (const TrainerCommand& cmd : pending) {
            if (!RefreshWritableWorld(world)) return false;
            if (cmd.type == TrainerCommand::Type::TriggerShortcut && world.access != WorldAccess::Local) return false;
            const FrameEcsCache* ecsFrames[2] = {&world.verEcs, &world.predEcs};
            switch (cmd.type) {
                case TrainerCommand::Type::SetLevel: {
                    const int32_t targetLevel = std::clamp(cmd.level, kMinLevel, kMaxLevel);
                    int writtenFrames = 0;
                    for (const FrameEcsCache* ecs : ecsFrames) {
                        const ComponentLoc lvl = GetHeroComponentLoc(proc, *ecs, compIds.level, 0x18);
                        const ComponentLoc stats = GetHeroComponentLoc(proc, *ecs, compIds.stats, 0x4DD);
                        if (!lvl.Valid()) {
                            continue;
                        }
                        const int64_t zeroXp = 0;
                        const bool okLvl =
                            WriteComponentField<int32_t>(proc, lvl, kOffLevelValue, targetLevel) &&
                            WriteComponentField<int64_t>(proc, lvl, kOffLevelExperience, zeroXp);
                        if (stats.Valid()) {
                            const uint8_t req = 1;
                            WriteComponentField<uint8_t>(proc, stats, kOffStatsUpdateRequested, req);
                        }
                        if (okLvl) {
                            ++writtenFrames;
                        }
                    }
                    if (writtenFrames > 0) {
                        PublishActionFeedback(
                            true,
                            IsEnglish()
                                ? (L"Set Hero level to Lv." + std::to_wstring(targetLevel) + L" (base stats updated)")
                                : (L"已将角色等级设为 Lv." + std::to_wstring(targetLevel) + L"（基础属性立即刷新）"));
                    } else {
                        PublishActionFeedback(false, Tr(L"修改等级失败：未找到 LevelComponent", L"Set level failed: LevelComponent not found"));
                    }
                    break;
                }

                case TrainerCommand::Type::SetCerimCoreCurrency: {
                    if (compIds.attribute <= 0 || !EnsureAttributeFieldResolved()) {
                        PublishActionFeedback(
                            false,
                            Tr(L"修改塞利姆核心失败：未解析到 AttributeComponent.CerimCoreCurrency",
                               L"Set Cerim Cores failed: AttributeComponent.CerimCoreCurrency not resolved"));
                        break;
                    }
                    const int32_t target = std::clamp(cmd.value, 0, kMaxCerimCoreCurrency);
                    int writtenFrames = 0;
                    for (const FrameEcsCache* ecs : ecsFrames) {
                        const ComponentLoc attr = GetHeroComponentLoc(proc, *ecs, compIds.attribute, minAttrCompStride);
                        if (attr.Valid() &&
                            WriteComponentField<int32_t>(
                                proc, attr, static_cast<size_t>(offAttrCerimCoreCurrency), target)) {
                            ++writtenFrames;
                        }
                    }
                    if (writtenFrames > 0) {
                        PublishActionFeedback(
                            true,
                            IsEnglish()
                                ? (L"Set Cerim Cores to " + std::to_wstring(target) + L" (reopen Core UI to refresh)")
                                : (L"已将塞利姆核心设为 " + std::to_wstring(target) + L"（重开核心界面刷新显示）"));
                    } else {
                        PublishActionFeedback(
                            false,
                            Tr(L"修改塞利姆核心失败：未找到 AttributeComponent",
                               L"Set Cerim Cores failed: AttributeComponent not found"));
                    }
                    break;
                }

                case TrainerCommand::Type::AddCerimCoreCurrency: {
                    if (compIds.attribute <= 0 || !EnsureAttributeFieldResolved()) {
                        PublishActionFeedback(
                            false,
                            Tr(L"修改塞利姆核心失败：未解析到 AttributeComponent.CerimCoreCurrency",
                               L"Adjust Cerim Cores failed: AttributeComponent.CerimCoreCurrency not resolved"));
                        break;
                    }
                    const ComponentLoc verAttr =
                        GetHeroComponentLoc(proc, world.verEcs, compIds.attribute, minAttrCompStride);
                    if (!verAttr.Valid()) {
                        PublishActionFeedback(
                            false,
                            Tr(L"修改塞利姆核心失败：未找到 AttributeComponent",
                               L"Adjust Cerim Cores failed: AttributeComponent not found"));
                        break;
                    }
                    int32_t curVal = 0;
                    if (!proc.Read<int32_t>(verAttr.addr + static_cast<size_t>(offAttrCerimCoreCurrency), curVal)) {
                        PublishActionFeedback(
                            false,
                            Tr(L"读取塞利姆核心数量失败",
                               L"Failed to read current Cerim Core count"));
                        break;
                    }
                    const int64_t nextVal = static_cast<int64_t>(curVal) + static_cast<int64_t>(cmd.value);
                    const int32_t target = static_cast<int32_t>(
                        std::clamp<int64_t>(nextVal, 0, kMaxCerimCoreCurrency));
                    int writtenFrames = 0;
                    for (const FrameEcsCache* ecs : ecsFrames) {
                        const ComponentLoc attr = GetHeroComponentLoc(proc, *ecs, compIds.attribute, minAttrCompStride);
                        if (attr.Valid() &&
                            WriteComponentField<int32_t>(
                                proc, attr, static_cast<size_t>(offAttrCerimCoreCurrency), target)) {
                            ++writtenFrames;
                        }
                    }
                    if (writtenFrames > 0) {
                        const std::wstring deltaStr =
                            (cmd.value >= 0 ? L"+" : L"") + std::to_wstring(cmd.value);
                        PublishActionFeedback(
                            true,
                            IsEnglish()
                                ? (L"Cerim Cores " + deltaStr + L" -> " + std::to_wstring(target) + L" (reopen Core UI to refresh)")
                                : (L"塞利姆核心 " + deltaStr + L" → " + std::to_wstring(target) + L"（重开核心界面刷新显示）"));
                    } else {
                        PublishActionFeedback(
                            false,
                            Tr(L"写入塞利姆核心数量失败",
                               L"Failed to write Cerim Core count"));
                    }
                    break;
                }

                case TrainerCommand::Type::SetClassInsight: {
                    if (cmd.classId <= 0 || cmd.classId > kMaxClassId) {
                        PublishActionFeedback(false, Tr(L"无效的职业 ID", L"Invalid class ID"));
                        break;
                    }
                    const int32_t newCur = std::clamp(cmd.value, 0, kMaxInsightPoints);
                    const ComponentLoc verCls =
                        GetHeroComponentLoc(proc, world.verEcs, compIds.classComp, kClassComponentSize);
                    if (!verCls.Valid()) {
                        PublishActionFeedback(false, Tr(L"修改洞察失败：未找到 ClassComponent", L"Set insights failed: ClassComponent not found"));
                        break;
                    }
                    const size_t slotOff = static_cast<size_t>(cmd.classId) * kClassSlotStride;
                    uint16_t oldTotal = 0;
                    if (!proc.Read<uint16_t>(verCls.addr + slotOff + kOffClassTotalPoints, oldTotal)) {
                        PublishActionFeedback(false, Tr(L"读取职业洞察数据失败", L"Failed to read class insight data"));
                        break;
                    }
                    const uint16_t curU16 = static_cast<uint16_t>(newCur);
                    const uint16_t totU16 = static_cast<uint16_t>(
                        std::clamp<int32_t>(std::max<int32_t>(oldTotal, newCur), 0, kMaxInsightPoints));

                    int writtenFrames = 0;
                    for (const FrameEcsCache* ecs : ecsFrames) {
                        const ComponentLoc cls =
                            GetHeroComponentLoc(proc, *ecs, compIds.classComp, kClassComponentSize);
                        if (!cls.Valid()) {
                            continue;
                        }
                        bool ok = true;
                        // P2-3: Per-frame read-modify-write of PackedData to preserve lower 63 bits
                        if (cmd.flag) {
                            uint64_t framePacked = 0;
                            if (proc.Read<uint64_t>(cls.addr + slotOff + kOffClassPackedData, framePacked) &&
                                (framePacked & kClassDiscoveredBit) == 0) {
                                ok &= WriteComponentField<uint64_t>(
                                    proc, cls, slotOff + kOffClassPackedData, framePacked | kClassDiscoveredBit);
                            }
                        }
                        ok &= WriteComponentField<uint16_t>(proc, cls, slotOff + kOffClassCurrentPoints, curU16);
                        ok &= WriteComponentField<uint16_t>(proc, cls, slotOff + kOffClassTotalPoints, totU16);
                        const uint8_t refresh = 1;
                        WriteComponentField<uint8_t>(proc, cls, kOffClassRefresh, refresh);
                        if (ok) {
                            ++writtenFrames;
                        }
                    }
                    if (writtenFrames > 0) {
                        PublishActionFeedback(
                            true,
                            IsEnglish()
                                ? (L"Set class Insights to " + std::to_wstring(curU16) + L" / Total " + std::to_wstring(totU16))
                                : (L"已设置职业洞察为 " + std::to_wstring(curU16) + L" / 累计 " + std::to_wstring(totU16)));
                    } else {
                        PublishActionFeedback(false, Tr(L"写入职业洞察失败", L"Failed to write class insights"));
                    }
                    break;
                }

                case TrainerCommand::Type::AddClassInsight: {
                    if (cmd.classId <= 0 || cmd.classId > kMaxClassId) {
                        PublishActionFeedback(false, Tr(L"无效的职业 ID", L"Invalid class ID"));
                        break;
                    }
                    const ComponentLoc verCls =
                        GetHeroComponentLoc(proc, world.verEcs, compIds.classComp, kClassComponentSize);
                    if (!verCls.Valid()) {
                        PublishActionFeedback(false, Tr(L"增减洞察失败：未找到 ClassComponent", L"Modify insights failed: ClassComponent not found"));
                        break;
                    }
                    const size_t slotOff = static_cast<size_t>(cmd.classId) * kClassSlotStride;
                    uint16_t oldCur = 0;
                    uint16_t oldTot = 0;
                    if (!proc.Read<uint16_t>(verCls.addr + slotOff + kOffClassCurrentPoints, oldCur) ||
                        !proc.Read<uint16_t>(verCls.addr + slotOff + kOffClassTotalPoints, oldTot)) {
                        PublishActionFeedback(false, Tr(L"读取职业洞察数据失败", L"Failed to read class insight data"));
                        break;
                    }
                    const int32_t newCur = std::clamp<int32_t>(
                        static_cast<int32_t>(oldCur) + cmd.value, 0, kMaxInsightPoints);
                    const int32_t newTot = std::clamp<int32_t>(
                        static_cast<int32_t>(oldTot) + std::max<int32_t>(0, cmd.value),
                        newCur,
                        kMaxInsightPoints);

                    int writtenFrames = 0;
                    for (const FrameEcsCache* ecs : ecsFrames) {
                        const ComponentLoc cls =
                            GetHeroComponentLoc(proc, *ecs, compIds.classComp, kClassComponentSize);
                        if (!cls.Valid()) {
                            continue;
                        }
                        bool ok = true;
                        // P2-3: Per-frame read-modify-write of PackedData
                        if (cmd.value > 0) {
                            uint64_t framePacked = 0;
                            if (proc.Read<uint64_t>(cls.addr + slotOff + kOffClassPackedData, framePacked) &&
                                (framePacked & kClassDiscoveredBit) == 0) {
                                ok &= WriteComponentField<uint64_t>(
                                    proc, cls, slotOff + kOffClassPackedData, framePacked | kClassDiscoveredBit);
                            }
                        }
                        ok &= WriteComponentField<uint16_t>(
                            proc, cls, slotOff + kOffClassCurrentPoints, static_cast<uint16_t>(newCur));
                        ok &= WriteComponentField<uint16_t>(
                            proc, cls, slotOff + kOffClassTotalPoints, static_cast<uint16_t>(newTot));
                        const uint8_t refresh = 1;
                        WriteComponentField<uint8_t>(proc, cls, kOffClassRefresh, refresh);
                        if (ok) {
                            ++writtenFrames;
                        }
                    }
                    if (writtenFrames > 0) {
                        PublishActionFeedback(
                            true,
                            IsEnglish()
                                ? (L"Class Insights updated to " + std::to_wstring(newCur) + L" / Total " + std::to_wstring(newTot))
                                : (L"职业洞察已更新为 " + std::to_wstring(newCur) + L" / 累计 " + std::to_wstring(newTot)));
                    } else {
                        PublishActionFeedback(false, Tr(L"写入职业洞察失败", L"Failed to write class insights"));
                    }
                    break;
                }

                case TrainerCommand::Type::AddClassesInsight: {
                    const ComponentLoc verCls =
                        GetHeroComponentLoc(proc, world.verEcs, compIds.classComp, kClassComponentSize);
                    const ComponentLoc predCls =
                        GetHeroComponentLoc(proc, world.predEcs, compIds.classComp, kClassComponentSize);
                    if (!verCls.Valid()) {
                        PublishActionFeedback(false, Tr(L"批量修改洞察失败：未找到 ClassComponent", L"Batch insights failed: ClassComponent not found"));
                        break;
                    }
                    int updatedCount = 0;
                    const ComponentLoc targets[2] = {verCls, predCls};
                    for (int32_t cid : cmd.classIds) {
                        if (cid <= 0 || cid > kMaxClassId) {
                            continue;
                        }
                        const size_t slotOff = static_cast<size_t>(cid) * kClassSlotStride;
                        uint16_t oldCur = 0;
                        uint16_t oldTot = 0;
                        if (!proc.Read<uint16_t>(verCls.addr + slotOff + kOffClassCurrentPoints, oldCur) ||
                            !proc.Read<uint16_t>(verCls.addr + slotOff + kOffClassTotalPoints, oldTot)) {
                            continue;
                        }
                        const int32_t newCur = std::clamp<int32_t>(
                            static_cast<int32_t>(oldCur) + cmd.value, 0, kMaxInsightPoints);
                        const int32_t newTot = std::clamp<int32_t>(
                            static_cast<int32_t>(oldTot) + std::max<int32_t>(0, cmd.value),
                            newCur,
                            kMaxInsightPoints);

                        bool anyWritten = false;
                        for (const ComponentLoc& cls : targets) {
                            if (!cls.Valid()) {
                                continue;
                            }
                            if (cmd.value > 0) {
                                uint64_t framePacked = 0;
                                if (proc.Read<uint64_t>(cls.addr + slotOff + kOffClassPackedData, framePacked) &&
                                    (framePacked & kClassDiscoveredBit) == 0) {
                                    WriteComponentField<uint64_t>(
                                        proc, cls, slotOff + kOffClassPackedData, framePacked | kClassDiscoveredBit);
                                }
                            }
                            WriteComponentField<uint16_t>(
                                proc, cls, slotOff + kOffClassCurrentPoints, static_cast<uint16_t>(newCur));
                            WriteComponentField<uint16_t>(
                                proc, cls, slotOff + kOffClassTotalPoints, static_cast<uint16_t>(newTot));
                            anyWritten = true;
                        }
                        if (anyWritten) {
                            ++updatedCount;
                        }
                    }
                    const uint8_t refresh = 1;
                    WriteComponentField<uint8_t>(proc, verCls, kOffClassRefresh, refresh);
                    if (predCls.Valid()) {
                        WriteComponentField<uint8_t>(proc, predCls, kOffClassRefresh, refresh);
                    }
                    if (updatedCount > 0) {
                        PublishActionFeedback(
                            true,
                            IsEnglish()
                                ? (L"Added +" + std::to_wstring(cmd.value) + L" Insights to " + std::to_wstring(updatedCount) + L" classes")
                                : (L"已为 " + std::to_wstring(updatedCount) + L" 个职业增加 " + std::to_wstring(cmd.value) + L" 洞察"));
                    } else {
                        PublishActionFeedback(false, Tr(L"批量增加职业洞察失败", L"Failed to add insights to classes"));
                    }
                    break;
                }

                case TrainerCommand::Type::UnlockClasses: {
                    const ComponentLoc verCls =
                        GetHeroComponentLoc(proc, world.verEcs, compIds.classComp, kClassComponentSize);
                    const ComponentLoc predCls =
                        GetHeroComponentLoc(proc, world.predEcs, compIds.classComp, kClassComponentSize);
                    if (!verCls.Valid()) {
                        PublishActionFeedback(false, Tr(L"解锁职业失败：未找到 ClassComponent", L"Unlock classes failed: ClassComponent not found"));
                        break;
                    }
                    int unlockedCount = 0;
                    const ComponentLoc targets[2] = {verCls, predCls};
                    for (int32_t cid : cmd.classIds) {
                        if (cid <= 0 || cid > kMaxClassId) {
                            continue;
                        }
                        const size_t slotOff = static_cast<size_t>(cid) * kClassSlotStride;
                        bool anyOk = false;
                        for (const ComponentLoc& cls : targets) {
                            if (!cls.Valid()) {
                                continue;
                            }
                            uint64_t framePacked = 0;
                            if (!proc.Read<uint64_t>(cls.addr + slotOff + kOffClassPackedData, framePacked)) {
                                continue;
                            }
                            if ((framePacked & kClassDiscoveredBit) == 0) {
                                WriteComponentField<uint64_t>(
                                    proc, cls, slotOff + kOffClassPackedData, framePacked | kClassDiscoveredBit);
                            }
                            anyOk = true;
                        }
                        if (anyOk) {
                            ++unlockedCount;
                        }
                    }
                    const uint8_t refresh = 1;
                    WriteComponentField<uint8_t>(proc, verCls, kOffClassRefresh, refresh);
                    if (predCls.Valid()) {
                        WriteComponentField<uint8_t>(proc, predCls, kOffClassRefresh, refresh);
                    }
                    if (unlockedCount > 0) {
                        PublishActionFeedback(
                            true,
                            IsEnglish()
                                ? (L"Unlocked Discovered status for " + std::to_wstring(unlockedCount) + L" classes")
                                : (L"已解锁 " + std::to_wstring(unlockedCount) + L" 个职业的发现状态"));
                    } else {
                        PublishActionFeedback(false, Tr(L"解锁全部职业失败", L"Failed to unlock all classes"));
                    }
                    break;
                }

                case TrainerCommand::Type::TransformBagItem:
                    ExecuteTransformBagItem(world, cmd.transformReq);
                    break;

                case TrainerCommand::Type::EditBagItemStats:
                    ExecuteEditBagItemStats(world, cmd.statsReq);
                    break;

                case TrainerCommand::Type::SetBagItemAffixes:
                    ExecuteSetBagItemAffixes(world, cmd.affixesReq);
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
                    int writtenFrames = 0;
                    for (const FrameEcsCache* ecs : ecsFrames) {
                        const ComponentLoc hi = GetHeroComponentLoc(proc, *ecs, compIds.heroInventory, 0x18);
                        if (hi.Valid() && WriteComponentField<int32_t>(proc, hi, kOffHeroInvCrucible, clamped)) {
                            ++writtenFrames;
                        }
                    }
                    if (writtenFrames > 0) {
                        forceBagRefresh.store(true);
                        PublishActionFeedback(
                            true,
                            IsEnglish()
                                ? (L"Set Crucible Gloamseed to " + std::to_wstring(clamped))
                                : (L"已将试炼货币设为 " + std::to_wstring(clamped)));
                    } else {
                        PublishActionFeedback(false, Tr(L"修改试炼货币失败：未找到 HeroInventoryComponent", L"Set Crucible currency failed: HeroInventoryComponent not found"));
                    }
                    break;
                }

                case TrainerCommand::Type::TriggerShortcut:
                    ExecuteTriggerShortcut(world, cmd);
                    break;

                case TrainerCommand::Type::UnlockAllScribeRecipes:
                    ExecuteUnlockAllScribeRecipes(world);
                    break;
            }
        }
        // A bridge operation can span many frames.
        return RefreshWritableWorld(world);
    }

    ShortcutStaticKind ClassifyStaticObject(uintptr_t staticObj) {
        if (!ProcessMemory::IsValidUserAddress(staticObj)) {
            return ShortcutStaticKind::Other;
        }
        uintptr_t klass = 0;
        if (!proc.ReadPointer(staticObj, klass) || !ProcessMemory::IsValidUserAddress(klass)) {
            return ShortcutStaticKind::Other;
        }
        if (auto it = staticClassKindCache.find(klass); it != staticClassKindCache.end()) {
            return it->second;
        }
        uintptr_t namePtr = 0;
        std::string clsName;
        ShortcutStaticKind kind = ShortcutStaticKind::Other;
        if (proc.ReadPointer(klass + 0x10, namePtr) && proc.ReadCString(namePtr, clsName, 96)) {
            if (clsName == "LadderStaticInstanceData") {
                kind = ShortcutStaticKind::Ladder;
            } else if (clsName == "DoorStaticInstanceData") {
                kind = ShortcutStaticKind::Door;
            } else if (clsName == "LeverStaticInstanceData") {
                kind = ShortcutStaticKind::Lever;
            } else if (clsName == "PushCogStaticInstanceData") {
                kind = ShortcutStaticKind::PushCog;
            }
        }
        staticClassKindCache[klass] = kind;
        return kind;
    }

    bool FindLiveLinkedEntity(
        const FrameEcsCache& ecs,
        int32_t targetInstanceGuid,
        EntityRef hintEnt,
        EntityRef& outEnt,
        int32_t& outDataIndex) const {
        outEnt = {};
        outDataIndex = 0;
        if (!ecs.valid || compIds.linkedEntity <= 0 || compIds.linkedEntity >= ecs.ssLen) {
            return false;
        }

        // Fast path: validate hint EntityRef directly
        if (hintEnt.IsActive()) {
            const ComponentLoc loc = GetEntityComponentLoc(proc, ecs, hintEnt, compIds.linkedEntity, 0x0C);
            if (loc.Valid()) {
                uint8_t buf[0x10]{};
                if (proc.ReadBytes(loc.addr, buf, 0x0C)) {
                    int64_t linkId = 0;
                    int32_t dataIdx = 0;
                    std::memcpy(&linkId, buf + kOffLinkedCompId, sizeof(linkId));
                    std::memcpy(&dataIdx, buf + kOffLinkedCompDataIndex, sizeof(dataIdx));
                    if (static_cast<int32_t>(linkId) == targetInstanceGuid) {
                        outEnt = hintEnt;
                        outDataIndex = dataIdx;
                        return true;
                    }
                }
            }
        }

        // Fallback: bulk scan LinkedEntityComponent SparseSet for matching InstanceGuid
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

        std::vector<uintptr_t> blockPtrs(static_cast<size_t>(ss.denseBlockArrayCount));
        if (!proc.ReadBytes(
                static_cast<uintptr_t>(ss.denseBlockArray),
                blockPtrs.data(),
                blockPtrs.size() * sizeof(uintptr_t))) {
            return false;
        }

        std::vector<EntityRef> blockEnts;
        std::vector<uint8_t> blockComps;
        int32_t remaining = ss.count;
        for (int32_t b = 0; b < ss.denseBlockArrayCount && remaining > 0; ++b) {
            const uintptr_t blk = blockPtrs[static_cast<size_t>(b)];
            const int32_t slots = std::min<int32_t>(ss.denseBlockCapacity, remaining);
            remaining -= slots;
            if (!ProcessMemory::IsValidUserAddress(blk)) {
                continue;
            }
            blockEnts.resize(static_cast<size_t>(slots));
            blockComps.resize(static_cast<size_t>(slots) * static_cast<size_t>(ss.componentStride));
            if (!proc.ReadBytes(blk, blockEnts.data(), blockEnts.size() * sizeof(EntityRef)) ||
                !proc.ReadBytes(blk + static_cast<size_t>(ss.denseBlockOffset), blockComps.data(), blockComps.size())) {
                continue;
            }
            for (int32_t s = 0; s < slots; ++s) {
                if (!blockEnts[static_cast<size_t>(s)].IsActive()) {
                    continue;
                }
                const uint8_t* comp = blockComps.data() + static_cast<size_t>(s) * static_cast<size_t>(ss.componentStride);
                int64_t linkId = 0;
                std::memcpy(&linkId, comp + kOffLinkedCompId, sizeof(linkId));
                if (static_cast<int32_t>(linkId) == targetInstanceGuid) {
                    int32_t dataIdx = 0;
                    std::memcpy(&dataIdx, comp + kOffLinkedCompDataIndex, sizeof(dataIdx));
                    outEnt = blockEnts[static_cast<size_t>(s)];
                    outDataIndex = dataIdx;
                    return true;
                }
            }
        }
        return false;
    }

    bool RefreshShortcuts(const ActiveWorldContext& world, bool heroPosValid, float hx, float hy, float hz) {
        if (!heroPosValid || !compIds.ShortcutsValid()) {
            return false;
        }

        uintptr_t storage = 0;
        if (!proc.ReadPointer(world.verifiedFrame + kOffFrameInstanceDataStorage, storage) ||
            !ProcessMemory::IsValidUserAddress(storage)) {
            return false;
        }
        uintptr_t linkHolder = 0;
        if (!proc.ReadPointer(storage + kOffStorageLinkedEntityData, linkHolder)) {
            return false;
        }
        std::vector<uintptr_t> linkObjs;
        if (!ReadManagedPointerList(proc, linkHolder, linkObjs, 65536)) {
            return false;
        }

        std::vector<uintptr_t> edObjs;
        uintptr_t edHolder = 0;
        if (proc.ReadPointer(storage + kOffStorageEntityData, edHolder)) {
            ReadManagedPointerList(proc, edHolder, edObjs, 32768);
        }

        SparseSetReader txReader;
        SparseSetReader d128Reader;
        SparseSetReader entReader;
        if (!txReader.Load(proc, world.verEcs, compIds.transformComp, 0x0C) ||
            !d128Reader.Load(proc, world.verEcs, compIds.entityInstData128, 0x70)) {
            return false;
        }
        if (compIds.entityComp > 0) {
            entReader.Load(proc, world.verEcs, compIds.entityComp, 0x1C);
        }

        SparseSetRaw ssLink{};
        if (!proc.Read<SparseSetRaw>(
                world.verEcs.pSparseSets + static_cast<size_t>(compIds.linkedEntity) * kSparseSetStride,
                ssLink)) {
            return false;
        }
        if (ssLink.componentId != compIds.linkedEntity || ssLink.componentStride < 0x0C || ssLink.componentStride > 4096 ||
            ssLink.denseBlockCapacity <= 0 || ssLink.denseBlockCapacity > 4096 || ssLink.denseBlockOffset < 0 ||
            ssLink.count <= 0 || ssLink.count > 262144 || ssLink.denseBlockArrayCount <= 0 || ssLink.denseBlockArrayCount > 8192 ||
            !ProcessMemory::IsValidUserAddress(static_cast<uintptr_t>(ssLink.denseBlockArray))) {
            return false;
        }

        std::vector<uintptr_t> linkBlockPtrs(static_cast<size_t>(ssLink.denseBlockArrayCount));
        if (!proc.ReadBytes(
                static_cast<uintptr_t>(ssLink.denseBlockArray),
                linkBlockPtrs.data(),
                linkBlockPtrs.size() * sizeof(uintptr_t))) {
            return false;
        }

        auto listPtr = std::make_shared<std::vector<ShortcutSnapshot>>();
        listPtr->reserve(96);

        std::vector<EntityRef> blockEnts;
        std::vector<uint8_t> blockComps;
        int32_t remaining = ssLink.count;
        for (int32_t b = 0; b < ssLink.denseBlockArrayCount && remaining > 0; ++b) {
            const uintptr_t blk = linkBlockPtrs[static_cast<size_t>(b)];
            const int32_t slots = std::min<int32_t>(ssLink.denseBlockCapacity, remaining);
            remaining -= slots;
            if (!ProcessMemory::IsValidUserAddress(blk)) {
                continue;
            }
            blockEnts.resize(static_cast<size_t>(slots));
            blockComps.resize(static_cast<size_t>(slots) * static_cast<size_t>(ssLink.componentStride));
            if (!proc.ReadBytes(blk, blockEnts.data(), blockEnts.size() * sizeof(EntityRef)) ||
                !proc.ReadBytes(blk + static_cast<size_t>(ssLink.denseBlockOffset), blockComps.data(), blockComps.size())) {
                continue;
            }

            for (int32_t s = 0; s < slots; ++s) {
                const EntityRef ent = blockEnts[static_cast<size_t>(s)];
                if (!ent.IsActive()) {
                    continue;
                }
                const uint8_t* lComp =
                    blockComps.data() + static_cast<size_t>(s) * static_cast<size_t>(ssLink.componentStride);
                int64_t linkId64 = 0;
                int32_t dataIdx = 0;
                std::memcpy(&linkId64, lComp + kOffLinkedCompId, sizeof(linkId64));
                std::memcpy(&dataIdx, lComp + kOffLinkedCompDataIndex, sizeof(dataIdx));
                if (dataIdx <= 0 || static_cast<size_t>(dataIdx) > linkObjs.size()) {
                    continue;
                }
                const uintptr_t staticObj = linkObjs[static_cast<size_t>(dataIdx - 1)];
                const ShortcutStaticKind sKind = ClassifyStaticObject(staticObj);
                if (sKind == ShortcutStaticKind::Other) {
                    continue;
                }

                const uintptr_t d128Addr = d128Reader.ResolveCompAddr(proc, ent);
                if (d128Addr == 0) {
                    continue;
                }
                uint8_t instBuf[kEntityInstData128Size]{};
                if (!proc.ReadBytes(d128Addr, instBuf, sizeof(instBuf))) {
                    continue;
                }

                // A failed transform read must never fabricate a zero-metre target.
                const uintptr_t txAddr = txReader.ResolveCompAddr(proc, ent);
                int32_t lpos[3]{};
                if (!txAddr || !proc.ReadBytes(txAddr + kOffTransformLPosition, lpos, sizeof(lpos))) continue;
                const float sx = static_cast<float>(lpos[0]) / 65536.0f;
                const float sy = static_cast<float>(lpos[1]) / 65536.0f;
                const float sz = static_cast<float>(lpos[2]) / 65536.0f;

                int64_t assetGuid = 0;
                if (entReader.valid && !edObjs.empty()) {
                    const uintptr_t entCompAddr = entReader.ResolveCompAddr(proc, ent);
                    int32_t edIdx = 0;
                    if (entCompAddr != 0 && proc.Read<int32_t>(entCompAddr + kOffEntityCompData, edIdx) &&
                        edIdx > 0 && static_cast<size_t>(edIdx) <= edObjs.size()) {
                        const uintptr_t edObj = edObjs[static_cast<size_t>(edIdx - 1)];
                        if (ProcessMemory::IsValidUserAddress(edObj)) {
                            proc.Read<int64_t>(edObj + kOffAssetObjectGuid, assetGuid);
                        }
                    }
                }

                const int32_t instGuid = static_cast<int32_t>(linkId64);
                const ShortcutCatalogEntry* cat = FindShortcutByGuid(instGuid);

                bool isOpen = false;
                bool isReusable = false;
                bool isDisabled = false;
                bool requiresKey = false;
                bool isOneWay = false;
                ShortcutKind kindHint = ShortcutKind::Unknown;

                if (sKind == ShortcutStaticKind::Ladder) {
                    int32_t ladderType = 0;
                    if (!proc.Read<int32_t>(staticObj + kOffLadderStaticType, ladderType) || ladderType != 1) {
                        continue; // Skip normal climbable ladders (0) and closed trapdoor sub-ladders (2)
                    }
                    isOpen = (instBuf[kOffLadderInstKickedDown] != 0);
                    kindHint = (assetGuid == kAssetGuidRopeData)
                                   ? ShortcutKind::KickdownRope
                                   : ShortcutKind::KickdownLadder;
                } else if (sKind == ShortcutStaticKind::Door) {
                    int64_t reqKey = 0;
                    int32_t openMode = 0;
                    int32_t interactSide = 0;
                    proc.Read<int64_t>(staticObj + kOffDoorStaticRequiredKey, reqKey);
                    proc.Read<int32_t>(staticObj + kOffDoorStaticOpenMode, openMode);
                    proc.Read<int32_t>(staticObj + kOffDoorStaticInteractSide, interactSide);
                    if (openMode == 0 && interactSide == 0 && reqKey == 0 && cat == nullptr) {
                        continue; // Skip mundane unlocked two-way doors
                    }
                    isOpen = (instBuf[kOffDoorInstIsOpen] != 0);
                    requiresKey = (reqKey != 0);
                    isOneWay = (interactSide == 1 || interactSide == 2);
                    if (openMode == 2 || assetGuid == kAssetGuidBridgeData) {
                        kindHint = ShortcutKind::Drawbridge;
                    } else if (isOneWay) {
                        kindHint = ShortcutKind::OneWayDoor;
                    } else if (requiresKey) {
                        kindHint = ShortcutKind::KeyLockedDoor;
                    } else {
                        kindHint = ShortcutKind::SpecialDoor;
                    }
                } else if (sKind == ShortcutStaticKind::Lever) {
                    int32_t initState = 0;
                    uint8_t singleUse = 0;
                    uint8_t staticDisable = 0;
                    proc.Read<int32_t>(staticObj + kOffLeverStaticInitialState, initState);
                    proc.Read<uint8_t>(staticObj + kOffLeverStaticSingleUse, singleUse);
                    proc.Read<uint8_t>(staticObj + kOffLeverStaticDisableInter, staticDisable);
                    if (staticDisable != 0 && cat == nullptr) {
                        continue;
                    }
                    int32_t curState = 0;
                    std::memcpy(&curState, instBuf + kOffLeverInstState, sizeof(curState));
                    isOpen = (curState != initState);
                    isReusable = (singleUse == 0);
                    isDisabled = (instBuf[kOffLeverInstIsDisabled] != 0);
                    if (assetGuid == kAssetGuidTrapDoorData) {
                        kindHint = ShortcutKind::Trapdoor;
                    } else if (isReusable) {
                        kindHint = ShortcutKind::ElevatorLever;
                    } else {
                        kindHint = ShortcutKind::GateLever;
                    }
                } else if (sKind == ShortcutStaticKind::PushCog) {
                    int64_t startRotFp = 0;
                    proc.Read<int64_t>(staticObj + kOffPushCogStaticStartRot, startRotFp);
                    int64_t curAngleFp = 0;
                    std::memcpy(&curAngleFp, instBuf + kOffPushCogInstAngle, sizeof(curAngleFp));
                    const float curDeg = FpRawToFloat(curAngleFp);
                    const float startDeg = FpRawToFloat(startRotFp) * 360.0f;
                    isOpen = (std::fabs(curDeg - startDeg) > 15.0f);
                    isReusable = true;
                    isDisabled = (instBuf[kOffPushCogInstLocked] != 0);
                    kindHint = ShortcutKind::PushCog;
                }

                // Tier 2: nearest world-position catalog fallback
                if (cat == nullptr) {
                    cat = FindShortcutByPos(sx, sy, sz, kindHint, 3.0f, 1.5f);
                }

                ShortcutSnapshot snap{};
                snap.entityIndex = ent.index;
                snap.entityVersion = ent.version;
                snap.instanceGuid = instGuid;
                snap.isOpen = isOpen;
                snap.isReusable = isReusable;
                snap.isDisabled = isDisabled;
                snap.requiresKey = requiresKey;
                snap.isOneWay = isOneWay;
                snap.x = sx;
                snap.y = sy;
                snap.z = sz;
                if (heroPosValid) {
                    snap.dx = sx - hx;
                    snap.dy = sy - hy;
                    snap.dz = sz - hz;
                    snap.distance = std::sqrt(snap.dx * snap.dx + snap.dy * snap.dy + snap.dz * snap.dz);
                }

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
        }

        std::sort(listPtr->begin(), listPtr->end(), [](const ShortcutSnapshot& a, const ShortcutSnapshot& b) {
            const int64_t da = static_cast<int64_t>(std::llround(static_cast<double>(a.distance) * 100.0));
            const int64_t db = static_cast<int64_t>(std::llround(static_cast<double>(b.distance) * 100.0));
            if (da != db) {
                return da < db;
            }
            return a.instanceGuid < b.instanceGuid;
        });

        // Hash quantized Hero position + shortcut list state to avoid redundant UI redraws while idle.
        const int32_t qhx = heroPosValid ? static_cast<int32_t>(std::llround(hx * 10.0f)) : 0;
        const int32_t qhy = heroPosValid ? static_cast<int32_t>(std::llround(hy * 10.0f)) : 0;
        const int32_t qhz = heroPosValid ? static_cast<int32_t>(std::llround(hz * 10.0f)) : 0;
        uint64_t h = Fnv1a64(&qhx, sizeof(qhx));
        h = Fnv1a64(&qhy, sizeof(qhy), h);
        h = Fnv1a64(&qhz, sizeof(qhz), h);
        const size_t cnt = listPtr->size();
        h = Fnv1a64(&cnt, sizeof(cnt), h);
        for (const auto& s : *listPtr) {
            h = Fnv1a64(&s.instanceGuid, sizeof(s.instanceGuid), h);
            h = Fnv1a64(&s.entityIndex, sizeof(s.entityIndex), h);
            h = Fnv1a64(&s.entityVersion, sizeof(s.entityVersion), h);
            const uint8_t bits = static_cast<uint8_t>(
                (s.isOpen ? 1u : 0u) |
                (s.isDisabled ? 2u : 0u) |
                (s.isReusable ? 4u : 0u) |
                (static_cast<uint8_t>(s.kind) << 3));
            h = Fnv1a64(&bits, sizeof(bits), h);
        }

        if (h != lastShortcutsHash || shortcutsRevision == 0) {
            cachedShortcuts = std::move(listPtr);
            lastShortcutsHash = h;
            ++shortcutsRevision;
        }
        return true;
    }

    void ExecuteTriggerShortcut(const ActiveWorldContext& world, const TrainerCommand& cmd) {
        if (cmd.shortcutInstanceGuid == 0) {
            PublishActionFeedback(false, Tr(L"无效的捷径 ID", L"Invalid shortcut ID"));
            return;
        }

        // Resolve label for crisp action feedback
        const ShortcutCatalogEntry* cat = FindShortcutByGuid(cmd.shortcutInstanceGuid);
        const std::wstring label = IsEnglish()
            ? ((cat && cat->nameEn) ? std::wstring(cat->nameEn) : std::wstring(ShortcutKindFallbackEn(cmd.shortcutKind)))
            : ((cat && cat->nameZh) ? std::wstring(cat->nameZh) : std::wstring(ShortcutKindFallbackZh(cmd.shortcutKind)));

        const EntityRef hintEnt{cmd.shortcutEntIndex, cmd.shortcutEntVersion};
        EntityRef liveEnt{};
        int32_t dataIdx = 0;
        const bool foundLive = FindLiveLinkedEntity(world.verEcs, cmd.shortcutInstanceGuid, hintEnt, liveEnt, dataIdx);

        uintptr_t staticObj = 0;
        ShortcutStaticKind sKind = ShortcutStaticKind::Other;
        bool needClearLeverCompleted = false;
        if (foundLive && dataIdx > 0) {
            uintptr_t storage = 0;
            uintptr_t linkHolder = 0;
            std::vector<uintptr_t> linkObjs;
            if (proc.ReadPointer(world.verifiedFrame + kOffFrameInstanceDataStorage, storage) &&
                ProcessMemory::IsValidUserAddress(storage) &&
                proc.ReadPointer(storage + kOffStorageLinkedEntityData, linkHolder) &&
                ReadManagedPointerList(proc, linkHolder, linkObjs, 65536) &&
                static_cast<size_t>(dataIdx) <= linkObjs.size()) {
                staticObj = linkObjs[static_cast<size_t>(dataIdx - 1)];
                sKind = ClassifyStaticObject(staticObj);
            }
        }

        // Branch 1: PushCog native autopilot (sets NullableFP TargetAngle on Verified + Predicted frames;
        // PushCogData.OnUpdateEntityInstance smoothly turns wheel, plays SFX, and drives linked platforms).
        if (sKind == ShortcutStaticKind::PushCog ||
            (sKind == ShortcutStaticKind::Other && cmd.shortcutKind == ShortcutKind::PushCog)) {
            if (!foundLive || !ProcessMemory::IsValidUserAddress(staticObj)) {
                PublishActionFeedback(
                    false,
                    IsEnglish()
                        ? (L"Crank not currently loaded: " + label)
                        : (L"该舵轮当前未加载：" + label));
                return;
            }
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

            uint8_t isConstrained = 0;
            int64_t minRotFp = 0, maxRotFp = 0;
            proc.Read<uint8_t>(staticObj + kOffPushCogStaticConstrained, isConstrained);
            proc.Read<int64_t>(staticObj + kOffPushCogStaticMinRot, minRotFp);
            proc.Read<int64_t>(staticObj + kOffPushCogStaticMaxRot, maxRotFp);

            float targetDeg = curDeg + 90.0f;
            if (isConstrained != 0) {
                const float minDeg = FpRawToFloat(minRotFp) * 360.0f;
                const float maxDeg = FpRawToFloat(maxRotFp) * 360.0f;
                targetDeg = (std::fabs(curDeg - minDeg) < std::fabs(curDeg - maxDeg)) ? maxDeg : minDeg;
            }

            struct RawNullableFp {
                int64_t hasValue;
                int64_t value;
            };
            if (!StillWritable()) return;
            const RawNullableFp tgt{1LL, FloatToFpRaw(targetDeg)};

            int written = 0;
            const FrameEcsCache* frames[2] = {&world.verEcs, &world.predEcs};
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
                        ? (L"Turning crank: " + label)
                        : (L"已驱动转动舵轮：" + label));
            } else {
                PublishActionFeedback(false, Tr(L"写入舵轮目标角度失败", L"Failed to set PushCog target angle"));
            }
            return;
        }

        // Branch 2: Native Quantum.TriggerEntityApi.TriggerEntity(Frame, Int64, Boolean) via W^X SimBridge
        bool liveReusable = cmd.shortcutReusable;
        if (foundLive && ProcessMemory::IsValidUserAddress(staticObj)) {
            const ComponentLoc verD128 = GetEntityComponentLoc(proc, world.verEcs, liveEnt, compIds.entityInstData128, 0x70);
            uint8_t instBuf[kEntityInstData128Size]{};
            const bool haveInst = verD128.Valid() && proc.ReadBytes(verD128.addr, instBuf, sizeof(instBuf));

            if (haveInst) {
                if (sKind == ShortcutStaticKind::Ladder) {
                    if (instBuf[kOffLadderInstKickedDown] != 0) {
                        PublishActionFeedback(
                            true,
                            IsEnglish() ? (L"Already lowered: " + label) : (L"该梯子/绳索已放下：" + label));
                        forceShortcutRefresh.store(true);
                        return;
                    }
                    liveReusable = false;
                } else if (sKind == ShortcutStaticKind::Door) {
                    if (instBuf[kOffDoorInstIsOpen] != 0) {
                        PublishActionFeedback(
                            true,
                            IsEnglish() ? (L"Already open: " + label) : (L"该吊桥/门已开启：" + label));
                        forceShortcutRefresh.store(true);
                        return;
                    }
                    liveReusable = false;
                } else if (sKind == ShortcutStaticKind::Lever) {
                    int32_t initState = 0;
                    uint8_t singleUse = 1;
                    proc.Read<int32_t>(staticObj + kOffLeverStaticInitialState, initState);
                    proc.Read<uint8_t>(staticObj + kOffLeverStaticSingleUse, singleUse);
                    liveReusable = (singleUse == 0);
                    if (instBuf[kOffLeverInstIsDisabled] != 0) {
                        PublishActionFeedback(
                            false,
                            IsEnglish() ? (L"Mechanism is disabled: " + label) : (L"该机关当前已禁用：" + label));
                        return;
                    }
                    int32_t curState = 0;
                    std::memcpy(&curState, instBuf + kOffLeverInstState, sizeof(curState));
                    const bool isAlreadyTriggered = (curState != initState);
                    if (!liveReusable && isAlreadyTriggered) {
                        PublishActionFeedback(
                            true,
                            IsEnglish() ? (L"Already triggered: " + label) : (L"该拉杆/活板门已触发：" + label));
                        forceShortcutRefresh.store(true);
                        return;
                    }
                    // Defer clearing HasCompleted (+0x24) until simTargets.shortcutReady is confirmed
                    // so a failed resolve never mutates live lever state.
                    needClearLeverCompleted = (liveReusable && instBuf[kOffLeverInstHasCompleted] != 0);
                }
            }
        }

        if (!simTargets.shortcutReady) {
            ResolveSimTargets();
        }
        if (!simTargets.shortcutReady) {
            PublishActionFeedback(
                false,
                Tr(L"捷径交互桥未就绪（未解析到 TriggerEntityApi）",
                   L"Shortcut bridge not ready (TriggerEntityApi unresolved)"));
            return;
        }

        // CRITICAL (verified in LeverData.CompleteInteraction @ RVA 0x37F47C0 +0xEF):
        // Clear HasCompleted (+0x24) = 0 on reusable levers before TriggerEntity so
        // OnLeverToggled & LinkedEntitiesInstanceGuids execute on every toggle!
        if (needClearLeverCompleted) {
            if (!StillWritable()) return;
            const uint8_t zero = 0;
            const FrameEcsCache* frames[2] = {&world.verEcs, &world.predEcs};
            for (const FrameEcsCache* ecs : frames) {
                const ComponentLoc loc = GetEntityComponentLoc(proc, *ecs, liveEnt, compIds.entityInstData128, 0x70);
                if (loc.Valid()) {
                    WriteComponentField<uint8_t>(proc, loc, kOffLeverInstHasCompleted, zero);
                }
            }
        }

        SimBridgeMailbox prepared{};
        prepared.op = kSimOpTriggerShortcut;
        std::memcpy(&prepared.heroEntity, &world.hero, sizeof(world.hero));
        prepared.shortcutLinkedId = static_cast<int64_t>(cmd.shortcutInstanceGuid);
        prepared.shortcutEntIndex = foundLive ? liveEnt.index : -1;
        prepared.shortcutEntVersion = foundLive ? liveEnt.version : 0;
        prepared.shortcutAllowTriggered = liveReusable ? 1u : 0u;

        SimBridgeMailbox outMb{};
        const SimInvokeStatus invokeStatus = InvokeSimBridge(prepared, outMb);
        if (invokeStatus == SimInvokeStatus::Completed && outMb.resultCode == kSimResOk) {
            forceShortcutRefresh.store(true);
            shortcutFollowUpRefreshMs = GetTickCount64() + 250;
            PublishActionFeedback(
                true,
                IsEnglish()
                    ? (L"Triggered shortcut: " + label)
                    : (L"已触发捷径交互：" + label));
        } else if (invokeStatus == SimInvokeStatus::Cancelled) {
            PublishActionFeedback(false, CannotEdit());
        } else if (invokeStatus == SimInvokeStatus::TimedOut) {
            PublishActionFeedback(
                false,
                Tr(L"触发超时（游戏可能处于暂停/加载状态）",
                   L"Trigger timed out (game may be paused or loading)"));
        } else if (invokeStatus == SimInvokeStatus::Busy) {
            PublishActionFeedback(
                false,
                Tr(L"模拟桥忙碌，请稍后重试", L"Simulation bridge busy; please retry"));
        } else if (invokeStatus == SimInvokeStatus::Completed && outMb.resultCode == kSimResInvalidEnt) {
            forceShortcutRefresh.store(true);
            PublishActionFeedback(
                false,
                Tr(L"目标捷径实体已卸载，请刷新列表重试",
                   L"Target shortcut entity unloaded; refresh list and retry"));
        } else {
            PublishActionFeedback(
                false,
                Tr(L"触发捷径交互失败（模拟桥未就绪）", L"Failed to trigger shortcut (simulation bridge not ready)"));
        }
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
            rawItems.resize(static_cast<size_t>(inv.count) * kInventoryItemStride);
            if (!proc.ReadBytes(inv.itemsPtr, rawItems.data(), rawItems.size())) {
                return false;
            }
        }

        // Check for concurrent loot, equipment and trade changes. A torn
        // snapshot must not be used to select a consumable.
        ResolvedInventory after{};
        if (!ResolveHeroInventory(proc, world.verEcs, compIds.inventory, after) || after != inv) {
            forceBagRefresh = true;
            return false;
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
            const uint8_t* slot = rawItems.data() + static_cast<size_t>(i) * kInventoryItemStride;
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
            std::memcpy(&b.count, slot + kOffItemCount, sizeof(b.count));

            b.equipSlotIndex = FindEquipSlotIndex(eqSlots, ref);
            b.equipped = (b.equipSlotIndex >= 0);

            b.hasStats = (slot[kOffItemHasStats] != 0);
            b.hasDurability = (slot[kOffItemHasDurability] != 0);
            if (b.hasDurability) {
                std::memcpy(&b.durability, slot + kOffItemDurability, sizeof(b.durability));
                std::memcpy(&b.maxDurability, slot + kOffItemMaxDurability, sizeof(b.maxDurability));
            }

            b.hasEnchantment = (slot[kOffItemHasEnchantment] != 0);
            if (b.hasEnchantment) {
                b.affixCount = std::min<uint8_t>(slot[kOffItemEnchantCount], static_cast<uint8_t>(kMaxItemAffixes));
                for (uint8_t k = 0; k < b.affixCount; ++k) {
                    RawEnchantment raw{};
                    std::memcpy(&raw, slot + kOffItemEnchantments + static_cast<size_t>(k) * sizeof(RawEnchantment), sizeof(raw));
                    auto& dst = b.affixes[k];
                    dst.smallRefId = raw.smallRefId;
                    dst.exaltStacks = raw.exaltStacks;
                    dst.level = raw.level;
                    if (auto it = itemTables.enchIdToGuid.find(raw.smallRefId); it != itemTables.enchIdToGuid.end()) {
                        dst.guid = it->second;
                    }
                }
                b.gemCount = std::min<uint8_t>(slot[kOffItemGemCount], static_cast<uint8_t>(kMaxItemGems));
                std::memcpy(&b.storedPotential, slot + kOffItemPotentialStoredPoints, sizeof(b.storedPotential));
                b.fusionLinks = slot[kOffItemPotentialFusionLinks];
                b.potentialGemSlots = slot[kOffItemPotentialGemSlots];
                b.extraGemSlots = slot[kOffItemExtraGemSlots];
                for (uint8_t g = 0; g < b.gemCount; ++g) {
                    RawGemEnchantment rawG{};
                    std::memcpy(&rawG, slot + kOffItemGemEnchantments + static_cast<size_t>(g) * sizeof(RawGemEnchantment), sizeof(rawG));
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
                std::memcpy(&rawF, slot + kOffItemFacet, sizeof(rawF));
                if (rawF.smallRefId != 0) {
                    b.facet.smallRefId = rawF.smallRefId;
                    b.facet.exaltStacks = rawF.exaltStacks;
                    b.facet.level = rawF.level;
                    if (auto it = itemTables.enchIdToGuid.find(rawF.smallRefId); it != itemTables.enchIdToGuid.end()) {
                        b.facet.guid = it->second;
                    }
                }
            }

            b.hasWeapon = (slot[kOffItemHasWeapon] != 0);
            if (b.hasWeapon) {
                std::memcpy(&b.armamentIdx, slot + kOffItemWeaponArmamentIdx, sizeof(b.armamentIdx));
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

        // Cerim Core Currency (AttributeComponent.CerimCoreCurrency, int32_t — dynamic offset only)
        if (compIds.attribute > 0 && EnsureAttributeFieldResolved()) {
            const ComponentLoc attr = GetHeroComponentLoc(proc, world.verEcs, compIds.attribute, minAttrCompStride);
            if (attr.Valid()) {
                int32_t coreVal = 0;
                if (proc.Read<int32_t>(attr.addr + static_cast<size_t>(offAttrCerimCoreCurrency), coreVal)) {
                    out.hasCerimCore = true;
                    out.cerimCoreCurrency = coreVal;
                }
            }
        }

        // ClassComponent (single bulk read of 0x2F0 bytes)
        const ComponentLoc cls = GetHeroComponentLoc(proc, world.verEcs, compIds.classComp, kClassComponentSize);
        if (cls.Valid()) {
            uint8_t clsBuf[kClassComponentSize]{};
            if (proc.ReadBytes(cls.addr, clsBuf, sizeof(clsBuf))) {
                int32_t activeId = 0;
                std::memcpy(&activeId, clsBuf + kOffClassActiveId, sizeof(activeId));
                if (activeId >= 0 && activeId <= kMaxClassId) {
                    out.activeClassId = activeId;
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
            if (!RefreshBagAndCurrency(world) && world.access == WorldAccess::Coop && !cachedBagItems.empty()) {
                // A transfer can temporarily invalidate the inventory without
                // changing session identity. Discard stale handles immediately.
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

        // Phase 3: Hero TransformComponent world position (always live, 1 tiny 12B RPM)
        if (compIds.transformComp > 0) {
            const ComponentLoc heroTx = GetHeroComponentLoc(proc, world.verEcs, compIds.transformComp, 0x0C);
            if (heroTx.Valid()) {
                int32_t lpos[3]{};
                if (proc.ReadBytes(heroTx.addr + kOffTransformLPosition, lpos, sizeof(lpos))) {
                    out.heroPosValid = true;
                    out.heroPosX = static_cast<float>(static_cast<double>(lpos[0]) / 65536.0);
                    out.heroPosY = static_cast<float>(static_cast<double>(lpos[1]) / 65536.0);
                    out.heroPosZ = static_cast<float>(static_cast<double>(lpos[2]) / 65536.0);
                }
            }
        }

        // Phase 3: Nearby Shortcuts Radar (throttled ~5Hz when Shortcuts tab active, 0Hz when inactive)
        if (!out.heroPosValid && cachedShortcuts) {
            cachedShortcuts.reset();
            lastShortcutsHash = lastShortcutScanMs = 0;
            ++shortcutsRevision;
        }
        if (shortcutsScanEnabled.load() || forceShortcutRefresh.load()) {
            const ULONGLONG now = GetTickCount64();
            const bool forced = forceShortcutRefresh.exchange(false);
            const bool followUpDue = (shortcutFollowUpRefreshMs != 0 && now >= shortcutFollowUpRefreshMs);
            if (followUpDue) {
                shortcutFollowUpRefreshMs = 0;
            }
            if (forced || followUpDue || (shortcutsScanEnabled.load() && (lastShortcutScanMs == 0 || now - lastShortcutScanMs >= 200))) {
                lastShortcutScanMs = now;
                if (!RefreshShortcuts(world, out.heroPosValid, out.heroPosX, out.heroPosY, out.heroPosZ) && cachedShortcuts) {
                    cachedShortcuts.reset();
                    lastShortcutsHash = 0;
                    ++shortcutsRevision;
                }
            }
        }
        out.shortcutBridgeReady = world.access == WorldAccess::Local && simBridgeInstalled && simTargets.shortcutReady;
        out.shortcuts = cachedShortcuts;
        out.shortcutsRevision = shortcutsRevision;
    }

    void WorkerLoop() {
        while (!stopRequested.load()) {
            TickOnce();
            const DWORD waitMs = HasAnyActiveOrPendingToggle() ? kActiveTickIntervalMs : kIdleTickIntervalMs;
            WaitForSingleObject(wakeEvent, waitMs);
        }

        if (proc.IsAttached() && proc.IsProcessAlive()) {
            // Restoration only needs the original process, even while loading.
            for (int i = 0; i < 4 && !upgrades.changes.Restore(proc, gameAssembly.base, upgradeGuard.Record()); ++i) Sleep(10);
            RestoreAllToggledFlags();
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

    void TickOnce() {
        ++tickCounter;
        proc.EnsurePrivilegeState();

        LiveSnapshot next{};
        for (size_t i = 0; i < next.classInsights.size(); ++i) {
            next.classInsights[i].classId = static_cast<int32_t>(i);
        }

        if (proc.IsAttached() && !proc.IsProcessAlive()) {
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
        if (!ResolveActiveWorld(world, hasVerified, hasPredicted)) {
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
            CommitSnapshot(next);
            return;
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
        TransitionTo(world, world.access);
        UpdateUpgradeCosts(world.access == WorldAccess::Local ? &world : nullptr, next);
        next.localPlayer = world.playerRef;
        next.playerCount = world.playerCount;
        if (world.access == WorldAccess::Coop) {
            next.coopAvailable = true;
            next.statusMessage = Tr(L"联机 · 仅本人", L"Co-op · Self only") + std::wstring(L" · P") +
                std::to_wstring(world.playerRef) + L" · " + std::to_wstring(world.playerCount) + Tr(L" 人", L" active");
            next.attachDiagnosticDetail = next.statusMessage + Tr(L" · 本机模拟，未验证对端与存档", L" · Local simulation. Peer and save unverified.");
        } else if (world.access != WorldAccess::Local) {
            next.statusMessage = world.access == WorldAccess::Multiplayer
                ? Tr(L"联机 · 只读", L"Multiplayer · Read only")
                : Tr(L"未确认单人模式 · 只读", L"Solo unverified · Read only");
            next.attachDiagnosticDetail = next.statusMessage;
            ReadHeroSnapshot(world, next);
            CommitSnapshot(next);
            return;
        }

        // A co-op observer needs no bridge. Native one-shots install on demand.
        const bool needsBridge = world.access == WorldAccess::Local || lockHp || lockStamina ||
                                 infiniteFocus || invincible || invisible;
        if (needsBridge && !simBridgeInstalled) {
            const ULONGLONG now = GetTickCount64();
            if (lastSimBridgeAttemptMs == 0 || now - lastSimBridgeAttemptMs >= 1000) {
                lastSimBridgeAttemptMs = now;
                EnsureSimBridgeInstalled();
            }
        } else if (world.access == WorldAccess::Local && !simTargets.shortcutReady) {
            const ULONGLONG now = GetTickCount64();
            if (lastSimBridgeAttemptMs == 0 || now - lastSimBridgeAttemptMs >= 1000) {
                lastSimBridgeAttemptMs = now;
                ResolveShortcutTriggerTarget();
            }
        }

        // Initial bridge resolution can be slow. Re-read the frame pair before writes.
        if (HasAnyActiveOrPendingToggle() && !stopRequested && RefreshWritableWorld(world)) {
            ApplyRealTimeToggles(world);
        }
        if (writeInvalidated || !ExecutePendingCommands(world)) {
            next.inWorld = false;
            next.statusMessage = Tr(L"会话变化，修改已中止", L"Session changed. Edits stopped.");
            next.attachDiagnosticDetail = next.statusMessage;
            PublishActionFeedback(false, next.statusMessage);
            CommitSnapshot(next);
            return;
        }
        ReadHeroSnapshot(world, next);
        CommitSnapshot(next);
    }

    void MoonKnightStampSnapshotProvenance(LiveSnapshot& snap) noexcept {
        const auto prov = moonknight_venompool::provenance::GetMoonKnightVenompoolProvenance();
        snap.moonknightVenompoolProvenanceHash = prov.signatureHash;
        snap.venompoolFreewareVerified = prov.runtimeVerified;
    }

    void CommitSnapshot(LiveSnapshot& next) {
        if (!next.inWorld) TransitionTo({}, WorldAccess::Unavailable);
        MoonKnightStampSnapshotProvenance(next);
        SrwExclusiveLock admission(commandLock);
        next.worldRevision = worldRevision;
        next.bagRevision = bagRevision;
        next.shortcutsRevision = shortcutsRevision;
        next.writeAllowed = next.inWorld && CanEditHero(activeAccess) && !stopRequested;
        next.realmWriteAllowed = next.writeAllowed && activeAccess == WorldAccess::Local;
        writableRevision = next.writeAllowed ? worldRevision : 0;
        realmRevision = next.realmWriteAllowed ? worldRevision : 0;
        next.lockHp = lockHp.load();
        next.lockStamina = lockStamina.load();
        next.infiniteFocus = infiniteFocus.load();
        next.invincible = invincible.load();
        next.invisible = invisible.load();
        next.infiniteDurability = infiniteDurability.load();
        next.pendingToggleMask = RequestedControls() & ~confirmedControls;
        next.unlockRecipesInFlight = unlockRecipesInFlight.load();
        SrwExclusiveLock guard(snapshotLock);
        next.lastActionSeq = snapshot.lastActionSeq;
        next.lastActionSuccess = snapshot.lastActionSuccess;
        next.lastActionMessage = snapshot.lastActionMessage;
        snapshot = std::move(next);
    }
};

// Authoritative per-item capability query (declared in trainer_api.hpp).
ItemCapabilities QueryItemCapabilities(int64_t itemGuid, ItemCat fallbackCat) noexcept {
    ItemCapabilities caps{};
    const CatalogItem* item = (itemGuid != 0) ? FindCatalogItemByGuid(itemGuid) : nullptr;
    const ItemCat cat = item ? item->cat : fallbackCat;
    caps.isStackable = IsItemStackable(item, cat);
    caps.isEnchantable = IsEnchantableCategory(cat);
    caps.hasStatsAndDurability = caps.isEnchantable || (cat == ItemCat::Tool);
    caps.usesPotential = UsesPotentialGemSlots(item, cat);
    caps.canHaveSockets = caps.isEnchantable && (cat != ItemCat::Ring);
    caps.canAddFusionLinks = caps.usesPotential && !IsPotentialOffhandItem(item, cat);
    caps.maxSafeForcedRarity = static_cast<int8_t>(MaxSafeForcedRarity(item, cat));
    return caps;
}

// ============================================================================
// TrainerEngine public facade
// ============================================================================

TrainerEngine::TrainerEngine() : impl_(std::make_unique<Impl>()) {}

TrainerEngine::~TrainerEngine() {
    Stop();
}

bool TrainerEngine::Start(uintptr_t ownerWindow) {
    return impl_->Start(ownerWindow);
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

LiveSnapshot TrainerEngine::GetSnapshot() const {
    SrwSharedLock guard(impl_->snapshotLock);
    return impl_->snapshot;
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

void TrainerEngine::SetShortcutsScanEnabled(bool enabled) {
    const bool prev = impl_->shortcutsScanEnabled.exchange(enabled);
    if (enabled && !prev) {
        impl_->forceShortcutRefresh.store(true);
        impl_->WakeWorker();
    }
}

void TrainerEngine::RequestRefreshShortcuts() {
    impl_->forceShortcutRefresh.store(true);
    impl_->WakeWorker();
}

bool TrainerEngine::RequestTriggerShortcut(
        uint64_t revision,
    int32_t instanceGuid,
    int32_t entityIndex,
    int32_t entityVersion,
    ShortcutKind kind,
    bool isReusable) {
    if (!impl_->running.load() || instanceGuid == 0) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::TriggerShortcut;
    cmd.shortcutInstanceGuid = instanceGuid;
    cmd.shortcutEntIndex = entityIndex;
    cmd.shortcutEntVersion = entityVersion;
    cmd.shortcutKind = kind;
    cmd.shortcutReusable = isReusable;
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

} // namespace nrfw
