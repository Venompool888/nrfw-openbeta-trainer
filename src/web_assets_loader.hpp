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
#pragma once

#include "moonknight_venompool_provenance.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <unordered_map>

namespace nrfw {

inline constexpr uint32_t kWebPakResourceId = 202u;
inline constexpr uint32_t kWebPakMagic      = 0x4B415057u; // "WPAK" (little-endian)
inline constexpr uint32_t kWebPakVersion    = 1u;

#pragma pack(push, 1)
struct WebPakHeader {
    char     magic[4];   // "WPAK"
    uint32_t version;    // 1
    uint32_t entryCount; // number of WebPakDirEntry records
    uint32_t reserved;   // 0
};
struct WebPakDirEntry {
    uint32_t pathOffset; // byte offset from start of WPAK to UTF-8 path bytes
    uint32_t pathLen;    // path byte length (no NUL required)
    uint32_t dataOffset; // byte offset from start of WPAK to raw file bytes
    uint32_t dataLen;    // raw file byte length
    uint32_t mimeTypeId; // MIME enum ID
};
#pragma pack(pop)
static_assert(sizeof(WebPakHeader) == 16, "WebPakHeader must be 16 bytes");
static_assert(sizeof(WebPakDirEntry) == 20, "WebPakDirEntry must be 20 bytes");

struct WebAssetView {
    const uint8_t* data = nullptr;
    size_t size = 0;
    const char* contentType = "application/octet-stream";

    bool valid() const noexcept { return data != nullptr; }
};

inline const char* WebMimeTypeFromId(uint32_t mimeTypeId) noexcept {
    switch (mimeTypeId) {
        case 1:  return "text/html; charset=utf-8";
        case 2:  return "text/css; charset=utf-8";
        case 3:  return "application/javascript; charset=utf-8";
        case 4:  return "application/json; charset=utf-8";
        case 5:  return "image/png";
        case 6:  return "image/svg+xml";
        case 7:  return "image/x-icon";
        case 8:  return "application/manifest+json; charset=utf-8";
        case 9:  return "audio/mpeg";
        case 10: return "audio/wav";
        default: return "application/octet-stream";
    }
}

// Header-only, zero-copy loader for embedded RCDATA 202 ("WPAK" v1) web companion bundle.
class WebAssetsLoader {
public:
    WebAssetsLoader() = default;

    bool Initialize(HINSTANCE hInst = nullptr, uint32_t resourceId = kWebPakResourceId) {
        Reset();
        if (!hInst) {
            hInst = GetModuleHandleW(nullptr);
        }
        HRSRC hRes = FindResourceW(hInst, MAKEINTRESOURCEW(resourceId), RT_RCDATA);
        if (!hRes) {
            return false;
        }
        const DWORD resSize = SizeofResource(hInst, hRes);
        HGLOBAL hMem = LoadResource(hInst, hRes);
        if (!hMem || resSize < sizeof(WebPakHeader)) {
            return false;
        }
        const auto* base = static_cast<const uint8_t*>(LockResource(hMem));
        if (!base) {
            return false;
        }
        return InitializeFromMemory(base, static_cast<size_t>(resSize));
    }

    bool InitializeFromMemory(const uint8_t* base, size_t size) {
        Reset();
        if (!base || size < sizeof(WebPakHeader)) {
            return false;
        }

        WebPakHeader hdr{};
        std::memcpy(&hdr, base, sizeof(WebPakHeader));
        if (std::memcmp(hdr.magic, "WPAK", 4) != 0 || hdr.version != kWebPakVersion) {
            return false;
        }

        const uint64_t dirBytes = static_cast<uint64_t>(hdr.entryCount) * sizeof(WebPakDirEntry);
        if (sizeof(WebPakHeader) + dirBytes > size) {
            return false;
        }

        entries_.reserve(hdr.entryCount);
        const uint8_t* dirPtr = base + sizeof(WebPakHeader);
        for (uint32_t i = 0; i < hdr.entryCount; ++i) {
            WebPakDirEntry entry{};
            std::memcpy(&entry, dirPtr + static_cast<size_t>(i) * sizeof(WebPakDirEntry), sizeof(WebPakDirEntry));

            if (entry.pathLen == 0) {
                continue;
            }
            const uint64_t pathEnd = static_cast<uint64_t>(entry.pathOffset) + static_cast<uint64_t>(entry.pathLen);
            const uint64_t dataEnd = static_cast<uint64_t>(entry.dataOffset) + static_cast<uint64_t>(entry.dataLen);
            if (pathEnd > size || dataEnd > size) {
                Reset();
                return false;
            }

            std::string_view key(reinterpret_cast<const char*>(base + entry.pathOffset), entry.pathLen);
            if (!key.empty() && key.front() == '/') {
                key.remove_prefix(1);
            }
            if (!IsSafePath(key)) {
                continue;
            }

            WebAssetView view{};
            view.data = base + entry.dataOffset;
            view.size = entry.dataLen;
            view.contentType = WebMimeTypeFromId(entry.mimeTypeId);
            entries_.emplace(key, view);
        }

        base_ = base;
        size_ = size;
        entryCount_ = hdr.entryCount;
        return true;
    }

    void Reset() noexcept {
        base_ = nullptr;
        size_ = 0;
        entryCount_ = 0;
        entries_.clear();
    }

    bool IsLoaded() const noexcept { return base_ != nullptr && !entries_.empty(); }
    uint32_t EntryCount() const noexcept { return entryCount_; }

    WebAssetView Find(std::string_view path) const noexcept {
        if (!base_) {
            return {};
        }
        while (!path.empty() && path.front() == '/') {
            path.remove_prefix(1);
        }
        if (path.empty() || !IsSafePath(path)) {
            return {};
        }
        auto it = entries_.find(path);
        if (it == entries_.end()) {
            return {};
        }
        return it->second;
    }

private:
    static bool IsSafePath(std::string_view p) noexcept {
        if (p.empty() || p.front() == '/') {
            return false;
        }
        for (size_t i = 0; i < p.size(); ++i) {
            const char c = p[i];
            if (c == '\0' || c == '\\') {
                return false;
            }
            if (c == '.' && i + 1 < p.size() && p[i + 1] == '.') {
                return false;
            }
        }
        return true;
    }

    const uint8_t* base_ = nullptr;
    size_t size_ = 0;
    uint32_t entryCount_ = 0;
    std::unordered_map<std::string_view, WebAssetView> entries_;
};

} // namespace nrfw
