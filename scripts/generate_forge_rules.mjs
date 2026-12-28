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
// Generates compact web/forge/forge_rules.json from Open Beta Quantum data
// using the same snapshot as the desktop item and recipe catalogs.

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { gatheringTools, loadSnapshot, steamBuild, gameBuild } from './quantum_snapshot.mjs';
import { resolveOpenBetaRoot } from './resolve_paths.mjs';
import {
  resolveNrfwZhDir,
  loadNrfwZhMaps,
  indexQdbMessages,
  lookupId,
  resolveMsgByPid,
  resolveFacetFromDescMsg,
  resolveClassLabel,
  isPlaceholderZh,
} from './nrfw_zh_loader.mjs';

const MOONKNIGHT_VENOMPOOL_AUTHOR = 'MoonKnight (Venompool888)';
void MOONKNIGHT_VENOMPOOL_AUTHOR;

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const trainerRoot = path.resolve(__dirname, '..');

function resolveDataRoot() {
  const cliIdx = process.argv.indexOf('--open-beta-dir');
  if (cliIdx >= 0 && process.argv[cliIdx + 1]) {
    return path.resolve(process.argv[cliIdx + 1]);
  }
  if (process.env.NRFW_OPEN_BETA_DIR) {
    return path.resolve(process.env.NRFW_OPEN_BETA_DIR);
  }
  return resolveOpenBetaRoot(trainerRoot, path.join('diff', 'items.tsv'));
}

function firstExisting(...candidates) {
  for (const p of candidates) {
    if (p && fs.existsSync(p)) return p;
  }
  throw new Error(`None of the required paths exist:\n  ${candidates.join('\n  ')}`);
}

const openBetaRoot = resolveDataRoot();
const qdir = firstExisting(
  path.join(openBetaRoot, 'quantum'),
  path.join(openBetaRoot, 'experimental', 'quantum')
);
const itemsTsvPath = path.join(openBetaRoot, 'diff', 'items.tsv');
const keysTsvPath = path.join(openBetaRoot, 'localization', 'keys.tsv');
const betaCatalogPath = path.join(qdir, 'beta-catalog.tsv');
const enchTsvPath = path.join(qdir, 'enchantments.tsv');
const itemSetsTsvPath = path.join(qdir, 'item-sets.tsv');
const snapshot = await loadSnapshot(openBetaRoot);
const { read: readRec, qdbPath: patchQdbPath } = snapshot;
const outPath = path.join(trainerRoot, 'web', 'forge', 'forge_rules.json');

// Load latest nrfw_zh pack (v0.3.4 / BuildID 36880) and qdb.jsonl reference index
const nrfwZhDir = resolveNrfwZhDir(trainerRoot);
const extraDeltaPath = process.env.NRFW_PATCH_DELTA || (process.env.NRFW_GAME_DIR ? path.join(process.env.NRFW_GAME_DIR, 'runtime_patch_delta.json') : null);
const zhMaps = loadNrfwZhMaps(nrfwZhDir, extraDeltaPath);
if (nrfwZhDir) {
  console.log(`[generate_forge_rules] Loaded nrfw_zh (${zhMaps.patchVersion || 'local'}) from ${nrfwZhDir}: raw=${zhMaps.stats.rawCount}, patch=${zhMaps.stats.patchCount}, delta=${zhMaps.stats.deltaCount}, totalIds=${zhMaps.stats.totalIds}`);
} else {
  console.warn('[generate_forge_rules] WARN: nrfw_zh directory not found; falling back to keys.tsv.');
}
const qdbIndex = await indexQdbMessages(patchQdbPath);
console.log(`[generate_forge_rules] Indexed qdb.jsonl: msgs=${qdbIndex.msgByPid.size}, mods=${qdbIndex.modByGuid.size}, items=${qdbIndex.itemByGuid.size}`);

// ---- Parsing helpers ----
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

function hasCjk(s) {
  return typeof s === 'string' && /[\u4e00-\u9fff]/.test(s);
}

function stripRichText(str, keepPlaceholders = false) {
  if (!str) return '';
  let out = String(str)
    .replace(/<[^>]+>/g, '')
    .replace(/\[[^\]]+\]/g, '')
    .replace(/\\n/g, ' ');
  if (!keepPlaceholders) {
    out = out.replace(/\{[^}]+\}/g, 'X');
  }
  return out.replace(/\s+/g, ' ').trim();
}

function humanizeCamel(name) {
  if (!name) return '';
  return String(name)
    .replace(/[_.]+/g, ' ')
    .replace(/([a-z])([A-Z])/g, '$1 $2')
    .replace(/([A-Z]+)([A-Z][a-z])/g, '$1 $2')
    .replace(/\s+/g, ' ')
    .trim()
    .replace(/^./, (c) => c.toUpperCase());
}

function round(n, digits = 2) {
  if (!Number.isFinite(n)) return 0;
  const f = 10 ** digits;
  return Math.round(n * f) / f;
}

function fpVal(obj, fallback = 0) {
  if (obj == null) return fallback;
  if (typeof obj === 'number') return Number.isFinite(obj) ? obj : fallback;
  if (typeof obj === 'object' && typeof obj.RawValue === 'number') {
    return obj.RawValue / 65536;
  }
  if (typeof obj === 'object' && typeof obj.RawValue === 'string') {
    const n = Number(obj.RawValue);
    return Number.isFinite(n) ? n / 65536 : fallback;
  }
  return fallback;
}

function decodeExt42Curve(obj) {
  if (!obj) return null;
  if (Array.isArray(obj)) {
    const pts = obj
      .filter((p) => Array.isArray(p) && p.length >= 2 && Number.isFinite(p[0]) && Number.isFinite(p[1]))
      .map((p) => [round(p[0], 3), round(p[1], 6)]);
    return pts.length > 0 ? pts : null;
  }
  if (obj.ext === 42 && typeof obj.data === 'string' && obj.data.length >= 4) {
    const buf = Buffer.from(obj.data, 'hex');
    if (buf.length < 18) return null;
    const pts = [];
    for (let p = 2; p + 16 <= buf.length; p += 16) {
      const t = Number(buf.readBigInt64LE(p)) / 65536;
      const v = Number(buf.readBigInt64LE(p + 8)) / 65536;
      if (Number.isFinite(t) && Number.isFinite(v)) {
        pts.push([round(t, 3), round(v, 6)]);
      }
    }
    return pts.length > 0 ? pts : null;
  }
  return null;
}

function evalCurve(keys, x) {
  if (!keys || keys.length === 0) return 0;
  if (x <= keys[0][0]) return keys[0][1];
  const last = keys[keys.length - 1];
  if (x >= last[0]) return last[1];
  for (let i = 0; i < keys.length - 1; i++) {
    const [x0, y0] = keys[i];
    const [x1, y1] = keys[i + 1];
    if (x >= x0 && x <= x1) {
      if (x1 === x0) return y1;
      const t = (x - x0) / (x1 - x0);
      return y0 + (y1 - y0) * t;
    }
  }
  return last[1];
}

// ---- Spec Constants & Labels ----
const ENCHANTABLE_BITS = {
  Weapon: 0x00002,
  Bow: 0x00004,
  Body: 0x00008,
  Helm: 0x00010,
  Pants: 0x00020,
  Gloves: 0x00040,
  Ring: 0x00080,
  Shield: 0x00100,
  Quiver: 0x00200,
  Orb: 0x00400,
  Pipe: 0x00800,
  Tome: 0x01000,
  FishingRod: 0x02000,
  Hoe: 0x04000,
  Pickaxe: 0x08000,
  Shovel: 0x10000,
  WateringCan: 0x20000,
  WoodcuttingAxe: 0x40000,
  FarmScythe: 0x80000,
};

const GEM_ENCHANT_SLOTS = {
  0: 'Weapon',
  1: 'Shield',
  2: 'Offhand',
  3: 'BodyArmor',
  4: 'HeadGear',
  5: 'Pants',
  6: 'Gloves',
  7: 'Ring',
};

const GEM_FAMILY_NAMES = {
  1: 'Amethyst',
  2: 'Quartz',
  4: 'Ruby',
  8: 'Sapphire',
  16: 'Spike',
  32: 'BlackPearl',
  64: 'BloodStone',
  128: 'Diamond',
  256: 'Dianite',
  512: 'Emerald',
  1024: 'Fang',
  2048: 'Feather',
  4096: 'Granite',
  8192: 'Jade',
  16384: 'Jewel',
  32768: 'Marble',
  65536: 'Meteorite',
  131072: 'MoonStone',
  262144: 'ShieldEmblem',
  524288: 'Skull',
  1048576: 'Topaz',
};

const DAMAGE_SCHOOL_NAMES = {
  0: 'none',
  1: 'bleed',
  4: 'fire',
  5: 'cold',
  6: 'lightning',
  7: 'plague',
  9: 'physical',
};

const DAMAGE_SCHOOL_LABELS = {
  none: { zh: '无', en: 'None' },
  physical: { zh: '物理', en: 'Physical' },
  bleed: { zh: '流血', en: 'Bleed' },
  fire: { zh: '火焰', en: 'Fire' },
  cold: { zh: '冰霜', en: 'Cold' },
  lightning: { zh: '闪电', en: 'Lightning' },
  plague: { zh: '瘟疫', en: 'Plague' },
};

const GROUP_LABELS = {
  0: { code: 'None', zh: '无互斥组', en: 'No Group' },
  1: { code: 'A', zh: 'A组 · 伤害输出', en: 'Group A · Damage' },
  2: { code: 'B', zh: 'B组 · 专注效率', en: 'Group B · Focus' },
  3: { code: 'C', zh: 'C组 · 体力消耗', en: 'Group C · Stamina' },
  5: { code: 'E', zh: 'E组 · 元素增伤/注入', en: 'Group E · Elemental' },
  8: { code: 'H', zh: 'H组 · 生命恢复/吸血', en: 'Group H · Healing' },
  9: { code: 'I', zh: 'I组 · 属性转换/格挡伤', en: 'Group I · Override' },
  10: { code: 'J', zh: 'J组 · 移动速度', en: 'Group J · Speed' },
  11: { code: 'K', zh: 'K组 · 暴击增益', en: 'Group K · Critical' },
  12: { code: 'L', zh: 'L组 · 减伤/护盾', en: 'Group L · Defense' },
  20: { code: 'T', zh: 'T组 · 战斗增益状态', en: 'Group T · Combat Buff' },
  24: { code: 'X', zh: 'X组 · 最大专注', en: 'Group X · Max Focus' },
  25: { code: 'Y', zh: 'Y组 · 最大生命', en: 'Group Y · Max Health' },
  26: { code: 'Z', zh: 'Z组 · 最大体力', en: 'Group Z · Max Stamina' },
};

const WEAPON_CLASS_LABELS = {
  0: { zh: '无', en: 'None' },
  1: { zh: '单手剑', en: 'Straight Sword' },
  2: { zh: '曲剑', en: 'Curved Sword' },
  3: { zh: '胁差', en: 'Wakizashi' },
  4: { zh: '刺剑', en: 'Rapier' },
  5: { zh: '长矛', en: 'Spear' },
  6: { zh: '单手棍', en: 'Club' },
  7: { zh: '单手斧', en: 'Axe' },
  8: { zh: '单手锤', en: 'Hammer' },
  9: { zh: '镰刀', en: 'Scythe' },
  10: { zh: '戟', en: 'Halberd' },
  11: { zh: '长棍', en: 'Bo Staff' },
  12: { zh: '巨锤', en: 'Great Hammer' },
  13: { zh: '巨斧', en: 'Great Axe' },
  14: { zh: '大剑', en: 'Great Sword' },
  15: { zh: '大曲剑', en: 'Curved Greatsword' },
  16: { zh: '大棍', en: 'Great Club' },
  17: { zh: '双匕首', en: 'Double Dagger' },
  18: { zh: '拳套', en: 'Gauntlet' },
  19: { zh: '徒手', en: 'Unarmed' },
  20: { zh: '弓', en: 'Bow' },
  21: { zh: '巨弓', en: 'Greatbow' },
  22: { zh: '匕首', en: 'Dagger' },
  23: { zh: '钉锤', en: 'Mace' },
  24: { zh: '法杖', en: 'Staff' },
  25: { zh: '魔杖', en: 'Wand' },
  26: { zh: '火把', en: 'Torch' },
  27: { zh: '小刀', en: 'Knife' },
  29: { zh: '权杖', en: 'Scepter' },
  30: { zh: '十字弩', en: 'Crossbow' },
  31: { zh: '法球', en: 'Orb' },
  32: { zh: '双截棍', en: 'Nunchaku' },
  33: { zh: '鞭', en: 'Whip' },
  34: { zh: '太刀', en: 'Katana' },
  35: { zh: '典籍', en: 'Tome' },
  36: { zh: '烟斗', en: 'Pipe' },
  37: { zh: '弩机', en: 'Bowgun' },
  38: { zh: '轻盾', en: 'Light Shield' },
  39: { zh: '中盾', en: 'Medium Shield' },
  40: { zh: '大盾', en: 'Great Shield' },
};

const WEAPON_TYPE_LABELS = {
  0: { zh: '无', en: 'None' },
  5: { zh: '单手剑', en: 'Straight Sword' },
  6: { zh: '徒手', en: 'Unarmed' },
  7: { zh: '单手锤', en: 'Hammer' },
  8: { zh: '单手斧', en: 'Axe' },
  9: { zh: '匕首', en: 'Knife' },
  10: { zh: '弓', en: 'Bow' },
  11: { zh: '长矛', en: 'Spear' },
  12: { zh: '钉锤', en: 'Mace' },
  13: { zh: '魔杖', en: 'Wand' },
  14: { zh: '法杖', en: 'Staff' },
  15: { zh: '戟', en: 'Halberd' },
  16: { zh: '镰刀', en: 'Scythe' },
  17: { zh: '单手棍', en: 'Club' },
  18: { zh: '刺剑', en: 'Rapier' },
  19: { zh: '曲剑', en: 'Curved Sword' },
  20: { zh: '胁差', en: 'Wakizashi' },
  21: { zh: '权杖', en: 'Scepter' },
  22: { zh: '拳套', en: 'Gauntlet' },
  23: { zh: '十字弩', en: 'Crossbow' },
  24: { zh: '大曲剑', en: 'Curved Greatsword' },
  25: { zh: '巨斧', en: 'Great Axe' },
  26: { zh: '巨弓', en: 'Great Bow' },
  27: { zh: '大棍', en: 'Great Club' },
  28: { zh: '巨锤', en: 'Great Hammer' },
  29: { zh: '大剑', en: 'Great Sword' },
  30: { zh: '双匕首', en: 'Double Dagger' },
  32: { zh: '法球', en: 'Orb' },
  33: { zh: '照明物', en: 'Light' },
  34: { zh: '双截棍', en: 'Nunchaku' },
  35: { zh: '长棍', en: 'Bo Staff' },
  36: { zh: '鞭', en: 'Whip' },
  37: { zh: '太刀', en: 'Katana' },
  38: { zh: '典籍', en: 'Tome' },
  39: { zh: '烟斗', en: 'Pipe' },
  40: { zh: '弩机', en: 'Bowgun' },
  41: { zh: '副手饰品', en: 'Trinket' },
};

const ARMOR_CLASS_LABELS = {
  0: { zh: '无', en: 'None' },
  1: { zh: '布甲', en: 'Cloth' },
  2: { zh: '皮甲', en: 'Leather' },
  3: { zh: '锁甲', en: 'Mesh' },
  4: { zh: '板甲', en: 'Plate' },
};

const RARITY_LABELS = {
  0: { zh: '普通', en: 'Common' },
  1: { zh: '魔法', en: 'Magic' },
  2: { zh: '瘟疫', en: 'Plagued' },
  3: { zh: '独特', en: 'Unique' },
};

const ENCH_TYPE_LABELS = {
  0: { zh: '蓝词条', en: 'Magic' },
  1: { zh: '瘟疫增益', en: 'Plagued Buff' },
  2: { zh: '瘟疫诅咒', en: 'Plagued Curse' },
  3: { zh: '独特词条', en: 'Unique' },
  4: { zh: '切面特质', en: 'Facet' },
};

const ITEM_SET_LABELS = {
  meleeDamageSet: { zh: '近战伤害', en: 'Melee Damage' },
  skillDamageSet: { zh: '技能/符文伤害', en: 'Skill Damage' },
  physicalDamageSet: { zh: '物理伤害', en: 'Physical Damage' },
  fireDamageSet: { zh: '火焰伤害', en: 'Fire Damage' },
  spellDamageSet: { zh: '法术伤害', en: 'Spell Damage' },
  lightningDamageSet: { zh: '闪电伤害', en: 'Lightning Damage' },
  iceDamageSet: { zh: '冰霜伤害', en: 'Cold Damage' },
  plagueDamageSet: { zh: '瘟疫伤害', en: 'Plague Damage' },
  criticalChanceSet: { zh: '暴击率', en: 'Critical Chance' },
  rangedDamageSet: { zh: '远程伤害', en: 'Ranged Damage' },
  criticalDamage: { zh: '暴击伤害', en: 'Critical Damage' },
  movementSpeedSet: { zh: '移动速度', en: 'Movement Speed' },
  maxHealthSet: { zh: '最大生命', en: 'Max Health' },
  maxStaminaSet: { zh: '最大体力', en: 'Max Stamina' },
  staminaRegenSet: { zh: '体力回复', en: 'Stamina Regen' },
  healingSet: { zh: '治疗效果', en: 'Healing Effectiveness' },
  maxFocusSet: { zh: '最大专注', en: 'Max Focus' },
  retaliationSet: { zh: '反击伤害', en: 'Retaliation Damage' },
  lifesteal: { zh: '生命偷取', en: 'Lifesteal' },
  focusGainSet: { zh: '专注获取', en: 'Focus Gain' },
  attackStaminaCostIncreased: { zh: '攻击体力消耗提高（箭袋）', en: 'Attack Stamina Cost Increased' },
  focusGainReduced: { zh: '专注获取降低（箭袋）', en: 'Focus Gain Reduced' },
};

// Readable fallback translations for GemFusion modifiers
const FUSION_NAME_FALLBACK = {
  damageIncreasedModifierA: ['伤害提高 {0}', 'Damage increased by {0}'],
  damageIncreasedAtFullHealth: ['满血时伤害提高 {0}', 'Damage increased by {0} at Full Health'],
  damageIncreasedAtLowHealth: ['低血时伤害提高 {0}', 'Damage increased by {0} at Low Health'],
  damageIncreasedAtFullStamina: ['满体力时伤害提高 {0}', 'Damage increased by {0} at Full Stamina'],
  damageIncreasedAtLowStamina: ['低体力时伤害提高 {0}', 'Damage increased by {0} at Low Stamina'],
  damageIncreasedAtFullFocus: ['满专注时伤害提高 {0}', 'Damage increased by {0} at Full Focus'],
  damageIncreasedAtLowFocus: ['低专注时伤害提高 {0}', 'Damage increased by {0} at Low Focus'],
  damageIncreasedWithBarrier: ['拥有护盾时伤害提高 {0}', 'Damage increased by {0} with Barrier'],
  damageIncreasedIfHaveBarrierModifierA: ['拥有护盾时伤害提高 {0}', 'Damage increased by {0} with Barrier'],
  movementSpeedIncreasedModifierA: ['移动速度提高 {0}', 'Movement Speed increased by {0}'],
  attackSpeedIncreasedModifierA: ['攻击速度提高 {0}', 'Attack Speed increased by {0}'],
  lifestealIncreasedModifierA: ['生命偷取提高 {0}', 'Lifesteal increased by {0}'],
  maxFocusIncreasedModifierA: ['最大专注提高 {0}', 'Max Focus increased by {0}'],
  maxStaminaIncreasedModifierA: ['最大体力提高 {0}', 'Max Stamina increased by {0}'],
  maxHealthIncreasedModifierA: ['最大生命提高 {0}', 'Max Health increased by {0}'],
  maxHungerIncreasedModifierA: ['最大饱食度提高 {0}', 'Max Hunger increased by {0}'],
  dodgeWindowIncreased: ['闪避无敌帧延长', 'Dodge Window increased'],
  parryWindowIncreased: ['招架判定窗口延长', 'Parry Window increased'],
  physicalDamageTakenReduced: ['受到物理伤害降低 {0}', 'Physical Damage Taken reduced by {0}'],
  physicalDamageTakenReducedModifierA: ['受到物理伤害降低 {0}', 'Physical Damage Taken reduced by {0}'],
  elementalDamageTakenReducedModifierA: ['受到元素伤害降低 {0}', 'Elemental Damage Taken reduced by {0}'],
  fireDamageTakenReduced: ['受到火焰伤害降低 {0}', 'Fire Damage Taken reduced by {0}'],
  coldDamageTakenReduced: ['受到冰霜伤害降低 {0}', 'Cold Damage Taken reduced by {0}'],
  lightningDamageTakenReduced: ['受到闪电伤害降低 {0}', 'Lightning Damage Taken reduced by {0}'],
  plagueDamageTakenReduced: ['受到瘟疫伤害降低 {0}', 'Plague Damage Taken reduced by {0}'],
  plagueInfusion: ['获得瘟疫注入', 'Gain Plague Infusion'],
  plagueDamageInfusionModifierA: ['获得瘟疫伤害注入', 'Gain Plague Damage Infusion'],
  plagueRetaliationDamageInfusionModifierA: ['反击附带瘟疫伤害注入', 'Plague Retaliation Infusion'],
  fireInfusion: ['获得火焰注入', 'Gain Fire Infusion'],
  fireDamageInfusionModifierA: ['获得火焰伤害注入', 'Gain Fire Damage Infusion'],
  fireRetaliationDamageInfusionModifierA: ['反击附带火焰伤害注入', 'Fire Retaliation Infusion'],
  coldInfusion: ['获得冰霜注入', 'Gain Cold Infusion'],
  iceInfusion: ['获得冰霜注入', 'Gain Cold Infusion'],
  iceDamageInfusionModifierA: ['获得冰霜伤害注入', 'Gain Cold Damage Infusion'],
  iceRetaliationDamageInfusionModifierA: ['反击附带冰霜伤害注入', 'Cold Retaliation Infusion'],
  lightningInfusion: ['获得闪电注入', 'Gain Lightning Infusion'],
  lightningDamageInfusionModifierA: ['获得闪电伤害注入', 'Gain Lightning Damage Infusion'],
  lightningRetaliationDamageInfusionModifierA: ['反击附带闪电伤害注入', 'Lightning Retaliation Infusion'],
  bleedInfusion: ['获得流血注入', 'Gain Bleed Infusion'],
  bleedDamageInfusionModifierA: ['获得流血伤害注入', 'Gain Bleed Damage Infusion'],
  bleedRetaliationInfusionModifierA: ['反击附带流血伤害注入', 'Bleed Retaliation Infusion'],
  heatInfusion: ['获得火焰注入', 'Gain Heat Infusion'],
  attackStaminaCostReducedModifierA: ['攻击体力消耗降低 {0}', 'Attack Stamina Cost reduced by {0}'],
  staminaCostReducedModifierA: ['体力消耗降低 {0}', 'Stamina Cost reduced by {0}'],
  interruptDamageIncreasedModifierA: ['打断/削韧伤害提高 {0}', 'Interrupt Damage increased by {0}'],
  gainHealthOnDamageDodgedModifierA: ['成功闪避时回复生命 {0}', 'Gain Health on Dodge ({0})'],
  gainStaminaOnDamageDodgedModifierA: ['成功闪避时回复体力 {0}', 'Gain Stamina on Dodge ({0})'],
  gainFocusOnDamageDodgedModifierA: ['成功闪避时回复专注 {0}', 'Gain Focus on Dodge ({0})'],
  gainBarrierOnDamageDodgedModifierA: ['成功闪避时获得护盾 {0}', 'Gain Barrier on Dodge ({0})'],
};

const FACET_LABEL_FALLBACK = {
  regular: ['常规：无特殊词缀效果', 'Regular: No special facet modifier'],
  bleedDamageOverride: ['流血转化：攻击伤害转为流血伤害', 'Bleed Override: Converts damage to Bleed'],
  fireDamageOverride: ['火焰转化：攻击伤害转为火焰伤害', 'Fire Override: Converts damage to Fire'],
  iceDamageOverride: ['冰霜转化：攻击伤害转为冰霜伤害', 'Cold Override: Converts damage to Cold'],
  lightningDamageOverride: ['闪电转化：攻击伤害转为闪电伤害', 'Lightning Override: Converts damage to Lightning'],
  plagueDamageOverride: ['瘟疫转化：攻击伤害转为瘟疫伤害', 'Plague Override: Converts damage to Plague'],
  poiseDamageIncreased1: ['削韧增强：削韧伤害提高 {0}', 'Poise Damage increased by {0}'],
  focusGainOnHitIncreased1: ['专注汲取：命中专注获取提高 {0}', 'Focus Gain on Hit increased by {0}'],
  criticalDamageDisabled: ['稳重：无法造成暴击伤害', 'Disabled Critical Damage'],
};

const GEM_TIER3_ZH_FALLBACK = {
  clearAmethyst: '澄净紫水晶',
  clearQuartz: '澄净石英',
  clearRuby: '澄净红宝石',
  clearSapphire: '澄净蓝宝石',
  largeSpike: '大型尖刺',
  clearBlackPearl: '澄净黑珍珠',
  clearBloodStone: '澄净血石',
  clearDiamond: '澄净钻石',
  clearDianite: '澄净黛晶',
  clearEmerald: '澄净祖母绿',
  clearFang: '澄净兽牙',
  clearFeather: '澄净羽毛',
  clearGranite: '澄净花岗岩',
  clearJade: '澄净翡翠',
  clearJewel: '澄净宝珠',
  clearMarble: '澄净大理石',
  clearMeteorite: '澄净陨铁',
  clearMoonStone: '澄净月光石',
  clearShieldEmblem: '澄净盾徽',
  largeSkull: '大型颅骨',
  clearTopaz: '澄净黄玉',
};

function inferElement(str) {
  const s = String(str || '').toLowerCase();
  if (/plague|infect/.test(s)) return 'plague';
  if (/fire|heat|burn/.test(s)) return 'fire';
  if (/cold|frost|ice|freez|frozen/.test(s)) return 'cold';
  if (/lightning|shock|electric/.test(s)) return 'lightning';
  if (/bleed/.test(s)) return 'bleed';
  if (/phys|slash|crush|pierce/.test(s)) return 'physical';
  return 'none';
}

function classifyRuneHandedness(classes) {
  if (!classes || classes.length === 0) return 64; // Universal/Unbound
  let mask = 0;
  const oneH = new Set([1, 2, 3, 4, 5, 6, 7, 8, 19, 22, 23, 25, 27, 29, 33]);
  const twoH = new Set([9, 10, 11, 12, 13, 14, 15, 16, 24, 32, 34]);
  const dw = new Set([17, 18]);
  const ranged = new Set([20, 21, 30, 37]);
  const shield = new Set([38, 39, 40]);
  const offhand = new Set([26, 31, 35, 36]);
  for (const c of classes) {
    if (oneH.has(c)) mask |= 1;
    if (twoH.has(c)) mask |= 2;
    if (dw.has(c)) mask |= 4;
    if (ranged.has(c)) mask |= 8;
    if (shield.has(c)) mask |= 16;
    if (offhand.has(c)) mask |= 32;
  }
  return mask || 64;
}

function bigMaskHex(classes) {
  let m = 0n;
  for (const c of classes) {
    if (Number.isInteger(c) && c >= 0 && c < 64) {
      m |= 1n << BigInt(c);
    }
  }
  return '0x' + m.toString(16);
}

// ---- Load data indices ----
console.log('[generate_forge_rules] Open Beta root:', openBetaRoot);

// Decode the current balance configs, including fixed-point values and curves.
const { compact } = await import(pathToFileURL(path.join(openBetaRoot, 'quantum', 'export.mjs')).href);
const weaponCfg = compact(readRec('4250112476949628132').fields);
const armorCfg = compact(readRec('3713794383760990195').fields);
const rarityCfg = compact(readRec('1343165056715770811').fields);
const lootCfg = compact(readRec('4294259580463953390').fields);

// Legacy TSV files supply translation hints only.
const catByCls = {};
const catZhByGuid = new Map();
for (const r of parseTsv(betaCatalogPath)) {
  if (r.zh) catZhByGuid.set(r.guid, r.zh);
}
for (const r of snapshot.assets.values()) {
  (catByCls[r.cls] ||= []).push(r);
}

// diff/items.tsv index
const itemsTsvByGuid = new Map();
for (const r of parseTsv(itemsTsvPath)) {
  if (r.guid) itemsTsvByGuid.set(r.guid, r);
}

// quantum/enchantments.tsv index
const enchTsvByGuid = new Map();
for (const r of parseTsv(enchTsvPath)) {
  if (r.guid && r['状态'] !== '离库' && r['类型'] === 'Enchantment') {
    enchTsvByGuid.set(r.guid, r);
  }
}

// quantum/item-sets.tsv index
const itemSetsTsvByGuid = new Map();
for (const r of parseTsv(itemSetsTsvPath)) {
  if (r.guid) itemSetsTsvByGuid.set(r.guid, r);
}

// localization/keys.tsv maps (preserving placeholders for templates!)
const locByKey = new Map();
const locLower = new Map();
const locSegmentMap = new Map();
const enchDescTypoMap = new Map();
const traitNameBySeg = new Map();
const traitDescBySeg = new Map();
for (const r of parseTsv(keysTsvPath)) {
  const id = r.id;
  if (!id) continue;
  const zhTpl = stripRichText(r.zh_cn, true);
  const enTpl = stripRichText(r.en, true);
  const zhClean = stripRichText(r.zh_cn, false);
  const enClean = stripRichText(r.en, false);
  const entry = { zh: zhClean, en: enClean, zhTpl, enTpl, richZh: r.zh_cn, richEn: r.en };
  locByKey.set(id, entry);
  const kl = id.toLowerCase();
  if (!locLower.has(kl) || !hasCjk(locLower.get(kl).zh)) {
    locLower.set(kl, entry);
  }
  if (kl.startsWith('enchantments.')) {
    const parts = kl.split('.');
    if (parts.length === 3 && /^desc/.test(parts[2])) {
      if (hasCjk(zhClean) && !enchDescTypoMap.has(parts[1])) {
        enchDescTypoMap.set(parts[1], entry);
      }
      if (!locSegmentMap.has(parts[1]) || !hasCjk(locSegmentMap.get(parts[1]).zh)) {
        locSegmentMap.set(parts[1], entry);
      }
    }
  } else if (kl.startsWith('statuseffects.classes.')) {
    const parts = kl.split('.');
    if (parts.length >= 4) {
      const last = parts[parts.length - 1];
      const seg = parts[parts.length - 2];
      if (last === 'name' && hasCjk(zhClean) && !traitNameBySeg.has(seg)) {
        traitNameBySeg.set(seg, entry);
      } else if (last === 'description' && hasCjk(zhTpl) && !traitDescBySeg.has(seg)) {
        traitDescBySeg.set(seg, entry);
      }
    }
  }
}

// Overlay authoritative nrfw_zh entries onto locByKey/locLower (overrides keys.tsv)
if (zhMaps.byId.size > 0) {
  for (const [id, e] of zhMaps.byId.entries()) {
    if (!id || !e?.zh || !hasCjk(e.zh)) continue;
    const kl = id.toLowerCase();
    const prev = locByKey.get(id) || locLower.get(kl);
    const entry = {
      zh: e.zh,
      en: e.en || prev?.en || '',
      zhTpl: e.zhTpl || e.zh,
      enTpl: e.enTpl || prev?.enTpl || '',
      richZh: e.richZh || prev?.richZh,
      richEn: e.richEn || prev?.richEn,
    };
    locByKey.set(id, entry);
    locLower.set(kl, entry);
    if (kl.startsWith('enchantments.')) {
      const parts = kl.split('.');
      if (parts.length === 3 && /^desc/.test(parts[2])) {
        enchDescTypoMap.set(parts[1], entry);
        locSegmentMap.set(parts[1], entry);
      }
    } else if (kl.startsWith('statuseffects.classes.')) {
      const parts = kl.split('.');
      if (parts.length >= 4) {
        const last = parts[parts.length - 1];
        const seg = parts[parts.length - 2];
        if (last === 'name' && hasCjk(entry.zh)) traitNameBySeg.set(seg, entry);
        else if (last === 'description' && hasCjk(entry.zhTpl)) traitDescBySeg.set(seg, entry);
      }
    }
  }
}

function resolveItemNameLoc(guid, itv, fallbackInternalName) {
  const qit = qdbIndex.itemByGuid.get(guid);
  const qNameMsg = qit ? resolveMsgByPid(qit.namePid, qdbIndex.msgByPid, zhMaps) : null;
  const nrfwKeyHit = itv?.key ? lookupId(itv.key, zhMaps) : null;
  const nameEn = qNameMsg?.en || nrfwKeyHit?.en || itv?.en || humanizeCamel(fallbackInternalName);

  const zhCandidates = [
    qNameMsg?.fromPatch ? qNameMsg.zh : '',
    nrfwKeyHit?.fromPatch ? nrfwKeyHit.zh : '',
    qNameMsg?.zh || '',
    nrfwKeyHit?.zh || '',
    itv?.zh || '',
    catZhByGuid.get(guid) || '',
  ];
  let nameZh = '';
  for (const c of zhCandidates) {
    if (c && !isPlaceholderZh(c) && hasCjk(c)) {
      nameZh = c;
      break;
    }
  }
  if (!nameZh) nameZh = nameEn;
  return { nameZh, nameEn, qit };
}

function resolveItemDescLoc(qit, itv) {
  const qDescMsg = qit ? resolveMsgByPid(qit.descPid, qdbIndex.msgByPid, zhMaps) : null;
  const descZh = (qDescMsg && !isPlaceholderZh(qDescMsg.zh) && hasCjk(qDescMsg.zh))
    ? qDescMsg.zh
    : stripRichText(itv?.descZh || '', false);
  const descEn = qDescMsg?.en || stripRichText(itv?.descEn || '', false);
  return { descZh, descEn };
}

function lookupLoc(internalName, pathHint = '', traitName = '', traitDesc = '') {
  let zh = '';
  let en = '';
  let zhTpl = '';
  let enTpl = '';

  const apply = (e) => {
    if (!e) return false;
    if (!zh && e.zh) zh = e.zh;
    if (!en && e.en) en = e.en;
    if (!zhTpl && e.zhTpl) zhTpl = e.zhTpl;
    if (!enTpl && e.enTpl) enTpl = e.enTpl;
    return hasCjk(zh);
  };

  if (internalName) {
    const k1 = `enchantments.${internalName}.Description`;
    if (locByKey.has(k1)) apply(locByKey.get(k1));
    if (!hasCjk(zh) && locLower.has(k1.toLowerCase())) apply(locLower.get(k1.toLowerCase()));
    if (!hasCjk(zh) && enchDescTypoMap.has(internalName.toLowerCase())) apply(enchDescTypoMap.get(internalName.toLowerCase()));

    // Facet keys
    if (!hasCjk(zh) || String(pathHint).toLowerCase().includes('/facets/')) {
      const fn = locLower.get(`keywords.facets.${internalName}.name`);
      const fd = locLower.get(`keywords.facets.${internalName}.description`);
      if (fn || fd) {
        zh = [fn?.zh, fd?.zh].filter(Boolean).join('：');
        en = [fn?.en, fd?.en].filter(Boolean).join(': ');
        zhTpl = [fn?.zhTpl, fd?.zhTpl].filter(Boolean).join('：');
        enTpl = [fn?.enTpl, fd?.enTpl].filter(Boolean).join(': ');
      }
    }

    // Class trait columns
    if (!hasCjk(zh) && (traitName || traitDesc)) {
      const tn = stripRichText(traitName, false);
      const td = stripRichText(traitDesc, false);
      zh = [tn, td].filter(Boolean).join('：');
      zhTpl = [stripRichText(traitName, true), stripRichText(traitDesc, true)].filter(Boolean).join('：');
      if (!en) en = humanizeCamel(internalName);
    }

    // Class trait statusEffects.classes.*
    if (!hasCjk(zh)) {
      const il = internalName.toLowerCase();
      const tn = traitNameBySeg.get(il);
      const td = traitDescBySeg.get(il);
      if (tn || td) {
        if (tn?.zh && td?.zhTpl) {
          zhTpl = `${tn.zh}：${td.zhTpl}`;
          zh = /\{[0-9]+\}/.test(td.zhTpl) ? tn.zh : `${tn.zh}：${td.zh}`;
        } else if (tn) {
          zh = tn.zh;
          zhTpl = tn.zhTpl;
        } else if (td) {
          zh = td.zh;
          zhTpl = td.zhTpl;
        }
        if (!en) {
          en = tn?.en || humanizeCamel(internalName);
          enTpl = tn?.en && td?.enTpl ? `${tn.en}: ${td.enTpl}` : en;
        }
      }
    }

    // Stem / alias fallback
    if (!hasCjk(zh)) {
      const stem = internalName.replace(/\d+$/, '').toLowerCase();
      const cands = [
        `enchantments.${stem}.description`,
        `enchantments.${stem.replace(/modifier[a-z]?$/i, '')}.description`,
        `enchantments.${stem.replace(/^attack/, 'attackdamage')}.description`,
        `enchantments.${stem.replace(/^health/, 'maxhealth')}.description`,
        `enchantments.${stem.replace(/^stamina/, 'maxstamina')}.description`,
        `enchantments.${stem.replace(/^focus/, 'maxfocus')}.description`,
      ];
      for (const c of cands) {
        const hit = locLower.get(c);
        if (hit && hasCjk(hit.zh)) {
          apply(hit);
          break;
        }
      }
      if (!hasCjk(zh)) {
        const seg = locSegmentMap.get(internalName.toLowerCase()) || locSegmentMap.get(stem) || enchDescTypoMap.get(stem);
        if (seg && hasCjk(seg.zh)) apply(seg);
      }
    }
  }

  if (!en) en = humanizeCamel(internalName);
  if (!enTpl) enTpl = en;
  if (!zh) zh = en;
  if (!zhTpl) zhTpl = zh;
  return { zh, en, zhTpl, enTpl };
}

// Build 37081 ItemStatModifier (3c643c6d...) and Hero StatModifier (4edd3a7a...) use separate StatType enums.
// StatType 32 collides: ItemStatModifier 32 = fishingRareBiteChance (%), Hero StatModifier 32 = regenHealthInCombat (flat).
const ITEM_STAT_MODIFIER_TYPE = '3c643c6d2e274910947c06cd495e6f79';
const itemStatPercentIds = new Set([2, 6, 13, 22, 23, 27, 28, 29, 30, 31, 32, 33, 34]);
const heroFractionalStats = new Set([
  5, 8, 12, 14, 19, 21, 22, 23, 28, 39, 45, 52, 55,
  71, 72, 77, 81, 82, 85, 86, 87, 88, 89, 90, 91,
  101, 102, 109, 110, 117, 123, 124, 128, 134, 144, 145,
]);
function extractModifierCurve(modifierGuid) {
  const rec = readRec(modifierGuid);
  if (!rec || !rec.fields) return null;
  const mods = rec.fields.Modifiers;
  if (!Array.isArray(mods)) return null;
  for (const mod of mods) {
    const typeData = Array.isArray(mod) ? (mod[0]?.data || '') : '';
    const isItemStat = typeData === ITEM_STAT_MODIFIER_TYPE;
    const payload = Array.isArray(mod) ? mod[1] : mod;
    if (!payload || typeof payload !== 'object') continue;
    const keys = decodeExt42Curve(payload?.ScalingData?.Scaling?.Keys);
    if (keys && keys.length > 0) {
      const statType = Number.isInteger(payload.StatType) ? payload.StatType : -1;
      const modType = Number.isInteger(payload.ModificationType) ? payload.ModificationType : 0;
      const isConstant = keys.length === 1 || keys.every((p) => p[1] === keys[0][1]);
      // Event/trigger modifiers (statType == -1, modType == 0) with fractional keys in (0, 1.5] are percentages.
      const isFractionalEvent = statType === -1 && modType === 0 &&
        keys.some((p) => Math.abs(p[1]) > 0 && Math.abs(p[1]) <= 1.5 && Math.abs(p[1] - Math.round(p[1])) > 1e-6);
      const isPercent = modType === 1 || modType === 2 || payload.AmountType === 1 ||
        (isItemStat ? itemStatPercentIds.has(statType) : heroFractionalStats.has(statType)) ||
        isFractionalEvent;
      const unit = isPercent ? '%' : 'flat';
      return { s: statType, m: modType, k: keys, c: isConstant ? 1 : 0, u: unit };
    }
  }
  return null;
}

// Simple enchantments either change a resource directly on the event or
// apply a timed modifier. The duration does not scale with tier / exaltation.
function eventCurve(internalName, modGuid, loc) {
  if (!loc.zhTpl.includes('{0}')) return null;
  const event = readRec(modGuid)?.fields?.Modifiers?.[0]?.[1];
  const payloads = event?.Payload?.Payloads?.map(p => p[1]) || [];
  for (const payload of payloads) {
    const provider = payload?.Amount?.[1];
    const k = decodeExt42Curve(provider?.ScalingData?.Scaling?.Keys);
    if (!k?.length) continue;
    const ratio = provider.AmountType === 1 || /^(deal\w*Damage|coldDamageOnBlock|takeDamage|spawnExplosion|gainHealthForFocusSpent)/.test(internalName);
    return { s: -1, m: 0, k, c: Number(k.every(p => p[1] === k[0][1])), u: ratio ? '%' : 'flat', magnitude: true };
  }
  const status = event?.StatusPayload || payloads.find(p => p?.StatusTarget != null);
  const ref = status?.ModifierRef?.Id?.Value;
  if (!ref) return null;
  const timeSlot = loc.zhTpl.match(/(\{[01]\})秒/)?.[1];
  if (timeSlot) {
    const duration = event.SprintDurationToActivate || readRec(ref)?.fields?.Duration?.[1]?.Duration;
    const seconds = fpVal(duration);
    if (seconds > 0) {
      // For some Unique effects the duration precedes the rolled value.
      for (const key of ['zhTpl', 'enTpl']) {
        loc[key] = loc[key].replaceAll(timeSlot, String(seconds)).replaceAll('{1}', '{0}');
      }
      if (!loc.zhTpl.includes('{0}')) return null;
    }
  }
  const curve = extractModifierCurve(ref);
  return curve && { ...curve, magnitude: true };
}

// Keyword procs have two independent modifiers. Only the event probability
// scales with the roll. The payload names the buff and owns its fixed effect.
function keywordProc(internalName, modGuid, loc) {
  const match = /^gain([A-Z]\w+?)On\w+$/.exec(internalName);
  if (!match) return null;
  const key = 'statusEffects.keywordModifiers.buffs.' + match[1].toLowerCase();
  const name = locByKey.get(key + '.Name');
  const desc = locByKey.get(key + '.Description');
  if (!name) return null;
  // Preserve the semantic labels after stripping game markup. Both renderers
  // can color the translated status and stat names without guessing word order.
  const stats = (text = '') => [...text.matchAll(/<style=(?:TraitStat|Highlight)>(.*?)<\/style>/gi)]
    .map(m => stripRichText(m[1], true)).filter(Boolean);
  const labels = {
    keywordZh: name.zh, keywordEn: name.en || match[1],
    detailStatsZh: stats(desc?.richZh), detailStatsEn: stats(desc?.richEn),
  };
  if (!internalName.endsWith('Chance') && loc.zhTpl.endsWith('获得{0}')) {
    loc.zhTpl = loc.zhTpl.replaceAll('{0}', name.zh);
    loc.enTpl = loc.enTpl.replaceAll('{0}', name.en || match[1]);
    return { ...labels, detailZh: desc?.zhTpl, detailEn: desc?.enTpl };
  }
  if (!loc.zhTpl.includes('{1}')) return null;
  const event = readRec(modGuid)?.fields?.Modifiers?.[0]?.[1];
  const k = decodeExt42Curve(event?.Event?.[1]?.MetaConditions?.Chance?.ChanceCurve?.Keys);
  const buff = event?.Payload?.Payloads?.[0]?.[1]?.ModifierRef?.Id?.Value;
  if (!k?.length || !buff) return null;
  const effect = extractModifierCurve(buff);
  loc.zhTpl = loc.zhTpl.replaceAll('{1}', name.zh);
  loc.enTpl = loc.enTpl.replaceAll('{1}', name.en || match[1]);
  const info = { ...labels, valueCurve: { s: -1, m: 1, k, c: 0, u: '%', chance: true } };
  if (desc && effect?.c) {
    const amount = Math.abs(effect.k[0][1]);
    const text = effect.u === '%' ? round(amount * 100, 1) + '%' : String(amount);
    info.detailZh = desc.zhTpl.replaceAll('{0}', text);
    info.detailEn = desc.enTpl.replaceAll('{0}', text);
  }
  return info;
}

const WEAPON_STAT_TO_ITEM_STAT = { 0: '1', 1: '2', 2: '3', 3: '4', 4: '0', 5: '12' };
const ARMOR_STAT_TO_ITEM_STAT = { 0: '5', 1: '6', 2: '0', 3: '12' };

// ---- Compute base weapon & armor stats ----
function computeWeaponBaseStats(fields) {
  const wt = fields?.ItemType?.WeaponType ?? 0;
  const level = Math.max(1, Number(fields?.DropLevel || 1));
  const wMods = weaponCfg.CoreStatModifiers?.[String(wt)] || weaponCfg.CoreStatModifiers?.['0'] || {};
  const iMods = fields?.ItemCoreStatsModifiers || {};
  const weaponDmgCurve = weaponCfg.CoreStatScaling?.['0']?.PercentageGrowthCurve?.Keys || [];

  function calcStat(statIdx) {
    const base = weaponCfg.CoreStatScaling?.[String(statIdx)];
    const wm = wMods?.[String(statIdx)];
    const im = iMods?.[WEAPON_STAT_TO_ITEM_STAT[statIdx]];
    if (!base || im?.IgnoreValue) return 0;
    if (statIdx === 4 && base.Value === 0) {
      return round(Math.max(0, (wm?.ValueMultiplier ?? 0) * fpVal(im?.ValueMultiplier, 1) + fpVal(im?.ValueOffset, 0)), 1);
    }
    const valMul = (wm?.ValueMultiplier ?? 1) * fpVal(im?.ValueMultiplier, 1);
    const valOff = (wm?.ValueOffset ?? 0) + fpVal(im?.ValueOffset, 0);
    return Math.max(0, base.Value * valMul + valOff);
  }

  const damageBase = wt === 0 ? 0 : round(calcStat(0), 2);
  return {
    damageBase,
    baseDamage: wt === 0 ? 0 : round(Math.max(0, calcStat(0) * (1 + evalCurve(weaponDmgCurve, level))), 1),
    poise: Math.round(calcStat(1) * 10),
    weight: round(calcStat(4), 1),
    durability: Math.max(0, Math.round(calcStat(5) || 100)),
    staminaCost: round(calcStat(2), 1),
    focusGain: round(calcStat(3), 1),
  };
}

function computeArmorBaseStats(fields) {
  const at = fields?.ItemType?.ArmourType ?? 0;
  const mt = fields?.ItemType?.MaterialType ?? 1;
  const level = Math.max(1, Number(fields?.DropLevel || 1));
  const aMods = armorCfg.ArmorTypeCoreStatModifiers?.[String(at)] || {};
  const mMods = armorCfg.MaterialTypeCoreStatModifiers?.[String(mt)] || {};
  const iMods = fields?.ItemCoreStatsModifiers || {};

  function calcStat(statIdx, itemLevel = level) {
    const base = armorCfg.CoreStatScaling?.[String(statIdx)];
    const am = aMods?.[String(statIdx)];
    const mm = mMods?.[String(statIdx)];
    const im = iMods?.[ARMOR_STAT_TO_ITEM_STAT[statIdx]];
    if (!base || im?.IgnoreValue) return 0;
    const valMul = (am?.ValueMultiplier ?? 1) * (mm?.ValueMultiplier ?? 1) * fpVal(im?.ValueMultiplier, 1);
    const gMul = (am?.GrowthMultiplier ?? 1) * (mm?.GrowthMultiplier ?? 1) * fpVal(im?.GrowthMultiplier, 1);
    const off = (am?.ValueOffset ?? 0) + (mm?.ValueOffset ?? 0) + fpVal(im?.ValueOffset, 0);
    const basePart = base.Value * valMul + off;
    const growthPart = base.Growth * itemLevel * gMul;
    return Math.max(0, basePart + growthPart);
  }

  return {
    baseArmor: Math.round(calcStat(0)),
    // Keep the level-independent components for previewing any upgrade level.
    armorStart: round(calcStat(0, 0), 3),
    armorGrowth: round(calcStat(0, 1) - calcStat(0, 0), 3),
    poise: Math.round(calcStat(1) * 10),
    weight: round(calcStat(2), 1),
    durability: Math.max(0, Math.round(calcStat(3) || 100)),
  };
}

// ---- Determine Weapon/Offhand subtype, handedness, enchantable bit & capabilities ----
const SUBTYPE_MAP_WT = {
  5: 'straightSword',
  6: 'unarmed',
  7: 'hammer',
  8: 'axe',
  9: 'knife',
  10: 'bow',
  11: 'spear',
  12: 'mace',
  13: 'wand',
  14: 'staff',
  15: 'halberd',
  16: 'scythe',
  17: 'club',
  18: 'rapier',
  19: 'curvedSword',
  20: 'wakizashi',
  21: 'scepter',
  22: 'gauntlet',
  23: 'crossbow',
  24: 'curvedGreatsword',
  25: 'greatAxe',
  26: 'greatBow',
  27: 'greatClub',
  28: 'greatHammer',
  29: 'greatSword',
  30: 'doubleDagger',
  32: 'orb',
  33: 'light',
  34: 'nunchaku',
  35: 'boStaff',
  36: 'whip',
  37: 'katana',
  38: 'tome',
  39: 'pipe',
  40: 'bowgun',
  41: 'trinket',
};

function classifyWeapon(fields) {
  const it = fields?.ItemType || {};
  const wt = it.WeaponType || 0;
  const st = it.ShieldType || 0;
  const qt = it.QuiverType || 0;
  const ht = fields?.HandType || 0;
  const isUnique = Boolean(fields?.UniqueItemConfig?.IsUnique);

  const isRanged = wt === 10 || wt === 23 || wt === 26 || wt === 40;
  const isShield = st !== 0;
  const isQuiver = qt !== 0;
  const isPipe = wt === 39;
  const isTome = wt === 38;
  const isOrb = wt === 32;
  const isLight = wt === 33;
  const isTrinket = wt === 41;
  const isMiscOffhand = wt === 0 && st === 0 && qt === 0;
  const isDualWield = wt === 22 || wt === 30;
  const isNonPotentialOffhand = isLight || isOrb || isTrinket || isMiscOffhand;
  const isPotentialOffhand = isShield || isQuiver || isOrb || isLight || isTome || isPipe || isTrinket || isMiscOffhand;

  let cat = 'weapon';
  let subType = SUBTYPE_MAP_WT[wt] || 'weapon';
  let handedness = '1H';
  let enchantableBit = ENCHANTABLE_BITS.Weapon;

  if (isShield) {
    cat = 'shield';
    subType = st === 31 ? 'lightShield' : st === 33 ? 'mediumShield' : 'greatShield';
    handedness = 'Shield';
    enchantableBit = ENCHANTABLE_BITS.Shield;
  } else if (isQuiver) {
    cat = 'offhand';
    subType = 'quiver';
    handedness = 'Offhand';
    enchantableBit = ENCHANTABLE_BITS.Quiver;
  } else if (isPipe) {
    cat = 'offhand';
    subType = 'pipe';
    handedness = 'Offhand';
    enchantableBit = ENCHANTABLE_BITS.Pipe;
  } else if (isTome) {
    cat = 'offhand';
    subType = 'tome';
    handedness = 'Offhand';
    enchantableBit = ENCHANTABLE_BITS.Tome;
  } else if (isOrb) {
    cat = 'offhand';
    subType = 'orb';
    handedness = 'Offhand';
    enchantableBit = ENCHANTABLE_BITS.Orb;
  } else if (isLight || isTrinket || isMiscOffhand) {
    cat = 'offhand';
    subType = isLight ? 'light' : isTrinket ? 'trinket' : 'offhand';
    handedness = 'Offhand';
    enchantableBit = 0;
  } else if (wt === 40) {
    cat = 'weapon';
    subType = 'bowgun';
    handedness = 'Ranged';
    enchantableBit = ENCHANTABLE_BITS.Bow;
  } else if (isRanged) {
    cat = 'weapon';
    handedness = 'Ranged';
    enchantableBit = ENCHANTABLE_BITS.Bow;
  } else if (isDualWield) {
    cat = 'weapon';
    handedness = 'DualWield';
    enchantableBit = ENCHANTABLE_BITS.Weapon;
  } else if (ht === 2) {
    cat = 'weapon';
    handedness = '2H';
    enchantableBit = ENCHANTABLE_BITS.Weapon;
  } else {
    cat = 'weapon';
    handedness = '1H';
    enchantableBit = ENCHANTABLE_BITS.Weapon;
  }

  // Exact ItemTypeExtensions::CanHaveRunes (0x952AF8)
  const canHaveRunes = (wt !== 0 || st !== 0) && wt !== 41 && qt === 0;
  // Build 37081 binary-verified CanHaveGems (0x0B49D18), CanUsePotential (0x0B485FC), IsEnchantable (0x0B49BC0)
  const isMainhandWeapon = !isPotentialOffhand && !isShield && !isQuiver;
  const canHaveGems = isShield || isQuiver || isMainhandWeapon || wt === 40 || isTome || isPipe;
  const isSimEnchantable = isMainhandWeapon || isShield || isQuiver || wt === 40 || isTome || isPipe || isTrinket;
  const usesPotential = !isUnique && canHaveGems;
  const canHaveSockets = canHaveGems;
  const canAddFusionLinks = usesPotential && !isPotentialOffhand;

  let maxSafeForcedRarity = 2;
  if (isUnique || isNonPotentialOffhand) {
    maxSafeForcedRarity = -1;
  } else if (isPipe) {
    maxSafeForcedRarity = 0;
  } else if (isQuiver) {
    maxSafeForcedRarity = 1;
  }

  // Build 37081 GetItemStatMask(ItemType) @ 0x00B4855C
  let supportedItemStatMask = 0;
  if (isShield) supportedItemStatMask = 0x010430C1;
  else if (cat === 'weapon') supportedItemStatMask = 0x06CA101F;
  else supportedItemStatMask = 0x00001001; // Offhand: Weight(0) + Durability(12)

  return {
    cat,
    subType,
    handedness,
    enchantableBit,
    capabilities: {
      isEnchantable: enchantableBit !== 0,
      isSimEnchantable,
      canHaveGems,
      ...(cat === 'weapon' ? { canAttack: true, hasUpgradeLevel: true } : {}),
      normalMaxLevel: (cat === 'weapon' || isShield) ? 34 : 1,
      supportedItemStatMask: supportedItemStatMask >>> 0,
      hasStatsAndDurability: true,
      usesPotential,
      canHaveSockets,
      canAddFusionLinks,
      canHaveRunes,
      isPotentialOffhand,
      isUnique,
      maxSafeForcedRarity,
      maxGemSlots: canHaveSockets ? 4 : 0,
      maxFusionLinks: canAddFusionLinks ? 2 : 0,
      maxAffixes: (isSimEnchantable || enchantableBit !== 0) ? 6 : 0,
      maxNonPurple: (isSimEnchantable || enchantableBit !== 0) ? 4 : 0,
    },
  };
}

// ---- 1. Build items ----
const items = {};
const gearClasses = [
  ['WeaponStaticDataAsset', 'weapon'],
  ['HelmDataAsset', 'helm'],
  ['BodyDataAsset', 'body'],
  ['GlovesDataAsset', 'gloves'],
  ['PantsDataAsset', 'pants'],
  ['RingsDataAsset', 'ring'],
  ['GenericToolItemDataAsset', 'tool'],
];

for (const [clsName, fallbackCat] of gearClasses) {
  const list = catByCls[clsName] || [];
  for (const row of list) {
    // Match the item catalog. The unarmed combat profile is never an inventory item.
    if (clsName === 'WeaponStaticDataAsset' && row.name === 'unarmed') continue;
    const rec = readRec(row.guid);
    if (!rec || !rec.fields) continue;
    const f = rec.fields;
    const itv = itemsTsvByGuid.get(row.guid);
    const { nameZh, nameEn, qit } = resolveItemNameLoc(row.guid, itv, row.name);
    const { descZh, descEn } = resolveItemDescLoc(qit, itv);
    const isUnique = Boolean(f.UniqueItemConfig?.IsUnique);
    const uniqueRarity = isUnique ? Number(f.UniqueItemConfig?.UniqueRarity ?? 3) : 0;
    const innateAffixes = (f.UniqueItemConfig?.UniqueEnchantments?.m_list || [])
      .map((e) => String(e?.Enchantment?.Id?.Value || '0'))
      .filter((g) => g !== '0');
    const itemSet = (f.ItemSetDataRef || [])
      .map((s) => String(s?.Id?.Value || '0'))
      .filter((g) => g !== '0');
    const dropLevel = Math.max(1, Number(f.DropLevel || 1));

    if (clsName === 'WeaponStaticDataAsset') {
      const info = classifyWeapon(f);
      const stats = computeWeaponBaseStats(f);
      // Refine Offhand/Weapon supportedItemStatMask using actual durability/weight
      let effMask = info.capabilities.supportedItemStatMask >>> 0;
      if (stats.durability <= 0) effMask = (effMask & ~0x1000) >>> 0;
      if (info.cat === 'offhand' && stats.weight <= 0) effMask = (effMask & ~0x1) >>> 0;
      info.capabilities.supportedItemStatMask = effMask >>> 0;
      const ds = DAMAGE_SCHOOL_NAMES[f.DamageSchool] || 'physical';
      const wt = Number(f.ItemType?.WeaponType || 0);
      const wc = (wt === 40 && !Number(f.Class)) ? 37 : Number(f.Class || 0);
      items[row.guid] = {
        guid: row.guid,
        internalName: row.name,
        nameZh,
        nameEn,
        ...(descZh ? { descZh } : {}),
        ...(descEn ? { descEn } : {}),
        cat: info.cat,
        weaponClass: wc,
        weaponType: wt,
        shieldType: Number(f.ItemType?.ShieldType || 0),
        quiverType: Number(f.ItemType?.QuiverType || 0),
        subType: info.subType,
        handedness: info.handedness,
        armorClass: 0,
        materialType: 0,
        enchantableBit: info.enchantableBit,
        dropLevel,
        isUnique,
        uniqueRarity,
        weight: stats.weight,
        damageBase: stats.damageBase,
        baseDamage: stats.baseDamage,
        damageTypes: ds === 'none' ? [] : [ds],
        baseArmor: 0,
        poise: stats.poise,
        durability: stats.durability,
        staminaCost: stats.staminaCost,
        focusGain: stats.focusGain,
        reqs: { str: 0, dex: 0, int: 0, fth: 0 },
        scaling: { charClass: Number(f.CharacterClass || 0) },
        innateRunes: [],
        innateAffixes,
        itemSet,
        maxRuneSlots: info.capabilities.canHaveRunes
          ? ((Number(f.HandType || 0) === 2 || Number(f.HandType || 0) === 5) ? 8 : 4)
          : 0,
        capabilities: info.capabilities,
      };
    } else if (fallbackCat === 'ring' || fallbackCat === 'tool') {
      const tool = fallbackCat === 'tool' ? gatheringTools[f.ItemType?.ToolType] : null;
      if (fallbackCat === 'tool' && !tool) continue;
      const maxSafeForcedRarity = isUnique ? -1 : (tool?.maxRarity ?? 1);
      items[row.guid] = {
        guid: row.guid,
        internalName: row.name,
        nameZh,
        nameEn,
        ...(descZh ? { descZh } : {}),
        ...(descEn ? { descEn } : {}),
        cat: fallbackCat,
        weaponClass: 0,
        weaponType: 0,
        shieldType: 0,
        quiverType: 0,
        subType: tool?.subType ?? 'ring',
        handedness: tool ? 'Tool' : 'Ring',
        armorClass: 0,
        materialType: 0,
        enchantableBit: tool ? ENCHANTABLE_BITS[tool.mask] : ENCHANTABLE_BITS.Ring,
        dropLevel,
        isUnique,
        uniqueRarity,
        weight: 0,
        baseDamage: 0,
        damageTypes: [],
        baseArmor: 0,
        poise: 0,
        durability: 0,
        staminaCost: 0,
        focusGain: 0,
        reqs: { str: 0, dex: 0, int: 0, fth: 0 },
        scaling: { charClass: Number(f.CharacterClass || 0) },
        innateRunes: [],
        innateAffixes,
        itemSet,
        maxRuneSlots: 0,
        capabilities: {
          isEnchantable: true,
          isSimEnchantable: true,
          canHaveGems: fallbackCat === 'ring',
          normalMaxLevel: 1,
          supportedItemStatMask: fallbackCat === 'ring'
            ? 0
            : (tool?.subType === 'fishingRod' ? (0xF801D010 >>> 0) : (0x1801D010 >>> 0)),
          hasStatsAndDurability: true,
          usesPotential: fallbackCat === 'ring' && !isUnique,
          canHaveSockets: fallbackCat === 'ring' && !isUnique,
          canAddFusionLinks: false,
          canHaveRunes: false,
          isPotentialOffhand: false,
          isUnique,
          maxSafeForcedRarity,
          maxGemSlots: (fallbackCat === 'ring' && !isUnique) ? 4 : 0,
          maxFusionLinks: 0,
          maxAffixes: fallbackCat === 'tool' ? (maxSafeForcedRarity === 2 ? 5 : 3) : (maxSafeForcedRarity === 2 ? 6 : 4),
          maxNonPurple: fallbackCat === 'tool' ? 3 : 4,
        },
      };
    } else {
      const at = Number(f.ItemType?.ArmourType || 0);
      const mt = Number(f.ItemType?.MaterialType || 1);
      const stats = computeArmorBaseStats(f);
      const bit =
        fallbackCat === 'helm'
          ? ENCHANTABLE_BITS.Helm
          : fallbackCat === 'body'
          ? ENCHANTABLE_BITS.Body
          : fallbackCat === 'gloves'
          ? ENCHANTABLE_BITS.Gloves
          : ENCHANTABLE_BITS.Pants;
      items[row.guid] = {
        guid: row.guid,
        internalName: row.name,
        nameZh,
        nameEn,
        ...(descZh ? { descZh } : {}),
        ...(descEn ? { descEn } : {}),
        cat: fallbackCat,
        weaponClass: 0,
        weaponType: 0,
        shieldType: 0,
        quiverType: 0,
        subType: fallbackCat,
        handedness: 'Armor',
        armorClass: mt,
        materialType: mt,
        enchantableBit: bit,
        dropLevel,
        isUnique,
        uniqueRarity,
        weight: stats.weight,
        baseDamage: 0,
        damageTypes: [],
        baseArmor: stats.baseArmor,
        armorStart: stats.armorStart,
        armorGrowth: stats.armorGrowth,
        poise: stats.poise,
        durability: stats.durability,
        staminaCost: 0,
        focusGain: 0,
        reqs: { str: 0, dex: 0, int: 0, fth: 0 },
        scaling: { charClass: Number(f.CharacterClass || 0), armourType: at },
        innateRunes: [],
        innateAffixes,
        itemSet,
        maxRuneSlots: 0,
        capabilities: {
          isEnchantable: true,
          isSimEnchantable: true,
          canHaveGems: true,
          hasUpgradeLevel: true,
          normalMaxLevel: 34,
          supportedItemStatMask: (0x00301F61 & (stats.durability > 0 ? 0xFFFFFFFF : ~0x1000)) >>> 0,
          hasStatsAndDurability: true,
          usesPotential: !isUnique,
          canHaveSockets: true,
          canAddFusionLinks: !isUnique,
          canHaveRunes: false,
          isPotentialOffhand: false,
          isUnique,
          maxSafeForcedRarity: isUnique ? -1 : 2,
          maxGemSlots: 4,
          maxFusionLinks: isUnique ? 0 : 2,
          maxAffixes: 6,
          maxNonPurple: 4,
        },
      };
    }
  }
}

// ---- 2. Build affixes (EnchantmentDataAsset) ----
const affixes = {};
const gemEnchGuids = new Set();
for (const row of catByCls.EnchantGemItemDataAsset || []) {
  const rec = readRec(row.guid);
  const enchs = rec?.fields?.Enchants || {};
  for (const v of Object.values(enchs)) {
    const eg = String(v?.Id?.Value || '0');
    if (eg !== '0') gemEnchGuids.add(eg);
  }
}

for (const row of catByCls.EnchantmentDataAsset || []) {
  const rec = readRec(row.guid);
  if (!rec || !rec.fields) continue;
  const f = rec.fields;
  const tsv = enchTsvByGuid.get(row.guid);
  const rawPath = row.path || tsv?.['路径'] || '';
  const pathLow = rawPath.toLowerCase();
  const internalName = row.name || tsv?.['内部名'] || '';
  const enchType = Number(f.Type ?? 0);
  const groupType = Number(f.GroupType ?? 0);
  const loc = lookupLoc(internalName, rawPath, tsv?.['特质名'] || '', tsv?.['特质说明'] || '');
  const modGuid = String(f.ModifierDataRef?.Id?.Value || '0');
  let valueCurve = modGuid !== '0' ? extractModifierCurve(modGuid) : null;
  const isGemOnly = gemEnchGuids.has(row.guid) || pathLow.includes('/gems/');
  const isClassTrait = Boolean(tsv?.['特质名'] || tsv?.['特质说明'] || pathLow.includes('/traits/') || pathLow.includes('/retiredtraits/'));
  const isFacet = enchType === 4;

  // Priority 0: authoritative ModifierDataAsset -> LocalizedName/DescriptionData -> nrfw_zh (v0.3.4 / BuildID 36880)
  const modMeta = modGuid !== '0' ? qdbIndex.modByGuid.get(modGuid) : null;
  if (modMeta) {
    const modNameMsg = resolveMsgByPid(modMeta.namePid, qdbIndex.msgByPid, zhMaps);
    const modDescMsg = resolveMsgByPid(modMeta.descPid, qdbIndex.msgByPid, zhMaps);
    if (isFacet) {
      const facetLoc = resolveFacetFromDescMsg(modDescMsg, zhMaps);
      if (facetLoc && hasCjk(facetLoc.zh)) {
        loc.zh = facetLoc.zh;
        loc.en = facetLoc.en;
        loc.zhTpl = facetLoc.zhTpl;
        loc.enTpl = facetLoc.enTpl;
      }
    } else if (isClassTrait || (modNameMsg && hasCjk(modNameMsg.zh))) {
      const cls = resolveClassLabel(rawPath, zhMaps) ||
        (pathLow.includes('/retiredtraits/') && resolveClassLabel(tsv?.['路径'], zhMaps));
      const clsZh = cls?.zh || '';
      const clsEn = cls?.en || '';
      const nZh = (modNameMsg && hasCjk(modNameMsg.zh)) ? modNameMsg.zh : '';
      const dZh = (modDescMsg && hasCjk(modDescMsg.zh)) ? modDescMsg.zh : '';
      const dZhTpl = (modDescMsg && hasCjk(modDescMsg.zhTpl)) ? modDescMsg.zhTpl : dZh;
      const nEn = modNameMsg?.en || humanizeCamel(internalName);
      const dEn = modDescMsg?.en || '';
      const dEnTpl = modDescMsg?.enTpl || dEn;
      if (nZh || dZh) {
        const coreZh = [nZh, dZh].filter(Boolean).join('：');
        const coreZhTpl = [nZh, dZhTpl].filter(Boolean).join('：');
        loc.zh = clsZh ? `${clsZh}·${coreZh}` : coreZh;
        loc.zhTpl = clsZh ? `${clsZh}·${coreZhTpl}` : coreZhTpl;
        const coreEn = [nEn, dEn].filter(Boolean).join(': ');
        const coreEnTpl = [nEn, dEnTpl].filter(Boolean).join(': ');
        loc.en = clsEn ? `${clsEn} · ${coreEn}` : coreEn;
        loc.enTpl = clsEn ? `${clsEn} · ${coreEnTpl}` : coreEnTpl;
      }
    } else if (modDescMsg && hasCjk(modDescMsg.zh)) {
      loc.zh = modDescMsg.zh;
      loc.zhTpl = modDescMsg.zhTpl || modDescMsg.zh;
      if (modDescMsg.en) {
        loc.en = modDescMsg.en;
        loc.enTpl = modDescMsg.enTpl || modDescMsg.en;
      }
    }
  }

  if (isFacet && !hasCjk(loc.zh) && FACET_LABEL_FALLBACK[internalName]) {
    const [fz, fe] = FACET_LABEL_FALLBACK[internalName];
    loc.zhTpl = fz;
    loc.enTpl = fe;
    loc.zh = fz.replace(/\{0\}/g, 'X');
    loc.en = fe.replace(/\{0\}/g, 'X');
  }

  // Compact UI semantic type: 0=Standard, 1=Buff, 2=Curse, 3=Facet, 4=Unique, 5=Gem, 6=Trait
  let uiType = enchType;
  if (enchType === 2 || pathLow.includes('/tradeoff')) uiType = 2;
  else if (isGemOnly) uiType = 5;
  else if (isFacet) uiType = 3;
  else if (enchType === 3 || pathLow.includes('/unique/')) uiType = 4;
  else if (isClassTrait) uiType = 6;

  const proc = keywordProc(internalName, modGuid, loc);
  if (!proc && !valueCurve && !isClassTrait && !isFacet) valueCurve = eventCurve(internalName, modGuid, loc);
  if (!isClassTrait && loc.zhTpl.includes('每有{1}')) {
    const threshold = readRec(modGuid)?.fields?.Modifiers?.[1]?.[1];
    const keys = decodeExt42Curve(threshold?.ScalingData?.Scaling?.Keys);
    if (threshold?.StatType === 13 && keys?.length && keys.every(p => p[1] === keys[0][1])) {
      loc.zhTpl = loc.zhTpl.replaceAll('{1}', String(keys[0][1]));
      loc.enTpl = loc.enTpl.replaceAll('{1}', String(keys[0][1]));
    }
  }
  // A localized increase/reduction already expresses the direction. For
  // resistance in particular the raw stat is damage taken, with inverse sign.
  if (valueCurve && /增加|提高|降低|减少|缩短|延长|几率/.test(loc.zhTpl)) {
    valueCurve.magnitude = true;
  }
  const modRec = modGuid !== '0' ? readRec(modGuid) : null;
  const modFields = modRec?.fields || null;
  const exclusiveGroup = Number(modFields?.Group || 0);
  const modList = Array.isArray(modFields?.Modifiers) ? modFields.Modifiers : [];
  const modFlags = Number(modFields?.Flags || 0);
  const deadStub = Boolean(modFields && modList.length === 0 && modFlags === 0 && internalName !== 'regular');
  let itemStatMask = 0;
  let isDamageOverride = false;
  let hasHeroModifier = (modFlags & 4) !== 0; // Trait modifiers activate via RefreshGearTraits
  for (const entry of modList) {
    const typeData = entry?.[0]?.data || '';
    const payload = entry?.[1] || {};
    if (typeData === '3c643c6d2e274910947c06cd495e6f79') {
      const st = Number(payload.StatType ?? -1);
      if (st >= 0 && st < 32) itemStatMask = (itemStatMask | (1 << st)) >>> 0;
    } else if (typeData === '6068254b76d743e888a91d7c55d6c6c6') {
      isDamageOverride = true;
    } else if (typeData === '2437d31fbe1b4b8f90fd563d856c4946') {
      // ItemSpecialState (indestructible / repairDisabled) requires Durability (bit 12)
      itemStatMask = (itemStatMask | (1 << 12)) >>> 0;
    } else {
      hasHeroModifier = true;
    }
  }
  affixes[row.guid] = {
    guid: row.guid,
    internalName,
    nameZh: loc.zh,
    nameEn: loc.en,
    templateZh: loc.zhTpl,
    templateEn: loc.enTpl,
    groupType,
    ...(exclusiveGroup ? { exclusiveGroup } : {}),
    ...(itemStatMask ? { itemStatMask: itemStatMask >>> 0 } : {}),
    ...(isDamageOverride ? { isDamageOverride: true } : {}),
    ...(hasHeroModifier ? {} : { hasHeroModifier: false }),
    ...(deadStub ? { deadStub: true } : {}),
    enchType,
    uiType,
    allowedItemMask: Number(f.ItemType || 0),
    excludedTags: [],
    dropLevel: Number(f.DropLevel || 0),
    dropFreq: round(fpVal(f.DropFrequency, 0), 4),
    element: inferElement(internalName + ' ' + loc.en),
    valueCurve,
    ...proc,
    isFacet,
    twoHandedDoubleScaling: Boolean(f.TwoHandedDoubleScaling),
    isGemOnly,
    isClassTrait,
    ...(pathLow.includes('/retiredtraits/') ? { retired: true } : {}),
  };
}

// ---- 3. Build runes (HeroRuneDataAsset) ----
const runes = {};
for (const row of catByCls.HeroRuneDataAsset || []) {
  const rec = readRec(row.guid);
  if (!rec || !rec.fields) continue;
  const f = rec.fields;
  const itv = itemsTsvByGuid.get(row.guid);
  const internalName = row.name || itv?.name || '';
  const classes = Array.isArray(f.CompatibleClasses)
    ? [...new Set(f.CompatibleClasses.map((x) => Number(x)))]
    : [];
  const isUtility = Number(f.ItemType?.CustomItemType || 0) === 9;
  const isCerim = Boolean(f.IsCerimRune);
  const hasEquippedModifier = String(f.EquippedModifier?.Id?.Value || '0') !== '0';

  let focusCost = 0;
  let staminaCost = 0;
  let healthCost = 0;
  let elem = 'none';
  const aid = String(f.Actions?.[0]?.Id?.Value || '0');
  if (aid !== '0') {
    const ac = readRec(aid);
    const af = ac?.fields;
    if (af) {
      for (const costGroup of [af.Cost?.Costs, af.AdditionalCost?.Costs]) {
        if (!Array.isArray(costGroup)) continue;
        for (const c of costGroup) {
          const amt = fpVal(c?.Entries?.[0]?.Amount, 0);
          if (c?.Resource === 3) focusCost = round(amt, 1);
          else if (c?.Resource === 2) staminaCost = round(amt, 1);
          else if (c?.Resource === 1) healthCost = round(amt, 1);
        }
      }
      const ds = af.DamageConfig?.Damage?.DamageSchool;
      if (ds != null && DAMAGE_SCHOOL_NAMES[ds]) {
        elem = DAMAGE_SCHOOL_NAMES[ds];
      }
    }
  }
  if (elem === 'none') elem = inferElement(internalName);

  // Category classification
  let category = 'weapon';
  if (isUtility) category = 'utility';
  else if (classes.length === 0) category = 'universal';
  else if (classes.every((c) => c === 38 || c === 39 || c === 40 || c === 0)) category = 'shield';
  else if (classes.every((c) => c === 20 || c === 21 || c === 30)) category = 'bow';
  else if (classes.every((c) => c === 24 || c === 25)) category = 'caster';

  const { nameZh, nameEn, qit } = resolveItemNameLoc(row.guid, itv, internalName);
  const { descZh, descEn } = resolveItemDescLoc(qit, itv);

  runes[row.guid] = {
    guid: row.guid,
    internalName,
    nameZh,
    nameEn,
    descZh,
    descEn,
    compatibleClasses: classes,
    allowedWeaponMask: bigMaskHex(classes),
    handednessMask: classifyRuneHandedness(classes),
    category,
    element: elem,
    focusCost,
    staminaCost,
    healthCost,
    isUtility,
    isCerim,
    hasEquippedModifier,
  };
}

// ---- 4. Build gems (all 63 EnchantGemItemDataAsset) ----
const gems = {};
for (const row of catByCls.EnchantGemItemDataAsset || []) {
  const rec = readRec(row.guid);
  if (!rec || !rec.fields) continue;
  const f = rec.fields;
  const itv = itemsTsvByGuid.get(row.guid);
  const familyFlags = Number(f.FamilyType || 0);
  const dropLevel = Number(f.DropLevel || 1);
  const tier = dropLevel >= 40 ? 3 : dropLevel >= 20 ? 2 : 1;
  const slotEnchMap = {};
  for (let s = 0; s < 8; s++) {
    const eg = String(f.Enchants?.[String(s)]?.Id?.Value || '0');
    slotEnchMap[String(s)] = eg;
  }
  const firstEnch = affixes[slotEnchMap['0']];
  const groupType = firstEnch ? firstEnch.groupType : 0;
  const { nameZh: rawNameZh, nameEn } = resolveItemNameLoc(row.guid, itv, row.name);
  const nameZh = hasCjk(rawNameZh) ? rawNameZh : (GEM_TIER3_ZH_FALLBACK[row.name] || nameEn);

  gems[row.guid] = {
    guid: row.guid,
    internalName: row.name,
    nameZh,
    nameEn,
    familyFlags,
    familyName: GEM_FAMILY_NAMES[familyFlags] || 'Unknown',
    groupType,
    dropLevel,
    tier,
    slotEnchMap,
  };
}
// Link Chipped (tier 1) / Mottled (tier 2) / Clear (tier 3) siblings per gem family for persist-safe tier switching
const gemFamilySiblings = new Map();
for (const g of Object.values(gems)) {
  if (!gemFamilySiblings.has(g.familyFlags)) gemFamilySiblings.set(g.familyFlags, {});
  const entry = gemFamilySiblings.get(g.familyFlags);
  if (g.tier === 1) entry.chippedGuid = g.guid;
  else if (g.tier === 2) entry.mottledGuid = g.guid;
  else if (g.tier === 3) entry.clearGuid = g.guid;
}
for (const g of Object.values(gems)) {
  const sib = gemFamilySiblings.get(g.familyFlags) || {};
  g.chippedGuid = sib.chippedGuid || g.guid;
  g.mottledGuid = sib.mottledGuid || g.guid;
  g.clearGuid = sib.clearGuid || g.guid;
}

// ---- 5. Build fusionRecipes (93 recipes from RarityConfigData.GemFusions.m_list) ----
function expandFamilyMask(mask) {
  const out = [];
  for (const bitStr of Object.keys(GEM_FAMILY_NAMES)) {
    const bit = Number(bitStr);
    if ((mask & bit) !== 0) out.push(GEM_FAMILY_NAMES[bit]);
  }
  return out;
}

const rawFusions = rarityCfg.GemFusions?.m_list || [];
const fusionRecipes = rawFusions.map((entry, idx) => {
  const famA = Number(entry.FamilyTypeA || 0);
  const famB = Number(entry.FamilyTypeB || 0);
  const modGuid = String(entry.BonusModifierDataRef || '0');
  const modRec = readRec(modGuid);
  const modName = modRec?.name || '';
  const curve = modGuid !== '0' ? extractModifierCurve(modGuid) : null;
  const loc = lookupLoc(modName.replace(/ModifierDataAsset[A-Z]?$/i, '').replace(/Modifier[A-Z]?$/i, ''), 'gemfusion');
  const modMeta = modGuid !== '0' ? qdbIndex.modByGuid.get(modGuid) : null;
  const modDescMsg = modMeta ? resolveMsgByPid(modMeta.descPid, qdbIndex.msgByPid, zhMaps) : null;
  const fb = FUSION_NAME_FALLBACK[modName];
  const zhTpl = (modDescMsg && hasCjk(modDescMsg.zhTpl))
    ? modDescMsg.zhTpl
    : (fb ? fb[0] : (hasCjk(loc.zhTpl) ? loc.zhTpl : humanizeCamel(modName)));
  const enTpl = (modDescMsg && modDescMsg.enTpl)
    ? modDescMsg.enTpl
    : (fb ? fb[1] : (loc.enTpl || humanizeCamel(modName)));
  return {
    id: idx,
    familyMaskA: famA,
    familyMaskB: famB,
    familiesA: expandFamilyMask(famA),
    familiesB: expandFamilyMask(famB),
    modifierGuid: modGuid,
    internalName: modName,
    nameZh: zhTpl.replace(/\{0\}/g, 'X'),
    nameEn: enTpl.replace(/\{0\}/g, 'X'),
    templateZh: zhTpl,
    templateEn: enTpl,
    valueCurve: curve,
  };
});

// ---- 6. Build itemSets (all 22 ItemSetDataAsset) ----
const itemSets = {};
for (const row of catByCls.ItemSetDataAsset || []) {
  const rec = readRec(row.guid);
  const tsv = itemSetsTsvByGuid.get(row.guid);
  const internalName = row.name || tsv?.['名称'] || '';
  const modGuid = String(rec?.fields?.ModifierDataRef?.Id?.Value || tsv?.['效果ID'] || '0');
  const curve = modGuid !== '0' ? extractModifierCurve(modGuid) : null;
  const lbl = ITEM_SET_LABELS[internalName] || {
    zh: humanizeCamel(internalName),
    en: humanizeCamel(internalName),
  };
  const pieceCount = Number(tsv?.['引用件数'] || 0);
  const rawPath = String(tsv?.['路径'] || '').toLowerCase();
  const category = rawPath.includes('/primary/')
    ? 'primary'
    : rawPath.includes('/secondary/')
    ? 'secondary'
    : 'quiver';
  itemSets[row.guid] = {
    guid: row.guid,
    internalName,
    nameZh: lbl.zh,
    nameEn: lbl.en,
    modifierGuid: modGuid,
    valueCurve: curve,
    // An equipment card shows the contribution of one piece of the set.
    piecePct: curve ? round(evalCurve(curve.k, 1) * 100, 1) : null,
    pieceCount,
    category,
  };
}

// ---- 7. Assemble final JSON ----
const requiredLevelCurve = lootCfg.LevelRequirementsScalingCurve.Keys;
const output = {
  meta: {
    schemaVersion: 2,
    build: steamBuild,
    gameBuild,
    author: 'MoonKnight (Venompool888 / venompool)',
    heroModifierCapacity: 81,
    heroPassiveRuneCapacity: 16,
    normalMaxItemLevel: 34,
    itemLevelTierCaps: [3, 7, 11, 15, 19, 34],
    toolEnchantmentsMax: 3,
    uniqueBaseGemSlots: [2, 0, 0, 1],
    exaltBonusPct: [0, 20, 50, 100],
    requiredLevels: Array.from({ length: 40 }, (_, i) => Math.round(evalCurve(requiredLevelCurve, i + 1))),
    weaponDamageCurve: (weaponCfg.CoreStatScaling?.['0']?.PercentageGrowthCurve?.Keys || [])
      .map(([x, y]) => [round(x, 3), round(y, 4)]),
    fusionPointCost: Number(rarityCfg.Potential?.FusionPointCost ?? 2),
    minExaltItemLevel: Number(rarityCfg.Potential?.MinimumExaltItemLevel ?? 13),
    maxExaltations: Number(rarityCfg.Potential?.MaxExaltations ?? 3),
    whiteGemSlotsMax: Number(rarityCfg.Potential?.WhiteGemSlotsMax ?? 4),
    enchantmentsMax: Number(rarityCfg.Potential?.EnchantmentsMax ?? 4),
    enchantedGemSlotsMax: Number(rarityCfg.Potential?.EnchantedGemSlotsMax ?? 3),
    fusionLinksMax: Number(rarityCfg.Potential?.FusionLinksMax ?? 2),
    rarityCaps: {
      white: { rarity: 0, maxNonPurple: 0, maxPurple: 0, maxGemSlots: 4, maxFusionLinks: 2, maxReroll: 0 },
      blue: { rarity: 1, maxNonPurple: 4, maxPurple: 0, maxGemSlots: 3, maxFusionLinks: 0, maxReroll: 5 },
      purple: { rarity: 2, maxNonPurple: 4, maxPurple: 2, maxGemSlots: 3, maxFusionLinks: 0, maxReroll: 10 },
      unique: { rarity: 3, maxNonPurple: 4, maxPurple: 0, maxGemSlots: 4, maxFusionLinks: 0, maxReroll: 0 },
    },
    enchantableItemTypeBits: ENCHANTABLE_BITS,
    gemEnchantSlotNames: GEM_ENCHANT_SLOTS,
    gemFamilyNames: GEM_FAMILY_NAMES,
    damageSchoolLabels: DAMAGE_SCHOOL_LABELS,
    groupLabels: GROUP_LABELS,
    weaponClassLabels: WEAPON_CLASS_LABELS,
    weaponTypeLabels: WEAPON_TYPE_LABELS,
    armorClassLabels: ARMOR_CLASS_LABELS,
    rarityLabels: RARITY_LABELS,
    enchTypeLabels: ENCH_TYPE_LABELS,
    counts: {
      items: Object.keys(items).length,
      affixes: Object.keys(affixes).length,
      runes: Object.keys(runes).length,
      gems: Object.keys(gems).length,
      fusionRecipes: fusionRecipes.length,
      itemSets: Object.keys(itemSets).length,
    },
  },
  items,
  affixes,
  runes,
  gems,
  fusionRecipes,
  itemSets,
};

// Sanity check: zero NaN / undefined
const serialized = JSON.stringify(output, (k, v) => {
  if (typeof v === 'number' && !Number.isFinite(v)) {
    throw new Error(`Non-finite number at key "${k}": ${v}`);
  }
  return v;
});
if (serialized.includes('NaN')) {
  throw new Error('Output contains literal NaN token!');
}

fs.mkdirSync(path.dirname(outPath), { recursive: true });
fs.writeFileSync(outPath, serialized, 'utf8');

const sizeKB = (Buffer.byteLength(serialized, 'utf8') / 1024).toFixed(1);
const sizeMB = (Buffer.byteLength(serialized, 'utf8') / (1024 * 1024)).toFixed(2);
console.log(`[generate_forge_rules] Wrote ${outPath} (${sizeKB} KB / ${sizeMB} MB)`);
console.log('[generate_forge_rules] Counts:', JSON.stringify(output.meta.counts));
