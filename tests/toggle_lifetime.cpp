// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% FREE / NOT FOR SALE. See LICENSE and NOTICE.
//
// The parent acts as the game. A disposable child runs the actual toggle writer
// against this fixture only. No game installation, process search or UI input.
#include "../src/memory_engine.cpp"
#include <cstdio>
#include <cstdlib>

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
        CASE(SoloNoPredictedUpdateDeadlock), CASE(RebuildSameVersionBridgeReplacement)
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
