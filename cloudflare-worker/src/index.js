/**
 * NRFW Open Beta External Trainer & nrfw_zh Chinese Patch — Update Worker
 *
 * Endpoints:
 *   GET  /                     Health & configuration summary
 *   GET  /health               Health check
 *   GET  /manifest.json        Update manifest (R2 -> KV -> inline DEFAULT_MANIFEST)
 *   GET  /api/v1/manifest      Alias for /manifest.json
 *   GET  /files/<filename>     Stream release binary from R2 or GITHUB_RELEASE_BASE proxy
 *   HEAD /files/<filename>     Metadata check for release file
 *
 * Zero external dependencies — works with both `wrangler deploy` and Cloudflare Dashboard Quick Edit.
 */

const DEFAULT_MANIFEST = {
  schemaVersion: 1,
  updatedAt: "2026-12-18T16:00:00Z",
  notice: "",
  channels: {
    trainer: {
      version: "0.2.1",
      publishedAt: "2026-12-18",
      // "direct": 一键自动下载 + SHA-256 校验 + 自动替换重启
      // "external_link": 弹出更新提示并跳转到 externalUrl（如 QQ 闪传）
      mode: "external_link",
      changelog: "v0.2.1：纯外部单文件修改器，支持实时锁血/锁体力/无限专注/无敌防死/隐身、等级与24职业洞察、可视化背包物品刷取与词条编辑、修改器/汉化包在线探测与 F9 汉化热重载。",
      externalUrl: "https://qfile.qq.com/q/wUFhvD1n0s",
      externalLabel: "前往 QQ 闪传下载修改器",
      files: []
    },
    zh_patch: {
      version: "0.2.5",
      publishedAt: "2026-12-18",
      mode: "external_link",
      changelog: "Open Beta 独立汉化优化补丁 v0.2.5：1,985 条翻译纠错与补全 + 65 处硬编码 UI 修复 + F8 双向热切换 + F9 热重载。",
      externalUrl: "https://qfile.qq.com/q/wUFhvD1n0s",
      externalLabel: "前往 QQ 闪传下载汉化包",
      files: [
        {
          name: "version.dll",
          url: "/files/version.dll",
          sha256: "664a84368f24e91a12778e1f1ab2c1d54d1c3cfec5cc01074976ea1d35eb2eca",
          size: 290816
        },
        {
          name: "runtime_patch_delta.json",
          url: "/files/runtime_patch_delta.json",
          sha256: "197d8cd208508f158228e62ca38da40546008c81056d22c07b3eaa9c07e648c5",
          size: 372755
        }
      ]
    }
  }
};

const SAFE_FILENAME_RE = /^[A-Za-z0-9][A-Za-z0-9._-]{0,127}$/;

function corsHeaders(extra = {}) {
  return {
    "Access-Control-Allow-Origin": "*",
    "Access-Control-Allow-Methods": "GET, HEAD, OPTIONS",
    "Access-Control-Allow-Headers": "Content-Type, If-None-Match",
    "X-Content-Type-Options": "nosniff",
    ...extra
  };
}

function jsonResponse(data, status = 200, extraHeaders = {}) {
  const body = typeof data === "string" ? data : JSON.stringify(data, null, 2);
  return new Response(body, {
    status,
    headers: corsHeaders({
      "Content-Type": "application/json; charset=utf-8",
      ...extraHeaders
    })
  });
}

function contentTypeForFile(filename) {
  const lower = filename.toLowerCase();
  if (lower.endsWith(".json")) return "application/json; charset=utf-8";
  if (lower.endsWith(".txt") || lower.endsWith(".md")) return "text/plain; charset=utf-8";
  if (lower.endsWith(".zip")) return "application/zip";
  if (lower.endsWith(".exe") || lower.endsWith(".dll")) return "application/octet-stream";
  return "application/octet-stream";
}

function parsePositiveInt(val, fallback) {
  const n = Number.parseInt(String(val ?? ""), 10);
  return Number.isFinite(n) && n >= 0 ? n : fallback;
}

async function handleManifest(request, env) {
  const cacheSec = parsePositiveInt(env.MANIFEST_CACHE_SECONDS, 60);
  const cacheControl = `public, max-age=${cacheSec}`;
  const isHead = request.method === "HEAD";
  const ifNoneMatch = request.headers.get("If-None-Match");

  // 1. Prefer manifest.json stored in R2 bucket
  if (env.RELEASES_BUCKET && typeof env.RELEASES_BUCKET.get === "function") {
    const obj = isHead && typeof env.RELEASES_BUCKET.head === "function"
      ? await env.RELEASES_BUCKET.head("manifest.json")
      : await env.RELEASES_BUCKET.get("manifest.json");
    if (obj) {
      const headers = corsHeaders({
        "Content-Type": "application/json; charset=utf-8",
        "Cache-Control": cacheControl,
        "X-Manifest-Source": "r2"
      });
      if (obj.httpEtag) {
        headers["ETag"] = obj.httpEtag;
        if (ifNoneMatch && ifNoneMatch === obj.httpEtag) {
          if (!isHead && obj.body && typeof obj.body.cancel === "function") {
            await obj.body.cancel();
          }
          return new Response(null, { status: 304, headers });
        }
      }
      if (typeof obj.size === "number") {
        headers["Content-Length"] = String(obj.size);
      }
      if (isHead) {
        return new Response(null, { status: 200, headers });
      }
      return new Response(obj.body, { status: 200, headers });
    }
  }

  // 2. Fallback to KV namespace if configured
  if (env.MANIFEST_KV && typeof env.MANIFEST_KV.get === "function") {
    const raw = await env.MANIFEST_KV.get("manifest.json");
    if (raw) {
      if (isHead) {
        return new Response(null, {
          status: 200,
          headers: corsHeaders({
            "Content-Type": "application/json; charset=utf-8",
            "Cache-Control": cacheControl,
            "X-Manifest-Source": "kv"
          })
        });
      }
      return jsonResponse(raw, 200, {
        "Cache-Control": cacheControl,
        "X-Manifest-Source": "kv"
      });
    }
  }

  // 3. Built-in DEFAULT_MANIFEST fallback (works out-of-the-box)
  const payload = JSON.stringify(DEFAULT_MANIFEST, null, 2);
  if (isHead) {
    return new Response(null, {
      status: 200,
      headers: corsHeaders({
        "Content-Type": "application/json; charset=utf-8",
        "Cache-Control": cacheControl,
        "X-Manifest-Source": "inline"
      })
    });
  }
  return jsonResponse(payload, 200, {
    "Cache-Control": cacheControl,
    "X-Manifest-Source": "inline"
  });
}

async function handleFileDownload(request, env, rawName) {
  let filename = "";
  try {
    filename = decodeURIComponent(rawName);
  } catch {
    return jsonResponse({ error: "Invalid filename encoding" }, 400);
  }

  if (!SAFE_FILENAME_RE.test(filename) || filename.includes("..")) {
    return jsonResponse({ error: "Invalid filename" }, 400);
  }

  const cacheSec = parsePositiveInt(env.FILE_CACHE_SECONDS, 300);
  const cacheControl = `public, max-age=${cacheSec}`;
  const isHead = request.method === "HEAD";

  // 1. Stream from Cloudflare R2 bucket if configured
  const ifNoneMatch = request.headers.get("If-None-Match");
  if (env.RELEASES_BUCKET && typeof env.RELEASES_BUCKET.get === "function") {
    const obj = isHead && typeof env.RELEASES_BUCKET.head === "function"
      ? await env.RELEASES_BUCKET.head(filename)
      : await env.RELEASES_BUCKET.get(filename);

    if (obj) {
      const headers = new Headers(corsHeaders({
        "Content-Type": obj.httpMetadata?.contentType || contentTypeForFile(filename),
        "Content-Disposition": `attachment; filename="${filename}"`,
        "Cache-Control": cacheControl,
        "X-File-Source": "r2"
      }));
      if (obj.httpEtag) {
        headers.set("ETag", obj.httpEtag);
        if (ifNoneMatch && ifNoneMatch === obj.httpEtag) {
          if (!isHead && obj.body && typeof obj.body.cancel === "function") {
            await obj.body.cancel();
          }
          return new Response(null, { status: 304, headers });
        }
      }
      if (typeof obj.size === "number") {
        headers.set("Content-Length", String(obj.size));
      }
      return new Response(isHead ? null : obj.body, { status: 200, headers });
    }
  }

  // 2. Optional GitHub Release proxy fallback (streams through your custom domain)
  const ghBase = String(env.GITHUB_RELEASE_BASE || "").trim().replace(/\/+$/, "");
  if (ghBase.startsWith("https://")) {
    const upstreamUrl = `${ghBase}/${encodeURIComponent(filename)}`;
    let upstream;
    try {
      upstream = await fetch(upstreamUrl, {
        method: isHead ? "HEAD" : "GET",
        redirect: "follow",
        headers: {
          "User-Agent": "NRFW-OpenBeta-Update-Worker/0.2.1"
        }
      });
    } catch (err) {
      return jsonResponse(
        {
          error: "Upstream fetch failed",
          file: filename,
          detail: String(err?.message || err)
        },
        502
      );
    }

    if (upstream.ok) {
      const headers = new Headers(corsHeaders({
        "Content-Type": contentTypeForFile(filename),
        "Content-Disposition": `attachment; filename="${filename}"`,
        "Cache-Control": cacheControl,
        "X-File-Source": "github-proxy"
      }));
      const len = upstream.headers.get("Content-Length");
      if (len) headers.set("Content-Length", len);
      const etag = upstream.headers.get("ETag");
      if (etag) headers.set("ETag", etag);
      return new Response(isHead ? null : upstream.body, { status: 200, headers });
    }

    return jsonResponse(
      {
        error: "File not found in R2 or GitHub Release upstream",
        file: filename,
        upstreamStatus: upstream.status
      },
      upstream.status === 404 ? 404 : 502
    );
  }

  return jsonResponse(
    {
      error: "File not found (configure RELEASES_BUCKET R2 binding or GITHUB_RELEASE_BASE, or switch manifest mode to external_link)",
      file: filename
    },
    404
  );
}

export default {
  async fetch(request, env = {}) {
    try {
      if (request.method === "OPTIONS") {
        return new Response(null, { status: 204, headers: corsHeaders() });
      }

      if (request.method !== "GET" && request.method !== "HEAD") {
        return jsonResponse({ error: "Method Not Allowed" }, 405);
      }

      const safeEnv = env || {};
      const url = new URL(request.url);
      const path = url.pathname;

      if (path === "/" || path === "/health") {
        if (request.method === "HEAD") {
          return new Response(null, {
            status: 200,
            headers: corsHeaders({ "Content-Type": "application/json; charset=utf-8" })
          });
        }
        return jsonResponse({
          ok: true,
          service: "nrfw-openbeta-updater",
          endpoints: ["/manifest.json", "/api/v1/manifest", "/files/<filename>"],
          storage: {
            r2Configured: Boolean(safeEnv.RELEASES_BUCKET),
            kvConfigured: Boolean(safeEnv.MANIFEST_KV),
            githubProxyConfigured: Boolean(String(safeEnv.GITHUB_RELEASE_BASE || "").trim())
          }
        });
      }

      if (path === "/manifest.json" || path === "/api/v1/manifest") {
        return await handleManifest(request, safeEnv);
      }

      if (path.startsWith("/files/")) {
        const rest = path.slice("/files/".length);
        if (!rest || rest.includes("/")) {
          return jsonResponse({ error: "Only flat filenames under /files/<name> are supported" }, 400);
        }
        return await handleFileDownload(request, safeEnv, rest);
      }

      return jsonResponse({ error: "Not Found" }, 404);
    } catch (err) {
      return jsonResponse(
        { error: "Internal Server Error", detail: String(err?.message || err) },
        500
      );
    }
  }
};
