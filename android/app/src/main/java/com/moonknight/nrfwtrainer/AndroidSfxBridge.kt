// ============================================================================
// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/1815c6081126
// Free non-commercial sharing & derivative works are permitted ONLY if 100%
// free with full MoonKnight / Venompool888 attribution preserved. Commercial
// use, monetization, resale, paid bundling, or removing author attribution
// (manually or via automated/AI tools) is strictly prohibited.
// See LICENSE and NOTICE in the repository root.
// ============================================================================

package com.moonknight.nrfwtrainer

import android.app.Activity
import android.os.Build
import android.util.Log
import android.view.HapticFeedbackConstants
import android.view.View
import android.webkit.JavascriptInterface

/**
 * WebView JS bridge exposed as `window.AndroidSfx`.
 * Provides crisp Samsung / Android native haptics matching web UI SFX cues
 * and keeps the global UI sound mute state synchronized with the native Connection Hub.
 */
class AndroidSfxBridge(
    private val activity: Activity,
    private val hapticTargetView: View,
    private val uiSfx: UiSfx
) {
    @JavascriptInterface
    fun haptic(kind: String?) {
        val normalized = kind?.lowercase()?.trim().orEmpty()
        activity.runOnUiThread {
            val constant = when (normalized) {
                "tap", "tab", "sheetopen", "sheet_open", "sheetclose", "sheet_close" ->
                    HapticFeedbackConstants.CLOCK_TICK

                "primary", "success", "coin", "confirm" -> {
                    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                        HapticFeedbackConstants.CONFIRM
                    } else {
                        HapticFeedbackConstants.VIRTUAL_KEY
                    }
                }

                "toggleon", "toggle_on", "toggleoff", "toggle_off", "toggle" ->
                    HapticFeedbackConstants.CONTEXT_CLICK

                "error", "reject" -> {
                    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                        HapticFeedbackConstants.REJECT
                    } else {
                        HapticFeedbackConstants.LONG_PRESS
                    }
                }

                else -> HapticFeedbackConstants.CLOCK_TICK
            }
            try {
                hapticTargetView.performHapticFeedback(constant)
            } catch (_: Exception) {
            }
            Log.d(TAG, "haptic kind=$normalized constant=$constant")
        }
    }

    @JavascriptInterface
    fun setSoundEnabled(enabled: Boolean) {
        uiSfx.setEnabled(enabled)
        Log.d(TAG, "setSoundEnabled enabled=$enabled")
    }

    @JavascriptInterface
    fun isSoundEnabled(): Boolean = uiSfx.isEnabled()

    @JavascriptInterface
    fun play(kind: String?) {
        val mapped = when (kind?.lowercase()?.trim().orEmpty()) {
            "primary", "success", "coin" -> UiSfx.Kind.PRIMARY
            "toggleon", "toggle_on" -> UiSfx.Kind.TOGGLE_ON
            "toggleoff", "toggle_off" -> UiSfx.Kind.TOGGLE_OFF
            "error", "reject" -> UiSfx.Kind.ERROR
            else -> UiSfx.Kind.TAP
        }
        uiSfx.play(mapped)
    }

    companion object {
        private const val TAG = "AndroidSfx"
    }
}
