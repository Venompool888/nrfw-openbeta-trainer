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

#include "finley_catalog.hpp"
#include "moonknight_venompool_provenance.hpp"
#include "trainer_api.hpp"
#include "whisper_catalog.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

static_assert(moonknight_venompool::provenance::VerifyMoonKnightVenompoolCompileTimeIntegrity(),
              "MoonKnight / Venompool888 copyright provenance integrity check failed");

namespace nrfw {

struct NearestWhisperResult {
    const WhisperCatalogEntry* whisper = nullptr;
    float distance = 0.0f;
    bool fastTravelVerified = false;
    bool noneFastTravelUnlocked = false;
};

// Shared nearest fast-travel Whisper resolver used by memory_engine, Win32 world map,
// and Win32 mini-radar so every surface agrees on which Yellow Whisper to route to.
// Zero exceptions; safe on negative Whisper IDs (never checks id > 0).
inline NearestWhisperResult ResolveNearestFastTravelWhisper(
    const FinleySpotEntry* spot,
    const LiveSnapshot& snap) noexcept {
    NearestWhisperResult res{};
    if (!spot) {
        return res;
    }

    size_t wCount = 0;
    const WhisperCatalogEntry* whispers = GetWhispers(&wCount);
    if (!whispers || wCount == 0) {
        return res;
    }

    bool liveKnown = false;
    if (snap.whispers && snap.whispers->size() == wCount) {
        for (size_t i = 0; i < wCount; ++i) {
            if ((*snap.whispers)[i].unlockStateKnown) {
                liveKnown = true;
                break;
            }
        }
    }

    // Fallback when live whisper state is unavailable (offline / not yet sampled).
    if (!liveKnown) {
        if (spot->nearestWhisperId != 0) {
            const WhisperCatalogEntry* fallback = FindWhisperById(spot->nearestWhisperId);
            if (fallback) {
                res.whisper = fallback;
                const bool bothSurface =
                    !spot->isUnderground && !spot->isInterior &&
                    !fallback->isUnderground && !fallback->isInterior;
                const bool bothUnderground =
                    spot->isUnderground && spot->isInterior &&
                    fallback->isUnderground && fallback->isInterior;
                if (bothSurface || bothUnderground) {
                    res.distance = std::hypot(spot->x - fallback->x, spot->z - fallback->z);
                }
            }
        }
        return res;
    }

    auto isFT = [&](size_t idx) noexcept -> bool {
        return (*snap.whispers)[idx].fastTravelUnlocked;
    };

    // Case A: Black Trench underground spot (isUnderground && isInterior)
    if (spot->isUnderground && spot->isInterior) {
        float bestDist = std::numeric_limits<float>::infinity();
        const WhisperCatalogEntry* best = nullptr;
        for (size_t i = 0; i < wCount; ++i) {
            if (!isFT(i)) continue;
            const auto& w = whispers[i];
            if (!(w.isUnderground && w.isInterior)) continue;
            const float d = std::hypot(w.x - spot->x, w.z - spot->z);
            if (d < bestDist) {
                bestDist = d;
                best = &w;
            }
        }
        if (best) {
            res.whisper = best;
            res.distance = bestDist;
            res.fastTravelVerified = true;
            return res;
        }
        // Fallback to fast-travel-unlocked surface whisper closest to Sacrament Marketplace.
        constexpr float kSacX = 225.59f;
        constexpr float kSacZ = 150.72f;
        for (size_t i = 0; i < wCount; ++i) {
            if (!isFT(i)) continue;
            const auto& w = whispers[i];
            if (w.isUnderground || w.isInterior || !IsMapUvOnSurface(w.mapU, w.mapV)) continue;
            const float d = std::hypot(w.x - kSacX, w.z - kSacZ);
            if (d < bestDist) {
                bestDist = d;
                best = &w;
            }
        }
        if (best) {
            res.whisper = best;
            res.distance = 0.0f;
            res.fastTravelVerified = true;
            return res;
        }
    } else if (spot->isInterior && !spot->isUnderground) {
        // Case B: Non-underground interior spot (e.g., Coast Tower Cellar).
        // Anchor XZ at its catalog entrance whisper (Saltborn Tower).
        float anchorX = spot->x;
        float anchorZ = spot->z;
        if (spot->nearestWhisperId != 0) {
            if (const WhisperCatalogEntry* ent = FindWhisperById(spot->nearestWhisperId)) {
                anchorX = ent->x;
                anchorZ = ent->z;
            }
        }
        float bestDist = std::numeric_limits<float>::infinity();
        const WhisperCatalogEntry* best = nullptr;
        for (size_t i = 0; i < wCount; ++i) {
            if (!isFT(i)) continue;
            const auto& w = whispers[i];
            if (w.isUnderground || w.isInterior || !IsMapUvOnSurface(w.mapU, w.mapV)) continue;
            const float d = std::hypot(w.x - anchorX, w.z - anchorZ);
            if (d < bestDist) {
                bestDist = d;
                best = &w;
            }
        }
        if (best) {
            res.whisper = best;
            res.distance = 0.0f;
            res.fastTravelVerified = true;
            return res;
        }
    } else {
        // Case C: Normal surface spot.
        float bestDist = std::numeric_limits<float>::infinity();
        const WhisperCatalogEntry* best = nullptr;
        for (size_t i = 0; i < wCount; ++i) {
            if (!isFT(i)) continue;
            const auto& w = whispers[i];
            if (w.isUnderground || w.isInterior || !IsMapUvOnSurface(w.mapU, w.mapV)) continue;
            const float d = std::hypot(w.x - spot->x, w.z - spot->z);
            if (d < bestDist) {
                bestDist = d;
                best = &w;
            }
        }
        if (best) {
            res.whisper = best;
            res.distance = bestDist;
            res.fastTravelVerified = true;
            return res;
        }
    }

    // Any fast-travel whisper unlocked at all (e.g., if none on surface)?
    float bestAny = std::numeric_limits<float>::infinity();
    const WhisperCatalogEntry* bestW = nullptr;
    for (size_t i = 0; i < wCount; ++i) {
        if (!isFT(i)) continue;
        const auto& w = whispers[i];
        const float d = std::hypot(w.x - spot->x, w.z - spot->z);
        if (d < bestAny) {
            bestAny = d;
            bestW = &w;
        }
    }
    if (bestW) {
        res.whisper = bestW;
        res.distance = 0.0f;
        res.fastTravelVerified = true;
        return res;
    }

    res.fastTravelVerified = true;
    res.noneFastTravelUnlocked = true;
    return res;
}

} // namespace nrfw
