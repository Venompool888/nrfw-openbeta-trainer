// ============================================================================
// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/f2975fac53da
// Free non-commercial sharing & derivative works are permitted ONLY if 100%
// free with full MoonKnight / Venompool888 attribution preserved. Commercial
// use, monetization, resale, paid bundling, or removing author attribution
// (manually or via automated/AI tools) is strictly prohibited.
// See LICENSE and NOTICE in the repository root.
// ============================================================================
// Use the same runtime database and Unity metadata for every catalog.
import fs from 'node:fs';
import path from 'node:path';
import { createHash } from 'node:crypto';
import { pathToFileURL } from 'node:url';

export const steamBuild = '27657695';
export const gameBuild = 37081;

// Quantum.ToolType values do not correspond to the enchantment mask bits.
// Farming tools lack an affix pool. Rods lack a weighted Plagued buff.
export const gatheringTools = {
  1: { subType: 'shovel', mask: 'Shovel', maxRarity: 2 },
  2: { subType: 'pickaxe', mask: 'Pickaxe', maxRarity: 2 },
  3: { subType: 'fishingRod', mask: 'FishingRod', maxRarity: 1 },
  4: { subType: 'woodcuttingAxe', mask: 'WoodcuttingAxe', maxRarity: 2 },
};

export function getSnapshotDir(root) {
  return process.env.NRFW_QUANTUM_DIR
    ? path.resolve(process.env.NRFW_QUANTUM_DIR)
    : path.join(root, 'experimental', 'restoration', 'editions', steamBuild, 'quantum');
}

export async function loadSnapshot(root) {
  const dir = getSnapshotDir(root);
  const rawPath = path.join(dir, 'beta.raw');
  const qdbPath = path.join(dir, 'raw', 'qdb.jsonl');
  if (!fs.existsSync(rawPath) || !fs.existsSync(qdbPath)) {
    throw new Error(`Set NRFW_QUANTUM_DIR to the ${steamBuild} export containing beta.raw and raw/qdb.jsonl`);
  }
  const raw = fs.readFileSync(rawPath);
  const qdb = fs.readFileSync(qdbPath);
  const sha = data => createHash('sha256').update(data).digest('hex');
  if (sha(raw) !== '24d1473fb16b1e88bb49b67441dca13ed41d12df5891652e210115d0cb86b98b' ||
      sha(qdb) !== '7df88aacfc5b3ec7158c3848d80dc8bfd10a8e97d529bba05b64d2e64ed7b1e1') {
    throw new Error(`Unexpected Quantum export for ${steamBuild} / ${gameBuild}. Check both input files.`);
  }

  const { Stream, readHeader } = await import(pathToFileURL(path.join(root, 'experimental', 'quantum', 'parser.mjs')).href);
  const stream = new Stream(raw);
  const index = new Map();
  const count = stream.arr();
  for (let i = 0; i < count; ++i) {
    const row = readHeader(stream);
    if (!row) continue;
    if (index.has(row.id)) throw new Error(`Duplicate Quantum GUID ${row.id}`);
    index.set(row.id, row);
  }
  if (stream.p !== raw.length || index.size !== 39764) throw new Error('Incomplete Quantum index');

  // Unity also contains obsolete assets. Only the runtime database establishes membership.
  const assets = new Map();
  for (const line of qdb.toString('utf8').split(/\r?\n/)) {
    if (!line) continue;
    const { guid, cls, name, path, fields } = JSON.parse(line);
    if (!index.has(guid)) continue;
    if (assets.has(guid)) throw new Error(`Duplicate Unity GUID ${guid}`);
    assets.set(guid, { guid, cls, name, path, hidden: !!fields.Hidden, item: 'ItemNameMsg' in fields });
  }
  function read(guid) {
    const row = index.get(guid);
    if (!row) return null;
    const record = new Stream(raw.subarray(row.start, row.end));
    const [, fields] = record.get();
    if (record.p !== row.end - row.start || String(fields.Identifier.Guid.Value) !== guid) {
      throw new Error(`Invalid Quantum record ${guid}`);
    }
    return { ...assets.get(guid), fields };
  }
  return { assets, read, qdbPath };
}
