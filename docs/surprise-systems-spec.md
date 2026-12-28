<!--
Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
                   https://pan.quark.cn/s/f2975fac53da
Free non-commercial sharing & derivative works are permitted ONLY if 100%
free with full MoonKnight / Venompool888 attribution preserved. Commercial
use, monetization, resale, paid bundling, or removing author attribution
(manually or via automated/AI tools) is strictly prohibited.
See LICENSE and NOTICE in the repository root.
-->

# No Rest for the Wicked (Open Beta) — Surprise Systems & QoL Memory Specification

> **Scope**: Pure external Windows process memory (`OpenProcess` + `ReadProcessMemory` / `WriteProcessMemory`, plus existing crash-safe `SimBridge v6`/`v7` semantics from [src/toggle_update.S](../src/toggle_update.S)). **Zero** DLL injection, **zero** remote threads, **zero** game files modified.
> **Target Build**: Steam Open Beta **Build `27503322` / BuildID `36823`** (`GameAssembly.dll` = `119,484,416` bytes; live `global-metadata.dat` v39 = `28,789,116` bytes, `30,641` types, `126` images).
> **Methodology**: Unless a different build is specified, struct sizes, field offsets, enum values, and instructions come from Build `36823` `GameAssembly.dll` (`MetadataRegistration` + `CodeRegistration`) and `global-metadata.dat`, cross-checked with `rizin` x86-64 disassembly and `open beta/quantum/beta-fields.jsonl` / `open beta/atlas/whispers.tsv`.
> **Rule**: All RVAs shown in this document are **disassembly evidence only**. Trainer code MUST resolve `Il2CppClass*`, `ComponentTypeId`s, and field offsets dynamically via PE export parsing (see [quantum-memory-spec.md](quantum-memory-spec.md) §1 & §4.1) — **zero hardcoded game RVAs**.

> [!IMPORTANT]
> **Critical Build `36823` Correction vs. Earlier Spec**:
> `Quantum.HeroComponentDebugFlags.IgnoreItemRequirements` is **`0x20` (`32`)**, NOT `0x10` as written in [quantum-memory-spec.md](quantum-memory-spec.md) line 409. Verified directly from `global-metadata.dat` v39 enum defaults on Build `36823`:
> `None=0, VendorCheat=1, KeepItemsOnDeath=2, LockHeroForTeleport=4, Instagib=8, IgnoreItemRequirements=32, ForceTornDrops=64`.

---

## Executive Summary & Classification Matrix

| Feature Area | Sub-Feature | Classification | Mechanism | SimBridge? |
|---|---|---|---|---|
| **1. Whispers (低语)** | Read live unlock states (31 active) | `READ_ONLY` | `Frame.m_qtnVerifiedData` → `RealmContents.PrimeStates` | No |
| | Unlock all Whispers | `DEFER` | Direct `PrimeStates` write skips quest/map/house guards | — |
| | Fast Travel / Teleport to Whisper | `DEFER` | Cross-chunk requires `PlayerTeleportationComponent` streaming | — |
| | Raw cross-chunk `Transform3D` warp | `UNSAFE` | Causes void-fall / unloaded-chunk death | — |
| **2. Danos Projects (达诺斯)** | Read `BuilderProjectsProgress` | `READ_ONLY` | `RealmContents+0x20` → `ProjectsInProgress (+0x10)` | No |
| | Instant-finish construction timer | `DEFER` | Runtime timer entity in `ActivitySystemGroup` not yet traced | — |
| **3. All-Vendors Restock** | Read `ForceRestockCount` | `READ_ONLY` | `ActivitySystemGroup (+0x290)` → `VendorInventoryRestockActivitySystemState` | No |
| | Trigger instant restock (all vendors) | `DEFER` | Requires `ForceVendorInventoryRestockPlayerCommand` or managed call | — |
| **4. Pestilence / Outbreak** | Read Global Plague Level & tick time | `VERIFIED` | `_globals_ + 0xAD8` (`GlobalPlagueLevel` FP), `+0xAE0` | No |
| | Read active outbreak zone/stage/boss | `READ_ONLY` | `RunnableArea*State` structs verified; entity lookup needs live test | No |
| | Summon Pestilence | `DEFER` | Requires `SummonPestilencePlayerCommand` | — |
| **5. Time-of-Day & Weather** | Read & Set Time-of-Day (Dawn/Day/Dusk/Night) | `VERIFIED` | `_globals_ + 0xA80` (`GameTimeBase`) + `+0xA98` (`GameTimeBaseFrame`) | No (Verified+Predicted) |
| | Pause / Resume Realm Clock | `VERIFIED` | `_globals_ + 0xAA0` (`PersistentClock.IsPaused`) | No (Verified+Predicted) |
| | Read & Set Dynamic Weather (rain/fog/storm/wind/plague) | `VERIFIED` | `_globals_ + 0xB50` (`DynamicWeatherSnapshot`) + `+0xB7C` (`Enabled`) | No (Verified+Predicted) |
| **6. Extended Hero Telemetry** | Sim Tick & Game Time Scale | `VERIFIED` | `Frame + 0x28`, `_globals_ + 0x298`, `_globals_ + 0x2A8` | No |
| | Poise / Stagger / Interruption | `VERIFIED` | `PoiseComponent` (`+0x00`, `+0x10`, `+0x20`) + `StaggerConfigData` | No |
| | Weight Class & Equip Load Ratio | `VERIFIED` | `HeroComponent + 0xCB0`, `+0xC28` (thresholds `0.25/0.50/0.75`) | No |
| | Move Speed Mult / Exp Mult / Combat Flags | `VERIFIED` | `HeroComponent + 0xC38`, `+0xC18`, `+0xCA4`, `+0xCA8` | No |
| | Realm Difficulty | `VERIFIED` | `_globals_ + 0xB98` (`0=Easy, 1=Medium, 2=Hard`) | No |
| | All 155 Stats (`Armor`, `Crit`, `PoiseDef`, `Speed`, etc.) | `VERIFIED` | `StatsComponent._Stats_` (`+0x00`, 155×`PackedStatValue` 8B) | No |
| | Active Zone / Region Name | `READ_ONLY` | `Transform3D.Position` + static region bounds (or View `ZonesAPI`) | No |
| **7. Restorable QoL Toggles** | Infinite Poise / Uninterruptible | `VERIFIED` | `PoiseComponent + 0x20` (`m_infiniteEnabled`) | Yes (`ToggleField`) |
| | Instagib / 1-Hit Kill (local solo) | Combat test pending | Build `37081` requires both the `0x08` flag and the `AmountTaken` correction | Yes (flag and restore) |
| | Ignore Item Requirements | `VERIFIED` | `HeroComponent + 0xCA8` bit `0x20` | Yes (`ToggleField`) |
| | Force Torn Drops *(bonus)* | `VERIFIED` | `HeroComponent + 0xCA8` bit `0x40` | Yes (`ToggleField`) |
| | Keep Items on Death *(bonus)* | `VERIFIED` | `HeroComponent + 0xCA8` bit `0x02` | Yes (`ToggleField`) |
| | Ignore Trait Requirements *(bonus)* | `VERIFIED` | `_globals_ + 0xB9C` (`uint8_t`) | Yes (globals restore) |
| | Lossless Fishing *(bonus)* | `VERIFIED` | `_globals_ + 0xB9D` (`uint8_t`) | Yes (globals restore) |
| | Rare-Only Fishing *(bonus)* | `VERIFIED` | `_globals_ + 0xB9E` (`uint8_t`) | Yes (globals restore) |
| | Move Speed Multiplier | `DEFER` | `HeroComponent + 0xC38` offset verified; overwrite cadence untested | Needs live check |
| | Weightless / Force Light Roll | `DEFER` | `WeightClass`/`LoadRatio` recomputed on `StatsSystem.Update` | Needs live check |
| | Zero Fall Damage (standalone) | `DEFER` | `CharacterComponent + 0x00`; F1/F4 already neutralize HP/death | Needs live check |
| | Always Crit | `DEFER` | `DebugToggleableFlags.AlwaysCrit=128`; storage field untraced | — |

---

## Key `Quantum.Frame` & `Quantum._globals_` Offsets (Build `36823`)

All offsets below are **unboxed** (`-0x10` applied to ValueTypes). Remember: `Frame._globals` lives at `Frame + 0x368`.

### `Quantum.Frame` (instance size `0x3B8`)
| Offset | Type | Field | Notes |
|---|---|---|---|
| `+0x018` | `uint8_t` | `Verified` | `1` = Verified Frame, `0` = Predicted Frame |
| `+0x028` | `int32_t` | `Number` | Monotonic simulation tick |
| `+0x198` | `uintptr_t` | `m_qtnVerifiedData` | Holds `RealmContents*` at `+0x1E8` |
| `+0x1A0` | `uintptr_t` | `m_qtnPredictedData` | Predicted counterpart |
| `+0x1A8` | `uintptr_t` | `m_sharedVerifiedData` | Used by `PlagueSystem.GetDangerLevelForNode` |
| `+0x1B0` | `uintptr_t` | `m_sharedPredictedData` | |
| `+0x1B8` | `uintptr_t` | `SyncInfo` | Fallback `m_qtnVerifiedData` at `+0x198` |
| `+0x220` | `uintptr_t` | `InstanceDataStorage` | Existing shortcut/entity data root |
| `+0x228` | `uintptr_t` | `StreamingSystem` | Node danger lookup (`+0x60`) |
| `+0x250` | `uintptr_t` | `PlagueSystem` | |
| `+0x290` | `uintptr_t` | `ActivitySystemGroup` | Holds activity entity systems (e.g., `+0x88` vendor restock) |
| `+0x298` | `uintptr_t` | `StatsSystem` | |
| `+0x2E0` | `uintptr_t` | `PlayerTeleportationSystem` | |
| `+0x354` | `uint32_t` | `ActivePlayers` | Must be `!= 0` (and `== 1` for solo-only writes) |
| `+0x368` | `uintptr_t` | `_globals` | `Quantum._globals_*` (unboxed size `0xBA8`) |

### `Quantum._globals_` (unboxed size `0xBA8`)
| Unboxed Offset | Type | Field | Notes |
|---|---|---|---|
| `+0x0298` | `int32_t` | `GameTick` | Simulation tick counter |
| `+0x02A0` | `int32_t` | `GameTickAtFrameStart` | |
| `+0x02A8` | `FP (int64_t)` | `GameTimeScale` | Q48.16 (`0x10000` = `1.0x`) |
| `+0x0A80` | `PersistentClockData` | `PersistentClock` | Size `0x28` — see §5 |
| `+0x0AD8` | `PlagueSystemState` | `PlagueState` | Size `0x10` — see §4 |
| `+0x0B28` | `WeatherSystemState` | `WeatherState` | Size `0x58` — see §5 |
| `+0x0B98` | `uint8_t` | `RealmDifficultyLevel` | `0=EasyPathOfResolve, 1=MediumPathOfCinders, 2=HardPathOfTorment` |
| `+0x0B99` | `uint8_t` | `ActivitySystemShouldUpdate` | |
| `+0x0B9A` | `uint8_t` | `IsAutoRespawnDisabled` | |
| `+0x0B9B` | `uint8_t` | `ToggleEnforceMaxLootCount` | |
| `+0x0B9C` | `uint8_t` | `ToggleIgnoreTraitRequirements` | Built-in toggle! |
| `+0x0B9D` | `uint8_t` | `ToggleLosslessFishing` | Built-in toggle! |
| `+0x0B9E` | `uint8_t` | `ToggleRareOnlyFishing` | Built-in toggle! |
| `+0x0B9F` | `uint8_t` | `ToggleUseInterruptionBar` | |

> **Dynamic Resolution Path**: Resolve `Il2CppClass("moon.quantum.forsaken.dll", "Quantum", "Frame")` and `Quantum._globals_`, read field offsets via `FieldInfo::offset` (subtracting `0x10` for `_globals_` ValueType fields).

---

## Global Safety Invariants (Mandatory for ALL Features)

1. **In-World Gate**: Reuse [quantum-memory-spec.md](quantum-memory-spec.md) §2.2 (`SessionState == 4`, `InsertedPlayer == 1`, `Verified != Predicted`, valid active `HeroEntity` on both frames, `HealthComponent.m_maxAmount > 0x10000`).
2. **Solo Local Realm Gate for Writes**: Require `ActivePlayers == 1` (bitmask popcount `== 1`, matching local player) before mutating `_globals_`, `PoiseComponent`, `HeroComponent.DebugFlags`, or world state. Read-only telemetry works in any session.
3. **Dual-Frame Writes**: Every direct write MUST be written identically to **both `Verified` and `Predicted` frames**, re-resolving frame pointers every tick (realm loads/fast travel reallocate frames). Update `denseBlockChanged` when `loc.trackChanges != 0`.
4. **Hotkey Safety (`F8` / `F9` RESERVED)**: **NEVER** bind `F8` or `F9` — reserved for the `nrfw_zh` localization patch! New toggles must bind via UI, web/mobile API, or non-conflicting keys (e.g. `F10`/`F11`/`Shift+Fx`).
5. **Crash-Safe Restore**: Per-tick/persistent flags (`PoiseComponent.m_infiniteEnabled`, `HeroComponent.DebugFlags`) must follow `SimBridge v6`/`v7` ownership tracking ([src/toggle_update.S](../src/toggle_update.S)): separate `owned` bits per frame (`Verified` vs `Predicted`), verify trainer `HWND`+`PID`+`TID` owner lifetime via `GetWindowThreadProcessId`, and clear **only** trainer-owned bits on toggle-off / exit / crash. Never overwrite unrelated game-owned bits.

---

## 1. Whispers (低语)

### 1.1 Active Open Beta Whisper Count (`open beta/atlas/whispers.tsv`)
- **Total entries in menu table**: `56`
- **Active (`chunkStatus == "main"`)**: **`31`** Whispers (including `2` special cases):
  - **Housing Whisper**: `灵魂洞窟 / Spirit Cavern` (`id=-1856199143`, bound to house `3396093204648316765`)
  - **Quest-gated Whisper**: `试炼中庭 / Crucible Atrium` (`id=-381559147`, condition `spokenAndUnspokenUpdate1Step050AwakenTheCrypt · State 2`)
- **Stripped (`chunkStatus == "stripped"`)**: `25` (Caylen, Cerim Reliquary, Sylvan Hollow, Ship Graveyard, Hogsmouth, Seroth's Vault, QA). **Never** expose stripped Whispers as warp targets or unlock targets.

### 1.2 Reading Live Unlock States — `READ_ONLY`
- **Disassembly Proof**:
  - `CerimWhisperAPI.IsActivated(Frame, EntityRef)` (ev. `0xB39350`) → `CerimWhisperAPI.IsActivated(Frame, CerimWhisperStaticInstanceData*)` (ev. `0xB393B0`) calls:
    1. `WorldStateAPI`/PrimeState getter (`0x8E16A0`) on `whisperStaticData + 0xE0` (`PrimeStateDefinition State`, size `0x28`).
    2. Checks returned `int64_t >= 1` (or `IsSacramentCerimWhisper` == `true`).
  - `0x8E16A0` calls `RealmContents.Get(frame)` (`0x8E16E4`), which reads:
    - `Frame + 0x198` (`m_qtnVerifiedData`; fallback `Frame + 0x1B8 -> +0x198`)
    - `-> +0x1E8` (`Quantum.RealmContents*`)
    - `-> +0x28` (`Quantum.PrimeStateCollection*`)
- **Exact Structs (Build `36823`)**:
  - `Quantum.PrimeStateCollection`: `+0x10 Values` (`List/Array` of `PrimeState`), `+0x18 m_indexes` (lookup map from `PrimeStateDefinition.Id`)
  - `Quantum.PrimeState` (natSz `0x10`, unboxed): `+0x00 Id`, `+0x08 Value` (`int64_t`: `0=False, 1=True`)
  - `Quantum.PrimeStateDefinition` (natSz `0x28`, unboxed): `+0x00 Id`, `+0x08 Name`, `+0x10 Type` (`0=Invalid, 1=Long, 2=Boolean, 3=DateTime`), `+0x18 DefaultValue`, `+0x20 PersistsFromInstancedRealm`
  - `Quantum.CerimWhisperStaticInstanceData` (managed class): `+0x58 Settings`, `+0x60 IsPrimary`, `+0x70 ContainingChunk`, `+0x78 FastTravelSpawnPoint`, `+0x80 House`, `+0x88 AllowWarpToSacrament`, `+0xE0 State` (`PrimeStateDefinition`)
  - `Quantum.CerimWhisperInstanceData` (unboxed VT, size `0x18`): `+0x00 FirstInteractingPlayer`, `+0x08 CurrentLevelExp`, `+0x10 Level`, `+0x14 UnlockedFeatures` (`WhisperFeatureUpgrades` bitmask: `Heal=1, FastTravelPoint=2, FocusHeal=4, StaminaBuff=8, RepairGear=16, DamageBuff=32`)
- **Status**: `READ_ONLY`. Pointer chain to `PrimeStateCollection` is 100% verified; exact internal layout of `m_indexes` and static mapping of all 31 active Whisper `PrimeStateDefinition.Id`s require one live read-only probe before implementing.

### 1.3 Unlock All Whispers — `DEFER`
- `CerimWhisperAPI.SetActivationState` (ev. `0x3AD5288`) writes `state + 1` to `PrimeStates` for `CerimWhisperStaticInstanceData.State`.
- **Why `DEFER`**: Writing `PrimeStates` directly without executing `CerimWhisperAPI.Activate` skips `EventPrimeStateUpdate`, fog-of-war/map marker sync, and special guards for **Spirit Cavern** (housing ownership) and **Crucible Atrium** (quest step gate). Needs live backup-save testing before exposing.

### 1.4 Fast Travel / Teleport to Whisper — `DEFER` (Raw cross-chunk = `UNSAFE`)
- Official teleport uses `Quantum.CerimWhisperTeleportPlayerCommand` (unboxed size `0x20`: `+0x00 HouseDestination`, `+0x08 InteractingWhisper`, `+0x10 WhisperDestination`, `+0x18 PlayAction`) → `FastTravelAPI.UseFastTravel` → `TeleportAPI.TeleportToPosition` → `PlayerTeleportationComponent` (unboxed size `0x220`: `+0x180 ResolvedPosition`, `+0x1B8 ResolvedRotation`, `+0x1C8 StartPlayerPosition`, `+0x1EC PlayerHero`, `+0x1F0 State`, `+0x21C HideLoadingScreen`, `+0x21E SkipFindSafeSpot`, `+0x21F SkipTransition`).
- **`Quantum.Transform3D`** (`Quantum.Engine.dll`, unboxed size `0x40`):
  - `+0x00 Position` (`FPVector3`: 3× `int64_t` Q48.16 meters = 24 bytes)
  - `+0x18 Rotation` (`FPQuaternion`: 4× `int64_t` Q48.16 = 32 bytes)
  - `+0x38 _positionTeleportFrame` (`int32_t`)
  - `+0x3C _rotationTeleportFrame` (`int32_t`)
- **Critical Safety Rule**: **NEVER** write `Transform3D.Position` across unloaded chunks — it causes instant fall-through/death loop and corrupts streaming state. A safe cross-chunk teleport must drive `PlayerTeleportationComponent` / `ForcedPlayerTeleportationSystem` (or issue `CerimWhisperTeleportPlayerCommand`), which is **`DEFER`** until a SimBridge command-queue path is designed and tested.

---

## 2. Danos Construction Projects (达诺斯建造项目)

### 2.1 Reading Active Projects — `READ_ONLY`
- `RealmContents` (`Frame.m_qtnVerifiedData (+0x198) -> +0x1E8`) holds:
  - `+0x20 BuilderProjectsProgress` (`Quantum.RealmBuilderProjectsProgressData*`)
    - `+0x10 ProjectsInProgress` (serialized active project list)
- Related config class: `Quantum.BuilderVendorProjectsData` (`+0x20 IsAvailable`, `+0x24 Source`, `+0x28 Projects`, `+0x30 VendorUpgradeBaseActivity`) and `Quantum.ProjectData` (`VendorUpgradeActivity`, `MinutesToCompleteProject`, `RequiredItems`, `IgnoreGlobalBuilderProjectTimerOverride`, `UnlockConditions`).
- **Status**: `READ_ONLY` (container chain verified; element struct inside `ProjectsInProgress` needs live inspection while a Danos project is actively constructing).

### 2.2 Instant-Finish Construction Timers — `DEFER`
- Runtime timer progression runs inside `Quantum.VendorUpgradeActivityDirector` (ev. `CheckProjectCompletion @ 0x3AE3FD4`, `CompleteConstructionWhenCovered @ 0x3AE4228`, `GetProjectsDurationReduction @ 0x3AE44E4`), comparing against `PersistentClock`.
- Note: F7 (free Danos material contributions) already works safely via [free-upgrades.md](free-upgrades.md), while **intentionally leaving construction time untouched**.
- **Workaround Check (Needs Testing!)**: Advancing `PersistentClock.GameTimeBase` forward might NOT finish projects if they track real UTC ticks (`RealTimeOffset`) instead of `GameTimeBase` — do NOT claim clock-skip finishes Danos until live-tested on a backup realm!
- **Status**: `DEFER` until live activity-entity inspection identifies the exact `startTime`/`duration` fields.

---

## 3. All-Vendors Instant Restock

### 3.1 Architecture & Relation to Finley
- Sacrament / regular vendors use **`Quantum.VendorInventoryRestockActivitySystem`** (`ActivitySystemType = 0x64 = 100`) and **`Quantum.VendorInventoryRestockDirector`** (`TryRestockVendor`).
- **Exact State Structs (Build `36823`)**:
  - `Quantum.VendorInventoryRestockActivitySystemState` (unboxed VT, size `0x04`): `+0x00 ForceRestockCount` (`int32_t`).
  - `Quantum.VendorRestockActivityState` (unboxed VT, size `0x08`): `+0x00 ActivityGuid` (`int64_t`).
  - `VendorAPI.GetForceRestockState` (ev. `0x39ECCE0`) reads `Frame.ActivitySystemGroup (+0x290) -> +0x88`, calls `ActivitySystem.GetEntity`, and reads `VendorInventoryRestockActivitySystemState` at `+0x3C`.
  - `VendorInventoryRestockActivitySystem.OnDailyReset` (ev. `0x3AE3DC4`) only resets `ForceRestockCount = 0` when `ActivitySystemType == 0x64`.
- **Relation to Finley**: **SEPARATE system!** `Quantum.ActivitiesRealmSerializedData` explicitly tracks `RareItemMerchantActivityPersistentStates` / `RareItemMerchantPersistentState` (and `MerchantRescueSystemPersistentState`) separately from `VendorInventoryRestockActivityPersistentStates`. See `docs/finley-world-memory-spec.md` (owned by `@re-finley`) for Finley's exact mechanics.

### 3.2 Classification
- **Read `ForceRestockCount`**: `READ_ONLY` (needs live verification of `ActivitySystemGroup + 0x88` dictionary entry layout).
- **Trigger Instant Restock of All Vendors**: `DEFER` — `VendorAPI.ForceRestockAllVendorInventories` (ev. `0x39EC7E4`) iterates active `VendorInventoryRestockDirector`s and calls `TryRestockVendor`. Zeroing `ForceRestockCount` alone only resets the force-restock fee/limit counter — it does **not** trigger restock without issuing `ForceVendorInventoryRestockPlayerCommand` (size `0x04`) or invoking `ForceRestockAllVendorInventories`.

---

## 4. Pestilence / Plague Outbreak (瘟疫/疫病区域)

### 4.1 Global Plague Level — `VERIFIED`
- **Disassembly Proof**: `PlagueSystem.GetGlobalPlagueLevel` (ev. `0x39A2A84`):
  ```asm
  mov rax, [rdx + 0x368]   ; Frame._globals
  mov rax, [rax + 0xAD8]   ; _globals_.PlagueState.GlobalPlagueLevel (FP Q48.16)
  sar rax, 0x10            ; integer plague level
  ret
  ```
- **Struct**: `Quantum.PlagueSystemState` at `Frame._globals (+0x368) + 0xAD8` (unboxed size `0x10`):
  - `+0x00`: `GlobalPlagueLevel` (`FP`, `int64_t`, divide by `65536.0`)
  - `+0x08`: `LastSpreadTickTime` (`int64_t`)
- **Classification**: `VERIFIED` (read-only recommended; do not mutate `GlobalPlagueLevel` blindly).

### 4.2 Active Outbreak Zone, Stage, Boss & Offer State — `READ_ONLY`
- Verified unboxed structs (Build `36823`):
  - **`Quantum.RunnableAreaActivitySystemState`** (unboxed size `0xC8`):
    - `+0x00`: `_ActivePlagueAmplifiers_` (fixed array)
    - `+0x40`: `_PendingOfferingOptions_`
    - `+0x80`: `_RunRewardModifiers_`
    - `+0xA0`: `CurrentLevelPlagueExp` (`int64_t` / `FP`)
    - `+0xA8`: `LastRunActivationTime` (`int64_t`)
    - `+0xB0`: `LastUpdateTime` (`int64_t`)
    - `+0xB8`: `ActivePlagueAmplifierCount` (`int32_t`)
    - `+0xBC`: `InfectionLevel` (`int32_t`)
    - `+0xC0`: `RunRewardModifierCount` (`int32_t`)
    - `+0xC4`: `CanStartOutbreak` (`uint8_t`)
    - `+0xC5`: `PlagueOfferingRefreshQueued` (`uint8_t`)
    - `+0xC6`: `RunAbandonmentCheckQueued` (`uint8_t`)
    - `+0xC7`: `TornEffigyOffered` (`uint8_t`)
  - **`Quantum.RunnableAreaActivityState`** (unboxed size `0x20`):
    - `+0x00`: `EnemyClearPercent` (`FP` / `int64_t`)
    - `+0x08`: `RunInitializationTime` (`int64_t`)
    - `+0x10`: `RunStartTime` (`int64_t`)
    - `+0x18`: `IsUnlocked` (`uint8_t`)
  - **`Quantum.RunnableAreaEscalationActivityState`** (unboxed size `0x30`):
    - `+0x00`: `BossActivity`
    - `+0x08`: `BossFightRun`
    - `+0x10`: `BossFightCoordinatorEntity` (`EntityRef`)
    - `+0x18`: `CurrentEscalationLevel` (`int32_t`)
    - `+0x1C`: `Deaths` (`int32_t`)
    - `+0x20`: `OverrideBossStageLevel` (`int32_t`)
    - `+0x24`: `BossSummonedTargetIds` (`QListPtr`)
    - `+0x28`: `KilledTargetIds` (`QListPtr`)
  - **`Quantum.StreamingNodeDangerLevelPersistentState`** (unboxed size `0x20`): `+0x00 NodeGuid`, `+0x08 PendingDangerLevel`, `+0x10 DangerLevelOverride`, `+0x18 IsDangerLevelOverriden`. (`PlagueSystem.GetMaxPlagueLevel` reads `Frame.StreamingSystem (+0x228) -> +0x60` and calls `GetDangerLevelForNode` using `Frame.m_sharedVerifiedData (+0x1A8)`).
- **Summon Pestilence**: `Quantum.SummonPestilencePlayerCommand` (size `0x04`) — `DEFER` (requires command queue injection).
- **Classification**: `READ_ONLY` (exact struct layouts verified; locating the live activity entity list in `ActivitySystemGroup` requires one live solo probe).

---

## 5. Realm Time-of-Day & Dynamic Weather — `VERIFIED`

Both systems live **directly inside `Frame._globals (+0x368)`** and are 100% pure-external with **zero hooks and zero injection**!

### 5.1 Realm Clock / Time-of-Day (`PersistentClockData`)
- **Location**: `Frame._globals (+0x368) + 0xA80` (unboxed size `0x28`)
- **Disassembly Proof**:
  - `PersistentClockSystem.GetCurrentTime` (ev. `0x875E5C` + `0x1785116`):
    - If `IsPaused != 0`, returns `GameTimeBase` (`+0x00`).
    - Otherwise returns `GameTimeBase + ticksElapsed(Frame.Number - GameTimeBaseFrame)`.
  - `PersistentClockSystem.GetNextTimeOfDay` (ev. `0xDCD348`):
    - **Ticks per day** = `0xC92A69C000` = **`864,000,000,000`** (exact .NET `TimeSpan` 100 ns ticks!)
    - **Ticks per hour** = `0x861C46800` = **`36,000,000,000`**
  - `PersistentClockSystem.SetGameTimeBase` (ev. `0xDCD3A0`):
    ```asm
    mov r8,  [rcx + 0x368]    ; Frame._globals
    mov [r8 + 0xA80], rdx     ; PersistentClock.GameTimeBase (int64_t)
    mov eax, [rcx + 0x28]     ; Frame.Number
    mov [r8 + 0xA98], eax     ; PersistentClock.GameTimeBaseFrame (int32_t)
    ret
    ```
- **Exact Unboxed Offsets (`_globals_ + 0xA80`)**:
  | Rel Offset | `_globals_` Offset | Type | Field |
  |---|---|---|---|
  | `+0x00` | `+0xA80` | `int64_t` | `GameTimeBase` (100ns ticks; `day = val / 864e9`, `hour = (val % 864e9) / 36e9`) |
  | `+0x08` | `+0xA88` | `int64_t` | `RealTimeOffset` |
  | `+0x10` | `+0xA90` | `int64_t` | `RealmRunTimeBase` |
  | `+0x18` | `+0xA98` | `int32_t` | `GameTimeBaseFrame` |
  | `+0x1C` | `+0xA9C` | `int32_t` | `SessionStartFrame` |
  | `+0x20` | `+0xAA0` | `uint8_t` | `IsPaused` (`1` = clock frozen, `0` = running) |
- **`Quantum.TimeOfDay` Enum (Build `36823`)**: `Day = 0`, `Dusk = 16`, `Night = 64`, `Dawn = 128`.
- **Safe Set Time-of-Day Algorithm (Verified + Predicted, solo realm)**:
  1. Read current `GameTimeBase` (`cur`) and compute `dayIndex = cur / 864_000_000_000LL` (preserve the day index so you don't rewind calendar days!).
  2. Target ticks: `newBase = dayIndex * 864_000_000_000LL + (int64_t)(targetHour * 36_000_000_000.0)` (suggested UI presets: Dawn `06:00`, Noon/Day `12:00`, Dusk `18:30`, Night `00:00`).
  3. On **both** `Verified` and `Predicted` frames: write `_globals_ + 0xA80 = newBase` and `_globals_ + 0xA98 = *(int32_t*)(frame + 0x28)`.
  - *Side-effect caution*: Keep `dayIndex` unchanged (or allow forward-only toggle) to avoid confusing elapsed-time timers if any compare `GameTimeBase` directly.
- **Classification**: `VERIFIED` (both Read/Set Time-of-Day and Clock Pause/Resume).

### 5.2 Dynamic Weather (`WeatherSystemState` + `DynamicWeatherSnapshot`)
- **Location**: `Frame._globals (+0x368) + 0xB28` (unboxed size `0x58`)
- **Disassembly Proof**:
  - `WeatherSystemState.ToDisplayedSnapshot` (ev. `0xDCD1A8`, `0xDCD1C8`) multiplies each 32-bit field by `0x37800000` (`1.0f / 65536.0f`) — confirming **all 8 snapshot fields are signed 32-bit Q16.16 fixed-point integers** (`0` = `0.0`, `0x8000` = `0.5`, `0x10000` = `1.0`)!
  - `IsRaining` (ev. `0x7E2834`): `Precipitation (+0x0C) > 0`.
  - `IsHeavyRain` (ev. `0x395EDF0`): `Precipitation (+0x0C) >= 0x8000`.
  - `IsFoggy` (ev. `0x395EDE4`): `Fogginess (+0x04) >= 0x8000`.
  - `IsStorming` (ev. `0x395EE68`): `Precipitation >= 0x8000 && WindStrength >= threshold`.
- **Exact Unboxed Offsets (`_globals_ + 0xB28`)**:
  | Rel Offset | `_globals_` Offset | Type | Field |
  |---|---|---|---|
  | `+0x00` | `+0xB28` | `AssetRef` (8B) | `GenerationConfig` |
  | `+0x28` | `+0xB50` | `int32_t` (Q16.16) | `CurrentSnapshot.CloudCover` |
  | `+0x2C` | `+0xB54` | `int32_t` (Q16.16) | `CurrentSnapshot.Fogginess` |
  | `+0x30` | `+0xB58` | `int32_t` (Q16.16) | `CurrentSnapshot.Plagued` |
  | `+0x34` | `+0xB5C` | `int32_t` (Q16.16) | `CurrentSnapshot.Precipitation` |
  | `+0x38` | `+0xB60` | `int32_t` (Q16.16) | `CurrentSnapshot.Temperature` |
  | `+0x3C` | `+0xB64` | `int32_t` (Q16.16) | `CurrentSnapshot.Thunderness` |
  | `+0x40` | `+0xB68` | `int32_t` (Q16.16) | `CurrentSnapshot.WindDirection` |
  | `+0x44` | `+0xB6C` | `int32_t` (Q16.16) | `CurrentSnapshot.WindStrength` |
  | `+0x48` | `+0xB70` | `int32_t` | `WeatherSeed` |
  | `+0x4C` | `+0xB74` | `int32_t` | `WeatherWindow` |
  | `+0x50` | `+0xB78` | `int32_t` | `WindWindow` |
  | `+0x54` | `+0xB7C` | `uint8_t` | `Enabled` (`0` = freeze dynamic updates, `1` = dynamic) |
  | `+0x55` | `+0xB7D` | `uint8_t` | `ProjectSplashActive` |
- **Safe Presets (both frames)**: To lock Clear / Rain / Heavy Storm / Dense Fog / Plague Sky, write `Enabled = 0` (`+0xB7C`) and write the 8 Q16.16 snapshot ints (`+0xB50..+0xB6C`). Save original `Enabled` and restore `Enabled = 1` on "Auto Weather" or trainer exit!
- **Classification**: `VERIFIED`.

---

## 6. Extended Live Hero Combat Telemetry

### 6.1 Simulation & Difficulty Telemetry — `VERIFIED`
- `Frame + 0x28` (`int32_t`): `Frame.Number` (Sim Tick)
- `Frame._globals (+0x368) + 0x298` (`int32_t`): `GameTick`
- `Frame._globals (+0x368) + 0x2A8` (`FP`, `int64_t`): `GameTimeScale`
- `Frame._globals (+0x368) + 0xB98` (`uint8_t`): `RealmDifficultyLevel` (`0=EasyPathOfResolve, 1=MediumPathOfCinders, 2=HardPathOfTorment`)

### 6.2 `Quantum.PoiseComponent` (unboxed size `0x28`) — `VERIFIED`
| Unboxed Offset | Type | Field | Notes |
|---|---|---|---|
| `+0x00` | `FP (int64_t)` | `m_interruptionAmount` | Current interruption buildup |
| `+0x08` | `FP (int64_t)` | `m_interruptionFreezeCooldown` | |
| `+0x10` | `FP (int64_t)` | `m_staggerAmount` | Current stagger buildup |
| `+0x18` | `FP (int64_t)` | `m_staggerFreezeCooldown` | |
| `+0x20` | `uint8_t` | `m_infiniteEnabled` | `1` = skips BOTH `ApplyStagger` & `ApplyInterruption`! |

- Max Stagger (`PoiseComponent.get_MaxAmount @ 0x3A4510C`): `StaggerConfigData::static_fields + 0x00` (`FP`).
- Config defaults (`open beta/quantum/beta-fields.jsonl`): `StaggerDecayRate = 5.0/s`, `StaggerFreezeTime = 1.0s`, `InterruptionDecayRate = 25.0/s`, `InterruptionFreezeTime = 4.0s`.

### 6.3 `Quantum.HeroComponent` Extended Fields (unboxed size `0xCD8`) — `VERIFIED`
| Unboxed Offset | Type | Field | Notes |
|---|---|---|---|
| `+0x9C8` | inline array | `_NearbyStreamingLocations_` | Nearby loaded streaming zones |
| `+0xC18` | `FP (int64_t)` | `ExpMultiplier` | Q48.16 |
| `+0xC28` | `FP (int64_t)` | `LoadRatio` | Q48.16 (`0.25` = 25%) |
| `+0xC38` | `FP (int64_t)` | `MovementSpeedMultiplier` | Q48.16 (`0x10000` = `1.0x`) |
| `+0xC50` | `FP (int64_t)` | `TimePlayed` | |
| `+0xCA4` | `uint32_t` | `Flags` | `SelfInCombat=0x1000, AllyInCombat=0x2000, IsInBuildZone=0x400, IsHardcore=0x200, RespawnsAtWhisper=0x80` |
| `+0xCA8` | `uint32_t` | `DebugFlags` | `VendorCheat=0x01, KeepItemsOnDeath=0x02, LockHeroForTeleport=0x04, Instagib=0x08, IgnoreItemRequirements=0x20, ForceTornDrops=0x40` |
| `+0xCB0` | `int32_t` | `WeightClass` | `0=Fast, 1=Normal, 2=Heavy, 3=Encumbered` |

**Verified `EquipmentConfigData.WeightClassBalance` Thresholds**:
| `WeightClass` | Load Ratio Threshold | Stamina Recovery Mult | Move Speed Mult |
|---|---|---|---|
| `0` (`Fast` / Light) | `<= 0.25` (25%) | `1.00x` | `1.10x` |
| `1` (`Normal`) | `<= 0.50` (50%) | `0.90x` | `1.00x` |
| `2` (`Heavy`) | `<= 0.75` (75%) | `0.60x` | `0.90x` |
| `3` (`Encumbered`) | `> 0.75` (`<= 10.00`) | `0.40x` | `0.80x` |

### 6.4 All 155 Hero Stats (`Quantum.StatsComponent._Stats_`) — `VERIFIED`
- **Layout**: `StatsComponent + 0x00` contains **`155` inline `Quantum.PackedStatValue` entries** (stride **`0x08`**, total `0x4D8` bytes, verified by `StatsComponent.get_Stats @ 0x934A73`: `stride=8, count=0x9B=155`). Indexed **directly** by `Quantum.StatType` enum integer value!
- **Exact Bit-Level Unpacker** (disassembly-verified verbatim from `PackedStatValue.Unpack @ 0x805AA0..0x805B17`):
  ```cpp
  struct UnpackedStat {
      int64_t baseFP;    // Q48.16 raw value
      int64_t pctFP;     // Q48.16 multiplier (0x10000 = 1.0x)
      int64_t compPctFP; // Q48.16 compounding multiplier (0x10000 = 1.0x)
  };
  inline UnpackedStat UnpackStat(uint64_t raw8) {
      uint32_t b = static_cast<uint32_t>(raw8 & 0xFFFFFFFFULL);
      int64_t base = static_cast<int64_t>(b & 0x03FFFFFFU) << ((b >> 26) & 0x1FU);
      if (b & 0x80000000U) base = -base;

      uint16_t cp = static_cast<uint16_t>((raw8 >> 32) & 0xFFFFU);
      int64_t comp = static_cast<int64_t>(cp & 0x07FFU) << ((cp >> 11) & 0x0FU);
      if (cp & 0x8000U) comp = -comp;

      uint16_t p = static_cast<uint16_t>((raw8 >> 48) & 0xFFFFU);
      int64_t pct = static_cast<int64_t>(p & 0x07FFU) << ((p >> 11) & 0x0FU);
      if (p & 0x8000U) pct = -pct;

      return { base, kFpOne + pct, kFpOne + comp };
  }
  inline double EvalStatDisplay(uint64_t raw8) {
      auto s = UnpackStat(raw8);
      // Note: percentage-based stats should cross-check against in-game sheet during Wave 2 live QA
      double v = (double)s.baseFP / 65536.0;
      v *= (double)s.pctFP / 65536.0;
      v *= (double)s.compPctFP / 65536.0;
      return v;
  }
  ```
- **Key `Quantum.StatType` Indices (Build `36823`)**:
  | Stat Name | Index | Stat Name | Index |
  |---|---:|---|---:|
  | `MaxHealth` | `0` | `PhysicalArmor` | `3` |
  | `MaxStamina` | `1` | `ElementalArmor` | `36` |
  | `MaxFocus` | `2` | `FireArmor` | `24` |
  | `EquipmentLoad` | `6` | `IceArmor` | `27` |
  | `EquippedWeight` | `53` | `LightningArmor` | `25` |
  | `Armor` | `108` | `PlagueArmor` | `26` |
  | `PoiseDefense` | `55` | `MovementSpeed` | `45` |
  | `CriticalDamage` | `21` | `AttackSpeed` | `72` |
  | `CriticalDamageChance` | `23` | `Speed` | `71` |
  | `OverallDamageDealt` | `30` | `Damage` | `11` |
  | `PoiseDamage` | `12` | `StaggerDamage` | `65` |
  | `IncomingExperience` | `57` | `IncomingClassInsight` | `129` |
  | `ItemDrop` | `126` | `ChanceToNotConsumeConsumable` | `145` |

### 6.5 Active Zone / Region Name — `READ_ONLY`
- **Recommended zero-risk path**: Read `Transform3D.Position` (unboxed `+0x00`, 3× `int64_t` Q48.16 meters) and match nearest Whisper/Region polygon from `open beta/atlas/whispers.tsv` (pure static lookup, works even while loading!).
- Optional view-layer alternative: `Moon.Zones.ZonesAPI` (`__forsaken.dll`, `+0x20 Zones`, `+0x28 Positions`) — Unity managed strings, heavier pointer walk.

---

## 7. Safe Restorable QoL Toggles (`NO F8 / NO F9!`)

All `VERIFIED` toggles below plug cleanly into the existing `SimBridge v6`/`v7` per-frame ownership-bit model ([src/toggle_update.S](../src/toggle_update.S)): save ownership bits independently for `Verified` and `Predicted`, check owner `HWND`/`PID`/`TID`, and clear **only** trainer-owned bits on toggle-off/exit/crash.

1. **Infinite Poise / Uninterruptible** — **`VERIFIED`**
   - Target: `PoiseComponent` (dynamic `ComponentTypeId` `"PoiseComponent"`), unboxed offset **`+0x20` (`m_infiniteEnabled`)**, mask `0x01`.
   - **Disassembly Proof**:
     - `PoiseComponent.ApplyStagger` (`0x7E3AAB`): `cmp byte [rbp+0x20], 0; jz proceed; ret`
     - `PoiseComponent.ApplyInterruption` (`0x7E3B7D`): `cmp byte [rsi+0x20], 0; jz proceed; ret`
   - Exact same native pattern as F1–F3! Zero knockback/stagger/interrupt!
2. **Instagib / 1-Hit Kill** — [Build `37081`](build-37081.md), local solo only
   - Static analysis and read-only runtime checks confirm bit `0x08` in `HeroComponent.DebugFlags` (`+0xCA8`). The Instagib branch in `DamageResolverSystem.ApplyDamage` writes the target’s current HP to `DamageResponse.AmountRaw` (`+0x08`). The game then deducts damage using `AmountTaken` (`+0x10`), so the flag alone can leave ordinary damage unchanged.
   - The trainer resolves the method through IL2CPP and validates the branch at runtime. Unknown builds or mismatched instructions keep the toggle unavailable. While enabled, the trainer redirects only that write to `AmountTaken`. The frame callback restores the instruction when the toggle turns off or the trainer window disappears.
   - **Combat test pending.** Check that a weak hit kills an unprotected ordinary enemy while enabled and that normal damage resumes after disabling or exiting the trainer. Verify that shields, immunity and death prevention still apply. Disable before scripted multi-phase bosses to avoid skipping transitions.
3. **Ignore Item Requirements** — **`VERIFIED`**
   - Target: `HeroComponent` (`+0xCA8 DebugFlags`), bit **`0x20`** (`HeroComponentDebugFlags.IgnoreItemRequirements`).
   - *Reminder: **`0x20` (`32`)**, NOT `0x10`!*
4. **Force Torn Drops *(bonus Open Beta feature)*** — **`VERIFIED`**
   - Target: `HeroComponent` (`+0xCA8 DebugFlags`), bit **`0x40`** (`HeroComponentDebugFlags.ForceTornDrops`).
5. **Keep Items on Death *(bonus Open Beta feature)*** — **`VERIFIED`**
   - Target: `HeroComponent` (`+0xCA8 DebugFlags`), bit **`0x02`** (`HeroComponentDebugFlags.KeepItemsOnDeath`).
6. **Ignore Trait Requirements *(bonus)*** — **`VERIFIED`**
   - Target: `Frame._globals (+0x368) + 0xB9C` (`uint8_t`). Snapshot original value before enabling; restore original value on toggle-off/exit.
7. **Lossless Fishing *(bonus)*** — **`VERIFIED`**
   - Target: `Frame._globals (+0x368) + 0xB9D` (`uint8_t`). Restore original on toggle-off/exit.
8. **Rare-Only Fishing *(bonus)*** — **`VERIFIED`**
   - Target: `Frame._globals (+0x368) + 0xB9E` (`uint8_t`). Restore original on toggle-off/exit.
9. **Move Speed Multiplier** — **`DEFER`**
   - Field `HeroComponent + 0xC38` (`MovementSpeedMultiplier`, FP Q48.16) is verified, but we have not yet confirmed whether `StatsSystem.Update` overwrites it every tick or only on equip/buff recalculation.
10. **Weightless / Force Light Roll** — **`DEFER`**
    - `HeroComponent.WeightClass` (`+0xCB0`) and `LoadRatio` (`+0xC28`) are verified; `StatsSystem.Update` recomputes both from `StatsComponent._Stats_[6]` (`EquipmentLoad`) and `[53]` (`EquippedWeight`). Needs live test of whether overriding `+0xCB0 = 0` & `+0xC28 = 0` per tick via SimBridge cleanly grants Fast Roll + `1.10x` speed without UI jitter.
11. **Zero Fall Damage (Standalone)** — **`DEFER`**
    - `CharacterComponent.FallDamageToDeliver` (`+0x00`, FP Q48.16) and config (`FallDamageStartHeight = 7.5 m`, `FallKillHeight = 10.0 m`, `FallDamageMultiplier = 0.5`) are verified. Existing **F1 (Lock HP) + F4 (Prevent Death)** already prevent all HP loss and death from falls; standalone zeroing needs live test.
12. **Always Crit** — **`DEFER`**
    - `DebugToggleableFlags.AlwaysCrit = 128` exists in `DebugToggleableFlags`, but the exact target backing field inside `DebugToggleableAPI.SetToggle` has not yet been traced in Build `36823`.

### Other Exciting Open Beta Mechanics Spotted (Future Research)
- **`TreasureGoblinSystemPersistentState`** (`CurrentActivity`, `LastSpawnTime`) — Open Beta contains a Treasure Goblin world activity!
- **`RealmDifficultyLevel`** (`_globals_ + 0xB98`, `0=EasyPathOfResolve, 1=MediumPathOfCinders, 2=HardPathOfTorment`) — live realm difficulty read (and potentially solo-safe switch via `ChangeRealmDifficultyCommand`).
- **`RepairAllEquipmentPlayerCommand`** — 1-click repair all gear (currently handled via item durability edits in inventory).
- **`DebugToggleableFlags.ForceQuickStep` (`1ULL << 42`)** — forces quickstep dodge regardless of weight class (storage field untraced).
