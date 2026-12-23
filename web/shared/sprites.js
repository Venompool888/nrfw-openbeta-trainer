/* ============================================================================
 * Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
 * NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
 * Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
 *                    https://pan.quark.cn/s/f2975fac53da
 * Free non-commercial sharing & derivative works are permitted ONLY if 100%
 * free with full MoonKnight / Venompool888 attribution preserved. Commercial
 * use, monetization, resale, paid bundling, or removing author attribution
 * (manually or via automated/AI tools) is strictly prohibited.
 * See LICENSE and NOTICE in the repository root.
 * ============================================================================ */

// Default UI sprite indices mirroring nrfw::UiSprite in src/asset_manifest.hpp
const DEFAULT_UI_SPRITES = {
  CatAll: 0,
  CatGear: 1,
  CatGearSelected: 2,
  CatWeapon: 3,
  CatWeaponSelected: 4,
  CatArmor: 5,
  CatArmorSelected: 6,
  CatTools: 7,
  CatToolsSelected: 8,
  CatFood: 9,
  CatFoodSelected: 10,
  CatConsumables: 11,
  CatConsumablesSelected: 12,
  CatCrafting: 13,
  CatCraftingSelected: 14,
  CatMisc: 15,
  CatMiscSelected: 16,
  CatKeys: 17,
  CatKeysSelected: 18,
  CatTrinkets: 19,
  CatTrinketsSelected: 20,
  TabSelectionRing: 21,
  SlotBgNormal: 22,
  SlotBgMasterwork: 23,
  SlotBgMagical: 24,
  SlotBgPlagued: 25,
  SlotBgUnique: 26,
  SlotSelectedFrame: 27,
  SlotSelectedGlow: 28,
  SlotEquippedBadge: 29,
  SlotCountBackdrop: 30,
  SlotExaltedIndicator: 31,
  GemSocketEmpty: 32,
  PanelBackdropWide: 33,
  PanelBackdropSquare: 34,
  HeaderBannerGold: 35,
  DividerWicked: 36,
  DividerInventory: 37,
  OrnamentTopCentre: 38,
  OrnamentGoldFiligree: 39,
  ButtonHighlightFrame: 40,
  ButtonDoubleDiamondFrame: 41,
  LogoHorizontal: 42,
  BarHpBack: 43,
  BarHpFill: 44,
  BarStaminaBack: 45,
  BarStaminaFill: 46,
  BarFocusBack: 47,
  BarFocusFill: 48,
  BarMeterFrame: 49,
  CurrencyGold: 50,
  CurrencySilver: 51,
  CurrencyBronze: 52,
  CurrencyCrucible: 53,
  NavTabStats: 54,
  NavTabClasses: 55,
  NavTabInventory: 56,
  NavTabSettings: 57,
  IconSearch: 58,
  IconIchor: 59,
  IconPlagueSkull: 60,
  CanvasWashUmber: 61,
  CanvasWashMist: 62,
  NavTabShortcuts: 63,
  IconShortcutDoor: 64,
  IconWhisperSwirl: 65,
  IconLanOnline: 66,
  IconLanOffline: 67,
  IconRealmGlobe: 68,
  TabActiveWash: 69,
  RowSelectedLines: 70,
  HeaderBannerEmber: 71,
  DividerFiligreeGold: 72,
  DividerTitleDiamond: 73,
  OrnamentTabFleur: 74,
  ToggleDiamondOff: 75,
  ToggleDiamondOn: 76,
  PipDiamondOff: 77,
  PipDiamondOn: 78,
  IconArrowChevron: 79,
  IconVitalHealth: 80,
  IconVitalStamina: 81,
  IconVitalFocus: 82,
  FinleyPortrait: 83,
  FinleyMapPin: 84,
  FinleyPortraitPin: 85,
  DanosPortrait: 86,
  NavTabFinley: 87,
  VendorSmithy: 88,
  VendorEnchanter: 89,
  VendorAlchemist: 90,
  VendorBuilder: 91,
  VendorCook: 92,
  VendorTailor: 93,
  VendorWoodcrafter: 94,
  VendorFarmer: 95,
  VendorInnkeeper: 96,
  VendorCaptain: 97,
  VendorWatcher: 98,
  VendorIrmgard: 99,
  VendorIlaria: 100,
  WhisperUnlockedIcon: 101,
  WhisperLockedIcon: 102,
  PlagueZoneIcon: 103,
  PlagueHeartIcon: 104,
  PlagueEnchantGlyph: 105,
  MapPinBonfire: 106,
  MapPinChest: 107,
  MapPinBoss: 108,
  MapPinHouse: 109,
  MapPinDeath: 110,
  MapPinStar: 111,
  MapPinSword: 112,
  MapPinShield: 113,
  TimeDawn: 114,
  TimeDay: 115,
  TimeDusk: 116,
  TimeNight: 117,
  TimeDiamondBack: 118,
  TimeClockGlyph: 119,
  DanosImageOrnament: 120,
  WhisperToastOrnament: 121,
  MapAtmosphereBackdrop: 122,
  MapIsolaSacra: 123,
  MapPlayerArrow: 124,
  TooltipBackground: 125,
  TooltipPanelWhite: 126,
  TooltipTopWhite: 127,
  TooltipPanelMasterwork: 128,
  TooltipTopMasterwork: 129,
  TooltipEffectMasterwork: 130,
  TooltipPanelMagical: 131,
  TooltipTopMagical: 132,
  TooltipFogMagical: 133,
  TooltipPanelPlagued: 134,
  TooltipTopPlagued: 135,
  TooltipVeinsPlagued: 136,
  TooltipPanelUnique: 137,
  TooltipTopUnique: 138,
  TooltipExceptionalFrame: 139,
  TooltipExceptionalUnique: 140,
  TooltipAffixLockedBg: 141,
  RuneBgOrnament: 142,
  RuneOrnamentTop: 143,
  RuneOrnamentDarken: 144,
  RuneDivider: 145,
  CerimRuneSelected: 146,
  RuneSlotBgDark: 147,
  RuneSlotBgSelected: 148,
  RuneSlotHighlight: 149,
  WeaponRuneSlotBg: 150,
  WeaponRuneSlotSelected: 151,
  UtilityRuneBtn: 152,
  UtilityRuneBtnSelected: 153,
  LockGlyph: 154,
  GemSocket02: 155,
  GemSocket03: 156,
  GemSocket04: 157,
  GemSocketFilledGlow: 158,
  GemHighlightBar: 159,
  GemBgComplete: 160,
  GemBgNotComplete: 161,
  FusionLinkLineV: 162,
  FusionLinkLineH: 163,
  FusionLinkNode: 164,
  EmberSelector: 165,
  WeightBarDivider: 166,
  ArmorSlotIcon: 167,
  ArmorSlotIconSelected: 168,
  WeaponsSlotIcon: 169,
  WeaponsSlotIconSelected: 170,
  OffHandSlotIcon: 171,
  EquipSlotFrame: 172,
  EnchantBadgeBlue: 173,
  EnchantBadgeGold: 174,
  EnchantBadgeCurse: 175,
  ExaltedTierCrest: 176,
  SlotSilhouetteHelm: 177,
  SlotSilhouetteBody: 178,
  SlotSilhouetteGloves: 179,
  SlotSilhouettePants: 180,
  SlotSilhouetteMainhand: 181,
  SlotSilhouetteOffhand: 182,
  SlotSilhouetteOrb: 183,
  SlotSilhouetteRing: 184,
  StatDamage: 185,
  StatArmor: 186,
  StatWeight: 187,
  StatEquipLoad: 188,
  StatDurability: 189,
  StatPoiseDefense: 190,
  StatPoiseDamage: 191,
  StatFocus: 192,
  StatFocusCost: 193,
  StatFocusGain: 194,
  StatStamina: 195,
  StatStaminaCost: 196,
  StatStrength: 197,
  StatDexterity: 198,
  StatIntelligence: 199,
  StatFaith: 200,
  StatEnchantmentPower: 201,
  ElemPhysical: 202,
  ElemFire: 203,
  ElemCold: 204,
  ElemLightning: 205,
  ElemPlague: 206,
  ElemElemental: 207,
  DmgTypeSlash: 208,
  DmgTypeCrush: 209,
  DmgTypePierce: 210,
  DmgTypeFire: 211,
  DmgTypeCold: 212,
  DmgTypeLightning: 213,
  DmgTypePlague: 214,
  ResistPhysical: 215,
  ResistFire: 216,
  ResistCold: 217,
  ResistLightning: 218,
  ResistPlague: 219,
  EnchantGroupA: 220,
  EnchantGroupB: 221,
  EnchantGroupC: 222,
  EnchantGroupE: 223,
  EnchantGroupH: 224,
  EnchantGroupJ: 225,
  EnchantGroupK: 226,
  EnchantGroupL: 227,
  EnchantGroupNone: 228,
};

let _apiBase = '';
let _assetBase = '';
const _spriteMap = new Map(Object.entries(DEFAULT_UI_SPRITES));
const _classIconMap = new Map();

function stripTrailingSlash(url) {
  return String(url || '').replace(/\/+$/, '');
}

function resolveDefaultAssetBase() {
  if (typeof window !== 'undefined') {
    if (window.NRFW_ASSET_BASE) return stripTrailingSlash(window.NRFW_ASSET_BASE);
    if (window.NRFW_API_BASE) return stripTrailingSlash(window.NRFW_API_BASE);
  }
  return '';
}

export function initSprites(apiBase, assetBase) {
  if (apiBase !== undefined && apiBase !== null) {
    _apiBase = stripTrailingSlash(apiBase);
  } else if (!_apiBase && typeof window !== 'undefined' && window.NRFW_API_BASE) {
    _apiBase = stripTrailingSlash(window.NRFW_API_BASE);
  }

  if (assetBase !== undefined && assetBase !== null && assetBase !== '') {
    _assetBase = stripTrailingSlash(assetBase);
  } else {
    _assetBase = resolveDefaultAssetBase() || _apiBase;
  }
}

export function setSpriteMap(data) {
  if (!data || typeof data !== 'object') return;

  // Support { ui: { Name: index }, classes: { classId: index } }
  // or { uiSprites: ..., classIcons: ... } or flat { Name: index }
  const uiDict =
    (data.ui && typeof data.ui === 'object' && data.ui) ||
    (data.uiSprites && typeof data.uiSprites === 'object' && data.uiSprites) ||
    (data.sprites && typeof data.sprites === 'object' && data.sprites) ||
    null;

  if (uiDict) {
    for (const [key, val] of Object.entries(uiDict)) {
      const idx = Number(val);
      if (Number.isInteger(idx) && idx >= 0) {
        _spriteMap.set(key, idx);
      }
    }
  } else {
    for (const [key, val] of Object.entries(data)) {
      if (key === 'classes' || key === 'classIcons' || key === 'items' || key === 'count') continue;
      const idx = Number(val);
      if (Number.isInteger(idx) && idx >= 0) {
        _spriteMap.set(key, idx);
      }
    }
  }

  const classDict =
    (data.classes && typeof data.classes === 'object' && data.classes) ||
    (data.classIcons && typeof data.classIcons === 'object' && data.classIcons) ||
    null;

  if (classDict) {
    for (const [cid, val] of Object.entries(classDict)) {
      const classId = Number(cid);
      const idx = Number(val);
      if (Number.isInteger(classId) && Number.isInteger(idx) && idx >= 0) {
        _classIconMap.set(classId, idx);
      }
    }
  }
}

export function getSpriteIndex(name) {
  if (typeof name === 'number' && Number.isInteger(name) && name >= 0) return name;
  const idx = _spriteMap.get(String(name));
  return idx !== undefined ? idx : -1;
}

// Both sprite routes are cached as immutable. Refresh only the Open Beta map.
const ISOLA_MAP_REVISION = '?v=fd0f9bd99965';

export function assetUrl(index) {
  const idx = Number(index);
  if (!Number.isInteger(idx) || idx < 0) return '';
  const base = _assetBase || resolveDefaultAssetBase() || _apiBase;
  const revision = idx === getSpriteIndex('MapIsolaSacra') ? ISOLA_MAP_REVISION : '';
  return `${base}/api/assets/${idx}.png${revision}`;
}

export function spriteUrl(name) {
  const idx = getSpriteIndex(name);
  return idx >= 0 ? assetUrl(idx) : '';
}

// Public named asset route backed by remote_server.cpp GET /api/asset/<spriteName>
export function namedAssetUrl(name) {
  const clean = String(name || '').trim();
  if (!clean) return '';
  const base = _assetBase || resolveDefaultAssetBase() || _apiBase;
  const revision = clean === 'MapIsolaSacra' ? ISOLA_MAP_REVISION : '';
  return `${base}/api/asset/${encodeURIComponent(clean)}${revision}`;
}

export function itemIconUrl(iconIndex) {
  const idx = Number(iconIndex);
  if (!Number.isInteger(idx) || idx < 0) return '';
  return assetUrl(idx);
}

// Item & rune icon lookup by 64-bit AssetGuid
export function itemGuidIconUrl(guid) {
  const clean = String(guid ?? '').trim();
  if (!clean || clean === '0') return '';
  const base = _assetBase || resolveDefaultAssetBase() || _apiBase;
  return `${base}/api/assets/item/${encodeURIComponent(clean)}`;
}

export function classIconUrl(classId, fallbackIconIndex) {
  const cid = Number(classId);
  if (Number.isInteger(cid) && _classIconMap.has(cid)) {
    return assetUrl(_classIconMap.get(cid));
  }
  const fb = Number(fallbackIconIndex);
  if (Number.isInteger(fb) && fb >= 0) {
    return assetUrl(fb);
  }
  return '';
}

// Initialize with window globals immediately on module load
initSprites();
