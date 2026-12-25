// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% free / not for sale. See LICENSE and NOTICE.

import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import fs from 'node:fs';
import { TrainerApiClient, canEditRealm, itemTarget, projectActiveMap, unprojectActiveMap } from '../web/shared/api.js';
import { ISOLA_MAP_PROJECTION, worldToMapUV, mapUVToWorld } from '../web/shared/i18n.js';
import { assetUrl, getSpriteIndex, namedAssetUrl, spriteUrl } from '../web/shared/sprites.js';
import { normalizeVersion, compareSemVer, evaluateVersionCompatibility } from '../web/shared/version.js';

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
api._handleSnapshot({ inWorld: true, worldRevision: 8, writeAllowed: true, realmWriteAllowed: false,
  coopAvailable: true, localPlayer: 1, playerCount: 1, isSoloRealm: true });
for (const route of ['qol', 'finley/restock', 'finley/relocate', 'finley/teleport', 'world/restock-vendors',
  'world/time', 'world/weather', 'world/danos-finish', 'whispers/unlock-all', 'whispers/teleport']) {
  await assert.rejects(api._postAction('/api/' + route, {}), { status: 409 });
}
await assert.rejects(api.setToggles({ lockHp: true, infinitePoise: false }), { status: 409 });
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

// Strict version compatibility & outdated-side detection tests.
assert.equal(normalizeVersion('v0.4.0-dev+abc123+dirty'), '0.4.0-dev');
assert.equal(compareSemVer('0.3.9', '0.3.10'), -1);
assert.equal(compareSemVer('0.3.10', '0.4.0-dev'), -1);
assert.equal(compareSemVer('0.4.0-dev', '0.4.0-beta.1'), 1); // ASCII 'd' > 'b' in SemVer 2.0
assert.equal(compareSemVer('0.4.0-beta.1', '0.4.0-beta.2'), -1);
assert.equal(compareSemVer('0.4.0-dev', '0.4.0'), -1);
assert.equal(compareSemVer('0.4.0-dev+a1b2c3', '0.4.0-dev'), 0);
assert.deepEqual(evaluateVersionCompatibility('0.4.0-dev+abc123+dirty', '0.4.0-dev'), {
  compatible: true, mobileVersion: '0.4.0-dev', trainerVersion: '0.4.0-dev',
  outdatedSide: 'none', targetVersion: '0.4.0-dev',
});
assert.deepEqual(evaluateVersionCompatibility('0.3.9', '0.4.0-dev'), {
  compatible: false, mobileVersion: '0.3.9', trainerVersion: '0.4.0-dev',
  outdatedSide: 'mobile', targetVersion: '0.4.0-dev',
});
assert.deepEqual(evaluateVersionCompatibility('0.4.0-dev', '0.3.9'), {
  compatible: false, mobileVersion: '0.4.0-dev', trainerVersion: '0.3.9',
  outdatedSide: 'trainer', targetVersion: '0.4.0-dev',
});
assert.equal(evaluateVersionCompatibility('0.4.0-dev', '').outdatedSide, 'trainer');
assert.equal(evaluateVersionCompatibility('', '0.4.0-dev').outdatedSide, 'mobile');

{
  const realFetch = globalThis.fetch;
  try {
    const calls = [];
    let mockInfoVersion = '0.3.9';
    let mockStatus = 200;
    let mockBody = null;
    globalThis.fetch = async (url, init = {}) => {
      calls.push({ url, headers: init.headers || {} });
      const status = mockStatus;
      const payload = mockBody !== null ? mockBody : { version: mockInfoVersion, ok: status === 200 };
      return {
        ok: status >= 200 && status < 300,
        status,
        text: async () => JSON.stringify(payload),
      };
    };

    const verClient = new TrainerApiClient({
      apiBase: 'http://127.0.0.1:27588',
      pin: '',
      clientVersion: '0.4.0-dev+sha123',
      clientKind: 'android-companion',
      enforceVersionMatch: true,
    });
    const mismatchEvents = [];
    verClient.on('version-mismatch', (m) => mismatchEvents.push(m));

    // /api/info MUST omit custom version headers for CORS compatibility with older PC trainers.
    await assert.rejects(verClient.getInfo(), (err) =>
      err.versionMismatch === true && err.status === 426 && err.mismatch.outdatedSide === 'trainer');
    assert.equal(calls[0].headers['X-NRFW-Client-Version'], undefined);
    assert.equal(calls[0].headers['X-NRFW-Client-Kind'], undefined);
    assert.equal(verClient.connectionState, 'version-mismatch');
    assert.equal(mismatchEvents.at(-1).outdatedSide, 'trainer');
    // Blocked even for NON_GAME_ACTIONS.
    await assert.rejects(verClient._postAction('/api/lang', { lang: 'en' }), { status: 426 });
    assert.equal(calls.length, 1);

    // Newer server -> outdatedSide is mobile.
    verClient.clearVersionMismatch();
    mockInfoVersion = '0.4.1';
    await assert.rejects(verClient.getInfo(), (err) =>
      err.versionMismatch === true && err.mismatch.outdatedSide === 'mobile');

    // Matching server -> passes and sends version headers on subsequent requests.
    verClient.clearVersionMismatch();
    mockInfoVersion = '0.4.0-dev';
    await verClient.getInfo();
    assert.equal(verClient._infoVerified, true);
    assert.equal(verClient._versionBlocked, false);
    await verClient._fetchJson('/api/snapshot');
    assert.equal(calls.at(-1).headers['X-NRFW-Client-Version'], '0.4.0-dev');
    assert.equal(calls.at(-1).headers['X-NRFW-Client-Kind'], 'android-companion');

    // Runtime snapshot mismatch trips version-mismatch immediately and drops snapshot.
    verClient._handleSnapshot({ version: '0.3.9', worldRevision: 99, writeAllowed: true });
    assert.equal(verClient._versionBlocked, true);
    assert.equal(verClient.lastSnapshot, null);
    await assert.rejects(verClient.setLevel(10), { status: 426 });

    // Server HTTP 426 response also trips version-mismatch.
    verClient.clearVersionMismatch();
    mockStatus = 426;
    mockBody = { ok: false, error: 'version_mismatch', clientVersion: '0.4.0-dev', serverVersion: '0.5.0', outdatedSide: 'mobile' };
    await assert.rejects(verClient._fetchJson('/api/snapshot'), (err) =>
      err.versionMismatch === true && err.mismatch.outdatedSide === 'mobile');
  } finally {
    globalThis.fetch = realFetch;
  }
}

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
// AccessMode endpoint is allowed even while read-only, and canEditRealm honors riskModeActive.
assert.equal(canEditRealm({ inWorld: true, writeAllowed: true, realmWriteAllowed: true, coopAvailable: true }), false);
assert.equal(canEditRealm({ inWorld: true, writeAllowed: true, realmWriteAllowed: true, coopAvailable: true, riskModeActive: true }), true);
offline._handleSnapshot({ worldRevision: 15, writeAllowed: false, realmWriteAllowed: false, inWorld: true, readOnlyForced: true });
await offline.setAccessMode('risk', true);
assert.equal(sent.at(-1).path, '/api/access-mode');
assert.deepEqual(sent.at(-1).body, { mode: 'risk', acknowledgeRisk: true });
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
const npak = read('src/nrfw_assets.pak');
const isolaIndex = getSpriteIndex('MapIsolaSacra');
const dir = 16 + isolaIndex * 12;
const offset = npak.readUInt32LE(dir);
const isola = npak.subarray(offset, offset + npak.readUInt32LE(dir + 4));
const revision = createHash('sha256').update(isola).digest('hex').slice(0, 12);
assert.ok(spriteUrl('MapIsolaSacra').endsWith(`/api/assets/${isolaIndex}.png?v=${revision}`));
assert.ok(namedAssetUrl('MapIsolaSacra').endsWith(`/api/asset/MapIsolaSacra?v=${revision}`));
assert.ok(assetUrl(229).endsWith('/api/assets/229.png'));
assert.ok(namedAssetUrl('MapBlackTrench').endsWith('/api/asset/MapBlackTrench'));

// Unity TextureSliceData, cols 1..4, rows 3..0. Include the empty SE tile.
const width = isola.readUInt32BE(16), height = isola.readUInt32BE(20);
assert.deepEqual([width, height], [2048, 2048]);
for (const [x, z, px, py] of [
  [-21.164383, 99.86987, 487, 1216], // Ramparts Whisper
  [29.08, 139.49, 606, 1122],        // Finley #6, West Dam
  [61.71, 89.66, 683, 1240],         // Finley #2, Hollow Tower
  [225.59, 150.72, 1070, 1096],      // Marketplace Whisper
  [522.801, 349.163, 1773, 626],     // Finley, Prison Cells Top
  [209.14047, 470.32306, 1031, 340], // Marin Village Whisper
]) {
  const { u, v } = projectActiveMap(false, x, z);
  assert.deepEqual([Math.round(u * width), Math.round(v * height)], [px, py]);
}
assert.deepEqual([ISOLA_MAP_PROJECTION.mapWidth, ISOLA_MAP_PROJECTION.mapHeight], [width, height]);
const xs = [-227, -10.5, 206, 422.5, 639];
const zs = [614, 397.5, 181, -35.5, -252];
for (const [i, x] of xs.entries()) for (const [j, z] of zs.entries()) {
  const u = i / 4, v = j / 4;
  for (const uv of [projectActiveMap(false, x, z), worldToMapUV(x, z)]) {
    assert.ok(Math.abs(uv.u - u) < 1e-12 && Math.abs(uv.v - v) < 1e-12);
  }
  for (const pos of [unprojectActiveMap(false, u, v), mapUVToWorld(u, v)]) {
    assert.ok(Math.abs(pos.x - x) < 1e-9 && Math.abs(pos.z - z) < 1e-9);
  }
}

// A same-version v0.4.3 host can still advertise the old 1024px fit. It must
// not reintroduce drift after the phone loads the Finley and Whisper catalogs.
const oldHost = new TrainerApiClient({ pin: '' });
oldHost._fetchJson = async path => ({
  projection: { mapWidth: 1024, mapHeight: 1024, scale: 1.205 / 1024, offsetU: 274 / 1024, offsetV: 706 / 1024 },
  [path.endsWith('/finley') ? 'spots' : 'whispers']: [{ x: -21.164383, z: 99.86987, mapU: .242673, mapV: .57193 }],
});
for (const catalog of [await oldHost.getFinleyCatalog(), await oldHost.getWhisperCatalog()]) {
  const [pin] = catalog.spots ?? catalog.whispers;
  const uv = projectActiveMap(false, pin.x, pin.z, catalog.projection);
  assert.deepEqual([Math.round(pin.mapU * width), Math.round(pin.mapV * height)], [487, 1216]);
  assert.deepEqual([pin.mapU, pin.mapV], [uv.u, uv.v]);
}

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
const hasAndroidWebAssets = fs.existsSync(new URL('../android/app/src/main/assets/web', import.meta.url));
if (!hasAndroidWebAssets) {
  console.log('Note: android/app/src/main/assets/web not present yet (regenerated by build-android.ps1); verifying web_assets.pak only.');
}
for (const name of ['pc/pc.js', 'pc/index.html', 'pc/pc.css', 'forge/forge.js', 'forge/rules_engine.js', 'forge/index.html',
  'mobile/mobile.js', 'mobile/index.html', 'mobile/mobile.css', 'shared/api.js', 'shared/version.js', 'shared/sprites.js',
  'shared/worn.js', 'shared/rates.js', 'shared/tokens.css', 'shared/i18n.js', 'shared/isola.js']) {
  const src = normalize(read('web/' + name));
  assert.ok(normalize(entries.get(name)) === src, 'Stale embedded file ' + name);
  if (hasAndroidWebAssets && (name.startsWith('mobile/') || name.startsWith('shared/'))) {
    assert.ok(normalize(read('android/app/src/main/assets/web/' + name)) === src, 'Stale APK asset ' + name);
  }
}
console.log('Companion and bundled resource tests passed');
