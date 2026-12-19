// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% free / not for sale. See LICENSE and NOTICE.

import assert from 'node:assert/strict';
import fs from 'node:fs';
import { TrainerApiClient, coopTile } from '../web/shared/api.js';

const api = new TrainerApiClient({ pin: '' });
const sent = [];
api._fetchJson = async (path, { body }) => {
  sent.push({ path, body });
  return { ok: true };
};
const editPaths = ['toggles', 'level', 'cerim-core', 'classes/insight', 'currency/gold',
  'currency/crucible', 'recipes/unlock-all', 'inventory/give', 'inventory/transform',
  'inventory/edit-stats', 'inventory/edit-affixes', 'shortcuts/trigger'];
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
await api.editItemStats({ refIndex: 22 });
assert.equal(sent.at(-1).body.worldRevision, 8);
api._handleVitals({ worldRevision: 8, hp: 100 });
assert.equal(api.lastSnapshot.bagItems.length, 1);
api._handleVitals({ worldRevision: 9, writeAllowed: false, hp: 5 });
assert.deepEqual(api.lastSnapshot.bagItems, []);
assert.deepEqual(api.lastSnapshot.shortcuts, []);
await assert.rejects(api.setToggles({ lockHp: true }), { status: 409 });
assert.equal(sent.length, 7);

// Co-op controls use a distinct endpoint and never enable the solo editors.
const keys = ['lockHp', 'lockStamina', 'infiniteFocus', 'invincible', 'invisible', 'infiniteDurability'];
const language = (zh, en) => en;
await assert.rejects(api.setCoopAssist(0, true, 9), { status: 409 });
api._handleSnapshot({ worldRevision: 10, writeAllowed: false, coopAvailable: true, coopMask: 5 });
for (const [index, key] of keys.entries()) {
  const tile = coopTile(api.lastSnapshot, key, language);
  assert.equal(tile.action, index);
  assert.equal(tile.active, index === 0 || index === 2);
  assert.ok(tile.label);
  await api.setCoopAssist(index, true, 10);
  assert.deepEqual(sent.at(-1), { path: '/api/coop/assist', body: { worldRevision: 10, action: index, enabled: true } });
}
const nearby = { instanceGuid: 31, entityIndex: 1, entityVersion: -3 };
await api.interactInCoop(nearby, 10);
assert.deepEqual(sent.at(-1), { path: '/api/coop/interact', body: { ...nearby, worldRevision: 10 } });
await assert.rejects(api.interactInCoop(nearby, 7), { status: 409 });
await assert.rejects(api.setCoopAssist(1, true, 7), { status: 409 });
await assert.rejects(api.setToggles({ lockHp: true }), { status: 409 });
api._handleSnapshot({ worldRevision: 11, writeAllowed: true, coopAvailable: false });
assert.equal(coopTile(api.lastSnapshot, keys[0], language), null);
await assert.rejects(api.setCoopAssist(0, true, 11), { status: 409 });
assert.equal(sent.length, 14);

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
