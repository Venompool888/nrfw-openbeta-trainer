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
// Generates src/resource_loot_catalog.hpp from Open Beta Quantum data:
//   - Primary: scripts/quantum_snapshot.mjs (Build 37081 / Steam 27657695 beta.raw + raw/qdb.jsonl)
//   - Fallback: open beta/quantum/{beta-catalog.tsv, beta-all-offsets.tsv, beta-all.jsonl}
// Collects:
//   1. All LootSourceDataAsset entries under Assets/quantumAssetDatabase/lootSources/resourceNodes/
//   2. Unioned with any unique LootSource.Sources GUIDs from FarmableCropDataAsset
//   3. Unioned with verified gatherable StaticPickup LootSourceDataAssets outside resourceNodes/
//      (horseshoeCrabLootSourceData — 79 beach hand-gatherable StaticPickupView nodes).

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { loadSnapshot, getSnapshotDir, steamBuild, gameBuild } from './quantum_snapshot.mjs';
import { resolveOpenBetaRoot } from './resolve_paths.mjs';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const repoRoot = path.resolve(__dirname, '..');
const outHeaderPath = path.join(repoRoot, 'src', 'resource_loot_catalog.hpp');

// Verified hand-gatherable StaticPickupView LootSourceDataAsset GUIDs outside resourceNodes/.
const EXTRA_GATHER_LOOT_SOURCES = [
  { guid: '1147639769189290294', fallbackCategory: 'animals' }, // horseshoeCrabLootSourceData
];

function resolveOpenBetaDir() {
  const idx = process.argv.indexOf('--open-beta-dir');
  if (idx >= 0) {
    const cliVal = process.argv[idx + 1];
    if (!cliVal) {
      throw new Error('Missing path value for --open-beta-dir');
    }
    return path.resolve(cliVal);
  }
  if (process.env.NRFW_OPEN_BETA_DIR) {
    return path.resolve(process.env.NRFW_OPEN_BETA_DIR);
  }
  return resolveOpenBetaRoot(
    repoRoot,
    path.join('quantum', 'beta-catalog.tsv')
  );
}

function loadLegacyQuantumExports(quantumDir) {
  const catalogPath = path.join(quantumDir, 'beta-catalog.tsv');
  const offsetsPath = path.join(quantumDir, 'beta-all-offsets.tsv');
  const jsonlPath = path.join(quantumDir, 'beta-all.jsonl');
  if (!fs.existsSync(catalogPath) || !fs.existsSync(offsetsPath) || !fs.existsSync(jsonlPath)) {
    throw new Error(`Missing Quantum data files in: ${quantumDir}`);
  }
  const catalogLines = fs.readFileSync(catalogPath, 'utf8').split(/\r?\n/);
  const offsetsLines = fs.readFileSync(offsetsPath, 'utf8').split(/\r?\n/);

  const offsetMap = new Map();
  for (let i = 1; i < offsetsLines.length; ++i) {
    const line = offsetsLines[i];
    if (!line) continue;
    const p = line.split('\t');
    if (p.length >= 5) {
      offsetMap.set(p[0], { pos: Number(p[3]), bytes: Number(p[4]) });
    }
  }

  const assets = new Map();
  for (let i = 1; i < catalogLines.length; ++i) {
    const line = catalogLines[i];
    if (!line) continue;
    const p = line.split('\t');
    if (p.length >= 5) {
      assets.set(p[0], { guid: p[0], cls: p[1], name: p[2], path: p[4] });
    }
  }

  const fd = fs.openSync(jsonlPath, 'r');
  function read(guidStr) {
    const info = offsetMap.get(String(guidStr));
    if (!info || info.bytes <= 0) return null;
    const buf = Buffer.alloc(info.bytes);
    fs.readSync(fd, buf, 0, info.bytes, info.pos);
    return JSON.parse(buf.toString('utf8'));
  }
  function close() {
    fs.closeSync(fd);
  }
  return { assets, read, close, sourceLabel: `Open Beta Quantum exports (verified against Build ${gameBuild} / Steam ${steamBuild})` };
}

async function openQuantumData() {
  const openBetaRoot = resolveOpenBetaDir();
  const snapDir = getSnapshotDir(openBetaRoot);
  const hasSnapshot =
    fs.existsSync(path.join(snapDir, 'beta.raw')) &&
    fs.existsSync(path.join(snapDir, 'raw', 'qdb.jsonl'));
  if (hasSnapshot) {
    const snap = await loadSnapshot(openBetaRoot);
    return {
      assets: snap.assets,
      read: snap.read,
      close: () => {},
      sourceLabel: `Open Beta Build ${gameBuild} (Steam ${steamBuild}) Quantum snapshot`,
    };
  }
  const defaultQuantumDirs = [
    path.join(openBetaRoot, 'quantum'),
    path.resolve(repoRoot, '..', 'wicked-datamine', 'open beta', 'quantum'),
    path.resolve(repoRoot, '..', 'nrfw-encyclopedia', 'open beta', 'quantum'),
  ];
  const quantumDir = process.env.NRFW_QUANTUM_DIR ||
    defaultQuantumDirs.find(d => fs.existsSync(path.join(d, 'beta-catalog.tsv'))) ||
    defaultQuantumDirs[0];
  return loadLegacyQuantumExports(quantumDir);
}

function extractCategory(addr, fallback = 'farming') {
  const parts = String(addr || '').split('/');
  const idx = parts.findIndex(x => x.toLowerCase() === 'resourcenodes');
  if (idx >= 0 && idx + 1 < parts.length) {
    return parts[idx + 1];
  }
  const lsIdx = parts.findIndex(x => x.toLowerCase() === 'lootsources');
  if (lsIdx >= 0 && lsIdx + 1 < parts.length) {
    return parts[lsIdx + 1];
  }
  return fallback;
}

const qdata = await openQuantumData();
const lootSources = new Map(); // guidStr -> { guidBigInt, name, category, addr, fromCrop }

try {
  // 1. All LootSourceDataAsset under Assets/quantumAssetDatabase/lootSources/resourceNodes/
  for (const asset of qdata.assets.values()) {
    if (asset.cls !== 'LootSourceDataAsset') continue;
    if (!String(asset.path || '').toLowerCase().includes('assets/quantumassetdatabase/lootsources/resourcenodes/')) continue;
    lootSources.set(asset.guid, {
      guidStr: asset.guid,
      guidBigInt: BigInt(asset.guid),
      name: asset.name || asset.guid,
      category: extractCategory(asset.path),
      addr: asset.path || '',
      fromCrop: false,
    });
  }

  // 2. Union with all FarmableCropDataAsset LootSource.Sources GUIDs
  let cropCount = 0;
  let cropLinkedCount = 0;
  let cropAddedCount = 0;
  for (const asset of qdata.assets.values()) {
    if (asset.cls !== 'FarmableCropDataAsset') continue;
    cropCount++;
    const entry = qdata.read(asset.guid);
    const sources = entry?.fields?.LootSource?.Sources || [];
    for (const s of sources) {
      const srcGuid = String(s?.Id?.Value ?? '');
      if (!srcGuid || srcGuid === '0') continue;
      cropLinkedCount++;
      if (lootSources.has(srcGuid)) {
        lootSources.get(srcGuid).fromCrop = true;
      } else {
        const catRow = qdata.assets.get(srcGuid);
        lootSources.set(srcGuid, {
          guidStr: srcGuid,
          guidBigInt: BigInt(srcGuid),
          name: catRow ? catRow.name : srcGuid,
          category: catRow ? extractCategory(catRow.path) : 'farming',
          addr: catRow ? catRow.path : '',
          fromCrop: true,
        });
        cropAddedCount++;
      }
    }
  }

  // 3. Union with verified gatherable StaticPickup LootSourceDataAssets outside resourceNodes/
  let extraAddedCount = 0;
  for (const extra of EXTRA_GATHER_LOOT_SOURCES) {
    const catRow = qdata.assets.get(extra.guid);
    if (!catRow || catRow.cls !== 'LootSourceDataAsset') {
      throw new Error(`Expected LootSourceDataAsset ${extra.guid} missing in Quantum data`);
    }
    if (!lootSources.has(extra.guid)) {
      lootSources.set(extra.guid, {
        guidStr: extra.guid,
        guidBigInt: BigInt(extra.guid),
        name: catRow.name || extra.guid,
        category: extractCategory(catRow.path, extra.fallbackCategory),
        addr: catRow.path || '',
        fromCrop: false,
      });
      extraAddedCount++;
    }
  }

  // Audit LootProviders across all collected LootSourceDataAssets
  let totalProviders = 0;
  let specificStackable = 0;
  let specificNonStackable = 0;
  let filteredCount = 0;
  let goldCount = 0;
  for (const rec of lootSources.values()) {
    const entry = qdata.read(rec.guidStr);
    for (const le of (entry?.fields?.LootEntries || [])) {
      for (const wl of (le.Loots || [])) {
        const lp = wl.Loot;
        const obj = Array.isArray(lp) && lp.length >= 2 ? (lp[1] || {}) : (lp && typeof lp === 'object' ? lp : null);
        if (!obj) continue;
        totalProviders++;
        if (obj.SpecificItem) {
          const ig = String(obj.SpecificItem?.Id?.Value ?? '0');
          const ie = qdata.read(ig);
          const maxStack = Number(ie?.fields?.MaxItemsInStack ?? 1);
          if (maxStack > 1) specificStackable++;
          else specificNonStackable++;
        } else if ('Filter' in obj) {
          filteredCount++;
        } else {
          goldCount++;
        }
      }
    }
  }

  const sorted = [...lootSources.values()].sort((a, b) =>
    a.guidBigInt < b.guidBigInt ? -1 : a.guidBigInt > b.guidBigInt ? 1 : 0
  );

  function cEsc(s) {
    return String(s).replace(/\\/g, '\\\\').replace(/"/g, '\\"');
  }

  const lines = [
    '// ============================================================================',
    '// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.',
    '// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.',
    '// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer',
    '//                    https://pan.quark.cn/s/f2975fac53da',
    '// Free non-commercial sharing & derivative works are permitted ONLY if 100%',
    '// free with full MoonKnight / Venompool888 attribution preserved. Commercial',
    '// use, monetization, resale, paid bundling, or removing author attribution',
    '// (manually or via automated/AI tools) is strictly prohibited.',
    '// See LICENSE and NOTICE in the repository root.',
    '// ============================================================================',
    '// AUTO-GENERATED by scripts/generate_resource_loot_catalog.mjs — DO NOT HAND-EDIT.',
    `// Source: ${qdata.sourceLabel} (${sorted.length} unique LootSourceDataAsset GUIDs;`,
    `//   ${cropCount} FarmableCropDataAsset checked, ${cropLinkedCount} linked, ${cropAddedCount} crop-extra, ${extraAddedCount} pickup-extra).`,
    `// Audit: ${totalProviders} LootProviders (${specificStackable} stackable SpecificItem,`,
    `//   ${specificNonStackable} non-stackable SpecificItem [woodenShield], ${filteredCount} FilteredItemLoot, ${goldCount} GoldLoot).`,
    '#pragma once',
    '',
    '#include <cstddef>',
    '#include <cstdint>',
    '',
    'namespace nrfw {',
    '',
    'struct ResourceLootSourceEntry {',
    '    int64_t guid;',
    '    const char* name;',
    '    const char* category;',
    '};',
    '',
    `inline constexpr size_t kResourceLootSourceCount = ${sorted.length};`,
    'inline constexpr ResourceLootSourceEntry kResourceLootSources[kResourceLootSourceCount] = {',
  ];

  for (const rec of sorted) {
    lines.push(`    { ${rec.guidStr}LL, "${cEsc(rec.name)}", "${cEsc(rec.category)}" },`);
  }

  lines.push('};');
  lines.push('');
  lines.push('inline constexpr bool IsResourceLootSourceGuid(int64_t guid) noexcept {');
  lines.push('    size_t lo = 0;');
  lines.push('    size_t hi = kResourceLootSourceCount;');
  lines.push('    while (lo < hi) {');
  lines.push('        const size_t mid = lo + (hi - lo) / 2;');
  lines.push('        const int64_t cur = kResourceLootSources[mid].guid;');
  lines.push('        if (cur == guid) return true;');
  lines.push('        if (cur < guid) lo = mid + 1;');
  lines.push('        else hi = mid;');
  lines.push('    }');
  lines.push('    return false;');
  lines.push('}');
  lines.push('');
  lines.push('} // namespace nrfw');
  lines.push('');

  fs.writeFileSync(outHeaderPath, lines.join('\r\n'), 'utf8');
  console.log(
    `Generated ${outHeaderPath}: ${sorted.length} unique LootSourceDataAsset GUIDs ` +
    `(crops=${cropCount}, extra=${extraAddedCount}, providers=${totalProviders}, ` +
    `specStack=${specificStackable}, specNonStack=${specificNonStackable}, filtered=${filteredCount}, gold=${goldCount})`
  );
} finally {
  qdata.close();
}
