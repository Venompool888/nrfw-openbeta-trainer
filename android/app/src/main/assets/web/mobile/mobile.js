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
import { TrainerApiClient, itemTarget, canUseShortcut, shortcutViewKey } from '../shared/api.js';

// ==================== CONSTANTS & HELPERS ====================
const HOST_STORAGE_KEY = 'nrfw_host_override';
const KEEP_SCREEN_KEY = 'nrfw_keep_screen_on';
const PAGE_SIZE = 60;
const MAX_AFFIXES = 6;
const TOGGLE_KEYS = ['lockHp', 'lockStamina', 'infiniteFocus', 'invincible', 'invisible', 'infiniteDurability', 'freeUpgrades'];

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

const $ = (id) => document.getElementById(id);

function el(tag, className, text) {
  const node = document.createElement(tag);
  if (className) node.className = className;
  if (text !== undefined && text !== null) node.textContent = String(text);
  return node;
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
    // When AndroidSfx native bridge is present, NrfwSfx.play() already dispatches semantic haptics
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
  const gold = Math.floor(c / 10000);
  const silver = Math.floor((c % 10000) / 100);
  const copper = c % 100;
  return { gold, silver, copper };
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

const state = {
  activeTab: 'core',
  android: isAndroidApp(),
  keepScreenOn: false,
  lastActionSeqSeen: -1,
  worldRevision: null,
  lastBagRevRendered: -1,
  lastShortcutView: '',
  lastLangRendered: getLang(),

  // Inventory filters
  bagFilterId: 0,
  bagSearch: '',
  selectedBagRef: null, // { index, version }

  // Shortcuts filters
  scCoreOnly: false,
  scClosedOnly: false,
  scTypeFilter: 0,
  scRadius: 0, // 0=All, 20, 50, 100
  scSearch: '',

  // Item Inspector draft
  inspItem: null,
  inspAffixesDraft: [], // [{ guid, level, exaltStacks }]
  inspFacetDraft: { guid: '0', level: 1, exaltStacks: 0 },

  // Spawner sheet
  spawnerMode: 'give', // 'give' | 'transform'
  spawnerFilterId: 0,
  spawnerSearch: '',
  spawnerPage: 1,
  spawnerSelectedGuid: '',

  // Affix picker sheet
  affixTarget: null, // { kind: 'slot', index } | { kind: 'add' } | { kind: 'facet' }
  affixTypeFilter: -1, // -1=All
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

  setImgSrc($('nav-icon-core'), spriteUrl('NavTabStats'));
  setImgSrc($('nav-icon-inventory'), spriteUrl('NavTabInventory'));
  setImgSrc($('nav-icon-shortcuts'), spriteUrl('IconIchor'));
  setImgSrc($('nav-icon-updates'), spriteUrl('NavTabSettings'));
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
}

// ==================== I18N STATIC LABELS ====================
function applyTranslations() {
  const en = getLang() === 'en';
  document.documentElement.lang = en ? 'en' : 'zh-CN';
  $('btn-lang-toggle').textContent = en ? '中文' : 'EN';
  syncSfxButton();
  $('label-pc-link').textContent = 'PC';
  $('freeware-ribbon-text').textContent = t(FREEWARE_BANNER_ZH, FREEWARE_BANNER_EN);

  // Nav
  $('nav-lbl-core').textContent = t('核心', 'Core');
  $('nav-lbl-inventory').textContent = t('背包', 'Bag');
  $('nav-lbl-shortcuts').textContent = t('捷径', 'Radar');
  $('nav-lbl-updates').textContent = t('连接', 'Info');

  // Tab 1
  $('title-vitals').textContent = t('角色状态', 'Vitals');
  $('lbl-hp').textContent = t('生命 HP', 'HP');
  $('lbl-stamina').textContent = t('耐力 STAM', 'Stamina');
  $('lbl-focus').textContent = t('专注 FOCUS', 'Focus');
  $('title-toggles').textContent = t('实时开关', 'Live Toggles');
  $('lbl-tgl-hp').textContent = t('锁血', 'Lock HP');
  $('lbl-tgl-stam').textContent = t('无限耐力', 'Inf Stamina');
  $('lbl-tgl-focus').textContent = t('无限专注', 'Inf Focus');
  $('lbl-tgl-invinc').textContent = t('无敌', 'Invincible');
  $('lbl-tgl-invis').textContent = t('隐身', 'Invisible');
  $('lbl-tgl-dura').textContent = t('无限耐久', 'Inf Durability');
  $('lbl-tgl-free-upgrades').textContent = t('装备升级、附魔与达诺斯建造免费', 'Free gear upgrades, enchants & Danos projects');
  $('hint-tgl-free-upgrades').textContent = t('F7 · 免材料和金钱 · 仅限离线单人', 'F7 · No materials or coins · Offline single-player only');
  $('title-level').textContent = t('角色等级', 'Character Level');
  $('btn-lvl-apply').textContent = t('应用', 'Set');
  $('title-cerim').textContent = t('圣灵核心', 'Cerim Core');
  $('btn-cerim-apply').textContent = t('应用', 'Set');
  $('title-classes').textContent = t(`职业领悟 (${api.classes.length || 24})`, `Class Insights (${api.classes.length || 24})`);
  $('btn-classes-add-all').textContent = '+10k';
  $('btn-classes-unlock-all').textContent = t('全部解锁', 'Unlock All');
  $('lbl-active-class').textContent = t('当前职业', 'Active Class');

  // Tab 2
  $('btn-crucible-1k').textContent = t('+1k 辉种', '+1k Seed');
  $('btn-toggle-currency-edit').textContent = t('精确编辑', 'Edit');
  $('lbl-edit-g').textContent = t('金', 'Gold');
  $('lbl-edit-s').textContent = t('银', 'Silver');
  $('lbl-edit-c').textContent = t('铜', 'Copper');
  $('btn-cur-gold-set').textContent = t('设', 'Set');
  $('lbl-edit-crucible').textContent = t('幽光辉种', 'Gloamseed');
  $('btn-cur-crucible-set').textContent = t('设', 'Set');
  $('input-bag-search').placeholder = t('搜索背包物品…', 'Search bag items…');
  $('btn-unlock-recipes').textContent = t('一键全解锁', 'Unlock All');
  $('lbl-fab-spawn').textContent = api.lastSnapshot?.writeAllowed ? t('刷装备', 'Spawn') : t('物品图鉴', 'Item catalog');
  $('inv-empty').textContent = t('暂无匹配的背包物品', 'No matching bag items');

  // Tab 3
  $('title-radar').textContent = t('捷径雷达', 'Shortcuts Radar');
  $('btn-trigger-nearest').textContent = t('开启最近未开', 'Open Nearest');
  $('input-sc-search').placeholder = t('搜索区域或机关…', 'Search zone or shortcut…');
  $('sc-empty').textContent = t('附近没有符合条件的捷径', 'No matching shortcuts nearby');

  // Tab 4
  $('title-conn').textContent = t('连接设置', 'Connection');
  $('btn-open-conn-sheet').textContent = t('配置 / PIN', 'Setup / PIN');
  $('lbl-conn-api').textContent = t('API 地址', 'API Base');
  $('lbl-conn-host').textContent = t('电脑主机', 'PC Host');
  $('lbl-conn-port').textContent = t('动态端口', 'Dynamic Port');
  $('lbl-conn-mdns').textContent = t('mDNS 发现', 'mDNS Service');
  $('lbl-conn-pin').textContent = t('PIN 验证', 'PIN Auth');
  $('lbl-conn-ver').textContent = t('服务端版本', 'Server Version');
  if ($('lbl-conn-diag')) $('lbl-conn-diag').textContent = t('附加诊断', 'Attach Diagnostics');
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

  populateRaritySelect($('select-spawn-rar'), true, -1);

  // Re-render dynamic chips and active lists
  renderBagCatChips();
  renderSpawnerCatChips();
  renderAffixTypeChips();
  renderShortcutFilterChips();
  updateStatusPill();
  if (api.lastSnapshot) {
    renderVitals(api.lastSnapshot);
    renderClasses(api.lastSnapshot);
    renderBag(api.lastSnapshot, true);
    renderShortcuts(api.lastSnapshot, true);
    renderConnectionInfo();
  }
  if (state.inspItem && $('sheet-item').open) {
    renderInspectorAffixes();
  }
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
  if ([...selectEl.options].some((o) => o.value === prev)) {
    selectEl.value = prev;
  }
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
  } else if (snap && snap.connected && snap.inWorld) {
    txt.textContent = snap.coopAvailable ? t('联机 · 本人', 'Co-op · Self') + ' · P' + snap.localPlayer + ' · ' + snap.playerCount + t('人', ' active')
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
  if (detail) {
    parts.push(detail);
  } else if (label) {
    parts.push(label);
  }
  if (win32 > 0) {
    parts.push(`Win32=${win32}`);
  }
  if (!parts.length) return null;
  const isError = code === 2 || code === 3 || code === 4 || code === 5 || code === 6 || code === 7 || win32 > 0;
  return { text: parts.join(' · '), isError };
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
    } catch {
      // ignore
    }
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
        if (ep.adapterName) {
          row.appendChild(el('span', 'endpoint-adapter', String(ep.adapterName)));
        }
        frag.appendChild(row);
      }
      epList.appendChild(frag);
    }
  }
}

function renderUpdaterInfo() {
  const u = state.updaterStatus;
  if (!u) {
    $('val-upd-trainer').textContent = (api.info && api.info.version) || '--';
    $('val-upd-zh').textContent = '--';
    $('val-upd-msg').textContent = t('点击检查更新获取最新状态', 'Tap Check for update status');
    return;
  }
  const tr = u.trainer || {};
  const zh = u.zhPatch || {};

  const curT = tr.localVersion || u.trainerVersion || (api.info && api.info.version) || '--';
  const latT = tr.remoteVersion || u.latestTrainerVersion || '';
  $('val-upd-trainer').textContent = (latT && latT !== curT) ? `${curT} → ${latT}` : curT;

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
  const valid = ['core', 'inventory', 'shortcuts', 'updates'];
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

  // Toggle Extended FAB visibility only on inventory tab
  const fab = $('btn-fab-spawn');
  if (fab) fab.hidden = next !== 'inventory';

  // Sync shortcuts scan heartbeat
  syncShortcutsScanLease();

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

// ==================== TAB 1: VITALS, TOGGLES, LEVEL, CERIM, CLASSES ====================
function updateBarFill(clipId, fallbackId, val, max) {
  const cur = Math.max(0, Number(val) || 0);
  const mx = Math.max(0, Number(max) || 0);
  const ratio = mx > 0 ? Math.max(0, Math.min(1, cur / mx)) : 0;
  const pct = (ratio * 100).toFixed(2);
  const clip = $(clipId);
  if (clip) clip.style.clipPath = `inset(0 ${(100 - ratio * 100).toFixed(2)}% 0 0)`;
  const fb = $(fallbackId);
  if (fb) fb.style.width = `${pct}%`;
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

function renderVitals(snap) {
  if (!snap) return;
  updateStatusPill();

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

  updateBarFill('fill-hp-clip', 'fallback-hp', snap.hp, snap.maxHp);
  updateBarFill('fill-stam-clip', 'fallback-stam', snap.stamina, snap.maxStamina);
  updateBarFill('fill-focus-clip', 'fallback-focus', snap.focus, snap.maxFocus);

  // Sync toggles
  const tgl = snap.toggles || {};
  $('hint-toggles').textContent = snap.pendingToggleMask ? t('… 待确认，可再按取消', '… Pending. Tap to cancel.')
    : snap.coopAvailable ? t('仅本人 · 可能回滚或不同步', 'Self only · May roll back') : 'F1–F7';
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

  // Level & Cerim badges (don't overwrite focused inputs)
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

  // Active class banner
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
      if (ins && ins.discovered) {
        api.setClassInsight(cid, 60000, true).catch(() => {});
      } else {
        api.setClassInsight(cid, Math.max(ins?.currentPoints || 0, 1000), true).catch(() => {});
      }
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

// ==================== TAB 2: INVENTORY & CHIPS ====================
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

    const lbl = el('span', '', getLang() === 'en' ? tab.labelEn : tab.labelZh);
    chip.appendChild(iconWrap);
    chip.appendChild(lbl);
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
  if (snap && Number.isFinite(snap.bagRevision)) {
    state.lastBagRevRendered = snap.bagRevision;
  }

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

// ==================== ITEM INSPECTOR SHEET ====================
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
  rChip.style.borderColor = RARITY_COLORS[rarity];
  chips.appendChild(rChip);
  if (bagItem.equipped) chips.appendChild(el('span', 'insp-chip', t('已装备', 'Equipped')));
  if (bagItem.hasDurability) {
    chips.appendChild(el('span', 'insp-chip', `${bagItem.durability}/${bagItem.maxDurability}`));
  }

  // Stats section with capability guardrails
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

  // Potential & Gem Sockets section
  const showPot = cap.potential || cap.sockets;
  $('sec-insp-potential').hidden = !showPot;
  if (showPot) {
    $('wrap-pot-sockets').hidden = !cap.potential;
    $('wrap-pot-extra').hidden = cap.potential; // extraGemSlots strictly for non-Potential/Unique
    $('wrap-pot-links').hidden = !cap.links;
    $('wrap-pot-stored').hidden = !cap.potential;

    $('input-pot-sockets').value = String(clampInt(bagItem.potentialGemSlots, 0, 4, 0));
    $('input-pot-extra').value = String(clampInt(bagItem.extraGemSlots, 0, 3, 0));
    $('input-pot-links').value = String(clampInt(bagItem.fusionLinks, 0, 2, 0));
    $('input-pot-stored').value = String(clampInt(bagItem.storedPotential, 0, 999, 0));

    const potNote = $('insp-pot-note');
    if (cap.potential) {
      potNote.textContent = t(
        '潜能装备：白装1–4孔、蓝/紫装0–3孔；融合链需孔数 ≥ 链数×2',
        'Potential gear: 1–4 white / 0–3 enchanted sockets; sockets ≥ links×2'
      );
      potNote.hidden = false;
    } else {
      potNote.textContent = t(
        '独特/非潜能装备：使用额外宝石孔 (0–3)',
        'Non-potential / Unique: uses Extra Gem Slots (0–3)'
      );
      potNote.hidden = false;
    }
  }

  // Affixes & Facet section
  const showAffixes = cap.enchantable || bagItem.hasEnchantment;
  $('sec-insp-affixes').hidden = !showAffixes;
  if (showAffixes) {
    state.inspAffixesDraft = Array.isArray(bagItem.affixes)
      ? bagItem.affixes
          .filter((a) => a && a.guid && String(a.guid) !== '0')
          .map((a) => ({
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
  return getLang() === 'en'
    ? (af.nameEn || af.nameZh || af.internalName || g)
    : (af.nameZh || af.nameEn || af.internalName || g);
}

function renderInspectorAffixes() {
  $('lbl-insp-affixes').textContent = t(
    `词缀编辑 (${state.inspAffixesDraft.length}/${MAX_AFFIXES})`,
    `Affixes (${state.inspAffixesDraft.length}/${MAX_AFFIXES})`
  );

  // Facet box
  const facetBox = $('insp-facet-box');
  clearNode(facetBox);
  const fText = el('span', 'affix-slot-name', `${t('刻面', 'Facet')}: ${affixDisplayName(state.inspFacetDraft.guid)}`);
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
  facetBox.appendChild(fText);
  facetBox.appendChild(fBtns);

  // Affix slots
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
    if (afMeta && AFFIX_TYPE_COLORS[afMeta.enchType]) {
      title.style.color = AFFIX_TYPE_COLORS[afMeta.enchType];
    }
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
    const tierIn = el('input');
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
    const exaltIn = el('input');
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

// ==================== SPAWNER SHEET ====================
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
    banner.textContent = t(
      `目标槽位: ${getItemLabel(meta, String(state.inspItem.itemGuid || ''))} (将原地替换)`,
      `Replacing: ${getItemLabel(meta, String(state.inspItem.itemGuid || ''))}`
    );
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
    const selected = state.spawnerFilterId === tab.id;
    const chip = el('button', 'm3-chip', getLang() === 'en' ? tab.labelEn : tab.labelZh);
    chip.type = 'button';
    if (selected) chip.classList.add('is-selected');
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
  const matches = [];
  for (const it of api.items) {
    if (!matchesBagFilter(it.cat, state.spawnerFilterId)) continue;
    if (tokens.length) {
      const hay = `${it.nameZh || ''} ${it.nameEn || ''} ${it.internalName || ''} ${it.guid || ''}`;
      if (!matchesTokens(hay, tokens)) continue;
    }
    matches.push(it);
  }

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
      for (const node of box.querySelectorAll('.picker-row.is-selected')) {
        node.classList.remove('is-selected');
      }
      btn.classList.add('is-selected');
      $('btn-spawn-give').disabled = !api.lastSnapshot?.writeAllowed;
      $('btn-spawn-transform').disabled = !api.lastSnapshot?.writeAllowed;
      const cap = readCap(it);
      populateRaritySelect($('select-spawn-rar'), true, cap.maxRarity);
    });
    frag.appendChild(btn);
  }

  if (matches.length > limit) {
    const more = el(
      'button',
      'pager-btn',
      t(`加载更多 (${slice.length} / ${matches.length})`, `Load more (${slice.length} / ${matches.length})`)
    );
    more.type = 'button';
    more.addEventListener('click', () => {
      state.spawnerPage += 1;
      renderSpawnerResults();
    });
    frag.appendChild(more);
  }

  box.appendChild(frag);
}

// ==================== AFFIX PICKER SHEET ====================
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
  const types = [-1, 0, 1, 2, 3, 4, 5, 6];
  for (const ty of types) {
    const sel = state.affixTypeFilter === ty;
    const label = ty === -1 ? t('全部', 'All') : affixTypeName(ty);
    const chip = el('button', 'm3-chip', label);
    chip.type = 'button';
    if (sel) chip.classList.add('is-selected');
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
  const matches = [];
  for (const af of api.affixes) {
    if (state.affixTypeFilter !== -1 && Number(af.enchType) !== state.affixTypeFilter) continue;
    if (tokens.length) {
      const hay = `${af.nameZh || ''} ${af.nameEn || ''} ${af.internalName || ''} ${af.guid || ''}`;
      if (!matchesTokens(hay, tokens)) continue;
    }
    matches.push(af);
  }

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
        if (tgt.kind === 'facet') {
          state.inspFacetDraft = { guid, level: 10, exaltStacks: 0 };
        } else if (tgt.kind === 'slot' && state.inspAffixesDraft[tgt.index]) {
          state.inspAffixesDraft[tgt.index].guid = guid;
        } else if (tgt.kind === 'add' && state.inspAffixesDraft.length < MAX_AFFIXES) {
          state.inspAffixesDraft.push({ guid, level: 10, exaltStacks: 0 });
        }
      }
      haptic('success');
      closeSheet('sheet-affix');
      renderInspectorAffixes();
    });
    frag.appendChild(btn);
  }

  if (matches.length > limit) {
    const more = el(
      'button',
      'pager-btn',
      t(`加载更多 (${slice.length} / ${matches.length})`, `Load more (${slice.length} / ${matches.length})`)
    );
    more.type = 'button';
    more.addEventListener('click', () => {
      state.affixPage += 1;
      renderAffixResults();
    });
    frag.appendChild(more);
  }

  box.appendChild(frag);
}

// ==================== TAB 3: SHORTCUTS RADAR ====================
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

  const types = [
    [0, '全部类型', 'All Types'],
    [1, '梯/绳', 'Ladders'],
    [2, '吊桥', 'Bridges'],
    [3, '门/闸', 'Doors'],
    [4, '拉杆', 'Levers'],
    [5, '舵轮', 'Cogs'],
  ];
  for (const [id, zh, en] of types) {
    mkToggle(t(zh, en), state.scTypeFilter === id, () => { state.scTypeFilter = id; });
  }

  const radii = [
    [0, '全部距离', 'Any Dist'],
    [20, '20m', '20m'],
    [50, '50m', '50m'],
    [100, '100m', '100m'],
  ];
  for (const [r, zh, en] of radii) {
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
    if (tokens.length) {
      const hay = `${sc.zoneZh || ''} ${sc.zoneEn || ''} ${sc.descZh || ''} ${sc.descEn || ''} ${shortcutKindLong(sc.kind)}`;
      if (!matchesTokens(hay, tokens)) return false;
    }
    return true;
  });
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
    const zone = getLang() === 'en'
      ? (snap.heroZoneEn || snap.heroZoneZh || t('未知区域', 'Unknown Zone'))
      : (snap.heroZoneZh || snap.heroZoneEn || t('未知区域', 'Unknown Zone'));
    $('radar-hero-zone').textContent = zone;
    $('radar-hero-coords').textContent =
      `X: ${Number(snap.heroPos.x || 0).toFixed(1)} · Y: ${Number(snap.heroPos.y || 0).toFixed(1)} · Z: ${Number(snap.heroPos.z || 0).toFixed(1)}`;
  } else {
    $('radar-hero-zone').textContent = t('等待角色坐标…', 'Waiting for hero pos…');
    $('radar-hero-coords').textContent = 'X: -- · Y: -- · Z: --';
  }

  const view = shortcutViewKey(snap);
  if (!force && view === state.lastShortcutView) return;
  state.lastShortcutView = view;

  const list = $('shortcut-list');
  const empty = $('sc-empty');
  clearNode(list);

  const filtered = getFilteredShortcuts(snap);
  $('btn-trigger-nearest').disabled = !filtered.some((sc) => !sc.isOpen && canUseShortcut(snap, sc, 'open'));
  if (!filtered.length) {
    empty.hidden = false;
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
    if (sc.isDisabled) {
      stPill.textContent = t('不可用', 'Unavailable');
      stPill.classList.add('is-disabled');
    } else if (sc.isOpen) {
      stPill.textContent = sc.canOpen && sc.kind !== 10 ? t('待修复', 'Repair') : t('已开启', 'Open');
      stPill.classList.add('is-open');
    } else {
      stPill.textContent = t('未开启', 'Closed');
      stPill.classList.add('is-closed');
    }
    top.appendChild(stPill);

    if (sc.requiresKey) top.appendChild(el('span', 'sc-state-pill', t('需钥匙', 'Key')));
    if (sc.isOneWay) top.appendChild(el('span', 'sc-state-pill', t('单向', '1-Way')));

    const descText = (getLang() === 'en' ? (sc.descEn || sc.descZh) : (sc.descZh || sc.descEn))
      || shortcutKindLong(sc.kind);
    const zoneText = getLang() === 'en' ? (sc.zoneEn || sc.zoneZh || '') : (sc.zoneZh || sc.zoneEn || '');
    const desc = el('div', 'sc-desc', zoneText ? `${descText} · ${zoneText}` : descText);

    const metrics = el(
      'div',
      'sc-metrics',
      `${Number(sc.distance || 0).toFixed(1)}m · ${compassDirection(sc.dx, sc.dz)} · ${formatHeightDelta(sc.dy)}`
    );

    main.appendChild(top);
    main.appendChild(desc);
    main.appendChild(metrics);

    const actions = el('div', 'sc-actions');
    const openText = sc.kind === 10 ? t('转动', 'Turn') :
      sc.isOpen && sc.canOpen ? t('修复', 'Repair') : t('开启', 'Open');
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
  } catch {
    // ignore if offline or auth required
  }
}

async function bootstrapConnection() {
  try {
    await api.getInfo();
  } catch {
    // server may be starting or unreachable
  }
  renderConnectionInfo();

  try {
    await api.loadCatalogs();
    applyStaticSprites();
    applyTranslations();
  } catch (err) {
    if (err && err.authRequired) {
      openSheet('sheet-connection');
    }
  }

  api.connectSSE();
  syncShortcutsScanLease();
  renderUpdaterInfo();
}

// ==================== EVENT WIRING ====================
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

  // Android-only controls
  if (state.android) {
    for (const node of document.querySelectorAll('.android-only')) {
      node.hidden = false;
    }
    $('wrap-sheet-host').hidden = true;
    const pcLink = $('btn-pc-link');
    if (pcLink) pcLink.hidden = true;

    try {
      state.keepScreenOn = localStorage.getItem(KEEP_SCREEN_KEY) === '1';
      safeAndroidBridge()?.keepScreenOn?.(state.keepScreenOn);
    } catch {
      // ignore
    }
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
      showToast(
        state.keepScreenOn ? t('已开启常亮', 'Screen will stay on') : t('已关闭常亮', 'Screen timeout restored'),
        'ok',
        { silentSfx: true }
      );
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

  // Real-time switches
  for (const k of TOGGLE_KEYS) {
    const input = $(`tgl-${k}`);
    if (!input) continue;
    input.addEventListener('change', () => {
      const next = input.checked;
      if (k === 'freeUpgrades') {
        // Only a confirmed engine snapshot may change this switch.
        const control = api.freeUpgradesControl;
        input.checked = control.on;
        if (control.available) api.setToggles({ freeUpgrades: control.next }).catch(() => {});
        return;
      }
      const snap = api.lastSnapshot;
      input.checked = !!snap?.toggles?.[k];
      if (!snap?.writeAllowed) return;
      haptic('toggle');
      api.setToggles({ [k]: next, worldRevision: snap.worldRevision }).catch(() => {});
    });
  }

  // Level stepper & pills
  $('btn-lvl-minus').addEventListener('click', () => {
    const v = clampInt($('input-level').value, 1, 60, 1) - 1;
    $('input-level').value = String(Math.max(1, v));
    playSfx('tap');
    haptic('click');
    api.setLevel(Math.max(1, v)).catch(() => {});
  });
  $('btn-lvl-plus').addEventListener('click', () => {
    const v = clampInt($('input-level').value, 1, 60, 1) + 1;
    $('input-level').value = String(Math.min(60, v));
    playSfx('tap');
    haptic('click');
    api.setLevel(Math.min(60, v)).catch(() => {});
  });
  $('btn-lvl-apply').addEventListener('click', () => {
    const v = clampInt($('input-level').value, 1, 60, 1);
    $('input-level').value = String(v);
    playSfx('primary');
    haptic('success');
    api.setLevel(v).catch(() => {});
  });
  for (const b of document.querySelectorAll('[data-lvl-set]')) {
    b.addEventListener('click', () => {
      const v = clampInt(b.dataset.lvlSet, 1, 60, 1);
      $('input-level').value = String(v);
      playSfx(b.classList.contains('pill-gold') ? 'primary' : 'tap');
      haptic('click');
      api.setLevel(v).catch(() => {});
    });
  }
  for (const b of document.querySelectorAll('[data-lvl-add]')) {
    b.addEventListener('click', () => {
      playSfx('tap');
      haptic('click');
      api.addLevel(clampInt(b.dataset.lvlAdd, -60, 60, 1)).catch(() => {});
    });
  }

  // Cerim Core stepper & pills
  $('btn-cerim-minus').addEventListener('click', () => {
    const v = Math.max(0, clampInt($('input-cerim').value, 0, 99999, 0) - 1);
    $('input-cerim').value = String(v);
    playSfx('tap');
    haptic('click');
    api.setCerimCore(v).catch(() => {});
  });
  $('btn-cerim-plus').addEventListener('click', () => {
    const v = Math.min(99999, clampInt($('input-cerim').value, 0, 99999, 0) + 1);
    $('input-cerim').value = String(v);
    playSfx('tap');
    haptic('click');
    api.setCerimCore(v).catch(() => {});
  });
  $('btn-cerim-apply').addEventListener('click', () => {
    const v = clampInt($('input-cerim').value, 0, 99999, 0);
    $('input-cerim').value = String(v);
    playSfx('primary');
    haptic('success');
    api.setCerimCore(v).catch(() => {});
  });
  for (const b of document.querySelectorAll('[data-cerim-add]')) {
    b.addEventListener('click', () => {
      playSfx('tap');
      haptic('click');
      api.addCerimCore(clampInt(b.dataset.cerimAdd, -99999, 99999, 1)).catch(() => {});
    });
  }
  for (const b of document.querySelectorAll('[data-cerim-set]')) {
    b.addEventListener('click', () => {
      const v = clampInt(b.dataset.cerimSet, 0, 99999, 0);
      $('input-cerim').value = String(v);
      playSfx('primary');
      haptic('success');
      api.setCerimCore(v).catch(() => {});
    });
  }

  // Class batch actions
  $('btn-classes-add-all').addEventListener('click', () => {
    playSfx('primary');
    haptic('success');
    api.addAllClassesInsight(10000).catch(() => {});
  });
  $('btn-classes-unlock-all').addEventListener('click', () => {
    playSfx('primary');
    haptic('success');
    api.unlockAllClasses().catch(() => {});
  });

  // Currency actions
  $('btn-gold-10g').addEventListener('click', () => {
    playSfx('coin');
    haptic('success');
    api.addGoldCopper(10 * 10000).catch(() => {});
  });
  $('btn-gold-100g').addEventListener('click', () => {
    playSfx('coin');
    haptic('success');
    api.addGoldCopper(100 * 10000).catch(() => {});
  });
  $('btn-crucible-1k').addEventListener('click', () => {
    const cur = Number(api.lastSnapshot?.crucibleCurrency || 0);
    playSfx('coin');
    haptic('success');
    api.setCrucible(Math.min(999999999, cur + 1000)).catch(() => {});
  });
  $('btn-toggle-currency-edit').addEventListener('click', () => {
    const ed = $('currency-editor');
    const willShow = ed.hidden;
    ed.hidden = !willShow;
    if (willShow && api.lastSnapshot) {
      const { gold, silver, copper } = splitGold(api.lastSnapshot.gold || 0);
      $('input-cur-g').value = String(gold);
      $('input-cur-s').value = String(silver);
      $('input-cur-c').value = String(copper);
      $('input-cur-crucible').value = String(api.lastSnapshot.crucibleCurrency ?? 0);
    }
    playSfx('tap');
    haptic('click');
  });
  $('btn-cur-gold-set').addEventListener('click', () => {
    playSfx('coin');
    haptic('success');
    api.setGoldSplit(
      clampInt($('input-cur-g').value, 0, 99999, 0),
      clampInt($('input-cur-s').value, 0, 99, 0),
      clampInt($('input-cur-c').value, 0, 99, 0)
    ).catch(() => {});
  });
  $('btn-cur-crucible-set').addEventListener('click', () => {
    playSfx('coin');
    haptic('success');
    api.setCrucible(clampInt($('input-cur-crucible').value, 0, 999999999, 0)).catch(() => {});
  });

  // Inventory search, refresh, recipes, FAB
  let bagSearchTimer = null;
  $('input-bag-search').addEventListener('input', (e) => {
    clearTimeout(bagSearchTimer);
    bagSearchTimer = setTimeout(() => {
      state.bagSearch = e.target.value || '';
      renderBag(api.lastSnapshot, true);
    }, 100);
  });
  $('btn-bag-refresh').addEventListener('click', () => {
    playSfx('tap');
    haptic('click');
    api.refreshBag().catch(() => {});
  });
  $('btn-unlock-recipes').addEventListener('click', () => {
    playSfx('primary');
    haptic('success');
    api.unlockAllRecipes().catch(() => {});
  });
  $('btn-fab-spawn').addEventListener('click', () => {
    playSfx('primary');
    haptic('click');
    openSpawner('give', { silentSheet: true });
  });

  // Shortcuts toolbar
  let scSearchTimer = null;
  $('input-sc-search').addEventListener('input', (e) => {
    clearTimeout(scSearchTimer);
    scSearchTimer = setTimeout(() => {
      state.scSearch = e.target.value || '';
      renderShortcuts(api.lastSnapshot, true);
    }, 100);
  });
  $('btn-sc-refresh').addEventListener('click', () => {
    playSfx('tap');
    haptic('click');
    api.refreshShortcuts().catch(() => {});
  });
  $('btn-trigger-nearest').addEventListener('click', () => {
    const candidates = getFilteredShortcuts(api.lastSnapshot).filter((sc) => !sc.isOpen && canUseShortcut(api.lastSnapshot, sc, 'open'));
    if (!candidates.length) {
      showToast(t('附近没有未开启的捷径', 'No closed shortcuts nearby'), 'error');
      return;
    }
    candidates.sort((a, b) => (Number(a.distance) || 0) - (Number(b.distance) || 0));
    playSfx('primary');
    haptic('success');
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
    playSfx('primary');
    haptic('click');
    try {
      await api.checkUpdates();
      showToast(t('已请求检查更新', 'Update check requested'), 'ok');
      setTimeout(refreshUpdaterStatus, 1200);
    } catch {
      // toast emitted by api
    }
  });
  $('btn-hot-reload-zh').addEventListener('click', () => {
    playSfx('primary');
    haptic('success');
    api.hotReloadZhPatch().catch(() => {});
  });

  // Sheet close buttons
  $('btn-close-sheet-item').addEventListener('click', () => closeSheet('sheet-item'));
  $('btn-close-sheet-spawner').addEventListener('click', () => closeSheet('sheet-spawner'));
  $('btn-close-sheet-affix').addEventListener('click', () => closeSheet('sheet-affix'));
  $('btn-close-sheet-conn').addEventListener('click', () => closeSheet('sheet-connection'));

  // Item Inspector actions
  $('btn-insp-cnt-minus').addEventListener('click', () => {
    const v = Math.max(1, clampInt($('input-insp-count').value, 1, 9999, 1) - 1);
    $('input-insp-count').value = String(v);
  });
  $('btn-insp-cnt-plus').addEventListener('click', () => {
    const v = Math.min(9999, clampInt($('input-insp-count').value, 1, 9999, 1) + 1);
    $('input-insp-count').value = String(v);
  });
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
  $('btn-insp-transform').addEventListener('click', () => {
    if (!state.inspItem) return;
    haptic('click');
    openSpawner('transform');
  });
  $('btn-insp-save-pot').addEventListener('click', () => {
    const bi = state.inspItem;
    if (!bi) return;
    const meta = api.itemsByGuid.get(String(bi.itemGuid || '0'));
    const cap = readCap(meta);
    const req = { ...itemTarget(bi) };
    if (cap.potential) {
      req.setPotentialGemSlots = true;
      req.potentialGemSlots = clampInt($('input-pot-sockets').value, 0, 4, 0);
      req.setStoredPotential = true;
      req.storedPotential = clampInt($('input-pot-stored').value, 0, 999, 0);
      if (cap.links) {
        req.setFusionLinks = true;
        req.fusionLinks = clampInt($('input-pot-links').value, 0, 2, 0);
      }
    } else if (cap.sockets) {
      req.setExtraGemSlots = true;
      req.extraGemSlots = clampInt($('input-pot-extra').value, 0, 3, 0);
    }
    playSfx('primary');
    haptic('success');
    api.editItemStats(req).catch(() => {});
  });
  $('btn-affix-max-all').addEventListener('click', () => {
    for (const s of state.inspAffixesDraft) {
      s.level = 10;
      s.exaltStacks = 3;
    }
    playSfx('tap');
    haptic('click');
    renderInspectorAffixes();
  });
  $('btn-affix-add').addEventListener('click', () => {
    if (state.inspAffixesDraft.length >= MAX_AFFIXES) {
      showToast(t('最多支持 6 条词缀', 'Maximum 6 affixes'), 'error');
      return;
    }
    openAffixPicker({ kind: 'add' });
  });
  $('btn-insp-save-affixes').addEventListener('click', () => {
    const bi = state.inspItem;
    if (!bi) return;
    playSfx('primary');
    haptic('success');
    api.editItemAffixes({
      ...itemTarget(bi),
      autoUpgradeRarity: true,
      setFacet: true,
      facet: state.inspFacetDraft,
      affixes: state.inspAffixesDraft,
    }).catch(() => {});
  });

  // Spawner search & submit
  let spawnerTimer = null;
  $('input-spawner-search').addEventListener('input', (e) => {
    clearTimeout(spawnerTimer);
    spawnerTimer = setTimeout(() => {
      state.spawnerSearch = e.target.value || '';
      state.spawnerPage = 1;
      renderSpawnerResults();
    }, 100);
  });
  $('btn-spawn-give').addEventListener('click', () => {
    const meta = api.itemsByGuid.get(state.spawnerSelectedGuid);
    if (!meta) return;
    const lvl = clampInt($('input-spawn-lvl').value, 0, 40, 0);
    const rar = clampInt($('select-spawn-rar').value, -1, 3, -1);
    playSfx('primary');
    haptic('success');
    api.giveItem({
      itemGuid: String(meta.guid),
      category: Number(meta.cat),
      count: clampInt($('input-spawn-qty').value, 1, 9999, 1),
      overrideLevel: lvl > 0,
      level: lvl > 0 ? lvl : 1,
      overrideRarity: rar >= 0,
      rarity: rar >= 0 ? rar : 0,
    }).then(() => closeSheet('sheet-spawner')).catch(() => {});
  });
  $('btn-spawn-transform').addEventListener('click', () => {
    const bi = state.inspItem;
    const meta = api.itemsByGuid.get(state.spawnerSelectedGuid);
    if (!bi || !meta) return;
    const curMeta = api.itemsByGuid.get(String(bi.itemGuid || '0'));
    const lvl = clampInt($('input-spawn-lvl').value, 0, 40, 0);
    const rar = clampInt($('select-spawn-rar').value, -1, 3, -1);
    playSfx('primary');
    haptic('success');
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

  // Affix picker search
  let affixTimer = null;
  $('input-affix-search').addEventListener('input', (e) => {
    clearTimeout(affixTimer);
    affixTimer = setTimeout(() => {
      state.affixSearch = e.target.value || '';
      state.affixPage = 1;
      renderAffixResults();
    }, 100);
  });

  // Connection sheet actions
  $('btn-sheet-conn-save').addEventListener('click', async () => {
    const nextPin = ($('input-sheet-pin').value || '').trim();
    api.setPin(nextPin);
    if (!state.android) {
      const nextHost = ($('input-sheet-host').value || '').trim();
      if (nextHost && /^https?:\/\//i.test(nextHost)) {
        try { localStorage.setItem(HOST_STORAGE_KEY, nextHost); } catch { /* ignore */ }
        api.setApiBase(nextHost);
        initSprites(api.apiBase, api.assetBase || api.apiBase);
        applyStaticSprites();
      }
    }
    playSfx('primary');
    haptic('success');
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
    if (!api.lastSnapshot && state.lastShortcutView) {
      renderShortcuts(null, true);
    }
    updateStatusPill();
    renderConnectionInfo();
    renderUpgradeControl();
  });
  api.on('vitals', (snap) => {
    renderVitals(snap);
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
    renderClasses(snap);
    renderBag(snap, false);
    renderShortcuts(snap, false);
    // Keep open inspector in sync with fresh bag item data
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

  // Page visibility pause/resume for shortcuts lease
  document.addEventListener('visibilitychange', syncShortcutsScanLease);
  window.addEventListener('pagehide', () => api.setShortcutsViewActive(false));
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
