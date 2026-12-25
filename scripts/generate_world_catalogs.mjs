#!/usr/bin/env node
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
// Generates self-contained C++20 static world catalogs from read-only Open Beta
// research data (`open beta/atlas/whispers.tsv`, current Quantum world chunks)
// and verified specs (`docs/finley-world-memory-spec.md`,
// `docs/ui-overhaul-design-spec.md`), reusing canonical localized item names
// from `src/item_catalog.cpp`.

import fs from 'node:fs';
import path from 'node:path';
import { createHash } from 'node:crypto';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { resolveOpenBetaRoot } from './resolve_paths.mjs';
import { gameBuild, getSnapshotDir } from './quantum_snapshot.mjs';
import { ISOLA_BOUNDS, worldToMapUV } from '../web/shared/isola.js';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const trainerRoot = path.resolve(__dirname, '..');
const openBetaRoot = resolveOpenBetaRoot(trainerRoot, path.join('atlas', 'whispers.tsv'));

const whispersTsvPath = path.join(openBetaRoot, 'atlas', 'whispers.tsv');
const itemsTsvPath = path.join(openBetaRoot, 'diff', 'items.tsv');
const itemCatalogCppPath = path.join(trainerRoot, 'src', 'item_catalog.cpp');

const outFinleyHpp = path.join(trainerRoot, 'src', 'finley_catalog.hpp');
const outFinleyCpp = path.join(trainerRoot, 'src', 'finley_catalog.cpp');
const outWhisperHpp = path.join(trainerRoot, 'src', 'whisper_catalog.hpp');
const outWhisperCpp = path.join(trainerRoot, 'src', 'whisper_catalog.cpp');

function fmtFloat(n) {
  const s = Number(n).toFixed(6).replace(/0+$/, '').replace(/\.$/, '.0');
  return (s.includes('.') ? s : s + '.0') + 'f';
}

function escapeCppStr(s) {
  return String(s ?? '')
    .replace(/\\/g, '\\\\')
    .replace(/"/g, '\\"')
    .replace(/\r/g, '')
    .replace(/\n/g, ' ');
}

function cppW(s) {
  return `L"${escapeCppStr(s)}"`;
}

function cppA(s) {
  return `"${escapeCppStr(s)}"`;
}

function parseTsv(filePath) {
  const raw = fs.readFileSync(filePath, 'utf8').replace(/^\uFEFF/, '');
  const lines = raw.split(/\r?\n/).filter((l) => l.length > 0);
  const header = lines[0].split('\t').map((h) => h.trim());
  const rows = [];
  for (let i = 1; i < lines.length; i++) {
    const cols = lines[i].split('\t');
    const obj = {};
    for (let j = 0; j < header.length; j++) {
      obj[header[j]] = cols[j] ?? '';
    }
    rows.push(obj);
  }
  return rows;
}

function parseItemCatalogNames(cppPath) {
  const src = fs.readFileSync(cppPath, 'utf8');
  const map = new Map();
  const re = /\{(-?\d+)LL,\s*ItemCat::\w+,\s*\d+u,\s*L"((?:\\.|[^"\\])*)",\s*L"((?:\\.|[^"\\])*)"/g;
  let m;
  while ((m = re.exec(src)) !== null) {
    map.set(m[1], {
      zh: m[2].replace(/\\"/g, '"').replace(/\\\\/g, '\\'),
      en: m[3].replace(/\\"/g, '"').replace(/\\\\/g, '\\'),
    });
  }
  return map;
}

function buildItemKeyLookup(itemsTsvRows, catalogNames) {
  const byInternalName = new Map();
  for (const row of itemsTsvRows) {
    const internalName = (row.name || '').trim();
    const guid = (row.guid || '').trim();
    if (!internalName || !guid) continue;
    const cat = catalogNames.get(guid);
    const zh = cat ? cat.zh : (row.zh || internalName).trim();
    const en = cat ? cat.en : (row.en || internalName).trim();
    if (!byInternalName.has(internalName)) {
      byInternalName.set(internalName, { guid, zh, en });
    }
  }
  return byInternalName;
}

const REGION_EN = new Map([
  ['浅滩', 'The Shallows'],
  ['低地草甸', 'Lowland Meadows'],
  ['马林森林', 'Marin Woods'],
  ['圣城', 'Sacrament'],
  ['水手寨', "Mariner's Keep"],
  ['马林村', 'Marin Village'],
  ['欧尔班沼泽地', 'Orban Glades'],
  ['黑沟渠', 'The Black Trench'],
  ['无名山口', 'Nameless Pass'],
  ['灵魂洞窟', 'Spirit Cavern'],
  ['塞利姆试炼', 'Cerim Crucible'],
]);

const UNDERGROUND_WHISPER_IDS = new Set([
  -2018293617, // The Depths
  -278905769,  // Fungal Shrine
  1089132742,  // Central Chamber
  -1042668199, // Wine Cellar
]);

const INTERIOR_WHISPER_IDS = new Set([
  -129088767,  // Temple of Day and Night
  770685810,   // Iona's Cavern
  -1856199143, // Spirit Cavern
  -381559147,  // Crucible Atrium
  -2018293617, // The Depths
  -278905769,  // Fungal Shrine
  1089132742,  // Central Chamber
  -1042668199, // Wine Cellar
]);

// Keep the seven roaming indices and the trapped NPC at index 7 stable across builds.
// The old Sacrament sign was removed from the world and was never an NPC.
const FINLEY_SPOTS = [
  {
    index: 0,
    kind: 'Roaming',
    regionKey: 'coastTowerCellar',
    nameZh: '海岸塔楼地窖',
    nameEn: 'Coast Tower Cellar',
    regionZh: '浅滩',
    regionEn: 'The Shallows',
    landmarkTipZh: '室内子场景：从浅滩盐裔之塔低语旁进入海岸塔楼地窖（非主岛地表坐标）。',
    landmarkTipEn: 'Interior sub-scene: enter Coast Tower Cellar near Saltborn Tower Whisper (off-surface coords).',
    activityGuid: '376548066159491217',
    strategyGuid: '1015165448104751487',
    nuggetGuid: '511211720069402109',
    absentNuggetGuid: '3871635069952128357',
    bucketGuid: '581268553387099197',
    discoveryGuid: 1452441307,
    instanceGuid: 501759281,
    isUnderground: false,
    isInterior: true,
    nearestWhisperId: -1489989311, // Saltborn Tower (practical in-zone)
    questGateZh: '需先打开无名山口牢门 (OpenedCellDoor)',
    questGateEn: 'Requires OpenedCellDoor (bit 13)',
  },
  {
    index: 1,
    kind: 'Roaming',
    regionKey: 'fortress',
    nameZh: '空心塔',
    nameEn: 'Hollow Tower',
    regionZh: '水手寨',
    regionEn: "Mariner's Keep",
    landmarkTipZh: '位于水手寨空心塔内，同区低语为城墙；欧尔班沼泽地贤者之路直线距离更近。',
    landmarkTipEn: "Inside Hollow Tower in Mariner's Keep (in-zone: Ramparts; Euclidean nearest: Sage Road).",
    activityGuid: '2771703649680397047',
    strategyGuid: '760459493870653995',
    nuggetGuid: '1906651768021230497',
    absentNuggetGuid: '3931755184339423357',
    bucketGuid: '2880317228079829703',
    discoveryGuid: -1731632324,
    instanceGuid: 1950726854,
    isUnderground: false,
    isInterior: false,
    nearestWhisperId: -179666177, // Ramparts (in-zone)
    questGateZh: '需先打开无名山口牢门 (OpenedCellDoor)',
    questGateEn: 'Requires OpenedCellDoor (bit 13)',
  },
  {
    index: 2,
    kind: 'Roaming',
    regionKey: 'hills',
    nameZh: '树桩观景台',
    nameEn: 'Tree Stump Vista',
    regionZh: '低地草甸',
    regionEn: 'Lowland Meadows',
    landmarkTipZh: '哭泣姊妹之地低语东北约 45m 处树桩观景台，需完成「哭泣姊妹之地」任务。',
    landmarkTipEn: 'Tree Stump Vista ~45m from Weeping Sisters Whisper; requires The Weeping Sisters (State 2).',
    activityGuid: '2898907770652621118',
    strategyGuid: '2958805680832785148',
    nuggetGuid: '2189682490144022894',
    absentNuggetGuid: '2745609194721201692',
    bucketGuid: '381431796316547758',
    discoveryGuid: 1466563463,
    instanceGuid: -499711369,
    isUnderground: false,
    isInterior: false,
    nearestWhisperId: -962191321, // Weeping Sisters
    questGateZh: 'OpenedCellDoor 且「哭泣姊妹之地」State=2',
    questGateEn: 'OpenedCellDoor & The Weeping Sisters State=2',
  },
  {
    index: 3,
    kind: 'Roaming',
    regionKey: 'marinWoods',
    nameZh: '西河畔',
    nameEn: 'River West',
    regionZh: '马林森林',
    regionEn: 'Marin Woods',
    landmarkTipZh: '马林森林丰收之路低语以西河畔，需已开启「束缚之根」任务（State≠0）。',
    landmarkTipEn: 'West river bank in Marin Woods near Harvest Road Whisper; requires Roots That Bind State != 0.',
    activityGuid: '4426893602374120126',
    strategyGuid: '4336732561400294133',
    nuggetGuid: '4093943689864394893',
    absentNuggetGuid: '553721862867843113',
    bucketGuid: '1510553485035098350',
    discoveryGuid: 1643121852,
    instanceGuid: -293644614,
    isUnderground: false,
    isInterior: false,
    nearestWhisperId: 322230067, // Harvest Road (in-zone)
    questGateZh: 'OpenedCellDoor 且「束缚之根」State≠0',
    questGateEn: 'OpenedCellDoor & Roots That Bind State != 0',
  },
  {
    index: 4,
    kind: 'Roaming',
    regionKey: 'mountainPass',
    nameZh: '牢房顶部',
    nameEn: 'Prison Cells Top',
    regionZh: '无名山口',
    regionEn: 'Nameless Pass',
    landmarkTipZh: '采石场地牢低语东北约 66m 处牢房上层平台。',
    landmarkTipEn: 'Upper platform above the Nameless Pass prison cells (~66m from Quarry Dungeon Whisper).',
    activityGuid: '1289118062804936934',
    strategyGuid: '3670305881203591443',
    nuggetGuid: '4173005656894681450',
    absentNuggetGuid: '4610845813793505460',
    bucketGuid: '1212147073094509228',
    discoveryGuid: -132446440,
    instanceGuid: 681140124,
    isUnderground: false,
    isInterior: false,
    nearestWhisperId: -1654285070, // Quarry Dungeon
    questGateZh: '需先打开无名山口牢门 (OpenedCellDoor)',
    questGateEn: 'Requires OpenedCellDoor (bit 13)',
  },
  {
    index: 5,
    kind: 'Roaming',
    regionKey: 'outskirts',
    nameZh: '西水坝',
    nameEn: 'West Dam',
    regionZh: '欧尔班沼泽地',
    regionEn: 'Orban Glades',
    landmarkTipZh: '遗忘之桥低语西侧约 36m 处水坝边。',
    landmarkTipEn: 'West dam ledge ~36m west of Forgotten Bridge Whisper in Orban Glades.',
    activityGuid: '3160368793083571026',
    strategyGuid: '2258606905392256257',
    nuggetGuid: '3492985212848563290',
    absentNuggetGuid: '3711013542498602226',
    bucketGuid: '3415208550497569789',
    discoveryGuid: -1366894997,
    instanceGuid: -1227412652,
    isUnderground: false,
    isInterior: false,
    nearestWhisperId: -362347742, // Forgotten Bridge
    questGateZh: '需先打开无名山口牢门 (OpenedCellDoor)',
    questGateEn: 'Requires OpenedCellDoor (bit 13)',
  },
  {
    index: 6,
    kind: 'Roaming',
    regionKey: 'sewers',
    nameZh: 'B水室管道',
    nameEn: 'Water Room B Pipe',
    regionZh: '黑沟渠',
    regionEn: 'The Black Trench',
    landmarkTipZh: '地下场景：黑沟渠沟渠深处低语旁仅约 12m 的排水管口（非地表坐标）。',
    landmarkTipEn: 'Underground: drainage pipe ~12m from The Depths Whisper in The Black Trench (off-surface).',
    activityGuid: '2267560322600029653',
    strategyGuid: '1289547961474927293',
    nuggetGuid: '1176741379211814198',
    absentNuggetGuid: '1321503989075337224',
    bucketGuid: '2310863597902756591',
    discoveryGuid: 2021028465,
    instanceGuid: 134727951,
    isUnderground: true,
    isInterior: true,
    nearestWhisperId: -2018293617, // The Depths
    questGateZh: '需先打开无名山口牢门 (OpenedCellDoor)',
    questGateEn: 'Requires OpenedCellDoor (bit 13)',
  },
  {
    index: 7,
    kind: 'TrappedCell',
    regionKey: 'finleyCell',
    nameZh: '无名山口牢笼（被困）',
    nameEn: 'Prison Cell (Trapped)',
    regionZh: '无名山口',
    regionEn: 'Nameless Pass',
    landmarkTipZh: '首次营救前芬利被囚禁于此（山门低语约 98m），取得钥匙开门后解锁全部 7 个游荡点。',
    landmarkTipEn: 'Finley is jailed here before rescue (~98m from Mountain Gate Whisper). Open door to unlock roaming.',
    activityGuid: '0',
    strategyGuid: '0',
    nuggetGuid: '115852674209861048',
    absentNuggetGuid: '2781988687181444823',
    bucketGuid: '1275625491878746524',
    discoveryGuid: 0,
    instanceGuid: -2011526165,
    isUnderground: false,
    isInterior: false,
    nearestWhisperId: 1263933149, // Mountain Gate
    questGateZh: '未开门前常驻（bit 13 = 0）',
    questGateEn: 'Active before OpenedCellDoor (bit 13 = 0)',
  },
];

const ROTATION_GROUPS = new Map([
  ['FIXED', '0'],
  ['bannerRotation', '424188624313359738'],
  ['bowstringRotation', '880056098080619197'],
  ['clawRotation', '1483688469586787650'],
  ['eyeRotation', '2127103719896776151'],
  ['heartRotation', '2944277791651762357'],
  ['helmRotation', '2923851166265414765'],
  ['leftThumbRotation', '894991111194621549'],
  ['liverRotation', '3323433074765552873'],
  ['scabbardRotation', '2545305891413037523'],
  ['shackleRotation', '3608123957605679664'],
  ['tailRotation', '1005195307745479149'],
  ['toothRotation', '2487798139615137291'],
]);

const QUEST_GATES = new Map([
  ['', { zh: '无额外任务要求', en: 'None' }],
  ['weepingSisters', { zh: '哭泣姊妹之地 (State=2)', en: 'The Weeping Sisters (State=2)' }],
  ['rootsThatBind', { zh: '束缚之根 (State=2)', en: 'Roots That Bind (State=2)' }],
  ['faithAndFlame', { zh: '信仰与火焰 (State=2)', en: 'Faith and Flame (State=2)' }],
  ['ofRatsAndRaiders', { zh: '背叛者和袭击者 (State=2)', en: 'Of Rats and Raiders (State=2)' }],
  ['servantOfGod', { zh: '神之仆从 (State=2)', en: 'Servant of God (State=2)' }],
  ['3131458977587129349', { zh: '任务 3131458977587129349 (State=2)', en: 'Quest 3131458977587129349 (State=2)' }],
  ['808342364183199980', { zh: '任务 808342364183199980 (State=2)', en: 'Quest 808342364183199980 (State=2)' }],
  ['1766958918347347937', { zh: '任务 1766958918347347937 (State=2)', en: 'Quest 1766958918347347937 (State=2)' }],
  ['2050557723458152192', { zh: '任务 2050557723458152192 (State=2)', en: 'Quest 2050557723458152192 (State=2)' }],
]);

// All 39 TradeOfferDataAsset entries from finleyTradeOfferStock (1331714531556705775).
// 16 FIXED + 23 rotating across 12 groups (docs/finley-world-memory-spec.md §2.6).
const FINLEY_OFFERS = [
  ['FIXED', 'bannerToGlimmeringBulwark', '3598589797925450585', 'oddityBannerOfTheLoyalCrusader', 1, 'glimmeringBulwark', 1, '3131458977587129349'],
  ['FIXED', 'bowstringToLacqueredBow', '4144398374133991174', 'oddityBowstringOfTheForgottenDaughter', 1, 'laqueredBow', 1, 'weepingSisters'],
  ['FIXED', 'bowstringToProudLance', '1746013864660641936', 'oddityBowstringOfTheForgottenDaughter', 1, 'proudLance', 1, 'weepingSisters'],
  ['FIXED', 'clawToTheDawnNeverComes', '1111888845243402006', 'oddityClawOfTheMaw', 1, 'theDawnNeverComes', 1, '808342364183199980'],
  ['FIXED', 'helmToSinew', '673727325190280452', 'oddityHelmOfTheFallenCrusader', 1, 'sinew', 1, '1766958918347347937'],
  ['FIXED', 'helmToWindOfDeath', '4557566720097483624', 'oddityHelmOfTheFallenCrusader', 1, 'windOfDeath', 1, '1766958918347347937'],
  ['FIXED', 'leftThumbToCorpseSmearedBlade', '2157619624879572610', 'oddityLeftThumbOfTheFallenSoldier', 1, 'corpseSmearedBlade', 1, ''],
  ['FIXED', 'liverToBleedersDelight', '1644256474787004443', 'oddityLiverOfTheWretchedOne', 1, 'bleedersDelight', 1, 'faithAndFlame'],
  ['FIXED', 'liverToMidnightBlade', '1472933116302693274', 'oddityLiverOfTheWretchedOne', 1, 'midnightBlade', 1, 'faithAndFlame'],
  ['FIXED', 'scabbardToFalsteadsBarricade', '1407565566855571939', 'oddityScabbardOfTheSpurnedLeader', 1, 'falsteadsBarricade', 1, 'ofRatsAndRaiders'],
  ['FIXED', 'scabbardToFalsteadsFury', '2730309249973398496', 'oddityScabbardOfTheSpurnedLeader', 1, 'falsteadsFury', 1, 'ofRatsAndRaiders'],
  ['FIXED', 'shackleToFetidClub', '3416772788572064804', 'oddityShackleOfTheYoungerSibling', 1, 'fetidClub', 1, 'servantOfGod'],
  ['FIXED', 'shackleToHeartsDesire', '2174647602523251079', 'oddityShackleOfTheYoungerSibling', 1, 'heartsDesire', 1, 'servantOfGod'],
  ['FIXED', 'tailToBleedersDelight', '3609740788232235386', 'oddityTailOfTheGhoulishOne', 1, 'bleedersDelight', 1, 'faithAndFlame'],
  ['FIXED', 'toothToFallingSky', '356506153290803825', 'oddityToothOfTheNeglectedCustodian', 1, 'fallingSky', 1, 'rootsThatBind'],
  ['FIXED', 'toothToTarnishedWand', '2050570843980625369', 'oddityToothOfTheNeglectedCustodian', 1, 'tarnishedWand', 1, 'rootsThatBind'],
  ['bannerRotation', 'bannerToPlagueOfferingUnique', '3877527721965738269', 'oddityBannerOfTheLoyalCrusader', 1, 'plagueOfferingUnique', 1, '3131458977587129349'],
  ['bannerRotation', 'bannerToRadiantEmbers', '3159270704360273307', 'oddityBannerOfTheLoyalCrusader', 1, 'radiantEmber', 2, '3131458977587129349'],
  ['bowstringRotation', 'bowstringToFallenEmbers', '825240058231653300', 'oddityBowstringOfTheForgottenDaughter', 1, 'fallenEmber', 5, 'weepingSisters'],
  ['bowstringRotation', 'bowstringToSnakeRing', '2772279996463111666', 'oddityBowstringOfTheForgottenDaughter', 1, 'snakeRing', 1, 'weepingSisters'],
  ['clawRotation', 'clawToRingOfBrokenPromises', '3859538232432488887', 'oddityClawOfTheMaw', 1, 'ringOfBrokenPromises', 1, '808342364183199980'],
  ['clawRotation', 'clawToVoidEmbers', '377856042661712323', 'oddityClawOfTheMaw', 1, 'voidEmber', 5, '808342364183199980'],
  ['eyeRotation', 'eyeToRadiantEmbers', '979501511328498115', 'oddityEyeOfTheAdversary', 1, 'radiantEmber', 2, '2050557723458152192'],
  ['eyeRotation', 'eyeToVoidEmbers', '3446171258037535476', 'oddityEyeOfTheAdversary', 1, 'voidEmber', 5, '2050557723458152192'],
  ['heartRotation', 'heartToPlagueOfferingUnique', '1344805124009047103', 'oddityHeartOfTheTornDevotee', 1, 'plagueOfferingUnique', 1, '3131458977587129349'],
  ['heartRotation', 'heartToSublimeEmbers', '1446639979388412365', 'oddityHeartOfTheTornDevotee', 1, 'sublimeEmber', 2, '3131458977587129349'],
  ['helmRotation', 'helmToCorruptingEmbers', '3404065071791320709', 'oddityHelmOfTheFallenCrusader', 1, 'corruptingEmber', 5, '1766958918347347937'],
  ['helmRotation', 'helmToPlaguedRing', '3484228451633133192', 'oddityHelmOfTheFallenCrusader', 1, 'plaguedRing', 1, '1766958918347347937'],
  ['leftThumbRotation', 'leftThumbToGoldenBand', '1909169021981110220', 'oddityLeftThumbOfTheFallenSoldier', 1, 'goldenBand', 1, ''],
  ['liverRotation', 'liverToEssenceEmbers', '2263208159876615213', 'oddityLiverOfTheWretchedOne', 1, 'fallenEmber', 2, 'faithAndFlame'],
  ['liverRotation', 'liverToThistleRing', '2102616252404017858', 'oddityLiverOfTheWretchedOne', 1, 'thistleRing', 1, 'faithAndFlame'],
  ['scabbardRotation', 'scabbardToAwakeningEmbers', '2129226683303135912', 'oddityScabbardOfTheSpurnedLeader', 1, 'awakeningEmber', 5, 'ofRatsAndRaiders'],
  ['scabbardRotation', 'scabbardToScarletRing', '3371365048308961548', 'oddityScabbardOfTheSpurnedLeader', 1, 'scarletRing', 1, 'ofRatsAndRaiders'],
  ['shackleRotation', 'shackleToAwakeningEmbers', '1632512961351149892', 'oddityShackleOfTheYoungerSibling', 1, 'awakeningEmber', 5, 'servantOfGod'],
  ['shackleRotation', 'shackleToBattlecryRing', '3445177481446550771', 'oddityShackleOfTheYoungerSibling', 1, 'battlecryRing', 1, 'servantOfGod'],
  ['tailRotation', 'tailToCorruptingEmbers', '3341504553234003581', 'oddityTailOfTheGhoulishOne', 1, 'fallenEmber', 5, 'faithAndFlame'],
  ['tailRotation', 'tailToSerendipityRing', '1399314178636059374', 'oddityTailOfTheGhoulishOne', 1, 'serendipityRing', 1, 'faithAndFlame'],
  ['toothRotation', 'toothToFallenEmbers', '3447309275546306091', 'oddityToothOfTheNeglectedCustodian', 1, 'fallenEmber', 5, 'rootsThatBind'],
  ['toothRotation', 'toothToRingOfDetermination', '4200024699467041375', 'oddityToothOfTheNeglectedCustodian', 1, 'ringOfDetermination', 1, 'rootsThatBind'],
];

const COPYRIGHT_HEADER = `// ============================================================================
// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/f2975fac53da
// Free non-commercial sharing & derivative works are permitted ONLY if 100%
// free with full MoonKnight / Venompool888 attribution preserved. Commercial
// use, monetization, resale, paid bundling, or removing author attribution
// (manually or via automated/AI tools) is strictly prohibited.
// See LICENSE and NOTICE in the repository root.
// ============================================================================`;

// A Finley chunk number is a row index in this build, not a stable asset GUID.
// Resolve by instance ID and reject stale atlas markers before writing any output.
async function readWorldObjects(whispers) {
  const dir = getSnapshotDir(openBetaRoot);
  const parser = path.join(openBetaRoot, 'experimental', 'quantum', 'parser.mjs');
  const { Stream, readHeader } = await import(pathToFileURL(parser).href);
  const wanted = new Set(whispers.map(w => w.id));
  for (const spot of FINLEY_SPOTS) {
    wanted.add(spot.instanceGuid);
    if (spot.discoveryGuid) wanted.add(spot.discoveryGuid);
  }
  const found = new Map();
  const table = path.join(dir, 'beta-chunks.tsv');
  const tableHash = createHash('sha256').update(fs.readFileSync(table, 'utf8').replace(/\r\n/g, '\n')).digest('hex');
  if (tableHash !== 'e51129bfc722c30165544563d68962afec295dfc72b6dc2357836a5c43fab554') {
    throw new Error(`Unexpected world chunk table for Open Beta ${gameBuild}`);
  }
  const rows = parseTsv(table);
  const rawHash = createHash('sha256');
  const fd = fs.openSync(path.join(dir, 'beta-chunks.raw'), 'r');
  try {
    for (const row of rows) {
      const bytes = Buffer.allocUnsafe(Number(row.raw_size));
      if (fs.readSync(fd, bytes, 0, bytes.length, Number(row.raw_offset)) !== bytes.length) {
        throw new Error(`Incomplete world chunk ${row.index}`);
      }
      rawHash.update(bytes);
      const header = readHeader(new Stream(bytes), true);
      if (header.type !== 'ea7dc29bc89b4e189a6c4d699f9a03aa') continue; // GenericStorageData
      const stream = new Stream(bytes);
      const [, storage] = stream.get();
      if (stream.p !== bytes.length) throw new Error(`Invalid world chunk ${row.index}`);
      for (const [key, [, fields]] of Object.entries(storage.Items ?? {})) {
        const id = Number(JSON.parse(key).Value);
        if (!wanted.has(id)) continue;
        if (found.has(id)) throw new Error(`Ambiguous world object ${id}`);
        found.set(id, { fields, mapGuid: header.id, index: Number(row.index) });
      }
    }
  } finally {
    fs.closeSync(fd);
  }
  if (rawHash.digest('hex') !== 'da68e9719277fff4b2ec11ed9a4bb6bcec051be18a8c28c802771d2b96f7818b') {
    throw new Error(`Unexpected world export for Open Beta ${gameBuild}`);
  }
  for (const id of wanted) {
    if (!found.has(id)) throw new Error(`Missing world object ${id}`);
  }
  for (const w of whispers) {
    const { fields, mapGuid } = found.get(w.id);
    const p = fields.Position;
    if (w.mapGuid !== mapGuid || w.chunkGuid !== String(fields.ContainingChunk.Id.Value) ||
        w.isPrimary !== fields.IsPrimary || w.allowWarpToSacrament !== fields.AllowWarpToSacrament ||
        ![p.X, p.Y, p.Z].every((v, i) => Math.abs(v.RawValue / 65536 - [w.x, w.y, w.z][i]) < 0.001)) {
      throw new Error(`Whisper ${w.id} disagrees with Open Beta ${gameBuild}`);
    }
  }
  return found;
}

function resolveFinleySpot(spot, objects) {
  const { index, fields } = objects.get(spot.instanceGuid);
  const trigger = spot.discoveryGuid ? objects.get(spot.discoveryGuid) : null;
  const npc = spot.kind === 'Roaming' ? '1244250737715552569' : '1782403872403658997';
  if (String(fields.NpcData.Id.Value) !== npc || (trigger && trigger.index !== index)) {
    throw new Error(`Incorrect NPC or discovery trigger for ${spot.regionKey}`);
  }
  const fp = v => {
    if (!Number.isSafeInteger(v?.RawValue)) throw new Error(`Invalid position or angle for ${spot.regionKey}`);
    return Math.round(v.RawValue * 1000 / 65536) / 1000;
  };
  const p = fields.Position;
  const d = trigger ? trigger.fields.Position : p;
  return { ...spot, chunkGuid: trigger ? index : 0,
    x: fp(p.X), y: fp(p.Y), z: fp(p.Z), rot: fp(fields.Rotation),
    dx: fp(d.X), dy: fp(d.Y), dz: fp(d.Z) };
}

async function main() {
  const whisperRows = parseTsv(whispersTsvPath);
  const itemRows = parseTsv(itemsTsvPath);
  const catalogNames = parseItemCatalogNames(itemCatalogCppPath);
  const itemLookup = buildItemKeyLookup(itemRows, catalogNames);

  // Filter strictly to active ("main") Open Beta Whispers.
  const activeWhispers = whisperRows
    .filter((r) => (r.chunkStatus || '').trim() === 'main')
    .map((r) => {
      const id = Number(r.id);
      if (!Number.isInteger(id)) throw new Error(`Invalid Whisper id: ${r.id}`);
      const regionZh = (r.region || '').trim();
      const regionEn = REGION_EN.get(regionZh);
      if (!regionEn) throw new Error(`Unknown Whisper region: ${regionZh}`);
      const x = Number(r.x);
      const y = Number(r.y);
      const z = Number(r.z);
      const { u, v } = worldToMapUV(x, z);
      return {
        id,
        nameZh: (r.name || '').trim(),
        nameEn: (r.en || '').trim(),
        regionZh,
        regionEn,
        x, y, z,
        mapU: u,
        mapV: v,
        isUnderground: UNDERGROUND_WHISPER_IDS.has(id),
        isInterior: INTERIOR_WHISPER_IDS.has(id),
        isPrimary: String(r.primary).trim().toLowerCase() === 'true',
        allowWarpToSacrament: String(r.allowWarpToSacrament).trim().toLowerCase() === 'true',
        isActive: true,
        mapGuid: (r.mapGuid || '0').trim() || '0',
        chunkGuid: (r.chunk || '0').trim() || '0',
        condition: (r.condition || '').trim(),
      };
    });

  if (activeWhispers.length !== 31) {
    throw new Error(`Expected 31 active Whispers, got ${activeWhispers.length}`);
  }

  // Sort deterministically by regionEn, then primary desc, then nameEn.
  activeWhispers.sort((a, b) => {
    const r = a.regionEn.localeCompare(b.regionEn);
    if (r !== 0) return r;
    if (a.isPrimary !== b.isPrimary) return a.isPrimary ? -1 : 1;
    return a.nameEn.localeCompare(b.nameEn);
  });

  const whisperIdSet = new Set(activeWhispers.map((w) => w.id));
  const worldObjects = await readWorldObjects(activeWhispers);
  for (const spot of FINLEY_SPOTS) {
    if (!whisperIdSet.has(spot.nearestWhisperId)) {
      throw new Error(`Spot ${spot.regionKey} references unknown Whisper id ${spot.nearestWhisperId}`);
    }
  }

  // Resolve all 39 Finley barter offers against item_catalog.cpp & items.tsv.
  const resolvedOffers = FINLEY_OFFERS.map(([groupKey, offerKey, offerGuid, costKey, costCount, rewardKey, rewardCount, questKey]) => {
    const groupGuid = ROTATION_GROUPS.get(groupKey);
    if (groupGuid === undefined) throw new Error(`Unknown rotation group: ${groupKey}`);
    const costItem = itemLookup.get(costKey);
    if (!costItem) throw new Error(`Missing cost item in items.tsv: ${costKey}`);
    const rewardItem = itemLookup.get(rewardKey);
    if (!rewardItem) throw new Error(`Missing reward item in items.tsv: ${rewardKey}`);
    const gate = QUEST_GATES.get(questKey);
    if (!gate) throw new Error(`Unknown quest gate key: ${questKey}`);
    return {
      offerGuid,
      rotationGroupGuid: groupGuid,
      offerKey,
      rotationGroupKey: groupKey,
      isFixed: groupKey === 'FIXED',
      costItemGuid: costItem.guid,
      costItemNameZh: costItem.zh,
      costItemNameEn: costItem.en,
      costCount,
      rewardItemGuid: rewardItem.guid,
      rewardItemNameZh: rewardItem.zh,
      rewardItemNameEn: rewardItem.en,
      rewardCount,
      questGateZh: gate.zh,
      questGateEn: gate.en,
    };
  });

  if (resolvedOffers.length !== 39) {
    throw new Error(`Expected 39 Finley offers, got ${resolvedOffers.length}`);
  }

  // --- Emit src/finley_catalog.hpp ---
  const finleyHpp = `${COPYRIGHT_HEADER}
#pragma once

// Auto-generated by scripts/generate_world_catalogs.mjs — DO NOT EDIT MANUALLY.
// Self-contained static catalog for Finley roaming spots (7), trapped cell,
// and 39 barter offers (16 fixed + 23 rotating across 12 rotation groups),
// plus the calibrated Isola Sacra (X,Z) <-> (U,V) mapping.
// Zero dependencies on trainer_api.hpp.

#include "moonknight_venompool_provenance.hpp"

#include <cstddef>
#include <cstdint>

namespace nrfw {

inline constexpr const char* kMoonKnightVenompoolFinleyCatalogOwner =
    moonknight_venompool::provenance::kAuthorDisplayA;

// Exact Unity isolaSacra_ortho crop, columns 1..4 and rows 3..0 (web/shared/isola.js).
inline constexpr int   kIsolaMapPixels  = ${ISOLA_BOUNDS.pixels};
inline constexpr float kIsolaMapMinX    = ${fmtFloat(ISOLA_BOUNDS.minX)};
inline constexpr float kIsolaMapMaxZ    = ${fmtFloat(ISOLA_BOUNDS.maxZ)};
inline constexpr float kIsolaMapSpan    = ${fmtFloat(ISOLA_BOUNDS.span)};
inline constexpr float kIsolaMapScale   = 1.0f / kIsolaMapSpan;
inline constexpr float kIsolaMapOffsetU = -kIsolaMapMinX / kIsolaMapSpan;
inline constexpr float kIsolaMapOffsetV = kIsolaMapMaxZ / kIsolaMapSpan;

inline void ProjectWorldToMapUv(float x, float z, float& outU, float& outV) noexcept {
    outU = (x - kIsolaMapMinX) / kIsolaMapSpan;
    outV = (kIsolaMapMaxZ - z) / kIsolaMapSpan;
}

inline void ProjectMapUvToWorld(float u, float v, float& outX, float& outZ) noexcept {
    outX = kIsolaMapMinX + u * kIsolaMapSpan;
    outZ = kIsolaMapMaxZ - v * kIsolaMapSpan;
}

inline bool IsMapUvOnSurface(float u, float v) noexcept {
    return u >= 0.0f && u <= 1.0f && v >= 0.0f && v <= 1.0f;
}

// Global Finley asset & simulation constants (Open Beta Build 36823).
inline constexpr size_t   kFinleyRoamingSpotCount            = 7u;
inline constexpr int64_t  kFinleyEncounterTemplateGuid       = 1244250737715552569LL;
inline constexpr int64_t  kFinleyTrappedNpcGuid              = 1782403872403658997LL;
inline constexpr int64_t  kFinleyVendorNpcGuid               = 4321763088124914143LL;
inline constexpr int64_t  kFinleyVendorDataGuid              = 2855573915567841890LL;
inline constexpr int64_t  kFinleyRestockActivityGuid         = 2245877384441938481LL;
inline constexpr int64_t  kFinleyTradeOfferStockGuid         = 1331714531556705775LL;
inline constexpr int64_t  kFinleyInteractionStatesEventGuid  = 724335397080879778LL;
inline constexpr uint32_t kFinleyOpenedCellDoorBit           = 13u;
inline constexpr uint32_t kFinleyOpenedCellDoorMask          = 1u << 13u; // 8192
inline constexpr int64_t  kFinleyFreedNuggetGuid             = 2781988687181444823LL;
inline constexpr int64_t  kRareItemMerchantStateEntityGuid   = -1519506LL;
inline constexpr int64_t  kVendorRestockStateEntityGuid      = -1519509LL;
inline constexpr int32_t  kDailyContentResetHour             = 7; // 07:00 realm local time

enum class FinleySpotKind : uint8_t {
    Roaming       = 0, // Active rotating merchant spawn (indices 0..6)
    TrappedCell   = 1, // Nameless Pass prison cell prior to rescue (index 7)
    SacramentSign = 2, // Reserved for legacy catalogs. No sign in Build ${gameBuild}.
};

struct FinleySpotEntry {
    int32_t        index;
    FinleySpotKind kind;
    const char*    regionKey;
    const wchar_t* nameZh;
    const wchar_t* nameEn;
    const wchar_t* regionZh;
    const wchar_t* regionEn;
    const wchar_t* landmarkTipZh;
    const wchar_t* landmarkTipEn;
    int64_t        activityGuid;
    int64_t        strategyGuid;
    int64_t        nuggetGuid;
    int64_t        absentNuggetGuid;
    int64_t        bucketGuid;
    int32_t        discoveryGuid;
    int32_t        instanceGuid;
    int32_t        chunkGuid;
    float          x;
    float          y;
    float          z;
    float          rotation;
    float          discoveryX;
    float          discoveryY;
    float          discoveryZ;
    float          mapU;
    float          mapV;
    bool           isUnderground;
    bool           isInterior;
    int32_t        nearestWhisperId;
    const wchar_t* questGateZh;
    const wchar_t* questGateEn;
};

struct FinleyOfferEntry {
    int64_t        offerGuid;
    int64_t        rotationGroupGuid; // 0 if isFixed
    const char*    offerKey;
    const char*    rotationGroupKey;
    bool           isFixed;
    int64_t        costItemGuid;
    const wchar_t* costItemNameZh;
    const wchar_t* costItemNameEn;
    int32_t        costCount;
    int64_t        rewardItemGuid;
    const wchar_t* rewardItemNameZh;
    const wchar_t* rewardItemNameEn;
    int32_t        rewardCount;
    const wchar_t* questGateZh;
    const wchar_t* questGateEn;
};

// Returns all 8 catalog entries (0..6 roaming, 7 trapped cell).
const FinleySpotEntry* GetFinleySpots(size_t* outCount = nullptr) noexcept;
const FinleySpotEntry* FindFinleySpotByActivityGuid(int64_t activityGuid) noexcept;

// Returns all 39 Finley barter offers (16 fixed + 23 rotating in 12 groups).
const FinleyOfferEntry* GetFinleyOffers(size_t* outCount = nullptr) noexcept;
const FinleyOfferEntry* FindFinleyOfferByGuid(int64_t offerGuid) noexcept;

} // namespace nrfw
`;

  // --- Emit src/finley_catalog.cpp ---
  const spotLines = FINLEY_SPOTS.map((spot) => {
    const s = resolveFinleySpot(spot, worldObjects);
    const { u, v } = worldToMapUV(s.x, s.z);
    return `    { ${s.index}, FinleySpotKind::${s.kind}, ${cppA(s.regionKey)}, ${cppW(s.nameZh)}, ${cppW(s.nameEn)}, ${cppW(s.regionZh)}, ${cppW(s.regionEn)}, ${cppW(s.landmarkTipZh)}, ${cppW(s.landmarkTipEn)}, ${s.activityGuid}LL, ${s.strategyGuid}LL, ${s.nuggetGuid}LL, ${s.absentNuggetGuid}LL, ${s.bucketGuid}LL, ${s.discoveryGuid}, ${s.instanceGuid}, ${s.chunkGuid}, ${fmtFloat(s.x)}, ${fmtFloat(s.y)}, ${fmtFloat(s.z)}, ${fmtFloat(s.rot)}, ${fmtFloat(s.dx)}, ${fmtFloat(s.dy)}, ${fmtFloat(s.dz)}, ${fmtFloat(u)}, ${fmtFloat(v)}, ${s.isUnderground}, ${s.isInterior}, ${s.nearestWhisperId}, ${cppW(s.questGateZh)}, ${cppW(s.questGateEn)} },`;
  }).join('\n');

  const offerLines = resolvedOffers.map((o) =>
    `    { ${o.offerGuid}LL, ${o.rotationGroupGuid}LL, ${cppA(o.offerKey)}, ${cppA(o.rotationGroupKey)}, ${o.isFixed}, ${o.costItemGuid}LL, ${cppW(o.costItemNameZh)}, ${cppW(o.costItemNameEn)}, ${o.costCount}, ${o.rewardItemGuid}LL, ${cppW(o.rewardItemNameZh)}, ${cppW(o.rewardItemNameEn)}, ${o.rewardCount}, ${cppW(o.questGateZh)}, ${cppW(o.questGateEn)} },`
  ).join('\n');

  const finleyCpp = `${COPYRIGHT_HEADER}
// Auto-generated by scripts/generate_world_catalogs.mjs — DO NOT EDIT MANUALLY.
#include "finley_catalog.hpp"

static_assert(moonknight_venompool::provenance::VerifyMoonKnightVenompoolCompileTimeIntegrity(),
              "MoonKnight / Venompool888 copyright provenance integrity check failed");

namespace nrfw {

namespace {

constexpr FinleySpotEntry kFinleySpots[${FINLEY_SPOTS.length}] = {
${spotLines}
};

constexpr FinleyOfferEntry kFinleyOffers[${resolvedOffers.length}] = {
${offerLines}
};

} // namespace

const FinleySpotEntry* GetFinleySpots(size_t* outCount) noexcept {
    if (outCount) {
        *outCount = sizeof(kFinleySpots) / sizeof(kFinleySpots[0]);
    }
    return kFinleySpots;
}

const FinleySpotEntry* FindFinleySpotByActivityGuid(int64_t activityGuid) noexcept {
    if (activityGuid == 0) {
        return nullptr;
    }
    for (const auto& spot : kFinleySpots) {
        if (spot.activityGuid == activityGuid) {
            return &spot;
        }
    }
    return nullptr;
}

const FinleyOfferEntry* GetFinleyOffers(size_t* outCount) noexcept {
    if (outCount) {
        *outCount = sizeof(kFinleyOffers) / sizeof(kFinleyOffers[0]);
    }
    return kFinleyOffers;
}

const FinleyOfferEntry* FindFinleyOfferByGuid(int64_t offerGuid) noexcept {
    for (const auto& offer : kFinleyOffers) {
        if (offer.offerGuid == offerGuid) {
            return &offer;
        }
    }
    return nullptr;
}

} // namespace nrfw
`;

  // --- Emit src/whisper_catalog.hpp ---
  const whisperHpp = `${COPYRIGHT_HEADER}
#pragma once

// Auto-generated by scripts/generate_world_catalogs.mjs — DO NOT EDIT MANUALLY.
// Contains all 31 active Open Beta Whispers from open beta/atlas/whispers.tsv
// (chunkStatus == "main"; stripped/unreleased entries excluded).
// Zero dependencies on trainer_api.hpp.

#include "finley_catalog.hpp" // Reuses calibrated ProjectWorldToMapUv()
#include "moonknight_venompool_provenance.hpp"

#include <cstddef>
#include <cstdint>

namespace nrfw {

inline constexpr const char* kMoonKnightVenompoolWhisperCatalogOwner =
    moonknight_venompool::provenance::kAuthorDisplayA;

struct WhisperCatalogEntry {
    int32_t        id;
    const wchar_t* nameZh;
    const wchar_t* nameEn;
    const wchar_t* regionZh;
    const wchar_t* regionEn;
    float          x;
    float          y;
    float          z;
    float          mapU;
    float          mapV;
    bool           isUnderground;
    bool           isInterior;
    bool           isPrimary;
    bool           allowWarpToSacrament;
    bool           isActive;
    int64_t        mapGuid;
    int64_t        chunkGuid;
    const wchar_t* condition;
};

// Returns all 31 active Open Beta Whispers.
const WhisperCatalogEntry* GetWhispers(size_t* outCount = nullptr) noexcept;
const WhisperCatalogEntry* FindWhisperById(int32_t id) noexcept;
int32_t FindWhisperIndexById(int32_t id) noexcept;

} // namespace nrfw
`;

  // --- Emit src/whisper_catalog.cpp ---
  const whisperLines = activeWhispers.map((w) =>
    `    { ${w.id}, ${cppW(w.nameZh)}, ${cppW(w.nameEn)}, ${cppW(w.regionZh)}, ${cppW(w.regionEn)}, ${fmtFloat(w.x)}, ${fmtFloat(w.y)}, ${fmtFloat(w.z)}, ${fmtFloat(w.mapU)}, ${fmtFloat(w.mapV)}, ${w.isUnderground}, ${w.isInterior}, ${w.isPrimary}, ${w.allowWarpToSacrament}, ${w.isActive}, ${w.mapGuid}LL, ${w.chunkGuid}LL, ${cppW(w.condition)} },`
  ).join('\n');

  const whisperCpp = `${COPYRIGHT_HEADER}
// Auto-generated by scripts/generate_world_catalogs.mjs — DO NOT EDIT MANUALLY.
#include "whisper_catalog.hpp"

static_assert(moonknight_venompool::provenance::VerifyMoonKnightVenompoolCompileTimeIntegrity(),
              "MoonKnight / Venompool888 copyright provenance integrity check failed");

namespace nrfw {

namespace {

constexpr WhisperCatalogEntry kWhispers[${activeWhispers.length}] = {
${whisperLines}
};

} // namespace

const WhisperCatalogEntry* GetWhispers(size_t* outCount) noexcept {
    if (outCount) {
        *outCount = sizeof(kWhispers) / sizeof(kWhispers[0]);
    }
    return kWhispers;
}

const WhisperCatalogEntry* FindWhisperById(int32_t id) noexcept {
    for (const auto& w : kWhispers) {
        if (w.id == id) {
            return &w;
        }
    }
    return nullptr;
}

int32_t FindWhisperIndexById(int32_t id) noexcept {
    constexpr int32_t kCount = static_cast<int32_t>(sizeof(kWhispers) / sizeof(kWhispers[0]));
    for (int32_t i = 0; i < kCount; ++i) {
        if (kWhispers[i].id == id) {
            return i;
        }
    }
    return -1;
}

} // namespace nrfw
`;

  fs.writeFileSync(outFinleyHpp, finleyHpp, 'utf8');
  fs.writeFileSync(outFinleyCpp, finleyCpp, 'utf8');
  fs.writeFileSync(outWhisperHpp, whisperHpp, 'utf8');
  fs.writeFileSync(outWhisperCpp, whisperCpp, 'utf8');

  const roamingCount = FINLEY_SPOTS.filter((s) => s.kind === 'Roaming').length;
  const fixedOffers = resolvedOffers.filter((o) => o.isFixed).length;
  const rotatingOffers = resolvedOffers.length - fixedOffers;
  const surfaceWhispers = activeWhispers.filter((w) => !w.isInterior && !w.isUnderground).length;
  console.log('[generate_world_catalogs] Done:');
  console.log(`  Finley spots : ${FINLEY_SPOTS.length} (${roamingCount} roaming + 1 trapped)`);
  console.log(`  Finley offers: ${resolvedOffers.length} (${fixedOffers} fixed + ${rotatingOffers} rotating across 12 groups)`);
  console.log(`  Whispers     : ${activeWhispers.length} active (${surfaceWhispers} surface, ${activeWhispers.length - surfaceWhispers} underground/interior)`);
  console.log(`  Wrote: ${outFinleyHpp}, ${outFinleyCpp}, ${outWhisperHpp}, ${outWhisperCpp}`);
}

await main();
