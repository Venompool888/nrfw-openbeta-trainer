import fs from 'node:fs';
import path from 'node:path';
import readline from 'node:readline';
import { fileURLToPath } from 'node:url';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const trainerRoot = path.resolve(__dirname, '..');
const parentTwoUp = path.resolve(trainerRoot, '..', '..');
const openBetaRoot = fs.existsSync(path.join(parentTwoUp, 'diff', 'items.tsv'))
  ? parentTwoUp
  : path.join(parentTwoUp, 'open beta');

const itemsPath = path.join(openBetaRoot, 'diff', 'items.tsv');
const enchPath = path.join(openBetaRoot, 'quantum', 'enchantments.tsv');
const keysPath = path.join(openBetaRoot, 'localization', 'keys.tsv');
const betaAllJsonlPath = path.join(openBetaRoot, 'experimental', 'quantum', 'beta-all.jsonl');

const outHppPath = path.join(trainerRoot, 'src', 'item_catalog.hpp');
const outCppPath = path.join(trainerRoot, 'src', 'item_catalog.cpp');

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
    obj._cols = cols;
    rows.push(obj);
  }
  return rows;
}

function stripRichText(str) {
  if (!str) return '';
  return str
    .replace(/<[^>]+>/g, '')
    .replace(/\[[^\]]+\]/g, '')
    .replace(/\\n/g, ' ')
    .replace(/\{[^}]+\}/g, 'X')
    .replace(/\s+/g, ' ')
    .trim();
}

function humanizeCamel(name) {
  if (!name) return '';
  return name
    .replace(/[_\.]+/g, ' ')
    .replace(/([a-z])([A-Z])/g, '$1 $2')
    .replace(/([A-Z]+)([A-Z][a-z])/g, '$1 $2')
    .replace(/\s+/g, ' ')
    .trim()
    .replace(/^./, (c) => c.toUpperCase());
}

function escapeWideLiteral(str) {
  if (!str) return 'L""';
  let out = 'L"';
  for (let i = 0; i < str.length; i++) {
    const ch = str[i];
    const code = str.charCodeAt(i);
    if (ch === '\\') out += '\\\\';
    else if (ch === '"') out += '\\"';
    else if (ch === '\n' || ch === '\r' || ch === '\t') out += ' ';
    else if (code < 0x20 || code === 0x7f) out += ' ';
    else out += ch;
  }
  out += '"';
  return out;
}

const WEAPON_GROUP_ZH = {
  shields: '盾牌',
  wands: '魔杖',
  gauntlets: '拳套',
  bows: '弓箭',
  straightSwords: '直剑',
  greatSwords: '大剑',
  staves: '法杖',
  curvedSwords: '弯刀',
  greatAxes: '巨斧',
  axes: '战斧',
  greatHammers: '巨锤',
  curvedGreatSwords: '弯刃大剑',
  spears: '长矛',
  wakizashis: '胁差',
  pipes: '烟斗',
  hammers: '战锤',
  clubs: '短棒',
  greatClubs: '巨棒',
  rapiers: '细剑',
  maces: '钉锤',
  doubleDaggers: '双匕首',
  daggers: '匕首',
  halberds: '长戟',
  scythes: '镰刀',
  trinkets: '饰品',
  lights: '火把照明',
  quivers: '箭袋',
  tomes: '法典',
  orbs: '法球',
  bowguns: '弩',
  hooks: '钩爪',
};

function mapItemCat(cls, weaponGroup) {
  switch (cls) {
    case 'WeaponStaticDataAsset':
      return weaponGroup === 'shields' ? 'ItemCat::Shield' : 'ItemCat::Weapon';
    case 'HelmDataAsset':
      return 'ItemCat::Helm';
    case 'BodyDataAsset':
      return 'ItemCat::Body';
    case 'GlovesDataAsset':
      return 'ItemCat::Gloves';
    case 'PantsDataAsset':
      return 'ItemCat::Pants';
    case 'RingsDataAsset':
    case 'RingItemDataAsset':
      return 'ItemCat::Ring';
    case 'HeroRuneDataAsset':
      return 'ItemCat::Rune';
    case 'EnchantGemItemDataAsset':
      return 'ItemCat::Gem';
    case 'FoodItemDataAsset':
    case 'FishItemDataAsset':
      return 'ItemCat::Food';
    case 'QuickItemDataAsset':
    case 'ThrowableItemDataAsset':
    case 'PlagueCureItemDataAsset':
    case 'EquipmentManipulationItemDataAsset':
      return 'ItemCat::Consumable';
    case 'GenericItemDataAsset':
    case 'FuelItemDataAsset':
    case 'SeedItemDataAsset':
    case 'FertilizerItemDataAsset':
      return 'ItemCat::Material';
    case 'GenericToolItemDataAsset':
    case 'FarmPlotToolItemDataAsset':
    case 'WateringCanToolItemDataAsset':
      return 'ItemCat::Tool';
    case 'RecipeItemDataAsset':
      return 'ItemCat::Recipe';
    case 'HouseInventoryItemDataAsset':
      return 'ItemCat::Housing';
    default:
      return 'ItemCat::Other';
  }
}

const CAT_SORT_ORDER = {
  'ItemCat::Weapon': 0,
  'ItemCat::Shield': 1,
  'ItemCat::Helm': 2,
  'ItemCat::Body': 3,
  'ItemCat::Gloves': 4,
  'ItemCat::Pants': 5,
  'ItemCat::Ring': 6,
  'ItemCat::Rune': 7,
  'ItemCat::Gem': 8,
  'ItemCat::Food': 9,
  'ItemCat::Consumable': 10,
  'ItemCat::Material': 11,
  'ItemCat::Tool': 12,
  'ItemCat::Recipe': 13,
  'ItemCat::Housing': 14,
  'ItemCat::Other': 15,
};

function deriveAffixSourceTag(rawPath, dropLevel, internalName, sameClassZh) {
  const p = (rawPath || '').replace(/\\/g, '/');
  const pl = p.toLowerCase();
  const baseName = path.posix.basename(p, '.asset');

  if (pl.includes('/new/gems/tradeoffs/')) return '新宝石负面';
  if (pl.includes('/new/gems/')) {
    const m = p.match(/\/new\/gems\/([^/]+)\//i);
    if (m) return `新宝石·${m[1]}`;
    return '新宝石';
  }
  if (pl.includes('/gems/')) {
    let tier = '宝石';
    if (baseName.endsWith('.minor')) tier = '小宝石';
    else if (baseName.endsWith('.major')) tier = '中宝石';
    else if (baseName.endsWith('.great')) tier = '大宝石';
    const m = p.match(/\/gems\/([^/]+)\//i);
    if (m && m[1].toLowerCase() !== 'tradeoffs') return `${tier}·${m[1]}`;
    return tier;
  }
  if (pl.includes('/new/tradeoff')) return '新负面';
  if (pl.includes('/plaguedtradeoff/')) return '旧负面';
  if (pl.includes('/new/plagued/')) return '新染疫';
  if (pl.includes('/new/magical/')) return '新版';
  if (pl.includes('/facets/')) return '刻面';
  if (pl.includes('/rings/')) {
    const m = p.match(/\/rings\/([^/]+)\//i);
    return m ? `戒指·${m[1]}` : '戒指';
  }
  if (pl.includes('/unique/')) {
    const m = p.match(/\/unique\/([^/]+)\//i);
    return m ? `独特·${m[1]}` : '独特';
  }
  if (pl.includes('/traits/') || sameClassZh) {
    return sameClassZh ? `特质·${sameClassZh}` : '特质';
  }
  if (pl.includes('/plagued/')) return '旧染疫';
  if (pl.includes('/magical/')) return '旧版';
  if (dropLevel > 0) return `Lv${dropLevel}`;
  return internalName || '其他';
}

function deriveAffixSourceTagEn(rawPath, dropLevel, internalName) {
  const p = (rawPath || '').replace(/\\/g, '/');
  const pl = p.toLowerCase();
  const baseName = path.posix.basename(p, '.asset');

  if (pl.includes('/new/gems/tradeoffs/')) return 'Gem Curse v2';
  if (pl.includes('/new/gems/')) {
    const m = p.match(/\/new\/gems\/([^/]+)\//i);
    return m ? `Gem v2 (${humanizeCamel(m[1])})` : 'Gem v2';
  }
  if (pl.includes('/gems/')) {
    let tier = 'Gem';
    if (baseName.endsWith('.minor')) tier = 'Minor Gem';
    else if (baseName.endsWith('.major')) tier = 'Major Gem';
    else if (baseName.endsWith('.great')) tier = 'Great Gem';
    const m = p.match(/\/gems\/([^/]+)\//i);
    if (m && m[1].toLowerCase() !== 'tradeoffs') return `${tier} (${humanizeCamel(m[1])})`;
    return tier;
  }
  if (pl.includes('/new/tradeoff')) return 'Curse v2';
  if (pl.includes('/plaguedtradeoff/')) return 'Legacy Curse';
  if (pl.includes('/new/plagued/')) return 'Plagued v2';
  if (pl.includes('/new/magical/')) return 'v2';
  if (pl.includes('/facets/')) return 'Facet';
  if (pl.includes('/rings/')) {
    const m = p.match(/\/rings\/([^/]+)\//i);
    return m ? `Ring (${humanizeCamel(m[1])})` : 'Ring';
  }
  if (pl.includes('/unique/')) {
    const m = p.match(/\/unique\/([^/]+)\//i);
    return m ? `Unique (${humanizeCamel(m[1])})` : 'Unique';
  }
  if (pl.includes('/traits/')) {
    const m = p.match(/\/traits\/([^/]+)\//i);
    return m ? `Trait (${humanizeCamel(m[1])})` : 'Trait';
  }
  if (pl.includes('/plagued/')) return 'Legacy Plagued';
  if (pl.includes('/magical/')) return 'Legacy';
  if (dropLevel > 0) return `Lv${dropLevel}`;
  return internalName || 'Other';
}

function affixVersionRank(rawPath) {
  const pl = (rawPath || '').toLowerCase();
  if (pl.includes('/new/')) return 0; // Prioritize active Open Beta v2 affixes first
  if (pl.includes('/facets/') || pl.includes('/traits/')) return 1;
  if (pl.includes('/unique/') || pl.includes('/rings/')) return 2;
  if (pl.includes('/gems/')) return 3;
  return 4; // Legacy magical/plagued last
}

// 1. Load localization keys
const keyRows = parseTsv(keysPath);
const locMap = new Map();
const locLowerMap = new Map();
const locSegmentMap = new Map();

for (const r of keyRows) {
  const id = r.id;
  if (!id) continue;
  const val = { zh: stripRichText(r.zh_cn), en: stripRichText(r.en) };
  locMap.set(id, val);
  locLowerMap.set(id.toLowerCase(), val);
  if (id.startsWith('enchantments.') && id.endsWith('.Description')) {
    const parts = id.split('.');
    if (parts.length >= 3) {
      const seg = parts[parts.length - 2].toLowerCase();
      if (!locSegmentMap.has(seg)) locSegmentMap.set(seg, val);
    }
  }
}

// 2. Build Open Beta Items catalog (excluding internal un-equippable 'unarmed')
const itemRows = parseTsv(itemsPath);
const items = [];
const seenItemGuids = new Set();

for (const r of itemRows) {
  if (r.state === '剔除' || r.inDB !== 'true') continue;
  if (r.cls === 'WeaponStaticDataAsset' && r.weaponGroup === 'unarmed') continue;
  if (!r.guid || !/^-?\d+$/.test(r.guid)) continue;
  if (seenItemGuids.has(r.guid)) continue;
  seenItemGuids.add(r.guid);

  const cat = mapItemCat(r.cls, r.weaponGroup);
  const dropLevelNum = Math.max(0, Math.min(255, parseInt(r.dropLevel || '1', 10) || 1));

  let zh = stripRichText(r.zh);
  let en = stripRichText(r.en);
  if (!zh && r.key && locMap.has(r.key)) {
    zh = locMap.get(r.key).zh;
    if (!en) en = locMap.get(r.key).en;
  }
  const readableInternal = humanizeCamel(r.name);
  if (!en) en = readableInternal || r.name;
  if (!zh) zh = en;

  const tagParts = [];
  if (r.weaponGroup) {
    if (WEAPON_GROUP_ZH[r.weaponGroup]) tagParts.push(WEAPON_GROUP_ZH[r.weaponGroup]);
    tagParts.push(r.weaponGroup);
  }
  if (r.classZh) tagParts.push(r.classZh);
  if (r.itemSet) tagParts.push(r.itemSet);
  if (r.name) tagParts.push(r.name);
  const descZh = stripRichText(r.descZh);
  if (descZh && descZh.length <= 64) tagParts.push(descZh);
  else if (descZh) tagParts.push(descZh.slice(0, 64));

  items.push({
    guid: r.guid,
    cat,
    dropLevel: dropLevelNum,
    nameZh: zh,
    nameEn: en,
    subTag: tagParts.join(' '),
    maxStack: 1,
    isUnique: false,
  });
}

// 2b. Stream beta-all.jsonl to populate authoritative MaxItemsInStack & UniqueItemConfig.IsUnique
const itemMetaByGuid = new Map();
if (fs.existsSync(betaAllJsonlPath)) {
  const rl = readline.createInterface({
    input: fs.createReadStream(betaAllJsonlPath, { encoding: 'utf8', highWaterMark: 1024 * 1024 }),
    crlfDelay: Infinity,
  });
  const idRe = /^\{"id":"(-?\d+)"/;
  for await (const line of rl) {
    if (!line) continue;
    const m = idRe.exec(line.slice(0, 128));
    if (!m) continue;
    const g = m[1];
    if (!seenItemGuids.has(g)) continue;
    const obj = JSON.parse(line);
    const f = obj.fields || {};
    const rawStack = Number(f.MaxItemsInStack);
    const maxStack = Number.isFinite(rawStack)
      ? Math.max(1, Math.min(65535, Math.trunc(rawStack)))
      : 1;
    const isUnique = Boolean(f.UniqueItemConfig && f.UniqueItemConfig.IsUnique);
    itemMetaByGuid.set(g, { maxStack, isUnique });
  }
} else {
  throw new Error(`Missing required Quantum AssetDB JSONL: ${betaAllJsonlPath}`);
}

let uniqueItemCount = 0;
let nonStackableInStackCat = 0;
for (const it of items) {
  const meta = itemMetaByGuid.get(it.guid);
  if (!meta) {
    throw new Error(`Item GUID ${it.guid} (${it.nameEn}) not found in ${betaAllJsonlPath}`);
  }
  it.maxStack = meta.maxStack;
  it.isUnique = meta.isUnique;
  if (it.isUnique) uniqueItemCount++;
  const isGearOrTool = [
    'ItemCat::Weapon', 'ItemCat::Shield', 'ItemCat::Helm', 'ItemCat::Body',
    'ItemCat::Gloves', 'ItemCat::Pants', 'ItemCat::Ring', 'ItemCat::Tool',
  ].includes(it.cat);
  if (!isGearOrTool && it.maxStack <= 1) nonStackableInStackCat++;
}

items.sort((a, b) => {
  const co = CAT_SORT_ORDER[a.cat] - CAT_SORT_ORDER[b.cat];
  if (co !== 0) return co;
  return a.nameZh.localeCompare(b.nameZh, 'zh-CN');
});

// 3. Build Open Beta Active Enchantments / Affixes catalog (1,010 active)
const enchRows = parseTsv(enchPath);
const affixes = [];
const seenAffixGuids = new Set();
let localizedZhCount = 0;

for (const r of enchRows) {
  const state = r['状态'] || '';
  const type = r['类型'] || '';
  if (state === '离库' || type !== 'Enchantment') continue;

  const guid = r['guid'] || '';
  if (!guid || !/^-?\d+$/.test(guid)) continue;
  if (seenAffixGuids.has(guid)) continue;
  seenAffixGuids.add(guid);

  const internalName = r['内部名'] || '';
  const dropLevel = Math.max(0, Math.min(255, parseInt(r['新等级'] || '0', 10) || 0));
  const groupType = Math.max(0, Math.min(255, parseInt(r['新组'] || '0', 10) || 0));
  const rawEnchType = Math.max(0, Math.min(255, parseInt(r['新型'] || '0', 10) || 0));
  const sameClassZh = stripRichText(r['同效果职业'] || '');
  const traitName = stripRichText(r['特质名'] || '');
  const traitDesc = stripRichText(r['特质说明'] || '');
  const rawPath = r['路径'] || '';
  const assetPath = rawPath.toLowerCase();

  let zh = '';
  let en = '';

  // 1) Exact key: enchantments.<internalName>.Description
  const k1 = `enchantments.${internalName}.Description`;
  if (locMap.has(k1)) {
    zh = locMap.get(k1).zh;
    en = locMap.get(k1).en;
  } else if (locLowerMap.has(k1.toLowerCase())) {
    zh = locLowerMap.get(k1.toLowerCase()).zh;
    en = locLowerMap.get(k1.toLowerCase()).en;
  }

  // 2) Facet key: keywords.facets.<internalName>.Name / Description
  if (!zh) {
    const kfName = `keywords.facets.${internalName}.Name`.toLowerCase();
    const kfDesc = `keywords.facets.${internalName}.Description`.toLowerCase();
    const fn = locLowerMap.get(kfName);
    const fd = locLowerMap.get(kfDesc);
    if (fn || fd) {
      zh = [fn?.zh, fd?.zh].filter(Boolean).join('：');
      en = [fn?.en, fd?.en].filter(Boolean).join(': ');
    }
  }

  // 3) Class Trait columns
  if (!zh && (traitName || traitDesc)) {
    zh = [traitName, traitDesc].filter(Boolean).join('：');
    en = humanizeCamel(internalName);
  }

  // 4) Stem / numbered variant / alias fallback
  if (!zh && internalName) {
    const stem = internalName.replace(/\d+$/, '').toLowerCase();
    const candidates = [
      `enchantments.${stem}.description`,
      `enchantments.${stem.replace(/^attack/, 'attackdamage')}.description`,
      `enchantments.${stem.replace(/^health/, 'maxhealth')}.description`,
      `enchantments.${stem.replace(/^stamina/, 'maxstamina')}.description`,
      `enchantments.${stem.replace(/^focus/, 'maxfocus')}.description`,
    ];
    let hit = null;
    for (const c of candidates) {
      if (locLowerMap.has(c)) {
        hit = locLowerMap.get(c);
        break;
      }
    }
    if (!hit) {
      hit = locSegmentMap.get(internalName.toLowerCase()) || locSegmentMap.get(stem);
    }
    if (hit) {
      zh = hit.zh;
      en = hit.en;
    }
  }

  // Classify enchType cleanly for UI filter chips (check /tradeoff BEFORE /gems/!):
  // 0=Standard, 1=Buff, 2=Tradeoff/Curse, 3=Facet, 4=Unique, 5=Gem, 6=Trait
  let uiType = rawEnchType;
  if (assetPath.includes('/tradeoff') || assetPath.includes('/plaguedtradeoff/') || rawEnchType === 2) {
    uiType = 2;
  } else if (assetPath.includes('/gems/')) {
    uiType = 5;
  } else if (assetPath.includes('/facets/')) {
    uiType = 3;
  } else if (assetPath.includes('/unique/') || rawEnchType === 4) {
    uiType = 4;
  } else if (traitName || traitDesc || assetPath.includes('/traits/')) {
    uiType = 6;
  } else if (uiType > 4) {
    uiType = 0;
  }

  if (!en) en = humanizeCamel(internalName);
  if (!zh) {
    zh = en;
  } else {
    localizedZhCount++;
  }

  const sourceTag = deriveAffixSourceTag(rawPath, dropLevel, internalName, sameClassZh);
  const sourceTagEn = deriveAffixSourceTagEn(rawPath, dropLevel, internalName);
  const versionRank = affixVersionRank(rawPath);

  affixes.push({
    guid,
    groupType,
    enchType: uiType,
    dropLevel,
    versionRank,
    sourceTag,
    sourceTagEn,
    rawPath,
    nameZh: zh,
    nameEn: en,
    internalName,
  });
}

// Helper to disambiguate colliding display labels for a given language field
function disambiguateAffixField(listAll, field, tagField) {
  const groups = new Map();
  for (const af of listAll) {
    const key = `${af.enchType}|${af[field]}`;
    if (!groups.has(key)) groups.set(key, []);
    groups.get(key).push(af);
  }
  for (const list of groups.values()) {
    if (list.length <= 1) continue;
    for (const af of list) {
      af[field] = `${af[field]} · ${af[tagField]}`;
    }
    const subGroups = new Map();
    for (const af of list) {
      if (!subGroups.has(af[field])) subGroups.set(af[field], []);
      subGroups.get(af[field]).push(af);
    }
    for (const sub of subGroups.values()) {
      if (sub.length <= 1) continue;
      const levelsDistinct = new Set(sub.map((a) => a.dropLevel)).size === sub.length;
      if (levelsDistinct) {
        for (const af of sub) {
          af[field] = `${af[field]} (Lv${af.dropLevel})`;
        }
        continue;
      }
      const baseNames = sub.map((a) => {
        const p = (a.rawPath || '').replace(/\\/g, '/');
        const parts = p.split('/').filter(Boolean);
        const file = path.posix.basename(p, '.asset');
        const parent = parts.length >= 2 ? parts[parts.length - 2] : '';
        return parent ? `${parent}/${file}` : file;
      });
      if (new Set(baseNames).size === sub.length) {
        sub.forEach((af, i) => {
          af[field] = `${af[field]} [${baseNames[i]}]`;
        });
        continue;
      }
      sub.forEach((af, i) => {
        af[field] = `${af[field]} (#${i + 1} Lv${af.dropLevel})`;
      });
    }
  }
}

disambiguateAffixField(affixes, 'nameZh', 'sourceTag');
disambiguateAffixField(affixes, 'nameEn', 'sourceTagEn');

// Final uniqueness verification
const remainingDupesZh = affixes.length - new Set(affixes.map((a) => `${a.enchType}|${a.nameZh}`)).size;
const remainingDupesEn = affixes.length - new Set(affixes.map((a) => `${a.enchType}|${a.nameEn}`)).size;

// Sort affixes: enchType, then active v2 ('new/') ahead of legacy, then Chinese name
affixes.sort((a, b) => {
  if (a.enchType !== b.enchType) return a.enchType - b.enchType;
  if (a.versionRank !== b.versionRank) return a.versionRank - b.versionRank;
  return a.nameZh.localeCompare(b.nameZh, 'zh-CN');
});

// Build GUID-sorted index tables for O(log N) binary search
const itemGuidIndex = items
  .map((it, idx) => ({ guid: BigInt(it.guid), idx }))
  .sort((a, b) => (a.guid < b.guid ? -1 : a.guid > b.guid ? 1 : 0));

const affixGuidIndex = affixes
  .map((af, idx) => ({ guid: BigInt(af.guid), idx }))
  .sort((a, b) => (a.guid < b.guid ? -1 : a.guid > b.guid ? 1 : 0));

// 4. Emit src/item_catalog.hpp
const hpp = `#pragma once

// Auto-generated by scripts/generate_catalog.mjs from Open Beta dataset.
// Contains all live Open Beta items (${items.length}) and active enchantments/affixes (${affixes.length}).

#include "trainer_api.hpp"

#include <cstddef>
#include <cstdint>

namespace nrfw {

struct CatalogItem {
    int64_t guid;
    ItemCat cat;
    uint8_t dropLevel;
    const wchar_t* nameZh;
    const wchar_t* nameEn;
    const wchar_t* subTag;
    uint16_t maxStack;
    bool isUnique;
};

// enchType values:
//   0 = 常规词条 (Standard)
//   1 = 增益词条 (Buff)
//   2 = 负面词条 (Plagued Tradeoff / Curse)
//   3 = 刻面词条 (Facet)
//   4 = 独特词条 (Unique)
//   5 = 宝石词条 (Gem)
//   6 = 职业特质 (Class Trait)
struct CatalogAffix {
    int64_t guid;
    uint8_t groupType;
    uint8_t enchType;
    const wchar_t* nameZh;
    const wchar_t* nameEn;
    const wchar_t* internalName;
};

const CatalogItem* GetCatalogItems(size_t& outCount) noexcept;
const CatalogAffix* GetCatalogAffixes(size_t& outCount) noexcept;

// Fast O(log N) lookup by AssetGuid (returns nullptr if not in catalog).
const CatalogItem* FindCatalogItemByGuid(int64_t guid) noexcept;
const CatalogAffix* FindCatalogAffixByGuid(int64_t guid) noexcept;

const wchar_t* ItemCatNameZh(ItemCat cat) noexcept;
const wchar_t* ItemCatNameEn(ItemCat cat) noexcept;
const wchar_t* AffixTypeNameZh(uint8_t enchType) noexcept;
const wchar_t* AffixTypeNameEn(uint8_t enchType) noexcept;

} // namespace nrfw
`;

// 5. Emit src/item_catalog.cpp
const cppLines = [];
cppLines.push('// Auto-generated by scripts/generate_catalog.mjs — DO NOT EDIT MANUALLY.');
cppLines.push('#include "item_catalog.hpp"');
cppLines.push('');
cppLines.push('#include <algorithm>');
cppLines.push('');
cppLines.push('namespace nrfw {');
cppLines.push('');
cppLines.push('namespace {');
cppLines.push('');
cppLines.push('struct GuidIndexEntry {');
cppLines.push('    int64_t guid;');
cppLines.push('    uint32_t index;');
cppLines.push('};');
cppLines.push('');
cppLines.push(`const CatalogItem kCatalogItems[${items.length}] = {`);
for (const it of items) {
  cppLines.push(
    `    {${it.guid}LL, ${it.cat}, ${it.dropLevel}u, ${escapeWideLiteral(it.nameZh)}, ${escapeWideLiteral(it.nameEn)}, ${escapeWideLiteral(it.subTag)}, ${it.maxStack}u, ${it.isUnique ? 'true' : 'false'}},`
  );
}
cppLines.push('};');
cppLines.push('');
cppLines.push(`const GuidIndexEntry kItemGuidIndex[${itemGuidIndex.length}] = {`);
for (const e of itemGuidIndex) {
  cppLines.push(`    {${e.guid.toString()}LL, ${e.idx}u},`);
}
cppLines.push('};');
cppLines.push('');
cppLines.push(`const CatalogAffix kCatalogAffixes[${affixes.length}] = {`);
for (const af of affixes) {
  cppLines.push(
    `    {${af.guid}LL, ${af.groupType}u, ${af.enchType}u, ${escapeWideLiteral(af.nameZh)}, ${escapeWideLiteral(af.nameEn)}, ${escapeWideLiteral(af.internalName)}},`
  );
}
cppLines.push('};');
cppLines.push('');
cppLines.push(`const GuidIndexEntry kAffixGuidIndex[${affixGuidIndex.length}] = {`);
for (const e of affixGuidIndex) {
  cppLines.push(`    {${e.guid.toString()}LL, ${e.idx}u},`);
}
cppLines.push('};');
cppLines.push('');
cppLines.push('} // namespace');
cppLines.push('');
cppLines.push('const CatalogItem* GetCatalogItems(size_t& outCount) noexcept {');
cppLines.push(`    outCount = ${items.length}u;`);
cppLines.push('    return kCatalogItems;');
cppLines.push('}');
cppLines.push('');
cppLines.push('const CatalogAffix* GetCatalogAffixes(size_t& outCount) noexcept {');
cppLines.push(`    outCount = ${affixes.length}u;`);
cppLines.push('    return kCatalogAffixes;');
cppLines.push('}');
cppLines.push('');
cppLines.push('const CatalogItem* FindCatalogItemByGuid(int64_t guid) noexcept {');
cppLines.push('    const auto* begin = kItemGuidIndex;');
cppLines.push(`    const auto* end = kItemGuidIndex + ${itemGuidIndex.length}u;`);
cppLines.push('    const auto* it = std::lower_bound(begin, end, guid, [](const GuidIndexEntry& e, int64_t g) { return e.guid < g; });');
cppLines.push('    if (it != end && it->guid == guid) return &kCatalogItems[it->index];');
cppLines.push('    return nullptr;');
cppLines.push('}');
cppLines.push('');
cppLines.push('const CatalogAffix* FindCatalogAffixByGuid(int64_t guid) noexcept {');
cppLines.push('    const auto* begin = kAffixGuidIndex;');
cppLines.push(`    const auto* end = kAffixGuidIndex + ${affixGuidIndex.length}u;`);
cppLines.push('    const auto* it = std::lower_bound(begin, end, guid, [](const GuidIndexEntry& e, int64_t g) { return e.guid < g; });');
cppLines.push('    if (it != end && it->guid == guid) return &kCatalogAffixes[it->index];');
cppLines.push('    return nullptr;');
cppLines.push('}');
cppLines.push('');
cppLines.push('const wchar_t* ItemCatNameZh(ItemCat cat) noexcept {');
cppLines.push('    switch (cat) {');
cppLines.push('        case ItemCat::Weapon:     return L"武器";');
cppLines.push('        case ItemCat::Shield:     return L"盾牌";');
cppLines.push('        case ItemCat::Helm:       return L"头盔";');
cppLines.push('        case ItemCat::Body:       return L"护甲";');
cppLines.push('        case ItemCat::Gloves:     return L"手套";');
cppLines.push('        case ItemCat::Pants:      return L"护腿";');
cppLines.push('        case ItemCat::Ring:       return L"戒指";');
cppLines.push('        case ItemCat::Rune:       return L"符文";');
cppLines.push('        case ItemCat::Gem:        return L"宝石";');
cppLines.push('        case ItemCat::Food:       return L"食物";');
cppLines.push('        case ItemCat::Consumable: return L"消耗品";');
cppLines.push('        case ItemCat::Material:   return L"材料";');
cppLines.push('        case ItemCat::Tool:       return L"工具";');
cppLines.push('        case ItemCat::Recipe:     return L"配方";');
cppLines.push('        case ItemCat::Housing:    return L"家具";');
cppLines.push('        default:                  return L"其他";');
cppLines.push('    }');
cppLines.push('}');
cppLines.push('');
cppLines.push('const wchar_t* ItemCatNameEn(ItemCat cat) noexcept {');
cppLines.push('    switch (cat) {');
cppLines.push('        case ItemCat::Weapon:     return L"Weapon";');
cppLines.push('        case ItemCat::Shield:     return L"Shield";');
cppLines.push('        case ItemCat::Helm:       return L"Helm";');
cppLines.push('        case ItemCat::Body:       return L"Body";');
cppLines.push('        case ItemCat::Gloves:     return L"Gloves";');
cppLines.push('        case ItemCat::Pants:      return L"Pants";');
cppLines.push('        case ItemCat::Ring:       return L"Ring";');
cppLines.push('        case ItemCat::Rune:       return L"Rune";');
cppLines.push('        case ItemCat::Gem:        return L"Gem";');
cppLines.push('        case ItemCat::Food:       return L"Food";');
cppLines.push('        case ItemCat::Consumable: return L"Consumable";');
cppLines.push('        case ItemCat::Material:   return L"Material";');
cppLines.push('        case ItemCat::Tool:       return L"Tool";');
cppLines.push('        case ItemCat::Recipe:     return L"Recipe";');
cppLines.push('        case ItemCat::Housing:    return L"Housing";');
cppLines.push('        default:                  return L"Other";');
cppLines.push('    }');
cppLines.push('}');
cppLines.push('');
cppLines.push('const wchar_t* AffixTypeNameZh(uint8_t enchType) noexcept {');
cppLines.push('    switch (enchType) {');
cppLines.push('        case 0:  return L"常规";');
cppLines.push('        case 1:  return L"增益";');
cppLines.push('        case 2:  return L"负面";');
cppLines.push('        case 3:  return L"刻面";');
cppLines.push('        case 4:  return L"独特";');
cppLines.push('        case 5:  return L"宝石";');
cppLines.push('        case 6:  return L"特质";');
cppLines.push('        default: return L"其他";');
cppLines.push('    }');
cppLines.push('}');
cppLines.push('');
cppLines.push('const wchar_t* AffixTypeNameEn(uint8_t enchType) noexcept {');
cppLines.push('    switch (enchType) {');
cppLines.push('        case 0:  return L"Standard";');
cppLines.push('        case 1:  return L"Buff";');
cppLines.push('        case 2:  return L"Curse";');
cppLines.push('        case 3:  return L"Facet";');
cppLines.push('        case 4:  return L"Unique";');
cppLines.push('        case 5:  return L"Gem";');
cppLines.push('        case 6:  return L"Trait";');
cppLines.push('        default: return L"Other";');
cppLines.push('    }');
cppLines.push('}');
cppLines.push('');
cppLines.push('} // namespace nrfw');
cppLines.push('');

fs.writeFileSync(outHppPath, hpp, 'utf8');
fs.writeFileSync(outCppPath, cppLines.join('\n'), 'utf8');

console.log(`Generated ${outHppPath} and ${outCppPath}`);
console.log(`Items: ${items.length} (JSONL matched: ${itemMetaByGuid.size}, unique: ${uniqueItemCount}, non-stackable in stackable cats: ${nonStackableInStackCat}), Affixes: ${affixes.length} (localized Chinese: ${localizedZhCount}, remaining dupes ZH=${remainingDupesZh}, EN=${remainingDupesEn})`);
