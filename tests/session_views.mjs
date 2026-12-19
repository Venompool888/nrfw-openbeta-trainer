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
TrainerApiClient.prototype._fetchJson = async (path, { body }) => {
  sent.push([path, body]);
  return { ok: true };
};
await import(`../web/${kind}/${kind}.js`);
assert.ok(api);
api.connectionState = 'sse';
const tiles = [...document.querySelectorAll(mobile ? '#toggle-grid .m3-toggle-tile' : '#togglesGrid .toggle-tile')];
assert.equal(tiles.length, 6);
const button = el => mobile ? el.querySelector('input') : el;
const labels = () => tiles.map(el => el.querySelector(mobile ? '.toggle-label' : '.toggle-text').textContent);
const input = {
  connected: true, inWorld: true, writeAllowed: false, coopAvailable: true, coopMask: 0, coopKeys: 'FQCE',
  supplyMask: 1, playerCount: 2, localPlayer: 2, worldRevision: 23, bagRevision: 4, shortcutsRevision: 4,
  bagItems: [], shortcuts: [], classInsights: [], hasRecipeProgress: false, toggles: {},
  heroPos: { x: 0, y: 1, z: 2 }, hp: 80, maxHp: 100, maxFocus: 100, maxStamina: 100, level: 21,
};
api._handleSnapshot({ ...input });
assert.match(labels()[0], /40%/);
assert.match(labels()[1], /缺|N\/A/);
for (const el of tiles) {
  assert.equal(button(el).disabled, false);
  button(el).click();
}
assert.deepEqual(sent.filter(([p]) => p === '/api/coop/assist').map(([,b]) => b.action), [0,1,2,3,4,5]);
assert.equal(sent.filter(([p]) => p === '/api/toggles').length, 0);
if (mobile) {
  const btn = document.getElementById('btn-fab-spawn');
  assert.equal(btn.disabled, false);
  btn.click();
  assert.ok(document.getElementById('sheet-spawner').querySelector('footer').hidden);
  document.getElementById('sheet-spawner').close();
}
document.querySelector('[data-tab="shortcuts"]').click();
const sc = { instanceGuid: 181, entityIndex: 4, entityVersion: -5, distance: 1.6, isCore: true,
  isOpen: false, isDisabled: false, kind: 1, canInteract: true };
api._handleSnapshot({ ...input, heroPosValid: true, shortcutsRevision: 5, shortcuts: [sc] });
const nearest = document.getElementById(mobile ? 'btn-trigger-nearest' : 'btnScTriggerNearest');
assert.equal(nearest.disabled, false);
nearest.click();
assert.equal(sent.at(-1)[0], '/api/coop/interact');
assert.equal(sent.at(-1)[1].entityVersion, -5);
api._handleSnapshot({ ...input, heroPosValid: true, shortcutsRevision: 6,
  shortcuts: [{ ...sc, canInteract: false, distance: 2.1 }] });
assert.equal(nearest.disabled, true);
document.querySelector('[data-tab="core"]').click();

api._handleSnapshot({ ...input, worldRevision: 24, coopAvailable: false });
assert.ok(tiles.every(el => button(el).disabled));
api._handleSnapshot({ ...input, worldRevision: 25, coopAvailable: false, writeAllowed: true });
assert.ok(tiles.every(el => !button(el).disabled));
assert.doesNotMatch(labels()[0], /40%/);
button(tiles[0]).click();
assert.equal(sent.at(-1)[0], '/api/toggles');
assert.equal(sent.at(-1)[1].worldRevision, 25);
assert.deepEqual(errors, []);
dom.window.close();
console.log(kind + ' co-op UI events passed');
process.exit(0);
