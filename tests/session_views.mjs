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
w.matchMedia = () => ({ matches: false, addEventListener() {} });
w.HTMLDialogElement.prototype.showModal = function() { this.open = true; };
w.HTMLDialogElement.prototype.close = function() { this.open = false; };
globalThis.fetch = () => { throw new Error('Unexpected network request'); };

const { TrainerApiClient } = await import('../web/shared/api.js');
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
document.querySelector('[data-tab="shortcuts"]').click();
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
api.disconnect();
assert.ok(tiles.every(el => button(el).disabled));
api._stopped = false;
api.connectionState = 'sse';
api._handleSnapshot({ ...input, worldRevision: 25, coopAvailable: false, writeAllowed: true, realmWriteAllowed: true, freeUpgradesAvailable: true });
assert.ok(tiles.every(el => !button(el).disabled));
assert.deepEqual(labels().slice(0, 6), originals.slice(0, 6));
button(tiles[0]).click();
assert.equal(sent.at(-1)[0], '/api/toggles');
assert.equal(sent.at(-1)[1].worldRevision, 25);
assert.deepEqual(errors, []);
dom.window.close();
console.log(kind + ' co-op UI events passed');
process.exit(0);
