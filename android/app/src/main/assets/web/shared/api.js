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

import { initSprites, setSpriteMap } from './sprites.js';
import { t } from './i18n.js';

const PIN_STORAGE_KEY = 'nrfw_pin';
export const PERSONAL_TOGGLES = Object.freeze([
  'lockHp', 'lockStamina', 'infiniteFocus', 'invincible', 'invisible', 'infiniteDurability',
]);

const NON_GAME_ACTIONS = new Set([
  '/api/inventory/refresh', '/api/shortcuts/scan', '/api/shortcuts/refresh',
  '/api/updater/check', '/api/zh-patch/hot-reload', '/api/lang',
  '/api/whispers/refresh', '/api/presets/save', '/api/presets/delete',
]);

export function itemTarget(item) {
  return { refIndex: item.refIndex, refVersion: item.refVersion, expectedGuid: String(item.itemGuid),
    worldRevision: item.worldRevision };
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
  const stats = raw.stats ?? raw.hasStatsAndDurability ?? (gear || cat === 12 || !!(live.hasStats || live.hasDurability || live.hasEnchantment));
  const enchantable = raw.enchantable ?? raw.isEnchantable ?? (gear || !!live.hasEnchantment);
  const stackable = !stats && !live.hasWeapon && (raw.stackable ?? raw.isStackable ?? (item?.maxStack == null || item.maxStack > 1));
  const maxRarity = raw.maxRarity ?? raw.maxSafeForcedRarity ?? (enchantable ? 2 : -1);
  const potential = raw.potential ?? raw.usesPotential ?? (gear && cat !== 6 && !item?.isUnique);
  return {
    stackable, enchantable, stats, potential, maxRarity,
    canSetRarity: enchantable && !item?.isUnique && maxRarity > 0,
    links: raw.links ?? raw.canAddFusionLinks ?? (potential && cat !== 1),
    sockets: raw.sockets ?? raw.canHaveSockets ?? (gear && cat !== 6),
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
  return [snapshot.worldRevision, snapshot.realmWriteAllowed, snapshot.shortcutsRevision, snapshot.shortcutBridgeReady,
          snapshot.shortcuts?.length, snapshot.shortcuts?.[0]?.worldId].join(':');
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
    this.catalogsLoaded = false;

    this.lastSnapshot = null;
    this.info = null;
    this.connectionState = 'connecting'; // 'connecting' | 'sse' | 'polling' | 'auth' | 'offline'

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
    if (next !== this.apiBase) this.disconnect();
    this.apiBase = next;
    initSprites(this.apiBase, this.assetBase || this.apiBase);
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

  _buildHeaders(hasBody = false) {
    const headers = {};
    if (hasBody) {
      headers['Content-Type'] = 'application/json';
    }
    if (this.pin) {
      headers['X-NRFW-Pin'] = this.pin;
    }
    return headers;
  }

  _withPinQuery(url) {
    if (!this.pin) return url;
    const sep = url.includes('?') ? '&' : '?';
    return `${url}${sep}pin=${encodeURIComponent(this.pin)}`;
  }

  async _fetchJson(path, options = {}) {
    const method = options.method || 'GET';
    const hasBody = options.body !== undefined;
    const url = `${this.apiBase}${path}`;
    const connectionId = this._connectionId;
    const res = await fetch(url, {
      method,
      headers: {
        ...this._buildHeaders(hasBody),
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
      if (path === '/api/presets/save') body = normalizePreset(body);
      if (!NON_GAME_ACTIONS.has(path)) {
        const snap = this.lastSnapshot;
        if (!snap?.writeAllowed || !Number.isSafeInteger(snap.worldRevision) || snap.worldRevision <= 0) {
          const err = new Error(snap?.writeAllowed === false
            ? snap.statusMessage : 'Read only · 请连接新版修改器 / Connect to an updated trainer');
          err.status = 409;
          throw err;
        }
        if (!snap.realmWriteAllowed && (path === '/api/shortcuts/trigger' || path === '/api/shortcuts/close' ||
            path === '/api/qol' || path.startsWith('/api/world/') || path.startsWith('/api/finley/') ||
            path.startsWith('/api/whispers/') ||
            (path === '/api/toggles' && Object.keys(body).some(k => k !== 'worldRevision' && !PERSONAL_TOGGLES.includes(k))))) {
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
      if (!err.authRequired) {
        this._emit('error', err);
        const messages = {
          free_upgrades_unavailable: t('F7 暂不可用，请进入受支持的离线单人王国', 'F7 unavailable. Enter a supported offline realm.'),
          qol_toggle_unavailable: t('该功能当前不可用，请进入离线单人王国', 'Unavailable in current realm state'),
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
    if (state === 'auth' || state === 'offline') {
      this.lastSnapshot = null;
      this._toggleInputs.clear();
    }
    this.connectionState = state;
    if (state === 'offline' || state === 'auth') {
      // Drop the old controls and modal targets even when SSE stops abruptly.
      this._emit('snapshot', { connected: false, inWorld: false, worldRevision: null,
        writeAllowed: false, realmWriteAllowed: false, classInsights: [], bagItems: [], shortcuts: [], toggles: {} });
    }
    this._emit('status', { state, snapshot: this.lastSnapshot, info: this.info });
  }

  async getInfo() {
    const info = await this._fetchJson('/api/info');
    this.info = info;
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
            if (g && g.enchantment && g.enchantment.guid !== undefined) {
              g.enchantment.guid = String(g.enchantment.guid);
            }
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

  connectSSE() {
    this._stopped = false;
    this._authBlocked = false;
    this._closeEventSource();
    this._stopPolling();
    this._clearSseRetry();

    if (typeof EventSource === 'undefined') {
      this._startPolling();
      return;
    }

    const url = this._withPinQuery(`${this.apiBase}/api/events`);
    try {
      const es = new EventSource(url);
      this._eventSource = es;

      es.addEventListener('open', () => {
        if (this._stopped || this._eventSource !== es) return;
        this._sseRetryDelay = 1500;
        this._stopPolling();
        this._setConnectionState('sse');
      });

      es.addEventListener('snapshot', (ev) => {
        if (this._stopped || this._eventSource !== es) return;
        this._setConnectionState('sse');
        try {
          this._handleSnapshot(JSON.parse(ev.data));
        } catch (err) {
          console.error('[TrainerApiClient] bad snapshot SSE JSON:', err);
        }
      });

      es.addEventListener('vitals', (ev) => {
        if (this._stopped || this._eventSource !== es) return;
        this._setConnectionState('sse');
        try {
          this._handleVitals(JSON.parse(ev.data));
        } catch (err) {
          console.error('[TrainerApiClient] bad vitals SSE JSON:', err);
        }
      });

      es.addEventListener('error', () => {
        if (this._stopped || this._eventSource !== es) return;
        this._closeEventSource();
        if (this._authBlocked) return;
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
    if (this._stopped || this._authBlocked) return;
    const delay = this._sseRetryDelay;
    this._sseRetryDelay = Math.min(this._sseRetryDelay * 1.5, 10000);
    this._sseRetryTimer = setTimeout(() => {
      if (this._stopped || this._authBlocked) return;
      this.connectSSE();
    }, delay);
  }

  _startPolling() {
    if (this._pollTimer || this._stopped || this._authBlocked) return;
    this._setConnectionState('polling');

    let inFlight = false;
    const tick = async () => {
      if (inFlight) return;
      if (this._stopped || this._authBlocked) {
        this._stopPolling();
        return;
      }
      inFlight = true;
      try {
        const snap = await this._fetchJson('/api/snapshot');
        if (this._pollTimer !== timer || this._stopped || this._authBlocked) return;
        this._setConnectionState('polling');
        this._handleSnapshot(snap);
      } catch (err) {
        if (this._pollTimer !== timer || this._stopped) return;
        if (err.authRequired) {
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
      (s?.connected === true && s.inWorld === true && s.freeUpgradesAvailable === true));
    const hint = restoring ? t('正在还原费用，请暂停交易', 'Restoring costs. Pause purchases.')
      : starting ? t('正在核验，再按一次取消', 'Checking realm. Press again to cancel.')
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
      ...req,
      targetGuid: String(req.targetGuid ?? '0'),
    };
    return this._postAction('/api/inventory/transform', payload);
  }

  editItemStats(req) {
    return this._postAction('/api/inventory/edit-stats', req || {});
  }

  editItemAffixes(req) {
    const payload = { ...(req || {}) };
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

  checkUpdates() {
    return this._postAction('/api/updater/check', {});
  }

  hotReloadZhPatch() {
    return this._postAction('/api/zh-patch/hot-reload', {});
  }

  setServerLang(lang) {
    return this._postAction('/api/lang', { lang: lang === 'en' ? 'en' : 'zh' });
  }

  // ---- v0.4.0 Finley, Whispers, World, QoL, Forge & Presets ----

  async getFinleyCatalog(force = false) {
    if (!force && this.finleyCatalog) return this.finleyCatalog;
    const data = await this._fetchJson('/api/catalog/finley');
    this.finleyCatalog = data;
    return data;
  }

  async getWhisperCatalog(force = false) {
    if (!force && this.whisperCatalog) return this.whisperCatalog;
    const data = await this._fetchJson('/api/catalog/whispers');
    this.whisperCatalog = data;
    return data;
  }

  async getPresets() {
    const data = await this._fetchJson('/api/presets');
    this.presets = Array.isArray(data?.presets) ? data.presets : [];
    return data;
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
}
