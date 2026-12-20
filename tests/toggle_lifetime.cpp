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
constexpr int ids[] = {0, 94, 172, 88, 170, 28, 6};

struct Frame {
    alignas(8) uint8_t data[0x400]{};
    EntityRef info[4]{{}, {}, {1, INT32_MIN + 3}, {}};
    uint64_t masks[8]{};
    SparseSetRaw sets[176]{};
    uintptr_t shared[4]{}, inventories[3]{}, entries[8]{};
    uint8_t item[0x1B8]{};
    struct Block {
        EntityRef entity{1, INT32_MIN + 3};
        uint8_t bytes[0xB8]{};
        uint16_t lookup[2]{0xFFFF, 0};
        uintptr_t ptr = reinterpret_cast<uintptr_t>(this);
        uint64_t dirty = 0;
    } blocks[7]{};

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
        for (int i = 1; i <= 6; ++i) {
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

    Fixture() { assetClass[0xB8 / 8] = uintptr_t(&lookupSlot); }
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
    ActiveWorldContext world{};
    world.hero = {1, INT32_MIN + 3};
    RefreshFrames(engine, world, *game);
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

// A complete, self-contained path from the runtime's static view to the
// current session. It drives the real worker and public thread lifecycle.
struct WorldView {
    uintptr_t klass[24]{}, statics[5]{}, view[55]{}, handler[6]{};
    uintptr_t session[138]{}, game[84]{}, frames[4]{}, players[10]{}, player[5]{};

    void bind(TrainerEngine::Impl& engine, Fixture& f) {
        klass[0xB8/8] = uintptr_t(statics);
        statics[0x20/8] = uintptr_t(view);
        view[0x1B0/8] = uintptr_t(handler);
        handler[0x28/8] = uintptr_t(session);
        session[0x10/8] = 4ull << 32; // state at +0x14 = Running
        session[0x400/8] = 1;
        session[0x448/8] = uintptr_t(game);
        game[0x10/8] = uintptr_t(frames);
        frames[0x10/8] = uintptr_t(&f.verified);
        frames[0x18/8] = uintptr_t(&f.predicted);
        view[0x70/8] = uintptr_t(players);
        players[0x48/8] = uintptr_t(player);
        std::memcpy(&player[0x18/8], &f.verified.info[2], sizeof(EntityRef));
        player[0x20/8] = 1;

        engine.gameAssembly.base = uintptr_t(klass);
        engine.viewFrameClass = uintptr_t(klass);
        engine.runtimeResolved = true;
        engine.simTargets.shortcutReady = true;
        ActiveWorldContext world{};
        bool v = false, p = false;
        CHECK(engine.proc.IsProcessAlive() && engine.proc.Pid() == GetCurrentProcessId());
        CHECK(engine.ResolveActiveWorld(world, v, p) && v && p);
    }
};

void WorkerExit() {
    TrainerEngine trainer;
    auto& engine = *trainer.impl_;
    Fixture f;
    WorldView view;
    Setup(engine, OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION |
        PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, GetCurrentProcessId()), &f);
    const auto window = HWND(engine.ownerWindow);
    engine.RestoreAllToggledFlags();
    view.bind(engine, f);
    CHECK(trainer.Start(uintptr_t(window)));
    trainer.SetLockHp(true);
    trainer.SetLockStamina(true);
    trainer.SetInfiniteFocus(true);
    trainer.SetInvincible(true);
    trainer.SetInvisible(true);
    trainer.SetInfiniteDurability(true);
    const auto start = GetTickCount64();
    while (true) {
        const auto s = trainer.GetSnapshot();
        if (s.inWorld && s.lockHp && s.lockStamina && s.infiniteFocus &&
            s.invincible && s.invisible && s.infiniteDurability) break;
        CHECK(GetTickCount64() - start < 3000);
        Sleep(1);
    }
    f.tick();
    f.verified.expect(true);
    f.predicted.expect(true);
    trainer.RequestStop();
    CHECK(WaitForSingleObject(engine.threadHandle, 2500) == WAIT_OBJECT_0);
    // A queued UI/network event can arrive before the service joins.
    trainer.SetLockHp(true);
    engine.EnqueueCommand(TrainerCommand{});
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
        CHECK(!next.EnsureSimBridgeInstalled());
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
    CHECK(next.EnsureSimBridgeInstalled());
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
    CHECK(!next.EnsureSimBridgeInstalled());  // no live world evidence yet
    CHECK(!next.EnsureSimBridgeInstalled(&t.world)); // stale ECS cache
    RefreshFrames(next, t.world, replacement);
    CHECK(next.EnsureSimBridgeInstalled(&t.world));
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
    CHECK(waiting.EnsureSimBridgeInstalled());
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
    CHECK(!next.EnsureSimBridgeInstalled());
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
    CHECK(!next.EnsureSimBridgeInstalled());
    CHECK(mb.cancelled != 0);
    t.game.tick();
    CHECK(mb.handledSeq == 12 && mb.resultCode == -4);
    t.game.verified.expect(false);
    t.game.predicted.expect(false);
    CHECK(next.EnsureSimBridgeInstalled());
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
        WorldView view;
        TrainerEngine::Impl engine;
        auto world = Setup(engine, OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION |
            PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, GetCurrentProcessId()), &game);
        view.bind(engine, game);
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
        view.session[0x10 / 8] = 0;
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
            CHECK(cleanup.EnsureSimBridgeInstalled());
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
            CHECK(next.EnsureSimBridgeInstalled(&newWorld));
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
        CASE(ManualRelease), CASE(MissingComponent), CASE(NewHero), CASE(PausedExit),
        CASE(RestartWhilePaused), CASE(ReplacedWorld), CASE(CommandIsolation),
        CASE(LostBeforeFirstUpdate), CASE(NoBridge), CASE(RemovedHero),
        CASE(CopyBeforePredictedUpdate), CASE(UpgradeAfterCrash), CASE(DifferentV6Layout),
        CASE(UnknownBridge), CASE(StaleWriter), CASE(PendingAfterCrash),
        CASE(UpgradeRetiredHero), CASE(LateForeignOwner), CASE(InvalidStorage), CASE(InvalidMask),
        CASE(StoppedWriter), CASE(StopDuringWork), CASE(NoRestartAfterCrash), CASE(VanishedWindow),
        CASE(RollbackDuringRelease), CASE(PartialCopy), CASE(SustainedUpdates), CASE(WorkerExit),
        CASE(SceneTransitionExit)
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
