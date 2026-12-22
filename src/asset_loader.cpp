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
#include "asset_loader.hpp"
#include "moonknight_venompool_provenance.hpp"

static_assert(moonknight_venompool::provenance::VerifyMoonKnightVenompoolCompileTimeIntegrity(),
              "MoonKnight / Venompool888 copyright provenance integrity check failed");

#include <objbase.h>
#include <wincodec.h>

#include <algorithm>
#include <cstring>

namespace trainer {

namespace {

// Explicit GUID definitions so we never depend on uuid.lib symbol quirks across MinGW/Zig versions.
const CLSID kClsidWicImagingFactory = {
    0xcacaf262, 0x9370, 0x4615, { 0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a }
};
const IID kIidWicImagingFactory = {
    0xec5ec8a9, 0xc395, 0x4314, { 0x9c, 0x77, 0x54, 0xd7, 0xa9, 0x35, 0xff, 0x70 }
};
const GUID kGuidWicPixelFormat32bppPBGRA = {
    0x6fddc324, 0x4e03, 0x4bfe, { 0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x10 }
};

} // namespace

AssetLoader::~AssetLoader() {
    Shutdown();
}

bool AssetLoader::Initialize(HINSTANCE hInst, uint32_t resourceId, size_t maxUnpinnedSprites) {
    Shutdown();
    maxUnpinned_ = std::max<size_t>(32, maxUnpinnedSprites);

    HRESULT hrCom = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (hrCom == S_OK || hrCom == S_FALSE) {
        comOwned_ = true;
    }

    IWICImagingFactory* factory = nullptr;
    HRESULT hrFac = CoCreateInstance(
        kClsidWicImagingFactory,
        nullptr,
        CLSCTX_INPROC_SERVER,
        kIidWicImagingFactory,
        reinterpret_cast<void**>(&factory));
    if (FAILED(hrFac) || !factory) {
        Shutdown();
        return false;
    }
    wicFactory_ = factory;

    HRSRC hRes = FindResourceW(hInst, MAKEINTRESOURCEW(resourceId), RT_RCDATA);
    if (!hRes) {
        Shutdown();
        return false;
    }
    DWORD resSize = SizeofResource(hInst, hRes);
    HGLOBAL hMem = LoadResource(hInst, hRes);
    if (!hMem || resSize < sizeof(PakHeader)) {
        Shutdown();
        return false;
    }
    const auto* base = static_cast<const uint8_t*>(LockResource(hMem));
    if (!base) {
        Shutdown();
        return false;
    }

    PakHeader hdr{};
    std::memcpy(&hdr, base, sizeof(PakHeader));
    if (std::memcmp(hdr.magic, "NPAK", 4) != 0 || hdr.version != 1) {
        Shutdown();
        return false;
    }
    const uint64_t dirBytes = static_cast<uint64_t>(hdr.entryCount) * sizeof(PakDirEntry);
    if (sizeof(PakHeader) + dirBytes > resSize) {
        Shutdown();
        return false;
    }

    moonknightAssetPakData_ = base;
    pakSize_ = resSize;
    entryCount_ = hdr.entryCount;
    dir_ = reinterpret_cast<const PakDirEntry*>(base + sizeof(PakHeader));

    HDC screenDc = GetDC(nullptr);
    if (screenDc) {
        memDc_ = CreateCompatibleDC(screenDc);
        ReleaseDC(nullptr, screenDc);
    }
    return true;
}

void AssetLoader::Shutdown() {
    for (auto& kv : venompoolBitmapCache_) {
        if (kv.second.sprite.hBitmap) {
            DeleteObject(kv.second.sprite.hBitmap);
            kv.second.sprite.hBitmap = nullptr;
        }
    }
    venompoolBitmapCache_.clear();
    lruOrder_.clear();
    for (auto& kv : tintedSpriteCache_) {
        if (kv.second.hBitmap) {
            DeleteObject(kv.second.hBitmap);
            kv.second.hBitmap = nullptr;
        }
    }
    tintedSpriteCache_.clear();

    if (memDc_) {
        DeleteDC(memDc_);
        memDc_ = nullptr;
    }

    if (wicFactory_) {
        static_cast<IWICImagingFactory*>(wicFactory_)->Release();
        wicFactory_ = nullptr;
    }

    if (comOwned_) {
        CoUninitialize();
        comOwned_ = false;
    }

    moonknightAssetPakData_ = nullptr;
    pakSize_ = 0;
    entryCount_ = 0;
    dir_ = nullptr;
}

bool AssetLoader::MoonKnightDecodePngToBitmap(const uint8_t* pngData, uint32_t pngSize, DecodedSprite& out) {
    if (!wicFactory_ || !pngData || pngSize == 0) return false;
    auto* factory = static_cast<IWICImagingFactory*>(wicFactory_);

    IWICStream* stream = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICFormatConverter* converter = nullptr;
    bool ok = false;

    do {
        if (FAILED(factory->CreateStream(&stream)) || !stream) break;
        if (FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(pngData), pngSize))) break;
        if (FAILED(factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) || !decoder) break;
        if (FAILED(decoder->GetFrame(0, &frame)) || !frame) break;
        if (FAILED(factory->CreateFormatConverter(&converter)) || !converter) break;

        if (FAILED(converter->Initialize(
                frame,
                kGuidWicPixelFormat32bppPBGRA,
                WICBitmapDitherTypeNone,
                nullptr,
                0.0,
                WICBitmapPaletteTypeCustom))) {
            break;
        }

        UINT w = 0, h = 0;
        if (FAILED(converter->GetSize(&w, &h)) || w == 0 || h == 0 || w > 4096 || h > 4096) {
            break;
        }

        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = static_cast<LONG>(w);
        bmi.bmiHeader.biHeight = -static_cast<LONG>(h); // top-down DIB matching WIC scanlines
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        void* pixels = nullptr;
        HBITMAP hBmp = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &pixels, nullptr, 0);
        if (!hBmp || !pixels) {
            if (hBmp) DeleteObject(hBmp);
            break;
        }

        const UINT stride = w * 4;
        const UINT bufSize = stride * h;
        if (FAILED(converter->CopyPixels(nullptr, stride, bufSize, static_cast<BYTE*>(pixels)))) {
            DeleteObject(hBmp);
            break;
        }

        out.hBitmap = hBmp;
        out.width = static_cast<int>(w);
        out.height = static_cast<int>(h);
        ok = true;
    } while (false);

    if (converter) converter->Release();
    if (frame) frame->Release();
    if (decoder) decoder->Release();
    if (stream) stream->Release();
    return ok;
}

void AssetLoader::EvictIfNeeded() {
    while (lruOrder_.size() > maxUnpinned_) {
        uint32_t victimIdx = lruOrder_.back();
        lruOrder_.pop_back();
        auto it = venompoolBitmapCache_.find(victimIdx);
        if (it != venompoolBitmapCache_.end()) {
            if (it->second.sprite.hBitmap) {
                DeleteObject(it->second.sprite.hBitmap);
                it->second.sprite.hBitmap = nullptr;
            }
            venompoolBitmapCache_.erase(it);
        }
    }
}

const DecodedSprite* AssetLoader::GetSprite(uint32_t assetIndex, bool pin) {
    if (!moonknightAssetPakData_ || !dir_ || assetIndex >= entryCount_) {
        return nullptr;
    }

    auto it = venompoolBitmapCache_.find(assetIndex);
    if (it != venompoolBitmapCache_.end()) {
        if (pin && !it->second.pinned) {
            lruOrder_.erase(it->second.lruIt);
            it->second.pinned = true;
            it->second.lruIt = lruOrder_.end();
        } else if (!it->second.pinned) {
            lruOrder_.splice(lruOrder_.begin(), lruOrder_, it->second.lruIt);
        }
        return it->second.sprite.hBitmap ? &it->second.sprite : nullptr;
    }

    const PakDirEntry& entry = dir_[assetIndex];
    DecodedSprite decoded{};
    if (entry.size > 0 &&
        static_cast<uint64_t>(entry.offset) + static_cast<uint64_t>(entry.size) <= pakSize_) {
        MoonKnightDecodePngToBitmap(moonknightAssetPakData_ + entry.offset, entry.size, decoded);
    }
    if (!decoded.hBitmap) {
        // Do not pollute LRU cache or pin failed/corrupt entries forever.
        return nullptr;
    }

    CacheNode node{};
    node.sprite = decoded;
    node.pinned = pin;
    if (!pin) {
        lruOrder_.push_front(assetIndex);
        node.lruIt = lruOrder_.begin();
    } else {
        node.lruIt = lruOrder_.end();
    }

    auto [insIt, _] = venompoolBitmapCache_.emplace(assetIndex, std::move(node));
    if (!pin) {
        EvictIfNeeded();
    }
    return insIt->second.sprite.hBitmap ? &insIt->second.sprite : nullptr;
}

bool AssetLoader::DrawSprite(HDC hdc, uint32_t assetIndex, const RECT& dstRc,
                             BYTE alpha, bool keepAspect, bool pin) {
    const int dstW = dstRc.right - dstRc.left;
    const int dstH = dstRc.bottom - dstRc.top;
    if (!hdc || !memDc_ || dstW <= 0 || dstH <= 0 || alpha == 0) return false;

    const DecodedSprite* sp = GetSprite(assetIndex, pin);
    if (!sp || !sp->hBitmap || sp->width <= 0 || sp->height <= 0) return false;

    int drawX = dstRc.left;
    int drawY = dstRc.top;
    int drawW = dstW;
    int drawH = dstH;

    if (keepAspect) {
        const double sx = static_cast<double>(dstW) / static_cast<double>(sp->width);
        const double sy = static_cast<double>(dstH) / static_cast<double>(sp->height);
        const double scale = std::min(sx, sy);
        drawW = std::max(1, static_cast<int>(sp->width * scale + 0.5));
        drawH = std::max(1, static_cast<int>(sp->height * scale + 0.5));
        drawX = dstRc.left + (dstW - drawW) / 2;
        drawY = dstRc.top + (dstH - drawH) / 2;
    }

    HGDIOBJ oldBmp = SelectObject(memDc_, sp->hBitmap);
    BLENDFUNCTION bf{};
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = alpha;
    bf.AlphaFormat = AC_SRC_ALPHA;

    BOOL res = AlphaBlend(hdc, drawX, drawY, drawW, drawH,
                          memDc_, 0, 0, sp->width, sp->height, bf);
    SelectObject(memDc_, oldBmp);
    return res != FALSE;
}

bool AssetLoader::DrawSpriteTinted(HDC hdc, uint32_t assetIndex, const RECT& dstRc,
                                   COLORREF tintRgb, BYTE alpha, bool keepAspect, bool pin) {
    const int dstW = dstRc.right - dstRc.left;
    const int dstH = dstRc.bottom - dstRc.top;
    if (!hdc || !memDc_ || !moonknightAssetPakData_ || !dir_ || assetIndex >= entryCount_ ||
        dstW <= 0 || dstH <= 0 || alpha == 0) {
        return false;
    }

    const uint32_t rgbKey = static_cast<uint32_t>(tintRgb) & 0x00FFFFFFu;
    const uint64_t key = (static_cast<uint64_t>(assetIndex) << 32) | static_cast<uint64_t>(rgbKey);

    DecodedSprite* spPtr = nullptr;
    auto it = tintedSpriteCache_.find(key);
    if (it != tintedSpriteCache_.end()) {
        spPtr = &it->second;
    } else {
        const PakDirEntry& entry = dir_[assetIndex];
        if (entry.size == 0 ||
            static_cast<uint64_t>(entry.offset) + static_cast<uint64_t>(entry.size) > pakSize_) {
            return DrawSprite(hdc, assetIndex, dstRc, alpha, keepAspect, pin);
        }
        DecodedSprite decoded{};
        if (!MoonKnightDecodePngToBitmap(moonknightAssetPakData_ + entry.offset, entry.size, decoded) ||
            !decoded.hBitmap || decoded.width <= 0 || decoded.height <= 0) {
            return DrawSprite(hdc, assetIndex, dstRc, alpha, keepAspect, pin);
        }
        BITMAP bm{};
        if (GetObjectW(decoded.hBitmap, sizeof(bm), &bm) == sizeof(bm) && bm.bmBits && bm.bmBitsPixel == 32) {
            const uint32_t tr = GetRValue(rgbKey);
            const uint32_t tg = GetGValue(rgbKey);
            const uint32_t tb = GetBValue(rgbKey);
            const size_t pxCount = static_cast<size_t>(decoded.width) * static_cast<size_t>(decoded.height);
            auto* px = static_cast<uint8_t*>(bm.bmBits);
            for (size_t i = 0; i < pxCount; ++i) {
                // Exact channel multiply for premultiplied BGRA (keeps alpha & black shadows crisp).
                px[i * 4 + 0] = static_cast<uint8_t>((static_cast<uint32_t>(px[i * 4 + 0]) * tb + 127u) / 255u);
                px[i * 4 + 1] = static_cast<uint8_t>((static_cast<uint32_t>(px[i * 4 + 1]) * tg + 127u) / 255u);
                px[i * 4 + 2] = static_cast<uint8_t>((static_cast<uint32_t>(px[i * 4 + 2]) * tr + 127u) / 255u);
            }
        }
        auto [insIt, _] = tintedSpriteCache_.emplace(key, decoded);
        spPtr = &insIt->second;
    }

    if (!spPtr || !spPtr->hBitmap || spPtr->width <= 0 || spPtr->height <= 0) {
        return false;
    }

    int drawX = dstRc.left;
    int drawY = dstRc.top;
    int drawW = dstW;
    int drawH = dstH;
    if (keepAspect) {
        const double sx = static_cast<double>(dstW) / static_cast<double>(spPtr->width);
        const double sy = static_cast<double>(dstH) / static_cast<double>(spPtr->height);
        const double scale = std::min(sx, sy);
        drawW = std::max(1, static_cast<int>(spPtr->width * scale + 0.5));
        drawH = std::max(1, static_cast<int>(spPtr->height * scale + 0.5));
        drawX = dstRc.left + (dstW - drawW) / 2;
        drawY = dstRc.top + (dstH - drawH) / 2;
    }

    HGDIOBJ oldBmp = SelectObject(memDc_, spPtr->hBitmap);
    BLENDFUNCTION bf{};
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = alpha;
    bf.AlphaFormat = AC_SRC_ALPHA;

    BOOL res = AlphaBlend(hdc, drawX, drawY, drawW, drawH,
                          memDc_, 0, 0, spPtr->width, spPtr->height, bf);
    SelectObject(memDc_, oldBmp);
    return res != FALSE;
}

bool AssetLoader::DrawSpriteCover(HDC hdc, uint32_t assetIndex, const RECT& dstRc,
                                  BYTE alpha, bool pin) {
    const int dstW = dstRc.right - dstRc.left;
    const int dstH = dstRc.bottom - dstRc.top;
    if (!hdc || !memDc_ || dstW <= 0 || dstH <= 0 || alpha == 0) return false;

    const DecodedSprite* sp = GetSprite(assetIndex, pin);
    if (!sp || !sp->hBitmap || sp->width <= 0 || sp->height <= 0) return false;

    const double dstAspect = static_cast<double>(dstW) / static_cast<double>(dstH);
    const double srcAspect = static_cast<double>(sp->width) / static_cast<double>(sp->height);

    int srcX = 0, srcY = 0, srcW = sp->width, srcH = sp->height;
    if (srcAspect > dstAspect) {
        srcW = std::max(1, static_cast<int>(sp->height * dstAspect + 0.5));
        srcX = (sp->width - srcW) / 2;
    } else {
        srcH = std::max(1, static_cast<int>(sp->width / dstAspect + 0.5));
        srcY = (sp->height - srcH) / 2;
    }

    HGDIOBJ oldBmp = SelectObject(memDc_, sp->hBitmap);
    BLENDFUNCTION bf{};
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = alpha;
    bf.AlphaFormat = AC_SRC_ALPHA;

    BOOL res = AlphaBlend(hdc, dstRc.left, dstRc.top, dstW, dstH,
                          memDc_, srcX, srcY, srcW, srcH, bf);
    SelectObject(memDc_, oldBmp);
    return res != FALSE;
}

bool AssetLoader::DrawSpriteRoundedCover(HDC hdc, uint32_t assetIndex, const RECT& dstRc,
                                         int radius, BYTE alpha, bool pin) {
    const int dstW = dstRc.right - dstRc.left;
    const int dstH = dstRc.bottom - dstRc.top;
    if (!hdc || dstW <= 0 || dstH <= 0 || alpha == 0) return false;
    if (radius <= 0) {
        return DrawSpriteCover(hdc, assetIndex, dstRc, alpha, pin);
    }
    HRGN clipRgn = CreateRoundRectRgn(dstRc.left, dstRc.top, dstRc.right + 1, dstRc.bottom + 1,
                                      radius * 2, radius * 2);
    if (!clipRgn) {
        return DrawSpriteCover(hdc, assetIndex, dstRc, alpha, pin);
    }
    const int saved = SaveDC(hdc);
    ExtSelectClipRgn(hdc, clipRgn, RGN_AND);
    const bool ok = DrawSpriteCover(hdc, assetIndex, dstRc, alpha, pin);
    RestoreDC(hdc, saved);
    DeleteObject(clipRgn);
    return ok;
}

bool AssetLoader::DrawSpriteStretchRounded(HDC hdc, uint32_t assetIndex, const RECT& dstRc,
                                           int radius, BYTE alpha, bool pin) {
    const int dstW = dstRc.right - dstRc.left;
    const int dstH = dstRc.bottom - dstRc.top;
    if (!hdc || dstW <= 0 || dstH <= 0 || alpha == 0) return false;
    if (radius <= 0) {
        return DrawSprite(hdc, assetIndex, dstRc, alpha, false, pin);
    }
    HRGN clipRgn = CreateRoundRectRgn(dstRc.left, dstRc.top, dstRc.right + 1, dstRc.bottom + 1,
                                      radius * 2, radius * 2);
    if (!clipRgn) {
        return DrawSprite(hdc, assetIndex, dstRc, alpha, false, pin);
    }
    const int saved = SaveDC(hdc);
    ExtSelectClipRgn(hdc, clipRgn, RGN_AND);
    const bool ok = DrawSprite(hdc, assetIndex, dstRc, alpha, false, pin);
    RestoreDC(hdc, saved);
    DeleteObject(clipRgn);
    return ok;
}

bool AssetLoader::DrawSpriteBarFill(HDC hdc, uint32_t assetIndex, const RECT& dstRc,
                                    float ratio, BYTE alpha, bool pin) {
    ratio = std::clamp(ratio, 0.0f, 1.0f);
    const int dstW = dstRc.right - dstRc.left;
    const int dstH = dstRc.bottom - dstRc.top;
    if (!hdc || !memDc_ || dstW <= 0 || dstH <= 0 || alpha == 0 || ratio <= 0.001f) return false;

    const DecodedSprite* sp = GetSprite(assetIndex, pin);
    if (!sp || !sp->hBitmap || sp->width <= 0 || sp->height <= 0) return false;

    const int drawW = std::max(1, static_cast<int>(static_cast<float>(dstW) * ratio + 0.5f));
    const int srcW  = std::max(1, static_cast<int>(static_cast<float>(sp->width) * ratio + 0.5f));

    HGDIOBJ oldBmp = SelectObject(memDc_, sp->hBitmap);
    BLENDFUNCTION bf{};
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = alpha;
    bf.AlphaFormat = AC_SRC_ALPHA;

    BOOL res = AlphaBlend(hdc, dstRc.left, dstRc.top, drawW, dstH,
                          memDc_, 0, 0, srcW, sp->height, bf);
    SelectObject(memDc_, oldBmp);
    return res != FALSE;
}

} // namespace trainer
