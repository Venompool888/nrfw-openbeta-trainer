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

#include "moonknight_venompool_provenance.hpp"
#include "trainer_api.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <type_traits>
#include <vector>

namespace nrfw {

struct ModuleInfo {
    uintptr_t base = 0;
    uint32_t size = 0;
    std::wstring path;
};

struct AttachDiagnostics {
    AttachError error = AttachError::ProcessNotFound;
    uint32_t lastWin32Error = 0;
    uint32_t candidatePidCount = 0;
    uint32_t blockedPid = 0;
    bool processElevated = false;
    bool seDebugEnabled = false;
    bool unityWindowFound = false;
    std::wstring discoveredExeName;
    std::wstring detailZh;
    std::wstring detailEn;
};

// Pure external process memory helper using OpenProcess + ReadProcessMemory / WriteProcessMemory.
// Strictly RAII: owns HANDLE and closes it on Detach() and destruction.
class ProcessMemory {
public:
    ProcessMemory() = default;
    ~ProcessMemory() { Detach(); }

    ProcessMemory(const ProcessMemory&) = delete;
    ProcessMemory& operator=(const ProcessMemory&) = delete;

    // Best-effort enables SeDebugPrivilege and detects TokenElevation (cached per process).
    bool EnsurePrivilegeState();

    // Finds a running process by executable filename (case-insensitive) and opens it.
    bool AttachByName(const wchar_t* processName);

    // Closes the open handle and clears cached process info.
    void Detach();

    void ResetAttachDiagnostics();
    void SetAttachDiagnostic(
        AttachError error,
        uint32_t win32Error,
        uint32_t blockedPid,
        std::wstring detailZh,
        std::wstring detailEn);

    const AttachDiagnostics& LastAttachDiagnostics() const noexcept { return lastAttachDiag_; }
    bool IsProcessElevated() const noexcept { return processElevated_; }
    bool IsSeDebugEnabled() const noexcept { return seDebugEnabled_; }

    bool IsAttached() const noexcept { return moonknightVenompoolProcessHandle_ != nullptr; }
    bool IsProcessAlive() const;

    uint32_t Pid() const noexcept { return pid_; }
    const std::wstring& ExeDir() const noexcept { return exeDir_; }

    // Locates a loaded module (e.g. L"GameAssembly.dll") inside the attached process.
    bool GetModuleInfo(const wchar_t* moduleName, ModuleInfo& out, uint32_t* outWin32Error = nullptr) const;

    static constexpr bool IsValidUserAddress(uintptr_t addr) noexcept {
        return addr >= 0x10000ULL && addr < 0x00007FFFFFFFFFFFULL;
    }

    bool ReadBytes(uintptr_t address, void* buffer, size_t size) const;
    bool WriteBytes(uintptr_t address, const void* buffer, size_t size) const;

    template <typename T>
    bool Read(uintptr_t address, T& out) const {
        static_assert(std::is_trivially_copyable_v<T>, "T must be trivially copyable");
        return ReadBytes(address, &out, sizeof(T));
    }

    template <typename T>
    bool Write(uintptr_t address, const T& value) const {
        static_assert(std::is_trivially_copyable_v<T>, "T must be trivially copyable");
        return WriteBytes(address, &value, sizeof(T));
    }

    bool ReadPointer(uintptr_t address, uintptr_t& out) const {
        uint64_t val = 0;
        if (!Read<uint64_t>(address, val)) {
            return false;
        }
        out = static_cast<uintptr_t>(val);
        return true;
    }

    // Reads a null-terminated UTF-8/ASCII string up to maxLen bytes.
    bool ReadCString(uintptr_t address, std::string& out, size_t maxLen = 256) const;

    // Reads a remote module image into a local buffer (for AoB/PE inspection without injection).
    bool ReadModuleImage(const ModuleInfo& mod, std::vector<uint8_t>& out) const;

    // Remote virtual memory helpers for W^X simulation bridge allocation & cleanup.
    uintptr_t AllocRemoteMemory(size_t size, DWORD protect) const;
    bool FreeRemoteMemory(uintptr_t addr) const;
    bool ProtectRemoteMemory(uintptr_t addr, size_t size, DWORD newProtect, DWORD* oldProtect = nullptr) const;
    bool FlushRemoteInstructionCache(uintptr_t addr, size_t size) const;

private:
    HANDLE moonknightVenompoolProcessHandle_ = nullptr;
    uint32_t pid_ = 0;
    std::wstring exeDir_;
    bool privilegesInitialized_ = false;
    bool processElevated_ = false;
    bool seDebugEnabled_ = false;
    AttachDiagnostics lastAttachDiag_{};
};

// Quantum FP (signed Q48.16 fixed-point, RawValue / 65536.0)
inline constexpr int64_t kFpOne = 65536LL;

inline float FpRawToFloat(int64_t raw) noexcept {
    return static_cast<float>(static_cast<double>(raw) / 65536.0);
}

inline int64_t FloatToFpRaw(float value) noexcept {
    return static_cast<int64_t>(static_cast<double>(value) * 65536.0);
}

// The 24 playable Open Beta character class IDs (from open beta/diff/classes.tsv).
inline constexpr int32_t kPlayableOpenBetaClassIds[] = {
    1,  // Marauder (掠夺者)
    2,  // Cutthroat (割喉者)
    3,  // Fencer (剑斗士)
    4,  // Cleric (牧师)
    7,  // Pyromancer (炎术师)
    8,  // Frost Mage (冰霜法师)
    9,  // Storm Bringer (驭雷者)
    10, // Brute (蛮兵)
    11, // Guardian (守护者)
    12, // Paladin (圣骑士)
    15, // Assassin (刺客)
    16, // Wraith (幽魂)
    17, // Dragoon (龙骑兵)
    21, // Berserker (狂战士)
    22, // Barbarian (野蛮人)
    24, // Archer (弓箭手)
    25, // Rogue (游侠)
    27, // Sentinel (哨兵)
    29, // Warlord (军阀)
    30, // Knight (骑士)
    31, // Crusader (圣战骑士)
    34, // Harbinger (预言者)
    37, // Monk (僧人)
    40, // Plaguebearer (瘟疫使者)
};

} // namespace nrfw
