# No Rest for the Wicked (Open Beta) — Gear Forge & Customization Rules Spec

> **Author / Attribution**: MoonKnight (`Venompool888 / venompool`) — Permanent free & open-source trainer (`nrfw-openbeta-trainer`). Commercial resale strictly prohibited. See [LICENSE](../LICENSE) and [NOTICE](../NOTICE).
>
> **Verification Status**: 100% reverse-engineered read-only against:
> - **Quantum Database Snapshot**: `beta-all.jsonl` / `beta-config.json` / `beta-catalog.tsv` (**Build `27503322` / BuildID `36823`** — matches [item-spawner-spec.md](item-spawner-spec.md)).
> - **Live Steam Game Binaries**: `GameAssembly.dll` & `global-metadata.dat` (IL2CPP v39, `moon.quantum.forsaken.dll` = `43,711` method pointers; Steam **`buildid 27544212`** installed locally — note where Pipe mapping / RVAs differ from `27503322`).
>
> **Prerequisite**: Memory pointer chains (`Frame -> InventoryStorage -> InventoryItem[i]` stride `0x1B8`, `SmallAssetRefStorage`, `ArmamentSystem`, `BlockBasedHeap`, `ItemsPendingStatsUpdate`) are defined in [item-spawner-spec.md](item-spawner-spec.md) and [quantum-memory-spec.md](quantum-memory-spec.md).

---

## 0. Executive Summary (Key Rules for `@engine` & `@ui`)

1. **Pure Dual-Frame `WriteProcessMemory` suffices for ALL Gear Forge edits** — **NO SimBridge hook is required** to edit `WeaponComponent.RuneSlots[8]`, `ItemEnchantmentComponent.m_gemEnchantments[4]`, `m_potential`, `m_facet`, or `m_enchantments[6]`. Every field is inline inside `InventoryItem` (`stride 0x1B8`) on both `fVer` and `fPred`, refreshed via `ItemsPendingStatsUpdate` + inventory dirty bump + `StatsComponent.m_updateRequested = 1`.
2. **Rune compatibility is governed by `HeroRuneData.CompatibleClasses` matching `WeaponStaticData.Class` (`WeaponClass`)**, NOT `WeaponType`. Out of 539 runes: `432` are weapon/shield runes (`CustomItemType = 5`), `107` are utility runes (`CustomItemType = 9`), `227` have `IsCerimRune = true`, `0` are `IsUnextractable`, and `44` grant passive `EquippedModifier` bonuses. **No duplicate rune GUID** is allowed across all 8 slots (`WeaponComponent::TryFindRune`). **Bowgun (`WeaponClass = 37`) has `0` compatible runes** in data.
3. **Gem sockets enforce 4 strict rules (`EnchantmentsAPI::CanAddGem` @ `0x3A9698C`)**:
   - `m_gemCount < GetGemSlotCount`
   - No duplicate gem (`m_gem`)
   - No overlapping `GemFamilyFlags` bitmask across socketed gems (`(existing.FamilyType & new.FamilyType) == 0`)
   - **YES — Gems DO obey `GroupType` mutual exclusion** against **both** other socketed gems **and** regular `m_enchantments[0..m_count-1]` (when `GroupType != 0`).
4. **All 63 `EnchantGemItemDataAsset` entries** (`21` families × `3` tiers: `DropLevel 1 / 21 / 41`) currently map all 8 `GemEnchantSlot` indices (`0..7`) to the **same** enchantment GUID. Schema still uses `Enchants[0..7]`.
5. **Gem Fusion** uses the 93 recipes in `RarityConfigData.GemFusions.m_list` (77 unique bonus modifiers). White gear can add links manually. Socketable Unique gear automatically links the first two sockets once both are unlocked. See §4.3.
6. **Pipe (`WeaponType = 39`) build delta verified**:
   - In live `GameAssembly.dll` (`27544212`), `WeaponType::Pipe (39)` maps to `0x4000` AND `EnchantableItemType::Pipe (0x800)` **also** maps to `0x4000` (fixing any mismatch).
   - However, in `beta-all.jsonl`, Pipe's weighted enchantment pool is **`T0 = 15, T1 = 0, T2 = 1`** (`T1 = 0` means **no weighted Plagued Buff!**). Keep Pipe conservatively clamped to **White (`0`)** in `SimBridge` / `MaxSafeForcedRarity` until verified on `27544212`, and **never** force Purple (`2`).
7. **`ItemHasEnchantmentGroup` (`0x3A9B5BC`) checks `m_facet` too!** When `GroupType != 0`, a facet's `GroupType` conflicts with regular affixes in the same group (e.g., elemental override facets are `GroupType = 9 (I)`).
8. **`TwoHandedDoubleScaling` is `true` on `1,008 / 1,010` enchantments** (only 2 lifesteal-vs-status trait affixes have `false`).

---

## 1. Weapon, Armor, Offhand, Ring Taxonomy & Base Stats

### 1.1 Asset Counts in Open Beta Quantum DB (`beta-catalog.tsv`)

| Unity Asset Class | Count | Notes |
|---|---:|---|
| `WeaponStaticDataAsset` | **253** | Includes melee, ranged, shields (`35`), quivers (`4`), orbs (`1`), lights/torches (`4`), tomes (`3`), pipes (`7`), bowgun (`1`), offhand trinkets (`5`), misc offhands (`2`). `22` are `UniqueItemConfig.IsUnique == true`. `4` quivers carry `ItemSetDataRef`. |
| `HelmDataAsset` | **106** | `MaterialType`: `1:28, 2:28, 3:25, 4:25`. `102` have `ItemSetDataRef`. `0` unique. |
| `BodyDataAsset` | **130** | `MaterialType`: `1:39, 2:36, 3:30, 4:25`. `122` have `ItemSetDataRef`. |
| `GlovesDataAsset` | **109** | Armor gloves slot. |
| `PantsDataAsset` | **129** | Armor legs slot. |
| `RingsDataAsset` | **29** | `TrinketType = 1 (Ring)`. |
| `HeroRuneDataAsset` | **539** | `432` Weapon/Shield (`CustomItemType=5`) + `107` Utility (`CustomItemType=9`). |
| `EnchantmentDataAsset` | **1,010** | Active DB entries (exact match to `SmallAssetRefStorage` length `1011`, indices `1..1010`). |
| `EnchantGemItemDataAsset` | **63** | `21` `GemFamilyFlags` × `3` tiers. |
| `ItemSetDataAsset` | **22** | Shared stat bonuses (`450` armor + `4` quivers = `908` references). |
| `ArmourSetDataAsset` | **138** | Visual matching sets only (separate from `ItemSetDataAsset`!). |

### 1.2 Core JSON Field Paths in `beta-all.jsonl`

- **`WeaponStaticDataAsset.fields`**:
  - `ItemType.{WeaponType, ShieldType, QuiverType, ToolType, TrinketType, ArmourType, MaterialType, CustomItemType}`
  - `Class` (`Quantum.WeaponClass` — **used for rune compatibility!**)
  - `BackstabClass` (`Quantum.WeaponClass`)
  - `HandType` (`Quantum.HandType`)
  - `DamageSchool` (`Quantum.DamageSchool`)
  - `CharacterClass` (`Quantum.CharacterClass` archetype tag)
  - `ItemCoreStatsModifiers`: map keyed by `WeaponCoreStatType` (`"0".."13"`), each `{ IgnoreValue, ValueOffset, ValueMultiplier, GrowthMultiplier, IntervalModifier }` (`FP` = `RawValue / 65536.0`)
  - `Combos`, `Specials.SpecialCombos`, `Moveset`, `Block`, `OffhandAction`, `OffhandBonuses`, `AllowOffhandSpecials`, `Projectile`, `Torch`, `Shield`
  - `ItemSetDataRef[]`, `UniqueItemConfig.{IsUnique, UniqueRarity, UniqueEnchantments}`
  - `DropLevel`, `DropFrequency` (`FP`), `UpgradeTemplate`
- **`HelmDataAsset` / `BodyDataAsset` / `GlovesDataAsset` / `PantsDataAsset` `.fields`**:
  - `ItemType.ArmourType` (`1=Helm, 2=Body, 3=Pants, 4=Gloves`)
  - `ItemType.MaterialType` (`1=Cloth, 2=Leather, 3=Mesh, 4=Plate`)
  - `CharacterClass` (`Quantum.CharacterClass`)
  - `ItemSetDataRef[]` (array of `{ Id: { Value: "<guid>" } }`)
  - `ItemCoreStatsModifiers`: map keyed by `ArmorCoreStatType` (`"0".."9"` + extended keys up to `"26"`)
  - `UniqueItemConfig`, `UpgradeTemplate`, `DropLevel`, `DropFrequency`

> **Note on Attribute Requirements (`STR/DEX/INT/FTH`)**: Attribute requirements are **NOT** fields on `WeaponStaticDataAsset` in `beta-all.jsonl`; they are derived by the simulation from `CharacterClass` / `ItemStatsSystem` and weapon level/archetype curves. Base weapon/armor stats come from `WeaponConfigDataAsset` / `ArmorConfigDataAsset` (`CoreStatScaling` + `CoreStatModifiers` / `ArmorTypeCoreStatModifiers` + `MaterialTypeCoreStatModifiers`) multiplied by each item's `ItemCoreStatsModifiers`.

### 1.3 Official Quantum Enums (Extracted from `global-metadata.dat` v39)

#### `Quantum.WeaponType` (37 values — `ItemType.WeaponType` at `+0x1C`)
| Value | Name | Value | Name | Value | Name |
|---:|---|---:|---|---:|---|
| `0` | `None` | `17` | `Club` | `30` | `DoubleDagger` |
| `5` | `StraightSword` | `18` | `Rapier` | `32` | `Orb` |
| `6` | `Unarmed` | `19` | `CurvedSword` | `33` | `Light` (Torch/Lantern) |
| `7` | `Hammer` | `20` | `Wakizashi` | `34` | `Nunchaku` |
| `8` | `Axe` | `21` | `Scepter` | `35` | `BoStaff` |
| `9` | `Knife` | `22` | `Gauntlet` | `36` | `Whip` |
| `10` | `Bow` | `23` | `Crossbow` | `37` | `Katana` |
| `11` | `Spear` | `24` | `CurvedGreatsword` | `38` | `Tome` |
| `12` | `Mace` | `25` | `GreatAxe` | `39` | `Pipe` |
| `13` | `Wand` | `26` | `GreatBow` | `40` | `Bowgun` |
| `14` | `Staff` | `27` | `GreatClub` | `41` | `Trinket` |
| `15` | `Halberd` | `28` | `GreatHammer` | | |
| `16` | `Scythe` | `29` | `GreatSword` | | |

#### `Quantum.WeaponClass` (40 values — `WeaponStaticData.Class`)
```text
None=0, StraightSword=1, CurvedSword=2, Wakizashi=3, Rapier=4, Spear=5, Club=6,
Axe=7, Hammer=8, Scythe=9, Halberd=10, BoStaff=11, GreatHammer=12, GreatAxe=13,
GreatSword=14, CurvedGreatSword=15, GreatClub=16, DoubleDagger=17, Gauntlet=18,
Unarmed=19, Bow=20, Greatbow=21, Dagger=22, Mace=23, Staff=24, Wand=25, Torch=26,
Knife=27, Scepter=29, Crossbow=30, Orb=31, Nunchaku=32, Whip=33, Katana=34,
Tome=35, Pipe=36, Bowgun=37, LightShield=38, MediumShield=39, GreatShield=40
```

#### Handedness, Shields, Quivers, Trinkets, Tools, Armor, Damage Schools
| Enum | Exact Values |
|---|---|
| `Quantum.HandType` | `None=0, OneHandedMeleeWeapon=1, TwoHandedMeleeWeapon=2, Shield=3, OffHandWeapon=4, RangedMainHandWeapon=5, Quiver=6` |
| `Quantum.WeaponHandlingType` | `None=0, OneHanded=1, TwoHanded=2, DualWielding=3` |
| `Quantum.ShieldType` | `None=0, LightShield=31, MediumShield=33, GreatShield=34` |
| `Quantum.QuiverType` | `None=0, Quiver=1` |
| `Quantum.TrinketType` | `None=0, Ring=1, Amulet=2` |
| `Quantum.ToolType` | `None=0, Shovel=1, Pickaxe=2, FishingRod=3, WoodcuttingAxe=4, WateringCan=5, Hoe=6, Scythe=7` |
| `Quantum.ArmourType` | `None=0, Helm=1, Body=2, Pants=3, Gloves=4` |
| `Quantum.ArmorConditionType` | `None=0, SameType=1, Cloth=2, Leather=3, Mesh=4, Plate=5` |
| `ItemType.MaterialType` (Armor) | `1=Cloth, 2=Leather, 3=Mesh, 4=Plate` *(matches `ArmorConfigData.MaterialTypeCoreStatModifiers["1".."4"]`!)* |
| `Quantum.DamageSchool` | `None=0, Bleed=1, Heat=4, Cold=5, Electric=6, Plague=7, Physical=9` |
| `Quantum.CustomItemType` | `None=0, WeaponOil=1, Component=2, Key=3, QuestItem=4, Rune=5, Ember=6, Gem=7, Readable=8, UtilityRune=9, FallenEmber=10, EndgameCurrency=11, Oddity=12` |
| `Quantum.ItemRarity` | `White=0, Blue=1, Purple=2, Gold=3` |

### 1.4 Actual `WeaponStaticDataAsset` Taxonomy Matrix (All 253 Assets)

| Category | `(W=WeaponType, S=ShieldType, Q=QuiverType)` | `WC` (`WeaponClass`) | `HT` (`HandType`) | Count |
|---|---|---|---:|---:|
| **1H Melee** | `W=5` StraightSword / `7` Hammer / `8` Axe / `9` Knife / `11` Spear / `12` Mace / `17` Club / `18` Rapier / `19` CurvedSword / `20` Wakizashi | `1 / 8 / 7 / 22 / 5 / 23 / 6 / 4 / 2 / 3` | `1` | `12+7+8+6+7+6+7+6+10+7 = 76` |
| **1H Caster** | `W=13` Wand | `25` | `1` | `15` |
| **Unarmed** | `W=6` Unarmed | `19` | `1` | `1` |
| **2H Melee** | `W=15` Halberd / `16` Scythe / `24` CurvedGreatsword / `25` GreatAxe / `27` GreatClub / `28` GreatHammer / `29` GreatSword | `10 / 9 / 15 / 13 / 16 / 12 / 14` | `2` | `6+6+8+10+7+8+10 = 55` |
| **2H Caster** | `W=14` Staff | `24` | `2` | `11` |
| **Dual-Wield** | `W=22` Gauntlet (`15`) / `W=30` DoubleDagger (`6`) | `18 / 17` | `2` | `21` |
| **Ranged Mainhand** | `W=26` GreatBow | `21` | `5` | `12` |
| **Shields** | `S=31` Light / `S=33` Medium / `S=34` Great | `38 / 39 / 40` | `3` | `10+12+13 = 35` |
| **Quivers** | `W=0, S=0, Q=1` | `0` | `4` | `4` |
| **Tomes** | `W=38` Tome (`OffhandAction` != 0) | `35` | `4` | `3` |
| **Pipes** | `W=39` Pipe (`OffhandAction = pipeSmokingAction`) | `0` | `4` | `7` |
| **Bowgun (Offhand)** | `W=40` (`reinforcedBowgun`) | `0` | `4` | `1` |
| **Orb** | `W=32` (`frigidSkull`) | `31` | `4` | `1` |
| **Lights / Torch** | `W=33` (`simpleTorch`: `WC=26, Torch=true`; others `WC=0`) | `0 / 26` | `4` | `4` |
| **Offhand Trinkets** | `W=41` (all `Unique=true`) | `0` | `4` | `5` |
| **Misc Non-Potential Offhands** | `W=0, S=0, Q=0` (`jawGutter`, `plagueWhip`) | `0` | `4` | `2` |

### 1.5 Base Stat Scaling Tables (`WeaponConfigDataAsset` & `ArmorConfigDataAsset`)

#### `WeaponCoreStatType` & `WeaponConfigDataAsset.CoreStatScaling`
| Id | Stat Name | Base `Value` | `Growth` | `ExceptionalScaling` | Curve Keys (`[ItemLevel, Bonus]`) |
|---:|---|---:|---:|---|---|
| `0` | `Damage` | `10` | `0` | `true` | `[[1,0],[12,2.2],[25,6.1],[36,10.5],[39,12],[40,13]]` |
| `1` | `PoiseDamage` | `1` | `0` | `false` | — |
| `2` | `AttackStaminaCost` | `9` | `0` | `false` | — |
| `3` | `FocusGainOnHit` | `10` | `0` | `false` | — |
| `4` | `Weight` | `0` | `0` | `false` | — |
| `5` | `Durability` | `100` | `0` | `false` | — |
| `6` | `BackstabDamage` | `40` | `0` | `true` | `[[1,0],[12,2.2],[25,6.1],[36,10.5],[39,12],[40,13]]` |
| `7` | `RuneDamage` | `10` | `0` | `true` | `[[1,0],[12,2.2],[25,6.1],[36,10.5],[39,12],[40,13]]` |
| `10..12` | `StaggerDamage / CritChance / CritDamage` | `0` | `0` | `false` | — |
| `13` | `DestructiblesDamage` | `1` | `0` | `false` | — |

Per-`WeaponType` multipliers (`CoreStatModifiers["<WeaponType>"]`, selected samples):
- `StraightSword (5)`: Dmg `×1.40 (g=2.50)`, Poise `×1.20`, Stam `×1.50`, Wt `×30`, RuneDmg `×1.25`, CritDmg `×0.50`
- `GreatSword (29)`: Dmg `×2.80 (g=3.70)`, Poise `×2.20`, Stam `×2.25`, Wt `×45`, Backstab `×1.25`, RuneDmg `×2.50`, Crit `×1.50`, CritDmg `×0.40`
- `Bow (10)`: Dmg `×1.00 (g=1.80)`, Stam `×0`, Wt `×10`, Backstab `×0.75`, CritDmg `×0.50`
- `Wand (13)`: Dmg `×1.00 (g=1.80)`, Poise `×1.20`, Wt `×10`, Crit `×2.00`, CritDmg `×0.25`
- `Staff (14)`: Dmg `×1.20 (g=2.50)`, Poise `×1.40`, Stam `×1.50`, Focus `×1.20`, Wt `×25`, Crit `×2.00`, CritDmg `×0.25`
- `Gauntlet (22)`: Dmg `×1.00 (g=1.40)`, Stam `×1.50`, Focus `×0.50`, Wt `×20`, Crit `×0.50`, CritDmg `×1.00`
- `DoubleDagger (30)`: Dmg `×1.10 (g=1.50)`, Poise `×0.25`, Stam `×1.50`, Focus `×0.80`, Wt `×20`, Backstab `×1.50`, Crit `×1.50`, CritDmg `×0.40`
- `Orb (32)` / `Light (33)` / `Tome (38)` / `Pipe (39)`: Dmg `0` (Orb `0.20`), Wt `×10` (`Light` `g=0`, `Dur ×0.50`), RuneDmg `×1.00..1.25`
- `Bowgun (40)`: Dmg `×1.00 (g=1.80)`, Wt `×10`, Backstab `×0.75`, RuneDmg `×1.00`

#### `ArmorCoreStatType` & `ArmorConfigDataAsset`
Base: `Armor(0)=60 (g=20)`, `PoiseDefense(1)=1`, `Weight(2)=10`, `Durability(3)=100`, `Fire/Cold/Lightning/PlagueArmor(4..7)=0 (interval=0.20)`, `FocusGain(8)=0%`, `StaminaRegen(9)=0%`.

| Slot (`ArmourType`) | Armor `m/g` | Poise `m` | Weight `m` | Elem Res `m/g` | Focus/Stam `m` |
|---|---:|---:|---:|---:|---:|
| `1` Helm | `0.20 / 0.20` | `0.20` | `2.00` | `0.50 / 0.50` | `0.20 / 0.20` |
| `2` Body | `0.40 / 0.40` | `0.40` | `4.00` | `1.00 / 1.00` | `0.40 / 0.40` |
| `3` Pants | `0.30 / 0.30` | `0.30` | `3.00` | `0.75 / 0.75` | `0.30 / 0.30` |
| `4` Gloves | `0.10 / 0.10` | `0.10` | `1.00` | `0.25 / 0.25` | `0.10 / 0.10` |

| Class (`ItemType.MaterialType`) | Armor `m/g` | Poise `m` | Weight `m` | Dur `m/g` | Elem Res `m/g` | FocusGain `m` | StamRegen `m` |
|---|---:|---:|---:|---:|---:|---:|---:|
| `1` Cloth | `1.00 / 1.00` | `1.00` | `0.50` | `0.75 / 1.00` | `2.50 / 2.50` | `+2.00` | `0.00` |
| `2` Leather | `1.50 / 1.50` | `1.00` | `1.00` | `1.00 / 1.00` | `2.00 / 2.00` | `+1.00` | `-1.00` |
| `3` Mesh | `2.00 / 2.00` | `2.00` | `1.50` | `1.25 / 1.00` | `1.50 / 1.50` | `+1.00` | `-2.00` |
| `4` Plate | `2.50 / 2.50` | `3.00` | `2.00` | `1.50 / 1.00` | `1.00 / 1.00` | `0.00` | `-3.00` |

#### `OffhandTrinketConfigDataAsset`: `CoreStats = { 0: 0, 1: 100 }`

### 1.6 All 22 `ItemSetDataAsset` Bonuses (`item-sets.tsv`)
- **Primary (`10`)**: `meleeDamageSet` (60 refs), `skillDamageSet` (52), `physicalDamageSet` (48), `fireDamageSet` (42), `spellDamageSet` (41), `lightningDamageSet` (40), `iceDamageSet` (37), `plagueDamageSet` (36), `criticalChanceSet` (35), `rangedDamageSet` (35), `criticalDamage` (`pig`, 24)
- **Secondary (`9`)**: `movementSpeedSet` (75), `maxHealthSet` (59), `maxStaminaSet` (57), `staminaRegenSet` (54), `healingSet` (50), `maxFocusSet` (49), `retaliationSet` (42), `lifesteal` (`gloam`, 33), `focusGainSet` (31)
- **Quiver Tradeoffs (`2`)**: `attackStaminaCostIncreased` (4 quivers), `focusGainReduced` (4 quivers)

*(Note: 11 primary + 9 secondary + 2 quiver = **22** sets total.)*

---

## 2. Rune Compatibility & Slot Layout (CRITICAL)

### 2.1 `WeaponComponent.RuneSlots[8]` Binary Layout

Verified from `Quantum.WeaponComponent` (`InventoryItem + 0x178`, size `0x28`) and `Quantum.HeroRuneSlot` disassembly (`UnlockSlot @ 0x952B3C`, `SetRune @ 0x3ABDB38`, `CanInsertRune @ 0x3ABD820`, `CanExtractRune @ 0x3ABD7AC`):

```cpp
// Stride = 4 bytes, 8 slots total (0x20 bytes at WeaponComponent + 0x00)
// Active weapon slots = 0..3 (max 4 visible/usable on weapons; 4..7 unused/reserved).
struct HeroRuneSlot {
    uint16_t m_rune;   // +0x00: SmallRefHeroRuneData (1..539 via SmallAssetRefStorage + 0x20; 0 = empty)
    uint8_t  m_flags;  // +0x02: Quantum.HeroRuneSlotFlags bitmask
    uint8_t  pad;      // +0x03: padding
};
static_assert(sizeof(HeroRuneSlot) == 4);
```

| `Quantum.HeroRuneSlotFlags` | Bit | Meaning |
|---|---:|---|
| `IsStaticSlot` | `0x01` | Innate / locked slot — **cannot extract or overwrite** via normal insert (`CanInsertRune` rejects if set!). |
| `Unlocked` | `0x02` | Slot is unlocked and accepts a rune (`UnlockSlot` does `m_flags |= 0x02`). |
| `SlotOverwritten` | `0x04` | Indicates slot contents were overwritten from weapon default. |

- **Natural drop limits (`HeroRuneTableAsset`, GUID `1937234761243609635`)**:
  - `MaxRuneSlotsForWhite = 4`
  - `MaxRuneSlotsForBlue = 2`
  - `MaxRuneSlotsForPurple = 2`
  - `MaxRuneSlotsForGold = 0` *(Unique weapons use static/innate runes!)*
  - `DropTypeChances`: `{0: 750, 1: 250}`
  - `SlotAmountChances`: `{1: 200, 2: 500, 3: 200, 4: 100}`

### 2.2 Exact Disassembled Rules

1. **`ItemTypeExtensions::CanHaveRunes(itemType)` (`0x952AF8`)**:
   - Returns `true` iff `((WeaponType != 0) || (ShieldType != 0)) && WeaponType != 41 (Trinket) && QuiverType == 0`.
2. **`WeaponComponent::CanInsertRune(f, slot, entity, rune)` (`0x3ABD820`)**:
   - Target item resolves validly via `0x148F290`
   - `(RuneSlots[slot].m_flags & 0x02) != 0` (`Unlocked`)
   - `RuneSlots[slot].m_rune == 0` (slot is empty)
   - `!TryFindRune(f, rune)` (`0x3ABDBCC` — **NO duplicate rune GUID** anywhere in `RuneSlots[0..7]`!)
   - `(RuneSlots[slot].m_flags & 0x01) == 0` (`!IsStaticSlot`)
3. **`WeaponComponent::SetRune(f, slot, runeRef)` (`0x3ABDB38`)**:
   - Writes `uint16_t SmallRefId` directly to `RuneSlots[slot].m_rune` (`+0x00`).
4. **`WeaponComponent::UnlockSlot(index)` (`0x952B3C`)**:
   - Sets `RuneSlots[index].m_flags |= 0x02`.

### 2.3 Exact `HeroRuneData.CompatibleClasses` Groups (All 539 Runes!)

Every `HeroRuneDataAsset` lists compatible `Quantum.WeaponClass` integers in `fields.CompatibleClasses[]`. A rune is compatible with a weapon/shield if `weapon.Class` is inside `rune.CompatibleClasses`!

| # | `CompatibleClasses` (`Quantum.WeaponClass` IDs) | Human-Readable Weapon/Shield Types | Rune Count |
|---:|---|---|---:|
| 1 | `[9,10,11,12,13,14,15,16,24,32,34]` | **2H Melee + Staff** (Scythe, Halberd, BoStaff, GreatHammer, GreatAxe, GreatSword, CurvedGreatSword, GreatClub, Staff, Nunchaku, Katana) | **132** |
| 2 | `[1,2,3,4,5,6,7,8,22,23,25,29,33]` | **1H Melee + Wand + Whip** (StraightSword, CurvedSword, Wakizashi, Rapier, Spear, Club, Axe, Hammer, Dagger, Mace, Wand, Scepter, Whip) | **114** |
| 3 | `[24,25]` | **Staff & Wand** (Magic spells) | **95** |
| 4 | `[]` | **Utility / Cerim / Unbound** (`CustomItemType = 9` or special runes; no weapon-class restriction) | **70** |
| 5 | `[17]` | **DoubleDagger** (Dual-Wield) | **26** |
| 6 | `[20,21]` | **Bow & Greatbow** (Ranged) | **24** |
| 7 | `[1,2,3,4,5,6,7,8,22,23,25]` | **1H Melee + Wand** (excludes Scepter `29` & Whip `33`) | **22** |
| 8 | `[18]` | **Gauntlet** (Dual-Wield) | **19** |
| 9 | `[1..18,22..25,29,32..34]` *(note: `25` duplicated in source data)* | **Universal Weapon** (all standard melee/caster/dual-wield/ranged) | **7** |
| 10 | `[40]` | **GreatShield** | **5** |
| 11 | `[39]` | **MediumShield** | **5** |
| 12 | `[0,1..18,21..25,29,32..34,38..40]` | **All Weapons + Shields** (incl. `None=0`) | **4** |
| 13 | `[38]` | **LightShield** | **4** |
| 14 | `[1..18,21..25,29,32..34]` | **Universal + Greatbow** | **4** |
| 15 | `[7]` | **Axe only** | **3** |
| 16 | `[2]`, `[0,40]`, `[6]`, `[16]`, `[1,4,6,7,8,23]` | Rare/specific weapon-class runes | **1 each (5)** |

- **CRITICAL**: **`Bowgun` (`WeaponClass = 37`)** appears in **0** `CompatibleClasses` lists in Open Beta data.
- **Cerim / Utility**: `227` runes have `IsCerimRune = true`; `107` runes have `CustomItemType = 9 (UtilityRune)` (note: some utility runes like `cutthroatLastCall` still list weapon classes in `CompatibleClasses`, while others like `cutthroatSnakeOil` have `[]`).
- **Passive `EquippedModifier`**: `44` runes attach a passive modifier while socketed.
- **Focus/Stamina Costs & Damage School**: Stored on the linked `Actions[0]` (`MeleeAttackDataAsset` / `ChargedMagicActionDataAsset` / etc.):
  - `Cost.Costs[]` / `AdditionalCost.Costs[]`: each `{ Resource, Entries[{ Mode, Amount: { RawValue } }] }` (`Resource = 3` is Focus; e.g. `warpStrike` = `6553600 / 65536 = 100.0` Focus).
  - `DamageConfig.Damage.DamageSchool` (`Quantum.DamageSchool`).
- **Localization & Icon Coverage (`539` runes)**: `icon`: **535/539**, `key`: **454/539**, `zh`: **435/539**, `en`: **442/539**, `descZh`: **494/539**.

---

## 3. Enchantment / Affix Eligibility, Mutual Exclusion & Value Curves (CRITICAL)

### 3.1 `EnchantmentDataAsset` Schema (`beta-all.jsonl`)

```json
{
  "DropLevel": 9,
  "DropFrequency": { "RawValue": 9831 },
  "ItemType": 4478,
  "ClassTypeRaw": "8796093022206",
  "TwoHandedDoubleScaling": true,
  "GroupType": 0,
  "Type": 1,
  "ModifierDataRef": { "Id": { "Value": "3701878043267978248" } },
  "Identifier": { "Guid": { "Value": "6976721160919060" } }
}
```

- **`Quantum.EnchantmentType` (`Type`)**:
  - `0` = `Blue` (Standard / Magic & Gem affixes — **`313`** active)
  - `1` = `Purple` (Plagued Buff, including all `413` Class Traits — **`531`** active)
  - `2` = `PurpleTradeoff` (Plagued Curse / Tradeoff — **`57`** active)
  - `3` = `Golden` (Unique innate affixes — **`72`** active)
  - `4` = `Trait` (Item **Facets** `m_facet` — **`37`** active)
- **`ClassTypeRaw`**: In Open Beta, **ALL `1,010 / 1,010`** enchantments have `ClassTypeRaw = 8796093022206` (`EnchantableClassType.Any`) or `0`.
- **`TwoHandedDoubleScaling`**: **`1,008 / 1,010`** are `true` (only `lifestealIncreasedAgainstBleeding` and `lifestealIncreasedAgainstFrozen` are `false`).

### 3.2 `Quantum.EnchantableItemType` Bitmask & Exact Code Mapping

| Bit (Hex) | `EnchantableItemType` | `EnchantableItemTypeClassification` | Total `[T0,T1,T2,T3,T4]` | Weighted (`DropFrequency > 0`) `[T0,T1,T2]` |
|---:|---|---|---|---:|
| `0x00002` | `Weapon` | `0x00010` | `[36, 449, 16, 47, 18]` | `[15, 413, 1]` |
| `0x00004` | `Bow` *(incl. Crossbow, GreatBow, Bowgun)* | `0x00020` | `[35, 450, 17, 8, 18]` | `[16, 413, 1]` |
| `0x00008` | `Body` | `0x00040` | `[41, 448, 27, 0, 12]` | `[16, 413, 1]` |
| `0x00010` | `Helm` | `0x00080` | `[44, 441, 28, 0, 12]` | `[16, 413, 1]` |
| `0x00020` | `Pants` | `0x00100` | `[49, 442, 30, 0, 13]` | `[21, 413, 1]` |
| `0x00040` | `Gloves` | `0x00200` | `[50, 447, 29, 0, 13]` | `[26, 413, 1]` |
| `0x00080` | `Ring` | `0x00400` | `[23, 6, 6, 7, 1]` | **`[4, 0, 0]`** |
| `0x00100` | `Shield` | `0x00800` | `[33, 427, 18, 9, 12]` | `[15, 413, 1]` |
| `0x00200` | `Quiver` | `0x01000` | `[20, 7, 7, 0, 0]` | **`[15, 0, 0]`** |
| `0x00400` | `Orb` | `0x02000` | `[16, 4, 13, 0, 0]` | `[13, 0, 1]` |
| `0x00800` | `Pipe` | `0x04000` | `[18, 4, 13, 0, 0]` | **`[15, 0, 1]`** *(T1 = 0!)* |
| `0x01000` | `Tome` | `0x08000` | `[21, 417, 13, 0, 0]` | `[18, 413, 1]` |
| `0x02000` | `FishingRod` | `0x10000` | `[2, 2, 2, 0, 0]` | `[2, 2, 2]` |
| `0x08000` | `Pickaxe` | — | `[2, 2, 2, 0, 0]` | `[2, 2, 2]` |
| `0x10000` | `Shovel` | — | `[2, 2, 2, 0, 0]` | `[2, 2, 2]` |
| `0x40000` | `WoodcuttingAxe` | — | `[2, 2, 2, 0, 0]` | `[2, 2, 2]` |
| `0x04000 / 0x20000 / 0x80000` | `Hoe / WateringCan / FarmScythe` | — | `[0, 0, 0, 0, 0]` | `[0, 0, 0]` |

*Composite masks*: `Armor = 0x78 (120)`, `Tools = 0xFE000 (1040384)`, `Any = 0xFFFFE (1048574)`.

**Disassembled Proof (`GameAssembly.dll` Build `27544212`)**:
- `ItemType -> EnchantableItemTypeClassification` (`0x95013C`):
  - `ToolType` (`+0x28`), `WeaponType` (`+0x1C`), `ArmourType` (`+0x14`), `QuiverType != 0 -> 0x1000`, `ShieldType != 0 -> 0x0800`, `TrinketType != 0 -> 0x0400`.
- `WeaponType -> Classification` (`0x95025C`):
  - `IsRangedWeapon` (`0x95064C`): returns `true` for **`Bow(10), Crossbow(23), GreatBow(26), Bowgun(40)`** -> `0x0020`.
  - `Orb(32)` -> `0x2000` (`0x1865208`).
  - `Pipe(39)` -> `0x4000` (`0x18651FE`).
  - `Tome(38)` -> `0x8000`.
  - All other weapons -> `0x0010` (`Weapon` — **1H, 2H, Dual-Wield, Staff, and Wand all share bit `0x00002`!**).
- `EnchantableItemType -> Classification` (`0x94FAB4`):
  - `Orb (0x400)` -> `0x2000` (`0x94FB71`).
  - **`Pipe (0x800)` -> `0x4000`** (`0x94FB59 -> 0x94FAF3 -> mov rax, rdx`).
  - `Tome (0x1000)` -> `0x8000` (`0x94FB3C`).
- **Pipe Safety Note**: `item-spawner-spec.md` documented `27503322 (36823)` hitting `int 3` on `RollPotential` with non-zero rarity for Pipe. Even in `27544212` where `Pipe` maps properly to `0x4000`, its weighted `T1` pool is **`0`**, so **Purple (`2`) will still crash/assert**. Keep Pipe clamped to **White (`0`)** in `SimBridge` / `MaxSafeForcedRarity` until Blue (`1`) is explicitly smoke-tested in-game.

### 3.3 `EnchantmentGroupType` Mutual Exclusion (`ItemHasEnchantmentGroup @ 0x3A9B5BC`)

When `GroupType != 0`, **at most ONE** enchantment of that `GroupType` may exist across:
- All regular affixes `m_enchantments[0..m_count-1]`
- The item's **Facet** `m_facet` (`+0x54` checked directly at `0x3A9B692`!)
- All socketed gems `m_gemEnchantments[0..m_gemCount-1]` (`CanAddGem @ 0x3A96CBB..0x3A96D3E`!)

| `GroupType` | Letter | Count | Representative Affixes |
|---:|---|---:|---|
| `0` | `None` | `806` | No group exclusion (still cannot duplicate exact same GUID!) |
| `1` | `A` | `40` | Damage increased / Armor penetration / Damage after sprint / Deal dmg on hit taken |
| `2` | `B` | `18` | Focus cost decreased / Gain focus on parry/buildup / Focus gain scales w/ durability |
| `3` | `C` | `15` | Stamina cost decreased / Dodge stamina cost decreased |
| `5` | `E` | `34` | Elemental damage increased / Buildup increased / Elemental infusions |
| `8` | `H` | `23` | Gain health on kill/dodge/focus spent / Healing scales w/ durability |
| `9` | `I` | `23` | Elemental damage overrides (incl. Facet overrides!) / Deal elem dmg while blocking |
| `10` | `J` | `5` | Movement speed increased variants |
| `11` | `K` | `6` | Critical chance & critical damage increased variants |
| `12` | `L` | `27` | Damage taken decreased / Physical resistance / Barrier on kill/dodge |
| `20` | `T` | `7` | Gain Fervor / Bastion / Clarity / Quick chance buffs |
| `24` | `X` | `2` | `maxFocusIncreased` (`T1`) vs `maxFocusDecreased` (`T2`) |
| `25` | `Y` | `2` | `maxHealthIncreased` (`T1`) vs `maxHealthDecreased` (`T2`) |
| `26` | `Z` | `2` | `maxStaminaIncreased` (`T1`) vs `maxStaminaDecreased` (`T2`) |

### 3.4 Rarity, Potential, Gem Socket & Fusion Link Invariants

Verified against `RarityConfigDataAsset` (GUID `1343165056715770811`) and `GameAssembly.dll`:

#### `RarityConfigData.Potential` (Decoded Curves)
| Field | Value / Decoded Curve |
|---|---|
| `PointsByItemLevel` (mainhand) | `[[1, 0.5], [60, 30]]` (linear `0.5 × ItemLevel`) |
| `OffhandPointsByItemLevel` | `[[1, 0.25], [60, 15]]` (linear `0.25 × ItemLevel`) |
| `SpendChanceByItemLevel` | `[[0, 0.5]]` |
| `StoreChanceByItemLevel` | `[[0, 0], [12, 0], [16, 0.5]]` |
| `FusionChanceByLinkCount` | `[[0, 0.5], [1, 0.2]]` |
| `GemSlotChanceBySlotCount` | `[[0, 0.3], [2, 0.1]]` |
| `ExaltChanceByItemLevel` | `[[1, 0.25], [60, 0.25]]` |
| **`ExaltPowerBonusByStacks`** | **`[[0, 0], [1, 0.2], [2, 0.5], [3, 1.0]]`** (`+0% / +20% / +50% / +100%`) |
| `FusionPointCost` | `2` |
| `MinimumExaltItemLevel` | `13` |
| `MaxExaltations` | `3` |
| `WhiteGemSlotsMax` | `4` |
| `EnchantmentsMax` | `4` *(counts non-Purple affixes + `GemSlotCount`)* |
| `EnchantedGemSlotsMax` | `3` |
| `FusionLinksMax` | `2` |

#### `RarityConfigData` Roll Quality Curves
| Curve | Decoded Keys |
|---|---|
| `ItemLevelToEnchantmentsCountCurve` | `[[1, 1], [7, 1], [17, 2], [30, 3]]` |
| `ItemLevelToEnchantmentsLevelMax` | `[[1, 3], [4, 3], [35, 10]]` |
| `ItemLevelToEnchantmentsLevelMin` | `[[1, 0], [4, 0], [30, 5], [40, 5]]` |
| `ItemLevelToEnchantmentsAvgLevelQuality` | `[[1, 0.25], [13, 0.5], [26, 0.5], [40, 0.75]]` |
| `ModifiersConfigData.ExaltStacksToModifierBonus` | `[[1, 0], [5, 2]]` |
| `ModifiersConfigData.EnchantmentRollBias` | `[[1, 0.5], [9, 1], [16, 2]]` |

#### Per-Rarity Hard Invariants
| Rarity | `nonPurpleAffixCount` (`T != 1,2`) | Plagued (`T = 1,2`) | `GemSlotCount` / `UnlockedGemSlots` | `FusionLinkCount` | `m_reRollCount` Max |
|---|---:|---:|---|---:|---:|
| **White (`0`)** | `0` | `0` | `1..4` (`m_potential.GemSlotCount`) | `0..2` if `CanUsePotential && !IsPotentialOffhand && GemSlotCount >= FusionLinkCount*2` | `0` |
| **Blue (`1`)** | `1..3` (`+ GemSlotCount <= 4`) | **`0`** | `0..3` (`m_potential.GemSlotCount`) | **`0`** | `5` |
| **Purple (`2`)** | `1..3` (`+ GemSlotCount <= 4`) | `1..2` (up to `4 regular + 2 purple = 6`) | `0..3` (`m_potential.GemSlotCount`) | **`0`** | `10` |
| **Unique (`3`)** | Innate `Type=3` (keep as-is) | — | `min(4, 1 + m_extraGemSlots)` for socketable items | **`1`** when count ≥ 2, otherwise **`0`** | `0` |

#### Per-Item Eligibility Functions (Build 37081 Disassembled)
- **`CanHaveGems(itemType)` (`0x0B49D18`)**: `ArmourType != 0 || IsMainhandWeapon || IsGemEligibleOffhand (Shield || Quiver || Tome=38 || Pipe=39) || TrinketType == 1 (Ring)`. Returns `false` for Tools, Orbs (`W=32`), Lights (`W=33`), Offhand Trinkets (`W=41`), and misc offhands (`W=0,S=0,Q=0`).
- **`CanUsePotential(itemData)` (`0x0B485FC`)**: `!itemData.UniqueItemConfig.IsUnique && CanHaveGems(itemData.ItemType)`. **ALL non-Unique Weapons, Shields, Armor, Rings, Quivers, Tomes, and Pipes have `CanUsePotential == true`!**
- **`GetGemSlotCount` (`0x0B49904`)**:
  - If `!CanHaveGems` -> `0` (gems are engine no-ops).
  - If `CanUsePotential == true` (including **non-Unique Rings & Quivers** and **non-Unique items set to Gold in Free Mode**): returns **`m_potential.GemSlotCount` (`0..4`) directly**, ignoring `Rarity` and `nonPurpleAffixCount`! Writing `> 4` throws `IndexOutOfRangeException -> int3`.
  - If `CanUsePotential == false` (**Unique** with `CanHaveGems == true`):
    - **Unique Rings (`TrinketType == 1`)**: returns `(Rarity == 0) ? 1 : 0` (`0` at Gold, `1` at White).
    - **Unique non-Ring gear**: returns `Clamp(BaseGemSlots[Rarity] + m_extraGemSlots, 0, 4)` where **`BaseGemSlots = { 0(White): 2, 1(Blue): 0, 2(Purple): 0, 3(Gold): 1 }`**. Auto fusion link (`GetFusionLinkCount`) = `GetGemSlotCount >= 2 ? 1 : 0`.
- **`IsEnchantable` (`0x0B49BC0`)**: `true` for Mainhand Weapons, Armor, Shields, Quivers, Tomes, Pipes, Rings, Offhand Trinkets (`W=41`), and Tools (`ToolType != 0`); `false` for Orbs (`W=32`), Lights (`W=33`), and misc offhands (`W=0,S=0,Q=0`).
- **`IsPotentialOffhand(itemType)` (`0x94E318`)**: `ShieldType != 0 || QuiverType != 0 || WeaponType in {Orb(32), Light(33), Tome(38), Pipe(39), Trinket(41)}`. Excludes offhands from Vanilla manual link addition (`CanAddFusionLink`), though `GetFusionLinkCount` & `DisplayGems` support `FusionLinkCount` `0..2` on any `CanUsePotential` item with `GemSlotCount >= FusionLinkCount * 2` in Free Mode.
- **SimBridge `CreateInto` Safe Spawn Clamps (`RollPotential @ 0x1A1B761`)**:
  - Non-Potential Offhands (`lights`, `orbs`, `trinkets`, `jawGutter/plagueWhip`) -> `maxSafeForcedRarity = -1`.
  - Rings (`TrinketType=1`) & Quivers (`QuiverType=1`): `T1 = 0, T2 = 0` weighted -> clamp forced spawn rarity to **Magic max (`1`)**.
  - Pipes (`WeaponType=39`): clamp forced spawn rarity to **White (`0`)** (`T1 = 0` weighted).
  - Tomes (`W=38`) & Bowguns (`W=40`): safe up to **Plagued (`2`)**.
  - Post-spawn dual-frame WPM edits bypass `RollPotential` safely in Free Mode.

#### Build 37081 3-Tier Rule Architecture (Gear Forge 2.0)
- **Tier 0 — Hard Engine Crash Guards (ALWAYS ENFORCED in both Vanilla & Free Mode)**:
  - Buffer bounds: `m_count <= 6`, `m_potential.GemSlotCount <= 4`, `m_extraGemSlots <= 3`, `m_gemCount <= effectiveGemSlots <= 4`, `FusionLinkCount <= 2` AND `effectiveGemSlots >= FusionLinkCount * 2`, `RuneSlots` `0..7`.
  - All populated affix/facet/gem/gem-enchant/rune GUIDs MUST resolve to non-zero runtime `SmallRefId`s.
  - SimBridge `CreateInto` ALWAYS spawns with `MaxSafeForcedRarity`; Free Mode rarity/affix/socket overrides apply post-spawn via WPM.
  - `#23` Weapon/Rune safety: require non-zero `ArmamentIdx`, block in-place Transform of currently equipped weapons, sanitize incompatible runes on weapon Transform (re-init 4 slots for 1H / 8 for 2H), enforce `<= 16` distinct passive-modifier (`EquippedModifier`) runes across `Utility + RH + LH` (`RefreshRuneModifiers` 16-slot stack `Span`).
  - Engine no-op gates: disable Gems when `!CanHaveGems` (and Unique Ring at Rarity 3), disable Affixes when `!IsEnchantable`.
  - Personal co-op scope (`writeAllowed`) preserved on all mutations.
  - Non-blocking warnings: NPC White-downgrade assert trap (`ConvertPotentialRarity` asserts `nonPurple + GemSlotCount <= 4`) and `#24` Whole-Hero 81-modifier cap (`MaxModifierListCapacityForHero = 0x51`).
- **Tier 1 — Vanilla Rules Mode (`freeMode = false`, default)**: Authentic Open Beta rules (`nonPurple + sockets <= 4`, `EnchantedGemSlotsMax = 3`, White-only non-offhand fusion links, White=0 affixes, Blue=0 purple, Purple<=2 purple, `allowedItemMask`, `GroupType`, `GemFamilyFlags`, `WeaponClass`, Unique innate/rarity lock, static rune slot lock, no duplicates).
- **Tier 2 — Deep Free Mode (`freeMode = true`)**: Propagated end-to-end across C++ requests, HTTP JSON, and `memory_engine.cpp`. Unlocks 0..6 arbitrary affixes (incl. 0 downsides, White+affixes, Blue+purple, all 959 Hero-global/event/ClassTrait affixes, Unique innate & Facet edits), 0..4 sockets + 0..2 fusion links on Blue/Purple/Offhands/non-Unique Rings & Quivers (6 affixes + 4 gems simultaneously), persist-safe Gem Tier switching (`Chipped T0 / Mottled T5 / Clear T10`) + `ExaltStacks 0..3` + custom `enchGuid`, rune static-slot overwrite (`(flags & ~0x01) | 0x02 | 0x04`), and direct `CreationLevel`/`Seed`/`Durability` edits.

#### Unmodded Vanilla Save/Load Persistence & Real-Activation Audit (Build 37081)
Verified directly against `ToPersistent` (`0x00A52594`), `LoadPersistentItem` (`0x00AF2770..0x00AF2F19`), `GemEnchantment::TryFromPersistent` (`0x03BF4AB4`), `ItemStatsSystem` (`0x00B4639B`), and `GetItemStatMask` (`0x00B4855C`):
- **`ValidatePersistentItem` / `ValidatePersistentItemEnchantments`**: 0 callers in Build 37081 — never runs on save or load. All Free Mode rarity, 0..6 affix, 0-downside, 4-socket, 1–2 fusion link, Ring/Quiver socket, Unique affix/facet/`m_extraGemSlots`, and `RuneSlots[0..7]` edits persist 100% verbatim across unmodded save/reload.
- **Gem `Enchantment.Level` Reset on Reload (`GemEnchantment::TryFromPersistent @ 0x03BF4B42`)**: While `m_gem`, custom `enchGuid`, and `ExaltStacks (0..3)` persist verbatim, `GemEnchantment.Enchantment.Level` is unconditionally overwritten with `gemData.get_EnchantmentLevel()` (`Chipped=0, Mottled=5, Clear=10`) on every reload. Gear Forge 2.0 therefore normalizes written gem `Level` to native `(DropLevel + 1) / 4` and provides persist-safe Gem Tier sibling switching (`Chipped/Mottled/Clear` via `gemGuid`) + `ExaltStacks 0..3`.
- **Slot-Local `GetItemStatMask` & `DamageSchoolOverride` Guards (Tier 0, ALWAYS enforced)**:
  - `Mainhand = 0x06CA101F`, `Armor = 0x00301F61`, `Shield = 0x010430C1`, `Tool = 0x1801D010` (`FishingRod = 0xF801D010`), `Offhand = 0x00001001` (bit 12 cleared if `durability <= 0`, bit 0 cleared if `weight <= 0`), `Ring = 0x00000000`.
  - Any affix with `(itemStatMask & ~supportedItemStatMask) != 0`, `isDamageOverride && !canAttack`, `deadStub` (`extraGemSlot` `1998447882062557331`, empty `Modifiers: []`), same-item `ExclusiveGroup != 0` collision, or same-item duplicate `hasHeroModifier` (which deduplicates at `MaxStacks=1` in `ModifierSystem::AddModifier`) is blocked in Tier 0 so every equipped affix genuinely activates and persists in the 100% unmodded game.

### 3.5 All 37 Valid Facets (`m_facet`, `EnchantmentType = 4`)

Stored in `ItemEnchantmentComponent.m_facet` (`+0x168`, 6 bytes). Only one facet per item; **obeys `GroupType` mutual exclusion** (`0x3A9B692`)!

- **Weapons (`0x0006`)**: `attackStaminaCostDecreased1`, `attackSpeedIncreased1`, `poiseDamageIncreased1`, `criticalChanceIncreased1`, `criticalDamageIncreased1`, `criticalDamageDisabled`, `focusGainOnHitIncreased1`, `damageIncreased1`, `damageIncreased2`, `damageIncreased3`, `bleedDamageOverride`, `fireDamageOverride` (`G=9`), `iceDamageOverride` (`G=9`), `lightningDamageOverride` (`G=9`), `plagueDamageOverride` (`G=9`).
- **Armor (`0x0078`)**: `purified` (净化), `frostwoven` (霜织), `fireproof` (防火), `insulated` (绝缘), `stable` (稳固), `bulky` (厚重), `dense` (坚实), `agile` (敏捷).
- **Single-Slot Armor**: `frantic` (狂躁, `Pants 0x20`), `rapid` (急速, `Gloves 0x40`).
- **Shield (`0x0100`)**: `stable`, `meditative` (冥想), `fireproof`, `blunt` (钝重), `dense`, `insulated`, `purified`, `frostwoven`.
- **Multi-Slot / Universal**: `regular` (`0x1FE`), `mystic` (神秘, `0x178`), `durable` (耐用, `0x17E`), `indestructible` (坚不可摧, `0x17E`).

### 3.6 Modifier Roll Value Curves (`Level 1..10`, `ExaltStacks 0..3`)

Each `EnchantmentDataAsset.ModifierDataRef` points to a `ModifierDataAsset` whose `Modifiers[][1]` holds:
- `StatType` (`Quantum.StatType`, `0..154`)
- `ModificationType` (`0=Base` flat, `1=Percentage`, `2=CompoundingPercentage`)
- `ScalingData.Scaling.Keys`: `ext=42` binary curve (`2B` header `000c` + `N × 16B` pairs of little-endian `int64 FP Time` + `int64 FP Value`, divide by `65536.0`).

Across the `1,010` active enchantments:
- **`480`** have direct scaling curves (`344` span `x = 0..10` for `Enchantment.Level`, `90` are constant `0..0`, `25` span `0..5`, `22` span `1..6`, `18+` span `1..41` for Gems by `ItemLevel`).
- **`530`** are conditional/triggered/keyword modifiers whose values sit inside nested `Event` / `Effect` payloads.
- **Exact display formula for `x ∈ [0, 10]`**:
  ```text
  baseVal(level) = piecewiseLinearEval(curve.Keys, clamp(level, minX, maxX))
  exaltedVal(level, exaltStacks) = baseVal(level) * (1.0 + ExaltPowerBonusByStacks[exaltStacks])
  // ExaltPowerBonusByStacks: [0 -> +0%, 1 -> +20%, 2 -> +50%, 3 -> +100%]
  ```
  Example: `maxStaminaIncreased` curve `[[0, 5], [10, 15]]` -> `Level 10 = +15`, `Exalt 3 = +30`. `staminaCostReduced` curve `[[0, -0.05], [10, -0.15]]` -> `Level 10 = -15%`, `Exalt 3 = -30%`.

---

## 4. Gems -> Per-Slot Enchantment Mapping & Fusion Links

### 4.1 `EnchantGemItemDataAsset` Schema

```json
{
  "FamilyType": 1024,
  "Enchants": {
    "0": { "Id": { "Value": "2284529892511425453" } },
    "1": { "Id": { "Value": "2284529892511425453" } },
    ...
    "7": { "Id": { "Value": "2284529892511425453" } }
  }
}
```

`Quantum.GemEnchantSlot` indices (verified in `0x3A9FD34`): `Weapon=0, Shield=1, Offhand=2, BodyArmor=3, HeadGear=4, Pants=5, Gloves=6, Ring=7`.

**In Open Beta (`beta-all.jsonl`), ALL `63 / 63` gems map all 8 slots (`0..7`) to the exact same enchantment GUID.**

### 4.2 Complete 21 `GemFamilyFlags` × 3 Tiers (All 63 Gems)

| `FamilyType` (Flag) | 3 Tiers (`DropLevel`: `1 / 21 / 41`) | Mapped Enchantment | `Group` | Curve (`[x, val]`) |
|---:|---|---|---:|---|
| `1` (`Amethyst`) | `chipped / mottled / clearAmethyst` | `plagueDamageIncreased` | `0` | `[[1,0.05],[21,0.07],[41,0.10]]` |
| `2` (`Quartz`) | `chipped / mottled / clearQuartz` | `lightningDamageIncreased` | `0` | `[[1,0.05],[21,0.07],[41,0.10]]` |
| `4` (`Ruby`) | `chipped / mottled / clearRuby` | `fireDamageIncreased` | `0` | `[[1,0.05],[21,0.07],[41,0.10]]` |
| `8` (`Sapphire`) | `chipped / mottled / clearSapphire` | `coldDamageIncreased` | `0` | `[[1,0.05],[21,0.07],[41,0.10]]` |
| `16` (`Spike`) | `small / medium / largeSpike` | `physicalDamageIncreased` | `0` | `[[1,0.05],[21,0.07],[41,0.10]]` |
| `32` (`BlackPearl`) | `chipped / mottled / clearBlackPearl` | `maxStaminaCapReduced` | `0` | `[[0,-0.10],[10,-0.10]]` |
| `64` (`BloodStone`) | `chipped / mottled / clearBloodStone` | `healthRegenIncreased` | `0` | `[[1,0.50],[41,1.00]]` |
| `128` (`Diamond`) | `chipped / mottled / clearDiamond` | `criticalDamageIncreased` | `0` | `[[1,0.20],[41,0.40]]` |
| `256` (`Dianite`) | `chipped / mottled / clearDianite` | `dodgeStaminaCostReduced` | `0` | `[[1,-0.20],[41,-0.40]]` |
| `512` (`Emerald`) | `chipped / mottled / clearEmerald` | `staminaRegenIncreased` | `0` | `[[1,0.05],[41,0.15]]` |
| `1024` (`Fang`) | `tiny / mottled / clearFang` | `retaliationIncreased` | `0` | `[[1,0.15],[41,0.25]]` |
| `2048` (`Feather`) | `tiny / mottled / clearFeather` | `weightReduced` | `0` | `[[1,-10],[41,-20]]` |
| `4096` (`Granite`) | `chipped / mottled / clearGranite` | `staggerDamageIncreased` | `0` | `[[1,0.05],[21,0.07],[41,0.10]]` |
| `8192` (`Jade`) | `chipped / mottled / clearJade` | `maxStaminaIncreased` | `0` | `[[1,10],[41,20]]` |
| `16384` (`Jewel`) | `chipped / mottled / clearJewel` | `maxFocusIncreased` | `0` | `[[1,20],[41,50]]` |
| `32768` (`Marble`) | `chipped / mottled / clearMarble` | `maxHealthIncreased` | `0` | `[[1,0.10],[41,0.20]]` |
| `65536` (`Meteorite`) | `chipped / mottled / clearMeteorite` | `maxFocusCapReduced` | `0` | `[[0,-0.15],[10,-0.15]]` |
| `131072` (`MoonStone`) | `chipped / mottled / clearMoonStone` | `focusRegenIncreased` | `0` | `[[1,0.20],[41,0.30]]` |
| `262144` (`ShieldEmblem`) | `chipped / mottled / clearShieldEmblem` | `gainBarrierOutOfCombat` | `0` | `[[1,0.05],[21,0.07],[41,0.10]]` |
| `524288` (`Skull`) | `small / medium / largeSkull` | `maxHealthCapReduced` | `0` | `[[0,-0.10],[10,-0.10]]` |
| `1048576` (`Topaz`) | `chipped / mottled / clearTopaz` | `parryStaminaCostReduced` | `0` | `[[1,-0.20],[41,-0.40]]` |

### 4.3 Gem Fusion Links (`RarityConfigData.GemFusions.m_list` — 93 Recipes)

- **Mechanism (`GetGemFusion @ 0x3A992D4`)**: Reads `RarityConfigData.GemFusions.m_list`. Each entry is `{ FamilyTypeA (bitmask), FamilyTypeB (bitmask), BonusModifierDataRef (GUID) }`.
- **Slot pairing**: On White gear with `FusionLinkCount >= 1`, sockets `(0, 1)` are fused (Link 0); when `FusionLinkCount == 2` (requires `GemSlotCount == 4`), sockets `(2, 3)` are fused (Link 1).
- **Manual addition (`CanAddFusionLink @ 0x3A96638`)**
  `CanUsePotential(itemData) && Rarity == 0 && !IsPotentialOffhand(itemType) && FusionLinkCount < 2 && GemSlotCount >= FusionLinkCount * 2 + 2`.
- **Unique 2 + 1** means two ordinary sockets sharing a link. With the enchantment component present, set `extraGemSlots = 1` for two sockets. Leave both Potential bytes alone. Three or four sockets still give exactly one link. Unique rings and non-socketable trinkets have none.
- **Runtime evidence** from the local Open Beta `GameAssembly.dll` (SHA-256 prefix `8cc741e834bc9886`, RVAs). `GetFusionLinkCount` at `0x1256B78` checks `CanUsePotential`. The false branch at `0x1A3E7B2` returns `GetGemSlotCount(item) >= 2 ? 1 : 0`. `GetGemSlotCount` at `0x9C7E6C` checks the item type and uses the Unique base plus extras. `ModifierSystem.ActivateModifiersForItem` calls `GetGemFusions` at `0x125673E`. `GetGemFusionInfo` at `0x1256AFC` checks the link index, reads a pair starting at twice that index and uses the integer mean of the two gem drop levels.
- **Single-player check** on a spare Midnight Blade (`3220022798894100568`). Apply two sockets, refresh and check for `0/2` and `No Fusion`. Insert Clear Amethyst and Clear Ruby, confirm the first pair's damage modifier in game and compare equipped stats before and after. Reopen the inventory and reload the save to check persistence. Offline tests cover the request, both simulated inventory frames, the returned snapshot and recipe preview. Damage and persistence still need live verification.
- **Key synergy patterns (93 entries -> 77 unique bonus modifiers)**:
  - **Elemental + Elemental** (`Amethyst/Quartz/Ruby/Sapphire/Spike` pairs) -> `damageIncreasedModifierA`
  - **Elemental + Tradeoff Gem** (`BlackPearl/Meteorite/Skull`) -> Elemental **Damage Infusion** (Plague / Lightning / Fire / Ice / Bleed)
  - **Elemental + `Diamond`** -> Critical Damage vs matching status (`Infected / Burning / Frozen / Bleeding`)
  - **Elemental + `Fang`** -> Elemental **Retaliation Infusion**
  - **Elemental + `Granite`** -> Matching **Buildup Increased** (`Infection / Shock / Burn / Frost / Bleed`)
  - **Elemental + `BloodStone/Marble/Emerald/Jade/Jewel/MoonStone/ShieldEmblem`** -> Damage Increased at Full/Low HP, Full/Low Stamina, Full/Low Focus, or With Barrier
  - **`Feather` + any non-tradeoff gem** -> `movementSpeedIncreasedModifierA` (`Spike+Feather` = Physical Damage Taken Reduced, elem+`Feather` = Elemental Damage Taken Reduced)
  - **`BlackPearl/Meteorite/Skull` pairs** -> `maxFocusIncreased` (`BP+Skull`), `maxStaminaIncreased` (`Met+Skull`), `lifestealIncreased` (`BloodStone/Marble` + tradeoff), `attackSpeedIncreased` (`Feather` + tradeoff), `dodgeWindowIncreased` (`Dianite` + tradeoff), `parryWindowIncreased` (`Topaz` + tradeoff)
  - *Complete 93-row list resides in `beta-config.json["1343165056715770811"].data.GemFusions.m_list`.*

---

## 5. Memory Layout Verification & Direct-Write Verdict

All offsets verified against `global-metadata.dat` v39 and `GameAssembly.dll` disassembly (`Build 27544212`):

| Struct | Base Offset in `InventoryItem` (`0x1B8`) | Size | Field Verification |
|---|---|---|---|
| `Nullable<ItemEnchantmentComponent>` | `+0x114` (`HasValue` byte) / **`+0x118`** | `0x5C` | `+0x00 m_reRollCount (i32)`, `+0x04 m_potential.StoredPoints (i32)`, `+0x08 m_potential.FusionLinkCount (u8)`, `+0x09 m_potential.GemSlotCount (u8)`, `+0x0C m_enchantments[6]` (`6×6B`), `+0x30 m_gemEnchantments[4]` (`4×8B`), `+0x50 m_facet (6B)`, `+0x56 m_count (u8)`, `+0x57 m_gemCount (u8)`, `+0x58 m_extraGemSlots (u8)`. |
| `Enchantment` | inline | `6B` | `+0x00 int16_t ExaltStacks (0..3)`, `+0x02 int16_t Level (1..10)`, `+0x04 uint16_t m_data` (`SmallRefEnchantmentData`). |
| `GemEnchantment` | inline | `8B` | `+0x00 Enchantment (6B)`, `+0x06 uint16_t m_gem` (`SmallRefEnchantGemItemData`). |
| `Nullable<WeaponComponent>` | `+0x174` (`HasValue` byte) / **`+0x178`** | `0x28` | `+0x00 HeroRuneSlot RuneSlots[8]` (`8×4B`: `+0x00 uint16_t m_rune`, `+0x02 uint8_t m_flags`, `+0x03 pad`), `+0x20 int32_t ArmamentIdx`. |
| `SmallAssetRefStorage` | `MoonQuantumGame + 0x288 -> +0x50` | — | `+0x10 Gems[] (len 64, 1..63)`, `+0x18 Enchantments[] (len 1011, 1..1010)`, `+0x20 HeroRunes[] (len 540, 1..539)`. Each asset's `Guid` is `int64_t` at `+0x18`. |
| `Hero._UtilityRuneSlots_` | `Hero + 0xCB4` *(dyn via `il2cpp.GetFieldOffset - 0x10`)* | `32B` | `HeroRuneSlot[8]` (`8×4B`, identical layout to `WeaponComponent.RuneSlots`). |

**Direct-Write vs SimBridge Verdict**:
- **Direct dual-frame `WriteProcessMemory` (`fVer` + `fPred`)**: **100% sufficient** for modifying `RuneSlots[0..7]` (`m_rune` & `m_flags`), `m_enchantments[0..5]` + `m_count`, `m_gemEnchantments[0..3]` + `m_gemCount`, `m_potential.{StoredPoints, FusionLinkCount, GemSlotCount}`, `m_facet`, `m_extraGemSlots`, `m_reRollCount`, `Rarity`, `Level`, and `Durability`. Always match items by `ItemRef` independently on both frames, then run Protocol C (`ItemsPendingStatsUpdate` + dirty bump + `StatsComponent.m_updateRequested = 1`).
- **SimBridge required ONLY for**: creating brand-new items in empty slots (`InventoryAPI::CreateInto`) and gold operations (`AddGold` / `RemoveGold`) — unchanged from [item-spawner-spec.md](item-spawner-spec.md).
- **Clear invariant helper (`ClearPotentialGemState @ 0x3A97FB4`)**: Disassembly confirms it zeroes all 32 bytes of `m_gemEnchantments[0..3]` (`+0x30..+0x4F`), `m_gemCount` (`+0x57`), `m_extraGemSlots` (`+0x58`), `FusionLinkCount` (`+0x08`), and `GemSlotCount` (`+0x09`).

---

## 6. Build 37081 Open Beta Level Caps, Tooltip Visibility & Formatting Precision

All rules below were verified directly against `GameAssembly.dll` (Build 37081), `beta-config.json`, and `beta-all.jsonl`:

1. **Upgradeable Categories & Normal Level Caps (`HasUpgradeLevel @ 0x00BC103C`, `UI_GetMaxItemUpgradeLevel @ 0x04B0C5E8`)**:
   - `HasUpgradeLevel(itemType)` returns **`true` ONLY for Mainhand Weapons (incl. Bowgun) and Armor (`Helm/Body/Pants/Gloves`)**. It returns **`false`** for Shields, Offhands (`Quiver/Tome/Pipe/Orb/Light/Trinket`), Rings, and Gathering Tools.
   - Open Beta Blacksmith T6 normal cap (`UpgradeLevels.length` / `ActivityUpgradeLevelCapCurve` T1..T6 = `3, 7, 11, 15, 19, 34`): **`normalMaxLevel = 34`** for Weapons, Armor, and Shields. Rings, Offhands, and Gathering Tools have `UpgradeTemplate = 0` (`normalMaxLevel = 1`, non-upgradeable).
   - Engine hard clamp (`ItemConfigData.MaxUpgradeLevel`) remains `40` (accessible in Free Mode for upgradeable gear; `MaximizeGear()` targets `34` and leaves non-upgradeable gear level untouched).
2. **`GetRequiredLevel` (`0x03C5A204`) & `ItemTooltip` Visibility Matrix**:
   - **Top-right Level Diamond** (`HasUpgradeLevel @ 0x00BC103C`): Shown ONLY on Mainhand Weapons & Armor; hidden on Rings, Tools, Shields, Offhands.
   - **`需要等级` / Required Level** (`PopulateItemRequirements @ 0x04AD36CC`): Shown ONLY on Mainhand Weapons & Armor (`LevelRequirementsScalingCurve(Item.CreationLevel)`) and Gathering Tools (`ItemData.DropLevel`, e.g. Spruce Fishing Rod = `8`); hidden on Rings, Shields, Offhands.
   - **Durability** (`PopulateDurability @ 0x04ACDED8`): Shown whenever `maxDurability > 0` (including Rings and Tools).
   - **Weight** (`PopulateWeightInfo @ 0x04AD5F10`): Shown on Weapons, Armor, Shields, Offhands, and Rings (`0.0`); hidden on Gathering Tools.
3. **Gathering Tool `GetMaxEnchantments` (`0x01321BBC` / `UI_UpdateEnchantmentCount @ 0x04AD96E0`)**:
   - Gathering Tools have `CanUsePotential == false`; vanilla `RarityConfig` caps Blue Tools at **`3`** regular affixes (`附魔 3/3`) and Purple Tools (Pickaxe/Axe/Shovel) at **`5`** (`3` regular + `2` purple = `附魔 X/5`). Unique items render plain `附魔` with no `X/Y` counter (`0x04AD9782`).
4. **Curve Precision & Modifier Unit Classification**:
   - `scripts/generate_forge_rules.mjs` stores decoded Q16.16 curve key values at **6 decimal places** (`round(v, 6)`) so values like `11467 / 65536 = 0.174973` round faithfully to **`17%`** (not `18%`).
   - `ItemStatModifier` (`3c643c6d...`) and Hero `StatModifier` (`4edd3a7a...`) use separate `StatType` enums (e.g. `StatType 32` is `%` `fishingRareBiteChance` on `ItemStatModifier`, but flat `regenHealthInCombat` on Hero `StatModifier`). Percentage classification separates both enums and treats fractional event/trigger modifiers (`statType == -1, modType == 0`) as `%`.
