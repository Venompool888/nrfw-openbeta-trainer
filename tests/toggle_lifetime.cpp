// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% FREE / NOT FOR SALE. See LICENSE and NOTICE.
//
// The parent acts as the game. A disposable child runs the actual toggle writer
// against this fixture only. No game installation, process search or UI input.
#include "../src/memory_engine.cpp"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <thread>

namespace {
using namespace nrfw;

#define CHECK(test) do { if (!(test)) { \
    std::fprintf(stderr, "FAIL line %d: %s (Win32 %lu)\n", __LINE__, #test, GetLastError()); \
    std::exit(1); } } while (false)

using Update = void (*)(void*, void*, void*);
int updates = 0;
void OriginalUpdate(void*, void*, void*) { ++updates; }

// Multi-word masks with IDs from the recorded build, plus a fixture inventory.
constexpr int ids[] = {0, 94, 172, 88, 170, 28, 6, 0, 0, 9, 10};

struct Frame {
    alignas(8) uint8_t data[0x400]{};
    EntityRef info[4]{{}, {}, {1, INT32_MIN + 3}, {}};
    uint64_t masks[8]{};
    SparseSetRaw sets[176]{};
    uintptr_t shared[4]{}, inventories[3]{}, entries[8]{};
    uint8_t item[0x1B8]{};
    struct Block {
        EntityRef entity{1, INT32_MIN + 3};
        uint8_t bytes[0xD00]{};
        uint16_t lookup[2]{0xFFFF, 0};
        uintptr_t ptr = reinterpret_cast<uintptr_t>(this);
        uint64_t dirty = 0;
    } blocks[11]{};

    template<class T> void field(size_t offset, T value) {
        std::memcpy(data + offset, &value, sizeof(value));
    }

    explicit Frame(bool verified) {
        field(0x18, uint8_t(verified));
        field(0x28, 123);
        field(0x354, 1);
        field(0x94, 2);
        field(0xA0, info);
        field(0xB0, masks);
        field(0xBC, 2);
        field(0xC8, sets);
        field(0xD0, 176);
        field(0x1B0, shared);
        shared[3] = uintptr_t(inventories);
        inventories[2] = uintptr_t(entries);
        entries[3] = 1;                    // one inventory
        entries[6] = uintptr_t(item);
        entries[7] = (1ULL << 32) | 1;     // count and capacity
        item[4] = 1;                       // nonzero item handle
        item[0x108] = 1;
        item[0x10C] = 7;
        item[0x110] = 100;
        for (int i : {1, 2, 3, 4, 5, 6, 9, 10}) {
            const int id = ids[i];
            masks[4 + id / 64] |= 1ULL << (id % 64);
            auto& ss = sets[id];
            auto& block = blocks[i];
            ss.componentId = id;
            ss.componentStride = sizeof(block.bytes);
            ss.denseBlockCapacity = 1;
            ss.denseBlockOffset = 8;
            ss.denseBlockSize = ss.denseBlockOffset + ss.componentStride;
            ss.lookupPtr = uintptr_t(block.lookup);
            ss.denseBlockArray = uintptr_t(&block.ptr);
            ss.denseBlockArrayCount = 1;
            ss.count = 1;
            ss.trackChanges = 1;
            ss.denseBlockChanged = uintptr_t(&block.dirty);
        }
        blocks[9].bytes[kOffHeroCharacterRef] = 1;
        blocks[10].bytes[kOffPlayerCtrlPlayerRef] = 1;
        std::memcpy(blocks[10].bytes + kOffPlayerCtrlHero, &info[2], sizeof(EntityRef));
        int64_t max = 100 * 65536;
        std::memcpy(blocks[1].bytes + 0x28, &max, 8);
        std::memcpy(blocks[2].bytes + 0x20, &max, 8);
        std::memcpy(blocks[3].bytes + 0x10, &max, 8);
        blocks[1].bytes[0x40] = 2;
        blocks[4].bytes[0] = 1;
        blocks[5].bytes[0xB0] = 0x40;
    }

    void expect(bool on) const {
        CHECK(blocks[1].bytes[0x48] == on);
        CHECK(blocks[2].bytes[0x3C] == on);
        CHECK(blocks[3].bytes[0x28] == on);
        CHECK(blocks[1].bytes[0x40] == (on ? 0x0A : 2));
        CHECK(blocks[4].bytes[0] == (on ? 0x11 : 1));
        CHECK(blocks[5].bytes[0xB0] == (on ? 0x48 : 0x40));
    }
};

struct Fixture {
    Frame verified{true}, predicted{false};
    Update slot = &OriginalUpdate;
    Update original = &OriginalUpdate;
    uintptr_t lookup = uintptr_t(&OriginalUpdate);
    uintptr_t lookupSlot = uintptr_t(&lookup);
    uintptr_t assetClass[24]{};

    // A local session for the read-only ownership checks in EnsureSimBridgeInstalled.
    struct Object {
        uint8_t data[0x480]{};
        void link(size_t offset, const void* p) { std::memcpy(data + offset, &p, sizeof(p)); }
    } klass, statics, view, handler, session, root, frames, players, quantum, net, localClass, map, list, refs;

    Fixture() {
        assetClass[0xB8 / 8] = uintptr_t(&lookupSlot);
        klass.link(0xb8, &statics);
        statics.link(0x20, &view);
        view.link(0x1b0, &handler);
        view.link(0x70, &players);
        handler.link(0x28, &session);
        session.data[0x14] = 4;
        session.data[0x400] = session.data[0x2b4] = 1;
        session.link(0x448, &root);
        session.link(0x450, &quantum);
        quantum.data[0x90] = 1;
        quantum.link(0x108, &root);
        quantum.link(0x48, &net);
        net.link(0, &localClass);
        net.link(0x18, &quantum);
        quantum.link(0x10, &map);
        map.link(0x10, &list);
        list.link(0x10, &refs);
        list.data[0x18] = refs.data[0x18] = refs.data[0x20] = 1;
        players.link(0x18, &root);
        root.link(0x10, &frames);
        frames.link(0x10, &verified);
        frames.link(0x18, &predicted);
    }
    void tick() {
        const int before = updates;
        slot(this, verified.data, nullptr);
        slot(this, predicted.data, nullptr);
        CHECK(updates == before + 2);
    }
};

void RefreshFrames(TrainerEngine::Impl& engine, ActiveWorldContext& world, Fixture& game) {
    world.game = uintptr_t(&game);
    world.verifiedFrame = uintptr_t(&game.verified);
    world.predictedFrame = uintptr_t(&game.predicted);
    CHECK(InitFrameEcsHeader(engine.proc, world.verifiedFrame, world.verEcs));
    CHECK(InitFrameEcsHeader(engine.proc, world.predictedFrame, world.predEcs));
    CHECK(BindHeroToFrameCache(engine.proc, world.verEcs, world.hero));
    CHECK(BindHeroToFrameCache(engine.proc, world.predEcs, world.hero));
    world.verHealthLoc = GetHeroComponentLoc(engine.proc, world.verEcs, ids[1]);
    world.predHealthLoc = GetHeroComponentLoc(engine.proc, world.predEcs, ids[1]);
    CHECK(world.verHealthLoc.Valid() && world.predHealthLoc.Valid());
}

ActiveWorldContext Setup(TrainerEngine::Impl& engine, HANDLE parent, Fixture* game) {
    engine.ownerWindow = uintptr_t(CreateWindowW(L"STATIC", L"Lifetime test", WS_POPUP,
        0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr));
    CHECK(engine.ownerWindow);
    engine.proc.moonknightVenompoolProcessHandle_ = parent;
    engine.proc.pid_ = GetProcessId(parent);
    engine.simTargets.targetsResolved = true;
    engine.simTargets.assetOptClass = uintptr_t(game->assetClass);
    engine.simTargets.vtableSlotAddr = uintptr_t(&game->slot);
    CHECK(engine.proc.Read(uintptr_t(&game->original), engine.simTargets.origUpdate));
    engine.compIds.health = ids[1];
    engine.compIds.stamina = ids[2];
    engine.compIds.focus = ids[3];
    engine.compIds.specialState = ids[4];
    engine.compIds.aiTargetable = ids[5];
    engine.compIds.inventory = ids[6];
    engine.compIds.heroInventory = 7;
    engine.compIds.equipment = 8;
    engine.compIds.hero = 9;
    engine.compIds.playerController = 10;
    engine.runtimeResolved = true;
    engine.viewFrameClass = uintptr_t(&game->klass);
    engine.localNetworkClass = uintptr_t(&game->localClass);
    bool verified = false, predicted = false;
    ActiveWorldContext world{};
    CHECK(engine.ResolveActiveWorld(world, verified, predicted));
    CHECK(world.access == WorldAccess::Local);
    engine.TransitionTo(world, world.access);
    CHECK(engine.EnsureSimBridgeInstalled());

    engine.lockHp = engine.lockStamina = engine.infiniteFocus = true;
    engine.invincible = engine.invisible = engine.infiniteDurability = true;
    engine.ApplyRealTimeToggles(world);
    return world;
}

int Writer(HANDLE parent, Fixture* game, HANDLE ready) {
    TrainerEngine::Impl engine;
    Setup(engine, parent, game);
    CHECK(SetEvent(ready));
    Sleep(10000);
    return 2;
}

void ForcedExit(bool wholeJob) {
    Fixture game;
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    ScopedHandle ready(CreateEventW(&sa, TRUE, FALSE, nullptr));
    ScopedHandle parent(OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION |
        PROCESS_VM_READ | PROCESS_VM_WRITE, TRUE, GetCurrentProcessId()));
    CHECK(ready.Valid() && parent.Valid());
    wchar_t exe[MAX_PATH]{};
    CHECK(GetModuleFileNameW(nullptr, exe, MAX_PATH));
    std::wstring command = std::wstring(L"\"") + exe + L"\" " + std::to_wstring(uintptr_t(parent.h)) +
        L" " + std::to_wstring(uintptr_t(&game)) + L" " + std::to_wstring(uintptr_t(ready.h));
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    CHECK(CreateProcessW(exe, command.data(), nullptr, nullptr, TRUE, 0,
        nullptr, nullptr, &si, &pi));
    CloseHandle(pi.hThread);
    ScopedHandle writer(pi.hProcess);
    HANDLE events[]{ready.h, writer.h};
    CHECK(WaitForMultipleObjects(2, events, FALSE, 5000) == WAIT_OBJECT_0);
    game.tick();
    game.verified.expect(true);
    game.predicted.expect(true);
    CHECK(game.verified.item[0x10C] == 100 && game.predicted.item[0x10C] == 100);
    if (wholeJob) {
        ScopedHandle job(CreateJobObjectW(nullptr, nullptr));
        CHECK(job.Valid() && AssignProcessToJobObject(job.h, writer.h));
        CHECK(TerminateJobObject(job.h, 42));
    } else {
        CHECK(TerminateProcess(writer.h, 42));
    }
    CHECK(WaitForSingleObject(writer.h, 5000) == WAIT_OBJECT_0);
    game.tick();
    game.verified.expect(false);
    game.predicted.expect(false);
    for (auto* f : {&game.verified, &game.predicted}) {
        CHECK(f->item[0x10C] == 100);
        f->item[0x10C] -= 5;
        for (int id = 1; id <= 3; ++id) {
            CHECK(f->blocks[id].bytes[2] == 100);
            f->blocks[id].bytes[2] -= 10;
        }
    }
    game.tick();
    for (auto* f : {&game.verified, &game.predicted}) {
        CHECK(f->item[0x10C] == 95);
        for (int id = 1; id <= 3; ++id) CHECK(f->blocks[id].bytes[2] == 90);
    }
    std::puts(wholeJob ? "PASS: terminating the Windows job releases F1-F6"
                       : "PASS: forced termination releases F1-F6 on the next update");
}

struct LocalTest {
    Fixture game;
    TrainerEngine::Impl engine;
    ActiveWorldContext world = Setup(engine, OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION |
        PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, GetCurrentProcessId()), &game);

    SimBridgeMailbox& mailbox() {
        return *reinterpret_cast<SimBridgeMailbox*>(uintptr_t(game.slot) + kSimBridgePageSz);
    }

    void loseWindow() {
        CHECK(DestroyWindow(HWND(engine.ownerWindow)));
        engine.ownerWindow = 0;
    }

    void prepareReplacement(TrainerEngine::Impl& next) {
        next.proc.moonknightVenompoolProcessHandle_ = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION |
            PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, GetCurrentProcessId());
        next.proc.pid_ = GetCurrentProcessId();
        next.simTargets = engine.simTargets;
    }

    ~LocalTest() {
        DestroyWindow(HWND(engine.ownerWindow));
    }
};

void WorkerExit() {
    TrainerEngine trainer;
    auto& engine = *trainer.impl_;
    Fixture f;
    Setup(engine, OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION |
        PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, GetCurrentProcessId()), &f);
    const auto window = HWND(engine.ownerWindow);
    engine.RestoreAllToggledFlags();
    engine.gameAssembly.base = uintptr_t(&f.klass);
    engine.simTargets.shortcutReady = true;
    CHECK(trainer.Start(uintptr_t(window)));
    const auto start = GetTickCount64();
    uint64_t revision = 0;
    while (!revision) {
        const auto s = trainer.GetSnapshot();
        if (s.writeAllowed) {
            revision = s.worldRevision;
            break;
        }
        CHECK(GetTickCount64() - start < 3000);
        Sleep(1);
    }
    TogglePatch all{};
    all.lockHp = all.lockStamina = all.infiniteFocus = true;
    all.invincible = all.invisible = all.infiniteDurability = true;
    CHECK(trainer.SetToggles(revision, all));
    for (;;) {
        f.tick();
        const auto s = trainer.GetSnapshot();
        if (s.inWorld && s.lockHp && s.lockStamina && s.infiniteFocus && s.invincible &&
            s.invisible && s.infiniteDurability && !s.pendingToggleMask) break;
        CHECK(GetTickCount64() - start < 3000);
        Sleep(1);
    }
    f.verified.expect(true);
    f.predicted.expect(true);
    trainer.RequestStop();
    CHECK(WaitForSingleObject(engine.threadHandle, 2500) == WAIT_OBJECT_0);
    // A queued UI/network event can arrive before the service joins.
    CHECK(!trainer.SetLockHp(revision, true));
    CHECK(!engine.EnqueueCommand(revision, TrainerCommand{}));
    trainer.Stop();
    trainer.Stop();
    f.tick();
    f.verified.expect(false);
    f.predicted.expect(false);
    const auto stopped = trainer.GetSnapshot();
    CHECK(!stopped.connected && !stopped.inWorld && !stopped.lockHp && !stopped.infiniteDurability);
    CHECK(!engine.HasAnyActiveOrPendingToggle() && engine.commandQueue.empty());
    CHECK(DestroyWindow(window));
    std::puts("PASS: public Start, stop signal and idempotent join drain the real worker");
}

void ManualRelease() {
    LocalTest t;
    auto& v = t.game.verified;
    auto& p = t.game.predicted;
    v.blocks[1].bytes[0x48] = 1;          // preexisting infinite health
    v.blocks[4].bytes[0] = 0x11;          // invulnerability from an action
    p.blocks[1].bytes[0x40] = 0x0A;       // preexisting prevent-death
    p.blocks[5].bytes[0xB0] = 0x48;       // preexisting non-targetable
    t.game.tick();
    v.expect(true);
    p.expect(true);
    t.engine.invincible = false;
    t.engine.lockHp = false;
    t.engine.ApplyRealTimeToggles(t.world);
    t.game.tick();
    CHECK(v.blocks[1].bytes[0x48] == 1 && p.blocks[1].bytes[0x48] == 0);
    CHECK(v.blocks[1].bytes[0x40] == 2 && p.blocks[1].bytes[0x40] == 0x0A);
    CHECK(v.blocks[4].bytes[0] == 0x11 && p.blocks[4].bytes[0] == 1);
    CHECK(v.blocks[2].bytes[0x3C] == 1 && p.blocks[3].bytes[0x28] == 1);
    v.blocks[5].bytes[0xB0] |= 0x20;      // game adds another reason during use
    v.blocks[5].dirty = 0;
    t.engine.RestoreAllToggledFlags();
    t.game.tick();
    CHECK(v.blocks[5].bytes[0xB0] == 0x60 && p.blocks[5].bytes[0xB0] == 0x48);
    CHECK(v.blocks[5].dirty == 1);
    CHECK(v.blocks[2].bytes[0x3C] == 0 && p.blocks[3].bytes[0x28] == 0);
    t.engine.UninstallSimBridge();
    CHECK(t.game.slot == &OriginalUpdate);
    std::puts("PASS: independent release preserves original flags and new game reasons");
}

void PausedExit() {
    LocalTest t;
    t.game.tick();
    t.game.verified.expect(true);
    t.engine.stopRequested = true;
    t.engine.WorkerLoop();                 // no simulation updates during Stop
    t.game.tick();                         // resume after the worker has detached
    t.game.verified.expect(false);
    t.game.predicted.expect(false);
    std::puts("PASS: paused exit releases on resume without resolving the world again");
}

void MissingComponent() {
    LocalTest t;
    t.game.tick();
    auto& p = t.game.predicted;
    p.blocks[2].entity.version++;
    t.engine.ReleaseToggleRequest();        // world lookup briefly unavailable
    t.game.tick();
    t.game.verified.expect(false);
    CHECK(p.blocks[2].bytes[0x3C] == 1);    // never edit a reused slot
    p.blocks[2].entity.version--;
    t.game.tick();
    p.expect(false);
    std::puts("PASS: delayed restore retries after a transient component mismatch");
}

void InvalidStorage() {
    LocalTest t;
    auto& f = t.game.verified;
    auto& ss = f.sets[ids[4]];
    const auto original = ss;
    const auto hero = f.blocks[4].entity;
    for (int i = 0; i < 7; ++i) {
        ss = original;
        switch (i) {
        case 0: ss.denseBlockOffset = 0; break;          // overlaps the entity header
        case 1: ss.denseBlockSize = 8; break;
        case 2: ss.count = 0; break;
        case 3: ss.count = -1; break;
        case 4: ss.componentStride = INT32_MAX; break;  // integer overflow
        case 5: ss.denseBlockCapacity = INT32_MAX; break;
        case 6: ss.componentFlags = 1; break;           // never a singleton
        }
        t.game.tick();
        CHECK(f.blocks[4].entity == hero);
        CHECK(f.blocks[4].bytes[0] == 1 && !f.blocks[4].dirty);
        CHECK(!(t.mailbox().toggles.owned[0] & kToggleInvincible));
        CHECK(!GetHeroComponentLoc(t.engine.proc, t.world.verEcs, ids[4]).Valid());
    }
    ss = original;
    t.game.tick();
    f.expect(true);
    ss.count = 0;
    t.loseWindow();
    t.game.tick();
    CHECK(f.blocks[4].bytes[0] == 0x11);
    ss = original;
    t.game.tick();
    f.expect(false);
    std::puts("PASS: malformed or empty storage is skipped on apply and retried on release");
}

void InvalidMask() {
    LocalTest t;
    auto& f = t.game.verified;
    // One word per entity cannot hold component 94. An unrelated bit in
    // the following mask word must not authorize a write.
    f.field(0xBC, 0);
    f.masks[2] = 1ull << (ids[1] % 64);
    t.game.tick();
    CHECK(f.blocks[1].bytes[0x48] == 0);
    FrameEcsCache bad{};
    CHECK(InitFrameEcsHeader(t.engine.proc, uintptr_t(&f), bad));
    CHECK(BindHeroToFrameCache(t.engine.proc, bad, t.world.hero));
    CHECK(!GetHeroComponentLoc(t.engine.proc, bad, ids[1]).Valid());
    f.field(0xBC, 2);
    for (int count : {-1, 4097}) {
        f.field(0xD0, count);
        t.game.tick();
        CHECK(f.blocks[1].bytes[0x48] == 0);
    }
    f.field(0xD0, 176);
    t.game.tick();
    f.expect(true);
    t.loseWindow();
    t.game.tick();
    f.expect(false);
    std::puts("PASS: a short mask or invalid component table cannot authorize a toggle");
}

void NewHero() {
    LocalTest t;
    t.game.tick();
    t.engine.ReleaseToggleRequest();
    ++t.world.hero.version;
    for (auto* frame : {&t.game.verified, &t.game.predicted}) {
        frame->info[2] = t.world.hero;
        for (auto& block : frame->blocks) block.entity = t.world.hero;
    }
    RefreshFrames(t.engine, t.world, t.game);
    t.game.tick();
    t.game.predicted.expect(true);         // replacement hero owns these bits
    t.game.verified.blocks[1].bytes[0x48] = 0;
    t.engine.ApplyRealTimeToggles(t.world);
    t.game.tick();
    t.game.verified.expect(true);
    t.engine.RestoreAllToggledFlags();
    t.game.tick();
    CHECK(t.game.verified.blocks[1].bytes[0x48] == 0);
    t.game.predicted.expect(true);
    std::puts("PASS: ownership cannot leak across entity versions");
}

void RestartWhilePaused() {
    LocalTest t;
    t.game.tick();
    t.game.predicted.expect(true);
    DestroyWindow(HWND(t.engine.ownerWindow));
    t.engine.ownerWindow = 0;
    // Reattach before the simulation has even observed the previous exit.
    TrainerEngine::Impl next;
    const auto world = Setup(next, OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION |
        PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, GetCurrentProcessId()), &t.game);
    t.game.tick();
    t.game.verified.expect(false);
    t.game.predicted.expect(false);
    next.ApplyRealTimeToggles(world);
    t.game.tick();
    t.game.verified.expect(true);
    t.game.predicted.expect(true);
    DestroyWindow(HWND(next.ownerWindow));
    t.game.tick();
    t.game.verified.expect(false);
    t.game.predicted.expect(false);
    std::puts("PASS: restart while paused cannot inherit the previous request");
}

void ReplacedWorld() {
    LocalTest t;
    t.game.tick();
    t.engine.ReleaseToggleRequest();
    Fixture replacement;
    RefreshFrames(t.engine, t.world, replacement);
    replacement.slot = t.game.slot;
    t.engine.lockHp = t.engine.lockStamina = t.engine.infiniteFocus = false;
    t.engine.infiniteDurability = false;
    for (int i = 0; i < 3; ++i) {
        t.engine.ApplyRealTimeToggles(t.world);
        replacement.tick();
    }
    CHECK(replacement.verified.blocks[1].bytes[0x40] == 0x0A);
    CHECK(replacement.predicted.blocks[5].bytes[0xB0] == 0x48);
    t.engine.RestoreAllToggledFlags();
    replacement.tick();
    replacement.verified.expect(false);
    replacement.predicted.expect(false);
    std::puts("PASS: replacing both frames cannot permanently block the new world");
}

void CommandIsolation() {
    LocalTest t;
    auto& mb = *reinterpret_cast<SimBridgeMailbox*>(uintptr_t(t.game.slot) + kSimBridgePageSz);
    // Use a cancelled request so no game functions are needed. Predicted
    // must apply the toggles without consuming the one-shot command.
    mb.cancelled = 1;
    mb.op = kSimOpTriggerShortcut;
    mb.pendingSeq = 23;
    t.game.slot(&t.game, t.game.predicted.data, nullptr);
    t.game.predicted.expect(true);
    CHECK(mb.handledSeq == 0 && mb.inHookCount == 0);
    t.game.slot(&t.game, t.game.verified.data, nullptr);
    t.game.verified.expect(true);
    CHECK(mb.handledSeq == 23 && mb.resultCode == -4 && mb.inHookCount == 0);
    t.engine.RestoreAllToggledFlags();
    t.game.tick();
    CHECK(mb.handledSeq == 23 && mb.resultCode == -4 && mb.inHookCount == 0);
    t.game.verified.expect(false);
    t.game.predicted.expect(false);
    std::puts("PASS: one-shot commands still run only on the verified frame");
}

void LostBeforeFirstUpdate() {
    LocalTest t;
    CHECK(DestroyWindow(HWND(t.engine.ownerWindow)));
    t.engine.ownerWindow = 0;
    t.game.tick();
    t.game.verified.expect(false);
    t.game.predicted.expect(false);
    std::puts("PASS: a queued toggle cannot activate after the window is gone");
}

void RemovedHero() {
    LocalTest t;
    t.game.tick();
    t.engine.ReleaseToggleRequest();
    // The old slot became inactive. A different slot now holds the hero.
    t.world.hero = {0, INT32_MIN + 4};
    for (auto* f : {&t.game.verified, &t.game.predicted}) {
        f->info[2] = {};
        f->info[0] = t.world.hero;
        for (size_t i = 0; i < 4; ++i) {
            f->masks[i] = f->masks[i + 4];
            f->masks[i + 4] = 0;
        }
        for (auto& block : f->blocks) {
            block.entity = t.world.hero;
            block.lookup[0] = 0;
            block.lookup[1] = 0xFFFF;
        }
        f->blocks[1].bytes[0x48] = 0;
    }
    RefreshFrames(t.engine, t.world, t.game);
    for (int i = 0; i < 3; ++i) {
        t.engine.ApplyRealTimeToggles(t.world);
        t.game.tick();
    }
    t.game.verified.expect(true);
    t.game.predicted.expect(true);
    t.engine.RestoreAllToggledFlags();
    t.game.tick();
    CHECK(t.game.verified.blocks[1].bytes[0x48] == 0);
    CHECK(t.game.predicted.blocks[1].bytes[0x40] == 0x0A);
    std::puts("PASS: a despawned hero cannot block a new entity index");
}

// Run the production update on two local frames with P1 and P2 in different
// dense blocks. P2 is local. "peer" represents P1 here. "remote" is an
// untouched data fixture with no input stream or simulation of its own.
void SharedFlagIsolation() {
    LocalTest t;
    auto& e = t.engine;
    auto& g = t.game;
    e.RestoreAllToggledFlags();
    g.tick();
    e.UninstallSimBridge();
    Fixture peer, remote;
    g.refs.data[0x20] = 2;
    g.session.data[kOffSessionDefinitionType] = 2;
    g.quantum.data[kOffQuantumMode] = 0;
    g.net.link(0, &g.view);
    uintptr_t blocks[2][11][2]{};
    for (int k = 0; k < 2; ++k) {
        auto& f = k ? g.predicted : g.verified;
        auto& p = k ? peer.predicted : peer.verified;
        f.field(kOffFrameActivePlayers, 3);
        f.info[0] = {0, INT32_MIN + 8};
        for (int i = 0; i < 4; ++i) f.masks[i] = f.masks[i + 4];
        for (int i : {1, 2, 3, 4, 5, 6, 9, 10}) {
            p.blocks[i].entity = f.info[0];
            blocks[k][i][0] = uintptr_t(&p.blocks[i]);
            blocks[k][i][1] = uintptr_t(&f.blocks[i]);
            auto& ss = f.sets[ids[i]];
            ss.denseBlockArray = uintptr_t(blocks[k][i]);
            ss.denseBlockArrayCount = ss.count = 2;
            f.blocks[i].lookup[0] = 0;
            f.blocks[i].lookup[1] = 1;
        }
        f.blocks[10].bytes[kOffPlayerCtrlPlayerRef] = 2;
        std::memcpy(p.blocks[10].bytes + kOffPlayerCtrlHero, f.info, sizeof(EntityRef));
        p.blocks[9].bytes[kOffHeroCharacterRef] = 9;
    }
    bool v = false, p = false;
    ActiveWorldContext w{};
    CHECK(e.ResolveActiveWorld(w, v, p) && w.access == WorldAccess::Coop && w.playerRef == 2);
    e.TransitionTo(w, w.access);
    CHECK(e.EnsureSimBridgeInstalled());
    // Reduced hit model for the two relevant reasons only. It is not the
    // game's combat solver. A direct health cost can skip damage immunity.
    auto modelHit = [](const Frame& f, bool directCost) {
        constexpr int health = 37, cost = 100;
        if (!directCost && (f.blocks[4].bytes[kOffSpecialStateFlags] & kSpecialStateInvincible)) return health;
        const int floor = (f.blocks[1].bytes[kOffHealthPreventDeath] & kPreventDeathDebugFlag) ? 1 : 0;
        return std::max(floor, health - cost);
    };
    // F1 restores the current amount without enabling either F4 reason.
    e.lockHp = true;
    e.ApplyRealTimeToggles(w);
    g.tick();
    for (auto* f : {&g.verified, &g.predicted}) {
        CHECK(ReadSlot<int64_t>(f->blocks[1].bytes, 0) == 100 * kFpOne);
        CHECK(f->blocks[1].bytes[kOffHealthInfiniteEnabled] == 1);
        CHECK(!(f->blocks[1].bytes[kOffHealthPreventDeath] & kPreventDeathDebugFlag));
        CHECK(!(f->blocks[4].bytes[kOffSpecialStateFlags] & kSpecialStateInvincible));
        const int64_t injured = 37 * kFpOne;
        std::memcpy(f->blocks[1].bytes, &injured, sizeof(injured));
    }
    e.lockHp = false;
    // F4 needs both conditions. A resource refill alone cannot pass this test.
    e.invincible = true;
    e.ApplyRealTimeToggles(w);
    CHECK(!e.confirmedControls);
    g.tick();
    e.ApplyRealTimeToggles(w);
    CHECK(e.confirmedControls == 8);
    for (auto* f : {&g.verified, &g.predicted}) {
        CHECK(f->blocks[1].bytes[kOffHealthPreventDeath] == 0x0A);
        CHECK(f->blocks[4].bytes[kOffSpecialStateFlags] == 0x11);
        CHECK(!f->blocks[1].bytes[kOffHealthInfiniteEnabled]);
        CHECK(ReadSlot<int64_t>(f->blocks[1].bytes, 0) == 37 * kFpOne);
        CHECK(modelHit(*f, false) == 37 && modelHit(*f, true) == 1);
        CHECK(f->blocks[5].bytes[kOffAiTargetableReasons] == 0x40);
    }
    CHECK(!modelHit(peer.predicted, false) && !modelHit(remote.predicted, false));
    // Manually clearing a flag in one frame must make F4 pending even when
    // either of the two reasons remains active in both frame images.
    g.predicted.blocks[4].bytes[kOffSpecialStateFlags] &= ~kSpecialStateInvincible;
    e.ApplyRealTimeToggles(w);
    CHECK(!e.confirmedControls);
    g.tick();
    g.verified.blocks[1].bytes[kOffHealthPreventDeath] &= ~kPreventDeathDebugFlag;
    e.ApplyRealTimeToggles(w);
    CHECK(!e.confirmedControls);
    g.tick();
    e.ApplyRealTimeToggles(w);
    CHECK(e.confirmedControls == 8);
    // Restore a predicted snapshot from the independent unmodified copy.
    // A subsequent simulation update must reassert the requested reasons.
    g.predicted.blocks[1].bytes[0x40] = remote.predicted.blocks[1].bytes[0x40];
    g.predicted.blocks[4].bytes[0] = remote.predicted.blocks[4].bytes[0];
    g.tick();
    CHECK(g.predicted.blocks[1].bytes[0x40] == 0x0A && g.predicted.blocks[4].bytes[0] == 0x11);
    e.invincible = false;
    e.invisible = true;
    e.ApplyRealTimeToggles(w);
    CHECK(!e.confirmedControls);
    g.tick();
    e.ApplyRealTimeToggles(w);
    CHECK(e.confirmedControls == 16);
    for (auto* f : {&g.verified, &g.predicted}) {
        CHECK(f->blocks[1].bytes[0x40] == 2 && f->blocks[4].bytes[0] == 1);
        CHECK(f->blocks[5].bytes[kOffAiTargetableReasons] == 0x48);
        CHECK(!modelHit(*f, false) && !modelHit(*f, true));
    }
    e.lockHp = e.lockStamina = e.infiniteFocus = e.invincible = true;
    e.ApplyRealTimeToggles(w);
    g.tick();
    g.verified.expect(true);
    g.predicted.expect(true);
    peer.verified.expect(false);
    peer.predicted.expect(false);
    remote.verified.expect(false);
    remote.predicted.expect(false);
    e.RestoreAllToggledFlags();
    g.tick();
    g.verified.expect(false);
    g.predicted.expect(false);
    e.UninstallSimBridge();
    CHECK(g.slot == &OriginalUpdate);
    std::puts("PASS local P2 F1-F5 isolation, overwritten prediction and release. Static reference only, no peer simulation.");
}

void NoBridge() {
    LocalTest t;
    t.engine.UninstallSimBridge();
    CHECK(t.game.slot == &OriginalUpdate);
    t.game.verified.blocks[1].bytes[2] = 60;
    t.engine.ApplyRealTimeToggles(t.world);
    t.game.tick();
    t.game.verified.expect(false);
    t.game.predicted.expect(false);
    CHECK(t.game.verified.blocks[1].bytes[2] == 100);
    std::puts("PASS: unavailable bridge allows only non-persistent refills");
}

void CopyBeforePredictedUpdate() {
    LocalTest t;
    auto& v = t.game.verified;
    auto& p = t.game.predicted;
    t.game.slot(&t.game, v.data, nullptr);
    v.expect(true);
    p.expect(false);
    // Quantum rollback copies the authoritative component data, but not the
    // trainer's separate ownership record, before Predicted runs.
    for (int i = 1; i <= 5; ++i) {
        std::memcpy(p.blocks[i].bytes, v.blocks[i].bytes, sizeof(p.blocks[i].bytes));
    }
    t.game.slot(&t.game, p.data, nullptr);
    p.expect(true);
    CHECK(DestroyWindow(HWND(t.engine.ownerWindow)));
    t.engine.ownerWindow = 0;
    t.game.tick();
    v.expect(false);
    p.expect(false);
    std::puts("PASS: resync between the two updates does not orphan copied bits");
}

void RollbackDuringRelease() {
    LocalTest t;
    t.game.tick();
    t.loseWindow();
    auto& v = t.game.verified;
    auto& p = t.game.predicted;
    t.game.slot(&t.game, p.data, nullptr); // Predicted resumed before Verified
    p.expect(false);
    v.expect(true);
    for (int i = 1; i <= 5; ++i) {
        std::memcpy(p.blocks[i].bytes, v.blocks[i].bytes, sizeof(p.blocks[i].bytes));
    }
    t.game.tick();
    v.expect(false);
    p.expect(false);
    CHECK(!t.mailbox().toggles.NeedsRelease());
    std::puts("PASS: rollback during reverse-order release cannot resurrect a lock");
}

void PartialCopy() {
    LocalTest t;
    auto& v = t.game.verified;
    auto& p = t.game.predicted;
    t.game.slot(&t.game, v.data, nullptr);
    // Only the dirty Health block arrives before the owner disappears.
    std::memcpy(p.blocks[1].bytes, v.blocks[1].bytes, sizeof(p.blocks[1].bytes));
    t.loseWindow();
    t.game.tick();
    v.expect(false);
    p.expect(false);
    std::puts("PASS: a copied Health block alone cannot strand HP or prevent-death");
}

void SustainedUpdates() {
    LocalTest t;
    for (int i = 0; i < 4096; ++i) {
        if (!(i % 32)) t.engine.ApplyRealTimeToggles(t.world);
        t.game.tick();
        t.game.verified.expect(true);
        t.game.predicted.expect(true);
    }
    t.loseWindow();
    t.game.tick();
    t.game.verified.expect(false);
    t.game.predicted.expect(false);
    std::puts("PASS: a live worker keeps its options across 8192 simulation callbacks");
}

// Old-owner tests use only the fixture in this process, with no new UI session.
bool RecoverFixture(TrainerEngine::Impl& e, const ActiveWorldContext* world = nullptr) {
    return e.InstallBridgeForSession(world, [&] { return e.proc.Pid() == GetCurrentProcessId(); });
}

void UpgradeAfterCrash() {
    for (uint32_t previous : {6u, 7u}) {
        LocalTest t;
        t.game.tick();
        t.loseWindow();
        auto& mb = t.mailbox();
        mb.stubVersion = previous;
        mb.toggles.requested = 63;            // old layout, six toggle bits
        *reinterpret_cast<uint32_t*>(uintptr_t(&mb) + 0xE4) = 0;
        TrainerEngine::Impl next;
        t.prepareReplacement(next);
        const auto before = t.game.slot;
        CHECK(!RecoverFixture(next));
        CHECK(t.game.slot == before);        // the old owner still needs a callback
        t.game.tick();
        t.game.verified.expect(false);
        t.game.predicted.expect(false);
        // After the legacy owner drains, the new session must be able to
        // enable and release the same toggles on both frames.
        Setup(next, next.proc.moonknightVenompoolProcessHandle_, &t.game);
        CHECK(t.game.slot != before);
        t.game.tick();
        t.game.verified.expect(true);
        t.game.predicted.expect(true);
        CHECK(DestroyWindow(HWND(next.ownerWindow)));
        t.game.tick();
        t.game.verified.expect(false);
        t.game.predicted.expect(false);
        next.UninstallSimBridge();
        CHECK(t.game.slot == &OriginalUpdate);
    }
    std::puts("PASS: upgrade drains a paused v6/v7 owner before replacing it");
}

void DifferentV6Layout() {
    LocalTest t;
    auto& mb = t.mailbox();
    mb.stubVersion = 6;
    mb.toggles = {};
    *reinterpret_cast<uint32_t*>(uintptr_t(&mb) + 0xE4) = 0;
    const uint64_t otherFields[] = {0x00007ff744532900ULL, 0x000001bd00001238ULL};
    std::memcpy(&mb.toggles, otherFields, sizeof(otherFields));
    const auto before = t.game.slot;
    TrainerEngine::Impl next;
    t.prepareReplacement(next);
    CHECK(RecoverFixture(next));
    CHECK(t.game.slot != before);
    CHECK(std::memcmp(&mb.toggles, otherFields, sizeof(otherFields)) == 0);
    next.UninstallSimBridge();
    std::puts("PASS: the alternate v6 command layout is never mistaken for live toggles");
}

void UpgradeRetiredHero() {
    LocalTest t;
    t.game.tick();
    auto& mb = t.mailbox();
    mb.stubVersion = 6;
    mb.layoutTag = 0;
    t.loseWindow();
    // The previous owner will never see the removed hero again. The new
    // world reuses the same EntityRef but both frame objects have changed.
    Fixture replacement;
    t.world.verifiedFrame = uintptr_t(&replacement.verified);
    t.world.predictedFrame = uintptr_t(&replacement.predicted);
    replacement.slot = t.game.slot;
    replacement.tick();
    CHECK(!mb.toggles.requested && mb.toggles.NeedsRelease());
    TrainerEngine::Impl next;
    t.prepareReplacement(next);
    CHECK(!RecoverFixture(next));  // no live world evidence yet
    CHECK(!RecoverFixture(next, &t.world)); // stale ECS cache
    RefreshFrames(next, t.world, replacement);
    CHECK(RecoverFixture(next, &t.world));
    CHECK(t.game.slot != replacement.slot);
    t.game.verified.expect(true);
    t.game.predicted.expect(true);
    replacement.verified.expect(false);
    replacement.predicted.expect(false);
    next.UninstallSimBridge();
    std::puts("PASS: retired legacy frames cannot block a new world indefinitely");
}

void LateForeignOwner() {
    LocalTest t;
    t.game.tick();
    t.loseWindow();
    t.game.tick();
    TrainerEngine::Impl waiting;
    t.prepareReplacement(waiting);
    CHECK(RecoverFixture(waiting));
    TrainerEngine::Impl active;
    Setup(active, OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION |
        PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, GetCurrentProcessId()), &t.game);
    t.game.tick();
    auto& mb = t.mailbox();
    const auto snapshot = mb;
    waiting.UninstallSimBridge();
    CHECK(std::memcmp(&mb, &snapshot, sizeof(mb)) == 0);
    CHECK(DestroyWindow(HWND(active.ownerWindow)));
    t.game.tick();
    t.game.verified.expect(false);
    t.game.predicted.expect(false);
    std::puts("PASS: an idle adopter cannot cancel the next live owner");
}

void UnknownBridge() {
    LocalTest t;
    auto& mb = t.mailbox();
    mb.stubVersion = 123;
    const auto before = t.game.slot;
    const auto snapshot = mb;
    TrainerEngine::Impl next;
    t.prepareReplacement(next);
    CHECK(!RecoverFixture(next));
    CHECK(t.game.slot == before && std::memcmp(&snapshot, &mb, sizeof(mb)) == 0);
    t.engine.RestoreAllToggledFlags();
    t.engine.UninstallSimBridge();
    CHECK(t.game.slot == before && std::memcmp(&snapshot, &mb, sizeof(mb)) == 0);
    std::puts("PASS: unknown layouts are untouched by both recovery and stop");
}

void StaleWriter() {
    LocalTest t;
    t.game.tick();
    auto& mb = t.mailbox();
    auto before = mb;
    t.game.slot = &OriginalUpdate;
    t.engine.lockHp = false;
    t.engine.ApplyRealTimeToggles(t.world);
    t.engine.RestoreAllToggledFlags();
    t.engine.UninstallSimBridge();
    CHECK(std::memcmp(&before, &mb, sizeof(mb)) == 0);
    CHECK(t.game.slot == &OriginalUpdate);
    std::puts("PASS: cached addresses cannot cancel or publish into a detached mailbox");
}

void PendingAfterCrash() {
    LocalTest t;
    t.game.tick();
    auto& mb = t.mailbox();
    mb.pendingSeq = 12;
    mb.op = 0xFFFF;                          // never dispatch a real game command
    t.loseWindow();
    TrainerEngine::Impl next;
    t.prepareReplacement(next);
    CHECK(!RecoverFixture(next));
    CHECK(mb.cancelled != 0);
    t.game.tick();
    CHECK(mb.handledSeq == 12 && mb.resultCode == -4);
    t.game.verified.expect(false);
    t.game.predicted.expect(false);
    CHECK(RecoverFixture(next));
    next.UninstallSimBridge();
    std::puts("PASS: reconnect cancels an unpublished result from a dead owner");
}

void StoppedWriter() {
    LocalTest t;
    t.game.tick();
    t.game.verified.expect(true);
    // No more successful publications, but the GUI has not been destroyed.
    for (int i = 0; i < 1024; ++i) t.game.tick();
    t.game.verified.expect(false);
    t.game.predicted.expect(false);
    CHECK(!t.mailbox().toggles.requested && !t.mailbox().toggles.NeedsRelease());
    // A valid writer should be able to rearm the same options.
    t.engine.ApplyRealTimeToggles(t.world);
    t.game.tick();
    t.game.verified.expect(true);
    t.game.predicted.expect(true);
    t.loseWindow();
    t.game.tick();
    t.game.verified.expect(false);
    t.game.predicted.expect(false);
    std::puts("PASS: a lost writer with a live window still releases both frames");
}

void StopDuringWork() {
    LocalTest t;
    t.game.tick();
    t.engine.stopRequested = true;
    auto& f = t.game.verified;
    f.blocks[1].bytes[2] = 65;
    f.item[0x10C] = 50;
    t.engine.ApplyRealTimeToggles(t.world);
    t.game.tick();
    CHECK(f.blocks[1].bytes[2] == 65 && f.item[0x10C] == 50);
    f.expect(false);
    t.game.predicted.expect(false);
    SimBridgeMailbox req{}, response{};
    req.op = 0xFFFF;
    const auto seq = t.mailbox().pendingSeq;
    t.engine.InvokeSimBridge(req, response, 1);
    CHECK(t.mailbox().pendingSeq == seq);
    std::puts("PASS: shutdown blocks further refills and command publication");
}

void NoRestartAfterCrash() {
    for (bool predictedFirst : {false, true}) {
        LocalTest t;
        t.game.tick();
        auto& mb = t.mailbox();
        mb.pendingSeq = 27;
        mb.op = 0xFFFF;                   // a harmless, unknown command
        t.loseWindow();
        if (predictedFirst) {
            t.game.slot(&t.game, t.game.predicted.data, nullptr);
            CHECK(mb.handledSeq == 0);
        }
        t.game.tick();
        CHECK(mb.handledSeq == 27 && mb.resultCode == kSimResCancelled);
        t.game.verified.expect(false);
        t.game.predicted.expect(false);
    }
    std::puts("PASS: owner loss cancels a pending command even without a restart");
}

void VanishedWindow() {
    LocalTest t;
    t.game.tick();
    t.loseWindow();
    auto& f = t.game.predicted;
    f.blocks[1].bytes[2] = 70;
    f.item[0x10C] = 55;
    t.engine.ApplyRealTimeToggles(t.world);
    t.game.tick();
    CHECK(f.blocks[1].bytes[2] == 70 && f.item[0x10C] == 55);
    f.expect(false);
    t.game.verified.expect(false);
    std::puts("PASS: the worker cannot refill once its owner window disappears");
}

void SceneTransitionExit() {
    for (bool replaceFrames : {false, true}) {
        Fixture game;
        TrainerEngine::Impl engine;
        auto world = Setup(engine, OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION |
            PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, GetCurrentProcessId()), &game);
        // Set preexisting protection flags on both frames to ensure they survive.
        game.verified.blocks[1].bytes[0x48] = 1;    // preexisting HP infinite
        game.verified.blocks[4].bytes[0] = 0x11;    // preexisting invincible
        game.predicted.blocks[1].bytes[0x40] = 0x0A; // preexisting prevent-death
        game.predicted.blocks[5].bytes[0xB0] = 0x48; // preexisting non-targetable
        engine.ApplyRealTimeToggles(world);
        game.tick();
        game.verified.expect(true);
        game.predicted.expect(true);
        // Simulate loading screen / scene switch: ResolveActiveWorld fails temporarily.
        game.session.data[kOffSessionState] = 0;
        ActiveWorldContext probe{};
        bool v = false, p = false;
        CHECK(!engine.ResolveActiveWorld(probe, v, p));
        CHECK(engine.ReleaseToggleRequest());
        auto& mb = *reinterpret_cast<SimBridgeMailbox*>(uintptr_t(game.slot) + kSimBridgePageSz);
        CHECK(!mb.toggles.requested && mb.toggles.NeedsRelease());
        // Trainer exits / window destroyed during loading before simulation resumes.
        CHECK(DestroyWindow(HWND(engine.ownerWindow)));
        engine.ownerWindow = 0;
        if (!replaceFrames) {
            game.tick();
            // Trainer-owned bits released; preexisting flags preserved.
            CHECK(game.verified.blocks[1].bytes[0x48] == 1);
            CHECK(game.verified.blocks[1].bytes[0x40] == 2);
            CHECK(game.verified.blocks[2].bytes[0x3C] == 0);
            CHECK(game.verified.blocks[3].bytes[0x28] == 0);
            CHECK(game.verified.blocks[4].bytes[0] == 0x11);
            CHECK(game.verified.blocks[5].bytes[0xB0] == 0x40);
            CHECK(game.predicted.blocks[1].bytes[0x48] == 0);
            CHECK(game.predicted.blocks[1].bytes[0x40] == 0x0A);
            CHECK(game.predicted.blocks[2].bytes[0x3C] == 0);
            CHECK(game.predicted.blocks[3].bytes[0x28] == 0);
            CHECK(game.predicted.blocks[4].bytes[0] == 1);
            CHECK(game.predicted.blocks[5].bytes[0xB0] == 0x48);
            CHECK(!mb.toggles.owned[0] && !mb.toggles.owned[1] && !mb.toggles.pendingCopy &&
                  !mb.toggles.NeedsRelease());
            TrainerEngine::Impl cleanup;
            cleanup.proc.moonknightVenompoolProcessHandle_ = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION |
                PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, GetCurrentProcessId());
            cleanup.proc.pid_ = GetCurrentProcessId();
            cleanup.simTargets = engine.simTargets;
            CHECK(RecoverFixture(cleanup));
            cleanup.UninstallSimBridge();
            CHECK(game.slot == &OriginalUpdate);
        } else {
            Fixture replacement;
            replacement.slot = game.slot;
            replacement.verified.blocks[1].bytes[0x48] = 1;
            replacement.predicted.blocks[5].bytes[0xB0] = 0x48;
            replacement.tick();
            // Stale ownership cannot touch replacement frames.
            CHECK(replacement.verified.blocks[1].bytes[0x48] == 1);
            CHECK(replacement.verified.blocks[1].bytes[0x40] == 2);
            CHECK(replacement.verified.blocks[2].bytes[0x3C] == 0);
            CHECK(replacement.verified.blocks[3].bytes[0x28] == 0);
            CHECK(replacement.verified.blocks[4].bytes[0] == 1);
            CHECK(replacement.verified.blocks[5].bytes[0xB0] == 0x40);
            CHECK(replacement.predicted.blocks[1].bytes[0x48] == 0);
            CHECK(replacement.predicted.blocks[1].bytes[0x40] == 2);
            CHECK(replacement.predicted.blocks[5].bytes[0xB0] == 0x48);
            // Next trainer retires orphaned owned/pendingCopy bits on replacement frames.
            TrainerEngine::Impl next;
            next.proc.moonknightVenompoolProcessHandle_ = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION |
                PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, GetCurrentProcessId());
            next.proc.pid_ = GetCurrentProcessId();
            next.ownerWindow = uintptr_t(CreateWindowW(L"STATIC", L"Scene transition next", WS_POPUP,
                0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr));
            CHECK(next.ownerWindow);
            next.simTargets = engine.simTargets;
            ActiveWorldContext newWorld = world;
            RefreshFrames(next, newWorld, replacement);
            CHECK(RecoverFixture(next, &newWorld));
            CHECK(!next.BindToggles(newWorld)); // retires stale owned/pendingCopy bits
            CHECK(!mb.toggles.owned[0] && !mb.toggles.owned[1] && !mb.toggles.pendingCopy &&
                  !mb.toggles.NeedsRelease());
            CHECK(next.BindToggles(newWorld));
            next.UninstallSimBridge();
            CHECK(game.slot == &OriginalUpdate && DestroyWindow(HWND(next.ownerWindow)));
        }
    }
    std::puts("PASS: scene-transition exit releases same frames or retires replacement frames cleanly");
}

void WeightlessLifecycle() {
    Fixture game;
    constexpr int kStatsId = 42;
    auto initStats = [&](Frame& f) {
        f.masks[4 + kStatsId / 64] |= 1ULL << (kStatsId % 64);
        auto& ss = f.sets[kStatsId];
        auto& blk = f.blocks[7];
        ss.componentId = kStatsId;
        ss.componentStride = sizeof(blk.bytes);
        ss.denseBlockCapacity = 1;
        ss.denseBlockOffset = 8;
        ss.denseBlockSize = ss.denseBlockOffset + ss.componentStride;
        ss.lookupPtr = uintptr_t(blk.lookup);
        ss.denseBlockArray = uintptr_t(&blk.ptr);
        ss.denseBlockArrayCount = 1;
        ss.count = 1;
        ss.trackChanges = 1;
        ss.denseBlockChanged = uintptr_t(&blk.dirty);
    };
    initStats(game.verified);
    initStats(game.predicted);

    auto seedHeavy = [&](Frame& f) {
        const uint64_t heavyWeight = 0x123456789ABCDEF0ULL;
        const int64_t heavyRatio = 52428LL;  // ~0.80
        const int64_t slowMove = 58982LL;    // ~0.90x
        const int32_t heavyCls = 2;          // Heavy
        const int64_t slowRegen = 45875LL;   // ~0.70x
        std::memcpy(f.blocks[7].bytes + kOffStatsEquippedWeight, &heavyWeight, sizeof(heavyWeight));
        f.blocks[7].bytes[kOffStatsUpdateRequested] = 0;
        std::memcpy(f.blocks[9].bytes + kOffHeroLoadRatio, &heavyRatio, sizeof(heavyRatio));
        std::memcpy(f.blocks[9].bytes + kOffHeroMoveSpeedMult, &slowMove, sizeof(slowMove));
        std::memcpy(f.blocks[9].bytes + kOffHeroWeightClass, &heavyCls, sizeof(heavyCls));
        std::memcpy(f.blocks[2].bytes + kOffStaminaWeightClassRegen, &slowRegen, sizeof(slowRegen));
        f.blocks[7].dirty = f.blocks[9].dirty = f.blocks[2].dirty = 0;
    };
    seedHeavy(game.verified);
    seedHeavy(game.predicted);

    TrainerEngine::Impl engine;
    HANDLE self = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION |
        PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, GetCurrentProcessId());
    CHECK(self != nullptr);
    auto world = Setup(engine, self, &game);
    engine.compIds.stats = kStatsId;
    engine.compIds.hero = ids[9];
    engine.compIds.stamina = ids[2];
    engine.qolWeightless.store(true);

    // 1) Enable: overrides all 5 fields on Verified + Predicted and marks dirty.
    CHECK(engine.PublishWeightless(world, true));
    game.tick();
    auto& mb = *reinterpret_cast<SimBridgeMailbox*>(uintptr_t(game.slot) + kSimBridgePageSz);
    CHECK(mb.weightless.requested == 1u && mb.weightless.owned[0] == 1 && mb.weightless.owned[1] == 1);
    for (const auto* f : {&game.verified, &game.predicted}) {
        uint64_t ew = 1;
        int64_t lr = 1, mv = 0, sr = 0;
        int32_t wc = 9;
        std::memcpy(&ew, f->blocks[7].bytes + kOffStatsEquippedWeight, 8);
        std::memcpy(&lr, f->blocks[9].bytes + kOffHeroLoadRatio, 8);
        std::memcpy(&mv, f->blocks[9].bytes + kOffHeroMoveSpeedMult, 8);
        std::memcpy(&wc, f->blocks[9].bytes + kOffHeroWeightClass, 4);
        std::memcpy(&sr, f->blocks[2].bytes + kOffStaminaWeightClassRegen, 8);
        CHECK(ew == 0ULL && lr == 0LL && mv == kWeightlessMoveSpeedMult &&
              wc == 0 && sr == kWeightlessStaminaRegen);
        CHECK(f->blocks[7].dirty == 1 && f->blocks[9].dirty == 1 && f->blocks[2].dirty == 1);
    }

    // 2) Steady tick with values already at Featherweight does not re-dirty blocks.
    game.verified.blocks[7].dirty = game.verified.blocks[9].dirty = game.verified.blocks[2].dirty = 0;
    game.predicted.blocks[7].dirty = game.predicted.blocks[9].dirty = game.predicted.blocks[2].dirty = 0;
    game.tick();
    CHECK(game.verified.blocks[7].dirty == 0 && game.verified.blocks[9].dirty == 0 && game.verified.blocks[2].dirty == 0);
    CHECK(game.predicted.blocks[7].dirty == 0 && game.predicted.blocks[9].dirty == 0 && game.predicted.blocks[2].dirty == 0);

    // 3) Manual disable: clears owned and triggers native StatsComponent.m_updateRequested = 1.
    CHECK(engine.ReleaseWeightlessRequest());
    game.tick();
    CHECK(mb.weightless.requested == 0u && mb.weightless.owned[0] == 0 && mb.weightless.owned[1] == 0);
    CHECK(game.verified.blocks[7].bytes[kOffStatsUpdateRequested] == 1 && game.verified.blocks[7].dirty == 1);
    CHECK(game.predicted.blocks[7].bytes[kOffStatsUpdateRequested] == 1 && game.predicted.blocks[7].dirty == 1);

    // 4) Out-of-bounds stride guard: shrink Stats stride below EquippedWeight+8 -> must skip Stats safely.
    seedHeavy(game.verified);
    seedHeavy(game.predicted);
    game.verified.sets[kStatsId].componentStride = static_cast<int32_t>(kOffStatsEquippedWeight + 4);
    game.verified.sets[kStatsId].denseBlockSize = 8 + game.verified.sets[kStatsId].componentStride;
    CHECK(engine.PublishWeightless(world, true));
    game.tick();
    uint64_t untouchedEw = 0;
    std::memcpy(&untouchedEw, game.verified.blocks[7].bytes + kOffStatsEquippedWeight, 8);
    CHECK(untouchedEw == 0x123456789ABCDEF0ULL && game.verified.blocks[7].dirty == 0);
    // Restore Stats stride and re-tick so both frames own weightless cleanly.
    game.verified.sets[kStatsId].componentStride = sizeof(game.verified.blocks[7].bytes);
    game.verified.sets[kStatsId].denseBlockSize = 8 + game.verified.sets[kStatsId].componentStride;
    game.tick();
    std::memcpy(&untouchedEw, game.verified.blocks[7].bytes + kOffStatsEquippedWeight, 8);
    CHECK(untouchedEw == 0ULL);

    // 5) Component table upper-bound (>4096) guard: bails safely without modifying payload.
    game.verified.field(0xD0, 4097);
    const uint64_t sentinelEw = 0x55AA55AA55AA55AAULL;
    std::memcpy(game.verified.blocks[7].bytes + kOffStatsEquippedWeight, &sentinelEw, 8);
    game.tick();
    std::memcpy(&untouchedEw, game.verified.blocks[7].bytes + kOffStatsEquippedWeight, 8);
    CHECK(untouchedEw == sentinelEw);
    game.verified.field(0xD0, 176);
    game.tick();

    // 6) Process / window death self-heal: destroying owner HWND auto-clears requested & sets m_updateRequested = 1.
    game.verified.blocks[7].bytes[kOffStatsUpdateRequested] = 0;
    game.predicted.blocks[7].bytes[kOffStatsUpdateRequested] = 0;
    game.verified.blocks[7].dirty = game.predicted.blocks[7].dirty = 0;
    CHECK(DestroyWindow(HWND(engine.ownerWindow)));
    engine.ownerWindow = 0;
    game.tick();
    CHECK(mb.weightless.requested == 0u && mb.weightless.owned[0] == 0 && mb.weightless.owned[1] == 0);
    CHECK(game.verified.blocks[7].bytes[kOffStatsUpdateRequested] == 1 && game.verified.blocks[7].dirty == 1);
    CHECK(game.predicted.blocks[7].bytes[kOffStatsUpdateRequested] == 1 && game.predicted.blocks[7].dirty == 1);

    engine.UninstallSimBridge();
    CHECK(game.slot == &OriginalUpdate);
    std::puts("PASS: NrfwWeightlessUpdate enable, disable self-heal, crash auto-restore, and bounds guards");
}

void SoloNoPredictedUpdateDeadlock() {
    Fixture game;
    TrainerEngine::Impl engine;
    engine.ownerWindow = uintptr_t(CreateWindowW(L"STATIC", L"Solo pendingCopy test", WS_POPUP,
        0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr));
    CHECK(engine.ownerWindow);
    engine.proc.moonknightVenompoolProcessHandle_ = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION |
        PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, GetCurrentProcessId());
    engine.proc.pid_ = GetCurrentProcessId();
    engine.simTargets.targetsResolved = true;
    engine.simTargets.assetOptClass = uintptr_t(game.assetClass);
    engine.simTargets.vtableSlotAddr = uintptr_t(&game.slot);
    CHECK(engine.proc.Read(uintptr_t(&game.original), engine.simTargets.origUpdate));
    engine.compIds.health = ids[1];
    engine.compIds.stamina = ids[2];
    engine.compIds.focus = ids[3];
    engine.compIds.specialState = ids[4];
    engine.compIds.aiTargetable = ids[5];
    engine.compIds.inventory = ids[6];
    engine.compIds.heroInventory = 7;
    engine.compIds.equipment = 8;
    engine.compIds.hero = 9;
    engine.compIds.playerController = 10;
    engine.runtimeResolved = true;
    engine.viewFrameClass = uintptr_t(&game.klass);
    engine.localNetworkClass = uintptr_t(&game.localClass);

    bool v = false, p = false;
    ActiveWorldContext world{};
    CHECK(engine.ResolveActiveWorld(world, v, p) && world.access == WorldAccess::Local);
    engine.TransitionTo(world, world.access);
    engine.lastKnownWorld = world;
    CHECK(engine.EnsureSimBridgeInstalled(&world));

    auto& mb = *reinterpret_cast<SimBridgeMailbox*>(uintptr_t(game.slot) + kSimBridgePageSz);

    // F1 on, Verified-only update (solo mode never calls Predicted Update).
    engine.lockHp = true;
    engine.ApplyRealTimeToggles(world);
    game.slot(&game, game.verified.data, nullptr);
    CHECK(game.verified.blocks[1].bytes[kOffHealthInfiniteEnabled] == 1);
    CHECK((mb.toggles.owned[0] & kToggleHp) != 0);
    CHECK((mb.toggles.pendingCopy & kToggleHp) != 0);

    // Simulate dirty copy Verified -> Predicted before Predicted runs.
    std::memcpy(game.predicted.blocks[1].bytes, game.verified.blocks[1].bytes,
                sizeof(game.predicted.blocks[1].bytes));
    CHECK(game.predicted.blocks[1].bytes[kOffHealthInfiniteEnabled] == 1);

    // F1 off, Verified-only update clears owned[0] while leaving pendingCopy = kToggleHp.
    engine.lockHp = false;
    engine.ApplyRealTimeToggles(world);
    game.slot(&game, game.verified.data, nullptr);
    CHECK(mb.toggles.requested == 0 && mb.toggles.owned[0] == 0 && mb.toggles.owned[1] == 0);
    CHECK(mb.toggles.pendingCopy == kToggleHp);
    CHECK(game.verified.blocks[1].bytes[kOffHealthInfiniteEnabled] == 0);

    // Sync clean Verified -> Predicted (game naturally cleared Predicted HP flag).
    std::memcpy(game.predicted.blocks[1].bytes, game.verified.blocks[1].bytes,
                sizeof(game.predicted.blocks[1].bytes));
    CHECK(game.predicted.blocks[1].bytes[kOffHealthInfiniteEnabled] == 0);

    // Force rebind (clears cached toggleBinding): BindToggles must prune clean pendingCopy and bind immediately.
    engine.toggleBinding = {};
    engine.lockHp = true;
    engine.ApplyRealTimeToggles(world);
    CHECK(mb.toggles.pendingCopy == 0);
    CHECK(engine.toggleBinding.hero == world.hero);
    CHECK((mb.toggles.requested & kToggleHp) != 0);
    game.slot(&game, game.verified.data, nullptr);
    CHECK(game.verified.blocks[1].bytes[kOffHealthInfiniteEnabled] == 1);

    // Toggle off again with clean Predicted leaving pendingCopy = kToggleHp.
    engine.lockHp = false;
    engine.ApplyRealTimeToggles(world);
    game.slot(&game, game.verified.data, nullptr);
    std::memcpy(game.predicted.blocks[1].bytes, game.verified.blocks[1].bytes,
                sizeof(game.predicted.blocks[1].bytes));
    CHECK(mb.toggles.pendingCopy == kToggleHp);

    // UninstallSimBridge must prune clean pendingCopy and restore &OriginalUpdate cleanly.
    const ULONGLONG t0 = GetTickCount64();
    engine.UninstallSimBridge();
    const ULONGLONG elapsed = GetTickCount64() - t0;
    CHECK(game.slot == &OriginalUpdate);
    CHECK(mb.toggles.pendingCopy == 0);
    CHECK(elapsed < 250);
    CHECK(DestroyWindow(HWND(engine.ownerWindow)));
    std::puts("PASS: solo Verified-only pendingCopy prunes cleanly on rebind and uninstall");
}

void RebuildSameVersionBridgeReplacement() {
    LocalTest t;
    t.game.tick();
    t.engine.RestoreAllToggledFlags();
    t.game.tick();
    auto& mb = t.mailbox();
    CHECK(!mb.toggles.requested && !mb.toggles.NeedsRelease());
    CHECK(mb.stubVersion == kSimBridgeVersion && mb.layoutTag == kSimBridgeLayout);

    // Simulate previous rebuilt EXE exiting while leaving its bridge installed.
    t.loseWindow();
    const auto before = t.game.slot;
    DWORD oldProt = 0;
    CHECK(VirtualProtect(reinterpret_cast<void*>(before), kSimBridgePageSz, PAGE_EXECUTE_READWRITE, &oldProt));
    auto* stubBytes = reinterpret_cast<uint8_t*>(before);
    stubBytes[0] ^= 0xFF;
    DWORD dummy = 0;
    CHECK(VirtualProtect(reinterpret_cast<void*>(before), kSimBridgePageSz, oldProt, &dummy));

    TrainerEngine::Impl next;
    t.prepareReplacement(next);
    CHECK(RecoverFixture(next));
    CHECK(t.game.slot != before);

    next.UninstallSimBridge();
    CHECK(t.game.slot == &OriginalUpdate);
    std::puts("PASS: same-version modified stub triggers drain-and-replace");
}

void SimBridgeBoundsAndHelpers() {
    const auto stub = BuildSimBridgeStub();
    const auto stubWithRec = BuildSimBridgeStub(UpgradeRecovery{1, 1, 1, &nrfw::upgrade_costs::kBuild37072});
    const size_t multAsmSize = static_cast<size_t>(NrfwMultiplierUpdateEnd - NrfwMultiplierUpdate);
    std::printf("INFO: SimBridge v%u stub=%zu (withUpgradeRecovery=%zu) / %zu bytes, mailbox=%zu / %zu bytes, NrfwMultiplierUpdate=%zu bytes\n",
                kSimBridgeVersion, stub.size(), stubWithRec.size(), kSimBridgeCodeSz,
                sizeof(SimBridgeMailbox), kSimBridgeDataSz, multAsmSize);
    CHECK(!stub.empty() && stub.size() <= kSimBridgeCodeSz);
    CHECK(!stubWithRec.empty() && stubWithRec.size() <= kSimBridgeCodeSz);
    CHECK(stubWithRec.size() > stub.size());
    CHECK(sizeof(SimBridgeMailbox) <= kSimBridgeDataSz);
    CHECK(multAsmSize > 0 && multAsmSize < 1024);

    // 1) PackedStatValue round-trip & scaling with non-zero gear bonus across 1x..10x
    const uint32_t base100 = 100u << 16; // base=100.0 (exp=0, mant=6553600 < 2^26)
    const uint16_t pctPlus25 = PackStatOffsetField16(16384LL);  // +0.25 -> 1.25x
    const uint16_t comp120   = PackStatOffsetField16(13107LL);  // +0.20 -> ~1.20x
    const uint64_t vanillaZero = static_cast<uint64_t>(base100);
    const uint64_t vanillaGear = static_cast<uint64_t>(base100) |
        (static_cast<uint64_t>(pctPlus25) << 32) | (static_cast<uint64_t>(comp120) << 48);

    const double baseDispZero = EvalPackedStatDisplay(vanillaZero);
    const double baseDispGear = EvalPackedStatDisplay(vanillaGear);
    CHECK(std::fabs(baseDispZero - 100.0) < 0.01);
    CHECK(std::fabs(baseDispGear - 150.0) < 0.2);

    for (double mult : {1.0, 1.5, 2.0, 3.0, 5.0, 10.0}) {
        const int64_t multFp = static_cast<int64_t>(std::llround(mult * 65536.0));
        const uint64_t sZero = ScalePackedStatCompounding(vanillaZero, multFp);
        CHECK((sZero & 0x0000FFFFFFFFFFFFULL) == (vanillaZero & 0x0000FFFFFFFFFFFFULL));
        const double dZero = EvalPackedStatDisplay(sZero);
        CHECK(std::fabs(dZero - baseDispZero * mult) < 0.001);

        const uint64_t sGear = ScalePackedStatCompounding(vanillaGear, multFp);
        CHECK((sGear & 0x0000FFFFFFFFFFFFULL) == (vanillaGear & 0x0000FFFFFFFFFFFFULL));
        const double dGear = EvalPackedStatDisplay(sGear);
        CHECK(std::fabs(dGear - baseDispGear * mult) / (baseDispGear * mult) < 0.005);
    }
    // Verify negative delta & round-half-to-even carry promotion & clamping
    CHECK(UnpackStatOffsetField16(PackStatOffsetField16(-32768LL)) == -32768LL);
    CHECK(UnpackStatOffsetField16(PackStatOffsetField16(4095LL)) == 4096LL);
    CHECK(UnpackStatOffsetField16(PackStatOffsetField16(kPackedStatOffsetMaxDeltaFp * 2)) == kPackedStatOffsetMaxDeltaFp);

    // 2) Cerim Core Unlock-All strict filter rules (all 4 buckets verified from beta-all.jsonl)
    CHECK(IsEligibleCerimCoreForUnlockAll({false, 1, 0, false}));                     // 39 public shop cores
    CHECK(IsEligibleCerimCoreForUnlockAll({false, 0, 3072257246603617928LL, false})); // 6 visible boss ichor cores
    CHECK(IsEligibleCerimCoreForUnlockAll({true,  0, 1342584519787673437LL, false})); // 3 hidden boss ichor cores (cost=0)
    CHECK(!IsEligibleCerimCoreForUnlockAll({true,  1, 0, false}));                    // 15 unreleased hidden cores (cost=20!)
    CHECK(!IsEligibleCerimCoreForUnlockAll({true,  2, 0, false}));
    CHECK(!IsEligibleCerimCoreForUnlockAll({true,  0, 0, true}));                     // 19 ExtraConditions faction/chest cores
    CHECK(!IsEligibleCerimCoreForUnlockAll({false, 1, 0, true}));                     // ExtraConditions always rejected
    CHECK(!IsEligibleCerimCoreForUnlockAll({false, 0, 3072257246603617928LL, true}));
    CHECK(!IsEligibleCerimCoreForUnlockAll({false, 0, 0, false}));                    // Zero-cost non-ichor rejected

    // 3) Gather Drop catalog & LootItemFilter stackability rules
    CHECK(kResourceLootSourceCount == 49u);
    CHECK(IsResourceLootSourceGuid(1147639769189290294LL));  // horseshoeCrabLootSourceData
    CHECK(IsResourceLootSourceGuid(4555293537027968619LL));  // copperOreLootSourceData
    CHECK(!IsResourceLootSourceGuid(201659223859094910LL));  // lootSourceDefaultDestructible
    CHECK(!IsStackableGatherLootFilter(1));   // Weapon
    CHECK(!IsStackableGatherLootFilter(25));  // Helm
    CHECK(!IsStackableGatherLootFilter(27));  // Gloves
    CHECK(!IsStackableGatherLootFilter(62));  // Tool
    CHECK(!IsStackableGatherLootFilter(68));  // Ring
    CHECK(!IsStackableGatherLootFilter(82));  // CraftingRecipe
    CHECK(IsStackableGatherLootFilter(29));   // Potion
    CHECK(IsStackableGatherLootFilter(32));   // Resources
    CHECK(IsStackableGatherLootFilter(35));   // Seeds
    CHECK(IsStackableGatherLootFilter(59));   // Rock
    CHECK(IsStackableGatherLootFilter(71));   // Root
    CHECK(IsStackableGatherLootFilter(103));  // Ember
    CHECK(IsStackableGatherLootFilter(120));  // AmethystGem
    CHECK(IsStackableGatherLootFilter(140));  // TopazGem
    CHECK(IsStackableGatherLootFilter(141));  // Coal
    std::puts("PASS: SimBridge bounds, PackedStatValue math, Cerim Core filter, and gather loot rules");
}

void InstagibLifecycle() {
    Fixture game;
    TrainerEngine::Impl engine;
    HANDLE self = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION |
        PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, GetCurrentProcessId());
    CHECK(self != nullptr);
    engine.proc.moonknightVenompoolProcessHandle_ = self;
    auto* image = static_cast<uint8_t*>(VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    CHECK(image);
    const ModuleInfo module{uintptr_t(image), 4096, {}};
    auto* branch = image + 0x90;
    auto* cold = image + 0x300;
    const uint8_t lookup[] = {0x84,0xC0,0x0F,0x85,0,0,0,0,0x49,0x8B,0x5E,0x10,
                              0x49,0x8B,0xD5,0x4D,0x8B,0x84,0x24,0xE8,0,0,0};
    const uint8_t block[] = {0x48,0x8B,0x45,0x50,0xF6,0x80,0xA8,0x0C,0,0,8,0x0F,0x86,0,0,0,0,
                             0x49,0x8B,7,0x49,0x89,0x46,8,0xE9,0,0,0,0};
    std::memcpy(branch, lookup, sizeof(lookup));
    std::memcpy(cold, block, sizeof(block));
    auto link = [](uint8_t* disp, const uint8_t* to) {
        const int32_t rel = static_cast<int32_t>(to - (disp + 4));
        std::memcpy(disp, &rel, 4);
    };
    link(branch + 4, cold);
    link(cold + 13, branch + 8);
    link(cold + 25, branch + 8);
    auto resolve = [&] {
        return instagib::Match(engine.proc, module, module.base,
            uintptr_t(&WriteProcessMemory), uintptr_t(&FlushInstructionCache));
    };
    // Wrong flag, destination, return edge, consumer or out-of-image target must fail closed.
    for (auto* byte : {cold + 10, cold + 23, cold + 13, cold + 25, branch + 11, branch + 7}) {
        *byte ^= 1;
        CHECK(!resolve().address);
        *byte ^= 1;
    }
    const auto site = resolve();
    CHECK(site.address == uintptr_t(cold));
    engine.simTargets.instagibSite = site;
    DWORD old = 0;
    CHECK(VirtualProtect(image, 4096, PAGE_EXECUTE_READ, &old));
    auto world = Setup(engine, self, &game);
    auto& q = reinterpret_cast<SimBridgeMailbox*>(uintptr_t(game.slot) + kSimBridgePageSz)->qolToggles;
    CHECK(engine.CanUseInstagib(world));
    engine.activeAccessMode = AccessMode::ReadOnly;
    CHECK(!engine.CanUseInstagib(world));
    engine.activeAccessMode = AccessMode::RiskAll;
    auto shared = world;
    shared.access = WorldAccess::Coop;
    CHECK(!engine.CanUseInstagib(shared));
    game.predicted.field(kOffFrameActivePlayers, 3);
    CHECK(!engine.CanUseInstagib(world));
    game.predicted.field(kOffFrameActivePlayers, 1);
    engine.activeAccessMode = AccessMode::Default;
    // Build 37081 writes the victim's current HP to AmountRaw (+8) and then
    // subtracts AmountTaken (+16). Merely setting DebugFlags leaves HP > 0.
    auto hpAfterHit = [&](Frame& frame) {
        const uint8_t amountOffset = cold[23];
        CHECK(amountOffset == 8 || amountOffset == 16);
        int64_t response[3]{0, 9 * kFpOne, 7 * kFpOne};
        const int64_t hp = 100 * kFpOne;
        if (frame.blocks[9].bytes[kOffHeroDebugFlags] & kHeroDebugInstagib)
            response[amountOffset / sizeof(int64_t)] = hp;
        return hp - response[2];
    };
    game.verified.blocks[9].bytes[kOffHeroDebugFlags] = kHeroDebugInstagib;
    CHECK(hpAfterHit(game.verified) == 93 * kFpOne);
    game.verified.blocks[9].bytes[kOffHeroDebugFlags] = 0;
    engine.qolKeepItemsOnDeath = true;
    engine.qolInstagib = true;
    // On return from a loading screen the old callback may still be draining.
    engine.simBridgeInstalled = false;
    engine.ApplyRealTimeToggles(world);
    CHECK(engine.qolInstagib && q.requested == 0);
    engine.simBridgeInstalled = true;
    engine.ApplyRealTimeToggles(world);
    game.tick();
    CHECK(game.verified.blocks[9].bytes[kOffHeroDebugFlags] & kHeroDebugInstagib);
    CHECK(hpAfterHit(game.verified) == 0);
    CHECK(hpAfterHit(game.predicted) == 0);
    CHECK(q.instagibOwned && !q.instagibFailed);
    CHECK(!std::memcmp(cold, site.enabled.data(), site.enabled.size()));
    CHECK(!resolve().address); // do not claim another writer's correction
    game.tick();
    CHECK(hpAfterHit(game.verified) == 0);
    engine.qolInstagib = false;
    engine.ApplyRealTimeToggles(world);
    game.tick();
    CHECK(!q.instagibOwned && !q.instagibFailed);
    CHECK(!std::memcmp(cold, site.original.data(), site.original.size()));
    for (auto* frame : {&game.verified, &game.predicted}) {
        CHECK(frame->blocks[9].bytes[kOffHeroDebugFlags] == kHeroDebugKeepItemsOnDeath);
        CHECK(hpAfterHit(*frame) == 93 * kFpOne);
        frame->expect(true);
    }

    // Quantum can copy the enabled bit from Verified before Predicted runs.
    // A bit already present on Predicted before enable belongs to the game.
    auto& predFlags = game.predicted.blocks[9].bytes[kOffHeroDebugFlags];
    for (bool preExisting : {false, true}) {
        if (preExisting) predFlags |= kHeroDebugInstagib;
        engine.qolInstagib = true;
        engine.ApplyRealTimeToggles(world);
        game.slot(&game, game.verified.data, nullptr);
        predFlags = game.verified.blocks[9].bytes[kOffHeroDebugFlags];
        game.slot(&game, game.predicted.data, nullptr);
        engine.qolInstagib = false;
        engine.ApplyRealTimeToggles(world);
        game.tick();
        CHECK(bool(predFlags & kHeroDebugInstagib) == preExisting);
        CHECK(cold[23] == 8 && !q.instagibOwned);
    }
    predFlags = kHeroDebugKeepItemsOnDeath;

    // A conflicting editor must not be overwritten. Release retries only when
    // our exact window returns, including after loss of the original entity.
    engine.qolInstagib = true;
    engine.ApplyRealTimeToggles(world);
    game.tick();
    CHECK(q.instagibOwned);
    CHECK(engine.proc.Write<uint8_t>(uintptr_t(cold + 10), 4));
    game.tick();
    CHECK(q.instagibFailed && cold[10] == 4);
    engine.ApplyRealTimeToggles(world);
    game.tick();
    CHECK(!engine.qolInstagib && q.instagibOwned && cold[10] == 4);
    CHECK(engine.proc.Write<uint8_t>(uintptr_t(cold + 10), 8));
    game.verified.field(0xD0, 4097);
    game.slot(&game, game.verified.data, nullptr);
    CHECK(!q.instagibOwned && cold[23] == 8);
    game.verified.field(0xD0, 176);

    engine.qolInstagib = true;
    engine.ApplyRealTimeToggles(world);
    game.tick();
    CHECK(q.instagibOwned && cold[23] == 16);
    CHECK(engine.ReleaseToggleRequest());
    game.tick();
    auto& mb = *reinterpret_cast<SimBridgeMailbox*>(uintptr_t(game.slot) + kSimBridgePageSz);
    CHECK(!mb.toggles.requested && !mb.toggles.NeedsRelease());
    CHECK(DestroyWindow(HWND(engine.ownerWindow)));
    engine.ownerWindow = 0;
    // A replacement instance must cancel pending commands before waiting for
    // the old callback to restore the damage code, even with F1-F7 all off.
    mb.pendingSeq = 12;
    mb.op = 0xFFFF;
    mb.cancelled = 0;
    TrainerEngine::Impl next;
    next.proc.moonknightVenompoolProcessHandle_ = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION |
        PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, GetCurrentProcessId());
    next.proc.pid_ = GetCurrentProcessId();
    next.simTargets = engine.simTargets;
    CHECK(!RecoverFixture(next));
    CHECK(mb.cancelled != 0 && q.instagibOwned);
    game.tick();
    CHECK(mb.handledSeq == 12 && mb.resultCode == -4);
    CHECK(!q.requested && !q.instagibOwned && !q.owned[0] && !q.owned[1]);
    CHECK(!std::memcmp(cold, site.original.data(), site.original.size()));
    CHECK(RecoverFixture(next));
    next.UninstallSimBridge();
    CHECK(game.slot == &OriginalUpdate);
    MEMORY_BASIC_INFORMATION info{};
    CHECK(VirtualQuery(cold, &info, sizeof(info)) && info.Protect == PAGE_EXECUTE_READ);
    CHECK(VirtualFree(image, 0, MEM_RELEASE));
    std::puts("PASS: solo Instagib affects HP loss, preserves other toggles and restores on disable / conflict / owner exit");
}

void MultipliersLifecycle() {
    Fixture game;
    constexpr int kStatsId = 42;
    auto initStats = [&](Frame& f) {
        f.masks[4 + kStatsId / 64] |= 1ULL << (kStatsId % 64);
        auto& ss = f.sets[kStatsId];
        auto& blk = f.blocks[7];
        ss.componentId = kStatsId;
        ss.componentStride = sizeof(blk.bytes);
        ss.denseBlockCapacity = 1;
        ss.denseBlockOffset = 8;
        ss.denseBlockSize = ss.denseBlockOffset + ss.componentStride;
        ss.lookupPtr = uintptr_t(blk.lookup);
        ss.denseBlockArray = uintptr_t(&blk.ptr);
        ss.denseBlockArrayCount = 1;
        ss.count = 1;
        ss.trackChanges = 1;
        ss.denseBlockChanged = uintptr_t(&blk.dirty);
    };
    initStats(game.verified);
    initStats(game.predicted);

    // Seed vanilla HeroComponent.ExpMultiplier = 1.0x and StatsComponent._Stats_[0x81] with gear bonus (+25% pct, 1.2x comp)
    const int64_t vanillaExp = kFpOne;
    const uint64_t vanillaInsight = (100ULL << 16) |
        (static_cast<uint64_t>(PackStatOffsetField16(16384LL)) << 32) |
        (static_cast<uint64_t>(PackStatOffsetField16(13107LL)) << 48);
    auto seedVanilla = [&](Frame& f, int64_t expVal, uint64_t insVal) {
        std::memcpy(f.blocks[9].bytes + kOffHeroExpMultiplier, &expVal, sizeof(expVal));
        std::memcpy(f.blocks[7].bytes + kOffStatsIncomingClassInsight, &insVal, sizeof(insVal));
        f.blocks[7].bytes[kOffStatsUpdateRequested] = 0;
        f.blocks[7].dirty = f.blocks[9].dirty = 0;
    };
    seedVanilla(game.verified, vanillaExp, vanillaInsight);
    seedVanilla(game.predicted, vanillaExp, vanillaInsight);

    TrainerEngine::Impl engine;
    HANDLE self = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION |
        PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, GetCurrentProcessId());
    CHECK(self != nullptr);
    auto world = Setup(engine, self, &game);
    engine.compIds.stats = kStatsId;
    engine.compIds.hero = ids[9];

    // 1) Enable exp=2.5x, insight=5.0x -> exact write on both frames, bit-exact match to C++ helper.
    CHECK(engine.PublishMultipliers(world, 2.5f, 5.0f));
    game.tick();
    auto& mb = *reinterpret_cast<SimBridgeMailbox*>(uintptr_t(game.slot) + kSimBridgePageSz);
    CHECK(mb.multipliers.requested == (kMultExp | kMultInsight));
    CHECK(mb.multipliers.owned[0] == (kMultExp | kMultInsight));
    CHECK(mb.multipliers.owned[1] == (kMultExp | kMultInsight));
    const int64_t exp25 = static_cast<int64_t>(std::llround(2.5 * 65536.0));
    const uint64_t ins50 = ScalePackedStatCompounding(vanillaInsight, 5LL * kFpOne);
    for (const auto* f : {&game.verified, &game.predicted}) {
        int64_t gotExp = 0;
        uint64_t gotIns = 0;
        std::memcpy(&gotExp, f->blocks[9].bytes + kOffHeroExpMultiplier, 8);
        std::memcpy(&gotIns, f->blocks[7].bytes + kOffStatsIncomingClassInsight, 8);
        CHECK(gotExp == exp25 && gotIns == ins50);
        CHECK(f->blocks[9].dirty == 1 && f->blocks[7].dirty == 1);
    }

    // 2) 100 consecutive ticks -> ZERO compounding and ZERO spurious dirty marks.
    game.verified.blocks[7].dirty = game.verified.blocks[9].dirty = 0;
    game.predicted.blocks[7].dirty = game.predicted.blocks[9].dirty = 0;
    for (int t = 0; t < 100; ++t) {
        game.tick();
    }
    for (const auto* f : {&game.verified, &game.predicted}) {
        int64_t gotExp = 0;
        uint64_t gotIns = 0;
        std::memcpy(&gotExp, f->blocks[9].bytes + kOffHeroExpMultiplier, 8);
        std::memcpy(&gotIns, f->blocks[7].bytes + kOffStatsIncomingClassInsight, 8);
        CHECK(gotExp == exp25 && gotIns == ins50);
        CHECK(f->blocks[9].dirty == 0 && f->blocks[7].dirty == 0);
    }

    // 3) Live slider changes (2.5x -> 10.0x, 5.0x -> 10.0x -> 1.5x) rescale vanilla without compounding.
    CHECK(engine.PublishMultipliers(world, 10.0f, 10.0f));
    game.tick();
    const uint64_t ins100 = ScalePackedStatCompounding(vanillaInsight, 10LL * kFpOne);
    for (const auto* f : {&game.verified, &game.predicted}) {
        int64_t gotExp = 0;
        uint64_t gotIns = 0;
        std::memcpy(&gotExp, f->blocks[9].bytes + kOffHeroExpMultiplier, 8);
        std::memcpy(&gotIns, f->blocks[7].bytes + kOffStatsIncomingClassInsight, 8);
        CHECK(gotExp == 10LL * kFpOne && gotIns == ins100);
    }
    CHECK(engine.PublishMultipliers(world, 3.0f, 1.5f));
    game.tick();
    const uint64_t ins15 = ScalePackedStatCompounding(vanillaInsight, static_cast<int64_t>(std::llround(1.5 * 65536.0)));
    for (const auto* f : {&game.verified, &game.predicted}) {
        int64_t gotExp = 0;
        uint64_t gotIns = 0;
        std::memcpy(&gotExp, f->blocks[9].bytes + kOffHeroExpMultiplier, 8);
        std::memcpy(&gotIns, f->blocks[7].bytes + kOffStatsIncomingClassInsight, 8);
        CHECK(gotExp == 3LL * kFpOne && gotIns == ins15);
    }

    // 4) Simulate StatsSystem recalc (new gear +50% pct, 1.1x comp) & DoubleExpEvent (2.0x vanilla):
    //    stub detects fresh vanilla values and re-applies without compounding.
    const int64_t doubleEventExp = 2LL * kFpOne;
    const uint64_t recalcInsight = (100ULL << 16) |
        (static_cast<uint64_t>(PackStatOffsetField16(32768LL)) << 32) | // +50%
        (static_cast<uint64_t>(PackStatOffsetField16(6554LL)) << 48);   // +10%
    seedVanilla(game.verified, doubleEventExp, recalcInsight);
    seedVanilla(game.predicted, doubleEventExp, recalcInsight);
    game.tick();
    const uint64_t expectedRecalcIns = ScalePackedStatCompounding(recalcInsight, static_cast<int64_t>(std::llround(1.5 * 65536.0)));
    for (const auto* f : {&game.verified, &game.predicted}) {
        int64_t gotExp = 0;
        uint64_t gotIns = 0;
        std::memcpy(&gotExp, f->blocks[9].bytes + kOffHeroExpMultiplier, 8);
        std::memcpy(&gotIns, f->blocks[7].bytes + kOffStatsIncomingClassInsight, 8);
        CHECK(gotExp == 6LL * kFpOne && gotIns == expectedRecalcIns);
    }

    // 5) Toggle off (1.0x): clears owned, restores vanilla ExpMultiplier & Insight, sets m_updateRequested = 1.
    game.verified.blocks[7].dirty = game.verified.blocks[9].dirty = 0;
    game.predicted.blocks[7].dirty = game.predicted.blocks[9].dirty = 0;
    CHECK(engine.PublishMultipliers(world, 1.0f, 1.0f));
    game.tick();
    CHECK(mb.multipliers.requested == 0u && mb.multipliers.owned[0] == 0 && mb.multipliers.owned[1] == 0);
    for (const auto* f : {&game.verified, &game.predicted}) {
        int64_t gotExp = 0;
        uint64_t gotIns = 0;
        std::memcpy(&gotExp, f->blocks[9].bytes + kOffHeroExpMultiplier, 8);
        std::memcpy(&gotIns, f->blocks[7].bytes + kOffStatsIncomingClassInsight, 8);
        CHECK(gotExp == doubleEventExp && gotIns == recalcInsight);
        CHECK(f->blocks[7].bytes[kOffStatsUpdateRequested] == 1);
        CHECK(f->blocks[9].dirty == 1 && f->blocks[7].dirty == 1);
    }

    // 5b) C2 Regression: Verified -> Predicted component memcpy MUST NOT compound 2x->4x or 2x->5x->25x!
    {
        seedVanilla(game.verified, vanillaExp, vanillaInsight);
        seedVanilla(game.predicted, vanillaExp, vanillaInsight);
        // Enable 2x on Verified only -> memcpy Verified component blocks into Predicted -> run Predicted.
        CHECK(engine.PublishMultipliers(world, 2.0f, 2.0f));
        game.slot(&game, game.verified.data, nullptr);
        CHECK(mb.multipliers.owned[0] == (kMultExp | kMultInsight) && mb.multipliers.owned[1] == 0);
        const int64_t exp2 = 2LL * kFpOne;
        const uint64_t ins2 = ScalePackedStatCompounding(vanillaInsight, 2LL * kFpOne);
        {
            int64_t vExp = 0; uint64_t vIns = 0;
            std::memcpy(&vExp, game.verified.blocks[9].bytes + kOffHeroExpMultiplier, 8);
            std::memcpy(&vIns, game.verified.blocks[7].bytes + kOffStatsIncomingClassInsight, 8);
            CHECK(vExp == exp2 && vIns == ins2);
        }
        // Quantum Verified -> Predicted sync copies HeroComponent and StatsComponent blocks.
        std::memcpy(game.predicted.blocks[9].bytes, game.verified.blocks[9].bytes, sizeof(game.verified.blocks[9].bytes));
        std::memcpy(game.predicted.blocks[7].bytes, game.verified.blocks[7].bytes, sizeof(game.verified.blocks[7].bytes));
        game.predicted.blocks[9].dirty = game.predicted.blocks[7].dirty = 0;
        game.slot(&game, game.predicted.data, nullptr);
        {
            int64_t pExp = 0; uint64_t pIns = 0;
            std::memcpy(&pExp, game.predicted.blocks[9].bytes + kOffHeroExpMultiplier, 8);
            std::memcpy(&pIns, game.predicted.blocks[7].bytes + kOffStatsIncomingClassInsight, 8);
            CHECK(pExp == exp2 && pIns == ins2); // Must stay 2x, NOT 4x!
            CHECK(mb.multipliers.binding.savedVanillaExp[1] == vanillaExp);
            CHECK(mb.multipliers.binding.savedVanillaInsight[1] == vanillaInsight);
            CHECK(mb.multipliers.owned[1] == (kMultExp | kMultInsight));
            CHECK(game.predicted.blocks[9].dirty == 0 && game.predicted.blocks[7].dirty == 0);
        }

        // Live rescale 2x -> 5x on Verified -> memcpy Verified to Predicted -> run Predicted (must stay 5x, NOT 25x!).
        CHECK(engine.PublishMultipliers(world, 5.0f, 5.0f));
        game.slot(&game, game.verified.data, nullptr);
        const int64_t exp5 = 5LL * kFpOne;
        const uint64_t ins5 = ScalePackedStatCompounding(vanillaInsight, 5LL * kFpOne);
        std::memcpy(game.predicted.blocks[9].bytes, game.verified.blocks[9].bytes, sizeof(game.verified.blocks[9].bytes));
        std::memcpy(game.predicted.blocks[7].bytes, game.verified.blocks[7].bytes, sizeof(game.verified.blocks[7].bytes));
        game.predicted.blocks[9].dirty = game.predicted.blocks[7].dirty = 0;
        game.slot(&game, game.predicted.data, nullptr);
        {
            int64_t pExp = 0; uint64_t pIns = 0;
            std::memcpy(&pExp, game.predicted.blocks[9].bytes + kOffHeroExpMultiplier, 8);
            std::memcpy(&pIns, game.predicted.blocks[7].bytes + kOffStatsIncomingClassInsight, 8);
            CHECK(pExp == exp5 && pIns == ins5); // Must stay 5x, NOT 25x!
            CHECK(mb.multipliers.binding.savedVanillaExp[1] == vanillaExp);
            CHECK(mb.multipliers.binding.savedVanillaInsight[1] == vanillaInsight);
            CHECK(game.predicted.blocks[9].dirty == 0 && game.predicted.blocks[7].dirty == 0);
        }

        // Rescale target to 3x BEFORE Verified runs, right after Predicted got Verified's 5x copy (resetting Pred owned=0):
        // Predicted must adopt savedVanilla[0] (1x) and rescale cleanly to 3x (NOT 15x!).
        mb.multipliers.owned[1] = 0;
        CHECK(engine.PublishMultipliers(world, 3.0f, 3.0f));
        const int64_t exp3 = 3LL * kFpOne;
        const uint64_t ins3 = ScalePackedStatCompounding(vanillaInsight, 3LL * kFpOne);
        game.slot(&game, game.predicted.data, nullptr);
        {
            int64_t pExp = 0; uint64_t pIns = 0;
            std::memcpy(&pExp, game.predicted.blocks[9].bytes + kOffHeroExpMultiplier, 8);
            std::memcpy(&pIns, game.predicted.blocks[7].bytes + kOffStatsIncomingClassInsight, 8);
            CHECK(pExp == exp3 && pIns == ins3);
            CHECK(mb.multipliers.binding.savedVanillaExp[1] == vanillaExp);
            CHECK(mb.multipliers.binding.savedVanillaInsight[1] == vanillaInsight);
            CHECK(game.predicted.blocks[9].dirty == 1 && game.predicted.blocks[7].dirty == 1);
        }
        game.slot(&game, game.verified.data, nullptr);

        // M4 Regression: transient .LqResolveComp failure on release MUST retain owned and retry on next tick!
        CHECK(engine.PublishMultipliers(world, 1.0f, 1.0f));
        game.verified.sets[ids[9]].count = 0;
        game.verified.sets[kStatsId].count = 0;
        game.verified.blocks[7].bytes[kOffStatsUpdateRequested] = 0;
        game.slot(&game, game.verified.data, nullptr);
        CHECK(mb.multipliers.owned[0] == (kMultExp | kMultInsight));
        {
            int64_t vExp = 0; uint64_t vIns = 0;
            std::memcpy(&vExp, game.verified.blocks[9].bytes + kOffHeroExpMultiplier, 8);
            std::memcpy(&vIns, game.verified.blocks[7].bytes + kOffStatsIncomingClassInsight, 8);
            CHECK(vExp == exp3 && vIns == ins3);
        }
        game.verified.sets[ids[9]].count = 1;
        game.verified.sets[kStatsId].count = 1;
        game.tick();
        CHECK(mb.multipliers.requested == 0u && mb.multipliers.owned[0] == 0 && mb.multipliers.owned[1] == 0);
        for (const auto* f : {&game.verified, &game.predicted}) {
            int64_t gotExp = 0; uint64_t gotIns = 0;
            std::memcpy(&gotExp, f->blocks[9].bytes + kOffHeroExpMultiplier, 8);
            std::memcpy(&gotIns, f->blocks[7].bytes + kOffStatsIncomingClassInsight, 8);
            CHECK(gotExp == vanillaExp && gotIns == vanillaInsight);
            CHECK(f->blocks[7].bytes[kOffStatsUpdateRequested] == 1);
        }
    }

    // 6) Bounds guard (>4096 component table & undersized stride) + crash/window-loss self-heal restore.
    seedVanilla(game.verified, vanillaExp, vanillaInsight);
    seedVanilla(game.predicted, vanillaExp, vanillaInsight);
    CHECK(engine.PublishMultipliers(world, 4.0f, 4.0f));
    game.verified.field(0xD0, 4097);
    game.tick();
    {
        int64_t untouchedExp = 0;
        std::memcpy(&untouchedExp, game.verified.blocks[9].bytes + kOffHeroExpMultiplier, 8);
        CHECK(untouchedExp == vanillaExp);
    }
    game.verified.field(0xD0, 176);
    game.tick();
    CHECK(mb.multipliers.owned[0] == (kMultExp | kMultInsight) && mb.multipliers.owned[1] == (kMultExp | kMultInsight));

    game.verified.blocks[7].bytes[kOffStatsUpdateRequested] = 0;
    game.predicted.blocks[7].bytes[kOffStatsUpdateRequested] = 0;
    CHECK(DestroyWindow(HWND(engine.ownerWindow)));
    engine.ownerWindow = 0;
    game.tick();
    CHECK(mb.multipliers.requested == 0u && mb.multipliers.owned[0] == 0 && mb.multipliers.owned[1] == 0);
    for (const auto* f : {&game.verified, &game.predicted}) {
        int64_t gotExp = 0;
        uint64_t gotIns = 0;
        std::memcpy(&gotExp, f->blocks[9].bytes + kOffHeroExpMultiplier, 8);
        std::memcpy(&gotIns, f->blocks[7].bytes + kOffStatsIncomingClassInsight, 8);
        CHECK(gotExp == vanillaExp && gotIns == vanillaInsight);
        CHECK(f->blocks[7].bytes[kOffStatsUpdateRequested] == 1);
    }

    engine.UninstallSimBridge();
    CHECK(game.slot == &OriginalUpdate);
    std::puts("PASS: NrfwMultiplierUpdate 100-tick non-compounding, recalc, live rescale, self-heal & crash restore");
}

void CerimCoreFilterAndCleanseDispatch() {
    struct MockBridgeState {
        std::vector<int64_t> unlockedGuids;
        int cleanseCalls = 0;
        uintptr_t cleanseFrame = 0;
        uintptr_t cleanseMi = 0;
        alignas(8) uint8_t fakeCoresArr[0x20 + 3 * 0x20]{};
    };
    static MockBridgeState gMock{};
    gMock = {};
    // Build a fake AssetRef<ModifierData>[3] (max_length at +0x18, element stride 0x20, guid at +0x10 -> +0x30)
    const int32_t arrLen = 3;
    std::memcpy(gMock.fakeCoresArr + 0x18, &arrLen, 4);
    const int64_t sampleGuids[3] = {108819785536767913LL, 254290341799829647LL, 15554496037088308LL};
    for (int i = 0; i < 3; ++i) {
        std::memcpy(gMock.fakeCoresArr + 0x20 + i * 0x20 + 0x10, &sampleGuids[i], 8);
    }

    auto fnGetCores = +[](uintptr_t /*frame*/, uintptr_t /*mi*/) -> uintptr_t {
        return reinterpret_cast<uintptr_t>(gMock.fakeCoresArr);
    };
    auto fnFindAsset = +[](uintptr_t /*frame*/, int64_t guid, uintptr_t /*slot*/) -> uintptr_t {
        return static_cast<uintptr_t>(guid ^ 0x1000LL);
    };
    auto fnTryUnlock = +[](uintptr_t /*frame*/, int64_t /*hero*/, int64_t guid, uintptr_t /*mi*/) -> uint8_t {
        gMock.unlockedGuids.push_back(guid);
        return 1u;
    };
    auto fnCleanse = +[](uintptr_t frame, uintptr_t mi) {
        ++gMock.cleanseCalls;
        gMock.cleanseFrame = frame;
        gMock.cleanseMi = mi;
    };
    auto fnOrig = +[](void*, void*, void*) {};

    const auto stub = BuildSimBridgeStub();
    CHECK(!stub.empty() && stub.size() <= kSimBridgeCodeSz);
    auto* page = static_cast<uint8_t*>(VirtualAlloc(
        nullptr, kSimBridgeAllocSz, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    CHECK(page != nullptr);
    std::memset(page, 0xCC, kSimBridgeCodeSz);
    std::memcpy(page, stub.data(), stub.size());
    std::memset(page + kSimBridgePageSz, 0, kSimBridgeDataSz);

    auto& mb = *reinterpret_cast<SimBridgeMailbox*>(page + kSimBridgePageSz);
    mb.magic = kSimBridgeMagic;
    mb.stubVersion = kSimBridgeVersion;
    mb.layoutTag = kSimBridgeLayout;
    mb.origUpdate = reinterpret_cast<uintptr_t>(fnOrig);
    mb.fnFindAsset = reinterpret_cast<uintptr_t>(fnFindAsset);
    mb.findAssetSlot = 0x55AAULL;
    mb.fnGetAttributeCores = reinterpret_cast<uintptr_t>(fnGetCores);
    mb.fnTryUnlockCoreFromIchor = reinterpret_cast<uintptr_t>(fnTryUnlock);
    mb.fnCleanseWorld = reinterpret_cast<uintptr_t>(fnCleanse);
    mb.miCleanseWorld = 0xCAFEBABE12345678ULL;

    alignas(8) uint8_t fakeFrame[0x400]{};
    EntityRef info[4]{};
    const EntityRef validHero{1, INT32_MIN + 5};
    info[2] = validHero;
    fakeFrame[kOffFrameVerified] = 1;
    const int32_t cap = 2;
    const uintptr_t pInfo = reinterpret_cast<uintptr_t>(info);
    std::memcpy(fakeFrame + 0x94, &cap, sizeof(cap));
    std::memcpy(fakeFrame + 0xA0, &pInfo, sizeof(pInfo));

    using HookFn = void (*)(void*, void*, void*);
    auto hook = reinterpret_cast<HookFn>(page);

    // 1) Mode 1: Enumerate + FindAsset page
    std::memcpy(&mb.heroEntity, &validHero, sizeof(validHero));
    mb.op = kSimOpUnlockAllCores;
    mb.recipeFlags = 1u;
    mb.count = 0;
    mb.pendingSeq = 1;
    hook(nullptr, fakeFrame, nullptr);
    CHECK(mb.handledSeq == 1 && mb.resultCode == kSimResOk);
    CHECK(mb.recipeProcessedCount == 3u && mb.recipeLearnedCount == 3u);
    for (int i = 0; i < 3; ++i) {
        CHECK(mb.recipeGuids[i * 2 + 0] == sampleGuids[i]);
        CHECK(mb.recipeGuids[i * 2 + 1] == (sampleGuids[i] ^ 0x1000LL));
    }

    // 2) Mode 0: Filtered unlock batch passes ONLY the 2 eligible GUIDs (skips hidden core #2)
    mb.recipeFlags = 0u;
    mb.count = 2;
    mb.recipeGuids[0] = sampleGuids[0];
    mb.recipeGuids[1] = sampleGuids[1];
    mb.recipeGuids[2] = sampleGuids[2]; // beyond count -> must NOT be called
    mb.pendingSeq = 2;
    hook(nullptr, fakeFrame, nullptr);
    CHECK(mb.handledSeq == 2 && mb.resultCode == kSimResOk);
    CHECK(mb.recipeProcessedCount == 2u && mb.recipeLearnedCount == 2u);
    CHECK(gMock.unlockedGuids.size() == 2u &&
          gMock.unlockedGuids[0] == sampleGuids[0] &&
          gMock.unlockedGuids[1] == sampleGuids[1]);

    // 3) kSimOpCleanseWorld (11): invokes RunnableAreaAPI::CleanseWorld(VerifiedFrame*, mi)
    mb.op = kSimOpCleanseWorld;
    mb.pendingSeq = 3;
    hook(nullptr, fakeFrame, nullptr);
    CHECK(mb.handledSeq == 3 && mb.resultCode == kSimResOk);
    CHECK(gMock.cleanseCalls == 1 &&
          gMock.cleanseFrame == reinterpret_cast<uintptr_t>(fakeFrame) &&
          gMock.cleanseMi == 0xCAFEBABE12345678ULL);

    // 4) Invalid heroEntity rejects kSimOpCleanseWorld safely
    mb.heroEntity = 0;
    mb.pendingSeq = 4;
    hook(nullptr, fakeFrame, nullptr);
    CHECK(mb.handledSeq == 4 && mb.resultCode == kSimResInvalidEnt && gMock.cleanseCalls == 1);

    VirtualFree(page, 0, MEM_RELEASE);
    std::puts("PASS: SimBridge filtered Cerim Core enum/unlock and CleanseWorld dispatch");
}

void InvokeSimBridgeCoreAndCleanse() {
    struct MockBridgeState {
        std::vector<int64_t> unlockedGuids;
        int cleanseCalls = 0;
        uintptr_t cleanseFrame = 0;
        uintptr_t cleanseMi = 0;
        alignas(8) uint8_t fakeCoresArr[0x20 + 3 * 0x20]{};
    };
    static MockBridgeState gMock{};
    gMock = {};
    const int32_t arrLen = 3;
    std::memcpy(gMock.fakeCoresArr + 0x18, &arrLen, 4);
    const int64_t sampleGuids[3] = {108819785536767913LL, 254290341799829647LL, 15554496037088308LL};
    for (int i = 0; i < 3; ++i) {
        std::memcpy(gMock.fakeCoresArr + 0x20 + i * 0x20 + 0x10, &sampleGuids[i], 8);
    }

    auto fnGetCores = +[](uintptr_t /*frame*/, uintptr_t /*mi*/) -> uintptr_t {
        return reinterpret_cast<uintptr_t>(gMock.fakeCoresArr);
    };
    auto fnFindAsset = +[](uintptr_t /*frame*/, int64_t guid, uintptr_t /*slot*/) -> uintptr_t {
        return static_cast<uintptr_t>(guid ^ 0x2000LL);
    };
    auto fnTryUnlock = +[](uintptr_t /*frame*/, int64_t /*hero*/, int64_t guid, uintptr_t /*mi*/) -> uint8_t {
        gMock.unlockedGuids.push_back(guid);
        return 1u;
    };
    auto fnCleanse = +[](uintptr_t frame, uintptr_t mi) {
        ++gMock.cleanseCalls;
        gMock.cleanseFrame = frame;
        gMock.cleanseMi = mi;
    };

    LocalTest t;
    t.engine.running = true;
    t.engine.stopRequested = false;
    t.engine.lockHp = t.engine.lockStamina = t.engine.infiniteFocus = false;
    t.engine.invincible = t.engine.invisible = t.engine.infiniteDurability = false;
    t.engine.RestoreAllToggledFlags();
    t.game.tick();

    // Hook Fixture's lookupSlot so RefreshAssetLookupTarget() resolves our fnFindAsset.
    t.game.lookup = reinterpret_cast<uintptr_t>(fnFindAsset);
    t.engine.simTargets.fnGetAttributeCores = reinterpret_cast<uintptr_t>(fnGetCores);
    t.engine.simTargets.miGetAttributeCores = 0x1111ULL;
    t.engine.simTargets.fnTryUnlockCoreFromIchor = reinterpret_cast<uintptr_t>(fnTryUnlock);
    t.engine.simTargets.miTryUnlockCoreFromIchor = 0x2222ULL;
    t.engine.simTargets.fnCleanseWorld = reinterpret_cast<uintptr_t>(fnCleanse);
    t.engine.simTargets.miCleanseWorld = 0xCAFEBABE12345678ULL;

    // Seed remote mailbox with stale recipeFlags = 1, leftover garbage in recipeGuids[], and zero fnCleanseWorld.
    auto& mb = t.mailbox();
    mb.recipeFlags = 1u;
    for (size_t i = 0; i < 8; ++i) {
        mb.recipeGuids[i] = static_cast<int64_t>(0x0BADF00D00000001ULL + i);
    }
    mb.fnCleanseWorld = 0;
    mb.miCleanseWorld = 0;

    std::atomic<bool> stopTicker{false};
    std::thread ticker([&] {
        while (!stopTicker.load(std::memory_order_acquire)) {
            t.game.slot(&t.game, t.game.verified.data, nullptr);
            Sleep(2);
        }
    });

    // 1) C1: Mode 1 enumeration through real InvokeSimBridge
    {
        SimBridgeMailbox req{}, out{};
        req.op = kSimOpUnlockAllCores;
        req.recipeFlags = 1u;
        req.count = 0;
        std::memcpy(&req.heroEntity, &t.world.hero, sizeof(t.world.hero));
        CHECK(t.engine.InvokeSimBridge(req, out, 3000) == SimInvokeStatus::Completed);
        CHECK(out.resultCode == kSimResOk);
        CHECK(out.recipeProcessedCount == 3u && out.recipeLearnedCount == 3u);
        for (int i = 0; i < 3; ++i) {
            CHECK(out.recipeGuids[i * 2 + 0] == sampleGuids[i]);
            CHECK(out.recipeGuids[i * 2 + 1] == (sampleGuids[i] ^ 0x2000LL));
        }
    }

    // 1b) NIT 1: Mode 1 bounds guard with startIdx = INT32_MAX must NOT overflow into negative indexing
    {
        SimBridgeMailbox req{}, out{};
        req.op = kSimOpUnlockAllCores;
        req.recipeFlags = 1u;
        req.count = INT32_MAX;
        std::memcpy(&req.heroEntity, &t.world.hero, sizeof(t.world.hero));
        CHECK(t.engine.InvokeSimBridge(req, out, 3000) == SimInvokeStatus::Completed);
        CHECK(out.resultCode == kSimResOk);
        CHECK(out.recipeProcessedCount == 3u && out.recipeLearnedCount == 0u);
    }

    // 2) C1: Mode 0 filtered unlock through InvokeSimBridge while remote still has stale recipeFlags=1 and garbage/Mode1 pairs in recipeGuids[]
    {
        SimBridgeMailbox req{}, out{};
        req.op = kSimOpUnlockAllCores;
        req.recipeFlags = 0u;
        req.count = 2;
        req.recipeGuids[0] = sampleGuids[0];
        req.recipeGuids[1] = sampleGuids[2];
        std::memcpy(&req.heroEntity, &t.world.hero, sizeof(t.world.hero));
        CHECK(t.engine.InvokeSimBridge(req, out, 3000) == SimInvokeStatus::Completed);
        CHECK(out.resultCode == kSimResOk);
        CHECK(out.recipeProcessedCount == 2u && out.recipeLearnedCount == 2u);
        CHECK(gMock.unlockedGuids.size() == 2u &&
              gMock.unlockedGuids[0] == sampleGuids[0] &&
              gMock.unlockedGuids[1] == sampleGuids[2]);
    }

    // 3) M1: kSimOpCleanseWorld through InvokeSimBridge writes fnCleanseWorld/miCleanseWorld to remote mailbox
    {
        SimBridgeMailbox req{}, out{};
        req.op = kSimOpCleanseWorld;
        std::memcpy(&req.heroEntity, &t.world.hero, sizeof(t.world.hero));
        CHECK(t.engine.InvokeSimBridge(req, out, 3000) == SimInvokeStatus::Completed);
        CHECK(out.resultCode == kSimResOk);
        CHECK(gMock.cleanseCalls == 1 &&
              gMock.cleanseFrame == reinterpret_cast<uintptr_t>(t.game.verified.data) &&
              gMock.cleanseMi == 0xCAFEBABE12345678ULL);
    }

    stopTicker.store(true, std::memory_order_release);
    ticker.join();
    t.engine.UninstallSimBridge();
    CHECK(t.game.slot == &OriginalUpdate);
    std::puts("PASS: InvokeSimBridge Core Unlock (Mode 1 + Mode 0 + INT_MAX) and CleanseWorld end-to-end");
}

void MultipliersOnlyOwnerAndDrain() {
    Fixture game;
    constexpr int kStatsId = 42;
    auto initStats = [&](Frame& f) {
        f.masks[4 + kStatsId / 64] |= 1ULL << (kStatsId % 64);
        auto& ss = f.sets[kStatsId];
        auto& blk = f.blocks[7];
        ss.componentId = kStatsId;
        ss.componentStride = sizeof(blk.bytes);
        ss.denseBlockCapacity = 1;
        ss.denseBlockOffset = 8;
        ss.denseBlockSize = ss.denseBlockOffset + ss.componentStride;
        ss.lookupPtr = uintptr_t(blk.lookup);
        ss.denseBlockArray = uintptr_t(&blk.ptr);
        ss.denseBlockArrayCount = 1;
        ss.count = 1;
        ss.trackChanges = 1;
        ss.denseBlockChanged = uintptr_t(&blk.dirty);
    };
    initStats(game.verified);
    initStats(game.predicted);

    const int64_t vanillaExp = kFpOne;
    const uint64_t vanillaInsight = (100ULL << 16);
    for (auto* f : {&game.verified, &game.predicted}) {
        std::memcpy(f->blocks[9].bytes + kOffHeroExpMultiplier, &vanillaExp, 8);
        std::memcpy(f->blocks[7].bytes + kOffStatsIncomingClassInsight, &vanillaInsight, 8);
    }

    // Install bridge WITHOUT enabling F1-F6 (toggles.binding.window stays 0!).
    TrainerEngine::Impl engine;
    engine.ownerWindow = uintptr_t(CreateWindowW(L"STATIC", L"Mult-only owner", WS_POPUP,
        0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr));
    CHECK(engine.ownerWindow);
    engine.proc.moonknightVenompoolProcessHandle_ = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION |
        PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, GetCurrentProcessId());
    engine.proc.pid_ = GetCurrentProcessId();
    engine.simTargets.targetsResolved = true;
    engine.simTargets.assetOptClass = uintptr_t(game.assetClass);
    engine.simTargets.vtableSlotAddr = uintptr_t(&game.slot);
    CHECK(engine.proc.Read(uintptr_t(&game.original), engine.simTargets.origUpdate));
    engine.compIds.health = ids[1];
    engine.compIds.stamina = ids[2];
    engine.compIds.focus = ids[3];
    engine.compIds.specialState = ids[4];
    engine.compIds.aiTargetable = ids[5];
    engine.compIds.inventory = ids[6];
    engine.compIds.hero = ids[9];
    engine.compIds.playerController = ids[10];
    engine.compIds.stats = kStatsId;
    engine.runtimeResolved = true;
    engine.viewFrameClass = uintptr_t(&game.klass);
    engine.localNetworkClass = uintptr_t(&game.localClass);
    bool ver = false, pred = false;
    ActiveWorldContext world{};
    CHECK(engine.ResolveActiveWorld(world, ver, pred));
    engine.TransitionTo(world, world.access);
    CHECK(engine.EnsureSimBridgeInstalled(&world));

    CHECK(engine.PublishMultipliers(world, 3.0f, 2.0f));
    game.tick();
    auto& mb = *reinterpret_cast<SimBridgeMailbox*>(uintptr_t(game.slot) + kSimBridgePageSz);
    CHECK(mb.toggles.binding.window == 0);
    CHECK(mb.multipliers.binding.window == engine.ownerWindow);
    CHECK(mb.multipliers.requested == (kMultExp | kMultInsight));
    CHECK(mb.multipliers.owned[0] == (kMultExp | kMultInsight) && mb.multipliers.owned[1] == (kMultExp | kMultInsight));

    // 1) C5 OtherOwnerIsLive: another trainer instance MUST be blocked while multiplier owner window is alive.
    TrainerEngine::Impl next;
    next.proc.moonknightVenompoolProcessHandle_ = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION |
        PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, GetCurrentProcessId());
    next.proc.pid_ = GetCurrentProcessId();
    next.simTargets = engine.simTargets;
    const auto beforeSlot = game.slot;
    CHECK(!RecoverFixture(next, &world));
    CHECK(game.slot == beforeSlot);

    // 2) C5 Drain check: owner window dies while paused, and bridge needs drain-and-replace (alternate v12 layoutTag).
    //    Replacement MUST wait until multipliers drain, even though toggles.binding.window == 0!
    CHECK(DestroyWindow(HWND(engine.ownerWindow)));
    engine.ownerWindow = 0;
    mb.stubVersion = 12;
    mb.layoutTag = 0x434C4754u;

    CHECK(!RecoverFixture(next, &world)); // Must reject while multipliers.requested/owned != 0!
    CHECK(game.slot == beforeSlot);

    // Next simulation tick sees dead owner HWND -> clears multipliers.requested & owned and restores vanilla!
    game.tick();
    CHECK(mb.multipliers.requested == 0u && mb.multipliers.owned[0] == 0 && mb.multipliers.owned[1] == 0);
    for (const auto* f : {&game.verified, &game.predicted}) {
        int64_t gotExp = 0; uint64_t gotIns = 0;
        std::memcpy(&gotExp, f->blocks[9].bytes + kOffHeroExpMultiplier, 8);
        std::memcpy(&gotIns, f->blocks[7].bytes + kOffStatsIncomingClassInsight, 8);
        CHECK(gotExp == vanillaExp && gotIns == vanillaInsight);
    }

    // Now drained -> RecoverFixture replaces the old bridge cleanly!
    CHECK(RecoverFixture(next, &world));
    CHECK(game.slot != beforeSlot);
    next.UninstallSimBridge();
    CHECK(game.slot == &OriginalUpdate);
    std::puts("PASS: v12 multipliers-only bridge enforces OtherOwnerIsLive and drain with toggles.binding.window==0");
}

void GatherLootFailClosedAndDedup() {
    // Find one real stackable item and one real non-stackable item from catalog.
    size_t catCnt = 0;
    const CatalogItem* catItems = GetCatalogItems(catCnt);
    CHECK(catItems != nullptr && catCnt > 0);
    int64_t stackableGuid = 0, nonStackableGuid = 0;
    for (size_t i = 0; i < catCnt && (!stackableGuid || !nonStackableGuid); ++i) {
        if (!stackableGuid && catItems[i].maxStack > 1) stackableGuid = catItems[i].guid;
        if (!nonStackableGuid && catItems[i].maxStack <= 1) nonStackableGuid = catItems[i].guid;
    }
    CHECK(stackableGuid != 0 && nonStackableGuid != 0);

    // Construct fake Il2Cpp objects for LootSourceData -> LootEntry[] -> WeightSelectionLoot[] -> LootProvider subclasses.
    struct alignas(8) FakeObj { uint8_t data[0x60]{}; };
    struct alignas(8) FakePtrArr {
        uint64_t klass = 0, monitor = 0, bounds = 0, maxLen = 0;
        uintptr_t items[16]{};
    };

    constexpr uintptr_t kClsSpecific = 0x11110000ULL;
    constexpr uintptr_t kClsFiltered = 0x22220000ULL;
    constexpr uintptr_t kClsGold     = 0x33330000ULL;
    constexpr uintptr_t kClsUnknown  = 0x44440000ULL;

    auto makeProvider = [&](FakeObj& obj, uintptr_t cls, int32_t minV, int32_t maxV, int64_t extra64) {
        std::memcpy(obj.data + 0x00, &cls, 8);
        std::memcpy(obj.data + 0x10, &minV, 4);
        std::memcpy(obj.data + 0x14, &maxV, 4);
        std::memcpy(obj.data + 0x18, &extra64, 8);
    };

    FakeObj lpSpecStack{}, lpSpecNonStack{}, lpSpecMissing{}, lpFiltStack{}, lpFiltGear{}, lpGold{}, lpUnknown{};
    makeProvider(lpSpecStack,    kClsSpecific, 1, 2, stackableGuid);
    makeProvider(lpSpecNonStack, kClsSpecific, 1, 1, nonStackableGuid);
    makeProvider(lpSpecMissing,  kClsSpecific, 1, 3, 0x0F0F0F0F0F0F0F0FLL); // not in catalog -> fail-closed skip!
    makeProvider(lpFiltStack,    kClsFiltered, 2, 4, 32); // Resources -> stackable
    makeProvider(lpFiltGear,     kClsFiltered, 1, 1, 1);  // Weapon -> non-stackable
    makeProvider(lpGold,         kClsGold,     5, 9, 0);  // GoldLoot -> allowed
    makeProvider(lpUnknown,      kClsUnknown,  1, 5, 0);  // Unknown subclass -> fail-closed skip!

    // Include duplicate pointers to lpSpecStack and lpGold to verify amtAddr dedup!
    FakeObj wls[9]{};
    FakeObj* providers[9] = {
        &lpSpecStack, &lpSpecStack, // duplicate!
        &lpSpecNonStack, &lpSpecMissing,
        &lpFiltStack, &lpFiltGear,
        &lpGold, &lpGold,           // duplicate!
        &lpUnknown
    };
    FakePtrArr wlArr{};
    wlArr.maxLen = 9;
    for (int i = 0; i < 9; ++i) {
        uintptr_t p = reinterpret_cast<uintptr_t>(providers[i]);
        std::memcpy(wls[i].data + 0x28, &p, 8);
        wlArr.items[i] = reinterpret_cast<uintptr_t>(&wls[i]);
    }
    FakeObj le{};
    {
        uintptr_t p = reinterpret_cast<uintptr_t>(&wlArr);
        std::memcpy(le.data + 0x38, &p, 8);
    }
    FakePtrArr leArr{};
    leArr.maxLen = 1;
    leArr.items[0] = reinterpret_cast<uintptr_t>(&le);

    static FakeObj gLootSrc{};
    gLootSrc = {};
    {
        uintptr_t p = reinterpret_cast<uintptr_t>(&leArr);
        std::memcpy(gLootSrc.data + 0x20, &p, 8);
    }

    auto fnFindAsset = +[](uintptr_t /*frame*/, int64_t guid, uintptr_t /*slot*/) -> uintptr_t {
        // Return the same LootSourceData for two GUIDs to also verify cross-LootSource dedup.
        return (guid == kResourceLootSources[0].guid || guid == kResourceLootSources[1].guid)
            ? reinterpret_cast<uintptr_t>(&gLootSrc) : 0ULL;
    };

    LocalTest t;
    t.engine.running = true;
    t.engine.stopRequested = false;
    t.engine.lockHp = t.engine.lockStamina = t.engine.infiniteFocus = false;
    t.engine.invincible = t.engine.invisible = t.engine.infiniteDurability = false;
    t.engine.RestoreAllToggledFlags();
    t.game.tick();

    t.game.lookup = reinterpret_cast<uintptr_t>(fnFindAsset);
    CHECK(t.engine.RefreshAssetLookupTarget());

    // Simulate pre-resolved class/field offsets (and verify M5 fails closed when clsGoldLoot==0!).
    t.engine.clsSpecificItemLoot = kClsSpecific;
    t.engine.clsFilteredItemLoot = kClsFiltered;
    t.engine.clsGoldLoot = 0;
    t.engine.gatherLootOffsetsResolved = true;
    CHECK(!t.engine.ResolveGatherLootFieldOffsets()); // M5: requires clsGoldLoot != 0!

    t.engine.clsGoldLoot = kClsGold;
    t.engine.offLootSourceEntries = 0x20;
    t.engine.offLootEntryLoots = 0x38;
    t.engine.offWeightLoot = 0x28;
    t.engine.offLootProviderAmount = 0x10;
    t.engine.offSpecificLootItem = 0x18;
    t.engine.offFilteredLootFilter = 0x18;
    CHECK(t.engine.ResolveGatherLootFieldOffsets());

    std::atomic<bool> stopTicker{false};
    std::thread ticker([&] {
        while (!stopTicker.load(std::memory_order_acquire)) {
            t.game.slot(&t.game, t.game.verified.data, nullptr);
            Sleep(2);
        }
    });

    CHECK(t.engine.EnsureGatherLootTargetsResolved(t.world));
    // Must contain EXACTLY 3 deduplicated whitelisted targets: lpSpecStack, lpFiltStack, lpGold.
    CHECK(t.engine.gatherLootTargets.size() == 3u);
    CHECK(t.engine.gatherLootTargets[0].amountAddr == reinterpret_cast<uintptr_t>(lpSpecStack.data + 0x10));
    CHECK(t.engine.gatherLootTargets[1].amountAddr == reinterpret_cast<uintptr_t>(lpFiltStack.data + 0x10));
    CHECK(t.engine.gatherLootTargets[2].amountAddr == reinterpret_cast<uintptr_t>(lpGold.data + 0x10));

    stopTicker.store(true, std::memory_order_release);
    ticker.join();
    t.engine.UninstallSimBridge();
    std::puts("PASS: GatherLoot fail-closed whitelist (Specific/Filtered/Gold only) and amtAddr deduplication");
}

void GatherLootPartialResolveAndRollingDrift() {
    size_t catCnt = 0;
    const CatalogItem* catItems = GetCatalogItems(catCnt);
    CHECK(catItems != nullptr && catCnt > 0);
    int64_t stackableGuid = 0;
    for (size_t i = 0; i < catCnt; ++i) {
        if (catItems[i].maxStack >= 50) { stackableGuid = catItems[i].guid; break; }
    }
    CHECK(stackableGuid != 0);

    struct alignas(8) FakeObj { uint8_t data[0x60]{}; };
    struct alignas(8) FakePtrArr {
        uint64_t klass = 0, monitor = 0, bounds = 0, maxLen = 0;
        uintptr_t items[4]{};
    };

    constexpr uintptr_t kClsSpecific = 0x11110000ULL;
    constexpr uintptr_t kClsFiltered = 0x22220000ULL;
    constexpr uintptr_t kClsGold     = 0x33330000ULL;

    auto makeSource = [&](FakeObj& lp, FakeObj& wl, FakePtrArr& wlArr, FakeObj& le, FakePtrArr& leArr, FakeObj& ls,
                          int32_t minV, int32_t maxV) {
        lp = {}; wl = {}; wlArr = {}; le = {}; leArr = {}; ls = {};
        std::memcpy(lp.data + 0x00, &kClsSpecific, 8);
        std::memcpy(lp.data + 0x10, &minV, 4);
        std::memcpy(lp.data + 0x14, &maxV, 4);
        std::memcpy(lp.data + 0x18, &stackableGuid, 8);
        uintptr_t p = reinterpret_cast<uintptr_t>(&lp);
        std::memcpy(wl.data + 0x28, &p, 8);
        wlArr.maxLen = 1;
        wlArr.items[0] = reinterpret_cast<uintptr_t>(&wl);
        p = reinterpret_cast<uintptr_t>(&wlArr);
        std::memcpy(le.data + 0x38, &p, 8);
        leArr.maxLen = 1;
        leArr.items[0] = reinterpret_cast<uintptr_t>(&le);
        p = reinterpret_cast<uintptr_t>(&leArr);
        std::memcpy(ls.data + 0x20, &p, 8);
    };

    static FakeObj gLpA{}, gWlA{}, gLeA{}, gLsA{};
    static FakePtrArr gWlArrA{}, gLeArrA{};
    static FakeObj gLpB{}, gWlB{}, gLeB{}, gLsB{};
    static FakePtrArr gWlArrB{}, gLeArrB{};
    makeSource(gLpA, gWlA, gWlArrA, gLeA, gLeArrA, gLsA, 1, 2);
    makeSource(gLpB, gWlB, gWlArrB, gLeB, gLeArrB, gLsB, 2, 3);

    static std::atomic<int> gPhase{1};
    gPhase.store(1);
    auto fnFindAsset = +[](uintptr_t, int64_t guid, uintptr_t) -> uintptr_t {
        if (guid == kResourceLootSources[0].guid) return reinterpret_cast<uintptr_t>(&gLsA);
        if (gPhase.load() >= 2 && guid == kResourceLootSources[1].guid) return reinterpret_cast<uintptr_t>(&gLsB);
        return 0ULL;
    };

    LocalTest t;
    t.engine.running = true;
    t.engine.stopRequested = false;
    t.engine.RestoreAllToggledFlags();
    t.game.tick();
    t.game.lookup = reinterpret_cast<uintptr_t>(fnFindAsset);
    CHECK(t.engine.RefreshAssetLookupTarget());

    // Honest gatherDropAvailable: false while gatherLootOffsetsResolved == false!
    t.engine.gatherLootOffsetsResolved = false;
    {
        LiveSnapshot snap{};
        t.engine.ReadHeroSnapshot(t.world, snap);
        CHECK(!snap.qol.gatherDropAvailable);
    }

    t.engine.clsSpecificItemLoot = kClsSpecific;
    t.engine.clsFilteredItemLoot = kClsFiltered;
    t.engine.clsGoldLoot = kClsGold;
    t.engine.offLootSourceEntries = 0x20;
    t.engine.offLootEntryLoots = 0x38;
    t.engine.offWeightLoot = 0x28;
    t.engine.offLootProviderAmount = 0x10;
    t.engine.offSpecificLootItem = 0x18;
    t.engine.offFilteredLootFilter = 0x18;
    t.engine.gatherLootOffsetsResolved = true;
    {
        LiveSnapshot snap{};
        t.engine.ReadHeroSnapshot(t.world, snap);
        CHECK(snap.qol.gatherDropAvailable);
    }

    std::atomic<bool> stopTicker{false};
    std::thread ticker([&] {
        while (!stopTicker.load(std::memory_order_acquire)) {
            t.game.slot(&t.game, t.game.verified.data, nullptr);
            Sleep(2);
        }
    });

    auto readPair = [](const FakeObj& lp) {
        int32_t mn = 0, mx = 0;
        std::memcpy(&mn, lp.data + 0x10, 4);
        std::memcpy(&mx, lp.data + 0x14, 4);
        return std::pair<int32_t, int32_t>{mn, mx};
    };

    // Phase 1: only source 0 resolves -> must NOT latch gatherLootTargetsResolved = true!
    t.engine.qolGatherDropMult.store(5);
    t.engine.ApplyGatherDropMultiplier(t.world, true);
    CHECK(t.engine.gatherLootTargets.size() == 1u);
    CHECK(!t.engine.gatherLootTargetsResolved);
    CHECK(t.engine.gatherLootAppliedMult == 5);
    CHECK((readPair(gLpA) == std::pair<int32_t, int32_t>{5, 10}));
    CHECK((readPair(gLpB) == std::pair<int32_t, int32_t>{2, 3}));

    // Phase 2: source 1 becomes loaded -> throttled retry discovers and immediately scales it without double-scaling A!
    gPhase.store(2);
    t.engine.lastGatherLootResolveAttemptMs = 0;
    t.engine.ApplyGatherDropMultiplier(t.world, true);
    CHECK(t.engine.gatherLootTargets.size() == 2u);
    CHECK((readPair(gLpA) == std::pair<int32_t, int32_t>{5, 10}));
    CHECK((readPair(gLpB) == std::pair<int32_t, int32_t>{10, 15}));

    // Non-front drift detection: reset gLpB (target #1) back to orig while gLpA (front) stays 5..10!
    {
        int32_t mn = 2, mx = 3;
        std::memcpy(gLpB.data + 0x10, &mn, 4);
        std::memcpy(gLpB.data + 0x14, &mx, 4);
    }
    t.engine.ApplyGatherDropMultiplier(t.world, true);
    CHECK((readPair(gLpA) == std::pair<int32_t, int32_t>{5, 10}));
    CHECK((readPair(gLpB) == std::pair<int32_t, int32_t>{10, 15}));

    // Disable -> restores both cleanly.
    t.engine.qolGatherDropMult.store(1);
    t.engine.ApplyGatherDropMultiplier(t.world, true);
    CHECK((readPair(gLpA) == std::pair<int32_t, int32_t>{1, 2}));
    CHECK((readPair(gLpB) == std::pair<int32_t, int32_t>{2, 3}));

    stopTicker.store(true, std::memory_order_release);
    ticker.join();
    t.engine.UninstallSimBridge();
    std::puts("PASS: GatherLoot partial-resolve retry, non-front rolling drift, and honest availability");
}

void StaticPickupScalingAndThreeLayerGuard() {
    size_t catCnt = 0;
    const CatalogItem* catItems = GetCatalogItems(catCnt);
    CHECK(catItems != nullptr && catCnt > 0);
    int64_t stack99Guid = 0, stackSmallGuid = 0, nonStackGuid = 0;
    uint32_t smallMaxStack = 0;
    for (size_t i = 0; i < catCnt; ++i) {
        if (!stack99Guid && catItems[i].maxStack >= 99) stack99Guid = catItems[i].guid;
        if (!stackSmallGuid && catItems[i].maxStack > 1 && catItems[i].maxStack <= 25) {
            stackSmallGuid = catItems[i].guid;
            smallMaxStack = catItems[i].maxStack;
        }
        if (!nonStackGuid && catItems[i].maxStack <= 1) nonStackGuid = catItems[i].guid;
    }
    CHECK(stack99Guid != 0 && stackSmallGuid != 0 && nonStackGuid != 0);

    // Build synthetic verified & predicted frames with LinkedEntity, LootContainer, RespawnableEntity, Inventory.
    constexpr int kCap = 16;
    constexpr int kCompLinked = 20;
    constexpr int kCompLootCont = 21;
    constexpr int kCompRespawn = 22;
    constexpr int kCompInv = 23;
    constexpr uintptr_t kClsStaticPickup = 0x55550000ULL;
    constexpr int64_t kHorseshoeCrabLoot = 1147639769189290294LL;
    constexpr int64_t kMushroomLoot = 823578215697629511LL;
    constexpr int64_t kNonResourceLoot = 201659223859094910LL; // lootSourceDefaultDestructible

    struct alignas(8) GuidArr {
        uint64_t klass = 0, monitor = 0, bounds = 0, maxLen = 1;
        int64_t guids[2]{};
    };
    struct alignas(8) FakeStaticPickupObj {
        uint8_t data[0x70]{};
    };
    auto makeStaticObj = [&](FakeStaticPickupObj& obj, GuidArr& arr, int64_t lootGuid) {
        obj = {}; arr = {};
        arr.maxLen = 1;
        arr.guids[0] = lootGuid;
        std::memcpy(obj.data + 0x00, &kClsStaticPickup, 8);
        uintptr_t pArr = reinterpret_cast<uintptr_t>(&arr);
        std::memcpy(obj.data + 0x58, &pArr, 8);
    };

    GuidArr arrCrab{}, arrMush{}, arrBad{};
    FakeStaticPickupObj objCrab{}, objMush{}, objBad{};
    makeStaticObj(objCrab, arrCrab, kHorseshoeCrabLoot);
    makeStaticObj(objMush, arrMush, kMushroomLoot);
    makeStaticObj(objBad, arrBad, kNonResourceLoot);

    struct alignas(8) PtrArray {
        uint64_t klass = 0, monitor = 0, bounds = 0, maxLen = 8;
        uintptr_t items[8]{};
    };
    struct alignas(8) ManagedList {
        uint64_t klass = 0, monitor = 0;
        uintptr_t items = 0;
        int32_t size = 0, version = 0;
    };
    PtrArray linkedObjArr{};
    linkedObjArr.maxLen = 3;
    linkedObjArr.items[0] = reinterpret_cast<uintptr_t>(&objCrab); // DataIndex = 1
    linkedObjArr.items[1] = reinterpret_cast<uintptr_t>(&objMush); // DataIndex = 2
    linkedObjArr.items[2] = reinterpret_cast<uintptr_t>(&objBad);  // DataIndex = 3
    ManagedList linkedList{};
    linkedList.items = reinterpret_cast<uintptr_t>(&linkedObjArr);
    linkedList.size = 3;
    uintptr_t storageHolder[4]{};
    storageHolder[2] = reinterpret_cast<uintptr_t>(&linkedList); // +0x10 -> List<StaticInstanceData>
    uint8_t instStorage[0x60]{};
    {
        uintptr_t pHolder = reinterpret_cast<uintptr_t>(storageHolder);
        std::memcpy(instStorage + kOffStorageLinkedEntityData, &pHolder, 8);
    }

    struct PickupFrame {
        alignas(8) uint8_t frameBuf[0x300]{};
        EntityRef info[kCap * 2]{}; // stride 0x10 (kEntityInfoStride)
        uint64_t masks[kCap]{};     // maskShift = 0 -> 1 word (64 bits) per entity
        SparseSetRaw sets[32]{};
        uintptr_t shared[4]{}, invList[3]{};
        // 16 inventory entries, stride 0x20 (+0x20 header in Il2CppArray)
        alignas(8) uint8_t invEntriesArr[0x20 + 16 * 0x20]{};
        alignas(8) uint8_t itemSlots[16][kItems36880.stride]{};

        // Dense blocks for up to 16 entities per component (entities at +0, comps at +0x80)
        struct alignas(8) CompBlock {
            EntityRef ents[kCap]{};
            uint8_t comps[kCap][0x40]{};
            uint16_t lookup[kCap]{};
            uintptr_t blkPtr = 0;
        } blkLinked{}, blkLoot{}, blkRespawn{}, blkInv{};

        void init(bool verified, uintptr_t storagePtr) {
            std::memset(frameBuf, 0, sizeof(frameBuf));
            frameBuf[0x18] = verified ? 1 : 0;
            int32_t cap = kCap;
            std::memcpy(frameBuf + 0x94, &cap, 4);
            uintptr_t pInfo = reinterpret_cast<uintptr_t>(info);
            std::memcpy(frameBuf + 0xA0, &pInfo, 8);
            uintptr_t pSets = reinterpret_cast<uintptr_t>(sets);
            int32_t ssLen = 32;
            std::memcpy(frameBuf + 0xC8, &pSets, 8);
            std::memcpy(frameBuf + 0xD0, &ssLen, 4);
            uintptr_t pShared = reinterpret_cast<uintptr_t>(shared);
            std::memcpy(frameBuf + 0x1B0, &pShared, 8);
            std::memcpy(frameBuf + kOffFrameInstanceDataStorage, &storagePtr, 8);

            shared[3] = reinterpret_cast<uintptr_t>(invList);
            invList[2] = reinterpret_cast<uintptr_t>(invEntriesArr);
            uint64_t arrLen = 16;
            std::memcpy(invEntriesArr + kOffIl2CppArrLength, &arrLen, 8);

            auto initBlock = [&](CompBlock& blk, int32_t compId) {
                blk = {};
                for (int i = 0; i < kCap; ++i) blk.lookup[i] = 0xFFFF;
                blk.blkPtr = reinterpret_cast<uintptr_t>(&blk);
                auto& ss = sets[compId];
                ss = {};
                ss.componentId = compId;
                ss.componentStride = 0x40;
                ss.denseBlockCapacity = kCap;
                ss.denseBlockOffset = static_cast<int32_t>(offsetof(CompBlock, comps));
                ss.denseBlockSize = ss.denseBlockOffset + kCap * 0x40;
                ss.lookupPtr = reinterpret_cast<uintptr_t>(blk.lookup);
                ss.denseBlockArray = reinterpret_cast<uintptr_t>(&blk.blkPtr);
                ss.denseBlockArrayCount = 1;
                ss.count = 0;
            };
            initBlock(blkLinked, kCompLinked);
            initBlock(blkLoot, kCompLootCont);
            initBlock(blkRespawn, kCompRespawn);
            initBlock(blkInv, kCompInv);
        }

        int addPickup(EntityRef ent, int32_t dataIdx, int32_t roll, int64_t despawnReal, uint8_t forceRespawn,
                      int invIdx, ItemRefHandle itemRef, int64_t itemGuid, uint16_t count) {
            info[ent.index * 2] = ent;
            masks[ent.index] |= (1ULL << kCompLinked) | (1ULL << kCompLootCont) |
                                (1ULL << kCompRespawn) | (1ULL << kCompInv);
            auto appendComp = [&](CompBlock& blk, int32_t compId) -> uint8_t* {
                const int slot = sets[compId].count++;
                blk.ents[slot] = ent;
                blk.lookup[ent.index] = static_cast<uint16_t>(slot);
                return blk.comps[slot];
            };
            uint8_t* lc = appendComp(blkLinked, kCompLinked);
            std::memcpy(lc + 0x08, &dataIdx, 4);
            uint8_t* cont = appendComp(blkLoot, kCompLootCont);
            std::memcpy(cont + 0x34, &roll, 4);
            uint8_t* resp = appendComp(blkRespawn, kCompRespawn);
            std::memcpy(resp + 0x08, &despawnReal, 8);
            resp[0x10] = forceRespawn;
            uint8_t* invc = appendComp(blkInv, kCompInv);
            InventoryRef iref{static_cast<uint32_t>(invIdx), 1u};
            std::memcpy(invc + 0x18, &iref, sizeof(iref));

            uint8_t* entry = invEntriesArr + kOffIl2CppArrData + static_cast<size_t>(invIdx) * 0x20;
            uint64_t hdr = static_cast<uint64_t>(iref.version) * 2ULL;
            std::memcpy(entry + 0x00, &hdr, 8);
            uint32_t dirty = 1u;
            uintptr_t pItems = reinterpret_cast<uintptr_t>(itemSlots[invIdx]);
            int32_t cnt = 1, cap = 1;
            std::memcpy(entry + 0x08 + 0x04, &dirty, 4);
            std::memcpy(entry + 0x08 + 0x08, &pItems, 8);
            std::memcpy(entry + 0x08 + 0x10, &cnt, 4);
            std::memcpy(entry + 0x08 + 0x14, &cap, 4);

            std::memset(itemSlots[invIdx], 0, kItems36880.stride);
            std::memcpy(itemSlots[invIdx] + kOffItemRef, &itemRef, sizeof(itemRef));
            std::memcpy(itemSlots[invIdx] + kOffItemCount, &count, sizeof(count));
            std::memcpy(itemSlots[invIdx] + kOffItemDataGuid, &itemGuid, sizeof(itemGuid));
            return sets[kCompLootCont].count - 1;
        }

        uint16_t itemCount(int invIdx) const {
            uint16_t c = 0;
            std::memcpy(&c, itemSlots[invIdx] + kOffItemCount, sizeof(c));
            return c;
        }
        uint32_t dirtyVer(int invIdx) const {
            uint32_t v = 0;
            const uint8_t* entry = invEntriesArr + kOffIl2CppArrData + static_cast<size_t>(invIdx) * 0x20;
            std::memcpy(&v, entry + 0x08 + 0x04, 4);
            return v;
        }
    };

    auto verFrame = std::make_unique<PickupFrame>();
    auto predFrame = std::make_unique<PickupFrame>();
    verFrame->init(true, reinterpret_cast<uintptr_t>(instStorage));
    predFrame->init(false, reinterpret_cast<uintptr_t>(instStorage));

    const EntityRef eCrab   {2, INT32_MIN + 1};
    const EntityRef eSmall  {3, INT32_MIN + 1};
    const EntityRef eBad    {4, INT32_MIN + 1};
    const EntityRef eNonStk {5, INT32_MIN + 1};
    const EntityRef eUnroll {6, INT32_MIN + 1};
    const EntityRef eDespwn {7, INT32_MIN + 1};
    const EntityRef eLateHi {8, INT32_MIN + 1};
    const EntityRef eLateLo {9, INT32_MIN + 1};

    auto addBoth = [&](EntityRef e, int32_t dIdx, int32_t roll, int64_t desp, uint8_t fp,
                       int invIdx, ItemRefHandle ir, int64_t guid, uint16_t cnt) {
        const int s = verFrame->addPickup(e, dIdx, roll, desp, fp, invIdx, ir, guid, cnt);
        predFrame->addPickup(e, dIdx, roll, desp, fp, invIdx, ir, guid, cnt);
        return s;
    };
    addBoth(eCrab,   1,  0,     0, 0, 1, {101, 1}, stack99Guid,    1); // whitelisted horseshoeCrab, pre-rolled
    addBoth(eSmall,  2,  0,     0, 0, 2, {102, 1}, stackSmallGuid, 3); // whitelisted mushroom, maxStack clamp test
    addBoth(eBad,    3,  0,     0, 0, 3, {103, 1}, stack99Guid,    1); // non-whitelisted -> untouched
    addBoth(eNonStk, 2,  0,     0, 0, 4, {104, 1}, nonStackGuid,   1); // non-stackable -> untouched
    const int unrollSlot = addBoth(eUnroll, 2, 42, 0, 0, 5, {105, 1}, stack99Guid, 1); // Roll!=0 initially -> Layer 2
    addBoth(eDespwn, 2,  0, 99999, 0, 6, {106, 1}, stack99Guid,    1); // despawned -> untouched

    LocalTest t;
    t.engine.running = true;
    t.engine.stopRequested = false;
    t.engine.RestoreAllToggledFlags();
    t.engine.itemLayout = kItems36880;
    t.engine.compIds.linkedEntity = kCompLinked;
    t.engine.compIds.lootContainer = kCompLootCont;
    t.engine.compIds.respawnableEntity = kCompRespawn;
    t.engine.compIds.inventory = kCompInv;
    t.engine.clsStaticPickupStaticInstanceData = kClsStaticPickup;
    t.engine.offStaticPickupLootSource = 0x58;
    t.engine.offLootSourceSources = 0x00;
    t.engine.offLootContainerRoll = 0x34;
    t.engine.offRespawnLastDespawnRealTime = 0x08;
    t.engine.offRespawnForcePending = 0x10;
    t.engine.offLinkedDataIndexDyn = 0x08;
    t.engine.offInvCompInventoryRefDyn = 0x18;
    t.engine.staticPickupOffsetsResolved = true;

    // Pre-populate 1 LootSourceData target so ApplyGatherDropMultiplier advances gatherLootAppliedMult cleanly.
    struct IntPair { int32_t mn; int32_t mx; };
    IntPair fakeAmt{1, 1};
    t.engine.gatherLootTargets = {{reinterpret_cast<uintptr_t>(&fakeAmt), 1, 1, 1, 1}};
    t.engine.gatherLootTargetsResolved = true;
    t.engine.gatherLootAppliedMult = 1;

    ActiveWorldContext w{};
    w.access = WorldAccess::Local;
    w.verifiedFrame = reinterpret_cast<uintptr_t>(verFrame->frameBuf);
    w.predictedFrame = reinterpret_cast<uintptr_t>(predFrame->frameBuf);
    w.verEcs.valid = true;
    w.verEcs.frame = w.verifiedFrame;
    w.verEcs.capacity = kCap;
    w.verEcs.pInfo = reinterpret_cast<uintptr_t>(verFrame->info);
    w.verEcs.pMasks = reinterpret_cast<uintptr_t>(verFrame->masks);
    w.verEcs.maskShift = 0;
    w.verEcs.pSparseSets = reinterpret_cast<uintptr_t>(verFrame->sets);
    w.verEcs.ssLen = 32;
    w.predEcs.valid = true;
    w.predEcs.frame = w.predictedFrame;
    w.predEcs.capacity = kCap;
    w.predEcs.pInfo = reinterpret_cast<uintptr_t>(predFrame->info);
    w.predEcs.pMasks = reinterpret_cast<uintptr_t>(predFrame->masks);
    w.predEcs.maskShift = 0;
    w.predEcs.pSparseSets = reinterpret_cast<uintptr_t>(predFrame->sets);
    w.predEcs.ssLen = 32;
    t.engine.lastKnownWorld = w;

    // 1) Initial 1 -> 10 transition: scales pre-rolled whitelisted pickups in BOTH frames, clamps smallMaxStack!
    t.engine.qolGatherDropMult.store(10);
    t.engine.ApplyGatherDropMultiplier(w, true);
    CHECK(fakeAmt.mn == 10 && fakeAmt.mx == 10);
    CHECK(verFrame->itemCount(1) == 10 && predFrame->itemCount(1) == 10);
    CHECK(verFrame->dirtyVer(1) == 2u && (predFrame->dirtyVer(1) & 0x80000000u) != 0);
    const uint16_t expectedSmall10 = static_cast<uint16_t>(std::min<uint32_t>(3u * 10u, std::min<uint32_t>(smallMaxStack, 99u)));
    CHECK(verFrame->itemCount(2) == expectedSmall10 && predFrame->itemCount(2) == expectedSmall10);
    CHECK(verFrame->itemCount(3) == 1 && predFrame->itemCount(3) == 1); // non-whitelisted untouched
    CHECK(verFrame->itemCount(4) == 1 && predFrame->itemCount(4) == 1); // non-stackable untouched
    CHECK(verFrame->itemCount(5) == 1 && predFrame->itemCount(5) == 1); // Roll!=0 untouched
    CHECK(verFrame->itemCount(6) == 1 && predFrame->itemCount(6) == 1); // despawned untouched
    CHECK(t.engine.rolledWhileScaledPickups.count(TrainerEngine::Impl::PackEntityKey(eUnroll)) == 1u);

    // 2) Layer 2 + Layer 3 double-scale guard:
    //    - eUnroll flips Roll -> 0 with count=10 (lazy-gen at 10x): MUST stay 10!
    //    - eLateHi appears newly with Roll==0 and count=10 (already >= M): MUST stay 10!
    //    - eLateLo appears newly with Roll==0 and count=1 (old 1x saved chunk, < M): MUST scale to 10!
    {
        int32_t zero = 0;
        uint16_t ten = 10;
        std::memcpy(verFrame->blkLoot.comps[unrollSlot] + 0x34, &zero, 4);
        std::memcpy(predFrame->blkLoot.comps[unrollSlot] + 0x34, &zero, 4);
        std::memcpy(verFrame->itemSlots[5] + kOffItemCount, &ten, 2);
        std::memcpy(predFrame->itemSlots[5] + kOffItemCount, &ten, 2);
    }
    addBoth(eLateHi, 2, 0, 0, 0, 7, {107, 1}, stack99Guid, 10);
    addBoth(eLateLo, 2, 0, 0, 0, 8, {108, 1}, stack99Guid, 1);
    t.engine.lastPickupScaleScanMs = 0;
    t.engine.ApplyGatherDropMultiplier(w, true);
    CHECK(verFrame->itemCount(1) == 10 && predFrame->itemCount(1) == 10); // no double-scale!
    CHECK(verFrame->itemCount(5) == 10 && predFrame->itemCount(5) == 10); // Layer 2 blocked!
    CHECK(verFrame->itemCount(7) == 10 && predFrame->itemCount(7) == 10); // Layer 3 blocked!
    CHECK(verFrame->itemCount(8) == 10 && predFrame->itemCount(8) == 10); // old 1x chunk scaled!

    // 3) Live multiplier change 10x -> 5x: rescales from origCount (not from 10)!
    t.engine.qolGatherDropMult.store(5);
    t.engine.ApplyGatherDropMultiplier(w, true);
    CHECK(verFrame->itemCount(1) == 5 && predFrame->itemCount(1) == 5);
    CHECK(verFrame->itemCount(8) == 5 && predFrame->itemCount(8) == 5);
    const uint16_t expectedSmall5 = static_cast<uint16_t>(std::min<uint32_t>(3u * 5u, std::min<uint32_t>(smallMaxStack, 99u)));
    CHECK(verFrame->itemCount(2) == expectedSmall5 && predFrame->itemCount(2) == expectedSmall5);

    // 4) Prune collected pickup (pendingDestroy == 1 on eLateLo):
    verFrame->itemSlots[8][kOffItemPendingDestroy] = 1;
    t.engine.lastPickupScaleScanMs = 0;
    t.engine.ApplyGatherDropMultiplier(w, true);
    CHECK(t.engine.scaledPickupItems.count(TrainerEngine::Impl::PackItemRefKey({108, 1})) == 0u);

    // 5) Disable (5x -> 1x): restores all remaining unpicked scaled pickups back to origCount in BOTH frames!
    t.engine.qolGatherDropMult.store(1);
    t.engine.ApplyGatherDropMultiplier(w, true);
    CHECK(verFrame->itemCount(1) == 1 && predFrame->itemCount(1) == 1);
    CHECK(verFrame->itemCount(2) == 3 && predFrame->itemCount(2) == 3);
    CHECK(t.engine.scaledPickupItems.empty() && t.engine.rolledWhileScaledPickups.empty());

    // 6) Re-enable 4x and verify RestoreAllToggledFlags() restores unpicked counts via lastKnownWorld!
    t.engine.qolGatherDropMult.store(4);
    t.engine.ApplyGatherDropMultiplier(w, true);
    CHECK(verFrame->itemCount(1) == 4 && predFrame->itemCount(1) == 4);
    t.engine.RestoreAllToggledFlags();
    CHECK(verFrame->itemCount(1) == 1 && predFrame->itemCount(1) == 1);
    CHECK(verFrame->itemCount(2) == 3 && predFrame->itemCount(2) == 3);
    CHECK(fakeAmt.mn == 1 && fakeAmt.mx == 1);
    CHECK(t.engine.scaledPickupItems.empty());

    // 7) Path A (#34): Direct Local -> Local hero EntityRef recreation with gatherDropMultiplier > 1
    //    must NOT double-scale pre-scaled (ePre1) or natively-rolled (eUnroll) pickups (M stays M, never M^2),
    //    and must still restore pre-scaled pickups cleanly on a later M -> 1 toggle.
    {
        WorldIdentity baseId{};
        baseId.session = 0x1000;
        baseId.quantum = 0x2000;
        baseId.transport = 0x3000;
        baseId.realmType = 1;
        baseId.game = 0x4000;
        baseId.handleId = 42;
        baseId.playerRef = 1;
        baseId.hero = EntityRef{2, -2147483647};
        baseId.characterRef = 7;
        t.engine.activeWorld = baseId;
        t.engine.activeAccess = WorldAccess::Local;
        t.engine.activeAccessMode = AccessMode::Default;
        t.engine.accessMode.store(static_cast<int>(AccessMode::Default));
        t.engine.gatherLootTargets = {{reinterpret_cast<uintptr_t>(&fakeAmt), 1, 1, 1, 1}};
        t.engine.gatherLootTargetsResolved = true;
        t.engine.gatherLootAppliedMult = 1;

        // Re-arm eUnroll as Roll != 0 before enabling 4x, then roll natively at 4x.
        int32_t pendingRoll = 42, zeroRoll = 0;
        uint16_t four = 4, one = 1;
        std::memcpy(verFrame->blkLoot.comps[unrollSlot] + 0x34, &pendingRoll, 4);
        std::memcpy(predFrame->blkLoot.comps[unrollSlot] + 0x34, &pendingRoll, 4);
        std::memcpy(verFrame->itemSlots[5] + kOffItemCount, &one, 2);
        std::memcpy(predFrame->itemSlots[5] + kOffItemCount, &one, 2);

        t.engine.qolGatherDropMult.store(4);
        t.engine.ApplyGatherDropMultiplier(w, true);
        CHECK(verFrame->itemCount(1) == 4 && predFrame->itemCount(1) == 4);
        CHECK(verFrame->itemCount(2) == 12 && predFrame->itemCount(2) == 12);
        CHECK(t.engine.rolledWhileScaledPickups.count(TrainerEngine::Impl::PackEntityKey(eUnroll)) == 1u);

        std::memcpy(verFrame->blkLoot.comps[unrollSlot] + 0x34, &zeroRoll, 4);
        std::memcpy(predFrame->blkLoot.comps[unrollSlot] + 0x34, &zeroRoll, 4);
        std::memcpy(verFrame->itemSlots[5] + kOffItemCount, &four, 2);
        std::memcpy(predFrame->itemSlots[5] + kOffItemCount, &four, 2);
        t.engine.lastPickupScaleScanMs = 0;
        t.engine.ApplyGatherDropMultiplier(w, true);
        CHECK(verFrame->itemCount(5) == 4 && predFrame->itemCount(5) == 4);

        // Simulate direct Local -> Local hero recreation (same SameSoloCharacterSession, new hero EntityRef).
        WorldIdentity reboundId = baseId;
        reboundId.hero = EntityRef{4, -2147483645};
        t.engine.TransitionTo(reboundId, WorldAccess::Local);
        CHECK(t.engine.qolGatherDropMult.load() == 4);
        CHECK(t.engine.gatherPickupSuppressInitialTransition);
        CHECK(!t.engine.scaledPickupItems.empty() && !t.engine.rolledWhileScaledPickups.empty());

        // Re-populate LootSourceData targets as post-rebind tick would and run ApplyGatherDropMultiplier.
        t.engine.gatherLootTargets = {{reinterpret_cast<uintptr_t>(&fakeAmt), 1, 1, 1, 1}};
        t.engine.gatherLootTargetsResolved = true;
        t.engine.lastPickupScaleScanMs = 0;
        t.engine.ApplyGatherDropMultiplier(w, true);
        CHECK(verFrame->itemCount(1) == 4 && predFrame->itemCount(1) == 4);   // MUST NOT double-scale to 16!
        CHECK(verFrame->itemCount(2) == 12 && predFrame->itemCount(2) == 12); // MUST NOT double-scale to 48!
        CHECK(verFrame->itemCount(5) == 4 && predFrame->itemCount(5) == 4);   // natively-rolled MUST stay 4!

        // Switching M -> 1 after hero rebind must still restore pre-scaled pickups cleanly!
        t.engine.qolGatherDropMult.store(1);
        t.engine.ApplyGatherDropMultiplier(w, true);
        CHECK(verFrame->itemCount(1) == 1 && predFrame->itemCount(1) == 1);
        CHECK(verFrame->itemCount(2) == 3 && predFrame->itemCount(2) == 3);
        CHECK(verFrame->itemCount(5) == 4 && predFrame->itemCount(5) == 4);
        CHECK(t.engine.scaledPickupItems.empty() && t.engine.rolledWhileScaledPickups.empty());
        CHECK(!t.engine.gatherPickupSuppressInitialTransition);

        // 8) Path B (#34): Loading pause with retired/torn lastKnownWorld frame + solo resume
        //    must NOT double-scale surviving M-count pickups, while genuine session change clears caches.
        std::memcpy(verFrame->blkLoot.comps[unrollSlot] + 0x34, &pendingRoll, 4);
        std::memcpy(predFrame->blkLoot.comps[unrollSlot] + 0x34, &pendingRoll, 4);
        std::memcpy(verFrame->itemSlots[5] + kOffItemCount, &one, 2);
        std::memcpy(predFrame->itemSlots[5] + kOffItemCount, &one, 2);

        t.engine.qolGatherDropMult.store(4);
        t.engine.ApplyGatherDropMultiplier(w, true);
        CHECK(verFrame->itemCount(1) == 4 && predFrame->itemCount(1) == 4);
        CHECK(verFrame->itemCount(2) == 12 && predFrame->itemCount(2) == 12);
        CHECK(t.engine.rolledWhileScaledPickups.count(TrainerEngine::Impl::PackEntityKey(eUnroll)) == 1u);

        std::memcpy(verFrame->blkLoot.comps[unrollSlot] + 0x34, &zeroRoll, 4);
        std::memcpy(predFrame->blkLoot.comps[unrollSlot] + 0x34, &zeroRoll, 4);
        std::memcpy(verFrame->itemSlots[5] + kOffItemCount, &four, 2);
        std::memcpy(predFrame->itemSlots[5] + kOffItemCount, &four, 2);
        t.engine.lastPickupScaleScanMs = 0;
        t.engine.ApplyGatherDropMultiplier(w, true);
        CHECK(verFrame->itemCount(5) == 4 && predFrame->itemCount(5) == 4);

        // Corrupt lastKnownWorld.verEcs.valid so RestoreScaledPickupItems(nullptr, true) cannot restore.
        t.engine.lastKnownWorld.verEcs.valid = false;
        ActiveWorldContext loadingUnv{};
        static_cast<WorldIdentity&>(loadingUnv) = reboundId;
        loadingUnv.access = WorldAccess::Unverified;
        loadingUnv.realmType = 0;
        t.engine.TransitionTo({}, WorldAccess::Unavailable, &loadingUnv);
        CHECK(t.engine.pausedSolo.has_value());
        CHECK(verFrame->itemCount(1) == 4); // torn frame left pickup at 4
        CHECK(!t.engine.scaledPickupItems.empty());

        // Restore live frame and resume solo session.
        t.engine.lastKnownWorld = w;
        WorldIdentity resumedId = reboundId;
        resumedId.hero = EntityRef{5, -2147483644};
        t.engine.TransitionTo(resumedId, WorldAccess::Local);
        CHECK(t.engine.qolGatherDropMult.load() == 4);
        CHECK(t.engine.gatherPickupSuppressInitialTransition);
        t.engine.gatherLootTargets = {{reinterpret_cast<uintptr_t>(&fakeAmt), 1, 1, 1, 1}};
        t.engine.gatherLootTargetsResolved = true;
        t.engine.lastPickupScaleScanMs = 0;
        t.engine.ApplyGatherDropMultiplier(w, true);
        CHECK(verFrame->itemCount(1) == 4 && predFrame->itemCount(1) == 4);   // MUST NOT double-scale to 16!
        CHECK(verFrame->itemCount(2) == 12 && predFrame->itemCount(2) == 12); // MUST NOT double-scale to 48!
        CHECK(verFrame->itemCount(5) == 4 && predFrame->itemCount(5) == 4);   // surviving natively-rolled stays 4!

        // Genuine character change must restore and clear all gather/pickup caches cleanly.
        WorldIdentity diffChar = resumedId;
        diffChar.characterRef = 8;
        t.engine.TransitionTo(diffChar, WorldAccess::Local);
        CHECK(t.engine.qolGatherDropMult.load() == 1);
        CHECK(verFrame->itemCount(1) == 1 && predFrame->itemCount(1) == 1);
        CHECK(verFrame->itemCount(2) == 3 && predFrame->itemCount(2) == 3);
        CHECK(t.engine.scaledPickupItems.empty() && t.engine.rolledWhileScaledPickups.empty());
        CHECK(!t.engine.gatherPickupSuppressInitialTransition);
    }

    t.engine.UninstallSimBridge();
    std::puts("PASS: StaticPickup scaling, 3-layer no-double-scale guard, teleport/pause preservation, and dual-frame restore");
}

void F7ActiveFrameRotationRebind() {
    LocalTest t;
    t.game.tick();
    auto& mb = t.mailbox();
    CHECK((mb.toggles.owned[0] & kToggleHp) != 0 && (mb.toggles.owned[1] & kToggleHp) != 0);
    CHECK(kToggleUpdateBudget == 1024u);

    // Simulate active F7 (Free Upgrades) holding upgradeActive=1 and upgradeMask!=0.
    mb.toggles.upgradeActive = 1;
    mb.toggles.upgradeMask = 0x1FFu;
    mb.toggles.upgradeBudget = kToggleUpdateBudget;
    CHECK(mb.toggles.NeedsRelease());
    CHECK(mb.toggles.ToggleBitsNeedRelease());

    const uintptr_t origFn = mb.toggles.binding.getWindowThreadProcessId;
    const uintptr_t origWin = mb.toggles.binding.window;
    const DWORD origPid = mb.toggles.binding.pid;
    const DWORD origTid = mb.toggles.binding.tid;

    // Frame rotation (e.g., Whisper teleport keeping same WorldIdentity while replacing frames).
    Fixture replacement;
    replacement.slot = t.game.slot;
    t.world.verifiedFrame = uintptr_t(&replacement.verified);
    t.world.predictedFrame = uintptr_t(&replacement.predicted);
    RefreshFrames(t.engine, t.world, replacement);

    // First tick retires stale owned bits on old frames without touching F7 state.
    t.engine.ApplyRealTimeToggles(t.world);
    CHECK(!mb.toggles.ToggleBitsNeedRelease() && mb.toggles.NeedsRelease());
    CHECK(mb.toggles.upgradeActive == 1 && mb.toggles.upgradeMask == 0x1FFu);

    // Second tick must rebind hero/frames while F7 stays active and re-apply F1/F4 on new frames.
    t.engine.ApplyRealTimeToggles(t.world);
    CHECK(t.engine.toggleBinding.frames[0] == t.world.verifiedFrame &&
          t.engine.toggleBinding.frames[1] == t.world.predictedFrame);
    CHECK(mb.toggles.upgradeActive == 1 && mb.toggles.upgradeMask == 0x1FFu);
    CHECK(mb.toggles.binding.getWindowThreadProcessId == origFn &&
          mb.toggles.binding.window == origWin &&
          mb.toggles.binding.pid == origPid &&
          mb.toggles.binding.tid == origTid);
    CHECK((mb.toggles.requested & kToggleHp) != 0);
    replacement.tick();
    replacement.verified.expect(true);
    replacement.predicted.expect(true);

    // Foreign owner guard: if F7 is active and binding.{window,pid,tid,fn} does not match,
    // BindToggles must fail closed and never overwrite the active F7 owner header.
    t.engine.ReleaseToggleRequest();
    replacement.tick();
    CHECK(!mb.toggles.ToggleBitsNeedRelease() && mb.toggles.NeedsRelease());
    t.engine.toggleBinding = {};
    mb.toggles.binding.pid = origPid ^ 1u;
    CHECK(!t.engine.BindToggles(t.world));
    CHECK(mb.toggles.binding.pid == (origPid ^ 1u));
    CHECK(t.engine.toggleBinding.window == 0);

    // Restore owner header and clear F7 so LocalTest destructor uninstalls cleanly.
    mb.toggles.binding.pid = origPid;
    mb.toggles.upgradeActive = 0;
    mb.toggles.upgradeMask = 0;
    mb.toggles.upgradeBudget = 0;
    CHECK(t.engine.BindToggles(t.world));
    std::puts("PASS: BindToggles rebinds across frame rotation with active F7 and rejects foreign F7 owner");
}

void VerifiedReleaseAlreadyZeroMarksDirty() {
    Fixture game;
    TrainerEngine::Impl engine;
    engine.ownerWindow = uintptr_t(CreateWindowW(L"STATIC", L"Solo release dirty test", WS_POPUP,
        0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr));
    CHECK(engine.ownerWindow);
    engine.proc.moonknightVenompoolProcessHandle_ = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION |
        PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, GetCurrentProcessId());
    engine.proc.pid_ = GetCurrentProcessId();
    engine.simTargets.targetsResolved = true;
    engine.simTargets.assetOptClass = uintptr_t(game.assetClass);
    engine.simTargets.vtableSlotAddr = uintptr_t(&game.slot);
    CHECK(engine.proc.Read(uintptr_t(&game.original), engine.simTargets.origUpdate));
    engine.compIds.health = ids[1];
    engine.compIds.stamina = ids[2];
    engine.compIds.focus = ids[3];
    engine.compIds.specialState = ids[4];
    engine.compIds.aiTargetable = ids[5];
    engine.compIds.inventory = ids[6];
    engine.compIds.heroInventory = 7;
    engine.compIds.equipment = 8;
    engine.compIds.hero = 9;
    engine.compIds.playerController = 10;
    engine.runtimeResolved = true;
    engine.viewFrameClass = uintptr_t(&game.klass);
    engine.localNetworkClass = uintptr_t(&game.localClass);

    bool v = false, p = false;
    ActiveWorldContext world{};
    CHECK(engine.ResolveActiveWorld(world, v, p) && world.access == WorldAccess::Local);
    engine.TransitionTo(world, world.access);
    engine.lastKnownWorld = world;
    CHECK(engine.EnsureSimBridgeInstalled(&world));

    auto& mb = *reinterpret_cast<SimBridgeMailbox*>(uintptr_t(game.slot) + kSimBridgePageSz);

    // Enable F1 on solo Verified-only update, then copy Verified -> Predicted.
    engine.lockHp = true;
    engine.ApplyRealTimeToggles(world);
    game.slot(&game, game.verified.data, nullptr);
    CHECK(game.verified.blocks[1].bytes[kOffHealthInfiniteEnabled] == 1);
    CHECK((mb.toggles.owned[0] & kToggleHp) != 0 && (mb.toggles.pendingCopy & kToggleHp) != 0);
    std::memcpy(game.predicted.blocks[1].bytes, game.verified.blocks[1].bytes,
                sizeof(game.predicted.blocks[1].bytes));
    CHECK(game.predicted.blocks[1].bytes[kOffHealthInfiniteEnabled] == 1);

    // Simulate Verified+0x48 already cleared to 0 without dirtying Verified's Health block.
    game.verified.blocks[1].bytes[kOffHealthInfiniteEnabled] = 0;
    game.verified.blocks[1].dirty = 0;

    // Release F1 on Verified-only update: owned[0] clears AND Verified Health block MUST be marked dirty.
    engine.lockHp = false;
    engine.ApplyRealTimeToggles(world);
    game.slot(&game, game.verified.data, nullptr);
    CHECK(mb.toggles.owned[0] == 0 && mb.toggles.owned[1] == 0);
    CHECK(game.verified.blocks[1].dirty == 1);

    // Dirty Verified block syncs 0 -> Predicted, unblocking PruneCleanPendingCopy on rebind.
    if (game.verified.blocks[1].dirty) {
        std::memcpy(game.predicted.blocks[1].bytes, game.verified.blocks[1].bytes,
                    sizeof(game.predicted.blocks[1].bytes));
        game.verified.blocks[1].dirty = 0;
    }
    CHECK(game.predicted.blocks[1].bytes[kOffHealthInfiniteEnabled] == 0);

    engine.toggleBinding = {};
    engine.lockHp = true;
    engine.ApplyRealTimeToggles(world);
    CHECK(mb.toggles.pendingCopy == 0);
    CHECK(engine.toggleBinding.hero == world.hero);
    CHECK((mb.toggles.requested & kToggleHp) != 0);
    game.slot(&game, game.verified.data, nullptr);
    CHECK(game.verified.blocks[1].bytes[kOffHealthInfiniteEnabled] == 1);

    // Clean teardown.
    engine.lockHp = false;
    engine.ApplyRealTimeToggles(world);
    game.slot(&game, game.verified.data, nullptr);
    std::memcpy(game.predicted.blocks[1].bytes, game.verified.blocks[1].bytes,
                sizeof(game.predicted.blocks[1].bytes));
    engine.UninstallSimBridge();
    CHECK(game.slot == &OriginalUpdate);
    CHECK(DestroyWindow(HWND(engine.ownerWindow)));
    std::puts("PASS: Verified .Lrelease marks block dirty even when flag was already 0, preventing pendingCopy deadlock");
}

void RefreshCommandWorldRenewsF7UpgradeBudget() {
    Fixture game;
    TrainerEngine::Impl engine;
    engine.ownerWindow = uintptr_t(CreateWindowW(L"STATIC", L"F7 budget renewal test", WS_POPUP,
        0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr));
    CHECK(engine.ownerWindow);
    engine.proc.moonknightVenompoolProcessHandle_ = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION |
        PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, GetCurrentProcessId());
    engine.proc.pid_ = GetCurrentProcessId();
    engine.simTargets.targetsResolved = true;
    engine.simTargets.assetOptClass = uintptr_t(game.assetClass);
    engine.simTargets.vtableSlotAddr = uintptr_t(&game.slot);
    CHECK(engine.proc.Read(uintptr_t(&game.original), engine.simTargets.origUpdate));
    engine.compIds.health = ids[1];
    engine.compIds.stamina = ids[2];
    engine.compIds.focus = ids[3];
    engine.compIds.specialState = ids[4];
    engine.compIds.aiTargetable = ids[5];
    engine.compIds.inventory = ids[6];
    engine.compIds.heroInventory = 7;
    engine.compIds.equipment = 8;
    engine.compIds.hero = 9;
    engine.compIds.playerController = 10;
    engine.runtimeResolved = true;
    engine.running = true;
    engine.stopRequested = false;
    engine.viewFrameClass = uintptr_t(&game.klass);
    engine.localNetworkClass = uintptr_t(&game.localClass);

    bool v = false, p = false;
    ActiveWorldContext world{};
    CHECK(engine.ResolveActiveWorld(world, v, p) && world.access == WorldAccess::Local);
    engine.TransitionTo(world, world.access);
    engine.lastKnownWorld = world;
    CHECK(engine.EnsureSimBridgeInstalled(&world));

    auto& mb = *reinterpret_cast<SimBridgeMailbox*>(uintptr_t(game.slot) + kSimBridgePageSz);
    CHECK(engine.BindToggles(world));

    // Activate F7 journal + mailbox state with low upgradeBudget (<= kToggleUpdateBudget / 2)
    // and F1-F3 OFF so we also verify RefreshCommandWorld renews without needing active refills.
    nrfw::upgrade_costs::Journal fakeJournal{};
    fakeJournal.Publish(0x1FFu);
    engine.upgradeGuard.signals_.journal = &fakeJournal;
    engine.upgrades.active = true;
    mb.toggles.upgradeMask = 0x1FFu;
    mb.toggles.upgradeActive = 1;
    mb.toggles.upgradeBudget = 100u;
    engine.lastRefillMs = 0;

    ActiveWorldContext refreshed{};
    CHECK(engine.RefreshCommandWorld(refreshed));
    CHECK(mb.toggles.upgradeBudget == kToggleUpdateBudget);

    // Clean up fake stack journal pointer & F7 bits before uninstall.
    engine.upgradeGuard.signals_.journal = nullptr;
    engine.upgrades.active = false;
    mb.toggles.upgradeMask = 0;
    mb.toggles.upgradeActive = 0;
    mb.toggles.upgradeBudget = 0;
    engine.UninstallSimBridge();
    CHECK(game.slot == &OriginalUpdate);
    CHECK(DestroyWindow(HWND(engine.ownerWindow)));
    std::puts("PASS: RefreshCommandWorld renews F7 upgradeBudget during long SimBridge command waits");
}
} // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc == 4) return Writer(HANDLE(std::strtoull(argv[1], nullptr, 10)),
        reinterpret_cast<Fixture*>(std::strtoull(argv[2], nullptr, 10)),
        HANDLE(std::strtoull(argv[3], nullptr, 10)));
    struct Case { const char* name; void (*run)(); };
#define CASE(name) Case{#name, &name}
    const Case cases[] = {
        {"ForcedExit", [] { ForcedExit(false); }},
        {"JobExit", [] { ForcedExit(true); }},
        CASE(ManualRelease), CASE(SharedFlagIsolation), CASE(MissingComponent), CASE(NewHero), CASE(PausedExit),
        CASE(RestartWhilePaused), CASE(ReplacedWorld), CASE(CommandIsolation),
        CASE(LostBeforeFirstUpdate), CASE(NoBridge), CASE(RemovedHero),
        CASE(CopyBeforePredictedUpdate), CASE(UpgradeAfterCrash), CASE(DifferentV6Layout),
        CASE(UnknownBridge), CASE(StaleWriter), CASE(PendingAfterCrash),
        CASE(UpgradeRetiredHero), CASE(LateForeignOwner), CASE(InvalidStorage), CASE(InvalidMask),
        CASE(StoppedWriter), CASE(StopDuringWork), CASE(NoRestartAfterCrash), CASE(VanishedWindow),
        CASE(RollbackDuringRelease), CASE(PartialCopy), CASE(SustainedUpdates), CASE(WorkerExit),
        CASE(SceneTransitionExit), CASE(WeightlessLifecycle),
        CASE(SoloNoPredictedUpdateDeadlock), CASE(RebuildSameVersionBridgeReplacement),
        CASE(InstagibLifecycle), CASE(SimBridgeBoundsAndHelpers), CASE(MultipliersLifecycle),
        CASE(CerimCoreFilterAndCleanseDispatch), CASE(InvokeSimBridgeCoreAndCleanse),
        CASE(MultipliersOnlyOwnerAndDrain), CASE(GatherLootFailClosedAndDedup),
        CASE(GatherLootPartialResolveAndRollingDrift), CASE(StaticPickupScalingAndThreeLayerGuard),
        CASE(F7ActiveFrameRotationRebind), CASE(VerifiedReleaseAlreadyZeroMarksDirty),
        CASE(RefreshCommandWorldRenewsF7UpgradeBudget)
    };
#undef CASE
    int ran = 0;
    for (const auto& c : cases) {
        if (argc == 1 || (argc == 2 && std::strcmp(argv[1], c.name) == 0)) {
            c.run();
            ++ran;
        }
    }
    CHECK(ran != 0);
    return 0;
}
