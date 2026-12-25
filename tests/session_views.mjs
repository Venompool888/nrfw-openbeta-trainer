// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% free / not for sale. See LICENSE and NOTICE.

// Optional DOM smoke test. Run once per UI in separate Node processes.
// The game, LAN service and Android runtime are never started.
import { createRequire } from 'node:module';
import { readFileSync } from 'node:fs';
import assert from 'node:assert/strict';

const { JSDOM } = createRequire(new URL('../obj/dom/package.json', import.meta.url))('jsdom');
const kind = process.argv[2];
assert.ok(['mobile', 'pc'].includes(kind));
const mobile = kind === 'mobile';
const html = readFileSync(new URL(`../web/${kind}/index.html`, import.meta.url), 'utf8');
const dom = new JSDOM(html, { url: 'http://localhost/', pretendToBeVisual: true });
const w = dom.window;
for (const name of ['window', 'document', 'location', 'localStorage', 'HTMLElement', 'Element',
  'HTMLDialogElement', 'HTMLInputElement', 'navigator', 'Event', 'MouseEvent', 'MutationObserver',
  'requestAnimationFrame', 'getComputedStyle', 'CSS', 'Node', 'Image', 'HTMLCanvasElement',
  'CustomEvent', 'cancelAnimationFrame', 'Option']) {
  Object.defineProperty(globalThis, name, { value: w[name], configurable: true });
}
w.HTMLElement.prototype.scrollIntoView = () => {};
w.HTMLCanvasElement.prototype.getContext = () => null;
w.matchMedia = () => ({ matches: false, addEventListener() {} });
w.HTMLDialogElement.prototype.showModal = function() { this.open = true; };
w.HTMLDialogElement.prototype.close = function() { this.open = false; };
globalThis.fetch = () => { throw new Error('Unexpected network request'); };

const {
  TrainerApiClient,
  TRENCH_MAP_SCALE,
  inBlackTrench,
  projectActiveMap,
  unprojectActiveMap,
  onActiveMap,
} = await import('../web/shared/api.js');
let api;
const errors = [], sent = [];
w.addEventListener('error', ev => errors.push(ev.message));
console.error = (...args) => errors.push(args.join(' '));
// Hold bootstrap before connecting SSE, then feed the real event handlers.
TrainerApiClient.prototype.getInfo = function() {
  api = this;
  return new Promise(() => {});
};
TrainerApiClient.prototype._fetchJson = async (path, { body } = {}) => {
  if (path.startsWith('/api/catalog/')) return { spots: [], offers: [], whispers: [] };
  sent.push([path, body]);
  return { ok: true };
};
await import(`../web/${kind}/${kind}.js`);
assert.ok(api);
api._stopped = false;
api.connectionState = 'sse';
const tiles = [...document.querySelectorAll(mobile ? '#toggle-grid .m3-toggle-tile' : '#togglesGrid .toggle-tile')];
assert.equal(tiles.length, 7);
const button = el => mobile ? el.querySelector('input') : el;
const labels = () => tiles.map(el => el.querySelector(mobile ? '.toggle-label' : '.toggle-text').textContent);
const input = {
  connected: true, inWorld: true, writeAllowed: false, coopAvailable: true,
  playerCount: 2, localPlayer: 2, worldRevision: 23, bagRevision: 4, shortcutsRevision: 4,
  bagItems: [], shortcuts: [], classInsights: [], hasRecipeProgress: false, toggles: {},
  heroPos: { x: 0, y: 1, z: 2 }, hp: 80, maxHp: 100, maxFocus: 100, maxStamina: 100, level: 21,
};
api._handleSnapshot({ ...input });
const originals = labels();
assert.match(originals[0], /锁血|Lock HP/i);
assert.match(originals[3], /无敌|Invinc/i);
assert.ok(tiles.every(el => button(el).disabled));
const weatherButtons = () => [...document.querySelectorAll(mobile ? '[data-weather]' : '[data-wpreset]')];
assert.equal(weatherButtons().length, 8);
assert.ok(weatherButtons().every(btn => btn.disabled), 'weather must be disabled before entering a realm');
assert.equal(sent.length, 0);
if (mobile) {
  const btn = document.getElementById('btn-fab-spawn');
  assert.equal(btn.disabled, false);
  btn.click();
  assert.ok(document.getElementById('sheet-spawner').querySelector('footer').hidden);
  document.getElementById('sheet-spawner').close();
}
api._handleSnapshot({ ...input, worldRevision: 24, coopAvailable: false });
assert.ok(tiles.every(el => button(el).disabled));
const coop = { ...input, writeAllowed: true, realmWriteAllowed: false, worldRevision: 241, freeUpgradesAvailable: true,
  hasVerifiedFrame: true, hasPredictedFrame: true, predictionLead: 3 };
const localFrames = () => document.getElementById(mobile ? 'badge-frame' : 'frameBadge').textContent;
const extra = () => document.querySelector(mobile ? '#qol-infinitePoise' : '#qolTogglesGrid button');
const capabilities = { isSoloRealm: true, vendorsCanRestock: true, finley: { canRestock: true },
  realmTime: { available: true, writable: true, hourOfDay: 16 }, weather: { available: true, writable: true },
  qol: { infinitePoiseAvailable: true }, whispersCanUnlockAll: true, danosCanInstantFinish: true,
  danosProjects: [{ completed: false }] };
api._handleSnapshot({ ...coop, ...capabilities, localPlayer: 1, playerCount: 1 });
assert.match(localFrames(), /\+3/);
assert.ok(extra().disabled);
api._handleVitals({ worldRevision: 241, rosterPending: true, predictionLead: null });
assert.match(localFrames(), /成员变化中|Updating roster/);
api._handleVitals({ worldRevision: 241, rosterPending: false, predictionLead: 0 });
assert.match(localFrames(), /\+0/);
document.querySelector('[data-tab="finley"]').click();
const worldButtons = (mobile
  ? ['btn-finley-restock', 'btn-restock-all-vendors', 'tgl-clock-pause', 'btn-unlock-whispers', 'btn-danos-finish']
  : ['btnFinleyRestock', 'btnRestockAllWorld', 'rangeRealmHour', 'btnTimePause', 'btnWeatherDynamic', 'btnUnlockAllWhispers', 'btnDanosFinish']
).map(id => document.getElementById(id));
assert.ok(worldButtons.every(btn => btn.disabled));
api._handleSnapshot({ ...coop, ...capabilities, worldRevision: 240, coopAvailable: false, realmWriteAllowed: true });
assert.ok(worldButtons.every(btn => !btn.disabled));
assert.ok(!extra().disabled);
worldButtons[0].click();
assert.deepEqual(sent.pop(), ['/api/finley/restock', { worldRevision: 240 }]);
api._handleSnapshot({ ...coop, ...capabilities, rosterPending: false });
assert.ok(worldButtons.every(btn => btn.disabled));
worldButtons[0].click();
assert.ok(!sent.some(([url]) => url === '/api/finley/restock'));
document.querySelector('[data-tab="core"]').click();
api._handleSnapshot(coop);
const modeLabel = () => document.getElementById(mobile ? 'status-text' : 'connLabel').textContent;
const scope = mobile ? document.getElementById('hint-toggles') : document.querySelector('[data-i18n="secToggles"]');
assert.match(scope.textContent, /F1–F6/);
assert.match(document.getElementById(mobile ? 'hint-qol' : 'soloRealmBadge').textContent, /F7.*(单人|solo)/i);
assert.match(modeLabel(), /实验性联机|Experimental co-op/i);
assert.match(modeLabel(), /P2/);
assert.deepEqual(labels().slice(0, 6), originals.slice(0, 6));
assert.equal(button(tiles[6]).disabled, true);
assert.equal(document.getElementById(mobile ? 'btn-trigger-nearest' : 'btnScTriggerNearest').disabled, true);
for (const el of tiles.slice(0, 6)) {
  assert.equal(button(el).disabled, false);
  button(el).click();
}
assert.deepEqual(sent.filter(([path]) => path === '/api/toggles').map(([,body]) => {
  assert.equal(body.worldRevision, 241);
  return Object.keys(body).find(key => key !== 'worldRevision');
}), ['lockHp', 'lockStamina', 'infiniteFocus', 'invincible', 'invisible', 'infiniteDurability']);
api._handleVitals({ worldRevision: 241, pendingToggleMask: 8, toggles: { invincible: true } });
assert.equal(button(tiles[3]).getAttribute('aria-busy'), 'true');
api._handleVitals({ worldRevision: 241, pendingToggleMask: 0, toggles: { invincible: true } });
assert.equal(button(tiles[3]).getAttribute('aria-busy'), 'false');
// Hold the HTTP reply and send two clicks without a new SSE snapshot.
// The pair must resolve in order, with no optimistic change to the other tiles.
await new Promise(resolve => setImmediate(resolve));
const send = api._fetchJson;
const delayed = [];
api._fetchJson = (path, { body }) => new Promise(resolve => delayed.push({ path, body, resolve }));
const finish = async (i, toggleRevision) => {
  delayed[i].resolve({ ok: true, toggleRevision });
  await new Promise(resolve => setImmediate(resolve));
};
api._handleSnapshot({ ...coop, worldRevision: 301, toggleRevision: 40 });
button(tiles[0]).click();
button(tiles[0]).click();
assert.equal(delayed.length, 1);
assert.deepEqual(delayed[0].body, { lockHp: true, worldRevision: 301 });
button(tiles[3]).click();
assert.deepEqual(delayed[1].body, { invincible: true, worldRevision: 301 });
await finish(0, 41);
assert.deepEqual(delayed[2].body, { lockHp: false, worldRevision: 301 });
await finish(1, 42);
await finish(2, 43);
// A delayed vitals event predating the cancellation cannot reverse the next click.
api._handleVitals({ worldRevision: 301, toggleRevision: 42, toggles: { lockHp: true, invincible: true } });
button(tiles[0]).click();
assert.deepEqual(delayed[3].body, { lockHp: true, worldRevision: 301 });
await finish(3, 44);
// A current server snapshot supersedes any earlier local choice, even if a
// different client made the most recent change.
api._handleVitals({ worldRevision: 301, toggleRevision: 45, toggles: { lockHp: false, invincible: true } });
button(tiles[0]).click();
button(tiles[0]).click();
assert.deepEqual(delayed[4].body, { lockHp: true, worldRevision: 301 });
api._handleSnapshot(coop);
await finish(4, 46);
assert.equal(delayed.length, 5); // no queued second input in the next session
api._fetchJson = send;
// Use real click handlers with a GUID well above the safe JS integer limit.
// Another item then reuses the same slot while a draft is open.
const stack = { itemGuid: '4447920109930538643', refIndex: 5, refVersion: 1,
  rarity: 0, count: 2, equipped: false, level: 1, affixes: [], gems: [] };
const nextStack = { ...stack, itemGuid: '4258654291351662231', count: 37 };
for (const bi of [stack, nextStack]) api.itemsByGuid.set(bi.itemGuid, {
  guid: bi.itemGuid, cat: 9, icon: -1, nameZh: '测试物品', nameEn: 'Item',
});
api._handleSnapshot({ ...coop, bagRevision: 5, bagItems: [stack] });
if (mobile) document.querySelector('[data-tab="inventory"]').click();
const pick = () => document.querySelector(mobile ? '#inv-grid .inv-tile' : '#invGrid .inv-slot').click();
const bagTab = i => document.querySelectorAll(mobile ? '#bag-cat-chips button' : '#bagCategoryBar button')[i];
assert.match(bagTab(0).textContent, /全身|Worn/);
const grid = document.getElementById(mobile ? 'inv-grid' : 'invGrid');
assert.equal(grid.querySelectorAll('.worn-empty').length, 15);
assert.equal(grid.querySelectorAll('button').length, 0, 'loose food does not appear on the body');
const worn = [9, 10, 7, 0, 3, 14, 28, 33, 26].map((slot, i) => ({
  ...stack, refIndex: 50 + i, equipped: true, equipSlotIndex: slot, level: 10 + i, count: 1,
}));
const gearView = { ...coop, bagRevision: 51, activeHandIndex: 1, activeOffhandIndex: 2, bagItems: [...worn, stack] };
api._handleSnapshot(gearView);
assert.equal(grid.children.length, 15);
assert.deepEqual([...grid.children].map((e, i) => e.tagName === 'BUTTON' ? i : -1).filter(i => i >= 0),
  [0, 1, 2, 5, 8, 9, 14]);
assert.equal(grid.children[0].querySelector('.worn-level').textContent, '11');
assert.equal(grid.children[1].querySelector('.worn-level').textContent, '12');
api._handleSnapshot({ ...gearView, activeHandIndex: 0 });
assert.equal(grid.children[0].querySelector('.worn-level').textContent, '10');
if (!mobile) {
  grid.children[0].click();
  const search = document.getElementById('inputBagSearch');
  search.value = 'no-such-item';
  search.dispatchEvent(new w.Event('input'));
  assert.equal(grid.querySelectorAll('.worn-empty').length, 15);
  assert.equal(document.getElementById('btnItemStatsApply').disabled, true);
  search.value = '';
  search.dispatchEvent(new w.Event('input'));
}
api._handleSnapshot({ ...coop, bagRevision: 5, bagItems: [stack] });
bagTab(2).click();
pick();
const quantity = document.getElementById(mobile ? 'input-insp-count' : 'inputItemCount');
const save = document.getElementById(mobile ? 'btn-insp-save-stats' : 'btnItemStatsApply');
quantity.value = '17';
save.click();
assert.deepEqual(sent.at(-1), ['/api/inventory/edit-stats', { worldRevision: 241,
  refIndex: 5, refVersion: 1, expectedGuid: stack.itemGuid, setCount: true, count: 17 }]);
if (!mobile) {
  pick();
  assert.equal(document.getElementById('qtyPopover').hidden, false);
}
quantity.value = '99';
quantity.dispatchEvent(new w.Event('input', { bubbles: true }));
api._handleSnapshot({ ...coop, bagRevision: 6, bagItems: [nextStack] });
if (!mobile) assert.equal(document.getElementById('qtyPopover').hidden, true);
assert.equal(quantity.value, '37');
api._handleSnapshot({ ...coop, bagRevision: 7, bagItems: [] });
if (mobile) assert.equal(document.getElementById('sheet-item').open, false);
const before = sent.length;
save.click();
assert.equal(sent.length, before);
// The new directional controls and the crank's bridge-independent path
// must all honour the realm scope, while leaving radar rows visible.
document.querySelector('[data-tab="finley"]').click();
document.getElementById(mobile ? 'btn-world-sub-shortcuts' : 'btnWorldModeShortcuts').click();
const crank = { worldId: 74, instanceGuid: -58, entityIndex: 6, entityVersion: -21,
  kind: 10, isCore: true, isOpen: false, canOpen: true, canClose: true, isReusable: true,
  isDisabled: false, distance: 5, dx: 3, dy: 0, dz: 4, descZh: '转轮', descEn: 'Crank' };
const actions = () => [...document.querySelectorAll(mobile ? '.sc-actions button' : '.sc-row-actions button')];
api._handleSnapshot({ ...coop, shortcutsRevision: 83, shortcuts: [{ ...crank }] });
assert.equal(actions().length, 2);
assert.ok(actions().every(el => el.disabled));
const nearest = document.getElementById(mobile ? 'btn-trigger-nearest' : 'btnScTriggerNearest');
assert.ok(nearest.disabled);
const solo = { ...coop, coopAvailable: false, realmWriteAllowed: true, worldRevision: 242,
  shortcutBridgeReady: false, shortcutsRevision: 84, shortcuts: [{ ...crank, worldId: 75 }] };
api._handleSnapshot(solo);
assert.doesNotMatch(modeLabel(), /实验性|Experimental/i);
const stale = actions();
assert.equal(stale.length, 2);
assert.ok(stale.every(el => !el.disabled) && !nearest.disabled);
stale[1].click();
assert.equal(sent.at(-1)[0], '/api/shortcuts/close');
assert.equal(sent.at(-1)[1].worldId, 75);
assert.equal(sent.at(-1)[1].worldRevision, 242);
api._handleSnapshot({ ...coop, worldRevision: 243, shortcutsRevision: 85, shortcuts: [{ ...crank, worldId: 76 }] });
const length = sent.length;
stale[0].click();
stale[1].click();
assert.equal(sent.length, length);
assert.ok(actions().every(el => el.disabled) && nearest.disabled);
const ladder = { ...crank, kind: 1, instanceGuid: -2042505619, worldId: 77, isOpen: true,
  canOpen: false, isReusable: false, descZh: '踢落梯子', descEn: 'Kick-down Ladder' };
api._handleSnapshot({ ...coop, coopAvailable: false, accessMode: 'risk', riskModeActive: true,
  realmWriteAllowed: true, worldRevision: 244, shortcutBridgeReady: true, shortcutsRevision: 86, shortcuts: [ladder] });
const [openLadder, closeLadder] = actions();
assert.ok(openLadder.disabled && !closeLadder.disabled && nearest.disabled);
closeLadder.click();
assert.equal(sent.at(-1)[0], '/api/shortcuts/close');
assert.equal(sent.at(-1)[1].worldRevision, 244);
assert.equal(sent.at(-1)[1].instanceGuid, ladder.instanceGuid);
api._handleSnapshot({ ...coop, worldRevision: 245, shortcutsRevision: 87, shortcuts: [ladder] });
const afterRisk = sent.length;
closeLadder.click();
assert.equal(sent.length, afterRisk);
assert.ok(actions().every(el => el.disabled));
api._handleSnapshot({ ...solo, weather: { available: true, writable: true, presetId: 6 } });
assert.ok(weatherButtons().every(btn => !btn.disabled));
api.disconnect();
assert.ok(tiles.every(el => button(el).disabled));
assert.ok(weatherButtons().every(btn => btn.disabled && btn.getAttribute('aria-pressed') === 'false'));
api._stopped = false;
api.connectionState = 'sse';
api._handleSnapshot({ ...input, worldRevision: 25, coopAvailable: false, writeAllowed: true, realmWriteAllowed: true, freeUpgradesAvailable: true });
assert.ok(tiles.every(el => !button(el).disabled));
assert.deepEqual(labels().slice(0, 6), originals.slice(0, 6));
button(tiles[0]).click();
assert.equal(sent.at(-1)[0], '/api/toggles');
assert.equal(sent.at(-1)[1].worldRevision, 25);

// The world controls must use the same session-aware requests as F1–F7.
const flush = () => new Promise(resolve => setImmediate(resolve));
const id = (mobileId, pcId) => document.getElementById(mobile ? mobileId : pcId);
const world = { ...solo, worldRevision: 3001, isSoloRealm: true,
  qol: { infinitePoise: false, infinitePoiseAvailable: true }, realmTime: { writable: true },
  weather: { writable: true }, finley: { canRestock: true }, danosCanInstantFinish: true,
  danosProjects: [{ completed: false }], whispersCanUnlockAll: true, shortcuts: [] };
api._handleSnapshot(world);
const qolButton = () => document.querySelector(mobile ? '#qol-infinitePoise' : '#qolTogglesGrid button');
const poise = qolButton();
poise.focus();
api._handleVitals({ worldRevision: 3001, hp: 77 });
assert.ok(document.activeElement === qolButton(), 'vitals interrupted a focused QoL control');
const clickPost = (element, path, expected) => {
  assert.ok(element && !element.disabled, path + ' should be enabled');
  const start = sent.length;
  element.click();
  assert.deepEqual(sent.slice(start), [[path, { worldRevision: 3001, ...expected }]]);
};
clickPost(poise, '/api/qol', { infinitePoise: true });
document.querySelector('[data-tab="finley"]').click();
clickPost(id('btn-finley-restock', 'btnFinleyRestock'), '/api/finley/restock', {});
clickPost(id('btn-danos-finish', 'btnDanosFinish'), '/api/world/danos-finish', {});
clickPost(id('btn-unlock-whispers', 'btnUnlockAllWhispers'), '/api/whispers/unlock-all', {});
const noon = document.querySelector(mobile ? '[data-tod="noon"]' : '[data-preset="noon"]');
const rain = document.querySelector(mobile ? '[data-weather="2"]' : '[data-wpreset="2"]');
clickPost(noon, '/api/world/time', { preset: 'noon' });
clickPost(rain, '/api/world/weather', { preset: 2 });
api._handleSnapshot({ ...coop, worldRevision: 3002, isSoloRealm: false, danosProjects: [{ completed: false }],
  weather: { available: true, writable: true, presetId: 7 } });
for (const control of [qolButton(), noon, ...weatherButtons(), id('btn-finley-restock', 'btnFinleyRestock'),
    id('btn-restock-all-vendors', 'btnRestockAllWorld'), id('btn-danos-finish', 'btnDanosFinish'),
    id('btn-unlock-whispers', 'btnUnlockAllWhispers')]) {
  assert.equal(control.disabled, true, control.id + ' must be disabled in co-op');
}

// Weather state comes from the host. A dynamic downpour selects Auto, not both rain presets.
{
  const update = weather => api._handleSnapshot({ ...world, weather: { available: true, writable: true, ...weather } });
  const selected = expected => {
    for (const [i, btn] of weatherButtons().entries()) {
      assert.equal(Number(btn.dataset.weather ?? btn.dataset.wpreset), i);
      assert.equal(btn.getAttribute('aria-pressed'), String(i === expected), btn.textContent);
      if (mobile) assert.equal(btn.classList.contains('is-active'), i === expected);
    }
    if (!mobile) assert.equal(document.getElementById('btnWeatherDynamic').getAttribute('aria-pressed'), String(expected === 0));
  };
  const label = id('val-weather-preset', 'valWeatherPreset');
  update({ presetNameZh: '暴雨雷暴', presetNameEn: 'Heavy Storm' });
  selected(3);
  update({ presetNameEn: 'Heavy Rain' });
  selected(7);
  assert.ok(weatherButtons().slice(0, 6).every(btn => !btn.disabled));
  assert.ok(weatherButtons().slice(6).every(btn => btn.disabled), 'legacy host accepts IDs 0–5 only');
  update({ presetId: 0, presetNameZh: '阴天', presetNameEn: 'Overcast' });
  selected(-1);
  for (const [preset, zh, en] of [[3, '雷暴', 'Storm'], [6, '雪天', 'Snow'], [7, '暴雨', 'Heavy Rain']]) {
    const btn = weatherButtons()[preset];
    assert.equal(btn.textContent, zh);
    clickPost(btn, '/api/world/weather', { preset });
    update({ presetId: preset, presetNameZh: zh, presetNameEn: en });
    selected(preset);
    assert.equal(label.textContent, zh);
  }
  id('btn-lang-toggle', 'btnLang').click();
  assert.deepEqual([3, 6, 7].map(i => weatherButtons()[i].textContent), ['Storm', 'Snow', 'Heavy Rain']);
  assert.equal(label.textContent, 'Heavy Rain');
  selected(7);
  id('btn-lang-toggle', 'btnLang').click();
  clickPost(weatherButtons()[0], '/api/world/weather', { preset: 0 });
  selected(7);
  update({ presetId: 7, dynamicEnabled: true, presetNameZh: '暴雨', presetNameEn: 'Heavy Rain' });
  selected(0);
  assert.equal(label.textContent, '暴雨');
  update({ presetId: 6, writable: false });
  selected(6);
  const count = sent.length;
  for (const btn of weatherButtons()) {
    assert.ok(btn.disabled);
    btn.click();
  }
  assert.equal(sent.length, count);
  update({ presetId: 6, available: false });
  selected(-1);
  assert.ok(weatherButtons().every(btn => btn.disabled));
}
await flush();
document.querySelector(mobile ? '[data-tab="inventory"]' : '[data-tab="items"]').click();

// Fixed templates can have any rarity. The catalog and grant controls must
// agree, and selecting a template must not send a previously chosen override.
const fixedRings = ['3169469747012599685', '794941576187610883', '1570082056291742367', '4058128398977305389']
  .map((guid, uniqueRarity) => ({ guid, uniqueRarity, isUnique: true, cat: 6, icon: -1, nameEn: 'Ring ' + uniqueRarity }));
api.items = [...fixedRings, { guid: '4410110109858048500', isUnique: false, cat: 0, icon: -1, nameEn: 'Hammer' }];
for (const item of api.items) api.itemsByGuid.set(item.guid, item);
if (mobile) document.getElementById('btn-fab-spawn').click();
else {
  document.getElementById('inputSpawnSearch').dispatchEvent(new w.Event('input'));
  document.getElementById('chkSpawnRarity').checked = true;
}
const spawnRows = () => document.querySelectorAll(mobile ? '#spawner-results button' : '#spawnList button');
const spawnRarity = id('select-spawn-rar', 'selectSpawnRarity');
spawnRarity.value = '3';
for (const { uniqueRarity: r } of fixedRings) {
  const label = [/普通|Common/, /魔法|Magic/, /瘟疫|Plagued/, /独特|Unique/][r];
  assert.match(spawnRows()[r].textContent, label);
  spawnRows()[r].click();
  assert.ok(spawnRarity.disabled);
  assert.match(spawnRarity.selectedOptions[0].textContent, label);
}
spawnRows()[4].click();
assert.equal(spawnRarity.disabled, false);
spawnRows()[1].click();
id('btn-spawn-give', 'btnGiveItem').click();
assert.equal(sent.at(-1)[0], '/api/inventory/give');
assert.equal(sent.at(-1)[1].itemGuid, fixedRings[1].guid);
assert.equal(sent.at(-1)[1].overrideRarity, false);
await flush();

// The host distinguishes gathering tools from farm tools in the same category.
const pickaxe = { ...stack, itemGuid: '4493727730268945488', count: 1, hasStats: true, hasEnchantment: false };
const hoe = { ...pickaxe, itemGuid: '749825899546659772', hasEnchantment: true };
for (const tool of [pickaxe, hoe]) {
  api.itemsByGuid.set(tool.itemGuid, { guid: tool.itemGuid, cat: 12, icon: -1, nameEn: tool === hoe ? 'Hoe' : 'Pickaxe',
    cap: { stats: true, enchantable: tool === pickaxe, maxRarity: tool === pickaxe ? 2 : -1, sockets: false, potential: false } });
}
const damage = { guid: '4071462994323852596', nameEn: 'Double tool damage', enchType: 0 };
api.affixes = [damage];
api.affixesByGuid.set(damage.guid, damage);
api._handleSnapshot({ ...world, bagRevision: 74, bagItems: [pickaxe] });
bagTab(1).click();
pick();
if (mobile) {
  assert.equal(document.getElementById('sec-insp-affixes').hidden, false);
  assert.ok(document.getElementById('sec-insp-potential').hidden);
  assert.ok(document.getElementById('insp-facet-box').hidden);
  document.getElementById('btn-affix-add').click();
  document.querySelector('#affix-results button').click();
} else {
  assert.ok(document.getElementById('selectPotSockets').disabled);
  assert.ok(document.getElementById('selectForgeSlots').disabled);
  assert.ok(document.getElementById('selectForgeLinks').disabled);
  assert.ok(document.getElementById('selectForgeRar').options[3].disabled);
  assert.ok(document.getElementById('btnAffixSetFacet').disabled);
  document.getElementById('btnModeAffix').click();
  document.getElementById('inputAffixSearch').dispatchEvent(new w.Event('input'));
  document.querySelector('#affixCatalogList button').click();
  document.getElementById('btnAffixAdd').click();
}
clickPost(id('btn-insp-save-affixes', 'btnAffixApply'), '/api/inventory/edit-affixes', {
  refIndex: 5, refVersion: 1, expectedGuid: pickaxe.itemGuid, autoUpgradeRarity: true,
  affixes: [{ guid: damage.guid, level: 10, exaltStacks: 0 }],
});
await flush();
if (mobile) document.getElementById('btn-close-sheet-item').click();
else {
  document.getElementById('btnModeForge').click();
  clickPost(document.getElementById('btnForgeGodRoll'), '/api/inventory/forge', {
    refIndex: 5, refVersion: 1, expectedGuid: pickaxe.itemGuid, level: 40, rarity: 2,
    potentialGemSlots: 0, fusionLinks: 0, affixes: [{ guid: damage.guid, level: 10, exaltStacks: 3 }],
  });
  await flush();
}
api._handleSnapshot({ ...world, bagRevision: 75, bagItems: [hoe] });
pick();
if (mobile) {
  assert.ok(document.getElementById('sec-insp-affixes').hidden);
  assert.ok(document.getElementById('btn-insp-open-forge').hidden);
  document.getElementById('btn-close-sheet-item').click();
} else {
  assert.ok(document.getElementById('btnAffixApply').disabled);
  assert.ok(document.getElementById('btnForgeGodRoll').disabled);
}

// Regular inventory controls use the same single extra socket for Unique 2+1.
const blade = { ...stack, itemGuid: '3220022798894100568', rarity: 3, count: 1,
  hasStats: true, extraGemSlots: 0, fusionLinks: 0 };
api.itemsByGuid.set(blade.itemGuid, { guid: blade.itemGuid, cat: 0, icon: -1,
  nameZh: '午夜来客', nameEn: 'Midnight Blade', isUnique: true });
// A worn copy, even in a reserve hand, must never hide a spare of the same model.
const onBody = { ...blade, equipped: true, equipSlotIndex: 9, refIndex: 72, level: 11 };
const reserved = { ...onBody, refIndex: 73, equipSlotIndex: 10 };
const shovel = { ...onBody, refIndex: 74, itemGuid: '4053533255464092146', equipSlotIndex: 28 };
api.itemsByGuid.set(shovel.itemGuid, { cat: 12, icon: -1, nameZh: '铁铲', nameEn: 'Iron Shovel' });
const bagPair = [onBody, reserved, shovel, blade];
api._handleSnapshot({ ...world, bagRevision: 76, bagItems: bagPair });
bagTab(0).click();
assert.equal(grid.querySelectorAll('button').length, 2);
if (!mobile) grid.children[0].click();
bagTab(1).click();
assert.equal(grid.querySelectorAll('button').length, 1);
assert.equal(grid.querySelector('.tile-equipped, .inv-slot-eq-badge'), null);
if (!mobile) assert.equal(document.getElementById('btnItemStatsApply').disabled, true);
pick();
api._handleSnapshot({ ...world, bagRevision: 77, bagItems: [...bagPair.slice(0, 3),
  { ...blade, equipped: true, equipSlotIndex: 11 }] });
assert.equal(grid.querySelectorAll('button').length, 0);
if (mobile) assert.equal(document.getElementById('sheet-item').open, false);
else assert.equal(document.getElementById('btnItemStatsApply').disabled, true);
api._handleSnapshot({ ...world, bagRevision: 79, bagItems: bagPair });
assert.equal(grid.querySelectorAll('button').length, 1);
pick();
const extraSocket = id('input-pot-extra', 'selectPotSockets');
assert.match(id('insp-pot-note', 'inspectorCapNote').textContent, /2.*\+ 1/);
extraSocket.value = '1';
extraSocket.dispatchEvent(new w.Event('change', { bubbles: true }));
if (!mobile) assert.equal(document.getElementById('selectFusionLinks').value, '1');
clickPost(id('btn-insp-save-pot', 'btnPotentialApply'), '/api/inventory/edit-stats',
  { refIndex: 5, refVersion: 1, expectedGuid: blade.itemGuid, setExtraGemSlots: true, extraGemSlots: 1 });
await flush();
if (mobile) document.getElementById('btn-close-sheet-item').click();

// A preset must not silently retarget a replacement item or the next world.
const equipment = { ...stack, rarity: 0, potentialGemSlots: 0, hasStats: true };
api.itemsByGuid.get(equipment.itemGuid).cat = 0;
api._handleSnapshot({ ...world, bagRevision: 80, bagItems: [equipment] });
pick();
const preset = { id: 'test', nameZh: '测试', nameEn: 'Test', itemGuid: stack.itemGuid };
api._fetchJson = async (path, options) => {
  if (path === '/api/presets') return { presets: [preset] };
  return send(path, options);
};
const openPresets = async () => {
  id('btn-insp-open-forge', 'btnModeForge').click();
  await flush();
};
const fetchPresets = api._fetchJson;
if (mobile) {
  document.getElementById('btn-close-sheet-item').click();
  document.getElementById('btn-open-presets').click();
  await flush();
  const start = sent.length;
  document.getElementById('input-preset-name').value = 'No selection';
  document.getElementById('btn-preset-save-current').click();
  assert.equal(sent.length, start, 'a closed inspector must not supply a stale item');
  api._fetchJson = async () => { throw new Error('preset_delete_failed'); };
  document.querySelector('.preset-actions .m3-btn-outlined').click();
  await flush();
  assert.ok(document.querySelector('.preset-card'), 'rejected delete removed preset');
  document.getElementById('btn-close-sheet-presets').click();
  pick();
} else {
  const fileInput = document.getElementById('inputPresetFile');
  const file = { text: async () => JSON.stringify([preset, { ...preset, id: 'bad' },
    { ...preset, itemGuid: Number(stack.itemGuid) }, { ...preset, itemLevel: 'oops' }]) };
  Object.defineProperty(fileInput, 'files', { value: [file] });
  api._fetchJson = async (path, options) => {
    if (options?.body.id === 'bad') throw new Error('preset_save_failed');
    return fetchPresets(path, options);
  };
  const beforeImport = sent.length;
  fileInput.dispatchEvent(new w.Event('change'));
  await flush();
  assert.ok(document.getElementById('toast').classList.contains('toast-err'));
  assert.match(document.getElementById('toast').textContent, /1.*3.*GUID/);
  assert.deepEqual(sent.slice(beforeImport), [['/api/presets/save', preset]]);
}
api._fetchJson = fetchPresets;
await openPresets();
const target = { refIndex: 5, refVersion: 1, expectedGuid: equipment.itemGuid };
const forgePreset = () => document.querySelector('.preset-actions button');
clickPost(forgePreset(), '/api/presets/apply', { id: 'test', ...target });
await flush();
if (!mobile) {
  document.getElementById('btnForgeGodRoll').click();
  const [route, payload] = sent.at(-1);
  assert.equal(route, '/api/inventory/forge');
  for (const [key, value] of Object.entries({ ...target, worldRevision: 3001 })) assert.equal(payload[key], value);
  window.prompt = () => 'Test';
  document.getElementById('btnPresetSaveCurrent').click();
  const [savePath, saved] = sent.at(-1);
  assert.equal(savePath, '/api/presets/save');
  assert.equal(saved.rarity, 0);
  assert.equal(saved.potentialGemSlots, 0);
} else {
  await openPresets();
  const sheet = document.getElementById('sheet-presets');
  assert.equal(sheet.open, true);
  api._handleSnapshot({ ...world, bagRevision: 81, bagItems: [nextStack] });
  assert.equal(sheet.open, false);
  await openPresets();
  api._handleSnapshot({ ...world, worldRevision: 3003 });
  assert.equal(sheet.open, false);
}
await flush();
// Charged Essence Ember is a consumable, but its catalogue entry has maxStack 1.
const ember = { ...stack, itemGuid: '2016688082556250269', count: 1 };
api.itemsByGuid.set(ember.itemGuid, { nameEn: 'Charged Essence Ember', cat: 10, icon: -1, maxStack: 1,
  cap: { stackable: false, stats: false, enchantable: false, maxRarity: -1 } });
api._handleSnapshot({ ...world, bagRevision: 84, bagItems: [ember] });
bagTab(3).click();
pick();
assert.ok(mobile ? document.getElementById('wrap-insp-count').hidden : quantity.disabled);
assert.ok(save.disabled, 'an uneditable item must not send an empty or invalid count request');
// An existing copy can differ from its template. Show the live color, lock
// rarity, and never make a fixed ring socketable.
const liveRing = { ...equipment, itemGuid: fixedRings[1].guid, count: 1, rarity: 2 };
api._handleSnapshot({ ...world, bagRevision: 85, bagItems: [liveRing] });
bagTab(1).click();
pick();
assert.equal(id('select-insp-rarity', 'selectItemRarity').value, '2');
if (mobile) {
  assert.ok(document.getElementById('sec-insp-potential').hidden);
  document.getElementById('btn-close-sheet-item').click();
} else {
  assert.ok(document.getElementById('selectPotSockets').disabled);
  assert.ok(document.getElementById('selectForgeRar').disabled);
  assert.ok(document.getElementById('selectForgeSlots').disabled);
  assert.equal(document.getElementById('selectForgeRar').value, '2');
}
// For unique gear the catalogue permits a level change but locks the rarity.
const unique = { ...equipment, itemGuid: '443366552211005544', count: 1, rarity: 3 };
api.itemsByGuid.set(unique.itemGuid, { nameEn: 'Unique', cat: 0, icon: -1, isUnique: true,
  cap: { stackable: false, stats: true, enchantable: true, maxRarity: -1 } });
api._handleSnapshot({ ...world, bagRevision: 86, bagItems: [unique] });
bagTab(1).click();
pick();
assert.ok(mobile ? document.getElementById('wrap-insp-rarity').hidden : document.getElementById('selectItemRarity').disabled);
if (!mobile) assert.equal(document.getElementById('selectForgeRar').value, '3');
id('input-insp-level', 'inputItemLevel').value = '15';
clickPost(save, '/api/inventory/edit-stats', { ...target, expectedGuid: unique.itemGuid, setLevel: true, level: 15 });
if (!mobile) {
  const palette = document.getElementById('cmdPalette');
  const search = query => {
    document.getElementById('btnCmdPalette').click();
    const input = document.getElementById('cmdInput');
    input.value = query;
    input.dispatchEvent(new w.Event('input'));
    return document.querySelector('#cmdResults button');
  };
  const old = search('lockHp');
  assert.ok(old);
  const start = sent.length;
  api._handleSnapshot({ ...world, worldRevision: 3004 });
  old.click();
  assert.equal(sent.length, start, 'stale command switched a different hero');
  assert.equal(palette.open, false);
  const command = search('lockHp');
  api._handleVitals({ worldRevision: 3004, toggles: { lockHp: true } });
  command.click();
  assert.deepEqual(sent.at(-1), ['/api/toggles', { lockHp: false, worldRevision: 3004 }]);
  api._handleVitals({ worldRevision: 3004, freeUpgradesStarting: true });
  search('F7').click();
  assert.deepEqual(sent.at(-1), ['/api/toggles', { freeUpgrades: false, worldRevision: 3004 }]);
  assert.equal(search('heavy_rain'), null);
  api._handleSnapshot({ ...world, weather: { writable: true, presetId: 0 } });
  clickPost(search('snow'), '/api/world/weather', { preset: 6 });
  clickPost(search('heavy_rain'), '/api/world/weather', { preset: 7 });
  const staleWeather = search('Heavy Rain');
  api._handleSnapshot({ ...world, weather: { writable: false, presetId: 7 } });
  const beforeWeather = sent.length;
  staleWeather.click();
  assert.equal(sent.length, beforeWeather, 'weather became read-only with palette open');
}
// Verify shared Black Trench projection/bounds helpers and live UI map switching.
assert.equal(TRENCH_MAP_SCALE, 1 / 500);
assert.equal(inBlackTrench(-142.52, -1045.08), true); // Finley #6 Water Room B Pipe
assert.equal(inBlackTrench(116.75, -1059.89), true);  // Wine Cellar Whisper
assert.equal(inBlackTrench(11.12, -1197.82), true);   // Central Chamber Whisper
assert.equal(inBlackTrench(-86.69, -1103.85), true);  // Fungal Shrine Whisper
assert.equal(inBlackTrench(-153.04, -1048.98), true); // The Depths Whisper
assert.equal(inBlackTrench(74.018, 178.461), false);  // Orban Glades surface trapdoor
assert.equal(inBlackTrench(543.066, 393.312), false); // Nameless Pass surface trapdoor
assert.equal(inBlackTrench(116.75, -1220), false);
assert.equal(inBlackTrench(225, -1100), false);
assert.equal(inBlackTrench(NaN, -1100), false);
{
  const c = projectActiveMap(true, -38, -1111.0195);
  assert.ok(Math.abs(c.u - 0.5) < 1e-6 && Math.abs(c.v - 0.5) < 1e-6);
  const nw = projectActiveMap(true, -288, -911.0195);
  assert.ok(Math.abs(nw.u - 0.0) < 1e-6 && Math.abs(nw.v - 0.1) < 1e-6);
  const se = projectActiveMap(true, 212, -1311.0195);
  assert.ok(Math.abs(se.u - 1.0) < 1e-6 && Math.abs(se.v - 0.9) < 1e-6);
  const rt = unprojectActiveMap(true, c.u, c.v);
  assert.ok(Math.abs(rt.x - (-38)) < 1e-4 && Math.abs(rt.z - (-1111.0195)) < 1e-4);
  const winePin = { x: 116.75, z: -1059.89, mapU: 0.405, mapV: 1.937, isUnderground: true, isInterior: true };
  const sacPin = { x: 225.59, z: 150.72, mapU: 0.533, mapV: 0.512, isUnderground: false, isInterior: false };
  assert.equal(onActiveMap(true, winePin), true);
  assert.equal(onActiveMap(false, winePin), false);
  assert.equal(onActiveMap(false, sacPin), true);
  assert.equal(onActiveMap(true, sacPin), false);
}
document.querySelector('[data-tab="finley"]').click();
if (!mobile) document.getElementById('btnWorldModeFinley')?.click();
api._handleSnapshot({ ...world, worldRevision: 3005, heroPosValid: true, heroPos: { x: -142.52, y: 46.85, z: -1045.08 } });
const mapTitleEl = mobile
  ? document.getElementById('title-world-map')
  : document.querySelector('#worldRightMap [data-i18n="secWorldMap"]');
const trenchToggleBtn = document.getElementById(mobile ? 'chip-layer-trench' : 'btnMapSwitchTrench');
const insetContainer = mobile
  ? document.getElementById('map-inset-chips')?.closest('.map-inset-wrap')
  : document.getElementById('mapInsetStrip');
assert.match(mapTitleEl.textContent, /黑沟渠|Black Trench/i);
assert.equal(trenchToggleBtn.getAttribute('aria-pressed'), 'true');
if (mobile) {
  assert.equal(insetContainer.hidden, true);
} else {
  const insetLabel = document.querySelector('#worldRightMap .map-inset-label');
  assert.equal(insetLabel.hidden, false);
  assert.match(insetLabel.textContent, /其他地下 \/ 室内|Other Underground \/ Interiors/);
  assert.equal(insetContainer.hidden, false);
  assert.equal(document.getElementById('btnUnlockAllWhispers').hidden, false);
}
// Reset view on Black Trench runs cleanly
document.getElementById(mobile ? 'btn-map-reset' : 'btnMapReset')?.click();
// Manual toggle back to Isola Sacra restores title & underground inset strip
trenchToggleBtn.click();
assert.match(mapTitleEl.textContent, /圣地岛|Isola Sacra/i);
assert.equal(trenchToggleBtn.getAttribute('aria-pressed'), 'false');
assert.equal(insetContainer.hidden, false);
if (!mobile) {
  const insetLabel = document.querySelector('#worldRightMap .map-inset-label');
  assert.match(insetLabel.textContent, /地下 \/ 室内点位|Underground \/ Interiors/);
}
// Returning hero to surface re-syncs auto-follow cleanly
api._handleSnapshot({ ...world, worldRevision: 3005, heroPosValid: true, heroPos: { x: 225.59, y: 47, z: 150.72 } });
assert.match(mapTitleEl.textContent, /圣地岛|Isola Sacra/i);
assert.equal(insetContainer.hidden, false);

// ---- Gather Drop (realm), XP Gain (personal), Class Insight (personal) & Pestilence Cleanse ----
{
  const gatherRange = id('slider-qol-gather', 'rangeGatherDropMult');
  const expRange = id('slider-qol-exp', 'rangeExpMult');
  const insightRange = id('slider-qol-insight', 'rangeInsightMult');
  const cleanseBtn = id('btn-cleanse-pestilence', 'btnCleansePestilence');
  const gatherChip5 = document.querySelector('[data-qol-mult="gatherDropMultiplier"][data-val="5"]');
  const expChip3 = document.querySelector('[data-qol-mult="expMultiplier"][data-val="3"]');
  const insightChip5 = document.querySelector('[data-qol-mult="insightMultiplier"][data-val="5"]');
  assert.ok(gatherRange && expRange && insightRange && cleanseBtn && gatherChip5 && expChip3 && insightChip5);

  const multPayload = {
    qol: {
      gatherDropMultiplier: 1, gatherDropAvailable: true,
      expMultiplier: 1.0, expMultiplierAvailable: true,
      insightMultiplier: 1.0, insightMultiplierAvailable: true,
    },
    pestilence: {
      available: true, active: true, outbreakActive: true,
      cleanseAvailable: true, activeOutbreakCount: 2,
      globalPlagueLevel: 3, globalPlagueLevelExact: 3.2,
      zoneZh: '欧尔班沼泽地', zoneEn: 'Orban Glades', stage: 2, corruptionPct: 65,
    },
  };

  // 1) Co-op Default mode: Gather Drop + Cleanse disabled; personal XP + Insight enabled!
  const coopMultRev = 4001;
  api._handleSnapshot({
    ...coop,
    ...multPayload,
    worldRevision: coopMultRev,
    writeAllowed: true,
    realmWriteAllowed: false,
    coopAvailable: true,
    accessMode: 'default',
    riskModeActive: false,
    readOnlyForced: false,
  });
  assert.equal(gatherRange.disabled, true, 'gatherDropMultiplier slider must be disabled in default co-op');
  assert.equal(gatherChip5.disabled, true, 'gatherDropMultiplier chip must be disabled in default co-op');
  assert.equal(cleanseBtn.disabled, true, 'cleansePestilence must be disabled in default co-op');
  assert.equal(expRange.disabled, false, 'personal expMultiplier slider must be enabled in default co-op');
  assert.equal(expChip3.disabled, false, 'personal expMultiplier chip must be enabled in default co-op');
  assert.equal(insightRange.disabled, false, 'personal insightMultiplier slider must be enabled in default co-op');
  assert.equal(insightChip5.disabled, false, 'personal insightMultiplier chip must be enabled in default co-op');

  const beforeCoopBlocked = sent.length;
  gatherChip5.click();
  cleanseBtn.click();
  assert.equal(sent.length, beforeCoopBlocked, 'blocked realm controls must send nothing in default co-op');

  expChip3.click();
  assert.deepEqual(sent.at(-1), ['/api/qol', { expMultiplier: 3, worldRevision: coopMultRev }]);
  insightChip5.click();
  assert.deepEqual(sent.at(-1), ['/api/qol', { insightMultiplier: 5, worldRevision: coopMultRev }]);

  // 2) Co-op RiskAll mode: Gather Drop + Cleanse become enabled and send exact worldRevision!
  const riskRev = 4002;
  api._handleSnapshot({
    ...coop,
    ...multPayload,
    worldRevision: riskRev,
    writeAllowed: true,
    realmWriteAllowed: true,
    coopAvailable: true,
    accessMode: 'risk',
    riskModeActive: true,
    readOnlyForced: false,
  });
  assert.equal(gatherRange.disabled, false, 'gatherDropMultiplier slider must be enabled in RiskAll');
  assert.equal(gatherChip5.disabled, false, 'gatherDropMultiplier chip must be enabled in RiskAll');
  assert.equal(cleanseBtn.disabled, false, 'cleansePestilence must be enabled in RiskAll');
  gatherChip5.click();
  assert.deepEqual(sent.at(-1), ['/api/qol', { gatherDropMultiplier: 5, worldRevision: riskRev }]);
  cleanseBtn.click();
  assert.deepEqual(sent.at(-1), ['/api/world/cleanse-pestilence', { worldRevision: riskRev }]);

  const expEdit = id('val-qol-exp', 'valExpMult');
  const tick = 0.05;
  assert.equal(Number(expEdit.step), tick);
  assert.equal(Number(id('val-qol-insight', 'valInsightMult').step), tick);
  assert.equal(Number(expRange.step), tick);
  assert.equal(Number(insightRange.step), tick);
  assert.equal(Number(gatherRange.step), 1);
  expEdit.value = '1.03';
  expEdit.dispatchEvent(new w.Event('input'));
  expEdit.dispatchEvent(new w.Event('change'));
  assert.equal(expEdit.value, '1.05');
  assert.deepEqual(sent.at(-1), ['/api/qol', { expMultiplier: 1.05, worldRevision: riskRev }]);
  insightRange.value = String(1 + tick);
  insightRange.dispatchEvent(new w.Event('input'));
  insightRange.dispatchEvent(new w.Event('change'));
  assert.deepEqual(sent.at(-1), ['/api/qol', { insightMultiplier: 1 + tick, worldRevision: riskRev }]);
  for (const [value, expected] of [['1.01', '1.00'], ['2.37', '2.35'], ['2.38', '2.40'], ['9.99', '10.00']]) {
    expEdit.value = value;
    expEdit.dispatchEvent(new w.Event('change'));
    assert.equal(expEdit.value, expected);
    assert.equal(sent.at(-1)[1].expMultiplier, Number(expected));
  }
  expEdit.value = '3.05';
  expEdit.dispatchEvent(new w.Event('input'));
  assert.equal(expChip3.getAttribute('aria-pressed'), 'false');
  // 3) Stale-revision clicks send nothing!
  const nextRev = 4003;
  api._handleSnapshot({
    ...coop,
    ...multPayload,
    worldRevision: nextRev,
    writeAllowed: true,
    realmWriteAllowed: true,
    coopAvailable: true,
    accessMode: 'risk',
    riskModeActive: true,
  });
  assert.equal(expEdit.value, '1.00', 'session change discards incomplete rate edits');
  const beforeStale = sent.length;
  cleanseBtn.dataset.worldRev = String(riskRev);
  gatherChip5.dataset.worldRev = String(riskRev);
  expChip3.dataset.worldRev = String(riskRev);
  insightChip5.dataset.worldRev = String(riskRev);
  cleanseBtn.click();
  gatherChip5.click();
  expChip3.click();
  insightChip5.click();
  await api.cleansePestilence(riskRev).catch(() => {});
  await api.setQol({ expMultiplier: 2, worldRevision: riskRev }).catch(() => {});
  assert.equal(sent.length, beforeStale, 'stale-revision clicks must send nothing');

  // 4) ReadOnly mode: ALL 4 controls disabled and clicks send nothing!
  const roRev = 4004;
  api._handleSnapshot({
    ...coop,
    ...multPayload,
    worldRevision: roRev,
    writeAllowed: false,
    realmWriteAllowed: false,
    coopAvailable: false,
    accessMode: 'readonly',
    riskModeActive: false,
    readOnlyForced: true,
  });
  for (const ctrl of [gatherRange, gatherChip5, expRange, expChip3, insightRange, insightChip5, cleanseBtn]) {
    assert.equal(ctrl.disabled, true, (ctrl.id || ctrl.dataset.qolMult) + ' must be disabled in ReadOnly');
  }
  const beforeRo = sent.length;
  gatherChip5.click();
  expChip3.click();
  insightChip5.click();
  cleanseBtn.click();
  assert.equal(sent.length, beforeRo, 'ReadOnly clicks must send nothing');

  // 5) Cleansed pestilence (outbreakActive: false, active: true, stage: 2, globalPlagueLevel: 3):
  //    BOTH PC and Mobile badge must show 无灾地 / Clear (never 阶段 2 / Stage 2), while keeping Lv.3!
  api._handleSnapshot({
    ...world,
    ...multPayload,
    worldRevision: 4005,
    pestilence: {
      available: true, active: true, outbreakActive: false,
      cleanseAvailable: true, activeOutbreakCount: 0,
      globalPlagueLevel: 3, globalPlagueLevelExact: 3.0,
      zoneZh: '', zoneEn: '', stage: 2, corruptionPct: 0,
    },
  });
  const plagueBadge = id('plague-badge', 'badgePlagueOutbreak');
  assert.match(plagueBadge.textContent, /无灾地|Clear/, 'cleansed pestilence badge must show Clear / 无灾地 even when active=true stage=2');
  assert.doesNotMatch(plagueBadge.textContent, /阶段|Stage/i);
  if (mobile) {
    assert.match(document.getElementById('plague-title').textContent, /Lv\.3/);
  } else {
    // Web PC language toggle must dismiss stale opposite-language toast and footer status
    api._handleSnapshot({
      ...world,
      worldRevision: 4005,
      lastActionSeq: 901,
      lastActionSuccess: true,
      lastActionMessage: '测试旧语言提示',
    });
    assert.equal(document.getElementById('toast').hidden, false);
    assert.equal(document.getElementById('lastActionStatus').textContent, '测试旧语言提示');
    document.getElementById('btnLang').click();
    assert.equal(document.getElementById('toast').hidden, true);
    assert.equal(document.getElementById('lastActionStatus').textContent, '');
    document.getElementById('btnLang').click(); // restore initial language
  }
  await flush();
}

assert.deepEqual(errors, []);
dom.window.close();
console.log(kind + ' co-op UI events passed');
process.exit(0);
