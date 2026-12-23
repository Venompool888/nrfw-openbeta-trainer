#!/usr/bin/env node
// ============================================================================
// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/f2975fac53da
// Free non-commercial sharing & derivative works are permitted ONLY if 100%
// free with full MoonKnight / Venompool888 attribution preserved. Commercial
// use, monetization, resale, paid bundling, or removing author attribution
// (manually or via automated/AI tools) is strictly prohibited.
// See LICENSE and NOTICE in the repository root.
// ============================================================================
// Packs official No Rest for the Wicked Open Beta UI kit sprites, 25 class crests
// (24 playable + Cerim), and deduplicated item icons for all catalog items into a
// single compact binary archive (src/nrfw_assets.pak) plus C++20 manifest files
// (src/asset_manifest.hpp & src/asset_manifest.cpp).

import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { resolveOpenBetaRoot, resolveSharp } from './resolve_paths.mjs';

const MOONKNIGHT_VENOMPOOL_AUTHOR = 'MoonKnight (Venompool888)';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const trainerRoot = path.resolve(__dirname, '..');
const openBetaRoot = resolveOpenBetaRoot(trainerRoot, path.join('diff', 'items.tsv'));
const repoRoot = path.resolve(openBetaRoot, '..');
const sharp = resolveSharp(trainerRoot);

const uiKitRoot = path.join(openBetaRoot, 'ui-kit', 'NRFW-Open-Beta-UI');
const itemsTsvPath = path.join(openBetaRoot, 'diff', 'items.tsv');
const classesTsvPath = path.join(openBetaRoot, 'diff', 'classes.tsv');
const itemCatalogCppPath = path.join(trainerRoot, 'src', 'item_catalog.cpp');
const classCatalogHppPath = path.join(trainerRoot, 'src', 'class_catalog.hpp');

const outPakPath = path.join(trainerRoot, 'src', 'nrfw_assets.pak');
const outHppPath = path.join(trainerRoot, 'src', 'asset_manifest.hpp');
const outCppPath = path.join(trainerRoot, 'src', 'asset_manifest.cpp');

const TRANSPARENT = { r: 0, g: 0, b: 0, alpha: 0 };

// Curated official NRFW Open Beta UI kit sprites.
// Enum order here matches asset indices 0..(UI_SPRITES.length - 1) in nrfw_assets.pak.
const UI_SPRITES = [
  // --- Inventory Category Tab Bar Icons (48x48 square, crisp alpha) ---
  { name: 'CatAll',                 rel: '07-icons-hud-input-glyphs/界面标记/uiMenuHubInventoryIcon.png',        w: 48, h: 48, mode: 'iconPad', pad: 4, rgba: true, desc: 'Inventory / All category icon' },
  { name: 'CatGear',                rel: '06-icons-skills-runes-status/技能与效果/uiInventoryTabGearIcon.png',   w: 48, h: 48, mode: 'iconPad', pad: 4, rgba: true, desc: 'Equipment/Gear tab icon (inactive)' },
  { name: 'CatGearSelected',        rel: '01-ui-frames-panels/按钮与槽位/uiInventoryTabGearIconSelected.png',    w: 48, h: 48, mode: 'iconPad', pad: 4, rgba: true, desc: 'Equipment/Gear tab icon (selected gold)' },
  { name: 'CatWeapon',              rel: '06-icons-skills-runes-status/技能与效果/uiInventoryTabMainhandIcon.png', w: 48, h: 48, mode: 'iconPad', pad: 4, rgba: true, desc: 'Weapons tab icon (inactive)' },
  { name: 'CatWeaponSelected',      rel: '01-ui-frames-panels/按钮与槽位/uiInventoryTabMainhandIconSelected.png', w: 48, h: 48, mode: 'iconPad', pad: 4, rgba: true, desc: 'Weapons tab icon (selected gold)' },
  { name: 'CatArmor',               rel: '06-icons-skills-runes-status/技能与效果/uiInventoryTabArmorIcon.png',  w: 48, h: 48, mode: 'iconPad', pad: 4, rgba: true, desc: 'Armor tab icon (inactive)' },
  { name: 'CatArmorSelected',       rel: '01-ui-frames-panels/按钮与槽位/uiInventoryTabArmorIconSelected.png',   w: 48, h: 48, mode: 'iconPad', pad: 4, rgba: true, desc: 'Armor tab icon (selected gold)' },
  { name: 'CatTools',               rel: '06-icons-skills-runes-status/技能与效果/uiInventoryTabToolsIcon.png',  w: 48, h: 48, mode: 'iconPad', pad: 4, rgba: true, desc: 'Tools tab icon (inactive)' },
  { name: 'CatToolsSelected',       rel: '01-ui-frames-panels/按钮与槽位/uiInventoryTabToolsIconSelected.png',   w: 48, h: 48, mode: 'iconPad', pad: 4, rgba: true, desc: 'Tools tab icon (selected gold)' },
  { name: 'CatFood',                rel: '06-icons-skills-runes-status/增益与状态/uiInventoryFoodIcon.png',      w: 48, h: 48, mode: 'iconPad', pad: 4, rgba: true, desc: 'Food/Consumables tab icon (inactive)' },
  { name: 'CatFoodSelected',        rel: '01-ui-frames-panels/按钮与槽位/uiInventoryTabFoodIconSelected.png',    w: 48, h: 48, mode: 'iconPad', pad: 4, rgba: true, desc: 'Food/Consumables tab icon (selected gold)' },
  { name: 'CatConsumables',         rel: '06-icons-skills-runes-status/技能与效果/uiInventoryTabConsumablesIcon.png', w: 48, h: 48, mode: 'iconPad', pad: 4, rgba: true, desc: 'Potions/Runes tab icon (inactive)' },
  { name: 'CatConsumablesSelected', rel: '01-ui-frames-panels/按钮与槽位/uiInventoryTabConsumablesIconSelected.png', w: 48, h: 48, mode: 'iconPad', pad: 4, rgba: true, desc: 'Potions/Runes tab icon (selected gold)' },
  { name: 'CatCrafting',            rel: '06-icons-skills-runes-status/技能与效果/uiInventoryTabCraftingIcon.png', w: 48, h: 48, mode: 'iconPad', pad: 4, rgba: true, desc: 'Resources/Materials anvil icon (inactive)' },
  { name: 'CatCraftingSelected',    rel: '01-ui-frames-panels/按钮与槽位/uiInventoryTabCraftingIconSelected.png', w: 48, h: 48, mode: 'iconPad', pad: 4, rgba: true, desc: 'Resources/Materials anvil icon (selected gold)' },
  { name: 'CatMisc',                rel: '06-icons-skills-runes-status/技能与效果/uiInventoryTabMiscIcon.png',   w: 48, h: 48, mode: 'iconPad', pad: 4, rgba: true, desc: 'Misc/Pouch tab icon (inactive)' },
  { name: 'CatMiscSelected',        rel: '01-ui-frames-panels/按钮与槽位/uiInventoryTabMiscIconSelected.png',    w: 48, h: 48, mode: 'iconPad', pad: 4, rgba: true, desc: 'Misc/Pouch tab icon (selected gold)' },
  { name: 'CatKeys',                rel: '07-icons-hud-input-glyphs/界面标记/uiInventoryTabKeyIcon.png',         w: 48, h: 48, mode: 'iconPad', pad: 4, rgba: true, desc: 'Keys/Quest tab icon (inactive)' },
  { name: 'CatKeysSelected',        rel: '01-ui-frames-panels/按钮与槽位/uiInventoryTabKeyIconSelected.png',     w: 48, h: 48, mode: 'iconPad', pad: 4, rgba: true, desc: 'Keys/Quest tab icon (selected gold)' },
  { name: 'CatTrinkets',            rel: '06-icons-skills-runes-status/技能与效果/uiInventoryTabTrinketsIcon.png', w: 48, h: 48, mode: 'iconPad', pad: 4, rgba: true, desc: 'Rings/Trinkets tab icon (inactive)' },
  { name: 'CatTrinketsSelected',    rel: '01-ui-frames-panels/按钮与槽位/uiInventoryTabTrinketsIconSelected.png', w: 48, h: 48, mode: 'iconPad', pad: 4, rgba: true, desc: 'Rings/Trinkets tab icon (selected gold)' },

  // --- Selection Ring & Inventory Tile Chrome ---
  { name: 'TabSelectionRing',       rel: '01-ui-frames-panels/按钮与槽位/uiCircleSelectedButton.png',            w: 72, h: 72, mode: 'iconPad', pad: 2, rgba: true, desc: 'Hand-painted golden circular halo for active category tab' },
  { name: 'SlotBgNormal',           rel: '01-ui-frames-panels/按钮与槽位/uiSlotBgLatest.png',                    w: 84, h: 84, mode: 'trimFill',        rgba: true, desc: 'Dark recessed chipped-edge inventory tile background' },
  { name: 'SlotBgMasterwork',       rel: '01-ui-frames-panels/按钮与槽位/uiMasterWorksSlotBg.png',               w: 84, h: 84, mode: 'trimFill',        rgba: true, desc: 'Warm dark-bronze masterwork tile background' },
  { name: 'SlotBgMagical',          rel: '01-ui-frames-panels/按钮与槽位/uiRarityMagicalSlotBg.png',             w: 84, h: 84, mode: 'trimFill',        rgba: true, desc: 'Sapphire painterly stardust tile background (Magic/Blue)' },
  { name: 'SlotBgPlagued',          rel: '01-ui-frames-panels/按钮与槽位/uiRarityPlaguedSlotBg.png',             w: 84, h: 84, mode: 'trimFill',        rgba: true, desc: 'Crimson-plum infected vein tile background (Plagued/Purple)' },
  { name: 'SlotBgUnique',           rel: '01-ui-frames-panels/按钮与槽位/uiRarityUniquedSlotBg.png',             w: 84, h: 84, mode: 'trimFill',        rgba: true, desc: 'Burnished amber dust tile background (Unique/Gold)' },
  { name: 'SlotSelectedFrame',      rel: '01-ui-frames-panels/按钮与槽位/uiInventoryHighlightSlot04.png',        w: 88, h: 88, mode: 'trimFill',        rgba: true, desc: 'Hand-painted warm-white frame for selected inventory tile' },
  { name: 'SlotSelectedGlow',       rel: '01-ui-frames-panels/按钮与槽位/uiMenuSlotSelect.png',                  w: 88, h: 88, mode: 'trimFill',        rgba: true, desc: 'Luminous chipped hover/selection border for item tile' },
  { name: 'SlotEquippedBadge',      rel: '07-icons-hud-input-glyphs/界面标记/uiMenuInventoryEquipedIcon.png',    w: 32, h: 32, mode: 'contain',         rgba: true, desc: 'Official equipped hand/crest corner badge' },
  { name: 'SlotCountBackdrop',      rel: '01-ui-frames-panels/界面底板/uiInventoryCountBackground02.png',        w: 48, h: 36, mode: 'contain',         rgba: true, desc: 'Dark ink corner brush behind bottom-right stack count' },
  { name: 'SlotExaltedIndicator',   rel: '01-ui-frames-panels/按钮与槽位/uiExaltedSlotIndicator.png',            w: 64, h: 64, mode: 'contain',         rgba: true, desc: 'Exalted item corner glow indicator' },
  { name: 'GemSocketEmpty',         rel: '01-ui-frames-panels/按钮与槽位/uiGemSlot01.png',                       w: 32, h: 32, mode: 'iconPad', pad: 2, rgba: true, desc: 'Circular runic gem socket icon' },

  // --- Atmospheric Painterly Textures, Dividers, Frames & Ornaments ---
  { name: 'PanelBackdropWide',      rel: '01-ui-frames-panels/边框与面板/uiPopupWindowBackground02.png',         w: 640, h: 295, mode: 'fitInside',     rgba: false, quality: 92, desc: 'Dark painterly wide panel texture with filigree arcs' },
  { name: 'PanelBackdropSquare',    rel: '01-ui-frames-panels/边框与面板/uiPopupBackground.png',                 w: 512, h: 539, mode: 'fitInside',     rgba: false, quality: 92, desc: 'Dark painterly square panel texture with Cerim border' },
  { name: 'HeaderBannerGold',       rel: '01-ui-frames-panels/通知与提示/uiHudNotificationBackTextureGoldRim.png', w: 512, h: 54, mode: 'fitInside',    rgba: true, desc: 'Warm bronze-sepia header banner with gold rim & diamond' },
  { name: 'DividerWicked',          rel: '01-ui-frames-panels/花纹与分隔线/uiWickedDivider.png',                 w: 560, h: 14, mode: 'fitInside',     rgba: true, desc: 'Distressed horizontal divider with center diamond chevron' },
  { name: 'DividerInventory',       rel: '01-ui-frames-panels/花纹与分隔线/uiInventoryPanelSeperator.png',       w: 480, h: 6,  mode: 'fitInside',     rgba: true, desc: 'Subtle horizontal inventory panel separator line' },
  { name: 'OrnamentTopCentre',      rel: '01-ui-frames-panels/花纹与分隔线/uiOrnamentTopCentre.png',             w: 222, h: 42, mode: 'fitInside',     rgba: true, desc: 'Hand-painted cream chevron-diamond top ornament' },
  { name: 'OrnamentGoldFiligree',   rel: '01-ui-frames-panels/花纹与分隔线/uiFoundersTag.png',                   w: 220, h: 110, mode: 'fitInside',    rgba: true, desc: 'Molten-gold curved filigree flourish' },
  { name: 'ButtonHighlightFrame',   rel: '01-ui-frames-panels/按钮与槽位/uiButtonHighlightTexture02.png',        w: 344, h: 45, mode: 'fitInside',     rgba: true, desc: 'Pointed-diamond gold button highlight border' },
  { name: 'ButtonDoubleDiamondFrame', rel: '01-ui-frames-panels/按钮与槽位/uiMenuButtonFrameTexture.png',      w: 260, h: 72, mode: 'fitInside',     rgba: true, desc: 'Double-diamond beveled title/button frame' },
  { name: 'LogoHorizontal',         rel: '10-official-media-kit/标志/nrftw-logo-horizontal.png',                 w: 360, h: 101, mode: 'fitInside',    rgba: true, desc: 'Official molten-gold No Rest for the Wicked horizontal logo' },

  // --- Painterly Vital Bars (HP / Stamina / Focus / Meter Frame) ---
  { name: 'BarHpBack',              rel: '07-icons-hud-input-glyphs/血条与进度/UiHudHpBarBackTextureDaniel.png', w: 320, h: 43, mode: 'fitInside',     rgba: true, desc: 'Painterly HP bar angled track background' },
  { name: 'BarHpFill',              rel: '07-icons-hud-input-glyphs/血条与进度/uiHudHpBarDaniel.png',            w: 320, h: 43, mode: 'fitInside',     rgba: true, desc: 'Painterly crimson HP bar fill' },
  { name: 'BarStaminaBack',         rel: '07-icons-hud-input-glyphs/血条与进度/uiStaminaBarCellBackground_0.png', w: 320, h: 12, mode: 'fitInside',    rgba: true, desc: 'Painterly Stamina bar track background' },
  { name: 'BarStaminaFill',         rel: '07-icons-hud-input-glyphs/血条与进度/uiStaminaBarCellFill02_0.png',    w: 320, h: 12, mode: 'fitInside',     rgba: true, desc: 'Painterly moss-emerald Stamina bar fill' },
  { name: 'BarFocusBack',           rel: '07-icons-hud-input-glyphs/血条与进度/focusBarCellBack02.png',          w: 320, h: 14, mode: 'fitInside',     rgba: true, desc: 'Painterly Focus bar track background' },
  { name: 'BarFocusFill',           rel: '07-icons-hud-input-glyphs/血条与进度/focusBarCellFill02.png',          w: 320, h: 14, mode: 'fitInside',     rgba: true, desc: 'Painterly burnished-amber Focus bar fill' },
  { name: 'BarMeterFrame',          rel: '07-icons-hud-input-glyphs/钓鱼界面/meterFrame.png',                    w: 320, h: 33, mode: 'fitInside',     rgba: true, desc: 'Hand-painted cream-gold chipped meter frame' },

  // --- Currency, Top-Level Navigation & Utility Glyphs ---
  { name: 'CurrencyGold',           rel: '07-icons-hud-input-glyphs/货币/uiHudMoneyGoldIcon.png',                w: 40, h: 40, mode: 'iconPad', pad: 2, rgba: true, desc: 'Official Cerim Gold Coin' },
  { name: 'CurrencySilver',         rel: '07-icons-hud-input-glyphs/货币/uiHudMoneySilverIcon.png',              w: 40, h: 40, mode: 'iconPad', pad: 2, rgba: true, desc: 'Official Silver Coin' },
  { name: 'CurrencyBronze',         rel: '07-icons-hud-input-glyphs/货币/uiHudMoneyBronzeIcon.png',              w: 40, h: 40, mode: 'iconPad', pad: 2, rgba: true, desc: 'Official Copper/Bronze Coin' },
  { name: 'CurrencyCrucible',       rel: '05-icons-items-equipment/道具与材料/gloamseed.png',                    w: 40, h: 40, mode: 'iconPad', pad: 2, rgba: true, desc: 'Official Gloamseed (Crucible currency)' },
  { name: 'NavTabStats',            rel: '07-icons-hud-input-glyphs/界面标记/uiMenuHubStatsIcon.png',            w: 40, h: 40, mode: 'iconPad', pad: 2, rgba: true, desc: 'Navigation icon: Stats / Tab 0' },
  { name: 'NavTabClasses',          rel: '07-icons-hud-input-glyphs/界面标记/uiMenuHubClassesIcon.png',          w: 40, h: 40, mode: 'iconPad', pad: 2, rgba: true, desc: 'Navigation icon: Classes section' },
  { name: 'NavTabInventory',        rel: '07-icons-hud-input-glyphs/界面标记/uiMenuHubInventoryIcon.png',        w: 40, h: 40, mode: 'iconPad', pad: 2, rgba: true, desc: 'Navigation icon: Inventory / Tab 1' },
  { name: 'NavTabSettings',         rel: '07-icons-hud-input-glyphs/界面标记/uiMenuHubSettingsIcon.png',         w: 40, h: 40, mode: 'iconPad', pad: 2, rgba: true, desc: 'Navigation icon: Settings & Updater / Tab 2' },
  { name: 'IconSearch',             rel: '07-icons-hud-input-glyphs/界面标记/uiSearchIcon.png',                  w: 32, h: 32, mode: 'iconPad', pad: 2, rgba: true, desc: 'Distressed painterly search magnifying glass' },
  { name: 'IconIchor',              rel: '07-icons-hud-input-glyphs/界面标记/ichorIcon.png',                     w: 40, h: 48, mode: 'contain',         rgba: true, desc: 'Plague Ichor crest emblem' },
  { name: 'IconPlagueSkull',        rel: '01-ui-frames-panels/通知与提示/uiPlagueToastSkull.png',                w: 48, h: 48, mode: 'iconPad', pad: 2, rgba: true, desc: 'Plague skull emblem' },

  // --- Calm Atmospheric Canvas Washes, Tab 3 Shortcuts, LAN & De-Boxing Ornaments (v0.3.8+) ---
  { name: 'CanvasWashUmber',        rel: '01-ui-frames-panels/边框与面板/uiDanosProjectsBackground.png',         w: 640, h: 332, mode: 'cropInset', insetPct: 0.035, rgba: false, quality: 90, desc: 'Full-bleed warm dark umber-parchment painterly canvas wash (edge-cropped seamless)' },
  { name: 'CanvasWashMist',         rel: '02-backgrounds-loading-realms/主菜单与国度/uiFoggyBg.png',             w: 640, h: 360, mode: 'fitInside',     rgba: false, quality: 90, desc: 'Full-bleed calm dark obsidian-charcoal atmospheric mist backdrop' },
  { name: 'NavTabShortcuts',        rel: '04-maps-minimap/地图标记/mapIcon.png',                                 w: 40, h: 40, mode: 'iconPad', pad: 2, rgba: true, desc: 'Navigation icon: Nearby Shortcuts / Map scroll (matches uiMenuHub style)' },
  { name: 'IconShortcutDoor',       rel: '04-maps-minimap/地图标记/DoorwayMapIcon.png',                          w: 40, h: 40, mode: 'iconPad', pad: 2, rgba: true, desc: 'Hand-painted arched stone shortcut doorway icon' },
  { name: 'IconWhisperSwirl',       rel: '04-maps-minimap/地图标记/CerimWhispersMapIcon.png',                    w: 40, h: 40, mode: 'iconPad', pad: 2, rgba: true, desc: 'Official Cerim Whisper circular swirl emblem' },
  { name: 'IconLanOnline',          rel: '07-icons-hud-input-glyphs/界面标记/uiOnlineIcon.png',                  w: 40, h: 40, mode: 'iconPad', pad: 2, rgba: true, desc: 'Hand-painted golden globe with Cerim compass filigree (LAN active)' },
  { name: 'IconLanOffline',         rel: '07-icons-hud-input-glyphs/界面标记/uiOfflineIcon.png',                 w: 40, h: 40, mode: 'iconPad', pad: 2, rgba: true, desc: 'Muted silver-ash slashed globe with filigree (LAN stopped)' },
  { name: 'IconRealmGlobe',         rel: '07-icons-hud-input-glyphs/界面标记/uiMenuHubRealmIcon.png',            w: 40, h: 40, mode: 'iconPad', pad: 2, rgba: true, desc: 'Distressed cream-silver globe icon for quiet top-bar LAN control' },
  { name: 'TabActiveWash',          rel: '01-ui-frames-panels/按钮与槽位/buttonSelectedBackground.png',          w: 150, h: 52, mode: 'fitInside',    rgba: true, desc: 'Borderless soft warm champagne-gold painterly highlight wash (faded edges)' },
  { name: 'RowSelectedLines',       rel: '01-ui-frames-panels/按钮与槽位/uiQuestSelected.png',                   w: 360, h: 66, mode: 'fitInside',    rgba: true, desc: 'Border-light fading top & bottom antique-cream whisper lines (no vertical walls)' },
  { name: 'HeaderBannerEmber',      rel: '01-ui-frames-panels/通知与提示/uiHudNotificationBackTextureGold2.png', w: 512, h: 54, mode: 'fitInside',    rgba: true, desc: 'Warm translucent ember-gold painterly banner with glowing chevron tip' },
  { name: 'DividerFiligreeGold',    rel: '01-ui-frames-panels/花纹与分隔线/ichorOrnament02.png',                 w: 480, h: 22, mode: 'trimFitInside', rgba: true, desc: 'Warm antique-gold distressed hairline with intertwined Cerim knot flourish' },
  { name: 'DividerTitleDiamond',    rel: '01-ui-frames-panels/花纹与分隔线/uiBoonScreenTitleOrnament.png',       w: 420, h: 48, mode: 'trimFitInside', rgba: true, desc: 'Left-anchored delicate Cerim diamond crest extending into a fading hairline' },
  { name: 'OrnamentTabFleur',       rel: '01-ui-frames-panels/花纹与分隔线/uiTabOrnamentLeft.png',               w: 56,  h: 26, mode: 'trimFitInside', rgba: true, desc: 'Minimalist champagne-gold Cerim chevron-fleur accent' },
  { name: 'ToggleDiamondOff',       rel: '07-icons-hud-input-glyphs/界面标记/UIChallengesDailyDiamondEmpty.png', w: 36, h: 36, mode: 'iconPad', pad: 2, rgba: true, desc: 'Dark recessed obsidian diamond with delicate filigree (toggle OFF)' },
  { name: 'ToggleDiamondOn',        rel: '07-icons-hud-input-glyphs/界面标记/UIChallengesDailyDiamondFilled.png', w: 36, h: 36, mode: 'iconPad', pad: 2, rgba: true, desc: 'Burnished antique-gold painterly filled diamond (toggle ON)' },
  { name: 'PipDiamondOff',          rel: '07-icons-hud-input-glyphs/界面标记/uiMenuPagePip.png',                 w: 24, h: 24, mode: 'iconPad', pad: 2, rgba: true, desc: 'Hollow distressed antique-cream diamond pip (inactive indicator)' },
  { name: 'PipDiamondOn',           rel: '01-ui-frames-panels/按钮与槽位/uiMenuPagePipSelected.png',             w: 24, h: 24, mode: 'iconPad', pad: 2, rgba: true, desc: 'Luminous softly glowing warm-cream/gold diamond pip (active tab/status)' },
  { name: 'IconArrowChevron',       rel: '01-ui-frames-panels/按钮与槽位/uiSettingsSelectedIcon.png',            w: 32, h: 32, mode: 'iconPad', pad: 2, rgba: true, desc: 'Warm-parchment Cerim right-pointing double-chevron indicator' },
  { name: 'IconVitalHealth',        rel: '07-icons-hud-input-glyphs/界面标记/uiHudStatusHealthIcon.png',         w: 32, h: 32, mode: 'iconPad', pad: 2, rgba: true, desc: 'Painterly dusty-rose diamond heart icon for HP bar' },
  { name: 'IconVitalStamina',       rel: '07-icons-hud-input-glyphs/界面标记/uiHudStatusStaminaIcon.png',        w: 32, h: 32, mode: 'iconPad', pad: 2, rgba: true, desc: 'Painterly moss-green stamina boot icon for Stamina bar' },
  { name: 'IconVitalFocus',         rel: '07-icons-hud-input-glyphs/界面标记/uiHudStatusFocusIcon.png',          w: 32, h: 32, mode: 'iconPad', pad: 2, rgba: true, desc: 'Painterly burnished-amber focus diamond icon for Focus bar' },

  // --- Wave 2 / v0.4.0+ Curated Portraits, Vendor Pins, World Map & Glyphs (indices 83..123) ---
  // Appended strictly AFTER IconVitalFocus (82) so indices 0..82 NEVER shift.
  { name: 'FinleyPortrait',         rel: '03-compendium-illustrations-portraits/对话肖像/uiDialoguePortraitFinley.png',     w: 256, h: 256, mode: 'contain',        rgba: true, desc: 'Finley Command Center hero portrait (cobalt caged-bird crown, full alpha)' },
  { name: 'FinleyMapPin',           rel: '04-maps-minimap/地图标记/vendorFinleyMapIcon.png',                                w: 48,  h: 48,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Inactive Finley map pin (lavender sack + phoenix coin)' },
  { name: 'FinleyPortraitPin',      rel: '04-maps-minimap/地图标记/vendorFinleyPortreitMapIcon.png',                        w: 64,  h: 64,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Active Finley pulsing map pin (diamond-cropped painted portrait)' },
  { name: 'DanosPortrait',          rel: '03-compendium-illustrations-portraits/对话肖像/uiDialoguePortraitMakerDanos.png', w: 192, h: 192, mode: 'contain',        rgba: true, desc: 'Master Builder Danos portrait (crimson beret, compass brooch)' },
  { name: 'NavTabFinley',           rel: '04-maps-minimap/地图标记/TraderMapIcon.png',                                      w: 40,  h: 40,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Top-nav icon for Finley & World tab' },
  { name: 'VendorSmithy',           rel: '04-maps-minimap/地图标记/vendorSmithyMapIcon.png',                                w: 40,  h: 40,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Fillmore (Blacksmith) restock / map icon' },
  { name: 'VendorEnchanter',        rel: '04-maps-minimap/地图标记/vendorEnchanterMapIcon.png',                             w: 40,  h: 40,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Eleanor (Enchanter) restock / map icon' },
  { name: 'VendorAlchemist',        rel: '04-maps-minimap/地图标记/vendorAlchemistMapIcon.png',                             w: 40,  h: 40,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Alchemist / potion vendor icon' },
  { name: 'VendorBuilder',          rel: '04-maps-minimap/地图标记/vendorBuilderMapIcon.png',                               w: 40,  h: 40,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Danos (Sacrament Builder) action icon' },
  { name: 'VendorCook',             rel: '04-maps-minimap/地图标记/vendorCookMapIcon.png',                                  w: 40,  h: 40,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Gordon (Chef) restock icon' },
  { name: 'VendorTailor',           rel: '04-maps-minimap/地图标记/vendorTailorMapIcon.png',                                w: 40,  h: 40,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Mira & Meri (Tailor) restock icon' },
  { name: 'VendorWoodcrafter',      rel: '04-maps-minimap/地图标记/vendorWoodcrafterMapIcon.png',                           w: 40,  h: 40,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Whittacker (Woodcrafter) restock icon' },
  { name: 'VendorFarmer',           rel: '04-maps-minimap/地图标记/vendorFarmerMapIcon.png',                                w: 40,  h: 40,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Farmer / seed vendor icon' },
  { name: 'VendorInnkeeper',        rel: '04-maps-minimap/地图标记/vendorInnkeeperMapIcon.png',                             w: 40,  h: 40,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Caroline (Innkeeper) icon' },
  { name: 'VendorCaptain',          rel: '04-maps-minimap/地图标记/vendorCaptainOfGuardsMapIcon.png',                       w: 40,  h: 40,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Captain Randolph (bounties) icon' },
  { name: 'VendorWatcher',          rel: '04-maps-minimap/地图标记/vendorWatcherMapIcon.png',                               w: 40,  h: 40,  mode: 'iconPad', pad: 2, rgba: true, desc: 'The Watcher (Seneschal / Crucible) icon' },
  { name: 'VendorIrmgard',          rel: '04-maps-minimap/地图标记/vendorIrmgardMapIcon.png',                               w: 40,  h: 40,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Irmgard vendor icon' },
  { name: 'VendorIlaria',           rel: '04-maps-minimap/地图标记/vendorIlariaMapIcon.png',                                w: 40,  h: 40,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Ilaria (rune/scribe) vendor icon' },
  { name: 'WhisperUnlockedIcon',    rel: '07-icons-hud-input-glyphs/界面标记/uiWhisperValueIcon.png',                       w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Unlocked Whisper swirl pin (tint cyan-ivory)' },
  { name: 'WhisperLockedIcon',      rel: '07-icons-hud-input-glyphs/界面标记/uiWhisperAffixLock.png',                       w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Locked Whisper padlock glyph' },
  { name: 'PlagueZoneIcon',         rel: '07-icons-hud-input-glyphs/界面标记/PlagueIcon.png',                               w: 40,  h: 40,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Pestilence / Plague outbreak pin glyph' },
  { name: 'PlagueHeartIcon',        rel: '04-maps-minimap/地图标记/creepHeartMapIcon.png',                                  w: 40,  h: 40,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Plague boss / heart hotspot icon' },
  { name: 'PlagueEnchantGlyph',     rel: '07-icons-hud-input-glyphs/界面标记/uiEnchantPlague.png',                          w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Amethyst crystal badge (Plagued / Exalt forge tag)' },
  { name: 'MapPinBonfire',          rel: '04-maps-minimap/地图标记/BonfireMapIcon.png',                                     w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Campfire / cooking hearth POI marker' },
  { name: 'MapPinChest',            rel: '04-maps-minimap/地图标记/ChestMapIcon.png',                                       w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Chest / Whisper Shard chest radar marker' },
  { name: 'MapPinBoss',             rel: '04-maps-minimap/地图标记/bossMapIcon.png',                                        w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Boss arena marker' },
  { name: 'MapPinHouse',            rel: '04-maps-minimap/地图标记/PlayerHouseMapIcon.png',                                 w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Player housing marker' },
  { name: 'MapPinDeath',            rel: '04-maps-minimap/地图标记/playerDeathMapIcon.png',                                 w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Death / corpse marker' },
  { name: 'MapPinStar',             rel: '04-maps-minimap/地图标记/StarMapIcon.png',                                        w: 32,  h: 32,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Exalted / God-Roll preset star & favorite pin' },
  { name: 'MapPinSword',            rel: '04-maps-minimap/地图标记/SwordMapIcon.png',                                       w: 32,  h: 32,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Combat telemetry / offense stat glyph' },
  { name: 'MapPinShield',           rel: '04-maps-minimap/地图标记/ShieldMapIcon.png',                                      w: 32,  h: 32,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Armor / survival category glyph' },
  { name: 'TimeDawn',               rel: '07-icons-hud-input-glyphs/界面标记/DaytimeDawnIcon.png',                          w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Time-of-Day: Dawn' },
  { name: 'TimeDay',                rel: '07-icons-hud-input-glyphs/界面标记/DaytimeDayIcon.png',                           w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Time-of-Day: Noon / Day' },
  { name: 'TimeDusk',               rel: '07-icons-hud-input-glyphs/界面标记/DaytimeDuskIcon.png',                          w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Time-of-Day: Dusk' },
  { name: 'TimeNight',              rel: '07-icons-hud-input-glyphs/界面标记/DaytimeNightIcon.png',                         w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Time-of-Day: Night' },
  { name: 'TimeDiamondBack',        rel: '09-misc-2d-art/零散素材/DaytimeBack.png',                                         w: 44,  h: 44,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Diamond horizon backdrop behind active time glyph' },
  { name: 'TimeClockGlyph',         rel: '06-icons-skills-runes-status/增益与状态/uiStatTimeIcon.png',                      w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Hourglass glyph for Finley restock countdown' },
  { name: 'DanosImageOrnament',     rel: '01-ui-frames-panels/花纹与分隔线/uiDanosProjectImageOrnament.png',                w: 192, h: 192, mode: 'contain',        rgba: true, desc: 'Antique-gold runic ring (Radar Compass + Finley countdown halo)' },
  { name: 'WhisperToastOrnament',   rel: '01-ui-frames-panels/花纹与分隔线/uiWhisperToastBackgroundOrnament.png',           w: 480, h: 69,  mode: 'fitInside',      rgba: true, desc: 'Horizontal filigree divider for Command Palette / Whisper card' },
  { name: 'MapAtmosphereBackdrop',  rel: '04-maps-minimap/地图界面/uiUnkownMapBackground.png',                              w: 512, h: 288, mode: 'fitInside',      rgba: false, quality: 88, desc: 'Dark atmospheric slate-fog backing behind Isola Sacra world map' },
  {
    name: 'MapIsolaSacra',
    rel: 'mosaic:isolaSacra_ortho_4x4',
    w: 2048,
    h: 2048,
    mode: 'mosaic',
    cols: 4,
    rows: 4,
    tileSize: 512,
    bg: { r: 0, g: 0, b: 0, alpha: 1 },
    rgba: false,
    quality: 86,
    desc: 'Stitched 4x4 official Isola Sacra top-down rendered world map (2048x2048 HD)',
    // The 15 unsuffixed tiles match isolaSacra_ortho.zip. Leave (4, 0) black:
    // adding a _New or regional variant there would reveal unreleased terrain.
    tiles: [
      [1, 3], [2, 3], [3, 3], [4, 3],
      [1, 2], [2, 2], [3, 2], [4, 2],
      [1, 1], [2, 1], [3, 1], [4, 1],
      [1, 0], [2, 0], [3, 0],
    ].map(([col, row]) => ({
      col, row,
      rel: `04-maps-minimap/圣地岛其他图层/isolaSacra_ortho_${col}_${row}.png`,
    })),
  },
  {
    name: 'MapPlayerArrow',
    rel: '07-icons-hud-input-glyphs/界面标记/uiArrow.png',
    w: 48,
    h: 48,
    mode: 'iconPad',
    pad: 4,
    rgba: true,
    tint: { r: 248, g: 216, b: 78 },
    desc: 'Official golden yellow player direction arrow (points UP = North / 0 rad)',
  },

  // --- Wave 3 / Gear Customizer: Tooltip & Rarity Frames, Rune Chrome, Gem/Fusion, Paperdoll, Stat/Element & EnchantGroup (indices 125..228) ---
  // Appended strictly AFTER MapPlayerArrow (124) so indices 0..124 NEVER shift.
  // A. Tooltip & Rarity Panel Frames, Headers & Atmosphere
  { name: 'TooltipBackground',        rel: '01-ui-frames-panels/边框与面板/uiTooltipBackground.png',              w: 272, h: 400, mode: 'fitInside',     rgba: false, quality: 88, desc: 'Dark obsidian tooltip backing texture' },
  { name: 'TooltipPanelWhite',        rel: '01-ui-frames-panels/边框与面板/uiStandarditemPanelBg 1.png',          w: 272, h: 642, mode: 'fitInside',     rgba: false, quality: 85, desc: 'White/Standard rarity item tooltip panel body' },
  { name: 'TooltipTopWhite',          rel: '01-ui-frames-panels/边框与面板/uiStamndarditemPanelBgTop 1.png',      w: 320, h: 246, mode: 'fitInside',     rgba: false, quality: 88, desc: 'White/Standard rarity item tooltip header cap' },
  { name: 'TooltipPanelMasterwork',   rel: '01-ui-frames-panels/边框与面板/uiMasterWorkslitemPanelBg.png',        w: 272, h: 645, mode: 'fitInside',     rgba: false, quality: 85, desc: 'Masterwork bronze rarity item tooltip panel body' },
  { name: 'TooltipTopMasterwork',     rel: '01-ui-frames-panels/边框与面板/uiMasterWorksitemPanelBgTop.png',      w: 320, h: 246, mode: 'fitInside',     rgba: false, quality: 88, desc: 'Masterwork bronze rarity item tooltip header cap' },
  { name: 'TooltipEffectMasterwork',  rel: '01-ui-frames-panels/边框与面板/uiMasterWorkslitemPanelBgEffect01.png',w: 272, h: 645, mode: 'fitInside',     rgba: false, quality: 85, desc: 'Masterwork gilded crackle overlay texture' },
  { name: 'TooltipPanelMagical',      rel: '01-ui-frames-panels/边框与面板/uiMagicalitemPanelBg06.png',           w: 272, h: 645, mode: 'fitInside',     rgba: false, quality: 85, desc: 'Magical/Blue sapphire item tooltip panel body' },
  { name: 'TooltipTopMagical',        rel: '01-ui-frames-panels/边框与面板/uiMagicalitemPanelBgTop04.png',        w: 320, h: 246, mode: 'fitInside',     rgba: false, quality: 88, desc: 'Magical/Blue sapphire item tooltip header cap' },
  { name: 'TooltipFogMagical',        rel: '01-ui-frames-panels/边框与面板/uiRarityMagicalfog02.png',             w: 272, h: 598, mode: 'fitInside',     rgba: false, quality: 85, desc: 'Magical/Blue painterly fog atmosphere overlay' },
  { name: 'TooltipPanelPlagued',      rel: '01-ui-frames-panels/边框与面板/uiPlagueditemPanelBg07.png',           w: 272, h: 641, mode: 'fitInside',     rgba: false, quality: 85, desc: 'Plagued/Purple crimson-plum item tooltip panel body' },
  { name: 'TooltipTopPlagued',        rel: '01-ui-frames-panels/边框与面板/uiPlaugeditemPanelBgTop03.png',        w: 320, h: 246, mode: 'fitInside',     rgba: false, quality: 88, desc: 'Plagued/Purple skull item tooltip header cap' },
  { name: 'TooltipVeinsPlagued',      rel: '01-ui-frames-panels/边框与面板/uiPlagueditemPanelVeins.png',          w: 360, h: 181, mode: 'fitInside',     rgba: false, quality: 88, desc: 'Plagued/Purple infected vein tendrils overlay' },
  { name: 'TooltipPanelUnique',       rel: '01-ui-frames-panels/边框与面板/uiUniqueitemPanelBg 1.png',            w: 272, h: 643, mode: 'fitInside',     rgba: false, quality: 85, desc: 'Unique/Gold burnished amber item tooltip panel body' },
  { name: 'TooltipTopUnique',         rel: '01-ui-frames-panels/边框与面板/uiUniqueitemPanelBgTop06.png',         w: 320, h: 246, mode: 'fitInside',     rgba: false, quality: 88, desc: 'Unique/Gold burnished amber item tooltip header cap' },
  { name: 'TooltipExceptionalFrame',  rel: '01-ui-frames-panels/边框与面板/uiInventoryItemExceptionalTop.png',    w: 280, h: 401, mode: 'fitInside',     rgba: false, quality: 88, desc: 'Exalted/Exceptional gold corner bracket frame' },
  { name: 'TooltipExceptionalUnique', rel: '01-ui-frames-panels/边框与面板/uiInventoryItemExceptionalUniqueTop.png', w: 280, h: 401, mode: 'fitInside',  rgba: false, quality: 88, desc: 'Exalted/Exceptional Unique gold bracket frame' },
  { name: 'TooltipAffixLockedBg',     rel: '01-ui-frames-panels/边框与面板/uiWhisperAffixLockedBackground.png',   w: 360, h: 31,  mode: 'fitInside',     rgba: false, quality: 88, desc: 'Dark recessed backdrop strip for locked affix row' },

  // B. Rune Panel Ornaments, Frames & Locked Glyph
  { name: 'RuneBgOrnament',           rel: '01-ui-frames-panels/花纹与分隔线/uiRunesBackgriundOrnament.png',      w: 92,  h: 100, mode: 'fitInside',     rgba: true,  desc: 'Circular geometric rune slot background reticle' },
  { name: 'RuneOrnamentTop',          rel: '01-ui-frames-panels/花纹与分隔线/uiRuneOrnamentsTop.png',             w: 320, h: 20,  mode: 'fitInside',     rgba: true,  desc: 'Subtle horizontal rune panel top line ornament (tint/boost when drawing)' },
  { name: 'RuneOrnamentDarken',       rel: '01-ui-frames-panels/花纹与分隔线/uiRuneOrnamentsDarken.png',          w: 160, h: 165, mode: 'fitInside',     rgba: false, quality: 88, desc: 'Dark slate-blue painterly vignette glow behind rune slots' },
  { name: 'RuneDivider',              rel: '01-ui-frames-panels/花纹与分隔线/uiRunesDivider.png',                 w: 16,  h: 320, mode: 'trimFitInside', rgba: true,  desc: 'Distressed vertical rune panel divider with center diamond' },
  { name: 'CerimRuneSelected',        rel: '01-ui-frames-panels/按钮与槽位/uiCerimRuneSelected.png',              w: 92,  h: 100, mode: 'fitInside',     rgba: true,  desc: 'Chipped-edge pentagonal selected Cerim rune frame' },
  { name: 'RuneSlotBgDark',           rel: '01-ui-frames-panels/界面底板/uiRunesBgDark.png',                      w: 96,  h: 96,  mode: 'fitInside',     rgba: true,  desc: 'Dark recessed diamond rune slot background' },
  { name: 'RuneSlotBgSelected',       rel: '01-ui-frames-panels/按钮与槽位/uiRunesBgSelected.png',                w: 96,  h: 96,  mode: 'fitInside',     rgba: true,  desc: 'Highlighted diamond rune slot frame' },
  { name: 'RuneSlotHighlight',        rel: '01-ui-frames-panels/按钮与槽位/uiRunehighlight.png',                  w: 96,  h: 96,  mode: 'fitInside',     rgba: true,  desc: 'Glowing molten-gold pentagonal rune highlight frame' },
  { name: 'WeaponRuneSlotBg',         rel: '01-ui-frames-panels/界面底板/uiWeaponRunesBackground.png',            w: 96,  h: 96,  mode: 'fitInside',     rgba: true,  desc: 'Dark pentagonal weapon rune socket background' },
  { name: 'WeaponRuneSlotSelected',   rel: '01-ui-frames-panels/按钮与槽位/uiWeaponRunesSelected.png',            w: 96,  h: 96,  mode: 'fitInside',     rgba: true,  desc: 'Selected cream-gold pentagonal weapon rune socket frame' },
  { name: 'UtilityRuneBtn',           rel: '01-ui-frames-panels/按钮与槽位/uiUtilityRuneButton.png',              w: 64,  h: 64,  mode: 'iconPad', pad: 4, rgba: true, desc: 'Utility rune gauntlet button icon (inactive)' },
  { name: 'UtilityRuneBtnSelected',   rel: '01-ui-frames-panels/按钮与槽位/uiUtilityRuneButtonSelected.png',      w: 64,  h: 64,  mode: 'iconPad', pad: 4, rgba: true, desc: 'Utility rune gauntlet button icon (selected gold)' },
  { name: 'LockGlyph',                rel: '07-icons-hud-input-glyphs/界面标记/uiLockIcon.png',                   w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Crisp distressed padlock glyph for locked rune/affix slots' },

  // C. Gem Sockets, Fusion Links, Ember Selector, Enchant Badges & Paperdoll Slots
  { name: 'GemSocket02',              rel: '01-ui-frames-panels/按钮与槽位/uiGemSlot02.png',                      w: 48,  h: 48,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Circular runic gem socket icon variant 2' },
  { name: 'GemSocket03',              rel: '01-ui-frames-panels/按钮与槽位/uiGemSlot03.png',                      w: 48,  h: 48,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Circular runic gem socket icon variant 3' },
  { name: 'GemSocket04',              rel: '01-ui-frames-panels/按钮与槽位/uiGemSlot04.png',                      w: 48,  h: 48,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Circular runic gem socket icon variant 4' },
  { name: 'GemSocketFilledGlow',      rel: '06-icons-skills-runes-status/属性与技能标记/uiFontIcons_8.png',       w: 48,  h: 48,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Luminous golden filled gem/ember orb glow' },
  { name: 'GemHighlightBar',          rel: '01-ui-frames-panels/按钮与槽位/uiGemHighlight.png',                   w: 280, h: 108, mode: 'fitInside',     rgba: false, quality: 88, desc: 'Shimmering painterly pill glow for active gem row' },
  { name: 'GemBgComplete',            rel: '01-ui-frames-panels/界面底板/uiGemBackgroundComplete.png',            w: 360, h: 122, mode: 'fitInside',     rgba: false, quality: 85, desc: 'Subtle runic arc backing behind completed gem/fusion strip' },
  { name: 'GemBgNotComplete',         rel: '01-ui-frames-panels/界面底板/uiGemBackgroundNotComplete.png',         w: 360, h: 122, mode: 'fitInside',     rgba: false, quality: 85, desc: 'Subtle runic arc backing behind incomplete gem/fusion strip' },
  { name: 'FusionLinkLineV',          rel: '01-ui-frames-panels/花纹与分隔线/uiConnectionLine.png',               w: 16,  h: 128, mode: 'trimFitInside', rgba: true,  desc: 'Vertical distressed gold fusion link connector line' },
  { name: 'FusionLinkLineH',          rel: '01-ui-frames-panels/边框与面板/uiConnectionLineHorizontal.png',       w: 160, h: 16,  mode: 'trimFitInside', rgba: true,  desc: 'Horizontal distressed gold fusion link connector line' },
  { name: 'FusionLinkNode',           rel: '07-icons-hud-input-glyphs/界面标记/uiConnectionLineFinish.png',       w: 32,  h: 32,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Gold diamond fusion link finial node' },
  { name: 'EmberSelector',            rel: '01-ui-frames-panels/按钮与槽位/uiEnchanmentsEmberSelector.png',       w: 360, h: 92,  mode: 'trimFitInside', rgba: true,  desc: 'Horizontal whisper selection lines for ember/enchant rows' },
  { name: 'WeightBarDivider',         rel: '01-ui-frames-panels/花纹与分隔线/uiWeightBarDividerLine.png',         w: 8,   h: 48,  mode: 'trimFitInside', rgba: true,  desc: 'Distressed vertical weight bar threshold tick divider' },
  { name: 'ArmorSlotIcon',            rel: '06-icons-skills-runes-status/增益与状态/uiArmorSlotIcon.png',         w: 48,  h: 32,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Paperdoll armor slot tab icon (inactive)' },
  { name: 'ArmorSlotIconSelected',    rel: '01-ui-frames-panels/按钮与槽位/uiArmorSlotIconSelected.png',          w: 48,  h: 32,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Paperdoll armor slot tab icon (selected gold)' },
  { name: 'WeaponsSlotIcon',          rel: '01-ui-frames-panels/按钮与槽位/uiWeaponsArmorSlotIcon.png',           w: 48,  h: 32,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Paperdoll weapons slot tab icon (inactive)' },
  { name: 'WeaponsSlotIconSelected',  rel: '01-ui-frames-panels/按钮与槽位/uiWeaponsSelectedSlotIcon.png',        w: 48,  h: 32,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Paperdoll weapons slot tab icon (selected gold)' },
  { name: 'OffHandSlotIcon',          rel: '01-ui-frames-panels/按钮与槽位/uiOffHandIconWeaponsSlotIcon.png',     w: 48,  h: 48,  mode: 'iconPad', pad: 4, rgba: true, desc: 'Subtle recessed offhand shield silhouette' },
  { name: 'EquipSlotFrame',           rel: '01-ui-frames-panels/按钮与槽位/uiPlayerEquipmentPCBackgroundSlot01.png', w: 84, h: 84, mode: 'trimFill',     rgba: true,  desc: 'Dark chipped-edge paperdoll equipment slot frame' },
  { name: 'EnchantBadgeBlue',         rel: '07-icons-hud-input-glyphs/界面标记/uiEnchantBlue.png',                w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Sapphire shield crest badge for Magical enchantments' },
  { name: 'EnchantBadgeGold',         rel: '07-icons-hud-input-glyphs/界面标记/uiEnchantGold.png',                w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Burnished gold crest badge for Unique/Exalted enchantments' },
  { name: 'EnchantBadgeCurse',        rel: '07-icons-hud-input-glyphs/界面标记/uiEnchantNegative.png',            w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Crimson blood-hand badge for Plagued curse affixes' },
  { name: 'ExaltedTierCrest',         rel: '07-icons-hud-input-glyphs/界面标记/uiExceptionalItemTier.png',        w: 64,  h: 80,  mode: 'trimFitInside', rgba: true, desc: 'Celestial circular filigree crest for Exalted tier items' },
  { name: 'SlotSilhouetteHelm',       rel: '06-icons-skills-runes-status/技能与效果/uiGemEnchantmentHelmet.png',  w: 44,  h: 44,  mode: 'iconPad', pad: 3, rgba: true, desc: 'Paperdoll silhouette: Helm' },
  { name: 'SlotSilhouetteBody',       rel: '06-icons-skills-runes-status/技能与效果/uiGemEnchantmentArmor.png',   w: 44,  h: 44,  mode: 'iconPad', pad: 3, rgba: true, desc: 'Paperdoll silhouette: Body/Chest' },
  { name: 'SlotSilhouetteGloves',     rel: '06-icons-skills-runes-status/技能与效果/uiGemEnchantmentGloves.png',  w: 44,  h: 44,  mode: 'iconPad', pad: 3, rgba: true, desc: 'Paperdoll silhouette: Gloves' },
  { name: 'SlotSilhouettePants',      rel: '06-icons-skills-runes-status/技能与效果/uiGemEnchantmentPants.png',   w: 44,  h: 44,  mode: 'iconPad', pad: 3, rgba: true, desc: 'Paperdoll silhouette: Pants/Greaves' },
  { name: 'SlotSilhouetteMainhand',   rel: '07-icons-hud-input-glyphs/界面标记/uiGemEnchantmentWeapon.png',       w: 44,  h: 44,  mode: 'iconPad', pad: 3, rgba: true, desc: 'Paperdoll silhouette: Mainhand weapon' },
  { name: 'SlotSilhouetteOffhand',    rel: '07-icons-hud-input-glyphs/界面标记/uiGemEnchantmentShield.png',       w: 44,  h: 44,  mode: 'iconPad', pad: 3, rgba: true, desc: 'Paperdoll silhouette: Offhand shield' },
  { name: 'SlotSilhouetteOrb',        rel: '07-icons-hud-input-glyphs/界面标记/uiGemEnchantmentOrb.png',          w: 44,  h: 44,  mode: 'iconPad', pad: 3, rgba: true, desc: 'Paperdoll silhouette: Offhand tome/orb' },
  { name: 'SlotSilhouetteRing',       rel: '07-icons-hud-input-glyphs/界面标记/uiDurabilityRing.png',             w: 44,  h: 44,  mode: 'iconPad', pad: 4, rgba: true, desc: 'Paperdoll silhouette: Ring (trimmed from durability atlas)' },

  // D. Stat, Attribute, Element, Damage-Type & Resistance Icons
  { name: 'StatDamage',               rel: '06-icons-skills-runes-status/增益与状态/uiStatDamageIcon.png',          w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Official damage stat sword icon' },
  { name: 'StatArmor',                rel: '06-icons-skills-runes-status/增益与状态/uiStatArmor.png',               w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Official armor defense cuirass icon' },
  { name: 'StatWeight',               rel: '06-icons-skills-runes-status/属性与技能标记/uiStatEquipedWeightIcon.png', w: 36, h: 36, mode: 'iconPad', pad: 2, rgba: true, desc: 'Official item weight bell icon' },
  { name: 'StatEquipLoad',            rel: '06-icons-skills-runes-status/属性与技能标记/uiStatEquipLoadIconNew.png',  w: 36, h: 36, mode: 'iconPad', pad: 2, rgba: true, desc: 'Official equip load stat icon' },
  { name: 'StatDurability',           rel: '06-icons-skills-runes-status/属性与技能标记/uiStatDurabilityIcon.png',    w: 36, h: 36, mode: 'iconPad', pad: 2, rgba: true, desc: 'Official durability anvil-hammer icon' },
  { name: 'StatPoiseDefense',         rel: '06-icons-skills-runes-status/属性与技能标记/uiStatMaxPoiseIcon.png',      w: 36, h: 36, mode: 'iconPad', pad: 2, rgba: true, desc: 'Official poise defense torso icon' },
  { name: 'StatPoiseDamage',          rel: '06-icons-skills-runes-status/增益与状态/uiPoiseDamageIcon.png',         w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Official poise/stagger damage shattered shield icon' },
  { name: 'StatFocus',                rel: '06-icons-skills-runes-status/属性与技能标记/uiStatFocusIconNew 1.png',    w: 36, h: 36, mode: 'iconPad', pad: 2, rgba: true, desc: 'Official focus amber diamond eye icon' },
  { name: 'StatFocusCost',            rel: '06-icons-skills-runes-status/属性与技能标记/uiStatFocusCost.png',         w: 36, h: 36, mode: 'iconPad', pad: 2, rgba: true, desc: 'Official focus cost slashed diamond icon' },
  { name: 'StatFocusGain',            rel: '06-icons-skills-runes-status/增益与状态/uiStatFocusGain.png',           w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Official focus gain diamond+ icon' },
  { name: 'StatStamina',              rel: '06-icons-skills-runes-status/属性与技能标记/uiStatStaminaIcon.png',       w: 36, h: 36, mode: 'iconPad', pad: 2, rgba: true, desc: 'Official stamina moss-green boot icon' },
  { name: 'StatStaminaCost',          rel: '06-icons-skills-runes-status/增益与状态/uiStatStaminaCost.png',         w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Official stamina cost slashed boot icon' },
  { name: 'StatStrength',             rel: '06-icons-skills-runes-status/增益与状态/uiStatStrengthIcon.png',        w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Official Strength (STR) bronze arm icon' },
  { name: 'StatDexterity',            rel: '06-icons-skills-runes-status/属性与技能标记/uiStatDexterityIcon.png',     w: 36, h: 36, mode: 'iconPad', pad: 2, rgba: true, desc: 'Official Dexterity (DEX) olive-gold bow icon' },
  { name: 'StatIntelligence',         rel: '06-icons-skills-runes-status/增益与状态/uiStatIntelligenceIcon.png',    w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Official Intelligence (INT) teal tome icon' },
  { name: 'StatFaith',                rel: '06-icons-skills-runes-status/增益与状态/uiStatFaithIcon.png',           w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Official Faith (FTH) lavender praying hands icon' },
  { name: 'StatEnchantmentPower',     rel: '06-icons-skills-runes-status/属性与技能标记/uiStatEnchantmentPower.png',  w: 36, h: 36, mode: 'iconPad', pad: 2, rgba: true, desc: 'Official enchantment power emblem' },
  { name: 'ElemPhysical',             rel: '06-icons-skills-runes-status/增益与状态/uiStatPhysicalDamage.png',      w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Element icon: Physical damage fist' },
  { name: 'ElemFire',                 rel: '06-icons-skills-runes-status/增益与状态/uiStatFireDamage.png',          w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Element icon: Fire flame' },
  { name: 'ElemCold',                 rel: '06-icons-skills-runes-status/增益与状态/uiStatIceDamage.png',           w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Element icon: Cold/Frost snowflake' },
  { name: 'ElemLightning',            rel: '06-icons-skills-runes-status/增益与状态/uiStatLightningDamage.png',     w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Element icon: Lightning bolt' },
  { name: 'ElemPlague',               rel: '06-icons-skills-runes-status/增益与状态/uiStatPlagueDamage.png',        w: 36,  h: 36,  mode: 'iconPad', pad: 2, rgba: true, desc: 'Element icon: Plague violet skull' },
  { name: 'ElemElemental',            rel: '06-icons-skills-runes-status/属性与技能标记/uiStatElementalDamage.png',   w: 36, h: 36, mode: 'iconPad', pad: 2, rgba: true, desc: 'Element icon: Combined elemental glyph' },
  { name: 'DmgTypeSlash',             rel: '06-icons-skills-runes-status/属性与技能标记/uiStatDamageTypesNoOutlineSlash.png',    w: 32, h: 32, mode: 'iconPad', pad: 2, rgba: true, desc: 'Damage type glyph: Slash (flat white for tinting)' },
  { name: 'DmgTypeCrush',             rel: '06-icons-skills-runes-status/属性与技能标记/uiStatDamageTypesNoOutlineCrush.png',    w: 32, h: 32, mode: 'iconPad', pad: 2, rgba: true, desc: 'Damage type glyph: Crush/Strike (flat white)' },
  { name: 'DmgTypePierce',            rel: '06-icons-skills-runes-status/增益与状态/uiStatDamageTypesNoOutlinePierce.png',       w: 32, h: 32, mode: 'iconPad', pad: 2, rgba: true, desc: 'Damage type glyph: Pierce/Thrust (flat white)' },
  { name: 'DmgTypeFire',              rel: '06-icons-skills-runes-status/属性与技能标记/uiStatDamageTypesNoOutlineFire.png',     w: 32, h: 32, mode: 'iconPad', pad: 2, rgba: true, desc: 'Damage type glyph: Fire (flat white)' },
  { name: 'DmgTypeCold',              rel: '06-icons-skills-runes-status/属性与技能标记/uiStatDamageTypesNoOutlineCold.png',     w: 32, h: 32, mode: 'iconPad', pad: 2, rgba: true, desc: 'Damage type glyph: Cold (flat white)' },
  { name: 'DmgTypeLightning',         rel: '06-icons-skills-runes-status/属性与技能标记/uiStatDamageTypesNoOutlineElectric.png', w: 32, h: 32, mode: 'iconPad', pad: 2, rgba: true, desc: 'Damage type glyph: Lightning (flat white)' },
  { name: 'DmgTypePlague',            rel: '06-icons-skills-runes-status/属性与技能标记/uiStatDamageTypesNoOutlinePlague.png',   w: 32, h: 32, mode: 'iconPad', pad: 2, rgba: true, desc: 'Damage type glyph: Plague (flat white)' },
  { name: 'ResistPhysical',           rel: '06-icons-skills-runes-status/属性与技能标记/uiStatPhysResistIcon.png',     w: 36, h: 36, mode: 'iconPad', pad: 2, rgba: true, desc: 'Resistance shield: Physical' },
  { name: 'ResistFire',               rel: '06-icons-skills-runes-status/属性与技能标记/uiStatFireResistIcon.png',     w: 36, h: 36, mode: 'iconPad', pad: 2, rgba: true, desc: 'Resistance shield: Fire' },
  { name: 'ResistCold',               rel: '06-icons-skills-runes-status/属性与技能标记/uiStatFrostResistIcon.png',    w: 36, h: 36, mode: 'iconPad', pad: 2, rgba: true, desc: 'Resistance shield: Cold/Frost' },
  { name: 'ResistLightning',          rel: '06-icons-skills-runes-status/属性与技能标记/uiStatLightingResistIcon.png', w: 36, h: 36, mode: 'iconPad', pad: 2, rgba: true, desc: 'Resistance shield: Lightning' },
  { name: 'ResistPlague',             rel: '06-icons-skills-runes-status/属性与技能标记/uiStatPlagueResistIcon.png',   w: 36, h: 36, mode: 'iconPad', pad: 2, rgba: true, desc: 'Resistance shield: Plague' },

  // E. Enchantment Group Glyphs (authentic mutual-exclusion indicators)
  { name: 'EnchantGroupA',            rel: '06-icons-skills-runes-status/属性与技能标记/uiEnchantmentGroupA.png',      w: 28, h: 28, mode: 'iconPad', pad: 2, rgba: true, desc: 'Enchantment exclusion group glyph: A (Offense/Sword)' },
  { name: 'EnchantGroupB',            rel: '06-icons-skills-runes-status/属性与技能标记/uiEnchantmentGroupB.png',      w: 28, h: 28, mode: 'iconPad', pad: 2, rgba: true, desc: 'Enchantment exclusion group glyph: B (Focus/Eye)' },
  { name: 'EnchantGroupC',            rel: '06-icons-skills-runes-status/属性与技能标记/uiEnchantmentGroupC.png',      w: 28, h: 28, mode: 'iconPad', pad: 2, rgba: true, desc: 'Enchantment exclusion group glyph: C (Stamina/Boot)' },
  { name: 'EnchantGroupE',            rel: '06-icons-skills-runes-status/属性与技能标记/uiEnchantmentGroupE.png',      w: 28, h: 28, mode: 'iconPad', pad: 2, rgba: true, desc: 'Enchantment exclusion group glyph: E (Elemental Knot)' },
  { name: 'EnchantGroupH',            rel: '06-icons-skills-runes-status/属性与技能标记/uiEnchantmentGroupH.png',      w: 28, h: 28, mode: 'iconPad', pad: 2, rgba: true, desc: 'Enchantment exclusion group glyph: H (Health/Heart)' },
  { name: 'EnchantGroupJ',            rel: '06-icons-skills-runes-status/属性与技能标记/uiEnchantmentGroupJ.png',      w: 28, h: 28, mode: 'iconPad', pad: 2, rgba: true, desc: 'Enchantment exclusion group glyph: J (Speed/Chevron)' },
  { name: 'EnchantGroupK',            rel: '06-icons-skills-runes-status/属性与技能标记/uiEnchantmentGroupK.png',      w: 28, h: 28, mode: 'iconPad', pad: 2, rgba: true, desc: 'Enchantment exclusion group glyph: K (Crit/Execute)' },
  { name: 'EnchantGroupL',            rel: '06-icons-skills-runes-status/属性与技能标记/uiEnchantmentGroupL.png',      w: 28, h: 28, mode: 'iconPad', pad: 2, rgba: true, desc: 'Enchantment exclusion group glyph: L (Defense/Shield)' },
  { name: 'EnchantGroupNone',         rel: '06-icons-skills-runes-status/属性与技能标记/uiEnchantmentGroupNone.png',   w: 28, h: 28, mode: 'iconPad', pad: 2, rgba: true, desc: 'Enchantment exclusion group glyph: None (Unrestricted)' },
  { name: 'MapBlackTrench', rel: '../../experimental/textures/maps/sewer_ortho-0.jpg', w: 2048, h: 2048, mode: 'contain', rgba: false, quality: 94, desc: 'Black Trench and Wine Cellar' },
];

// Fallback icon files for items whose icon column in items.tsv is blank (or added in Build 27503322) but a real texture exists.
const FALLBACK_ITEM_ICONS = new Map([
  ['3998023958571820679', path.join(openBetaRoot, 'public', 'game-assets', 'icons', 'plagueFrenzy_Icon_-5751878154652447922.png')],
  ['1600292959367603929', path.join(repoRoot, 'public', 'game-assets', 'icons', 'reinforcedBowgun_25181.png')],
  // Build 27503322 (36823) newly added pipes & tomes
  ['2383501956015816125', path.join(openBetaRoot, 'public', 'game-assets', 'icons', 'churchwardenPipe_ItemIcon_-6943104182503945546.png')],
  ['2585632949480177790', path.join(openBetaRoot, 'public', 'game-assets', 'icons', 'goldenEmber_ItemIcon_8207076181505456157.png')],
  ['3489150081731390921', path.join(openBetaRoot, 'public', 'game-assets', 'icons', 'stolenWisdom_ItemIcon_-7533098346003837376.png')],
  ['4088597028604908732', path.join(openBetaRoot, 'public', 'game-assets', 'icons', 'slopedViridPipe_ItemIcon_5150396742252016985.png')],
  ['3937520191132810478', path.join(openBetaRoot, 'public', 'game-assets', 'icons', 'infernalTome_ItemIcon_-2333801953967408064.png')],
  ['4155523027755074818', path.join(openBetaRoot, 'public', 'game-assets', 'icons', 'aethericTome_ItemIcon_3743394309627380414.png')],
]);

function parseTsv(filePath) {
  const raw = fs.readFileSync(filePath, 'utf8').replace(/^\uFEFF/, '');
  const lines = raw.split(/\r?\n/);
  if (lines.length === 0) return [];
  const header = lines[0].split('\t').map((h) => h.trim());
  const rows = [];
  for (let i = 1; i < lines.length; i++) {
    const line = lines[i];
    if (!line) continue;
    const cols = line.split('\t');
    const obj = {};
    for (let j = 0; j < header.length; j++) {
      obj[header[j]] = cols[j] ?? '';
    }
    rows.push(obj);
  }
  return rows;
}

function parseCatalogItemGuids(cppPath) {
  const src = fs.readFileSync(cppPath, 'utf8');
  const guids = [];
  const re = /\{(-?\d+)LL,\s*ItemCat::\w+,/g;
  let m;
  while ((m = re.exec(src)) !== null) {
    guids.push(m[1]);
  }
  return guids;
}

function parsePlayableClassIds(hppPath) {
  const src = fs.readFileSync(hppPath, 'utf8');
  const ids = [];
  const re = /\{\s*(\d+),\s*L"[^"]+",\s*L"[^"]+",\s*\d+,/g;
  let m;
  while ((m = re.exec(src)) !== null) {
    ids.push(Number(m[1]));
  }
  return ids;
}

async function encodeUiSprite(spec) {
  if (spec.mode === 'mosaic') {
    const tileSize = spec.tileSize;
    const cols = spec.cols;
    const rows = spec.rows;
    const composites = [];
    for (const tile of spec.tiles) {
      const tilePath = path.join(uiKitRoot, tile.rel);
      if (!fs.existsSync(tilePath)) {
        throw new Error(`Missing mosaic tile: ${tilePath}`);
      }
      const input = await sharp(tilePath)
        .ensureAlpha()
        .resize(tileSize, tileSize, { fit: 'fill', kernel: sharp.kernel.lanczos3 })
        .png()
        .toBuffer();
      const left = (tile.col - 1) * tileSize;
      const top = (rows - 1 - tile.row) * tileSize;
      composites.push({ input, left, top });
    }
    const pngOpts = spec.rgba
      ? { compressionLevel: 9, adaptiveFiltering: true }
      : { compressionLevel: 9, palette: true, quality: spec.quality ?? 90, effort: 8, dither: 0.4 };
    const { data, info } = await sharp({
      create: {
        width: cols * tileSize,
        height: rows * tileSize,
        channels: 4,
        background: spec.bg ?? { r: 0x13, g: 0x12, b: 0x11, alpha: 1 },
      },
    })
      .composite(composites)
      .png(pngOpts)
      .toBuffer({ resolveWithObject: true });
    return { data, width: info.width, height: info.height, srcPath: spec.rel };
  }
  const srcPath = path.join(uiKitRoot, spec.rel);
  if (!fs.existsSync(srcPath)) {
    throw new Error(`Missing UI kit sprite: ${srcPath}`);
  }
  let pipe = sharp(srcPath).ensureAlpha();
  if (spec.mode === 'iconPad') {
    const pad = spec.pad ?? 2;
    const innerW = Math.max(1, spec.w - pad * 2);
    const innerH = Math.max(1, spec.h - pad * 2);
    // Trim transparent margin first so icons fill the square uniformly.
    const trimmed = await pipe.trim({ threshold: 4 }).toBuffer();
    pipe = sharp(trimmed)
      .resize(innerW, innerH, { fit: 'contain', background: TRANSPARENT, kernel: sharp.kernel.lanczos3 })
      .extend({ top: pad, bottom: pad, left: pad, right: pad, background: TRANSPARENT });
  } else if (spec.mode === 'trimFill') {
    const trimmed = await pipe.trim({ threshold: 4 }).toBuffer();
    pipe = sharp(trimmed).resize(spec.w, spec.h, { fit: 'fill', kernel: sharp.kernel.lanczos3 });
  } else if (spec.mode === 'contain') {
    pipe = pipe.resize(spec.w, spec.h, { fit: 'contain', background: TRANSPARENT, kernel: sharp.kernel.lanczos3 });
  } else if (spec.mode === 'fitInside') {
    pipe = pipe.resize(spec.w, spec.h, { fit: 'inside', withoutEnlargement: true, kernel: sharp.kernel.lanczos3 });
  } else if (spec.mode === 'trimFitInside') {
    const trimmed = await pipe.trim({ threshold: 4 }).toBuffer();
    pipe = sharp(trimmed).resize(spec.w, spec.h, { fit: 'inside', withoutEnlargement: true, kernel: sharp.kernel.lanczos3 });
  } else if (spec.mode === 'cropInset') {
    const meta = await sharp(srcPath).metadata();
    const pct = spec.insetPct ?? 0.03;
    const dx = Math.round(meta.width * pct);
    const dy = Math.round(meta.height * pct);
    pipe = pipe
      .extract({ left: dx, top: dy, width: Math.max(1, meta.width - dx * 2), height: Math.max(1, meta.height - dy * 2) })
      .resize(spec.w, spec.h, { fit: 'inside', withoutEnlargement: true, kernel: sharp.kernel.lanczos3 });
  } else {
    throw new Error(`Unknown resize mode: ${spec.mode}`);
  }

  if (spec.tint) {
    const raw = await pipe.raw().toBuffer({ resolveWithObject: true });
    const px = raw.data;
    const tr = spec.tint.r;
    const tg = spec.tint.g;
    const tb = spec.tint.b;
    for (let i = 0; i < px.length; i += raw.info.channels) {
      const a = raw.info.channels >= 4 ? px[i + 3] : 255;
      if (a === 0) continue;
      const lum = (0.299 * px[i] + 0.587 * px[i + 1] + 0.114 * px[i + 2]) / 255.0;
      const boost = Math.min(1.0, lum * 1.35 + 0.22);
      px[i] = Math.round(tr * boost);
      px[i + 1] = Math.round(tg * boost);
      px[i + 2] = Math.round(tb * boost);
    }
    pipe = sharp(px, { raw: { width: raw.info.width, height: raw.info.height, channels: raw.info.channels } });
  }

  const pngOpts = spec.rgba
    ? { compressionLevel: 9, adaptiveFiltering: true }
    : { compressionLevel: 9, palette: true, quality: spec.quality ?? 92, effort: 8, dither: 0.4 };

  const { data, info } = await pipe.png(pngOpts).toBuffer({ resolveWithObject: true });
  return { data, width: info.width, height: info.height, srcPath };
}

// Bake the cloth and neutral badge once. Keep flags, badges and portraits
// separate so the desktop can lay them out at the current DPI.
async function encodeClassBoard() {
  const frames = '01-ui-frames-panels';
  const kit = (rel) => sharp(path.join(uiKitRoot, rel)).ensureAlpha();
  const columns = [
    ['BornGod',     [0x68, 0x30, 0x3b]],
    ['Hunters',     [0x38, 0x43, 0x1d]],
    ['Guards',      [0x36, 0x51, 0x31]],
    ['Scuttlers',   [0x33, 0x3d, 0x51]],
    ['SeveredHand', [0x4d, 0x3b, 0x47]],
    ['Unspoken',    [0x2a, 0x44, 0x51]],
  ];
  const layers = [];
  const sprites = {};
  for (const [i, [name, color]] of columns.entries()) {
    const cloth = await kit(`${frames}/界面底板/uiClassesFactionBannerBAckground.png`)
      .resize(160, 1120, { fit: 'fill' }).linear([0, 0, 0, 0.46], [...color, 0]).png().toBuffer();
    const wash = await kit(`${frames}/界面底板/uiClassesFactionBannerBAckgroundTop.png`)
      .resize(160, 1120, { fit: 'fill' }).linear([0, 0, 0, 0.34], [...color, 0]).png().toBuffer();
    layers.push({ input: cloth, left: i * 160, top: 0 }, { input: wash, left: i * 160, top: 0 });
    sprites[name] = await encodeUiSprite({
      rel: `03-compendium-illustrations-portraits/阵营旗帜/ui${name}Banner.png`,
      mode: 'trimFitInside', w: 144, h: 156, quality: 95,
    });
  }
  const board = await kit('02-backgrounds-loading-realms/界面背景/uiStatsBg2.png')
    .resize(960, 1120, { fit: 'cover' }).flatten({ background: '#0e1422' })
    .composite(layers).png({ palette: true, quality: 95 }).toBuffer();
  sprites.Board = { data: board, width: 960, height: 1120 };

  // Leave the centre dark. Boost the faint ornament before downscaling so
  // the narrow white strokes survive even at the smallest desktop size.
  const rim = await kit(`${frames}/花纹与分隔线/uiClassLevelFillOrnament01.png`)
    .linear([1, 1, 1, 6], [0, 0, 0, 0]).png().toBuffer();
  const medal = await kit(`${frames}/界面底板/uiClassLevelBackground01.png`)
    .linear([2, 2, 2, 1], [0, 0, 0, 0]).composite([{ input: rim }]).png().toBuffer();
  // The game's additive effect has very low source alpha. Restore its
  // visibility for ordinary source-over blending on the desktop.
  const ring = await kit(`${frames}/按钮与槽位/uiCircleSelected.png`)
    .resize(160, 160).linear([1, 1, 1, 9], [0, 0, 0, 0]).png().toBuffer();
  sprites.Selection = { data: ring, width: 160, height: 160 };
  return { sprites, medal };
}

async function encodeClassIcon(srcPath) {
  const trimmed = await sharp(srcPath).ensureAlpha().trim({ threshold: 4 }).toBuffer();
  const { data, info } = await sharp(trimmed)
    .resize(44, 44, { fit: 'contain', background: TRANSPARENT, kernel: sharp.kernel.lanczos3 })
    .extend({ top: 2, bottom: 2, left: 2, right: 2, background: TRANSPARENT })
    .png({ compressionLevel: 9, adaptiveFiltering: true })
    .toBuffer({ resolveWithObject: true });
  return { data, width: info.width, height: info.height };
}

async function encodeItemIcon(srcPath) {
  const { data, info } = await sharp(srcPath)
    .ensureAlpha()
    .resize(72, 72, { fit: 'contain', background: TRANSPARENT, kernel: sharp.kernel.lanczos3 })
    .png({ compressionLevel: 9, palette: true, quality: 92, effort: 8, dither: 0.4 })
    .toBuffer({ resolveWithObject: true });
  return { data, width: info.width, height: info.height };
}

async function runPool(items, concurrency, fn) {
  const results = new Array(items.length);
  let nextIdx = 0;
  async function worker() {
    while (true) {
      const i = nextIdx++;
      if (i >= items.length) break;
      results[i] = await fn(items[i], i);
    }
  }
  const workers = [];
  for (let w = 0; w < Math.min(concurrency, items.length); w++) {
    workers.push(worker());
  }
  await Promise.all(workers);
  return results;
}

function sha256File(filePath) {
  const buf = fs.readFileSync(filePath);
  return crypto.createHash('sha256').update(buf).digest('hex');
}

function compareSignedInt64Str(a, b) {
  const ba = BigInt(a);
  const bb = BigInt(b);
  return ba < bb ? -1 : ba > bb ? 1 : 0;
}

async function main() {
  const t0 = Date.now();
  console.log('[pack_assets] Loading Open Beta catalogs & TSVs...');

  const catalogGuids = parseCatalogItemGuids(itemCatalogCppPath);
  const playableClassIds = parsePlayableClassIds(classCatalogHppPath);
  const itemRows = parseTsv(itemsTsvPath);
  const classRows = parseTsv(classesTsvPath);

  console.log(`[pack_assets] Catalog items: ${catalogGuids.length}, playable classes: ${playableClassIds.length}`);

  const itemTsvByGuid = new Map();
  for (const row of itemRows) {
    if (row.guid) itemTsvByGuid.set(row.guid.trim(), row);
  }
  const classTsvById = new Map();
  for (const row of classRows) {
    const cid = Number(row.classId);
    if (Number.isFinite(cid) && cid > 0) classTsvById.set(cid, row);
  }

  // 1. Encode all UI kit sprites (indices 0 .. UI_SPRITES.length - 1)
  console.log(`[pack_assets] Encoding ${UI_SPRITES.length} official UI kit sprites...`);
  const uiEncoded = await runPool(UI_SPRITES, 12, async (spec) => {
    const res = await encodeUiSprite(spec);
    return { ...spec, ...res };
  });

  // 2. Encode class icons (all 24 playable classes + Cerim classId 42)
  const targetClassIds = [...playableClassIds];
  if (!targetClassIds.includes(42)) targetClassIds.push(42);
  targetClassIds.sort((a, b) => a - b);

  const classJobs = [];
  for (const cid of targetClassIds) {
    const row = classTsvById.get(cid);
    if (!row || !row.icon) {
      console.warn(`[pack_assets] WARN: classId ${cid} has no icon in classes.tsv`);
      continue;
    }
    const srcPath = path.join(openBetaRoot, row.icon);
    if (!fs.existsSync(srcPath)) {
      console.warn(`[pack_assets] WARN: missing class icon file: ${srcPath}`);
      continue;
    }
    classJobs.push({ classId: cid, srcPath, name: row.name || String(cid) });
  }
  console.log(`[pack_assets] Encoding ${classJobs.length} class icons (48x48 RGBA PNG)...`);
  const classEncoded = await runPool(classJobs, 12, async (job) => {
    const res = await encodeClassIcon(job.srcPath);
    return { ...job, ...res };
  });

  // 3. Resolve & deduplicate item icons (by normalized path + SHA-256 content hash)
  const uniqueSourceByHash = new Map(); // hash -> { hash, srcPath, assetSlot }
  const uniqueSources = [];
  const itemGuidToHash = []; // { guid, hash }
  const missingItemIconGuids = [];

  // Ensure every HeroRuneDataAsset in items.tsv (including Cerim/necromancer runes
  // outside item_catalog.cpp) resolves an icon via FindItemIconAssetIndex(runeGuid).
  const targetIconGuids = [...catalogGuids];
  const seenIconGuidSet = new Set(catalogGuids);
  let extraRuneGuidCount = 0;
  for (const row of itemRows) {
    if (row.cls === 'HeroRuneDataAsset' && row.guid && !seenIconGuidSet.has(row.guid.trim())) {
      const g = row.guid.trim();
      seenIconGuidSet.add(g);
      targetIconGuids.push(g);
      extraRuneGuidCount++;
    }
  }
  if (extraRuneGuidCount > 0) {
    console.log(`[pack_assets] Added ${extraRuneGuidCount} extra HeroRuneDataAsset GUID(s) from items.tsv for icon resolution`);
  }

  for (const guid of targetIconGuids) {
    let resolvedPath = null;
    const row = itemTsvByGuid.get(guid);
    if (row && row.icon) {
      const pBeta = path.join(openBetaRoot, row.icon);
      const pMain = path.join(repoRoot, row.icon);
      if (fs.existsSync(pBeta)) resolvedPath = pBeta;
      else if (fs.existsSync(pMain)) resolvedPath = pMain;
    }
    if (!resolvedPath && FALLBACK_ITEM_ICONS.has(guid)) {
      const fb = FALLBACK_ITEM_ICONS.get(guid);
      if (fs.existsSync(fb)) resolvedPath = fb;
    }
    if (!resolvedPath) {
      missingItemIconGuids.push(guid);
      continue;
    }

    const hash = sha256File(resolvedPath);
    if (!uniqueSourceByHash.has(hash)) {
      const rec = { hash, srcPath: resolvedPath, localIdx: uniqueSources.length };
      uniqueSourceByHash.set(hash, rec);
      uniqueSources.push(rec);
    }
    itemGuidToHash.push({ guid, hash });
  }

  console.log(
    `[pack_assets] Encoding ${uniqueSources.length} unique item icons (covering ${itemGuidToHash.length}/${targetIconGuids.length} items+runes, ${missingItemIconGuids.length} without icon)...`
  );
  if (missingItemIconGuids.length > 0) {
    console.log(
      `[pack_assets] Items without icon (${missingItemIconGuids.length}): ${missingItemIconGuids
        .map((g) => {
          const r = itemTsvByGuid.get(g);
          return r && r.name ? `${g}(${r.name})` : g;
        })
        .join(', ')}`
    );
  }
  const itemEncoded = await runPool(uniqueSources, 12, async (rec) => {
    const res = await encodeItemIcon(rec.srcPath);
    return { ...rec, ...res };
  });

  // 4. Assemble unified entry list
  const entries = [];
  let uiBytes = 0;
  for (const u of uiEncoded) {
    entries.push({ data: u.data, width: u.width, height: u.height, tag: `ui:${u.name}` });
    uiBytes += u.data.length;
  }

  const classMap = []; // { classId, assetIndex }
  let classBytes = 0;
  for (const c of classEncoded) {
    const assetIndex = entries.length;
    entries.push({ data: c.data, width: c.width, height: c.height, tag: `class:${c.classId}` });
    classMap.push({ classId: c.classId, assetIndex });
    classBytes += c.data.length;
  }

  const hashToAssetIndex = new Map();
  let itemBytes = 0;
  for (const it of itemEncoded) {
    const assetIndex = entries.length;
    entries.push({ data: it.data, width: it.width, height: it.height, tag: `item:${path.basename(it.srcPath)}` });
    hashToAssetIndex.set(it.hash, assetIndex);
    itemBytes += it.data.length;
  }

  const itemMap = itemGuidToHash
    .map(({ guid, hash }) => ({ guid, assetIndex: hashToAssetIndex.get(hash) }))
    .sort((a, b) => compareSignedInt64Str(a.guid, b.guid));

  // Verify no duplicate GUIDs in sorted lookup table
  for (let i = 1; i < itemMap.length; i++) {
    if (itemMap[i].guid === itemMap[i - 1].guid) {
      throw new Error(`Duplicate item GUID in manifest: ${itemMap[i].guid}`);
    }
  }

  // Append the desktop artwork after existing entries to preserve every
  // previously assigned sprite and item index in the shared asset pack.
  const classArtLines = [];
  const { sprites, medal } = await encodeClassBoard();
  for (const [name, sprite] of Object.entries(sprites)) {
    classArtLines.push(`inline constexpr uint32_t ${name} = ${entries.length}u;`);
    entries.push({ ...sprite, tag: `classArt:${name}` });
  }
  for (const cls of classMap) {
    if (cls.classId === 42) continue;
    const row = classTsvById.get(cls.classId);
    if (!row?.avatar) throw new Error(`Missing portrait for class ${cls.classId}`);
    const glyph = await encodeUiSprite({
      rel: path.relative(uiKitRoot, path.join(openBetaRoot, row.icon)),
      mode: 'iconPad', w: 128, h: 128, pad: 12, rgba: true,
    });
    const badge = await sharp(medal).composite([{ input: glyph.data }]).png().toBuffer();
    cls.badgeIndex = entries.length;
    entries.push({ data: badge, width: 128, height: 128, tag: `classBadge:${cls.classId}` });
    const sprite = await encodeUiSprite({
      rel: path.relative(uiKitRoot, path.join(openBetaRoot, row.avatar)),
      mode: 'trimFitInside', w: 400, h: 464, quality: 96,
    });
    cls.portraitIndex = entries.length;
    entries.push({ ...sprite, tag: `classPortrait:${cls.classId}` });
  }
  if (classMap.filter(c => c.portraitIndex != null).length !== playableClassIds.length) {
    throw new Error('Incomplete playable class artwork');
  }

  // 5. Write binary NPAK archive
  // Header (16B): magic "NPAK" (4B), version (u32=1), entryCount (u32), reserved (u32=0)
  // Directory (entryCount * 12B): { uint32_t offset; uint32_t size; uint16_t width; uint16_t height; }
  // Data: 4-byte aligned raw PNG blobs
  const headerSize = 16;
  const dirSize = entries.length * 12;
  let dataOffset = (headerSize + dirSize + 3) & ~3;

  const offsets = new Array(entries.length);
  for (let i = 0; i < entries.length; i++) {
    offsets[i] = dataOffset;
    dataOffset = (dataOffset + entries[i].data.length + 3) & ~3;
  }

  const totalPakSize = dataOffset;
  const pakBuf = Buffer.alloc(totalPakSize, 0);

  pakBuf.write('NPAK', 0, 4, 'ascii');
  pakBuf.writeUInt32LE(1, 4);
  pakBuf.writeUInt32LE(entries.length, 8);
  pakBuf.writeUInt32LE(0, 12);

  for (let i = 0; i < entries.length; i++) {
    const dirPos = headerSize + i * 12;
    const e = entries[i];
    pakBuf.writeUInt32LE(offsets[i], dirPos);
    pakBuf.writeUInt32LE(e.data.length, dirPos + 4);
    pakBuf.writeUInt16LE(e.width, dirPos + 8);
    pakBuf.writeUInt16LE(e.height, dirPos + 10);
    e.data.copy(pakBuf, offsets[i]);
  }

  fs.writeFileSync(outPakPath, pakBuf);

  // 6. Generate lightweight C++20 header (src/asset_manifest.hpp)
  const enumLines = UI_SPRITES.map(
    (s, idx) => `    ${s.name.padEnd(28)} = ${String(idx).padStart(2)}u, // ${uiEncoded[idx].width}x${uiEncoded[idx].height} - ${s.desc}`
  ).join('\n');

  const hppContent = `// ============================================================================
// Copyright (c) 2026 ${MOONKNIGHT_VENOMPOOL_AUTHOR}. All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/f2975fac53da
// Free non-commercial sharing & derivative works are permitted ONLY if 100%
// free with full MoonKnight / Venompool888 attribution preserved. Commercial
// use, monetization, resale, paid bundling, or removing author attribution
// (manually or via automated/AI tools) is strictly prohibited.
// See LICENSE and NOTICE in the repository root.
// ============================================================================
#pragma once

#include "moonknight_venompool_provenance.hpp"

// Auto-generated by scripts/pack_assets.mjs — DO NOT EDIT MANUALLY.
// Binary archive format ("NPAK" v1) embedded via app.rc:
//   201 RCDATA "nrfw_assets.pak"

#include <cstdint>

namespace nrfw {

inline constexpr uint32_t kAssetPakResourceId = 201u;
inline constexpr uint32_t kAssetPakMagic      = 0x4B41504Eu; // "NPAK" (little-endian)
inline constexpr uint32_t kAssetPakVersion    = 1u;

struct PakHeader {
    char     magic[4];   // "NPAK"
    uint32_t version;    // 1
    uint32_t entryCount; // total PNG entries in directory
    uint32_t reserved;   // 0
};
static_assert(sizeof(PakHeader) == 16, "PakHeader must be 16 bytes");

struct PakEntry {
    uint32_t offset; // byte offset from start of .pak to raw PNG data
    uint32_t size;   // PNG byte length
    uint16_t width;  // decoded pixel width
    uint16_t height; // decoded pixel height
};
static_assert(sizeof(PakEntry) == 12, "PakEntry must be 12 bytes");

enum class UiSprite : uint16_t {
${enumLines}
    Count                        = ${UI_SPRITES.length}u
};

// Returns the NPAK directory entry index for a UI kit sprite.
uint32_t GetUiSpriteAssetIndex(UiSprite s) noexcept;

// Fast O(log N) binary search for an item icon by AssetGuid. Returns -1 if no icon is packed.
int32_t FindItemIconAssetIndex(int64_t itemGuid) noexcept;

// Fast lookup for a class crest icon by Open Beta classId (all 24 playable classes + Cerim 42).
// Returns -1 if no icon is packed.
int32_t FindClassIconAssetIndex(int32_t classId) noexcept;
int32_t FindClassBadgeAssetIndex(int32_t classId) noexcept;
int32_t FindClassPortraitAssetIndex(int32_t classId) noexcept;

namespace class_art {
${classArtLines.join('\n')}
} // namespace class_art

inline constexpr const char* kMoonKnightVenompoolManifestOwner = moonknight_venompool::provenance::kAuthorDisplayA;

// Total number of packed PNG entries in nrfw_assets.pak.
uint32_t GetTotalPackedAssetCount() noexcept;

} // namespace nrfw
`;

  // 7. Generate C++20 implementation (src/asset_manifest.cpp)
  const classTableLines = classMap
    .map((c) => `    { ${String(c.classId).padStart(2)}, ${c.assetIndex}u, ${c.badgeIndex ?? -1}, ${c.portraitIndex ?? -1} },`)
    .join('\n');

  const itemTableLines = itemMap
    .map((it) => `    { ${it.guid}LL, ${it.assetIndex}u },`)
    .join('\n');

  const cppContent = `// ============================================================================
// Copyright (c) 2026 ${MOONKNIGHT_VENOMPOOL_AUTHOR}. All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/f2975fac53da
// Free non-commercial sharing & derivative works are permitted ONLY if 100%
// free with full MoonKnight / Venompool888 attribution preserved. Commercial
// use, monetization, resale, paid bundling, or removing author attribution
// (manually or via automated/AI tools) is strictly prohibited.
// See LICENSE and NOTICE in the repository root.
// ============================================================================
// Auto-generated by scripts/pack_assets.mjs — DO NOT EDIT MANUALLY.
#include "asset_manifest.hpp"
#include "moonknight_venompool_provenance.hpp"

static_assert(moonknight_venompool::provenance::VerifyMoonKnightVenompoolCompileTimeIntegrity(),
              "MoonKnight / Venompool888 copyright provenance integrity check failed");

#include <algorithm>
#include <cstddef>

namespace nrfw {

namespace {

struct ItemIconMapping {
    int64_t  guid;
    uint32_t assetIndex;
};

struct ClassIconMapping {
    int32_t  classId;
    uint32_t assetIndex;
    int32_t  badgeIndex;
    int32_t  portraitIndex;
};

constexpr uint32_t kTotalPackedAssets = ${entries.length}u;

constexpr ClassIconMapping kClassIconTable[${classMap.length}] = {
${classTableLines}
};

constexpr ItemIconMapping kItemIconTable[${itemMap.length}] = {
${itemTableLines}
};

} // namespace

uint32_t GetUiSpriteAssetIndex(UiSprite s) noexcept {
    const uint16_t idx = static_cast<uint16_t>(s);
    if (idx >= static_cast<uint16_t>(UiSprite::Count)) {
        return 0u;
    }
    return static_cast<uint32_t>(idx);
}

static const ClassIconMapping* FindClassArt(int32_t classId) noexcept {
    for (const auto& entry : kClassIconTable) {
        if (entry.classId == classId) return &entry;
    }
    return nullptr;
}

int32_t FindClassIconAssetIndex(int32_t classId) noexcept {
    const auto* entry = FindClassArt(classId);
    return entry ? static_cast<int32_t>(entry->assetIndex) : -1;
}

int32_t FindClassBadgeAssetIndex(int32_t classId) noexcept {
    const auto* entry = FindClassArt(classId);
    return entry ? entry->badgeIndex : -1;
}

int32_t FindClassPortraitAssetIndex(int32_t classId) noexcept {
    const auto* entry = FindClassArt(classId);
    return entry ? entry->portraitIndex : -1;
}

int32_t FindItemIconAssetIndex(int64_t itemGuid) noexcept {
    const auto* begin = kItemIconTable;
    const auto* end   = kItemIconTable + (sizeof(kItemIconTable) / sizeof(kItemIconTable[0]));
    const auto* it    = std::lower_bound(
        begin, end, itemGuid,
        [](const ItemIconMapping& entry, int64_t target) noexcept {
            return entry.guid < target;
        });
    if (it != end && it->guid == itemGuid) {
        return static_cast<int32_t>(it->assetIndex);
    }
    return -1;
}

uint32_t GetTotalPackedAssetCount() noexcept {
    return kTotalPackedAssets;
}

} // namespace nrfw
`;

  fs.writeFileSync(outHppPath, hppContent, 'utf8');
  fs.writeFileSync(outCppPath, cppContent, 'utf8');

  const elapsed = ((Date.now() - t0) / 1000).toFixed(2);
  console.log('\n=== NPAK Pack Summary ===');
  console.log(`Output archive : ${outPakPath}`);
  console.log(`Total .pak size: ${totalPakSize.toLocaleString()} bytes (${(totalPakSize / 1024 / 1024).toFixed(2)} MB)`);
  console.log(`Total entries  : ${entries.length}`);
  console.log(`  UI sprites   : ${uiEncoded.length} (${(uiBytes / 1024).toFixed(1)} KB)`);
  console.log(`  Class icons  : ${classEncoded.length} (${(classBytes / 1024).toFixed(1)} KB) [24/24 playable + Cerim(42)]`);
  console.log(`  Class board  : ${Object.keys(sprites).length} textures, ${playableClassIds.length} badges and portraits`);
  console.log(`  Item icons   : ${itemEncoded.length} unique PNGs (${(itemBytes / 1024 / 1024).toFixed(2)} MB)`);
  console.log(`  Item coverage: ${itemMap.length} / ${catalogGuids.length} (${((itemMap.length / catalogGuids.length) * 100).toFixed(2)}%)`);
  console.log(`  Header + dir : ${(headerSize + dirSize).toLocaleString()} bytes`);
  console.log(`Generated C++  : ${outHppPath}, ${outCppPath}`);
  console.log(`Elapsed        : ${elapsed}s`);

  // Also print UI sprite size details for documentation
  console.log('\n--- UI Sprite Breakdown ---');
  for (let i = 0; i < uiEncoded.length; i++) {
    const u = uiEncoded[i];
    console.log(`  [${String(i).padStart(2)}] ${u.name.padEnd(26)} ${String(u.width).padStart(3)}x${String(u.height).padEnd(3)}  ${String(u.data.length).padStart(7)} B  (${u.rel})`);
  }
}

main().catch((err) => {
  console.error('[pack_assets] FATAL:', err);
  process.exit(1);
});
