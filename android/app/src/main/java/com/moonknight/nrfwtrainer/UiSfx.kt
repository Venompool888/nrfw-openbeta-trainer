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

package com.moonknight.nrfwtrainer

import android.content.Context
import android.content.res.AssetFileDescriptor
import android.media.AudioAttributes
import android.media.AudioFormat
import android.media.AudioManager
import android.media.AudioTrack
import android.media.SoundPool
import android.os.Build
import android.os.SystemClock
import android.util.Log
import android.view.HapticFeedbackConstants
import android.view.View
import java.util.EnumMap
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicBoolean
import kotlin.math.PI
import kotlin.math.exp
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sin
import kotlin.math.tanh

/**
 * Native UI sound player & tactile Samsung haptic helper for the Connection Hub.
 *
 * Loads genuine official No Rest for the Wicked UI audio clips directly from
 * APK assets (`assets/web/shared/sfx/{tap,primary,toggleOn,toggleOff,error}.{mp3|wav}`)
 * via zero-copy `AssetManager.openFd()` into Android `SoundPool`
 * (`USAGE_ASSISTANCE_SONIFICATION` / `CONTENT_TYPE_SONIFICATION`).
 *
 * Keeps a lightweight 16-bit 44.1kHz PCM `AudioTrack` procedural synth strictly
 * as a graceful fallback if any official audio asset fails to load.
 */
class UiSfx(
    context: Context,
    private val store: ConnectionStore
) {
    enum class Kind(val assetStem: String) {
        TAP("tap"),
        PRIMARY("primary"),
        TOGGLE_ON("toggleOn"),
        TOGGLE_OFF("toggleOff"),
        ERROR("error")
    }

    private val appContext = context.applicationContext
    private val audioManager = appContext.getSystemService(Context.AUDIO_SERVICE) as? AudioManager
    private val enabled = AtomicBoolean(store.soundEnabled)
    private val released = AtomicBoolean(false)

    private val soundPoolLock = Any()
    private var soundPool: SoundPool? = null
    private val sampleIds = EnumMap<Kind, Int>(Kind::class.java)
    private val sampleIdToKind = ConcurrentHashMap<Int, Kind>()
    private val sampleIdToAsset = ConcurrentHashMap<Int, String>()
    private val loadedKinds = ConcurrentHashMap.newKeySet<Kind>()

    // Graceful fallback procedural AudioTrack instances (initialized ONLY if an asset fails to load)
    private val fallbackTracks = EnumMap<Kind, AudioTrack>(Kind::class.java)
    private val lastPlayedMs = EnumMap<Kind, Long>(Kind::class.java)

    private val executor = Executors.newSingleThreadExecutor { r ->
        Thread(r, "nrfw-ui-sfx").apply { isDaemon = true }
    }

    init {
        executor.execute {
            if (!released.get()) {
                preloadSoundPool()
            }
        }
    }

    fun isEnabled(): Boolean = enabled.get()

    fun setEnabled(value: Boolean) {
        enabled.set(value)
        store.soundEnabled = value
    }

    fun playTap(view: View? = null) {
        triggerHaptic(view, HapticFeedbackConstants.KEYBOARD_TAP)
        play(Kind.TAP)
    }

    fun playPrimary(view: View? = null) {
        val constant = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            HapticFeedbackConstants.CONFIRM
        } else {
            HapticFeedbackConstants.KEYBOARD_TAP
        }
        triggerHaptic(view, constant)
        play(Kind.PRIMARY)
    }

    fun playToggle(view: View? = null, checked: Boolean) {
        triggerHaptic(view, HapticFeedbackConstants.CONTEXT_CLICK)
        play(if (checked) Kind.TOGGLE_ON else Kind.TOGGLE_OFF)
    }

    fun playError(view: View? = null) {
        val constant = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            HapticFeedbackConstants.REJECT
        } else {
            HapticFeedbackConstants.LONG_PRESS
        }
        triggerHaptic(view, constant)
        play(Kind.ERROR)
    }

    fun play(kind: Kind) {
        if (released.get() || !enabled.get()) return
        val ringer = audioManager?.ringerMode
        if (ringer == AudioManager.RINGER_MODE_SILENT) return

        val now = SystemClock.elapsedRealtime()
        synchronized(lastPlayedMs) {
            val prev = lastPlayedMs[kind] ?: 0L
            if (now - prev < COOLDOWN_MS) return
            lastPlayedMs[kind] = now
        }

        executor.execute {
            if (released.get() || !enabled.get()) return@execute

            val playedFromPool = tryPlayFromSoundPool(kind)
            if (!playedFromPool) {
                playFallbackTrack(kind)
            }
        }
    }

    fun release() {
        if (!released.compareAndSet(false, true)) return
        executor.execute {
            synchronized(soundPoolLock) {
                try {
                    soundPool?.release()
                } catch (_: Exception) {
                }
                soundPool = null
                sampleIds.clear()
                sampleIdToKind.clear()
                sampleIdToAsset.clear()
                loadedKinds.clear()
            }
            for (track in fallbackTracks.values) {
                try {
                    if (track.playState == AudioTrack.PLAYSTATE_PLAYING) {
                        track.stop()
                    }
                    track.release()
                } catch (_: Exception) {
                }
            }
            fallbackTracks.clear()
        }
        executor.shutdown()
    }

    private fun triggerHaptic(view: View?, constant: Int) {
        if (view == null) return
        try {
            view.performHapticFeedback(constant)
        } catch (_: Exception) {
        }
    }

    // ==================== Official Game SFX via SoundPool ====================

    private fun createAudioAttributes(): AudioAttributes {
        return AudioAttributes.Builder()
            .setUsage(AudioAttributes.USAGE_ASSISTANCE_SONIFICATION)
            .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
            .build()
    }

    private fun preloadSoundPool() {
        val attrs = createAudioAttributes()
        val pool = try {
            SoundPool.Builder()
                .setMaxStreams(MAX_STREAMS)
                .setAudioAttributes(attrs)
                .build()
        } catch (e: Exception) {
            Log.w(TAG, "SoundPool init failed, falling back to PCM synth: ${e.message}")
            Kind.values().forEach { initFallbackTrack(it, attrs) }
            return
        }

        pool.setOnLoadCompleteListener { _, sampleId, status ->
            if (released.get()) return@setOnLoadCompleteListener
            val kind: Kind?
            val assetPath: String
            synchronized(soundPoolLock) {
                kind = sampleIdToKind[sampleId]
                assetPath = sampleIdToAsset[sampleId] ?: "unknown"
            }
            if (kind == null) return@setOnLoadCompleteListener

            if (status == 0 && sampleId > 0) {
                loadedKinds.add(kind)
                Log.i(
                    TAG,
                    "SoundPool loaded official clip kind=$kind asset=$assetPath sampleId=$sampleId status=$status"
                )
            } else {
                Log.w(
                    TAG,
                    "SoundPool load failed kind=$kind asset=$assetPath sampleId=$sampleId status=$status; activating PCM fallback"
                )
                executor.execute {
                    if (!released.get()) {
                        initFallbackTrack(kind, attrs)
                    }
                }
            }
        }

        synchronized(soundPoolLock) {
            if (released.get()) {
                pool.release()
                return
            }
            soundPool = pool
        }

        for (kind in Kind.values()) {
            if (released.get()) return
            val opened = openOfficialAudioFd(kind.assetStem)
            if (opened == null) {
                Log.w(TAG, "Official SFX asset not found for kind=$kind; activating PCM fallback")
                initFallbackTrack(kind, attrs)
                continue
            }

            val (assetPath, afd) = opened
            try {
                afd.use { fd ->
                    synchronized(soundPoolLock) {
                        if (released.get()) return
                        val sampleId = pool.load(fd, 1)
                        if (sampleId > 0) {
                            sampleIds[kind] = sampleId
                            sampleIdToKind[sampleId] = kind
                            sampleIdToAsset[sampleId] = assetPath
                        } else {
                            Log.w(TAG, "SoundPool.load returned $sampleId for $assetPath; activating PCM fallback")
                            initFallbackTrack(kind, attrs)
                        }
                    }
                }
            } catch (e: Exception) {
                Log.w(TAG, "Failed loading $assetPath into SoundPool: ${e.message}; activating PCM fallback")
                initFallbackTrack(kind, attrs)
            }
        }
    }

    private fun openOfficialAudioFd(stem: String): Pair<String, AssetFileDescriptor>? {
        for (ext in ASSET_EXTENSIONS) {
            val path = "$ASSET_SFX_DIR/$stem.$ext"
            try {
                return path to appContext.assets.openFd(path)
            } catch (_: Exception) {
            }
        }
        return null
    }

    private fun tryPlayFromSoundPool(kind: Kind): Boolean {
        val pool: SoundPool
        val sampleId: Int
        synchronized(soundPoolLock) {
            pool = soundPool ?: return false
            sampleId = sampleIds[kind] ?: return false
        }
        if (!loadedKinds.contains(kind)) {
            return false
        }
        return try {
            val streamId = pool.play(sampleId, SOUND_POOL_VOLUME, SOUND_POOL_VOLUME, 1, 0, 1.0f)
            if (streamId > 0) {
                Log.d(TAG, "SoundPool play kind=$kind sampleId=$sampleId streamId=$streamId")
                true
            } else {
                Log.w(TAG, "SoundPool.play returned 0 for kind=$kind sampleId=$sampleId")
                false
            }
        } catch (e: Exception) {
            Log.w(TAG, "SoundPool playback error for $kind: ${e.message}")
            false
        }
    }

    // ==================== Graceful PCM AudioTrack Fallback ====================

    private fun playFallbackTrack(kind: Kind) {
        val track = fallbackTracks[kind] ?: run {
            initFallbackTrack(kind, createAudioAttributes())
            fallbackTracks[kind]
        } ?: return
        if (track.state != AudioTrack.STATE_INITIALIZED) return
        try {
            if (track.playState == AudioTrack.PLAYSTATE_PLAYING) {
                track.stop()
            }
            track.reloadStaticData()
            track.play()
        } catch (e: Exception) {
            Log.w(TAG, "Fallback AudioTrack playback skipped for $kind: ${e.message}")
        }
    }

    private fun initFallbackTrack(kind: Kind, attrs: AudioAttributes) {
        if (fallbackTracks.containsKey(kind) || released.get()) return
        val minBufBytes = AudioTrack.getMinBufferSize(
            SAMPLE_RATE,
            AudioFormat.CHANNEL_OUT_MONO,
            AudioFormat.ENCODING_PCM_16BIT
        ).coerceAtLeast(4096)
        val minFrames = max(minBufBytes / 2, 2048)

        val format = AudioFormat.Builder()
            .setEncoding(AudioFormat.ENCODING_PCM_16BIT)
            .setSampleRate(SAMPLE_RATE)
            .setChannelMask(AudioFormat.CHANNEL_OUT_MONO)
            .build()

        val pcm = when (kind) {
            Kind.TAP -> synthesizeTap()
            Kind.PRIMARY -> synthesizePrimary()
            Kind.TOGGLE_ON -> synthesizeToggleOn()
            Kind.TOGGLE_OFF -> synthesizeToggleOff()
            Kind.ERROR -> synthesizeError()
        }
        buildStaticTrack(kind, pcm, minFrames, attrs, format)
    }

    private fun buildStaticTrack(
        kind: Kind,
        pcm: ShortArray,
        minFrames: Int,
        attrs: AudioAttributes,
        format: AudioFormat
    ) {
        try {
            val padded = if (pcm.size < minFrames) pcm.copyOf(minFrames) else pcm
            val track = AudioTrack.Builder()
                .setAudioAttributes(attrs)
                .setAudioFormat(format)
                .setBufferSizeInBytes(padded.size * 2)
                .setTransferMode(AudioTrack.MODE_STATIC)
                .build()
            if (track.state == AudioTrack.STATE_INITIALIZED) {
                track.write(padded, 0, padded.size)
                fallbackTracks[kind] = track
            } else {
                track.release()
            }
        } catch (e: Exception) {
            Log.w(TAG, "Failed to init fallback AudioTrack for $kind: ${e.message}")
        }
    }

    // ==================== Procedural Fallback Synthesis ====================

    private fun synthesizeTap(): ShortArray {
        val n = (SAMPLE_RATE * 0.048).toInt()
        val out = ShortArray(n)
        var phase = 0.0
        var lpf = 0.0
        var rng = 0x5EED1234L

        for (i in 0 until n) {
            val t = i.toDouble() / SAMPLE_RATE
            val attack = min(1.0, t / 0.0025)
            val tailFade = fadeOut(i, n, 180)

            rng = nextRng(rng)
            val white = ((rng ushr 16) and 0xFFFFL).toDouble() / 32768.0 - 1.0
            lpf += 0.14 * (white - lpf)
            val noiseEnv = exp(-t / 0.009)

            val freq = 115.0 + 100.0 * exp(-t / 0.014)
            phase += TWO_PI * freq / SAMPLE_RATE
            val body = sin(phase) * exp(-t / 0.019)
            val click = sin(TWO_PI * 420.0 * t) * exp(-t / 0.0065)

            val sample = (body * 0.58 + lpf * noiseEnv * 0.45 + click * 0.16) * attack * tailFade * 0.34
            out[i] = toPcm16(sample)
        }
        return out
    }

    private fun synthesizePrimary(): ShortArray {
        val n = (SAMPLE_RATE * 0.215).toInt()
        val out = ShortArray(n)
        var lpf = 0.0
        var rng = 0x42A55BEEFL

        for (i in 0 until n) {
            val t = i.toDouble() / SAMPLE_RATE
            val attack = min(1.0, t / 0.0035)
            val tailFade = fadeOut(i, n, 440)

            rng = nextRng(rng)
            val white = ((rng ushr 16) and 0xFFFFL).toDouble() / 32768.0 - 1.0
            lpf += 0.18 * (white - lpf)
            val strike = lpf * exp(-t / 0.007) * 0.32

            val p1 = sin(TWO_PI * 440.0 * t) * exp(-t / 0.115) * 0.46
            val p2 = sin(TWO_PI * 659.25 * t) * exp(-t / 0.095) * 0.34
            val p3 = sin(TWO_PI * 987.77 * t) * exp(-t / 0.058) * 0.16
            val p4 = sin(TWO_PI * 1318.5 * t) * exp(-t / 0.032) * 0.07
            val warmSub = sin(TWO_PI * 220.0 * t) * exp(-t / 0.045) * 0.18

            val sample = (p1 + p2 + p3 + p4 + warmSub + strike) * attack * tailFade * 0.35
            out[i] = toPcm16(sample)
        }
        return out
    }

    private fun synthesizeToggleOn(): ShortArray {
        val n = (SAMPLE_RATE * 0.095).toInt()
        val out = ShortArray(n)
        var lpf = 0.0
        var rng = 0x1A7C4001L

        for (i in 0 until n) {
            val t = i.toDouble() / SAMPLE_RATE
            val tailFade = fadeOut(i, n, 240)

            rng = nextRng(rng)
            val white = ((rng ushr 16) and 0xFFFFL).toDouble() / 32768.0 - 1.0
            lpf += 0.22 * (white - lpf)

            val c1 = (sin(TWO_PI * 255.0 * t) * 0.5 + lpf * 0.55) *
                min(1.0, t / 0.0018) * exp(-t / 0.0085)

            val t2 = t - 0.026
            val c2 = if (t2 > 0.0) {
                val env2 = min(1.0, t2 / 0.002) * exp(-t2 / 0.036)
                val latchHit = lpf * exp(-t2 / 0.007) * 0.35
                val bronze = sin(TWO_PI * 523.25 * t2) * 0.45 +
                    sin(TWO_PI * 783.99 * t2) * 0.26 * exp(-t2 / 0.022)
                (bronze * env2 + latchHit)
            } else {
                0.0
            }

            val sample = (c1 * 0.55 + c2 * 0.72) * tailFade * 0.36
            out[i] = toPcm16(sample)
        }
        return out
    }

    private fun synthesizeToggleOff(): ShortArray {
        val n = (SAMPLE_RATE * 0.070).toInt()
        val out = ShortArray(n)
        var phase = 0.0
        var lpf = 0.0
        var rng = 0x1A7C4002L

        for (i in 0 until n) {
            val t = i.toDouble() / SAMPLE_RATE
            val attack = min(1.0, t / 0.0022)
            val tailFade = fadeOut(i, n, 220)

            rng = nextRng(rng)
            val white = ((rng ushr 16) and 0xFFFFL).toDouble() / 32768.0 - 1.0
            lpf += 0.15 * (white - lpf)

            val freq = 128.0 + 115.0 * exp(-t / 0.016)
            phase += TWO_PI * freq / SAMPLE_RATE

            val body = sin(phase) * exp(-t / 0.022) * 0.58
            val drop = sin(TWO_PI * (340.0 - 95.0 * min(1.0, t / 0.045)) * t) * exp(-t / 0.026) * 0.26
            val noise = lpf * exp(-t / 0.008) * 0.42

            val sample = (body + drop + noise) * attack * tailFade * 0.34
            out[i] = toPcm16(sample)
        }
        return out
    }

    private fun synthesizeError(): ShortArray {
        val n = (SAMPLE_RATE * 0.090).toInt()
        val out = ShortArray(n)
        var phase = 0.0

        for (i in 0 until n) {
            val t = i.toDouble() / SAMPLE_RATE
            val attack = min(1.0, t / 0.004)
            val tailFade = fadeOut(i, n, 260)

            val freq = 84.0 + 62.0 * exp(-t / 0.025)
            phase += TWO_PI * freq / SAMPLE_RATE

            val thud = sin(phase) * exp(-t / 0.036) * 0.72
            val overtone = sin(TWO_PI * 212.0 * t) * exp(-t / 0.018) * 0.18
            val sample = (thud + overtone) * attack * tailFade * 0.36
            out[i] = toPcm16(sample)
        }
        return out
    }

    private fun fadeOut(index: Int, total: Int, fadeSamples: Int): Double {
        val remaining = total - 1 - index
        return if (remaining < fadeSamples) remaining.toDouble() / fadeSamples else 1.0
    }

    private fun nextRng(state: Long): Long = (state * 6364136223846793005L) + 1442695040888963407L

    private fun toPcm16(value: Double): Short {
        val soft = tanh(value * 1.15)
        val scaled = (soft * Short.MAX_VALUE).toInt().coerceIn(Short.MIN_VALUE.toInt(), Short.MAX_VALUE.toInt())
        return scaled.toShort()
    }

    companion object {
        private const val TAG = "UiSfx"
        private const val ASSET_SFX_DIR = "web/shared/sfx"
        private val ASSET_EXTENSIONS = arrayOf("mp3", "wav")
        private const val MAX_STREAMS = 6
        private const val SOUND_POOL_VOLUME = 0.65f
        private const val SAMPLE_RATE = 44100
        private const val COOLDOWN_MS = 24L
        private const val TWO_PI = 2.0 * PI
    }
}
