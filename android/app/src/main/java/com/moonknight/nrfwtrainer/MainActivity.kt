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

import android.annotation.SuppressLint
import android.content.Intent
import android.graphics.Color
import android.net.Uri
import android.os.Bundle
import android.view.LayoutInflater
import android.view.View
import android.view.ViewGroup
import android.view.WindowManager
import android.webkit.WebSettings
import android.webkit.WebView
import android.widget.ImageButton
import android.widget.ProgressBar
import android.widget.TextView
import android.widget.Toast
import androidx.activity.OnBackPressedCallback
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.core.view.ViewCompat
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.recyclerview.widget.LinearLayoutManager
import androidx.recyclerview.widget.RecyclerView
import com.google.android.material.button.MaterialButton
import com.google.android.material.materialswitch.MaterialSwitch
import com.google.android.material.textfield.TextInputEditText
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URL
import java.util.concurrent.CountDownLatch
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicReference

/**
 * Main entry activity hosting both:
 *   1. Native Material Design 3 + Dark Painterly LAN / VPN Connection Hub (dual mDNS)
 *   2. Embedded Trainer WebView serving bundled web/mobile and NPAK assets locally
 */
class MainActivity : AppCompatActivity() {

    private lateinit var store: ConnectionStore
    private lateinit var lanDiscovery: LanDiscovery
    private lateinit var npakReader: NpakReader
    private lateinit var uiSfx: UiSfx

    private lateinit var hubContainer: View
    private lateinit var hubContent: View
    private lateinit var webContainer: View
    private lateinit var webView: WebView
    private lateinit var webErrorOverlay: View
    private lateinit var tvWebErrorBody: TextView

    private lateinit var versionMismatchOverlay: View
    private lateinit var tvMismatchMobileVer: TextView
    private lateinit var tvMismatchMobileBadge: TextView
    private lateinit var tvMismatchTrainerVer: TextView
    private lateinit var tvMismatchTrainerBadge: TextView
    private lateinit var tvMismatchTarget: TextView
    private lateinit var tvMismatchGuidance: TextView

    private lateinit var progressScan: ProgressBar
    private lateinit var tvScanStatus: TextView
    private lateinit var cardEmptyDiscovered: View
    private lateinit var tvEmptyRecent: TextView

    private lateinit var etHost: TextInputEditText
    private lateinit var etPort: TextInputEditText
    private lateinit var etPin: TextInputEditText
    private lateinit var swAutoConnect: MaterialSwitch

    private lateinit var discoveredAdapter: DiscoveredAdapter
    private lateinit var recentAdapter: RecentAdapter

    private val probeExecutor = Executors.newCachedThreadPool { r ->
        Thread(r, "nrfw-probe").apply { isDaemon = true }
    }

    private var activeApiBase: String = ""
    private var activePin: String = ""
    private var activeHostLabel: String = ""
    private var inWebViewMode: Boolean = false
    private var autoConnectAttempted: Boolean = false
    private var webViewInitialized: Boolean = false
    private var probingInFlight: Boolean = false
    private var pendingMismatchTarget: PendingTarget? = null

    private data class PendingTarget(
        val host: String,
        val port: Int,
        val pin: String,
        val label: String
    )

    private data class ApiProbeResult(
        val reachable: Boolean,
        val serverVersion: String
    )

    private val qrLauncher = registerForActivityResult(
        ActivityResultContracts.StartActivityForResult()
    ) { result ->
        if (result.resultCode == RESULT_OK && result.data != null) {
            val host = result.data!!.getStringExtra(QrScanActivity.EXTRA_HOST).orEmpty()
            val port = result.data!!.getIntExtra(QrScanActivity.EXTRA_PORT, Provenance.DEFAULT_PORT)
            val pin = result.data!!.getStringExtra(QrScanActivity.EXTRA_PIN).orEmpty()
            val alts = result.data!!.getStringArrayListExtra(QrScanActivity.EXTRA_ALT_HOSTS).orEmpty()
            if (host.isNotBlank()) {
                probeAndConnect(host, alts, port, pin, host)
            }
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        WindowCompat.setDecorFitsSystemWindows(window, false)
        setContentView(R.layout.activity_main)

        store = ConnectionStore(this)
        uiSfx = UiSfx(this, store)
        npakReader = NpakReader(this)
        lanDiscovery = LanDiscovery(this)

        bindViews()
        setupInsets()
        setupHubLists()
        setupActions()
        setupBackNavigation()
        refreshRecentList()
        prefillLastConnection()

        lanDiscovery.onScanningChanged = { isScanning ->
            progressScan.visibility = if (isScanning) View.VISIBLE else View.GONE
            tvScanStatus.text = if (isScanning) {
                getString(R.string.scanning_lan)
            } else {
                "mDNS · _nrfw-trainer._tcp"
            }
        }

        lanDiscovery.onUpdate = { pcs ->
            discoveredAdapter.submit(pcs)
            cardEmptyDiscovered.visibility = if (pcs.isEmpty()) View.VISIBLE else View.GONE
            maybeAutoConnectFromDiscovery(pcs)
        }

        if (savedInstanceState == null && store.autoConnect) {
            val recent = store.getRecentConnections().firstOrNull()
            if (recent != null) {
                autoConnectAttempted = true
                connectTo(recent.host, recent.port, recent.pin, recent.label)
            }
        }
    }

    private fun bindViews() {
        hubContainer = findViewById(R.id.hubContainer)
        hubContent = findViewById(R.id.hubContent)
        webContainer = findViewById(R.id.webContainer)
        webView = findViewById(R.id.webView)
        webErrorOverlay = findViewById(R.id.webErrorOverlay)
        tvWebErrorBody = findViewById(R.id.tvWebErrorBody)

        versionMismatchOverlay = findViewById(R.id.versionMismatchOverlay)
        tvMismatchMobileVer = findViewById(R.id.tvMismatchMobileVer)
        tvMismatchMobileBadge = findViewById(R.id.tvMismatchMobileBadge)
        tvMismatchTrainerVer = findViewById(R.id.tvMismatchTrainerVer)
        tvMismatchTrainerBadge = findViewById(R.id.tvMismatchTrainerBadge)
        tvMismatchTarget = findViewById(R.id.tvMismatchTarget)
        tvMismatchGuidance = findViewById(R.id.tvMismatchGuidance)

        progressScan = findViewById(R.id.progressScan)
        tvScanStatus = findViewById(R.id.tvScanStatus)
        cardEmptyDiscovered = findViewById(R.id.cardEmptyDiscovered)
        tvEmptyRecent = findViewById(R.id.tvEmptyRecent)

        etHost = findViewById(R.id.etHost)
        etPort = findViewById(R.id.etPort)
        etPin = findViewById(R.id.etPin)
        swAutoConnect = findViewById(R.id.swAutoConnect)
        swAutoConnect.isChecked = store.autoConnect

        findViewById<TextView>(R.id.tvVersionBadge).text = "v${BuildConfig.VERSION_NAME}"
    }

    private fun setupInsets() {
        val basePadH = dpToPx(18)
        val basePadTop = dpToPx(14)
        val basePadBottom = dpToPx(28)

        ViewCompat.setOnApplyWindowInsetsListener(hubContent) { v, insets ->
            val bars = insets.getInsets(
                WindowInsetsCompat.Type.systemBars() or WindowInsetsCompat.Type.displayCutout()
            )
            v.setPadding(
                basePadH + bars.left,
                basePadTop + bars.top,
                basePadH + bars.right,
                basePadBottom + bars.bottom
            )
            WindowInsetsCompat.CONSUMED
        }

        // Pad webContainer natively and consume insets so WebView never double-pads
        // or overlaps Samsung SM-S948B punch-hole camera, status bar, or gesture bar.
        ViewCompat.setOnApplyWindowInsetsListener(webContainer) { v, insets ->
            val bars = insets.getInsets(
                WindowInsetsCompat.Type.systemBars() or WindowInsetsCompat.Type.displayCutout()
            )
            v.setPadding(bars.left, bars.top, bars.right, bars.bottom)
            WindowInsetsCompat.CONSUMED
        }

        val errPad = dpToPx(28)
        ViewCompat.setOnApplyWindowInsetsListener(webErrorOverlay) { v, insets ->
            val bars = insets.getInsets(
                WindowInsetsCompat.Type.systemBars() or WindowInsetsCompat.Type.displayCutout()
            )
            v.setPadding(errPad + bars.left, errPad + bars.top, errPad + bars.right, errPad + bars.bottom)
            WindowInsetsCompat.CONSUMED
        }

        ViewCompat.setOnApplyWindowInsetsListener(versionMismatchOverlay) { v, insets ->
            val bars = insets.getInsets(
                WindowInsetsCompat.Type.systemBars() or WindowInsetsCompat.Type.displayCutout()
            )
            v.setPadding(bars.left, bars.top, bars.right, bars.bottom)
            WindowInsetsCompat.CONSUMED
        }
    }

    private fun setupHubLists() {
        val rvDiscovered = findViewById<RecyclerView>(R.id.rvDiscovered)
        discoveredAdapter = DiscoveredAdapter(uiSfx) { pc ->
            val pin = if (pc.pinRequired) {
                store.getRecentConnections().firstOrNull {
                    (it.host == pc.ip || pc.altIps.contains(it.host)) && it.port == pc.port
                }?.pin ?: etPin.text?.toString()?.trim().orEmpty()
            } else {
                ""
            }
            if (pc.altIps.isNotEmpty()) {
                probeAndConnect(pc.ip, pc.altIps, pc.port, pin, pc.hostName)
            } else {
                connectTo(pc.ip, pc.port, pin, pc.hostName)
            }
        }
        rvDiscovered.layoutManager = LinearLayoutManager(this)
        rvDiscovered.adapter = discoveredAdapter

        val rvRecent = findViewById<RecyclerView>(R.id.rvRecent)
        recentAdapter = RecentAdapter(
            uiSfx = uiSfx,
            onSelect = { conn -> connectTo(conn.host, conn.port, conn.pin, conn.label) },
            onDelete = { conn ->
                store.removeConnection(conn)
                refreshRecentList()
            }
        )
        rvRecent.layoutManager = LinearLayoutManager(this)
        rvRecent.adapter = recentAdapter
    }

    private fun setupActions() {
        findViewById<MaterialButton>(R.id.btnScanQr).setOnClickListener { view ->
            uiSfx.playPrimary(view)
            qrLauncher.launch(Intent(this, QrScanActivity::class.java))
        }

        findViewById<MaterialButton>(R.id.btnRescan).setOnClickListener { view ->
            uiSfx.playTap(view)
            lanDiscovery.triggerScan()
        }

        swAutoConnect.setOnCheckedChangeListener { buttonView, checked ->
            if (buttonView.isPressed) {
                uiSfx.playToggle(buttonView, checked)
            }
            store.autoConnect = checked
        }

        findViewById<MaterialButton>(R.id.btnConnectManual).setOnClickListener { view ->
            val host = etHost.text?.toString()?.trim().orEmpty()
            val portRaw = etPort.text?.toString()?.trim().orEmpty()
            val pin = etPin.text?.toString()?.trim().orEmpty()
            if (host.isEmpty()) {
                uiSfx.playError(view)
                Toast.makeText(this, R.string.err_invalid_host, Toast.LENGTH_SHORT).show()
                return@setOnClickListener
            }
            val port = portRaw.toIntOrNull()
            if (port == null || port !in 1..65535) {
                uiSfx.playError(view)
                Toast.makeText(this, R.string.err_invalid_port, Toast.LENGTH_SHORT).show()
                return@setOnClickListener
            }
            uiSfx.playPrimary(view)
            connectTo(host, port, pin, host)
        }

        findViewById<MaterialButton>(R.id.btnWebBackHub).setOnClickListener { view ->
            uiSfx.playTap(view)
            showConnectionHub()
        }

        findViewById<MaterialButton>(R.id.btnWebRetry).setOnClickListener { view ->
            uiSfx.playPrimary(view)
            webErrorOverlay.visibility = View.GONE
            loadTrainerWebView()
        }

        findViewById<MaterialButton>(R.id.btnMismatchQuark).setOnClickListener { view ->
            uiSfx.playTap(view)
            openExternalUrl(Provenance.QUARK_TRAINER_URL)
        }

        findViewById<MaterialButton>(R.id.btnMismatchGithub).setOnClickListener { view ->
            uiSfx.playTap(view)
            openExternalUrl("${Provenance.GITHUB_URL}/releases/latest")
        }

        findViewById<MaterialButton>(R.id.btnMismatchRecheck).setOnClickListener { view ->
            uiSfx.playPrimary(view)
            val target = pendingMismatchTarget
            if (target != null) {
                connectTo(target.host, target.port, target.pin, target.label, fromRecheck = true)
            } else {
                hideVersionMismatchOverlay()
                showConnectionHub()
            }
        }

        findViewById<MaterialButton>(R.id.btnMismatchBackHub).setOnClickListener { view ->
            uiSfx.playTap(view)
            hideVersionMismatchOverlay()
            showConnectionHub()
        }
    }

    private fun openExternalUrl(url: String) {
        try {
            startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(url)))
        } catch (_: Exception) {
        }
    }

    private fun setupBackNavigation() {
        onBackPressedDispatcher.addCallback(this, object : OnBackPressedCallback(true) {
            override fun handleOnBackPressed() {
                if (versionMismatchOverlay.visibility == View.VISIBLE) {
                    hideVersionMismatchOverlay()
                    showConnectionHub()
                } else if (inWebViewMode) {
                    if (webView.canGoBack()) {
                        webView.goBack()
                    } else {
                        showConnectionHub()
                    }
                } else {
                    isEnabled = false
                    onBackPressedDispatcher.onBackPressed()
                }
            }
        })
    }

    private fun prefillLastConnection() {
        val last = store.getRecentConnections().firstOrNull() ?: return
        etHost.setText(last.host)
        etPort.setText(last.port.toString())
        etPin.setText(last.pin)
    }

    private fun refreshRecentList() {
        val items = store.getRecentConnections()
        recentAdapter.submit(items)
        tvEmptyRecent.visibility = if (items.isEmpty()) View.VISIBLE else View.GONE
    }

    private fun maybeAutoConnectFromDiscovery(pcs: List<DiscoveredPc>) {
        if (!store.autoConnect || autoConnectAttempted || inWebViewMode || pcs.isEmpty()) return
        val first = pcs.first()
        autoConnectAttempted = true
        if (first.altIps.isNotEmpty()) {
            probeAndConnect(first.ip, first.altIps, first.port, "", first.hostName)
        } else {
            connectTo(first.ip, first.port, "", first.hostName)
        }
    }

    /**
     * Probes primary + alternate LAN/VPN IPs in parallel (2.5s timeout) and connects
     * immediately to the fastest reachable endpoint.
     */
    private fun probeAndConnect(
        primaryHost: String,
        altHosts: List<String>,
        port: Int,
        pin: String,
        label: String
    ) {
        val candidates = LinkedHashSet<String>()
        val cleanPrimary = cleanHost(primaryHost)
        if (cleanPrimary.isNotEmpty()) candidates.add(cleanPrimary)
        for (alt in altHosts) {
            val cleaned = cleanHost(alt)
            if (cleaned.isNotEmpty()) candidates.add(cleaned)
        }
        if (candidates.isEmpty()) return
        if (candidates.size == 1) {
            connectTo(candidates.first(), port, pin, label)
            return
        }
        if (probingInFlight) return
        probingInFlight = true
        Toast.makeText(this, R.string.probing_endpoints, Toast.LENGTH_SHORT).show()

        probeExecutor.execute {
            val winner = AtomicReference<Pair<String, ApiProbeResult>?>(null)
            val latch = CountDownLatch(1)
            val remaining = java.util.concurrent.atomic.AtomicInteger(candidates.size)

            for (ip in candidates) {
                probeExecutor.execute {
                    val res = fetchApiInfo(ip, port, PROBE_TIMEOUT_MS)
                    if (res.reachable && winner.compareAndSet(null, ip to res)) {
                        latch.countDown()
                    } else if (remaining.decrementAndGet() == 0) {
                        latch.countDown()
                    }
                }
            }

            try {
                latch.await(PROBE_TIMEOUT_MS + 200L, TimeUnit.MILLISECONDS)
            } catch (_: InterruptedException) {
            }

            val chosen = winner.get()
            runOnUiThread {
                probingInFlight = false
                if (!isFinishing && !isDestroyed) {
                    if (chosen != null) {
                        handleProbeOutcome(chosen.first, port, pin, label, chosen.second, fromRecheck = false)
                    } else {
                        Toast.makeText(this, R.string.probe_fallback, Toast.LENGTH_SHORT).show()
                        connectTo(candidates.first(), port, pin, label)
                    }
                }
            }
        }
    }

    private fun fetchApiInfo(host: String, port: Int, timeoutMs: Int): ApiProbeResult {
        var conn: HttpURLConnection? = null
        return try {
            val url = URL("http://$host:$port/api/info")
            conn = (url.openConnection() as HttpURLConnection).apply {
                requestMethod = "GET"
                connectTimeout = timeoutMs
                readTimeout = timeoutMs
                useCaches = false
            }
            val code = conn.responseCode
            if (code in 200..299) {
                val body = conn.inputStream.bufferedReader(Charsets.UTF_8).use { it.readText() }
                val ver = try {
                    JSONObject(body).optString("version", "").trim()
                } catch (_: Exception) {
                    ""
                }
                ApiProbeResult(reachable = true, serverVersion = ver)
            } else {
                ApiProbeResult(reachable = false, serverVersion = "")
            }
        } catch (_: Exception) {
            ApiProbeResult(reachable = false, serverVersion = "")
        } finally {
            try {
                conn?.disconnect()
            } catch (_: Exception) {
            }
        }
    }

    private fun handleProbeOutcome(
        host: String,
        port: Int,
        pin: String,
        label: String,
        probe: ApiProbeResult,
        fromRecheck: Boolean
    ) {
        if (probe.reachable) {
            val check = VersionCompat.check(BuildConfig.VERSION_NAME, probe.serverVersion)
            if (!check.compatible) {
                pendingMismatchTarget = PendingTarget(host, port, pin, label)
                if (fromRecheck) {
                    Toast.makeText(this, R.string.toast_version_still_mismatch, Toast.LENGTH_SHORT).show()
                }
                showVersionMismatchOverlay(check)
                return
            }
        }
        pendingMismatchTarget = null
        hideVersionMismatchOverlay()
        proceedToWebView(host, port, pin, label)
    }

    private fun showVersionMismatchOverlay(check: VersionCheckResult) {
        val mobileVer = if (check.mobileVersion.isNotEmpty()) "v${check.mobileVersion}" else getString(R.string.version_unknown)
        val trainerVer = if (check.trainerVersion.isNotEmpty()) "v${check.trainerVersion}" else getString(R.string.version_unknown)
        val targetVer = if (check.targetVersion.isNotEmpty()) "v${check.targetVersion}" else "相同最新版"

        tvMismatchMobileVer.text = mobileVer
        tvMismatchTrainerVer.text = trainerVer

        when (check.outdatedSide) {
            OutdatedSide.MOBILE -> {
                tvMismatchMobileBadge.text = getString(R.string.status_outdated_upgrade)
                tvMismatchMobileBadge.setBackgroundResource(R.color.nrfw_danger_bg)
                tvMismatchMobileBadge.setTextColor(getColor(R.color.nrfw_text))
                tvMismatchTrainerBadge.text = getString(R.string.status_newer_side)
                tvMismatchTrainerBadge.setBackgroundResource(R.color.nrfw_gold_container)
                tvMismatchTrainerBadge.setTextColor(getColor(R.color.nrfw_gold))
                tvMismatchTarget.text = "请升级【手机端】至 $targetVer"
                tvMismatchGuidance.text = "检测到手机伴侣 ($mobileVer) 低于电脑修改器 ($trainerVer)，已禁止连接使用。请从下方渠道下载安装新版 Android 伴侣 APK ($targetVer)，再点击「升级完成后重新检测」。"
            }
            OutdatedSide.TRAINER -> {
                tvMismatchMobileBadge.text = getString(R.string.status_newer_side)
                tvMismatchMobileBadge.setBackgroundResource(R.color.nrfw_gold_container)
                tvMismatchMobileBadge.setTextColor(getColor(R.color.nrfw_gold))
                tvMismatchTrainerBadge.text = getString(R.string.status_outdated_upgrade)
                tvMismatchTrainerBadge.setBackgroundResource(R.color.nrfw_danger_bg)
                tvMismatchTrainerBadge.setTextColor(getColor(R.color.nrfw_text))
                tvMismatchTarget.text = "请升级【电脑端修改器】至 $targetVer"
                tvMismatchGuidance.text = "检测到电脑修改器 ($trainerVer) 低于手机伴侣 ($mobileVer)，已禁止连接使用。请在电脑上下载并启动新版修改器 ($targetVer)，再点击「升级完成后重新检测」。"
            }
            else -> {
                tvMismatchMobileBadge.text = getString(R.string.status_verify_version)
                tvMismatchMobileBadge.setBackgroundResource(R.color.nrfw_danger_bg)
                tvMismatchMobileBadge.setTextColor(getColor(R.color.nrfw_text))
                tvMismatchTrainerBadge.text = getString(R.string.status_verify_version)
                tvMismatchTrainerBadge.setBackgroundResource(R.color.nrfw_danger_bg)
                tvMismatchTrainerBadge.setTextColor(getColor(R.color.nrfw_text))
                tvMismatchTarget.text = "请将两端更新至相同最新版"
                tvMismatchGuidance.text = "无法自动判定新旧顺序（手机端 $mobileVer / 修改器 $trainerVer）。请从官方渠道下载同一版本的 EXE 和 APK。"
            }
        }

        uiSfx.playError(versionMismatchOverlay)
        lanDiscovery.stop()
        versionMismatchOverlay.visibility = View.VISIBLE
    }

    private fun hideVersionMismatchOverlay() {
        versionMismatchOverlay.visibility = View.GONE
    }

    private fun cleanHost(raw: String): String {
        return raw.removePrefix("http://")
            .removePrefix("https://")
            .substringBefore('/')
            .substringBefore('?')
            .trim()
    }

    private fun connectTo(host: String, port: Int, pin: String, label: String, fromRecheck: Boolean = false) {
        val cleaned = cleanHost(host)
        if (cleaned.isEmpty()) return
        if (probingInFlight) return
        probingInFlight = true
        Toast.makeText(this, R.string.toast_version_checking, Toast.LENGTH_SHORT).show()

        probeExecutor.execute {
            val probe = fetchApiInfo(cleaned, port, PROBE_TIMEOUT_MS)
            runOnUiThread {
                probingInFlight = false
                if (!isFinishing && !isDestroyed) {
                    handleProbeOutcome(cleaned, port, pin, label, probe, fromRecheck)
                }
            }
        }
    }

    private fun proceedToWebView(cleaned: String, port: Int, pin: String, label: String) {
        activeApiBase = "http://$cleaned:$port"
        activePin = pin
        activeHostLabel = "$cleaned:$port"

        store.recordConnection(SavedConnection(cleaned, port, pin, label.ifBlank { cleaned }))
        refreshRecentList()

        etHost.setText(cleaned)
        etPort.setText(port.toString())
        etPin.setText(pin)

        showWebView()
    }

    @SuppressLint("SetJavaScriptEnabled")
    private fun ensureWebViewInitialized() {
        if (webViewInitialized) return
        webViewInitialized = true

        webView.setBackgroundColor(Color.parseColor("#12100E"))
        webView.isHapticFeedbackEnabled = true
        with(webView.settings) {
            javaScriptEnabled = true
            domStorageEnabled = true
            @Suppress("DEPRECATION")
            databaseEnabled = true
            allowFileAccess = false
            allowContentAccess = false
            mixedContentMode = WebSettings.MIXED_CONTENT_ALWAYS_ALLOW
            mediaPlaybackRequiresUserGesture = false
            cacheMode = WebSettings.LOAD_DEFAULT
            useWideViewPort = true
            loadWithOverviewMode = true
            setSupportZoom(false)
            builtInZoomControls = false
            displayZoomControls = false
            textZoom = 100
        }

        webView.addJavascriptInterface(
            AndroidBridge(
                activity = this,
                hapticTargetView = webView,
                onOpenHub = { showConnectionHub() },
                connectedHostProvider = { activeHostLabel }
            ),
            "AndroidBridge"
        )

        webView.addJavascriptInterface(
            AndroidSfxBridge(
                activity = this,
                hapticTargetView = webView,
                uiSfx = uiSfx
            ),
            "AndroidSfx"
        )

        webView.webViewClient = TrainerWebViewClient(
            context = this,
            npakReader = npakReader,
            apiBaseProvider = { activeApiBase },
            pinProvider = { activePin },
            onMainFrameError = { msg ->
                runOnUiThread {
                    tvWebErrorBody.text = "${getString(R.string.err_webview_body)}\n($msg)"
                    webErrorOverlay.visibility = View.VISIBLE
                }
            }
        )
    }

    private fun showWebView() {
        inWebViewMode = true
        lanDiscovery.stop()
        hubContainer.visibility = View.GONE
        webContainer.visibility = View.VISIBLE
        webErrorOverlay.visibility = View.GONE
        ensureWebViewInitialized()
        loadTrainerWebView()
    }

    private fun loadTrainerWebView() {
        val url = "${Provenance.VIRTUAL_ORIGIN}/mobile/index.html"
        webView.clearHistory()
        webView.loadUrl(url)
    }

    private fun showConnectionHub() {
        inWebViewMode = false
        webErrorOverlay.visibility = View.GONE
        webContainer.visibility = View.GONE
        hubContainer.visibility = View.VISIBLE
        window.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        lanDiscovery.startPeriodicScan()
    }

    override fun onResume() {
        super.onResume()
        if (!inWebViewMode) {
            lanDiscovery.startPeriodicScan()
        } else {
            webView.onResume()
        }
    }

    override fun onPause() {
        lanDiscovery.stop()
        if (webViewInitialized) {
            webView.onPause()
        }
        super.onPause()
    }

    override fun onDestroy() {
        lanDiscovery.release()
        uiSfx.release()
        probeExecutor.shutdownNow()
        if (webViewInitialized) {
            webView.destroy()
        }
        super.onDestroy()
    }

    private fun dpToPx(dp: Int): Int = (dp * resources.displayMetrics.density).toInt()

    companion object {
        private const val PROBE_TIMEOUT_MS = 2500
    }

    // ==================== Adapters ====================

    private class DiscoveredAdapter(
        private val uiSfx: UiSfx,
        private val onConnect: (DiscoveredPc) -> Unit
    ) : RecyclerView.Adapter<DiscoveredAdapter.Holder>() {

        private var items: List<DiscoveredPc> = emptyList()

        fun submit(list: List<DiscoveredPc>) {
            items = list
            notifyDataSetChanged()
        }

        override fun onCreateViewHolder(parent: ViewGroup, viewType: Int): Holder {
            val view = LayoutInflater.from(parent.context)
                .inflate(R.layout.item_discovered_pc, parent, false)
            return Holder(view)
        }

        override fun onBindViewHolder(holder: Holder, position: Int) {
            val pc = items[position]
            val ctx = holder.itemView.context
            holder.tvHost.text = pc.hostName
            val extraCount = pc.altIps.size
            val verDisplay = if (pc.version.isNotBlank()) "v${pc.version}" else ctx.getString(R.string.version_unknown)
            holder.tvEndpoint.text = if (extraCount > 0) {
                "${pc.ip}:${pc.port} (+$extraCount) · $verDisplay"
            } else {
                "${pc.ip}:${pc.port} · $verDisplay"
            }
            val compat = VersionCompat.check(BuildConfig.VERSION_NAME, pc.version)
            if (!compat.compatible) {
                holder.tvVersionMismatch.visibility = View.VISIBLE
                holder.tvVersionMismatch.text = when (compat.outdatedSide) {
                    OutdatedSide.MOBILE -> ctx.getString(R.string.badge_upgrade_mobile)
                    OutdatedSide.TRAINER -> ctx.getString(R.string.badge_upgrade_trainer)
                    else -> ctx.getString(R.string.badge_version_mismatch)
                }
            } else {
                holder.tvVersionMismatch.visibility = View.GONE
            }
            holder.viewDot.setBackgroundResource(
                if (pc.connected) R.drawable.bg_status_dot_online else R.drawable.bg_status_dot_waiting
            )
            holder.tvStatus.text = if (pc.connected) {
                ctx.getString(R.string.badge_online)
            } else {
                ctx.getString(R.string.badge_waiting)
            }
            holder.tvLan.visibility = if (pc.hasLan || !pc.hasVpn) View.VISIBLE else View.GONE
            holder.tvVpn.visibility = if (pc.hasVpn) View.VISIBLE else View.GONE
            holder.tvPin.text = if (pc.pinRequired) {
                ctx.getString(R.string.badge_pin)
            } else {
                ctx.getString(R.string.badge_open)
            }
            holder.itemView.setOnClickListener { view ->
                uiSfx.playTap(view)
                onConnect(pc)
            }
            holder.btnConnect.setOnClickListener { view ->
                uiSfx.playPrimary(view)
                onConnect(pc)
            }
        }

        override fun getItemCount(): Int = items.size

        class Holder(v: View) : RecyclerView.ViewHolder(v) {
            val tvHost: TextView = v.findViewById(R.id.tvPcHost)
            val tvEndpoint: TextView = v.findViewById(R.id.tvPcEndpoint)
            val viewDot: View = v.findViewById(R.id.viewStatusDot)
            val tvStatus: TextView = v.findViewById(R.id.tvStatusBadge)
            val tvLan: TextView = v.findViewById(R.id.tvLanBadge)
            val tvVpn: TextView = v.findViewById(R.id.tvVpnBadge)
            val tvPin: TextView = v.findViewById(R.id.tvPinBadge)
            val tvVersionMismatch: TextView = v.findViewById(R.id.tvVersionMismatchBadge)
            val btnConnect: MaterialButton = v.findViewById(R.id.btnCardConnect)
        }
    }

    private class RecentAdapter(
        private val uiSfx: UiSfx,
        private val onSelect: (SavedConnection) -> Unit,
        private val onDelete: (SavedConnection) -> Unit
    ) : RecyclerView.Adapter<RecentAdapter.Holder>() {

        private var items: List<SavedConnection> = emptyList()

        fun submit(list: List<SavedConnection>) {
            items = list
            notifyDataSetChanged()
        }

        override fun onCreateViewHolder(parent: ViewGroup, viewType: Int): Holder {
            val view = LayoutInflater.from(parent.context)
                .inflate(R.layout.item_recent_connection, parent, false)
            return Holder(view)
        }

        override fun onBindViewHolder(holder: Holder, position: Int) {
            val item = items[position]
            val title = if (item.label.isNotBlank() && item.label != item.host) {
                "${item.label} (${item.host}:${item.port})"
            } else {
                "${item.host}:${item.port}"
            }
            holder.tvLabel.text = title
            holder.tvMeta.text = if (item.pin.isNotEmpty()) "PIN 已保存" else "免 PIN / 运行时输入"
            holder.itemView.setOnClickListener { view ->
                uiSfx.playTap(view)
                onSelect(item)
            }
            holder.btnDelete.setOnClickListener { view ->
                uiSfx.playTap(view)
                onDelete(item)
            }
        }

        override fun getItemCount(): Int = items.size

        class Holder(v: View) : RecyclerView.ViewHolder(v) {
            val tvLabel: TextView = v.findViewById(R.id.tvRecentLabel)
            val tvMeta: TextView = v.findViewById(R.id.tvRecentMeta)
            val btnDelete: ImageButton = v.findViewById(R.id.btnRecentDelete)
        }
    }
}
