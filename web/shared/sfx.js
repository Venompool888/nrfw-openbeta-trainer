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

(function initNrfwSfx(global) {
  'use strict';

  const STORAGE_KEY = 'nrfw_ui_sfx_enabled';
  const MASTER_GAIN = 0.56;
  const SAMPLE_MASTER_GAIN = 0.62;
  const CLIP_EXT = 'mp3';
  const CLIP_KINDS = Object.freeze([
    'tap',
    'tab',
    'primary',
    'toggleOn',
    'toggleOff',
    'coin',
    'sheetOpen',
    'sheetClose',
    'success',
    'error',
  ]);
  const CLIP_KIND_SET = new Set(CLIP_KINDS);
  const CLIP_GAINS = Object.freeze({
    tap: 0.92,
    tab: 0.94,
    primary: 1.00,
    toggleOn: 0.95,
    toggleOff: 0.92,
    coin: 0.96,
    sheetOpen: 0.90,
    sheetClose: 0.90,
    success: 1.00,
    error: 0.95,
  });
  const DEFAULT_COOLDOWN_MS = 28;
  const CHANNEL_COOLDOWNS = {
    tap: 28,
    tab: 35,
    primary: 45,
    toggleOn: 40,
    toggleOff: 40,
    coin: 40,
    sheetOpen: 65,
    sheetClose: 65,
    success: 90,
    error: 90,
  };

  function resolveSfxBaseUrl() {
    try {
      const script = typeof document !== 'undefined' ? document.currentScript : null;
      if (script && script.src) {
        return new URL('./sfx/', script.src).href;
      }
    } catch {
      // fall through
    }
    return '../shared/sfx/';
  }

  const SFX_BASE_URL = resolveSfxBaseUrl();

  let enabled = readStoredEnabled();
  let audioCtx = null;
  let masterBus = null;
  let sampleBus = null;
  let noiseBuffer = null;
  let delegationBound = false;
  let unlockBound = false;

  const rawClipCache = Object.create(null);
  const rawClipPromises = Object.create(null);
  const sampleBuffers = Object.create(null);
  const decodePromises = Object.create(null);
  const failedClips = Object.create(null);

  const lastChannelAt = Object.create(null);
  let lastGlobalPlayAt = 0;

  function nowMs() {
    if (typeof performance !== 'undefined' && typeof performance.now === 'function') {
      return performance.now();
    }
    return Date.now();
  }

  function readStoredEnabled() {
    try {
      const raw = global.localStorage && global.localStorage.getItem(STORAGE_KEY);
      if (raw === '0' || raw === 'false') return false;
      if (raw === '1' || raw === 'true') return true;
    } catch {
      // ignore storage errors
    }
    return true; // Default ON
  }

  function writeStoredEnabled(next) {
    try {
      if (global.localStorage) {
        global.localStorage.setItem(STORAGE_KEY, next ? '1' : '0');
      }
    } catch {
      // ignore storage errors
    }
  }

  function syncAndroidSoundFlag(next) {
    try {
      const bridge = global.AndroidSfx;
      if (bridge && typeof bridge.setSoundEnabled === 'function') {
        bridge.setSoundEnabled(Boolean(next));
      }
    } catch {
      // ignore bridge errors
    }
  }

  function isTouchDevice() {
    try {
      return Boolean(
        ('ontouchstart' in global) ||
        (typeof navigator !== 'undefined' && Number(navigator.maxTouchPoints) > 0)
      );
    } catch {
      return false;
    }
  }

  function triggerHaptic(kind) {
    try {
      const bridge = global.AndroidSfx;
      if (bridge && typeof bridge.haptic === 'function') {
        bridge.haptic(String(kind));
        return;
      }
    } catch {
      // fall through
    }
    if (!isTouchDevice()) return;
    try {
      if (typeof navigator === 'undefined' || typeof navigator.vibrate !== 'function') return;
      switch (kind) {
        case 'tap':
        case 'tab':
          navigator.vibrate(6);
          break;
        case 'toggleOn':
        case 'toggleOff':
          navigator.vibrate(9);
          break;
        case 'primary':
        case 'coin':
        case 'success':
          navigator.vibrate(11);
          break;
        case 'error':
          navigator.vibrate([12, 24, 12]);
          break;
        default:
          break;
      }
    } catch {
      // ignore vibrate errors
    }
  }

  function ensureContext() {
    if (audioCtx) return audioCtx;
    const Ctor = global.AudioContext || global.webkitAudioContext;
    if (!Ctor) return null;
    try {
      audioCtx = new Ctor();

      // Official NRFW studio-mastered MP3 playback bus (full bandwidth, balanced UI volume)
      sampleBus = audioCtx.createGain();
      sampleBus.gain.value = SAMPLE_MASTER_GAIN;
      sampleBus.connect(audioCtx.destination);

      // Procedural Web Audio fallback bus (soft high-shelf rolloff keeps synth partials velvety)
      masterBus = audioCtx.createGain();
      masterBus.gain.value = MASTER_GAIN;

      const warmth = audioCtx.createBiquadFilter();
      warmth.type = 'lowpass';
      warmth.frequency.value = 5400;
      warmth.Q.value = 0.65;

      masterBus.connect(warmth);
      warmth.connect(audioCtx.destination);
      noiseBuffer = buildNoiseBuffer(audioCtx);
      return audioCtx;
    } catch {
      audioCtx = null;
      masterBus = null;
      sampleBus = null;
      return null;
    }
  }

  function normalizeClipKind(kind) {
    return CLIP_KIND_SET.has(kind) ? kind : 'tap';
  }

  function canFetchClips() {
    if (typeof fetch !== 'function') return false;
    try {
      const proto = global.location && global.location.protocol;
      if (proto && proto !== 'http:' && proto !== 'https:') return false;
    } catch {
      // ignore
    }
    return true;
  }

  function clipUrl(kind) {
    return `${SFX_BASE_URL}${kind}.${CLIP_EXT}`;
  }

  function fetchRawClip(kind) {
    const clipKind = normalizeClipKind(kind);
    if (rawClipCache[clipKind]) return Promise.resolve(rawClipCache[clipKind]);
    if (failedClips[clipKind]) return Promise.resolve(null);
    if (rawClipPromises[clipKind]) return rawClipPromises[clipKind];
    if (!canFetchClips()) return Promise.resolve(null);

    const p = fetch(clipUrl(clipKind))
      .then((res) => {
        if (!res || !res.ok) throw new Error(`HTTP ${res ? res.status : 0}`);
        return res.arrayBuffer();
      })
      .then((buf) => {
        if (!buf || buf.byteLength === 0) throw new Error('Empty audio buffer');
        rawClipCache[clipKind] = buf;
        return buf;
      })
      .catch(() => {
        failedClips[clipKind] = true;
        return null;
      })
      .finally(() => {
        delete rawClipPromises[clipKind];
      });

    rawClipPromises[clipKind] = p;
    return p;
  }

  function decodeAudio(ctx, arrayBuf) {
    return new Promise((resolve, reject) => {
      try {
        const copy = arrayBuf.slice(0);
        const maybePromise = ctx.decodeAudioData(
          copy,
          (decoded) => resolve(decoded),
          (err) => reject(err || new Error('decodeAudioData failed'))
        );
        if (maybePromise && typeof maybePromise.then === 'function') {
          maybePromise.then(resolve, reject);
        }
      } catch (err) {
        reject(err);
      }
    });
  }

  function loadSample(kind) {
    const clipKind = normalizeClipKind(kind);
    if (sampleBuffers[clipKind]) return Promise.resolve(sampleBuffers[clipKind]);
    if (failedClips[clipKind]) return Promise.resolve(null);
    if (decodePromises[clipKind]) return decodePromises[clipKind];

    const ctx = ensureContext();
    if (!ctx) return Promise.resolve(null);

    const p = fetchRawClip(clipKind)
      .then((rawBuf) => {
        if (!rawBuf) return null;
        return decodeAudio(ctx, rawBuf);
      })
      .then((decoded) => {
        if (decoded) {
          sampleBuffers[clipKind] = decoded;
          delete rawClipCache[clipKind];
        }
        return decoded || null;
      })
      .catch(() => {
        failedClips[clipKind] = true;
        return null;
      })
      .finally(() => {
        delete decodePromises[clipKind];
      });

    decodePromises[clipKind] = p;
    return p;
  }

  function prefetchRawAll() {
    if (!enabled || !canFetchClips()) return;
    for (let i = 0; i < CLIP_KINDS.length; i += 1) {
      const k = CLIP_KINDS[i];
      if (!sampleBuffers[k] && !rawClipCache[k] && !failedClips[k]) {
        fetchRawClip(k);
      }
    }
  }

  function preload() {
    if (!canFetchClips()) return Promise.resolve([]);
    const ctx = ensureContext();
    if (!ctx) return Promise.resolve([]);
    return Promise.all(CLIP_KINDS.map((k) => loadSample(k)));
  }

  function playSample(kind, ctx) {
    const clipKind = normalizeClipKind(kind);
    const buf = sampleBuffers[clipKind];
    if (!buf || !sampleBus) return false;
    try {
      const src = ctx.createBufferSource();
      src.buffer = buf;
      if (clipKind === 'tap') {
        // Subtle ±2% natural pitch variation keeps rapid taps organic
        src.playbackRate.value = 0.98 + Math.random() * 0.04;
      }
      const gainNode = ctx.createGain();
      gainNode.gain.value = CLIP_GAINS[clipKind] != null ? CLIP_GAINS[clipKind] : 0.95;

      src.connect(gainNode);
      gainNode.connect(sampleBus);
      src.onended = () => {
        try {
          src.disconnect();
          gainNode.disconnect();
        } catch {
          // ignore
        }
      };
      src.start(ctx.currentTime);
      return true;
    } catch {
      return false;
    }
  }

  function buildNoiseBuffer(ctx) {
    const durationSec = 0.32;
    const length = Math.max(1, Math.floor(ctx.sampleRate * durationSec));
    const buf = ctx.createBuffer(1, length, ctx.sampleRate);
    const ch = buf.getChannelData(0);
    // Warm lightly-pinked noise (much softer than raw white static)
    let b0 = 0;
    let b1 = 0;
    let b2 = 0;
    for (let i = 0; i < length; i += 1) {
      const white = Math.random() * 2 - 1;
      b0 = 0.997 * b0 + white * 0.029;
      b1 = 0.985 * b1 + white * 0.032;
      b2 = 0.950 * b2 + white * 0.048;
      ch[i] = Math.max(-1, Math.min(1, (b0 + b1 + b2 + white * 0.18) * 1.45));
    }
    return buf;
  }

  function unlock() {
    const ctx = ensureContext();
    if (!ctx) return;
    if (ctx.state === 'suspended' && typeof ctx.resume === 'function') {
      try {
        const res = ctx.resume();
        if (res && typeof res.catch === 'function') res.catch(() => {});
      } catch {
        // ignore
      }
    }
    preload();
  }

  function bindAutoUnlock() {
    if (unlockBound || typeof document === 'undefined') return;
    unlockBound = true;
    const onGesture = () => {
      if (!enabled) return;
      unlock();
      if (audioCtx && audioCtx.state === 'running') {
        document.removeEventListener('pointerdown', onGesture, true);
        document.removeEventListener('touchstart', onGesture, true);
        document.removeEventListener('keydown', onGesture, true);
        document.removeEventListener('click', onGesture, true);
      }
    };
    document.addEventListener('pointerdown', onGesture, { capture: true, passive: true });
    document.addEventListener('touchstart', onGesture, { capture: true, passive: true });
    document.addEventListener('keydown', onGesture, { capture: true, passive: true });
    document.addEventListener('click', onGesture, { capture: true, passive: true });
  }

  // ---- Synthesis primitives (smooth attack, zero clicks, zero harshness) ----
  function tone(ctx, dst, {
    type = 'sine',
    start = 0,
    dur = 0.06,
    freqStart = 220,
    freqEnd = freqStart,
    gain = 0.14,
    attack = 0.003,
    lowpass = 0,
  }) {
    const t0 = ctx.currentTime + Math.max(0, start);
    const t1 = t0 + Math.max(0.012, dur);
    const osc = ctx.createOscillator();
    osc.type = type;
    osc.frequency.setValueAtTime(Math.max(20, freqStart), t0);
    if (freqEnd !== freqStart) {
      osc.frequency.exponentialRampToValueAtTime(Math.max(20, freqEnd), t1);
    }

    const env = ctx.createGain();
    env.gain.setValueAtTime(0.0001, t0);
    env.gain.linearRampToValueAtTime(Math.max(0.0002, gain), t0 + Math.max(0.002, attack));
    env.gain.exponentialRampToValueAtTime(0.0001, t1);

    if (lowpass > 0) {
      const flt = ctx.createBiquadFilter();
      flt.type = 'lowpass';
      flt.frequency.setValueAtTime(lowpass, t0);
      osc.connect(flt);
      flt.connect(env);
    } else {
      osc.connect(env);
    }
    env.connect(dst);
    osc.start(t0);
    osc.stop(t1 + 0.008);
  }

  function noiseBurst(ctx, dst, {
    start = 0,
    dur = 0.04,
    freqStart = 1000,
    freqEnd = freqStart,
    q = 1.6,
    gain = 0.1,
    attack = 0.004,
    peakAt = 0,
  }) {
    if (!noiseBuffer) return;
    const t0 = ctx.currentTime + Math.max(0, start);
    const safeDur = Math.max(0.014, Math.min(0.28, dur));
    const t1 = t0 + safeDur;
    const src = ctx.createBufferSource();
    src.buffer = noiseBuffer;

    const flt = ctx.createBiquadFilter();
    flt.type = 'bandpass';
    flt.Q.setValueAtTime(Math.max(0.4, q), t0);
    flt.frequency.setValueAtTime(Math.max(60, freqStart), t0);
    if (freqEnd !== freqStart) {
      flt.frequency.exponentialRampToValueAtTime(Math.max(60, freqEnd), t1);
    }

    const env = ctx.createGain();
    const peakTime = t0 + (peakAt > 0 ? peakAt : Math.max(0.002, attack));
    env.gain.setValueAtTime(0.0001, t0);
    env.gain.linearRampToValueAtTime(Math.max(0.0002, gain), peakTime);
    env.gain.exponentialRampToValueAtTime(0.0001, t1);

    src.connect(flt);
    flt.connect(env);
    env.connect(dst);

    const maxOffset = Math.max(0, noiseBuffer.duration - safeDur - 0.01);
    const offset = maxOffset > 0 ? Math.random() * maxOffset : 0;
    src.start(t0, offset, safeDur + 0.01);
  }

  // ---- No Rest for the Wicked Dark-Medieval UI Sound Palette ----
  function synth(kind, ctx, dst) {
    switch (kind) {
      case 'tap':
        // Soft muted stone / wood-parchment press (~45ms)
        tone(ctx, dst, {
          type: 'triangle',
          dur: 0.044,
          freqStart: 210,
          freqEnd: 112,
          gain: 0.24,
          attack: 0.002,
          lowpass: 720,
        });
        noiseBurst(ctx, dst, {
          dur: 0.026,
          freqStart: 1320,
          freqEnd: 780,
          q: 1.5,
          gain: 0.11,
          attack: 0.002,
        });
        break;

      case 'tab':
        // Crisp subtle parchment-turn + delicate brass tick (~65ms)
        noiseBurst(ctx, dst, {
          dur: 0.056,
          freqStart: 760,
          freqEnd: 1680,
          q: 2.1,
          gain: 0.12,
          attack: 0.006,
        });
        tone(ctx, dst, {
          type: 'triangle',
          dur: 0.042,
          freqStart: 255,
          freqEnd: 150,
          gain: 0.14,
          attack: 0.003,
          lowpass: 800,
        });
        tone(ctx, dst, {
          type: 'sine',
          start: 0.008,
          dur: 0.048,
          freqStart: 1020,
          freqEnd: 880,
          gain: 0.065,
          attack: 0.002,
        });
        break;

      case 'primary':
        // Burnished antique brass / Cerim chime (warm strike + velvety ~210ms tail)
        tone(ctx, dst, {
          type: 'triangle',
          dur: 0.036,
          freqStart: 215,
          freqEnd: 112,
          gain: 0.17,
          attack: 0.002,
          lowpass: 680,
        });
        noiseBurst(ctx, dst, {
          dur: 0.022,
          freqStart: 1500,
          freqEnd: 920,
          q: 1.8,
          gain: 0.075,
          attack: 0.002,
        });
        // Fundamental G4 (392 Hz) + warm antique bell partials (2.0x, 2.756x)
        tone(ctx, dst, {
          type: 'sine',
          start: 0.004,
          dur: 0.215,
          freqStart: 392,
          freqEnd: 389,
          gain: 0.15,
          attack: 0.004,
        });
        tone(ctx, dst, {
          type: 'sine',
          start: 0.005,
          dur: 0.165,
          freqStart: 784,
          freqEnd: 780,
          gain: 0.068,
          attack: 0.004,
        });
        tone(ctx, dst, {
          type: 'sine',
          start: 0.006,
          dur: 0.125,
          freqStart: 1080,
          freqEnd: 1072,
          gain: 0.038,
          attack: 0.003,
        });
        break;

      case 'toggleOn':
        // Tactile iron-brass latch engaging (double-click + warm rising bronze ping, ~92ms)
        noiseBurst(ctx, dst, {
          dur: 0.018,
          freqStart: 1750,
          freqEnd: 1100,
          q: 2.3,
          gain: 0.12,
          attack: 0.002,
        });
        tone(ctx, dst, {
          type: 'triangle',
          dur: 0.028,
          freqStart: 245,
          freqEnd: 145,
          gain: 0.16,
          attack: 0.002,
          lowpass: 820,
        });
        // Second latch engagement + subtle bronze ping
        noiseBurst(ctx, dst, {
          start: 0.026,
          dur: 0.02,
          freqStart: 2100,
          freqEnd: 1400,
          q: 2.6,
          gain: 0.085,
          attack: 0.002,
        });
        tone(ctx, dst, {
          type: 'sine',
          start: 0.026,
          dur: 0.068,
          freqStart: 515,
          freqEnd: 645,
          gain: 0.115,
          attack: 0.003,
        });
        tone(ctx, dst, {
          type: 'sine',
          start: 0.028,
          dur: 0.052,
          freqStart: 1290,
          freqEnd: 1270,
          gain: 0.034,
          attack: 0.003,
        });
        break;

      case 'toggleOff':
        // Muted mechanical latch releasing (softer descending dark wood/iron click, ~66ms)
        noiseBurst(ctx, dst, {
          dur: 0.02,
          freqStart: 980,
          freqEnd: 560,
          q: 1.9,
          gain: 0.10,
          attack: 0.002,
        });
        tone(ctx, dst, {
          type: 'triangle',
          dur: 0.056,
          freqStart: 235,
          freqEnd: 112,
          gain: 0.18,
          attack: 0.002,
          lowpass: 620,
        });
        tone(ctx, dst, {
          type: 'sine',
          start: 0.012,
          dur: 0.052,
          freqStart: 350,
          freqEnd: 225,
          gain: 0.075,
          attack: 0.003,
        });
        break;

      case 'coin': {
        // Crisp silver/gold coin clink cascade (3 delicate metallic pings ~32ms apart)
        const pings = [
          { t: 0.000, f1: 1760, f2: 2630, g: 0.070, d: 0.078 },
          { t: 0.032, f1: 2120, f2: 3170, g: 0.060, d: 0.082 },
          { t: 0.064, f1: 2480, f2: 3710, g: 0.052, d: 0.095 },
        ];
        for (const p of pings) {
          tone(ctx, dst, {
            type: 'sine',
            start: p.t,
            dur: p.d,
            freqStart: p.f1,
            freqEnd: p.f1 * 0.996,
            gain: p.g,
            attack: 0.002,
          });
          tone(ctx, dst, {
            type: 'sine',
            start: p.t,
            dur: p.d * 0.72,
            freqStart: p.f2,
            freqEnd: p.f2 * 0.994,
            gain: p.g * 0.42,
            attack: 0.002,
          });
        }
        // Subtle tactile pouch/metal body
        tone(ctx, dst, {
          type: 'triangle',
          dur: 0.032,
          freqStart: 310,
          freqEnd: 180,
          gain: 0.09,
          attack: 0.002,
          lowpass: 900,
        });
        break;
      }

      case 'sheetOpen':
        // Soft dark leather / parchment whoosh rising (~102ms)
        noiseBurst(ctx, dst, {
          dur: 0.102,
          freqStart: 360,
          freqEnd: 1120,
          q: 1.45,
          gain: 0.14,
          peakAt: 0.034,
        });
        tone(ctx, dst, {
          type: 'sine',
          dur: 0.072,
          freqStart: 150,
          freqEnd: 225,
          gain: 0.065,
          attack: 0.012,
        });
        break;

      case 'sheetClose':
        // Soft dark leather / parchment whoosh settling (~95ms)
        noiseBurst(ctx, dst, {
          dur: 0.094,
          freqStart: 960,
          freqEnd: 300,
          q: 1.55,
          gain: 0.13,
          peakAt: 0.022,
        });
        tone(ctx, dst, {
          type: 'sine',
          dur: 0.062,
          freqStart: 195,
          freqEnd: 112,
          gain: 0.08,
          attack: 0.006,
        });
        break;

      case 'success':
        // Soft warm Cerim harmonic confirmation (open fifth A4 -> E5)
        tone(ctx, dst, {
          type: 'sine',
          start: 0,
          dur: 0.125,
          freqStart: 440,
          freqEnd: 438,
          gain: 0.11,
          attack: 0.004,
        });
        tone(ctx, dst, {
          type: 'sine',
          start: 0,
          dur: 0.095,
          freqStart: 880,
          freqEnd: 876,
          gain: 0.032,
          attack: 0.004,
        });
        tone(ctx, dst, {
          type: 'sine',
          start: 0.066,
          dur: 0.165,
          freqStart: 659.25,
          freqEnd: 656,
          gain: 0.12,
          attack: 0.005,
        });
        tone(ctx, dst, {
          type: 'sine',
          start: 0.066,
          dur: 0.125,
          freqStart: 1318.5,
          freqEnd: 1312,
          gain: 0.030,
          attack: 0.005,
        });
        break;

      case 'error':
        // Muted low wooden thud (~145Hz -> 82Hz)
        tone(ctx, dst, {
          type: 'triangle',
          dur: 0.092,
          freqStart: 145,
          freqEnd: 82,
          gain: 0.24,
          attack: 0.003,
          lowpass: 420,
        });
        tone(ctx, dst, {
          type: 'triangle',
          start: 0.044,
          dur: 0.068,
          freqStart: 118,
          freqEnd: 74,
          gain: 0.13,
          attack: 0.003,
          lowpass: 360,
        });
        break;

      default:
        synth('tap', ctx, dst);
        break;
    }
  }

  function play(kind = 'tap', opts = {}) {
    const safeKind = typeof kind === 'string' && kind ? kind : 'tap';
    const now = nowMs();
    const cooldown = CHANNEL_COOLDOWNS[safeKind] || DEFAULT_COOLDOWN_MS;
    const prev = lastChannelAt[safeKind] || 0;
    if (now - prev < cooldown) return false;

    lastChannelAt[safeKind] = now;
    lastGlobalPlayAt = now;

    if (opts.haptic !== false) {
      triggerHaptic(safeKind);
    }
    if (!enabled) return false;

    const ctx = ensureContext();
    if (!ctx || (!sampleBus && !masterBus)) return false;

    try {
      if (ctx.state === 'suspended' && typeof ctx.resume === 'function') {
        const res = ctx.resume();
        if (res && typeof res.catch === 'function') res.catch(() => {});
      }
      if (playSample(safeKind, ctx)) {
        return true;
      }
      // On-demand load + eager background preload if clicked before decode completes
      loadSample(safeKind);
      preload();
      // Graceful procedural Web Audio fallback until clip finishes decoding or if fetch failed
      if (masterBus) {
        synth(safeKind, ctx, masterBus);
        return true;
      }
      return false;
    } catch {
      return false;
    }
  }

  function isEnabled() {
    return enabled;
  }

  function setEnabled(next) {
    const bool = Boolean(next);
    enabled = bool;
    writeStoredEnabled(bool);
    syncAndroidSoundFlag(bool);
    if (bool) unlock();
    try {
      if (typeof CustomEvent === 'function' && typeof global.dispatchEvent === 'function') {
        global.dispatchEvent(new CustomEvent('nrfw-sfx-change', { detail: { enabled: bool } }));
      }
    } catch {
      // ignore
    }
    return enabled;
  }

  function toggle() {
    const next = !enabled;
    setEnabled(next);
    if (next) {
      play('toggleOn');
    } else {
      triggerHaptic('toggleOff');
    }
    return next;
  }

  // ---- Smart Semantic Auto-Delegation ----
  const CURRENCY_IDS = new Set([
    'btn-gold-10g',
    'btn-gold-100g',
    'btn-crucible-1k',
    'btn-cur-gold-set',
    'btn-cur-crucible-set',
    'btnGoldSet',
    'btnCrucibleSet',
  ]);

  function inferKindForElement(el) {
    if (!el || el.nodeType !== 1) return null;
    const explicit = el.getAttribute('data-sfx');
    if (explicit === 'none' || explicit === 'off') return null;
    if (explicit) return explicit;

    if (el.disabled || el.getAttribute('aria-disabled') === 'true') return null;

    const id = el.id || '';
    if (CURRENCY_IDS.has(id) || el.hasAttribute('data-gold-delta')) return 'coin';

    if (
      el.classList.contains('nav-dest') ||
      el.classList.contains('tab-btn') ||
      el.classList.contains('mode-btn') ||
      el.getAttribute('role') === 'tab'
    ) {
      return 'tab';
    }

    if (el.classList.contains('sheet-close-btn')) {
      return 'sheetClose';
    }

    if (
      el.classList.contains('m3-fab') ||
      el.classList.contains('m3-btn-tonal-gold') ||
      el.classList.contains('btn-primary') ||
      el.classList.contains('btn-tonal-gold') ||
      el.classList.contains('mini-gold') ||
      el.classList.contains('sc-trigger-btn')
    ) {
      return 'primary';
    }

    return 'tap';
  }

  function bindAutoDelegation() {
    if (delegationBound || typeof document === 'undefined') return;
    delegationBound = true;
    bindAutoUnlock();

    const interactiveSel = [
      'button',
      'a[href]',
      'select',
      '[role="button"]',
      '[role="tab"]',
      '[role="option"]',
      '[role="gridcell"]',
      '[data-sfx]',
    ].join(',');

    document.addEventListener('click', (e) => {
      if (!e || e.defaultPrevented) return;
      const target = e.target && e.target.nodeType === 1 ? e.target : null;
      if (!target) return;

      // Skip if an explicit handler already triggered a sound during this same click
      if (nowMs() - lastGlobalPlayAt < 35) return;

      // Let checkbox/switch controls play toggleOn/toggleOff on their `change` event
      if (target.closest('label.m3-toggle-tile, label.m3-switch-row, input[type="checkbox"]')) {
        return;
      }

      const el = target.closest(interactiveSel);
      if (!el) return;

      // Skip toggle tiles handled explicitly (aria-pressed toggle)
      if (el.hasAttribute('data-toggle') && el.hasAttribute('aria-pressed')) {
        const pressed = el.getAttribute('aria-pressed') === 'true';
        play(pressed ? 'toggleOn' : 'toggleOff');
        return;
      }

      const kind = inferKindForElement(el);
      if (kind) play(kind);
    });

    document.addEventListener('change', (e) => {
      const target = e && e.target && e.target.nodeType === 1 ? e.target : null;
      if (!target) return;
      if (nowMs() - lastGlobalPlayAt < 35) return;

      if (target.matches('input[type="checkbox"]')) {
        const explicit = target.getAttribute('data-sfx');
        if (explicit === 'none' || explicit === 'off') return;
        play(target.checked ? 'toggleOn' : 'toggleOff');
        return;
      }

      if (target.matches('select')) {
        play('tap');
      }
    });
  }

  // Sync initial mute preference to Android native bridge if already injected
  syncAndroidSoundFlag(enabled);
  bindAutoUnlock();
  prefetchRawAll();

  function getLoadedClips() {
    return CLIP_KINDS.filter((k) => Boolean(sampleBuffers[k]));
  }

  global.NrfwSfx = Object.freeze({
    STORAGE_KEY,
    CLIP_KINDS,
    play,
    isEnabled,
    setEnabled,
    toggle,
    unlock,
    preload,
    getLoadedClips,
    bindAutoDelegation,
  });
})(typeof window !== 'undefined' ? window : globalThis);
