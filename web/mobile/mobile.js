/*
 * ============================================================================
 * Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
 * NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
 * Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
 *                    https://pan.quark.cn/s/f2975fac53da
 * Free non-commercial sharing & derivative works are permitted ONLY if 100%
 * free with full MoonKnight / Venompool888 attribution preserved. Commercial
 * use, monetization, resale, paid bundling, or removing author attribution
 * (manually or via automated/AI tools) is strictly prohibited.
 * See LICENSE and NOTICE in the repository root.
 * ============================================================================
 */

import {
  AUTHOR_DISPLAY,
  FREEWARE_BANNER_ZH,
  FREEWARE_BANNER_EN,
  FOOTER_STAMP_ZH,
  FOOTER_STAMP_EN,
  UPDATES_COPYRIGHT_ZH,
  UPDATES_COPYRIGHT_EN,
  GITHUB_URL,
  QUARK_TRAINER_URL,
  QUARK_ZH_URL,
} from '../shared/provenance.js';
import {
  initSprites,
  spriteUrl,
  itemIconUrl,
  classIconUrl,
} from '../shared/sprites.js';
import {
  getLang,
  setLang,
  t,
  weatherReadout,
  rarityName,
  itemCatName,
  affixTypeName,
  shortcutKindShort,
  shortcutKindLong,
  compassDirection,
  countNonZeroGuids,
  formatHeightDelta,
  formatLoadoutUpdatedAt,
  loadoutCountsLabel,
  loadoutHandLabel,
  loadoutSwapState,
  BAG_FILTER_TABS,
  matchesBagFilter,
  soundToggleLabel,
  soundToggleToast,
  exportLog,
  exportLogOk,
  exportLogCopied,
  exportLogFail,
} from '../shared/i18n.js';
import {
  TrainerApiClient,
  TRENCH_MAP_SCALE,
  canEditRealm,
  canSetWeatherPreset,
  frameLabel,
  inBlackTrench,
  PERSONAL_TOGGLES,
  itemCapabilities,
  itemTarget,
  canUseShortcut,
  onActiveMap,
  projectActiveMap,
  shortcutViewKey,
} from '../shared/api.js';
import { createRateControls } from '../shared/rates.js';
import { ISOLA_MAP_PROJECTION } from '../shared/isola.js';
import { inventoryTabs, wornSlots, emptyWornSlot, handKey } from '../shared/worn.js';
import { CLIENT_VERSION, normalizeVersion, formatVersionBadge } from '../shared/version.js';

// ==================== CONSTANTS & HELPERS ====================
const HOST_STORAGE_KEY = 'nrfw_host_override';
const KEEP_SCREEN_KEY = 'nrfw_keep_screen_on';
const PAGE_SIZE = 60;
const MAX_AFFIXES = 6;
const TOGGLE_KEYS = [...PERSONAL_TOGGLES, 'freeUpgrades'];
const QOL_KEYS = [
  'infinitePoise',
  'ignoreItemReqs',
  'forceTornDrops',
  'losslessFishing',
  'rareOnlyFishing',
  'instagib',
  'weightless',
];

const RARITY_COLORS = ['#CBC3B6', '#74B2FA', '#C484F8', '#E6B458'];
const RARITY_BG_SPRITES = ['SlotBgNormal', 'SlotBgMagical', 'SlotBgPlagued', 'SlotBgUnique'];

const SHORTCUT_KIND_COLORS = {
  1: '#E5C07B', 2: '#E5C07B',
  3: '#DEBE78',
  4: '#6CB4FF', 12: '#6CB4FF',
  9: '#C88AFF',
  5: '#56B6C2', 6: '#56B6C2', 7: '#56B6C2', 8: '#56B6C2', 11: '#56B6C2',
  10: '#E09060',
};

const AFFIX_TYPE_COLORS = {
  2: '#E06C75',
  3: '#61AFEF',
  4: '#EEC264',
  5: '#56B6C2',
  6: '#98C379',
};

const FINLEY_RING_CIRCUMFERENCE = 2 * Math.PI * 44;
const PREFERS_REDUCED_MOTION = typeof window !== 'undefined'
  && typeof window.matchMedia === 'function'
  && window.matchMedia('(prefers-reduced-motion: reduce)').matches;

const $ = (id) => document.getElementById(id);

function el(tag, className, text) {
  const node = document.createElement(tag);
  if (className) node.className = className;
  if (text !== undefined && text !== null) node.textContent = String(text);
  return node;
}

function clamp(val, min, max) {
  const n = Number(val);
  if (!Number.isFinite(n)) return min;
  return Math.max(min, Math.min(max, n));
}

function clampInt(val, min, max, fallback = min) {
  const n = Math.trunc(Number(val));
  if (!Number.isFinite(n)) return fallback;
  return Math.max(min, Math.min(max, n));
}

function setImgSrc(img, url) {
  if (!img) return;
  if (url) {
    img.src = url;
    img.hidden = false;
  } else {
    img.removeAttribute('src');
    img.hidden = true;
  }
}

function clearNode(node) {
  while (node && node.firstChild) node.removeChild(node.firstChild);
}

function formatDuration(sec) {
  const s = Math.max(0, Math.floor(Number(sec) || 0));
  const h = Math.floor(s / 3600);
  const m = Math.floor((s % 3600) / 60);
  const r = s % 60;
  const pad = (v) => String(v).padStart(2, '0');
  return h > 0 ? `${pad(h)}:${pad(m)}:${pad(r)}` : `${pad(m)}:${pad(r)}`;
}

function safeAndroidBridge() {
  const br = typeof window !== 'undefined' ? window.AndroidBridge : null;
  return br && typeof br === 'object' ? br : null;
}

function isAndroidApp() {
  try {
    const br = safeAndroidBridge();
    return Boolean(br && typeof br.isAndroidApp === 'function' && br.isAndroidApp());
  } catch {
    return false;
  }
}

function getClientVersion() {
  try {
    if (typeof window !== 'undefined' && window.NRFW_CLIENT_VERSION) {
      const injected = normalizeVersion(window.NRFW_CLIENT_VERSION);
      if (injected) return injected;
    }
    const br = safeAndroidBridge();
    if (br && typeof br.getVersionName === 'function') {
      const nativeVer = normalizeVersion(br.getVersionName());
      if (nativeVer) return nativeVer;
    }
  } catch {
    // ignore
  }
  return normalizeVersion(CLIENT_VERSION) || CLIENT_VERSION;
}

function playSfx(kind, opts) {
  try {
    if (typeof window !== 'undefined' && window.NrfwSfx && typeof window.NrfwSfx.play === 'function') {
      window.NrfwSfx.play(kind, opts);
    }
  } catch {
    // ignore
  }
}

function haptic(type = 'click') {
  try {
    if (typeof window !== 'undefined' && window.AndroidSfx && typeof window.AndroidSfx.haptic === 'function') {
      return;
    }
    const br = safeAndroidBridge();
    if (br && typeof br.haptic === 'function') {
      br.haptic(type);
    }
  } catch {
    // ignore
  }
}

function syncSfxButton() {
  const btn = $('btn-sfx-toggle');
  if (!btn) return;
  const on = typeof window !== 'undefined' && window.NrfwSfx ? window.NrfwSfx.isEnabled() : true;
  const label = soundToggleLabel(on);
  btn.setAttribute('aria-pressed', on ? 'true' : 'false');
  btn.setAttribute('aria-label', label);
  btn.title = label;
}

function getInitialApiBase() {
  if (typeof window !== 'undefined' && window.NRFW_API_BASE) {
    return String(window.NRFW_API_BASE);
  }
  if (!isAndroidApp()) {
    try {
      const saved = localStorage.getItem(HOST_STORAGE_KEY);
      if (saved && /^https?:\/\//i.test(saved)) return saved;
    } catch {
      // ignore
    }
  }
  return (typeof window !== 'undefined' && window.location && window.location.origin) || '';
}

function splitGold(totalCopper) {
  const c = Math.max(0, Math.trunc(Number(totalCopper) || 0));
  return {
    gold: Math.floor(c / 10000),
    silver: Math.floor((c % 10000) / 100),
    copper: c % 100,
  };
}

function matchesShortcutType(filterId, kind) {
  const k = Number(kind) || 0;
  switch (Number(filterId)) {
    case 1: return k === 1 || k === 2;
    case 2: return k === 3;
    case 3: return k === 4 || k === 9 || k === 12;
    case 4: return k === 5 || k === 6 || k === 7 || k === 8 || k === 11;
    case 5: return k === 10;
    default: return true;
  }
}

function splitSearchTokens(raw) {
  return String(raw || '')
    .toLowerCase()
    .split(/\s+/)
    .filter(Boolean);
}

function matchesTokens(text, tokens) {
  if (!tokens.length) return true;
  const hay = String(text || '').toLowerCase();
  for (const tk of tokens) {
    if (!hay.includes(tk)) return false;
  }
  return true;
}

// ==================== APP STATE ====================
const api = new TrainerApiClient({
  apiBase: getInitialApiBase(),
  assetBase: typeof window !== 'undefined' ? window.NRFW_ASSET_BASE || '' : '',
  clientVersion: getClientVersion(),
  clientKind: isAndroidApp() ? 'android-companion' : 'mobile-web',
  enforceVersionMatch: true,
});

function officialAssetUrl(spriteName) {
  const fromMap = spriteUrl(spriteName);
  if (fromMap) return fromMap;
  const base = (api.apiBase || api.assetBase || '').replace(/\/+$/, '');
  return `${base}/api/asset/${encodeURIComponent(spriteName)}`;
}

async function mobileFetchJson(path, options = {}) {
  if (api._versionBlocked) {
    const err = new Error('Version mismatch');
    err.status = 426;
    err.versionMismatch = true;
    err.mismatch = api.versionMismatch;
    throw err;
  }
  const method = options.method || 'GET';
  const hasBody = options.body !== undefined;
  const headers = api._buildHeaders ? api._buildHeaders(hasBody, !options.skipVersionHeaders) : {};
  if (!api._buildHeaders) {
    if (hasBody) headers['Content-Type'] = 'application/json';
    const pin = api.getPin();
    if (pin) headers['X-NRFW-Pin'] = pin;
  }
  const url = `${(api.apiBase || '').replace(/\/+$/, '')}${path}`;
  const res = await fetch(url, {
    method,
    headers,
    body: hasBody ? JSON.stringify(options.body) : undefined,
    cache: 'no-store',
  });
  if (res.status === 401) {
    showToast(t('需要输入有效 PIN 码', 'Valid PIN required'), 'error');
    const err = new Error('PIN required');
    err.authRequired = true;
    throw err;
  }
  let data = null;
  const txt = await res.text();
  if (txt) {
    try { data = JSON.parse(txt); } catch { data = { ok: res.ok, raw: txt }; }
  }
  if (res.status === 426) {
    const mismatch = {
      compatible: false,
      mobileVersion: normalizeVersion(data?.clientVersion || getClientVersion()),
      trainerVersion: normalizeVersion(data?.serverVersion ?? ''),
      outdatedSide: data?.outdatedSide || 'unknown',
      targetVersion: normalizeVersion(data?.serverVersion || data?.clientVersion || getClientVersion()),
    };
    api._tripVersionMismatch?.(mismatch);
    const err = new Error((data && (data.message || data.error)) || 'Version mismatch');
    err.status = 426;
    err.versionMismatch = true;
    err.mismatch = mismatch;
    err.data = data;
    throw err;
  }
  if (!res.ok) {
    const err = new Error((data && (data.error || data.message)) || `HTTP ${res.status}`);
    err.status = res.status;
    err.data = data;
    throw err;
  }
  return data;
}

// Share revision binding, realm checks and errors with the desktop web client.
async function mobilePostAction(path, body = {}, okMsg = '') {
  const res = await api._postAction(path, body);
  if (okMsg && res?.ok !== false) showToast(okMsg, 'ok');
  return res;
}

async function notifyRequest(request, message) {
  await request;
  showToast(message, 'ok');
}

const state = {
  activeTab: 'core',
  android: isAndroidApp(),
  versionMismatch: null,
  switchingHostFromMismatch: false,
  keepScreenOn: false,
  lastActionSeqSeen: -1,
  worldRevision: null,
  lastBagRevRendered: -1,
  lastShortcutView: null,
  lastTelemetrySig: '',
  lastClassesSig: '',
  lastCapsSig: '',
  lastLangRendered: getLang(),

  // Telemetry & QoL
  telemetryExpanded: false,
  speedSliderTimer: null,
  parrySliderTimer: null,

  // Trailing delta ghost bars
  ghosts: {
    hp: { ratio: 0, timer: null },
    stam: { ratio: 0, timer: null },
    focus: { ratio: 0, timer: null },
  },

  // Inventory filters
  bagFilterId: 0,
  bagSearch: '',
  selectedBagRef: null,
  bagRefreshPending: false,
  bagRefreshTimer: null,

  // Shortcuts & 2D Radar
  scViewMode: 'radar', // 'radar' | 'finley' | 'list'
  showMarkers: true,
  finderSpot: -1,
  scCoreOnly: false,
  scClosedOnly: false,
  scTypeFilter: 0,
  scRadius: 0,
  scSearch: '',
  scCardNodes: new Map(),
  scByKey: new Map(),
  scRefreshPending: false,
  scRefreshStartedAt: 0,
  scRefreshStartScanSeq: -1,
  scRefreshTimer: null,
  radarRange: 50,
  radarShowMap: (() => {
    try { return localStorage.getItem('nrfw_radar_map') !== '0'; } catch { return true; }
  })(),
  radarSelectedKey: '',
  radarSweepAngle: 0,
  radarRafId: 0,
  radarLastTs: 0,
  poseTarget: { valid: false, x: 0, y: 0, z: 0, yaw: 0, hasYaw: false },
  poseSmooth: { valid: false, x: 0, y: 0, z: 0, yaw: 0, hasYaw: false },
  lastMoveSample: { valid: false, x: 0, z: 0 },

  // Finley & World catalogs / runtime state
  finleyCatalog: null,
  whispersCatalog: null,
  mapProj: ISOLA_MAP_PROJECTION,
  finleyOffersExpanded: false,
  finleyCountdownBaseSec: -1,
  finleyCountdownAtMs: 0,
  finleyTickTimer: null,
  lastOffersSig: '',
  lastInsetSig: '',
  lastDanosSig: '',
  lastWorldRev: -1,

  // Interactive Map state
  mapLayers: { finley: true, whispers: true, plague: true, hero: true },
  mapZoom: 1.0,
  mapPanX: 0,
  mapPanY: 0,
  mapTrench: false,
  mapTrenchNeedsFrame: false,
  mapViewOverride: null, // null = auto, true = trench, false = surface
  lastHeroInTrench: false,
  mapFollowHero: true,
  mapAutoZoomed: false,
  mapLastTs: 0,
  mapImages: {},
  mapPinsHitbox: [],
  mapRafId: 0,
  mapPinchDist: 0,
  mapPinchZoomStart: 1,
  mapPinchMidXStart: 0,
  mapPinchMidYStart: 0,
  mapPinchPanXStart: 0,
  mapPinchPanYStart: 0,
  mapPointers: new Map(),
  mapDragStart: null,
  mapDragged: false,
  mapLastTapMs: 0,

  // Presets
  presets: [],
  forgePresets: [],
  presetsLoaded: false,
  presetsTargetItem: null, // BagItem when opened from inspector

  // Loadouts
  lastLoadoutsSig: '',
  pendingDeleteLoadoutId: '',
  pendingDeleteLoadoutTimer: null,
  pendingOverwriteLoadoutId: '',
  pendingOverwriteLoadoutTimer: null,
  loadoutBusy: false,

  // Item Inspector draft (Gear Forge 2.0 Parity)
  freeMode: false,
  forgeRules: null,
  inspItem: null,
  inspAffixesDraft: [],
  inspFacetDraft: { guid: '0', level: 1, exaltStacks: 0 },
  inspGemsDraft: [],
  inspRunesDraft: [],
  mobSelectedRuneSlot: 0,
  mobGemSearch: '',
  mobRuneSearch: '',

  // Spawner sheet
  spawnerMode: 'give',
  spawnerFilterId: 0,
  spawnerWeaponClass: -1,
  spawnerCharClass: -1,
  spawnerSearch: '',
  spawnerPage: 1,
  spawnerSelectedGuid: '',

  // Affix picker sheet
  affixTarget: null,
  affixTypeFilter: -1,
  affixSearch: '',
  affixPage: 1,

  // Updater info
  updaterStatus: null,
};

// ==================== TOASTS ====================
function showToast(message, tone = 'info', opts = {}) {
  const region = $('toast-region');
  if (!region || !message) return;
  const item = el('div', 'toast-item', message);
  if (tone === 'error') item.classList.add('is-error');
  if (tone === 'ok') item.classList.add('is-ok');
  region.appendChild(item);
  while (region.children.length > 3) {
    region.removeChild(region.firstChild);
  }
  if (!opts.silentSfx) {
    if (tone === 'error') playSfx('error');
    else if (tone === 'ok') playSfx('success', { haptic: false });
  }
  setTimeout(() => {
    if (item.parentNode === region) region.removeChild(item);
  }, 2600);
}

// ==================== DIALOG LIGHT-DISMISS FALLBACK ====================
function installDialogLightDismissFallback() {
  for (const dialog of document.querySelectorAll('dialog.bottom-sheet')) {
    dialog.addEventListener('close', () => {
      playSfx('sheetClose', { haptic: false });
    });
  }
  if ('closedBy' in HTMLDialogElement.prototype) return;
  const outside = (e, dialog) => {
    const r = dialog.getBoundingClientRect();
    return e.clientX < r.left || e.clientX > r.right || e.clientY < r.top || e.clientY > r.bottom;
  };
  for (const dialog of document.querySelectorAll('dialog[closedby="any"]')) {
    let pressedOutside = false;
    dialog.addEventListener('pointerdown', (e) => {
      pressedOutside = outside(e, dialog);
    });
    dialog.addEventListener('pointerup', (e) => {
      if (pressedOutside && outside(e, dialog)) dialog.close();
      pressedOutside = false;
    });
  }
}

function openSheet(dialogId, opts = {}) {
  const d = $(dialogId);
  if (!d || d.open) return;
  if (!opts.silent) playSfx('sheetOpen', { haptic: false });
  d.showModal();
}

function closeSheet(dialogId) {
  const d = $(dialogId);
  if (!d || !d.open) return;
  d.close();
}

// ==================== SPRITE INITIALIZATION ====================
function applyStaticSprites() {
  setImgSrc($('brand-logo'), spriteUrl('LogoHorizontal'));

  setImgSrc($('img-cur-gold'), spriteUrl('CurrencyGold'));
  setImgSrc($('img-cur-silver'), spriteUrl('CurrencySilver'));
  setImgSrc($('img-cur-copper'), spriteUrl('CurrencyBronze'));
  setImgSrc($('img-cur-crucible'), spriteUrl('CurrencyCrucible'));

  setImgSrc($('img-bag-search'), spriteUrl('IconSearch'));
  setImgSrc($('img-sc-search'), spriteUrl('IconSearch'));
  setImgSrc($('img-spawner-search'), spriteUrl('IconSearch'));
  setImgSrc($('img-affix-search'), spriteUrl('IconSearch'));

  // 5-Tab Bottom Navigation Icons
  setImgSrc($('nav-icon-core'), spriteUrl('NavTabStats'));
  setImgSrc($('nav-icon-finley'), officialAssetUrl('NavTabFinley'));
  setImgSrc($('nav-icon-inventory'), spriteUrl('NavTabInventory'));
  setImgSrc($('nav-icon-shortcuts'), spriteUrl('NavTabShortcuts'));
  setImgSrc($('nav-icon-updates'), spriteUrl('NavTabSettings'));

  // Official Painterly Assets (Finley / World / Time / Map)
  setImgSrc($('finder-portrait'), officialAssetUrl('FinleyPortrait'));
  setImgSrc($('img-finley-portrait'), officialAssetUrl('FinleyPortrait'));
  setImgSrc($('img-finley-ornament'), officialAssetUrl('DanosImageOrnament'));
  setImgSrc($('img-finley-clock'), officialAssetUrl('TimeClockGlyph'));
  setImgSrc($('img-map-backdrop'), officialAssetUrl('MapAtmosphereBackdrop'));
  setImgSrc($('img-tod-dawn'), officialAssetUrl('TimeDawn'));
  setImgSrc($('img-tod-noon'), officialAssetUrl('TimeDay'));
  setImgSrc($('img-tod-dusk'), officialAssetUrl('TimeDusk'));
  setImgSrc($('img-tod-night'), officialAssetUrl('TimeNight'));
  setImgSrc($('img-plague-icon'), officialAssetUrl('PlagueZoneIcon'));
  setImgSrc($('img-danos-portrait'), officialAssetUrl('DanosPortrait'));
  setImgSrc($('img-presets-star'), officialAssetUrl('MapPinStar'));
  setImgSrc($('img-forge-studio-icon'), officialAssetUrl('ExaltedTierCrest'));

  setImgSrc($('img-attr-emblem'), spriteUrl('IconPlagueSkull'));
  setImgSrc($('img-attr-ornament'), spriteUrl('OrnamentTopCentre'));
  setImgSrc($('img-attr-divider'), spriteUrl('DividerWicked'));
  setImgSrc($('img-gem-socket'), spriteUrl('GemSocketEmpty'));
  setImgSrc($('insp-eq-badge'), spriteUrl('SlotEquippedBadge'));

  preloadMapImages();
}

const mobileWhisperTintCache = new Map();
const MOBILE_WHISPER_COLORS = {
  fastTravel: '#F6DF1E',
  activated: '#FAF8F2',
  locked: '#78726A',
};

function getTintedWhisperCanvas(variant) {
  const img = state.mapImages.IconWhisperSwirl;
  if (!img || !img.complete || img.naturalWidth <= 0) return null;
  if (mobileWhisperTintCache.has(variant)) return mobileWhisperTintCache.get(variant);
  const color = MOBILE_WHISPER_COLORS[variant] || MOBILE_WHISPER_COLORS.locked;
  const c = document.createElement('canvas');
  c.width = img.naturalWidth;
  c.height = img.naturalHeight;
  const cx = c.getContext('2d');
  if (!cx) return null;
  cx.drawImage(img, 0, 0);
  cx.globalCompositeOperation = 'multiply';
  cx.fillStyle = color;
  cx.fillRect(0, 0, c.width, c.height);
  cx.globalCompositeOperation = 'destination-in';
  cx.drawImage(img, 0, 0);
  cx.globalCompositeOperation = 'source-over';
  mobileWhisperTintCache.set(variant, c);
  return c;
}

function getMobileWhisperLiveMap(snap) {
  const wsLive = Array.isArray(snap?.whispers) ? snap.whispers : [];
  return new Map(wsLive.map((w) => [Number(w.catalogIndex), w]));
}

function resolveNearestFastTravelWhisper(spot, snap) {
  const res = { whisper: null, live: null, distance: 0, fastTravelVerified: false, noneFastTravelUnlocked: false };
  if (!spot) return res;
  const wCat = (state.whispersCatalog && Array.isArray(state.whispersCatalog.whispers)) ? state.whispersCatalog.whispers : [];
  if (!wCat.length) return res;
  const wLive = getMobileWhisperLiveMap(snap);
  let liveKnown = false;
  for (const lw of wLive.values()) {
    if (lw.unlockStateKnown) { liveKnown = true; break; }
  }
  if (!liveKnown) {
    if (spot.nearestWhisperId) {
      const fb = wCat.find((w) => Number(w.id) === Number(spot.nearestWhisperId));
      if (fb) {
        res.whisper = fb;
        res.live = wLive.get(Number(fb.catalogIndex)) || null;
        const bothSurf = !spot.isUnderground && !spot.isInterior && !fb.isUnderground && !fb.isInterior;
        const bothUg = spot.isUnderground && spot.isInterior && fb.isUnderground && fb.isInterior;
        if (bothSurf || bothUg) res.distance = Math.hypot(spot.x - fb.x, spot.z - fb.z);
      }
    }
    return res;
  }
  const isFT = (wp) => Boolean(wLive.get(Number(wp.catalogIndex))?.fastTravelUnlocked);
  const pickBest = (pred, ax, az) => {
    let best = null;
    let bestD = Infinity;
    for (const wp of wCat) {
      if (!isFT(wp) || !pred(wp)) continue;
      const d = Math.hypot(wp.x - ax, wp.z - az);
      if (d < bestD) { bestD = d; best = wp; }
    }
    return best ? { wp: best, d: bestD } : null;
  };
  const isSurfaceW = (wp) => !wp.isUnderground && !wp.isInterior && isSurfaceUv(wp.mapU, wp.mapV);
  if (spot.isUnderground && spot.isInterior) {
    const ug = pickBest((wp) => wp.isUnderground && wp.isInterior, spot.x, spot.z);
    if (ug) return { whisper: ug.wp, live: wLive.get(Number(ug.wp.catalogIndex)) || null, distance: ug.d, fastTravelVerified: true, noneFastTravelUnlocked: false };
    const sac = pickBest(isSurfaceW, 225.59, 150.72);
    if (sac) return { whisper: sac.wp, live: wLive.get(Number(sac.wp.catalogIndex)) || null, distance: 0, fastTravelVerified: true, noneFastTravelUnlocked: false };
  } else if (spot.isInterior && !spot.isUnderground) {
    const ent = spot.nearestWhisperId ? wCat.find((w) => Number(w.id) === Number(spot.nearestWhisperId)) : null;
    const ax = ent ? ent.x : spot.x;
    const az = ent ? ent.z : spot.z;
    const sf = pickBest(isSurfaceW, ax, az);
    if (sf) return { whisper: sf.wp, live: wLive.get(Number(sf.wp.catalogIndex)) || null, distance: 0, fastTravelVerified: true, noneFastTravelUnlocked: false };
  } else {
    const sf = pickBest(isSurfaceW, spot.x, spot.z);
    if (sf) return { whisper: sf.wp, live: wLive.get(Number(sf.wp.catalogIndex)) || null, distance: sf.d, fastTravelVerified: true, noneFastTravelUnlocked: false };
  }
  const any = pickBest(() => true, spot.x, spot.z);
  if (any) return { whisper: any.wp, live: wLive.get(Number(any.wp.catalogIndex)) || null, distance: 0, fastTravelVerified: true, noneFastTravelUnlocked: false };
  return { whisper: null, live: null, distance: 0, fastTravelVerified: true, noneFastTravelUnlocked: true };
}

function preloadMapImages() {
  const names = [
    'MapIsolaSacra',
    'MapBlackTrench',
    'MapPlayerArrow',
    'IconWhisperSwirl',
    'FinleyPortraitPin',
    'FinleyMapPin',
    'WhisperUnlockedIcon',
    'WhisperLockedIcon',
    'PlagueZoneIcon',
  ];
  for (const name of names) {
    const url = officialAssetUrl(name);
    if (!url) continue;
    if (state.mapImages[name] && state.mapImages[name].src === url) continue;
    const img = new Image();
    img.decoding = 'async';
    img.onload = () => {
      if (name === 'IconWhisperSwirl') mobileWhisperTintCache.clear();
      if (state.activeTab === 'finley') drawWorldMap();
      if (state.activeTab === 'shortcuts' && state.scViewMode !== 'list') drawRadarCompass();
    };
    img.src = url;
    state.mapImages[name] = img;
    if (name === 'IconWhisperSwirl') {
      const dot = $('finley-nearest-whisper-dot');
      if (dot) {
        dot.style.maskImage = `url("${url}")`;
        dot.style.webkitMaskImage = `url("${url}")`;
      }
    }
  }
}

// ==================== I18N STATIC LABELS ====================
function applyTranslations() {
  const en = getLang() === 'en';
  document.documentElement.lang = en ? 'en' : 'zh-CN';
  $('btn-lang-toggle').textContent = en ? '中文' : 'EN';
  syncSfxButton();
  $('label-pc-link').textContent = 'PC';
  $('freeware-ribbon-text').textContent = t(FREEWARE_BANNER_ZH, FREEWARE_BANNER_EN);

  // 5-Tab Bottom Nav
  $('nav-lbl-core').textContent = t('核心', 'Core');
  $('nav-lbl-finley').textContent = t('世界', 'World');
  $('nav-lbl-inventory').textContent = t('物品', 'Items');
  $('nav-lbl-shortcuts').textContent = t('小地图', 'Minimap');
  $('nav-lbl-updates').textContent = t('更多', 'More');

  // Tab 1: Core & Combat
  $('title-vitals').textContent = t('角色状态', 'Vitals');
  $('lbl-hp').textContent = t('生命 HP', 'HP');
  $('lbl-stamina').textContent = t('耐力 STAM', 'Stamina');
  $('lbl-focus').textContent = t('专注 FOCUS', 'Focus');
  $('lbl-telemetry-title').textContent = t('实时战斗属性', 'Combat Telemetry');
  $('btn-telemetry-expand').textContent = state.telemetryExpanded ? t('收起 ▴', 'Less ▴') : t('详情 ▾', 'More ▾');
  $('btn-core-basic').textContent = t('生存与锻造', 'Survival');
  $('btn-core-extra').textContent = t('扩展功能', 'Extras');
  $('title-toggles').textContent = t('基础开关', 'Basic controls');
  $('lbl-tgl-hp').textContent = t('锁血', 'Lock HP');
  $('lbl-tgl-stam').textContent = t('无限耐力', 'Inf Stamina');
  $('lbl-tgl-focus').textContent = t('无限专注', 'Inf Focus');
  $('lbl-tgl-invinc').textContent = t('无敌', 'Invincible');
  $('lbl-tgl-invis').textContent = t('隐身', 'Invisible');
  $('lbl-tgl-dura').textContent = t('无限耐久', 'Inf Durability');
  $('lbl-tgl-free-upgrades').textContent = t('装备升级、附魔与达诺斯建造免费', 'Free gear upgrades, enchants & Danos projects');
  $('title-qol').textContent = t('小键盘 1–7', 'Num 1–7');
  $('hint-qol').textContent = t('离线单人 · 自动还原', 'Offline solo · Auto-restore');
  $('lbl-qol-poise').textContent = t('霸体 / 无限韧性', 'Infinite Poise');
  $('hint-qol-poise').textContent = t('防硬直', 'Uninterruptible');
  $('lbl-qol-item-reqs').textContent = t('无视装备需求', 'Ignore Item Reqs');
  $('hint-qol-item-reqs').textContent = t('免等级/属性', 'Any level/stat');
  $('lbl-qol-torn-drops').textContent = t('必掉撕裂战利品', 'Force Torn Drops');
  $('hint-qol-torn-drops').textContent = t('强制掉落', 'Guaranteed');
  $('lbl-qol-fish-lossless').textContent = t('无损钓鱼', 'Lossless Fishing');
  $('hint-qol-fish-lossless').textContent = t('永不断线', 'Never snap');
  $('lbl-qol-fish-rare').textContent = t('必出稀有鱼', 'Rare Fishing');
  $('hint-qol-fish-rare').textContent = t('垂钓增强', 'Rare catches');
  $('lbl-qol-instagib').textContent = t('一击必杀 ⚠', 'Instagib ⚠');
  $('hint-qol-instagib').textContent = t('慎用 · 仅单人离线', 'Caution · Solo only');
  if ($('lbl-qol-weightless')) $('lbl-qol-weightless').textContent = t('轻盈无负重', 'Weightless Load');
  if ($('hint-qol-weightless')) $('hint-qol-weightless').textContent = t('负重归零 · 轻盈翻滚', 'Zero load · Light roll');
  for (const [i, key] of QOL_KEYS.entries()) {
    const input = $(`qol-${key}`);
    const hint = input ? input.closest('.m3-toggle-tile')?.querySelector('.toggle-key') : null;
    if (hint) hint.textContent = `Num ${i + 1} · ${hint.textContent}`;
  }
  $('lbl-qol-speed').textContent = t('移速倍率', 'Move Speed');
  if ($('lbl-qol-parry')) $('lbl-qol-parry').textContent = t('弹反窗口倍率 (1.0–3.0×)', 'Parry Window (1.0–3.0×)');
  if ($('lbl-qol-gather')) $('lbl-qol-gather').textContent = t('采集掉落倍率 (1–10×)', 'Gather Drops (1–10×)');
  if ($('lbl-qol-exp')) $('lbl-qol-exp').textContent = t('经验获取倍率 (1–10×)', 'XP Gain (1–10×)');
  if ($('lbl-qol-insight')) $('lbl-qol-insight').textContent = t('职业洞察倍率 (1–10×)', 'Class Insight (1–10×)');
  if ($('badge-qol-gather-scope')) $('badge-qol-gather-scope').textContent = t('仅单人', 'Solo only');
  if ($('badge-qol-exp-scope')) $('badge-qol-exp-scope').textContent = t('个人 · 联机可用', 'Personal · Co-op OK');
  if ($('badge-qol-insight-scope')) $('badge-qol-insight-scope').textContent = t('个人 · 联机可用', 'Personal · Co-op OK');
  $('title-level').textContent = t('等级', 'Level');
  $('btn-lvl-apply').textContent = t('应用', 'Set');
  $('title-cerim').textContent = t('塞利姆核心', 'Cerim Core');
  $('btn-cerim-apply').textContent = t('应用', 'Set');
  if ($('btn-cerim-unlock-all')) $('btn-cerim-unlock-all').textContent = t('全部解锁', 'Unlock All');
  if ($('hint-cerim-unlock-all')) {
    $('hint-cerim-unlock-all').textContent = t(
      '仅解锁公开商店(39)+Boss脓液(9)核心，排除隐藏/阵营核心，保留已装备与当前核心数（重进游戏按已获取减去已花费重算）',
      'Unlocks 39 shop + 9 Boss Ichor cores (excludes hidden/faction), preserves equipped cores & current currency (reload recomputes from earned minus spent)'
    );
  }
  if ($('title-loadouts')) $('title-loadouts').textContent = t('配装方案', 'Build Loadouts');
  if ($('btn-loadouts-refresh')) $('btn-loadouts-refresh').textContent = t('刷新', 'Refresh');
  if ($('lbl-lo-hand')) $('lbl-lo-hand').textContent = t('主手', 'Hand');
  if ($('lbl-lo-cores')) $('lbl-lo-cores').textContent = t('核心', 'Cores');
  if ($('lbl-lo-runes')) $('lbl-lo-runes').textContent = t('符文', 'Runes');
  if ($('lbl-lo-traits')) $('lbl-lo-traits').textContent = t('特质', 'Traits');
  if ($('lbl-loadout-name')) $('lbl-loadout-name').textContent = t('配装名称', 'Loadout name');
  if ($('input-loadout-name')) $('input-loadout-name').placeholder = t('输入配装名称（如：暗影镰刀）…', 'Loadout name (e.g. Shadow Scythe)…');
  if ($('btn-loadout-save')) $('btn-loadout-save').textContent = t('保存当前', 'Save Current');
  renderLoadouts(api.lastSnapshot);
  $('title-classes').textContent = t(`职业领悟 (${api.classes.length || 24})`, `Class Insights (${api.classes.length || 24})`);
  $('btn-classes-add-all').textContent = '+10k';
  $('btn-classes-unlock-all').textContent = t('全部解锁', 'Unlock All');
  $('lbl-active-class').textContent = t('当前职业', 'Active Class');

  // Tab 2: Finley & World
  $('lbl-btn-finley-restock').textContent = t('一键补货 (全部商人)', 'Restock All Vendors');
  $('lbl-btn-finley-teleport').textContent = t('传送至芬利', 'Warp to Finley');
  $('lbl-btn-finley-relocate').textContent = t('查看/切换点位 (7)', 'All Spots (7)');
  $('lbl-finley-offers').textContent = t('易物与库存商品', 'Barter Offers & Stock');
  $('btn-finley-offers-toggle').textContent = state.finleyOffersExpanded ? t('收起 ▴', 'Hide ▴') : t('展开 ▾', 'Show ▾');
  $('title-world-map').textContent = state.mapTrench
    ? t('黑沟渠 · 酒窖地图', 'Black Trench Map')
    : t('圣地岛世界地图', 'Isola Sacra Map');
  $('chip-layer-finley').textContent = t('芬利', 'Finley');
  $('chip-layer-whispers').textContent = t('低语', 'Whispers');
  $('chip-layer-plague').textContent = t('瘟疫', 'Plague');
  $('chip-layer-hero').textContent = t('角色', 'Hero');
  const trenchChip = $('chip-layer-trench');
  if (trenchChip) trenchChip.textContent = t('黑沟渠', 'Trench');
  $('map-hint-pill').textContent = t('双指缩放 · 拖动 · 点击标记', 'Pinch · Drag · Tap Pin');
  $('lbl-map-inset').textContent = t('地下 / 室内', 'Underground / Interiors');
  $('title-world-ctrl').textContent = t('世界与环境控制', 'World Controls');
  $('lbl-world-tod').textContent = t('时间段', 'Time of Day');
  $('lbl-clock-pause').textContent = t('暂停时钟', 'Pause Clock');
  $('lbl-tod-dawn').textContent = t('黎明', 'Dawn');
  $('lbl-tod-noon').textContent = t('正午', 'Noon');
  $('lbl-tod-dusk').textContent = t('黄昏', 'Dusk');
  $('lbl-tod-night').textContent = t('深夜', 'Night');
  $('lbl-world-weather').textContent = t('动态天气', 'Weather');
  $('btn-w-auto').textContent = t('自动', 'Auto');
  $('btn-w-clear').textContent = t('晴朗', 'Clear');
  $('btn-w-rain').textContent = t('小雨', 'Rain');
  $('btn-w-storm').textContent = t('雷暴', 'Storm');
  $('btn-w-fog').textContent = t('浓雾', 'Fog');
  $('btn-w-plague').textContent = t('疫穹', 'Plague');
  $('btn-w-snow').textContent = t('雪天', 'Snow');
  $('btn-w-heavy-rain').textContent = t('暴雨', 'Heavy Rain');
  $('lbl-danos-title').textContent = t('达诺斯建造项目', 'Danos Projects');
  $('btn-danos-finish').textContent = t('一键完成', 'Finish All');
  if ($('btn-cleanse-pestilence')) $('btn-cleanse-pestilence').textContent = t('一键消除灾地', 'Cleanse');
  if ($('plague-cleanse-note')) {
    $('plague-cleanse-note').textContent = t(
      '仅消除灾地状态与词缀，已刷新怪物可能仍存在',
      'Clears outbreak status & affixes; spawned enemies may remain'
    );
  }
  $('btn-unlock-whispers').textContent = t('解锁全部低语', 'Unlock Whispers');
  $('btn-restock-all-vendors').textContent = t('全部商人补货', 'Restock Vendors');

  // Tab 3: Items & Forge
  $('btn-crucible-1k').textContent = t('+1k 微光种子', '+1k Seed');
  $('btn-toggle-currency-edit').textContent = t('精确编辑', 'Edit');
  $('lbl-edit-g').textContent = t('金', 'Gold');
  $('lbl-edit-s').textContent = t('银', 'Silver');
  $('lbl-edit-c').textContent = t('铜', 'Copper');
  $('btn-cur-gold-set').textContent = t('设', 'Set');
  $('lbl-edit-crucible').textContent = t('幽光辉种', 'Gloamseed');
  $('btn-cur-crucible-set').textContent = t('设', 'Set');
  $('lbl-open-presets-title').textContent = t('流派预设与极品锻造', 'Build Presets & God-Roll');
  $('lbl-open-presets-sub').textContent = t('内置 4 套毕业模板 + 自定义配装一键发放/锻造', '4 meta templates + saved builds in 1 tap');
  const fTitle = $('lbl-open-forge-title');
  const fSub = $('lbl-open-forge-sub');
  if (fTitle) fTitle.textContent = t('装备定制工坊 (原版UI)', 'Gear Forge Studio (In-Game UI)');
  if (fSub) fSub.textContent = t('官方纹理检视卡 · 符文/宝石/融合/词条全合规定制', 'Official tooltip textures · runes, gems, fusion & affixes');
  const fLink = $('link-open-forge-studio');
  if (fLink) {
    const base = (api.apiBase || '').replace(/\/+$/, '');
    const pin = api.getPin();
    fLink.href = `${base}/forge${pin ? `?pin=${encodeURIComponent(pin)}` : ''}`;
  }
  $('input-bag-search').placeholder = t('搜索背包物品…', 'Search bag items…');
  $('btn-unlock-recipes').textContent = t('一键全解锁', 'Unlock All');
  $('lbl-fab-spawn').textContent = api.lastSnapshot?.writeAllowed ? t('刷装备', 'Spawn') : t('物品图鉴', 'Item catalog');
  $('inv-empty').textContent = t('暂无匹配的背包物品', 'No matching bag items');

  // Tab 4: Shortcuts & Radar
  $('title-radar').textContent = t('小地图', 'Minimap');
  $('btn-trigger-nearest').textContent = t('开启最近', 'Open Nearest');
  $('btn-sc-mode-list').textContent = t('捷径列表', 'List');
  $('btn-sc-mode-radar').textContent = t('捷径', 'Shortcuts');
  $('btn-sc-mode-finley').textContent = t('芬利查找', 'Find Finley');
  $('lbl-map-markers').textContent = t('显示捷径', 'Markers');
  renderFinderSpots();
  $('lbl-radar-range').textContent = t('量程', 'Range');
  const mapToggleLbl = $('lbl-radar-map-toggle');
  if (mapToggleLbl) mapToggleLbl.textContent = t('显示地图', 'Show Map');
  if ($('lbl-world-sub-finley')) $('lbl-world-sub-finley').textContent = t('芬利与世界', 'Finley & World');
  if ($('lbl-world-sub-finley-sc')) $('lbl-world-sub-finley-sc').textContent = t('芬利与世界', 'Finley & World');
  if ($('lbl-world-sub-shortcuts')) $('lbl-world-sub-shortcuts').textContent = t('附近捷径', 'Shortcuts');
  if ($('lbl-world-sub-shortcuts-sc')) $('lbl-world-sub-shortcuts-sc').textContent = t('附近捷径', 'Shortcuts');
  if ($('lbl-lg-closed')) $('lbl-lg-closed').textContent = t('未开', 'Closed');
  if ($('lbl-lg-open')) $('lbl-lg-open').textContent = t('已开', 'Open');
  if ($('lbl-lg-reuse')) $('lbl-lg-reuse').textContent = t('可重复', 'Reuse');
  if ($('lbl-lg-lock')) $('lbl-lg-lock').textContent = t('锁定', 'Lock');
  $('radar-target-empty').textContent = t('轻点雷达亮点或下方卡片以选中并操控机关', 'Tap a radar blip or card below to inspect & trigger');
  $('input-sc-search').placeholder = t('搜索区域或机关…', 'Search zone or shortcut…');
  $('sc-empty').textContent = t('附近没有符合条件的捷径', 'No matching shortcuts nearby');

  // Tab 5: More
  $('title-conn').textContent = t('连接与诊断', 'Connection & Diagnostics');
  $('btn-open-conn-sheet').textContent = t('配置 / PIN', 'Setup / PIN');
  $('lbl-conn-api').textContent = t('API 地址', 'API Base');
  $('lbl-conn-host').textContent = t('电脑主机', 'PC Host');
  $('lbl-conn-port').textContent = t('动态端口', 'Dynamic Port');
  $('lbl-conn-mdns').textContent = t('mDNS 发现', 'mDNS Service');
  $('lbl-conn-pin').textContent = t('PIN 验证', 'PIN Auth');
  $('lbl-conn-ver').textContent = t('服务端版本', 'Server Version');
  $('lbl-conn-diag').textContent = t('附加诊断', 'Attach Diagnostics');
  $('lbl-caps-title').textContent = t('引擎能力状态', 'Engine Capabilities');
  $('lbl-conn-endpoints').textContent = t('局域网 / VPN 端点', 'LAN / VPN Endpoints');
  if ($('btn-export-diag-log')) $('btn-export-diag-log').textContent = t(...exportLog);
  $('lbl-keep-screen').textContent = t('保持屏幕常亮', 'Keep Screen On');
  $('btn-updates-open-hub').textContent = t('打开原生局域网发现页', 'Open Native LAN Hub');
  $('title-updater').textContent = t('版本与汉化补丁', 'Updates & ZH Patch');
  $('btn-check-updates').textContent = t('检查更新', 'Check');
  $('lbl-upd-trainer').textContent = t('修改器版本', 'Trainer Version');
  $('lbl-upd-zh').textContent = t('汉化补丁', 'ZH Patch');
  $('lbl-upd-msg').textContent = t('状态', 'Status');
  $('btn-hot-reload-zh').textContent = t('热重载汉化补丁 (F9)', 'Hot-Reload ZH Patch (F9)');
  $('link-github').textContent = 'GitHub';
  $('link-quark-trainer').textContent = t('夸克修改器', 'Quark Trainer');
  $('link-quark-zh').textContent = t('夸克汉化', 'Quark ZH');
  $('link-github').href = GITHUB_URL;
  $('link-quark-trainer').href = QUARK_TRAINER_URL;
  $('link-quark-zh').href = QUARK_ZH_URL;

  $('title-attr').textContent = t('作者与免费声明', 'Author & License');
  $('attr-author').textContent = AUTHOR_DISPLAY;
  $('attr-banner').textContent = t(FREEWARE_BANNER_ZH, FREEWARE_BANNER_EN);
  $('attr-copy').textContent = t(UPDATES_COPYRIGHT_ZH, UPDATES_COPYRIGHT_EN);
  $('attr-stamp').textContent = t(FOOTER_STAMP_ZH, FOOTER_STAMP_EN);

  // Sheets
  $('sheet-item-title').textContent = t('物品详情', 'Item Inspector');
  $('lbl-insp-stats').textContent = t('基础属性', 'Item Stats');
  $('lbl-insp-count').textContent = t('数量', 'Quantity');
  $('lbl-insp-level').textContent = t(`等级 (1–${state.freeMode ? 40 : 34})`, `Level (1–${state.freeMode ? 40 : 34})`);
  $('lbl-insp-rarity').textContent = t('品质', 'Rarity');
  $('btn-insp-save-stats').textContent = t('保存属性', 'Save Stats');
  $('btn-insp-repair').textContent = t('满耐久', 'Repair');
  $('btn-insp-transform').textContent = t('替换模板', 'Replace Template');
  $('btn-insp-open-forge').textContent = t('极品锻造', 'God-Roll');
  if ($('lbl-mob-free-mode')) $('lbl-mob-free-mode').textContent = t('深度自由模式', 'Deep Free Mode');
  if ($('lbl-insp-adv-summary')) $('lbl-insp-adv-summary').textContent = t('高级底材（生成等级 / 种子 / 耐久）', 'Advanced Base (CreationLv / Seed / Durability)');
  if ($('lbl-insp-clvl')) $('lbl-insp-clvl').textContent = t('生成等级', 'Creation Lv');
  if ($('lbl-insp-seed')) $('lbl-insp-seed').textContent = t('种子', 'Seed');
  if ($('lbl-insp-dur')) $('lbl-insp-dur').textContent = t('自定义耐久', 'Durability');
  if ($('btn-insp-save-adv')) $('btn-insp-save-adv').textContent = t('应用高级底材', 'Apply Advanced');
  if ($('btn-mob-gems-max')) $('btn-mob-gems-max').textContent = t('全满级', 'Max All');
  if ($('btn-mob-gems-clear')) $('btn-mob-gems-clear').textContent = t('清空', 'Clear');
  if ($('input-mob-gem-search')) $('input-mob-gem-search').placeholder = t('搜索 21 系宝石…', 'Search 21 gem families…');
  if ($('btn-insp-save-gems')) $('btn-insp-save-gems').textContent = t('保存宝石镶嵌', 'Save Gems');
  if ($('btn-mob-runes-unlock')) $('btn-mob-runes-unlock').textContent = t('全解锁', 'Unlock All');
  if ($('btn-mob-runes-clear')) $('btn-mob-runes-clear').textContent = t('清空', 'Clear');
  if ($('input-mob-rune-search')) $('input-mob-rune-search').placeholder = t('搜索符文插入选中槽位…', 'Search rune for selected slot…');
  if ($('btn-insp-save-runes')) $('btn-insp-save-runes').textContent = t('保存符文改动', 'Save Runes');
  if ($('lbl-spawn-clear-runes')) $('lbl-spawn-clear-runes').textContent = t('替换武器时清理不兼容符文 (#23)', 'Clear incompatible runes on weapon replace (#23)');
  if ($('btn-mob-preset-export')) $('btn-mob-preset-export').textContent = t('导出 JSON', 'Export JSON');
  if ($('btn-mob-preset-import')) $('btn-mob-preset-import').textContent = t('导入 JSON', 'Import JSON');
  $('lbl-insp-potential').textContent = t('潜能与镶孔', 'Potential & Sockets');
  $('lbl-pot-sockets').textContent = t('潜能孔', 'Pot. Sockets');
  $('lbl-pot-extra').textContent = t('额外孔', 'Extra Slots');
  $('lbl-pot-links').textContent = t('融合链 (0–2)', 'Fusion Links (0–2)');
  $('lbl-pot-stored').textContent = t('存储潜能', 'Stored Pot.');
  $('btn-insp-save-pot').textContent = t('应用潜能与孔位', 'Apply Potential');
  $('btn-affix-max-all').textContent = t('全部拉满', 'Max All');
  $('btn-affix-add').textContent = t('+ 词缀', '+ Affix');
  $('btn-insp-save-affixes').textContent = t('保存词缀改动', 'Save Affixes');

  $('sheet-spawner-title').textContent = state.spawnerMode === 'transform'
    ? t('替换物品模板（非幻化，属性与重量会变化）', 'Replace Item Template (replaces stats & weight; not transmog)')
    : t(`物品刷取 (${api.items.length || 2246})`, `Item Spawner (${api.items.length || 2246})`);
  $('input-spawner-search').placeholder = t('搜索物品名/GUID…', 'Search item name / GUID…');
  $('lbl-spawn-qty').textContent = t('数量', 'Qty');
  $('lbl-spawn-lvl').textContent = t('等级(0保持)', 'Lvl(0=keep)');
  $('lbl-spawn-rar').textContent = t('品质', 'Rarity');
  $('btn-spawn-give').textContent = t('发放到背包', 'Grant to Bag');
  $('btn-spawn-transform').textContent = t('替换物品模板（非幻化）', 'Replace Item Template');

  const affixCount = api.affixes.length || '—';
  $('sheet-affix-title').textContent = t(`词缀库 (${affixCount})`, `Affix Library (${affixCount})`);
  $('input-affix-search').placeholder = t('搜索词缀名称…', 'Search affix name…');

  $('sheet-conn-title').textContent = t('连接与 PIN 验证', 'Connection & PIN');
  $('conn-sheet-desc').textContent = t(
    '请输入电脑端修改器显示的局域网连接 PIN 码。',
    'Enter the LAN PIN displayed in the PC trainer.'
  );
  $('lbl-sheet-pin').textContent = t('访问 PIN (留空清除)', 'Access PIN (blank to clear)');
  $('input-sheet-pin').placeholder = t('例如 4321', 'e.g. 4321');
  $('lbl-sheet-host').textContent = t('服务器地址 (仅浏览器模式)', 'Server URL (browser mode)');
  $('btn-sheet-conn-save').textContent = t('保存并重新连接', 'Save & Reconnect');
  $('btn-sheet-conn-clear-pin').textContent = t('清除 PIN', 'Clear PIN');
  $('btn-sheet-open-hub').textContent = t('原生发现页', 'Native Hub');
  if ($('lbl-sheet-access-mode')) {
    $('lbl-sheet-access-mode').textContent = t('权限模式', 'Access Mode');
    $('btn-mode-readonly').textContent = t('只读', 'Read-Only');
    $('btn-mode-default').textContent = t('默认', 'Auto');
    $('btn-mode-risk').textContent = t('风险', 'Risk');
    $('access-mode-hint').textContent = t(
      '默认按会话判断权限。风险模式下，37072 和 37081 的 F7 仍限本地单人，风险自负。',
      'Auto checks each session. Use Risk Mode at your own risk. On 37072 and 37081, F7 still requires local solo play.',
    );
    $('dialog-risk-title').textContent = t('启用风险模式？', 'Enable Risk Mode?');
    $('dialog-risk-desc').textContent = t(
      '风险模式会放宽联机或未确认会话的写入限制。在 37072 和 37081 中，F7 仍限本地单人王国。启用后可能导致联机不同步、回滚、掉线、崩溃或存档异常，风险由玩家自行承担。重启修改器后恢复默认。',
      'Risk Mode relaxes write restrictions in co-op or unverified sessions. On builds 37072 and 37081, F7 still requires a local solo realm. Risk Mode can cause desync, rollbacks, disconnects, crashes, or save corruption. You assume all risk. Restarting the trainer restores the default mode.',
    );
    $('btn-risk-cancel').textContent = t('取消', 'Cancel');
    $('btn-risk-confirm').textContent = t('风险自负并启用', 'Assume Risk & Enable');
  }

  $('sheet-presets-title').textContent = t('流派预设与极品锻造', 'Presets & God-Roll Forge');
  $('input-preset-name').placeholder = t('输入新预设名称…', 'Preset name…');
  $('btn-preset-save-current').textContent = t('存当前装备', 'Save Item');
  $('sheet-finley-spots-title').textContent = t('芬利全部出没点位', 'All Finley Spots');

  syncSpawnRarity(api.itemsByGuid.get(state.spawnerSelectedGuid));

  renderBagCatChips();
  renderSpawnerCatChips();
  renderAffixTypeChips();
  renderShortcutFilterChips();
  updateStatusPill();
  const topPill = $('top-ver-pill');
  if (topPill) topPill.textContent = formatVersionBadge(getClientVersion());
  document.title = `NRFW Open Beta Trainer ${formatVersionBadge(getClientVersion())} — Mobile Companion`;
  if (state.versionMismatch) renderVersionMismatchModal();
  if (api.lastSnapshot) {
    renderVitals(api.lastSnapshot);
    renderFinleyWorld(api.lastSnapshot, true);
    renderClasses(api.lastSnapshot);
    renderBag(api.lastSnapshot, true);
    renderShortcuts(api.lastSnapshot, true);
    renderConnectionInfo();
  }
  if (state.inspItem && $('sheet-item').open) renderInspectorAffixes();
  if ($('sheet-presets').open) renderPresetsList();
  renderUpdaterInfo();
  state.lastLangRendered = getLang();
}

function populateRaritySelect(selectEl, includeAuto, maxRarity) {
  if (!selectEl) return;
  const prev = selectEl.value;
  clearNode(selectEl);
  if (includeAuto) {
    const opt = el('option', '', t('自动/默认', 'Auto'));
    opt.value = '-1';
    selectEl.appendChild(opt);
  }
  const limit = maxRarity >= 0 && maxRarity <= 3 ? maxRarity : 3;
  for (let r = 0; r <= limit; r += 1) {
    const opt = el('option', '', rarityName(r));
    opt.value = String(r);
    selectEl.appendChild(opt);
  }
  if ([...selectEl.options].some((o) => o.value === prev)) selectEl.value = prev;
}

function syncSpawnRarity(item) {
  const select = $('select-spawn-rar');
  select.disabled = !!item?.isUnique;
  if (item?.isUnique) {
    // Keep the automatic grant/transform value even when showing a fixed color.
    const label = item.uniqueRarity == null ? t('自动/默认', 'Auto') : rarityName(item.uniqueRarity);
    select.replaceChildren(new Option(label, '-1'));
  } else {
    populateRaritySelect(select, true, item ? itemCapabilities(item).maxRarity : -1);
  }
}

// ==================== STATUS PILL & CONNECTION ====================
function syncAccessModeButtons(snap) {
  const mode = snap?.accessMode || (snap?.riskModeActive ? 'risk' : snap?.readOnlyForced ? 'readonly' : 'default');
  for (const [id, key] of [['btn-mode-readonly', 'readonly'], ['btn-mode-default', 'default'], ['btn-mode-risk', 'risk']]) {
    const el = $(id);
    if (el) el.setAttribute('aria-pressed', mode === key ? 'true' : 'false');
  }
}

function updateStatusPill() {
  const pill = $('btn-status-pill');
  const txt = $('status-text');
  const snap = api.lastSnapshot;
  pill.classList.remove('is-online', 'is-waiting', 'is-mismatch', 'is-risk');
  syncAccessModeButtons(snap);

  if (api.connectionState === 'version-mismatch') {
    txt.textContent = t('版本不匹配', 'Version Mismatch');
    pill.classList.add('is-mismatch');
  } else if (api.connectionState === 'auth') {
    txt.textContent = t('需PIN', 'PIN');
    pill.classList.add('is-waiting');
  } else if (api.connectionState === 'offline') {
    txt.textContent = t('离线', 'Offline');
  } else if (snap && snap.riskModeActive) {
    txt.textContent = snap.demoMode ? t('演示·风险', 'DEMO·Risk') : t('风险', 'Risk');
    pill.classList.add('is-risk');
  } else if (snap && snap.readOnlyForced) {
    txt.textContent = snap.demoMode ? t('演示·只读', 'DEMO·RO') : t('只读', 'Read only');
    pill.classList.add('is-waiting');
  } else if (snap && snap.demoMode) {
    txt.textContent = t('演示', 'DEMO');
    pill.classList.add('is-waiting');
  } else if (snap && snap.connected && snap.inWorld) {
    txt.textContent = snap.coopAvailable ? t('实验性联机', 'Experimental co-op') + ' · P' + snap.localPlayer
      : snap.writeAllowed ? t('单人', 'Solo') : t('只读', 'Read only');
    pill.classList.add(snap.writeAllowed || snap.coopAvailable ? 'is-online' : 'is-waiting');
  } else if (snap && snap.connected) {
    txt.textContent = t('加载中', 'Loading');
    pill.classList.add('is-waiting');
  } else if (api.connectionState === 'sse' || api.connectionState === 'polling') {
    txt.textContent = t('等待游戏', 'Waiting');
    pill.classList.add('is-waiting');
  } else {
    txt.textContent = t('连接中', 'Connecting');
  }
}

function describeAttachDiagnostics(snap) {
  if (!snap) return null;
  const code = Number(snap.attachError);
  const win32 = Number(snap.lastAttachWin32Error) || 0;
  const detail = typeof snap.attachDiagnosticDetail === 'string' ? snap.attachDiagnosticDetail.trim() : '';
  const hasCode = Number.isFinite(code) && code > 0;
  if (!hasCode && !detail && !win32) return null;
  if (snap.connected && snap.inWorld && (!hasCode || code === 0)) return null;
  if (code === 1 && !detail && !win32) return null;

  const labels = {
    1: t('未找到游戏进程', 'Game process not found'),
    2: t('进程快照枚举失败', 'Process snapshot failed'),
    3: t('进程访问被拒绝 (请以管理员运行修改器)', 'OpenProcess access denied (run trainer as Administrator)'),
    4: t('无法打开游戏进程', 'OpenProcess failed'),
    5: t('进程句柄权限不足或被拦截', 'Process handle stripped or restricted'),
    6: t('未找到游戏核心模块 (GameAssembly)', 'Game module not found'),
    7: t('运行时符号解析失败', 'Runtime resolve failed'),
    8: t('已附加进程，等待进入游戏世界', 'Attached, waiting to enter world'),
  };
  const label = labels[code] || '';
  const parts = [];
  if (detail) parts.push(detail);
  else if (label) parts.push(label);
  if (win32 > 0) parts.push(`Win32=${win32}`);
  if (!parts.length) return null;
  const isError = code === 2 || code === 3 || code === 4 || code === 5 || code === 6 || code === 7 || win32 > 0;
  return { text: parts.join(' · '), isError };
}

function renderCapabilitiesGrid() {
  const grid = $('caps-grid');
  if (!grid) return;
  if (state.activeTab !== 'updates') {
    state.lastCapsSig = '';
    return;
  }
  const caps = (api.info && api.info.capabilities) || {};
  const snap = api.lastSnapshot || {};
  const qol = snap.qol || {};
  const realm = canEditRealm(snap);

  const items = [
    [t('演示', 'DEMO'), Boolean(snap.demoMode || api.info?.demoMode), true],
    [t('F7 免费升级', 'F7 Free'), realm && Boolean(snap.freeUpgradesAvailable), false],
    [t('商人补货', 'Restock'), realm && Boolean(snap.finley?.canRestock || snap.vendorsCanRestock), false],
    [t('解锁低语', 'Whispers'), realm && Boolean(snap.whispersCanUnlockAll), false],
    [t('达诺斯完工', 'Danos'), realm && Boolean(snap.danosCanInstantFinish), false],
    [t('消除灾地', 'Cleanse'), realm && Boolean(snap.pestilence?.cleanseAvailable), false],
    [t('采集倍率', 'Gather×'), realm && Boolean(qol.gatherDropAvailable), false],
    [t('经验倍率', 'XP×'), Boolean(snap.writeAllowed) && Boolean(qol.expMultiplierAvailable), false],
    [t('洞察倍率', 'Insight×'), Boolean(snap.writeAllowed) && Boolean(qol.insightMultiplierAvailable), false],
    [t('昼夜时间', 'Time'), realm && Boolean(snap.realmTime?.writable), false],
    [t('动态天气', 'Weather'), realm && Boolean(snap.weather?.writable), false],
    [t('无限韧性', 'Poise'), realm && Boolean(qol.infinitePoiseAvailable), false],
    [t('无损钓鱼', 'Fishing'), realm && Boolean(qol.losslessFishingAvailable), false],
    [t('轻盈无负重', 'Weightless'), realm && Boolean(qol.weightlessAvailable), false],
    [t('单人秒杀', 'Instagib'), realm && Boolean(qol.instagibAvailable), false],
    [t('配装方案', 'Loadouts'), realm && Boolean(snap.loadoutsAvailable), false],
    [t(`素材 ${caps.spriteCount || 124}`, `Sprites ${caps.spriteCount || 124}`), true, false],
  ];

  const sig = `${getLang()}|${items.map((x) => `${x[0]}:${x[1] ? 1 : 0}`).join(',')}`;
  if (sig === state.lastCapsSig) return;
  state.lastCapsSig = sig;

  clearNode(grid);
  const frag = document.createDocumentFragment();
  for (const [label, ok, isDemo] of items) {
    if (isDemo && !ok) continue;
    const pill = el('span', 'cap-pill', label);
    if (isDemo) pill.classList.add('is-demo');
    else if (ok) pill.classList.add('is-ok');
    frag.appendChild(pill);
  }
  grid.appendChild(frag);
}

function renderConnectionInfo() {
  const apiUrl = api.apiBase || window.location.origin;
  $('val-conn-api').textContent = apiUrl;
  $('val-conn-host').textContent = (api.info && api.info.hostName) || '--';

  let portText = '--';
  if (api.info && Number.isFinite(Number(api.info.port)) && Number(api.info.port) > 0) {
    portText = String(api.info.port);
  } else {
    try {
      const u = new URL(apiUrl);
      if (u.port) portText = u.port;
    } catch { /* ignore */ }
  }
  $('val-conn-port').textContent = portText;
  $('val-conn-mdns').textContent = (api.info && api.info.mdnsService) || '_nrfw-trainer._tcp.local.';

  const pinReq = api.info && api.info.pinRequired;
  const hasPin = Boolean(api.getPin());
  $('val-conn-pin').textContent = pinReq
    ? (hasPin ? t('已配置', 'Configured') : t('需要 PIN', 'Required'))
    : (hasPin ? t('已保存 (可选)', 'Saved (optional)') : t('未启用', 'Off'));
  $('val-conn-ver').textContent = (api.info && api.info.version)
    || (api.lastSnapshot && api.lastSnapshot.version)
    || '--';

  const diagRow = $('row-conn-diag');
  const diagVal = $('val-conn-diag');
  if (diagRow && diagVal) {
    const diag = describeAttachDiagnostics(api.lastSnapshot);
    if (diag) {
      diagVal.textContent = diag.text;
      diagRow.hidden = false;
    } else {
      diagRow.hidden = true;
    }
  }

  renderCapabilitiesGrid();

  const epBox = $('conn-endpoints-box');
  const epList = $('conn-endpoints-list');
  if (epBox && epList) {
    clearNode(epList);
    const eps = (api.info && Array.isArray(api.info.endpoints)) ? api.info.endpoints : [];
    if (!eps.length) {
      epBox.hidden = true;
    } else {
      epBox.hidden = false;
      const frag = document.createDocumentFragment();
      for (const ep of eps) {
        if (!ep || !ep.ip) continue;
        const kind = String(ep.kind || 'other').toLowerCase();
        const row = el('div', 'endpoint-row');
        const left = el('div', 'endpoint-left');
        const badge = el('span', `endpoint-kind kind-${kind === 'lan' || kind === 'vpn' ? kind : 'other'}`, kind.toUpperCase());
        const ipEl = el('span', 'endpoint-ip', String(ep.ip));
        left.appendChild(badge);
        left.appendChild(ipEl);
        row.appendChild(left);
        if (ep.adapterName) row.appendChild(el('span', 'endpoint-adapter', String(ep.adapterName)));
        frag.appendChild(row);
      }
      epList.appendChild(frag);
    }
  }
}

let mobUpdPollTimer = null;

function isMobUpdBusy(phase) {
  return phase === 1 || phase === 5 || phase === 6 || phase === 8 || phase === 9;
}

function ensureMobUpdaterPolling(active) {
  if (active && !mobUpdPollTimer) {
    mobUpdPollTimer = setInterval(refreshUpdaterStatus, 450);
  } else if (!active && mobUpdPollTimer) {
    clearInterval(mobUpdPollTimer);
    mobUpdPollTimer = null;
  }
}

function renderUpdaterInfo() {
  const u = state.updaterStatus;
  if (!u) {
    $('val-upd-trainer').textContent = (api.info && api.info.version) || getClientVersion();
    $('val-upd-zh').textContent = '--';
    $('val-upd-msg').textContent = t('点击检查更新获取最新状态', 'Tap Check for update status');
    return;
  }
  const tr = u.trainer || {};
  const zh = u.zhPatch || {};
  const srcPref = (u.config && u.config.updateSource) || 'auto';
  const useQuark = u.effectiveRoute === 'quark';

  for (const btn of document.querySelectorAll('[data-mob-upd-source]')) {
    btn.setAttribute('aria-pressed', String(btn.dataset.mobUpdSource === srcPref));
  }
  const routeEl = $('val-upd-route');
  if (routeEl) {
    if (srcPref === 'quark') routeEl.textContent = t('已记住偏好：国内夸克网盘（免提取码）', 'Saved: Quark Drive (CN)');
    else if (srcPref === 'github') routeEl.textContent = t('已记住偏好：海外 GitHub 直连', 'Saved: GitHub Direct');
    else if (useQuark) routeEl.textContent = t('自动识别为国内环境，推荐夸克网盘', 'Auto-routed: Quark Drive (CN)');
    else routeEl.textContent = t('自动识别直连就绪，支持一键热更新', 'Auto-routed: GitHub hot-update');
  }

  const curT = tr.localVersion || u.trainerVersion || (api.info && api.info.version) || getClientVersion();
  const latT = tr.remoteVersion || u.latestTrainerVersion || '';
  const updAvailT = Boolean(tr.updateAvailable);
  $('val-upd-trainer').textContent = (latT && latT !== curT)
    ? (updAvailT ? `${curT} → ${latT}` : t(`v${curT}（线上 v${latT}）`, `v${curT} (latest v${latT})`))
    : curT;

  const curZ = zh.localVersion || (zh.zhPatchDetected ? t('已安装', 'Installed') : t('未检测到', 'Not found'));
  const latZ = zh.remoteVersion || '';
  const zhKindNote = zh.updateAvailable
    ? (zh.zhUpdateKind === 1 ? t('（词库热更）', ' (JSON)') : t('（含 core dll）', ' (Core DLL)'))
    : '';
  $('val-upd-zh').textContent = ((latZ && latZ !== zh.localVersion) ? `${curZ} → ${latZ}` : curZ) + zhKindNote;

  const msg = zh.progressStage || tr.progressStage || tr.statusMessage || zh.statusMessage || u.statusMessage || (
    (tr.updateAvailable || zh.updateAvailable)
      ? t('发现新版本', 'Update available')
      : t('已是最新', 'Up to date')
  );
  $('val-upd-msg').textContent = msg;

  const activeItem = (zh.phase === 5 || zh.phase === 6 || zh.phase === 8) ? zh
    : (tr.phase === 5 || tr.phase === 6 || tr.phase === 8 || tr.phase === 9) ? tr : null;
  const progEl = $('mob-upd-prog');
  if (progEl) {
    progEl.hidden = !activeItem;
    if (activeItem) {
      $('mob-upd-prog-stage').textContent = activeItem.progressStage || t('正在更新...', 'Updating...');
      $('mob-upd-prog-pct').textContent = `${activeItem.progressPercent || 0}%`;
      const fill = $('mob-upd-prog-fill');
      fill.style.width = `${Math.max(0, Math.min(100, activeItem.progressPercent || 0))}%`;
      fill.className = `mob-upd-prog-fill${activeItem === zh && zh.zhUpdateKind === 1 ? ' is-emerald' : ''}`;
    }
  }

  const btnTr = $('btn-mob-apply-trainer');
  if (btnTr) {
    const busy = isMobUpdBusy(tr.phase);
    const done = tr.phase === 2 && !tr.updateAvailable;
    if (done) { btnTr.disabled = true; btnTr.textContent = t('修改器已是最新', 'Trainer Latest'); }
    else if (busy) { btnTr.disabled = true; btnTr.textContent = t('更新中...', 'Updating...'); }
    else if (useQuark || !tr.directDownloadReady) {
      btnTr.disabled = !tr.updateAvailable; btnTr.textContent = t('修改器走夸克', 'Trainer (Quark)');
    } else {
      btnTr.disabled = !tr.updateAvailable; btnTr.textContent = t('更新并重启', 'Update & Restart');
    }
  }

  const btnZh = $('btn-mob-apply-zh');
  if (btnZh) {
    const busy = isMobUpdBusy(zh.phase);
    const done = zh.phase === 2 && !zh.updateAvailable;
    if (done) { btnZh.disabled = true; btnZh.textContent = t('汉化已是最新', 'ZH Latest'); }
    else if (busy) { btnZh.disabled = true; btnZh.textContent = t('更新中...', 'Updating...'); }
    else if (useQuark || !zh.directDownloadReady) {
      btnZh.disabled = !zh.updateAvailable; btnZh.textContent = t('汉化走夸克', 'ZH (Quark)');
    } else {
      btnZh.disabled = !zh.updateAvailable;
      btnZh.textContent = zh.zhUpdateKind === 1 ? t('热更汉化词库', 'Hot-Update JSON') : t('更新汉化核心', 'Update ZH Core');
    }
  }

  const dlg = $('mob-dll-dialog');
  if (dlg && dlg.open) {
    const running = Boolean(u.gameRunning);
    const done = zh.phase === 2 && !zh.updateAvailable;
    const busy = zh.phase === 5 || zh.phase === 6 || zh.phase === 8;
    dlg.setAttribute('closedby', busy ? 'none' : 'any');
    $('mob-dll-status').hidden = busy || done;
    $('mob-dll-status').textContent = running
      ? t('检测到游戏正在运行 (NoRestForTheWicked.exe)', 'Game running (NoRestForTheWicked.exe)')
      : t('游戏已关闭，可安全替换 version.dll', 'Game closed — ready to update');
    $('mob-dll-prog').hidden = !(busy || done);
    if (busy || done) {
      $('mob-dll-prog-stage').textContent = done ? t('核心汉化更新完成 (100%)', 'Update complete (100%)') : (zh.progressStage || t('正在更新...', 'Updating...'));
      $('mob-dll-prog-pct').textContent = `${done ? 100 : (zh.progressPercent || 0)}%`;
      const f = $('mob-dll-prog-fill');
      f.style.width = `${done ? 100 : (zh.progressPercent || 0)}%`;
      f.className = `mob-upd-prog-fill${done ? ' is-emerald' : ''}`;
    }
    const cBtn = $('btn-mob-dll-cancel'), goBtn = $('btn-mob-dll-continue');
    cBtn.hidden = done; cBtn.disabled = busy;
    if (done) { goBtn.disabled = false; goBtn.textContent = t('完成并关闭', 'Done'); }
    else if (busy) { goBtn.disabled = true; goBtn.textContent = t('正在更新...', 'Updating...'); }
    else if (running) { goBtn.disabled = true; goBtn.textContent = t('请先关闭游戏', 'Close Game First'); }
    else { goBtn.disabled = false; goBtn.textContent = t('继续更新', 'Continue'); }
  }
}

// ==================== TAB NAVIGATION ====================
function setTab(tabName, opts = {}) {
  const valid = ['core', 'finley', 'inventory', 'shortcuts', 'updates'];
  const next = valid.includes(tabName) ? tabName : 'core';
  const changed = state.activeTab !== next;
  state.activeTab = next;

  for (const btn of document.querySelectorAll('.nav-dest')) {
    const isAct = btn.dataset.tab === next || (next === 'shortcuts' && btn.dataset.tab === 'finley');
    btn.classList.toggle('is-active', isAct);
    if (isAct) btn.setAttribute('aria-current', 'page');
    else btn.removeAttribute('aria-current');
  }
  for (const id of valid) {
    const p = $(`panel-${id}`);
    if (p) p.classList.toggle('is-active', id === next);
  }

  const fab = $('btn-fab-spawn');
  if (fab) fab.hidden = next !== 'inventory';

  syncShortcutsScanLease();

  if (next === 'core' && api.lastSnapshot) {
    renderVitals(api.lastSnapshot);
    renderLoadouts(api.lastSnapshot);
    renderClasses(api.lastSnapshot);
  }

  if (next === 'finley') {
    ensureWorldCatalogs();
    preloadMapImages();
    if (api.lastSnapshot) {
      updatePoseTarget(api.lastSnapshot);
      renderFinleyWorld(api.lastSnapshot, false);
    }
    requestAnimationFrame(() => {
      if (state.mapFollowHero) stepMapFollow(1);
      drawWorldMap();
    });
    startMapPulseLoop();
  } else {
    stopMapPulseLoop();
  }

  if (next === 'inventory' && api.lastSnapshot) {
    renderBag(api.lastSnapshot, false);
  }

  if (next === 'shortcuts') {
    ensureWorldCatalogs();
    preloadMapImages();
    if (api.lastSnapshot) renderShortcuts(api.lastSnapshot, false);
    if (state.scViewMode !== 'list') startRadarLoop();
    else stopRadarLoop();
  } else {
    stopRadarLoop();
  }

  if (next === 'updates') {
    refreshUpdaterStatus();
    renderConnectionInfo();
  }
  if (!opts.silent) {
    playSfx(changed ? 'tab' : 'tap');
    haptic('click');
  }
}

function syncShortcutsScanLease() {
  const active = state.activeTab === 'shortcuts' && state.scViewMode !== 'finley' && document.visibilityState === 'visible';
  api.setShortcutsViewActive(active);
}

// ==================== TAB 1: VITALS (TRAILING DELTA), TELEMETRY, TOGGLES, QOL ====================
function updateBarFill(key, fillId, ghostId, val, max) {
  const cur = Math.max(0, Number(val) || 0);
  const mx = Math.max(0, Number(max) || 0);
  const ratio = mx > 0 ? Math.max(0, Math.min(1, cur / mx)) : 0;
  const pct = (ratio * 100).toFixed(2);
  const fill = $(fillId);
  if (fill) fill.style.width = `${pct}%`;

  const ghost = $(ghostId);
  const gState = state.ghosts[key];
  if (ghost && gState) {
    if (ratio < gState.ratio - 0.005) {
      // Damage/spend: hold trailing ghost bar briefly, then ease smoothly
      clearTimeout(gState.timer);
      const targetPct = pct;
      gState.timer = setTimeout(() => {
        ghost.style.width = `${targetPct}%`;
      }, PREFERS_REDUCED_MOTION ? 0 : 260);
    } else {
      clearTimeout(gState.timer);
      ghost.style.width = `${pct}%`;
    }
    gState.ratio = ratio;
  }
}

function renderUpgradeControl() {
  const input = $('tgl-freeUpgrades');
  const control = api.freeUpgradesControl;
  input.disabled = !control.available;
  input.checked = control.on;
  input.closest('.m3-toggle-tile').classList.toggle('is-on', control.on);
  const label = $('hint-tgl-free-upgrades');
  const hint = 'F7 · ' + control.hint;
  if (label.textContent !== hint) label.textContent = hint;
}

function renderCombatTelemetry(snap) {
  const row = $('combat-telemetry-chips');
  const details = $('combat-telemetry-details');
  if (!row || !details) return;
  if (state.activeTab !== 'core') return;
  const c = snap && snap.combat;

  if (!c || !c.available) {
    const emptySig = `empty:${getLang()}`;
    if (state.lastTelemetrySig === emptySig) return;
    state.lastTelemetrySig = emptySig;
    clearNode(row);
    clearNode(details);
    const emptyChip = el('div', 'tele-chip');
    emptyChip.appendChild(el('span', 'tele-k', t('状态', 'Status')));
    emptyChip.appendChild(el('span', 'tele-v', t('等待进入世界', 'Waiting…')));
    row.appendChild(emptyChip);
    return;
  }

  const wcMap = [
    [t('轻盈', 'Fast'), 'is-good'],
    [t('普通', 'Normal'), 'is-gold'],
    [t('沉重', 'Heavy'), 'is-warn'],
    [t('超重', 'Encumb.'), 'is-danger'],
  ];
  const wc = wcMap[clampInt(c.weightClass, 0, 3, 1)];
  const diffNames = [t('决心', 'Resolve'), t('余烬', 'Cinders'), t('折磨', 'Torment')];
  const zoneName = getLang() === 'en' ? (c.activeZoneEn || c.activeZoneZh || '--') : (c.activeZoneZh || c.activeZoneEn || '--');

  const chips = [
    [t('护甲', 'Armor'), `${Math.round(c.armor || 0)}`, ''],
    [t('韧性', 'Poise'), `${Math.round(c.poise || 0)}/${Math.round(c.maxPoise || 0)}`, ''],
    [t('负重', 'Load'), c.weightClassValid ? `${wc[0]} ${Math.round((c.equipLoadRatio || 0) * 100)}%` : `${Math.round(c.equipLoad || 0)}`, c.weightClassValid ? wc[1] : ''],
    [t('暴击', 'Crit'), `${Number(c.critChancePct || 0).toFixed(1)}%`, 'is-gold'],
    [t('移速', 'Move'), `${Math.round((c.moveSpeedMult || 1) * 100)}%`, ''],
    [t('攻击', 'AtkSpd'), `${Number(c.attackSpeed || 1).toFixed(2)}×`, ''],
    [t('区域', 'Zone'), zoneName, ''],
    [t('难度', 'Realm'), diffNames[clampInt(c.realmDifficulty, 0, 2, 0)], ''],
    ['Tick', `#${c.simTick || 0}`, ''],
  ];

  // Expanded detail grid
  const detailItems = [
    [t('物理减伤', 'Phys DR'), `${Number(c.damageReduction || 0).toFixed(1)}%`],
    [t('物理护甲', 'Phys Armor'), `${Math.round(c.physicalArmor || 0)}`],
    [t('元素护甲', 'Elem Armor'), `${Math.round(c.elementalArmor || 0)}`],
    [t('火抗/冰抗', 'Fire / Ice'), `${Math.round(c.fireArmor || 0)} / ${Math.round(c.iceArmor || 0)}`],
    [t('雷抗/疫抗', 'Lgt / Plague'), `${Math.round(c.lightningArmor || 0)} / ${Math.round(c.plagueArmor || 0)}`],
    [t('暴击倍率', 'Crit Mult'), `${Number(c.critMultiplier || 0).toFixed(2)}×`],
    [t('韧性防御', 'Poise Def'), `${Math.round(c.poiseDefense || 0)}`],
    [t('伤害 / 掉落', 'Dmg / Drop'), `${Math.round(c.damage || 0)} / +${Math.round(c.itemDropBonus || 0)}%`],
    [t('经验倍率', 'EXP Mult'), `${Number(c.expMult || 1).toFixed(2)}×`],
    [t('时间流速', 'TimeScale'), `${Number(c.gameTimeScale || 1).toFixed(2)}×`],
  ];

  const sig = `${getLang()}|${state.telemetryExpanded ? 1 : 0}|${chips.map((x) => x[1]).join(',')}|${state.telemetryExpanded ? detailItems.map((x) => x[1]).join(',') : ''}`;
  if (sig === state.lastTelemetrySig) return;
  state.lastTelemetrySig = sig;

  clearNode(row);
  clearNode(details);

  const frag = document.createDocumentFragment();
  for (const [k, v, cls] of chips) {
    const chip = el('div', `tele-chip ${cls}`.trim());
    chip.appendChild(el('span', 'tele-k', k));
    chip.appendChild(el('span', 'tele-v', v));
    frag.appendChild(chip);
  }
  row.appendChild(frag);

  if (state.telemetryExpanded) {
    const dFrag = document.createDocumentFragment();
    for (const [k, v] of detailItems) {
      const cell = el('div', 'tele-detail-cell');
      cell.appendChild(el('span', 'tele-detail-k', k));
      cell.appendChild(el('span', 'tele-detail-v', v));
      dFrag.appendChild(cell);
    }
    details.appendChild(dFrag);
  }
}

function renderQolToggles(snap) {
  const qol = (snap && snap.qol) || {};
  $('hint-qol').textContent = snap?.riskModeActive ? t('风险模式', 'Risk mode')
    : snap?.coopAvailable ? t('F7 和扩展仅限单人', 'F7 and extras require solo')
    : t('离线单人 · 自动还原', 'Offline solo · Auto-restore');
  for (const k of QOL_KEYS) {
    const input = $(`qol-${k}`);
    if (!input) continue;
    const availKey = `${k}Available`;
    const on = Boolean(qol[k]);
    input.disabled = !canEditRealm(snap) || (!on && !qol[availKey]);
    if (input.checked !== on) input.checked = on;
    const tile = input.closest('.m3-toggle-tile');
    if (tile) tile.classList.toggle('is-on', on);
  }

  // Speed multiplier row shown only if engine exposes it
  const speedRow = $('qol-speed-row');
  if (speedRow) {
    const spAvail = canEditRealm(snap) && Boolean(qol.speedMultAvailable);
    speedRow.hidden = !spAvail;
    if (spAvail) {
      const en = $('qol-speedMultEnabled');
      const sl = $('slider-qol-speed');
      const val = Number(qol.speedMultiplier) || 1.0;
      if (en && en.checked !== Boolean(qol.speedMultEnabled)) en.checked = Boolean(qol.speedMultEnabled);
      if (sl && document.activeElement !== sl) sl.value = val.toFixed(2);
      if ($('val-qol-speed')) $('val-qol-speed').textContent = `${val.toFixed(2)}×`;
    }
  }

  // Parry window multiplier row
  const parrySl = $('slider-qol-parry');
  const parryIn = $('input-qol-parry');
  const parryAvail = canEditRealm(snap) && Boolean(qol.parryWindowAvailable);
  if (parrySl) parrySl.disabled = !parryAvail;
  if (parryIn) parryIn.disabled = !parryAvail;
  const pVal = Math.min(3.0, Math.max(1.0, Number(qol.parryWindowMultiplier) || 1.0));
  if (parrySl && document.activeElement !== parrySl) parrySl.value = pVal.toFixed(2);
  if (parryIn && document.activeElement !== parryIn) parryIn.value = pVal.toFixed(2);
  if ($('val-qol-parry')) $('val-qol-parry').textContent = `${pVal.toFixed(2)}×`;

  // Gather Drop (realm), XP Gain (personal), and Class Insight (personal) multipliers
  rateControls.update(snap, canEditRealm(snap));
}

function renderVitals(snap) {
  if (!snap) return;
  updateStatusPill();

  const demoBadge = $('badge-demo');
  if (demoBadge) demoBadge.hidden = !snap.demoMode;

  $('badge-pid').textContent = snap.pid ? `PID ${snap.pid}` : 'PID --';
  const frameTag = [
    snap.hasVerifiedFrame ? 'V' : '',
    snap.hasPredictedFrame ? 'P' : '',
    snap.simBridgeReady ? 'Sim' : '',
  ].filter(Boolean).join('+') || '--';
  $('badge-frame').textContent = frameLabel(snap, frameTag);
  const statusText = (snap.statusMessage || t('等待游戏连接…', 'Waiting for game…')).trim();
  const statusEl = $('live-status-msg');
  statusEl.textContent = statusText;
  statusEl.hidden = false;
  const diagNote = $('attach-diag-note');
  if (diagNote) {
    const diag = describeAttachDiagnostics(snap);
    if (diag && (diag.isError || diag.text !== statusText)) {
      diagNote.textContent = diag.text;
      diagNote.classList.toggle('is-error', diag.isError);
      diagNote.hidden = false;
      if (diag.text === statusText) statusEl.hidden = true;
    } else {
      diagNote.hidden = true;
    }
  }

  $('val-hp').textContent = `${Math.round(snap.hp || 0)} / ${Math.round(snap.maxHp || 0)}`;
  $('val-stamina').textContent = `${Math.round(snap.stamina || 0)} / ${Math.round(snap.maxStamina || 0)}`;
  $('val-focus').textContent = `${Math.round(snap.focus || 0)} / ${Math.round(snap.maxFocus || 0)}`;

  updateBarFill('hp', 'fill-hp', 'ghost-hp', snap.hp, snap.maxHp);
  updateBarFill('stam', 'fill-stam', 'ghost-stam', snap.stamina, snap.maxStamina);
  updateBarFill('focus', 'fill-focus', 'ghost-focus', snap.focus, snap.maxFocus);

  renderCombatTelemetry(snap);

  // Sync standard F1-F7 toggles
  const tgl = snap.toggles || {};
  $('hint-toggles').textContent = snap.pendingToggleMask ? t('… 待确认，可再按取消', '… Pending. Tap to cancel.')
    : snap.coopAvailable && snap.rosterPending ? t('成员变化中 · 仅本人', 'Updating roster · Self only')
    : snap.coopAvailable && snap.writeAllowed ? t('F1–F6 仅本人，可能回滚', 'F1–F6 self only · May roll back') : 'F1–F7';
  for (const [i, k] of TOGGLE_KEYS.entries()) {
    const input = $(`tgl-${k}`);
    if (!input) continue;
    if (k === 'freeUpgrades') {
      renderUpgradeControl();
      continue;
    }
    input.disabled = !snap.writeAllowed;
    const on = Boolean(tgl[k]);
    if (input.checked !== on) input.checked = on;
    const tile = input.closest('.m3-toggle-tile');
    if (tile) {
      tile.classList.toggle('is-on', on);
      const pending = !!(snap.pendingToggleMask & (1 << i));
      input.setAttribute('aria-busy', String(pending));
      const chip = tile.querySelector('.toggle-key');
      const hotkey = pending ? 'F' + (i + 1) + ' …' : 'F' + (i + 1);
      if (chip && chip.textContent !== hotkey) chip.textContent = hotkey;
    }
  }

  renderQolToggles(snap);
  renderLoadouts(snap);

  // Level & Cerim badges
  $('val-level-badge').textContent = snap.level ? `Lv. ${snap.level}` : 'Lv. --';
  if (document.activeElement !== $('input-level') && snap.level > 0) {
    $('input-level').value = String(snap.level);
  }

  $('val-cerim-badge').textContent = snap.hasCerimCore
    ? String(snap.cerimCoreCurrency ?? 0)
    : '--';
  if (document.activeElement !== $('input-cerim') && snap.hasCerimCore) {
    $('input-cerim').value = String(snap.cerimCoreCurrency ?? 0);
  }

  // Currency
  const { gold, silver, copper } = splitGold(snap.gold || 0);
  $('val-cur-gold').textContent = String(gold);
  $('val-cur-silver').textContent = String(silver);
  $('val-cur-copper').textContent = String(copper);
  $('val-cur-crucible').textContent = String(snap.crucibleCurrency ?? 0);

  // Scribe recipes
  const learned = snap.hasRecipeProgress ? snap.learnedRecipeCount : '—';
  const total = Number(snap.totalScribeRecipeCount) || '—';
  $('scribe-progress-text').textContent = snap.unlockRecipesInFlight
    ? t(`抄写台配方解锁中… (${learned}/${total})`, `Unlocking recipes… (${learned}/${total})`)
    : t(`抄写台配方: ${learned} / ${total}`, `Scribe Recipes: ${learned} / ${total}`);

  // Action feedback toast
  const seq = Number(snap.lastActionSeq);
  if (Number.isFinite(seq) && seq >= 0) {
    if (state.lastActionSeqSeen === -1) {
      state.lastActionSeqSeen = seq;
    } else if (seq !== state.lastActionSeqSeen) {
      state.lastActionSeqSeen = seq;
      if (snap.lastActionMessage) {
        showToast(snap.lastActionMessage, snap.lastActionSuccess ? 'ok' : 'error');
        if (snap.lastActionSuccess) haptic('success');
      }
    }
  }
}

// ==================== LOADOUTS (ONE-CLICK SWAP) ====================
async function refreshLoadouts() {
  try {
    await api.getLoadouts();
    state.lastLoadoutsSig = '';
    renderLoadouts(api.lastSnapshot);
  } catch { /* ignore */ }
}

function clearMobileLoadoutConfirms() {
  if (state.pendingDeleteLoadoutTimer) {
    clearTimeout(state.pendingDeleteLoadoutTimer);
    state.pendingDeleteLoadoutTimer = null;
  }
  if (state.pendingOverwriteLoadoutTimer) {
    clearTimeout(state.pendingOverwriteLoadoutTimer);
    state.pendingOverwriteLoadoutTimer = null;
  }
  state.pendingDeleteLoadoutId = '';
  state.pendingOverwriteLoadoutId = '';
}

async function handleMobileSaveLoadout(overwriteId = '', fallbackName = '') {
  const input = $('input-loadout-name');
  const rawName = input ? input.value.trim() : '';
  const snap = api.lastSnapshot;
  const activeCls = snap?.activeClassId ? api.classesById.get(Number(snap.activeClassId)) : null;
  const defaultName = fallbackName
    || (activeCls ? (getLang() === 'en' ? (activeCls.nameEn || activeCls.nameZh) : (activeCls.nameZh || activeCls.nameEn)) : '')
    || t(`配装 ${(api.loadouts?.length || 0) + 1}`, `Loadout ${(api.loadouts?.length || 0) + 1}`);
  const finalName = overwriteId ? (rawName || fallbackName || defaultName) : (rawName || defaultName);

  state.loadoutBusy = true;
  renderLoadouts(snap);
  playSfx('primary');
  haptic('success');
  try {
    const payload = overwriteId ? { name: finalName, id: overwriteId } : { name: finalName };
    const res = await api.saveLoadout(payload);
    if (!Array.isArray(res?.loadouts)) await api.getLoadouts().catch(() => null);
    if (input && !overwriteId) input.value = '';
    showToast(res?.message || t(`已保存配装「${finalName}」`, `Saved "${finalName}"`), 'ok');
  } catch { /* toast from api */ } finally {
    state.loadoutBusy = false;
    state.lastLoadoutsSig = '';
    renderLoadouts(api.lastSnapshot);
  }
}

function renderLoadouts(snap) {
  const list = $('loadouts-list');
  if (!list) return;
  const isSolo = canEditRealm(snap);
  const swapState = loadoutSwapState(snap, isSolo);

  const pill = $('loadouts-status-pill');
  if (pill) {
    pill.textContent = swapState.badgeText;
    pill.className = `loadout-status-pill ${swapState.badgeCls}`;
  }

  const handEl = $('val-lo-hand');
  if (handEl) {
    const idx = Number(snap?.activeHandIndex);
    handEl.textContent = snap?.inWorld && Number.isInteger(idx) && idx >= 0 && idx <= 2 ? `#${idx + 1}` : '--';
  }
  if ($('val-lo-cores')) $('val-lo-cores').textContent = snap?.inWorld ? `${countNonZeroGuids(snap.equippedCores)}/6` : '--';
  if ($('val-lo-runes')) $('val-lo-runes').textContent = snap?.inWorld ? `${countNonZeroGuids(snap.utilityRunes)}/8` : '--';
  if ($('val-lo-traits')) $('val-lo-traits').textContent = snap?.inWorld ? `${countNonZeroGuids(snap.classTraits)}/6` : '--';

  const warn = $('loadouts-warning');
  if (warn) {
    if (swapState.reason) {
      warn.textContent = snap?.inCombat ? `⚠ ${swapState.reason}` : swapState.reason;
      warn.className = `loadout-warning${snap?.inCombat ? ' is-danger' : ''}`;
      warn.hidden = false;
    } else {
      warn.hidden = true;
    }
  }

  const saveBtn = $('btn-loadout-save');
  if (saveBtn) {
    saveBtn.disabled = state.loadoutBusy || !snap?.inWorld;
  }

  if (state.activeTab !== 'core') return;

  const loadouts = Array.isArray(api.loadouts) ? api.loadouts : [];
  const sig = [
    getLang(),
    swapState.canSwap ? 1 : 0,
    swapState.reason,
    snap?.inWorld ? 1 : 0,
    state.loadoutBusy ? 1 : 0,
    state.pendingDeleteLoadoutId,
    state.pendingOverwriteLoadoutId,
    api.classes.length,
    loadouts.map((lo) => `${lo.id}|${lo.name}|${lo.boundClassId}|${lo.activeHandIndex}|${lo.equipmentCount}|${lo.coreCount}|${lo.runeCount}|${lo.traitCount}|${lo.updatedAt || ''}`).join(';'),
  ].join('::');
  if (sig === state.lastLoadoutsSig) return;
  state.lastLoadoutsSig = sig;

  clearNode(list);
  if (!loadouts.length) {
    list.appendChild(el(
      'p',
      'loadout-empty-note',
      t('暂无配装方案 · 输入名称后点击「保存当前」快速存档', 'No saved loadouts yet — enter a name and tap "Save Current"')
    ));
    return;
  }

  const frag = document.createDocumentFragment();
  for (const lo of loadouts) {
    const card = el('div', 'loadout-item');
    const top = el('div', 'loadout-item-top');
    const boundCls = Number(lo.boundClassId) > 0 ? api.classesById.get(Number(lo.boundClassId)) : null;
    if (boundCls) {
      const crest = el('img', 'loadout-item-crest');
      crest.alt = '';
      crest.setAttribute('aria-hidden', 'true');
      setImgSrc(crest, classIconUrl(boundCls.classId, boundCls.icon));
      top.appendChild(crest);
    }

    const info = el('div', 'loadout-item-info');
    const titleRow = el('div', 'loadout-item-title-row');
    titleRow.appendChild(el('span', 'loadout-item-name', lo.name || lo.id));
    titleRow.appendChild(el('span', 'loadout-item-hand', loadoutHandLabel(lo.activeHandIndex)));
    info.appendChild(titleRow);

    const metaParts = [loadoutCountsLabel(lo)];
    if (boundCls) {
      metaParts.push(getLang() === 'en' ? (boundCls.nameEn || boundCls.nameZh) : (boundCls.nameZh || boundCls.nameEn));
    }
    const upd = formatLoadoutUpdatedAt(lo.updatedAt);
    if (upd) metaParts.push(upd);
    info.appendChild(el('div', 'loadout-item-meta', metaParts.join(' · ')));

    top.appendChild(info);
    card.appendChild(top);

    const actions = el('div', 'loadout-item-actions');

    const btnSwap = el('button', 'm3-btn-tonal-gold sm loadout-btn-swap', t('一键切换', 'Swap'));
    btnSwap.type = 'button';
    btnSwap.disabled = state.loadoutBusy || !swapState.canSwap;
    btnSwap.title = swapState.canSwap
      ? t(`一键切换配装「${lo.name}」`, `Swap to "${lo.name}"`)
      : swapState.reason;
    btnSwap.addEventListener('click', async () => {
      const live = api.lastSnapshot;
      if (!live || !loadoutSwapState(live, canEditRealm(live)).canSwap) return;
      state.loadoutBusy = true;
      state.lastLoadoutsSig = '';
      renderLoadouts(live);
      playSfx('primary');
      haptic('success');
      try {
        const res = await api.applyLoadout({ revision: live.worldRevision, id: lo.id });
        if (res?.message) showToast(res.message, 'ok');
      } catch { /* toast from api */ } finally {
        state.loadoutBusy = false;
        state.lastLoadoutsSig = '';
        renderLoadouts(api.lastSnapshot);
      }
    });
    actions.appendChild(btnSwap);

    const confirmingOw = state.pendingOverwriteLoadoutId === lo.id;
    const btnOw = el('button', 'm3-btn-outlined sm', confirmingOw ? t('确认覆盖?', 'Confirm?') : t('覆盖', 'Overwrite'));
    btnOw.type = 'button';
    btnOw.disabled = state.loadoutBusy || !snap?.inWorld;
    btnOw.addEventListener('click', () => {
      if (!confirmingOw) {
        clearMobileLoadoutConfirms();
        state.pendingOverwriteLoadoutId = lo.id;
        state.pendingOverwriteLoadoutTimer = setTimeout(() => {
          state.pendingOverwriteLoadoutId = '';
          state.pendingOverwriteLoadoutTimer = null;
          state.lastLoadoutsSig = '';
          renderLoadouts(api.lastSnapshot);
        }, 3500);
        playSfx('tap');
        haptic('click');
        state.lastLoadoutsSig = '';
        renderLoadouts(api.lastSnapshot);
        return;
      }
      clearMobileLoadoutConfirms();
      handleMobileSaveLoadout(lo.id, lo.name || '');
    });
    actions.appendChild(btnOw);

    const confirmingDel = state.pendingDeleteLoadoutId === lo.id;
    const btnDel = el(
      'button',
      `m3-btn-outlined sm${confirmingDel ? ' is-danger' : ''}`,
      confirmingDel ? t('确认删除?', 'Confirm?') : t('删除', 'Delete')
    );
    btnDel.type = 'button';
    btnDel.disabled = state.loadoutBusy;
    btnDel.addEventListener('click', async () => {
      if (!confirmingDel) {
        clearMobileLoadoutConfirms();
        state.pendingDeleteLoadoutId = lo.id;
        state.pendingDeleteLoadoutTimer = setTimeout(() => {
          state.pendingDeleteLoadoutId = '';
          state.pendingDeleteLoadoutTimer = null;
          state.lastLoadoutsSig = '';
          renderLoadouts(api.lastSnapshot);
        }, 3500);
        playSfx('tap');
        haptic('click');
        state.lastLoadoutsSig = '';
        renderLoadouts(api.lastSnapshot);
        return;
      }
      clearMobileLoadoutConfirms();
      state.loadoutBusy = true;
      state.lastLoadoutsSig = '';
      renderLoadouts(api.lastSnapshot);
      playSfx('tap');
      haptic('click');
      try {
        const res = await api.deleteLoadout({ id: lo.id });
        if (!Array.isArray(res?.loadouts)) await api.getLoadouts().catch(() => null);
        showToast(res?.message || t(`已删除配装「${lo.name}」`, `Deleted "${lo.name}"`), 'ok');
      } catch { /* toast from api */ } finally {
        state.loadoutBusy = false;
        state.lastLoadoutsSig = '';
        renderLoadouts(api.lastSnapshot);
      }
    });
    actions.appendChild(btnDel);

    card.appendChild(actions);
    frag.appendChild(card);
  }
  list.appendChild(frag);
}

function renderClasses(snap) {
  const list = $('class-list');
  if (!list) return;
  if (state.activeTab !== 'core') return;
  const insightsById = new Map();
  const insSigParts = [];
  if (snap && Array.isArray(snap.classInsights)) {
    for (const entry of snap.classInsights) {
      const cid = Number(entry.classId);
      insightsById.set(cid, entry);
      insSigParts.push(`${cid}:${entry.discovered ? 1 : 0}:${entry.currentPoints ?? 0}:${entry.totalPoints ?? 0}`);
    }
  }

  const activeId = snap ? Number(snap.activeClassId || 0) : 0;
  const clsSig = `${getLang()}|${activeId}|${snap?.writeAllowed ? 1 : 0}|${api.classes.length}|${insSigParts.join(',')}`;
  if (clsSig === state.lastClassesSig) return;
  state.lastClassesSig = clsSig;
  const activeCls = api.classesById.get(activeId);
  const activeIns = insightsById.get(activeId);
  if (activeCls) {
    setImgSrc($('active-class-icon'), classIconUrl(activeCls.classId, activeCls.icon));
    $('active-class-name').textContent = getLang() === 'en'
      ? (activeCls.nameEn || activeCls.nameZh)
      : (activeCls.nameZh || activeCls.nameEn);
    $('active-class-pts').textContent = activeIns
      ? `${activeIns.currentPoints ?? 0} / ${activeIns.totalPoints ?? 0}`
      : '--';
  } else {
    setImgSrc($('active-class-icon'), '');
    $('active-class-name').textContent = activeId ? `#${activeId}` : '--';
    $('active-class-pts').textContent = '--';
  }

  clearNode(list);
  const classes = api.classes.length ? api.classes : [];
  if (!classes.length) {
    list.appendChild(el('p', 'empty-state', t('等待职业数据加载…', 'Waiting for class catalog…')));
    return;
  }

  const frag = document.createDocumentFragment();
  for (const cls of classes) {
    const cid = Number(cls.classId);
    const ins = insightsById.get(cid);
    const row = el('div', 'class-row');
    if (cid === activeId) row.classList.add('is-active-class');

    const img = el('img', 'class-crest-sm');
    img.alt = '';
    img.loading = 'lazy';
    setImgSrc(img, classIconUrl(cid, cls.icon));

    const info = el('div', 'class-row-info');
    const name = el('div', 'class-row-name', getLang() === 'en' ? (cls.nameEn || cls.nameZh) : (cls.nameZh || cls.nameEn));
    const sub = el('div', 'class-row-sub');
    const dot = el('span', 'disc-dot');
    if (ins && ins.discovered) dot.classList.add('is-disc');
    sub.appendChild(dot);
    const fac = getLang() === 'en' ? (cls.factionEn || '') : (cls.factionZh || '');
    const ptsText = ins ? `${ins.currentPoints ?? 0}` : '--';
    sub.appendChild(document.createTextNode(`${fac ? `${fac} · ` : ''}${ptsText} pts`));
    info.appendChild(name);
    info.appendChild(sub);

    const btns = el('div', 'class-row-btns');
    const btnAdd = el('button', 'm3-mini-btn', '+1k');
    btnAdd.type = 'button';
    btnAdd.addEventListener('click', () => {
      haptic('click');
      api.addClassInsight(cid, 1000).catch(() => {});
    });
    const btnUnlock = el('button', 'm3-mini-btn mini-gold', ins && ins.discovered ? t('满点', 'Max') : t('解锁', 'Unlock'));
    btnUnlock.type = 'button';
    btnUnlock.addEventListener('click', () => {
      playSfx('primary');
      haptic('success');
      if (ins && ins.discovered) api.setClassInsight(cid, 60000, true).catch(() => {});
      else api.setClassInsight(cid, Math.max(ins?.currentPoints || 0, 1000), true).catch(() => {});
    });
    btnAdd.disabled = btnUnlock.disabled = !snap?.writeAllowed;
    btns.appendChild(btnAdd);
    btns.appendChild(btnUnlock);

    row.appendChild(img);
    row.appendChild(info);
    row.appendChild(btns);
    frag.appendChild(row);
  }
  list.appendChild(frag);
}

// ==================== TAB 2: FINLEY & WORLD ====================
let worldCatalogPromise = null;

async function ensureWorldCatalogs() {
  if (state.finleyCatalog && state.whispersCatalog) return;
  if (worldCatalogPromise) return worldCatalogPromise;
  worldCatalogPromise = (async () => {
    try {
      const [fin, wh] = await Promise.all([
        api.getFinleyCatalog().catch(() => null),
        api.getWhisperCatalog().catch(() => null),
      ]);
      if (fin) {
        state.finleyCatalog = fin;
        if (fin.projection) state.mapProj = { ...ISOLA_MAP_PROJECTION, ...fin.projection };
      }
      if (wh) {
        state.whispersCatalog = wh;
        if (wh.projection && !state.finleyCatalog?.projection) {
          state.mapProj = { ...ISOLA_MAP_PROJECTION, ...wh.projection };
        }
      }
      renderFinderSpots();
      if (state.scViewMode === 'finley') renderFinder(api.lastSnapshot);
      if (api.lastSnapshot) renderFinleyWorld(api.lastSnapshot, true);
      if (state.activeTab === 'finley') drawWorldMap();
    } finally {
      worldCatalogPromise = null;
    }
  })();
  return worldCatalogPromise;
}

function updateFinleyCountdownDisplay() {
  const arc = $('finley-ring-arc');
  const valEl = $('finley-timer-val');
  if (!valEl) return;
  if (state.finleyCountdownBaseSec < 0) {
    valEl.textContent = '--:--:--';
    if (arc) {
      arc.style.strokeDashoffset = String(FINLEY_RING_CIRCUMFERENCE);
      arc.classList.remove('is-urgent');
    }
    return;
  }
  const elapsed = Math.floor((Date.now() - state.finleyCountdownAtMs) / 1000);
  const rem = Math.max(0, state.finleyCountdownBaseSec - elapsed);
  valEl.textContent = formatDuration(rem);
  if (arc) {
    const cycle = 86400; // 24h daily reset cycle
    const frac = Math.max(0.03, Math.min(1, rem / cycle));
    arc.style.strokeDashoffset = String((1 - frac) * FINLEY_RING_CIRCUMFERENCE);
    arc.classList.toggle('is-urgent', rem < 60);
  }
}

function startFinleyCountdownTicker() {
  if (state.finleyTickTimer) return;
  state.finleyTickTimer = setInterval(updateFinleyCountdownDisplay, 1000);
}

function renderFinleyWorld(snap, force = false) {
  if (!snap) return;
  const f = snap.finley || {};
  const st = Number(f.state) || 0; // 0=Unknown, 1=Trapped, 2=ActiveAtSpot, 3=Absent
  const navDot = $('nav-dot-finley');
  if (navDot) navDot.hidden = st !== 2;
  for (const id of ['dot-world-sub-finley', 'dot-world-sub-finley-sc']) {
    const elDot = $(id);
    if (elDot) elDot.hidden = st !== 2;
  }
  syncWorldSubBadges(snap);
  if (!force && state.activeTab !== 'finley') return;

  const catSpots = (state.finleyCatalog && Array.isArray(state.finleyCatalog.spots)) ? state.finleyCatalog.spots : [];
  const catOffers = (state.finleyCatalog && Array.isArray(state.finleyCatalog.offers)) ? state.finleyCatalog.offers : [];

  const liveDot = $('finley-live-dot');
  const pill = $('finley-state-pill');
  const distEl = $('finley-dist-badge');
  const spotNameEl = $('finley-spot-name');
  const spotSubEl = $('finley-spot-sub');

  liveDot.classList.remove('is-active', 'is-trapped');
  pill.classList.remove('is-active', 'is-trapped');

  if (st === 2) {
    liveDot.classList.add('is-active');
    pill.classList.add('is-active');
    pill.textContent = t('在场 · 可交互', 'Active');
  } else if (st === 1) {
    liveDot.classList.add('is-trapped');
    pill.classList.add('is-trapped');
    pill.textContent = t('被困牢笼', 'Trapped');
  } else if (st === 3) {
    pill.textContent = t('轮换休眠中', 'Absent');
  } else {
    pill.textContent = snap.inWorld ? t('待解析', 'Pending') : t('未入世界', 'Offline');
  }

  const activeSpot = (f.activeSpotIndex >= 0 && f.activeSpotIndex < catSpots.length)
    ? catSpots[f.activeSpotIndex]
    : (st === 1 ? catSpots.find((s) => s.kind === 'trapped') : null);

  if (activeSpot) {
    spotNameEl.textContent = getLang() === 'en' ? (activeSpot.nameEn || activeSpot.nameZh) : (activeSpot.nameZh || activeSpot.nameEn);
    const tip = getLang() === 'en' ? (activeSpot.landmarkTipEn || activeSpot.regionEn) : (activeSpot.landmarkTipZh || activeSpot.regionZh);
    spotSubEl.textContent = tip || '';
  } else {
    spotNameEl.textContent = t('芬利 · 神秘商人', 'Finley · Merchant');
    const note = getLang() === 'en' ? f.statusNoteEn : f.statusNoteZh;
    spotSubEl.textContent = note || t('等待进入游戏世界读取芬利位置', 'Enter world to read live Finley location');
  }

  const heroInTrench = Boolean(snap.heroPosValid && snap.heroPos && inBlackTrench(snap.heroPos.x, snap.heroPos.z));
  const spotInTrench = Boolean(activeSpot && inBlackTrench(activeSpot.x, activeSpot.z));
  const spotIsInside = Boolean(activeSpot && (activeSpot.isInterior || activeSpot.isUnderground));
  if (activeSpot && ((spotIsInside && !(heroInTrench && spotInTrench)) || (!spotIsInside && heroInTrench))) {
    distEl.textContent = t('室内 / 地下', 'Interior');
  } else if (Number(f.distanceToHero) > 0 && st >= 1 && st <= 2) {
    distEl.textContent = `${compassDirection(f.dx, f.dz)} ${Math.round(f.distanceToHero)}m`;
  } else {
    distEl.textContent = '--';
  }

  const remSec = Number(f.dailyResetSecondsRemaining);
  if (Number.isFinite(remSec) && remSec >= 0) {
    state.finleyCountdownBaseSec = Math.floor(remSec);
    state.finleyCountdownAtMs = Date.now();
    $('finley-timer-note').textContent = f.timerIsLocalClock
      ? t('本地 07:00 刷新', 'Local 07:00 reset')
      : t('实时倒计时', 'Live timer');
    updateFinleyCountdownDisplay();
  }

  // CTAs
  const canRestock = canEditRealm(snap) && Boolean(f.canRestock || snap.vendorsCanRestock);
  $('btn-finley-restock').disabled = !canRestock;
  $('btn-restock-all-vendors').disabled = !canRestock;
  $('btn-finley-teleport').disabled = !canEditRealm(snap) || !f.canTeleportTo;
  $('btn-finley-teleport').title = f.canTeleportTo ? '' : t('跨区块直传暂未开放以防坠落', 'Cross-chunk warp deferred for safety');

  // Barter Offers Carousel
  const liveOffers = Array.isArray(f.offers) ? f.offers : [];
  const offersSig = `${liveOffers.length}:${catOffers.length}:${getLang()}`;
  if (force || offersSig !== state.lastOffersSig) {
    state.lastOffersSig = offersSig;
    renderFinleyOffersCarousel(liveOffers, catOffers);
  }

  // Nearest fast-travel Whisper callout on Mobile Finley card
  const nwPill = $('finley-nearest-whisper');
  const nwText = $('finley-nearest-whisper-text');
  const nwDot = $('finley-nearest-whisper-dot');
  if (nwPill && nwText) {
    const swirlUrl = officialAssetUrl('IconWhisperSwirl');
    if (nwDot && swirlUrl) {
      nwDot.style.maskImage = `url("${swirlUrl}")`;
      nwDot.style.webkitMaskImage = `url("${swirlUrl}")`;
    }
    if (activeSpot) {
      const nearest = resolveNearestFastTravelWhisper(activeSpot, snap);
      if (nearest.whisper) {
        const nw = nearest.whisper;
        const nwName = getLang() === 'en' ? (nw.nameEn || nw.nameZh) : (nw.nameZh || nw.nameEn);
        const sameSurf = !activeSpot.isUnderground && !activeSpot.isInterior && !nw.isUnderground && !nw.isInterior;
        const sameUg = activeSpot.isUnderground && activeSpot.isInterior && nw.isUnderground && nw.isInterior;
        let lbl = nearest.fastTravelVerified
          ? t(`最近可快传低语：${nwName}`, `Nearest Fast-Travel: ${nwName}`)
          : t(`最近低语：${nwName}`, `Nearest Whisper: ${nwName}`);
        if ((sameSurf || sameUg) && nearest.distance > 0) {
          lbl += ` · ${Math.round(nearest.distance)}m ${compassDirection(activeSpot.x - nw.x, activeSpot.z - nw.z)}`;
        }
        nwText.textContent = lbl;
        nwPill.classList.toggle('is-fallback', !nearest.fastTravelVerified);
        if (nwDot) nwDot.className = `whisper-swirl-dot ${nearest.fastTravelVerified ? 'is-ft' : 'is-activated'}`;
        nwPill.onclick = () => {
          const nwInTrench = inBlackTrench(nw.x, nw.z);
          if (nwInTrench || (!nw.isUnderground && !nw.isInterior && isSurfaceUv(nw.mapU, nw.mapV))) {
            if (nwInTrench !== state.mapTrench) {
              state.mapViewOverride = nwInTrench;
              switchMobileActiveMap(nwInTrench, { keepFollow: false });
            } else {
              setMapFollowHero(false);
            }
            const m = getWorldMapMetrics();
            if (m) {
              const uv = nwInTrench ? projectActiveMap(true, nw.x, nw.z, state.mapProj) : { u: nw.mapU, v: nw.mapV };
              state.mapZoom = Math.max(state.mapZoom, 1.8);
              const drawSize = getMobileBaseMapSize(m.W, m.H) * state.mapZoom;
              state.mapPanX = (0.5 - uv.u) * drawSize;
              state.mapPanY = (0.5 - uv.v) * drawSize;
              clampMapPan(m.W, m.H);
              drawWorldMap();
            }
            $('world-map-canvas')?.scrollIntoView({ behavior: 'smooth', block: 'center' });
          } else {
            openMapPinSheet({ kind: 'whisper', whisper: nw, live: nearest.live });
          }
        };
        nwPill.hidden = false;
      } else if (nearest.noneFastTravelUnlocked) {
        nwText.textContent = t('暂无已解锁快速传送的低语', 'No fast-travel Whisper unlocked');
        nwPill.classList.add('is-fallback');
        if (nwDot) nwDot.className = 'whisper-swirl-dot is-locked';
        nwPill.onclick = null;
        nwPill.hidden = false;
      } else {
        nwPill.hidden = true;
      }
    } else {
      nwPill.hidden = true;
    }
  }

  // Map Whisper counter & inset chips
  const ws = Array.isArray(snap.whispers) ? snap.whispers : [];
  const unlockedCount = ws.filter((w) => w.unlocked).length;
  const ftCount = ws.filter((w) => w.fastTravelUnlocked).length;
  $('badge-map-whispers').textContent = t(
    `快传 ${ftCount} · 激活 ${unlockedCount} / ${ws.length || 31}`,
    `FT ${ftCount} · Act ${unlockedCount} / ${ws.length || 31}`
  );

  const insetSig = `${ftCount}:${unlockedCount}:${f.activeSpotIndex}:${state.whispersCatalog ? state.whispersCatalog.count : 0}:${catSpots.length}:${getLang()}`;
  if (force || insetSig !== state.lastInsetSig) {
    state.lastInsetSig = insetSig;
    renderMapInsetChips(snap);
  }

  // World Controls: Time, Weather, Plague, Danos, Whispers batch
  renderWorldControls(snap, force);

  if (state.activeTab === 'finley') drawWorldMap();
}

function renderFinleyOffersCarousel(liveOffers, catOffers) {
  const track = $('finley-offers-track');
  if (!track) return;
  clearNode(track);

  const catByGuid = new Map();
  for (const co of catOffers) catByGuid.set(String(co.offerGuid), co);

  const list = liveOffers.length
    ? liveOffers.map((lo) => {
        const co = catByGuid.get(String(lo.offerGuid)) || {};
        return { ...co, ...lo, _isLive: true };
      })
    : catOffers.slice(0, 18).map((co) => ({ ...co, _isLive: false }));

  const offersTitleEl = $('lbl-finley-offers');
  if (offersTitleEl) {
    offersTitleEl.textContent = list.length > 0
      ? t(`易物库存 (${list.length})`, `Barter Stock (${list.length})`)
      : t('易物与库存商品', 'Barter Offers & Stock');
  }

  if (!list.length) {
    track.appendChild(el('p', 'empty-state', t('等待易物目录加载…', 'Waiting for barter offers…')));
    return;
  }

  const frag = document.createDocumentFragment();
  for (const o of list) {
    const card = el('div', 'offer-card');
    if (o.isFixed) card.classList.add('is-fixed');

    const top = el('div', 'offer-top');
    const ic = el('img', 'offer-icon');
    ic.alt = '';
    ic.loading = 'lazy';
    const rMeta = api.itemsByGuid.get(String(o.rewardItemGuid || o.itemGuid || '0'));
    const rIdx = Number.isFinite(Number(o.rewardIcon)) && Number(o.rewardIcon) >= 0
      ? Number(o.rewardIcon)
      : (rMeta && rMeta.icon >= 0 ? rMeta.icon : -1);
    if (rIdx >= 0) setImgSrc(ic, itemIconUrl(rIdx));
    else ic.hidden = true;

    const rName = getLang() === 'en'
      ? (o.rewardItemNameEn || rMeta?.nameEn || o.rewardItemNameZh || 'Item')
      : (o.rewardItemNameZh || rMeta?.nameZh || o.rewardItemNameEn || '物品');
    const qty = o.quantity || o.rewardCount || 1;
    top.appendChild(ic);
    top.appendChild(el('div', 'offer-name', qty > 1 ? `${rName} ×${qty}` : rName));

    const cost = el('div', 'offer-cost');
    const cMeta = api.itemsByGuid.get(String(o.costItemGuid || '0'));
    const cIdx = Number.isFinite(Number(o.costIcon)) && Number(o.costIcon) >= 0
      ? Number(o.costIcon)
      : (cMeta && cMeta.icon >= 0 ? cMeta.icon : -1);
    if (cIdx >= 0) {
      const ci = el('img', 'offer-cost-icon');
      ci.alt = '';
      ci.loading = 'lazy';
      setImgSrc(ci, itemIconUrl(cIdx));
      cost.appendChild(ci);
    }
    const cName = getLang() === 'en'
      ? (o.costItemNameEn || cMeta?.nameEn || o.costItemNameZh || '?')
      : (o.costItemNameZh || cMeta?.nameZh || o.costItemNameEn || '?');
    cost.appendChild(el('span', '', `${cName} ×${o.costAmount || o.costCount || 1}`));

    const metaRow = el('div', 'offer-meta-row');
    const tag = el('span', `offer-tag ${o.isFixed ? 'is-fixed' : ''}`, o.isFixed ? t('固定', 'Fixed') : t('轮换', 'Rotating'));
    metaRow.appendChild(tag);
    if (o._isLive && o.remainingStock !== undefined) {
      metaRow.appendChild(el('span', '', t(`余 ${o.remainingStock}`, `${o.remainingStock} left`)));
    } else if (o.questGateZh || o.questGateEn) {
      metaRow.appendChild(el('span', '', t('任务', 'Quest')));
    }

    card.appendChild(top);
    card.appendChild(cost);
    card.appendChild(metaRow);
    frag.appendChild(card);
  }
  track.appendChild(frag);
}

function renderWeatherControls(snap) {
  const { selectedId, label } = weatherReadout(snap.weather);
  $('val-weather-preset').textContent = label;
  for (const btn of document.querySelectorAll('.weather-btn')) {
    const id = Number(btn.dataset.weather);
    btn.disabled = !canSetWeatherPreset(snap, id);
    btn.classList.toggle('is-active', id === selectedId);
    btn.setAttribute('aria-pressed', String(id === selectedId));
  }
}

function renderWorldControls(snap, force = false) {
  const realm = canEditRealm(snap);
  const rt = snap.realmTime || {};
  const hour = Number(rt.hourOfDay) || 0;
  const hh = String(Math.floor(hour) % 24).padStart(2, '0');
  const mm = String(Math.floor((hour % 1) * 60)).padStart(2, '0');
  const phase = getLang() === 'en' ? (rt.phaseEn || '') : (rt.phaseZh || '');
  $('badge-world-time').textContent = rt.available ? `${hh}:${mm}${phase ? ` · ${phase}` : ''}` : '--:--';

  const pauseEl = $('tgl-clock-pause');
  pauseEl.disabled = !realm || !rt.writable;
  if (pauseEl.checked !== Boolean(rt.paused)) pauseEl.checked = Boolean(rt.paused);

  const todActive = hour >= 4 && hour < 9 ? 'dawn'
    : hour >= 9 && hour < 17 ? 'noon'
    : hour >= 17 && hour < 21 ? 'dusk' : 'night';
  for (const btn of document.querySelectorAll('.tod-btn')) {
    btn.disabled = !realm || !rt.writable;
    btn.classList.toggle('is-active', rt.available && btn.dataset.tod === todActive);
  }

  renderWeatherControls(snap);

  // Plague / Pestilence
  const p = snap.pestilence || {};
  const outbreak = Boolean(p.outbreakActive);
  const outbreakCount = Math.max(1, Number(p.activeOutbreakCount) || 0);
  if (p.available) {
    const pZone = getLang() === 'en' ? (p.zoneEn || p.zoneZh || '') : (p.zoneZh || p.zoneEn || '');
    $('plague-title').textContent = t(`全球瘟疫 Lv.${p.globalPlagueLevel || 0}`, `Global Plague Lv.${p.globalPlagueLevel || 0}`);
    $('plague-sub').textContent = (outbreak || p.active)
      ? `${pZone || t('疫区爆发中', 'Outbreak active')}${p.corruptionPct ? ` · ${Math.round(p.corruptionPct)}%` : ''}`
      : t('当前无剧烈瘟疫爆发', 'No active major outbreak');
    const badgeEl = $('plague-badge');
    badgeEl.textContent = outbreak
      ? t(`灾地中 ×${outbreakCount}`, `Outbreak ×${outbreakCount}`)
      : t('无灾地', 'Clear');
    badgeEl.classList.toggle('is-clear', !outbreak);
  } else {
    $('plague-title').textContent = t('全球瘟疫等级 --', 'Global Plague --');
    $('plague-sub').textContent = t('等待进入游戏世界读取', 'Enter world to read plague state');
    const badgeEl = $('plague-badge');
    badgeEl.textContent = '--';
    badgeEl.classList.remove('is-clear');
  }
  const cleanseBtn = $('btn-cleanse-pestilence');
  if (cleanseBtn) {
    cleanseBtn.disabled = !realm || !p.cleanseAvailable;
    cleanseBtn.dataset.worldRev = Number.isSafeInteger(snap?.worldRevision) ? String(snap.worldRevision) : '';
  }

  // Danos Construction Projects
  const projs = Array.isArray(snap.danosProjects) ? snap.danosProjects : [];
  $('btn-danos-finish').disabled = !realm || !snap.danosCanInstantFinish;
  $('btn-unlock-whispers').disabled = !realm || !snap.whispersCanUnlockAll;

  const activeProjs = projs.filter((d) => !d.completed);
  $('val-danos-sub').textContent = projs.length
    ? t(`进行中 ${activeProjs.length} / 总计 ${projs.length}`, `${activeProjs.length} active / ${projs.length} total`)
    : t('暂无进行中的建造项目', 'No active projects');

  const dSig = `${projs.length}:${activeProjs.map((d) => `${d.projectGuid}:${d.remainingSeconds}`).join(',')}:${getLang()}`;
  if (force || dSig !== state.lastDanosSig) {
    state.lastDanosSig = dSig;
    const dList = $('danos-project-list');
    clearNode(dList);
    for (const d of projs.slice(0, 6)) {
      const row = el('div', 'danos-proj-row');
      const name = getLang() === 'en' ? (d.nameEn || d.nameZh) : (d.nameZh || d.nameEn);
      row.appendChild(el('span', '', name || t('建造项目', 'Project')));
      row.appendChild(el('span', 'mono-val', d.completed ? t('已完成', 'Done') : formatDuration(d.remainingSeconds)));
      dList.appendChild(row);
    }
  }
}

// ==================== INTERACTIVE WORLD MAP (ISOLA SACRA / BLACK TRENCH) ====================
function isSurfaceUv(u, v) {
  return u >= -0.05 && u <= 1.05 && v >= -0.05 && v <= 1.05;
}

const TRENCH_FRAME_BOUNDS = Object.freeze({
  minX: -150, maxX: 190,
  minZ: -1280, maxZ: -1040,
  centerX: 20, centerZ: -1160,
});

function getMobileBaseMapSize(W, H) {
  return state.mapTrench ? Math.min(W, H) : Math.max(W, H);
}

function applyMobileTrenchFraming(W, H) {
  if (!(W > 10 && H > 10)) {
    const m = getWorldMapMetrics();
    if (m) {
      W = m.W;
      H = m.H;
    }
  }
  if (!(W > 10 && H > 10)) {
    state.mapZoom = 1.65;
    state.mapPanX = 0;
    state.mapPanY = 0;
    state.mapTrenchNeedsFrame = true;
    return;
  }
  const nw = projectActiveMap(true, TRENCH_FRAME_BOUNDS.minX, TRENCH_FRAME_BOUNDS.maxZ);
  const se = projectActiveMap(true, TRENCH_FRAME_BOUNDS.maxX, TRENCH_FRAME_BOUNDS.minZ);
  const center = projectActiveMap(true, TRENCH_FRAME_BOUNDS.centerX, TRENCH_FRAME_BOUNDS.centerZ);
  const uSpan = Math.max(0.1, Math.abs(se.u - nw.u));
  const vSpan = Math.max(0.1, Math.abs(se.v - nw.v));
  const baseSize = Math.min(W, H);
  const zoomX = (W * 0.90) / (baseSize * uSpan);
  const zoomY = (H * 0.88) / (baseSize * vSpan);
  state.mapZoom = clamp(Math.min(zoomX, zoomY), 1.35, 2.4);
  const drawSize = baseSize * state.mapZoom;
  state.mapPanX = (0.5 - center.u) * drawSize;
  state.mapPanY = (0.5 - center.v) * drawSize;
  clampMapPan(W, H);
  state.mapTrenchNeedsFrame = false;
}

function syncMobileMapChrome() {
  const trench = Boolean(state.mapTrench);
  const titleEl = $('title-world-map');
  if (titleEl) {
    titleEl.textContent = trench
      ? t('黑沟渠 · 酒窖地图', 'Black Trench Map')
      : t('圣地岛世界地图', 'Isola Sacra Map');
  }
  const insetWrap = $('map-inset-chips')?.closest('.map-inset-wrap');
  if (insetWrap) insetWrap.hidden = trench;
  const trenchChip = $('chip-layer-trench');
  if (trenchChip) {
    trenchChip.textContent = t('黑沟渠', 'Trench');
    trenchChip.classList.toggle('is-selected', trench);
    trenchChip.setAttribute('aria-pressed', String(trench));
  }
}

function switchMobileActiveMap(nextTrench, { keepFollow = true } = {}) {
  state.mapTrench = Boolean(nextTrench);
  if (state.mapTrench) {
    applyMobileTrenchFraming();
  } else {
    state.mapZoom = 1.0;
    state.mapPanX = 0;
    state.mapPanY = 0;
    state.mapTrenchNeedsFrame = false;
  }
  state.mapAutoZoomed = false;
  state.mapPointers.clear();
  state.mapDragStart = null;
  if (!keepFollow) setMapFollowHero(false);
  syncMobileMapChrome();
}

function syncMobileActiveMapFromPose(snap) {
  if (!snap || snap.inWorld === false) {
    state.lastHeroInTrench = false;
    state.mapViewOverride = null;
    if (state.mapTrench) switchMobileActiveMap(false, { keepFollow: true });
    return;
  }
  if (!snap.heroPosValid || !snap.heroPos) return;
  const heroInTrench = inBlackTrench(snap.heroPos.x, snap.heroPos.z);
  if (state.poseTarget.valid && heroInTrench !== state.lastHeroInTrench) {
    state.mapViewOverride = null;
  }
  state.lastHeroInTrench = heroInTrench;
  const desired = state.mapViewOverride !== null ? state.mapViewOverride : heroInTrench;
  if (desired !== state.mapTrench) {
    switchMobileActiveMap(desired, { keepFollow: true });
  }
}

function focusMobileTrenchPin(x, z) {
  if (!inBlackTrench(x, z)) return;
  state.mapViewOverride = true;
  if (!state.mapTrench) switchMobileActiveMap(true, { keepFollow: false });
  else setMapFollowHero(false);
  const m = getWorldMapMetrics();
  if (m) {
    const uv = projectActiveMap(true, x, z, state.mapProj);
    state.mapTrenchNeedsFrame = false;
    state.mapZoom = Math.max(state.mapZoom, 1.8);
    const drawSize = getMobileBaseMapSize(m.W, m.H) * state.mapZoom;
    state.mapPanX = (0.5 - uv.u) * drawSize;
    state.mapPanY = (0.5 - uv.v) * drawSize;
    clampMapPan(m.W, m.H);
    drawWorldMap();
  }
}

function renderMapInsetChips(snap) {
  const row = $('map-inset-chips');
  if (!row) return;
  syncMobileMapChrome();
  clearNode(row);
  const f = snap.finley || {};
  const wsLive = Array.isArray(snap.whispers) ? snap.whispers : [];
  const wsLiveByIdx = new Map(wsLive.map((w) => [Number(w.catalogIndex), w]));
  const spots = (state.finleyCatalog && Array.isArray(state.finleyCatalog.spots)) ? state.finleyCatalog.spots : [];
  const whispers = (state.whispersCatalog && Array.isArray(state.whispersCatalog.whispers)) ? state.whispersCatalog.whispers : [];

  const frag = document.createDocumentFragment();

  // Underground / interior Finley spots
  for (const s of spots) {
    if (!s.isUnderground && !s.isInterior) continue;
    const isAct = Number(f.activeSpotIndex) === Number(s.index) && Number(f.state) === 2;
    const chip = el('button', 'inset-chip is-finley');
    chip.type = 'button';
    const label = getLang() === 'en' ? (s.nameEn || s.nameZh) : (s.nameZh || s.nameEn);
    chip.textContent = `${isAct ? '★ ' : ''}${t('芬利', 'Finley')} · ${label}`;
    chip.addEventListener('click', () => {
      if (inBlackTrench(s.x, s.z)) focusMobileTrenchPin(s.x, s.z);
      openMapPinSheet({ kind: 'finley', spot: s, isActive: isAct });
    });
    frag.appendChild(chip);
  }

  // Underground / interior Whispers (3-state: Yellow FT / White Activated / Grey Locked)
  for (const w of whispers) {
    if (!w.isUnderground && !w.isInterior && isSurfaceUv(w.mapU, w.mapV)) continue;
    const live = wsLiveByIdx.get(Number(w.catalogIndex));
    const ft = Boolean(live && live.fastTravelUnlocked);
    const act = Boolean(live && live.unlocked);
    const stCls = ft ? 'is-fast-travel' : (act ? 'is-activated' : '');
    const chip = el('button', `inset-chip ${stCls}`.trim());
    chip.type = 'button';
    chip.textContent = getLang() === 'en' ? (w.nameEn || w.nameZh) : (w.nameZh || w.nameEn);
    chip.addEventListener('click', () => {
      if (inBlackTrench(w.x, w.z)) focusMobileTrenchPin(w.x, w.z);
      openMapPinSheet({ kind: 'whisper', whisper: w, live });
    });
    frag.appendChild(chip);
  }

  row.appendChild(frag);
}

function drawWorldMap() {
  const canvas = $('world-map-canvas');
  if (!canvas || state.activeTab !== 'finley') return;
  const rect = canvas.getBoundingClientRect();
  if (rect.width < 10 || rect.height < 10) return;

  const dpr = Math.min(window.devicePixelRatio || 1, 2);
  const cw = Math.round(rect.width * dpr);
  const ch = Math.round(rect.height * dpr);
  if (canvas.width !== cw || canvas.height !== ch) {
    canvas.width = cw;
    canvas.height = ch;
  }

  const ctx = canvas.getContext('2d');
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  const W = rect.width;
  const H = rect.height;
  ctx.clearRect(0, 0, W, H);

  const trench = Boolean(state.mapTrench);
  if (trench && state.mapTrenchNeedsFrame) {
    applyMobileTrenchFraming(W, H);
  }
  if (trench) {
    ctx.fillStyle = '#020303';
    ctx.fillRect(0, 0, W, H);
  }
  const baseSize = getMobileBaseMapSize(W, H);
  clampMapPan(W, H);
  const drawSize = baseSize * state.mapZoom;
  const ox = (W - drawSize) / 2 + state.mapPanX;
  const oy = (H - drawSize) / 2 + state.mapPanY;

  const mapImg = trench ? state.mapImages.MapBlackTrench : state.mapImages.MapIsolaSacra;
  if (mapImg && mapImg.complete && mapImg.naturalWidth > 0) {
    ctx.drawImage(mapImg, ox, oy, drawSize, drawSize);
  } else {
    ctx.fillStyle = '#181614';
    ctx.fillRect(ox, oy, drawSize, drawSize);
    ctx.fillStyle = '#8A8072';
    ctx.font = '600 12px sans-serif';
    ctx.textAlign = 'center';
    ctx.fillText(
      trench ? t('黑沟渠地图加载中…', 'Loading Black Trench…') : t('地图加载中…', 'Loading Isola Sacra…'),
      W / 2, H / 2
    );
  }

  const snap = api.lastSnapshot || {};
  const toScreen = (u, v) => ({ x: ox + u * drawSize, y: oy + v * drawSize });
  const pinUv = (pin) => (trench ? projectActiveMap(true, pin.x, pin.z, state.mapProj) : { u: pin.mapU, v: pin.mapV });
  const hitboxes = [];
  const tSec = performance.now() / 1000;

  // Plague bloom (surface only)
  if (!trench && state.mapLayers.plague && snap.pestilence && snap.pestilence.active) {
    const pPos = toScreen(0.54, 0.50);
    const grad = ctx.createRadialGradient(pPos.x, pPos.y, 4, pPos.x, pPos.y, drawSize * 0.22);
    grad.addColorStop(0, 'rgba(184, 127, 214, 0.34)');
    grad.addColorStop(1, 'rgba(184, 127, 214, 0)');
    ctx.fillStyle = grad;
    ctx.beginPath();
    ctx.arc(pPos.x, pPos.y, drawSize * 0.22, 0, Math.PI * 2);
    ctx.fill();
  }

  // Dashed golden route line from active Finley spot to its nearest fast-travel-unlocked Whisper
  if (state.mapLayers.finley && state.finleyCatalog && Array.isArray(state.finleyCatalog.spots)) {
    const f = snap.finley || {};
    const activeSpot = state.finleyCatalog.spots.find((s) =>
      (Number(f.state) === 2 && Number(f.activeSpotIndex) === Number(s.index)) ||
      (Number(f.state) === 1 && s.kind === 'trapped'));
    if (activeSpot && activeSpot.kind !== 'sacrament_sign' && onActiveMap(trench, activeSpot)) {
      const nearest = resolveNearestFastTravelWhisper(activeSpot, snap);
      const nw = nearest.whisper;
      if (nw && onActiveMap(trench, nw)) {
        const fUv = pinUv(activeSpot);
        const wUv = pinUv(nw);
        const pF = toScreen(fUv.u, fUv.v);
        const pW = toScreen(wUv.u, wUv.v);
        ctx.save();
        ctx.setLineDash([6, 4]);
        ctx.strokeStyle = 'rgba(246, 223, 30, 0.9)';
        ctx.lineWidth = 2.2;
        ctx.beginPath();
        ctx.moveTo(pF.x, pF.y);
        ctx.lineTo(pW.x, pW.y);
        ctx.stroke();
        ctx.setLineDash([]);
        ctx.strokeStyle = '#F6DF1E';
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.arc(pW.x, pW.y, 14, 0, Math.PI * 2);
        ctx.stroke();
        ctx.restore();
      }
    }
  }

  // Active-map Whispers (official CerimWhispersMapIcon swirl: Yellow FT / White Activated / Grey Locked)
  if (state.mapLayers.whispers && state.whispersCatalog && Array.isArray(state.whispersCatalog.whispers)) {
    const liveByIdx = getMobileWhisperLiveMap(snap);

    for (const w of state.whispersCatalog.whispers) {
      if (!onActiveMap(trench, w)) continue;
      const wUv = pinUv(w);
      const pt = toScreen(wUv.u, wUv.v);
      if (pt.x < -20 || pt.x > W + 20 || pt.y < -20 || pt.y > H + 20) continue;
      const live = liveByIdx.get(Number(w.catalogIndex));
      const activated = Boolean(live && live.unlocked);
      const ftUnlocked = Boolean(live && live.fastTravelUnlocked);
      const variant = ftUnlocked ? 'fastTravel' : (activated ? 'activated' : 'locked');
      const sz = ftUnlocked ? 20 : (activated ? 18 : 15);
      const sprite = getTintedWhisperCanvas(variant);

      if (ftUnlocked) {
        ctx.beginPath();
        ctx.arc(pt.x, pt.y, 12, 0, Math.PI * 2);
        ctx.fillStyle = 'rgba(246, 223, 30, 0.22)';
        ctx.fill();
      } else if (activated) {
        ctx.beginPath();
        ctx.arc(pt.x, pt.y, 10, 0, Math.PI * 2);
        ctx.fillStyle = 'rgba(250, 248, 242, 0.14)';
        ctx.fill();
      }

      if (sprite) {
        ctx.save();
        ctx.globalAlpha = ftUnlocked ? 1 : (activated ? 0.94 : 0.55);
        ctx.drawImage(sprite, pt.x - sz / 2, pt.y - sz / 2, sz, sz);
        ctx.restore();
      } else {
        ctx.beginPath();
        ctx.arc(pt.x, pt.y, ftUnlocked ? 6 : 5, 0, Math.PI * 2);
        ctx.fillStyle = MOBILE_WHISPER_COLORS[variant];
        ctx.fill();
      }

      hitboxes.push({ x: pt.x, y: pt.y, r: 22, payload: { kind: 'whisper', whisper: w, live } });
    }
  }

  // Active-map Finley Spots
  if (state.mapLayers.finley && state.finleyCatalog && Array.isArray(state.finleyCatalog.spots)) {
    const f = snap.finley || {};
    const pinAct = state.mapImages.FinleyPortraitPin;
    const pinOff = state.mapImages.FinleyMapPin;

    for (const s of state.finleyCatalog.spots) {
      if (s.kind === 'sacrament_sign' || !onActiveMap(trench, s)) continue;
      const sUv = pinUv(s);
      const pt = toScreen(sUv.u, sUv.v);
      const isActive = (Number(f.state) === 2 && Number(f.activeSpotIndex) === Number(s.index))
        || (Number(f.state) === 1 && s.kind === 'trapped');

      if (isActive) {
        if (!PREFERS_REDUCED_MOTION) {
          const pulse = (tSec % 2.2) / 2.2;
          const r = 14 + pulse * 24;
          ctx.beginPath();
          ctx.arc(pt.x, pt.y, r, 0, Math.PI * 2);
          ctx.strokeStyle = `rgba(207, 166, 91, ${(1 - pulse) * 0.75})`;
          ctx.lineWidth = 2.2;
          ctx.stroke();
        }
        if (pinAct && pinAct.complete && pinAct.naturalWidth > 0) {
          ctx.drawImage(pinAct, pt.x - 18, pt.y - 18, 36, 36);
        } else {
          ctx.beginPath();
          ctx.arc(pt.x, pt.y, 11, 0, Math.PI * 2);
          ctx.fillStyle = '#CFA65B';
          ctx.fill();
        }
        // High-contrast inline callout pill beside active Finley pin (Scheme A parity)
        const fName = getLang() === 'en' ? (s.nameEn || s.nameZh) : (s.nameZh || s.nameEn);
        const fDist = Number(f.distanceToHero);
        const fDistTxt = Number.isFinite(fDist) && fDist > 0 ? ` · ${Math.round(fDist)}m` : '';
        const callout = `${t('芬利', 'Finley')} #${Number(s.index) + 1} ${fName}${fDistTxt}`;
        ctx.save();
        ctx.font = '600 11px sans-serif';
        ctx.textAlign = 'left';
        ctx.textBaseline = 'middle';
        const tw = Math.ceil(ctx.measureText(callout).width);
        const pw = tw + 14;
        const ph = 22;
        const viewW = canvas.clientWidth || 320;
        const viewH = canvas.clientHeight || 320;
        let lx = pt.x + 22;
        if (lx + pw > viewW - 8) lx = pt.x - 22 - pw;
        lx = Math.max(8, Math.min(viewW - pw - 8, lx));
        const ly = Math.max(8, Math.min(viewH - ph - 8, pt.y - ph / 2));
        ctx.fillStyle = 'rgba(18, 16, 14, 0.92)';
        ctx.strokeStyle = 'rgba(207, 166, 91, 0.85)';
        ctx.lineWidth = 1;
        ctx.beginPath();
        if (ctx.roundRect) ctx.roundRect(lx, ly, pw, ph, 11);
        else ctx.rect(lx, ly, pw, ph);
        ctx.fill();
        ctx.stroke();
        ctx.fillStyle = '#F3D796';
        ctx.fillText(callout, lx + 7, ly + ph / 2 + 0.5);
        ctx.restore();
      } else {
        ctx.save();
        ctx.globalAlpha = s.kind === 'trapped' ? 0.5 : 0.85;
        if (pinOff && pinOff.complete && pinOff.naturalWidth > 0) {
          ctx.drawImage(pinOff, pt.x - 12, pt.y - 12, 24, 24);
        } else {
          ctx.beginPath();
          ctx.arc(pt.x, pt.y, 6, 0, Math.PI * 2);
          ctx.fillStyle = '#A39889';
          ctx.fill();
        }
        ctx.restore();
      }
      hitboxes.push({ x: pt.x, y: pt.y, r: isActive ? 26 : 20, payload: { kind: 'finley', spot: s, isActive } });
    }
  }

  // Hero arrow / dot
  if (state.mapLayers.hero && snap.heroPosValid && snap.heroPos) {
    const hx = state.poseSmooth.valid ? state.poseSmooth.x : (snap.heroPos.x || 0);
    const hz = state.poseSmooth.valid ? state.poseSmooth.z : (snap.heroPos.z || 0);
    const hyaw = state.poseSmooth.hasYaw ? state.poseSmooth.yaw : (Number(snap.heroYaw) || 0);
    if (inBlackTrench(hx, hz) === trench) {
      const uv = projectActiveMap(trench, hx, hz, state.mapProj);
      if (isSurfaceUv(uv.u, uv.v)) {
        const pt = toScreen(uv.u, uv.v);
        drawPlayerDirectionArrow(ctx, pt.x, pt.y, hyaw, 22);
      }
    }
  }

  state.mapPinsHitbox = hitboxes;
}

function startMapPulseLoop() {
  if (state.mapRafId || PREFERS_REDUCED_MOTION) return;
  state.mapLastTs = performance.now();
  const tick = (ts) => {
    if (state.activeTab !== 'finley' || document.visibilityState !== 'visible') {
      state.mapRafId = 0;
      state.mapLastTs = 0;
      return;
    }
    const now = Number.isFinite(ts) ? ts : performance.now();
    const dt = state.mapLastTs ? Math.min(Math.max((now - state.mapLastTs) / 1000, 0.001), 0.1) : 0.016;
    state.mapLastTs = now;
    stepPoseSmooth(dt);
    stepMapFollow(dt);
    drawWorldMap();
    state.mapRafId = requestAnimationFrame(tick);
  };
  state.mapRafId = requestAnimationFrame(tick);
}

function stopMapPulseLoop() {
  if (state.mapRafId) {
    cancelAnimationFrame(state.mapRafId);
    state.mapRafId = 0;
  }
  state.mapLastTs = 0;
}

function getWorldMapMetrics() {
  const canvas = $('world-map-canvas');
  if (!canvas) return null;
  const rect = canvas.getBoundingClientRect();
  if (rect.width < 10 || rect.height < 10) return null;
  return { W: rect.width, H: rect.height };
}

function clampMapPan(W, H) {
  if (!(W > 0 && H > 0)) {
    const m = getWorldMapMetrics();
    if (!m) return;
    W = m.W;
    H = m.H;
  }
  const drawSize = getMobileBaseMapSize(W, H) * state.mapZoom;
  const maxPanX = Math.max(0, (drawSize - W) / 2);
  const maxPanY = Math.max(0, (drawSize - H) / 2);
  state.mapPanX = clamp(state.mapPanX, -maxPanX, maxPanX);
  state.mapPanY = clamp(state.mapPanY, -maxPanY, maxPanY);
}

function setMapFollowHero(on) {
  const next = Boolean(on);
  state.mapFollowHero = next;
  const btn = $('btn-map-follow');
  if (btn) {
    btn.classList.toggle('is-active', next);
    btn.setAttribute('aria-pressed', String(next));
    btn.title = next ? t('跟随角色：开', 'Follow Hero: On') : t('跟随角色：关', 'Follow Hero: Off');
  }
}

function stepMapFollow(dt) {
  if (!state.mapFollowHero || state.mapPointers.size > 0) return;
  const snap = api.lastSnapshot;
  const hasHero = state.poseSmooth.valid || (snap && snap.heroPosValid && snap.heroPos);
  if (!hasHero) return;
  const m = getWorldMapMetrics();
  if (!m) return;
  const { W, H } = m;

  const hx = state.poseSmooth.valid ? state.poseSmooth.x : (Number(snap?.heroPos?.x) || 0);
  const hz = state.poseSmooth.valid ? state.poseSmooth.z : (Number(snap?.heroPos?.z) || 0);
  const trench = Boolean(state.mapTrench);
  if (inBlackTrench(hx, hz) !== trench) return;
  const uv = projectActiveMap(trench, hx, hz, state.mapProj);
  if (!isSurfaceUv(uv.u, uv.v)) return;

  if (!state.mapAutoZoomed && state.mapZoom < 1.35) {
    state.mapZoom = 1.8;
    state.mapAutoZoomed = true;
  }

  const drawSize = getMobileBaseMapSize(W, H) * state.mapZoom;
  const maxPanX = Math.max(0, (drawSize - W) / 2);
  const maxPanY = Math.max(0, (drawSize - H) / 2);

  const yaw = state.poseSmooth.hasYaw ? state.poseSmooth.yaw : (Number(snap?.heroYaw) || 0);
  const lead = Math.min(W, H) * 0.09;
  const leadX = Math.sin(yaw) * lead;
  const leadY = -Math.cos(yaw) * lead;

  const targetPanX = clamp((0.5 - uv.u) * drawSize - leadX, -maxPanX, maxPanX);
  const targetPanY = clamp((0.5 - uv.v) * drawSize - leadY, -maxPanY, maxPanY);

  const dx = targetPanX - state.mapPanX;
  const dy = targetPanY - state.mapPanY;
  const dist = Math.hypot(dx, dy);
  const deadzone = Math.min(W, H) * 0.06;

  if (dt >= 1) {
    state.mapPanX = targetPanX;
    state.mapPanY = targetPanY;
  } else if (dist > deadzone) {
    const alpha = 1 - Math.exp(-4.8 * Math.min(Math.max(dt, 0.001), 0.1));
    state.mapPanX += dx * alpha;
    state.mapPanY += dy * alpha;
  }
  clampMapPan(W, H);
  state.mapTrenchNeedsFrame = false;
}

function openMapPinSheet(payload) {
  const titleEl = $('sheet-map-pin-title');
  const badgesEl = $('pin-sheet-badges');
  const descEl = $('pin-sheet-desc');
  const coordsEl = $('pin-sheet-coords');
  const actionsEl = $('pin-sheet-actions');
  clearNode(badgesEl);
  clearNode(actionsEl);

  const snap = api.lastSnapshot || {};

  if (payload.kind === 'finley') {
    const s = payload.spot;
    titleEl.textContent = getLang() === 'en' ? (s.nameEn || s.nameZh) : (s.nameZh || s.nameEn);
    badgesEl.appendChild(el('span', 'insp-chip', payload.isActive ? t('芬利当前在此', 'Finley is here') : t('轮换出没点', 'Roaming spot')));
    if (s.regionZh || s.regionEn) {
      badgesEl.appendChild(el('span', 'insp-chip', getLang() === 'en' ? s.regionEn : s.regionZh));
    }
    descEl.textContent = getLang() === 'en' ? (s.landmarkTipEn || '') : (s.landmarkTipZh || '');
    const nearestW = resolveNearestFastTravelWhisper(s, snap);
    if (nearestW.whisper) {
      const wn = getLang() === 'en' ? (nearestW.whisper.nameEn || nearestW.whisper.nameZh) : (nearestW.whisper.nameZh || nearestW.whisper.nameEn);
      badgesEl.appendChild(el('span', 'insp-chip', (nearestW.fastTravelVerified ? t('最近快传: ', 'Nearest FT: ') : t('最近低语: ', 'Nearest: ')) + wn));
    }
    coordsEl.textContent = `X: ${Number(s.x || 0).toFixed(1)} · Y: ${Number(s.y || 0).toFixed(1)} · Z: ${Number(s.z || 0).toFixed(1)}`;

    if (payload.isActive) {
      const btnRestock = el('button', 'm3-btn-tonal-gold full-w', t('一键补货 (全部商人)', 'Restock All Vendors'));
      btnRestock.type = 'button';
      btnRestock.disabled = !canEditRealm(snap) || !(snap.finley?.canRestock || snap.vendorsCanRestock);
      btnRestock.addEventListener('click', () => {
        playSfx('primary');
        haptic('success');
        notifyRequest(api.restockVendors(), t('已请求补货', 'Restock requested')).catch(() => {});
        closeSheet('sheet-map-pin');
      });
      actionsEl.appendChild(btnRestock);
    } else if (s.kind === 'roaming' && snap.finley?.canRelocate) {
      const btnReloc = el('button', 'm3-btn-tonal-gold full-w', t('切换芬利至此点位', 'Relocate Finley Here'));
      btnReloc.type = 'button';
      btnReloc.addEventListener('click', () => {
        playSfx('primary');
        haptic('success');
        notifyRequest(api.relocateFinley(s.index), t('已请求切换点位', 'Relocate requested')).catch(() => {});
        closeSheet('sheet-map-pin');
      });
      actionsEl.appendChild(btnReloc);
    }
  } else if (payload.kind === 'whisper') {
    const w = payload.whisper;
    const live = payload.live;
    titleEl.textContent = getLang() === 'en' ? (w.nameEn || w.nameZh) : (w.nameZh || w.nameEn);
    const ft = Boolean(live && live.fastTravelUnlocked);
    const act = Boolean(live && live.unlocked);
    badgesEl.appendChild(el('span', 'insp-chip', ft ? t('已解锁快速传送', 'Fast Travel Unlocked') : (act ? t('已激活 · 未解锁快传', 'Activated · No Fast Travel') : t('未激活', 'Unactivated'))));
    badgesEl.appendChild(el('span', 'insp-chip', getLang() === 'en' ? (w.regionEn || '') : (w.regionZh || '')));
    if (w.isUnderground || w.isInterior) badgesEl.appendChild(el('span', 'insp-chip', t('地下/室内', 'Underground')));
    descEl.textContent = live && Number(live.distanceToHero) > 0
      ? t(`距当前位置约 ${Math.round(live.distanceToHero)} 米`, `~${Math.round(live.distanceToHero)}m from hero`)
      : t('点击下方按钮可尝试解锁或传送。', 'Use actions below to unlock or warp.');
    coordsEl.textContent = `X: ${Number(w.x || 0).toFixed(1)} · Y: ${Number(w.y || 0).toFixed(1)} · Z: ${Number(w.z || 0).toFixed(1)}`;

    if (canEditRealm(snap) && snap.whispersCanTeleport) {
      const btnTp = el('button', 'm3-btn-tonal-gold full-w', t('传送至此低语', 'Warp to Whisper'));
      btnTp.type = 'button';
      btnTp.addEventListener('click', () => {
        playSfx('primary');
        haptic('success');
        notifyRequest(api.teleportWhisper(w.catalogIndex), t('正在传送…', 'Warping…')).catch(() => {});
        closeSheet('sheet-map-pin');
      });
      actionsEl.appendChild(btnTp);
    }
    if (canEditRealm(snap) && snap.whispersCanUnlockAll && (!live || !live.unlocked)) {
      const btnUnl = el('button', 'm3-btn-outlined full-w', t('解锁全部低语', 'Unlock All Whispers'));
      btnUnl.type = 'button';
      btnUnl.addEventListener('click', () => {
        playSfx('primary');
        haptic('success');
        notifyRequest(api.unlockAllWhispers(), t('已请求解锁全部低语', 'Unlocking whispers…')).catch(() => {});
        closeSheet('sheet-map-pin');
      });
      actionsEl.appendChild(btnUnl);
    }
  }

  openSheet('sheet-map-pin');
}

function openFinleySpotsSheet() {
  const box = $('finley-spots-list');
  if (!box) return;
  clearNode(box);
  const spots = (state.finleyCatalog && Array.isArray(state.finleyCatalog.spots)) ? state.finleyCatalog.spots : [];
  const f = (api.lastSnapshot && api.lastSnapshot.finley) || {};
  if (!spots.length) {
    box.appendChild(el('p', 'empty-state', t('等待芬利点位数据加载…', 'Waiting for Finley spots…')));
  } else {
    const frag = document.createDocumentFragment();
    for (const s of spots) {
      if (s.kind === 'sacrament_sign') continue;
      const isAct = Number(f.state) === 2 && Number(f.activeSpotIndex) === Number(s.index);
      const card = el('div', `spot-row-card ${isAct ? 'is-active' : ''}`.trim());
      const meta = el('div', 'spot-row-meta');
      const name = getLang() === 'en' ? (s.nameEn || s.nameZh) : (s.nameZh || s.nameEn);
      meta.appendChild(el('div', 'spot-row-name', `${isAct ? '★ ' : ''}${name}`));
      const tip = getLang() === 'en' ? (s.landmarkTipEn || s.regionEn) : (s.landmarkTipZh || s.regionZh);
      const nw = resolveNearestFastTravelWhisper(s, api.lastSnapshot);
      const nwLabel = nw.whisper
        ? ((nw.fastTravelVerified ? t('最近快传: ', 'Nearest FT: ') : t('最近低语: ', 'Nearest: ')) + (getLang() === 'en' ? nw.whisper.nameEn : nw.whisper.nameZh))
        : (nw.noneFastTravelUnlocked ? t('暂无快传低语', 'No FT Whisper') : '');
      meta.appendChild(el('div', 'spot-row-sub', [tip, nwLabel].filter(Boolean).join(' · ')));
      card.appendChild(meta);

      if (s.kind === 'roaming') {
        const btn = el('button', 'm3-mini-btn mini-gold', isAct ? t('当前', 'Here') : t('切换', 'Move'));
        btn.type = 'button';
        btn.disabled = isAct || !f.canRelocate;
        btn.addEventListener('click', () => {
          playSfx('primary');
          haptic('success');
          notifyRequest(api.relocateFinley(s.index), t('已请求切换芬利点位', 'Relocate requested')).catch(() => {});
          closeSheet('sheet-finley-spots');
        });
        card.appendChild(btn);
      }
      frag.appendChild(card);
    }
    box.appendChild(frag);
  }
  openSheet('sheet-finley-spots');
}

// ==================== TAB 3: INVENTORY, PRESETS & GOD-ROLL FORGE ====================
function renderBagCatChips() {
  const row = $('bag-cat-chips');
  if (!row) return;
  clearNode(row);
  const haloUrl = spriteUrl('TabSelectionRing');
  for (const tab of inventoryTabs) {
    const selected = state.bagFilterId === tab.id;
    const chip = el('button', 'm3-chip');
    chip.type = 'button';
    if (selected) chip.classList.add('is-selected');
    chip.setAttribute('aria-pressed', selected ? 'true' : 'false');

    const iconWrap = el('span', 'chip-cat-icon-wrap');
    const halo = el('img', 'chip-halo');
    halo.alt = '';
    setImgSrc(halo, haloUrl);
    const icon = el('img', 'chip-cat-icon');
    icon.alt = '';
    setImgSrc(icon, spriteUrl(selected ? tab.spriteSelected : tab.sprite));
    iconWrap.appendChild(halo);
    iconWrap.appendChild(icon);

    chip.appendChild(iconWrap);
    chip.appendChild(el('span', '', getLang() === 'en' ? tab.labelEn : tab.labelZh));
    chip.addEventListener('click', () => {
      state.bagFilterId = tab.id;
      haptic('click');
      renderBagCatChips();
      renderBag(api.lastSnapshot, true);
    });
    row.appendChild(chip);
  }
}

function getItemLabel(catItem, fallbackGuid) {
  if (!catItem) return fallbackGuid ? `GUID ${fallbackGuid.slice(-6)}` : t('未知物品', 'Unknown');
  return getLang() === 'en'
    ? (catItem.nameEn || catItem.nameZh || catItem.internalName || fallbackGuid)
    : (catItem.nameZh || catItem.nameEn || catItem.internalName || fallbackGuid);
}

function renderBag(snap, force = false) {
  const grid = $('inv-grid');
  const empty = $('inv-empty');
  if (!grid || !empty) return;
  if (!force && state.activeTab !== 'inventory') return;
  const worn = state.bagFilterId === 0;
  if (!force && snap && snap.bagRevision === state.lastBagRevRendered && (!worn || state.lastHands === handKey(snap))) return;
  state.lastHands = handKey(snap);
  grid.classList.toggle('worn-grid', worn);
  if (snap && Number.isFinite(snap.bagRevision)) state.lastBagRevRendered = snap.bagRevision;

  const items = (snap && Array.isArray(snap.bagItems)) ? snap.bagItems : [];
  const tokens = splitSearchTokens(state.bagSearch);

  const filtered = [];
  for (const bi of items) {
    const guid = String(bi.itemGuid || '0');
    const meta = api.itemsByGuid.get(guid);
    const cat = meta ? meta.cat : 15;
    if (!matchesBagFilter(cat, state.bagFilterId, bi.equipped)) continue;
    if (tokens.length) {
      const hay = `${meta?.nameZh || ''} ${meta?.nameEn || ''} ${meta?.internalName || ''} ${guid}`;
      if (!matchesTokens(hay, tokens)) continue;
    }
    filtered.push(bi);
  }

  const cells = worn && snap?.inWorld ? wornSlots(snap, filtered) : filtered;
  clearNode(grid);
  if (!cells.length) {
    empty.hidden = false;
    return;
  }
  empty.hidden = true;

  const selFrameUrl = spriteUrl('SlotSelectedFrame');
  const eqBadgeUrl = spriteUrl('SlotEquippedBadge');
  const exaltedUrl = spriteUrl('SlotExaltedIndicator');
  const frag = document.createDocumentFragment();

  for (const [index, bi] of cells.entries()) {
    if (!bi) { frag.appendChild(emptyWornSlot(index)); continue; }
    const guid = String(bi.itemGuid || '0');
    const meta = api.itemsByGuid.get(guid);
    const rarity = clampInt(bi.rarity, 0, 3, 0);
    const isSel = state.selectedBagRef
      && state.selectedBagRef.index === bi.refIndex
      && state.selectedBagRef.version === bi.refVersion;
    const isExalted = Array.isArray(bi.affixes)
      && bi.affixes.some((a) => a && Number(a.exaltStacks) > 0);

    const tile = el('button', 'inv-tile');
    tile.type = 'button';
    if (isSel) tile.classList.add('is-selected');
    tile.setAttribute('aria-label', `${getItemLabel(meta, guid)} Lv.${bi.level || 1}`);

    const bg = el('img', 'tile-bg');
    bg.alt = '';
    setImgSrc(bg, spriteUrl(RARITY_BG_SPRITES[rarity]));
    tile.appendChild(bg);

    if (isExalted && exaltedUrl) {
      const ex = el('img', 'tile-exalted');
      ex.alt = '';
      setImgSrc(ex, exaltedUrl);
      tile.appendChild(ex);
    }

    if (meta && meta.icon >= 0) {
      const ic = el('img', 'tile-icon');
      ic.alt = '';
      ic.loading = 'lazy';
      setImgSrc(ic, itemIconUrl(meta.icon));
      tile.appendChild(ic);
    }

    const frame = el('img', 'tile-frame');
    frame.alt = '';
    setImgSrc(frame, selFrameUrl);
    tile.appendChild(frame);

    if (!worn && bi.equipped) {
      const eq = el('img', 'tile-equipped');
      eq.alt = '';
      setImgSrc(eq, eqBadgeUrl);
      tile.appendChild(eq);
    }

    if (worn && index < 6 && bi.level) {
      tile.appendChild(el('span', 'worn-level', String(bi.level)));
    } else if (!worn && (bi.hasStats || (bi.level && bi.level > 1))) {
      tile.appendChild(el('span', 'tile-lvl', `L${bi.level || 1}`));
    }
    if (!worn && (bi.count || 0) > 1) {
      tile.appendChild(el('span', 'tile-count', String(bi.count)));
    }
    if (!worn && rarity > 0) {
      const rb = el('span', 'tile-rarity-bar');
      rb.style.background = RARITY_COLORS[rarity];
      tile.appendChild(rb);
    }

    tile.addEventListener('click', () => {
      state.selectedBagRef = { index: bi.refIndex, version: bi.refVersion };
      haptic('click');
      openItemInspector(bi);
    });
    frag.appendChild(tile);
  }
  grid.appendChild(frag);
}

async function openPresetsSheet(targetItem = null) {
  state.presetsTargetItem = targetItem;
  const banner = $('presets-forge-target');
  $('input-preset-name').disabled = $('btn-preset-save-current').disabled = !targetItem;
  $('input-preset-name').value = '';
  if (targetItem) {
    const meta = api.itemsByGuid.get(String(targetItem.itemGuid || '0'));
    banner.textContent = t(
      `锻造目标: ${getItemLabel(meta, String(targetItem.itemGuid || ''))} — 点模板可直接覆写`,
      `Forge target: ${getItemLabel(meta, String(targetItem.itemGuid || ''))}`
    );
  } else {
    banner.textContent = t('保存装备请从背包选择装备，再点「极品锻造」。', 'To save gear, open the item in your bag and choose Forge.');
  }
  banner.hidden = false;
  clearNode($('presets-list'));
  openSheet('sheet-presets');
  try {
    const [res, fRes] = await Promise.all([
      api.getPresets().catch(() => null),
      api.getForgePresets().catch(() => null),
    ]);
    state.presets = Array.isArray(res?.presets) ? res.presets : [];
    state.forgePresets = Array.isArray(fRes?.presets) ? fRes.presets : [];
    state.presetsLoaded = true;
  } catch {
    state.presets = [];
    state.forgePresets = [];
  }
  renderPresetsList();
}

function renderPresetsList() {
  const box = $('presets-list');
  const target = state.presetsTargetItem;
  if (!box) return;
  clearNode(box);

  if (!state.presets.length && !state.forgePresets.length) {
    box.appendChild(el('p', 'empty-state', t('暂无预设模板（请确认服务端已支持预设接口）', 'No presets available')));
    return;
  }

  const frag = document.createDocumentFragment();
  // Unified Gear Forge 2.0 Presets (shared with Win32 & /forge/)
  for (const fp of state.forgePresets) {
    const isTpl = fp.kind === 'template' || !fp.guid || String(fp.guid) === '0';
    const card = el('div', 'preset-card');
    const head = el('div', 'preset-head');
    head.appendChild(el('div', 'preset-title', fp.name || fp.id));
    head.appendChild(el('span', 'insp-chip', isTpl ? t('通用模板', 'Template') : t('工坊同步', 'Forge Synced')));
    const badges = el('div', 'preset-badges');
    const rBadge = el('span', 'insp-chip', rarityName(clampInt(fp.rarity, 0, 3, 2)));
    rBadge.style.color = RARITY_COLORS[clampInt(fp.rarity, 0, 3, 2)];
    badges.appendChild(rBadge);
    badges.appendChild(el('span', 'insp-chip', `Lv.${fp.level || 34}`));
    if (fp.sockets > 0) badges.appendChild(el('span', 'insp-chip', t(`${fp.sockets} 孔`, `${fp.sockets} sock`)));
    if (Array.isArray(fp.affixes)) badges.appendChild(el('span', 'insp-chip', t(`${fp.affixes.length} 词缀`, `${fp.affixes.length} affix`)));
    const acts = el('div', 'preset-actions');
    const btnApply = el('button', 'm3-btn-tonal-gold grow', target ? t('套用到所选装备', 'Apply to Selected') : t('从图鉴锻造', 'Forge New'));
    btnApply.type = 'button';
    btnApply.disabled = !api.lastSnapshot?.writeAllowed || (!target && isTpl);
    btnApply.addEventListener('click', () => {
      if (!$('sheet-presets').open || target !== state.presetsTargetItem) return;
      playSfx('primary'); haptic('success');
      const toAf = (x) => Array.isArray(x) ? { guid: String(x[0]), level: clampInt(x[1], 1, 10, 10), exaltStacks: clampInt(x[2], 0, 3, 0) } : { guid: String(x.guid), level: clampInt(x.level, 1, 10, 10), exaltStacks: clampInt(x.exaltStacks, 0, 3, 0) };
      const toGm = (x) => Array.isArray(x) ? { gemGuid: String(x[0]), level: clampInt(x[1], 0, 10, 0), exaltStacks: clampInt(x[2], 0, 3, 0), enchGuid: String(x[3] || '0') } : { gemGuid: String(x.gemGuid), level: clampInt(x.level, 0, 10, 0), exaltStacks: clampInt(x.exaltStacks, 0, 3, 0), enchGuid: String(x.enchGuid || '0') };
      const toRn = (x, i) => Array.isArray(x) ? { slot: i, runeGuid: String(x[0] || '0'), unlocked: Boolean(x[1]) } : { slot: clampInt(x.slot, 0, 7, i), runeGuid: String(x.runeGuid || '0'), unlocked: x.unlocked !== false };
      const payload = {
        mode: target ? 'edit' : 'grant_and_forge',
        ...(target ? itemTarget(target) : { targetGuid: String(fp.guid) }),
        freeMode: Boolean(fp.freeMode || state.freeMode),
        level: clampInt(fp.level, 1, 40, 34),
        rarity: clampInt(fp.rarity, 0, 3, target?.rarity ?? 2),
        potentialGemSlots: clampInt(fp.sockets, 0, 4, 0),
        fusionLinks: clampInt(fp.links, 0, 2, 0),
        storedPotential: clampInt(fp.points, 0, 999, 0),
        affixes: Array.isArray(fp.affixes) ? fp.affixes.map(toAf).filter((a) => a.guid !== '0') : [],
        gems: Array.isArray(fp.gems) ? fp.gems.map(toGm).filter((g) => g.gemGuid !== '0') : [],
        runes: Array.isArray(fp.runes) ? fp.runes.map(toRn) : undefined,
      };
      const fRaw = Array.isArray(fp.facet) ? toAf(fp.facet) : (fp.facet?.guid ? toAf(fp.facet) : null);
      if (fRaw && fRaw.guid !== '0') { payload.hasFacet = true; payload.facet = fRaw; }
      notifyRequest(api.customizeGear(payload), t('已提交工坊预设', 'Forge preset submitted')).then(() => {
        if (target === state.presetsTargetItem) closeSheet('sheet-presets');
      }).catch(() => {});
    });
    const btnDel = el('button', 'm3-btn-outlined', t('删除', 'Del'));
    btnDel.type = 'button';
    btnDel.addEventListener('click', async () => {
      haptic('click');
      try {
        await notifyRequest(api.deleteForgePreset(fp.id), t('已删除工坊预设', 'Forge preset deleted'));
        state.forgePresets = state.forgePresets.filter((x) => x.id !== fp.id);
        renderPresetsList();
      } catch { /* ignore */ }
    });
    acts.appendChild(btnApply);
    acts.appendChild(btnDel);
    card.appendChild(head);
    card.appendChild(badges);
    card.appendChild(acts);
    frag.appendChild(card);
  }
  for (const p of state.presets) {
    const card = el('div', `preset-card ${p.isBuiltin ? 'is-builtin' : ''}`.trim());
    const head = el('div', 'preset-head');
    head.appendChild(el('div', 'preset-title', getLang() === 'en' ? (p.nameEn || p.nameZh || p.id) : (p.nameZh || p.nameEn || p.id)));
    head.appendChild(el('span', 'insp-chip', p.isBuiltin ? t('内置毕业', 'Meta') : t('自定义', 'Saved')));

    const desc = el('div', 'preset-desc', getLang() === 'en' ? (p.descEn || p.descZh || '') : (p.descZh || p.descEn || ''));

    const badges = el('div', 'preset-badges');
    const rBadge = el('span', 'insp-chip', rarityName(clampInt(p.rarity, 0, 3, 2)));
    rBadge.style.color = RARITY_COLORS[clampInt(p.rarity, 0, 3, 2)];
    badges.appendChild(rBadge);
    badges.appendChild(el('span', 'insp-chip', `Lv.${p.itemLevel || 34}`));
    if (p.potentialGemSlots > 0) badges.appendChild(el('span', 'insp-chip', t(`${p.potentialGemSlots} 孔`, `${p.potentialGemSlots} sock`)));
    if (Array.isArray(p.affixes)) badges.appendChild(el('span', 'insp-chip', t(`${p.affixes.length} 词缀`, `${p.affixes.length} affix`)));

    const acts = el('div', 'preset-actions');
    const btnApply = el('button', 'm3-btn-tonal-gold grow', target ? t('一键覆写锻造', 'Forge Selected') : t('发放基础装备', 'Grant Base Item'));
    btnApply.type = 'button';
    btnApply.disabled = !api.lastSnapshot?.writeAllowed || (!target && (!p.itemGuid || p.itemGuid === '0'));
    btnApply.addEventListener('click', () => {
      if (!$('sheet-presets').open || target !== state.presetsTargetItem) return;
      playSfx('primary');
      haptic('success');
      const body = target ? { id: p.id, ...itemTarget(target) } : { id: p.id };
      notifyRequest(api.applyPreset(body), t('已提交预设请求', 'Preset request submitted')).then(() => {
        if (target === state.presetsTargetItem) closeSheet('sheet-presets');
      }).catch(() => {});
    });
    acts.appendChild(btnApply);

    if (!p.isBuiltin) {
      const btnDel = el('button', 'm3-btn-outlined', t('删除', 'Del'));
      btnDel.type = 'button';
      btnDel.addEventListener('click', async () => {
        haptic('click');
        try {
          await notifyRequest(api.deletePreset(p.id), t('已删除预设', 'Preset deleted'));
        } catch { return; }
        state.presets = state.presets.filter((x) => x.id !== p.id);
        renderPresetsList();
      });
      acts.appendChild(btnDel);
    }

    card.appendChild(head);
    if (desc.textContent) card.appendChild(desc);
    card.appendChild(badges);
    card.appendChild(acts);
    frag.appendChild(card);
  }
  box.appendChild(frag);
}

// ==================== ITEM INSPECTOR, SPAWNER & AFFIX SHEETS ====================
async function ensureMobForgeRules() {
  if (state.forgeRules) return state.forgeRules;
  try {
    const base = (api.apiBase || '').replace(/\/+$/, '');
    const res = await fetch(`${base}/forge/forge_rules.json`, { cache: 'default' });
    if (res.ok) {
      state.forgeRules = await res.json();
      renderSpawnerClassFilters();
      if (state.inspItem && $('sheet-item')?.open) {
        renderInspectorGems();
        renderInspectorRunes();
      }
    }
  } catch { /* fallback to api.items */ }
  return state.forgeRules;
}

function mobGemNativeLevel(gem) {
  const dl = Number(gem?.dropLevel ?? 1);
  return clampInt(Math.floor((dl + 1) / 4), 0, 10, 0);
}

function mobResolveGemEnchGuid(gem, itemMeta) {
  if (!gem) return '0';
  const cat = Number(itemMeta?.cat ?? 0);
  const slotIdx = cat === 0 ? 0 : cat === 1 ? 1 : cat === 3 ? 3 : cat === 2 ? 4 : cat === 5 ? 5 : cat === 4 ? 6 : cat === 6 ? 7 : 0;
  return String(gem.slotEnchMap?.[String(slotIdx)] || gem.slotEnchMap?.['0'] || '0');
}

function renderMobHeroMeters() {
  const snap = api.lastSnapshot;
  const modEl = $('insp-hero-mod-meter');
  const runeEl = $('insp-passive-rune-meter');
  if (modEl) {
    const cur = Number(snap?.heroActiveModifierCount ?? 0);
    const cap = Number(snap?.heroModifierCapacity ?? 81);
    modEl.textContent = `${t('效果', 'Mods')} ${cur}/${cap}`;
    modEl.className = `insp-chip mono${cur >= cap ? ' is-danger' : cur >= 68 ? ' is-warn' : ''}`;
  }
  if (runeEl) {
    const pCur = Number(snap?.heroPassiveRuneModCount ?? 0);
    const pCap = Number(snap?.heroPassiveRuneCapacity ?? 16);
    runeEl.textContent = `${t('被动', 'Passives')} ${pCur}/${pCap}`;
    runeEl.className = `insp-chip mono${pCur > pCap ? ' is-danger' : pCur >= 13 ? ' is-warn' : ''}`;
  }
}

function openItemInspector(bagItem) {
  state.inspItem = bagItem;
  const guid = String(bagItem.itemGuid || '0');
  const meta = api.itemsByGuid.get(guid);
  const cap = itemCapabilities(meta, bagItem);
  const free = Boolean(state.freeMode);
  const rarity = clampInt(bagItem.rarity, 0, 3, 0);
  if ($('chk-mob-free-mode')) $('chk-mob-free-mode').checked = free;
  renderMobHeroMeters();

  setImgSrc($('insp-slot-bg'), spriteUrl(RARITY_BG_SPRITES[rarity]));
  setImgSrc($('insp-item-icon'), meta && meta.icon >= 0 ? itemIconUrl(meta.icon) : '');
  $('insp-eq-badge').hidden = !bagItem.equipped;

  const nameEl = $('insp-item-name');
  nameEl.textContent = getItemLabel(meta, guid);
  nameEl.style.color = RARITY_COLORS[rarity];
  $('insp-item-sub').textContent = `${itemCatName(meta ? meta.cat : 15)} · #${guid.slice(-8)}`;

  const chips = $('insp-item-chips');
  clearNode(chips);
  const rChip = el('span', 'insp-chip', rarityName(rarity));
  rChip.style.color = RARITY_COLORS[rarity];
  chips.appendChild(rChip);
  if (bagItem.equipped) chips.appendChild(el('span', 'insp-chip', t('已装备', 'Equipped')));
  if (bagItem.hasDurability) chips.appendChild(el('span', 'insp-chip', `${bagItem.durability}/${bagItem.maxDurability}`));

  $('wrap-insp-count').hidden = !cap.stackable;
  $('input-insp-count').value = String(clampInt(bagItem.count, 1, 9999, 1));
  const maxLv = free ? 40 : 34;
  $('lbl-insp-level').textContent = t(`等级 (1–${maxLv})`, `Level (1–${maxLv})`);
  $('wrap-insp-level').hidden = !cap.stats;
  $('input-insp-level').max = String(maxLv);
  $('input-insp-level').value = String(clampInt(bagItem.level, 1, 40, 1));
  if ($('input-insp-clvl')) {
    $('input-insp-clvl').max = String(maxLv);
    $('input-insp-clvl').value = String(clampInt(bagItem.creationLevel ?? bagItem.level, 1, 40, 1));
  }
  if ($('input-spawn-lvl')) $('input-spawn-lvl').max = String(maxLv);
  if ($('input-insp-seed')) $('input-insp-seed').value = String(Number.isFinite(Number(bagItem.seed)) ? Math.trunc(Number(bagItem.seed)) : 0);
  if ($('input-insp-dur')) $('input-insp-dur').value = String(clampInt(bagItem.durability ?? bagItem.maxDurability, 0, 100000, 100));
  $('wrap-insp-rarity').hidden = !(free ? (cap.simEnchantable || cap.canHaveGems) : cap.canSetRarity);
  $('btn-insp-save-stats').disabled = !api.lastSnapshot?.writeAllowed || !(cap.stackable || cap.stats || cap.canSetRarity || free);
  if ($('btn-insp-save-adv')) $('btn-insp-save-adv').disabled = !api.lastSnapshot?.writeAllowed;
  const effMaxRar = free ? 3 : cap.maxRarity;
  populateRaritySelect($('select-insp-rarity'), false, effMaxRar);
  $('select-insp-rarity').value = String(Math.min(rarity, effMaxRar >= 0 ? effMaxRar : 3));

  const capNotes = [];
  if (!free && cap.maxRarity === 0) capNotes.push(t('此物品原版仅支持普通(白)品质', 'White rarity only in Vanilla'));
  if (!free && cap.maxRarity === 1) capNotes.push(t('此物品原版最高支持魔法(蓝)品质', 'Max Magic rarity in Vanilla'));
  if (!free && cap.maxRarity === 2) capNotes.push(t('此物品原版最高支持瘟疫(紫)品质', 'Max Plagued rarity in Vanilla'));
  if (!free && cap.tool && cap.enchantable) capNotes.push(t('采集工具原版蓝装上限 3 词缀（附魔 3/3），紫装上限 5 词缀', 'Tools in Vanilla: max 3 affixes on Blue (3/3), 5 on Purple'));
  if (free) capNotes.push(t('深度自由模式已开启：可自由设品质 0–3、蓝紫 0–4 孔与融合链、戒指/箭袋孔位', 'Deep Free Mode active: 0–3 rarity, 0–4 sockets, fusion links, ring/quiver sockets unlocked'));
  const capNoteEl = $('insp-cap-note');
  capNoteEl.textContent = capNotes.join(' · ');
  capNoteEl.hidden = capNotes.length === 0;
  $('btn-insp-repair').hidden = !bagItem.hasDurability;

  const isUnique = Boolean(meta?.isUnique);
  const isRing = Number(meta?.cat) === 6;
  const showPot = free ? cap.canHaveGems : (cap.potential || cap.sockets);
  $('sec-insp-potential').hidden = !showPot;
  if (showPot) {
    const usePot = cap.potential && !isUnique;
    $('wrap-pot-sockets').hidden = !usePot;
    $('wrap-pot-extra').hidden = usePot;
    $('wrap-pot-links').hidden = !(usePot && (free || (cap.links && rarity === 0)));
    $('wrap-pot-stored').hidden = !usePot;
    $('input-pot-sockets').value = String(clampInt(bagItem.potentialGemSlots, 0, 4, 0));
    $('input-pot-extra').value = String(clampInt(bagItem.extraGemSlots, 0, 3, 0));
    $('input-pot-links').value = String(clampInt(bagItem.fusionLinks, 0, 2, 0));
    $('input-pot-stored').value = String(clampInt(bagItem.storedPotential, 0, 999, 0));
    const potNote = $('insp-pot-note');
    potNote.textContent = usePot
      ? (free
        ? t('深度自由：支持 0–4 孔、0–2 融合链（蓝/紫/戒指/箭袋均可用）。若常规词条+孔>4，请勿在游戏内 NPC 处降白。', 'Free mode: 0–4 sockets & 0–2 links unlocked. If regular+sockets>4, do NOT convert to White at NPC.')
        : t('潜能装备：白装1–4孔、蓝/紫装0–3孔；融合链需孔数 ≥ 链数×2', 'Potential gear: 1–4 white / 0–3 enchanted sockets; sockets ≥ links×2'))
      : isUnique
      ? t(`独特装备基础孔 ${isRing ? (rarity === 0 ? 1 : 0) : ([2, 0, 0, 1][rarity] ?? 1)} + 额外孔(0–3)：总孔≥2 即为 2 孔 + 1 融合（仅前两孔自动连接）`, `Unique base + extra (0–3): >=2 sockets gives 2 sockets + 1 link (first pair auto-links)`)
      : t('非潜能装备使用额外宝石孔 (0–3)', 'Non-potential gear uses extra gem slots (0–3).');
    potNote.hidden = false;
  }

  const showAffixes = cap.enchantable || (!cap.tool && bagItem.hasEnchantment);
  $('btn-insp-open-forge').hidden = cap.tool && !cap.enchantable;
  $('insp-facet-box').hidden = cap.tool;
  $('sec-insp-affixes').hidden = !showAffixes;
  if (showAffixes) {
    state.inspAffixesDraft = Array.isArray(bagItem.affixes)
      ? bagItem.affixes.filter((a) => a && a.guid && String(a.guid) !== '0').map((a) => ({
          guid: String(a.guid),
          level: clampInt(a.level, 1, 10, 10),
          exaltStacks: clampInt(a.exaltStacks, 0, 3, 0),
        }))
      : [];
    const f = bagItem.facet;
    state.inspFacetDraft = f && f.guid && String(f.guid) !== '0'
      ? { guid: String(f.guid), level: clampInt(f.level, 1, 10, 10), exaltStacks: clampInt(f.exaltStacks, 0, 3, 0) }
      : { guid: '0', level: 1, exaltStacks: 0 };
    renderInspectorAffixes();
  }

  // Inline Gem Socketing section (Gear Forge 2.0 Parity)
  const showGems = Boolean(cap.canHaveGems && !(isUnique && isRing && rarity !== 0));
  if ($('sec-insp-gems')) $('sec-insp-gems').hidden = !showGems;
  if (showGems) {
    state.inspGemsDraft = Array.isArray(bagItem.gems)
      ? bagItem.gems.filter((g) => g && g.gemGuid && String(g.gemGuid) !== '0').map((g) => {
          const rawLv = g.level ?? g.enchantment?.level;
          return {
            gemGuid: String(g.gemGuid),
            enchGuid: String(g.enchGuid || g.enchantment?.guid || '0'),
            level: rawLv !== undefined && rawLv !== null ? clampInt(rawLv, 0, 10, 0) : 0,
            exaltStacks: clampInt(g.exaltStacks ?? g.enchantment?.exaltStacks, 0, 3, 0),
          };
        })
      : [];
    ensureMobForgeRules();
    renderInspectorGems();
  }

  // Inline Rune Editing section (Gear Forge 2.0 Parity)
  const showRunes = Boolean(cap.canHaveRunes);
  if ($('sec-insp-runes')) $('sec-insp-runes').hidden = !showRunes;
  if (showRunes) {
    state.inspRunesDraft = Array.from({ length: 8 }, (_, i) => {
      const found = Array.isArray(bagItem.runes) ? bagItem.runes.find((r) => Number(r.slot) === i) : null;
      return {
        slot: i,
        runeGuid: found ? String(found.runeGuid || '0') : '0',
        unlocked: found ? (found.unlocked !== undefined ? Boolean(found.unlocked) : ((Number(found.flags) & 2) !== 0)) : i < 4,
      };
    });
    ensureMobForgeRules();
    renderInspectorRunes();
  }

  if (!$('sheet-item').open) openSheet('sheet-item');
}

function renderInspectorGems() {
  const list = $('insp-gem-list');
  const grid = $('mob-gem-picker-grid');
  if (!list || !grid) return;
  const bi = state.inspItem;
  const itemMeta = bi ? api.itemsByGuid.get(String(bi.itemGuid || '0')) : null;
  if ($('lbl-insp-gems')) $('lbl-insp-gems').textContent = t(`宝石镶嵌 (${state.inspGemsDraft.length}/4)`, `Gems (${state.inspGemsDraft.length}/4)`);
  if ($('btn-insp-save-gems')) $('btn-insp-save-gems').disabled = !api.lastSnapshot?.writeAllowed || !bi;

  clearNode(list);
  if (!state.inspGemsDraft.length) {
    list.appendChild(el('p', 'empty-state', t('当前无已镶嵌宝石，点击下方 21 系宝石添加', 'No gems socketed — tap a gem below')));
  } else {
    state.inspGemsDraft.forEach((gm, idx) => {
      const gMeta = state.forgeRules?.gems?.[gm.gemGuid] || api.itemsByGuid.get(gm.gemGuid);
      const natLv = gMeta ? mobGemNativeLevel(gMeta) : clampInt(gm.level, 0, 10, 0);
      gm.level = natLv;
      const gName = gMeta ? (getLang() === 'en' ? (gMeta.nameEn || gMeta.nameZh) : (gMeta.nameZh || gMeta.nameEn)) : `Gem #${gm.gemGuid.slice(-6)}`;
      const card = el('div', 'affix-slot-card');
      const top = el('div', 'affix-slot-top');
      top.appendChild(el('span', 'affix-slot-name', `#${idx + 1} ${gName}`));
      const btnDel = el('button', 'm3-mini-btn', '✕');
      btnDel.type = 'button';
      btnDel.addEventListener('click', () => { state.inspGemsDraft.splice(idx, 1); renderInspectorGems(); });
      top.appendChild(btnDel);

      const ctrls = el('div', 'affix-slot-ctrls');
      const tPair = el('label', 'affix-num-pair', t('品阶', 'Tier'));
      const tSel = document.createElement('select');
      tSel.className = 'm3-select xs';
      if (gMeta?.chippedGuid && gMeta?.mottledGuid && gMeta?.clearGuid) {
        for (const [gid, lbl] of [[gMeta.chippedGuid, t('碎 T0', 'Chip T0')], [gMeta.mottledGuid, t('斑 T5', 'Mot T5')], [gMeta.clearGuid, t('纯 T10', 'Clr T10')]]) {
          const opt = el('option', '', lbl);
          opt.value = String(gid);
          tSel.appendChild(opt);
        }
        tSel.value = String(gm.gemGuid);
        tSel.addEventListener('change', () => {
          const nextMeta = state.forgeRules?.gems?.[tSel.value];
          if (nextMeta) {
            const oldDef = mobResolveGemEnchGuid(gMeta, itemMeta);
            const isCustom = gm.enchGuid && gm.enchGuid !== '0' && oldDef !== '0' && gm.enchGuid !== oldDef;
            gm.gemGuid = String(nextMeta.guid);
            gm.level = mobGemNativeLevel(nextMeta);
            if (!isCustom) gm.enchGuid = mobResolveGemEnchGuid(nextMeta, itemMeta);
            renderInspectorGems();
          }
        });
      } else {
        const opt = el('option', '', `T${natLv}`);
        opt.value = String(gm.gemGuid);
        tSel.appendChild(opt);
        tSel.disabled = true;
      }
      tPair.appendChild(tSel);
      const ePair = el('label', 'affix-num-pair', t('升华 ★', 'Exalt'));
      const eIn = document.createElement('input');
      eIn.type = 'number'; eIn.min = '0'; eIn.max = '3'; eIn.inputMode = 'numeric'; eIn.value = String(gm.exaltStacks ?? 0);
      eIn.addEventListener('change', () => { gm.exaltStacks = clampInt(eIn.value, 0, 3, 0); eIn.value = String(gm.exaltStacks); });
      ePair.appendChild(eIn);
      ctrls.appendChild(tPair);
      ctrls.appendChild(ePair);
      card.appendChild(top);
      card.appendChild(ctrls);
      list.appendChild(card);
    });
  }

  clearNode(grid);
  const q = (state.mobGemSearch || '').trim().toLowerCase();
  const rawGems = state.forgeRules?.gems
    ? Object.values(state.forgeRules.gems)
    : api.items.filter((it) => Number(it.cat) === 8);
  const families = new Map();
  for (const g of rawGems) {
    const hay = `${g.nameZh || ''} ${g.nameEn || ''} ${g.familyName || ''} ${g.guid || ''}`.toLowerCase();
    if (q && !hay.includes(q)) continue;
    const fk = String(g.familyName || g.familyFlags || g.guid);
    if (!families.has(fk)) families.set(fk, []);
    families.get(fk).push(g);
  }
  const frag = document.createDocumentFragment();
  for (const [fk, arr] of families.entries()) {
    arr.sort((a, b) => Number(a.dropLevel ?? 0) - Number(b.dropLevel ?? 0));
    const rep = arr[arr.length - 1];
    const card = el('div', 'mob-gem-card');
    card.appendChild(el('div', 'mob-gem-card-title', getLang() === 'en' ? (rep.familyName || rep.nameEn || fk) : (rep.nameZh || rep.familyName || fk)));
    const row = el('div', 'mob-gem-tier-row');
    for (const g of arr) {
      const natLv = mobGemNativeLevel(g);
      const b = el('button', 'm3-mini-btn', natLv === 0 ? 'T0' : natLv === 5 ? 'T5' : `T${natLv}`);
      b.type = 'button';
      b.addEventListener('click', () => {
        if (state.inspGemsDraft.length >= 4) { showToast(t('最多 4 颗宝石', 'Max 4 gems'), 'error'); return; }
        state.inspGemsDraft.push({
          gemGuid: String(g.guid),
          enchGuid: mobResolveGemEnchGuid(g, itemMeta),
          level: natLv,
          exaltStacks: 0,
        });
        haptic('click');
        renderInspectorGems();
      });
      row.appendChild(b);
    }
    card.appendChild(row);
    frag.appendChild(card);
  }
  grid.appendChild(frag);
}

function renderInspectorRunes() {
  const list = $('insp-rune-list');
  const picker = $('mob-rune-picker-list');
  if (!list || !picker) return;
  const bi = state.inspItem;
  const itemMeta = bi ? api.itemsByGuid.get(String(bi.itemGuid || '0')) : null;
  const filled = state.inspRunesDraft.filter((r) => r.runeGuid && r.runeGuid !== '0').length;
  if ($('lbl-insp-runes')) $('lbl-insp-runes').textContent = t(`符文槽位 (${filled}/8)`, `Rune Slots (${filled}/8)`);
  if ($('btn-insp-save-runes')) $('btn-insp-save-runes').disabled = !api.lastSnapshot?.writeAllowed || !bi;
  const hudNote = $('insp-rune-hud-note');
  if (hudNote) {
    const is1H = itemMeta && !itemMeta.isTwoHanded && Number(itemMeta.cat) <= 1;
    hudNote.hidden = !is1H;
    hudNote.textContent = t('提示：单手武器槽位 5–8 可写入，但游戏内单手技能 HUD 可能仅显示前 4 槽。', 'Note: 1H slots 5–8 save cleanly, but in-game 1H HUD may only show slots 1–4.');
  }

  clearNode(list);
  state.inspRunesDraft.forEach((slotObj, idx) => {
    const rMeta = slotObj.runeGuid !== '0'
      ? (state.forgeRules?.runes?.[slotObj.runeGuid] || api.itemsByGuid.get(slotObj.runeGuid))
      : null;
    const rName = rMeta
      ? (getLang() === 'en' ? (rMeta.nameEn || rMeta.nameZh) : (rMeta.nameZh || rMeta.nameEn))
      : (slotObj.unlocked ? t('空槽位', 'Empty') : t('未解锁', 'Locked'));
    const card = el('div', `affix-slot-card${state.mobSelectedRuneSlot === idx ? ' mob-rune-slot-selected' : ''}`);
    const top = el('div', 'affix-slot-top');
    const title = el('span', 'affix-slot-name', `#${idx + 1} ${rName}${rMeta?.hasEquippedModifier ? ` [${t('被动', 'Passive')}]` : ''}`);
    top.appendChild(title);
    const acts = el('div', 'inline-actions');
    const up = el('button', 'm3-mini-btn', '↑'); up.type = 'button'; up.disabled = idx === 0;
    up.addEventListener('click', (e) => {
      e.stopPropagation();
      const p = state.inspRunesDraft[idx - 1];
      [p.runeGuid, slotObj.runeGuid] = [slotObj.runeGuid, p.runeGuid];
      [p.unlocked, slotObj.unlocked] = [slotObj.unlocked, p.unlocked];
      state.mobSelectedRuneSlot = idx - 1;
      renderInspectorRunes();
    });
    const dn = el('button', 'm3-mini-btn', '↓'); dn.type = 'button'; dn.disabled = idx === 7;
    dn.addEventListener('click', (e) => {
      e.stopPropagation();
      const n = state.inspRunesDraft[idx + 1];
      [n.runeGuid, slotObj.runeGuid] = [slotObj.runeGuid, n.runeGuid];
      [n.unlocked, slotObj.unlocked] = [slotObj.unlocked, n.unlocked];
      state.mobSelectedRuneSlot = idx + 1;
      renderInspectorRunes();
    });
    const lk = el('button', 'm3-mini-btn', slotObj.unlocked ? '🔓' : '🔒'); lk.type = 'button';
    lk.addEventListener('click', (e) => { e.stopPropagation(); slotObj.unlocked = !slotObj.unlocked; renderInspectorRunes(); });
    const clr = el('button', 'm3-mini-btn', '✕'); clr.type = 'button';
    clr.addEventListener('click', (e) => { e.stopPropagation(); slotObj.runeGuid = '0'; renderInspectorRunes(); });
    acts.appendChild(up); acts.appendChild(dn); acts.appendChild(lk); acts.appendChild(clr);
    top.appendChild(acts);
    card.appendChild(top);
    card.addEventListener('click', () => { state.mobSelectedRuneSlot = idx; renderInspectorRunes(); });
    list.appendChild(card);
  });

  clearNode(picker);
  const q = (state.mobRuneSearch || '').trim().toLowerCase();
  const rawRunes = state.forgeRules?.runes
    ? Object.values(state.forgeRules.runes)
    : api.items.filter((it) => Number(it.cat) === 7);
  const filtered = rawRunes.filter((r) => !q || `${r.nameZh || ''} ${r.nameEn || ''} ${r.descZh || ''} ${r.descEn || ''} ${r.guid || ''}`.toLowerCase().includes(q));
  const frag = document.createDocumentFragment();
  for (const r of filtered.slice(0, 60)) {
    const btn = el('button', 'picker-row');
    btn.type = 'button';
    const metaBox = el('div', 'picker-meta');
    metaBox.appendChild(el('span', 'picker-title', getLang() === 'en' ? (r.nameEn || r.nameZh || r.guid) : (r.nameZh || r.nameEn || r.guid)));
    metaBox.appendChild(el('span', 'picker-sub', (r.hasEquippedModifier ? `[${t('被动', 'Passive')}] ` : '') + (getLang() === 'en' ? (r.descEn || '') : (r.descZh || ''))));
    btn.appendChild(metaBox);
    btn.addEventListener('click', () => {
      const slot = state.inspRunesDraft[state.mobSelectedRuneSlot];
      if (slot) { slot.runeGuid = String(r.guid); slot.unlocked = true; }
      haptic('click');
      renderInspectorRunes();
    });
    frag.appendChild(btn);
  }
  picker.appendChild(frag);
}

function affixDisplayName(guid) {
  const g = String(guid || '0');
  if (!g || g === '0') return t('(空)', '(None)');
  const af = api.affixesByGuid.get(g);
  if (!af) return `Affix #${g.slice(-6)}`;
  return getLang() === 'en' ? (af.nameEn || af.nameZh || af.internalName || g) : (af.nameZh || af.nameEn || af.internalName || g);
}

function renderInspectorAffixes() {
  $('lbl-insp-affixes').textContent = t(`词缀编辑 (${state.inspAffixesDraft.length}/${MAX_AFFIXES})`, `Affixes (${state.inspAffixesDraft.length}/${MAX_AFFIXES})`);
  const facetBox = $('insp-facet-box');
  clearNode(facetBox);
  facetBox.appendChild(el('span', 'affix-slot-name', `${t('刻面', 'Facet')}: ${affixDisplayName(state.inspFacetDraft.guid)}`));
  const fBtns = el('div', 'inline-actions');
  const fPick = el('button', 'm3-mini-btn', t('选择', 'Pick'));
  fPick.type = 'button';
  fPick.addEventListener('click', () => openAffixPicker({ kind: 'facet' }));
  fBtns.appendChild(fPick);
  if (state.inspFacetDraft.guid !== '0') {
    const fClr = el('button', 'm3-mini-btn', t('清', 'Clr'));
    fClr.type = 'button';
    fClr.addEventListener('click', () => {
      state.inspFacetDraft = { guid: '0', level: 1, exaltStacks: 0 };
      renderInspectorAffixes();
    });
    fBtns.appendChild(fClr);
  }
  facetBox.appendChild(fBtns);

  const list = $('insp-affix-list');
  clearNode(list);
  if (!state.inspAffixesDraft.length) {
    list.appendChild(el('p', 'empty-state', t('当前无词缀，点击右上角「+ 词缀」添加', 'No affixes yet — tap "+ Affix" to add')));
    return;
  }

  state.inspAffixesDraft.forEach((slot, idx) => {
    const card = el('div', 'affix-slot-card');
    const top = el('div', 'affix-slot-top');
    const afMeta = api.affixesByGuid.get(slot.guid);
    const title = el('span', 'affix-slot-name', affixDisplayName(slot.guid));
    if (afMeta && AFFIX_TYPE_COLORS[afMeta.enchType]) title.style.color = AFFIX_TYPE_COLORS[afMeta.enchType];
    const actions = el('div', 'inline-actions');
    const btnRep = el('button', 'm3-mini-btn', t('换', 'Swap'));
    btnRep.type = 'button';
    btnRep.addEventListener('click', () => openAffixPicker({ kind: 'slot', index: idx }));
    const btnDel = el('button', 'm3-mini-btn', '✕');
    btnDel.type = 'button';
    btnDel.setAttribute('aria-label', t('删除词缀', 'Remove affix'));
    btnDel.addEventListener('click', () => {
      state.inspAffixesDraft.splice(idx, 1);
      haptic('click');
      renderInspectorAffixes();
    });
    actions.appendChild(btnRep);
    actions.appendChild(btnDel);
    top.appendChild(title);
    top.appendChild(actions);

    const ctrls = el('div', 'affix-slot-ctrls');
    const tierPair = el('label', 'affix-num-pair', t('阶 T', 'Tier'));
    const tierIn = document.createElement('input');
    tierIn.type = 'number';
    tierIn.min = '1';
    tierIn.max = '10';
    tierIn.inputMode = 'numeric';
    tierIn.value = String(slot.level);
    tierIn.addEventListener('change', () => {
      slot.level = clampInt(tierIn.value, 1, 10, 10);
      tierIn.value = String(slot.level);
    });
    tierPair.appendChild(tierIn);

    const exaltPair = el('label', 'affix-num-pair', t('升华', 'Exalt'));
    const exaltIn = document.createElement('input');
    exaltIn.type = 'number';
    exaltIn.min = '0';
    exaltIn.max = '3';
    exaltIn.inputMode = 'numeric';
    exaltIn.value = String(slot.exaltStacks);
    exaltIn.addEventListener('change', () => {
      slot.exaltStacks = clampInt(exaltIn.value, 0, 3, 0);
      exaltIn.value = String(slot.exaltStacks);
    });
    exaltPair.appendChild(exaltIn);

    ctrls.appendChild(tierPair);
    ctrls.appendChild(exaltPair);
    card.appendChild(top);
    card.appendChild(ctrls);
    list.appendChild(card);
  });
}

function renderSpawnerClassFilters() {
  const wcSel = $('select-spawner-weapon-class');
  const ccSel = $('select-spawner-char-class');
  if (wcSel) {
    const prev = String(state.spawnerWeaponClass);
    clearNode(wcSel);
    const allOpt = el('option', '', t('武器类型: 全部', 'WeaponClass: All'));
    allOpt.value = '-1';
    wcSel.appendChild(allOpt);
    const labels = state.forgeRules?.meta?.weaponClassLabels || {};
    const seen = new Set();
    for (const it of api.items) { if (it.weaponClass > 0) seen.add(Number(it.weaponClass)); }
    for (const wc of [...seen].sort((a, b) => a - b)) {
      const l = labels[String(wc)];
      const opt = el('option', '', l ? (getLang() === 'en' ? l.en : l.zh) : `WeaponClass #${wc}`);
      opt.value = String(wc);
      wcSel.appendChild(opt);
    }
    wcSel.value = [...wcSel.options].some((o) => o.value === prev) ? prev : '-1';
  }
  if (ccSel) {
    const prev = String(state.spawnerCharClass);
    clearNode(ccSel);
    const allOpt = el('option', '', t('职业流派: 全部', 'CharClass: All'));
    allOpt.value = '-1';
    ccSel.appendChild(allOpt);
    const seen = new Set();
    for (const it of api.items) { if (it.charClass > 0) seen.add(Number(it.charClass)); }
    for (const cc of [...seen].sort((a, b) => a - b)) {
      const c = api.classesById.get(cc);
      const opt = el('option', '', c ? (getLang() === 'en' ? (c.nameEn || c.nameZh) : (c.nameZh || c.nameEn)) : t(`职业 #${cc}`, `Class #${cc}`));
      opt.value = String(cc);
      ccSel.appendChild(opt);
    }
    ccSel.value = [...ccSel.options].some((o) => o.value === prev) ? prev : '-1';
  }
}

function openSpawner(mode = 'give', opts = {}) {
  state.spawnerMode = mode;
  state.spawnerPage = 1;
  state.spawnerSelectedGuid = '';
  syncSpawnRarity();

  const isTx = mode === 'transform' && state.inspItem;
  const canEdit = !!api.lastSnapshot?.writeAllowed;
  $('sheet-spawner').querySelector('footer').hidden = !canEdit;
  $('sheet-spawner-title').textContent = !canEdit ? t('物品图鉴', 'Item catalog') : isTx
    ? t('替换物品模板（非幻化，属性与重量会变化）', 'Replace Item Template (replaces stats & weight; not transmog)')
    : t(`物品刷取 (${api.items.length || 2246})`, `Item Spawner (${api.items.length || 2246})`);

  const banner = $('spawner-transform-banner');
  if (isTx) {
    const meta = api.itemsByGuid.get(String(state.inspItem.itemGuid || '0'));
    banner.textContent = t(
      `替换物品模板（非幻化，属性与重量会变化）· 源物品: ${getItemLabel(meta, String(state.inspItem.itemGuid || ''))}`,
      `Replace Item Template (replaces stats & weight; not transmog) · Source: ${getItemLabel(meta, String(state.inspItem.itemGuid || ''))}`
    );
    banner.hidden = false;
  } else {
    banner.hidden = true;
  }
  if ($('wrap-spawn-clear-runes')) $('wrap-spawn-clear-runes').hidden = !isTx;

  $('btn-spawn-give').hidden = isTx;
  $('btn-spawn-give').disabled = true;
  $('btn-spawn-transform').hidden = !isTx;
  $('btn-spawn-transform').disabled = true;
  $('input-spawn-qty').value = '1';
  $('input-spawn-lvl').value = isTx ? '0' : String(clampInt(api.lastSnapshot?.level, 0, 40, 0));

  ensureMobForgeRules();
  renderSpawnerCatChips();
  renderSpawnerClassFilters();
  renderSpawnerResults();
  openSheet('sheet-spawner', { silent: Boolean(opts.silentSheet) });
}

function renderSpawnerCatChips() {
  const row = $('spawner-cat-chips');
  if (!row) return;
  clearNode(row);
  for (const tab of BAG_FILTER_TABS) {
    const chip = el('button', 'm3-chip', getLang() === 'en' ? tab.labelEn : tab.labelZh);
    chip.type = 'button';
    if (state.spawnerFilterId === tab.id) chip.classList.add('is-selected');
    chip.addEventListener('click', () => {
      state.spawnerFilterId = tab.id;
      state.spawnerPage = 1;
      renderSpawnerCatChips();
      renderSpawnerResults();
    });
    row.appendChild(chip);
  }
}

function renderSpawnerResults() {
  const box = $('spawner-results');
  if (!box) return;
  clearNode(box);
  const tokens = splitSearchTokens(state.spawnerSearch);
  const matches = api.items.filter((it) => {
    if (!matchesBagFilter(it.cat, state.spawnerFilterId)) return false;
    if (state.spawnerWeaponClass >= 0 && Number(it.weaponClass ?? 0) !== state.spawnerWeaponClass) return false;
    if (state.spawnerCharClass >= 0 && Number(it.charClass ?? 0) !== state.spawnerCharClass) return false;
    if (tokens.length && !matchesTokens(`${it.nameZh || ''} ${it.nameEn || ''} ${it.internalName || ''} ${it.guid || ''}`, tokens)) return false;
    return true;
  });

  if (!matches.length) {
    box.appendChild(el('p', 'empty-state', t('未找到匹配物品', 'No matching items')));
    return;
  }

  const limit = state.spawnerPage * PAGE_SIZE;
  const slice = matches.slice(0, limit);
  const frag = document.createDocumentFragment();
  for (const it of slice) {
    const guid = String(it.guid);
    const btn = el('button', 'picker-row');
    btn.type = 'button';
    if (state.spawnerSelectedGuid === guid) btn.classList.add('is-selected');
    const img = el('img', 'picker-icon');
    img.alt = '';
    img.loading = 'lazy';
    if (it.icon >= 0) setImgSrc(img, itemIconUrl(it.icon));
    const meta = el('div', 'picker-meta');
    const fixed = it.isUnique ? it.uniqueRarity : null;
    const title = el('span', 'picker-title', getItemLabel(it, guid));
    if (fixed != null) title.style.color = RARITY_COLORS[fixed];
    meta.appendChild(title);
    const label = fixed != null ? ` · ${rarityName(fixed)}` : '';
    meta.appendChild(el('span', 'picker-sub', `${itemCatName(it.cat)}${label} · ${guid.slice(-8)}`));
    btn.appendChild(img);
    btn.appendChild(meta);
    btn.addEventListener('click', () => {
      state.spawnerSelectedGuid = guid;
      haptic('click');
      for (const node of box.querySelectorAll('.picker-row.is-selected')) node.classList.remove('is-selected');
      btn.classList.add('is-selected');
      $('btn-spawn-give').disabled = !api.lastSnapshot?.writeAllowed;
      $('btn-spawn-transform').disabled = !api.lastSnapshot?.writeAllowed;
      syncSpawnRarity(it);
    });
    frag.appendChild(btn);
  }
  if (matches.length > limit) {
    const more = el('button', 'pager-btn', t(`加载更多 (${slice.length} / ${matches.length})`, `Load more (${slice.length} / ${matches.length})`));
    more.type = 'button';
    more.addEventListener('click', () => {
      state.spawnerPage += 1;
      renderSpawnerResults();
    });
    frag.appendChild(more);
  }
  box.appendChild(frag);
}

function openAffixPicker(target) {
  state.affixTarget = target;
  state.affixPage = 1;
  renderAffixTypeChips();
  renderAffixResults();
  openSheet('sheet-affix');
}

function renderAffixTypeChips() {
  const row = $('affix-type-chips');
  if (!row) return;
  clearNode(row);
  for (const ty of [-1, 0, 1, 2, 3, 4, 5, 6]) {
    const chip = el('button', 'm3-chip', ty === -1 ? t('全部', 'All') : affixTypeName(ty));
    chip.type = 'button';
    if (state.affixTypeFilter === ty) chip.classList.add('is-selected');
    chip.addEventListener('click', () => {
      state.affixTypeFilter = ty;
      state.affixPage = 1;
      renderAffixTypeChips();
      renderAffixResults();
    });
    row.appendChild(chip);
  }
}

function renderAffixResults() {
  const box = $('affix-results');
  if (!box) return;
  clearNode(box);
  const tokens = splitSearchTokens(state.affixSearch);
  const matches = api.affixes.filter((af) => {
    if (state.affixTypeFilter !== -1 && Number(af.enchType) !== state.affixTypeFilter) return false;
    if (tokens.length && !matchesTokens(`${af.nameZh || ''} ${af.nameEn || ''} ${af.internalName || ''} ${af.guid || ''}`, tokens)) return false;
    return true;
  });

  if (!matches.length) {
    box.appendChild(el('p', 'empty-state', t('未找到匹配词缀', 'No matching affixes')));
    return;
  }

  const limit = state.affixPage * PAGE_SIZE;
  const slice = matches.slice(0, limit);
  const frag = document.createDocumentFragment();
  for (const af of slice) {
    const guid = String(af.guid);
    const btn = el('button', 'picker-row');
    btn.type = 'button';
    const meta = el('div', 'picker-meta');
    const title = el('span', 'picker-title', getLang() === 'en' ? (af.nameEn || af.nameZh || af.internalName) : (af.nameZh || af.nameEn || af.internalName));
    if (AFFIX_TYPE_COLORS[af.enchType]) title.style.color = AFFIX_TYPE_COLORS[af.enchType];
    meta.appendChild(title);
    meta.appendChild(el('span', 'picker-sub', `${affixTypeName(af.enchType)} · ${af.internalName || guid.slice(-8)}`));
    btn.appendChild(meta);
    btn.addEventListener('click', () => {
      const tgt = state.affixTarget;
      if (tgt) {
        if (tgt.kind === 'facet') state.inspFacetDraft = { guid, level: 10, exaltStacks: 0 };
        else if (tgt.kind === 'slot' && state.inspAffixesDraft[tgt.index]) state.inspAffixesDraft[tgt.index].guid = guid;
        else if (tgt.kind === 'add' && state.inspAffixesDraft.length < MAX_AFFIXES) state.inspAffixesDraft.push({ guid, level: 10, exaltStacks: 0 });
      }
      haptic('success');
      closeSheet('sheet-affix');
      renderInspectorAffixes();
    });
    frag.appendChild(btn);
  }
  if (matches.length > limit) {
    const more = el('button', 'pager-btn', t(`加载更多 (${slice.length} / ${matches.length})`, `Load more (${slice.length} / ${matches.length})`));
    more.type = 'button';
    more.addEventListener('click', () => {
      state.affixPage += 1;
      renderAffixResults();
    });
    frag.appendChild(more);
  }
  box.appendChild(frag);
}

// ==================== TAB 4: SHORTCUTS & 2D RADAR COMPASS ====================
function shortcutKey(sc) {
  return `${sc.worldId}:${sc.instanceGuid}:${sc.entityIndex}:${sc.entityVersion}`;
}

function renderShortcutFilterChips() {
  const row = $('shortcut-filter-chips');
  if (!row) return;
  clearNode(row);
  const mkToggle = (label, active, onClick) => {
    const c = el('button', 'm3-chip', label);
    c.type = 'button';
    if (active) c.classList.add('is-selected');
    c.setAttribute('aria-pressed', active ? 'true' : 'false');
    c.addEventListener('click', () => {
      haptic('click');
      onClick();
      renderShortcutFilterChips();
      renderShortcuts(api.lastSnapshot, true);
    });
    row.appendChild(c);
  };
  mkToggle(t('仅核心', 'Core Only'), state.scCoreOnly, () => { state.scCoreOnly = !state.scCoreOnly; });
  mkToggle(t('仅未开', 'Closed Only'), state.scClosedOnly, () => { state.scClosedOnly = !state.scClosedOnly; });
  for (const [id, zh, en] of [[0, '全部类型', 'All Types'], [1, '梯/绳', 'Ladders'], [2, '吊桥', 'Bridges'], [3, '门/闸', 'Doors'], [4, '拉杆', 'Levers'], [5, '舵轮', 'Cogs']]) {
    mkToggle(t(zh, en), state.scTypeFilter === id, () => { state.scTypeFilter = id; });
  }
  for (const [r, zh, en] of [[0, '全部距离', 'Any Dist'], [20, '20m', '20m'], [50, '50m', '50m'], [100, '100m', '100m']]) {
    mkToggle(t(zh, en), state.scRadius === r, () => { state.scRadius = r; });
  }
}

function getFilteredShortcuts(snap) {
  const list = (snap && Array.isArray(snap.shortcuts)) ? snap.shortcuts : [];
  const tokens = splitSearchTokens(state.scSearch);
  return list.filter((sc) => {
    if (state.scCoreOnly && !sc.isCore) return false;
    if (state.scClosedOnly && sc.isOpen) return false;
    if (state.scTypeFilter !== 0 && !matchesShortcutType(state.scTypeFilter, sc.kind)) return false;
    if (state.scRadius > 0 && (Number(sc.distance) || 0) > state.scRadius) return false;
    if (tokens.length && !matchesTokens(`${sc.zoneZh || ''} ${sc.zoneEn || ''} ${sc.descZh || ''} ${sc.descEn || ''} ${shortcutKindLong(sc.kind)}`, tokens)) return false;
    return true;
  });
}

function wrapAngleRad(a) {
  let w = (a + Math.PI) % (Math.PI * 2);
  if (w < 0) w += Math.PI * 2;
  return w - Math.PI;
}

function updatePoseTarget(snap) {
  syncMobileActiveMapFromPose(snap);
  if (!snap || !snap.heroPosValid || !snap.heroPos) {
    state.poseTarget.valid = false;
    state.poseSmooth.valid = false;
    state.lastMoveSample.valid = false;
    return;
  }
  const x = Number(snap.heroPos.x) || 0;
  const y = Number(snap.heroPos.y) || 0;
  const z = Number(snap.heroPos.z) || 0;
  const wasValid = state.poseTarget.valid;
  const jump = wasValid ? Math.hypot(x - state.poseTarget.x, z - state.poseTarget.z) : 999;

  state.poseTarget.valid = true;
  state.poseTarget.x = x;
  state.poseTarget.y = y;
  state.poseTarget.z = z;

  const explicitYaw = snap.heroYawValid && Number.isFinite(Number(snap.heroYaw));
  if (explicitYaw) {
    state.poseTarget.yaw = wrapAngleRad(Number(snap.heroYaw));
    state.poseTarget.hasYaw = true;
  } else if (Number.isFinite(Number(snap.heroPos.yaw)) && Number(snap.heroPos.yaw) !== 0) {
    state.poseTarget.yaw = wrapAngleRad(Number(snap.heroPos.yaw));
    state.poseTarget.hasYaw = true;
  } else {
    // Fallback heading inference from movement when yaw is not provided by PC
    if (state.lastMoveSample.valid) {
      const mdx = x - state.lastMoveSample.x;
      const mdz = z - state.lastMoveSample.z;
      if (Math.hypot(mdx, mdz) > 0.22) {
        state.poseTarget.yaw = Math.atan2(mdx, mdz);
        state.poseTarget.hasYaw = true;
        state.lastMoveSample.x = x;
        state.lastMoveSample.z = z;
      }
    } else {
      state.lastMoveSample.valid = true;
      state.lastMoveSample.x = x;
      state.lastMoveSample.z = z;
    }
  }

  // Instant snap on first sample or teleport > 15m
  if (!state.poseSmooth.valid || jump > 15) {
    state.poseSmooth.valid = true;
    state.poseSmooth.x = x;
    state.poseSmooth.y = y;
    state.poseSmooth.z = z;
    if (state.poseTarget.hasYaw) {
      state.poseSmooth.yaw = state.poseTarget.yaw;
      state.poseSmooth.hasYaw = true;
    }
  }
}

function stepPoseSmooth(dt) {
  if (!state.poseTarget.valid) return;
  const clampedDt = Math.min(Math.max(dt, 0.001), 0.1);
  const alpha = 1 - Math.exp(-clampedDt * 20);
  state.poseSmooth.x += (state.poseTarget.x - state.poseSmooth.x) * alpha;
  state.poseSmooth.y += (state.poseTarget.y - state.poseSmooth.y) * alpha;
  state.poseSmooth.z += (state.poseTarget.z - state.poseSmooth.z) * alpha;
  if (state.poseTarget.hasYaw) {
    if (!state.poseSmooth.hasYaw) {
      state.poseSmooth.yaw = state.poseTarget.yaw;
      state.poseSmooth.hasYaw = true;
    } else {
      const diff = wrapAngleRad(state.poseTarget.yaw - state.poseSmooth.yaw);
      state.poseSmooth.yaw = wrapAngleRad(state.poseSmooth.yaw + diff * alpha);
    }
  }
}

function getHeroPose(snap) {
  if (state.poseSmooth.valid) {
    return state.poseSmooth;
  }
  const hp = (snap && snap.heroPos) || {};
  return {
    valid: Boolean(snap && snap.heroPosValid),
    x: Number(hp.x) || 0,
    y: Number(hp.y) || 0,
    z: Number(hp.z) || 0,
    yaw: Number(snap && snap.heroYaw) || Number(hp.yaw) || 0,
    hasYaw: Boolean(snap && snap.heroYawValid),
  };
}

function getShortcutRelative(sc, hero) {
  if (hero && hero.valid && Number.isFinite(Number(sc.x)) && Number.isFinite(Number(sc.z))
      && (Number(sc.x) !== 0 || Number(sc.z) !== 0)) {
    return {
      dx: Number(sc.x) - hero.x,
      dy: Number.isFinite(Number(sc.y)) ? Number(sc.y) - hero.y : (Number(sc.dy) || 0),
      dz: Number(sc.z) - hero.z,
    };
  }
  return { dx: Number(sc.dx) || 0, dy: Number(sc.dy) || 0, dz: Number(sc.dz) || 0 };
}

function drawPlayerDirectionArrow(ctx, x, y, yaw, size) {
  const arrowImg = state.mapImages.MapPlayerArrow;
  ctx.save();
  ctx.translate(x, y);
  ctx.beginPath();
  ctx.arc(0, 0, size * 0.48, 0, Math.PI * 2);
  ctx.fillStyle = 'rgba(248, 216, 78, 0.22)';
  ctx.fill();
  ctx.rotate(yaw);
  if (arrowImg && arrowImg.complete && arrowImg.naturalWidth > 0) {
    ctx.shadowColor = 'rgba(0, 0, 0, 0.92)';
    ctx.shadowBlur = 4;
    ctx.drawImage(arrowImg, -size / 2, -size / 2, size, size);
  } else {
    const r = size * 0.48;
    ctx.beginPath();
    ctx.moveTo(0, -r);
    ctx.lineTo(r * 0.72, r * 0.72);
    ctx.lineTo(0, r * 0.34);
    ctx.lineTo(-r * 0.72, r * 0.72);
    ctx.closePath();
    ctx.fillStyle = '#F8D84E';
    ctx.fill();
    ctx.lineWidth = 1.6;
    ctx.strokeStyle = '#12100E';
    ctx.stroke();
  }
  ctx.restore();
}

function finderSpots() {
  return (state.finleyCatalog?.spots || []).filter(s => s.kind === 'roaming' || s.kind === 'trapped');
}

function findFinley(snap, hero) {
  const spots = finderSpots();
  const f = snap?.finley || {};
  const live = snap?.inWorld && f.liveStateResolved && spots.find(s => f.state === 1 ? s.kind === 'trapped' :
    f.state === 2 && s.kind === 'roaming' && s.index === f.activeSpotIndex);
  const valid = snap?.inWorld && hero.valid;
  const uv = projectActiveMap(false, hero.x, hero.z, state.mapProj);
  const surface = isSurfaceUv(uv.u, uv.v);
  const distance = p => Math.hypot(p.x - hero.x, p.z - hero.z);
  const spot = state.finderSpot < 0 ? live : spots.find(s => s.index === state.finderSpot);
  const route = { spot, confirmed: Boolean(spot && live === spot), range: 60 };
  if (!valid || !spot) return route;
  let point = route.confirmed && Number.isFinite(f.x) && Number.isFinite(f.z) &&
    (f.x || f.z) ? f : spot;
  const inside = spot.isInterior || spot.isUnderground;
  const nearestFt = resolveNearestFastTravelWhisper(spot, snap);
  route.nearestFt = nearestFt;
  if (inside && surface) {
    const nw = nearestFt.whisper;
    if (!nw || nw.isInterior || nw.isUnderground || !isSurfaceUv(nw.mapU, nw.mapV)) return route;
    point = nw;
    route.via = nw;
  } else if (!surface && (!inside || (inBlackTrench(hero.x, hero.z) ? !inBlackTrench(point.x, point.z) : distance(point) > 250))) return route;
  const d = distance(point);
  if (!Number.isFinite(d)) return route;
  route.dx = point.x - hero.x;
  route.dz = point.z - hero.z;
  route.distance = d;
  route.range = Math.max(60, Math.ceil(d * 1.2 / 20) * 20);
  return route;
}

function renderFinderSpots() {
  const row = $('finder-spots');
  clearNode(row);
  for (const spot of [null, ...finderSpots()]) {
    const idx = spot?.index ?? -1;
    const btn = el('button', 'seg-btn');
    btn.type = 'button';
    if (spot) btn.appendChild(el('small', '', t(spot.regionZh, spot.regionEn)));
    btn.append(spot ? t(spot.nameZh, spot.nameEn) : t('自动跟踪', 'Auto track'));
    btn.classList.toggle('is-active', state.finderSpot === idx);
    btn.setAttribute('aria-pressed', String(state.finderSpot === idx));
    btn.addEventListener('click', () => {
      state.finderSpot = idx;
      for (const b of row.children) {
        b.classList.toggle('is-active', b === btn);
        b.setAttribute('aria-pressed', String(b === btn));
      }
      haptic('click');
      renderFinder(api.lastSnapshot);
    });
    row.appendChild(btn);
  }
}

function renderFinder(snap) {
  const hero = getHeroPose(snap);
  const route = findFinley(snap, hero);
  const { spot, via } = route;
  $('lbl-radar-range').textContent = t('自动量程 ', 'Auto range ') + route.range + ' m';
  const absent = snap?.finley?.state === 3;
  $('finder-status').textContent = !snap?.inWorld ? t('等待进入游戏', 'Waiting for game') :
    route.confirmed && spot.kind === 'trapped' ? t('仍被困 · 已定位', 'Located · Trapped') :
    route.confirmed ? t('已确认位置', 'Confirmed') :
    spot ? t('手动查看 · 候选点', 'Manual · Candidate') :
    absent ? t('本轮未出现', 'Absent') : t('正在确认位置', 'Locating');
  const title = spot && t(spot.nameZh, spot.nameEn);
  $('finder-title').textContent = spot ?
    (spot.kind === 'roaming' ? t(spot.regionZh, spot.regionEn) + ' · ' + title : title) :
    !snap?.inWorld ? t('等待进入游戏', 'Waiting for game') :
    absent ? t('本轮暂未出现', 'No active stop') : t('正在读取芬利位置', 'Locating Finley');
  let bearing = !hero.valid ? t('等待角色坐标', 'Waiting for position') :
    spot ? t('不同场景 · 请按地标查找', 'Different scene · See landmark below') :
      t('自动跟踪中', 'Auto tracking');
  if (Number.isFinite(route.distance)) {
    bearing = route.distance < 2 ? t('已到达目标附近', 'Near destination') :
      `${compassDirection(route.dx, route.dz)} · ${route.distance.toFixed(1)} m`;
    if (via) bearing += t(' · 先前往低语 ', ' · Via Whisper ') + t(via.nameZh, via.nameEn);
  }
  $('finder-bearing').textContent = bearing;
  let tipText = spot ? t(spot.landmarkTipZh, spot.landmarkTipEn) :
    (t(snap?.finley?.statusNoteZh, snap?.finley?.statusNoteEn) || t('进入世界后自动定位芬利。', 'Tracks Finley after you enter a realm.'));
  if (spot && route.nearestFt) {
    if (route.nearestFt.whisper) {
      const wn = getLang() === 'en' ? route.nearestFt.whisper.nameEn : route.nearestFt.whisper.nameZh;
      const distSuffix = route.nearestFt.distance > 0 ? ` · ${Math.round(route.nearestFt.distance)}m` : '';
      tipText = (route.nearestFt.fastTravelVerified
        ? t(`最近可快传低语：${wn}${distSuffix}`, `Nearest Fast-Travel: ${wn}${distSuffix}`)
        : t(`最近低语：${wn}${distSuffix}`, `Nearest Whisper: ${wn}${distSuffix}`)) + '\n' + tipText;
    } else if (route.nearestFt.noneFastTravelUnlocked) {
      tipText = t('暂无已解锁快速传送的低语', 'No fast-travel Whisper unlocked') + '\n' + tipText;
    }
  }
  $('finder-tip').textContent = tipText;
}

function drawFinder(ctx, route, cx, cy, scale) {
  if (!Number.isFinite(route.distance)) return;
  const x = cx + route.dx * scale, y = cy - route.dz * scale;
  const color = route.confirmed ? '#F8D84E' : '#76E7CE';
  ctx.save();
  ctx.strokeStyle = color;
  ctx.lineWidth = 2;
  ctx.shadowColor = '#12100e';
  ctx.shadowBlur = 3;
  const near = route.distance * scale < 18;
  if (!near) {
    ctx.setLineDash([3, 6]);
    ctx.beginPath();
    ctx.moveTo(cx, cy);
    ctx.lineTo(x, y);
    ctx.stroke();
    ctx.setLineDash([]);
  }
  ctx.beginPath();
  ctx.arc(near ? cx : x, near ? cy : y, near ? 16 : 14, 0, Math.PI * 2);
  ctx.fillStyle = '#191610';
  ctx.fill();
  ctx.stroke();
  if (!near) {
    const pin = route.via
      ? (getTintedWhisperCanvas('fastTravel') || state.mapImages.IconWhisperSwirl)
      : state.mapImages[route.confirmed ? 'FinleyPortraitPin' : 'FinleyMapPin'];
    if (pin && (pin instanceof HTMLCanvasElement || (pin.complete && pin.naturalWidth))) ctx.drawImage(pin, x - 13, y - 13, 26, 26);
    else {
      ctx.fillStyle = color;
      ctx.fillRect(x - 4, y - 4, 8, 8);
    }
  }
  ctx.restore();
}

function syncWorldSubBadges(snap) {
  const list = Array.isArray(snap?.shortcuts) ? snap.shortcuts : [];
  const closedCount = list.filter((sc) => !sc.isOpen && !sc.isDisabled).length;
  const txt = closedCount > 0 ? t(`${closedCount}未开`, `${closedCount}`) : '';
  for (const id of ['cnt-world-sub-shortcuts', 'cnt-world-sub-shortcuts-sc']) {
    const pill = $(id);
    if (!pill) continue;
    pill.hidden = !closedCount;
    if (pill.textContent !== txt) pill.textContent = txt;
  }
}

function drawRadarCompass() {
  const canvas = $('radar-compass-canvas');
  if (!canvas || state.activeTab !== 'shortcuts') return;
  const rect = canvas.getBoundingClientRect();
  if (rect.width < 10) return;

  const dpr = Math.min(window.devicePixelRatio || 1, 2);
  const sz = Math.round(rect.width * dpr);
  if (canvas.width !== sz || canvas.height !== sz) {
    canvas.width = sz;
    canvas.height = sz;
  }

  const ctx = canvas.getContext('2d');
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  const W = rect.width;
  const R = W / 2 - 4;
  const cx = W / 2;
  const cy = W / 2;
  ctx.clearRect(0, 0, W, W);

  const snap = api.lastSnapshot || {};
  const hero = getHeroPose(snap);
  // Pure shortcut radar: never draw Finley here
  const range = Math.max(5, Number(state.radarRange) || 50);
  const pxPerMeter = R / range;
  const trench = Boolean(hero.valid && inBlackTrench(hero.x, hero.z));
  const heroUv = hero.valid ? projectActiveMap(trench, hero.x, hero.z, state.mapProj) : null;
  const mapImg = trench ? state.mapImages.MapBlackTrench : state.mapImages.MapIsolaSacra;
  const mapScale = trench ? TRENCH_MAP_SCALE : state.mapProj.scale;
  const canDrawMap = Boolean(
    state.radarShowMap && hero.valid && heroUv && isSurfaceUv(heroUv.u, heroUv.v)
    && mapImg && mapImg.complete && mapImg.naturalWidth > 0
  );

  // Clip everything inside the circular radar/minimap disc
  ctx.save();
  ctx.beginPath();
  ctx.arc(cx, cy, R, 0, Math.PI * 2);
  ctx.clip();

  if (canDrawMap) {
    // Full un-fogged Isola Sacra / Black Trench HD map, 1:1 co-registered with world coordinates
    const imgW = mapImg.naturalWidth;
    const imgH = mapImg.naturalHeight;
    const srcCx = heroUv.u * imgW;
    const srcCy = heroUv.v * imgH;
    const srcR = range * mapScale * imgW;
    const k = R / srcR;

    ctx.fillStyle = '#0F0E0D';
    ctx.fillRect(0, 0, W, W);
    ctx.drawImage(mapImg, cx - srcCx * k, cy - srcCy * k, imgW * k, imgH * k);

    // Light scrim & rim vignette so rings, units, and shortcut blips stay crisp
    ctx.fillStyle = 'rgba(14, 12, 10, 0.24)';
    ctx.fillRect(0, 0, W, W);
    const vig = ctx.createRadialGradient(cx, cy, R * 0.72, cx, cy, R);
    vig.addColorStop(0, 'rgba(12, 10, 8, 0)');
    vig.addColorStop(1, 'rgba(12, 10, 8, 0.44)');
    ctx.fillStyle = vig;
    ctx.fillRect(0, 0, W, W);

    // All 3 concentric range rings + subtle crosshair aligned with meter unit labels
    ctx.strokeStyle = 'rgba(207, 166, 91, 0.36)';
    ctx.lineWidth = 1;
    for (const frac of [0.333, 0.666, 1.0]) {
      ctx.beginPath();
      ctx.arc(cx, cy, R * frac, 0, Math.PI * 2);
      ctx.stroke();
    }
    ctx.strokeStyle = 'rgba(232, 224, 210, 0.16)';
    ctx.beginPath();
    ctx.moveTo(cx - R, cy); ctx.lineTo(cx + R, cy);
    ctx.moveTo(cx, cy - R); ctx.lineTo(cx, cy + R);
    ctx.stroke();

    // Whispers on active terrain (Isola Sacra or Black Trench; never Finley)
    if (Array.isArray(state.whispersCatalog?.whispers)) {
      const wsLive = Array.isArray(snap.whispers) ? snap.whispers : [];
      const liveByIdx = new Map(wsLive.map((w) => [Number(w.catalogIndex), w]));
      const swirlImg = state.mapImages.IconWhisperSwirl;
      const scaleInv = 1 / mapScale;
      for (const w of state.whispersCatalog.whispers) {
        if (!onActiveMap(trench, w)) continue;
        const wUv = trench ? projectActiveMap(true, w.x, w.z, state.mapProj) : { u: w.mapU, v: w.mapV };
        const wx = cx + (wUv.u - heroUv.u) * scaleInv * pxPerMeter;
        const wy = cy + (wUv.v - heroUv.v) * scaleInv * pxPerMeter;
        if (Math.hypot(wx - cx, wy - cy) > R + 12) continue;
        const live = liveByIdx.get(Number(w.catalogIndex));
        const unlocked = Boolean(live && live.unlocked);
        const iconSz = unlocked ? 16 : 13;
        ctx.save();
        if (unlocked) {
          ctx.beginPath();
          ctx.arc(wx, wy, 9, 0, Math.PI * 2);
          ctx.fillStyle = 'rgba(248, 216, 78, 0.22)';
          ctx.fill();
        }
        if (swirlImg && swirlImg.complete && swirlImg.naturalWidth > 0) {
          ctx.globalAlpha = unlocked ? 0.92 : 0.72;
          ctx.shadowColor = unlocked ? 'rgba(248, 216, 78, 0.7)' : 'rgba(0, 0, 0, 0.85)';
          ctx.shadowBlur = unlocked ? 5 : 2;
          ctx.drawImage(swirlImg, wx - iconSz / 2, wy - iconSz / 2, iconSz, iconSz);
        } else {
          ctx.beginPath();
          ctx.arc(wx, wy, 4, 0, Math.PI * 2);
          ctx.fillStyle = unlocked ? '#F8D84E' : '#EAE6DF';
          ctx.fill();
        }
        ctx.restore();
      }
    }
  } else {
    // Clean dark obsidian radar disc
    const bg = ctx.createRadialGradient(cx, cy, 4, cx, cy, R);
    bg.addColorStop(0, '#1e1b17');
    bg.addColorStop(1, '#12100e');
    ctx.fillStyle = bg;
    ctx.fillRect(0, 0, W, W);

    // Rotating subtle brass sweep wedge
    if (!PREFERS_REDUCED_MOTION) {
      ctx.beginPath();
      ctx.moveTo(cx, cy);
      ctx.arc(cx, cy, R, state.radarSweepAngle - 0.38, state.radarSweepAngle);
      ctx.closePath();
      ctx.fillStyle = 'rgba(207, 166, 91, 0.11)';
      ctx.fill();
    }

    // Concentric range rings & crosshairs
    ctx.strokeStyle = 'rgba(207, 166, 91, 0.2)';
    ctx.lineWidth = 1;
    for (const frac of [0.333, 0.666, 1.0]) {
      ctx.beginPath();
      ctx.arc(cx, cy, R * frac, 0, Math.PI * 2);
      ctx.stroke();
    }
    ctx.strokeStyle = 'rgba(232, 224, 210, 0.08)';
    ctx.beginPath();
    ctx.moveTo(cx - R, cy); ctx.lineTo(cx + R, cy);
    ctx.moveTo(cx, cy - R); ctx.lineTo(cx, cy + R);
    ctx.stroke();

    // Small hint if map toggle is ON but player is underground/interior
    if (state.radarShowMap && hero.valid && heroUv && !isSurfaceUv(heroUv.u, heroUv.v)) {
      ctx.fillStyle = 'rgba(18, 16, 14, 0.8)';
      ctx.fillRect(cx - 38, cy + R * 0.42, 76, 18);
      ctx.fillStyle = '#CFC6B6';
      ctx.font = '600 10px sans-serif';
      ctx.textAlign = 'center';
      ctx.textBaseline = 'middle';
      ctx.fillText(t('地下 / 室内', 'Underground'), cx, cy + R * 0.42 + 9);
    }
  }

  // Always draw crisp meter labels on all 3 rings (5m / 20m / 50m / 100m)
  ctx.save();
  ctx.font = '700 10.5px sans-serif';
  ctx.textAlign = 'left';
  ctx.textBaseline = 'middle';
  [0.333, 0.666, 1.0].forEach((frac, idx) => {
    const val = range * frac;
    const rounded1 = Math.round(val * 10) / 10;
    const lbl = val >= 10 ? `${Math.round(val)}m` : `${Number.isInteger(rounded1) ? Math.round(val) : rounded1.toFixed(1)}m`;
    const ly = idx < 2 ? (cy - R * frac + 10) : (cy - R + 17);
    ctx.lineWidth = 3.2;
    ctx.strokeStyle = 'rgba(14, 12, 10, 0.92)';
    ctx.strokeText(lbl, cx + 5, ly);
    ctx.fillStyle = '#E8CA8C';
    ctx.fillText(lbl, cx + 5, ly);
  });
  ctx.restore();

  // Interactive shortcut markers with desktop-parity shapes (◆ closed/reuse, ● open/lock)
  const rimRadius = Math.max(12, R - 14);
  const filtered = getFilteredShortcuts(snap);
  let selectedDraw = null;
  for (const sc of filtered) {
    const rel = getShortcutRelative(sc, hero);
    const dist = Math.hypot(rel.dx, rel.dz);
    const outOfRange = dist > range;
    let bx = cx + rel.dx * pxPerMeter;
    let by = cy - rel.dz * pxPerMeter;
    if (outOfRange && dist > 0.001) {
      bx = cx + (rel.dx / dist) * rimRadius;
      by = cy - (rel.dz / dist) * rimRadius;
    }
    const isSel = shortcutKey(sc) === state.radarSelectedKey;
    let color = '#E8B04B';
    if (sc.isDisabled) color = '#8A8072';
    else if (sc.isReusable || sc.kind === 10) color = '#76E7CE';
    else if (sc.isOpen) color = '#63AD77';

    const useDiamond = !sc.isOpen && !sc.isDisabled;
    if (isSel) {
      ctx.beginPath();
      ctx.arc(bx, by, 11.5, 0, Math.PI * 2);
      ctx.strokeStyle = '#F8D84E';
      ctx.lineWidth = 2;
      ctx.stroke();
      selectedDraw = { bx, by, sc, dist: Math.hypot(rel.dx, rel.dy, rel.dz) };
    }
    ctx.beginPath();
    if (useDiamond) {
      const dr = isSel ? 7 : (outOfRange ? 5 : 6);
      ctx.moveTo(bx, by - dr);
      ctx.lineTo(bx + dr, by);
      ctx.lineTo(bx, by + dr);
      ctx.lineTo(bx - dr, by);
      ctx.closePath();
    } else {
      const dotR = isSel ? 6 : (outOfRange ? 3.8 : 4.8);
      ctx.arc(bx, by, dotR, 0, Math.PI * 2);
    }
    ctx.fillStyle = color;
    ctx.fill();
    ctx.lineWidth = outOfRange ? 1.2 : 1.6;
    ctx.strokeStyle = outOfRange ? 'rgba(255, 255, 255, 0.72)' : '#0D0C0B';
    ctx.stroke();
  }

  // Official golden yellow player direction arrow centered at hero
  drawPlayerDirectionArrow(ctx, cx, cy, hero.yaw, 24);

  // Selected blip inline callout pill clamped inside the radar disc
  if (selectedDraw) {
    const desc = (getLang() === 'en'
      ? (selectedDraw.sc.descEn || selectedDraw.sc.descZh)
      : (selectedDraw.sc.descZh || selectedDraw.sc.descEn)) || shortcutKindShort(selectedDraw.sc.kind);
    const pillTxt = `${desc} · ${selectedDraw.dist.toFixed(1)}m`;
    ctx.save();
    ctx.font = '600 10.5px sans-serif';
    ctx.textAlign = 'left';
    ctx.textBaseline = 'middle';
    const maxW = Math.min(W - 44, 180);
    let drawTxt = pillTxt;
    while (drawTxt.length > 4 && ctx.measureText(drawTxt).width + 14 > maxW) {
      drawTxt = `${drawTxt.slice(0, -2)}…`;
    }
    const pw = Math.ceil(ctx.measureText(drawTxt).width) + 14;
    const ph = 20;
    let lx = selectedDraw.bx - pw / 2;
    lx = Math.max(cx - R * 0.72, Math.min(cx + R * 0.72 - pw, lx));
    let ly = selectedDraw.by - 28;
    if (ly < cy - R + 24) ly = selectedDraw.by + 16;
    ly = Math.max(cy - R + 18, Math.min(cy + R - ph - 18, ly));
    ctx.fillStyle = 'rgba(18, 16, 14, 0.94)';
    ctx.strokeStyle = 'rgba(248, 216, 78, 0.85)';
    ctx.lineWidth = 1;
    ctx.beginPath();
    if (ctx.roundRect) ctx.roundRect(lx, ly, pw, ph, 10);
    else ctx.rect(lx, ly, pw, ph);
    ctx.fill();
    ctx.stroke();
    ctx.fillStyle = '#F8E3A3';
    ctx.fillText(drawTxt, lx + 7, ly + ph / 2 + 0.5);
    ctx.restore();
  }

  ctx.restore();
}

function renderRadarTargetCard(snap) {
  const card = $('radar-target-card');
  const empty = $('radar-target-empty');
  const body = $('radar-target-body');
  if (!empty || !body) return;
  const filtered = getFilteredShortcuts(snap);
  const target = filtered.find((sc) => shortcutKey(sc) === state.radarSelectedKey);
  if (!target) {
    empty.hidden = false;
    body.hidden = true;
    if (card) card.classList.remove('has-target');
    return;
  }
  empty.hidden = true;
  body.hidden = false;
  if (card) card.classList.add('has-target');
  const desc = (getLang() === 'en' ? (target.descEn || target.descZh) : (target.descZh || target.descEn)) || shortcutKindLong(target.kind);
  const zone = getLang() === 'en' ? (target.zoneEn || target.zoneZh || '') : (target.zoneZh || target.zoneEn || '');
  $('radar-target-title').textContent = zone ? `${desc} · ${zone}` : desc;
  const stEl = $('radar-target-status');
  if (stEl) {
    if (target.isDisabled) {
      stEl.textContent = t('已锁定', 'Locked');
      stEl.className = 'sc-state-pill is-disabled';
    } else if (target.isOpen) {
      stEl.textContent = target.canOpen && target.kind !== 10 ? t('待修复', 'Repair') : t('已开启', 'Open');
      stEl.className = 'sc-state-pill is-open';
    } else {
      stEl.textContent = target.isReusable || target.kind === 10 ? t('可重复', 'Reuse') : t('未开启', 'Closed');
      stEl.className = 'sc-state-pill is-closed';
    }
  }
  const hero = getHeroPose(snap);
  const rel = getShortcutRelative(target, hero);
  const liveDist = Math.hypot(rel.dx, rel.dy, rel.dz);
  $('radar-target-sub').textContent = `${liveDist.toFixed(1)}m · ${compassDirection(rel.dx, rel.dz)} · ${formatHeightDelta(rel.dy)}`;

  const openBtn = $('btn-radar-target-open');
  const closeBtn = $('btn-radar-target-close');
  openBtn.textContent = target.kind === 10 ? t('转动', 'Turn') : (target.isOpen && target.canOpen ? t('修复', 'Repair') : t('开启', 'Open'));
  closeBtn.textContent = target.kind === 10 ? t('复位', 'Reset') : t('关闭', 'Close');
  openBtn.disabled = !canUseShortcut(snap, target, 'open');
  closeBtn.disabled = !canUseShortcut(snap, target, 'close');
}

function startRadarLoop() {
  if (state.radarRafId) return;
  state.radarLastTs = performance.now();
  const tick = (now) => {
    if (state.activeTab !== 'shortcuts' || document.visibilityState !== 'visible') {
      state.radarRafId = 0;
      return;
    }
    const dt = (now - state.radarLastTs) / 1000;
    state.radarLastTs = now;
    if (!PREFERS_REDUCED_MOTION) {
      state.radarSweepAngle += dt * (Math.PI * 2 / 6.0);
    }
    stepPoseSmooth(dt);
    drawRadarCompass();
    state.radarRafId = requestAnimationFrame(tick);
  };
  state.radarRafId = requestAnimationFrame(tick);
}

function stopRadarLoop() {
  if (state.radarRafId) {
    cancelAnimationFrame(state.radarRafId);
    state.radarRafId = 0;
  }
}

function setShortcutsMode(mode) {
  // Unified pure shortcut radar + always-visible list below
  state.scViewMode = mode === 'list' ? 'radar' : (mode === 'finley' ? 'radar' : 'radar');
  $('radar-compass-card').hidden = false;
  $('shortcut-list').hidden = false;
  $('finder').hidden = true;
  $('radar-target-card').hidden = false;
  for (const id of ['sc-filters', 'sc-toolbar', 'btn-trigger-nearest', 'badge-shortcut-bridge']) {
    if ($(id)) $(id).hidden = false;
  }
  syncShortcutsScanLease();
  ensureWorldCatalogs();
  preloadMapImages();
  startRadarLoop();
  renderShortcuts(api.lastSnapshot, true);
}

function setRefreshBtnBusy(btnId, busy) {
  const btn = $(btnId);
  if (!btn) return;
  btn.classList.toggle('is-refreshing', Boolean(busy));
  btn.setAttribute('aria-busy', busy ? 'true' : 'false');
}

function finishShortcutRefreshFeedback() {
  if (state.scRefreshTimer) {
    clearTimeout(state.scRefreshTimer);
    state.scRefreshTimer = null;
  }
  state.scRefreshPending = false;
  setRefreshBtnBusy('btn-sc-refresh', Boolean(api.lastSnapshot?.shortcutsRefreshing));
}

function syncShortcutRefreshButton(snap) {
  const backendRefreshing = Boolean(snap && snap.shortcutsRefreshing);
  if (state.scRefreshPending) {
    const scanSeq = Number(snap?.shortcutsScanSeq ?? -1);
    const seqAdvanced = Number.isFinite(scanSeq) && scanSeq >= 0 && scanSeq !== state.scRefreshStartScanSeq;
    const elapsed = Date.now() - state.scRefreshStartedAt;
    if (!backendRefreshing && seqAdvanced) {
      const remain = Math.max(0, 260 - elapsed);
      if (remain === 0) {
        finishShortcutRefreshFeedback();
      } else {
        clearTimeout(state.scRefreshTimer);
        state.scRefreshTimer = setTimeout(finishShortcutRefreshFeedback, remain);
      }
      return;
    }
  }
  setRefreshBtnBusy('btn-sc-refresh', state.scRefreshPending || backendRefreshing);
}

function renderShortcutReadonlyNote(snap) {
  const note = $('sc-readonly-note');
  if (!note) return;
  if (!snap || !snap.inWorld) {
    note.hidden = true;
    return;
  }
  const missingCaps = snap.writeAllowed === undefined || snap.realmWriteAllowed === undefined;
  let msg = '';
  if (missingCaps) {
    const ver = (api.info && api.info.version) || snap.version || 'unknown';
    const curVer = formatVersionBadge(getClientVersion());
    msg = t(
      `检测到旧版电脑端修改器 (v${ver})，当前处于只读保护模式。请更新电脑端至 ${curVer} 后即可点击开启/关闭捷径。`,
      `Older PC trainer (v${ver}) detected — read-only mode. Update the PC trainer to ${curVer} to enable Open/Close shortcuts.`
    );
  } else if (snap.coopAvailable || (snap.writeAllowed && !snap.realmWriteAllowed)) {
    msg = t(
      '当前为联机 / 共享王国，捷径开启与关闭仅限离线单人王国。',
      'Co-op / shared realm detected — shortcut actions are solo-realm only.'
    );
  } else if (!snap.writeAllowed) {
    msg = (snap.statusMessage && String(snap.statusMessage).trim())
      || t('当前为只读状态，等待可写入的离线单人会话。', 'Read-only mode — waiting for a writable offline solo session.');
  } else if (!snap.shortcutBridgeReady) {
    msg = t(
      '捷径模拟桥接正在初始化（舵轮类可直接操作），请稍候或点击刷新。',
      'Shortcut simulation bridge is initializing (cogs remain usable). Wait a moment or tap refresh.'
    );
  }
  if (msg) {
    if (note.textContent !== msg) note.textContent = msg;
    note.hidden = false;
  } else {
    note.hidden = true;
  }
}

function moveOrInsertBefore(parent, node, refNode) {
  if (node === refNode) return;
  if ('moveBefore' in Element.prototype && node.parentNode === parent) {
    parent.moveBefore(node, refNode);
  } else {
    parent.insertBefore(node, refNode);
  }
}

function createShortcutCardEntry(key) {
  const card = el('div', 'sc-card');
  card.dataset.scKey = key;

  const main = el('div', 'sc-main');
  const top = el('div', 'sc-top-line');
  const kBadge = el('span', 'sc-kind-badge');
  const stPill = el('span', 'sc-state-pill');
  const keyPill = el('span', 'sc-state-pill');
  keyPill.hidden = true;
  const oneWayPill = el('span', 'sc-state-pill');
  oneWayPill.hidden = true;
  top.appendChild(kBadge);
  top.appendChild(stPill);
  top.appendChild(keyPill);
  top.appendChild(oneWayPill);

  const descEl = el('div', 'sc-desc');
  const metricsEl = el('div', 'sc-metrics');
  main.appendChild(top);
  main.appendChild(descEl);
  main.appendChild(metricsEl);

  const actions = el('div', 'sc-actions');
  const openBtn = el('button', 'sc-trigger-btn sc-btn-open');
  openBtn.type = 'button';
  openBtn.dataset.action = 'open';
  const closeBtn = el('button', 'sc-trigger-btn sc-btn-close');
  closeBtn.type = 'button';
  closeBtn.dataset.action = 'close';
  actions.appendChild(openBtn);
  actions.appendChild(closeBtn);

  card.appendChild(main);
  card.appendChild(actions);

  return { card, kBadge, stPill, keyPill, oneWayPill, descEl, metricsEl, openBtn, closeBtn, lastSig: '' };
}

function updateShortcutCardEntry(entry, snap, sc, lang) {
  const canOpen = canUseShortcut(snap, sc, 'open');
  const canClose = canUseShortcut(snap, sc, 'close');
  const distStr = Number(sc.distance || 0).toFixed(1);
  const dirStr = compassDirection(sc.dx, sc.dz);
  const dyStr = formatHeightDelta(sc.dy);
  const descText = (lang === 'en' ? (sc.descEn || sc.descZh) : (sc.descZh || sc.descEn)) || shortcutKindLong(sc.kind);
  const zoneText = lang === 'en' ? (sc.zoneEn || sc.zoneZh || '') : (sc.zoneZh || sc.zoneEn || '');
  const fullDesc = zoneText ? `${descText} · ${zoneText}` : descText;
  const metricsText = `${distStr}m · ${dirStr} · ${dyStr}`;
  const openText = sc.kind === 10 ? t('转动', 'Turn') : (sc.isOpen && sc.canOpen ? t('修复', 'Repair') : t('开启', 'Open'));
  const closeText = sc.kind === 10 ? t('复位', 'Reset') : t('关闭', 'Close');

  const sig = `${lang}|${sc.kind}|${sc.isOpen ? 1 : 0}|${sc.isDisabled ? 1 : 0}|${sc.canOpen ? 1 : 0}|${sc.canClose ? 1 : 0}|${canOpen ? 1 : 0}|${canClose ? 1 : 0}|${sc.requiresKey ? 1 : 0}|${sc.isOneWay ? 1 : 0}|${fullDesc}|${metricsText}`;
  if (entry.lastSig === sig) return;
  entry.lastSig = sig;

  entry.card.classList.toggle('is-open', Boolean(sc.isOpen && !sc.canOpen && !sc.canClose));

  const kindLabel = shortcutKindShort(sc.kind);
  if (entry.kBadge.textContent !== kindLabel) entry.kBadge.textContent = kindLabel;
  const kindColor = SHORTCUT_KIND_COLORS[sc.kind] || '#A99F90';
  if (entry.kBadge.style.color !== kindColor) entry.kBadge.style.color = kindColor;

  let stText;
  let stCls;
  if (sc.isDisabled) {
    stText = t('不可用', 'Unavailable');
    stCls = 'sc-state-pill is-disabled';
  } else if (sc.isOpen) {
    stText = sc.canOpen && sc.kind !== 10 ? t('待修复', 'Repair') : t('已开启', 'Open');
    stCls = 'sc-state-pill is-open';
  } else {
    stText = t('未开启', 'Closed');
    stCls = 'sc-state-pill is-closed';
  }
  if (entry.stPill.textContent !== stText) entry.stPill.textContent = stText;
  if (entry.stPill.className !== stCls) entry.stPill.className = stCls;

  entry.keyPill.hidden = !sc.requiresKey;
  if (sc.requiresKey) {
    const keyLbl = t('需钥匙', 'Key');
    if (entry.keyPill.textContent !== keyLbl) entry.keyPill.textContent = keyLbl;
  }
  entry.oneWayPill.hidden = !sc.isOneWay;
  if (sc.isOneWay) {
    const owLbl = t('单向', '1-Way');
    if (entry.oneWayPill.textContent !== owLbl) entry.oneWayPill.textContent = owLbl;
  }

  if (entry.descEl.textContent !== fullDesc) entry.descEl.textContent = fullDesc;
  if (entry.metricsEl.textContent !== metricsText) entry.metricsEl.textContent = metricsText;

  if (entry.openBtn.textContent !== openText) entry.openBtn.textContent = openText;
  entry.openBtn.disabled = !canOpen;
  if (entry.closeBtn.textContent !== closeText) entry.closeBtn.textContent = closeText;
  entry.closeBtn.disabled = !canClose;
}

function renderShortcuts(snap, force = false) {
  syncShortcutRefreshButton(snap);
  syncWorldSubBadges(snap);
  if (!force && state.activeTab !== 'shortcuts') {
    state.lastShortcutView = null;
    return;
  }

  const bridge = $('badge-shortcut-bridge');
  if (snap?.inWorld && (!snap.writeAllowed || !snap.realmWriteAllowed)) {
    bridge.textContent = t('只读', 'Read only');
    bridge.style.color = '';
  } else if (snap && snap.shortcutBridgeReady) {
    bridge.textContent = t('雷达就绪', 'Ready');
    bridge.style.color = '#B4E5BF';
  } else {
    bridge.textContent = t('未就绪', 'Offline');
    bridge.style.color = '';
  }

  if (snap && snap.heroPosValid && snap.heroPos) {
    const zone = getLang() === 'en' ? (snap.heroZoneEn || snap.heroZoneZh || t('未知区域', 'Unknown Zone')) : (snap.heroZoneZh || snap.heroZoneEn || t('未知区域', 'Unknown Zone'));
    $('radar-hero-zone').textContent = zone;
    $('radar-hero-coords').textContent = `X: ${Number(snap.heroPos.x || 0).toFixed(1)} · Y: ${Number(snap.heroPos.y || 0).toFixed(1)} · Z: ${Number(snap.heroPos.z || 0).toFixed(1)}`;
  } else {
    $('radar-hero-zone').textContent = t('等待角色坐标…', 'Waiting for hero pos…');
    $('radar-hero-coords').textContent = 'X: -- · Y: -- · Z: --';
  }

  if (state.scViewMode === 'finley') {
    $('sc-readonly-note').hidden = true;
    state.lastShortcutView = null;
    renderFinder(snap);
    return;
  }
  renderShortcutReadonlyNote(snap);
  renderRadarTargetCard(snap);
  if (state.activeTab === 'shortcuts' && state.scViewMode !== 'list') drawRadarCompass();

  const lang = getLang();
  const filterSig = `${state.scCoreOnly ? 1 : 0}:${state.scClosedOnly ? 1 : 0}:${state.scTypeFilter}:${state.scRadius}:${state.scSearch}:${lang}`;
  const view = `${shortcutViewKey(snap)}|${filterSig}`;
  if (!force && view === state.lastShortcutView) return;
  state.lastShortcutView = view;

  const list = $('shortcut-list');
  const empty = $('sc-empty');
  const filtered = getFilteredShortcuts(snap);
  $('btn-trigger-nearest').disabled = !filtered.some((sc) => !sc.isOpen && canUseShortcut(snap, sc, 'open'));

  state.scByKey.clear();
  if (!filtered.length) {
    if (state.scCardNodes.size > 0) {
      clearNode(list);
      state.scCardNodes.clear();
    }
    empty.hidden = false;
    return;
  }
  empty.hidden = true;

  const seenKeys = new Set();
  const orderedEntries = [];
  for (const sc of filtered) {
    let key = shortcutKey(sc);
    if (seenKeys.has(key)) key = `${key}#${orderedEntries.length}`;
    seenKeys.add(key);
    state.scByKey.set(key, sc);

    let entry = state.scCardNodes.get(key);
    if (!entry) {
      entry = createShortcutCardEntry(key);
      state.scCardNodes.set(key, entry);
    }
    entry.card.classList.toggle('is-selected', key === state.radarSelectedKey);
    updateShortcutCardEntry(entry, snap, sc, lang);
    orderedEntries.push(entry);
  }

  // Remove cards no longer in filtered results
  for (const [key, entry] of state.scCardNodes) {
    if (!seenKeys.has(key)) {
      if (entry.card.parentNode === list) list.removeChild(entry.card);
      state.scCardNodes.delete(key);
    }
  }

  // Reconcile DOM order in-place using moveBefore() (preserves touch/focus state)
  let cursor = list.firstChild;
  for (const entry of orderedEntries) {
    if (entry.card === cursor) {
      cursor = cursor.nextSibling;
    } else {
      moveOrInsertBefore(list, entry.card, cursor);
    }
  }
}

// ==================== STRICT VERSION MISMATCH GATE ====================
function renderVersionMismatchModal() {
  const m = state.versionMismatch;
  if (!m) return;
  const mobileVer = m.mobileVersion ? formatVersionBadge(m.mobileVersion) : t('未知版本', 'Unknown');
  const trainerVer = m.trainerVersion ? formatVersionBadge(m.trainerVersion) : t('未知版本', 'Unknown');
  const targetVer = m.targetVersion ? formatVersionBadge(m.targetVersion) : t('相同最新版', 'matching latest version');
  const outdated = m.outdatedSide || 'unknown';

  const pill = $('ver-mismatch-pill');
  const title = $('ver-mismatch-title');
  const desc = $('ver-mismatch-desc');
  const lblM = $('lbl-ver-mobile');
  const valM = $('val-ver-mobile');
  const badgeM = $('badge-ver-mobile');
  const lblT = $('lbl-ver-trainer');
  const valT = $('val-ver-trainer');
  const badgeT = $('badge-ver-trainer');
  const targetEl = $('ver-upgrade-target');
  const stepsEl = $('ver-upgrade-steps');
  const linkQuark = $('link-ver-quark');
  const linkQQ = $('link-ver-qq');
  if (linkQQ) linkQQ.textContent = t('QQ 闪传（汉化包 + 修改器）', 'QQ File (ZH + Trainer)');
  const linkGithub = $('link-ver-github');
  const btnRecheck = $('btn-ver-recheck');
  const btnReload = $('btn-ver-reload');
  const btnBackHub = $('btn-ver-back-hub');
  const btnSwitchHost = $('btn-ver-switch-host');

  if (pill) pill.textContent = t('版本强制校验未通过', 'Version Check Failed');
  if (title) title.textContent = t('版本不匹配 · 无法使用', 'Version Mismatch · Blocked');
  if (desc) {
    desc.textContent = t(
      '手机端与电脑端修改器的版本号必须完全一致，否则已禁止所有操作。请由版本较旧的一方进行升级。',
      'Mobile companion and PC trainer versions must match strictly. All controls are disabled until the outdated side is upgraded.'
    );
  }
  if (lblM) lblM.textContent = t('手机端当前版本', 'Mobile Version');
  if (valM) valM.textContent = mobileVer;
  if (lblT) lblT.textContent = t('修改器当前版本', 'PC Trainer Version');
  if (valT) valT.textContent = trainerVer;

  if (badgeM && badgeT) {
    badgeM.className = 'ver-status-chip';
    badgeT.className = 'ver-status-chip';
    if (outdated === 'mobile') {
      badgeM.textContent = t('版本较旧 · 必须升级', 'Outdated · Upgrade');
      badgeM.classList.add('is-outdated');
      badgeT.textContent = t('当前较新', 'Newer');
      badgeT.classList.add('is-ok');
    } else if (outdated === 'trainer') {
      badgeM.textContent = t('当前较新', 'Newer');
      badgeM.classList.add('is-ok');
      badgeT.textContent = t('版本较旧 · 必须升级', 'Outdated · Upgrade');
      badgeT.classList.add('is-outdated');
    } else {
      badgeM.textContent = t('需核对升级', 'Verify Version');
      badgeM.classList.add('is-outdated');
      badgeT.textContent = t('需核对升级', 'Verify Version');
      badgeT.classList.add('is-outdated');
    }
  }

  if (targetEl && stepsEl) {
    if (outdated === 'mobile') {
      targetEl.textContent = t(`请升级【手机端】至 ${targetVer}`, `Upgrade [Mobile] to ${targetVer}`);
      stepsEl.textContent = state.android
        ? t(
          `检测到手机伴侣 (${mobileVer}) 低于电脑修改器 (${trainerVer})。请下载并安装新版 Android 伴侣 APK (${targetVer}) 后点击重新检测。`,
          `Mobile companion (${mobileVer}) is older than the PC trainer (${trainerVer}). Install the updated APK (${targetVer}), then tap Recheck.`
        )
        : t(
          `检测到手机端页面 (${mobileVer}) 低于电脑修改器 (${trainerVer})。请点击下方「刷新页面清除缓存」加载新版页面。`,
          `Mobile web client (${mobileVer}) is older than the PC trainer (${trainerVer}). Reload this page to fetch the updated version.`
        );
    } else if (outdated === 'trainer') {
      targetEl.textContent = t(`请升级【电脑端修改器】至 ${targetVer}`, `Upgrade [PC Trainer] to ${targetVer}`);
      stepsEl.textContent = t(
        `检测到电脑修改器 (${trainerVer}) 低于手机端 (${mobileVer})。请在电脑上下载并启动新版修改器 (${targetVer}) 后点击重新检测。`,
        `PC trainer (${trainerVer}) is older than the mobile client (${mobileVer}). Download and launch PC trainer ${targetVer}, then tap Recheck.`
      );
    } else {
      targetEl.textContent = t('请将两端更新至相同最新版', 'Update Both Sides to Matching Version');
      stepsEl.textContent = t(
        `无法自动判定新旧顺序（手机端 ${mobileVer} / 修改器 ${trainerVer}）。请从官方渠道下载同一版本的 EXE 和 APK。`,
        `Could not determine which version is older (mobile ${mobileVer} / trainer ${trainerVer}). Download matching EXE and APK from official channels.`
      );
    }
  }

  if (linkQuark) {
    linkQuark.href = QUARK_TRAINER_URL;
    linkQuark.textContent = t('夸克网盘下载', 'Quark Drive');
  }
  if (linkGithub) {
    linkGithub.href = `${GITHUB_URL}/releases/latest`;
    linkGithub.textContent = t('GitHub 下载', 'GitHub Releases');
  }
  if (btnRecheck) btnRecheck.textContent = t('升级完成后重新检测', 'Recheck After Upgrade');
  if (btnReload) {
    btnReload.textContent = t('刷新页面清除缓存', 'Reload Page');
    btnReload.hidden = state.android || outdated !== 'mobile';
  }
  if (btnBackHub) {
    btnBackHub.textContent = t('返回连接页', 'Back to Hub');
    btnBackHub.hidden = !state.android;
  }
  if (btnSwitchHost) {
    btnSwitchHost.textContent = t('切换服务器地址', 'Switch Server URL');
    btnSwitchHost.hidden = state.android;
  }
}

function showVersionMismatchModal(mismatch) {
  state.versionMismatch = mismatch;
  for (const id of [
    'sheet-affix', 'sheet-spawner', 'sheet-item', 'sheet-presets',
    'sheet-map-pin', 'sheet-finley-spots', 'sheet-connection', 'mob-dll-dialog',
  ]) {
    closeSheet(id);
  }
  document.querySelector('.app-shell')?.classList.add('is-version-blocked');
  renderVersionMismatchModal();
  const dlg = $('dlg-version-mismatch');
  if (dlg && !dlg.open) {
    playSfx('error');
    haptic('error');
    dlg.showModal();
  }
  updateStatusPill();
}

function hideVersionMismatchModal() {
  state.versionMismatch = null;
  state.switchingHostFromMismatch = false;
  document.querySelector('.app-shell')?.classList.remove('is-version-blocked');
  const dlg = $('dlg-version-mismatch');
  if (dlg && dlg.open) dlg.close();
  updateStatusPill();
}

// ==================== UPDATER & BOOTSTRAP ====================
async function refreshUpdaterStatus() {
  try {
    state.updaterStatus = await api.getUpdaterStatus();
    renderUpdaterInfo();
    const tr = state.updaterStatus?.trainer || {};
    const zh = state.updaterStatus?.zhPatch || {};
    ensureMobUpdaterPolling(isMobUpdBusy(tr.phase) || isMobUpdBusy(zh.phase) || Boolean(zh.waitingForGameClose));
  } catch { /* ignore */ }
}

async function bootstrapConnection() {
  try {
    await api.getInfo();
  } catch (err) {
    if (err && err.versionMismatch) {
      showVersionMismatchModal(err.mismatch);
      return false;
    }
    /* offline — connectSSE will retry /api/info before snapshot/SSE */
  }
  if (api._versionBlocked) return false;
  if (api._infoVerified) hideVersionMismatchModal();
  renderConnectionInfo();
  if (api._infoVerified) {
    try {
      await api.loadCatalogs();
      applyStaticSprites();
      applyTranslations();
      ensureWorldCatalogs();
      refreshLoadouts();
    } catch (err) {
      if (err && err.versionMismatch) {
        showVersionMismatchModal(err.mismatch);
        return false;
      }
      if (err && err.authRequired) openSheet('sheet-connection');
    }
  }
  api.connectSSE();
  syncShortcutsScanLease();
  startFinleyCountdownTicker();
  renderUpdaterInfo();
  return api._infoVerified;
}

// ==================== EVENT WIRING ====================
function bindMapInteractions() {
  const canvas = $('world-map-canvas');
  if (!canvas) return;

  canvas.addEventListener('pointerdown', (e) => {
    canvas.setPointerCapture(e.pointerId);
    state.mapPointers.set(e.pointerId, { x: e.clientX, y: e.clientY });
    if (state.mapPointers.size === 1) {
      state.mapDragStart = { x: e.clientX, y: e.clientY, px: state.mapPanX, py: state.mapPanY };
      state.mapDragged = false;
    } else if (state.mapPointers.size === 2) {
      const pts = [...state.mapPointers.values()];
      const rect = canvas.getBoundingClientRect();
      state.mapPinchDist = Math.hypot(pts[1].x - pts[0].x, pts[1].y - pts[0].y);
      state.mapPinchZoomStart = state.mapZoom;
      state.mapPinchMidXStart = ((pts[0].x + pts[1].x) / 2) - (rect.left + rect.width / 2);
      state.mapPinchMidYStart = ((pts[0].y + pts[1].y) / 2) - (rect.top + rect.height / 2);
      state.mapPinchPanXStart = state.mapPanX;
      state.mapPinchPanYStart = state.mapPanY;
      state.mapDragged = true;
      setMapFollowHero(false);
    }
  });

  canvas.addEventListener('pointermove', (e) => {
    if (!state.mapPointers.has(e.pointerId)) return;
    state.mapPointers.set(e.pointerId, { x: e.clientX, y: e.clientY });

    if (state.mapPointers.size === 2 && state.mapPinchDist > 10) {
      const pts = [...state.mapPointers.values()];
      const rect = canvas.getBoundingClientRect();
      const d = Math.hypot(pts[1].x - pts[0].x, pts[1].y - pts[0].y);
      const midX = ((pts[0].x + pts[1].x) / 2) - (rect.left + rect.width / 2);
      const midY = ((pts[0].y + pts[1].y) / 2) - (rect.top + rect.height / 2);
      const newZoom = clamp(state.mapPinchZoomStart * (d / state.mapPinchDist), 1.0, 4.5);
      const scaleRatio = newZoom / (state.mapPinchZoomStart || 1);
      state.mapZoom = newZoom;
      state.mapPanX = midX - (state.mapPinchMidXStart - state.mapPinchPanXStart) * scaleRatio;
      state.mapPanY = midY - (state.mapPinchMidYStart - state.mapPinchPanYStart) * scaleRatio;
      setMapFollowHero(false);
      clampMapPan(rect.width, rect.height);
      drawWorldMap();
    } else if (state.mapPointers.size === 1 && state.mapDragStart) {
      const dx = e.clientX - state.mapDragStart.x;
      const dy = e.clientY - state.mapDragStart.y;
      if (Math.hypot(dx, dy) > 6) {
        state.mapDragged = true;
        setMapFollowHero(false);
      }
      if (state.mapDragged) {
        state.mapPanX = state.mapDragStart.px + dx;
        state.mapPanY = state.mapDragStart.py + dy;
        clampMapPan();
        drawWorldMap();
      }
    }
  });

  const endPtr = (e) => {
    state.mapPointers.delete(e.pointerId);
    if (state.mapPointers.size === 0 && state.mapDragStart && !state.mapDragged) {
      const rect = canvas.getBoundingClientRect();
      const tx = e.clientX - rect.left;
      const ty = e.clientY - rect.top;

      // Hit-test pins (prefer closest)
      let best = null;
      let bestD = Infinity;
      for (const hb of state.mapPinsHitbox) {
        const d = Math.hypot(tx - hb.x, ty - hb.y);
        if (d <= hb.r && d < bestD) { best = hb; bestD = d; }
      }
      if (best) {
        haptic('click');
        openMapPinSheet(best.payload);
      } else {
        // Double-tap to zoom
        const now = Date.now();
        if (now - state.mapLastTapMs < 290) {
          if (state.mapTrench) {
            if (state.mapZoom > 2.0) {
              applyMobileTrenchFraming();
              setMapFollowHero(false);
            } else {
              state.mapZoom = 2.5;
              state.mapTrenchNeedsFrame = false;
            }
          } else {
            state.mapZoom = state.mapZoom > 1.6 ? 1.0 : 2.2;
            if (state.mapZoom === 1.0) { state.mapPanX = 0; state.mapPanY = 0; setMapFollowHero(false); }
          }
          clampMapPan();
          drawWorldMap();
        }
        state.mapLastTapMs = now;
      }
    }
    if (state.mapPointers.size === 1) {
      const rem = [...state.mapPointers.values()][0];
      state.mapDragStart = { x: rem.x, y: rem.y, px: state.mapPanX, py: state.mapPanY };
      state.mapDragged = true;
    } else if (state.mapPointers.size === 0) {
      state.mapDragStart = null;
    }
  };
  canvas.addEventListener('pointerup', endPtr);
  canvas.addEventListener('pointercancel', endPtr);

  canvas.addEventListener('wheel', (e) => {
    e.preventDefault();
    state.mapTrenchNeedsFrame = false;
    const factor = e.deltaY < 0 ? 1.18 : 0.85;
    state.mapZoom = clamp(state.mapZoom * factor, 1.0, 4.5);
    if (state.mapZoom === 1.0) { state.mapPanX = 0; state.mapPanY = 0; }
    clampMapPan();
    drawWorldMap();
  }, { passive: false });

  $('btn-map-follow')?.addEventListener('click', () => {
    state.mapViewOverride = null;
    if (state.poseTarget.valid && state.mapTrench !== state.lastHeroInTrench) {
      switchMobileActiveMap(state.lastHeroInTrench, { keepFollow: true });
    }
    state.mapAutoZoomed = true;
    if (state.mapZoom < 1.35) state.mapZoom = 1.8;
    setMapFollowHero(true);
    stepMapFollow(1);
    haptic('click');
    drawWorldMap();
  });
  $('btn-map-zoom-in').addEventListener('click', () => {
    state.mapTrenchNeedsFrame = false;
    state.mapZoom = clamp(state.mapZoom * 1.35, 1.0, 4.5);
    clampMapPan();
    drawWorldMap();
  });
  $('btn-map-zoom-out').addEventListener('click', () => {
    state.mapTrenchNeedsFrame = false;
    state.mapZoom = clamp(state.mapZoom / 1.35, 1.0, 4.5);
    if (state.mapZoom === 1.0) { state.mapPanX = 0; state.mapPanY = 0; }
    clampMapPan();
    drawWorldMap();
  });
  $('btn-map-reset').addEventListener('click', () => {
    if (state.mapTrench) {
      applyMobileTrenchFraming();
    } else {
      state.mapZoom = 1.0; state.mapPanX = 0; state.mapPanY = 0; state.mapTrenchNeedsFrame = false;
    }
    state.mapAutoZoomed = true;
    setMapFollowHero(false);
    drawWorldMap();
  });
  window.addEventListener('resize', () => {
    if (state.activeTab === 'finley') {
      clampMapPan();
      drawWorldMap();
    }
  });

  for (const chip of document.querySelectorAll('.map-chip')) {
    chip.addEventListener('click', () => {
      const layer = chip.dataset.layer;
      if (!layer) return;
      state.mapLayers[layer] = !state.mapLayers[layer];
      chip.classList.toggle('is-selected', state.mapLayers[layer]);
      haptic('click');
      drawWorldMap();
    });
  }
  const layerChipsRow = $('map-layer-chips');
  if (layerChipsRow && !$('chip-layer-trench')) {
    const trenchChip = el('button', 'map-chip', t('黑沟渠', 'Trench'));
    trenchChip.type = 'button';
    trenchChip.id = 'chip-layer-trench';
    trenchChip.setAttribute('aria-pressed', 'false');
    trenchChip.addEventListener('click', () => {
      const next = !state.mapTrench;
      state.mapViewOverride = next;
      const heroOnNext = Boolean(state.poseTarget.valid && (state.lastHeroInTrench === next));
      switchMobileActiveMap(next, { keepFollow: heroOnNext });
      haptic('click');
      drawWorldMap();
    });
    layerChipsRow.appendChild(trenchChip);
    syncMobileMapChrome();
  }
}

const rateControls = createRateControls({
  mobile: true,
  revision: () => api.lastSnapshot?.worldRevision,
  send: payload => mobilePostAction('/api/qol', payload),
  tap: () => { playSfx('tap'); haptic('click'); },
});

function bindEvents() {
  // Top bar
  const sfxBtn = $('btn-sfx-toggle');
  if (sfxBtn) {
    sfxBtn.addEventListener('click', () => {
      const next = window.NrfwSfx ? window.NrfwSfx.toggle() : true;
      syncSfxButton();
      haptic('toggle');
      showToast(soundToggleToast(next), 'info', { silentSfx: true });
    });
  }
  window.addEventListener('nrfw-sfx-change', syncSfxButton);

  $('btn-lang-toggle').addEventListener('click', () => {
    const next = getLang() === 'en' ? 'zh' : 'en';
    setLang(next);
    playSfx('tap');
    haptic('click');
    applyTranslations();
    api.setServerLang(next).catch(() => {});
  });

  $('btn-status-pill').addEventListener('click', () => {
    haptic('click');
    $('input-sheet-pin').value = api.getPin();
    $('input-sheet-host').value = api.apiBase;
    syncAccessModeButtons(api.lastSnapshot);
    openSheet('sheet-connection');
  });

  {
    const riskDlg = $('dialog-risk-confirm');
    const applyMobileMode = async (mode, ack = false) => {
      try {
        await api.setAccessMode(mode, ack);
        showToast(mode === 'readonly'
          ? t('已切换为只读模式', 'Switched to Read-Only mode')
          : mode === 'risk'
            ? t('已切换为风险模式（风险自负）', 'Switched to Risk Mode (at your own risk)')
            : t('已恢复默认模式', 'Restored auto mode'));
      } catch (err) {
        showToast(err?.message || t('模式切换失败', 'Failed to switch mode'), true);
      }
    };
    if (riskDlg) {
      riskDlg.addEventListener('close', () => {
        const res = riskDlg.returnValue;
        riskDlg.returnValue = '';
        if (res === 'confirm') applyMobileMode('risk', true);
      });
    }
    for (const id of ['btn-mode-readonly', 'btn-mode-default', 'btn-mode-risk']) {
      const btn = $(id);
      if (!btn) continue;
      btn.addEventListener('click', () => {
        haptic('click');
        const mode = btn.dataset.accessMode;
        if (mode === 'risk' && !api.lastSnapshot?.riskModeActive) {
          if (riskDlg && typeof riskDlg.showModal === 'function') {
            riskDlg.returnValue = '';
            riskDlg.showModal();
            return;
          }
          if (!window.confirm(t('风险模式可能导致回滚或存档异常。37072 和 37081 的 F7 仍限本地单人。风险自负，确定启用？', 'Risk Mode may cause rollbacks or save corruption. F7 on 37072 and 37081 still requires local solo play. Enable at your own risk?'))) return;
          applyMobileMode('risk', true);
          return;
        }
        applyMobileMode(mode, false);
      });
    }
  }

  // Telemetry expand toggle
  $('btn-telemetry-expand').addEventListener('click', () => {
    state.telemetryExpanded = !state.telemetryExpanded;
    $('combat-telemetry-details').hidden = !state.telemetryExpanded;
    $('btn-telemetry-expand').setAttribute('aria-expanded', state.telemetryExpanded ? 'true' : 'false');
    $('btn-telemetry-expand').textContent = state.telemetryExpanded ? t('收起 ▴', 'Less ▴') : t('详情 ▾', 'More ▾');
    if (api.lastSnapshot) renderCombatTelemetry(api.lastSnapshot);
    haptic('click');
  });

  // Android-only controls
  if (state.android) {
    for (const node of document.querySelectorAll('.android-only')) node.hidden = false;
    $('wrap-sheet-host').hidden = true;
    const pcLink = $('btn-pc-link');
    if (pcLink) pcLink.hidden = true;

    try {
      state.keepScreenOn = localStorage.getItem(KEEP_SCREEN_KEY) === '1';
      safeAndroidBridge()?.keepScreenOn?.(state.keepScreenOn);
    } catch { /* ignore */ }
    const syncWakeUi = () => {
      $('btn-android-wake').setAttribute('aria-pressed', state.keepScreenOn ? 'true' : 'false');
      $('tgl-keep-screen').checked = state.keepScreenOn;
    };
    syncWakeUi();

    const toggleWake = () => {
      state.keepScreenOn = !state.keepScreenOn;
      try { localStorage.setItem(KEEP_SCREEN_KEY, state.keepScreenOn ? '1' : '0'); } catch { /* ignore */ }
      try { safeAndroidBridge()?.keepScreenOn?.(state.keepScreenOn); } catch { /* ignore */ }
      syncWakeUi();
      playSfx(state.keepScreenOn ? 'toggleOn' : 'toggleOff');
      haptic('toggle');
      showToast(state.keepScreenOn ? t('已开启常亮', 'Screen will stay on') : t('已关闭常亮', 'Screen timeout restored'), 'ok', { silentSfx: true });
    };
    $('btn-android-wake').addEventListener('click', toggleWake);
    $('tgl-keep-screen').addEventListener('change', toggleWake);

    const openHub = () => {
      haptic('click');
      try { safeAndroidBridge()?.openConnectionHub?.(); } catch { /* ignore */ }
    };
    $('btn-android-hub').addEventListener('click', openHub);
    $('btn-updates-open-hub').addEventListener('click', openHub);
    $('btn-sheet-open-hub').addEventListener('click', openHub);
  }

  // Bottom navigation
  for (const btn of document.querySelectorAll('.nav-dest')) {
    btn.addEventListener('click', () => setTab(btn.dataset.tab));
  }

  for (const page of ['basic', 'extra']) {
    $('btn-core-' + page).addEventListener('click', () => {
      for (const id of ['basic', 'extra']) {
        const active = id === page;
        $('core-' + id).hidden = !active;
        $('btn-core-' + id).classList.toggle('is-active', active);
        $('btn-core-' + id).setAttribute('aria-pressed', String(active));
      }
      haptic('click');
    });
  }

  // Real-time F1-F7 switches
  for (const k of TOGGLE_KEYS) {
    const input = $(`tgl-${k}`);
    if (!input) continue;
    input.addEventListener('change', () => {
      if (k === 'freeUpgrades') {
        const control = api.freeUpgradesControl;
        input.checked = control.on;
        if (control.available) api.setToggles({ freeUpgrades: control.next }).catch(() => {});
        return;
      }
      const snap = api.lastSnapshot;
      input.checked = !!snap?.toggles?.[k];
      if (!snap?.writeAllowed) return;
      haptic('toggle');
      api.togglePersonal(k, snap.worldRevision).catch(() => {});
    });
  }

  // QoL switches
  for (const k of QOL_KEYS) {
    const input = $(`qol-${k}`);
    if (!input) continue;
    input.addEventListener('change', () => {
      const next = input.checked;
      if (k === 'instagib' && next) {
        showToast(t('⚠ 一击必杀已开启（请仅在离线单人模式使用）', '⚠ Instagib enabled (solo offline only)'), 'info');
      }
      const tile = input.closest('.m3-toggle-tile');
      if (tile) tile.classList.toggle('is-on', next);
      playSfx(next ? 'toggleOn' : 'toggleOff');
      haptic('toggle');
      api.setQol({ [k]: next }).catch(() => {
        input.checked = !next;
        if (tile) tile.classList.toggle('is-on', !next);
      });
    });
  }

  const spEn = $('qol-speedMultEnabled');
  const spSl = $('slider-qol-speed');
  if (spEn && spSl) {
    spEn.addEventListener('change', () => {
      api.setQol({ speedMultEnabled: spEn.checked, speedMultiplier: Number(spSl.value) || 1.0 }).catch(() => {});
    });
    spSl.addEventListener('input', () => {
      $('val-qol-speed').textContent = `${Number(spSl.value).toFixed(2)}×`;
      clearTimeout(state.speedSliderTimer);
      state.speedSliderTimer = setTimeout(() => {
        api.setQol({ speedMultiplier: Number(spSl.value) || 1.0 }).catch(() => {});
      }, 180);
    });
  }

  const parrySl = $('slider-qol-parry');
  const parryIn = $('input-qol-parry');
  const commitMobileParry = (raw, debounceMs = 0) => {
    const parsed = Number(raw);
    const val = Number.isFinite(parsed) ? Math.min(3.0, Math.max(1.0, Math.round(parsed * 100) / 100)) : 1.0;
    const finalVal = val < 1.005 ? 1.0 : val;
    const fmt = finalVal.toFixed(2);
    if (parrySl && document.activeElement !== parrySl) parrySl.value = fmt;
    if (parryIn && document.activeElement !== parryIn) parryIn.value = fmt;
    if ($('val-qol-parry')) $('val-qol-parry').textContent = `${fmt}×`;
    clearTimeout(state.parrySliderTimer);
    if (debounceMs > 0) {
      state.parrySliderTimer = setTimeout(() => {
        mobilePostAction('/api/qol', { parryWindowMultiplier: finalVal }).catch(() => {});
      }, debounceMs);
    } else {
      mobilePostAction('/api/qol', { parryWindowMultiplier: finalVal }).catch(() => {});
    }
    return finalVal;
  };
  if (parrySl) {
    parrySl.addEventListener('input', () => {
      const val = Math.min(3.0, Math.max(1.0, Math.round((Number(parrySl.value) || 1.0) * 100) / 100));
      if (parryIn) parryIn.value = val.toFixed(2);
      if ($('val-qol-parry')) $('val-qol-parry').textContent = `${val.toFixed(2)}×`;
      commitMobileParry(val, 150);
    });
    parrySl.addEventListener('change', () => commitMobileParry(parrySl.value, 0));
  }
  if (parryIn) {
    parryIn.addEventListener('change', () => {
      const v = commitMobileParry(parryIn.value, 0);
      parryIn.value = v.toFixed(2);
      if (parrySl) parrySl.value = v.toFixed(2);
    });
  }

  // Finley & World actions
  $('btn-finley-restock').addEventListener('click', () => {
    playSfx('primary');
    haptic('success');
    notifyRequest(api.restockVendors(), t('已请求一键补货', 'Restock requested')).catch(() => {});
  });
  $('btn-restock-all-vendors').addEventListener('click', () => {
    playSfx('primary');
    haptic('success');
    notifyRequest(api.restockVendors(), t('已请求全部商人补货', 'Vendor restock requested')).catch(() => {});
  });
  $('btn-finley-teleport').addEventListener('click', () => {
    playSfx('primary');
    haptic('success');
    notifyRequest(api.teleportFinley(), t('正在传送至芬利…', 'Warping to Finley…')).catch(() => {});
  });
  $('btn-finley-relocate').addEventListener('click', () => {
    haptic('click');
    ensureWorldCatalogs().then(() => openFinleySpotsSheet());
  });
  $('btn-finley-offers-toggle').addEventListener('click', () => {
    state.finleyOffersExpanded = !state.finleyOffersExpanded;
    $('finley-offers-scroller').hidden = !state.finleyOffersExpanded;
    $('btn-finley-offers-toggle').setAttribute('aria-expanded', state.finleyOffersExpanded ? 'true' : 'false');
    $('btn-finley-offers-toggle').textContent = state.finleyOffersExpanded ? t('收起 ▴', 'Hide ▴') : t('展开 ▾', 'Show ▾');
  });

  // Time-of-Day & Clock Pause
  for (const btn of document.querySelectorAll('.tod-btn')) {
    btn.addEventListener('click', () => {
      playSfx('tap');
      haptic('click');
      api.setWorldTime({ preset: btn.dataset.tod }).catch(() => {});
    });
  }
  $('tgl-clock-pause').addEventListener('change', (e) => {
    playSfx(e.target.checked ? 'toggleOn' : 'toggleOff');
    haptic('toggle');
    api.setWorldTime({ paused: e.target.checked }).catch(() => {});
  });

  // Weather Presets
  for (const btn of document.querySelectorAll('.weather-btn')) {
    btn.addEventListener('click', () => {
      const preset = Number(btn.dataset.weather);
      if (!canSetWeatherPreset(api.lastSnapshot, preset)) return;
      playSfx('tap');
      haptic('click');
      api.setWorldWeather({ preset }).catch(() => {});
    });
  }

  // Danos, Pestilence Cleanse & Whispers Batch
  $('btn-danos-finish').addEventListener('click', () => {
    playSfx('primary');
    haptic('success');
    notifyRequest(api.finishDanos(), t('已请求完成达诺斯工程', 'Danos request submitted')).catch(() => {});
  });
  $('btn-cleanse-pestilence')?.addEventListener('click', () => {
    const btn = $('btn-cleanse-pestilence');
    if (!btn || btn.disabled) return;
    const rev = Number(btn.dataset.worldRev);
    if (!Number.isSafeInteger(rev) || rev !== api.lastSnapshot?.worldRevision) return;
    playSfx('primary');
    haptic('success');
    notifyRequest(
      api.cleansePestilence(rev),
      t('已请求消除灾地（仅消除灾地状态与词缀，已刷新怪物可能仍存在）', 'Cleanse requested (clears outbreak status & affixes; spawned enemies may remain)')
    ).catch(() => {});
  });
  $('btn-unlock-whispers').addEventListener('click', () => {
    playSfx('primary');
    haptic('success');
    notifyRequest(api.unlockAllWhispers(), t('已请求解锁全部低语', 'Unlocking all whispers…')).catch(() => {});
  });

  bindMapInteractions();

  // Level stepper & pills
  $('btn-lvl-minus').addEventListener('click', () => {
    const v = Math.max(1, clampInt($('input-level').value, 1, 60, 1) - 1);
    $('input-level').value = String(v);
    playSfx('tap'); haptic('click'); api.setLevel(v).catch(() => {});
  });
  $('btn-lvl-plus').addEventListener('click', () => {
    const v = Math.min(60, clampInt($('input-level').value, 1, 60, 1) + 1);
    $('input-level').value = String(v);
    playSfx('tap'); haptic('click'); api.setLevel(v).catch(() => {});
  });
  $('btn-lvl-apply').addEventListener('click', () => {
    const v = clampInt($('input-level').value, 1, 60, 1);
    $('input-level').value = String(v);
    playSfx('primary'); haptic('success'); api.setLevel(v).catch(() => {});
  });
  for (const b of document.querySelectorAll('[data-lvl-set]')) {
    b.addEventListener('click', () => {
      const v = clampInt(b.dataset.lvlSet, 1, 60, 1);
      $('input-level').value = String(v);
      playSfx(b.classList.contains('pill-gold') ? 'primary' : 'tap'); haptic('click');
      api.setLevel(v).catch(() => {});
    });
  }
  for (const b of document.querySelectorAll('[data-lvl-add]')) {
    b.addEventListener('click', () => {
      playSfx('tap'); haptic('click');
      api.addLevel(clampInt(b.dataset.lvlAdd, -60, 60, 1)).catch(() => {});
    });
  }

  // Cerim Core stepper & pills
  $('btn-cerim-minus').addEventListener('click', () => {
    const v = Math.max(0, clampInt($('input-cerim').value, 0, 99999, 0) - 1);
    $('input-cerim').value = String(v);
    playSfx('tap'); haptic('click'); api.setCerimCore(v).catch(() => {});
  });
  $('btn-cerim-plus').addEventListener('click', () => {
    const v = Math.min(99999, clampInt($('input-cerim').value, 0, 99999, 0) + 1);
    $('input-cerim').value = String(v);
    playSfx('tap'); haptic('click'); api.setCerimCore(v).catch(() => {});
  });
  $('btn-cerim-apply').addEventListener('click', () => {
    const v = clampInt($('input-cerim').value, 0, 99999, 0);
    $('input-cerim').value = String(v);
    playSfx('primary'); haptic('success'); api.setCerimCore(v).catch(() => {});
  });
  for (const b of document.querySelectorAll('[data-cerim-add]')) {
    b.addEventListener('click', () => {
      playSfx('tap'); haptic('click');
      api.addCerimCore(clampInt(b.dataset.cerimAdd, -99999, 99999, 1)).catch(() => {});
    });
  }
  for (const b of document.querySelectorAll('[data-cerim-set]')) {
    b.addEventListener('click', () => {
      const v = clampInt(b.dataset.cerimSet, 0, 99999, 0);
      $('input-cerim').value = String(v);
      playSfx('primary'); haptic('success'); api.setCerimCore(v).catch(() => {});
    });
  }
  $('btn-cerim-unlock-all')?.addEventListener('click', () => {
    playSfx('primary'); haptic('success');
    api.unlockAllCores().catch(() => {});
  });

  // Loadouts
  $('btn-loadouts-refresh')?.addEventListener('click', () => {
    playSfx('tap'); haptic('click');
    refreshLoadouts();
  });
  $('form-loadout-save')?.addEventListener('submit', (e) => {
    e.preventDefault();
    if (e.isComposing) return;
    handleMobileSaveLoadout('', '');
  });

  // Class batch actions
  $('btn-classes-add-all').addEventListener('click', () => { playSfx('primary'); haptic('success'); api.addAllClassesInsight(10000).catch(() => {}); });
  $('btn-classes-unlock-all').addEventListener('click', () => { playSfx('primary'); haptic('success'); api.unlockAllClasses().catch(() => {}); });

  // Currency actions
  $('btn-gold-10g').addEventListener('click', () => { playSfx('coin'); haptic('success'); api.addGoldCopper(10 * 10000).catch(() => {}); });
  $('btn-gold-100g').addEventListener('click', () => { playSfx('coin'); haptic('success'); api.addGoldCopper(100 * 10000).catch(() => {}); });
  $('btn-crucible-1k').addEventListener('click', () => {
    const cur = Number(api.lastSnapshot?.crucibleCurrency || 0);
    playSfx('coin'); haptic('success');
    api.setCrucible(Math.min(999999999, cur + 1000)).catch(() => {});
  });
  $('btn-toggle-currency-edit').addEventListener('click', () => {
    const ed = $('currency-editor');
    ed.hidden = !ed.hidden;
    if (!ed.hidden && api.lastSnapshot) {
      const { gold, silver, copper } = splitGold(api.lastSnapshot.gold || 0);
      $('input-cur-g').value = String(gold);
      $('input-cur-s').value = String(silver);
      $('input-cur-c').value = String(copper);
      $('input-cur-crucible').value = String(api.lastSnapshot.crucibleCurrency ?? 0);
    }
    playSfx('tap'); haptic('click');
  });
  $('btn-cur-gold-set').addEventListener('click', () => {
    playSfx('coin'); haptic('success');
    api.setGoldSplit(clampInt($('input-cur-g').value, 0, 99999, 0), clampInt($('input-cur-s').value, 0, 99, 0), clampInt($('input-cur-c').value, 0, 99, 0)).catch(() => {});
  });
  $('btn-cur-crucible-set').addEventListener('click', () => {
    playSfx('coin'); haptic('success');
    api.setCrucible(clampInt($('input-cur-crucible').value, 0, 999999999, 0)).catch(() => {});
  });

  // Presets & Forge
  $('btn-open-presets').addEventListener('click', () => { haptic('click'); openPresetsSheet(null); });
  $('btn-insp-open-forge').addEventListener('click', () => { if (state.inspItem) { haptic('click'); openPresetsSheet(state.inspItem); } });
  $('btn-preset-save-current').addEventListener('click', async () => {
    const bi = state.presetsTargetItem;
    if (!bi || !$('sheet-presets').open) return;
    const name = ($('input-preset-name').value || '').trim();
    if (!name) {
      showToast(t('请输入预设名称', 'Enter a preset name'), 'error');
      return;
    }
    const payload = {
      nameZh: name,
      nameEn: name,
      itemGuid: String(bi.itemGuid),
      itemLevel: clampInt(bi.level, 1, 40, 34),
      rarity: clampInt(bi.rarity, 0, 3, 2),
      potentialGemSlots: clampInt(bi.potentialGemSlots, 0, 4, 2),
      fusionLinks: clampInt(bi.fusionLinks, 0, 2, 0),
      affixes: Array.isArray(bi.affixes)
        ? bi.affixes.filter((a) => a && a.guid && String(a.guid) !== '0').map((a) => ({ guid: String(a.guid), level: clampInt(a.level, 1, 10, 10), exaltStacks: clampInt(a.exaltStacks, 0, 3, 0) }))
        : [],
    };
    try {
      await notifyRequest(api.savePreset(payload), t('已保存预设', 'Preset saved'));
      $('input-preset-name').value = '';
      const res = await api.getPresets();
      state.presets = Array.isArray(res?.presets) ? res.presets : [];
      renderPresetsList();
    } catch { /* toast shown */ }
  });
  $('btn-mob-preset-export')?.addEventListener('click', () => {
    const payload = { presets: state.forgePresets, legacyPresets: state.presets };
    const blob = new Blob([JSON.stringify(payload, null, 2)], { type: 'application/json' });
    const a = document.createElement('a');
    a.href = URL.createObjectURL(blob);
    a.download = 'nrfw_forge_presets.json';
    a.click();
    setTimeout(() => URL.revokeObjectURL(a.href), 1000);
  });
  $('btn-mob-preset-import')?.addEventListener('click', () => $('input-mob-preset-file')?.click());
  $('input-mob-preset-file')?.addEventListener('change', async (e) => {
    const file = e.target.files?.[0];
    if (!file) return;
    try {
      const parsed = JSON.parse(await file.text());
      const arr = Array.isArray(parsed) ? parsed : (Array.isArray(parsed?.presets) ? parsed.presets : [parsed]);
      await notifyRequest(api.importForgePresets(arr, true), t(`已导入 ${arr.length} 个工坊预设`, `Imported ${arr.length} forge preset(s)`));
      const fRes = await api.getForgePresets().catch(() => null);
      state.forgePresets = Array.isArray(fRes?.presets) ? fRes.presets : state.forgePresets;
      renderPresetsList();
    } catch {
      showToast(t('JSON 格式无效', 'Invalid JSON file'), 'error');
    }
    e.target.value = '';
  });

  // Inventory search, refresh, recipes, FAB
  let bagSearchTimer = null;
  $('input-bag-search').addEventListener('input', (e) => {
    clearTimeout(bagSearchTimer);
    bagSearchTimer = setTimeout(() => { state.bagSearch = e.target.value || ''; renderBag(api.lastSnapshot, true); }, 100);
  });
  $('btn-bag-refresh').addEventListener('click', () => {
    if (state.bagRefreshPending) return;
    state.bagRefreshPending = true;
    setRefreshBtnBusy('btn-bag-refresh', true);
    playSfx('tap');
    haptic('click');
    const clearBusy = () => {
      clearTimeout(state.bagRefreshTimer);
      state.bagRefreshTimer = null;
      state.bagRefreshPending = false;
      setRefreshBtnBusy('btn-bag-refresh', false);
    };
    state.bagRefreshTimer = setTimeout(clearBusy, 900);
    api.refreshBag().catch(() => clearBusy());
  });
  $('btn-unlock-recipes').addEventListener('click', () => { playSfx('primary'); haptic('success'); api.unlockAllRecipes().catch(() => {}); });
  $('btn-fab-spawn').addEventListener('click', () => { playSfx('primary'); haptic('click'); openSpawner('give', { silentSheet: true }); });

  // Shortcuts & 2D Radar Compass
  $('btn-sc-mode-list').addEventListener('click', () => setShortcutsMode('list'));
  $('btn-world-sub-finley')?.addEventListener('click', () => setTab('finley'));
  $('btn-world-sub-shortcuts')?.addEventListener('click', () => setTab('shortcuts'));
  $('btn-world-sub-finley-sc')?.addEventListener('click', () => setTab('finley'));
  $('btn-world-sub-shortcuts-sc')?.addEventListener('click', () => setTab('shortcuts'));
  $('btn-sc-mode-radar').addEventListener('click', () => setShortcutsMode('radar'));
  $('btn-sc-mode-finley').addEventListener('click', () => setShortcutsMode('finley'));
  $('btn-map-markers').addEventListener('click', () => {
    state.showMarkers = !state.showMarkers;
    setShortcutsMode('radar');
  });
  const mapToggleBtn = $('btn-radar-map-toggle');
  if (mapToggleBtn) {
    const syncMapToggleUi = () => {
      mapToggleBtn.classList.toggle('is-selected', state.radarShowMap);
      mapToggleBtn.setAttribute('aria-pressed', state.radarShowMap ? 'true' : 'false');
    };
    syncMapToggleUi();
    mapToggleBtn.addEventListener('click', () => {
      state.radarShowMap = !state.radarShowMap;
      try { localStorage.setItem('nrfw_radar_map', state.radarShowMap ? '1' : '0'); } catch {}
      syncMapToggleUi();
      playSfx('tap');
      haptic('click');
      if (state.radarShowMap) {
        ensureWorldCatalogs();
        preloadMapImages();
      }
      drawRadarCompass();
    });
  }
  for (const pill of document.querySelectorAll('.range-pill')) {
    pill.addEventListener('click', () => {
      state.radarRange = Number(pill.dataset.radarRange) || 60;
      for (const n of document.querySelectorAll('.range-pill')) n.classList.toggle('is-selected', n === pill);
      drawRadarCompass();
    });
  }
  const radarCanvas = $('radar-compass-canvas');
  if (radarCanvas) {
    radarCanvas.addEventListener('click', (e) => {
      const rect = radarCanvas.getBoundingClientRect();
      const cx = rect.width / 2;
      const cy = rect.height / 2;
      const R = cx - 4;
      const tx = e.clientX - rect.left;
      const ty = e.clientY - rect.top;
      const snap = api.lastSnapshot || {};
      const range = Math.max(5, Number(state.radarRange) || 50);
      const pxPerMeter = R / range;
      const hero = getHeroPose(snap);
      const rimRadius = Math.max(12, R - 14);
      let best = null;
      let bestD = 28;
      for (const sc of getFilteredShortcuts(snap)) {
        const rel = getShortcutRelative(sc, hero);
        const dist = Math.hypot(rel.dx, rel.dz);
        let bx = cx + rel.dx * pxPerMeter;
        let by = cy - rel.dz * pxPerMeter;
        if (dist > range && dist > 0.001) {
          bx = cx + (rel.dx / dist) * rimRadius;
          by = cy - (rel.dz / dist) * rimRadius;
        }
        const d = Math.hypot(tx - bx, ty - by);
        if (d < bestD) { bestD = d; best = sc; }
      }
      if (best) {
        state.radarSelectedKey = shortcutKey(best);
        haptic('click');
        renderRadarTargetCard(snap);
        drawRadarCompass();
        for (const [k, entry] of state.scCardNodes) {
          entry.card.classList.toggle('is-selected', k === state.radarSelectedKey);
        }
      }
    });
  }
  $('btn-radar-target-clear')?.addEventListener('click', () => {
    state.radarSelectedKey = '';
    playSfx('tap');
    haptic('click');
    renderRadarTargetCard(api.lastSnapshot || {});
    drawRadarCompass();
    for (const entry of state.scCardNodes.values()) entry.card.classList.remove('is-selected');
  });
  $('btn-radar-target-open').addEventListener('click', () => {
    const snap = api.lastSnapshot || {};
    const target = getFilteredShortcuts(snap).find((sc) => shortcutKey(sc) === state.radarSelectedKey);
    if (target && canUseShortcut(snap, target, 'open')) {
      playSfx('primary'); haptic('success');
      api.triggerShortcut(target, 'open').catch(() => {});
    }
  });
  $('btn-radar-target-close').addEventListener('click', () => {
    const snap = api.lastSnapshot || {};
    const target = getFilteredShortcuts(snap).find((sc) => shortcutKey(sc) === state.radarSelectedKey);
    if (target && canUseShortcut(snap, target, 'close')) {
      playSfx('primary'); haptic('success');
      api.triggerShortcut(target, 'close').catch(() => {});
    }
  });

  // Delegated click handler: buttons trigger Open/Close; card body selects on radar
  $('shortcut-list').addEventListener('click', (e) => {
    const card = e.target && e.target.closest ? e.target.closest('.sc-card') : null;
    if (!card || !card.dataset) return;
    const key = card.dataset.scKey || '';
    const btn = e.target && e.target.closest ? e.target.closest('button.sc-trigger-btn') : null;
    if (!btn) {
      state.radarSelectedKey = key;
      playSfx('tap');
      haptic('click');
      renderRadarTargetCard(api.lastSnapshot || {});
      drawRadarCompass();
      for (const [k, entry] of state.scCardNodes) {
        entry.card.classList.toggle('is-selected', k === key);
      }
      return;
    }
    if (btn.disabled) return;
    const action = btn.dataset.action === 'close' ? 'close' : 'open';
    const sc = key ? state.scByKey.get(key) : null;
    if (!sc || !canUseShortcut(api.lastSnapshot, sc, action)) return;
    playSfx('primary');
    haptic('success');
    api.triggerShortcut(sc, action).catch(() => {});
  });

  let scSearchTimer = null;
  $('input-sc-search').addEventListener('input', (e) => {
    clearTimeout(scSearchTimer);
    scSearchTimer = setTimeout(() => { state.scSearch = e.target.value || ''; renderShortcuts(api.lastSnapshot, true); }, 100);
  });
  $('btn-sc-refresh').addEventListener('click', () => {
    if (state.scRefreshPending || api.lastSnapshot?.shortcutsRefreshing) return;
    state.scRefreshPending = true;
    state.scRefreshStartedAt = Date.now();
    state.scRefreshStartScanSeq = Number(api.lastSnapshot?.shortcutsScanSeq ?? -1);
    setRefreshBtnBusy('btn-sc-refresh', true);
    clearTimeout(state.scRefreshTimer);
    state.scRefreshTimer = setTimeout(finishShortcutRefreshFeedback, 1100);
    playSfx('tap');
    haptic('click');
    api.refreshShortcuts().catch(() => {
      finishShortcutRefreshFeedback();
    });
  });
  $('btn-trigger-nearest').addEventListener('click', () => {
    const candidates = getFilteredShortcuts(api.lastSnapshot).filter((sc) => !sc.isOpen && canUseShortcut(api.lastSnapshot, sc, 'open'));
    if (!candidates.length) { showToast(t('附近没有未开启的捷径', 'No closed shortcuts nearby'), 'error'); return; }
    candidates.sort((a, b) => (Number(a.distance) || 0) - (Number(b.distance) || 0));
    playSfx('primary'); haptic('success');
    api.triggerShortcut(candidates[0]).catch(() => {});
  });

  // Updates tab
  $('btn-open-conn-sheet').addEventListener('click', () => {
    haptic('click');
    $('input-sheet-pin').value = api.getPin();
    $('input-sheet-host').value = api.apiBase;
    openSheet('sheet-connection');
  });
  $('btn-export-diag-log')?.addEventListener('click', async () => {
    const btn = $('btn-export-diag-log');
    if (btn) btn.disabled = true;
    playSfx('primary'); haptic('click');
    const copyDiagText = async (txt) => {
      if (navigator.clipboard && typeof navigator.clipboard.writeText === 'function') {
        try {
          await navigator.clipboard.writeText(txt);
          return true;
        } catch {
          // fallback for insecure http:// LAN contexts or restricted WebView
        }
      }
      try {
        const ta = document.createElement('textarea');
        ta.value = txt;
        ta.setAttribute('readonly', '');
        ta.style.position = 'fixed';
        ta.style.top = '-9999px';
        ta.style.left = '-9999px';
        document.body.appendChild(ta);
        ta.select();
        ta.setSelectionRange(0, txt.length);
        const ok = document.execCommand('copy');
        ta.remove();
        return ok;
      } catch {
        return false;
      }
    };
    try {
      const { text, filename } = await api.fetchDiagnosticsLog();
      const canDownload = !isAndroidApp()
        && typeof URL !== 'undefined'
        && typeof URL.createObjectURL === 'function'
        && typeof HTMLAnchorElement !== 'undefined'
        && 'download' in HTMLAnchorElement.prototype;
      if (canDownload) {
        try {
          const blob = new Blob(['\uFEFF', text], { type: 'text/plain;charset=utf-8' });
          const url = URL.createObjectURL(blob);
          try {
            const a = document.createElement('a');
            a.href = url;
            a.download = filename;
            a.style.display = 'none';
            document.body.appendChild(a);
            a.click();
            a.remove();
          } finally {
            setTimeout(() => URL.revokeObjectURL(url), 1000);
          }
          haptic('success');
          showToast(t(...exportLogOk), 'ok');
          return;
        } catch {
          // fall through to clipboard / share
        }
      }
      if (await copyDiagText(text)) {
        haptic('success');
        showToast(t(...exportLogCopied), 'ok');
        return;
      }
      if (typeof navigator.share === 'function') {
        try {
          const file = typeof File === 'function'
            ? new File(['\uFEFF', text], filename, { type: 'text/plain;charset=utf-8' })
            : null;
          if (file && typeof navigator.canShare === 'function' && navigator.canShare({ files: [file] })) {
            await navigator.share({ title: filename, files: [file] });
          } else {
            await navigator.share({ title: filename, text });
          }
          haptic('success');
          showToast(t(...exportLogOk), 'ok');
          return;
        } catch (shareErr) {
          if (shareErr?.name === 'AbortError') return;
        }
      }
      showToast(t(...exportLogFail), 'error');
    } catch (err) {
      if (!err?.authRequired) {
        showToast(err?.message ? `${t(...exportLogFail)}: ${err.message}` : t(...exportLogFail), 'error');
      }
    } finally {
      if (btn) btn.disabled = false;
    }
  });
  $('btn-check-updates').addEventListener('click', async () => {
    playSfx('primary'); haptic('click');
    try {
      await api.checkUpdates('all');
      showToast(t('已请求检查更新', 'Update check requested'), 'ok');
      ensureMobUpdaterPolling(true);
      setTimeout(refreshUpdaterStatus, 600);
    } catch { /* toast shown */ }
  });
  for (const btn of document.querySelectorAll('[data-mob-upd-source]')) {
    btn.addEventListener('click', async () => {
      playSfx('tap'); haptic('click');
      try {
        const res = await api.setUpdateSource(btn.dataset.mobUpdSource);
        if (res) { state.updaterStatus = res; renderUpdaterInfo(); }
        showToast(t('已记住渠道偏好', 'Source preference saved'), 'ok');
      } catch { /* ignore */ }
    });
  }
  $('btn-mob-apply-trainer')?.addEventListener('click', async () => {
    const u = state.updaterStatus || {};
    const tr = u.trainer || {};
    if (u.effectiveRoute === 'quark' || !tr.directDownloadReady) {
      window.open(tr.externalUrl || QUARK_TRAINER_URL, '_blank', 'noopener,noreferrer');
      return;
    }
    try { await api.applyTrainerUpdate(); ensureMobUpdaterPolling(true); setTimeout(refreshUpdaterStatus, 350); } catch { /* ignore */ }
  });
  $('btn-mob-apply-zh')?.addEventListener('click', async () => {
    const u = state.updaterStatus || {};
    const zh = u.zhPatch || {};
    if (u.effectiveRoute === 'quark' || !zh.directDownloadReady) {
      window.open(zh.externalUrl || QUARK_ZH_URL, '_blank', 'noopener,noreferrer');
      return;
    }
    const dlg = $('mob-dll-dialog');
    if (zh.zhUpdateKind !== 1 && u.gameRunning && dlg) {
      dlg.showModal();
      renderUpdaterInfo();
      ensureMobUpdaterPolling(true);
      return;
    }
    try { await api.applyZhUpdate(true); ensureMobUpdaterPolling(true); setTimeout(refreshUpdaterStatus, 350); } catch { /* ignore */ }
  });
  $('btn-mob-dll-cancel')?.addEventListener('click', () => {
    api.cancelZhUpdate().catch(() => {});
    $('mob-dll-dialog')?.close('cancel');
  });
  $('btn-mob-dll-continue')?.addEventListener('click', async () => {
    const u = state.updaterStatus || {};
    const zh = u.zhPatch || {};
    if (zh.phase === 2 && !zh.updateAvailable) { $('mob-dll-dialog')?.close('done'); return; }
    if (!u.gameRunning) {
      try { await api.applyZhUpdate(false); ensureMobUpdaterPolling(true); setTimeout(refreshUpdaterStatus, 300); } catch { /* ignore */ }
    }
  });
  $('mob-dll-dialog')?.addEventListener('close', () => { const d = $('mob-dll-dialog'); if (d) d.returnValue = ''; });
  if (!('closedBy' in HTMLDialogElement.prototype)) {
    const dlg = $('mob-dll-dialog');
    if (dlg) {
      const outside = (e) => {
        const r = dlg.getBoundingClientRect();
        return e.clientX < r.left || e.clientX > r.right || e.clientY < r.top || e.clientY > r.bottom;
      };
      let downOut = false;
      dlg.addEventListener('pointerdown', (e) => { downOut = outside(e); });
      dlg.addEventListener('pointerup', (e) => {
        if (downOut && outside(e) && dlg.getAttribute('closedby') === 'any') dlg.close('backdrop');
      });
    }
  }
  $('btn-hot-reload-zh').addEventListener('click', () => { playSfx('primary'); haptic('success'); api.hotReloadZhPatch().catch(() => {}); });

  // Sheet close buttons
  $('btn-close-sheet-item').addEventListener('click', () => closeSheet('sheet-item'));
  $('btn-close-sheet-spawner').addEventListener('click', () => closeSheet('sheet-spawner'));
  $('btn-close-sheet-affix').addEventListener('click', () => closeSheet('sheet-affix'));
  $('btn-close-sheet-conn').addEventListener('click', () => closeSheet('sheet-connection'));
  $('btn-close-sheet-presets').addEventListener('click', () => closeSheet('sheet-presets'));
  $('btn-close-sheet-map-pin').addEventListener('click', () => closeSheet('sheet-map-pin'));
  $('btn-close-sheet-finley-spots').addEventListener('click', () => closeSheet('sheet-finley-spots'));

  // Item Inspector actions (Gear Forge 2.0 Parity)
  $('chk-mob-free-mode')?.addEventListener('change', (e) => {
    state.freeMode = Boolean(e.target.checked);
    if (state.inspItem) openItemInspector(state.inspItem);
  });
  $('btn-insp-cnt-minus').addEventListener('click', () => { $('input-insp-count').value = String(Math.max(1, clampInt($('input-insp-count').value, 1, 9999, 1) - 1)); });
  $('btn-insp-cnt-plus').addEventListener('click', () => { $('input-insp-count').value = String(Math.min(9999, clampInt($('input-insp-count').value, 1, 9999, 1) + 1)); });
  $('btn-insp-seed-reroll')?.addEventListener('click', () => {
    const next = Math.floor(Math.random() * 2147483647);
    if ($('input-insp-seed')) $('input-insp-seed').value = String(next);
    haptic('click');
  });
  $('mob-lvl-tier-chips')?.addEventListener('click', (e) => {
    const btn = e.target.closest('button[data-lvl]');
    if (!btn || !$('input-insp-level')) return;
    const maxLv = state.freeMode ? 40 : 34;
    $('input-insp-level').value = String(clampInt(btn.dataset.lvl, 1, maxLv, 34));
    haptic('click');
  });
  $('btn-insp-save-adv')?.addEventListener('click', () => {
    const bi = state.inspItem;
    if (!bi) return;
    const maxLv = state.freeMode ? 40 : 34;
    playSfx('primary'); haptic('success');
    notifyRequest(api.editItemStats({
      ...itemTarget(bi),
      freeMode: Boolean(state.freeMode),
      setCreationLevel: true,
      creationLevel: clampInt($('input-insp-clvl')?.value, 1, maxLv, bi.level || 1),
      setSeed: true,
      seed: Math.trunc(Number($('input-insp-seed')?.value) || 0),
      setDurability: true,
      durability: clampInt($('input-insp-dur')?.value, 0, 100000, 100),
    }), t('已应用高级底材属性', 'Applied advanced base fields')).catch(() => {});
  });
  $('btn-insp-save-stats').addEventListener('click', () => {
    const bi = state.inspItem;
    if (!bi) return;
    const meta = api.itemsByGuid.get(String(bi.itemGuid || '0'));
    const cap = itemCapabilities(meta, bi);
    const free = Boolean(state.freeMode);
    const maxLv = free ? 40 : 34;
    const req = { ...itemTarget(bi), ...(free ? { freeMode: true } : {}) };
    if (cap.stackable) {
      req.setCount = true;
      req.count = clampInt($('input-insp-count').value, 1, 9999, 1);
    }
    if (cap.stats) {
      req.setLevel = true;
      req.level = clampInt($('input-insp-level').value, 1, maxLv, 1);
    }
    if (free ? (cap.simEnchantable || cap.canHaveGems) : cap.canSetRarity) {
      req.setRarity = true;
      req.rarity = clampInt($('select-insp-rarity').value, 0, free ? 3 : (cap.maxRarity >= 0 ? cap.maxRarity : 3), 0);
    }
    playSfx('primary');
    haptic('success');
    api.editItemStats(req).catch(() => {});
  });
  $('btn-insp-repair').addEventListener('click', () => {
    const bi = state.inspItem;
    if (!bi) return;
    playSfx('primary');
    haptic('success');
    api.editItemStats({ ...itemTarget(bi), repairDurability: true }).catch(() => {});
  });
  $('btn-insp-transform').addEventListener('click', () => { if (state.inspItem) { haptic('click'); openSpawner('transform'); } });
  $('btn-insp-save-pot').addEventListener('click', () => {
    const bi = state.inspItem;
    if (!bi) return;
    const meta = api.itemsByGuid.get(String(bi.itemGuid || '0'));
    const cap = itemCapabilities(meta, bi);
    const free = Boolean(state.freeMode);
    const isUnique = Boolean(meta?.isUnique);
    const req = { ...itemTarget(bi), ...(free ? { freeMode: true } : {}) };
    if (cap.potential && !isUnique) {
      req.setPotentialGemSlots = true; req.potentialGemSlots = clampInt($('input-pot-sockets').value, 0, 4, 0);
      req.setStoredPotential = true; req.storedPotential = clampInt($('input-pot-stored').value, 0, 999, 0);
      if (free || (cap.links && bi.rarity === 0)) { req.setFusionLinks = true; req.fusionLinks = clampInt($('input-pot-links').value, 0, 2, 0); }
    } else if (cap.sockets || cap.canHaveGems) {
      req.setExtraGemSlots = true; req.extraGemSlots = clampInt($('input-pot-extra').value, 0, 3, 0);
    }
    playSfx('primary'); haptic('success');
    api.editItemStats(req).catch(() => {});
  });
  $('btn-affix-max-all').addEventListener('click', () => {
    for (const s of state.inspAffixesDraft) { s.level = 10; s.exaltStacks = 3; }
    playSfx('tap'); haptic('click'); renderInspectorAffixes();
  });
  $('btn-affix-add').addEventListener('click', () => {
    if (state.inspAffixesDraft.length >= MAX_AFFIXES) { showToast(t('最多支持 6 条词缀', 'Maximum 6 affixes'), 'error'); return; }
    openAffixPicker({ kind: 'add' });
  });
  $('btn-insp-save-affixes').addEventListener('click', () => {
    if (!state.inspItem) return;
    const cap = itemCapabilities(api.itemsByGuid.get(String(state.inspItem.itemGuid)), state.inspItem);
    if (cap.tool && !cap.enchantable) return;
    playSfx('primary'); haptic('success');
    api.editItemAffixes({
      ...itemTarget(state.inspItem),
      ...(state.freeMode ? { freeMode: true } : {}),
      autoUpgradeRarity: true,
      ...(!cap.tool && { setFacet: true, facet: state.inspFacetDraft }),
      affixes: state.inspAffixesDraft,
    }).catch(() => {});
  });

  // Mobile Gems & Runes actions (persist-safe Clear T10 + 3★ maximize)
  $('input-mob-gem-search')?.addEventListener('input', (e) => { state.mobGemSearch = e.target.value || ''; renderInspectorGems(); });
  $('btn-mob-gems-max')?.addEventListener('click', () => {
    const bi = state.inspItem;
    const itemMeta = bi ? api.itemsByGuid.get(String(bi.itemGuid || '0')) : null;
    for (const g of state.inspGemsDraft) {
      const cur = state.forgeRules?.gems?.[g.gemGuid];
      if (cur?.clearGuid && state.forgeRules?.gems?.[cur.clearGuid]) {
        const oldDef = mobResolveGemEnchGuid(cur, itemMeta);
        const isCustom = g.enchGuid && g.enchGuid !== '0' && oldDef !== '0' && g.enchGuid !== oldDef;
        const clr = state.forgeRules.gems[cur.clearGuid];
        g.gemGuid = String(clr.guid);
        g.level = mobGemNativeLevel(clr);
        if (!isCustom) g.enchGuid = mobResolveGemEnchGuid(clr, itemMeta);
      }
      g.exaltStacks = 3;
    }
    renderInspectorGems();
  });
  $('btn-mob-gems-clear')?.addEventListener('click', () => { state.inspGemsDraft = []; renderInspectorGems(); });
  $('btn-insp-save-gems')?.addEventListener('click', () => {
    if (!state.inspItem) return;
    playSfx('primary'); haptic('success');
    notifyRequest(api.editItemGems({
      ...itemTarget(state.inspItem),
      freeMode: Boolean(state.freeMode),
      gems: state.inspGemsDraft,
    }), t('已提交宝石镶嵌改动', 'Gem socketing submitted')).catch(() => {});
  });
  $('input-mob-rune-search')?.addEventListener('input', (e) => { state.mobRuneSearch = e.target.value || ''; renderInspectorRunes(); });
  $('btn-mob-runes-unlock')?.addEventListener('click', () => { for (const r of state.inspRunesDraft) r.unlocked = true; renderInspectorRunes(); });
  $('btn-mob-runes-clear')?.addEventListener('click', () => { for (const r of state.inspRunesDraft) r.runeGuid = '0'; renderInspectorRunes(); });
  $('btn-insp-save-runes')?.addEventListener('click', () => {
    if (!state.inspItem) return;
    playSfx('primary'); haptic('success');
    notifyRequest(api.editItemRunes({
      ...itemTarget(state.inspItem),
      freeMode: Boolean(state.freeMode),
      runes: state.inspRunesDraft,
    }), t('已提交符文改动', 'Rune edit submitted')).catch(() => {});
  });

  // Spawner & Affix search (#35 WeaponClass / CharClass filters)
  let spawnerTimer = null;
  $('input-spawner-search').addEventListener('input', (e) => {
    clearTimeout(spawnerTimer);
    spawnerTimer = setTimeout(() => { state.spawnerSearch = e.target.value || ''; state.spawnerPage = 1; renderSpawnerResults(); }, 100);
  });
  $('select-spawner-weapon-class')?.addEventListener('change', (e) => { state.spawnerWeaponClass = Number(e.target.value); state.spawnerPage = 1; renderSpawnerResults(); });
  $('select-spawner-char-class')?.addEventListener('change', (e) => { state.spawnerCharClass = Number(e.target.value); state.spawnerPage = 1; renderSpawnerResults(); });
  $('btn-spawn-give').addEventListener('click', () => {
    const meta = api.itemsByGuid.get(state.spawnerSelectedGuid);
    if (!meta) return;
    const lvl = clampInt($('input-spawn-lvl').value, 0, 40, 0);
    const rar = clampInt($('select-spawn-rar').value, -1, 3, -1);
    playSfx('primary'); haptic('success');
    api.giveItem({
      itemGuid: String(meta.guid), category: Number(meta.cat), count: clampInt($('input-spawn-qty').value, 1, 9999, 1),
      overrideLevel: lvl > 0, level: lvl > 0 ? lvl : 1, overrideRarity: rar >= 0, rarity: rar >= 0 ? rar : 0,
    }).then(() => closeSheet('sheet-spawner')).catch(() => {});
  });
  $('btn-spawn-transform').addEventListener('click', () => {
    const bi = state.inspItem;
    const meta = api.itemsByGuid.get(state.spawnerSelectedGuid);
    if (!bi || !meta) return;
    const curMeta = api.itemsByGuid.get(String(bi.itemGuid || '0'));
    if (bi.equipped && Number(curMeta?.cat ?? 15) <= 1) {
      showToast(t('不可替换当前已装备武器，请先卸下至背包 (#23)', 'Unequip weapon before replacing template (#23)'), 'error');
      return;
    }
    const lvl = clampInt($('input-spawn-lvl').value, 0, 40, 0);
    const rar = clampInt($('select-spawn-rar').value, -1, 3, -1);
    playSfx('primary'); haptic('success');
    api.transformItem({
      ...itemTarget(bi),
      ...(state.freeMode ? { freeMode: true } : {}),
      ...($('chk-spawn-clear-runes') && !$('chk-spawn-clear-runes').checked ? { clearIncompatibleRunes: false } : {}),
      targetGuid: String(meta.guid),
      currentCategory: curMeta ? Number(curMeta.cat) : 15,
      targetCategory: Number(meta.cat),
      level: lvl,
      rarity: rar >= 0 ? rar : 255,
      count: clampInt($('input-spawn-qty').value, 0, 9999, 0),
      resetAffixes: false,
    }).then(() => {
      closeSheet('sheet-spawner');
      closeSheet('sheet-item');
    }).catch(() => {});
  });
  let affixTimer = null;
  $('input-affix-search').addEventListener('input', (e) => {
    clearTimeout(affixTimer);
    affixTimer = setTimeout(() => { state.affixSearch = e.target.value || ''; state.affixPage = 1; renderAffixResults(); }, 100);
  });

  // Version mismatch blocking dialog wiring
  const verDlg = $('dlg-version-mismatch');
  verDlg?.addEventListener('cancel', (e) => {
    if (state.versionMismatch) e.preventDefault();
  });
  verDlg?.addEventListener('close', () => {
    if (state.versionMismatch && !state.switchingHostFromMismatch) {
      queueMicrotask(() => {
        if (state.versionMismatch && !state.switchingHostFromMismatch && !verDlg.open) {
          verDlg.showModal();
        }
      });
    }
  });
  $('btn-ver-recheck')?.addEventListener('click', async () => {
    const btn = $('btn-ver-recheck');
    if (btn) btn.disabled = true;
    try {
      api.clearVersionMismatch();
      const ok = await bootstrapConnection();
      if (ok) {
        showToast(t('版本校验通过，已连接修改器', 'Version verified and connected'), 'ok');
      } else if (!state.versionMismatch) {
        showToast(t('暂未检测到修改器，请确认电脑端已开启', 'Trainer not reachable yet. Make sure PC trainer is running.'), 'error');
      } else {
        showToast(t('版本仍不匹配，请先升级较旧一方', 'Versions still do not match. Upgrade the outdated side first.'), 'error');
      }
    } finally {
      if (btn) btn.disabled = false;
    }
  });
  $('btn-ver-reload')?.addEventListener('click', () => {
    window.location.reload();
  });
  $('btn-ver-back-hub')?.addEventListener('click', () => {
    safeAndroidBridge()?.openConnectionHub?.();
  });
  $('btn-ver-switch-host')?.addEventListener('click', () => {
    state.switchingHostFromMismatch = true;
    if (verDlg?.open) verDlg.close();
    $('input-sheet-pin').value = api.getPin();
    $('input-sheet-host').value = api.apiBase;
    openSheet('sheet-connection');
  });
  $('sheet-connection')?.addEventListener('close', () => {
    if (state.switchingHostFromMismatch && state.versionMismatch) {
      state.switchingHostFromMismatch = false;
      queueMicrotask(() => {
        if (state.versionMismatch && verDlg && !verDlg.open) verDlg.showModal();
      });
    }
  });

  // Connection sheet actions
  $('btn-sheet-conn-save').addEventListener('click', async () => {
    api.setPin(($('input-sheet-pin').value || '').trim());
    if (!state.android) {
      const nextHost = ($('input-sheet-host').value || '').trim();
      if (nextHost && /^https?:\/\//i.test(nextHost)) {
        try { localStorage.setItem(HOST_STORAGE_KEY, nextHost); } catch { /* ignore */ }
        api.setApiBase(nextHost);
        initSprites(api.apiBase, api.assetBase || api.apiBase);
        applyStaticSprites();
      }
    }
    state.switchingHostFromMismatch = false;
    api.clearVersionMismatch();
    playSfx('primary'); haptic('success');
    closeSheet('sheet-connection');
    api.disconnect();
    await bootstrapConnection();
  });
  $('btn-sheet-conn-clear-pin').addEventListener('click', () => {
    api.clearPin();
    $('input-sheet-pin').value = '';
    haptic('click');
    showToast(t('已清除 PIN', 'PIN cleared'));
  });

  // API listeners
  api.on('status', () => {
    if (!api.lastSnapshot && (state.lastShortcutView || state.activeTab === 'shortcuts')) {
      updatePoseTarget(null);
      renderShortcuts(null, true);
    }
    updateStatusPill();
    renderConnectionInfo();
    renderUpgradeControl();
  });
  api.on('pose', (pose) => {
    updatePoseTarget(pose);
    if (state.activeTab === 'finley' && (PREFERS_REDUCED_MOTION || !state.mapRafId)) {
      if (state.poseTarget.valid) {
        state.poseSmooth.valid = true;
        state.poseSmooth.x = state.poseTarget.x;
        state.poseSmooth.y = state.poseTarget.y;
        state.poseSmooth.z = state.poseTarget.z;
        if (state.poseTarget.hasYaw) {
          state.poseSmooth.yaw = state.poseTarget.yaw;
          state.poseSmooth.hasYaw = true;
        }
      }
      stepMapFollow(1);
      drawWorldMap();
    }
  });
  api.on('vitals', (snap) => {
    updatePoseTarget(snap);
    renderVitals(snap);
    renderFinleyWorld(snap, false);
    if (state.activeTab === 'shortcuts') {
      renderShortcuts(snap, false);
    } else {
      syncShortcutRefreshButton(snap);
    }
  });
  api.on('snapshot', (snap) => {
    updatePoseTarget(snap);
    if (snap.worldRevision !== state.worldRevision) {
      state.worldRevision = snap.worldRevision;
      state.finderSpot = -1;
      state.mapViewOverride = null;
      renderFinderSpots();
      $('lbl-fab-spawn').textContent = snap.writeAllowed ? t('刷装备', 'Spawn') : t('物品图鉴', 'Item catalog');
      $('btn-fab-spawn').setAttribute('aria-label', $('lbl-fab-spawn').textContent);
      state.lastBagRevRendered = -1;
      state.lastShortcutView = null;
      clearTimeout(state.speedSliderTimer);
      clearTimeout(state.parrySliderTimer);
      rateControls.cancel();
      state.presetsTargetItem = null;
      for (const id of ['sheet-affix', 'sheet-spawner', 'sheet-item', 'sheet-presets', 'sheet-map-pin', 'sheet-finley-spots']) closeSheet(id);
      state.selectedBagRef = state.inspItem = state.affixTarget = null;
      state.inspAffixesDraft = [];
      state.inspFacetDraft = { guid: '0', level: 1, exaltStacks: 0 };
      state.spawnerSelectedGuid = '';
      $('currency-editor').hidden = true;
      $('input-level').blur();
      $('input-cerim').blur();
      if (snap.inWorld && !snap.writeAllowed && snap.statusMessage) showToast(snap.statusMessage);
      for (const control of document.querySelectorAll([
        '[id^="btn-lvl-"]', '[data-lvl-add]', '[data-lvl-set]', '[id^="btn-cerim-"]',
        '[data-cerim-add]', '[data-cerim-set]', '#btn-classes-add-all', '#btn-classes-unlock-all',
        '#btn-gold-10g', '#btn-gold-100g', '#btn-crucible-1k', '#btn-toggle-currency-edit',
        '#btn-cur-gold-set', '#btn-cur-crucible-set', '#btn-unlock-recipes',
        '#btn-insp-save-stats', '#btn-insp-save-adv', '#btn-insp-repair', '#btn-insp-transform',
        '#btn-insp-save-pot', '#btn-insp-save-affixes', '#btn-insp-save-gems', '#btn-insp-save-runes',
      ].join(','))) control.disabled = !snap.writeAllowed;
      $('btn-trigger-nearest').disabled = !snap.realmWriteAllowed;
    }
    renderVitals(snap);
    renderFinleyWorld(snap, false);
    // On disconnect there is no lastSnapshot to refresh from when this tab reopens.
    if (state.activeTab !== 'finley') renderWeatherControls(snap);
    renderClasses(snap);
    renderBag(snap, false);
    renderShortcuts(snap, false);
    renderCapabilitiesGrid();
    if (state.presetsTargetItem && Array.isArray(snap.bagItems)) {
      const target = state.presetsTargetItem;
      const current = snap.bagItems.find(b => b.refIndex === target.refIndex &&
        b.refVersion === target.refVersion && b.itemGuid === target.itemGuid);
      if (!current || (state.bagFilterId === 1 && current.equipped)) {
        state.presetsTargetItem = null;
        closeSheet('sheet-presets');
      }
    }
    if (state.inspItem && $('sheet-item').open && Array.isArray(snap.bagItems)) {
      const updated = snap.bagItems.find(
        (b) => b.refIndex === state.inspItem.refIndex && b.refVersion === state.inspItem.refVersion &&
          !(state.bagFilterId === 1 && b.equipped)
      );
      if (updated && updated.itemGuid !== state.inspItem.itemGuid) {
        for (const id of ['sheet-affix', 'sheet-spawner']) closeSheet(id);
        state.affixTarget = null;
        openItemInspector(updated);
      } else if (updated && !snap.writeAllowed && updated !== state.inspItem) openItemInspector(updated);
      else if (updated) state.inspItem = updated;
      else {
        state.selectedBagRef = state.inspItem = state.affixTarget = null;
        for (const id of ['sheet-affix', 'sheet-spawner', 'sheet-item']) closeSheet(id);
      }
    }
  });
  api.on('version-mismatch', (mismatch) => {
    showVersionMismatchModal(mismatch);
  });
  api.on('version-verified', () => {
    hideVersionMismatchModal();
    if (!api.catalogsLoaded) {
      api.loadCatalogs().then(() => {
        applyStaticSprites();
        applyTranslations();
        ensureWorldCatalogs();
        refreshLoadouts();
      }).catch((err) => {
        if (err?.authRequired) openSheet('sheet-connection');
      });
    }
  });
  api.on('auth-required', () => {
    if (state.versionMismatch) return;
    updateStatusPill();
    showToast(t('需要输入有效 PIN 码', 'Valid PIN required'), 'error');
    if (!$('sheet-connection').open) {
      $('input-sheet-pin').value = api.getPin();
      $('input-sheet-host').value = api.apiBase;
      openSheet('sheet-connection');
    }
  });
  api.on('toast', (ev) => {
    if (ev && ev.message) showToast(ev.message, ev.ok ? 'ok' : 'error');
  });

  document.addEventListener('visibilitychange', () => {
    syncShortcutsScanLease();
    if (document.visibilityState === 'visible') {
      if (state.activeTab === 'finley') startMapPulseLoop();
      if (state.activeTab === 'shortcuts' && state.scViewMode !== 'list') startRadarLoop();
    } else {
      stopMapPulseLoop();
      stopRadarLoop();
    }
  });
  window.addEventListener('pagehide', () => {
    api.setShortcutsViewActive(false);
    stopMapPulseLoop();
    stopRadarLoop();
  });
}

// ==================== EXPOSE ANDROID HELPER & INSETS BRIDGE ====================
function setNativeInsets(nativeHandled, top = 0, right = 0, bottom = 0, left = 0) {
  const root = document.documentElement;
  if (!root) return;
  if (nativeHandled) {
    root.classList.add('android-native-insets');
    root.style.setProperty('--native-safe-top', '0px');
    root.style.setProperty('--native-safe-right', '0px');
    root.style.setProperty('--native-safe-bottom', '0px');
    root.style.setProperty('--native-safe-bot', '0px');
    root.style.setProperty('--native-safe-left', '0px');
  } else {
    root.classList.remove('android-native-insets');
    const px = (v) => `${Math.max(0, Math.round(Number(v) || 0))}px`;
    root.style.setProperty('--native-safe-top', px(top));
    root.style.setProperty('--native-safe-right', px(right));
    root.style.setProperty('--native-safe-bottom', px(bottom));
    root.style.setProperty('--native-safe-bot', px(bottom));
    root.style.setProperty('--native-safe-left', px(left));
  }
}
window.__nrfwSetNativeInsets = setNativeInsets;

window.nrfwMobileApp = {
  setTab,
  setNativeInsets,
  openConnectionSheet: () => {
    $('input-sheet-pin').value = api.getPin();
    $('input-sheet-host').value = api.apiBase;
    openSheet('sheet-connection');
  },
  refresh: () => api.getSnapshot().catch(() => {}),
  getStatus: () => ({
    tab: state.activeTab,
    version: getClientVersion(),
    connectionState: api.connectionState,
    android: state.android,
    apiBase: api.apiBase,
    versionMismatch: state.versionMismatch,
    nativeInsets: document.documentElement.classList.contains('android-native-insets'),
  }),
};

// Initial UI setup
$('btn-fab-spawn').hidden = true;
window.NrfwSfx?.bindAutoDelegation?.();
installDialogLightDismissFallback();
applyStaticSprites();
applyTranslations();
bindEvents();
bootstrapConnection();
