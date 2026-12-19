// ============================================================================
// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/1815c6081126
// See LICENSE and NOTICE in the repository root.
// ============================================================================

package com.moonknight.nrfwtrainer

import android.Manifest
import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Bundle
import android.view.HapticFeedbackConstants
import android.view.View
import android.widget.ImageButton
import android.widget.Toast
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.core.content.ContextCompat
import androidx.core.view.ViewCompat
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import com.google.android.material.button.MaterialButton
import com.google.zxing.BarcodeFormat
import com.journeyapps.barcodescanner.BarcodeCallback
import com.journeyapps.barcodescanner.BarcodeResult
import com.journeyapps.barcodescanner.DecoratedBarcodeView
import com.journeyapps.barcodescanner.DefaultDecoderFactory

/**
 * Embedded ZXing QR Code scanner parsing NRFW connect URLs:
 *   http://<ip>:<port>/?pin=<pin>&ips=<alt1>,<alt2>
 *
 * Edge-to-edge safe-area & punch-hole display cutout aware.
 */
class QrScanActivity : AppCompatActivity() {
    private lateinit var barcodeView: DecoratedBarcodeView
    private var torchEnabled = false
    private var handledResult = false

    private val cameraPermissionLauncher = registerForActivityResult(
        ActivityResultContracts.RequestPermission()
    ) { granted ->
        if (granted) {
            startScanning()
        } else {
            Toast.makeText(this, R.string.err_camera_denied, Toast.LENGTH_LONG).show()
            finish()
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        WindowCompat.setDecorFitsSystemWindows(window, false)
        setContentView(R.layout.activity_qr_scan)

        barcodeView = findViewById(R.id.barcodeScanner)
        barcodeView.barcodeView.decoderFactory = DefaultDecoderFactory(listOf(BarcodeFormat.QR_CODE))
        barcodeView.setStatusText("")

        val overlayTop = findViewById<View>(R.id.qrOverlayTop)
        val overlayBottom = findViewById<View>(R.id.qrOverlayBottom)
        val root = findViewById<View>(R.id.qrRoot)
        val padH = dpToPx(16)
        val padTopBase = dpToPx(12)
        val padBotBase = dpToPx(20)

        ViewCompat.setOnApplyWindowInsetsListener(root) { _, insets ->
            val bars = insets.getInsets(
                WindowInsetsCompat.Type.systemBars() or WindowInsetsCompat.Type.displayCutout()
            )
            overlayTop.setPadding(padH + bars.left, padTopBase + bars.top, padH + bars.right, dpToPx(12))
            overlayBottom.setPadding(padH + bars.left, dpToPx(18), padH + bars.right, padBotBase + bars.bottom)
            WindowInsetsCompat.CONSUMED
        }

        findViewById<ImageButton>(R.id.btnQrCloseTop).setOnClickListener { v ->
            v.performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP)
            finish()
        }
        findViewById<MaterialButton>(R.id.btnQrCancel).setOnClickListener { v ->
            v.performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP)
            finish()
        }
        findViewById<MaterialButton>(R.id.btnQrTorch).setOnClickListener { v ->
            v.performHapticFeedback(HapticFeedbackConstants.CONTEXT_CLICK)
            torchEnabled = !torchEnabled
            if (torchEnabled) barcodeView.setTorchOn() else barcodeView.setTorchOff()
        }

        if (ContextCompat.checkSelfPermission(this, Manifest.permission.CAMERA) ==
            PackageManager.PERMISSION_GRANTED
        ) {
            startScanning()
        } else {
            cameraPermissionLauncher.launch(Manifest.permission.CAMERA)
        }
    }

    private fun startScanning() {
        barcodeView.decodeContinuous(object : BarcodeCallback {
            override fun barcodeResult(result: BarcodeResult?) {
                if (handledResult) return
                val raw = result?.text?.trim().orEmpty()
                if (raw.isEmpty()) return
                val parsed = parseConnectPayload(raw)
                if (parsed != null) {
                    handledResult = true
                    barcodeView.pause()
                    val data = Intent().apply {
                        putExtra(EXTRA_HOST, parsed.host)
                        putExtra(EXTRA_PORT, parsed.port)
                        putExtra(EXTRA_PIN, parsed.pin)
                        putStringArrayListExtra(EXTRA_ALT_HOSTS, ArrayList(parsed.altHosts))
                    }
                    setResult(RESULT_OK, data)
                    finish()
                } else {
                    Toast.makeText(this@QrScanActivity, R.string.err_qr_invalid, Toast.LENGTH_SHORT).show()
                }
            }
        })
        barcodeView.resume()
    }

    override fun onResume() {
        super.onResume()
        if (!handledResult && ContextCompat.checkSelfPermission(this, Manifest.permission.CAMERA) ==
            PackageManager.PERMISSION_GRANTED
        ) {
            barcodeView.resume()
        }
    }

    override fun onPause() {
        barcodeView.pause()
        super.onPause()
    }

    private fun dpToPx(dp: Int): Int {
        return (dp * resources.displayMetrics.density).toInt()
    }

    companion object {
        const val EXTRA_HOST = "extra_host"
        const val EXTRA_PORT = "extra_port"
        const val EXTRA_PIN = "extra_pin"
        const val EXTRA_ALT_HOSTS = "extra_alt_hosts"

        data class ParsedEndpoint(
            val host: String,
            val port: Int,
            val pin: String,
            val altHosts: List<String>
        )

        fun parseConnectPayload(raw: String): ParsedEndpoint? {
            val trimmed = raw.trim()
            if (trimmed.isEmpty()) return null

            val candidate = if (trimmed.startsWith("http://", true) || trimmed.startsWith("https://", true)) {
                trimmed
            } else {
                "http://$trimmed"
            }
            return try {
                val uri = Uri.parse(candidate)
                val host = uri.host?.trim().orEmpty()
                if (host.isEmpty()) return null
                val port = if (uri.port in 1..65535) uri.port else Provenance.DEFAULT_PORT
                val pin = uri.getQueryParameter("pin")?.trim().orEmpty()
                val ipsParam = uri.getQueryParameter("ips")?.trim().orEmpty()
                val alts = LinkedHashSet<String>()
                if (ipsParam.isNotEmpty()) {
                    for (token in ipsParam.split(',')) {
                        val alt = token.trim()
                        if (alt.isNotEmpty() && !alt.equals(host, ignoreCase = true)) {
                            alts.add(alt)
                        }
                    }
                }
                ParsedEndpoint(host = host, port = port, pin = pin, altHosts = alts.toList())
            } catch (_: Exception) {
                null
            }
        }
    }
}
