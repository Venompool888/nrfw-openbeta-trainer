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
export function matchesBagFilter(cat, filterId) {
  const f = Number(filterId);
  if (f === 0) return true;
  const c = Number(cat);
  switch (f) {
    case 1: // Gear: Weapon, Shield, Armor, Ring, Tool
      return (c >= 0 && c <= 6) || c === 12;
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
