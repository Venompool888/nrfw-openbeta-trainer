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

import {
  TrainerApiClient,
  TRENCH_MAP_SCALE,
  canEditRealm,
  canSetWeatherPreset,
  frameLabel,
  inBlackTrench,
  itemCapabilities,
  itemTarget,
  canUseShortcut,
  onActiveMap,
  projectActiveMap,
  shortcutViewKey,
  unprojectActiveMap,
} from '../shared/api.js';
import { createRateControls } from '../shared/rates.js';
import { inventoryTabs, wornSlots, emptyWornSlot, handKey } from '../shared/worn.js';
import {
  ISOLA_MAP_PROJECTION,
  QOL_TOGGLE_DEFS,
  TIME_PRESETS,
  WEATHER_PRESETS,
  weatherReadout,
  affixTypeName,
  compassBearing,
  compassDirection,
  countNonZeroGuids,
  exportLog,
  exportLogFail,
  exportLogOk,
  finleyStateLabel,
  formatCountdown,
  formatHeightDelta,
  formatHourHHMM,
  formatLoadoutUpdatedAt,
  getLang,
  isOnSurfaceMap,
  itemCatName,
  loadoutCountsLabel,
  loadoutHandLabel,
  loadoutSwapState,
  mapUVToWorld,
  matchesBagFilter,
  rarityName,
  setLang,
  shortcutKindLong,
  shortcutKindShort,
  soundToggleLabel,
  soundToggleToast,
  t,
  weightClassInfo,
  worldToMapUV,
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
import { classIconUrl, itemIconUrl, namedAssetUrl, spriteUrl } from '../shared/sprites.js';

// ---- Safe DOM helpers (zero unsafe innerHTML) ----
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
  for (const child of list) {
    if (child === undefined || child === null || child === false) continue;
    node.appendChild(
      typeof child === 'string' || typeof child === 'number'
        ? document.createTextNode(String(child))
        : child
    );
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
  if (kind === 'close') add('path', { d: 'M6 6l12 12M18 6L6 18' });
  else if (kind === 'key') {
    add('circle', { cx: '8.5', cy: '14.5', r: '4' });
    add('path', { d: 'M11.5 11.5L20 3M17 6l3 3M14.5 8.5l2 2' });
  } else if (kind === 'star') {
    add('path', { d: 'M12 3l2.7 5.5 6 .9-4.3 4.2 1 6L12 16.8 6.6 19.6l1-6L3.3 9.4l6-.9z' });
  } else if (kind === 'diamond') add('path', { d: 'M12 3l7 9-7 9-7-9z' });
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
  forgeStudioBtn: ['定制工坊', 'Gear Forge'],
  forgeStudioTabBtn: ['装备定制工坊 (原版UI)', 'Gear Forge Studio'],
  cmdTrigger: ['快速指令…', 'Commands…'],
  cmdPlaceholder: ['输入功能、低语、芬利点位、天气、预设或开关…', 'Search actions, whispers, Finley, weather, presets…'],
  cmdHintNav: ['↑↓ 选择', '↑↓ Move'],
  cmdHintExec: ['↵ 执行', '↵ Run'],
  cmdHintEsc: ['Esc 关闭', 'Esc Close'],
  tabCore: ['核心与职业', 'Core & Combat'],
  tabFinley: ['世界与导航', 'World & Nav'],
  worldModeFinley: ['芬利商人', 'Finley'],
  worldModeShortcuts: ['附近捷径', 'Shortcuts'],
  radarShowMap: ['显示地图', 'Map'],
  tabItems: ['物品与锻造', 'Inventory & Forge'],
  tabShortcuts: ['捷径与雷达', 'Shortcuts & Radar'],
  tabUpdates: ['升级与伴侣', 'Updates & Companion'],
  secVitals: ['实时状态', 'Live Vitals'],
  secTelemetry: ['实时战斗遥测', 'Combat Telemetry'],
  tmArmor: ['护甲 Armor', 'Armor'],
  tmPoise: ['韧性 Poise', 'Poise'],
  tmLoad: ['负重 Equip Load', 'Equip Load'],
  tmCrit: ['暴击率 / 暴伤', 'Crit % / DMG'],
  tmSpeed: ['攻速 / 移速', 'Atk / Move Spd'],
  tmOffense: ['面板伤害 / 经验', 'Damage / Bonus'],
  resPhys: ['物理', 'Phys'],
  resFire: ['火焰', 'Fire'],
  resIce: ['冰霜', 'Ice'],
  resLight: ['雷电', 'Light'],
  resPlague: ['瘟疫', 'Plague'],
  resDiff: ['难度', 'Diff'],
  hp: ['生命 HP', 'HP'],
  stamina: ['体力 Stamina', 'Stamina'],
  focus: ['专注 Focus', 'Focus'],
  secToggles: ['实时开关 (F1–F7)', 'Live Toggles (F1–F7)'],
  togglesCatHint: ['生存 · 制作与经济', 'Survival · Economy'],
  tgCatSurvival: ['生存与战斗防护', 'Survival & Crafting'],
  tgCatQol: ['体验增强 (QoL · 安全可还原)', 'Quality of Life (Restorable)'],
  qolSpeed: ['移动加速倍率', 'Move Speed Mult'],
  qolParry: ['弹反窗口倍率 (1.0–3.0×)', 'Parry Window (1.0–3.0×)'],
  qolGatherDrop: ['采集掉落倍率 (1–10×)', 'Gather Drops (1–10×)'],
  qolExpMult: ['经验获取倍率 (1–10×)', 'XP Gain (1–10×)'],
  qolInsightMult: ['职业洞察倍率 (1–10×)', 'Class Insight Gain (1–10×)'],
  scopeSoloOnly: ['仅单人', 'Solo only'],
  scopePersonalCoop: ['个人 · 联机可用', 'Personal · Co-op OK'],
  cerimUnlockAllHint: [
    '仅解锁公开商店(39)+Boss脓液(9)核心，排除隐藏/阵营核心，保留已装备与当前核心数（重进游戏按已获取减去已花费重算）',
    'Unlocks 39 shop + 9 Boss Ichor cores (excludes hidden/faction), preserves equipped cores & current currency (reload recomputes from earned minus spent)',
  ],
  cleansePestilence: ['一键消除灾地', 'Cleanse'],
  cleansePestilenceHint: [
    '仅消除灾地状态与词缀，区域内已刷新怪物可能仍存在',
    'Clears outbreak status & affixes; spawned enemies may remain',
  ],
  tgHp: ['实时锁血', 'Lock HP'],
  tgStamina: ['实时锁体力', 'Lock Stamina'],
  tgFocus: ['无限专注', 'Infinite Focus'],
  tgInvincible: ['无敌防死', 'Invincible'],
  tgInvisible: ['隐身模式', 'Invisibility'],
  tgDurability: ['无限耐久', 'Inf Durability'],
  tgFreeUpgrades: ['装备升级、附魔与达诺斯建造免费', 'Free gear upgrades, enchants & Danos projects'],
  tgFreeUpgradesHint: ['免材料和金钱 · 仅限离线单人', 'No materials or coins · Offline single-player only'],
  secProgression: ['等级与塞利姆核心', 'Level & Cerim Core'],
  lblLevel: ['等级 (1–60)', 'Level (1–60)'],
  lblCerim: ['塞利姆核心 (0–99,999)', 'Cerim Core (0–99,999)'],
  unlockAllCores: ['全部解锁', 'Unlock All'],
  apply: ['应用', 'Apply'],
  max60: ['满级 60', 'Max 60'],
  secLoadouts: ['配装方案 (Loadouts)', 'Build Loadouts'],
  loLiveHandLbl: ['主手', 'Hand'],
  loLiveCoresLbl: ['核心', 'Cores'],
  loLiveRunesLbl: ['符文', 'Runes'],
  loLiveTraitsLbl: ['特质', 'Traits'],
  loInCombat: ['战斗中', 'In Combat'],
  loadoutNameLbl: ['配装名称', 'Loadout name'],
  loadoutNamePh: ['输入配装名称（如：暗影镰刀）...', 'Loadout name (e.g. Shadow Scythe)...'],
  loadoutSave: ['保存当前', 'Save Current'],
  loadoutOverwrite: ['覆盖所选', 'Overwrite'],
  secClasses: ['职业领悟 (24 职业)', 'Class Insight (24 Classes)'],
  allAdd10k: ['全职业 +10k', 'All +10k'],
  unlockAllClasses: ['全部解锁', 'Unlock All'],
  activeClass: ['当前职业', 'Active'],
  set: ['设置', 'Set'],
  max: ['满值', 'Max'],
  selected: ['已选', 'Selected'],
  selectActive: ['选当前', 'Select Active'],
  secFinley: ['芬利指挥中心', 'Finley Command Center'],
  finleyRestock: ['立即补货 (芬利与全部商人)', 'Restock Finley & All Vendors'],
  finleyTeleport: ['传送', 'Warp'],
  finleyRelocate: ['切换点位', 'Relocate'],
  finleyOffersTitle: ['易物与商品货架', 'Barter Offers Shelf'],
  filterAll: ['全部', 'All'],
  filterFixed: ['常驻', 'Fixed'],
  filterRotating: ['轮换', 'Rotating'],
  secWorldMap: ['圣地岛 Isola Sacra 实时地图', 'Isola Sacra Interactive Map'],
  layerWhispers: ['低语', 'Whispers'],
  layerFinley: ['芬利', 'Finley'],
  layerPlague: ['瘟疫', 'Plague'],
  layerTrail: ['轨迹', 'Trail'],
  lgFinley: ['芬利', 'Finley'],
  lgWhisperOn: ['已解锁低语', 'Unlocked'],
  lgWhisperOff: ['未解锁', 'Locked'],
  lgHero: ['主角', 'Hero'],
  undergroundInset: ['地下 / 室内点位', 'Underground / Interiors'],
  unlockAllWhispers: ['解锁全部低语', 'Unlock All Whispers'],
  secTime: ['昼夜时间', 'Time of Day'],
  clockPause: ['暂停', 'Pause'],
  secWeather: ['天气', 'Weather'],
  weatherDyn: ['动态', 'Dynamic'],
  secPlague: ['瘟疫蔓延度', 'Global Plague'],
  secDanos: ['达诺斯工程 & 商人补货', 'Danos & Vendors'],
  danosFinish: ['完成工程', 'Finish'],
  restockAllBtn: ['全员补货', 'Restock All'],
  gloamseed: ['微光种子', 'Gloamseed'],
  unlockRecipes: ['解锁全部配方', 'Unlock All Recipes'],
  refresh: ['刷新', 'Refresh'],
  searchBag: ['搜索背包物品...', 'Search bag items...'],
  close: ['关闭', 'Close'],
  secInspector: ['物品检查器与潜能编辑', 'Item Inspector & Potential'],
  selectItemHint: ['请从左侧背包选择物品', 'Select an item from the bag'],
  itemLevel: ['等级 (1–34)', 'Level (1–34)'],
  rarity: ['稀有度', 'Rarity'],
  quantity: ['数量', 'Quantity'],
  applyStats: ['应用属性', 'Apply Stats'],
  repair: ['满耐久', 'Repair'],
  sockets: ['宝石槽位', 'Gem Sockets'],
  fusionLinks: ['融合连接', 'Fusion Links'],
  storedPot: ['存储潜能 (0–999)', 'Stored Potential'],
  applyPotential: ['应用潜能', 'Apply Potential'],
  freeModeLabel: ['深度自由', 'Deep Free'],
  advBaseSummary: ['高级底材（生成等级 / 种子 / 自定义耐久）', 'Advanced Base (CreationLv / Seed / Durability)'],
  creationLevel: ['生成等级 (1–34)', 'Creation Lv (1–34)'],
  itemSeed: ['种子 (Seed)', 'Seed'],
  rerollSeed: ['随机', 'Reroll'],
  customDurability: ['耐久值', 'Durability'],
  applyAdvBase: ['应用高级底材', 'Apply Advanced'],
  modeSpawn: ['刷装/替换', 'Spawner'],
  modeAffix: ['词条', 'Affixes'],
  modeGems: ['宝石', 'Gems'],
  modeRunes: ['符文', 'Runes'],
  modeForge: ['预设/锻造', 'Forge'],
  applyGems: ['应用宝石', 'Apply Gems'],
  searchGem: ['搜索 21 系宝石 / 效果...', 'Search 21 gem families...'],
  unlockAllSlots: ['全解锁', 'Unlock All'],
  applyRunes: ['应用符文', 'Apply Runes'],
  searchRune: ['搜索符文名 / 效果...', 'Search runes...'],
  clearIncompatRunes: ['清理不兼容符文', 'Clear incompat. runes'],
  transformNote: ['替换物品模板（非幻化，属性与重量会变化）', 'Replace Item Template (replaces stats & weight; not transmog)'],
  secGodRoll: ['一键神装锻造', '1-Click God-Roll Forge'],
  forgeSub: ['将当前草稿词条以满级升华锻造至所选物品', 'Forges draft affixes (T10 / Exalt) onto selected item'],
  lblForgeLvl: ['等级', 'Lvl'],
  lblForgeRar: ['品质', 'Rarity'],
  lblForgeSlots: ['槽位', 'Slots'],
  lblForgeLinks: ['融合', 'Links'],
  btnForgeGodRoll: ['锻造所选装备为极品 (God-Roll)', 'Forge God-Roll onto Selected'],
  secPresets: ['配装预设模板', 'Build Presets'],
  presetSave: ['存当前物品', 'Save Current'],
  presetExport: ['导出 JSON', 'Export'],
  presetImport: ['导入 JSON', 'Import'],
  searchCatalog: ['搜索物品名 / 英文 / 子标签...', 'Search name / EN / tag...'],
  loadMore: ['加载更多', 'Load More'],
  qty: ['数量', 'Qty'],
  overrideLvl: ['指定等级', 'Override Lvl'],
  overrideRarity: ['品质', 'Rarity'],
  resetAffixes: ['替换清空词条', 'Clear affixes'],
  giveItem: ['刷入背包 (Grant)', 'Grant to Bag'],
  transformItem: ['替换物品模板（非幻化）', 'Replace Item Template'],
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
  secRadarCompass: ['空间雷达罗盘', 'Proximity Radar Compass'],
  scClosed: ['未开启', 'Closed'],
  scOpen: ['已开启', 'Open'],
  scReuse: ['复用/舵轮', 'Reusable'],
  scLocked: ['不可用', 'Locked'],
  secShortcuts: ['附近捷径列表', 'Nearby Shortcuts'],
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
  secUpdatesMain: ['软件与汉化更新', 'Software & ZH Updates'],
  secTrainerUpdate: ['修改器版本与更新', 'Trainer Updates'],
  secZhPatch: ['nrfw_zh 汉化包状态', 'nrfw_zh Patch Status'],
  secLanInfo: ['LAN 连接与安全', 'LAN Connection & Security'],
  secCaps: ['引擎能力与音效设置', 'Capabilities & Audio'],
  sfxHint: ['界面音效使用《恶意不息》官方采样与暗黑中世纪合成回退', 'Official NRFTW UI audio samples with dark-medieval synth fallback'],
  sfxToggleBtn: ['切换音效', 'Toggle Sound'],
  secCopyright: ['版权声明与原作者署名', 'Copyright & Attribution'],
  localVer: ['本地版本', 'Local Version'],
  remoteVer: ['最新版本', 'Latest Release'],
  gameDir: ['游戏目录', 'Game Directory'],
  updateState: ['状态', 'Status'],
  checkUpdates: ['立即检测更新', 'Check Updates'],
  quarkTrainer: ['夸克网盘下载', 'Quark Drive'],
  qqFile: ['QQ 闪传（汉化包 + 修改器）', 'QQ File (ZH + Trainer)'],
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
  exportLog,
  pinDialogTitle: ['输入访问 PIN', 'Enter Access PIN'],
  modeReadonly: ['只读（禁止所有写入）', 'Read-Only (Block all writes)'],
  modeRisk: ['风险（放宽写入限制 · 风险自负）', 'Risk (Fewer restrictions · At your own risk)'],
  modeDefault: ['恢复默认（自动检测）', 'Auto Detect (Default)'],
  riskConfirmTitle: ['启用风险模式？', 'Enable Risk Mode?'],
  riskConfirmDesc: [
    '风险模式会放宽联机或未确认会话的写入限制。在 37072 和 37081 中，F7 仍限本地单人王国。启用后可能导致联机不同步、回滚、掉线、崩溃或存档异常，风险由玩家自行承担。重启修改器后恢复默认。',
    'Risk Mode relaxes write restrictions in co-op or unverified sessions. On builds 37072 and 37081, F7 still requires a local solo realm. Risk Mode can cause desync, rollbacks, disconnects, crashes, or save corruption. You assume all risk. Restarting the trainer restores the default mode.',
  ],
  riskConfirmBtn: ['风险自负并启用', 'Assume Risk & Enable'],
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
  selectedBagRef: null,
  editorMode: 'spawn', // 'spawn' | 'affix' | 'gems' | 'runes' | 'forge'
  freeMode: false,
  forgeRules: null,
  spawnSearch: '',
  spawnCat: -1,
  spawnWeaponClass: -1,
  spawnCharClass: -1,
  spawnLimit: 120,
  selectedCatalogGuid: null,
  affixSearch: '',
  affixType: -1,
  affixLimit: 120,
  selectedCatalogAffixGuid: null,
  draftAffixes: [],
  draftFacet: null,
  selectedDraftAffixIdx: -1,
  draftGems: [],
  draftRunes: [],
  selectedRuneSlot: 0,
  pcGemSearch: '',
  pcRuneSearch: '',
  draftForBagRef: null,
  finleyOfferFilter: 'all', // 'all' | 'fixed' | 'rotating'
  finleyCountdownBaseSec: 0,
  finleyCountdownCapturedAt: 0,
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
  // World map viewport state
  mapZoom: 1.0,
  mapPanX: 0,
  mapPanY: 0,
  mapTrench: false,
  mapTrenchNeedsFrame: false,
  mapViewOverride: null, // null = auto, true = trench, false = surface
  lastHeroInTrench: false,
  mapFollowHero: true,
  mapAutoZoomed: false,
  mapDragging: false,
  mapDragStartX: 0,
  mapDragStartY: 0,
  mapDragMoved: false,
  mapLayers: { whispers: true, finley: true, plague: true, trail: true },
  mapPins: [], // hit-test list [{type, id, sx, sy, r, data}]
  mapHoveredPin: null,
  mapSelectedPin: null,
  heroTrail: [], // [{x, z}]
  poseTarget: { valid: false, x: 0, y: 0, z: 0, yaw: 0, hasYaw: false },
  poseSmooth: { valid: false, x: 0, y: 0, z: 0, yaw: 0, hasYaw: false },
  lastMoveSample: { valid: false, x: 0, z: 0 },
  barGhosts: {
    hp: { ratio: 0, timer: null },
    stamina: { ratio: 0, timer: null },
    focus: { ratio: 0, timer: null },
  },
  // Radar compass & Scheme A world mode state
  worldMode: 'finley', // 'finley' | 'shortcuts'
  radarShowMap: true,
  radarBlips: [], // [{sx, sy, r, key, label, sc}]
  radarHoveredKey: null,
  radarPinnedKey: null,
  // Command palette state
  cmdItems: [],
  cmdActiveIdx: 0,
  // Loadouts state
  selectedLoadoutId: '',
  pendingDeleteLoadoutId: '',
  pendingDeleteLoadoutTimer: null,
  loadoutBusy: false,
  lastLoadoutsListSig: '',
};

// Cached loaded HTMLImageElements for Canvas rendering
const mapImages = {
  isola: null,
  trench: null,
  bg: null,
  finleyPin: null,
  finleyPortraitPin: null,
  whisperSwirl: null,
  whisperOn: null,
  whisperOff: null,
  plague: null,
};

const whisperTintedCache = new Map();
const WHISPER_COLORS = {
  fastTravel: '#F6DF1E',
  activated: '#FAF8F2',
  locked: '#78726A',
};

function getTintedWhisperSprite(variant) {
  const img = mapImages.whisperSwirl;
  if (!img || !img.complete || img.naturalWidth <= 0) return null;
  if (whisperTintedCache.has(variant)) return whisperTintedCache.get(variant);
  const color = WHISPER_COLORS[variant] || WHISPER_COLORS.locked;
  const c = document.createElement('canvas');
  c.width = img.naturalWidth;
  c.height = img.naturalHeight;
  const cx = c.getContext('2d');
  if (!cx) return null;
  cx.drawImage(img, 0, 0);
  cx.globalCompositeOperation = 'multiply';
  cx.fillStyle = color;
  cx.fillRect(0, 0, c.width, c.height);
  cx.globalCompositeOperation = 'destination-in';
  cx.drawImage(img, 0, 0);
  cx.globalCompositeOperation = 'source-over';
  whisperTintedCache.set(variant, c);
  return c;
}

function getWhisperStateMap(snapshot) {
  const m = new Map();
  if (Array.isArray(snapshot?.whispers)) {
    for (const lw of snapshot.whispers) m.set(Number(lw.catalogIndex), lw);
  }
  return m;
}

function resolveNearestFastTravelWhisper(spot, snapshot) {
  const res = { whisper: null, live: null, distance: 0, fastTravelVerified: false, noneFastTravelUnlocked: false };
  if (!spot) return res;
  const wCat = Array.isArray(api.whisperCatalog?.whispers) ? api.whisperCatalog.whispers : [];
  if (!wCat.length) return res;
  const wLive = getWhisperStateMap(snapshot);
  let liveKnown = false;
  for (const lw of wLive.values()) {
    if (lw.unlockStateKnown) { liveKnown = true; break; }
  }
  if (!liveKnown) {
    if (spot.nearestWhisperId) {
      const fb = wCat.find((w) => Number(w.id) === Number(spot.nearestWhisperId));
      if (fb) {
        res.whisper = fb;
        res.live = wLive.get(Number(fb.catalogIndex)) || null;
        const bothSurf = !spot.isUnderground && !spot.isInterior && !fb.isUnderground && !fb.isInterior;
        const bothUg = spot.isUnderground && spot.isInterior && fb.isUnderground && fb.isInterior;
        if (bothSurf || bothUg) res.distance = Math.hypot(spot.x - fb.x, spot.z - fb.z);
      }
    }
    return res;
  }
  const isFT = (wp) => Boolean(wLive.get(Number(wp.catalogIndex))?.fastTravelUnlocked);
  const pickBest = (pred, ax, az) => {
    let best = null;
    let bestD = Infinity;
    for (const wp of wCat) {
      if (!isFT(wp) || !pred(wp)) continue;
      const d = Math.hypot(wp.x - ax, wp.z - az);
      if (d < bestD) { bestD = d; best = wp; }
    }
    return best ? { wp: best, d: bestD } : null;
  };
  const isSurfaceW = (wp) => !wp.isUnderground && !wp.isInterior && isOnSurfaceMap(wp.mapU, wp.mapV);
  if (spot.isUnderground && spot.isInterior) {
    const ug = pickBest((wp) => wp.isUnderground && wp.isInterior, spot.x, spot.z);
    if (ug) return { whisper: ug.wp, live: wLive.get(Number(ug.wp.catalogIndex)) || null, distance: ug.d, fastTravelVerified: true, noneFastTravelUnlocked: false };
    const sac = pickBest(isSurfaceW, 225.59, 150.72);
    if (sac) return { whisper: sac.wp, live: wLive.get(Number(sac.wp.catalogIndex)) || null, distance: 0, fastTravelVerified: true, noneFastTravelUnlocked: false };
  } else if (spot.isInterior && !spot.isUnderground) {
    const ent = spot.nearestWhisperId ? wCat.find((w) => Number(w.id) === Number(spot.nearestWhisperId)) : null;
    const ax = ent ? ent.x : spot.x;
    const az = ent ? ent.z : spot.z;
    const sf = pickBest(isSurfaceW, ax, az);
    if (sf) return { whisper: sf.wp, live: wLive.get(Number(sf.wp.catalogIndex)) || null, distance: 0, fastTravelVerified: true, noneFastTravelUnlocked: false };
  } else {
    const sf = pickBest(isSurfaceW, spot.x, spot.z);
    if (sf) return { whisper: sf.wp, live: wLive.get(Number(sf.wp.catalogIndex)) || null, distance: sf.d, fastTravelVerified: true, noneFastTravelUnlocked: false };
  }
  const any = pickBest(() => true, spot.x, spot.z);
  if (any) return { whisper: any.wp, live: wLive.get(Number(any.wp.catalogIndex)) || null, distance: 0, fastTravelVerified: true, noneFastTravelUnlocked: false };
  return { whisper: null, live: null, distance: 0, fastTravelVerified: true, noneFastTravelUnlocked: true };
}

function loadImageCached(key, url) {
  if (!url) return;
  if (mapImages[key] && mapImages[key].datasetSrc === url) return;
  const img = new Image();
  img.datasetSrc = url;
  img.crossOrigin = 'anonymous';
  img.src = url;
  img.onload = () => {
    mapImages[key] = img;
    if (key === 'whisperSwirl') whisperTintedCache.clear();
    if (state.activeTab === 'finley') drawIsolaMap(performance.now());
  };
  mapImages[key] = img;
}

function playSfx(kind, opts) {
  try {
    window.NrfwSfx?.play?.(kind, opts);
  } catch { /* ignore */ }
}

function syncSfxButton() {
  const btn = $('btnSfx');
  if (!btn) return;
  const on = window.NrfwSfx ? window.NrfwSfx.isEnabled() : true;
  const label = soundToggleLabel(on);
  btn.setAttribute('aria-pressed', on ? 'true' : 'false');
  btn.setAttribute('aria-label', label);
  btn.title = label;
}

let toastTimer = null;
function clearToast() {
  clearTimeout(toastTimer);
  toastTimer = null;
  const toastEl = $('toast');
  if (toastEl) {
    toastEl.hidden = true;
    toastEl.textContent = '';
  }
}

function showToast(message, ok = true, opts = {}) {
  const toastEl = $('toast');
  if (!toastEl || !message) return;
  toastEl.textContent = message;
  toastEl.className = `toast ${ok ? 'toast-ok' : 'toast-err'}`;
  toastEl.hidden = false;
  if (!opts.silentSfx) playSfx(ok ? 'success' : 'error', { haptic: false });
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => { toastEl.hidden = true; }, 3200);
}

// ---- Sprite Hydration ----
function resolveBestAsset(name) {
  return namedAssetUrl(name) || spriteUrl(name);
}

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

  const fp = $('finleyPortraitImg');
  if (fp) {
    fp.src = resolveBestAsset('FinleyPortrait');
    fp.onerror = () => { const fb = spriteUrl('FinleyPortrait'); if (fb && fp.src !== fb) fp.src = fb; };
  }
  const dp = $('danosPortraitImg');
  if (dp) {
    dp.src = resolveBestAsset('DanosPortrait');
    dp.onerror = () => { const fb = spriteUrl('DanosPortrait'); if (fb && dp.src !== fb) dp.src = fb; };
  }

  // Load Canvas sprites for World Map
  loadImageCached('isola', resolveBestAsset('MapIsolaSacra'));
  loadImageCached('trench', resolveBestAsset('MapBlackTrench'));
  loadImageCached('bg', resolveBestAsset('MapAtmosphereBackdrop'));
  loadImageCached('playerArrow', spriteUrl('MapPlayerArrow'));
  loadImageCached('finleyPin', spriteUrl('FinleyMapPin'));
  loadImageCached('finleyPortraitPin', spriteUrl('FinleyPortraitPin'));
  loadImageCached('whisperSwirl', spriteUrl('IconWhisperSwirl'));
  loadImageCached('whisperOn', spriteUrl('WhisperUnlockedIcon'));
  loadImageCached('whisperOff', spriteUrl('WhisperLockedIcon'));
  loadImageCached('plague', spriteUrl('PlagueZoneIcon'));
  const swirlUrl = spriteUrl('IconWhisperSwirl');
  if (swirlUrl) {
    for (const chip of document.querySelectorAll('.whisper-swirl-chip')) {
      chip.style.maskImage = `url("${swirlUrl}")`;
      chip.style.webkitMaskImage = `url("${swirlUrl}")`;
    }
  }

  renderBagCategoryBar();
  renderTimeAndWeatherChips();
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
  const ver = state.info?.version || state.snapshot?.version || '0.3.9';
  $('appSubtitle').textContent = t(`LAN Web Studio · v${ver}`, `LAN Web Studio · v${ver}`);
  $('btnLang').textContent = lang === 'en' ? '中文' : 'EN';
  syncSfxButton();
  $('freewareBanner').textContent = lang === 'en' ? FREEWARE_BANNER_EN : FREEWARE_BANNER_ZH;
  $('footerStamp').textContent = lang === 'en' ? FOOTER_STAMP_EN : FOOTER_STAMP_ZH;
  $('copyrightText').textContent = lang === 'en' ? UPDATES_COPYRIGHT_EN : UPDATES_COPYRIGHT_ZH;
  $('freewareText2').textContent = lang === 'en' ? FREEWARE_BANNER_EN : FREEWARE_BANNER_ZH;

  for (const node of document.querySelectorAll('[data-i18n]')) {
    const pair = I18N_DICT[node.dataset.i18n];
    if (pair) node.textContent = lang === 'en' ? pair[1] : pair[0];
  }
  for (const node of document.querySelectorAll('[data-i18n-placeholder]')) {
    const pair = I18N_DICT[node.dataset.i18nPlaceholder];
    if (pair) node.placeholder = lang === 'en' ? pair[1] : pair[0];
  }
  const cerimBtn = $('btnCerimUnlockAll');
  if (cerimBtn) cerimBtn.title = lang === 'en' ? I18N_DICT.cerimUnlockAllHint[1] : I18N_DICT.cerimUnlockAllHint[0];
  const cleanseBtn = $('btnCleansePestilence');
  if (cleanseBtn) cleanseBtn.title = lang === 'en' ? I18N_DICT.cleansePestilenceHint[1] : I18N_DICT.cleansePestilenceHint[0];

  for (const id of ['linkGithub', 'linkGithub2']) { const a = $(id); if (a) a.href = GITHUB_URL; }
  for (const id of ['linkQuarkTrainer', 'linkQuark2']) { const a = $(id); if (a) a.href = QUARK_TRAINER_URL; }
  const qzh = $('linkQuarkZh'); if (qzh) qzh.href = QUARK_ZH_URL;
  const pinSuffix = api.getPin() ? `?pin=${encodeURIComponent(api.getPin())}` : '';
  for (const id of ['linkForgeTop', 'linkForgeTab3']) { const a = $(id); if (a) a.href = `/forge${pinSuffix}`; }

  populateSelectOptions();
  renderBagCategoryBar();
  renderQolToggles();
  renderTimeAndWeatherChips();
  renderFinleySpotOptions();
  syncPcMapChrome();
  renderAll();
}

function populateSelectOptions() {
  const rebuild = (id, items, fallbackVal) => {
    const sel = $(id);
    if (!sel) return;
    const prev = sel.value || fallbackVal;
    clearEl(sel);
    for (const [val, lbl] of items) sel.appendChild(el('option', { value: String(val), textContent: lbl }));
    sel.value = prev;
  };

  rebuild('selectSpawnCat', [[-1, t('全部分类', 'All Types')], ...Array.from({ length: 16 }, (_, c) => [c, itemCatName(c)])], '-1');
  rebuild('selectSpawnRarity', Array.from({ length: 4 }, (_, r) => [r, rarityName(r)]), '0');
  rebuild('selectForgeRar', Array.from({ length: 4 }, (_, r) => [r, rarityName(r)]), '2');
  rebuild('selectAffixType', [[-1, t('全部类型', 'All Types')], ...Array.from({ length: 7 }, (_, i) => [i, affixTypeName(i)])], '-1');
  rebuild('selectScType', [
    [0, t('全部类型', 'All Types')],
    [1, t('梯子/绳索', 'Ladders/Ropes')],
    [2, t('吊桥', 'Drawbridges')],
    [3, t('捷径门/钥匙门', 'Doors/Gates')],
    [4, t('拉杆/活板门', 'Levers/Trapdoors')],
    [5, t('转动舵轮', 'Push-Cogs')],
  ], '0');
  rebuild('selectScRadius', [
    ['5', t('半径 5m', '5m Radius')],
    ['20', t('半径 20m', '20m Radius')],
    ['50', t('半径 50m', '50m Radius')],
    ['100', t('半径 100m', '100m Radius')],
    ['0', t('全图已加载', 'All Loaded')],
  ], '50');
  rebuild('selectItemRarity', Array.from({ length: 4 }, (_, r) => [r, rarityName(r)]), '0');
}

// ---- Helper lookups ----
function itemDisplayName(item) {
  if (!item) return t('未知物品', 'Unknown Item');
  return getLang() === 'en' ? (item.nameEn || item.nameZh || item.guid) : (item.nameZh || item.nameEn || item.guid);
}
function affixDisplayName(af) {
  if (!af) return t('未知词条', 'Unknown Affix');
  return getLang() === 'en' ? (af.nameEn || af.nameZh || af.internalName || af.guid) : (af.nameZh || af.nameEn || af.internalName || af.guid);
}
function classDisplayName(cls) {
  if (!cls) return '—';
  return getLang() === 'en' ? (cls.nameEn || cls.nameZh) : (cls.nameZh || cls.nameEn);
}
function classFactionName(cls) {
  if (!cls) return '';
  return getLang() === 'en' ? (cls.factionEn || cls.factionZh) : (cls.factionZh || cls.factionEn);
}
function bagRefKey(bi) { return bi ? `${bi.refIndex}:${bi.refVersion}` : ''; }
function getSelectedBagItem() {
  const bag = state.snapshot?.bagItems;
  if (!Array.isArray(bag) || !state.selectedBagRef) return null;
  return bag.find((bi) => bagRefKey(bi) === state.selectedBagRef) || null;
}

// ---- Connection Pill ----
function syncAccessModeMenuState(s) {
  const mode = s?.accessMode || (s?.riskModeActive ? 'risk' : s?.readOnlyForced ? 'readonly' : 'default');
  const isDefaultReadOnlyWorld = mode === 'default' && !!(s?.inWorld && !s?.writeAllowed);
  const checkReadonly = mode === 'readonly' || isDefaultReadOnlyWorld;
  const checkRisk = mode === 'risk' || !!s?.riskModeActive;
  const showDefault = mode !== 'default' || !isDefaultReadOnlyWorld;

  const btnRo = $('menuModeReadonly');
  const btnRisk = $('menuModeRisk');
  const btnDef = $('menuModeDefault');
  const sep = $('menuModeSep');
  if (btnRo) btnRo.setAttribute('aria-checked', checkReadonly ? 'true' : 'false');
  if (btnRisk) btnRisk.setAttribute('aria-checked', checkRisk ? 'true' : 'false');
  if (btnDef) {
    btnDef.hidden = !showDefault;
    btnDef.setAttribute('aria-checked', mode === 'default' ? 'true' : 'false');
  }
  if (sep) sep.hidden = !showDefault;
}

function renderConnectionPill() {
  const pill = $('connPill');
  const label = $('connLabel');
  const meta = $('connMeta');
  const demoBadge = $('demoModeBadge');
  const s = state.snapshot;
  const cs = api.connectionState;

  if (demoBadge) {
    demoBadge.hidden = !(s?.demoMode || state.info?.demoMode);
  }

  syncAccessModeMenuState(s);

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
  if (s.riskModeActive) {
    pill.classList.add('conn-risk');
  } else if (s.readOnlyForced) {
    pill.classList.add('conn-readonly');
  }
  if (s.connected && s.inWorld) {
    if (s.riskModeActive) {
      label.textContent = s.demoMode ? t('[演示] 风险模式', '[DEMO] Risk Mode') : t('风险模式', 'Risk Mode');
    } else if (s.readOnlyForced) {
      label.textContent = s.demoMode ? t('[演示] 只读模式', '[DEMO] Read-Only') : t('只读模式', 'Read-Only');
    } else {
      pill.classList.add(s.demoMode || s.writeAllowed || s.coopAvailable ? 'conn-online' : 'conn-waiting');
      label.textContent = s.demoMode
        ? t('演示模式', 'Demo Live')
        : s.coopAvailable
          ? t('实验性联机', 'Experimental co-op') + ' · P' + s.localPlayer
          : s.writeAllowed ? t('单人', 'Solo') : t('只读', 'Read only');
    }
    if (!s.demoMode && !s.writeAllowed && !s.readOnlyForced && s.statusMessage) tags.unshift(s.statusMessage);
    if (s.coopAvailable && !s.riskModeActive && !s.readOnlyForced) tags.unshift(s.rosterPending ? t('成员变化中', 'Updating roster') : s.playerCount + t(' 人', ' active'));
    else if (s.pid) tags.unshift(`PID ${s.pid}`);
    if (s.hasVerifiedFrame && s.hasPredictedFrame) tags.push('V+P');
    else if (s.hasVerifiedFrame) tags.push('V');
  } else if (s.connected) {
    if (!s.riskModeActive && !s.readOnlyForced) pill.classList.add('conn-waiting');
    label.textContent = t('等待进入世界', 'Waiting World');
    if (s.riskModeActive) tags.unshift(t('风险', 'Risk'));
    else if (s.readOnlyForced) tags.unshift(t('只读', 'Read-Only'));
    if (s.pid) tags.unshift(`PID ${s.pid}`);
  } else {
    if (!s.riskModeActive && !s.readOnlyForced) pill.classList.add('conn-waiting');
    label.textContent = t('等待游戏启动', 'Waiting Game');
    if (s.riskModeActive) tags.unshift(t('风险', 'Risk'));
    else if (s.readOnlyForced) tags.unshift(t('只读', 'Read-Only'));
  }
  meta.textContent = tags.join(' · ');

  const lanBadge = $('lanTransportBadge');
  if (lanBadge) {
    lanBadge.textContent = cs === 'sse' ? 'SSE Live' : cs === 'polling' ? 'Polling 1s' : cs.toUpperCase();
    lanBadge.className = `badge ${cs === 'sse' ? 'badge-green' : cs === 'polling' ? 'badge-amber' : 'badge-red'}`;
  }
}

// ---- Tab Switching (4 Merged Tabs + Scheme A World/Shortcuts Link) ----
const TAB_KEYS = ['core', 'finley', 'items', 'updates'];
function setWorldMode(mode, { silent } = {}) {
  const next = mode === 'shortcuts' ? 'shortcuts' : 'finley';
  state.worldMode = next;
  const isSc = next === 'shortcuts';
  const bFin = $('btnWorldModeFinley');
  const bSc = $('btnWorldModeShortcuts');
  if (bFin) { bFin.classList.toggle('is-active', !isSc); bFin.setAttribute('aria-pressed', String(!isSc)); }
  if (bSc) { bSc.classList.toggle('is-active', isSc); bSc.setAttribute('aria-pressed', String(isSc)); }
  if ($('worldLeftFinley')) $('worldLeftFinley').hidden = isSc;
  if ($('worldLeftShortcuts')) $('worldLeftShortcuts').hidden = !isSc;
  if ($('worldRightMap')) $('worldRightMap').hidden = isSc;
  if ($('worldRightRadar')) $('worldRightRadar').hidden = !isSc;
  api.setShortcutsViewActive(state.activeTab === 'finley' && isSc);
  if (state.activeTab === 'finley') {
    renderFinleyAndWorld();
    if (isSc) {
      renderShortcuts();
      drawRadarCompass(performance.now());
    } else {
      ensureFinleyAndWhisperCatalogs();
      if (state.snapshot) updatePcPoseTarget(state.snapshot);
      resizeIsolaCanvas();
      if (state.mapFollowHero) stepPcMapFollow(1);
    }
    ensureAnimLoop();
  }
  if (!silent) playSfx('tap');
}

function switchTab(tabKey, { skipFocus, silent } = {}) {
  if (tabKey === 'shortcuts') {
    state.worldMode = 'shortcuts';
    tabKey = 'finley';
  }
  if (!TAB_KEYS.includes(tabKey)) return;
  const changed = state.activeTab !== tabKey;
  state.activeTab = tabKey;
  const mapping = {
    core: ['tabBtnCore', 'panelCore'],
    finley: ['tabBtnFinley', 'panelFinley'],
    items: ['tabBtnItems', 'panelItems'],
    updates: ['tabBtnUpdates', 'panelUpdates'],
  };
  for (const [key, [btnId, panelId]] of Object.entries(mapping)) {
    const active = key === tabKey;
    const btn = $(btnId);
    const panel = $(panelId);
    if (!btn || !panel) continue;
    btn.setAttribute('aria-selected', active ? 'true' : 'false');
    btn.tabIndex = active ? 0 : -1;
    if (active) {
      panel.removeAttribute('hidden');
      if (!skipFocus) btn.scrollIntoView({ block: 'nearest', inline: 'nearest' });
    } else {
      panel.setAttribute('hidden', 'until-found');
    }
  }
  if (tabKey === 'finley') {
    setWorldMode(state.worldMode, { silent: true });
  } else {
    api.setShortcutsViewActive(false);
  }
  if (tabKey === 'updates') refreshUpdaterInfo();
  if (tabKey === 'items' && state.editorMode === 'forge') {
    refreshPresets();
  }
  if (!silent) playSfx(changed ? 'tab' : 'tap');
}

// ---- Shared Animation Loop (Runs ONLY while Finley Map or Radar Compass is visible!) ----
let animRafId = 0;
let animLastTs = 0;
function ensureAnimLoop() {
  if (animRafId) return;
  animLastTs = performance.now();
  const tick = (now) => {
    const needMap = state.activeTab === 'finley' && state.worldMode === 'finley';
    const needRadar = state.activeTab === 'finley' && state.worldMode === 'shortcuts';
    if (!needMap && !needRadar) {
      animRafId = 0;
      animLastTs = 0;
      return;
    }
    const dt = animLastTs ? Math.min(Math.max((now - animLastTs) / 1000, 0.001), 0.1) : 0.016;
    animLastTs = now;
    if (needMap) {
      stepPcPoseSmooth(dt);
      stepPcMapFollow(dt);
      drawIsolaMap(now);
    }
    if (needRadar) drawRadarCompass(now);
    animRafId = requestAnimationFrame(tick);
  };
  animRafId = requestAnimationFrame(tick);
}

// ---- TAB 1: Vitals (with Trailing Ghost Bars), Combat Telemetry & QoL ----
function setVitalBar(key, fillId, ghostId, textId, cur, max) {
  const c = Math.max(0, Number(cur) || 0);
  const m = Math.max(0, Number(max) || 0);
  const ratio = m > 0 ? clamp(c / m, 0, 1) : 0;
  const pct = `${(ratio * 100).toFixed(2)}%`;
  const fill = $(fillId);
  if (fill) fill.style.width = pct;
  const ghost = $(ghostId);
  const gState = state.barGhosts?.[key];
  if (ghost && gState) {
    if (ratio < gState.ratio - 0.005) {
      clearTimeout(gState.timer);
      const targetPct = pct;
      gState.timer = setTimeout(() => { ghost.style.width = targetPct; }, 260);
    } else {
      clearTimeout(gState.timer);
      ghost.style.width = pct;
    }
    gState.ratio = ratio;
  } else if (ghost) {
    ghost.style.width = pct;
  }
  const txt = $(textId);
  if (txt) txt.textContent = `${Math.round(c)} / ${Math.round(m)}`;
}

function describeAttachDiagnostics(s) {
  if (!s) return null;
  const code = Number(s.attachError);
  const win32 = Number(s.lastAttachWin32Error) || 0;
  const detail = typeof s.attachDiagnosticDetail === 'string' ? s.attachDiagnosticDetail.trim() : '';
  const hasCode = Number.isFinite(code) && code > 0;
  if (!hasCode && !detail && !win32) return null;
  if (s.connected && s.inWorld && (!hasCode || code === 0)) return null;
  if (code === 1 && !detail && !win32) return null;
  const labels = {
    1: t('未找到游戏进程', 'Game process not found'),
    2: t('进程快照枚举失败', 'Process snapshot failed'),
    3: t('进程访问被拒绝 (请以管理员运行修改器)', 'OpenProcess access denied (run trainer as Admin)'),
    4: t('无法打开游戏进程', 'OpenProcess failed'),
    5: t('进程句柄权限不足或被拦截', 'Process handle restricted'),
    6: t('未找到游戏核心模块 (GameAssembly)', 'Game module not found'),
    7: t('运行时符号解析失败', 'Runtime resolve failed'),
    8: t('已附加进程，等待进入游戏世界', 'Attached, waiting to enter world'),
  };
  const parts = [];
  if (detail) parts.push(detail);
  else if (labels[code]) parts.push(labels[code]);
  if (win32 > 0) parts.push(`Win32=${win32}`);
  if (!parts.length) return null;
  return { text: parts.join(' · '), isError: code >= 2 && code <= 7 || win32 > 0 };
}

function renderUpgradeControl() {
  const btn = $('btnFreeUpgrades');
  if (!btn) return;
  const control = api.freeUpgradesControl;
  btn.disabled = !control.available;
  btn.setAttribute('aria-pressed', String(control.on));
  const label = btn.querySelector('.hint');
  if (label && label.textContent !== control.hint) label.textContent = control.hint;
}

function renderQolToggles() {
  const grid = $('qolTogglesGrid');
  if (!grid) return;
  const s = state.snapshot;
  const qol = s?.qol || {};
  const isSolo = canEditRealm(s);
  const soloBadge = $('soloRealmBadge');
  if (soloBadge) {
    soloBadge.textContent = !s?.inWorld ? '—'
      : s.riskModeActive ? t('风险模式', 'Risk mode')
      : s.coopAvailable ? t('F7 和扩展仅限单人', 'F7 and extras require solo')
      : isSolo ? t('单人离线王国', 'Solo Offline') : t('世界只读', 'World read only');
    soloBadge.className = `badge ${s?.inWorld ? (isSolo ? 'badge-green' : 'badge-amber') : 'badge-muted'}`;
  }

  // A 150 ms vitals update must not replace the button between press and release.
  if (grid.lang !== getLang()) {
    clearEl(grid);
    grid.lang = getLang();
  }
  for (const def of QOL_TOGGLE_DEFS) {
    const on = Boolean(qol[def.key] ?? s?.toggles?.[def.key]);
    const disabled = !isSolo || !s?.writeAllowed || (!on && !qol[def.availKey]);
    const existing = grid.querySelector(`[data-qol="${def.key}"]`);
    if (existing) {
      existing.disabled = disabled;
      existing.setAttribute('aria-pressed', String(on));
      continue;
    }
    const btn = el('button', {
      type: 'button',
      dataset: { qol: def.key },
      className: `toggle-tile${def.danger ? ' is-danger' : ''}`,
      'aria-pressed': on ? 'true' : 'false',
      disabled,
      title: getLang() === 'en' ? def.hintEn : def.hintZh,
      onclick: () => {
        const next = btn.getAttribute('aria-pressed') !== 'true';
        playSfx(next ? 'toggleOn' : 'toggleOff');
        api.setQol({ [def.key]: next }).catch(() => {});
      },
    }, [
      el('span', { className: 'toggle-text' }, [
        getLang() === 'en' ? def.labelEn : def.labelZh,
        el('span', { className: 'hint', textContent: getLang() === 'en' ? def.hintEn : def.hintZh }),
      ]),
      el('span', { className: 'switch-track' }, el('span', { className: 'switch-knob' })),
    ]);
    grid.appendChild(btn);
  }

  // Speed multiplier row
  const spdBtn = $('btnSpeedToggle');
  const spdRange = $('rangeSpeedMult');
  const spdVal = $('valSpeedMult');
  if (spdBtn) {
    const spdOn = Boolean(qol.speedMultEnabled);
    spdBtn.setAttribute('aria-pressed', spdOn ? 'true' : 'false');
    spdBtn.disabled = !isSolo || (!spdOn && !qol.speedMultAvailable);
  }
  if (spdRange) spdRange.disabled = !isSolo || !qol.speedMultAvailable;
  if (spdRange && !state.dirtyInputs.has('rangeSpeedMult') && Number.isFinite(qol.speedMultiplier)) {
    const m = clamp(qol.speedMultiplier, 1.0, 2.5);
    spdRange.value = m.toFixed(1);
    if (spdVal) spdVal.textContent = `${m.toFixed(1)}×`;
  }

  // Parry window multiplier row
  const parryRange = $('rangeParryMult');
  const parryInput = $('inputParryMult');
  const parryAvail = isSolo && Boolean(qol.parryWindowAvailable);
  if (parryRange) parryRange.disabled = !parryAvail;
  if (parryInput) parryInput.disabled = !parryAvail;
  if (Number.isFinite(qol.parryWindowMultiplier)) {
    const pm = clamp(qol.parryWindowMultiplier, 1.0, 3.0);
    if (parryRange && !state.dirtyInputs.has('rangeParryMult') && document.activeElement !== parryRange) {
      parryRange.value = pm.toFixed(2);
    }
    if (parryInput && !state.dirtyInputs.has('inputParryMult') && document.activeElement !== parryInput) {
      parryInput.value = pm.toFixed(2);
    }
  }

  // Gather Drop (realm), XP Gain (personal), and Class Insight (personal) multipliers
  rateControls.update(s, isSolo);
}

function renderCombatTelemetry() {
  const s = state.snapshot;
  const c = s?.combat || {};
  const zone = s?.heroPosValid
    ? ((getLang() === 'en' ? (c.activeZoneEn || s.heroZoneEn) : (c.activeZoneZh || s.heroZoneZh)) || '—')
    : '—';
  const zp = $('coreZonePill');
  if (zp) zp.textContent = zone;
  const tb = $('tmTickBadge');
  if (tb) tb.textContent = `Tick ${c.simTick || s?.world?.simTick || '—'}`;

  const fmt = (v, suffix = '', digits = 1) => Number.isFinite(Number(v)) ? `${Number(v).toFixed(digits)}${suffix}` : '—';
  $('tmArmor').textContent = c.available ? fmt(c.armor, '', 0) : '—';
  $('tmDmgRed').textContent = c.available ? `${t('减伤', 'DR')} ${fmt(Number(c.damageReduction) || 0, '%', 1)}` : '—';

  const poiseMax = Number(c.maxPoise) || 0;
  const poiseCur = Number(c.poise) || 0;
  $('tmPoise').textContent = c.available && poiseMax > 0 ? `${poiseCur.toFixed(0)} / ${poiseMax.toFixed(0)}` : '—';
  $('tmPoiseFill').style.width = poiseMax > 0 ? `${clamp((poiseCur / poiseMax) * 100, 0, 100)}%` : '0%';

  const loadMax = Number(c.maxEquipLoad) || 0;
  const loadCur = Number(c.equipLoad) || 0;
  const loadPct = c.equipLoadRatio > 0 ? clamp(c.equipLoadRatio * 100, 0, 120) : (loadMax > 0 ? clamp((loadCur / loadMax) * 100, 0, 120) : 0);
  $('tmLoad').textContent = c.available && loadMax > 0 ? `${loadCur.toFixed(1)} / ${loadMax.toFixed(1)}` : '—';
  $('tmLoadFill').style.width = `${clamp(loadPct, 0, 100)}%`;

  const wc = weightClassInfo(c.weightClassValid ? c.weightClass : -1);
  const wb = $('tmWeightBadge');
  if (wb) {
    wb.textContent = c.weightClassValid ? (getLang() === 'en' ? wc.labelEn : wc.labelZh) : '—';
    wb.className = `badge ${c.weightClassValid ? wc.cls : 'badge-muted'}`;
  }

  $('tmCrit').textContent = c.available ? fmt(c.critChancePct, '%', 1) : '—';
  $('tmCritMult').textContent = c.available ? `${t('暴伤', 'DMG')} ×${fmt(c.critMultiplier, '', 2)}` : '—';
  $('tmAtkSpd').textContent = c.available ? `×${fmt(c.attackSpeed, '', 2)}` : '—';
  $('tmMoveSpd').textContent = c.available ? `${t('移速', 'Move')} ${fmt(c.moveSpeed, '', 1)} (${fmt(c.moveSpeedMult, '×', 2)})` : '—';
  $('tmDamage').textContent = c.available ? fmt(c.damage, '', 0) : '—';
  $('tmBonus').textContent = c.available ? `EXP ×${fmt(c.expMult, '', 2)} · Drop +${fmt(Number(c.itemDropBonus) || 0, '%', 0)}` : '—';

  $('resPhys').textContent = c.available ? fmt(c.physicalArmor, '', 0) : '—';
  $('resFire').textContent = c.available ? fmt(c.fireArmor, '', 0) : '—';
  $('resIce').textContent = c.available ? fmt(c.iceArmor, '', 0) : '—';
  $('resLight').textContent = c.available ? fmt(c.lightningArmor, '', 0) : '—';
  $('resPlague').textContent = c.available ? fmt(c.plagueArmor, '', 0) : '—';
  $('tmRealmDiff').textContent = c.available ? `${c.realmDifficulty ?? '—'}` : '—';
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
    } else diagEl.hidden = true;
  }

  setVitalBar('hp', 'barHpFill', 'barHpGhost', 'valHp', s.hp, s.maxHp);
  setVitalBar('stamina', 'barStaminaFill', 'barStaminaGhost', 'valStamina', s.stamina, s.maxStamina);
  setVitalBar('focus', 'barFocusFill', 'barFocusGhost', 'valFocus', s.focus, s.maxFocus);

  const fb = $('frameBadge');
  if (fb) {
    if (s.hasVerifiedFrame && s.hasPredictedFrame) { fb.textContent = frameLabel(s, 'V+P'); fb.className = s.rosterPending ? 'badge badge-amber' : 'badge badge-green'; }
    else if (s.hasVerifiedFrame) { fb.textContent = 'Verified'; fb.className = 'badge badge-amber'; }
    else { fb.textContent = s.inWorld ? 'No Frame' : t('未入世界', 'Not In World'); fb.className = 'badge badge-muted'; }
  }

  const toggles = s.toggles || {};
  const hint = document.querySelector('[data-i18n="secToggles"]');
  if (hint) hint.textContent = s.pendingToggleMask ? t('… 待本机确认，可再次点击取消', '… Pending locally. Click to cancel.')
    : s.coopAvailable && s.writeAllowed ? t('F1–F6 仅本人，可能回滚或不同步', 'F1–F6 self only · Rollback or desync possible')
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

  renderQolToggles();
  renderCombatTelemetry();
  renderLoadouts();

  if (s.lastActionSeq && s.lastActionSeq !== state.lastActionSeq) {
    state.lastActionSeq = s.lastActionSeq;
    if (s.lastActionMessage) {
      $('lastActionStatus').textContent = s.lastActionMessage;
      showToast(s.lastActionMessage, s.lastActionSuccess !== false);
    }
  }
  if (!state.dirtyInputs.has('inputLevel') && Number.isFinite(s.level) && s.level > 0) $('inputLevel').value = String(s.level);
  if (!state.dirtyInputs.has('inputCerim') && s.hasCerimCore && Number.isFinite(s.cerimCoreCurrency)) $('inputCerim').value = String(s.cerimCoreCurrency);
  $('valExp').textContent = `EXP: ${s.experience ?? '0'}`;
}

function findInsight(classId) {
  const arr = state.snapshot?.classInsights;
  return Array.isArray(arr) ? arr.find((e) => Number(e.classId) === Number(classId)) || null : null;
}

function renderClasses() {
  const s = state.snapshot;
  const activeId = Number(s?.activeClassId) || 0;
  const activeCls = api.classesById.get(activeId);
  const activeIns = findInsight(activeId);

  const activeIcon = $('activeClassIcon');
  const activeIconUrl = classIconUrl(activeId, activeCls?.icon);
  if (activeIconUrl) { activeIcon.src = activeIconUrl; activeIcon.hidden = false; }
  else activeIcon.hidden = true;

  $('activeClassName').textContent = activeCls
    ? `${classDisplayName(activeCls)} (${classFactionName(activeCls)})`
    : activeId === 42 ? t('塞利姆 (42)', 'Cerim (42)') : `ID ${activeId}`;
  $('activeClassPts').textContent = activeIns ? `${activeIns.currentPoints} / ${activeIns.totalPoints}` : '—';

  const listEl = $('classList');
  if (!api.classes.length) {
    clearEl(listEl);
    listEl.appendChild(el('div', { className: 'hint', textContent: t('正在加载职业列表...', 'Loading classes...') }));
    return;
  }

  const frag = document.createDocumentFragment();
  for (const cls of api.classes) {
    const ins = findInsight(cls.classId);
    const pts = ins ? ins.currentPoints : 0;
    const discovered = ins ? Boolean(ins.discovered) : false;
    const isSel = Number(cls.classId) === Number(state.selectedClassId);
    const isAct = Number(cls.classId) === activeId;
    const iconUrl = classIconUrl(cls.classId, cls.icon);

    frag.appendChild(el('button', {
      type: 'button',
      className: 'class-row',
      role: 'option',
      'aria-selected': isSel ? 'true' : 'false',
      onclick: () => {
        state.selectedClassId = cls.classId;
        state.dirtyInputs.delete('inputClassInsight');
        $('inputClassInsight').value = String(pts);
        renderClasses();
      },
    }, [
      iconUrl ? el('img', { className: 'class-crest-sm', src: iconUrl, alt: '', loading: 'lazy' }) : el('span', { className: 'class-crest-sm' }),
      el('div', { className: 'class-row-info' }, [
        el('span', { className: 'class-row-name' }, [isAct ? svgIcon('star', 'ui-svg ui-svg-sm') : null, isAct ? ' ' : null, classDisplayName(cls)]),
        el('span', { className: 'class-row-sub', textContent: classFactionName(cls) }),
      ]),
      el('span', { className: `class-row-pts${discovered ? '' : ' undiscovered'}`, textContent: discovered ? String(pts) : t('未解锁', 'Locked') }),
    ]));
  }
  clearEl(listEl);
  listEl.appendChild(frag);
  const selCls = api.classesById.get(Number(state.selectedClassId));
  $('selectedClassLabel').textContent = selCls ? `${classDisplayName(selCls)} (#${selCls.classId})` : `#${state.selectedClassId}`;
}

// ---- TAB 2: FINLEY COMMAND CENTER, ISOLA SACRA MAP & WORLD STUDIO ----
async function ensureFinleyAndWhisperCatalogs() {
  const tasks = [];
  if (!api.finleyCatalog) tasks.push(api.getFinleyCatalog().catch(() => null));
  if (!api.whisperCatalog) tasks.push(api.getWhisperCatalog().catch(() => null));
  if (!tasks.length) return;
  await Promise.all(tasks);
  renderFinleySpotOptions();
  renderFinleyAndWorld();
}

function renderFinleySpotOptions() {
  const sel = $('selectFinleySpot');
  if (!sel) return;
  const spots = Array.isArray(api.finleyCatalog?.spots) ? api.finleyCatalog.spots : [];
  const roaming = spots.filter((sp) => sp.kind === 'roaming');
  const prev = sel.value;
  clearEl(sel);
  for (const sp of roaming) {
    const nm = getLang() === 'en' ? (sp.nameEn || sp.nameZh) : (sp.nameZh || sp.nameEn);
    const rg = getLang() === 'en' ? (sp.regionEn || sp.regionZh) : (sp.regionZh || sp.regionEn);
    sel.appendChild(el('option', { value: String(sp.index), textContent: `${nm} · ${rg}` }));
  }
  if (prev) sel.value = prev;
  else if (state.snapshot?.finley?.activeSpotIndex >= 0) sel.value = String(state.snapshot.finley.activeSpotIndex);
}

function getLiveFinleyRemainingSec() {
  const f = state.snapshot?.finley;
  if (state.finleyCountdownCapturedAt > 0) {
    const elapsed = (Date.now() - state.finleyCountdownCapturedAt) / 1000;
    return Math.max(0, state.finleyCountdownBaseSec - elapsed);
  }
  if (Number.isFinite(f?.dailyResetSecondsRemaining) && f.dailyResetSecondsRemaining > 0) {
    return f.dailyResetSecondsRemaining;
  }
  // Fallback local countdown to 07:00
  const now = new Date();
  const next = new Date(now);
  next.setHours(7, 0, 0, 0);
  if (next <= now) next.setDate(next.getDate() + 1);
  return Math.max(0, Math.floor((next - now) / 1000));
}

function updateFinleyCountdownVisual() {
  const arc = $('finleyCountdownArc');
  const txt = $('finleyCountdownText');
  if (!arc || !txt) return;
  const rem = getLiveFinleyRemainingSec();
  txt.textContent = formatCountdown(rem);
  const circ = 2 * Math.PI * 56; // 351.86
  const frac = clamp(rem / 86400, 0, 1);
  arc.style.strokeDashoffset = String(circ * (1 - frac));
  arc.classList.toggle('is-urgent', rem < 60);
}

function renderTimeAndWeatherChips() {
  const timeWrap = $('timePresetChips');
  if (timeWrap) {
    const frag = document.createDocumentFragment();
    for (const tp of TIME_PRESETS) {
      const ico = spriteUrl(tp.sprite);
      frag.appendChild(el('button', {
        type: 'button',
        className: 'time-chip',
        dataset: { preset: tp.id },
        'aria-pressed': 'false',
        onclick: () => {
          playSfx('tap');
          api.setWorldTime({ preset: tp.id }).catch(() => {});
        },
      }, [
        ico ? el('img', { src: ico, alt: '' }) : null,
        getLang() === 'en' ? tp.labelEn : tp.labelZh,
      ]));
    }
    clearEl(timeWrap);
    timeWrap.appendChild(frag);
  }

  const wWrap = $('weatherPresetChips');
  if (wWrap) {
    const frag = document.createDocumentFragment();
    for (const wp of WEATHER_PRESETS) {
      frag.appendChild(el('button', {
        type: 'button',
        className: 'weather-chip',
        dataset: { wpreset: String(wp.id) },
        disabled: !canSetWeatherPreset(state.snapshot, wp.id),
        'aria-pressed': 'false',
        onclick: () => {
          if (!canSetWeatherPreset(state.snapshot, wp.id)) return;
          playSfx('tap');
          api.setWorldWeather({ preset: wp.id }).catch(() => {});
        },
      }, getLang() === 'en' ? wp.labelEn : wp.labelZh));
    }
    clearEl(wWrap);
    wWrap.appendChild(frag);
  }
}

function isCurrentFinleySpot(snapshot, spot) {
  const f = snapshot?.finley;
  return snapshot?.inWorld && f?.liveStateResolved &&
    ((f.state === 1 && spot.kind === 'trapped') ||
     (f.state === 2 && spot.kind === 'roaming' && spot.index === f.activeSpotIndex));
}

function renderFinleyAndWorld() {
  const s = state.snapshot;
  const f = s?.finley || {};
  const catSpots = Array.isArray(api.finleyCatalog?.spots) ? api.finleyCatalog.spots : [];
  const activeSpot = catSpots.find((sp) => isCurrentFinleySpot(s, sp));

  const stInfo = finleyStateLabel(f.state);
  const stBadge = $('finleyStateBadge');
  if (stBadge) {
    stBadge.textContent = getLang() === 'en' ? stInfo.en : stInfo.zh;
    stBadge.className = `badge ${stInfo.cls}`;
  }

  $('finleySpotName').textContent = activeSpot
    ? (getLang() === 'en' ? activeSpot.nameEn : activeSpot.nameZh)
    : (f.activeSpotIndex >= 0 ? `Spot #${f.activeSpotIndex}` : t('未检测到点位', 'No Active Spot'));
  $('finleySpotRegion').textContent = activeSpot
    ? (getLang() === 'en' ? activeSpot.regionEn : activeSpot.regionZh)
    : (getLang() === 'en' ? (f.statusNoteEn || 'Waiting for world data…') : (f.statusNoteZh || '等待游戏世界数据…'));
  $('finleyLandmarkTip').textContent = activeSpot
    ? (getLang() === 'en' ? (activeSpot.landmarkTipEn || '') : (activeSpot.landmarkTipZh || ''))
    : '';

  const distVal = Number(f.distanceToHero ?? f.distance);
  const bearing = compassBearing(f.dx, f.dz);
  $('finleyDistPill').textContent = Number.isFinite(distVal) && distVal > 0
    ? `${bearing.arrow} ${distVal.toFixed(0)}m · ${bearing.label}`
    : '—';
  $('finleyClockSource').textContent = f.timerIsLocalClock
    ? t('本地 07:00 推算', 'Local 07:00 est.')
    : t('王国时钟 07:00', 'Realm reset 07:00');

  // Nearest fast-travel Whisper pill
  const nwPill = $('finleyNearestWhisperPill');
  const nwText = $('finleyNearestWhisperText');
  if (nwPill && nwText) {
    const nwDot = nwPill.querySelector('.whisper-swirl-chip');
    const swirlUrl = spriteUrl('IconWhisperSwirl');
    if (nwDot && swirlUrl) {
      nwDot.style.maskImage = `url("${swirlUrl}")`;
      nwDot.style.webkitMaskImage = `url("${swirlUrl}")`;
    }
    if (activeSpot) {
      const nearest = resolveNearestFastTravelWhisper(activeSpot, s);
      if (nearest.whisper) {
        const nw = nearest.whisper;
        const name = getLang() === 'en' ? nw.nameEn : nw.nameZh;
        const sameSurf = !activeSpot.isUnderground && !activeSpot.isInterior && !nw.isUnderground && !nw.isInterior;
        const sameUg = activeSpot.isUnderground && activeSpot.isInterior && nw.isUnderground && nw.isInterior;
        let label = nearest.fastTravelVerified
          ? t(`最近可快传低语：${name}`, `Nearest Fast-Travel: ${name}`)
          : t(`最近低语：${name}`, `Nearest Whisper: ${name}`);
        if ((sameSurf || sameUg) && nearest.distance > 0) {
          const wb = compassBearing(activeSpot.x - nw.x, activeSpot.z - nw.z);
          label += ` · ${Math.round(nearest.distance)}m ${wb.label}`;
        }
        nwText.textContent = label;
        nwPill.classList.toggle('is-fallback', !nearest.fastTravelVerified);
        if (nwDot) nwDot.className = `whisper-swirl-chip ${nearest.fastTravelVerified ? 'is-ft' : 'is-activated'}`;
        nwPill.onclick = () => {
          openMapDetail({ type: 'whisper', data: nw, live: nearest.live });
          const proj = api.finleyCatalog?.projection || ISOLA_MAP_PROJECTION;
          const nwInTrench = inBlackTrench(nw.x, nw.z);
          if (nwInTrench || (!nw.isUnderground && !nw.isInterior && isOnSurfaceMap(nw.mapU, nw.mapV))) {
            if (nwInTrench !== state.mapTrench) {
              state.mapViewOverride = nwInTrench;
              switchPcActiveMap(nwInTrench, { keepFollow: false, keepDetail: true });
            } else {
              setPcMapFollowHero(false);
            }
            const m = getPcMapSize();
            if (m) {
              const uv = nwInTrench ? projectActiveMap(true, nw.x, nw.z, proj) : { u: nw.mapU, v: nw.mapV };
              state.mapTrenchNeedsFrame = false;
              state.mapZoom = Math.max(state.mapZoom, 1.8);
              const drawn = getPcBaseMapSize(m.w, m.h) * state.mapZoom;
              state.mapPanX = (0.5 - uv.u) * drawn;
              state.mapPanY = (0.5 - uv.v) * drawn;
              clampPcMapPan(m.w, m.h);
              drawIsolaMap(performance.now());
            }
          }
        };
        nwPill.hidden = false;
      } else if (nearest.noneFastTravelUnlocked) {
        nwText.textContent = t('暂无已解锁快速传送的低语', 'No fast-travel Whisper unlocked');
        nwPill.classList.add('is-fallback');
        if (nwDot) nwDot.className = 'whisper-swirl-chip is-locked';
        nwPill.onclick = null;
        nwPill.hidden = false;
      } else {
        nwPill.hidden = true;
      }
    } else {
      nwPill.hidden = true;
    }
  }

  updateFinleyCountdownVisual();

  const btnRestock = $('btnFinleyRestock');
  const realm = canEditRealm(s);
  const restock = realm && (f.canRestock || s?.vendorsCanRestock);
  if (btnRestock) btnRestock.disabled = !restock;
  $('btnRestockAllWorld').disabled = !restock;
  $('btnUnlockAllWhispers').disabled = !realm || !s?.whispersCanUnlockAll;
  const btnTp = $('btnFinleyTeleport');
  if (btnTp) btnTp.disabled = !realm || !f.canTeleportTo;
  const btnRel = $('btnFinleyRelocate');
  if (btnRel) btnRel.disabled = !realm || !f.canRelocate;
  const capHint = $('finleyCapHint');
  if (capHint) {
    const notes = [];
    if (!realm) notes.push(t('世界只读', 'World read only'));
    if (!f.canRelocate) notes.push(t('切点受限', 'Relocate N/A'));
    if (!f.canTeleportTo) notes.push(t('传送受限', 'Teleport N/A'));
    if (f.liveStockReadOnly) notes.push(t('库存只读', 'Stock read-only'));
    capHint.textContent = notes.join(' · ');
  }

  // Render Barter Offers Shelf
  renderFinleyOffers();

  // Render Underground/Interior Inset Chips
  renderMapInsetChips();

  // World Control Studio
  const rt = s?.realmTime || {};
  const hour = Number.isFinite(rt.hourOfDay) ? rt.hourOfDay : (Number.isFinite(rt.normalizedTime) ? rt.normalizedTime * 24 : 12);
  $('valRealmTime').textContent = rt.available ? formatHourHHMM(hour) : '--:--';
  $('valTimePhase').textContent = (getLang() === 'en' ? rt.phaseEn : rt.phaseZh) || '—';
  const rHour = $('rangeRealmHour');
  if (rHour) rHour.disabled = !realm || !rt.writable;
  if (rHour && !state.dirtyInputs.has('rangeRealmHour')) rHour.value = String(hour);
  const pBtn = $('btnTimePause');
  if (pBtn) {
    pBtn.setAttribute('aria-pressed', rt.paused ? 'true' : 'false');
    pBtn.textContent = rt.paused ? t('恢复', 'Resume') : t('暂停', 'Pause');
    pBtn.disabled = !realm || !rt.writable;
  }
  for (const ch of document.querySelectorAll('#timePresetChips .time-chip')) {
    const pid = ch.dataset.preset;
    const isNear = (pid === 'dawn' && hour >= 4 && hour < 9) ||
                   (pid === 'noon' && hour >= 9 && hour < 16) ||
                   (pid === 'dusk' && hour >= 16 && hour < 20) ||
                   (pid === 'night' && (hour >= 20 || hour < 4));
    ch.setAttribute('aria-pressed', isNear ? 'true' : 'false');
    ch.disabled = !realm || !rt.writable;
  }

  const { selectedId, label } = weatherReadout(s?.weather);
  $('valWeatherPreset').textContent = label;
  const block = $('wsWeatherBlock');
  if (block.dataset.selected !== String(selectedId)) {
    block.dataset.selected = String(selectedId);
    const preset = WEATHER_PRESETS[selectedId];
    block.style.background = preset
      ? `linear-gradient(135deg, ${preset.tint}, rgba(20, 18, 16, 0.85))` : '';
  }
  const wDyn = $('btnWeatherDynamic');
  if (wDyn) {
    wDyn.setAttribute('aria-pressed', String(selectedId === 0));
    wDyn.disabled = !canSetWeatherPreset(s, 0);
  }
  for (const ch of document.querySelectorAll('#weatherPresetChips .weather-chip')) {
    const id = Number(ch.dataset.wpreset);
    ch.setAttribute('aria-pressed', String(id === selectedId));
    ch.disabled = !canSetWeatherPreset(s, id);
  }

  const plague = s?.pestilence || {};
  const pLvl = Number(plague.globalPlagueLevelExact ?? plague.globalPlagueLevel) || 0;
  $('valPlagueLevel').textContent = plague.available ? `Lv.${pLvl.toFixed(1)}` : 'Lv.—';
  $('plagueGaugeFill').style.width = `${clamp((pLvl / 10) * 100, 0, 100)}%`;
  const outbreak = Boolean(plague.outbreakActive);
  const outbreakCount = Math.max(1, Number(plague.activeOutbreakCount) || 0);
  const obBadge = $('badgePlagueOutbreak');
  if (obBadge) {
    obBadge.textContent = !plague.available ? '—'
      : outbreak ? t(`灾地中 ×${outbreakCount}`, `Outbreak ×${outbreakCount}`)
      : t('无灾地', 'Clear');
    obBadge.className = `badge ${!plague.available ? 'badge-muted' : outbreak ? 'badge-plague' : 'badge-green'}`;
  }
  const pz = (getLang() === 'en' ? plague.zoneEn : plague.zoneZh) || '';
  $('valPlagueZone').textContent = (outbreak || plague.active)
    ? `${pz || t('瘟疫爆发中', 'Outbreak active')}${plague.corruptionPct ? ` · ${Math.round(Number(plague.corruptionPct) || 0)}%` : ''}`
    : t('当前无活跃瘟疫爆发', 'No active outbreak');
  const cleanseBtn = $('btnCleansePestilence');
  if (cleanseBtn) {
    cleanseBtn.disabled = !realm || !plague.cleanseAvailable;
    cleanseBtn.dataset.worldRev = Number.isSafeInteger(s?.worldRevision) ? String(s.worldRevision) : '';
  }

  // Danos Projects
  const danos = Array.isArray(s?.danosProjects) ? s.danosProjects : [];
  const activeDanos = danos.filter((d) => !d.completed);
  $('danosStatusText').textContent = activeDanos.length > 0
    ? `${activeDanos.length} ${t('项进行中', 'in progress')}: ${getLang() === 'en' ? activeDanos[0].nameEn : activeDanos[0].nameZh}`
    : (danos.length > 0 ? t('全部工程已完成', 'All projects complete') : t('暂无建造工程', 'No active projects'));
  $('btnDanosFinish').disabled = !realm || !s?.danosCanInstantFinish || activeDanos.length === 0;
}

function renderFinleyOffers() {
  const listEl = $('finleyOffersList');
  if (!listEl) return;
  const catOffers = Array.isArray(api.finleyCatalog?.offers) ? api.finleyCatalog.offers : [];
  const liveMap = new Map();
  if (Array.isArray(state.snapshot?.finley?.offers)) {
    for (const lo of state.snapshot.finley.offers) liveMap.set(String(lo.offerGuid), lo);
  }
  const filtered = catOffers.filter((o) => {
    if (state.finleyOfferFilter === 'fixed') return o.isFixed;
    if (state.finleyOfferFilter === 'rotating') return !o.isFixed;
    return true;
  });

  clearEl(listEl);
  if (!filtered.length) {
    listEl.appendChild(el('div', { className: 'hint', style: { padding: '16px', textAlign: 'center' }, textContent: t('正在载入芬利货架…', 'Loading Finley catalog…') }));
    return;
  }

  const frag = document.createDocumentFragment();
  for (const o of filtered) {
    const live = liveMap.get(String(o.offerGuid));
    const rewardUrl = itemIconUrl(o.rewardIcon);
    const costUrl = itemIconUrl(o.costIcon);
    const rewardName = getLang() === 'en' ? (o.rewardItemNameEn || o.rewardItemNameZh) : (o.rewardItemNameZh || o.rewardItemNameEn);
    const costName = getLang() === 'en' ? (o.costItemNameEn || o.costItemNameZh) : (o.costItemNameZh || o.costItemNameEn);
    const stockBadge = live
      ? el('span', { className: `badge ${live.remainingStock > 0 ? 'badge-green' : 'badge-red'}`, textContent: `${live.remainingStock}` })
      : null;

    frag.appendChild(el('div', { className: 'offer-card' }, [
      rewardUrl ? el('img', { className: 'offer-icon', src: rewardUrl, alt: '', loading: 'lazy' }) : el('span', { className: 'offer-icon' }),
      el('div', { className: 'offer-main' }, [
        el('div', { className: 'offer-name', textContent: `${rewardName} ×${o.rewardCount || 1}` }),
        el('div', { className: 'offer-sub' }, [
          el('span', { className: o.isFixed ? 'badge badge-gold' : 'badge badge-muted', textContent: o.isFixed ? t('常驻', 'Fixed') : t('轮换', 'Rot') }),
          stockBadge,
        ]),
      ]),
      el('div', { className: 'offer-cost', title: costName }, [
        costUrl ? el('img', { className: 'offer-cost-ico', src: costUrl, alt: '', loading: 'lazy' }) : null,
        `${o.costCount || 1}`,
      ]),
    ]));
  }
  listEl.appendChild(frag);
}

function focusPcPinOnMap(pin, x, z, mapU, mapV) {
  const inTrench = inBlackTrench(x, z);
  const onSurf = !inTrench && !pin?.isUnderground && !pin?.isInterior && isOnSurfaceMap(mapU, mapV);
  if (!inTrench && !onSurf) return;
  if (inTrench !== state.mapTrench) {
    state.mapViewOverride = inTrench;
    switchPcActiveMap(inTrench, { keepFollow: false, keepDetail: true });
  } else {
    setPcMapFollowHero(false);
  }
  const m = getPcMapSize();
  if (!m) return;
  const proj = api.finleyCatalog?.projection || ISOLA_MAP_PROJECTION;
  const uv = inTrench ? projectActiveMap(true, x, z, proj) : { u: mapU, v: mapV };
  state.mapTrenchNeedsFrame = false;
  state.mapZoom = Math.max(state.mapZoom, 1.8);
  const drawn = getPcBaseMapSize(m.w, m.h) * state.mapZoom;
  state.mapPanX = (0.5 - uv.u) * drawn;
  state.mapPanY = (0.5 - uv.v) * drawn;
  clampPcMapPan(m.w, m.h);
  drawIsolaMap(performance.now());
}

function renderMapInsetChips() {
  const strip = $('mapInsetStrip');
  if (!strip) return;
  syncPcMapChrome();
  const trench = Boolean(state.mapTrench);
  const chips = [];
  const fSpots = Array.isArray(api.finleyCatalog?.spots) ? api.finleyCatalog.spots : [];
  for (const sp of fSpots) {
    if (sp.isUnderground || sp.isInterior || !isOnSurfaceMap(sp.mapU, sp.mapV)) {
      if (trench && inBlackTrench(sp.x, sp.z)) continue;
      const active = isCurrentFinleySpot(state.snapshot, sp);
      chips.push(el('button', {
        type: 'button',
        className: `inset-chip is-finley`,
        textContent: `${active ? '★ ' : ''}${getLang() === 'en' ? sp.nameEn : sp.nameZh}`,
        onclick: () => {
          openMapDetail({ type: 'finley', data: sp });
          if (inBlackTrench(sp.x, sp.z)) focusPcPinOnMap(sp, sp.x, sp.z, sp.mapU, sp.mapV);
        },
      }));
    }
  }
  const wCat = Array.isArray(api.whisperCatalog?.whispers) ? api.whisperCatalog.whispers : [];
  const wLive = new Map();
  if (Array.isArray(state.snapshot?.whispers)) {
    for (const lw of state.snapshot.whispers) wLive.set(Number(lw.catalogIndex), lw);
  }
  for (const w of wCat) {
    if (w.isUnderground || w.isInterior || !isOnSurfaceMap(w.mapU, w.mapV)) {
      if (trench && inBlackTrench(w.x, w.z)) continue;
      const live = wLive.get(Number(w.catalogIndex));
      const ft = Boolean(live?.fastTravelUnlocked);
      const act = Boolean(live?.unlocked);
      const stCls = ft ? ' is-fast-travel' : (act ? ' is-activated' : '');
      chips.push(el('button', {
        type: 'button',
        className: `inset-chip${stCls}`,
        textContent: getLang() === 'en' ? w.nameEn : w.nameZh,
        onclick: () => {
          openMapDetail({ type: 'whisper', data: w, live });
          if (inBlackTrench(w.x, w.z)) focusPcPinOnMap(w, w.x, w.z, w.mapU, w.mapV);
        },
      }));
    }
  }
  clearEl(strip);
  if (!chips.length) strip.appendChild(el('span', { className: 'hint', textContent: '—' }));
  else chips.forEach((c) => strip.appendChild(c));
}

function openMapDetail(pin) {
  state.mapSelectedPin = pin;
  const card = $('mapDetailCard');
  if (!card || !pin) return;
  const d = pin.data || {};
  const isFin = pin.type === 'finley';
  $('mapDetailTitle').textContent = isFin
    ? `${t('芬利', 'Finley')} · ${getLang() === 'en' ? d.nameEn : d.nameZh}`
    : `${t('低语', 'Whisper')} · ${getLang() === 'en' ? d.nameEn : d.nameZh}`;
  let metaText = `${getLang() === 'en' ? (d.regionEn || '') : (d.regionZh || '')}${d.isUnderground ? ' · ' + t('地下', 'Underground') : ''}${d.isInterior ? ' · ' + t('室内', 'Interior') : ''}`;
  if (!isFin) {
    const live = pin.live;
    metaText += ' · ' + (live?.fastTravelUnlocked ? t('已解锁快速传送', 'Fast Travel Unlocked')
      : live?.unlocked ? t('已激活 · 未解锁快传', 'Activated · No Fast Travel')
      : t('未激活', 'Unactivated'));
  } else {
    const nearest = resolveNearestFastTravelWhisper(d, state.snapshot);
    if (nearest.whisper) {
      metaText += ' · ' + t('最近快传: ', 'Nearest FT: ') + (getLang() === 'en' ? nearest.whisper.nameEn : nearest.whisper.nameZh);
    }
  }
  $('mapDetailMeta').textContent = metaText;
  $('mapDetailCoords').textContent = `X ${Number(d.x || 0).toFixed(1)} · Y ${Number(d.y || 0).toFixed(1)} · Z ${Number(d.z || 0).toFixed(1)}`;
  const actions = $('mapDetailActions');
  clearEl(actions);
  if (isFin) {
    const canRel = Boolean(state.snapshot?.finley?.canRelocate && d.kind === 'roaming');
    actions.appendChild(el('button', {
      type: 'button', className: 'btn btn-xs btn-primary', textContent: t('切换至此点', 'Move Here'),
      disabled: !canRel,
      onclick: () => api.relocateFinley(d.index).catch(() => {}),
    }));
    actions.appendChild(el('button', {
      type: 'button', className: 'btn btn-xs btn-tonal-gold', textContent: t('传送', 'Warp'),
      disabled: !state.snapshot?.finley?.canTeleportTo,
      onclick: () => api.teleportFinley().catch(() => {}),
    }));
  } else {
    actions.appendChild(el('button', {
      type: 'button', className: 'btn btn-xs btn-primary', textContent: t('传送低语', 'Warp Here'),
      disabled: !canEditRealm(state.snapshot) || !state.snapshot?.whispersCanTeleport,
      onclick: () => api.teleportWhisper(d.catalogIndex).catch(() => {}),
    }));
  }
  actions.appendChild(el('button', {
    type: 'button', className: 'btn btn-xs', textContent: t('复制坐标', 'Copy XZ'),
    onclick: () => {
      const txt = `${Number(d.x || 0).toFixed(1)}, ${Number(d.z || 0).toFixed(1)}`;
      navigator.clipboard?.writeText(txt).then(() => showToast(`${t('已复制', 'Copied')}: ${txt}`, true)).catch(() => {});
    },
  }));
  card.hidden = false;
}

// ---- Isola Sacra Interactive HTML5 Canvas Renderer ----
function resizeIsolaCanvas() {
  const wrap = $('isolaMapWrap');
  const canvas = $('isolaMapCanvas');
  if (!wrap || !canvas) return;
  const r = wrap.getBoundingClientRect();
  if (r.width <= 0 || r.height <= 0) return;
  const dpr = Math.min(window.devicePixelRatio || 1, 2);
  canvas.width = Math.round(r.width * dpr);
  canvas.height = Math.round(r.height * dpr);
}

function wrapPcAngleRad(a) {
  let r = Number(a) || 0;
  while (r > Math.PI) r -= Math.PI * 2;
  while (r < -Math.PI) r += Math.PI * 2;
  return r;
}

const TRENCH_FRAME_BOUNDS = Object.freeze({
  minX: -150, maxX: 190,
  minZ: -1280, maxZ: -1040,
  centerX: 20, centerZ: -1160,
});

function getPcBaseMapSize(w, h) {
  return state.mapTrench ? Math.min(w, h) : Math.max(w, h);
}

function applyPcTrenchFraming(w, h) {
  if (!(w > 10 && h > 10)) {
    const m = getPcMapSize();
    if (m) {
      w = m.w;
      h = m.h;
    }
  }
  if (!(w > 10 && h > 10)) {
    state.mapZoom = 1.65;
    state.mapPanX = 0;
    state.mapPanY = 0;
    state.mapTrenchNeedsFrame = true;
    return;
  }
  const nw = projectActiveMap(true, TRENCH_FRAME_BOUNDS.minX, TRENCH_FRAME_BOUNDS.maxZ);
  const se = projectActiveMap(true, TRENCH_FRAME_BOUNDS.maxX, TRENCH_FRAME_BOUNDS.minZ);
  const center = projectActiveMap(true, TRENCH_FRAME_BOUNDS.centerX, TRENCH_FRAME_BOUNDS.centerZ);
  const uSpan = Math.max(0.1, Math.abs(se.u - nw.u));
  const vSpan = Math.max(0.1, Math.abs(se.v - nw.v));
  const baseSize = Math.min(w, h);
  const zoomX = (w * 0.90) / (baseSize * uSpan);
  const zoomY = (h * 0.88) / (baseSize * vSpan);
  state.mapZoom = clamp(Math.min(zoomX, zoomY), 1.35, 2.4);
  const drawn = baseSize * state.mapZoom;
  state.mapPanX = (0.5 - center.u) * drawn;
  state.mapPanY = (0.5 - center.v) * drawn;
  clampPcMapPan(w, h);
  state.mapTrenchNeedsFrame = false;
}

function syncPcMapChrome() {
  const trench = Boolean(state.mapTrench);
  const titleEl = document.querySelector('#worldRightMap [data-i18n="secWorldMap"]');
  if (titleEl) {
    titleEl.textContent = trench
      ? t('黑沟渠 · 酒窖 实时地图', 'The Black Trench Interactive Map')
      : t('圣地岛 Isola Sacra 实时地图', 'Isola Sacra Interactive Map');
  }
  const insetLabel = document.querySelector('#worldRightMap .map-inset-label');
  if (insetLabel) {
    insetLabel.hidden = false;
    insetLabel.textContent = trench
      ? t('其他地下 / 室内', 'Other Underground / Interiors')
      : t('地下 / 室内点位', 'Underground / Interiors');
  }
  const insetStrip = $('mapInsetStrip');
  if (insetStrip) insetStrip.hidden = false;
  const swBtn = $('btnMapSwitchTrench');
  if (swBtn) {
    swBtn.textContent = t('黑沟渠', 'Trench');
    swBtn.classList.toggle('is-active', trench);
    swBtn.setAttribute('aria-pressed', String(trench));
    swBtn.title = trench
      ? t('当前：黑沟渠 · 点击切回圣地岛', 'Showing Black Trench · Click for Isola Sacra')
      : t('切换到黑沟渠地图', 'Switch to Black Trench map');
  }
}

function switchPcActiveMap(nextTrench, { keepFollow = true, keepDetail = false } = {}) {
  state.mapTrench = Boolean(nextTrench);
  if (state.mapTrench) {
    applyPcTrenchFraming();
  } else {
    state.mapZoom = 1.0;
    state.mapPanX = 0;
    state.mapPanY = 0;
    state.mapTrenchNeedsFrame = false;
  }
  state.mapAutoZoomed = false;
  state.mapDragging = false;
  state.mapHoveredPin = null;
  state.heroTrail = [];
  if (!keepFollow) setPcMapFollowHero(false);
  if (!keepDetail) {
    state.mapSelectedPin = null;
    if ($('mapDetailCard')) $('mapDetailCard').hidden = true;
  }
  syncPcMapChrome();
  renderMapInsetChips();
}

function syncPcActiveMapFromPose(snap) {
  if (!snap || snap.inWorld === false) {
    state.lastHeroInTrench = false;
    state.mapViewOverride = null;
    if (state.mapTrench) switchPcActiveMap(false, { keepFollow: true });
    return;
  }
  if (!snap.heroPosValid || !snap.heroPos) return;
  const heroInTrench = inBlackTrench(snap.heroPos.x, snap.heroPos.z);
  if (state.poseTarget.valid && heroInTrench !== state.lastHeroInTrench) {
    state.mapViewOverride = null;
  }
  state.lastHeroInTrench = heroInTrench;
  const desired = state.mapViewOverride !== null ? state.mapViewOverride : heroInTrench;
  if (desired !== state.mapTrench) {
    switchPcActiveMap(desired, { keepFollow: true });
  }
}

function updatePcPoseTarget(snap) {
  syncPcActiveMapFromPose(snap);
  if (!snap || !snap.heroPosValid || !snap.heroPos) {
    state.poseTarget.valid = false;
    state.poseSmooth.valid = false;
    state.lastMoveSample.valid = false;
    return;
  }
  const x = Number(snap.heroPos.x) || 0;
  const y = Number(snap.heroPos.y) || 0;
  const z = Number(snap.heroPos.z) || 0;
  const wasValid = state.poseTarget.valid;
  const jump = wasValid ? Math.hypot(x - state.poseTarget.x, z - state.poseTarget.z) : 999;

  state.poseTarget.valid = true;
  state.poseTarget.x = x;
  state.poseTarget.y = y;
  state.poseTarget.z = z;

  const explicitYaw = snap.heroYawValid && Number.isFinite(Number(snap.heroYaw));
  if (explicitYaw) {
    state.poseTarget.yaw = wrapPcAngleRad(Number(snap.heroYaw));
    state.poseTarget.hasYaw = true;
  } else if (Number.isFinite(Number(snap.heroPos.yaw)) && Number(snap.heroPos.yaw) !== 0) {
    state.poseTarget.yaw = wrapPcAngleRad(Number(snap.heroPos.yaw));
    state.poseTarget.hasYaw = true;
  } else {
    if (state.lastMoveSample.valid) {
      const mdx = x - state.lastMoveSample.x;
      const mdz = z - state.lastMoveSample.z;
      if (Math.hypot(mdx, mdz) > 0.22) {
        state.poseTarget.yaw = Math.atan2(mdx, mdz);
        state.poseTarget.hasYaw = true;
        state.lastMoveSample.x = x;
        state.lastMoveSample.z = z;
      }
    } else {
      state.lastMoveSample.valid = true;
      state.lastMoveSample.x = x;
      state.lastMoveSample.z = z;
    }
  }

  if (!state.poseSmooth.valid || jump > 15) {
    state.poseSmooth.valid = true;
    state.poseSmooth.x = x;
    state.poseSmooth.y = y;
    state.poseSmooth.z = z;
    if (state.poseTarget.hasYaw) {
      state.poseSmooth.yaw = state.poseTarget.yaw;
      state.poseSmooth.hasYaw = true;
    }
  }
}

function stepPcPoseSmooth(dt) {
  if (!state.poseTarget.valid) return;
  const clampedDt = Math.min(Math.max(dt, 0.001), 0.1);
  const alpha = 1 - Math.exp(-clampedDt * 20);
  state.poseSmooth.x += (state.poseTarget.x - state.poseSmooth.x) * alpha;
  state.poseSmooth.y += (state.poseTarget.y - state.poseSmooth.y) * alpha;
  state.poseSmooth.z += (state.poseTarget.z - state.poseSmooth.z) * alpha;
  if (state.poseTarget.hasYaw) {
    if (!state.poseSmooth.hasYaw) {
      state.poseSmooth.yaw = state.poseTarget.yaw;
      state.poseSmooth.hasYaw = true;
    } else {
      const diff = wrapPcAngleRad(state.poseTarget.yaw - state.poseSmooth.yaw);
      state.poseSmooth.yaw = wrapPcAngleRad(state.poseSmooth.yaw + diff * alpha);
    }
  }
}

function getPcMapSize() {
  const canvas = $('isolaMapCanvas');
  if (!canvas) return null;
  const r = canvas.getBoundingClientRect();
  if (r.width < 10 || r.height < 10) return null;
  return { w: r.width, h: r.height };
}

function clampPcMapPan(w, h) {
  if (!(w > 0 && h > 0)) {
    const m = getPcMapSize();
    if (!m) return;
    w = m.w;
    h = m.h;
  }
  const drawn = getPcBaseMapSize(w, h) * state.mapZoom;
  const maxPanX = Math.max(0, (drawn - w) / 2);
  const maxPanY = Math.max(0, (drawn - h) / 2);
  state.mapPanX = clamp(state.mapPanX, -maxPanX, maxPanX);
  state.mapPanY = clamp(state.mapPanY, -maxPanY, maxPanY);
}

function setPcMapFollowHero(on) {
  const next = Boolean(on);
  state.mapFollowHero = next;
  const btn = $('btnMapFollow');
  if (btn) {
    btn.classList.toggle('is-active', next);
    btn.setAttribute('aria-pressed', String(next));
    btn.title = next ? t('跟随角色：开', 'Follow Hero: On') : t('跟随角色：关', 'Follow Hero: Off');
  }
}

function stepPcMapFollow(dt) {
  if (!state.mapFollowHero || state.mapDragging) return;
  const snap = state.snapshot;
  const hasHero = state.poseSmooth.valid || Boolean(snap?.heroPosValid && snap?.heroPos);
  if (!hasHero) return;
  const m = getPcMapSize();
  if (!m) return;
  const { w, h } = m;

  const proj = api.finleyCatalog?.projection || ISOLA_MAP_PROJECTION;
  const hx = state.poseSmooth.valid ? state.poseSmooth.x : (Number(snap?.heroPos?.x) || 0);
  const hz = state.poseSmooth.valid ? state.poseSmooth.z : (Number(snap?.heroPos?.z) || 0);
  const trench = Boolean(state.mapTrench);
  if (trench !== inBlackTrench(hx, hz)) return;
  const uv = projectActiveMap(trench, hx, hz, proj);
  if (!isOnSurfaceMap(uv.u, uv.v)) return;

  if (!state.mapAutoZoomed && state.mapZoom < 1.35) {
    state.mapZoom = 1.8;
    state.mapAutoZoomed = true;
  }

  const drawn = getPcBaseMapSize(w, h) * state.mapZoom;
  const maxPanX = Math.max(0, (drawn - w) / 2);
  const maxPanY = Math.max(0, (drawn - h) / 2);

  const yaw = state.poseSmooth.hasYaw ? state.poseSmooth.yaw : (Number(snap?.heroYaw) || 0);
  const lead = Math.min(w, h) * 0.09;
  const leadX = Math.sin(yaw) * lead;
  const leadY = -Math.cos(yaw) * lead;

  const targetPanX = clamp((0.5 - uv.u) * drawn - leadX, -maxPanX, maxPanX);
  const targetPanY = clamp((0.5 - uv.v) * drawn - leadY, -maxPanY, maxPanY);

  const dx = targetPanX - state.mapPanX;
  const dy = targetPanY - state.mapPanY;
  const dist = Math.hypot(dx, dy);
  const deadzone = Math.min(w, h) * 0.06;

  if (dt >= 1) {
    state.mapPanX = targetPanX;
    state.mapPanY = targetPanY;
  } else if (dist > deadzone) {
    const alpha = 1 - Math.exp(-4.8 * Math.min(Math.max(dt, 0.001), 0.1));
    state.mapPanX += dx * alpha;
    state.mapPanY += dy * alpha;
  }
  clampPcMapPan(w, h);
  state.mapTrenchNeedsFrame = false;
}

function drawPcPlayerDirectionArrow(ctx, x, y, yaw, size) {
  const arrowImg = mapImages.playerArrow;
  ctx.save();
  ctx.translate(x, y);
  ctx.beginPath();
  ctx.arc(0, 0, size * 0.52, 0, Math.PI * 2);
  ctx.fillStyle = 'rgba(248, 216, 78, 0.22)';
  ctx.fill();
  ctx.rotate(yaw);
  if (arrowImg && arrowImg.complete && arrowImg.naturalWidth > 0) {
    ctx.shadowColor = 'rgba(0, 0, 0, 0.92)';
    ctx.shadowBlur = 4;
    ctx.drawImage(arrowImg, -size / 2, -size / 2, size, size);
  } else {
    const r = size * 0.48;
    ctx.beginPath();
    ctx.moveTo(0, -r);
    ctx.lineTo(r * 0.72, r * 0.72);
    ctx.lineTo(0, r * 0.34);
    ctx.lineTo(-r * 0.72, r * 0.72);
    ctx.closePath();
    ctx.fillStyle = '#F8D84E';
    ctx.fill();
    ctx.lineWidth = 1.6;
    ctx.strokeStyle = '#12100E';
    ctx.stroke();
  }
  ctx.restore();
}

function getMapTransform(w, h) {
  const baseSize = getPcBaseMapSize(w, h);
  clampPcMapPan(w, h);
  const drawn = baseSize * state.mapZoom;
  const ox = (w - drawn) / 2 + state.mapPanX;
  const oy = (h - drawn) / 2 + state.mapPanY;
  return { ox, oy, size: drawn };
}

function drawIsolaMap(now) {
  const canvas = $('isolaMapCanvas');
  if (!canvas) return;
  const ctx = canvas.getContext('2d');
  if (!ctx) return;
  const dpr = Math.min(window.devicePixelRatio || 1, 2);
  const w = canvas.width / dpr;
  const h = canvas.height / dpr;
  if (w < 10 || h < 10) return;

  const trench = Boolean(state.mapTrench);
  if (trench && state.mapTrenchNeedsFrame) {
    applyPcTrenchFraming(w, h);
  }
  ctx.save();
  ctx.scale(dpr, dpr);

  // Dark atmospheric backdrop
  ctx.fillStyle = trench ? '#020303' : '#0f0e0d';
  ctx.fillRect(0, 0, w, h);
  if (!trench && mapImages.bg && mapImages.bg.complete && mapImages.bg.naturalWidth > 0) {
    ctx.globalAlpha = 0.25;
    ctx.drawImage(mapImages.bg, 0, 0, w, h);
    ctx.globalAlpha = 1;
  }

  const { ox, oy, size } = getMapTransform(w, h);
  const proj = api.finleyCatalog?.projection || ISOLA_MAP_PROJECTION;
  const toXY = (u, v) => ({ sx: ox + u * size, sy: oy + v * size });
  const pinUV = (pin) => (trench ? projectActiveMap(true, pin.x, pin.z, proj) : { u: pin.mapU, v: pin.mapV });

  // Stitched ortho map (Isola Sacra or Black Trench)
  const mapImg = trench ? mapImages.trench : mapImages.isola;
  if (mapImg && mapImg.complete && mapImg.naturalWidth > 0) {
    ctx.drawImage(mapImg, ox, oy, size, size);
  } else {
    ctx.fillStyle = '#1d1b18';
    ctx.fillRect(ox, oy, size, size);
    ctx.fillStyle = '#8a8072';
    ctx.font = '13px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillText(
      trench ? t('黑沟渠地图加载中…', 'Loading Black Trench map…') : t('Isola Sacra 地图加载中…', 'Loading Isola Sacra map…'),
      ox + size / 2, oy + size / 2
    );
  }

  // Plague overlay bloom (surface only)
  const plague = state.snapshot?.pestilence;
  if (!trench && state.mapLayers.plague && plague?.active) {
    const cx = ox + size * 0.52;
    const cy = oy + size * 0.48;
    const pulse = 0.14 + 0.05 * Math.sin(now / 700);
    const grd = ctx.createRadialGradient(cx, cy, 10, cx, cy, size * 0.3);
    grd.addColorStop(0, `rgba(184, 127, 214, ${pulse + 0.1})`);
    grd.addColorStop(1, 'rgba(155, 89, 182, 0)');
    ctx.fillStyle = grd;
    ctx.fillRect(ox, oy, size, size);
  }

  // Hero breadcrumb trail
  if (state.mapLayers.trail && state.heroTrail.length > 1) {
    ctx.lineWidth = 2;
    for (let i = 1; i < state.heroTrail.length; i++) {
      const pA = state.heroTrail[i - 1];
      const pB = state.heroTrail[i];
      if (inBlackTrench(pA.x, pA.z) !== trench || inBlackTrench(pB.x, pB.z) !== trench) continue;
      const a = projectActiveMap(trench, pA.x, pA.z, proj);
      const b = projectActiveMap(trench, pB.x, pB.z, proj);
      if (!isOnSurfaceMap(a.u, a.v) || !isOnSurfaceMap(b.u, b.v)) continue;
      const p1 = toXY(a.u, a.v);
      const p2 = toXY(b.u, b.v);
      const alpha = (i / state.heroTrail.length) * 0.6;
      ctx.strokeStyle = `rgba(232, 224, 210, ${alpha.toFixed(3)})`;
      ctx.beginPath();
      ctx.moveTo(p1.sx, p1.sy);
      ctx.lineTo(p2.sx, p2.sy);
      ctx.stroke();
    }
  }

  const hits = [];

  // Dashed golden route line from active Finley spot to its nearest fast-travel-unlocked Whisper
  if (state.mapLayers.finley) {
    const fSpots = Array.isArray(api.finleyCatalog?.spots) ? api.finleyCatalog.spots : [];
    const activeFin = fSpots.find((sp) => isCurrentFinleySpot(state.snapshot, sp));
    if (activeFin && activeFin.kind !== 'sacrament_sign' && onActiveMap(trench, activeFin)) {
      const nearest = resolveNearestFastTravelWhisper(activeFin, state.snapshot);
      const nw = nearest.whisper;
      if (nw && onActiveMap(trench, nw)) {
        const finUv = pinUV(activeFin);
        const wUv = pinUV(nw);
        const pF = toXY(finUv.u, finUv.v);
        const pW = toXY(wUv.u, wUv.v);
        ctx.save();
        ctx.setLineDash([6, 4]);
        ctx.strokeStyle = 'rgba(246, 223, 30, 0.88)';
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.moveTo(pF.sx, pF.sy);
        ctx.lineTo(pW.sx, pW.sy);
        ctx.stroke();
        ctx.setLineDash([]);
        ctx.strokeStyle = '#F6DF1E';
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.arc(pW.sx, pW.sy, 13, 0, Math.PI * 2);
        ctx.stroke();
        ctx.restore();
      }
    }
  }

  // Active-map Whispers (official CerimWhispersMapIcon swirl: Yellow FT / White Activated / Grey Locked)
  if (state.mapLayers.whispers) {
    const wCat = Array.isArray(api.whisperCatalog?.whispers) ? api.whisperCatalog.whispers : [];
    const wLive = getWhisperStateMap(state.snapshot);
    for (const wp of wCat) {
      if (!onActiveMap(trench, wp)) continue;
      const wUv = pinUV(wp);
      const { sx, sy } = toXY(wUv.u, wUv.v);
      const live = wLive.get(Number(wp.catalogIndex));
      const activated = Boolean(live?.unlocked);
      const ftUnlocked = Boolean(live?.fastTravelUnlocked);
      const variant = ftUnlocked ? 'fastTravel' : (activated ? 'activated' : 'locked');
      const isHover = state.mapHoveredPin?.type === 'whisper' && state.mapHoveredPin?.data?.catalogIndex === wp.catalogIndex;
      const iconSz = (ftUnlocked ? 20 : (activated ? 18 : 15)) + (isHover ? 4 : 0);

      if (ftUnlocked) {
        ctx.fillStyle = 'rgba(246, 223, 30, 0.22)';
        ctx.beginPath();
        ctx.arc(sx, sy, iconSz * 0.62, 0, Math.PI * 2);
        ctx.fill();
      } else if (activated) {
        ctx.fillStyle = 'rgba(250, 248, 242, 0.14)';
        ctx.beginPath();
        ctx.arc(sx, sy, iconSz * 0.56, 0, Math.PI * 2);
        ctx.fill();
      }
      const sprite = getTintedWhisperSprite(variant);
      if (sprite) {
        ctx.save();
        ctx.globalAlpha = ftUnlocked ? 1 : (activated ? 0.94 : 0.55);
        ctx.drawImage(sprite, sx - iconSz / 2, sy - iconSz / 2, iconSz, iconSz);
        ctx.restore();
      } else {
        ctx.fillStyle = WHISPER_COLORS[variant];
        ctx.strokeStyle = '#12100e';
        ctx.lineWidth = 1.6;
        ctx.beginPath();
        ctx.arc(sx, sy, isHover ? 8 : 6, 0, Math.PI * 2);
        ctx.fill();
        ctx.stroke();
      }
      if (isHover) {
        ctx.fillStyle = ftUnlocked ? '#F6DF1E' : (activated ? '#FAF8F2' : '#B8B0A6');
        ctx.font = 'bold 11px sans-serif';
        ctx.textAlign = 'center';
        ctx.fillText(getLang() === 'en' ? wp.nameEn : wp.nameZh, sx, sy - iconSz / 2 - 4);
      }
      hits.push({ type: 'whisper', sx, sy, r: 13, data: wp, live });
    }
  }

  // Finley spots on active map + active pulsing beacon
  if (state.mapLayers.finley) {
    const fSpots = Array.isArray(api.finleyCatalog?.spots) ? api.finleyCatalog.spots : [];
    for (const sp of fSpots) {
      if (sp.kind === 'sacrament_sign' || !onActiveMap(trench, sp)) continue;
      const spUv = pinUV(sp);
      const { sx, sy } = toXY(spUv.u, spUv.v);
      const isActive = isCurrentFinleySpot(state.snapshot, sp);
      const isHover = state.mapHoveredPin?.type === 'finley' && state.mapHoveredPin?.data?.index === sp.index;

      if (isActive) {
        const phase = (now % 2200) / 2200;
        const rPulse = 12 + phase * 22;
        ctx.strokeStyle = `rgba(207, 166, 91, ${(1 - phase) * 0.75})`;
        ctx.lineWidth = 2.5;
        ctx.beginPath();
        ctx.arc(sx, sy, rPulse, 0, Math.PI * 2);
        ctx.stroke();
      }
      const pinSize = isActive ? 28 : (isHover ? 24 : 18);
      const img = isActive ? mapImages.finleyPortraitPin : mapImages.finleyPin;
      if (img && img.complete && img.naturalWidth > 0) {
        ctx.globalAlpha = isActive ? 1 : 0.76;
        ctx.drawImage(img, sx - pinSize / 2, sy - pinSize / 2, pinSize, pinSize);
        ctx.globalAlpha = 1;
      } else {
        ctx.fillStyle = isActive ? '#cfa65b' : '#8a8072';
        ctx.beginPath();
        ctx.arc(sx, sy, isActive ? 8 : 6, 0, Math.PI * 2);
        ctx.fill();
      }
      if (isActive || isHover) {
        const sName = getLang() === 'en' ? sp.nameEn : sp.nameZh;
        const hp = state.snapshot?.heroPos;
        const heroSameMap = Boolean(state.snapshot?.heroPosValid && hp && (inBlackTrench(hp.x, hp.z) === trench));
        const distTxt = (isActive && heroSameMap)
          ? ` · ${Math.hypot((Number(sp.x) || 0) - (Number(hp.x) || 0), (Number(sp.z) || 0) - (Number(hp.z) || 0)).toFixed(0)}m`
          : '';
        const label = isActive ? `${t('芬利', 'Finley')} #${Number(sp.index) + 1} ${sName}${distTxt}` : `#${Number(sp.index) + 1} ${sName}`;
        ctx.save();
        ctx.font = 'bold 11px sans-serif';
        const tw = ctx.measureText(label).width;
        const bw = tw + 14;
        const bh = 20;
        const bx = clamp(sx + pinSize / 2 + 6, 8, w - bw - 8);
        const by = clamp(sy - bh / 2, 8, h - bh - 8);
        ctx.fillStyle = isActive ? 'rgba(40, 32, 19, 0.92)' : 'rgba(24, 21, 18, 0.88)';
        ctx.strokeStyle = isActive ? 'rgba(207, 166, 91, 0.88)' : 'rgba(185, 168, 201, 0.55)';
        ctx.lineWidth = 1.2;
        ctx.beginPath();
        if (ctx.roundRect) ctx.roundRect(bx, by, bw, bh, 5);
        else ctx.rect(bx, by, bw, bh);
        ctx.fill();
        ctx.stroke();
        ctx.fillStyle = isActive ? '#f2d28a' : '#e8e0d2';
        ctx.textAlign = 'left';
        ctx.textBaseline = 'middle';
        ctx.fillText(label, bx + 7, by + bh / 2 + 0.5);
        ctx.restore();
      }
      hits.push({ type: 'finley', sx, sy, r: isActive ? 16 : 12, data: sp });
    }
  }

  // Hero direction marker
  if (state.poseSmooth.valid || state.snapshot?.heroPosValid) {
    const hp = state.snapshot?.heroPos || {};
    const hx = state.poseSmooth.valid ? state.poseSmooth.x : (Number(hp.x) || 0);
    const hz = state.poseSmooth.valid ? state.poseSmooth.z : (Number(hp.z) || 0);
    const hyaw = state.poseSmooth.hasYaw ? state.poseSmooth.yaw : (Number(state.snapshot?.heroYaw) || Number(hp.yaw) || 0);
    if (inBlackTrench(hx, hz) === trench) {
      const uv = projectActiveMap(trench, hx, hz, proj);
      if (isOnSurfaceMap(uv.u, uv.v)) {
        const { sx, sy } = toXY(uv.u, uv.v);
        drawPcPlayerDirectionArrow(ctx, sx, sy, hyaw, 24);
      }
    }
  }

  // Vignette edge frame
  const vig = ctx.createRadialGradient(w / 2, h / 2, Math.min(w, h) * 0.36, w / 2, h / 2, Math.max(w, h) * 0.72);
  vig.addColorStop(0, 'rgba(0,0,0,0)');
  vig.addColorStop(1, 'rgba(10,9,8,0.45)');
  ctx.fillStyle = vig;
  ctx.fillRect(0, 0, w, h);

  state.mapPins = hits;
  ctx.restore();
}

// ---- TAB 3: Inventory, Affixes, Forge & Build Presets ----
function renderCurrencyAndRecipes() {
  const s = state.snapshot;
  if (!s) return;
  const totalCopper = Math.max(0, Number(s.gold) || 0);
  if (!state.dirtyInputs.has('currencySplit')) {
    $('inputGold').value = String(Math.floor(totalCopper / 10000));
    $('inputSilver').value = String(Math.floor((totalCopper % 10000) / 100));
    $('inputCopper').value = String(totalCopper % 100);
  }
  if (!state.dirtyInputs.has('inputCrucible')) {
    $('inputCrucible').value = String(Math.max(0, Number(s.crucibleCurrency) || 0));
  }

  const learned = s.hasRecipeProgress ? Number(s.learnedRecipeCount) : '—';
  const total = Number(s.totalScribeRecipeCount) || '—';
  $('recipeProgress').textContent = `${learned} / ${total}`;
  $('btnUnlockRecipes').disabled = !s.writeAllowed || Boolean(s.unlockRecipesInFlight);
}

function renderBagCategoryBar() {
  const bar = $('bagCategoryBar');
  if (!bar) return;
  const ringUrl = spriteUrl('TabSelectionRing');
  const frag = document.createDocumentFragment();
  for (const tab of inventoryTabs) {
    const active = tab.id === state.bagFilterId;
    const iconUrl = spriteUrl(active ? tab.spriteSelected : tab.sprite);
    frag.appendChild(el('button', {
      type: 'button', className: 'bag-cat-btn', 'aria-pressed': active ? 'true' : 'false',
      onclick: () => {
        state.bagFilterId = tab.id;
        closeQtyPopover();
        renderBagCategoryBar();
        renderBagGrid();
        $('invGrid').scrollTop = 0;
        syncDraftFromSelectedBagItem();
        renderInspector();
        renderActiveAffixes();
      },
    }, [
      el('span', { className: 'bag-cat-icon-wrap' }, [
        ringUrl ? el('img', { className: 'bag-cat-ring', src: ringUrl, alt: '', 'aria-hidden': 'true' }) : null,
        iconUrl ? el('img', { className: 'bag-cat-icon', src: iconUrl, alt: '', 'aria-hidden': 'true' }) : null,
      ]),
      el('span', { textContent: getLang() === 'en' ? tab.labelEn : tab.labelZh }),
    ]));
  }
  clearEl(bar);
  bar.appendChild(frag);
}

function renderBagGrid() {
  const grid = $('invGrid');
  const bag = Array.isArray(state.snapshot?.bagItems) ? state.snapshot.bagItems : [];
  const q = state.bagSearch.trim().toLowerCase();
  const worn = state.bagFilterId === 0;
  grid.classList.toggle('worn-grid', worn);
  const filtered = bag.filter((bi) => {
    const meta = api.itemsByGuid.get(String(bi.itemGuid));
    if (!matchesBagFilter(meta ? meta.cat : 15, state.bagFilterId, bi.equipped)) return false;
    if (q) {
      const hay = `${meta?.nameZh || ''} ${meta?.nameEn || ''} ${meta?.subTag || ''} ${bi.itemGuid}`.toLowerCase();
      if (!hay.includes(q)) return false;
    }
    return true;
  });
  const cells = worn && state.snapshot?.inWorld ? wornSlots(state.snapshot, filtered) : filtered;
  if ((worn || state.bagFilterId === 1) && state.selectedBagRef && !cells.some(item => bagRefKey(item) === state.selectedBagRef)) {
    state.selectedBagRef = null;
    closeQtyPopover();
  }
  $('bagCountBadge').textContent = worn ? `${cells.filter(Boolean).length} / ${cells.length}` : `${filtered.length} / ${bag.length}`;
  if (!cells.length) {
    clearEl(grid);
    grid.appendChild(el('div', { className: 'inv-empty', textContent: bag.length === 0 ? t('背包为空或未进入游戏', 'Bag empty or not in world') : t('无匹配物品', 'No matching items') }));
    return;
  }
  const selFrameUrl = spriteUrl('SlotSelectedFrame');
  const eqBadgeUrl = spriteUrl('SlotEquippedBadge');
  const exaltUrl = spriteUrl('SlotExaltedIndicator');
  const frag = document.createDocumentFragment();
  for (const [index, bi] of cells.entries()) {
    if (!bi) { frag.appendChild(emptyWornSlot(index)); continue; }
    const key = bagRefKey(bi);
    const meta = api.itemsByGuid.get(String(bi.itemGuid));
    const isSel = key === state.selectedBagRef;
    const bgUrl = spriteUrl(rarityBgSprite(bi.rarity));
    const iconUrl = meta ? itemIconUrl(meta.icon) : '';
    const hasExalt = Array.isArray(bi.affixes) && bi.affixes.some((a) => (a.exaltStacks || 0) > 0);
    const { stackable } = itemCapabilities(meta, bi);
    const name = meta ? itemDisplayName(meta) : `#${String(bi.itemGuid).slice(-6)}`;
    frag.appendChild(el('button', {
      type: 'button',
      className: `inv-slot rar-${clamp(bi.rarity, 0, 3)}`,
      role: 'gridcell',
      title: `${name} (${rarityName(bi.rarity)}, Lv.${bi.level})`,
      'aria-selected': isSel ? 'true' : 'false',
      style: bgUrl ? { backgroundImage: `url("${bgUrl}")` } : {},
      onclick: () => {
        const wasSel = state.selectedBagRef === key;
        state.selectedBagRef = key;
        syncDraftFromSelectedBagItem(true);
        renderBagGrid();
        renderInspector();
        renderActiveAffixes();
        if (wasSel && stackable) {
          openQtyPopover(bi, meta);
        } else {
          closeQtyPopover();
        }
      },
      ondblclick: () => { if (stackable) openQtyPopover(bi, meta); },
    }, [
      iconUrl ? el('img', { className: 'inv-slot-icon', src: iconUrl, alt: name, loading: 'lazy' }) : el('span', { className: 'inv-slot-fallback', textContent: name }),
      !worn && bi.equipped && eqBadgeUrl ? el('img', { className: 'inv-slot-eq-badge', src: eqBadgeUrl, alt: '' }) : null,
      hasExalt && exaltUrl ? el('img', { className: 'inv-slot-exalt', src: exaltUrl, alt: '' }) : null,
      worn && index < 6 && bi.level ? el('span', { className: 'worn-level', textContent: String(bi.level) }) : null,
      !worn && !stackable && bi.level ? el('span', { className: 'inv-slot-lvl', textContent: `L${bi.level}` }) : null,
      !worn && (stackable || bi.count > 1) ? el('span', { className: 'inv-slot-count', textContent: String(bi.count || 1) }) : null,
      selFrameUrl ? el('img', { className: 'inv-slot-sel-frame', src: selFrameUrl, alt: '', 'aria-hidden': 'true' }) : null,
    ]));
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

async function ensurePcForgeRules() {
  if (state.forgeRules) return state.forgeRules;
  try {
    const base = (api.apiBase || '').replace(/\/+$/, '');
    const res = await fetch(`${base}/forge/forge_rules.json`, { cache: 'default' });
    if (res.ok) {
      state.forgeRules = await res.json();
      const normalMax = Number(state.forgeRules?.meta?.normalMaxItemLevel) || 34;
      const forgeLvlEl = $('inputForgeLvl');
      if (forgeLvlEl && !forgeLvlEl.dataset.userEdited) {
        forgeLvlEl.value = String(normalMax);
      }
      renderSpawnClassFilters();
      renderInspector();
      renderPcGems();
      renderPcRunes();
    }
  } catch { /* fallback to api.items */ }
  return state.forgeRules;
}

function pcMaxLevel() {
  return state.freeMode ? 40 : (Number(state.forgeRules?.meta?.normalMaxItemLevel) || 34);
}

function pcGemNativeLevel(gem) {
  const dl = Number(gem?.dropLevel ?? 1);
  return clamp(Math.floor((dl + 1) / 4), 0, 10);
}

function pcResolveGemEnchGuid(gem, itemMeta) {
  if (!gem) return '0';
  const cat = Number(itemMeta?.cat ?? 0);
  const slotIdx = cat === 0 ? 0 : cat === 1 ? 1 : cat === 3 ? 3 : cat === 2 ? 4 : cat === 5 ? 5 : cat === 4 ? 6 : cat === 6 ? 7 : 0;
  return String(gem.slotEnchMap?.[String(slotIdx)] || gem.slotEnchMap?.['0'] || '0');
}

function renderPcHeroMeters() {
  const s = state.snapshot;
  const modEl = $('pcHeroModMeter');
  const runeEl = $('pcPassiveRuneMeter');
  if (modEl) {
    const cur = Number(s?.heroActiveModifierCount ?? 0);
    const cap = Number(s?.heroModifierCapacity ?? 81);
    modEl.textContent = `${t('效果', 'Mods')} ${cur}/${cap}`;
    modEl.className = `badge mono ${cur >= cap ? 'badge-danger' : cur >= 68 ? 'badge-warn' : 'badge-muted'}`;
  }
  if (runeEl) {
    const pCur = Number(s?.heroPassiveRuneModCount ?? 0);
    const pCap = Number(s?.heroPassiveRuneCapacity ?? 16);
    runeEl.textContent = `${t('被动符文', 'Passives')} ${pCur}/${pCap}`;
    runeEl.className = `badge mono ${pCur > pCap ? 'badge-danger' : pCur >= 13 ? 'badge-warn' : 'badge-muted'}`;
  }
}

function syncDraftFromSelectedBagItem(force = false) {
  const bi = getSelectedBagItem();
  if (!bi) {
    closeQtyPopover();
    state.draftForBagRef = state.draftFacet = null;
    state.draftAffixes = [];
    state.draftGems = [];
    state.draftRunes = [];
    return;
  }
  const key = bagRefKey(bi) + ':' + bi.itemGuid;
  if (state.draftForBagRef !== key) closeQtyPopover();
  if (!force && state.draftForBagRef === key) return;
  state.draftForBagRef = key;
  state.draftAffixes = Array.isArray(bi.affixes)
    ? bi.affixes.filter((a) => a && a.guid && String(a.guid) !== '0').map((a) => ({
        guid: String(a.guid), level: clamp(a.level || 1, 1, 10), exaltStacks: clamp(a.exaltStacks || 0, 0, 3),
      }))
    : [];
  state.draftFacet = bi.facet && bi.facet.guid && String(bi.facet.guid) !== '0'
    ? { guid: String(bi.facet.guid), level: clamp(bi.facet.level || 1, 1, 10), exaltStacks: clamp(bi.facet.exaltStacks || 0, 0, 3) }
    : null;
  state.draftGems = Array.isArray(bi.gems)
    ? bi.gems.filter((g) => g && g.gemGuid && String(g.gemGuid) !== '0').map((g) => {
        const rawLv = g.level ?? g.enchantment?.level;
        const lv = rawLv !== undefined && rawLv !== null ? clamp(rawLv, 0, 10) : 0;
        return {
          gemGuid: String(g.gemGuid),
          enchGuid: String(g.enchGuid || g.enchantment?.guid || '0'),
          level: lv,
          exaltStacks: clamp(g.exaltStacks ?? g.enchantment?.exaltStacks ?? 0, 0, 3),
        };
      })
    : [];
  state.draftRunes = Array.from({ length: 8 }, (_, i) => {
    const found = Array.isArray(bi.runes) ? bi.runes.find((r) => Number(r.slot) === i) : null;
    return {
      slot: i,
      runeGuid: found ? String(found.runeGuid || '0') : '0',
      unlocked: found ? (found.unlocked !== undefined ? Boolean(found.unlocked) : ((Number(found.flags) & 2) !== 0)) : i < 4,
    };
  });
  state.selectedDraftAffixIdx = state.draftAffixes.length > 0 ? 0 : -1;
  $('inputItemLevel').value = String(clamp(bi.level || 1, 1, 40));
  if ($('inputItemCreationLevel')) $('inputItemCreationLevel').value = String(clamp(bi.creationLevel || bi.level || 1, 1, 40));
  if ($('inputItemSeed')) $('inputItemSeed').value = String(Number.isFinite(Number(bi.seed)) ? Math.trunc(Number(bi.seed)) : 0);
  if ($('inputItemDurability')) $('inputItemDurability').value = String(clamp(bi.durability ?? bi.maxDurability ?? 100, 0, 100000));
  $('inputItemCount').value = String(clamp(bi.count || 1, 1, 9999));
  $('inputStoredPot').value = String(clamp(bi.storedPotential || 0, 0, 999));
  $('selectFusionLinks').value = String(clamp(bi.fusionLinks || 0, 0, 2));
}

// A fixed template must not leave its color selected for the next editable item.
function syncFixedRarity(select, fixed, value) {
  if (fixed) {
    if (!select.disabled) select.dataset.previousRarity = select.value;
    select.value = String(value ?? '');
  } else if (select.disabled) {
    select.value = select.dataset.previousRarity ?? '0';
  }
  select.disabled = !!fixed;
}

function renderInspector() {
  renderPcHeroMeters();
  const bi = getSelectedBagItem();
  const slotBox = $('inspectorSlot'), iconEl = $('inspectorIcon'), nameEl = $('inspectorName'), rarBadge = $('inspectorRarityBadge');
  const subEl = $('inspectorSub'), metaEl = $('inspectorMeta'), capNoteEl = $('inspectorCapNote');
  const lvlIn = $('inputItemLevel'), rarSel = $('selectItemRarity'), cntIn = $('inputItemCount');
  const btnStats = $('btnItemStatsApply'), btnRepair = $('btnItemRepair');
  const sockSel = $('selectPotSockets'), lblSock = $('lblSockets'), linkSel = $('selectFusionLinks'), potIn = $('inputStoredPot'), btnPot = $('btnPotentialApply');

  const meta = bi && api.itemsByGuid.get(String(bi.itemGuid));
  const cap = itemCapabilities(meta, bi || {});
  const free = Boolean(state.freeMode);
  const maxLv = pcMaxLevel();
  const lvlLabel = document.querySelector('label[for="inputItemLevel"]');
  if (lvlLabel) lvlLabel.textContent = t(`等级 (1–${maxLv})`, `Level (1–${maxLv})`);
  const clvlLabel = document.querySelector('label[for="inputItemCreationLevel"]');
  if (clvlLabel) clvlLabel.textContent = t(`生成等级 (1–${maxLv})`, `Creation Lv (1–${maxLv})`);
  if (lvlIn) lvlIn.max = String(maxLv);
  if ($('inputItemCreationLevel')) $('inputItemCreationLevel').max = String(maxLv);
  if ($('inputSpawnLvl')) $('inputSpawnLvl').max = String(maxLv);
  if ($('inputForgeLvl') && state.forgeRules) $('inputForgeLvl').max = String(maxLv);
  const unsupportedTool = cap.tool && !cap.enchantable;
  $('btnAffixApply').disabled = $('btnForgeGodRoll').disabled = !bi || !state.snapshot?.writeAllowed || unsupportedTool;
  if ($('btnPcGemsApply')) $('btnPcGemsApply').disabled = !bi || !state.snapshot?.writeAllowed || !cap.canHaveGems;
  if ($('btnPcRunesApply')) $('btnPcRunesApply').disabled = !bi || !state.snapshot?.writeAllowed || !cap.canHaveRunes;
  if ($('btnItemAdvApply')) $('btnItemAdvApply').disabled = !bi || !state.snapshot?.writeAllowed;
  $('btnAffixAdd').disabled = $('btnAffixReplace').disabled = unsupportedTool;
  $('btnAffixSetFacet').disabled = $('btnFacetClear').disabled = cap.tool;
  $('selectForgeSlots').disabled = $('selectForgeLinks').disabled = cap.tool || (!free && !!meta?.isUnique);
  const forgeRarity = $('selectForgeRar');
  syncFixedRarity(forgeRarity, !free && meta?.isUnique, bi?.rarity);
  for (const option of forgeRarity.options) option.disabled = !free && cap.tool && Number(option.value) > cap.maxRarity;
  if (!free && cap.tool && cap.canSetRarity && Number(forgeRarity.value) > cap.maxRarity) forgeRarity.value = String(cap.maxRarity);

  if (!bi) {
    slotBox.style.backgroundImage = ''; iconEl.hidden = true;
    nameEl.textContent = t('请从左侧背包选择物品', 'Select an item from the bag');
    rarBadge.textContent = '—'; rarBadge.className = 'badge badge-muted';
    subEl.textContent = '—'; metaEl.textContent = '—'; capNoteEl.textContent = '';
    lvlIn.disabled = rarSel.disabled = cntIn.disabled = btnStats.disabled = btnRepair.disabled = true;
    sockSel.disabled = linkSel.disabled = potIn.disabled = btnPot.disabled = true;
    return;
  }
  const { stackable } = cap;
  const bgUrl = spriteUrl(rarityBgSprite(bi.rarity));
  slotBox.style.backgroundImage = bgUrl ? `url("${bgUrl}")` : '';
  const iconUrl = meta ? itemIconUrl(meta.icon) : '';
  if (iconUrl) { iconEl.src = iconUrl; iconEl.hidden = false; } else iconEl.hidden = true;
  nameEl.textContent = meta ? itemDisplayName(meta) : String(bi.itemGuid);
  rarBadge.textContent = rarityName(bi.rarity);
  rarBadge.className = `badge rarity-${clamp(bi.rarity, 0, 3)}`;
  metaEl.textContent = `ref ${bi.refIndex}:${bi.refVersion}`;
  const parts = [];
  if (meta) parts.push(itemCatName(meta.cat));
  if (bi.equipped) parts.push(t('已装备', 'Equipped'));
  if (bi.hasDurability) parts.push(`${t('耐久', 'Dur')} ${bi.durability}/${bi.maxDurability}`);
  subEl.textContent = parts.join(' · ') || '—';

  const maxRar = free ? 3 : (cap.maxRarity !== undefined && cap.maxRarity >= 0 ? Number(cap.maxRarity) : 3);
  clearEl(rarSel);
  for (let r = 0; r <= Math.min(3, maxRar); r++) rarSel.appendChild(el('option', { value: String(r), textContent: rarityName(r) }));
  rarSel.value = String(Math.min(Number(bi.rarity) || 0, maxRar));
  lvlIn.disabled = !cap.stats; rarSel.disabled = free ? !(cap.simEnchantable || cap.canHaveGems) : !cap.canSetRarity; cntIn.disabled = !stackable;
  btnStats.disabled = !state.snapshot?.writeAllowed || !(stackable || cap.stats || cap.canSetRarity || free);
  btnRepair.disabled = !state.snapshot?.writeAllowed || !bi.hasDurability;

  // Potential & Socket capability guardrails (with Deep Free Mode unlocks)
  const notes = [];
  clearEl(sockSel);
  sockSel.onchange = null;
  const isRing = Number(meta?.cat) === 6;
  const isUnique = Boolean(meta?.isUnique);
  const canSock = free ? cap.canHaveGems && !(isUnique && isRing && Number(bi.rarity) !== 0) : (cap.sockets && !isRing);
  if (!canSock) {
    lblSock.textContent = t('宝石槽位 (不可用)', 'Sockets (N/A)');
    sockSel.appendChild(el('option', { value: '0', textContent: '—' })); sockSel.disabled = true;
  } else if (cap.potential && !isUnique) {
    const isWhite = Number(bi.rarity) === 0;
    const minS = free ? 0 : (isWhite ? 1 : 0);
    const maxS = free ? 4 : (isWhite ? 4 : 3);
    lblSock.textContent = t(`潜能槽位 (${minS}–${maxS})`, `Potential Slots (${minS}–${maxS})`);
    for (let s = minS; s <= maxS; s++) sockSel.appendChild(el('option', { value: String(s), textContent: String(s) }));
    sockSel.value = String(clamp(bi.potentialGemSlots ?? minS, minS, maxS)); sockSel.disabled = false;
  } else {
    lblSock.textContent = t('额外槽位 (0–3)', 'Extra Slots (0–3)');
    for (let s = 0; s <= 3; s++) sockSel.appendChild(el('option', { value: String(s), textContent: String(s) }));
    sockSel.value = String(clamp(bi.extraGemSlots ?? 0, 0, 3)); sockSel.disabled = false;
    if (isUnique) {
      const base = isRing ? (Number(bi.rarity) === 0 ? 1 : 0) : ([2, 0, 0, 1][clamp(bi.rarity, 0, 3)] ?? 1);
      notes.push(t(`独特基础孔 ${base} + 额外孔(0–3)：总孔≥2 即为 2 孔 + 1 融合（仅前两孔自动连接）`, `Unique base ${base} + extra (0–3): >=2 sockets gives 2 sockets + 1 link (first pair auto-links)`));
      const showAutoLink = () => { linkSel.value = (!isRing && (base + Number(sockSel.value)) >= 2) ? '1' : '0'; };
      sockSel.onchange = showAutoLink;
      showAutoLink();
    } else {
      notes.push(t('非潜能装备使用额外槽位', 'Non-potential gear uses extra gem slots.'));
    }
  }
  linkSel.disabled = free ? !(cap.potential && !isUnique) : !(cap.potential && cap.links && Number(bi.rarity) === 0);
  potIn.disabled = !cap.potential;
  btnPot.disabled = !state.snapshot?.writeAllowed || (!canSock && !cap.potential);

  if (free && !isUnique && (state.draftAffixes.filter(a => { const m = api.affixesByGuid.get(a.guid); return !m || (m.enchType !== 1 && m.enchType !== 2); }).length + Number(sockSel.value || 0)) > 4) {
    notes.push(t('⚠ 普通词条+宝石孔>4：切勿在游戏内 NPC 处降回白装（用修改器还原）', '⚠ Regular+Sockets>4: do NOT convert to White at NPC'));
  } else if (!free && cap.potential && !cap.links) {
    notes.push(t('副手/特殊部位原版不支持融合（开深度自由可解锁）', 'Offhand fusion requires Deep Free mode'));
  } else if (!free && cap.potential && cap.links && Number(bi.rarity) !== 0) {
    notes.push(t('原版仅白色装备可设融合（开深度自由可解锁）', 'Blue/Purple fusion requires Deep Free mode'));
  }
  if (!free && cap.maxRarity >= 0 && cap.maxRarity < 3) {
    notes.push(t(`原版安全品质上限：${rarityName(cap.maxRarity)}`, `Vanilla max rarity: ${rarityName(cap.maxRarity)}`));
  }
  capNoteEl.textContent = notes.join(' · ');
}

function renderSpawnClassFilters() {
  const wcSel = $('selectSpawnWeaponClass');
  const ccSel = $('selectSpawnCharClass');
  if (wcSel) {
    const prev = String(state.spawnWeaponClass);
    clearEl(wcSel);
    wcSel.appendChild(el('option', { value: '-1', textContent: t('武器类型: 全部', 'WeaponClass: All') }));
    const labels = state.forgeRules?.meta?.weaponClassLabels || {};
    const seen = new Set();
    for (const it of api.items) { if (it.weaponClass > 0) seen.add(Number(it.weaponClass)); }
    for (const wc of [...seen].sort((a, b) => a - b)) {
      const l = labels[String(wc)];
      wcSel.appendChild(el('option', { value: String(wc), textContent: l ? (getLang() === 'en' ? l.en : l.zh) : `WeaponClass #${wc}` }));
    }
    wcSel.value = [...wcSel.options].some(o => o.value === prev) ? prev : '-1';
  }
  if (ccSel) {
    const prev = String(state.spawnCharClass);
    clearEl(ccSel);
    ccSel.appendChild(el('option', { value: '-1', textContent: t('职业流派: 全部', 'CharClass: All') }));
    const seen = new Set();
    for (const it of api.items) { if (it.charClass > 0) seen.add(Number(it.charClass)); }
    for (const cc of [...seen].sort((a, b) => a - b)) {
      const c = api.classesById.get(cc);
      const lbl = c ? (getLang() === 'en' ? (c.nameEn || c.nameZh) : (c.nameZh || c.nameEn)) : t(`职业 #${cc}`, `Class #${cc}`);
      ccSel.appendChild(el('option', { value: String(cc), textContent: lbl }));
    }
    ccSel.value = [...ccSel.options].some(o => o.value === prev) ? prev : '-1';
  }
}

function renderSpawnCatalog() {
  const listEl = $('spawnList');
  const selected = api.itemsByGuid.get(state.selectedCatalogGuid);
  syncFixedRarity($('selectSpawnRarity'), !state.freeMode && selected?.isUnique, selected?.uniqueRarity);
  $('chkSpawnRarity').disabled = !state.freeMode && !!selected?.isUnique;
  if (!state.freeMode && selected?.isUnique) $('chkSpawnRarity').checked = false;
  const q = state.spawnSearch.trim().toLowerCase();
  const filtered = api.items.filter((it) => {
    if (state.spawnCat >= 0 && Number(it.cat) !== state.spawnCat) return false;
    if (state.spawnWeaponClass >= 0 && Number(it.weaponClass ?? 0) !== state.spawnWeaponClass) return false;
    if (state.spawnCharClass >= 0 && Number(it.charClass ?? 0) !== state.spawnCharClass) return false;
    if (q && !`${it.nameZh || ''} ${it.nameEn || ''} ${it.subTag || ''} ${it.guid}`.toLowerCase().includes(q)) return false;
    return true;
  });
  const shown = filtered.slice(0, state.spawnLimit);
  $('spawnCountHint').textContent = t(`显示 ${shown.length} / ${filtered.length} 件`, `Showing ${shown.length} / ${filtered.length}`);
  $('btnSpawnMore').hidden = shown.length >= filtered.length;
  const frag = document.createDocumentFragment();
  for (const it of shown) {
    const iconUrl = itemIconUrl(it.icon);
    const fixed = it.isUnique ? it.uniqueRarity : null;
    frag.appendChild(el('button', {
      type: 'button', className: 'catalog-row', role: 'option',
      'aria-selected': state.selectedCatalogGuid === String(it.guid) ? 'true' : 'false',
      onclick: () => { state.selectedCatalogGuid = String(it.guid); renderSpawnCatalog(); },
    }, [
      iconUrl ? el('img', { className: 'catalog-row-icon', src: iconUrl, alt: '', loading: 'lazy' }) : el('span', { className: 'catalog-row-icon' }),
      el('div', { className: 'catalog-row-main' }, [
        el('span', { className: 'catalog-row-name', textContent: itemDisplayName(it) }),
        el('span', { className: 'catalog-row-meta', textContent: `${itemCatName(it.cat)} · Lv.${it.dropLevel || 1}${it.subTag ? ` · ${it.subTag}` : ''}` }),
      ]),
      fixed != null ? el('span', { className: `badge rarity-${fixed}`, textContent: rarityName(fixed) }) : null,
      el('span', { className: 'hint mono', textContent: String(it.guid).slice(-6) }),
    ]));
  }
  clearEl(listEl);
  listEl.appendChild(frag);
}

function tierBadgeClass(level) {
  if (level >= 9) return 'tier-gold';
  if (level >= 6) return 'tier-plague';
  return 'tier-blue';
}

function renderActiveAffixes() {
  const listEl = $('activeAffixList');
  const bi = getSelectedBagItem();
  const meta = bi && api.itemsByGuid.get(String(bi.itemGuid));
  const cap = itemCapabilities(meta, bi || {});
  const maxAffixDisplay = (!state.freeMode && cap.tool)
    ? (Number(bi?.rarity) === 1 ? 3 : (Number(bi?.rarity) === 2 ? 5 : 3))
    : 6;
  $('affixSlotCount').textContent = `${state.draftAffixes.length} / ${maxAffixDisplay}`;
  const facetNameEl = $('facetName');
  if (state.draftFacet && state.draftFacet.guid && state.draftFacet.guid !== '0') {
    const fMeta = api.affixesByGuid.get(String(state.draftFacet.guid));
    facetNameEl.textContent = fMeta ? affixDisplayName(fMeta) : state.draftFacet.guid;
  } else facetNameEl.textContent = t('无刻面', 'None');

  if (!state.draftAffixes.length) {
    clearEl(listEl);
    listEl.appendChild(el('div', { className: 'hint', style: { padding: '12px', textAlign: 'center' }, textContent: t('当前无词条，请从下方词条库添加', 'No affixes — add from the library below') }));
    return;
  }

  const frag = document.createDocumentFragment();
  state.draftAffixes.forEach((af, idx) => {
    const meta = api.affixesByGuid.get(String(af.guid));
    const stars = af.exaltStacks > 0 ? '★'.repeat(af.exaltStacks) : '';
    frag.appendChild(el('div', {
      className: `active-affix-row${idx === state.selectedDraftAffixIdx ? ' selected' : ''}`,
      onclick: () => { state.selectedDraftAffixIdx = idx; renderActiveAffixes(); },
    }, [
      el('div', { className: 'truncate' }, [
        el('span', { className: `tier-pip ${tierBadgeClass(af.level)}`, textContent: `T${af.level}` }),
        el('span', { textContent: meta ? affixDisplayName(meta) : af.guid }),
        stars ? el('span', { className: 'exalt-stars', textContent: stars }) : null,
      ]),
      el('label', { className: 'affix-ctrl', onclick: (e) => e.stopPropagation() }, ['T', el('input', {
        type: 'number', className: 'input mono', min: '1', max: '10', value: String(af.level),
        onchange: (e) => { af.level = clamp(e.target.value, 1, 10); renderActiveAffixes(); },
      })]),
      el('label', { className: 'affix-ctrl', onclick: (e) => e.stopPropagation() }, ['★', el('input', {
        type: 'number', className: 'input mono', min: '0', max: '3', value: String(af.exaltStacks),
        onchange: (e) => { af.exaltStacks = clamp(e.target.value, 0, 3); renderActiveAffixes(); },
      })]),
      el('button', {
        type: 'button', className: 'btn btn-xs', 'aria-label': t('移除', 'Remove'),
        onclick: (e) => {
          e.stopPropagation();
          state.draftAffixes.splice(idx, 1);
          if (state.selectedDraftAffixIdx >= state.draftAffixes.length) state.selectedDraftAffixIdx = state.draftAffixes.length - 1;
          renderActiveAffixes();
        },
      }, svgIcon('close', 'ui-svg ui-svg-sm')),
    ]));
  });
  clearEl(listEl);
  listEl.appendChild(frag);
}

function renderAffixCatalog() {
  const listEl = $('affixCatalogList');
  const q = state.affixSearch.trim().toLowerCase();
  const filtered = api.affixes.filter((af) => {
    if (state.affixType >= 0 && Number(af.enchType) !== state.affixType) return false;
    if (q && !`${af.nameZh || ''} ${af.nameEn || ''} ${af.internalName || ''} ${af.guid}`.toLowerCase().includes(q)) return false;
    return true;
  });
  const shown = filtered.slice(0, state.affixLimit);
  $('affixCatalogCount').textContent = t(`显示 ${shown.length} / ${filtered.length} 条`, `Showing ${shown.length} / ${filtered.length}`);
  $('btnAffixMore').hidden = shown.length >= filtered.length;
  const frag = document.createDocumentFragment();
  for (const af of shown) {
    frag.appendChild(el('button', {
      type: 'button', className: 'catalog-row', role: 'option',
      'aria-selected': state.selectedCatalogAffixGuid === String(af.guid) ? 'true' : 'false',
      onclick: () => { state.selectedCatalogAffixGuid = String(af.guid); renderAffixCatalog(); },
    }, [
      el('span', { className: 'badge badge-muted', textContent: affixTypeName(af.enchType) }),
      el('div', { className: 'catalog-row-main' }, [
        el('span', { className: 'catalog-row-name', textContent: affixDisplayName(af) }),
        el('span', { className: 'catalog-row-meta', textContent: af.internalName || af.guid }),
      ]),
    ]));
  }
  clearEl(listEl);
  listEl.appendChild(frag);
}

function renderPcGems() {
  const activeBox = $('pcActiveGemsList');
  const famBox = $('pcGemFamilyGrid');
  if (!activeBox || !famBox) return;
  const bi = getSelectedBagItem();
  const itemMeta = bi ? api.itemsByGuid.get(String(bi.itemGuid)) : null;
  if ($('pcGemSlotCount')) $('pcGemSlotCount').textContent = `${state.draftGems.length} / 4`;

  clearEl(activeBox);
  if (!state.draftGems.length) {
    activeBox.appendChild(el('div', {
      className: 'hint',
      style: { padding: '8px', textAlign: 'center' },
      textContent: t('当前无已镶嵌宝石，点下方 21 系宝石快速添加', 'No socketed gems — pick from the 21 families below'),
    }));
  } else {
    state.draftGems.forEach((gm, idx) => {
      const gMeta = state.forgeRules?.gems?.[gm.gemGuid] || api.itemsByGuid.get(gm.gemGuid);
      const natLv = gMeta ? pcGemNativeLevel(gMeta) : clamp(gm.level ?? 0, 0, 10);
      gm.level = natLv;
      const gName = gMeta ? (getLang() === 'en' ? (gMeta.nameEn || gMeta.nameZh) : (gMeta.nameZh || gMeta.nameEn)) : `Gem #${gm.gemGuid.slice(-6)}`;
      const tierSel = el('select', {
        className: 'input input-xs',
        title: t('切换宝石品阶（永久保存）', 'Switch gem tier (persists on reload)'),
        onchange: (e) => {
          const nextGuid = e.target.value;
          const nextMeta = state.forgeRules?.gems?.[nextGuid];
          if (nextMeta) {
            const oldDef = pcResolveGemEnchGuid(gMeta, itemMeta);
            const isCustom = gm.enchGuid && gm.enchGuid !== '0' && oldDef !== '0' && gm.enchGuid !== oldDef;
            gm.gemGuid = String(nextMeta.guid);
            gm.level = pcGemNativeLevel(nextMeta);
            if (!isCustom) gm.enchGuid = pcResolveGemEnchGuid(nextMeta, itemMeta);
            renderPcGems();
          }
        },
      });
      if (gMeta?.chippedGuid && gMeta?.mottledGuid && gMeta?.clearGuid) {
        for (const [gid, lbl] of [[gMeta.chippedGuid, t('碎 T0', 'Chip T0')], [gMeta.mottledGuid, t('斑 T5', 'Mot T5')], [gMeta.clearGuid, t('纯 T10', 'Clr T10')]]) {
          tierSel.appendChild(el('option', { value: String(gid), textContent: lbl }));
        }
        tierSel.value = String(gm.gemGuid);
      } else {
        tierSel.appendChild(el('option', { value: String(gm.gemGuid), textContent: `T${natLv}` }));
        tierSel.disabled = true;
      }
      activeBox.appendChild(el('div', { className: 'active-affix-row' }, [
        el('div', { className: 'truncate' }, [
          el('span', { className: 'badge badge-muted mono', textContent: `#${idx + 1}` }),
          el('span', { textContent: ` ${gName}` }),
        ]),
        tierSel,
        el('label', { className: 'affix-ctrl' }, ['★', el('input', {
          type: 'number', className: 'input mono', min: '0', max: '3', value: String(gm.exaltStacks ?? 0),
          onchange: (e) => { gm.exaltStacks = clamp(e.target.value, 0, 3); e.target.value = String(gm.exaltStacks); },
        })]),
        el('button', {
          type: 'button', className: 'btn btn-xs', 'aria-label': t('卸下', 'Remove'),
          onclick: () => { state.draftGems.splice(idx, 1); renderPcGems(); },
        }, svgIcon('close', 'ui-svg ui-svg-sm')),
      ]));
    });
  }

  clearEl(famBox);
  const q = state.pcGemSearch.trim().toLowerCase();
  const rawGems = state.forgeRules?.gems
    ? Object.values(state.forgeRules.gems)
    : api.items.filter((it) => Number(it.cat) === 8);
  const families = new Map();
  for (const g of rawGems) {
    const hay = `${g.nameZh || ''} ${g.nameEn || ''} ${g.familyName || ''} ${g.guid || ''}`.toLowerCase();
    if (q && !hay.includes(q)) continue;
    const fk = String(g.familyName || g.familyFlags || g.guid);
    if (!families.has(fk)) families.set(fk, []);
    families.get(fk).push(g);
  }
  if ($('pcGemCatalogCount')) $('pcGemCatalogCount').textContent = String(families.size);
  for (const [famKey, list] of families.entries()) {
    list.sort((a, b) => Number(a.dropLevel ?? 0) - Number(b.dropLevel ?? 0));
    const rep = list[list.length - 1];
    const card = el('div', { className: 'pc-gem-card' }, [
      el('div', { className: 'pc-gem-card-title', textContent: getLang() === 'en' ? (rep.familyName || rep.nameEn || famKey) : (rep.nameZh || rep.familyName || famKey) }),
    ]);
    const row = el('div', { className: 'pc-gem-tier-btns' });
    for (const g of list) {
      const natLv = pcGemNativeLevel(g);
      const tierLabel = natLv === 0 ? t('碎 T0', 'Chip T0') : natLv === 5 ? t('斑 T5', 'Mot T5') : `T${natLv}`;
      row.appendChild(el('button', {
        type: 'button',
        className: 'btn btn-xs',
        title: getLang() === 'en' ? (g.nameEn || g.nameZh) : (g.nameZh || g.nameEn),
        textContent: tierLabel,
        onclick: () => {
          if (state.draftGems.length >= 4) { showToast(t('最多 4 颗宝石', 'Max 4 gems'), false); return; }
          state.draftGems.push({
            gemGuid: String(g.guid),
            enchGuid: pcResolveGemEnchGuid(g, itemMeta),
            level: natLv,
            exaltStacks: 0,
          });
          renderPcGems();
        },
      }));
    }
    card.appendChild(row);
    famBox.appendChild(card);
  }
}

function renderPcRunes() {
  const slotsBox = $('pcRuneSlotsList');
  const catBox = $('pcRuneCatalogList');
  if (!slotsBox || !catBox) return;
  const bi = getSelectedBagItem();
  const itemMeta = bi ? api.itemsByGuid.get(String(bi.itemGuid)) : null;
  if (!state.draftRunes.length) {
    state.draftRunes = Array.from({ length: 8 }, (_, i) => ({ slot: i, runeGuid: '0', unlocked: i < 4 }));
  }
  const filled = state.draftRunes.filter((r) => r.runeGuid && r.runeGuid !== '0').length;
  if ($('pcRuneSlotSummary')) $('pcRuneSlotSummary').textContent = `${filled} / 8`;
  const hudNote = $('pcRuneHudNote');
  if (hudNote) {
    const is1H = itemMeta && !itemMeta.isTwoHanded && Number(itemMeta.cat) <= 1;
    hudNote.hidden = !is1H;
    hudNote.textContent = t('提示：单手武器槽位 5–8 可写入，但游戏内单手技能 HUD 可能仅显示前 4 槽。', 'Note: 1H slots 5–8 save cleanly, but in-game 1H HUD may only show slots 1–4.');
  }

  clearEl(slotsBox);
  state.draftRunes.forEach((slotObj, idx) => {
    const rMeta = slotObj.runeGuid !== '0'
      ? (state.forgeRules?.runes?.[slotObj.runeGuid] || api.itemsByGuid.get(slotObj.runeGuid))
      : null;
    const rName = rMeta
      ? (getLang() === 'en' ? (rMeta.nameEn || rMeta.nameZh) : (rMeta.nameZh || rMeta.nameEn))
      : (slotObj.unlocked ? t('空槽位', 'Empty') : t('未解锁', 'Locked'));
    slotsBox.appendChild(el('div', {
      className: `active-affix-row${state.selectedRuneSlot === idx ? ' selected' : ''}`,
      onclick: () => { state.selectedRuneSlot = idx; renderPcRunes(); },
    }, [
      el('div', { className: 'truncate' }, [
        el('span', { className: 'badge badge-muted mono', textContent: `#${idx + 1}` }),
        el('span', { textContent: ` ${rName}` }),
        rMeta?.hasEquippedModifier ? el('span', { className: 'badge badge-warn', textContent: t('被动', 'Passive') }) : null,
      ]),
      el('button', {
        type: 'button', className: 'btn btn-xs', textContent: '↑', disabled: idx === 0,
        onclick: (e) => {
          e.stopPropagation();
          const p = state.draftRunes[idx - 1];
          const c = state.draftRunes[idx];
          [p.runeGuid, c.runeGuid] = [c.runeGuid, p.runeGuid];
          [p.unlocked, c.unlocked] = [c.unlocked, p.unlocked];
          state.selectedRuneSlot = idx - 1;
          renderPcRunes();
        },
      }),
      el('button', {
        type: 'button', className: 'btn btn-xs', textContent: '↓', disabled: idx === 7,
        onclick: (e) => {
          e.stopPropagation();
          const n = state.draftRunes[idx + 1];
          const c = state.draftRunes[idx];
          [n.runeGuid, c.runeGuid] = [c.runeGuid, n.runeGuid];
          [n.unlocked, c.unlocked] = [c.unlocked, n.unlocked];
          state.selectedRuneSlot = idx + 1;
          renderPcRunes();
        },
      }),
      el('button', {
        type: 'button', className: 'btn btn-xs', textContent: slotObj.unlocked ? '🔓' : '🔒',
        title: slotObj.unlocked ? t('已解锁（点此锁定）', 'Unlocked') : t('已锁定（点此解锁）', 'Locked'),
        onclick: (e) => { e.stopPropagation(); slotObj.unlocked = !slotObj.unlocked; renderPcRunes(); },
      }),
      el('button', {
        type: 'button', className: 'btn btn-xs', textContent: '×',
        'aria-label': t('清空', 'Clear'),
        onclick: (e) => { e.stopPropagation(); slotObj.runeGuid = '0'; renderPcRunes(); },
      }),
    ]));
  });

  clearEl(catBox);
  const q = state.pcRuneSearch.trim().toLowerCase();
  const rawRunes = state.forgeRules?.runes
    ? Object.values(state.forgeRules.runes)
    : api.items.filter((it) => Number(it.cat) === 7);
  const filtered = rawRunes.filter((r) => {
    if (!q) return true;
    return `${r.nameZh || ''} ${r.nameEn || ''} ${r.descZh || ''} ${r.descEn || ''} ${r.guid || ''}`.toLowerCase().includes(q);
  });
  if ($('pcRuneCatalogCount')) $('pcRuneCatalogCount').textContent = String(filtered.length);
  const frag = document.createDocumentFragment();
  for (const r of filtered.slice(0, 100)) {
    frag.appendChild(el('button', {
      type: 'button',
      className: 'catalog-row',
      onclick: () => {
        const s = state.draftRunes[state.selectedRuneSlot];
        if (s) { s.runeGuid = String(r.guid); s.unlocked = true; }
        renderPcRunes();
      },
    }, [
      el('div', { className: 'catalog-row-main' }, [
        el('span', { className: 'catalog-row-name', textContent: getLang() === 'en' ? (r.nameEn || r.nameZh || r.guid) : (r.nameZh || r.nameEn || r.guid) }),
        el('span', { className: 'catalog-row-meta', textContent: (r.hasEquippedModifier ? `[${t('被动', 'Passive')}] ` : '') + (getLang() === 'en' ? (r.descEn || '') : (r.descZh || '')) }),
      ]),
    ]));
  }
  catBox.appendChild(frag);
}

// ---- Loadouts (Build Presets / One-Click Swap) ----
async function refreshLoadouts() {
  try {
    await api.getLoadouts();
    state.lastLoadoutsListSig = '';
    renderLoadouts();
  } catch { /* ignore */ }
}

function clearPendingLoadoutDelete() {
  if (state.pendingDeleteLoadoutTimer) {
    clearTimeout(state.pendingDeleteLoadoutTimer);
    state.pendingDeleteLoadoutTimer = null;
  }
  state.pendingDeleteLoadoutId = '';
}

function renderLoadouts() {
  const listEl = $('loadoutsList');
  if (!listEl) return;
  const s = state.snapshot;
  const isSolo = canEditRealm(s);
  const swapState = loadoutSwapState(s, isSolo);

  const badge = $('loadoutStatusBadge');
  if (badge) {
    badge.textContent = swapState.badgeText;
    badge.className = `badge ${swapState.badgeCls}`;
  }

  const handEl = $('loLiveHand');
  if (handEl) {
    const idx = Number(s?.activeHandIndex);
    handEl.textContent = s?.inWorld && Number.isInteger(idx) && idx >= 0 && idx <= 2 ? `#${idx + 1}` : '—';
  }
  const coresEl = $('loLiveCores');
  if (coresEl) coresEl.textContent = s?.inWorld ? `${countNonZeroGuids(s.equippedCores)}/6` : '—';
  const runesEl = $('loLiveRunes');
  if (runesEl) runesEl.textContent = s?.inWorld ? `${countNonZeroGuids(s.utilityRunes)}/8` : '—';
  const traitsEl = $('loLiveTraits');
  if (traitsEl) traitsEl.textContent = s?.inWorld ? `${countNonZeroGuids(s.classTraits)}/6` : '—';
  const combatPill = $('loCombatPill');
  if (combatPill) combatPill.hidden = !(s?.inWorld && s.inCombat);

  const noticeEl = $('loadoutNotice');
  if (noticeEl) {
    if (swapState.reason) {
      noticeEl.textContent = swapState.reason;
      noticeEl.className = `loadout-notice${s?.inCombat ? ' is-danger' : ''}`;
      noticeEl.hidden = false;
    } else {
      noticeEl.hidden = true;
    }
  }

  const loadouts = Array.isArray(api.loadouts) ? api.loadouts : [];
  if (state.selectedLoadoutId && !loadouts.some((x) => x.id === state.selectedLoadoutId)) {
    state.selectedLoadoutId = '';
  }
  const selectedLo = loadouts.find((x) => x.id === state.selectedLoadoutId) || null;

  const saveBtn = $('btnLoadoutSave');
  if (saveBtn) {
    saveBtn.disabled = state.loadoutBusy || !s?.inWorld;
    saveBtn.title = s?.inWorld
      ? t('保存当前装备、核心、符文与职业特质为新方案', 'Save current gear, cores, runes & traits as a new loadout')
      : t('进入游戏世界后可保存当前配装', 'Enter the game world to save current loadout');
  }
  const overwriteBtn = $('btnLoadoutOverwrite');
  if (overwriteBtn) {
    overwriteBtn.hidden = !selectedLo;
    overwriteBtn.disabled = state.loadoutBusy || !s?.inWorld || !selectedLo;
    if (selectedLo) {
      overwriteBtn.title = t(`用当前配装覆盖「${selectedLo.name}」`, `Overwrite "${selectedLo.name}" with current build`);
    }
  }

  const listSig = [
    getLang(),
    swapState.canSwap ? 1 : 0,
    swapState.reason,
    state.loadoutBusy ? 1 : 0,
    state.selectedLoadoutId,
    state.pendingDeleteLoadoutId,
    api.classes.length,
    loadouts.map((lo) => `${lo.id}|${lo.name}|${lo.boundClassId}|${lo.activeHandIndex}|${lo.equipmentCount}|${lo.coreCount}|${lo.runeCount}|${lo.traitCount}|${lo.updatedAt || ''}`).join(';'),
  ].join('::');
  if (listSig === state.lastLoadoutsListSig) return;
  state.lastLoadoutsListSig = listSig;

  clearEl(listEl);
  if (!loadouts.length) {
    listEl.appendChild(el('div', {
      className: 'loadout-empty',
      textContent: t('暂无已保存的配装方案 · 输入名称并点击「保存当前」即可创建', 'No saved loadouts yet — enter a name and click "Save Current"'),
    }));
    return;
  }

  const frag = document.createDocumentFragment();
  for (const lo of loadouts) {
    const selected = lo.id === state.selectedLoadoutId;
    const confirmingDel = lo.id === state.pendingDeleteLoadoutId;
    const boundCls = Number(lo.boundClassId) > 0 ? api.classesById.get(Number(lo.boundClassId)) : null;
    const clsName = boundCls ? (getLang() === 'en' ? (boundCls.nameEn || boundCls.nameZh) : (boundCls.nameZh || boundCls.nameEn)) : '';
    const updatedStr = formatLoadoutUpdatedAt(lo.updatedAt);
    const metaParts = [loadoutCountsLabel(lo)];
    if (clsName) metaParts.push(clsName);
    if (updatedStr) metaParts.push(updatedStr);

    const row = el('div', {
      className: `loadout-row${selected ? ' is-selected' : ''}`,
      role: 'option',
      'aria-selected': selected ? 'true' : 'false',
    }, [
      el('button', {
        type: 'button',
        className: 'loadout-row-select',
        onclick: () => {
          state.selectedLoadoutId = selected ? '' : lo.id;
          const inp = $('inputLoadoutName');
          if (!selected && inp && !inp.value.trim()) inp.value = lo.name || '';
          playSfx('tap');
          renderLoadouts();
        },
      }, [
        boundCls ? el('img', {
          className: 'loadout-crest',
          src: classIconUrl(boundCls.classId, boundCls.icon),
          alt: '',
          'aria-hidden': 'true',
        }) : null,
        el('div', { className: 'loadout-row-body' }, [
          el('div', { className: 'loadout-row-head' }, [
            el('span', { className: 'loadout-row-name', textContent: lo.name || lo.id }),
            el('span', { className: 'badge badge-muted mono', textContent: loadoutHandLabel(lo.activeHandIndex) }),
          ]),
          el('span', { className: 'loadout-row-meta', textContent: metaParts.join(' · ') }),
        ]),
      ]),
      el('div', { className: 'loadout-row-actions' }, [
        el('button', {
          type: 'button',
          className: 'btn btn-xs btn-primary',
          disabled: state.loadoutBusy || !swapState.canSwap,
          title: swapState.canSwap
            ? t(`一键切换配装「${lo.name}」`, `Swap to "${lo.name}"`)
            : swapState.reason,
          textContent: t('一键切换', 'Swap'),
          onclick: async () => {
            if (!state.snapshot || !loadoutSwapState(state.snapshot, canEditRealm(state.snapshot)).canSwap) return;
            state.loadoutBusy = true;
            renderLoadouts();
            playSfx('primary');
            try {
              const res = await api.applyLoadout({
                revision: state.snapshot.worldRevision,
                id: lo.id,
              });
              if (res?.message) showToast(res.message, true);
            } catch { /* toast from api */ } finally {
              state.loadoutBusy = false;
              renderLoadouts();
            }
          },
        }),
        el('button', {
          type: 'button',
          className: `btn btn-xs ${confirmingDel ? 'btn-danger' : ''}`,
          disabled: state.loadoutBusy,
          title: confirmingDel
            ? t('再次点击确认删除该配装', 'Click again to confirm delete')
            : t('删除该配装方案', 'Delete this loadout'),
          textContent: confirmingDel ? t('确认删除?', 'Confirm?') : t('删除', 'Delete'),
          onclick: async () => {
            if (!confirmingDel) {
              clearPendingLoadoutDelete();
              state.pendingDeleteLoadoutId = lo.id;
              state.pendingDeleteLoadoutTimer = setTimeout(() => {
                state.pendingDeleteLoadoutId = '';
                state.pendingDeleteLoadoutTimer = null;
                renderLoadouts();
              }, 3500);
              playSfx('tap');
              renderLoadouts();
              return;
            }
            clearPendingLoadoutDelete();
            state.loadoutBusy = true;
            renderLoadouts();
            try {
              const res = await api.deleteLoadout({ id: lo.id });
              if (state.selectedLoadoutId === lo.id) state.selectedLoadoutId = '';
              if (!Array.isArray(res?.loadouts)) await api.getLoadouts().catch(() => null);
              showToast(res?.message || t(`已删除配装「${lo.name}」`, `Deleted "${lo.name}"`), true);
            } catch { /* toast from api */ } finally {
              state.loadoutBusy = false;
              renderLoadouts();
            }
          },
        }),
      ]),
    ]);
    frag.appendChild(row);
  }
  listEl.appendChild(frag);
}

async function handleSaveLoadout(overwriteId = '') {
  const inp = $('inputLoadoutName');
  const rawName = inp ? inp.value.trim() : '';
  const selectedLo = overwriteId ? (api.loadouts || []).find((x) => x.id === overwriteId) : null;
  const activeCls = state.snapshot?.activeClassId ? api.classesById.get(Number(state.snapshot.activeClassId)) : null;
  const fallbackName = selectedLo?.name
    || (activeCls ? (getLang() === 'en' ? (activeCls.nameEn || activeCls.nameZh) : (activeCls.nameZh || activeCls.nameEn)) : '')
    || t(`配装 ${(api.loadouts?.length || 0) + 1}`, `Loadout ${(api.loadouts?.length || 0) + 1}`);
  const finalName = rawName || fallbackName;

  state.loadoutBusy = true;
  renderLoadouts();
  playSfx('primary');
  try {
    const payload = overwriteId ? { name: finalName, id: overwriteId } : { name: finalName };
    const res = await api.saveLoadout(payload);
    if (!Array.isArray(res?.loadouts)) await api.getLoadouts().catch(() => null);
    if (res?.id) state.selectedLoadoutId = String(res.id);
    if (inp && !overwriteId) inp.value = '';
    showToast(res?.message || t(`已保存配装「${finalName}」`, `Saved "${finalName}"`), true);
  } catch { /* toast from api */ } finally {
    state.loadoutBusy = false;
    renderLoadouts();
  }
}

// ---- Forge & Presets ----
async function refreshPresets() {
  try {
    await api.getPresets();
    renderPresetsList();
  } catch { /* ignore */ }
}

async function refreshForgePresets() {
  try {
    await api.getForgePresets();
    renderPresetsList();
  } catch { /* ignore */ }
}

function renderPresetsList() {
  const listEl = $('presetsList');
  if (!listEl) return;
  const presets = Array.isArray(api.presets) ? api.presets : [];
  const forgePresets = Array.isArray(api.forgePresets) ? api.forgePresets : [];
  clearEl(listEl);
  if (!presets.length && !forgePresets.length) {
    listEl.appendChild(el('div', { className: 'hint', style: { padding: '14px', textAlign: 'center' }, textContent: t('暂无预设模板，连接电脑端后将自动载入', 'No presets loaded yet') }));
    return;
  }
  const frag = document.createDocumentFragment();
  // Unified Forge 2.0 Presets (shared with Win32 & /forge/)
  for (const fp of forgePresets) {
    const isTpl = fp.kind === 'template' || !fp.guid || String(fp.guid) === '0';
    const rarCls = `rarity-${clamp(fp.rarity ?? 2, 0, 3)}`;
    frag.appendChild(el('div', { className: 'preset-card' }, [
      el('div', { className: 'preset-top' }, [
        el('span', { className: 'preset-name', textContent: fp.name || fp.id }),
        el('span', { className: `badge ${rarCls}`, textContent: `${isTpl ? t('通用模板', 'Template') : t('工坊预设', 'Forge')} · L${fp.level || 34}` }),
      ]),
      el('div', { className: 'preset-actions' }, [
        el('button', {
          type: 'button', className: 'btn btn-xs btn-primary', textContent: t('应用至所选物品', 'Apply to Selected'),
          onclick: async () => {
            const bi = getSelectedBagItem();
            if (!bi) { showToast(t('请先从左侧选择一件装备', 'Select a bag item first'), false); return; }
            const toAffix = (x) => Array.isArray(x)
              ? { guid: String(x[0]), level: Number(x[1]) || 10, exaltStacks: Number(x[2]) || 0 }
              : { guid: String(x.guid), level: Number(x.level) || 10, exaltStacks: Number(x.exaltStacks) || 0 };
            const toGem = (x) => Array.isArray(x)
              ? { gemGuid: String(x[0]), level: clamp(x[1] ?? 0, 0, 10), exaltStacks: Number(x[2]) || 0, enchGuid: String(x[3] || '0') }
              : { gemGuid: String(x.gemGuid), level: clamp(x.level ?? 0, 0, 10), exaltStacks: Number(x.exaltStacks) || 0, enchGuid: String(x.enchGuid || '0') };
            const toRune = (x, i) => Array.isArray(x)
              ? { slot: i, runeGuid: String(x[0] || '0'), unlocked: Boolean(x[1]) }
              : { slot: Number(x.slot ?? i), runeGuid: String(x.runeGuid || '0'), unlocked: x.unlocked !== false };
            try {
              const payload = {
                mode: 'edit',
                ...itemTarget(bi),
                freeMode: Boolean(fp.freeMode || state.freeMode),
                level: clamp(fp.level || 34, 1, 40),
                rarity: clamp(fp.rarity ?? bi.rarity, 0, 3),
                potentialGemSlots: clamp(fp.sockets ?? 0, 0, 4),
                fusionLinks: clamp(fp.links ?? 0, 0, 2),
                storedPotential: clamp(fp.points ?? 0, 0, 999),
                affixes: Array.isArray(fp.affixes) ? fp.affixes.map(toAffix).filter((a) => a.guid !== '0') : [],
                gems: Array.isArray(fp.gems) ? fp.gems.map(toGem).filter((g) => g.gemGuid !== '0') : [],
                runes: Array.isArray(fp.runes) ? fp.runes.map(toRune) : undefined,
              };
              const fRaw = Array.isArray(fp.facet) ? toAffix(fp.facet) : (fp.facet?.guid ? toAffix(fp.facet) : null);
              if (fRaw && fRaw.guid !== '0') { payload.hasFacet = true; payload.facet = fRaw; }
              await api.customizeGear(payload);
              showToast(t('已提交工坊预设至所选物品', 'Applied Forge preset to selected item'), true);
            } catch { /* api toast */ }
          },
        }),
        el('button', {
          type: 'button', className: 'btn btn-xs btn-danger', textContent: t('删除', 'Delete'),
          onclick: async () => {
            try {
              await api.deleteForgePreset(fp.id);
              await refreshPresets();
              showToast(t('已删除工坊预设', 'Forge preset deleted'), true);
            } catch { /* ignore */ }
          },
        }),
      ]),
    ]));
  }
  for (const p of presets) {
    const nm = getLang() === 'en' ? (p.nameEn || p.nameZh) : (p.nameZh || p.nameEn);
    const desc = getLang() === 'en' ? (p.descEn || p.descZh || '') : (p.descZh || p.descEn || '');
    const rarCls = `rarity-${clamp(p.rarity ?? 2, 0, 3)}`;
    frag.appendChild(el('div', { className: 'preset-card' }, [
      el('div', { className: 'preset-top' }, [
        el('span', { className: 'preset-name', textContent: nm }),
        el('span', { className: `badge ${rarCls}`, textContent: `${rarityName(p.rarity ?? 2)} · L${p.itemLevel || 34}` }),
      ]),
      desc ? el('div', { className: 'preset-desc', textContent: desc }) : null,
      el('div', { className: 'preset-actions' }, [
        el('button', {
          type: 'button', className: 'btn btn-xs btn-primary', textContent: t('应用至所选物品', 'Forge Selected'),
          onclick: async () => {
            const bi = getSelectedBagItem();
            if (!bi) { showToast(t('请先从左侧选择一件装备', 'Select a bag item first'), false); return; }
            try {
              await api.applyPreset({ id: p.id, ...itemTarget(bi) });
              $('inspectorCard')?.classList.remove('shimmer');
              void $('inspectorCard')?.offsetWidth;
              $('inspectorCard')?.classList.add('shimmer');
              showToast(t('已提交锻造预设，请核对物品', 'Preset requested. Check the item.'), true);
            } catch { /* toast from api */ }
          },
        }),
        el('button', {
          type: 'button', className: 'btn btn-xs btn-tonal-gold', textContent: t('发放基础装备', 'Grant Base Item'),
          disabled: !p.itemGuid || p.itemGuid === '0',
          onclick: () => api.applyPreset({ id: p.id }).then(() => showToast(t('已提交装备发放请求', 'Grant request submitted'), true)).catch(() => {}),
        }),
        !p.isBuiltin ? el('button', {
          type: 'button', className: 'btn btn-xs btn-danger', textContent: t('删除', 'Delete'),
          onclick: async () => {
            try {
              await api.deletePreset(p.id);
              await refreshPresets();
              showToast(t('已删除预设', 'Preset deleted'), true);
            } catch { /* ignore */ }
          },
        }) : el('span', { className: 'badge badge-muted', textContent: t('官方内置', 'Built-in') }),
      ]),
    ]));
  }
  listEl.appendChild(frag);
}

// ---- TAB 4: Shortcuts & 2D Radar Compass ----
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
    if (q && !`${sc.descZh || ''} ${sc.descEn || ''} ${sc.zoneZh || ''} ${sc.zoneEn || ''} ${sc.instanceGuid || ''}`.toLowerCase().includes(q)) return false;
    return true;
  });
}

function shortcutKey(sc) { return sc ? `${sc.worldId}:${sc.instanceGuid}:${sc.entityIndex}:${sc.entityVersion}` : ''; }
function selectedShortcut(list) { return list.find((sc) => shortcutKey(sc) === state.selectedShortcutKey); }

function renderShortcuts() {
  const s = state.snapshot;
  state.lastShortcutView = shortcutViewKey(s);
  $('heroZoneText').textContent = s?.heroPosValid
    ? (getLang() === 'en' ? s.heroZoneEn : s.heroZoneZh) || t('未知区域', 'Unknown Zone')
    : t('位置未知', 'Pos N/A');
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
  $('scSummaryText').textContent = t(`匹配 ${filtered.length} / 总计 ${allList.length} 个捷径（未开启 ${closedCount}）`, `Showing ${filtered.length} / ${allList.length} (${closedCount} closed)`);

  const tbody = $('scTableBody');
  clearEl(tbody);
    if (!filtered.length) {
      tbody.appendChild(el('tr', {}, el('td', { colSpan: '5', style: { textAlign: 'center', padding: '24px', color: 'var(--text-muted-lift)' }, textContent: t('当前筛选条件下无附近捷径', 'No shortcuts match filters') })));
      return;
    }
    const frag = document.createDocumentFragment();
    for (const sc of filtered) {
      const key = shortcutKey(sc);
      const isSel = key === state.selectedShortcutKey;
      const desc = (getLang() === 'en' ? sc.descEn : sc.descZh) || shortcutKindLong(sc.kind);
      let statusText = sc.isOpen ? t('已开', 'Open') : t('未开', 'Closed');
      let statusClass = sc.isOpen ? 'badge-green' : 'badge-amber';
      if (sc.isDisabled) { statusText = t('锁定', 'Lock'); statusClass = 'badge-red'; }
      else if (sc.isOpen && sc.canOpen && sc.kind !== 10) { statusText = t('修复', 'Fix'); statusClass = 'badge-amber'; }
      else if (sc.isReusable) { statusText = sc.isOpen ? t('开·复', 'On') : t('复用', 'Reuse'); statusClass = 'badge-gold'; }
      const actionBtns = el('div', { className: 'sc-row-actions' }, [
        el('button', {
          type: 'button', className: 'btn btn-xs btn-primary',
          textContent: sc.kind === 10 ? t('转', 'Turn') : (sc.isOpen && sc.canOpen ? t('修', 'Fix') : t('开', 'Open')),
          disabled: !canUseShortcut(s, sc, 'open'),
          onclick: (e) => { e.stopPropagation(); triggerShortcutItem(sc, 'open'); },
        }),
        el('button', {
          type: 'button', className: 'btn btn-xs',
          textContent: sc.kind === 10 ? t('复', 'Reset') : t('关', 'Close'),
          disabled: !canUseShortcut(s, sc, 'close'),
          onclick: (e) => { e.stopPropagation(); triggerShortcutItem(sc, 'close'); },
        }),
      ]);
      frag.appendChild(el('tr', {
        className: isSel ? 'selected' : '',
        onclick: () => { state.selectedShortcutKey = key; renderShortcuts(); },
      }, [
        el('td', {}, el('span', { className: 'badge badge-muted', textContent: shortcutKindShort(sc.kind) })),
        el('td', { className: 'sc-desc', textContent: desc }),
        el('td', { className: 'mono', textContent: `${Number(sc.distance || 0).toFixed(1)}m` }),
        el('td', {}, el('span', { className: `badge ${statusClass}`, textContent: statusText })),
        el('td', {}, actionBtns),
      ]));
    }
    tbody.appendChild(frag);
}

function fmtRadarRingMeters(val) {
  if (val >= 10) return `${Math.round(val)}m`;
  const r = Math.round(val * 10) / 10;
  return `${Number.isInteger(r) ? r : r.toFixed(1)}m`;
}

let radarPopoverHideTimer = 0;
function showRadarHoverPopover(blip, pinned = false) {
  const pop = $('radarHoverPopover');
  const stage = $('radarStageWrap');
  const canvas = $('radarCanvas');
  if (!pop || !stage || !canvas || !blip?.sc) return;
  clearTimeout(radarPopoverHideTimer);
  const sc = blip.sc;
  const s = state.snapshot;
  const desc = (getLang() === 'en' ? sc.descEn : sc.descZh) || shortcutKindLong(sc.kind);
  const zone = (getLang() === 'en' ? sc.zoneEn : sc.zoneZh) || '—';
  let stText = sc.isOpen ? t('已开启', 'Open') : t('未开启', 'Closed');
  let stCls = sc.isOpen ? 'badge-green' : 'badge-amber';
  if (sc.isDisabled) { stText = t('已锁定', 'Locked'); stCls = 'badge-red'; }
  else if (sc.isReusable) { stText = sc.isOpen ? t('复用·已开', 'On·Reuse') : t('复用·未开', 'Off·Reuse'); stCls = 'badge-gold'; }

  clearEl(pop);
  pop.appendChild(el('div', { className: 'radar-hover-head' }, [
    el('span', { className: 'radar-hover-title', textContent: desc }),
    el('span', { className: `badge ${stCls}`, textContent: stText }),
  ]));
  pop.appendChild(el('div', {
    className: 'radar-hover-sub',
    textContent: `${zone} · ${Number(sc.distance || 0).toFixed(1)}m ${compassDirection(sc.dx, sc.dz)} · ${formatHeightDelta(sc.dy)}`,
  }));
  if (sc.isDisabled) {
    pop.appendChild(el('div', { className: 'radar-hover-meta', textContent: t('需钥匙或前置条件解锁', 'Locked (key or prereq)') }));
  } else if (!sc.isOpen && canUseShortcut(s, sc, 'open')) {
    pop.appendChild(el('button', {
      type: 'button', className: 'btn btn-xs btn-primary full-w',
      textContent: sc.isReusable ? t('开启 / 切换', 'Open / Toggle') : t('开启捷径', 'Open Shortcut'),
      onclick: (ev) => { ev.stopPropagation(); state.selectedShortcutKey = blip.key; triggerShortcutItem(sc, 'open'); },
    }));
  } else if (sc.isOpen && sc.isReusable && canUseShortcut(s, sc, 'close')) {
    pop.appendChild(el('button', {
      type: 'button', className: 'btn btn-xs btn-tonal-gold full-w',
      textContent: t('关闭 / 切换', 'Close / Toggle'),
      onclick: (ev) => { ev.stopPropagation(); state.selectedShortcutKey = blip.key; triggerShortcutItem(sc, 'close'); },
    }));
  } else if (sc.isOpen) {
    pop.appendChild(el('div', { className: 'radar-hover-meta', textContent: t('已开启（一次性捷径）', 'Already open') }));
  } else {
    pop.appendChild(el('div', { className: 'radar-hover-meta', textContent: t('只读模式（联机/未授权）', 'Read-only mode') }));
  }

  pop.dataset.pinned = pinned ? '1' : '0';
  pop.hidden = false;
  const cr = canvas.getBoundingClientRect();
  const sr = stage.getBoundingClientRect();
  const pw = 224;
  const ph = pop.offsetHeight || 96;
  const dotX = (cr.left - sr.left) + blip.sx;
  const dotY = (cr.top - sr.top) + blip.sy;
  let left = dotX + 14;
  if (left + pw > sr.width - 6) left = dotX - pw - 14;
  left = clamp(left, 6, Math.max(6, sr.width - pw - 6));
  const top = clamp(dotY - ph / 2, 6, Math.max(6, sr.height - ph - 6));
  pop.style.left = `${Math.round(left)}px`;
  pop.style.top = `${Math.round(top)}px`;
}

function scheduleHideRadarPopover(delayMs = 200) {
  clearTimeout(radarPopoverHideTimer);
  radarPopoverHideTimer = setTimeout(() => {
    const pop = $('radarHoverPopover');
    if (pop && pop.dataset.pinned === '1') return;
    state.radarHoveredKey = null;
    if (pop) pop.hidden = true;
  }, delayMs);
}

function drawRadarCompass(now) {
  const canvas = $('radarCanvas');
  if (!canvas) return;
  const ctx = canvas.getContext('2d');
  if (!ctx) return;
  const dpr = Math.min(window.devicePixelRatio || 1, 2);
  const size = Math.round(canvas.getBoundingClientRect().width || 408);
  if (canvas.width !== size * dpr) { canvas.width = size * dpr; canvas.height = size * dpr; }

  ctx.save();
  ctx.scale(dpr, dpr);
  const cx = size / 2, cy = size / 2, R = size * 0.44;
  ctx.clearRect(0, 0, size, size);

  const maxRad = Number(state.scRadius) > 0 ? Number(state.scRadius) : 100;
  const badge = $('radarScaleBadge');
  if (badge) badge.textContent = Number(state.scRadius) > 0 ? `${state.scRadius}m` : t('全图', 'All');

  // Clip circular disc
  ctx.save();
  ctx.beginPath();
  ctx.arc(cx, cy, R, 0, Math.PI * 2);
  ctx.clip();

  const bg = ctx.createRadialGradient(cx, cy, 4, cx, cy, R);
  bg.addColorStop(0, '#1e1b17');
  bg.addColorStop(1, '#100f0d');
  ctx.fillStyle = bg;
  ctx.fillRect(0, 0, size, size);

  // Optional local terrain underlay (Isola Sacra or Black Trench) when 显示地图 is on
  const hp = state.snapshot?.heroPos;
  const proj = api.finleyCatalog?.projection || ISOLA_MAP_PROJECTION;
  const heroX = Number(hp?.x) || 0;
  const heroZ = Number(hp?.z) || 0;
  const heroValid = Boolean(state.snapshot?.heroPosValid && hp);
  const trench = Boolean(heroValid && inBlackTrench(heroX, heroZ));
  const terrainImg = trench ? mapImages.trench : mapImages.isola;
  const heroUv = heroValid ? projectActiveMap(trench, heroX, heroZ, proj) : null;
  const onRadarMap = Boolean(heroUv && isOnSurfaceMap(heroUv.u, heroUv.v));
  let terrainDrawn = false;
  if (state.radarShowMap && onRadarMap && terrainImg?.complete && terrainImg.naturalWidth > 0) {
    const kScale = trench ? TRENCH_MAP_SCALE : (Number(proj.scale || proj.scaleU || proj.k) || ISOLA_MAP_PROJECTION.scaleU);
    const sidePx = (R / maxRad) / kScale;
    ctx.save();
    ctx.globalAlpha = 0.56;
    ctx.drawImage(terrainImg, cx - heroUv.u * sidePx, cy - heroUv.v * sidePx, sidePx, sidePx);
    ctx.restore();
    ctx.fillStyle = 'rgba(16, 14, 12, 0.36)';
    ctx.fillRect(0, 0, size, size);
    terrainDrawn = true;
  }

  // Concentric range rings
  ctx.strokeStyle = terrainDrawn ? 'rgba(207, 166, 91, 0.38)' : 'rgba(207, 166, 91, 0.2)';
  ctx.lineWidth = 1;
  [0.333, 0.666, 1.0].forEach((frac) => {
    ctx.beginPath();
    ctx.arc(cx, cy, R * frac, 0, Math.PI * 2);
    ctx.stroke();
  });

  // Crosshair
  ctx.strokeStyle = 'rgba(232, 224, 210, 0.1)';
  ctx.beginPath();
  ctx.moveTo(cx - R, cy); ctx.lineTo(cx + R, cy);
  ctx.moveTo(cx, cy - R); ctx.lineTo(cx, cy + R);
  ctx.stroke();

  // Whisper pins on active terrain map (Isola Sacra or Black Trench)
  if (terrainDrawn && Array.isArray(api.whisperCatalog?.whispers)) {
    const wLive = getWhisperStateMap(state.snapshot);
    const pxPerMeter = R / maxRad;
    for (const wp of api.whisperCatalog.whispers) {
      if (!onActiveMap(trench, wp)) continue;
      const wx = cx + ((Number(wp.x) || 0) - heroX) * pxPerMeter;
      const wy = cy - ((Number(wp.z) || 0) - heroZ) * pxPerMeter;
      if (Math.hypot(wx - cx, wy - cy) > R + 10) continue;
      const live = wLive.get(Number(wp.catalogIndex));
      const ftUnlocked = Boolean(live?.fastTravelUnlocked);
      const activated = Boolean(live?.unlocked);
      const variant = ftUnlocked ? 'fastTravel' : (activated ? 'activated' : 'locked');
      const sz = ftUnlocked ? 16 : (activated ? 14 : 12);
      const sprite = getTintedWhisperSprite(variant);
      ctx.save();
      if (sprite) {
        ctx.globalAlpha = ftUnlocked ? 0.96 : (activated ? 0.88 : 0.52);
        ctx.drawImage(sprite, wx - sz / 2, wy - sz / 2, sz, sz);
      } else {
        ctx.fillStyle = WHISPER_COLORS[variant];
        ctx.beginPath();
        ctx.arc(wx, wy, 4, 0, Math.PI * 2);
        ctx.fill();
      }
      ctx.restore();
    }
  } else if (state.radarShowMap && heroValid && !onRadarMap) {
    ctx.save();
    ctx.fillStyle = 'rgba(18, 16, 14, 0.82)';
    ctx.fillRect(cx - 44, cy + R * 0.44, 88, 18);
    ctx.fillStyle = '#cfc6b6';
    ctx.font = '600 10.5px sans-serif';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.fillText(t('地下 / 室内', 'Underground'), cx, cy + R * 0.44 + 9);
    ctx.restore();
  }

  // Distance scale labels on all 3 rings (5m / 20m / 50m / 100m)
  ctx.save();
  ctx.font = 'bold 10.5px sans-serif';
  ctx.textAlign = 'left';
  ctx.textBaseline = 'middle';
  [0.333, 0.666, 1.0].forEach((frac, idx) => {
    const lbl = fmtRadarRingMeters(maxRad * frac);
    const ly = idx < 2 ? (cy - R * frac + 9) : (cy - R + 18);
    ctx.lineWidth = 3;
    ctx.strokeStyle = 'rgba(14, 12, 10, 0.9)';
    ctx.strokeText(lbl, cx + 5, ly);
    ctx.fillStyle = '#dfc07c';
    ctx.fillText(lbl, cx + 5, ly);
  });
  ctx.restore();

  // Rotating phosphor-gold sweep wedge (1 rev / 6s)
  if (!terrainDrawn) {
    const angle = ((now % 6000) / 6000) * Math.PI * 2 - Math.PI / 2;
    ctx.save();
    ctx.beginPath();
    ctx.moveTo(cx, cy);
    ctx.arc(cx, cy, R, angle - 0.38, angle);
    ctx.closePath();
    ctx.fillStyle = 'rgba(207, 166, 91, 0.09)';
    ctx.fill();
    ctx.strokeStyle = 'rgba(207, 166, 91, 0.32)';
    ctx.lineWidth = 1.2;
    ctx.beginPath();
    ctx.moveTo(cx, cy);
    ctx.lineTo(cx + Math.cos(angle) * R, cy + Math.sin(angle) * R);
    ctx.stroke();
    ctx.restore();
  }

  // Shortcut blips ONLY (never draw Finley on shortcut radar)
  const list = getFilteredShortcuts();
  const blips = [];
  for (const sc of list) {
    const dx = Number(sc.dx) || 0, dz = Number(sc.dz) || 0;
    const dist = Math.hypot(dx, dz);
    const scale = Math.min(dist, maxRad) / maxRad;
    const theta = Math.atan2(dx, dz); // N = +Z
    const sx = cx + Math.sin(theta) * scale * (R - 14);
    const sy = cy - Math.cos(theta) * scale * (R - 14);
    const key = shortcutKey(sc);
    const isSel = key === state.selectedShortcutKey;
    const isHov = key === state.radarHoveredKey;
    let color = '#e8b04b'; // closed
    if (sc.isDisabled) color = '#8a8072';
    else if (sc.isReusable || sc.kind === 10) color = '#76e7ce';
    else if (sc.isOpen) color = '#63ad77';

    if (isSel || isHov) {
      ctx.strokeStyle = isHov ? '#f2d28a' : color;
      ctx.lineWidth = 1.8;
      ctx.beginPath();
      ctx.arc(sx, sy, isHov ? 11 : 9, 0, Math.PI * 2);
      ctx.stroke();
    }
    ctx.fillStyle = color;
    ctx.strokeStyle = '#131211';
    ctx.lineWidth = 1.2;
    ctx.beginPath();
    if (!sc.isOpen && !sc.isDisabled) {
      const dr = isHov ? 6.5 : 5.5;
      ctx.moveTo(sx, sy - dr); ctx.lineTo(sx + dr, sy); ctx.lineTo(sx, sy + dr); ctx.lineTo(sx - dr, sy); ctx.closePath();
    } else {
      ctx.arc(sx, sy, isHov || isSel ? 5.5 : 4.5, 0, Math.PI * 2);
    }
    ctx.fill();
    ctx.stroke();
    blips.push({ sx, sy, r: 12, key, sc });
  }

  // Hero center diamond
  ctx.fillStyle = '#e8e0d2';
  ctx.beginPath();
  ctx.moveTo(cx, cy - 6); ctx.lineTo(cx + 5, cy); ctx.lineTo(cx, cy + 6); ctx.lineTo(cx - 5, cy);
  ctx.closePath();
  ctx.fill();
  ctx.restore();

  // Outer rim + cardinals
  ctx.strokeStyle = 'rgba(207, 166, 91, 0.42)';
  ctx.lineWidth = 1.4;
  ctx.beginPath();
  ctx.arc(cx, cy, R, 0, Math.PI * 2);
  ctx.stroke();

  ctx.fillStyle = '#bfa475';
  ctx.font = 'bold 11px sans-serif';
  ctx.textAlign = 'center';
  ctx.textBaseline = 'middle';
  ctx.fillText(t('北', 'N'), cx, cy - R - 10);
  ctx.fillText(t('南', 'S'), cx, cy + R + 10);
  ctx.fillText(t('东', 'E'), cx + R + 10, cy);
  ctx.fillText(t('西', 'W'), cx - R - 10, cy);

  state.radarBlips = blips;
  ctx.restore();
}

async function triggerShortcutItem(sc, action = 'open') {
  if (!canUseShortcut(state.snapshot, sc, action)) return;
  try {
    await api.triggerShortcut(sc, action);
    showToast(action === 'close' ? t('已发送关闭请求', 'Close requested') : t('已发送开启请求', 'Open requested'), true);
  } catch { /* api toast */ }
}

// ---- TAB 5: Updates, Capabilities & Companion (Scheme B) ----
let updPollTimer = null;

function formatPkgBytes(bytes) {
  const n = Number(bytes) || 0;
  if (n <= 0) return '';
  if (n >= 1024 * 1024) return `${(n / (1024 * 1024)).toFixed(2)} MB`;
  if (n >= 1024) return `${Math.round(n / 1024)} KB`;
  return `${n} B`;
}

function isUpdPhaseBusy(phase) {
  return phase === 1 || phase === 5 || phase === 6 || phase === 8 || phase === 9;
}

function ensureUpdaterPolling(active) {
  if (active && !updPollTimer) {
    updPollTimer = setInterval(refreshUpdaterInfo, 450);
  } else if (!active && updPollTimer) {
    clearInterval(updPollTimer);
    updPollTimer = null;
  }
}

async function refreshUpdaterInfo() {
  try {
    const [upd, info] = await Promise.all([api.getUpdaterStatus().catch(() => null), api.getInfo().catch(() => null)]);
    if (upd) state.updaterStatus = upd;
    if (info) state.info = info;
    renderUpdatesAndLan();
    const tr = upd?.trainer || {}, zh = upd?.zhPatch || {};
    ensureUpdaterPolling(isUpdPhaseBusy(tr.phase) || isUpdPhaseBusy(zh.phase) || Boolean(zh.waitingForGameClose));
  } catch { /* ignore */ }
}

function renderUpdatesAndLan() {
  const upd = state.updaterStatus;
  if (upd) {
    const tr = upd.trainer || {}, zh = upd.zhPatch || {};
    const srcPref = upd.config?.updateSource || 'auto';
    const effRoute = upd.effectiveRoute || 'github';
    const useQuark = effRoute === 'quark';

    for (const [id, key] of [['btnUpdSrcAuto', 'auto'], ['btnUpdSrcGithub', 'github'], ['btnUpdSrcQuark', 'quark']]) {
      const b = $(id);
      if (b) b.setAttribute('aria-pressed', String(srcPref === key));
    }
    const subEl = $('updRouteSubtitle');
    if (subEl) {
      if (srcPref === 'quark') subEl.textContent = t('已记住偏好：国内夸克网盘（免提取码）', 'Saved preference: Quark Drive (CN)');
      else if (srcPref === 'github') subEl.textContent = t('已记住偏好：海外 GitHub 直连', 'Saved preference: GitHub Direct');
      else if (useQuark) subEl.textContent = t('自动识别为国内环境，已切换夸克网盘通道', 'Auto-routed to Quark Drive (CN)');
      else subEl.textContent = t('自动识别直连就绪，支持一键热更新', 'Auto-routed to GitHub hot-update');
    }

    // Trainer section
    const trLocal = tr.localVersion || state.info?.version || '0.4.0-dev';
    const trRemote = tr.remoteVersion || '';
    const trBusy = isUpdPhaseBusy(tr.phase);
    const trDone = tr.phase === 2 && !tr.updateAvailable;
    if ($('trainerVerBadge')) $('trainerVerBadge').textContent = `v${trLocal}`;
    if ($('updTrainerLocal')) $('updTrainerLocal').textContent = trLocal;
    if ($('updTrainerRemote')) $('updTrainerRemote').textContent = trRemote || '—';
    if ($('updTrainerStatus')) $('updTrainerStatus').textContent = tr.statusMessage || '';

    const trVerEl = $('updTrainerVerDelta');
    if (trVerEl) {
      trVerEl.textContent = trDone ? `v${trLocal} · ${t('已是最新版', 'Up to date')}` : (trRemote && tr.updateAvailable ? `v${trLocal} → v${trRemote}` : `v${trLocal}`);
      trVerEl.className = `upd-ver-delta tabular${trDone ? ' is-ok' : ''}`;
    }
    const trMeta = $('updTrainerPkgMeta');
    if (trMeta) {
      const sz = formatPkgBytes(tr.packageSizeBytes);
      trMeta.textContent = `${tr.packageName || 'NRFW_OpenBeta_Trainer.exe'}${sz ? ` · ${sz}` : ''}`;
    }
    const trDesc = $('updTrainerDesc');
    if (trDesc) {
      trDesc.textContent = tr.statusMessage || t('检查 GitHub Release 官方安装包，校验 SHA-256 后自动关闭并重启。', 'Downloads official installer, verifies SHA-256, and restarts.');
      trDesc.className = `upd-item-desc${trDone ? ' is-ok' : ''}`;
    }
    const btnTr = $('btnApplyTrainer'), qkTr = $('linkQuarkTrainer');
    const trShowQuark = useQuark || !tr.directDownloadReady;
    if (btnTr && qkTr) {
      if (trDone) {
        btnTr.hidden = false; qkTr.hidden = true; btnTr.disabled = true; btnTr.textContent = t('已是最新版', 'Up to date');
      } else if (trBusy) {
        btnTr.hidden = false; qkTr.hidden = true; btnTr.disabled = true; btnTr.textContent = tr.phase === 9 ? t('即将重启...', 'Restarting...') : t('更新中...', 'Updating...');
      } else if (trShowQuark && tr.updateAvailable) {
        btnTr.hidden = true; qkTr.hidden = false; qkTr.href = tr.externalUrl || QUARK_TRAINER_URL;
      } else {
        btnTr.hidden = false; qkTr.hidden = true; btnTr.disabled = !tr.updateAvailable; btnTr.textContent = t('更新并重启', 'Update & Restart');
      }
    }
    const trProg = $('updTrainerProgWrap');
    if (trProg) {
      const show = tr.phase === 5 || tr.phase === 6 || tr.phase === 8 || tr.phase === 9;
      trProg.hidden = !show;
      if (show) {
        $('updTrainerProgStage').textContent = tr.progressStage || t('正在更新...', 'Updating...');
        $('updTrainerProgPct').textContent = `${tr.progressPercent || 0}%`;
        $('updTrainerProgFill').style.width = `${Math.max(0, Math.min(100, tr.progressPercent || 0))}%`;
      }
    }
    if ($('updTrainerSha')) {
      const sha = tr.packageSha256 || '';
      $('updTrainerSha').textContent = sha.length >= 24 ? `SHA-256: ${sha.slice(0, 14)}…${sha.slice(-8)}` : (tr.checkedViaFallback ? t('已检测到新版，直连受限请走夸克网盘', 'Update found; use Quark Drive') : t('支持 SHA-256 校验与自动重启', 'SHA-256 verified auto-restart'));
    }

    // ZH Patch section
    const zhLocal = zh.localVersion || '—';
    const zhRemote = zh.remoteVersion || '';
    const zhBusy = isUpdPhaseBusy(zh.phase);
    const zhDone = zh.phase === 2 && !zh.updateAvailable;
    const isJsonOnly = zh.zhUpdateKind === 1;
    if ($('zhPatchBadge')) {
      $('zhPatchBadge').textContent = zh.zhPatchDetected ? t('已安装', 'Installed') : t('未检测到', 'Not Found');
      $('zhPatchBadge').className = `badge ${zh.zhPatchDetected ? 'badge-green' : 'badge-muted'}`;
    }
    if ($('updZhLocal')) $('updZhLocal').textContent = zhLocal;
    if ($('updZhRemote')) $('updZhRemote').textContent = zhRemote || '—';
    if ($('updGameDir')) $('updGameDir').textContent = upd.detectedGameDir || '—';
    if ($('updZhStatus')) $('updZhStatus').textContent = zh.statusMessage || '—';
    const dirInp = $('inputGameDir');
    if (dirInp && document.activeElement !== dirInp) {
      dirInp.value = upd.config?.gameDirOverride || upd.detectedGameDir || '';
    }

    const zhVerEl = $('updZhVerDelta');
    if (zhVerEl) {
      zhVerEl.textContent = zhDone ? `v${zhLocal} · ${t('已是最新版', 'Up to date')}` : (zhRemote && zh.updateAvailable ? `${zhLocal} → v${zhRemote}` : zhLocal);
      zhVerEl.className = `upd-ver-delta tabular${zhDone ? ' is-ok' : ''}`;
    }
    const zhMeta = $('updZhPkgMeta');
    if (zhMeta) {
      const sz = formatPkgBytes(zh.packageSizeBytes);
      zhMeta.textContent = `${zh.packageName || 'runtime_patch_delta.json'}${sz ? ` · ${sz}` : ''}`;
    }
    const zhDesc = $('updZhDesc');
    if (zhDesc) {
      let cls = 'upd-item-desc';
      if (zhDone) cls += ' is-ok';
      else if (zh.updateAvailable && !isJsonOnly && upd.gameRunning) cls += ' is-warn';
      zhDesc.className = cls;
      zhDesc.textContent = zh.statusMessage || (isJsonOnly ? t('仅词库 JSON 更新，支持游戏内直接热重载。', 'JSON-only delta; live F9 reload.') : t('含核心 version.dll 更新，需先关闭游戏。', 'Core version.dll update; close game first.'));
    }
    const btnZh = $('btnApplyZh'), qkZh = $('linkQuarkZh');
    const zhShowQuark = useQuark || !zh.directDownloadReady;
    if (btnZh && qkZh) {
      if (zhDone) {
        btnZh.hidden = false; qkZh.hidden = true; btnZh.disabled = true; btnZh.textContent = t('已是最新版', 'Up to date');
      } else if (zhBusy) {
        btnZh.hidden = false; qkZh.hidden = true; btnZh.disabled = true; btnZh.textContent = t('更新中...', 'Updating...');
      } else if (zhShowQuark && zh.updateAvailable) {
        btnZh.hidden = true; qkZh.hidden = false; qkZh.href = zh.externalUrl || QUARK_ZH_URL;
      } else {
        btnZh.hidden = false; qkZh.hidden = true; btnZh.disabled = !zh.updateAvailable;
        btnZh.textContent = isJsonOnly ? t('立即热更新', 'Hot-Update JSON') : t('更新汉化核心', 'Update ZH Patch');
      }
    }
    const zhProg = $('updZhProgWrap');
    if (zhProg) {
      const show = zh.phase === 5 || zh.phase === 6 || zh.phase === 8;
      zhProg.hidden = !show;
      if (show) {
        $('updZhProgStage').textContent = zh.progressStage || t('正在更新...', 'Updating...');
        $('updZhProgPct').textContent = `${zh.progressPercent || 0}%`;
        const fill = $('updZhProgFill');
        fill.style.width = `${Math.max(0, Math.min(100, zh.progressPercent || 0))}%`;
        fill.className = `upd-prog-fill${isJsonOnly ? ' is-emerald' : ''}`;
      }
    }
    if ($('updZhSha')) {
      const sha = zh.packageSha256 || '';
      $('updZhSha').textContent = sha.length >= 24 ? `SHA-256: ${sha.slice(0, 14)}…${sha.slice(-8)}` : (zh.zhPatchDetected ? t('已检测到本地汉化包', 'Local ZH patch detected') : t('未检测到本地汉化包', 'ZH patch not installed'));
    }

    // Sync native <dialog id="dllUpdateDialog">
    const dlg = $('dllUpdateDialog');
    if (dlg && dlg.open) {
      const running = Boolean(upd.gameRunning);
      const done = zh.phase === 2 && !zh.updateAvailable;
      const busy = zh.phase === 5 || zh.phase === 6 || zh.phase === 8;
      dlg.setAttribute('closedby', busy ? 'none' : 'any');
      $('dllDlgStatusRow').hidden = busy || done;
      $('dllDlgProgWrap').hidden = !(busy || done);
      $('dllDlgDot').className = `dll-dlg-dot${running ? '' : ' is-ready'}`;
      $('dllDlgStatusText').textContent = running ? t('检测到游戏正在运行 (NoRestForTheWicked.exe)', 'Game running (NoRestForTheWicked.exe)') : t('游戏已关闭，可安全替换 version.dll', 'Game closed — ready to update');
      if (busy || done) {
        $('dllDlgProgStage').textContent = done ? t('核心汉化更新完成 (100%)', 'Core update complete (100%)') : (zh.progressStage || t('正在更新...', 'Updating...'));
        $('dllDlgProgPct').textContent = `${done ? 100 : (zh.progressPercent || 0)}%`;
        const f = $('dllDlgProgFill');
        f.style.width = `${done ? 100 : (zh.progressPercent || 0)}%`;
        f.className = `upd-prog-fill${done ? ' is-emerald' : ''}`;
      }
      const btnCancel = $('btnDllDlgCancel'), btnCont = $('btnDllDlgContinue');
      btnCancel.hidden = done; btnCancel.disabled = busy;
      if (done) { btnCont.disabled = false; btnCont.textContent = t('完成并关闭', 'Done'); }
      else if (busy) { btnCont.disabled = true; btnCont.textContent = t('正在更新...', 'Updating...'); }
      else if (running) { btnCont.disabled = true; btnCont.textContent = t('请先关闭游戏', 'Close Game First'); }
      else { btnCont.disabled = false; btnCont.textContent = t('继续更新', 'Continue'); }
    }
  }
  const info = state.info;
  if (info) {
    $('infoHost').textContent = info.hostName || '—';
    $('infoPort').textContent = info.port ? `${info.port} (auto)` : '—';
    $('infoMdns').textContent = info.mdnsService || (info.discoveryMode === 'mdns' ? '_nrfw-trainer._tcp.local.' : '—');
    $('infoPinState').textContent = info.pinRequired ? t('已启用 PIN 验证', 'PIN Required') : t('未启用 PIN', 'No PIN');
    const caps = info.capabilities || {};
    $('spriteCountBadge').textContent = `${caps.spriteCount || 124} sprites`;
    const matrix = $('capsMatrix');
    if (matrix) {
      clearEl(matrix);
      const live = state.snapshot || {};
      const realm = canEditRealm(live);
      const flags = [
        [t('F7 免费升级', 'F7 Free Upgrades'), live.freeUpgradesAvailable],
        [t('芬利/商人补货', 'Finley Restock'), live.vendorsCanRestock || live.finley?.canRestock],
        [t('芬利换位', 'Finley Relocate'), live.finley?.canRelocate],
        [t('传送至芬利', 'Finley Warp'), live.finley?.canTeleportTo],
        [t('解锁低语', 'Whispers Unlock'), live.whispersCanUnlockAll],
        [t('低语传送', 'Whispers Warp'), live.whispersCanTeleport],
        [t('达诺斯完工', 'Danos Finish'), live.danosCanInstantFinish],
        [t('昼夜时间', 'Realm Time'), live.realmTime?.writable],
        [t('动态天气', 'Weather'), live.weather?.writable],
      ];
      for (const [label, available] of flags) {
        const ok = realm && available;
        matrix.appendChild(el('span', { className: `badge ${ok ? 'badge-green' : 'badge-muted'}`, textContent: `${ok ? '●' : '○'} ${label}` }));
      }
    }

    const diagRow = $('updAttachDiagRow'), diagVal = $('infoAttachDiag');
    if (diagRow && diagVal) {
      const diag = describeAttachDiagnostics(state.snapshot);
      if (diag) { diagVal.textContent = diag.text; diagRow.hidden = false; }
      else diagRow.hidden = true;
    }
    const epWrap = $('infoEndpoints');
    clearEl(epWrap);
    const eps = Array.isArray(info.endpoints) && info.endpoints.length ? info.endpoints : (Array.isArray(info.lanIps) ? info.lanIps.map((ip) => ({ ip, kind: 'lan' })) : []);
    if (!eps.length) epWrap.appendChild(el('div', { className: 'hint', textContent: '—' }));
    else for (const ep of eps) {
      const kind = String(ep.kind || 'other').toLowerCase();
      epWrap.appendChild(el('div', { className: 'endpoint-row' }, [
        el('span', { className: `badge ${kind === 'vpn' ? 'badge-vpn' : kind === 'lan' ? 'badge-lan' : 'badge-muted'}`, textContent: kind.toUpperCase() }),
        el('span', { className: 'endpoint-ip', textContent: String(ep.ip || '') }),
        el('span', { className: 'endpoint-adapter', textContent: String(ep.adapterName || '') }),
      ]));
    }
  }
}

// ---- Ctrl+K Command Palette ----
function buildCommandList() {
  const cmds = [];
  const add = (group, title, sub, badge, searchKeys, run) => {
    cmds.push({ group, title, sub, badge, search: `${title} ${sub} ${searchKeys}`.toLowerCase(), run });
  };

  // Tabs
  const gTabs = t('页面导航', 'Navigation');
  add(gTabs, t('核心与职业', 'Core & Combat'), 'Ctrl+1', 'TAB 1', 'core stats combat class 职业 遥测', () => switchTab('core'));
  add(gTabs, t('世界与导航', 'World & Nav'), 'Ctrl+2', 'TAB 2', 'finley map world weather time radar shortcut 芬利 地图 天气 时间 雷达 捷径', () => switchTab('finley'));
  add(gTabs, t('物品与锻造', 'Inventory & Forge'), 'Ctrl+3', 'TAB 3', 'items bag affix forge preset 物品 词条 锻造 预设', () => switchTab('items'));
  add(gTabs, t('附近捷径雷达', 'Shortcuts Radar'), 'NAV', 'RADAR', 'shortcuts radar compass 捷径 雷达', () => { switchTab('finley'); setWorldMode('shortcuts'); });
  add(gTabs, t('升级与伴侣', 'Updates & Companion'), 'Ctrl+4', 'TAB 4', 'updates lan pin zh 升级 连接 汉化', () => switchTab('updates'));

  // Quick Actions
  const realm = canEditRealm(state.snapshot);
  const gAct = t('常用指令', 'Quick Actions');
  if (realm) add(gAct, t('全部商人立即补货 (芬利)', 'Restock Finley & All Vendors'), t('立即刷新芬利与全城商人库存', 'Refresh Finley & town vendor stock now'), 'ACTION', 'restock finley vendor 补货', () => api.restockVendors().catch(() => {}));
  if (realm) add(gAct, t('完成达诺斯建造工程', 'Finish Danos Projects'), t('立即完成进行中的达诺斯建造项目', 'Complete active Danos build projects'), 'ACTION', 'danos build 完成 工程', () => api.finishDanos().catch(() => {}));
  if (realm && state.snapshot?.pestilence?.cleanseAvailable) {
    add(gAct, t('一键消除灾地', 'Cleanse Pestilence'),
      t('仅消除灾地状态与词缀，已刷新怪物可能仍存在', 'Clears outbreak status & affixes; spawned enemies may remain'),
      'PLAGUE', 'pestilence plague cleanse outbreak 灾地 瘟疫 消除 净化',
      () => api.cleansePestilence(state.snapshot?.worldRevision).catch(() => {}));
  }
  if (realm) add(gAct, t('解锁全部低语传送点', 'Unlock All Whispers'), t('批量解锁全部活跃低语传送点', 'Unlock all active Whisper fast-travel nodes'), 'ACTION', 'unlock whisper 低语 全开', () => api.unlockAllWhispers().catch(() => {}));
  add(gAct, t('F9 汉化补丁热重载', 'F9 Hot-Reload Zh-Patch'), t('向运行中的游戏发送 F9 热重载', 'Send F9 hot-reload to running game'), 'F9', 'zh patch reload 汉化 热重载', () => api.hotReloadZhPatch().catch(() => {}));
  add(gAct, t('切换界面语言 (中文 / EN)', 'Toggle Language (ZH / EN)'), '', 'LANG', 'lang english chinese 语言 中英文', () => $('btnLang').click());
  if (realm) for (const tp of TIME_PRESETS) {
    add(gAct, `${t('时间', 'Time')} → ${getLang() === 'en' ? tp.labelEn : tp.labelZh}`, `${tp.hour}:00`, 'TIME', `time ${tp.id} ${tp.labelZh} 时间 昼夜`, () => api.setWorldTime({ preset: tp.id }).catch(() => {}));
  }
  for (const wp of WEATHER_PRESETS) {
    if (!canSetWeatherPreset(state.snapshot, wp.id)) continue;
    add(gAct, `${t('天气', 'Weather')} → ${t(wp.labelZh, wp.labelEn)}`, wp.key, 'WEATHER', `weather ${wp.key} ${wp.labelZh} ${wp.labelEn} 天气`, () => {
      if (canSetWeatherPreset(state.snapshot, wp.id)) api.setWorldWeather({ preset: wp.id }).catch(() => {});
    });
  }

  // Toggles
  const gTg = t('核心开关 & QoL', 'Toggles & QoL');
  // Resolve the live control at execution, including pending/cancel and
  // availability checks. The snapshot used to label this result may be old.
  const clickToggle = selector => {
    const btn = document.querySelector(selector);
    if (!btn || btn.disabled) {
      showToast(t('该开关当前不可用', 'This toggle is unavailable'), false);
      return;
    }
    btn.click();
  };
  const coreToggles = [
    ['lockHp', 'F1', t('实时锁血', 'Lock HP')],
    ['lockStamina', 'F2', t('实时锁体力', 'Lock Stamina')],
    ['infiniteFocus', 'F3', t('无限专注', 'Infinite Focus')],
    ['invincible', 'F4', t('无敌防死', 'Invincible')],
    ['invisible', 'F5', t('隐身模式', 'Invisibility')],
    ['infiniteDurability', 'F6', t('无限耐久', 'Inf Durability')],
    ['freeUpgrades', 'F7', t('免费升级、附魔与建造', 'Free upgrades, enchanting and construction')],
  ];
  for (const [k, hk, lbl] of coreToggles) {
    const on = Boolean(state.snapshot?.toggles?.[k]);
    add(gTg, `${lbl} (${on ? 'ON' : 'OFF'})`, hk, hk, `${k} ${lbl} ${hk}`, () => clickToggle(`[data-toggle="${k}"]`));
  }
  if (realm) for (const def of QOL_TOGGLE_DEFS) {
    const on = Boolean(state.snapshot?.qol?.[def.key]);
    if (!on && !state.snapshot?.qol?.[def.availKey]) continue;
    add(gTg, `${getLang() === 'en' ? def.labelEn : def.labelZh} (${on ? 'ON' : 'OFF'})`, def.hintEn, 'QoL', `${def.key} ${def.labelZh} ${def.labelEn}`, () => clickToggle(`[data-qol="${def.key}"]`));
  }

  // Loadouts
  const loSwap = loadoutSwapState(state.snapshot, realm);
  if (loSwap.canSwap && Array.isArray(api.loadouts) && api.loadouts.length) {
    const gLo = t('配装方案 (一键切换)', 'Build Loadouts');
    for (const lo of api.loadouts) {
      add(gLo, lo.name || lo.id, loadoutCountsLabel(lo), 'SWAP', `loadout swap ${lo.name || ''}`, () => {
        api.applyLoadout({ revision: state.snapshot?.worldRevision, id: lo.id }).catch(() => {});
      });
    }
  }

  // Finley spots & Whispers
  const gMap = t('芬利点位与低语', 'Finley & Whispers');
  for (const sp of (api.finleyCatalog?.spots || [])) {
    if (sp.kind !== 'roaming') continue;
    add(gMap, `${t('芬利', 'Finley')} · ${getLang() === 'en' ? sp.nameEn : sp.nameZh}`, getLang() === 'en' ? sp.regionEn : sp.regionZh, 'SPOT', `finley ${sp.nameZh} ${sp.nameEn} ${sp.regionZh}`, () => {
      switchTab('finley');
      openMapDetail({ type: 'finley', data: sp });
    });
  }
  for (const w of (api.whisperCatalog?.whispers || [])) {
    add(gMap, `${getLang() === 'en' ? w.nameEn : w.nameZh}`, getLang() === 'en' ? w.regionEn : w.regionZh, 'WHISPER', `whisper tp ${w.nameZh} ${w.nameEn} ${w.regionZh}`, () => {
      switchTab('finley');
      openMapDetail({ type: 'whisper', data: w });
    });
  }

  // Build Presets
  const gPre = t('配装预设', 'Build Presets');
  for (const p of (api.presets || [])) {
    add(gPre, getLang() === 'en' ? (p.nameEn || p.nameZh) : (p.nameZh || p.nameEn), getLang() === 'en' ? (p.descEn || '') : (p.descZh || ''), 'PRESET', `preset forge ${p.nameZh} ${p.nameEn}`, () => {
      switchTab('items');
      $('btnModeForge').click();
    });
  }

  return cmds;
}

function renderCmdResults(query) {
  const q = String(query || '').trim().toLowerCase();
  const all = buildCommandList();
  const matched = q ? all.filter((c) => q.split(/\s+/).every((tok) => c.search.includes(tok))) : all.slice(0, 26);
  state.cmdItems = matched.slice(0, 32);
  if (state.cmdActiveIdx >= state.cmdItems.length) state.cmdActiveIdx = 0;

  const wrap = $('cmdResults');
  clearEl(wrap);
  if (!state.cmdItems.length) {
    wrap.appendChild(el('div', { className: 'hint', style: { padding: '20px', textAlign: 'center' }, textContent: t('无匹配指令', 'No matching commands') }));
    return;
  }
  let lastGroup = '';
  state.cmdItems.forEach((item, idx) => {
    if (item.group !== lastGroup) {
      lastGroup = item.group;
      wrap.appendChild(el('div', { className: 'cmd-group-label', textContent: item.group }));
    }
    wrap.appendChild(el('button', {
      type: 'button',
      className: `cmd-item${idx === state.cmdActiveIdx ? ' is-active' : ''}`,
      role: 'option',
      onclick: () => executeCmdAt(idx),
    }, [
      el('div', { className: 'cmd-item-left' }, [
        el('span', { className: 'cmd-item-title', textContent: item.title }),
        item.sub ? el('span', { className: 'cmd-item-sub', textContent: item.sub }) : null,
      ]),
      el('span', { className: 'cmd-item-badge mono', textContent: item.badge }),
    ]));
  });
}

function openCmdPalette() {
  const dlg = $('cmdPalette');
  if (!dlg) return;
  if (!dlg.open) {
    ensureFinleyAndWhisperCatalogs();
    playSfx('sheetOpen', { haptic: false });
    dlg.showModal();
  }
  state.cmdActiveIdx = 0;
  $('cmdInput').value = '';
  renderCmdResults('');
  $('cmdInput').focus();
}

function executeCmdAt(idx) {
  const item = state.cmdItems[idx];
  if (!item) return;
  $('cmdPalette').close();
  playSfx('primary', { haptic: false });
  item.run();
}

function renderAll() {
  renderConnectionPill();
  renderVitalsAndToggles();
  renderLoadouts();
  renderClasses();
  renderCurrencyAndRecipes();
  renderBagGrid();
  renderInspector();
  renderActiveAffixes();
  renderSpawnCatalog();
  renderAffixCatalog();
  renderPresetsList();
  if (state.activeTab === 'finley') renderFinleyAndWorld();
  if (state.activeTab === 'finley' && state.worldMode === 'shortcuts') renderShortcuts();
  if (state.activeTab === 'updates') renderUpdatesAndLan();
}

// ---- Dialog Fallbacks ----
function openPinDialog(errorMsg = '') {
  const dlg = $('pinDialog');
  $('inputPin').value = api.getPin();
  const errEl = $('pinError');
  if (errorMsg) { errEl.textContent = errorMsg; errEl.hidden = false; }
  else errEl.hidden = true;
  if (!dlg.open) { playSfx('sheetOpen', { haptic: false }); dlg.showModal(); }
  $('inputPin').focus();
  $('inputPin').select();
}

function setupDialogFallbacks() {
  for (const id of ['pinDialog', 'cmdPalette']) {
    const dlg = $(id);
    if (!dlg) continue;
    if (!('closedBy' in HTMLDialogElement.prototype)) {
      const outside = (e) => { const r = dlg.getBoundingClientRect(); return e.clientX < r.left || e.clientX > r.right || e.clientY < r.top || e.clientY > r.bottom; };
      let downOut = false;
      dlg.addEventListener('pointerdown', (e) => { downOut = outside(e); });
      dlg.addEventListener('pointerup', (e) => { if (downOut && outside(e) && dlg.open) dlg.close(); });
    }
    dlg.addEventListener('close', () => { dlg.returnValue = ''; playSfx('sheetClose', { haptic: false }); });
  }
}

// ---- Event Bindings ----
const rateControls = createRateControls({
  mobile: false,
  revision: () => state.snapshot?.worldRevision,
  send: payload => api.setQol(payload),
  tap: () => { playSfx('tap'); },
});

function bindEvents() {
  // SFX toggles
  const toggleSfx = () => {
    const next = window.NrfwSfx ? window.NrfwSfx.toggle() : true;
    syncSfxButton();
    showToast(soundToggleToast(next), true, { silentSfx: true });
  };
  $('btnSfx')?.addEventListener('click', toggleSfx);
  $('btnSfxUpdates')?.addEventListener('click', toggleSfx);
  window.addEventListener('nrfw-sfx-change', syncSfxButton);

  // Command palette button + global Ctrl+K / Ctrl+1..5
  $('btnCmdPalette')?.addEventListener('click', openCmdPalette);
  $('btnCmdClear')?.addEventListener('click', () => $('cmdPalette').close());
  $('cmdInput')?.addEventListener('input', (e) => { state.cmdActiveIdx = 0; renderCmdResults(e.target.value); });
  $('cmdInput')?.addEventListener('keydown', (e) => {
    if (e.key === 'ArrowDown') { e.preventDefault(); if (state.cmdItems.length) state.cmdActiveIdx = (state.cmdActiveIdx + 1) % state.cmdItems.length; renderCmdResults(e.target.value); }
    else if (e.key === 'ArrowUp') { e.preventDefault(); if (state.cmdItems.length) state.cmdActiveIdx = (state.cmdActiveIdx - 1 + state.cmdItems.length) % state.cmdItems.length; renderCmdResults(e.target.value); }
    else if (e.key === 'Enter') { e.preventDefault(); executeCmdAt(state.cmdActiveIdx); }
  });
  document.addEventListener('keydown', (e) => {
    if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'k') {
      e.preventDefault();
      openCmdPalette();
    } else if ((e.ctrlKey || e.metaKey) && e.key >= '1' && e.key <= '4' && !e.shiftKey && !e.altKey) {
      e.preventDefault();
      switchTab(TAB_KEYS[Number(e.key) - 1]);
    } else if (e.key === 'Escape' && $('cmdPalette')?.open) {
      e.preventDefault();
      e.stopPropagation();
      $('cmdPalette').close();
    } else if (e.key === 'Escape' && !$('qtyPopover').hidden) {
      closeQtyPopover();
    }
  }, true);

  // Language switch
  $('btnLang').addEventListener('click', () => {
    const next = getLang() === 'en' ? 'zh' : 'en';
    setLang(next);
    clearToast();
    const statusEl = $('lastActionStatus');
    if (statusEl) statusEl.textContent = '';
    if (state.snapshot?.lastActionSeq) state.lastActionSeq = state.snapshot.lastActionSeq;
    playSfx('tap');
    applyStaticI18n();
    api.setServerLang(next).catch(() => {});
  });

  // Access mode switcher menu & risk confirmation modal
  {
    const trigger = $('connPill');
    const menu = $('accessModeMenu');
    const group = menu?.querySelector('[focusgroup~="menu"]');
    const riskDlg = $('riskConfirmDialog');
    let enterOnOpen = false;
    let pointerOpened = false;

    const closeModeMenu = (restoreFocus = false) => {
      if (!menu) return;
      if (typeof menu.hidePopover === 'function') {
        try { menu.hidePopover(); } catch { /* ignore */ }
      } else {
        menu.hidden = true;
        trigger?.setAttribute('aria-expanded', 'false');
      }
      if (restoreFocus && trigger) trigger.focus({ preventScroll: true });
    };

    const positionMenuFallback = () => {
      if (!menu || !trigger) return;
      if (typeof CSS !== 'undefined' && typeof CSS.supports === 'function' && CSS.supports('position-area', 'block-end')) return;
      const tr = trigger.getBoundingClientRect();
      const mr = menu.getBoundingClientRect();
      const mw = mr.width || 256;
      const left = Math.max(8, Math.min(window.innerWidth - mw - 8, tr.right - mw));
      const top = Math.max(8, tr.bottom + 6);
      menu.style.left = `${left}px`;
      menu.style.top = `${top}px`;
    };

    const applyMode = async (mode, acknowledgeRisk = false) => {
      try {
        await api.setAccessMode(mode, acknowledgeRisk);
        const msg = mode === 'readonly'
          ? t('已切换为只读模式（已禁止所有写入）', 'Switched to Read-Only mode (all writes blocked)')
          : mode === 'risk'
            ? t('已切换为风险模式（风险自负）', 'Switched to Risk Mode (at your own risk)')
            : t('已恢复默认自动检测模式', 'Restored default auto-detect mode');
        showToast(msg, mode !== 'risk');
      } catch (err) {
        showToast(err?.message || t('模式切换失败', 'Failed to switch mode'), false);
      }
    };

    const requestMode = (mode) => {
      if (mode === 'risk' && state.snapshot?.accessMode !== 'risk' && !state.snapshot?.riskModeActive) {
        if (riskDlg && typeof riskDlg.showModal === 'function') {
          riskDlg.returnValue = '';
          riskDlg.showModal();
          return;
        }
        if (!window.confirm(I18N.riskConfirmDesc[getLang() === 'en' ? 1 : 0])) return;
        applyMode('risk', true);
        return;
      }
      applyMode(mode, false);
    };

    if (riskDlg) {
      riskDlg.addEventListener('close', () => {
        const result = riskDlg.returnValue;
        riskDlg.returnValue = '';
        if (result === 'confirm') applyMode('risk', true);
      });
    }

    if (trigger && menu && group) {
      const supportsCommand = typeof HTMLButtonElement !== 'undefined' && 'commandForElement' in HTMLButtonElement.prototype;
      const supportsPopover = typeof HTMLElement !== 'undefined' && Object.hasOwn(HTMLElement.prototype, 'popover');
      if (!supportsCommand && supportsPopover) {
        trigger.removeAttribute('commandfor');
        trigger.removeAttribute('command');
        trigger.setAttribute('popovertarget', 'accessModeMenu');
      }
      if (!('focusGroup' in HTMLElement.prototype)) {
        group.setAttribute('role', 'menu');
        group.addEventListener('keydown', (event) => {
          if (!['ArrowDown', 'ArrowUp', 'Home', 'End'].includes(event.key)) return;
          const items = [...group.querySelectorAll('button')].filter((b) => !b.hidden && !b.disabled);
          if (!items.length) return;
          const idx = items.indexOf(document.activeElement);
          const next = event.key === 'Home' ? 0
            : event.key === 'End' ? items.length - 1
              : (idx + (event.key === 'ArrowUp' ? -1 : 1) + items.length) % items.length;
          event.preventDefault();
          event.stopPropagation();
          items[next].focus({ preventScroll: true });
        }, true);
      }

      trigger.addEventListener('pointerdown', () => { pointerOpened = true; });
      trigger.addEventListener('keydown', (e) => {
        if (e.key === 'ArrowDown' || e.key === 'Enter' || e.key === ' ') {
          pointerOpened = false;
          enterOnOpen = true;
          if (e.key === 'ArrowDown') {
            e.preventDefault();
            if (supportsPopover && menu.matches(':popover-open')) {
              const first = [...group.querySelectorAll('button')].find((b) => !b.hidden && !b.disabled);
              first?.focus({ preventScroll: true });
            } else {
              trigger.click();
            }
          }
        }
      });

      if (supportsPopover) {
        menu.addEventListener('toggle', (e) => {
          const open = e.newState === 'open';
          trigger.setAttribute('aria-expanded', open ? 'true' : 'false');
          if (open) {
            positionMenuFallback();
            if (enterOnOpen && !pointerOpened) {
              const first = [...group.querySelectorAll('button')].find((b) => !b.hidden && !b.disabled);
              first?.focus({ preventScroll: true });
            }
            enterOnOpen = false;
          } else {
            pointerOpened = false;
          }
        });
      } else {
        menu.hidden = true;
        trigger.addEventListener('click', () => {
          menu.hidden = !menu.hidden;
          trigger.setAttribute('aria-expanded', menu.hidden ? 'false' : 'true');
          if (!menu.hidden) positionMenuFallback();
        });
      }

      group.addEventListener('keydown', (e) => {
        if (e.key === 'Escape') {
          e.preventDefault();
          closeModeMenu(true);
        } else if (e.key === 'Tab') {
          closeModeMenu(false);
        }
      });

      for (const btn of group.querySelectorAll('button[data-access-mode]')) {
        btn.addEventListener('pointermove', () => {
          if (document.activeElement !== btn) btn.focus({ preventScroll: true });
        });
        btn.addEventListener('click', () => {
          const mode = btn.dataset.accessMode;
          closeModeMenu(false);
          requestMode(mode);
        });
      }
    }
  }

  // Main tabs
  for (const btn of document.querySelectorAll('.tab-bar .tab-btn')) {
    btn.addEventListener('click', () => switchTab(btn.dataset.tab));
  }
  const panelToTab = { panelCore: 'core', panelFinley: 'finley', panelItems: 'items', panelUpdates: 'updates' };
  for (const [pid, tk] of Object.entries(panelToTab)) {
    $(pid)?.addEventListener('beforematch', () => switchTab(tk, { skipFocus: true }));
  }
  $('btnWorldModeFinley')?.addEventListener('click', () => setWorldMode('finley'));
  $('btnWorldModeShortcuts')?.addEventListener('click', () => setWorldMode('shortcuts'));
  $('btnRadarShowMap')?.addEventListener('click', (e) => {
    state.radarShowMap = !state.radarShowMap;
    e.currentTarget.setAttribute('aria-pressed', String(state.radarShowMap));
    drawRadarCompass(performance.now());
  });

  // PIN modal
  $('btnPinModal').addEventListener('click', () => openPinDialog());
  $('btnOpenPinFromUpdates').addEventListener('click', () => openPinDialog());
  $('btnPinCancel').addEventListener('click', () => $('pinDialog').close());
  $('btnPinCancelX').addEventListener('click', () => $('pinDialog').close());
  $('btnPinClear').addEventListener('click', () => { api.clearPin(); $('inputPin').value = ''; $('pinDialog').close(); bootstrapConnection(); });
  $('pinForm').addEventListener('submit', async (e) => {
    e.preventDefault();
    api.setPin($('inputPin').value.trim());
    try {
      await api.getSnapshot();
      $('pinDialog').close();
      showToast(t('PIN 验证成功', 'PIN verified'), true);
      bootstrapConnection();
    } catch (err) {
      $('pinError').textContent = err.authRequired ? t('PIN 错误，请重试', 'Invalid PIN') : (err.message || t('连接失败', 'Connection failed'));
      $('pinError').hidden = false;
    }
  });

  // Dirty input guards
  const trackDirty = (id, key = id) => {
    const n = $(id);
    if (!n) return;
    n.addEventListener('focus', () => state.dirtyInputs.add(key));
    n.addEventListener('blur', () => state.dirtyInputs.delete(key));
  };
  trackDirty('inputLevel'); trackDirty('inputCerim');
  trackDirty('inputGold', 'currencySplit'); trackDirty('inputSilver', 'currencySplit'); trackDirty('inputCopper', 'currencySplit');
  trackDirty('inputCrucible'); trackDirty('rangeSpeedMult'); trackDirty('rangeParryMult'); trackDirty('inputParryMult');
  trackDirty('rangeRealmHour');

  // F1-F7 Toggles
  for (const btn of document.querySelectorAll('#togglesGrid .toggle-tile')) {
    btn.addEventListener('click', () => {
      const key = btn.dataset.toggle;
      if (key === 'freeUpgrades') {
        const control = api.freeUpgradesControl;
        if (control.available) api.setToggles({ freeUpgrades: control.next }).catch(() => {});
        return;
      }
      const snap = state.snapshot;
      if (snap?.writeAllowed) api.togglePersonal(key, snap.worldRevision).catch(() => {});
    });
  }

  // Speed multiplier QoL
  $('btnSpeedToggle')?.addEventListener('click', () => {
    const next = $('btnSpeedToggle').getAttribute('aria-pressed') !== 'true';
    $('btnSpeedToggle').setAttribute('aria-pressed', next ? 'true' : 'false');
    playSfx(next ? 'toggleOn' : 'toggleOff');
    api.setQol({ speedMultEnabled: next, speedMultiplier: clamp($('rangeSpeedMult').value, 1.0, 2.5) }).catch(() => {});
  });
  $('rangeSpeedMult')?.addEventListener('input', (e) => {
    $('valSpeedMult').textContent = `${Number(e.target.value).toFixed(1)}×`;
  });
  $('rangeSpeedMult')?.addEventListener('change', (e) => {
    api.setQol({ speedMultiplier: clamp(e.target.value, 1.0, 2.5) }).catch(() => {});
  });

  // Parry window multiplier QoL (slider + numeric box)
  const commitParryPc = (raw, send) => {
    const num = Number(raw);
    const val = Number.isFinite(num) ? Math.round(clamp(num, 1.0, 3.0) * 100) / 100 : 1.0;
    const fmt = (val < 1.005 ? 1.0 : val).toFixed(2);
    if ($('rangeParryMult') && document.activeElement !== $('rangeParryMult')) $('rangeParryMult').value = fmt;
    if ($('inputParryMult') && document.activeElement !== $('inputParryMult')) $('inputParryMult').value = fmt;
    if (send) {
      api.setQol({ parryWindowMultiplier: Number(fmt) }).catch(() => {});
    }
    return Number(fmt);
  };
  $('rangeParryMult')?.addEventListener('input', (e) => {
    const v = Math.round(clamp(Number(e.target.value) || 1.0, 1.0, 3.0) * 100) / 100;
    if ($('inputParryMult')) $('inputParryMult').value = v.toFixed(2);
  });
  $('rangeParryMult')?.addEventListener('change', (e) => {
    const v = commitParryPc(e.target.value, true);
    if ($('inputParryMult')) $('inputParryMult').value = v.toFixed(2);
  });
  $('inputParryMult')?.addEventListener('change', (e) => {
    const v = commitParryPc(e.target.value, true);
    e.target.value = v.toFixed(2);
    if ($('rangeParryMult')) $('rangeParryMult').value = v.toFixed(2);
  });
  $('inputParryMult')?.addEventListener('keydown', (e) => {
    if (e.key === 'Enter') {
      e.preventDefault();
      state.dirtyInputs.delete('inputParryMult');
      const v = commitParryPc(e.target.value, true);
      e.target.value = v.toFixed(2);
      if ($('rangeParryMult')) $('rangeParryMult').value = v.toFixed(2);
      e.target.blur();
    }
  });

  // Level / Cerim / Classes
  $('btnLevelApply').addEventListener('click', () => { state.dirtyInputs.delete('inputLevel'); playSfx('primary'); api.setLevel(clamp($('inputLevel').value, 1, 60)).catch(() => {}); });
  $('btnLevelMax').addEventListener('click', () => { state.dirtyInputs.delete('inputLevel'); playSfx('primary'); api.setLevel(60).catch(() => {}); });
  for (const b of document.querySelectorAll('[data-level-delta]')) b.addEventListener('click', () => { playSfx('tap'); api.addLevel(Number(b.dataset.levelDelta)).catch(() => {}); });
  $('btnCerimApply').addEventListener('click', () => { state.dirtyInputs.delete('inputCerim'); playSfx('primary'); api.setCerimCore(clamp($('inputCerim').value, 0, 99999)).catch(() => {}); });
  for (const b of document.querySelectorAll('[data-cerim-delta]')) b.addEventListener('click', () => { playSfx('tap'); api.addCerimCore(Number(b.dataset.cerimDelta)).catch(() => {}); });
  $('btnCerimUnlockAll')?.addEventListener('click', () => { playSfx('primary'); api.unlockAllCores().catch(() => {}); });

  // Loadouts
  $('btnLoadoutRefresh')?.addEventListener('click', () => { playSfx('tap'); refreshLoadouts(); });
  $('loadoutSaveForm')?.addEventListener('submit', (e) => {
    e.preventDefault();
    if (e.isComposing) return;
    handleSaveLoadout('');
  });
  $('btnLoadoutOverwrite')?.addEventListener('click', () => {
    if (!state.selectedLoadoutId) return;
    handleSaveLoadout(state.selectedLoadoutId);
  });

  $('btnActiveSet').addEventListener('click', () => { playSfx('primary'); api.setClassInsight(Number(state.snapshot?.activeClassId) || state.selectedClassId, clamp($('inputActiveInsight').value, 0, 60000), true).catch(() => {}); });
  $('btnActiveMax').addEventListener('click', () => { playSfx('primary'); api.setClassInsight(Number(state.snapshot?.activeClassId) || state.selectedClassId, 60000, true).catch(() => {}); });
  for (const b of document.querySelectorAll('[data-active-delta]')) b.addEventListener('click', () => { playSfx('tap'); api.addClassInsight(Number(state.snapshot?.activeClassId) || state.selectedClassId, Number(b.dataset.activeDelta)).catch(() => {}); });
  $('btnClassSet').addEventListener('click', () => { playSfx('primary'); api.setClassInsight(state.selectedClassId, clamp($('inputClassInsight').value, 0, 60000), true).catch(() => {}); });
  $('btnClassMax').addEventListener('click', () => { playSfx('primary'); api.setClassInsight(state.selectedClassId, 60000, true).catch(() => {}); });
  for (const b of document.querySelectorAll('[data-class-delta]')) b.addEventListener('click', () => { playSfx('tap'); api.addClassInsight(state.selectedClassId, Number(b.dataset.classDelta)).catch(() => {}); });
  $('btnSelectActiveClass').addEventListener('click', () => { const cid = Number(state.snapshot?.activeClassId); if (cid) { state.selectedClassId = cid; renderClasses(); } });
  $('btnAllAdd10k').addEventListener('click', () => { playSfx('primary'); api.addAllClassesInsight(10000).catch(() => {}); });
  $('btnUnlockAllClasses').addEventListener('click', () => { playSfx('primary'); api.unlockAllClasses().catch(() => {}); });

  // Finley & World Studio controls
  $('btnFinleyRestock')?.addEventListener('click', () => { playSfx('primary'); api.restockVendors().then(() => showToast(t('已请求全部商人补货', 'Restock requested'), true)).catch(() => {}); });
  $('btnRestockAllWorld')?.addEventListener('click', () => { playSfx('primary'); api.restockVendors().then(() => showToast(t('已请求全部商人补货', 'Restock requested'), true)).catch(() => {}); });
  $('btnFinleyTeleport')?.addEventListener('click', () => { playSfx('primary'); api.teleportFinley().catch(() => {}); });
  $('btnFinleyRelocate')?.addEventListener('click', () => { playSfx('primary'); api.relocateFinley($('selectFinleySpot').value).catch(() => {}); });
  $('btnUnlockAllWhispers')?.addEventListener('click', () => { playSfx('primary'); api.unlockAllWhispers().catch(() => {}); });
  $('btnDanosFinish')?.addEventListener('click', () => { playSfx('primary'); api.finishDanos().catch(() => {}); });
  $('btnCleansePestilence')?.addEventListener('click', () => {
    const btn = $('btnCleansePestilence');
    if (!btn || btn.disabled) return;
    const rev = Number(btn.dataset.worldRev);
    if (!Number.isSafeInteger(rev) || rev !== state.snapshot?.worldRevision) return;
    playSfx('primary');
    api.cleansePestilence(rev)
      .then(() => showToast(t('已请求消除灾地（仅消除灾地状态与词缀，已刷新怪物可能仍存在）', 'Cleanse requested (clears outbreak status & affixes; spawned enemies may remain)'), true))
      .catch(() => {});
  });
  $('btnTimePause')?.addEventListener('click', () => {
    const next = $('btnTimePause').getAttribute('aria-pressed') !== 'true';
    api.setWorldTime({ paused: next }).catch(() => {});
  });
  $('rangeRealmHour')?.addEventListener('input', (e) => { $('valRealmTime').textContent = formatHourHHMM(e.target.value); });
  $('rangeRealmHour')?.addEventListener('change', (e) => { api.setWorldTime({ hour: Number(e.target.value) }).catch(() => {}); });
  $('btnWeatherDynamic')?.addEventListener('click', () => {
    if (!canSetWeatherPreset(state.snapshot, 0)) return;
    const next = $('btnWeatherDynamic').getAttribute('aria-pressed') !== 'true';
    api.setWorldWeather({ enabled: next }).catch(() => {});
  });

  // Finley offer filter tabs
  for (const btn of document.querySelectorAll('#finleyOfferFilters .pill-btn')) {
    btn.addEventListener('click', () => {
      state.finleyOfferFilter = btn.dataset.offerFilter;
      for (const b of document.querySelectorAll('#finleyOfferFilters .pill-btn')) b.setAttribute('aria-pressed', b === btn ? 'true' : 'false');
      renderFinleyOffers();
    });
  }

  // Isola Sacra World Map interactions
  for (const btn of document.querySelectorAll('#mapLayerToggles .pill-btn')) {
    btn.addEventListener('click', () => {
      const k = btn.dataset.layer;
      state.mapLayers[k] = !state.mapLayers[k];
      btn.setAttribute('aria-pressed', state.mapLayers[k] ? 'true' : 'false');
      drawIsolaMap(performance.now());
    });
  }
  // Manual Black Trench / Isola Sacra map switch button (auto-follows hero by default)
  const mapZoomBtns = document.querySelector('#worldRightMap .map-zoom-btns');
  if (mapZoomBtns && !$('btnMapSwitchTrench')) {
    const swBtn = el('button', {
      id: 'btnMapSwitchTrench',
      type: 'button',
      className: 'btn btn-xs filter-chip',
      'aria-pressed': 'false',
      textContent: t('黑沟渠', 'Trench'),
    });
    swBtn.addEventListener('click', () => {
      const next = !state.mapTrench;
      state.mapViewOverride = next;
      const heroOnNext = Boolean(state.poseTarget.valid && (state.lastHeroInTrench === next));
      switchPcActiveMap(next, { keepFollow: heroOnNext });
      playSfx('tap');
      drawIsolaMap(performance.now());
    });
    mapZoomBtns.insertBefore(swBtn, $('btnMapFollow') || mapZoomBtns.firstChild);
    syncPcMapChrome();
  }
  $('btnMapFollow')?.addEventListener('click', () => {
    state.mapViewOverride = null;
    if (state.poseTarget.valid && state.mapTrench !== state.lastHeroInTrench) {
      switchPcActiveMap(state.lastHeroInTrench, { keepFollow: true });
    }
    state.mapAutoZoomed = true;
    if (state.mapZoom < 1.35) state.mapZoom = 1.8;
    setPcMapFollowHero(true);
    stepPcMapFollow(1);
    playSfx('tap');
    drawIsolaMap(performance.now());
  });
  $('btnMapZoomIn')?.addEventListener('click', () => { state.mapTrenchNeedsFrame = false; state.mapZoom = clamp(state.mapZoom * 1.3, 1, 4.5); clampPcMapPan(); drawIsolaMap(performance.now()); });
  $('btnMapZoomOut')?.addEventListener('click', () => { state.mapTrenchNeedsFrame = false; state.mapZoom = clamp(state.mapZoom / 1.3, 1, 4.5); if (state.mapZoom === 1) { state.mapPanX = 0; state.mapPanY = 0; } clampPcMapPan(); drawIsolaMap(performance.now()); });
  $('btnMapReset')?.addEventListener('click', () => {
    if (state.mapTrench) {
      applyPcTrenchFraming();
    } else {
      state.mapZoom = 1; state.mapPanX = 0; state.mapPanY = 0; state.mapTrenchNeedsFrame = false;
    }
    state.mapAutoZoomed = true;
    setPcMapFollowHero(false);
    drawIsolaMap(performance.now());
  });
  $('btnMapDetailClose')?.addEventListener('click', () => { $('mapDetailCard').hidden = true; state.mapSelectedPin = null; });

  const mapCanvas = $('isolaMapCanvas');
  if (mapCanvas) {
    mapCanvas.addEventListener('wheel', (e) => {
      e.preventDefault();
      state.mapTrenchNeedsFrame = false;
      state.mapZoom = clamp(state.mapZoom * (e.deltaY < 0 ? 1.15 : 0.87), 1, 4.5);
      if (state.mapZoom === 1) { state.mapPanX = 0; state.mapPanY = 0; }
      clampPcMapPan();
      drawIsolaMap(performance.now());
    }, { passive: false });
    mapCanvas.addEventListener('pointerdown', (e) => {
      state.mapTrenchNeedsFrame = false;
      state.mapDragging = true; state.mapDragMoved = false;
      state.mapDragStartX = e.clientX - state.mapPanX;
      state.mapDragStartY = e.clientY - state.mapPanY;
      mapCanvas.setPointerCapture?.(e.pointerId);
    });
    mapCanvas.addEventListener('pointermove', (e) => {
      const r = mapCanvas.getBoundingClientRect();
      const mx = e.clientX - r.left, my = e.clientY - r.top;
      if (state.mapDragging) {
        const nx = e.clientX - state.mapDragStartX, ny = e.clientY - state.mapDragStartY;
        if (Math.hypot(nx - state.mapPanX, ny - state.mapPanY) > 3) {
          state.mapDragMoved = true;
          setPcMapFollowHero(false);
        }
        state.mapPanX = nx; state.mapPanY = ny;
        clampPcMapPan(r.width, r.height);
        drawIsolaMap(performance.now());
        return;
      }
      const { ox, oy, size } = getMapTransform(r.width, r.height);
      const u = (mx - ox) / size, v = (my - oy) / size;
      const world = unprojectActiveMap(state.mapTrench, u, v, api.finleyCatalog?.projection || ISOLA_MAP_PROJECTION);
      $('mapCoordsReadout').textContent = `X ${world.x.toFixed(0)} · Z ${world.z.toFixed(0)}`;
      let best = null, bestD = 999;
      for (const p of state.mapPins) {
        const d = Math.hypot(mx - p.sx, my - p.sy);
        if (d <= p.r && d < bestD) { best = p; bestD = d; }
      }
      state.mapHoveredPin = best;
      mapCanvas.style.cursor = best ? 'pointer' : 'grab';
    });
    mapCanvas.addEventListener('pointerup', (e) => {
      const wasDrag = state.mapDragMoved;
      state.mapDragging = false;
      if (!wasDrag && state.mapHoveredPin) {
        playSfx('tap');
        openMapDetail(state.mapHoveredPin);
      }
      mapCanvas.releasePointerCapture?.(e.pointerId);
    });
  }
  window.addEventListener('resize', () => {
    if (state.activeTab === 'finley') {
      resizeIsolaCanvas();
      clampPcMapPan();
      drawIsolaMap(performance.now());
    }
  });

  // Currency & recipes
  $('btnGoldSet').addEventListener('click', () => { state.dirtyInputs.delete('currencySplit'); playSfx('coin'); api.setGoldSplit($('inputGold').value, $('inputSilver').value, $('inputCopper').value).catch(() => {}); });
  for (const b of document.querySelectorAll('[data-gold-delta]')) b.addEventListener('click', () => { playSfx('coin'); api.addGoldCopper(Number(b.dataset.goldDelta)).catch(() => {}); });
  $('btnCrucibleSet').addEventListener('click', () => { state.dirtyInputs.delete('inputCrucible'); playSfx('coin'); api.setCrucible(clamp($('inputCrucible').value, 0, 999999999)).catch(() => {}); });
  $('btnUnlockRecipes').addEventListener('click', () => { playSfx('primary'); api.unlockAllRecipes().catch(() => {}); });

  // Bag & Inspector
  $('inputBagSearch').addEventListener('input', (e) => {
    state.bagSearch = e.target.value;
    const previous = state.selectedBagRef;
    renderBagGrid();
    if (previous !== state.selectedBagRef) {
      syncDraftFromSelectedBagItem();
      renderInspector();
      renderActiveAffixes();
    }
  });
  $('btnBagRefresh').addEventListener('click', () => api.refreshBag().catch(() => {}));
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
  $('chkPcFreeMode')?.addEventListener('change', (e) => {
    state.freeMode = Boolean(e.target.checked);
    renderInspector();
    renderActiveAffixes();
    renderSpawnCatalog();
    renderPcGems();
    renderPcRunes();
  });
  $('pcLevelTierBtns')?.addEventListener('click', (e) => {
    const btn = e.target.closest('button[data-lvl]');
    if (!btn || !$('inputItemLevel')) return;
    $('inputItemLevel').value = String(clamp(Number(btn.dataset.lvl), 1, pcMaxLevel()));
  });
  $('pcForgeLvlTierBtns')?.addEventListener('click', (e) => {
    const btn = e.target.closest('button[data-lvl]');
    if (!btn || !$('inputForgeLvl')) return;
    $('inputForgeLvl').dataset.userEdited = '1';
    $('inputForgeLvl').value = String(clamp(Number(btn.dataset.lvl), 1, pcMaxLevel()));
  });
  $('inputForgeLvl')?.addEventListener('input', (e) => { e.target.dataset.userEdited = '1'; });
  $('btnItemStatsApply').addEventListener('click', () => {
    const bi = getSelectedBagItem(); if (!bi) return;
    const meta = api.itemsByGuid.get(String(bi.itemGuid));
    const { stackable } = itemCapabilities(meta, bi);
    const req = {
      ...itemTarget(bi),
      ...(state.freeMode ? { freeMode: true } : {}),
    };
    if (stackable) {
      req.setCount = true;
      req.count = clamp($('inputItemCount').value, 1, 9999);
    } else {
      req.setLevel = true;
      req.level = clamp($('inputItemLevel').value, 1, pcMaxLevel());
      if (!$('selectItemRarity').disabled) {
        req.setRarity = true;
        req.rarity = clamp($('selectItemRarity').value, 0, 3);
      }
    }
    api.editItemStats(req).catch(() => {});
  });
  $('btnItemSeedReroll')?.addEventListener('click', () => {
    const nextSeed = Math.floor(Math.random() * 2147483647);
    if ($('inputItemSeed')) $('inputItemSeed').value = String(nextSeed);
  });
  $('btnItemAdvApply')?.addEventListener('click', () => {
    const bi = getSelectedBagItem(); if (!bi) return;
    const maxLv = pcMaxLevel();
    const req = {
      ...itemTarget(bi),
      freeMode: Boolean(state.freeMode),
      setCreationLevel: true,
      creationLevel: clamp($('inputItemCreationLevel')?.value || bi.level || 1, 1, maxLv),
      setSeed: true,
      seed: Math.trunc(Number($('inputItemSeed')?.value) || 0),
      setDurability: true,
      durability: clamp(Math.trunc(Number($('inputItemDurability')?.value) || 0), 0, 100000),
    };
    api.editItemStats(req).then(() => showToast(t('已应用高级底材属性', 'Applied advanced base fields'), true)).catch(() => {});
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
    const cap = itemCapabilities(meta, bi);
    const free = Boolean(state.freeMode);
    const isUnique = Boolean(meta?.isUnique);
    const req = { ...itemTarget(bi), ...(free ? { freeMode: true } : {}) };
    if ((cap.sockets || free) && cap.potential && !isUnique && !$('selectPotSockets').disabled) {
      req.setPotentialGemSlots = true;
      req.potentialGemSlots = clamp($('selectPotSockets').value, 0, 4);
    } else if ((cap.sockets || free) && (isUnique || !cap.potential) && !$('selectPotSockets').disabled) {
      req.setExtraGemSlots = true;
      req.extraGemSlots = clamp($('selectPotSockets').value, 0, 3);
    }
    if (cap.potential && !$('inputStoredPot').disabled) {
      req.setStoredPotential = true;
      req.storedPotential = clamp($('inputStoredPot').value, 0, 999);
    }
    if (cap.potential && !isUnique && (cap.links || free) && !$('selectFusionLinks').disabled) {
      req.setFusionLinks = true;
      req.fusionLinks = clamp($('selectFusionLinks').value, 0, 2);
    }
    api.editItemStats(req).catch(() => {});
  });

  // 5-Mode Switcher
  const setEditorMode = (mode) => {
    state.editorMode = mode;
    $('btnModeSpawn')?.setAttribute('aria-selected', mode === 'spawn' ? 'true' : 'false');
    $('btnModeAffix')?.setAttribute('aria-selected', mode === 'affix' ? 'true' : 'false');
    $('btnModeGems')?.setAttribute('aria-selected', mode === 'gems' ? 'true' : 'false');
    $('btnModeRunes')?.setAttribute('aria-selected', mode === 'runes' ? 'true' : 'false');
    $('btnModeForge')?.setAttribute('aria-selected', mode === 'forge' ? 'true' : 'false');
    $('paneSpawn').hidden = mode !== 'spawn';
    $('paneAffix').hidden = mode !== 'affix';
    if ($('paneGems')) $('paneGems').hidden = mode !== 'gems';
    if ($('paneRunes')) $('paneRunes').hidden = mode !== 'runes';
    $('paneForge').hidden = mode !== 'forge';
    if (mode === 'forge') { refreshPresets(); refreshForgePresets(); }
    if (mode === 'gems') { ensurePcForgeRules(); renderPcGems(); }
    if (mode === 'runes') { ensurePcForgeRules(); renderPcRunes(); }
    playSfx('tab');
  };
  $('btnModeSpawn').addEventListener('click', () => setEditorMode('spawn'));
  $('btnModeAffix').addEventListener('click', () => setEditorMode('affix'));
  $('btnModeGems')?.addEventListener('click', () => setEditorMode('gems'));
  $('btnModeRunes')?.addEventListener('click', () => setEditorMode('runes'));
  $('btnModeForge').addEventListener('click', () => setEditorMode('forge'));

  // Spawner
  $('inputSpawnSearch').addEventListener('input', (e) => { state.spawnSearch = e.target.value; state.spawnLimit = 120; renderSpawnCatalog(); });
  $('selectSpawnCat').addEventListener('change', (e) => { state.spawnCat = Number(e.target.value); state.spawnLimit = 120; renderSpawnCatalog(); });
  $('selectSpawnWeaponClass')?.addEventListener('change', (e) => { state.spawnWeaponClass = Number(e.target.value); state.spawnLimit = 120; renderSpawnCatalog(); });
  $('selectSpawnCharClass')?.addEventListener('change', (e) => { state.spawnCharClass = Number(e.target.value); state.spawnLimit = 120; renderSpawnCatalog(); });
  $('btnSpawnMore').addEventListener('click', () => { state.spawnLimit += 180; renderSpawnCatalog(); });
  $('btnGiveItem').addEventListener('click', () => {
    if (!state.selectedCatalogGuid) return showToast(t('请先选择物品', 'Select an item'), false);
    const meta = api.itemsByGuid.get(state.selectedCatalogGuid);
    api.giveItem({ itemGuid: state.selectedCatalogGuid, category: meta ? Number(meta.cat) : 15, count: clamp($('inputSpawnQty').value, 1, 9999), overrideLevel: $('chkSpawnLvl').checked, level: clamp($('inputSpawnLvl').value, 1, 40), overrideRarity: $('chkSpawnRarity').checked, rarity: clamp($('selectSpawnRarity').value, 0, 3) }).catch(() => {});
  });
  $('btnTransformItem').addEventListener('click', () => {
    const bi = getSelectedBagItem();
    if (!bi || !state.selectedCatalogGuid) {
      showToast(t('请同时选择背包物品和目标物品', 'Select both a bag item and target item'), false);
      return;
    }
    const curMeta = api.itemsByGuid.get(String(bi.itemGuid));
    if (bi.equipped && Number(curMeta?.cat ?? 15) <= 1) {
      showToast(t('不可替换当前已装备武器，请先卸下至背包 (#23)', 'Unequip weapon before replacing template (#23)'), false);
      return;
    }
    const tgtMeta = api.itemsByGuid.get(state.selectedCatalogGuid);
    api.transformItem({
      ...itemTarget(bi),
      ...(state.freeMode ? { freeMode: true } : {}),
      ...($('chkTransformClearRunes') && !$('chkTransformClearRunes').checked ? { clearIncompatibleRunes: false } : {}),
      targetGuid: state.selectedCatalogGuid,
      currentCategory: curMeta ? Number(curMeta.cat) : 15,
      targetCategory: tgtMeta ? Number(tgtMeta.cat) : 15,
      level: $('chkSpawnLvl').checked ? clamp($('inputSpawnLvl').value, 1, 40) : 0,
      rarity: $('chkSpawnRarity').checked ? clamp($('selectSpawnRarity').value, 0, 3) : 255,
      count: clamp($('inputSpawnQty').value, 0, 9999),
      resetAffixes: $('chkTransformReset').checked,
    }).catch(() => {});
  });

  // Gems Editor (PC Parity — persist-safe Clear T10 + 3★ maximize)
  $('inputPcGemSearch')?.addEventListener('input', (e) => { state.pcGemSearch = e.target.value; renderPcGems(); });
  $('btnPcGemsMaxAll')?.addEventListener('click', () => {
    const bi = getSelectedBagItem();
    const itemMeta = bi ? api.itemsByGuid.get(String(bi.itemGuid)) : null;
    for (const g of state.draftGems) {
      const cur = state.forgeRules?.gems?.[g.gemGuid];
      if (cur?.clearGuid && state.forgeRules?.gems?.[cur.clearGuid]) {
        const oldDef = pcResolveGemEnchGuid(cur, itemMeta);
        const isCustom = g.enchGuid && g.enchGuid !== '0' && oldDef !== '0' && g.enchGuid !== oldDef;
        const clr = state.forgeRules.gems[cur.clearGuid];
        g.gemGuid = String(clr.guid);
        g.level = pcGemNativeLevel(clr);
        if (!isCustom) g.enchGuid = pcResolveGemEnchGuid(clr, itemMeta);
      }
      g.exaltStacks = 3;
    }
    renderPcGems();
  });
  $('btnPcGemsClearAll')?.addEventListener('click', () => { state.draftGems = []; renderPcGems(); });
  $('btnPcGemsApply')?.addEventListener('click', () => {
    const bi = getSelectedBagItem();
    if (!bi) return showToast(t('请先从左侧选择装备', 'Select an item from the bag first'), false);
    api.editItemGems({ ...itemTarget(bi), freeMode: Boolean(state.freeMode), gems: state.draftGems })
      .then(() => showToast(t('已提交宝石镶嵌改动', 'Gem socketing submitted'), true))
      .catch(() => {});
  });

  // Runes Editor (PC Parity)
  $('inputPcRuneSearch')?.addEventListener('input', (e) => { state.pcRuneSearch = e.target.value; renderPcRunes(); });
  $('btnPcRunesUnlockAll')?.addEventListener('click', () => { for (const r of state.draftRunes) r.unlocked = true; renderPcRunes(); });
  $('btnPcRunesClearAll')?.addEventListener('click', () => { for (const r of state.draftRunes) r.runeGuid = '0'; renderPcRunes(); });
  $('btnPcRunesApply')?.addEventListener('click', () => {
    const bi = getSelectedBagItem();
    if (!bi) return showToast(t('请先从左侧选择装备', 'Select an item from the bag first'), false);
    api.editItemRunes({ ...itemTarget(bi), freeMode: Boolean(state.freeMode), runes: state.draftRunes })
      .then(() => showToast(t('已提交符文改动', 'Rune edit submitted'), true))
      .catch(() => {});
  });

  // Affix Editor
  $('inputAffixSearch').addEventListener('input', (e) => { state.affixSearch = e.target.value; state.affixLimit = 120; renderAffixCatalog(); });
  $('selectAffixType').addEventListener('change', (e) => { state.affixType = Number(e.target.value); state.affixLimit = 120; renderAffixCatalog(); });
  $('btnAffixMore').addEventListener('click', () => { state.affixLimit += 180; renderAffixCatalog(); });
  $('btnAffixAdd').addEventListener('click', () => {
    if (!state.selectedCatalogAffixGuid) return;
    if (state.draftAffixes.length >= 6) return showToast(t('最多 6 条词条', 'Max 6 affixes'), false);
    state.draftAffixes.push({ guid: state.selectedCatalogAffixGuid, level: 10, exaltStacks: 0 });
    state.selectedDraftAffixIdx = state.draftAffixes.length - 1;
    renderActiveAffixes();
  });
  $('btnAffixReplace').addEventListener('click', () => {
    const idx = state.selectedDraftAffixIdx;
    if (!state.selectedCatalogAffixGuid || idx < 0 || idx >= state.draftAffixes.length) return;
    state.draftAffixes[idx].guid = state.selectedCatalogAffixGuid;
    renderActiveAffixes();
  });
  $('btnAffixSetFacet').addEventListener('click', () => { if (state.selectedCatalogAffixGuid) { state.draftFacet = { guid: state.selectedCatalogAffixGuid, level: 10, exaltStacks: 0 }; renderActiveAffixes(); } });
  $('btnFacetClear').addEventListener('click', () => { state.draftFacet = null; renderActiveAffixes(); });
  $('btnAffixMaxAll').addEventListener('click', () => { for (const af of state.draftAffixes) { af.level = 10; af.exaltStacks = 3; } renderActiveAffixes(); });
  $('btnAffixClearAll').addEventListener('click', () => { state.draftAffixes = []; state.selectedDraftAffixIdx = -1; renderActiveAffixes(); });
  $('btnAffixApply').addEventListener('click', () => {
    const bi = getSelectedBagItem();
    if (!bi) {
      showToast(t('请先从左侧选择装备', 'Select an item from the bag first'), false);
      return;
    }
    const cap = itemCapabilities(api.itemsByGuid.get(String(bi.itemGuid)), bi);
    if (cap.tool && !cap.enchantable) return;
    api.editItemAffixes({
      ...itemTarget(bi),
      ...(state.freeMode ? { freeMode: true } : {}),
      autoUpgradeRarity: $('chkAutoUpgradeRarity').checked,
      ...(!cap.tool && { setFacet: true, facet: state.draftFacet || { guid: '0', exaltStacks: 0, level: 1 } }),
      affixes: state.draftAffixes,
    }).catch(() => {});
  });

  // God-Roll Forge & Presets
  $('btnForgeGodRoll').addEventListener('click', async () => {
    const bi = getSelectedBagItem();
    if (!bi) return showToast(t('请先从左侧选择一件装备', 'Select a bag item first'), false);
    const meta = api.itemsByGuid.get(String(bi.itemGuid));
    const cap = itemCapabilities(meta, bi);
    if (cap.tool && !cap.enchantable) return;
    try {
      await api.forgeItem({
        ...itemTarget(bi),
        level: clamp($('inputForgeLvl').value, 1, state.freeMode ? 40 : (Number(state.forgeRules?.meta?.normalMaxItemLevel) || 40)),
        rarity: meta?.isUnique ? bi.rarity : clamp($('selectForgeRar').value, 0, cap.tool ? cap.maxRarity : 3),
        potentialGemSlots: cap.tool || meta?.isUnique ? 0 : clamp($('selectForgeSlots').value, 0, 4),
        fusionLinks: cap.tool || meta?.isUnique ? 0 : clamp($('selectForgeLinks').value, 0, 2),
        affixes: state.draftAffixes.map((af) => ({ guid: af.guid, level: 10, exaltStacks: 3 })),
      });
      $('inspectorCard')?.classList.remove('shimmer');
      void $('inspectorCard')?.offsetWidth;
      $('inspectorCard')?.classList.add('shimmer');
      showToast(t('已提交锻造请求，请核对物品', 'Forge requested. Check the item.'), true);
    } catch { /* api toast */ }
  });
  $('btnPresetSaveCurrent').addEventListener('click', async () => {
    const bi = getSelectedBagItem();
    if (!bi) return showToast(t('请先选择一件物品作为模板', 'Select an item to save'), false);
    const meta = api.itemsByGuid.get(String(bi.itemGuid));
    const defaultName = meta ? itemDisplayName(meta) : `Preset ${bi.itemGuid}`;
    const name = window.prompt(t('输入预设名称：', 'Enter preset name:'), defaultName);
    if (!name || !name.trim()) return;
    try {
      await api.savePreset({
        nameZh: name.trim(),
        nameEn: name.trim(),
        descZh: `${rarityName(bi.rarity)} · L${bi.level} · ${state.draftAffixes.length} 词条`,
        descEn: `${rarityName(bi.rarity)} · L${bi.level} · ${state.draftAffixes.length} affixes`,
        itemGuid: String(bi.itemGuid),
        itemLevel: clamp(bi.level || 34, 1, 40),
        rarity: clamp(bi.rarity ?? 2, 0, 3),
        potentialGemSlots: clamp(bi.potentialGemSlots ?? 2, 0, 4),
        fusionLinks: clamp(bi.fusionLinks || 0, 0, 2),
        affixes: state.draftAffixes,
      });
      await refreshPresets();
      showToast(t('已保存配装预设', 'Preset saved'), true);
    } catch { /* api toast */ }
  });
  $('btnPresetExport').addEventListener('click', () => {
    const blob = new Blob([JSON.stringify({ presets: api.presets || [] }, null, 2)], { type: 'application/json' });
    const a = document.createElement('a');
    a.href = URL.createObjectURL(blob);
    a.download = 'nrfw_build_presets.json';
    a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 1000);
  });
  $('btnPresetImport').addEventListener('click', () => $('inputPresetFile').click());
  $('inputPresetFile').addEventListener('change', async (e) => {
    const file = e.target.files?.[0];
    if (!file) return;
    try {
      const parsed = JSON.parse(await file.text());
      const arr = Array.isArray(parsed) ? parsed : (Array.isArray(parsed?.presets) ? parsed.presets : [parsed]);
      let saved = 0, failed = 0;
      let invalidReason = '';
      for (const p of arr) {
        if (p && (p.nameZh || p.nameEn) && !p.isBuiltin) {
          try {
            await api.savePreset(p);
            saved++;
          } catch (err) {
            if (err.authRequired) return;
            if (err.invalidPreset && !invalidReason) invalidReason = ' · ' + err.message;
            failed++;
          }
        } else if (!p?.isBuiltin) {
          failed++;
        }
      }
      await refreshPresets();
      if (failed) showToast(t(`已导入 ${saved} 个预设，${failed} 个失败`, `Imported ${saved} presets, ${failed} failed`) + invalidReason, false);
      else showToast(t(`已导入 ${saved} 个预设`, `Imported ${saved} presets`), true);
    } catch {
      showToast(t('JSON 格式无效', 'Invalid JSON file'), false);
    } finally {
      e.target.value = '';
    }
  });

  // Shortcuts & Radar Compass interactions
  $('btnScCoreOnly').addEventListener('click', (e) => { state.scCoreOnly = !state.scCoreOnly; e.currentTarget.setAttribute('aria-pressed', String(state.scCoreOnly)); renderShortcuts(); });
  $('btnScClosedOnly').addEventListener('click', (e) => { state.scClosedOnly = !state.scClosedOnly; e.currentTarget.setAttribute('aria-pressed', String(state.scClosedOnly)); renderShortcuts(); });
  $('selectScType').addEventListener('change', (e) => { state.scType = Number(e.target.value); renderShortcuts(); });
  $('selectScRadius').addEventListener('change', (e) => { state.scRadius = Number(e.target.value); renderShortcuts(); });
  $('inputScSearch').addEventListener('input', (e) => { state.scSearch = e.target.value; renderShortcuts(); });
  $('btnScRefresh').addEventListener('click', () => api.refreshShortcuts().catch(() => {}));
  $('btnScTriggerSel').addEventListener('click', () => triggerShortcutItem(selectedShortcut(getFilteredShortcuts()), 'open'));
  $('btnScCloseSel').addEventListener('click', () => triggerShortcutItem(selectedShortcut(getFilteredShortcuts()), 'close'));
  $('btnScTriggerNearest').addEventListener('click', () => {
    const closed = getFilteredShortcuts().filter((sc) => !sc.isOpen && canUseShortcut(state.snapshot, sc, 'open')).sort((a, b) => Number(a.distance || 0) - Number(b.distance || 0));
    if (!closed.length) return showToast(t('附近没有未开启的捷径', 'No closed shortcuts nearby'), false);
    triggerShortcutItem(closed[0]);
  });

  const radarCanvas = $('radarCanvas');
  const radarPop = $('radarHoverPopover');
  if (radarCanvas) {
    radarCanvas.addEventListener('pointermove', (e) => {
      const r = radarCanvas.getBoundingClientRect();
      const mx = e.clientX - r.left, my = e.clientY - r.top;
      let hit = null, best = 999;
      for (const b of state.radarBlips) {
        const d = Math.hypot(mx - b.sx, my - b.sy);
        if (d <= b.r && d < best) { hit = b; best = d; }
      }
      if (hit) {
        state.radarHoveredKey = hit.key;
        $('radarHoverLabel').textContent = `${(getLang() === 'en' ? hit.sc.descEn : hit.sc.descZh) || shortcutKindShort(hit.sc.kind)} · ${Number(hit.sc.distance || 0).toFixed(1)}m`;
        showRadarHoverPopover(hit, false);
      } else if (state.radarHoveredKey) {
        scheduleHideRadarPopover(200);
      }
    });
    radarCanvas.addEventListener('pointerleave', () => scheduleHideRadarPopover(200));
    radarCanvas.addEventListener('click', (e) => {
      const r = radarCanvas.getBoundingClientRect();
      const mx = e.clientX - r.left, my = e.clientY - r.top;
      let hit = null, best = 999;
      for (const b of state.radarBlips) {
        const d = Math.hypot(mx - b.sx, my - b.sy);
        if (d <= b.r && d < best) { hit = b; best = d; }
      }
      if (hit) {
        state.selectedShortcutKey = hit.key;
        state.radarHoveredKey = hit.key;
        state.radarPinnedKey = hit.key;
        playSfx('tap');
        renderShortcuts();
        showRadarHoverPopover(hit, true);
      } else if (radarPop) {
        state.radarPinnedKey = null;
        radarPop.dataset.pinned = '0';
        radarPop.hidden = true;
      }
    });
  }
  if (radarPop) {
    radarPop.addEventListener('pointerenter', () => clearTimeout(radarPopoverHideTimer));
    radarPop.addEventListener('pointerleave', () => {
      if (radarPop.dataset.pinned === '1') return;
      scheduleHideRadarPopover(160);
    });
  }

  // Updates & LAN (Scheme B)
  for (const id of ['btnUpdSrcAuto', 'btnUpdSrcGithub', 'btnUpdSrcQuark']) {
    $(id)?.addEventListener('click', async (ev) => {
      const src = ev.currentTarget.dataset.updSource || 'auto';
      try {
        const res = await api.setUpdateSource(src);
        if (res) { state.updaterStatus = res; renderUpdatesAndLan(); }
        showToast(t('已记住更新渠道偏好', 'Update source preference saved'), true);
      } catch { /* api */ }
    });
  }
  $('btnCheckUpdates')?.addEventListener('click', async () => {
    try { await api.checkUpdates('all'); showToast(t('已开始检测更新', 'Update check started'), true); ensureUpdaterPolling(true); setTimeout(refreshUpdaterInfo, 600); } catch { /* api */ }
  });
  $('btnApplyTrainer')?.addEventListener('click', async () => {
    try { await api.applyTrainerUpdate(); ensureUpdaterPolling(true); setTimeout(refreshUpdaterInfo, 350); } catch { /* api */ }
  });
  $('btnApplyZh')?.addEventListener('click', async () => {
    const upd = state.updaterStatus || {};
    const zh = upd.zhPatch || {};
    const dlg = $('dllUpdateDialog');
    if (zh.zhUpdateKind !== 1 && upd.gameRunning && dlg) {
      dlg.showModal();
      renderUpdatesAndLan();
      ensureUpdaterPolling(true);
      return;
    }
    try { await api.applyZhUpdate(true); ensureUpdaterPolling(true); setTimeout(refreshUpdaterInfo, 350); } catch { /* api */ }
  });
  $('btnDllDlgCancel')?.addEventListener('click', () => {
    api.cancelZhUpdate().catch(() => {});
    $('dllUpdateDialog')?.close('cancel');
  });
  $('btnDllDlgContinue')?.addEventListener('click', async () => {
    const upd = state.updaterStatus || {};
    const zh = upd.zhPatch || {};
    if (zh.phase === 2 && !zh.updateAvailable) {
      $('dllUpdateDialog')?.close('done');
      return;
    }
    if (!upd.gameRunning) {
      try { await api.applyZhUpdate(false); ensureUpdaterPolling(true); setTimeout(refreshUpdaterInfo, 300); } catch { /* api */ }
    }
  });
  $('dllUpdateDialog')?.addEventListener('close', () => { const d = $('dllUpdateDialog'); if (d) d.returnValue = ''; });
  if (!('closedBy' in HTMLDialogElement.prototype)) {
    const dlg = $('dllUpdateDialog');
    if (dlg) {
      const outside = (e) => {
        const r = dlg.getBoundingClientRect();
        return e.clientX < r.left || e.clientX > r.right || e.clientY < r.top || e.clientY > r.bottom;
      };
      let downOut = false;
      dlg.addEventListener('pointerdown', (e) => { downOut = outside(e); });
      dlg.addEventListener('pointerup', (e) => {
        if (downOut && outside(e) && dlg.getAttribute('closedby') === 'any') dlg.close('backdrop');
      });
    }
  }
  $('btnSaveGameDir')?.addEventListener('click', async () => {
    try { const res = await api.setGameDir($('inputGameDir')?.value || ''); if (res) { state.updaterStatus = res; renderUpdatesAndLan(); } showToast(t('已保存游戏目录', 'Game folder saved'), true); } catch { /* api */ }
  });
  $('btnAutoGameDir')?.addEventListener('click', async () => {
    try { const res = await api.setGameDir(''); if (res) { state.updaterStatus = res; renderUpdatesAndLan(); } showToast(t('已恢复自动检测', 'Auto-detect restored'), true); } catch { /* api */ }
  });
  $('btnHotReload')?.addEventListener('click', async () => { try { const res = await api.hotReloadZhPatch(); showToast(res?.message || t('已发送 F9 热重载信号', 'F9 hot-reload sent'), res?.ok !== false); } catch { /* api */ } });
  $('btnReconnect')?.addEventListener('click', () => bootstrapConnection());
  $('btnExportDiagLog')?.addEventListener('click', async () => {
    const btn = $('btnExportDiagLog');
    if (btn) btn.disabled = true;
    playSfx('primary');
    try {
      const { text, filename } = await api.fetchDiagnosticsLog();
      const blob = new Blob(['\uFEFF', text], { type: 'text/plain;charset=utf-8' });
      const url = URL.createObjectURL(blob);
      try {
        const a = document.createElement('a');
        a.href = url;
        a.download = filename;
        a.style.display = 'none';
        document.body.appendChild(a);
        a.click();
        a.remove();
      } finally {
        setTimeout(() => URL.revokeObjectURL(url), 1000);
      }
      showToast(t(...exportLogOk), true);
    } catch (err) {
      if (!err?.authRequired) {
        showToast(err?.message ? `${t(...exportLogFail)}: ${err.message}` : t(...exportLogFail), false);
      }
    } finally {
      if (btn) btn.disabled = false;
    }
  });

  window.addEventListener('pagehide', () => { api.setShortcutsViewActive(false); api.disconnect(); });
}

// ---- API Events & Bootstrap ----
function recordHeroTrail(snap) {
  if (!snap?.heroPosValid) return;
  const x = Number(snap.heroPos?.x), z = Number(snap.heroPos?.z);
  if (!Number.isFinite(x) || !Number.isFinite(z)) return;
  const last = state.heroTrail[state.heroTrail.length - 1];
  if (!last || Math.hypot(x - last.x, z - last.z) >= 3.5) {
    state.heroTrail.push({ x, z });
    if (state.heroTrail.length > 48) state.heroTrail.shift();
  }
}

function wireApiEvents() {
  api.on('status', () => {
    if (!api.lastSnapshot && state.snapshot) {
      state.snapshot = null;
      state.selectedShortcutKey = '';
      updatePcPoseTarget(null);
      renderShortcuts();
    }
    renderConnectionPill();
    renderUpgradeControl();
  });
  api.on('pose', (pose) => {
    updatePcPoseTarget(pose);
    if (state.activeTab === 'finley' && !animRafId) {
      if (state.poseTarget.valid) {
        state.poseSmooth.valid = true;
        state.poseSmooth.x = state.poseTarget.x;
        state.poseSmooth.y = state.poseTarget.y;
        state.poseSmooth.z = state.poseTarget.z;
        if (state.poseTarget.hasYaw) {
          state.poseSmooth.yaw = state.poseTarget.yaw;
          state.poseSmooth.hasYaw = true;
        }
      }
      stepPcMapFollow(1);
      drawIsolaMap(performance.now());
    }
  });
  api.on('auth-required', () => {
    renderConnectionPill();
    openPinDialog(t('需要输入正确的访问 PIN', 'Valid access PIN required'));
  });
  api.on('toast', ({ ok, message }) => { if (message) showToast(message, ok !== false); });

  api.on('snapshot', (snap) => {
    if (!state.snapshot || snap.worldRevision !== state.snapshot.worldRevision) {
      closeQtyPopover();
      if ($('cmdPalette')?.open) $('cmdPalette').close();
      state.cmdItems = [];
      state.heroTrail = [];
      state.mapViewOverride = null;
      state.mapSelectedPin = state.mapHoveredPin = null;
      if ($('mapDetailCard')) $('mapDetailCard').hidden = true;
      if ($('mapDetailActions')) clearEl($('mapDetailActions'));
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
        '#btnLevelApply', '#btnLevelMax', '[data-level-delta]', '#btnCerimApply', '[data-cerim-delta]', '#btnCerimUnlockAll',
        '#btnActiveSet', '#btnActiveMax', '[data-active-delta]', '#btnClassSet', '#btnClassMax',
        '[data-class-delta]', '#btnAllAdd10k', '#btnUnlockAllClasses', '#btnGoldSet', '[data-gold-delta]',
        '#btnCrucibleSet', '#btnGiveItem', '#btnTransformItem', '#btnAffixApply', '#btnForgeGodRoll',
      ].join(','))) control.disabled = !snap.writeAllowed;
      $('btnScCloseSel').disabled = $('btnScTriggerSel').disabled = $('btnScTriggerNearest').disabled = true;
    }
    state.snapshot = snap;
    updatePcPoseTarget(snap);
    if (Number.isFinite(snap.finley?.dailyResetSecondsRemaining) && snap.finley.dailyResetSecondsRemaining > 0) {
      state.finleyCountdownBaseSec = snap.finley.dailyResetSecondsRemaining;
      state.finleyCountdownCapturedAt = Date.now();
    }
    recordHeroTrail(snap);
    renderConnectionPill();
    if (state.activeTab === 'updates') renderUpdatesAndLan();
    renderVitalsAndToggles();
    renderClasses();
    renderCurrencyAndRecipes();
    if (snap.bagRevision !== state.lastBagRev || (state.bagFilterId === 0 && handKey(snap) !== state.lastHands)) {
      state.lastHands = handKey(snap);
      state.lastBagRev = snap.bagRevision;
      renderBagGrid();
      syncDraftFromSelectedBagItem(!snap.writeAllowed);
      renderInspector();
      renderActiveAffixes();
      renderPcGems();
      renderPcRunes();
    }
    if (!snap.inWorld) state.selectedShortcutKey = '';
    if (state.activeTab === 'finley') {
      renderFinleyAndWorld();
      if (state.worldMode === 'shortcuts' && shortcutViewKey(snap) !== state.lastShortcutView) {
        renderShortcuts();
      }
    }
  });

  api.on('vitals', (snap) => {
    state.snapshot = snap;
    updatePcPoseTarget(snap);
    recordHeroTrail(snap);
    renderVitalsAndToggles();
    if (!snap.inWorld) state.selectedShortcutKey = '';
    if (state.activeTab === 'finley') {
      if (state.worldMode === 'shortcuts') {
        if (shortcutViewKey(snap) !== state.lastShortcutView) {
          renderShortcuts();
        } else if (snap.heroPosValid) {
          $('heroZoneText').textContent = (getLang() === 'en' ? snap.heroZoneEn : snap.heroZoneZh) || t('未知区域', 'Unknown Zone');
          $('heroCoordsText').textContent = `(${Number(snap.heroPos.x).toFixed(1)}, ${Number(snap.heroPos.y).toFixed(1)}, ${Number(snap.heroPos.z).toFixed(1)})`;
        }
      } else {
        renderFinleyAndWorld();
      }
    }
  });
}

async function bootstrapConnection() {
  try {
    const info = await api.getInfo();
    state.info = info;
    if (!localStorage.getItem('nrfw_lang') && info?.defaultLang) setLang(info.defaultLang);
    applyStaticI18n();
    if (info?.pinRequired && !info?.pinValid) { openPinDialog(); return; }
  } catch { /* proceed */ }

  try {
    await api.loadCatalogs();
    hydrateSprites();
    renderClasses();
    renderSpawnClassFilters();
    renderSpawnCatalog();
    renderAffixCatalog();
  } catch (err) {
    if (err.authRequired) return;
  }

  // Non-blocking catalog & preset warmup
  Promise.all([
    api.getFinleyCatalog().catch(() => null),
    api.getWhisperCatalog().catch(() => null),
    api.getPresets().catch(() => null),
    api.getForgePresets().catch(() => null),
    api.getLoadouts().catch(() => null),
    ensurePcForgeRules().catch(() => null),
  ]).then(() => {
    renderFinleySpotOptions();
    renderPresetsList();
    renderLoadouts();
    if (state.activeTab === 'finley') renderFinleyAndWorld();
  });

  api.connectSSE();
  if (state.activeTab === 'finley' && state.worldMode === 'shortcuts') api.setShortcutsViewActive(true);
}

// Smooth 1s countdown ticker for Finley ring
setInterval(() => {
  if (state.activeTab === 'finley') updateFinleyCountdownVisual();
}, 1000);

// ---- Entrypoint ----
window.NrfwSfx?.bindAutoDelegation?.();
hydrateSprites();
setupDialogFallbacks();
bindEvents();
wireApiEvents();
applyStaticI18n();
bootstrapConnection();
