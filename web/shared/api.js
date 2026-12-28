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

import { initSprites, setSpriteMap } from './sprites.js';
import { t, WEATHER_PRESETS } from './i18n.js';
import { ISOLA_MAP_PROJECTION, worldToMapUV, mapUVToWorld } from './isola.js';
import { CLIENT_VERSION, evaluateVersionCompatibility, normalizeVersion } from './version.js';

const PIN_STORAGE_KEY = 'nrfw_pin';
export const PERSONAL_TOGGLES = Object.freeze([
  'lockHp', 'lockStamina', 'infiniteFocus', 'invincible', 'invisible', 'infiniteDurability',
]);
export const PERSONAL_QOL_FIELDS = Object.freeze([
  'expMultiplier', 'insightMultiplier',
]);
export const MULTIPLIER_META = Object.freeze({
  gatherDropMultiplier: Object.freeze({ min: 1, max: 10, step: 1, integer: true, scope: 'realm', availKey: 'gatherDropAvailable', presets: Object.freeze([1, 2, 3, 5, 10]) }),
  expMultiplier: Object.freeze({ min: 1.0, max: 10.0, step: 0.05, integer: false, scope: 'personal', availKey: 'expMultiplierAvailable', presets: Object.freeze([1, 2, 3, 5, 10]) }),
  insightMultiplier: Object.freeze({ min: 1.0, max: 10.0, step: 0.05, integer: false, scope: 'personal', availKey: 'insightMultiplierAvailable', presets: Object.freeze([1, 2, 3, 5, 10]) }),
});

const NON_GAME_ACTIONS = new Set([
  '/api/inventory/refresh', '/api/shortcuts/scan', '/api/shortcuts/refresh',
  '/api/updater/check', '/api/updater/source', '/api/updater/apply-trainer',
  '/api/updater/apply-zh', '/api/updater/cancel-zh', '/api/updater/game-dir',
  '/api/zh-patch/hot-reload', '/api/lang',
  '/api/whispers/refresh', '/api/presets/save', '/api/presets/delete',
  '/api/forge/presets', '/api/forge/presets/save', '/api/forge/presets/delete',
  '/api/loadouts/save', '/api/loadouts/delete',
  '/api/access-mode',
]);

// Use live session permissions even when cached capabilities still describe a previous realm.
export function canEditRealm(snap) {
  return !!(snap?.inWorld && snap.writeAllowed && snap.realmWriteAllowed === true &&
    (!snap.coopAvailable || snap.riskModeActive));
}

export function canSetWeatherPreset(snap, preset) {
  if (!Number.isInteger(preset) || !WEATHER_PRESETS[preset]) return false;
  const weather = snap?.weather;
  // Hosts predating presetId accept only IDs 0–5, even if they report heavy rain.
  return canEditRealm(snap) && !!weather?.writable && weather.available !== false &&
    (preset <= 5 || Number.isInteger(weather.presetId));
}

export function frameLabel(snap, fallback) {
  if (!snap?.coopAvailable || !snap.inWorld) return fallback;
  if (snap.rosterPending) return t('成员变化中', 'Updating roster');
  const n = snap.predictionLead;
  return Number.isInteger(n) && n >= 0
    ? t(`本机预测 +${n} 帧`, `Local prediction +${n}f`) : fallback;
}

export function itemTarget(item) {
  return { refIndex: item.refIndex, refVersion: item.refVersion, expectedGuid: String(item.itemGuid),
    worldRevision: item.worldRevision };
}

// Black Trench / Wine Cellar map bounds & projection (matches src/active_map.hpp & Unity sewer_ortho)
export const TRENCH_MAP_SCALE = 1 / 500;
export const TRENCH_MAP_OFFSET_U = 288 / 500;
export const TRENCH_MAP_CENTER_Z = -1111.0195;
export const TRENCH_MAP_PROJECTION = Object.freeze({
  scale: TRENCH_MAP_SCALE,
  scaleU: TRENCH_MAP_SCALE,
  offsetU: TRENCH_MAP_OFFSET_U,
  scaleV: -TRENCH_MAP_SCALE,
  offsetV: 0.5 + TRENCH_MAP_CENTER_Z * TRENCH_MAP_SCALE,
});

export function inBlackTrench(x, z) {
  const fx = Number(x);
  const fz = Number(z);
  if (!Number.isFinite(fx) || !Number.isFinite(fz)) return false;
  return (fx >= -171 && fx <= 105 && fz >= -1289 && fz <= -1023) ||
         (fx >= 39 && fx <= 212 && fz >= -1165 && fz <= -1037);
}

export function projectActiveMap(trench, x, z, surfaceProj) {
  const fx = Number(x) || 0;
  const fz = Number(z) || 0;
  if (trench) {
    return {
      u: TRENCH_MAP_OFFSET_U + fx * TRENCH_MAP_SCALE,
      v: 0.5 - (fz - TRENCH_MAP_CENTER_Z) * TRENCH_MAP_SCALE,
    };
  }
  return worldToMapUV(fx, fz, surfaceProj);
}

export function unprojectActiveMap(trench, u, v, surfaceProj) {
  const fu = Number(u) || 0;
  const fv = Number(v) || 0;
  if (trench) {
    return {
      x: (fu - TRENCH_MAP_OFFSET_U) / TRENCH_MAP_SCALE,
      z: TRENCH_MAP_CENTER_Z + (0.5 - fv) / TRENCH_MAP_SCALE,
    };
  }
  return mapUVToWorld(fu, fv, surfaceProj);
}

// v0.4.3 hosts used an approximate 1024px projection even for the HD atlas.
// Upgrade both the live projection and its precomputed pins together on load.
function alignLegacyMapCatalog(catalog, pins) {
  if (catalog?.projection?.mapWidth !== 1024 || catalog.projection.mapHeight !== 1024) return;
  catalog.projection = ISOLA_MAP_PROJECTION;
  if (!Array.isArray(pins)) return;
  for (const pin of pins) {
    if (!Number.isFinite(pin?.x) || !Number.isFinite(pin?.z)) continue;
    const { u, v } = worldToMapUV(pin.x, pin.z);
    pin.mapU = u;
    pin.mapV = v;
  }
}

export function onActiveMap(trench, pin) {
  if (!pin) return false;
  if (trench) return inBlackTrench(pin.x, pin.z);
  const u = Number(pin.mapU);
  const v = Number(pin.mapV);
  return !pin.isUnderground && !pin.isInterior &&
         Number.isFinite(u) && Number.isFinite(v) &&
         u >= -0.02 && u <= 1.02 && v >= -0.02 && v <= 1.02;
}

function invalidPreset(field, guid = false) {
  const message = guid
    ? t('请用双引号包住完整的 GUID', 'Use the full GUID in double quotes')
    : t('预设字段无效', 'Invalid preset field');
  throw Object.assign(new TypeError(message + ' (' + field + ')'), { status: 400, invalidPreset: true });
}

function presetGuid(value, field) {
  // JSON.parse may already have rounded an unquoted int64. Stringifying the
  // rounded number would overwrite a valid preset with a different item.
  if (!Number.isSafeInteger(value) && !(typeof value === 'string' && /^-?[0-9]{1,19}$/.test(value))) {
    invalidPreset(field, true);
  }
  const guid = BigInt(value);
  if (BigInt.asIntN(64, guid) !== guid || (!guid && field !== 'itemGuid')) invalidPreset(field, true);
  return String(guid);
}

function presetInt(value, field, min, max) {
  if (typeof value === 'string' && /^[0-9]+$/.test(value)) value = Number(value);
  if (!Number.isSafeInteger(value) || value < min || value > max) invalidPreset(field);
  return value;
}

function normalizePreset(preset) {
  const payload = { ...preset };
  if ('itemGuid' in payload) payload.itemGuid = presetGuid(payload.itemGuid, 'itemGuid');
  for (const [field, min, max] of [
    ['heroLevel', 1, 60], ['activeClassId', 0, 42], ['gold', 0, 999999999],
    ['itemLevel', 1, 40], ['rarity', 0, 3], ['potentialGemSlots', 0, 4], ['fusionLinks', 0, 2],
  ]) {
    if (field in payload) payload[field] = presetInt(payload[field], field, min, max);
  }
  if ('affixes' in payload) {
    if (!Array.isArray(payload.affixes) || payload.affixes.length > 6) invalidPreset('affixes');
    payload.affixes = payload.affixes.map((af) => {
      if (!af || typeof af !== 'object') invalidPreset('affixes');
      const guid = presetGuid(af.guid, 'affix.guid');
      const level = 'level' in af ? presetInt(af.level, 'level', 1, 10) : 10;
      // Native files use exalt, exported web files can include both names.
      const exalt = 'exalt' in af ? presetInt(af.exalt, 'exalt', 0, 3) : 0;
      const exaltStacks = 'exaltStacks' in af ? presetInt(af.exaltStacks, 'exaltStacks', 0, 3) : exalt;
      if ('exalt' in af && exaltStacks !== exalt) invalidPreset('exaltStacks');
      return { guid, level, exaltStacks };
    });
  }
  return payload;
}

// Item capabilities come from the host catalogue. Category alone cannot tell
// a non-stackable consumable from a stack or a fixed rarity from an editable one.
export function itemCapabilities(item, live = {}) {
  const raw = item?.cap || {};
  const cat = Number(item?.cat ?? 15);
  const gear = cat >= 0 && cat <= 6;
  const tool = cat === 12;
  const stats = raw.stats ?? raw.hasStatsAndDurability ?? (gear || tool || !!(live.hasStats || live.hasDurability || live.hasEnchantment));
  // Only tools with a catalogued enchantment pool can be enchanted.
  const enchantable = raw.enchantable ?? raw.isEnchantable ?? (gear || (!tool && !!live.hasEnchantment));
  const simEnchantable = raw.simEnchantable ?? raw.isSimEnchantable ?? enchantable;
  const canHaveGems = raw.canHaveGems ?? raw.sockets ?? raw.canHaveSockets ?? (gear && !(item?.isUnique && cat === 6));
  const stackable = !stats && !live.hasWeapon && (raw.stackable ?? raw.isStackable ?? (item?.maxStack == null || item.maxStack > 1));
  const maxRarity = raw.maxRarity ?? raw.maxSafeForcedRarity ?? (enchantable ? 2 : -1);
  const potential = raw.potential ?? raw.usesPotential ?? (canHaveGems && !item?.isUnique);
  return {
    stackable, enchantable, simEnchantable, canHaveGems, stats, potential, maxRarity, tool,
    canSetRarity: enchantable && !item?.isUnique && maxRarity > 0,
    links: raw.links ?? raw.canAddFusionLinks ?? (potential && cat !== 1 && cat !== 6),
    sockets: raw.sockets ?? raw.canHaveSockets ?? canHaveGems,
    canHaveRunes: raw.canHaveRunes ?? (cat === 0 || cat === 1 || !!live.hasWeapon),
  };
}

function stripTrailingSlash(url) {
  return String(url || '').replace(/\/+$/, '');
}

function readInitialPin() {
  if (typeof window !== 'undefined') {
    try {
      const params = new URLSearchParams(window.location.search || '');
      const urlPin = params.get('pin');
      if (urlPin !== null && urlPin !== '') {
        try {
          localStorage.setItem(PIN_STORAGE_KEY, urlPin);
        } catch {
          // ignore
        }
        return urlPin;
      }
    } catch {
      // ignore
    }
    if (window.NRFW_PIN !== undefined && window.NRFW_PIN !== null && String(window.NRFW_PIN) !== '') {
      return String(window.NRFW_PIN);
    }
  }
  try {
    return localStorage.getItem(PIN_STORAGE_KEY) || '';
  } catch {
    return '';
  }
}

// Bridge availability and world changes can arrive between full radar snapshots.
export function shortcutViewKey(snapshot) {
  if (!snapshot?.inWorld) return '';
  return [
    snapshot.worldRevision,
    snapshot.writeAllowed,
    snapshot.realmWriteAllowed,
    snapshot.shortcutsRevision,
    snapshot.shortcutBridgeReady,
    snapshot.shortcuts?.length,
    snapshot.shortcuts?.[0]?.worldId,
  ].join(':');
}

// Only a host that reports explicit capabilities understands directional actions.
export function canUseShortcut(snapshot, shortcut, action) {
  if (!snapshot?.inWorld || !snapshot.writeAllowed || !snapshot.realmWriteAllowed || !shortcut || shortcut.isDisabled ||
      shortcut.worldRevision !== snapshot.worldRevision ||
      (!snapshot.shortcutBridgeReady && shortcut.kind !== 10)) return false;
  return action === 'open' ? shortcut.canOpen === true : action === 'close' && shortcut.canClose === true;
}

export class TrainerApiClient {
  constructor(options = {}) {
    const win = typeof window !== 'undefined' ? window : {};
    this.apiBase = stripTrailingSlash(
      options.apiBase !== undefined
        ? options.apiBase
        : win.NRFW_API_BASE || (win.location && win.location.origin) || ''
    );
    this.assetBase = stripTrailingSlash(
      options.assetBase !== undefined ? options.assetBase : win.NRFW_ASSET_BASE || ''
    );
    this.pin = options.pin !== undefined ? String(options.pin) : readInitialPin();

    let bridgeVer = '';
    try {
      if (typeof win.AndroidBridge?.getVersionName === 'function') {
        bridgeVer = win.AndroidBridge.getVersionName();
      }
    } catch {
      bridgeVer = '';
    }
    this.clientVersion = normalizeVersion(
      options.clientVersion ?? win.NRFW_CLIENT_VERSION ?? bridgeVer ?? CLIENT_VERSION
    ) || CLIENT_VERSION;
    let isAndroid = false;
    try {
      isAndroid = Boolean(win.NRFW_IS_ANDROID || win.AndroidBridge?.isAndroidApp?.());
    } catch {
      isAndroid = Boolean(win.NRFW_IS_ANDROID);
    }
    this.clientKind = options.clientKind !== undefined
      ? String(options.clientKind)
      : (isAndroid ? 'android-companion' : '');
    this.enforceVersionMatch = options.enforceVersionMatch === true;
    this._versionBlocked = false;
    this._infoVerified = false;
    this.versionMismatch = null;

    initSprites(this.apiBase, this.assetBase || this.apiBase);

    this.items = [];
    this.affixes = [];
    this.classes = [];
    this.itemsByGuid = new Map();
    this.affixesByGuid = new Map();
    this.classesById = new Map();
    this.finleyCatalog = null;
    this.whisperCatalog = null;
    this.presets = [];
    this.forgePresets = [];
    this.loadouts = [];
    this.catalogsLoaded = false;

    this.lastSnapshot = null;
    this.info = null;
    this.connectionState = 'connecting'; // 'connecting' | 'sse' | 'polling' | 'auth' | 'offline' | 'version-mismatch'

    this._toggleInputs = new Map();
    this._listeners = new Map();
    this._eventSource = null;
    this._pollTimer = null;
    this._sseRetryTimer = null;
    this._sseRetryDelay = 1500;
    this._stopped = true;
    this._connectionId = 0;
    this._authBlocked = false;

    this._shortcutsActive = false;
    this._shortcutsHeartbeat = null;
    this._lastBagRev = -1;
    this._lastShortcutsRev = -1;
    this._lastWorldRev = -1;
    this._lastWhispersRev = -1;
  }

  on(event, fn) {
    if (typeof fn !== 'function') return () => {};
    if (!this._listeners.has(event)) {
      this._listeners.set(event, new Set());
    }
    this._listeners.get(event).add(fn);
    return () => this.off(event, fn);
  }

  off(event, fn) {
    const set = this._listeners.get(event);
    if (set) set.delete(fn);
  }

  _emit(event, payload) {
    const set = this._listeners.get(event);
    if (!set) return;
    for (const fn of set) {
      try {
        fn(payload);
      } catch (err) {
        console.error(`[TrainerApiClient] listener error for "${event}":`, err);
      }
    }
  }

  setApiBase(apiBase) {
    const next = stripTrailingSlash(apiBase);
    if (next !== this.apiBase) {
      this.disconnect();
      this.clearVersionMismatch();
    }
    this.apiBase = next;
    initSprites(this.apiBase, this.assetBase || this.apiBase);
  }

  clearVersionMismatch() {
    this._versionBlocked = false;
    this._infoVerified = false;
    this.versionMismatch = null;
  }

  _makeVersionError(compat, message = 'Version mismatch', data = null) {
    const err = new Error(message);
    err.status = 426;
    err.versionMismatch = true;
    err.mismatch = compat;
    if (data !== null) err.data = data;
    return err;
  }

  _tripVersionMismatch(compat) {
    this._versionBlocked = true;
    this._infoVerified = false;
    this.versionMismatch = compat;
    this._closeEventSource();
    this._stopPolling();
    this._clearSseRetry();
    this._stopShortcutsHeartbeat();
    this._shortcutsActive = false;
    this._setConnectionState('version-mismatch');
    this._emit('version-mismatch', compat);
  }

  _verifyServerVersion(serverVersion) {
    if (!this.enforceVersionMatch) {
      return { compatible: true };
    }
    const compat = evaluateVersionCompatibility(this.clientVersion, serverVersion);
    if (!compat.compatible) {
      this._tripVersionMismatch(compat);
    }
    return compat;
  }

  getPin() {
    return this.pin;
  }

  setPin(pin) {
    this.pin = String(pin ?? '').trim();
    this._authBlocked = false;
    try {
      if (this.pin) {
        localStorage.setItem(PIN_STORAGE_KEY, this.pin);
      } else {
        localStorage.removeItem(PIN_STORAGE_KEY);
      }
    } catch {
      // ignore
    }
  }

  clearPin() {
    this.pin = '';
    try {
      localStorage.removeItem(PIN_STORAGE_KEY);
    } catch {
      // ignore
    }
  }

  _buildHeaders(hasBody = false, includeVersionHeaders = true) {
    const headers = {};
    if (hasBody) {
      headers['Content-Type'] = 'application/json';
    }
    if (this.pin) {
      headers['X-NRFW-Pin'] = this.pin;
    }
    if (includeVersionHeaders && this.enforceVersionMatch && this.clientVersion) {
      headers['X-NRFW-Client-Version'] = this.clientVersion;
      if (this.clientKind) {
        headers['X-NRFW-Client-Kind'] = this.clientKind;
      }
    }
    return headers;
  }

  _withPinQuery(url) {
    if (!this.pin) return url;
    const sep = url.includes('?') ? '&' : '?';
    return `${url}${sep}pin=${encodeURIComponent(this.pin)}`;
  }

  _withEventQuery(url) {
    const params = [];
    if (this.pin) params.push(`pin=${encodeURIComponent(this.pin)}`);
    if (this.enforceVersionMatch && this.clientVersion) {
      params.push(`clientVersion=${encodeURIComponent(this.clientVersion)}`);
      if (this.clientKind) params.push(`clientKind=${encodeURIComponent(this.clientKind)}`);
    }
    if (!params.length) return url;
    const sep = url.includes('?') ? '&' : '?';
    return `${url}${sep}${params.join('&')}`;
  }

  async _fetchJson(path, options = {}) {
    if (this._versionBlocked && !options.allowWhenVersionBlocked) {
      throw this._makeVersionError(this.versionMismatch, 'Version mismatch');
    }
    const method = options.method || 'GET';
    const hasBody = options.body !== undefined;
    const url = `${this.apiBase}${path}`;
    const connectionId = this._connectionId;
    const res = await fetch(url, {
      method,
      headers: {
        ...this._buildHeaders(hasBody, !options.skipVersionHeaders),
        ...(options.headers || {}),
      },
      body: hasBody ? JSON.stringify(options.body) : undefined,
      cache: 'no-store',
    });

    if (connectionId !== this._connectionId) throw new Error('Connection changed');
    if (res.status === 401) {
      this._authBlocked = true;
      this._setConnectionState('auth');
      this._emit('auth-required', { path, status: 401 });
      const err = new Error('PIN required or invalid');
      err.status = 401;
      err.authRequired = true;
      throw err;
    }

    let data = null;
    const text = await res.text();
    if (connectionId !== this._connectionId) throw new Error('Connection changed');
    if (text) {
      try {
        data = JSON.parse(text);
      } catch {
        data = { ok: res.ok, raw: text };
      }
    }

    if (res.status === 426) {
      const compat = evaluateVersionCompatibility(
        data?.clientVersion || this.clientVersion,
        data?.serverVersion ?? ''
      );
      if (data?.outdatedSide && compat.outdatedSide === 'unknown') {
        compat.outdatedSide = data.outdatedSide;
      }
      this._tripVersionMismatch(compat);
      throw this._makeVersionError(
        compat,
        (data && (data.message || data.error)) || 'Version mismatch',
        data
      );
    }

    if (!res.ok) {
      const msg = (data && (data.error || data.message)) || `HTTP ${res.status}`;
      const err = new Error(msg);
      err.status = res.status;
      err.data = data;
      throw err;
    }

    return data;
  }

  async _postAction(path, body = {}) {
    try {
      if (this._versionBlocked) {
        throw this._makeVersionError(this.versionMismatch, 'Version mismatch');
      }
      if (path === '/api/presets/save') body = normalizePreset(body);
      if (!NON_GAME_ACTIONS.has(path)) {
        const snap = this.lastSnapshot;
        if (!snap?.writeAllowed || !Number.isSafeInteger(snap.worldRevision) || snap.worldRevision <= 0) {
          const err = new Error(snap?.writeAllowed === false
            ? snap.statusMessage : 'Read only · 请连接新版修改器 / Connect to an updated trainer');
          err.status = 409;
          throw err;
        }
        const bodyKeys = Object.keys(body || {}).filter(key => key !== 'worldRevision');
        const personalQolOnly = bodyKeys.length > 0 && bodyKeys.every(key => PERSONAL_QOL_FIELDS.includes(key));
        const personalToggleOrQolOnly = bodyKeys.length > 0 && bodyKeys.every(key =>
          PERSONAL_TOGGLES.includes(key) || PERSONAL_QOL_FIELDS.includes(key));
        const realmAction = (path === '/api/qol' && !personalQolOnly) ||
          path.startsWith('/api/world/') ||
          path.startsWith('/api/finley/') || path.startsWith('/api/whispers/') ||
          path === '/api/shortcuts/trigger' || path === '/api/shortcuts/close' ||
          path === '/api/loadouts/apply' ||
          (path === '/api/toggles' && !personalToggleOrQolOnly);
        if (realmAction && !canEditRealm(snap)) {
          const err = new Error(t('会影响共享王国的操作仅限单人', 'World changes require a solo realm.'));
          err.status = 409;
          throw err;
        }
        if (body.worldRevision !== undefined && body.worldRevision !== snap.worldRevision) {
          const err = new Error('会话已变化，请刷新后重试 / Session changed. Refresh and retry.');
          err.status = 409;
          throw err;
        }
        body = { ...body, worldRevision: snap.worldRevision };
      }
      const data = await this._fetchJson(path, { method: 'POST', body });
      if (data?.ok !== true) {
        throw new Error(data?.error || data?.message || t('操作未获确认', 'Action not acknowledged'));
      }
      return data;
    } catch (err) {
      if (!err.authRequired && !err.versionMismatch) {
        this._emit('error', err);
        const messages = {
          free_upgrades_unavailable: t('F7 暂不可用，请进入受支持的离线单人王国', 'F7 unavailable. Enter a supported offline realm.'),
          qol_toggle_unavailable: t('该功能当前不可用，请进入离线单人王国', 'Unavailable in current realm state'),
          cleanse_unavailable: t('一键消除灾地当前不可用，请进入单人王国并等待引擎就绪', 'Cleanse Pestilence unavailable in current realm state'),
          request_rejected: t('请求被引擎拒绝，请检查当前角色与王国状态', 'Request rejected. Check the current character and realm.'),
        };
        const message = messages[err.message] || err.message || 'Request failed';
        this._emit('toast', { ok: false, message, path });
      }
      throw err;
    }
  }

  _setConnectionState(state) {
    if (this.connectionState === state) return;
    if (state === 'auth' || state === 'offline' || state === 'version-mismatch') {
      this.lastSnapshot = null;
      this._toggleInputs.clear();
    }
    this.connectionState = state;
    if (state === 'offline' || state === 'auth' || state === 'version-mismatch') {
      // Drop the old controls and modal targets even when SSE stops abruptly.
      this._emit('snapshot', { connected: false, inWorld: false, worldRevision: null,
        writeAllowed: false, realmWriteAllowed: false, classInsights: [], bagItems: [], shortcuts: [], toggles: {} });
    }
    this._emit('status', { state, snapshot: this.lastSnapshot, info: this.info });
  }

  async getInfo() {
    // Omit custom version headers on /api/info so CORS preflight never blocks checking old PC trainers (<= 0.3.9).
    const info = await this._fetchJson('/api/info', {
      skipVersionHeaders: true,
      allowWhenVersionBlocked: true,
    });
    this.info = info;
    if (this.enforceVersionMatch) {
      const compat = this._verifyServerVersion(info?.version ?? '');
      if (!compat.compatible) {
        throw this._makeVersionError(compat, 'Version mismatch', info);
      }
      this._infoVerified = true;
      this._versionBlocked = false;
      this.versionMismatch = null;
      this._emit('version-verified', info);
    }
    return info;
  }

  async getSnapshot() {
    const snap = await this._fetchJson('/api/snapshot');
    this._handleSnapshot(snap);
    return snap;
  }

  async loadCatalogs() {
    const spritesRoot = this.apiBase || this.assetBase;
    const [itemsRes, affixesRes, classesRes, spritesRes] = await Promise.all([
      this._fetchJson('/api/catalog/items'),
      this._fetchJson('/api/catalog/affixes'),
      this._fetchJson('/api/catalog/classes'),
      fetch(`${spritesRoot}/api/assets/sprites.json`, { cache: 'default' })
        .then((r) => (r.ok ? r.json() : null))
        .catch(() => null),
    ]);

    if (spritesRes) {
      setSpriteMap(spritesRes);
    }

    this.items = Array.isArray(itemsRes?.items) ? itemsRes.items : [];
    this.affixes = Array.isArray(affixesRes?.affixes) ? affixesRes.affixes : [];
    this.classes = Array.isArray(classesRes?.classes) ? classesRes.classes : [];

    this.itemsByGuid.clear();
    for (const it of this.items) {
      if (it && it.guid !== undefined && it.guid !== null) {
        const g = String(it.guid);
        it.guid = g; // enforce string for 64-bit GUID
        this.itemsByGuid.set(g, it);
      }
    }

    this.affixesByGuid.clear();
    for (const af of this.affixes) {
      if (af && af.guid !== undefined && af.guid !== null) {
        const g = String(af.guid);
        af.guid = g;
        this.affixesByGuid.set(g, af);
      }
    }

    this.classesById.clear();
    for (const cls of this.classes) {
      if (cls && cls.classId !== undefined) {
        this.classesById.set(Number(cls.classId), cls);
      }
    }

    this.catalogsLoaded = true;
    return {
      items: this.items,
      affixes: this.affixes,
      classes: this.classes,
      sprites: spritesRes,
    };
  }

  _handleSnapshot(data) {
    if (!data || typeof data !== 'object') return;
    if (this.enforceVersionMatch && data.version !== undefined && data.version !== null) {
      const compat = this._verifyServerVersion(data.version);
      if (!compat.compatible) return;
    }
    if (data.inWorld === false) data.shortcuts = [];
    if (Array.isArray(data.bagItems)) {
      for (const bi of data.bagItems) {
        bi.worldRevision = data.worldRevision;
        if (bi.itemGuid !== undefined) bi.itemGuid = String(bi.itemGuid);
        if (Array.isArray(bi.affixes)) {
          for (const af of bi.affixes) {
            if (af && af.guid !== undefined) af.guid = String(af.guid);
          }
        }
        if (Array.isArray(bi.gems)) {
          for (const g of bi.gems) {
            if (g && g.gemGuid !== undefined) g.gemGuid = String(g.gemGuid);
            if (g && g.enchGuid !== undefined) g.enchGuid = String(g.enchGuid);
            if (g && g.enchantment && g.enchantment.guid !== undefined) {
              g.enchantment.guid = String(g.enchantment.guid);
            }
          }
        }
        if (Array.isArray(bi.runes)) {
          for (const r of bi.runes) {
            if (r && r.runeGuid !== undefined) r.runeGuid = String(r.runeGuid);
          }
        }
        if (bi.facet && bi.facet.guid !== undefined) {
          bi.facet.guid = String(bi.facet.guid);
        }
      }
    }
    if (Array.isArray(data.shortcuts)) {
      for (const sc of data.shortcuts) sc.worldRevision = data.worldRevision;
    }
    if (!data.writeAllowed || data.worldRevision !== this.lastSnapshot?.worldRevision) this._toggleInputs.clear();
    this.lastSnapshot = data;
    this._lastBagRev = Number.isFinite(data.bagRevision) ? data.bagRevision : this._lastBagRev;
    this._lastShortcutsRev = Number.isFinite(data.shortcutsRevision)
      ? data.shortcutsRevision
      : this._lastShortcutsRev;
    this._lastWorldRev = Number.isFinite(data.worldRevision)
      ? data.worldRevision
      : this._lastWorldRev;
    this._lastWhispersRev = Number.isFinite(data.whispersRevision)
      ? data.whispersRevision
      : this._lastWhispersRev;
    this._emit('snapshot', data);
    this._emit('status', { state: this.connectionState, snapshot: data, info: this.info });
  }

  _handleVitals(data) {
    if (!data || typeof data !== 'object') return;
    if (this.lastSnapshot && data.worldRevision !== this.lastSnapshot.worldRevision) {
      // Never splice an old bag or shortcut list into another world.
      this._handleSnapshot({ bagItems: [], shortcuts: [], ...data });
      return;
    }
    if (this.lastSnapshot) {
      const merged = { ...this.lastSnapshot, ...data };
      if (!Array.isArray(data.bagItems) && Array.isArray(this.lastSnapshot.bagItems)) {
        merged.bagItems = this.lastSnapshot.bagItems;
      }
      if (!Array.isArray(data.whispers) && Array.isArray(this.lastSnapshot.whispers)) {
        merged.whispers = this.lastSnapshot.whispers;
      }
      if (!Array.isArray(data.danosProjects) && Array.isArray(this.lastSnapshot.danosProjects)) {
        merged.danosProjects = this.lastSnapshot.danosProjects;
      }
      if (!Array.isArray(data.equippedCores) && Array.isArray(this.lastSnapshot.equippedCores)) {
        merged.equippedCores = this.lastSnapshot.equippedCores;
      }
      if (!Array.isArray(data.utilityRunes) && Array.isArray(this.lastSnapshot.utilityRunes)) {
        merged.utilityRunes = this.lastSnapshot.utilityRunes;
      }
      if (!Array.isArray(data.classTraits) && Array.isArray(this.lastSnapshot.classTraits)) {
        merged.classTraits = this.lastSnapshot.classTraits;
      }
      if (data.finley && this.lastSnapshot.finley && !Array.isArray(data.finley.offers) && Array.isArray(this.lastSnapshot.finley.offers)) {
        merged.finley = { ...data.finley, offers: this.lastSnapshot.finley.offers };
      }
      if (merged.inWorld === false || (!Array.isArray(data.shortcuts) &&
          merged.shortcutsRevision !== this.lastSnapshot.shortcutsRevision)) {
        merged.shortcuts = [];
      }
      this.lastSnapshot = merged;
    } else {
      this.lastSnapshot = data;
    }
    if (!this.lastSnapshot.writeAllowed) this._toggleInputs.clear();
    this._emit('vitals', this.lastSnapshot);
  }

  _handlePose(data) {
    if (!data || typeof data !== 'object' || !this.lastSnapshot) return;
    if (data.worldRevision !== this.lastSnapshot.worldRevision) return;
    this.lastSnapshot.heroPosValid = Boolean(data.heroPosValid);
    if (data.heroPos && typeof data.heroPos === 'object') {
      this.lastSnapshot.heroPos = { ...this.lastSnapshot.heroPos, ...data.heroPos };
    }
    if (data.heroYawValid !== undefined) {
      this.lastSnapshot.heroYawValid = Boolean(data.heroYawValid);
    }
    if (Number.isFinite(data.heroYaw)) {
      this.lastSnapshot.heroYaw = data.heroYaw;
    }
    this._emit('pose', data);
  }

  connectSSE() {
    if (this._versionBlocked) return;
    this._stopped = false;
    this._authBlocked = false;
    this._closeEventSource();
    this._stopPolling();
    this._clearSseRetry();

    if (this.enforceVersionMatch && !this._infoVerified) {
      const connId = this._connectionId;
      this.getInfo().then(() => {
        if (this._stopped || this._versionBlocked || connId !== this._connectionId) return;
        this.connectSSE();
      }).catch((err) => {
        if (this._stopped || this._versionBlocked || err?.versionMismatch || connId !== this._connectionId) return;
        this._setConnectionState('offline');
        this._startPolling();
      });
      return;
    }

    if (typeof EventSource === 'undefined') {
      this._startPolling();
      return;
    }

    const url = this._withEventQuery(`${this.apiBase}/api/events`);
    try {
      const es = new EventSource(url);
      this._eventSource = es;

      es.addEventListener('open', () => {
        if (this._stopped || this._versionBlocked || this._eventSource !== es) return;
        this._sseRetryDelay = 1500;
        this._stopPolling();
        this._setConnectionState('sse');
      });

      es.addEventListener('snapshot', (ev) => {
        if (this._stopped || this._versionBlocked || this._eventSource !== es) return;
        this._setConnectionState('sse');
        try {
          this._handleSnapshot(JSON.parse(ev.data));
        } catch (err) {
          console.error('[TrainerApiClient] bad snapshot SSE JSON:', err);
        }
      });

      es.addEventListener('vitals', (ev) => {
        if (this._stopped || this._versionBlocked || this._eventSource !== es) return;
        this._setConnectionState('sse');
        try {
          this._handleVitals(JSON.parse(ev.data));
        } catch (err) {
          console.error('[TrainerApiClient] bad vitals SSE JSON:', err);
        }
      });

      es.addEventListener('pose', (ev) => {
        if (this._stopped || this._versionBlocked || this._eventSource !== es) return;
        this._setConnectionState('sse');
        try {
          this._handlePose(JSON.parse(ev.data));
        } catch {
          // Ignore malformed high-rate pose frame
        }
      });

      es.addEventListener('error', () => {
        if (this._stopped || this._eventSource !== es) return;
        this._closeEventSource();
        if (this.enforceVersionMatch) this._infoVerified = false;
        if (this._authBlocked || this._versionBlocked) return;
        this._startPolling();
        this._scheduleSseRetry();
      });
    } catch {
      this._startPolling();
      this._scheduleSseRetry();
    }
  }

  _closeEventSource() {
    if (this._eventSource) {
      try {
        this._eventSource.close();
      } catch {
        // ignore
      }
      this._eventSource = null;
    }
  }

  _clearSseRetry() {
    if (this._sseRetryTimer) {
      clearTimeout(this._sseRetryTimer);
      this._sseRetryTimer = null;
    }
  }

  _scheduleSseRetry() {
    this._clearSseRetry();
    if (this._stopped || this._authBlocked || this._versionBlocked) return;
    const delay = this._sseRetryDelay;
    this._sseRetryDelay = Math.min(this._sseRetryDelay * 1.5, 10000);
    this._sseRetryTimer = setTimeout(() => {
      if (this._stopped || this._authBlocked || this._versionBlocked) return;
      this.connectSSE();
    }, delay);
  }

  _startPolling() {
    if (this._pollTimer || this._stopped || this._authBlocked || this._versionBlocked) return;
    this._setConnectionState('polling');

    let inFlight = false;
    const tick = async () => {
      if (inFlight) return;
      if (this._stopped || this._authBlocked || this._versionBlocked) {
        this._stopPolling();
        return;
      }
      inFlight = true;
      try {
        if (this.enforceVersionMatch && !this._infoVerified) {
          await this.getInfo();
          if (this._pollTimer !== timer || this._stopped || this._authBlocked || this._versionBlocked) return;
          this._stopPolling();
          this.connectSSE();
          return;
        }
        const snap = await this._fetchJson('/api/snapshot');
        if (this._pollTimer !== timer || this._stopped || this._authBlocked || this._versionBlocked) return;
        this._setConnectionState('polling');
        this._handleSnapshot(snap);
      } catch (err) {
        if (this._pollTimer !== timer || this._stopped) return;
        if (err.authRequired || err.versionMismatch) {
          this._stopPolling();
          this._clearSseRetry();
          return;
        }
        this._setConnectionState('offline');
        this._emit('error', err);
      } finally {
        inFlight = false;
      }
    };

    const timer = setInterval(tick, 1000);
    this._pollTimer = timer;
    tick();
  }

  _stopPolling() {
    if (this._pollTimer) {
      clearInterval(this._pollTimer);
      this._pollTimer = null;
    }
  }

  disconnect() {
    ++this._connectionId;
    this._stopped = true;
    this._infoVerified = false;
    this.lastSnapshot = null;
    this._setConnectionState('offline');
    this._closeEventSource();
    this._stopPolling();
    this._clearSseRetry();
    this._stopShortcutsHeartbeat();
    this._shortcutsActive = false;
  }

  // ---- Core & Progression ----

  get freeUpgradesControl() {
    const connected = !this._stopped && !this._authBlocked &&
      (this.connectionState === 'sse' || this.connectionState === 'polling');
    const s = connected ? this.lastSnapshot : null;
    const on = s?.toggles?.freeUpgrades === true;
    const starting = s?.freeUpgradesStarting === true;
    const restoring = s?.freeUpgradesRestorePending === true;
    const available = s?.realmWriteAllowed === true && s.writeAllowed && Number.isSafeInteger(s.worldRevision) && !restoring && (on || starting ||
      (s?.connected === true && s.inWorld === true && !s.freeUpgradesUnsupportedBuild && s.freeUpgradesAvailable === true));
    const hint = restoring ? t('正在还原费用，请暂停交易', 'Restoring costs. Pause purchases.')
      : starting ? t('正在核验，再按一次取消', 'Checking realm. Press again to cancel.')
      : s?.freeUpgradesUnsupportedBuild ? t('当前游戏版本不支持免费升级，仍按原价结算', 'Unsupported game build. Normal costs still apply.')
      : t('免材料和金钱 · 仅限离线单人', 'No materials or coins · Offline single-player only');
    return { on, available, next: !on && !starting, hint };
  }

  // One outstanding request per personal switch. F7 has separate start,
  // cancellation and restore semantics. Display only server snapshots.
  async togglePersonal(key, worldRevision) {
    const snap = this.lastSnapshot;
    if (!snap?.writeAllowed || worldRevision !== snap.worldRevision || !PERSONAL_TOGGLES.includes(key)) return;
    let entry = this._toggleInputs.get(key);
    if (entry?.sending) {
      entry.desired = !entry.desired;
      return;
    }
    // The reply may arrive before the corresponding SSE/poll update. Once
    // that update arrives, respect changes from the desktop or another UI.
    const base = entry && snap.toggleRevision < entry.accepted
      ? entry.desired : !!snap.toggles?.[key];
    entry = { desired: !base, sending: true };
    this._toggleInputs.set(key, entry);
    try {
      while (this._toggleInputs.get(key) === entry) {
        const value = entry.desired;
        const result = await this.setToggles({ [key]: value, worldRevision });
        if (!result?.ok) return;
        if (entry.desired !== value) continue;
        entry.accepted = result.toggleRevision;
        entry.sending = false;
        return;
      }
    } finally {
      // No automatic resend after failures, disconnection or a hero change.
      if (entry.sending && this._toggleInputs.get(key) === entry) this._toggleInputs.delete(key);
    }
  }

  setAccessMode(mode, acknowledgeRisk = false) {
    return this._postAction('/api/access-mode', {
      mode: String(mode || 'default'),
      acknowledgeRisk: Boolean(acknowledgeRisk),
    });
  }

  setToggles(patch) {
    return this._postAction('/api/toggles', patch || {});
  }

  setLevel(level) {
    return this._postAction('/api/level', { level: Number(level) });
  }

  addLevel(delta) {
    return this._postAction('/api/level', { delta: Number(delta) });
  }

  setCerimCore(amount) {
    return this._postAction('/api/cerim-core', { amount: Number(amount) });
  }

  addCerimCore(delta) {
    return this._postAction('/api/cerim-core', { delta: Number(delta) });
  }

  unlockAllCores() {
    return this._postAction('/api/action/unlock-all-cores', {});
  }

  setClassInsight(classId, points, discovered = true) {
    return this._postAction('/api/classes/insight', {
      mode: 'set',
      classId: Number(classId),
      points: Number(points),
      discovered: Boolean(discovered),
    });
  }

  addClassInsight(classId, delta) {
    return this._postAction('/api/classes/insight', {
      mode: 'add',
      classId: Number(classId),
      delta: Number(delta),
    });
  }

  addAllClassesInsight(delta) {
    return this._postAction('/api/classes/insight', {
      mode: 'addAll',
      delta: Number(delta),
    });
  }

  unlockAllClasses() {
    return this._postAction('/api/classes/insight', { mode: 'unlockAll' });
  }

  // ---- Currency, Recipes & Inventory ----

  setGoldCopper(copper) {
    return this._postAction('/api/currency/gold', { copper: Number(copper) });
  }

  setGoldSplit(gold, silver, copper) {
    return this._postAction('/api/currency/gold', {
      gold: Number(gold) || 0,
      silver: Number(silver) || 0,
      copper: Number(copper) || 0,
    });
  }

  addGoldCopper(deltaCopper) {
    return this._postAction('/api/currency/gold', { deltaCopper: Number(deltaCopper) });
  }

  setCrucible(amount) {
    return this._postAction('/api/currency/crucible', { amount: Number(amount) });
  }

  unlockAllRecipes() {
    return this._postAction('/api/recipes/unlock-all', {});
  }

  refreshBag() {
    return this._postAction('/api/inventory/refresh', {});
  }

  giveItem(req) {
    const payload = {
      ...req,
      itemGuid: String(req.itemGuid ?? '0'),
    };
    return this._postAction('/api/inventory/give', payload);
  }

  transformItem(req) {
    const payload = {
      ...(req || {}),
      targetGuid: String(req?.targetGuid ?? '0'),
    };
    if (payload.freeMode !== undefined) payload.freeMode = Boolean(payload.freeMode);
    if (payload.clearIncompatibleRunes !== undefined) {
      payload.clearIncompatibleRunes = Boolean(payload.clearIncompatibleRunes);
    }
    return this._postAction('/api/inventory/transform', payload);
  }

  editItemStats(req) {
    const payload = { ...(req || {}) };
    if (payload.freeMode !== undefined) payload.freeMode = Boolean(payload.freeMode);
    if (payload.creationLevel !== undefined) payload.creationLevel = Number(payload.creationLevel);
    if (payload.seed !== undefined) payload.seed = Math.trunc(Number(payload.seed) || 0);
    if (payload.durability !== undefined) payload.durability = Math.max(0, Math.min(100000, Math.trunc(Number(payload.durability) || 0)));
    return this._postAction('/api/inventory/edit-stats', payload);
  }

  editItemAffixes(req) {
    const payload = { ...(req || {}) };
    if (payload.freeMode !== undefined) payload.freeMode = Boolean(payload.freeMode);
    if (Array.isArray(payload.affixes)) {
      payload.affixes = payload.affixes.map((af) => ({
        guid: String(af.guid ?? '0'),
        exaltStacks: Number(af.exaltStacks) || 0,
        level: Number(af.level) || 1,
      }));
    }
    if (payload.facet && typeof payload.facet === 'object') {
      payload.facet = {
        guid: String(payload.facet.guid ?? '0'),
        exaltStacks: Number(payload.facet.exaltStacks) || 0,
        level: Number(payload.facet.level) || 1,
      };
    }
    return this._postAction('/api/inventory/edit-affixes', payload);
  }

  editItemRunes(req) {
    const payload = { ...(req || {}) };
    if (payload.itemRef && typeof payload.itemRef === 'object') {
      if (payload.refIndex === undefined) payload.refIndex = Number(payload.itemRef.refIndex);
      if (payload.refVersion === undefined) payload.refVersion = Number(payload.itemRef.refVersion);
      delete payload.itemRef;
    }
    delete payload.revision;
    if (payload.freeMode !== undefined) payload.freeMode = Boolean(payload.freeMode);
    if (payload.expectedGuid !== undefined) payload.expectedGuid = String(payload.expectedGuid);
    if (Array.isArray(payload.runes)) {
      payload.runes = payload.runes.map((r) => ({
        slot: Number(r.slot) || 0,
        runeGuid: String(r.runeGuid ?? '0'),
        unlocked: r.unlocked !== undefined ? Boolean(r.unlocked) : true,
      }));
    }
    return this._postAction('/api/inventory/edit-runes', payload);
  }

  editItemGems(req) {
    const payload = { ...(req || {}) };
    if (payload.itemRef && typeof payload.itemRef === 'object') {
      if (payload.refIndex === undefined) payload.refIndex = Number(payload.itemRef.refIndex);
      if (payload.refVersion === undefined) payload.refVersion = Number(payload.itemRef.refVersion);
      delete payload.itemRef;
    }
    delete payload.revision;
    if (payload.freeMode !== undefined) payload.freeMode = Boolean(payload.freeMode);
    if (payload.expectedGuid !== undefined) payload.expectedGuid = String(payload.expectedGuid);
    if (Array.isArray(payload.gems)) {
      payload.gems = payload.gems.map((g) => {
        const rawLv = Number(g.level);
        const level = Number.isFinite(rawLv) ? Math.max(0, Math.min(10, Math.trunc(rawLv))) : 0;
        return {
          gemGuid: String(g.gemGuid ?? '0'),
          enchGuid: String(g.enchGuid ?? '0'),
          level,
          exaltStacks: Number(g.exaltStacks) || 0,
        };
      });
    }
    return this._postAction('/api/inventory/edit-gems', payload);
  }

  customizeGear(req) {
    const payload = { ...(req || {}) };
    if (payload.itemRef && typeof payload.itemRef === 'object') {
      if (payload.refIndex === undefined) payload.refIndex = Number(payload.itemRef.refIndex);
      if (payload.refVersion === undefined) payload.refVersion = Number(payload.itemRef.refVersion);
      delete payload.itemRef;
    }
    delete payload.revision;
    if (payload.freeMode !== undefined) payload.freeMode = Boolean(payload.freeMode);
    if (payload.clearIncompatibleRunes !== undefined) {
      payload.clearIncompatibleRunes = Boolean(payload.clearIncompatibleRunes);
    }
    if (payload.creationLevel !== undefined) payload.creationLevel = Number(payload.creationLevel);
    if (payload.seed !== undefined) payload.seed = Math.trunc(Number(payload.seed) || 0);
    if (payload.durability !== undefined) {
      payload.durability = Math.max(0, Math.min(100000, Math.trunc(Number(payload.durability) || 0)));
    }
    if (payload.count !== undefined) payload.count = Math.max(1, Math.min(9999, Math.trunc(Number(payload.count) || 1)));
    if (payload.expectedGuid !== undefined) payload.expectedGuid = String(payload.expectedGuid);
    if (payload.targetGuid !== undefined) payload.targetGuid = String(payload.targetGuid);
    if (Array.isArray(payload.affixes)) {
      payload.affixes = payload.affixes.map((af) => ({
        guid: String(af.guid ?? '0'),
        level: Number(af.level) || 1,
        exaltStacks: Number(af.exaltStacks) || 0,
      }));
    }
    if (payload.facet && typeof payload.facet === 'object') {
      payload.facet = {
        guid: String(payload.facet.guid ?? '0'),
        level: Number(payload.facet.level) || 1,
        exaltStacks: Number(payload.facet.exaltStacks) || 0,
      };
    }
    if (Array.isArray(payload.gems)) {
      payload.gems = payload.gems.map((g) => {
        const rawLv = Number(g.level);
        const level = Number.isFinite(rawLv) ? Math.max(0, Math.min(10, Math.trunc(rawLv))) : 0;
        return {
          gemGuid: String(g.gemGuid ?? '0'),
          enchGuid: String(g.enchGuid ?? '0'),
          level,
          exaltStacks: Number(g.exaltStacks) || 0,
        };
      });
    }
    if (Array.isArray(payload.runes)) {
      payload.runes = payload.runes.map((r) => ({
        slot: Number(r.slot) || 0,
        runeGuid: String(r.runeGuid ?? '0'),
        unlocked: r.unlocked !== undefined ? Boolean(r.unlocked) : true,
      }));
    }
    return this._postAction('/api/inventory/customize-gear', payload);
  }

  // ---- Nearby Shortcuts Radar ----

  setShortcutsScan(enabled) {
    return this._postAction('/api/shortcuts/scan', { enabled: Boolean(enabled) });
  }

  setShortcutsViewActive(active) {
    const next = Boolean(active);
    if (next === this._shortcutsActive) return;
    this._shortcutsActive = next;
    this._stopShortcutsHeartbeat();
    if (next) {
      this.setShortcutsScan(true).catch(() => {});
      this._shortcutsHeartbeat = setInterval(() => {
        if (this._shortcutsActive && !this._stopped && !this._authBlocked) {
          this.setShortcutsScan(true).catch(() => {});
        }
      }, 8000);
    } else {
      this.setShortcutsScan(false).catch(() => {});
    }
  }

  _stopShortcutsHeartbeat() {
    if (this._shortcutsHeartbeat) {
      clearInterval(this._shortcutsHeartbeat);
      this._shortcutsHeartbeat = null;
    }
  }

  refreshShortcuts() {
    return this._postAction('/api/shortcuts/refresh', {});
  }

  async triggerShortcut(req, action = 'open') {
    if (action !== 'open' && action !== 'close') throw new TypeError('Invalid shortcut action');
    // Older hosts ignore the action field on /trigger. Use a distinct route for Close.
    const path = action === 'close' ? '/api/shortcuts/close' : '/api/shortcuts/trigger';
    return this._postAction(path, {
      action,
      worldRevision: req.worldRevision,
      worldId: req.worldId,
      instanceGuid: Number(req.instanceGuid) || 0,
      entityIndex: Number(req.entityIndex ?? -1),
      entityVersion: Number(req.entityVersion) || 0,
      kind: Number(req.kind) || 0,
      isReusable: Boolean(req.isReusable),
    });
  }

  // ---- Updates & Language ----

  getUpdaterStatus() {
    return this._fetchJson('/api/updater/status');
  }

  checkUpdates(channel = 'all') {
    return this._postAction('/api/updater/check', { channel });
  }

  setUpdateSource(source) {
    return this._postAction('/api/updater/source', { source });
  }

  applyTrainerUpdate() {
    return this._postAction('/api/updater/apply-trainer', {});
  }

  applyZhUpdate(allowWait = true) {
    return this._postAction('/api/updater/apply-zh', { allowWait: Boolean(allowWait) });
  }

  cancelZhUpdate() {
    return this._postAction('/api/updater/cancel-zh', {});
  }

  setGameDir(gameDir) {
    return this._postAction('/api/updater/game-dir', { gameDir: String(gameDir || '') });
  }

  hotReloadZhPatch() {
    return this._postAction('/api/zh-patch/hot-reload', {});
  }

  setServerLang(lang) {
    return this._postAction('/api/lang', { lang: lang === 'en' ? 'en' : 'zh' });
  }

  // ---- Diagnostics ----

  async fetchDiagnosticsLog() {
    const url = `${this.apiBase}/api/diagnostics/log`;
    const connectionId = this._connectionId;
    const res = await fetch(url, {
      method: 'GET',
      headers: this._buildHeaders(false),
      cache: 'no-store',
    });

    if (connectionId !== this._connectionId) throw new Error('Connection changed');
    if (res.status === 401) {
      this._authBlocked = true;
      this._setConnectionState('auth');
      this._emit('auth-required', { path: '/api/diagnostics/log', status: 401 });
      const err = new Error('PIN required or invalid');
      err.status = 401;
      err.authRequired = true;
      throw err;
    }

    if (!res.ok) {
      let msg = `HTTP ${res.status}`;
      try {
        const raw = await res.text();
        if (raw) {
          try {
            const parsed = JSON.parse(raw);
            msg = parsed.error || parsed.message || msg;
          } catch {
            msg = raw.slice(0, 200);
          }
        }
      } catch {
        // ignore read error
      }
      const err = new Error(msg);
      err.status = res.status;
      throw err;
    }

    const text = await res.text();
    if (connectionId !== this._connectionId) throw new Error('Connection changed');

    const now = new Date();
    const pad = (n) => String(n).padStart(2, '0');
    const fallbackName = `nrfw_diag_${now.getFullYear()}${pad(now.getMonth() + 1)}${pad(now.getDate())}_${pad(now.getHours())}${pad(now.getMinutes())}${pad(now.getSeconds())}.log`;
    let filename = fallbackName;
    const cd = res.headers.get('Content-Disposition') || '';
    const utf8Match = cd.match(/filename\*\s*=\s*UTF-8''([^;]+)/i);
    const plainMatch = cd.match(/filename\s*=\s*(?:"([^"]+)"|([^;\s]+))/i);
    if (utf8Match && utf8Match[1]) {
      try {
        filename = decodeURIComponent(utf8Match[1].trim());
      } catch {
        filename = utf8Match[1].trim();
      }
    } else if (plainMatch) {
      filename = (plainMatch[1] || plainMatch[2] || '').trim() || fallbackName;
    }
    filename = filename.replace(/[\\/:*?"<>|\r\n]+/g, '_') || fallbackName;

    return { text, filename };
  }

  // ---- v0.4.0 Finley, Whispers, World, QoL, Forge & Presets ----

  async getFinleyCatalog(force = false) {
    if (!force && this.finleyCatalog) return this.finleyCatalog;
    const data = await this._fetchJson('/api/catalog/finley');
    alignLegacyMapCatalog(data, data?.spots);
    this.finleyCatalog = data;
    return data;
  }

  async getWhisperCatalog(force = false) {
    if (!force && this.whisperCatalog) return this.whisperCatalog;
    const data = await this._fetchJson('/api/catalog/whispers');
    alignLegacyMapCatalog(data, data?.whispers);
    this.whisperCatalog = data;
    return data;
  }

  async getPresets() {
    const data = await this._fetchJson('/api/presets');
    this.presets = Array.isArray(data?.presets) ? data.presets : [];
    return data;
  }

  // ---- Unified Gear Forge 2.0 Presets (shared with Win32 designs.json) ----

  async getForgePresets() {
    const data = await this._fetchJson('/api/forge/presets');
    this.forgePresets = Array.isArray(data?.presets) ? data.presets : [];
    return data;
  }

  saveForgePreset(preset) {
    return this._postAction('/api/forge/presets', preset || {});
  }

  importForgePresets(presets, merge = true) {
    return this._postAction('/api/forge/presets', {
      presets: Array.isArray(presets) ? presets : [],
      merge: Boolean(merge),
    });
  }

  deleteForgePreset(id) {
    return this._postAction('/api/forge/presets/delete', { id: String(id ?? '') });
  }

  restockVendors() {
    return this._postAction('/api/finley/restock', {});
  }

  relocateFinley(spotIndex) {
    return this._postAction('/api/finley/relocate', { spotIndex: Number(spotIndex) });
  }

  teleportFinley() {
    return this._postAction('/api/finley/teleport', {});
  }

  refreshWhispers() {
    return this._postAction('/api/whispers/refresh', {});
  }

  unlockAllWhispers() {
    return this._postAction('/api/whispers/unlock-all', {});
  }

  teleportWhisper(catalogIndex) {
    return this._postAction('/api/whispers/teleport', { catalogIndex: Number(catalogIndex) });
  }

  finishDanos() {
    return this._postAction('/api/world/danos-finish', {});
  }

  cleansePestilence(worldRevision) {
    const body = worldRevision !== undefined ? { worldRevision } : {};
    return this._postAction('/api/world/cleanse-pestilence', body);
  }

  setWorldTime(payload) {
    return this._postAction('/api/world/time', payload || {});
  }

  setWorldWeather(payload) {
    return this._postAction('/api/world/weather', payload || {});
  }

  setQol(patch) {
    return this._postAction('/api/qol', patch || {});
  }

  forgeItem(req) {
    const payload = { ...(req || {}) };
    if (Array.isArray(payload.affixes)) {
      payload.affixes = payload.affixes.map((af) => ({
        guid: String(af.guid ?? '0'),
        exaltStacks: Number(af.exaltStacks ?? af.exalt ?? 0) || 0,
        level: Number(af.level) || 10,
      }));
    }
    return this._postAction('/api/inventory/forge', payload);
  }

  savePreset(preset) {
    return this._postAction('/api/presets/save', preset);
  }

  deletePreset(id) {
    return this._postAction('/api/presets/delete', { id: String(id ?? '') });
  }

  applyPreset(req) {
    return this._postAction('/api/presets/apply', req || {});
  }

  // ---- Loadouts (Build Presets / One-Click Swap) ----

  async getLoadouts() {
    const data = await this._fetchJson('/api/loadouts');
    this.loadouts = Array.isArray(data?.loadouts) ? data.loadouts : [];
    return data;
  }

  async saveLoadout({ name, id } = {}) {
    const payload = { name: String(name ?? '').trim() };
    if (id !== undefined && id !== null && String(id).trim() !== '') {
      payload.id = String(id).trim();
    }
    const data = await this._postAction('/api/loadouts/save', payload);
    if (Array.isArray(data?.loadouts)) {
      this.loadouts = data.loadouts;
    }
    return data;
  }

  applyLoadout({ revision, id } = {}) {
    const rev = revision !== undefined && revision !== null
      ? Number(revision)
      : Number(this.lastSnapshot?.worldRevision);
    return this._postAction('/api/loadouts/apply', {
      revision: rev,
      id: String(id ?? ''),
    });
  }

  async deleteLoadout(arg = {}) {
    const id = typeof arg === 'object' && arg !== null ? arg.id : arg;
    const data = await this._postAction('/api/loadouts/delete', { id: String(id ?? '') });
    if (Array.isArray(data?.loadouts)) {
      this.loadouts = data.loadouts;
    }
    return data;
  }
}
