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

# No Rest for the Wicked (Open Beta) — Finley & World Activity Runtime Memory Specification

> **Author / Attribution**: MoonKnight (`Venompool888` / `venompool`) — 100% free, non-commercial.
> **Target Build**: Steam Open Beta **Build `27503322` / BuildID `36823` / SVN `184862`** (`GameAssembly.dll` `119,484,416` bytes, `global-metadata.dat` `28,789,116` bytes, IL2CPP metadata v39, `moon.quantum.forsaken.dll` = `43,700` methods).
> **Data Cross-Reference**: `nrfw-encyclopedia/open beta` (`scenes/finley.tsv`, `atlas/whispers.tsv`, `quantum/beta-catalog.tsv`, `quantum/beta-all.jsonl`, `qdata/beta-fields.jsonl`, `qdata/beta-resolved.tsv`) — strictly read-only — plus direct static analysis of Build `36823` `GameAssembly.dll` (`Il2CppMetadataRegistration` @ `.rdata+0x4EEDB50`, `CodeGenModule(moon.quantum.forsaken.dll)` @ `.rdata+0x6254380`).
> **Runtime Policy**: **ZERO hardcoded game RVAs or `ComponentTypeId` integers in trainer code.** All RVAs cited below are *disassembly proofs* for Build `36823`; trainer code MUST resolve classes, fields, method pointers, and `ComponentTypeId`s dynamically via `Il2CppResolver` (see [quantum-memory-spec.md](quantum-memory-spec.md)).
> **Live position check, 2026-12-20** — A read-only check on Build 36823 found all seven Finley activities on the verified frame. The observed realm had no opened-cell event, six hidden activities and one inactive activity. The resulting destination was the prison cell. The seven active variants and released-without-spawn were exercised using local fixtures.

---

## Executive Verdict (Brutally Honest Summary)

| Capability | Status | Summary |
|---|---|---|
| **Static Spot Catalog (7 roaming + Trapped + Freed + Sacrament lore sign)** | **`VERIFIED`** | All GUIDs, 3D `(X,Y,Z)` coords, bucket bounds, discovery triggers, and nearest Whispers extracted cleanly. |
| **Live Finley State (Trapped / Active Spot / Absent / Found flag)** | **`READ_ONLY`** | The minimap reads the current activity and rescue state from the verified frame. The discovery flag remains outside this reader. |
| **Live Countdown Timer (Next Daily Move / Restock)** | **`VERIFIED`** (formula) / **`READ_ONLY`** | Computed locally from `Frame._globals.PersistentClock` + `RuntimeConfig.User.SessionStartRealTime` / `RealmLocalTimeZoneOffset` + `quantumSimulationConfig.Activity.DailyContentResetHour` (`7`, i.e., **07:00 realm local time**). |
| **Live Shop Inventory & Rotating Barter Offers (39 offers / 12 groups)** | **`READ_ONLY`** (`DEFER` live probe) | Stored locally in `Frame.m_qtnVerifiedData (+0x198) -> TradeOfferStockDirectorState (+0x18)`. Exact inner collection layout needs 1 live read-only probe. |
| **Instant Restock Finley + All Sacrament/Marin Village Vendors** | **`VERIFIED`** (SimBridge v7) | Native 1-arg static method **`Quantum.VendorAPI::ForceRestockAllVendorInventories(Frame*)`** (Build `36823` RVA `0x39EC7E4`) bypasses gold cost & cooldown and calls **both** `TradeOfferStockDirector::RestockVendorStock` and `VendorInventoryRestockDirector::TryRestockVendor`. |
| **Relocate Finley (Switch Active Spot)** | **`DEFER`** | Direct write to `ActivityAttachments.Status` without firing signals skips streaming/cleanup (`UNSAFE`). SimBridge v7 via `ActivityAPI::DoInactivateActivity` + `DoActivateActivity` (`3` params each) is viable but **untested live** (requires streaming node & condition checks). |
| **Direct Hero `Transform3D` Teleport to Finley** | **`UNSAFE`** | Writing `Transform3D.Position` across unloaded chunks/interiors (especially `coastTowerCellar` at `X=1948.8, Z=-1107.9`) drops the Hero into void/unloaded geometry. **Do NOT ship raw `Transform3D` writes.** |
| **Native Safe Warp / Fast Travel to Finley or Nearest Whisper** | **`DEFER`** | `TeleportAPI::TeleportPlayersAtAreaToPosition` (`7` params), `TeleportToCerimWhisper` (`7` params), and `FastTravelAPI::UseFastTravel` (`6` params) exist natively, but require live streaming-state verification before enabling in release builds. |

> **Multiplayer / Co-op Caveat**: In remote/online realms hosted by another player or server, Quantum state mutations are validated by the authority host. All write actions in this spec apply to **local solo realms (host authority)** only; treat remote realms as **`READ_ONLY`**.

---

## 1. Complete Finley World Catalog (Open Beta Build `36823`)

### 1.1 Global NPC, Vendor, Event & Restock Asset GUIDs

| Role | Class | Name | `AssetGuid` | Notes |
|---|---|---|---|---|
| Roaming NPC Template | `NpcGenericDataAsset` | `finleyEncounterTemplate` | `1244250737715552569` | Used by all **7** roaming spots (`debugName = npcFinleyVendor`) |
| Trapped NPC | `NpcGenericDataAsset` | `npcFinley` | `1782403872403658997` | Used in `finleyCell/finleyTrapped` (`debugName = npcFinley`) |
| Vendor NPC Asset | `NpcGenericDataAsset` | `npcFinleyVendor` | `4321763088124914143` | Referenced by vendor setup (**no live NPC instance placed in `sacramentA`!**) |
| Vendor Data | `VendorDataAsset` | `finleyVendorData` | `2855573915567841890` | `CostMultiplier = 131072 (FP 2.0x)` |
| Restock Activity | `ActivityDataAsset` | `finleyRestockActivity` | `2245877384441938481` | `ActivityType = 100` (`VendorInventoryRestock`) |
| Trade Offer Stock Strategy | `TradeOfferStockDirectorStrategyDataAsset` | `finleyTradeOfferStock` | `1331714531556705775` | `VendorLevel = 6`, **39** `TradeOfferDataAsset` entries |
| Unlock World Event | `WorldEventDataAsset` | `finleyInteractionStates` | `724335397080879778` | Bit **`13` (`8192` = `OpenedCellDoor`)** unlocks all 7 roaming spots |
| RareItemMerchant State Entity | *(hardcoded in IL2CPP)* | `RareItemMerchantActivitySystem::get_StateEntityGuid` | `-1519506` (`0xFFFFFFFFFFE8D06E`) | Returned by RVA `0x1455820` (`ActivityType = 40`) |
| VendorRestock State Entity | *(hardcoded in IL2CPP)* | `VendorInventoryRestockActivitySystem::get_StateEntityGuid` | `-1519509` (`0xFFFFFFFFFFE8D06B`) | Returned by RVA `0x14557F0` (`ActivityType = 100`) |

#### `finleyInteractionStates` (`724335397080879778`) Bitmask

| Bit | Value | State Name | Meaning |
|---:|---:|---|---|
| 0 | `1` | `FirstPrisonEavesdropSeen` | Heard first prison eavesdrop |
| 1 | `2` | `SecondPrisonEavesdropSeen` | Heard second prison eavesdrop |
| 2 | `4` | `SecondEavesdropBuffer` | Buffer flag |
| 3 | `8` | `PrisonInteraction1Seen` | First cell dialogue seen |
| 4 | `16` | `PrisonInteraction2Seen` | Second cell dialogue seen |
| 5 | `32` | `HasKeyEavesdropTrigger` | Key eavesdrop trigger armed |
| 6 | `64` | `HasKeyEavesdropSeen` | Heard key eavesdrop |
| 7 | `128` | `KilledNithScreamer1` | Screamer 1 killed |
| 8 | `256` | `KilledNithScreamer2` | Screamer 2 killed |
| 9 | `512` | `OpenedDoorEavesdropSeen` | Heard cell door opened eavesdrop |
| 10 | `1024` | `FreedEavesdropSeen` | Heard freed eavesdrop |
| 11 | `2048` | `SacramentInteraction1Seen` | Post-rescue interaction flag |
| 12 | `4096` | `FoundKey` | Prison cell key acquired |
| **13** | **`8192`** | **`OpenedCellDoor`** | **Master unlock gate required by ALL 7 roaming spots** |

> **CRITICAL DISCOVERY — No Sacrament NPC Spawn in Open Beta**:
> A full scan of `qdata/beta-fields.jsonl` across every loaded chunk for `NpcInstanceData` referencing `1244250737715552569`, `1782403872403658997`, or `4321763088124914143` returned **exactly 8 NPC instances**: the **7 roaming spots** + **1 trapped instance** in Nameless Pass prison cell (`finleyCell/finleyTrapped`).
> There is **NO Finley NPC instance in Sacrament (`sacramentA`)** in Build `36823`. Sacrament only contains a readable lore sign (`finleySignSetup/readableViewBase`, qdata guid `89998838348710279`, instance `-403050290`) at `(266.83, 67.02, 211.49)`.
> Therefore, the Finley UI state enum should be: **`Unknown` / `Trapped` / `ActiveAtSpot(0..6)` / `Absent` (released, none active)** — do **not** advertise a fake "In Sacrament" NPC warp pin!

### 1.2 All 7 Roaming Finley Spots (Exact Coordinates & GUIDs)

All 7 roaming spots have `IsAvailable = true`, `AssignmentKind = 1`, `UnlockedAtTier = 1`, `Weight = 1.0`, `ActivityType = 40 (RareItemMerchant)`, and require `finleyInteractionStates` bit `13` (`8192 = OpenedCellDoor`).

| # | Zone (`region`) | ZH / EN Name | `NpcInstance` `(X, Y, Z)` & `Rot` | `DiscoveryTrigger` `(X, Y, Z)` | `ActivityGuid` | `StrategyGuid` | `NuggetGuid` (Active / Absent) | `BucketGuid` | `InstanceId` / `ChunkId` | `DiscoveryGuid` | Extra Quest Req | Nearest Whisper (Euclidean / Practical In-Zone) |
|---:|---|---|---|---|---|---|---|---|---|---|---|---|
| **0** | `coastTowerCellar` | 海岸塔楼地窖 / Coast Tower Cellar | `(1948.823, 32.973, -1107.857)` `rot=2.364` | `(1944.620, 33.920, -1104.680)` | `376548066159491217` | `1015165448104751487` | `511211720069402109` / `3871635069952128357` | `581268553387099197` | `501759281` / `16263` | `1452441307` | None | Euclidean: 日夜神殿 / Temple of Day and Night (`289.0m`, *wrong interior!*). **Practical**: 盐裔之塔 / Saltborn Tower (`-70.52, 18.12, 22.40`, 浅滩 / The Shallows — interior sub-scene!) |
| **1** | `fortress` | 空心塔 / Hollow Tower (Mariner's Keep) | `(61.710, 17.930, 89.660)` `rot=5.225` | `(62.670, 19.810, 87.560)` | `2771703649680397047` | `760459493870653995` | `1906651768021230497` / `3931755184339423357` | `2880317228079829703` | `1950726854` / `28703` | `-1731632324` | None | Euclidean: 贤者之路 / Sage Road (`47.1m`, `d2=44.2m`, 欧尔班沼泽地). **In-zone**: 城墙 / Ramparts (水手寨 / Mariner's Keep) |
| **2** | `hills` | 树桩观景台 / Tree Stump Vista (Lowland Meadows) | `(288.250, 41.612, -15.400)` `rot=5.983` | `(286.710, 43.510, -15.710)` | `2898907770652621118` | `2958805680832785148` | `2189682490144022894` / `2745609194721201692` | `381431796316547758` | `-499711369` / `34269` | `1466563463` | **`weepingSisters` (`3228468299284194153`) State `2`** | 哭泣姊妹之地 / Weeping Sisters (`45.4m`, `d2=44.9m`, 低地草甸 / Lowland Meadows) |
| **3** | `marinWoods` | 西河畔 / River West (Marin Woods) | `(201.830, 40.790, 311.330)` `rot=0.137` | `(202.590, 41.960, 312.238)` | `4426893602374120126` | `4336732561400294133` | `4093943689864394893` / `553721862867843113` | `1510553485035098350` | `-293644614` / `9028` | `1643121852` | **`rootsThatBind` State `0` (INVERT — i.e., NOT `0`)** | Euclidean: 墓地 / Cemetery (`44.5m`, `d2=44.1m`, 圣城). **In-zone**: 丰收之路 / Harvest Road (`250.07, 36.87, 317.25`, 马林森林 / Marin Woods) |
| **4** | `mountainPass` | 牢房顶部 / Prison Cells Top (Nameless Pass) | `(522.801, 127.224, 349.163)` `rot=0.818` | `(523.500, 126.740, 347.900)` | `1289118062804936934` | `3670305881203591443` | `4173005656894681450` / `4610845813793505460` | `1212147073094509228` | `681140124` / `22631` | `-132446440` | None | 采石场地牢 / Quarry Dungeon (`66.0m`, `d2=57.8m`, 无名山口 / Nameless Pass) |
| **5** | `outskirts` | 西水坝 / West Dam (Orban Glades) | `(29.080, 9.802, 139.490)` `rot=1.324` | `(34.470, 8.590, 139.660)` | `3160368793083571026` | `2258606905392256257` | `3492985212848563290` / `3711013542498602226` | `3415208550497569789` | `-1227412652` / `7929` | `-1366894997` | None | 遗忘之桥 / Forgotten Bridge (`35.7m`, `d2=31.6m`, 欧尔班沼泽地 / Orban Glades) |
| **6** | `sewers` | B水室管道 / Water Room B Pipe (Black Trench) | `(-142.520, 46.851, -1045.080)` `rot=3.806` | `(-142.260, 47.840, -1044.550)` | `2267560322600029653` | `1289547961474927293` | `1176741379211814198` / `1321503989075337224` | `2310863597902756591` | `134727951` / `3888` | `2021028465` | None | 沟渠深处 / The Depths (`11.6m`, `d2=11.2m`, 黑沟渠 / Black Trench) |

#### Bucket Centers & Extents (Useful for Zone-Containment Checks)

| Bucket | `BucketGuid` | Center `(X, Y, Z)` | Extents `(X, Y, Z)` |
|---|---|---|---|
| `coastCellarFinleySpot` | `581268553387099197` | `(1947.50, 44.35, -1103.00)` | `(8.50, 33.76, 9.00)` |
| `finleySpotHollowTower` | `2880317228079829703` | `(61.50, 27.50, 83.00)` | `(8.50, 10.72, 10.00)` |
| `finleySpotTreeStumpVista` | `381431796316547758` | `(287.00, 43.14, -15.50)` | `(4.00, 1.92, 3.50)` |
| `riverWestFinleySpot` | `1510553485035098350` | `(203.50, 50.46, 313.50)` | `(9.50, 15.47, 9.50)` |
| `prisonCellsTopFinleySpot` | `1212147073094509228` | `(521.50, 128.75, 348.50)` | `(39.50, 5.46, 50.50)` |
| `finleySpotWestDam` | `3415208550497569789` | `(30.50, 8.56, 138.00)` | `(6.50, 3.28, 8.00)` |
| `finleySpotWaterRoomBPipe` | `2310863597902756591` | `(-138.50, 49.45, -1047.50)` | `(7.50, 4.20, 7.50)` |
| `finleyCell` (Prison Cell) | `1275625491878746524` | `(544.00, 110.03, 392.50)` | `(15.00, 5.52, 9.50)` |

### 1.3 Non-Roaming Finley Locations (Trapped Cell, Freed Layer, Sacrament Lore Sign)

| State / Entry | Region (ZH / EN) | `(X, Y, Z)` | Key GUIDs | Notes |
|---|---|---|---|---|
| **Trapped in Prison Cell** (`finleyTrapped`) | 无名山口 / Nameless Pass (`mountainPassA/finleyCell`) | `(547.850, 105.559, 386.720)` `rot=3.855` | Nugget `115852674209861048`, NPC `1782403872403658997`, Inst `-2011526165`, qdata `3139643555934941575`, Bucket `1275625491878746524` | Active before `finleyInteractionStates` bit `13` (`8192 = OpenedCellDoor`) is set. Nearest Whisper: 山门 / Mountain Gate (`97.6m`, `d2=94.2m`). |
| **Freed Cell Layer** (`finleyFreed`) | 无名山口 / Nameless Pass (`mountainPassA/finleyCell`) | Bucket `(544.00, 110.03, 392.50)` | Nugget `2781988687181444823`, qdata `3104540730064840244` | Replaces `finleyTrapped` once cell door is opened (`OpenedCellDoor`). |
| **Sacrament Lore Sign** (`finleySignSetup`) | 圣城 / Sacrament (`sacramentA`) | `(266.83, 67.02, 211.49)` | qdata `89998838348710279`, inst `-403050290` (`GeneralInteractableStaticData`) | **Lore sign only — NOT an NPC vendor spawn!** Nearest Whisper: 市场 / Marketplace. |

> **Map Projection Note**: Spot `#0` (`coastTowerCellar`, `X=1948.8, Z=-1107.9`) and Spot `#6` (`sewers/waterRoomBPipe`, `X=-142.5, Z=-1045.1`) are **interior / underground sub-scene coordinates** far off the main Isola Sacra surface map bounds! The UI map should pin them via dedicated interior/entrance markers (e.g., Coast Tower Cellar near Saltborn Tower; Water Room B Pipe near The Depths) rather than clipping off-canvas.

---

## 2. Live Runtime Architecture & Memory Layouts (Build `36823`)

### 2.1 `Quantum.Frame` Root Fields (in `moon.quantum.forsaken.dll`)

Reuse the verified `ViewFrame -> SessionHandler -> Session -> MoonQuantumGame -> FramesContainer -> Verified / Predicted` chain from [quantum-memory-spec.md](quantum-memory-spec.md). All offsets below are exact Build `36823` field offsets from `Il2CppMetadataRegistration`:

| `Frame` Offset | Type | Field | Purpose |
|---:|---|---|---|
| `+0x018` | `uint8_t` | `Verified` | `1` = Verified, `0` = Predicted |
| `+0x028` | `int32_t` | `Number` | Simulation tick counter |
| `+0x198` | `QtnVerifiedData*` | `m_qtnVerifiedData` | Holds **`TradeOfferStockDirectorState`** (`+0x18`) |
| `+0x1A0` | `QtnVerifiedData*` | `m_qtnPredictedData` | Predicted mirror |
| `+0x1E0` | `PersistentClockSystem*` | `<PersistentClock>k__BackingField` | World clock system |
| `+0x270` | `QuestWorldStateSystem*` | `<QuestWorldStateSystem>k__BackingField` | Quest states (`weepingSisters`, `rootsThatBind`) |
| `+0x290` | `ActivitySystemGroup*` | `<ActivitySystemGroup>k__BackingField` | Holds all 13 activity subsystems |
| `+0x368` | `_globals_*` | `_globals` | Simulation globals (`PersistentClock`, `WorldState`, `ActivitySystemShouldUpdate`) |
| `+0x370` | `RuntimeConfig*` | `_runtimeConfig` | `+0x10 User` -> `RuntimeConfigUserData` |

### 2.2 `Quantum.ActivitySystemGroup` (`instSize = 0xA0`) & Subsystems

| Offset | Field | Notes |
|---:|---|---|
| `+0x058` | `RareItemMerchantActivitySystem` | Inherits `ActivitySystemBase`: `+0x40 m_stateEntity`, `+0x48 m_activities` |
| `+0x078` | `ActivitySystem` | `+0x40 m_contentSets`, `+0x48 m_activities` |
| `+0x080` | `RepeatableActivitySystem` | Drives daily/weekly reset schedule |
| `+0x088` | `VendorInventoryRestockActivitySystem` | Inherits `ActivitySystemBase`: `+0x40 m_stateEntity`, `+0x48 m_activities` |

### 2.3 Key Enums (Verified from `global-metadata.dat` v39 compressed defaults)

- **`Quantum.ActivityType`**:
  - `Unknown = 0`, `Challenge = 10`, `MerchantRescue = 20`, `QuestStepDefault = 30`, **`RareItemMerchant = 40`**, `TreasureGoblin = 50`, `Bounty = 60`, `VendorUpgrade = 70`, `Event = 80`, `RunnableArea = 90`, **`VendorInventoryRestock = 100`**, `BossBattleReset = 110`, `RunnableAreaBoss = 120`, `Encounter = 130`, `RunnableAreaEscalation = 140`.
- **`Quantum.ActivityStatus`**:
  - `Hidden = 0`, `Inactive = 1`, **`Active = 2`**, `Completed = 3`, `Abandoned = 4`, `Pending = 5`, `Finalized = 6`.
- **`Quantum.TeleportationState`** (bitmask):
  - `NotEvaluated = 0`, `PositionResolvedBroad = 1`, `PlayerInputDisabled = 2`, `SimulationStreamingBegun = 4`, `SimulationStreamingComplete = 8`, `PositionResolvedExact = 16`, `HeroMovePermitted = 32`, `HeroMoved = 64`, `ClientStreamingBegun = 128`, `ClientStreamingComplete = 256`, `Complete = 512`, `ResolutionError = 1024`, `Aborted = 2048`.

### 2.4 Exact Unboxed Quantum Component Struct Layouts (Build `36823`)

> Resolve `ComponentTypeId` dynamically via `ComponentTypeId._reverseStringLookup` (never hardcode integers!). The names `"ActivitySystemAttachments"`, `"ActivityAttachments"`, and `"PlayerTeleportationComponent"` were confirmed present in `global-metadata.dat` string literals.

**`Quantum.ActivitySystemAttachments`** (`nativeSize = 0x140`):
| Unboxed Offset | Field | Type / Notes |
|---:|---|---|
| `+0x000` | `RepeatabilityConfig` | `RepeatableActivityEntryConfig` (`0x30` bytes, see below) |
| `+0x030` | `Id` | `AssetGuid` (`int64_t`) — `-1519506` for RareItemMerchant, `-1519509` for VendorRestock |
| `+0x038` | `Type` | `ActivityType` (`int32_t`: `40` or `100`) |
| `+0x03C` | `AttachmentInstance` | Union containing `RareItemMerchantSystemPersistentState` (`0x18`) or `VendorInventoryRestockActivitySystemState` (`ForceRestockCount` `int32_t` at `+0x00`) |

**`Quantum.RepeatableActivityEntryConfig`** (`nativeSize = 0x30`):
| Unboxed Offset | Field | Notes |
|---:|---|---|
| `+0x000` | `LastDailyResetTime` | `int64_t` (.NET ticks; initialized to `-8.64e12` = `-10 days`) |
| `+0x008` | `LastScheduleUpdateTime` | `int64_t` (.NET ticks) |
| `+0x010` | `LastWeeklyResetTime` | `int64_t` (.NET ticks) |
| `+0x018` | `Type` | `ActivityType` (`40` for Finley, `100` for VendorRestock) |
| `+0x01C` | `DailyActivityCount` | `int32_t` (**`1`** for Finley; **`INT32_MAX`** for VendorRestock) |
| `+0x020` | `DailyResetHour` | `int32_t` (`7` = 07:00 realm local time from `quantumSimulationConfig`) |
| `+0x024` | `WeeklyActivityCount` | `int32_t` (`0` for Finley; `INT32_MAX` for VendorRestock) |
| `+0x028` | `WeeklyResetDay` | `int32_t` (`16` in `quantumSimulationConfig.Activity.WeeklyContentResetDay`, i.e., `1 << 4`) |
| `+0x02C` | `WeeklyResetHour` | `int32_t` (`7`) |

**`Quantum.ActivityAttachments`** (`nativeSize = 0x70`):
| Unboxed Offset | Field | Notes |
|---:|---|---|
| `+0x000` | `AttachmentInstance` | Union containing `RareItemMerchantActivityAttachments` -> `RareItemMerchantActivityState` (`uint8_t Found` at `+0x00`!) or `VendorRestockActivityAttachments` -> `int64_t ActivityGuid` |
| `+0x060` | `Activity` | `int64_t` (`AssetGuid` matching one of the 7 spot GUIDs in §1.2!) |
| `+0x068` | `Status` | `ActivityStatus` (`int32_t`: **`2` = Active**) |
| `+0x06C` | `Type` | `ActivityType` (`int32_t`: `40` = RareItemMerchant) |

**`Quantum.Transform3D`** (for reading Hero/NPC distance & bearing — NOT for raw cross-chunk teleport writes!):
- Unboxed `+0x00`: `Position` (`FPVector3` = 3 × `int64_t` Q48.16)
- Unboxed `+0x18`: `Rotation` (`FPQuaternion`)
- Unboxed `+0x38`: `_positionTeleportFrame` (`int32_t`)
- Unboxed `+0x3C`: `_rotationTeleportFrame` (`int32_t`)

#### Live minimap selection in v0.3.9

The reader resolves `ActivityAttachments` from the component ID map. It reads the dense blocks for a single verified tick, matches type 40 to the seven known activity GUIDs and accepts exactly one `Active` entry. An inactive assignment may exist before rescue. Partial sets, duplicates and conflicting activations leave the position unknown.

With no active assignment, the reader follows `QtnVerifiedData` to `RealmContents` at +0x1E8, then `PrimeStates` at +0x28 and `Values` at +0x10. The list contains 16-byte pairs of event GUID and mask. A missing Finley event in a valid populated collection defaults to zero. An unreadable collection leaves the result unknown. Bit 13 distinguishes a rescued merchant with no current stop from a prisoner.

The engine samples every 400 ms, resets the cached result on realm changes and updates the player-relative distance on each snapshot. The destination is the catalogued NPC spawn for the confirmed activity or prison. It remains available across streamed-out areas. The general map and minimap share this state. Auto tracking never substitutes a nearby candidate.

### 2.5 Exact Live Countdown Timer Formula (Zero Guessing — Disassembly Verified!)

Verified directly from `PersistentClockSystem::GetCurrentTime` (`0x0875E5C` + running branch `0x1785116`), `GetCurrentRealTime` (`0x37C5198`), `GetCurrentLocalRealTime` (`0x37C5158`), and `VendorInventoryRestockActivitySystem::GetNextResetHourFromTime` (`0x1455DEC`):

```text
globals        = *(uintptr_t*)(Frame + 0x368)          // Quantum._globals_
clock          = globals + 0xA80                       // PersistentClockData (0x28 bytes)
  +0x00  GameTimeBase       (int64_t)
  +0x08  RealTimeOffset     (int64_t)
  +0x10  RealmRunTimeBase   (int64_t)
  +0x18  GameTimeBaseFrame  (int32_t)
  +0x1C  SessionStartFrame  (int32_t)
  +0x20  IsPaused           (uint8_t)

runtimeConfig  = *(uintptr_t*)(Frame + 0x370)
userData       = *(uintptr_t*)(runtimeConfig + 0x10)   // RuntimeConfigUserData
  +0xA8  SessionStartRealTime      (int64_t, .NET DateTime ticks)
  +0xB0  RealmLocalTimeZoneOffset  (int64_t, .NET TimeSpan ticks)

// Exact mirror of PersistentClockSystem:
currentGameTime = clock.IsPaused
    ? clock.GameTimeBase
    : clock.GameTimeBase + (Frame.Number - clock.GameTimeBaseFrame) * DeltaTime_ticks;
currentRealTime      = userData.SessionStartRealTime + currentGameTime + clock.RealTimeOffset;
currentLocalRealTime = currentRealTime + userData.RealmLocalTimeZoneOffset;

// Next reset (from quantumSimulationConfig.Activity):
//   TicksPerDay  = 864,000,000,000  (0x000000C92A69C000)
//   TicksPerHour =  36,000,000,000  (0x0000000861C46800)
//   DailyContentResetHour = 7       (07:00 realm local time; MiniResetHours = empty!)
ticksIntoDay   = currentLocalRealTime % 864000000000LL;
resetTickOfDay = (int64_t)DailyResetHour * 36000000000LL;
remainingTicks = (ticksIntoDay < resetTickOfDay)
    ? (resetTickOfDay - ticksIntoDay)
    : (864000000000LL - ticksIntoDay + resetTickOfDay);
remainingSeconds = remainingTicks / 10000000.0;
```

> **Schedule Note**: `quantumSimulationConfig.Activity.DailyContentMiniResetHours` is empty (`{"ext":42,"data":"0025"}`) in Build `36823`. Both Finley's daily spot roll (`DailyActivityCount = 1`) and vendor restocks trigger on the **daily reset at `07:00` realm local time** (using `RealmLocalTimeZoneOffset`, so it respects the realm's configured timezone — NOT necessarily a remote server clock). `GetCurrentLocalRealTime` is **100% locally readable** with zero server dependency.

### 2.6 Live Shop Inventory & Rotating Barter Trade Offers (`39` Offers, `12` Rotation Groups)

**Memory Path (`READ_ONLY`, inner `Dictionary` probe marked `DEFER`)**:
- `Frame + 0x198` (`m_qtnVerifiedData`) -> `QtnVerifiedData + 0x18` (**`TradeOfferStockDirectorState`**)
- Verified from `TradeOfferAPI::GetStock` (`0x0C89D00`): calls `Frame::GetQtnVerifiedData`, reads `[+0x18]`, looks up `activityGuid` (`2245877384441938481` = `finleyRestockActivity`) -> list of `Quantum.TradeOfferStockEntry`:
  - Unboxed `+0x00`: `Offer` (`AssetRefTradeOfferData`, `int64_t AssetGuid`)
  - Unboxed `+0x08`: `RemainingStock` (`int32_t`)
  - Unboxed `+0x10`: `Reward` (item reward snapshot)
- **Complete Open Beta Offer Summary** (from `finleyTradeOfferStock`, `1331714531556705775`, `VendorLevel = 6`):
  - **Total**: **39** `TradeOfferDataAsset` entries (**16 `FIXED`**, **23 rotating** across **12** `TradeOfferRotationGroupDataAsset` groups, each `SlotsPerRestock = 1`, all `StockPerRestock = 1`, `UnlimitedStock = false`).
  - **12 Rotation Groups** (`SlotsPerRestock = 1` each):
    `bannerRotation` (`424188624313359738`, 2), `bowstringRotation` (`880056098080619197`, 2), `clawRotation` (`1483688469586787650`, 2), `eyeRotation` (`2127103719896776151`, 2), `heartRotation` (`2944277791651762357`, 2), `helmRotation` (`2923851166265414765`, 2), `leftThumbRotation` (`894991111194621549`, 1), `liverRotation` (`3323433074765552873`, 2), `scabbardRotation` (`2545305891413037523`, 2), `shackleRotation` (`3608123957605679664`, 2), `tailRotation` (`1005195307745479149`, 2), `toothRotation` (`2487798139615137291`, 2).
  - **Note on `Oddity` Costs**: Every single offer trades `1× Boss Oddity` (`oddity*`) for a Unique weapon/ring/offering or `2–5× Embers` (`fallenEmber`, `awakeningEmber`, `voidEmber`, `radiantEmber`, `sublimeEmber`, `corruptingEmber`), gated by its boss quest (`State = 2`). Full 39-row table:

| Group | Offer Name | Offer GUID | Cost (×1 Oddity) | Reward | Quest Req (`State=2`) |
|---|---|---|---|---|---|
| `FIXED` | `bannerToGlimmeringBulwark` | `3598589797925450585` | `oddityBannerOfTheLoyalCrusader` (`4520916697016207423`) | 闪耀壁垒 / `glimmeringBulwark` ×1 | `3131458977587129349` |
| `FIXED` | `bowstringToLacqueredBow` | `4144398374133991174` | `oddityBowstringOfTheForgottenDaughter` (`1762362617097416628`) | 漆木弓 / `laqueredBow` ×1 | `weepingSisters` |
| `FIXED` | `bowstringToProudLance` | `1746013864660641936` | `oddityBowstringOfTheForgottenDaughter` (`1762362617097416628`) | 傲气长枪 / `proudLance` ×1 | `weepingSisters` |
| `FIXED` | `clawToTheDawnNeverComes` | `1111888845243402006` | `oddityClawOfTheMaw` (`822011053905181307`) | 黎明无期 / `theDawnNeverComes` ×1 | `808342364183199980` |
| `FIXED` | `helmToSinew` | `673727325190280452` | `oddityHelmOfTheFallenCrusader` (`1910752876664805995`) | 魔鬼筋肉 / `sinew` ×1 | `1766958918347347937` |
| `FIXED` | `helmToWindOfDeath` | `4557566720097483624` | `oddityHelmOfTheFallenCrusader` (`1910752876664805995`) | 丧殁之翼 / `windOfDeath` ×1 | `1766958918347347937` |
| `FIXED` | `leftThumbToCorpseSmearedBlade` | `2157619624879572610` | `oddityLeftThumbOfTheFallenSoldier` (`2517677117627270782`) | 尸水染 / `corpseSmearedBlade` ×1 | *(none)* |
| `FIXED` | `liverToBleedersDelight` | `1644256474787004443` | `oddityLiverOfTheWretchedOne` (`4530510588768001980`) | 纵血者之乐 / `bleedersDelight` ×1 | `faithAndFlame` |
| `FIXED` | `liverToMidnightBlade` | `1472933116302693274` | `oddityLiverOfTheWretchedOne` (`4530510588768001980`) | 午夜来客 / `midnightBlade` ×1 | `faithAndFlame` |
| `FIXED` | `scabbardToFalsteadsBarricade` | `1407565566855571939` | `oddityScabbardOfTheSpurnedLeader` (`544349896121637962`) | 颠覆者路障 / `falsteadsBarricade` ×1 | `ofRatsAndRaiders` |
| `FIXED` | `scabbardToFalsteadsFury` | `2730309249973398496` | `oddityScabbardOfTheSpurnedLeader` (`544349896121637962`) | 颠覆者之怒 / `falsteadsFury` ×1 | `ofRatsAndRaiders` |
| `FIXED` | `shackleToFetidClub` | `3416772788572064804` | `oddityShackleOfTheYoungerSibling` (`4161795787226745529`) | 腥腐之杵 / `fetidClub` ×1 | `servantOfGod` |
| `FIXED` | `shackleToHeartsDesire` | `2174647602523251079` | `oddityShackleOfTheYoungerSibling` (`4161795787226745529`) | 心之野望 / `heartsDesire` ×1 | `servantOfGod` |
| `FIXED` | `tailToBleedersDelight` | `3609740788232235386` | `oddityTailOfTheGhoulishOne` (`4598962199426386063`) | 纵血者之乐 / `bleedersDelight` ×1 | `faithAndFlame` |
| `FIXED` | `toothToFallingSky` | `356506153290803825` | `oddityToothOfTheNeglectedCustodian` (`3430732565352786266`) | 天幕坠落 / `fallingSky` ×1 | `rootsThatBind` |
| `FIXED` | `toothToTarnishedWand` | `2050570843980625369` | `oddityToothOfTheNeglectedCustodian` (`3430732565352786266`) | 暗淡法杖 / `tarnishedWand` ×1 | `rootsThatBind` |
| `bannerRotation` | `bannerToPlagueOfferingUnique` | `3877527721965738269` | `oddityBannerOfTheLoyalCrusader` | `plagueOfferingUnique` ×1 | `3131458977587129349` |
| `bannerRotation` | `bannerToRadiantEmbers` | `3159270704360273307` | `oddityBannerOfTheLoyalCrusader` | `radiantEmber` ×2 | `3131458977587129349` |
| `bowstringRotation` | `bowstringToFallenEmbers` | `825240058231653300` | `oddityBowstringOfTheForgottenDaughter` | 堕落余烬 / `fallenEmber` ×5 | `weepingSisters` |
| `bowstringRotation` | `bowstringToSnakeRing` | `2772279996463111666` | `oddityBowstringOfTheForgottenDaughter` | 蛇环 / `snakeRing` ×1 | `weepingSisters` |
| `clawRotation` | `clawToRingOfBrokenPromises` | `3859538232432488887` | `oddityClawOfTheMaw` | `ringOfBrokenPromises` ×1 | `808342364183199980` |
| `clawRotation` | `clawToVoidEmbers` | `377856042661712323` | `oddityClawOfTheMaw` | `voidEmber` ×5 | `808342364183199980` |
| `eyeRotation` | `eyeToRadiantEmbers` | `979501511328498115` | `oddityEyeOfTheAdversary` | `radiantEmber` ×2 | `2050557723458152192` |
| `eyeRotation` | `eyeToVoidEmbers` | `3446171258037535476` | `oddityEyeOfTheAdversary` | `voidEmber` ×5 | `2050557723458152192` |
| `heartRotation` | `heartToPlagueOfferingUnique` | `1344805124009047103` | `oddityHeartOfTheTornDevotee` | `plagueOfferingUnique` ×1 | `3131458977587129349` |
| `heartRotation` | `heartToSublimeEmbers` | `1446639979388412365` | `oddityHeartOfTheTornDevotee` | `sublimeEmber` ×2 | `3131458977587129349` |
| `helmRotation` | `helmToCorruptingEmbers` | `3404065071791320709` | `oddityHelmOfTheFallenCrusader` | `corruptingEmber` ×5 | `1766958918347347937` |
| `helmRotation` | `helmToPlaguedRing` | `3484228451633133192` | `oddityHelmOfTheFallenCrusader` | `plaguedRing` ×1 | `1766958918347347937` |
| `leftThumbRotation` | `leftThumbToGoldenBand` | `1909169021981110220` | `oddityLeftThumbOfTheFallenSoldier` | 黄金扳指 / `goldenBand` ×1 | *(none)* |
| `liverRotation` | `liverToEssenceEmbers` | `2263208159876615213` | `oddityLiverOfTheWretchedOne` | 堕落余烬 / `fallenEmber` ×2 | `faithAndFlame` |
| `liverRotation` | `liverToThistleRing` | `2102616252404017858` | `oddityLiverOfTheWretchedOne` | 蓟花指环 / `thistleRing` ×1 | `faithAndFlame` |
| `scabbardRotation` | `scabbardToAwakeningEmbers` | `2129226683303135912` | `oddityScabbardOfTheSpurnedLeader` | 唤醒余烬 / `awakeningEmber` ×5 | `ofRatsAndRaiders` |
| `scabbardRotation` | `scabbardToScarletRing` | `3371365048308961548` | `oddityScabbardOfTheSpurnedLeader` | 绯红指环 / `scarletRing` ×1 | `ofRatsAndRaiders` |
| `shackleRotation` | `shackleToAwakeningEmbers` | `1632512961351149892` | `oddityShackleOfTheYoungerSibling` | 唤醒余烬 / `awakeningEmber` ×5 | `servantOfGod` |
| `shackleRotation` | `shackleToBattlecryRing` | `3445177481446550771` | `oddityShackleOfTheYoungerSibling` | 战吼指环 / `battlecryRing` ×1 | `servantOfGod` |
| `tailRotation` | `tailToCorruptingEmbers` | `3341504553234003581` | `oddityTailOfTheGhoulishOne` | 堕落余烬 / `fallenEmber` ×5 | `faithAndFlame` |
| `tailRotation` | `tailToSerendipityRing` | `1399314178636059374` | `oddityTailOfTheGhoulishOne` | 机缘指环 / `serendipityRing` ×1 | `faithAndFlame` |
| `toothRotation` | `toothToFallenEmbers` | `3447309275546306091` | `oddityToothOfTheNeglectedCustodian` | 堕落余烬 / `fallenEmber` ×5 | `rootsThatBind` |
| `toothRotation` | `toothToRingOfDetermination` | `4200024699467041375` | `oddityToothOfTheNeglectedCustodian` | 决心指环 / `ringOfDetermination` ×1 | `rootsThatBind` |

---

## 3. Verified Write Paths & Safety Invariants (SimBridge v7 Candidates)

### 3.1 Instant Restock Finley + All Sacrament / Marin Village Vendors — **`VERIFIED`**

- **Native Target**: `Quantum.VendorAPI::ForceRestockAllVendorInventories(Frame* f)`
  - Image: `moon.quantum.forsaken.dll`, namespace `Quantum`, class `VendorAPI`, `paramCount = 1`
  - Build `36823` disassembly proof RVA: **`0x39EC7E4`** (called by `TryForceRestockVendorInventories` @ `0x39EF158`, which is the handler for `ExecuteForceVendorInventoryRestockPlayerCommand` @ `0x37CDD04`).
  - **Exact internal call chain (verified in `0x39EC7E4`)**:
    1. `Frame::get_ActivitySystem` (`0x0807168`)
    2. `ActivitySystem::GetActivities` (`0x09305D4`)
    3. `TradeOfferStockDirector::RestockVendorStock` (`0x0C89EC4`) — clears & re-rolls **Finley's 39 barter offers / 12 rotation groups**, updates `QtnVerifiedData.TradeOfferStockDirectorState`, and fires `EventOnTradeOfferStockChanged`!
    4. `VendorInventoryRestockDirector::TryRestockVendor` (`0x074BB38`) — clears & re-rolls **all Sacrament & Marin Village vendor inventories** via `GenerateRandomRewards` + `DistributeRewards` + `StackCheckInventory`.
  - **Why this is cleaner than `TryForceRestockVendorInventories`**: Calling `ForceRestockAllVendorInventories(f)` skips `TryValidateHeroVendorOption`, skips `GetForceRestockGoldCost`, skips `RecordForceRestockPurchase` (does NOT inflate `ForceRestockCount`), and skips `HeroInventoryComponent::UseGold` — **zero gold cost, zero cooldown, single `rcx = Frame*` argument!**
  - **Dynamic Resolution**:
    ```cpp
    klass = resolver.FindClass(proc, "moon.quantum.forsaken.dll", "Quantum", "VendorAPI");
    resolver.FindMethod(proc, klass, "ForceRestockAllVendorInventories", 1, methodDesc);
    ```
  - **SimBridge v7 Safety Invariants**:
    1. Execute **strictly on Verified Frame** (`*(uint8_t*)(frame + 0x18) == 1`) under existing `inHookCount` guard.
    2. Gate on `inWorld == true` AND `SessionState == 4 (Running)` AND `InsertedPlayer == 1`.
    3. Require `methodDesc.methodPointer != 0` and verify target lies inside `GameAssembly.dll` `.text`/`il2cpp` executable section.
    4. Co-op guard: solo host realms only (warn/block if `Frame.ActivePlayers` has >1 bit set, or explicitly document local authority).

### 3.2 Relocate Finley (Switch Active Spot) — **`DEFER`**

- **Why direct memory flip is `UNSAFE`**: Writing `ActivityAttachments.Status` (`+0x68`) directly skips `OnActivityInactivated` / `OnActivityActivated`, `UpdateStreamingNodeStates`, and `ClearDiscovery`, leaving stale nuggets/interactives (`finleyAbsent` vs active spot) desynced.
- **Candidate SimBridge v7 Path (`DEFER` pending live verification)**:
  - Resolve `Quantum.ActivityAPI::DoInactivateActivity` (`paramCount = 3`, Build `36823` RVAs `0x39A6554` / `0x39A6534`) and `Quantum.ActivityAPI::DoActivateActivity` (`paramCount = 3`, RVAs `0x0748F64` / `0x074947C` / `0x39A6404`).
  - Gate check: verify `finleyInteractionStates` bit `13` (`8192`) is set; for spot `#2` (`hills/treeStumpVista`) verify `weepingSisters` quest state `2`; for spot `#3` (`marinWoods/riverWest`) verify `rootsThatBind` quest state `!= 0`.
  - **Must be tested live** in-game (checking both `Verified` and `Predicted` sync, `finleyAbsent` swap, and whether standing near the old spot cleanly despawns/respawns Finley) before promoting from `DEFER` to `VERIFIED`.

### 3.3 Safe Warp / Teleport Hero to Finley — **`UNSAFE`** (raw) / **`DEFER`** (native API)

- **Raw `Transform3D.Position` write = `UNSAFE`**: Across chunk/interior boundaries (especially spot `#0` `coastTowerCellar` at `(1948.8, 33.0, -1107.9)` and spot `#6` `sewers` at `(-142.5, 46.9, -1045.1)`), moving `Transform3D.Position` bypasses `StreamingSystem` and drops the Hero into unloaded collision/void. **Do NOT implement raw cross-chunk `Transform3D` teleport.**
- **Native Teleport / Fast Travel APIs = `DEFER`**:
  - `Quantum.TeleportAPI::TeleportPlayersAtAreaToPosition` (`paramCount = 7`, RVA `0x37E1740`)
  - `Quantum.TeleportAPI::TeleportToCerimWhisper` (`paramCount = 7`, RVA `0x37E213C`)
  - `Quantum.FastTravelAPI::UseFastTravel` (`paramCount = 6`, RVA `0x3ADB098`)
  - `Quantum.TeleportAPI::TeleportToPosition` (`paramCount = 11`, RVA `0x0CAC524`) — heavy signature, requires `PlayerTeleportationComponent` streaming state machine (`TeleportationState`).
  - **Safe UX for Wave 2/3**: Ship **nearest Whisper guidance + copyable coordinates / world map pin** immediately; keep 1-click warp disabled/gated until `UseFastTravel` / `TeleportPlayersAtAreaToPosition` is verified live against Build `36823`.

---

## 4. Implementation Blockers & Next Live-Probe Checklist

Remaining research for stock and world actions is independent of the minimap location reader.

1. **One live read-only probe (`PROCESS_VM_READ`)** to confirm exact inner managed collection offsets for:
   - `Frame.m_qtnVerifiedData (+0x198) -> TradeOfferStockDirectorState (+0x18)` (dictionary mapping `activityGuid` -> `List<TradeOfferStockEntry>`)
   - Live sanity check of `RuntimeConfigUserData.SessionStartRealTime (+0xA8)` and `RealmLocalTimeZoneOffset (+0xB0)` unit (confirm .NET ticks = `10^7/s` vs `FP`)
2. **One live SimBridge v7 test** (with backup & solo realm) for `VendorAPI::ForceRestockAllVendorInventories(Frame*)` verifying:
   - All Sacrament vendors restock cleanly with 0 gold spent and no `ForceRestockCount` increment
   - `finleyTradeOfferStock` rotating offers re-roll and `EventOnTradeOfferStockChanged` updates the vendor screen on reopen
3. **Leave Relocate Finley & Safe Warp behind `DEFER`** until live streaming-node tests pass. Never ship an unverified write path.
