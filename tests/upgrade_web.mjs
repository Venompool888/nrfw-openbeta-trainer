/* ============================================================================
 * Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
 * NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
 * Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
 *                    https://pan.quark.cn/s/f2975fac53da
 * Free non-commercial sharing & derivative works are permitted ONLY if 100%
 * free with full MoonKnight / Venompool888 attribution preserved. Commercial
 * use, monetization, resale, paid bundling, or removing author attribution
 * (manually or via automated/AI tools) is strictly prohibited.
 * See LICENSE and NOTICE in the repository root.
 * ============================================================================ */
// Exercise the real shared client without opening a socket.
import assert from 'node:assert/strict';
import { TrainerApiClient } from '../web/shared/api.js';

let stream;
globalThis.EventSource = class {
  constructor() { stream = this; this.listeners = {}; }
  addEventListener(key, fn) { this.listeners[key] = fn; }
  close() {}
  emit(key, data) { this.listeners[key]({ data: JSON.stringify(data) }); }
};
const client = new TrainerApiClient({ pin: '' });
const snapshot = (on = false) => ({
  connected: true, inWorld: true, writeAllowed: true, realmWriteAllowed: true, worldRevision: 8, freeUpgradesAvailable: true,
  freeUpgradesStarting: false, freeUpgradesRestorePending: false, toggles: { freeUpgrades: on }
});
const connect = () => {
  client.connectSSE();
  stream.emit('open');
  assert.equal(client.freeUpgradesControl.available, false);
};
connect();
stream.emit('snapshot', { connected: true, inWorld: true, toggles: {} });
assert.equal(client.freeUpgradesControl.available, false, 'older desktop version');
stream.emit('snapshot', { ...snapshot(), freeUpgradesUnsupportedBuild: true });
assert.equal(client.freeUpgradesControl.available, false, 'version mismatch blocks enable');
assert.match(client.freeUpgradesControl.hint, /当前游戏版本|Unsupported game build/);
stream.emit('snapshot', { ...snapshot(true), freeUpgradesUnsupportedBuild: true });
assert.equal(client.freeUpgradesControl.available, true, 'must still allow switching off');
stream.emit('snapshot', snapshot(true));
assert.equal(client.freeUpgradesControl.available, true);
client.disconnect();
assert.equal(client.freeUpgradesControl.available, false, 'disconnected');
const previous = stream;
connect();
previous.emit('snapshot', snapshot(true));
assert.equal(client.freeUpgradesControl.available, false, 'late event from old SSE stream');
stream.emit('vitals', { ...snapshot(), inWorld: false });
assert.equal(client.freeUpgradesControl.available, false);
stream.emit('vitals', { ...snapshot(), freeUpgradesStarting: true });
assert.equal(client.freeUpgradesControl.next, false, 'a second press cancels activation');
assert.equal(client.freeUpgradesControl.on, false);
stream.emit('vitals', { ...snapshot(), freeUpgradesRestorePending: true });
assert.equal(client.freeUpgradesControl.available, false, 'unresolved recovery');
stream.emit('vitals', snapshot(true));
assert.equal(client.freeUpgradesControl.on, true);
assert.equal(client.freeUpgradesControl.next, false);

let finish;
globalThis.fetch = () => new Promise(resolve => { finish = resolve; });
stream.emit('error');
assert.equal(client.connectionState, 'polling');
client.setApiBase('http://fixture.invalid');
connect();
finish(new Response(JSON.stringify(snapshot(true))));
await new Promise(resolve => setImmediate(resolve));
assert.equal(client.connectionState, 'sse');
assert.equal(client.freeUpgradesControl.available, false, 'late response from the previous computer');
stream.emit('snapshot', snapshot());
assert.equal(client.freeUpgradesControl.next, true);
let calls = 0;
globalThis.fetch = async (url, options) => {
  assert.equal(url, 'http://fixture.invalid/api/toggles');
  assert.deepEqual(JSON.parse(options.body), { freeUpgrades: true, worldRevision: 8 });
  ++calls;
  return new Response('{"ok":true}');
};
await client.setToggles({ freeUpgrades: true });
assert.equal(calls, 1);
assert.equal(client.freeUpgradesControl.on, false, 'POST acknowledgement is not confirmation');
stream.emit('vitals', snapshot(true));
assert.equal(client.freeUpgradesControl.on, true);
client.disconnect();
console.log('PASS F7 desktop/mobile API, stale streams, late polls, cancellation, recovery and confirmed state');
