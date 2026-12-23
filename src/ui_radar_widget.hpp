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

#include "asset_loader.hpp"
#include "asset_manifest.hpp"
#include "i18n.hpp"
#include "moonknight_venompool_provenance.hpp"
#include "theme.hpp"
#include "trainer_api.hpp"
#include "whisper_catalog.hpp"
#include "active_map.hpp"
#include "whisper_routing.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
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

    RadarWidget() = default;
    ~RadarWidget() { InvalidateCache(); }
    RadarWidget(const RadarWidget&) = delete;
    RadarWidget& operator=(const RadarWidget&) = delete;

    void InvalidateCache() noexcept {
        if (staticBgDc_ && staticBgOldBmp_) {
            SelectObject(staticBgDc_, staticBgOldBmp_);
            staticBgOldBmp_ = nullptr;
        }
        if (staticBgBmp_) {
            DeleteObject(staticBgBmp_);
            staticBgBmp_ = nullptr;
        }
        if (staticBgDc_) {
            DeleteDC(staticBgDc_);
            staticBgDc_ = nullptr;
        }
        staticBgW_ = staticBgH_ = 0;
        staticBgKeyValid_ = false;
        if (mapSrcDc_) DeleteDC(mapSrcDc_);
        mapSrcDc_ = nullptr;
        mapCached_ = false;
        mapWasTrench_ = false;

        if (sweepDc_ && sweepOldBmp_) {
            SelectObject(sweepDc_, sweepOldBmp_);
            sweepOldBmp_ = nullptr;
        }
        if (sweepBmp_) {
            DeleteObject(sweepBmp_);
            sweepBmp_ = nullptr;
        }
        if (sweepDc_) {
            DeleteDC(sweepDc_);
            sweepDc_ = nullptr;
        }
        sweepBits_ = nullptr;
        sweepRadius_ = 0;
        sweepDim_ = 0;
        sweepAngleLut_.clear();
        sweepPrevDirtyValid_ = false;
    }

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

    enum class PopoverClickResult : uint8_t {
        None = 0,
        Open = 1,
        Close = 2
    };

    bool IsPointerInteractive() const noexcept {
        return hoveredBlip_ >= 0 || hoverMapToggle_ || hoverPopoverAction_;
    }

    bool OnMouseMove(int mx, int my) noexcept {
        pointer_ = {mx, my};
        const bool wasOverToggle = hoverMapToggle_;
        const bool wasOverAction = hoverPopoverAction_;
        const int wasHover = hoveredBlip_;
        hoverMapToggle_ = PtInRect(&mapToggleRc_, pointer_) != FALSE;

        const int nextHover = HitTest(mx, my);
        if (nextHover >= 0) {
            hoveredBlip_ = nextHover;
            hoverPopoverAction_ = false;
            return (hoveredBlip_ != wasHover) || (wasOverToggle != hoverMapToggle_) || (wasOverAction != hoverPopoverAction_);
        }

        // Keep popover alive when pointer moves from the active blip into its card
        if (wasHover >= 0 && static_cast<size_t>(wasHover) < blips_.size() &&
            popoverCardRc_.right > popoverCardRc_.left) {
            const auto& b = blips_[static_cast<size_t>(wasHover)];
            RECT keepCard = popoverCardRc_;
            InflateRect(&keepCard, 4, 4);
            RECT bridgeRc{
                std::min<LONG>(keepCard.left, b.cx - b.hitR),
                std::min<LONG>(keepCard.top, b.cy - b.hitR),
                std::max<LONG>(keepCard.right, b.cx + b.hitR),
                std::max<LONG>(keepCard.bottom, b.cy + b.hitR)
            };
            if (PtInRect(&keepCard, pointer_) || (b.hitR > 0 && PtInRect(&bridgeRc, pointer_) &&
                (std::abs(mx - b.cx) <= b.hitR + 18 || std::abs(my - b.cy) <= b.hitR + 18))) {
                hoverPopoverAction_ = (popoverActionRc_.right > popoverActionRc_.left) &&
                                      (PtInRect(&popoverActionRc_, pointer_) != FALSE);
                return (wasOverToggle != hoverMapToggle_) || (wasOverAction != hoverPopoverAction_);
            }
        }

        hoveredBlip_ = -1;
        hoverPopoverAction_ = false;
        popoverCardRc_ = {};
        popoverActionRc_ = {};
        return (hoveredBlip_ != wasHover) || (wasOverToggle != hoverMapToggle_) || (wasOverAction != hoverPopoverAction_);
    }

    void ClearHover() noexcept {
        pointer_ = {-1, -1};
        hoveredBlip_ = -1;
        hoverMapToggle_ = false;
        hoverPopoverAction_ = false;
        popoverCardRc_ = {};
        popoverActionRc_ = {};
    }

    PopoverClickResult OnPopoverActionClick(int mx, int my,
                                            const nrfw::LiveSnapshot& snap,
                                            const std::vector<size_t>& filteredRows,
                                            int& outFilteredRow) const noexcept {
        outFilteredRow = -1;
        if (popoverActionRc_.right <= popoverActionRc_.left) return PopoverClickResult::None;
        if (!PtInRect(&popoverActionRc_, {mx, my})) return PopoverClickResult::None;
        if (!snap.shortcuts || !snap.realmWriteAllowed) return PopoverClickResult::None;
        if (popoverBlipRow_ >= filteredRows.size()) return PopoverClickResult::None;
        const size_t row = filteredRows[popoverBlipRow_];
        if (row >= snap.shortcuts->size()) return PopoverClickResult::None;
        const auto& sc = (*snap.shortcuts)[row];
        if (sc.worldId != popoverWorldId_ || sc.instanceGuid != popoverGuid_ ||
            sc.entityIndex != popoverEntityIndex_ || sc.entityVersion != popoverEntityVersion_) {
            return PopoverClickResult::None;
        }
        outFilteredRow = static_cast<int>(popoverBlipRow_);
        return popoverIsCloseAction_ ? PopoverClickResult::Close : PopoverClickResult::Open;
    }

    bool OnMapToggle(int mx, int my) noexcept {
        if (!PtInRect(&mapToggleRc_, {mx, my})) return false;
        showMap_ = !showMap_;
        return true;
    }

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

    struct FinleyRoute {
        const nrfw::FinleySpotEntry* spot = nullptr;
        const nrfw::WhisperCatalogEntry* via = nullptr;
        bool confirmed = false, canPoint = false;
        float x = 0, z = 0, distance = 0;
    };

    // -1 follows the confirmed live state only. Manual previews are opt-in.
    static FinleyRoute FindFinley(const nrfw::LiveSnapshot& snap, int selected) {
        FinleyRoute route;
        size_t count = 0;
        const auto* spots = nrfw::GetFinleySpots(&count);
        const auto& f = snap.finley;
        const bool valid = snap.inWorld && snap.heroPosValid &&
                           std::isfinite(snap.heroPosX) && std::isfinite(snap.heroPosZ);
        float u, v;
        nrfw::ProjectWorldToMapUv(snap.heroPosX, snap.heroPosZ, u, v);
        const bool surface = nrfw::IsMapUvOnSurface(u, v);
        auto distance = [&](float x, float z) { return std::hypot(x - snap.heroPosX, z - snap.heroPosZ); };
        const int liveIndex = snap.inWorld ? f.LocationIndex() : -1;
        const int target = selected < 0 ? liveIndex : selected;
        if (target < 0 || size_t(target) >= count || spots[target].kind == nrfw::FinleySpotKind::SacramentSign)
            return route;
        route.spot = &spots[target];
        route.confirmed = target == liveIndex;
        if (!valid) return route;
        const auto& sp = *route.spot;
        const bool useLive = route.confirmed &&
                             std::isfinite(f.x) && std::isfinite(f.z) && (f.x || f.z);
        route.x = useLive ? f.x : sp.x;
        route.z = useLive ? f.z : sp.z;
        const bool inside = sp.isInterior || sp.isUnderground;
        if (inside && surface) {
            // Different scenes do not share a navigable coordinate space; route via nearest fast-travel surface Whisper.
            const auto nearest = nrfw::ResolveNearestFastTravelWhisper(&sp, snap);
            const auto* w = nearest.whisper;
            if (!w || w->isInterior || w->isUnderground || !nrfw::IsMapUvOnSurface(w->mapU, w->mapV)) return route;
            route.via = w;
            route.x = w->x;
            route.z = w->z;
        } else if (!surface && (!inside || (nrfw::InBlackTrench(snap.heroPosX, snap.heroPosZ) ? !nrfw::InBlackTrench(route.x, route.z) : distance(route.x, route.z) > 250))) return route;
        route.distance = distance(route.x, route.z);
        route.canPoint = std::isfinite(route.distance);
        return route;
    }

    static void FormatRingMeters(float meters, wchar_t* buf, size_t n) noexcept {
        if (!buf || n == 0) return;
        if (meters < 10.0f) {
            const float rounded = std::round(meters * 10.0f) / 10.0f;
            if (std::fabs(rounded - std::round(rounded)) < 0.05f) {
                std::swprintf(buf, n, L"%.0fm", static_cast<double>(rounded));
            } else {
                std::swprintf(buf, n, L"%.1fm", static_cast<double>(rounded));
            }
        } else {
            std::swprintf(buf, n, L"%.0fm", static_cast<double>(meters));
        }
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
               AssetLoader& assets,
               bool showShortcuts = true,
               const FinleyRoute* find = nullptr,
               int rightHeaderReservePx = 0) {
        using namespace theme;
        auto S = [dpi](int px) { return Scale(px, dpi); };

        const RECT prevPopoverCardRc = popoverCardRc_;
        blips_.clear();
        mapToggleRc_ = {};
        popoverCardRc_ = {};
        popoverActionRc_ = {};
        UpdatePose(snap, animSeconds);
        const RECT& rc = bounds_;
        const int w = rc.right - rc.left;
        const int h = rc.bottom - rc.top;
        if (w < 60 || h < 60) return;

        // Compute effective display radius
        float maxRad = filterRadiusMeters;
        if (find) maxRad = find->canPoint ? std::max(60.f, 20.f * std::ceil(find->distance * 1.2f / 20.f)) : 60.f;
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

        const int hdrY = rc.top + S(8);
        const int legendH = S(42);
        const int availTop = hdrY + S(22);
        const int availBot = rc.bottom - legendH - S(4);
        const int availW = w - S(24);
        const int availH = std::max(40, availBot - availTop);
        const int dialDia = std::min(availW, availH);
        const int dialR = std::max(28, dialDia / 2 - S(22));
        const int cx = (rc.left + rc.right) / 2;
        const int cy = (availTop + availBot) / 2;

        // North stays up. Use one scale and one interpolated origin for all layers.
        const float pxPerMeter = dialR / maxRad;
        float u = 0, v = 0;
        const bool trench = pose_.valid && nrfw::InBlackTrench(pose_.x, pose_.z);
        nrfw::ProjectActiveMap(trench, pose_.x, pose_.z, u, v);
        const bool onMap = pose_.valid && nrfw::IsMapUvOnSurface(u, v);
        const auto* terrain = showMap_ && onMap
            ? assets.GetSprite(nrfw::GetUiSpriteAssetIndex(trench ? nrfw::UiSprite::MapBlackTrench : nrfw::UiSprite::MapIsolaSacra), true) : nullptr;
        // The map replaces only the inside of the cached dial. Restore the original
        // range rings and crosshairs on leaving the surface or hiding the layer.
        if ((!terrain && mapCached_) || staticBgFinley_ != bool(find) || staticBgMarkers_ != showShortcuts ||
            staticBgRightReserve_ != rightHeaderReservePx)
            staticBgKeyValid_ = false;
        staticBgFinley_ = bool(find);
        staticBgMarkers_ = showShortcuts;
        staticBgRightReserve_ = rightHeaderReservePx;
        bool mapped = false;
        const int maxRadInt = static_cast<int>(std::lround(maxRad));
        const bool assetsReady = assets.IsLoaded();
        if (EnsureStaticBg(hdc, w, h, dpi, isEn, maxRadInt, assetsReady, fonts, assets)) {
            if (terrain) {
                mapped = PaintTerrain(*terrain, cx - rc.left, cy - rc.top, dialR, u, v, pxPerMeter, trench);
                if (!mapped) {
                    staticBgKeyValid_ = false;
                    EnsureStaticBg(hdc, w, h, dpi, isEn, maxRadInt, assetsReady, fonts, assets);
                }
            }
            BitBlt(hdc, rc.left, rc.top, w, h, staticBgDc_, 0, 0, SRCCOPY);
        } else {
            DrawRoundRect(hdc, rc, S(10), kBgCard, CLR_INVALID, 0);
        }
        const int rightEdge = rc.right - S(12) - rightHeaderReservePx;
        mapToggleRc_ = {rightEdge - S(66), hdrY - S(2), rightEdge, hdrY + S(20)};
        DrawRoundRect(hdc, mapToggleRc_, S(5), showMap_ ? kAccentGoldDim : (hoverMapToggle_ ? kBtnHover : kBgInput),
                      hoverMapToggle_ ? kAccentGoldHover : (showMap_ ? kBorderGold : kBorderHover), 1);
        DrawCircle(hdc, mapToggleRc_.left + S(10), hdrY + S(9), S(3), showMap_ ? kAccentGold : kTextMuted);
        DrawTextStyled(hdc, isEn ? L"Map" : L"显示地图",
                       {mapToggleRc_.left + S(14), mapToggleRc_.top, mapToggleRc_.right - S(3), mapToggleRc_.bottom},
                       fonts.smallBold, showMap_ ? kAccentGoldHover : kTextMutedLift, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (mapped) {
            // Re-draw crisp distance scale labels (5m/20m/50m/100m) over the terrain map
            const float ringFracs[3] = { 0.333f, 0.666f, 1.0f };
            for (int i = 0; i < 3; ++i) {
                const float rr = static_cast<float>(dialR) * ringFracs[i];
                wchar_t rLbl[24]{};
                FormatRingMeters(maxRad * ringFracs[i], rLbl, 24);
                const int ly = (i < 2) ? (cy - static_cast<int>(rr) + S(2)) : (cy - dialR + S(6));
                RECT rLblRc = { cx + S(4), ly, cx + S(46), ly + S(14) };
                DrawRoundRect(hdc, { rLblRc.left - S(2), rLblRc.top, rLblRc.right - S(10), rLblRc.bottom },
                              S(3), RGB(0x12, 0x10, 0x0E), CLR_INVALID, 0);
                DrawTextStyled(hdc, rLbl, rLblRc, fonts.smallBold, kAccentGoldHover, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            }
            if (!find || maxRad <= 120.0f) {
                DrawMapPins(hdc, snap, assets, cx, cy, dialR, pxPerMeter, dpi, trench);
            }
        } else if (showMap_ && pose_.valid && !onMap) {
            const int y = cy + dialR / 2;
            DrawPillBadge(hdc, {cx - S(46), y - S(9), cx + S(46), y + S(9)},
                          isEn ? L"Underground" : L"地下 / 室内", fonts.small, kBgPopover, kTextMutedLift);
        }

        // Faint rotating warm-brass sweep wedge (1 rev / 6.0s) via LUT + reusable scratch DIB
        constexpr double kTwoPi = 6.28318530717958647692;
        const float sweepAngle = static_cast<float>(std::fmod(animSeconds / 6.0, 1.0) * kTwoPi);
        if (!mapped && snap.inWorld && dialR >= 36) {
            DrawSweepWedge(hdc, cx, cy, dialR - 1, sweepAngle, 0.42f, kAccentGold, 32);
        }

        // Plot shortcut blips relative to Hero (dx = +East, dz = +North -> screen +x, -y)
        if (showShortcuts && !find && snap.inWorld && snap.shortcuts) {
            blips_.reserve(filteredRows.size());
            const float pulsePhase = static_cast<float>(std::fmod(animSeconds / 1.8, 1.0));
            for (size_t i = 0; i < filteredRows.size(); ++i) {
                const size_t row = filteredRows[i];
                if (row >= snap.shortcuts->size()) continue;
                const auto& sc = (*snap.shortcuts)[row];

                // Shortcut scans are slower than pose updates. Reproject between scans.
                const bool absolute = pose_.valid && (sc.x != 0 || sc.z != 0);
                const float dx = absolute ? sc.x - pose_.x : sc.dx;
                const float dy = absolute ? sc.y - pose_.y : sc.dy;
                const float dz = absolute ? sc.z - pose_.z : sc.dz;
                const float horiz = std::hypot(dx, dz);
                if (!std::isfinite(horiz) || !std::isfinite(dy)) continue;
                const float scale = horiz > 0 ? std::min(pxPerMeter, (dialR - S(6)) / horiz) : pxPerMeter;

                const bool isSel = (selectedGuid != 0 && sc.instanceGuid == selectedGuid);
                BlipHit hit;
                hit.filteredRow = i;
                hit.worldId = sc.worldId;
                hit.instanceGuid = sc.instanceGuid;
                hit.entityIndex = sc.entityIndex;
                hit.entityVersion = sc.entityVersion;
                hit.cx = cx + std::lround(dx * scale);
                hit.cy = cy - std::lround(dz * scale);
                hit.hitR = S(10);
                hit.isOpen = sc.isOpen;
                hit.isReusable = sc.isReusable;
                hit.isDisabled = sc.isDisabled;
                hit.isSelected = isSel;
                hit.distance = std::hypot(horiz, dy);
                hit.dx = dx; hit.dy = dy; hit.dz = dz;
                hit.kind = sc.kind;
                hit.label = isEn ? (sc.descEn.empty() ? sc.descZh : sc.descEn)
                                 : (sc.descZh.empty() ? sc.descEn : sc.descZh);
                hit.zone = isEn ? (sc.zoneEn.empty() ? sc.zoneZh : sc.zoneEn)
                                : (sc.zoneZh.empty() ? sc.zoneEn : sc.zoneZh);
                blips_.push_back(std::move(hit));
            }

            // Keep hovered blip only if pointer is on a blip OR inside the previous popover card
            int matchedHover = HitTest(pointer_.x, pointer_.y);
            if (matchedHover >= 0) {
                hoveredBlip_ = matchedHover;
                const auto& hb = blips_[static_cast<size_t>(hoveredBlip_)];
                popoverWorldId_ = hb.worldId;
                popoverGuid_ = hb.instanceGuid;
                popoverEntityIndex_ = hb.entityIndex;
                popoverEntityVersion_ = hb.entityVersion;
            } else if (hoveredBlip_ >= 0 && prevPopoverCardRc.right > prevPopoverCardRc.left &&
                       PtInRect(&prevPopoverCardRc, pointer_)) {
                int kept = -1;
                for (size_t i = 0; i < blips_.size(); ++i) {
                    const auto& b = blips_[i];
                    if (b.worldId == popoverWorldId_ && b.instanceGuid == popoverGuid_ &&
                        b.entityIndex == popoverEntityIndex_ && b.entityVersion == popoverEntityVersion_) {
                        kept = static_cast<int>(i);
                        break;
                    }
                }
                hoveredBlip_ = kept;
            } else {
                hoveredBlip_ = -1;
                hoverPopoverAction_ = false;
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
                if (!mapped && diff < 0.65f) {
                    const float fade = 1.0f - diff / 0.65f;
                    DrawAlphaGlowDisc(hdc, b.cx, b.cy, static_cast<float>(S(8)), col, static_cast<BYTE>(fade * 80.0f));
                }

                const int r = b.isSelected ? S(5) : (isHovered ? S(5) : S(4));
                if (!b.isOpen && !b.isDisabled) {
                    if (mapped) DrawDiamond(hdc, b.cx, b.cy, r + S(2), kBgWindow);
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

        // A target in a separate scene cannot be projected onto the player's map.
        // Keep the confirmed destination visible without inventing a bearing.
        if (find && pose_.valid && find->confirmed && !find->canPoint && find->spot) {
            const auto& sp = *find->spot;
            const int half = std::min(dialR * 3 / 4, S(123));
            const int top = cy - dialR / 2;
            DrawPillBadge(hdc, {cx - half, top, cx + half, top + S(24)},
                          isEn ? sp.nameEn : sp.nameZh, fonts.smallBold, kBgPopover, kAccentGoldHover);
        }
        if (find && pose_.valid && find->canPoint) {
            const int tx = cx + std::lround((find->x - pose_.x) * pxPerMeter);
            const int ty = cy - std::lround((find->z - pose_.z) * pxPerMeter);
            const COLORREF color = find->confirmed ? kAccentGoldHover : kAccentCyan;
            const int steps = static_cast<int>(std::hypot(tx - cx, ty - cy)) / S(9);
            for (int i = 2; i < steps - 1; ++i)
                DrawCircle(hdc, cx + (tx-cx)*i/steps, cy + (ty-cy)*i/steps, S(2), color, kBgWindow);
            if (steps >= 2) {
                const int r = S(14);
                DrawCircle(hdc, tx, ty, r, kBgPopover, color);
                const auto sprite = find->via ? nrfw::UiSprite::IconWhisperSwirl :
                    find->confirmed ? nrfw::UiSprite::FinleyPortraitPin : nrfw::UiSprite::FinleyMapPin;
                const bool ok = find->via
                    ? assets.DrawSpriteTinted(hdc, nrfw::GetUiSpriteAssetIndex(sprite),
                                              {tx-r, ty-r, tx+r, ty+r}, RGB(0xF6, 0xDF, 0x1E), 255, true, true)
                    : assets.DrawSprite(hdc, nrfw::GetUiSpriteAssetIndex(sprite),
                                        {tx-r, ty-r, tx+r, ty+r}, 255, true, true);
                if (!ok)
                    DrawDiamond(hdc, tx, ty, S(6), color);
            } else {
                DrawAlphaRing(hdc, cx, cy, S(16), 2, color, 220);
            }
        }

        const float heroPulse = 0.5f + 0.5f * static_cast<float>(std::sin(animSeconds * 3.0));
        if (pose_.hasYaw) {
            DrawAlphaGlowDisc(hdc, cx, cy, S(17) + heroPulse * S(3), RGB(0, 0, 0), 225);
            DrawPlayerArrow(hdc, assets, cx, cy, S(12), pose_.yaw);
        } else {
            DrawAlphaGlowDisc(hdc, cx, cy, S(11) + heroPulse * S(4), kTextPrimary, 48);
            DrawCircle(hdc, cx, cy, S(5), RGB(248, 216, 78), kBgWindow);
        }

        // Interactive Hover Popover Card (Name, Status, Distance/Bearing/Height & Open/Toggle/Close)
        if (!find && hoveredBlip_ >= 0 && static_cast<size_t>(hoveredBlip_) < blips_.size()) {
            const auto& b = blips_[static_cast<size_t>(hoveredBlip_)];
            popoverBlipRow_ = b.filteredRow;
            popoverWorldId_ = b.worldId;
            popoverGuid_ = b.instanceGuid;
            popoverEntityIndex_ = b.entityIndex;
            popoverEntityVersion_ = b.entityVersion;

            const wchar_t* statusTxt = b.isDisabled
                ? (isEn ? L"Locked" : L"已锁定")
                : (b.isOpen && b.isReusable)
                    ? (isEn ? L"Open · Reuse" : L"可重复 · 已开")
                    : b.isOpen
                        ? (isEn ? L"Open" : L"已开启")
                        : b.isReusable
                            ? (isEn ? L"Closed · Reuse" : L"可重复 · 未开")
                            : (isEn ? L"Closed" : L"未开启");
            COLORREF statusFg = b.isDisabled ? kTextMutedLift
                              : (b.isReusable ? kAccentCyan
                              : (b.isOpen ? kAccentSage : kAccentGoldHover));
            COLORREF statusBg = b.isDisabled ? RGB(0x22, 0x20, 0x1D)
                              : (b.isReusable ? RGB(0x16, 0x28, 0x26)
                              : (b.isOpen ? RGB(0x18, 0x28, 0x1D) : RGB(0x2C, 0x23, 0x16)));

            std::wstring subLine = b.zone.empty() ? std::wstring() : (b.zone + L" · ");
            wchar_t subBuf[128]{};
            std::swprintf(subBuf, 128, L"%.1fm %ls · %ls",
                          static_cast<double>(b.distance),
                          i18n::CompassDirection(b.dx, b.dz, isEn),
                          i18n::FormatHeightDelta(b.dy, isEn).c_str());
            subLine += subBuf;

            const int tipW = std::min(w - S(20), S(210));
            const int tipH = S(82);
            const int minX = rc.left + S(8);
            const int maxX = rc.right - tipW - S(8);
            const int minY = rc.top + S(32);
            const int maxY = rc.bottom - tipH - S(8);
            int tx = 0;
            int ty = 0;
            if (b.cx + S(14) + tipW <= rc.right - S(8)) {
                tx = b.cx + S(14);
                ty = std::clamp<int>(b.cy - tipH / 2, minY, maxY);
            } else if (b.cx - S(14) - tipW >= rc.left + S(8)) {
                tx = b.cx - tipW - S(14);
                ty = std::clamp<int>(b.cy - tipH / 2, minY, maxY);
            } else {
                tx = std::clamp<int>(b.cx - tipW / 2, minX, maxX);
                if (b.cy - S(14) - tipH >= minY) {
                    ty = b.cy - S(14) - tipH;
                } else {
                    ty = std::clamp<int>(b.cy + S(14), minY, maxY);
                }
            }
            RECT tipRc = { tx, ty, tx + tipW, ty + tipH };
            popoverCardRc_ = tipRc;

            DrawRoundRect(hdc, tipRc, S(7), kBgPopover, kBorderGold, 1);

            const int badgeW = S(78);
            RECT badgeRc = { tipRc.right - S(8) - badgeW, ty + S(8), tipRc.right - S(8), ty + S(25) };
            DrawRoundRect(hdc, badgeRc, S(4), statusBg, CLR_INVALID, 0);
            DrawTextStyled(hdc, statusTxt, badgeRc, fonts.smallBold, statusFg,
                           DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

            DrawTextStyled(hdc, b.label.c_str(), { tx + S(10), ty + S(6), badgeRc.left - S(4), ty + S(26) },
                           fonts.smallBold, kTextPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            DrawTextStyled(hdc, subLine.c_str(), { tx + S(10), ty + S(26), tipRc.right - S(8), ty + S(44) },
                           fonts.small, kTextSecondary, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

            RECT actRc = { tx + S(10), ty + S(49), tipRc.right - S(10), ty + S(73) };
            popoverActionRc_ = {};
            popoverIsCloseAction_ = false;
            if (b.isDisabled) {
                DrawTextStyled(hdc, isEn ? L"Locked (key or prerequisite required)" : L"已锁定（需钥匙或条件）",
                               actRc, fonts.small, kTextMutedLift, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            } else if (!snap.realmWriteAllowed) {
                DrawRoundRect(hdc, actRc, S(5), kBgCard, kBorderSubtle, 1);
                DrawTextStyled(hdc, isEn ? L"Read-only mode" : L"只读保护（联机/未授权）",
                               actRc, fonts.small, kTextMutedLift, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            } else if (!b.isOpen) {
                popoverActionRc_ = actRc;
                popoverIsCloseAction_ = false;
                DrawRoundRect(hdc, actRc, S(5), hoverPopoverAction_ ? kAccentGoldHover : kBtnPrimaryBg, kBorderGold, 1);
                DrawTextStyled(hdc, b.isReusable ? (isEn ? L"Open / Toggle" : L"开启 / 切换")
                                                 : (isEn ? L"Open Shortcut" : L"开启捷径"),
                               actRc, fonts.smallBold, kTextDark, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            } else if (b.isReusable) {
                popoverActionRc_ = actRc;
                popoverIsCloseAction_ = true;
                DrawRoundRect(hdc, actRc, S(5), hoverPopoverAction_ ? kBtnHover : kAccentGoldDim, kBorderGold, 1);
                DrawTextStyled(hdc, isEn ? L"Close / Toggle" : L"关闭 / 切换",
                               actRc, fonts.smallBold, kAccentGoldHover, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            } else {
                DrawTextStyled(hdc, isEn ? L"Already open (one-time shortcut)" : L"已开启（一次性捷径）",
                               actRc, fonts.small, kAccentSage, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            }
        }
    }

private:
    struct HeroPose {
        bool valid = false, hasYaw = false;
        uint64_t world = 0;
        double time = 0;
        float x = 0, y = 0, z = 0, yaw = 0;
        float sampleX = 0, sampleZ = 0, targetYaw = 0;
    } pose_;

    void UpdatePose(const nrfw::LiveSnapshot& snap, double now) noexcept {
        const float x = snap.heroPosX, y = snap.heroPosY, z = snap.heroPosZ;
        if (!snap.inWorld || !snap.heroPosValid ||
            !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
            pose_ = {};
            return;
        }
        auto& p = pose_;
        const double dt = now - p.time;
        const float dx = x - p.sampleX, dz = z - p.sampleZ;
        const float moved = std::hypot(dx, dz);
        const bool reset = !p.valid || p.world != snap.worldRevision || dt < 0 || dt > 0.5 || moved > 15.0f;
        const float alpha = reset ? 1.0f : 1.0f - std::exp(-20.0f * static_cast<float>(std::min(dt, 0.1)));
        p.valid = true;
        p.world = snap.worldRevision;
        p.time = now;
        p.x = std::lerp(p.x, x, alpha);
        p.y = std::lerp(p.y, y, alpha);
        p.z = std::lerp(p.z, z, alpha);

        // Match the companion's movement fallback and interpolate across +/- pi
        // along the shorter arc. A teleport is not a direction sample.
        const bool hadYaw = p.hasYaw && !reset;
        const bool liveYaw = snap.heroYawValid && std::isfinite(snap.heroYaw);
        const bool infer = !reset && moved > 0.22f;
        if (reset || liveYaw || infer) {
            p.sampleX = x;
            p.sampleZ = z;
        }
        p.hasYaw = hadYaw || liveYaw || infer;
        if (liveYaw) p.targetYaw = snap.heroYaw;
        else if (infer) p.targetYaw = std::atan2(dx, dz);
        else if (reset) p.targetYaw = 0;
        constexpr float turn = 6.28318530718f;
        p.yaw = hadYaw ? std::remainder(p.yaw + std::remainder(p.targetYaw - p.yaw, turn) * alpha, turn)
                       : p.targetYaw;
    }

    static void DrawPlayerArrow(HDC hdc, AssetLoader& assets, int cx, int cy, int half, float yaw) {
        const float c = std::cos(yaw), s = std::sin(yaw);
        const XFORM rot{c, s, -s, c, static_cast<float>(cx), static_cast<float>(cy)};
        const int saved = SaveDC(hdc);
        const bool drawn = saved && SetGraphicsMode(hdc, GM_ADVANCED) && SetWorldTransform(hdc, &rot) &&
            assets.DrawSprite(hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::MapPlayerArrow),
                              {-half, -half, half, half}, 255, true, true);
        if (saved) RestoreDC(hdc, saved);
        if (drawn) return;

        auto pt = [&](float x, float y) -> POINT {
            return {cx + std::lround(half * (x * c - y * s)), cy + std::lround(half * (x * s + y * c))};
        };
        const POINT arrow[] = {pt(0, -1), pt(0.72f, 0.72f), pt(0, 0.34f), pt(-0.72f, 0.72f)};
        const auto brush = SelectObject(hdc, GetStockObject(DC_BRUSH));
        const auto pen = SelectObject(hdc, GetStockObject(BLACK_PEN));
        const auto color = SetDCBrushColor(hdc, RGB(248, 216, 78));
        Polygon(hdc, arrow, 4);
        SetDCBrushColor(hdc, color);
        SelectObject(hdc, pen);
        SelectObject(hdc, brush);
    }

    // Scale only the visible source rectangle. Turning in place reuses the terrain
    // already in the card bitmap, even when the UI is repainting at monitor rate.
    bool PaintTerrain(const DecodedSprite& map, int cx, int cy, int radius,
                      float u, float v, float pxPerMeter, bool trench) {
        const float side = pxPerMeter / (trench ? nrfw::kTrenchScale : nrfw::kIsolaMapScale);
        const int left = cx - std::lround(u * side), top = cy - std::lround(v * side);
        if (mapCached_ && mapWasTrench_ == trench && mapLeft_ == left && mapTop_ == top && mapSide_ == side) return true;
        if (!mapSrcDc_) mapSrcDc_ = CreateCompatibleDC(staticBgDc_);
        if (!mapSrcDc_) return false;

        const int r = radius - 1;
        const RECT disc{cx - r, cy - r, cx + r + 1, cy + r + 1};
        const float sx = side / map.width, sy = side / map.height;
        const int x0 = std::max(0, int(std::floor((disc.left - left) / sx)));
        const int y0 = std::max(0, int(std::floor((disc.top - top) / sy)));
        const int x1 = std::min(map.width, int(std::ceil((disc.right - left) / sx)));
        const int y1 = std::min(map.height, int(std::ceil((disc.bottom - top) / sy)));
        const int dx = left + std::lround(x0 * sx), dy = top + std::lround(y0 * sy);
        const int dw = left + std::lround(x1 * sx) - dx, dh = top + std::lround(y1 * sy) - dy;
        HDC dc = staticBgDc_;
        HRGN clip = CreateEllipticRgn(disc.left, disc.top, disc.right, disc.bottom);
        if (!clip) return false;
        const int saved = SaveDC(dc);
        bool ok = saved && SelectClipRgn(dc, clip) != ERROR;
        DeleteObject(clip);
        if (ok) {
            theme::FillSolidRect(dc, disc, RGB(0x0F, 0x0E, 0x0D));
            SetStretchBltMode(dc, HALFTONE);
            SetBrushOrgEx(dc, 0, 0, nullptr);
            const auto old = SelectObject(mapSrcDc_, map.hBitmap);
            ok = old && StretchBlt(dc, dx, dy, dw, dh, mapSrcDc_, x0, y0, x1 - x0, y1 - y0, SRCCOPY);
            if (old) SelectObject(mapSrcDc_, old);
            const float ringFracs[3] = { 0.333f, 0.666f, 1.0f };
            for (int i = 0; i < 3; ++i) {
                theme::DrawAlphaRing(dc, cx, cy, static_cast<float>(radius) * ringFracs[i],
                                     (i == 2) ? 1.6f : 1.0f, theme::kAccentGold, (i == 2) ? 165 : 85);
            }
        }
        if (saved) RestoreDC(dc, saved);
        mapLeft_ = left;
        mapTop_ = top;
        mapSide_ = side;
        mapWasTrench_ = trench;
        mapCached_ = ok;
        return ok;
    }

    void DrawMapPins(HDC hdc, const nrfw::LiveSnapshot& snap, AssetLoader& assets, int cx, int cy,
                     int radius, float pxPerMeter, UINT dpi, bool trench) const {
        auto drawPin = [&](float x, float z, nrfw::UiSprite icon, int half, COLORREF tint, BYTE alpha,
                           bool hasGlow, COLORREF glowCol, BYTE glowAlpha) {
            const float dx = (x - pose_.x) * pxPerMeter, dy = (pose_.z - z) * pxPerMeter;
            const float distance = std::hypot(dx, dy);
            if (!std::isfinite(distance) || distance > radius) return;
            // Keep pins visible up to the range limit without painting over the bezel.
            int saved = 0;
            if (distance + half + theme::Scale(4, dpi) >= radius) {
                HRGN clip = CreateEllipticRgn(cx - radius, cy - radius, cx + radius + 1, cy + radius + 1);
                if (!clip) return;
                saved = SaveDC(hdc);
                if (saved) ExtSelectClipRgn(hdc, clip, RGN_AND);
                DeleteObject(clip);
            }
            const int px = cx + std::lround(dx), py = cy + std::lround(dy);
            if (hasGlow) {
                theme::DrawAlphaGlowDisc(hdc, px, py, static_cast<float>(half + theme::Scale(3, dpi)),
                                         glowCol, glowAlpha);
            }
            assets.DrawSpriteTinted(hdc, nrfw::GetUiSpriteAssetIndex(icon),
                                    {px - half, py - half, px + half, py + half}, tint, alpha, true, true);
            if (saved) RestoreDC(hdc, saved);
        };
        size_t count = 0;
        const auto* catalog = nrfw::GetWhispers(&count);
        for (size_t i = 0; i < count; ++i) {
            const auto& w = catalog[i];
            if (!nrfw::OnActiveMap(trench, w)) continue;
            bool unlocked = false;
            bool ftUnlocked = false;
            if (snap.whispers && i < snap.whispers->size()) {
                unlocked = (*snap.whispers)[i].unlocked;
                ftUnlocked = (*snap.whispers)[i].fastTravelUnlocked;
            }
            const int half = theme::Scale(ftUnlocked ? 9 : (unlocked ? 8 : 7), dpi);
            const COLORREF tint = ftUnlocked ? RGB(0xF6, 0xDF, 0x1E) : (unlocked ? RGB(0xFA, 0xF8, 0xF2) : RGB(0x78, 0x72, 0x6A));
            const BYTE alpha = ftUnlocked ? 250 : (unlocked ? 230 : 135);
            drawPin(w.x, w.z, nrfw::UiSprite::IconWhisperSwirl, half, tint, alpha,
                    ftUnlocked || unlocked, ftUnlocked ? RGB(0xF6, 0xDF, 0x1E) : RGB(0xFA, 0xF8, 0xF2),
                    ftUnlocked ? 90 : 55);
        }
    }

    bool EnsureStaticBg(HDC refHdc, int w, int h, UINT dpi, bool isEn, int maxRadInt, bool assetsReady,
                        const theme::FontSet& fonts, AssetLoader& assets) {
        if (w <= 0 || h <= 0) return false;
        if (staticBgDc_ && staticBgBmp_ && staticBgKeyValid_ &&
            staticBgW_ == w && staticBgH_ == h && staticBgDpi_ == dpi &&
            staticBgEn_ == isEn && staticBgMaxRad_ == maxRadInt && staticBgAssetsReady_ == assetsReady) {
            return true;
        }

        mapCached_ = false;
        mapWasTrench_ = false;
        if (!staticBgDc_ || !staticBgBmp_ || staticBgW_ != w || staticBgH_ != h) {
            if (staticBgDc_ && staticBgOldBmp_) { SelectObject(staticBgDc_, staticBgOldBmp_); staticBgOldBmp_ = nullptr; }
            if (staticBgBmp_) { DeleteObject(staticBgBmp_); staticBgBmp_ = nullptr; }
            if (staticBgDc_)  { DeleteDC(staticBgDc_); staticBgDc_ = nullptr; }
            staticBgDc_ = CreateCompatibleDC(refHdc);
            staticBgBmp_ = staticBgDc_ ? CreateCompatibleBitmap(refHdc, w, h) : nullptr;
            if (!staticBgDc_ || !staticBgBmp_) {
                if (staticBgBmp_) { DeleteObject(staticBgBmp_); staticBgBmp_ = nullptr; }
                if (staticBgDc_)  { DeleteDC(staticBgDc_); staticBgDc_ = nullptr; }
                staticBgW_ = staticBgH_ = 0;
                staticBgKeyValid_ = false;
                return false;
            }
            staticBgOldBmp_ = SelectObject(staticBgDc_, staticBgBmp_);
            staticBgW_ = w;
            staticBgH_ = h;
        }

        using namespace theme;
        auto S = [dpi](int px) { return Scale(px, dpi); };
        HDC dc = staticBgDc_;
        RECT local = { 0, 0, w, h };

        // Fill exterior corner pixels with window canvas background before drawing rounded card
        FillSolidRect(dc, local, kBgWindow);
        DrawRoundRect(dc, local, S(10), kBgCard, CLR_INVALID, 0);
        if (assets.IsLoaded()) {
            assets.DrawSpriteRoundedCover(
                dc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::CanvasWashMist), local, S(10), 42, true);
        }

        const int padX = S(12);
        const int hdrY = S(8);
        const int rightReserve = staticBgRightReserve_;
        RECT titleRc = { padX, hdrY, w - S(138) - rightReserve, hdrY + S(18) };
        DrawTextStyled(dc, staticBgFinley_ ? (isEn ? L"Find Finley" : L"芬利查找") :
                       (isEn ? L"Nearby Radar" : L"附近捷径雷达"),
                       titleRc, fonts.smallBold, kAccentGold,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        wchar_t radBuf[32]{};
        std::swprintf(radBuf, 32, L"%dm", maxRadInt);
        RECT radRc = { w - S(138) - rightReserve, hdrY, w - S(88) - rightReserve, hdrY + S(18) };
        DrawTextStyled(dc, radBuf, radRc, fonts.monoBold, kTextMutedLift,
                       DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

        const int legendH = S(42);
        const int availTop = hdrY + S(22);
        const int availBot = h - legendH - S(4);
        const int availW = w - S(24);
        const int availH = std::max(40, availBot - availTop);
        const int dialDia = std::min(availW, availH);
        const int dialR = std::max(28, dialDia / 2 - S(22));
        const int cx = w / 2;
        const int cy = (availTop + availBot) / 2;

        // Deep obsidian radar well disc + subtle warm vignette
        DrawCircle(dc, cx, cy, dialR + S(6), RGB(0x14, 0x12, 0x0F), RGB(0x2E, 0x28, 0x20));
        DrawCircle(dc, cx, cy, dialR + S(2), RGB(0x0E, 0x0D, 0x0B), CLR_INVALID);
        DrawAlphaGlowDisc(dc, cx, cy, static_cast<float>(dialR), RGB(0x32, 0x28, 0x18), 48);

        // Concentric distance rings with explicit meter units (all 3 rings)
        const float ringFracs[3] = { 0.333f, 0.666f, 1.0f };
        for (int i = 0; i < 3; ++i) {
            const float rr = static_cast<float>(dialR) * ringFracs[i];
            DrawAlphaRing(dc, cx, cy, rr, (i == 2) ? 1.8f : 1.0f,
                          (i == 2) ? kBorderGold : RGB(0x52, 0x47, 0x37),
                          (i == 2) ? 195 : 95);
            wchar_t rLbl[24]{};
            FormatRingMeters(static_cast<float>(maxRadInt) * ringFracs[i], rLbl, 24);
            const int ly = (i < 2) ? (cy - static_cast<int>(rr) + S(2)) : (cy - dialR + S(6));
            RECT rLblRc = { cx + S(4), ly, cx + S(44), ly + S(14) };
            DrawTextStyled(dc, rLbl, rLblRc, fonts.small, kTextMutedLift, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }

        // Crosshairs (stock DC_PEN, zero kernel pen alloc)
        {
            HGDIOBJ oldPen = SelectObject(dc, GetStockObject(DC_PEN));
            SetDCPenColor(dc, RGB(0x2D, 0x27, 0x20));
            MoveToEx(dc, cx - dialR + S(2), cy, nullptr);
            LineTo(dc, cx + dialR - S(2), cy);
            MoveToEx(dc, cx, cy - dialR + S(2), nullptr);
            LineTo(dc, cx, cy + dialR - S(2));
            SelectObject(dc, oldPen);
        }

        // Crisp anti-aliased vector double-bezel compass ring + radial ticks
        DrawAlphaRing(dc, cx, cy, static_cast<float>(dialR + S(5)), 1.2f, kAccentGold, 95);
        DrawAlphaRing(dc, cx, cy, static_cast<float>(dialR + S(8)), 0.9f, RGB(0x63, 0x52, 0x39), 65);
        {
            HGDIOBJ oldPen = SelectObject(dc, GetStockObject(DC_PEN));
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
                SetDCPenColor(dc, isMaj ? kAccentGold : RGB(0x52, 0x46, 0x35));
                MoveToEx(dc, x0, y0, nullptr);
                LineTo(dc, x1, y1);
            }
            SelectObject(dc, oldPen);
        }

        // Tiny gold diamond finials at cardinal compass points
        DrawDiamond(dc, cx, cy - dialR - S(5), S(2), kAccentGold);
        DrawDiamond(dc, cx, cy + dialR + S(5), S(2), kBorderGold);
        DrawDiamond(dc, cx - dialR - S(5), cy, S(2), kBorderGold);
        DrawDiamond(dc, cx + dialR + S(5), cy, S(2), kBorderGold);

        // Cardinal labels (N / E / S / W)
        const int cardOff = dialR + S(17);
        DrawTextStyled(dc, isEn ? L"N" : L"北", { cx - S(12), cy - cardOff - S(7), cx + S(12), cy - cardOff + S(7) },
                       fonts.smallBold, kAccentGold, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        DrawTextStyled(dc, isEn ? L"S" : L"南", { cx - S(12), cy + cardOff - S(7), cx + S(12), cy + cardOff + S(7) },
                       fonts.smallBold, kTextMutedLift, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        DrawTextStyled(dc, isEn ? L"W" : L"西", { cx - cardOff - S(12), cy - S(7), cx - cardOff + S(12), cy + S(7) },
                       fonts.smallBold, kTextMutedLift, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        DrawTextStyled(dc, isEn ? L"E" : L"东", { cx + cardOff - S(12), cy - S(7), cx + cardOff + S(12), cy + S(7) },
                       fonts.smallBold, kTextMutedLift, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        // Bottom color legend (2x2 clean grid)
        const int legY0 = h - legendH + S(4);
        const int legMidX = w / 2;
        auto drawLegendItem = [&](int x, int y, COLORREF col, bool diamond, const wchar_t* txt) {
            if (diamond) DrawDiamond(dc, x + S(5), y + S(7), S(4), col);
            else DrawCircle(dc, x + S(5), y + S(7), S(4), col);
            DrawTextStyled(dc, txt, { x + S(14), y, x + (w / 2) - S(16), y + S(15) },
                           fonts.small, kTextMutedLift, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        };
        if (staticBgFinley_) {
            drawLegendItem(S(14), legY0, kAccentGoldHover, false, isEn ? L"Confirmed" : L"确认位置");
            drawLegendItem(legMidX + S(4), legY0, kAccentCyan, false, isEn ? L"Candidate" : L"候选点位");
            DrawTextStyled(dc, isEn ? L"Straight-line bearing · Auto range" : L"虚线指示直线方向 · 自动量程",
                           {S(14), legY0 + S(17), w - S(12), legY0 + S(32)}, fonts.small, kTextMutedLift,
                           DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        } else if (!staticBgMarkers_) {
            DrawTextStyled(dc, isEn ? L"Shortcut markers hidden" : L"捷径标记已隐藏",
                           {S(14), legY0, w - S(12), h - S(8)}, fonts.small, kTextMutedLift,
                           DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        } else {
            drawLegendItem(S(14),         legY0,         kAccentGold,    true,  isEn ? L"Closed"   : L"未开启");
            drawLegendItem(legMidX + S(4), legY0,        kAccentSage,    false, isEn ? L"Open"     : L"已开启");
            drawLegendItem(S(14),         legY0 + S(17), kAccentCyan,    false, isEn ? L"Reusable" : L"可重复");
            drawLegendItem(legMidX + S(4), legY0 + S(17), kTextMutedLift, false, isEn ? L"Locked"  : L"已锁定");
        }
        staticBgDpi_ = dpi;
        staticBgEn_ = isEn;
        staticBgMaxRad_ = maxRadInt;
        staticBgAssetsReady_ = assetsReady;
        staticBgKeyValid_ = true;
        return true;
    }

    bool EnsureSweepScratch(HDC refHdc, int radius, COLORREF color, BYTE peakAlpha) noexcept {
        if (radius <= 8 || radius > 320) return false;
        const int dim = radius * 2 + 1;
        if (sweepRadius_ != radius || !sweepDc_ || !sweepBmp_ || !sweepBits_) {
            if (sweepDc_ && sweepOldBmp_) { SelectObject(sweepDc_, sweepOldBmp_); sweepOldBmp_ = nullptr; }
            if (sweepBmp_) { DeleteObject(sweepBmp_); sweepBmp_ = nullptr; }
            if (sweepDc_)  { DeleteDC(sweepDc_); sweepDc_ = nullptr; }
            sweepBits_ = nullptr;

            BITMAPINFO bmi{};
            bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth       = dim;
            bmi.bmiHeader.biHeight      = -dim;
            bmi.bmiHeader.biPlanes      = 1;
            bmi.bmiHeader.biBitCount    = 32;
            bmi.bmiHeader.biCompression = BI_RGB;

            sweepDc_ = CreateCompatibleDC(refHdc);
            sweepBmp_ = sweepDc_ ? CreateDIBSection(refHdc, &bmi, DIB_RGB_COLORS,
                                                    reinterpret_cast<void**>(&sweepBits_), nullptr, 0)
                                 : nullptr;
            if (!sweepDc_ || !sweepBmp_ || !sweepBits_) {
                if (sweepBmp_) { DeleteObject(sweepBmp_); sweepBmp_ = nullptr; }
                if (sweepDc_)  { DeleteDC(sweepDc_); sweepDc_ = nullptr; }
                sweepBits_ = nullptr;
                sweepRadius_ = 0;
                sweepDim_ = 0;
                return false;
            }
            sweepOldBmp_ = SelectObject(sweepDc_, sweepBmp_);
            std::memset(sweepBits_, 0, static_cast<size_t>(dim) * static_cast<size_t>(dim) * sizeof(uint32_t));

            // Precompute per-pixel polar angle LUT (0..65534, 0xFFFF = outside circle) ONCE per radius
            sweepAngleLut_.assign(static_cast<size_t>(dim) * static_cast<size_t>(dim), 0xFFFFu);
            constexpr float kTwoPi = 6.28318530717958647692f;
            constexpr float kToU16 = 65535.0f / kTwoPi;
            const float rSq = static_cast<float>(radius * radius);
            for (int y = 0; y < dim; ++y) {
                const float dy = static_cast<float>(y - radius);
                const float dySq = dy * dy;
                uint16_t* lutRow = sweepAngleLut_.data() + static_cast<size_t>(y) * static_cast<size_t>(dim);
                for (int x = 0; x < dim; ++x) {
                    const float dx = static_cast<float>(x - radius);
                    const float dSq = dx * dx + dySq;
                    if (dSq <= rSq && dSq > 4.0f) {
                        float ang = std::atan2(dx, -dy);
                        if (ang < 0.0f) ang += kTwoPi;
                        uint32_t q = static_cast<uint32_t>(ang * kToU16 + 0.5f);
                        if (q >= 65535u) q = 0u;
                        lutRow[x] = static_cast<uint16_t>(q);
                    }
                }
            }
            sweepRadius_ = radius;
            sweepDim_ = dim;
            sweepPrevDirtyValid_ = false;
        }

        if (!sweepRampValid_ || sweepRampColor_ != color || sweepRampAlpha_ != peakAlpha) {
            const float cr = static_cast<float>(GetRValue(color));
            const float cg = static_cast<float>(GetGValue(color));
            const float cb = static_cast<float>(GetBValue(color));
            const float baseA = static_cast<float>(peakAlpha) / 255.0f;
            for (int i = 0; i < 256; ++i) {
                const float t = static_cast<float>(i) / 255.0f;
                const float a = t * t * baseA;
                const uint32_t ai = static_cast<uint32_t>(a * 255.0f + 0.5f);
                const uint32_t ri = static_cast<uint32_t>(cr * a + 0.5f);
                const uint32_t gi = static_cast<uint32_t>(cg * a + 0.5f);
                const uint32_t bi = static_cast<uint32_t>(cb * a + 0.5f);
                sweepRamp_[static_cast<size_t>(i)] = (ai << 24) | (ri << 16) | (gi << 8) | bi;
            }
            sweepRampColor_ = color;
            sweepRampAlpha_ = peakAlpha;
            sweepRampValid_ = true;
        }
        return true;
    }

    void DrawSweepWedge(HDC hdc, int cx, int cy, int radius, float sweepAngleRad,
                        float wedgeWidthRad, COLORREF color, BYTE peakAlpha) noexcept {
        if (radius <= 8 || peakAlpha == 0) return;
        if (!EnsureSweepScratch(hdc, radius, color, peakAlpha)) return;

        const int dim = sweepDim_;
        // Clear only the previously written wedge bounding box
        if (sweepPrevDirtyValid_) {
            const int cy0 = std::clamp(sweepPrevMinY_, 0, dim - 1);
            const int cy1 = std::clamp(sweepPrevMaxY_, 0, dim - 1);
            const int cx0 = std::clamp(sweepPrevMinX_, 0, dim - 1);
            const int cx1 = std::clamp(sweepPrevMaxX_, 0, dim - 1);
            const size_t spanBytes = static_cast<size_t>(cx1 - cx0 + 1) * sizeof(uint32_t);
            for (int y = cy0; y <= cy1; ++y) {
                std::memset(sweepBits_ + static_cast<size_t>(y) * static_cast<size_t>(dim) + cx0, 0, spanBytes);
            }
        }

        // Compute tight bounding box of the circular sector (center + arc sample points)
        int minX = radius, maxX = radius;
        int minY = radius, maxY = radius;
        const float rF = static_cast<float>(radius);
        for (int s = 0; s <= 4; ++s) {
            const float a = sweepAngleRad - (wedgeWidthRad * static_cast<float>(s) * 0.25f);
            const int px = radius + static_cast<int>(std::sin(a) * rF);
            const int py = radius - static_cast<int>(std::cos(a) * rF);
            minX = std::min(minX, px);
            maxX = std::max(maxX, px);
            minY = std::min(minY, py);
            maxY = std::max(maxY, py);
        }
        minX = std::clamp(minX - 2, 0, dim - 1);
        maxX = std::clamp(maxX + 2, 0, dim - 1);
        minY = std::clamp(minY - 2, 0, dim - 1);
        maxY = std::clamp(maxY + 2, 0, dim - 1);

        constexpr float kTwoPi = 6.28318530717958647692f;
        constexpr uint32_t kMod = 65535u;
        float normSweep = std::fmod(sweepAngleRad, kTwoPi);
        if (normSweep < 0.0f) normSweep += kTwoPi;
        const uint32_t sweepU16 = static_cast<uint32_t>(normSweep * (65535.0f / kTwoPi) + 0.5f) % kMod;
        const uint32_t wedgeU16 = std::max<uint32_t>(1u, static_cast<uint32_t>(wedgeWidthRad * (65535.0f / kTwoPi) + 0.5f));
        const uint32_t invWedgeFix = (255u << 16) / wedgeU16;

        for (int y = minY; y <= maxY; ++y) {
            const uint16_t* lutRow = sweepAngleLut_.data() + static_cast<size_t>(y) * static_cast<size_t>(dim);
            uint32_t* row = sweepBits_ + static_cast<size_t>(y) * static_cast<size_t>(dim);
            for (int x = minX; x <= maxX; ++x) {
                const uint16_t ang = lutRow[x];
                if (ang == 0xFFFFu) continue;
                uint32_t diff = (sweepU16 >= ang) ? (sweepU16 - ang) : (sweepU16 + kMod - ang);
                if (diff <= wedgeU16) {
                    const uint32_t tIdx = 255u - std::min<uint32_t>(255u, (diff * invWedgeFix) >> 16);
                    row[x] = sweepRamp_[tIdx];
                }
            }
        }

        sweepPrevMinX_ = minX;
        sweepPrevMaxX_ = maxX;
        sweepPrevMinY_ = minY;
        sweepPrevMaxY_ = maxY;
        sweepPrevDirtyValid_ = true;

        const int bw = maxX - minX + 1;
        const int bh = maxY - minY + 1;
        BLENDFUNCTION bf{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        AlphaBlend(hdc, cx - radius + minX, cy - radius + minY, bw, bh,
                   sweepDc_, minX, minY, bw, bh, bf);
    }

    RECT bounds_{};
    std::vector<BlipHit> blips_;
    int hoveredBlip_ = -1;
    POINT pointer_{-1, -1};
    RECT mapToggleRc_{};
    RECT popoverCardRc_{};
    RECT popoverActionRc_{};
    size_t popoverBlipRow_ = 0;
    uint64_t popoverWorldId_ = 0;
    int32_t popoverGuid_ = 0;
    int32_t popoverEntityIndex_ = -1;
    int32_t popoverEntityVersion_ = 0;
    bool popoverIsCloseAction_ = false;
    bool hoverPopoverAction_ = false;
    bool showMap_ = true;
    bool hoverMapToggle_ = false;
    HDC mapSrcDc_ = nullptr;
    bool mapCached_ = false;
    bool mapWasTrench_ = false;
    int mapLeft_ = 0, mapTop_ = 0;
    float mapSide_ = 0;

    // Static radar backdrop cache
    HDC staticBgDc_ = nullptr;
    HBITMAP staticBgBmp_ = nullptr;
    HGDIOBJ staticBgOldBmp_ = nullptr;
    int staticBgW_ = 0;
    int staticBgH_ = 0;
    UINT staticBgDpi_ = 0;
    bool staticBgEn_ = false;
    bool staticBgFinley_ = false, staticBgMarkers_ = true;
    int staticBgRightReserve_ = 0;
    int staticBgMaxRad_ = 0;
    bool staticBgAssetsReady_ = false;
    bool staticBgKeyValid_ = false;

    // Reusable LUT-accelerated sweep wedge scratch DIB
    HDC sweepDc_ = nullptr;
    HBITMAP sweepBmp_ = nullptr;
    HGDIOBJ sweepOldBmp_ = nullptr;
    uint32_t* sweepBits_ = nullptr;
    int sweepRadius_ = 0;
    int sweepDim_ = 0;
    std::vector<uint16_t> sweepAngleLut_;
    std::array<uint32_t, 256> sweepRamp_{};
    COLORREF sweepRampColor_ = 0;
    BYTE sweepRampAlpha_ = 0;
    bool sweepRampValid_ = false;
    int sweepPrevMinX_ = 0, sweepPrevMaxX_ = 0;
    int sweepPrevMinY_ = 0, sweepPrevMaxY_ = 0;
    bool sweepPrevDirtyValid_ = false;
};

} // namespace trainer
