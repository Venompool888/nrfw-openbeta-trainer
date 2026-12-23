# No Rest for the Wicked — Open Beta Trainer UI Overhaul & Visual Asset Design Spec (`v0.4.0`)

> **Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.**  
> 100% Free / Non-Commercial Attribution License — See [LICENSE](../LICENSE) and [NOTICE](../NOTICE).  
> Official channels: [GitHub Releases](https://github.com/Venompool888/nrfw-openbeta-trainer/releases/latest) · [夸克永久分享](https://pan.quark.cn/s/f2975fac53da)

This specification defines the curated official painterly asset manifest, calibrated **Isola Sacra** world-map projection, unified **Calm Painterly Sacrament Obsidian/Umber** design system, **5-tab information architecture**, **`Ctrl+K` Command Palette**, and concrete pixel-budget wireframes synchronized across:

- **Desktop Win32 EXE** (`src/ui_main.cpp`, `src/theme.hpp`, WIC/GDI+AlphaBlend over `nrfw_assets.pak`)
- **PC Web Studio** (`web/pc/` — `1440×900` reference viewport)
- **Mobile / Android Web Companion** (`web/mobile/` — `390×844` reference viewport)

Every source asset listed below was verified on disk under `C:\Users\yuri\Desktop\nrfw-encyclopedia\open beta\ui-kit\NRFW-Open-Beta-UI\` and visually inspected on a dark `#211E1B` surface to reject untinted masks, white-edged banners, and cropped illustrations.

---

## 1. Exact Sprite Manifest Additions (`src/nrfw_assets.pak`)

### 1.1 Archive Budget Summary

| Component | Entries | Size (Bytes) | Size | Notes |
| --- | ---: | ---: | ---: | --- |
| Current `src/nrfw_assets.pak` (`v0.3.8`) | 1,744 | 6,149,424 | **5.86 MB** | 83 UI sprites (`0..82`) + 25 class crests + 1,636 item icons |
| New Curated UI Sprites (`83..122`) | 40 | 255,030 | **0.24 MB** | Finley/Danos portraits, 13 vendor pins, Whisper/Plague/POI/Time glyphs, compass ring |
| New Full Isola Sacra Surface Map (`123`) | 1 | 379,125 | **0.36 MB** | Stitched 4×4 official ortho tiles, `1024×1024` palette PNG (`q90`) |
| New Directory Entries (`41 × 12 B`) | — | 492 | 0.48 KB | `PakEntry` table expansion (`NPAK` v1 unchanged) |
| **Projected Total `nrfw_assets.pak`** | **1,785** | **6,784,071** | **6.47 MB** | **5.53 MB under 12.0 MB budget** |

> **Web Reuse (Single Source of Truth):** Do not duplicate the portraits or stitched world map into `web/` at full size if `remote_server.cpp` exposes `GET /api/asset/<UiSpriteName>` directly from the embedded `NPAK` resource (with `Cache-Control: public, max-age=86400, immutable`). That keeps `pack_web.mjs` and the Android APK lean while guaranteeing 100% visual parity across all three clients.

### 1.2 New `UiSprite` Enum Additions (Appended After Existing `82u` — Zero Index Churn)

All paths below are relative to `open beta/ui-kit/NRFW-Open-Beta-UI/`. `Pack Bytes` were measured using the exact `sharp` options from `scripts/pack_assets.mjs` (`lanczos3`, `compressionLevel: 9`, RGBA or `palette: true`).

| Idx | `UiSprite` Enum | Source File | Source Dim | Source Bytes | Pack Dim | Mode / Format | Pack Bytes | Purpose |
| ---: | --- | --- | :---: | ---: | :---: | --- | ---: | --- |
| 83 | `FinleyPortrait` | `03-compendium-illustrations-portraits/对话肖像/uiDialoguePortraitFinley.png` | 1024×1024 | 529,943 | 256×256 | `contain` RGBA | 60,434 | Finley Command Center hero portrait (cobalt caged-bird crown, full alpha) |
| 84 | `FinleyMapPin` | `04-maps-minimap/地图标记/vendorFinleyMapIcon.png` | 256×256 | 50,256 | 48×48 | `iconPad(2)` RGBA | 4,502 | Inactive Finley map pin (lavender sack + phoenix coin) |
| 85 | `FinleyPortraitPin` | `04-maps-minimap/地图标记/vendorFinleyPortreitMapIcon.png` | 512×512 | 131,064 | 64×64 | `iconPad(2)` RGBA | 5,943 | Active Finley pulsing map pin (diamond-cropped painted portrait) |
| 86 | `DanosPortrait` | `03-compendium-illustrations-portraits/对话肖像/uiDialoguePortraitMakerDanos.png` | 1024×1024 | 654,960 | 192×192 | `contain` RGBA | 47,998 | Master Builder Danos portrait (crimson beret, compass brooch) |
| 87 | `NavTabFinley` | `04-maps-minimap/地图标记/TraderMapIcon.png` | 256×256 | 30,697 | 40×40 | `iconPad(2)` RGBA | 1,916 | Top-nav icon for Tab 2 (`芬利与世界`) |
| 88 | `VendorSmithy` | `04-maps-minimap/地图标记/vendorSmithyMapIcon.png` | 256×256 | 30,543 | 40×40 | `iconPad(2)` RGBA | 2,210 | Fillmore (Blacksmith) restock / map icon |
| 89 | `VendorEnchanter` | `04-maps-minimap/地图标记/vendorEnchanterMapIcon.png` | 256×256 | 27,741 | 40×40 | `iconPad(2)` RGBA | 2,338 | Eleanor (Enchanter) restock / map icon |
| 90 | `VendorAlchemist` | `04-maps-minimap/地图标记/vendorAlchemistMapIcon.png` | 256×256 | 35,072 | 40×40 | `iconPad(2)` RGBA | 2,223 | Alchemist / potion vendor icon |
| 91 | `VendorBuilder` | `04-maps-minimap/地图标记/vendorBuilderMapIcon.png` | 256×256 | 46,290 | 40×40 | `iconPad(2)` RGBA | 3,048 | Danos (Sacrament Builder) action icon |
| 92 | `VendorCook` | `04-maps-minimap/地图标记/vendorCookMapIcon.png` | 256×256 | 41,090 | 40×40 | `iconPad(2)` RGBA | 3,261 | Gordon (Chef) restock icon |
| 93 | `VendorTailor` | `04-maps-minimap/地图标记/vendorTailorMapIcon.png` | 256×256 | 34,743 | 40×40 | `iconPad(2)` RGBA | 2,467 | Mira & Meri (Tailor) restock icon |
| 94 | `VendorWoodcrafter` | `04-maps-minimap/地图标记/vendorWoodcrafterMapIcon.png` | 256×256 | 30,235 | 40×40 | `iconPad(2)` RGBA | 2,218 | Whittacker (Woodcrafter) restock icon |
| 95 | `VendorFarmer` | `04-maps-minimap/地图标记/vendorFarmerMapIcon.png` | 256×256 | 37,845 | 40×40 | `iconPad(2)` RGBA | 2,395 | Farmer / seed vendor icon |
| 96 | `VendorInnkeeper` | `04-maps-minimap/地图标记/vendorInnkeeperMapIcon.png` | 256×256 | 29,326 | 40×40 | `iconPad(2)` RGBA | 2,221 | Caroline (Innkeeper) icon |
| 97 | `VendorCaptain` | `04-maps-minimap/地图标记/vendorCaptainOfGuardsMapIcon.png` | 256×256 | 50,840 | 40×40 | `iconPad(2)` RGBA | 3,325 | Captain Randolph (bounties) icon |
| 98 | `VendorWatcher` | `04-maps-minimap/地图标记/vendorWatcherMapIcon.png` | 256×256 | 35,122 | 40×40 | `iconPad(2)` RGBA | 2,473 | The Watcher (Seneschal / Crucible) icon |
| 99 | `VendorIrmgard` | `04-maps-minimap/地图标记/vendorIrmgardMapIcon.png` | 256×256 | 38,276 | 40×40 | `iconPad(2)` RGBA | 2,661 | Irmgard vendor icon |
| 100 | `VendorIlaria` | `04-maps-minimap/地图标记/vendorIlariaMapIcon.png` | 256×256 | 43,321 | 40×40 | `iconPad(2)` RGBA | 3,037 | Ilaria (rune/scribe) vendor icon |
| 101 | `WhisperUnlockedIcon` | `07-icons-hud-input-glyphs/界面标记/uiWhisperValueIcon.png` | 80×80 | 4,926 | 36×36 | `iconPad(2)` RGBA | 2,704 | Unlocked Whisper swirl pin (tint cyan-ivory) |
| 102 | `WhisperLockedIcon` | `07-icons-hud-input-glyphs/界面标记/uiWhisperAffixLock.png` | 48×88 | 5,464 | 36×36 | `iconPad(2)` RGBA | 1,701 | Locked Whisper padlock glyph |
| 103 | `PlagueZoneIcon` | `07-icons-hud-input-glyphs/界面标记/PlagueIcon.png` | 256×256 | 12,973 | 40×40 | `iconPad(2)` RGBA | 2,278 | Pestilence / Plague outbreak pin glyph |
| 104 | `PlagueHeartIcon` | `04-maps-minimap/地图标记/creepHeartMapIcon.png` | 256×256 | 48,682 | 40×40 | `iconPad(2)` RGBA | 3,184 | Plague boss / heart hotspot icon |
| 105 | `PlagueEnchantGlyph` | `07-icons-hud-input-glyphs/界面标记/uiEnchantPlague.png` | 40×40 | 2,264 | 36×36 | `iconPad(2)` RGBA | 1,903 | Amethyst crystal badge (Plagued / Exalt forge tag) |
| 106 | `MapPinBonfire` | `04-maps-minimap/地图标记/BonfireMapIcon.png` | 256×256 | 28,043 | 36×36 | `iconPad(2)` RGBA | 1,860 | Campfire / cooking hearth POI marker |
| 107 | `MapPinChest` | `04-maps-minimap/地图标记/ChestMapIcon.png` | 256×256 | 24,856 | 36×36 | `iconPad(2)` RGBA | 2,134 | Chest / Whisper Shard chest radar marker |
| 108 | `MapPinBoss` | `04-maps-minimap/地图标记/bossMapIcon.png` | 256×256 | 25,154 | 36×36 | `iconPad(2)` RGBA | 1,741 | Boss arena marker |
| 109 | `MapPinHouse` | `04-maps-minimap/地图标记/PlayerHouseMapIcon.png` | 256×256 | 28,606 | 36×36 | `iconPad(2)` RGBA | 1,921 | Player housing marker |
| 110 | `MapPinDeath` | `04-maps-minimap/地图标记/playerDeathMapIcon.png` | 256×256 | 28,991 | 36×36 | `iconPad(2)` RGBA | 1,596 | Death / corpse marker |
| 111 | `MapPinStar` | `04-maps-minimap/地图标记/StarMapIcon.png` | 256×256 | 22,498 | 32×32 | `iconPad(2)` RGBA | 1,256 | Exalted / God-Roll preset star & favorite pin |
| 112 | `MapPinSword` | `04-maps-minimap/地图标记/SwordMapIcon.png` | 256×256 | 20,357 | 32×32 | `iconPad(2)` RGBA | 1,355 | Combat telemetry / offense stat glyph |
| 113 | `MapPinShield` | `04-maps-minimap/地图标记/ShieldMapIcon.png` | 256×256 | 22,329 | 32×32 | `iconPad(2)` RGBA | 1,204 | Armor / survival category glyph |
| 114 | `TimeDawn` | `07-icons-hud-input-glyphs/界面标记/DaytimeDawnIcon.png` | 212×212 | 10,138 | 36×36 | `iconPad(2)` RGBA | 1,109 | Time-of-Day: Dawn (`黎明`) |
| 115 | `TimeDay` | `07-icons-hud-input-glyphs/界面标记/DaytimeDayIcon.png` | 212×212 | 15,925 | 36×36 | `iconPad(2)` RGBA | 1,329 | Time-of-Day: Noon / Day (`正午`) |
| 116 | `TimeDusk` | `07-icons-hud-input-glyphs/界面标记/DaytimeDuskIcon.png` | 212×212 | 9,964 | 36×36 | `iconPad(2)` RGBA | 1,140 | Time-of-Day: Dusk (`黄昏`) |
| 117 | `TimeNight` | `07-icons-hud-input-glyphs/界面标记/DaytimeNightIcon.png` | 212×212 | 10,461 | 36×36 | `iconPad(2)` RGBA | 1,153 | Time-of-Day: Night (`深夜`) |
| 118 | `TimeDiamondBack` | `09-misc-2d-art/零散素材/DaytimeBack.png` | 212×212 | 17,388 | 44×44 | `iconPad(2)` RGBA | 2,332 | Diamond horizon backdrop behind active time glyph |
| 119 | `TimeClockGlyph` | `06-icons-skills-runes-status/增益与状态/uiStatTimeIcon.png` | 128×128 | 11,155 | 36×36 | `iconPad(2)` RGBA | 1,699 | Hourglass glyph for Finley restock countdown |
| 120 | `DanosImageOrnament` | `01-ui-frames-panels/花纹与分隔线/uiDanosProjectImageOrnament.png` | 234×256 | 83,845 | 192×192 | `contain` RGBA | 25,843 | Crisp antique-gold runic ring (**Radar Compass** + **Finley countdown halo**) |
| 121 | `WhisperToastOrnament` | `01-ui-frames-panels/花纹与分隔线/uiWhisperToastBackgroundOrnament.png` | 1024×148 | 95,502 | 480×69 | `fitInside` RGBA | 23,644 | Subtle horizontal filigree divider for Command Palette / Whisper card |
| 122 | `MapAtmosphereBackdrop` | `04-maps-minimap/地图界面/uiUnkownMapBackground.png` | 2048×1152 | 563,193 | 512×288 | `fitInside` pal8 q88 | 17,274 | Dark atmospheric slate-fog backing behind Isola Sacra world map |
| 123 | `MapIsolaSacra` | Stitched 4×4 official `isolaSacra_ortho_{1..4}_{0..3}` tiles (see §1.4) | 16384×16384 | 153,141,952 | 1024×1024 | stitched pal8 q90 | 379,125 | Full-island **Isola Sacra** top-down rendered world map |

**Subtotal:** `40` single-file UI sprites = `255,030 B` (`249.1 KB`) + `1` stitched map = `379,125 B` (`370.2 KB`) = **`634,155 B` (`619.3 KB`)**.

> **Tint Note:** Sprites `87`, `101`, `103`, `104`, `106..119` are crisp white/monochrome hand-inked icons with true alpha channels (intended to be tinted by the game shader). Render them untinted in antique ivory (`#E8E0D2`) or apply a lightweight GDI/Canvas multiply tint (`#CFA65B` gold for active/Finley, `#76E7CE` sage-cyan for unlocked Whisper, `#B87FD6` amethyst for Plague, `#8A8072` weathered ash for locked).

### 1.3 Rejected Candidates (Visual Audit Findings)

| File | Reason Rejected |
| --- | --- |
| `04-maps-minimap/地图界面/uiUnkownMapBackground.png` (as map) | Flat dark fog backing only — contains **no** island coastline. Demoted to `MapAtmosphereBackdrop` behind the real stitched map. |
| `experimental/gallery/beta/sprites/uMapCompendium.png` | Cropped vertical (`1096×1992`) Sacrament-only decorative illustration — cannot project island-wide coordinates. |
| `experimental/gallery/beta/sprites/mapTutorialImage.png` | Stylized non-orthographic tutorial artwork (`2048×1024`) — coastline does not match metric `(X, Z)` coordinates. |
| `04-maps-minimap/地图界面/uiPlagueMapTitleBackground.png` | Bright white/grey torn misty borders on all sides; clashes harshly with `#131211`. Use `#2A1F33` amethyst wash + `PlagueEnchantGlyph` instead. |
| `04-maps-minimap/地图界面/uiMapCorruptionsBackground.png` | Pure white outer border (`alpha 0` inner fog, bright white rim). Rejected for same reason. |
| `07-icons-hud-input-glyphs/界面标记/uiPlagueIchorWheel.png` | Extremely dark/low-contrast (`1600×1288`, nearly invisible on `#211E1B`). Use `DanosImageOrnament` instead. |
| `01-ui-frames-panels/花纹与分隔线/uiTutorialSideCircleOrnament.png` | Nearly invisible single spiral stroke on `#211E1B`. Replaced by `DanosImageOrnament` (`uiDanosProjectImageOrnament.png`). |
| `07-icons-hud-input-glyphs/界面标记/uiDanosProjectLock.png` | Tiny low-detail brass dot; `WhisperLockedIcon` (`uiWhisperAffixLock.png`) is far sharper. |

### 1.4 Full-Island Isola Sacra World Map Mosaic Recipe (`MapIsolaSacra`)

The current Open Beta map uses the **15 unsuffixed PNGs** in `isolaSacra_ortho.zip`. Their decoded pixels match `04-maps-minimap/圣地岛其他图层/isolaSacra_ortho_{col}_{row}.png` in the UI kit. The packer reads those local copies. The earlier 1024×1024 estimate in the budget above is historical.

| Row | Column 1 | Column 2 | Column 3 | Column 4 |
| --- | --- | --- | --- | --- |
| 3 (north) | `1_3` | `2_3` | `3_3` | `4_3` |
| 2 | `1_2` | `2_2` | `3_2` | `4_2` |
| 1 | `1_1` | `2_1` | `3_1` | `4_1` |
| 0 (south) | `1_0` | `2_0` | `3_0` | Black |

Keep the southeast cell empty and exclude `_New` and region-specific variants to avoid revealing unreleased terrain. Each 4096×4096 tile scales to 512×512 on a fixed 2048×2048 black canvas. Keep the entire canvas so the normalized projection in §2 and all pin positions stay unchanged.

After rebuilding with `node scripts/pack_assets.mjs`, use the first 12 hex digits of the packed map PNG's SHA-256 for `ISOLA_MAP_REVISION` in `web/shared/sprites.js`. Both web routes cache the previous map as immutable. The companion tests check the revision against the packed PNG.

> **Optional Wave 2 enhancement:** If `pack_assets.mjs` ever switches to reading exact Unity `frameworks.worldMap.TextureSliceData` bounds (`isolaSacra_ortho`, `vault/beta/objects.tsv` file `4666`, pathID `-5818463307135284632`), update the 4 scalar constants below in a single place (`ISOLA_MAP_PROJ`).

---

## 2. Calibrated `(X, Z) -> (U, V)` Projection Formula

Verified visually and mathematically against `open beta/atlas/projections.tsv`, all 23 surface Whispers in `open beta/atlas/whispers.tsv`, and all 5 surface Finley instances in `open beta/atlas/npc-positions.tsv`.

A 2D similarity fit across the 7 biome centroids from `projections.tsv` yielded rotation **`θ = -0.22°`** (effectively **0.00° axis-aligned orthographic**) with uniform scale **`k ≈ 1.205 px / world-unit`** on the `1024×1024` stitched grid (implied tile span `S = 256 / 1.205 ≈ 212.45 m`, verified independently across 5 vertical landmark pairs giving `-dy/dZ ∈ [1.2015, 1.2323]`).

### 2.1 Exact Equations

For world position `(X, Z)` (Unity horizontal axes; `Y` is elevation):

```text
// Pixel coordinates on the 1024x1024 stitched MapIsolaSacra canvas:
px =  1.205 * X + 274.0
py = -1.205 * Z + 706.0

// Normalized UV coordinates (U ∈ [0, 1] left→right, V ∈ [0, 1] top→bottom):
U  =  0.0011767578 * X + 0.2675781250
V  = -0.0011767578 * Z + 0.6894531250

// Inverse (click/hover on map → world XZ):
X  = (px - 274.0) / 1.205
Z  = (706.0 - py) / 1.205
```

World bounds spanned by `U ∈ [0, 1], V ∈ [0, 1]`:
- `X ∈ [-227.39, +622.41]` (width `849.80 m`)
- `Z ∈ [-263.90, +585.89]` (height `849.80 m`)

### 2.2 Benchmark Verification Table (Requested Landmarks)

| Landmark | Region | World `(X, Y, Z)` | Projected `px, py` (`1024²`) | Normalized `(U, V)` | Residual / Placement Verification |
| --- | --- | --- | :---: | :---: | --- |
| **Marketplace** (`市场`) | Sacrament | `(225.59, 47.00, 150.72)` | `(545.8, 524.4)` | `(0.5330, 0.5121)` | **~8–14 px** — lands directly inside Sacrament central plaza between fountain & main keep |
| **Saltborn Tower** (`盐裔之塔`) | Shallows | `(-70.52, 18.12, 22.40)` | `(189.0, 679.0)` | `(0.1846, 0.6631)` | **~10–18 px** — lands on the broken twin-tower beach approach (`182, 694` eastern tower / `162, 676` bridge mid) |
| **Marin Village** (`马林村`) | Marin Village | `(209.14, 66.63, 470.32)` | `(526.0, 139.3)` | `(0.5137, 0.1360)` | **~6–12 px** — lands squarely inside the Marin Village courtyard (`536, 138`) |
| **Ashen Road** (`灰烬之路`) | Nameless Pass | `(375.10, 81.20, 224.75)` | `(726.0, 435.2)` | `(0.7090, 0.4250)` | **~8–12 px** — lands directly on the Nameless Pass entrance cliff arch above East District |
| **Windmill** (`磨坊`, extra check) | Lowland Meadows | `(148.65, 52.48, 42.79)` | `(453.1, 654.4)` | `(0.4425, 0.6391)` | **~18–26 px** — sits on the diagonal ramp directly west of the octagonal windmill tower (`485, 655`) |
| **Cerim Chamber** (`塞利姆密室`, extra check) | Nameless Pass | `(482.10, 117.59, 458.17)` | `(854.9, 153.9)` | `(0.8349, 0.1503)` | **~10–18 px** — lands cleanly on the Riven Twins bridge road approaching Caylen |
| **Central Chamber** (`中央密室`) | **Black Trench (Underground)** | `(11.12, 34.17, -1197.82)` | **Off-surface (`py=2149`)** | **Off-surface (`V=2.099`)** | **CRITICAL:** Separate underground scene (`sewer_ortho_*`, `Z ≈ -1048..-1198`). **Never clamp onto the surface coastline!** Render as a dedicated **Underground / Interiors inset pill strip** below/beside the map (`黑沟渠 · 中央密室`, `真菌神殿`, `沟渠深处`, `酒窖`, `浅滩地窖`, `塞利姆试炼`). |

> **Calibration Residual Honesty:** Overall across all 23 surface Whispers + 5 surface Finley spots, visual landmark placement error is **`~8–22 px` on `1024×1024`** (`~0.8%–2.1%` of map width), equivalent to **`~4–11 px`** when displayed inside a `500 px` panel. No single pin sits in open void.

### 2.3 All 7 Finley Vendor Spots (`open beta/atlas/npc-positions.tsv`)

| # | Zone (ZH / Source Key) | World `(X, Y, Z)` | Layer | Map `(U, V)` / Inset |
| ---: | --- | --- | --- | --- |
| 1 | 欧尔班沼泽地 (`finleySpotWestDam`) | `(29.08, 9.80, 139.49)` | Surface | `(0.3010, 0.5253)` |
| 2 | 马林森林 (`riverWestFinleySpot`) | `(201.83, 40.79, 311.33)` | Surface | `(0.4995, 0.3231)` |
| 3 | 无名山口 (`prisonCellsTopFinleySpot`) | `(522.80, 127.22, 349.16)` | Surface | `(0.8685, 0.2786)` |
| 4 | 水手寨 (`finleySpotHollowTower`) | `(61.71, 17.93, 89.66)` | Surface | `(0.3385, 0.5840)` |
| 5 | 低地草甸 (`finleySpotTreeStumpVista`) | `(288.25, 41.61, -15.40)` | Surface | `(0.5988, 0.7076)` |
| 6 | 黑沟渠 (`finleySpotWaterRoomBPipe`) | `(-142.52, 46.85, -1045.08)` | **Underground** | Inset chip (`黑沟渠`) |
| 7 | 浅滩地窖 (`coastCellarFinleySpot`) | `(1948.82, 32.97, -1107.86)` | **Interior** | Inset chip (`浅滩地窖`) |
| *(Quest)* | *无名山口牢笼 (`finleyCell/finleyTrapped`)* | *(547.85, 105.56, 386.72)* | *Surface (Quest NPC)* | *Optional dim indicator `(0.8973, 0.2344)`* |

*(Also note: `Temple of Day and Night` `(1718.88, -935.15)`, `Iona's Cavern` `(1347.86, -1444.45)`, `Spirit Cavern` `(1770.11, 397.70)`, and `Crucible Atrium` `(-4089.31, -2144.81)` are interior/instanced zones and belong in the same clickable Inset Strip — never clamped onto the island edge!)*

---

## 3. Visual Design System Refinement (Calm Painterly Sacrament)

Preserve MoonKnight's signature *No Rest for the Wicked* warm matte obsidian-and-brass palette from `src/theme.hpp`. **Pure luminance separation, zero 1px wireframe cages.**

### 3.1 Elevation & Surface Hierarchy

| Level | Token | Hex | Role |
| :---: | --- | :---: | --- |
| **0** | `kBgWindow` | `#131211` | Matte umber-obsidian canvas + subtle `CanvasWashMist` / `CanvasWashUmber` (`alpha 28–45`) |
| **1** | `kBgCard` | `#1A1816` | Primary borderless tonal card surface (`radius: 10px`) |
| **2** | `kBgCardElevated` | `#211E1B` | Interactive cards (toggles, stock items, active map HUD pills, hovered rows) |
| **3** | `kBgPopover` | `#221E1A` | Floating `Ctrl+K` Command Palette, pin tooltips, LAN QR modal (`1px #4A4034` halo + soft shadow) |
| **Well** | `kBgInput` | `#141210` | Recessed inputs/search wells with quiet bottom underline (`#2B2620`, focused `#8C7244`) |
| **Selected** | `kBgRowSelected` | `#292319` | Warm torchlit umber selection tint + fading `RowSelectedLines` whisper edge |
| **Plague Wash** | `kBgPlagueTint` *(new)* | `#261C30` | Subtle amethyst tint for Pestilence outbreak badges & corrupted affix rows |

### 3.2 Accent, Vital & Status Tokens + WCAG Contrast Audit

| Pair | Foreground | Background | Ratio | WCAG Status |
| --- | :---: | :---: | :---: | --- |
| `kTextPrimary / kBgWindow` | `#E8E0D2` | `#131211` | **14.28:1** | AAA |
| `kTextPrimary / kBgCard` | `#E8E0D2` | `#1A1816` | **13.51:1** | AAA |
| `kTextPrimary / kBgCardElevated` | `#E8E0D2` | `#211E1B` | **12.66:1** | AAA |
| `kTextSection / kBgCard` | `#DCD2C1` | `#1A1816` | **11.83:1** | AAA |
| `kTextSecondary / kBgCard` | `#A39889` | `#1A1816` | **6.25:1** | AA+ |
| `kTextSecondary / kBgCardElevated` | `#A39889` | `#211E1B` | **5.85:1** | AA+ |
| **`kTextMutedLift / kBgCard` *(new)*** | **`#8A8072`** | **`#1A1816`** | **4.56:1** | **AA** (upgrade active hint/caption text from `#736A5F` `3.33:1`) |
| `kTextMuted / kBgCard` | `#736A5F` | `#1A1816` | 3.33:1 | Decorative / disabled only |
| `kAccentGold / kBgWindow` | `#CFA65B` | `#131211` | **8.25:1** | AAA |
| `kAccentGold / kBgCard` | `#CFA65B` | `#1A1816` | **7.81:1** | AAA |
| `kTextDark / Brass CTA mid` | `#14110D` | `#CFA65B` | **8.30:1** | AAA |
| `kTextDark / kBtnPrimaryBg` | `#14110D` | `#B4904C` | **6.30:1** | AA+ |
| `kTextAlert / kBgCard` | `#DF8080` | `#1A1816` | **6.35:1** | AA+ |
| `kStatusConnected / kBgCard` | `#63AD77` | `#1A1816` | **6.55:1** | AA+ |
| `kStatusWaiting / kBgCard` | `#D4A454` | `#1A1816` | **7.79:1** | AAA |

**Key Rule:** Reserve Burnished Brass (`#C9A45A → #9F7D3E`) strictly for the **1–2 primary CTAs per view** (e.g., *Warp to Finley*, *Forge God-Roll*, *Apply Class*). Secondary actions use `kBtnAccentBg` (`#282219` with `#5A4A2F` hairline); destructive/stop actions use `kBtnDangerBg` (`#2B1B1A`).

### 3.3 Typography Scale (96 DPI Baseline — Scale via `MulDiv(px, dpi, 96)` on Win32)

| Role | Win32 Font (`Microsoft YaHei UI` / `Consolas`) | Web Font Stack | Size / Weight | Tracking / Notes |
| --- | --- | --- | :---: | --- |
| App Wordmark / Hero Stat | `title` + `LogoHorizontal` | `Cinzel / Noto Serif SC` | `18px / 600` | Warm ivory `#E8E0D2` or gold `#CFA65B` |
| Section Heading | `section` | `Noto Sans SC` | `13px / 600` | Left-anchored `DrawDiamond` + `DividerTitleDiamond` hairline |
| Body / Card Title | `body` / `bodyBold` | `Noto Sans SC` | `13px / 400–600` | Min line-height `1.35` on web |
| Dense Control / Label | `small` / `smallBold` | `Noto Sans SC` | `11.5px / 400–600` | Min active color `#8A8072` (AA) |
| Numeric / Coords / Hotkeys | `mono` / `monoBold` | `JetBrains Mono / Consolas` | `12px / 400–700` | `tabular-nums` so live counters never jitter |
| Inventory Stack Count | `countBold` | `Segoe UI / Inter` | `13px / 700` | 1px `#080605` drop shadow over `SlotCountBackdrop` |

### 3.4 Micro-Motion Specification (Low-Fatigue Painterly Feel)

All animations respect `prefers-reduced-motion: reduce` (Web) and skip redraws when minimized / inactive (Win32 `60–120 ms` coalesced timer tick; `~16 ms` only during active hover/pulse transition).

| Element | Trigger | Spec |
| --- | --- | --- |
| **Active Finley Map Beacon** | Always when Finley is live | Expanding concentric gold ring (`#CFA65B`): radius `1.0× → 2.4×`, alpha `0.65 → 0.0`, period `2.2s`, `ease-out` |
| **Trailing Vital Bar Delta** | HP / Stamina / Focus decrease | Instant main bar snap; muted ghost bar (`#E8C6B0` at `45%` alpha for HP, `#C8E0CC` Stamina, `#F0D59C` Focus) holds `280ms`, then eases over `420ms cubic-bezier(0.22, 1, 0.36, 1)` |
| **Finley Restock Countdown Ring** | Live countdown ticker | Circular arc sweeping CW around `FinleyPortrait` / `DanosImageOrnament` halo (`stroke: #CFA65B` → `#DF8080` under 60s), `tabular-nums` `MM:SS` |
| **Hover Glow & Card Lift** | Pointer hover | `140ms ease-out`: border tint `#282420 → #4A4034`, fill `#1A1816 → #211E1B`, subtle top `1px` specular warm sheen (`alpha 0.08`) |
| **Tab Switch & Active Indicator** | Tab click / `Ctrl+1..5` | `TabActiveWash` + `PipDiamondOn` slides horizontally (`180ms cubic-bezier(0.22, 1, 0.36, 1)`); content cross-fades `120ms` |
| **Command Palette (`Ctrl+K`)** | Hotkey / search pill | Backdrop dims `#0C0B0A @ 58%`, palette scales `0.97 → 1.0` & fades in `130ms ease-out` |
| **Radar Sweep & Target Ping** | Tab 4 active | Faint `22°` warm brass wedge rotates `1 rev / 6.0s` (`alpha 0.07`), brightening nearby shortcut pins as it passes |
| **God-Roll Forge Confirm** | Forge action success | Brief `350ms` burnished-gold border shimmer + toast slide-up (`160ms`, auto-dismiss `2.8s`) |

---

## 4. Synchronized 5-Tab Information Architecture

Unified across Desktop EXE, PC Web (`/pc/`), and Mobile Web (`/mobile/`). Keep keyboard shortcuts strictly free of `F8` and `F9` (reserved for in-game / Zh-Patch reload).

### Top Chrome (Persistent Across All 5 Tabs)
- **Left:** `LogoHorizontal` (compact) or Cerim crest + title `恶意不息 Open Beta 修改器` + version pill `v0.4.0`.
- **Center:** 5 horizontal navigation tabs with official icons + `PipDiamondOn` indicator (`Ctrl+1..5`):
  1. **核心与职业** (`NavTabStats`) — Core & Combat
  2. **芬利与世界** (`NavTabFinley`) — Finley & World
  3. **物品与锻造** (`NavTabInventory`) — Inventory & Forge
  4. **捷径与雷达** (`NavTabShortcuts`) — Shortcuts & Radar
  5. **升级与伴侣** (`NavTabSettings`) — Updates & Companion
- **Right:** `Ctrl+K` quick-command pill (`搜索 / 指令  Ctrl+K`), game attach status dot (`#63AD77` / `#D4A454` / `#C25A5A`), and quiet LAN globe badge (`IconLanOnline` / `IconLanOffline`).

### Tab 1 — Core & Combat (`核心与职业`)
- **Top Vitals & Telemetry Ribbon:** HP / Stamina / Focus painterly bars with trailing delta animation + quick Heal/Refill buttons + **Live Combat Stats Strip** (`Poise`, `Equip Load %`, `Armor`, `Crit %`, `Elemental Resist`, `Plague Resist`, `Focus Gain`, `DPS` if available) in crisp `tabular-nums`.
- **Categorized Toggle Cards** (3 clean borderless groups — each toggle shows `ToggleDiamondOn/Off`, hotkey badge, concise description):
  - *生存与战斗 (Survival)*: God Mode, Infinite Stamina, Infinite Focus, One-Hit Kill, No Fall Damage / Poise Lock
  - *制作与养成 (Crafting & Economy)*: Free Upgrades, Free Crafting, Infinite Durability, Zero Weight, Fast Loot
  - *体验增强 (QoL)*: Auto-Collect, Speed Multiplier slider, Camera/FOV or Drop Rate multiplier *(only toggles wired to live engine)*
- **Level, Core Attributes & Currencies:** Compact grid with official coin icons (`CurrencyGold/Silver/Bronze`, `CurrencyCrucible`, `IconIchor`) + quick `+1k / +10k / Max` actions.
- **24 Playable Classes Gallery:** 6-guild grouped cards with `48×48` official class crests, active crest halo, and 1-click *Apply Class* brass CTA.

### Tab 2 — Finley & World (`芬利与世界`)
- **Left Column — Finley Command Center (`36%` Desktop / `38%` Web):**
  - Framed `FinleyPortrait` (`uiDialoguePortraitFinley.png`) encircled by `DanosImageOrnament` **countdown ring** + `TimeClockGlyph` `MM:SS` readout.
  - Live status pill (`在场 · 可交互` / `休眠轮换中` / `未连接`), active spot name, region, distance & compass bearing arrow from Hero (`↗ 342 m · 东北`).
  - **Primary Actions:** *传送至芬利 (Warp)* (Burnished Brass CTA), *立即补货 (Restock)*, *切换轮换点 (Relocate)* dropdown for all 7 spots.
  - **Stock & Barter Cards:** Scrollable list of current Finley stock & barter offers with `72×72` packed item icons, rarity tile wash (`SlotBgUnique/Plagued/Magical`), price badge (`CurrencyGold/Silver/Bronze`), stock count, and quick *Buy / Spawn*.
- **Right Column — Interactive Isola Sacra World Map (`64%` Desktop / `62%` Web):**
  - `MapAtmosphereBackdrop` behind `MapIsolaSacra` (`1024×1024`) with pan/zoom (mouse wheel / pinch / `+ − ⟲` buttons) and layer toggle chips (`低语`, `芬利`, `瘟疫区`, `宝箱/首领`).
  - Rendered layers using exact formula from §2.1:
    - **Hero Marker:** Crisp ivory directional arrow pulsing subtly.
    - **7 Finley Pins:** Inactive spots use `FinleyMapPin` (dimmed `#8A8072`); active spot uses `FinleyPortraitPin` with pulsing `#CFA65B` beacon!
    - **20+ Clickable Whispers:** Unlocked (`WhisperUnlockedIcon`, sage-cyan) / Locked (`WhisperLockedIcon`, ash) — clicking opens mini popover with *Warp* / *Unlock*.
    - **Plague Zones:** Soft translucent amethyst bloom (`#9B59B6 @ 22%`) + `PlagueZoneIcon` / `PlagueHeartIcon` showing outbreak level & boss target.
  - **Underground / Interiors Inset Strip** docked smoothly beneath the map canvas: clickable chips for `黑沟渠 · 中央密室`, `黑沟渠 · 芬利`, `浅滩地窖 · 芬利`, `塞利姆试炼`, `日夜神殿`, `伊欧纳洞窟` — cleanly avoiding off-surface clamping errors.
- **Bottom — World Control Strip** (compact single horizontal bar across full width):
  - **Danos Finish** (`DanosPortrait` thumbnail + `VendorBuilder`): *一键完成当前工程*
  - **Vendor Restock** (`VendorSmithy`, `VendorEnchanter`, `VendorAlchemist`, `VendorCook`, `VendorTailor`, `VendorWoodcrafter`): *全部商人补货*
  - **Whispers**: *解锁全部低语*
  - **Pestilence**: *刷新 / 清除瘟疫爆发* (`PlagueZoneIcon`)
  - **Time-of-Day Selector**: 4-way diamond toggle using `TimeDiamondBack` + `TimeDawn` / `TimeDay` / `TimeDusk` / `TimeNight`

### Tab 3 — Inventory & Forge (`物品与锻造`)
- **Category Rail:** Official `CatAll..CatTrinkets` + `*Selected` icons wrapped in `TabSelectionRing` halo, plus search well with `IconSearch`.
- **Visual Item Grid:** Rarity-backed painterly tiles (`SlotBgNormal/Masterwork/Magical/Plagued/Unique`), `72×72` icons, `SlotEquippedBadge`, `SlotExaltedIndicator`, shadowed stack count over `SlotCountBackdrop`.
- **Right Inspector — Build Presets & 1-Click God-Roll Forge:**
  - **Build Presets Strip:** Save/load named gear+stat loadouts (`MapPinStar` icon, 1-click apply/export).
  - **1-Click God-Roll Forge:** Select target rarity (`Normal/Magic/Plagued/Unique`), item level, socketed gems (`GemSocketEmpty`), **Exalt stars** (`MapPinStar` filled/hollow), and **Affix Tier badges** (`T1–T4` gold/plum/sapphire pills). Burnished Brass *一键锻造极品* CTA + granular manual affix editor underneath.

### Tab 4 — Shortcuts & Radar (`捷径与雷达`)
- **Left — 2D Graphical Proximity Radar Compass:** Framed by `DanosImageOrnament` antique-gold runic ring + subtle rotating sweep wedge, concentric distance rings (`25m / 50m / 100m`), cardinal ticks (`N E S W`), Hero arrow at center, color-coded pins (`IconShortcutDoor` gates/lifts, `IconWhisperSwirl` whispers, `MapPinChest` shard chests, `MapPinBoss` bosses, `FinleyMapPin` merchant). Clicking a pin highlights its row and shows bearing/elevation delta (`▲ +12m`).
- **Right — Filterable Nearby List:** Type filter pills (`全部 / 捷径门 / 低语 / 宝箱 / 商人 / 首领`), distance sort, live elevation delta badge, and 1-click *传送 / 标记* action.

### Tab 5 — Updates & Companion (`升级与伴侣`)
- **LAN / Web Studio / Android Hub:** Large scannable QR code card (`IconLanOnline/Offline`), copyable URLs (`/pc/`, `/mobile/`), port & PIN indicator, Start/Stop server button (`kBtnDangerBg` when running), and **Firewall UAC** one-click helper card.
- **Diagnostics & Live Status:** Game build/version detection, `NPAK` loaded count (`1,785` entries), memory attach health, demo mode badge (only shown when `--demo` is passed).
- **Updates & Official Channels:** Sleek hairline update progress bar (`kUpdateBarOk/Avail/Checking/Err`), `GitHub Releases` & `夸克永久分享` buttons, **F9 汉化补丁热重载 (Zh-Patch Reload)** status card, and permanent MoonKnight (`Venompool888 / venompool`) freeware & anti-resale attribution footer.

---

## 5. `Ctrl+K` Command Palette Spec

Accessible from **every tab** via `Ctrl+K` (or clicking the top-bar search pill). Dismisses on `Esc` or outside click.

| Feature | Specification |
| --- | --- |
| **Dimensions** | Desktop: `580px` wide × max `420px` tall (centered, `y = 14%` from top). Web PC: `620px`. Mobile: full-width bottom/top sheet (`92vw`). |
| **Surface** | `kBgPopover` (`#221E1A`), `radius: 12px`, `1px #4A4034` halo, `WhisperToastOrnament` hairline under input, dimmed backdrop `#0C0B0A @ 58%`. |
| **Input** | Autofocused, `IconSearch` left glyph, placeholder `输入功能、低语、物品、职业或芬利指令…`, clear `×` button. |
| **Fuzzy Matching** | Matches Chinese display name, English name, pinyin initials (e.g. `fl` → Finley, `ws` → Whispers, `wm` → Windmill), hotkey (`F1`–`F6`), and command verbs (`tp`, `warp`, `restock`, `forge`, `danos`). |
| **Result Groups (ordered)** | 1. **常用动作 (Actions)** — Toggle God Mode, Restock Vendors, Finish Danos, Unlock Whispers, Time → Dawn/Day/Dusk/Night, Reload Zh-Patch (`F9`)<br>2. **芬利与低语 (Finley & Whispers)** — Warp to active Finley, Warp to any of 20+ Whispers (shows region + distance)<br>3. **页面与职业 (Tabs & Classes)** — Jump to Tab 1–5, Apply any of 24 classes<br>4. **物品生成 (Quick Spawn)** — Top 6 matching items with `28×28` icon + rarity dot |
| **Keyboard Controls** | `↑ / ↓` move selection (`RowSelectedLines`), `Enter` execute & close (or stay open if `Shift+Enter` for batch spawn), `Tab` cycle group, `Esc` close. |
| **Footer Hints** | Quiet `#8A8072` bar: `↑↓ 选择   ↵ 执行   Shift+↵ 连续执行   Esc 关闭`. |

---

## 6. Concrete Layout Wireframes & Pixel Budgets

### 6.1 Desktop Win32 EXE — Default (`1280×860`) & Minimum (`1060×760`)

```text
+---------------------------------------------------------------------------------+ 0 px
| [Logo] v0.4.0  | [1核心][2芬利*][3物品][4雷达][5升级] | [Ctrl+K 搜索]  ●已连接 🌐 | 54 px (TopBar)
+---------------------------------------------------------------------------------+ 54 px
|  TAB 2: 芬利与世界 (Content Area = 1280x778 default / 1060x678 min, pad=16px)   |
|  +---------------------------+  +--------------------------------------------+  |
|  | FINLEY COMMAND CENTER     |  | ISOLA SACRA INTERACTIVE WORLD MAP          |  |
|  | 430px (min: 356px)        |  | 806px (min: 660px)                         |  |
|  |                           |  |                                            |  |
|  |   ( DanosRing Countdown ) |  |  [低语][芬利][瘟疫][宝箱]       [+][-][⟲]  |  |
|  |   (   FinleyPortrait    ) |  |                                            |  |
|  |        14:32 补货          |  |       Marin Village ●                      |  |
|  |                           |  |           Finley* (pulsing)  Cerim ●       |  |
|  | 状态: 在场 · 马林森林       |  |       Sacrament ●   Ashen Road ●           |  |
|  | 方位: ↗ 312m 东北          |  |  Saltborn ●     Windmill ●                 |  |
|  | [传送至芬利] [补货] [切点▾] |  |                     [Hero ▲]              |  |
|  |                           |  |                                            |  |
|  | 当前库存 & 易物 (scroll)    |  |  [地下/室内: 黑沟渠][芬利·沟渠][地窖][试炼] |  |
|  | [icon] 物品名      价格 买 |  |  (38px inset chip strip)                   |  |
|  | [icon] 物品名      价格 买 |  |                                            |  |
|  +---------------------------+  +--------------------------------------------+  |
|  gap: 12px                                                                      |
|  +---------------------------------------------------------------------------+  |
|  | WORLD CONTROL STRIP (h=68px def / 64px min)                               |  |
|  | [Danos] 完成工程 | [AllVendors] 全部补货 | [Whisper] 全开 | [☀ 黎明/正午/黄昏/夜]|
|  +---------------------------------------------------------------------------+  |
+---------------------------------------------------------------------------------+ 832 px
|  MoonKnight (Venompool888) · 永久免费严禁倒卖 · F9 重载汉化 · 最后刷新 12:04:08   | 28 px (Whisper Footer)
+---------------------------------------------------------------------------------+ 860 px
```

**Win32 Pixel Budget Table (`pad = 16px`, `gap = 12px`):**
- **Default `1280×860`:** TopBar `54` + Body `778` (Main Split `674` + Gap `12` + World Strip `68` + Top/Bot Pad `24`) + Footer `28` = `860px`. Split width: `430 + 12 + 806 = 1248px` (`+ 32 pad = 1280px`).
- **Minimum `1060×760`:** TopBar `52` + Body `682` (Main Split `582` + Gap `12` + World Strip `64` + Top/Bot Pad `24`) + Footer `26` = `760px`. Split width: `356 + 12 + 660 = 1028px` (`+ 32 pad = 1060px`).
- **High-DPI Safe:** All coordinates scale cleanly via `theme::Scale(px, dpi)` (`125%` = `1600×1075`, `150%` = `1920×1290`). Double-buffered paint (`CreateCompatibleDC` / WIC bitmap cache) eliminates flicker on resize or pulse ticks.

### 6.2 PC Web Studio (`/pc/` — `1440×900` Reference Viewport)

```text
+------------------------------------------------------------------------------------+ 0 px
| [Logo] v0.4.0 | 1核心  2芬利*  3物品  4雷达  5升级 | [Ctrl+K 快速指令]  ●已连接  ⚙ | 56 px
+------------------------------------------------------------------------------------+
|  max-width: 1400px centered, pad: 20px, gap: 16px                                  |
|  +-----------------------------+  +---------------------------------------------+  |
|  | Finley Command Center       |  | Isola Sacra Map (Canvas + SVG/HTML pins)    |  |
|  | 460px wide × 704px tall     |  | 904px wide × 704px tall                     |  |
|  | - Portrait 148px + Ring     |  | - Layer toggles + live hover X/Z readout    |  |
|  | - Spot / Bearing / Distance |  | - Smooth CSS/wheel zoom (1×–3.5×)           |  |
|  | - 3 CTA buttons             |  | - Clicking Whisper/Finley opens card pop    |  |
|  | - 2-col Stock/Barter grid   |  | - Underground inset strip (40px)            |  |
|  +-----------------------------+  +---------------------------------------------+  |
|  +------------------------------------------------------------------------------+  |
|  | World Control Strip (1380px × 72px) — Danos · Restock · Whispers · Plague · ToD|
|  +------------------------------------------------------------------------------+  |
+------------------------------------------------------------------------------------+ 872 px
| Quiet Attribution Bar — MoonKnight (Venompool888) · Freeware · Official Links      | 28 px
+------------------------------------------------------------------------------------+ 900 px
```

- **Tab 1 (`1440×900`):** Full-width Vitals + Combat Telemetry ribbon (`112px`) → 3-column categorized Toggle Grid (`290px`) → 2-column Level/Currency + 24-Class Crest Grid (`340px`).
- **Tab 3 (`1440×900`):** Category rail (`76px`) + Visual Item Grid (`820px`, 9 cols of `78px` tiles) + Inspector/Presets/God-Roll Forge (`468px`).
- **Tab 4 (`1440×900`):** Square Radar Compass (`540×540px` centered with `DanosImageOrnament`) + Filterable List (`824px`).

### 6.3 Mobile / Android Web Companion (`/mobile/` — `390×844` Reference Viewport)

```text
+-----------------------------------+ 0 px
| [Crest] v0.4.0   [●]  [🔍 Ctrl+K] | 48 px (Sticky Safe-Area Header)
+-----------------------------------+
|  Scrollable Body (pad: 12px)      |
|  +-------------------------------+|
|  | Finley Card (Compact Hero)    || ~168 px
|  | (76px Ring) 在场 · 马林森林    ||
|  | ↗ 312m      14:32 补货        ||
|  | [传送至芬利]   [补货]  [切点]  ||
|  +-------------------------------+|
|  +-------------------------------+|
|  | Isola Sacra Map (Pinch-Zoom)  || 330 px (square-ish, pan/zoom)
|  |  [低语][芬利][瘟疫]  [全图]    ||
|  |  (Tap pin → bottom sheet)     ||
|  |  [黑沟渠][地窖][试炼] ↦ scroll ||
|  +-------------------------------+|
|  +-------------------------------+|
|  | World Quick Actions (2×2)     || ~124 px (44px+ touch targets)
|  | [Danos 完成]  [全部补货]       ||
|  | [解锁低语]    [☀ 昼夜切换]     ||
|  +-------------------------------+|
|  +-------------------------------+|
|  | Stock & Barter Cards (scroll) ||
|  +-------------------------------+|
+-----------------------------------+ 776 px
|  核心   芬利*   物品   雷达   更多 | 68 px (Bottom Nav Bar + Home Indicator)
+-----------------------------------+ 844 px
```

- **Touch Target Rule:** Minimum `44×44px` hit areas on all CTAs, tabs, map zoom buttons, and `Ctrl+K` trigger.
- **Pinch-Zoom & Sheet UX:** Tapping a Whisper or Finley pin on mobile opens a compact slide-up drawer (`160px` tall) instead of a cramped hover tooltip.
- **Bottom Nav Synchronization:** Exact 5-tab order matching Desktop & PC Web (`核心 / 芬利 / 物品 / 雷达 / 更多`, where `更多` opens Tab 5 Updates/Companion/LAN Diagnostics).

---

*Authored by `art-asset-curator` for MoonKnight (`Venompool888 / venompool`) `v0.4.0` overhaul. Read-only research sourced from `nrfw-encyclopedia/open beta`; zero external files modified.*
