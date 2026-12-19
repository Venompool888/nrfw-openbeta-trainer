// ============================================================================
// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/1815c6081126
// See LICENSE and NOTICE in the repository root.
// ============================================================================

package com.moonknight.nrfwtrainer

import android.content.Context
import android.net.nsd.NsdManager
import android.net.nsd.NsdServiceInfo
import android.net.wifi.WifiManager
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.util.Log
import java.io.ByteArrayOutputStream
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.Inet4Address
import java.net.InetAddress
import java.net.InetSocketAddress
import java.net.MulticastSocket
import java.net.SocketTimeoutException
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicBoolean

data class DiscoveredPc(
    val ip: String,
    val port: Int,
    val hostName: String,
    val version: String,
    val pinRequired: Boolean,
    val connected: Boolean,
    val inWorld: Boolean,
    val lastSeenMs: Long,
    val altIps: List<String> = emptyList(),
    val hasLan: Boolean = false,
    val hasVpn: Boolean = false
) {
    /** Deduplication key: normalized hostName + dynamic port. */
    fun key(): String = "${hostName.lowercase().trim()}:$port"

    fun allIps(): List<String> {
        val set = LinkedHashSet<String>()
        if (ip.isNotBlank()) set.add(ip)
        for (a in altIps) {
            if (a.isNotBlank()) set.add(a)
        }
        return set.toList()
    }
}

/**
 * Dual mDNS / DNS-SD discovery client for `_nrfw-trainer._tcp.local.`:
 *   a) Android NsdManager (registerServiceInfoCallback on API 34+, resolveService on API 26-33)
 *   b) Direct lightweight RFC 6762 mDNS multicast socket (224.0.0.251:5353 + ephemeral QU sender)
 *      for instant discovery on Samsung One UI even when NsdManager lags.
 */
class LanDiscovery(context: Context) {
    private val appContext = context.applicationContext
    private val mainHandler = Handler(Looper.getMainLooper())
    private val nsdManager = appContext.getSystemService(Context.NSD_SERVICE) as? NsdManager
    private val executor = Executors.newCachedThreadPool { r ->
        Thread(r, "nrfw-mdns").apply { isDaemon = true }
    }
    private val running = AtomicBoolean(false)
    private val scanning = AtomicBoolean(false)
    private val discoveredMap = LinkedHashMap<String, DiscoveredPc>()

    private var multicastLock: WifiManager.MulticastLock? = null
    private var querySocket: DatagramSocket? = null
    private var listenSocket: MulticastSocket? = null

    private var discoveryListener: NsdManager.DiscoveryListener? = null
    private val activeInfoCallbacks = ConcurrentHashMap<String, Any>()

    var onUpdate: ((List<DiscoveredPc>) -> Unit)? = null
    var onScanningChanged: ((Boolean) -> Unit)? = null

    fun startPeriodicScan() {
        if (!running.compareAndSet(false, true)) {
            triggerScan()
            return
        }
        acquireMulticastLock()
        startNsdDiscovery()
        startMulticastListener()
        scheduleLoop()
    }

    fun stop() {
        if (!running.compareAndSet(true, false)) {
            return
        }
        mainHandler.removeCallbacks(loopRunnable)
        stopNsdDiscovery()
        closeSocketsQuietly()
        releaseMulticastLock()
        mainHandler.post { onScanningChanged?.invoke(false) }
    }

    fun triggerScan() {
        if (!running.get()) {
            startPeriodicScan()
            return
        }
        if (!scanning.compareAndSet(false, true)) return
        mainHandler.post { onScanningChanged?.invoke(true) }
        executor.execute {
            try {
                performDirectMdnsBurst()
            } finally {
                scanning.set(false)
                mainHandler.post { onScanningChanged?.invoke(false) }
            }
        }
    }

    private val loopRunnable = object : Runnable {
        override fun run() {
            if (!running.get()) return
            triggerScan()
            mainHandler.postDelayed(this, SCAN_INTERVAL_MS)
        }
    }

    private fun scheduleLoop() {
        mainHandler.removeCallbacks(loopRunnable)
        mainHandler.post(loopRunnable)
    }

    // ==================== (a) Android NsdManager ====================

    private fun startNsdDiscovery() {
        val mgr = nsdManager ?: return
        stopNsdDiscovery()

        val listener = object : NsdManager.DiscoveryListener {
            override fun onDiscoveryStarted(serviceType: String) {
                Log.i(TAG, "NSD started: $serviceType")
            }

            override fun onServiceFound(serviceInfo: NsdServiceInfo) {
                if (!running.get()) return
                val type = serviceInfo.serviceType.orEmpty()
                if (!type.contains("_nrfw-trainer", ignoreCase = true)) return
                resolveNsdService(serviceInfo)
            }

            override fun onServiceLost(serviceInfo: NsdServiceInfo) {
                val svcName = serviceInfo.serviceName.orEmpty()
                val cb = activeInfoCallbacks.remove(svcName)
                if (cb != null && Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE) {
                    try {
                        @Suppress("UNCHECKED_CAST")
                        mgr.unregisterServiceInfoCallback(cb as NsdManager.ServiceInfoCallback)
                    } catch (_: Exception) {
                    }
                }
            }

            override fun onDiscoveryStopped(serviceType: String) {
                Log.i(TAG, "NSD stopped: $serviceType")
            }

            override fun onStartDiscoveryFailed(serviceType: String, errorCode: Int) {
                Log.w(TAG, "NSD start failed ($serviceType): $errorCode")
            }

            override fun onStopDiscoveryFailed(serviceType: String, errorCode: Int) {
                Log.w(TAG, "NSD stop failed ($serviceType): $errorCode")
            }
        }

        discoveryListener = listener
        try {
            mgr.discoverServices(Provenance.MDNS_SERVICE_TYPE, NsdManager.PROTOCOL_DNS_SD, listener)
        } catch (e: Exception) {
            Log.w(TAG, "NSD discoverServices exception: ${e.message}")
            discoveryListener = null
        }
    }

    private fun resolveNsdService(info: NsdServiceInfo) {
        val mgr = nsdManager ?: return
        val svcName = info.serviceName.orEmpty()
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE) {
            if (activeInfoCallbacks.containsKey(svcName)) return
            val cb = object : NsdManager.ServiceInfoCallback {
                override fun onServiceInfoCallbackRegistrationFailed(errorCode: Int) {
                    activeInfoCallbacks.remove(svcName)
                }

                override fun onServiceUpdated(updated: NsdServiceInfo) {
                    handleResolvedNsd(updated)
                }

                override fun onServiceLost() {
                    activeInfoCallbacks.remove(svcName)
                }

                override fun onServiceInfoCallbackUnregistered() {
                    activeInfoCallbacks.remove(svcName)
                }
            }
            activeInfoCallbacks[svcName] = cb
            try {
                mgr.registerServiceInfoCallback(info, executor, cb)
            } catch (e: Exception) {
                activeInfoCallbacks.remove(svcName)
                Log.w(TAG, "registerServiceInfoCallback failed: ${e.message}")
            }
        } else {
            @Suppress("DEPRECATION")
            try {
                mgr.resolveService(info, object : NsdManager.ResolveListener {
                    override fun onResolveFailed(serviceInfo: NsdServiceInfo, errorCode: Int) {
                        Log.w(TAG, "NSD resolve failed: $errorCode")
                    }

                    override fun onServiceResolved(serviceInfo: NsdServiceInfo) {
                        handleResolvedNsd(serviceInfo)
                    }
                })
            } catch (e: Exception) {
                Log.w(TAG, "resolveService failed: ${e.message}")
            }
        }
    }

    private fun handleResolvedNsd(info: NsdServiceInfo) {
        val port = info.port
        if (port !in 1..65535) return

        val ips = LinkedHashSet<String>()
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE) {
            for (addr in info.hostAddresses) {
                if (addr is Inet4Address) {
                    val ip = addr.hostAddress?.substringBefore('%')?.trim().orEmpty()
                    if (isUsableIpv4(ip)) ips.add(ip)
                }
            }
        } else {
            @Suppress("DEPRECATION")
            val h = info.host
            if (h is Inet4Address) {
                val ip = h.hostAddress?.substringBefore('%')?.trim().orEmpty()
                if (isUsableIpv4(ip)) ips.add(ip)
            }
        }

        val txt = HashMap<String, String>()
        try {
            val attrs = info.attributes
            if (attrs != null) {
                for ((k, v) in attrs) {
                    if (k != null && v != null) {
                        txt[k.lowercase()] = String(v, Charsets.UTF_8).trim()
                    }
                }
            }
        } catch (_: Exception) {
        }

        mergeTxtIps(txt["ips"], ips)
        if (ips.isEmpty()) return

        val hostName = txt["host"]?.ifBlank { null }
            ?: info.serviceName?.ifBlank { null }
            ?: ips.first()
        val version = txt["ver"].orEmpty().ifBlank { "0.3.6" }
        val pinReq = txt["pin"] == "1" || txt["pin"].equals("true", true)
        val game = txt["game"].orEmpty().lowercase()
        val connected = game == "online" || game == "waiting" || game == "inworld" || txt.containsKey("ver")
        val inWorld = game == "online" || game == "inworld"

        val pc = buildDiscoveredPc(hostName, port, ips.toList(), version, pinReq, connected, inWorld)
        upsertDiscovered(pc)
    }

    private fun stopNsdDiscovery() {
        val mgr = nsdManager ?: return
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE) {
            for ((_, cb) in activeInfoCallbacks) {
                try {
                    @Suppress("UNCHECKED_CAST")
                    mgr.unregisterServiceInfoCallback(cb as NsdManager.ServiceInfoCallback)
                } catch (_: Exception) {
                }
            }
        }
        activeInfoCallbacks.clear()

        val l = discoveryListener
        discoveryListener = null
        if (l != null) {
            try {
                mgr.stopServiceDiscovery(l)
            } catch (_: Exception) {
            }
        }
    }

    // ==================== (b) Direct RFC 6762 mDNS Socket ====================

    private fun startMulticastListener() {
        executor.execute {
            var ms: MulticastSocket? = null
            try {
                val group = InetAddress.getByName(Provenance.MDNS_MULTICAST_ADDR)
                ms = MulticastSocket(null).apply {
                    reuseAddress = true
                    soTimeout = RECEIVE_TIMEOUT_MS
                    bind(InetSocketAddress(Provenance.MDNS_PORT))
                    joinGroup(group)
                }
                listenSocket = ms
                val buf = ByteArray(4096)
                while (running.get()) {
                    val pkt = DatagramPacket(buf, buf.size)
                    try {
                        ms.receive(pkt)
                    } catch (_: SocketTimeoutException) {
                        continue
                    } catch (_: Exception) {
                        break
                    }
                    val senderIp = pkt.address?.hostAddress?.substringBefore('%')?.trim().orEmpty()
                    handleMdnsPacket(pkt.data, pkt.offset, pkt.length, senderIp)
                }
            } catch (e: Exception) {
                // On some devices port 5353 bind may be restricted; ephemeral querySocket still works.
                Log.w(TAG, "Multicast listener unavailable: ${e.message}")
            } finally {
                if (listenSocket === ms) listenSocket = null
                try {
                    ms?.close()
                } catch (_: Exception) {
                }
            }
        }
    }

    private fun performDirectMdnsBurst() {
        var sock: DatagramSocket? = null
        try {
            sock = DatagramSocket().apply {
                reuseAddress = true
                soTimeout = RECEIVE_TIMEOUT_MS
            }
            querySocket = sock

            val group = InetAddress.getByName(Provenance.MDNS_MULTICAST_ADDR)
            // Send both QU (unicast reply to ephemeral port) and QM (multicast reply to 224.0.0.251:5353)
            val quQuery = buildPtrQuery(Provenance.MDNS_SERVICE_FQDN, unicastResponse = true)
            val qmQuery = buildPtrQuery(Provenance.MDNS_SERVICE_FQDN, unicastResponse = false)
            try {
                sock.send(DatagramPacket(quQuery, quQuery.size, group, Provenance.MDNS_PORT))
                sock.send(DatagramPacket(qmQuery, qmQuery.size, group, Provenance.MDNS_PORT))
            } catch (e: Exception) {
                Log.w(TAG, "mDNS send failed: ${e.message}")
            }

            val deadline = System.currentTimeMillis() + BURST_DURATION_MS
            val buf = ByteArray(4096)
            while (running.get() && System.currentTimeMillis() < deadline) {
                val recv = DatagramPacket(buf, buf.size)
                try {
                    sock.receive(recv)
                } catch (_: SocketTimeoutException) {
                    continue
                } catch (_: Exception) {
                    break
                }
                val senderIp = recv.address?.hostAddress?.substringBefore('%')?.trim().orEmpty()
                handleMdnsPacket(recv.data, recv.offset, recv.length, senderIp)
            }

            val changed = synchronized(discoveredMap) { pruneStaleLocked() }
            if (changed) emitSnapshot()
        } catch (_: Exception) {
        } finally {
            if (querySocket === sock) querySocket = null
            try {
                sock?.close()
            } catch (_: Exception) {
            }
        }
    }

    private fun handleMdnsPacket(data: ByteArray, offset: Int, length: Int, senderIp: String) {
        val pc = parseMdnsResponse(data, offset, length, senderIp) ?: return
        upsertDiscovered(pc)
    }

    private fun upsertDiscovered(incoming: DiscoveredPc) {
        synchronized(discoveredMap) {
            val k = incoming.key()
            val prev = discoveredMap[k]
            if (prev != null) {
                val mergedIps = LinkedHashSet<String>()
                mergedIps.addAll(incoming.allIps())
                mergedIps.addAll(prev.allIps())
                val merged = buildDiscoveredPc(
                    hostName = incoming.hostName,
                    port = incoming.port,
                    rawIps = mergedIps.toList(),
                    version = incoming.version,
                    pinRequired = incoming.pinRequired,
                    connected = incoming.connected,
                    inWorld = incoming.inWorld
                )
                discoveredMap[k] = merged
            } else {
                discoveredMap[k] = incoming
            }
            pruneStaleLocked()
        }
        emitSnapshot()
    }

    private fun pruneStaleLocked(): Boolean {
        val now = System.currentTimeMillis()
        val it = discoveredMap.entries.iterator()
        var removed = false
        while (it.hasNext()) {
            if (now - it.next().value.lastSeenMs > STALE_TIMEOUT_MS) {
                it.remove()
                removed = true
            }
        }
        return removed
    }

    private fun emitSnapshot() {
        val snapshot = synchronized(discoveredMap) {
            discoveredMap.values.sortedWith(
                compareByDescending<DiscoveredPc> { it.inWorld }
                    .thenByDescending { it.hasLan }
                    .thenBy { it.hostName.lowercase() }
                    .thenBy { it.port }
            )
        }
        mainHandler.post { onUpdate?.invoke(snapshot) }
    }

    private fun acquireMulticastLock() {
        try {
            val wifi = appContext.getSystemService(Context.WIFI_SERVICE) as? WifiManager ?: return
            if (multicastLock == null) {
                multicastLock = wifi.createMulticastLock("nrfw_mdns_discovery").apply {
                    setReferenceCounted(false)
                }
            }
            if (multicastLock?.isHeld == false) {
                multicastLock?.acquire()
            }
        } catch (_: Exception) {
        }
    }

    private fun releaseMulticastLock() {
        try {
            if (multicastLock?.isHeld == true) {
                multicastLock?.release()
            }
        } catch (_: Exception) {
        }
    }

    private fun closeSocketsQuietly() {
        try {
            querySocket?.close()
        } catch (_: Exception) {
        }
        querySocket = null
        try {
            listenSocket?.close()
        } catch (_: Exception) {
        }
        listenSocket = null
    }

    fun release() {
        stop()
        executor.shutdownNow()
    }

    companion object {
        private const val TAG = "LanDiscovery"
        private const val SCAN_INTERVAL_MS = 4500L
        private const val BURST_DURATION_MS = 1500L
        private const val RECEIVE_TIMEOUT_MS = 350
        private const val STALE_TIMEOUT_MS = 20000L

        private const val TYPE_A = 1
        private const val TYPE_PTR = 12
        private const val TYPE_TXT = 16
        private const val TYPE_SRV = 33

        fun isVpnIp(ip: String): Boolean {
            val parts = ip.split('.')
            if (parts.size != 4) return false
            val b0 = parts[0].toIntOrNull() ?: return false
            val b1 = parts[1].toIntOrNull() ?: return false
            // RFC 6598 CGNAT (Tailscale / ZeroTier common range)
            return b0 == 100 && b1 in 64..127
        }

        fun isLanIp(ip: String): Boolean {
            val parts = ip.split('.')
            if (parts.size != 4) return false
            val b0 = parts[0].toIntOrNull() ?: return false
            val b1 = parts[1].toIntOrNull() ?: return false
            return b0 == 10 || (b0 == 192 && b1 == 168) || (b0 == 172 && b1 in 16..31)
        }

        private fun isUsableIpv4(ip: String): Boolean {
            if (ip.isBlank() || ip.contains(':')) return false
            if (ip.startsWith("127.") || ip.startsWith("169.254.") || ip == "0.0.0.0") return false
            val parts = ip.split('.')
            if (parts.size != 4) return false
            return parts.all { p ->
                val v = p.toIntOrNull()
                v != null && v in 0..255
            }
        }

        private fun mergeTxtIps(csv: String?, target: LinkedHashSet<String>) {
            if (csv.isNullOrBlank()) return
            for (token in csv.split(',')) {
                val ip = token.trim()
                if (isUsableIpv4(ip)) target.add(ip)
            }
        }

        private fun buildDiscoveredPc(
            hostName: String,
            port: Int,
            rawIps: List<String>,
            version: String,
            pinRequired: Boolean,
            connected: Boolean,
            inWorld: Boolean
        ): DiscoveredPc {
            // Sort LAN first, then VPN, then other
            val sorted = rawIps.distinct().sortedBy {
                when {
                    isLanIp(it) -> 0
                    isVpnIp(it) -> 1
                    else -> 2
                }
            }
            val primary = sorted.first()
            val alts = sorted.drop(1)
            val hasLan = sorted.any { isLanIp(it) }
            val hasVpn = sorted.any { isVpnIp(it) }
            return DiscoveredPc(
                ip = primary,
                port = port,
                hostName = hostName.ifBlank { primary },
                version = version.ifBlank { "0.3.6" },
                pinRequired = pinRequired,
                connected = connected,
                inWorld = inWorld,
                lastSeenMs = System.currentTimeMillis(),
                altIps = alts,
                hasLan = hasLan,
                hasVpn = hasVpn
            )
        }

        /** Encodes a standard RFC 6762 DNS-SD PTR query packet. */
        fun buildPtrQuery(serviceFqdn: String, unicastResponse: Boolean): ByteArray {
            val out = ByteArrayOutputStream(64)
            // Header: ID=0, Flags=0, QDCOUNT=1, AN/NS/AR=0
            out.write(byteArrayOf(0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0))
            for (label in serviceFqdn.trim('.').split('.')) {
                val bytes = label.toByteArray(Charsets.UTF_8)
                if (bytes.isEmpty() || bytes.size > 63) continue
                out.write(bytes.size)
                out.write(bytes)
            }
            out.write(0) // root label
            // QTYPE = PTR (12)
            out.write(0)
            out.write(TYPE_PTR)
            // QCLASS = IN (1), optional QU bit (0x8000)
            out.write(if (unicastResponse) 0x80 else 0x00)
            out.write(0x01)
            return out.toByteArray()
        }

        /** Parses an RFC 6762 mDNS response into a DiscoveredPc if it advertises _nrfw-trainer._tcp.local. */
        fun parseMdnsResponse(
            raw: ByteArray,
            offset: Int,
            length: Int,
            senderIp: String
        ): DiscoveredPc? {
            if (length < 12) return null
            val pkt = if (offset == 0 && length == raw.size) raw else raw.copyOfRange(offset, offset + length)

            fun u16(pos: Int): Int {
                if (pos + 1 >= pkt.size) return -1
                return ((pkt[pos].toInt() and 0xFF) shl 8) or (pkt[pos + 1].toInt() and 0xFF)
            }

            fun readName(startPos: Int): Pair<String, Int>? {
                var pos = startPos
                var jumped = false
                var nextPosAfterJump = -1
                var depth = 0
                val labels = ArrayList<String>()

                while (pos < pkt.size) {
                    val len = pkt[pos].toInt() and 0xFF
                    if (len == 0) {
                        val endPos = if (jumped) nextPosAfterJump else pos + 1
                        return Pair(labels.joinToString("."), endPos)
                    }
                    if ((len and 0xC0) == 0xC0) {
                        if (pos + 1 >= pkt.size || depth++ > 16) return null
                        val ptr = ((len and 0x3F) shl 8) or (pkt[pos + 1].toInt() and 0xFF)
                        if (ptr >= pkt.size) return null
                        if (!jumped) {
                            nextPosAfterJump = pos + 2
                            jumped = true
                        }
                        pos = ptr
                    } else if ((len and 0xC0) == 0) {
                        if (pos + 1 + len > pkt.size) return null
                        labels.add(String(pkt, pos + 1, len, Charsets.UTF_8))
                        pos += 1 + len
                    } else {
                        return null
                    }
                }
                return null
            }

            val flags = u16(2)
            // Must be a response (QR == 1)
            if (flags < 0 || (flags and 0x8000) == 0) return null

            val qdCount = u16(4)
            val anCount = u16(6)
            val nsCount = u16(8)
            val arCount = u16(10)
            if (qdCount < 0 || anCount < 0 || nsCount < 0 || arCount < 0) return null

            var cursor = 12
            // Skip questions
            for (i in 0 until qdCount) {
                val nm = readName(cursor) ?: return null
                cursor = nm.second + 4
                if (cursor > pkt.size) return null
            }

            var matchedService = false
            var instanceName = ""
            var srvPort = -1
            var srvTarget = ""
            val txtMap = HashMap<String, String>()
            val aRecords = ArrayList<Pair<String, String>>()

            val totalRecords = anCount + nsCount + arCount
            for (i in 0 until totalRecords) {
                val nm = readName(cursor) ?: break
                val recName = nm.first
                cursor = nm.second
                if (cursor + 10 > pkt.size) break

                val rType = u16(cursor)
                val ttl = ((pkt[cursor + 4].toInt() and 0xFF) shl 24) or
                    ((pkt[cursor + 5].toInt() and 0xFF) shl 16) or
                    ((pkt[cursor + 6].toInt() and 0xFF) shl 8) or
                    (pkt[cursor + 7].toInt() and 0xFF)
                val rdLen = u16(cursor + 8)
                cursor += 10
                val rDataEnd = cursor + rdLen
                if (rdLen < 0 || rDataEnd > pkt.size) break

                // Ignore goodbye records (TTL == 0)
                if (ttl != 0) {
                    when (rType) {
                        TYPE_PTR -> {
                            val ptrTarget = readName(cursor)?.first.orEmpty()
                            if (recName.equals("_nrfw-trainer._tcp.local", true) ||
                                ptrTarget.contains("_nrfw-trainer._tcp", true)
                            ) {
                                matchedService = true
                                if (recName.equals("_nrfw-trainer._tcp.local", true) && ptrTarget.isNotBlank()) {
                                    instanceName = ptrTarget
                                }
                            }
                        }
                        TYPE_SRV -> {
                            if (recName.contains("_nrfw-trainer._tcp", true) && rdLen >= 6) {
                                matchedService = true
                                srvPort = u16(cursor + 4)
                                srvTarget = readName(cursor + 6)?.first.orEmpty()
                                if (instanceName.isBlank()) instanceName = recName
                            }
                        }
                        TYPE_TXT -> {
                            if (recName.contains("_nrfw-trainer._tcp", true)) {
                                matchedService = true
                                var tPos = cursor
                                while (tPos < rDataEnd) {
                                    val sLen = pkt[tPos].toInt() and 0xFF
                                    tPos++
                                    if (sLen <= 0 || tPos + sLen > rDataEnd) break
                                    val entry = String(pkt, tPos, sLen, Charsets.UTF_8)
                                    tPos += sLen
                                    val eq = entry.indexOf('=')
                                    if (eq > 0) {
                                        txtMap[entry.substring(0, eq).lowercase().trim()] =
                                            entry.substring(eq + 1).trim()
                                    }
                                }
                            }
                        }
                        TYPE_A -> {
                            if (rdLen == 4) {
                                val ip = "${pkt[cursor].toInt() and 0xFF}." +
                                    "${pkt[cursor + 1].toInt() and 0xFF}." +
                                    "${pkt[cursor + 2].toInt() and 0xFF}." +
                                    "${pkt[cursor + 3].toInt() and 0xFF}"
                                if (isUsableIpv4(ip)) {
                                    aRecords.add(recName to ip)
                                }
                            }
                        }
                    }
                }
                cursor = rDataEnd
            }

            if (!matchedService || srvPort !in 1..65535) return null

            val ips = LinkedHashSet<String>()
            for ((name, ip) in aRecords) {
                if (srvTarget.isBlank() || name.equals(srvTarget, true)) {
                    ips.add(ip)
                }
            }
            mergeTxtIps(txtMap["ips"], ips)
            if (isUsableIpv4(senderIp)) ips.add(senderIp)
            if (ips.isEmpty()) return null

            val rawHost = txtMap["host"]?.ifBlank { null }
                ?: instanceName.substringBefore("._nrfw-trainer").ifBlank { null }
                ?: srvTarget.removeSuffix(".local").ifBlank { null }
                ?: ips.first()
            val ver = txtMap["ver"].orEmpty().ifBlank { "0.3.6" }
            val pinReq = txtMap["pin"] == "1" || txtMap["pin"].equals("true", true)
            val game = txtMap["game"].orEmpty().lowercase()
            val connected = game == "online" || game == "inworld"
            val inWorld = game == "online" || game == "inworld"

            return buildDiscoveredPc(rawHost, srvPort, ips.toList(), ver, pinReq, connected, inWorld)
        }
    }
}
