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
#include "upgrade_costs.hpp"

#include <cwchar>
#include <string>

namespace nrfw::upgrade_costs {

// F7 affects code shared by both frames. A killed trainer cannot run Stop().
// While F7 is active, a second copy of this same EXE waits on the owner's
// process handle. It cannot enable F7 or accept an address from the command line.
inline constexpr wchar_t kGuardArg[] = L"--watch-upgrade-costs ";

struct Signals {
    HANDLE ready = nullptr, done = nullptr, mapping = nullptr;
    Journal* journal = nullptr;
    bool Open(DWORD owner, bool create) {
        const auto name = L"Local\\NRFW_UpgradeCosts_" + std::to_wstring(owner);
        const auto get = [&](const wchar_t* suffix) {
            const auto key = name + suffix;
            if (!create) return OpenEventW(SYNCHRONIZE | EVENT_MODIFY_STATE, FALSE, key.c_str());
            HANDLE handle = CreateEventW(nullptr, TRUE, FALSE, key.c_str());
            if (handle && GetLastError() == ERROR_ALREADY_EXISTS) {
                CloseHandle(handle);
                return HANDLE{};
            }
            return handle;
        };
        ready = get(L"_ready");
        done = get(L"_done");
        if (!ready || !done) return false;
        const auto key = name + L"_journal";
        mapping = create
            ? CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Journal), key.c_str())
            : OpenFileMappingW(FILE_MAP_WRITE, FALSE, key.c_str());
        if (!mapping || (create && GetLastError() == ERROR_ALREADY_EXISTS)) return false;
        journal = static_cast<Journal*>(MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, sizeof(Journal)));
        if (create && journal) journal->Publish(0);
        return journal != nullptr;
    }
    void Close() {
        if (ready) CloseHandle(ready);
        if (done) CloseHandle(done);
        if (journal) UnmapViewOfFile(journal);
        if (mapping) CloseHandle(mapping);
        ready = done = mapping = nullptr;
        journal = nullptr;
    }
    ~Signals() { Close(); }
};

class Guard {
    Signals signals_;
    HANDLE watcher_ = nullptr;
    ULONGLONG started_ = 0;
public:
    Guard() = default;
    Guard(const Guard&) = delete;
    Guard& operator=(const Guard&) = delete;
    ~Guard() { Close(); }

    bool Alive() const { return watcher_ && WaitForSingleObject(watcher_, 0) == WAIT_TIMEOUT; }

    bool Ready() const {
        return Alive() && WaitForSingleObject(signals_.ready, 0) == WAIT_OBJECT_0;
    }
    bool TimedOut() const { return GetTickCount64() - started_ >= 3000; }
    Journal* Record() const { return signals_.journal; }

    void Close() {
        if (watcher_) {
            SetEvent(signals_.done);
            WaitForSingleObject(watcher_, 1000);
            CloseHandle(watcher_);
            watcher_ = nullptr;
        }
        signals_.Close();
    }

    // Return to the worker loop immediately. Only a subsequent, freshly
    // resolved world may authorize the first write after Ready().
    bool Launch(DWORD gamePid) {
        Close();
        wchar_t path[32768]{};
        const auto length = GetModuleFileNameW(nullptr, path, DWORD(std::size(path)));
        if (!length || length == std::size(path) || !signals_.Open(GetCurrentProcessId(), true)) return false;
        auto command = std::wstring(L"\"") + path + L"\" " + kGuardArg +
                       std::to_wstring(GetCurrentProcessId()) + L" " + std::to_wstring(gamePid);
        PROCESS_INFORMATION pi{};
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        if (!CreateProcessW(path, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                            nullptr, nullptr, &si, &pi)) return false;
        CloseHandle(pi.hThread);
        watcher_ = pi.hProcess;
        started_ = GetTickCount64();
        return true;
    }
};

// The guard starts before the first write. Refuse to adopt a patched image.
// After owner death, restore only known F7 windows changed since that check.
inline int Watch(DWORD ownerPid, DWORD gamePid, auto openGame) {
    Signals signals;
    if (!signals.Open(ownerPid, false)) return 1;
    HANDLE owner = OpenProcess(SYNCHRONIZE, FALSE, ownerPid);
    if (!owner) return 1;
    ProcessMemory proc;
    ModuleInfo module;
    const auto* profile = openGame(proc, gamePid, module) ? FindProfile(proc, module) : nullptr;
    if (!profile || !profile->Matches(proc, module.base, State::Original) || !SetEvent(signals.ready)) {
        CloseHandle(owner);
        return 1;
    }
    HANDLE wait[]{signals.done, owner};
    const auto result = WaitForMultipleObjects(2, wait, FALSE, INFINITE);
    CloseHandle(owner);
    // Also check on graceful shutdown. The worker's own game handle may
    // have become unusable before it could finish a requested restore.
    if ((result != WAIT_OBJECT_0 && result != WAIT_OBJECT_0 + 1) || !proc.IsProcessAlive()) return 0;
    Changes pending = Changes::FromJournal(*signals.journal, module.base, *profile);
    for (int i = 0; i < 10 && proc.IsProcessAlive(); ++i) {
        if (pending.Restore(proc, module.base, signals.journal)) return 0;
        Sleep(25);
    }
    return 2;
}

inline int RunGuard(const wchar_t* args) {
    DWORD owner = 0, game = 0;
    if (std::swscanf(args, L"--watch-upgrade-costs %lu %lu", &owner, &game) != 2) return 1;
    return Watch(owner, game, [](ProcessMemory& proc, DWORD pid, ModuleInfo& mod) {
        return proc.AttachByName(L"NoRestForTheWicked.exe") && pid == proc.Pid() &&
               proc.GetModuleInfo(L"GameAssembly.dll", mod);
    });
}

} // namespace nrfw::upgrade_costs
