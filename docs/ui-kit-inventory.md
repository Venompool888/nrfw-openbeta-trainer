# No Rest for the Wicked — Open Beta UI Kit & Icon Asset Inventory

Generated for **NRFW Open Beta External Trainer** (`mods/OpenBetaTrainer`).
All sprites and icons below are sourced directly from the official Open Beta UI Kit (`open beta/ui-kit/NRFW-Open-Beta-UI`) and Open Beta icon dataset (`open beta/public/game-assets/icons`, indexed by `open beta/diff/items.tsv` & `open beta/diff/classes.tsv`).

---

## 1. Binary Archive Summary (`src/nrfw_assets.pak`)

Built deterministically via `node mods/OpenBetaTrainer/scripts/pack_assets.mjs` (~17.5s using `sharp` Lanczos3 resampling + PNG optimization):

| Metric | Value |
| --- | --- |
| Resource ID (`app.rc`) | `201 RCDATA "nrfw_assets.pak"` (`nrfw::kAssetPakResourceId = 201`) |
| Archive Format | `NPAK` v1 (`16 B` header + `12 B/entry` directory + 4-byte aligned raw PNG blobs) |
| Total `.pak` Size | **5,980,128 bytes (5.70 MB)** (well within the 12 MB budget) |
| Total Packed PNG Entries | **1,716** |
| Official UI Kit Sprites | **61** (`376.0 KB`, `UiSprite` enum `0..60`) |
| Class Crest Icons | **25** (`64.3 KB`, `48x48` RGBA PNG — **24/24 playable classes + Cerim ID 42**, 100% coverage) |
| Deduplicated Item Icons | **1,630** unique `72x72` Lanczos3 PNGs (`5.25 MB`, SHA-256 content-deduplicated) |
| Catalog Item Coverage | **2,232 / 2,245 items (99.42%)** |

> Only 13 catalog items have no icon texture in the Open Beta game assets (`unarmed`, 4 starter `shackles*` pieces, 3 unused elemental runes `iceFlurry`/`fireUpswing`/`shockTriple`, `plagueWhip`, `sandLimeBrick`, `mudClayBrick`, `noteA`, `houseArtificerTable`). `FindItemIconAssetIndex(guid)` returns `-1` for those so the UI falls back cleanly to a category glyph.

---

## 2. NPAK Binary Layout & C++20 Manifest API

Defined in `src/asset_manifest.hpp` / `src/asset_manifest.cpp` (`namespace nrfw`):

```cpp
// 16-byte header at offset 0
struct PakHeader {
    char     magic[4];   // "NPAK"
    uint32_t version;    // 1
    uint32_t entryCount; // 1716
    uint32_t reserved;   // 0
};

// 12-byte directory entries immediately following header (offset 16)
struct PakEntry {
    uint32_t offset; // byte offset from start of .pak to raw PNG bytes
    uint32_t size;   // PNG byte length
    uint16_t width;  // pixel width
    uint16_t height; // pixel height
};
```

Lookup functions:
- `uint32_t GetUiSpriteAssetIndex(UiSprite s) noexcept` — O(1) index for any `UiSprite`.
- `int32_t FindItemIconAssetIndex(int64_t itemGuid) noexcept` — O(log N) binary search over 2,232 sorted GUIDs (`-1` if none).
- `int32_t FindClassIconAssetIndex(int32_t classId) noexcept` — O(1)/linear lookup over 25 class IDs (`-1` if none).
- `uint32_t GetTotalPackedAssetCount() noexcept` — returns total directory entry count (`1716`).

Recommended Win32 loading path (`asset_loader.cpp`):
1. `FindResourceW(hInst, MAKEINTRESOURCEW(nrfw::kAssetPakResourceId), RT_RCDATA)` -> `LoadResource` -> `LockResource` -> `SizeofResource`.
2. Verify `PakHeader::magic == "NPAK"` and `version == 1`.
3. Decode any `PakEntry` on demand via WIC (`IWICImagingFactory::CreateStream` -> `InitializeFromMemory(pakBase + entry.offset, entry.size)` -> `CreateDecoderFromStream` -> `GUID_WICPixelFormat32bppPBGRA` -> 32-bit top-down premultiplied DIB `HBITMAP` cached by `assetIndex`) and blit with `AlphaBlend` (`AC_SRC_ALPHA`).

---

## 3. Curated Official UI Kit Sprites (`enum class UiSprite`)

All UI sprites were visually inspected in `open beta/ui-kit/NRFW-Open-Beta-UI` to ensure genuine painted color artwork (excluding untinted grayscale shader masks).

### A. Inventory Category Tab Icons (`48x48`, RGBA PNG, trimmed & centered)

| Index | `UiSprite` Enum | Size | Bytes | Official Source (`NRFW-Open-Beta-UI/...`) | Usage |
| ---: | --- | :---: | ---: | --- | --- |
| 0 | `CatAll` | 48x48 | 1,871 | `07-icons-hud-input-glyphs/界面标记/uiMenuHubInventoryIcon.png` | All Items (`全部`) tab icon |
| 1 | `CatGear` | 48x48 | 3,922 | `06-icons-skills-runes-status/技能与效果/uiInventoryTabGearIcon.png` | Equipment (`装备`) inactive |
| 2 | `CatGearSelected` | 48x48 | 3,893 | `01-ui-frames-panels/按钮与槽位/uiInventoryTabGearIconSelected.png` | Equipment (`装备`) selected parchment-gold |
| 3 | `CatWeapon` | 48x48 | 2,908 | `06-icons-skills-runes-status/技能与效果/uiInventoryTabMainhandIcon.png` | Weapons inactive |
| 4 | `CatWeaponSelected` | 48x48 | 2,826 | `01-ui-frames-panels/按钮与槽位/uiInventoryTabMainhandIconSelected.png` | Weapons selected gold |
| 5 | `CatArmor` | 48x48 | 2,975 | `06-icons-skills-runes-status/技能与效果/uiInventoryTabArmorIcon.png` | Armor inactive |
| 6 | `CatArmorSelected` | 48x48 | 3,066 | `01-ui-frames-panels/按钮与槽位/uiInventoryTabArmorIconSelected.png` | Armor selected gold |
| 7 | `CatTools` | 48x48 | 2,301 | `06-icons-skills-runes-status/技能与效果/uiInventoryTabToolsIcon.png` | Tools (pickaxe) inactive |
| 8 | `CatToolsSelected` | 48x48 | 2,341 | `01-ui-frames-panels/按钮与槽位/uiInventoryTabToolsIconSelected.png` | Tools selected gold |
| 9 | `CatFood` | 48x48 | 3,386 | `06-icons-skills-runes-status/增益与状态/uiInventoryFoodIcon.png` | Food (`食物消耗`) inactive |
| 10 | `CatFoodSelected` | 48x48 | 3,387 | `01-ui-frames-panels/按钮与槽位/uiInventoryTabFoodIconSelected.png` | Food (`食物消耗`) selected gold |
| 11 | `CatConsumables` | 48x48 | 4,278 | `06-icons-skills-runes-status/技能与效果/uiInventoryTabConsumablesIcon.png` | Potions/Runes (`药剂符文`) inactive |
| 12 | `CatConsumablesSelected` | 48x48 | 4,178 | `01-ui-frames-panels/按钮与槽位/uiInventoryTabConsumablesIconSelected.png` | Potions/Runes (`药剂符文`) selected gold |
| 13 | `CatCrafting` | 48x48 | 2,068 | `06-icons-skills-runes-status/技能与效果/uiInventoryTabCraftingIcon.png` | Resources/Materials anvil (`资源材料`) inactive |
| 14 | `CatCraftingSelected` | 48x48 | 2,129 | `01-ui-frames-panels/按钮与槽位/uiInventoryTabCraftingIconSelected.png` | Resources/Materials anvil (`资源材料`) selected gold |
| 15 | `CatMisc` | 48x48 | 3,556 | `06-icons-skills-runes-status/技能与效果/uiInventoryTabMiscIcon.png` | Misc/Pouch (`杂物`) inactive |
| 16 | `CatMiscSelected` | 48x48 | 3,437 | `01-ui-frames-panels/按钮与槽位/uiInventoryTabMiscIconSelected.png` | Misc/Pouch (`杂物`) selected gold |
| 17 | `CatKeys` | 48x48 | 2,358 | `07-icons-hud-input-glyphs/界面标记/uiInventoryTabKeyIcon.png` | Keys/Quest (`任务钥匙`) inactive |
| 18 | `CatKeysSelected` | 48x48 | 2,371 | `01-ui-frames-panels/按钮与槽位/uiInventoryTabKeyIconSelected.png` | Keys/Quest (`任务钥匙`) selected gold |
| 19 | `CatTrinkets` | 48x48 | 3,611 | `06-icons-skills-runes-status/技能与效果/uiInventoryTabTrinketsIcon.png` | Rings/Trinkets inactive |
| 20 | `CatTrinketsSelected` | 48x48 | 3,637 | `01-ui-frames-panels/按钮与槽位/uiInventoryTabTrinketsIconSelected.png` | Rings/Trinkets selected gold |

### B. Selection Ring & Inventory Tile Chrome

| Index | `UiSprite` Enum | Size | Bytes | Official Source | Usage |
| ---: | --- | :---: | ---: | --- | --- |
| 21 | `TabSelectionRing` | 72x72 | 5,104 | `01-ui-frames-panels/按钮与槽位/uiCircleSelectedButton.png` | Hand-painted golden-cream halo ring around active category tab |
| 22 | `SlotBgNormal` | 84x84 | 5,458 | `01-ui-frames-panels/按钮与槽位/uiSlotBgLatest.png` | Dark recessed chipped-edge tile background (edge-to-edge trimmed) |
| 23 | `SlotBgMasterwork` | 84x84 | 7,070 | `01-ui-frames-panels/按钮与槽位/uiMasterWorksSlotBg.png` | Warm bronze-charcoal tile background |
| 24 | `SlotBgMagical` | 84x84 | 12,116 | `01-ui-frames-panels/按钮与槽位/uiRarityMagicalSlotBg.png` | Sapphire stardust tile background (Magic / Blue rarity) |
| 25 | `SlotBgPlagued` | 84x84 | 9,773 | `01-ui-frames-panels/按钮与槽位/uiRarityPlaguedSlotBg.png` | Crimson-plum infected vein tile background (Plagued / Purple) |
| 26 | `SlotBgUnique` | 84x84 | 12,285 | `01-ui-frames-panels/按钮与槽位/uiRarityUniquedSlotBg.png` | Burnished amber dust tile background (Unique / Gold) |
| 27 | `SlotSelectedFrame` | 88x88 | 3,194 | `01-ui-frames-panels/按钮与槽位/uiInventoryHighlightSlot04.png` | Crisp hand-painted warm-white frame for clicked/selected item tile |
| 28 | `SlotSelectedGlow` | 88x88 | 7,709 | `01-ui-frames-panels/按钮与槽位/uiMenuSlotSelect.png` | Luminous chipped ice-white tile hover/focus border |
| 29 | `SlotEquippedBadge` | 32x32 | 838 | `07-icons-hud-input-glyphs/界面标记/uiMenuInventoryEquipedIcon.png` | Official equipped hand/crest corner indicator |
| 30 | `SlotCountBackdrop` | 48x36 | 1,719 | `01-ui-frames-panels/界面底板/uiInventoryCountBackground02.png` | Dark ink corner brush behind bottom-right stack count |
| 31 | `SlotExaltedIndicator` | 64x64 | 1,263 | `01-ui-frames-panels/按钮与槽位/uiExaltedSlotIndicator.png` | Exalted item glow corner indicator |
| 32 | `GemSocketEmpty` | 32x32 | 1,860 | `01-ui-frames-panels/按钮与槽位/uiGemSlot01.png` | Circular runic gem socket icon (for 3 gem slots preview) |

### C. Painterly Panels, Dividers, Frames, Ornaments & Official Logo

| Index | `UiSprite` Enum | Size | Bytes | Official Source | Usage |
| ---: | --- | :---: | ---: | --- | --- |
| 33 | `PanelBackdropWide` | 640x295 | 29,206 | `01-ui-frames-panels/边框与面板/uiPopupWindowBackground02.png` | Atmospheric dark indigo-charcoal panel with faint filigree arcs |
| 34 | `PanelBackdropSquare` | 512x539 | 51,317 | `01-ui-frames-panels/边框与面板/uiPopupBackground.png` | Square dark painterly panel with torn ink edge & Cerim border |
| 35 | `HeaderBannerGold` | 512x54 | 23,761 | `01-ui-frames-panels/通知与提示/uiHudNotificationBackTextureGoldRim.png` | Warm bronze-sepia banner with glowing gold rim & diamond tip |
| 36 | `DividerWicked` | 560x14 | 2,194 | `01-ui-frames-panels/花纹与分隔线/uiWickedDivider.png` | Distressed horizontal divider with center V-chevron |
| 37 | `DividerInventory` | 465x6 | 3,417 | `01-ui-frames-panels/花纹与分隔线/uiInventoryPanelSeperator.png` | Subtle horizontal inventory panel separator |
| 38 | `OrnamentTopCentre` | 222x42 | 3,944 | `01-ui-frames-panels/花纹与分隔线/uiOrnamentTopCentre.png` | Cream chevron-diamond top section ornament |
| 39 | `OrnamentGoldFiligree` | 220x110 | 9,177 | `01-ui-frames-panels/花纹与分隔线/uiFoundersTag.png` | Molten-gold curved filigree corner flourish |
| 40 | `ButtonHighlightFrame` | 344x45 | 6,565 | `01-ui-frames-panels/按钮与槽位/uiButtonHighlightTexture02.png` | Pointed-diamond gold active/hover button frame |
| 41 | `ButtonDoubleDiamondFrame` | 260x72 | 4,572 | `01-ui-frames-panels/按钮与槽位/uiMenuButtonFrameTexture.png` | Double-diamond beveled header/button frame |
| 42 | `LogoHorizontal` | 360x101 | 39,810 | `10-official-media-kit/标志/nrftw-logo-horizontal.png` | Official molten-gold *No Rest for the Wicked* horizontal logo |

### D. Painterly Vital Bars (HP / Stamina / Focus / Meter Frame)

| Index | `UiSprite` Enum | Size | Bytes | Official Source | Usage |
| ---: | --- | :---: | ---: | --- | --- |
| 43 | `BarHpBack` | 320x43 | 4,564 | `07-icons-hud-input-glyphs/血条与进度/UiHudHpBarBackTextureDaniel.png` | Angled HP bar track background |
| 44 | `BarHpFill` | 320x43 | 11,786 | `07-icons-hud-input-glyphs/血条与进度/uiHudHpBarDaniel.png` | Painterly crimson HP bar fill |
| 45 | `BarStaminaBack` | 320x11 | 2,687 | `07-icons-hud-input-glyphs/血条与进度/uiStaminaBarCellBackground_0.png` | Stamina bar track background |
| 46 | `BarStaminaFill` | 320x11 | 5,836 | `07-icons-hud-input-glyphs/血条与进度/uiStaminaBarCellFill02_0.png` | Painterly emerald-moss Stamina fill |
| 47 | `BarFocusBack` | 320x10 | 3,363 | `07-icons-hud-input-glyphs/血条与进度/focusBarCellBack02.png` | Focus bar track background |
| 48 | `BarFocusFill` | 320x10 | 3,724 | `07-icons-hud-input-glyphs/血条与进度/focusBarCellFill02.png` | Painterly burnished-amber Focus fill |
| 49 | `BarMeterFrame` | 319x33 | 14,495 | `07-icons-hud-input-glyphs/钓鱼界面/meterFrame.png` | Hand-painted cream-gold chipped meter frame |

### E. Currency, Navigation Icons & Emblems

| Index | `UiSprite` Enum | Size | Bytes | Official Source | Usage |
| ---: | --- | :---: | ---: | --- | --- |
| 50 | `CurrencyGold` | 40x40 | 4,068 | `07-icons-hud-input-glyphs/货币/uiHudMoneyGoldIcon.png` | Official Cerim Gold Coin |
| 51 | `CurrencySilver` | 40x40 | 4,084 | `07-icons-hud-input-glyphs/货币/uiHudMoneySilverIcon.png` | Official Silver Coin |
| 52 | `CurrencyBronze` | 40x40 | 3,692 | `07-icons-hud-input-glyphs/货币/uiHudMoneyBronzeIcon.png` | Official Copper/Bronze Coin |
| 53 | `CurrencyCrucible` | 40x40 | 3,013 | `05-icons-items-equipment/道具与材料/gloamseed.png` | Official Gloamseed (Crucible currency) |
| 54 | `NavTabStats` | 40x40 | 1,598 | `07-icons-hud-input-glyphs/界面标记/uiMenuHubStatsIcon.png` | Tab 0 (`基础与职业`) icon |
| 55 | `NavTabClasses` | 40x40 | 3,191 | `07-icons-hud-input-glyphs/界面标记/uiMenuHubClassesIcon.png` | Classes panel icon |
| 56 | `NavTabInventory` | 40x40 | 1,623 | `07-icons-hud-input-glyphs/界面标记/uiMenuHubInventoryIcon.png` | Tab 1 (`物品栏与词条`) icon |
| 57 | `NavTabSettings` | 40x40 | 1,868 | `07-icons-hud-input-glyphs/界面标记/uiMenuHubSettingsIcon.png` | Tab 2 (`检测升级`) icon |
| 58 | `IconSearch` | 32x32 | 1,569 | `07-icons-hud-input-glyphs/界面标记/uiSearchIcon.png` | Search box magnifying glass glyph |
| 59 | `IconIchor` | 40x48 | 3,959 | `07-icons-hud-input-glyphs/界面标记/ichorIcon.png` | Plague Ichor emblem |
| 60 | `IconPlagueSkull` | 48x48 | 3,094 | `01-ui-frames-panels/通知与提示/uiPlagueToastSkull.png` | Plague skull emblem |

---

## 4. Class Crest Icons (25 / 25 — 100%)

All 24 playable Open Beta classes from `src/class_catalog.hpp` plus Cerim (`classId = 42`) are packed as `48x48` trimmed transparent RGBA PNG crests (sourced from `open beta/diff/classes.tsv` `icon` column):

- **猎人公会 (Hunters Guild)**: `1` Marauder, `21` Berserker, `22` Barbarian, `24` Archer
- **圣城卫队 (Sacrament Guard)**: `11` Guardian, `17` Dragoon, `27` Sentinel, `30` Knight
- **本源神教团 (Order of the Born God)**: `4` Cleric, `12` Paladin, `31` Crusader, `37` Monk
- **赶海人 (Seafarers)**: `2` Cutthroat, `3` Fencer, `10` Brute, `29` Warlord
- **不言者 (The Unspoken)**: `7` Pyromancer, `8` Frost Mage, `9` Storm Bringer, `40` Plaguebearer
- **断手会 (Severed Hand)**: `15` Assassin, `16` Wraith, `25` Rogue, `34` Harbinger
- **Special**: `42` Cerim

---

## 5. Regenerating the Asset Pack

Run from repo root or `mods/OpenBetaTrainer`:

```powershell
& "C:\Users\yuri\AppData\Local\Programs\nodejs\node.exe" "mods\OpenBetaTrainer\scripts\pack_assets.mjs"
```

Outputs overwritten deterministically:
- `mods/OpenBetaTrainer/src/nrfw_assets.pak`
- `mods/OpenBetaTrainer/src/asset_manifest.hpp`
- `mods/OpenBetaTrainer/src/asset_manifest.cpp`
