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
}]));
const sent = [];
TrainerApiClient.prototype.getInfo = async () => ({});
TrainerApiClient.prototype.loadCatalogs = async function () {
  this.items = [{ ...fallingSky, cat: 0 }];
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
  assert.ok($('ttGemSection').hidden);
  assert.equal(pairShortcut(), null);
  for (const n of [1, 2, 3, 4]) assertUnavailable(n);

  $('btnModeNew').click();
  $('catalogGearGrid').querySelector('button').click();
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
w.close();
assert.deepEqual(errors, []);
console.log('Forge socket controls, preview and submitted inventory requests passed.');
