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

export const CLIENT_VERSION = '0.4.0-dev';

const SEMVER_RE = /^(\d+)\.(\d+)\.(\d+)(?:\.(\d+))?(?:-([0-9A-Za-z.-]+))?$/;
const DIGITS_RE = /^\d+$/;

export function normalizeVersion(raw) {
  if (raw === undefined || raw === null) return '';
  let s = String(raw).trim();
  if (!s) return '';
  if (s[0] === 'v' || s[0] === 'V') s = s.slice(1).trim();
  const plusIdx = s.indexOf('+');
  if (plusIdx >= 0) s = s.slice(0, plusIdx).trim();
  return s;
}

export function parseSemVer(raw) {
  const norm = normalizeVersion(raw);
  if (!norm) return null;
  const m = norm.match(SEMVER_RE);
  if (!m) return null;
  return {
    raw: norm,
    major: Number(m[1]),
    minor: Number(m[2]),
    patch: Number(m[3]),
    build: m[4] !== undefined ? Number(m[4]) : 0,
    prerelease: m[5] || '',
  };
}

export function compareSemVer(a, b) {
  const pa = parseSemVer(a);
  const pb = parseSemVer(b);
  if (!pa || !pb) return null;

  const numsA = [pa.major, pa.minor, pa.patch, pa.build];
  const numsB = [pb.major, pb.minor, pb.patch, pb.build];
  for (let i = 0; i < 4; i++) {
    if (numsA[i] !== numsB[i]) return numsA[i] < numsB[i] ? -1 : 1;
  }

  if (!pa.prerelease && !pb.prerelease) return 0;
  if (!pa.prerelease) return 1;
  if (!pb.prerelease) return -1;

  const tokA = pa.prerelease.split('.');
  const tokB = pb.prerelease.split('.');
  const len = Math.min(tokA.length, tokB.length);
  for (let i = 0; i < len; i++) {
    const ta = tokA[i];
    const tb = tokB[i];
    if (ta === tb) continue;
    const isNumA = DIGITS_RE.test(ta);
    const isNumB = DIGITS_RE.test(tb);
    if (isNumA && isNumB) {
      const na = Number(ta);
      const nb = Number(tb);
      if (na !== nb) return na < nb ? -1 : 1;
    } else if (isNumA !== isNumB) {
      return isNumA ? -1 : 1;
    } else {
      return ta < tb ? -1 : 1;
    }
  }
  if (tokA.length !== tokB.length) return tokA.length < tokB.length ? -1 : 1;
  return 0;
}

export function evaluateVersionCompatibility(mobileRaw, trainerRaw) {
  const mobileVersion = normalizeVersion(mobileRaw);
  const trainerVersion = normalizeVersion(trainerRaw);
  const mp = parseSemVer(mobileVersion);
  const tp = parseSemVer(trainerVersion);

  if (mp && tp && mobileVersion.toLowerCase() === trainerVersion.toLowerCase()) {
    return {
      compatible: true,
      mobileVersion,
      trainerVersion,
      outdatedSide: 'none',
      targetVersion: trainerVersion,
    };
  }

  let outdatedSide = 'unknown';
  let targetVersion = trainerVersion || mobileVersion;

  if (!trainerVersion && mobileVersion) {
    outdatedSide = 'trainer';
    targetVersion = mobileVersion;
  } else if (!mobileVersion && trainerVersion) {
    outdatedSide = 'mobile';
    targetVersion = trainerVersion;
  } else {
    const cmp = compareSemVer(mobileVersion, trainerVersion);
    if (cmp !== null && cmp < 0) {
      outdatedSide = 'mobile';
      targetVersion = trainerVersion;
    } else if (cmp !== null && cmp > 0) {
      outdatedSide = 'trainer';
      targetVersion = mobileVersion;
    }
  }

  return {
    compatible: false,
    mobileVersion,
    trainerVersion,
    outdatedSide,
    targetVersion,
  };
}

export function formatVersionBadge(raw) {
  const n = normalizeVersion(raw);
  return n ? `v${n}` : '--';
}
