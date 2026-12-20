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

#include "memory_engine.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace nrfw::upgrade_costs {

// Steam 27503322 / 36823 only. The check windows include the surrounding
// instructions. No signature scanning, generic vendor flag or on-disk edits.
// The settlement paths come first. Restore in reverse to close the UI first.
struct Site {
    uint32_t rva;
    std::string_view original;
    size_t offset;
    std::string_view replacement;
};

using namespace std::string_view_literals;
inline constexpr Site kSites[]{
    // VendorAPI.RequestUpgradeItem: TEST clears carry. SETAE supplies true
    // to TryUpgradeItem(ignoreCost), after vendor and ownership validation.
    {0x39eeb88, "\xf6\x80\xa8\x0c\x00\x00\x01\x48\x8d\x45\x28\x48\x89\x44\x24\x28"
                "\x48\x8d\x45\xf0\x41\x0f\x97\xc1\x48\x89\x44\x24\x20\xe8\x82\x0c\x00\x00"sv,
                22, "\x93"sv},

    // ExecuteContributeBuilderResourcePlayerCommand: use the saved source
    // [rbp-69h] (0 Danos, 1 Seneschal) XOR 1 as the local fee waiver.
    // Same instruction boundaries, one aligned eight-byte change. Both
    // availability and debit use [rbp-45h]. Contributions still run normally.
    {0x37cbd00, "\x44\x89\x7d\x97\x49\x8b\xcc\x8b\x80\xa8\x0c\x00\x00\x83\xe0\x01"
                "\x89\x45\xbb\x0f\x97\x45\x80\x41\x83\xff\x01\x0f\x94\x44\x24\x30"sv,
                8, "\x85\x97\xff\xff\xff\x83\xf0\x01"sv},

    // VendorAPI.GetEnchantCost: return zero to both quote and payment.
    {0x39ecbdd, "\x44\x0f\x43\xc2\x41\x8b\xc0\x48\x83\xc4\x20\x5b\xc3"sv, 4, "\x40\x33"sv},

    // GetInfuseGoldCost: the same screen also checks this price. Clear
    // the price (r8d) instead of the unused hidden argument (r9d) of
    // GetServiceGoldCost. The gem itself still has to exist and is socketed.
    {0x39ecd6d, "\x45\x8b\x80\x88\x00\x00\x00\x45\x33\xc9\x48\x83\xc4\x28\xe9\xcc\x00\x00\x00"sv,
                9, "\xc0"sv},

    // VendorItemUpgradeScreen.UpdateScreenData: allow empty wallet and
    // missing materials without changing the level limit or slot filters.
    {0x4df6e6c, "\x8b\x84\x24\x70\x02\x00\x00\x3b\x42\x10\x7c\x25\x45\x84\xed\x75\x20"sv,
                11, "\x00"sv},
    {0x4df6fde, "\xe8\xbd\x47\xfd\xfb\x84\xc0\x74\x10\x48\x8b\x84\x24\x70\x02\x00\x00\xff\xc6"sv,
                8, "\x00"sv},

    // TryGetUpgradeAffordability: take its own free path after max-level check.
    {0x4df6770, "\x41\xc6\x04\x24\x01\x40\x84\xed\x0f\x85\xbd\x00\x00\x00\x41\xbe\x20\x00\x00\x00"sv,
                9, "\x83"sv},

    // DanosProjectResourceSlot.SetNumbers: report required as available
    // only in this view. Keep contributed and required separate for the
    // original modal's min(available, required - contributed) clamp.
    {0x4d5f82a, "\x45\x8b\xf9\x45\x8b\xf0\x8b\xf2\x48\x8b\xf9\x75\x1f"sv, 2, "\xf8"sv}
};

inline constexpr uint32_t kImageSize = 0x74c7000;
inline constexpr uint32_t kTimeStamp = 0x6b251b38;
inline constexpr size_t kWindow = 40;
static_assert([] {
    for (const Site& s : kSites) {
        if (s.original.size() > kWindow || s.offset + s.replacement.size() > s.original.size() ||
            s.rva + s.original.size() > kImageSize || s.replacement.empty() ||
            (s.rva + s.offset) % 8 + s.replacement.size() > 8) return false;
    }
    return true;
}());

inline bool IsSupportedImage(const ProcessMemory& proc, const ModuleInfo& module) {
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    return module.size == kImageSize && proc.Read(module.base, dos) &&
           dos.e_magic == IMAGE_DOS_SIGNATURE && dos.e_lfanew > 0 && dos.e_lfanew < 4096 &&
           proc.Read(module.base + dos.e_lfanew, nt) && nt.Signature == IMAGE_NT_SIGNATURE &&
           nt.FileHeader.Machine == IMAGE_FILE_MACHINE_AMD64 &&
           nt.FileHeader.SizeOfOptionalHeader == sizeof(IMAGE_OPTIONAL_HEADER64) &&
           nt.OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC &&
           nt.OptionalHeader.SizeOfImage == kImageSize && nt.FileHeader.TimeDateStamp == kTimeStamp;
}

enum class State { Original, Free, Unknown };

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
static_assert(std::size(kSites) <= 31);

// Only the worker thread owns a set of applied changes. A failed write,
// readback or cache flush never translates into an "enabled" snapshot.
class Changes {
    uint32_t owned_ = 0;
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

    static Changes FromJournal(Journal& journal) {
        Changes pending;
        pending.owned_ = journal.Read() & ((1u << std::size(kSites)) - 1);
        return pending;
    }

    static bool Matches(const auto& proc, uintptr_t base, State expected) {
        for (const Site& site : kSites)
            if (Inspect(proc, base, site) != expected) return false;
        return true;
    }

    template<class Log = Journal>
    bool Enable(const auto& proc, uintptr_t base, Log* journal = nullptr) {
        if (Pending() || !Matches(proc, base, State::Original)) return false;
        for (size_t i = 0; i < std::size(kSites); ++i) {
            const Site& s = kSites[i];
            if (Inspect(proc, base, s) != State::Original) break;
            // Publish *before* the write. A terminated writer may not return
            // from WriteBytes, even when the bytes were already copied.
            owned_ |= 1u << i;
            if (!Publish(journal)) {
                owned_ &= ~(1u << i);
                break;
            }
            if (!Write(proc, base, s, true)) break;
            if (i + 1 == std::size(kSites) && Matches(proc, base, State::Free)) return true;
        }
        Restore(proc, base, journal);
        return false;
    }

    template<class Log = Journal>
    bool Restore(const auto& proc, uintptr_t base, Log* journal = nullptr) {
        for (size_t i = std::size(kSites); i-- > 0;) {
            if (!(owned_ & (1u << i))) continue;
            const Site& s = kSites[i];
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
