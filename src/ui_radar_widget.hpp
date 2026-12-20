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
#pragma once

#include "asset_loader.hpp"
#include "asset_manifest.hpp"
#include "i18n.hpp"
#include "moonknight_venompool_provenance.hpp"
#include "theme.hpp"
#include "trainer_api.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace trainer {

class RadarWidget {
public:
    struct BlipHit {
        size_t filteredRow = 0;
        uint64_t worldId = 0;
        int32_t instanceGuid = 0;
        int32_t entityIndex = -1;
        int32_t entityVersion = 0;
        int cx = 0;
        int cy = 0;
        int hitR = 8;
        bool isOpen = false;
        bool isReusable = false;
        bool isDisabled = false;
        bool isSelected = false;
        float distance = 0.0f;
        float dx = 0.0f, dy = 0.0f, dz = 0.0f;
        nrfw::ShortcutKind kind = nrfw::ShortcutKind::Unknown;
        std::wstring label;
        std::wstring zone;
    };

    void SetBounds(const RECT& rc) noexcept { bounds_ = rc; }
    const RECT& GetBounds() const noexcept { return bounds_; }

    int HitTest(int mx, int my) const noexcept {
        int best = -1;
        int bestDistSq = 0;
        for (size_t i = 0; i < blips_.size(); ++i) {
            const int dx = mx - blips_[i].cx;
            const int dy = my - blips_[i].cy;
            const int dSq = dx * dx + dy * dy;
            const int r = blips_[i].hitR;
            if (dSq <= r * r) {
                if (best < 0 || dSq < bestDistSq) {
                    best = static_cast<int>(i);
                    bestDistSq = dSq;
                }
            }
        }
        return best;
    }

    bool OnMouseMove(int mx, int my) noexcept {
        const int nextHover = HitTest(mx, my);
        if (nextHover != hoveredBlip_) {
            hoveredBlip_ = nextHover;
            return true;
        }
        return false;
    }

    void ClearHover() noexcept { hoveredBlip_ = -1; }

    // A scan or filter change can land between the last paint and the click.
    // Never redirect the stale coordinates to a different mechanism.
    int OnClick(int mx, int my, const nrfw::LiveSnapshot& snap,
                const std::vector<size_t>& filteredRows) const noexcept {
        const int idx = HitTest(mx, my);
        if (idx < 0 || !snap.shortcuts) return -1;
        const auto& hit = blips_[static_cast<size_t>(idx)];
        if (hit.filteredRow >= filteredRows.size()) return -1;
        const size_t row = filteredRows[hit.filteredRow];
        if (row >= snap.shortcuts->size()) return -1;
        const auto& sc = (*snap.shortcuts)[row];
        if (sc.worldId != hit.worldId || sc.instanceGuid != hit.instanceGuid ||
            sc.entityIndex != hit.entityIndex || sc.entityVersion != hit.entityVersion) return -1;
        return static_cast<int>(hit.filteredRow);
    }

    void Paint(HDC hdc,
               const nrfw::LiveSnapshot& snap,
               const std::vector<size_t>& filteredRows,
               int32_t selectedGuid,
               float filterRadiusMeters,
               double animSeconds,
               bool isEn,
               UINT dpi,
               const theme::FontSet& fonts,
               AssetLoader& assets) {
        using namespace theme;
        auto S = [dpi](int px) { return Scale(px, dpi); };

        blips_.clear();
        const RECT& rc = bounds_;
        const int w = rc.right - rc.left;
        const int h = rc.bottom - rc.top;
        if (w < 60 || h < 60) return;

        // Soft tonal card backdrop
        DrawRoundRect(hdc, rc, S(10), kBgCard, CLR_INVALID, 0);
        if (assets.IsLoaded()) {
            assets.DrawSpriteRoundedCover(
                hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::CanvasWashMist), rc, S(10), 42, true);
        }

        // Mini header
        const int padX = S(12);
        const int hdrY = rc.top + S(8);
        RECT titleRc = { rc.left + padX, hdrY, rc.right - padX - S(64), hdrY + S(18) };
        DrawTextStyled(hdc, isEn ? L"PROXIMITY RADAR" : L"近距离雷达罗盘",
                       titleRc, fonts.smallBold, kAccentGold,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        // Compute effective display radius
        float maxRad = filterRadiusMeters;
        if (maxRad <= 0.0f) {
            maxRad = 60.0f;
            if (snap.shortcuts) {
                for (size_t row : filteredRows) {
                    if (row < snap.shortcuts->size()) {
                        maxRad = std::max(maxRad, (*snap.shortcuts)[row].distance * 1.12f);
                    }
                }
            }
            maxRad = std::clamp(maxRad, 30.0f, 300.0f);
        }
        wchar_t radBuf[32]{};
        std::swprintf(radBuf, 32, L"%.0fm", static_cast<double>(maxRad));
        RECT radRc = { rc.right - padX - S(62), hdrY, rc.right - padX, hdrY + S(18) };
        DrawTextStyled(hdc, radBuf, radRc, fonts.monoBold, kTextMutedLift,
                       DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

        // Reserve bottom legend height
        const int legendH = S(42);
        const int availTop = hdrY + S(22);
        const int availBot = rc.bottom - legendH - S(4);
        const int availW = w - S(24);
        const int availH = std::max(40, availBot - availTop);
        const int dialDia = std::min(availW, availH);
        const int dialR = std::max(28, dialDia / 2 - S(22));
        const int cx = (rc.left + rc.right) / 2;
        const int cy = (availTop + availBot) / 2;

        // Deep obsidian radar well disc + subtle warm vignette
        DrawCircle(hdc, cx, cy, dialR + S(6), RGB(0x14, 0x12, 0x0F), RGB(0x2E, 0x28, 0x20));
        DrawCircle(hdc, cx, cy, dialR + S(2), RGB(0x0E, 0x0D, 0x0B), CLR_INVALID);
        DrawAlphaGlowDisc(hdc, cx, cy, static_cast<float>(dialR), RGB(0x32, 0x28, 0x18), 48);

        // Concentric distance rings with explicit meter units
        const float ringFracs[3] = { 0.333f, 0.666f, 1.0f };
        for (int i = 0; i < 3; ++i) {
            const float rr = static_cast<float>(dialR) * ringFracs[i];
            DrawAlphaRing(hdc, cx, cy, rr, (i == 2) ? 1.8f : 1.0f,
                          (i == 2) ? kBorderGold : RGB(0x52, 0x47, 0x37),
                          (i == 2) ? 195 : 95);
            if (i < 2) {
                wchar_t rLbl[24]{};
                std::swprintf(rLbl, 24, L"%.0fm", static_cast<double>(maxRad * ringFracs[i]));
                RECT rLblRc = { cx + S(4), cy - static_cast<int>(rr) + S(2), cx + S(42), cy - static_cast<int>(rr) + S(15) };
                DrawTextStyled(hdc, rLbl, rLblRc, fonts.small, kTextMutedLift, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            }
        }

        // Crosshairs (subtle dashed feel via thin muted ink)
        {
            HPEN crossPen = CreatePen(PS_SOLID, 1, RGB(0x2D, 0x27, 0x20));
            HGDIOBJ oldPen = SelectObject(hdc, crossPen);
            MoveToEx(hdc, cx - dialR + S(2), cy, nullptr);
            LineTo(hdc, cx + dialR - S(2), cy);
            MoveToEx(hdc, cx, cy - dialR + S(2), nullptr);
            LineTo(hdc, cx, cy + dialR - S(2));
            SelectObject(hdc, oldPen);
            DeleteObject(crossPen);
        }

        // Faint rotating warm-brass sweep wedge (1 rev / 6.0s)
        constexpr double kTwoPi = 6.28318530717958647692;
        const float sweepAngle = static_cast<float>(std::fmod(animSeconds / 6.0, 1.0) * kTwoPi);
        if (snap.inWorld && dialR >= 36) {
            DrawSweepWedge(hdc, cx, cy, dialR - 1, sweepAngle, 0.42f, kAccentGold, 32);
        }

        // Crisp anti-aliased vector double-bezel compass ring + radial ticks (zero bitmap pixelation!)
        DrawAlphaRing(hdc, cx, cy, static_cast<float>(dialR + S(5)), 1.2f, kAccentGold, 95);
        DrawAlphaRing(hdc, cx, cy, static_cast<float>(dialR + S(8)), 0.9f, RGB(0x63, 0x52, 0x39), 65);
        {
            HPEN majorPen = CreatePen(PS_SOLID, 1, kAccentGold);
            HPEN minorPen = CreatePen(PS_SOLID, 1, RGB(0x52, 0x46, 0x35));
            HGDIOBJ oldPen = SelectObject(hdc, minorPen);
            for (int deg = 0; deg < 360; deg += 15) {
                const double rad = static_cast<double>(deg) * 0.017453292519943295;
                const bool isCard = (deg % 90 == 0);
                const bool isMaj = (deg % 45 == 0);
                const float rIn = static_cast<float>(dialR + (isCard ? -S(2) : (isMaj ? S(1) : S(2))));
                const float rOut = static_cast<float>(dialR + (isCard ? S(7) : (isMaj ? S(6) : S(5))));
                const int x0 = cx + static_cast<int>(std::sin(rad) * rIn + 0.5);
                const int y0 = cy - static_cast<int>(std::cos(rad) * rIn + 0.5);
                const int x1 = cx + static_cast<int>(std::sin(rad) * rOut + 0.5);
                const int y1 = cy - static_cast<int>(std::cos(rad) * rOut + 0.5);
                SelectObject(hdc, isMaj ? majorPen : minorPen);
                MoveToEx(hdc, x0, y0, nullptr);
                LineTo(hdc, x1, y1);
            }
            SelectObject(hdc, oldPen);
            DeleteObject(majorPen);
            DeleteObject(minorPen);
        }

        // Tiny gold diamond finials at cardinal compass points
        DrawDiamond(hdc, cx, cy - dialR - S(5), S(2), kAccentGold);
        DrawDiamond(hdc, cx, cy + dialR + S(5), S(2), kBorderGold);
        DrawDiamond(hdc, cx - dialR - S(5), cy, S(2), kBorderGold);
        DrawDiamond(hdc, cx + dialR + S(5), cy, S(2), kBorderGold);

        // Cardinal labels (N / E / S / W) cleanly OUTSIDE outer bezel ring
        const int cardOff = dialR + S(17);
        DrawTextStyled(hdc, isEn ? L"N" : L"北", { cx - S(12), cy - cardOff - S(7), cx + S(12), cy - cardOff + S(7) },
                       fonts.smallBold, kAccentGold, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        DrawTextStyled(hdc, isEn ? L"S" : L"南", { cx - S(12), cy + cardOff - S(7), cx + S(12), cy + cardOff + S(7) },
                       fonts.smallBold, kTextMutedLift, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        DrawTextStyled(hdc, isEn ? L"W" : L"西", { cx - cardOff - S(12), cy - S(7), cx - cardOff + S(12), cy + S(7) },
                       fonts.smallBold, kTextMutedLift, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        DrawTextStyled(hdc, isEn ? L"E" : L"东", { cx + cardOff - S(12), cy - S(7), cx + cardOff + S(12), cy + S(7) },
                       fonts.smallBold, kTextMutedLift, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        // Plot shortcut blips relative to Hero (dx = +East, dz = +North -> screen +x, -y)
        if (snap.inWorld && snap.shortcuts) {
            blips_.reserve(filteredRows.size());
            const float pulsePhase = static_cast<float>(std::fmod(animSeconds / 1.8, 1.0));
            for (size_t i = 0; i < filteredRows.size(); ++i) {
                const size_t row = filteredRows[i];
                if (row >= snap.shortcuts->size()) continue;
                const auto& sc = (*snap.shortcuts)[row];

                const float horiz = std::sqrt(sc.dx * sc.dx + sc.dz * sc.dz);
                const float normDist = std::min(1.0f, horiz / std::max(1.0f, maxRad));
                const float pxDist = normDist * static_cast<float>(dialR - S(6));
                float bx = static_cast<float>(cx);
                float by = static_cast<float>(cy);
                if (horiz > 0.01f) {
                    bx += (sc.dx / horiz) * pxDist;
                    by -= (sc.dz / horiz) * pxDist;
                }

                const bool isSel = (selectedGuid != 0 && sc.instanceGuid == selectedGuid);
                BlipHit hit;
                hit.filteredRow = i;
                hit.worldId = sc.worldId;
                hit.instanceGuid = sc.instanceGuid;
                hit.entityIndex = sc.entityIndex;
                hit.entityVersion = sc.entityVersion;
                hit.cx = static_cast<int>(bx + 0.5f);
                hit.cy = static_cast<int>(by + 0.5f);
                hit.hitR = S(10);
                hit.isOpen = sc.isOpen;
                hit.isReusable = sc.isReusable;
                hit.isDisabled = sc.isDisabled;
                hit.isSelected = isSel;
                hit.distance = sc.distance;
                hit.dx = sc.dx; hit.dy = sc.dy; hit.dz = sc.dz;
                hit.kind = sc.kind;
                hit.label = isEn ? (sc.descEn.empty() ? sc.descZh : sc.descEn)
                                 : (sc.descZh.empty() ? sc.descEn : sc.descZh);
                hit.zone = isEn ? (sc.zoneEn.empty() ? sc.zoneZh : sc.zoneEn)
                                : (sc.zoneZh.empty() ? sc.zoneEn : sc.zoneZh);
                blips_.push_back(std::move(hit));
            }

            // Draw unselected blips first, then hovered/selected on top
            auto drawOneBlip = [&](const BlipHit& b, bool isHovered) {
                COLORREF col = kAccentGold; // Closed
                if (b.isDisabled) col = kTextMutedLift;
                else if (b.isOpen && b.isReusable) col = kAccentCyan;
                else if (b.isOpen) col = kAccentSage;

                if (b.isSelected) {
                    const float pRad = static_cast<float>(S(6)) + pulsePhase * static_cast<float>(S(11));
                    const BYTE pAlpha = static_cast<BYTE>((1.0f - pulsePhase) * 185.0f);
                    DrawAlphaRing(hdc, b.cx, b.cy, pRad, 1.8f, kAccentGold, pAlpha);
                    DrawAlphaGlowDisc(hdc, b.cx, b.cy, static_cast<float>(S(10)), kAccentGold, 95);
                } else if (isHovered) {
                    DrawAlphaGlowDisc(hdc, b.cx, b.cy, static_cast<float>(S(9)), col, 90);
                }

                // Brighten subtly as sweep passes over blip
                float bAng = std::atan2(static_cast<float>(b.cx - cx), static_cast<float>(-(b.cy - cy)));
                if (bAng < 0.0f) bAng += static_cast<float>(kTwoPi);
                float diff = sweepAngle - bAng;
                if (diff < 0.0f) diff += static_cast<float>(kTwoPi);
                if (diff < 0.65f) {
                    const float fade = 1.0f - diff / 0.65f;
                    DrawAlphaGlowDisc(hdc, b.cx, b.cy, static_cast<float>(S(8)), col, static_cast<BYTE>(fade * 80.0f));
                }

                const int r = b.isSelected ? S(5) : (isHovered ? S(5) : S(4));
                if (!b.isOpen && !b.isDisabled) {
                    DrawDiamond(hdc, b.cx, b.cy, r + 1, col);
                    DrawDiamond(hdc, b.cx, b.cy, std::max(1, r - 2), RGB(0xFF, 0xF5, 0xDE));
                } else {
                    DrawCircle(hdc, b.cx, b.cy, r, col, RGB(0x10, 0x0E, 0x0C));
                }
            };

            for (size_t i = 0; i < blips_.size(); ++i) {
                if (!blips_[i].isSelected && static_cast<int>(i) != hoveredBlip_) {
                    drawOneBlip(blips_[i], false);
                }
            }
            for (size_t i = 0; i < blips_.size(); ++i) {
                if (blips_[i].isSelected || static_cast<int>(i) == hoveredBlip_) {
                    drawOneBlip(blips_[i], static_cast<int>(i) == hoveredBlip_);
                }
            }
        }

        // Center Hero marker (IconWhisperSwirl)
        const float heroPulse = 0.5f + 0.5f * static_cast<float>(std::sin(animSeconds * 3.0));
        DrawAlphaGlowDisc(hdc, cx, cy, static_cast<float>(S(11) + heroPulse * S(4)), kTextPrimary, 48);
        if (assets.IsLoaded()) {
            const int hs = S(16);
            assets.DrawSprite(hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::IconWhisperSwirl),
                              { cx - hs / 2, cy - hs / 2, cx + hs / 2, cy + hs / 2 }, 240, true, true);
        } else {
            DrawDiamond(hdc, cx, cy, S(5), kTextPrimary);
        }

        // Bottom color legend (2x2 clean grid)
        const int legY0 = rc.bottom - legendH + S(4);
        const int legMidX = (rc.left + rc.right) / 2;
        auto drawLegendItem = [&](int x, int y, COLORREF col, bool diamond, const wchar_t* txt) {
            if (diamond) DrawDiamond(hdc, x + S(5), y + S(7), S(4), col);
            else DrawCircle(hdc, x + S(5), y + S(7), S(4), col);
            DrawTextStyled(hdc, txt, { x + S(14), y, x + (w / 2) - S(16), y + S(15) },
                           fonts.small, kTextMutedLift, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        };
        drawLegendItem(rc.left + S(14), legY0,           kAccentGold,    true,  isEn ? L"Closed"   : L"未开启");
        drawLegendItem(legMidX + S(4),  legY0,           kAccentSage,    false, isEn ? L"Open"     : L"已开启");
        drawLegendItem(rc.left + S(14), legY0 + S(17),   kAccentCyan,    false, isEn ? L"Reusable" : L"可重复");
        drawLegendItem(legMidX + S(4),  legY0 + S(17),   kTextMutedLift, false, isEn ? L"Locked"   : L"已锁定");

        // Floating Hover Tooltip
        if (hoveredBlip_ >= 0 && static_cast<size_t>(hoveredBlip_) < blips_.size()) {
            const auto& b = blips_[static_cast<size_t>(hoveredBlip_)];
            wchar_t subBuf[128]{};
            std::swprintf(subBuf, 128, L"%.1fm %ls · %ls",
                          static_cast<double>(b.distance),
                          i18n::CompassDirection(b.dx, b.dz, isEn),
                          i18n::FormatHeightDelta(b.dy, isEn).c_str());

            const int tipW = std::min(w - S(20), S(200));
            const int tipH = S(42);
            int tx = b.cx + S(12);
            int ty = b.cy - tipH / 2;
            if (tx + tipW > rc.right - S(8)) tx = b.cx - tipW - S(12);
            tx = std::clamp<int>(tx, rc.left + S(8), rc.right - tipW - S(8));
            ty = std::clamp<int>(ty, rc.top + S(26), rc.bottom - tipH - S(8));
            RECT tipRc = { tx, ty, tx + tipW, ty + tipH };
            DrawRoundRect(hdc, tipRc, S(6), kBgPopover, kBorderGold, 1);
            DrawTextStyled(hdc, b.label.c_str(), { tx + S(8), ty + S(4), tipRc.right - S(6), ty + S(22) },
                           fonts.smallBold, kTextPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            DrawTextStyled(hdc, subBuf, { tx + S(8), ty + S(21), tipRc.right - S(6), ty + S(38) },
                           fonts.mono, kAccentGold, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
    }

private:
    static void DrawSweepWedge(HDC hdc, int cx, int cy, int radius, float sweepAngleRad,
                               float wedgeWidthRad, COLORREF color, BYTE peakAlpha) noexcept {
        if (radius <= 8 || peakAlpha == 0) return;
        const int dim = radius * 2 + 1;
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth       = dim;
        bmi.bmiHeader.biHeight      = -dim;
        bmi.bmiHeader.biPlanes      = 1;
        bmi.bmiHeader.biBitCount    = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        uint32_t* bits = nullptr;
        HBITMAP bmp = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, reinterpret_cast<void**>(&bits), nullptr, 0);
        if (!bmp || !bits) {
            if (bmp) DeleteObject(bmp);
            return;
        }

        constexpr float kTwoPi = 6.28318530717958647692f;
        const float cr = static_cast<float>(GetRValue(color));
        const float cg = static_cast<float>(GetGValue(color));
        const float cb = static_cast<float>(GetBValue(color));
        const float rSq = static_cast<float>(radius * radius);
        const float baseA = static_cast<float>(peakAlpha) / 255.0f;
        const float invW = 1.0f / std::max(0.05f, wedgeWidthRad);

        for (int y = 0; y < dim; ++y) {
            const float dy = static_cast<float>(y - radius);
            const float dySq = dy * dy;
            uint32_t* row = bits + y * dim;
            for (int x = 0; x < dim; ++x) {
                const float dx = static_cast<float>(x - radius);
                const float dSq = dx * dx + dySq;
                if (dSq <= rSq && dSq > 4.0f) {
                    float ang = std::atan2(dx, -dy);
                    if (ang < 0.0f) ang += kTwoPi;
                    float diff = sweepAngleRad - ang;
                    if (diff < 0.0f) diff += kTwoPi;
                    if (diff <= wedgeWidthRad) {
                        const float t = 1.0f - diff * invW;
                        const float a = t * t * baseA;
                        uint32_t ai = static_cast<uint32_t>(a * 255.0f + 0.5f);
                        uint32_t ri = static_cast<uint32_t>(cr * a + 0.5f);
                        uint32_t gi = static_cast<uint32_t>(cg * a + 0.5f);
                        uint32_t bi = static_cast<uint32_t>(cb * a + 0.5f);
                        row[x] = (ai << 24) | (ri << 16) | (gi << 8) | bi;
                    } else {
                        row[x] = 0;
                    }
                } else {
                    row[x] = 0;
                }
            }
        }

        HDC srcDc = CreateCompatibleDC(hdc);
        if (srcDc) {
            HGDIOBJ old = SelectObject(srcDc, bmp);
            BLENDFUNCTION bf{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
            AlphaBlend(hdc, cx - radius, cy - radius, dim, dim, srcDc, 0, 0, dim, dim, bf);
            SelectObject(srcDc, old);
            DeleteDC(srcDc);
        }
        DeleteObject(bmp);
    }

    RECT bounds_{};
    std::vector<BlipHit> blips_;
    int hoveredBlip_ = -1;
};

} // namespace trainer
