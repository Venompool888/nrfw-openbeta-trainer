// ============================================================================
// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/1815c6081126
// See LICENSE and NOTICE in the repository root.
// ============================================================================

package com.moonknight.nrfwtrainer

import android.app.Activity
import android.os.Build
import android.view.HapticFeedbackConstants
import android.view.View
import android.view.WindowManager
import android.webkit.JavascriptInterface

/**
 * Native bridge exposed to the embedded mobile web app as window.AndroidBridge.
 */
class AndroidBridge(
    private val activity: Activity,
    private val hapticTargetView: View,
    private val onOpenHub: () -> Unit,
    private val connectedHostProvider: () -> String
) {
    @JavascriptInterface
    fun isAndroidApp(): Boolean = true

    @JavascriptInterface
    fun haptic(type: String?) {
        val kind = type?.lowercase()?.trim().orEmpty()
        activity.runOnUiThread {
            val constant = when (kind) {
                "success", "confirm" -> {
                    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                        HapticFeedbackConstants.CONFIRM
                    } else {
                        HapticFeedbackConstants.LONG_PRESS
                    }
                }
                "toggle" -> {
                    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE) {
                        HapticFeedbackConstants.TOGGLE_ON
                    } else {
                        HapticFeedbackConstants.CLOCK_TICK
                    }
                }
                "error", "reject" -> {
                    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                        HapticFeedbackConstants.REJECT
                    } else {
                        HapticFeedbackConstants.LONG_PRESS
                    }
                }
                else -> HapticFeedbackConstants.VIRTUAL_KEY
            }
            hapticTargetView.performHapticFeedback(
                constant,
                HapticFeedbackConstants.FLAG_IGNORE_GLOBAL_SETTING
            )
        }
    }

    @JavascriptInterface
    fun keepScreenOn(enabled: Boolean) {
        activity.runOnUiThread {
            if (enabled) {
                activity.window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
            } else {
                activity.window.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
            }
        }
    }

    @JavascriptInterface
    fun openConnectionHub() {
        activity.runOnUiThread { onOpenHub() }
    }

    @JavascriptInterface
    fun getConnectedHost(): String = connectedHostProvider()

    @JavascriptInterface
    fun getVersionName(): String = BuildConfig.VERSION_NAME
}
