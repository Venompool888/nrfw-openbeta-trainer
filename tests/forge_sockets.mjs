// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% free / not for sale. See LICENSE and NOTICE.

// Same optional jsdom installation as session_views.mjs. No game or server required.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { createRequire } from 'node:module';
import { setTimeout as setTimer } from 'node:timers';
import { setImmediate } from 'node:timers/promises';

const { JSDOM } = createRequire(new URL('../obj/dom/package.json', import.meta.url))('jsdom');
const read = file => readFileSync(new URL('../web/forge/' + file, import.meta.url), 'utf8');
const rules = JSON.parse(read('forge_rules.json'));
const fallingSky = rules.items['3044636054273618990'];
const fixedRings = ['3169469747012599685', '1422090269706676108', '806096773973871765'].map(g => rules.items[g]);
const pickaxeGuid = '4493727730268945488';
const rodGuid = '3281884552852974859';
const hoeGuid = '749825899546659772';
const dom = new JSDOM(read('index.html'), { url: 'http://localhost/forge/' });
const w = dom.window;
const errors = [];
w.addEventListener('error', event => errors.push(event.message));
for (const name of ['window', 'document', 'location', 'localStorage', 'HTMLElement', 'Node', 'Image']) {
  globalThis[name] = w[name];
}
// A toast timer should not keep the test process alive.
globalThis.setTimeout = (...args) => setTimer(...args).unref();
globalThis.fetch = async url => {
  assert.equal(url, './forge_rules.json');
  return { ok: true, json: async () => rules };
};

// Use real Forge controls and API serialization. Replace the server with local fixtures.
const { TrainerApiClient } = await import('../web/shared/api.js');
localStorage.setItem('nrfw_forge_presets_v1', JSON.stringify([{
  name: 'v0.4.0', draft: {
    mode: 'grant_and_forge', itemGuid: fallingSky.guid, rarity: 3, level: 11,
    potentialGemSlots: 3, extraGemSlots: 1, fusionLinks: 2, storedPotential: 999,
    gems: [], affixes: [], runes: [],
  },
}, {
  name: 'Missing innate', draft: { mode: 'edit', itemGuid: fallingSky.guid,
    itemRef: { refIndex: 21, refVersion: 1 }, rarity: 1, level: 8, affixes: [{ guid: fallingSky.innateAffixes[1] }] },
}]));
const sent = [];
TrainerApiClient.prototype.getInfo = async () => ({});
TrainerApiClient.prototype.loadCatalogs = async function () {
  this.items = [{ ...fallingSky, cat: 0 }, { guid: hoeGuid, cat: 12 },
    ...fixedRings.map(item => ({ ...item, cat: 6 })),
    ...Object.values(rules.items).filter(i => i.cat === 'tool').map(i => ({ ...i, cat: 12 }))];
};
const ready = new Promise(resolve => {
  TrainerApiClient.prototype.connectSSE = function () { resolve(this); };
});
TrainerApiClient.prototype._fetchJson = async (path, { body }) => {
  sent.push({ path, body });
  return { ok: true };
};
await import('../web/forge/forge.js');
const api = await ready;
const $ = id => document.getElementById(id);
assert.ok($('forgeBannerAlert').hidden, $('forgeBannerAlert').textContent);
const items = Object.values(rules.items);
const gold = items.find(i => i.internalName === 'midnightBlade');
const sword = items.find(i => i.subType === 'straightSword' && !i.isUnique);
const ring = items.find(i => i.cat === 'ring' && !i.isUnique);
const gear = (refIndex, item, cat, rarity, potentialGemSlots, extraGemSlots) => ({
  refIndex, refVersion: 1, itemGuid: item.guid, level: 10, cat, rarity, potentialGemSlots, extraGemSlots,
});
api._handleSnapshot({
  connected: true, inWorld: true, writeAllowed: true, worldRevision: 23, bagRevision: 1,
  bagItems: [gear(1, gold, 0, 3, 0, 0), gear(2, gold, 0, 3, 4, 1),
    gear(3, sword, 0, 0, 1, 0), gear(4, ring, 6, 1, 0, 0)],
});

const button = (value, group = 'gemSlotBtns') =>
  [...$(group).querySelectorAll('button')].find(b => b.textContent === String(value));
const pairShortcut = () => $('fusionLinkBtns').querySelector('button[data-links="1"]');
const bridges = () => $('ttGemStrip').querySelectorAll('.tt-fusion-bridge').length;
function insertGem(index, gemGuid) {
  $('ttGemStrip').querySelectorAll('.tt-gem-slot')[index].click();
  const gem = rules.gems[gemGuid];
  const tier = [...document.querySelectorAll('.gem-tier-btn')].find(b =>
    b.title === gem.nameZh || b.title === gem.nameEn);
  assert.ok(tier, 'Missing gem ' + gem.nameZh);
  tier.click();
}
function assertUnavailable(value, group = 'gemSlotBtns') {
  const control = button(value, group);
  assert.ok(!control || control.disabled || control.closest('[hidden]'), `${group} must block ${value}`);
}
const preview = count => {
  assert.equal($('ttGemSummary').textContent.replace(/\s/g, ''), '0/' + count);
  assert.equal(button(count).getAttribute('aria-pressed'), 'true');
};
async function apply(refIndex) {
  $('btnApplyForge').click();
  await setImmediate();
  assert.equal(sent.length, 1, $('validationList').textContent);
  const { path, body } = sent.shift();
  assert.equal(path, '/api/inventory/customize-gear');
  assert.equal(body.refIndex, refIndex);
  assert.equal(body.mode, refIndex === undefined ? 'grant_and_forge' : 'edit');
  return body;
}

$('presetList').querySelector('button').click();
preview(3);
const legacy = await apply();
assert.equal(legacy.extraGemSlots, 2);
assert.equal(legacy.fusionLinks ?? 0, 0);

for (const strict of [true, false]) {
  if ($('chkStrictMode').checked !== strict) $('chkStrictMode').click();
  w.__nrfwSelectItem(1, 1);
  button(3).click();
  preview(3);
  const changed = await apply(1);
  assert.equal(changed.extraGemSlots, 2, `Midnight Blade 1→3, strict=${strict}`);
  assert.equal(changed.fusionLinks, undefined);
  for (const field of ['potentialGemSlots', 'storedPotential', 'affixes', 'runes', 'gems']) {
    assert.equal(changed[field], undefined, `Socket-only edit should not rewrite ${field}`);
  }
  assert.match($('potentialRuleHint').textContent, /1.*3/);
  assertUnavailable(0);
  assert.equal(bridges(), 1);
  assert.match($('ttFusionBonuses').textContent, /No Fusion/);
  button(1).click();
  assert.equal(bridges(), 0);
  assert.ok(!pairShortcut().disabled);
  pairShortcut().click();
  preview(2);
  assert.equal(bridges(), 1);
  assert.match($('ttFusionBonuses').textContent, /No Fusion/);
  const empty = await apply(1);
  assert.equal(empty.extraGemSlots, 1);
  assert.equal(empty.fusionLinks, undefined);
  assert.equal(empty.gems, undefined);
  const pair = ['2248649211323206320', '4477757756196945340'];
  insertGem(0, pair[0]);
  assert.match($('ttFusionBonuses').textContent, /No Fusion/);
  insertGem(1, pair[1]);
  assert.match($('ttFusionBonuses').textContent, /10%/);
  assert.equal($('ttGemSummary').textContent.replace(/\s/g, ''), '2/2');
  const filled = await apply(1);
  assert.equal(filled.extraGemSlots, 1);
  assert.equal(filled.fusionLinks, undefined);
  assert.deepEqual(filled.gems.map(g => g.gemGuid), pair);
  assert.deepEqual(filled.gems.map(g => g.enchGuid), ['1792526894503115817', '677874019925330239']);

  w.__nrfwSelectItem(2, 1);
  preview(2); // The stale Potential field must not override one extra socket.
  button(4).click();
  preview(4);
  assert.equal(bridges(), 1);
  assert.equal((await apply(2)).extraGemSlots, 3);

  w.__nrfwSelectItem(3, 1);
  preview(1);
  button(4).click();
  button(2, 'fusionLinkBtns').click();
  preview(4);
  const white = await apply(3);
  assert.equal(white.potentialGemSlots, 4);
  assert.equal(white.fusionLinks, 2);
  assert.equal(bridges(), 2);

  w.__nrfwSelectItem(4, 1);
  if (strict) {
    assert.ok($('ttGemSection').hidden);
    assert.equal(pairShortcut(), null);
    for (const n of [1, 2, 3, 4]) assertUnavailable(n);
  } else {
    // Gear Forge 2.0: Non-Unique Ring unlocks 1..4 sockets in Free Mode!
    assert.ok(!$('ttGemSection').hidden);
    button(4).click();
    preview(4);
    const freeRing = await apply(4);
    assert.equal(freeRing.freeMode, true);
    assert.equal(freeRing.potentialGemSlots, 4);
  }

  $('btnModeNew').click();
  $('catalogGearGrid').querySelector('button').click();
  assert.equal($('ttAffixList').children.length, fallingSky.innateAffixes.length);
  if (strict) assert.ok(!$('ttAffixList').querySelector('.tt-affix-rm'));
  else assert.ok($('ttAffixList').querySelector('.tt-affix-rm'));
  preview(1);
  button(4).click();
  preview(4);
  const created = await apply();
  assert.equal(created.targetGuid, fallingSky.guid);
  assert.equal(created.extraGemSlots, 3);
  assert.equal(created.fusionLinks, undefined);
  assert.equal(created.affixes, undefined, 'Do not overwrite generated Unique affixes with an empty list');
  assert.equal(created.runes, undefined, 'Do not clear generated Unique runes');
}
// Replay the clip with the actual Falling Sky staff, including a delayed inventory refresh.
const staff = {
  ...gear(5, fallingSky, 0, 3, 0, 0),
  affixes: fallingSky.innateAffixes.map(guid => ({ guid, level: 8, exaltStacks: 1 })),
};
api._handleSnapshot({ ...api.lastSnapshot, bagRevision: 2, bagItems: [staff] });
w.__nrfwSelectItem(5, 1);
button(3).click();
const staffEdit = await apply(5);
assert.equal(staffEdit.extraGemSlots, 2);
assert.equal(staffEdit.affixes, undefined);
assert.match($('potentialRuleHint').textContent, /1.*3/);
api._handleSnapshot({ ...api.lastSnapshot, bagRevision: 3, bagItems: [{ ...staff, extraGemSlots: 2 }] });
preview(3);
assert.match($('potentialRuleHint').textContent, /3.*3/);
$('ttAffixList').querySelector('.tt-tier-btn').click();
assert.equal((await apply(5)).affixes[0].level, 9);
const cloak = {
  ...gear(6, rules.items['2305769958957602402'], 3, 1, 0, 0),
  hasDurability: true, durability: 77, maxDurability: 100,
  affixes: [{guid: '876805194641067341', level: 4}, {guid: '1497191308546585326', level: 3}],
};
api._handleSnapshot({ ...api.lastSnapshot, bagRevision: 4, bagItems: [cloak] });
w.__nrfwSelectItem(6, 1);
assert.match($('ttPrimaryStats').textContent, /156/);
assert.doesNotMatch($('ttItemSub').textContent, /无|None|物理|Physical|猪鼻子/);
assert.match($('ttSecondaryStats').textContent, /22/);
$('rangeForgeLevel').value = '11';
$('rangeForgeLevel').dispatchEvent(new w.Event('input'));
assert.match($('ttPrimaryStats').textContent, /168/);
assert.match($('ttSecondaryStats').textContent, /(?:Poise|韧性防御)\s*4/);
assert.match($('ttSecondaryStats').textContent, /77\/100/);
assert.match($('ttAffixList').textContent, /14%.*(?:棱堡|Bastion)/);
assert.match($('ttAffixList').textContent, /13%/);
const rolled = () => [...$('ttAffixList').querySelectorAll('.tt-effect-value')].map(el => el.textContent);
assert.deepEqual(rolled(), ['14%', '20%', '8', '13%']);
assert.match($('ttAffixList').querySelector('.tt-effect-status').textContent, /棱堡|Bastion/);
assert.match($('ttAffixList').querySelector('.tt-effect-stat').textContent, /伤害抗性|Damage Resistance/);
$('ttAffixList').querySelector('.tt-tier-btn').click();
assert.deepEqual(rolled(), ['15%', '20%', '8', '13%']);
assert.match($('ttSetDesc').textContent, /10%.*4%/);
api._handleSnapshot({ ...api.lastSnapshot, bagRevision: 5, bagItems: [{ ...cloak, durability: 0 }] });
assert.match($('ttDurabilityText').textContent, /\b0\/100/);

// Four regular affixes leave only the two Plagued slots. The picker must
// preview promotion without editing the draft until a compatible row is used.
if (!$('chkStrictMode').checked) $('chkStrictMode').click();
const regular = ['106301669951071304', '876805194641067341', '451295366120013860', '1497191308546585326'];
const trait = '296866293315070988';
const curse = '87294062165085640';
const affixRow = guid => {
  const name = rules.affixes[guid].internalName;
  $('inputAffixSearch').value = name;
  $('inputAffixSearch').dispatchEvent(new w.Event('input'));
  const row = $('affixPickerList').querySelector(`button[data-affix-guid="${guid}"]`);
  assert.ok(row, name);
  return row;
};
// Fixed templates have different colors. Extra effects in Free mode use the
// remaining space after innate effects, independently of occupied sockets.
for (const item of fixedRings) {
  $('btnModeNew').click();
  $('catalogRarityPills').children[1 + item.uniqueRarity].click();
  [...$('catalogGearGrid').children].find(b => b.title === item.nameZh || b.title === item.nameEn).click();
  assert.equal($('ttAffixList').children.length, item.innateAffixes.length);
  assert.equal($('rarityCards').querySelector('.r-' + item.uniqueRarity).getAttribute('aria-pressed'), 'true');
  const created = await apply();
  assert.equal(created.targetGuid, item.guid);
  assert.equal(created.rarity, item.uniqueRarity);
  assert.equal(created.affixes, undefined);
  if (item.uniqueRarity === 1) {
    $('chkStrictMode').click();
    $('btnQuickAddAffix').click();
    affixRow(regular[0]).click();
    const custom = await apply();
    assert.equal(custom.rarity, item.uniqueRarity);
    assert.deepEqual(custom.affixes.slice(0, -1), item.innateAffixes.map(guid => ({ guid, level: 10, exaltStacks: 0 })));
    assert.equal(custom.affixes.at(-1).guid, regular[0]);
    $('chkStrictMode').click();
  }
}
$('catalogRarityPills').children[0].click();
const equipped = [fallingSky, ...fixedRings.slice(1)].map((item, i) => ({
  ...gear(21 + i, item, i ? 6 : 0, item.uniqueRarity, 0, i ? 0 : 3),
  affixes: item.innateAffixes.map(guid => ({ guid, level: 8, exaltStacks: 2 })),
  gems: i ? [] : [{ gemGuid: '2248649211323206320', enchGuid: '1792526894503115817', level: 8 }],
}));
api._handleSnapshot({ ...api.lastSnapshot, bagRevision: 6, bagItems: equipped });
for (const it of equipped) {
  if (!$('chkStrictMode').checked) $('chkStrictMode').click();
  w.__nrfwSelectItem(it.refIndex, 1);
  $('btnQuickAddAffix').click();
  assert.match($('affixTargetBanner').textContent, /自由模式|Free mode/i);
  assert.ok(!$('ttAffixList').querySelector('.tt-affix-rm'));
  affixRow(regular[0]).click();
  assert.equal($('ttAffixList').children.length, it.affixes.length);
  $('chkStrictMode').click();
  // Gear Forge 2.0: Deep Free Mode unlocks editing Unique innate affixes too!
  $('ttAffixList').querySelector('.tt-affix-body').click();
  assert.ok($('ttAffixList').querySelector('.is-selected'));
  $('ttAffixList').querySelector('.tt-affix-body').click(); // deselect back to add mode
  for (const guid of regular) affixRow(guid).click();
  const custom = await apply(it.refIndex);
  assert.equal(custom.freeMode, true);
  assert.equal(custom.rarity, it.rarity);
  assert.deepEqual(custom.affixes.slice(0, it.affixes.length), it.affixes);
  assert.deepEqual(custom.affixes.slice(it.affixes.length).map(a => a.guid), regular);
  assert.equal(custom.gems, undefined);
  assert.equal(custom.extraGemSlots, undefined);
  assert.equal($('ttAffixList').querySelectorAll('.tt-affix-rm').length, it.affixes.length + 4);
  $('ttAffixList').lastElementChild.querySelector('.tt-affix-body').click();
  $('affixTargetBanner').querySelector('button').click();
  assert.ok(!$('ttAffixList').querySelector('.is-selected'));
  $('ttAffixList').lastElementChild.querySelector('.tt-affix-body').click();
  affixRow(trait).click();
  const replaced = await apply(it.refIndex);
  assert.equal(replaced.affixes.at(-1).guid, trait);
  assert.equal(replaced.affixes.length, custom.affixes.length);
  $('ttAffixList').lastElementChild.querySelector('.tt-affix-rm').click();
  assert.equal($('ttAffixList').children.length, custom.affixes.length - 1);
}
// In Vanilla (Strict) mode, missing innate affixes on a Unique preset remain blocked!
if (!$('chkStrictMode').checked) $('chkStrictMode').click();
$('presetList').children[1].querySelector('button').click();
assert.ok($('btnApplyForge').disabled);
assert.match($('validationList').textContent, /固有词条|innate/i);
$('btnResetDraft').click();
assert.equal($('ttAffixList').children.length, fallingSky.innateAffixes.length);
const extraRing = { ...equipped[1], rarity: 2, affixes: [...equipped[1].affixes, { guid: regular[1], level: 4 }] };
api._handleSnapshot({ ...api.lastSnapshot, bagRevision: 7, bagItems: [extraRing] });
w.__nrfwSelectItem(extraRing.refIndex, 1);
$('rangeForgeLevel').value = '11';
$('rangeForgeLevel').dispatchEvent(new w.Event('input'));
const editExtra = await apply(extraRing.refIndex);
assert.equal(editExtra.rarity, 2);
assert.equal(editExtra.level, 11);
assert.equal(editExtra.affixes, undefined);
const four = { ...cloak, affixes: regular.map(guid => ({ guid, level: 7 })) };
const emptySocket = { ...four, refIndex: 7, affixes: four.affixes.slice(0, 3), potentialGemSlots: 1 };
const gem = rules.gems['2248649211323206320'];
const filledSocket = { ...emptySocket, refIndex: 8, gems: [{ gemGuid: gem.guid, enchGuid: gem.slotEnchMap['3'] }] };
const linked = { ...gear(12, sword, 0, 0, 4, 0), fusionLinks: 2 };
api._handleSnapshot({ ...api.lastSnapshot, bagRevision: 8, bagItems: [four, emptySocket, filledSocket, linked] });
w.__nrfwSelectItem(6, 1);
$('ttAffixList').querySelector('.tt-affix-body').click();
affixRow(trait).click();
const unchanged = await apply(6);
assert.equal(unchanged.rarity, 1, 'Replacing an affix must not trigger promotion');
assert.deepEqual(unchanged.affixes.map(a => a.guid), regular);
$('btnQuickAddAffix').click();
assert.match($('affixTargetBanner').textContent, /瘟疫|Plagued/);
const fifth = affixRow(trait);
assert.ok(!fifth.classList.contains('is-incompat'), 'offer promotion from four Magic affixes');
assert.match(fifth.textContent, /染疫|瘟疫|Plagued/);
assert.equal($('rarityCards').querySelector('.r-1').getAttribute('aria-pressed'), 'true');
fifth.click();
assert.equal($('ttBudgetPlagued').textContent, '1 / 2');
affixRow(curse).click();
const six = await apply(6);
assert.equal(six.rarity, 2);
assert.deepEqual(six.affixes.map(a => a.guid), [...regular, trait, curse]);
assert.equal(six.potentialGemSlots, 0);
assert.match($('affixTargetBanner').textContent, /替换|replace/);
affixRow('58366624331873129').click();
assert.equal($('ttAffixList').children.length, 6);

w.__nrfwSelectItem(7, 1);
const fourth = affixRow(regular[3]);
assert.match(fourth.textContent, /空孔|空宝石孔|empty socket/i);
fourth.click();
const reclaimed = await apply(7);
assert.equal(reclaimed.rarity, 1);
assert.equal(reclaimed.potentialGemSlots, 0);
assert.equal(reclaimed.gems, undefined, 'Reclaiming an empty socket must not request clearing live gems');
assert.deepEqual(reclaimed.affixes.map(a => a.guid), regular);
w.__nrfwSelectItem(8, 1);
affixRow(regular[3]).click();
const protectedGem = await apply(8);
assert.equal(protectedGem.potentialGemSlots, 1);
assert.equal(protectedGem.gems[0].gemGuid, gem.guid);
assert.equal(protectedGem.affixes.length, 3);
affixRow(trait).click();
const promotedWithGem = await apply(8);
assert.equal(promotedWithGem.rarity, 2);
assert.equal(promotedWithGem.potentialGemSlots, 1);
assert.deepEqual(promotedWithGem.gems, protectedGem.gems);

w.__nrfwSelectItem(12, 1);
const swordAffix = Object.values(rules.affixes).find(a => a.enchType === 0 && (a.allowedItemMask & sword.enchantableBit));
const linkedOption = affixRow(swordAffix.guid);
assert.match(linkedOption.textContent, /融合链接|Fusion links/);
linkedOption.click();
const keptLinks = await apply(12);
assert.equal(keptLinks.rarity, 0);
assert.equal(keptLinks.fusionLinks, 2);
assert.equal(keptLinks.affixes.length, 0);

// Only tools with a real enchantment pool may enter Forge. Old picks lack
// an enchantment component and have to start from Common.
const tool = (id, guid) => ({ ...gear(id, { guid }, 12, 0, 0, 0), hasEnchantment: false });
api._handleSnapshot({ ...api.lastSnapshot, bagRevision: 9,
  bagItems: [tool(9, pickaxeGuid), { ...tool(10, rodGuid), cat: 'tool' }, tool(11, hoeGuid)] });
assert.equal($('bagGearCount').textContent, '2');
w.__nrfwSelectItem(9, 1);
assert.ok($('ttGemSection').hidden && $('ttRuneSection').hidden && $('cfgPotentialGroup').hidden);
assert.ok($('facetList').closest('[hidden]'));
for (const tab of ['gems', 'runes']) assert.ok(document.querySelector('[data-cfg-tab="' + tab + '"]').hidden);
const damage = '2754115586588700025';
const normalToolAffix = affixRow(damage);
assert.match(normalToolAffix.textContent, /魔法|Magic/);
normalToolAffix.click();
const pick = await apply(9);
assert.equal(pick.rarity, 1);
assert.deepEqual(pick.affixes, [{ guid: damage, level: 10, exaltStacks: 0 }]);
for (const key of ['gems', 'runes', 'potentialGemSlots', 'extraGemSlots', 'storedPotential', 'fusionLinks', 'facet', 'hasFacet'])
  assert.equal(pick[key], undefined, key);
affixRow('4278976926337886529').click();
assert.equal((await apply(9)).rarity, 2);
w.__nrfwSelectItem(10, 1);
assert.ok($('rarityCards').querySelector('.r-2').disabled);
affixRow('1508787641482892059').click();
assert.equal($('ttAffixList').children.length, 0, 'A rod cannot be promoted to Plagued');
affixRow('2718944201058858275').click();
assert.equal((await apply(10)).rarity, 1);
$('btnModeNew').click();
[...$('catalogCatPills').children].find(b => /工具|Tool/.test(b.textContent)).click();
assert.equal($('catalogGearCount').textContent, '12');
$('catalogGearGrid').querySelector('button').click();
const newTool = await apply();
assert.equal(rules.items[newTool.targetGuid].cat, 'tool');
assert.equal(newTool.gems, undefined);

// Gear Forge 2.0 DOM verification: Free Mode #19 (Blue 6 affixes + 4 sockets + 2 fusion links + NPC warning),
// inline +/- Tier & Star Exalt, Advanced Base fields, and 3-mode Replace Template (#29 + #23 equipped guard).
api._handleSnapshot({
  ...api.lastSnapshot,
  bagRevision: 10,
  heroActiveModifierCount: 79,
  heroModifierCapacity: 81,
  heroPassiveRuneModCount: 14,
  heroPassiveRuneCapacity: 16,
  bagItems: [
    { ...gear(30, sword, 0, 1, 0, 0), affixes: regular.map(guid => ({ guid, level: 5, exaltStacks: 0 })) },
    { ...gear(31, sword, 0, 1, 0, 0), equipped: true },
  ],
});
w.__nrfwSelectItem(30, 1);
$('btnRuleFree').click();
button(4).click();
button(2, 'fusionLinkBtns').click();
$('btnQuickAddAffix').click();
affixRow(trait).click();
affixRow(curse).click();
assert.ok(!$('npcDowngradeBanner').hidden, 'NPC white-downgrade warning must show when regular+sockets>4');
assert.match($('meterHeroMods').textContent, /81/);
$('inputCreationLevel').value = '35';
$('inputCreationLevel').dispatchEvent(new w.Event('change'));
$('inputItemSeed').value = '123456';
$('inputItemSeed').dispatchEvent(new w.Event('change'));
const freePayload = await apply(30);
assert.equal(freePayload.freeMode, true);
assert.equal(freePayload.potentialGemSlots, 4);
assert.equal(freePayload.fusionLinks, 2);
assert.equal(freePayload.affixes.length, 6);
assert.equal(freePayload.creationLevel, 35);
assert.equal(freePayload.seed, 123456);

// Gear Forge 2.0 Persist-safe Gem Tier Switcher & Clear+3★ Maximize DOM test
const chipRuby = Object.values(rules.gems).find((g) => g.familyName === 'Ruby' && g.tier === 1);
const motRuby = Object.values(rules.gems).find((g) => g.familyName === 'Ruby' && g.tier === 2);
const clrRuby = Object.values(rules.gems).find((g) => g.familyName === 'Ruby' && g.tier === 3);
insertGem(0, chipRuby.guid);
const motBtn = $('gemActiveDetail').querySelector('button[data-gem-tier="1"]');
assert.ok(motBtn, 'Gem Tier switcher must render Mottled T5 button');
motBtn.click();
let gemPayload = await apply(30);
assert.equal(gemPayload.gems[0].gemGuid, motRuby.guid);
assert.equal(gemPayload.gems[0].level, 5);
$('btnMaxExalt').click();
gemPayload = await apply(30);
assert.equal(gemPayload.level, 34, 'Max All caps upgradeable gear at Open Beta Lv 34');
assert.equal(gemPayload.gems[0].gemGuid, clrRuby.guid, 'Max All upgrades socketed gem to persist-safe Clear T10');
assert.equal(gemPayload.gems[0].level, 10);
assert.equal(gemPayload.gems[0].exaltStacks, 3);

// Build 37081 DOM checks: quick level tier chips, Spruce Fishing Rod (30%, 3/3, Req Lv 8, hidden level diamond & weight),
// Band of Calmness (17%, hidden level diamond & Req Lv, plain Unique header), gold exalt diamond.
$('levelTierBtns').querySelector('button[data-lvl-preset="11"]').click();
assert.equal($('ttLevelBadge').hidden, false, 'Upgradeable weapon shows top-right level diamond');
assert.equal($('ttLevelBadge').textContent, 'Lv. 11');

const bandGuid = '354700320897262116';
const spruceRodGuid = '519310767279555426';
api._handleSnapshot({
  ...api.lastSnapshot,
  bagRevision: 11,
  bagItems: [
    {
      ...gear(40, { guid: spruceRodGuid }, 12, 1, 0, 0),
      level: 1,
      affixes: [
        { guid: '901108175084073593', level: 10, exaltStacks: 1 },
        { guid: '839627911448432948', level: 10, exaltStacks: 0 },
        { guid: '442516742511064750', level: 10, exaltStacks: 0 },
      ],
    },
    {
      ...gear(41, { guid: bandGuid }, 6, 1, 0, 0),
      level: 1,
      affixes: [{ guid: '72764995111685221', level: 10, exaltStacks: 0 }],
    },
  ],
});
$('btnRuleVanilla').click();
w.__nrfwSelectItem(40, 1);
assert.equal($('ttLevelBadge').hidden, true, 'Gathering tool hides top-right level diamond');
assert.equal($('ttBudgetRegular').textContent, '3 / 3', 'Blue gathering tool shows 3 / 3 budget in Vanilla');
assert.match($('ttSecondaryStats').textContent, /8/, 'Spruce Fishing Rod displays Req. level 8');
assert.doesNotMatch($('ttSecondaryStats').textContent, /重量|Wt/, 'Gathering tool hides weight');
assert.match($('ttAffixList').textContent, /30%/, 'Fishing rod affixes display 30% (not 0.3)');
assert.doesNotMatch($('ttAffixList').textContent, /0\.3/);
assert.ok($('ttAffixList').querySelector('.tt-exalt-diamond'), 'Exalted affix renders gold ◈ diamond');

w.__nrfwSelectItem(41, 1);
assert.equal($('ttLevelBadge').hidden, true, 'Ring hides top-right level diamond');
assert.equal($('ttBudgetRegular').textContent, '', 'Unique item shows plain Enchantments header without X/Y');
assert.doesNotMatch($('ttSecondaryStats').textContent, /需要等级|Req\. level/, 'Ring hides Req. level');
assert.match($('ttAffixList').textContent, /17%/, 'Band of Calmness nearby-enemy damage rounds to 17% (not 18%)');
assert.doesNotMatch($('ttAffixList').textContent, /18%/);

// Replace Template mode (#29 wording & #23 equipped weapon block)
api._handleSnapshot({
  ...api.lastSnapshot,
  bagRevision: 12,
  bagItems: [{ ...gear(31, sword, 0, 1, 0, 0), equipped: true }],
});
w.__nrfwSelectItem(31, 1);
$('btnModeTransform').click();
assert.match($('transformSourceBanner').textContent, /已装备|equipped/i);
$('catalogGearGrid').querySelector('button').click();
assert.ok($('btnApplyForge').disabled, 'Equipped weapon transform must be hard-blocked (#23)');

w.close();
assert.deepEqual(errors, []);
console.log('Forge sockets, tool enchantments, six-affix previews and submitted inventory requests passed.');
