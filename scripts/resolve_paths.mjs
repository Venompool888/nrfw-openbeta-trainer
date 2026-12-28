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
import fs from 'node:fs';
import { createRequire } from 'node:module';
import path from 'node:path';

/**
 * Resolves the local `open beta/` research archive directory from either the
 * standalone Desktop repository (`../wicked-datamine/open beta`, fallback
 * `../nrfw-encyclopedia/open beta`) or an in-tree layout
 * (`open beta/mods/OpenBetaTrainer`), with environment overrides.
 */
export function resolveOpenBetaRoot(trainerRoot, markerRelPath) {
  const candidates = [];

  if (process.env.NRFW_OPEN_BETA_ROOT) {
    candidates.push(path.resolve(process.env.NRFW_OPEN_BETA_ROOT));
  }
  if (process.env.NRFW_ENCYCLOPEDIA_ROOT) {
    candidates.push(path.join(path.resolve(process.env.NRFW_ENCYCLOPEDIA_ROOT), 'open beta'));
  }

  let dir = path.resolve(trainerRoot);
  for (let depth = 0; depth < 4; depth++) {
    const parent = path.dirname(dir);
    if (parent === dir) break;
    dir = parent;
    candidates.push(dir);
    candidates.push(path.join(dir, 'open beta'));
    candidates.push(path.join(dir, 'wicked-datamine', 'open beta'));
    candidates.push(path.join(dir, 'nrfw-encyclopedia', 'open beta'));
  }

  for (const candidate of candidates) {
    const checkPath = markerRelPath ? path.join(candidate, markerRelPath) : candidate;
    if (fs.existsSync(checkPath)) {
      return candidate;
    }
  }

  const markerInfo = markerRelPath ? ` (expected marker: ${markerRelPath})` : '';
  throw new Error(
    `Could not locate Open Beta data root${markerInfo}. ` +
      'Set NRFW_OPEN_BETA_ROOT (or NRFW_ENCYCLOPEDIA_ROOT) or place wicked-datamine (or nrfw-encyclopedia) as a sibling directory.'
  );
}

/**
 * Resolves the `sharp` package from env override, local node_modules,
 * sibling/ancestor `wicked-datamine/node_modules` (fallback `nrfw-encyclopedia/node_modules`),
 * or standard module resolution.
 */
export function resolveSharp(trainerRoot) {
  const require = createRequire(import.meta.url);
  const candidates = [];

  if (process.env.NRFW_SHARP_PATH) {
    candidates.push(path.resolve(process.env.NRFW_SHARP_PATH));
  }
  candidates.push(path.join(path.resolve(trainerRoot), 'node_modules', 'sharp'));

  if (process.env.NRFW_ENCYCLOPEDIA_ROOT) {
    candidates.push(path.join(path.resolve(process.env.NRFW_ENCYCLOPEDIA_ROOT), 'node_modules', 'sharp'));
  }

  let dir = path.resolve(trainerRoot);
  for (let depth = 0; depth < 4; depth++) {
    const parent = path.dirname(dir);
    if (parent === dir) break;
    dir = parent;
    candidates.push(path.join(dir, 'node_modules', 'sharp'));
    candidates.push(path.join(dir, 'wicked-datamine', 'node_modules', 'sharp'));
    candidates.push(path.join(dir, 'nrfw-encyclopedia', 'node_modules', 'sharp'));
  }

  for (const candidate of candidates) {
    if (fs.existsSync(candidate)) {
      return require(candidate);
    }
  }

  try {
    return require('sharp');
  } catch (err) {
    throw new Error(
      'Could not locate sharp package. Set NRFW_SHARP_PATH (or NRFW_ENCYCLOPEDIA_ROOT), ' +
        'install sharp locally, or place wicked-datamine (or nrfw-encyclopedia) as a sibling directory. ' +
        `Original error: ${err instanceof Error ? err.message : String(err)}`
    );
  }
}
