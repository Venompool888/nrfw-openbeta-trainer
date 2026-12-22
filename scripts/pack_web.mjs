#!/usr/bin/env node
/* ============================================================================
 * Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
 * NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
 * Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
 *                    https://pan.quark.cn/s/f2975fac53da
 * Free non-commercial sharing & derivative works are permitted ONLY if 100%
 * free with full MoonKnight / Venompool888 attribution preserved. Commercial
 * use, monetization, resale, paid bundling, or removing author attribution
 * (manually or via automated/AI tools) is strictly prohibited.
 * See LICENSE and NOTICE in the repository root.
 * ============================================================================ */

// Zero-dependency Node.js packer for NRFW Open Beta Trainer LAN Web Companion.
// 1. Generates official Cerim Whisper (低语) app icons from src/whisper_icon.png + src/nrfw_assets.pak:
//      - web/icons/icon-192.png (192x192)
//      - web/icons/icon-512.png (512x512)
//      - web/icons/apple-touch-icon.png (180x180)
//      - src/app.ico (multi-res Windows icon: 16/24/32/48 DIB + 64/128/256 PNG)
//      - android/app/src/main/res/drawable-nodpi/ic_launcher_{background,foreground,monochrome}.png (432x432 Adaptive Icon)
//      - android/app/src/main/res/mipmap-{mdpi..xxxhdpi}/ic_launcher{,_round}.png (legacy fallbacks)
// 2. Packs everything under web/ into src/web_assets.pak using WPAK v1 format:
//      16B header: "WPAK", uint32 LE version=1, uint32 LE entryCount, uint32 LE reserved=0
//      N * 20B dir entries: uint32 LE pathOffset, pathLen, dataOffset, dataLen, mimeTypeId
//      UTF-8 path string pool (forward slashes, no leading slash)
//      Raw file bytes

import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';
import { fileURLToPath } from 'node:url';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const REPO_ROOT = path.resolve(__dirname, '..');
const WEB_DIR = path.join(REPO_ROOT, 'web');
const ICONS_DIR = path.join(WEB_DIR, 'icons');
const NPAK_PATH = path.join(REPO_ROOT, 'src', 'nrfw_assets.pak');
const WHISPER_ICON_PATH = path.join(REPO_ROOT, 'src', 'whisper_icon.png');
const ANDROID_RES_DIR = path.join(REPO_ROOT, 'android', 'app', 'src', 'main', 'res');
const OUT_ICO = path.join(REPO_ROOT, 'src', 'app.ico');
const OUT_PAK = path.join(REPO_ROOT, 'src', 'web_assets.pak');

// NPAK UiSprite indices from src/asset_manifest.hpp
const SPRITE_TAB_SELECTION_RING = 21; // 72x72 gold circular halo
const SPRITE_PANEL_BACKDROP_SQ = 34;  // 512x539 dark painterly Cerim square
const SPRITE_ICON_ICHOR = 59;         // 40x48 Plague Ichor crest emblem

// ---- Pure Node PNG CRC32 / Decoder / Encoder ----
const CRC_TABLE = new Uint32Array(256);
for (let i = 0; i < 256; i++) {
  let c = i;
  for (let k = 0; k < 8; k++) {
    c = (c & 1) ? (0xedb88320 ^ (c >>> 1)) : (c >>> 1);
  }
  CRC_TABLE[i] = c >>> 0;
}

function crc32(buf) {
  let c = 0xffffffff;
  for (let i = 0; i < buf.length; i++) {
    c = CRC_TABLE[(c ^ buf[i]) & 0xff] ^ (c >>> 8);
  }
  return (c ^ 0xffffffff) >>> 0;
}

function makeChunk(type, data) {
  const typeBuf = Buffer.from(type, 'ascii');
  const lenBuf = Buffer.allocUnsafe(4);
  lenBuf.writeUInt32BE(data.length, 0);
  const crcInput = Buffer.concat([typeBuf, data]);
  const crcBuf = Buffer.allocUnsafe(4);
  crcBuf.writeUInt32BE(crc32(crcInput), 0);
  return Buffer.concat([lenBuf, typeBuf, data, crcBuf]);
}

function encodePngRgba(width, height, rgba) {
  const sig = Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]);
  const ihdr = Buffer.allocUnsafe(13);
  ihdr.writeUInt32BE(width, 0);
  ihdr.writeUInt32BE(height, 4);
  ihdr[8] = 8; // bit depth
  ihdr[9] = 6; // RGBA
  ihdr[10] = 0; // compression
  ihdr[11] = 0; // filter
  ihdr[12] = 0; // interlace

  const stride = width * 4;
  const raw = Buffer.allocUnsafe((stride + 1) * height);
  for (let y = 0; y < height; y++) {
    const rowOff = y * (stride + 1);
    raw[rowOff] = 0; // filter: None
    const srcOff = y * stride;
    for (let x = 0; x < stride; x++) {
      raw[rowOff + 1 + x] = rgba[srcOff + x];
    }
  }
  const idat = zlib.deflateSync(raw, { level: 9 });
  return Buffer.concat([sig, makeChunk('IHDR', ihdr), makeChunk('IDAT', idat), makeChunk('IEND', Buffer.alloc(0))]);
}

function paethPredictor(a, b, c) {
  const p = a + b - c;
  const pa = Math.abs(p - a);
  const pb = Math.abs(p - b);
  const pc = Math.abs(p - c);
  if (pa <= pb && pa <= pc) return a;
  if (pb <= pc) return b;
  return c;
}

function decodePngRgba(buf) {
  const sig = [137, 80, 78, 71, 13, 10, 26, 10];
  for (let i = 0; i < 8; i++) {
    if (buf[i] !== sig[i]) throw new Error('Invalid PNG signature');
  }
  let pos = 8;
  let width = 0;
  let height = 0;
  let bitDepth = 0;
  let colorType = 0;
  let plte = null;
  let trns = null;
  const idatChunks = [];

  while (pos + 8 <= buf.length) {
    const len = buf.readUInt32BE(pos);
    const type = buf.toString('ascii', pos + 4, pos + 8);
    const data = buf.subarray(pos + 8, pos + 8 + len);
    pos += 12 + len;
    if (type === 'IHDR') {
      width = data.readUInt32BE(0);
      height = data.readUInt32BE(4);
      bitDepth = data[8];
      colorType = data[9];
    } else if (type === 'PLTE') {
      plte = data;
    } else if (type === 'tRNS') {
      trns = data;
    } else if (type === 'IDAT') {
      idatChunks.push(data);
    } else if (type === 'IEND') {
      break;
    }
  }

  if (bitDepth !== 8 || (colorType !== 6 && colorType !== 2 && colorType !== 3 && colorType !== 4 && colorType !== 0)) {
    throw new Error(`Unsupported PNG format (bitDepth=${bitDepth}, colorType=${colorType})`);
  }
  const bpp = colorType === 6 ? 4 : colorType === 2 ? 3 : colorType === 4 ? 2 : 1;
  const stride = width * bpp;
  const raw = zlib.inflateSync(Buffer.concat(idatChunks));
  const decoded = new Uint8Array(width * height * bpp);

  let inOff = 0;
  for (let y = 0; y < height; y++) {
    const filter = raw[inOff++];
    const rowOut = y * stride;
    for (let x = 0; x < stride; x++) {
      const val = raw[inOff++];
      const a = x >= bpp ? decoded[rowOut + x - bpp] : 0;
      const b = y > 0 ? decoded[rowOut - stride + x] : 0;
      const c = x >= bpp && y > 0 ? decoded[rowOut - stride + x - bpp] : 0;
      let out = val;
      if (filter === 1) out = (val + a) & 0xff;
      else if (filter === 2) out = (val + b) & 0xff;
      else if (filter === 3) out = (val + ((a + b) >> 1)) & 0xff;
      else if (filter === 4) out = (val + paethPredictor(a, b, c)) & 0xff;
      decoded[rowOut + x] = out;
    }
  }

  const rgba = new Uint8Array(width * height * 4);
  if (colorType === 6) {
    rgba.set(decoded);
  } else if (colorType === 2) {
    for (let i = 0, j = 0; i < width * height; i++, j += 3) {
      rgba[i * 4] = decoded[j];
      rgba[i * 4 + 1] = decoded[j + 1];
      rgba[i * 4 + 2] = decoded[j + 2];
      rgba[i * 4 + 3] = 255;
    }
  } else if (colorType === 4) {
    for (let i = 0, j = 0; i < width * height; i++, j += 2) {
      const g = decoded[j];
      rgba[i * 4] = g;
      rgba[i * 4 + 1] = g;
      rgba[i * 4 + 2] = g;
      rgba[i * 4 + 3] = decoded[j + 1];
    }
  } else if (colorType === 0) {
    for (let i = 0; i < width * height; i++) {
      const g = decoded[i];
      rgba[i * 4] = g;
      rgba[i * 4 + 1] = g;
      rgba[i * 4 + 2] = g;
      rgba[i * 4 + 3] = 255;
    }
  } else {
    if (!plte) throw new Error('Indexed PNG missing PLTE chunk');
    for (let i = 0; i < width * height; i++) {
      const idx = decoded[i];
      rgba[i * 4] = plte[idx * 3] ?? 0;
      rgba[i * 4 + 1] = plte[idx * 3 + 1] ?? 0;
      rgba[i * 4 + 2] = plte[idx * 3 + 2] ?? 0;
      rgba[i * 4 + 3] = trns && idx < trns.length ? trns[idx] : 255;
    }
  }
  return { width, height, rgba };
}

function readNpakEntry(npakBuf, index) {
  if (npakBuf.toString('ascii', 0, 4) !== 'NPAK') {
    throw new Error('Invalid NPAK magic');
  }
  const count = npakBuf.readUInt32LE(8);
  if (index < 0 || index >= count) {
    throw new Error(`NPAK index ${index} out of range (${count})`);
  }
  const dirOff = 16 + index * 12;
  const off = npakBuf.readUInt32LE(dirOff);
  const sz = npakBuf.readUInt32LE(dirOff + 4);
  return npakBuf.subarray(off, off + sz);
}

// Smooth bilinear sample (premultiplied alpha to avoid dark fringes)
function sampleBilinear(img, fx, fy) {
  const x0 = Math.max(0, Math.min(img.width - 1, Math.floor(fx)));
  const y0 = Math.max(0, Math.min(img.height - 1, Math.floor(fy)));
  const x1 = Math.min(img.width - 1, x0 + 1);
  const y1 = Math.min(img.height - 1, y0 + 1);
  const tx = Math.max(0, Math.min(1, fx - x0));
  const ty = Math.max(0, Math.min(1, fy - y0));

  const px = (x, y) => {
    const i = (y * img.width + x) * 4;
    const a = img.rgba[i + 3] / 255;
    return [img.rgba[i] * a, img.rgba[i + 1] * a, img.rgba[i + 2] * a, a];
  };

  const p00 = px(x0, y0);
  const p10 = px(x1, y0);
  const p01 = px(x0, y1);
  const p11 = px(x1, y1);

  const out = [0, 0, 0, 0];
  for (let c = 0; c < 4; c++) {
    const top = p00[c] * (1 - tx) + p10[c] * tx;
    const bot = p01[c] * (1 - tx) + p11[c] * tx;
    out[c] = top * (1 - ty) + bot * ty;
  }
  if (out[3] > 0.0001) {
    return [out[0] / out[3], out[1] / out[3], out[2] / out[3], out[3]];
  }
  return [0, 0, 0, 0];
}

function blendPixel(dst, idx, r, g, b, a) {
  const sa = Math.max(0, Math.min(1, a));
  if (sa <= 0.0001) return;
  const da = dst[idx + 3] / 255;
  const outA = sa + da * (1 - sa);
  if (outA <= 0.0001) return;
  dst[idx] = Math.round(Math.max(0, Math.min(255, (r * sa + dst[idx] * da * (1 - sa)) / outA)));
  dst[idx + 1] = Math.round(Math.max(0, Math.min(255, (g * sa + dst[idx + 1] * da * (1 - sa)) / outA)));
  dst[idx + 2] = Math.round(Math.max(0, Math.min(255, (b * sa + dst[idx + 2] * da * (1 - sa)) / outA)));
  dst[idx + 3] = Math.round(Math.max(0, Math.min(255, outA * 255)));
}

function blitScaled(dst, dstSize, src, dx, dy, dw, dh, opacity = 1) {
  const xStart = Math.max(0, Math.floor(dx));
  const yStart = Math.max(0, Math.floor(dy));
  const xEnd = Math.min(dstSize, Math.ceil(dx + dw));
  const yEnd = Math.min(dstSize, Math.ceil(dy + dh));
  for (let y = yStart; y < yEnd; y++) {
    const fy = ((y + 0.5 - dy) / dh) * src.height - 0.5;
    for (let x = xStart; x < xEnd; x++) {
      const fx = ((x + 0.5 - dx) / dw) * src.width - 0.5;
      const [r, g, b, a] = sampleBilinear(src, fx, fy);
      if (a > 0.002) {
        blendPixel(dst, (y * dstSize + x) * 4, r, g, b, a * opacity);
      }
    }
  }
}

// Create a luminous cerulean-white tinted version of CerimWhispersMapIcon.png
// (keeps its crisp inner spiral and soft dark halo shadow for depth)
function makeTintedWhisperSprite(src) {
  const out = new Uint8Array(src.width * src.height * 4);
  for (let i = 0; i < src.width * src.height; i++) {
    const o = i * 4;
    const r = src.rgba[o];
    const g = src.rgba[o + 1];
    const b = src.rgba[o + 2];
    const a = src.rgba[o + 3];
    if (a === 0) continue;
    const lum = (0.299 * r + 0.587 * g + 0.114 * b) / 255;
    // Bright pixels -> icy celestial white-blue (#EDF9FF); dark halo pixels -> deep navy shadow (#07131E)
    const bright = Math.pow(lum, 0.85);
    out[o] = Math.round(7 + (238 - 7) * bright);
    out[o + 1] = Math.round(19 + (248 - 19) * bright);
    out[o + 2] = Math.round(30 + (255 - 30) * bright);
    out[o + 3] = a;
  }
  return { width: src.width, height: src.height, rgba: out };
}

// Pure white alpha-only silhouette for Android 13+ Material You <monochrome> icon
function makeMonochromeWhisperSprite(src) {
  const out = new Uint8Array(src.width * src.height * 4);
  for (let i = 0; i < src.width * src.height; i++) {
    const o = i * 4;
    const r = src.rgba[o];
    const g = src.rgba[o + 1];
    const b = src.rgba[o + 2];
    const a = src.rgba[o + 3];
    if (a === 0) continue;
    const lum = (0.299 * r + 0.587 * g + 0.114 * b) / 255;
    // Extract the bright spiral stroke only (strip the black outer drop shadow)
    const stroke = Math.max(0, Math.min(1, (lum - 0.35) / 0.5));
    const finalA = Math.round(a * stroke);
    if (finalA > 0) {
      out[o] = 255;
      out[o + 1] = 255;
      out[o + 2] = 255;
      out[o + 3] = finalA;
    }
  }
  return { width: src.width, height: src.height, rgba: out };
}

function renderWhisperBackgroundLayer(size, backdropImg) {
  const out = new Uint8Array(size * size * 4);
  const cx = size / 2;
  const cy = size / 2;

  // Deep obsidian (#100E0C) with rich Cerim Whisper cerulean-blue radial aura (#1B5E94 / #3BA8E8)
  for (let y = 0; y < size; y++) {
    for (let x = 0; x < size; x++) {
      const nx = (x + 0.5 - cx) / cx;
      const ny = (y + 0.5 - cy) / cy;
      const dist = Math.sqrt(nx * nx + ny * ny);
      const wideGlow = Math.pow(Math.max(0, 1 - dist * 0.85), 1.9);
      const coreGlow = Math.pow(Math.max(0, 1 - dist * 1.15), 2.8);
      const i = (y * size + x) * 4;
      out[i] = Math.round(Math.min(255, 0x0e + wideGlow * 22 + coreGlow * 38));
      out[i + 1] = Math.round(Math.min(255, 0x10 + wideGlow * 66 + coreGlow * 92));
      out[i + 2] = Math.round(Math.min(255, 0x14 + wideGlow * 116 + coreGlow * 130));
      out[i + 3] = 255;
    }
  }

  // Subtle dark painterly Cerim texture overlay
  const padBg = size * 0.02;
  blitScaled(out, size, backdropImg, padBg, padBg, size - padBg * 2, size - padBg * 2, 0.24);
  return out;
}

// Soft cerulean glow ring behind the Whisper spiral
function addWhisperCoreBloom(dst, size, strength = 1.0, radiusScale = 0.44) {
  const cx = size / 2;
  const cy = size / 2;
  for (let y = 0; y < size; y++) {
    for (let x = 0; x < size; x++) {
      const nx = (x + 0.5 - cx) / (size * radiusScale);
      const ny = (y + 0.5 - cy) / (size * radiusScale);
      const d = Math.sqrt(nx * nx + ny * ny);
      if (d >= 1.2) continue;
      // Soft glowing ring peeking under the spiral arms
      const ring = Math.exp(-Math.pow((d - 0.62) / 0.28, 2)) * 0.34 * strength;
      const core = Math.exp(-Math.pow(d / 0.55, 2)) * 0.16 * strength;
      const a = Math.min(0.65, ring + core);
      if (a > 0.002) {
        blendPixel(dst, (y * size + x) * 4, 0x5c, 0xc8, 0xff, a);
      }
    }
  }
}

function applyShapeMaskAndBorder(out, size, shape /* 'square' | 'rounded' | 'circle' */) {
  if (shape === 'square') {
    const outerT = Math.max(2, Math.round(size * 0.022));
    const innerGap = outerT + Math.max(2, Math.round(size * 0.018));
    const innerT = Math.max(1, Math.round(size * 0.008));
    for (let y = 0; y < size; y++) {
      for (let x = 0; x < size; x++) {
        const dEdge = Math.min(x, y, size - 1 - x, size - 1 - y);
        const i = (y * size + x) * 4;
        if (dEdge < outerT) {
          blendPixel(out, i, 0xde, 0xbe, 0x78, 0.96);
        } else if (dEdge >= innerGap && dEdge < innerGap + innerT) {
          blendPixel(out, i, 0x96, 0x7a, 0x48, 0.78);
        }
      }
    }
    return out;
  }

  const half = size / 2;
  const radius = shape === 'circle' ? half - 0.5 : Math.max(2.5, size * 0.19);
  const rx = half - radius;
  const ry = half - radius;
  const outerT = size <= 24 ? 1.2 : Math.max(1.5, size * 0.036);
  const innerGap = outerT + (size <= 32 ? 0 : Math.max(1.2, size * 0.026));
  const innerT = size <= 32 ? 0 : Math.max(1.0, size * 0.012);

  for (let y = 0; y < size; y++) {
    for (let x = 0; x < size; x++) {
      let outside;
      if (shape === 'circle') {
        const dx = x + 0.5 - half;
        const dy = y + 0.5 - half;
        outside = Math.sqrt(dx * dx + dy * dy) - radius;
      } else {
        const px = Math.abs(x + 0.5 - half);
        const py = Math.abs(y + 0.5 - half);
        const qx = Math.max(px - rx, 0);
        const qy = Math.max(py - ry, 0);
        outside = Math.sqrt(qx * qx + qy * qy) + Math.min(Math.max(px - rx, py - ry), 0) - radius;
      }
      const coverage = Math.max(0, Math.min(1, 0.5 - outside));
      const i = (y * size + x) * 4;
      if (coverage <= 0.001) {
        out[i] = 0;
        out[i + 1] = 0;
        out[i + 2] = 0;
        out[i + 3] = 0;
        continue;
      }
      const dIn = -outside;
      if (dIn <= outerT) {
        const edgeFade = Math.max(0, Math.min(1, outerT - dIn + 0.5));
        blendPixel(out, i, 0xde, 0xbe, 0x78, 0.98 * edgeFade);
      } else if (innerT > 0 && dIn >= innerGap && dIn <= innerGap + innerT) {
        blendPixel(out, i, 0x96, 0x7a, 0x48, 0.78);
      }
      out[i + 3] = Math.round(out[i + 3] * coverage);
    }
  }
  return out;
}

function composePainterlyIconRgba(size, backdropImg, ringImg, emblemImg, isWhisper, shape = 'square') {
  const out = renderWhisperBackgroundLayer(size, backdropImg);

  if (isWhisper) {
    addWhisperCoreBloom(out, size, 1.0, 0.44);
    // Subtle antique gold ring subtly framing the spiral
    const ringSz = shape === 'rounded' || shape === 'circle' ? size * 0.80 : size * 0.78;
    blitScaled(out, size, ringImg, (size - ringSz) / 2, (size - ringSz) / 2, ringSz, ringSz, 0.34);

    // Centered Cerim Whisper spiral
    const wSize = shape === 'rounded' || shape === 'circle' ? size * 0.70 : size * 0.68;
    blitScaled(out, size, emblemImg, (size - wSize) / 2, (size - wSize) / 2, wSize, wSize, 1.0);
  } else {
    const ringSz = shape === 'rounded' || shape === 'circle' ? size * 0.80 : size * 0.78;
    blitScaled(out, size, ringImg, (size - ringSz) / 2, (size - ringSz) / 2, ringSz, ringSz, 0.90);
    const crestH = shape === 'rounded' || shape === 'circle' ? size * 0.62 : size * 0.56;
    const crestW = crestH * (emblemImg.width / emblemImg.height);
    blitScaled(out, size, emblemImg, (size - crestW) / 2, (size - crestH) / 2, crestW, crestH, 1.0);
  }

  return applyShapeMaskAndBorder(out, size, shape);
}

function composePainterlyIcon(size, backdropImg, ringImg, emblemImg, isWhisper) {
  return encodePngRgba(size, size, composePainterlyIconRgba(size, backdropImg, ringImg, emblemImg, isWhisper, 'square'));
}

function encodeIcoDibFrame(size, rgba) {
  const headerSize = 40;
  const xorRowBytes = size * 4;
  const xorSize = xorRowBytes * size;
  const andRowBytes = Math.ceil(size / 32) * 4;
  const andSize = andRowBytes * size;
  const buf = Buffer.alloc(headerSize + xorSize + andSize);

  // BITMAPINFOHEADER
  buf.writeUInt32LE(40, 0);          // biSize
  buf.writeInt32LE(size, 4);         // biWidth
  buf.writeInt32LE(size * 2, 8);     // biHeight (XOR + AND)
  buf.writeUInt16LE(1, 12);          // biPlanes
  buf.writeUInt16LE(32, 14);         // biBitCount
  buf.writeUInt32LE(0, 16);          // biCompression (BI_RGB)
  buf.writeUInt32LE(xorSize + andSize, 20); // biSizeImage

  // Bottom-up BGRA XOR bitmap + 1bpp AND mask
  const andBase = headerSize + xorSize;
  for (let y = 0; y < size; y++) {
    const srcY = size - 1 - y;
    const dstRow = headerSize + y * xorRowBytes;
    const andRow = andBase + y * andRowBytes;
    for (let x = 0; x < size; x++) {
      const si = (srcY * size + x) * 4;
      const di = dstRow + x * 4;
      const a = rgba[si + 3];
      buf[di] = rgba[si + 2];     // B
      buf[di + 1] = rgba[si + 1]; // G
      buf[di + 2] = rgba[si];     // R
      buf[di + 3] = a;            // A
      if (a < 16) {
        buf[andRow + (x >> 3)] |= (0x80 >> (x & 7));
      }
    }
  }
  return buf;
}

function buildWindowsIco(backdropImg, ringImg, emblemImg, isWhisper) {
  const specs = [
    { size: 16, png: false },
    { size: 24, png: false },
    { size: 32, png: false },
    { size: 48, png: false },
    { size: 64, png: true },
    { size: 128, png: true },
    { size: 256, png: true },
  ];
  const frames = specs.map((spec) => {
    const rgba = composePainterlyIconRgba(spec.size, backdropImg, ringImg, emblemImg, isWhisper, 'rounded');
    const data = spec.png ? encodePngRgba(spec.size, spec.size, rgba) : encodeIcoDibFrame(spec.size, rgba);
    return { size: spec.size, data };
  });

  const headerSize = 6;
  const entrySize = 16;
  let offset = headerSize + frames.length * entrySize;
  const totalSize = offset + frames.reduce((acc, f) => acc + f.data.length, 0);
  const out = Buffer.alloc(totalSize);

  out.writeUInt16LE(0, 0);             // reserved
  out.writeUInt16LE(1, 2);             // type = 1 (icon)
  out.writeUInt16LE(frames.length, 4); // count

  for (let i = 0; i < frames.length; i++) {
    const f = frames[i];
    const eo = headerSize + i * entrySize;
    out.writeUInt8(f.size >= 256 ? 0 : f.size, eo);
    out.writeUInt8(f.size >= 256 ? 0 : f.size, eo + 1);
    out.writeUInt8(0, eo + 2);  // palette count
    out.writeUInt8(0, eo + 3);  // reserved
    out.writeUInt16LE(1, eo + 4);  // planes
    out.writeUInt16LE(32, eo + 6); // bpp
    out.writeUInt32LE(f.data.length, eo + 8);
    out.writeUInt32LE(offset, eo + 12);
    f.data.copy(out, offset);
    offset += f.data.length;
  }
  return { buffer: out, count: frames.length };
}

function generateAndroidAdaptiveIcons(backdropImg, ringImg, rawWhisperImg, tintedEmblemImg, isWhisper) {
  if (!fs.existsSync(ANDROID_RES_DIR)) return;

  const drawableDir = path.join(ANDROID_RES_DIR, 'drawable-nodpi');
  fs.mkdirSync(drawableDir, { recursive: true });

  // Adaptive icon layers (108dp = 432px @ xxxhdpi; inner safe zone = 66dp = 264px -> ~61%)
  const adSize = 432;

  // 1. Background layer (full-bleed obsidian + Cerim backdrop + Whisper cerulean aura, no outer border)
  const bgRgba = renderWhisperBackgroundLayer(adSize, backdropImg);
  if (isWhisper) {
    addWhisperCoreBloom(bgRgba, adSize, 0.85, 0.34);
  }
  const bgPng = encodePngRgba(adSize, adSize, bgRgba);
  fs.writeFileSync(path.join(drawableDir, 'ic_launcher_background.png'), bgPng);

  // 2. Foreground layer (transparent, strictly inside 66dp/108dp safe zone)
  const fgRgba = new Uint8Array(adSize * adSize * 4);
  if (isWhisper) {
    const ringSz = adSize * 0.56; // 242px (< 264px safe circle)
    blitScaled(fgRgba, adSize, ringImg, (adSize - ringSz) / 2, (adSize - ringSz) / 2, ringSz, ringSz, 0.42);
    const wSize = adSize * 0.52; // 225px (< 264px safe circle)
    blitScaled(fgRgba, adSize, tintedEmblemImg, (adSize - wSize) / 2, (adSize - wSize) / 2, wSize, wSize, 1.0);
  } else {
    const ringSz = adSize * 0.56;
    blitScaled(fgRgba, adSize, ringImg, (adSize - ringSz) / 2, (adSize - ringSz) / 2, ringSz, ringSz, 0.85);
    const h = adSize * 0.42;
    const w = h * (tintedEmblemImg.width / tintedEmblemImg.height);
    blitScaled(fgRgba, adSize, tintedEmblemImg, (adSize - w) / 2, (adSize - h) / 2, w, h, 1.0);
  }
  const fgPng = encodePngRgba(adSize, adSize, fgRgba);
  fs.writeFileSync(path.join(drawableDir, 'ic_launcher_foreground.png'), fgPng);

  // 3. Monochrome layer for Android 13–17 Material You themed icons
  const monoSrc = isWhisper ? makeMonochromeWhisperSprite(rawWhisperImg) : tintedEmblemImg;
  const monoRgba = new Uint8Array(adSize * adSize * 4);
  const mSize = adSize * 0.52;
  blitScaled(monoRgba, adSize, monoSrc, (adSize - mSize) / 2, (adSize - mSize) / 2, mSize, mSize, 1.0);
  const monoPng = encodePngRgba(adSize, adSize, monoRgba);
  fs.writeFileSync(path.join(drawableDir, 'ic_launcher_monochrome.png'), monoPng);

  console.log(
    `[pack_web] Generated Android adaptive layers (432x432): bg=${bgPng.length}B, fg=${fgPng.length}B, mono=${monoPng.length}B`
  );

  // 4. Legacy mipmap-{mdpi..xxxhdpi} icons (regular rounded-square & round)
  const densities = [
    ['mipmap-mdpi', 48],
    ['mipmap-hdpi', 72],
    ['mipmap-xhdpi', 96],
    ['mipmap-xxhdpi', 144],
    ['mipmap-xxxhdpi', 192],
  ];
  for (const [folder, sz] of densities) {
    const outDir = path.join(ANDROID_RES_DIR, folder);
    fs.mkdirSync(outDir, { recursive: true });
    const sqPng = encodePngRgba(
      sz, sz, composePainterlyIconRgba(sz, backdropImg, ringImg, tintedEmblemImg, isWhisper, 'rounded')
    );
    const rdPng = encodePngRgba(
      sz, sz, composePainterlyIconRgba(sz, backdropImg, ringImg, tintedEmblemImg, isWhisper, 'circle')
    );
    fs.writeFileSync(path.join(outDir, 'ic_launcher.png'), sqPng);
    fs.writeFileSync(path.join(outDir, 'ic_launcher_round.png'), rdPng);
  }
  console.log('[pack_web] Generated Android legacy mipmaps (mdpi..xxxhdpi regular & round)');
}

function generateIcons() {
  if (!fs.existsSync(NPAK_PATH)) {
    throw new Error(`src/nrfw_assets.pak not found at ${NPAK_PATH}`);
  }
  const npak = fs.readFileSync(NPAK_PATH);
  const backdropImg = decodePngRgba(readNpakEntry(npak, SPRITE_PANEL_BACKDROP_SQ));
  const ringImg = decodePngRgba(readNpakEntry(npak, SPRITE_TAB_SELECTION_RING));
  const isWhisper = fs.existsSync(WHISPER_ICON_PATH);
  const rawWhisperImg = isWhisper ? decodePngRgba(fs.readFileSync(WHISPER_ICON_PATH)) : null;
  const emblemImg = isWhisper
    ? makeTintedWhisperSprite(rawWhisperImg)
    : decodePngRgba(readNpakEntry(npak, SPRITE_ICON_ICHOR));

  console.log(`[pack_web] Icon emblem source: ${isWhisper ? 'src/whisper_icon.png (Cerim Whisper)' : 'NPAK IconIchor fallback'}`);

  fs.mkdirSync(ICONS_DIR, { recursive: true });
  const targets = [
    ['icon-192.png', 192],
    ['icon-512.png', 512],
    ['apple-touch-icon.png', 180],
  ];
  for (const [name, size] of targets) {
    const png = composePainterlyIcon(size, backdropImg, ringImg, emblemImg, isWhisper);
    const outPath = path.join(ICONS_DIR, name);
    fs.writeFileSync(outPath, png);
    console.log(`[pack_web] Generated ${path.relative(REPO_ROOT, outPath)} (${size}x${size}, ${png.length} B)`);
  }

  const ico = buildWindowsIco(backdropImg, ringImg, emblemImg, isWhisper);
  fs.writeFileSync(OUT_ICO, ico.buffer);
  console.log(`[pack_web] Generated ${path.relative(REPO_ROOT, OUT_ICO)} (${ico.count} frames: 16..256, ${ico.buffer.length} B)`);

  generateAndroidAdaptiveIcons(backdropImg, ringImg, rawWhisperImg, emblemImg, isWhisper);
}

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
    case '.mp3':
      return 9;
    case '.wav':
      return 10;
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
      if (rel === 'shared/sfx/manifest.json') continue;
      out.push({ rel, full });
    }
  }
  return out;
}

function hasRequiredIcons() {
  const required = [
    path.join(ICONS_DIR, 'icon-192.png'),
    path.join(ICONS_DIR, 'icon-512.png'),
    path.join(ICONS_DIR, 'apple-touch-icon.png'),
    OUT_ICO,
  ];
  return required.every((p) => fs.existsSync(p));
}

function isWebPakUpToDate(files, checkIconSources) {
  if (!fs.existsSync(OUT_PAK)) return false;
  let pakStat;
  try {
    pakStat = fs.statSync(OUT_PAK);
    if (pakStat.size < 16) return false;
    const fd = fs.openSync(OUT_PAK, 'r');
    const hdr = Buffer.allocUnsafe(16);
    try {
      if (fs.readSync(fd, hdr, 0, 16, 0) !== 16) return false;
    } finally {
      fs.closeSync(fd);
    }
    if (hdr.toString('ascii', 0, 4) !== 'WPAK') return false;
    if (hdr.readUInt32LE(4) !== 1) return false;
    if (hdr.readUInt32LE(8) !== files.length) return false;
  } catch {
    return false;
  }

  const pakMtime = pakStat.mtimeMs;
  for (const f of files) {
    if (fs.statSync(f.full).mtimeMs > pakMtime) return false;
  }
  if (fs.statSync(__filename).mtimeMs > pakMtime) return false;
  if (checkIconSources) {
    for (const src of [WHISPER_ICON_PATH, NPAK_PATH]) {
      if (fs.existsSync(src) && fs.statSync(src).mtimeMs > pakMtime) return false;
    }
  }
  return true;
}

function packWeb() {
  const args = process.argv.slice(2);
  const skipIcons = args.includes('--skip-icons');
  const ifStale = args.includes('--if-stale');

  if (!fs.existsSync(WEB_DIR)) {
    throw new Error(`web/ directory not found at ${WEB_DIR}`);
  }

  const shouldGenerateIcons = !skipIcons || !hasRequiredIcons();
  const files = collectFiles(WEB_DIR, WEB_DIR);
  files.sort((a, b) => (a.rel < b.rel ? -1 : a.rel > b.rel ? 1 : 0));

  if (files.length === 0) {
    throw new Error('No files found under web/ to pack');
  }

  if (ifStale && isWebPakUpToDate(files, shouldGenerateIcons)) {
    console.log(`[pack_web] Up to date: ${OUT_PAK} (${files.length} files)`);
    return;
  }

  if (shouldGenerateIcons) {
    generateIcons();
    // Re-collect in case icon generation created or updated files under web/icons/.
    files.length = 0;
    files.push(...collectFiles(WEB_DIR, WEB_DIR));
    files.sort((a, b) => (a.rel < b.rel ? -1 : a.rel > b.rel ? 1 : 0));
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
