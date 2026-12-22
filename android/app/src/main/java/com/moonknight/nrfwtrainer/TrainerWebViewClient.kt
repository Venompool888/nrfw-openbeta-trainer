// ============================================================================
// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/f2975fac53da
// See LICENSE and NOTICE in the repository root.
// ============================================================================

package com.moonknight.nrfwtrainer

import android.content.Context
import android.net.Uri
import android.util.Log
import android.webkit.WebResourceError
import android.webkit.WebResourceRequest
import android.webkit.WebResourceResponse
import android.webkit.WebView
import android.webkit.WebViewClient
import org.json.JSONObject
import java.io.ByteArrayInputStream
import java.nio.charset.StandardCharsets

/**
 * Intercepts requests to virtual origin https://nrfw.local:
 *   - /mobile/, /shared/, /icons/, /manifest.json -> served from APK assets/web/...
 *   - /api/assets/{index}.png                     -> served directly from bundled NpakReader (zero LAN round-trips)
 *
 * Injects window.NRFW_API_BASE, window.NRFW_ASSET_BASE, window.NRFW_PIN,
 * and android-native-insets flag so WebView avoids double-padding with native cutout/bar insets.
 */
class TrainerWebViewClient(
    private val context: Context,
    private val npakReader: NpakReader,
    private val apiBaseProvider: () -> String,
    private val pinProvider: () -> String,
    private val onMainFrameError: (String) -> Unit
) : WebViewClient() {

    private val virtualHost = Uri.parse(Provenance.VIRTUAL_ORIGIN).host.orEmpty()

    override fun shouldInterceptRequest(view: WebView, request: WebResourceRequest): WebResourceResponse? {
        val uri = request.url ?: return null
        if (!uri.host.equals(virtualHost, ignoreCase = true)) {
            return null
        }

        val rawPath = uri.path ?: "/"
        if (rawPath.contains("..") || rawPath.contains('\\') || rawPath.contains('\u0000')) {
            return textResponse(400, "Bad Request", "Invalid path")
        }

        // 1. Bundled sprite/item/class icon from NPAK archive
        if (rawPath.startsWith("/api/assets/") && rawPath.endsWith(".png")) {
            val idStr = rawPath.removePrefix("/api/assets/").removeSuffix(".png")
            val index = idStr.toIntOrNull()
            if (index != null) {
                val pngBytes = npakReader.readEntryBytes(index)
                if (pngBytes != null) {
                    return WebResourceResponse(
                        "image/png",
                        null,
                        200,
                        "OK",
                        mapOf(
                            "Access-Control-Allow-Origin" to "*",
                            "Cache-Control" to "public, max-age=31536000, immutable"
                        ),
                        ByteArrayInputStream(pngBytes)
                    )
                }
            }
            return textResponse(404, "Not Found", "Asset not found")
        }

        // 2. Bundled Web UI files under assets/web/
        val assetSubPath = when {
            rawPath == "/" || rawPath == "/mobile" || rawPath == "/mobile/" -> "mobile/index.html"
            rawPath == "/favicon.ico" -> return emptyResponse(204, "No Content")
            else -> rawPath.trimStart('/')
        }

        val fullAssetPath = "web/$assetSubPath"
        return try {
            context.assets.open(fullAssetPath).use { input ->
                val rawBytes = input.readBytes()
                val mime = mimeTypeFor(assetSubPath)
                val finalBytes = if (mime.startsWith("text/html")) {
                    injectRuntimeGlobals(rawBytes)
                } else {
                    rawBytes
                }
                val encoding = if (isTextMime(mime)) "UTF-8" else null
                if (mime.startsWith("audio/")) {
                    Log.d(TAG, "Served audio asset: $fullAssetPath ($mime, ${finalBytes.size} B)")
                }
                val cacheControl = when {
                    mime.startsWith("text/html") -> "no-store"
                    mime.startsWith("audio/") -> "public, max-age=86400"
                    else -> "no-cache"
                }
                WebResourceResponse(
                    mime.substringBefore(';'),
                    encoding,
                    200,
                    "OK",
                    mapOf(
                        "Access-Control-Allow-Origin" to "*",
                        "Cache-Control" to cacheControl
                    ),
                    ByteArrayInputStream(finalBytes)
                )
            }
        } catch (e: Exception) {
            Log.w(TAG, "Missing bundled web asset: $fullAssetPath")
            textResponse(404, "Not Found", "Missing asset: $assetSubPath")
        }
    }

    override fun onPageFinished(view: WebView, url: String?) {
        super.onPageFinished(view, url)
        view.evaluateJavascript(
            "document.documentElement.classList.add('android-native-insets');" +
                "window.__nrfwSetNativeInsets?.(true,0,0,0,0);" +
                "try{var _s=localStorage.getItem('nrfw_ui_sfx_enabled');if(_s==='0'||_s==='1'){window.AndroidSfx?.setSoundEnabled?.(_s==='1');}}catch(_e){}",
            null
        )
    }

    private fun injectRuntimeGlobals(htmlBytes: ByteArray): ByteArray {
        val html = String(htmlBytes, StandardCharsets.UTF_8)
        val apiBaseJson = JSONObject.quote(apiBaseProvider())
        val assetBaseJson = JSONObject.quote(Provenance.VIRTUAL_ORIGIN)
        val pinJson = JSONObject.quote(pinProvider())
        val clientVerJson = JSONObject.quote(VersionCompat.normalizeVersion(BuildConfig.VERSION_NAME))
        val scriptTag = buildString {
            append("<script>")
            append("document.documentElement.classList.add('android-native-insets');")
            append("window.NRFW_API_BASE=").append(apiBaseJson).append(';')
            append("window.NRFW_ASSET_BASE=").append(assetBaseJson).append(';')
            append("window.NRFW_PIN=").append(pinJson).append(';')
            append("window.NRFW_CLIENT_VERSION=").append(clientVerJson).append(';')
            append("window.NRFW_IS_ANDROID=true;")
            append("</script>")
        }

        val headRegex = Regex("<head[^>]*>", RegexOption.IGNORE_CASE)
        val match = headRegex.find(html)
        val injected = if (match != null) {
            val insertPos = match.range.last + 1
            html.substring(0, insertPos) + scriptTag + html.substring(insertPos)
        } else {
            scriptTag + html
        }
        return injected.toByteArray(StandardCharsets.UTF_8)
    }

    override fun shouldOverrideUrlLoading(view: WebView, request: WebResourceRequest): Boolean {
        val uri = request.url ?: return false
        val scheme = uri.scheme?.lowercase().orEmpty()
        if (scheme == "http" || scheme == "https") {
            if (uri.host.equals(virtualHost, ignoreCase = true)) {
                val path = uri.path.orEmpty()
                if (path == "/pc" || path.startsWith("/pc/")) {
                    val base = apiBaseProvider().trimEnd('/')
                    val pin = pinProvider()
                    val pcUrl = if (pin.isNotEmpty()) "$base/pc/?pin=${Uri.encode(pin)}" else "$base/pc/"
                    return try {
                        val intent = android.content.Intent(android.content.Intent.ACTION_VIEW, Uri.parse(pcUrl))
                        intent.addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK)
                        context.startActivity(intent)
                        true
                    } catch (_: Exception) {
                        true
                    }
                }
                return false
            }
            return try {
                val intent = android.content.Intent(android.content.Intent.ACTION_VIEW, uri)
                intent.addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK)
                context.startActivity(intent)
                true
            } catch (_: Exception) {
                false
            }
        }
        return true
    }

    override fun onReceivedError(
        view: WebView,
        request: WebResourceRequest,
        error: WebResourceError
    ) {
        super.onReceivedError(view, request, error)
        if (request.isForMainFrame) {
            val msg = error.description?.toString().orEmpty().ifBlank { "Unknown WebView error" }
            onMainFrameError(msg)
        }
    }

    private fun mimeTypeFor(path: String): String {
        val lower = path.lowercase()
        return when {
            lower.endsWith("manifest.json") -> "application/manifest+json; charset=utf-8"
            lower.endsWith(".html") || lower.endsWith(".htm") -> "text/html; charset=utf-8"
            lower.endsWith(".css") -> "text/css; charset=utf-8"
            lower.endsWith(".js") || lower.endsWith(".mjs") -> "application/javascript; charset=utf-8"
            lower.endsWith(".json") -> "application/json; charset=utf-8"
            lower.endsWith(".png") -> "image/png"
            lower.endsWith(".svg") -> "image/svg+xml"
            lower.endsWith(".ico") -> "image/x-icon"
            lower.endsWith(".webp") -> "image/webp"
            lower.endsWith(".woff2") -> "font/woff2"
            lower.endsWith(".mp3") -> "audio/mpeg"
            lower.endsWith(".wav") -> "audio/wav"
            lower.endsWith(".ogg") -> "audio/ogg"
            else -> "application/octet-stream"
        }
    }

    private fun isTextMime(mime: String): Boolean {
        return mime.startsWith("text/") ||
            mime.startsWith("application/javascript") ||
            mime.startsWith("application/json") ||
            mime.startsWith("application/manifest+json") ||
            mime.startsWith("image/svg+xml")
    }

    private fun textResponse(code: Int, reason: String, body: String): WebResourceResponse {
        return WebResourceResponse(
            "text/plain",
            "UTF-8",
            code,
            reason,
            mapOf("Access-Control-Allow-Origin" to "*"),
            ByteArrayInputStream(body.toByteArray(StandardCharsets.UTF_8))
        )
    }

    private fun emptyResponse(code: Int, reason: String): WebResourceResponse {
        return WebResourceResponse(
            "text/plain",
            "UTF-8",
            code,
            reason,
            mapOf("Access-Control-Allow-Origin" to "*"),
            ByteArrayInputStream(ByteArray(0))
        )
    }

    companion object {
        private const val TAG = "TrainerWebViewClient"
    }
}
