# No Rest for the Wicked (Open Beta) — External Item/Equipment Spawner & Affix Editor Memory Spec

> **Status**: Verified read-only against live `NoRestForTheWicked.exe` (**Build `27503322` / BuildID `36823` / SVN `184862`**, Unity 6, IL2CPP metadata v39, Photon Quantum Open Beta) and `GameAssembly.dll` (`moon.quantum.forsaken.dll` = `43,700` methods).
> **Scope**: Pure external Windows `.exe` (`OpenProcess` + `ReadProcessMemory` / `WriteProcessMemory`, **zero DLL injection into game folder**, **zero game-folder modifications**). Native item spawning / gold mutations use a clean W^X (`PAGE_READWRITE -> PAGE_EXECUTE_READ`) vtable bridge (`SimBridge v3`) on `CommandProcessingSystem.Update`, restored cleanly on exit.
> **Prerequisite**: Reuses the `ViewFrame -> SessionHost -> BaseSession -> MoonQuantumGame -> CachedFrames (Verified + Predicted)` and Quantum ECS sparse-set lookup specified in [quantum-memory-spec.md](quantum-memory-spec.md).

---

## 1. Pure-External Feasibility Verdict & Recommended Architecture

### 1.1 What Works Cleanly (Pure External, Zero Heap Corruption Risk)

| Capability | Feasibility | Mechanism |
|---|---|---|
| **Live Bag & Equipment Inspector** | **100% Supported** | Read `Hero`'s `InventoryComponent` (`id=112`) -> `InventoryRef` -> `Frame.m_sharedPredictedData` -> `InventoryStorage` -> `InventoryItem[0..count-1]` (stride `0x1B8`). Cross-reference equipped slots via `EquipmentComponent` (`id=84`, `_EquipmentItems_[36]`). |
| **In-Place Item / Equipment Spawner (Transform Selected Bag Slot)** | **100% Supported** | Overwrite `ItemComponent.ItemData` (`int64_t AssetGuid`) on an existing bag slot in **both** Verified & Predicted frames, plus update `WeaponComponent.ArmamentIdx` (for weapons, dynamically resolved from `ArmamentSystem`), `Rarity`, `Level`, `m_count`, `Durability`, and `Nullable<T>` flags. |
| **Full Affix (Enchantment) Search & Editor** | **100% Supported** | Edit `ItemEnchantmentComponent` (`InventoryItem + 0x118`): add/replace/remove up to 6 enchantments (`m_enchantments[0..5]`, `m_count`), set `ExaltStacks` (`0..3`), `Level` (`1..10`), `m_facet`, `m_extraGemSlots`, and up to 4 socketed gems (`m_gemEnchantments[0..3]`). Resolve `AssetGuid <-> uint16_t SmallRefId` dynamically at runtime via `SmallAssetRefStorage` (zero hardcoded IDs!). |
| **Instant Live Stats Recalculation** | **100% Supported** | Push the modified `ItemRef` into `_globals_.ItemsPendingStatsUpdate` (`QList<ItemRef>` in `BlockBasedHeap`, which has **256 pre-allocated slots** on both frames!), bump `Inventory` dirty version (`invPtr + 0x04`), and set `StatsComponent.m_updateRequested = 1` on Hero if equipped. `ItemStatsSystem::Update` recalculates `ItemStatsComponent` & Hero stats on the very next Quantum tick. |
| **Stack Count / Level / Rarity / Durability Editing** | **100% Supported** | Direct writes to `ItemComponent` (`m_count`, `Level`, `CreationLevel`, `Rarity`) and `DurabilityComponent` (`m_durability`, `m_maxDurability`). |
| **Gold & Crucible Currency Editing (Bonus)** | **100% Supported** | Direct `int32_t` writes on Hero's `HeroInventoryComponent` (`id=96`): `CrucibleCurrency` (`+0x10`), `Gold` (`+0x14`). |

### 1.2 Hard External Limitations (Explicit Caveats & Safe Workarounds)

1. **Empty-slot item spawning uses the W^X `SimBridge v3` vtable bridge (`InventoryAPI::CreateInto`)**:
   - Direct external `WriteProcessMemory` cannot invoke Quantum's internal `InventoryStorage::AddItem` allocator (`0x00ABEEE0`). Instead, `TrainerEngine` installs a 4 KB `PAGE_EXECUTE_READ` stub + 4 KB `PAGE_READWRITE` mailbox (`kSimBridgeVersion = 7`) on `CommandProcessingSystem.Update`'s vtable slot (restored cleanly on exit).
   - Inside the game's verified tick, the stub acquires an atomic `lock cmpxchg` claim on `inHookCount`, validates `cancelled`, `Frame::Exists(heroEntity)`, `HeroItemData` type hierarchy, `AssetObject.Guid`, and clamps `count` + `CreateItemParameters.Rarity` before calling `InventoryAPI::CreateInto` (`0x180DCB2F4`), `AddGold` (`0x1839DF4D0`), or `RemoveGold` (`0x1839E2714`).
   - Solo uses `TransferFallback::DropBag` (1). In [co-op](multiplayer.md) the request uses `AllOrNothing` (3) and `SkipDistributedLoot` (0x02). It must target the local actor. A complete transfer, no ground bag and the matching quantity increase in the same verified personal inventory are required for confirmation. Incomplete responses are never resubmitted automatically.
   - Bind edits to the originating world revision, item handle and expected asset GUID. Match each frame independently by handle. Compare transfer markers, equipment status and layout before applying the requested fields. Read those fields back in both local frames before reporting success.
   - **In-Place Slot Transformation** remains available as an instant editing path alongside native spawning.
2. **Build `27503322` (`36823`) Rarity / Potential Pool Safety Caps**:
   - **Unique items (`IsUnique == true`)**: Never override rarity (`maxSafeForcedRarity = -1`); keep `Rarity == 3`.
   - **Pipes (`WeaponType == 39`, `0x4000`)**: `IsGemEligibleOffhand` (`0x180A0C9B4`) returns `true`, so `CanUsePotential` is `true`, **but NO `EnchantableItemType` bit maps to `0x4000`** (`T0=0, T1=0, T2=0`). Calling `RollPotential` (`0x180A5FB84`) with `Rarity != 0` asserts and executes **`int 3` at `0x1817F8318`**. Pipes are clamped to **White ONLY (`0`)** in both `MaxSafeForcedRarity` and `BuildSimBridgeStub`!
   - **Rings (`TrinketType != 0`, `T0=4, T1=0, T2=0`) & Quivers (`QuiverType != 0`, `T0=15, T1=0, T2=0`)**: Empty Type 1/2 pools — clamp forced rarity to **Magic max (`1`)**.
   - **Non-Potential offhands (`lights` `W=33`, `orbs` `W=32`, `hooks`, `plagueWhip`, `trinkets` `W=41`)**: `usesPotential = false`, `maxSafeForcedRarity = -1` (stub clamps any forced non-zero rarity to `0`).
   - **Tomes (`W=38`, `T0=18, T1=413, T2=1`) & Bowguns (`W=40`, `IsRanged` @ `0x180A621C8`, `T0=16, T1=413, T2=1`)**: Safe up to **Plagued (`2`)**.
   - **Tools (`ToolType != 0`)**: `ItemTypeExtensions::IsEquipmentPiece` (`0x180A0E27C`) returns `true`, so Tools initialize with `HasStats = 1` and `HasDurability = 1` (`HasEnchantment = 0, HasWeapon = 0`).
3. **`ExecuteCheatPlayerCommand` (`0x00A5C140`) is stripped in Release builds.**
   - Disassembly confirms `0x00A5C140` is a shared empty stub (`ret` / `c2 00 00`). There is no hidden cheat command to invoke.
3. **Cross-Category Transform Caution (Equipped Slots & Component Flags)**:
   - **Same-category transform** (Weapon -> Weapon, Armor -> Armor of same slot, Ring -> Ring, Consumable/Material -> Consumable/Material) is the safest path because all `Nullable<T>` flags and equipment slot compatibility already match.
   - **Cross-category transform** (e.g. transforming a Food/Material slot into a Weapon or Armor) works **only on UNEQUIPPED bag slots** and requires initializing the target category's `Nullable<T>` headers (`HasValue`, `Durability`, `ItemEnchantmentComponent`, `WeaponComponent` + `ArmamentIdx`). **Never transform a currently equipped item into a different equipment slot type** — `@ui` should block or warn if the selected slot is currently equipped and the target category differs.
4. **Bag Icon / Tooltip UI Refresh**:
   - Quantum simulation and item stats recalculate immediately on the next tick. If the player currently has the inventory screen open while transforming an item's `ItemData` GUID, closing and reopening the bag (or hovering/moving the item) forces Unity's UI presenter to re-read the updated icon and tooltip.

---

## 2. Live-Verified Memory Architecture & Pointer Chains

> **CRITICAL**: Open Beta does **NOT** store inventory items as individual Quantum ECS entities. All items live inline inside `Frame.m_sharedPredictedData` (`InventoryStorage`), and **BOTH `Verified` (`fVer`) and `Predicted` (`fPred`) frames maintain separate `SharedPredictedData` and `InventoryItem[]` buffers**. Every write **MUST** be applied to **both** frames (or `fVer` then `fPred` in rapid succession).

### 2.1 Hero Inventory Components (via ECS `get_comp(frame, heroRef, compId)`)

All component IDs verified on the live Open Beta build (can also be resolved dynamically by `ComponentTypeId` name as in [quantum-memory-spec.md](quantum-memory-spec.md)):

| Component | `ComponentTypeId` | Unboxed Size | Key Fields (Offsets from unboxed component ptr) |
|---|---|---|---|
| `Quantum.InventoryComponent` | **`112`** | `0x24` | `+0x18`: `InventoryRef { uint32_t Index; uint32_t Version; }` *(Note: `InventoryAPI::GetInventoryEntity` checks `Has<InventoryComponent>` on Hero first and uses Hero directly — `InventoryOwnerComponent` `id=114` on Hero has `InventoryEntity=(0,0)`!)* |
| `Quantum.HeroInventoryComponent` | **`96`** | `0x18` | `+0x00`: `EntityRef HiddenInventory` (`8B`), `+0x08`: `EntityRef Owner` (`8B`), `+0x10`: `int32_t CrucibleCurrency`, `+0x14`: `int32_t Gold` |
| `Quantum.EquipmentComponent` | **`84`** | `0x160` | `+0x18`: `ItemRef _EquipmentItems_[36]` (`36 * 8 = 0x120` bytes, `0x18..0x137`), `+0x13C`: `int32_t CurrentLeftHandItemIndex`, `+0x140`: `int32_t CurrentRightHandItemIndex` |
| `Quantum.StatsComponent` | **`196`** *(verify via Phase 1 spec)* | — | `m_updateRequested` (`uint8_t`, set to `1` to force Hero stat refresh when editing an equipped item) |

### 2.2 Frame -> `Inventory` -> `InventoryItem[]` Pointer Chain

Run this independently for **both** `fVer` and `fPred`:

```text
1. invComp    = get_comp(frame, heroEntityRef, 112 /* InventoryComponent */)
2. invRef     = Read<InventoryRef>(invComp + 0x18)          // { uint32_t Index; uint32_t Version; }
                                                            // Live example: Index=88, Version=1
3. sharedPred = ReadPtr(frame + 0x1B0)                      // Frame.m_sharedPredictedData
   // sharedPred + 0x10 = SharedData<InventoryStorage> version (uint32_t)
4. invList    = ReadPtr(sharedPred + 0x18)                  // InventoryStorage.m_inventories (InventoryStableList*)
   // sharedPred + 0x20 = InventoryStorage.m_itemHandles (NativeList<ItemHandle>)
5. entriesArr = ReadPtr(invList + 0x10)                     // Il2CppArray* (header 0x20, elem stride 0x20)
   arrLen     = ReadU64(entriesArr + 0x18)                  // Bounds check: invRef.Index < arrLen
6. entryPtr   = entriesArr + 0x20 + (size_t)invRef.Index * 0x20
7. hdr        = ReadU64(entryPtr + 0x00)                    // Validity check: hdr == (uint64_t)invRef.Version * 2ULL
8. invPtr     = entryPtr + 0x08                             // Quantum.Inventory struct (0x18 bytes):
     invPtr + 0x00 : uint32_t flags / padding
     invPtr + 0x04 : uint32_t versionDirty                  // Dirty/version counter (modified by 0x90CE30)
     invPtr + 0x08 : uintptr_t itemsPtr                     // Native InventoryItem* array!
     invPtr + 0x10 : int32_t   count                        // Active item count (live: 64)
     invPtr + 0x14 : int32_t   capacity                     // Allocated capacity (live: 64)
9. itemAddr(i)= itemsPtr + (size_t)i * 0x1B8                // For i in [0, count)
```

> **Equipped Slot Detection**: An item at `itemAddr(i)` has `ItemRef` at `+0x004` (`{ int32_t m_handleIndex; int32_t m_handleVersion; }`). Compare it against all 36 entries in `EquipmentComponent._EquipmentItems_[0..35]` (`equipComp + 0x18 + slot * 8`) to tag which bag items are currently equipped and in which equipment slot!

---

## 3. Exact `InventoryItem` Struct Layout (Stride `0x1B8` = 440 Bytes)

Every slot in `itemsPtr[0..count-1]` is a packed `0x1B8`-byte struct (`Quantum.InventoryItem`):

| Offset | Size | C++ Type | Field | Notes |
|---|---|---|---|---|
| `+0x000` | `1` | `uint8_t` | `IsPendingDestruction` | **Skip slot if `!= 0`**. |
| `+0x004` | `8` | `ItemRef` | `ItemRef` | `{ int32_t m_handleIndex; int32_t m_handleVersion; }` — **DO NOT MODIFY**. Used for equipment matching & `ItemsPendingStatsUpdate`. |
| `+0x010` | `0x18` | `ItemComponent` | `ItemDesc.Item` | Core item identity, level, rarity, stack count (see §3.1). |
| `+0x028` | `0xE0` | `Nullable<ItemStatsComponent>` | `ItemDesc.Stats` | `+0x028`: `uint8_t HasValue` (`0` or `1`); `+0x02C`: `ItemStatsComponent` (`0xDC` bytes, computed by `ItemStatsSystem`). |
| `+0x108` | `0x0C` | `Nullable<DurabilityComponent>` | `ItemDesc.Durability` | `+0x108`: `uint8_t HasValue`; `+0x10C`: `int32_t m_durability`; `+0x110`: `int32_t m_maxDurability`. |
| `+0x114` | `0x60` | `Nullable<ItemEnchantmentComponent>` | `ItemDesc.Enchantment` | `+0x114`: `uint8_t HasValue`; `+0x118`: `ItemEnchantmentComponent` (`0x5C` bytes, see §3.2). |
| `+0x174` | `0x2C` | `Nullable<WeaponComponent>` | `ItemDesc.Weapon` | `+0x174`: `uint8_t HasValue`; `+0x178`: `WeaponComponent` (`0x28` bytes, see §3.3). |
| `+0x1A0` | `0x18` | `Nullable<InventoryItemComponent>` | `ItemDesc.Inventory` | `+0x1A0`: `uint8_t HasValue`; `+0x1A4`: `EntityRef Owner`; `+0x1AC`: `int64_t LastInventoryChangeTime` (`FP`). **Preserve as-is**. |

### 3.1 `ItemComponent` (`InventoryItem + 0x010`, Size `0x18`)

| Rel Offset | Abs Offset | Type | Field | Valid Values / Notes |
|---|---|---|---|---|
| `+0x00` | `+0x010` | `uint8_t` | `CreationLevel` | Item base drop level (`1..40`). |
| `+0x01` | `+0x011` | `uint8_t` | `Level` | Current upgraded item level (`1..40`, displayed in-game). |
| `+0x02` | `+0x012` | `uint8_t` | `Rarity` | `0` = Common (白/White), `1` = Magic (蓝/Blue), `2` = Plagued (紫/Purple), `3` = Unique (金/Gold). |
| `+0x04` | `+0x014` | `int32_t` | `Seed` | Deterministic roll seed (affects stat interval rolls inside `ItemStatsSystem`). |
| `+0x08` | `+0x018` | `uint32_t` | `IsNew` | Non-zero shows "new item" highlight dot in bag. |
| `+0x0C` | `+0x01C` | `uint16_t` | `m_count` | Stack count (`1` for gear; `1..99`+ for consumables/materials/gems). |
| `+0x10` | `+0x020` | `int64_t` | `ItemData` | **Quantum `AssetGuid`** (`int64_t`) matching `open beta/diff/items.tsv` `guid` column! |

### 3.2 `ItemEnchantmentComponent` (`InventoryItem + 0x118`, Size `0x5C`)

Valid when `*(uint8_t*)(itemAddr + 0x114) != 0`:

| Rel Offset | Abs Offset | Size | Type | Field | Notes |
|---|---|---|---|---|---|
| `+0x00` | `+0x118` | `4` | `int32_t` | `m_reRollCount` | Number of Ember rerolls performed. |
| `+0x04` | `+0x11C` | `4` | `int32_t` | `m_potential.StoredPoints` | `Quantum.PotentialData` (Build `36823`, serialized as `int32` @ `0x183ABE7F8`; natural curve `0.5..30` mainhand, `0.25..15` offhand, `FusionPointCost = 2`). Trainer clamp: `0..999`. |
| `+0x08` | `+0x120` | `1` | `uint8_t` | `m_potential.FusionLinkCount` | Active fusion links (`0..2`, `FusionLinksMax = 2`). Valid **only** when `CanUsePotential && Rarity == 0 && !IsPotentialOffhand` (`0x1839D48CC`) and `GemSlotCount >= FusionLinkCount * 2`. |
| `+0x09` | `+0x121` | `1` | `uint8_t` | `m_potential.GemSlotCount` | Authoritative gem socket count for non-Unique Potential gear (`GetGemSlotCount` @ `0x180A0AD84`): **`1..4`** on White (`WhiteGemSlotsMax = 4`), **`0..3`** on Blue/Purple (`EnchantedGemSlotsMax = 3`). Invariant (`ConvertPotentialRarity` @ `0x1839D629C`): **`nonPurpleAffixCount + GemSlotCount <= 4`** (`EnchantmentsMax = 4`; `GetPotentialEnchantmentCount` @ `0x1839D7BDC` skips `Type == 1` & `Type == 2`, so Purple gear allows up to `4 regular + 2 purple = 6`). Also enforce `m_gemCount <= GemSlotCount`. |
| `+0x0A` | `+0x122` | `2` | `uint8_t[2]` | `pad` | Padding (`ClearPotentialGemState` @ `0x1839D6248` clears `+0x08..+0x09` and `+0x57..+0x58`). |
| `+0x0C` | `+0x124` | `0x24` (`36B`) | `Enchantment[6]` | `m_enchantments` | Up to **6** affixes, **6 bytes each** (see below). |
| `+0x30` | `+0x148` | `0x20` (`32B`) | `GemEnchantment[4]` | `m_gemEnchantments` | Up to **4** socketed gems, **8 bytes each** (see below). |
| `+0x50` | `+0x168` | `6` | `Enchantment` | `m_facet` | Item Facet enchantment (6 bytes; `m_data == 0` means none). |
| `+0x56` | `+0x16E` | `1` | `uint8_t` | `m_count` | Active count of `m_enchantments` (`0..6`). **Must stay in sync with populated entries!** |
| `+0x57` | `+0x16F` | `1` | `uint8_t` | `m_gemCount` | Active count of `m_gemEnchantments` (`0..4`). Must stay `<= GemSlotCount` on Potential gear. |
| `+0x58` | `+0x170` | `1` | `uint8_t` | `m_extraGemSlots` | Bonus gem slots (`0..3`) — **strictly for non-Potential / Unique gear** (`CanUsePotential == false`). |

#### `Enchantment` (Packed **6 bytes**, `#pragma pack(push, 1)`)

| Offset | Type | Field | Notes |
|---|---|---|---|
| `+0x00` | `int16_t` | `ExaltStacks` | Exaltation tier (`0..3`; `3` = max exalted!). |
| `+0x02` | `int16_t` | `Level` | Roll quality tier (live max observed: `10`, e.g. `1..10`). |
| `+0x04` | `uint16_t` | `m_data` | **`SmallRefEnchantmentData`** — 1-based index into `SmallAssetRefStorage.m_storageEnchantmentData` (`0` = empty/null). |

#### `GemEnchantment` (Packed **8 bytes**)

| Offset | Type | Field | Notes |
|---|---|---|---|
| `+0x00` | `Enchantment` (`6B`) | `Enchantment` | The enchantment granted by the socketed gem. |
| `+0x06` | `uint16_t` | `m_gem` | **`SmallRefEnchantGemItemData`** — 1-based index into `SmallAssetRefStorage.m_storageEnchantGemItemData`. |

### 3.3 `WeaponComponent` (`InventoryItem + 0x178`, Size `0x28`)

Valid when `*(uint8_t*)(itemAddr + 0x174) != 0` (Weapons & Shields):

| Rel Offset | Abs Offset | Size | Type | Field | Notes |
|---|---|---|---|---|---|
| `+0x00` | `+0x178` | `0x20` (`32B`) | `RuneSlot[8]` | `RuneSlots` | 8 slots × 4 bytes (`+0x00 uint16_t RuneSmallRefId`, `+0x02 uint8_t Flags` where bit `0x02` = Unlocked, `+0x03 uint8_t pad`). |
| `+0x20` | `+0x198` | `4` | `int32_t` | `ArmamentIdx` | **CRITICAL FOR WEAPONS**: `RuntimeArmamentRef` index (`1..252`) resolved dynamically from `ArmamentSystem` (§4.2)! |

---

## 4. Dynamic Runtime Lookup Tables (Zero Hardcoding!)

Never hardcode `SmallRefId` indices or `ArmamentIdx` values — they can shift across game patches. Read both tables directly from live memory once per game attach/world load!

### 4.1 `SmallAssetRefStorage` (`uint16_t SmallRefId <-> int64_t AssetGuid`)

Covers **all** Enchantments, Gems, and Runes:

```text
MoonQuantumGame (already resolved in Phase 1)
  + 0x288 -> AssetResolver (RuntimeAssetResolutionContext*)
    + 0x50 -> SmallAssetRefStorage* (<SmallAssetRefs>k__BackingField)
      + 0x10 -> EnchantGemItemData[]  (Il2CppArray*, live len = 64,   valid indices 1..63)
      + 0x18 -> EnchantmentData[]     (Il2CppArray*, live len = 1011, valid indices 1..1010)
      + 0x20 -> HeroRuneData[]        (Il2CppArray*, live len = 540,  valid indices 1..539)
```

For any of the three arrays (`arrPtr`):
- `uint64_t len = ReadU64(arrPtr + 0x18);`
- For `uint16_t id = 1; id < len; ++id`:
  - `uintptr_t assetPtr = ReadPtr(arrPtr + 0x20 + (size_t)id * 8);`
  - If `!assetPtr`, skip.
  - `int64_t guid = ReadI64(assetPtr + 0x18);` *(verified: `AssetObject.Guid.Value` at `+0x18` for Gems, Enchantments, and Runes! For Enchantments, `uint16_t sid = ReadU16(assetPtr + 0x58)` also equals `id`.)*
  - Populate two maps: `idToGuid[id] = guid` and `guidToId[guid] = id`.

*(Fallback path if `game + 0x288` ever shifts: `Frame + 0x30 (_context) -> +0xF0 (_resourceManager) -> +0x50 (<SmallAssetRefs>k__BackingField)`.)*

### 4.2 `ArmamentSystem` (`int64_t WeaponGuid -> int32_t ArmamentIdx`)

Verified from `Quantum.ArmamentAPI::TryGetArmamentRef` (`0x039FF418`) and `Quantum.ArmamentSystem::TryGetArmamentRef` (`0x00E5659C`):

```text
Frame (fVer)
  + 0x238 -> ArmamentSystem*
    + 0x50 -> Dictionary<AssetRef<WeaponStaticData>, RuntimeArmamentRef>*
      + 0x18 -> Entry[] _entries (Il2CppArray*, elem stride = 0x18)
      + 0x20 -> int32_t _count   (live: 252)
```

Each `_entries[i]` (`i` in `[0, _count)`) at `entriesPtr + 0x20 + (size_t)i * 0x18` has layout:

```cpp
struct ArmamentDictEntry {
    int32_t hashCode;   // +0x00 (< 0 if free/unused; skip if hashCode < 0)
    int32_t next;       // +0x04
    int64_t weaponGuid; // +0x08 (AssetRef<WeaponStaticData> GUID)
    int32_t armamentIdx;// +0x10 (RuntimeArmamentRef to write into WeaponComponent.ArmamentIdx!)
    int32_t pad;        // +0x14
}; // sizeof == 0x18
```

- **Live verification**: Entry `[239]` mapped `weaponGuid = 565551180463263339` (凄惨之劫 / Scythe of Wretches) -> `armamentIdx = 240` (`0xF0`), matching the live `WeaponComponent.ArmamentIdx` (`0xF0`) in Hero's equipped slot `[32]`!

---

## 5. Instant Live Recalculation: `BlockBasedHeap` & `_globals_.ItemsPendingStatsUpdate`

Verified from `Quantum.ItemStatsSystem::Update` (`0x00E15B18`), `0x00969500`, and `0x00C1A3A0`.

### 5.1 Resolving Quantum `QPtr` (`uint32_t`) via `BlockBasedHeap`

Open Beta uses `Quantum.Allocator.BlockBasedHeap` (paged 2 MiB blocks):

```cpp
uintptr_t ResolveBlockHeapPtr(uintptr_t frame, uint32_t qptr) {
    if (!frame || !qptr) return 0;
    uintptr_t frameHeap  = ReadPtr(frame + 0x58);      // Frame._frameHeap
    uintptr_t heap       = ReadPtr(frameHeap + 0x10);  // BlockBasedHeap*
    uintptr_t blocksList = ReadPtr(heap + 0x10);       // NativeList<void*>*
    uint32_t  blockSize  = ReadU32(heap + 0x38);       // Live: 0x200000 (2 MiB)
    uint32_t  blockShift = ReadU32(heap + 0x44);       // Live: 21
    if (!blockSize || !blocksList) return 0;

    uintptr_t listData   = ReadPtr(blocksList + 0x00);
    int32_t   listCount  = ReadI32(blocksList + 0x08);
    int32_t   listStride = ReadI32(blocksList + 0x0C);

    int32_t  blockIdx   = static_cast<int32_t>(qptr) >> static_cast<int32_t>(blockShift);
    uint32_t offInBlock = qptr & (blockSize - 1);
    if (blockIdx < 0 || blockIdx >= listCount) return 0;

    uintptr_t blockBase = ReadPtr(listData + static_cast<size_t>(blockIdx) * static_cast<size_t>(listStride));
    return blockBase ? (blockBase + offInBlock) : 0;
}
```

### 5.2 Pushing `ItemRef` into `_globals_.ItemsPendingStatsUpdate`

On **each** frame (`fVer` and `fPred`):

```text
1. globals   = ReadPtr(frame + 0x368)                  // Frame._globals
2. qlistPtr  = ReadU32(globals + 0xB88)                // _globals_.ItemsPendingStatsUpdate (QListPtr<ItemRef>)
3. hdrAddr   = ResolveBlockHeapPtr(frame, qlistPtr)
   // QListHeader (16 bytes) at hdrAddr:
   //   +0x00: int32_t  Count       (live: 0)
   //   +0x04: int32_t  Capacity    (live: 256 -- pre-allocated!)
   //   +0x08: int32_t  ElementSize (live: 8 == sizeof(ItemRef))
   //   +0x0C: uint32_t ItemsPtr    (live: 0x12000)
4. Verify: elemSize == 8 && count >= 0 && count < capacity && itemsPtr != 0
5. itemsAddr = ResolveBlockHeapPtr(frame, itemsPtr)
6. Write<ItemRef>(itemsAddr + (size_t)count * 8, itemRef)
7. Write<int32_t>(hdrAddr + 0x00, count + 1)
```

On the very next simulation tick, `Quantum.ItemStatsSystem::Update` (`0x00E15B18`) drains `ItemsPendingStatsUpdate`, calls `UpdateItemStats` on our `ItemRef` (recomputing all base damage/armor/requirements and enchantment modifiers into `ItemStatsComponent`), fires `OnItemStatsUpdated`, and resets `Count = 0`.

### 5.3 Inventory Dirty Version Bump (`0x0090CE30`)

`InventoryStorage::GetInventoryWriteInternal` (`0x00ABF280`) calls `0x0090CE30` on `invPtr + 0x04`:
- On **Verified** frame (`fVer`): `WriteU32(invPtr + 0x04, ReadU32(invPtr + 0x04) + 1);`
- On **Predicted** frame (`fPred`): `WriteU32(invPtr + 0x04, ReadU32(invPtr + 0x04) | 0x80000000u);`

---

## 6. Safe External Write Protocols (For `@engine`)

Always re-resolve the item's `itemAddr` on **both** `fVer` and `fPred` (matching by `ItemRef` `{m_handleIndex, m_handleVersion}` — **never assume identical array indices** if items were just moved; match by `ItemRef`!), apply the same edits to both frames, and finish with Protocol C.

### Protocol A: Transform Selected Bag Slot into Target Item (`targetGuid`, `targetCategory`)

1. **Safety Checks**:
   - Reject if `IsPendingDestruction != 0`.
   - Check if `itemRef` is present in `EquipmentComponent._EquipmentItems_[0..35]`. If equipped and `targetCategory != currentCategory`, return an error telling the user to unequip the slot first (or pick an unequipped bag slot).
2. **Core Identity (`ItemComponent` at `+0x010`)**:
   - Write `ItemData` (`+0x020`) = `targetGuid`.
   - Set `Level` (`+0x011`) and `CreationLevel` (`+0x010`) (e.g., preserve existing level for gear, or default to Hero level / `target.dropLevel` clamped to `1..40`).
   - Set `Rarity` (`+0x012`): `0` for consumables/materials/gems/runes; user-selected (`0..3`) for equipment (`3` for Uniques).
   - Set `m_count` (`+0x01C`): `1` for equipment (weapons/armor/rings/tools); user-selected (`1..99`) for stackables.
   - Set `IsNew` (`+0x018`) = `1`.
3. **Category-Specific `Nullable<T>` Initialization**:
   - **Weapons (`WeaponStaticDataAsset`, `Offhand...` if in `ArmamentSystem`)**:
     - Lookup `armIdx` in `ArmamentSystem` map (§4.2). Abort if missing for a `WeaponStaticDataAsset`!
     - `HasStats` (`+0x028`) = `1`.
     - `HasDurability` (`+0x108`) = `1`; if previously `0`, set `m_durability = 100`, `m_maxDurability = 100`.
     - `HasEnchantment` (`+0x114`) = `1`; if previously `0`, zero `ItemEnchantmentComponent` (`+0x118`, `0x5C` bytes).
     - `HasWeapon` (`+0x174`) = `1`; if previously `0`, zero `WeaponComponent` (`+0x178`, `0x28` bytes) and unlock base rune slots if desired (`Flags |= 0x02`). Always write `ArmamentIdx` (`+0x198`) = `armIdx`!
   - **Armor (`Helm`, `Body`, `Gloves`, `Pants`) & Rings (`RingItemDataAsset`)**:
     - `HasStats` (`+0x028`) = `1`.
     - `HasDurability` (`+0x108`) = `1` for armor (if previously `0`, set `100/100`), `0` for rings.
     - `HasEnchantment` (`+0x114`) = `1`; if previously `0`, zero `ItemEnchantmentComponent`.
     - `HasWeapon` (`+0x174`) = `0`.
   - **Consumables / Food / Materials / Gems / Runes / Recipes / Housing**:
     - `HasStats` (`+0x028`) = `0`, `HasDurability` (`+0x108`) = `0`, `HasEnchantment` (`+0x114`) = `0`, `HasWeapon` (`+0x174`) = `0`.
4. **Finalize**: Run Protocol C.

### Protocol B: Edit Affixes (Enchantments), Level, Rarity, Exalt, Gems, Stack Count

1. **Affixes (`ItemEnchantmentComponent` at `+0x118`)**:
   - Ensure `HasEnchantment` (`+0x114`) == `1` (only for enchantable gear: Weapons, Shields, Armor, Rings).
   - For each desired affix `k` (`0 <= k < newCount`, max `6`):
     - Resolve `uint16_t smallRefId = smallRefs.enchGuidToId[affixGuid]`. Skip/error if `0`.
     - Write `Enchantment { int16_t exaltStacks (0..3), int16_t level (1..10), uint16_t smallRefId }` to `+0x124 + k * 6`.
   - Zero unused slots `k` in `[newCount, 6)`.
   - Write `m_count` (`+0x16E`) = `(uint8_t)newCount`.
   - Optional: auto-upgrade `Rarity` (`+0x012`) to at least `1` (Blue) if `newCount >= 1` and `Rarity == 0` (so the game displays the enchantments on the item!).
2. **Gems / Facet / Extra Gem Slots**:
   - `m_extraGemSlots` (`+0x170`): `0..3`.
   - `m_gemEnchantments[0..3]` (`+0x148`, 8B each) + `m_gemCount` (`+0x16F`): resolve `m_gem` via `smallRefs.gemGuidToId[gemGuid]` and `Enchantment.m_data` via `smallRefs.enchGuidToId[enchGuid]`.
   - `m_facet` (`+0x168`, 6B): resolve via `smallRefs.enchGuidToId[facetGuid]` (`0` to clear).
3. **Level / Rarity / Durability / Stack**:
   - Write `Level` (`+0x011`), `Rarity` (`+0x012`), `m_count` (`+0x01C`), `m_durability` (`+0x10C`) / `m_maxDurability` (`+0x110`).
4. **Finalize**: Run Protocol C.

### Protocol C: Trigger Live Stats Recalculation & Inventory Dirty Sync

1. On **both** `fVer` and `fPred`:
   - Push `itemRef` into `_globals_.ItemsPendingStatsUpdate` (§5.2).
   - Bump `invPtr + 0x04` (`+1` on `fVer`, `|= 0x80000000` on `fPred`, §5.3).
   - If `itemRef` is currently equipped (found in `EquipmentComponent._EquipmentItems_`), write `StatsComponent.m_updateRequested = 1` on Hero entity.

### Protocol D: Edit Gold & Crucible Currency

- Locate `HeroInventoryComponent` (`id=96`) on Hero in **both** `fVer` and `fPred`.
- Write `int32_t` to `+0x14` (`Gold`) or `+0x10` (`CrucibleCurrency`).

---

## 7. Open Beta Catalog Generation Spec (For `@engine` & `@ui`)

To keep `NRFW_OpenBeta_Trainer.exe` a **100% standalone single-file `.exe`** (no external JSON/TSV files required next to the exe), generate a compact C++ header (e.g. `src/catalog_data.hpp`) at build time via a Node.js script (`scripts/gen_catalog.mjs`) reading directly from the repo's Open Beta dataset!

### 7.1 Authoritative Repo Source Files

| Data | Source File | Filtering & Row Counts |
|---|---|---|
| **Items & Equipment** | `open beta/diff/items.tsv` | Keep rows where `state !== '剔除'` and `inDB === 'true'` (**~2,200 live Open Beta items** across 24 asset classes: `WeaponStaticDataAsset` 231, `Helm/Body/Gloves/Pants` 474, `RingItemDataAsset` 29, `HeroRuneDataAsset` 539, `EnchantGemItemDataAsset` 63, `Food/Quick/Throwable/Consumable` 107, `Generic/Material` 269, `Recipe` 225, `Housing` 205, `Tool` 28, etc.). Columns: `guid`, `cls`, `name`, `zh`, `en`, `descZh`, `descEn`, `weaponGroup`, `classZh`, `itemSet`, `dropLevel`. |
| **Enchantments / Affixes** | `open beta/quantum/enchantments.tsv` | Keep rows where `状态 !== '离库'` and `类型 === 'Enchantment'` (**1,010 active enchantments** — matches live `SmallAssetRefStorage` count 1,010 exact!). Columns: `guid` (`c[2]`), `内部名` (`c[3]`), `新等级` (`c[5]`), `新组` (`c[9]`), `新型` (`c[11]`), `特质名` (`c[17]`), `特质说明` (`c[18]`), `路径` (`c[19]`). |
| **Localization (`zh_cn` & `en`)** | `open beta/localization/keys.tsv` | 19,414 rows (`key`, `zh_cn`, `en`, `zh_tw`). |

### 7.2 Enchantment Chinese/English Localization Resolution Order

Live-tested against all 1,010 active enchantments (yields **~800+ exact Chinese descriptions** immediately and clean readable labels for all 1,010):

1. Exact key: `enchantments.<内部名>.Description` in `keys.tsv` (**428 hits**, covers almost all standard gear affixes — strip Unity rich-text tags like `[StatAttack]`, `<b>`, `</b>` for clean display & search).
2. Facet key: `keywords.facets.<内部名>.Name` + `keywords.facets.<内部名>.Description` in `keys.tsv` (**20 hits**).
3. Class Trait columns in `enchantments.tsv`: `特质名` + `特质说明` (**285 hits**).
4. Stem / numbered-variant fallback in `keys.tsv`: strip trailing digits (`name.replace(/\d+$/, '')`) or match the second-to-last `.`-delimited segment case-insensitively (**66+ hits**).
5. Clean fallback for remaining unique/gem/plagued entries: categorize from `路径` (`gems/`, `facets/`, `plaguedTradeoff/`, `unique/`) + human-spaced `内部名` (e.g., `regenFocusInCombat` -> `[Gem] Regen Focus In Combat`).

### 7.3 Recommended Catalog Structs & Search UX

```cpp
enum class ItemCat : uint8_t {
    Weapon = 0, Shield, Helm, Body, Gloves, Pants, Ring,
    Rune, Gem, Food, Consumable, Material, Tool, Recipe, Housing, Other
};

struct CatalogItem {
    int64_t     guid;
    ItemCat     cat;
    uint8_t     dropLevel;
    const char* nameZh;      // UTF-8 Chinese display name (fallback to nameEn/internal)
    const char* nameEn;      // English display name
    const char* subTag;      // e.g. weaponGroup / classZh / itemSet for search!
};

struct CatalogAffix {
    int64_t     guid;        // Resolved at runtime -> uint16_t SmallRefId via SmallAssetRefStorage!
    uint8_t     groupType;   // EnchantmentData.GroupType (from enchantments.tsv 新组)
    uint8_t     enchType;    // EnchantmentData.Type (0=Standard/Gem, 1=Buff, 2=Tradeoff/Curse, 3=Facet, 4=Unique)
    const char* nameZh;      // Clean Chinese stat description (rich-text tags stripped)
    const char* nameEn;      // Clean English stat description / internal name
    const char* internalName;
};
```

- **Search UX ("通过搜索名称或属性词条找到")**:
  - **Item Search**: Case-insensitive substring match across `nameZh`, `nameEn`, `subTag`, and `cat` filter tabs (`全部 / 武器 / 防具 / 戒指 / 符文 / 宝石 / 消耗品 / 材料 / 配方`).
  - **Affix Search**: Case-insensitive substring match across `nameZh`, `nameEn`, and `internalName` (e.g. typing `暴击`, `生命`, `攻击`, `护甲`, `专注`, `移速`, `吸血`, `crit`, `health`, `attack` instantly filters matching affixes!), plus quick category filter (`常规词条 / 负面词条 / 宝石词条 / 独特词条 / 职业特质`).
  - **Bag Search / Filter**: Also allow filtering the player's **live bag slots** by item name OR by any equipped affix's Chinese/English description ("在背包中按名称或词条快速定位某件装备")!

---

## 8. Live Read-Only Verification Proof (PID 23632)

All offsets and pointer chains above were verified read-only against running `NoRestForTheWicked.exe` (`PID=23632`, `GameAssembly.dll=0x7FF822BB0000`):

- **Frames**: `game=0x231623BE540`, `fVer=0x2316448B000`, `fPred=0x23164661A80`.
- **Hero Entity**: `EntityRef(Index=926, Version=0x80000003)` -> `InventoryComponent(id=112)` `InventoryRef(Index=88, Version=1)` -> `HeroInventoryComponent(id=96)` `Gold=53, CrucibleCurrency=0`.
- **Dual-Frame Inventory Arrays**:
  - Verified: `itemsPtr=0x22FBA7CE880`, `count=64`, `capacity=64`, `versionDirty=0xF9`.
  - Predicted: `itemsPtr=0x22FB9911900`, `count=64`, `capacity=64`.
- **Verified Live Inventory Items & Cross-Referenced Affixes**:
  - Bag `[1]` (`EquipSlot[1]`): `guid=2741833470411397153` (**圣城卫士铠甲 / Sacrament Guardian Armor**, `BodyDataAsset`), `Level=40`, `Rarity=1 (Blue)`, `Durability=99/125`, `hasWep=0`, `gems=3`, `m_count=3`:
    - `SmallRefId=339` (`attackIncreased`, `lv=10, ex=3`)
    - `SmallRefId=820` (`maxHealthIncreased`, `lv=10, ex=3`)
    - `SmallRefId=817` (`armorIncreased`, `lv=10, ex=3`)
  - Bag `[32]` (`EquipSlot[9]`): `guid=565551180463263339` (**凄惨之劫 / Scythe of Wretches**, `WeaponStaticDataAsset`), `Level=40`, `Rarity=2 (Purple)`, `Durability=74/100`, `hasWep=1`, **`ArmamentIdx=0xF0 (240)`**, `gems=3`, `m_count=5` (`attackSpeedScalesWithDurability`, `criticalChanceIncreased`, `attackIncreased`, `attackSpeedIncreased`, `itemWeightIncreased`).
  - Bag `[2]` (unequipped): `guid=1105444068888595260` (**蘑菇汤 / Mushroom Soup**, `FoodItemDataAsset`), `Rarity=0`, `m_count=7`, `hasStats=0, hasDur=0, hasEnch=0, hasWep=0`.
- **Dynamic Runtime Lookup Tables**:
  - `SmallAssetRefStorage=0x2316056FF00`: `Gems=64` (`[1..63]`), `Enchantments=1011` (`[1..1010]`), `Runes=540` (`[1..539]`).
  - `ArmamentSystem=0x2316267F540` (`Frame + 0x238 -> +0x50`): `dictCount=252`, entry `[239]` mapped `565551180463263339 -> ArmamentIdx=240 (0xF0)` (exact match!).
- **Live Pending Stats Update Queue (`BlockBasedHeap`)**:
  - `blockSize=0x200000 (shift=21)`, `_globals_.ItemsPendingStatsUpdate` (`globals + 0xB88`, `qlistPtr=0x3360`):
    - Verified `hdr=0x22F8E403360`: `{Count=0, Capacity=256, ElementSize=8, ItemsPtr=0x12000}`
    - Predicted `hdr=0x22F8E803360`: `{Count=0, Capacity=256, ElementSize=8, ItemsPtr=0x12000}`
