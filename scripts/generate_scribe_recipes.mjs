// ============================================================================
// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/1815c6081126
// Free non-commercial sharing & derivative works are permitted ONLY if 100%
// free with full MoonKnight / Venompool888 attribution preserved. Commercial
// use, monetization, resale, paid bundling, or removing author attribution
// (manually or via automated/AI tools) is strictly prohibited.
// See LICENSE and NOTICE in the repository root.
// ============================================================================
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { resolveOpenBetaRoot } from './resolve_paths.mjs';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const trainerRoot = path.resolve(__dirname, '..');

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
    trainerRoot,
    path.join('experimental', 'hunt', 'patch', '27503322', 'beta.raw')
  );
}

function compareSignedInt64Str(a, b) {
  const ba = BigInt(a);
  const bb = BigInt(b);
  return ba < bb ? -1 : ba > bb ? 1 : 0;
}

const openBetaRoot = resolveOpenBetaDir();
const patchBetaRawPath = path.join(openBetaRoot, 'experimental', 'hunt', 'patch', '27503322', 'beta.raw');
const quantumParserPath = path.join(openBetaRoot, 'experimental', 'quantum', 'parser.mjs');
const catalogCppPath = path.join(trainerRoot, 'src', 'item_catalog.cpp');
const outHeaderPath = path.join(trainerRoot, 'src', 'scribe_recipe_catalog.hpp');

if (!fs.existsSync(patchBetaRawPath)) {
  throw new Error(`Missing Build 27503322 AssetDB dump: ${patchBetaRawPath}`);
}
if (!fs.existsSync(quantumParserPath)) {
  throw new Error(`Missing Quantum parser: ${quantumParserPath}`);
}

const catalogGuids = new Set();
if (fs.existsSync(catalogCppPath)) {
  const catText = fs.readFileSync(catalogCppPath, 'utf8');
  for (const m of catText.matchAll(/\{\s*(-?\d+)LL,\s*ItemCat::\w+,/g)) {
    catalogGuids.add(m[1]);
  }
}

const { Stream, readHeader } = await import(pathToFileURL(quantumParserPath).href);
const rawBuf = fs.readFileSync(patchBetaRawPath);
const s = new Stream(rawBuf);
const recordCount = s.arr();

let totalHeroItems = 0;
let totalCraftable = 0;
let excludedUnique = 0;
let excludedFilter57 = 0;
const seen = new Set();
const guids = [];
const stationBreakdown = new Map();

// Matches Build 27503322 (BuildID 36823) GameAssembly.dll rules verbatim:
// 1. Quantum.InventoryAPI::IsCraftableForRecipeLearning (RVA 0x014CD5C4):
//      itemData != null && CraftingIngredients (+0xD0).Length > 0 && CraftingStations (+0xE8) != 0
// 2. Moon.Forsaken.LearnedRecipes.ResearchRecipesItemsElement::EnsureGlobalIndexBuilt (RVA 0x0495ED7C):
//      !UniqueItemConfig.IsUnique (+0xB0 == 0) && FilterType (+0x100) != 57 (0x39)
for (let i = 0; i < recordCount; i++) {
  const r = readHeader(s);
  if (!r || r.id === '0') continue;
  let f = null;
  try {
    const st = new Stream(rawBuf.subarray(r.start, r.end));
    const got = st.get();
    if (got && got[1] && typeof got[1] === 'object') {
      f = got[1];
    }
  } catch {
    continue;
  }
  if (!f || !('CraftingIngredients' in f) || !('CraftingStations' in f)) continue;
  totalHeroItems++;

  const ing = Array.isArray(f.CraftingIngredients) ? f.CraftingIngredients : [];
  const stations = Number(f.CraftingStations) || 0;
  if (ing.length === 0 || stations === 0) continue;
  totalCraftable++;

  if (f.UniqueItemConfig && f.UniqueItemConfig.IsUnique) {
    excludedUnique++;
    continue;
  }
  if (Number(f.FilterType ?? -1) === 57) {
    excludedFilter57++;
    continue;
  }
  if (seen.has(r.id)) continue;
  if (catalogGuids.size > 0 && !catalogGuids.has(r.id)) {
    throw new Error(`Craftable GUID ${r.id} not found in src/item_catalog.cpp`);
  }
  seen.add(r.id);
  guids.push(r.id);
  stationBreakdown.set(stations, (stationBreakdown.get(stations) || 0) + 1);
}

guids.sort(compareSignedInt64Str);

const lines = [];
lines.push('// ============================================================================');
lines.push('// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.');
lines.push('// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.');
lines.push('// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer');
lines.push('//                    https://pan.quark.cn/s/1815c6081126');
lines.push('// Free non-commercial sharing & derivative works are permitted ONLY if 100%');
lines.push('// free with full MoonKnight / Venompool888 attribution preserved. Commercial');
lines.push('// use, monetization, resale, paid bundling, or removing author attribution');
lines.push('// (manually or via automated/AI tools) is strictly prohibited.');
lines.push('// See LICENSE and NOTICE in the repository root.');
lines.push('// ============================================================================');
lines.push('#pragma once');
lines.push('');
lines.push('#include "moonknight_venompool_provenance.hpp"');
lines.push('');
lines.push('// Auto-generated by scripts/generate_scribe_recipes.mjs from Build 27503322 (36823) beta.raw.');
lines.push('// Do NOT edit manually. Re-run: node scripts/generate_scribe_recipes.mjs');
lines.push('//');
lines.push('// Eligibility proof (Build 27503322 / 36823 GameAssembly.dll):');
lines.push('//   - Quantum.InventoryAPI::IsCraftableForRecipeLearning (RVA 0x014CD5C4):');
lines.push('//       CraftingIngredients (+0xD0).Length > 0 && CraftingStations (+0xE8) != 0');
lines.push('//   - ResearchRecipesItemsElement::EnsureGlobalIndexBuilt (RVA 0x0495ED7C):');
lines.push('//       !UniqueItemConfig.IsUnique (+0xB0 == 0) && FilterType (+0x100) != 57 (0x39)');
lines.push(`// Stats: ${totalHeroItems} HeroItemData, ${totalCraftable} IsCraftableForRecipeLearning, ${excludedUnique} Unique excluded, ${excludedFilter57} FilterType=57 excluded -> ${guids.length} Scribe Table recipe GUIDs.`);
lines.push('');
lines.push('#include <cstddef>');
lines.push('#include <cstdint>');
lines.push('');
lines.push('namespace nrfw {');
lines.push('');
lines.push(`inline constexpr size_t kScribeRecipeCount = ${guids.length};`);
lines.push('');
lines.push('// Sorted ascending signed int64 AssetRef<HeroItemData> GUIDs (for binary_search).');
lines.push(`inline constexpr int64_t kScribeRecipeGuids[${guids.length}] = {`);
for (let i = 0; i < guids.length; i += 4) {
  const chunk = guids.slice(i, i + 4).map((g) => `${g}LL`).join(', ');
  const suffix = (i + 4 < guids.length) ? ',' : '';
  lines.push(`    ${chunk}${suffix}`);
}
lines.push('};');
lines.push('');
lines.push('} // namespace nrfw');
lines.push('');

fs.writeFileSync(outHeaderPath, lines.join('\n'), 'utf8');
console.log(`[generate_scribe_recipes] Wrote ${guids.length} GUIDs to src/scribe_recipe_catalog.hpp`);
console.log(`  HeroItemData: ${totalHeroItems}, IsCraftableForRecipeLearning: ${totalCraftable}, excludedUnique: ${excludedUnique}, excludedFilter57: ${excludedFilter57}`);
console.log(`  Station breakdown:`, [...stationBreakdown.entries()].sort((a, b) => b[1] - a[1]).map(([k, v]) => `0x${k.toString(16)}=${v}`).join(', '));
