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
import path from 'node:path';
import readline from 'node:readline';

export const hasCjk = (s) => /[\u4e00-\u9fff]/.test(s || '');

export function isPlaceholderZh(s) {
  return !s || s === '暂无描述' || s === '暂无名称';
}

export function stripRichText(str, keepPlaceholders = false) {
  if (!str) return '';
  let out = String(str)
    .replace(/<[^>]+>/g, '')
    .replace(/\[[^\]]+\]/g, '')
    .replace(/\\n/g, ' ')
    .replace(/\r?\n/g, ' ');
  if (!keepPlaceholders) {
    out = out.replace(/\{[^}]+\}/g, 'X');
  }
  return out.replace(/\s+/g, ' ').trim();
}

/**
 * Resolves the latest `nrfw_zh/kb/patches/open_beta` directory via CLI flag,
 * environment variable, or walking up ancestor directories from `trainerRoot`.
 * Returns `null` if unavailable (caller should warn and fall back cleanly).
 */
export function resolveNrfwZhDir(trainerRoot) {
  const candidates = [];

  const cliIdx = process.argv.indexOf('--nrfw-zh-dir');
  if (cliIdx >= 0 && process.argv[cliIdx + 1]) {
    candidates.push(path.resolve(process.argv[cliIdx + 1]));
  }
  if (process.env.NRFW_ZH_DIR) {
    candidates.push(path.resolve(process.env.NRFW_ZH_DIR));
  }

  let dir = path.resolve(trainerRoot);
  for (let depth = 0; depth < 4; depth++) {
    const parent = path.dirname(dir);
    if (parent === dir) break;
    dir = parent;
    candidates.push(path.join(dir, 'nrfw_zh', 'kb', 'patches', 'open_beta'));
  }

  for (const candidate of candidates) {
    const hasPatch = fs.existsSync(path.join(candidate, 'output', 'runtime_patch.json'));
    const hasRaw = fs.existsSync(path.join(candidate, 'extracted', 'localized_messages_raw.jsonl'));
    if (hasPatch || hasRaw) {
      return candidate;
    }
  }
  return null;
}

function overlayByIdJson(jsonPath, byId, byIdLower, label) {
  if (!jsonPath || !fs.existsSync(jsonPath)) return 0;
  try {
    const raw = JSON.parse(fs.readFileSync(jsonPath, 'utf8'));
    const map = raw && typeof raw.by_id === 'object' ? raw.by_id : null;
    if (!map) return 0;
    let count = 0;
    for (const [id, rawZh] of Object.entries(map)) {
      if (!id || typeof rawZh !== 'string') continue;
      const zh = stripRichText(rawZh, false);
      const zhTpl = stripRichText(rawZh, true);
      if (!zh) continue;
      const kl = id.toLowerCase();
      const prev = byId.get(id) || byIdLower.get(kl);
      const entry = {
        zh,
        en: prev?.en || '',
        zhTpl,
        enTpl: prev?.enTpl || '',
        richZh: rawZh,
        richEn: prev?.richEn || '',
        fromPatch: true,
      };
      byId.set(id, entry);
      byIdLower.set(kl, entry);
      count++;
    }
    return count;
  } catch (err) {
    console.warn(`[nrfw_zh_loader] WARN: failed to load ${label} (${jsonPath}): ${err.message}`);
    return 0;
  }
}

/**
 * Loads `nrfw_zh` localization maps in authoritative override order:
 *   1. `extracted/localized_messages_raw.jsonl` (base BuildID 36880 raw EN+ZH)
 *   2. `output/runtime_patch.json` (authoritative v0.3.4 refined ZH overlay)
 *   3. `output/runtime_patch_delta.json` + optional `extraDeltaPath` overlay
 */
export function loadNrfwZhMaps(nrfwZhDir, extraDeltaPath = null) {
  const byId = new Map();
  const byIdLower = new Map();
  let rawCount = 0;
  let patchCount = 0;
  let deltaCount = 0;
  let patchVersion = '';

  if (nrfwZhDir) {
    const rawPath = path.join(nrfwZhDir, 'extracted', 'localized_messages_raw.jsonl');
    if (fs.existsSync(rawPath)) {
      const lines = fs.readFileSync(rawPath, 'utf8').split(/\r?\n/);
      for (const line of lines) {
        if (!line) continue;
        let obj;
        try {
          obj = JSON.parse(line);
        } catch {
          continue;
        }
        const id = obj?.id;
        if (!id) continue;
        const zh = stripRichText(obj.zh_cn || '', false);
        const en = stripRichText(obj.en || '', false);
        const zhTpl = stripRichText(obj.zh_cn || '', true);
        const enTpl = stripRichText(obj.en || '', true);
        if (!zh && !en) continue;
        const kl = id.toLowerCase();
        const prev = byId.get(id);
        if (!prev || (!hasCjk(prev.zh) && hasCjk(zh)) || (!prev.en && en)) {
          const entry = {
            zh: hasCjk(zh) ? zh : (prev?.zh || zh),
            en: en || prev?.en || '',
            zhTpl: hasCjk(zh) ? zhTpl : (prev?.zhTpl || zhTpl),
            enTpl: enTpl || prev?.enTpl || '',
            richZh: hasCjk(zh) ? obj.zh_cn : (prev?.richZh || obj.zh_cn),
            richEn: obj.en || prev?.richEn || '',
            fromPatch: false,
          };
          byId.set(id, entry);
          if (!byIdLower.has(kl) || (!hasCjk(byIdLower.get(kl).zh) && hasCjk(entry.zh)) || (!byIdLower.get(kl).en && entry.en)) {
            byIdLower.set(kl, entry);
          }
          rawCount++;
        }
      }
    }

    const patchPath = path.join(nrfwZhDir, 'output', 'runtime_patch.json');
    if (fs.existsSync(patchPath)) {
      try {
        const meta = JSON.parse(fs.readFileSync(patchPath, 'utf8'));
        patchVersion = meta?.patch_version || '';
      } catch {
        // handled in overlayByIdJson
      }
      patchCount = overlayByIdJson(patchPath, byId, byIdLower, 'runtime_patch.json');
    }

    const deltaPath = path.join(nrfwZhDir, 'output', 'runtime_patch_delta.json');
    if (fs.existsSync(deltaPath)) {
      deltaCount += overlayByIdJson(deltaPath, byId, byIdLower, 'runtime_patch_delta.json');
    }
  }

  if (extraDeltaPath && fs.existsSync(extraDeltaPath)) {
    const resolvedExtra = path.resolve(extraDeltaPath);
    const resolvedZhDelta = nrfwZhDir ? path.resolve(nrfwZhDir, 'output', 'runtime_patch_delta.json') : '';
    if (resolvedExtra !== resolvedZhDelta) {
      deltaCount += overlayByIdJson(resolvedExtra, byId, byIdLower, 'extra delta');
    }
  }

  // Build lowercase class folder -> { zh, en } map from classes.<name>Name keys
  const classNameByFolder = new Map();
  for (const [id, entry] of byId.entries()) {
    const m = /^classes\.([a-z]+)Name$/i.exec(id);
    if (!m) continue;
    const key = m[1].toLowerCase();
    if (hasCjk(entry.zh) && !classNameByFolder.has(key)) {
      classNameByFolder.set(key, { zh: entry.zh, en: entry.en || '' });
    }
  }

  return {
    nrfwZhDir,
    patchVersion,
    byId,
    byIdLower,
    classNameByFolder,
    stats: { rawCount, patchCount, deltaCount, totalIds: byId.size },
  };
}

/**
 * Streams `qdb.jsonl` once to index:
 *   - `msgByPid`: LocalizedMessage m_PathID -> { id, en, zh }
 *   - `modByGuid`: ModifierDataAsset guid -> { name, path, namePid, descPid }
 *   - `itemByGuid`: Item/Rune/Gem asset guid -> { cls, name, path, namePid, descPid }
 */
export async function indexQdbMessages(qdbPath) {
  const msgByPid = new Map();
  const modByGuid = new Map();
  const itemByGuid = new Map();
  if (!qdbPath || !fs.existsSync(qdbPath)) {
    return { msgByPid, modByGuid, itemByGuid };
  }

  const rl = readline.createInterface({
    input: fs.createReadStream(qdbPath, { encoding: 'utf8', highWaterMark: 1024 * 1024 }),
    crlfDelay: Infinity,
  });

  for await (const line of rl) {
    if (!line) continue;
    if (line.includes('"SimplifiedChinese"') && line.includes('"English"')) {
      let o;
      try {
        o = JSON.parse(line);
      } catch {
        continue;
      }
      msgByPid.set(String(o.pid), {
        id: o.fields?.Id || '',
        en: o.fields?.English || '',
        zh: o.fields?.SimplifiedChinese || '',
      });
    } else if (line.includes('"cls":"ModifierDataAsset"')) {
      let o;
      try {
        o = JSON.parse(line);
      } catch {
        continue;
      }
      const f = o.fields || {};
      modByGuid.set(String(o.guid), {
        name: o.name || '',
        path: o.path || '',
        namePid: String(f.LocalizedName?.m_PathID || ''),
        descPid: String(f.DescriptionData?.Description?.m_PathID || ''),
      });
    } else if (line.includes('"ItemNameMsg"')) {
      let o;
      try {
        o = JSON.parse(line);
      } catch {
        continue;
      }
      const g = String(o.guid || '');
      if (g && g !== '0') {
        const f = o.fields || {};
        itemByGuid.set(g, {
          cls: o.cls || '',
          name: o.name || '',
          path: o.path || '',
          namePid: String(f.ItemNameMsg?.m_PathID || ''),
          descPid: String(f.DescriptionData?.Description?.m_PathID || ''),
        });
      }
    }
  }

  return { msgByPid, modByGuid, itemByGuid };
}

export function lookupId(id, zhMaps) {
  if (!id || !zhMaps) return null;
  return zhMaps.byId.get(id) || zhMaps.byIdLower.get(id.toLowerCase()) || null;
}

export function resolveMsgByPid(pid, msgByPid, zhMaps) {
  if (!pid || pid === '0' || !msgByPid) return null;
  const msg = msgByPid.get(String(pid));
  if (!msg) return null;

  const hit = msg.id ? lookupId(msg.id, zhMaps) : null;
  const rawZh = stripRichText(msg.zh || '', false);
  const rawZhTpl = stripRichText(msg.zh || '', true);
  const rawEn = stripRichText(msg.en || '', false);
  const rawEnTpl = stripRichText(msg.en || '', true);

  const hitZhValid = hit && !isPlaceholderZh(hit.zh) && hasCjk(hit.zh);
  const zh = hitZhValid ? hit.zh : (isPlaceholderZh(rawZh) ? '' : rawZh);
  const zhTpl = hitZhValid ? hit.zhTpl : (isPlaceholderZh(rawZhTpl) ? '' : rawZhTpl);
  const en = hit?.en || rawEn;
  const enTpl = hit?.enTpl || rawEnTpl;

  return {
    id: msg.id || '',
    zh,
    en,
    zhTpl,
    enTpl,
    fromPatch: Boolean(hit?.fromPatch && hitZhValid),
  };
}

export function resolveFacetFromDescMsg(descMsg, zhMaps) {
  if (!descMsg?.id) return null;
  const nameHit = lookupId(descMsg.id, zhMaps);
  const siblingDescId = /\.Name$/i.test(descMsg.id)
    ? descMsg.id.replace(/\.Name$/i, '.Description')
    : '';
  const descHit = siblingDescId ? lookupId(siblingDescId, zhMaps) : null;

  const nameZh = (nameHit && !isPlaceholderZh(nameHit.zh) && hasCjk(nameHit.zh)) ? nameHit.zh : (descMsg.zh || '');
  const descZh = (descHit && !isPlaceholderZh(descHit.zh) && hasCjk(descHit.zh)) ? descHit.zh : '';
  const nameZhTpl = (nameHit && !isPlaceholderZh(nameHit.zhTpl) && hasCjk(nameHit.zhTpl)) ? nameHit.zhTpl : (descMsg.zhTpl || nameZh);
  const descZhTpl = (descHit && !isPlaceholderZh(descHit.zhTpl) && hasCjk(descHit.zhTpl)) ? descHit.zhTpl : descZh;

  const nameEn = nameHit?.en || descMsg.en || '';
  const descEn = descHit?.en || '';
  const nameEnTpl = nameHit?.enTpl || descMsg.enTpl || nameEn;
  const descEnTpl = descHit?.enTpl || descEn;

  const zh = [nameZh, descZh].filter(Boolean).join('：');
  const en = [nameEn, descEn].filter(Boolean).join(': ');
  const zhTpl = [nameZhTpl, descZhTpl].filter(Boolean).join('：');
  const enTpl = [nameEnTpl, descEnTpl].filter(Boolean).join(': ');

  if (!hasCjk(zh) && !en) return null;
  return { zh, en, zhTpl, enTpl, nameZh, descZh, nameEn, descEn };
}

export function resolveClassLabel(rawPath, zhMaps) {
  if (!rawPath || !zhMaps?.classNameByFolder) return null;
  const p = String(rawPath).replace(/\\/g, '/');
  const m = p.match(/\/traits\/([^/]+)\//i);
  if (!m) return null;
  return zhMaps.classNameByFolder.get(m[1].toLowerCase()) || null;
}
