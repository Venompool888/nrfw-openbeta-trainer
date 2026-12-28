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
    const Profile& profile;
    static std::wstring Name(DWORD id) { return L"Local\\NRFW_TestImage_F7_" + std::to_wstring(id); }

    // The two hotfixes share an image size. The production guard still
    // has to verify the complete PE and all windows independently.
    static const Profile& FixtureBuild(const uint8_t* data) {
        CHECK(data);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(data + 0x100);
        const auto* profile = ProfileForImage(nt->OptionalHeader.SizeOfImage, nt->FileHeader.TimeDateStamp);
        CHECK(profile);
        return *profile;
    }
    explicit Image(DWORD host)
        : mapping(OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, Name(host).c_str())),
          data(static_cast<uint8_t*>(MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, 0))),
          base(uintptr_t(data)), profile(FixtureBuild(data)) {}

    explicit Image(const Profile& build) : profile(build) {
        mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE | SEC_RESERVE, 0,
                                     profile.imageSize, Name(GetCurrentProcessId()).c_str());
        CHECK(mapping);
        data = static_cast<uint8_t*>(MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, profile.imageSize));
        base = uintptr_t(data);
        CHECK(data);
        CHECK(data && VirtualAlloc(data, 4096, MEM_COMMIT, PAGE_READWRITE));
        auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(data);
        dos->e_magic = IMAGE_DOS_SIGNATURE;
        dos->e_lfanew = 0x100;
        auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(data + dos->e_lfanew);
        nt->Signature = IMAGE_NT_SIGNATURE;
        nt->FileHeader.Machine = IMAGE_FILE_MACHINE_AMD64;
        nt->FileHeader.TimeDateStamp = profile.timeStamp;
        nt->FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER64);
        nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
        nt->OptionalHeader.SizeOfImage = profile.imageSize;
        for (const auto& s : profile.sites) {
            auto address = data + s.rva;
            CHECK(VirtualAlloc(address, s.original.size(), MEM_COMMIT, PAGE_READWRITE));
            std::memcpy(address, s.original.data(), s.original.size());
        }
    }
    ~Image() { UnmapViewOfFile(data); CloseHandle(mapping); }
};

void Transactions(const ProcessMemory& proc, const Profile& profile) {
    // Mirror private RX game pages. The fixture never executes them.
    auto* image = static_cast<uint8_t*>(VirtualAlloc(nullptr, profile.imageSize, MEM_RESERVE, PAGE_NOACCESS));
    CHECK(image);
    const auto base = uintptr_t(image);
    for (const auto& s : profile.sites) {
        CHECK(VirtualAlloc(image + s.rva, s.original.size(), MEM_COMMIT, PAGE_READWRITE));
        std::memcpy(image + s.rva, s.original.data(), s.original.size());
    }
    DWORD old;
    for (const auto& s : profile.sites)
        CHECK(VirtualProtect(image + s.rva, s.original.size(), PAGE_EXECUTE_READ, &old));
    Changes edits;
    for (int i = 1; i <= int(kSiteCount); ++i) {
        for (const auto& fail : {Faults{proc, i}, Faults{proc, -1, i}, Faults{proc, -1, -1, i}}) {
            CHECK(!edits.Enable(fail, base, profile));
            CHECK(!edits.Pending());
            CHECK(profile.Matches(proc, base, State::Original));
        }
    }
    // Failure of any restore step must retain ownership until a successful retry.
    for (int i = 1; i <= int(kSiteCount); ++i) {
        for (const auto& fail : {Faults{proc, i}, Faults{proc, -1, i}, Faults{proc, -1, -1, i}}) {
            Journal journal{};
            CHECK(edits.Enable(proc, base, profile, &journal));
            CHECK(!edits.Restore(fail, base, &journal));
            CHECK(journal.Read() == (1u << (kSiteCount - i)));
            CHECK(edits.Restore(proc, base, &journal));
            CHECK(!journal.Read() && profile.Matches(proc, base, State::Original));
        }
    }
    for (const auto& site : profile.sites) {
        const auto address = base + site.rva;
        CHECK(proc.Write(address, uint8_t(site.original[0] ^ 0x40)));
        Faults counted{proc};
        CHECK(!edits.Enable(counted, base, profile) && counted.writes == 0 && !edits.Pending());
        CHECK(proc.Write(address, site.original[0]));
    }
    const auto& s = profile.sites[2];
    const uintptr_t pos = base + s.rva;
    CHECK(edits.Enable(proc, base, profile));
    CHECK(!edits.Enable(proc, base, profile));
    CHECK(!edits.Restore(proc, base + 8) && edits.Pending());
    CHECK(profile.Matches(proc, base, State::Free));
    CHECK(proc.Write(pos, uint8_t(0xff)));
    CHECK(!edits.Restore(proc, base) && edits.Pending());
    uint8_t found = 0;
    CHECK(proc.Read(pos, found) && found == 0xff);
    CHECK(proc.Write(pos, s.original[0]));
    CHECK(edits.Restore(proc, base));
    CHECK(edits.Enable(proc, base, profile));
    CHECK(!edits.Restore(Faults{proc, 3}, base));
    CHECK(edits.Pending() && edits.Restore(proc, base));
    CHECK(profile.Matches(proc, base, State::Original));
    for (const auto& site : profile.sites) {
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
        set.denseBlockSize = sizeof(hero);
        set.count = 1;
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

using Update = void (*)(void*, void*, void*);
void Original(void*, void*, void*) {}

// Only the parent owns the simulated world. The writer can see the parent
// through a test-only inherited handle. No game discovery or real trading.
bool AttachCostFixture(TrainerEngine::Impl& e) {
    const auto host = e.proc.Pid();
    return e.InstallBridgeForSession(nullptr, [&] {
        return host && GetProcessId(e.proc.moonknightVenompoolProcessHandle_) == host && e.CanWork();
    });
}

struct Simulation {
    Update slot = &Original;
    uintptr_t lookup = uintptr_t(&Original), lookupSlot = uintptr_t(&lookup);
    uintptr_t assetClass[24]{};
    ActiveWorldContext world;
    uintptr_t network, base;
    uint32_t imageSize;

    Simulation(const Realm& realm, const Image& image)
        : world(realm.world), network(uintptr_t(realm.network)), base(image.base), imageSize(image.profile.imageSize) {
        assetClass[0xB8 / 8] = uintptr_t(&lookupSlot);
    }
    void attach(TrainerEngine::Impl& e, uintptr_t address) const {
        e.ownerWindow = uintptr_t(CreateWindowW(L"STATIC", L"Cost lifetime test", WS_POPUP,
            0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr));
        CHECK(e.ownerWindow);
        e.compIds.hero = 1;
        e.localNetworkClass = network;
        e.running = true;
        e.realmRevision = e.writableRevision = 17;
        e.gameAssembly = {base, imageSize, L"fixture"};
        e.simTargets.targetsResolved = true;
        e.simTargets.assetOptClass = address + (uintptr_t(&assetClass) - uintptr_t(this));
        e.simTargets.vtableSlotAddr = address + (uintptr_t(&slot) - uintptr_t(this));
        e.simTargets.origUpdate = uintptr_t(slot);
        CHECK(AttachCostFixture(e));
    }
    void tick() {
        slot(this, reinterpret_cast<void*>(world.verifiedFrame), nullptr);
    }
};

void Lifecycle(TrainerEngine& trainer, Image& image) {
    auto& e = *trainer.impl_;
    LiveSnapshot snap{};
    Realm realm(e);
    Simulation sim(realm, image);
    sim.attach(e, uintptr_t(&sim));
    HWND window = HWND(e.ownerWindow);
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
        CHECK(image.profile.Matches(e.proc, image.base, State::Original));
        WaitReady(e.upgradeGuard);
        tick();
        CHECK(!snap.freeUpgradesStarting && e.HasAnyActiveOrPendingToggle());
        CHECK(snap.freeUpgrades && image.profile.Matches(e.proc, image.base, State::Free));
    };
    auto restored = [&] {
        CHECK(!snap.freeUpgrades && image.profile.Matches(e.proc, image.base, State::Original));
    };
    CHECK(!snap.freeUpgrades && !snap.freeUpgradesAvailable);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(image.data + 0x100);
    const auto* other = &image.profile == &kBuild36880 ? &kBuild37072 : &kBuild36880;
    CHECK(FindProfile(e.proc, e.gameAssembly) == &image.profile);
    CHECK(e.simTargets.recovery.profile == &image.profile);
    if (&image.profile != &kBuild36880) {
        const auto& sibling = &image.profile == &kBuild37072 ? kBuild37081 : kBuild37072;
        CHECK(sibling.imageSize == image.profile.imageSize);
        nt->FileHeader.TimeDateStamp = sibling.timeStamp;
        CHECK(FindProfile(e.proc, e.gameAssembly) == &sibling);
        Changes mixed;
        CHECK(!mixed.Enable(e.proc, image.base, sibling));
        CHECK(!mixed.Pending() && image.profile.Matches(e.proc, image.base, State::Original));
    }
    nt->FileHeader.TimeDateStamp = other->timeStamp;
    CHECK(!FindProfile(e.proc, e.gameAssembly));
    nt->FileHeader.TimeDateStamp = image.profile.timeStamp;
    nt->OptionalHeader.SizeOfImage = other->imageSize;
    CHECK(!FindProfile(e.proc, e.gameAssembly));
    nt->OptionalHeader.SizeOfImage = image.profile.imageSize;
    e.simTargets.recovery.profile = other;
    tick();
    CHECK(!snap.freeUpgradesAvailable && !snap.freeUpgradesUnsupportedBuild);
    e.simTargets.recovery.profile = &image.profile;
    e.upgrades.lastProbe = 0;
    nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR32_MAGIC;
    CHECK(!FindProfile(e.proc, e.gameAssembly));
    nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    --nt->FileHeader.SizeOfOptionalHeader;
    CHECK(!FindProfile(e.proc, e.gameAssembly));
    ++nt->FileHeader.SizeOfOptionalHeader;
    --nt->FileHeader.TimeDateStamp;
    CHECK(!FindProfile(e.proc, e.gameAssembly));
    ++nt->FileHeader.TimeDateStamp;
    --e.gameAssembly.size;
    tick();
    CHECK(!snap.freeUpgradesAvailable && snap.freeUpgradesUnsupportedBuild);
    ++e.gameAssembly.size;
    e.upgrades.lastProbe = 0;
    tick();
    CHECK(!snap.freeUpgradesUnsupportedBuild);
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
    const auto& s = image.profile.sites[3];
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
    if (&image.profile != &kBuild36880) {
        e.activeAccessMode = AccessMode::RiskAll;
        e.upgrades.lastProbe = 0;
        tick();
        CHECK(!snap.freeUpgradesAvailable && !snap.freeUpgradesStarting);
        restored();
        e.activeAccessMode = AccessMode::Default;
    }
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
    CHECK(DestroyWindow(window));
    e.running = false;
    for (const auto& s : image.profile.sites)
        CHECK(!std::memcmp(image.data + s.rva, s.original.data(), s.original.size()));
    std::puts("PASS default off, unsupported version, toggle, mixed frames, realm change, hero change and exit");
}
void Self(ProcessMemory& memory) {
    memory.pid_ = GetCurrentProcessId();
    memory.moonknightVenompoolProcessHandle_ = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION |
        PROCESS_VM_READ | PROCESS_VM_WRITE | SYNCHRONIZE, FALSE, memory.pid_);
    CHECK(memory.IsAttached());
}

// Exercise the actual session transition with an active F7 change and a queued edit.
void SoloToCoop(const Image& image) {
    TrainerEngine trainer;
    auto& e = *trainer.impl_;
    Self(e.proc);
    Realm realm(e);
    Simulation sim(realm, image);
    e.TransitionTo(realm.world, WorldAccess::Local);
    sim.attach(e, uintptr_t(&sim));
    LiveSnapshot snap{};
    snap.inWorld = true;
    e.UpdateUpgradeCosts(&realm.world, snap);
    CHECK(snap.freeUpgradesAvailable);
    e.CommitSnapshot(snap);
    const auto solo = trainer.GetSnapshot().worldRevision;
    CHECK(trainer.SetFreeUpgrades(solo, true));
    e.UpdateUpgradeCosts(&realm.world, snap);
    WaitReady(e.upgradeGuard);
    e.UpdateUpgradeCosts(&realm.world, snap);
    CHECK(snap.freeUpgrades && image.profile.Matches(e.proc, image.base, State::Free));
    CHECK(trainer.RequestSetLevel(solo, 5));
    CHECK(!e.commandQueue.empty());

    WorldIdentity shared = realm.world;
    ++shared.handleId;
    e.TransitionTo(shared, WorldAccess::Coop);
    CHECK(e.commandQueue.empty() && !e.upgrades.active && !e.upgrades.changes.Pending());
    CHECK(!e.upgradeGuard.Alive() && sim.slot == &Original);
    CHECK(image.profile.Matches(e.proc, image.base, State::Original));
    LiveSnapshot online{};
    online.inWorld = online.coopAvailable = true;
    e.UpdateUpgradeCosts(nullptr, online);
    e.CommitSnapshot(online);
    const auto current = trainer.GetSnapshot();
    CHECK(current.writeAllowed && !current.realmWriteAllowed && current.worldRevision != solo);
    CHECK(!current.freeUpgrades && !current.freeUpgradesAvailable);
    CHECK(!trainer.SetFreeUpgrades(current.worldRevision, true));
    CHECK(!trainer.RequestSetLevel(solo, 5) && e.commandQueue.empty());
    CHECK(DestroyWindow(HWND(e.ownerWindow)));
    std::puts("PASS solo to co-op restores F7, cancels pending edits and rejects stale input");
}

void ProtectedRecovery(const Image& image) {
    TrainerEngine::Impl e;
    Self(e.proc);
    Realm realm(e);
    realm.verified[kOffFrameVerified] = 1;
    Simulation sim(realm, image);
    auto* rx = static_cast<uint8_t*>(VirtualAlloc(nullptr, image.profile.imageSize, MEM_RESERVE, PAGE_NOACCESS));
    CHECK(rx && VirtualAlloc(rx, 4096, MEM_COMMIT, PAGE_READWRITE));
    std::memcpy(rx, image.data, 4096);
    sim.base = uintptr_t(rx);
    for (const auto& s : image.profile.sites) {
        CHECK(VirtualAlloc(rx + s.rva, s.original.size(), MEM_COMMIT, PAGE_READWRITE));
        std::memcpy(rx + s.rva, s.original.data(), s.original.size());
        std::memcpy(rx + s.rva + s.offset, s.replacement.data(), s.replacement.size());
    }
    DWORD old = 0;
    for (const auto& s : image.profile.sites)
        CHECK(VirtualProtect(rx + s.rva, s.original.size(), PAGE_EXECUTE_READ, &old));
    sim.attach(e, uintptr_t(&sim));
    CHECK(e.BindToggles(sim.world));
    auto& mb = *reinterpret_cast<SimBridgeMailbox*>(uintptr_t(sim.slot) + kSimBridgePageSz);
    auto& state = mb.toggles;
    constexpr uint32_t kAllUpgradeSites = (1u << kSiteCount) - 1;
    state.upgradeMask = kAllUpgradeSites;
    state.upgradeActive = 1;
    state.upgradeBudget = kToggleUpdateBudget;
    for (uint32_t i = 1; i < kToggleUpdateBudget; ++i) sim.tick();
    CHECK(image.profile.Matches(e.proc, sim.base, State::Free));
    CHECK(state.upgradeBudget == 1 && mb.cancelled == 0 && mb.handledSeq == 0);
    // Queue a pending one-shot command right before upgradeBudget expires.
    mb.op = 0xFFFF; // harmless unknown command
    mb.pendingSeq = 17;
    mb.handledSeq = 0;
    mb.cancelled = 0;
    mb.resultCode = 0;
    // Inject a conflicting byte on site 0 so upgradeMask remains nonzero across retries.
    CHECK(VirtualProtect(rx + image.profile.sites[0].rva, image.profile.sites[0].original.size(), PAGE_READWRITE, &old));
    rx[image.profile.sites[0].rva] ^= 0x40;
    CHECK(VirtualProtect(rx + image.profile.sites[0].rva, image.profile.sites[0].original.size(), PAGE_EXECUTE_READ, &old));
    sim.tick(); // control window still alive, but the worker stopped renewing
    CHECK(Inspect(e.proc, sim.base, image.profile.sites[0]) == State::Unknown);
    for (size_t i = 1; i < kSiteCount; ++i)
        CHECK(Inspect(e.proc, sim.base, image.profile.sites[i]) == State::Original);
    CHECK(state.upgradeMask == 1 && state.upgradeActive == 1 && state.upgradeBudget == 0);
    CHECK(mb.cancelled != 0 && mb.handledSeq == 17 && mb.resultCode == kSimResCancelled);
    // Repeated conflict retry ticks must never underflow upgradeBudget to 0xFFFFFFFF.
    for (int i = 0; i < 16; ++i) {
        sim.tick();
        CHECK(state.upgradeBudget == 0 && state.upgradeMask == 1 && state.upgradeActive == 1 && mb.cancelled != 0);
        CHECK(Inspect(e.proc, sim.base, image.profile.sites[0]) == State::Unknown);
    }
    // Clear the conflict; the next tick restores site 0 and drops upgradeMask.
    CHECK(VirtualProtect(rx + image.profile.sites[0].rva, image.profile.sites[0].original.size(), PAGE_READWRITE, &old));
    rx[image.profile.sites[0].rva] ^= 0x40;
    CHECK(VirtualProtect(rx + image.profile.sites[0].rva, image.profile.sites[0].original.size(), PAGE_EXECUTE_READ, &old));
    sim.tick();
    CHECK(image.profile.Matches(e.proc, sim.base, State::Original) && !state.NeedsRelease());
    CHECK(state.upgradeMask == 0 && state.upgradeActive == 0 && state.upgradeBudget == 0);
    for (const auto& s : image.profile.sites) {
        MEMORY_BASIC_INFORMATION info{};
        CHECK(VirtualQuery(rx + s.rva, &info, sizeof(info)) && info.Protect == PAGE_EXECUTE_READ);
    }
    e.UninstallSimBridge();
    CHECK(sim.slot == &Original && DestroyWindow(HWND(e.ownerWindow)));
    CHECK(VirtualFree(rx, 0, MEM_RELEASE));
    std::puts("PASS stale F7 worker releases private RX pages, cancels pending op, and never underflows upgradeBudget");
}

void DetachedPublish(const Image& image) {
    TrainerEngine::Impl e;
    Self(e.proc);
    Realm realm(e);
    Simulation sim(realm, image);
    sim.attach(e, uintptr_t(&sim));
    CHECK(e.upgradeGuard.Launch(GetCurrentProcessId()));
    WaitReady(e.upgradeGuard);
    CHECK(e.BindToggles(sim.world));
    TrainerEngine::Impl::UpgradeLog log{e};
    // Case A: Bridge already detached before Enable.
    sim.slot = &Original;
    {
        Changes changes;
        CHECK(!changes.Enable(e.proc, image.base, image.profile, &log));
        CHECK(e.upgradeGuard.Record()->Read() == 0 && !changes.Pending());
        CHECK(image.profile.Matches(e.proc, image.base, State::Original));
    }
    // Case B: Bridge detaches right as UpgradeLog::Publish tries to add each site,
    // while a foreign owner wins the race with identical State::Free bytes.
    for (const auto& s : image.profile.sites) {
        sim.slot = reinterpret_cast<Update>(e.simRemoteBase);
        struct RacingLog {
            TrainerEngine::Impl::UpgradeLog& inner;
            Simulation& sim;
            const Site& site;
            const Image& image;
            size_t index;
            bool failed = false;
            bool Publish(uint32_t mask) {
                if (!failed && (mask & (1u << index))) {
                    failed = true;
                    sim.slot = &Original;
                    std::memcpy(image.data + site.rva + site.offset,
                                site.replacement.data(), site.replacement.size());
                }
                return inner.Publish(mask);
            }
        } racing{log, sim, s, image, size_t(&s - image.profile.sites)};
        Changes changes;
        CHECK(!changes.Enable(e.proc, image.base, image.profile, &racing));
        CHECK(racing.failed && !changes.Pending());
        CHECK(e.upgradeGuard.Record()->Read() == 0);
        CHECK(Inspect(e.proc, image.base, s) == State::Free);
        std::memcpy(image.data + s.rva, s.original.data(), s.original.size());
        CHECK(image.profile.Matches(e.proc, image.base, State::Original));
    }
    // Case C: Clearing bits during Restore still clears the journal even if detached.
    sim.slot = reinterpret_cast<Update>(e.simRemoteBase);
    {
        Changes changes;
        CHECK(changes.Enable(e.proc, image.base, image.profile, &log));
        CHECK(e.upgradeGuard.Record()->Read() == (1u << kSiteCount) - 1);
        sim.slot = &Original;
        CHECK(changes.Restore(e.proc, image.base, &log));
        CHECK(e.upgradeGuard.Record()->Read() == 0 && !changes.Pending());
        CHECK(image.profile.Matches(e.proc, image.base, State::Original));
    }
    sim.slot = reinterpret_cast<Update>(e.simRemoteBase);
    e.upgradeGuard.Close();
    e.UninstallSimBridge();
    sim.tick();
    CHECK(AttachCostFixture(e));
    e.UninstallSimBridge();
    CHECK(sim.slot == &Original && DestroyWindow(HWND(e.ownerWindow)));
    std::puts("PASS UpgradeLog::Publish detached-bridge failure preserves journal and foreign Free bytes");
}

void UninstallWithPendingUpgrade(const Image& image) {
    TrainerEngine::Impl e;
    Self(e.proc);
    Realm realm(e);
    Simulation sim(realm, image);
    sim.attach(e, uintptr_t(&sim));
    for (const auto& s : image.profile.sites)
        std::memcpy(image.data + s.rva + s.offset, s.replacement.data(), s.replacement.size());
    CHECK(e.BindToggles(sim.world));
    auto& mb = *reinterpret_cast<SimBridgeMailbox*>(uintptr_t(sim.slot) + kSimBridgePageSz);
    constexpr uint32_t kAllUpgradeSites = (1u << kSiteCount) - 1;
    mb.toggles.upgradeMask = kAllUpgradeSites;
    mb.toggles.upgradeActive = 1;
    mb.toggles.upgradeBudget = kToggleUpdateBudget;
    e.UninstallSimBridge();
    CHECK(sim.slot != &Original); // bridge stays hooked while upgradeMask is pending
    CHECK(mb.toggles.upgradeBudget == 0 && mb.toggles.upgradeMask == kAllUpgradeSites && mb.toggles.upgradeActive == 1 && mb.cancelled != 0);
    sim.tick();
    CHECK(image.profile.Matches(e.proc, image.base, State::Original));
    CHECK(mb.toggles.upgradeMask == 0 && mb.toggles.upgradeActive == 0 && !mb.toggles.NeedsRelease());
    CHECK(AttachCostFixture(e));
    e.UninstallSimBridge();
    CHECK(sim.slot == &Original && DestroyWindow(HWND(e.ownerWindow)));
    std::puts("PASS UninstallSimBridge zeroes upgradeBudget and stays hooked until .LrestoreCosts clears upgradeMask");
}

void PausedJobAdoption(TrainerEngine::Impl& e, const Image& image, bool fromV12 = false) {
    Realm realm(e);
    Simulation sim(realm, image);
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    ScopedHandle ready(CreateEventW(&sa, TRUE, FALSE, nullptr));
    ScopedHandle job(CreateJobObjectW(&sa, nullptr));
    ScopedHandle self(OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION |
        PROCESS_VM_READ | PROCESS_VM_WRITE, TRUE, GetCurrentProcessId()));
    CHECK(ready.Valid() && job.Valid() && self.Valid());
    wchar_t path[MAX_PATH]{};
    CHECK(GetModuleFileNameW(nullptr, path, MAX_PATH));
    auto cmd = std::wstring(L"\"") + path + L"\" --test-job " +
        std::to_wstring(uintptr_t(self.h)) + L" " + std::to_wstring(uintptr_t(&sim)) +
        L" " + std::to_wstring(uintptr_t(ready.h)) + L" " + std::to_wstring(uintptr_t(job.h)) + L" 0";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    CHECK(CreateProcessW(path, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED,
                         nullptr, nullptr, &si, &pi));
    ScopedHandle child(pi.hProcess), thread(pi.hThread);
    CHECK(AssignProcessToJobObject(job.h, child.h));
    CHECK(ResumeThread(thread.h) == 1);
    HANDLE handles[]{ready.h, child.h};
    CHECK(WaitForMultipleObjects(2, handles, FALSE, 5000) == WAIT_OBJECT_0);
    CHECK(image.profile.Matches(e.proc, image.base, State::Free));
    CHECK(TerminateJobObject(job.h, 42));
    CHECK(WaitForSingleObject(child.h, 5000) == WAIT_OBJECT_0);
    // Adopt immediately before the simulation has ticked once after the kill.
    auto& mb = *reinterpret_cast<SimBridgeMailbox*>(uintptr_t(sim.slot) + kSimBridgePageSz);
    constexpr uint32_t kAllUpgradeSites = (1u << kSiteCount) - 1;
    CHECK(mb.toggles.upgradeMask == kAllUpgradeSites && mb.toggles.upgradeActive == 1 && mb.toggles.upgradeBudget > 0);
    TrainerEngine::Impl next;
    Self(next.proc);
    next.ownerWindow = uintptr_t(CreateWindowW(L"STATIC", L"Adoption test", WS_POPUP,
        0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr));
    CHECK(next.ownerWindow);
    next.compIds.hero = 1;
    next.localNetworkClass = uintptr_t(realm.network);
    next.gameAssembly = {image.base, image.profile.imageSize, L"fixture"};
    next.simTargets.targetsResolved = true;
    next.simTargets.assetOptClass = uintptr_t(&sim.assetClass);
    next.simTargets.vtableSlotAddr = uintptr_t(&sim.slot);
    next.simTargets.origUpdate = uintptr_t(&Original);
    if (fromV12) {
        mb.stubVersion = 12;
        mb.layoutTag = 0x424C4754u;
        const auto oldSlot = sim.slot;
        CHECK(!AttachCostFixture(next));
        CHECK(sim.slot == oldSlot);
    } else {
        CHECK(AttachCostFixture(next));
    }
    CHECK(mb.toggles.upgradeBudget == 0 && mb.toggles.upgradeMask == kAllUpgradeSites && mb.toggles.upgradeActive == 1);
    CHECK(!next.BindToggles(sim.world)); // must wait until upgradeMask == 0
    sim.tick();
    CHECK(image.profile.Matches(e.proc, image.base, State::Original));
    CHECK(mb.toggles.upgradeMask == 0 && mb.toggles.upgradeActive == 0 && !mb.toggles.NeedsRelease());
    if (fromV12) CHECK(AttachCostFixture(next));
    CHECK(next.BindToggles(sim.world)); // unblocked after first resume tick
    next.UninstallSimBridge();
    CHECK(sim.slot == &Original && DestroyWindow(HWND(next.ownerWindow)));
    std::puts(fromV12 ? "PASS v12 to v13 replacement waits for F7 restoration"
                       : "PASS paused F7 job kill adoption zeroes upgradeBudget, blocks BindToggles, and restores on resume");
}

struct CombinedWorld {
    struct FrameData {
        alignas(8) uint8_t data[0x400]{};
        EntityRef info[4]{{}, {}, {1, INT32_MIN + 7}, {}};
        uint64_t masks[4]{};
        SparseSetRaw sets[8]{};
        struct Block {
            EntityRef entity{1, INT32_MIN + 7};
            uint8_t bytes[0xCD8]{};
            uint16_t lookup[2]{0xFFFF, 0};
            uintptr_t ptr = uintptr_t(this);
            uint64_t dirty = 0;
        } blocks[7]{};
        template<typename T> void field(size_t off, T v) { std::memcpy(data + off, &v, sizeof(v)); }
        explicit FrameData(bool verified) {
            field(0x18, uint8_t(verified));
            field(0x28, 123);
            field(0x354, 1);
            field(0x94, 2);
            field(0xA0, info);
            field(0xB0, masks);
            field(0xBC, 0);
            field(0xC8, sets);
            field(0xD0, 8);
            for (int id = 1; id <= 6; ++id) {
                masks[1] |= 1ULL << id;
                auto& ss = sets[id];
                auto& b = blocks[id];
                ss.componentId = id;
                ss.componentStride = sizeof(b.bytes);
                ss.denseBlockCapacity = 1;
                ss.denseBlockOffset = 8;
                ss.denseBlockSize = ss.denseBlockOffset + ss.componentStride;
                ss.lookupPtr = uintptr_t(b.lookup);
                ss.denseBlockArray = uintptr_t(&b.ptr);
                ss.denseBlockArrayCount = 1;
                ss.count = 1;
                ss.trackChanges = 1;
                ss.denseBlockChanged = uintptr_t(&b.dirty);
            }
            int64_t max = 100 * 65536;
            std::memcpy(blocks[2].bytes + 0x28, &max, 8);
            std::memcpy(blocks[3].bytes + 0x20, &max, 8);
            std::memcpy(blocks[4].bytes + 0x10, &max, 8);
            blocks[2].bytes[0x40] = 2;
            blocks[5].bytes[0] = 1;
            blocks[6].bytes[0xB0] = 0x40;
        }
        void expect(bool on) const {
            CHECK(blocks[2].bytes[0x48] == on);
            CHECK(blocks[2].bytes[0x40] == (on ? 0x0A : 2));
            CHECK(blocks[3].bytes[0x3C] == on);
            CHECK(blocks[4].bytes[0x28] == on);
            CHECK(blocks[5].bytes[0] == (on ? 0x11 : 1));
            CHECK(blocks[6].bytes[0xB0] == (on ? 0x48 : 0x40));
        }
    } verified{true}, predicted{false};
    alignas(8) uint8_t session[0x458]{}, quantum[0x110]{}, network[0x20]{};
    Update slot = &Original;
    uintptr_t lookup = uintptr_t(&Original), lookupSlot = uintptr_t(&lookup);
    uintptr_t assetClass[24]{};
    ActiveWorldContext world{};
    uintptr_t base = 0;
    template<typename T> static void put(void* p, T v) { std::memcpy(p, &v, sizeof(v)); }
    uint32_t imageSize;
    explicit CombinedWorld(const Image& image) : base(image.base), imageSize(image.profile.imageSize) {
        assetClass[0xB8 / 8] = uintptr_t(&lookupSlot);
        world.session = uintptr_t(session);
        world.quantum = uintptr_t(quantum);
        world.access = WorldAccess::Local;
        world.game = uintptr_t(this);
        world.verifiedFrame = uintptr_t(verified.data);
        world.predictedFrame = uintptr_t(predicted.data);
        world.hero = {1, INT32_MIN + 7};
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
    }
    void bind(TrainerEngine::Impl& e) {
        e.compIds.hero = 1;
        e.compIds.health = 2;
        e.compIds.stamina = 3;
        e.compIds.focus = 4;
        e.compIds.specialState = 5;
        e.compIds.aiTargetable = 6;
        e.localNetworkClass = uintptr_t(network);
        CHECK(InitFrameEcsHeader(e.proc, world.verifiedFrame, world.verEcs));
        CHECK(InitFrameEcsHeader(e.proc, world.predictedFrame, world.predEcs));
        CHECK(BindHeroToFrameCache(e.proc, world.verEcs, world.hero));
        CHECK(BindHeroToFrameCache(e.proc, world.predEcs, world.hero));
        world.verHealthLoc = GetHeroComponentLoc(e.proc, world.verEcs, e.compIds.health);
        world.predHealthLoc = GetHeroComponentLoc(e.proc, world.predEcs, e.compIds.health);
        CHECK(world.verHealthLoc.Valid() && world.predHealthLoc.Valid());
    }
    void attach(TrainerEngine::Impl& e, uintptr_t remote) {
        bind(e);
        e.running = true;
        e.realmRevision = e.writableRevision = 17;
        e.ownerWindow = uintptr_t(CreateWindowW(L"STATIC", L"Combined test", WS_POPUP,
            0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr));
        CHECK(e.ownerWindow);
        e.gameAssembly = {base, imageSize, L"fixture"};
        e.simTargets.targetsResolved = true;
        e.simTargets.assetOptClass = remote + (uintptr_t(&assetClass) - uintptr_t(this));
        e.simTargets.vtableSlotAddr = remote + (uintptr_t(&slot) - uintptr_t(this));
        e.simTargets.origUpdate = uintptr_t(&Original);
        CHECK(AttachCostFixture(e));
    }
    void tick() {
        slot(this, verified.data, nullptr);
        slot(this, predicted.data, nullptr);
    }
};

void CombinedToggles(const Image& image) {
    TrainerEngine trainer;
    auto& e = *trainer.impl_;
    Self(e.proc);
    CombinedWorld cw(image);
    cw.attach(e, uintptr_t(&cw));
    LiveSnapshot snap{};
    auto tickUpgrade = [&] { e.UpdateUpgradeCosts(&cw.world, snap); };
    auto enableF7 = [&] {
        e.upgrades.lastProbe = 0;
        tickUpgrade();
        CHECK(snap.freeUpgradesAvailable);
        CHECK(trainer.SetFreeUpgrades(17, true));
        tickUpgrade();
        WaitReady(e.upgradeGuard);
        tickUpgrade();
        CHECK(snap.freeUpgrades && image.profile.Matches(e.proc, image.base, State::Free));
    };
    auto setF1To5 = [&](bool on) {
        e.lockHp = e.lockStamina = e.infiniteFocus = e.invincible = e.invisible = on;
        e.ApplyRealTimeToggles(cw.world);
    };
    // Both active -> turning off F1-F5 keeps F7 active.
    enableF7();
    setF1To5(true);
    cw.tick();
    cw.verified.expect(true);
    cw.predicted.expect(true);
    CHECK(image.profile.Matches(e.proc, image.base, State::Free));
    setF1To5(false);
    cw.tick();
    cw.verified.expect(false);
    cw.predicted.expect(false);
    CHECK(image.profile.Matches(e.proc, image.base, State::Free));
    auto& mb = *reinterpret_cast<SimBridgeMailbox*>(uintptr_t(cw.slot) + kSimBridgePageSz);
    constexpr uint32_t kAllUpgradeSites = (1u << kSiteCount) - 1;
    CHECK(mb.toggles.upgradeMask == kAllUpgradeSites && mb.toggles.upgradeActive == 1 && mb.toggles.upgradeBudget > 0);
    // Turning off F7 keeps F1-F5 active.
    setF1To5(true);
    cw.tick();
    cw.verified.expect(true);
    cw.predicted.expect(true);
    CHECK(trainer.SetFreeUpgrades(17, false));
    tickUpgrade();
    CHECK(!snap.freeUpgrades && image.profile.Matches(e.proc, image.base, State::Original));
    cw.tick();
    cw.verified.expect(true);
    cw.predicted.expect(true);
    CHECK(mb.toggles.upgradeMask == 0 && mb.toggles.upgradeActive == 0);
    // Both active -> worker budget expiry (stall) releases BOTH F1-F5 and F7 on the same tick.
    enableF7();
    mb.op = 0xFFFF;
    mb.pendingSeq = 31;
    mb.handledSeq = 0;
    mb.cancelled = 0;
    mb.resultCode = 0;
    mb.toggles.requested &= 0xFFFFu; // budget = 0: expires on the very next callback
    mb.toggles.upgradeBudget = kToggleUpdateBudget;
    cw.tick();
    cw.verified.expect(false);
    cw.predicted.expect(false);
    CHECK(image.profile.Matches(e.proc, image.base, State::Original));
    CHECK(!mb.toggles.requested && !mb.toggles.NeedsRelease() && mb.toggles.upgradeBudget == 0);
    CHECK(mb.cancelled != 0 && mb.handledSeq == 31 && mb.resultCode == kSimResCancelled);
    e.UninstallSimBridge();
    CHECK(cw.slot == &Original && DestroyWindow(HWND(e.ownerWindow)));

    // Both active in a child inside a Job Object -> TerminateJobObject releases BOTH on the same tick.
    CombinedWorld jobWorld(image);
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    ScopedHandle ready(CreateEventW(&sa, TRUE, FALSE, nullptr));
    ScopedHandle job(CreateJobObjectW(&sa, nullptr));
    ScopedHandle self(OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION |
        PROCESS_VM_READ | PROCESS_VM_WRITE, TRUE, GetCurrentProcessId()));
    CHECK(ready.Valid() && job.Valid() && self.Valid());
    wchar_t path[MAX_PATH]{};
    CHECK(GetModuleFileNameW(nullptr, path, MAX_PATH));
    auto cmd = std::wstring(L"\"") + path + L"\" --test-combined-job " +
        std::to_wstring(uintptr_t(self.h)) + L" " + std::to_wstring(uintptr_t(&jobWorld)) +
        L" " + std::to_wstring(uintptr_t(ready.h)) + L" " + std::to_wstring(uintptr_t(job.h));
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    CHECK(CreateProcessW(path, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED,
                         nullptr, nullptr, &si, &pi));
    ScopedHandle child(pi.hProcess), thread(pi.hThread);
    CHECK(AssignProcessToJobObject(job.h, child.h));
    CHECK(ResumeThread(thread.h) == 1);
    HANDLE handles[]{ready.h, child.h};
    CHECK(WaitForMultipleObjects(2, handles, FALSE, 5000) == WAIT_OBJECT_0);
    jobWorld.tick();
    jobWorld.verified.expect(true);
    jobWorld.predicted.expect(true);
    CHECK(image.profile.Matches(e.proc, image.base, State::Free));
    CHECK(TerminateJobObject(job.h, 42));
    CHECK(WaitForSingleObject(child.h, 5000) == WAIT_OBJECT_0);
    jobWorld.tick();
    jobWorld.verified.expect(false);
    jobWorld.predicted.expect(false);
    CHECK(image.profile.Matches(e.proc, image.base, State::Original));
    const auto& jmb = *reinterpret_cast<SimBridgeMailbox*>(uintptr_t(jobWorld.slot) + kSimBridgePageSz);
    CHECK(!jmb.toggles.requested && !jmb.toggles.NeedsRelease() && jmb.toggles.upgradeBudget == 0);
    std::puts("PASS combined F1-F5 + F7 independence, stall release, and whole-job kill release");
}

void LostJournal(const ProcessMemory& proc, const Image& image) {
    for (const auto& s : image.profile.sites) {
        struct FailingJournal {
            const Site& site;
            const Image& image;
            size_t index;
            bool failed = false;
            bool Publish(uint32_t mask) {
                if (!failed && (mask & (1u << index))) {
                    failed = true;
                    // No write has happened yet. An identical edit that wins
                    // this race must not be attributed to the failed writer.
                    std::memcpy(image.data + site.rva + site.offset, site.replacement.data(), site.replacement.size());
                    return false;
                }
                return true;
            }
        } log{s, image, size_t(&s - image.profile.sites)};
        Changes changes;
        CHECK(!changes.Enable(proc, image.base, image.profile, &log));
        CHECK(log.failed && !changes.Pending());
        CHECK(Inspect(proc, image.base, s) == State::Free);
        std::memcpy(image.data + s.rva, s.original.data(), s.original.size());
        CHECK(image.profile.Matches(proc, image.base, State::Original));
    }
    std::puts("PASS failed publication cannot undo a matching change made by another owner");
}

// Pause inside WriteBytes, before its caller can verify the write.
struct PausingWriter {
    const ProcessMemory& proc;
    int pauseAt;
    HANDLE ready = nullptr;
    mutable int writes = 0;
    bool ReadBytes(uintptr_t addr, void* out, size_t n) const { return proc.ReadBytes(addr, out, n); }
    bool FlushRemoteInstructionCache(uintptr_t addr, size_t n) const {
        return proc.FlushRemoteInstructionCache(addr, n);
    }
    bool WriteBytes(uintptr_t addr, const void* in, size_t n) const {
        if (!proc.WriteBytes(addr, in, n)) return false;
        if (++writes == pauseAt) {
            if (ready) CHECK(SetEvent(ready));
            Sleep(10000);
        }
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
        return Inspect(memory, image.base, image.profile.sites[pauseAt - 1]) == State::Free;
    };
    for (int i = 0; i < 500 && !reached(); ++i) Sleep(10);
    CHECK(reached());
    for (int i = pauseAt; i < int(kSiteCount); ++i)
        CHECK(Inspect(memory, image.base, image.profile.sites[i]) == State::Original);
    CHECK(TerminateProcess(child.h, 42));
    CHECK(WaitForSingleObject(child.h, 5000) == WAIT_OBJECT_0);
    for (int i = 0; i < 200 && !image.profile.Matches(memory, image.base, State::Original); ++i) Sleep(10);
    CHECK(image.profile.Matches(memory, image.base, State::Original));
}

void WholeJobExit(TrainerEngine::Impl& e, const Image& image, size_t pauseAt) {
    Realm realm(e);
    Simulation sim(realm, image);
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    ScopedHandle ready(CreateEventW(&sa, TRUE, FALSE, nullptr));
    ScopedHandle job(CreateJobObjectW(&sa, nullptr));
    ScopedHandle self(OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION |
        PROCESS_VM_READ | PROCESS_VM_WRITE, TRUE, GetCurrentProcessId()));
    CHECK(ready.Valid() && job.Valid() && self.Valid());
    wchar_t path[MAX_PATH]{};
    CHECK(GetModuleFileNameW(nullptr, path, MAX_PATH));
    auto cmd = std::wstring(L"\"") + path + L"\" --test-job " +
        std::to_wstring(uintptr_t(self.h)) + L" " + std::to_wstring(uintptr_t(&sim)) +
        L" " + std::to_wstring(uintptr_t(ready.h)) + L" " + std::to_wstring(uintptr_t(job.h)) +
        L" " + std::to_wstring(pauseAt);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    CHECK(CreateProcessW(path, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED,
                         nullptr, nullptr, &si, &pi));
    ScopedHandle child(pi.hProcess), thread(pi.hThread);
    CHECK(AssignProcessToJobObject(job.h, child.h));
    CHECK(ResumeThread(thread.h) == 1);
    HANDLE handles[]{ready.h, child.h};
    CHECK(WaitForMultipleObjects(2, handles, FALSE, 5000) == WAIT_OBJECT_0);
    sim.tick();
    const auto written = pauseAt ? pauseAt : kSiteCount;
    for (size_t i = 0; i < kSiteCount; ++i)
        CHECK(Inspect(e.proc, image.base, image.profile.sites[i]) == (i < written ? State::Free : State::Original));
    CHECK(TerminateJobObject(job.h, 42));
    CHECK(WaitForSingleObject(child.h, 5000) == WAIT_OBJECT_0);
    // An identical change beyond the interrupted prefix belongs to someone
    // else. A conflicting byte inside it must survive, then be retried.
    if (written < kSiteCount) {
        const auto& other = image.profile.sites[written];
        std::memcpy(image.data + other.rva + other.offset, other.replacement.data(), other.replacement.size());
    }
    if (pauseAt) image.data[image.profile.sites[0].rva] ^= 0x40;
    sim.tick();
    for (size_t i = 0; i < kSiteCount; ++i) {
        const auto expected = i == written ? State::Free : (i == 0 && pauseAt ? State::Unknown : State::Original);
        CHECK(Inspect(e.proc, image.base, image.profile.sites[i]) == expected);
    }
    if (written < kSiteCount) {
        const auto& other = image.profile.sites[written];
        std::memcpy(image.data + other.rva, other.original.data(), other.original.size());
    }
    if (pauseAt) image.data[image.profile.sites[0].rva] ^= 0x40;
    sim.tick();
    CHECK(image.profile.Matches(e.proc, image.base, State::Original));
    const auto& mb = *reinterpret_cast<SimBridgeMailbox*>(uintptr_t(sim.slot) + kSimBridgePageSz);
    CHECK(!mb.toggles.NeedsRelease() && !mb.toggles.requested);
}

void RunSuite(const Profile& profile) {
    Image image(profile);
    TrainerEngine trainer;
    auto& e = *trainer.impl_;
    e.gameAssembly = {image.base, image.profile.imageSize, L"fixture"};
    Self(e.proc);
    CHECK(FindProfile(e.proc, e.gameAssembly) == &profile);
    CHECK(profile.Matches(e.proc, image.base, State::Original));
    for (const auto* other : kProfiles) {
        if (other != &profile) CHECK(!other->Matches(e.proc, image.base, State::Original));
    }
    Transactions(e.proc, profile);
    // Simulate the guard's first read hitting a transient I/O failure.
    {
        Journal journal{};
        Changes writer;
        CHECK(writer.Enable(e.proc, image.base, image.profile, &journal));
        CHECK(journal.Read() == (1u << kSiteCount) - 1);
        Faults failFirst{e.proc};
        failFirst.verify = true;
        failFirst.failVerify = 0;
        Changes recovered = Changes::FromJournal(journal, image.base, profile);
        CHECK(!recovered.Restore(failFirst, image.base, &journal));
        CHECK(journal.Read() == (1u << (kSiteCount - 1)));
        CHECK(recovered.Restore(e.proc, image.base, &journal));
        CHECK(!journal.Read() && image.profile.Matches(e.proc, image.base, State::Original));
    }
    {
        Guard idle;
        CHECK(idle.Launch(GetCurrentProcessId()));
        WaitReady(idle);
        const auto& s = image.profile.sites[0];
        CHECK(e.proc.WriteBytes(image.base + s.rva + s.offset, s.replacement.data(), s.replacement.size()));
        idle.Close();
        CHECK(Inspect(e.proc, image.base, s) == State::Free);
        std::puts("PASS guard retries transient read failure and preserves unowned identical edits");
        std::memcpy(image.data+s.rva, s.original.data(), s.original.size());
    }
    for (int n = 1; n <= int(kSiteCount); ++n) ForcedExit(e.proc, image, n);
    std::puts("PASS forced exit during every one of the nine writes restores the full image");
    for (size_t n = 0; n <= kSiteCount; ++n) WholeJobExit(e, image, n);
    std::puts("PASS F7 job termination at all 9 writes and after activation, including conflicts and retries");
    PausedJobAdoption(e, image);
    PausedJobAdoption(e, image, true);
    ProtectedRecovery(image);
    DetachedPublish(image);
    UninstallWithPendingUpgrade(image);
    CombinedToggles(image);
    LostJournal(e.proc, image);
    SoloToCoop(image);
    Lifecycle(trainer, image);
    {
        const auto stub = BuildSimBridgeStub(e.ResolveUpgradeRecovery());
        CHECK(!stub.empty() && stub.size() <= kSimBridgePageSz);
        std::printf("PASS BuildSimBridgeStub size: %zu / %zu bytes\n", stub.size(), kSimBridgePageSz);
    }
}
} // namespace

int main(int argc, char** argv) {
    if (argc == 7 && std::string_view(argv[1]) == "--test-job") {
        TrainerEngine trainer;
        auto& e = *trainer.impl_;
        e.proc.moonknightVenompoolProcessHandle_ = HANDLE(std::strtoull(argv[2], nullptr, 10));
        e.proc.pid_ = GetProcessId(e.proc.moonknightVenompoolProcessHandle_);
        const auto remote = uintptr_t(std::strtoull(argv[3], nullptr, 10));
        Realm realm(e);
        Image fixture(e.proc.Pid());
        Simulation sim(realm, fixture);
        CHECK(e.proc.Read(remote, sim));
        sim.attach(e, remote);
        LiveSnapshot snap{};
        e.UpdateUpgradeCosts(&sim.world, snap);
        CHECK(snap.freeUpgradesAvailable);
        CHECK(trainer.SetFreeUpgrades(17, true));
        e.UpdateUpgradeCosts(&sim.world, snap);
        WaitReady(e.upgradeGuard);
        BOOL included = FALSE;
        CHECK(IsProcessInJob(e.upgradeGuard.watcher_, HANDLE(std::strtoull(argv[5], nullptr, 10)), &included));
        CHECK(included);
        HANDLE ready = HANDLE(std::strtoull(argv[4], nullptr, 10));
        const int pauseAt = std::atoi(argv[6]);
        if (pauseAt) {
            CHECK(e.BindToggles(sim.world) && e.RefreshUpgradeRecovery());
            TrainerEngine::Impl::UpgradeLog log{e};
            CHECK(e.upgrades.changes.Enable(PausingWriter{e.proc, pauseAt, ready}, sim.base, fixture.profile, &log));
        } else {
            e.UpdateUpgradeCosts(&sim.world, snap);
            CHECK(snap.freeUpgrades);
            CHECK(SetEvent(ready));
        }
        Sleep(10000);
        return 2;
    }
    if (argc == 6 && std::string_view(argv[1]) == "--test-combined-job") {
        TrainerEngine trainer;
        auto& e = *trainer.impl_;
        e.proc.moonknightVenompoolProcessHandle_ = HANDLE(std::strtoull(argv[2], nullptr, 10));
        e.proc.pid_ = GetProcessId(e.proc.moonknightVenompoolProcessHandle_);
        const auto remote = uintptr_t(std::strtoull(argv[3], nullptr, 10));
        Image fixture(e.proc.Pid());
        CombinedWorld cw(fixture);
        CHECK(e.proc.Read(remote, cw));
        cw.attach(e, remote);
        e.localNetworkClass = remote + (uintptr_t(&cw.network) - uintptr_t(&cw));
        LiveSnapshot snap{};
        e.UpdateUpgradeCosts(&cw.world, snap);
        CHECK(snap.freeUpgradesAvailable);
        CHECK(trainer.SetFreeUpgrades(17, true));
        e.UpdateUpgradeCosts(&cw.world, snap);
        WaitReady(e.upgradeGuard);
        BOOL included = FALSE;
        CHECK(IsProcessInJob(e.upgradeGuard.watcher_, HANDLE(std::strtoull(argv[5], nullptr, 10)), &included));
        CHECK(included);
        e.UpdateUpgradeCosts(&cw.world, snap);
        CHECK(snap.freeUpgrades);
        e.lockHp = e.lockStamina = e.infiniteFocus = e.invincible = e.invisible = true;
        e.ApplyRealTimeToggles(cw.world);
        CHECK(SetEvent(HANDLE(std::strtoull(argv[4], nullptr, 10))));
        Sleep(10000);
        return 2;
    }
    if (argc == 4 && std::string_view(argv[1]) == "--watch-upgrade-costs") {
        DWORD host = std::strtoul(argv[3], nullptr, 10);
        Image image(host);
        return Watch(std::strtoul(argv[2], nullptr, 10), host, [&](ProcessMemory& p, DWORD, ModuleInfo& mod) {
            Self(p);
            mod = {image.base, image.profile.imageSize, L"fixture"};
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
        CHECK(changes.Enable(PausingWriter{p, std::atoi(argv[3])}, image.base, image.profile, guard.Record()));
        Sleep(10000);
        return 2;
    }
    for (const auto* profile : kProfiles) {
        std::printf("F7 build %s\n", profile == &kBuild37081 ? "37081" : profile == &kBuild37072 ? "37072" : "36880");
        RunSuite(*profile);
    }
}
