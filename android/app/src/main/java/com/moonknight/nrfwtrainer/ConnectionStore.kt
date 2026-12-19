// ============================================================================
// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/1815c6081126
// See LICENSE and NOTICE in the repository root.
// ============================================================================

package com.moonknight.nrfwtrainer

import android.content.Context
import org.json.JSONArray
import org.json.JSONObject

data class SavedConnection(
    val host: String,
    val port: Int,
    val pin: String,
    val label: String = "",
    val lastUsedMs: Long = System.currentTimeMillis()
) {
    fun key(): String = "${host.lowercase()}:$port"
}

/**
 * Persists recent LAN connections and auto-connect preference in SharedPreferences.
 */
class ConnectionStore(context: Context) {
    private val prefs = context.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE)

    var autoConnect: Boolean
        get() = prefs.getBoolean(KEY_AUTO_CONNECT, false)
        set(value) = prefs.edit().putBoolean(KEY_AUTO_CONNECT, value).apply()

    var soundEnabled: Boolean
        get() = prefs.getBoolean(KEY_SOUND_ENABLED, true)
        set(value) = prefs.edit().putBoolean(KEY_SOUND_ENABLED, value).apply()

    fun getRecentConnections(): List<SavedConnection> {
        val raw = prefs.getString(KEY_RECENT, null) ?: return emptyList()
        return try {
            val arr = JSONArray(raw)
            val list = ArrayList<SavedConnection>(arr.length())
            for (i in 0 until arr.length()) {
                val obj = arr.optJSONObject(i) ?: continue
                val host = obj.optString("host", "").trim()
                val port = obj.optInt("port", Provenance.DEFAULT_PORT)
                if (host.isEmpty() || port !in 1..65535) continue
                list.add(
                    SavedConnection(
                        host = host,
                        port = port,
                        pin = obj.optString("pin", ""),
                        label = obj.optString("label", ""),
                        lastUsedMs = obj.optLong("lastUsedMs", 0L)
                    )
                )
            }
            list
        } catch (_: Exception) {
            emptyList()
        }
    }

    fun recordConnection(conn: SavedConnection) {
        val updated = ArrayList<SavedConnection>()
        updated.add(conn.copy(lastUsedMs = System.currentTimeMillis()))
        val targetKey = conn.key()
        for (existing in getRecentConnections()) {
            if (existing.key() != targetKey && updated.size < MAX_RECENT) {
                updated.add(existing)
            }
        }
        saveList(updated)
    }

    fun removeConnection(conn: SavedConnection) {
        val targetKey = conn.key()
        saveList(getRecentConnections().filter { it.key() != targetKey })
    }

    private fun saveList(list: List<SavedConnection>) {
        val arr = JSONArray()
        for (c in list) {
            arr.put(
                JSONObject().apply {
                    put("host", c.host)
                    put("port", c.port)
                    put("pin", c.pin)
                    put("label", c.label)
                    put("lastUsedMs", c.lastUsedMs)
                }
            )
        }
        prefs.edit().putString(KEY_RECENT, arr.toString()).apply()
    }

    companion object {
        private const val PREFS_NAME = "nrfw_companion_prefs"
        private const val KEY_RECENT = "recent_connections_v1"
        private const val KEY_AUTO_CONNECT = "auto_connect"
        private const val KEY_SOUND_ENABLED = "ui_sfx_enabled"
        private const val MAX_RECENT = 8
    }
}
