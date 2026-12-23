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
// Generates src/resource_loot_catalog.hpp from Open Beta Quantum data exports:
//   - All LootSourceDataAsset entries under Assets/quantumAssetDatabase/lootSources/resourceNodes/
//   - Unioned with any unique LootSource.Sources GUIDs from FarmableCropDataAsset
// Reads beta-all.jsonl strictly via beta-all-offsets.tsv + fs.readSync (never loads >512MB into RAM).

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const repoRoot = path.resolve(__dirname, '..');

const quantumDir = process.env.NRFW_QUANTUM_DIR ||
  'C:\\Users\\yuri\\Desktop\\nrfw-encyclopedia\\open beta\\quantum';
const catalogPath = path.join(quantumDir, 'beta-catalog.tsv');
const offsetsPath = path.join(quantumDir, 'beta-all-offsets.tsv');
const jsonlPath = path.join(quantumDir, 'beta-all.jsonl');
const outHeaderPath = path.join(repoRoot, 'src', 'resource_loot_catalog.hpp');

if (!fs.existsSync(catalogPath) || !fs.existsSync(offsetsPath) || !fs.existsSync(jsonlPath)) {
  console.error(`Missing Quantum data files in: ${quantumDir}`);
  process.exit(1);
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

const catalogByGuid = new Map();
const catalogRows = [];
for (let i = 1; i < catalogLines.length; ++i) {
  const line = catalogLines[i];
  if (!line) continue;
  const p = line.split('\t');
  if (p.length >= 5) {
    catalogByGuid.set(p[0], p);
    catalogRows.push(p);
  }
}

const fd = fs.openSync(jsonlPath, 'r');
function readEntry(guidStr) {
  const info = offsetMap.get(String(guidStr));
  if (!info || info.bytes <= 0) return null;
  const buf = Buffer.alloc(info.bytes);
  fs.readSync(fd, buf, 0, info.bytes, info.pos);
  return JSON.parse(buf.toString('utf8'));
}

function extractCategory(addr) {
  const parts = String(addr || '').split('/');
  const idx = parts.findIndex(x => x.toLowerCase() === 'resourcenodes');
  if (idx >= 0 && idx + 1 < parts.length) {
    return parts[idx + 1];
  }
  return 'farming';
}

const lootSources = new Map(); // guidStr -> { guidBigInt, name, category, addr, fromCrop }

// 1. All LootSourceDataAsset under Assets/quantumAssetDatabase/lootSources/resourceNodes/
for (const p of catalogRows) {
  const [guid, cls, name, , addr] = p;
  if (cls !== 'LootSourceDataAsset') continue;
  if (!String(addr).toLowerCase().includes('assets/quantumassetdatabase/lootsources/resourcenodes/')) continue;
  lootSources.set(guid, {
    guidStr: guid,
    guidBigInt: BigInt(guid),
    name: name || guid,
    category: extractCategory(addr),
    addr,
    fromCrop: false,
  });
}

// 2. Union with all FarmableCropDataAsset LootSource.Sources GUIDs
let cropCount = 0;
let cropLinkedCount = 0;
let cropAddedCount = 0;
for (const p of catalogRows) {
  const [guid, cls] = p;
  if (cls !== 'FarmableCropDataAsset') continue;
  cropCount++;
  const entry = readEntry(guid);
  const sources = entry?.fields?.LootSource?.Sources || [];
  for (const s of sources) {
    const srcGuid = String(s?.Id?.Value ?? '');
    if (!srcGuid || srcGuid === '0') continue;
    cropLinkedCount++;
    if (lootSources.has(srcGuid)) {
      lootSources.get(srcGuid).fromCrop = true;
    } else {
      const catRow = catalogByGuid.get(srcGuid);
      lootSources.set(srcGuid, {
        guidStr: srcGuid,
        guidBigInt: BigInt(srcGuid),
        name: catRow ? catRow[2] : srcGuid,
        category: catRow ? extractCategory(catRow[4]) : 'farming',
        addr: catRow ? catRow[4] : '',
        fromCrop: true,
      });
      cropAddedCount++;
    }
  }
}

// Audit LootProviders across all collected LootSourceDataAssets
let totalProviders = 0;
let specificStackable = 0;
let specificNonStackable = 0;
let filteredCount = 0;
let goldCount = 0;
for (const rec of lootSources.values()) {
  const entry = readEntry(rec.guidStr);
  for (const le of (entry?.fields?.LootEntries || [])) {
    for (const wl of (le.Loots || [])) {
      const lp = wl.Loot;
      if (!Array.isArray(lp) || lp.length < 2) continue;
      const obj = lp[1] || {};
      totalProviders++;
      if (obj.SpecificItem) {
        const ig = String(obj.SpecificItem?.Id?.Value ?? '0');
        const ie = readEntry(ig);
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

fs.closeSync(fd);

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
  `// Source: Open Beta Quantum exports (${sorted.length} unique LootSourceDataAsset GUIDs;`,
  `//   ${cropCount} FarmableCropDataAsset checked, ${cropLinkedCount} linked, ${cropAddedCount} extra outside resourceNodes/).`,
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
lines.push('} // namespace nrfw');
lines.push('');

fs.writeFileSync(outHeaderPath, lines.join('\r\n'), 'utf8');
console.log(
  `Generated ${outHeaderPath}: ${sorted.length} unique LootSourceDataAsset GUIDs ` +
  `(crops=${cropCount}, providers=${totalProviders}, specStack=${specificStackable}, ` +
  `specNonStack=${specificNonStackable}, filtered=${filteredCount}, gold=${goldCount})`
);
