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

const LANG_STORAGE_KEY = 'nrfw_lang';

function detectInitialLang() {
  try {
    const saved = localStorage.getItem(LANG_STORAGE_KEY);
    if (saved === 'zh' || saved === 'en') return saved;
  } catch {
    // ignore storage errors
  }
  if (typeof navigator !== 'undefined') {
    const navLang = (navigator.language || (navigator.languages && navigator.languages[0]) || '').toLowerCase();
    if (navLang.startsWith('zh')) return 'zh';
  }
  return 'zh';
}

let _lang = detectInitialLang();

export function getLang() {
  return _lang;
}

export function setLang(lang) {
  const next = lang === 'en' ? 'en' : 'zh';
  if (_lang === next) return _lang;
  _lang = next;
  try {
    localStorage.setItem(LANG_STORAGE_KEY, _lang);
  } catch {
    // ignore storage errors
  }
  if (typeof document !== 'undefined' && document.documentElement) {
    document.documentElement.lang = _lang === 'en' ? 'en' : 'zh-CN';
  }
  if (typeof window !== 'undefined' && typeof CustomEvent === 'function') {
    window.dispatchEvent(new CustomEvent('nrfw-lang-change', { detail: { lang: _lang } }));
  }
  return _lang;
}

export function t(zh, en) {
  return _lang === 'en' ? en : zh;
}

const RARITY_ZH = ['普通(白)', '魔法(蓝)', '瘟疫(紫)', '独特(金)'];
const RARITY_EN = ['Common', 'Magic', 'Plagued', 'Unique'];

export function rarityName(r) {
  const idx = Number(r);
  const safe = idx >= 0 && idx < 4 ? idx : 0;
  return _lang === 'en' ? RARITY_EN[safe] : RARITY_ZH[safe];
}

const ITEM_CAT_ZH = [
  '武器', '盾牌', '头盔', '护甲', '手套', '护腿', '戒指', '符文',
  '宝石', '食物', '消耗品', '材料', '工具', '配方', '家具', '其他',
];
const ITEM_CAT_EN = [
  'Weapon', 'Shield', 'Helm', 'Body', 'Gloves', 'Pants', 'Ring', 'Rune',
  'Gem', 'Food', 'Consumable', 'Material', 'Tool', 'Recipe', 'Housing', 'Other',
];

export function itemCatName(cat) {
  const idx = Number(cat);
  const safe = idx >= 0 && idx < 15 ? idx : 15;
  return _lang === 'en' ? ITEM_CAT_EN[safe] : ITEM_CAT_ZH[safe];
}

const AFFIX_TYPE_ZH = ['常规', '增益', '负面', '刻面', '独特', '宝石', '特质'];
const AFFIX_TYPE_EN = ['Standard', 'Buff', 'Curse', 'Facet', 'Unique', 'Gem', 'Trait'];

export function affixTypeName(type) {
  const idx = Number(type);
  if (idx >= 0 && idx < AFFIX_TYPE_ZH.length) {
    return _lang === 'en' ? AFFIX_TYPE_EN[idx] : AFFIX_TYPE_ZH[idx];
  }
  return _lang === 'en' ? 'Other' : '其他';
}

const SHORTCUT_SHORT_ZH = {
  1: '梯子',
  2: '绳索',
  3: '吊桥',
  4: '单向门',
  5: '闸门杆',
  6: '桥梁杆',
  7: '活板门',
  8: '升降杆',
  9: '钥匙门',
  10: '舵轮',
  11: '机关杆',
  12: '特殊门',
};

const SHORTCUT_SHORT_EN = {
  1: 'Ladder',
  2: 'Rope',
  3: 'Bridge',
  4: 'One-Way',
  5: 'Gate Lvr',
  6: 'Brg Lvr',
  7: 'Trapdoor',
  8: 'Lift Lvr',
  9: 'Key Door',
  10: 'Crank',
  11: 'Mech Lvr',
  12: 'Gate',
};

export function shortcutKindShort(k) {
  const key = Number(k);
  if (_lang === 'en') return SHORTCUT_SHORT_EN[key] || 'Other';
  return SHORTCUT_SHORT_ZH[key] || '捷径';
}

const SHORTCUT_LONG_ZH = {
  1: '踢落梯子',
  2: '踢落绳索',
  3: '吊桥',
  4: '单向捷径门',
  5: '闸门拉杆',
  6: '桥梁拉杆',
  7: '活板门',
  8: '升降梯/缆车拉杆',
  9: '钥匙门',
  10: '转动舵轮',
  11: '机关/水位拉杆',
  12: '特殊门',
};

const SHORTCUT_LONG_EN = {
  1: 'Kick-down Ladder',
  2: 'Kick-down Rope',
  3: 'Drawbridge',
  4: 'One-Way Shortcut Door',
  5: 'Gate Lever',
  6: 'Bridge Lever',
  7: 'Trapdoor',
  8: 'Elevator / Gondola Lever',
  9: 'Key-Locked Door',
  10: 'Turnable Crank (Cog)',
  11: 'Mechanism / Water Lever',
  12: 'Special Door / Gate',
};

export function shortcutKindLong(k) {
  const key = Number(k);
  if (_lang === 'en') return SHORTCUT_LONG_EN[key] || 'Shortcut';
  return SHORTCUT_LONG_ZH[key] || '未知捷径';
}

const COMPASS_ZH = ['北 ↑', '东北 ↗', '东 →', '东南 ↘', '南 ↓', '西南 ↙', '西 ←', '西北 ↖'];
const COMPASS_EN = ['N ↑', 'NE ↗', 'E →', 'SE ↘', 'S ↓', 'SW ↙', 'W ←', 'NW ↖'];

export function compassDirection(dx, dz) {
  const fx = Number(dx) || 0;
  const fz = Number(dz) || 0;
  if (fx * fx + fz * fz < 0.25) {
    return _lang === 'en' ? 'Here' : '脚下';
  }
  let deg = Math.atan2(fx, fz) * (180 / Math.PI);
  if (deg < 0) deg += 360;
  const sector = Math.floor((deg + 22.5) / 45) & 7;
  return _lang === 'en' ? COMPASS_EN[sector] : COMPASS_ZH[sector];
}

export function formatHeightDelta(dy) {
  const val = Number(dy) || 0;
  if (Math.abs(val) < 1.2) {
    return _lang === 'en' ? 'Level' : '平层';
  }
  return val > 0 ? `↑+${val.toFixed(1)}m` : `↓${val.toFixed(1)}m`;
}

// Mirror BagFilterTab in src/ui_main.cpp (All=0, Gear=1, Food=2, Consumables=3, Crafting=4, Misc=5)
export const BAG_FILTER_TABS = Object.freeze([
  Object.freeze({
    id: 0,
    key: 'all',
    labelZh: '全部',
    labelEn: 'All',
    sprite: 'CatAll',
    spriteSelected: 'CatAll',
  }),
  Object.freeze({
    id: 1,
    key: 'gear',
    labelZh: '装备',
    labelEn: 'Gear',
    sprite: 'CatGear',
    spriteSelected: 'CatGearSelected',
  }),
  Object.freeze({
    id: 2,
    key: 'food',
    labelZh: '食物',
    labelEn: 'Food',
    sprite: 'CatFood',
    spriteSelected: 'CatFoodSelected',
  }),
  Object.freeze({
    id: 3,
    key: 'consumables',
    labelZh: '消耗/符文',
    labelEn: 'Consumables',
    sprite: 'CatConsumables',
    spriteSelected: 'CatConsumablesSelected',
  }),
  Object.freeze({
    id: 4,
    key: 'crafting',
    labelZh: '材料/配方',
    labelEn: 'Crafting',
    sprite: 'CatCrafting',
    spriteSelected: 'CatCraftingSelected',
  }),
  Object.freeze({
    id: 5,
    key: 'misc',
    labelZh: '杂物',
    labelEn: 'Misc',
    sprite: 'CatMisc',
    spriteSelected: 'CatMiscSelected',
  }),
]);

// Mirror ItemCat enum in src/trainer_api.hpp:
// Weapon=0, Shield=1, Helm=2, Body=3, Gloves=4, Pants=5, Ring=6,
// Rune=7, Gem=8, Food=9, Consumable=10, Material=11, Tool=12, Recipe=13, Housing=14, Other=15
export function matchesBagFilter(cat, filterId, equipped = false) {
  const f = Number(filterId);
  if (f === 0) return true;
  const c = Number(cat);
  switch (f) {
    case 1: // Gear: Weapon, Shield, Armor, Ring, Tool
      return !equipped && ((c >= 0 && c <= 6) || c === 12);
    case 2: // Food
      return c === 9;
    case 3: // Consumables: Rune, Gem, Consumable
      return c === 7 || c === 8 || c === 10;
    case 4: // Crafting: Material, Recipe
      return c === 11 || c === 13;
    case 5: // Misc: Housing, Other
      return c === 14 || c === 15 || !Number.isFinite(c);
    default:
      return true;
  }
}

export function soundToggleLabel(enabled) {
  return enabled
    ? t('音效开 (点击静音)', 'UI Sound On (click to mute)')
    : t('音效关 (点击开启)', 'UI Sound Off (click to unmute)');
}

export function soundToggleShort(enabled) {
  return enabled
    ? t('音效开', 'Sound On')
    : t('音效关', 'Sound Off');
}

export function soundToggleToast(enabled) {
  return enabled
    ? t('已开启界面音效', 'UI sound effects enabled')
    : t('已关闭界面音效', 'UI sound effects muted');
}

export const exportLog = Object.freeze(['导出诊断日志', 'Export Log']);
export const exportLogOk = Object.freeze(['诊断日志已导出', 'Diagnostic log exported']);
export const exportLogCopied = Object.freeze(['诊断日志已复制到剪贴板', 'Diagnostic log copied to clipboard']);
export const exportLogFail = Object.freeze(['导出诊断日志失败', 'Failed to export diagnostic log']);

// ============================================================================
// v0.4.0 Shared Constants & Helpers (Finley / Isola Sacra / QoL / World / Time)
// ============================================================================

export { ISOLA_MAP_PROJECTION, worldToMapUV, mapUVToWorld } from './isola.js';

export function isOnSurfaceMap(u, v) {
  return Number.isFinite(u) && Number.isFinite(v) && u >= -0.02 && u <= 1.02 && v >= -0.02 && v <= 1.02;
}

export function formatCountdown(totalSeconds) {
  const sec = Math.max(0, Math.floor(Number(totalSeconds) || 0));
  const h = Math.floor(sec / 3600);
  const m = Math.floor((sec % 3600) / 60);
  const s = sec % 60;
  const pad = (n) => String(n).padStart(2, '0');
  return h > 0 ? `${pad(h)}:${pad(m)}:${pad(s)}` : `${pad(m)}:${pad(s)}`;
}

export function compassBearing(dx, dz) {
  const fx = Number(dx) || 0;
  const fz = Number(dz) || 0;
  if (fx * fx + fz * fz < 0.25) {
    return { arrow: '●', deg: 0, label: _lang === 'en' ? 'Here' : '脚下' };
  }
  let deg = Math.atan2(fx, fz) * (180 / Math.PI);
  if (deg < 0) deg += 360;
  const sector = Math.floor((deg + 22.5) / 45) & 7;
  const arrows = ['↑', '↗', '→', '↘', '↓', '↙', '←', '↖'];
  const zh = ['北', '东北', '东', '东南', '南', '西南', '西', '西北'];
  const en = ['N', 'NE', 'E', 'SE', 'S', 'SW', 'W', 'NW'];
  return {
    arrow: arrows[sector],
    deg: Math.round(deg),
    label: _lang === 'en' ? en[sector] : zh[sector],
  };
}

export function formatHourHHMM(hourFloat) {
  const hWrapped = (((Number(hourFloat) || 0) % 24) + 24) % 24;
  const hh = Math.floor(hWrapped);
  const mm = Math.floor((hWrapped - hh) * 60);
  return `${String(hh).padStart(2, '0')}:${String(mm).padStart(2, '0')}`;
}

export function weightClassInfo(wc) {
  const idx = Number(wc);
  switch (idx) {
    case 0: return { labelZh: '轻盈', labelEn: 'Light', cls: 'badge-green' };
    case 1: return { labelZh: '常规', labelEn: 'Normal', cls: 'badge-gold' };
    case 2: return { labelZh: '沉重', labelEn: 'Heavy', cls: 'badge-amber' };
    case 3: return { labelZh: '超重', labelEn: 'Encumbered', cls: 'badge-red' };
    default: return { labelZh: '—', labelEn: '—', cls: 'badge-muted' };
  }
}

export const TIME_PRESETS = Object.freeze([
  Object.freeze({ id: 'dawn', hour: 6, norm: 0.25, labelZh: '黎明', labelEn: 'Dawn', sprite: 'TimeDawn' }),
  Object.freeze({ id: 'noon', hour: 12, norm: 0.5, labelZh: '正午', labelEn: 'Noon', sprite: 'TimeDay' }),
  Object.freeze({ id: 'dusk', hour: 18, norm: 0.75, labelZh: '黄昏', labelEn: 'Dusk', sprite: 'TimeDusk' }),
  Object.freeze({ id: 'night', hour: 0, norm: 0.0, labelZh: '深夜', labelEn: 'Night', sprite: 'TimeNight' }),
]);

export const WEATHER_PRESETS = Object.freeze([
  Object.freeze({ id: 0, key: 'auto', labelZh: '自动', labelEn: 'Auto', tint: 'rgba(207, 166, 91, 0.08)' }),
  Object.freeze({ id: 1, key: 'clear', labelZh: '晴朗', labelEn: 'Clear', tint: 'rgba(232, 198, 120, 0.14)' }),
  Object.freeze({ id: 2, key: 'rain', labelZh: '小雨', labelEn: 'Rain', tint: 'rgba(116, 164, 214, 0.16)' }),
  Object.freeze({ id: 3, key: 'storm', labelZh: '雷暴', labelEn: 'Storm', tint: 'rgba(92, 114, 168, 0.22)' }),
  Object.freeze({ id: 4, key: 'fog', labelZh: '浓雾', labelEn: 'Fog', tint: 'rgba(168, 164, 152, 0.16)' }),
  Object.freeze({ id: 5, key: 'plague', labelZh: '瘟疫天幕', labelEn: 'Plague Sky', tint: 'rgba(155, 89, 182, 0.22)' }),
  Object.freeze({ id: 6, key: 'snow', labelZh: '雪天', labelEn: 'Snow', tint: 'rgba(187, 219, 244, 0.18)' }),
  Object.freeze({ id: 7, key: 'heavy_rain', labelZh: '暴雨', labelEn: 'Heavy Rain', tint: 'rgba(57, 133, 184, 0.26)' }),
]);

// Older hosts have names only. Match whole names so Heavy Rain cannot also light up Rain.
const legacyWeatherNames = new Map([
  ...WEATHER_PRESETS.flatMap(p => [[p.labelEn, p.id], [p.labelZh, p.id]]),
  ['Light Rain', 2], ['细雨', 2], ['Heavy Storm', 3], ['暴雨雷暴', 3],
  ['Dense Fog', 4], ['大雨', 7],
]);

export function weatherReadout(w) {
  if (!w || w.available === false) return { selectedId: -1, label: '—' };
  const id = w.presetId ?? legacyWeatherNames.get(w.presetNameEn) ?? legacyWeatherNames.get(w.presetNameZh);
  // An unknown weather type (id 0) is distinct from automatic mode.
  const current = Number.isInteger(id) && id > 0 ? WEATHER_PRESETS[id] : null;
  const selectedId = w.dynamicEnabled ? 0 : (current?.id ?? -1);
  const label = t(w.presetNameZh, w.presetNameEn) ||
    (current ? t(current.labelZh, current.labelEn) : w.dynamicEnabled ? t('自动', 'Auto') : '—');
  return { selectedId, label };
}

export const QOL_TOGGLE_DEFS = Object.freeze([
  Object.freeze({
    key: 'infinitePoise',
    availKey: 'infinitePoiseAvailable',
    labelZh: '霸体防打断',
    labelEn: 'Infinite Poise',
    hintZh: '保持韧性满值，不被轻易击退',
    hintEn: 'Keep poise topped off to resist stagger',
  }),
  Object.freeze({
    key: 'ignoreItemReqs',
    availKey: 'ignoreItemReqsAvailable',
    labelZh: '无视装备要求',
    labelEn: 'Ignore Item Reqs',
    hintZh: '忽略等级与属性穿戴限制',
    hintEn: 'Bypass level & attribute equip checks',
  }),
  Object.freeze({
    key: 'forceTornDrops',
    availKey: 'forceTornDropsAvailable',
    labelZh: '必掉撕裂材料',
    labelEn: 'Force Torn Drops',
    hintZh: '提高/强制敌方掉落撕裂素材',
    hintEn: 'Force Torn material drops from enemies',
  }),
  Object.freeze({
    key: 'losslessFishing',
    availKey: 'losslessFishingAvailable',
    labelZh: '无损钓鱼',
    labelEn: 'Lossless Fishing',
    hintZh: '垂钓永不断线、不消耗耐久',
    hintEn: 'No line snaps or rod loss while fishing',
  }),
  Object.freeze({
    key: 'rareOnlyFishing',
    availKey: 'rareOnlyFishingAvailable',
    labelZh: '只钓稀有鱼',
    labelEn: 'Rare-Only Fishing',
    hintZh: '垂钓池偏向高稀有度渔获',
    hintEn: 'Filter catches toward rare drops',
  }),
  Object.freeze({
    key: 'weightless',
    availKey: 'weightlessAvailable',
    labelZh: '轻盈无负重',
    labelEn: 'Weightless Load',
    hintZh: '装备负重归零，始终轻盈翻滚',
    hintEn: 'Zero equip load for light rolling',
  }),
  Object.freeze({
    key: 'noFallDamage',
    availKey: 'noFallDamageAvailable',
    labelZh: '免疫坠落伤害',
    labelEn: 'No Fall Damage',
    hintZh: '高处跃下不受跌落伤害',
    hintEn: 'Negate lethal & minor fall damage',
  }),
  Object.freeze({
    key: 'instagib',
    availKey: 'instagibAvailable',
    labelZh: '一击必杀 (Instagib)',
    labelEn: 'Instagib (One-Hit Kill)',
    hintZh: '仅限离线单人王国 · 慎用避免剧情卡点',
    hintEn: 'Solo offline realm only · Use cautiously near bosses',
    soloOnly: true,
    danger: true,
  }),
]);

export function finleyStateLabel(state) {
  const s = Number(state);
  switch (s) {
    case 1: return { zh: '未解救（牢笼）', en: 'Trapped in Cell', cls: 'badge-amber' };
    case 2: return { zh: '轮换休眠中', en: 'Dormant / Rotating', cls: 'badge-muted' };
    case 3: return { zh: '在场 · 可交互', en: 'Active · Present', cls: 'badge-green' };
    default: return { zh: '状态未知', en: 'Unknown', cls: 'badge-muted' };
  }
}

// ============================================================================
// Loadouts (Build Presets & One-Click Swap) Helpers
// ============================================================================

export function countNonZeroGuids(list) {
  if (!Array.isArray(list)) return 0;
  let count = 0;
  for (const raw of list) {
    if (raw === undefined || raw === null) continue;
    const s = String(raw).trim();
    if (s !== '' && s !== '0') count++;
  }
  return count;
}

export function loadoutHandLabel(index) {
  const idx = Number(index);
  if (!Number.isInteger(idx) || idx < 0 || idx > 2) return t('主手 —', 'Hand —');
  return t(`主手 #${idx + 1}`, `Hand #${idx + 1}`);
}

export function loadoutCountsLabel(lo) {
  const eq = Number(lo?.equipmentCount) || 0;
  const core = Number(lo?.coreCount) || 0;
  const rune = Number(lo?.runeCount) || 0;
  const trait = Number(lo?.traitCount) || 0;
  return t(
    `装备 ${eq} · 核心 ${core} · 符文 ${rune} · 特质 ${trait}`,
    `Gear ${eq} · Cores ${core} · Runes ${rune} · Traits ${trait}`
  );
}

export function loadoutSwapState(snap, isSolo) {
  if (!snap?.inWorld) {
    return {
      canSwap: false,
      badgeCls: 'badge-muted',
      badgeText: t('未入世界', 'Not In World'),
      reason: t('进入游戏世界后可使用配装切换', 'Enter the game world to swap loadouts'),
    };
  }
  if (!isSolo) {
    return {
      canSwap: false,
      badgeCls: 'badge-amber',
      badgeText: t('仅限单人王国', 'Solo Realm Only'),
      reason: t('配装一键切换仅限单人本地王国（仍可查看与保存）', 'One-click swap requires a solo local realm (viewing & saving still available)'),
    };
  }
  if (!snap.loadoutsAvailable) {
    return {
      canSwap: false,
      badgeCls: 'badge-muted',
      badgeText: t('未就绪', 'Unavailable'),
      reason: t('配装切换未就绪（等待 SimBridge 或新版修改器）', 'Loadout swap not ready (waiting for SimBridge or updated trainer)'),
    };
  }
  if (snap.inCombat) {
    return {
      canSwap: false,
      badgeCls: 'badge-red',
      badgeText: t('战斗中', 'In Combat'),
      reason: t('战斗中不可切换配装，请脱战后再试（仍可保存当前配装）', 'Cannot swap loadouts in combat — leave combat first (saving still works)'),
    };
  }
  return {
    canSwap: true,
    badgeCls: 'badge-green',
    badgeText: t('可一键切换', 'Ready'),
    reason: '',
  };
}

export function formatLoadoutUpdatedAt(raw) {
  if (!raw) return '';
  const d = typeof raw === 'number'
    ? new Date(raw > 1e12 ? raw : raw * 1000)
    : new Date(String(raw));
  if (Number.isNaN(d.getTime())) return '';
  const mm = String(d.getMonth() + 1).padStart(2, '0');
  const dd = String(d.getDate()).padStart(2, '0');
  const hh = String(d.getHours()).padStart(2, '0');
  const mi = String(d.getMinutes()).padStart(2, '0');
  return `${mm}-${dd} ${hh}:${mi}`;
}

// ============================================================================
// Gear Forge Studio Helpers
// ============================================================================

export const ENCH_GROUP_SPRITES = Object.freeze({
  1: 'EnchantGroupA',
  2: 'EnchantGroupB',
  3: 'EnchantGroupC',
  5: 'EnchantGroupE',
  8: 'EnchantGroupH',
  10: 'EnchantGroupJ',
  11: 'EnchantGroupK',
  12: 'EnchantGroupL',
});

export const ENCH_GROUP_LABELS = Object.freeze({
  0: ['无互斥', 'No Group'],
  1: ['A · 增伤', 'A · Offense'],
  2: ['B · 专注', 'B · Focus'],
  3: ['C · 耐力', 'C · Stamina'],
  5: ['E · 元素', 'E · Elemental'],
  8: ['H · 回复', 'H · Healing'],
  9: ['I · 转化', 'I · Override'],
  10: ['J · 移速', 'J · Speed'],
  11: ['K · 暴击', 'K · Crit'],
  12: ['L · 防御', 'L · Defense'],
  20: ['T · 增益态', 'T · Boon'],
  24: ['X · 专注上限', 'X · Max Focus'],
  25: ['Y · 生命上限', 'Y · Max Health'],
  26: ['Z · 耐力上限', 'Z · Max Stamina'],
});

export function enchantGroupLabel(groupId) {
  const g = Number(groupId) || 0;
  const pair = ENCH_GROUP_LABELS[g];
  if (!pair) return _lang === 'en' ? `Group ${g}` : `组 ${g}`;
  return _lang === 'en' ? pair[1] : pair[0];
}

export function enchantGroupSprite(groupId) {
  return ENCH_GROUP_SPRITES[Number(groupId)] || 'EnchantGroupNone';
}

export const ARMOR_MATERIAL_LABELS = Object.freeze({
  1: ['布甲', 'Cloth'],
  2: ['皮甲', 'Leather'],
  3: ['锁甲', 'Mesh'],
  4: ['板甲', 'Plate'],
});

export function armorMaterialName(matType) {
  const pair = ARMOR_MATERIAL_LABELS[Number(matType)];
  if (!pair) return '';
  return _lang === 'en' ? pair[1] : pair[0];
}

export const DAMAGE_SCHOOL_INFO = Object.freeze({
  0: { zh: '物理', en: 'Physical', elemSprite: 'ElemPhysical', dmgSprite: 'DmgTypeSlash', color: '#CBC3B6' },
  1: { zh: '流血', en: 'Bleed', elemSprite: 'ElemPhysical', dmgSprite: 'DmgTypeSlash', color: '#C95A5A' },
  4: { zh: '火焰', en: 'Fire', elemSprite: 'ElemFire', dmgSprite: 'DmgTypeFire', color: '#E8834A' },
  5: { zh: '冰霜', en: 'Cold', elemSprite: 'ElemCold', dmgSprite: 'DmgTypeCold', color: '#6FB4E6' },
  6: { zh: '雷电', en: 'Lightning', elemSprite: 'ElemLightning', dmgSprite: 'DmgTypeLightning', color: '#D9C25B' },
  7: { zh: '瘟疫', en: 'Plague', elemSprite: 'ElemPlague', dmgSprite: 'DmgTypePlague', color: '#B87FD6' },
  9: { zh: '物理', en: 'Physical', elemSprite: 'ElemPhysical', dmgSprite: 'DmgTypeSlash', color: '#CBC3B6' },
});

export function damageSchoolInfo(school) {
  return DAMAGE_SCHOOL_INFO[Number(school)] || DAMAGE_SCHOOL_INFO[9];
}

export function forgeRarityLabel(rarity) {
  const r = Number(rarity);
  if (r === 1) return _lang === 'en' ? 'Magical' : '魔法';
  if (r === 2) return _lang === 'en' ? 'Plagued' : '瘟疫';
  if (r === 3) return _lang === 'en' ? 'Unique' : '独特';
  return _lang === 'en' ? 'Common' : '普通';
}

export const GEM_FAMILY_LABELS = Object.freeze({
  Amethyst: ['紫水晶', 'Amethyst'],
  BlackPearl: ['黑珍珠', 'Black Pearl'],
  BloodStone: ['血石', 'Bloodstone'],
  Diamond: ['钻石', 'Diamond'],
  Dianite: ['蓝玉', 'Dianite'],
  Emerald: ['翡翠', 'Emerald'],
  Fang: ['兽牙', 'Fang'],
  Feather: ['羽毛', 'Feather'],
  Granite: ['花岗石', 'Granite'],
  Jade: ['玉石', 'Jade'],
  Jewel: ['宝石', 'Jewel'],
  Marble: ['大理石', 'Marble'],
  Meteorite: ['陨石', 'Meteorite'],
  MoonStone: ['月光石', 'Moonstone'],
  Quartz: ['石英', 'Quartz'],
  Ruby: ['红宝石', 'Ruby'],
  Sapphire: ['蓝宝石', 'Sapphire'],
  ShieldEmblem: ['盾徽', 'Shield Emblem'],
  Skull: ['头骨', 'Skull'],
  Spike: ['金属钉', 'Spike'],
  Topaz: ['黄玉', 'Topaz'],
});

export function gemFamilyName(familyKey, memberNamesZh = []) {
  const key = String(familyKey || '').trim();
  const pair = GEM_FAMILY_LABELS[key];
  if (pair) return _lang === 'en' ? pair[1] : pair[0];
  if (_lang === 'en') return key || 'Gem';
  if (Array.isArray(memberNamesZh)) {
    for (const raw of memberNamesZh) {
      const s = String(raw || '').trim();
      if (!s) continue;
      const cleaned = s
        .replace(/^(纯净|澄净|无瑕|完美|纯洁|精致|杂色|碎裂|小颗|小片)\s*/u, '')
        .replace(/(碎片|[（(][小中大][）)])\s*$/u, '')
        .trim();
      if (cleaned) return cleaned;
    }
  }
  return key || '宝石';
}
