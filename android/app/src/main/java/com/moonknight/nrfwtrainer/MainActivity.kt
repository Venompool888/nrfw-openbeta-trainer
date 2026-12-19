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

import android.annotation.SuppressLint
import android.content.Intent
import android.graphics.Color
import android.os.Bundle
import android.view.LayoutInflater
import android.view.View
import android.view.ViewGroup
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

/**
 * Main entry activity hosting both:
 *   1. Native Material Design 3 + Dark Painterly LAN Connection Hub
 *   2. Embedded Trainer WebView serving bundled web/mobile and NPAK assets locally
 */
class MainActivity : AppCompatActivity() {

    private lateinit var store: ConnectionStore
    private lateinit var lanDiscovery: LanDiscovery
    private lateinit var npakReader: NpakReader

    private lateinit var hubContainer: View
    private lateinit var hubContent: View
    private lateinit var webContainer: View
    private lateinit var webView: WebView
    private lateinit var webErrorOverlay: View
    private lateinit var tvWebErrorBody: TextView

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

    private var activeApiBase: String = ""
    private var activePin: String = ""
    private var activeHostLabel: String = ""
    private var inWebViewMode: Boolean = false
    private var autoConnectAttempted: Boolean = false
    private var webViewInitialized: Boolean = false

    private val qrLauncher = registerForActivityResult(
        ActivityResultContracts.StartActivityForResult()
    ) { result ->
        if (result.resultCode == RESULT_OK && result.data != null) {
            val host = result.data!!.getStringExtra(QrScanActivity.EXTRA_HOST).orEmpty()
            val port = result.data!!.getIntExtra(QrScanActivity.EXTRA_PORT, Provenance.DEFAULT_PORT)
            val pin = result.data!!.getStringExtra(QrScanActivity.EXTRA_PIN).orEmpty()
            if (host.isNotBlank()) {
                connectTo(host, port, pin, host)
            }
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        WindowCompat.setDecorFitsSystemWindows(window, false)
        setContentView(R.layout.activity_main)

        store = ConnectionStore(this)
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
                "UDP ${Provenance.DISCOVERY_PORT}"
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
        val basePadTop = dpToPx(18)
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
            insets
        }

        ViewCompat.setOnApplyWindowInsetsListener(webContainer) { v, insets ->
            val bars = insets.getInsets(
                WindowInsetsCompat.Type.systemBars() or WindowInsetsCompat.Type.displayCutout()
            )
            v.setPadding(bars.left, bars.top, bars.right, bars.bottom)
            insets
        }
    }

    private fun setupHubLists() {
        val rvDiscovered = findViewById<RecyclerView>(R.id.rvDiscovered)
        discoveredAdapter = DiscoveredAdapter { pc ->
            val pin = if (pc.pinRequired) {
                store.getRecentConnections().firstOrNull { it.host == pc.ip && it.port == pc.port }?.pin
                    ?: etPin.text?.toString()?.trim().orEmpty()
            } else {
                ""
            }
            connectTo(pc.ip, pc.port, pin, pc.hostName)
        }
        rvDiscovered.layoutManager = LinearLayoutManager(this)
        rvDiscovered.adapter = discoveredAdapter

        val rvRecent = findViewById<RecyclerView>(R.id.rvRecent)
        recentAdapter = RecentAdapter(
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
        findViewById<MaterialButton>(R.id.btnScanQr).setOnClickListener {
            qrLauncher.launch(Intent(this, QrScanActivity::class.java))
        }

        findViewById<MaterialButton>(R.id.btnRescan).setOnClickListener {
            lanDiscovery.triggerScan()
        }

        swAutoConnect.setOnCheckedChangeListener { _, checked ->
            store.autoConnect = checked
        }

        findViewById<MaterialButton>(R.id.btnConnectManual).setOnClickListener {
            val host = etHost.text?.toString()?.trim().orEmpty()
            val portRaw = etPort.text?.toString()?.trim().orEmpty()
            val pin = etPin.text?.toString()?.trim().orEmpty()
            if (host.isEmpty()) {
                Toast.makeText(this, R.string.err_invalid_host, Toast.LENGTH_SHORT).show()
                return@setOnClickListener
            }
            val port = portRaw.toIntOrNull()
            if (port == null || port !in 1..65535) {
                Toast.makeText(this, R.string.err_invalid_port, Toast.LENGTH_SHORT).show()
                return@setOnClickListener
            }
            connectTo(host, port, pin, host)
        }

        findViewById<MaterialButton>(R.id.btnWebBackHub).setOnClickListener {
            showConnectionHub()
        }

        findViewById<MaterialButton>(R.id.btnWebRetry).setOnClickListener {
            webErrorOverlay.visibility = View.GONE
            loadTrainerWebView()
        }
    }

    private fun setupBackNavigation() {
        onBackPressedDispatcher.addCallback(this, object : OnBackPressedCallback(true) {
            override fun handleOnBackPressed() {
                if (inWebViewMode) {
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
        connectTo(first.ip, first.port, "", first.hostName)
    }

    private fun connectTo(host: String, port: Int, pin: String, label: String) {
        val cleanHost = host.removePrefix("http://").removePrefix("https://").substringBefore('/').trim()
        if (cleanHost.isEmpty()) return
        activeApiBase = "http://$cleanHost:$port"
        activePin = pin
        activeHostLabel = "$cleanHost:$port"

        store.recordConnection(SavedConnection(cleanHost, port, pin, label.ifBlank { cleanHost }))
        refreshRecentList()

        etHost.setText(cleanHost)
        etPort.setText(port.toString())
        etPin.setText(pin)

        showWebView()
    }

    @SuppressLint("SetJavaScriptEnabled")
    private fun ensureWebViewInitialized() {
        if (webViewInitialized) return
        webViewInitialized = true

        webView.setBackgroundColor(Color.parseColor("#12100E"))
        with(webView.settings) {
            javaScriptEnabled = true
            domStorageEnabled = true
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
        window.clearFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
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
        if (webViewInitialized) {
            webView.destroy()
        }
        super.onDestroy()
    }

    private fun dpToPx(dp: Int): Int = (dp * resources.displayMetrics.density).toInt()

    // ==================== Adapters ====================

    private class DiscoveredAdapter(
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
            holder.tvEndpoint.text = "${pc.ip}:${pc.port} · v${pc.version}"
            holder.viewDot.setBackgroundResource(
                if (pc.connected) R.drawable.bg_status_dot_online else R.drawable.bg_status_dot_waiting
            )
            holder.tvStatus.text = if (pc.connected) {
                ctx.getString(R.string.badge_online)
            } else {
                ctx.getString(R.string.badge_waiting)
            }
            holder.tvPin.text = if (pc.pinRequired) {
                ctx.getString(R.string.badge_pin)
            } else {
                ctx.getString(R.string.badge_open)
            }
            holder.itemView.setOnClickListener { onConnect(pc) }
            holder.btnConnect.setOnClickListener { onConnect(pc) }
        }

        override fun getItemCount(): Int = items.size

        class Holder(v: View) : RecyclerView.ViewHolder(v) {
            val tvHost: TextView = v.findViewById(R.id.tvPcHost)
            val tvEndpoint: TextView = v.findViewById(R.id.tvPcEndpoint)
            val viewDot: View = v.findViewById(R.id.viewStatusDot)
            val tvStatus: TextView = v.findViewById(R.id.tvStatusBadge)
            val tvPin: TextView = v.findViewById(R.id.tvPinBadge)
            val btnConnect: MaterialButton = v.findViewById(R.id.btnCardConnect)
        }
    }

    private class RecentAdapter(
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
            holder.itemView.setOnClickListener { onSelect(item) }
            holder.btnDelete.setOnClickListener { onDelete(item) }
        }

        override fun getItemCount(): Int = items.size

        class Holder(v: View) : RecyclerView.ViewHolder(v) {
            val tvLabel: TextView = v.findViewById(R.id.tvRecentLabel)
            val tvMeta: TextView = v.findViewById(R.id.tvRecentMeta)
            val btnDelete: ImageButton = v.findViewById(R.id.btnRecentDelete)
        }
    }
}
