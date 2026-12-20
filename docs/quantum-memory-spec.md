# No Rest for the Wicked (Open Beta) — External Quantum & IL2CPP Memory Specification

> **Scope**: Pure external Windows process memory (`OpenProcess` + `ReadProcessMemory` / `WriteProcessMemory`; **zero** DLL injection, **zero** remote threads, **zero** files modified or dropped in the game folder).
> **Target Build**: Live Steam Open Beta install (`<SteamLibrary>\steamapps\common\NoRestForTheWicked`), Unity 6, IL2CPP metadata v39 — **Build `27503322` / BuildID `36823` / SVN `184862`** (`GameAssembly.dll` size `119,484,416` bytes / `SizeOfImage = 0x74C6000`). Note: the trainer resolves all `Il2CppClass*` pointers, `ComponentTypeId`s, and method pointers dynamically via PE export parsing with **zero hardcoded game RVAs**.
> **Verification Status**: Pointer chains, struct offsets, bitmasks, and gameplay mechanics were verified via x86-64 disassembly (`Iced.dll`) of `GameAssembly.dll` (matching `moon.quantum.forsaken.dll` = `43,700` methods) **and** live read-only `ReadProcessMemory` probing.

---

## 1. Patch-Resilient IL2CPP Runtime Resolution (Zero Hardcoded Game Offsets)

Instead of brittle hardcoded `TypeInfo` RVAs that break on every Open Beta hotfix, the external trainer should resolve live `Il2CppClass*` pointers, `static_fields`, and field offsets dynamically from `GameAssembly.dll`'s PE Export Directory in remote memory.

### 1.1 Resolving `s_Assemblies` and `s_TypeInfoDefinitionTable` from Exports

Parse `GameAssembly.dll`'s remote PE export directory (`IMAGE_DIRECTORY_ENTRY_EXPORT`) and locate two exported IL2CPP runtime functions:

1. **`il2cpp_domain_get_assemblies`** (current build RVA `0x0046DA64`):
   ```asm
   48 8b 05 <dispEnd>    ; mov rax, [rip + dispEnd]    -> s_Assemblies.end   (current RVA 0x6ED3BC0)
   48 2b 05 <dispBegin>  ; sub rax, [rip + dispBegin]  -> s_Assemblies.begin (current RVA 0x6ED3BB8)
   48 c1 f8 03           ; sar rax, 3
   48 89 02              ; mov [rdx], rax
   48 8b 05 <dispBegin2> ; mov rax, [rip + dispBegin2]
   c3                    ; ret
   ```
   - Verify bytes `[0..2] == 48 8B 05` and `[7..9] == 48 2B 05`.
   - `pEnd   = gaBase + rva + 7  + *(int32_t*)(code + 3)`
   - `pBegin = gaBase + rva + 14 + *(int32_t*)(code + 10)`
   - Read `asmBegin = *(uintptr_t*)pBegin`, `asmEnd = *(uintptr_t*)pEnd`.
   - Assembly array count = `(asmEnd - asmBegin) / 8` (126 assemblies on current build).

2. **`il2cpp_image_get_class`**:
   - Scan the first 256 bytes for `48 8B 05 ?? ?? ?? ??` (`mov rax, [rip + disp]`) followed within `0..4` bytes by either:
     - `4A 8D 0C C0` (`lea rcx, [rax + r8*8]`, Build `36789`)
     - `48 8D 0C C8` (`lea rcx, [rax + rcx*8]`, Build `36823` after `49 63 C8 movsxd rcx, r8d`)
   - `pTypeInfoTablePtr = gaBase + rva + matchOff + 7 + *(int32_t*)(code + matchOff + 3)`.
   - Read `s_TypeInfoDefinitionTable = *(uintptr_t*)pTypeInfoTablePtr` (array of `Il2CppClass*`, indexed by `TypeDefinitionIndex`).

### 1.2 Verified Unity 6 (Metadata v39) IL2CPP Struct Offsets

All offsets below were verified directly from `GameAssembly.dll`'s exported accessors (`il2cpp_assembly_get_image`, `il2cpp_image_get_class_count`, `il2cpp_class_get_name`, `il2cpp_class_get_namespace`, `il2cpp_class_get_fields`, `il2cpp_field_get_offset`, `il2cpp_field_static_get_value`):

| Struct | Offset | Size | Field | Notes |
|---|---|---|---|---|
| `Il2CppAssembly` | `+0x00` | 8 | `image` (`Il2CppImage*`) | |
| `Il2CppImage` | `+0x00` | 8 | `name` (`const char*`) | e.g. `"__forsaken.dll"`, `"Quantum.Engine.dll"`, `"moon.quantum.forsaken.dll"` |
| `Il2CppImage` | `+0x18` | 4 | `typeCount` (`uint32_t`) | Number of `TypeDefinition`s in this image |
| `Il2CppImage` | `+0x28` | 8 | `metadataHandle` (`void*`) | `*(int32_t*)metadataHandle` is `typeStart` (first index in `s_TypeInfoDefinitionTable`) |
| `Il2CppClass` | `+0x10` | 8 | `name` (`const char*`) | |
| `Il2CppClass` | `+0x18` | 8 | `namespaze` (`const char*`) | |
| `Il2CppClass` | `+0x58` | 8 | `parent` (`Il2CppClass*`) | |
| `Il2CppClass` | `+0x80` | 8 | `fields` (`FieldInfo*`) | Contiguous array, stride `0x20` |
| `Il2CppClass` | `+0xB8` | 8 | `static_fields` (`void*`) | Runtime static fields block |
| `Il2CppClass` | `+0xF8` | 4 | `instance_size` (`uint32_t`) | Includes `0x10` object header |
| `Il2CppClass` | `+0x124` | 2 | `field_count` (`uint16_t`) | |
| `FieldInfo` (stride `0x20`) | `+0x00` | 8 | `name` (`const char*`) | |
| `FieldInfo` | `+0x08` | 8 | `type` (`Il2CppType*`) | `*(uint16_t*)(type + 0x08) & 0x10` = static, `& 0x40` = literal/const |
| `FieldInfo` | `+0x18` | 4 | `offset` (`int32_t`) | Static: offset into `static_fields`. **ValueType (struct): includes `+0x10` boxed header! Subtract `0x10` for unboxed Quantum ECS structs.** |

### 1.3 Lookup Helper `FindClass(imageName, namespaceName, className)`

Iterate `i = 0 .. asmCount - 1`:
1. `img = *(uintptr_t*)asms[i]`; check `read_cstr(*(uintptr_t*)(img + 0x00)) == imageName` (or scan all images).
2. `typeCount = *(uint32_t*)(img + 0x18)`, `typeStart = *(int32_t*)(*(uintptr_t*)(img + 0x28))`.
3. Bulk-read `Il2CppClass* klasses[typeCount]` from `s_TypeInfoDefinitionTable + typeStart * 8`.
4. For each non-null `k`, compare `name` (`+0x10`) and `namespaze` (`+0x18`).
5. Cache the resolved `Il2CppClass*` pointers (`ViewFrame`, `ComponentTypeId`) once per attached PID (re-resolve only on process restart).

---

## 2. Pointer Chain: `GameAssembly.dll` -> Active Game -> Verified & Predicted Frames

> **Important Open Beta Architecture Note**: Open Beta no longer uses a static `QuantumRunner.Default` MonoBehaviour singleton. The central runtime root is **`Moon.TheLoop.ViewFrame::s_activeViewFrame`** (in `__forsaken.dll`), which holds `SessionHandler` (`SessionHandlerAPI`) and `Players` (`PlayerViewsAPI`).

### 2.1 Verified Pointer Chain

```text
Il2CppClass("__forsaken.dll", "Moon.TheLoop", "ViewFrame")
  -> [+0xB8] static_fields
  -> [+0x20] s_activeViewFrame            (Moon.TheLoop.ViewFrame*)
       |
       +-- [+0x1B0] SessionHandler        (SessionHandlerAPI*)
       |     -> [+0x28] CurrentlyBoundHandle (Session*)
       |          -> [+0x14] <State>k__BackingField   (int32_t SessionState: 4 == Running)
       |          -> [+0x400] InsertedPlayer          (uint8_t: 1 == player in world)
       |          -> [+0x448] Game                    (Quantum.MoonQuantumGame*, inherits QuantumGame)
       |          |    -> [+0x10] m_currentFrames     (FramesContainer*)
       |          |         -> [+0x10] Verified       (Quantum.Frame* — Verified Frame)
       |          |         -> [+0x18] Predicted      (Quantum.Frame* — Predicted Frame)
       |          |
       |          -> [+0x450] m_session               (Photon.Deterministic.DeterministicSession*)
       |               -> [+0x78] _simulator          (DeterministicSimulator*)
       |                    -> [+0x40] _stateVerified  (Quantum.Frame* — identical to Verified above)
       |                    -> [+0x48] _statePredicted (Quantum.Frame* — identical to Predicted above)
       |
       +-- [+0x070] Players               (PlayerViewsAPI*)
            -> [+0x18] Game               (Quantum.MoonQuantumGame* — same object as Session+0x448)
            -> [+0x40] m_selectedLocalPlayer (int32_t)
            -> [+0x48] m_localPlayerState (PlayerViewState*)
                 -> [+0x10] ControllerEntity (Quantum.EntityRef: {int32_t Index, int32_t Version})
                 -> [+0x18] HeroEntity       (Quantum.EntityRef: {int32_t Index, int32_t Version})
                 -> [+0x20] Player           (int32_t PlayerRef, 1-based)
```

*(Optional dynamic resilience: the engine can also resolve field offsets of `ViewFrame`, `SessionHandlerAPI`, `Session`, `QuantumGame`, `FramesContainer`, `PlayerViewsAPI`, and `PlayerViewState` once via `Il2CppClass::fields` using the names above, falling back to the verified hex offsets above.)*

### 2.2 Identifying Verified vs Predicted & Detecting In-World vs Main Menu / Loading

`Quantum.Frame` inherits `Quantum.Core.FrameBase` -> `Photon.Deterministic.DeterministicFrame`:

| Offset on `Frame*` | Type | Field | Expected Value (In-World) |
|---|---|---|---|
| `+0x18` | `uint8_t` | `Verified` | `1` on **Verified Frame**, `0` on **Predicted Frame** |
| `+0x28` | `int32_t` | `Number` | `> 0` (monotonic simulation tick; live test: `276861`) |
| `+0x88` | `int32_t` | `_usedCount` | `> 0` (live test: `5181`) |
| `+0x94` | `int32_t` | `_capacity` | `> 0` (live test: `8192`) |
| `+0xA0` | `uintptr_t` | `_info` | `EntityInfo*` array (stride `0x10`) |
| `+0xB0` | `uintptr_t` | `_componentMasks` | `uint64_t*` array |
| `+0xBC` | `uint32_t` | `_componentMaskIndexShift` | Typically `3` (`8` qwords per entity) |
| `+0xC8` | `uintptr_t` | `_componentSparseSets` | `ComponentDataSparseSet*` inline array (stride `0x60`) |
| `+0xD0` | `int32_t` | `_componentSparseSetsLength` | `190` |
| `+0xD8` | `uintptr_t` | `_componentTables` | `ComponentDataStore*` |
| `+0x354` | `uint32_t` | `ActivePlayers` | Bitmask of active players (`!= 0` in-world; live test: `0x1`) |
| `+0x368` | `uintptr_t` | `_globals` | `Quantum._globals_*` |

**In-world checks for reading the current character**
1. `ViewFrame != 0` and `SessionHandler != 0`.
2. `Session = *(uintptr_t*)(SessionHandler + 0x28)` is non-null.
3. `SessionState = *(int32_t*)(Session + 0x14) == 4` (`Running`: `0=Starting, 1=OnlineSetup, 2=CreateSession, 3=WaitingForGameStart, 4=Running, 5=PendingDestruction, 6=Destructed`).
4. `InsertedPlayer = *(uint8_t*)(Session + 0x400) == 1`.
5. `Game != 0`, `m_currentFrames != 0`, `Verified != 0`, `Predicted != 0`, `Verified != Predicted`.
6. `*(uint8_t*)(Verified + 0x18) == 1`, `*(uint8_t*)(Predicted + 0x18) == 0`, `*(int32_t*)(Verified + 0x28) > 0`, `*(uint32_t*)(Verified + 0x354) != 0`.
7. Resolve the local player as described in section 3. Both frames must have an active matching Hero, CharacterRef and HealthComponent. Verified maximum HP must exceed 1.0 and pass the sanity check.

On failure, report `inWorld = false` and discard pending edits. The [multiplayer checks](multiplayer.md) are a separate requirement for all gameplay writes, including simulation bridge registration. Direct personal changes generally need both local frame copies. Writing both local frames cannot synchronize other clients. Re-read frame pointers because travel and reload can replace them.

---

## 3. Locating the Local Player's Hero `EntityRef`

```cpp
struct EntityRef {
    int32_t Index;
    int32_t Version; // Bit 31 (0x80000000) is ACTIVE_BIT; bits 0..30 are generation version
};
```

### Ownership and access for build 36823

There are two scopes. `writeAllowed` covers original personal controls and edits. `realmWriteAllowed` covers process-wide fees and world triggers. Both require a [validated local hero](multiplayer.md). Only the latter needs a local solo simulation. The trainer does not synthesize player input. Reconnection, replay, spectating and uncertain ownership allow neither scope.

1. Follow `Session + 0x450` to DeterministicSession. Its `_game` at `+0x108` and PlayerViewsAPI.Game must equal Session.Game. Read the local player map at `+0x10`, then its Players list at `+0x10`. Require exactly one 1-based PlayerRef in 1..32.
2. On **each** frame require the corresponding ActivePlayers bit. Scan the PlayerControllerComponent sparse set for exactly one match at `+0x248`. Its Hero at `+0x1E8` must be active in that frame, with an in-bounds index and matching entity version. Both frames must agree on Hero and the positive HeroComponent.CharacterRef at `+0xCAC`. A single controller may still belong to someone else.
3. PlayerViewsAPI.m_localPlayerState may be null in solo play. When present, require its Player at `+0x20` and Hero at `+0x18` to agree with the map and frames. A mismatch invalidates the snapshot.
4. Personal co-op access requires Multiplayer mode, a resolved local network class, a live network object of a different class, and Quickplay, Shared, Encounter or Crucible type. Membership can decline to one without changing access. Require the local network object and its owner, Local mode, one active player, one controller in each frame, no online handler and Private, Prologue, Encounter or Crucible type for solo access.
5. Bind each request to the current session, transport, handle, game, realm type, player, hero and character revision. Revalidate before dispatch and while waiting. The worker stops outstanding edits on a change. A temporary change in frame addresses requires fresh component lookups.
6. Read back requested effects in each local frame. The pending mask uses UI order F1 through F6. Resource confirmation uses the capped amounts even if the native flag is unavailable. F4 requires both reasons and F5 requires its own targeting reason. Only the two local frame images are observed. [Quantum prediction and rollback](https://doc.photonengine.com/quantum/v3/manual/frames) can replace either local result on a later update.

---

## 4. Quantum ECS Component Lookup Algorithm

Disassembly of `Quantum.Core.FrameBase::GetPointer(EntityRef, int, bool)` (RVA `0x00E77A30`) confirms the exact Open Beta ECS lookup.

### 4.1 Dynamic `ComponentTypeId` Resolution

In `Quantum.Engine.dll`, `Quantum.ComponentTypeId` (`static_fields`):
- `+0x08`: `_reverseStringLookup` (`System.Collections.Generic.Dictionary<string, int>`)
  - `dict + 0x18`: `_entries` (`Il2CppArray*` of `Entry` structs, stride `0x18`: `+0x00 int32 hashCode`, `+0x04 int32 next`, `+0x08 Il2CppString* key`, `+0x10 int32 value`)
  - `dict + 0x20`: `_count` (`int32_t`)
  - `Il2CppString`: `+0x10 int32 length`, `+0x14 char16_t chars[length]`
- `+0x20`: `Size` (`int32_t[]`, data at `+0x20`)
- `+0x30`: `Flags` (`uint32_t[]`, data at `+0x20`; bit 1 (`0x02`) = Table storage, `0` = SparseSet storage)

**Verified Current Open Beta `ComponentTypeId`s** (resolve dynamically by name from `_reverseStringLookup` at attach time, with these as reference/sanity checks):

| Component Name | Current ID | Unboxed Size (`stride`) | Storage Mode |
|---|---:|---:|---|
| `AiTargetableComponent` | `28` | `0x00B8` | SparseSet |
| `ClassComponent` | `47` | `0x02F0` | SparseSet |
| `FocusComponent` | `88` | `0x0030` | SparseSet |
| `HealthComponent` | `94` | `0x0050` | SparseSet |
| `HeroComponent` | `95` | `0x0CD8` | SparseSet |
| `LevelComponent` | `115` | `0x0018` | SparseSet |
| `PlayerControllerComponent` | `155` | `0x0258` | SparseSet |
| `PoiseComponent` | `158` | `0x0028` | SparseSet |
| `SpecialStateComponent` | `170` | `0x0008` | SparseSet |
| `StaminaComponent` | `172` | `0x0040` | SparseSet |
| `StatsComponent` | `173` | `0x04E0` | SparseSet |

> **All 189 components in Open Beta use SparseSet storage** (`_tableComponents` bitmask is all zeroes on live frames; `_sparseComponents` bits `1..189` are all `1`).

### 4.2 Exact SparseSet Lookup (`GetComponentPtr`)

Each entry in `Frame._componentSparseSets` (`*(uintptr_t*)(frame + 0xC8)`) is an inline **`ComponentDataSparseSet` struct of size `0x60` (96 bytes)**:

| Unboxed Offset | Type | Field |
|---|---|---|
| `+0x00` | `int32_t` | `componentId` |
| `+0x04` | `int32_t` | `componentStride` (unboxed component byte size) |
| `+0x08` | `int32_t` | `componentFlags` (bit 0 = singleton -> use index `0`) |
| `+0x0C` | `int32_t` | `denseBlockCapacity` (entities per dense block, e.g. `32` or `4`) |
| `+0x10` | `int32_t` | `denseBlockSize` (`denseBlockOffset + denseBlockCapacity * componentStride`) |
| `+0x14` | `int32_t` | `denseBlockOffset` (`denseBlockCapacity * 8`, byte offset where component structs start after the `EntityRef[]` header) |
| `+0x18` | `uintptr_t` | `lookup.ptr` (`uint16_t*`, flat array mapping `entityIndex -> denseIndex`, `0xFFFF` = invalid) |
| `+0x38` | `uintptr_t` | `denseBlockArray` (`uintptr_t*`, array of dense block base pointers) |
| `+0x40` | `int32_t` | `denseBlockArrayCount` |
| `+0x48` | `uintptr_t` | `denseBlockChanged` (`uint64_t*`, dirty bitset per dense block) |
| `+0x50` | `int32_t` | `count` (total entities currently having this component) |
| `+0x5D` | `uint8_t` | `trackChanges` (if non-zero, dirty bits are tracked in `denseBlockChanged`) |

**Exact Lookup Algorithm** (verified against `0x00E77A30..0x00E77DFF`):
```cpp
struct ComponentLoc {
    uintptr_t addr = 0;
    uintptr_t denseBlockChangedPtr = 0;
    int32_t   denseBlockIdx = -1;
    uint8_t   trackChanges = 0;
};

ComponentLoc GetComponentLoc(uintptr_t frame, EntityRef ent, int32_t compId) {
    // 1. Validate EntityRef against Frame._capacity (+0x94) and Frame._info (+0xA0, stride 0x10)
    int32_t cap = read<int32_t>(frame + 0x94);
    if (ent.Index < 0 || ent.Index >= cap) return {};
    uintptr_t pInfo = read<uintptr_t>(frame + 0xA0);
    EntityRef live = read<EntityRef>(pInfo + (size_t)ent.Index * 0x10);
    if (live.Version != ent.Version) return {};

    // 2. Check entity component bitmask: Frame._componentMasks (+0xB0), shift (+0xBC)
    uintptr_t pMasks = read<uintptr_t>(frame + 0xB0);
    uint32_t shift   = read<uint32_t>(frame + 0xBC);
    uint64_t word    = read<uint64_t>(pMasks + (((size_t)ent.Index << shift) + (compId >> 6)) * 8);
    if ((word & (1ULL << (compId & 63))) == 0) return {};

    // 3. Locate ComponentDataSparseSet[compId] (stride 0x60)
    uintptr_t pSS = read<uintptr_t>(frame + 0xC8);
    int32_t ssLen = read<int32_t>(frame + 0xD0);
    if (compId <= 0 || compId >= ssLen) return {};
    uintptr_t ss  = pSS + (size_t)compId * 0x60;

    int32_t ssCompId      = read<int32_t>(ss + 0x00);
    int32_t stride        = read<int32_t>(ss + 0x04);
    int32_t flags         = read<int32_t>(ss + 0x08);
    int32_t blockCap      = read<int32_t>(ss + 0x0C);
    int32_t blockOffset   = read<int32_t>(ss + 0x14);
    uintptr_t lookupPtr   = read<uintptr_t>(ss + 0x18);
    uintptr_t blockArr    = read<uintptr_t>(ss + 0x38);
    int32_t blockArrCnt   = read<int32_t>(ss + 0x40);
    uintptr_t changedPtr  = read<uintptr_t>(ss + 0x48);
    uint8_t trackChanges  = read<uint8_t>(ss + 0x5D);
    if (ssCompId != compId || blockCap <= 0 || !lookupPtr || !blockArr) return {};

    // 4. Sparse lookup: entityIndex -> denseIndex (uint16_t)
    int32_t idx = (flags & 1) ? 0 : ent.Index;
    uint16_t denseIdx = read<uint16_t>(lookupPtr + (size_t)idx * 2);
    if (denseIdx == 0xFFFF) return {};

    // 5. Dense block address + safety cross-check of stored EntityRef at block header
    int32_t blockIdx = denseIdx / blockCap;
    int32_t slot     = denseIdx % blockCap;
    if (blockIdx >= blockArrCnt) return {};
    uintptr_t blockPtr = read<uintptr_t>(blockArr + (size_t)blockIdx * 8);
    if (!blockPtr) return {};

    EntityRef blockEnt = read<EntityRef>(blockPtr + (size_t)slot * 8);
    if ((flags & 1) == 0 && (blockEnt.Index != ent.Index || blockEnt.Version != ent.Version))
        return {};

    return { blockPtr + blockOffset + (size_t)slot * stride, changedPtr, blockIdx, trackChanges };
}
```

**Fast-Copy Dirty Bit Hygiene (Important for Writes)**:
When writing to a component where `loc.trackChanges != 0 && loc.denseBlockChangedPtr != 0`, mirror `FrameBase::GetPointer` (`0x00E77D75..0x00E77DC1`) by setting bit `loc.denseBlockIdx` in `denseBlockChanged`:
```cpp
if (loc.trackChanges && loc.denseBlockChangedPtr && loc.denseBlockIdx >= 0) {
    uintptr_t wordAddr = loc.denseBlockChangedPtr + (size_t)(loc.denseBlockIdx >> 6) * 8;
    uint64_t w = read<uint64_t>(wordAddr);
    uint64_t bit = 1ULL << (loc.denseBlockIdx & 63);
    if ((w & bit) == 0) write<uint64_t>(wordAddr, w | bit);
}
```
*(In live single-player testing, `trackChanges` was `0`, so this is a zero-cost guard that also protects against fast-copy desync if `trackChanges` is ever enabled.)*

---

## 5. Exact Component Layouts (Unboxed Offsets)

**Fixed-Point Format (`Photon.Deterministic.FP`)**:
All Quantum decimal stats (`m_amount`, `m_maxAmount`, `m_cap`, `m_experience`, etc.) are signed 64-bit Q48.16 fixed-point integers (`int64_t RawValue`):
- `double display = (double)raw / 65536.0;`
- `int64_t raw = (int64_t)llround(display * 65536.0);`
- `FP.One = 0x10000` (`65536`).
- Effective cap calculation (`HealthComponent::SetAmount` @ `0x00AC97FA`, `FocusComponent::Drain` @ `0x0098155A`):
  `effectiveMax = (m_maxAmount * m_cap + 0x8000) >> 16;` (equals `m_maxAmount` when `m_cap == 0x10000`).

### 5.1 `Quantum.HealthComponent` (ID `94`, unboxed size `0x50`)
| Offset | Type | Field | Notes |
|---|---|---|---|
| `+0x00` | `FP (int64_t)` | `m_amount` | Current HP |
| `+0x08` | `FP (int64_t)` | `m_cap` | Max-HP multiplier (`0x10000` = `1.0`) |
| `+0x10` | `FP (int64_t)` | `m_healthRallyAmount` | |
| `+0x18` | `FP (int64_t)` | `m_healthRallyTime` | |
| `+0x20` | `FP (int64_t)` | `m_healthRegen` | |
| `+0x28` | `FP (int64_t)` | `m_maxAmount` | Max HP |
| `+0x30` | `FP (int64_t)` | `m_timeDead` | |
| `+0x38` | `FP (int64_t)` | `m_lastSpawnTime` | |
| `+0x40` | `uint32_t` | `m_preventDeath` | `PreventDeathFlags` bitmask (`0x08` = `Debug`) |
| `+0x44` | `QListPtr (int32_t)` | `m_barrierList` | |
| `+0x48` | `uint8_t` | `m_infiniteEnabled` | `1` = infinite HP (skips `ApplyDamage`!) |
| `+0x49` | `uint8_t` | `m_needsEnemyHealthRegen` | |

### 5.2 `Quantum.StaminaComponent` (ID `172`, unboxed size `0x40`)
| Offset | Type | Field | Notes |
|---|---|---|---|
| `+0x00` | `FP (int64_t)` | `m_amount` | Current Stamina |
| `+0x08` | `FP (int64_t)` | `m_bonusStamina` | |
| `+0x10` | `FP (int64_t)` | `m_cap` | Multiplier (`0x10000` = `1.0`) |
| `+0x18` | `FP (int64_t)` | `m_equippedRegen` | |
| `+0x20` | `FP (int64_t)` | `m_maxAmount` | Max Stamina |
| `+0x28` | `FP (int64_t)` | `m_regen` | |
| `+0x30` | `FP (int64_t)` | `m_weightClassRegen` | |
| `+0x38` | `QListPtr (int32_t)` | `m_regenFreezeRequests` | |
| `+0x3C` | `uint8_t` | `m_infiniteEnabled` | `1` = skips `StaminaComponent::Drain`! |

### 5.3 `Quantum.FocusComponent` (ID `88`, unboxed size `0x30`)
| Offset | Type | Field | Notes |
|---|---|---|---|
| `+0x00` | `FP (int64_t)` | `m_amount` | Current Focus |
| `+0x08` | `FP (int64_t)` | `m_cap` | Multiplier (`0x10000` = `1.0`) |
| `+0x10` | `FP (int64_t)` | `m_maxAmount` | Max Focus |
| `+0x18` | `FP (int64_t)` | `m_outOfCombatRegenThreshold` | |
| `+0x20` | `FP (int64_t)` | `m_regenRate` | |
| `+0x28` | `uint8_t` | `m_infiniteEnabled` | `1` = skips `FocusComponent::Drain`! |

### 5.4 `Quantum.LevelComponent` (ID `115`, unboxed size `0x18`)
| Offset | Type | Field | Notes |
|---|---|---|---|
| `+0x00` | `FP (int64_t)` | `m_experience` | Current XP |
| `+0x08` | `FP (int64_t)` | `m_restedBonusExperience` | Rested XP |
| `+0x10` | `int32_t` | `m_level` | Hero Level |
| `+0x14` | `int32_t` | `m_levelOffset` | Level offset (typically `0`) |

### 5.5 `Quantum.StatsComponent` (ID `173`, unboxed size `0x4E0`)
| Offset | Type | Field | Notes |
|---|---|---|---|
| `+0x00` | `byte[0x4D8]` | `_Stats_` | Fixed stat array |
| `+0x4D8` | `uint32_t` | `m_convertedStats` | |
| `+0x4DC` | `uint8_t` | `m_updateRequested` | Set to `1` to trigger `StatsSystem::Update` on next tick |

### 5.6 `Quantum.ClassComponent` (ID `47`, unboxed size `0x2F0`) & `Quantum.ClassPackedData` (size `0x10`)
| Offset | Type | Field | Notes |
|---|---|---|---|
| `+0x00` | `ClassPackedData[43]` | `_Classes_` | `43 * 0x10 = 0x2B0` bytes, indexed **directly** by `(int32_t)CharacterClass` (`0..42`) |
| `+0x2B0` | `byte[0x30]` | `_Traits_` | Active equipped trait slots |
| `+0x2E0` | `int64_t` | `Attribute` | |
| `+0x2E8` | `int32_t` | `Class` | Currently equipped `CharacterClass` enum ID (e.g. `34` = Harbinger) |
| `+0x2EC` | `uint8_t` | `Refresh` | Set to `1` to trigger `ClassAPI::RefreshCurrentClass` on next `ClassSystem::Update` |

**`Quantum.ClassPackedData` (stride `0x10`, 16 bytes per slot)**:
| Offset | Type | Field | Notes |
|---|---|---|---|
| `+0x00` | `uint64_t` | `PackedData` | Bits `0..62` = unlocked traits/runes bitmask; **Bit `63` (`0x8000000000000000ULL`) = `Discovered`** (`get_Discovered` @ `0x00E57620`, `set_Discovered` @ `0x039D4B68`) |
| `+0x08` | `uint16_t` | `CurrentPoints` | **Unspent Insights** (raw integer `0 .. 60000`, NO scaling) |
| `+0x0A` | `uint16_t` | `TotalPoints` | **Total/Lifetime Insights** (raw integer `0 .. 60000`; `ClassPackedData::GetLevel` @ `0x00E57285` derives class rank from `TotalPoints`!) |
| `+0x0C` | `uint32_t` | `___padding1` | Padding |

> **Hard Cap**: `ClassPackedData::AddPoints` (`0x039D4800`) hard-clamps both `CurrentPoints` and `TotalPoints` to **`60000` (`0xEA60`)**, NOT `65535`.
> **Valid Array Index Bounds**: `0 <= classId <= 42` (`43` total enum values: `0=None`, `1=Marauder`, ..., `40=Plaguebearer`, `41=Pyromancer_DEPRECATED`, `42=Cerim`). Never index `>= 43`!

### 5.7 `Quantum.SpecialStateComponent` (ID `170`, unboxed size `0x08`)
| Offset | Type | Field | Notes |
|---|---|---|---|
| `+0x00` | `uint64_t` | `SpecialState` | Bitflags (`0x01` = `Invisible`, `0x10` = `Invincible`, `0x100` = `PreventDeath`) |

### 5.8 `Quantum.AiTargetableComponent` (ID `28`, unboxed size `0xB8`)
| Offset | Type | Field | Notes |
|---|---|---|---|
| `+0xB0` | `uint16_t` | `m_nonTargetableReasons` | Bitflags (`NonTargetableReasons`): `0x0001`=ExcludedBySpawner, `0x0002`=Dormant, `0x0004`=PlayerMinion, **`0x0008`=Debug (Invisibility!)**, `0x0010`=DisconnectStasis, `0x0020`=NpcInteraction, `0x0040`=Cinematic, `0x0080`=NanoCinematic, `0x0100`=PerformanceAutomation, `0x0200`=BossBattle |
| `+0xB5` | `uint8_t` | `m_nonLockableReasons` | |

### 5.9 `Quantum.PlayerControllerComponent` (ID `155`, unboxed size `0x258`)
| Offset | Type | Field | Notes |
|---|---|---|---|
| `+0x1BC` | `uint32_t` | `(PluginInstanceData debug flags)` | Used by `HasDebugFlag` (`0x008E10B4`) / `SetDebugFlag` (`0x03866860`) |
| `+0x1E8` | `EntityRef` | `Hero` | Controlled Hero entity |
| `+0x248` | `int32_t` | `Player` | 1-based `PlayerRef` |
| `+0x24E` | `uint8_t` | `Camouflaged` | Recomputed by `SpecialStateSystem::ResolveCamouflage` |
| `+0x252` | `uint8_t` | `IsStealthMode` | Crouch/stealth mode bool |

### 5.10 `Quantum.HeroComponent` (ID `95`, unboxed size `0xCD8`)
| Offset | Type | Field | Notes |
|---|---|---|---|
| `+0xCA4` | `uint32_t` | `Flags` | `HeroFlags` |
| `+0xCA8` | `uint32_t` | `DebugFlags` | `HeroComponentDebugFlags`: `0x01`=VendorCheat, `0x02`=KeepItemsOnDeath, `0x04`=LockHeroForTeleport, `0x08`=Instagib, `0x10`=IgnoreItemRequirements, `0x40`=ForceTornDrops |

---

## 6. Disassembly-Verified Mechanics for Every Trainer Feature

### Real-time protection lifetime (SimBridge v8)

The worker publishes the requested F1–F5 bits after binding the active hero, frame identities and trainer window. Only `CommandProcessingSystem.Update` can apply those bits. On each live frame it checks the owner window, process and thread. Losing the owner cancels the request for both frames and any pending command. If the worker stops refreshing requests while its window is still open, a simulation update budget limits how long the protection can remain active. A missing bridge leaves only the worker's resource refills available.

The bridge records which bits it set independently for `Verified` and `Predicted`. It also tracks changes copied from Verified to Predicted between updates so that partial copies and rollbacks do not leave protection enabled after exit. It checks the current entity version and dense slot before each change and updates `denseBlockChanged` when tracking is enabled. Unavailable components are retried. Previously set bits and unrelated reasons are preserved. Toggle-off and exit use the same release path.

Normal shutdown allows up to 300 ms for cleanup before detaching. If the game is paused, the bridge stays available for cleanup on resume. Following a forced exit, the bridge passes through to the original update once cleanup finishes. A new session waits for an interrupted v6 or v7 session to release its changes on live frames before taking over.

Resource refills for F1–F3 and F6 stop when the trainer begins shutting down. Already replenished amounts remain in play. Run `.\build.ps1 -TestToggles -TestUpgradeCosts -TestShortcuts` to test cleanup, F7 recovery and shortcut actions together.

### 6.1 Real-Time Lock HP (`F1`)
- **Disassembly Proof**:
  - `DebugToggleableAPI::SetToggle(InfiniteHealth = 0x08)` (`0x038062DD`): sets `HealthComponent + 0x48` (`m_infiniteEnabled`).
  - `DamageResolverSystem::ApplyDamage` (`0x01533124`): `cmp byte ptr [r15+0x48], 0; jne return` — skips ALL HP damage natively!
- **While enabled**
  - Compute `effectiveMax = (m_maxAmount * m_cap + 0x8000) >> 16` (fallback to `m_maxAmount` if `m_cap <= 0`).
  - Write `HealthComponent + 0x48` (`m_infiniteEnabled`) = `1`.
  - Write `HealthComponent + 0x00` (`m_amount`) = `effectiveMax`.
- **On Toggle OFF / Trainer Exit (`Stop()`)**:
  - Write `HealthComponent + 0x48` (`m_infiniteEnabled`) = `0` on both frames (only if this trainer enabled it).

### 6.2 Real-Time Lock Stamina (`F2`)
- **Disassembly Proof**:
  - `DebugToggleableAPI::SetToggle(InfiniteStamina = 0x04)` (`0x03806362`): sets `StaminaComponent + 0x3C` (`m_infiniteEnabled`).
  - `StaminaComponent::Drain` (`0x016A1945`): `cmp byte ptr [rcx+0x3C], 0; jne return` — skips ALL stamina drain natively!
- **While enabled**
  - Write `StaminaComponent + 0x3C` (`m_infiniteEnabled`) = `1`.
  - Compute `effectiveMax = (m_maxAmount * m_cap + 0x8000) >> 16`; write `StaminaComponent + 0x00` (`m_amount`) = `effectiveMax`.
- **On Toggle OFF / Trainer Exit**:
  - Write `StaminaComponent + 0x3C` (`m_infiniteEnabled`) = `0` only where the trainer set it.

### 6.3 Infinite Focus (`F3`)
- **Disassembly Proof**:
  - `DebugToggleableAPI::SetToggle(InfiniteFocus = 0x02)` (`0x03806319`): refills `m_amount = m_maxAmount` and sets `FocusComponent + 0x28` (`m_infiniteEnabled`).
  - `FocusComponent::Drain` (`0x00981540`): `cmp byte ptr [rcx+0x28], 0; jne return` — skips ALL focus drain natively!
- **While enabled**
  - Write `FocusComponent + 0x28` (`m_infiniteEnabled`) = `1`.
  - Compute `effectiveMax = (m_maxAmount * m_cap + 0x8000) >> 16`; write `FocusComponent + 0x00` (`m_amount`) = `effectiveMax`.
- **On Toggle OFF / Trainer Exit**:
  - Write `FocusComponent + 0x28` (`m_infiniteEnabled`) = `0` only where the trainer set it.

### 6.4 Invincibility / Prevent Death (`F4`)
- **Disassembly Proof**:
  - `DebugToggleableAPI::SetToggle(PreventDeath = 0x4000000000)` (`0x03805C18`): sets bit `3` (`0x00000008` = `PreventDeathFlags.Debug`) in `HealthComponent + 0x40` (`m_preventDeath`). Checked in `DamageResolverSystem::ApplyDamage` (`0x015331EF`), preventing death even from lethal/fall hits.
  - `DamageResolverSystem::TryIgnoreDamage` (`0x00D7A3DB..0x00D7A3F3`): checks `SpecialStateAPI::HasSpecialState(entity, SpecialState.Invincible = 0x10)`. When set, incoming attacks are **completely ignored** (zero damage, zero hitstun, zero stagger, zero knockback!).
  - **Caveat verified in `SpecialStateSystem::UpdateSpecialStates` (`0x00ACAE98`)**: Whenever `ISignalOnActionExecuted` or `ISignalOnStatsUpdate` fires, the game clears `SpecialStateComponent` (`mov qword [rax], 0`) and recomputes it from actions & modifiers.
- **While enabled**
  - Read `HealthComponent + 0x40` (`uint32_t`), write `val | 0x00000008U` (`PreventDeathFlags.Debug` — persistent, never cleared by `SpecialStateSystem`).
  - Read `SpecialStateComponent + 0x00` (`uint64_t`), write `val | 0x0000000000000010ULL` (`SpecialState.Invincible` — reapplied on simulation updates).
- **On Toggle OFF / Trainer Exit**:
  - Clear ONLY our bits (preserving any game-owned flags!):
    - `HealthComponent + 0x40`: `val & ~0x00000008U`
    - `SpecialStateComponent + 0x00`: `val & ~0x0000000000000010ULL`

### 6.5 Invisibility (`F5`)
- **Disassembly Proof**:
  - `DebugToggleableAPI::SetToggle(Invisibility = 0x20)` (`0x0380626E..0x03806297`) calls `AiTargetableComponent::SetNonTargetableReason(0x0008, enabled)` (`0x00AB07F8`).
  - `AiTargetableComponent::get_IsTargetable` (`0x038AA954`) returns `*(uint16_t*)(comp + 0xB0) == 0`.
  - `AiTargetableComponent::IsValidTarget` (`0x008E7C55`) immediately returns `false` whenever `*(uint16_t*)(comp + 0xB0) != 0` — enemies cannot detect, target, or aggro the Hero!
  - *(Note: Do NOT rely on `SpecialState.Invisible` or `PlayerControllerComponent.Camouflaged` — both are cleared/overwritten by `SpecialStateSystem::UpdateSpecialStates` / `ResolveCamouflage`! `AiTargetableComponent.m_nonTargetableReasons` bit `0x0008` is the game's own official persistent debug invisibility flag.)*
- **While enabled**
  - Read `AiTargetableComponent + 0xB0` (`uint16_t`), write `val | 0x0008U` (`NonTargetableReasons.Debug`).
- **On Toggle OFF / Trainer Exit**:
  - Clear bit `3` only where the trainer set it. Keep all other reasons, including `Cinematic`, `NpcInteraction` and `BossBattle`.

### 6.6 Edit Level
- **Disassembly Proof**:
  - `LevelSystem::SetLevel` (`0x03A4F274`): writes `LevelComponent + 0x10` (`m_level`), zeroes `LevelComponent + 0x00` (`m_experience = 0`), heals Hero to full HP, and fires `FrameEvents::OnLevelChanged` + `FrameSignals::OnLevelChanged`.
  - `StatsSystem::OnLevelChanged` (`0x00B6520C`) literally only calls `StatsSystem::RequestStatsUpdate` (`0x00B6533C`), which writes **`StatsComponent + 0x4DC` (`m_updateRequested`) = `1`**. On the very next simulation tick, `StatsSystem::Update` (`0x00D36EBC`) runs `UpdateStatsCache` -> `ExtractHeroBaseStats`, immediately updating MaxHP, MaxStamina, MaxFocus, and base stats!
- **Engine Behavior (one-shot request, clamp `level` to `[1, 60]`)**:
  - On **both** `Verified` and `Predicted` frames:
    1. Write `LevelComponent + 0x10` (`m_level`, `int32_t`) = `targetLevel`.
    2. Write `LevelComponent + 0x00` (`m_experience`, `int64_t`) = `0`.
    3. Write `StatsComponent + 0x4DC` (`m_updateRequested`, `uint8_t`) = `1`.
- **Verified Pure-External Limitations & Workarounds (Important!)**:
  - Because external memory writes cannot invoke `FrameSignals::OnLevelChanged` / `FrameEvents::OnLevelChanged`:
    1. **`AttributesSystem::OnLevelChanged` (`0x03A356B4`)** (which grants Cerim Core Currency for skipped levels) does **not** run automatically.
    2. **`ItemStatsSystem::OnLevelChanged` (`0x03A4A034`)** (re-evaluating equipped item level scaling) does **not** run until the player swaps/re-equips an item or reloads the realm.
    3. **`PlayerXpBar::OnLevelChanged` (`0x04C06758`)** (HUD level text) updates on next XP gain, menu open, or scene/realm transition — `StatsComponent` MaxHP/Stamina/Focus **do** update immediately on the very next tick!

### 6.7 Edit Class Insights & Unlock Discovery
- **Disassembly Proof**:
  - `ClassComponent::GetClass(classId)` (`0x039D4214`) indexes directly into `ClassComponent + classId * 0x10` (`0 <= classId <= 42`).
  - `ClassPackedData::AddPoints(delta)` (`0x039D4800`): adds `delta` to BOTH `CurrentPoints` (`+0x08`, `uint16_t`) and `TotalPoints` (`+0x0A`, `uint16_t`), clamping both to **`60000` (`0xEA60`)**.
  - `ClassPackedData::GetLevel` (`0x00E57214`): computes class rank from **`TotalPoints` (`+0x0A`)** against the level threshold table.
  - `ClassPackedData::set_Discovered(bool)` (`0x039D4B68`): sets/clears bit `63` (`0x8000000000000000ULL`) of `PackedData` (`+0x00`, `uint64_t`).
  - `ClassSystem::Update` (`0x00E75234`): checks `ClassComponent + 0x2EC` (`Refresh`); when `1`, calls `ClassAPI::RefreshCurrentClass` and clears `Refresh = 0`.
  - `CharacterClassBoundPoints::RefreshPointsVisual` (`0x01A37CE5`): reads raw `uint16_t CurrentPoints` directly from `ClassComponent._Classes_[classId]` with no scaling.
- **Engine Behavior (write to BOTH `Verified` and `Predicted` frames; validate `0 <= classId <= 42`)**:
  - **`RequestSetClassInsight(classId, targetCurrent, setDiscovered)`**:
    - Clamp `newCur = clamp(targetCurrent, 0, 60000)`.
    - Read existing `PackedData` (`+0x00`) and `oldTotal` (`+0x0A`).
    - Write `CurrentPoints` (`+0x08`) = `(uint16_t)newCur`.
    - Write `TotalPoints` (`+0x0A`) = `(uint16_t)std::max<int32_t>(oldTotal, newCur)` (capped at `60000`, so class rank stays consistent with available insights!).
    - If `setDiscovered`: write `PackedData` (`+0x00`) = `oldPacked | 0x8000000000000000ULL`.
    - Write `ClassComponent + 0x2EC` (`Refresh`) = `1`.
  - **`RequestAddClassInsight(classId, delta)`**:
    - Mirror `ClassPackedData::AddPoints` verbatim:
      - `newCur = clamp((int32_t)oldCur + delta, 0, 60000)`
      - `newTot = clamp((int32_t)oldTot + std::max(0, delta), newCur, 60000)` (if `delta > 0`, add to both; if `delta < 0`, only subtract from `CurrentPoints` down to `0`).
    - Set `Discovered` bit (`|= 0x8000000000000000ULL`) if `delta > 0` and write `ClassComponent + 0x2EC = 1`.
  - **`RequestUnlockAllClasses()` / `RequestUnlockClasses(ids)`**:
    - For each target `classId` in `0..42`: set `PackedData |= 0x8000000000000000ULL` on both frames, and write `ClassComponent + 0x2EC = 1`.
- **Verified Pure-External UI Note**:
  - Because `ClassAPI::AddPointsToClass` fires `FrameEvents::OnClassPointsChanged`, if the in-game **Class Screen** is *already open* when edited externally, the displayed number refreshes as soon as the player switches class tab or closes & reopens the Class Screen (which calls `RefreshPointsVisual` directly from `ClassComponent._Classes_`).

---

## 7. Live Read-Only Verification Evidence

Executed against running `NoRestForTheWicked.exe` (PID `23632`, `GameAssembly.dll` base `0x7FF822BB0000`, `OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION)` only):

```text
Dynamic Export Resolution:
  s_Assemblies.begin        = GameAssembly.dll + 0x6ED3BB8 (126 assemblies)
  s_TypeInfoDefinitionTable = GameAssembly.dll + 0x6EC7130
  ViewFrame::s_activeViewFrame = 0x23105B34540
  SessionHandler.CurrentlyBoundHandle = 0x231623BEA80 (State=4 Running, InsertedPlayer=1)
  MoonQuantumGame           = 0x231623BE540

Frames (Tick #276861):
  Verified  Frame = 0x2316448B000 (Verified=1, ActivePlayers=0x1)
  Predicted Frame = 0x23164661A80 (Verified=0, ActivePlayers=0x1)

Local Hero (Matched across BOTH ViewFrame.Players.m_localPlayerState AND Pure-Frame PlayerControllerComponent SparseSet):
  ControllerEntity = (Index=925, Version=0x80000003), PlayerRef = 1
  HeroEntity       = (Index=926, Version=0x80000003)

Live Component Readout (Identical on Verified & Predicted):
  HealthComponent       (id= 94, stride=0x050): HP = 522.46 / 522.46 (Cap=1.00), inf=0, preventDeath=0x0
  StaminaComponent      (id=172, stride=0x040): Stamina = 97.20 / 97.20 (Cap=1.00), inf=0
  FocusComponent        (id= 88, stride=0x030): Focus = 124.80 / 208.00 (Cap=1.00), inf=0
  LevelComponent        (id=115, stride=0x018): Level = 30 (offset=0), XP = 0.00, RestedXP = 898.39
  SpecialStateComponent (id=170, stride=0x008): SpecialState = 0x0000000000000000
  AiTargetableComponent (id= 28, stride=0x0B8): m_nonTargetableReasons (+0xB0) = 0x0000
  HeroComponent         (id= 95, stride=0xCD8): Flags = 0x80, DebugFlags = 0x0
  StatsComponent        (id=173, stride=0x4E0): m_updateRequested = 0
  ClassComponent        (id= 47, stride=0x2F0): ActiveClass = 34 (Harbinger), Refresh = 0
    Class[34]: PackedData = 0x8000000000FFFFFF (discovered=1), CurrentPoints = 45692, TotalPoints = 60000
```
