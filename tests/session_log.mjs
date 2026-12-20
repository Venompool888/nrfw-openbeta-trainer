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
