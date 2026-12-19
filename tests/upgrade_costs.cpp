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
// Run from the repo root with Zig on Windows. See docs/free-upgrades.md.
// This process owns the fixture. No process discovery, game, or game files.
#include "../src/memory_engine.cpp"
#include <cstdio>
#include <cstdlib>
using namespace nrfw;
using namespace nrfw::upgrade_costs;

namespace {
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL at %d: %s (Win32 %lu)\n", \
    __LINE__, #x, GetLastError()); std::exit(1); } } while (false)

// Fail any single write, readback or flush in turn.
struct Faults {
    const ProcessMemory& memory;
    int failWrite = -1, failFlush = -1, failVerify = -1;
    mutable int writes = 0;
    mutable bool verify = false;
    bool ReadBytes(uintptr_t a, void* out, size_t n) const {
        if (verify) {
            verify = false;
            if (writes == failVerify) return false;
        }
        return memory.ReadBytes(a, out, n);
    }
    bool WriteBytes(uintptr_t a, const void* in, size_t n) const {
        verify = true;
        return ++writes != failWrite && memory.WriteBytes(a, in, n);
    }
    bool FlushRemoteInstructionCache(uintptr_t a, size_t n) const {
        return writes != failFlush && memory.FlushRemoteInstructionCache(a, n);
    }
};

struct Image {
    HANDLE mapping = nullptr;
    uint8_t* data = nullptr;
    uintptr_t base = 0;
    static std::wstring Name(DWORD id) { return L"Local\\NRFW_TestImage_F7_" + std::to_wstring(id); }

    explicit Image(DWORD host = 0) {
        mapping = host ? OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, Name(host).c_str()) :
            CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE | SEC_RESERVE, 0,
                               kImageSize, Name(GetCurrentProcessId()).c_str());
        CHECK(mapping);
        data = static_cast<uint8_t*>(MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, kImageSize));
        base = uintptr_t(data);
        CHECK(data);
        if (host) return;
        CHECK(data && VirtualAlloc(data, 4096, MEM_COMMIT, PAGE_READWRITE));
        auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(data);
        dos->e_magic = IMAGE_DOS_SIGNATURE;
        dos->e_lfanew = 0x100;
        auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(data + dos->e_lfanew);
        nt->Signature = IMAGE_NT_SIGNATURE;
        nt->FileHeader.Machine = IMAGE_FILE_MACHINE_AMD64;
        nt->FileHeader.TimeDateStamp = kTimeStamp;
        nt->FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER64);
        nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
        nt->OptionalHeader.SizeOfImage = kImageSize;
        for (const auto& s : kSites) {
            auto address = data + s.rva;
            CHECK(VirtualAlloc(address, s.original.size(), MEM_COMMIT, PAGE_READWRITE));
            std::memcpy(address, s.original.data(), s.original.size());
        }
    }
    ~Image() { UnmapViewOfFile(data); CloseHandle(mapping); }
};

void Transactions(const ProcessMemory& proc) {
    // Mirror private RX game pages. The fixture never executes them.
    auto* image = static_cast<uint8_t*>(VirtualAlloc(nullptr, kImageSize, MEM_RESERVE, PAGE_NOACCESS));
    CHECK(image);
    const auto base = uintptr_t(image);
    for (const auto& s : kSites) {
        CHECK(VirtualAlloc(image + s.rva, s.original.size(), MEM_COMMIT, PAGE_READWRITE));
        std::memcpy(image + s.rva, s.original.data(), s.original.size());
    }
    DWORD old;
    for (const auto& s : kSites)
        CHECK(VirtualProtect(image + s.rva, s.original.size(), PAGE_EXECUTE_READ, &old));
    Changes edits;
    for (int i = 1; i <= int(std::size(kSites)); ++i) {
        for (const auto& fail : {Faults{proc, i}, Faults{proc, -1, i}, Faults{proc, -1, -1, i}}) {
            CHECK(!edits.Enable(fail, base));
            CHECK(!edits.Pending());
            CHECK(Changes::Matches(proc, base, State::Original));
        }
    }
    // Failure of any restore step must retain ownership until a successful retry.
    for (int i = 1; i <= int(std::size(kSites)); ++i) {
        for (const auto& fail : {Faults{proc, i}, Faults{proc, -1, i}, Faults{proc, -1, -1, i}}) {
            Journal journal{};
            CHECK(edits.Enable(proc, base, &journal));
            CHECK(!edits.Restore(fail, base, &journal));
            CHECK(journal.Read() == (1u << (std::size(kSites) - i)));
            CHECK(edits.Restore(proc, base, &journal));
            CHECK(!journal.Read() && Changes::Matches(proc, base, State::Original));
        }
    }
    const auto& s = kSites[2];
    const uintptr_t pos = base + s.rva;
    CHECK(proc.Write(pos, uint8_t(0xff)));
    Faults counted{proc};
    CHECK(!edits.Enable(counted, base) && counted.writes == 0);
    CHECK(proc.Write(pos, s.original[0]));
    CHECK(edits.Enable(proc, base));
    CHECK(!edits.Enable(proc, base));
    CHECK(Changes::Matches(proc, base, State::Free));
    CHECK(proc.Write(pos, uint8_t(0xff)));
    CHECK(!edits.Restore(proc, base) && edits.Pending());
    uint8_t found = 0;
    CHECK(proc.Read(pos, found) && found == 0xff);
    CHECK(proc.Write(pos, s.original[0]));
    CHECK(edits.Restore(proc, base));
    CHECK(edits.Enable(proc, base));
    CHECK(!edits.Restore(Faults{proc, 3}, base));
    CHECK(edits.Pending() && edits.Restore(proc, base));
    CHECK(Changes::Matches(proc, base, State::Original));
    for (const auto& site : kSites) {
        MEMORY_BASIC_INFORMATION mbi{};
        CHECK(VirtualQuery(reinterpret_cast<void*>(base + site.rva), &mbi, sizeof(mbi)));
        CHECK(mbi.Protect == PAGE_EXECUTE_READ);
    }
    VirtualFree(image, 0, MEM_RELEASE);
    std::puts("PASS verified apply, mismatch refusal, failure rollback, retry, foreign bytes and RX pages");
}

struct Realm {
    alignas(8) uint8_t session[0x458]{}, quantum[0x110]{}, network[0x20]{};
    alignas(8) uint8_t verified[0x358]{}, predicted[0x358]{};
    struct Hero { EntityRef ref{1, INT32_MIN + 7}; uint8_t data[0xCD8]{}; } hero;
    uint16_t lookup[2]{0xFFFF, 0};
    uintptr_t block = uintptr_t(&hero);
    SparseSetRaw sets[2]{};
    ActiveWorldContext world{};

    template<typename T> static void put(void* address, T x) { std::memcpy(address, &x, sizeof(x)); }
    explicit Realm(TrainerEngine::Impl& engine) {
        auto& set = sets[1];
        set.componentId = 1;
        set.count = 1;
        set.componentStride = sizeof(hero.data);
        set.denseBlockCapacity = set.denseBlockArrayCount = 1;
        set.denseBlockOffset = 8;
        set.lookupPtr = uintptr_t(lookup);
        set.denseBlockArray = uintptr_t(&block);
        world.session = uintptr_t(session);
        world.quantum = uintptr_t(quantum);
        world.access = WorldAccess::Local;
        world.game = uintptr_t(this);
        world.verifiedFrame = uintptr_t(verified);
        world.predictedFrame = uintptr_t(predicted);
        world.hero = hero.ref;
        for (auto* ecs : {&world.verEcs, &world.predEcs}) {
            ecs->heroValid = true;
            ecs->hero = hero.ref;
            ecs->heroMaskWords[0] = 2;
            ecs->heroMaskWordCount = 1;
            ecs->ssLen = 2;
            ecs->pSparseSets = uintptr_t(sets);
        }
        engine.compIds.hero = 1;
        engine.localNetworkClass = uintptr_t(network);
        put(session + kOffSessionState, kSessionStateRunning);
        put(session + kOffSessionInsertedPlayer, uint8_t(1));
        put(session + kOffSessionGame, world.game);
        put(session + 0x2B4, 1);
        put(session + 0x450, quantum);
        put(quantum + 0x90, 1);
        put(quantum + 0x108, world.game);
        put(quantum + 0x48, network);
        put(network, network);
        put(network + 0x18, quantum);
        put(verified + kOffFrameActivePlayers, 1);
        put(predicted + kOffFrameActivePlayers, 1);
    }
};

void WaitReady(Guard& guard) {
    while (guard.Alive() && !guard.TimedOut() && !guard.Ready()) Sleep(5);
    CHECK(guard.Ready());
}

void Lifecycle(TrainerEngine& trainer, Image& image) {
    auto& e = *trainer.impl_;
    LiveSnapshot snap{};
    Realm realm(e);
    e.running = true;
    e.realmRevision = e.writableRevision = 17;
    CHECK(!trainer.SetFreeUpgrades(16, true));
    auto tick = [&] { e.UpdateUpgradeCosts(&realm.world, snap); };
    auto enable = [&] {
        e.upgrades.lastProbe = 0;
        tick();
        CHECK(snap.freeUpgradesAvailable && !snap.freeUpgrades);
        CHECK(trainer.SetFreeUpgrades(17, true));
        tick();
        CHECK(!snap.freeUpgrades && snap.freeUpgradesStarting);
        CHECK(e.HasAnyActiveOrPendingToggle());
        CHECK(Changes::Matches(e.proc, image.base, State::Original));
        WaitReady(e.upgradeGuard);
        tick();
        CHECK(!snap.freeUpgradesStarting && e.HasAnyActiveOrPendingToggle());
        CHECK(snap.freeUpgrades && Changes::Matches(e.proc, image.base, State::Free));
    };
    auto restored = [&] {
        CHECK(!snap.freeUpgrades && Changes::Matches(e.proc, image.base, State::Original));
    };
    CHECK(!snap.freeUpgrades && !snap.freeUpgradesAvailable);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(image.data + 0x100);
    CHECK(IsSupportedImage(e.proc, e.gameAssembly));
    nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR32_MAGIC;
    CHECK(!IsSupportedImage(e.proc, e.gameAssembly));
    nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    --nt->FileHeader.SizeOfOptionalHeader;
    CHECK(!IsSupportedImage(e.proc, e.gameAssembly));
    ++nt->FileHeader.SizeOfOptionalHeader;
    --nt->FileHeader.TimeDateStamp;
    CHECK(!IsSupportedImage(e.proc, e.gameAssembly));
    ++nt->FileHeader.TimeDateStamp;
    --e.gameAssembly.size;
    tick();
    CHECK(!snap.freeUpgradesAvailable);
    ++e.gameAssembly.size;
    e.upgrades.lastProbe = 0;
    tick();
    CHECK(trainer.SetFreeUpgrades(17, true));
    tick();
    WaitReady(e.upgradeGuard);
    // A different valid realm appears before the guard is ready. The old
    // realm's data remains readable, so checking it again would not suffice.
    Realm newRealm(e);
    e.UpdateUpgradeCosts(&newRealm.world, snap);
    restored();
    CHECK(!snap.freeUpgradesStarting && !e.upgradeGuard.Alive());
    e.localNetworkClass = uintptr_t(realm.network);
    tick();
    CHECK(trainer.SetFreeUpgrades(17, true));
    tick();
    CHECK(snap.freeUpgradesStarting);
    CHECK(trainer.SetFreeUpgrades(17, false));
    tick();
    restored();
    CHECK(!snap.freeUpgradesStarting && !e.HasAnyActiveOrPendingToggle());
    enable();
    CHECK(trainer.SetFreeUpgrades(17, false));
    tick();
    restored();
    CHECK(trainer.SetFreeUpgrades(17, true));
    tick();
    WaitReady(e.upgradeGuard);
    e.upgradeGuard.started_ -= 3001;
    tick();
    restored();
    CHECK(!snap.freeUpgradesStarting && !e.upgradeGuard.Alive());
    enable();
    // Simulate loss of the guard while the owner is still running.
    CHECK(TerminateProcess(e.upgradeGuard.watcher_, 42));
    CHECK(WaitForSingleObject(e.upgradeGuard.watcher_, 3000) == WAIT_OBJECT_0);
    tick();
    restored();
    enable();
    const auto& s = kSites[3];
    image.data[s.rva] ^= 0x40;
    tick();
    CHECK(!snap.freeUpgrades && !snap.freeUpgradesAvailable && snap.freeUpgradesRestorePending);
    CHECK(e.HasAnyActiveOrPendingToggle());
    CHECK(e.upgradeGuard.Record()->Read() == (1u << 3));
    image.data[s.rva] ^= 0x40;
    tick();
    restored();
    CHECK(!snap.freeUpgradesRestorePending && !e.HasAnyActiveOrPendingToggle());
    enable();
    CHECK(trainer.SetFreeUpgrades(17, false));
    tick();
    restored();
    enable();
    realm.quantum[0x90] = 2; // non-local transport
    tick();
    restored();
    realm.quantum[0x90] = 1;
    enable();
    realm.network[0] ^= 1; // unknown network class
    tick();
    restored();
    realm.network[0] ^= 1;
    enable();
    realm.session[0x2B4] = 2; // shared, even though there is one player
    tick();
    restored();
    CHECK(!snap.freeUpgradesAvailable);
    realm.session[0x2B4] = 1;
    enable();
    realm.session[kOffSessionInsertedPlayer] = 0;
    tick();
    restored();
    realm.session[kOffSessionInsertedPlayer] = 1;
    enable();
    realm.session[0x3D0] = 1;
    tick();
    restored();
    realm.session[0x3D0] = 0;
    enable();
    realm.predicted[kOffFrameActivePlayers] = 3;
    tick();
    restored();
    realm.predicted[kOffFrameActivePlayers] = 1;
    enable();
    realm.hero.data[0xCA8] = 1;
    tick();
    restored();
    CHECK(realm.hero.data[0xCA8] == 1);
    realm.hero.data[0xCA8] = 0;
    enable();
    e.UpdateUpgradeCosts(nullptr, snap);
    restored();
    CHECK(!snap.freeUpgradesAvailable);
    CHECK(trainer.SetFreeUpgrades(17, true));
    tick();
    restored();
    enable();
    ++realm.world.hero.version;
    tick();
    restored();
    realm.world.hero = realm.hero.ref;
    enable();
    e.stopRequested.store(true);
    e.WorkerLoop(); // exit with the fixture still alive
    e.running = false;
    for (const auto& s : kSites)
        CHECK(!std::memcmp(image.data + s.rva, s.original.data(), s.original.size()));
    std::puts("PASS default off, unsupported version, toggle, mixed frames, realm change, hero change and exit");
}
void Self(ProcessMemory& memory) {
    memory.pid_ = GetCurrentProcessId();
    memory.moonknightVenompoolProcessHandle_ = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION |
        PROCESS_VM_READ | PROCESS_VM_WRITE | SYNCHRONIZE, FALSE, memory.pid_);
    CHECK(memory.IsAttached());
}

// Pause inside WriteBytes, before its caller can verify the write.
struct PausingWriter {
    const ProcessMemory& proc;
    int pauseAt;
    mutable int writes = 0;
    bool ReadBytes(uintptr_t addr, void* out, size_t n) const { return proc.ReadBytes(addr, out, n); }
    bool FlushRemoteInstructionCache(uintptr_t addr, size_t n) const {
        return proc.FlushRemoteInstructionCache(addr, n);
    }
    bool WriteBytes(uintptr_t addr, const void* in, size_t n) const {
        if (!proc.WriteBytes(addr, in, n)) return false;
        if (++writes == pauseAt) Sleep(10000);
        return true;
    }
};

void ForcedExit(const ProcessMemory& memory, const Image& image, int pauseAt) {
    wchar_t path[MAX_PATH]{};
    CHECK(GetModuleFileNameW(nullptr, path, MAX_PATH));
    auto cmd = std::wstring(L"\"") + path + L"\" --test-writer " +
               std::to_wstring(GetCurrentProcessId()) + L" " + std::to_wstring(pauseAt);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    CHECK(CreateProcessW(path, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                         nullptr, nullptr, &si, &pi));
    CloseHandle(pi.hThread);
    ScopedHandle child(pi.hProcess);
    const auto reached = [&] {
        return Inspect(memory, image.base, kSites[pauseAt - 1]) == State::Free;
    };
    for (int i = 0; i < 500 && !reached(); ++i) Sleep(10);
    CHECK(reached());
    for (int i = pauseAt; i < int(std::size(kSites)); ++i)
        CHECK(Inspect(memory, image.base, kSites[i]) == State::Original);
    CHECK(TerminateProcess(child.h, 42));
    CHECK(WaitForSingleObject(child.h, 5000) == WAIT_OBJECT_0);
    for (int i = 0; i < 200 && !Changes::Matches(memory, image.base, State::Original); ++i) Sleep(10);
    CHECK(Changes::Matches(memory, image.base, State::Original));
}
} // namespace

int main(int argc, char** argv) {
    if (argc == 4 && std::string_view(argv[1]) == "--watch-upgrade-costs") {
        DWORD host = std::strtoul(argv[3], nullptr, 10);
        Image image(host);
        return Watch(std::strtoul(argv[2], nullptr, 10), host, [&](ProcessMemory& p, DWORD, ModuleInfo& mod) {
            Self(p);
            mod = {image.base, kImageSize, L"fixture"};
            return true;
        });
    }
    if (argc == 4 && std::string_view(argv[1]) == "--test-writer") {
        DWORD host = std::strtoul(argv[2], nullptr, 10);
        Image image(host);
        ProcessMemory p;
        Self(p);
        Guard guard;
        Changes changes;
        CHECK(guard.Launch(host));
        WaitReady(guard);
        CHECK(changes.Enable(PausingWriter{p, std::atoi(argv[3])}, image.base, guard.Record()));
        Sleep(10000);
        return 2;
    }
    Image image;
    TrainerEngine trainer;
    auto& e = *trainer.impl_;
    e.gameAssembly = {image.base, kImageSize, L"fixture"};
    Self(e.proc);
    Transactions(e.proc);
    // Simulate the guard's first read hitting a transient I/O failure.
    {
        Journal journal{};
        Changes writer;
        CHECK(writer.Enable(e.proc, image.base, &journal));
        CHECK(journal.Read() == (1u << std::size(kSites)) - 1);
        Faults failFirst{e.proc};
        failFirst.verify = true;
        failFirst.failVerify = 0;
        Changes recovered = Changes::FromJournal(journal);
        CHECK(!recovered.Restore(failFirst, image.base, &journal));
        CHECK(journal.Read() == (1u << (std::size(kSites) - 1)));
        CHECK(recovered.Restore(e.proc, image.base, &journal));
        CHECK(!journal.Read() && Changes::Matches(e.proc, image.base, State::Original));
    }
    {
        Guard idle;
        CHECK(idle.Launch(GetCurrentProcessId()));
        WaitReady(idle);
        const auto& s = kSites[0];
        CHECK(e.proc.WriteBytes(image.base + s.rva + s.offset, s.replacement.data(), s.replacement.size()));
        idle.Close();
        CHECK(Inspect(e.proc, image.base, s) == State::Free);
        std::puts("PASS guard retries transient read failure and preserves unowned identical edits");
        std::memcpy(image.data+s.rva, s.original.data(), s.original.size());
    }
    for (int n = 1; n <= int(std::size(kSites)); ++n) ForcedExit(e.proc, image, n);
    std::puts("PASS forced exit during every one of the eight writes restores the full image");
    Lifecycle(trainer, image);
}
