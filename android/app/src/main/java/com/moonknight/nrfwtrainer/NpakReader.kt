// ============================================================================
// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/1815c6081126
// See LICENSE and NOTICE in the repository root.
// ============================================================================

package com.moonknight.nrfwtrainer

import android.content.Context
import android.content.res.AssetFileDescriptor
import android.util.Log
import java.io.FileInputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.nio.channels.FileChannel

/**
 * Zero-copy reader for bundled NPAK v1 archive (assets/nrfw_assets.pak).
 *
 * Binary format (little-endian):
 *   PakHeader (16B): magic "NPAK", uint32 version=1, uint32 entryCount, uint32 reserved=0
 *   PakEntry  (12B * entryCount): uint32 offset, uint32 size, uint16 width, uint16 height
 *   Raw PNG bytes at [offset, offset + size).
 *
 * Uses AssetManager.openFd() + FileChannel.map(READ_ONLY) when uncompressed in APK
 * (guaranteed by androidResources { noCompress += "pak" }), with a safe stream fallback.
 */
class NpakReader(context: Context, private val assetPath: String = "nrfw_assets.pak") {
    private class Entry(val offset: Long, val size: Int, val width: Int, val height: Int)

    private var mappedBuffer: ByteBuffer? = null
    private var entries: Array<Entry> = emptyArray()
    private var pakLength: Long = 0L

    val isLoaded: Boolean get() = entries.isNotEmpty() && mappedBuffer != null
    val entryCount: Int get() = entries.size

    init {
        load(context)
    }

    private fun load(context: Context) {
        try {
            val buf = tryOpenMapped(context) ?: tryOpenStream(context)
            if (buf == null) {
                Log.w(TAG, "Failed to open bundled NPAK asset: $assetPath")
                return
            }
            buf.order(ByteOrder.LITTLE_ENDIAN)
            if (buf.capacity() < HEADER_SIZE) {
                Log.e(TAG, "NPAK truncated header: ${buf.capacity()} bytes")
                return
            }
            val m0 = buf.get(0).toInt().toChar()
            val m1 = buf.get(1).toInt().toChar()
            val m2 = buf.get(2).toInt().toChar()
            val m3 = buf.get(3).toInt().toChar()
            if ("$m0$m1$m2$m3" != "NPAK") {
                Log.e(TAG, "Invalid NPAK magic")
                return
            }
            val version = buf.getInt(4)
            val count = buf.getInt(8)
            if (version != 1 || count <= 0 || count > MAX_ENTRIES) {
                Log.e(TAG, "Unsupported NPAK header: version=$version count=$count")
                return
            }
            val dirEnd = HEADER_SIZE.toLong() + count.toLong() * ENTRY_SIZE.toLong()
            if (dirEnd > buf.capacity().toLong()) {
                Log.e(TAG, "NPAK truncated directory: $dirEnd > ${buf.capacity()}")
                return
            }
            val totalLen = buf.capacity().toLong()
            val parsed = Array(count) { idx ->
                val base = HEADER_SIZE + idx * ENTRY_SIZE
                val off = buf.getInt(base).toLong() and 0xFFFFFFFFL
                val sz = buf.getInt(base + 4).toLong() and 0xFFFFFFFFL
                val w = buf.getShort(base + 8).toInt() and 0xFFFF
                val h = buf.getShort(base + 10).toInt() and 0xFFFF
                if (sz > Int.MAX_VALUE || off < dirEnd || off + sz > totalLen) {
                    Entry(0L, 0, 0, 0)
                } else {
                    Entry(off, sz.toInt(), w, h)
                }
            }
            mappedBuffer = buf
            entries = parsed
            pakLength = totalLen
            Log.i(TAG, "Loaded NPAK: $count entries ($totalLen bytes)")
        } catch (e: Exception) {
            Log.e(TAG, "Error loading NPAK", e)
        }
    }

    private fun tryOpenMapped(context: Context): ByteBuffer? {
        var afd: AssetFileDescriptor? = null
        return try {
            afd = context.assets.openFd(assetPath)
            FileInputStream(afd.fileDescriptor).use { fis ->
                fis.channel.map(FileChannel.MapMode.READ_ONLY, afd.startOffset, afd.length)
            }
        } catch (e: Exception) {
            Log.w(TAG, "openFd mmap unavailable for $assetPath, falling back to stream: ${e.message}")
            null
        } finally {
            try {
                afd?.close()
            } catch (_: Exception) {
            }
        }
    }

    private fun tryOpenStream(context: Context): ByteBuffer? {
        return try {
            context.assets.open(assetPath).use { input ->
                val bytes = input.readBytes()
                ByteBuffer.wrap(bytes)
            }
        } catch (e: Exception) {
            Log.e(TAG, "Stream fallback failed for $assetPath", e)
            null
        }
    }

    /**
     * Thread-safe lookup returning a fresh copy of the raw PNG bytes for [index],
     * or null if out of bounds or invalid.
     */
    fun readEntryBytes(index: Int): ByteArray? {
        val buf = mappedBuffer ?: return null
        if (index < 0 || index >= entries.size) return null
        val entry = entries[index]
        if (entry.size <= 0 || entry.offset + entry.size.toLong() > pakLength) return null
        val out = ByteArray(entry.size)
        val view = buf.duplicate()
        view.position(entry.offset.toInt())
        view.get(out, 0, entry.size)
        return out
    }

    companion object {
        private const val TAG = "NpakReader"
        private const val HEADER_SIZE = 16
        private const val ENTRY_SIZE = 12
        private const val MAX_ENTRIES = 16384
    }
}
