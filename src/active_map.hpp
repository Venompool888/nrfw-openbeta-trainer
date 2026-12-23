#pragma once
#include "finley_catalog.hpp"

namespace nrfw {
// XZ footprints of the two Black Trench boxes in shortcut_catalog.cpp,
// bounded to the sewer_ortho east edge (x <= 212) so every in-bounds point
// projects inside [0, 1] x [0.1, 0.9] UV space with zero surface overlap.
constexpr bool InBlackTrench(float x, float z) noexcept {
    return (x >= -171.0f && x <= 105.0f && z >= -1289.0f && z <= -1023.0f) ||
           (x >= 39.0f && x <= 212.0f && z >= -1165.0f && z <= -1037.0f);
}

// Exact Unity sewer_ortho bounds: BoundsCenter = (-38, 0, -1111.0195),
// BoundsSize = (500, 400), stitched 4095x3276 (5:4) packed via contain
// into 2048x2048 (vertical padding 0.1 top/bottom -> center v = 0.5).
inline constexpr float kTrenchScale   = 1.0f / 500.0f;
inline constexpr float kTrenchOffsetU = 288.0f / 500.0f;
inline constexpr float kTrenchCenterZ = -1111.0195f;
inline void ProjectActiveMap(bool trench, float x, float z, float& u, float& v) noexcept {
    if (!trench) {
        ProjectWorldToMapUv(x, z, u, v);
        return;
    }
    u = kTrenchOffsetU + x * kTrenchScale;
    v = 0.5f - (z - kTrenchCenterZ) * kTrenchScale;
}

template<class Pin>
inline bool OnActiveMap(bool trench, const Pin& pin) noexcept {
    if (trench) return InBlackTrench(pin.x, pin.z);
    return !pin.isUnderground && !pin.isInterior && IsMapUvOnSurface(pin.mapU, pin.mapV);
}
}
