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

import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const REPO_ROOT = path.resolve(__dirname, '..');

const FILES = {
  updaterApi: path.join(REPO_ROOT, 'src', 'updater_api.hpp'),
  appRc: path.join(REPO_ROOT, 'src', 'app.rc'),
  gradleKts: path.join(REPO_ROOT, 'android', 'app', 'build.gradle.kts'),
  stringsXml: path.join(REPO_ROOT, 'android', 'app', 'src', 'main', 'res', 'values', 'strings.xml'),
  webVersion: path.join(REPO_ROOT, 'web', 'shared', 'version.js'),
};

const SEMVER_RE = /^(\d+)\.(\d+)\.(\d+)(?:-([0-9A-Za-z.-]+))?$/;

function parseSemVer(input) {
  const m = String(input || '').trim().match(SEMVER_RE);
  if (!m) {
    throw new Error(`Invalid SemVer "${input}". Expected X.Y.Z or X.Y.Z-prerelease (e.g. 0.4.0-dev, 0.3.10, 0.4.0-beta.1).`);
  }
  const major = Number(m[1]);
  const minor = Number(m[2]);
  const patch = Number(m[3]);
  const prerelease = m[4] || '';
  return { raw: m[0], major, minor, patch, prerelease };
}

function computeVersionCode(v) {
  const base = v.major * 100000 + v.minor * 1000 + v.patch * 10;
  if (!v.prerelease) {
    return base + 9;
  }
  const numMatch = v.prerelease.match(/\.(\d+)$/);
  if (numMatch) {
    const n = Number(numMatch[1]);
    return base + Math.min(8, Math.max(1, n));
  }
  return base;
}

function readUtf8(filePath) {
  const text = fs.readFileSync(filePath, 'utf8');
  return text.startsWith('\uFEFF') ? text.slice(1) : text;
}

function writeUtf8(filePath, text) {
  fs.writeFileSync(filePath, text, 'utf8');
}

function readCurrentVersions() {
  const apiText = readUtf8(FILES.updaterApi);
  const rcText = readUtf8(FILES.appRc);
  const gradleText = readUtf8(FILES.gradleKts);
  const xmlText = readUtf8(FILES.stringsXml);
  const webVerText = readUtf8(FILES.webVersion);

  const apiVer = apiText.match(/inline constexpr const wchar_t\*\s+kTrainerVersion\s*=\s*L"([^"]+)";/)?.[1] ?? null;
  const rcFileVer = rcText.match(/VALUE\s+"FileVersion",\s*"([^"]+)"/)?.[1] ?? null;
  const rcProdVer = rcText.match(/VALUE\s+"ProductVersion",\s*"([^"]+)"/)?.[1] ?? null;
  const rcOrigName = rcText.match(/VALUE\s+"OriginalFilename",\s*"NRFW_OpenBeta_Trainer_v([^"]+)\.exe"/)?.[1] ?? null;
  const rcBinFile = rcText.match(/FILEVERSION\s+(\d+,\d+,\d+,\d+)/)?.[1] ?? null;
  const rcBinProd = rcText.match(/PRODUCTVERSION\s+(\d+,\d+,\d+,\d+)/)?.[1] ?? null;
  const gradleVer = gradleText.match(/versionName\s*=\s*"([^"]+)"/)?.[1] ?? null;
  const gradleCode = gradleText.match(/versionCode\s*=\s*(\d+)/)?.[1] ?? null;
  const xmlBadge = xmlText.match(/<string\s+name="version_badge">v([^<]+)<\/string>/)?.[1] ?? null;
  const webVer = webVerText.match(/export const CLIENT_VERSION = '([^']+)';/)?.[1] ?? null;

  return {
    apiVer,
    rcFileVer,
    rcProdVer,
    rcOrigName,
    rcBinFile,
    rcBinProd,
    gradleVer,
    gradleCode,
    xmlBadge,
    webVer,
  };
}

function checkVersions() {
  const cur = readCurrentVersions();
  const labels = [
    ['src/updater_api.hpp kTrainerVersion', cur.apiVer],
    ['src/app.rc FileVersion', cur.rcFileVer],
    ['src/app.rc ProductVersion', cur.rcProdVer],
    ['src/app.rc OriginalFilename', cur.rcOrigName],
    ['android/app/build.gradle.kts versionName', cur.gradleVer],
    ['android/.../strings.xml version_badge', cur.xmlBadge],
    ['web/shared/version.js CLIENT_VERSION', cur.webVer],
  ];
  const expected = cur.apiVer;
  let ok = Boolean(expected);
  for (const [label, val] of labels) {
    if (!val || val !== expected) {
      console.error(`MISMATCH: ${label} = ${val ?? '(missing)'} (expected ${expected ?? '(missing)'})`);
      ok = false;
    }
  }
  if (ok) {
    const v = parseSemVer(expected);
    const binExpected = `${v.major},${v.minor},${v.patch},0`;
    if (cur.rcBinFile !== binExpected || cur.rcBinProd !== binExpected) {
      console.error(`MISMATCH: src/app.rc binary version = ${cur.rcBinFile}/${cur.rcBinProd} (expected ${binExpected})`);
      ok = false;
    }
  }
  if (!ok) {
    process.exit(1);
  }
  console.log(`OK: all versioned files match ${expected} (Android versionCode=${cur.gradleCode})`);
}

function replaceExactlyOnce(text, regex, replacement, label) {
  const matches = text.match(new RegExp(regex.source, regex.flags.includes('g') ? regex.flags : regex.flags + 'g'));
  if (!matches || matches.length !== 1) {
    throw new Error(`Expected exactly 1 match for ${label}, found ${matches ? matches.length : 0}`);
  }
  return text.replace(regex, replacement);
}

function usage() {
  console.error('Usage:');
  console.error('  node scripts/bump_version.mjs <semver> [--code <int>]');
  console.error('  node scripts/bump_version.mjs --check');
  process.exit(2);
}

const args = process.argv.slice(2);
if (args.length === 0) usage();

if (args.length === 1 && args[0] === '--check') {
  checkVersions();
  process.exit(0);
}

let targetArg = '';
let codeOverride = null;
for (let i = 0; i < args.length; i++) {
  if (args[i] === '--code') {
    if (i + 1 >= args.length) usage();
    const n = Number(args[++i]);
    if (!Number.isInteger(n) || n <= 0) {
      throw new Error(`Invalid --code value "${args[i]}". Expected positive integer.`);
    }
    codeOverride = n;
  } else if (args[i].startsWith('-')) {
    usage();
  } else if (!targetArg) {
    targetArg = args[i];
  } else {
    usage();
  }
}

if (!targetArg) usage();
const ver = parseSemVer(targetArg);
const versionCode = codeOverride !== null ? codeOverride : computeVersionCode(ver);
const binVer = `${ver.major},${ver.minor},${ver.patch},0`;

// 1. src/updater_api.hpp
{
  let text = readUtf8(FILES.updaterApi);
  text = replaceExactlyOnce(
    text,
    /(inline constexpr const wchar_t\*\s+kTrainerVersion\s*=\s*L")[^"]+(";)/,
    `$1${ver.raw}$2`,
    'src/updater_api.hpp kTrainerVersion',
  );
  writeUtf8(FILES.updaterApi, text);
}

// 2. src/app.rc
{
  let text = readUtf8(FILES.appRc);
  text = replaceExactlyOnce(text, /^(FILEVERSION\s+)\d+,\d+,\d+,\d+/m, `$1${binVer}`, 'src/app.rc FILEVERSION');
  text = replaceExactlyOnce(text, /^(PRODUCTVERSION\s+)\d+,\d+,\d+,\d+/m, `$1${binVer}`, 'src/app.rc PRODUCTVERSION');
  text = replaceExactlyOnce(text, /(VALUE\s+"FileVersion",\s*")[^"]+(")/, `$1${ver.raw}$2`, 'src/app.rc FileVersion');
  text = replaceExactlyOnce(
    text,
    /(VALUE\s+"OriginalFilename",\s*"NRFW_OpenBeta_Trainer_v)[^"]+(\.exe")/,
    `$1${ver.raw}$2`,
    'src/app.rc OriginalFilename',
  );
  text = replaceExactlyOnce(text, /(VALUE\s+"ProductVersion",\s*")[^"]+(")/, `$1${ver.raw}$2`, 'src/app.rc ProductVersion');
  writeUtf8(FILES.appRc, text);
}

// 3. android/app/build.gradle.kts
{
  let text = readUtf8(FILES.gradleKts);
  text = replaceExactlyOnce(text, /(versionCode\s*=\s*)\d+/, `$1${versionCode}`, 'android/app/build.gradle.kts versionCode');
  text = replaceExactlyOnce(text, /(versionName\s*=\s*")[^"]+(")/, `$1${ver.raw}$2`, 'android/app/build.gradle.kts versionName');
  writeUtf8(FILES.gradleKts, text);
}

// 4. android/app/src/main/res/values/strings.xml
{
  let text = readUtf8(FILES.stringsXml);
  text = replaceExactlyOnce(
    text,
    /(<string\s+name="version_badge">)v[^<]+(<\/string>)/,
    `$1v${ver.raw}$2`,
    'android strings.xml version_badge',
  );
  writeUtf8(FILES.stringsXml, text);
}

// 5. web/shared/version.js
{
  let text = readUtf8(FILES.webVersion);
  text = replaceExactlyOnce(
    text,
    /(export const CLIENT_VERSION = ')[^']+(';)/,
    `$1${ver.raw}$2`,
    'web/shared/version.js CLIENT_VERSION',
  );
  writeUtf8(FILES.webVersion, text);
}

console.log(`Updated version to ${ver.raw} (binary=${binVer}, Android versionCode=${versionCode}):`);
console.log('  - src/updater_api.hpp');
console.log('  - src/app.rc');
console.log('  - android/app/build.gradle.kts');
console.log('  - android/app/src/main/res/values/strings.xml');
console.log('  - web/shared/version.js');
