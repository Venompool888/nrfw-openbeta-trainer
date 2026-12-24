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
#include "finley_catalog.hpp"
#include "i18n.hpp"
#include "item_catalog.hpp"
#include "moonknight_venompool_provenance.hpp"
#include "theme.hpp"
#include "trainer_api.hpp"
#include "whisper_catalog.hpp"
#include "active_map.hpp"
#include "whisper_routing.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace trainer {

class FinleyWorldView {
public:
    enum class ActionKind : uint8_t {
        None = 0,
        RestockAll,
        CleansePestilence,
        SetTimeNormalized,
        ToggleClockPause,
        SetWeatherPreset,
        ToggleDynamicWeather,
        ShowInfoToast,
    };

    struct ActionEvent {
        ActionKind kind = ActionKind::None;
        float floatVal = 0.0f;
        int32_t intVal = 0;
        bool boolVal = false;
        std::wstring toastMsg;
        bool toastOk = true;
    };

    static bool CanSetWeather(const nrfw::LiveSnapshot& snap) noexcept {
        return snap.realmWriteAllowed && snap.weather.available && snap.weather.writable;
    }

    struct HitRect {
        enum Kind : uint8_t {
            None = 0,
            BtnRestock,
            BtnRelocateInfo,
            BtnTeleportInfo,
            SpotChip,
            OfferFilter,
            OffersScrollbar,
            LayerWhispers,
            LayerFinley,
            LayerPlague,
            MapToggleTrench,
            MapZoomIn,
            MapZoomOut,
            MapZoomReset,
            MapFollow,
            MapArea,
            MapPin,
            InsetChip,
            TimeChip,
            TimeSlider,
            ClockPause,
            WeatherAuto,
            WeatherChip,
            StripRestock,
            StripCleansePestilence,
        };
        Kind kind = None;
        RECT rc{};
        int32_t id = 0;
    };

    struct MapPinInfo {
        enum PinKind : uint8_t { FinleySpot = 0, Whisper = 1, Hero = 2, Plague = 3 };
        PinKind kind = Whisper;
        int32_t id = 0;
        int sx = 0, sy = 0;
        bool active = false;
        bool unlocked = false;
        bool fastTravelUnlocked = false;
        bool underground = false;
        float wx = 0.0f, wy = 0.0f, wz = 0.0f;
        std::wstring name;
        std::wstring region;
        std::wstring tip;
    };

    FinleyWorldView() = default;
    ~FinleyWorldView() { InvalidateCache(); }
    FinleyWorldView(const FinleyWorldView&) = delete;
    FinleyWorldView& operator=(const FinleyWorldView&) = delete;

    void InvalidateCache() noexcept {
        if (mapCacheDc_ && mapCacheOldBmp_) {
            SelectObject(mapCacheDc_, mapCacheOldBmp_);
            mapCacheOldBmp_ = nullptr;
        }
        if (mapCacheBmp_) {
            DeleteObject(mapCacheBmp_);
            mapCacheBmp_ = nullptr;
        }
        if (mapCacheDc_) {
            DeleteDC(mapCacheDc_);
            mapCacheDc_ = nullptr;
        }
        if (mapSrcDc_) {
            DeleteDC(mapSrcDc_);
            mapSrcDc_ = nullptr;
        }
        if (routeDashPen_) {
            DeleteObject(routeDashPen_);
            routeDashPen_ = nullptr;
        }
        mapCacheW_ = mapCacheH_ = 0;
        mapCacheValid_ = false;
        mapCacheTrench_ = false;
    }

    void SetBounds(const RECT& areaRc) noexcept {
        area_ = areaRc;
        ClampMapPan();
    }
    const RECT& GetMapCanvasRect() const noexcept { return mapCanvasRc_; }
    const RECT& GetOffersListRect() const noexcept { return offersListRc_; }
    const RECT& GetCleansePestilenceRect() const noexcept { return cleanseBtnRc_; }
    const RECT& GetPlagueCardRect() const noexcept { return plagueBoxRc_; }
    const RECT& GetPlagueOutbreakBadgeRect() const noexcept { return plagueOutbreakRc_; }
    const RECT& GetDanosBoxRect() const noexcept { return danosBoxRc_; }
    const RECT& GetTrenchToggleRect() const noexcept { return trenchBtnRc_; }
    void SelectFinleySpot(int32_t idx) noexcept { inspectedSpot_ = std::clamp(idx, -1, 6); }
    void SelectWhisperId(int32_t id) noexcept { selectedWhisperId_ = id; }
    void ResetMapView() noexcept {
        followHero_ = false;
        followSnapNext_ = false;
        targetZoom_ = 1.0f;
        targetPanX_ = 0.0f;
        targetPanY_ = 0.0f;
        ClampPanForZoom(targetPanX_, targetPanY_, targetZoom_);
    }

    enum class MapOverride : uint8_t { Auto = 0, Surface = 1, Trench = 2 };

    void SwitchActiveMap(bool nextTrench, bool keepFollow) noexcept {
        trench_ = nextTrench;
        InvalidateCache();
        draggingMap_ = false;
        hoveredPinIdx_ = -1;
        hoveredHit_ = {};
        pins_.clear();
        mapZoom_ = targetZoom_ = 1.0f;
        mapPanX_ = mapPanY_ = targetPanX_ = targetPanY_ = 0.0f;
        if (keepFollow) {
            followAutoZoomPending_ = true;
            followSnapNext_ = followHero_;
        } else {
            followHero_ = false;
            followAutoZoomPending_ = false;
            followSnapNext_ = false;
        }
    }

    bool trench_ = false;
    void UpdateHeroPose(const nrfw::LiveSnapshot& snap) noexcept {
        const float x = snap.heroPosX;
        const float z = snap.heroPosZ;
        if (!snap.inWorld || !snap.heroPosValid || !std::isfinite(x) || !std::isfinite(z)) {
            heroPoseValid_ = false;
            heroHasYaw_ = false;
            heroWorldRev_ = 0;
            followAutoZoomPending_ = true;
            if (!snap.inWorld) {
                lastHeroInTrench_ = false;
                mapOverride_ = MapOverride::Auto;
                if (trench_) {
                    SwitchActiveMap(false, true);
                }
            }
            return;
        }

        const bool heroInTrench = nrfw::InBlackTrench(x, z);
        if (heroPoseValid_ && heroInTrench != lastHeroInTrench_) {
            mapOverride_ = MapOverride::Auto;
        }
        lastHeroInTrench_ = heroInTrench;
        const bool desiredTrench = (mapOverride_ == MapOverride::Auto)
            ? heroInTrench
            : (mapOverride_ == MapOverride::Trench);
        const bool changedMap = (trench_ != desiredTrench);
        if (changedMap) {
            SwitchActiveMap(desiredTrench, true);
        }
        const float dx = x - heroSampleX_;
        const float dz = z - heroSampleZ_;
        const float moved = std::hypot(dx, dz);
        const bool worldChanged = (heroWorldRev_ != snap.worldRevision);
        const bool reset = changedMap || !heroPoseValid_ || worldChanged || moved > 15.0f;
        if (worldChanged) {
            followAutoZoomPending_ = true;
        }

        heroPoseValid_ = true;
        heroWorldRev_ = snap.worldRevision;
        heroTargetX_ = x;
        heroTargetZ_ = z;
        if (reset) {
            heroSmoothX_ = x;
            heroSmoothZ_ = z;
        }

        // Match radar widget movement-inferred yaw fallback and ignore teleports.
        const bool hadYaw = heroHasYaw_ && !reset;
        const bool liveYaw = snap.heroYawValid && std::isfinite(snap.heroYaw);
        const bool infer = !reset && moved > 0.22f;
        if (reset || liveYaw || infer) {
            heroSampleX_ = x;
            heroSampleZ_ = z;
        }
        heroHasYaw_ = hadYaw || liveYaw || infer;
        if (liveYaw) {
            heroTargetYaw_ = snap.heroYaw;
        } else if (infer) {
            heroTargetYaw_ = std::atan2(dx, dz);
        } else if (reset) {
            heroTargetYaw_ = 0.0f;
        }
        if (!hadYaw) {
            heroSmoothYaw_ = heroTargetYaw_;
        }
    }

    void FocusWorldPoint(float wx, float wz, float zoom = 1.9f) noexcept {
        float u = 0.5f, v = 0.5f;
        nrfw::ProjectActiveMap(trench_, wx, wz, u, v);
        if (!nrfw::IsMapUvOnSurface(u, v)) return;
        followHero_ = false;
        followSnapNext_ = false;
        targetZoom_ = std::clamp(zoom, 1.0f, 4.5f);
        targetPanX_ = 0.5f - u;
        targetPanY_ = 0.5f - v;
        ClampPanForZoom(targetPanX_, targetPanY_, targetZoom_);
    }

    bool IsMapMotionActive() const noexcept {
        return IsMapCameraMotionActive() || IsHeroPoseMoving() || IsFollowCameraPending();
    }

    bool IsOffersScrollActive() const noexcept {
        return std::fabs(static_cast<float>(targetOffersScrollY_) - offersScrollYf_) > 0.4f;
    }

    bool StepAnimation(float dt, bool& outMapDirty, bool& outOffersDirty) noexcept {
        outMapDirty = false;
        outOffersDirty = false;
        dt = std::clamp(dt, 0.0005f, 0.05f);

        // Smooth hero position & yaw (shortest-arc across +/- pi).
        if (heroPoseValid_) {
            const float posDist = std::hypot(heroTargetX_ - heroSmoothX_, heroTargetZ_ - heroSmoothZ_);
            const float yawDelta = heroHasYaw_ ? std::remainder(heroTargetYaw_ - heroSmoothYaw_, kTwoPi) : 0.0f;
            if (posDist > 0.02f || std::fabs(yawDelta) > 0.005f) {
                const float kPose = 1.0f - std::exp(-16.0f * dt);
                heroSmoothX_ += (heroTargetX_ - heroSmoothX_) * kPose;
                heroSmoothZ_ += (heroTargetZ_ - heroSmoothZ_) * kPose;
                if (heroHasYaw_) {
                    heroSmoothYaw_ = std::remainder(heroSmoothYaw_ + yawDelta * kPose, kTwoPi);
                }
                if (std::hypot(heroTargetX_ - heroSmoothX_, heroTargetZ_ - heroSmoothZ_) <= 0.02f) {
                    heroSmoothX_ = heroTargetX_;
                    heroSmoothZ_ = heroTargetZ_;
                }
                if (!heroHasYaw_ || std::fabs(std::remainder(heroTargetYaw_ - heroSmoothYaw_, kTwoPi)) <= 0.005f) {
                    heroSmoothYaw_ = heroTargetYaw_;
                }
                outMapDirty = true;
            }
        }

        // Navigation-style camera follow with gentle forward lead and deadzone.
        const bool followingActive = followHero_ && heroPoseValid_ && !draggingMap_;
        if (followingActive) {
            float hu = 0.0f, hv = 0.0f;
            nrfw::ProjectActiveMap(trench_, heroSmoothX_, heroSmoothZ_, hu, hv);
            if (nrfw::IsMapUvOnSurface(hu, hv)) {
                if (followAutoZoomPending_) {
                    followAutoZoomPending_ = false;
                    followSnapNext_ = true;
                    if (targetZoom_ < 1.35f) {
                        targetZoom_ = 1.8f;
                    }
                }
                float desiredX = targetPanX_;
                float desiredY = targetPanY_;
                if (ComputeFollowTarget(desiredX, desiredY, targetZoom_)) {
                    float viewW = 1.0f, viewH = 1.0f;
                    GetMapViewDims(viewW, viewH);
                    const float minDim = std::min(viewW, viewH);
                    const float imgSz = ComputeBaseMapSize(viewW, viewH) * std::max(1.0f, targetZoom_);
                    const float deadzone = 0.045f * minDim / imgSz;
                    const float dist = std::hypot(desiredX - targetPanX_, desiredY - targetPanY_);
                    if (followSnapNext_ || dist > deadzone) {
                        targetPanX_ = desiredX;
                        targetPanY_ = desiredY;
                        followSnapNext_ = false;
                    }
                }
            }
        }

        if (IsMapCameraMotionActive()) {
            const float kZoom = 1.0f - std::exp(-16.0f * dt);
            const float kPan = followingActive
                ? (1.0f - std::exp(-4.8f * dt))
                : kZoom;
            mapZoom_ += (targetZoom_ - mapZoom_) * kZoom;
            mapPanX_ += (targetPanX_ - mapPanX_) * kPan;
            mapPanY_ += (targetPanY_ - mapPanY_) * kPan;
            if (!IsMapCameraMotionActive()) {
                mapZoom_ = targetZoom_;
                mapPanX_ = targetPanX_;
                mapPanY_ = targetPanY_;
            }
            ClampMapPan();
            outMapDirty = true;
        }

        if (IsOffersScrollActive()) {
            const float ks = 1.0f - std::exp(-18.0f * dt);
            offersScrollYf_ += (static_cast<float>(targetOffersScrollY_) - offersScrollYf_) * ks;
            if (!IsOffersScrollActive()) {
                offersScrollYf_ = static_cast<float>(targetOffersScrollY_);
            }
            const int nextScroll = std::clamp(static_cast<int>(std::lround(offersScrollYf_)), 0, offersMaxScroll_);
            if (nextScroll != offersScrollY_) {
                offersScrollY_ = nextScroll;
            }
            outOffersDirty = true;
        }

        return outMapDirty || outOffersDirty;
    }

    bool OnMouseMove(int mx, int my, const nrfw::LiveSnapshot& snap, bool isEn) noexcept {
        if (draggingOffers_) return DragOffersTo(my);
        bool dirty = false;
        if (draggingMap_) {
            followHero_ = false;
            followSnapNext_ = false;
            float viewW = 1.0f, viewH = 1.0f;
            GetMapViewDims(viewW, viewH);
            const float imgSz = ComputeBaseMapSize(viewW, viewH) * std::max(1.0f, mapZoom_);
            const float dx = static_cast<float>(mx - dragStartX_) / imgSz;
            const float dy = static_cast<float>(my - dragStartY_) / imgSz;
            mapPanX_ = dragStartPanX_ + dx;
            mapPanY_ = dragStartPanY_ + dy;
            ClampMapPan();
            targetPanX_ = mapPanX_;
            targetPanY_ = mapPanY_;
            targetZoom_ = mapZoom_;
            return true;
        }

        if (draggingTimeSlider_) {
            float t = ComputeTimeSliderValue(mx);
            hoverTimePreview_ = t;
            return true;
        }

        const HitId prevHit = hoveredHit_;
        hoveredHit_ = FindHit(mx, my);
        if (hoveredHit_ != prevHit) dirty = true;

        // Check pin hover inside map canvas
        const int prevPin = hoveredPinIdx_;
        hoveredPinIdx_ = -1;
        if (PtInRect(&mapCanvasRc_, { mx, my })) {
            int bestD2 = 16 * 16;
            for (size_t i = 0; i < pins_.size(); ++i) {
                if (pins_[i].kind == MapPinInfo::Hero) continue;
                const int dx = mx - pins_[i].sx;
                const int dy = my - pins_[i].sy;
                const int d2 = dx * dx + dy * dy;
                const int r = (pins_[i].kind == MapPinInfo::FinleySpot) ? 18 : 13;
                if (d2 <= r * r && d2 < bestD2) {
                    bestD2 = d2;
                    hoveredPinIdx_ = static_cast<int>(i);
                }
            }
        }
        if (hoveredPinIdx_ != prevPin) dirty = true;
        (void)snap; (void)isEn;
        return dirty;
    }

    bool OnMouseLeave() noexcept {
        bool dirty = (hoveredHit_.kind != HitRect::None || hoveredPinIdx_ != -1);
        hoveredHit_ = {};
        hoveredPinIdx_ = -1;
        return dirty;
    }

    void CancelDrag() noexcept {
        draggingMap_ = false;
        draggingTimeSlider_ = false;
        draggingOffers_ = false;
    }

    bool OnMouseWheel(int mx, int my, int delta) noexcept {
        if (draggingOffers_) return false;
        if (PtInRect(&offersListRc_, { mx, my })) {
            const int step = -static_cast<int>(std::lround(static_cast<double>(delta) / 120.0 * 64.0));
            const int next = std::clamp(targetOffersScrollY_ + step, 0, offersMaxScroll_);
            if (next != targetOffersScrollY_) {
                targetOffersScrollY_ = next;
                return true;
            }
            return false;
        }
        if (PtInRect(&mapCanvasRc_, { mx, my })) {
            const float factor = (delta > 0) ? 1.24f : (1.0f / 1.24f);
            const float newZoom = std::clamp(targetZoom_ * factor, 1.0f, 4.5f);
            if (std::fabs(newZoom - targetZoom_) < 0.001f) return false;
            if (!followHero_) {
                // Zoom centered toward mouse cursor when panning freely.
                float viewW = 1.0f, viewH = 1.0f;
                GetMapViewDims(viewW, viewH);
                const float baseSz = ComputeBaseMapSize(viewW, viewH);
                const float mcx = static_cast<float>(mapCanvasRc_.left + mapCanvasRc_.right) * 0.5f;
                const float mcy = static_cast<float>(mapCanvasRc_.top + mapCanvasRc_.bottom) * 0.5f;
                const float ox = (static_cast<float>(mx) - mcx) / baseSz;
                const float oy = (static_cast<float>(my) - mcy) / baseSz;
                const float ratio = 1.0f / targetZoom_ - 1.0f / newZoom;
                targetPanX_ -= ox * ratio;
                targetPanY_ -= oy * ratio;
            }
            targetZoom_ = newZoom;
            followAutoZoomPending_ = false;
            ClampPanForZoom(targetPanX_, targetPanY_, targetZoom_);
            return true;
        }
        return false;
    }

    ActionEvent OnLButtonDown(int mx, int my, const nrfw::LiveSnapshot& snap, bool isEn) noexcept {
        ActionEvent ev;

        // Scrubbing is a preview until capture ends with a valid release.
        if (PtInRect(&timeSliderRc_, { mx, my })) {
            if (!snap.realmWriteAllowed || !snap.realmTime.available || !snap.realmTime.writable) return ev;
            draggingTimeSlider_ = true;
            hoverTimePreview_ = ComputeTimeSliderValue(mx);
            return ev;
        }

        // Check non-map buttons / chips first across all three panels
        const HitRect* matchedHit = nullptr;
        auto scanHits = [&](const std::vector<HitRect>& list) {
            if (matchedHit) return;
            for (const auto& h : list) {
                if (PtInRect(&h.rc, { mx, my })) {
                    matchedHit = &h;
                    return;
                }
            }
        };
        scanHits(leftHits_);
        scanHits(rightHits_);
        scanHits(stripHits_);

        if (matchedHit) {
            const auto& h = *matchedHit;
            switch (h.kind) {
                case HitRect::BtnRestock:
                case HitRect::StripRestock:
                    ev.kind = ActionKind::RestockAll;
                    return ev;
                case HitRect::StripCleansePestilence:
                    // Defensive Paint-to-Click race guard: AddHit is omitted when disabled,
                    // but snapshot state may change before click dispatch.
                    if (snap.realmWriteAllowed && snap.pestilence.cleanseAvailable) {
                        ev.kind = ActionKind::CleansePestilence;
                    } else {
                        ev.kind = ActionKind::ShowInfoToast;
                        ev.toastOk = false;
                        ev.toastMsg = isEn
                            ? L"Cleanse Pestilence requires Solo or Co-op Risk-All mode with SimBridge ready"
                            : L"一键消除灾地需要单人王国或联机风险模式且引擎就绪";
                    }
                    return ev;
                case HitRect::BtnRelocateInfo:
                    ev.kind = ActionKind::ShowInfoToast;
                    ev.toastOk = true;
                    ev.toastMsg = isEn
                        ? L"Finley relocate is DEFER (read-only until live streaming-node verification)"
                        : L"芬利强行换位为只读/DEFER（需等待实机流式节点校验，避免存档损坏）";
                    return ev;
                case HitRect::BtnTeleportInfo:
                    ev.kind = ActionKind::ShowInfoToast;
                    ev.toastOk = true;
                    ev.toastMsg = isEn
                        ? L"Cross-chunk raw Transform3D warp is unsafe (DEFER) — use landmark hint on map"
                        : L"跨区块强传易掉虚空已禁用（DEFER），请参考右侧地图地标与最近低语";
                    return ev;
                case HitRect::SpotChip:
                    inspectedSpot_ = h.id;
                    if (const auto* spots = nrfw::GetFinleySpots(); spots && h.id >= 0 && h.id < 7) {
                        const auto& sp = spots[h.id];
                        if (nrfw::InBlackTrench(sp.x, sp.z)) {
                            if (!trench_) {
                                mapOverride_ = MapOverride::Trench;
                                SwitchActiveMap(true, false);
                            }
                            FocusWorldPoint(sp.x, sp.z, std::max(1.5f, targetZoom_));
                        } else if (nrfw::OnActiveMap(false, sp)) {
                            if (trench_) {
                                mapOverride_ = MapOverride::Surface;
                                SwitchActiveMap(false, false);
                            }
                            FocusWorldPoint(sp.x, sp.z, std::max(1.5f, targetZoom_));
                        }
                    }
                    return ev;
                case HitRect::OfferFilter:
                    offerFilter_ = h.id;
                    SetOffersScroll(0);
                    return ev;
                case HitRect::OffersScrollbar: {
                    // Preserve the grab point on the thumb. A track click centers it under the pointer.
                    const int thumbH = h.rc.bottom - h.rc.top - offersThumbTravel_;
                    const int thumbTop = h.rc.top + OffersThumbOffset();
                    const bool onThumb = my >= thumbTop && my < thumbTop + thumbH;
                    draggingOffers_ = true;
                    dragStartY_ = onThumb ? my : h.rc.top + thumbH / 2;
                    dragStartOffersY_ = onThumb ? offersScrollY_ : 0;
                    DragOffersTo(my);
                    return ev;
                }
                case HitRect::LayerWhispers:
                    showWhispers_ = !showWhispers_;
                    return ev;
                case HitRect::LayerFinley:
                    showFinley_ = !showFinley_;
                    return ev;
                case HitRect::LayerPlague:
                    showPlague_ = !showPlague_;
                    return ev;
                case HitRect::MapToggleTrench: {
                    const bool nextTrench = !trench_;
                    mapOverride_ = nextTrench ? MapOverride::Trench : MapOverride::Surface;
                    const bool heroOnNext = heroPoseValid_ && (nextTrench ? lastHeroInTrench_ : !lastHeroInTrench_);
                    SwitchActiveMap(nextTrench, heroOnNext);
                    return ev;
                }
                case HitRect::MapZoomIn:
                    targetZoom_ = std::clamp(targetZoom_ * 1.28f, 1.0f, 4.5f);
                    followAutoZoomPending_ = false;
                    ClampPanForZoom(targetPanX_, targetPanY_, targetZoom_);
                    return ev;
                case HitRect::MapZoomOut:
                    targetZoom_ = std::clamp(targetZoom_ / 1.28f, 1.0f, 4.5f);
                    followAutoZoomPending_ = false;
                    ClampPanForZoom(targetPanX_, targetPanY_, targetZoom_);
                    return ev;
                case HitRect::MapZoomReset:
                    ResetMapView();
                    return ev;
                case HitRect::MapFollow:
                    followHero_ = !followHero_;
                    if (followHero_) {
                        mapOverride_ = MapOverride::Auto;
                        if (heroPoseValid_ && trench_ != lastHeroInTrench_) {
                            SwitchActiveMap(lastHeroInTrench_, true);
                        }
                        followAutoZoomPending_ = false;
                        followSnapNext_ = true;
                        if (targetZoom_ < 1.4f) {
                            targetZoom_ = 1.8f;
                            ClampPanForZoom(targetPanX_, targetPanY_, targetZoom_);
                        }
                    } else {
                        followSnapNext_ = false;
                    }
                    return ev;
                case HitRect::InsetChip: {
                    // Finley inset chips encode -(spotIndex + 1). Whisper IDs are int32 hashes.
                    size_t spotCount = 0;
                    nrfw::GetFinleySpots(&spotCount);
                    const bool isFinleyInset = (h.id < 0 && h.id >= -static_cast<int>(spotCount));
                    if (isFinleyInset) {
                        inspectedSpot_ = (-h.id - 1);
                        if (const auto* spots = nrfw::GetFinleySpots(); spots && inspectedSpot_ >= 0 && inspectedSpot_ < 7) {
                            const auto& sp = spots[inspectedSpot_];
                            if (nrfw::InBlackTrench(sp.x, sp.z)) {
                                mapOverride_ = MapOverride::Trench;
                                SwitchActiveMap(true, false);
                                FocusWorldPoint(sp.x, sp.z, 1.8f);
                            }
                        }
                    } else {
                        selectedWhisperId_ = h.id;
                        if (const auto* w = nrfw::FindWhisperById(h.id); w && nrfw::InBlackTrench(w->x, w->z)) {
                            mapOverride_ = MapOverride::Trench;
                            SwitchActiveMap(true, false);
                            FocusWorldPoint(w->x, w->z, 1.8f);
                        }
                    }
                    return ev;
                }
                case HitRect::TimeChip: {
                    static constexpr float kPresets[4] = { 0.25f, 0.50f, 0.75f, 1.f / 24.f };
                    if (h.id >= 0 && h.id < 4) {
                        ev.kind = ActionKind::SetTimeNormalized;
                        ev.floatVal = kPresets[h.id];
                        return ev;
                    }
                    break;
                }
                case HitRect::ClockPause:
                    ev.kind = ActionKind::ToggleClockPause;
                    ev.boolVal = !snap.realmTime.paused;
                    return ev;
                case HitRect::WeatherAuto:
                    if (!CanSetWeather(snap)) return ev;
                    ev.kind = ActionKind::ToggleDynamicWeather;
                    ev.boolVal = !snap.weather.dynamicEnabled;
                    return ev;
                case HitRect::WeatherChip:
                    if (!CanSetWeather(snap)) return ev;
                    ev.kind = ActionKind::SetWeatherPreset;
                    ev.intVal = h.id;
                    return ev;
                default:
                    break;
            }
        }

        // Check pin click or start map drag
        if (PtInRect(&mapCanvasRc_, { mx, my })) {
            if (hoveredPinIdx_ >= 0 && static_cast<size_t>(hoveredPinIdx_) < pins_.size()) {
                const auto& p = pins_[static_cast<size_t>(hoveredPinIdx_)];
                if (p.kind == MapPinInfo::FinleySpot) {
                    inspectedSpot_ = p.id;
                    return ev;
                } else if (p.kind == MapPinInfo::Whisper) {
                    selectedWhisperId_ = p.id;
                    return ev;
                }
            }
            draggingMap_ = true;
            followHero_ = false;
            followSnapNext_ = false;
            dragStartX_ = mx;
            dragStartY_ = my;
            dragStartPanX_ = mapPanX_;
            dragStartPanY_ = mapPanY_;
        }
        return ev;
    }

    ActionEvent OnLButtonUp(int mx, int my) noexcept {
        ActionEvent ev;
        draggingMap_ = false;
        if (draggingOffers_) {
            DragOffersTo(my);
            draggingOffers_ = false;
            hoveredHit_ = FindHit(mx, my);
        }
        if (draggingTimeSlider_) {
            draggingTimeSlider_ = false;
            ev.kind = ActionKind::SetTimeNormalized;
            ev.floatVal = ComputeTimeSliderValue(mx);
        }
        return ev;
    }

    void ResetSessionControls() noexcept {
        OnMouseLeave();
        pins_.clear();
        rightHits_.clear();
        timeSliderRc_ = {};
        cleanseBtnRc_ = {};
        leftHits_.clear();
        stripHits_.clear();
        heroPoseValid_ = false;
        heroHasYaw_ = false;
        heroWorldRev_ = 0;
        lastHeroInTrench_ = false;
        mapOverride_ = MapOverride::Auto;
        if (trench_) {
            SwitchActiveMap(false, true);
        } else {
            InvalidateCache();
        }
        followAutoZoomPending_ = true;
        followSnapNext_ = false;
    }

    bool IsDragging() const noexcept { return draggingMap_ || draggingTimeSlider_ || draggingOffers_; }
    const RECT& GetPointerUpdateRect() const noexcept {
        if (draggingOffers_) return offersListRc_;
        if (draggingMap_) return mapCanvasRc_;
        return area_;
    }

    void GetMainRegionRects(UINT dpi, int leftTopOffset,
                            RECT& outLeftBody, RECT& outRight, RECT& outStrip) const noexcept {
        auto S = [dpi](int px) { return theme::Scale(px, dpi); };
        const int totalW = area_.right - area_.left;
        const int totalH = area_.bottom - area_.top;
        const int gap = S(12);
        const int stripH = S(74);
        const int mainH = std::max(S(180), totalH - stripH - gap);
        const int leftW = std::clamp(totalW * 36 / 100, S(340), S(460));
        outLeftBody = { area_.left, area_.top + leftTopOffset, area_.left + leftW, area_.top + mainH };
        outRight    = { outLeftBody.right + gap, area_.top, area_.right, area_.top + mainH };
        outStrip    = { area_.left, outRight.bottom + gap, area_.right, area_.bottom };
    }

    void Paint(HDC hdc,
               const nrfw::LiveSnapshot& snap,
               double animSeconds,
               bool isEn,
               UINT dpi,
               const theme::FontSet& fonts,
               AssetLoader& assets,
               const RECT* dirtyRc = nullptr,
               int leftTopOffset = 0,
               bool worldStripOnly = false) {
        using namespace theme;

        const int totalW = area_.right - area_.left;
        const int totalH = area_.bottom - area_.top;
        if (totalW < 300 || totalH < 240) return;

        RECT leftRc{}, rightRc{}, stripRc{};
        GetMainRegionRects(dpi, leftTopOffset, leftRc, rightRc, stripRc);

        auto overlapsDirty = [&](const RECT& rc) -> bool {
            if (!dirtyRc) return true;
            RECT hit{};
            return IntersectRect(&hit, &rc, dirtyRc) != FALSE;
        };

        if (worldStripOnly) {
            leftHits_.clear();
            rightHits_.clear();
            pins_.clear();
        } else {
            if (overlapsDirty(leftRc)) {
                leftHits_.clear();
                activeHits_ = &leftHits_;
                PaintFinleyCommandCenter(hdc, leftRc, snap, animSeconds, isEn, dpi, fonts, assets);
            }
            if (overlapsDirty(rightRc)) {
                rightHits_.clear();
                pins_.clear();
                activeHits_ = &rightHits_;
                PaintWorldMap(hdc, rightRc, snap, animSeconds, isEn, dpi, fonts, assets);
            }
        }
        if (overlapsDirty(stripRc)) {
            stripHits_.clear();
            activeHits_ = &stripHits_;
            PaintWorldControlStrip(hdc, stripRc, snap, isEn, dpi, fonts, assets);
        }
        activeHits_ = nullptr;
    }

private:
    void SetOffersScroll(int y) noexcept {
        offersScrollY_ = std::clamp(y, 0, offersMaxScroll_);
        targetOffersScrollY_ = offersScrollY_;
        offersScrollYf_ = static_cast<float>(offersScrollY_);
    }

    int OffersThumbOffset() const noexcept {
        return offersMaxScroll_ > 0 ? MulDiv(offersScrollY_, offersThumbTravel_, offersMaxScroll_) : 0;
    }

    bool DragOffersTo(int y) noexcept {
        if (offersThumbTravel_ <= 0) return false;
        const int prev = offersScrollY_;
        SetOffersScroll(dragStartOffersY_ + MulDiv(y - dragStartY_, offersMaxScroll_, offersThumbTravel_));
        return prev != offersScrollY_;
    }

    struct HitId {
        HitRect::Kind kind = HitRect::None;
        int32_t id = 0;
        bool operator==(const HitId& o) const noexcept { return kind == o.kind && id == o.id; }
        bool operator!=(const HitId& o) const noexcept { return !(*this == o); }
    };

    HitId FindHit(int mx, int my) const noexcept {
        for (const auto* list : { &leftHits_, &rightHits_, &stripHits_ }) {
            for (const auto& h : *list) {
                if (PtInRect(&h.rc, { mx, my })) return { h.kind, h.id };
            }
        }
        return {};
    }

    bool IsHitHovered(HitRect::Kind kind, int32_t id = 0) const noexcept {
        return hoveredHit_.kind == kind && hoveredHit_.id == id;
    }

    void AddHit(HitRect::Kind kind, const RECT& rc, int32_t id = 0) {
        if (activeHits_) {
            activeHits_->push_back({ kind, rc, id });
        }
    }

    static constexpr float kTwoPi = 6.28318530718f;

    void GetMapViewDims(float& viewW, float& viewH) const noexcept {
        viewW = std::max(1.0f, static_cast<float>(mapCanvasRc_.right - mapCanvasRc_.left));
        viewH = std::max(1.0f, static_cast<float>(mapCanvasRc_.bottom - mapCanvasRc_.top));
    }

    float ComputeBaseMapSize(float viewW, float viewH) const noexcept {
        if (trench_) return std::max(1.f, std::min(viewW, viewH));
        return std::max(std::max(1.0f, viewW), std::max(1.0f, viewH));
    }

    bool IsMapCameraMotionActive() const noexcept {
        return std::fabs(targetZoom_ - mapZoom_) > 0.001f ||
               std::fabs(targetPanX_ - mapPanX_) > 0.0004f ||
               std::fabs(targetPanY_ - mapPanY_) > 0.0004f;
    }

    bool IsHeroPoseMoving() const noexcept {
        if (!heroPoseValid_) return false;
        const float posDist = std::hypot(heroTargetX_ - heroSmoothX_, heroTargetZ_ - heroSmoothZ_);
        const float yawDiff = heroHasYaw_ ? std::fabs(std::remainder(heroTargetYaw_ - heroSmoothYaw_, kTwoPi)) : 0.0f;
        return posDist > 0.02f || yawDiff > 0.005f;
    }

    bool ComputeFollowTarget(float& outPanX, float& outPanY, float zoom) const noexcept {
        if (!followHero_ || !heroPoseValid_ || draggingMap_) return false;
        float hu = 0.0f, hv = 0.0f;
        nrfw::ProjectActiveMap(trench_, heroSmoothX_, heroSmoothZ_, hu, hv);
        if (!nrfw::IsMapUvOnSurface(hu, hv)) return false;

        float viewW = 1.0f, viewH = 1.0f;
        GetMapViewDims(viewW, viewH);
        const float minDim = std::min(viewW, viewH);
        const float imgSz = ComputeBaseMapSize(viewW, viewH) * std::max(1.0f, zoom);

        float leadU = 0.0f, leadV = 0.0f;
        if (heroHasYaw_) {
            const float leadUv = 0.09f * minDim / imgSz;
            leadU = std::sin(heroSmoothYaw_) * leadUv;
            leadV = -std::cos(heroSmoothYaw_) * leadUv;
        }
        outPanX = 0.5f - (hu + leadU);
        outPanY = 0.5f - (hv + leadV);
        ClampPanForZoom(outPanX, outPanY, zoom);
        return true;
    }

    bool IsFollowCameraPending() const noexcept {
        if (!followHero_ || !heroPoseValid_ || draggingMap_) return false;
        float desiredX = targetPanX_;
        float desiredY = targetPanY_;
        if (!ComputeFollowTarget(desiredX, desiredY, targetZoom_)) return false;
        if (followAutoZoomPending_ || followSnapNext_) return true;
        float viewW = 1.0f, viewH = 1.0f;
        GetMapViewDims(viewW, viewH);
        const float minDim = std::min(viewW, viewH);
        const float imgSz = ComputeBaseMapSize(viewW, viewH) * std::max(1.0f, targetZoom_);
        const float deadzone = 0.045f * minDim / imgSz;
        return std::hypot(desiredX - targetPanX_, desiredY - targetPanY_) > deadzone;
    }

    void ClampPanForZoom(float& panX, float& panY, float zoom) const noexcept {
        float viewW = 1.0f, viewH = 1.0f;
        GetMapViewDims(viewW, viewH);
        const float imgSz = ComputeBaseMapSize(viewW, viewH) * std::max(1.0f, zoom);
        const float maxPanX = std::max(0.0f, (imgSz - viewW) * 0.5f / imgSz);
        const float maxPanY = std::max(0.0f, (imgSz - viewH) * 0.5f / imgSz);
        panX = std::clamp(panX, -maxPanX, maxPanX);
        panY = std::clamp(panY, -maxPanY, maxPanY);
    }

    void ClampMapPan() noexcept {
        ClampPanForZoom(mapPanX_, mapPanY_, mapZoom_);
    }

    static void DrawPlayerArrow(HDC hdc, AssetLoader& assets, int cx, int cy, int half, float yaw) noexcept {
        const float c = std::cos(yaw), s = std::sin(yaw);
        const XFORM rot{ c, s, -s, c, static_cast<float>(cx), static_cast<float>(cy) };
        const int saved = SaveDC(hdc);
        const bool drawn = saved && SetGraphicsMode(hdc, GM_ADVANCED) && SetWorldTransform(hdc, &rot) &&
            assets.DrawSprite(hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::MapPlayerArrow),
                              { -half, -half, half, half }, 255, true, true);
        if (saved) RestoreDC(hdc, saved);
        if (drawn) return;

        auto pt = [&](float x, float y) -> POINT {
            return { cx + std::lround(half * (x * c - y * s)), cy + std::lround(half * (x * s + y * c)) };
        };
        const POINT arrow[] = { pt(0.0f, -1.0f), pt(0.72f, 0.72f), pt(0.0f, 0.34f), pt(-0.72f, 0.72f) };
        const HGDIOBJ brush = SelectObject(hdc, GetStockObject(DC_BRUSH));
        const HGDIOBJ pen = SelectObject(hdc, GetStockObject(BLACK_PEN));
        const COLORREF color = SetDCBrushColor(hdc, RGB(248, 216, 78));
        Polygon(hdc, arrow, 4);
        SetDCBrushColor(hdc, color);
        SelectObject(hdc, pen);
        SelectObject(hdc, brush);
    }

    float ComputeTimeSliderValue(int mx) const noexcept {
        const int w = std::max(1, static_cast<int>(timeSliderRc_.right - timeSliderRc_.left));
        return std::clamp(static_cast<float>(mx - timeSliderRc_.left) / static_cast<float>(w), 0.0f, 1.0f);
    }

    float MapBaseSize() const noexcept {
        const auto side = std::min(mapCanvasRc_.right - mapCanvasRc_.left, mapCanvasRc_.bottom - mapCanvasRc_.top);
        return std::max(1.f, static_cast<float>(side) * 1.18f);
    }

    // StretchBlt takes integer edges. Use the same rounded rectangle for pins and hit tests.
    RECT MapImageRect() const noexcept {
        float viewW = 1.0f, viewH = 1.0f;
        GetMapViewDims(viewW, viewH);
        const float imgSz = ComputeBaseMapSize(viewW, viewH) * std::max(1.0f, mapZoom_);
        const float cx = static_cast<float>(mapCanvasRc_.left + mapCanvasRc_.right) * 0.5f;
        const float cy = static_cast<float>(mapCanvasRc_.top + mapCanvasRc_.bottom) * 0.5f;
        return {
            static_cast<LONG>(std::floor(cx + (mapPanX_ - 0.5f) * imgSz)),
            static_cast<LONG>(std::floor(cy + (mapPanY_ - 0.5f) * imgSz)),
            static_cast<LONG>(std::ceil(cx + (mapPanX_ + 0.5f) * imgSz)),
            static_cast<LONG>(std::ceil(cy + (mapPanY_ + 0.5f) * imgSz)),
        };
    }

    void WorldToMapScreen(float wx, float wz, int& outX, int& outY) const noexcept {
        float u = 0.0f, v = 0.0f;
        nrfw::ProjectActiveMap(trench_, wx, wz, u, v);
        const RECT dst = MapImageRect();
        outX = std::lround(dst.left + u * (dst.right - dst.left));
        outY = std::lround(dst.top + v * (dst.bottom - dst.top));
    }

    static int MeasureTextWidth(HDC hdc, const wchar_t* txt, HFONT font) noexcept {
        RECT r = { 0, 0, 0, 0 };
        HGDIOBJ old = SelectObject(hdc, font);
        DrawTextW(hdc, txt, -1, &r, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(hdc, old);
        return std::max(0, static_cast<int>(r.right - r.left));
    }

    static std::wstring FormatCountdown(int32_t sec) {
        if (sec < 0) return L"--:--:--";
        const int32_t h = sec / 3600;
        const int32_t m = (sec % 3600) / 60;
        const int32_t s = sec % 60;
        wchar_t buf[32]{};
        std::swprintf(buf, 32, L"%02d:%02d:%02d", h, m, s);
        return buf;
    }

    void PaintFinleyCommandCenter(HDC hdc, const RECT& rc,
                                  const nrfw::LiveSnapshot& snap,
                                  double animSeconds, bool isEn, UINT dpi,
                                  const theme::FontSet& fonts,
                                  AssetLoader& assets) {
        using namespace theme;
        auto S = [dpi](int px) { return Scale(px, dpi); };

        DrawRoundRect(hdc, rc, S(10), kBgCard, CLR_INVALID, 0);
        if (assets.IsLoaded()) {
            assets.DrawSpriteRoundedCover(
                hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::CanvasWashUmber), rc, S(10), 26, true);
        }

        const int padX = S(14);
        const int inL = rc.left + padX;
        const int inR = rc.right - padX;
        const int inW = inR - inL;

        // Top hero header
        RECT hdrTitle = { inL, rc.top + S(9), inR - S(96), rc.top + S(28) };
        DrawTextStyled(hdc, isEn ? L"FINLEY COMMAND CENTER" : L"芬利 · 神秘商人指挥中心",
                       hdrTitle, fonts.section, kTextSection, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        // Live state pill
        const wchar_t* stLabel = isEn ? L"UNKNOWN" : L"状态未知";
        COLORREF stBg = kBgCardElevated;
        COLORREF stFg = kTextMutedLift;
        if (!snap.inWorld) {
            stLabel = isEn ? L"OFFLINE" : L"未进世界";
        } else if (snap.finley.state == nrfw::FinleyState::ActiveAtSpot) {
            stLabel = isEn ? L"ACTIVE" : L"现身轮换";
            stBg = RGB(0x19, 0x29, 0x1E);
            stFg = kAccentSage;
        } else if (snap.finley.state == nrfw::FinleyState::Trapped) {
            stLabel = isEn ? L"TRAPPED" : L"被困牢笼";
            stBg = RGB(0x2D, 0x23, 0x14);
            stFg = kAccentAmber;
        } else if (snap.finley.state == nrfw::FinleyState::Absent) {
            stLabel = isEn ? L"ABSENT" : L"暂未刷新";
            stBg = kBgCardElevated;
            stFg = kTextSecondary;
        }
        RECT stRc = { inR - S(86), rc.top + S(9), inR, rc.top + S(28) };
        DrawPillBadge(hdc, stRc, stLabel, fonts.smallBold, stBg, stFg);

        // Portrait + Animated Circular Countdown Ring
        const int heroTop = rc.top + S(35);
        const int ringSize = S(96);
        const int pCx = inL + ringSize / 2;
        const int pCy = heroTop + ringSize / 2;

        // Subtle warm glow behind portrait
        DrawAlphaGlowDisc(hdc, pCx, pCy, static_cast<float>(S(52)),
                          snap.finley.state == nrfw::FinleyState::ActiveAtSpot ? kAccentGold : RGB(0x4A, 0x42, 0x38),
                          snap.finley.state == nrfw::FinleyState::ActiveAtSpot ? 52 : 24);

        // Countdown arc progress (24h window to 07:00 realm reset)
        const int32_t remSec = snap.finley.dailyResetSecondsRemaining;
        const float dayFrac = (remSec >= 0) ? std::clamp(static_cast<float>(remSec) / 86400.0f, 0.0f, 1.0f) : 0.0f;
        const COLORREF arcCol = (remSec >= 0 && remSec < 60) ? kTextAlert : kAccentGold;
        DrawProgressRing(hdc, pCx, pCy, static_cast<float>(S(44)), static_cast<float>(S(3)),
                         dayFrac, RGB(0x2B, 0x25, 0x1D), arcCol, 190);

        if (assets.IsLoaded()) {
            // Circular clip for portrait
            const int pR = S(38);
            HRGN clip = CreateEllipticRgn(pCx - pR, pCy - pR, pCx + pR + 1, pCy + pR + 1);
            int saved = SaveDC(hdc);
            if (clip) SelectClipRgn(hdc, clip);
            FillSolidRect(hdc, { pCx - pR, pCy - pR, pCx + pR, pCy + pR }, RGB(0x16, 0x14, 0x12));
            assets.DrawSprite(hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::FinleyPortrait),
                              { pCx - pR - S(2), pCy - pR, pCx + pR + S(2), pCy + pR + S(4) }, 255, true, true);
            RestoreDC(hdc, saved);
            if (clip) DeleteObject(clip);

            // Ornamental gold frame
            const int ornSz = S(112);
            assets.DrawSprite(hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::DanosImageOrnament),
                              { pCx - ornSz / 2, pCy - ornSz / 2, pCx + ornSz / 2, pCy + ornSz / 2 }, 195, true, true);
        } else {
            DrawCircle(hdc, pCx, pCy, S(36), kBgCardElevated, kAccentGold);
        }

        // Info right of portrait
        size_t spotCount = 0;
        const auto* spots = nrfw::GetFinleySpots(&spotCount);
        const int32_t displaySpotIdx = (inspectedSpot_ >= 0 && inspectedSpot_ < 7)
            ? inspectedSpot_
            : snap.finley.LocationIndex();
        const auto* curSpot = (spots && displaySpotIdx >= 0 && static_cast<size_t>(displaySpotIdx) < spotCount)
            ? &spots[static_cast<size_t>(displaySpotIdx)]
            : nullptr;

        const int tx = inL + ringSize + S(12);
        std::wstring spotTitle = isEn ? L"Finley" : L"芬利";
        std::wstring spotRegion;
        std::wstring spotTip = isEn ? snap.finley.statusNoteEn : snap.finley.statusNoteZh;
        if (curSpot) {
            spotTitle = isEn ? curSpot->nameEn : curSpot->nameZh;
            spotRegion = isEn ? curSpot->regionEn : curSpot->regionZh;
            spotTip = isEn ? curSpot->landmarkTipEn : curSpot->landmarkTipZh;
        }
        const bool isLiveHere = curSpot && snap.finley.LocationIndex() == displaySpotIdx;

        std::wstring titleLine = spotTitle;
        if (isLiveHere) titleLine += isEn ? L"  ★" : L"  ★当前";
        DrawTextStyled(hdc, titleLine.c_str(), { tx, heroTop + S(2), inR, heroTop + S(24) },
                       fonts.bodyBold, isLiveHere ? kAccentGold : kTextPrimary,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        DrawTextStyled(hdc, spotRegion.c_str(), { tx, heroTop + S(23), inR, heroTop + S(39) },
                       fonts.small, kTextMutedLift, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        // Countdown readout
        int cdX = tx;
        if (assets.IsLoaded()) {
            assets.DrawSprite(hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::TimeClockGlyph),
                              { cdX, heroTop + S(42), cdX + S(14), heroTop + S(56) }, 220, true, true);
            cdX += S(18);
        }
        std::wstring cdStr = FormatCountdown(remSec) + (isEn ? L"  07:00" : L"  次日补货");
        DrawTextStyled(hdc, cdStr.c_str(), { cdX, heroTop + S(40), inR, heroTop + S(58) },
                       fonts.monoBold, (remSec >= 0 && remSec < 60) ? kTextAlert : kAccentGold,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        // Compass distance from Hero
        int yCursor = heroTop + S(58);
        if (snap.heroPosValid && curSpot) {
            const float dx = curSpot->x - snap.heroPosX;
            const float dz = curSpot->z - snap.heroPosZ;
            const float dy = curSpot->y - snap.heroPosY;
            const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
            const bool heroInTrench = nrfw::InBlackTrench(snap.heroPosX, snap.heroPosZ);
            float heroSurfU = 0.0f, heroSurfV = 0.0f;
            nrfw::ProjectWorldToMapUv(snap.heroPosX, snap.heroPosZ, heroSurfU, heroSurfV);
            const bool heroOnSurface = !heroInTrench && nrfw::IsMapUvOnSurface(heroSurfU, heroSurfV);
            const bool spotInTrench = nrfw::InBlackTrench(curSpot->x, curSpot->z);
            const bool spotOnSurface = !curSpot->isUnderground && !curSpot->isInterior;
            const bool sameScene = (heroInTrench && spotInTrench) || (heroOnSurface && spotOnSurface);
            wchar_t distBuf[96]{};
            if (!sameScene) {
                std::swprintf(distBuf, 96, L"%ls", isEn ? L"Underground / Interior" : L"地下 / 室内场景");
            } else {
                std::swprintf(distBuf, 96, L"%.0fm  %ls",
                              static_cast<double>(dist), i18n::CompassDirection(dx, dz, isEn));
            }
            DrawTextStyled(hdc, distBuf, { tx, yCursor, inR, yCursor + S(16) },
                           fonts.mono, kTextPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            yCursor += S(17);
        }
        // 2-line wrapped landmark tip (zero truncation!)
        if (!spotTip.empty()) {
            DrawTextStyled(hdc, spotTip.c_str(), { tx, yCursor, inR, yCursor + S(32) },
                           fonts.small, kTextMutedLift, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_END_ELLIPSIS);
        }

        // Delight #1: Nearest Fast-Travel Whisper Route Travel Pill (safe on negative IDs)
        int afterHeroY = heroTop + ringSize + S(12);
        if (curSpot) {
            const auto nearest = nrfw::ResolveNearestFastTravelWhisper(curSpot, snap);
            constexpr COLORREF kWhisperFtYellow = RGB(0xF6, 0xDF, 0x1E);
            if (nearest.whisper) {
                const auto* nw = nearest.whisper;
                wchar_t routeBuf[160]{};
                const bool sameSurface = !curSpot->isUnderground && !curSpot->isInterior &&
                                         !nw->isUnderground && !nw->isInterior;
                const bool sameUnderground = curSpot->isUnderground && curSpot->isInterior &&
                                             nw->isUnderground && nw->isInterior;
                if (sameSurface || sameUnderground) {
                    const float wdx = curSpot->x - nw->x;
                    const float wdz = curSpot->z - nw->z;
                    const float wDist = nearest.distance > 0.0f ? nearest.distance : std::hypot(wdx, wdz);
                    if (nearest.fastTravelVerified) {
                        std::swprintf(routeBuf, 160,
                                      isEn ? L"Nearest Fast-Travel: %ls · %.0fm %ls" : L"最近可快传低语：%ls · %.0fm %ls",
                                      isEn ? nw->nameEn : nw->nameZh,
                                      static_cast<double>(wDist),
                                      i18n::CompassDirection(wdx, wdz, isEn));
                    } else {
                        std::swprintf(routeBuf, 160,
                                      isEn ? L"Nearest Whisper: %ls · %.0fm %ls" : L"最近低语：%ls · %.0fm %ls",
                                      isEn ? nw->nameEn : nw->nameZh,
                                      static_cast<double>(wDist),
                                      i18n::CompassDirection(wdx, wdz, isEn));
                    }
                } else {
                    if (nearest.fastTravelVerified) {
                        std::swprintf(routeBuf, 160,
                                      isEn ? L"Nearest Fast-Travel: %ls" : L"最近可快传低语：%ls",
                                      isEn ? nw->nameEn : nw->nameZh);
                    } else {
                        std::swprintf(routeBuf, 160,
                                      isEn ? L"Nearest Whisper: %ls" : L"最近低语：%ls",
                                      isEn ? nw->nameEn : nw->nameZh);
                    }
                }
                RECT rtRc = { inL, afterHeroY, inR, afterHeroY + S(22) };
                const COLORREF pillBg = nearest.fastTravelVerified ? RGB(0x28, 0x23, 0x10) : RGB(0x1E, 0x1D, 0x1A);
                const COLORREF pillBd = nearest.fastTravelVerified ? RGB(0x88, 0x76, 0x1C) : RGB(0x4C, 0x46, 0x3C);
                const COLORREF pillFg = nearest.fastTravelVerified ? kWhisperFtYellow : kTextSecondary;
                DrawRoundRect(hdc, rtRc, S(5), pillBg, pillBd, 1);
                int textL = rtRc.left + S(8);
                if (assets.IsLoaded()) {
                    const int icSz = S(14);
                    const int icY = (rtRc.top + rtRc.bottom - icSz) / 2;
                    assets.DrawSpriteTinted(hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::IconWhisperSwirl),
                                            { rtRc.left + S(6), icY, rtRc.left + S(6) + icSz, icY + icSz },
                                            nearest.fastTravelVerified ? kWhisperFtYellow : RGB(0xD8, 0xD2, 0xC6),
                                            245, true, true);
                    textL = rtRc.left + S(6) + icSz + S(6);
                }
                DrawTextStyled(hdc, routeBuf, { textL, rtRc.top, rtRc.right - S(6), rtRc.bottom },
                               fonts.small, pillFg, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                afterHeroY += S(28);
            } else if (nearest.noneFastTravelUnlocked) {
                RECT rtRc = { inL, afterHeroY, inR, afterHeroY + S(22) };
                DrawRoundRect(hdc, rtRc, S(5), RGB(0x20, 0x1C, 0x19), RGB(0x4C, 0x40, 0x36), 1);
                DrawTextStyled(hdc,
                               isEn ? L"No fast-travel Whisper unlocked" : L"暂无已解锁快速传送的低语",
                               { rtRc.left + S(8), rtRc.top, rtRc.right - S(6), rtRc.bottom },
                               fonts.small, kTextMutedLift, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                afterHeroY += S(28);
            }
        }

        // 7-Spot compact inspection chip row
        const int spotsY = afterHeroY;
        const int spotChipH = S(22);
        const int chipGap = S(4);
        const int chipW = (inW - 6 * chipGap) / 7;
        for (int i = 0; i < 7; ++i) {
            RECT cRc = { inL + i * (chipW + chipGap), spotsY, inL + i * (chipW + chipGap) + chipW, spotsY + spotChipH };
            const bool isSelected = (displaySpotIdx == i);
            const bool isActive = (snap.finley.state == nrfw::FinleyState::ActiveAtSpot && snap.finley.activeSpotIndex == i);
            const bool isHov = IsHitHovered(HitRect::SpotChip, i);
            COLORREF bg = isActive ? RGB(0x2F, 0x26, 0x16) : (isSelected ? kBgRowSelected : (isHov ? kBtnHover : kBgInput));
            COLORREF bd = isActive ? kAccentGold : (isSelected ? kBorderGold : (isHov ? kBorderHover : CLR_INVALID));
            COLORREF fg = isActive ? kAccentGold : (isSelected ? kTextPrimary : kTextMutedLift);
            wchar_t lbl[16]{};
            std::swprintf(lbl, 16, isActive ? L"★%d" : L"#%d", i + 1);
            DrawPillBadge(hdc, cRc, lbl, fonts.smallBold, bg, fg, bd, S(5));
            AddHit(HitRect::SpotChip, cRc, i);
        }

        // Action CTAs (Restock Brass Primary + honest DEFER pills for Relocate/Teleport)
        const int ctaY = spotsY + spotChipH + S(8);
        const int ctaH = S(30);
        const bool canRestock = snap.realmWriteAllowed && (snap.vendorsCanRestock || snap.finley.canRestock);
        RECT restockRc = { inL, ctaY, inR, ctaY + ctaH };
        DrawBurnishedBrassButton(hdc, restockRc, S(6), IsHitHovered(HitRect::BtnRestock), false, !canRestock);
        DrawTextStyled(hdc,
                       canRestock
                           ? (isEn ? L"Restock Finley & All Vendors" : L"立即补货 · 芬利与全部商人")
                           : snap.inWorld && !snap.realmWriteAllowed ? (isEn ? L"Restock · Solo only" : L"商人补货 · 仅限单人王国")
                           : (isEn ? L"Restock (Enter World / Sim Ready)" : L"补货（进入世界且原生桥就绪后可用）"),
                       restockRc, fonts.smallBold, canRestock ? kTextDark : kTextMuted,
                       DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        if (canRestock) AddHit(HitRect::BtnRestock, restockRc);

        const int defY = ctaY + ctaH + S(5);
        const int defH = S(22);
        const int halfW = (inW - S(6)) / 2;
        RECT relRc = { inL, defY, inL + halfW, defY + defH };
        RECT tpRc  = { inL + halfW + S(6), defY, inR, defY + defH };
        DrawPillBadge(hdc, relRc,
                      isEn ? L"Relocate · DEFER (RO)" : L"强行换位 · 只读保护",
                      fonts.small, kBgInput, kTextMutedLift, IsHitHovered(HitRect::BtnRelocateInfo) ? kBorderHover : CLR_INVALID, S(5));
        DrawPillBadge(hdc, tpRc,
                      isEn ? L"Direct Warp · DEFER" : L"跨区直传 · 安全禁用",
                      fonts.small, kBgInput, kTextMutedLift, IsHitHovered(HitRect::BtnTeleportInfo) ? kBorderHover : CLR_INVALID, S(5));
        AddHit(HitRect::BtnRelocateInfo, relRc);
        AddHit(HitRect::BtnTeleportInfo, tpRc);

        // Barter Offers Shelf header & filter pills
        const int shelfHdrY = defY + defH + S(10);
        DrawHLine(hdc, inL, inR, shelfHdrY - S(4), RGB(0x28, 0x23, 0x1D));
        DrawTextStyled(hdc, isEn ? L"Barter Offers (Catalog)" : L"易物库存 · 以物换物",
                       { inL, shelfHdrY, inL + S(150), shelfHdrY + S(20) },
                       fonts.smallBold, kTextSection, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        const wchar_t* fLbls[3] = {
            isEn ? L"All" : L"全部",
            isEn ? L"Fixed" : L"固定",
            isEn ? L"Rot" : L"轮换"
        };
        int fx = inR;
        for (int i = 2; i >= 0; --i) {
            const int fw = S(42);
            RECT fRc = { fx - fw, shelfHdrY + S(1), fx, shelfHdrY + S(20) };
            const bool active = (offerFilter_ == i);
            DrawPillBadge(hdc, fRc, fLbls[i], fonts.smallBold,
                          active ? kAccentGoldDim : kBgInput,
                          active ? kAccentGold : kTextMutedLift,
                          active ? kBorderGold : CLR_INVALID, S(4));
            AddHit(HitRect::OfferFilter, fRc, i);
            fx -= fw + S(4);
        }

        // Scrollable offers list
        offersListRc_ = { inL, shelfHdrY + S(24), inR, rc.bottom - S(10) };
        DrawRoundRect(hdc, offersListRc_, S(6), kBgInput, CLR_INVALID, 0);

        size_t catOfferCount = 0;
        const auto* catOffers = nrfw::GetFinleyOffers(&catOfferCount);
        std::vector<size_t> visible;
        visible.reserve(catOfferCount);
        for (size_t i = 0; i < catOfferCount; ++i) {
            if (offerFilter_ == 1 && !catOffers[i].isFixed) continue;
            if (offerFilter_ == 2 && catOffers[i].isFixed) continue;
            visible.push_back(i);
        }

        const int itemH = S(42);
        const int itemGap = S(4);
        const int listInnerH = std::max(0, static_cast<int>(offersListRc_.bottom - offersListRc_.top - S(8)));
        const int totalContentH = static_cast<int>(visible.size()) * (itemH + itemGap);
        offersMaxScroll_ = std::max(0, totalContentH - listInnerH);
        offersScrollY_ = std::clamp(offersScrollY_, 0, offersMaxScroll_);
        targetOffersScrollY_ = std::clamp(targetOffersScrollY_, 0, offersMaxScroll_);
        offersScrollYf_ = std::clamp(offersScrollYf_, 0.0f, static_cast<float>(offersMaxScroll_));

        int saved = SaveDC(hdc);
        IntersectClipRect(hdc, offersListRc_.left + S(3), offersListRc_.top + S(3),
                          offersListRc_.right - S(3), offersListRc_.bottom - S(3));

        int iy = offersListRc_.top + S(4) - offersScrollY_;
        for (size_t idx : visible) {
            const auto& o = catOffers[idx];
            if (iy + itemH >= offersListRc_.top && iy <= offersListRc_.bottom) {
                RECT rowRc = { offersListRc_.left + S(4), iy, offersListRc_.right - S(8), iy + itemH };
                DrawRoundRect(hdc, rowRc, S(6), o.isFixed ? kBgCard : RGB(0x1E, 0x1A, 0x15), CLR_INVALID, 0);

                // Reward icon
                RECT icRc = { rowRc.left + S(4), rowRc.top + S(4), rowRc.left + S(38), rowRc.bottom - S(4) };
                if (assets.IsLoaded()) {
                    assets.DrawSprite(hdc, nrfw::GetUiSpriteAssetIndex(o.isFixed ? nrfw::UiSprite::SlotBgNormal : nrfw::UiSprite::SlotBgUnique),
                                      icRc, 210, false, true);
                    int32_t itemIcon = nrfw::FindItemIconAssetIndex(o.rewardItemGuid);
                    if (itemIcon >= 0) {
                        assets.DrawSprite(hdc, static_cast<uint32_t>(itemIcon),
                                          { icRc.left + S(3), icRc.top + S(3), icRc.right - S(3), icRc.bottom - S(3) },
                                          255, true, false);
                    }
                }

                const wchar_t* rewName = isEn ? o.rewardItemNameEn : o.rewardItemNameZh;
                const wchar_t* costName = isEn ? o.costItemNameEn : o.costItemNameZh;
                wchar_t topTxt[160]{};
                std::swprintf(topTxt, 160, L"%ls ×%d", rewName ? rewName : L"?", o.rewardCount);
                wchar_t botTxt[160]{};
                std::swprintf(botTxt, 160, isEn ? L"Cost: %ls ×%d" : L"交换: %ls ×%d",
                              costName ? costName : L"?", o.costCount);

                RECT tagRc = { rowRc.right - S(40), rowRc.top + S(6), rowRc.right - S(5), rowRc.top + S(21) };
                DrawPillBadge(hdc, tagRc,
                              o.isFixed ? (isEn ? L"FIX" : L"固定") : (isEn ? L"ROT" : L"轮换"),
                              fonts.small,
                              o.isFixed ? RGB(0x23, 0x20, 0x1B) : kAccentGoldDim,
                              o.isFixed ? kTextMutedLift : kAccentGold,
                              CLR_INVALID, S(4));

                DrawTextStyled(hdc, topTxt, { icRc.right + S(7), rowRc.top + S(3), tagRc.left - S(4), rowRc.top + S(22) },
                               fonts.smallBold, o.isFixed ? kTextPrimary : kAccentGoldHover,
                               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                DrawTextStyled(hdc, botTxt, { icRc.right + S(7), rowRc.top + S(20), rowRc.right - S(6), rowRc.bottom - S(3) },
                               fonts.small, kTextMutedLift, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }
            iy += itemH + itemGap;
        }
        RestoreDC(hdc, saved);

        // Use the full gutter for hit testing while keeping the painted thumb slim.
        offersThumbTravel_ = 0;
        if (offersMaxScroll_ > 0 && listInnerH > S(20)) {
            const int minThumbH = std::max(S(16), listInnerH * 12 / 100);
            const int thumbH = std::clamp(MulDiv(listInnerH, listInnerH, totalContentH),
                                         minThumbH, listInnerH - 1);
            offersThumbTravel_ = listInnerH - thumbH;
            const int trackTop = offersListRc_.top + S(4);
            AddHit(HitRect::OffersScrollbar, { offersListRc_.right - S(8), trackTop,
                                               offersListRc_.right, trackTop + listInnerH });
            const int thumbY = trackTop + OffersThumbOffset();
            RECT sbRc = { offersListRc_.right - S(5), thumbY, offersListRc_.right - S(2), thumbY + thumbH };
            const COLORREF color = draggingOffers_ ? kAccentGold :
                IsHitHovered(HitRect::OffersScrollbar) ? kTextMutedLift : RGB(0x4E, 0x45, 0x38);
            DrawRoundRect(hdc, sbRc, S(2), color, CLR_INVALID, 0);
        }
        (void)animSeconds;
    }

    void PaintWorldMap(HDC hdc, const RECT& rc,
                       const nrfw::LiveSnapshot& snap,
                       double animSeconds, bool isEn, UINT dpi,
                       const theme::FontSet& fonts,
                       AssetLoader& assets) {
        using namespace theme;
        auto S = [dpi](int px) { return Scale(px, dpi); };

        DrawRoundRect(hdc, rc, S(10), kBgCard, CLR_INVALID, 0);

        const int padX = S(12);
        const int hdrH = S(32);
        const int insetH = trench_ ? 0 : S(56);
        mapCanvasRc_ = { rc.left + S(6), rc.top + hdrH, rc.right - S(6), rc.bottom - insetH - S(6) };
        ClampPanForZoom(targetPanX_, targetPanY_, targetZoom_);
        ClampMapPan();

        // Zoom & layer controls (right-aligned)
        int rx = rc.right - padX;
        auto drawMiniBtn = [&](HitRect::Kind k, const wchar_t* lbl, int w, bool isLayer, bool active, COLORREF dotCol = 0) {
            RECT bRc = { rx - w, rc.top + S(6), rx, rc.top + hdrH - S(4) };
            const bool hov = IsHitHovered(k);
            COLORREF bg = active ? (isLayer ? RGB(0x28, 0x22, 0x16) : kAccentGoldDim)
                                 : (hov ? kBtnHover : kBgInput);
            COLORREF bd = active ? kAccentGold : (hov ? kBorderHover : RGB(0x2A, 0x25, 0x1F));
            COLORREF fg = active ? kAccentGoldHover : (hov ? kTextPrimary : kTextMuted);
            DrawRoundRect(hdc, bRc, S(5), bg, bd, 1);
            if (isLayer) {
                DrawCircle(hdc, bRc.left + S(9), (bRc.top + bRc.bottom) / 2, S(3),
                           active ? dotCol : RGB(0x46, 0x40, 0x38));
                DrawTextStyled(hdc, lbl, { bRc.left + S(15), bRc.top, bRc.right - S(3), bRc.bottom },
                               fonts.smallBold, fg, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            } else {
                DrawTextStyled(hdc, lbl, bRc, fonts.smallBold, fg, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
            AddHit(k, bRc);
            if (k == HitRect::MapToggleTrench) trenchBtnRc_ = bRc;
            rx -= w + S(4);
        };
        drawMiniBtn(HitRect::MapZoomReset, isEn ? L"⟲" : L"重置", S(36), false, false);
        drawMiniBtn(HitRect::MapZoomOut,   L"−", S(24), false, false);
        drawMiniBtn(HitRect::MapZoomIn,    L"+", S(24), false, false);
        drawMiniBtn(HitRect::MapFollow,    isEn ? L"Follow" : L"跟随", isEn ? S(56) : S(46), true, followHero_, kAccentGold);

        rx -= S(6);
        drawMiniBtn(HitRect::LayerPlague,   isEn ? L"Plague"   : L"瘟疫", isEn ? S(64) : S(50), true, showPlague_,   kAccentPlague);
        drawMiniBtn(HitRect::LayerFinley,   isEn ? L"Finley"   : L"芬利", isEn ? S(62) : S(50), true, showFinley_,   kAccentGold);
        drawMiniBtn(HitRect::LayerWhispers, isEn ? L"Whispers" : L"低语", isEn ? S(76) : S(50), true, showWhispers_, RGB(0xF6, 0xDF, 0x1E));
        drawMiniBtn(HitRect::MapToggleTrench, isEn ? L"Trench" : L"黑沟渠", isEn ? S(64) : S(58), true, trench_, kAccentCyan);

        // Map top toolbar title (clamped so it never overlaps buttons)
        DrawTextStyled(hdc, trench_ ? (isEn ? L"THE BLACK TRENCH" : L"黑沟渠 · 酒窖") : isEn ? L"ISOLA SACRA WORLD MAP" : L"圣地岛交互式世界地图",
                       { rc.left + padX, rc.top + S(6), std::max<LONG>(rc.left + padX, rx - S(6)), rc.top + hdrH },
                       fonts.section, kTextSection, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        // Clip map rendering cleanly inside mapCanvasRc_
        int saved = SaveDC(hdc);
        HRGN mapClip = CreateRoundRectRgn(mapCanvasRc_.left, mapCanvasRc_.top,
                                          mapCanvasRc_.right + 1, mapCanvasRc_.bottom + 1, S(8), S(8));
        if (mapClip) SelectClipRgn(hdc, mapClip);

        // Seamless dark-ocean obsidian backing (matches MapIsolaSacra outer ocean with zero hard seam!)
        FillSolidRect(hdc, mapCanvasRc_, RGB(0x02, 0x03, 0x03));

        const RECT dst = MapImageRect();
        const int dstL = dst.left, dstT = dst.top;
        const int dstW = dst.right - dstL, dstH = dst.bottom - dstT;

        if (assets.IsLoaded()) {
            const auto* mapSp = assets.GetSprite(nrfw::GetUiSpriteAssetIndex(trench_ ? nrfw::UiSprite::MapBlackTrench : nrfw::UiSprite::MapIsolaSacra), true);
            if (mapSp && mapSp->hBitmap && mapSp->width > 0 && mapSp->height > 0) {
                const int mapW = std::max(1, static_cast<int>(mapCanvasRc_.right - mapCanvasRc_.left));
                const int mapH = std::max(1, static_cast<int>(mapCanvasRc_.bottom - mapCanvasRc_.top));
                const int relL = dstL - mapCanvasRc_.left;
                const int relT = dstT - mapCanvasRc_.top;
                const bool interactiveMotion = draggingMap_ || IsMapCameraMotionActive();

                if (!interactiveMotion) {
                    // Static or settled view: cache crisp HALFTONE-scaled map canvas so pulsing beacons do 1 fast BitBlt!
                    const bool cacheHit = mapCacheDc_ && mapCacheBmp_ && mapCacheValid_ &&
                                          mapCacheTrench_ == trench_ &&
                                          mapCacheW_ == mapW && mapCacheH_ == mapH &&
                                          mapCacheRelL_ == relL && mapCacheRelT_ == relT &&
                                          mapCacheDstW_ == dstW && mapCacheDstH_ == dstH;
                    if (!cacheHit) {
                        if (!mapCacheDc_ || !mapCacheBmp_ || mapCacheW_ != mapW || mapCacheH_ != mapH) {
                            if (mapCacheDc_ && mapCacheOldBmp_) { SelectObject(mapCacheDc_, mapCacheOldBmp_); mapCacheOldBmp_ = nullptr; }
                            if (mapCacheBmp_) { DeleteObject(mapCacheBmp_); mapCacheBmp_ = nullptr; }
                            if (mapCacheDc_)  { DeleteDC(mapCacheDc_); mapCacheDc_ = nullptr; }
                            mapCacheDc_ = CreateCompatibleDC(hdc);
                            mapCacheBmp_ = mapCacheDc_ ? CreateCompatibleBitmap(hdc, mapW, mapH) : nullptr;
                            if (mapCacheDc_ && mapCacheBmp_) {
                                mapCacheOldBmp_ = SelectObject(mapCacheDc_, mapCacheBmp_);
                                mapCacheW_ = mapW;
                                mapCacheH_ = mapH;
                            } else {
                                mapCacheW_ = mapCacheH_ = 0;
                            }
                        }
                        if (!mapSrcDc_) mapSrcDc_ = CreateCompatibleDC(hdc);
                        if (mapCacheDc_ && mapCacheBmp_ && mapSrcDc_) {
                            FillSolidRect(mapCacheDc_, { 0, 0, mapW, mapH }, RGB(0x02, 0x03, 0x03));
                            HGDIOBJ old = SelectObject(mapSrcDc_, mapSp->hBitmap);
                            int oldMode = SetStretchBltMode(mapCacheDc_, HALFTONE);
                            SetBrushOrgEx(mapCacheDc_, 0, 0, nullptr);
                            StretchBlt(mapCacheDc_, relL, relT, dstW, dstH,
                                       mapSrcDc_, 0, 0, mapSp->width, mapSp->height, SRCCOPY);
                            SetStretchBltMode(mapCacheDc_, oldMode);
                            SelectObject(mapSrcDc_, old);
                            mapCacheRelL_ = relL;
                            mapCacheRelT_ = relT;
                            mapCacheDstW_ = dstW;
                            mapCacheDstH_ = dstH;
                            mapCacheTrench_ = trench_;
                            mapCacheValid_ = true;
                        }
                    }
                    if (mapCacheDc_ && mapCacheBmp_ && mapCacheValid_) {
                        BitBlt(hdc, mapCanvasRc_.left, mapCanvasRc_.top, mapW, mapH, mapCacheDc_, 0, 0, SRCCOPY);
                    }
                } else {
                    // Active drag or smooth zoom/pan: fast COLORONCOLOR StretchBlt via persistent DC (locks 144-360Hz!)
                    if (!mapSrcDc_) mapSrcDc_ = CreateCompatibleDC(hdc);
                    if (mapSrcDc_) {
                        HGDIOBJ old = SelectObject(mapSrcDc_, mapSp->hBitmap);
                        int oldMode = SetStretchBltMode(hdc, COLORONCOLOR);
                        StretchBlt(hdc, dstL, dstT, dstW, dstH,
                                   mapSrcDc_, 0, 0, mapSp->width, mapSp->height, SRCCOPY);
                        SetStretchBltMode(hdc, oldMode);
                        SelectObject(mapSrcDc_, old);
                    }
                    mapCacheValid_ = false;
                }
            }
        } else {
            DrawTextStyled(hdc,
                           trench_ ? (isEn ? L"MapBlackTrench loading..." : L"黑沟渠地图资源未加载")
                                   : (isEn ? L"MapIsolaSacra loading..." : L"圣地岛地图资源未加载"),
                           mapCanvasRc_, fonts.body, kTextMutedLift, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }

        // Plague outbreak bloom overlay (soft amethyst halo at Nameless Pass / Orban Glades)
        if (!trench_ && showPlague_ && snap.pestilence.active) {
            float px = 29.0f, pz = 139.0f;
            if (snap.pestilence.zoneEn == L"Nameless Pass") { px = 460.0f; pz = 300.0f; }
            else if (snap.pestilence.zoneEn == L"Lowland Meadows") { px = 215.0f; pz = 20.0f; }
            else if (snap.pestilence.zoneEn == L"Marin Woods") { px = 190.0f; pz = 310.0f; }
            int sx = 0, sy = 0;
            WorldToMapScreen(px, pz, sx, sy);
            const float pPulse = 0.5f + 0.5f * static_cast<float>(std::sin(animSeconds * 2.2));
            DrawAlphaGlowDisc(hdc, sx, sy, static_cast<float>(S(42) + pPulse * S(10)) * mapZoom_, kAccentPlague, 62);
            DrawAlphaRing(hdc, sx, sy, static_cast<float>(S(30) + pPulse * S(6)) * mapZoom_, 1.5f, kAccentPlague, 130);
            if (assets.IsLoaded()) {
                const int ps = S(18);
                assets.DrawSprite(hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::PlagueZoneIcon),
                                  { sx - ps / 2, sy - ps / 2, sx + ps / 2, sy + ps / 2 }, 225, true, true);
            }
        }

        // 23 surface Whispers (official CerimWhispersMapIcon swirl tinted 3-state: Yellow FT / White Activated / Grey Locked)
        constexpr COLORREF kWhisperFtYellow = RGB(0xF6, 0xDF, 0x1E);
        constexpr COLORREF kWhisperActWhite = RGB(0xFA, 0xF8, 0xF2);
        constexpr COLORREF kWhisperLockedGrey = RGB(0x78, 0x72, 0x6A);
        size_t wCount = 0;
        const auto* whispers = nrfw::GetWhispers(&wCount);
        std::vector<const nrfw::WhisperCatalogEntry*> undergroundWhispers;
        if (showWhispers_ && whispers) {
            for (size_t i = 0; i < wCount; ++i) {
                const auto& w = whispers[i];
                if (!nrfw::OnActiveMap(trench_, w)) {
                    if (!trench_) undergroundWhispers.push_back(&w);
                    continue;
                }
                bool unlocked = false;
                bool ftUnlocked = false;
                if (snap.whispers && i < snap.whispers->size()) {
                    unlocked = (*snap.whispers)[i].unlocked;
                    ftUnlocked = (*snap.whispers)[i].fastTravelUnlocked;
                }
                int sx = 0, sy = 0;
                WorldToMapScreen(w.x, w.z, sx, sy);
                const bool isSel = (selectedWhisperId_ == w.id);

                MapPinInfo pin;
                pin.kind = MapPinInfo::Whisper;
                pin.id = w.id;
                pin.sx = sx; pin.sy = sy;
                pin.unlocked = unlocked;
                pin.fastTravelUnlocked = ftUnlocked;
                pin.wx = w.x; pin.wy = w.y; pin.wz = w.z;
                pin.name = isEn ? w.nameEn : w.nameZh;
                pin.region = isEn ? w.regionEn : w.regionZh;
                pin.tip = ftUnlocked ? (isEn ? L"Whisper · Fast Travel Unlocked" : L"低语 · 已解锁快速传送")
                        : unlocked   ? (isEn ? L"Whisper · Activated (No Fast Travel)" : L"低语 · 已激活（未解锁快速传送）")
                                     : (isEn ? L"Whisper · Unactivated" : L"低语 · 未激活");
                pins_.push_back(std::move(pin));

                if (isSel) {
                    const COLORREF selCol = ftUnlocked ? kWhisperFtYellow : (unlocked ? kWhisperActWhite : kWhisperLockedGrey);
                    DrawAlphaGlowDisc(hdc, sx, sy, static_cast<float>(S(14)), selCol, 110);
                    DrawAlphaRing(hdc, sx, sy, static_cast<float>(S(10)), 1.6f, selCol, 225);
                }
                if (ftUnlocked) {
                    DrawAlphaGlowDisc(hdc, sx, sy, static_cast<float>(S(9)), kWhisperFtYellow, 60);
                    if (assets.IsLoaded()) {
                        const int sz = S(18);
                        assets.DrawSpriteTinted(hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::IconWhisperSwirl),
                                                { sx - sz / 2, sy - sz / 2, sx + sz / 2, sy + sz / 2 },
                                                kWhisperFtYellow, 250, true, true);
                    } else {
                        DrawDiamond(hdc, sx, sy, S(5), kWhisperFtYellow);
                    }
                } else if (unlocked) {
                    DrawAlphaGlowDisc(hdc, sx, sy, static_cast<float>(S(8)), kWhisperActWhite, 42);
                    if (assets.IsLoaded()) {
                        const int sz = S(16);
                        assets.DrawSpriteTinted(hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::IconWhisperSwirl),
                                                { sx - sz / 2, sy - sz / 2, sx + sz / 2, sy + sz / 2 },
                                                kWhisperActWhite, 235, true, true);
                    } else {
                        DrawDiamond(hdc, sx, sy, S(4), kWhisperActWhite);
                    }
                } else {
                    if (assets.IsLoaded()) {
                        const int sz = S(14);
                        assets.DrawSpriteTinted(hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::IconWhisperSwirl),
                                                { sx - sz / 2, sy - sz / 2, sx + sz / 2, sy + sz / 2 },
                                                kWhisperLockedGrey, 135, true, true);
                    } else {
                        DrawCircle(hdc, sx, sy, S(3), kTextMutedLift, RGB(0x12, 0x10, 0x0E));
                    }
                }
            }
        } else if (whispers) {
            for (size_t i = 0; i < wCount; ++i) {
                const auto& w = whispers[i];
                if (!nrfw::OnActiveMap(trench_, w)) {
                    if (!trench_) undergroundWhispers.push_back(&w);
                }
            }
        }

        // Delight #1: Dashed Golden Route Guide from inspected/active Finley spot to its Nearest Fast-Travel Whisper
        size_t fCount = 0;
        const auto* spots = nrfw::GetFinleySpots(&fCount);
        const int32_t routeSpotIdx = (inspectedSpot_ >= 0 && inspectedSpot_ < 7)
            ? inspectedSpot_
            : snap.finley.LocationIndex();
        if (showFinley_ && spots && routeSpotIdx >= 0 && static_cast<size_t>(routeSpotIdx) < fCount) {
            const auto& rsp = spots[static_cast<size_t>(routeSpotIdx)];
            if (nrfw::OnActiveMap(trench_, rsp)) {
                const auto nearest = nrfw::ResolveNearestFastTravelWhisper(&rsp, snap);
                const auto* nw = nearest.whisper;
                if (nw && nrfw::OnActiveMap(trench_, *nw)) {
                    int fx = 0, fy = 0, wx = 0, wy = 0;
                    WorldToMapScreen(rsp.x, rsp.z, fx, fy);
                    WorldToMapScreen(nw->x, nw->z, wx, wy);
                    if (!routeDashPen_) routeDashPen_ = CreatePen(PS_DASH, 2, kAccentGold);
                    HGDIOBJ oldPen = SelectObject(hdc, routeDashPen_);
                    int oldBk = SetBkMode(hdc, TRANSPARENT);
                    MoveToEx(hdc, fx, fy, nullptr);
                    LineTo(hdc, wx, wy);
                    SetBkMode(hdc, oldBk);
                    SelectObject(hdc, oldPen);
                    DrawAlphaRing(hdc, wx, wy, static_cast<float>(S(12)), 1.8f, kWhisperFtYellow, 235);
                }
            }
        }

        // All 7 roaming Finley spots (5 surface pins + 2 underground inset chips)
        std::vector<const nrfw::FinleySpotEntry*> undergroundFinley;
        if (spots) {
            const float beaconPhase = static_cast<float>(std::fmod(animSeconds / 2.2, 1.0));
            for (size_t i = 0; i < fCount; ++i) {
                const auto& sp = spots[i];
                if (sp.kind != nrfw::FinleySpotKind::Roaming && snap.finley.LocationIndex() != sp.index) continue;
                if (!nrfw::OnActiveMap(trench_, sp)) {
                    if (!trench_) undergroundFinley.push_back(&sp);
                    continue;
                }
                if (!showFinley_) continue;
                int sx = 0, sy = 0;
                WorldToMapScreen(sp.x, sp.z, sx, sy);
                const bool isActive = snap.finley.LocationIndex() == sp.index;
                const bool isInsp = (inspectedSpot_ == static_cast<int32_t>(i));

                MapPinInfo pin;
                pin.kind = MapPinInfo::FinleySpot;
                pin.id = static_cast<int32_t>(i);
                pin.sx = sx; pin.sy = sy;
                pin.active = isActive;
                pin.wx = sp.x; pin.wy = sp.y; pin.wz = sp.z;
                pin.name = isEn ? sp.nameEn : sp.nameZh;
                pin.region = isEn ? sp.regionEn : sp.regionZh;
                pin.tip = isEn ? sp.landmarkTipEn : sp.landmarkTipZh;
                pins_.push_back(std::move(pin));

                if (isActive) {
                    const float r1 = static_cast<float>(S(12)) + beaconPhase * static_cast<float>(S(24));
                    const BYTE a1 = static_cast<BYTE>((1.0f - beaconPhase) * 200.0f);
                    DrawAlphaRing(hdc, sx, sy, r1, 2.2f, kAccentGold, a1);
                    const float ph2 = static_cast<float>(std::fmod(beaconPhase + 0.5f, 1.0f));
                    const float r2 = static_cast<float>(S(12)) + ph2 * static_cast<float>(S(24));
                    const BYTE a2 = static_cast<BYTE>((1.0f - ph2) * 145.0f);
                    DrawAlphaRing(hdc, sx, sy, r2, 1.6f, kAccentGoldHover, a2);
                    DrawAlphaGlowDisc(hdc, sx, sy, static_cast<float>(S(19)), kAccentGold, 100);

                    const int sz = S(32);
                    if (assets.IsLoaded()) {
                        assets.DrawSprite(hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::FinleyPortraitPin),
                                          { sx - sz / 2, sy - sz / 2, sx + sz / 2, sy + sz / 2 }, 255, true, true);
                    } else {
                        DrawDiamond(hdc, sx, sy, S(9), kAccentGold);
                    }
                } else {
                    DrawAlphaGlowDisc(hdc, sx, sy, static_cast<float>(isInsp ? S(16) : S(12)), kAccentGold, isInsp ? 92 : 42);
                    DrawAlphaRing(hdc, sx, sy, static_cast<float>(isInsp ? S(13) : S(10)), isInsp ? 1.8f : 1.1f,
                                  isInsp ? kAccentGold : kBorderGold, isInsp ? 225 : 145);
                    const int sz = isInsp ? S(24) : S(20);
                    if (assets.IsLoaded()) {
                        assets.DrawSprite(hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::FinleyMapPin),
                                          { sx - sz / 2, sy - sz / 2, sx + sz / 2, sy + sz / 2 },
                                          isInsp ? 255 : 225, true, true);
                    } else {
                        DrawCircle(hdc, sx, sy, S(6), kBorderGold, kTextPrimary);
                    }
                    // Tiny numbered pill below inactive pin so all 5 surface spots read instantly!
                    wchar_t numBuf[8]{};
                    std::swprintf(numBuf, 8, L"#%d", static_cast<int>(i + 1));
                    RECT numRc = { sx - S(10), sy + S(10), sx + S(10), sy + S(21) };
                    DrawPillBadge(hdc, numRc, numBuf, fonts.small, RGB(0x16, 0x13, 0x0F),
                                  isInsp ? kAccentGold : kTextSecondary, isInsp ? kBorderGold : CLR_INVALID, S(3));
                }

                // Inline Finley callout label for active spot (and different inspected surface spot)
                if (snap.inWorld && (isActive || isInsp)) {
                    std::wstring callout;
                    if (isActive) {
                        const wchar_t* sName = isEn ? sp.nameEn : sp.nameZh;
                        const bool heroSameMap = snap.heroPosValid && (trench_ ? nrfw::InBlackTrench(snap.heroPosX, snap.heroPosZ) : !nrfw::InBlackTrench(snap.heroPosX, snap.heroPosZ));
                        if (heroSameMap) {
                            const float distM = std::hypot(sp.x - snap.heroPosX, sp.z - snap.heroPosZ);
                            wchar_t dBuf[128]{};
                            std::swprintf(dBuf, 128, L"%ls #%d %ls · %.0fm",
                                          isEn ? L"Finley" : L"芬利", static_cast<int>(sp.index + 1),
                                          sName ? sName : L"", static_cast<double>(distM));
                            callout = dBuf;
                        } else {
                            wchar_t dBuf[128]{};
                            std::swprintf(dBuf, 128, L"%ls #%d %ls",
                                          isEn ? L"Finley" : L"芬利", static_cast<int>(sp.index + 1),
                                          sName ? sName : L"");
                            callout = dBuf;
                        }
                    } else {
                        wchar_t dBuf[128]{};
                        std::swprintf(dBuf, 128, L"#%d %ls·%ls",
                                      static_cast<int>(sp.index + 1),
                                      isEn ? (sp.regionEn ? sp.regionEn : L"") : (sp.regionZh ? sp.regionZh : L""),
                                      isEn ? (sp.nameEn ? sp.nameEn : L"") : (sp.nameZh ? sp.nameZh : L""));
                        callout = dBuf;
                    }
                    const int estW = std::min<int>(
                        static_cast<int>(mapCanvasRc_.right - mapCanvasRc_.left) - S(16),
                        std::max(S(78), MeasureTextWidth(hdc, callout.c_str(), fonts.smallBold) + S(16)));
                    const int bh = S(20);
                    int bx = sx + (isActive ? S(18) : S(14));
                    if (bx + estW > mapCanvasRc_.right - S(8)) bx = sx - (isActive ? S(18) : S(14)) - estW;
                    bx = std::clamp<int>(bx, mapCanvasRc_.left + S(8), mapCanvasRc_.right - estW - S(8));
                    int by = std::clamp<int>(sy - bh / 2, mapCanvasRc_.top + S(8), mapCanvasRc_.bottom - bh - S(8));
                    RECT callRc = { bx, by, bx + estW, by + bh };
                    DrawRoundRect(hdc, callRc, S(5), isActive ? RGB(0x28, 0x20, 0x13) : RGB(0x1B, 0x18, 0x16),
                                  isActive ? kAccentGold : kBorderGold, 1);
                    DrawTextStyled(hdc, callout.c_str(), { callRc.left + S(6), callRc.top, callRc.right - S(4), callRc.bottom },
                                   fonts.smallBold, isActive ? kAccentGoldHover : kTextPrimary,
                                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                }
            }
        }

        // Live Hero marker (official directional MapPlayerArrow + pulsing warm-gold halo)
        if (heroPoseValid_ || snap.heroPosValid) {
            const float hxWorld = heroPoseValid_ ? heroSmoothX_ : snap.heroPosX;
            const float hzWorld = heroPoseValid_ ? heroSmoothZ_ : snap.heroPosZ;
            const float hyaw = heroPoseValid_
                ? (heroHasYaw_ ? heroSmoothYaw_ : 0.0f)
                : ((snap.heroYawValid && std::isfinite(snap.heroYaw)) ? snap.heroYaw : 0.0f);
            const bool heroMatchesMap = trench_ ? nrfw::InBlackTrench(hxWorld, hzWorld) : !nrfw::InBlackTrench(hxWorld, hzWorld);
            float hu = 0.0f, hv = 0.0f;
            nrfw::ProjectActiveMap(trench_, hxWorld, hzWorld, hu, hv);
            if (heroMatchesMap && nrfw::IsMapUvOnSurface(hu, hv)) {
                int hx = 0, hy = 0;
                WorldToMapScreen(hxWorld, hzWorld, hx, hy);
                const float hPulse = 0.5f + 0.5f * static_cast<float>(std::sin(animSeconds * 3.2));
                DrawAlphaGlowDisc(hdc, hx, hy, static_cast<float>(S(11) + hPulse * S(4)), kAccentGold, 68);
                DrawAlphaRing(hdc, hx, hy, static_cast<float>(S(8) + hPulse * S(2)), 1.2f, kAccentGoldHover, 110);
                DrawPlayerArrow(hdc, assets, hx, hy, S(11), hyaw);
            }
        }

        // Corner zoom readout pill
        wchar_t zBuf[48]{};
        std::swprintf(zBuf, 48, L"%.1f×  ·  %ls",
                      static_cast<double>(mapZoom_),
                      isEn ? L"Drag/Wheel" : L"拖动/滚轮缩放");
        RECT zRc = { mapCanvasRc_.left + S(8), mapCanvasRc_.top + S(8), mapCanvasRc_.left + S(132), mapCanvasRc_.top + S(26) };
        AlphaRoundRect(hdc, zRc, S(5), RGB(0x10, 0x0F, 0x0D), 195);
        DrawTextStyled(hdc, zBuf, zRc, fonts.small, kTextMutedLift, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        // Floating Hover Tooltip on map pin
        if (hoveredPinIdx_ >= 0 && static_cast<size_t>(hoveredPinIdx_) < pins_.size()) {
            const auto& p = pins_[static_cast<size_t>(hoveredPinIdx_)];
            wchar_t coordBuf[128]{};
            const bool heroSameMap = snap.heroPosValid && (trench_ ? nrfw::InBlackTrench(snap.heroPosX, snap.heroPosZ) : !nrfw::InBlackTrench(snap.heroPosX, snap.heroPosZ));
            if (heroSameMap) {
                const float dx = p.wx - snap.heroPosX;
                const float dz = p.wz - snap.heroPosZ;
                const float dist = std::sqrt(dx * dx + dz * dz);
                std::swprintf(coordBuf, 128, L"%.0fm %ls  ·  (%.0f, %.0f)",
                              static_cast<double>(dist), i18n::CompassDirection(dx, dz, isEn),
                              static_cast<double>(p.wx), static_cast<double>(p.wz));
            } else {
                std::swprintf(coordBuf, 128, L"(%.0f, %.0f, %.0f)",
                              static_cast<double>(p.wx), static_cast<double>(p.wy), static_cast<double>(p.wz));
            }

            const int tipW = S(228);
            const int tipH = p.tip.empty() ? S(44) : S(60);
            int tx = p.sx + S(14);
            int ty = p.sy - tipH / 2;
            if (tx + tipW > mapCanvasRc_.right - S(8)) tx = p.sx - tipW - S(14);
            tx = std::clamp<int>(tx, mapCanvasRc_.left + S(8), mapCanvasRc_.right - tipW - S(8));
            ty = std::clamp<int>(ty, mapCanvasRc_.top + S(8), mapCanvasRc_.bottom - tipH - S(8));
            RECT tipRc = { tx, ty, tx + tipW, ty + tipH };
            DrawRoundRect(hdc, tipRc, S(7), kBgPopover, p.active ? kAccentGold : kBorderGold, 1);
            DrawTextStyled(hdc, p.name.c_str(), { tx + S(9), ty + S(5), tipRc.right - S(8), ty + S(22) },
                           fonts.smallBold, p.active ? kAccentGold : kTextPrimary,
                           DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            DrawTextStyled(hdc, p.region.c_str(), { tx + S(9), ty + S(21), tipRc.right - S(8), ty + S(36) },
                           fonts.small, kTextMutedLift, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            if (!p.tip.empty()) {
                DrawTextStyled(hdc, p.tip.c_str(), { tx + S(9), ty + S(36), tipRc.right - S(8), ty + S(49) },
                               fonts.small, kTextSecondary, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                DrawTextStyled(hdc, coordBuf, { tx + S(9), ty + S(46), tipRc.right - S(8), ty + S(58) },
                               fonts.mono, kAccentGold, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            } else {
                DrawTextStyled(hdc, coordBuf, { tx + S(9), ty + S(26), tipRc.right - S(8), ty + S(40) },
                               fonts.mono, kAccentGold, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }
        }

        RestoreDC(hdc, saved);
        if (mapClip) DeleteObject(mapClip);
        if (trench_) return; // The underground pins are already on the map.

        // Underground / Interior Inset Chip Strip (2 clean wrapped rows so ALL 8+ chips fit with ZERO cutoff!)
        RECT insetBar = { rc.left + S(6), mapCanvasRc_.bottom + S(3), rc.right - S(6), rc.bottom - S(4) };
        DrawRoundRect(hdc, insetBar, S(6), kBgInput, CLR_INVALID, 0);
        const int rowH = S(21);
        const int rGap = S(4);
        const int lblW = isEn ? S(64) : S(58);
        DrawTextStyled(hdc, isEn ? L"INTERIORS:" : L"地下/室内:",
                       { insetBar.left + S(8), insetBar.top, insetBar.left + S(8) + lblW, insetBar.top + rowH + S(6) },
                       fonts.smallBold, kTextMutedLift, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        const int startX = insetBar.left + S(8) + lblW + S(4);
        int ix = startX;
        int iy = insetBar.top + S(5);
        auto placeChip = [&](const std::wstring& lbl, int32_t id, COLORREF bg, COLORREF fg, COLORREF bd) {
            const int cw = std::min(S(142), MeasureTextWidth(hdc, lbl.c_str(), fonts.small) + S(16));
            if (ix + cw > insetBar.right - S(6) && ix > startX) {
                ix = startX;
                iy += rowH + rGap;
            }
            if (iy + rowH <= insetBar.bottom - S(2)) {
                RECT cRc = { ix, iy, std::min<LONG>(insetBar.right - S(6), ix + cw), iy + rowH };
                DrawPillBadge(hdc, cRc, lbl.c_str(), fonts.small, bg, fg, bd, S(4));
                AddHit(HitRect::InsetChip, cRc, id);
                ix = cRc.right + S(4);
            }
        };

        for (const auto* fsp : undergroundFinley) {
            const bool isAct = (snap.finley.state == nrfw::FinleyState::ActiveAtSpot &&
                                snap.finley.activeSpotIndex == fsp->index);
            const bool isSel = (inspectedSpot_ == fsp->index);
            std::wstring lbl = std::wstring(isAct ? L"★" : L"◆") + (isEn ? fsp->regionEn : fsp->regionZh);
            placeChip(lbl, -(fsp->index + 1),
                      isAct ? kAccentGoldDim : (isSel ? kBgRowSelected : kBgCardElevated),
                      isAct ? kAccentGold : kTextSecondary,
                      (isAct || isSel) ? kBorderGold : CLR_INVALID);
        }
        for (const auto* uw : undergroundWhispers) {
            bool unlocked = false;
            bool ftUnlocked = false;
            const int32_t idx = nrfw::FindWhisperIndexById(uw->id);
            if (snap.whispers && idx >= 0 && static_cast<size_t>(idx) < snap.whispers->size()) {
                unlocked = (*snap.whispers)[static_cast<size_t>(idx)].unlocked;
                ftUnlocked = (*snap.whispers)[static_cast<size_t>(idx)].fastTravelUnlocked;
            }
            const bool isSel = (selectedWhisperId_ == uw->id);
            std::wstring lbl = isEn ? uw->nameEn : uw->nameZh;
            COLORREF bg = ftUnlocked ? RGB(0x28, 0x22, 0x10) : (unlocked ? RGB(0x23, 0x22, 0x20) : kBgCard);
            COLORREF fg = ftUnlocked ? RGB(0xF6, 0xDF, 0x1E) : (unlocked ? RGB(0xFA, 0xF8, 0xF2) : kTextMutedLift);
            COLORREF bd = isSel ? (ftUnlocked ? RGB(0xF6, 0xDF, 0x1E) : (unlocked ? RGB(0xFA, 0xF8, 0xF2) : kBorderHover))
                                : (ftUnlocked ? RGB(0x88, 0x76, 0x1C) : (unlocked ? RGB(0x6E, 0x6A, 0x62) : CLR_INVALID));
            if (isSel) bg = ftUnlocked ? RGB(0x36, 0x2E, 0x14) : RGB(0x2E, 0x2B, 0x27);
            placeChip(lbl, uw->id, bg, fg, bd);
        }
    }

    void PaintWorldControlStrip(HDC hdc, const RECT& rc,
                                const nrfw::LiveSnapshot& snap,
                                bool isEn, UINT dpi,
                                const theme::FontSet& fonts,
                                AssetLoader& assets) {
        using namespace theme;
        auto S = [dpi](int px) { return Scale(px, dpi); };

        DrawRoundRect(hdc, rc, S(10), kBgCard, CLR_INVALID, 0);
        if (assets.IsLoaded()) {
            assets.DrawSpriteRoundedCover(
                hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::CanvasWashUmber), rc, S(10), 18, true);
        }

        const int padX = S(12);
        const int stripW = std::max(S(320), static_cast<int>(rc.right - rc.left));
        const int innerY0 = rc.top + S(8);
        const int innerY1 = rc.bottom - S(8);
        const int midY = (innerY0 + innerY1) / 2;
        int x = rc.left + padX;
        plagueBoxRc_ = {};
        plagueOutbreakRc_ = {};
        danosBoxRc_ = {};

        const bool canSetTime = snap.realmWriteAllowed && snap.realmTime.writable;
        const bool canSetWeather = CanSetWeather(snap);
        // 1. Time-of-Day Block (Dawn/Noon/Dusk/Night + 24h slider + Pause)
        {
            const int todW = std::min(S(266), stripW * 255 / 1000);
            const int row0Y = innerY0;
            const int chipH = S(24);
            const wchar_t* namesZh[4] = { L"黎明", L"正午", L"黄昏", L"深夜" };
            const wchar_t* namesEn[4] = { L"Dawn", L"Noon", L"Dusk", L"Night" };
            const nrfw::UiSprite icons[4] = {
                nrfw::UiSprite::TimeDawn, nrfw::UiSprite::TimeDay,
                nrfw::UiSprite::TimeDusk, nrfw::UiSprite::TimeNight
            };

            const int hourNow = static_cast<int>(snap.realmTime.hourOfDay);
            int activeTod = 3;
            if (hourNow >= 5 && hourNow < 10) activeTod = 0;
            else if (hourNow >= 10 && hourNow < 16) activeTod = 1;
            else if (hourNow >= 16 && hourNow < 20) activeTod = 2;

            const int cGap = S(3);
            const int pauseW = S(46);
            const int cW = (todW - pauseW - 4 * cGap) / 4;
            for (int i = 0; i < 4; ++i) {
                RECT cRc = { x + i * (cW + cGap), row0Y, x + i * (cW + cGap) + cW, row0Y + chipH };
                const bool act = (activeTod == i);
                const bool hov = IsHitHovered(HitRect::TimeChip, i);
                DrawRoundRect(hdc, cRc, S(5), act ? kAccentGoldDim : (hov ? kBtnHover : kBgInput),
                              act ? kBorderGold : CLR_INVALID, act ? 1 : 0);
                if (assets.IsLoaded()) {
                    assets.DrawSprite(hdc, nrfw::GetUiSpriteAssetIndex(icons[i]),
                                      { cRc.left + S(3), cRc.top + S(5), cRc.left + S(16), cRc.bottom - S(5) },
                                      act ? 255 : 170, true, true);
                    DrawTextStyled(hdc, isEn ? namesEn[i] : namesZh[i],
                                   { cRc.left + S(16), cRc.top, cRc.right - S(2), cRc.bottom },
                                   fonts.smallBold, act ? kAccentGold : kTextSecondary,
                                   DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                } else {
                    DrawTextStyled(hdc, isEn ? namesEn[i] : namesZh[i], cRc,
                                   fonts.smallBold, act ? kAccentGold : kTextSecondary,
                                   DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                }
                if (canSetTime) AddHit(HitRect::TimeChip, cRc, i);
            }
            RECT pRc = { x + 4 * (cW + cGap), row0Y, x + todW, row0Y + chipH };
            DrawPillBadge(hdc, pRc,
                          !canSetTime ? (isEn ? L"View" : L"只读") : snap.realmTime.paused ? (isEn ? L"Resume" : L"恢复") : (isEn ? L"Pause" : L"暂停"),
                          fonts.smallBold,
                          snap.realmTime.paused ? RGB(0x2B, 0x1D, 0x1B) : kBgInput,
                          snap.realmTime.paused ? kTextAlert : kTextMutedLift,
                          snap.realmTime.paused ? kBtnDangerBorder : CLR_INVALID, S(5));
            if (canSetTime) AddHit(HitRect::ClockPause, pRc);

            // 24h scrub slider
            const int sY = row0Y + chipH + S(12);
            const float curNorm = draggingTimeSlider_ ? hoverTimePreview_ : snap.realmTime.normalizedTime;
            wchar_t timeBuf[32]{};
            const int dispMin = static_cast<int>(curNorm * 1440.0f) % 1440;
            std::swprintf(timeBuf, 32, L"%02d:%02d", dispMin / 60, dispMin % 60);
            DrawTextStyled(hdc, timeBuf, { x, sY - S(6), x + S(42), sY + S(12) },
                           fonts.monoBold, kAccentGold, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            timeSliderRc_ = { x + S(46), sY, x + todW, sY + S(6) };
            DrawRoundRect(hdc, timeSliderRc_, S(3), kBarTrack, CLR_INVALID, 0);
            const int fillX = timeSliderRc_.left + static_cast<int>(std::clamp(curNorm, 0.0f, 1.0f) *
                               static_cast<float>(timeSliderRc_.right - timeSliderRc_.left));
            if (fillX > timeSliderRc_.left) {
                DrawRoundRect(hdc, { timeSliderRc_.left, timeSliderRc_.top, fillX, timeSliderRc_.bottom },
                              S(3), kAccentGold, CLR_INVALID, 0);
            }
            if (canSetTime) DrawCircle(hdc, fillX, (timeSliderRc_.top + timeSliderRc_.bottom) / 2, S(5), kSwitchKnob, kBorderGold);

            x += todW + S(12);
            FillSolidRect(hdc, { x - S(6), innerY0 + S(4), x - S(5), innerY1 - S(4) }, RGB(0x2B, 0x26, 0x20));
        }

        // 2. Weather. Keep the wide labels in the last column of the existing two rows.
        {
            const int wW = std::min(S(292), stripW * 25 / 100);
            const int chipH = S(24);
            const int pGap = S(3);
            const int pY = innerY0 + chipH + S(6);
            const int wideW = std::max((wW - 3 * pGap) / 4,
                MeasureTextWidth(hdc, isEn ? nrfw::kWeatherPresets[7].en : L"动态天气", fonts.smallBold) + S(10));
            const int step = (wW - wideW) / 3;
            static constexpr int ids[] = { 1, 2, 3, 7, 4, 5, 6 };
            for (int i = 0; i < 7; ++i) {
                const int presetId = ids[i];
                const int col = i % 4, y = i < 4 ? innerY0 : pY;
                RECT cRc = { x + col * step, y, col == 3 ? x + wW : x + (col + 1) * step - pGap, y + chipH };
                const auto& label = nrfw::kWeatherPresets[presetId];
                const wchar_t* text = isEn ? label.en : label.zh;
                if (isEn && presetId == 2) text = L"Rain";
                if (isEn && presetId == 4) text = L"Fog";
                if (presetId == 5) text = isEn ? L"Plague" : L"瘟疫";
                const bool active = snap.weather.available && snap.weather.presetId == presetId;
                const bool hov = canSetWeather && IsHitHovered(HitRect::WeatherChip, presetId);
                DrawPillBadge(hdc, cRc, text, fonts.smallBold,
                              active ? kAccentGoldDim : hov ? kBtnHover : kBgInput,
                              active ? kAccentGold : !canSetWeather ? kTextMuted : presetId == 5 ? kAccentPlague : kTextSecondary,
                              active ? kBorderGold : hov ? kBorderHover : CLR_INVALID, S(5));
                if (canSetWeather) AddHit(HitRect::WeatherChip, cRc, presetId);
            }
            const bool dynamic = snap.weather.dynamicEnabled;
            RECT autoRc = { x + 3 * step, pY, x + wW, pY + chipH };
            DrawPillBadge(hdc, autoRc,
                          !canSetWeather ? (isEn ? L"View only" : L"天气只读") :
                          dynamic ? (isEn ? L"Auto On" : L"动态天气") : (isEn ? L"Auto Off" : L"固定天气"),
                          fonts.smallBold, dynamic && canSetWeather ? RGB(0x18, 0x26, 0x1C) : kBgInput,
                          !canSetWeather ? kTextMuted : dynamic ? kAccentSage : kTextSecondary,
                          canSetWeather && IsHitHovered(HitRect::WeatherAuto) ? kBorderHover : kBorderSubtle, S(5));
            if (canSetWeather) AddHit(HitRect::WeatherAuto, autoRc);
            x += wW + S(10);
            FillSolidRect(hdc, { x - S(5), innerY0 + S(4), x - S(4), innerY1 - S(4) }, RGB(0x2B, 0x26, 0x20));
        }

        // 3. Global Plague & Pestilence Cleanse Card (adaptive width so Danos stays roomy at 1020x720)
        {
            const int pW = std::clamp(stripW * 165 / 1000, isEn ? S(162) : S(150), S(178));
            RECT pBox = { x, innerY0 + S(2), x + pW, innerY1 - S(2) };
            plagueBoxRc_ = pBox;
            const bool outbreak = snap.pestilence.outbreakActive;
            const bool canCleanse = snap.realmWriteAllowed && snap.pestilence.cleanseAvailable;
            DrawRoundRect(hdc, pBox, S(7), kBgPlagueTint,
                          outbreak ? kAccentPlague : RGB(0x55, 0x36, 0x6A), 1);

            const int topH = S(22);
            const int topY = pBox.top + S(3);
            int lx = pBox.left + S(6);
            if (assets.IsLoaded()) {
                assets.DrawSprite(hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::PlagueZoneIcon),
                                  { lx, topY + S(3), lx + S(16), topY + S(19) }, 235, true, true);
                lx += S(19);
            }
            wchar_t lvBuf[32]{};
            if (snap.pestilence.available) {
                std::swprintf(lvBuf, 32, L"Lv.%d", snap.pestilence.globalPlagueLevel);
            } else {
                std::swprintf(lvBuf, 32, L"Lv.—");
            }
            std::wstring obText;
            if (outbreak) {
                const int cnt = std::max<int>(1, snap.pestilence.activeOutbreakCount);
                obText = (isEn ? L"Outbreak ×" : L"灾地中 ×") + std::to_wstring(cnt);
            } else {
                obText = isEn ? L"Clear" : L"无灾地";
            }
            const int measuredObW = MeasureTextWidth(hdc, obText.c_str(), fonts.smallBold) + S(12);
            const int minBadgeW = isEn ? (outbreak ? S(82) : S(48)) : (outbreak ? S(68) : S(48));
            const int maxBadgeW = std::max(minBadgeW, pW - S(64));
            const int badgeW = std::clamp(measuredObW, minBadgeW, maxBadgeW);
            RECT lvRc = { lx, topY, std::max<LONG>(lx + S(28), pBox.right - badgeW - S(6)), topY + topH };
            DrawTextStyled(hdc, lvBuf, lvRc, fonts.monoBold, kAccentPlague,
                           DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

            RECT obRc = { pBox.right - badgeW - S(4), topY + S(2), pBox.right - S(4), topY + topH - S(2) };
            plagueOutbreakRc_ = obRc;
            DrawPillBadge(hdc, obRc, obText.c_str(), fonts.smallBold,
                          outbreak ? RGB(0x3D, 0x20, 0x4E) : RGB(0x18, 0x26, 0x1C),
                          outbreak ? kAccentPlague : kAccentSage,
                          outbreak ? kAccentPlague : CLR_INVALID, S(4));

            cleanseBtnRc_ = { pBox.left + S(6), topY + topH + S(3), pBox.right - S(6), pBox.bottom - S(4) };
            const bool hovCleanse = IsHitHovered(HitRect::StripCleansePestilence);
            DrawRoundRect(hdc, cleanseBtnRc_, S(5),
                          !canCleanse ? kBgInput : (hovCleanse ? RGB(0x52, 0x2E, 0x69) : RGB(0x39, 0x21, 0x4A)),
                          !canCleanse ? RGB(0x36, 0x2E, 0x3D) : (hovCleanse ? kAccentGold : kAccentPlague), 1);
            DrawTextStyled(hdc, isEn ? L"Cleanse Pestilence" : L"一键消除灾地",
                           cleanseBtnRc_, fonts.smallBold,
                           canCleanse ? kTextPrimary : kTextMuted,
                           DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            if (canCleanse) AddHit(HitRect::StripCleansePestilence, cleanseBtnRc_);
            x += pW + S(8);
        }

        // 4. Danos Projects Mini Strip (with DanosPortrait!)
        const int restockBtnW = S(86);
        const int danosRight = rc.right - padX - restockBtnW - S(8);
        if (danosRight - x > S(100)) {
            RECT dBox = { x, innerY0 + S(2), danosRight, innerY1 - S(2) };
            danosBoxRc_ = dBox;
            DrawRoundRect(hdc, dBox, S(7), kBgCardElevated, CLR_INVALID, 0);
            int dx = dBox.left + S(6);
            if (assets.IsLoaded()) {
                const int dSz = std::min(S(44), static_cast<int>(dBox.bottom - dBox.top - S(6)));
                RECT dpRc = { dx, midY - dSz / 2, dx + dSz, midY + dSz / 2 };
                assets.DrawSprite(hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::DanosPortrait),
                                  dpRc, 255, true, true);
                dx += dSz + S(8);
            }
            std::wstring dTitle = isEn ? L"Danos Projects" : L"达诺斯圣城建设";
            std::wstring dSub = isEn ? L"No active project" : L"暂无进行中工程";
            if (snap.danosProjects && !snap.danosProjects->empty()) {
                const auto& p0 = (*snap.danosProjects)[0];
                dTitle = isEn ? p0.nameEn : p0.nameZh;
                if (p0.completed) {
                    dSub = isEn ? L"Completed" : L"已竣工";
                } else if (p0.remainingSeconds > 0) {
                    dSub = (isEn ? L"Remaining " : L"剩余 ") + FormatCountdown(p0.remainingSeconds);
                } else {
                    dSub = (isEn ? L"Stage " : L"阶段 ") + std::to_wstring(p0.stage);
                }
            }
            DrawTextStyled(hdc, dTitle.c_str(), { dx, dBox.top + S(6), dBox.right - S(8), midY + S(1) },
                           fonts.smallBold, kTextPrimary, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            DrawTextStyled(hdc, dSub.c_str(), { dx, midY + S(1), dBox.right - S(8), dBox.bottom - S(6) },
                           fonts.small, kTextMutedLift, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }

        // 5. Right Restock All CTA
        RECT btnRc = { rc.right - padX - restockBtnW, midY - S(16), rc.right - padX, midY + S(16) };
        const bool canRestock = snap.realmWriteAllowed && (snap.vendorsCanRestock || snap.finley.canRestock);
        DrawBurnishedBrassButton(hdc, btnRc, S(6), IsHitHovered(HitRect::StripRestock), false, !canRestock);
        DrawTextStyled(hdc, isEn ? L"Restock All" : L"全部补货",
                       btnRc, fonts.smallBold, canRestock ? kTextDark : kTextMuted,
                       DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (canRestock) AddHit(HitRect::StripRestock, btnRc);
    }

    RECT area_{};
    RECT mapCanvasRc_{};
    RECT offersListRc_{};
    RECT timeSliderRc_{};
    RECT cleanseBtnRc_{};
    RECT plagueBoxRc_{};
    RECT plagueOutbreakRc_{};
    RECT danosBoxRc_{};
    RECT trenchBtnRc_{};

    std::vector<HitRect> leftHits_;
    std::vector<HitRect> rightHits_;
    std::vector<HitRect> stripHits_;
    std::vector<HitRect>* activeHits_ = nullptr;
    std::vector<MapPinInfo> pins_;

    HitId hoveredHit_{};
    int hoveredPinIdx_ = -1;
    int32_t inspectedSpot_ = -1;
    int32_t selectedWhisperId_ = 0;
    int offerFilter_ = 0; // 0=all, 1=fixed, 2=rotating
    int offersScrollY_ = 0;
    int targetOffersScrollY_ = 0;
    float offersScrollYf_ = 0.0f;
    int offersMaxScroll_ = 0;
    int offersThumbTravel_ = 0;
    bool draggingOffers_ = false;
    int dragStartOffersY_ = 0;

    bool showWhispers_ = true;
    bool showFinley_ = true;
    bool showPlague_ = true;

    float mapZoom_ = 1.0f;
    float mapPanX_ = 0.0f;
    float mapPanY_ = 0.0f;
    float targetZoom_ = 1.0f;
    float targetPanX_ = 0.0f;
    float targetPanY_ = 0.0f;
    bool followHero_ = true;
    bool followAutoZoomPending_ = true;
    bool followSnapNext_ = false;
    bool draggingMap_ = false;
    int dragStartX_ = 0, dragStartY_ = 0;
    float dragStartPanX_ = 0.0f, dragStartPanY_ = 0.0f;

    // Smooth hero pose for rotated direction arrow & nav follow camera
    float heroSmoothX_ = 0.0f;
    float heroSmoothZ_ = 0.0f;
    float heroSmoothYaw_ = 0.0f;
    float heroTargetX_ = 0.0f;
    float heroTargetZ_ = 0.0f;
    float heroTargetYaw_ = 0.0f;
    float heroSampleX_ = 0.0f;
    float heroSampleZ_ = 0.0f;
    uint64_t heroWorldRev_ = 0;
    bool heroPoseValid_ = false;
    bool heroHasYaw_ = false;
    bool lastHeroInTrench_ = false;
    MapOverride mapOverride_ = MapOverride::Auto;

    bool draggingTimeSlider_ = false;
    float hoverTimePreview_ = 0.0f;

    // Cached HALFTONE-scaled map canvas + persistent stretch DC & route pen
    HDC mapCacheDc_ = nullptr;
    HBITMAP mapCacheBmp_ = nullptr;
    HGDIOBJ mapCacheOldBmp_ = nullptr;
    HDC mapSrcDc_ = nullptr;
    HPEN routeDashPen_ = nullptr;
    int mapCacheW_ = 0, mapCacheH_ = 0;
    int mapCacheRelL_ = 0, mapCacheRelT_ = 0;
    int mapCacheDstW_ = 0, mapCacheDstH_ = 0;
    bool mapCacheTrench_ = false;
    bool mapCacheValid_ = false;
};

} // namespace trainer
