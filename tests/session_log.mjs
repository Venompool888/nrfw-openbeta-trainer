// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% FREE / NOT FOR SALE. See LICENSE and NOTICE.

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const cli = fileURLToPath(new URL('../scripts/summarize_session_log.mjs', import.meta.url));
const run = (input, ...args) => spawnSync(process.execPath, [cli, ...args], { input, encoding: 'utf8' });

test('the stock log summary distinguishes frame parameter names from observations', () => {
  const rows = [
    '  at Quantum.ViewSync.EventSynchronization.ProcessEvent (Int32 latestVerifiedFrameNumber)',
    '  at Quantum.ViewSync.EventSynchronization.DispatchEvents (Int32 latestVerifiedFrameNumber)',
    '  at Photon.Deterministic.DeterministicSimulator.SimulateVerified (Int32 maxVerifiedTicks)',
    '  at UI.HealthBar.Update (Player player)',
    '2026-12-19T13:00:00.000|E|5||Damage Receiver exists for owner that is already destroyed. DamageReceiver:[dummy]',
    '2026-12-19T13:00:05.000|E|5||NullReferenceException: script error',
    '2026-12-19T13:00:09.000|I|5||infiniteDungeon SecretName',
  ];
  const result = run(rows.join('\r\n') + '\r\n');
  assert.equal(result.status, 0);
  assert.deepEqual(JSON.parse(result.stdout), {
    lines: 7, firstTimestamp: '2026-12-19T13:00:00.000', lastTimestamp: '2026-12-19T13:00:09.000',
    viewFrameParameterLines: 2, simulationStackLines: 1, destroyedReceiverLines: 1,
    healingMentions: 0, foodMentions: 0, replayMentions: 0, desyncMentions: 0,
  });
  assert.equal(result.stderr, '');
});

test('message keywords count lines, including repeated words, without returning private excerpts', () => {
  const result = run('HP=12 health regen after food\n回滚后回血\nchecksum mismatch\nDesync\nPlayer SecretName');
  assert.equal(result.status, 0);
  assert.deepEqual(JSON.parse(result.stdout), {
    lines: 5, firstTimestamp: null, lastTimestamp: null,
    viewFrameParameterLines: 0, simulationStackLines: 0, destroyedReceiverLines: 0,
    healingMentions: 2, foodMentions: 1, replayMentions: 1, desyncMentions: 2,
  });
});

test('a byte-order mark cannot hide the first timestamp of a session', () => {
  const result = run('\ufeff2026-12-19T13:00:00.000|I|1||start\n2026-12-19T13:00:12.000|I|1||end');
  assert.equal(result.status, 0);
  assert.equal(JSON.parse(result.stdout).firstTimestamp, '2026-12-19T13:00:00.000');
});

test('missing or empty input cannot be reported as a log with zero anomalies', () => {
  for (const result of [run(''), run('\r\n  \n'), run('ignored', 'MissingUserDirectory/Player.log')]) {
    assert.notEqual(result.status, 0);
    assert.equal(result.stdout, '');
    assert.ok(!result.stderr.includes('MissingUserDirectory'));
  }
});

test('incident timeline separates one desync from its reconnect, rejected items and a later quit', () => {
  const row = (time, message) => `2026-12-20T${time}|I|23456||${message}`;
  const sample = [
    row('11:45:09.794', 'TransferCommunityChestItemPlayerCommand: rejected from player 1: count 4 of item Item[26:2] is outside 1..2, the total its container holds (E.01627.005).'),
    row('12:06:05.742', '[SaveCycle] Cycle 192 completed successfully (utcTicks=100)'),
    row('12:06:27.468', 'Disconnected: [Desync]'),
    row('12:06:27.492', '[SessionHandlerOnline] [4]: Disconnected from server. Cause: DisconnectByClientLogic'),
    row('12:06:27.537', '[Session] Reconnecting due to Desync | Counts: Desync=1 ChecksumTimeout=0'),
    row('12:06:44.014', 'RequestDiscardItem: rejected discard from player 0: item Item[888:1] does not exist or is not in an inventory. Item Item[888:1], count 18.'),
    row('12:09:27.754', 'Starting online quit client saving process.'),
    row('12:09:30.458', '[SaveCycle] BackendSaveResult: cycle=197, success=True, utcTicks=639333653626585156'),
    row('12:09:30.524', '[SessionHandlerOnline] [5]: Disconnected from server. Cause: DisconnectByClientLogic'),
    row('12:09:33.000', 'PrivateName: Disconnected: [Desync]'),
    '  at PrivateName.RequestDiscardItem (player 0)',
  ];
  const result = run('\ufeff' + sample.join('\r\n'), '--events');
  assert.equal(result.status, 0);
  const report = JSON.parse(result.stdout);
  assert.deepEqual(report.events.map(e => e.type), [
    'chestQuantityRejected', 'desyncDisconnect', 'desyncReconnect', 'discardMissingItem', 'onlineQuit',
  ]);
  assert.equal(report.desyncDisconnects, 1);
  assert.deepEqual(report.events[0], { time: '2026-12-20T11:45:09.794', type: 'chestQuantityRejected', requested: 4, available: 2 });
  assert.equal(report.events[3].quantity, 18);
  assert.equal(report.lastBackendSaveSuccess, '2026-12-20T12:09:30.458');
  assert.doesNotMatch(result.stdout, /PrivateName|888:1|01627|23456|utcTicks|player 0/);
});

test('reconnect-only evidence, other disconnects and failed saves cannot prove a desync disconnect or save', () => {
  const result = run([
    '2026-12-20T12:06:27.537Z|I|10||[Session] Reconnecting due to Desync | Counts: Desync=2',
    '2026-12-20T12:08:00.000Z|E|12||Disconnected: [Timeout]',
    '2026-12-20T12:09:30.458Z|I|1||[SaveCycle] BackendSaveResult: cycle=197, success=False',
  ].join('\n'), '--events');
  assert.equal(result.status, 0);
  const report = JSON.parse(result.stdout);
  assert.equal(report.desyncDisconnects, 0);
  assert.deepEqual(report.events, [{ time: '2026-12-20T12:06:27.537Z', type: 'desyncReconnect' }]);
  assert.equal(report.lastBackendSaveSuccess, null);
});
