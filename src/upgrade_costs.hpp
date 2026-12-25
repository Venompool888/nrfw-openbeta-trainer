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

#include "memory_engine.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace nrfw::upgrade_costs {

// Each supported image has its own exact, immutable check windows. No
// signature scanning, generic vendor flag or on-disk edits.
// The settlement paths come first. Restore in reverse to close the UI first.
struct Site {
    uint32_t rva;
    std::string_view original;
    size_t offset;
    std::string_view replacement;

    constexpr Site Relocated(uint32_t address) const {
        return {address, original, offset, replacement};
    }
};

inline constexpr size_t kSiteCount = 9;
inline constexpr size_t kWindow = 40;
enum class State { Original, Free, Unknown };

struct Profile {
    uint32_t imageSize;
    uint32_t timeStamp;
    Site sites[kSiteCount];

    bool Matches(const auto& proc, uintptr_t base, State expected) const;
};

using namespace std::string_view_literals;
// Steam 27544212
inline constexpr Profile kBuild36880{0x75d5000, 0x6b27790e, {
    // VendorAPI.RequestUpgradeItem: TEST clears carry. SETAE supplies true
    // to TryUpgradeItem(ignoreCost), after vendor and ownership validation.
    {0x3ab08f8, "\xf6\x80\xa8\x0c\x00\x00\x01\x48\x8d\x45\x28\x48\x89\x44\x24\x28"
                "\x48\x8d\x45\xf0\x41\x0f\x97\xc1\x48\x89\x44\x24\x20\xe8\x82\x0c\x00\x00"sv,
                22, "\x93"sv},

    // ExecuteContributeBuilderResourcePlayerCommand (skip Danos debit):
    // Seneschal ([rbp-0x69] == 1) takes jz 0x18388cc8f untouched; Danos jumps
    // straight to 0x18388cca6, skipping the material removal call.
    {0x388cb68, "\x83\x7d\x97\x01\x0f\x84\x1d\x01\x00\x00\x48\x8b\x55\x67\x48\x8d\x4d\x0f"
                "\x45\x33\xc0\xe8\x62\xa8\x13\xfd\x48"sv,
                10, "\xe9\x2f\x01\x00\x00"sv},

    // ExecuteContributeBuilderResourcePlayerCommand (Danos infinite availability):
    // Seneschal ([rbp-0x69] == 1) takes jz 0x18388ca79 untouched; Danos jumps
    // back to mov r14d, 0x7fffffff (0x18388ca52) for the availability check.
    {0x388ca5a, "\x83\x7d\x97\x01\x48\x8b\x4d\x67\x74\x15\x41\xb1\x01\x48\x89\x5c\x24\x20"
                "\x4c\x8b\xc7\x48\x8b\xd6"sv,
                10, "\xeb\xec"sv},

    // VendorAPI.GetEnchantCost: return zero to both quote and payment.
    {0x3aae94d, "\x44\x0f\x43\xc2\x41\x8b\xc0\x48\x83\xc4\x20\x5b\xc3"sv, 4, "\x40\x33"sv},

    // GetInfuseGoldCost: the same screen also checks this price. Clear
    // the price (r8d) instead of the unused hidden argument (r9d) of
    // GetServiceGoldCost. The gem itself still has to exist and is socketed.
    {0x3aaeadd, "\x45\x8b\x80\x88\x00\x00\x00\x45\x33\xc9\x48\x83\xc4\x28\xe9\xcc\x00\x00\x00"sv,
                9, "\xc0"sv},

    // VendorItemUpgradeScreen.UpdateScreenData: allow empty wallet and
    // missing materials without changing the level limit or slot filters.
    {0x4ec82ec, "\x8b\x84\x24\x70\x02\x00\x00\x3b\x42\x10\x7c\x25\x45\x84\xed\x75\x20"sv,
                11, "\x00"sv},
    {0x4ec845e, "\xe8\x55\x26\xc5\xfb\x84\xc0\x74\x10\x48\x8b\x84\x24\x70\x02\x00\x00\xff\xc6"sv,
                8, "\x00"sv},

    // TryGetUpgradeAffordability: take its own free path after max-level check.
    {0x4ec7bf0, "\x41\xc6\x04\x24\x01\x40\x84\xed\x0f\x85\xbd\x00\x00\x00\x41\xbe\x20\x00\x00\x00"sv,
                9, "\x83"sv},

    // DanosProjectResourceSlot.SetNumbers: report required as available
    // only in this view. Keep contributed and required separate for the
    // original modal's min(available, required - contributed) clamp.
    {0x4e2f52e, "\x45\x8b\xf9\x45\x8b\xf0\x8b\xf2\x48\x8b\xf9\x75\x1f"sv, 2, "\xf8"sv}
}};

// Steam 27653031. Same order and journal bits as 36880. Only reuse a
// window when all surrounding instructions and the edit are identical.
inline constexpr Profile kBuild37072{0x7743000, 0x6b2d34ee, {
    kBuild36880.sites[0].Relocated(0x3c0563c), // RequestUpgradeItem

    // Danos: the previous edit would straddle a qword. Replace the entire
    // aligned five-byte argument store immediately before RemoveItemOfType.
    // Land on its normal success path; the Seneschal branches away earlier.
    {0x39e1856, "\x48\x8b\x4d\x67\x45\x8b\xce\x4c\x8b\xc0\x48\x89\x5c\x24\x28\x48\x8b\xd6"
                "\xc6\x44\x24\x20\x01\xe8\xee\x76\x21\x00\x84\xc0\x0f\x85\x00\x01\x00\x00"sv,
                18, "\xe9\x0d\x01\x00\x00"sv},

    // Also verify the original destination of the availability branch.
    {0x39e1726, "\x41\xbe\xff\xff\xff\x7f\xeb\x2d\x83\x7d\x97\x01\x48\x8b\x4d\x67"
                "\x74\x15\x41\xb1\x01\x48\x89\x5c\x24\x20\x4c\x8b\xc7\x48\x8b\xd6"sv,
                18, "\xeb\xec"sv},

    kBuild36880.sites[3].Relocated(0x3c035c5), // VendorAPI.GetEnchantCost
    kBuild36880.sites[4].Relocated(0x3c03755), // GetInfuseGoldCost

    // UpdateScreenData moved its stack local and the HasItemOfType call.
    {0x502ebf4, "\x8b\x84\x24\xb0\x02\x00\x00\x3b\x42\x10\x7c\x25\x45\x84\xed\x75\x20"sv,
                11, "\x00"sv},
    {0x502ed66, "\xe8\x45\xf6\xb7\xfb\x84\xc0\x74\x10\x48\x8b\x84\x24\xb0\x02\x00\x00\xff\xc6"sv,
                8, "\x00"sv},
    kBuild36880.sites[7].Relocated(0x502e4f8), // TryGetUpgradeAffordability
    kBuild36880.sites[8].Relocated(0x4f943c6)  // DanosProjectResourceSlot.SetNumbers
}};

// Steam 27657695 has the same image size as 27653031. The simulation
// methods moved by 0x160, the UI by 0x210. Verify the new relative call
// to InventoryAPI.HasItemOfType as part of the original window.
inline constexpr Profile kBuild37081{0x7743000, 0x6b2d75d3, {
    kBuild37072.sites[0].Relocated(0x3c0579c),
    kBuild37072.sites[1].Relocated(0x39e19b6),
    kBuild37072.sites[2].Relocated(0x39e1886),
    kBuild37072.sites[3].Relocated(0x3c03725),
    kBuild37072.sites[4].Relocated(0x3c038b5),
    kBuild37072.sites[5].Relocated(0x502ee04),
    {0x502ef76, "\xe8\x65\xf5\xb7\xfb\x84\xc0\x74\x10\x48\x8b\x84\x24\xb0\x02\x00\x00\xff\xc6"sv,
                8, "\x00"sv},
    kBuild37072.sites[7].Relocated(0x502e708),
    kBuild37072.sites[8].Relocated(0x4f945d6)
}};

inline constexpr const Profile* kProfiles[] = {&kBuild36880, &kBuild37072, &kBuild37081};

constexpr bool ValidProfile(const Profile& profile) {
    for (const Site& s : profile.sites) {
        if (!s.rva || s.original.size() > kWindow || s.offset + s.replacement.size() > s.original.size() ||
            s.rva + s.original.size() > profile.imageSize || s.replacement.empty() ||
            (s.rva + s.offset) % 8 + s.replacement.size() > 8) return false;
        for (const Site& other : profile.sites) {
            if (&s != &other && s.rva < other.rva + other.original.size() &&
                other.rva < s.rva + s.original.size()) return false;
        }
    }
    return true;
}
static_assert(ValidProfile(kBuild36880) && ValidProfile(kBuild37072) && ValidProfile(kBuild37081));

constexpr const Profile* ProfileForImage(uint32_t size, uint32_t stamp) {
    for (const auto* profile : kProfiles) {
        if (size == profile->imageSize && stamp == profile->timeStamp) return profile;
    }
    return nullptr;
}

inline const Profile* FindProfile(const ProcessMemory& proc, const ModuleInfo& module) {
    if (!module.base) return nullptr;
    bool knownSize = false;
    for (const auto* profile : kProfiles) knownSize |= module.size == profile->imageSize;
    if (!knownSize) return nullptr;
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    if (!proc.Read(module.base, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
        dos.e_lfanew <= 0 || dos.e_lfanew >= 4096 ||
        !proc.Read(module.base + dos.e_lfanew, nt) || nt.Signature != IMAGE_NT_SIGNATURE ||
        nt.FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        nt.FileHeader.SizeOfOptionalHeader != sizeof(IMAGE_OPTIONAL_HEADER64) ||
        nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        nt.OptionalHeader.SizeOfImage != module.size) return nullptr;
    return ProfileForImage(nt.OptionalHeader.SizeOfImage, nt.FileHeader.TimeDateStamp);
}

inline State Inspect(const auto& proc, uintptr_t base, const Site& s) {
    std::array<char, kWindow> bytes;
    if (!proc.ReadBytes(base + s.rva, bytes.data(), s.original.size())) return State::Unknown;
    std::string_view actual(bytes.data(), s.original.size());
    if (actual == s.original) return State::Original;
    const size_t end = s.offset + s.replacement.size();
    if (actual.substr(0, s.offset) == s.original.substr(0, s.offset) &&
        actual.substr(s.offset, s.replacement.size()) == s.replacement &&
        actual.substr(end) == s.original.substr(end)) return State::Free;
    return State::Unknown;
}

inline bool Profile::Matches(const auto& proc, uintptr_t base, State expected) const {
    for (const Site& site : sites)
        if (Inspect(proc, base, site) != expected) return false;
    return true;
}

// Only the writer publishes ownership. The guard reads it after handoff or
// owner death, even if it cannot read one of the game pages at that instant.
struct Journal {
    LONG mask;
    bool Publish(uint32_t value) {
        InterlockedExchange(&mask, static_cast<LONG>(value));
        return true;
    }
    uint32_t Read() { return static_cast<uint32_t>(InterlockedCompareExchange(&mask, 0, 0)); }
};
static_assert(kSiteCount <= 31);

// Only the worker thread owns a set of applied changes. A failed write,
// readback or cache flush never translates into an "enabled" snapshot.
class Changes {
    uint32_t owned_ = 0;
    // A pending restore belongs to the original image, even if the next
    // probe fails or the current session is already being retired.
    const Profile* profile_ = nullptr;
    uintptr_t base_ = 0;
    bool Publish(auto* journal) const {
        return !journal || journal->Publish(owned_);
    }

    static bool Write(const auto& proc, uintptr_t base, const Site& s, bool enable) {
        const uintptr_t address = base + s.rva + s.offset;
        const size_t size = s.replacement.size();
        const char* data = enable ? s.replacement.data() : s.original.data() + s.offset;
        return proc.WriteBytes(address, data, size) &&
               proc.FlushRemoteInstructionCache(address, size) &&
               Inspect(proc, base, s) == (enable ? State::Free : State::Original);
    }

public:
    bool Pending() const { return owned_ != 0; }

    static Changes FromJournal(Journal& journal, uintptr_t base, const Profile& profile) {
        Changes pending;
        pending.profile_ = &profile;
        pending.base_ = base;
        pending.owned_ = journal.Read() & ((1u << kSiteCount) - 1);
        return pending;
    }

    template<class Log = Journal>
    bool Enable(const auto& proc, uintptr_t base, const Profile& profile, Log* journal = nullptr) {
        if (Pending() || !base || !profile.Matches(proc, base, State::Original)) return false;
        profile_ = &profile;
        base_ = base;
        for (size_t i = 0; i < kSiteCount; ++i) {
            const Site& s = profile.sites[i];
            if (Inspect(proc, base, s) != State::Original) break;
            // Publish *before* the write. A terminated writer may not return
            // from WriteBytes, even when the bytes were already copied.
            owned_ |= 1u << i;
            if (!Publish(journal)) {
                owned_ &= ~(1u << i);
                break;
            }
            if (!Write(proc, base, s, true)) break;
            if (i + 1 == kSiteCount && profile.Matches(proc, base, State::Free)) return true;
        }
        Restore(proc, base, journal);
        return false;
    }

    template<class Log = Journal>
    bool Restore(const auto& proc, uintptr_t base, Log* journal = nullptr) {
        if (!Pending()) return true;
        if (!profile_ || !base || base != base_) return false;
        for (size_t i = kSiteCount; i-- > 0;) {
            if (!(owned_ & (1u << i))) continue;
            const Site& s = profile_->sites[i];
            const auto state = Inspect(proc, base, s);
            // Never overwrite a foreign change. Keep failed restores for retry.
            if ((state == State::Original &&
                 proc.FlushRemoteInstructionCache(base + s.rva + s.offset, s.replacement.size())) ||
                (state == State::Free && Write(proc, base, s, false))) {
                owned_ &= ~(1u << i);
                Publish(journal);
            }
        }
        return !Pending();
    }
};

} // namespace nrfw::upgrade_costs
