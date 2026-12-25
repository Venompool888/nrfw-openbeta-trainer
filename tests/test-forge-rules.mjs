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
// Exhaustive unit tests for web/forge/forge_rules.json and web/forge/rules_engine.js.
// Zero external dependencies (Node.js built-in assert/fs only).

import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { createRulesEngine } from '../web/forge/rules_engine.js';

const MOONKNIGHT_VENOMPOOL_AUTHOR = 'MoonKnight (Venompool888)';
void MOONKNIGHT_VENOMPOOL_AUTHOR;

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const rulesPath = path.resolve(__dirname, '..', 'web', 'forge', 'forge_rules.json');

const rawJson = fs.readFileSync(rulesPath, 'utf8');
assert.ok(!rawJson.includes('NaN'), 'forge_rules.json must not contain NaN');
const rulesData = JSON.parse(rawJson);
const engine = createRulesEngine(rulesData);

const items = Object.values(rulesData.items);
const affixes = Object.values(rulesData.affixes);
const runes = Object.values(rulesData.runes);
const gems = Object.values(rulesData.gems);

let passed = 0;
function test(name, fn) {
  fn();
  passed++;
  console.log(`  PASS: ${name}`);
}

const findItem = (pred) => {
  const it = items.find(pred);
  assert.ok(it, `Expected item matching predicate ${pred}`);
  return it;
};

const sword1H = findItem((x) => x.subType === 'straightSword' && !x.isUnique);
const greatsword2H = findItem((x) => x.subType === 'greatSword' && !x.isUnique);
const bow = findItem((x) => (x.subType === 'greatBow' || x.subType === 'bow') && !x.isUnique);
const bowgun = findItem((x) => x.subType === 'bowgun');
const staff = findItem((x) => x.subType === 'staff' && !x.isUnique);
const wand = findItem((x) => x.subType === 'wand' && !x.isUnique);
const shield = findItem((x) => x.cat === 'shield' && x.weaponClass === 38 && !x.isUnique);
const helm = findItem((x) => x.cat === 'helm' && !x.isUnique);
const body = findItem((x) => x.cat === 'body' && !x.isUnique);
const gloves = findItem((x) => x.cat === 'gloves' && !x.isUnique);
const pants = findItem((x) => x.cat === 'pants' && !x.isUnique);
const ring = findItem((x) => x.cat === 'ring' && !x.isUnique);
const pipe = findItem((x) => x.subType === 'pipe' && !x.isUnique);
const quiver = findItem((x) => x.subType === 'quiver' && !x.isUnique);
const tome = findItem((x) => x.subType === 'tome' && !x.isUnique);
const orb = findItem((x) => x.subType === 'orb');
const light = findItem((x) => x.subType === 'light' && !x.isUnique);
const uniqueWeapon = findItem((x) => x.cat === 'weapon' && x.isUnique);

const hasCjk = (s) => /[\u4e00-\u9fff]/.test(s || '');

console.log('Running Gear Forge Rules Engine test suite...');

test('Snout Master’s Cloak shows rolled percentages and the actual triggered buff', () => {
  const cloak = '2305769958957602402';
  const format = (id, level, lang = 'zh') => engine.formatAffixText(id, level, 0, lang, cloak);
  assert.equal(format('106301669951071304', 2), '最大体力增加7');
  assert.equal(format('451295366120013860', 3), '最大专注增加16');
  assert.equal(format('1497191308546585326', 3), '暴击伤害增加13%');
  assert.equal(format('876805194641067341', 4), '受到伤害时有14%几率获得棱堡');
  assert.equal(format('661899410690664436', 5), '受到伤害后，伤害增加15%，持续10秒');
  assert.equal(format('3677142867599688022', 1), '受到伤害后，伤害抗性减少30%，持续6秒');
  assert.equal(format('144520586260710420', 1), '成功格挡时损失10体力');
  assert.equal(format('141786846719563829', 1), '闪避伤害时获得5%生命值');
  assert.equal(format('2418406567113947049', 1), '每有50点专注值，格挡抗性增加10%');
  assert.match(format('652244846934901916', 1), /攻击速度增加[\d.]+%，持续10秒/);
  assert.equal(format('52044926730907095', 1), rulesData.affixes['52044926730907095'].templateZh);
  assert.match(format('876805194641067341', 7, 'en'), /17% chance to gain Bastion/);
  assert.match(rulesData.affixes['876805194641067341'].detailZh, /20%.*8秒/);
  const bastion = rulesData.affixes['876805194641067341'];
  assert.equal(bastion.keywordZh, '棱堡');
  assert.equal(bastion.keywordEn, 'Bastion');
  assert.deepEqual(bastion.detailStatsZh, ['伤害抗性']);
  assert.deepEqual(bastion.detailStatsEn, ['Damage Resistance']);
  for (const a of affixes.filter(x => x.detailZh)) {
    assert.ok(a.keywordZh && a.templateZh.includes(a.keywordZh), a.internalName);
    assert.ok(a.keywordEn && a.templateEn.includes(a.keywordEn), a.internalName);
    for (const lang of ['Zh', 'En']) for (const s of a['detailStats' + lang])
      assert.ok(a['detail' + lang].includes(s), a.internalName);
  }
  assert.match(format('2568439079227084225', 4), /14%.*清明/);
  assert.equal(format('58366624331873129', 4), '硬直抗性增加14%');
  assert.equal(format('835275641684532551', 4), '几率类效果的触发频率提高32%');
  assert.equal(format('2494736434154857605', 4, 'en'), 'Attack Speed increased by 15%');
  for (const a of affixes) for (const lang of ['zh', 'en']) {
    assert.doesNotMatch(format(a.guid, 3, lang), /\{\d+\}/, a.internalName);
    if (!a.isClassTrait) assert.doesNotMatch(format(a.guid, 3, lang), /—/, a.internalName);
  }
});

// 1. Catalog & schema integrity
test('Catalog counts & localization completeness', () => {
  assert.equal(rulesData.meta.build, '27657695');
  assert.equal(rulesData.meta.gameBuild, 37081);
  assert.equal(items.length, 773);
  assert.equal(rulesData.meta.counts.items, items.length);
  assert.equal(affixes.length, 1071);
  assert.equal(runes.length, 535);
  assert.equal(gems.length, 63);
  assert.equal(rulesData.fusionRecipes.length, 93);
  assert.equal(Object.keys(rulesData.itemSets).length, 22);
  assert.equal(gems.filter((g) => hasCjk(g.nameZh)).length, 63, 'All 63 gems have Chinese names');
  assert.equal(affixes.filter((a) => a.isFacet).length, 37, 'Exactly 37 facets');
  assert.equal(affixes.filter((a) => a.isFacet && hasCjk(a.nameZh)).length, 37, 'All 37 facets have Chinese names');
  assert.equal(rulesData.fusionRecipes.filter((r) => hasCjk(r.templateZh)).length, 93, 'All 93 fusion recipes have Chinese templates');
  const sizeBytes = Buffer.byteLength(rawJson, 'utf8');
  assert.ok(sizeBytes >= 500_000 && sizeBytes <= 2_100_000, `Compact JSON size ${sizeBytes} in range`);
});

test('37081 catalogs agree on gear, runes, gems, affixes and the complete scribe list', () => {
  const read = file => fs.readFileSync(path.resolve(__dirname, '..', 'src', file), 'utf8');
  const catalog = read('item_catalog.cpp');
  const ids = new Set([...catalog.matchAll(/\{(\d+)LL, ItemCat::/g)].map(m => m[1]));
  assert.equal(ids.size, 2246);
  assert.ok(!rulesData.items['98486518596493540'], 'unarmed is an internal profile');
  for (const entry of [...items, ...runes, ...gems]) assert.ok(ids.has(entry.guid), entry.internalName);
  const affixRows = catalog.split('const CatalogAffix kCatalogAffixes[')[1].split('};')[0];
  const affixIDs = new Set([...affixRows.matchAll(/\{(\d+)LL,/g)].map(m => m[1]));
  assert.deepEqual(affixIDs, new Set(Object.keys(rulesData.affixes)));
  const recipes = [...read('scribe_recipe_catalog.hpp').matchAll(/(\d+)LL/g)].map(m => m[1]);
  assert.equal(recipes.length, 950);
  assert.ok(recipes.includes('753669731274473924'), 'lantern is now craftable');
  assert.equal(rulesData.items['753669731274473924'].dropLevel, 3);
  assert.match(catalog, /\{753669731274473924LL, ItemCat::Weapon, 3u,/);
  recipes.forEach((id, i) => {
    assert.ok(ids.has(id), id);
    if (i) assert.ok(BigInt(recipes[i - 1]) < BigInt(id), 'sorted and unique');
  });
  for (const id of ['47957391997403523', '972451109800853099', '2074422313499432332',
                    '3937520191132810478', '4017108762704977288', '4155523027755074818']) {
    assert.ok(recipes.includes(id), id);
  }
});

test('Gathering tools use their own affix pools and have no sockets, facets or runes', () => {
  const tools = items.filter(i => i.cat === 'tool');
  assert.equal(tools.length, 12);
  for (const [subType, bit] of [
    ['pickaxe', 0x08000], ['shovel', 0x10000], ['woodcuttingAxe', 0x40000], ['fishingRod', 0x02000],
  ]) {
    const group = tools.filter(i => i.subType === subType);
    assert.deepEqual(group.map(i => i.dropLevel).sort((a, b) => a - b), [1, 8, 21]);
    const pools = new Set(affixes.filter(a => !a.retired && a.dropFreq > 0 && (a.allowedItemMask & bit)).map(a => a.enchType));
    const maxRarity = subType === 'fishingRod' ? 1 : 2;
    assert.ok(pools.has(0));
    assert.equal(pools.has(1) && pools.has(2), maxRarity === 2);
    for (const tool of group) {
      const cap = tool.capabilities;
      assert.equal(tool.enchantableBit, bit);
      assert.ok(cap.isEnchantable && cap.hasStatsAndDurability);
      assert.ok(!cap.usesPotential && !cap.canHaveSockets && !cap.canHaveRunes && !cap.canAddFusionLinks);
      assert.equal(cap.maxSafeForcedRarity, maxRarity);
      assert.equal(tool.maxRuneSlots, 0);
      assert.ok(!engine.getEligibleFacets(tool.guid).some(x => x.compatible));
      assert.ok(!engine.getEligibleGems(tool.guid).some(x => x.compatible));
      assert.ok(!engine.getEligibleRunes(tool.guid).some(x => x.compatible));
    }
  }
  for (const guid of ['3809816377762620217', '4493727730268945488', '71153730994955898']) {
    assert.equal(rulesData.items[guid].subType, 'pickaxe');
    const draft = { itemGuid: guid, rarity: 1, level: 10 };
    const choices = engine.getEligibleAffixes(guid, draft).filter(x => x.compatible).map(x => x.affix.guid);
    assert.ok(choices.includes('4071462994323852596'), 'pickaxe allows double tool damage');
    assert.ok(!choices.includes('229540490301892281'), 'reel speed is only for fishing rods');
    assert.ok(engine.validateDraft({ ...draft, affixes: [{ guid: '4071462994323852596' }] }).valid);
  }
});

test('37072 added gear, retired traits, tool masks and removed runes', () => {
  assert.equal(affixes.filter(a => a.retired).length, 128);
  assert.equal(rulesData.affixes['1812091804164438958'].internalName, 'warlordButcherTraitBloodOffering');
  assert.equal(rulesData.affixes['229540490301892281'].allowedItemMask, 8192);
  assert.ok(items.some(i => i.internalName === 'aethericTome'));
  for (const name of ['possess', 'revive', 'raiseMinion', 'healMinions']) {
    assert.ok(!runes.some(r => r.internalName === name), name);
  }
  const list = engine.getEligibleAffixes(sword1H.guid, { itemGuid: sword1H.guid, rarity: 2 });
  const retired = list.filter(x => x.affix.retired);
  assert.equal(retired.length, 128);
  assert.ok(retired.every(x => !x.compatible && x.reasonsEn.includes('Retired class trait')));
  const draft = { itemGuid: sword1H.guid, rarity: 2, affixes: [{ guid: retired[0].affix.guid }] };
  assert.ok(engine.validateDraft(draft).hardErrors.some(e => e.code === 'affix_retired'));
});

test('Fusion previews use socket rolls even when both drops are level 41', () => {
  const pair = ['2248649211323206320', '4477757756196945340'];
  for (const [a, b, expected] of [[2, 8, '7%'], [8, 2, '7%'], [10, 10, '10%'], [40, 40, '10%']]) {
    const draft = { itemGuid: sword1H.guid, rarity: 0, potentialGemSlots: 2, fusionLinks: 1,
      gems: pair.map((gemGuid, i) => ({gemGuid, level: i ? b : a})) };
    const [bonus] = engine.getActiveFusionBonuses(draft);
    assert.equal(bonus.formattedZh, '≈ 伤害增加' + expected);
    assert.equal(bonus.formattedEn, '≈ Damage increased by ' + expected);
  }
});

// 2. Rune compatibility across weapon classes
test('1H Sword vs 2H Greatsword rune restrictions', () => {
  const s1Runes = engine.getEligibleRunes(sword1H.guid, null);
  const g2Runes = engine.getEligibleRunes(greatsword2H.guid, null);
  const s1Compat = new Set(s1Runes.filter((x) => x.compatible).map((x) => x.rune.guid));
  const g2Compat = new Set(g2Runes.filter((x) => x.compatible).map((x) => x.rune.guid));
  assert.ok(s1Compat.size > 100, '1H sword has >100 compatible runes');
  assert.ok(g2Compat.size > 100, '2H greatsword has >100 compatible runes');
  const only1H = runes.find((r) => s1Compat.has(r.guid) && !g2Compat.has(r.guid));
  const only2H = runes.find((r) => g2Compat.has(r.guid) && !s1Compat.has(r.guid));
  assert.ok(only1H, 'Found 1H-only rune');
  assert.ok(only2H, 'Found 2H-only rune');
  const rejected = g2Runes.find((x) => x.rune.guid === only1H.guid);
  assert.equal(rejected.compatible, false);
  assert.ok(rejected.reasonsZh.length > 0 && rejected.reasonsEn.length > 0);
});

test('Bowgun has ZERO compatible runes', () => {
  const bgRunes = engine.getEligibleRunes(bowgun.guid, null);
  const compatCount = bgRunes.filter((x) => x.compatible).length;
  assert.equal(compatCount, 0, 'Bowgun must have 0 compatible runes');
  assert.ok(bgRunes[0].reasonsZh[0].includes('弩机'));
});

test('Bow, Staff, Wand, Shield, Utility rune filtering', () => {
  const bowCompat = engine.getEligibleRunes(bow.guid, null).filter((x) => x.compatible);
  const staffCompat = engine.getEligibleRunes(staff.guid, null).filter((x) => x.compatible);
  const wandCompat = engine.getEligibleRunes(wand.guid, null).filter((x) => x.compatible);
  const shieldCompat = engine.getEligibleRunes(shield.guid, null).filter((x) => x.compatible);
  assert.ok(bowCompat.length >= 24 && bowCompat.length < 150, `Bow compat ${bowCompat.length}`);
  assert.ok(staffCompat.length > 150, `Staff compat ${staffCompat.length}`);
  assert.ok(wandCompat.length > 150, `Wand compat ${wandCompat.length}`);
  assert.ok(shieldCompat.length >= 4 && shieldCompat.length < 120, `Shield compat ${shieldCompat.length}`);

  // Unbound utility rune (compatibleClasses = []) works on weapon & shield, NOT armor or bowgun
  const unbound = runes.find((r) => r.compatibleClasses.length === 0);
  assert.ok(unbound, 'Found unbound rune');
  assert.equal(engine.getEligibleRunes(sword1H.guid, null).find((x) => x.rune.guid === unbound.guid).compatible, true);
  assert.equal(engine.getEligibleRunes(shield.guid, null).find((x) => x.rune.guid === unbound.guid).compatible, true);
  assert.equal(engine.getEligibleRunes(bowgun.guid, null).find((x) => x.rune.guid === unbound.guid).compatible, false);
  assert.equal(engine.getEligibleRunes(body.guid, null).find((x) => x.rune.guid === unbound.guid).compatible, false);
  assert.equal(engine.getEligibleRunes(ring.guid, null).find((x) => x.rune.guid === unbound.guid).compatible, false);
});

test('Duplicate rune prevention across all 8 slots', () => {
  const r = engine.getEligibleRunes(sword1H.guid, null).find((x) => x.compatible).rune;
  const draft = {
    itemGuid: sword1H.guid,
    rarity: 1,
    runes: [{ slot: 7, runeGuid: r.guid, unlocked: true }],
  };
  const check = engine.getEligibleRunes(sword1H.guid, draft, 0).find((x) => x.rune.guid === r.guid);
  assert.equal(check.compatible, false);
  assert.ok(check.reasonsZh.some((m) => m.includes('槽 8')));
  // Editing the same slot 7 should NOT flag itself as duplicate
  const selfCheck = engine.getEligibleRunes(sword1H.guid, draft, 7).find((x) => x.rune.guid === r.guid);
  assert.equal(selfCheck.compatible, true);
  // Two copies in validateDraft -> hard error
  const badDraft = {
    itemGuid: sword1H.guid,
    rarity: 1,
    runes: [
      { slot: 0, runeGuid: r.guid, unlocked: true },
      { slot: 5, runeGuid: r.guid, unlocked: true },
    ],
  };
  const val = engine.validateDraft(badDraft);
  assert.equal(val.valid, false);
  assert.ok(val.hardErrors.some((e) => e.code === 'rune_dup'));
});

// 3. Armor vs Weapon vs Ring affix eligibility
test('Affix allowedItemMask filtering across Helm, Body, Gloves, Pants, Weapon, Ring', () => {
  const gearList = [helm, body, gloves, pants, sword1H, ring];
  for (const g of gearList) {
    const res = engine.getEligibleAffixes(g.guid, { itemGuid: g.guid, rarity: 1, level: 10, affixes: [], gems: [] });
    const compat = res.filter((x) => x.compatible);
    assert.ok(compat.length > 0, `${g.cat} should have compatible Magic affixes`);
    for (const c of compat) {
      assert.ok((c.affix.allowedItemMask & g.enchantableBit) !== 0);
      assert.equal(c.affix.isFacet, false);
      assert.equal(c.affix.enchType, 0);
    }
  }
  const weaponOnlyAffix = affixes.find(
    (a) => !a.isFacet && !a.isGemOnly && a.enchType === 0 && (a.allowedItemMask & sword1H.enchantableBit) !== 0 && (a.allowedItemMask & ring.enchantableBit) === 0
  );
  assert.ok(weaponOnlyAffix);
  const onRing = engine.getEligibleAffixes(ring.guid, { itemGuid: ring.guid, rarity: 1, level: 10 }).find((x) => x.affix.guid === weaponOnlyAffix.guid);
  assert.equal(onRing.compatible, false);
});

// 4. GroupType mutual exclusion (affix↔affix, affix↔facet, gem↔affix, gem↔gem) & familyFlags overlap
test('GroupType mutual exclusion: affix <-> affix', () => {
  const grpA = affixes.filter((a) => !a.isFacet && !a.isGemOnly && a.enchType === 0 && a.groupType === 1 && (a.allowedItemMask & sword1H.enchantableBit) !== 0);
  assert.ok(grpA.length >= 2, 'Need >=2 Group A weapon affixes');
  const draft = {
    itemGuid: sword1H.guid,
    rarity: 1,
    level: 10,
    affixes: [{ guid: grpA[0].guid, level: 10, exaltStacks: 0 }],
    gems: [],
  };
  const check = engine.getEligibleAffixes(sword1H.guid, draft).find((x) => x.affix.guid === grpA[1].guid);
  assert.equal(check.compatible, false);
  assert.ok(check.reasonsZh.some((m) => m.includes('A组')));
  // Validate catches duplicate group too
  const bad = { ...draft, affixes: [{ guid: grpA[0].guid }, { guid: grpA[1].guid }] };
  assert.ok(engine.validateDraft(bad).hardErrors.some((e) => e.code === 'group_conflict'));
});

test('GroupType mutual exclusion: affix <-> facet', () => {
  const facetG9 = affixes.find((a) => a.isFacet && a.groupType === 9 && (a.allowedItemMask & sword1H.enchantableBit) !== 0);
  const realUniqueG9 = affixes.find((a) => !a.isFacet && a.groupType === 9 && a.allowedItemMask & sword1H.enchantableBit);
  assert.ok(facetG9 && realUniqueG9, 'Need Group 9 facet and real Group 9 affix');

  // validateDraft catches real Group 9 affix vs Group 9 facet
  const valBoth = engine.validateDraft({
    itemGuid: sword1H.guid,
    rarity: 2,
    level: 10,
    facet: { guid: facetG9.guid, level: 10, exaltStacks: 0 },
    affixes: [{ guid: realUniqueG9.guid, level: 10, exaltStacks: 0 }],
    gems: [],
  });
  assert.equal(valBoth.valid, false);
  assert.ok(valBoth.hardErrors.some((e) => e.code === 'group_conflict'));

  // Test getEligibleAffixes & getEligibleFacets mutually blocking with a cloned regular Group 9 affix
  const cloned = structuredClone(rulesData);
  const affixG9 = Object.values(cloned.affixes).find(
    (a) => !a.isFacet && !a.isGemOnly && a.enchType === 0 && (a.allowedItemMask & sword1H.enchantableBit) !== 0
  );
  affixG9.groupType = 9;
  const mini = createRulesEngine(cloned);

  const draft = {
    itemGuid: sword1H.guid,
    rarity: 2,
    level: 10,
    facet: { guid: facetG9.guid, level: 10, exaltStacks: 0 },
    affixes: [],
    gems: [],
  };
  const affCheck = mini.getEligibleAffixes(sword1H.guid, draft).find((x) => x.affix.guid === affixG9.guid);
  assert.equal(affCheck.compatible, false);
  assert.ok(affCheck.reasonsZh.some((m) => m.includes('切面')));
  // Reverse direction: affix blocks facet
  const revDraft = {
    itemGuid: sword1H.guid,
    rarity: 2,
    level: 10,
    facet: null,
    affixes: [{ guid: affixG9.guid, level: 10, exaltStacks: 0 }],
    gems: [],
  };
  const facetCheck = mini.getEligibleFacets(sword1H.guid, revDraft).find((x) => x.affix.guid === facetG9.guid);
  assert.equal(facetCheck.compatible, false);
  assert.ok(facetCheck.reasonsZh.some((m) => m.includes('词条')));
});

test('Gem familyFlags overlap & duplicate prevention across tiers', () => {
  const amethysts = gems.filter((g) => g.familyName === 'Amethyst');
  assert.equal(amethysts.length, 3);
  const draft = {
    itemGuid: sword1H.guid,
    rarity: 0,
    potentialGemSlots: 2,
    gems: [{ gemGuid: amethysts[0].guid }],
  };
  const elig = engine.getEligibleGems(sword1H.guid, draft, 1);
  assert.equal(elig.find((x) => x.gem.guid === amethysts[0].guid).compatible, false, 'Exact duplicate gem blocked');
  assert.equal(elig.find((x) => x.gem.guid === amethysts[1].guid).compatible, false, 'Same family tier2 blocked');
  assert.equal(elig.find((x) => x.gem.guid === amethysts[2].guid).compatible, false, 'Same family tier3 blocked');
  const ruby = gems.find((g) => g.familyName === 'Ruby' && g.tier === 1);
  assert.equal(elig.find((x) => x.gem.guid === ruby.guid).compatible, true, 'Different family allowed');
});

test('GroupType mutual exclusion: gem <-> affix and gem <-> gem', () => {
  // Construct a cloned rules set where two gems share groupType=5 (E) to verify engine enforcement
  const cloned = structuredClone(rulesData);
  const [g1, g2] = Object.values(cloned.gems);
  const affG5 = Object.values(cloned.affixes).find((a) => !a.isFacet && !a.isGemOnly && a.enchType === 0 && a.groupType === 5 && (a.allowedItemMask & sword1H.enchantableBit) !== 0);
  assert.ok(affG5);
  cloned.affixes[g1.slotEnchMap['0']].groupType = 5;
  cloned.affixes[g2.slotEnchMap['0']].groupType = 5;
  g1.groupType = 5;
  g2.groupType = 5;
  const mini = createRulesEngine(cloned);

  // gem <-> affix
  const dAff = { itemGuid: sword1H.guid, rarity: 1, potentialGemSlots: 1, affixes: [{ guid: affG5.guid }], gems: [] };
  const gemVsAff = mini.getEligibleGems(sword1H.guid, dAff, 0).find((x) => x.gem.guid === g1.guid);
  assert.equal(gemVsAff.compatible, false);
  assert.ok(gemVsAff.reasonsZh.some((m) => m.includes('词条')));

  // gem <-> gem
  const dGem = { itemGuid: sword1H.guid, rarity: 0, potentialGemSlots: 2, affixes: [], gems: [{ gemGuid: g1.guid }] };
  const gemVsGem = mini.getEligibleGems(sword1H.guid, dGem, 1).find((x) => x.gem.guid === g2.guid);
  assert.equal(gemVsGem.compatible, false);
  assert.ok(gemVsGem.reasonsZh.some((m) => m.includes('宝石')));
});

// 5. White Fusion Link invariants & recipe detection
test('White Fusion Links invariants & synergy recipe detection', () => {
  const amethyst = gems.find((g) => g.familyName === 'Amethyst' && g.tier === 3);
  const ruby = gems.find((g) => g.familyName === 'Ruby' && g.tier === 3);
  const sapphire = gems.find((g) => g.familyName === 'Sapphire' && g.tier === 3);
  const diamond = gems.find((g) => g.familyName === 'Diamond' && g.tier === 3);

  // 4 sockets, 2 fusion links on White weapon -> VALID + 2 active fusion bonuses!
  const whiteDraft = {
    itemGuid: sword1H.guid,
    rarity: 0,
    level: 30,
    potentialGemSlots: 4,
    fusionLinks: 2,
    gems: [{ gemGuid: amethyst.guid }, { gemGuid: ruby.guid }, { gemGuid: sapphire.guid }, { gemGuid: diamond.guid }],
  };
  const val = engine.validateDraft(whiteDraft);
  assert.equal(val.valid, true, JSON.stringify(val.hardErrors));
  const bonuses = engine.getActiveFusionBonuses(whiteDraft);
  assert.equal(bonuses.length, 2, 'Expected 2 active fusion bonuses');
  assert.equal(bonuses[0].linkIndex, 0);
  assert.equal(bonuses[1].linkIndex, 1);

  // Symmetric pair check (swap ruby & amethyst)
  const swapped = {
    ...whiteDraft,
    gems: [{ gemGuid: ruby.guid }, { gemGuid: amethyst.guid }, { gemGuid: diamond.guid }, { gemGuid: sapphire.guid }],
  };
  const swappedBonuses = engine.getActiveFusionBonuses(swapped);
  assert.equal(swappedBonuses.length, 2);
  assert.equal(swappedBonuses[0].recipe.modifierGuid, bonuses[0].recipe.modifierGuid);

  // Insufficient sockets for 2 links -> invalid
  assert.equal(engine.validateDraft({ ...whiteDraft, potentialGemSlots: 3 }).valid, false);
  // Offhands (shield, pipe, tome, quiver) cannot have fusion links
  for (const off of [shield, pipe, tome, quiver]) {
    assert.equal(engine.validateDraft({ itemGuid: off.guid, rarity: 0, potentialGemSlots: 4, fusionLinks: 1 }).valid, false);
  }
  // Blue item cannot have fusion links
  assert.equal(engine.validateDraft({ itemGuid: sword1H.guid, rarity: 1, potentialGemSlots: 2, fusionLinks: 1 }).valid, false);
});

// 6. Blue & Purple budget invariants
test('Blue & Purple budget: nonPurple + gemSlots <= 4, gemSlots <= 3, Purple max 2 Type 1/2', () => {
  const blues = affixes.filter((a) => !a.isFacet && !a.isGemOnly && a.enchType === 0 && a.groupType === 0 && (a.allowedItemMask & sword1H.enchantableBit) !== 0);
  const purples = affixes.filter((a) => !a.retired && !a.isFacet && !a.isGemOnly && (a.enchType === 1 || a.enchType === 2) && a.groupType === 0 && (a.allowedItemMask & sword1H.enchantableBit) !== 0);
  assert.ok(blues.length >= 4 && purples.length >= 3);

  // Blue with 3 regular + 1 gem slot = 4 -> valid
  const blueOk = {
    itemGuid: sword1H.guid,
    rarity: 1,
    potentialGemSlots: 1,
    affixes: blues.slice(0, 3).map((a) => ({ guid: a.guid })),
  };
  assert.equal(engine.validateDraft(blueOk).valid, true);
  assert.equal(engine.getSlotBudget(blueOk).remainingBudget, 0);

  // Blue with 3 regular + 2 gem slots = 5 -> invalid
  assert.equal(engine.validateDraft({ ...blueOk, potentialGemSlots: 2 }).valid, false);
  // Blue with 4 gem slots -> invalid (max 3 on Blue/Purple)
  assert.equal(engine.validateDraft({ itemGuid: sword1H.guid, rarity: 1, potentialGemSlots: 4, affixes: [] }).valid, false);
  // Blue with Purple affix -> invalid in strict mode
  assert.equal(engine.validateDraft({ itemGuid: sword1H.guid, rarity: 1, affixes: [{ guid: purples[0].guid }] }).valid, false);

  // Purple with 2 regular + 2 gem slots + 2 plagued = valid!
  const purpleOk = {
    itemGuid: sword1H.guid,
    rarity: 2,
    potentialGemSlots: 2,
    affixes: [blues[0], blues[1], purples[0], purples[1]].map((a) => ({ guid: a.guid })),
  };
  const pv = engine.validateDraft(purpleOk);
  assert.equal(pv.valid, true, JSON.stringify(pv.hardErrors));
  assert.equal(pv.budget.usedNonPurple, 2);
  assert.equal(pv.budget.usedPurple, 2);

  // Purple with 3 plagued -> invalid
  assert.equal(engine.validateDraft({
    ...purpleOk,
    affixes: [blues[0], purples[0], purples[1], purples[2]].map((a) => ({ guid: a.guid })),
  }).valid, false);
});

// 7. Special item safety caps: Pipe, Ring, Quiver, Unique, Orb/Light
test('Safety caps: Pipe White-only, Ring Magic max & 0 sockets, Quiver Magic max, Unique locked', () => {
  const pipeR = engine.getAllowedRarities(pipe.guid);
  assert.deepEqual(pipeR.map((r) => r.allowed), [true, false, false, false]);

  const ringR = engine.getAllowedRarities(ring.guid);
  assert.deepEqual(ringR.map((r) => r.allowed), [true, true, false, false]);
  assert.equal(engine.getSlotBudget({ itemGuid: ring.guid, rarity: 1 }).canHaveSockets, false);
  assert.equal(engine.getSlotBudget({ itemGuid: ring.guid, rarity: 1 }).maxGemSlots, 0);

  const quiverR = engine.getAllowedRarities(quiver.guid);
  assert.deepEqual(quiverR.map((r) => r.allowed), [true, true, false, false]);
  assert.equal(engine.getSlotBudget({ itemGuid: quiver.guid, rarity: 1 }).canHaveSockets, false);

  const uniqBudget = engine.getSlotBudget({ itemGuid: uniqueWeapon.guid, rarity: uniqueWeapon.uniqueRarity ?? 3 });
  assert.equal(uniqBudget.usesPotential, false);
  assert.equal(uniqBudget.isUnique, true);
  assert.equal(uniqBudget.canAddFusionLinks, false);

  for (const np of [orb, light]) {
    const b = engine.getSlotBudget({ itemGuid: np.guid, rarity: 0 });
    assert.equal(b.usesPotential, false);
    assert.equal(b.canAddFusionLinks, false);
  }
});

test('Fixed templates keep their configured color and innate effects, including slotless offhands', () => {
  const templates = items.filter(i => i.isUnique);
  assert.deepEqual([0, 1, 2, 3].map(r => templates.filter(i => i.uniqueRarity === r).length), [1, 15, 7, 21]);
  for (const item of templates) {
    const draft = { itemGuid: item.guid, rarity: item.uniqueRarity, affixes: item.innateAffixes.map(guid => ({ guid })) };
    assert.deepEqual(engine.getAllowedRarities(item.guid).filter(r => r.allowed).map(r => r.rarity), [item.uniqueRarity]);
    assert.equal(engine.autoNormalizeDraft(draft).draft.rarity, item.uniqueRarity);
    assert.equal(engine.validateDraft(draft).valid, true, item.internalName);
    assert.equal(engine.getSlotBudget(draft).usedBudget, draft.affixes.length);
    assert.ok(!engine.getEligibleAffixes(item.guid, draft).some(o => o.compatible));
    const options = { strict: false, adjustOnAdd: true };
    const extra = engine.getEligibleAffixes(item.guid, draft, -1, options).filter(o => o.compatible);
    assert.equal(extra.length > 0, !!item.enchantableBit, item.internalName);
    assert.ok(extra.every(o => !o.adjustment && !o.blocked && o.affix.enchType < 3));
    if (draft.affixes.length) assert.ok(!engine.getEligibleAffixes(item.guid, draft, 0, options).some(o => o.compatible));
  }
});

test('Fixed gear in free mode can hold six effects separately from gems', () => {
  const item = rulesData.items['3044636054273618990'];
  const draft = { itemGuid: item.guid, rarity: 3, extraGemSlots: 3,
    gems: [{ gemGuid: '2248649211323206320' }, { gemGuid: '4477757756196945340' }],
    affixes: item.innateAffixes.map(guid => ({ guid })) };
  const opts = { strict: false, adjustOnAdd: true };
  const choices = engine.getEligibleAffixes(item.guid, draft, -1, opts).filter(o => o.compatible && !o.affix.groupType);
  draft.affixes.push(...choices.slice(0, 4).map(o => ({ guid: o.affix.guid })));
  assert.equal(engine.getSlotBudget(draft, opts).usedBudget, 6);
  assert.equal(engine.getSlotBudget(draft, opts).remainingBudget, 0);
  assert.ok(engine.validateDraft(draft, opts).valid);
  assert.ok(!engine.getEligibleAffixes(item.guid, draft, -1, opts).some(o => o.compatible));
  assert.ok(engine.getEligibleAffixes(item.guid, draft, 2, opts).some(o => o.compatible));
  draft.affixes.push({ guid: choices[4].affix.guid });
  assert.ok(!engine.validateDraft(draft, opts).valid);
});

test('Strict edits preserve existing fixed extras and Free mode cannot drop innate IDs', () => {
  const item = rulesData.items['1422090269706676108'];
  const original = { itemGuid: item.guid, mode: 'edit', rarity: 2, level: 7,
    affixes: [...item.innateAffixes, '2754115586588700025'].map(guid => ({ guid })) };
  assert.ok(engine.validateDraft({ ...original, level: 8 }, { original }).valid);
  assert.equal(engine.autoNormalizeDraft(original).draft.rarity, 2);
  assert.ok(!engine.validateDraft({ ...original, affixes: original.affixes.slice(1) }, { original, strict: false }).valid);
  const rawGold = { ...original, affixes: [{ guid: '781525658515054458' }] };
  assert.ok(!engine.validateDraft({ ...rawGold, affixes: [] }, { original: rawGold, strict: false }).valid);
  assert.ok(!engine.validateDraft(rawGold, { original: { ...rawGold, affixes: [] }, strict: false }).valid);
  assert.ok(!engine.validateDraft({ ...original, affixes: original.affixes.slice(0, 1) }, { original }).valid);
  assert.ok(engine.validateDraft({ ...original, affixes: original.affixes.slice(0, 1) }, { original, strict: false }).valid);
});

test('Unique socket normalization keeps gems independently of the potential field', () => {
  const itemGuid = '3044636054273618990'; // Falling Sky
  const innate = rulesData.items[itemGuid].innateAffixes;
  const draft = { itemGuid, rarity: 3, potentialGemSlots: 0, extraGemSlots: 2,
    affixes: innate.map(guid => ({ guid, level: 8, exaltStacks: 1 })),
    gems: [{ gemGuid: gems[0].guid }], fusionLinks: 1 };
  const normalized = engine.autoNormalizeDraft(draft).draft;
  assert.deepEqual(normalized.affixes, draft.affixes);
  assert.equal(engine.getSlotBudget(normalized).gemSlots, 3);
  assert.equal(normalized.gems.length, 1);
  assert.equal(normalized.fusionLinks, 1); // first pair links automatically
  assert.equal(engine.getSlotBudget({ ...draft, extraGemSlots: 3 }).gemSlots, 4);
});

test('Unique sockets derive one automatic fusion on the first pair only', () => {
  const pair = ['2248649211323206320', '4477757756196945340'].map(gemGuid => ({ gemGuid }));
  for (const itemGuid of ['3220022798894100568', '3044636054273618990']) {
    // Midnight Blade and Falling Sky. The game's Potential fields do not drive their sockets.
    for (const strict of [true, false]) {
      for (const extraGemSlots of [0, 1, 2, 3]) {
        const expected = Number(extraGemSlots >= 1);
        const draft = { itemGuid, rarity: 3, level: 10, potentialGemSlots: 4,
          extraGemSlots, fusionLinks: expected ? 0 : 2, gems: [] };
        const budget = engine.getSlotBudget(draft);
        assert.equal(budget.gemSlots, 1 + extraGemSlots);
        assert.equal(budget.fusionLinks, expected);
        assert.equal(engine.autoNormalizeDraft(draft, { strict }).draft.fusionLinks, expected);
        assert.deepEqual(engine.getActiveFusionBonuses(draft), []);
        if (!expected) continue;
        for (const gems of [pair, [...pair].reverse()]) {
          const equipped = { ...draft, gems };
          const result = engine.validateDraft(equipped, { strict });
          assert.ok(result.valid, JSON.stringify(result.hardErrors));
          const bonuses = engine.getActiveFusionBonuses(equipped);
          assert.equal(bonuses.length, 1);
          assert.equal(bonuses[0].recipe.modifierGuid, '3330845481940134687');
          assert.match(bonuses[0].formattedZh, /10%/);
        }
      }
    }
    const four = { itemGuid, rarity: 3, extraGemSlots: 3, fusionLinks: 2 };
    assert.deepEqual(engine.getActiveFusionBonuses({ ...four, gems: [null, null, ...pair] }), []);
    assert.equal(engine.autoNormalizeDraft(four).draft.fusionLinks, 1);
  }
});

// 8. All 63 gems resolve valid enchantment GUIDs for all 8 GemEnchantSlots
test('All 63 gems resolve valid enchantments across all 8 GemEnchantSlots', () => {
  for (const gem of gems) {
    for (let s = 0; s < 8; s++) {
      const eg = gem.slotEnchMap[String(s)];
      assert.ok(eg && eg !== '0', `Gem ${gem.internalName} slot ${s} must map to non-zero enchGuid`);
      assert.ok(rulesData.affixes[eg], `Gem ${gem.internalName} slot ${s} enchGuid ${eg} must exist in affixes`);
    }
  }
});

// 9. Value curve interpolation (Level 1..10, ExaltStacks 0..3, twoHandedDoubleScaling)
test('formatAffixText interpolates real curves, Exalt bonus, and 2H double scaling', () => {
  const maxStam = affixes.find((a) => a.internalName === 'maxStaminaIncreased');
  assert.ok(maxStam);
  const t10_e0_1H = engine.formatAffixText(maxStam, 10, 0, 'zh', sword1H.guid);
  const t10_e3_1H = engine.formatAffixText(maxStam, 10, 3, 'zh', sword1H.guid);
  const t10_e0_2H = engine.formatAffixText(maxStam, 10, 0, 'zh', greatsword2H.guid);
  const t0_e0_1H = engine.formatAffixText(maxStam, 0, 0, 'zh', sword1H.guid);
  assert.ok(t0_e0_1H.includes('5'), `Level 0 expected 5, got: ${t0_e0_1H}`);
  assert.ok(t10_e0_1H.includes('15'), `Level 10 expected 15, got: ${t10_e0_1H}`);
  assert.ok(t10_e3_1H.includes('30'), `Level 10 Exalt 3 expected 30, got: ${t10_e3_1H}`);
  assert.ok(t10_e0_2H.includes('30'), `Level 10 2H double scaling expected 30, got: ${t10_e0_2H}`);
  assert.ok(!t10_e0_1H.includes('X') && !t10_e0_1H.includes('{0}'), 'No raw placeholders left');

  // Exalt 1 (+20%) & Exalt 2 (+50%)
  assert.ok(engine.formatAffixText(maxStam, 10, 1, 'zh', sword1H.guid).includes('18'));
  assert.ok(engine.formatAffixText(maxStam, 10, 2, 'zh', sword1H.guid).includes('22.5'));
});

// 10. autoNormalizeDraft transitions
test('autoNormalizeDraft cleans transitions cleanly', () => {
  const s1OnlyRune = runes.find((r) => r.compatibleClasses.includes(sword1H.weaponClass) && !r.compatibleClasses.includes(greatsword2H.weaponClass));
  const blueAffix = affixes.find((a) => !a.isFacet && !a.isGemOnly && a.enchType === 0 && (a.allowedItemMask & sword1H.enchantableBit) !== 0);
  const purpleAffix = affixes.find((a) => !a.isFacet && !a.isGemOnly && a.enchType === 1 && (a.allowedItemMask & sword1H.enchantableBit) !== 0);
  const ruby = gems.find((g) => g.familyName === 'Ruby' && g.tier === 1);

  // Blue -> White clears regular affixes & keeps White valid
  const normWhite = engine.autoNormalizeDraft({
    itemGuid: sword1H.guid,
    rarity: 0,
    potentialGemSlots: 4,
    fusionLinks: 2,
    affixes: [{ guid: blueAffix.guid }],
  });
  assert.equal(normWhite.draft.affixes.length, 0);
  assert.equal(normWhite.draft.fusionLinks, 2);
  assert.ok(normWhite.changesZh.length > 0);
  assert.equal(engine.validateDraft(normWhite.draft).valid, true);

  // 1H Sword -> 2H Greatsword strips incompatible 1H rune
  const norm2H = engine.autoNormalizeDraft({
    itemGuid: greatsword2H.guid,
    rarity: 1,
    runes: [{ slot: 0, runeGuid: s1OnlyRune.guid, unlocked: true }],
  });
  assert.equal(norm2H.draft.runes[0].runeGuid, '0');
  assert.ok(norm2H.changesZh.some((m) => m.includes('符文')));

  // Pipe forces White & clears affixes
  const normPipe = engine.autoNormalizeDraft({
    itemGuid: pipe.guid,
    rarity: 2,
    potentialGemSlots: 2,
    fusionLinks: 1,
    affixes: [{ guid: purpleAffix.guid }],
  });
  assert.equal(normPipe.draft.rarity, 0);
  assert.equal(normPipe.draft.fusionLinks, 0);
  assert.equal(normPipe.draft.affixes.length, 0);
  assert.equal(engine.validateDraft(normPipe.draft).valid, true);

  // Ring caps Magic & clears sockets/gems
  const normRing = engine.autoNormalizeDraft({
    itemGuid: ring.guid,
    rarity: 2,
    potentialGemSlots: 2,
    gems: [{ gemGuid: ruby.guid }],
  });
  assert.equal(normRing.draft.rarity, 1);
  assert.equal(normRing.draft.potentialGemSlots, 0);
  assert.equal(normRing.draft.gems.length, 0);
  assert.equal(engine.validateDraft(normRing.draft).valid, true);

  // Purple -> Blue strips plagued buff/curse
  const normBlue = engine.autoNormalizeDraft({
    itemGuid: sword1H.guid,
    rarity: 1,
    affixes: [{ guid: purpleAffix.guid }],
  });
  assert.equal(normBlue.draft.affixes.length, 0);
  assert.equal(engine.validateDraft(normBlue.draft).valid, true);
});

console.log(`\nALL ${passed} TESTS PASSED!`);
