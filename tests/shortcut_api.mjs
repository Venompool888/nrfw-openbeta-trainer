// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% FREE / NOT FOR SALE. See LICENSE and NOTICE.
import assert from 'node:assert/strict';
import { createServer } from 'node:http';
import { once } from 'node:events';
import { TrainerApiClient, canUseShortcut } from '../web/shared/api.js';

const requests = [];
const server = createServer(async (req, res) => {
  let body = '';
  for await (const chunk of req) body += chunk;
  requests.push([req.method, req.url, JSON.parse(body)]);
  res.end('{"ok":true}');
});
server.listen(0, '127.0.0.1');
await once(server, 'listening');
try {
  const api = new TrainerApiClient({ apiBase: 'http://127.0.0.1:' + server.address().port, pin: '' });
  const row = { worldRevision: 18, worldId: 7654321098, instanceGuid: -1567786910, entityIndex: 7, entityVersion: -2147483644, kind: 5, isReusable: false };
  const ready = { inWorld: true, writeAllowed: true, realmWriteAllowed: true, worldRevision: 18, shortcutBridgeReady: true };
  const open = { ...row, isOpen: true, isReusable: true, canOpen: false, canClose: true };
  assert.equal(canUseShortcut(ready, open, 'open'), false);
  assert.equal(canUseShortcut(ready, open, 'close'), true);
  assert.equal(canUseShortcut(ready, { ...open, canOpen: true }, 'open'), true);
  assert.equal(canUseShortcut(ready, { ...open, isDisabled: true }, 'close'), false);
  assert.equal(canUseShortcut(ready, row, 'close'), false); // old server has no capabilities
  assert.equal(canUseShortcut({ inWorld: true }, open, 'close'), false);
  assert.equal(canUseShortcut({ ...ready, shortcutBridgeReady: false }, { ...open, kind: 10 }, 'close'), true);
  assert.equal(canUseShortcut({ ...ready, realmWriteAllowed: false }, { ...open, kind: 10 }, 'close'), false);
  assert.equal(canUseShortcut({ ...ready, worldRevision: 19 }, open, 'close'), false);
  // Vitals are allowed to omit the list, but must never bring it from a
  // previous world or apply an updated revision to stale rows.
  api._handleSnapshot({ ...ready, shortcutsRevision: 10, shortcuts: [open] });
  api._handleVitals({ worldRevision: 18, shortcutBridgeReady: false });
  assert.equal(api.lastSnapshot.shortcuts.length, 1);
  assert.equal(canUseShortcut(api.lastSnapshot, open, 'close'), false);
  api._handleVitals({ worldRevision: 18, inWorld: false });
  assert.equal(api.lastSnapshot.shortcuts.length, 0);
  api._handleVitals({ worldRevision: 18, ...ready });
  assert.equal(api.lastSnapshot.shortcuts.length, 0);
  api._handleSnapshot({ ...ready, shortcutsRevision: 10, shortcuts: [open] });
  api._handleVitals({ worldRevision: 18, shortcutsRevision: 11 });
  assert.equal(api.lastSnapshot.shortcuts.length, 0);
  await api.triggerShortcut(row);
  await api.triggerShortcut(row, 'close');
  assert.deepEqual(requests, [
    ['POST', '/api/shortcuts/trigger', { ...row, action: 'open' }],
    ['POST', '/api/shortcuts/close', { ...row, action: 'close' }],
  ]);
  await assert.rejects(async () => api.triggerShortcut(row, 'bogus'));
  assert.equal(requests.length, 2);
  // A vital update carries the live location even without the offer list.
  const cell = { state: 1, liveStateResolved: true, activeSpotIndex: -1, offers: [] };
  api._handleSnapshot({ ...ready, finley: cell });
  for (let activeSpotIndex = 0; activeSpotIndex < 7; activeSpotIndex++) {
    api._handleVitals({ worldRevision: 18, finley: { state: 2, liveStateResolved: true, activeSpotIndex } });
    assert.equal(api.lastSnapshot.finley.activeSpotIndex, activeSpotIndex);
    assert.equal(api.lastSnapshot.finley.state, 2);
  }
  api._handleVitals({ worldRevision: 18, finley: { state: 3, liveStateResolved: true, activeSpotIndex: -1 } });
  assert.equal(api.lastSnapshot.finley.state, 3);
  api._handleVitals({ worldRevision: 19, inWorld: true, finley: { state: 0, liveStateResolved: false } });
  assert.equal(api.lastSnapshot.finley.activeSpotIndex, undefined);
  assert.equal(api.lastSnapshot.finley.liveStateResolved, false);
  // A client may switch hosts while the radar is visible. The next connection
  // must acquire a fresh lease, even if the selected tab hasn't changed.
  const scans = [];
  api.setShortcutsScan = async enabled => { scans.push(enabled); };
  try {
    api.setShortcutsViewActive(true);
    api.setShortcutsViewActive(true);
    api.disconnect();
    api.setShortcutsViewActive(true);
    api.setShortcutsViewActive(false);
    assert.deepEqual(scans, [true, true, false]);
  } finally {
    api.disconnect();
  }
  console.log('Shortcut client tests passed');
} finally {
  server.close();
}
