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

#include "trainer_api.hpp"
#include "item_catalog.hpp"
#include <algorithm>
#include <cmath>

namespace nrfw {

// Build 36823 EquipmentSlot constants. InactiveQuickItem (23) is never used.
constexpr int kFoodSlot = 26;
constexpr int kQuickSlot = 19;

inline bool MatchesSupply(CoopAssist a, const BagItemSnapshot& item) {
    if (!item.equipped || !item.itemRef.Valid() || !item.count) return false;
    if (a == CoopAssist::Food) {
        if (item.equipSlotIndex != kFoodSlot) return false;
        const auto* def = FindCatalogItemByGuid(item.itemGuid);
        return def && def->cat == ItemCat::Food;
    }
    if (item.equipSlotIndex != kQuickSlot) return false;
    // Restrict each action to its small, medium and large supply IDs.
    // Other quick items can include bombs, scrolls and valuable materials.
    const auto id = item.itemGuid;
    switch (a) {
    case CoopAssist::Stamina:
        return id == 1252932541833073159LL || id == 3759976748581656156LL || id == 653734570494457130LL;
    case CoopAssist::Focus:
        return id == 3723253211931617654LL || id == 1943320702557810647LL || id == 2092880715341538596LL;
    case CoopAssist::Repair:
        return id == 1754380645514164126LL || id == 3384099691721676187LL || id == 4570792415631924600LL;
    default:
        return false;
    }
}

inline const BagItemSnapshot* EquippedSupply(const LiveSnapshot& snap, CoopAssist action) {
    for (const auto& item : snap.bagItems) {
        if (MatchesSupply(action, item)) return &item;
    }
    return nullptr;
}

// React once to a downward crossing. Never queue a key across a menu, focus
// loss, respawn, invalid sample, new session or competing higher priority action.
struct CoopMonitor {
    uint32_t armed = 0;
    uint64_t nextFood = 0;
    uint64_t nextQuick = 0;
    uint64_t nextWarning = 0;

    struct Decision {
        bool warn = false;
        CoopAssist action = CoopAssist::Count;
    };

    Decision Update(const LiveSnapshot& snap, uint32_t mask, uint64_t now) {
        Decision result{};
        if (!snap.coopAvailable || !mask || !(snap.hp > 0) || !(snap.maxHp > 0)) {
            armed = 0;
            return result;
        }
        armed &= mask;
        auto crossed = [&](CoopAssist action, float current, float maximum, int threshold) {
            const auto bit = CoopBit(action);
            if (!(mask & bit) || !std::isfinite(maximum) || !std::isfinite(current) ||
                maximum <= 0 || current < 0) {
                armed &= ~bit;
                return false;
            }
            const float pct = current * 100 / maximum;
            if (pct >= threshold + 5) armed |= bit;
            if ((armed & bit) == 0 || pct > threshold) return false;
            armed &= ~bit;
            return true;
        };

        if (crossed(CoopAssist::Warning, snap.hp, snap.maxHp, 20) && now >= nextWarning) {
            result.warn = true;
            nextWarning = now + 5000;
        }

        auto choose = [&](CoopAssist action, float current, float maxValue, int limit) {
            auto& readyAt = action == CoopAssist::Food ? nextFood : nextQuick;
            if (crossed(action, current, maxValue, limit) && now >= readyAt &&
                result.action == CoopAssist::Count && EquippedSupply(snap, action)) {
                result.action = action;
                readyAt = now + (action == CoopAssist::Food ? 10000 : 30000);
            }
        };
        choose(CoopAssist::Food, snap.hp, snap.maxHp, 40);
        choose(CoopAssist::Stamina, snap.stamina, snap.maxStamina, 25);
        choose(CoopAssist::Focus, snap.focus, snap.maxFocus, 20);
        if (mask & CoopBit(CoopAssist::Repair)) {
            float lowest = -1;
            for (const auto& item : snap.bagItems) {
                if (!item.equipped || !item.hasDurability || item.maxDurability <= 0 || item.durability < 0) continue;
                const float pct = 100.0f * item.durability / item.maxDurability;
                if (lowest < 0 || pct < lowest) lowest = pct;
            }
            choose(CoopAssist::Repair, lowest, 100, 20);
        }
        return result;
    }
};
} // namespace nrfw
