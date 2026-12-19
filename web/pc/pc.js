/* ============================================================================
 * Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
 * NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
 * Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
 *                    https://pan.quark.cn/s/1815c6081126
 * Free non-commercial sharing & derivative works are permitted ONLY if 100%
 * free with full MoonKnight / Venompool888 attribution preserved. Commercial
 * use, monetization, resale, paid bundling, or removing author attribution
 * (manually or via automated/AI tools) is strictly prohibited.
 * See LICENSE and NOTICE in the repository root.
 * ============================================================================ */

import { TrainerApiClient, itemTarget, canUseShortcut, shortcutViewKey } from '../shared/api.js';
import {
  BAG_FILTER_TABS,
  affixTypeName,
  compassDirection,
  formatHeightDelta,
  getLang,
  itemCatName,
  matchesBagFilter,
  rarityName,
  setLang,
  shortcutKindLong,
  shortcutKindShort,
  soundToggleLabel,
  soundToggleToast,
  t,
} from '../shared/i18n.js';
import {
  FREEWARE_BANNER_EN,
  FREEWARE_BANNER_ZH,
  FOOTER_STAMP_EN,
  FOOTER_STAMP_ZH,
  GITHUB_URL,
  QUARK_TRAINER_URL,
  QUARK_ZH_URL,
  UPDATES_COPYRIGHT_EN,
  UPDATES_COPYRIGHT_ZH,
} from '../shared/provenance.js';
import { classIconUrl, itemIconUrl, spriteUrl } from '../shared/sprites.js';

// ---- Safe DOM helpers (zero unsafe innerHTML) ----
const $ = (id) => document.getElementById(id);

function clearEl(node) {
  while (node && node.firstChild) {
    node.removeChild(node.firstChild);
  }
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
  for (const child of list) {
    if (child === undefined || child === null || child === false) continue;
    node.appendChild(typeof child === 'string' || typeof child === 'number'
      ? document.createTextNode(String(child))
      : child);
  }
  return node;
}

function clamp(val, min, max) {
  const n = Number(val);
  if (!Number.isFinite(n)) return min;
  return Math.max(min, Math.min(max, n));
}

const SVG_NS = 'http://www.w3.org/2000/svg';
function svgIcon(kind, cls = 'ui-svg') {
  const svg = document.createElementNS(SVG_NS, 'svg');
  svg.setAttribute('viewBox', '0 0 24 24');
  svg.setAttribute('class', cls);
  svg.setAttribute('aria-hidden', 'true');
  const add = (tag, attrs) => {
    const node = document.createElementNS(SVG_NS, tag);
    for (const [k, v] of Object.entries(attrs)) node.setAttribute(k, v);
    svg.appendChild(node);
  };
  if (kind === 'close') {
    add('path', { d: 'M6 6l12 12M18 6L6 18' });
  } else if (kind === 'key') {
    add('circle', { cx: '8.5', cy: '14.5', r: '4' });
    add('path', { d: 'M11.5 11.5L20 3M17 6l3 3M14.5 8.5l2 2' });
  } else if (kind === 'star') {
    add('path', { d: 'M12 3l2.7 5.5 6 .9-4.3 4.2 1 6L12 16.8 6.6 19.6l1-6L3.3 9.4l6-.9z' });
  } else if (kind === 'diamond') {
    add('path', { d: 'M12 3l7 9-7 9-7-9z' });
  }
  return svg;
}

function rarityBgSprite(rarity) {
  switch (Number(rarity)) {
    case 1: return 'SlotBgMagical';
    case 2: return 'SlotBgPlagued';
    case 3: return 'SlotBgUnique';
    default: return 'SlotBgNormal';
  }
}

// ---- Bilingual static UI dictionary ----
const I18N_DICT = {
  pinBtn: ['PIN', 'PIN'],
  mobileLink: ['手机版', 'Mobile'],
  tabCore: ['基础与职业', 'Core & Classes'],
  tabItems: ['物品栏与词条', 'Inventory & Affixes'],
  tabShortcuts: ['附近捷径', 'Shortcuts Radar'],
  tabUpdates: ['检测升级与连接', 'Updates & LAN'],
  secVitals: ['实时状态', 'Live Vitals'],
  hp: ['生命 HP', 'HP'],
  stamina: ['体力 Stamina', 'Stamina'],
  focus: ['专注 Focus', 'Focus'],
  secToggles: ['实时开关 (F1–F7)', 'Live Toggles (F1–F7)'],
  tgHp: ['实时锁血', 'Lock HP'],
  tgStamina: ['实时锁体力', 'Lock Stamina'],
  tgFocus: ['无限专注', 'Infinite Focus'],
  tgInvincible: ['无敌防死', 'Invincible'],
  tgInvisible: ['隐身模式', 'Invisibility'],
  tgDurability: ['无限耐久', 'Inf Durability'],
  tgFreeUpgrades: ['装备升级、附魔与达诺斯建造免费', 'Free gear upgrades, enchants & Danos projects'],
  tgFreeUpgradesHint: ['免材料和金钱 · 仅限离线单人', 'No materials or coins · Offline single-player only'],
  secProgression: ['角色等级与塞利姆核心', 'Level & Cerim Core'],
  lblLevel: ['等级 (1–60)', 'Level (1–60)'],
  lblCerim: ['塞利姆核心 (0–99,999)', 'Cerim Core (0–99,999)'],
  apply: ['应用', 'Apply'],
  max60: ['满级 60', 'Max 60'],
  secClasses: ['职业领悟 (24 职业)', 'Class Insight (24 Classes)'],
  allAdd10k: ['全职业 +10k', 'All +10k'],
  unlockAllClasses: ['全部解锁', 'Unlock All'],
  activeClass: ['当前职业', 'Active'],
  set: ['设置', 'Set'],
  max: ['满值', 'Max'],
  selected: ['已选', 'Selected'],
  selectActive: ['选当前', 'Select Active'],
  gloamseed: ['微光种子', 'Gloamseed'],
  unlockRecipes: ['解锁全部配方', 'Unlock All Recipes'],
  refresh: ['刷新', 'Refresh'],
  searchBag: ['搜索背包物品...', 'Search bag items...'],
  close: ['关闭', 'Close'],
  secInspector: ['物品检查器与潜能编辑', 'Item Inspector & Potential'],
  selectItemHint: ['请从左侧背包选择物品', 'Select an item from the bag'],
  itemLevel: ['等级 (1–40)', 'Level (1–40)'],
  rarity: ['稀有度', 'Rarity'],
  quantity: ['数量', 'Quantity'],
  applyStats: ['应用属性', 'Apply Stats'],
  repair: ['满耐久', 'Repair'],
  sockets: ['宝石槽位', 'Gem Sockets'],
  fusionLinks: ['融合连接', 'Fusion Links'],
  storedPot: ['存储潜能 (0–999)', 'Stored Potential'],
  applyPotential: ['应用潜能', 'Apply Potential'],
  modeSpawn: ['刷装备 / 替换物品 (2,246)', 'Spawner / Transform (2,246)'],
  modeAffix: ['词条编辑与搜索 (1,010)', 'Affix Editor (1,010)'],
  searchCatalog: ['搜索物品名 / 英文 / 子标签...', 'Search name / EN / tag...'],
  loadMore: ['加载更多', 'Load More'],
  qty: ['数量', 'Qty'],
  overrideLvl: ['指定等级', 'Override Lvl'],
  overrideRarity: ['品质', 'Rarity'],
  resetAffixes: ['替换清空词条', 'Clear affixes'],
  giveItem: ['刷入背包 (Grant)', 'Grant to Bag'],
  transformItem: ['原地替换所选物品 (Transform)', 'Transform Selected'],
  autoUpgrade: ['自动升蓝', 'Auto-upgrade'],
  maxAll: ['全满级', 'Max All'],
  clearAll: ['清空', 'Clear'],
  applyAffixes: ['应用词条', 'Apply Affixes'],
  facet: ['刻面', 'Facet'],
  clear: ['清除', 'Clear'],
  searchAffix: ['搜索词条名 / 内部名...', 'Search affix / internal...'],
  addAffix: ['添加到词条栏', 'Add Affix'],
  replaceAffix: ['替换选中槽位', 'Replace Slot'],
  setFacet: ['设为刻面', 'Set Facet'],
  secShortcuts: ['附近捷径雷达', 'Nearby Shortcuts Radar'],
  coreOnly: ['仅核心捷径', 'Core Only'],
  closedOnly: ['仅未开启', 'Closed Only'],
  searchShortcuts: ['搜索描述 / 区域 / GUID...', 'Search desc / zone / GUID...'],
  triggerSelected: ['开启选中', 'Open Selected'],
  closeSelected: ['关闭选中', 'Close Selected'],
  triggerNearest: ['开启最近未开', 'Open Nearest Closed'],
  colType: ['类型', 'Type'],
  colDesc: ['描述', 'Description'],
  colZone: ['区域', 'Zone'],
  colDist: ['距离', 'Dist'],
  colDir: ['方位', 'Dir'],
  colDy: ['高度差', 'ΔY'],
  colStatus: ['状态', 'Status'],
  colAction: ['操作', 'Action'],
  secTrainerUpdate: ['修改器版本与更新', 'Trainer Updates'],
  secZhPatch: ['nrfw_zh 汉化包状态', 'nrfw_zh Patch Status'],
  secLanInfo: ['LAN 连接与安全', 'LAN Connection & Security'],
  secCopyright: ['版权声明与原作者署名', 'Copyright & Attribution'],
  localVer: ['本地版本', 'Local Version'],
  remoteVer: ['最新版本', 'Latest Release'],
  gameDir: ['游戏目录', 'Game Directory'],
  updateState: ['状态', 'Status'],
  checkUpdates: ['立即检测更新', 'Check Updates'],
  quarkTrainer: ['夸克网盘下载', 'Quark Drive'],
  quarkZh: ['汉化夸克网盘', 'Quark (ZH Patch)'],
  hotReload: ['F9 热重载汉化', 'F9 Hot-Reload'],
  hostName: ['主机名', 'Host'],
  port: ['动态端口', 'Dynamic Port'],
  mdnsService: ['mDNS 服务', 'mDNS Service'],
  lanEndpoints: ['局域网 / VPN 地址', 'LAN / VPN Endpoints'],
  pinAuth: ['PIN 验证', 'PIN Auth'],
  attachDiag: ['进程附加诊断', 'Attach Diagnostics'],
  configPin: ['设置 / 清除 PIN', 'Set / Clear PIN'],
  reconnect: ['重新连接', 'Reconnect'],
  pinDialogTitle: ['输入访问 PIN', 'Enter Access PIN'],
  pinDialogDesc: [
    '请输入电脑端修改器显示的 4–8 位 LAN 访问 PIN（若电脑端未设置 PIN 可留空）。',
    'Enter the 4–8 char LAN PIN shown on the desktop trainer (leave empty if disabled).',
  ],
  clearPin: ['清除 PIN', 'Clear PIN'],
  cancel: ['取消', 'Cancel'],
  unlock: ['解锁连接', 'Unlock'],
};

// ---- App State ----
const api = new TrainerApiClient();

const state = {
  activeTab: 'core',
  snapshot: null,
  info: null,
  updaterStatus: null,
  selectedClassId: 1,
  bagFilterId: 0,
  bagSearch: '',
  selectedBagRef: null, // "index:version"
  editorMode: 'spawn', // 'spawn' | 'affix'
  spawnSearch: '',
  spawnCat: -1, // -1 = all
  spawnLimit: 120,
  selectedCatalogGuid: null,
  affixSearch: '',
  affixType: -1, // -1 = all
  affixLimit: 120,
  selectedCatalogAffixGuid: null,
  draftAffixes: [], // [{ guid, level, exaltStacks }]
  draftFacet: null, // { guid, level, exaltStacks } | null
  selectedDraftAffixIdx: -1,
  draftForBagRef: null,
  scCoreOnly: true,
  scClosedOnly: false,
  scType: 0,
  scRadius: 50,
  scSearch: '',
  selectedShortcutKey: null,
  lastActionSeq: 0,
  lastBagRev: -1,
  lastShortcutView: '',
  popoverRef: null,
  dirtyInputs: new Set(),
};

function playSfx(kind, opts) {
  try {
    if (typeof window !== 'undefined' && window.NrfwSfx && typeof window.NrfwSfx.play === 'function') {
      window.NrfwSfx.play(kind, opts);
    }
  } catch {
    // ignore
  }
}

function syncSfxButton() {
  const btn = $('btnSfx');
  if (!btn) return;
  const on = typeof window !== 'undefined' && window.NrfwSfx ? window.NrfwSfx.isEnabled() : true;
  const label = soundToggleLabel(on);
  btn.setAttribute('aria-pressed', on ? 'true' : 'false');
  btn.setAttribute('aria-label', label);
  btn.title = label;
}

let toastTimer = null;
function showToast(message, ok = true, opts = {}) {
  const toastEl = $('toast');
  if (!toastEl || !message) return;
  toastEl.textContent = message;
  toastEl.className = `toast ${ok ? 'toast-ok' : 'toast-err'}`;
  toastEl.hidden = false;
  if (!opts.silentSfx) {
    playSfx(ok ? 'success' : 'error', { haptic: false });
  }
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => {
    toastEl.hidden = true;
  }, 3200);
}

// ---- Sprite Hydration ----
function hydrateSprites() {
  const logo = $('logoImg');
  if (logo) logo.src = spriteUrl('LogoHorizontal');

  const divUrl = spriteUrl('DividerWicked');
  if (divUrl) {
    $('headerDivider').style.backgroundImage = `url("${divUrl}")`;
    $('footerDivider').style.backgroundImage = `url("${divUrl}")`;
  }

  for (const img of document.querySelectorAll('img[data-sprite]')) {
    const url = spriteUrl(img.dataset.sprite);
    if (url) img.src = url;
  }

  const barMap = [
    ['barHpWrap', 'BarHpBack', 'BarHpFill'],
    ['barStaminaWrap', 'BarStaminaBack', 'BarStaminaFill'],
    ['barFocusWrap', 'BarFocusBack', 'BarFocusFill'],
  ];
  for (const [wrapId, backName, fillName] of barMap) {
    const wrap = $(wrapId);
    if (!wrap) continue;
    const backEl = wrap.querySelector('.bar-back');
    const fillEl = wrap.querySelector('.bar-fill');
    const backUrl = spriteUrl(backName);
    const fillUrl = spriteUrl(fillName);
    if (backEl && backUrl) {
      backEl.style.backgroundImage = `url("${backUrl}")`;
    }
    if (fillEl && fillUrl) {
      fillEl.style.backgroundImage = `url("${fillUrl}")`;
      fillEl.style.backgroundColor = 'transparent';
    }
  }

  renderBagCategoryBar();
}

// ---- Localization ----
function applyStaticI18n() {
  const lang = getLang();
  document.documentElement.lang = lang === 'en' ? 'en' : 'zh-CN';
  document.title = t(
    '恶意不息 Open Beta 修改器 [永久免费] — MoonKnight (Venompool888)',
    'NRFW Open Beta Trainer [100% FREE] — MoonKnight (Venompool888)'
  );
  $('appTitle').textContent = t('恶意不息 Open Beta 修改器', 'NRFW Open Beta Trainer');
  const ver = state.info?.version || state.snapshot?.version || '0.3.8';
  $('appSubtitle').textContent = t(`LAN Web 控制端 · v${ver}`, `LAN Web Companion · v${ver}`);
  $('btnLang').textContent = lang === 'en' ? '中文' : 'EN';
  syncSfxButton();
  $('freewareBanner').textContent = lang === 'en' ? FREEWARE_BANNER_EN : FREEWARE_BANNER_ZH;
  $('footerStamp').textContent = lang === 'en' ? FOOTER_STAMP_EN : FOOTER_STAMP_ZH;
  $('copyrightText').textContent = lang === 'en' ? UPDATES_COPYRIGHT_EN : UPDATES_COPYRIGHT_ZH;
  $('freewareText2').textContent = lang === 'en' ? FREEWARE_BANNER_EN : FREEWARE_BANNER_ZH;

  for (const node of document.querySelectorAll('[data-i18n]')) {
    const key = node.dataset.i18n;
    const pair = I18N_DICT[key];
    if (pair) node.textContent = lang === 'en' ? pair[1] : pair[0];
  }
  for (const node of document.querySelectorAll('[data-i18n-placeholder]')) {
    const key = node.dataset.i18nPlaceholder;
    const pair = I18N_DICT[key];
    if (pair) node.placeholder = lang === 'en' ? pair[1] : pair[0];
  }

  // External attribution links
  for (const id of ['linkGithub', 'linkGithub2']) {
    const a = $(id);
    if (a) a.href = GITHUB_URL;
  }
  for (const id of ['linkQuarkTrainer', 'linkQuark2']) {
    const a = $(id);
    if (a) a.href = QUARK_TRAINER_URL;
  }
  const qzh = $('linkQuarkZh');
  if (qzh) qzh.href = QUARK_ZH_URL;

  populateSelectOptions();
  renderBagCategoryBar();
  renderAll();
}

function populateSelectOptions() {
  // Spawn category filter
  const spawnCat = $('selectSpawnCat');
  const prevSpawnCat = spawnCat.value || '-1';
  clearEl(spawnCat);
  spawnCat.appendChild(el('option', { value: '-1', textContent: t('全部分类', 'All Types') }));
  for (let c = 0; c <= 15; c++) {
    spawnCat.appendChild(el('option', { value: String(c), textContent: itemCatName(c) }));
  }
  spawnCat.value = prevSpawnCat;

  // Spawn rarity override
  const spawnRar = $('selectSpawnRarity');
  const prevSpawnRar = spawnRar.value || '0';
  clearEl(spawnRar);
  for (let r = 0; r < 4; r++) {
    spawnRar.appendChild(el('option', { value: String(r), textContent: rarityName(r) }));
  }
  spawnRar.value = prevSpawnRar;

  // Affix type filter
  const afType = $('selectAffixType');
  const prevAfType = afType.value || '-1';
  clearEl(afType);
  afType.appendChild(el('option', { value: '-1', textContent: t('全部类型', 'All Types') }));
  for (let i = 0; i <= 6; i++) {
    afType.appendChild(el('option', { value: String(i), textContent: affixTypeName(i) }));
  }
  afType.value = prevAfType;

  // Shortcut type filter
  const scType = $('selectScType');
  const prevScType = scType.value || '0';
  clearEl(scType);
  const scTypes = [
    t('全部类型', 'All Types'),
    t('梯子/绳索', 'Ladders/Ropes'),
    t('吊桥', 'Drawbridges'),
    t('捷径门/钥匙门', 'Doors/Gates'),
    t('拉杆/活板门', 'Levers/Trapdoors'),
    t('转动舵轮', 'Push-Cogs'),
  ];
  scTypes.forEach((lbl, idx) => scType.appendChild(el('option', { value: String(idx), textContent: lbl })));
  scType.value = prevScType;

  // Shortcut radius filter
  const scRad = $('selectScRadius');
  const prevScRad = scRad.value || '50';
  clearEl(scRad);
  const rads = [
    ['20', t('半径 20m', '20m Radius')],
    ['50', t('半径 50m', '50m Radius')],
    ['100', t('半径 100m', '100m Radius')],
    ['0', t('全图已加载', 'All Loaded')],
  ];
  for (const [val, lbl] of rads) {
    scRad.appendChild(el('option', { value: val, textContent: lbl }));
  }
  scRad.value = prevScRad;

  // Item inspector rarity select (rebuilt dynamically in renderInspector too)
  const itemRar = $('selectItemRarity');
  const prevItemRar = itemRar.value || '0';
  clearEl(itemRar);
  for (let r = 0; r < 4; r++) {
    itemRar.appendChild(el('option', { value: String(r), textContent: rarityName(r) }));
  }
  itemRar.value = prevItemRar;
}

// ---- Helper lookups ----
function itemDisplayName(item) {
  if (!item) return t('未知物品', 'Unknown Item');
  const zh = item.nameZh || item.nameEn || item.guid;
  const en = item.nameEn || item.nameZh || item.guid;
  return getLang() === 'en' ? en : zh;
}

function affixDisplayName(af) {
  if (!af) return t('未知词条', 'Unknown Affix');
  const zh = af.nameZh || af.nameEn || af.internalName || af.guid;
  const en = af.nameEn || af.nameZh || af.internalName || af.guid;
  return getLang() === 'en' ? en : zh;
}

function classDisplayName(cls) {
  if (!cls) return '—';
  return getLang() === 'en' ? (cls.nameEn || cls.nameZh) : (cls.nameZh || cls.nameEn);
}

function classFactionName(cls) {
  if (!cls) return '';
  return getLang() === 'en' ? (cls.factionEn || cls.factionZh) : (cls.factionZh || cls.factionEn);
}

function bagRefKey(bi) {
  return bi ? `${bi.refIndex}:${bi.refVersion}` : '';
}

function getSelectedBagItem() {
  const bag = state.snapshot?.bagItems;
  if (!Array.isArray(bag) || !state.selectedBagRef) return null;
  return bag.find((bi) => bagRefKey(bi) === state.selectedBagRef) || null;
}

function isStackableCat(cat) {
  const c = Number(cat);
  return !((c >= 0 && c <= 6) || c === 12);
}

// ---- Connection Status Pill ----
function renderConnectionPill() {
  const pill = $('connPill');
  const label = $('connLabel');
  const meta = $('connMeta');
  const s = state.snapshot;
  const cs = api.connectionState;

  pill.className = 'conn-pill';
  const tags = [];
  if (cs === 'sse') tags.push('SSE');
  else if (cs === 'polling') tags.push('Poll');

  if (cs === 'auth') {
    pill.classList.add('conn-offline');
    label.textContent = t('需要 PIN', 'PIN Required');
    meta.textContent = '';
    return;
  }

  if (cs === 'offline' || !s) {
    pill.classList.add('conn-offline');
    label.textContent = t('离线 / 未连接', 'Offline');
    meta.textContent = tags.join(' ');
    return;
  }

  if (s.connected && s.inWorld) {
    pill.classList.add(s.writeAllowed || s.coopAvailable ? 'conn-online' : 'conn-waiting');
    label.textContent = s.coopAvailable ? t('联机 · 仅本人', 'Co-op · Self') + ' P' + s.localPlayer : s.writeAllowed ? t('单人', 'Solo') : t('只读', 'Read only');
    if (!s.writeAllowed && s.statusMessage) tags.unshift(s.statusMessage);
    if (s.coopAvailable) tags.unshift(s.playerCount + t(' 人', ' active'));
    else if (s.pid) tags.unshift(`PID ${s.pid}`);
    if (s.hasVerifiedFrame && s.hasPredictedFrame) tags.push('V+P');
    else if (s.hasVerifiedFrame) tags.push('V');
    if (s.simBridgeReady) tags.push('Sim');
  } else if (s.connected) {
    pill.classList.add('conn-waiting');
    label.textContent = t('等待进入世界', 'Waiting World');
    if (s.pid) tags.unshift(`PID ${s.pid}`);
  } else {
    pill.classList.add('conn-waiting');
    label.textContent = t('等待游戏启动', 'Waiting Game');
  }
  meta.textContent = tags.join(' · ');

  const lanBadge = $('lanTransportBadge');
  if (lanBadge) {
    lanBadge.textContent = cs === 'sse' ? 'SSE Live' : cs === 'polling' ? 'Polling 1s' : cs.toUpperCase();
    lanBadge.className = `badge ${cs === 'sse' ? 'badge-green' : cs === 'polling' ? 'badge-amber' : 'badge-red'}`;
  }
}

// ---- Tab Switching ----
function switchTab(tabKey, { skipFocus, silent } = {}) {
  const changed = state.activeTab !== tabKey;
  state.activeTab = tabKey;
  const mapping = {
    core: ['tabBtnCore', 'panelCore'],
    items: ['tabBtnItems', 'panelItems'],
    shortcuts: ['tabBtnShortcuts', 'panelShortcuts'],
    updates: ['tabBtnUpdates', 'panelUpdates'],
  };
  for (const [key, [btnId, panelId]] of Object.entries(mapping)) {
    const active = key === tabKey;
    const btn = $(btnId);
    const panel = $(panelId);
    btn.setAttribute('aria-selected', active ? 'true' : 'false');
    btn.tabIndex = active ? 0 : -1;
    if (active) {
      panel.removeAttribute('hidden');
      if (!skipFocus) btn.scrollIntoView({ block: 'nearest', inline: 'nearest' });
    } else {
      panel.setAttribute('hidden', 'until-found');
    }
  }
  api.setShortcutsViewActive(tabKey === 'shortcuts');
  if (tabKey === 'updates') {
    refreshUpdaterInfo();
  }
  if (tabKey === 'shortcuts') {
    renderShortcuts();
  }
  if (!silent) {
    playSfx(changed ? 'tab' : 'tap');
  }
}

// ---- Tab 0 Rendering: Vitals, Toggles, Progression, Classes ----
function setVitalBar(clipId, textId, cur, max) {
  const c = Number(cur) || 0;
  const m = Number(max) || 0;
  const pct = m > 0 ? clamp((c / m) * 100, 0, 100) : 0;
  const clip = $(clipId);
  if (clip) {
    clip.style.clipPath = `inset(0 ${(100 - pct).toFixed(2)}% 0 0)`;
  }
  const txt = $(textId);
  if (txt) {
    txt.textContent = `${Math.round(c)} / ${Math.round(m)}`;
  }
}

function describeAttachDiagnostics(s) {
  if (!s) return null;
  const code = Number(s.attachError);
  const win32 = Number(s.lastAttachWin32Error) || 0;
  const detail = typeof s.attachDiagnosticDetail === 'string' ? s.attachDiagnosticDetail.trim() : '';
  const hasCode = Number.isFinite(code) && code > 0;
  if (!hasCode && !detail && !win32) return null;
  if (s.connected && s.inWorld && (!hasCode || code === 0)) return null;
  // Hide routine idle "ProcessNotFound" when no detail/win32 error is reported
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
  if (parts.length === 0) return null;
  const isError = code === 2 || code === 3 || code === 4 || code === 5 || code === 6 || code === 7 || win32 > 0;
  return { text: parts.join(' · '), isError };
}

function renderUpgradeControl() {
  const btn = $('btnFreeUpgrades');
  const control = api.freeUpgradesControl;
  btn.disabled = !control.available;
  btn.setAttribute('aria-pressed', String(control.on));
  const label = btn.querySelector('.hint');
  if (label.textContent !== control.hint) label.textContent = control.hint;
}

function renderVitalsAndToggles() {
  const s = state.snapshot;
  if (!s) return;

  const diagEl = $('attachDiagBanner');
  if (diagEl) {
    const diag = describeAttachDiagnostics(s);
    if (diag) {
      diagEl.textContent = diag.text;
      diagEl.className = `attach-diag-banner${diag.isError ? ' is-error' : ''}`;
      diagEl.hidden = false;
    } else {
      diagEl.hidden = true;
    }
  }

  setVitalBar('barHpClip', 'valHp', s.hp, s.maxHp);
  setVitalBar('barStaminaClip', 'valStamina', s.stamina, s.maxStamina);
  setVitalBar('barFocusClip', 'valFocus', s.focus, s.maxFocus);

  const fb = $('frameBadge');
  if (fb) {
    if (s.hasVerifiedFrame && s.hasPredictedFrame) {
      fb.textContent = 'Verified + Predicted';
      fb.className = 'badge badge-green';
    } else if (s.hasVerifiedFrame) {
      fb.textContent = 'Verified';
      fb.className = 'badge badge-amber';
    } else {
      fb.textContent = s.inWorld ? 'No Frame' : t('未入世界', 'Not In World');
      fb.className = 'badge badge-muted';
    }
  }

  const toggles = s.toggles || {};
  const hint = document.querySelector('[data-i18n="secToggles"]');
  if (hint) hint.textContent = s.pendingToggleMask ? t('… 待本机确认，可再次点击取消', '… Pending locally. Click to cancel.')
    : s.coopAvailable ? t('联机 · 仅本人，可能回滚或不同步', 'Self only · Rollback or desync possible')
    : t('实时开关 (F1–F7)', 'Live Toggles (F1–F7)');
  for (const [i, btn] of document.querySelectorAll('#togglesGrid .toggle-tile').entries()) {
    btn.disabled = !s.writeAllowed;
    const key = btn.dataset.toggle;
    if (key === 'freeUpgrades') renderUpgradeControl();
    else {
      const pending = !!(s.pendingToggleMask & (1 << i));
      const pressed = toggles[key] ? 'true' : 'false';
      if (btn.getAttribute('aria-pressed') !== pressed && !pending && s.writeAllowed)
        playSfx(toggles[key] ? 'toggleOn' : 'toggleOff');
      btn.setAttribute('aria-pressed', pressed);
      btn.setAttribute('aria-busy', String(pending));
      const chip = btn.querySelector('.toggle-hotkey');
      const hotkey = pending ? '…' : 'F' + (i + 1);
      if (chip && chip.textContent !== hotkey) chip.textContent = hotkey;
    }
  }

  // SSE can report a completed toggle on a vitals-only update.
  if (s.lastActionSeq && s.lastActionSeq !== state.lastActionSeq) {
    state.lastActionSeq = s.lastActionSeq;
    if (s.lastActionMessage) {
      $('lastActionStatus').textContent = s.lastActionMessage;
      showToast(s.lastActionMessage, s.lastActionSuccess !== false);
    }
  }

  if (!state.dirtyInputs.has('inputLevel') && Number.isFinite(s.level) && s.level > 0) {
    $('inputLevel').value = String(s.level);
  }
  if (!state.dirtyInputs.has('inputCerim') && s.hasCerimCore && Number.isFinite(s.cerimCoreCurrency)) {
    $('inputCerim').value = String(s.cerimCoreCurrency);
  }
  $('valExp').textContent = `EXP: ${s.experience ?? '0'}`;
}

function findInsight(classId) {
  const arr = state.snapshot?.classInsights;
  if (!Array.isArray(arr)) return null;
  return arr.find((e) => Number(e.classId) === Number(classId)) || null;
}

function renderClasses() {
  const s = state.snapshot;
  const activeId = Number(s?.activeClassId) || 0;
  const activeCls = api.classesById.get(activeId);
  const activeIns = findInsight(activeId);

  const activeIcon = $('activeClassIcon');
  const activeIconUrl = classIconUrl(activeId, activeCls?.icon);
  if (activeIconUrl) {
    activeIcon.src = activeIconUrl;
    activeIcon.hidden = false;
  } else {
    activeIcon.hidden = true;
  }
  $('activeClassName').textContent = activeCls
    ? `${classDisplayName(activeCls)} (${classFactionName(activeCls)})`
    : activeId === 42
      ? t('塞利姆 (42)', 'Cerim (42)')
      : `ID ${activeId}`;
  $('activeClassPts').textContent = activeIns
    ? `${activeIns.currentPoints} / ${activeIns.totalPoints}`
    : '—';

  const listEl = $('classList');
  const classes = api.classes.length > 0 ? api.classes : [];
  if (classes.length === 0) {
    clearEl(listEl);
    listEl.appendChild(el('div', { className: 'hint', textContent: t('正在加载职业列表...', 'Loading classes...') }));
    return;
  }

  // Build class rows cleanly
  const frag = document.createDocumentFragment();
  for (const cls of classes) {
    const ins = findInsight(cls.classId);
    const pts = ins ? ins.currentPoints : 0;
    const discovered = ins ? Boolean(ins.discovered) : false;
    const isSel = Number(cls.classId) === Number(state.selectedClassId);
    const isAct = Number(cls.classId) === activeId;
    const iconUrl = classIconUrl(cls.classId, cls.icon);

    const row = el('button', {
      type: 'button',
      className: 'class-row',
      role: 'option',
      'aria-selected': isSel ? 'true' : 'false',
      onclick: () => {
        state.selectedClassId = cls.classId;
        state.dirtyInputs.delete('inputClassInsight');
        $('inputClassInsight').value = String(ins ? ins.currentPoints : 0);
        renderClasses();
      },
    }, [
      iconUrl ? el('img', { className: 'class-crest-sm', src: iconUrl, alt: '', loading: 'lazy' }) : el('span', { className: 'class-crest-sm' }),
      el('div', { className: 'class-row-info' }, [
        el('span', { className: 'class-row-name' }, [
          isAct ? svgIcon('star', 'ui-svg ui-svg-sm') : null,
          isAct ? ' ' : null,
          classDisplayName(cls),
        ]),
        el('span', { className: 'class-row-sub', textContent: classFactionName(cls) }),
      ]),
      el('span', {
        className: `class-row-pts${discovered ? '' : ' undiscovered'}`,
        textContent: discovered ? String(pts) : t('未解锁', 'Locked'),
      }),
    ]);
    frag.appendChild(row);
  }
  clearEl(listEl);
  listEl.appendChild(frag);

  const selCls = api.classesById.get(Number(state.selectedClassId));
  $('selectedClassLabel').textContent = selCls
    ? `${classDisplayName(selCls)} (#${selCls.classId})`
    : `#${state.selectedClassId}`;
}

// ---- Tab 1 Rendering: Currency, Categories, Bag Grid, Inspector, Spawner, Affixes ----
function renderCurrencyAndRecipes() {
  const s = state.snapshot;
  if (!s) return;
  const totalCopper = Math.max(0, Number(s.gold) || 0);
  const g = Math.floor(totalCopper / 10000);
  const sv = Math.floor((totalCopper % 10000) / 100);
  const cp = totalCopper % 100;

  if (!state.dirtyInputs.has('currencySplit')) {
    $('inputGold').value = String(g);
    $('inputSilver').value = String(sv);
    $('inputCopper').value = String(cp);
  }
  if (!state.dirtyInputs.has('inputCrucible')) {
    $('inputCrucible').value = String(Math.max(0, Number(s.crucibleCurrency) || 0));
  }

  const learned = s.hasRecipeProgress ? Number(s.learnedRecipeCount) : '—';
  const total = Number(s.totalScribeRecipeCount) || 943;
  $('recipeProgress').textContent = `${learned} / ${total}`;
  $('btnUnlockRecipes').disabled = !s.writeAllowed || Boolean(s.unlockRecipesInFlight);
}

function renderBagCategoryBar() {
  const bar = $('bagCategoryBar');
  if (!bar) return;
  const ringUrl = spriteUrl('TabSelectionRing');
  const frag = document.createDocumentFragment();
  for (const tab of BAG_FILTER_TABS) {
    const active = tab.id === state.bagFilterId;
    const iconUrl = spriteUrl(active ? tab.spriteSelected : tab.sprite);
    const btn = el('button', {
      type: 'button',
      className: 'bag-cat-btn',
      'aria-pressed': active ? 'true' : 'false',
      onclick: () => {
        state.bagFilterId = tab.id;
        renderBagCategoryBar();
        renderBagGrid();
      },
    }, [
      el('span', { className: 'bag-cat-icon-wrap' }, [
        ringUrl ? el('img', { className: 'bag-cat-ring', src: ringUrl, alt: '', 'aria-hidden': 'true' }) : null,
        iconUrl ? el('img', { className: 'bag-cat-icon', src: iconUrl, alt: '', 'aria-hidden': 'true' }) : null,
      ]),
      el('span', { textContent: getLang() === 'en' ? tab.labelEn : tab.labelZh }),
    ]);
    frag.appendChild(btn);
  }
  clearEl(bar);
  bar.appendChild(frag);
}

function renderBagGrid() {
  const grid = $('invGrid');
  const bag = Array.isArray(state.snapshot?.bagItems) ? state.snapshot.bagItems : [];
  const q = state.bagSearch.trim().toLowerCase();

  const filtered = bag.filter((bi) => {
    const meta = api.itemsByGuid.get(String(bi.itemGuid));
    const cat = meta ? meta.cat : 15;
    if (!matchesBagFilter(cat, state.bagFilterId)) return false;
    if (q) {
      const zh = (meta?.nameZh || '').toLowerCase();
      const en = (meta?.nameEn || '').toLowerCase();
      const tag = (meta?.subTag || '').toLowerCase();
      const g = String(bi.itemGuid);
      if (!zh.includes(q) && !en.includes(q) && !tag.includes(q) && !g.includes(q)) {
        return false;
      }
    }
    return true;
  });

  $('bagCountBadge').textContent = `${filtered.length} / ${bag.length}`;

  if (filtered.length === 0) {
    clearEl(grid);
    grid.appendChild(el('div', {
      className: 'inv-empty',
      textContent: bag.length === 0
        ? t('背包为空或未进入游戏', 'Bag empty or not in world')
        : t('无匹配物品', 'No matching items'),
    }));
    return;
  }

  const selFrameUrl = spriteUrl('SlotSelectedFrame');
  const eqBadgeUrl = spriteUrl('SlotEquippedBadge');
  const exaltUrl = spriteUrl('SlotExaltedIndicator');
  const frag = document.createDocumentFragment();

  for (const bi of filtered) {
    const key = bagRefKey(bi);
    const meta = api.itemsByGuid.get(String(bi.itemGuid));
    const isSel = key === state.selectedBagRef;
    const bgUrl = spriteUrl(rarityBgSprite(bi.rarity));
    const iconUrl = meta ? itemIconUrl(meta.icon) : '';
    const hasExalt = Array.isArray(bi.affixes) && bi.affixes.some((a) => (a.exaltStacks || 0) > 0);
    const stackable = isStackableCat(meta ? meta.cat : 15);
    const name = meta ? itemDisplayName(meta) : `#${String(bi.itemGuid).slice(-6)}`;

    const slotBtn = el('button', {
      type: 'button',
      className: 'inv-slot',
      role: 'gridcell',
      title: `${name} (${rarityName(bi.rarity)}, Lv.${bi.level})`,
      'aria-selected': isSel ? 'true' : 'false',
      style: bgUrl ? { backgroundImage: `url("${bgUrl}")` } : {},
      onclick: () => {
        const wasSelected = state.selectedBagRef === key;
        state.selectedBagRef = key;
        syncDraftFromSelectedBagItem(true);
        renderBagGrid();
        renderInspector();
        renderActiveAffixes();
        if (wasSelected && stackable) {
          openQtyPopover(bi, meta);
        } else {
          closeQtyPopover();
        }
      },
      ondblclick: () => {
        if (stackable) openQtyPopover(bi, meta);
      },
    }, [
      iconUrl
        ? el('img', { className: 'inv-slot-icon', src: iconUrl, alt: name, loading: 'lazy' })
        : el('span', { className: 'inv-slot-fallback', textContent: name }),
      bi.equipped && eqBadgeUrl
        ? el('img', { className: 'inv-slot-eq-badge', src: eqBadgeUrl, alt: t('已装备', 'Equipped') })
        : null,
      hasExalt && exaltUrl
        ? el('img', { className: 'inv-slot-exalt', src: exaltUrl, alt: '' })
        : null,
      !stackable && bi.level
        ? el('span', { className: 'inv-slot-lvl', textContent: `L${bi.level}` })
        : null,
      (stackable || bi.count > 1)
        ? el('span', { className: 'inv-slot-count', textContent: String(bi.count || 1) })
        : null,
      selFrameUrl
        ? el('img', { className: 'inv-slot-sel-frame', src: selFrameUrl, alt: '', 'aria-hidden': 'true' })
        : null,
    ]);
    frag.appendChild(slotBtn);
  }
  clearEl(grid);
  grid.appendChild(frag);
}

function openQtyPopover(bi, meta) {
  if (!state.snapshot?.writeAllowed) return;
  const wasHidden = $('qtyPopover').hidden;
  state.popoverRef = itemTarget(bi);
  $('qtyPopoverTitle').textContent = meta ? itemDisplayName(meta) : t('修改数量', 'Edit Quantity');
  $('qtyPopoverInput').value = String(bi.count || 1);
  $('qtyPopover').hidden = false;
  if (wasHidden) playSfx('sheetOpen', { haptic: false });
  $('qtyPopoverInput').focus();
  $('qtyPopoverInput').select();
}

function closeQtyPopover() {
  const wasOpen = !$('qtyPopover').hidden;
  state.popoverRef = null;
  $('qtyPopover').hidden = true;
  if (wasOpen) playSfx('sheetClose', { haptic: false });
}

function syncDraftFromSelectedBagItem(force = false) {
  const bi = getSelectedBagItem();
  if (!bi) {
    closeQtyPopover();
    state.draftForBagRef = state.draftFacet = null;
    state.draftAffixes = [];
    return;
  }
  const key = bagRefKey(bi) + ':' + bi.itemGuid;
  if (state.draftForBagRef !== key) closeQtyPopover();
  if (!force && state.draftForBagRef === key) return;
  state.draftForBagRef = key;

  state.draftAffixes = Array.isArray(bi.affixes)
    ? bi.affixes
        .filter((a) => a && a.guid && String(a.guid) !== '0')
        .map((a) => ({
          guid: String(a.guid),
          level: clamp(a.level || 1, 1, 10),
          exaltStacks: clamp(a.exaltStacks || 0, 0, 3),
        }))
    : [];
  state.draftFacet =
    bi.facet && bi.facet.guid && String(bi.facet.guid) !== '0'
      ? {
          guid: String(bi.facet.guid),
          level: clamp(bi.facet.level || 1, 1, 10),
          exaltStacks: clamp(bi.facet.exaltStacks || 0, 0, 3),
        }
      : null;
  state.selectedDraftAffixIdx = state.draftAffixes.length > 0 ? 0 : -1;

  $('inputItemLevel').value = String(clamp(bi.level || 1, 1, 40));
  $('inputItemCount').value = String(clamp(bi.count || 1, 1, 9999));
  $('inputStoredPot').value = String(clamp(bi.storedPotential || 0, 0, 999));
  $('selectFusionLinks').value = String(clamp(bi.fusionLinks || 0, 0, 2));
}

function renderInspector() {
  const bi = getSelectedBagItem();
  const slotBox = $('inspectorSlot');
  const iconEl = $('inspectorIcon');
  const nameEl = $('inspectorName');
  const rarBadge = $('inspectorRarityBadge');
  const subEl = $('inspectorSub');
  const metaEl = $('inspectorMeta');
  const capNoteEl = $('inspectorCapNote');

  const lvlIn = $('inputItemLevel');
  const rarSel = $('selectItemRarity');
  const cntIn = $('inputItemCount');
  const btnStats = $('btnItemStatsApply');
  const btnRepair = $('btnItemRepair');
  const sockSel = $('selectPotSockets');
  const lblSock = $('lblSockets');
  const linkSel = $('selectFusionLinks');
  const potIn = $('inputStoredPot');
  const btnPot = $('btnPotentialApply');

  if (!bi) {
    slotBox.style.backgroundImage = '';
    iconEl.hidden = true;
    nameEl.textContent = t('请从左侧背包选择物品', 'Select an item from the bag');
    rarBadge.textContent = '—';
    rarBadge.className = 'badge badge-muted';
    subEl.textContent = '—';
    metaEl.textContent = '—';
    capNoteEl.textContent = '';
    lvlIn.disabled = rarSel.disabled = cntIn.disabled = true;
    btnStats.disabled = btnRepair.disabled = true;
    sockSel.disabled = linkSel.disabled = potIn.disabled = btnPot.disabled = true;
    return;
  }

  const meta = api.itemsByGuid.get(String(bi.itemGuid));
  const cap = meta?.cap || {
    potential: false,
    links: false,
    sockets: false,
    maxRarity: -1,
  };
  const stackable = isStackableCat(meta ? meta.cat : 15);
  const bgUrl = spriteUrl(rarityBgSprite(bi.rarity));
  slotBox.style.backgroundImage = bgUrl ? `url("${bgUrl}")` : '';
  const iconUrl = meta ? itemIconUrl(meta.icon) : '';
  if (iconUrl) {
    iconEl.src = iconUrl;
    iconEl.hidden = false;
  } else {
    iconEl.hidden = true;
  }

  nameEl.textContent = meta ? itemDisplayName(meta) : String(bi.itemGuid);
  rarBadge.textContent = rarityName(bi.rarity);
  rarBadge.className = `badge rarity-${clamp(bi.rarity, 0, 3)}`;
  metaEl.textContent = `ref ${bi.refIndex}:${bi.refVersion}`;

  const parts = [];
  if (meta) parts.push(itemCatName(meta.cat));
  if (bi.equipped) parts.push(t('已装备', 'Equipped'));
  if (bi.hasDurability) parts.push(`${t('耐久', 'Dur')} ${bi.durability}/${bi.maxDurability}`);
  subEl.textContent = parts.join(' · ') || '—';

  // Rebuild rarity options respecting cap.maxRarity
  const maxRar = cap.maxRarity !== undefined && cap.maxRarity >= 0 ? Number(cap.maxRarity) : 3;
  clearEl(rarSel);
  for (let r = 0; r <= Math.min(3, maxRar); r++) {
    rarSel.appendChild(el('option', { value: String(r), textContent: rarityName(r) }));
  }
  rarSel.value = String(Math.min(Number(bi.rarity) || 0, maxRar));

  lvlIn.disabled = stackable;
  rarSel.disabled = stackable || maxRar <= 0;
  cntIn.disabled = !stackable;
  btnStats.disabled = !state.snapshot?.writeAllowed;
  btnRepair.disabled = !state.snapshot?.writeAllowed || !bi.hasDurability;

  // Potential & Socket capability guardrails
  const notes = [];
  clearEl(sockSel);
  if (!cap.sockets) {
    lblSock.textContent = t('宝石槽位 (不可用)', 'Sockets (N/A)');
    sockSel.appendChild(el('option', { value: '0', textContent: '—' }));
    sockSel.disabled = true;
    notes.push(t('此物品不支持宝石槽位', 'Sockets unavailable'));
  } else if (cap.potential) {
    const isWhite = Number(bi.rarity) === 0;
    const minS = isWhite ? 1 : 0;
    const maxS = isWhite ? 4 : 3;
    lblSock.textContent = t(`潜能槽位 (${minS}–${maxS})`, `Potential Slots (${minS}–${maxS})`);
    for (let s = minS; s <= maxS; s++) {
      sockSel.appendChild(el('option', { value: String(s), textContent: String(s) }));
    }
    sockSel.value = String(clamp(bi.potentialGemSlots ?? minS, minS, maxS));
    sockSel.disabled = false;
  } else {
    lblSock.textContent = t('额外槽位 (0–3)', 'Extra Slots (0–3)');
    for (let s = 0; s <= 3; s++) {
      sockSel.appendChild(el('option', { value: String(s), textContent: String(s) }));
    }
    sockSel.value = String(clamp(bi.extraGemSlots ?? 0, 0, 3));
    sockSel.disabled = false;
    notes.push(t('非潜能/独特装备：使用额外槽位', 'Non-potential/Unique: extra gem slots'));
  }

  const canLinks = Boolean(cap.potential && cap.links && Number(bi.rarity) === 0);
  linkSel.disabled = !canLinks;
  potIn.disabled = !cap.potential;
  btnPot.disabled = !state.snapshot?.writeAllowed || (!cap.sockets && !cap.potential);

  if (cap.potential && !cap.links) {
    notes.push(t('副手/特殊部位不支持融合连接', 'Fusion links unavailable for offhand'));
  } else if (cap.potential && cap.links && Number(bi.rarity) !== 0) {
    notes.push(t('仅白色装备可设融合连接', 'Fusion links: White gear only'));
  }
  if (cap.maxRarity >= 0 && cap.maxRarity < 3) {
    notes.push(t(`最高安全品质：${rarityName(cap.maxRarity)}`, `Max safe rarity: ${rarityName(cap.maxRarity)}`));
  }
  capNoteEl.textContent = notes.join(' · ');
}

function renderSpawnCatalog() {
  const listEl = $('spawnList');
  const q = state.spawnSearch.trim().toLowerCase();
  const catFilter = state.spawnCat;

  const filtered = api.items.filter((it) => {
    if (catFilter >= 0 && Number(it.cat) !== catFilter) return false;
    if (q) {
      const zh = (it.nameZh || '').toLowerCase();
      const en = (it.nameEn || '').toLowerCase();
      const tag = (it.subTag || '').toLowerCase();
      if (!zh.includes(q) && !en.includes(q) && !tag.includes(q) && !String(it.guid).includes(q)) {
        return false;
      }
    }
    return true;
  });

  const shown = filtered.slice(0, state.spawnLimit);
  $('spawnCountHint').textContent = t(
    `显示 ${shown.length} / ${filtered.length} 件`,
    `Showing ${shown.length} / ${filtered.length}`
  );
  const moreBtn = $('btnSpawnMore');
  moreBtn.hidden = shown.length >= filtered.length;

  const frag = document.createDocumentFragment();
  for (const it of shown) {
    const iconUrl = itemIconUrl(it.icon);
    const isSel = state.selectedCatalogGuid === String(it.guid);
    const row = el('button', {
      type: 'button',
      className: 'catalog-row',
      role: 'option',
      'aria-selected': isSel ? 'true' : 'false',
      onclick: () => {
        state.selectedCatalogGuid = String(it.guid);
        renderSpawnCatalog();
      },
    }, [
      iconUrl
        ? el('img', { className: 'catalog-row-icon', src: iconUrl, alt: '', loading: 'lazy' })
        : el('span', { className: 'catalog-row-icon' }),
      el('div', { className: 'catalog-row-main' }, [
        el('span', { className: 'catalog-row-name' }, [
          it.isUnique ? el('img', { className: 'inline-badge-icon', src: spriteUrl('SlotExaltedIndicator'), alt: '' }) : null,
          itemDisplayName(it),
        ]),
        el('span', {
          className: 'catalog-row-meta',
          textContent: `${itemCatName(it.cat)} · Lv.${it.dropLevel || 1}${it.subTag ? ` · ${it.subTag}` : ''}`,
        }),
      ]),
      el('span', { className: 'hint mono', textContent: String(it.guid).slice(-6) }),
    ]);
    frag.appendChild(row);
  }
  clearEl(listEl);
  listEl.appendChild(frag);
}

function renderActiveAffixes() {
  const listEl = $('activeAffixList');
  const countEl = $('affixSlotCount');
  countEl.textContent = `${state.draftAffixes.length} / 6`;

  const facetNameEl = $('facetName');
  if (state.draftFacet && state.draftFacet.guid && state.draftFacet.guid !== '0') {
    const fMeta = api.affixesByGuid.get(String(state.draftFacet.guid));
    facetNameEl.textContent = fMeta ? affixDisplayName(fMeta) : state.draftFacet.guid;
  } else {
    facetNameEl.textContent = t('无刻面', 'None');
  }

  if (state.draftAffixes.length === 0) {
    clearEl(listEl);
    listEl.appendChild(el('div', {
      className: 'hint',
      style: { padding: '12px', textAlign: 'center' },
      textContent: t('当前无词条，请从下方词条库添加', 'No affixes — add from the library below'),
    }));
    return;
  }

  const frag = document.createDocumentFragment();
  state.draftAffixes.forEach((af, idx) => {
    const meta = api.affixesByGuid.get(String(af.guid));
    const isSel = idx === state.selectedDraftAffixIdx;
    const row = el('div', {
      className: `active-affix-row${isSel ? ' selected' : ''}`,
      onclick: () => {
        state.selectedDraftAffixIdx = idx;
        renderActiveAffixes();
      },
    }, [
      el('div', { className: 'truncate' }, [
        el('span', {
          className: 'badge badge-muted',
          style: { marginRight: '5px', padding: '0 5px', fontSize: '10px' },
          textContent: meta ? affixTypeName(meta.enchType) : '?',
        }),
        el('span', { textContent: meta ? affixDisplayName(meta) : af.guid }),
      ]),
      el('label', { className: 'affix-ctrl', onclick: (e) => e.stopPropagation() }, [
        'T',
        el('input', {
          type: 'number',
          className: 'input mono',
          min: '1',
          max: '10',
          value: String(af.level),
          onchange: (e) => {
            af.level = clamp(e.target.value, 1, 10);
            e.target.value = String(af.level);
          },
        }),
      ]),
      el('label', { className: 'affix-ctrl', onclick: (e) => e.stopPropagation() }, [
        'Ex',
        el('input', {
          type: 'number',
          className: 'input mono',
          min: '0',
          max: '3',
          value: String(af.exaltStacks),
          onchange: (e) => {
            af.exaltStacks = clamp(e.target.value, 0, 3);
            e.target.value = String(af.exaltStacks);
          },
        }),
      ]),
      el('button', {
        type: 'button',
        className: 'btn btn-xs',
        title: t('移除', 'Remove'),
        'aria-label': t('移除', 'Remove'),
        onclick: (e) => {
          e.stopPropagation();
          state.draftAffixes.splice(idx, 1);
          if (state.selectedDraftAffixIdx >= state.draftAffixes.length) {
            state.selectedDraftAffixIdx = state.draftAffixes.length - 1;
          }
          renderActiveAffixes();
        },
      }, svgIcon('close', 'ui-svg ui-svg-sm')),
    ]);
    frag.appendChild(row);
  });
  clearEl(listEl);
  listEl.appendChild(frag);
}

function renderAffixCatalog() {
  const listEl = $('affixCatalogList');
  const q = state.affixSearch.trim().toLowerCase();
  const typeFilter = state.affixType;

  const filtered = api.affixes.filter((af) => {
    if (typeFilter >= 0 && Number(af.enchType) !== typeFilter) return false;
    if (q) {
      const zh = (af.nameZh || '').toLowerCase();
      const en = (af.nameEn || '').toLowerCase();
      const intName = (af.internalName || '').toLowerCase();
      if (!zh.includes(q) && !en.includes(q) && !intName.includes(q) && !String(af.guid).includes(q)) {
        return false;
      }
    }
    return true;
  });

  const shown = filtered.slice(0, state.affixLimit);
  $('affixCatalogCount').textContent = t(
    `显示 ${shown.length} / ${filtered.length} 条`,
    `Showing ${shown.length} / ${filtered.length}`
  );
  $('btnAffixMore').hidden = shown.length >= filtered.length;

  const frag = document.createDocumentFragment();
  for (const af of shown) {
    const isSel = state.selectedCatalogAffixGuid === String(af.guid);
    const row = el('button', {
      type: 'button',
      className: 'catalog-row',
      role: 'option',
      'aria-selected': isSel ? 'true' : 'false',
      onclick: () => {
        state.selectedCatalogAffixGuid = String(af.guid);
        renderAffixCatalog();
      },
    }, [
      el('span', { className: 'badge badge-muted', textContent: affixTypeName(af.enchType) }),
      el('div', { className: 'catalog-row-main' }, [
        el('span', { className: 'catalog-row-name', textContent: affixDisplayName(af) }),
        el('span', { className: 'catalog-row-meta', textContent: af.internalName || af.guid }),
      ]),
    ]);
    frag.appendChild(row);
  }
  clearEl(listEl);
  listEl.appendChild(frag);
}

// ---- Tab 2 Rendering: Nearby Shortcuts Radar ----
function matchesShortcutType(kind, filterIdx) {
  const k = Number(kind);
  switch (Number(filterIdx)) {
    case 1: return k === 1 || k === 2;
    case 2: return k === 3;
    case 3: return k === 4 || k === 9 || k === 12;
    case 4: return k === 5 || k === 6 || k === 7 || k === 8 || k === 11;
    case 5: return k === 10;
    default: return true;
  }
}

function getFilteredShortcuts() {
  const list = Array.isArray(state.snapshot?.shortcuts) ? state.snapshot.shortcuts : [];
  const q = state.scSearch.trim().toLowerCase();
  const maxRad = Number(state.scRadius) || 0;

  return list.filter((sc) => {
    if (state.scCoreOnly && !sc.isCore) return false;
    if (state.scClosedOnly && sc.isOpen) return false;
    if (!matchesShortcutType(sc.kind, state.scType)) return false;
    if (maxRad > 0 && Number(sc.distance) > maxRad) return false;
    if (q) {
      const desc = `${sc.descZh || ''} ${sc.descEn || ''}`.toLowerCase();
      const zone = `${sc.zoneZh || ''} ${sc.zoneEn || ''}`.toLowerCase();
      const guid = String(sc.instanceGuid || '');
      if (!desc.includes(q) && !zone.includes(q) && !guid.includes(q)) return false;
    }
    return true;
  });
}

function selectedShortcut(list) {
  return list.find((sc) => `${sc.worldId}:${sc.instanceGuid}:${sc.entityIndex}:${sc.entityVersion}` === state.selectedShortcutKey);
}

function renderShortcuts() {
  const s = state.snapshot;
  state.lastShortcutView = shortcutViewKey(s);
  const zone = s?.heroPosValid
    ? (getLang() === 'en' ? s.heroZoneEn : s.heroZoneZh) || t('未知区域', 'Unknown Zone')
    : t('位置未知', 'Pos N/A');
  $('heroZoneText').textContent = zone;
  $('heroCoordsText').textContent = s?.heroPosValid
    ? `(${Number(s.heroPos.x).toFixed(1)}, ${Number(s.heroPos.y).toFixed(1)}, ${Number(s.heroPos.z).toFixed(1)})`
    : '(—, —, —)';

  const bridgeBadge = $('scBridgeBadge');
  bridgeBadge.textContent = s?.inWorld && !s.realmWriteAllowed ? t('只读', 'Read only')
    : s?.shortcutBridgeReady ? t('桥接就绪', 'Bridge Ready') : t('等待扫描...', 'Scanning...');
  bridgeBadge.className = `badge ${s?.shortcutBridgeReady ? 'badge-green' : 'badge-amber'}`;

  const allList = Array.isArray(s?.shortcuts) ? s.shortcuts : [];
  const filtered = getFilteredShortcuts();
  const selected = selectedShortcut(filtered);
  if (!selected) state.selectedShortcutKey = '';
  $('btnScTriggerSel').disabled = !canUseShortcut(s, selected, 'open');
  $('btnScCloseSel').disabled = !canUseShortcut(s, selected, 'close');
  $('btnScTriggerNearest').disabled = !filtered.some((sc) => !sc.isOpen && canUseShortcut(s, sc, 'open'));
  const closedCount = filtered.filter((x) => !x.isOpen && !x.isDisabled).length;
  $('scSummaryText').textContent = t(
    `匹配 ${filtered.length} / 总计 ${allList.length} 个捷径（未开启 ${closedCount}）`,
    `Showing ${filtered.length} / ${allList.length} shortcuts (${closedCount} closed)`
  );

  const tbody = $('scTableBody');
  clearEl(tbody);
  if (filtered.length === 0) {
    tbody.appendChild(el('tr', {}, [
      el('td', {
        colSpan: '8',
        style: { textAlign: 'center', padding: '28px', color: 'var(--text-muted)' },
        textContent: t('当前筛选条件下无附近捷径', 'No shortcuts match current filters'),
      }),
    ]));
    return;
  }

  const frag = document.createDocumentFragment();
  for (const sc of filtered) {
    const key = `${sc.worldId}:${sc.instanceGuid}:${sc.entityIndex}:${sc.entityVersion}`;
    const isSel = key === state.selectedShortcutKey;
    const desc = (getLang() === 'en' ? sc.descEn : sc.descZh) || shortcutKindLong(sc.kind);
    const scZone = (getLang() === 'en' ? sc.zoneEn : sc.zoneZh) || '—';

    let statusText = sc.isOpen ? t('已开启', 'Open') : t('未开启', 'Closed');
    let statusClass = sc.isOpen ? 'badge-green' : 'badge-amber';
    if (sc.isDisabled) {
      statusText = t('不可用', 'Unavailable');
      statusClass = 'badge-red';
    } else if (sc.isOpen && sc.canOpen && sc.kind !== 10) {
      statusText = t('待修复', 'Repair');
      statusClass = 'badge-amber';
    } else if (sc.isReusable) {
      statusText = sc.isOpen ? t('已激活(复用)', 'On (Reuse)') : t('可交互(复用)', 'Ready (Reuse)');
      statusClass = 'badge-gold';
    }

    const tr = el('tr', {
      className: isSel ? 'selected' : '',
      onclick: () => {
        state.selectedShortcutKey = key;
        renderShortcuts();
      },
    }, [
      el('td', {}, el('span', { className: 'badge badge-muted', textContent: shortcutKindShort(sc.kind) })),
      el('td', { className: 'sc-desc' }, [
        !sc.isCore ? svgIcon('diamond', 'ui-svg ui-svg-sm') : null,
        !sc.isCore ? ' ' : null,
        desc,
        sc.requiresKey ? ' ' : null,
        sc.requiresKey ? svgIcon('key', 'ui-svg ui-svg-sm') : null,
      ]),
      el('td', { textContent: scZone }),
      el('td', { className: 'mono', textContent: `${Number(sc.distance || 0).toFixed(1)}m` }),
      el('td', { textContent: compassDirection(sc.dx, sc.dz) }),
      el('td', { className: 'mono', textContent: formatHeightDelta(sc.dy) }),
      el('td', {}, el('span', { className: `badge ${statusClass}`, textContent: statusText })),
      el('td', {}, el('div', { className: 'sc-row-actions' }, [
        el('button', {
          type: 'button',
          className: 'btn btn-xs btn-primary',
          textContent: sc.kind === 10 ? t('转动', 'Turn') :
            sc.isOpen && sc.canOpen ? t('修复', 'Repair') : t('开启', 'Open'),
          disabled: !canUseShortcut(s, sc, 'open'),
          onclick: (e) => { e.stopPropagation(); triggerShortcutItem(sc, 'open'); },
        }),
        el('button', {
          type: 'button',
          className: 'btn btn-xs',
          textContent: sc.kind === 10 ? t('复位', 'Reset') : t('关闭', 'Close'),
          disabled: !canUseShortcut(s, sc, 'close'),
          onclick: (e) => { e.stopPropagation(); triggerShortcutItem(sc, 'close'); },
        }),
      ])),
    ]);
    frag.appendChild(tr);
  }
  tbody.appendChild(frag);
}

async function triggerShortcutItem(sc, action = 'open') {
  if (!canUseShortcut(state.snapshot, sc, action)) return;
  try {
    await api.triggerShortcut(sc, action);
    showToast(action === 'close' ? t('已发送关闭请求', 'Close requested') : t('已发送开启请求', 'Open requested'), true);
  } catch {
    // toast emitted by api
  }
}

// ---- Tab 3 Rendering: Updates & LAN ----
async function refreshUpdaterInfo() {
  try {
    const [upd, info] = await Promise.all([
      api.getUpdaterStatus().catch(() => null),
      api.getInfo().catch(() => null),
    ]);
    if (upd) state.updaterStatus = upd;
    if (info) state.info = info;
    renderUpdatesAndLan();
  } catch {
    // ignore
  }
}

function renderUpdatesAndLan() {
  const upd = state.updaterStatus;
  if (upd) {
    const tr = upd.trainer || {};
    const zh = upd.zhPatch || {};
    $('trainerVerBadge').textContent = `v${tr.localVersion || state.info?.version || '0.3.8'}`;
    $('updTrainerLocal').textContent = tr.localVersion || '—';
    $('updTrainerRemote').textContent = tr.remoteVersion || '—';
    $('updTrainerStatus').textContent = tr.statusMessage || (tr.updateAvailable ? t('有新版本可用', 'Update available') : t('已是最新', 'Up to date'));

    $('zhPatchBadge').textContent = zh.zhPatchDetected ? t('已安装', 'Installed') : t('未检测到', 'Not Found');
    $('zhPatchBadge').className = `badge ${zh.zhPatchDetected ? 'badge-green' : 'badge-muted'}`;
    $('updZhLocal').textContent = zh.localVersion || '—';
    $('updZhRemote').textContent = zh.remoteVersion || '—';
    $('updGameDir').textContent = upd.detectedGameDir || '—';
    $('updZhStatus').textContent = zh.statusMessage || '—';
  }

  const info = state.info;
  if (info) {
    $('infoHost').textContent = info.hostName || '—';
    $('infoPort').textContent = info.port ? `${info.port} (auto)` : '—';
    $('infoMdns').textContent = info.mdnsService || (info.discoveryMode === 'mdns' ? '_nrfw-trainer._tcp.local.' : '—');
    $('infoPinState').textContent = info.pinRequired
      ? t('已启用 PIN 验证', 'PIN Required')
      : t('未启用 PIN', 'No PIN');

    const diagRow = $('updAttachDiagRow');
    const diagVal = $('infoAttachDiag');
    if (diagRow && diagVal) {
      const diag = describeAttachDiagnostics(state.snapshot);
      if (diag) {
        diagVal.textContent = diag.text;
        diagRow.hidden = false;
      } else {
        diagRow.hidden = true;
      }
    }

    const epWrap = $('infoEndpoints');
    clearEl(epWrap);
    const eps = Array.isArray(info.endpoints) && info.endpoints.length > 0
      ? info.endpoints
      : (Array.isArray(info.lanIps) ? info.lanIps.map((ip) => ({ ip, adapterName: '', kind: 'lan' })) : []);
    if (eps.length === 0) {
      epWrap.appendChild(el('div', { className: 'hint', textContent: '—' }));
    } else {
      for (const ep of eps) {
        const kind = String(ep.kind || 'other').toLowerCase();
        const kindLabel = kind === 'vpn' ? 'VPN' : kind === 'lan' ? 'LAN' : 'OTHER';
        const kindCls = kind === 'vpn' ? 'badge-vpn' : kind === 'lan' ? 'badge-lan' : 'badge-muted';
        epWrap.appendChild(el('div', { className: 'endpoint-row' }, [
          el('span', { className: `badge ${kindCls}`, textContent: kindLabel }),
          el('span', { className: 'endpoint-ip', textContent: String(ep.ip || '') }),
          el('span', { className: 'endpoint-adapter', textContent: String(ep.adapterName || '') }),
        ]));
      }
    }
  }
}

function renderAll() {
  renderConnectionPill();
  renderVitalsAndToggles();
  renderClasses();
  renderCurrencyAndRecipes();
  renderBagGrid();
  renderInspector();
  renderActiveAffixes();
  renderSpawnCatalog();
  renderAffixCatalog();
  if (state.activeTab === 'shortcuts') renderShortcuts();
  if (state.activeTab === 'updates') renderUpdatesAndLan();
}

// ---- PIN Dialog (with closedby="any" fallback) ----
function openPinDialog(errorMsg = '') {
  const dlg = $('pinDialog');
  $('inputPin').value = api.getPin();
  const errEl = $('pinError');
  if (errorMsg) {
    errEl.textContent = errorMsg;
    errEl.hidden = false;
  } else {
    errEl.hidden = true;
  }
  if (!dlg.open) {
    playSfx('sheetOpen', { haptic: false });
    dlg.showModal();
  }
  $('inputPin').focus();
  $('inputPin').select();
}

function setupDialogFallbacks() {
  const dlg = $('pinDialog');
  if (!('closedBy' in HTMLDialogElement.prototype)) {
    const isOutside = (e) => {
      const r = dlg.getBoundingClientRect();
      return e.clientX < r.left || e.clientX > r.right || e.clientY < r.top || e.clientY > r.bottom;
    };
    let pressedOutside = false;
    dlg.addEventListener('pointerdown', (e) => { pressedOutside = isOutside(e); });
    dlg.addEventListener('pointerup', (e) => {
      if (pressedOutside && isOutside(e) && dlg.open) dlg.close();
    });
  }
  dlg.addEventListener('close', () => {
    dlg.returnValue = '';
    playSfx('sheetClose', { haptic: false });
  });
}

// ---- Event Bindings ----
function bindEvents() {
  // UI Sound toggle
  const sfxBtn = $('btnSfx');
  if (sfxBtn) {
    sfxBtn.addEventListener('click', () => {
      const next = window.NrfwSfx ? window.NrfwSfx.toggle() : true;
      syncSfxButton();
      showToast(soundToggleToast(next), true, { silentSfx: true });
    });
  }
  window.addEventListener('nrfw-sfx-change', syncSfxButton);

  // Language switch
  $('btnLang').addEventListener('click', () => {
    const next = getLang() === 'en' ? 'zh' : 'en';
    setLang(next);
    playSfx('tap');
    applyStaticI18n();
    api.setServerLang(next).catch(() => {});
  });

  // Main tabs
  for (const btn of document.querySelectorAll('.tab-bar .tab-btn')) {
    btn.addEventListener('click', () => switchTab(btn.dataset.tab));
  }

  // beforematch for hidden="until-found" find-in-page support
  const panelToTab = {
    panelCore: 'core',
    panelItems: 'items',
    panelShortcuts: 'shortcuts',
    panelUpdates: 'updates',
  };
  for (const [panelId, tabKey] of Object.entries(panelToTab)) {
    $(panelId).addEventListener('beforematch', () => switchTab(tabKey, { skipFocus: true }));
  }

  // Keyboard arrow nav for tablist
  document.querySelector('.tab-bar').addEventListener('keydown', (e) => {
    if (e.key !== 'ArrowLeft' && e.key !== 'ArrowRight') return;
    const tabs = [...document.querySelectorAll('.tab-bar .tab-btn')];
    const idx = tabs.indexOf(document.activeElement);
    if (idx < 0) return;
    e.preventDefault();
    const next = tabs[(idx + (e.key === 'ArrowRight' ? 1 : tabs.length - 1)) % tabs.length];
    next.focus();
    switchTab(next.dataset.tab);
  });

  // PIN modal triggers
  $('btnPinModal').addEventListener('click', () => openPinDialog());
  $('btnOpenPinFromUpdates').addEventListener('click', () => openPinDialog());
  $('btnPinCancel').addEventListener('click', () => $('pinDialog').close());
  $('btnPinCancelX').addEventListener('click', () => $('pinDialog').close());
  $('btnPinClear').addEventListener('click', () => {
    api.clearPin();
    $('inputPin').value = '';
    $('pinDialog').close();
    bootstrapConnection();
  });
  $('pinForm').addEventListener('submit', async (e) => {
    e.preventDefault();
    const val = $('inputPin').value.trim();
    api.setPin(val);
    try {
      await api.getSnapshot();
      $('pinDialog').close();
      showToast(t('PIN 验证成功', 'PIN verified'), true);
      bootstrapConnection();
    } catch (err) {
      $('pinError').textContent = err.authRequired
        ? t('PIN 错误，请重试', 'Invalid PIN, please retry')
        : (err.message || t('连接失败', 'Connection failed'));
      $('pinError').hidden = false;
    }
  });

  // Dirty input tracking so SSE doesn't clobber active typing
  const trackDirty = (id, key = id) => {
    const node = $(id);
    if (!node) return;
    node.addEventListener('focus', () => state.dirtyInputs.add(key));
    node.addEventListener('blur', () => state.dirtyInputs.delete(key));
  };
  trackDirty('inputLevel');
  trackDirty('inputCerim');
  trackDirty('inputGold', 'currencySplit');
  trackDirty('inputSilver', 'currencySplit');
  trackDirty('inputCopper', 'currencySplit');
  trackDirty('inputCrucible');

  // Toggles (F1-F7)
  for (const btn of document.querySelectorAll('#togglesGrid .toggle-tile')) {
    btn.addEventListener('click', () => {
      const key = btn.dataset.toggle;
      if (key === 'freeUpgrades') {
        const control = api.freeUpgradesControl;
        if (control.available) api.setToggles({ freeUpgrades: control.next }).catch(() => {});
        return;
      }
      const snap = state.snapshot;
      if (snap?.writeAllowed) api.setToggles({ [key]: !snap.toggles?.[key], worldRevision: snap.worldRevision }).catch(() => {});
    });
  }

  // Level controls
  $('btnLevelApply').addEventListener('click', () => {
    state.dirtyInputs.delete('inputLevel');
    playSfx('primary');
    api.setLevel(clamp($('inputLevel').value, 1, 60)).catch(() => {});
  });
  $('btnLevelMax').addEventListener('click', () => {
    state.dirtyInputs.delete('inputLevel');
    playSfx('primary');
    api.setLevel(60).catch(() => {});
  });
  for (const btn of document.querySelectorAll('[data-level-delta]')) {
    btn.addEventListener('click', () => {
      playSfx('tap');
      api.addLevel(Number(btn.dataset.levelDelta)).catch(() => {});
    });
  }

  // Cerim Core controls
  $('btnCerimApply').addEventListener('click', () => {
    state.dirtyInputs.delete('inputCerim');
    playSfx('primary');
    api.setCerimCore(clamp($('inputCerim').value, 0, 99999)).catch(() => {});
  });
  for (const btn of document.querySelectorAll('[data-cerim-delta]')) {
    btn.addEventListener('click', () => {
      playSfx('tap');
      api.addCerimCore(Number(btn.dataset.cerimDelta)).catch(() => {});
    });
  }

  // Active class controls
  $('btnActiveSet').addEventListener('click', () => {
    const cid = Number(state.snapshot?.activeClassId) || state.selectedClassId;
    playSfx('primary');
    api.setClassInsight(cid, clamp($('inputActiveInsight').value, 0, 60000), true).catch(() => {});
  });
  $('btnActiveMax').addEventListener('click', () => {
    const cid = Number(state.snapshot?.activeClassId) || state.selectedClassId;
    playSfx('primary');
    api.setClassInsight(cid, 60000, true).catch(() => {});
  });
  for (const btn of document.querySelectorAll('[data-active-delta]')) {
    btn.addEventListener('click', () => {
      const cid = Number(state.snapshot?.activeClassId) || state.selectedClassId;
      playSfx('tap');
      api.addClassInsight(cid, Number(btn.dataset.activeDelta)).catch(() => {});
    });
  }

  // Selected class & batch controls
  $('btnClassSet').addEventListener('click', () => {
    playSfx('primary');
    api.setClassInsight(state.selectedClassId, clamp($('inputClassInsight').value, 0, 60000), true).catch(() => {});
  });
  $('btnClassMax').addEventListener('click', () => {
    playSfx('primary');
    api.setClassInsight(state.selectedClassId, 60000, true).catch(() => {});
  });
  for (const btn of document.querySelectorAll('[data-class-delta]')) {
    btn.addEventListener('click', () => {
      playSfx('tap');
      api.addClassInsight(state.selectedClassId, Number(btn.dataset.classDelta)).catch(() => {});
    });
  }
  $('btnSelectActiveClass').addEventListener('click', () => {
    const cid = Number(state.snapshot?.activeClassId);
    if (cid) {
      state.selectedClassId = cid;
      renderClasses();
    }
  });
  $('btnAllAdd10k').addEventListener('click', () => {
    playSfx('primary');
    api.addAllClassesInsight(10000).catch(() => {});
  });
  $('btnUnlockAllClasses').addEventListener('click', () => {
    playSfx('primary');
    api.unlockAllClasses().catch(() => {});
  });

  // Currency & recipes
  $('btnGoldSet').addEventListener('click', () => {
    state.dirtyInputs.delete('currencySplit');
    playSfx('coin');
    api.setGoldSplit($('inputGold').value, $('inputSilver').value, $('inputCopper').value).catch(() => {});
  });
  for (const btn of document.querySelectorAll('[data-gold-delta]')) {
    btn.addEventListener('click', () => {
      playSfx('coin');
      api.addGoldCopper(Number(btn.dataset.goldDelta)).catch(() => {});
    });
  }
  $('btnCrucibleSet').addEventListener('click', () => {
    state.dirtyInputs.delete('inputCrucible');
    playSfx('coin');
    api.setCrucible(clamp($('inputCrucible').value, 0, 999999999)).catch(() => {});
  });
  $('btnUnlockRecipes').addEventListener('click', () => {
    playSfx('primary');
    api.unlockAllRecipes().catch(() => {});
  });

  // Bag search & refresh
  $('inputBagSearch').addEventListener('input', (e) => {
    state.bagSearch = e.target.value;
    renderBagGrid();
  });
  $('btnBagRefresh').addEventListener('click', () => api.refreshBag().catch(() => {}));

  // Inline Quantity Popover
  $('qtyPopoverX10').addEventListener('click', () => { $('qtyPopoverInput').value = '10'; });
  $('qtyPopoverX99').addEventListener('click', () => { $('qtyPopoverInput').value = '99'; });
  $('qtyPopoverClose').addEventListener('click', closeQtyPopover);
  $('qtyPopoverApply').addEventListener('click', async () => {
    if (!state.popoverRef) return;
    const target = state.popoverRef;
    const count = clamp($('qtyPopoverInput').value, 1, 9999);
    try {
      await api.editItemStats({
        ...target,
        setCount: true,
        count,
      });
      if (state.popoverRef === target) closeQtyPopover();
    } catch {
      // handled
    }
  });
  document.addEventListener('keydown', (e) => {
    if (e.key === 'Escape' && !$('qtyPopover').hidden) {
      closeQtyPopover();
    }
  });

  // Inspector stats & potential
  $('btnItemStatsApply').addEventListener('click', () => {
    const bi = getSelectedBagItem();
    if (!bi) return;
    const meta = api.itemsByGuid.get(String(bi.itemGuid));
    const stackable = isStackableCat(meta ? meta.cat : 15);
    const req = {
      ...itemTarget(bi),
    };
    if (stackable) {
      req.setCount = true;
      req.count = clamp($('inputItemCount').value, 1, 9999);
    } else {
      req.setLevel = true;
      req.level = clamp($('inputItemLevel').value, 1, 40);
      if (!$('selectItemRarity').disabled) {
        req.setRarity = true;
        req.rarity = clamp($('selectItemRarity').value, 0, 3);
      }
    }
    api.editItemStats(req).catch(() => {});
  });
  $('btnItemRepair').addEventListener('click', () => {
    const bi = getSelectedBagItem();
    if (!bi) return;
    api.editItemStats({ ...itemTarget(bi), repairDurability: true }).catch(() => {});
  });
  $('btnPotentialApply').addEventListener('click', () => {
    const bi = getSelectedBagItem();
    if (!bi) return;
    const meta = api.itemsByGuid.get(String(bi.itemGuid));
    const cap = meta?.cap || {};
    const req = { ...itemTarget(bi) };
    if (cap.sockets && cap.potential && !$('selectPotSockets').disabled) {
      req.setPotentialGemSlots = true;
      req.potentialGemSlots = clamp($('selectPotSockets').value, 0, 4);
    } else if (cap.sockets && !cap.potential && !$('selectPotSockets').disabled) {
      req.setExtraGemSlots = true;
      req.extraGemSlots = clamp($('selectPotSockets').value, 0, 3);
    }
    if (cap.potential && !$('inputStoredPot').disabled) {
      req.setStoredPotential = true;
      req.storedPotential = clamp($('inputStoredPot').value, 0, 999);
    }
    if (cap.potential && cap.links && !$('selectFusionLinks').disabled) {
      req.setFusionLinks = true;
      req.fusionLinks = clamp($('selectFusionLinks').value, 0, 2);
    }
    api.editItemStats(req).catch(() => {});
  });

  // Mode switcher (Spawner vs Affix Editor)
  const setEditorMode = (mode) => {
    const changed = state.editorMode !== mode;
    state.editorMode = mode;
    const isSpawn = mode === 'spawn';
    $('btnModeSpawn').setAttribute('aria-selected', isSpawn ? 'true' : 'false');
    $('btnModeAffix').setAttribute('aria-selected', isSpawn ? 'false' : 'true');
    $('paneSpawn').hidden = !isSpawn;
    $('paneAffix').hidden = isSpawn;
    playSfx(changed ? 'tab' : 'tap');
  };
  $('btnModeSpawn').addEventListener('click', () => setEditorMode('spawn'));
  $('btnModeAffix').addEventListener('click', () => setEditorMode('affix'));

  // Spawner
  $('inputSpawnSearch').addEventListener('input', (e) => {
    state.spawnSearch = e.target.value;
    state.spawnLimit = 120;
    renderSpawnCatalog();
  });
  $('selectSpawnCat').addEventListener('change', (e) => {
    state.spawnCat = Number(e.target.value);
    state.spawnLimit = 120;
    renderSpawnCatalog();
  });
  $('btnSpawnMore').addEventListener('click', () => {
    state.spawnLimit += 180;
    renderSpawnCatalog();
  });
  $('btnGiveItem').addEventListener('click', () => {
    if (!state.selectedCatalogGuid) {
      showToast(t('请先选择要刷取的物品', 'Select an item to grant'), false);
      return;
    }
    const meta = api.itemsByGuid.get(state.selectedCatalogGuid);
    api.giveItem({
      itemGuid: state.selectedCatalogGuid,
      category: meta ? Number(meta.cat) : 15,
      count: clamp($('inputSpawnQty').value, 1, 9999),
      overrideLevel: $('chkSpawnLvl').checked,
      level: clamp($('inputSpawnLvl').value, 1, 40),
      overrideRarity: $('chkSpawnRarity').checked,
      rarity: clamp($('selectSpawnRarity').value, 0, 3),
    }).catch(() => {});
  });
  $('btnTransformItem').addEventListener('click', () => {
    const bi = getSelectedBagItem();
    if (!bi || !state.selectedCatalogGuid) {
      showToast(t('请同时选择背包物品和目标物品', 'Select both a bag item and target item'), false);
      return;
    }
    const curMeta = api.itemsByGuid.get(String(bi.itemGuid));
    const tgtMeta = api.itemsByGuid.get(state.selectedCatalogGuid);
    api.transformItem({
      ...itemTarget(bi),
      targetGuid: state.selectedCatalogGuid,
      currentCategory: curMeta ? Number(curMeta.cat) : 15,
      targetCategory: tgtMeta ? Number(tgtMeta.cat) : 15,
      level: $('chkSpawnLvl').checked ? clamp($('inputSpawnLvl').value, 1, 40) : 0,
      rarity: $('chkSpawnRarity').checked ? clamp($('selectSpawnRarity').value, 0, 3) : 255,
      count: clamp($('inputSpawnQty').value, 0, 9999),
      resetAffixes: $('chkTransformReset').checked,
    }).catch(() => {});
  });

  // Affix editor
  $('inputAffixSearch').addEventListener('input', (e) => {
    state.affixSearch = e.target.value;
    state.affixLimit = 120;
    renderAffixCatalog();
  });
  $('selectAffixType').addEventListener('change', (e) => {
    state.affixType = Number(e.target.value);
    state.affixLimit = 120;
    renderAffixCatalog();
  });
  $('btnAffixMore').addEventListener('click', () => {
    state.affixLimit += 180;
    renderAffixCatalog();
  });
  $('btnAffixAdd').addEventListener('click', () => {
    if (!state.selectedCatalogAffixGuid) return;
    if (state.draftAffixes.length >= 6) {
      showToast(t('最多只能添加 6 条词条', 'Max 6 affixes allowed'), false);
      return;
    }
    state.draftAffixes.push({ guid: state.selectedCatalogAffixGuid, level: 10, exaltStacks: 0 });
    state.selectedDraftAffixIdx = state.draftAffixes.length - 1;
    renderActiveAffixes();
  });
  $('btnAffixReplace').addEventListener('click', () => {
    if (!state.selectedCatalogAffixGuid) return;
    const idx = state.selectedDraftAffixIdx;
    if (idx < 0 || idx >= state.draftAffixes.length) {
      showToast(t('请先选中一个已有词条槽位', 'Select an existing affix slot first'), false);
      return;
    }
    state.draftAffixes[idx].guid = state.selectedCatalogAffixGuid;
    renderActiveAffixes();
  });
  $('btnAffixSetFacet').addEventListener('click', () => {
    if (!state.selectedCatalogAffixGuid) return;
    state.draftFacet = { guid: state.selectedCatalogAffixGuid, level: 10, exaltStacks: 0 };
    renderActiveAffixes();
  });
  $('btnFacetClear').addEventListener('click', () => {
    state.draftFacet = null;
    renderActiveAffixes();
  });
  $('btnAffixMaxAll').addEventListener('click', () => {
    for (const af of state.draftAffixes) {
      af.level = 10;
      af.exaltStacks = 3;
    }
    renderActiveAffixes();
  });
  $('btnAffixClearAll').addEventListener('click', () => {
    state.draftAffixes = [];
    state.selectedDraftAffixIdx = -1;
    renderActiveAffixes();
  });
  $('btnAffixApply').addEventListener('click', () => {
    const bi = getSelectedBagItem();
    if (!bi) {
      showToast(t('请先从左侧选择装备', 'Select an item from the bag first'), false);
      return;
    }
    api.editItemAffixes({
      ...itemTarget(bi),
      autoUpgradeRarity: $('chkAutoUpgradeRarity').checked,
      setFacet: true,
      facet: state.draftFacet || { guid: '0', exaltStacks: 0, level: 1 },
      affixes: state.draftAffixes,
    }).catch(() => {});
  });

  // Shortcuts radar controls
  $('btnScCoreOnly').addEventListener('click', (e) => {
    state.scCoreOnly = !state.scCoreOnly;
    e.currentTarget.setAttribute('aria-pressed', state.scCoreOnly ? 'true' : 'false');
    renderShortcuts();
  });
  $('btnScClosedOnly').addEventListener('click', (e) => {
    state.scClosedOnly = !state.scClosedOnly;
    e.currentTarget.setAttribute('aria-pressed', state.scClosedOnly ? 'true' : 'false');
    renderShortcuts();
  });
  $('selectScType').addEventListener('change', (e) => {
    state.scType = Number(e.target.value);
    renderShortcuts();
  });
  $('selectScRadius').addEventListener('change', (e) => {
    state.scRadius = Number(e.target.value);
    renderShortcuts();
  });
  $('inputScSearch').addEventListener('input', (e) => {
    state.scSearch = e.target.value;
    renderShortcuts();
  });
  $('btnScRefresh').addEventListener('click', () => api.refreshShortcuts().catch(() => {}));
  $('btnScTriggerSel').addEventListener('click', () => triggerShortcutItem(selectedShortcut(getFilteredShortcuts()), 'open'));
  $('btnScCloseSel').addEventListener('click', () => triggerShortcutItem(selectedShortcut(getFilteredShortcuts()), 'close'));
  $('btnScTriggerNearest').addEventListener('click', () => {
    const closed = getFilteredShortcuts()
      .filter((sc) => !sc.isOpen && canUseShortcut(state.snapshot, sc, 'open'))
      .sort((a, b) => Number(a.distance || 0) - Number(b.distance || 0));
    if (closed.length === 0) {
      showToast(t('附近没有未开启的捷径', 'No closed shortcuts nearby'), false);
      return;
    }
    triggerShortcutItem(closed[0]);
  });

  // Updates & LAN controls
  $('btnCheckUpdates').addEventListener('click', async () => {
    try {
      await api.checkUpdates();
      showToast(t('已开始检测更新', 'Update check started'), true);
      setTimeout(refreshUpdaterInfo, 1800);
    } catch {
      // handled
    }
  });
  $('btnHotReload').addEventListener('click', async () => {
    try {
      const res = await api.hotReloadZhPatch();
      showToast(res?.message || t('已发送 F9 热重载信号', 'F9 hot-reload sent'), res?.ok !== false);
    } catch {
      // handled
    }
  });
  $('btnReconnect').addEventListener('click', () => bootstrapConnection());

  window.addEventListener('pagehide', () => {
    api.setShortcutsViewActive(false);
    api.disconnect();
  });
}

// ---- API Event Wiring & Bootstrap ----
function wireApiEvents() {
  api.on('status', () => {
    if (!api.lastSnapshot && state.snapshot) {
      state.snapshot = null;
      state.selectedShortcutKey = '';
      renderShortcuts();
    }
    renderConnectionPill();
    renderUpgradeControl();
  });

  api.on('auth-required', () => {
    renderConnectionPill();
    openPinDialog(t('需要输入正确的访问 PIN', 'Valid access PIN required'));
  });

  api.on('toast', ({ ok, message }) => {
    if (message) showToast(message, ok !== false);
  });

  api.on('snapshot', (snap) => {
    if (!state.snapshot || snap.worldRevision !== state.snapshot.worldRevision) {
      closeQtyPopover();
      state.selectedBagRef = state.selectedShortcutKey = state.draftForBagRef = null;
      state.draftAffixes = [];
      state.draftFacet = null;
      state.selectedDraftAffixIdx = -1;
      state.lastBagRev = -1;
      state.lastShortcutView = null;
      state.dirtyInputs.clear();
      state.selectedClassId = snap.activeClassId || 1;
      $('inputActiveInsight').value = $('inputClassInsight').value = '10000';
      for (const control of document.querySelectorAll([
        '#btnLevelApply', '#btnLevelMax', '[data-level-delta]', '#btnCerimApply', '[data-cerim-delta]',
        '#btnActiveSet', '#btnActiveMax', '[data-active-delta]', '#btnClassSet', '#btnClassMax',
        '[data-class-delta]', '#btnAllAdd10k', '#btnUnlockAllClasses', '#btnGoldSet', '[data-gold-delta]',
        '#btnCrucibleSet', '#btnGiveItem', '#btnTransformItem', '#btnAffixApply',
      ].join(','))) control.disabled = !snap.writeAllowed;
      $('btnScCloseSel').disabled = $('btnScTriggerSel').disabled = $('btnScTriggerNearest').disabled = true;
    }
    state.snapshot = snap;
    renderConnectionPill();
    renderVitalsAndToggles();
    renderClasses();
    renderCurrencyAndRecipes();
    if (snap.bagRevision !== state.lastBagRev) {
      state.lastBagRev = snap.bagRevision;
      renderBagGrid();
      syncDraftFromSelectedBagItem(!snap.writeAllowed);
      renderInspector();
      renderActiveAffixes();
    }
    if (!snap.inWorld) state.selectedShortcutKey = '';
    if (state.activeTab === 'shortcuts' && shortcutViewKey(snap) !== state.lastShortcutView) {
      renderShortcuts();
    }
  });

  api.on('vitals', (snap) => {
    state.snapshot = snap;
    renderVitalsAndToggles();
    if (!snap.inWorld) state.selectedShortcutKey = '';
    if (state.activeTab === 'shortcuts' && shortcutViewKey(snap) !== state.lastShortcutView) {
      renderShortcuts();
    } else if (state.activeTab === 'shortcuts' && snap.heroPosValid) {
      const zone = (getLang() === 'en' ? snap.heroZoneEn : snap.heroZoneZh) || t('未知区域', 'Unknown Zone');
      $('heroZoneText').textContent = zone;
      $('heroCoordsText').textContent = `(${Number(snap.heroPos.x).toFixed(1)}, ${Number(snap.heroPos.y).toFixed(1)}, ${Number(snap.heroPos.z).toFixed(1)})`;
    }
  });
}

async function bootstrapConnection() {
  try {
    const info = await api.getInfo();
    state.info = info;
    if (!localStorage.getItem('nrfw_lang') && info?.defaultLang) {
      setLang(info.defaultLang);
    }
    applyStaticI18n();
    if (info?.pinRequired && !info?.pinValid) {
      openPinDialog();
      return;
    }
  } catch {
    // proceed to try catalogs/SSE anyway
  }

  try {
    await api.loadCatalogs();
    hydrateSprites();
    renderClasses();
    renderSpawnCatalog();
    renderAffixCatalog();
  } catch (err) {
    if (err.authRequired) return;
  }

  api.connectSSE();
  if (state.activeTab === 'shortcuts') api.setShortcutsViewActive(true);
}

// ---- Entrypoint ----
window.NrfwSfx?.bindAutoDelegation?.();
hydrateSprites();
setupDialogFallbacks();
bindEvents();
wireApiEvents();
applyStaticI18n();
bootstrapConnection();
