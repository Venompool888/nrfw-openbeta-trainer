# No Rest for the Wicked — Open Beta UI Kit & Icon Asset Inventory

Generated for **NRFW Open Beta External Trainer** (`mods/OpenBetaTrainer`).
All sprites and icons below are sourced directly from the official Open Beta UI Kit (`open beta/ui-kit/NRFW-Open-Beta-UI`) and Open Beta icon dataset (`open beta/public/game-assets/icons`, indexed by `open beta/diff/items.tsv` & `open beta/diff/classes.tsv`).

---

## 1. Binary Archive Summary (`src/nrfw_assets.pak`)

Built deterministically via `node scripts/pack_assets.mjs` (~13s using `sharp` Lanczos3 resampling + PNG optimization):

| Metric | Value |
| --- | --- |
| Resource ID (`app.rc`) | `201 RCDATA "nrfw_assets.pak"` (`nrfw::kAssetPakResourceId = 201`) |
| Archive Format | `NPAK` v1 (`16 B` header + `12 B/entry` directory + 4-byte aligned raw PNG blobs) |
| Total `.pak` Size | **6,149,424 bytes (5.86 MB)** (well within the 10 MB budget) |
| Total Packed PNG Entries | **1,744** |
| Official UI Kit Sprites | **83** (`525.5 KB`, `UiSprite` enum `0..82`) |
| Class Crest Icons | **25** (`64.3 KB`, `48x48` RGBA PNG — **24/24 playable classes + Cerim ID 42**, 100% coverage) |
| Deduplicated Item Icons | **1,636** unique `72x72` Lanczos3 PNGs (`5.27 MB`, SHA-256 content-deduplicated) |
| Catalog Item Coverage | **2,234 / 2,246 items (99.47%)** |

> Only 12 catalog items have no icon texture in the Open Beta game assets (`plagueWhip`, 4 starter `shackles*` pieces, 3 unused elemental runes `iceFlurry`/`fireUpswing`/`shockTriple`, `sandLimeBrick`, `mudClayBrick`, `noteA`, `houseArtificerTable`). `FindItemIconAssetIndex(guid)` returns `-1` for those so the UI falls back cleanly to a category glyph.

---

## 2. NPAK Binary Layout & C++20 Manifest API

Defined in `src/asset_manifest.hpp` / `src/asset_manifest.cpp` (`namespace nrfw`):

```cpp
// 16-byte header at offset 0
struct PakHeader {
    char     magic[4];   // "NPAK"
    uint32_t version;    // 1
    uint32_t entryCount; // 1744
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
- `int32_t FindItemIconAssetIndex(int64_t itemGuid) noexcept` — O(log N) binary search over 2,234 sorted GUIDs (`-1` if none).
- `int32_t FindClassIconAssetIndex(int32_t classId) noexcept` — O(1)/linear lookup over 25 class IDs (`-1` if none).
- `uint32_t GetTotalPackedAssetCount() noexcept` — returns total directory entry count (`1744`).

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

### F. Calm Canvas Washes, Tab 3 Shortcuts, LAN & De-Boxing Ornaments (v0.3.8+)

| Index | `UiSprite` Enum | Size | Bytes | Official Source | Recommended Usage & Alpha |
| ---: | --- | :---: | ---: | --- | --- |
| 61 | `CanvasWashUmber` | 639x332 | 36,343 | `01-ui-frames-panels/边框与面板/uiDanosProjectsBackground.png` | Edge-cropped seamless warm umber-parchment wash over `#111010`/`#131211` canvas (`alpha 35–65`) |
| 62 | `CanvasWashMist` | 640x360 | 2,535 | `02-backgrounds-loading-realms/主菜单与国度/uiFoggyBg.png` | Full-bleed dark obsidian-charcoal atmospheric mist backdrop (`alpha 110–170`) |
| 63 | `NavTabShortcuts` | 40x40 | 1,971 | `04-maps-minimap/地图标记/mapIcon.png` | Tab 3 (`附近捷径`) top-nav icon — matches `uiMenuHub*` cream-silver distressed style (`alpha 185` rest / `255` active) |
| 64 | `IconShortcutDoor` | 40x40 | 3,452 | `04-maps-minimap/地图标记/DoorwayMapIcon.png` | Hand-painted stone arched doorway icon for Shortcuts header / gate badges (`alpha 220–255`) |
| 65 | `IconWhisperSwirl` | 40x40 | 3,229 | `04-maps-minimap/地图标记/CerimWhispersMapIcon.png` | Official Cerim Whisper circular swirl emblem for radar/waypoint accents (`alpha 210–245`) |
| 66 | `IconLanOnline` | 40x40 | 3,221 | `07-icons-hud-input-glyphs/界面标记/uiOnlineIcon.png` | Golden globe with Cerim compass filigree — LAN server active / LAN dialog header (`alpha 240–255`) |
| 67 | `IconLanOffline` | 40x40 | 2,852 | `07-icons-hud-input-glyphs/界面标记/uiOfflineIcon.png` | Silver-ash slashed globe with filigree — LAN server stopped (`alpha 180–215`) |
| 68 | `IconRealmGlobe` | 40x40 | 3,285 | `07-icons-hud-input-glyphs/界面标记/uiMenuHubRealmIcon.png` | Distressed cream-silver globe for quiet top-bar LAN button at rest (`alpha 190–230`) |
| 69 | `TabActiveWash` | 150x52 | 7,268 | `01-ui-frames-panels/按钮与槽位/buttonSelectedBackground.png` | Borderless warm champagne-gold brushed highlight wash with faded edges — active tab or primary CTA wash (`alpha 65–120`) |
| 70 | `RowSelectedLines` | 359x66 | 7,754 | `01-ui-frames-panels/按钮与槽位/uiQuestSelected.png` | Delicate fading top & bottom antique-cream whisper lines (no vertical walls!) — active tab/row (`alpha 110–170`) |
| 71 | `HeaderBannerEmber` | 512x54 | 52,725 | `01-ui-frames-panels/通知与提示/uiHudNotificationBackTextureGold2.png` | Warm translucent ember-gold painterly banner with glowing chevron tip (`alpha 170–220`) |
| 72 | `DividerFiligreeGold` | 480x17 | 6,604 | `01-ui-frames-panels/花纹与分隔线/ichorOrnament02.png` | Warm antique-gold distressed hairline with Cerim knot flourish (`alpha 130–190`) |
| 73 | `DividerTitleDiamond` | 401x48 | 6,151 | `01-ui-frames-panels/花纹与分隔线/uiBoonScreenTitleOrnament.png` | Left-anchored delicate Cerim diamond crest extending into a fading hairline under section titles (`alpha 140–200`) |
| 74 | `OrnamentTabFleur` | 56x25 | 1,690 | `01-ui-frames-panels/花纹与分隔线/uiTabOrnamentLeft.png` | Minimalist champagne-gold Cerim chevron-fleur accent (`alpha 150–210`) |
| 75 | `ToggleDiamondOff` | 36x36 | 2,645 | `07-icons-hud-input-glyphs/界面标记/UIChallengesDailyDiamondEmpty.png` | Recessed dark obsidian diamond with filigree — F1–F6 toggle OFF (`alpha 200–230`) |
| 76 | `ToggleDiamondOn` | 36x36 | 2,433 | `07-icons-hud-input-glyphs/界面标记/UIChallengesDailyDiamondFilled.png` | Burnished antique-gold filled painterly diamond — F1–F6 toggle ON (`alpha 240–255`) |
| 77 | `PipDiamondOff` | 24x24 | 848 | `07-icons-hud-input-glyphs/界面标记/uiMenuPagePip.png` | Hollow distressed cream diamond pip — quiet bullet / inactive indicator (`alpha 130–175`) |
| 78 | `PipDiamondOn` | 24x24 | 1,186 | `01-ui-frames-panels/按钮与槽位/uiMenuPagePipSelected.png` | Luminous softly glowing warm-cream/gold diamond pip — active tab underline / active dot (`alpha 220–255`) |
| 79 | `IconArrowChevron` | 32x32 | 1,434 | `01-ui-frames-panels/按钮与槽位/uiSettingsSelectedIcon.png` | Warm-parchment Cerim right-pointing double-chevron for active row / CTA cue (`alpha 200–245`) |
| 80 | `IconVitalHealth` | 32x32 | 2,220 | `07-icons-hud-input-glyphs/界面标记/uiHudStatusHealthIcon.png` | Painterly dusty-rose diamond heart glyph next to HP bar (`alpha 220–245`) |
| 81 | `IconVitalStamina` | 32x32 | 1,823 | `07-icons-hud-input-glyphs/界面标记/uiHudStatusStaminaIcon.png` | Painterly moss-green stamina boot glyph next to Stamina bar (`alpha 220–245`) |
| 82 | `IconVitalFocus` | 32x32 | 1,409 | `07-icons-hud-input-glyphs/界面标记/uiHudStatusFocusIcon.png` | Painterly burnished-amber focus diamond glyph next to Focus bar (`alpha 220–245`) |

> **Visual Audit Notes for Existing Sprites (`33..42`)**:
> - **Cleanest for calm, border-light design**: `LogoHorizontal` (crisp molten gold), `DividerInventory` (subtle distressed line, alpha `90–140`), `DividerWicked` (centered V-chevron, alpha `110–160`), `OrnamentTopCentre` (refined top crest, alpha `120–170`), `HeaderBannerGold` (warm bronze-sepia with gold rim & right diamond, alpha `180–225`, keep natural wide aspect ratio), and `ButtonHighlightFrame` (light champagne hairline with pointed diamond endcaps & transparent center, alpha `110–170` on hover/active only).
> - **Use sparingly / low alpha**: `PanelBackdropWide` (`alpha 28–50`) and `PanelBackdropSquare` (`alpha 22–40`) have torn outer ink rims; prefer `CanvasWashUmber` (`61`) or `CanvasWashMist` (`62`) for full-bleed backgrounds.
> - **Avoid for de-boxed aesthetic**: `ButtonDoubleDiamondFrame` (`41`, `uiMenuButtonFrameTexture.png`) has an opaque pure-black interior with harsh pure-white geometric lines — prefer `TabActiveWash` (`69`), `RowSelectedLines` (`70`), or `ButtonHighlightFrame` (`40`).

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

Run from the repository root:

```powershell
node scripts/pack_assets.mjs
```

Outputs overwritten deterministically:
- `src/nrfw_assets.pak`
- `src/asset_manifest.hpp`
- `src/asset_manifest.cpp`
