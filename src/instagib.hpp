// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% FREE / NOT FOR SALE. See LICENSE and NOTICE.
#pragma once

#include "il2cpp_resolver.hpp"
#include <array>
#include <cstring>

namespace nrfw::instagib {

// On 37081 the game's Instagib branch stores the victim's HP in AmountRaw.
// Both branches then load AmountTaken for barrier absorption and HP loss.
// Keep the native flag, attacker lookup and damage rules. Redirect only this
// store, and only for the lifetime of a local solo request.
inline constexpr size_t kStoreOffset = 23;
using Window = std::array<uint8_t, 29>;
struct Site {
    uintptr_t address = 0;
    uintptr_t writeSelf = 0;
    uintptr_t flushSelf = 0;
    Window original{};
    Window enabled{};
};
static_assert(offsetof(Site, original) == 24 && offsetof(Site, enabled) == 53);

inline Site Match(const ProcessMemory& proc, const ModuleInfo& image, uintptr_t method,
                  uintptr_t writeSelf, uintptr_t flushSelf) {
    const auto inside = [&](uintptr_t address, size_t length) {
        return address >= image.base && length <= image.size && address - image.base <= image.size - length;
    };
    // Find the hero lookup's success branch inside ApplyDamage. Check the
    // common continuation and both return edges, including the cold block.
    constexpr uint8_t branch[] = {0x84, 0xC0, 0x0F, 0x85};
    constexpr uint8_t consume[] = {0x49, 0x8B, 0x5E, 0x10, 0x49, 0x8B, 0xD5, 0x4D, 0x8B, 0x84, 0x24, 0xE8, 0, 0, 0};
    constexpr uint8_t flag[] = {0x48, 0x8B, 0x45, 0x50, 0xF6, 0x80, 0xA8, 0x0C, 0, 0, 8, 0x0F, 0x86};
    constexpr uint8_t store[] = {0x49, 0x8B, 7, 0x49, 0x89, 0x46, 8, 0xE9};
    const auto rel32 = [](const uint8_t* p) {
        int32_t displacement = 0;
        std::memcpy(&displacement, p, sizeof(displacement));
        return displacement;
    };
    std::array<uint8_t, 0x120> body{};
    if (!writeSelf || !flushSelf || !inside(method, body.size()) || !proc.Read(method, body)) return {};
    Site result{};
    for (size_t i = 0; i + 8 + sizeof(consume) <= body.size(); ++i) {
        if (std::memcmp(body.data() + i, branch, sizeof(branch)) ||
            std::memcmp(body.data() + i + 8, consume, sizeof(consume))) continue;
        const uintptr_t continuation = method + i + 8;
        const uintptr_t target = continuation + rel32(body.data() + i + 4);
        Window bytes{};
        if (result.address || !inside(target, bytes.size()) || !proc.Read(target, bytes) ||
            std::memcmp(bytes.data(), flag, sizeof(flag)) ||
            std::memcmp(bytes.data() + 17, store, sizeof(store)) ||
            target + 17 + rel32(bytes.data() + 13) != continuation ||
            target + 29 + rel32(bytes.data() + 25) != continuation) return {};
        result = {target, writeSelf, flushSelf, bytes, bytes};
        result.enabled[kStoreOffset] = 0x10;
    }
    return result;
}

inline Site Resolve(const ProcessMemory& proc, const Il2CppResolver& il, const ModuleInfo& image,
                    uintptr_t writeSelf, uintptr_t flushSelf) {
    const auto quantum = [&](const char* name) {
        return il.FindClass(proc, "moon.quantum.forsaken.dll", "Quantum", name);
    };
    const auto field = [&](uintptr_t cls, const char* name, int32_t unboxed) {
        int32_t offset = 0;
        return cls && il.GetFieldOffset(proc, cls, name, offset, false) && offset == unboxed + 0x10;
    };
    Il2CppMethodDesc method{};
    const auto response = quantum("DamageResponse");
    if (!field(response, "AmountRaw", 8) || !field(response, "AmountTaken", 16) ||
        !field(quantum("HeroComponent"), "DebugFlags", 0xCA8) ||
        !field(quantum("HealthComponent"), "m_amount", 0) ||
        !il.FindMethod(proc, quantum("DamageResolverSystem"), "ApplyDamage", 3, method)) return {};
    return Match(proc, image, method.methodPointer, writeSelf, flushSelf);
}

} // namespace nrfw::instagib
