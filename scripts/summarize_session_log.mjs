// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% FREE / NOT FOR SALE. See LICENSE and NOTICE.

// Read a single Unity log. Return aggregate counts only, never lines or file paths.
import { createReadStream } from 'node:fs';
import { createInterface } from 'node:readline';

async function summarize(input) {
  const counts = {
    lines: 0, firstTimestamp: null, lastTimestamp: null,
    viewFrameParameterLines: 0, simulationStackLines: 0, destroyedReceiverLines: 0,
    healingMentions: 0, foodMentions: 0, replayMentions: 0, desyncMentions: 0,
  };
  let hasContent = false;
  for await (const line of createInterface({ input, crlfDelay: Infinity })) {
    counts.lines++;
    if (!hasContent && line.trim()) hasContent = true;
    const match = /^\uFEFF?(\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}(?:\.\d+)?Z?)\|/.exec(line);
    if (match) {
      counts.firstTimestamp ??= match[1];
      counts.lastTimestamp = match[1];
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
  if (process.argv.length > 3) throw new Error();
  const log = await summarize(process.argv[2] ? createReadStream(process.argv[2], 'utf8') : process.stdin);
  console.log(JSON.stringify(log));
} catch {
  console.error('Provide one readable nonempty Unity log as a path or on stdin.');
  process.exitCode = 1;
}
