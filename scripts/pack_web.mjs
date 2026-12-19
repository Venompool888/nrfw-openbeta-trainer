#!/usr/bin/env node
/* ============================================================================
 * Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
 * NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
 * Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
 *                    https://pan.quark.cn/s/1815c6081126
 * Free non-commercial sharing & derivative works are permitted ONLY if 100%
 * free with full MoonKnight / Venompool888 attribution preserved. Commercial
 * use, monetization, resale, paid bundling, or removing author attribution
 * (manually or via automated/AI tools) is strictly prohibited.
 * See LICENSE and NOTICE in the repository root.
 * ============================================================================ */

// Zero-dependency Node.js packer for NRFW Open Beta Trainer LAN Web Companion.
// Packs web/ into src/web_assets.pak using WPAK v1 format (matching src/web_assets_loader.hpp):
//   16B header: "WPAK", uint32 LE version=1, uint32 LE entryCount, uint32 LE reserved=0
//   N * 20B dir entries: uint32 LE pathOffset, pathLen, dataOffset, dataLen, mimeTypeId
//   UTF-8 path string pool (forward slashes, no leading slash)
//   Raw file bytes

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const REPO_ROOT = path.resolve(__dirname, '..');
const WEB_DIR = path.join(REPO_ROOT, 'web');
const OUT_PAK = path.join(REPO_ROOT, 'src', 'web_assets.pak');

function mimeTypeIdFor(relPath) {
  const lower = relPath.toLowerCase();
  if (lower.endsWith('manifest.json') || lower.endsWith('.webmanifest')) return 8;
  const ext = path.extname(lower);
  switch (ext) {
    case '.html':
    case '.htm':
      return 1;
    case '.css':
      return 2;
    case '.js':
    case '.mjs':
      return 3;
    case '.json':
      return 4;
    case '.png':
      return 5;
    case '.svg':
      return 6;
    case '.ico':
      return 7;
    default:
      return 0;
  }
}

function collectFiles(dir, baseDir, out = []) {
  const entries = fs.readdirSync(dir, { withFileTypes: true });
  for (const ent of entries) {
    if (ent.name.startsWith('.')) continue;
    const full = path.join(dir, ent.name);
    if (ent.isDirectory()) {
      collectFiles(full, baseDir, out);
    } else if (ent.isFile()) {
      const rel = path.relative(baseDir, full).split(path.sep).join('/');
      if (rel.includes('..') || rel.startsWith('/')) {
        throw new Error(`Unsafe relative path: ${rel}`);
      }
      out.push({ rel, full });
    }
  }
  return out;
}

function packWeb() {
  if (!fs.existsSync(WEB_DIR)) {
    throw new Error(`web/ directory not found at ${WEB_DIR}`);
  }

  const files = collectFiles(WEB_DIR, WEB_DIR);
  files.sort((a, b) => (a.rel < b.rel ? -1 : a.rel > b.rel ? 1 : 0));

  if (files.length === 0) {
    throw new Error('No files found under web/ to pack');
  }

  const headerSize = 16;
  const dirEntrySize = 20;
  const dirTableSize = files.length * dirEntrySize;

  const pathBuffers = files.map((f) => Buffer.from(f.rel, 'utf8'));
  const dataBuffers = files.map((f) => fs.readFileSync(f.full));

  const pathPoolOffset = headerSize + dirTableSize;
  const totalPathBytes = pathBuffers.reduce((acc, b) => acc + b.length, 0);
  const dataPoolOffset = pathPoolOffset + totalPathBytes;
  const totalDataBytes = dataBuffers.reduce((acc, b) => acc + b.length, 0);
  const totalSize = dataPoolOffset + totalDataBytes;

  const out = Buffer.allocUnsafe(totalSize);

  // 16-byte WPAK v1 header
  out.write('WPAK', 0, 4, 'ascii');
  out.writeUInt32LE(1, 4); // version = 1
  out.writeUInt32LE(files.length, 8); // entryCount
  out.writeUInt32LE(0, 12); // reserved = 0

  let curPathOff = pathPoolOffset;
  let curDataOff = dataPoolOffset;

  for (let i = 0; i < files.length; i++) {
    const pBuf = pathBuffers[i];
    const dBuf = dataBuffers[i];
    const mimeId = mimeTypeIdFor(files[i].rel);

    const dirOff = headerSize + i * dirEntrySize;
    out.writeUInt32LE(curPathOff, dirOff);
    out.writeUInt32LE(pBuf.length, dirOff + 4);
    out.writeUInt32LE(curDataOff, dirOff + 8);
    out.writeUInt32LE(dBuf.length, dirOff + 12);
    out.writeUInt32LE(mimeId, dirOff + 16);

    pBuf.copy(out, curPathOff);
    curPathOff += pBuf.length;

    dBuf.copy(out, curDataOff);
    curDataOff += dBuf.length;
  }

  fs.mkdirSync(path.dirname(OUT_PAK), { recursive: true });
  fs.writeFileSync(OUT_PAK, out);

  console.log(`[pack_web] Packed ${files.length} files into ${OUT_PAK} (${totalSize} bytes)`);
  for (let i = 0; i < files.length; i++) {
    console.log(`  - ${files[i].rel} (${dataBuffers[i].length} B, mime=${mimeTypeIdFor(files[i].rel)})`);
  }
}

packWeb();
