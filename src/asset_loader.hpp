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
#include <list>
#include <unordered_map>

namespace trainer {

struct DecodedSprite {
    HBITMAP hBitmap = nullptr;
    int width = 0;
    int height = 0;
};

// Zero-dependency Win32 WIC (windowscodecs.dll) + AlphaBlend (msimg32.dll) loader
// for the embedded NPAK binary resource (RCDATA). Lazily decodes PNG entries into
// premultiplied 32-bit BGRA DIBSections with a bounded LRU cache for item icons
// (pinning UI chrome + class crests permanently so GDI objects stay strictly bounded).
class AssetLoader {
public:
    static constexpr size_t kDefaultMaxUnpinnedSprites = 256;

    AssetLoader() = default;
    ~AssetLoader();

    AssetLoader(const AssetLoader&) = delete;
    AssetLoader& operator=(const AssetLoader&) = delete;

    bool Initialize(HINSTANCE hInst, uint32_t resourceId,
                    size_t maxUnpinnedSprites = kDefaultMaxUnpinnedSprites);
    void Shutdown();

    bool IsLoaded() const noexcept { return moonknightAssetPakData_ != nullptr && entryCount_ > 0; }
    uint32_t EntryCount() const noexcept { return entryCount_; }

    // Lazily decodes and returns a cached 32bpp premultiplied BGRA bitmap.
    // Set pin=true for frequently reused UI sprites & 25 class crests; false for item icons (LRU-bounded).
    const DecodedSprite* GetSprite(uint32_t assetIndex, bool pin = false);

    bool DrawSprite(HDC hdc, uint32_t assetIndex, const RECT& dstRc,
                    BYTE alpha = 255, bool keepAspect = true, bool pin = false);

    bool DrawSpriteTinted(HDC hdc, uint32_t assetIndex, const RECT& dstRc,
                          COLORREF tintRgb, BYTE alpha = 255, bool keepAspect = true, bool pin = true);

    bool DrawSpriteCover(HDC hdc, uint32_t assetIndex, const RECT& dstRc,
                         BYTE alpha = 255, bool pin = true);

    bool DrawSpriteRoundedCover(HDC hdc, uint32_t assetIndex, const RECT& dstRc,
                                int radius, BYTE alpha = 255, bool pin = true);

    bool DrawSpriteStretchRounded(HDC hdc, uint32_t assetIndex, const RECT& dstRc,
                                  int radius, BYTE alpha = 255, bool pin = true);

    bool DrawSpriteBarFill(HDC hdc, uint32_t assetIndex, const RECT& dstRc,
                           float ratio, BYTE alpha = 255, bool pin = true);

private:
#pragma pack(push, 1)
    struct PakHeader {
        char magic[4];
        uint32_t version;
        uint32_t entryCount;
        uint32_t reserved;
    };
    struct PakDirEntry {
        uint32_t offset;
        uint32_t size;
        uint16_t width;
        uint16_t height;
    };
#pragma pack(pop)

    struct CacheNode {
        DecodedSprite sprite{};
        bool pinned = false;
        std::list<uint32_t>::iterator lruIt{};
    };

    bool MoonKnightDecodePngToBitmap(const uint8_t* pngData, uint32_t pngSize, DecodedSprite& out);
    void EvictIfNeeded();

    const uint8_t* moonknightAssetPakData_ = nullptr;
    uint32_t pakSize_ = 0;
    uint32_t entryCount_ = 0;
    const PakDirEntry* dir_ = nullptr;

    void* wicFactory_ = nullptr; // IWICImagingFactory*
    bool comOwned_ = false;
    HDC memDc_ = nullptr;

    size_t maxUnpinned_ = kDefaultMaxUnpinnedSprites;
    std::list<uint32_t> lruOrder_; // front = most recently used, back = eviction victim
    std::unordered_map<uint32_t, CacheNode> venompoolBitmapCache_;
    std::unordered_map<uint64_t, DecodedSprite> tintedSpriteCache_;
};

} // namespace trainer
