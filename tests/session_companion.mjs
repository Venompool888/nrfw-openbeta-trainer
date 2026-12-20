// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% free / not for sale. See LICENSE and NOTICE.

import assert from 'node:assert/strict';
import fs from 'node:fs';
import { TrainerApiClient, itemTarget } from '../web/shared/api.js';

const api = new TrainerApiClient({ pin: '' });
const sent = [];
api._fetchJson = async (path, { body }) => {
  sent.push({ path, body });
  return { ok: true };
};
const editPaths = ['toggles', 'level', 'cerim-core', 'classes/insight', 'currency/gold',
  'currency/crucible', 'recipes/unlock-all', 'inventory/give', 'inventory/transform',
  'inventory/edit-stats', 'inventory/edit-affixes', 'shortcuts/trigger', 'shortcuts/close'];
await assert.rejects(api.setLevel(33), { status: 409 });
api._handleSnapshot({ worldRevision: 7, writeAllowed: false, inWorld: true, statusMessage: '只读' });
for (const route of editPaths) {
  await assert.rejects(api._postAction('/api/' + route), { status: 409, message: '只读' });
}
assert.equal(sent.length, 0);
for (const route of ['inventory/refresh', 'shortcuts/scan', 'shortcuts/refresh',
  'updater/check', 'zh-patch/hot-reload', 'lang']) {
  await api._postAction('/api/' + route);
}
assert.equal(sent.length, 6);
api._handleSnapshot({ worldRevision: 8, writeAllowed: true, bagItems: [{}], shortcuts: [{}] });
await assert.rejects(api.editItemStats({ worldRevision: 7, refIndex: 22 }), { status: 409 });
const selected = itemTarget({ refIndex: 22, refVersion: 4, itemGuid: '4447920109930538643', worldRevision: 8 });
for (const [method, route, fields] of [
  ['editItemStats', 'edit-stats', { count: 12 }],
  ['editItemAffixes', 'edit-affixes', { affixes: [] }],
  ['transformItem', 'transform', { targetGuid: '3950237475393754292' }],
]) {
  await api[method]({ ...selected, ...fields });
  assert.deepEqual(sent.at(-1), { path: '/api/inventory/' + route, body: {
    refIndex: 22, refVersion: 4, expectedGuid: '4447920109930538643', worldRevision: 8, ...fields,
  } });
}
const afterEdits = sent.length;
api._handleVitals({ worldRevision: 8, hp: 100 });
assert.equal(api.lastSnapshot.bagItems.length, 1);
api._handleVitals({ worldRevision: 9, writeAllowed: false, hp: 5 });
assert.deepEqual(api.lastSnapshot.bagItems, []);
assert.deepEqual(api.lastSnapshot.shortcuts, []);
await assert.rejects(api.setToggles({ lockHp: true }), { status: 409 });
assert.equal(sent.length, afterEdits);
await assert.rejects(api.editItemStats(selected), { status: 409 });

// A cancellation must never cross a disconnect, even when a reconnection
// happens to report the same world number. A failed post isn't auto-retried.
const switches = new TrainerApiClient({ pin: '' });
const controlled = [];
switches._fetchJson = (path, { body }) => new Promise((resolve, reject) => {
  controlled.push({ path, body, resolve, reject });
});
const live = { worldRevision: 17, writeAllowed: true, toggleRevision: 4, toggles: { lockHp: false } };
switches.connectionState = 'sse';
switches._stopped = false;
switches._handleSnapshot(live);
const first = switches.togglePersonal('lockHp', 17);
await switches.togglePersonal('lockHp', 17);
assert.equal(controlled.length, 1);
switches.disconnect();
switches._stopped = false;
switches.connectionState = 'sse';
switches._handleSnapshot(live);
const second = switches.togglePersonal('lockHp', 17);
controlled[0].resolve({ ok: true, toggleRevision: 5 });
await first;
assert.equal(controlled.length, 2);
await switches.togglePersonal('lockHp', 17);
controlled[1].reject(new Error('simulated lost reply'));
await assert.rejects(second, /lost reply/);
assert.equal(controlled.length, 2);
await switches.togglePersonal('freeUpgrades', 17);
await switches.togglePersonal('lockHp', 16);
assert.equal(controlled.length, 2);
const third = switches.togglePersonal('lockHp', 17);
assert.deepEqual(controlled[2].body, { lockHp: true, worldRevision: 17 });
await switches.togglePersonal('lockHp', 17);
await switches.togglePersonal('lockHp', 17);
controlled[2].resolve({ ok: true, toggleRevision: 6 });
await third;
assert.equal(controlled.length, 3);

// The catalogue can be maintained without entering a realm. Applying a preset
// still edits the game, and realm-wide actions must never send a co-op POST.
const offline = new TrainerApiClient({ pin: '' });
offline._fetchJson = api._fetchJson;
await offline.savePreset({ nameEn: 'Test', itemGuid: '4447920109930538643' });
await offline.deletePreset('test');
await offline.refreshWhispers();
assert.deepEqual(sent.slice(-3).map(({ path }) => path),
  ['/api/presets/save', '/api/presets/delete', '/api/whispers/refresh']);
await assert.rejects(offline.applyPreset({ id: 'test' }), { status: 409 });
offline._handleSnapshot({ worldRevision: 12, writeAllowed: true, realmWriteAllowed: false });
const count = sent.length;
for (const op of [() => offline.restockVendors(), () => offline.setWorldWeather({ preset: 3 }),
  () => offline.setWorldTime({ paused: true }), () => offline.unlockAllWhispers(),
  () => offline.setQol({ infinitePoise: true })]) {
  await assert.rejects(op(), { status: 409 });
}
assert.equal(sent.length, count);
// Never round an imported item or affix through JS Number, or convert a
// malformed number into a default before the host can validate it.
for (const invalid of [
  JSON.parse('{"itemGuid":1803458902118588703}'),
  JSON.parse('{"affixes":[{"guid":2322257165694503480}]}'),
  { itemGuid: '123junk' }, { itemGuid: '9223372036854775808' }, { itemGuid: null },
  { itemLevel: '4x' }, { itemLevel: 41 }, { rarity: null }, { rarity: 0.5 }, { fusionLinks: false },
  { potentialGemSlots: -1 }, { heroLevel: 0 }, { activeClassId: [] }, { gold: '1e3' },
  { affixes: null }, { affixes: [{ guid: '0' }] }, { affixes: [{ guid: '42', level: 'oops' }] },
  { affixes: [{ guid: '42', exalt: null }] }, { affixes: [{ guid: '42', exaltStacks: 4 }] },
  { affixes: [{ guid: '42', exalt: 2, exaltStacks: 1 }] }, { affixes: Array(7).fill({ guid: 42 }) },
  { affixes: [{ guid: '-9223372036854775809' }] },
]) {
  await assert.rejects(offline.savePreset({ nameEn: 'Rejected', ...invalid }), { status: 400 });
}
assert.equal(sent.length, count);
await offline.savePreset({ nameEn: 'Valid', itemGuid: '1803458902118588703', rarity: 0,
  affixes: [{ guid: '2322257165694503480', level: '3', exalt: 0 }, { guid: 34, exalt: 2, exaltStacks: 2 }] });
assert.deepEqual(sent.at(-1).body, { nameEn: 'Valid', itemGuid: '1803458902118588703', rarity: 0,
  affixes: [{ guid: '2322257165694503480', level: 3, exaltStacks: 0 }, { guid: '34', level: 10, exaltStacks: 2 }] });
const edges = { nameEn: 'Edges', itemGuid: '9223372036854775807', heroLevel: 60, activeClassId: 0,
  gold: 999999999, affixes: [{ guid: '-9223372036854775808', level: 1, exaltStacks: 3 }] };
await offline.savePreset(edges);
assert.deepEqual(sent.at(-1).body, edges);
const toasts = [];
offline.on('toast', toast => toasts.push(toast));
offline._fetchJson = async () => ({ ok: false, error: 'preset_save_failed' });
await assert.rejects(offline.savePreset({ nameEn: 'Test' }), /preset_save_failed/);
assert.equal(toasts.length, 1);
assert.equal(toasts[0].ok, false);

// Check the files actually shipped to desktop and Android.
const read = (name) => fs.readFileSync(new URL('../' + name, import.meta.url));
const pack = read('src/web_assets.pak');
assert.equal(pack.toString('ascii', 0, 4), 'WPAK');
const entries = new Map();
for (let i = 0; i < pack.readUInt32LE(8); i++) {
  const off = 16 + i * 20;
  const slice = (n) => {
    const start = pack.readUInt32LE(off + n);
    return pack.subarray(start, start + pack.readUInt32LE(off + n + 4));
  };
  entries.set(slice(0).toString(), slice(8));
}
const normalize = b => b.toString().replace(/\r\n/g, '\n');
for (const name of ['pc/pc.js', 'mobile/mobile.js', 'shared/api.js']) {
  const src = normalize(read('web/' + name));
  assert.ok(normalize(entries.get(name)) === src, 'Stale embedded file ' + name);
  if (!name.startsWith('pc/')) {
    assert.ok(normalize(read('android/app/src/main/assets/web/' + name)) === src, 'Stale APK asset ' + name);
  }
}
console.log('Companion and bundled resource tests passed');
