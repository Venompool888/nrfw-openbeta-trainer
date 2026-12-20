/*
 * ============================================================================
 * Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
 * NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
 * Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
 *                    https://pan.quark.cn/s/1815c6081126
 * Free non-commercial sharing & derivative works are permitted ONLY if 100%
 * free with full MoonKnight / Venompool888 attribution preserved. Commercial
 * use, monetization, resale, paid bundling, or removing author attribution
 * (manually or via automated/AI tools) is strictly prohibited.
 * See LICENSE and NOTICE in the repository root.
 * ============================================================================
 */

import {
  AUTHOR_DISPLAY,
  FREEWARE_BANNER_ZH,
  FREEWARE_BANNER_EN,
  FOOTER_STAMP_ZH,
  FOOTER_STAMP_EN,
  UPDATES_COPYRIGHT_ZH,
  UPDATES_COPYRIGHT_EN,
  GITHUB_URL,
  QUARK_TRAINER_URL,
  QUARK_ZH_URL,
} from '../shared/provenance.js';
import {
  initSprites,
  spriteUrl,
  itemIconUrl,
  classIconUrl,
} from '../shared/sprites.js';
import {
  getLang,
  setLang,
  t,
  rarityName,
  itemCatName,
  affixTypeName,
  shortcutKindShort,
  shortcutKindLong,
  compassDirection,
  formatHeightDelta,
  BAG_FILTER_TABS,
  matchesBagFilter,
  soundToggleLabel,
  soundToggleToast,
} from '../shared/i18n.js';
import { TrainerApiClient, PERSONAL_TOGGLES, itemTarget, canUseShortcut, shortcutViewKey } from '../shared/api.js';

// ==================== CONSTANTS & HELPERS ====================
const HOST_STORAGE_KEY = 'nrfw_host_override';
const KEEP_SCREEN_KEY = 'nrfw_keep_screen_on';
const PAGE_SIZE = 60;
const MAX_AFFIXES = 6;
const TOGGLE_KEYS = [...PERSONAL_TOGGLES, 'freeUpgrades'];
const QOL_KEYS = [
  'infinitePoise',
  'ignoreItemReqs',
  'ignoreTraitReqs',
  'keepItemsOnDeath',
  'forceTornDrops',
  'losslessFishing',
  'rareOnlyFishing',
  'instagib',
];

const RARITY_COLORS = ['#CBC3B6', '#74B2FA', '#C484F8', '#E6B458'];
const RARITY_BG_SPRITES = ['SlotBgNormal', 'SlotBgMagical', 'SlotBgPlagued', 'SlotBgUnique'];

const SHORTCUT_KIND_COLORS = {
  1: '#E5C07B', 2: '#E5C07B',
  3: '#DEBE78',
  4: '#6CB4FF', 12: '#6CB4FF',
  9: '#C88AFF',
  5: '#56B6C2', 6: '#56B6C2', 7: '#56B6C2', 8: '#56B6C2', 11: '#56B6C2',
  10: '#E09060',
};

const AFFIX_TYPE_COLORS = {
  2: '#E06C75',
  3: '#61AFEF',
  4: '#EEC264',
  5: '#56B6C2',
  6: '#98C379',
};

const DEFAULT_MAP_PROJ = {
  scale: 0.0011767578,
  offsetU: 0.2675781250,
  offsetV: 0.6894531250,
  mapWidth: 1024,
  mapHeight: 1024,
};

const FINLEY_RING_CIRCUMFERENCE = 2 * Math.PI * 44;
const PREFERS_REDUCED_MOTION = typeof window !== 'undefined'
  && typeof window.matchMedia === 'function'
  && window.matchMedia('(prefers-reduced-motion: reduce)').matches;

const $ = (id) => document.getElementById(id);

function el(tag, className, text) {
  const node = document.createElement(tag);
  if (className) node.className = className;
  if (text !== undefined && text !== null) node.textContent = String(text);
  return node;
}

function clamp(val, min, max) {
  const n = Number(val);
  if (!Number.isFinite(n)) return min;
  return Math.max(min, Math.min(max, n));
}

function clampInt(val, min, max, fallback = min) {
  const n = Math.trunc(Number(val));
  if (!Number.isFinite(n)) return fallback;
  return Math.max(min, Math.min(max, n));
}

function setImgSrc(img, url) {
  if (!img) return;
  if (url) {
    img.src = url;
    img.hidden = false;
  } else {
    img.removeAttribute('src');
    img.hidden = true;
  }
}

function clearNode(node) {
  while (node && node.firstChild) node.removeChild(node.firstChild);
}

function formatDuration(sec) {
  const s = Math.max(0, Math.floor(Number(sec) || 0));
  const h = Math.floor(s / 3600);
  const m = Math.floor((s % 3600) / 60);
  const r = s % 60;
  const pad = (v) => String(v).padStart(2, '0');
  return h > 0 ? `${pad(h)}:${pad(m)}:${pad(r)}` : `${pad(m)}:${pad(r)}`;
}

function safeAndroidBridge() {
  const br = typeof window !== 'undefined' ? window.AndroidBridge : null;
  return br && typeof br === 'object' ? br : null;
}

function isAndroidApp() {
  try {
    const br = safeAndroidBridge();
    return Boolean(br && typeof br.isAndroidApp === 'function' && br.isAndroidApp());
  } catch {
    return false;
  }
}

function playSfx(kind, opts) {
  try {
    if (typeof window !== 'undefined' && window.NrfwSfx && typeof window.NrfwSfx.play === 'function') {
      window.NrfwSfx.play(kind, opts);
    }
  } catch {
    // ignore
  }
}

function haptic(type = 'click') {
  try {
    if (typeof window !== 'undefined' && window.AndroidSfx && typeof window.AndroidSfx.haptic === 'function') {
      return;
    }
    const br = safeAndroidBridge();
    if (br && typeof br.haptic === 'function') {
      br.haptic(type);
    }
  } catch {
    // ignore
  }
}

function syncSfxButton() {
  const btn = $('btn-sfx-toggle');
  if (!btn) return;
  const on = typeof window !== 'undefined' && window.NrfwSfx ? window.NrfwSfx.isEnabled() : true;
  const label = soundToggleLabel(on);
  btn.setAttribute('aria-pressed', on ? 'true' : 'false');
  btn.setAttribute('aria-label', label);
  btn.title = label;
}

function getInitialApiBase() {
  if (typeof window !== 'undefined' && window.NRFW_API_BASE) {
    return String(window.NRFW_API_BASE);
  }
  if (!isAndroidApp()) {
    try {
      const saved = localStorage.getItem(HOST_STORAGE_KEY);
      if (saved && /^https?:\/\//i.test(saved)) return saved;
    } catch {
      // ignore
    }
  }
  return (typeof window !== 'undefined' && window.location && window.location.origin) || '';
}

function readCap(item) {
  const raw = (item && item.cap) || {};
  const cat = item && item.cat !== undefined ? Number(item.cat) : 15;
  const isGear = (cat >= 0 && cat <= 6);
  const isTool = cat === 12;
  return {
    stackable: raw.stackable ?? raw.isStackable ?? (!isGear && !isTool),
    enchantable: raw.enchantable ?? raw.isEnchantable ?? isGear,
    stats: raw.stats ?? raw.hasStatsAndDurability ?? (isGear || isTool),
    potential: raw.potential ?? raw.usesPotential ?? (isGear && cat !== 6),
    links: raw.links ?? raw.canAddFusionLinks ?? (cat === 0 || (cat >= 2 && cat <= 5)),
    sockets: raw.sockets ?? raw.canHaveSockets ?? (isGear && cat !== 6),
    maxRarity: Number.isFinite(raw.maxRarity)
      ? raw.maxRarity
      : (Number.isFinite(raw.maxSafeForcedRarity) ? raw.maxSafeForcedRarity : -1),
  };
}

function splitGold(totalCopper) {
  const c = Math.max(0, Math.trunc(Number(totalCopper) || 0));
  return {
    gold: Math.floor(c / 10000),
    silver: Math.floor((c % 10000) / 100),
    copper: c % 100,
  };
}

function matchesShortcutType(filterId, kind) {
  const k = Number(kind) || 0;
  switch (Number(filterId)) {
    case 1: return k === 1 || k === 2;
    case 2: return k === 3;
    case 3: return k === 4 || k === 9 || k === 12;
    case 4: return k === 5 || k === 6 || k === 7 || k === 8 || k === 11;
    case 5: return k === 10;
    default: return true;
  }
}

function splitSearchTokens(raw) {
  return String(raw || '')
    .toLowerCase()
    .split(/\s+/)
    .filter(Boolean);
}

function matchesTokens(text, tokens) {
  if (!tokens.length) return true;
  const hay = String(text || '').toLowerCase();
  for (const tk of tokens) {
    if (!hay.includes(tk)) return false;
  }
  return true;
}

// ==================== APP STATE ====================
const api = new TrainerApiClient({
  apiBase: getInitialApiBase(),
  assetBase: typeof window !== 'undefined' ? window.NRFW_ASSET_BASE || '' : '',
});

// Direct REST helpers (immune to shared/api.js timing while preserving PIN auth)
function officialAssetUrl(spriteName) {
  const fromMap = spriteUrl(spriteName);
  if (fromMap) return fromMap;
  const base = (api.apiBase || api.assetBase || '').replace(/\/+$/, '');
  return `${base}/api/asset/${encodeURIComponent(spriteName)}`;
}

async function mobileFetchJson(path, options = {}) {
  const method = options.method || 'GET';
  const hasBody = options.body !== undefined;
  const headers = {};
  if (hasBody) headers['Content-Type'] = 'application/json';
  const pin = api.getPin();
  if (pin) headers['X-NRFW-Pin'] = pin;
  const url = `${(api.apiBase || '').replace(/\/+$/, '')}${path}`;
  const res = await fetch(url, {
    method,
    headers,
    body: hasBody ? JSON.stringify(options.body) : undefined,
    cache: 'no-store',
  });
  if (res.status === 401) {
    showToast(t('需要输入有效 PIN 码', 'Valid PIN required'), 'error');
    const err = new Error('PIN required');
    err.authRequired = true;
    throw err;
  }
  let data = null;
  const txt = await res.text();
  if (txt) {
    try { data = JSON.parse(txt); } catch { data = { ok: res.ok, raw: txt }; }
  }
  if (!res.ok) {
    const err = new Error((data && (data.error || data.message)) || `HTTP ${res.status}`);
    err.status = res.status;
    err.data = data;
    throw err;
  }
  return data;
}

async function mobilePostAction(path, body = {}, okMsg = '') {
  try {
    const res = await mobileFetchJson(path, { method: 'POST', body });
    if (res && res.ok === false) {
      showToast(res.error || res.message || t('操作失败', 'Action failed'), 'error');
      return res;
    }
    if (okMsg) showToast(okMsg, 'ok');
    return res;
  } catch (err) {
    if (!err.authRequired) {
      const msg = err.message === 'qol_toggle_unavailable'
        ? t('该功能当前不可用，请进入离线单人王国', 'Unavailable in current realm state')
        : err.message === 'request_rejected'
          ? t('请求被引擎拒绝（请确认已进入游戏世界）', 'Rejected by engine (enter world first)')
          : (err.message || t('请求失败', 'Request failed'));
      showToast(msg, 'error');
    }
    throw err;
  }
}

const state = {
  activeTab: 'core',
  android: isAndroidApp(),
  keepScreenOn: false,
  lastActionSeqSeen: -1,
  worldRevision: null,
  lastBagRevRendered: -1,
  lastShortcutView: '',
  lastLangRendered: getLang(),

  // Telemetry & QoL
  telemetryExpanded: false,
  speedSliderTimer: null,

  // Trailing delta ghost bars
  ghosts: {
    hp: { ratio: 0, timer: null },
    stam: { ratio: 0, timer: null },
    focus: { ratio: 0, timer: null },
  },

  // Inventory filters
  bagFilterId: 0,
  bagSearch: '',
  selectedBagRef: null,

  // Shortcuts & 2D Radar
  scViewMode: 'list', // 'list' | 'radar'
  scCoreOnly: false,
  scClosedOnly: false,
  scTypeFilter: 0,
  scRadius: 0,
  scSearch: '',
  radarRange: 60,
  radarSelectedKey: '',
  radarSweepAngle: 0,
  radarRafId: 0,
  radarLastTs: 0,

  // Finley & World catalogs / runtime state
  finleyCatalog: null,
  whispersCatalog: null,
  mapProj: { ...DEFAULT_MAP_PROJ },
  finleyOffersExpanded: true,
  finleyCountdownBaseSec: -1,
  finleyCountdownAtMs: 0,
  finleyTickTimer: null,
  lastOffersSig: '',
  lastInsetSig: '',
  lastDanosSig: '',
  lastWorldRev: -1,

  // Interactive Map state
  mapLayers: { finley: true, whispers: true, plague: true, hero: true },
  mapZoom: 1.0,
  mapPanX: 0,
  mapPanY: 0,
  mapImages: {},
  mapPinsHitbox: [],
  mapRafId: 0,
  mapPinchDist: 0,
  mapPinchZoomStart: 1,
  mapPointers: new Map(),
  mapDragStart: null,
  mapDragged: false,
  mapLastTapMs: 0,

  // Presets
  presets: [],
  presetsLoaded: false,
  presetsTargetItem: null, // BagItem when opened from inspector

  // Item Inspector draft
  inspItem: null,
  inspAffixesDraft: [],
  inspFacetDraft: { guid: '0', level: 1, exaltStacks: 0 },

  // Spawner sheet
  spawnerMode: 'give',
  spawnerFilterId: 0,
  spawnerSearch: '',
  spawnerPage: 1,
  spawnerSelectedGuid: '',

  // Affix picker sheet
  affixTarget: null,
  affixTypeFilter: -1,
  affixSearch: '',
  affixPage: 1,

  // Updater info
  updaterStatus: null,
};

// ==================== TOASTS ====================
function showToast(message, tone = 'info', opts = {}) {
  const region = $('toast-region');
  if (!region || !message) return;
  const item = el('div', 'toast-item', message);
  if (tone === 'error') item.classList.add('is-error');
  if (tone === 'ok') item.classList.add('is-ok');
  region.appendChild(item);
  while (region.children.length > 3) {
    region.removeChild(region.firstChild);
  }
  if (!opts.silentSfx) {
    if (tone === 'error') playSfx('error');
    else if (tone === 'ok') playSfx('success', { haptic: false });
  }
  setTimeout(() => {
    if (item.parentNode === region) region.removeChild(item);
  }, 2600);
}

// ==================== DIALOG LIGHT-DISMISS FALLBACK ====================
function installDialogLightDismissFallback() {
  for (const dialog of document.querySelectorAll('dialog.bottom-sheet')) {
    dialog.addEventListener('close', () => {
      playSfx('sheetClose', { haptic: false });
    });
  }
  if ('closedBy' in HTMLDialogElement.prototype) return;
  const outside = (e, dialog) => {
    const r = dialog.getBoundingClientRect();
    return e.clientX < r.left || e.clientX > r.right || e.clientY < r.top || e.clientY > r.bottom;
  };
  for (const dialog of document.querySelectorAll('dialog[closedby="any"]')) {
    let pressedOutside = false;
    dialog.addEventListener('pointerdown', (e) => {
      pressedOutside = outside(e, dialog);
    });
    dialog.addEventListener('pointerup', (e) => {
      if (pressedOutside && outside(e, dialog)) dialog.close();
      pressedOutside = false;
    });
  }
}

function openSheet(dialogId, opts = {}) {
  const d = $(dialogId);
  if (!d || d.open) return;
  if (!opts.silent) playSfx('sheetOpen', { haptic: false });
  d.showModal();
}

function closeSheet(dialogId) {
  const d = $(dialogId);
  if (!d || !d.open) return;
  d.close();
}

// ==================== SPRITE INITIALIZATION ====================
function applyStaticSprites() {
  setImgSrc($('brand-logo'), spriteUrl('LogoHorizontal'));
  setImgSrc($('img-bar-hp-back'), spriteUrl('BarHpBack'));
  setImgSrc($('img-bar-hp-fill'), spriteUrl('BarHpFill'));
  setImgSrc($('img-bar-stam-back'), spriteUrl('BarStaminaBack'));
  setImgSrc($('img-bar-stam-fill'), spriteUrl('BarStaminaFill'));
  setImgSrc($('img-bar-focus-back'), spriteUrl('BarFocusBack'));
  setImgSrc($('img-bar-focus-fill'), spriteUrl('BarFocusFill'));

  setImgSrc($('img-cur-gold'), spriteUrl('CurrencyGold'));
  setImgSrc($('img-cur-silver'), spriteUrl('CurrencySilver'));
  setImgSrc($('img-cur-copper'), spriteUrl('CurrencyBronze'));
  setImgSrc($('img-cur-crucible'), spriteUrl('CurrencyCrucible'));

  setImgSrc($('img-bag-search'), spriteUrl('IconSearch'));
  setImgSrc($('img-sc-search'), spriteUrl('IconSearch'));
  setImgSrc($('img-spawner-search'), spriteUrl('IconSearch'));
  setImgSrc($('img-affix-search'), spriteUrl('IconSearch'));

  // 5-Tab Bottom Navigation Icons
  setImgSrc($('nav-icon-core'), spriteUrl('NavTabStats'));
  setImgSrc($('nav-icon-finley'), officialAssetUrl('NavTabFinley'));
  setImgSrc($('nav-icon-inventory'), spriteUrl('NavTabInventory'));
  setImgSrc($('nav-icon-shortcuts'), spriteUrl('NavTabShortcuts'));
  setImgSrc($('nav-icon-updates'), spriteUrl('NavTabSettings'));

  // Official Painterly Assets (Finley / World / Time / Map)
  setImgSrc($('img-finley-portrait'), officialAssetUrl('FinleyPortrait'));
  setImgSrc($('img-finley-ornament'), officialAssetUrl('DanosImageOrnament'));
  setImgSrc($('img-finley-clock'), officialAssetUrl('TimeClockGlyph'));
  setImgSrc($('img-map-backdrop'), officialAssetUrl('MapAtmosphereBackdrop'));
  setImgSrc($('img-tod-dawn'), officialAssetUrl('TimeDawn'));
  setImgSrc($('img-tod-noon'), officialAssetUrl('TimeDay'));
  setImgSrc($('img-tod-dusk'), officialAssetUrl('TimeDusk'));
  setImgSrc($('img-tod-night'), officialAssetUrl('TimeNight'));
  setImgSrc($('img-plague-icon'), officialAssetUrl('PlagueZoneIcon'));
  setImgSrc($('img-danos-portrait'), officialAssetUrl('DanosPortrait'));
  setImgSrc($('img-presets-star'), officialAssetUrl('MapPinStar'));
  setImgSrc($('img-radar-ornament'), officialAssetUrl('DanosImageOrnament'));

  setImgSrc($('img-attr-emblem'), spriteUrl('IconPlagueSkull'));
  setImgSrc($('img-attr-ornament'), spriteUrl('OrnamentTopCentre'));
  setImgSrc($('img-attr-divider'), spriteUrl('DividerWicked'));
  setImgSrc($('img-gem-socket'), spriteUrl('GemSocketEmpty'));
  setImgSrc($('insp-eq-badge'), spriteUrl('SlotEquippedBadge'));

  // Graceful bar fallback if sprites fail to load
  const pairs = [
    ['bar-hp', 'img-bar-hp-back'],
    ['bar-stamina', 'img-bar-stam-back'],
    ['bar-focus', 'img-bar-focus-back'],
  ];
  for (const [barId, imgId] of pairs) {
    const bar = $(barId);
    const img = $(imgId);
    if (!bar || !img) continue;
    img.addEventListener('error', () => bar.classList.add('use-fallback'), { once: true });
    img.addEventListener('load', () => bar.classList.remove('use-fallback'));
  }

  preloadMapImages();
}

function preloadMapImages() {
  const names = [
    'MapIsolaSacra',
    'FinleyPortraitPin',
    'FinleyMapPin',
    'WhisperUnlockedIcon',
    'WhisperLockedIcon',
    'PlagueZoneIcon',
  ];
  for (const name of names) {
    const url = officialAssetUrl(name);
    if (!url) continue;
    if (state.mapImages[name] && state.mapImages[name].src === url) continue;
    const img = new Image();
    img.decoding = 'async';
    img.onload = () => {
      if (state.activeTab === 'finley') drawWorldMap();
    };
    img.src = url;
    state.mapImages[name] = img;
  }
}

// ==================== I18N STATIC LABELS ====================
function applyTranslations() {
  const en = getLang() === 'en';
  document.documentElement.lang = en ? 'en' : 'zh-CN';
  $('btn-lang-toggle').textContent = en ? '中文' : 'EN';
  syncSfxButton();
  $('label-pc-link').textContent = 'PC';
  $('freeware-ribbon-text').textContent = t(FREEWARE_BANNER_ZH, FREEWARE_BANNER_EN);

  // 5-Tab Bottom Nav
  $('nav-lbl-core').textContent = t('核心', 'Core');
  $('nav-lbl-finley').textContent = t('芬利', 'Finley');
  $('nav-lbl-inventory').textContent = t('物品', 'Items');
  $('nav-lbl-shortcuts').textContent = t('雷达', 'Radar');
  $('nav-lbl-updates').textContent = t('更多', 'More');

  // Tab 1: Core & Combat
  $('title-vitals').textContent = t('角色状态', 'Vitals');
  $('lbl-hp').textContent = t('生命 HP', 'HP');
  $('lbl-stamina').textContent = t('耐力 STAM', 'Stamina');
  $('lbl-focus').textContent = t('专注 FOCUS', 'Focus');
  $('lbl-telemetry-title').textContent = t('实时战斗属性', 'Combat Telemetry');
  $('btn-telemetry-expand').textContent = state.telemetryExpanded ? t('收起 ▴', 'Less ▴') : t('详情 ▾', 'More ▾');
  $('title-toggles').textContent = t('生存与战斗', 'Survival & Crafting');
  $('lbl-tgl-hp').textContent = t('锁血', 'Lock HP');
  $('lbl-tgl-stam').textContent = t('无限耐力', 'Inf Stamina');
  $('lbl-tgl-focus').textContent = t('无限专注', 'Inf Focus');
  $('lbl-tgl-invinc').textContent = t('无敌', 'Invincible');
  $('lbl-tgl-invis').textContent = t('隐身', 'Invisible');
  $('lbl-tgl-dura').textContent = t('无限耐久', 'Inf Durability');
  $('lbl-tgl-free-upgrades').textContent = t('装备升级、附魔与达诺斯建造免费', 'Free gear upgrades, enchants & Danos projects');
  $('title-qol').textContent = t('体验增强 (QoL)', 'Quality of Life');
  $('hint-qol').textContent = t('离线单人 · 自动还原', 'Offline solo · Auto-restore');
  $('lbl-qol-poise').textContent = t('霸体 / 无限韧性', 'Infinite Poise');
  $('hint-qol-poise').textContent = t('防硬直', 'Uninterruptible');
  $('lbl-qol-item-reqs').textContent = t('无视装备需求', 'Ignore Item Reqs');
  $('hint-qol-item-reqs').textContent = t('免等级/属性', 'Any level/stat');
  $('lbl-qol-trait-reqs').textContent = t('无视特质需求', 'Ignore Trait Reqs');
  $('hint-qol-trait-reqs').textContent = t('免点数限制', 'Bypass traits');
  $('lbl-qol-keep-items').textContent = t('死亡不掉落', 'Keep Items');
  $('hint-qol-keep-items').textContent = t('保留物资', 'No death loss');
  $('lbl-qol-torn-drops').textContent = t('必掉撕裂战利品', 'Force Torn Drops');
  $('hint-qol-torn-drops').textContent = t('强制掉落', 'Guaranteed');
  $('lbl-qol-fish-lossless').textContent = t('无损钓鱼', 'Lossless Fishing');
  $('hint-qol-fish-lossless').textContent = t('永不断线', 'Never snap');
  $('lbl-qol-fish-rare').textContent = t('必出稀有鱼', 'Rare Fishing');
  $('hint-qol-fish-rare').textContent = t('垂钓增强', 'Rare catches');
  $('lbl-qol-instagib').textContent = t('一击必杀 ⚠', 'Instagib ⚠');
  $('hint-qol-instagib').textContent = t('慎用 · 仅单人离线', 'Caution · Solo only');
  $('lbl-qol-speed').textContent = t('移速倍率', 'Move Speed');
  $('title-level').textContent = t('角色等级', 'Character Level');
  $('btn-lvl-apply').textContent = t('应用', 'Set');
  $('title-cerim').textContent = t('圣灵核心', 'Cerim Core');
  $('btn-cerim-apply').textContent = t('应用', 'Set');
  $('title-classes').textContent = t(`职业领悟 (${api.classes.length || 24})`, `Class Insights (${api.classes.length || 24})`);
  $('btn-classes-add-all').textContent = '+10k';
  $('btn-classes-unlock-all').textContent = t('全部解锁', 'Unlock All');
  $('lbl-active-class').textContent = t('当前职业', 'Active Class');

  // Tab 2: Finley & World
  $('lbl-btn-finley-restock').textContent = t('一键补货 (全部商人)', 'Restock All Vendors');
  $('lbl-btn-finley-teleport').textContent = t('传送至芬利', 'Warp to Finley');
  $('lbl-btn-finley-relocate').textContent = t('查看/切换点位 (7)', 'All Spots (7)');
  $('lbl-finley-offers').textContent = t('易物与库存商品', 'Barter Offers & Stock');
  $('btn-finley-offers-toggle').textContent = state.finleyOffersExpanded ? t('收起 ▴', 'Hide ▴') : t('展开 ▾', 'Show ▾');
  $('title-world-map').textContent = t('圣地岛世界地图', 'Isola Sacra Map');
  $('chip-layer-finley').textContent = t('芬利', 'Finley');
  $('chip-layer-whispers').textContent = t('低语', 'Whispers');
  $('chip-layer-plague').textContent = t('瘟疫', 'Plague');
  $('chip-layer-hero').textContent = t('角色', 'Hero');
  $('map-hint-pill').textContent = t('双指缩放 · 拖动 · 点击标记', 'Pinch · Drag · Tap Pin');
  $('lbl-map-inset').textContent = t('地下 / 室内', 'Underground / Interiors');
  $('title-world-ctrl').textContent = t('世界与环境控制', 'World Controls');
  $('lbl-world-tod').textContent = t('时间段', 'Time of Day');
  $('lbl-clock-pause').textContent = t('暂停时钟', 'Pause Clock');
  $('lbl-tod-dawn').textContent = t('黎明', 'Dawn');
  $('lbl-tod-noon').textContent = t('正午', 'Noon');
  $('lbl-tod-dusk').textContent = t('黄昏', 'Dusk');
  $('lbl-tod-night').textContent = t('深夜', 'Night');
  $('lbl-world-weather').textContent = t('动态天气', 'Weather');
  $('btn-w-auto').textContent = t('自动', 'Auto');
  $('btn-w-clear').textContent = t('晴朗', 'Clear');
  $('btn-w-rain').textContent = t('小雨', 'Rain');
  $('btn-w-storm').textContent = t('暴雨', 'Storm');
  $('btn-w-fog').textContent = t('浓雾', 'Fog');
  $('btn-w-plague').textContent = t('疫穹', 'Plague');
  $('lbl-danos-title').textContent = t('达诺斯建造项目', 'Danos Projects');
  $('btn-danos-finish').textContent = t('一键完成', 'Finish All');
  $('btn-unlock-whispers').textContent = t('解锁全部低语', 'Unlock Whispers');
  $('btn-restock-all-vendors').textContent = t('全部商人补货', 'Restock Vendors');

  // Tab 3: Items & Forge
  $('btn-crucible-1k').textContent = t('+1k 微光种子', '+1k Seed');
  $('btn-toggle-currency-edit').textContent = t('精确编辑', 'Edit');
  $('lbl-edit-g').textContent = t('金', 'Gold');
  $('lbl-edit-s').textContent = t('银', 'Silver');
  $('lbl-edit-c').textContent = t('铜', 'Copper');
  $('btn-cur-gold-set').textContent = t('设', 'Set');
  $('lbl-edit-crucible').textContent = t('幽光辉种', 'Gloamseed');
  $('btn-cur-crucible-set').textContent = t('设', 'Set');
  $('lbl-open-presets-title').textContent = t('流派预设与极品锻造', 'Build Presets & God-Roll');
  $('lbl-open-presets-sub').textContent = t('内置 4 套毕业模板 + 自定义配装一键发放/锻造', '4 meta templates + saved builds in 1 tap');
  $('input-bag-search').placeholder = t('搜索背包物品…', 'Search bag items…');
  $('btn-unlock-recipes').textContent = t('一键全解锁', 'Unlock All');
  $('lbl-fab-spawn').textContent = api.lastSnapshot?.writeAllowed ? t('刷装备', 'Spawn') : t('物品图鉴', 'Item catalog');
  $('inv-empty').textContent = t('暂无匹配的背包物品', 'No matching bag items');

  // Tab 4: Shortcuts & Radar
  $('title-radar').textContent = t('捷径与雷达', 'Shortcuts & Radar');
  $('btn-trigger-nearest').textContent = t('开启最近未开', 'Open Nearest');
  $('btn-sc-mode-list').textContent = t('列表视图', 'List View');
  $('btn-sc-mode-radar').textContent = t('2D 罗盘雷达', '2D Radar');
  $('lbl-radar-range').textContent = t('量程', 'Range');
  $('radar-target-empty').textContent = t('点击罗盘上的亮点查看并触发机关', 'Tap a blip on radar to inspect & trigger');
  $('input-sc-search').placeholder = t('搜索区域或机关…', 'Search zone or shortcut…');
  $('sc-empty').textContent = t('附近没有符合条件的捷径', 'No matching shortcuts nearby');

  // Tab 5: More
  $('title-conn').textContent = t('连接与诊断', 'Connection & Diagnostics');
  $('btn-open-conn-sheet').textContent = t('配置 / PIN', 'Setup / PIN');
  $('lbl-conn-api').textContent = t('API 地址', 'API Base');
  $('lbl-conn-host').textContent = t('电脑主机', 'PC Host');
  $('lbl-conn-port').textContent = t('动态端口', 'Dynamic Port');
  $('lbl-conn-mdns').textContent = t('mDNS 发现', 'mDNS Service');
  $('lbl-conn-pin').textContent = t('PIN 验证', 'PIN Auth');
  $('lbl-conn-ver').textContent = t('服务端版本', 'Server Version');
  $('lbl-conn-diag').textContent = t('附加诊断', 'Attach Diagnostics');
  $('lbl-caps-title').textContent = t('引擎能力状态', 'Engine Capabilities');
  $('lbl-conn-endpoints').textContent = t('局域网 / VPN 端点', 'LAN / VPN Endpoints');
  $('lbl-keep-screen').textContent = t('保持屏幕常亮', 'Keep Screen On');
  $('btn-updates-open-hub').textContent = t('打开原生局域网发现页', 'Open Native LAN Hub');
  $('title-updater').textContent = t('版本与汉化补丁', 'Updates & ZH Patch');
  $('btn-check-updates').textContent = t('检查更新', 'Check');
  $('lbl-upd-trainer').textContent = t('修改器版本', 'Trainer Version');
  $('lbl-upd-zh').textContent = t('汉化补丁', 'ZH Patch');
  $('lbl-upd-msg').textContent = t('状态', 'Status');
  $('btn-hot-reload-zh').textContent = t('热重载汉化补丁 (F9)', 'Hot-Reload ZH Patch (F9)');
  $('link-github').textContent = 'GitHub';
  $('link-quark-trainer').textContent = t('夸克修改器', 'Quark Trainer');
  $('link-quark-zh').textContent = t('夸克汉化', 'Quark ZH');
  $('link-github').href = GITHUB_URL;
  $('link-quark-trainer').href = QUARK_TRAINER_URL;
  $('link-quark-zh').href = QUARK_ZH_URL;

  $('title-attr').textContent = t('作者与免费声明', 'Author & License');
  $('attr-author').textContent = AUTHOR_DISPLAY;
  $('attr-banner').textContent = t(FREEWARE_BANNER_ZH, FREEWARE_BANNER_EN);
  $('attr-copy').textContent = t(UPDATES_COPYRIGHT_ZH, UPDATES_COPYRIGHT_EN);
  $('attr-stamp').textContent = t(FOOTER_STAMP_ZH, FOOTER_STAMP_EN);

  // Sheets
  $('sheet-item-title').textContent = t('物品详情', 'Item Inspector');
  $('lbl-insp-stats').textContent = t('基础属性', 'Item Stats');
  $('lbl-insp-count').textContent = t('数量', 'Quantity');
  $('lbl-insp-level').textContent = t('等级 (1–40)', 'Level (1–40)');
  $('lbl-insp-rarity').textContent = t('品质', 'Rarity');
  $('btn-insp-save-stats').textContent = t('保存属性', 'Save Stats');
  $('btn-insp-repair').textContent = t('满耐久', 'Repair');
  $('btn-insp-transform').textContent = t('幻化/替换', 'Transform');
  $('btn-insp-open-forge').textContent = t('极品锻造', 'God-Roll');
  $('lbl-insp-potential').textContent = t('潜能与镶孔', 'Potential & Sockets');
  $('lbl-pot-sockets').textContent = t('潜能孔', 'Pot. Sockets');
  $('lbl-pot-extra').textContent = t('额外孔', 'Extra Slots');
  $('lbl-pot-links').textContent = t('融合链 (0–2)', 'Fusion Links (0–2)');
  $('lbl-pot-stored').textContent = t('存储潜能', 'Stored Pot.');
  $('btn-insp-save-pot').textContent = t('应用潜能与孔位', 'Apply Potential');
  $('btn-affix-max-all').textContent = t('全部拉满', 'Max All');
  $('btn-affix-add').textContent = t('+ 词缀', '+ Affix');
  $('btn-insp-save-affixes').textContent = t('保存词缀改动', 'Save Affixes');

  $('sheet-spawner-title').textContent = state.spawnerMode === 'transform'
    ? t('幻化目标物品', 'Transform Target')
    : t(`物品刷取 (${api.items.length || 2246})`, `Item Spawner (${api.items.length || 2246})`);
  $('input-spawner-search').placeholder = t('搜索物品名/GUID…', 'Search item name / GUID…');
  $('lbl-spawn-qty').textContent = t('数量', 'Qty');
  $('lbl-spawn-lvl').textContent = t('等级(0保持)', 'Lvl(0=keep)');
  $('lbl-spawn-rar').textContent = t('品质', 'Rarity');
  $('btn-spawn-give').textContent = t('发放到背包', 'Grant to Bag');
  $('btn-spawn-transform').textContent = t('幻化当前物品', 'Transform Item');

  $('sheet-affix-title').textContent = t(`词缀库 (${api.affixes.length || 1010})`, `Affix Library (${api.affixes.length || 1010})`);
  $('input-affix-search').placeholder = t('搜索词缀名称…', 'Search affix name…');

  $('sheet-conn-title').textContent = t('连接与 PIN 验证', 'Connection & PIN');
  $('conn-sheet-desc').textContent = t(
    '请输入电脑端修改器显示的局域网连接 PIN 码。',
    'Enter the LAN PIN displayed in the PC trainer.'
  );
  $('lbl-sheet-pin').textContent = t('访问 PIN (留空清除)', 'Access PIN (blank to clear)');
  $('input-sheet-pin').placeholder = t('例如 4321', 'e.g. 4321');
  $('lbl-sheet-host').textContent = t('服务器地址 (仅浏览器模式)', 'Server URL (browser mode)');
  $('btn-sheet-conn-save').textContent = t('保存并重新连接', 'Save & Reconnect');
  $('btn-sheet-conn-clear-pin').textContent = t('清除 PIN', 'Clear PIN');
  $('btn-sheet-open-hub').textContent = t('原生发现页', 'Native Hub');

  $('sheet-presets-title').textContent = t('流派预设与极品锻造', 'Presets & God-Roll Forge');
  $('input-preset-name').placeholder = t('输入新预设名称…', 'Preset name…');
  $('btn-preset-save-current').textContent = t('存当前装备', 'Save Item');
  $('sheet-finley-spots-title').textContent = t('芬利全部出没点位', 'All Finley Spots');

  populateRaritySelect($('select-spawn-rar'), true, -1);

  renderBagCatChips();
  renderSpawnerCatChips();
  renderAffixTypeChips();
  renderShortcutFilterChips();
  updateStatusPill();
  if (api.lastSnapshot) {
    renderVitals(api.lastSnapshot);
    renderFinleyWorld(api.lastSnapshot, true);
    renderClasses(api.lastSnapshot);
    renderBag(api.lastSnapshot, true);
    renderShortcuts(api.lastSnapshot, true);
    renderConnectionInfo();
  }
  if (state.inspItem && $('sheet-item').open) renderInspectorAffixes();
  if ($('sheet-presets').open) renderPresetsList();
  renderUpdaterInfo();
  state.lastLangRendered = getLang();
}

function populateRaritySelect(selectEl, includeAuto, maxRarity) {
  if (!selectEl) return;
  const prev = selectEl.value;
  clearNode(selectEl);
  if (includeAuto) {
    const opt = el('option', '', t('自动/默认', 'Auto'));
    opt.value = '-1';
    selectEl.appendChild(opt);
  }
  const limit = maxRarity >= 0 && maxRarity <= 3 ? maxRarity : 3;
  for (let r = 0; r <= limit; r += 1) {
    const opt = el('option', '', rarityName(r));
    opt.value = String(r);
    selectEl.appendChild(opt);
  }
  if ([...selectEl.options].some((o) => o.value === prev)) selectEl.value = prev;
}

// ==================== STATUS PILL & CONNECTION ====================
function updateStatusPill() {
  const pill = $('btn-status-pill');
  const txt = $('status-text');
  const snap = api.lastSnapshot;
  pill.classList.remove('is-online', 'is-waiting');

  if (api.connectionState === 'auth') {
    txt.textContent = t('需PIN', 'PIN');
    pill.classList.add('is-waiting');
  } else if (api.connectionState === 'offline') {
    txt.textContent = t('离线', 'Offline');
  } else if (snap && snap.demoMode) {
    txt.textContent = t('演示', 'DEMO');
    pill.classList.add('is-waiting');
  } else if (snap && snap.connected && snap.inWorld) {
    txt.textContent = snap.coopAvailable ? t('实验性联机', 'Experimental co-op') + ' · P' + snap.localPlayer
      : snap.writeAllowed ? t('单人', 'Solo') : t('只读', 'Read only');
    pill.classList.add(snap.writeAllowed || snap.coopAvailable ? 'is-online' : 'is-waiting');
  } else if (snap && snap.connected) {
    txt.textContent = t('加载中', 'Loading');
    pill.classList.add('is-waiting');
  } else if (api.connectionState === 'sse' || api.connectionState === 'polling') {
    txt.textContent = t('等待游戏', 'Waiting');
    pill.classList.add('is-waiting');
  } else {
    txt.textContent = t('连接中', 'Connecting');
  }
}

function describeAttachDiagnostics(snap) {
  if (!snap) return null;
  const code = Number(snap.attachError);
  const win32 = Number(snap.lastAttachWin32Error) || 0;
  const detail = typeof snap.attachDiagnosticDetail === 'string' ? snap.attachDiagnosticDetail.trim() : '';
  const hasCode = Number.isFinite(code) && code > 0;
  if (!hasCode && !detail && !win32) return null;
  if (snap.connected && snap.inWorld && (!hasCode || code === 0)) return null;
  if (code === 1 && !detail && !win32) return null;

  const labels = {
    1: t('未找到游戏进程', 'Game process not found'),
    2: t('进程快照枚举失败', 'Process snapshot failed'),
    3: t('进程访问被拒绝 (请以管理员运行修改器)', 'OpenProcess access denied (run trainer as Administrator)'),
    4: t('无法打开游戏进程', 'OpenProcess failed'),
    5: t('进程句柄权限不足或被拦截', 'Process handle stripped or restricted'),
    6: t('未找到游戏核心模块 (GameAssembly)', 'Game module not found'),
    7: t('运行时符号解析失败', 'Runtime resolve failed'),
    8: t('已附加进程，等待进入游戏世界', 'Attached, waiting to enter world'),
  };
  const label = labels[code] || '';
  const parts = [];
  if (detail) parts.push(detail);
  else if (label) parts.push(label);
  if (win32 > 0) parts.push(`Win32=${win32}`);
  if (!parts.length) return null;
  const isError = code === 2 || code === 3 || code === 4 || code === 5 || code === 6 || code === 7 || win32 > 0;
  return { text: parts.join(' · '), isError };
}

function renderCapabilitiesGrid() {
  const grid = $('caps-grid');
  if (!grid) return;
  clearNode(grid);
  const caps = (api.info && api.info.capabilities) || {};
  const snap = api.lastSnapshot || {};
  const qol = snap.qol || {};

  const items = [
    [t('演示', 'DEMO'), Boolean(snap.demoMode || api.info?.demoMode), true],
    [t('F7 免费升级', 'F7 Free'), Boolean(snap.freeUpgradesAvailable || caps.freeUpgradesAvailable), false],
    [t('商人补货', 'Restock'), Boolean(snap.finley?.canRestock || snap.vendorsCanRestock || caps.vendorsCanRestock), false],
    [t('解锁低语', 'Whispers'), Boolean(snap.whispersCanUnlockAll || caps.whispersCanUnlockAll), false],
    [t('达诺斯完工', 'Danos'), Boolean(snap.danosCanInstantFinish || caps.danosCanInstantFinish), false],
    [t('昼夜时间', 'Time'), Boolean(snap.realmTime?.writable || caps.realmTimeWritable), false],
    [t('动态天气', 'Weather'), Boolean(snap.weather?.writable || caps.weatherWritable), false],
    [t('无限韧性', 'Poise'), Boolean(qol.infinitePoiseAvailable || caps.qol?.infinitePoise), false],
    [t('死亡不掉落', 'NoDrop'), Boolean(qol.keepItemsOnDeathAvailable || caps.qol?.keepItemsOnDeath), false],
    [t('无损钓鱼', 'Fishing'), Boolean(qol.losslessFishingAvailable || caps.qol?.losslessFishing), false],
    [t('单人秒杀', 'Instagib'), Boolean(qol.instagibAvailable || caps.qol?.instagib), false],
    [t(`素材 ${caps.spriteCount || 124}`, `Sprites ${caps.spriteCount || 124}`), true, false],
  ];

  const frag = document.createDocumentFragment();
  for (const [label, ok, isDemo] of items) {
    if (isDemo && !ok) continue;
    const pill = el('span', 'cap-pill', label);
    if (isDemo) pill.classList.add('is-demo');
    else if (ok) pill.classList.add('is-ok');
    frag.appendChild(pill);
  }
  grid.appendChild(frag);
}

function renderConnectionInfo() {
  const apiUrl = api.apiBase || window.location.origin;
  $('val-conn-api').textContent = apiUrl;
  $('val-conn-host').textContent = (api.info && api.info.hostName) || '--';

  let portText = '--';
  if (api.info && Number.isFinite(Number(api.info.port)) && Number(api.info.port) > 0) {
    portText = String(api.info.port);
  } else {
    try {
      const u = new URL(apiUrl);
      if (u.port) portText = u.port;
    } catch { /* ignore */ }
  }
  $('val-conn-port').textContent = portText;
  $('val-conn-mdns').textContent = (api.info && api.info.mdnsService) || '_nrfw-trainer._tcp.local.';

  const pinReq = api.info && api.info.pinRequired;
  const hasPin = Boolean(api.getPin());
  $('val-conn-pin').textContent = pinReq
    ? (hasPin ? t('已配置', 'Configured') : t('需要 PIN', 'Required'))
    : (hasPin ? t('已保存 (可选)', 'Saved (optional)') : t('未启用', 'Off'));
  $('val-conn-ver').textContent = (api.info && api.info.version)
    || (api.lastSnapshot && api.lastSnapshot.version)
    || '--';

  const diagRow = $('row-conn-diag');
  const diagVal = $('val-conn-diag');
  if (diagRow && diagVal) {
    const diag = describeAttachDiagnostics(api.lastSnapshot);
    if (diag) {
      diagVal.textContent = diag.text;
      diagRow.hidden = false;
    } else {
      diagRow.hidden = true;
    }
  }

  renderCapabilitiesGrid();

  const epBox = $('conn-endpoints-box');
  const epList = $('conn-endpoints-list');
  if (epBox && epList) {
    clearNode(epList);
    const eps = (api.info && Array.isArray(api.info.endpoints)) ? api.info.endpoints : [];
    if (!eps.length) {
      epBox.hidden = true;
    } else {
      epBox.hidden = false;
      const frag = document.createDocumentFragment();
      for (const ep of eps) {
        if (!ep || !ep.ip) continue;
        const kind = String(ep.kind || 'other').toLowerCase();
        const row = el('div', 'endpoint-row');
        const left = el('div', 'endpoint-left');
        const badge = el('span', `endpoint-kind kind-${kind === 'lan' || kind === 'vpn' ? kind : 'other'}`, kind.toUpperCase());
        const ipEl = el('span', 'endpoint-ip', String(ep.ip));
        left.appendChild(badge);
        left.appendChild(ipEl);
        row.appendChild(left);
        if (ep.adapterName) row.appendChild(el('span', 'endpoint-adapter', String(ep.adapterName)));
        frag.appendChild(row);
      }
      epList.appendChild(frag);
    }
  }
}

function renderUpdaterInfo() {
  const u = state.updaterStatus;
  if (!u) {
    $('val-upd-trainer').textContent = (api.info && api.info.version) || '0.3.9';
    $('val-upd-zh').textContent = '--';
    $('val-upd-msg').textContent = t('点击检查更新获取最新状态', 'Tap Check for update status');
    return;
  }
  const tr = u.trainer || {};
  const zh = u.zhPatch || {};

  const curT = tr.localVersion || u.trainerVersion || (api.info && api.info.version) || '0.3.9';
  const latT = tr.remoteVersion || u.latestTrainerVersion || '';
  const updAvailT = Boolean(tr.updateAvailable);
  $('val-upd-trainer').textContent = (latT && latT !== curT)
    ? (updAvailT ? `${curT} → ${latT}` : t(`v${curT}（线上 v${latT}）`, `v${curT} (latest v${latT})`))
    : curT;

  const curZ = zh.localVersion || (zh.zhPatchDetected ? t('已安装', 'Installed') : t('未检测到', 'Not found'));
  const latZ = zh.remoteVersion || '';
  $('val-upd-zh').textContent = (latZ && latZ !== zh.localVersion) ? `${curZ} → ${latZ}` : curZ;

  const msg = tr.statusMessage || zh.statusMessage || u.statusMessage || (
    (tr.updateAvailable || zh.updateAvailable)
      ? t('发现新版本', 'Update available')
      : t('已是最新', 'Up to date')
  );
  $('val-upd-msg').textContent = msg;
}

// ==================== TAB NAVIGATION ====================
function setTab(tabName, opts = {}) {
  const valid = ['core', 'finley', 'inventory', 'shortcuts', 'updates'];
  const next = valid.includes(tabName) ? tabName : 'core';
  const changed = state.activeTab !== next;
  state.activeTab = next;

  for (const btn of document.querySelectorAll('.nav-dest')) {
    const isAct = btn.dataset.tab === next;
    btn.classList.toggle('is-active', isAct);
    if (isAct) btn.setAttribute('aria-current', 'page');
    else btn.removeAttribute('aria-current');
  }
  for (const id of valid) {
    const p = $(`panel-${id}`);
    if (p) p.classList.toggle('is-active', id === next);
  }

  const fab = $('btn-fab-spawn');
  if (fab) fab.hidden = next !== 'inventory';

  syncShortcutsScanLease();

  if (next === 'finley') {
    ensureWorldCatalogs();
    requestAnimationFrame(() => drawWorldMap());
    startMapPulseLoop();
  } else {
    stopMapPulseLoop();
  }

  if (next === 'shortcuts' && state.scViewMode === 'radar') {
    startRadarLoop();
  } else {
    stopRadarLoop();
  }

  if (next === 'updates') {
    refreshUpdaterStatus();
    renderConnectionInfo();
  }
  if (!opts.silent) {
    playSfx(changed ? 'tab' : 'tap');
    haptic('click');
  }
}

function syncShortcutsScanLease() {
  const active = state.activeTab === 'shortcuts' && document.visibilityState === 'visible';
  api.setShortcutsViewActive(active);
}

// ==================== TAB 1: VITALS (TRAILING DELTA), TELEMETRY, TOGGLES, QOL ====================
function updateBarFill(key, clipId, fallbackId, ghostId, val, max) {
  const cur = Math.max(0, Number(val) || 0);
  const mx = Math.max(0, Number(max) || 0);
  const ratio = mx > 0 ? Math.max(0, Math.min(1, cur / mx)) : 0;
  const pct = (ratio * 100).toFixed(2);
  const clip = $(clipId);
  if (clip) clip.style.clipPath = `inset(0 ${(100 - ratio * 100).toFixed(2)}% 0 0)`;
  const fb = $(fallbackId);
  if (fb) fb.style.width = `${pct}%`;

  const ghost = $(ghostId);
  const gState = state.ghosts[key];
  if (ghost && gState) {
    if (ratio < gState.ratio - 0.005) {
      // Damage/spend: hold trailing ghost bar briefly, then ease smoothly
      clearTimeout(gState.timer);
      const targetPct = pct;
      gState.timer = setTimeout(() => {
        ghost.style.width = `${targetPct}%`;
      }, PREFERS_REDUCED_MOTION ? 0 : 260);
    } else {
      clearTimeout(gState.timer);
      ghost.style.width = `${pct}%`;
    }
    gState.ratio = ratio;
  }
}

function renderUpgradeControl() {
  const input = $('tgl-freeUpgrades');
  const control = api.freeUpgradesControl;
  input.disabled = !control.available;
  input.checked = control.on;
  input.closest('.m3-toggle-tile').classList.toggle('is-on', control.on);
  const label = $('hint-tgl-free-upgrades');
  const hint = 'F7 · ' + control.hint;
  if (label.textContent !== hint) label.textContent = hint;
}

function renderCombatTelemetry(snap) {
  const row = $('combat-telemetry-chips');
  const details = $('combat-telemetry-details');
  if (!row || !details) return;
  const c = snap && snap.combat;
  clearNode(row);
  clearNode(details);

  if (!c || !c.available) {
    const emptyChip = el('div', 'tele-chip');
    emptyChip.appendChild(el('span', 'tele-k', t('状态', 'Status')));
    emptyChip.appendChild(el('span', 'tele-v', t('等待进入世界', 'Waiting…')));
    row.appendChild(emptyChip);
    return;
  }

  const wcMap = [
    [t('轻盈', 'Fast'), 'is-good'],
    [t('普通', 'Normal'), 'is-gold'],
    [t('沉重', 'Heavy'), 'is-warn'],
    [t('超重', 'Encumb.'), 'is-danger'],
  ];
  const wc = wcMap[clampInt(c.weightClass, 0, 3, 1)];
  const diffNames = [t('决心', 'Resolve'), t('余烬', 'Cinders'), t('折磨', 'Torment')];
  const zoneName = getLang() === 'en' ? (c.activeZoneEn || c.activeZoneZh || '--') : (c.activeZoneZh || c.activeZoneEn || '--');

  const chips = [
    [t('护甲', 'Armor'), `${Math.round(c.armor || 0)}`, ''],
    [t('韧性', 'Poise'), `${Math.round(c.poise || 0)}/${Math.round(c.maxPoise || 0)}`, ''],
    [t('负重', 'Load'), c.weightClassValid ? `${wc[0]} ${Math.round((c.equipLoadRatio || 0) * 100)}%` : `${Math.round(c.equipLoad || 0)}`, c.weightClassValid ? wc[1] : ''],
    [t('暴击', 'Crit'), `${Number(c.critChancePct || 0).toFixed(1)}%`, 'is-gold'],
    [t('移速', 'Move'), `${Math.round((c.moveSpeedMult || 1) * 100)}%`, ''],
    [t('攻击', 'AtkSpd'), `${Number(c.attackSpeed || 1).toFixed(2)}×`, ''],
    [t('区域', 'Zone'), zoneName, ''],
    [t('难度', 'Realm'), diffNames[clampInt(c.realmDifficulty, 0, 2, 0)], ''],
    ['Tick', `#${c.simTick || 0}`, ''],
  ];

  const frag = document.createDocumentFragment();
  for (const [k, v, cls] of chips) {
    const chip = el('div', `tele-chip ${cls}`.trim());
    chip.appendChild(el('span', 'tele-k', k));
    chip.appendChild(el('span', 'tele-v', v));
    frag.appendChild(chip);
  }
  row.appendChild(frag);

  // Expanded detail grid
  const detailItems = [
    [t('物理减伤', 'Phys DR'), `${Number(c.damageReduction || 0).toFixed(1)}%`],
    [t('物理护甲', 'Phys Armor'), `${Math.round(c.physicalArmor || 0)}`],
    [t('元素护甲', 'Elem Armor'), `${Math.round(c.elementalArmor || 0)}`],
    [t('火抗/冰抗', 'Fire / Ice'), `${Math.round(c.fireArmor || 0)} / ${Math.round(c.iceArmor || 0)}`],
    [t('雷抗/疫抗', 'Lgt / Plague'), `${Math.round(c.lightningArmor || 0)} / ${Math.round(c.plagueArmor || 0)}`],
    [t('暴击倍率', 'Crit Mult'), `${Number(c.critMultiplier || 0).toFixed(2)}×`],
    [t('韧性防御', 'Poise Def'), `${Math.round(c.poiseDefense || 0)}`],
    [t('伤害 / 掉落', 'Dmg / Drop'), `${Math.round(c.damage || 0)} / +${Math.round(c.itemDropBonus || 0)}%`],
    [t('经验倍率', 'EXP Mult'), `${Number(c.expMult || 1).toFixed(2)}×`],
    [t('时间流速', 'TimeScale'), `${Number(c.gameTimeScale || 1).toFixed(2)}×`],
  ];
  const dFrag = document.createDocumentFragment();
  for (const [k, v] of detailItems) {
    const cell = el('div', 'tele-detail-cell');
    cell.appendChild(el('span', 'tele-detail-k', k));
    cell.appendChild(el('span', 'tele-detail-v', v));
    dFrag.appendChild(cell);
  }
  details.appendChild(dFrag);
}

function renderQolToggles(snap) {
  const qol = (snap && snap.qol) || {};
  for (const k of QOL_KEYS) {
    const input = $(`qol-${k}`);
    if (!input) continue;
    const availKey = `${k}Available`;
    const available = Boolean(qol[availKey]);
    const on = Boolean(qol[k]);
    input.disabled = !available;
    if (input.checked !== on) input.checked = on;
    const tile = input.closest('.m3-toggle-tile');
    if (tile) tile.classList.toggle('is-on', on);
  }

  // Speed multiplier row shown only if engine exposes it
  const speedRow = $('qol-speed-row');
  if (speedRow) {
    const spAvail = Boolean(qol.speedMultAvailable);
    speedRow.hidden = !spAvail;
    if (spAvail) {
      const en = $('qol-speedMultEnabled');
      const sl = $('slider-qol-speed');
      const val = Number(qol.speedMultiplier) || 1.0;
      if (en && en.checked !== Boolean(qol.speedMultEnabled)) en.checked = Boolean(qol.speedMultEnabled);
      if (sl && document.activeElement !== sl) sl.value = val.toFixed(2);
      if ($('val-qol-speed')) $('val-qol-speed').textContent = `${val.toFixed(2)}×`;
    }
  }
}

function renderVitals(snap) {
  if (!snap) return;
  updateStatusPill();

  const demoBadge = $('badge-demo');
  if (demoBadge) demoBadge.hidden = !snap.demoMode;

  $('badge-pid').textContent = snap.pid ? `PID ${snap.pid}` : 'PID --';
  const frameTag = [
    snap.hasVerifiedFrame ? 'V' : '',
    snap.hasPredictedFrame ? 'P' : '',
    snap.simBridgeReady ? 'Sim' : '',
  ].filter(Boolean).join('+') || '--';
  $('badge-frame').textContent = frameTag;
  const statusText = (snap.statusMessage || t('等待游戏连接…', 'Waiting for game…')).trim();
  const statusEl = $('live-status-msg');
  statusEl.textContent = statusText;
  statusEl.hidden = false;
  const diagNote = $('attach-diag-note');
  if (diagNote) {
    const diag = describeAttachDiagnostics(snap);
    if (diag && (diag.isError || diag.text !== statusText)) {
      diagNote.textContent = diag.text;
      diagNote.classList.toggle('is-error', diag.isError);
      diagNote.hidden = false;
      if (diag.text === statusText) statusEl.hidden = true;
    } else {
      diagNote.hidden = true;
    }
  }

  $('val-hp').textContent = `${Math.round(snap.hp || 0)} / ${Math.round(snap.maxHp || 0)}`;
  $('val-stamina').textContent = `${Math.round(snap.stamina || 0)} / ${Math.round(snap.maxStamina || 0)}`;
  $('val-focus').textContent = `${Math.round(snap.focus || 0)} / ${Math.round(snap.maxFocus || 0)}`;

  updateBarFill('hp', 'fill-hp-clip', 'fallback-hp', 'ghost-hp', snap.hp, snap.maxHp);
  updateBarFill('stam', 'fill-stam-clip', 'fallback-stam', 'ghost-stam', snap.stamina, snap.maxStamina);
  updateBarFill('focus', 'fill-focus-clip', 'fallback-focus', 'ghost-focus', snap.focus, snap.maxFocus);

  renderCombatTelemetry(snap);

  // Sync standard F1-F7 toggles
  const tgl = snap.toggles || {};
  $('hint-toggles').textContent = snap.pendingToggleMask ? t('… 待确认，可再按取消', '… Pending. Tap to cancel.')
    : snap.coopAvailable ? snap.playerCount + t(' 人 · 仅本人，可能回滚', ' active · Self only · May roll back') : 'F1–F7';
  for (const [i, k] of TOGGLE_KEYS.entries()) {
    const input = $(`tgl-${k}`);
    if (!input) continue;
    if (k === 'freeUpgrades') {
      renderUpgradeControl();
      continue;
    }
    input.disabled = !snap.writeAllowed;
    const on = Boolean(tgl[k]);
    if (input.checked !== on) input.checked = on;
    const tile = input.closest('.m3-toggle-tile');
    if (tile) {
      tile.classList.toggle('is-on', on);
      const pending = !!(snap.pendingToggleMask & (1 << i));
      input.setAttribute('aria-busy', String(pending));
      const chip = tile.querySelector('.toggle-key');
      const hotkey = pending ? 'F' + (i + 1) + ' …' : 'F' + (i + 1);
      if (chip && chip.textContent !== hotkey) chip.textContent = hotkey;
    }
  }

  renderQolToggles(snap);

  // Level & Cerim badges
  $('val-level-badge').textContent = snap.level ? `Lv. ${snap.level}` : 'Lv. --';
  if (document.activeElement !== $('input-level') && snap.level > 0) {
    $('input-level').value = String(snap.level);
  }

  $('val-cerim-badge').textContent = snap.hasCerimCore
    ? String(snap.cerimCoreCurrency ?? 0)
    : '--';
  if (document.activeElement !== $('input-cerim') && snap.hasCerimCore) {
    $('input-cerim').value = String(snap.cerimCoreCurrency ?? 0);
  }

  // Currency
  const { gold, silver, copper } = splitGold(snap.gold || 0);
  $('val-cur-gold').textContent = String(gold);
  $('val-cur-silver').textContent = String(silver);
  $('val-cur-copper').textContent = String(copper);
  $('val-cur-crucible').textContent = String(snap.crucibleCurrency ?? 0);

  // Scribe recipes
  const learned = snap.hasRecipeProgress ? snap.learnedRecipeCount : '—';
  const total = snap.totalScribeRecipeCount || 943;
  $('scribe-progress-text').textContent = snap.unlockRecipesInFlight
    ? t(`抄写台配方解锁中… (${learned}/${total})`, `Unlocking recipes… (${learned}/${total})`)
    : t(`抄写台配方: ${learned} / ${total}`, `Scribe Recipes: ${learned} / ${total}`);

  // Action feedback toast
  const seq = Number(snap.lastActionSeq);
  if (Number.isFinite(seq) && seq >= 0) {
    if (state.lastActionSeqSeen === -1) {
      state.lastActionSeqSeen = seq;
    } else if (seq !== state.lastActionSeqSeen) {
      state.lastActionSeqSeen = seq;
      if (snap.lastActionMessage) {
        showToast(snap.lastActionMessage, snap.lastActionSuccess ? 'ok' : 'error');
        if (snap.lastActionSuccess) haptic('success');
      }
    }
  }
}

function renderClasses(snap) {
  const list = $('class-list');
  if (!list) return;
  const insightsById = new Map();
  if (snap && Array.isArray(snap.classInsights)) {
    for (const entry of snap.classInsights) {
      insightsById.set(Number(entry.classId), entry);
    }
  }

  const activeId = snap ? Number(snap.activeClassId || 0) : 0;
  const activeCls = api.classesById.get(activeId);
  const activeIns = insightsById.get(activeId);
  if (activeCls) {
    setImgSrc($('active-class-icon'), classIconUrl(activeCls.classId, activeCls.icon));
    $('active-class-name').textContent = getLang() === 'en'
      ? (activeCls.nameEn || activeCls.nameZh)
      : (activeCls.nameZh || activeCls.nameEn);
    $('active-class-pts').textContent = activeIns
      ? `${activeIns.currentPoints ?? 0} / ${activeIns.totalPoints ?? 0}`
      : '--';
  } else {
    setImgSrc($('active-class-icon'), '');
    $('active-class-name').textContent = activeId ? `#${activeId}` : '--';
    $('active-class-pts').textContent = '--';
  }

  clearNode(list);
  const classes = api.classes.length ? api.classes : [];
  if (!classes.length) {
    list.appendChild(el('p', 'empty-state', t('等待职业数据加载…', 'Waiting for class catalog…')));
    return;
  }

  const frag = document.createDocumentFragment();
  for (const cls of classes) {
    const cid = Number(cls.classId);
    const ins = insightsById.get(cid);
    const row = el('div', 'class-row');
    if (cid === activeId) row.classList.add('is-active-class');

    const img = el('img', 'class-crest-sm');
    img.alt = '';
    img.loading = 'lazy';
    setImgSrc(img, classIconUrl(cid, cls.icon));

    const info = el('div', 'class-row-info');
    const name = el('div', 'class-row-name', getLang() === 'en' ? (cls.nameEn || cls.nameZh) : (cls.nameZh || cls.nameEn));
    const sub = el('div', 'class-row-sub');
    const dot = el('span', 'disc-dot');
    if (ins && ins.discovered) dot.classList.add('is-disc');
    sub.appendChild(dot);
    const fac = getLang() === 'en' ? (cls.factionEn || '') : (cls.factionZh || '');
    const ptsText = ins ? `${ins.currentPoints ?? 0}` : '--';
    sub.appendChild(document.createTextNode(`${fac ? `${fac} · ` : ''}${ptsText} pts`));
    info.appendChild(name);
    info.appendChild(sub);

    const btns = el('div', 'class-row-btns');
    const btnAdd = el('button', 'm3-mini-btn', '+1k');
    btnAdd.type = 'button';
    btnAdd.addEventListener('click', () => {
      haptic('click');
      api.addClassInsight(cid, 1000).catch(() => {});
    });
    const btnUnlock = el('button', 'm3-mini-btn mini-gold', ins && ins.discovered ? t('满点', 'Max') : t('解锁', 'Unlock'));
    btnUnlock.type = 'button';
    btnUnlock.addEventListener('click', () => {
      playSfx('primary');
      haptic('success');
      if (ins && ins.discovered) api.setClassInsight(cid, 60000, true).catch(() => {});
      else api.setClassInsight(cid, Math.max(ins?.currentPoints || 0, 1000), true).catch(() => {});
    });
    btnAdd.disabled = btnUnlock.disabled = !snap?.writeAllowed;
    btns.appendChild(btnAdd);
    btns.appendChild(btnUnlock);

    row.appendChild(img);
    row.appendChild(info);
    row.appendChild(btns);
    frag.appendChild(row);
  }
  list.appendChild(frag);
}

// ==================== TAB 2: FINLEY & WORLD ====================
let worldCatalogPromise = null;

async function ensureWorldCatalogs() {
  if (state.finleyCatalog && state.whispersCatalog) return;
  if (worldCatalogPromise) return worldCatalogPromise;
  worldCatalogPromise = (async () => {
    try {
      const [fin, wh] = await Promise.all([
        mobileFetchJson('/api/catalog/finley').catch(() => null),
        mobileFetchJson('/api/catalog/whispers').catch(() => null),
      ]);
      if (fin) {
        state.finleyCatalog = fin;
        if (fin.projection) state.mapProj = { ...DEFAULT_MAP_PROJ, ...fin.projection };
      }
      if (wh) {
        state.whispersCatalog = wh;
        if (wh.projection && !state.finleyCatalog?.projection) {
          state.mapProj = { ...DEFAULT_MAP_PROJ, ...wh.projection };
        }
      }
      if (api.lastSnapshot) renderFinleyWorld(api.lastSnapshot, true);
      if (state.activeTab === 'finley') drawWorldMap();
    } finally {
      worldCatalogPromise = null;
    }
  })();
  return worldCatalogPromise;
}

function updateFinleyCountdownDisplay() {
  const arc = $('finley-ring-arc');
  const valEl = $('finley-timer-val');
  if (!valEl) return;
  if (state.finleyCountdownBaseSec < 0) {
    valEl.textContent = '--:--:--';
    if (arc) {
      arc.style.strokeDashoffset = String(FINLEY_RING_CIRCUMFERENCE);
      arc.classList.remove('is-urgent');
    }
    return;
  }
  const elapsed = Math.floor((Date.now() - state.finleyCountdownAtMs) / 1000);
  const rem = Math.max(0, state.finleyCountdownBaseSec - elapsed);
  valEl.textContent = formatDuration(rem);
  if (arc) {
    const cycle = 86400; // 24h daily reset cycle
    const frac = Math.max(0.03, Math.min(1, rem / cycle));
    arc.style.strokeDashoffset = String((1 - frac) * FINLEY_RING_CIRCUMFERENCE);
    arc.classList.toggle('is-urgent', rem < 60);
  }
}

function startFinleyCountdownTicker() {
  if (state.finleyTickTimer) return;
  state.finleyTickTimer = setInterval(updateFinleyCountdownDisplay, 1000);
}

function renderFinleyWorld(snap, force = false) {
  if (!snap) return;
  const f = snap.finley || {};
  const catSpots = (state.finleyCatalog && Array.isArray(state.finleyCatalog.spots)) ? state.finleyCatalog.spots : [];
  const catOffers = (state.finleyCatalog && Array.isArray(state.finleyCatalog.offers)) ? state.finleyCatalog.offers : [];

  const liveDot = $('finley-live-dot');
  const navDot = $('nav-dot-finley');
  const pill = $('finley-state-pill');
  const distEl = $('finley-dist-badge');
  const spotNameEl = $('finley-spot-name');
  const spotSubEl = $('finley-spot-sub');

  const st = Number(f.state) || 0; // 0=Unknown, 1=Trapped, 2=ActiveAtSpot, 3=Absent
  liveDot.classList.remove('is-active', 'is-trapped');
  pill.classList.remove('is-active', 'is-trapped');

  if (st === 2) {
    liveDot.classList.add('is-active');
    pill.classList.add('is-active');
    pill.textContent = t('在场 · 可交互', 'Active');
    if (navDot) navDot.hidden = false;
  } else if (st === 1) {
    liveDot.classList.add('is-trapped');
    pill.classList.add('is-trapped');
    pill.textContent = t('被困牢笼', 'Trapped');
    if (navDot) navDot.hidden = true;
  } else if (st === 3) {
    pill.textContent = t('轮换休眠中', 'Absent');
    if (navDot) navDot.hidden = true;
  } else {
    pill.textContent = snap.inWorld ? t('待解析', 'Pending') : t('未入世界', 'Offline');
    if (navDot) navDot.hidden = true;
  }

  const activeSpot = (f.activeSpotIndex >= 0 && f.activeSpotIndex < catSpots.length)
    ? catSpots[f.activeSpotIndex]
    : (st === 1 ? catSpots.find((s) => s.kind === 'trapped') : null);

  if (activeSpot) {
    spotNameEl.textContent = getLang() === 'en' ? (activeSpot.nameEn || activeSpot.nameZh) : (activeSpot.nameZh || activeSpot.nameEn);
    const tip = getLang() === 'en' ? (activeSpot.landmarkTipEn || activeSpot.regionEn) : (activeSpot.landmarkTipZh || activeSpot.regionZh);
    spotSubEl.textContent = tip || '';
  } else {
    spotNameEl.textContent = t('芬利 · 神秘商人', 'Finley · Merchant');
    const note = getLang() === 'en' ? f.statusNoteEn : f.statusNoteZh;
    spotSubEl.textContent = note || t('等待进入游戏世界读取芬利位置', 'Enter world to read live Finley location');
  }

  if (Number(f.distanceToHero) > 0 && st >= 1 && st <= 2) {
    distEl.textContent = `${compassDirection(f.dx, f.dz)} ${Math.round(f.distanceToHero)}m`;
  } else {
    distEl.textContent = '--';
  }

  const remSec = Number(f.dailyResetSecondsRemaining);
  if (Number.isFinite(remSec) && remSec >= 0) {
    state.finleyCountdownBaseSec = Math.floor(remSec);
    state.finleyCountdownAtMs = Date.now();
    $('finley-timer-note').textContent = f.timerIsLocalClock
      ? t('本地 07:00 刷新', 'Local 07:00 reset')
      : t('实时倒计时', 'Live timer');
    updateFinleyCountdownDisplay();
  }

  // CTAs
  const canRestock = Boolean(f.canRestock || snap.vendorsCanRestock);
  $('btn-finley-restock').disabled = !canRestock;
  $('btn-restock-all-vendors').disabled = !canRestock;
  $('btn-finley-teleport').disabled = !f.canTeleportTo;
  $('btn-finley-teleport').title = f.canTeleportTo ? '' : t('跨区块直传暂未开放以防坠落', 'Cross-chunk warp deferred for safety');

  // Barter Offers Carousel
  const liveOffers = Array.isArray(f.offers) ? f.offers : [];
  const offersSig = `${liveOffers.length}:${catOffers.length}:${getLang()}`;
  if (force || offersSig !== state.lastOffersSig) {
    state.lastOffersSig = offersSig;
    renderFinleyOffersCarousel(liveOffers, catOffers);
  }

  // Map Whisper counter & inset chips
  const ws = Array.isArray(snap.whispers) ? snap.whispers : [];
  const unlockedCount = ws.filter((w) => w.unlocked).length;
  $('badge-map-whispers').textContent = t(`低语 ${unlockedCount} / ${ws.length || 31}`, `Whispers ${unlockedCount} / ${ws.length || 31}`);

  const insetSig = `${unlockedCount}:${f.activeSpotIndex}:${state.whispersCatalog ? state.whispersCatalog.count : 0}:${catSpots.length}:${getLang()}`;
  if (force || insetSig !== state.lastInsetSig) {
    state.lastInsetSig = insetSig;
    renderMapInsetChips(snap);
  }

  // World Controls: Time, Weather, Plague, Danos, Whispers batch
  renderWorldControls(snap, force);

  if (state.activeTab === 'finley') drawWorldMap();
}

function renderFinleyOffersCarousel(liveOffers, catOffers) {
  const track = $('finley-offers-track');
  if (!track) return;
  clearNode(track);

  const catByGuid = new Map();
  for (const co of catOffers) catByGuid.set(String(co.offerGuid), co);

  const list = liveOffers.length
    ? liveOffers.map((lo) => {
        const co = catByGuid.get(String(lo.offerGuid)) || {};
        return { ...co, ...lo, _isLive: true };
      })
    : catOffers.slice(0, 18).map((co) => ({ ...co, _isLive: false }));

  if (!list.length) {
    track.appendChild(el('p', 'empty-state', t('等待易物目录加载…', 'Waiting for barter offers…')));
    return;
  }

  const frag = document.createDocumentFragment();
  for (const o of list) {
    const card = el('div', 'offer-card');
    if (o.isFixed) card.classList.add('is-fixed');

    const top = el('div', 'offer-top');
    const ic = el('img', 'offer-icon');
    ic.alt = '';
    ic.loading = 'lazy';
    const rMeta = api.itemsByGuid.get(String(o.rewardItemGuid || o.itemGuid || '0'));
    const rIdx = Number.isFinite(Number(o.rewardIcon)) && Number(o.rewardIcon) >= 0
      ? Number(o.rewardIcon)
      : (rMeta && rMeta.icon >= 0 ? rMeta.icon : -1);
    if (rIdx >= 0) setImgSrc(ic, itemIconUrl(rIdx));
    else ic.hidden = true;

    const rName = getLang() === 'en'
      ? (o.rewardItemNameEn || rMeta?.nameEn || o.rewardItemNameZh || 'Item')
      : (o.rewardItemNameZh || rMeta?.nameZh || o.rewardItemNameEn || '物品');
    const qty = o.quantity || o.rewardCount || 1;
    top.appendChild(ic);
    top.appendChild(el('div', 'offer-name', qty > 1 ? `${rName} ×${qty}` : rName));

    const cost = el('div', 'offer-cost');
    const cMeta = api.itemsByGuid.get(String(o.costItemGuid || '0'));
    const cIdx = Number.isFinite(Number(o.costIcon)) && Number(o.costIcon) >= 0
      ? Number(o.costIcon)
      : (cMeta && cMeta.icon >= 0 ? cMeta.icon : -1);
    if (cIdx >= 0) {
      const ci = el('img', 'offer-cost-icon');
      ci.alt = '';
      ci.loading = 'lazy';
      setImgSrc(ci, itemIconUrl(cIdx));
      cost.appendChild(ci);
    }
    const cName = getLang() === 'en'
      ? (o.costItemNameEn || cMeta?.nameEn || o.costItemNameZh || '?')
      : (o.costItemNameZh || cMeta?.nameZh || o.costItemNameEn || '?');
    cost.appendChild(el('span', '', `${cName} ×${o.costAmount || o.costCount || 1}`));

    const metaRow = el('div', 'offer-meta-row');
    const tag = el('span', `offer-tag ${o.isFixed ? 'is-fixed' : ''}`, o.isFixed ? t('固定', 'Fixed') : t('轮换', 'Rotating'));
    metaRow.appendChild(tag);
    if (o._isLive && o.remainingStock !== undefined) {
      metaRow.appendChild(el('span', '', t(`余 ${o.remainingStock}`, `${o.remainingStock} left`)));
    } else if (o.questGateZh || o.questGateEn) {
      metaRow.appendChild(el('span', '', t('任务', 'Quest')));
    }

    card.appendChild(top);
    card.appendChild(cost);
    card.appendChild(metaRow);
    frag.appendChild(card);
  }
  track.appendChild(frag);
}

function renderWorldControls(snap, force = false) {
  const rt = snap.realmTime || {};
  const hour = Number(rt.hourOfDay) || 0;
  const hh = String(Math.floor(hour) % 24).padStart(2, '0');
  const mm = String(Math.floor((hour % 1) * 60)).padStart(2, '0');
  const phase = getLang() === 'en' ? (rt.phaseEn || '') : (rt.phaseZh || '');
  $('badge-world-time').textContent = rt.available ? `${hh}:${mm}${phase ? ` · ${phase}` : ''}` : '--:--';

  const pauseEl = $('tgl-clock-pause');
  pauseEl.disabled = !rt.writable;
  if (pauseEl.checked !== Boolean(rt.paused)) pauseEl.checked = Boolean(rt.paused);

  const todActive = hour >= 4 && hour < 9 ? 'dawn'
    : hour >= 9 && hour < 17 ? 'noon'
    : hour >= 17 && hour < 21 ? 'dusk' : 'night';
  for (const btn of document.querySelectorAll('.tod-btn')) {
    btn.disabled = !rt.writable;
    btn.classList.toggle('is-active', rt.available && btn.dataset.tod === todActive);
  }

  const w = snap.weather || {};
  const wLabel = getLang() === 'en' ? (w.presetNameEn || '') : (w.presetNameZh || '');
  $('val-weather-preset').textContent = w.available ? (wLabel || (w.dynamicEnabled ? t('动态', 'Dynamic') : t('锁定', 'Locked'))) : '--';
  for (const btn of document.querySelectorAll('.weather-btn')) {
    btn.disabled = !w.writable;
    btn.classList.toggle('is-active', w.available && wLabel && btn.textContent === wLabel);
  }

  // Plague / Pestilence
  const p = snap.pestilence || {};
  if (p.available) {
    const pZone = getLang() === 'en' ? (p.zoneEn || p.zoneZh || '') : (p.zoneZh || p.zoneEn || '');
    $('plague-title').textContent = t(`全球瘟疫 Lv.${p.globalPlagueLevel || 0}`, `Global Plague Lv.${p.globalPlagueLevel || 0}`);
    $('plague-sub').textContent = p.active
      ? `${pZone || t('疫区爆发中', 'Outbreak active')} · ${Math.round(p.corruptionPct || 0)}%`
      : t('当前无剧烈瘟疫爆发', 'No active major outbreak');
    $('plague-badge').textContent = p.active ? t(`阶段 ${p.stage || 1}`, `Stage ${p.stage || 1}`) : t('平静', 'Calm');
  } else {
    $('plague-title').textContent = t('全球瘟疫等级 --', 'Global Plague --');
    $('plague-sub').textContent = t('等待进入游戏世界读取', 'Enter world to read plague state');
    $('plague-badge').textContent = '--';
  }

  // Danos Construction Projects
  const projs = Array.isArray(snap.danosProjects) ? snap.danosProjects : [];
  $('btn-danos-finish').disabled = !snap.danosCanInstantFinish;
  $('btn-unlock-whispers').disabled = !snap.whispersCanUnlockAll;

  const activeProjs = projs.filter((d) => !d.completed);
  $('val-danos-sub').textContent = projs.length
    ? t(`进行中 ${activeProjs.length} / 总计 ${projs.length}`, `${activeProjs.length} active / ${projs.length} total`)
    : t('暂无进行中的建造项目', 'No active projects');

  const dSig = `${projs.length}:${activeProjs.map((d) => `${d.projectGuid}:${d.remainingSeconds}`).join(',')}:${getLang()}`;
  if (force || dSig !== state.lastDanosSig) {
    state.lastDanosSig = dSig;
    const dList = $('danos-project-list');
    clearNode(dList);
    for (const d of projs.slice(0, 6)) {
      const row = el('div', 'danos-proj-row');
      const name = getLang() === 'en' ? (d.nameEn || d.nameZh) : (d.nameZh || d.nameEn);
      row.appendChild(el('span', '', name || t('建造项目', 'Project')));
      row.appendChild(el('span', 'mono-val', d.completed ? t('已完成', 'Done') : formatDuration(d.remainingSeconds)));
      dList.appendChild(row);
    }
  }
}

// ==================== INTERACTIVE ISOLA SACRA WORLD MAP ====================
function worldToMapUv(x, z) {
  const p = state.mapProj;
  return {
    u: p.scale * x + p.offsetU,
    v: -p.scale * z + p.offsetV,
  };
}

function isSurfaceUv(u, v) {
  return u >= -0.05 && u <= 1.05 && v >= -0.05 && v <= 1.05;
}

function renderMapInsetChips(snap) {
  const row = $('map-inset-chips');
  if (!row) return;
  clearNode(row);
  const f = snap.finley || {};
  const wsLive = Array.isArray(snap.whispers) ? snap.whispers : [];
  const wsLiveByIdx = new Map(wsLive.map((w) => [Number(w.catalogIndex), w]));
  const spots = (state.finleyCatalog && Array.isArray(state.finleyCatalog.spots)) ? state.finleyCatalog.spots : [];
  const whispers = (state.whispersCatalog && Array.isArray(state.whispersCatalog.whispers)) ? state.whispersCatalog.whispers : [];

  const frag = document.createDocumentFragment();

  // Underground / interior Finley spots
  for (const s of spots) {
    if (!s.isUnderground && !s.isInterior) continue;
    const isAct = Number(f.activeSpotIndex) === Number(s.index) && Number(f.state) === 2;
    const chip = el('button', 'inset-chip is-finley');
    chip.type = 'button';
    const label = getLang() === 'en' ? (s.nameEn || s.nameZh) : (s.nameZh || s.nameEn);
    chip.textContent = `${isAct ? '★ ' : ''}${t('芬利', 'Finley')} · ${label}`;
    chip.addEventListener('click', () => openMapPinSheet({ kind: 'finley', spot: s, isActive: isAct }));
    frag.appendChild(chip);
  }

  // Underground / interior Whispers
  for (const w of whispers) {
    if (!w.isUnderground && !w.isInterior && isSurfaceUv(w.mapU, w.mapV)) continue;
    const live = wsLiveByIdx.get(Number(w.catalogIndex));
    const unlocked = Boolean(live && live.unlocked);
    const chip = el('button', `inset-chip ${unlocked ? 'is-unlocked' : ''}`.trim());
    chip.type = 'button';
    chip.textContent = getLang() === 'en' ? (w.nameEn || w.nameZh) : (w.nameZh || w.nameEn);
    chip.addEventListener('click', () => openMapPinSheet({ kind: 'whisper', whisper: w, live }));
    frag.appendChild(chip);
  }

  row.appendChild(frag);
}

function drawWorldMap() {
  const canvas = $('world-map-canvas');
  if (!canvas || state.activeTab !== 'finley') return;
  const rect = canvas.getBoundingClientRect();
  if (rect.width < 10 || rect.height < 10) return;

  const dpr = Math.min(window.devicePixelRatio || 1, 2);
  const cw = Math.round(rect.width * dpr);
  const ch = Math.round(rect.height * dpr);
  if (canvas.width !== cw || canvas.height !== ch) {
    canvas.width = cw;
    canvas.height = ch;
  }

  const ctx = canvas.getContext('2d');
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  const W = rect.width;
  const H = rect.height;
  ctx.clearRect(0, 0, W, H);

  const baseSize = Math.min(W, H);
  const drawSize = baseSize * state.mapZoom;
  const ox = (W - drawSize) / 2 + state.mapPanX;
  const oy = (H - drawSize) / 2 + state.mapPanY;

  const mapImg = state.mapImages.MapIsolaSacra;
  if (mapImg && mapImg.complete && mapImg.naturalWidth > 0) {
    ctx.drawImage(mapImg, ox, oy, drawSize, drawSize);
  } else {
    ctx.fillStyle = '#181614';
    ctx.fillRect(ox, oy, drawSize, drawSize);
    ctx.fillStyle = '#8A8072';
    ctx.font = '600 12px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillText(t('地图加载中…', 'Loading Isola Sacra…'), W / 2, H / 2);
  }

  const snap = api.lastSnapshot || {};
  const toScreen = (u, v) => ({ x: ox + u * drawSize, y: oy + v * drawSize });
  const hitboxes = [];
  const tSec = performance.now() / 1000;

  // Plague bloom
  if (state.mapLayers.plague && snap.pestilence && snap.pestilence.active) {
    const pPos = toScreen(0.54, 0.50);
    const grad = ctx.createRadialGradient(pPos.x, pPos.y, 4, pPos.x, pPos.y, drawSize * 0.22);
    grad.addColorStop(0, 'rgba(184, 127, 214, 0.34)');
    grad.addColorStop(1, 'rgba(184, 127, 214, 0)');
    ctx.fillStyle = grad;
    ctx.beginPath();
    ctx.arc(pPos.x, pPos.y, drawSize * 0.22, 0, Math.PI * 2);
    ctx.fill();
  }

  // Surface Whispers
  if (state.mapLayers.whispers && state.whispersCatalog && Array.isArray(state.whispersCatalog.whispers)) {
    const wsLive = Array.isArray(snap.whispers) ? snap.whispers : [];
    const liveByIdx = new Map(wsLive.map((w) => [Number(w.catalogIndex), w]));
    const iconOn = state.mapImages.WhisperUnlockedIcon;
    const iconOff = state.mapImages.WhisperLockedIcon;

    for (const w of state.whispersCatalog.whispers) {
      if (w.isUnderground || w.isInterior || !isSurfaceUv(w.mapU, w.mapV)) continue;
      const pt = toScreen(w.mapU, w.mapV);
      if (pt.x < -20 || pt.x > W + 20 || pt.y < -20 || pt.y > H + 20) continue;
      const live = liveByIdx.get(Number(w.catalogIndex));
      const unlocked = Boolean(live && live.unlocked);
      const sz = unlocked ? 18 : 14;

      if (unlocked && iconOn && iconOn.complete && iconOn.naturalWidth > 0) {
        ctx.save();
        ctx.beginPath();
        ctx.arc(pt.x, pt.y, 10, 0, Math.PI * 2);
        ctx.fillStyle = 'rgba(118, 231, 206, 0.2)';
        ctx.fill();
        ctx.drawImage(iconOn, pt.x - sz / 2, pt.y - sz / 2, sz, sz);
        ctx.restore();
      } else if (!unlocked && iconOff && iconOff.complete && iconOff.naturalWidth > 0) {
        ctx.save();
        ctx.globalAlpha = 0.72;
        ctx.drawImage(iconOff, pt.x - sz / 2, pt.y - sz / 2, sz, sz);
        ctx.restore();
      } else {
        ctx.beginPath();
        ctx.arc(pt.x, pt.y, unlocked ? 5 : 4, 0, Math.PI * 2);
        ctx.fillStyle = unlocked ? '#76E7CE' : '#8A8072';
        ctx.fill();
      }

      hitboxes.push({ x: pt.x, y: pt.y, r: 20, payload: { kind: 'whisper', whisper: w, live } });
    }
  }

  // Surface Finley Spots
  if (state.mapLayers.finley && state.finleyCatalog && Array.isArray(state.finleyCatalog.spots)) {
    const f = snap.finley || {};
    const pinAct = state.mapImages.FinleyPortraitPin;
    const pinOff = state.mapImages.FinleyMapPin;

    for (const s of state.finleyCatalog.spots) {
      if (s.kind === 'sacrament_sign' || s.isUnderground || s.isInterior || !isSurfaceUv(s.mapU, s.mapV)) continue;
      const pt = toScreen(s.mapU, s.mapV);
      const isActive = (Number(f.state) === 2 && Number(f.activeSpotIndex) === Number(s.index))
        || (Number(f.state) === 1 && s.kind === 'trapped');

      if (isActive) {
        if (!PREFERS_REDUCED_MOTION) {
          const pulse = (tSec % 2.2) / 2.2;
          const r = 14 + pulse * 24;
          ctx.beginPath();
          ctx.arc(pt.x, pt.y, r, 0, Math.PI * 2);
          ctx.strokeStyle = `rgba(207, 166, 91, ${(1 - pulse) * 0.75})`;
          ctx.lineWidth = 2.2;
          ctx.stroke();
        }
        if (pinAct && pinAct.complete && pinAct.naturalWidth > 0) {
          ctx.drawImage(pinAct, pt.x - 18, pt.y - 18, 36, 36);
        } else {
          ctx.beginPath();
          ctx.arc(pt.x, pt.y, 11, 0, Math.PI * 2);
          ctx.fillStyle = '#CFA65B';
          ctx.fill();
        }
      } else {
        ctx.save();
        ctx.globalAlpha = s.kind === 'trapped' ? 0.5 : 0.85;
        if (pinOff && pinOff.complete && pinOff.naturalWidth > 0) {
          ctx.drawImage(pinOff, pt.x - 12, pt.y - 12, 24, 24);
        } else {
          ctx.beginPath();
          ctx.arc(pt.x, pt.y, 6, 0, Math.PI * 2);
          ctx.fillStyle = '#A39889';
          ctx.fill();
        }
        ctx.restore();
      }
      hitboxes.push({ x: pt.x, y: pt.y, r: isActive ? 26 : 20, payload: { kind: 'finley', spot: s, isActive } });
    }
  }

  // Hero dot
  if (state.mapLayers.hero && snap.heroPosValid && snap.heroPos) {
    const uv = worldToMapUv(snap.heroPos.x || 0, snap.heroPos.z || 0);
    if (isSurfaceUv(uv.u, uv.v)) {
      const pt = toScreen(uv.u, uv.v);
      ctx.save();
      ctx.beginPath();
      ctx.arc(pt.x, pt.y, 10, 0, Math.PI * 2);
      ctx.fillStyle = 'rgba(232, 224, 210, 0.25)';
      ctx.fill();
      ctx.beginPath();
      ctx.arc(pt.x, pt.y, 5.5, 0, Math.PI * 2);
      ctx.fillStyle = '#E8E0D2';
      ctx.fill();
      ctx.lineWidth = 2;
      ctx.strokeStyle = '#131211';
      ctx.stroke();
      ctx.restore();
    }
  }

  state.mapPinsHitbox = hitboxes;
}

function startMapPulseLoop() {
  if (state.mapRafId || PREFERS_REDUCED_MOTION) return;
  const tick = () => {
    if (state.activeTab !== 'finley' || document.visibilityState !== 'visible') {
      state.mapRafId = 0;
      return;
    }
    drawWorldMap();
    state.mapRafId = requestAnimationFrame(tick);
  };
  state.mapRafId = requestAnimationFrame(tick);
}

function stopMapPulseLoop() {
  if (state.mapRafId) {
    cancelAnimationFrame(state.mapRafId);
    state.mapRafId = 0;
  }
}

function clampMapPan() {
  const maxPan = 220 * state.mapZoom;
  state.mapPanX = clamp(state.mapPanX, -maxPan, maxPan);
  state.mapPanY = clamp(state.mapPanY, -maxPan, maxPan);
}

function openMapPinSheet(payload) {
  const titleEl = $('sheet-map-pin-title');
  const badgesEl = $('pin-sheet-badges');
  const descEl = $('pin-sheet-desc');
  const coordsEl = $('pin-sheet-coords');
  const actionsEl = $('pin-sheet-actions');
  clearNode(badgesEl);
  clearNode(actionsEl);

  const snap = api.lastSnapshot || {};

  if (payload.kind === 'finley') {
    const s = payload.spot;
    titleEl.textContent = getLang() === 'en' ? (s.nameEn || s.nameZh) : (s.nameZh || s.nameEn);
    badgesEl.appendChild(el('span', 'insp-chip', payload.isActive ? t('芬利当前在此', 'Finley is here') : t('轮换出没点', 'Roaming spot')));
    if (s.regionZh || s.regionEn) {
      badgesEl.appendChild(el('span', 'insp-chip', getLang() === 'en' ? s.regionEn : s.regionZh));
    }
    descEl.textContent = getLang() === 'en' ? (s.landmarkTipEn || '') : (s.landmarkTipZh || '');
    coordsEl.textContent = `X: ${Number(s.x || 0).toFixed(1)} · Y: ${Number(s.y || 0).toFixed(1)} · Z: ${Number(s.z || 0).toFixed(1)}`;

    if (payload.isActive) {
      const btnRestock = el('button', 'm3-btn-tonal-gold full-w', t('一键补货 (全部商人)', 'Restock All Vendors'));
      btnRestock.type = 'button';
      btnRestock.disabled = !(snap.finley?.canRestock || snap.vendorsCanRestock);
      btnRestock.addEventListener('click', () => {
        playSfx('primary');
        haptic('success');
        mobilePostAction('/api/finley/restock', {}, t('已请求补货', 'Restock requested')).catch(() => {});
        closeSheet('sheet-map-pin');
      });
      actionsEl.appendChild(btnRestock);
    } else if (s.kind === 'roaming' && snap.finley?.canRelocate) {
      const btnReloc = el('button', 'm3-btn-tonal-gold full-w', t('切换芬利至此点位', 'Relocate Finley Here'));
      btnReloc.type = 'button';
      btnReloc.addEventListener('click', () => {
        playSfx('primary');
        haptic('success');
        mobilePostAction('/api/finley/relocate', { spotIndex: Number(s.index) }, t('已请求切换点位', 'Relocate requested')).catch(() => {});
        closeSheet('sheet-map-pin');
      });
      actionsEl.appendChild(btnReloc);
    }
  } else if (payload.kind === 'whisper') {
    const w = payload.whisper;
    const live = payload.live;
    titleEl.textContent = getLang() === 'en' ? (w.nameEn || w.nameZh) : (w.nameZh || w.nameEn);
    badgesEl.appendChild(el('span', 'insp-chip', live && live.unlocked ? t('已解锁', 'Unlocked') : t('未解锁', 'Locked')));
    badgesEl.appendChild(el('span', 'insp-chip', getLang() === 'en' ? (w.regionEn || '') : (w.regionZh || '')));
    if (w.isUnderground || w.isInterior) badgesEl.appendChild(el('span', 'insp-chip', t('地下/室内', 'Underground')));
    descEl.textContent = live && Number(live.distanceToHero) > 0
      ? t(`距当前位置约 ${Math.round(live.distanceToHero)} 米`, `~${Math.round(live.distanceToHero)}m from hero`)
      : t('点击下方按钮可尝试解锁或传送。', 'Use actions below to unlock or warp.');
    coordsEl.textContent = `X: ${Number(w.x || 0).toFixed(1)} · Y: ${Number(w.y || 0).toFixed(1)} · Z: ${Number(w.z || 0).toFixed(1)}`;

    if (snap.whispersCanTeleport) {
      const btnTp = el('button', 'm3-btn-tonal-gold full-w', t('传送至此低语', 'Warp to Whisper'));
      btnTp.type = 'button';
      btnTp.addEventListener('click', () => {
        playSfx('primary');
        haptic('success');
        mobilePostAction('/api/whispers/teleport', { catalogIndex: Number(w.catalogIndex) }, t('正在传送…', 'Warping…')).catch(() => {});
        closeSheet('sheet-map-pin');
      });
      actionsEl.appendChild(btnTp);
    }
    if (snap.whispersCanUnlockAll && (!live || !live.unlocked)) {
      const btnUnl = el('button', 'm3-btn-outlined full-w', t('解锁全部低语', 'Unlock All Whispers'));
      btnUnl.type = 'button';
      btnUnl.addEventListener('click', () => {
        playSfx('primary');
        haptic('success');
        mobilePostAction('/api/whispers/unlock-all', {}, t('已请求解锁全部低语', 'Unlocking whispers…')).catch(() => {});
        closeSheet('sheet-map-pin');
      });
      actionsEl.appendChild(btnUnl);
    }
  }

  openSheet('sheet-map-pin');
}

function openFinleySpotsSheet() {
  const box = $('finley-spots-list');
  if (!box) return;
  clearNode(box);
  const spots = (state.finleyCatalog && Array.isArray(state.finleyCatalog.spots)) ? state.finleyCatalog.spots : [];
  const f = (api.lastSnapshot && api.lastSnapshot.finley) || {};
  if (!spots.length) {
    box.appendChild(el('p', 'empty-state', t('等待芬利点位数据加载…', 'Waiting for Finley spots…')));
  } else {
    const frag = document.createDocumentFragment();
    for (const s of spots) {
      if (s.kind === 'sacrament_sign') continue;
      const isAct = Number(f.state) === 2 && Number(f.activeSpotIndex) === Number(s.index);
      const card = el('div', `spot-row-card ${isAct ? 'is-active' : ''}`.trim());
      const meta = el('div', 'spot-row-meta');
      const name = getLang() === 'en' ? (s.nameEn || s.nameZh) : (s.nameZh || s.nameEn);
      meta.appendChild(el('div', 'spot-row-name', `${isAct ? '★ ' : ''}${name}`));
      const tip = getLang() === 'en' ? (s.landmarkTipEn || s.regionEn) : (s.landmarkTipZh || s.regionZh);
      meta.appendChild(el('div', 'spot-row-sub', tip || ''));
      card.appendChild(meta);

      if (s.kind === 'roaming') {
        const btn = el('button', 'm3-mini-btn mini-gold', isAct ? t('当前', 'Here') : t('切换', 'Move'));
        btn.type = 'button';
        btn.disabled = isAct || !f.canRelocate;
        btn.addEventListener('click', () => {
          playSfx('primary');
          haptic('success');
          mobilePostAction('/api/finley/relocate', { spotIndex: Number(s.index) }, t('已请求切换芬利点位', 'Relocate requested')).catch(() => {});
          closeSheet('sheet-finley-spots');
        });
        card.appendChild(btn);
      }
      frag.appendChild(card);
    }
    box.appendChild(frag);
  }
  openSheet('sheet-finley-spots');
}

// ==================== TAB 3: INVENTORY, PRESETS & GOD-ROLL FORGE ====================
function renderBagCatChips() {
  const row = $('bag-cat-chips');
  if (!row) return;
  clearNode(row);
  const haloUrl = spriteUrl('TabSelectionRing');
  for (const tab of BAG_FILTER_TABS) {
    const selected = state.bagFilterId === tab.id;
    const chip = el('button', 'm3-chip');
    chip.type = 'button';
    if (selected) chip.classList.add('is-selected');
    chip.setAttribute('aria-pressed', selected ? 'true' : 'false');

    const iconWrap = el('span', 'chip-cat-icon-wrap');
    const halo = el('img', 'chip-halo');
    halo.alt = '';
    setImgSrc(halo, haloUrl);
    const icon = el('img', 'chip-cat-icon');
    icon.alt = '';
    setImgSrc(icon, spriteUrl(selected ? tab.spriteSelected : tab.sprite));
    iconWrap.appendChild(halo);
    iconWrap.appendChild(icon);

    chip.appendChild(iconWrap);
    chip.appendChild(el('span', '', getLang() === 'en' ? tab.labelEn : tab.labelZh));
    chip.addEventListener('click', () => {
      state.bagFilterId = tab.id;
      haptic('click');
      renderBagCatChips();
      renderBag(api.lastSnapshot, true);
    });
    row.appendChild(chip);
  }
}

function getItemLabel(catItem, fallbackGuid) {
  if (!catItem) return fallbackGuid ? `GUID ${fallbackGuid.slice(-6)}` : t('未知物品', 'Unknown');
  return getLang() === 'en'
    ? (catItem.nameEn || catItem.nameZh || catItem.internalName || fallbackGuid)
    : (catItem.nameZh || catItem.nameEn || catItem.internalName || fallbackGuid);
}

function renderBag(snap, force = false) {
  const grid = $('inv-grid');
  const empty = $('inv-empty');
  if (!grid || !empty) return;
  if (!force && snap && snap.bagRevision === state.lastBagRevRendered) return;
  if (snap && Number.isFinite(snap.bagRevision)) state.lastBagRevRendered = snap.bagRevision;

  const items = (snap && Array.isArray(snap.bagItems)) ? snap.bagItems : [];
  const tokens = splitSearchTokens(state.bagSearch);

  const filtered = [];
  for (const bi of items) {
    const guid = String(bi.itemGuid || '0');
    const meta = api.itemsByGuid.get(guid);
    const cat = meta ? meta.cat : 15;
    if (!matchesBagFilter(cat, state.bagFilterId)) continue;
    if (tokens.length) {
      const hay = `${meta?.nameZh || ''} ${meta?.nameEn || ''} ${meta?.internalName || ''} ${guid}`;
      if (!matchesTokens(hay, tokens)) continue;
    }
    filtered.push({ bi, meta, guid });
  }

  clearNode(grid);
  if (!filtered.length) {
    empty.hidden = false;
    return;
  }
  empty.hidden = true;

  const selFrameUrl = spriteUrl('SlotSelectedFrame');
  const eqBadgeUrl = spriteUrl('SlotEquippedBadge');
  const exaltedUrl = spriteUrl('SlotExaltedIndicator');
  const frag = document.createDocumentFragment();

  for (const { bi, meta, guid } of filtered) {
    const rarity = clampInt(bi.rarity, 0, 3, 0);
    const isSel = state.selectedBagRef
      && state.selectedBagRef.index === bi.refIndex
      && state.selectedBagRef.version === bi.refVersion;
    const isExalted = Array.isArray(bi.affixes)
      && bi.affixes.some((a) => a && Number(a.exaltStacks) > 0);

    const tile = el('button', 'inv-tile');
    tile.type = 'button';
    if (isSel) tile.classList.add('is-selected');
    tile.setAttribute('aria-label', `${getItemLabel(meta, guid)} Lv.${bi.level || 1}`);

    const bg = el('img', 'tile-bg');
    bg.alt = '';
    setImgSrc(bg, spriteUrl(RARITY_BG_SPRITES[rarity]));
    tile.appendChild(bg);

    if (isExalted && exaltedUrl) {
      const ex = el('img', 'tile-exalted');
      ex.alt = '';
      setImgSrc(ex, exaltedUrl);
      tile.appendChild(ex);
    }

    if (meta && meta.icon >= 0) {
      const ic = el('img', 'tile-icon');
      ic.alt = '';
      ic.loading = 'lazy';
      setImgSrc(ic, itemIconUrl(meta.icon));
      tile.appendChild(ic);
    }

    const frame = el('img', 'tile-frame');
    frame.alt = '';
    setImgSrc(frame, selFrameUrl);
    tile.appendChild(frame);

    if (bi.equipped) {
      const eq = el('img', 'tile-equipped');
      eq.alt = '';
      setImgSrc(eq, eqBadgeUrl);
      tile.appendChild(eq);
    }

    if (bi.hasStats || (bi.level && bi.level > 1)) {
      tile.appendChild(el('span', 'tile-lvl', `L${bi.level || 1}`));
    }
    if ((bi.count || 0) > 1) {
      tile.appendChild(el('span', 'tile-count', String(bi.count)));
    }
    if (rarity > 0) {
      const rb = el('span', 'tile-rarity-bar');
      rb.style.background = RARITY_COLORS[rarity];
      tile.appendChild(rb);
    }

    tile.addEventListener('click', () => {
      state.selectedBagRef = { index: bi.refIndex, version: bi.refVersion };
      haptic('click');
      openItemInspector(bi);
    });
    frag.appendChild(tile);
  }
  grid.appendChild(frag);
}

async function openPresetsSheet(targetItem = null) {
  state.presetsTargetItem = targetItem;
  const banner = $('presets-forge-target');
  if (targetItem) {
    const meta = api.itemsByGuid.get(String(targetItem.itemGuid || '0'));
    banner.textContent = t(
      `锻造目标: ${getItemLabel(meta, String(targetItem.itemGuid || ''))} — 点模板可直接覆写`,
      `Forge target: ${getItemLabel(meta, String(targetItem.itemGuid || ''))}`
    );
    banner.hidden = false;
  } else {
    banner.hidden = true;
  }
  openSheet('sheet-presets');
  try {
    const res = await mobileFetchJson('/api/presets');
    state.presets = Array.isArray(res?.presets) ? res.presets : [];
    state.presetsLoaded = true;
  } catch {
    state.presets = [];
  }
  renderPresetsList();
}

function renderPresetsList() {
  const box = $('presets-list');
  if (!box) return;
  clearNode(box);

  if (!state.presets.length) {
    box.appendChild(el('p', 'empty-state', t('暂无预设模板（请确认服务端已支持预设接口）', 'No presets available')));
    return;
  }

  const frag = document.createDocumentFragment();
  for (const p of state.presets) {
    const card = el('div', `preset-card ${p.isBuiltin ? 'is-builtin' : ''}`.trim());
    const head = el('div', 'preset-head');
    head.appendChild(el('div', 'preset-title', getLang() === 'en' ? (p.nameEn || p.nameZh || p.id) : (p.nameZh || p.nameEn || p.id)));
    head.appendChild(el('span', 'insp-chip', p.isBuiltin ? t('内置毕业', 'Meta') : t('自定义', 'Saved')));

    const desc = el('div', 'preset-desc', getLang() === 'en' ? (p.descEn || p.descZh || '') : (p.descZh || p.descEn || ''));

    const badges = el('div', 'preset-badges');
    const rBadge = el('span', 'insp-chip', rarityName(clampInt(p.rarity, 0, 3, 2)));
    rBadge.style.color = RARITY_COLORS[clampInt(p.rarity, 0, 3, 2)];
    badges.appendChild(rBadge);
    badges.appendChild(el('span', 'insp-chip', `Lv.${p.itemLevel || 40}`));
    if (p.potentialGemSlots > 0) badges.appendChild(el('span', 'insp-chip', t(`${p.potentialGemSlots} 孔`, `${p.potentialGemSlots} sock`)));
    if (Array.isArray(p.affixes)) badges.appendChild(el('span', 'insp-chip', t(`${p.affixes.length} 词缀`, `${p.affixes.length} affix`)));

    const acts = el('div', 'preset-actions');
    const btnApply = el('button', 'm3-btn-tonal-gold grow', state.presetsTargetItem ? t('一键覆写锻造', 'Forge Selected') : t('一键发放预设', 'Apply / Grant'));
    btnApply.type = 'button';
    btnApply.addEventListener('click', () => {
      playSfx('primary');
      haptic('success');
      const body = { id: p.id };
      if (state.presetsTargetItem) {
        body.refIndex = state.presetsTargetItem.refIndex;
        body.refVersion = state.presetsTargetItem.refVersion;
      }
      mobilePostAction('/api/presets/apply', body, t('已应用预设模板', 'Preset applied')).then(() => {
        closeSheet('sheet-presets');
      }).catch(() => {});
    });
    acts.appendChild(btnApply);

    if (!p.isBuiltin) {
      const btnDel = el('button', 'm3-btn-outlined', t('删除', 'Del'));
      btnDel.type = 'button';
      btnDel.addEventListener('click', async () => {
        haptic('click');
        await mobilePostAction('/api/presets/delete', { id: p.id }, t('已删除预设', 'Preset deleted')).catch(() => {});
        state.presets = state.presets.filter((x) => x.id !== p.id);
        renderPresetsList();
      });
      acts.appendChild(btnDel);
    }

    card.appendChild(head);
    if (desc.textContent) card.appendChild(desc);
    card.appendChild(badges);
    card.appendChild(acts);
    frag.appendChild(card);
  }
  box.appendChild(frag);
}

// ==================== ITEM INSPECTOR, SPAWNER & AFFIX SHEETS ====================
function openItemInspector(bagItem) {
  state.inspItem = bagItem;
  const guid = String(bagItem.itemGuid || '0');
  const meta = api.itemsByGuid.get(guid);
  const cap = readCap(meta);
  const rarity = clampInt(bagItem.rarity, 0, 3, 0);

  setImgSrc($('insp-slot-bg'), spriteUrl(RARITY_BG_SPRITES[rarity]));
  setImgSrc($('insp-item-icon'), meta && meta.icon >= 0 ? itemIconUrl(meta.icon) : '');
  $('insp-eq-badge').hidden = !bagItem.equipped;

  const nameEl = $('insp-item-name');
  nameEl.textContent = getItemLabel(meta, guid);
  nameEl.style.color = RARITY_COLORS[rarity];
  $('insp-item-sub').textContent = `${itemCatName(meta ? meta.cat : 15)} · #${guid.slice(-8)}`;

  const chips = $('insp-item-chips');
  clearNode(chips);
  const rChip = el('span', 'insp-chip', rarityName(rarity));
  rChip.style.color = RARITY_COLORS[rarity];
  chips.appendChild(rChip);
  if (bagItem.equipped) chips.appendChild(el('span', 'insp-chip', t('已装备', 'Equipped')));
  if (bagItem.hasDurability) chips.appendChild(el('span', 'insp-chip', `${bagItem.durability}/${bagItem.maxDurability}`));

  $('wrap-insp-count').hidden = !cap.stackable;
  $('input-insp-count').value = String(clampInt(bagItem.count, 1, 9999, 1));
  $('wrap-insp-level').hidden = !cap.stats;
  $('input-insp-level').value = String(clampInt(bagItem.level, 1, 40, 1));
  $('wrap-insp-rarity').hidden = !cap.enchantable;
  populateRaritySelect($('select-insp-rarity'), false, cap.maxRarity);
  $('select-insp-rarity').value = String(Math.min(rarity, cap.maxRarity >= 0 ? cap.maxRarity : 3));

  const capNotes = [];
  if (cap.maxRarity === 0) capNotes.push(t('此物品仅支持普通(白)品质', 'White rarity only'));
  if (cap.maxRarity === 1) capNotes.push(t('此物品最高支持魔法(蓝)品质', 'Max Magic (Blue) rarity'));
  if (cap.maxRarity === 2) capNotes.push(t('此物品最高支持瘟疫(紫)品质', 'Max Plagued (Purple) rarity'));
  const capNoteEl = $('insp-cap-note');
  capNoteEl.textContent = capNotes.join(' · ');
  capNoteEl.hidden = capNotes.length === 0;
  $('btn-insp-repair').hidden = !bagItem.hasDurability;

  const showPot = cap.potential || cap.sockets;
  $('sec-insp-potential').hidden = !showPot;
  if (showPot) {
    $('wrap-pot-sockets').hidden = !cap.potential;
    $('wrap-pot-extra').hidden = cap.potential;
    $('wrap-pot-links').hidden = !cap.links;
    $('wrap-pot-stored').hidden = !cap.potential;
    $('input-pot-sockets').value = String(clampInt(bagItem.potentialGemSlots, 0, 4, 0));
    $('input-pot-extra').value = String(clampInt(bagItem.extraGemSlots, 0, 3, 0));
    $('input-pot-links').value = String(clampInt(bagItem.fusionLinks, 0, 2, 0));
    $('input-pot-stored').value = String(clampInt(bagItem.storedPotential, 0, 999, 0));
    const potNote = $('insp-pot-note');
    potNote.textContent = cap.potential
      ? t('潜能装备：白装1–4孔、蓝/紫装0–3孔；融合链需孔数 ≥ 链数×2', 'Potential gear: 1–4 white / 0–3 enchanted sockets; sockets ≥ links×2')
      : t('独特/非潜能装备：使用额外宝石孔 (0–3)', 'Non-potential / Unique: uses Extra Gem Slots (0–3)');
    potNote.hidden = false;
  }

  const showAffixes = cap.enchantable || bagItem.hasEnchantment;
  $('sec-insp-affixes').hidden = !showAffixes;
  if (showAffixes) {
    state.inspAffixesDraft = Array.isArray(bagItem.affixes)
      ? bagItem.affixes.filter((a) => a && a.guid && String(a.guid) !== '0').map((a) => ({
          guid: String(a.guid),
          level: clampInt(a.level, 1, 10, 10),
          exaltStacks: clampInt(a.exaltStacks, 0, 3, 0),
        }))
      : [];
    const f = bagItem.facet;
    state.inspFacetDraft = f && f.guid && String(f.guid) !== '0'
      ? { guid: String(f.guid), level: clampInt(f.level, 1, 10, 10), exaltStacks: clampInt(f.exaltStacks, 0, 3, 0) }
      : { guid: '0', level: 1, exaltStacks: 0 };
    renderInspectorAffixes();
  }

  if (!$('sheet-item').open) openSheet('sheet-item');
}

function affixDisplayName(guid) {
  const g = String(guid || '0');
  if (!g || g === '0') return t('(空)', '(None)');
  const af = api.affixesByGuid.get(g);
  if (!af) return `Affix #${g.slice(-6)}`;
  return getLang() === 'en' ? (af.nameEn || af.nameZh || af.internalName || g) : (af.nameZh || af.nameEn || af.internalName || g);
}

function renderInspectorAffixes() {
  $('lbl-insp-affixes').textContent = t(`词缀编辑 (${state.inspAffixesDraft.length}/${MAX_AFFIXES})`, `Affixes (${state.inspAffixesDraft.length}/${MAX_AFFIXES})`);
  const facetBox = $('insp-facet-box');
  clearNode(facetBox);
  facetBox.appendChild(el('span', 'affix-slot-name', `${t('刻面', 'Facet')}: ${affixDisplayName(state.inspFacetDraft.guid)}`));
  const fBtns = el('div', 'inline-actions');
  const fPick = el('button', 'm3-mini-btn', t('选择', 'Pick'));
  fPick.type = 'button';
  fPick.addEventListener('click', () => openAffixPicker({ kind: 'facet' }));
  fBtns.appendChild(fPick);
  if (state.inspFacetDraft.guid !== '0') {
    const fClr = el('button', 'm3-mini-btn', t('清', 'Clr'));
    fClr.type = 'button';
    fClr.addEventListener('click', () => {
      state.inspFacetDraft = { guid: '0', level: 1, exaltStacks: 0 };
      renderInspectorAffixes();
    });
    fBtns.appendChild(fClr);
  }
  facetBox.appendChild(fBtns);

  const list = $('insp-affix-list');
  clearNode(list);
  if (!state.inspAffixesDraft.length) {
    list.appendChild(el('p', 'empty-state', t('当前无词缀，点击右上角「+ 词缀」添加', 'No affixes yet — tap "+ Affix" to add')));
    return;
  }

  state.inspAffixesDraft.forEach((slot, idx) => {
    const card = el('div', 'affix-slot-card');
    const top = el('div', 'affix-slot-top');
    const afMeta = api.affixesByGuid.get(slot.guid);
    const title = el('span', 'affix-slot-name', affixDisplayName(slot.guid));
    if (afMeta && AFFIX_TYPE_COLORS[afMeta.enchType]) title.style.color = AFFIX_TYPE_COLORS[afMeta.enchType];
    const actions = el('div', 'inline-actions');
    const btnRep = el('button', 'm3-mini-btn', t('换', 'Swap'));
    btnRep.type = 'button';
    btnRep.addEventListener('click', () => openAffixPicker({ kind: 'slot', index: idx }));
    const btnDel = el('button', 'm3-mini-btn', '✕');
    btnDel.type = 'button';
    btnDel.setAttribute('aria-label', t('删除词缀', 'Remove affix'));
    btnDel.addEventListener('click', () => {
      state.inspAffixesDraft.splice(idx, 1);
      haptic('click');
      renderInspectorAffixes();
    });
    actions.appendChild(btnRep);
    actions.appendChild(btnDel);
    top.appendChild(title);
    top.appendChild(actions);

    const ctrls = el('div', 'affix-slot-ctrls');
    const tierPair = el('label', 'affix-num-pair', t('阶 T', 'Tier'));
    const tierIn = document.createElement('input');
    tierIn.type = 'number';
    tierIn.min = '1';
    tierIn.max = '10';
    tierIn.inputMode = 'numeric';
    tierIn.value = String(slot.level);
    tierIn.addEventListener('change', () => {
      slot.level = clampInt(tierIn.value, 1, 10, 10);
      tierIn.value = String(slot.level);
    });
    tierPair.appendChild(tierIn);

    const exaltPair = el('label', 'affix-num-pair', t('升华', 'Exalt'));
    const exaltIn = document.createElement('input');
    exaltIn.type = 'number';
    exaltIn.min = '0';
    exaltIn.max = '3';
    exaltIn.inputMode = 'numeric';
    exaltIn.value = String(slot.exaltStacks);
    exaltIn.addEventListener('change', () => {
      slot.exaltStacks = clampInt(exaltIn.value, 0, 3, 0);
      exaltIn.value = String(slot.exaltStacks);
    });
    exaltPair.appendChild(exaltIn);

    ctrls.appendChild(tierPair);
    ctrls.appendChild(exaltPair);
    card.appendChild(top);
    card.appendChild(ctrls);
    list.appendChild(card);
  });
}

function openSpawner(mode = 'give', opts = {}) {
  state.spawnerMode = mode;
  state.spawnerPage = 1;
  state.spawnerSelectedGuid = '';

  const isTx = mode === 'transform' && state.inspItem;
  const canEdit = !!api.lastSnapshot?.writeAllowed;
  $('sheet-spawner').querySelector('footer').hidden = !canEdit;
  $('sheet-spawner-title').textContent = !canEdit ? t('物品图鉴', 'Item catalog') : isTx
    ? t('幻化目标物品', 'Transform Target')
    : t(`物品刷取 (${api.items.length || 2246})`, `Item Spawner (${api.items.length || 2246})`);

  const banner = $('spawner-transform-banner');
  if (isTx) {
    const meta = api.itemsByGuid.get(String(state.inspItem.itemGuid || '0'));
    banner.textContent = t(`目标槽位: ${getItemLabel(meta, String(state.inspItem.itemGuid || ''))} (将原地替换)`, `Replacing: ${getItemLabel(meta, String(state.inspItem.itemGuid || ''))}`);
    banner.hidden = false;
  } else {
    banner.hidden = true;
  }

  $('btn-spawn-give').hidden = isTx;
  $('btn-spawn-give').disabled = true;
  $('btn-spawn-transform').hidden = !isTx;
  $('btn-spawn-transform').disabled = true;
  $('input-spawn-qty').value = '1';
  $('input-spawn-lvl').value = isTx ? '0' : String(clampInt(api.lastSnapshot?.level, 0, 40, 0));

  renderSpawnerCatChips();
  renderSpawnerResults();
  openSheet('sheet-spawner', { silent: Boolean(opts.silentSheet) });
}

function renderSpawnerCatChips() {
  const row = $('spawner-cat-chips');
  if (!row) return;
  clearNode(row);
  for (const tab of BAG_FILTER_TABS) {
    const chip = el('button', 'm3-chip', getLang() === 'en' ? tab.labelEn : tab.labelZh);
    chip.type = 'button';
    if (state.spawnerFilterId === tab.id) chip.classList.add('is-selected');
    chip.addEventListener('click', () => {
      state.spawnerFilterId = tab.id;
      state.spawnerPage = 1;
      renderSpawnerCatChips();
      renderSpawnerResults();
    });
    row.appendChild(chip);
  }
}

function renderSpawnerResults() {
  const box = $('spawner-results');
  if (!box) return;
  clearNode(box);
  const tokens = splitSearchTokens(state.spawnerSearch);
  const matches = api.items.filter((it) => {
    if (!matchesBagFilter(it.cat, state.spawnerFilterId)) return false;
    if (tokens.length && !matchesTokens(`${it.nameZh || ''} ${it.nameEn || ''} ${it.internalName || ''} ${it.guid || ''}`, tokens)) return false;
    return true;
  });

  if (!matches.length) {
    box.appendChild(el('p', 'empty-state', t('未找到匹配物品', 'No matching items')));
    return;
  }

  const limit = state.spawnerPage * PAGE_SIZE;
  const slice = matches.slice(0, limit);
  const frag = document.createDocumentFragment();
  for (const it of slice) {
    const guid = String(it.guid);
    const btn = el('button', 'picker-row');
    btn.type = 'button';
    if (state.spawnerSelectedGuid === guid) btn.classList.add('is-selected');
    const img = el('img', 'picker-icon');
    img.alt = '';
    img.loading = 'lazy';
    if (it.icon >= 0) setImgSrc(img, itemIconUrl(it.icon));
    const meta = el('div', 'picker-meta');
    meta.appendChild(el('span', 'picker-title', getItemLabel(it, guid)));
    meta.appendChild(el('span', 'picker-sub', `${itemCatName(it.cat)} · ${guid.slice(-8)}`));
    btn.appendChild(img);
    btn.appendChild(meta);
    btn.addEventListener('click', () => {
      state.spawnerSelectedGuid = guid;
      haptic('click');
      for (const node of box.querySelectorAll('.picker-row.is-selected')) node.classList.remove('is-selected');
      btn.classList.add('is-selected');
      $('btn-spawn-give').disabled = !api.lastSnapshot?.writeAllowed;
      $('btn-spawn-transform').disabled = !api.lastSnapshot?.writeAllowed;
      const cap = readCap(it);
      populateRaritySelect($('select-spawn-rar'), true, cap.maxRarity);
    });
    frag.appendChild(btn);
  }
  if (matches.length > limit) {
    const more = el('button', 'pager-btn', t(`加载更多 (${slice.length} / ${matches.length})`, `Load more (${slice.length} / ${matches.length})`));
    more.type = 'button';
    more.addEventListener('click', () => {
      state.spawnerPage += 1;
      renderSpawnerResults();
    });
    frag.appendChild(more);
  }
  box.appendChild(frag);
}

function openAffixPicker(target) {
  state.affixTarget = target;
  state.affixPage = 1;
  renderAffixTypeChips();
  renderAffixResults();
  openSheet('sheet-affix');
}

function renderAffixTypeChips() {
  const row = $('affix-type-chips');
  if (!row) return;
  clearNode(row);
  for (const ty of [-1, 0, 1, 2, 3, 4, 5, 6]) {
    const chip = el('button', 'm3-chip', ty === -1 ? t('全部', 'All') : affixTypeName(ty));
    chip.type = 'button';
    if (state.affixTypeFilter === ty) chip.classList.add('is-selected');
    chip.addEventListener('click', () => {
      state.affixTypeFilter = ty;
      state.affixPage = 1;
      renderAffixTypeChips();
      renderAffixResults();
    });
    row.appendChild(chip);
  }
}

function renderAffixResults() {
  const box = $('affix-results');
  if (!box) return;
  clearNode(box);
  const tokens = splitSearchTokens(state.affixSearch);
  const matches = api.affixes.filter((af) => {
    if (state.affixTypeFilter !== -1 && Number(af.enchType) !== state.affixTypeFilter) return false;
    if (tokens.length && !matchesTokens(`${af.nameZh || ''} ${af.nameEn || ''} ${af.internalName || ''} ${af.guid || ''}`, tokens)) return false;
    return true;
  });

  if (!matches.length) {
    box.appendChild(el('p', 'empty-state', t('未找到匹配词缀', 'No matching affixes')));
    return;
  }

  const limit = state.affixPage * PAGE_SIZE;
  const slice = matches.slice(0, limit);
  const frag = document.createDocumentFragment();
  for (const af of slice) {
    const guid = String(af.guid);
    const btn = el('button', 'picker-row');
    btn.type = 'button';
    const meta = el('div', 'picker-meta');
    const title = el('span', 'picker-title', getLang() === 'en' ? (af.nameEn || af.nameZh || af.internalName) : (af.nameZh || af.nameEn || af.internalName));
    if (AFFIX_TYPE_COLORS[af.enchType]) title.style.color = AFFIX_TYPE_COLORS[af.enchType];
    meta.appendChild(title);
    meta.appendChild(el('span', 'picker-sub', `${affixTypeName(af.enchType)} · ${af.internalName || guid.slice(-8)}`));
    btn.appendChild(meta);
    btn.addEventListener('click', () => {
      const tgt = state.affixTarget;
      if (tgt) {
        if (tgt.kind === 'facet') state.inspFacetDraft = { guid, level: 10, exaltStacks: 0 };
        else if (tgt.kind === 'slot' && state.inspAffixesDraft[tgt.index]) state.inspAffixesDraft[tgt.index].guid = guid;
        else if (tgt.kind === 'add' && state.inspAffixesDraft.length < MAX_AFFIXES) state.inspAffixesDraft.push({ guid, level: 10, exaltStacks: 0 });
      }
      haptic('success');
      closeSheet('sheet-affix');
      renderInspectorAffixes();
    });
    frag.appendChild(btn);
  }
  if (matches.length > limit) {
    const more = el('button', 'pager-btn', t(`加载更多 (${slice.length} / ${matches.length})`, `Load more (${slice.length} / ${matches.length})`));
    more.type = 'button';
    more.addEventListener('click', () => {
      state.affixPage += 1;
      renderAffixResults();
    });
    frag.appendChild(more);
  }
  box.appendChild(frag);
}

// ==================== TAB 4: SHORTCUTS & 2D RADAR COMPASS ====================
function shortcutKey(sc) {
  return `${sc.worldId}:${sc.instanceGuid}:${sc.entityIndex}:${sc.entityVersion}`;
}

function renderShortcutFilterChips() {
  const row = $('shortcut-filter-chips');
  if (!row) return;
  clearNode(row);
  const mkToggle = (label, active, onClick) => {
    const c = el('button', 'm3-chip', label);
    c.type = 'button';
    if (active) c.classList.add('is-selected');
    c.setAttribute('aria-pressed', active ? 'true' : 'false');
    c.addEventListener('click', () => {
      haptic('click');
      onClick();
      renderShortcutFilterChips();
      renderShortcuts(api.lastSnapshot, true);
    });
    row.appendChild(c);
  };
  mkToggle(t('仅核心', 'Core Only'), state.scCoreOnly, () => { state.scCoreOnly = !state.scCoreOnly; });
  mkToggle(t('仅未开', 'Closed Only'), state.scClosedOnly, () => { state.scClosedOnly = !state.scClosedOnly; });
  for (const [id, zh, en] of [[0, '全部类型', 'All Types'], [1, '梯/绳', 'Ladders'], [2, '吊桥', 'Bridges'], [3, '门/闸', 'Doors'], [4, '拉杆', 'Levers'], [5, '舵轮', 'Cogs']]) {
    mkToggle(t(zh, en), state.scTypeFilter === id, () => { state.scTypeFilter = id; });
  }
  for (const [r, zh, en] of [[0, '全部距离', 'Any Dist'], [20, '20m', '20m'], [50, '50m', '50m'], [100, '100m', '100m']]) {
    mkToggle(t(zh, en), state.scRadius === r, () => { state.scRadius = r; });
  }
}

function getFilteredShortcuts(snap) {
  const list = (snap && Array.isArray(snap.shortcuts)) ? snap.shortcuts : [];
  const tokens = splitSearchTokens(state.scSearch);
  return list.filter((sc) => {
    if (state.scCoreOnly && !sc.isCore) return false;
    if (state.scClosedOnly && sc.isOpen) return false;
    if (state.scTypeFilter !== 0 && !matchesShortcutType(state.scTypeFilter, sc.kind)) return false;
    if (state.scRadius > 0 && (Number(sc.distance) || 0) > state.scRadius) return false;
    if (tokens.length && !matchesTokens(`${sc.zoneZh || ''} ${sc.zoneEn || ''} ${sc.descZh || ''} ${sc.descEn || ''} ${shortcutKindLong(sc.kind)}`, tokens)) return false;
    return true;
  });
}

function drawRadarCompass() {
  const canvas = $('radar-compass-canvas');
  if (!canvas || state.activeTab !== 'shortcuts' || state.scViewMode !== 'radar') return;
  const rect = canvas.getBoundingClientRect();
  if (rect.width < 10) return;

  const dpr = Math.min(window.devicePixelRatio || 1, 2);
  const sz = Math.round(rect.width * dpr);
  if (canvas.width !== sz || canvas.height !== sz) {
    canvas.width = sz;
    canvas.height = sz;
  }

  const ctx = canvas.getContext('2d');
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  const W = rect.width;
  const R = W / 2 - 4;
  const cx = W / 2;
  const cy = W / 2;
  ctx.clearRect(0, 0, W, W);

  // Dark obsidian radar disc
  const bg = ctx.createRadialGradient(cx, cy, 4, cx, cy, R);
  bg.addColorStop(0, '#1e1b17');
  bg.addColorStop(1, '#12100e');
  ctx.fillStyle = bg;
  ctx.beginPath();
  ctx.arc(cx, cy, R, 0, Math.PI * 2);
  ctx.fill();

  // Rotating subtle brass sweep wedge
  if (!PREFERS_REDUCED_MOTION) {
    ctx.save();
    ctx.beginPath();
    ctx.moveTo(cx, cy);
    ctx.arc(cx, cy, R, state.radarSweepAngle - 0.38, state.radarSweepAngle);
    ctx.closePath();
    ctx.fillStyle = 'rgba(207, 166, 91, 0.11)';
    ctx.fill();
    ctx.restore();
  }

  // Concentric range rings & crosshairs
  ctx.strokeStyle = 'rgba(207, 166, 91, 0.18)';
  ctx.lineWidth = 1;
  for (const frac of [0.33, 0.66, 1.0]) {
    ctx.beginPath();
    ctx.arc(cx, cy, R * frac, 0, Math.PI * 2);
    ctx.stroke();
  }
  ctx.strokeStyle = 'rgba(232, 224, 210, 0.08)';
  ctx.beginPath();
  ctx.moveTo(cx - R, cy); ctx.lineTo(cx + R, cy);
  ctx.moveTo(cx, cy - R); ctx.lineTo(cx, cy + R);
  ctx.stroke();

  const snap = api.lastSnapshot || {};
  const range = Math.max(10, state.radarRange);
  const filtered = getFilteredShortcuts(snap);

  // Finley blip if in range
  const f = snap.finley || {};
  if (f.state === 2 && Number(f.distanceToHero) <= range && (f.dx || f.dz)) {
    const fx = cx + (f.dx / range) * R;
    const fy = cy - (f.dz / range) * R;
    ctx.beginPath();
    ctx.arc(fx, fy, 7, 0, Math.PI * 2);
    ctx.fillStyle = '#CFA65B';
    ctx.fill();
    ctx.strokeStyle = '#131211';
    ctx.lineWidth = 1.5;
    ctx.stroke();
  }

  // Shortcut blips
  for (const sc of filtered) {
    const dx = Number(sc.dx) || 0;
    const dz = Number(sc.dz) || 0;
    const dist = Math.hypot(dx, dz);
    const scale = dist > range ? range / dist : 1;
    const bx = cx + ((dx * scale) / range) * (R - 10);
    const by = cy - ((dz * scale) / range) * (R - 10);
    const isSel = shortcutKey(sc) === state.radarSelectedKey;
    const color = sc.isOpen ? '#63AD77' : (SHORTCUT_KIND_COLORS[sc.kind] || '#CFA65B');

    if (isSel) {
      ctx.beginPath();
      ctx.arc(bx, by, 10, 0, Math.PI * 2);
      ctx.strokeStyle = '#E8E0D2';
      ctx.lineWidth = 2;
      ctx.stroke();
    }
    ctx.beginPath();
    ctx.arc(bx, by, isSel ? 5.5 : 4.5, 0, Math.PI * 2);
    ctx.fillStyle = color;
    ctx.fill();
  }

  // Hero center chevron
  ctx.fillStyle = '#E8E0D2';
  ctx.beginPath();
  ctx.arc(cx, cy, 4.5, 0, Math.PI * 2);
  ctx.fill();
}

function renderRadarTargetCard(snap) {
  const empty = $('radar-target-empty');
  const body = $('radar-target-body');
  if (!empty || !body) return;
  const filtered = getFilteredShortcuts(snap);
  const target = filtered.find((sc) => shortcutKey(sc) === state.radarSelectedKey);
  if (!target) {
    empty.hidden = false;
    body.hidden = true;
    return;
  }
  empty.hidden = true;
  body.hidden = false;
  const desc = (getLang() === 'en' ? (target.descEn || target.descZh) : (target.descZh || target.descEn)) || shortcutKindLong(target.kind);
  const zone = getLang() === 'en' ? (target.zoneEn || target.zoneZh || '') : (target.zoneZh || target.zoneEn || '');
  $('radar-target-title').textContent = zone ? `${desc} · ${zone}` : desc;
  $('radar-target-sub').textContent = `${Number(target.distance || 0).toFixed(1)}m · ${compassDirection(target.dx, target.dz)} · ${formatHeightDelta(target.dy)}`;

  const openBtn = $('btn-radar-target-open');
  const closeBtn = $('btn-radar-target-close');
  openBtn.textContent = target.kind === 10 ? t('转动', 'Turn') : (target.isOpen && target.canOpen ? t('修复', 'Repair') : t('开启', 'Open'));
  closeBtn.textContent = target.kind === 10 ? t('复位', 'Reset') : t('关闭', 'Close');
  openBtn.disabled = !canUseShortcut(snap, target, 'open');
  closeBtn.disabled = !canUseShortcut(snap, target, 'close');
}

function startRadarLoop() {
  if (state.radarRafId) return;
  state.radarLastTs = performance.now();
  const tick = (now) => {
    if (state.activeTab !== 'shortcuts' || state.scViewMode !== 'radar' || document.visibilityState !== 'visible') {
      state.radarRafId = 0;
      return;
    }
    const dt = (now - state.radarLastTs) / 1000;
    state.radarLastTs = now;
    state.radarSweepAngle += dt * (Math.PI * 2 / 6.0);
    drawRadarCompass();
    state.radarRafId = requestAnimationFrame(tick);
  };
  if (PREFERS_REDUCED_MOTION) drawRadarCompass();
  else state.radarRafId = requestAnimationFrame(tick);
}

function stopRadarLoop() {
  if (state.radarRafId) {
    cancelAnimationFrame(state.radarRafId);
    state.radarRafId = 0;
  }
}

function setShortcutsMode(mode) {
  state.scViewMode = mode === 'radar' ? 'radar' : 'list';
  const isRadar = state.scViewMode === 'radar';
  $('btn-sc-mode-list').classList.toggle('is-active', !isRadar);
  $('btn-sc-mode-list').setAttribute('aria-selected', isRadar ? 'false' : 'true');
  $('btn-sc-mode-radar').classList.toggle('is-active', isRadar);
  $('btn-sc-mode-radar').setAttribute('aria-selected', isRadar ? 'true' : 'false');
  $('radar-compass-card').hidden = !isRadar;
  $('shortcut-list').hidden = isRadar;
  if (isRadar) {
    renderRadarTargetCard(api.lastSnapshot);
    startRadarLoop();
  } else {
    stopRadarLoop();
  }
  playSfx('tap');
  haptic('click');
}

function renderShortcuts(snap, force = false) {
  const bridge = $('badge-shortcut-bridge');
  if (snap?.inWorld && !snap.realmWriteAllowed) {
    bridge.textContent = t('只读', 'Read only');
    bridge.style.color = '';
  } else if (snap && snap.shortcutBridgeReady) {
    bridge.textContent = t('雷达就绪', 'Ready');
    bridge.style.color = '#B4E5BF';
  } else {
    bridge.textContent = t('未就绪', 'Offline');
    bridge.style.color = '';
  }

  if (snap && snap.heroPosValid && snap.heroPos) {
    const zone = getLang() === 'en' ? (snap.heroZoneEn || snap.heroZoneZh || t('未知区域', 'Unknown Zone')) : (snap.heroZoneZh || snap.heroZoneEn || t('未知区域', 'Unknown Zone'));
    $('radar-hero-zone').textContent = zone;
    $('radar-hero-coords').textContent = `X: ${Number(snap.heroPos.x || 0).toFixed(1)} · Y: ${Number(snap.heroPos.y || 0).toFixed(1)} · Z: ${Number(snap.heroPos.z || 0).toFixed(1)}`;
  } else {
    $('radar-hero-zone').textContent = t('等待角色坐标…', 'Waiting for hero pos…');
    $('radar-hero-coords').textContent = 'X: -- · Y: -- · Z: --';
  }

  renderRadarTargetCard(snap);
  if (state.activeTab === 'shortcuts' && state.scViewMode === 'radar') drawRadarCompass();

  const view = shortcutViewKey(snap);
  if (!force && view === state.lastShortcutView) return;
  state.lastShortcutView = view;

  const list = $('shortcut-list');
  const empty = $('sc-empty');
  clearNode(list);

  const filtered = getFilteredShortcuts(snap);
  $('btn-trigger-nearest').disabled = !filtered.some((sc) => !sc.isOpen && canUseShortcut(snap, sc, 'open'));
  if (!filtered.length) {
    empty.hidden = state.scViewMode === 'radar';
    return;
  }
  empty.hidden = true;

  const frag = document.createDocumentFragment();
  for (const sc of filtered) {
    const card = el('div', 'sc-card');
    if (sc.isOpen && !sc.canOpen && !sc.canClose) card.classList.add('is-open');
    const main = el('div', 'sc-main');
    const top = el('div', 'sc-top-line');
    const kBadge = el('span', 'sc-kind-badge', shortcutKindShort(sc.kind));
    kBadge.style.color = SHORTCUT_KIND_COLORS[sc.kind] || '#A99F90';
    top.appendChild(kBadge);

    const stPill = el('span', 'sc-state-pill');
    if (sc.isDisabled) { stPill.textContent = t('不可用', 'Unavailable'); stPill.classList.add('is-disabled'); }
    else if (sc.isOpen) { stPill.textContent = sc.canOpen && sc.kind !== 10 ? t('待修复', 'Repair') : t('已开启', 'Open'); stPill.classList.add('is-open'); }
    else { stPill.textContent = t('未开启', 'Closed'); stPill.classList.add('is-closed'); }
    top.appendChild(stPill);
    if (sc.requiresKey) top.appendChild(el('span', 'sc-state-pill', t('需钥匙', 'Key')));
    if (sc.isOneWay) top.appendChild(el('span', 'sc-state-pill', t('单向', '1-Way')));

    const descText = (getLang() === 'en' ? (sc.descEn || sc.descZh) : (sc.descZh || sc.descEn)) || shortcutKindLong(sc.kind);
    const zoneText = getLang() === 'en' ? (sc.zoneEn || sc.zoneZh || '') : (sc.zoneZh || sc.zoneEn || '');
    main.appendChild(top);
    main.appendChild(el('div', 'sc-desc', zoneText ? `${descText} · ${zoneText}` : descText));
    main.appendChild(el('div', 'sc-metrics', `${Number(sc.distance || 0).toFixed(1)}m · ${compassDirection(sc.dx, sc.dz)} · ${formatHeightDelta(sc.dy)}`));

    const actions = el('div', 'sc-actions');
    const openText = sc.kind === 10 ? t('转动', 'Turn') : (sc.isOpen && sc.canOpen ? t('修复', 'Repair') : t('开启', 'Open'));
    const closeText = sc.kind === 10 ? t('复位', 'Reset') : t('关闭', 'Close');
    for (const [action, text] of [['open', openText], ['close', closeText]]) {
      const button = el('button', 'sc-trigger-btn', text);
      button.type = 'button';
      button.disabled = !canUseShortcut(snap, sc, action);
      button.addEventListener('click', () => {
        if (!canUseShortcut(api.lastSnapshot, sc, action)) return;
        playSfx('primary');
        haptic('success');
        api.triggerShortcut(sc, action).catch(() => {});
      });
      actions.appendChild(button);
    }
    card.appendChild(main);
    card.appendChild(actions);
    frag.appendChild(card);
  }
  list.appendChild(frag);
}

// ==================== UPDATER & BOOTSTRAP ====================
async function refreshUpdaterStatus() {
  try {
    state.updaterStatus = await api.getUpdaterStatus();
    renderUpdaterInfo();
  } catch { /* ignore */ }
}

async function bootstrapConnection() {
  try { await api.getInfo(); } catch { /* ignore */ }
  renderConnectionInfo();
  try {
    await api.loadCatalogs();
    applyStaticSprites();
    applyTranslations();
    ensureWorldCatalogs();
  } catch (err) {
    if (err && err.authRequired) openSheet('sheet-connection');
  }
  api.connectSSE();
  syncShortcutsScanLease();
  startFinleyCountdownTicker();
  renderUpdaterInfo();
}

// ==================== EVENT WIRING ====================
function bindMapInteractions() {
  const canvas = $('world-map-canvas');
  if (!canvas) return;

  canvas.addEventListener('pointerdown', (e) => {
    canvas.setPointerCapture(e.pointerId);
    state.mapPointers.set(e.pointerId, { x: e.clientX, y: e.clientY });
    if (state.mapPointers.size === 1) {
      state.mapDragStart = { x: e.clientX, y: e.clientY, px: state.mapPanX, py: state.mapPanY };
      state.mapDragged = false;
    } else if (state.mapPointers.size === 2) {
      const pts = [...state.mapPointers.values()];
      state.mapPinchDist = Math.hypot(pts[1].x - pts[0].x, pts[1].y - pts[0].y);
      state.mapPinchZoomStart = state.mapZoom;
      state.mapDragged = true;
    }
  });

  canvas.addEventListener('pointermove', (e) => {
    if (!state.mapPointers.has(e.pointerId)) return;
    state.mapPointers.set(e.pointerId, { x: e.clientX, y: e.clientY });

    if (state.mapPointers.size === 2 && state.mapPinchDist > 10) {
      const pts = [...state.mapPointers.values()];
      const d = Math.hypot(pts[1].x - pts[0].x, pts[1].y - pts[0].y);
      state.mapZoom = clamp(state.mapPinchZoomStart * (d / state.mapPinchDist), 1.0, 3.8);
      clampMapPan();
      drawWorldMap();
    } else if (state.mapPointers.size === 1 && state.mapDragStart) {
      const dx = e.clientX - state.mapDragStart.x;
      const dy = e.clientY - state.mapDragStart.y;
      if (Math.hypot(dx, dy) > 6) state.mapDragged = true;
      if (state.mapDragged) {
        state.mapPanX = state.mapDragStart.px + dx;
        state.mapPanY = state.mapDragStart.py + dy;
        clampMapPan();
        drawWorldMap();
      }
    }
  });

  const endPtr = (e) => {
    state.mapPointers.delete(e.pointerId);
    if (state.mapPointers.size === 0 && state.mapDragStart && !state.mapDragged) {
      const rect = canvas.getBoundingClientRect();
      const tx = e.clientX - rect.left;
      const ty = e.clientY - rect.top;

      // Hit-test pins (prefer closest)
      let best = null;
      let bestD = Infinity;
      for (const hb of state.mapPinsHitbox) {
        const d = Math.hypot(tx - hb.x, ty - hb.y);
        if (d <= hb.r && d < bestD) { best = hb; bestD = d; }
      }
      if (best) {
        haptic('click');
        openMapPinSheet(best.payload);
      } else {
        // Double-tap to zoom
        const now = Date.now();
        if (now - state.mapLastTapMs < 290) {
          state.mapZoom = state.mapZoom > 1.6 ? 1.0 : 2.2;
          if (state.mapZoom === 1.0) { state.mapPanX = 0; state.mapPanY = 0; }
          drawWorldMap();
        }
        state.mapLastTapMs = now;
      }
    }
    if (state.mapPointers.size === 0) state.mapDragStart = null;
  };
  canvas.addEventListener('pointerup', endPtr);
  canvas.addEventListener('pointercancel', endPtr);

  canvas.addEventListener('wheel', (e) => {
    e.preventDefault();
    const factor = e.deltaY < 0 ? 1.18 : 0.85;
    state.mapZoom = clamp(state.mapZoom * factor, 1.0, 3.8);
    if (state.mapZoom === 1.0) { state.mapPanX = 0; state.mapPanY = 0; }
    clampMapPan();
    drawWorldMap();
  }, { passive: false });

  $('btn-map-zoom-in').addEventListener('click', () => {
    state.mapZoom = clamp(state.mapZoom * 1.35, 1.0, 3.8);
    clampMapPan();
    drawWorldMap();
  });
  $('btn-map-zoom-out').addEventListener('click', () => {
    state.mapZoom = clamp(state.mapZoom / 1.35, 1.0, 3.8);
    if (state.mapZoom === 1.0) { state.mapPanX = 0; state.mapPanY = 0; }
    clampMapPan();
    drawWorldMap();
  });
  $('btn-map-reset').addEventListener('click', () => {
    state.mapZoom = 1.0; state.mapPanX = 0; state.mapPanY = 0;
    drawWorldMap();
  });

  for (const chip of document.querySelectorAll('.map-chip')) {
    chip.addEventListener('click', () => {
      const layer = chip.dataset.layer;
      state.mapLayers[layer] = !state.mapLayers[layer];
      chip.classList.toggle('is-selected', state.mapLayers[layer]);
      haptic('click');
      drawWorldMap();
    });
  }
}

function bindEvents() {
  // Top bar
  const sfxBtn = $('btn-sfx-toggle');
  if (sfxBtn) {
    sfxBtn.addEventListener('click', () => {
      const next = window.NrfwSfx ? window.NrfwSfx.toggle() : true;
      syncSfxButton();
      haptic('toggle');
      showToast(soundToggleToast(next), 'info', { silentSfx: true });
    });
  }
  window.addEventListener('nrfw-sfx-change', syncSfxButton);

  $('btn-lang-toggle').addEventListener('click', () => {
    const next = getLang() === 'en' ? 'zh' : 'en';
    setLang(next);
    playSfx('tap');
    haptic('click');
    applyTranslations();
    api.setServerLang(next).catch(() => {});
  });

  $('btn-status-pill').addEventListener('click', () => {
    haptic('click');
    $('input-sheet-pin').value = api.getPin();
    $('input-sheet-host').value = api.apiBase;
    openSheet('sheet-connection');
  });

  // Telemetry expand toggle
  $('btn-telemetry-expand').addEventListener('click', () => {
    state.telemetryExpanded = !state.telemetryExpanded;
    $('combat-telemetry-details').hidden = !state.telemetryExpanded;
    $('btn-telemetry-expand').setAttribute('aria-expanded', state.telemetryExpanded ? 'true' : 'false');
    $('btn-telemetry-expand').textContent = state.telemetryExpanded ? t('收起 ▴', 'Less ▴') : t('详情 ▾', 'More ▾');
    haptic('click');
  });

  // Android-only controls
  if (state.android) {
    for (const node of document.querySelectorAll('.android-only')) node.hidden = false;
    $('wrap-sheet-host').hidden = true;
    const pcLink = $('btn-pc-link');
    if (pcLink) pcLink.hidden = true;

    try {
      state.keepScreenOn = localStorage.getItem(KEEP_SCREEN_KEY) === '1';
      safeAndroidBridge()?.keepScreenOn?.(state.keepScreenOn);
    } catch { /* ignore */ }
    const syncWakeUi = () => {
      $('btn-android-wake').setAttribute('aria-pressed', state.keepScreenOn ? 'true' : 'false');
      $('tgl-keep-screen').checked = state.keepScreenOn;
    };
    syncWakeUi();

    const toggleWake = () => {
      state.keepScreenOn = !state.keepScreenOn;
      try { localStorage.setItem(KEEP_SCREEN_KEY, state.keepScreenOn ? '1' : '0'); } catch { /* ignore */ }
      try { safeAndroidBridge()?.keepScreenOn?.(state.keepScreenOn); } catch { /* ignore */ }
      syncWakeUi();
      playSfx(state.keepScreenOn ? 'toggleOn' : 'toggleOff');
      haptic('toggle');
      showToast(state.keepScreenOn ? t('已开启常亮', 'Screen will stay on') : t('已关闭常亮', 'Screen timeout restored'), 'ok', { silentSfx: true });
    };
    $('btn-android-wake').addEventListener('click', toggleWake);
    $('tgl-keep-screen').addEventListener('change', toggleWake);

    const openHub = () => {
      haptic('click');
      try { safeAndroidBridge()?.openConnectionHub?.(); } catch { /* ignore */ }
    };
    $('btn-android-hub').addEventListener('click', openHub);
    $('btn-updates-open-hub').addEventListener('click', openHub);
    $('btn-sheet-open-hub').addEventListener('click', openHub);
  }

  // Bottom navigation
  for (const btn of document.querySelectorAll('.nav-dest')) {
    btn.addEventListener('click', () => setTab(btn.dataset.tab));
  }

  // Real-time F1-F7 switches
  for (const k of TOGGLE_KEYS) {
    const input = $(`tgl-${k}`);
    if (!input) continue;
    input.addEventListener('change', () => {
      if (k === 'freeUpgrades') {
        const control = api.freeUpgradesControl;
        input.checked = control.on;
        if (control.available) api.setToggles({ freeUpgrades: control.next }).catch(() => {});
        return;
      }
      const snap = api.lastSnapshot;
      input.checked = !!snap?.toggles?.[k];
      if (!snap?.writeAllowed) return;
      haptic('toggle');
      api.togglePersonal(k, snap.worldRevision).catch(() => {});
    });
  }

  // QoL switches
  for (const k of QOL_KEYS) {
    const input = $(`qol-${k}`);
    if (!input) continue;
    input.addEventListener('change', () => {
      const next = input.checked;
      if (k === 'instagib' && next) {
        showToast(t('⚠ 一击必杀已开启（请仅在离线单人模式使用）', '⚠ Instagib enabled (solo offline only)'), 'info');
      }
      const tile = input.closest('.m3-toggle-tile');
      if (tile) tile.classList.toggle('is-on', next);
      playSfx(next ? 'toggleOn' : 'toggleOff');
      haptic('toggle');
      mobilePostAction('/api/qol', { [k]: next }).catch(() => {
        input.checked = !next;
        if (tile) tile.classList.toggle('is-on', !next);
      });
    });
  }

  const spEn = $('qol-speedMultEnabled');
  const spSl = $('slider-qol-speed');
  if (spEn && spSl) {
    spEn.addEventListener('change', () => {
      mobilePostAction('/api/qol', { speedMultEnabled: spEn.checked, speedMultiplier: Number(spSl.value) || 1.0 }).catch(() => {});
    });
    spSl.addEventListener('input', () => {
      $('val-qol-speed').textContent = `${Number(spSl.value).toFixed(2)}×`;
      clearTimeout(state.speedSliderTimer);
      state.speedSliderTimer = setTimeout(() => {
        mobilePostAction('/api/qol', { speedMultiplier: Number(spSl.value) || 1.0 }).catch(() => {});
      }, 180);
    });
  }

  // Finley & World actions
  $('btn-finley-restock').addEventListener('click', () => {
    playSfx('primary');
    haptic('success');
    mobilePostAction('/api/finley/restock', {}, t('已请求一键补货', 'Restock requested')).catch(() => {});
  });
  $('btn-restock-all-vendors').addEventListener('click', () => {
    playSfx('primary');
    haptic('success');
    mobilePostAction('/api/world/restock-vendors', {}, t('已请求全部商人补货', 'Vendor restock requested')).catch(() => {});
  });
  $('btn-finley-teleport').addEventListener('click', () => {
    playSfx('primary');
    haptic('success');
    mobilePostAction('/api/finley/teleport', {}, t('正在传送至芬利…', 'Warping to Finley…')).catch(() => {});
  });
  $('btn-finley-relocate').addEventListener('click', () => {
    haptic('click');
    ensureWorldCatalogs().then(() => openFinleySpotsSheet());
  });
  $('btn-finley-offers-toggle').addEventListener('click', () => {
    state.finleyOffersExpanded = !state.finleyOffersExpanded;
    $('finley-offers-scroller').hidden = !state.finleyOffersExpanded;
    $('btn-finley-offers-toggle').setAttribute('aria-expanded', state.finleyOffersExpanded ? 'true' : 'false');
    $('btn-finley-offers-toggle').textContent = state.finleyOffersExpanded ? t('收起 ▴', 'Hide ▴') : t('展开 ▾', 'Show ▾');
  });

  // Time-of-Day & Clock Pause
  for (const btn of document.querySelectorAll('.tod-btn')) {
    btn.addEventListener('click', () => {
      playSfx('tap');
      haptic('click');
      mobilePostAction('/api/world/time', { preset: btn.dataset.tod }, t(`已切换时间：${btn.textContent}`, `Time set: ${btn.textContent}`)).catch(() => {});
    });
  }
  $('tgl-clock-pause').addEventListener('change', (e) => {
    playSfx(e.target.checked ? 'toggleOn' : 'toggleOff');
    haptic('toggle');
    mobilePostAction('/api/world/time', { paused: e.target.checked }).catch(() => {});
  });

  // Weather Presets
  for (const btn of document.querySelectorAll('.weather-btn')) {
    btn.addEventListener('click', () => {
      playSfx('tap');
      haptic('click');
      mobilePostAction('/api/world/weather', { preset: Number(btn.dataset.weather) }, t(`天气：${btn.textContent}`, `Weather: ${btn.textContent}`)).catch(() => {});
    });
  }

  // Danos & Whispers Batch
  $('btn-danos-finish').addEventListener('click', () => {
    playSfx('primary');
    haptic('success');
    mobilePostAction('/api/world/danos-finish', {}, t('已完成达诺斯建造项目', 'Finished Danos projects')).catch(() => {});
  });
  $('btn-unlock-whispers').addEventListener('click', () => {
    playSfx('primary');
    haptic('success');
    mobilePostAction('/api/whispers/unlock-all', {}, t('已请求解锁全部低语', 'Unlocking all whispers…')).catch(() => {});
  });

  bindMapInteractions();

  // Level stepper & pills
  $('btn-lvl-minus').addEventListener('click', () => {
    const v = Math.max(1, clampInt($('input-level').value, 1, 60, 1) - 1);
    $('input-level').value = String(v);
    playSfx('tap'); haptic('click'); api.setLevel(v).catch(() => {});
  });
  $('btn-lvl-plus').addEventListener('click', () => {
    const v = Math.min(60, clampInt($('input-level').value, 1, 60, 1) + 1);
    $('input-level').value = String(v);
    playSfx('tap'); haptic('click'); api.setLevel(v).catch(() => {});
  });
  $('btn-lvl-apply').addEventListener('click', () => {
    const v = clampInt($('input-level').value, 1, 60, 1);
    $('input-level').value = String(v);
    playSfx('primary'); haptic('success'); api.setLevel(v).catch(() => {});
  });
  for (const b of document.querySelectorAll('[data-lvl-set]')) {
    b.addEventListener('click', () => {
      const v = clampInt(b.dataset.lvlSet, 1, 60, 1);
      $('input-level').value = String(v);
      playSfx(b.classList.contains('pill-gold') ? 'primary' : 'tap'); haptic('click');
      api.setLevel(v).catch(() => {});
    });
  }
  for (const b of document.querySelectorAll('[data-lvl-add]')) {
    b.addEventListener('click', () => {
      playSfx('tap'); haptic('click');
      api.addLevel(clampInt(b.dataset.lvlAdd, -60, 60, 1)).catch(() => {});
    });
  }

  // Cerim Core stepper & pills
  $('btn-cerim-minus').addEventListener('click', () => {
    const v = Math.max(0, clampInt($('input-cerim').value, 0, 99999, 0) - 1);
    $('input-cerim').value = String(v);
    playSfx('tap'); haptic('click'); api.setCerimCore(v).catch(() => {});
  });
  $('btn-cerim-plus').addEventListener('click', () => {
    const v = Math.min(99999, clampInt($('input-cerim').value, 0, 99999, 0) + 1);
    $('input-cerim').value = String(v);
    playSfx('tap'); haptic('click'); api.setCerimCore(v).catch(() => {});
  });
  $('btn-cerim-apply').addEventListener('click', () => {
    const v = clampInt($('input-cerim').value, 0, 99999, 0);
    $('input-cerim').value = String(v);
    playSfx('primary'); haptic('success'); api.setCerimCore(v).catch(() => {});
  });
  for (const b of document.querySelectorAll('[data-cerim-add]')) {
    b.addEventListener('click', () => {
      playSfx('tap'); haptic('click');
      api.addCerimCore(clampInt(b.dataset.cerimAdd, -99999, 99999, 1)).catch(() => {});
    });
  }
  for (const b of document.querySelectorAll('[data-cerim-set]')) {
    b.addEventListener('click', () => {
      const v = clampInt(b.dataset.cerimSet, 0, 99999, 0);
      $('input-cerim').value = String(v);
      playSfx('primary'); haptic('success'); api.setCerimCore(v).catch(() => {});
    });
  }

  // Class batch actions
  $('btn-classes-add-all').addEventListener('click', () => { playSfx('primary'); haptic('success'); api.addAllClassesInsight(10000).catch(() => {}); });
  $('btn-classes-unlock-all').addEventListener('click', () => { playSfx('primary'); haptic('success'); api.unlockAllClasses().catch(() => {}); });

  // Currency actions
  $('btn-gold-10g').addEventListener('click', () => { playSfx('coin'); haptic('success'); api.addGoldCopper(10 * 10000).catch(() => {}); });
  $('btn-gold-100g').addEventListener('click', () => { playSfx('coin'); haptic('success'); api.addGoldCopper(100 * 10000).catch(() => {}); });
  $('btn-crucible-1k').addEventListener('click', () => {
    const cur = Number(api.lastSnapshot?.crucibleCurrency || 0);
    playSfx('coin'); haptic('success');
    api.setCrucible(Math.min(999999999, cur + 1000)).catch(() => {});
  });
  $('btn-toggle-currency-edit').addEventListener('click', () => {
    const ed = $('currency-editor');
    ed.hidden = !ed.hidden;
    if (!ed.hidden && api.lastSnapshot) {
      const { gold, silver, copper } = splitGold(api.lastSnapshot.gold || 0);
      $('input-cur-g').value = String(gold);
      $('input-cur-s').value = String(silver);
      $('input-cur-c').value = String(copper);
      $('input-cur-crucible').value = String(api.lastSnapshot.crucibleCurrency ?? 0);
    }
    playSfx('tap'); haptic('click');
  });
  $('btn-cur-gold-set').addEventListener('click', () => {
    playSfx('coin'); haptic('success');
    api.setGoldSplit(clampInt($('input-cur-g').value, 0, 99999, 0), clampInt($('input-cur-s').value, 0, 99, 0), clampInt($('input-cur-c').value, 0, 99, 0)).catch(() => {});
  });
  $('btn-cur-crucible-set').addEventListener('click', () => {
    playSfx('coin'); haptic('success');
    api.setCrucible(clampInt($('input-cur-crucible').value, 0, 999999999, 0)).catch(() => {});
  });

  // Presets & Forge
  $('btn-open-presets').addEventListener('click', () => { haptic('click'); openPresetsSheet(null); });
  $('btn-insp-open-forge').addEventListener('click', () => { if (state.inspItem) { haptic('click'); openPresetsSheet(state.inspItem); } });
  $('btn-preset-save-current').addEventListener('click', async () => {
    const name = ($('input-preset-name').value || '').trim();
    if (!name) {
      showToast(t('请输入预设名称', 'Enter a preset name'), 'error');
      return;
    }
    const bi = state.presetsTargetItem || state.inspItem;
    const payload = {
      nameZh: name,
      nameEn: name,
      itemGuid: bi ? String(bi.itemGuid || '0') : '0',
      itemLevel: bi ? clampInt(bi.level, 1, 40, 40) : 40,
      rarity: bi ? clampInt(bi.rarity, 0, 3, 2) : 2,
      potentialGemSlots: bi ? clampInt(bi.potentialGemSlots, 0, 4, 2) : 2,
      fusionLinks: bi ? clampInt(bi.fusionLinks, 0, 2, 0) : 0,
      affixes: bi && Array.isArray(bi.affixes)
        ? bi.affixes.filter((a) => a && a.guid && String(a.guid) !== '0').map((a) => ({ guid: String(a.guid), level: clampInt(a.level, 1, 10, 10), exaltStacks: clampInt(a.exaltStacks, 0, 3, 0) }))
        : [],
    };
    try {
      await mobilePostAction('/api/presets/save', payload, t('已保存预设', 'Preset saved'));
      $('input-preset-name').value = '';
      const res = await mobileFetchJson('/api/presets');
      state.presets = Array.isArray(res?.presets) ? res.presets : [];
      renderPresetsList();
    } catch { /* toast shown */ }
  });

  // Inventory search, refresh, recipes, FAB
  let bagSearchTimer = null;
  $('input-bag-search').addEventListener('input', (e) => {
    clearTimeout(bagSearchTimer);
    bagSearchTimer = setTimeout(() => { state.bagSearch = e.target.value || ''; renderBag(api.lastSnapshot, true); }, 100);
  });
  $('btn-bag-refresh').addEventListener('click', () => { playSfx('tap'); haptic('click'); api.refreshBag().catch(() => {}); });
  $('btn-unlock-recipes').addEventListener('click', () => { playSfx('primary'); haptic('success'); api.unlockAllRecipes().catch(() => {}); });
  $('btn-fab-spawn').addEventListener('click', () => { playSfx('primary'); haptic('click'); openSpawner('give', { silentSheet: true }); });

  // Shortcuts & 2D Radar Compass
  $('btn-sc-mode-list').addEventListener('click', () => setShortcutsMode('list'));
  $('btn-sc-mode-radar').addEventListener('click', () => setShortcutsMode('radar'));
  for (const pill of document.querySelectorAll('.range-pill')) {
    pill.addEventListener('click', () => {
      state.radarRange = Number(pill.dataset.radarRange) || 60;
      for (const n of document.querySelectorAll('.range-pill')) n.classList.toggle('is-selected', n === pill);
      drawRadarCompass();
    });
  }
  const radarCanvas = $('radar-compass-canvas');
  if (radarCanvas) {
    radarCanvas.addEventListener('click', (e) => {
      const rect = radarCanvas.getBoundingClientRect();
      const cx = rect.width / 2;
      const cy = rect.height / 2;
      const R = cx - 4;
      const tx = e.clientX - rect.left;
      const ty = e.clientY - rect.top;
      const snap = api.lastSnapshot || {};
      const range = Math.max(10, state.radarRange);
      let best = null;
      let bestD = 26;
      for (const sc of getFilteredShortcuts(snap)) {
        const dx = Number(sc.dx) || 0;
        const dz = Number(sc.dz) || 0;
        const dist = Math.hypot(dx, dz);
        const scale = dist > range ? range / dist : 1;
        const bx = cx + ((dx * scale) / range) * (R - 10);
        const by = cy - ((dz * scale) / range) * (R - 10);
        const d = Math.hypot(tx - bx, ty - by);
        if (d < bestD) { bestD = d; best = sc; }
      }
      if (best) {
        state.radarSelectedKey = shortcutKey(best);
        haptic('click');
        renderRadarTargetCard(snap);
        drawRadarCompass();
      }
    });
  }
  $('btn-radar-target-open').addEventListener('click', () => {
    const snap = api.lastSnapshot || {};
    const target = getFilteredShortcuts(snap).find((sc) => shortcutKey(sc) === state.radarSelectedKey);
    if (target && canUseShortcut(snap, target, 'open')) {
      playSfx('primary'); haptic('success');
      api.triggerShortcut(target, 'open').catch(() => {});
    }
  });
  $('btn-radar-target-close').addEventListener('click', () => {
    const snap = api.lastSnapshot || {};
    const target = getFilteredShortcuts(snap).find((sc) => shortcutKey(sc) === state.radarSelectedKey);
    if (target && canUseShortcut(snap, target, 'close')) {
      playSfx('primary'); haptic('success');
      api.triggerShortcut(target, 'close').catch(() => {});
    }
  });

  let scSearchTimer = null;
  $('input-sc-search').addEventListener('input', (e) => {
    clearTimeout(scSearchTimer);
    scSearchTimer = setTimeout(() => { state.scSearch = e.target.value || ''; renderShortcuts(api.lastSnapshot, true); }, 100);
  });
  $('btn-sc-refresh').addEventListener('click', () => { playSfx('tap'); haptic('click'); api.refreshShortcuts().catch(() => {}); });
  $('btn-trigger-nearest').addEventListener('click', () => {
    const candidates = getFilteredShortcuts(api.lastSnapshot).filter((sc) => !sc.isOpen && canUseShortcut(api.lastSnapshot, sc, 'open'));
    if (!candidates.length) { showToast(t('附近没有未开启的捷径', 'No closed shortcuts nearby'), 'error'); return; }
    candidates.sort((a, b) => (Number(a.distance) || 0) - (Number(b.distance) || 0));
    playSfx('primary'); haptic('success');
    api.triggerShortcut(candidates[0]).catch(() => {});
  });

  // Updates tab
  $('btn-open-conn-sheet').addEventListener('click', () => {
    haptic('click');
    $('input-sheet-pin').value = api.getPin();
    $('input-sheet-host').value = api.apiBase;
    openSheet('sheet-connection');
  });
  $('btn-check-updates').addEventListener('click', async () => {
    playSfx('primary'); haptic('click');
    try {
      await api.checkUpdates();
      showToast(t('已请求检查更新', 'Update check requested'), 'ok');
      setTimeout(refreshUpdaterStatus, 1200);
    } catch { /* toast shown */ }
  });
  $('btn-hot-reload-zh').addEventListener('click', () => { playSfx('primary'); haptic('success'); api.hotReloadZhPatch().catch(() => {}); });

  // Sheet close buttons
  $('btn-close-sheet-item').addEventListener('click', () => closeSheet('sheet-item'));
  $('btn-close-sheet-spawner').addEventListener('click', () => closeSheet('sheet-spawner'));
  $('btn-close-sheet-affix').addEventListener('click', () => closeSheet('sheet-affix'));
  $('btn-close-sheet-conn').addEventListener('click', () => closeSheet('sheet-connection'));
  $('btn-close-sheet-presets').addEventListener('click', () => closeSheet('sheet-presets'));
  $('btn-close-sheet-map-pin').addEventListener('click', () => closeSheet('sheet-map-pin'));
  $('btn-close-sheet-finley-spots').addEventListener('click', () => closeSheet('sheet-finley-spots'));

  // Item Inspector actions
  $('btn-insp-cnt-minus').addEventListener('click', () => { $('input-insp-count').value = String(Math.max(1, clampInt($('input-insp-count').value, 1, 9999, 1) - 1)); });
  $('btn-insp-cnt-plus').addEventListener('click', () => { $('input-insp-count').value = String(Math.min(9999, clampInt($('input-insp-count').value, 1, 9999, 1) + 1)); });
  $('btn-insp-save-stats').addEventListener('click', () => {
    const bi = state.inspItem;
    if (!bi) return;
    const meta = api.itemsByGuid.get(String(bi.itemGuid || '0'));
    const cap = readCap(meta);
    const req = { ...itemTarget(bi) };
    if (cap.stackable) {
      req.setCount = true;
      req.count = clampInt($('input-insp-count').value, 1, 9999, 1);
    }
    if (cap.stats) {
      req.setLevel = true;
      req.level = clampInt($('input-insp-level').value, 1, 40, 1);
    }
    if (cap.enchantable) {
      req.setRarity = true;
      req.rarity = clampInt($('select-insp-rarity').value, 0, cap.maxRarity >= 0 ? cap.maxRarity : 3, 0);
    }
    playSfx('primary');
    haptic('success');
    api.editItemStats(req).catch(() => {});
  });
  $('btn-insp-repair').addEventListener('click', () => {
    const bi = state.inspItem;
    if (!bi) return;
    playSfx('primary');
    haptic('success');
    api.editItemStats({ ...itemTarget(bi), repairDurability: true }).catch(() => {});
  });
  $('btn-insp-transform').addEventListener('click', () => { if (state.inspItem) { haptic('click'); openSpawner('transform'); } });
  $('btn-insp-save-pot').addEventListener('click', () => {
    const bi = state.inspItem;
    if (!bi) return;
    const meta = api.itemsByGuid.get(String(bi.itemGuid || '0'));
    const cap = readCap(meta);
    const req = { ...itemTarget(bi) };
    if (cap.potential) {
      req.setPotentialGemSlots = true; req.potentialGemSlots = clampInt($('input-pot-sockets').value, 0, 4, 0);
      req.setStoredPotential = true; req.storedPotential = clampInt($('input-pot-stored').value, 0, 999, 0);
      if (cap.links) { req.setFusionLinks = true; req.fusionLinks = clampInt($('input-pot-links').value, 0, 2, 0); }
    } else if (cap.sockets) {
      req.setExtraGemSlots = true; req.extraGemSlots = clampInt($('input-pot-extra').value, 0, 3, 0);
    }
    playSfx('primary'); haptic('success');
    api.editItemStats(req).catch(() => {});
  });
  $('btn-affix-max-all').addEventListener('click', () => {
    for (const s of state.inspAffixesDraft) { s.level = 10; s.exaltStacks = 3; }
    playSfx('tap'); haptic('click'); renderInspectorAffixes();
  });
  $('btn-affix-add').addEventListener('click', () => {
    if (state.inspAffixesDraft.length >= MAX_AFFIXES) { showToast(t('最多支持 6 条词缀', 'Maximum 6 affixes'), 'error'); return; }
    openAffixPicker({ kind: 'add' });
  });
  $('btn-insp-save-affixes').addEventListener('click', () => {
    if (!state.inspItem) return;
    playSfx('primary'); haptic('success');
    api.editItemAffixes({
      ...itemTarget(state.inspItem),
      autoUpgradeRarity: true,
      setFacet: true,
      facet: state.inspFacetDraft,
      affixes: state.inspAffixesDraft,
    }).catch(() => {});
  });

  // Spawner & Affix search
  let spawnerTimer = null;
  $('input-spawner-search').addEventListener('input', (e) => {
    clearTimeout(spawnerTimer);
    spawnerTimer = setTimeout(() => { state.spawnerSearch = e.target.value || ''; state.spawnerPage = 1; renderSpawnerResults(); }, 100);
  });
  $('btn-spawn-give').addEventListener('click', () => {
    const meta = api.itemsByGuid.get(state.spawnerSelectedGuid);
    if (!meta) return;
    const lvl = clampInt($('input-spawn-lvl').value, 0, 40, 0);
    const rar = clampInt($('select-spawn-rar').value, -1, 3, -1);
    playSfx('primary'); haptic('success');
    api.giveItem({
      itemGuid: String(meta.guid), category: Number(meta.cat), count: clampInt($('input-spawn-qty').value, 1, 9999, 1),
      overrideLevel: lvl > 0, level: lvl > 0 ? lvl : 1, overrideRarity: rar >= 0, rarity: rar >= 0 ? rar : 0,
    }).then(() => closeSheet('sheet-spawner')).catch(() => {});
  });
  $('btn-spawn-transform').addEventListener('click', () => {
    const bi = state.inspItem;
    const meta = api.itemsByGuid.get(state.spawnerSelectedGuid);
    if (!bi || !meta) return;
    const curMeta = api.itemsByGuid.get(String(bi.itemGuid || '0'));
    const lvl = clampInt($('input-spawn-lvl').value, 0, 40, 0);
    const rar = clampInt($('select-spawn-rar').value, -1, 3, -1);
    playSfx('primary'); haptic('success');
    api.transformItem({
      ...itemTarget(bi),
      targetGuid: String(meta.guid),
      currentCategory: curMeta ? Number(curMeta.cat) : 15,
      targetCategory: Number(meta.cat),
      level: lvl,
      rarity: rar >= 0 ? rar : 255,
      count: clampInt($('input-spawn-qty').value, 0, 9999, 0),
      resetAffixes: false,
    }).then(() => {
      closeSheet('sheet-spawner');
      closeSheet('sheet-item');
    }).catch(() => {});
  });
  let affixTimer = null;
  $('input-affix-search').addEventListener('input', (e) => {
    clearTimeout(affixTimer);
    affixTimer = setTimeout(() => { state.affixSearch = e.target.value || ''; state.affixPage = 1; renderAffixResults(); }, 100);
  });

  // Connection sheet actions
  $('btn-sheet-conn-save').addEventListener('click', async () => {
    api.setPin(($('input-sheet-pin').value || '').trim());
    if (!state.android) {
      const nextHost = ($('input-sheet-host').value || '').trim();
      if (nextHost && /^https?:\/\//i.test(nextHost)) {
        try { localStorage.setItem(HOST_STORAGE_KEY, nextHost); } catch { /* ignore */ }
        api.setApiBase(nextHost);
        initSprites(api.apiBase, api.assetBase || api.apiBase);
        applyStaticSprites();
      }
    }
    playSfx('primary'); haptic('success');
    closeSheet('sheet-connection');
    api.disconnect();
    await bootstrapConnection();
  });
  $('btn-sheet-conn-clear-pin').addEventListener('click', () => {
    api.clearPin();
    $('input-sheet-pin').value = '';
    haptic('click');
    showToast(t('已清除 PIN', 'PIN cleared'));
  });

  // API listeners
  api.on('status', () => {
    if (!api.lastSnapshot && state.lastShortcutView) renderShortcuts(null, true);
    updateStatusPill();
    renderConnectionInfo();
    renderUpgradeControl();
  });
  api.on('vitals', (snap) => {
    renderVitals(snap);
    renderFinleyWorld(snap, false);
    if (shortcutViewKey(snap) !== state.lastShortcutView) renderShortcuts(snap);
  });
  api.on('snapshot', (snap) => {
    if (snap.worldRevision !== state.worldRevision) {
      state.worldRevision = snap.worldRevision;
      $('lbl-fab-spawn').textContent = snap.writeAllowed ? t('刷装备', 'Spawn') : t('物品图鉴', 'Item catalog');
      $('btn-fab-spawn').setAttribute('aria-label', $('lbl-fab-spawn').textContent);
      state.lastBagRevRendered = -1;
      state.lastShortcutView = null;
      for (const id of ['sheet-affix', 'sheet-spawner', 'sheet-item']) closeSheet(id);
      state.selectedBagRef = state.inspItem = state.affixTarget = null;
      state.inspAffixesDraft = [];
      state.inspFacetDraft = { guid: '0', level: 1, exaltStacks: 0 };
      state.spawnerSelectedGuid = '';
      $('currency-editor').hidden = true;
      $('input-level').blur();
      $('input-cerim').blur();
      if (snap.inWorld && !snap.writeAllowed && snap.statusMessage) showToast(snap.statusMessage);
      for (const control of document.querySelectorAll([
        '[id^="btn-lvl-"]', '[data-lvl-add]', '[data-lvl-set]', '[id^="btn-cerim-"]',
        '[data-cerim-add]', '[data-cerim-set]', '#btn-classes-add-all', '#btn-classes-unlock-all',
        '#btn-gold-10g', '#btn-gold-100g', '#btn-crucible-1k', '#btn-toggle-currency-edit',
        '#btn-cur-gold-set', '#btn-cur-crucible-set', '#btn-unlock-recipes',
        '#btn-insp-save-stats', '#btn-insp-repair', '#btn-insp-transform',
        '#btn-insp-save-pot', '#btn-insp-save-affixes',
      ].join(','))) control.disabled = !snap.writeAllowed;
      $('btn-trigger-nearest').disabled = !snap.realmWriteAllowed;
    }
    renderVitals(snap);
    renderFinleyWorld(snap, true);
    renderClasses(snap);
    renderBag(snap, false);
    renderShortcuts(snap, false);
    renderCapabilitiesGrid();
    if (state.inspItem && $('sheet-item').open && Array.isArray(snap.bagItems)) {
      const updated = snap.bagItems.find(
        (b) => b.refIndex === state.inspItem.refIndex && b.refVersion === state.inspItem.refVersion
      );
      if (updated && updated.itemGuid !== state.inspItem.itemGuid) {
        for (const id of ['sheet-affix', 'sheet-spawner']) closeSheet(id);
        state.affixTarget = null;
        openItemInspector(updated);
      } else if (updated && !snap.writeAllowed && updated !== state.inspItem) openItemInspector(updated);
      else if (updated) state.inspItem = updated;
      else {
        state.inspItem = null;
        for (const id of ['sheet-affix', 'sheet-spawner', 'sheet-item']) closeSheet(id);
      }
    }
  });
  api.on('auth-required', () => {
    updateStatusPill();
    showToast(t('需要输入有效 PIN 码', 'Valid PIN required'), 'error');
    if (!$('sheet-connection').open) {
      $('input-sheet-pin').value = api.getPin();
      $('input-sheet-host').value = api.apiBase;
      openSheet('sheet-connection');
    }
  });
  api.on('toast', (ev) => {
    if (ev && ev.message) showToast(ev.message, ev.ok ? 'ok' : 'error');
  });

  document.addEventListener('visibilitychange', () => {
    syncShortcutsScanLease();
    if (document.visibilityState === 'visible') {
      if (state.activeTab === 'finley') startMapPulseLoop();
      if (state.activeTab === 'shortcuts' && state.scViewMode === 'radar') startRadarLoop();
    } else {
      stopMapPulseLoop();
      stopRadarLoop();
    }
  });
  window.addEventListener('pagehide', () => {
    api.setShortcutsViewActive(false);
    stopMapPulseLoop();
    stopRadarLoop();
  });
}

// ==================== EXPOSE ANDROID HELPER & INSETS BRIDGE ====================
function setNativeInsets(nativeHandled, top = 0, right = 0, bottom = 0, left = 0) {
  const root = document.documentElement;
  if (!root) return;
  if (nativeHandled) {
    root.classList.add('android-native-insets');
    root.style.setProperty('--native-safe-top', '0px');
    root.style.setProperty('--native-safe-right', '0px');
    root.style.setProperty('--native-safe-bottom', '0px');
    root.style.setProperty('--native-safe-bot', '0px');
    root.style.setProperty('--native-safe-left', '0px');
  } else {
    root.classList.remove('android-native-insets');
    const px = (v) => `${Math.max(0, Math.round(Number(v) || 0))}px`;
    root.style.setProperty('--native-safe-top', px(top));
    root.style.setProperty('--native-safe-right', px(right));
    root.style.setProperty('--native-safe-bottom', px(bottom));
    root.style.setProperty('--native-safe-bot', px(bottom));
    root.style.setProperty('--native-safe-left', px(left));
  }
}
window.__nrfwSetNativeInsets = setNativeInsets;

window.nrfwMobileApp = {
  setTab,
  setNativeInsets,
  openConnectionSheet: () => {
    $('input-sheet-pin').value = api.getPin();
    $('input-sheet-host').value = api.apiBase;
    openSheet('sheet-connection');
  },
  refresh: () => api.getSnapshot().catch(() => {}),
  getStatus: () => ({
    tab: state.activeTab,
    version: '0.3.9',
    connectionState: api.connectionState,
    android: state.android,
    apiBase: api.apiBase,
    nativeInsets: document.documentElement.classList.contains('android-native-insets'),
  }),
};

// Initial UI setup
$('btn-fab-spawn').hidden = true;
window.NrfwSfx?.bindAutoDelegation?.();
installDialogLightDismissFallback();
applyStaticSprites();
applyTranslations();
bindEvents();
bootstrapConnection();
