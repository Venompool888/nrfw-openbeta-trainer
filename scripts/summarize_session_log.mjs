// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% FREE / NOT FOR SALE. See LICENSE and NOTICE.

// Read a single Unity log. No raw messages, player IDs, item handles or file paths.
import { createReadStream } from 'node:fs';
import { createInterface } from 'node:readline';

function recordEvent(report, time, line) {
  const message = /^\uFEFF?[^|]+\|[A-Z]\|\d+\|\|(.*)$/.exec(line)?.[1];
  if (!message) return;
  // The game logs the disconnect and subsequent reconnect separately.
  // A cumulative counter or an ordinary shutdown is not another incident.
  if (/^Disconnected: \[Desync\]\s*$/.test(message)) {
    report.desyncDisconnects++;
    report.events.push({ time, type: 'desyncDisconnect' });
  } else if (/^\[Session\] Reconnecting due to Desync\b/.test(message)) {
    report.events.push({ time, type: 'desyncReconnect' });
  } else if (/^Starting online quit client saving process\./.test(message)) {
    report.events.push({ time, type: 'onlineQuit' });
  } else if (/^\[SaveCycle\] BackendSaveResult: cycle=\d+, success=True\b/.test(message)) {
    report.lastBackendSaveSuccess = time;
  } else {
    const chest = /^TransferCommunityChestItemPlayerCommand: rejected from player \d+: count (\d+) of item Item\[[^\]]+\] is outside 1\.\.(\d+), the total its container holds\b/.exec(message);
    if (chest) report.events.push({ time, type: 'chestQuantityRejected',
      requested: Number(chest[1]), available: Number(chest[2]) });
    const discard = /^RequestDiscardItem: rejected discard from player \d+: item Item\[[^\]]+\] does not exist or is not in an inventory\. Item Item\[[^\]]+\], count (\d+)\./.exec(message);
    if (discard) report.events.push({ time, type: 'discardMissingItem', quantity: Number(discard[1]) });
  }
}

async function summarize(input, withEvents) {
  const counts = {
    lines: 0, firstTimestamp: null, lastTimestamp: null,
    viewFrameParameterLines: 0, simulationStackLines: 0, destroyedReceiverLines: 0,
    healingMentions: 0, foodMentions: 0, replayMentions: 0, desyncMentions: 0,
  };
  if (withEvents) Object.assign(counts, { desyncDisconnects: 0, lastBackendSaveSuccess: null, events: [] });
  let hasContent = false;
  for await (const line of createInterface({ input, crlfDelay: Infinity })) {
    counts.lines++;
    if (!hasContent && line.trim()) hasContent = true;
    const match = /^\uFEFF?(\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}(?:\.\d+)?Z?)\|/.exec(line);
    if (match) {
      counts.firstTimestamp ??= match[1];
      counts.lastTimestamp = match[1];
      if (withEvents) recordEvent(counts, match[1], line);
    }
    // A parameter in a stack trace carries no frame value. Avoid turning
    // stack symbols such as HealthBar.Update into a reported heal.
    if (/^\s*at\s+/.test(line)) {
      if (/Quantum\.ViewSync\.EventSynchronization\.(ProcessEvent|DispatchEvents)\b.*\blatestVerifiedFrameNumber\b/.test(line))
        counts.viewFrameParameterLines++;
      if (/Photon\.Deterministic\.DeterministicSimulator\.SimulateVerified\b/.test(line))
        counts.simulationStackLines++;
      continue;
    }
    if (/Damage Receiver exists for owner that is already destroyed/i.test(line)) counts.destroyedReceiverLines++;
    // These are lines mentioning a topic, not successful actions or a count of events.
    if (/health|heal(?:ed|ing)?\b|\bHP\b|regen(?:eration)?\b|lifesteal|治疗|回复生命|生命值|回血|血量/i.test(line)) counts.healingMentions++;
    if (/\b(?:food|potion|consumable)s?\b|食物|药水/i.test(line)) counts.foodMentions++;
    if (/roll[ -]?back|re-?simulat|回滚|重算/i.test(line)) counts.replayMentions++;
    if (/desync|out[ -]?of[ -]?sync|checksum\s+(?:mismatch|error)|不同步|校验和不匹配/i.test(line)) counts.desyncMentions++;
  }
  if (!hasContent) throw new Error('Empty log');
  return counts;
}

try {
  const args = process.argv.slice(2);
  const withEvents = args[0] === '--events';
  if (withEvents) args.shift();
  if (args.length > 1) throw new Error();
  const log = await summarize(args[0] ? createReadStream(args[0], 'utf8') : process.stdin, withEvents);
  console.log(JSON.stringify(log));
} catch {
  console.error('Provide one readable nonempty Unity log as a path or on stdin.');
  process.exitCode = 1;
}
