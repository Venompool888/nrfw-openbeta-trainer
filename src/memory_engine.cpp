#include "memory_engine.hpp"
#include "il2cpp_resolver.hpp"
#include "item_catalog.hpp"
#include "trainer_api.hpp"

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
    explicit ScopedHandle(HANDLE handle) noexcept : h(handle) {}
    ~ScopedHandle() {
        if (h != nullptr && h != INVALID_HANDLE_VALUE) {
            CloseHandle(h);
        }
    }
    ScopedHandle(const ScopedHandle&) = delete;
    ScopedHandle& operator=(const ScopedHandle&) = delete;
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
constexpr DWORD kActiveTickIntervalMs       = 16; // ~60 Hz while any toggle F1-F5 is ON
constexpr DWORD kIdleTickIntervalMs         = 80; // ~12.5 Hz when all toggles are OFF (wakes instantly on command/toggle)

// ============================================================================
// Verified Open Beta Quantum Offsets (docs/quantum-memory-spec.md & item-spawner-spec.md)
// ============================================================================

constexpr size_t kOffSessionHandlerBoundHandle = 0x28;
constexpr size_t kOffSessionState              = 0x14; // int32_t: 4 == Running
constexpr int32_t kSessionStateRunning         = 4;
constexpr size_t kOffSessionInsertedPlayer     = 0x400; // uint8_t: 1 == player in world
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
constexpr size_t kOffFrameArmamentSystem       = 0x238;
constexpr size_t kOffFrameActivePlayers        = 0x354; // uint32_t
constexpr size_t kOffFrameGlobals              = 0x368; // Quantum._globals_*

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
};

struct ActiveWorldContext {
    uintptr_t game = 0;
    uintptr_t verifiedFrame = 0;
    uintptr_t predictedFrame = 0;
    EntityRef hero{};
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
    if (ss.componentId != compId ||
        ss.componentStride < minExpectedStride ||
        ss.denseBlockCapacity <= 0 ||
        ss.denseBlockOffset < 0 ||
        ss.denseBlockArrayCount <= 0 ||
        !ProcessMemory::IsValidUserAddress(static_cast<uintptr_t>(ss.lookupPtr)) ||
        !ProcessMemory::IsValidUserAddress(static_cast<uintptr_t>(ss.denseBlockArray))) {
        return {};
    }

    const int32_t lookupIdx = (ss.componentFlags & 1) ? 0 : cache.hero.index;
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

} // namespace

// ============================================================================
// ProcessMemory (Pure external OpenProcess + Read/WriteProcessMemory)
// ============================================================================

bool ProcessMemory::AttachByName(const wchar_t* processName) {
    Detach();

    ScopedHandle snap(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    if (!snap.Valid()) {
        return false;
    }

    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (!Process32FirstW(snap.h, &entry)) {
        return false;
    }

    DWORD foundPid = 0;
    do {
        if (EqualsIgnoreCase(entry.szExeFile, processName)) {
            foundPid = entry.th32ProcessID;
            break;
        }
    } while (Process32NextW(snap.h, &entry));

    if (foundPid == 0) {
        return false;
    }

    const DWORD access = PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION |
                         PROCESS_QUERY_INFORMATION | SYNCHRONIZE;
    HANDLE proc = OpenProcess(access, FALSE, foundPid);
    if (proc == nullptr) {
        return false;
    }

    handle_ = proc;
    pid_ = foundPid;

    wchar_t pathBuf[MAX_PATH * 2]{};
    DWORD pathLen = static_cast<DWORD>(std::size(pathBuf));
    if (QueryFullProcessImageNameW(handle_, 0, pathBuf, &pathLen) && pathLen > 0) {
        exeDir_ = DirectoryOfPath(std::wstring(pathBuf, pathLen));
    }
    return true;
}

void ProcessMemory::Detach() {
    if (handle_ != nullptr) {
        CloseHandle(handle_);
        handle_ = nullptr;
    }
    pid_ = 0;
    exeDir_.clear();
}

bool ProcessMemory::IsProcessAlive() const {
    if (handle_ == nullptr) {
        return false;
    }
    DWORD exitCode = 0;
    if (!GetExitCodeProcess(handle_, &exitCode)) {
        return false;
    }
    return exitCode == STILL_ACTIVE;
}

bool ProcessMemory::GetModuleInfo(const wchar_t* moduleName, ModuleInfo& out) const {
    out = {};
    if (pid_ == 0 || moduleName == nullptr) {
        return false;
    }

    ScopedHandle snap(CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid_));
    if (!snap.Valid()) {
        return false;
    }

    MODULEENTRY32W me{};
    me.dwSize = sizeof(me);
    if (!Module32FirstW(snap.h, &me)) {
        return false;
    }

    do {
        if (EqualsIgnoreCase(me.szModule, moduleName)) {
            out.base = reinterpret_cast<uintptr_t>(me.modBaseAddr);
            out.size = static_cast<uint32_t>(me.modBaseSize);
            out.path = me.szExePath;
            return true;
        }
    } while (Module32NextW(snap.h, &me));

    return false;
}

bool ProcessMemory::ReadBytes(uintptr_t address, void* buffer, size_t size) const {
    if (handle_ == nullptr || buffer == nullptr || size == 0) {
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
               handle_,
               reinterpret_cast<LPCVOID>(address),
               buffer,
               size,
               &bytesRead) != FALSE &&
           bytesRead == size;
}

bool ProcessMemory::WriteBytes(uintptr_t address, const void* buffer, size_t size) const {
    if (handle_ == nullptr || buffer == nullptr || size == 0) {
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
               handle_,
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
                handle_,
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
    if (handle_ == nullptr || mod.base == 0 || mod.size == 0) {
        return false;
    }
    out.resize(mod.size, 0);
    constexpr size_t kChunkSize = 0x10000;
    size_t anyRead = 0;
    for (size_t off = 0; off < mod.size; off += kChunkSize) {
        const size_t len = std::min<size_t>(kChunkSize, mod.size - off);
        SIZE_T bytesRead = 0;
        if (ReadProcessMemory(
                handle_,
                reinterpret_cast<LPCVOID>(mod.base + off),
                out.data() + off,
                len,
                &bytesRead)) {
            anyRead += bytesRead;
        }
    }
    return anyRead > 0;
}

// ============================================================================
// TrainerEngine::Impl
// ============================================================================

struct TrainerCommand {
    enum class Type {
        SetLevel,
        SetClassInsight,
        AddClassInsight,
        AddClassesInsight,
        UnlockClasses,
        TransformBagItem,
        EditBagItemStats,
        SetBagItemAffixes,
        SetGold,
        SetCrucibleCurrency,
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
};

struct TrainerEngine::Impl {
    mutable SRWLOCK snapshotLock = SRWLOCK_INIT;
    LiveSnapshot snapshot{};

    SRWLOCK commandLock = SRWLOCK_INIT;
    std::deque<TrainerCommand> commandQueue;

    std::atomic<bool> running{false};
    std::atomic<bool> stopRequested{false};
    std::atomic<bool> forceBagRefresh{true};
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

    // Tracks which debug/infinite flags were actively written by this trainer
    bool appliedLockHp = false;
    bool appliedLockStamina = false;
    bool appliedInfiniteFocus = false;
    bool appliedInvincible = false;
    bool appliedInvisible = false;

    HANDLE threadHandle = nullptr;
    HANDLE wakeEvent = nullptr;

    ProcessMemory proc;
    ModuleInfo gameAssembly{};
    Il2CppResolver il2cpp;

    // Cached per-PID IL2CPP roots
    uintptr_t viewFrameClass = 0;
    uintptr_t componentTypeIdClass = 0;
    int32_t offActiveViewFrame = 0x20;
    int32_t offViewFrameSessionHandler = 0x1B0;
    int32_t offViewFramePlayers = 0x70;
    ComponentIds compIds{};
    bool runtimeResolved = false;

    // Cached per-game runtime item tables & O(1) refcounted bag snapshot
    RuntimeItemTables itemTables{};
    SharedBagList cachedBagItems{};
    int32_t cachedGold = 0;
    int32_t cachedCrucible = 0;
    uint64_t lastBagHash = 0;
    uint64_t bagRevision = 0;
    uint32_t tickCounter = 0;

    uint64_t nextActionSeq = 0;
    ULONGLONG lastAttachAttemptMs = 0;
    ULONGLONG lastResolveAttemptMs = 0;
    ULONGLONG lastTablesAttemptMs = 0;

    Impl() {
        for (size_t i = 0; i < snapshot.classInsights.size(); ++i) {
            snapshot.classInsights[i].classId = static_cast<int32_t>(i);
        }
    }

    ~Impl() {
        Stop();
    }

    bool Start() {
        if (running.load()) {
            return true;
        }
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
            WaitForSingleObject(threadHandle, 5000);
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

    void EnqueueCommand(TrainerCommand cmd) {
        {
            SrwExclusiveLock guard(commandLock);
            commandQueue.push_back(std::move(cmd));
        }
        WakeWorker();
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
        return lockHp.load() || lockStamina.load() || infiniteFocus.load() ||
               invincible.load() || invisible.load() ||
               appliedLockHp || appliedLockStamina || appliedInfiniteFocus ||
               appliedInvincible || appliedInvisible;
    }

    void ResetSessionState() {
        gameAssembly = {};
        il2cpp.Reset();
        viewFrameClass = 0;
        componentTypeIdClass = 0;
        offActiveViewFrame = 0x20;
        offViewFrameSessionHandler = 0x1B0;
        offViewFramePlayers = 0x70;
        compIds.Reset();
        runtimeResolved = false;
        lastResolveAttemptMs = 0;
        lastTablesAttemptMs = 0;
        itemTables.Reset();
        cachedBagItems = SharedBagList{};
        cachedGold = 0;
        cachedCrucible = 0;
        lastBagHash = 0;
        forceBagRefresh.store(true);
        appliedLockHp = false;
        appliedLockStamina = false;
        appliedInfiniteFocus = false;
        appliedInvincible = false;
        appliedInvisible = false;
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
                return false;
            }
        }

        if (viewFrameClass == 0) {
            viewFrameClass = il2cpp.FindClass(proc, "__forsaken.dll", "Moon.TheLoop", "ViewFrame");
            if (viewFrameClass == 0) {
                viewFrameClass = il2cpp.FindClass(proc, "", "Moon.TheLoop", "ViewFrame");
            }
            if (viewFrameClass == 0) {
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
                return false;
            }
        }

        if (!compIds.AllCoreValid()) {
            std::unordered_map<std::string, int32_t> idMap;
            if (!il2cpp.ReadComponentTypeIds(proc, componentTypeIdClass, idMap)) {
                return false;
            }
            compIds.aiTargetable     = LookupComponentId(idMap, "AiTargetableComponent");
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

            if (!compIds.AllCoreValid()) {
                return false;
            }
        }

        runtimeResolved = true;
        return true;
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

    bool FindHeroViaPlayerControllerSparseSet(
        FrameEcsCache& verEcs,
        FrameEcsCache& predEcs,
        int32_t preferredPlayerRef,
        EntityRef& outHero) const {
        if (!verEcs.valid || !predEcs.valid ||
            compIds.playerController <= 0 || compIds.playerController >= verEcs.ssLen) {
            return false;
        }

        SparseSetRaw ss{};
        if (!proc.Read<SparseSetRaw>(
                verEcs.pSparseSets + static_cast<size_t>(compIds.playerController) * kSparseSetStride,
                ss)) {
            return false;
        }
        if (ss.componentId != compIds.playerController ||
            ss.componentStride < 0x250 ||
            ss.denseBlockCapacity <= 0 ||
            ss.count <= 0 ||
            ss.denseBlockArrayCount <= 0 ||
            !ProcessMemory::IsValidUserAddress(static_cast<uintptr_t>(ss.denseBlockArray))) {
            return false;
        }

        int32_t remaining = ss.count;
        EntityRef fallbackHero{};
        for (int32_t b = 0; b < ss.denseBlockArrayCount && remaining > 0; ++b) {
            uintptr_t blockPtr = 0;
            if (!proc.ReadPointer(
                    static_cast<uintptr_t>(ss.denseBlockArray) + static_cast<size_t>(b) * sizeof(uintptr_t),
                    blockPtr) ||
                !ProcessMemory::IsValidUserAddress(blockPtr)) {
                return false;
            }
            const int32_t slots = std::min<int32_t>(ss.denseBlockCapacity, remaining);
            for (int32_t s = 0; s < slots; ++s) {
                const uintptr_t compPtr =
                    blockPtr + static_cast<size_t>(ss.denseBlockOffset) +
                    static_cast<size_t>(s) * static_cast<size_t>(ss.componentStride);
                int32_t playerRef = 0;
                EntityRef heroRef{};
                if (!proc.Read<int32_t>(compPtr + kOffPlayerCtrlPlayerRef, playerRef) ||
                    !proc.Read<EntityRef>(compPtr + kOffPlayerCtrlHero, heroRef)) {
                    continue;
                }
                if (!BindHeroToFrameCache(proc, verEcs, heroRef) ||
                    !BindHeroToFrameCache(proc, predEcs, heroRef)) {
                    continue;
                }
                if (!GetHeroComponentLoc(proc, verEcs, compIds.hero, 0x100).Valid() ||
                    !GetHeroComponentLoc(proc, verEcs, compIds.health, 0x49).Valid()) {
                    continue;
                }
                if ((preferredPlayerRef > 0 && playerRef == preferredPlayerRef) || ss.count == 1) {
                    outHero = heroRef;
                    return true;
                }
                if (!fallbackHero.IsActive()) {
                    fallbackHero = heroRef;
                }
            }
            remaining -= slots;
        }

        if (fallbackHero.IsActive() &&
            BindHeroToFrameCache(proc, verEcs, fallbackHero) &&
            BindHeroToFrameCache(proc, predEcs, fallbackHero)) {
            outHero = fallbackHero;
            return true;
        }
        return false;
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

        EntityRef hero{};
        int32_t localPlayerRef = 0;
        uintptr_t playersApi = 0;
        uintptr_t localPlayerState = 0;
        if (proc.ReadPointer(viewFrame + static_cast<size_t>(offViewFramePlayers), playersApi) &&
            ProcessMemory::IsValidUserAddress(playersApi) &&
            proc.ReadPointer(playersApi + kOffPlayersLocalPlayerState, localPlayerState) &&
            ProcessMemory::IsValidUserAddress(localPlayerState)) {
            proc.Read<int32_t>(localPlayerState + kOffPlayerViewPlayerRef, localPlayerRef);
            EntityRef candidate{};
            if (proc.Read<EntityRef>(localPlayerState + kOffPlayerViewHeroEnt, candidate) &&
                BindHeroToFrameCache(proc, out.verEcs, candidate) &&
                BindHeroToFrameCache(proc, out.predEcs, candidate)) {
                hero = candidate;
            }
        }

        if (!hero.IsActive()) {
            if (!FindHeroViaPlayerControllerSparseSet(out.verEcs, out.predEcs, localPlayerRef, hero)) {
                return false;
            }
        }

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

        out.game = game;
        out.verifiedFrame = verifiedFrame;
        out.predictedFrame = predictedFrame;
        out.hero = hero;
        return true;
    }

    // P1-1: Zero-syscall fast exit when all toggles are OFF; bulk reads + dirty-check skip on WPMs
    void ApplyRealTimeToggles(const ActiveWorldContext& world) {
        if (!HasAnyActiveOrPendingToggle()) {
            return;
        }

        const FrameEcsCache* ecsFrames[2] = {&world.verEcs, &world.predEcs};
        const ComponentLoc healthLocs[2] = {world.verHealthLoc, world.predHealthLoc};

        // F1: Lock HP
        if (lockHp.load()) {
            bool anyOk = false;
            for (const ComponentLoc& hp : healthLocs) {
                if (!hp.Valid()) {
                    continue;
                }
                uint8_t buf[kHealthComponentSize]{};
                if (!proc.ReadBytes(hp.addr, buf, sizeof(buf))) {
                    continue;
                }
                int64_t rawAmt = 0;
                int64_t rawCap = kFpOne;
                int64_t rawMax = 0;
                std::memcpy(&rawAmt, buf + kOffHealthAmount, sizeof(rawAmt));
                std::memcpy(&rawCap, buf + kOffHealthCap, sizeof(rawCap));
                std::memcpy(&rawMax, buf + kOffHealthMaxAmount, sizeof(rawMax));
                const uint8_t curInf = buf[kOffHealthInfiniteEnabled];

                if (rawMax > kFpOne) {
                    const int64_t effMax = ComputeEffectiveMax(rawMax, rawCap);
                    if (curInf != 1) {
                        const uint8_t one = 1;
                        WriteComponentField<uint8_t>(proc, hp, kOffHealthInfiniteEnabled, one);
                    }
                    if (effMax > 0 && rawAmt != effMax) {
                        WriteComponentField<int64_t>(proc, hp, kOffHealthAmount, effMax);
                    }
                    anyOk = true;
                }
            }
            if (anyOk) {
                appliedLockHp = true;
            }
        } else if (appliedLockHp) {
            for (const ComponentLoc& hp : healthLocs) {
                if (hp.Valid()) {
                    const uint8_t zero = 0;
                    WriteComponentField<uint8_t>(proc, hp, kOffHealthInfiniteEnabled, zero);
                }
            }
            appliedLockHp = false;
        }

        // F2: Lock Stamina
        if (lockStamina.load()) {
            bool anyOk = false;
            for (const FrameEcsCache* ecs : ecsFrames) {
                const ComponentLoc stam = GetHeroComponentLoc(proc, *ecs, compIds.stamina, 0x3D);
                if (!stam.Valid()) {
                    continue;
                }
                uint8_t buf[kStaminaComponentSize]{};
                if (!proc.ReadBytes(stam.addr, buf, sizeof(buf))) {
                    continue;
                }
                int64_t rawAmt = 0;
                int64_t rawCap = kFpOne;
                int64_t rawMax = 0;
                std::memcpy(&rawAmt, buf + kOffStaminaAmount, sizeof(rawAmt));
                std::memcpy(&rawCap, buf + kOffStaminaCap, sizeof(rawCap));
                std::memcpy(&rawMax, buf + kOffStaminaMaxAmount, sizeof(rawMax));
                const uint8_t curInf = buf[kOffStaminaInfiniteEnabled];

                if (rawMax > 0) {
                    const int64_t effMax = ComputeEffectiveMax(rawMax, rawCap);
                    if (curInf != 1) {
                        const uint8_t one = 1;
                        WriteComponentField<uint8_t>(proc, stam, kOffStaminaInfiniteEnabled, one);
                    }
                    if (effMax > 0 && rawAmt != effMax) {
                        WriteComponentField<int64_t>(proc, stam, kOffStaminaAmount, effMax);
                    }
                    anyOk = true;
                }
            }
            if (anyOk) {
                appliedLockStamina = true;
            }
        } else if (appliedLockStamina) {
            for (const FrameEcsCache* ecs : ecsFrames) {
                const ComponentLoc stam = GetHeroComponentLoc(proc, *ecs, compIds.stamina, 0x3D);
                if (stam.Valid()) {
                    const uint8_t zero = 0;
                    WriteComponentField<uint8_t>(proc, stam, kOffStaminaInfiniteEnabled, zero);
                }
            }
            appliedLockStamina = false;
        }

        // F3: Infinite Focus
        if (infiniteFocus.load()) {
            bool anyOk = false;
            for (const FrameEcsCache* ecs : ecsFrames) {
                const ComponentLoc foc = GetHeroComponentLoc(proc, *ecs, compIds.focus, 0x29);
                if (!foc.Valid()) {
                    continue;
                }
                uint8_t buf[kFocusComponentSize]{};
                if (!proc.ReadBytes(foc.addr, buf, sizeof(buf))) {
                    continue;
                }
                int64_t rawAmt = 0;
                int64_t rawCap = kFpOne;
                int64_t rawMax = 0;
                std::memcpy(&rawAmt, buf + kOffFocusAmount, sizeof(rawAmt));
                std::memcpy(&rawCap, buf + kOffFocusCap, sizeof(rawCap));
                std::memcpy(&rawMax, buf + kOffFocusMaxAmount, sizeof(rawMax));
                const uint8_t curInf = buf[kOffFocusInfiniteEnabled];

                if (rawMax > 0) {
                    const int64_t effMax = ComputeEffectiveMax(rawMax, rawCap);
                    if (curInf != 1) {
                        const uint8_t one = 1;
                        WriteComponentField<uint8_t>(proc, foc, kOffFocusInfiniteEnabled, one);
                    }
                    if (effMax > 0 && rawAmt != effMax) {
                        WriteComponentField<int64_t>(proc, foc, kOffFocusAmount, effMax);
                    }
                    anyOk = true;
                }
            }
            if (anyOk) {
                appliedInfiniteFocus = true;
            }
        } else if (appliedInfiniteFocus) {
            for (const FrameEcsCache* ecs : ecsFrames) {
                const ComponentLoc foc = GetHeroComponentLoc(proc, *ecs, compIds.focus, 0x29);
                if (foc.Valid()) {
                    const uint8_t zero = 0;
                    WriteComponentField<uint8_t>(proc, foc, kOffFocusInfiniteEnabled, zero);
                }
            }
            appliedInfiniteFocus = false;
        }

        // F4: Invincibility / Prevent Death
        if (invincible.load()) {
            bool anyOk = false;
            for (size_t i = 0; i < 2; ++i) {
                const ComponentLoc& hp = healthLocs[i];
                if (hp.Valid()) {
                    uint32_t prevent = 0;
                    if (proc.Read<uint32_t>(hp.addr + kOffHealthPreventDeath, prevent)) {
                        if ((prevent & kPreventDeathDebugFlag) == 0) {
                            WriteComponentField<uint32_t>(
                                proc, hp, kOffHealthPreventDeath, prevent | kPreventDeathDebugFlag);
                        }
                        anyOk = true;
                    }
                }
                const ComponentLoc ss = GetHeroComponentLoc(proc, *ecsFrames[i], compIds.specialState, 0x08);
                if (ss.Valid()) {
                    uint64_t flags = 0;
                    if (proc.Read<uint64_t>(ss.addr + kOffSpecialStateFlags, flags)) {
                        if ((flags & kSpecialStateInvincible) == 0) {
                            WriteComponentField<uint64_t>(
                                proc, ss, kOffSpecialStateFlags, flags | kSpecialStateInvincible);
                        }
                        anyOk = true;
                    }
                }
            }
            if (anyOk) {
                appliedInvincible = true;
            }
        } else if (appliedInvincible) {
            for (size_t i = 0; i < 2; ++i) {
                const ComponentLoc& hp = healthLocs[i];
                if (hp.Valid()) {
                    uint32_t prevent = 0;
                    if (proc.Read<uint32_t>(hp.addr + kOffHealthPreventDeath, prevent) &&
                        (prevent & kPreventDeathDebugFlag) != 0) {
                        WriteComponentField<uint32_t>(
                            proc, hp, kOffHealthPreventDeath, prevent & ~kPreventDeathDebugFlag);
                    }
                }
                const ComponentLoc ss = GetHeroComponentLoc(proc, *ecsFrames[i], compIds.specialState, 0x08);
                if (ss.Valid()) {
                    uint64_t flags = 0;
                    if (proc.Read<uint64_t>(ss.addr + kOffSpecialStateFlags, flags) &&
                        (flags & kSpecialStateInvincible) != 0) {
                        WriteComponentField<uint64_t>(
                            proc, ss, kOffSpecialStateFlags, flags & ~kSpecialStateInvincible);
                    }
                }
            }
            appliedInvincible = false;
        }

        // F5: Invisibility (AiTargetableComponent.m_nonTargetableReasons bit 0x0008 = Debug)
        if (invisible.load()) {
            bool anyOk = false;
            for (const FrameEcsCache* ecs : ecsFrames) {
                const ComponentLoc ai = GetHeroComponentLoc(proc, *ecs, compIds.aiTargetable, 0xB2);
                if (ai.Valid()) {
                    uint16_t reasons = 0;
                    if (proc.Read<uint16_t>(ai.addr + kOffAiTargetableReasons, reasons)) {
                        if ((reasons & kNonTargetableDebugBit) == 0) {
                            WriteComponentField<uint16_t>(
                                proc, ai, kOffAiTargetableReasons,
                                static_cast<uint16_t>(reasons | kNonTargetableDebugBit));
                        }
                        anyOk = true;
                    }
                }
            }
            if (anyOk) {
                appliedInvisible = true;
            }
        } else if (appliedInvisible) {
            for (const FrameEcsCache* ecs : ecsFrames) {
                const ComponentLoc ai = GetHeroComponentLoc(proc, *ecs, compIds.aiTargetable, 0xB2);
                if (ai.Valid()) {
                    uint16_t reasons = 0;
                    if (proc.Read<uint16_t>(ai.addr + kOffAiTargetableReasons, reasons) &&
                        (reasons & kNonTargetableDebugBit) != 0) {
                        WriteComponentField<uint16_t>(
                            proc, ai, kOffAiTargetableReasons,
                            static_cast<uint16_t>(reasons & ~kNonTargetableDebugBit));
                    }
                }
            }
            appliedInvisible = false;
        }
    }

    void RestoreAllToggledFlags() {
        if (!appliedLockHp && !appliedLockStamina && !appliedInfiniteFocus &&
            !appliedInvincible && !appliedInvisible) {
            return;
        }
        lockHp.store(false);
        lockStamina.store(false);
        infiniteFocus.store(false);
        invincible.store(false);
        invisible.store(false);

        ActiveWorldContext world{};
        bool hasVer = false;
        bool hasPred = false;
        if (ResolveActiveWorld(world, hasVer, hasPred)) {
            ApplyRealTimeToggles(world);
        }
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

    void ExecuteTransformBagItem(const ActiveWorldContext& world, const TransformItemRequest& req) {
        if (!compIds.InventoryValid() || !req.itemRef.Valid() || req.targetGuid == 0) {
            PublishActionFeedback(false, Tr(L"替换物品失败：参数或背包组件无效", L"Transform failed: invalid parameters or inventory component"));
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

        const bool targetIsGear = IsEnchantableCategory(targetCat);
        const uint8_t newLevel = (req.level >= kMinItemLevel && req.level <= kMaxItemLevel)
                                     ? req.level
                                     : (targetIsGear ? defaultLevel
                                                     : static_cast<uint8_t>(std::clamp<int32_t>(
                                                           targetInfo ? targetInfo->dropLevel : 1, 1, kMaxItemLevel)));
        uint8_t newRarity = 0;
        if (req.rarity <= 3) {
            newRarity = targetIsGear ? req.rarity : 0;
        } else {
            newRarity = targetIsGear ? verSlot[kOffItemRarity] : 0;
        }

        uint16_t curCount = 1;
        std::memcpy(&curCount, verSlot.data() + kOffItemCount, sizeof(curCount));
        uint16_t newCount = 1;
        if (!IsStackableCategory(targetCat)) {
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

        int writtenFrames = 0;
        for (uintptr_t itemAddr : targets) {
            if (!ProcessMemory::IsValidUserAddress(itemAddr)) {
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
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemHasStats, one);
                // P0-3: Zero ItemStatsComponent when upgrading from non-stats slot
                if (prevHasStats == 0) {
                    uint8_t statsZeros[kItemStatsCompSize]{};
                    proc.WriteBytes(itemAddr + kOffItemStatsComp, statsZeros, sizeof(statsZeros));
                }
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemHasDurability, one);
                if (prevHasDur == 0) {
                    const int32_t dur = 100;
                    proc.Write<int32_t>(itemAddr + kOffItemDurability, dur);
                    proc.Write<int32_t>(itemAddr + kOffItemMaxDurability, dur);
                }
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemHasEnchantment, one);
                if (prevHasEnch == 0 || req.resetAffixes) {
                    uint8_t zeros[kItemEnchantmentCompSize]{};
                    proc.WriteBytes(itemAddr + kOffItemEnchantmentComp, zeros, sizeof(zeros));
                }
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemHasWeapon, one);
                if (prevHasWep == 0) {
                    uint8_t wepBuf[kItemWeaponCompSize]{};
                    for (int r = 0; r < 4; ++r) {
                        wepBuf[static_cast<size_t>(r) * sizeof(RawRuneSlot) + 2] = 0x02;
                    }
                    proc.WriteBytes(itemAddr + kOffItemWeaponComp, wepBuf, sizeof(wepBuf));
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
                    proc.WriteBytes(itemAddr + kOffItemStatsComp, statsZeros, sizeof(statsZeros));
                }
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemHasDurability, wantDur);
                if (wantDur != 0 && prevHasDur == 0) {
                    const int32_t dur = 100;
                    proc.Write<int32_t>(itemAddr + kOffItemDurability, dur);
                    proc.Write<int32_t>(itemAddr + kOffItemMaxDurability, dur);
                }
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemHasEnchantment, one);
                if (prevHasEnch == 0 || req.resetAffixes) {
                    uint8_t zeros[kItemEnchantmentCompSize]{};
                    proc.WriteBytes(itemAddr + kOffItemEnchantmentComp, zeros, sizeof(zeros));
                } else if (targetCat == ItemCat::Ring) {
                    // P0-3: Clear stale socketed gems & extra gem slots when transforming to Ring
                    uint8_t gemZeros[kItemGemEnchantmentsSize]{};
                    proc.WriteBytes(itemAddr + kOffItemGemEnchantments, gemZeros, sizeof(gemZeros));
                    proc.Write<uint8_t>(itemAddr + kOffItemGemCount, zero);
                    proc.Write<uint8_t>(itemAddr + kOffItemExtraGemSlots, zero);
                }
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

        // P0-1: Guard non-stackable gear/tools against invalid stack counts > 1
        int64_t curGuid = 0;
        std::memcpy(&curGuid, verSlot.data() + kOffItemDataGuid, sizeof(curGuid));
        const CatalogItem* curInfo = FindCatalogItemByGuid(curGuid);
        const bool isNonStackable =
            (curInfo && !IsStackableCategory(curInfo->cat)) ||
            (verSlot[kOffItemHasStats] != 0) ||
            (verSlot[kOffItemHasEnchantment] != 0) ||
            (verSlot[kOffItemHasWeapon] != 0);

        const uint16_t clampedCnt = std::clamp<uint16_t>(req.count, 1, 9999);
        const bool countOnlyReq =
            req.setCount && !req.setLevel && !req.setRarity && !req.repairDurability && !req.setExtraGemSlots;
        if (req.setCount && isNonStackable && clampedCnt != 1) {
            if (countOnlyReq) {
                PublishActionFeedback(false, Tr(L"装备/工具类不可堆叠，数量固定为 1", L"Gear and tools are non-stackable (quantity fixed at 1)"));
                return;
            }
        }
        const bool applyCount = req.setCount && (!isNonStackable || clampedCnt == 1);

        std::array<ItemRefHandle, kEquipSlotCount> eqSlots{};
        ReadEquipmentSlots(proc, world.verEcs, compIds.equipment, eqSlots);
        const bool isEquipped = (FindEquipSlotIndex(eqSlots, req.itemRef) >= 0);

        const uintptr_t predItemAddr =
            predInv.Valid() ? FindInventoryItemAddrByRef(proc, predInv, req.itemRef) : 0;
        const uintptr_t targets[2] = {verItemAddr, predItemAddr};

        const uint8_t clampedLvl = static_cast<uint8_t>(std::clamp<int32_t>(req.level, kMinItemLevel, kMaxItemLevel));
        const uint8_t clampedRar = static_cast<uint8_t>(std::clamp<int32_t>(req.rarity, 0, 3));
        const uint8_t clampedGems = static_cast<uint8_t>(std::clamp<int32_t>(req.extraGemSlots, 0, kMaxExtraGemSlots));

        int32_t maxDur = 100;
        std::memcpy(&maxDur, verSlot.data() + kOffItemMaxDurability, sizeof(maxDur));
        if (maxDur <= 0) {
            maxDur = 100;
        }

        int writtenFrames = 0;
        for (uintptr_t itemAddr : targets) {
            if (!ProcessMemory::IsValidUserAddress(itemAddr)) {
                continue;
            }
            bool ok = true;
            if (req.setLevel) {
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemLevel, clampedLvl);
            }
            if (req.setRarity) {
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemRarity, clampedRar);
            }
            if (applyCount) {
                ok &= proc.Write<uint16_t>(itemAddr + kOffItemCount, clampedCnt);
            }
            if (req.repairDurability && verSlot[kOffItemHasDurability] != 0) {
                ok &= proc.Write<int32_t>(itemAddr + kOffItemDurability, maxDur);
            }
            if (req.setExtraGemSlots && verSlot[kOffItemHasEnchantment] != 0 &&
                (!curInfo || curInfo->cat != ItemCat::Ring)) {
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemExtraGemSlots, clampedGems);
            }
            if (ok) {
                ++writtenFrames;
            }
        }

        if (writtenFrames > 0) {
            FinalizeItemMutation(world, verInv, predInv, req.itemRef, isEquipped);
            if (countOnlyReq) {
                PublishActionFeedback(
                    true,
                    IsEnglish()
                        ? (L"Updated item quantity to x" + std::to_wstring(clampedCnt))
                        : (L"已将物品数量修改为 ×" + std::to_wstring(clampedCnt)));
            } else {
                PublishActionFeedback(
                    true,
                    Tr(L"已应用物品等级/稀有度/数量修改并触发属性重算",
                       L"Applied item stats changes and triggered live recalculation"));
            }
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
            rawAffixes[newCount].exaltStacks =
                static_cast<int16_t>(std::clamp<int32_t>(spec.exaltStacks, 0, kMaxAffixExalt));
            rawAffixes[newCount].level =
                static_cast<int16_t>(std::clamp<int32_t>(spec.level, kMinAffixTier, kMaxAffixTier));
            rawAffixes[newCount].smallRefId = it->second;
            ++newCount;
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
        const bool shouldUpgradeRarity = (req.autoUpgradeRarity && newCount > 0 && curRarity == 0);

        const uintptr_t predItemAddr =
            predInv.Valid() ? FindInventoryItemAddrByRef(proc, predInv, req.itemRef) : 0;
        const uintptr_t targets[2] = {verItemAddr, predItemAddr};

        int writtenFrames = 0;
        for (uintptr_t itemAddr : targets) {
            if (!ProcessMemory::IsValidUserAddress(itemAddr)) {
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
            if (shouldUpgradeRarity) {
                const uint8_t magicRarity = 1;
                ok &= proc.Write<uint8_t>(itemAddr + kOffItemRarity, magicRarity);
            }
            if (ok) {
                ++writtenFrames;
            }
        }

        if (writtenFrames > 0) {
            FinalizeItemMutation(world, verInv, predInv, req.itemRef, isEquipped);
            PublishActionFeedback(
                true,
                IsEnglish()
                    ? (L"Updated affixes (" + std::to_wstring(newCount) + L" total; stats recalculating)")
                    : (L"已更新装备词条（共 " + std::to_wstring(newCount) + L" 条，属性已触发实时重算）"));
        } else {
            PublishActionFeedback(false, Tr(L"写入装备词条失败", L"Failed to write item affixes"));
        }
    }

    void ExecutePendingCommands(const ActiveWorldContext& world) {
        std::deque<TrainerCommand> pending;
        {
            SrwExclusiveLock guard(commandLock);
            pending.swap(commandQueue);
        }
        if (pending.empty()) {
            return;
        }

        const FrameEcsCache* ecsFrames[2] = {&world.verEcs, &world.predEcs};

        for (const TrainerCommand& cmd : pending) {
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

                case TrainerCommand::Type::SetGold: {
                    const int32_t clamped = std::clamp(cmd.value, 0, kMaxCurrency);
                    int writtenFrames = 0;
                    for (const FrameEcsCache* ecs : ecsFrames) {
                        const ComponentLoc hi = GetHeroComponentLoc(proc, *ecs, compIds.heroInventory, 0x18);
                        if (hi.Valid() && WriteComponentField<int32_t>(proc, hi, kOffHeroInvGold, clamped)) {
                            ++writtenFrames;
                        }
                    }
                    if (writtenFrames > 0) {
                        forceBagRefresh.store(true);
                        PublishActionFeedback(
                            true,
                            IsEnglish()
                                ? (L"Set Gold (copper value) to " + std::to_wstring(clamped))
                                : (L"已将金币（铜币值）设为 " + std::to_wstring(clamped)));
                    } else {
                        PublishActionFeedback(false, Tr(L"修改金币失败：未找到 HeroInventoryComponent", L"Set gold failed: HeroInventoryComponent not found"));
                    }
                    break;
                }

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
            }
        }
    }

    void RefreshBagAndCurrency(const ActiveWorldContext& world) {
        if (!compIds.InventoryValid()) {
            return;
        }
        EnsureItemTablesResolved(world);

        int32_t gold = cachedGold;
        int32_t crucible = cachedCrucible;
        const ComponentLoc hi = GetHeroComponentLoc(proc, world.verEcs, compIds.heroInventory, 0x18);
        if (hi.Valid()) {
            int32_t currencies[2]{};
            if (proc.ReadBytes(hi.addr + kOffHeroInvCrucible, currencies, sizeof(currencies))) {
                crucible = currencies[0];
                gold = currencies[1];
            }
        }

        std::array<ItemRefHandle, kEquipSlotCount> eqSlots{};
        ReadEquipmentSlots(proc, world.verEcs, compIds.equipment, eqSlots);

        ResolvedInventory inv{};
        if (!ResolveHeroInventory(proc, world.verEcs, compIds.inventory, inv)) {
            return;
        }

        std::vector<uint8_t> rawItems;
        if (inv.count > 0) {
            rawItems.resize(static_cast<size_t>(inv.count) * kInventoryItemStride);
            if (!proc.ReadBytes(inv.itemsPtr, rawItems.data(), rawItems.size())) {
                return;
            }
        }

        uint64_t h = Fnv1a64(&gold, sizeof(gold));
        h = Fnv1a64(&crucible, sizeof(crucible), h);
        h = Fnv1a64(eqSlots.data(), sizeof(eqSlots), h);
        if (!rawItems.empty()) {
            h = Fnv1a64(rawItems.data(), rawItems.size(), h);
        }
        h = Fnv1a64(&itemTables.ready, sizeof(itemTables.ready), h);

        if (h == lastBagHash && bagRevision != 0) {
            return;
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

        cachedGold = gold;
        cachedCrucible = crucible;
        cachedBagItems = SharedBagList(std::move(itemsPtr));
        lastBagHash = h;
        ++bagRevision;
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
            RefreshBagAndCurrency(world);
        }
        out.gold = cachedGold;
        out.crucibleCurrency = cachedCrucible;
        out.itemTablesReady = itemTables.ready;
        out.bagRevision = bagRevision;
        out.bagItems = cachedBagItems; // O(1) refcount copy!
    }

    void WorkerLoop() {
        while (!stopRequested.load()) {
            TickOnce();
            const DWORD waitMs = HasAnyActiveOrPendingToggle() ? kActiveTickIntervalMs : kIdleTickIntervalMs;
            WaitForSingleObject(wakeEvent, waitMs);
        }

        if (proc.IsAttached() && proc.IsProcessAlive()) {
            RestoreAllToggledFlags();
        }
        proc.Detach();
        ResetSessionState();
    }

    void TickOnce() {
        ++tickCounter;

        LiveSnapshot next{};
        for (size_t i = 0; i < next.classInsights.size(); ++i) {
            next.classInsights[i].classId = static_cast<int32_t>(i);
        }
        next.lockHp = lockHp.load();
        next.lockStamina = lockStamina.load();
        next.infiniteFocus = infiniteFocus.load();
        next.invincible = invincible.load();
        next.invisible = invisible.load();

        if (proc.IsAttached() && !proc.IsProcessAlive()) {
            proc.Detach();
            ResetSessionState();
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
            next.connected = false;
            next.inWorld = false;
            next.pid = 0;
            next.statusMessage = Tr(L"未检测到游戏", L"Game Not Detected");
            CommitSnapshot(next);
            DrainPendingCommandsNotInWorld();
            return;
        }

        next.connected = true;
        next.pid = proc.Pid();

        if (gameAssembly.base == 0) {
            if (!proc.GetModuleInfo(kGameAssemblyName, gameAssembly)) {
                next.statusMessage = Tr(L"等待 GameAssembly.dll 加载", L"Waiting for GameAssembly.dll");
                CommitSnapshot(next);
                DrainPendingCommandsNotInWorld();
                return;
            }
        }

        if (!EnsureRuntimeResolved()) {
            next.statusMessage = Tr(L"正在解析 IL2CPP 运行时...", L"Resolving IL2CPP runtime...");
            CommitSnapshot(next);
            DrainPendingCommandsNotInWorld();
            return;
        }

        ActiveWorldContext world{};
        bool hasVerified = false;
        bool hasPredicted = false;
        if (!ResolveActiveWorld(world, hasVerified, hasPredicted)) {
            next.hasVerifiedFrame = hasVerified;
            next.hasPredictedFrame = hasPredicted;
            next.inWorld = false;
            next.statusMessage = Tr(L"已连接游戏，等待进入世界", L"Attached, Waiting for World");
            appliedLockHp = false;
            appliedLockStamina = false;
            appliedInfiniteFocus = false;
            appliedInvincible = false;
            appliedInvisible = false;
            // P0-4: Reset RuntimeItemTables when leaving world so realm/character reloads get fresh tables
            itemTables.Reset();
            lastTablesAttemptMs = 0;
            if (!cachedBagItems.empty()) {
                cachedBagItems = SharedBagList{};
                lastBagHash = 0;
                ++bagRevision;
            }
            next.bagRevision = bagRevision;
            CommitSnapshot(next);
            DrainPendingCommandsNotInWorld();
            return;
        }

        next.inWorld = true;
        next.hasVerifiedFrame = hasVerified;
        next.hasPredictedFrame = hasPredicted;
        next.statusMessage = Tr(L"已连接游戏", L"Connected");

        ApplyRealTimeToggles(world);
        ExecutePendingCommands(world);
        ReadHeroSnapshot(world, next);
        CommitSnapshot(next);
    }

    void DrainPendingCommandsNotInWorld() {
        std::deque<TrainerCommand> pending;
        {
            SrwExclusiveLock guard(commandLock);
            pending.swap(commandQueue);
        }
        if (!pending.empty()) {
            PublishActionFeedback(false, Tr(L"尚未进入游戏世界，无法应用修改", L"Not in game world yet; cannot apply changes"));
        }
    }

    void CommitSnapshot(LiveSnapshot& next) {
        SrwExclusiveLock guard(snapshotLock);
        next.lastActionSeq = snapshot.lastActionSeq;
        next.lastActionSuccess = snapshot.lastActionSuccess;
        next.lastActionMessage = snapshot.lastActionMessage;
        snapshot = std::move(next);
    }
};

// ============================================================================
// TrainerEngine public facade
// ============================================================================

TrainerEngine::TrainerEngine() : impl_(std::make_unique<Impl>()) {}

TrainerEngine::~TrainerEngine() {
    Stop();
}

bool TrainerEngine::Start() {
    return impl_->Start();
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

void TrainerEngine::SetLockHp(bool enabled) {
    impl_->lockHp.store(enabled);
    impl_->PublishActionFeedback(
        true,
        enabled ? impl_->Tr(L"已开启：实时锁血 (F1)", L"Enabled: Lock HP (F1)")
                : impl_->Tr(L"已关闭：实时锁血 (F1)", L"Disabled: Lock HP (F1)"));
    impl_->WakeWorker();
}

void TrainerEngine::SetLockStamina(bool enabled) {
    impl_->lockStamina.store(enabled);
    impl_->PublishActionFeedback(
        true,
        enabled ? impl_->Tr(L"已开启：实时锁体力 (F2)", L"Enabled: Lock Stamina (F2)")
                : impl_->Tr(L"已关闭：实时锁体力 (F2)", L"Disabled: Lock Stamina (F2)"));
    impl_->WakeWorker();
}

void TrainerEngine::SetInfiniteFocus(bool enabled) {
    impl_->infiniteFocus.store(enabled);
    impl_->PublishActionFeedback(
        true,
        enabled ? impl_->Tr(L"已开启：无限专注 (F3)", L"Enabled: Infinite Focus (F3)")
                : impl_->Tr(L"已关闭：无限专注 (F3)", L"Disabled: Infinite Focus (F3)"));
    impl_->WakeWorker();
}

void TrainerEngine::SetInvincible(bool enabled) {
    impl_->invincible.store(enabled);
    impl_->PublishActionFeedback(
        true,
        enabled ? impl_->Tr(L"已开启：无敌防死 (F4)", L"Enabled: Invincible (F4)")
                : impl_->Tr(L"已关闭：无敌防死 (F4)", L"Disabled: Invincible (F4)"));
    impl_->WakeWorker();
}

void TrainerEngine::SetInvisible(bool enabled) {
    impl_->invisible.store(enabled);
    impl_->PublishActionFeedback(
        true,
        enabled ? impl_->Tr(L"已开启：隐身模式 (F5)", L"Enabled: Invisibility (F5)")
                : impl_->Tr(L"已关闭：隐身模式 (F5)", L"Disabled: Invisibility (F5)"));
    impl_->WakeWorker();
}

bool TrainerEngine::RequestSetLevel(int32_t level) {
    if (!impl_->running.load()) {
        return false;
    }
    const int32_t clamped = std::clamp(level, kMinLevel, kMaxLevel);
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::SetLevel;
    cmd.level = clamped;
    impl_->EnqueueCommand(std::move(cmd));
    return true;
}

bool TrainerEngine::RequestSetClassInsight(int32_t classId, int32_t currentPoints, bool setDiscovered) {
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
    impl_->EnqueueCommand(std::move(cmd));
    return true;
}

bool TrainerEngine::RequestAddClassInsight(int32_t classId, int32_t delta) {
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
    impl_->EnqueueCommand(std::move(cmd));
    return true;
}

bool TrainerEngine::RequestAddAllClassesInsight(int32_t delta) {
    return RequestAddClassesInsight(
        kPlayableOpenBetaClassIds,
        std::size(kPlayableOpenBetaClassIds),
        delta);
}

bool TrainerEngine::RequestAddClassesInsight(const int32_t* classIds, size_t count, int32_t delta) {
    if (!impl_->running.load() || classIds == nullptr || count == 0) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::AddClassesInsight;
    cmd.value = delta;
    cmd.classIds.assign(classIds, classIds + count);
    impl_->EnqueueCommand(std::move(cmd));
    return true;
}

bool TrainerEngine::RequestUnlockAllClasses() {
    return RequestUnlockClasses(
        kPlayableOpenBetaClassIds,
        std::size(kPlayableOpenBetaClassIds));
}

bool TrainerEngine::RequestUnlockClasses(const int32_t* classIds, size_t count) {
    if (!impl_->running.load() || classIds == nullptr || count == 0) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::UnlockClasses;
    cmd.classIds.assign(classIds, classIds + count);
    impl_->EnqueueCommand(std::move(cmd));
    return true;
}

bool TrainerEngine::RequestTransformBagItem(const TransformItemRequest& req) {
    if (!impl_->running.load() || !req.itemRef.Valid() || req.targetGuid == 0) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::TransformBagItem;
    cmd.transformReq = req;
    impl_->EnqueueCommand(std::move(cmd));
    return true;
}

bool TrainerEngine::RequestEditBagItemStats(const EditItemStatsRequest& req) {
    if (!impl_->running.load() || !req.itemRef.Valid()) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::EditBagItemStats;
    cmd.statsReq = req;
    impl_->EnqueueCommand(std::move(cmd));
    return true;
}

bool TrainerEngine::RequestSetBagItemAffixes(const EditItemAffixesRequest& req) {
    if (!impl_->running.load() || !req.itemRef.Valid()) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::SetBagItemAffixes;
    cmd.affixesReq = req;
    impl_->EnqueueCommand(std::move(cmd));
    return true;
}

bool TrainerEngine::RequestSetGold(int32_t gold) {
    if (!impl_->running.load()) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::SetGold;
    cmd.value = std::clamp(gold, 0, kMaxCurrency);
    impl_->EnqueueCommand(std::move(cmd));
    return true;
}

bool TrainerEngine::RequestSetCrucibleCurrency(int32_t amount) {
    if (!impl_->running.load()) {
        return false;
    }
    TrainerCommand cmd{};
    cmd.type = TrainerCommand::Type::SetCrucibleCurrency;
    cmd.value = std::clamp(amount, 0, kMaxCurrency);
    impl_->EnqueueCommand(std::move(cmd));
    return true;
}

void TrainerEngine::RequestRefreshBag() {
    impl_->forceBagRefresh.store(true);
    impl_->WakeWorker();
}

} // namespace nrfw
