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

import { TrainerApiClient } from '../shared/api.js';
import {
  armorMaterialName,
  damageSchoolInfo,
  enchantGroupLabel,
  enchantGroupSprite,
  forgeRarityLabel,
  gemFamilyName,
  getLang,
  itemCatName,
  rarityName,
  setLang,
  soundToggleLabel,
  soundToggleToast,
  t,
} from '../shared/i18n.js';
import {
  FOOTER_STAMP_EN,
  FOOTER_STAMP_ZH,
  FREEWARE_BANNER_EN,
  FREEWARE_BANNER_ZH,
} from '../shared/provenance.js';
import {
  itemGuidIconUrl,
  itemIconUrl,
  namedAssetUrl,
  spriteUrl,
} from '../shared/sprites.js';

// ==================== CONSTANTS ====================
const PRESET_STORAGE_KEY = 'nrfw_forge_presets_v1';
const CATALOG_PAGE_SIZE = 60;
const GEAR_CATS = new Set([0, 1, 2, 3, 4, 5, 6]); // Weapon, Shield, Helm, Body, Gloves, Pants, Ring
const TOOL_CAT = 12;

function catToNumber(cat) {
  if (cat != null && Number.isFinite(Number(cat))) return Number(cat);
  switch (String(cat || '').toLowerCase()) {
    case 'weapon': return 0;
    case 'shield':
    case 'offhand': return 1;
    case 'helm': return 2;
    case 'body': return 3;
    case 'gloves': return 4;
    case 'pants': return 5;
    case 'ring': return 6;
    case 'tool': return TOOL_CAT;
    default: return 15;
  }
}

function normalizeProfile(p, fallbackGuid) {
  if (!p) return null;
  const caps = p.capabilities || {};
  const catNum = catToNumber(p.cat);
  const htNum = typeof p.handType === 'number'
    ? p.handType
    : (p.handedness === '2H' ? 2 : p.handedness === '1H' ? 1 : p.handedness === 'Offhand' ? 4 : p.handedness === 'Shield' ? 3 : -1);
  const baseStats = p.baseStats || (
    (p.baseDamage !== undefined || p.baseArmor !== undefined || p.weight !== undefined)
      ? {
          damage: p.baseDamage,
          armor: p.baseArmor,
          poiseDefense: catNum >= 2 && catNum <= 5 ? p.poise : 0,
          poiseDamage: catNum <= 1 ? p.poise : 0,
          weight: p.weight,
          durability: p.durability,
          staminaCost: p.staminaCost,
          focusGain: p.focusGain,
          requirements: p.reqs,
        }
      : null
  );
  const primaryDmgType = Array.isArray(p.damageTypes) && p.damageTypes[0] ? String(p.damageTypes[0]).toLowerCase() : '';
  const dmgSchoolFromStr = { physical: 9, bleed: 1, fire: 4, cold: 5, lightning: 6, plague: 7 }[primaryDmgType];
  return {
    ...p,
    guid: String(p.guid ?? fallbackGuid ?? '0'),
    cat: catNum,
    rawCat: p.cat,
    handType: htNum,
    isUnique: Boolean(p.isUnique ?? caps.isUnique),
    canHaveRunes: p.canHaveRunes ?? caps.canHaveRunes ?? (catNum === 0 || catNum === 1),
    canHaveGems: p.canHaveGems ?? caps.canHaveSockets ?? (catNum !== 6),
    canUsePotential: p.canUsePotential ?? caps.usesPotential ?? (!(p.isUnique ?? caps.isUnique) && catNum !== 6),
    isOffhand: p.isOffhand ?? caps.isPotentialOffhand ?? (String(p.cat) === 'offhand' || catNum === 1),
    maxSafeForcedRarity: p.maxSafeForcedRarity ?? caps.maxSafeForcedRarity ?? (p.isUnique ? 3 : 2),
    damageSchool: p.damageSchool ?? dmgSchoolFromStr ?? 9,
    baseStats,
    requirements: p.requirements ?? p.reqs ?? null,
    subTypeEn: p.subTypeEn ?? p.subType ?? '',
    weaponClassZh: p.weaponClassZh ?? state.rules?.meta?.weaponClassLabels?.[String(p.weaponClass)]?.zh ?? '',
    weaponClassEn: p.weaponClassEn ?? state.rules?.meta?.weaponClassLabels?.[String(p.weaponClass)]?.en ?? '',
  };
}

const RARITY_PANEL_SPRITE = ['TooltipPanelWhite', 'TooltipPanelMagical', 'TooltipPanelPlagued', 'TooltipPanelUnique'];
const RARITY_TOP_SPRITE = ['TooltipTopWhite', 'TooltipTopMagical', 'TooltipTopPlagued', 'TooltipTopUnique'];
const RARITY_SLOT_BG = ['SlotBgNormal', 'SlotBgMagical', 'SlotBgPlagued', 'SlotBgUnique'];

const GEM_SOCKET_SPRITES = ['GemSocketEmpty', 'GemSocket02', 'GemSocket03', 'GemSocket04'];

const PAPERDOLL_DEF = {
  // Exact equipSlotIndex mapping matching kLoadoutCoreEquipSlots in src/trainer_api.hpp:
  // 0=Helm, 1=Body, 2=Pants, 3=Gloves, 5/6/7=LeftHand/Offhand1..3, 9/10/11=RightHand/Mainhand1..3, 12/13/14=Ring1..3
  mainhand: [
    { key: 'mh0', slot: 0, equipSlotIndex: 9, label: '主手 1', en: 'MH 1', silhouette: 'SlotSilhouetteMainhand', cats: [0] },
    { key: 'mh1', slot: 1, equipSlotIndex: 10, label: '主手 2', en: 'MH 2', silhouette: 'SlotSilhouetteMainhand', cats: [0] },
    { key: 'mh2', slot: 2, equipSlotIndex: 11, label: '主手 3', en: 'MH 3', silhouette: 'SlotSilhouetteMainhand', cats: [0] },
  ],
  offhand: [
    { key: 'oh0', slot: 0, equipSlotIndex: 5, label: '副手 1', en: 'OH 1', silhouette: 'SlotSilhouetteOffhand', cats: [1, 0] },
    { key: 'oh1', slot: 1, equipSlotIndex: 6, label: '副手 2', en: 'OH 2', silhouette: 'SlotSilhouetteOffhand', cats: [1, 0] },
    { key: 'oh2', slot: 2, equipSlotIndex: 7, label: '副手 3', en: 'OH 3', silhouette: 'SlotSilhouetteOrb', cats: [1, 0] },
  ],
  armor: [
    { key: 'helm', slot: 0, equipSlotIndex: 0, label: '头盔', en: 'Helm', silhouette: 'SlotSilhouetteHelm', cats: [2] },
    { key: 'body', slot: 0, equipSlotIndex: 1, label: '胸甲', en: 'Body', silhouette: 'SlotSilhouetteBody', cats: [3] },
    { key: 'gloves', slot: 0, equipSlotIndex: 3, label: '手套', en: 'Gloves', silhouette: 'SlotSilhouetteGloves', cats: [4] },
    { key: 'pants', slot: 0, equipSlotIndex: 2, label: '护腿', en: 'Pants', silhouette: 'SlotSilhouettePants', cats: [5] },
  ],
  rings: [
    { key: 'ring0', slot: 0, equipSlotIndex: 12, label: '戒 1', en: 'R1', silhouette: 'SlotSilhouetteRing', cats: [6] },
    { key: 'ring1', slot: 1, equipSlotIndex: 13, label: '戒 2', en: 'R2', silhouette: 'SlotSilhouetteRing', cats: [6] },
    { key: 'ring2', slot: 2, equipSlotIndex: 14, label: '戒 3', en: 'R3', silhouette: 'SlotSilhouetteRing', cats: [6] },
  ],
};

const CATALOG_CATS = [
  { id: 'all', zh: '全部', en: 'All' },
  { id: 'weapon', zh: '武器', en: 'Weapon' },
  { id: 'offhand', zh: '副手/盾', en: 'Offhand' },
  { id: 'helm', zh: '头盔', en: 'Helm' },
  { id: 'body', zh: '胸甲', en: 'Body' },
  { id: 'gloves', zh: '手套', en: 'Gloves' },
  { id: 'pants', zh: '护腿', en: 'Pants' },
  { id: 'ring', zh: '戒指', en: 'Ring' },
  { id: 'tool', zh: '采集工具', en: 'Tools' },
];

const WEAPON_SUB_FILTERS = [
  { id: 'all', zh: '全部武器', en: 'All' },
  { id: '1h', zh: '单手', en: '1H' },
  { id: '2h', zh: '双手', en: '2H' },
  { id: 'dual', zh: '双持', en: 'Dual' },
  { id: 'bow', zh: '弓/弩', en: 'Bow' },
  { id: 'staff', zh: '法杖', en: 'Staff' },
  { id: 'wand', zh: '魔杖', en: 'Wand' },
];

const OFFHAND_SUB_FILTERS = [
  { id: 'all', zh: '全部副手', en: 'All' },
  { id: 'shield', zh: '盾牌', en: 'Shield' },
  { id: 'quiver', zh: '箭袋', en: 'Quiver' },
  { id: 'tome', zh: '魔导书', en: 'Tome' },
  { id: 'pipe', zh: '烟斗', en: 'Pipe' },
  { id: 'orb', zh: '法球', en: 'Orb' },
  { id: 'bowgun', zh: '弩机', en: 'Bowgun' },
];

const ARMOR_SUB_FILTERS = [
  { id: 'all', zh: '全部材质', en: 'All' },
  { id: '1', zh: '布甲', en: 'Cloth' },
  { id: '2', zh: '皮甲', en: 'Leather' },
  { id: '3', zh: '锁甲', en: 'Mesh' },
  { id: '4', zh: '板甲', en: 'Plate' },
];

const AFFIX_TYPE_FILTERS = [
  { id: 'all', zh: '全部', en: 'All' },
  { id: '0', zh: '蓝·常规', en: 'Blue' },
  { id: '1', zh: '紫·增益', en: 'Plagued' },
  { id: '2', zh: '红·诅咒', en: 'Curse' },
  { id: '3', zh: '金·独特', en: 'Unique' },
  { id: '5', zh: '宝石', en: 'Gem' },
  { id: '6', zh: '特质', en: 'Trait' },
];

const RUNE_FILTERS = [
  { id: 'all', zh: '全部', en: 'All' },
  { id: 'weapon', zh: '武器专属', en: 'Weapon' },
  { id: 'utility', zh: '通用', en: 'Utility' },
  { id: 'cerim', zh: '塞利姆', en: 'Cerim' },
];

const I18N = {
  backPc: ['电脑端', 'Desktop'],
  backMobile: ['手机版', 'Mobile'],
  popoutBrowser: ['在浏览器打开', 'Pop Out'],
  studioTitle: ['装备定制工坊', 'Gear Forge Studio'],
  quickJump: ['快速检索', 'Quick Jump'],
  mobGear: ['装备库', 'Gear'],
  mobInspect: ['检视卡', 'Inspect'],
  mobConfig: ['配置器', 'Config'],
  modeEdit: ['改造现有', 'Edit'],
  modeNew: ['全新锻造', 'Spawn'],
  modeTransform: ['替换模板', 'Replace'],
  paperdollTitle: ['角色装备栏', 'Equipment'],
  refresh: ['刷新', 'Refresh'],
  pdMainhand: ['主手', 'Mainhand'],
  pdOffhand: ['副手', 'Offhand'],
  pdArmor: ['防具', 'Armor'],
  pdRings: ['戒指', 'Rings'],
  bagGearTitle: ['背包装备', 'Bag Gear'],
  catalogTitle: ['装备图鉴', 'Catalog'],
  loadMore: ['加载更多', 'Load More'],
  ttRunes: ['符文 (RUNES)', 'RUNES'],
  ttGems: ['宝石与融合 (GEMS)', 'GEMS & FUSION'],
  budgetRegular: ['常规+宝石槽', 'Reg + Gems'],
  budgetPlagued: ['瘟疫词条', 'Plagued'],
  budgetStored: ['潜能点', 'Potential'],
  quickAddAffix: ['添加词条…', 'Add Affix…'],
  ruleVanilla: ['原版规则', 'Vanilla'],
  ruleFree: ['深度自由', 'Deep Free'],
  strictMode: ['严格模式（关闭即自由模式）', 'Strict mode (off for Free mode)'],
  maxExalt: ['一键拉满', 'Max All'],
  copyBuild: ['复制配装', 'Copy Build'],
  pasteBuild: ['粘贴', 'Paste'],
  autoFix: ['自动修正', 'Auto-Fix'],
  savePreset: ['存预设', 'Save'],
  resetDraft: ['重置', 'Reset'],
  tabBase: ['基础', 'Base'],
  tabAffixes: ['词条', 'Affixes'],
  tabRunes: ['符文', 'Runes'],
  tabGems: ['宝石', 'Gems'],
  tabPresets: ['预设', 'Presets'],
  itemLevel: ['装备等级 (1–34)', 'Item Level (1–34)'],
  rarityLabel: ['稀有度 (Rarity)', 'Rarity'],
  repairDurability: ['应用时同时修满耐久度', 'Repair durability on apply'],
  clearIncompatRunes: ['替换武器时自动清理不兼容符文 (#23)', 'Clear incompatible runes on weapon replace (#23)'],
  advancedBaseTitle: ['高级底材属性（生成等级 / 种子 / 耐久 / 数量）', 'Advanced Base (CreationLv / Seed / Durability / Count)'],
  creationLevelLabel: ['生成等级 (1–40)', 'Creation Level (1–40)'],
  seedLabel: ['物品种子 (Seed)', 'Item Seed'],
  rerollSeed: ['随机', 'Reroll'],
  customDurabilityLabel: ['自定义耐久', 'Custom Durability'],
  stackCountLabel: ['堆叠数量 (1–9999)', 'Stack Count (1–9999)'],
  potentialTitle: ['潜能与融合槽位', 'Potential & Fusion'],
  gemSlotsLabel: ['宝石孔位', 'Gem Sockets'],
  fusionLinksLabel: ['融合链接', 'Fusion Links'],
  storedPotLabel: ['存储潜能点 (0–999)', 'Stored Potential (0–999)'],
  facetTitle: ['装备刻面 (Facet)', 'Item Facet'],
  clear: ['清除', 'Clear'],
  showIncompatible: ['显示不兼容项', 'Show incompatible'],
  showRetired: ['含退役', 'Retired'],
  save: ['存整装', 'Save Design'],
  saveTemplate: ['存通用模板', 'Save Template'],
  syncPresets: ['同步服务端', 'Sync Server'],
  exportJson: ['导出 JSON', 'Export'],
  importJson: ['导入 JSON', 'Import'],
  pinTitle: ['输入访问 PIN', 'Enter Access PIN'],
  pinDesc: ['请输入电脑端修改器显示的 LAN 访问 PIN（未启用可留空）。', 'Enter the LAN PIN shown on the desktop trainer (leave blank if disabled).'],
  clearPin: ['清除', 'Clear'],
  cancel: ['取消', 'Cancel'],
  unlock: ['解锁', 'Unlock'],
};

const PH_I18N = {
  searchBagGear: ['搜索背包装备…', 'Search bag gear…'],
  searchCatalog: ['搜索装备名 / 英文 / 类型…', 'Search item / EN / type…'],
  searchFacet: ['搜索刻面…', 'Search facets…'],
  searchAffix: ['搜索词条名 / 效果 / 组别…', 'Search affixes…'],
  searchRune: ['搜索符文名 / 效果…', 'Search runes…'],
  searchGem: ['搜索宝石 / 词条效果…', 'Search gems…'],
  presetNamePh: ['输入配装预设名称…', 'Preset name…'],
};

// ==================== SAFE DOM HELPERS ====================
const $ = (id) => document.getElementById(id);

function clearEl(node) {
  while (node && node.firstChild) node.removeChild(node.firstChild);
}

function el(tag, props = {}, children = []) {
  const node = document.createElement(tag);
  for (const [k, v] of Object.entries(props)) {
    if (v === undefined || v === null || v === false) continue;
    if (k === 'className') node.className = v;
    else if (k === 'textContent') node.textContent = v;
    else if (k === 'style' && typeof v === 'object') Object.assign(node.style, v);
    else if (k === 'dataset' && typeof v === 'object') {
      for (const [dk, dv] of Object.entries(v)) {
        if (dv !== undefined && dv !== null) node.dataset[dk] = String(dv);
      }
    } else if (k.startsWith('on') && typeof v === 'function') {
      node.addEventListener(k.slice(2).toLowerCase(), v);
    } else {
      node.setAttribute(k, v === true ? '' : String(v));
    }
  }
  const list = Array.isArray(children) ? children : [children];
  for (const ch of list) {
    if (ch === null || ch === undefined || ch === false) continue;
    node.appendChild(typeof ch === 'string' || typeof ch === 'number' ? document.createTextNode(String(ch)) : ch);
  }
  return node;
}

function sUrl(name) {
  return spriteUrl(name) || namedAssetUrl(name);
}

function pickLocalized(obj, zhKey, enKey, fallback = '') {
  if (!obj) return fallback;
  const lang = getLang();
  const zh = obj[zhKey] ?? obj.nameZh ?? obj.zh ?? obj.titleZh ?? obj.descZh ?? '';
  const en = obj[enKey] ?? obj.nameEn ?? obj.en ?? obj.titleEn ?? obj.descEn ?? obj.key ?? '';
  if (lang === 'en') return en || zh || fallback;
  return zh || en || fallback;
}

function itemDisplayName(itemOrProfile, fallback = '—') {
  if (!itemOrProfile) return fallback;
  return pickLocalized(itemOrProfile, 'nameZh', 'nameEn', itemOrProfile.name || itemOrProfile.key || fallback);
}

function resolveItemIcon(guid, iconIndex) {
  if (Number.isInteger(Number(iconIndex)) && Number(iconIndex) >= 0) {
    return itemIconUrl(iconIndex);
  }
  if (guid && String(guid) !== '0') {
    return itemGuidIconUrl(guid);
  }
  return '';
}

function playSfx(kind) {
  try {
    if (window.NrfwSfx && typeof window.NrfwSfx.play === 'function') {
      window.NrfwSfx.play(kind);
    }
  } catch {
    // ignore audio failures
  }
}

function clamp(n, min, max) {
  const x = Number(n);
  if (!Number.isFinite(x)) return min;
  return Math.max(min, Math.min(max, x));
}

// ==================== STATE ====================
const api = new TrainerApiClient();
let toastTimer = null;

const state = {
  mode: 'edit', // 'edit' | 'new' | 'transform'
  cfgTab: 'base', // 'base' | 'affixes' | 'runes' | 'gems' | 'presets'
  mobilePane: 'center', // 'left' | 'center' | 'right'
  strictMode: true,
  rules: null, // forge_rules.json raw
  engine: null, // createRulesEngine instance
  rulesError: '',
  snapshot: null,
  bagGear: [],
  pendingSelectRef: null,
  catalogGear: [],
  catalogCat: 'all',
  catalogSub: 'all',
  catalogRarity: 'all',
  catalogWeaponClass: 'all',
  catalogCharClass: 'all',
  catalogSearch: '',
  catalogLimit: CATALOG_PAGE_SIZE,
  bagSearch: '',
  affixSearch: '',
  affixTypeFilter: 'all',
  showIncompatAffix: true,
  showRetiredAffix: false,
  selectedAffixIndex: -1,
  runeSlotTarget: 0,
  runeSearch: '',
  runeFilter: 'all',
  showIncompatRune: true,
  gemSocketTarget: 0,
  gemSearch: '',
  showIncompatGem: true,
  facetSearch: '',
  sourceItem: null, // original bag item or catalog item
  transformSourceItem: null, // bag item being replaced in transform mode
  copiedBuild: null,
  draft: null,
  baselineDraft: null,
  presets: loadPresets(),
  serverPresets: [],
  presetsSynced: false,
  applying: false,
};

// ==================== PRESETS STORAGE ====================
function loadPresets() {
  try {
    const raw = localStorage.getItem(PRESET_STORAGE_KEY);
    if (!raw) return [];
    const parsed = JSON.parse(raw);
    return Array.isArray(parsed) ? parsed : [];
  } catch {
    return [];
  }
}

function savePresets(list) {
  state.presets = list;
  try {
    localStorage.setItem(PRESET_STORAGE_KEY, JSON.stringify(list));
  } catch {
    // ignore storage quota errors
  }
}

// ==================== TOAST & STATUS ====================
function showToast(msg, kind = 'info') {
  const node = $('forgeToast');
  if (!node) return;
  node.textContent = msg;
  node.className = `forge-toast${kind === 'ok' ? ' is-ok' : kind === 'error' ? ' is-error' : ''}`;
  node.hidden = false;
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => { node.hidden = true; }, 3200);
  const st = $('forgeStatusText');
  if (st) st.textContent = msg;
}

// ==================== PIN & NAV LINK PROPAGATION ====================
function syncNavLinks() {
  const pin = api.getPin();
  const suffix = pin ? `?pin=${encodeURIComponent(pin)}` : '';
  const pc = $('linkBackPc');
  const mob = $('linkBackMobile');
  const pop = $('linkPopout');
  if (pc) pc.href = `/pc${suffix}`;
  if (mob) mob.href = `/mobile${suffix}`;
  if (pop) {
    const params = new URLSearchParams(window.location.search || '');
    params.delete('embed');
    if (pin) params.set('pin', pin);
    else params.delete('pin');
    const qs = params.toString();
    pop.href = `/forge/${qs ? `?${qs}` : ''}`;
  }
}

function applyPinFromStorage() {
  syncNavLinks();
}

// ==================== RULES ENGINE ADAPTERS ====================
function getProfile(guid) {
  if (!guid) return null;
  const g = String(guid);
  if (state.engine && typeof state.engine.getItemProfile === 'function') {
    const p = state.engine.getItemProfile(g);
    if (p) return normalizeProfile(p, g);
  }
  if (state.rules?.items && !Array.isArray(state.rules.items) && state.rules.items[g]) {
    return normalizeProfile(state.rules.items[g], g);
  }
  const catItem = api.itemsByGuid.get(g);
  if (catItem) {
    return normalizeProfile({
      guid: g,
      nameZh: catItem.nameZh || catItem.name,
      nameEn: catItem.nameEn || catItem.en || catItem.key,
      cat: Number(catItem.cat ?? 0),
      isUnique: Boolean(catItem.isUnique),
      canHaveGems: catItem.cap?.sockets,
      canUsePotential: catItem.cap?.potential,
      iconIndex: catItem.iconIndex,
      weaponClass: catItem.weaponClass ?? -1,
      weaponType: catItem.weaponType ?? -1,
      handType: catItem.handType ?? -1,
      materialType: catItem.materialType ?? 0,
      armourType: catItem.armourType ?? 0,
      damageSchool: catItem.damageSchool ?? 9,
      maxSafeForcedRarity: catItem.isUnique ? 3 : (catItem.cap?.maxRarity ?? 2),
      itemSet: null,
      baseStats: null,
      raw: catItem,
    }, g);
  }
  return null;
}

// The controls always show total sockets. Unique items store only the extra
// sockets above their rarity's BaseGemSlots[Rarity] = {0:2, 1:0, 2:0, 3:1}.
// Non-Unique items (even if switched to Gold in Free Mode) stay Potential!
function socketSettings(d, prof = getProfile(d.itemGuid)) {
  const rarity = clamp(Number(d?.rarity ?? 0), 0, 3);
  const white = rarity === 0;
  const unique = prof ? Boolean(prof.isUnique) : (rarity === 3);
  const isRing = Boolean(prof && (prof.cat === 6 || prof.subType === 'ring'));
  const isQuiver = Boolean(prof && prof.subType === 'quiver');
  const canHaveGems = prof?.capabilities?.canHaveGems ?? prof?.canHaveGems ?? !(unique && isRing);
  const baseUnique = unique
    ? (state.engine?.getUniqueBaseGemSlots?.(prof, rarity) ?? (isRing ? (white ? 1 : 0) : ([2, 0, 0, 1][rarity] ?? 1)))
    : 0;
  const enabled = !canHaveGems
    ? false
    : unique
    ? (isRing ? white : true)
    : (state.strictMode ? (!isRing && !isQuiver) : true);
  const min = !enabled
    ? 0
    : unique
    ? baseUnique
    : (state.strictMode && white ? 1 : 0);
  const max = !enabled
    ? 0
    : unique
    ? (isRing ? (white ? 1 : 0) : Math.min(4, baseUnique + 3))
    : (state.strictMode ? (white ? 4 : 3) : 4);
  const raw = unique
    ? (isRing ? (white ? 1 : 0) : Math.min(4, baseUnique + Number(d.extraGemSlots ?? 0)))
    : Number(d.potentialGemSlots ?? 0);
  const count = Math.trunc(clamp(raw, min, max));
  const canAddFusionLinks = enabled && !unique && (
    state.strictMode
      ? (white && !prof?.isOffhand && !isRing && !isQuiver && prof?.canUsePotential !== false)
      : (prof?.canUsePotential !== false)
  );
  return { unique, isRing, baseUnique, enabled, min, max, count, canAddFusionLinks };
}

function socketLinks(d, sockets, count = sockets.count) {
  if (sockets.unique) return Number(!sockets.isRing && count >= 2);
  return sockets.canAddFusionLinks ? Math.trunc(clamp(d.fusionLinks, 0, Math.floor(count / 2))) : 0;
}

function setSocketCount(d, total, sockets = socketSettings(d)) {
  const count = Math.trunc(clamp(total, sockets.min, sockets.max));
  d.potentialGemSlots = sockets.unique ? 0 : count;
  d.extraGemSlots = sockets.unique && sockets.enabled && !sockets.isRing
    ? Math.max(0, Math.min(3, count - sockets.baseUnique))
    : 0;
  d.fusionLinks = socketLinks(d, sockets, count);
}

function liveDraftItem(d) {
  if ((state.mode !== 'edit' && state.mode !== 'transform') || !d?.itemRef) return null;
  return state.bagGear.find(item =>
    Number(item.refIndex) === Number(d.itemRef.refIndex) &&
    Number(item.refVersion) === Number(d.itemRef.refVersion) &&
    String(item.itemGuid) === String(d.expectedGuid || d.itemGuid));
}

function maxRuneSlotsFor(prof) {
  if (!prof?.canHaveRunes) return 0;
  if (!state.strictMode) return 8;
  return Math.max(0, Math.min(8, Number(prof?.maxRuneSlots ?? 4)));
}

function normalizeDraftFromBagItem(item) {
  const guid = String(item.itemGuid || item.guid || '0');
  const prof = getProfile(guid);
  const rarity = clamp(item.rarity ?? 0, 0, 3);
  const hasHighRuneSlot = Array.isArray(item.runes) && item.runes.some((r) => Number(r?.slot) >= 4);
  const runeSlotCount = hasHighRuneSlot ? 8 : Math.max(maxRuneSlotsFor(prof) || 4, 4);
  const runes = Array.from({ length: runeSlotCount }, (_, i) => {
    const found = Array.isArray(item.runes) ? item.runes.find((r) => Number(r.slot) === i) : null;
    if (found) {
      return {
        slot: i,
        runeGuid: String(found.runeGuid || '0'),
        unlocked: found.unlocked !== undefined ? Boolean(found.unlocked) : ((Number(found.flags) & 2) !== 0),
        isStatic: (Number(found.flags) & 1) !== 0,
      };
    }
    return { slot: i, runeGuid: '0', unlocked: i < 2, isStatic: false };
  });
  const gems = Array.isArray(item.gems)
    ? item.gems.map((g) => {
        const gGuid = String(g.gemGuid || '0');
        const gMeta = lookupGemMeta(gGuid);
        // Build 37081 TryFromPersistent resets GemEnchantment.Level to native (dropLevel+1)/4 on reload.
        const lv = gMeta ? (state.engine?.getGemNativeLevel?.(gMeta) ?? clamp(g.level ?? 0, 0, 10)) : clamp(g.level ?? 0, 0, 10);
        return {
          gemGuid: gGuid,
          enchGuid: String(g.enchGuid || g.enchantment?.guid || '0'),
          level: lv,
          exaltStacks: clamp(g.exaltStacks ?? g.enchantment?.exaltStacks ?? 0, 0, 3),
        };
      }).filter((g) => g.gemGuid && g.gemGuid !== '0')
    : [];
  const affixes = Array.isArray(item.affixes)
    ? item.affixes.map((af) => ({
        guid: String(af.guid || '0'),
        level: clamp(af.level ?? 10, 1, 10),
        exaltStacks: clamp(af.exaltStacks ?? af.exalt ?? 0, 0, 3),
        locked: Boolean(af.locked),
      })).filter((af) => af.guid && af.guid !== '0')
    : [];
  const facet = item.facet && item.facet.guid && String(item.facet.guid) !== '0'
    ? {
        guid: String(item.facet.guid),
        level: clamp(item.facet.level ?? 1, 1, 10),
        exaltStacks: clamp(item.facet.exaltStacks ?? 0, 0, 3),
      }
    : null;
  const lv = clamp(item.level ?? 1, 1, 40);
  const draft = {
    mode: 'edit',
    itemRef: item.refIndex !== undefined ? { refIndex: item.refIndex, refVersion: item.refVersion } : null,
    itemGuid: guid,
    expectedGuid: guid,
    targetGuid: guid,
    level: lv,
    creationLevel: clamp(item.creationLevel ?? lv, 1, 40),
    seed: Number.isFinite(Number(item.seed)) ? Math.trunc(Number(item.seed)) : 0,
    count: clamp(item.count ?? 1, 1, 9999),
    rarity,
    repairDurability: true,
    customDurability: null,
    clearIncompatibleRunes: true,
    potentialGemSlots: item.potentialGemSlots ?? (rarity === 0 ? Math.max(gems.length, 2) : gems.length),
    fusionLinks: item.fusionLinks ?? 0,
    storedPotential: clamp(item.storedPotential ?? 0, 0, 999),
    extraGemSlots: clamp(item.extraGemSlots ?? 0, 0, 3),
    durability: item.durability ?? 100,
    maxDurability: item.maxDurability ?? 100,
    facet,
    affixes,
    gems,
    runes,
    _equipped: Boolean(item.equipped),
    _meta: { iconIndex: item.iconIndex ?? prof?.iconIndex },
  };
  const sockets = socketSettings(draft, prof);
  setSocketCount(draft, sockets.count, sockets);
  return draft;
}

function createDraftFromCatalogItem(item, mode = 'grant_and_forge', replaceSource = null) {
  const guid = String(item.guid || item.itemGuid || '0');
  const prof = getProfile(guid);
  const maxSafe = prof?.maxSafeForcedRarity ?? 2;
  const defaultRarity = prof?.isUnique ? (prof.uniqueRarity ?? 3) : clamp(maxSafe, 0, 2);
  const upgradeable = state.engine?.isItemUpgradeable ? state.engine.isItemUpgradeable(prof) : true;
  const normalMax = Number(prof?.capabilities?.normalMaxLevel ?? state.rules?.meta?.normalMaxItemLevel ?? 34);
  const defaultLv = upgradeable ? clamp(normalMax, 1, 34) : clamp(Number(prof?.dropLevel ?? 1), 1, 34);
  const draft = {
    mode,
    itemRef: replaceSource && replaceSource.refIndex !== undefined
      ? { refIndex: replaceSource.refIndex, refVersion: replaceSource.refVersion }
      : null,
    itemGuid: guid,
    expectedGuid: replaceSource ? String(replaceSource.itemGuid || replaceSource.guid || guid) : guid,
    targetGuid: guid,
    level: replaceSource ? clamp(replaceSource.level ?? defaultLv, 1, 40) : defaultLv,
    creationLevel: replaceSource ? clamp(replaceSource.creationLevel ?? replaceSource.level ?? defaultLv, 1, 40) : defaultLv,
    seed: replaceSource && Number.isFinite(Number(replaceSource.seed)) ? Math.trunc(Number(replaceSource.seed)) : 0,
    count: 1,
    rarity: defaultRarity,
    repairDurability: true,
    customDurability: null,
    clearIncompatibleRunes: true,
    fusionLinks: defaultRarity === 0 && !prof?.isOffhand ? 2 : 0,
    storedPotential: 0,
    extraGemSlots: 0,
    durability: prof?.durability ?? 100,
    maxDurability: prof?.durability ?? 100,
    facet: null,
    affixes: (prof?.innateAffixes || []).map(g => ({ guid: g, level: 10, exaltStacks: 0 })),
    gems: [],
    runes: Array.from({ length: maxRuneSlotsFor(prof) || 4 }, (_, i) => ({
      slot: i,
      runeGuid: '0',
      unlocked: true,
      isStatic: false,
    })),
    _equipped: Boolean(replaceSource?.equipped),
    _meta: { iconIndex: item.iconIndex ?? prof?.iconIndex },
  };
  const sockets = socketSettings(draft, prof);
  setSocketCount(draft, sockets.unique ? sockets.baseUnique : (defaultRarity === 0 ? 4 : Math.min(1, sockets.max)), sockets);
  return draft;
}

function cloneDraft(d) {
  return d ? JSON.parse(JSON.stringify(d)) : null;
}

function computeBudget(draft) {
  const rarity = Number(draft?.rarity ?? 0);
  if (state.engine && typeof state.engine.getSlotBudget === 'function') {
    const b = state.engine.getSlotBudget(draft, { strict: state.strictMode });
    if (b) {
      if (b.isUnique) {
        return { isWhite: false, regularUsed: b.usedBudget, regularMax: b.maxAffixes,
          gemSlots: b.gemSlots, plaguedUsed: 0, plaguedMax: 0 };
      }
      if (rarity === 0 && b.canHaveSockets) {
        return {
          isWhite: true,
          regularUsed: Number(b.gemSlots ?? draft.potentialGemSlots ?? 0),
          regularMax: Number(b.maxGemSlots ?? 4),
          gemSlots: Number(b.gemSlots ?? draft.potentialGemSlots ?? 0),
          plaguedUsed: Number(b.usedPurple ?? 0),
          plaguedMax: 0,
        };
      }
      return {
        isWhite: false,
        regularUsed: Number(b.usedBudget ?? b.usedNonPurple ?? 0),
        regularMax: rarity === 0 ? 4 : Math.max(Number(b.maxNonPurple ?? 4), 1),
        gemSlots: Number(b.gemSlots ?? draft.potentialGemSlots ?? 0),
        plaguedUsed: Number(b.usedPurple ?? 0),
        plaguedMax: rarity === 2 ? 2 : 0,
      };
    }
  }
  const affixes = draft?.affixes || [];
  let nonPurple = 0;
  let purple = 0;
  for (const af of affixes) {
    const meta = lookupAffixMeta(af.guid);
    const tp = Number(meta?.enchType ?? meta?.type ?? 0);
    if (tp === 1 || tp === 2) purple++;
    else nonPurple++;
  }
  const gemSlots = draft ? socketSettings(draft).count : 0;
  if (rarity === 0) {
    return {
      isWhite: true,
      regularUsed: gemSlots,
      regularMax: 4,
      gemSlots,
      plaguedUsed: purple,
      plaguedMax: 0,
    };
  }
  return {
    isWhite: false,
    regularUsed: nonPurple + gemSlots,
    regularMax: 4,
    gemSlots,
    plaguedUsed: purple,
    plaguedMax: rarity === 2 ? 2 : 0,
  };
}

function lookupAffixMeta(guid) {
  const g = String(guid || '0');
  if (state.rules?.affixes && state.rules.affixes[g]) return state.rules.affixes[g];
  if (state.rules?.enchantments && state.rules.enchantments[g]) return state.rules.enchantments[g];
  return api.affixesByGuid.get(g) || null;
}

function lookupRuneMeta(guid) {
  const g = String(guid || '0');
  if (!g || g === '0') return null;
  if (state.rules?.runes && !Array.isArray(state.rules.runes) && state.rules.runes[g]) return state.rules.runes[g];
  if (Array.isArray(state.rules?.runes)) {
    const found = state.rules.runes.find((r) => String(r.guid) === g);
    if (found) return found;
  }
  return api.itemsByGuid.get(g) || null;
}

function lookupGemMeta(guid) {
  const g = String(guid || '0');
  if (!g || g === '0') return null;
  if (state.rules?.gems && !Array.isArray(state.rules.gems) && state.rules.gems[g]) return state.rules.gems[g];
  if (Array.isArray(state.rules?.gems)) {
    const found = state.rules.gems.find((gm) => String(gm.guid) === g);
    if (found) return found;
  }
  return api.itemsByGuid.get(g) || null;
}

function formatAffix(affixMetaOrEntry, level, exaltStacks, itemGuid) {
  const meta = affixMetaOrEntry?.guid ? (lookupAffixMeta(affixMetaOrEntry.guid) || affixMetaOrEntry) : affixMetaOrEntry;
  if (!meta) return '';
  if (state.engine && typeof state.engine.formatAffixText === 'function') {
    try {
      const txt = state.engine.formatAffixText(meta, level, exaltStacks, getLang(), itemGuid);
      if (txt) return txt;
    } catch {
      // fall through
    }
  }
  return pickLocalized(meta, 'descZh', 'descEn', pickLocalized(meta, 'nameZh', 'nameEn', meta.key || String(meta.guid || '')));
}

// Keep localized data in text nodes, including the highlighted pieces.
function effectText(meta, text, detail = false) {
  const lang = getLang() === 'en' ? 'En' : 'Zh';
  const status = meta?.['keyword' + lang];
  const stats = detail ? meta?.['detailStats' + lang] || [] : [];
  if (detail && status) text = status + t('：', ': ') + text;
  const parts = [];
  let start = 0;
  for (let i = 0; i < text.length;) {
    const keyword = status && text.startsWith(status, i);
    const stat = stats.find(s => s && text.startsWith(s, i));
    const token = keyword ? status : stat || (/[\d+\-]/.test(text[i])
      && text.slice(i).match(/^[+\-]?\d+(?:\.\d+)?[%％]?/)?.[0]);
    if (!token) { ++i; continue; }
    if (start < i) parts.push(text.slice(start, i));
    parts.push(el('span', {
      className: keyword ? 'tt-effect-status' : stat ? 'tt-effect-stat' : 'tt-effect-value',
      textContent: token,
    }));
    i += token.length;
    start = i;
  }
  if (start < text.length) parts.push(text.slice(start));
  return el(detail ? 'small' : 'div', { className: detail ? 'tt-effect-detail' : 'tt-affix-text' }, parts);
}

function validateCurrentDraft() {
  if (!state.draft) return { ok: true, errors: [], warnings: [], heroBudget: null };
  const heroBudget = state.engine?.calculateHeroModifierBudget?.(state.snapshot, state.draft, state.baselineDraft) || null;
  const isEquippedWeaponTransform = Boolean(
    state.mode === 'transform' &&
    state.transformSourceItem?.equipped &&
    Number(resolveBagItemCat(state.transformSourceItem)) <= 1
  );
  if (state.engine && typeof state.engine.validateDraft === 'function') {
    try {
      const res = state.engine.validateDraft(state.draft, {
        strict: state.strictMode,
        original: state.baselineDraft,
        heroActiveMods: heroBudget?.projected ?? Number(state.snapshot?.heroActiveModifierCount ?? 0),
        heroPassiveRunes: heroBudget?.passiveProjected ?? Number(state.snapshot?.heroPassiveRuneModCount ?? 0),
        isEquippedWeaponTransform,
      });
      const errors = Array.isArray(res?.hardErrors)
        ? res.hardErrors
        : (Array.isArray(res?.errors) ? res.errors : []);
      const warnings = Array.isArray(res?.ruleWarnings)
        ? res.ruleWarnings
        : (Array.isArray(res?.warnings) ? res.warnings : []);
      return { ok: Boolean(res?.valid ?? errors.length === 0), errors, warnings, heroBudget };
    } catch (err) {
      return { ok: false, errors: [String(err?.message || err)], warnings: [], heroBudget };
    }
  }
  return { ok: true, errors: [], warnings: [], heroBudget };
}

function normalizeIssueText(issue) {
  if (typeof issue === 'string') return issue;
  if (!issue || typeof issue !== 'object') return String(issue);
  return getLang() === 'en'
    ? (issue.msgEn || issue.messageEn || issue.en || issue.reasonEn || issue.message || issue.code || '')
    : (issue.msgZh || issue.messageZh || issue.zh || issue.reasonZh || issue.message || issue.code || '');
}

function joinReasons(entry) {
  if (!entry) return '';
  const list = getLang() === 'en' ? entry.reasonsEn : entry.reasonsZh;
  if (Array.isArray(list) && list.length) return list.join(' · ');
  return normalizeIssueText(entry.reason || entry.reasonZh || entry.reasonEn || '');
}

// ==================== TEXTURE BINDING ====================
function applyStaticSprites() {
  const logo = $('forgeLogoImg');
  if (logo) logo.src = sUrl('LogoHorizontal');
  const div = $('forgeHeaderDivider');
  if (div) div.style.backgroundImage = `url("${sUrl('DividerWicked')}")`;
  const ttDiv = $('ttDividerTop');
  if (ttDiv) ttDiv.style.backgroundImage = `url("${sUrl('DividerInventory')}")`;
  const budDiv = $('ttBudgetDivider');
  if (budDiv) budDiv.style.backgroundImage = `url("${sUrl('WeightBarDivider')}")`;
  const runeTop = $('ttRuneOrnamentTop');
  if (runeTop) runeTop.style.backgroundImage = `url("${sUrl('RuneOrnamentTop')}")`;
  for (const img of document.querySelectorAll('[data-sprite]')) {
    const name = img.getAttribute('data-sprite');
    if (name) img.src = sUrl(name);
  }
}

function applyStaticLang() {
  const lang = getLang();
  document.documentElement.lang = lang === 'en' ? 'en' : 'zh-CN';
  $('btnForgeLang').textContent = lang === 'en' ? '中文' : 'EN';
  $('forgeFreewareStrip').textContent = lang === 'en' ? FREEWARE_BANNER_EN : FREEWARE_BANNER_ZH;
  $('forgeFooterStamp').textContent = lang === 'en' ? FOOTER_STAMP_EN : FOOTER_STAMP_ZH;
  for (const node of document.querySelectorAll('[data-f-i18n]')) {
    const pair = I18N[node.dataset.fI18n];
    if (pair) node.textContent = lang === 'en' ? pair[1] : pair[0];
  }
  for (const node of document.querySelectorAll('[data-f-ph]')) {
    const pair = PH_I18N[node.dataset.fPh];
    if (pair) node.placeholder = lang === 'en' ? pair[1] : pair[0];
  }
  syncSfxButton();
  renderAll();
}

function syncSfxButton() {
  const btn = $('btnForgeSfx');
  if (!btn) return;
  const on = window.NrfwSfx ? window.NrfwSfx.isEnabled() : true;
  btn.setAttribute('aria-pressed', on ? 'true' : 'false');
  const lbl = soundToggleLabel(on);
  btn.title = lbl;
  btn.setAttribute('aria-label', lbl);
}

// ==================== CONNECTION STATUS ====================
function renderConnectionPill() {
  const pill = $('forgeConnPill');
  const txt = $('forgeConnText');
  const demo = $('forgeDemoBadge');
  if (!pill || !txt) return;
  const st = api.connectionState;
  pill.className = `conn-pill conn-${st}`;
  const isDemo = Boolean(api.info?.demoMode || api.lastSnapshot?.demoMode);
  if (demo) demo.hidden = !isDemo;
  if (st === 'sse' || st === 'polling') {
    const inWorld = Boolean(api.lastSnapshot?.inWorld);
    txt.textContent = inWorld ? t('已连接 · 世界中', 'Connected · In World') : t('已连接 · 待入世界', 'Connected · Menu');
  } else if (st === 'auth') {
    txt.textContent = t('需要 PIN 验证', 'PIN Required');
  } else if (st === 'offline') {
    txt.textContent = t('离线预览模式', 'Offline Preview');
  } else {
    txt.textContent = t('连接中…', 'Connecting…');
  }
}

// ==================== BAG & CATALOG FILTERING ====================
function forgeableCategory(cat, guid) {
  // Farming tools share the catalog category but have no enchantment pool.
  return GEAR_CATS.has(cat) || (cat === TOOL_CAT && state.rules?.items?.[guid]?.cat === 'tool');
}

function rebuildBagGearList() {
  const raw = Array.isArray(api.lastSnapshot?.bagItems) ? api.lastSnapshot.bagItems : [];
  state.bagGear = raw.filter((it) => {
    return forgeableCategory(resolveBagItemCat(it), it.itemGuid);
  });
}

function rebuildCatalogGearList() {
  const list = [];
  for (const it of api.items) {
    const cat = catToNumber(it?.cat);
    if (!forgeableCategory(cat, it.guid)) continue;
    list.push(it);
  }
  state.catalogGear = list;
}

function matchesCatalogSubFilter(item, prof, catFilter, subFilter) {
  if (subFilter === 'all') return true;
  const wt = Number(prof?.weaponType ?? item?.weaponType ?? -1);
  const ht = Number(prof?.handType ?? item?.handType ?? -1);
  const st = Number(prof?.shieldType ?? item?.shieldType ?? 0);
  const qt = Number(prof?.quiverType ?? item?.quiverType ?? 0);
  const mt = Number(prof?.materialType ?? item?.materialType ?? 0);

  if (catFilter === 'weapon') {
    if (subFilter === '1h') return ht === 1 && wt !== 13;
    if (subFilter === '2h') return ht === 2 && wt !== 14 && wt !== 22 && wt !== 30;
    if (subFilter === 'dual') return wt === 22 || wt === 30;
    if (subFilter === 'bow') return wt === 10 || wt === 23 || wt === 26 || wt === 40;
    if (subFilter === 'staff') return wt === 14;
    if (subFilter === 'wand') return wt === 13;
  } else if (catFilter === 'offhand') {
    if (subFilter === 'shield') return st > 0 || Number(item?.cat) === 1;
    if (subFilter === 'quiver') return qt > 0;
    if (subFilter === 'tome') return wt === 38;
    if (subFilter === 'pipe') return wt === 39;
    if (subFilter === 'orb') return wt === 32;
    if (subFilter === 'bowgun') return wt === 40;
  } else if (['helm', 'body', 'gloves', 'pants'].includes(catFilter)) {
    return String(mt) === String(subFilter);
  }
  return true;
}

function itemMatchesCatTab(item, prof, catFilter) {
  if (catFilter === 'all') return true;
  const cat = catToNumber(item?.cat ?? prof?.cat);
  const isOff = Boolean(prof?.isOffhand) || cat === 1;
  switch (catFilter) {
    case 'weapon': return cat === 0 && !isOff;
    case 'offhand': return isOff || cat === 1;
    case 'helm': return cat === 2;
    case 'body': return cat === 3;
    case 'gloves': return cat === 4;
    case 'pants': return cat === 5;
    case 'ring': return cat === 6;
    case 'tool': return cat === TOOL_CAT;
    default: return true;
  }
}

// ==================== LEFT PANEL RENDERING ====================
function resolveBagItemCat(it) {
  return catToNumber(it?.cat ?? api.itemsByGuid.get(String(it?.itemGuid))?.cat ?? getProfile(it?.itemGuid)?.cat);
}

function findEquippedItem(groupKey, def) {
  const equipped = state.bagGear.filter((it) => it.equipped);
  if (!equipped.length) return null;

  // 1) Exact game equipSlotIndex match (matches kLoadoutCoreEquipSlots)
  if (Number.isInteger(def.equipSlotIndex) && def.equipSlotIndex >= 0) {
    const bySlot = equipped.find((it) => Number(it.equipSlotIndex) === def.equipSlotIndex);
    if (bySlot) return bySlot;
  }

  // 2) Fallback by item category only for entries without valid equipSlotIndex
  const unslotted = equipped.filter((it) => {
    const es = Number(it.equipSlotIndex);
    return !Number.isInteger(es) || es < 0;
  });
  if (!unslotted.length) return null;

  if (groupKey === 'armor') {
    return unslotted.find((it) => def.cats.includes(resolveBagItemCat(it))) || null;
  }
  if (groupKey === 'rings') {
    const rings = unslotted.filter((it) => resolveBagItemCat(it) === 6);
    return rings[def.slot] || null;
  }
  if (groupKey === 'mainhand') {
    const mh = unslotted.filter((it) => {
      if (resolveBagItemCat(it) !== 0) return false;
      const p = getProfile(it.itemGuid);
      return !p?.isOffhand;
    });
    return mh[def.slot] || null;
  }
  if (groupKey === 'offhand') {
    const oh = unslotted.filter((it) => {
      const cat = resolveBagItemCat(it);
      if (cat === 1) return true;
      if (cat !== 0) return false;
      const p = getProfile(it.itemGuid);
      return Boolean(p?.isOffhand);
    });
    return oh[def.slot] || null;
  }
  return null;
}

function renderPaperdoll() {
  const frameUrl = `url("${sUrl('EquipSlotFrame')}")`;
  const selUrl = `url("${sUrl('SlotSelectedFrame')}")`;
  const mount = (containerId, groupKey, defs) => {
    const box = $(containerId);
    if (!box) return;
    clearEl(box);
    for (const def of defs) {
      const it = findEquippedItem(groupKey, def);
      const isSelected = Boolean(
        it && state.mode === 'edit' && state.draft?.itemRef &&
        it.refIndex === state.draft.itemRef.refIndex &&
        it.refVersion === state.draft.itemRef.refVersion
      );
      const prof = it ? getProfile(it.itemGuid) : null;
      const dispName = it ? itemDisplayName(prof || it, String(it.itemGuid || '')) : t(def.label, def.en);
      const btn = el('button', {
        type: 'button',
        className: `pd-slot${isSelected ? ' is-selected' : ''}`,
        style: { backgroundImage: frameUrl },
        title: dispName,
        'aria-label': dispName,
        dataset: { sfx: 'tap' },
        onClick: () => {
          if (it) {
            selectBagItem(it);
          } else {
            showToast(t(`${def.label} 槽位当前为空，可从背包选择或切换至「全新锻造」`, `${def.en} slot is empty`), 'info');
          }
        },
      });
      if (it) {
        const rarity = clamp(it.rarity ?? 0, 0, 3);
        btn.appendChild(el('div', {
          className: 'pd-slot-wash',
          style: { backgroundImage: `url("${sUrl(RARITY_SLOT_BG[rarity])}")` },
        }));
        const iconUrl = resolveItemIcon(it.itemGuid, it.iconIndex);
        if (iconUrl) {
          btn.appendChild(el('img', { className: 'pd-slot-icon', src: iconUrl, alt: '' }));
        }
        btn.appendChild(el('span', { className: 'pd-slot-lv', textContent: String(it.level ?? 1) }));
      } else {
        btn.appendChild(el('img', {
          className: 'pd-slot-silhouette',
          src: sUrl(def.silhouette),
          alt: '',
        }));
      }
      if (isSelected) {
        btn.appendChild(el('div', { className: 'pd-slot-sel', style: { backgroundImage: selUrl } }));
      }
      box.appendChild(btn);
    }
  };

  mount('pdMainhandSlots', 'mainhand', PAPERDOLL_DEF.mainhand);
  mount('pdOffhandSlots', 'offhand', PAPERDOLL_DEF.offhand);
  mount('pdArmorSlots', 'armor', PAPERDOLL_DEF.armor);
  mount('pdRingSlots', 'rings', PAPERDOLL_DEF.rings);
}

function renderBagGearGrid() {
  const grid = $('bagGearGrid');
  const cnt = $('bagGearCount');
  if (!grid) return;
  clearEl(grid);
  const q = state.bagSearch.trim().toLowerCase();
  const filtered = state.bagGear.filter((it) => {
    if (!q) return true;
    const p = getProfile(it.itemGuid);
    const hay = `${it.nameZh || ''} ${it.nameEn || ''} ${p?.nameZh || ''} ${p?.nameEn || ''} ${it.itemGuid || ''}`.toLowerCase();
    return hay.includes(q);
  });
  if (cnt) cnt.textContent = String(filtered.length);

  if (!filtered.length) {
    grid.appendChild(el('div', {
      className: 'gear-empty',
      textContent: state.bagGear.length
        ? t('无匹配背包装备', 'No matching gear in bag')
        : t('未读取到背包装备 · 可先连接游戏或切至「全新锻造定制」', 'No bag gear loaded · switch to Forge New to design any item'),
    }));
    return;
  }

  for (const it of filtered) {
    const rarity = clamp(it.rarity ?? 0, 0, 3);
    const isSel = state.mode === 'edit' && state.draft?.itemRef &&
      it.refIndex === state.draft.itemRef.refIndex &&
      it.refVersion === state.draft.itemRef.refVersion;
    const iconUrl = resolveItemIcon(it.itemGuid, it.iconIndex);
    const prof = getProfile(it.itemGuid);
    const tile = el('button', {
      type: 'button',
      role: 'option',
      className: `gear-tile${isSel ? ' is-selected' : ''}`,
      style: { backgroundImage: `url("${sUrl(RARITY_SLOT_BG[rarity])}")` },
      title: `${itemDisplayName(prof || it, String(it.itemGuid || ''))} · Lv.${it.level ?? 1}`,
      'aria-selected': isSel ? 'true' : 'false',
      dataset: { sfx: 'tap' },
      onClick: () => selectBagItem(it),
    });
    if (iconUrl) tile.appendChild(el('img', { className: 'gt-icon', src: iconUrl, alt: '' }));
    if (it.equipped) tile.appendChild(el('img', { className: 'gt-eq', src: sUrl('SlotEquippedBadge'), alt: '' }));
    if (Array.isArray(it.affixes) && it.affixes.some((a) => (Number(a.exaltStacks) || 0) > 0)) {
      tile.appendChild(el('img', { className: 'gt-exalt', src: sUrl('SlotExaltedIndicator'), alt: '' }));
    }
    tile.appendChild(el('span', { className: 'gt-lv', textContent: String(it.level ?? 1) }));
    grid.appendChild(tile);
  }
}

function renderCatalogFilters() {
  const catRow = $('catalogCatPills');
  if (catRow) {
    clearEl(catRow);
    for (const c of CATALOG_CATS) {
      catRow.appendChild(el('button', {
        type: 'button',
        className: 'f-chip',
        'aria-pressed': state.catalogCat === c.id ? 'true' : 'false',
        textContent: t(c.zh, c.en),
        dataset: { sfx: 'tap' },
        onClick: () => {
          state.catalogCat = c.id;
          state.catalogSub = 'all';
          state.catalogLimit = CATALOG_PAGE_SIZE;
          renderCatalogFilters();
          renderCatalogGrid();
        },
      }));
    }
  }

  const subRow = $('catalogSubPills');
  if (subRow) {
    clearEl(subRow);
    let defs = null;
    if (state.catalogCat === 'weapon') defs = WEAPON_SUB_FILTERS;
    else if (state.catalogCat === 'offhand') defs = OFFHAND_SUB_FILTERS;
    else if (['helm', 'body', 'gloves', 'pants'].includes(state.catalogCat)) defs = ARMOR_SUB_FILTERS;

    if (defs) {
      subRow.hidden = false;
      for (const s of defs) {
        subRow.appendChild(el('button', {
          type: 'button',
          className: 'f-chip',
          'aria-pressed': state.catalogSub === s.id ? 'true' : 'false',
          textContent: t(s.zh, s.en),
          dataset: { sfx: 'tap' },
          onClick: () => {
            state.catalogSub = s.id;
            state.catalogLimit = CATALOG_PAGE_SIZE;
            renderCatalogFilters();
            renderCatalogGrid();
          },
        }));
      }
    } else {
      subRow.hidden = true;
    }
  }

  const rarRow = $('catalogRarityPills');
  if (rarRow) {
    clearEl(rarRow);
    const rDefs = [
      { id: 'all', zh: '全部', en: 'All', cls: '' },
      { id: '0', zh: '普通', en: 'White', cls: '' },
      { id: '1', zh: '魔法', en: 'Blue', cls: 'is-magic' },
      { id: '2', zh: '瘟疫', en: 'Purple', cls: 'is-plague' },
      { id: '3', zh: '独特', en: 'Unique', cls: 'is-unique' },
    ];
    for (const r of rDefs) {
      rarRow.appendChild(el('button', {
        type: 'button',
        className: `f-chip ${r.cls}`,
        'aria-pressed': state.catalogRarity === r.id ? 'true' : 'false',
        textContent: t(r.zh, r.en),
        dataset: { sfx: 'tap' },
        onClick: () => {
          state.catalogRarity = r.id;
          state.catalogLimit = CATALOG_PAGE_SIZE;
          renderCatalogFilters();
          renderCatalogGrid();
        },
      }));
    }
  }

  // #35 WeaponClass & CharClass filters
  const wcSel = $('selectCatalogWeaponClass');
  if (wcSel) {
    const prev = state.catalogWeaponClass;
    clearEl(wcSel);
    wcSel.appendChild(el('option', { value: 'all', textContent: t('武器类型: 全部', 'WeaponClass: All') }));
    const wcLabels = state.rules?.meta?.weaponClassLabels || {};
    const seenWc = new Set();
    for (const it of state.catalogGear) {
      const p = getProfile(it.guid);
      const wc = Number(p?.weaponClass ?? it.weaponClass ?? 0);
      if (wc > 0) seenWc.add(wc);
    }
    for (const wc of [...seenWc].sort((a, b) => a - b)) {
      const lbl = wcLabels[String(wc)];
      wcSel.appendChild(el('option', {
        value: String(wc),
        textContent: lbl ? pickLocalized(lbl, 'zh', 'en', `#${wc}`) : `Class #${wc}`,
      }));
    }
    wcSel.value = [...wcSel.options].some(o => o.value === prev) ? prev : 'all';
  }

  const ccSel = $('selectCatalogCharClass');
  if (ccSel) {
    const prev = state.catalogCharClass;
    clearEl(ccSel);
    ccSel.appendChild(el('option', { value: 'all', textContent: t('职业流派: 全部', 'CharClass: All') }));
    const seenCc = new Set();
    for (const it of state.catalogGear) {
      const p = getProfile(it.guid);
      const cc = Number(p?.scaling?.charClass ?? p?.charClass ?? it.charClass ?? 0);
      if (cc > 0) seenCc.add(cc);
    }
    for (const cc of [...seenCc].sort((a, b) => a - b)) {
      const cls = api.classesById.get(cc);
      const lbl = cls ? pickLocalized(cls, 'nameZh', 'nameEn', `#${cc}`) : t(`职业 #${cc}`, `Class #${cc}`);
      ccSel.appendChild(el('option', { value: String(cc), textContent: lbl }));
    }
    ccSel.value = [...ccSel.options].some(o => o.value === prev) ? prev : 'all';
  }

  const txBanner = $('transformSourceBanner');
  if (txBanner) {
    if (state.mode === 'transform') {
      txBanner.hidden = false;
      const src = state.transformSourceItem;
      if (!src) {
        txBanner.className = 'transform-source-banner is-blocked';
        txBanner.textContent = t(
          '替换物品模板（非幻化，属性与重量会变化）：请先在「改造现有」中选中一件背包装备，再切回此处选择目标模板。',
          'Replace Item Template (replaces stats & weight; not transmog): select a bag item in Edit mode first, then pick a replacement here.'
        );
      } else if (src.equipped && Number(resolveBagItemCat(src)) <= 1) {
        txBanner.className = 'transform-source-banner is-blocked';
        txBanner.textContent = t(
          `⚠️ 「${itemDisplayName(src)}」当前已装备！请先卸下武器至背包再替换模板（防止动作与模型异常 #23）。`,
          `⚠️ "${itemDisplayName(src)}" is currently equipped! Unequip weapon first before replacing template (#23).`
        );
      } else {
        txBanner.className = 'transform-source-banner';
        txBanner.textContent = t(
          `替换物品模板（非幻化，属性与重量会变化）· 当前源物品：「${itemDisplayName(src)}」Lv.${src.level ?? 1}`,
          `Replace Item Template (replaces stats & weight; not transmog) · Source: "${itemDisplayName(src)}" Lv.${src.level ?? 1}`
        );
      }
    } else {
      txBanner.hidden = true;
    }
  }
}

function renderCatalogGrid() {
  const grid = $('catalogGearGrid');
  const cnt = $('catalogGearCount');
  const moreBtn = $('btnCatalogMore');
  if (!grid) return;
  clearEl(grid);
  const q = state.catalogSearch.trim().toLowerCase();
  const filtered = state.catalogGear.filter((it) => {
    const prof = getProfile(it.guid);
    if (!itemMatchesCatTab(it, prof, state.catalogCat)) return false;
    if (!matchesCatalogSubFilter(it, prof, state.catalogCat, state.catalogSub)) return false;
    if (state.catalogRarity !== 'all') {
      const want = Number(state.catalogRarity);
      const isU = Boolean(prof?.isUnique ?? it.isUnique);
      if (isU ? want !== (prof?.uniqueRarity ?? 3) : want > (prof?.maxSafeForcedRarity ?? 2)) return false;
    }
    if (state.catalogWeaponClass !== 'all') {
      const wc = Number(prof?.weaponClass ?? it.weaponClass ?? 0);
      if (String(wc) !== state.catalogWeaponClass) return false;
    }
    if (state.catalogCharClass !== 'all') {
      const cc = Number(prof?.scaling?.charClass ?? prof?.charClass ?? it.charClass ?? 0);
      if (String(cc) !== state.catalogCharClass) return false;
    }
    if (!q) return true;
    const hay = `${it.nameZh || ''} ${it.nameEn || ''} ${it.key || ''} ${prof?.nameZh || ''} ${prof?.nameEn || ''} ${it.subTag || ''}`.toLowerCase();
    return hay.includes(q);
  });

  if (cnt) cnt.textContent = String(filtered.length);
  const slice = filtered.slice(0, state.catalogLimit);
  if (moreBtn) moreBtn.hidden = filtered.length <= state.catalogLimit;

  if (!slice.length) {
    grid.appendChild(el('div', {
      className: 'gear-empty',
      textContent: state.catalogGear.length
        ? t('无匹配图鉴装备', 'No matching catalog items')
        : t('正在加载装备图鉴…', 'Loading item catalog…'),
    }));
    return;
  }

  for (const it of slice) {
    const prof = getProfile(it.guid);
    const isU = Boolean(prof?.isUnique ?? it.isUnique);
    const bgRarity = isU ? (prof?.uniqueRarity ?? 3) : clamp(prof?.maxSafeForcedRarity ?? 0, 0, 2);
    const isSel = state.mode === 'new' && state.draft?.itemGuid === String(it.guid);
    const iconUrl = resolveItemIcon(it.guid, it.iconIndex);
    const tile = el('button', {
      type: 'button',
      role: 'option',
      className: `gear-tile${isSel ? ' is-selected' : ''}`,
      style: { backgroundImage: `url("${sUrl(RARITY_SLOT_BG[bgRarity])}")` },
      title: itemDisplayName(it),
      'aria-selected': isSel ? 'true' : 'false',
      dataset: { sfx: 'tap' },
      onClick: () => selectCatalogItem(it),
    });
    if (iconUrl) tile.appendChild(el('img', { className: 'gt-icon', src: iconUrl, alt: '' }));
    if (isU) tile.appendChild(el('span', { className: 'gt-lv', style: { color: '#f4cc78' }, textContent: 'U' }));
    grid.appendChild(tile);
  }
}

// ==================== CENTER HERO: IN-GAME TOOLTIP CARD ====================
function buildSubtitleText(prof, draft) {
  if (!prof) return itemCatName(draft?.cat ?? 0);
  const parts = [];
  const sub = (prof.weaponClass && (getLang() === 'en' ? prof.weaponClassEn : prof.weaponClassZh)) || itemCatName(prof.cat);
  if (sub) parts.push(sub);
  const mat = armorMaterialName(prof.materialType);
  if (mat) parts.push(mat);
  if (prof.handType === 2) parts.push(t('双手', '2H'));
  else if (prof.handType === 1) parts.push(t('单手', '1H'));
  if (prof.cat <= 1 && prof.damageSchool && Number(prof.damageSchool) !== 0) {
    const ds = damageSchoolInfo(prof.damageSchool);
    parts.push(t(ds.zh, ds.en));
  }
  return parts.join(' · ') || itemCatName(prof.cat);
}

function renderTooltipCard() {
  const card = $('tooltipCard');
  if (!card) return;
  const draft = state.draft;
  if (!draft) {
    card.className = 'nr-tooltip rarity-0';
    $('ttLayerPanel').style.backgroundImage = `url("${sUrl(RARITY_PANEL_SPRITE[0])}")`;
    $('ttLayerTop').style.backgroundImage = `url("${sUrl(RARITY_TOP_SPRITE[0])}")`;
    $('ttLayerFog').style.backgroundImage = '';
    $('ttLayerVeins').style.backgroundImage = '';
    $('ttLayerFrame').style.backgroundImage = '';
    $('ttRarityTag').textContent = t('装备检视', 'INSPECT');
    $('ttModeTag').hidden = true;
    $('ttLevelBadge').textContent = 'Lv. —';
    $('ttItemName').textContent = t('请从左侧选择一件装备', 'Select a piece of gear');
    $('ttItemSub').textContent = t('支持改造现有装备或全新锻造定制', 'Edit owned gear or forge any item from the catalog');
    $('ttItemIcon').removeAttribute('src');
    $('ttExaltCrest').hidden = true;
    clearEl($('ttPrimaryStats'));
    clearEl($('ttSecondaryStats'));
    $('ttReqRow').hidden = true;
    $('ttRuneSection').hidden = true;
    $('ttGemSection').hidden = true;
    $('ttFacetSlot').hidden = true;
    clearEl($('ttAffixList'));
    $('ttSetSection').hidden = true;
    $('ttDurabilityText').textContent = '—';
    $('ttGuidShort').textContent = 'GUID —';
    return;
  }

  const prof = getProfile(draft.itemGuid);
  const rarity = clamp(draft.rarity ?? 0, 0, 3);
  const hasAnyExalt =
    (draft.affixes || []).some((a) => (Number(a.exaltStacks) || 0) > 0) ||
    (draft.gems || []).some((g) => (Number(g.exaltStacks) || 0) > 0) ||
    Boolean(draft.facet && (Number(draft.facet.exaltStacks) || 0) > 0);

  card.className = `nr-tooltip rarity-${rarity}${hasAnyExalt ? ' has-exalt' : ''}`;
  $('ttLayerPanel').style.backgroundImage = `url("${sUrl(RARITY_PANEL_SPRITE[rarity])}")`;
  $('ttLayerTop').style.backgroundImage = `url("${sUrl(RARITY_TOP_SPRITE[rarity])}")`;
  $('ttLayerFog').style.backgroundImage = rarity === 1 ? `url("${sUrl('TooltipFogMagical')}")` : '';
  $('ttLayerVeins').style.backgroundImage = rarity === 2 ? `url("${sUrl('TooltipVeinsPlagued')}")` : '';
  $('ttLayerFrame').style.backgroundImage = rarity === 3
    ? `url("${sUrl('TooltipExceptionalUnique')}")`
    : (hasAnyExalt ? `url("${sUrl('TooltipExceptionalFrame')}")` : '');

  $('ttRarityTag').textContent = forgeRarityLabel(rarity);
  $('ttModeTag').hidden = false;
  $('ttModeTag').textContent = state.mode === 'edit'
    ? t('改造中', 'EDITING')
    : state.mode === 'transform'
    ? t('替换模板', 'REPLACE')
    : t('新锻造', 'NEW FORGE');
  const showLvBadge = state.engine?.showLevelDiamond ? state.engine.showLevelDiamond(prof) : true;
  $('ttLevelBadge').hidden = !showLvBadge;
  $('ttLevelBadge').textContent = `Lv. ${draft.level}`;
  $('ttItemName').textContent = itemDisplayName(prof || state.sourceItem, draft.itemGuid);
  $('ttItemSub').textContent = buildSubtitleText(prof, draft);

  $('ttIconWash').style.backgroundImage = `url("${sUrl(RARITY_SLOT_BG[rarity])}")`;
  const iconUrl = resolveItemIcon(draft.itemGuid, draft._meta?.iconIndex ?? prof?.iconIndex);
  if (iconUrl) $('ttItemIcon').src = iconUrl;
  else $('ttItemIcon').removeAttribute('src');

  const exaltCrest = $('ttExaltCrest');
  if (hasAnyExalt) {
    exaltCrest.src = sUrl('ExaltedTierCrest');
    exaltCrest.hidden = false;
  } else {
    exaltCrest.hidden = true;
  }

  renderTooltipStats(prof, draft);
  renderTooltipRunes(prof, draft);
  renderTooltipGems(prof, draft);
  renderTooltipAffixes(prof, draft);
  renderTooltipSetBonus(prof);

  const flavorEl = $('ttFlavorText');
  if (flavorEl) {
    const fl = pickLocalized(prof, 'descZh', 'descEn', '');
    flavorEl.hidden = !fl;
    flavorEl.textContent = fl;
  }

  const dur = durabilityText(prof, draft);
  $('ttDurabilityText').textContent = dur ? t('耐久 ', 'Dur ') + dur : '';
  const gStr = String(draft.itemGuid || '0');
  $('ttGuidShort').textContent = `GUID ${gStr.length > 10 ? gStr.slice(0, 6) + '…' + gStr.slice(-4) : gStr}`;
}

function durabilityText(prof, draft) {
  const live = liveDraftItem(draft);
  if (live?.hasDurability === false) return '';
  const max = live?.maxDurability || prof?.durability || draft.maxDurability;
  if (!max) return '';
  // Repair is only a pending action. The preview still shows the actual condition.
  return live?.durability != null ? live.durability + '/' + max : String(max);
}

function renderTooltipStats(prof, draft) {
  const prim = $('ttPrimaryStats');
  const sec = $('ttSecondaryStats');
  const req = $('ttReqRow');
  clearEl(prim);
  clearEl(sec);
  clearEl(req);

  const bs = prof?.baseStats || prof?.stats || null;
  const cat = Number(prof?.cat ?? 0);
  const ds = damageSchoolInfo(prof?.damageSchool ?? 9);

  if (bs) {
    const dmg = (prof?.damageBase > 0 && state.engine && typeof state.engine.getWeaponDamageAtLevel === 'function')
      ? state.engine.getWeaponDamageAtLevel(prof, draft.level)
      : (bs.damage ?? bs.attack);
    if (dmg != null && Number(dmg) > 0) {
      prim.appendChild(el('div', { className: 'tt-pstat' }, [
        el('img', { src: sUrl('StatDamage'), alt: '' }),
        el('span', { className: 'tt-pstat-val', textContent: String(Math.round(Number(dmg))) }),
        el('img', { src: sUrl(ds.dmgSprite), alt: '', style: { width: '16px', height: '16px', opacity: '0.85' } }),
      ]));
    }
    const arm = prof.armorGrowth != null ? prof.armorStart + prof.armorGrowth * draft.level : bs.armor;
    if (arm != null && Number(arm) > 0) {
      prim.appendChild(el('div', { className: 'tt-pstat' }, [
        el('img', { src: sUrl('StatArmor'), alt: '' }),
        el('span', { className: 'tt-pstat-val', textContent: String(Math.round(Number(arm))) }),
        el('span', { className: 'tt-pstat-lbl', textContent: t('护甲', 'Armor') }),
      ]));
    }
    const addSec = (sprite, val, lbl) => {
      if (val == null || val === 0 || val === '') return;
      sec.appendChild(el('span', { className: 'tt-sstat' }, [
        el('img', { src: sUrl(sprite), alt: '' }),
        el('span', { textContent: lbl }),
        el('strong', { textContent: String(val) }),
      ]));
    };
    const showWt = state.engine?.showWeight ? state.engine.showWeight(prof) : (cat !== TOOL_CAT);
    const reqLv = state.engine?.getRequiredLevel ? state.engine.getRequiredLevel(prof, draft) : (state.rules?.meta?.requiredLevels?.[draft.level - 1] || 0);
    addSec('StatPoiseDamage', bs.poiseDamage ? Math.round(bs.poiseDamage) : null, t('韧性伤害', 'Poise Dmg'));
    addSec('StatPoiseDefense', bs.poiseDefense ? Math.round(bs.poiseDefense) : null, t('韧性防御', 'Poise'));
    if (showWt && bs.weight != null) addSec('StatWeight', Number(bs.weight).toFixed(1), t('重量', 'Wt'));
    addSec('StatFocusGain', bs.focusGain ? `+${Math.round(bs.focusGain)}` : null, t('专注获取', 'Focus'));
    addSec('StatStaminaCost', bs.staminaCost ? Math.round(bs.staminaCost) : null, t('耐力消耗', 'Stam'));
    addSec('StatDurability', durabilityText(prof, draft), t('耐久', 'Dur'));
    if (reqLv > 0) addSec('PipDiamondOn', reqLv, t('需要等级', 'Req. level'));
    if (bs.fireResist) addSec('ResistFire', `${Math.round(bs.fireResist)}%`, t('火抗', 'Fire'));
    if (bs.coldResist) addSec('ResistCold', `${Math.round(bs.coldResist)}%`, t('冰抗', 'Cold'));
    if (bs.lightningResist) addSec('ResistLightning', `${Math.round(bs.lightningResist)}%`, t('雷抗', 'Light'));
    if (bs.plagueResist) addSec('ResistPlague', `${Math.round(bs.plagueResist)}%`, t('疫抗', 'Plague'));
  } else {
    prim.appendChild(el('div', { className: 'tt-pstat' }, [
      el('img', { src: sUrl(cat >= 2 && cat <= 5 ? 'StatArmor' : cat === 6 ? 'SlotSilhouetteRing' : 'StatDamage'), alt: '' }),
      el('span', { className: 'tt-pstat-lbl', textContent: `${itemCatName(cat)} · Lv.${draft.level}` }),
    ]));
    sec.appendChild(el('span', { className: 'tt-sstat' }, [
      el('img', { src: sUrl('StatDurability'), alt: '' }),
      el('span', { textContent: t('耐久', 'Dur') }),
      el('strong', { textContent: durabilityText(prof, draft) }),
    ]));
  }

  const reqs = prof?.requirements || bs?.requirements || null;
  if (reqs && (reqs.str || reqs.dex || reqs.int || reqs.fth)) {
    req.hidden = false;
    for (const [k, sp, lbl] of [
      ['str', 'StatStrength', 'STR'],
      ['dex', 'StatDexterity', 'DEX'],
      ['int', 'StatIntelligence', 'INT'],
      ['fth', 'StatFaith', 'FTH'],
    ]) {
      if (reqs[k] > 0) {
        req.appendChild(el('span', { className: 'tt-req-chip' }, [
          el('img', { src: sUrl(sp), alt: '' }),
          el('span', { textContent: `${lbl} ${reqs[k]}` }),
        ]));
      }
    }
  } else {
    req.hidden = true;
  }
}

function renderTooltipRunes(prof, draft) {
  const sec = $('ttRuneSection');
  const strip = $('ttRuneStrip');
  const notice = $('ttRuneNoCompat');
  if (!sec || !strip) return;

  const canHaveRunes = prof?.canHaveRunes !== undefined
    ? Boolean(prof.canHaveRunes)
    : (Number(prof?.cat ?? 0) === 0 || Number(prof?.cat ?? 0) === 1);

  // Strictly hide Rune strip for Armor / Clothing / Rings!
  if (!canHaveRunes) {
    sec.hidden = true;
    return;
  }
  sec.hidden = false;
  clearEl(strip);

  const isBowgun = Number(prof?.weaponClass) === 37 || Number(prof?.weaponType) === 40;
  if (isBowgun) {
    notice.hidden = false;
    notice.textContent = t('弩机在游戏数据中无兼容符文', 'Bowgun has 0 compatible runes in Open Beta data');
    strip.hidden = true;
    return;
  }
  notice.hidden = true;
  strip.hidden = false;

  const runes = Array.isArray(draft.runes) ? draft.runes : [];
  const slotCount = Math.max(maxRuneSlotsFor(prof) || 4, runes.length > 4 ? 8 : 4);
  if (state.runeSlotTarget >= slotCount) state.runeSlotTarget = 0;
  for (let i = 0; i < slotCount; i++) {
    const slotObj = runes[i] || { slot: i, runeGuid: '0', unlocked: true, isStatic: false };
    const rGuid = String(slotObj.runeGuid || '0');
    const hasRune = rGuid !== '0';
    const meta = hasRune ? lookupRuneMeta(rGuid) : null;
    const isActive = state.cfgTab === 'runes' && state.runeSlotTarget === i;
    const isCerim = Boolean(meta?.isCerim || meta?.isCerimRune);
    const sockSprite = isActive
      ? (isCerim ? 'CerimRuneSelected' : 'WeaponRuneSlotSelected')
      : 'WeaponRuneSlotBg';

    const btn = el('button', {
      type: 'button',
      className: `tt-rune-slot${hasRune ? ' has-rune' : ''}${isActive ? ' is-active' : ''}`,
      title: hasRune ? pickLocalized(meta, 'nameZh', 'nameEn', rGuid) : t(`符文槽位 ${i + 1}`, `Rune Slot ${i + 1}`),
      dataset: { sfx: 'tap' },
      onClick: () => {
        state.runeSlotTarget = i;
        setConfigTab('runes');
        renderAll();
      },
    });

    const sock = el('div', {
      className: 'tt-rune-socket',
      style: { backgroundImage: `url("${sUrl(sockSprite)}")` },
    });
    sock.appendChild(el('div', {
      className: 'tt-rune-reticle',
      style: { backgroundImage: `url("${sUrl('RuneBgOrnament')}")` },
    }));
    if (hasRune) {
      sock.appendChild(el('img', {
        className: 'tt-rune-icon',
        src: itemGuidIconUrl(rGuid),
        alt: '',
      }));
    }
    if (!slotObj.unlocked || slotObj.isStatic) {
      sock.appendChild(el('img', {
        className: 'tt-rune-lock',
        src: sUrl('LockGlyph'),
        alt: '',
      }));
    }
    btn.appendChild(sock);
    btn.appendChild(el('span', {
      className: 'tt-rune-name',
      textContent: hasRune
        ? pickLocalized(meta, 'nameZh', 'nameEn', t('未知符文', 'Unknown Rune'))
        : (!slotObj.unlocked ? t('未解锁', 'Locked') : t('空槽位', 'Empty')),
    }));
    if (hasRune && meta?.focusCost) {
      btn.appendChild(el('span', {
        className: 'tt-rune-cost',
        textContent: `${Math.round(meta.focusCost)} ${t('专注', 'FP')}`,
      }));
    }
    strip.appendChild(btn);
  }
}

function renderTooltipGems(prof, draft) {
  const sec = $('ttGemSection');
  const strip = $('ttGemStrip');
  const sum = $('ttGemSummary');
  const arc = $('ttGemBgArc');
  const fusionBox = $('ttFusionBonuses');
  if (!sec || !strip) return;

  const sockets = socketSettings(draft, prof);
  const maxSockets = sockets.count;
  const gems = Array.isArray(draft.gems) ? draft.gems : [];
  const fusionLinks = socketLinks(draft, sockets);
  clearEl(fusionBox);
  fusionBox.hidden = fusionLinks === 0;

  if (!sockets.max && gems.length === 0) {
    sec.hidden = true;
    return;
  }
  sec.hidden = false;
  clearEl(strip);
  if (sum) sum.textContent = `${gems.length} / ${maxSockets}`;
  if (arc) {
    arc.style.backgroundImage = `url("${sUrl(maxSockets > 0 && gems.length >= maxSockets ? 'GemBgComplete' : 'GemBgNotComplete')}")`;
  }

  if (maxSockets === 0 && gems.length === 0) {
    strip.appendChild(el('div', {
      className: 'tt-gem-empty-note',
      textContent: t('当前未开启宝石孔位 · 点击右侧「基础」开启', 'No gem sockets enabled · configure in Base tab'),
    }));
    return;
  }

  const slotCount = Math.max(maxSockets, gems.length);
  for (let i = 0; i < slotCount; i++) {
    // Draw golden Fusion Link connector between (0-1) and (2-3)
    if (i === 1 && fusionLinks >= 1) {
      strip.appendChild(el('div', { className: 'tt-fusion-bridge', title: t('融合连接 #1', 'Fusion Link #1') }, [
        el('div', { className: 'tt-fusion-line', style: { backgroundImage: `url("${sUrl('FusionLinkLineH')}")` } }),
        el('img', { className: 'tt-fusion-node', src: sUrl('FusionLinkNode'), alt: '' }),
      ]));
    } else if (i === 3 && fusionLinks >= 2) {
      strip.appendChild(el('div', { className: 'tt-fusion-bridge', title: t('融合连接 #2', 'Fusion Link #2') }, [
        el('div', { className: 'tt-fusion-line', style: { backgroundImage: `url("${sUrl('FusionLinkLineH')}")` } }),
        el('img', { className: 'tt-fusion-node', src: sUrl('FusionLinkNode'), alt: '' }),
      ]));
    }

    const g = gems[i] || null;
    const meta = g ? lookupGemMeta(g.gemGuid) : null;
    const isActive = state.cfgTab === 'gems' && state.gemSocketTarget === i;
    const sockSprite = g ? 'GemSocketFilledGlow' : GEM_SOCKET_SPRITES[i % GEM_SOCKET_SPRITES.length];
    const btn = el('button', {
      type: 'button',
      className: `tt-gem-slot${isActive ? ' is-active' : ''}`,
      title: g ? pickLocalized(meta, 'nameZh', 'nameEn', g.gemGuid) : t(`镶嵌槽 ${i + 1}`, `Gem Socket ${i + 1}`),
      dataset: { sfx: 'tap' },
      onClick: () => {
        state.gemSocketTarget = i;
        setConfigTab('gems');
        renderAll();
      },
    });
    const orb = el('div', {
      className: 'tt-gem-orb',
      style: { backgroundImage: `url("${sUrl(sockSprite)}")` },
    });
    if (g) {
      orb.appendChild(el('img', { className: 'tt-gem-icon', src: itemGuidIconUrl(g.gemGuid), alt: '' }));
    }
    btn.appendChild(orb);
    btn.appendChild(el('span', {
      className: 'tt-gem-name',
      textContent: g ? pickLocalized(meta, 'nameZh', 'nameEn', t('宝石', 'Gem')) : t('空孔', 'Empty'),
    }));
    strip.appendChild(btn);
  }

  // Preview one result per linked pair. An empty link is not a third gem socket.
  if (!fusionLinks) return;
  const bonuses = state.engine?.getActiveFusionBonuses?.(draft, { strict: state.strictMode }) || [];
  for (let i = 0; i < fusionLinks; i++) {
    const bonus = bonuses.find(b => b.linkIndex === i);
    const pair = `${2 * i + 1}–${2 * i + 2}`;
    let result = t('未融合 (No Fusion)', 'No Fusion');
    if (bonus) result = t(bonus.formattedZh || bonus.recipe.nameZh, bonus.formattedEn || bonus.recipe.nameEn);
    else if (!state.engine) result = t('配方不可用', 'Recipes unavailable');
    const label = t(`孔 ${pair} 融合预览`, `Sockets ${pair} · Fusion preview`);
    fusionBox.appendChild(el('div', { className: 'tt-fusion-chip', textContent: `${label} · ${result}` }));
  }
}

function buildTierStepper(obj, minLv, maxLv, onChange) {
  const wrap = el('div', { className: 'tt-tier-stepper' });
  wrap.appendChild(el('button', {
    type: 'button',
    className: 'tt-step-btn',
    textContent: '−',
    disabled: obj.level <= minLv,
    'aria-label': t('降低阶级', 'Decrease tier'),
    onClick: (e) => {
      e.stopPropagation();
      obj.level = clamp((obj.level ?? minLv) - 1, minLv, maxLv);
      playSfx('tap');
      onChange();
    },
  }));
  wrap.appendChild(el('button', {
    type: 'button',
    className: 'tt-tier-btn tabular',
    textContent: `T${obj.level}`,
    title: t(`点击递增阶级 (T${minLv}..T${maxLv})`, `Click to step tier (T${minLv}..T${maxLv})`),
    onClick: (e) => {
      e.stopPropagation();
      obj.level = obj.level >= maxLv ? minLv : obj.level + 1;
      playSfx('tap');
      onChange();
    },
  }));
  wrap.appendChild(el('button', {
    type: 'button',
    className: 'tt-step-btn',
    textContent: '+',
    disabled: obj.level >= maxLv,
    'aria-label': t('提高阶级', 'Increase tier'),
    onClick: (e) => {
      e.stopPropagation();
      obj.level = clamp((obj.level ?? minLv) + 1, minLv, maxLv);
      playSfx('tap');
      onChange();
    },
  }));
  return wrap;
}

function buildExaltStars(obj, onChange) {
  const wrap = el('div', {
    className: 'tt-exalt-stars',
    title: t(`升华阶数 ${obj.exaltStacks}/3（点击星星设置）`, `Exalt ${obj.exaltStacks}/3 (click star to set)`),
  });
  for (let s = 1; s <= 3; s++) {
    const on = s <= (obj.exaltStacks || 0);
    wrap.appendChild(el('button', {
      type: 'button',
      className: `tt-star-btn${on ? ' is-on' : ''}`,
      textContent: '★',
      'aria-label': t(`设为升华 ${s} 阶`, `Set Exalt ${s}`),
      'aria-pressed': on ? 'true' : 'false',
      onClick: (e) => {
        e.stopPropagation();
        obj.exaltStacks = obj.exaltStacks === s ? s - 1 : s;
        playSfx('tap');
        onChange();
      },
    }));
  }
  return wrap;
}

function renderTooltipAffixes(prof, draft) {
  const budget = computeBudget(draft);
  const regEl = $('ttBudgetRegular');
  const plgEl = $('ttBudgetPlagued');
  const stoWrap = $('ttBudgetStoredWrap');
  const stoEl = $('ttBudgetStored');
  if (regEl) {
    const isUniquePlain = state.strictMode && Boolean(prof?.isUnique);
    const regLbl = regEl.parentElement.querySelector('span');
    if (regLbl) {
      regLbl.textContent = !state.strictMode
        ? t('自由词条', 'Free Affixes')
        : isUniquePlain ? t('附魔', 'Enchantments')
        : prof?.canHaveGems === false ? t('常规词条', 'Regular affixes')
        : budget.isWhite ? t('宝石槽位', 'Gem Sockets') : t('常规+宝石槽', 'Reg + Gems');
    }
    regEl.textContent = isUniquePlain ? '' : `${budget.regularUsed} / ${budget.regularMax}`;
    regEl.parentElement.classList.toggle('is-over', !isUniquePlain && budget.regularUsed > budget.regularMax);
  }
  if (plgEl) {
    const showPlagued = state.strictMode && (budget.plaguedMax > 0 || budget.plaguedUsed > 0);
    plgEl.parentElement.hidden = !showPlagued;
    const budDiv = $('ttBudgetDivider');
    if (budDiv) budDiv.hidden = !showPlagued;
    plgEl.textContent = `${budget.plaguedUsed} / ${budget.plaguedMax}`;
    plgEl.parentElement.classList.toggle('is-over', budget.plaguedUsed > budget.plaguedMax);
  }
  if (stoWrap && stoEl) {
    const sp = Number(draft.storedPotential ?? 0);
    stoWrap.hidden = sp <= 0 || prof?.canUsePotential === false;
    stoEl.textContent = String(sp);
  }

  // Facet Row (with inline Tier & Star Exalt controls!)
  const facetSlot = $('ttFacetSlot');
  if (facetSlot) {
    clearEl(facetSlot);
    if (prof?.cat !== TOOL_CAT && draft.facet && draft.facet.guid && draft.facet.guid !== '0') {
      const fMeta = lookupAffixMeta(draft.facet.guid);
      facetSlot.hidden = false;
      facetSlot.onclick = () => setConfigTab('base');
      facetSlot.appendChild(el('img', { className: 'tt-facet-badge', src: sUrl('EnchantBadgeGold'), alt: '' }));
      if (fMeta && Number(fMeta.groupType) > 0) {
        facetSlot.appendChild(el('img', {
          className: 'tt-affix-group',
          src: sUrl(enchantGroupSprite(fMeta.groupType)),
          alt: '',
          title: enchantGroupLabel(fMeta.groupType),
        }));
      }
      facetSlot.appendChild(el('span', {
        className: 'tt-facet-text',
        textContent: `[${t('刻面', 'Facet')}] ${formatAffix(fMeta || draft.facet, draft.facet.level, draft.facet.exaltStacks, draft.itemGuid)}`,
      }));
      const fCtrls = el('div', { className: 'tt-affix-ctrls' });
      fCtrls.appendChild(buildTierStepper(draft.facet, 1, 10, renderAll));
      fCtrls.appendChild(buildExaltStars(draft.facet, renderAll));
      fCtrls.appendChild(el('button', {
        type: 'button',
        className: 'tt-affix-rm',
        textContent: '×',
        'aria-label': t('清除刻面', 'Clear facet'),
        onClick: (e) => {
          e.stopPropagation();
          state.draft.facet = null;
          playSfx('tap');
          renderAll();
        },
      }));
      facetSlot.appendChild(fCtrls);
    } else {
      facetSlot.hidden = true;
    }
  }

  // Affix Rows
  const list = $('ttAffixList');
  clearEl(list);
  const affixes = Array.isArray(draft.affixes) ? draft.affixes : [];
  affixes.forEach((af, idx) => {
    const meta = lookupAffixMeta(af.guid);
    const tp = Number(meta?.enchType ?? meta?.type ?? 0);
    const grp = Number(meta?.groupType ?? meta?.group ?? 0);
    const badgeSprite = tp === 2 ? 'EnchantBadgeCurse' : (tp === 3 ? 'EnchantBadgeGold' : 'EnchantBadgeBlue');
    const isSel = state.selectedAffixIndex === idx;
    // In Deep Free Mode (strictMode === false), even Unique innate affixes are editable/removable!
    const isLocked = state.strictMode && (
      af.locked || tp === 3 || state.engine?.isInnateAffix(draft.itemGuid, af.guid) || prof?.isUnique
    );

    const row = el('div', {
      className: `tt-affix-row type-${tp}${isSel ? ' is-selected' : ''}`,
      style: isLocked ? { backgroundImage: `url("${sUrl('TooltipAffixLockedBg')}")` } : {},
    });
    row.appendChild(el('img', { className: 'tt-affix-badge', src: sUrl(badgeSprite), alt: '' }));
    if (grp > 0) {
      row.appendChild(el('img', {
        className: 'tt-affix-group',
        src: sUrl(enchantGroupSprite(grp)),
        alt: '',
        title: enchantGroupLabel(grp),
      }));
    }
    const affixTextNode = effectText(meta, formatAffix(meta || af, af.level, af.exaltStacks, draft.itemGuid));
    if (Number(af.exaltStacks) > 0) {
      affixTextNode.prepend(el('span', { className: 'tt-exalt-diamond', textContent: '◈', 'aria-hidden': 'true' }));
    }
    row.appendChild(el('div', {
      className: 'tt-affix-body',
      title: isLocked ? t('原版模式锁定固有词条；切至深度自由可替换或移除', 'Locked in Vanilla; switch to Deep Free to edit') : '',
      onClick: isLocked ? null : () => {
        state.selectedAffixIndex = isSel ? -1 : idx;
        setConfigTab('affixes');
        renderAll();
      },
    }, [
      affixTextNode,
      meta?.detailZh && effectText(meta, t(meta.detailZh, meta.detailEn), true),
    ]));

    const ctrls = el('div', { className: 'tt-affix-ctrls' });
    ctrls.appendChild(buildTierStepper(af, 1, 10, renderAll));
    ctrls.appendChild(buildExaltStars(af, renderAll));
    if (!isLocked) ctrls.appendChild(el('button', {
      type: 'button',
      className: 'tt-affix-rm',
      textContent: '×',
      'aria-label': t('移除词条', 'Remove affix'),
      onClick: (e) => {
        e.stopPropagation();
        state.draft.affixes.splice(idx, 1);
        state.selectedAffixIndex = -1;
        playSfx('tap');
        renderAll();
      },
    }));
    row.appendChild(ctrls);
    list.appendChild(row);
  });
}

function renderTooltipSetBonus(prof) {
  const sec = $('ttSetSection');
  if (!sec) return;
  const sets = state.engine?.getItemSets(prof?.guid) || [];
  sec.hidden = !sets.length;
  $('ttSetTitle').textContent = t('套装加成', 'Set bonuses');
  $('ttSetDesc').textContent = sets.map(s => itemDisplayName(s) + (s.piecePct == null
    ? '' : ' ' + (s.piecePct > 0 ? '+' : '') + s.piecePct + '%')).join(' · ');
}

function syncRuleModeButtons() {
  const chk = $('chkStrictMode');
  if (chk) chk.checked = state.strictMode;
  const vBtn = $('btnRuleVanilla');
  const fBtn = $('btnRuleFree');
  if (vBtn) {
    vBtn.classList.toggle('is-active', state.strictMode);
    vBtn.setAttribute('aria-pressed', state.strictMode ? 'true' : 'false');
  }
  if (fBtn) {
    fBtn.classList.toggle('is-active', !state.strictMode);
    fBtn.setAttribute('aria-pressed', !state.strictMode ? 'true' : 'false');
  }
}

// ==================== COMPLIANCE & ACTION BAR ====================
function renderActionBar() {
  syncRuleModeButtons();
  const val = validateCurrentDraft();
  const pill = $('compliancePill');
  const list = $('validationList');
  const autoFixBtn = $('btnAutoFix');
  const applyBtn = $('btnApplyForge');
  const applyLbl = $('lblApplyForge');
  const pasteBtn = $('btnPasteBuild');
  const npcBanner = $('npcDowngradeBanner');

  if (pasteBtn) pasteBtn.disabled = !state.draft || !state.copiedBuild;

  // Render live Hero Modifier (X / 81) & Passive Rune (Y / 16) meters
  const hb = val.heroBudget || state.engine?.calculateHeroModifierBudget?.(state.snapshot, state.draft, state.baselineDraft);
  const modMeter = $('meterHeroMods');
  const runeMeter = $('meterPassiveRunes');
  if (modMeter && hb) {
    const deltaStr = hb.delta > 0 ? ` (+${hb.delta})` : hb.delta < 0 ? ` (${hb.delta})` : '';
    modMeter.textContent = `${t('效果', 'Mods')} ${hb.projected}/${hb.capacity}${deltaStr}`;
    modMeter.className = `budget-meter is-${hb.severity} tabular`;
    modMeter.title = t(
      `全身活跃效果 ${hb.current} → ${hb.projected} / ${hb.capacity}（第 82 条起将被引擎忽略 #24）`,
      `Hero active modifiers ${hb.current} -> ${hb.projected} / ${hb.capacity} (82nd+ dropped #24)`
    );
  }
  if (runeMeter && hb) {
    runeMeter.textContent = `${t('被动符文', 'Passives')} ${hb.passiveProjected}/${hb.passiveCapacity}`;
    runeMeter.className = `budget-meter is-${hb.passiveSeverity} tabular`;
    runeMeter.title = t(
      `全身被动修饰符文 ${hb.passiveProjected} / ${hb.passiveCapacity}（超出 16 将崩溃 #23）`,
      `Hero passive-modifier runes ${hb.passiveProjected} / ${hb.passiveCapacity} (exceeding 16 crashes #23)`
    );
  }

  if (applyLbl) {
    applyLbl.textContent = state.mode === 'edit'
      ? t('应用改造到装备', 'Apply Changes to Gear')
      : state.mode === 'transform'
      ? t('替换物品模板（非幻化）', 'Replace Item Template')
      : t('锻造并刷入背包', 'Forge & Grant to Bag');
  }

  if (!state.draft) {
    pill.className = 'compliance-pill is-ok';
    pill.textContent = t('等待选择装备', 'No Item Selected');
    list.hidden = true;
    if (npcBanner) npcBanner.hidden = true;
    autoFixBtn.hidden = true;
    applyBtn.disabled = true;
    return;
  }

  // Persistent NPC White-Downgrade Trap Warning (#19)
  const npcTrap = val.warnings.find((w) => w?.code === 'npc_white_downgrade_trap');
  if (npcBanner) {
    if (npcTrap) {
      npcBanner.hidden = false;
      npcBanner.textContent = `⚠ ${normalizeIssueText(npcTrap)}`;
    } else {
      npcBanner.hidden = true;
    }
  }

  const otherWarnings = val.warnings.filter((w) => w?.code !== 'npc_white_downgrade_trap');

  if (val.errors.length > 0) {
    pill.className = 'compliance-pill is-err';
    pill.textContent = t(`存在 ${val.errors.length} 项规则冲突`, `${val.errors.length} Rule Conflict(s)`);
    autoFixBtn.hidden = false;
  } else if (val.warnings.length > 0) {
    pill.className = 'compliance-pill is-warn';
    pill.textContent = t(`有 ${val.warnings.length} 项安全提示`, `${val.warnings.length} safety notice(s)`);
    autoFixBtn.hidden = true;
  } else {
    pill.className = 'compliance-pill is-ok';
    pill.textContent = state.strictMode ? t('符合原版规则', 'Vanilla OK') : t('自由模式就绪', 'Free Mode OK');
    autoFixBtn.hidden = true;
  }

  clearEl(list);
  if (val.errors.length || otherWarnings.length) {
    list.hidden = false;
    for (const err of val.errors) {
      list.appendChild(el('div', { className: 'val-item is-error', textContent: `✕ ${normalizeIssueText(err)}` }));
    }
    for (const warn of otherWarnings) {
      list.appendChild(el('div', { className: 'val-item is-warning', textContent: `▲ ${normalizeIssueText(warn)}` }));
    }
  } else {
    list.hidden = true;
  }

  const txMissingSource = state.mode === 'transform' && !state.transformSourceItem;
  applyBtn.disabled = state.applying || val.errors.length > 0 || txMissingSource;
}

// ==================== RIGHT PANEL: SMART CONFIGURATOR ====================
function setConfigTab(tab) {
  state.cfgTab = tab;
  for (const btn of document.querySelectorAll('.cfg-tab')) {
    btn.setAttribute('aria-selected', btn.dataset.cfgTab === tab ? 'true' : 'false');
  }
  const map = {
    base: 'cfgPaneBase',
    affixes: 'cfgPaneAffixes',
    runes: 'cfgPaneRunes',
    gems: 'cfgPaneGems',
    presets: 'cfgPanePresets',
  };
  for (const [k, id] of Object.entries(map)) {
    const p = $(id);
    if (p) p.hidden = k !== tab;
  }
  if (window.innerWidth <= 980) setMobilePane('right');
}

function setMobilePane(pane) {
  state.mobilePane = pane;
  const wb = $('forgeWorkbench');
  if (wb) wb.dataset.mobilePane = pane;
  for (const btn of document.querySelectorAll('.mobile-stage-btn')) {
    btn.setAttribute('aria-selected', btn.dataset.mobilePane === pane ? 'true' : 'false');
  }
}

function renderBaseTab() {
  const d = state.draft;
  const prof = d ? getProfile(d.itemGuid) : null;
  const tool = prof?.cat === TOOL_CAT;
  $('cfgPotentialGroup').hidden = tool;
  // In Deep Free Mode, Unique items can also configure Facet!
  $('cfgFacetGroup').hidden = tool || (state.strictMode && !!prof?.isUnique);
  for (const btn of document.querySelectorAll('.cfg-tab[data-cfg-tab="gems"], .cfg-tab[data-cfg-tab="runes"]')) {
    btn.hidden = tool;
  }
  if (tool && (state.cfgTab === 'gems' || state.cfgTab === 'runes')) setConfigTab('affixes');
  const upgradeable = state.engine?.isItemUpgradeable ? state.engine.isItemUpgradeable(prof) : true;
  const maxLv = state.strictMode ? (upgradeable ? Number(prof?.capabilities?.normalMaxLevel ?? 34) : 34) : 40;
  const lvLocked = Boolean(d && state.strictMode && !upgradeable);
  if ($('lblForgeLevel')) {
    $('lblForgeLevel').textContent = state.strictMode
      ? t(`装备等级 (1–${maxLv})`, `Item Level (1–${maxLv})`)
      : t('装备等级 (1–40 · 自由)', 'Item Level (1–40 · Free)');
  }
  $('readoutLevel').textContent = `Lv. ${d ? d.level : 1}`;
  $('rangeForgeLevel').max = String(maxLv);
  $('inputForgeLevel').max = String(maxLv);
  $('rangeForgeLevel').value = String(d ? Math.min(d.level, maxLv) : 1);
  $('inputForgeLevel').value = String(d ? d.level : 1);
  $('rangeForgeLevel').disabled = $('inputForgeLevel').disabled = !d || lvLocked;
  if ($('levelTierBtns')) {
    $('levelTierBtns').hidden = !upgradeable && state.strictMode;
    for (const btn of $('levelTierBtns').querySelectorAll('button[data-lvl-preset]')) {
      const targetLv = Number(btn.dataset.lvlPreset);
      btn.setAttribute('aria-pressed', d && Number(d.level) === targetLv ? 'true' : 'false');
      btn.disabled = !d || targetLv > maxLv;
    }
  }
  if ($('levelRuleHint')) {
    if (lvLocked) {
      $('levelRuleHint').hidden = false;
      $('levelRuleHint').textContent = t('戒指 / 采集工具 / 副手在原版不可强化升级（保持原生等级）', 'Rings, Tools & Offhands are not upgradeable in Vanilla');
    } else if (state.strictMode && upgradeable) {
      $('levelRuleHint').hidden = false;
      $('levelRuleHint').textContent = t('Open Beta 铁匠上限：T3=11级 · T5=19级 · T6=34级（自由模式支持 35–40）', 'Open Beta caps: T3=Lv11 · T5=Lv19 · T6=Lv34 (Free allows 35–40)');
    } else {
      $('levelRuleHint').hidden = true;
    }
  }
  $('chkRepairDurability').checked = d ? Boolean(d.repairDurability) : true;
  if ($('wrapClearIncompatRunes')) $('wrapClearIncompatRunes').hidden = state.mode !== 'transform';
  if ($('chkClearIncompatRunes')) $('chkClearIncompatRunes').checked = d ? d.clearIncompatibleRunes !== false : true;
  if ($('inputCreationLevel')) $('inputCreationLevel').value = String(d ? (d.creationLevel ?? d.level) : 40);
  if ($('inputItemSeed')) $('inputItemSeed').value = String(d ? (d.seed ?? 0) : 0);
  if ($('inputCustomDurability')) $('inputCustomDurability').value = String(d ? (d.customDurability ?? d.durability ?? 100) : 100);
  if ($('inputStackCount')) $('inputStackCount').value = String(d ? (d.count ?? 1) : 1);
  $('readoutStoredPot').textContent = String(d ? d.storedPotential : 0);
  $('rangeStoredPotential').value = String(d ? d.storedPotential : 0);
  $('inputStoredPotential').value = String(d ? d.storedPotential : 0);
  $('rangeStoredPotential').disabled = $('inputStoredPotential').disabled = !d || prof?.canUsePotential === false;

  // Rarity Cards
  const rWrap = $('rarityCards');
  clearEl(rWrap);
  let allowedMap = { 0: true, 1: true, 2: true, 3: Boolean(prof?.isUnique || !state.strictMode) };
  let reasons = {};
  if (d && state.engine && typeof state.engine.getAllowedRarities === 'function') {
    const res = state.engine.getAllowedRarities(d.itemGuid, d.mode === 'edit' ? d.rarity : null, { strict: state.strictMode });
    if (Array.isArray(res)) {
      allowedMap = {};
      for (const item of res) {
        if (typeof item === 'number') {
          allowedMap[item] = true;
        } else if (item && typeof item === 'object') {
          const rk = Number(item.rarity);
          allowedMap[rk] = Boolean(item.allowed);
          const rTxt = joinReasons(item);
          if (rTxt) reasons[rk] = rTxt;
        }
      }
    }
  } else if (prof) {
    if (prof.isUnique && state.strictMode) {
      allowedMap = { [d.rarity]: true };
    } else if (state.strictMode && Number(prof.weaponType) === 39) {
      allowedMap = { 0: true };
      reasons[1] = reasons[2] = t('烟斗仅白', 'White only');
    } else if (state.strictMode && prof.cat === 6) {
      allowedMap = { 0: true, 1: true };
      reasons[2] = t('戒指上限蓝', 'Max Magic');
    }
  }

  for (let r = 0; r <= 3; r++) {
    const ok = Boolean(allowedMap[r]);
    const disabled = (state.strictMode && prof?.isUnique) || !ok;
    const btn = el('button', {
      type: 'button',
      className: `rarity-card-btn r-${r}`,
      'aria-pressed': d && Number(d.rarity) === r ? 'true' : 'false',
      disabled: !d || disabled,
      dataset: { sfx: 'tap' },
      onClick: () => {
        if (!state.draft) return;
        state.draft.rarity = r;
        const sockets = socketSettings(state.draft, prof);
        setSocketCount(state.draft, sockets.count, sockets);
        if (state.strictMode && state.engine?.autoNormalizeDraft) {
          const norm = state.engine.autoNormalizeDraft(state.draft, { strict: true });
          state.draft = norm?.draft || norm || state.draft;
          if ((norm?.changesZh?.length || 0) > 0) {
            showToast(t(norm.changesZh[0], norm.changesEn[0]), 'info');
          }
        }
        renderAll();
      },
    }, [
      el('span', { textContent: forgeRarityLabel(r) }),
      reasons[r] ? el('span', { className: 'rarity-card-reason', textContent: reasons[r] }) : null,
    ]);
    rWrap.appendChild(btn);
  }

  if (tool) return;
  // Gem Slot Buttons
  const gsWrap = $('gemSlotBtns');
  clearEl(gsWrap);
  const sockets = d && socketSettings(d, prof);
  const hint = $('potentialRuleHint');
  const linkHint = $('uniqueFusionHint');
  hint.textContent = '';
  linkHint.hidden = true;
  if (sockets?.unique && sockets.max) {
    const item = liveDraftItem(d);
    const actual = item ? socketSettings(item, prof) : null;
    const describe = (gear, s) => {
      const links = socketLinks(gear, s);
      return t(`${s.count} 孔 ${links} 链`, `${s.count} sockets, ${links} link${links === 1 ? '' : 's'}`);
    };
    const bag = actual ? `${t('背包', 'Bag')} ${describe(item, actual)} · ` : '';
    hint.textContent = `${bag}${t('草稿', 'Draft')} ${describe(d, sockets)}`;
    linkHint.hidden = false;
    linkHint.textContent = t(
      `独特基础孔(白2/蓝0/紫0/金1) + 额外孔(0–3)。开到 2 孔后自动连接第 1、2 孔，第 3、4 孔独立。`,
      `Unique BaseGemSlots (W:2/B:0/P:0/G:1) + extra (0–3). 2+ sockets auto-link sockets 1–2.`
    );
  } else if (sockets && !sockets.unique && !state.strictMode && sockets.enabled) {
    hint.textContent = t('自由模式：蓝/紫/戒指/箭袋均支持 0–4 孔与 0–2 融合链', 'Free mode: 0–4 sockets & 0–2 fusion links unlocked');
  }
  for (let s = 0; s <= 4; s++) {
    const blocked = !d || !sockets.enabled || s < sockets.min || s > sockets.max || s < (d.gems?.length ?? 0);
    gsWrap.appendChild(el('button', {
      type: 'button',
      className: 'seg-btn',
      textContent: String(s),
      'aria-pressed': sockets?.count === s ? 'true' : 'false',
      disabled: blocked,
      dataset: { sfx: 'tap' },
      onClick: () => {
        if (!state.draft) return;
        setSocketCount(state.draft, s, sockets);
        renderAll();
      },
    }));
  }

  renderFusionLinks(d, sockets);
  if (!state.strictMode || !prof?.isUnique) renderFacetList();
}

function renderFusionLinks(d, sockets) {
  const flWrap = $('fusionLinkBtns');
  clearEl(flWrap);
  if (sockets?.unique && sockets.max) {
    const occupied = (d.gems?.length ?? 0) > 2;
    flWrap.appendChild(el('button', {
      type: 'button',
      className: 'seg-btn',
      textContent: t('2 孔 + 1 融合', '2 sockets + 1 link'),
      'aria-pressed': sockets.count === 2 ? 'true' : 'false',
      disabled: occupied,
      title: occupied ? t('请先卸下多余的宝石', 'Remove excess gems first') : '',
      dataset: { sfx: 'tap', links: '1' },
      onClick: () => {
        setSocketCount(d, 2, sockets);
        renderAll();
      },
    }));
    return;
  }
  for (let l = 0; l <= 2; l++) {
    const blocked = !d || (l > 0 && (!sockets.canAddFusionLinks || (state.strictMode && sockets.count < l * 2)));
    flWrap.appendChild(el('button', {
      type: 'button',
      className: 'seg-btn',
      textContent: String(l),
      'aria-pressed': d && Number(d.fusionLinks) === l ? 'true' : 'false',
      disabled: blocked,
      dataset: { sfx: 'tap' },
      onClick: () => {
        if (!state.draft) return;
        state.draft.fusionLinks = l;
        if (l * 2 > sockets.count) setSocketCount(state.draft, l * 2, sockets);
        renderAll();
      },
    }));
  }
}

function renderFacetList() {
  const box = $('facetList');
  if (!box) return;
  clearEl(box);
  if (!state.draft) return;

  const q = state.facetSearch.trim().toLowerCase();
  let items = [];
  if (state.engine && typeof state.engine.getEligibleFacets === 'function') {
    const raw = state.engine.getEligibleFacets(state.draft.itemGuid, state.draft, { strict: state.strictMode }) || [];
    items = raw.map((e) => (e.affix ? { ...e.affix, eligible: Boolean(e.compatible), reasonsZh: e.reasonsZh, reasonsEn: e.reasonsEn, formattedZh: e.formattedZh, formattedEn: e.formattedEn } : e));
  } else {
    items = api.affixes.filter((a) => Number(a.type) === 4).map((a) => ({ ...a, eligible: true }));
  }

  const filtered = items.filter((f) => {
    if (!q) return true;
    const hay = `${f.nameZh || ''} ${f.nameEn || ''} ${f.formattedZh || ''} ${f.formattedEn || ''} ${f.internalName || ''}`.toLowerCase();
    return hay.includes(q);
  });

  if (!filtered.length) {
    box.appendChild(el('div', { className: 'gear-empty', textContent: t('无可用刻面', 'No facets available') }));
    return;
  }

  for (const f of filtered.slice(0, 60)) {
    const compat = f.eligible !== false;
    const isAct = state.draft.facet && String(state.draft.facet.guid) === String(f.guid);
    const reason = !compat ? joinReasons(f) : '';
    const displayTxt = getLang() === 'en' ? (f.formattedEn || formatAffix(f, 1, 0, state.draft.itemGuid)) : (f.formattedZh || formatAffix(f, 1, 0, state.draft.itemGuid));
    const row = el('button', {
      type: 'button',
      className: `pick-row${isAct ? ' is-active' : ''}${!compat ? ' is-incompat' : ''}`,
      dataset: { sfx: 'tap' },
      onClick: () => {
        if (state.strictMode && !compat) {
          playSfx('error');
          showToast(reason || t('该刻面不兼容当前装备', 'Incompatible facet'), 'error');
          return;
        }
        state.draft.facet = { guid: String(f.guid), level: 1, exaltStacks: 0 };
        renderAll();
      },
    });
    if (Number(f.groupType) > 0) {
      row.appendChild(el('img', {
        className: 'pick-group-ico',
        src: sUrl(enchantGroupSprite(f.groupType)),
        alt: '',
        title: enchantGroupLabel(f.groupType),
      }));
    }
    row.appendChild(el('div', { className: 'pick-body' }, [
      el('div', { className: 'pick-title t-3', textContent: pickLocalized(f, 'nameZh', 'nameEn', f.internalName || String(f.guid)) }),
      el('div', { className: 'pick-sub', textContent: displayTxt }),
      reason ? el('span', { className: 'reason-pill', textContent: reason }) : null,
    ]));
    box.appendChild(row);
  }
}

function beginAddingAffixes() {
  state.selectedAffixIndex = -1;
  state.affixSearch = $('inputAffixSearch').value = '';
  state.affixTypeFilter = 'all';
  setConfigTab('affixes');
  renderTooltipCard();
  renderAffixPicker();
}

function renderAffixPicker() {
  const pillRow = $('affixTypePills');
  const box = $('affixPickerList');
  const cnt = $('affixPickerCount');
  const banner = $('affixTargetBanner');
  if (!box) return;

  if (pillRow) {
    clearEl(pillRow);
    for (const f of AFFIX_TYPE_FILTERS) {
      pillRow.appendChild(el('button', {
        type: 'button',
        className: 'f-chip',
        'aria-pressed': state.affixTypeFilter === f.id ? 'true' : 'false',
        textContent: t(f.zh, f.en),
        dataset: { sfx: 'tap' },
        onClick: () => {
          state.affixTypeFilter = f.id;
          renderAffixPicker();
        },
      }));
    }
  }

  if (banner) {
    const budget = state.draft && state.engine?.getSlotBudget(state.draft, { strict: state.strictMode });
    if (state.selectedAffixIndex >= 0 && state.draft?.affixes?.[state.selectedAffixIndex]) {
      banner.hidden = false;
      banner.textContent = t(`当前将替换第 ${state.selectedAffixIndex + 1} 条词条`, `Replacing affix slot #${state.selectedAffixIndex + 1}`);
      banner.appendChild(el('button', { type: 'button', className: 'btn-mini', textContent: t('返回新增', 'Back to Add'),
        onClick: beginAddingAffixes }));
    } else if (budget?.isUnique) {
      banner.hidden = false;
      banner.textContent = !getProfile(state.draft.itemGuid)?.enchantableBit
        ? t('该装备没有额外附魔位。', 'This item has no extra enchantment slots.')
        : state.strictMode
        ? t('固有词条已锁定。关闭严格模式，进入自由模式添加额外词条。', 'Innate affixes are locked. Turn off Strict mode to add extras in Free mode.')
        : budget.remainingBudget
        ? t(`还可添加 ${budget.remainingBudget} 条，固有词条与宝石不变。`, `Add up to ${budget.remainingBudget} more. Innate affixes and gems stay intact.`)
        : t('已满 6 条，可替换或移除额外词条。', 'All 6 slots full. Replace or remove an extra affix.');
    } else if (budget && !budget.isUnique && budget.maxNonPurple && budget.usedNonPurple >= budget.maxNonPurple) {
      banner.hidden = false;
      banner.textContent = budget.usedPurple < 2 && getProfile(state.draft.itemGuid)?.maxSafeForcedRarity === 2
        ? t('常规词条已满，仍可添加瘟疫增益或诅咒。', 'Regular slots full. Add a Plagued buff or curse.')
        : t('词条已满，点选已有词条可替换。', 'All slots full. Select an affix to replace it.');
    } else {
      banner.hidden = true;
    }
  }

  clearEl(box);
  if (!state.draft) return;
  if ($('wrapShowRetiredAffix')) $('wrapShowRetiredAffix').hidden = state.strictMode;

  let items = [];
  if (state.engine && typeof state.engine.getEligibleAffixes === 'function') {
    const raw = state.engine.getEligibleAffixes(state.draft.itemGuid, state.draft, state.selectedAffixIndex,
      { adjustOnAdd: true, strict: state.strictMode, includeRetired: !state.strictMode && state.showRetiredAffix }) || [];
    items = raw.map(({ affix, compatible, ...info }) => ({ ...affix, ...info, eligible: compatible }));
  } else {
    items = api.affixes.filter((a) => Number(a.type) !== 4).map((a) => ({ ...a, eligible: true }));
  }

  const q = state.affixSearch.trim().toLowerCase();
  const filtered = items.filter((a) => {
    const compat = a.eligible !== false;
    const tp = Number(a.enchType ?? a.type ?? 0);
    if (!state.showIncompatAffix && !compat) return false;
    if (state.affixTypeFilter !== 'all' && String(tp) !== state.affixTypeFilter) return false;
    if (!q) return true;
    const hay = `${a.nameZh || ''} ${a.nameEn || ''} ${a.formattedZh || ''} ${a.formattedEn || ''} ${a.internalName || ''} ${enchantGroupLabel(a.groupType)}`.toLowerCase();
    return hay.includes(q);
  });

  if (cnt) cnt.textContent = String(filtered.length);
  if (!filtered.length) {
    box.appendChild(el('div', { className: 'gear-empty', textContent: t('无匹配词条', 'No matching affixes') }));
    return;
  }

  // Keep compatible entries visible even for tools with just a few matching
  // modifiers near the end of the catalog.
  filtered.sort((a, b) => Number(b.eligible) - Number(a.eligible) ||
    Number(Boolean(a.adjustment)) - Number(Boolean(b.adjustment)) ||
    (a.adjustment?.rarity ?? 0) - (b.adjustment?.rarity ?? 0));
  for (const a of filtered.slice(0, 120)) {
    const compat = a.eligible !== false;
    const tp = Number(a.enchType ?? a.type ?? 0);
    const grp = Number(a.groupType ?? 0);
    const reason = !compat ? joinReasons(a) : '';
    const changes = [];
    if (a.adjustment && (compat || !state.strictMode)) {
      if (a.adjustment.rarity !== state.draft.rarity) {
        const name = forgeRarityLabel(a.adjustment.rarity);
        changes.push(t(`升至${name}`, `Upgrade to ${name}`));
      }
      const removed = state.draft.potentialGemSlots - a.adjustment.slots;
      if (removed > 0) changes.push(t(`收回 ${removed} 个空孔`, `Remove ${removed} empty socket${removed > 1 ? 's' : ''}`));
    }
    const notice = changes.join(' · ');
    const displayTxt = getLang() === 'en' ? (a.formattedEn || formatAffix(a, 10, 0, state.draft.itemGuid)) : (a.formattedZh || formatAffix(a, 10, 0, state.draft.itemGuid));
    const row = el('button', {
      type: 'button',
      className: `pick-row${!compat ? ' is-incompat' : ''}`,
      dataset: { sfx: 'tap', affixGuid: a.guid },
      onClick: () => {
        if (a.blocked || (state.strictMode && !compat)) {
          playSfx('error');
          showToast(reason || t('该词条不兼容', 'Incompatible affix'), 'error');
          return;
        }
        const entry = { guid: String(a.guid), level: 10, exaltStacks: 0, locked: state.strictMode && tp === 3 };
        if (state.selectedAffixIndex >= 0 && state.selectedAffixIndex < state.draft.affixes.length) {
          state.draft.affixes[state.selectedAffixIndex].guid = entry.guid;
          state.selectedAffixIndex = -1;
        } else {
          if (a.adjustment) {
            state.draft.rarity = a.adjustment.rarity;
            setSocketCount(state.draft, a.adjustment.slots);
            showToast(t('草稿已调整 · ', 'Draft updated · ') + notice);
          }
          state.draft.affixes.push(entry);
        }
        renderAll();
      },
    });
    row.appendChild(el('img', {
      className: 'pick-group-ico',
      src: sUrl(enchantGroupSprite(grp)),
      alt: '',
      title: enchantGroupLabel(grp),
    }));
    row.appendChild(el('div', { className: 'pick-body' }, [
      el('div', { className: 'pick-title-line' }, [
        el('span', { className: `pick-title t-${tp}`, textContent: displayTxt }),
        notice ? el('span', { className: 'meta-pill', textContent: notice }) : null,
      ]),
      el('div', { className: 'pick-sub', textContent: `${enchantGroupLabel(grp)}${a.internalName ? ` · ${a.internalName}` : ''}` }),
      reason ? el('span', { className: 'reason-pill', textContent: reason }) : null,
    ]));
    box.appendChild(row);
  }
}

function ensureRuneSlots(draft, count) {
  if (!Array.isArray(draft.runes)) draft.runes = [];
  while (draft.runes.length < count) {
    const i = draft.runes.length;
    draft.runes.push({ slot: i, runeGuid: '0', unlocked: i < 4, isStatic: false });
  }
  draft.runes.forEach((r, i) => { r.slot = i; });
}

function renderRunePicker() {
  const selBar = $('runeSlotSelector');
  const actBar = $('runeSlotActionsBar');
  const hudHint = $('runeHudHint');
  const pillRow = $('runeFilterPills');
  const box = $('runePickerList');
  const cnt = $('runePickerCount');
  if (!box) return;

  const prof = state.draft ? getProfile(state.draft.itemGuid) : null;
  const slotCount = Math.max(maxRuneSlotsFor(prof) || 4, state.draft?.runes?.length > 4 ? 8 : 4);
  if (state.runeSlotTarget >= slotCount) state.runeSlotTarget = 0;
  if (state.draft) ensureRuneSlots(state.draft, slotCount);

  if (selBar) {
    clearEl(selBar);
    for (let i = 0; i < slotCount; i++) {
      const rSlot = state.draft?.runes?.[i];
      const occupied = rSlot && rSlot.runeGuid && rSlot.runeGuid !== '0';
      selBar.appendChild(el('button', {
        type: 'button',
        className: 'slot-sel-btn',
        'aria-pressed': state.runeSlotTarget === i ? 'true' : 'false',
        textContent: `${i + 1}${occupied ? '●' : ''}${rSlot && !rSlot.unlocked ? '🔒' : ''}`,
        title: t(`符文槽位 ${i + 1}`, `Rune Slot ${i + 1}`),
        dataset: { sfx: 'tap' },
        onClick: () => {
          state.runeSlotTarget = i;
          renderRunePicker();
          renderTooltipCard();
        },
      }));
    }
  }

  if (actBar) {
    clearEl(actBar);
    const target = state.draft?.runes?.[state.runeSlotTarget];
    if (target) {
      const swapSlot = (dir) => {
        const j = state.runeSlotTarget + dir;
        if (j < 0 || j >= slotCount) return;
        const a = state.draft.runes[state.runeSlotTarget];
        const b = state.draft.runes[j];
        const tmpGuid = a.runeGuid, tmpUnl = a.unlocked;
        a.runeGuid = b.runeGuid; a.unlocked = b.unlocked; a.isStatic = false;
        b.runeGuid = tmpGuid; b.unlocked = tmpUnl; b.isStatic = false;
        state.runeSlotTarget = j;
        playSfx('tap');
        renderAll();
      };
      actBar.appendChild(el('button', {
        type: 'button',
        className: 'btn-mini',
        textContent: '←',
        disabled: state.runeSlotTarget <= 0,
        title: t('与上一槽位互换', 'Swap with previous slot'),
        onClick: () => swapSlot(-1),
      }));
      actBar.appendChild(el('button', {
        type: 'button',
        className: 'btn-mini',
        textContent: '→',
        disabled: state.runeSlotTarget >= slotCount - 1,
        title: t('与下一槽位互换', 'Swap with next slot'),
        onClick: () => swapSlot(1),
      }));
      actBar.appendChild(el('button', {
        type: 'button',
        className: 'btn-mini',
        textContent: target.unlocked ? t('锁定槽位', 'Lock') : t('解锁槽位', 'Unlock'),
        dataset: { sfx: 'tap' },
        onClick: () => {
          target.unlocked = !target.unlocked;
          if (!state.strictMode) target.isStatic = false;
          renderAll();
        },
      }));
      actBar.appendChild(el('button', {
        type: 'button',
        className: 'btn-mini',
        textContent: t('清空该槽', 'Clear'),
        dataset: { sfx: 'tap' },
        onClick: () => {
          if (state.strictMode && target.isStatic) {
            playSfx('error');
            showToast(t('原版模式锁定固有符文槽，切至深度自由可覆写', 'Static rune slot locked in Vanilla; switch to Deep Free'), 'error');
            return;
          }
          target.runeGuid = '0';
          if (!state.strictMode) target.isStatic = false;
          renderAll();
        },
      }));
      actBar.appendChild(el('button', {
        type: 'button',
        className: 'btn-mini',
        textContent: t('清空全部', 'Clear All'),
        dataset: { sfx: 'tap' },
        onClick: () => {
          for (const r of state.draft.runes) {
            if (state.strictMode && r.isStatic) continue;
            r.runeGuid = '0';
            if (!state.strictMode) r.isStatic = false;
          }
          renderAll();
        },
      }));
    }
  }

  if (hudHint) {
    const is1H = prof && (prof.maxRuneSlots === 4 || prof.handedness === '1H' || prof.handType === 1);
    if (is1H && slotCount > 4) {
      hudHint.hidden = false;
      hudHint.textContent = t(
        '提示：单手武器槽位 5–8 可在自由模式写入，但游戏内单手技能 HUD 可能仅显示前 4 槽。',
        'Note: 1H slots 5–8 can be written in Free mode, though in-game 1H HUD may only show slots 1–4.'
      );
    } else {
      hudHint.hidden = true;
    }
  }

  if (pillRow) {
    clearEl(pillRow);
    for (const f of RUNE_FILTERS) {
      pillRow.appendChild(el('button', {
        type: 'button',
        className: 'f-chip',
        'aria-pressed': state.runeFilter === f.id ? 'true' : 'false',
        textContent: t(f.zh, f.en),
        dataset: { sfx: 'tap' },
        onClick: () => {
          state.runeFilter = f.id;
          renderRunePicker();
        },
      }));
    }
  }

  clearEl(box);
  if (!state.draft) return;

  let items = [];
  if (state.engine && typeof state.engine.getEligibleRunes === 'function') {
    const raw = state.engine.getEligibleRunes(state.draft.itemGuid, state.draft, state.runeSlotTarget, { strict: state.strictMode }) || [];
    items = raw.map((e) => (e.rune ? { ...e.rune, eligible: Boolean(e.compatible), vanillaCompatible: e.vanillaCompatible, reasonsZh: e.reasonsZh, reasonsEn: e.reasonsEn } : e));
  } else if (state.rules?.runes) {
    items = Object.values(state.rules.runes).map((r) => ({ ...r, eligible: true }));
  }

  const q = state.runeSearch.trim().toLowerCase();
  const filtered = items.filter((r) => {
    const compat = r.eligible !== false;
    const isUtil = Boolean(r.isUtility || r.category === 'utility' || Number(r.customItemType) === 9);
    const isCer = Boolean(r.isCerim || r.isCerimRune);
    if (!state.showIncompatRune && !compat) return false;
    if (state.runeFilter === 'weapon' && isUtil) return false;
    if (state.runeFilter === 'utility' && !isUtil) return false;
    if (state.runeFilter === 'cerim' && !isCer) return false;
    if (!q) return true;
    const hay = `${r.nameZh || ''} ${r.nameEn || ''} ${r.descZh || ''} ${r.descEn || ''} ${r.internalName || ''}`.toLowerCase();
    return hay.includes(q);
  });

  if (cnt) cnt.textContent = String(filtered.length);
  if (!filtered.length) {
    box.appendChild(el('div', { className: 'gear-empty', textContent: t('无兼容或匹配符文', 'No matching runes') }));
    return;
  }

  filtered.sort((a, b) => Number(b.vanillaCompatible !== false) - Number(a.vanillaCompatible !== false));
  for (const r of filtered.slice(0, 120)) {
    const compat = r.eligible !== false;
    const reason = (state.strictMode ? !compat : r.vanillaCompatible === false) ? joinReasons(r) : '';
    const isCer = Boolean(r.isCerim || r.isCerimRune);
    const row = el('button', {
      type: 'button',
      className: `pick-row${!compat ? ' is-incompat' : ''}`,
      dataset: { sfx: 'tap' },
      onClick: () => {
        if (state.strictMode && !compat) {
          playSfx('error');
          showToast(reason || t('该符文不兼容当前武器', 'Incompatible rune'), 'error');
          return;
        }
        ensureRuneSlots(state.draft, slotCount);
        const prev = state.draft.runes[state.runeSlotTarget];
        if (state.strictMode && prev?.isStatic) {
          playSfx('error');
          showToast(t('原版模式锁定固有符文槽，切至深度自由可覆写', 'Static rune slot locked in Vanilla; switch to Deep Free'), 'error');
          return;
        }
        state.draft.runes[state.runeSlotTarget] = {
          slot: state.runeSlotTarget,
          runeGuid: String(r.guid),
          unlocked: true,
          isStatic: false,
        };
        renderAll();
      },
    });
    row.appendChild(el('img', { className: 'pick-icon', src: itemGuidIconUrl(r.guid), alt: '' }));
    const titleChildren = [
      el('span', { className: 'pick-title', textContent: pickLocalized(r, 'nameZh', 'nameEn', r.internalName || String(r.guid)) }),
    ];
    if (isCer) titleChildren.push(el('span', { className: 'meta-pill is-cerim', textContent: t('塞利姆', 'Cerim') }));
    if (r.hasEquippedModifier) titleChildren.push(el('span', { className: 'meta-pill', textContent: t('被动', 'Passive') }));
    if (r.focusCost) titleChildren.push(el('span', { className: 'meta-pill tabular', textContent: `${Math.round(r.focusCost)} ${t('专注', 'FP')}` }));

    row.appendChild(el('div', { className: 'pick-body' }, [
      el('div', { className: 'pick-title-line' }, titleChildren),
      el('div', { className: 'pick-sub', textContent: pickLocalized(r, 'descZh', 'descEn', '') }),
      reason ? el('span', { className: 'reason-pill', textContent: reason }) : null,
    ]));
    box.appendChild(row);
  }
}

function renderGemPicker() {
  const selBar = $('gemSocketSelector');
  const activeBox = $('gemActiveDetail');
  const box = $('gemPickerList');
  const cnt = $('gemPickerCount');
  if (!box) return;

  const sockets = state.draft && socketSettings(state.draft);
  const maxSockets = sockets?.max ? Math.max(1, sockets.count, state.draft.gems?.length ?? 0) : 0;
  state.gemSocketTarget = clamp(state.gemSocketTarget, 0, Math.max(0, maxSockets - 1));
  if (selBar) {
    clearEl(selBar);
    for (let i = 0; i < maxSockets; i++) {
      selBar.appendChild(el('button', {
        type: 'button',
        className: 'slot-sel-btn',
        'aria-pressed': state.gemSocketTarget === i ? 'true' : 'false',
        textContent: t(`孔位 ${i + 1}`, `Socket ${i + 1}`),
        dataset: { sfx: 'tap' },
        onClick: () => {
          state.gemSocketTarget = i;
          renderGemPicker();
          renderTooltipCard();
        },
      }));
    }
    if (state.draft?.gems?.[state.gemSocketTarget]) {
      selBar.appendChild(el('button', {
        type: 'button',
        className: 'btn-mini',
        textContent: t('卸下', 'Remove'),
        dataset: { sfx: 'tap' },
        onClick: () => {
          state.draft.gems.splice(state.gemSocketTarget, 1);
          renderAll();
        },
      }));
    }
  }

  // Active socketed gem: persist-safe Tier switcher (Chipped T0 / Mottled T5 / Clear T10 swapping gemGuid),
  // clickable Exalt (0..3★, persists verbatim), & Free-Mode custom enchGuid override
  if (activeBox) {
    clearEl(activeBox);
    const activeGem = state.draft?.gems?.[state.gemSocketTarget];
    if (activeGem) {
      activeBox.hidden = false;
      const gMeta = lookupGemMeta(activeGem.gemGuid);
      const natLv = gMeta ? (state.engine?.getGemNativeLevel?.(gMeta) ?? activeGem.level ?? 0) : (activeGem.level ?? 0);
      activeGem.level = natLv;
      const eMeta = lookupAffixMeta(activeGem.enchGuid);
      const lvLabel = natLv === 0 ? t('碎裂 T0', 'Chipped T0') : natLv === 5 ? t('斑驳 T5', 'Mottled T5') : t('纯净 T10', 'Clear T10');
      activeBox.appendChild(el('div', { className: 'gem-active-head' }, [
        el('span', { className: 'gem-active-title', textContent: `${t('当前槽', 'Socket')} #${state.gemSocketTarget + 1}: ${pickLocalized(gMeta, 'nameZh', 'nameEn', activeGem.gemGuid)}` }),
        el('span', { className: 'mini-count tabular', textContent: lvLabel }),
      ]));
      if (eMeta) {
        activeBox.appendChild(el('div', {
          className: 'pick-sub',
          textContent: formatAffix(eMeta, natLv, activeGem.exaltStacks, state.draft.itemGuid),
        }));
      }
      const ctrls = el('div', { className: 'gem-active-ctrls' });
      const tierSwitch = el('div', { className: 'seg-btn-row', role: 'group', 'aria-label': t('宝石品阶（永久保存）', 'Gem Tier (Persists)') });
      const tierDefs = [
        { idx: 0, zh: '碎裂 T0', en: 'Chip T0', lv: 0 },
        { idx: 1, zh: '斑驳 T5', en: 'Mot T5', lv: 5 },
        { idx: 2, zh: '纯净 T10', en: 'Clear T10', lv: 10 },
      ];
      for (const td of tierDefs) {
        const sib = state.engine?.getGemTierSibling?.(activeGem.gemGuid, td.idx);
        const isCur = sib ? String(sib.guid) === String(activeGem.gemGuid) : natLv === td.lv;
        tierSwitch.appendChild(el('button', {
          type: 'button',
          className: 'seg-btn',
          textContent: t(td.zh, td.en),
          'aria-pressed': isCur ? 'true' : 'false',
          disabled: !sib,
          dataset: { sfx: 'tap', gemTier: String(td.idx) },
          onClick: () => {
            if (!sib) return;
            const oldDef = state.engine?.resolveGemEnchantment?.(activeGem.gemGuid, state.draft.itemGuid);
            const isCustomEnch = Boolean(activeGem.enchGuid && activeGem.enchGuid !== '0' && oldDef && String(activeGem.enchGuid) !== String(oldDef.guid));
            activeGem.gemGuid = String(sib.guid);
            activeGem.level = state.engine?.getGemNativeLevel?.(sib) ?? td.lv;
            if (!isCustomEnch) {
              const nextDef = state.engine?.resolveGemEnchantment?.(sib.guid, state.draft.itemGuid);
              if (nextDef) activeGem.enchGuid = String(nextDef.guid);
            }
            playSfx('tap');
            renderAll();
          },
        }));
      }
      ctrls.appendChild(tierSwitch);
      ctrls.appendChild(buildExaltStars(activeGem, renderAll));
      activeBox.appendChild(ctrls);

      if (!state.strictMode) {
        const sel = el('select', { className: 'forge-select', 'aria-label': t('自定义宝石词条', 'Custom gem enchantment') });
        const defaultEnch = state.engine?.resolveGemEnchantment?.(activeGem.gemGuid, state.draft.itemGuid);
        if (defaultEnch) {
          sel.appendChild(el('option', {
            value: String(defaultEnch.guid),
            textContent: `[${t('默认', 'Default')}] ${pickLocalized(defaultEnch, 'nameZh', 'nameEn', defaultEnch.internalName)}`,
          }));
        }
        const gemEnchs = Object.values(state.rules?.affixes || {}).filter((a) => a.isGemOnly || a.enchType === 5 || a.enchType === 0).slice(0, 120);
        for (const ae of gemEnchs) {
          if (defaultEnch && String(ae.guid) === String(defaultEnch.guid)) continue;
          sel.appendChild(el('option', {
            value: String(ae.guid),
            textContent: pickLocalized(ae, 'nameZh', 'nameEn', ae.internalName || ae.guid),
          }));
        }
        sel.value = String(activeGem.enchGuid || defaultEnch?.guid || '');
        sel.addEventListener('change', () => {
          activeGem.enchGuid = sel.value;
          renderAll();
        });
        activeBox.appendChild(el('label', { className: 'gem-ench-override' }, [
          el('span', { textContent: t('宝石词条:', 'Ench:') }),
          sel,
        ]));
      }
    } else {
      activeBox.hidden = true;
    }
  }

  clearEl(box);
  if (!maxSockets) {
    if (cnt) cnt.textContent = '0';
    return;
  }

  let items = [];
  if (state.engine && typeof state.engine.getEligibleGems === 'function') {
    const raw = state.engine.getEligibleGems(state.draft.itemGuid, state.draft, state.gemSocketTarget, { strict: state.strictMode }) || [];
    items = raw.map((e) => (e.gem ? { ...e.gem, slotEnchantment: e.resolvedEnch || null, nativeLevel: e.nativeLevel, eligible: Boolean(e.compatible), vanillaCompatible: e.vanillaCompatible, reasonsZh: e.reasonsZh, reasonsEn: e.reasonsEn } : e));
  } else if (state.rules?.gems) {
    items = Object.values(state.rules.gems).map((g) => ({ ...g, eligible: true }));
  }

  const q = state.gemSearch.trim().toLowerCase();
  const families = new Map();
  for (const g of items) {
    const compat = g.eligible !== false;
    if (!state.showIncompatGem && !compat) continue;
    const natLv = g.nativeLevel ?? state.engine?.getGemNativeLevel?.(g) ?? 10;
    const eff = g.slotEnchantment ? formatAffix(g.slotEnchantment, natLv, 0, state.draft.itemGuid) : '';
    const hay = `${g.nameZh || ''} ${g.nameEn || ''} ${g.familyName || ''} ${eff}`.toLowerCase();
    if (q && !hay.includes(q)) continue;
    const fk = String(g.familyFlags ?? g.familyType ?? g.familyName ?? g.guid);
    if (!families.has(fk)) families.set(fk, []);
    families.get(fk).push(g);
  }

  if (cnt) cnt.textContent = String(families.size);
  if (!families.size) {
    box.appendChild(el('div', { className: 'gear-empty', textContent: t('无匹配宝石', 'No matching gems') }));
    return;
  }

  for (const [, group] of families.entries()) {
    group.sort((a, b) => Number(a.dropLevel ?? 0) - Number(b.dropLevel ?? 0));
    const rep = group[group.length - 1];
    const compat = group.some((g) => g.eligible !== false);
    const reason = !compat ? joinReasons(rep) : (rep.vanillaCompatible === false ? joinReasons(rep) : '');
    const repLv = rep.nativeLevel ?? state.engine?.getGemNativeLevel?.(rep) ?? 10;
    const effectText = rep.slotEnchantment
      ? formatAffix(rep.slotEnchantment, repLv, 0, state.draft.itemGuid)
      : pickLocalized(rep, 'effectZh', 'effectEn', '');

    const card = el('div', { className: `gem-family-card${!compat ? ' is-incompat' : ''}` });
    const familyLabel = gemFamilyName(
      rep.familyName,
      group.map((g) => g.nameZh || '')
    );
    card.appendChild(el('div', { className: 'gem-family-head' }, [
      el('img', { className: 'pick-icon', src: itemGuidIconUrl(rep.guid), alt: '' }),
      el('div', { className: 'pick-body' }, [
        el('div', { className: 'pick-title', textContent: familyLabel }),
        el('div', { className: 'pick-sub', textContent: effectText }),
        reason ? el('span', { className: 'reason-pill', textContent: reason }) : null,
      ]),
    ]));

    const tiers = el('div', { className: 'gem-tiers-row' });
    for (const gm of group) {
      const gOk = gm.eligible !== false;
      const gNatLv = gm.nativeLevel ?? state.engine?.getGemNativeLevel?.(gm) ?? 0;
      tiers.appendChild(el('button', {
        type: 'button',
        className: 'gem-tier-btn',
        title: pickLocalized(gm, 'nameZh', 'nameEn', ''),
        dataset: { sfx: 'tap' },
        onClick: () => {
          if (state.strictMode && !gOk) {
            playSfx('error');
            showToast(joinReasons(gm) || t('宝石冲突', 'Gem conflict'), 'error');
            return;
          }
          const enchGuid = String(gm.enchGuid || gm.slotEnchantment?.guid || '0');
          const entry = { gemGuid: String(gm.guid), enchGuid, level: gNatLv, exaltStacks: 0 };
          if (state.gemSocketTarget < state.draft.gems.length) {
            state.draft.gems[state.gemSocketTarget] = entry;
          } else {
            state.draft.gems.push(entry);
          }
          if (sockets.count < state.draft.gems.length) {
            setSocketCount(state.draft, state.draft.gems.length, sockets);
          }
          renderAll();
        },
      }, [
        el('img', { src: itemGuidIconUrl(gm.guid), alt: '' }),
        el('span', { textContent: `T${gNatLv}` }),
      ]));
    }
    card.appendChild(tiers);
    box.appendChild(card);
  }
}

function draftToServerPreset(draft, name, kind = 'design') {
  const isTpl = kind === 'template';
  const sockets = socketSettings(draft);
  return {
    kind: isTpl ? 'template' : 'design',
    name,
    guid: isTpl ? '0' : String(draft.itemGuid || '0'),
    freeMode: !state.strictMode,
    level: clamp(draft.level ?? 40, 1, 40),
    creationLevel: clamp(draft.creationLevel ?? draft.level ?? 40, 1, 40),
    seed: Number.isFinite(Number(draft.seed)) ? Math.trunc(Number(draft.seed)) : 0,
    durability: clamp(draft.customDurability ?? draft.durability ?? 100, 0, 100000),
    count: clamp(draft.count ?? 1, 1, 9999),
    rarity: clamp(draft.rarity ?? 0, 0, 3),
    sockets: sockets.count,
    links: socketLinks(draft, sockets),
    points: clamp(draft.storedPotential ?? 0, 0, 999),
    facet: draft.facet && draft.facet.guid && String(draft.facet.guid) !== '0'
      ? [String(draft.facet.guid), clamp(draft.facet.level ?? 1, 1, 10), clamp(draft.facet.exaltStacks ?? 0, 0, 3)]
      : ['0', 1, 0],
    affixes: (draft.affixes || []).map((a) => [String(a.guid), clamp(a.level ?? 10, 1, 10), clamp(a.exaltStacks ?? 0, 0, 3)]),
    gems: (draft.gems || []).map((g) => [
      String(g.gemGuid),
      clamp(g.level ?? 0, 0, 10),
      clamp(g.exaltStacks ?? 0, 0, 3),
      String(g.enchGuid || '0'),
    ]),
    runes: (draft.runes || []).slice(0, 8).map((r) => [String(r.runeGuid || '0'), Boolean(r.unlocked)]),
  };
}

function serverPresetToDraft(sp) {
  const isTpl = sp.kind === 'template' || !sp.guid || String(sp.guid) === '0';
  const parseRoll = (item, minLv = 1) => {
    if (Array.isArray(item)) {
      return { guid: String(item[0] || '0'), level: clamp(item[1] ?? minLv, minLv, 10), exaltStacks: clamp(item[2] ?? 0, 0, 3) };
    }
    if (item && typeof item === 'object') {
      return { guid: String(item.guid || '0'), level: clamp(item.level ?? minLv, minLv, 10), exaltStacks: clamp(item.exaltStacks ?? 0, 0, 3) };
    }
    return null;
  };
  const facetRaw = parseRoll(sp.facet, 1);
  const facet = facetRaw && facetRaw.guid !== '0' ? facetRaw : null;
  const affixes = Array.isArray(sp.affixes)
    ? sp.affixes.map((x) => parseRoll(x, 1)).filter((x) => x && x.guid !== '0')
    : [];
  const gems = Array.isArray(sp.gems)
    ? sp.gems.map((x) => {
        if (Array.isArray(x)) {
          return { gemGuid: String(x[0] || '0'), level: clamp(x[1] ?? 0, 0, 10), exaltStacks: clamp(x[2] ?? 0, 0, 3), enchGuid: String(x[3] || '0') };
        }
        if (x && typeof x === 'object') {
          return { gemGuid: String(x.gemGuid || '0'), level: clamp(x.level ?? 0, 0, 10), exaltStacks: clamp(x.exaltStacks ?? 0, 0, 3), enchGuid: String(x.enchGuid || '0') };
        }
        return null;
      }).filter((x) => x && x.gemGuid !== '0')
    : [];
  const runes = Array.isArray(sp.runes)
    ? sp.runes.map((r, i) => Array.isArray(r)
        ? { slot: i, runeGuid: String(r[0] || '0'), unlocked: Boolean(r[1]), isStatic: false }
        : { slot: Number(r?.slot ?? i), runeGuid: String(r?.runeGuid || '0'), unlocked: r?.unlocked !== false, isStatic: false })
    : [];
  if (isTpl) {
    return { kind: 'template', freeMode: Boolean(sp.freeMode), rarity: clamp(sp.rarity ?? 2, 0, 3), level: clamp(sp.level ?? 40, 1, 40), sockets: clamp(sp.sockets ?? 0, 0, 4), links: clamp(sp.links ?? 0, 0, 2), facet, affixes, gems };
  }
  const base = createDraftFromCatalogItem({ guid: String(sp.guid) });
  base.level = clamp(sp.level ?? 40, 1, 40);
  base.creationLevel = clamp(sp.creationLevel ?? base.level, 1, 40);
  base.seed = Number.isFinite(Number(sp.seed)) ? Math.trunc(Number(sp.seed)) : 0;
  base.count = clamp(sp.count ?? 1, 1, 9999);
  base.rarity = clamp(sp.rarity ?? base.rarity, 0, 3);
  base.storedPotential = clamp(sp.points ?? 0, 0, 999);
  base.fusionLinks = clamp(sp.links ?? 0, 0, 2);
  base.facet = facet;
  base.affixes = affixes;
  base.gems = gems;
  if (runes.length) base.runes = runes;
  const sockets = socketSettings(base);
  setSocketCount(base, clamp(sp.sockets ?? sockets.count, sockets.min, sockets.max), sockets);
  return { kind: 'design', freeMode: Boolean(sp.freeMode), draft: base };
}

async function syncServerPresets(silent = false) {
  try {
    const res = await api.getForgePresets();
    if (Array.isArray(res?.presets)) {
      state.serverPresets = res.presets;
      state.presetsSynced = true;
      renderPresetsList();
      if (!silent) showToast(t(`已同步 ${res.presets.length} 个服务端预设`, `Synced ${res.presets.length} server preset(s)`), 'ok');
    }
  } catch {
    if (!silent) showToast(t('服务端预设同步失败，显示本地缓存', 'Server preset sync failed; showing local cache'), 'error');
  }
}

function getAllPresetsForView() {
  const list = [];
  for (const sp of state.serverPresets) {
    list.push({ source: 'server', id: sp.id, kind: sp.kind || (sp.guid === '0' ? 'template' : 'design'), name: sp.name, raw: sp });
  }
  for (let i = 0; i < state.presets.length; i++) {
    const lp = state.presets[i];
    list.push({ source: 'local', localIdx: i, kind: lp.kind || 'design', name: lp.name, draft: lp.draft, raw: lp });
  }
  return list;
}

function renderPresetsList() {
  const box = $('presetList');
  if (!box) return;
  clearEl(box);
  const all = getAllPresetsForView();
  if (!all.length) {
    box.appendChild(el('div', {
      className: 'gear-empty',
      textContent: t('暂无已保存预设 · 定制好装备后可存为整装或跨装备通用模板', 'No presets saved yet'),
    }));
    return;
  }
  all.forEach((entry, idx) => {
    const isTpl = entry.kind === 'template';
    const metaInfo = entry.source === 'server'
      ? `Lv.${entry.raw.level ?? 40} · ${forgeRarityLabel(entry.raw.rarity ?? 0)}`
      : `Lv.${entry.draft?.level ?? 40} · ${forgeRarityLabel(entry.draft?.rarity ?? 0)}`;
    const card = el('div', { className: 'preset-card' }, [
      el('div', { className: 'preset-card-head' }, [
        el('strong', { textContent: entry.name || t(`预设 #${idx + 1}`, `Preset #${idx + 1}`) }),
        el('span', {
          className: `preset-kind-badge${isTpl ? ' is-template' : ''}`,
          textContent: isTpl ? t('通用模板', 'Template') : (entry.source === 'server' ? t('服务端', 'Synced') : t('本地', 'Local')),
        }),
        el('span', { className: 'mini-count tabular', textContent: metaInfo }),
      ]),
      el('div', { className: 'preset-actions' }, [
        el('button', {
          type: 'button',
          className: 'btn-mini',
          textContent: isTpl ? t('套用到当前装备', 'Apply Template') : t('载入', 'Load'),
          dataset: { sfx: 'tap' },
          onClick: () => {
            if (entry.source === 'server') {
              const converted = serverPresetToDraft(entry.raw);
              if (converted.freeMode && state.strictMode) {
                state.strictMode = false;
              }
              if (converted.kind === 'template') {
                if (!state.draft) {
                  showToast(t('请先选择一件目标装备再套用模板', 'Select a target item first'), 'error');
                  return;
                }
                state.draft.affixes = cloneDraft(converted.affixes);
                state.draft.facet = cloneDraft(converted.facet);
                if (converted.gems.length) {
                  const prof = getProfile(state.draft.itemGuid);
                  state.draft.gems = converted.gems.map((g) => {
                    const resolved = state.engine?.resolveGemEnchantment?.(g.gemGuid, prof);
                    return { ...g, enchGuid: g.enchGuid && g.enchGuid !== '0' ? g.enchGuid : String(resolved?.guid || '0') };
                  });
                }
                renderAll();
                showToast(t(`已套用通用模板「${entry.name}」`, `Applied template "${entry.name}"`), 'ok');
                return;
              }
              state.draft = cloneDraft(converted.draft);
              state.mode = 'new';
              state.baselineDraft = createDraftFromCatalogItem(state.draft);
              state.selectedAffixIndex = -1;
              setLeftMode('new');
              renderAll();
              showToast(t(`已载入预设「${entry.name}」`, `Loaded preset "${entry.name}"`), 'ok');
              return;
            }
            const p = entry.raw;
            if (p.draft) {
              state.draft = cloneDraft(p.draft);
              const sockets = socketSettings(state.draft);
              // v0.4.0 presets saved the selected total in the potential field.
              const oldTotal = sockets.unique && state.draft.potentialGemSlots;
              setSocketCount(state.draft, oldTotal || sockets.count, sockets);
              state.mode = state.draft.mode === 'edit' && state.draft.itemRef ? 'edit' : 'new';
              const live = liveDraftItem(state.draft);
              state.baselineDraft = live ? normalizeDraftFromBagItem(live) : createDraftFromCatalogItem(state.draft);
              state.selectedAffixIndex = -1;
              if (sockets.unique) {
                state.draft.rarity = state.baselineDraft.rarity;
                if (!live && !state.draft.affixes?.length) state.draft.affixes = cloneDraft(state.baselineDraft.affixes);
              }
              setLeftMode(state.mode);
              renderAll();
              showToast(t(`已载入预设「${p.name}」`, `Loaded preset "${p.name}"`), 'ok');
            }
          },
        }),
        el('button', {
          type: 'button',
          className: 'btn-mini',
          textContent: t('删除', 'Delete'),
          dataset: { sfx: 'tap' },
          onClick: async () => {
            if (entry.source === 'server') {
              try {
                await api.deleteForgePreset(entry.id);
                state.serverPresets = state.serverPresets.filter((x) => x.id !== entry.id);
                renderPresetsList();
                showToast(t('已删除服务端预设', 'Deleted server preset'), 'ok');
              } catch { /* api toast */ }
            } else {
              const next = state.presets.slice();
              next.splice(entry.localIdx, 1);
              savePresets(next);
              renderPresetsList();
            }
          },
        }),
      ]),
    ]);
    box.appendChild(card);
  });
}

// ==================== SELECTION & ACTIONS ====================
function setLeftMode(mode) {
  state.mode = mode;
  $('btnModeEdit')?.setAttribute('aria-selected', mode === 'edit' ? 'true' : 'false');
  $('btnModeNew')?.setAttribute('aria-selected', mode === 'new' ? 'true' : 'false');
  $('btnModeTransform')?.setAttribute('aria-selected', mode === 'transform' ? 'true' : 'false');
  $('leftPaneEdit').hidden = mode !== 'edit';
  $('leftPaneNew').hidden = mode === 'edit';
  if (mode === 'transform' && state.sourceItem && state.sourceItem.refIndex !== undefined) {
    state.transformSourceItem = state.sourceItem;
  }
}

function tryApplyPendingSelect() {
  if (!state.pendingSelectRef || !state.bagGear.length) return false;
  const targetIdx = Number(state.pendingSelectRef.refIndex);
  const targetVer = Number(state.pendingSelectRef.refVersion);
  const match = state.bagGear.find(
    (it) => Number(it.refIndex) === targetIdx && Number(it.refVersion) === targetVer
  );
  if (!match) return false;
  state.pendingSelectRef = null;
  selectBagItem(match);
  return true;
}

function selectBagItem(item) {
  state.mode = 'edit';
  state.sourceItem = item;
  state.transformSourceItem = item;
  state.selectedAffixIndex = -1;
  state.draft = normalizeDraftFromBagItem(item);
  state.baselineDraft = cloneDraft(state.draft);
  setLeftMode('edit');
  if (window.innerWidth <= 980) setMobilePane('center');
  renderAll();
}

function selectCatalogItem(item) {
  const isTx = state.mode === 'transform';
  state.mode = isTx ? 'transform' : 'new';
  if (!isTx) state.sourceItem = item;
  state.selectedAffixIndex = -1;
  state.draft = createDraftFromCatalogItem(
    item,
    isTx ? 'transform' : 'grant_and_forge',
    isTx ? state.transformSourceItem : null
  );
  state.baselineDraft = cloneDraft(state.draft);
  setLeftMode(state.mode);
  if (window.innerWidth <= 980) setMobilePane('center');
  renderAll();
}

async function applyForgeChanges() {
  if (!state.draft || state.applying) return;
  const val = validateCurrentDraft();
  if (val.errors.length > 0) {
    playSfx('error');
    showToast(normalizeIssueText(val.errors[0]), 'error');
    return;
  }

  state.applying = true;
  renderActionBar();
  try {
    const d = state.draft;
    const sockets = socketSettings(d);
    const hasValidFacet = Boolean(d.facet && d.facet.guid && String(d.facet.guid) !== '0');
    const apiMode = state.mode === 'edit' ? 'edit' : state.mode === 'transform' ? 'transform' : 'grant_and_forge';
    const payload = {
      mode: apiMode,
      freeMode: !state.strictMode,
      refIndex: (apiMode === 'edit' || apiMode === 'transform') && d.itemRef ? Number(d.itemRef.refIndex) : undefined,
      refVersion: (apiMode === 'edit' || apiMode === 'transform') && d.itemRef ? Number(d.itemRef.refVersion) : undefined,
      expectedGuid: String(d.expectedGuid || d.itemGuid),
      targetGuid: String(d.targetGuid || d.itemGuid),
      level: Number(d.level),
      rarity: Number(d.rarity),
      repairDurability: Boolean(d.repairDurability),
      ...(sockets.unique
        ? (sockets.max ? { extraGemSlots: Math.max(0, Math.min(3, sockets.count - sockets.baseUnique)) } : {})
        : { potentialGemSlots: sockets.count, fusionLinks: Number(d.fusionLinks), storedPotential: Number(d.storedPotential) }),
      hasFacet: hasValidFacet,
      affixes: (d.affixes || []).map((a) => ({
        guid: String(a.guid),
        level: Number(a.level),
        exaltStacks: Number(a.exaltStacks),
      })),
      gems: (d.gems || []).map((g) => ({
        gemGuid: String(g.gemGuid),
        enchGuid: String(g.enchGuid || '0'),
        level: clamp(g.level ?? 0, 0, 10),
        exaltStacks: Number(g.exaltStacks || 0),
      })),
      runes: (d.runes || []).map((r, i) => ({
        slot: Number(r.slot ?? i),
        runeGuid: String(r.runeGuid || '0'),
        unlocked: Boolean(r.unlocked),
      })),
    };
    if (d.creationLevel !== undefined && d.creationLevel !== state.baselineDraft?.creationLevel) {
      payload.creationLevel = clamp(d.creationLevel, 1, 40);
    }
    if (d.seed !== undefined && d.seed !== state.baselineDraft?.seed) {
      payload.seed = Math.trunc(Number(d.seed) || 0);
    }
    if (d.customDurability != null) {
      payload.durability = clamp(Math.trunc(Number(d.customDurability) || 0), 0, 100000);
    }
    if (d.count > 1) {
      payload.count = clamp(Math.trunc(Number(d.count) || 1), 1, 9999);
    }
    if (apiMode === 'transform') {
      payload.clearIncompatibleRunes = d.clearIncompatibleRunes !== false;
    }
    if (getProfile(d.itemGuid)?.cat === TOOL_CAT) {
      for (const key of ['gems', 'runes', 'potentialGemSlots', 'storedPotential', 'fusionLinks', 'hasFacet']) delete payload[key];
    }
    // Socket reclamation must let the host recheck occupancy. An explicit
    // empty gem list would also clear gems inserted after opening the draft.
    if (apiMode === 'edit' && !sockets.unique && sockets.count < state.baselineDraft?.potentialGemSlots &&
        JSON.stringify(d.gems) === JSON.stringify(state.baselineDraft.gems)) delete payload.gems;
    if (sockets.unique) {
      // A catalog preview is not an instruction to replace the game's rolls.
      // On existing items compare to the original selection, not a later
      // inventory snapshot that may already contain a different gem.
      for (const field of ['affixes', 'gems', 'runes']) {
        if (JSON.stringify(state.baselineDraft?.[field]) === JSON.stringify(d[field])) delete payload[field];
      }
      if (payload.mode === 'edit' && d.extraGemSlots === state.baselineDraft?.extraGemSlots) delete payload.extraGemSlots;
    }
    if (sockets.unique && payload.mode === 'grant_and_forge') {
      // The game creates these fields. Blank editor defaults must not erase them.
      if (!payload.affixes?.length) delete payload.affixes;
      if (!payload.gems?.length) delete payload.gems;
      payload.runes = (payload.runes || []).filter(r => r.runeGuid !== '0');
      if (!payload.runes.length) delete payload.runes;
    }
    if (payload.hasFacet) {
      payload.facet = {
        guid: String(d.facet.guid),
        level: Number(d.facet.level),
        exaltStacks: Number(d.facet.exaltStacks),
      };
    }
    await api.customizeGear(payload);
    playSfx('success');
    showToast(
      apiMode === 'edit'
        ? t('改造已排队，请在背包中确认结果', 'Gear edit queued. Check your inventory.')
        : apiMode === 'transform'
        ? t('模板替换已排队，请在背包中确认结果', 'Item template replacement queued. Check your inventory.')
        : t('锻造已排队，请在背包中确认结果', 'Forge request queued. Check your inventory.'),
      'ok'
    );
  } catch (err) {
    playSfx('error');
    showToast(err?.message || t('锻造应用失败', 'Failed to apply forge'), 'error');
  } finally {
    state.applying = false;
    renderActionBar();
  }
}

async function saveCurrentPreset(customName, kind = 'design') {
  if (!state.draft) return;
  const prof = getProfile(state.draft.itemGuid);
  const name = (customName || '').trim() || `${itemDisplayName(prof, 'Gear')} Lv.${state.draft.level}`;
  const serverObj = draftToServerPreset(state.draft, name, kind);
  try {
    await api.saveForgePreset(serverObj);
    await syncServerPresets(true);
    playSfx('success');
    showToast(t(`已保存至服务端预设「${name}」`, `Saved synced preset "${name}"`), 'ok');
    return;
  } catch {
    // Offline fallback to localStorage
  }
  const next = [{ name, kind, savedAt: Date.now(), draft: cloneDraft(state.draft) }, ...state.presets];
  savePresets(next);
  renderPresetsList();
  playSfx('success');
  showToast(t(`已保存本地预设「${name}」`, `Saved local preset "${name}"`), 'ok');
}

// ==================== QUICK JUMP (Ctrl+K) ====================
function openQuickJump() {
  const dlg = $('quickJumpDialog');
  if (!dlg) return;
  dlg.showModal();
  const input = $('quickJumpInput');
  input.value = '';
  renderQuickJump('');
  input.focus();
}

function renderQuickJump(query) {
  const box = $('quickJumpResults');
  if (!box) return;
  clearEl(box);
  const q = query.trim().toLowerCase();
  const matches = [];
  for (const it of state.bagGear) {
    const nm = itemDisplayName(it);
    if (!q || nm.toLowerCase().includes(q) || String(it.nameEn || '').toLowerCase().includes(q)) {
      matches.push({ kind: 'bag', item: it, label: nm });
    }
    if (matches.length >= 25) break;
  }
  for (const it of state.catalogGear) {
    const nm = itemDisplayName(it);
    if (!q || nm.toLowerCase().includes(q) || String(it.nameEn || '').toLowerCase().includes(q)) {
      matches.push({ kind: 'cat', item: it, label: nm });
    }
    if (matches.length >= 60) break;
  }
  for (const m of matches) {
    const isBag = m.kind === 'bag';
    box.appendChild(el('button', {
      type: 'button',
      className: 'pick-row',
      dataset: { sfx: 'tap' },
      onClick: () => {
        $('quickJumpDialog').close();
        if (isBag) selectBagItem(m.item);
        else selectCatalogItem(m.item);
      },
    }, [
      el('img', {
        className: 'pick-icon',
        src: resolveItemIcon(isBag ? m.item.itemGuid : m.item.guid, m.item.iconIndex),
        alt: '',
      }),
      el('div', { className: 'pick-body' }, [
        el('div', { className: 'pick-title', textContent: m.label }),
        el('div', { className: 'pick-sub', textContent: isBag ? t(`背包装备 · Lv.${m.item.level ?? 1}`, `Bag · Lv.${m.item.level ?? 1}`) : t('图鉴装备 (全新锻造)', 'Catalog (Forge New)') }),
      ]),
    ]));
  }
}

// ==================== MASTER RENDER ====================
function renderAll() {
  renderConnectionPill();
  renderPaperdoll();
  renderBagGearGrid();
  renderCatalogFilters();
  renderCatalogGrid();
  renderTooltipCard();
  renderActionBar();
  renderBaseTab();
  renderAffixPicker();
  renderRunePicker();
  renderGemPicker();
  renderPresetsList();
}

// ==================== EVENTS ====================
function bindEvents() {
  $('btnForgeLang').addEventListener('click', () => {
    setLang(getLang() === 'en' ? 'zh' : 'en');
    applyStaticLang();
  });

  $('btnForgeSfx').addEventListener('click', () => {
    if (window.NrfwSfx) {
      const on = window.NrfwSfx.toggle();
      syncSfxButton();
      showToast(soundToggleToast(on), 'info');
    }
  });

  $('btnForgePin').addEventListener('click', () => {
    $('forgePinInput').value = api.getPin();
    $('forgePinError').hidden = true;
    $('forgePinDialog').showModal();
  });
  $('btnForgePinCancel').addEventListener('click', () => $('forgePinDialog').close());
  $('btnForgePinClear').addEventListener('click', () => {
    api.clearPin();
    syncNavLinks();
    $('forgePinDialog').close();
    api.connectSSE();
  });
  $('forgePinForm').addEventListener('submit', async (e) => {
    e.preventDefault();
    api.setPin($('forgePinInput').value);
    syncNavLinks();
    try {
      await api.getInfo();
      await api.loadCatalogs();
      rebuildCatalogGearList();
      $('forgePinDialog').close();
      api.connectSSE();
      renderAll();
    } catch (err) {
      $('forgePinError').hidden = false;
      $('forgePinError').textContent = err?.message || t('PIN 验证失败', 'Invalid PIN');
    }
  });

  $('btnModeEdit').addEventListener('click', () => { setLeftMode('edit'); renderAll(); });
  $('btnModeNew').addEventListener('click', () => { setLeftMode('new'); renderAll(); });
  $('btnModeTransform')?.addEventListener('click', () => { setLeftMode('transform'); renderAll(); });
  $('selectCatalogWeaponClass')?.addEventListener('change', (e) => {
    state.catalogWeaponClass = e.target.value || 'all';
    state.catalogLimit = CATALOG_PAGE_SIZE;
    renderCatalogGrid();
  });
  $('selectCatalogCharClass')?.addEventListener('change', (e) => {
    state.catalogCharClass = e.target.value || 'all';
    state.catalogLimit = CATALOG_PAGE_SIZE;
    renderCatalogGrid();
  });
  $('btnRefreshBag').addEventListener('click', () => {
    api.refreshBag().catch(() => {});
  });
  const topRef = $('btnTopRefresh');
  if (topRef) {
    topRef.addEventListener('click', () => {
      api.refreshBag().catch(() => {});
      showToast(t('正在刷新背包…', 'Refreshing bag…'), 'info');
    });
  }

  for (const btn of document.querySelectorAll('.cfg-tab')) {
    btn.addEventListener('click', () => setConfigTab(btn.dataset.cfgTab));
  }
  for (const btn of document.querySelectorAll('.mobile-stage-btn')) {
    btn.addEventListener('click', () => setMobilePane(btn.dataset.mobilePane));
  }

  $('inputBagGearSearch').addEventListener('input', (e) => {
    state.bagSearch = e.target.value;
    renderBagGearGrid();
  });
  $('inputCatalogSearch').addEventListener('input', (e) => {
    state.catalogSearch = e.target.value;
    state.catalogLimit = CATALOG_PAGE_SIZE;
    renderCatalogGrid();
  });
  $('btnCatalogMore').addEventListener('click', () => {
    state.catalogLimit += CATALOG_PAGE_SIZE;
    renderCatalogGrid();
  });

  // Base tab controls
  const syncLevel = (val) => {
    if (!state.draft) return;
    const prof = getProfile(state.draft.itemGuid);
    const maxLv = state.strictMode ? Number(prof?.capabilities?.normalMaxLevel ?? 34) : 40;
    const effMax = state.strictMode && state.engine?.isItemUpgradeable?.(prof) ? maxLv : 40;
    state.draft.level = clamp(val, 1, effMax);
    renderTooltipCard();
    renderActionBar();
    $('readoutLevel').textContent = `Lv. ${state.draft.level}`;
    $('rangeForgeLevel').value = String(state.draft.level);
    $('inputForgeLevel').value = String(state.draft.level);
    if ($('levelTierBtns')) {
      for (const btn of $('levelTierBtns').querySelectorAll('button[data-lvl-preset]')) {
        btn.setAttribute('aria-pressed', Number(btn.dataset.lvlPreset) === state.draft.level ? 'true' : 'false');
      }
    }
  };
  $('rangeForgeLevel').addEventListener('input', (e) => syncLevel(e.target.value));
  $('inputForgeLevel').addEventListener('change', (e) => syncLevel(e.target.value));
  if ($('levelTierBtns')) {
    for (const btn of $('levelTierBtns').querySelectorAll('button[data-lvl-preset]')) {
      btn.addEventListener('click', () => syncLevel(btn.dataset.lvlPreset));
    }
  }

  const syncStored = (val) => {
    if (!state.draft) return;
    state.draft.storedPotential = clamp(val, 0, 999);
    $('readoutStoredPot').textContent = String(state.draft.storedPotential);
    $('rangeStoredPotential').value = String(state.draft.storedPotential);
    $('inputStoredPotential').value = String(state.draft.storedPotential);
    renderTooltipCard();
  };
  $('rangeStoredPotential').addEventListener('input', (e) => syncStored(e.target.value));
  $('inputStoredPotential').addEventListener('change', (e) => syncStored(e.target.value));

  $('chkRepairDurability').addEventListener('change', (e) => {
    if (state.draft) state.draft.repairDurability = Boolean(e.target.checked);
    renderTooltipCard();
  });
  $('chkClearIncompatRunes')?.addEventListener('change', (e) => {
    if (state.draft) state.draft.clearIncompatibleRunes = Boolean(e.target.checked);
  });
  $('inputCreationLevel')?.addEventListener('change', (e) => {
    if (!state.draft) return;
    state.draft.creationLevel = clamp(e.target.value, 1, 40);
    e.target.value = String(state.draft.creationLevel);
  });
  $('inputItemSeed')?.addEventListener('change', (e) => {
    if (!state.draft) return;
    state.draft.seed = Math.trunc(Number(e.target.value) || 0);
    e.target.value = String(state.draft.seed);
  });
  $('btnRerollSeed')?.addEventListener('click', () => {
    if (!state.draft) return;
    const nextSeed = Math.floor(Math.random() * 2147483647);
    state.draft.seed = nextSeed;
    if ($('inputItemSeed')) $('inputItemSeed').value = String(nextSeed);
    playSfx('tap');
  });
  $('inputCustomDurability')?.addEventListener('change', (e) => {
    if (!state.draft) return;
    state.draft.customDurability = clamp(Math.trunc(Number(e.target.value) || 0), 0, 100000);
    state.draft.repairDurability = false;
    $('chkRepairDurability').checked = false;
    e.target.value = String(state.draft.customDurability);
    renderTooltipCard();
  });
  $('inputStackCount')?.addEventListener('change', (e) => {
    if (!state.draft) return;
    state.draft.count = clamp(Math.trunc(Number(e.target.value) || 1), 1, 9999);
    e.target.value = String(state.draft.count);
  });

  $('btnClearFacet').addEventListener('click', () => {
    if (state.draft) state.draft.facet = null;
    renderAll();
  });
  $('inputFacetSearch').addEventListener('input', (e) => {
    state.facetSearch = e.target.value;
    renderFacetList();
  });

  // Affix / Rune / Gem pickers
  $('btnQuickAddAffix').addEventListener('click', beginAddingAffixes);
  $('inputAffixSearch').addEventListener('input', (e) => {
    state.affixSearch = e.target.value;
    renderAffixPicker();
  });
  $('chkShowIncompatAffix').addEventListener('change', (e) => {
    state.showIncompatAffix = Boolean(e.target.checked);
    renderAffixPicker();
  });
  $('chkShowRetiredAffix')?.addEventListener('change', (e) => {
    state.showRetiredAffix = Boolean(e.target.checked);
    renderAffixPicker();
  });
  $('inputRuneSearch').addEventListener('input', (e) => {
    state.runeSearch = e.target.value;
    renderRunePicker();
  });
  $('chkShowIncompatRune').addEventListener('change', (e) => {
    state.showIncompatRune = Boolean(e.target.checked);
    renderRunePicker();
  });
  $('inputGemSearch').addEventListener('input', (e) => {
    state.gemSearch = e.target.value;
    renderGemPicker();
  });
  $('chkShowIncompatGem').addEventListener('change', (e) => {
    state.showIncompatGem = Boolean(e.target.checked);
    renderGemPicker();
  });

  // Action Bar
  const setStrictMode = (strict) => {
    state.strictMode = Boolean(strict);
    state.selectedAffixIndex = -1;
    renderAll();
  };
  $('chkStrictMode').addEventListener('change', (e) => setStrictMode(e.target.checked));
  $('btnRuleVanilla')?.addEventListener('click', () => setStrictMode(true));
  $('btnRuleFree')?.addEventListener('click', () => setStrictMode(false));
  $('btnApplyForge').addEventListener('click', applyForgeChanges);
  $('btnMaxExalt').addEventListener('click', () => {
    if (!state.draft) return;
    if (state.engine && typeof state.engine.maximizeDraft === 'function') {
      state.draft = state.engine.maximizeDraft(state.draft);
    } else {
      state.draft.level = 40;
      for (const af of state.draft.affixes || []) { af.level = 10; af.exaltStacks = 3; }
      for (const gm of state.draft.gems || []) { gm.exaltStacks = 3; }
      if (state.draft.facet) { state.draft.facet.level = 10; state.draft.facet.exaltStacks = 3; }
    }
    playSfx('primary');
    renderAll();
  });
  $('btnCopyBuild')?.addEventListener('click', () => {
    if (!state.draft) return;
    state.copiedBuild = {
      rarity: state.draft.rarity,
      level: state.draft.level,
      facet: cloneDraft(state.draft.facet),
      affixes: cloneDraft(state.draft.affixes),
      gems: cloneDraft(state.draft.gems),
      runes: cloneDraft(state.draft.runes),
      fusionLinks: state.draft.fusionLinks,
      potentialGemSlots: state.draft.potentialGemSlots,
      extraGemSlots: state.draft.extraGemSlots,
    };
    try {
      navigator.clipboard?.writeText(JSON.stringify(state.copiedBuild, null, 2)).catch(() => {});
    } catch { /* ignore */ }
    renderActionBar();
    showToast(t('已复制当前配装（可切到其他装备粘贴）', 'Build copied — paste onto any gear'), 'ok');
  });
  $('btnPasteBuild')?.addEventListener('click', () => {
    if (!state.draft || !state.copiedBuild) return;
    const cb = state.copiedBuild;
    const prof = getProfile(state.draft.itemGuid);
    state.draft.level = cb.level;
    if (!state.strictMode || !prof?.isUnique) state.draft.rarity = cb.rarity;
    state.draft.facet = cloneDraft(cb.facet);
    state.draft.affixes = cloneDraft(cb.affixes);
    if (cb.gems?.length) {
      state.draft.gems = cb.gems.map((g) => {
        const resolved = state.engine?.resolveGemEnchantment?.(g.gemGuid, prof);
        return { ...g, enchGuid: state.strictMode && resolved ? String(resolved.guid) : g.enchGuid };
      });
    }
    if (prof?.canHaveRunes && cb.runes?.length) {
      state.draft.runes = cloneDraft(cb.runes);
    }
    if (state.strictMode && state.engine?.autoNormalizeDraft) {
      const norm = state.engine.autoNormalizeDraft(state.draft, { strict: true });
      state.draft = norm?.draft || state.draft;
    }
    playSfx('success');
    renderAll();
    showToast(t('已粘贴配装到当前装备', 'Pasted build onto current item'), 'ok');
  });
  $('btnAutoFix').addEventListener('click', () => {
    if (!state.draft) return;
    if (state.engine && typeof state.engine.autoNormalizeDraft === 'function') {
      const norm = state.engine.autoNormalizeDraft(cloneDraft(state.draft), { strict: state.strictMode });
      state.draft = norm?.draft || norm || state.draft;
      playSfx('success');
      const count = (norm?.changesZh || []).length;
      showToast(
        count > 0
          ? t(`已自动修正 ${count} 项不兼容配置`, `Auto-normalized ${count} rule item(s)`)
          : t('当前已符合工坊规则', 'Already passes forge checks'),
        'ok'
      );
      renderAll();
    }
  });
  $('btnSavePresetQuick').addEventListener('click', () => saveCurrentPreset('', 'design'));
  $('btnResetDraft').addEventListener('click', () => {
    if (state.baselineDraft) {
      state.draft = cloneDraft(state.baselineDraft);
      renderAll();
      showToast(t('已重置为初始状态', 'Draft reset'), 'info');
    }
  });

  // Presets tab (Server-synced unified designs + templates + JSON I/O)
  $('btnPresetSave').addEventListener('click', () => {
    saveCurrentPreset($('inputPresetName').value, 'design');
    $('inputPresetName').value = '';
  });
  $('btnPresetSaveTemplate')?.addEventListener('click', () => {
    saveCurrentPreset($('inputPresetName').value, 'template');
    $('inputPresetName').value = '';
  });
  $('btnPresetSync')?.addEventListener('click', () => syncServerPresets(false));
  $('btnPresetExport').addEventListener('click', () => {
    const payload = {
      presets: [
        ...state.serverPresets,
        ...state.presets.map((p) => (p.draft ? draftToServerPreset(p.draft, p.name || 'Preset', p.kind || 'design') : p)),
      ],
    };
    const blob = new Blob([JSON.stringify(payload, null, 2)], { type: 'application/json' });
    const a = document.createElement('a');
    a.href = URL.createObjectURL(blob);
    a.download = 'nrfw_forge_presets.json';
    a.click();
    URL.revokeObjectURL(a.href);
  });
  $('btnPresetImport').addEventListener('click', () => $('inputPresetFile').click());
  $('inputPresetFile').addEventListener('change', async (e) => {
    const file = e.target.files?.[0];
    if (!file) return;
    try {
      const parsed = JSON.parse(await file.text());
      const arr = Array.isArray(parsed) ? parsed : (Array.isArray(parsed?.presets) ? parsed.presets : [parsed]);
      const normalizedForServer = arr
        .filter((x) => x && typeof x === 'object')
        .map((x) => (x.draft ? draftToServerPreset(x.draft, x.name || 'Imported', x.kind || 'design') : x));
      try {
        await api.importForgePresets(normalizedForServer, true);
        await syncServerPresets(true);
        showToast(t(`已导入并同步 ${normalizedForServer.length} 个预设`, `Imported & synced ${normalizedForServer.length} preset(s)`), 'ok');
      } catch {
        savePresets([...arr, ...state.presets]);
        renderPresetsList();
        showToast(t(`已导入 ${arr.length} 个本地预设`, `Imported ${arr.length} local preset(s)`), 'ok');
      }
    } catch {
      showToast(t('JSON 文件解析失败', 'Invalid JSON preset file'), 'error');
    }
    e.target.value = '';
  });

  // Quick Jump (Ctrl+K)
  $('btnQuickJump').addEventListener('click', openQuickJump);
  $('btnQuickJumpClose').addEventListener('click', () => $('quickJumpDialog').close());
  $('quickJumpInput').addEventListener('input', (e) => renderQuickJump(e.target.value));
  document.addEventListener('keydown', (e) => {
    if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'k') {
      e.preventDefault();
      openQuickJump();
    }
  });

  // API events
  api.on('status', () => renderConnectionPill());
  api.on('snapshot', (snap) => {
    state.snapshot = snap;
    rebuildBagGearList();
    tryApplyPendingSelect();
    if (!state.draft && state.bagGear.length > 0 && state.mode === 'edit') {
      const firstEq = state.bagGear.find((it) => it.equipped) || state.bagGear[0];
      state.sourceItem = firstEq;
      state.draft = normalizeDraftFromBagItem(firstEq);
      state.baselineDraft = cloneDraft(state.draft);
    }
    renderAll();
  });
  api.on('auth-required', () => {
    renderConnectionPill();
    $('forgePinDialog').showModal();
  });
}

// ==================== RULES LOADER ====================
async function loadRulesEngine() {
  const alertEl = $('forgeBannerAlert');
  try {
    const [rulesRes, mod] = await Promise.all([
      fetch('./forge_rules.json', { cache: 'no-store' }),
      import('./rules_engine.js'),
    ]);
    if (!rulesRes.ok) throw new Error(`forge_rules.json HTTP ${rulesRes.status}`);
    state.rules = await rulesRes.json();
    if (typeof mod.createRulesEngine === 'function') {
      state.engine = mod.createRulesEngine(state.rules);
    }
    if (alertEl) alertEl.hidden = true;
  } catch (err) {
    state.rulesError = String(err?.message || err);
    if (alertEl) {
      alertEl.hidden = false;
      alertEl.textContent = t(
        `规则库尚未就绪（${state.rulesError}）· 当前以基础预览模式运行`,
        `Rules engine unavailable (${state.rulesError}) · running in basic preview mode`
      );
    }
  }
}

// ==================== BOOT ====================
function initEmbedAndLang() {
  try {
    const params = new URLSearchParams(window.location.search || '');
    if (params.get('embed') === '1') {
      document.body.classList.add('is-embedded');
    }
    const langParam = (params.get('lang') || '').toLowerCase();
    if (langParam === 'en' || langParam === 'zh') {
      setLang(langParam);
    }
    const selParam = params.get('selectRef') || '';
    if (selParam) {
      const parts = selParam.split(':');
      if (parts.length === 2) {
        const refIndex = parseInt(parts[0], 10);
        const refVersion = parseInt(parts[1], 10);
        if (Number.isFinite(refIndex) && Number.isFinite(refVersion) && refIndex >= 0) {
          state.pendingSelectRef = { refIndex, refVersion };
        }
      }
    }
  } catch {
    // ignore URL parsing errors
  }

  window.__nrfwSetLang = (lang) => {
    setLang(lang === 'en' ? 'en' : 'zh');
    applyStaticLang();
  };

  window.__nrfwSelectItem = (refIndex, refVersion) => {
    const idx = Number(refIndex);
    const ver = Number(refVersion);
    if (!Number.isFinite(idx) || !Number.isFinite(ver) || idx < 0) return;
    state.pendingSelectRef = { refIndex: idx, refVersion: ver };
    if (!tryApplyPendingSelect()) {
      setLeftMode('edit');
    }
  };
}

async function boot() {
  initEmbedAndLang();
  applyPinFromStorage();
  applyStaticSprites();
  applyStaticLang();
  bindEvents();

  await loadRulesEngine();

  try {
    await api.getInfo();
  } catch {
    // offline or auth required handled gracefully
  }

  try {
    await api.loadCatalogs();
    rebuildCatalogGearList();
  } catch {
    // ignore if offline
  }

  // Fallback catalog from forge_rules.json when offline
  if (!state.catalogGear.length && state.rules?.items) {
    const itemsArr = Array.isArray(state.rules.items) ? state.rules.items : Object.values(state.rules.items);
    state.catalogGear = itemsArr
      .map((it) => ({ ...it, cat: catToNumber(it?.cat) }))
      .filter((it) => forgeableCategory(it.cat, it.guid));
  }

  renderAll();
  api.connectSSE();
  // Silently pull server-synced unified forge presets when online
  syncServerPresets(true).catch(() => {});
}

boot();
