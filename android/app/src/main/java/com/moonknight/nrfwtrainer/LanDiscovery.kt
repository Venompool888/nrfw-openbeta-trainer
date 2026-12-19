// ============================================================================
// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/1815c6081126
// See LICENSE and NOTICE in the repository root.
// ============================================================================

package com.moonknight.nrfwtrainer

import android.content.Context
import android.net.wifi.WifiManager
import android.os.Handler
import android.os.Looper
import org.json.JSONObject
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.Inet4Address
import java.net.InetAddress
import java.net.NetworkInterface
import java.net.SocketTimeoutException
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
    val lastSeenMs: Long
) {
    fun key(): String = "$ip:$port"
}

/**
 * UDP broadcast LAN discovery client.
 * Sends "NRFW_DISCOVER_V1" to 255.255.255.255:27589 and every active IPv4 subnet
 * broadcast address, then parses JSON replies matching "NRFW_TRAINER_V1".
 */
class LanDiscovery(context: Context) {
    private val appContext = context.applicationContext
    private val mainHandler = Handler(Looper.getMainLooper())
    private val executor = Executors.newSingleThreadExecutor { r ->
        Thread(r, "nrfw-lan-discovery").apply { isDaemon = true }
    }
    private val running = AtomicBoolean(false)
    private val scanning = AtomicBoolean(false)
    private val discoveredMap = LinkedHashMap<String, DiscoveredPc>()

    private var activeSocket: DatagramSocket? = null
    private var multicastLock: WifiManager.MulticastLock? = null

    var onUpdate: ((List<DiscoveredPc>) -> Unit)? = null
    var onScanningChanged: ((Boolean) -> Unit)? = null

    fun startPeriodicScan() {
        if (!running.compareAndSet(false, true)) {
            triggerScan()
            return
        }
        acquireMulticastLock()
        scheduleLoop()
    }

    fun stop() {
        running.set(false)
        mainHandler.removeCallbacks(loopRunnable)
        closeSocketQuietly()
        releaseMulticastLock()
        mainHandler.post { onScanningChanged?.invoke(false) }
    }

    fun triggerScan() {
        if (!scanning.compareAndSet(false, true)) return
        mainHandler.post { onScanningChanged?.invoke(true) }
        executor.execute {
            try {
                performScanBurst()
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

    private fun performScanBurst() {
        val payload = Provenance.DISCOVERY_MAGIC_REQ.toByteArray(Charsets.UTF_8)
        var socket: DatagramSocket? = null
        try {
            socket = DatagramSocket().apply {
                broadcast = true
                reuseAddress = true
                soTimeout = RECEIVE_TIMEOUT_MS
            }
            activeSocket = socket

            val targets = collectBroadcastTargets()
            for (addr in targets) {
                try {
                    val pkt = DatagramPacket(payload, payload.size, addr, Provenance.DISCOVERY_PORT)
                    socket.send(pkt)
                } catch (_: Exception) {
                    // Ignore interfaces that disallow broadcast
                }
            }

            val deadline = System.currentTimeMillis() + BURST_DURATION_MS
            val buf = ByteArray(4096)
            while (running.get() && System.currentTimeMillis() < deadline) {
                val recv = DatagramPacket(buf, buf.size)
                try {
                    socket.receive(recv)
                } catch (_: SocketTimeoutException) {
                    continue
                } catch (_: Exception) {
                    break
                }
                val ip = recv.address?.hostAddress?.substringBefore('%')?.trim().orEmpty()
                if (ip.isEmpty()) continue
                val text = String(recv.data, recv.offset, recv.length, Charsets.UTF_8).trim()
                val parsed = parseReply(ip, text) ?: continue
                synchronized(discoveredMap) {
                    discoveredMap[parsed.key()] = parsed
                    pruneStaleLocked()
                }
                emitSnapshot()
            }

            val changed = synchronized(discoveredMap) { pruneStaleLocked() }
            if (changed) emitSnapshot()
        } catch (_: Exception) {
            // Network unavailable or socket interrupted during stop()
        } finally {
            if (activeSocket === socket) {
                activeSocket = null
            }
            try {
                socket?.close()
            } catch (_: Exception) {
            }
        }
    }

    private fun parseReply(senderIp: String, jsonText: String): DiscoveredPc? {
        return try {
            val obj = JSONObject(jsonText)
            if (obj.optString("magic") != Provenance.DISCOVERY_MAGIC_RES) return null
            val port = obj.optInt("port", Provenance.DEFAULT_PORT)
            if (port !in 1..65535) return null
            DiscoveredPc(
                ip = senderIp,
                port = port,
                hostName = obj.optString("host", senderIp).ifBlank { senderIp },
                version = obj.optString("version", "0.3.6"),
                pinRequired = obj.optBoolean("pinRequired", false),
                connected = obj.optBoolean("connected", false),
                inWorld = obj.optBoolean("inWorld", false),
                lastSeenMs = System.currentTimeMillis()
            )
        } catch (_: Exception) {
            null
        }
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
                compareByDescending<DiscoveredPc> { it.connected }
                    .thenBy { it.hostName.lowercase() }
                    .thenBy { it.ip }
            )
        }
        mainHandler.post { onUpdate?.invoke(snapshot) }
    }

    private fun collectBroadcastTargets(): List<InetAddress> {
        val targets = LinkedHashSet<InetAddress>()
        try {
            targets.add(InetAddress.getByName("255.255.255.255"))
        } catch (_: Exception) {
        }
        try {
            val interfaces = NetworkInterface.getNetworkInterfaces()
            while (interfaces != null && interfaces.hasMoreElements()) {
                val nif = interfaces.nextElement()
                if (!nif.isUp || nif.isLoopback) continue
                for (ia in nif.interfaceAddresses) {
                    val addr = ia.address
                    val bcast = ia.broadcast
                    if (addr is Inet4Address && bcast is Inet4Address) {
                        targets.add(bcast)
                    }
                }
            }
        } catch (_: Exception) {
        }
        return targets.toList()
    }

    private fun acquireMulticastLock() {
        try {
            val wifi = appContext.getSystemService(Context.WIFI_SERVICE) as? WifiManager ?: return
            if (multicastLock == null) {
                multicastLock = wifi.createMulticastLock("nrfw_lan_discovery").apply {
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

    private fun closeSocketQuietly() {
        try {
            activeSocket?.close()
        } catch (_: Exception) {
        }
        activeSocket = null
    }

    fun release() {
        stop()
        executor.shutdownNow()
    }

    companion object {
        private const val SCAN_INTERVAL_MS = 4500L
        private const val BURST_DURATION_MS = 1400L
        private const val RECEIVE_TIMEOUT_MS = 350
        private const val STALE_TIMEOUT_MS = 15000L
    }
}
