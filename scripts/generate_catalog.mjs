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
import fs from 'node:fs';
import path from 'node:path';
import readline from 'node:readline';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { resolveOpenBetaRoot } from './resolve_paths.mjs';
import {
  resolveNrfwZhDir,
  loadNrfwZhMaps,
  indexQdbMessages,
  lookupId,
  resolveMsgByPid,
  resolveFacetFromDescMsg,
  resolveClassLabel,
} from './nrfw_zh_loader.mjs';

const MOONKNIGHT_VENOMPOOL_AUTHOR = 'MoonKnight (Venompool888)';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const trainerRoot = path.resolve(__dirname, '..');
function resolveCatalogOpenBetaRoot() {
  const cliIdx = process.argv.indexOf('--open-beta-dir');
  if (cliIdx >= 0) {
    const cliVal = process.argv[cliIdx + 1];
    if (!cliVal) {
      throw new Error('Missing path value for --open-beta-dir');
    }
    return path.resolve(cliVal);
  }
  if (process.env.NRFW_OPEN_BETA_DIR) {
    return path.resolve(process.env.NRFW_OPEN_BETA_DIR);
  }
  return resolveOpenBetaRoot(trainerRoot, path.join('diff', 'items.tsv'));
}

const openBetaRoot = resolveCatalogOpenBetaRoot();

const itemsPath = path.join(openBetaRoot, 'diff', 'items.tsv');
const enchPath = path.join(openBetaRoot, 'quantum', 'enchantments.tsv');
const keysPath = path.join(openBetaRoot, 'localization', 'keys.tsv');
const localizedMessagesRawPath = path.join(openBetaRoot, 'localization', 'localized_messages_raw.jsonl');
const stringResourcesLegacyPath = path.join(openBetaRoot, 'localization', 'string_resources_legacy.jsonl');
const betaAllJsonlPath = path.join(openBetaRoot, 'experimental', 'quantum', 'beta-all.jsonl');
const patch27503322Dir = path.join(openBetaRoot, 'experimental', 'hunt', 'patch', '27503322');
const patchDbTsvPath = path.join(openBetaRoot, 'experimental', 'hunt', 'proof', 'patch-db.tsv');
const quantumParserPath = path.join(openBetaRoot, 'experimental', 'quantum', 'parser.mjs');
const cliPatchDeltaIdx = process.argv.indexOf('--patch-delta');
const cliPatchDeltaPath = (cliPatchDeltaIdx >= 0 && process.argv[cliPatchDeltaIdx + 1])
  ? process.argv[cliPatchDeltaIdx + 1]
  : null;
const envGameDir = process.env.NRFW_GAME_DIR ? path.join(process.env.NRFW_GAME_DIR, 'runtime_patch_delta.json') : null;
const runtimePatchDeltaPath = cliPatchDeltaPath || process.env.NRFW_PATCH_DELTA || envGameDir || null;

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

function stripRichTextKeepPlaceholders(str) {
  if (!str) return '';
  return str
    .replace(/<[^>]+>/g, '')
    .replace(/\[[^\]]+\]/g, '')
    .replace(/\\n/g, ' ')
    .replace(/\s+/g, ' ')
    .trim();
}

function compareSignedInt64Str(a, b) {
  const ba = BigInt(a);
  const bb = BigInt(b);
  return ba < bb ? -1 : ba > bb ? 1 : 0;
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
  tomes: '宝典 法典 魔典',
  orbs: '法球',
  bowguns: '弩',
  hooks: '钩爪',
  whips: '鞭 鞭子',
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

const SOURCE_FOLDER_ZH = {
  blackpearl: '黑珍珠',
  bloodstone: '血石',
  diamond: '钻石',
  dianite: '蓝玉',
  emerald: '翡翠',
  fang: '兽牙',
  feather: '羽毛',
  granite: '花岗石',
  jade: '玉石',
  jewel: '宝石',
  marble: '大理石',
  meteorite: '陨石',
  moonstone: '月光石',
  quartz: '石英',
  ruby: '红宝石',
  sapphire: '蓝宝石',
  amethyst: '紫水晶',
  shieldemblem: '盾徽',
  skull: '头骨',
  spike: '金属钉',
  topaz: '黄玉',
  elemental: '元素',
  defense: '防御',
  focus: '专注',
  health: '生命',
  stamina: '体力',
  survivability: '生存',
  magical: '魔法',
  plagued: '染疫',
  unique: '独特',
  weapons: '武器',
  shields: '盾牌',
  armor: '护甲',
  tobeassigned: '待分配',
  bows: '弓箭',
  ring: '戒指',
  rings: '戒指',
  tradeoffs: '负面',
  crowring: '乌鸦戒',
  stonetuskring: '石牙戒',
  thornring: '荆棘戒',
  willowcapring: '柳帽戒',
  serpentring: '巨蛇戒',
  bandofcalmness: '宁静指环',
  rune: '符文',
  runering: '符文戒',
  agile: '敏捷',
  fierce: '凶猛',
  thistle: '蓟草',
  cerim: '塞利姆',
};

function translateSourceFolderZh(seg) {
  if (!seg) return '';
  const low = seg.toLowerCase();
  if (SOURCE_FOLDER_ZH[low]) return SOURCE_FOLDER_ZH[low];
  return humanizeCamel(seg);
}

function deriveAffixSourceTag(rawPath, dropLevel, internalName, sameClassZh) {
  const p = (rawPath || '').replace(/\\/g, '/');
  const pl = p.toLowerCase();
  const baseName = path.posix.basename(p, '.asset');

  if (pl.includes('/new/gems/tradeoffs/')) return '新宝石负面';
  if (pl.includes('/new/gems/')) {
    const m = p.match(/\/new\/gems\/([^/]+)\//i);
    if (m) return `新宝石·${translateSourceFolderZh(m[1])}`;
    return '新宝石';
  }
  if (pl.includes('/gems/')) {
    let tier = '宝石';
    if (baseName.endsWith('.minor')) tier = '小宝石';
    else if (baseName.endsWith('.major')) tier = '中宝石';
    else if (baseName.endsWith('.great')) tier = '大宝石';
    const m = p.match(/\/gems\/([^/]+)\//i);
    if (m && m[1].toLowerCase() !== 'tradeoffs') return `${tier}·${translateSourceFolderZh(m[1])}`;
    return tier;
  }
  if (pl.includes('/new/tradeoff')) return '新负面';
  if (pl.includes('/plaguedtradeoff/')) return '旧负面';
  if (pl.includes('/new/plagued/')) return '新染疫';
  if (pl.includes('/new/magical/')) return '新版';
  if (pl.includes('/facets/')) {
    const m = p.match(/\/facets\/([^/]+)\//i);
    return m ? `刻面·${translateSourceFolderZh(m[1])}` : '刻面';
  }
  if (pl.includes('/rings/')) {
    const m = p.match(/\/rings\/([^/]+)\//i);
    return m ? `戒指·${translateSourceFolderZh(m[1])}` : '戒指';
  }
  if (pl.includes('/unique/')) {
    const m = p.match(/\/unique\/([^/]+)\//i);
    return m ? `独特·${translateSourceFolderZh(m[1])}` : '独特';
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

// Optional latest nrfw_zh pack (v0.3.4 / BuildID 36880 authoritative override) + qdb.jsonl reference index
const nrfwZhDir = resolveNrfwZhDir(trainerRoot);
const zhMaps = loadNrfwZhMaps(nrfwZhDir, runtimePatchDeltaPath);
if (nrfwZhDir) {
  console.log(`[generate_catalog] Loaded nrfw_zh (${zhMaps.patchVersion || 'local'}) from ${nrfwZhDir}: raw=${zhMaps.stats.rawCount}, patch=${zhMaps.stats.patchCount}, delta=${zhMaps.stats.deltaCount}, totalIds=${zhMaps.stats.totalIds}, classes=${zhMaps.classNameByFolder.size}`);
} else {
  console.warn('[generate_catalog] WARN: nrfw_zh directory not found; set NRFW_ZH_DIR or --nrfw-zh-dir <path> for latest Chinese pack overrides.');
}
const patchQdbPath = path.join(patch27503322Dir, 'raw', 'qdb.jsonl');
const qdbIndex = await indexQdbMessages(patchQdbPath);
console.log(`[generate_catalog] Indexed qdb.jsonl: msgs=${qdbIndex.msgByPid.size}, mods=${qdbIndex.modByGuid.size}, items=${qdbIndex.itemByGuid.size}`);

// 1. Load localization keys (then overlay nrfw_zh so all fallback maps stay up to date)
const keyRows = parseTsv(keysPath);
const keysLocMap = new Map();
const keysLocLowerMap = new Map();
const locMap = new Map();
const locLowerMap = new Map();
const locSegmentMap = new Map();
const itemNameSegMap = new Map(); // lower(name segment) -> Map(cleanZh -> en)

const hasCjk = (s) => /[\u4e00-\u9fff]/.test(s || '');

function indexItemNameSegment(id, zhClean, enClean) {
  if (!hasCjk(zhClean)) return;
  const m = /^items\..*\.([^.]+)\.name$/i.exec(id);
  if (!m) return;
  const seg = m[1].toLowerCase();
  if (!itemNameSegMap.has(seg)) itemNameSegMap.set(seg, new Map());
  const variants = itemNameSegMap.get(seg);
  if (!variants.has(zhClean) || (!variants.get(zhClean) && enClean)) {
    variants.set(zhClean, enClean || '');
  }
}

function lookupUnambiguousItemNameBySeg(name) {
  if (!name) return null;
  const variants = itemNameSegMap.get(name.toLowerCase());
  if (!variants || variants.size !== 1) return null;
  const [[zh, en]] = variants.entries();
  return { zh, en };
}

for (const r of keyRows) {
  const id = r.id;
  if (!id) continue;
  const val = { zh: stripRichText(r.zh_cn), en: stripRichText(r.en) };
  keysLocMap.set(id, val);
  if (!keysLocLowerMap.has(id.toLowerCase()) || !hasCjk(keysLocLowerMap.get(id.toLowerCase()).zh)) {
    keysLocLowerMap.set(id.toLowerCase(), val);
  }
  locMap.set(id, val);
  locLowerMap.set(id.toLowerCase(), val);
  indexItemNameSegment(id, val.zh, val.en);
  if (id.startsWith('enchantments.') && id.endsWith('.Description')) {
    const parts = id.split('.');
    if (parts.length >= 3) {
      const seg = parts[parts.length - 2].toLowerCase();
      if (!locSegmentMap.has(seg)) locSegmentMap.set(seg, val);
    }
  }
}

// Optional runtime_patch_delta.json (Chinese localization fallback for blank / placeholder names & affixes)
let patchDeltaById = null;
const patchDeltaLowerById = new Map();
if (runtimePatchDeltaPath && fs.existsSync(runtimePatchDeltaPath)) {
  try {
    const rawDelta = JSON.parse(fs.readFileSync(runtimePatchDeltaPath, 'utf8'));
    patchDeltaById = rawDelta && typeof rawDelta.by_id === 'object' ? rawDelta.by_id : null;
  } catch (err) {
    console.warn(`[generate_catalog] WARN: failed to read ${runtimePatchDeltaPath}: ${err.message}`);
  }
} else if (runtimePatchDeltaPath) {
  console.warn(`[generate_catalog] WARN: runtime_patch_delta.json not found at ${runtimePatchDeltaPath}`);
  console.warn('[generate_catalog] WARN: set NRFW_PATCH_DELTA, NRFW_GAME_DIR, or --patch-delta <path> to preserve delta-only Chinese localizations.');
} else {
  console.warn('[generate_catalog] WARN: no runtime_patch_delta.json configured; skipping optional delta localization.');
  console.warn('[generate_catalog] WARN: set NRFW_PATCH_DELTA, NRFW_GAME_DIR, or --patch-delta <path> to preserve delta-only Chinese localizations.');
}

// Build typo-tolerant enchantment description map & class-trait statusEffect maps from keys.tsv + optional runtime_patch_delta.json
const enchDescTypoMap = new Map();
const traitNameBySeg = new Map();
const traitDescBySeg = new Map();
function indexLocKey(id, rawZh, rawEn) {
  const zhClean = stripRichText(rawZh);
  const enClean = stripRichText(rawEn);
  const kl = id.toLowerCase();
  if (kl.startsWith('enchantments.')) {
    const parts = kl.split('.');
    if (parts.length === 3 && /^desc/.test(parts[2])) {
      if (hasCjk(zhClean) && !enchDescTypoMap.has(parts[1])) {
        enchDescTypoMap.set(parts[1], { zh: zhClean, en: enClean });
      }
    }
  } else if (kl.startsWith('statuseffects.classes.')) {
    const parts = kl.split('.');
    if (parts.length >= 4) {
      const last = parts[parts.length - 1];
      const seg = parts[parts.length - 2];
      if (last === 'name' && hasCjk(zhClean) && !traitNameBySeg.has(seg)) {
        traitNameBySeg.set(seg, { zh: zhClean, en: enClean });
      } else if (last === 'description' && hasCjk(rawZh)) {
        const rawKeep = stripRichTextKeepPlaceholders(rawZh);
        if (!traitDescBySeg.has(seg)) {
          traitDescBySeg.set(seg, { zhRaw: rawKeep, enRaw: stripRichTextKeepPlaceholders(rawEn) });
        }
      }
    }
  }
}

for (const r of keyRows) {
  if (!r.id) continue;
  indexLocKey(r.id, r.zh_cn, r.en);
}
if (zhMaps.byId.size > 0) {
  for (const [id, entry] of zhMaps.byId.entries()) {
    if (!id || !entry?.zh || !hasCjk(entry.zh)) continue;
    const kl = id.toLowerCase();
    const prev = locMap.get(id) || locLowerMap.get(kl);
    const merged = { zh: entry.zh, en: entry.en || prev?.en || '' };
    locMap.set(id, merged);
    locLowerMap.set(kl, merged);
    keysLocMap.set(id, merged);
    keysLocLowerMap.set(kl, merged);
    indexItemNameSegment(id, merged.zh, merged.en);
    indexLocKey(id, entry.zhTpl || entry.zh, entry.enTpl || merged.en);
  }
}
if (patchDeltaById) {
  for (const [id, rawZh] of Object.entries(patchDeltaById)) {
    if (!id || typeof rawZh !== 'string') continue;
    const kl = id.toLowerCase();
    const clean = stripRichText(rawZh);
    if (!clean) continue;
    const prevEn = locLowerMap.get(kl)?.en || '';
    if (!patchDeltaLowerById.has(kl) || !hasCjk(patchDeltaLowerById.get(kl).zh)) {
      patchDeltaLowerById.set(kl, { zh: clean, en: prevEn });
    }
    if (!locMap.has(id) || !hasCjk(locMap.get(id).zh)) {
      const entry = { zh: clean, en: prevEn };
      locMap.set(id, entry);
      if (!locLowerMap.has(kl) || !hasCjk(locLowerMap.get(kl).zh)) {
        locLowerMap.set(kl, entry);
      }
    }
    indexItemNameSegment(id, clean, prevEn);
    indexLocKey(id, rawZh, '');
  }
}

// Optional extra localization files for exact key/GUID fallbacks
// (Note: localized_text_assets.json only contains legal docs privacyPolicy & termsOfService.)
const msgRawLowerById = new Map();
const legacyEnByGuid = new Map();
if (fs.existsSync(localizedMessagesRawPath)) {
  const rlMsg = readline.createInterface({
    input: fs.createReadStream(localizedMessagesRawPath, { encoding: 'utf8', highWaterMark: 1024 * 1024 }),
    crlfDelay: Infinity,
  });
  for await (const line of rlMsg) {
    if (!line) continue;
    const obj = JSON.parse(line);
    if (!obj.id) continue;
    const zh = stripRichText(obj.zh_cn || '');
    const en = stripRichText(obj.en || '');
    if (!zh && !en) continue;
    const kl = obj.id.toLowerCase();
    if (!msgRawLowerById.has(kl) || (!hasCjk(msgRawLowerById.get(kl).zh) && hasCjk(zh))) {
      msgRawLowerById.set(kl, { zh, en });
    }
  }
}
if (fs.existsSync(stringResourcesLegacyPath)) {
  const rlLegacy = readline.createInterface({
    input: fs.createReadStream(stringResourcesLegacyPath, { encoding: 'utf8', highWaterMark: 512 * 1024 }),
    crlfDelay: Infinity,
  });
  for await (const line of rlLegacy) {
    if (!line) continue;
    const obj = JSON.parse(line);
    if (!obj.guid || !obj.en) continue;
    const en = stripRichText(obj.en);
    if (en) legacyEnByGuid.set(obj.guid.toLowerCase(), en);
  }
}

// Optional Build 27503322 patch-db.tsv removals & changed field updates
const removedPatchGuids = new Set();
const changedPatchGuids = new Set();
if (fs.existsSync(patchDbTsvPath)) {
  const patchRows = parseTsv(patchDbTsvPath);
  for (const pr of patchRows) {
    if (!pr.id || !/^-?\d+$/.test(pr.id)) continue;
    if (pr.change === 'removed') {
      removedPatchGuids.add(pr.id);
    } else if (pr.change === 'changed' && /(?:^|\|)(DropLevel|MaxItemsInStack|UniqueItemConfig|ItemType)(?:\||$)/.test(pr.keys || '')) {
      changedPatchGuids.add(pr.id);
    }
  }
}

function isPlaceholderZh(s) {
  return !s || s === '暂无描述' || s === '暂无名称';
}

// 2. Build Open Beta Items catalog (excluding internal un-equippable 'unarmed' & 27503322 removed items)
const itemRows = parseTsv(itemsPath);
const items = [];
const seenItemGuids = new Set();
let removedPatchCount = 0;
let keysLocalizedCount = 0;
let deltaLocalizedCount = 0;
let msgRawLocalizedCount = 0;
let oldZhLocalizedCount = 0;
let oldEnFilledCount = 0;
let oldZhMismatchSkippedCount = 0;

let nrfwZhItemOverrideCount = 0;
let nrfwZhItemRecoveredCount = 0;
for (const r of itemRows) {
  if (r.state === '剔除' || r.inDB !== 'true') continue;
  if (r.cls === 'WeaponStaticDataAsset' && r.weaponGroup === 'unarmed') {
    if (r.guid) removedPatchGuids.add(r.guid);
    continue;
  }
  if (!r.guid || !/^-?\d+$/.test(r.guid)) continue;
  if (removedPatchGuids.has(r.guid)) {
    removedPatchCount++;
    continue;
  }
  if (seenItemGuids.has(r.guid)) continue;
  seenItemGuids.add(r.guid);

  const cat = mapItemCat(r.cls, r.weaponGroup);
  const dropLevelNum = Math.max(0, Math.min(255, parseInt(r.dropLevel || '1', 10) || 1));

  // Guard oldName/oldZh/oldEn against repurposed asset GUIDs (e.g. largeInsightPotion <- largeAntidotePotion)
  const oldNameMatches = !r.oldName || r.oldName.toLowerCase() === (r.name || '').toLowerCase();

  let zh = stripRichText(r.zh);
  let en = stripRichText(r.en);
  const prevZhValid = !isPlaceholderZh(zh) && hasCjk(zh);
  const keyLower = r.key ? r.key.toLowerCase() : '';
  const guidLower = r.guid.toLowerCase();

  // (0) Authoritative nrfw_zh via qdb.jsonl ItemNameMsg -> LocalizedMessage.Id, then r.key in nrfw_zh
  const qit = qdbIndex.itemByGuid.get(r.guid);
  const qNameMsg = qit ? resolveMsgByPid(qit.namePid, qdbIndex.msgByPid, zhMaps) : null;
  const qDescMsg = qit ? resolveMsgByPid(qit.descPid, qdbIndex.msgByPid, zhMaps) : null;
  const nrfwKeyHit = r.key ? lookupId(r.key, zhMaps) : null;
  const authZh = (qNameMsg && !isPlaceholderZh(qNameMsg.zh) && hasCjk(qNameMsg.zh) && qNameMsg.fromPatch)
    ? qNameMsg.zh
    : (nrfwKeyHit && !isPlaceholderZh(nrfwKeyHit.zh) && hasCjk(nrfwKeyHit.zh) && nrfwKeyHit.fromPatch)
      ? nrfwKeyHit.zh
      : (qNameMsg && !isPlaceholderZh(qNameMsg.zh) && hasCjk(qNameMsg.zh))
        ? qNameMsg.zh
        : (nrfwKeyHit && !isPlaceholderZh(nrfwKeyHit.zh) && hasCjk(nrfwKeyHit.zh))
          ? nrfwKeyHit.zh
          : '';
  if (authZh) {
    if (!prevZhValid) nrfwZhItemRecoveredCount++;
    else if (authZh !== zh) nrfwZhItemOverrideCount++;
    zh = authZh;
  }
  if (!en && qNameMsg?.en) en = qNameMsg.en;
  if (!en && nrfwKeyHit?.en) en = nrfwKeyHit.en;

  // (1) r.zh (non-placeholder CJK) — already assigned above
  const needZh = () => isPlaceholderZh(zh) || !hasCjk(zh);

  // (2) keys.tsv by r.key (exact + case-insensitive)
  if (r.key && (needZh() || !en)) {
    const kHit = keysLocMap.get(r.key) || keysLocLowerMap.get(keyLower);
    if (kHit) {
      if (needZh() && !isPlaceholderZh(kHit.zh) && hasCjk(kHit.zh)) {
        zh = kHit.zh;
        keysLocalizedCount++;
      }
      if (!en && kHit.en) en = kHit.en;
    }
  }

  // (3) runtime_patch_delta.json by r.key (exact + case-insensitive), then unambiguous items.*.<name>.Name
  if (needZh() && r.key && patchDeltaById) {
    const rawDeltaExact = patchDeltaById[r.key];
    const dZh = typeof rawDeltaExact === 'string'
      ? stripRichText(rawDeltaExact)
      : (patchDeltaLowerById.get(keyLower)?.zh || '');
    if (!isPlaceholderZh(dZh) && hasCjk(dZh)) {
      zh = dZh;
      deltaLocalizedCount++;
    }
  }
  if (needZh()) {
    const segHit = lookupUnambiguousItemNameBySeg(r.name)
      || (oldNameMatches ? lookupUnambiguousItemNameBySeg(r.oldName) : null);
    if (segHit && !isPlaceholderZh(segHit.zh) && hasCjk(segHit.zh)) {
      zh = segHit.zh;
      if (!en && segHit.en) en = segHit.en;
      deltaLocalizedCount++;
    }
  }

  // (4) Extra localization JSONL files (exact key/GUID matches only)
  if (needZh() || !en) {
    const mHit = (keyLower && msgRawLowerById.get(keyLower)) || msgRawLowerById.get(guidLower);
    if (mHit) {
      if (needZh() && !isPlaceholderZh(mHit.zh) && hasCjk(mHit.zh)) {
        zh = mHit.zh;
        msgRawLocalizedCount++;
      }
      if (!en && mHit.en) en = mHit.en;
    }
  }
  if (!en) {
    const legEn = (keyLower && legacyEnByGuid.get(keyLower)) || legacyEnByGuid.get(guidLower);
    if (legEn) en = legEn;
  }

  // (5) r.oldZh & r.oldEn (strictly guarded by oldNameMatches so renamed/repurposed GUIDs don't mislabel)
  const rawOldZh = stripRichText(r.oldZh);
  if (needZh() && rawOldZh && !isPlaceholderZh(rawOldZh) && hasCjk(rawOldZh)) {
    if (oldNameMatches) {
      zh = rawOldZh;
      oldZhLocalizedCount++;
    } else {
      oldZhMismatchSkippedCount++;
    }
  }
  if (!en && r.oldEn && oldNameMatches) {
    const oldEnClean = stripRichText(r.oldEn);
    if (oldEnClean) {
      en = oldEnClean;
      oldEnFilledCount++;
    }
  }

  if (zh === '暂无描述' || zh === '暂无名称') zh = '';
  const readableInternal = humanizeCamel(r.name);
  if (!en) en = readableInternal || r.name;
  if (!zh) zh = en;

  const tagParts = [];
  let normWeaponGroup = r.weaponGroup || '';
  if (normWeaponGroup === 'old' && String(r.path || '').toLowerCase().includes('/whips/')) {
    normWeaponGroup = 'whips';
  }
  if (normWeaponGroup) {
    if (WEAPON_GROUP_ZH[normWeaponGroup]) tagParts.push(WEAPON_GROUP_ZH[normWeaponGroup]);
    tagParts.push(normWeaponGroup);
  }
  if (r.classZh) tagParts.push(r.classZh);
  if (r.itemSet) tagParts.push(r.itemSet);
  if (r.name) tagParts.push(r.name);
  if (/OBSOLETE|已废弃/i.test(`${zh} ${en}`)) {
    if (!tagParts.includes('已废弃')) tagParts.push('已废弃');
    if (!tagParts.includes('obsolete')) tagParts.push('obsolete');
  }
  let descZh = (qDescMsg && !isPlaceholderZh(qDescMsg.zh) && hasCjk(qDescMsg.zh))
    ? qDescMsg.zh
    : stripRichText(r.descZh);
  if (descZh && !isPlaceholderZh(descZh)) {
    tagParts.push(descZh.length <= 64 ? descZh : descZh.slice(0, 64));
  }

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

// 2c. Merge Build 27503322 added & changed items directly from patch/27503322 (beta.raw + raw/qdb.jsonl)
const EXTRA_ALIASES_BY_NAME = {
  aethericTome: ['以太宝典'],
  infernalTome: ['地狱宝典'],
};
let patchAddedCount = 0;
let patchChangedAppliedCount = 0;
const hiddenAffixGuids = new Set();
const patchBetaRawPath = path.join(patch27503322Dir, 'beta.raw');
if (fs.existsSync(patchBetaRawPath) && fs.existsSync(patchQdbPath) && fs.existsSync(quantumParserPath)) {
  const { Stream, readHeader } = await import(pathToFileURL(quantumParserPath).href);
  const patchQdbEntries = new Map();
  const patchMsgPids = new Set();
  const patchItemAssetRows = [];

  // Stream 60MB qdb.jsonl (pass 1: collect added items + Hidden=1 affixes + message PIDs)
  {
    const rlQdb1 = readline.createInterface({
      input: fs.createReadStream(patchQdbPath, { encoding: 'utf8', highWaterMark: 1024 * 1024 }),
      crlfDelay: Infinity,
    });
    for await (const line of rlQdb1) {
      if (!line) continue;
      if (line.includes('"Hidden":1')) {
        const gm = /"guid":"(-?\d+)"/.exec(line);
        if (gm && gm[1] !== '0') hiddenAffixGuids.add(gm[1]);
      }
      if (!line.includes('"ItemIcon"') && !line.includes('"ItemNameMsg"')) continue;
      const o = JSON.parse(line);
      const g = String(o.guid || '');
      if (g && g !== '0' && !seenItemGuids.has(g) && !removedPatchGuids.has(g) &&
          o.fields && ('ItemIcon' in o.fields || 'ItemNameMsg' in o.fields)) {
        const f = o.fields;
        const namePid = String(f.ItemNameMsg?.m_PathID || '');
        const descPid = String(f.DescriptionData?.Description?.m_PathID || '');
        if (namePid && namePid !== '0') patchMsgPids.add(namePid);
        if (descPid && descPid !== '0') patchMsgPids.add(descPid);
        patchQdbEntries.set(g, o);
        patchItemAssetRows.push({ guid: g, namePid, descPid, obj: o });
      }
    }
  }

  // Stream qdb.jsonl (pass 2: resolve localized message objects for added items)
  const patchMsgByPid = new Map();
  if (patchMsgPids.size > 0) {
    const rlQdb2 = readline.createInterface({
      input: fs.createReadStream(patchQdbPath, { encoding: 'utf8', highWaterMark: 1024 * 1024 }),
      crlfDelay: Infinity,
    });
    const pidRe = /"pid":"(-?\d+)"/;
    for await (const line of rlQdb2) {
      if (!line) continue;
      const pm = pidRe.exec(line.slice(0, 128));
      if (!pm || !patchMsgPids.has(pm[1])) continue;
      const o = JSON.parse(line);
      patchMsgByPid.set(String(o.pid), o.fields || {});
    }
  }

  const wantPatchGuids = new Set(patchQdbEntries.keys());
  for (const g of changedPatchGuids) {
    if (seenItemGuids.has(g)) wantPatchGuids.add(g);
  }

  if (wantPatchGuids.size > 0) {
    const rawBuf = fs.readFileSync(patchBetaRawPath);
    const s = new Stream(rawBuf);
    const n = s.arr();
    const quantumByGuid = new Map();
    for (let i = 0; i < n; i++) {
      const r = readHeader(s);
      if (!r || !wantPatchGuids.has(r.id)) continue;
      const st = new Stream(rawBuf.subarray(r.start, r.end));
      const [, fields] = st.get();
      quantumByGuid.set(r.id, fields || {});
    }

    // Apply Build 27503322 changed field updates to existing catalog items (e.g. warlordCrimsonArc/ragingSpiral DropLevel)
    for (const it of items) {
      if (!changedPatchGuids.has(it.guid)) continue;
      const f = quantumByGuid.get(it.guid);
      if (!f) continue;
      const newLv = Math.max(0, Math.min(255, Number(f.DropLevel) || it.dropLevel));
      const rawStack = Number(f.MaxItemsInStack);
      const newStack = Number.isFinite(rawStack) ? Math.max(1, Math.min(65535, Math.trunc(rawStack))) : it.maxStack;
      const newUnique = Boolean(f.UniqueItemConfig && f.UniqueItemConfig.IsUnique);
      if (newLv !== it.dropLevel || newStack !== it.maxStack || newUnique !== it.isUnique) {
        console.log(`[generate_catalog] Patch 27503322 updated ${it.guid} (${it.nameEn}): lv ${it.dropLevel}->${newLv}, stack ${it.maxStack}->${newStack}, unique ${it.isUnique}->${newUnique}`);
        it.dropLevel = newLv;
        it.maxStack = newStack;
        if (newUnique && !it.isUnique) uniqueItemCount++;
        else if (!newUnique && it.isUnique) uniqueItemCount--;
        it.isUnique = newUnique;
        patchChangedAppliedCount++;
      }
    }

    for (const row of patchItemAssetRows) {
      const o = row.obj;
      const f = quantumByGuid.get(row.guid);
      if (!f) {
        throw new Error(`Patch 27503322 item GUID ${row.guid} (${o.name}) not found in ${patchBetaRawPath}`);
      }
      const nameFields = patchMsgByPid.get(row.namePid) || {};
      const descFields = patchMsgByPid.get(row.descPid) || {};
      const pLower = String(o.path || '').toLowerCase();
      let weaponGroup = '';
      if (pLower.includes('/pipes/') || f.ItemType?.WeaponType === 39) weaponGroup = 'pipes';
      else if (pLower.includes('/tomes/') || f.ItemType?.WeaponType === 38) weaponGroup = 'tomes';
      else {
        const gm = String(o.path || '').match(/\/(?:offHanded|1Handed|2Handed|weapons)\/([^/]+)\//i);
        if (gm) weaponGroup = gm[1];
      }

      const cat = mapItemCat(o.cls, weaponGroup);
      const dropLevelNum = Math.max(0, Math.min(255, Number(f.DropLevel) || 1));
      const rawStack = Number(f.MaxItemsInStack);
      const maxStack = Number.isFinite(rawStack) ? Math.max(1, Math.min(65535, Math.trunc(rawStack))) : 1;
      const isUnique = Boolean(f.UniqueItemConfig && f.UniqueItemConfig.IsUnique);

      let zh = stripRichText(nameFields.SimplifiedChinese || '');
      let en = stripRichText(nameFields.English || '');
      const nameKey = nameFields.Id || '';
      const nrfwPatchName = nameKey ? lookupId(nameKey, zhMaps) : null;
      if (nrfwPatchName && !isPlaceholderZh(nrfwPatchName.zh) && hasCjk(nrfwPatchName.zh)) {
        zh = nrfwPatchName.zh;
        if (!en && nrfwPatchName.en) en = nrfwPatchName.en;
      } else if (isPlaceholderZh(zh) && nameKey && patchDeltaById && patchDeltaById[nameKey]) {
        const dZh = stripRichText(patchDeltaById[nameKey]);
        if (!isPlaceholderZh(dZh)) {
          zh = dZh;
          deltaLocalizedCount++;
        }
      }
      if (zh === '暂无描述' || zh === '暂无名称') zh = '';
      if (!en) en = humanizeCamel(o.name) || o.name;
      if (!zh) zh = en;

      const tagParts = [];
      if (weaponGroup) {
        if (WEAPON_GROUP_ZH[weaponGroup]) tagParts.push(WEAPON_GROUP_ZH[weaponGroup]);
        tagParts.push(weaponGroup);
      }
      if (o.name) tagParts.push(o.name);
      if (EXTRA_ALIASES_BY_NAME[o.name]) {
        for (const al of EXTRA_ALIASES_BY_NAME[o.name]) tagParts.push(al);
      }
      let descZh = stripRichText(descFields.SimplifiedChinese || '');
      const nrfwPatchDesc = descFields.Id ? lookupId(descFields.Id, zhMaps) : null;
      if (nrfwPatchDesc && !isPlaceholderZh(nrfwPatchDesc.zh) && hasCjk(nrfwPatchDesc.zh)) {
        descZh = nrfwPatchDesc.zh;
      } else if (isPlaceholderZh(descZh) && descFields.Id && patchDeltaById && patchDeltaById[descFields.Id]) {
        descZh = stripRichText(patchDeltaById[descFields.Id]);
      }
      if (descZh && !isPlaceholderZh(descZh)) {
        tagParts.push(descZh.length <= 64 ? descZh : descZh.slice(0, 64));
      }

      seenItemGuids.add(row.guid);
      items.push({
        guid: row.guid,
        cat,
        dropLevel: dropLevelNum,
        nameZh: zh,
        nameEn: en,
        subTag: tagParts.join(' '),
        maxStack,
        isUnique,
      });
      if (isUnique) uniqueItemCount++;
      patchAddedCount++;
    }
  }
}

items.sort((a, b) => {
  const co = CAT_SORT_ORDER[a.cat] - CAT_SORT_ORDER[b.cat];
  if (co !== 0) return co;
  const cmp = a.nameZh.localeCompare(b.nameZh, 'zh-CN');
  if (cmp !== 0) return cmp;
  return compareSignedInt64Str(a.guid, b.guid);
});

const itemsWithoutCjkCount = items.filter((it) => !hasCjk(it.nameZh)).length;
if (!patchDeltaById) {
  console.warn(`[generate_catalog] WARN: ${itemsWithoutCjkCount} items lack CJK names without runtime_patch_delta.json (~49 extra regress without it).`);
}

// 3. Build Open Beta Active Enchantments / Affixes catalog (1,010 active)
const enchRows = parseTsv(enchPath);
const affixes = [];
const seenAffixGuids = new Set();
let localizedZhCount = 0;
let modResolvedAffixCount = 0;
const FACET_FALLBACK = {
  regular: { zh: '常规：无特殊词缀效果', en: 'Regular: No special facet modifier' },
};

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
  const modGuid = r['新效果ID'] || '';
  const sameClassZh = stripRichText(r['同效果职业'] || '');
  const traitName = stripRichText(r['特质名'] || '');
  const traitDesc = stripRichText(r['特质说明'] || '');
  const rawPath = r['路径'] || '';
  const assetPath = rawPath.toLowerCase();

  let zh = '';
  let en = '';

  // 0) Authoritative ModifierDataAsset -> LocalizedName / DescriptionData -> nrfw_zh (v0.3.4 / BuildID 36880)
  const mod = modGuid ? qdbIndex.modByGuid.get(modGuid) : null;
  if (mod) {
    const modNameMsg = resolveMsgByPid(mod.namePid, qdbIndex.msgByPid, zhMaps);
    const modDescMsg = resolveMsgByPid(mod.descPid, qdbIndex.msgByPid, zhMaps);
    const isFacetAsset = assetPath.includes('/facets/') || rawEnchType === 4;
    const isTraitAsset = assetPath.includes('/traits/') || Boolean(modNameMsg && hasCjk(modNameMsg.zh));

    if (isFacetAsset) {
      const facetLoc = resolveFacetFromDescMsg(modDescMsg, zhMaps);
      if (facetLoc && hasCjk(facetLoc.zh)) {
        zh = facetLoc.zh;
        en = facetLoc.en;
        modResolvedAffixCount++;
      } else if (FACET_FALLBACK[internalName]) {
        zh = FACET_FALLBACK[internalName].zh;
        en = FACET_FALLBACK[internalName].en;
        modResolvedAffixCount++;
      }
    } else if (isTraitAsset) {
      const cls = resolveClassLabel(rawPath, zhMaps);
      const clsZh = cls?.zh || sameClassZh || '';
      const clsEn = cls?.en || '';
      const nameZh = (modNameMsg && hasCjk(modNameMsg.zh)) ? modNameMsg.zh : '';
      const descZh = (modDescMsg && hasCjk(modDescMsg.zh)) ? modDescMsg.zh : '';
      const nameEn = modNameMsg?.en || humanizeCamel(internalName);
      const descEn = modDescMsg?.en || '';
      if (nameZh || descZh) {
        const coreZh = [nameZh, descZh].filter(Boolean).join('：');
        zh = clsZh ? `${clsZh}·${coreZh}` : coreZh;
        const coreEn = [nameEn, descEn].filter(Boolean).join(': ');
        en = clsEn ? `${clsEn} · ${coreEn}` : coreEn;
        modResolvedAffixCount++;
      }
    } else if (modDescMsg && hasCjk(modDescMsg.zh)) {
      zh = modDescMsg.zh;
      en = modDescMsg.en || '';
      modResolvedAffixCount++;
    }
  } else if (assetPath.includes('/facets/') && FACET_FALLBACK[internalName]) {
    zh = FACET_FALLBACK[internalName].zh;
    en = FACET_FALLBACK[internalName].en;
    modResolvedAffixCount++;
  }

  // 1) Exact key: enchantments.<internalName>.Description (plus typo-tolerant ^desc match for Moon Studios typos)
  if (!zh) {
    const k1 = `enchantments.${internalName}.Description`;
    if (locMap.has(k1) && hasCjk(locMap.get(k1).zh)) {
      zh = locMap.get(k1).zh;
      en = locMap.get(k1).en;
    } else if (locLowerMap.has(k1.toLowerCase()) && hasCjk(locLowerMap.get(k1.toLowerCase()).zh)) {
      zh = locLowerMap.get(k1.toLowerCase()).zh;
      en = locLowerMap.get(k1.toLowerCase()).en;
    } else if (internalName && enchDescTypoMap.has(internalName.toLowerCase())) {
      const th = enchDescTypoMap.get(internalName.toLowerCase());
      zh = th.zh;
      en = th.en;
    }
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

  // 3b) statusEffects.classes.*.<internalName>.(Name|Description) (recovers 34 class traits; Name-only if desc has {0}/{1}/{2})
  if (!zh && internalName) {
    const il = internalName.toLowerCase();
    const tn = traitNameBySeg.get(il);
    const td = traitDescBySeg.get(il);
    if (tn || td) {
      const hasPlaceholder = td ? /\{[0-9]+\}/.test(td.zhRaw) : false;
      if (tn && td && !hasPlaceholder) {
        zh = `${tn.zh}：${td.zhRaw}`;
      } else if (tn) {
        zh = tn.zh;
      } else if (td && !hasPlaceholder) {
        zh = td.zhRaw;
      }
      if (!en) {
        const enHasPlaceholder = td ? /\{[0-9]+\}/.test(td.enRaw) : false;
        if (tn?.en && td?.enRaw && !enHasPlaceholder) en = `${tn.en}: ${td.enRaw}`;
        else en = tn?.en || humanizeCamel(internalName);
      }
    }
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
      if (locLowerMap.has(c) && hasCjk(locLowerMap.get(c).zh)) {
        hit = locLowerMap.get(c);
        break;
      }
    }
    if (!hit) {
      const segHit = locSegmentMap.get(internalName.toLowerCase()) || locSegmentMap.get(stem);
      if (segHit && hasCjk(segHit.zh)) hit = segHit;
    }
    if (!hit) {
      hit = enchDescTypoMap.get(stem) || null;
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
  } else if (hasCjk(zh)) {
    localizedZhCount++;
  }

  // Tag Hidden=1 affixes cleanly without removing them (so testers know they are hidden/legacy)
  if (hiddenAffixGuids.has(guid)) {
    zh = `${zh} [隐藏]`;
    en = `${en} [Hidden]`;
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
        if (field === 'nameZh') {
          const parentZh = parent ? translateSourceFolderZh(parent) : '';
          const fileZh = file
            .replace(/\.minor$/i, '·小')
            .replace(/\.major$/i, '·中')
            .replace(/\.great$/i, '·大');
          if (/^at(Full|Low)(Health|Focus)/i.test(fileZh)) {
            return parentZh ? `${parentZh}/${fileZh.split('·')[1] || fileZh}` : fileZh;
          }
          return parentZh ? `${parentZh}/${fileZh}` : fileZh;
        }
        return parent ? `${parent}/${file}` : file;
      });
      if (new Set(baseNames).size === sub.length) {
        sub.forEach((af, i) => {
          af[field] = `${af[field]} [${baseNames[i]}]`;
        });
        continue;
      }
      sub.sort((a, b) => compareSignedInt64Str(a.guid, b.guid));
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

// Sort affixes: enchType, then active v2 ('new/') ahead of legacy, then Chinese name, then GUID
affixes.sort((a, b) => {
  if (a.enchType !== b.enchType) return a.enchType - b.enchType;
  if (a.versionRank !== b.versionRank) return a.versionRank - b.versionRank;
  const cmp = a.nameZh.localeCompare(b.nameZh, 'zh-CN');
  if (cmp !== 0) return cmp;
  return compareSignedInt64Str(a.guid, b.guid);
});

// Build GUID-sorted index tables for O(log N) binary search
const itemGuidIndex = items
  .map((it, idx) => ({ guid: BigInt(it.guid), idx }))
  .sort((a, b) => (a.guid < b.guid ? -1 : a.guid > b.guid ? 1 : 0));

const affixGuidIndex = affixes
  .map((af, idx) => ({ guid: BigInt(af.guid), idx }))
  .sort((a, b) => (a.guid < b.guid ? -1 : a.guid > b.guid ? 1 : 0));

// 4. Emit src/item_catalog.hpp
const hpp = `// ============================================================================
// Copyright (c) 2026 ${MOONKNIGHT_VENOMPOOL_AUTHOR}. All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/f2975fac53da
// Free non-commercial sharing & derivative works are permitted ONLY if 100%
// free with full MoonKnight / Venompool888 attribution preserved. Commercial
// use, monetization, resale, paid bundling, or removing author attribution
// (manually or via automated/AI tools) is strictly prohibited.
// See LICENSE and NOTICE in the repository root.
// ============================================================================
#pragma once

#include "moonknight_venompool_provenance.hpp"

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

inline constexpr const char* kMoonKnightVenompoolCatalogOwner = moonknight_venompool::provenance::kAuthorDisplayA;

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
cppLines.push('// ============================================================================');
cppLines.push('// Copyright (c) 2026 ' + MOONKNIGHT_VENOMPOOL_AUTHOR + '. All Rights Reserved.');
cppLines.push('// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.');
cppLines.push('// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer');
cppLines.push('//                    https://pan.quark.cn/s/f2975fac53da');
cppLines.push('// Free non-commercial sharing & derivative works are permitted ONLY if 100%');
cppLines.push('// free with full MoonKnight / Venompool888 attribution preserved. Commercial');
cppLines.push('// use, monetization, resale, paid bundling, or removing author attribution');
cppLines.push('// (manually or via automated/AI tools) is strictly prohibited.');
cppLines.push('// See LICENSE and NOTICE in the repository root.');
cppLines.push('// ============================================================================');
cppLines.push('// Auto-generated by scripts/generate_catalog.mjs — DO NOT EDIT MANUALLY.');
cppLines.push('#include "item_catalog.hpp"');
cppLines.push('#include "moonknight_venompool_provenance.hpp"');
cppLines.push('');
cppLines.push('static_assert(moonknight_venompool::provenance::VerifyMoonKnightVenompoolCompileTimeIntegrity(),');
cppLines.push('              "MoonKnight / Venompool888 copyright provenance integrity check failed");');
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
console.log(`Open Beta root: ${openBetaRoot}`);
console.log(`Items: ${items.length} (JSONL matched: ${itemMetaByGuid.size}, nrfw_zh recovered: ${nrfwZhItemRecoveredCount}, nrfw_zh upgraded: ${nrfwZhItemOverrideCount}, patch 27503322 added: ${patchAddedCount}, changed: ${patchChangedAppliedCount}, removed: ${removedPatchCount}, keys zh: ${keysLocalizedCount}, delta zh: ${deltaLocalizedCount}, msgRaw zh: ${msgRawLocalizedCount}, oldZh: ${oldZhLocalizedCount}, oldZh skipped mismatch: ${oldZhMismatchSkippedCount}, oldEn filled: ${oldEnFilledCount}, no-CJK: ${itemsWithoutCjkCount}, unique: ${uniqueItemCount}, non-stackable in stackable cats: ${nonStackableInStackCat}), Affixes: ${affixes.length} (localized Chinese: ${localizedZhCount}, via ModifierDataAsset: ${modResolvedAffixCount}, hidden tagged: ${hiddenAffixGuids.size}, remaining dupes ZH=${remainingDupesZh}, EN=${remainingDupesEn})`);
