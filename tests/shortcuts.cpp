// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% FREE / NOT FOR SALE. See LICENSE and NOTICE.
// Exercise the actual radar, worker and bridge against an in-process Quantum fixture.
#include "../src/remote_server.cpp"
#include "../src/active_map.hpp"
#include "../src/memory_engine.cpp"
#include <cstdio>
#include <cstdlib>
#include <thread>

namespace {
using namespace nrfw;
#define CHECK(test) do { if (!(test)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); std::exit(1); } } while (false)

template<size_t Size> struct Bytes {
    alignas(8) uint8_t data[Size]{};
    template<class T> void put(size_t offset, T value) {
        CHECK(offset + sizeof(T) <= Size);
        std::memcpy(data + offset, &value, sizeof(value));
    }
};

constexpr int N = 4;
struct Block {
    EntityRef ent[N]{};
    Bytes<128> comps[N]{};
    uint16_t lookup[N + 1]{0xFFFF, 0, 1, 2, 3};
    uintptr_t ptr = uintptr_t(this);
};

constexpr int gate = 296468324, platform = 1983798116;
struct Fixture {
    Bytes<0x400> frame;
    EntityRef info[(N + 1) * 2]{};
    uint64_t masks[N + 1]{};
    SparseSetRaw sets[8]{};
    Block blocks[5];
    Bytes<0x100> storage;
    uintptr_t holder[3]{}, list[4]{}, array[4 + N]{};
    uintptr_t classes[N][3]{};
    Bytes<0x140> objects[N];
    Bytes<0x40> links;
    using Update = void (*)(void*, void*, void*);
    static void Original(void*, void*, void*) {}
    Update slot = &Original;
    uintptr_t lookup = uintptr_t(&Original), lookupSlot = uintptr_t(&lookup);
    uintptr_t assetClass[24]{};
    std::vector<int64_t> triggers, resets;
    std::function<void()> beforeTick;
    static inline Fixture* current = nullptr;
    static void Trigger(void* frame, int64_t id, bool, void* mi) {
        CHECK(frame == &current->frame && mi == &current->triggers);
        current->triggers.push_back(id);
        int64_t linkedId = 0;
        std::memcpy(&linkedId, current->blocks[1].comps[1].data, sizeof(linkedId));
        if (id == linkedId && std::string_view(reinterpret_cast<const char*>(current->classes[1][2])) ==
                                "MovingPlatformStaticInstanceData") {
            current->blocks[4].comps[1].data[0x1C] ^= 1;
        }
    }
    static void Reset(void* frame, int64_t id, bool allow, void* mi) {
        CHECK(frame == &current->frame && mi == &current->resets && allow);
        current->resets.push_back(id);
        for (int i = 0; i < N; ++i) {
            const auto& b = current->blocks[1].comps[i];
            int64_t guid = 0;
            std::memcpy(&guid, b.data, sizeof(guid));
            if (guid != id) continue;
            auto& instance = current->blocks[2].comps[i];
            const std::string_view name(reinterpret_cast<const char*>(current->classes[i][2]));
            if (name == "LeverStaticInstanceData") {
                instance.put(0x20, int(current->objects[i].data[0x60]));
                instance.put(0x24, uint8_t(0));
            } else if (name == "DoorStaticInstanceData") instance.put(0x28, uint8_t(0));
            else if (name == "LadderStaticInstanceData") instance.put(0x29, uint8_t(0));
        }
    }
    TrainerEngine api;
    TrainerEngine::Impl& engine = *api.impl_;
    ActiveWorldContext world;

    void entity(int i, int32_t guid, const char* name) {
        classes[i][2] = uintptr_t(name);
        objects[i].put(0, classes[i]);
        array[4 + i] = uintptr_t(&objects[i]);
        blocks[1].comps[i].put(0, int64_t(guid));
        blocks[1].comps[i].put(8, i + 1);
        engine.staticClassKindCache.clear();
    }

    // Preserve the shortcut fixture's existing four entities. Slot zero is
    // a separate local hero so the real world and owner checks run unchanged.
    Bytes<0x400> prediction;
    Bytes<0x480> viewClass, statics, view, handler, session, players, game, frames, quantum, net, netClass, map, locals, refs;
    Bytes<0xd10> localBlocks[3];
    uintptr_t localPointers[3]{};
    uint16_t localLookup[N + 1]{};

    void bindSolo() {
        engine.viewFrameClass = uintptr_t(&viewClass);
        engine.localNetworkClass = uintptr_t(&netClass);
        engine.runtimeResolved = true;
        engine.compIds.playerController = 5;
        engine.compIds.hero = 6;
        engine.compIds.health = 7;
        const EntityRef playerHero{0, INT32_MIN + 1};
        info[0] = playerHero;
        masks[0] = 0xe0;
        for (int i = 0; i < 3; ++i) {
            auto& set = sets[i + 5];
            set.componentId = i + 5;
            set.count = set.denseBlockCapacity = set.denseBlockArrayCount = 1;
            set.componentStride = 0xd00;
            set.denseBlockOffset = 8;
            set.denseBlockSize = set.denseBlockOffset + set.componentStride;
            set.lookupPtr = uintptr_t(localLookup);
            localBlocks[i].put(0, playerHero);
            localPointers[i] = uintptr_t(&localBlocks[i]);
            set.denseBlockArray = uintptr_t(&localPointers[i]);
        }
        localBlocks[0].put(8 + kOffPlayerCtrlPlayerRef, 1);
        localBlocks[0].put(8 + kOffPlayerCtrlHero, playerHero);
        localBlocks[1].put(8 + kOffHeroCharacterRef, 7);
        localBlocks[2].put(8 + kOffHealthMaxAmount, int64_t{100 * kFpOne});
        frame.put(kOffFrameSparseSetsLength, 8);
        frame.put(kOffFrameNumber, 11);
        frame.put(kOffFrameActivePlayers, 1);
        prediction = frame;
        prediction.put(kOffFrameVerified, uint8_t{0});
        viewClass.put(0xb8, &statics);
        statics.put(0x20, &view);
        view.put(0x1b0, &handler);
        view.put(0x70, &players);
        handler.put(kOffSessionHandlerBoundHandle, &session);
        session.put(kOffSessionState, kSessionStateRunning);
        session.put(kOffSessionInsertedPlayer, uint8_t{1});
        session.put(kOffSessionDefinitionType, 1);
        session.put(kOffSessionGame, &game);
        session.put(kOffSessionDeterministic, &quantum);
        players.put(kOffPlayersGame, &game);
        game.put(kOffGameCurrentFrames, &frames);
        frames.put(kOffFramesVerified, &frame);
        frames.put(kOffFramesPredicted, &prediction);
        quantum.put(kOffQuantumMode, 1);
        quantum.put(kOffQuantumGame, &game);
        quantum.put(kOffQuantumNetwork, &net);
        net.put(0, &netClass);
        net.put(kOffLocalNetworkSession, &quantum);
        quantum.put(kOffQuantumLocalPlayerMap, &map);
        map.put(kOffPlayerMapPlayers, &locals);
        locals.put(0x10, &refs);
        locals.put(0x18, 1);
        refs.put(0x18, 1);
        refs.put(0x20, 1);
        bool ver = false, pred = false;
        CHECK(engine.ResolveActiveWorld(world, ver, pred) && world.access == WorldAccess::Local);
        engine.TransitionTo(world, world.access);
        engine.BindShortcutWorld(&world);
        engine.writableRevision = engine.realmRevision = engine.worldRevision;
        CHECK(engine.EnsureSimBridgeInstalled());
    }

    Fixture() {
        engine.ownerWindow = uintptr_t(CreateWindowW(L"STATIC", L"Shortcut test", WS_POPUP,
            0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr));
        CHECK(engine.ownerWindow);
        engine.proc.moonknightVenompoolProcessHandle_ = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION |
            PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, GetCurrentProcessId());
        engine.proc.pid_ = GetCurrentProcessId();
        engine.compIds.linkedEntity = 1;
        engine.compIds.entityInstData128 = 2;
        engine.compIds.transformComp = 3;
        engine.compIds.movingPlatformComp = 4;
        current = this;
        assetClass[0xB8 / 8] = uintptr_t(&lookupSlot);
        auto& targets = engine.simTargets;
        targets.targetsResolved = targets.shortcutReady = true;
        targets.assetOptClass = uintptr_t(assetClass);
        targets.vtableSlotAddr = uintptr_t(&slot);
        targets.origUpdate = uintptr_t(&Original);
        targets.fnTriggerEntity = uintptr_t(&Trigger);
        targets.miTriggerEntity = uintptr_t(&triggers);
        targets.fnUntriggerEntity = uintptr_t(&Reset);
        targets.miUntriggerEntity = uintptr_t(&resets);
        for (int i = 0; i < N; ++i) {
            info[2 * (i + 1)] = {i + 1, INT32_MIN + 3};
            masks[i + 1] = 0x1E;
        }
        for (int id = 1; id <= 4; ++id) {
            auto& ss = sets[id];
            auto& b = blocks[id];
            for (int i = 0; i < N; ++i) b.ent[i] = info[2 * (i + 1)];
            ss.componentId = id;
            ss.componentStride = 128;
            ss.denseBlockCapacity = ss.count = N;
            ss.denseBlockOffset = sizeof(b.ent);
            ss.lookupPtr = uintptr_t(b.lookup);
            ss.denseBlockArray = uintptr_t(&b.ptr);
            ss.denseBlockArrayCount = 1;
        }
        frame.put(0x18, uint8_t(1));
        frame.put(0x94, N + 1);
        frame.put(0xA0, info);
        frame.put(0xB0, masks);
        frame.put(0xC8, sets);
        frame.put(0xD0, 5);
        frame.put(0x220, &storage);
        storage.put(0x48, holder);
        holder[2] = uintptr_t(list);
        list[2] = uintptr_t(array);
        list[3] = array[3] = N;
        entity(0, gate, "LeverStaticInstanceData");
        entity(1, platform, "MovingPlatformStaticInstanceData");
        objects[0].put(0x64, uint8_t(1));
        objects[0].put(0x68, &links);
        links.put(0x18, uint64_t(1));
        links.put(0x20, platform);

        bindSolo();
    }

    ~Fixture() {
        engine.UninstallSimBridge();
        if (engine.ownerWindow) DestroyWindow(HWND(engine.ownerWindow));
    }

    bool run(ShortcutAction action, int id = gate, int version = INT32_MIN + 3) {
        TrainerCommand cmd{};
        cmd.shortcutInstanceGuid = id;
        cmd.shortcutEntIndex = 1;
        cmd.shortcutEntVersion = version;
        cmd.shortcutAction = action;
        cmd.shortcutWorldId = engine.shortcutWorldId.load();
        return dispatch(cmd);
    }

    bool dispatch(const TrainerCommand& cmd) {
        triggers.clear();
        resets.clear();
        const auto seq = engine.snapshot.lastActionSeq;
        withTicks([&] { engine.ExecuteTriggerShortcut(world, cmd); });
        CHECK(engine.snapshot.lastActionSeq == seq + 1);
        return engine.snapshot.lastActionSuccess;
    }

    template<class Action>
    void withTicks(Action action) {
        std::atomic<bool> stop{false};
        std::thread tick([&] {
            while (!stop.load()) {
                const auto* mb = reinterpret_cast<volatile SimBridgeMailbox*>(uintptr_t(slot) + kSimBridgePageSz);
                if (beforeTick) {
                    // Don't let a request published between this poll and slot()
                    // get consumed before the simulated world change.
                    if (mb->pendingSeq == mb->handledSeq) {
                        Sleep(1);
                        continue;
                    }
                    beforeTick();
                    beforeTick = {};
                }
                slot(this, &frame, nullptr);
                Sleep(1);
            }
        });
        action();
        stop.store(true);
        tick.join();
        CHECK(!beforeTick);
    }

    ShortcutSnapshot scan() {
        engine.BindShortcutWorld(&world);
        engine.RefreshShortcuts(world, true, 0, 0, 0);
        CHECK(engine.cachedShortcuts && !engine.cachedShortcuts->empty());
        for (const auto& row : *engine.cachedShortcuts)
            if (row.entityIndex == 1) return row;
        std::abort();
    }
};

void CoopRiskActions() {
    Fixture f;
    auto& e = f.engine;
    e.running = true;
    // A shared realm with one connected player must still exercise the co-op policy.
    f.session.put(kOffSessionDefinitionType, 2);
    f.quantum.put(kOffQuantumMode, 0);
    f.net.put(0, &f.view);
    bool verified = false, predicted = false;
    CHECK(e.ResolveActiveWorld(f.world, verified, predicted) && f.world.access == WorldAccess::Coop);
    auto switchMode = [&](AccessMode mode) {
        f.api.SetAccessMode(mode);
        e.TransitionTo(f.world, f.world.access);
        e.BindShortcutWorld(&f.world);
        LiveSnapshot snap{};
        snap.inWorld = true;
        e.CommitSnapshot(snap);
        CHECK(e.activeAccess == WorldAccess::Coop);
        CHECK(e.snapshot.realmWriteAllowed == (mode == AccessMode::RiskAll));
    };
    constexpr int ladder = -2042505619; // SW Lower Keep
    f.entity(0, ladder, "LadderStaticInstanceData");
    f.objects[0].put(kOffLadderStaticType, 1);
    f.blocks[2].comps[0].put(kOffLadderInstKickedDown, uint8_t{1});
    auto request = [&](ShortcutAction action) {
        const auto row = f.scan();
        return f.api.RequestTriggerShortcut(e.worldRevision, row.instanceGuid, row.entityIndex,
                                            row.entityVersion, action, row.worldId);
    };
    auto execute = [&] {
        const auto seq = e.snapshot.lastActionSeq;
        f.withTicks([&] { CHECK(e.ExecutePendingCommands(f.world)); });
        CHECK(e.snapshot.lastActionSeq == seq + 1 && e.snapshot.lastActionSuccess);
    };
    switchMode(AccessMode::Default);
    CHECK(!request(ShortcutAction::Close) && !f.api.RequestRestockAllVendors(e.worldRevision));
    CHECK(!e.LocalUpgradeSession(f.world));
    SimBridgeMailbox req{}, out{};
    std::memcpy(&req.heroEntity, &f.world.hero, sizeof(f.world.hero));
    for (auto op : {kSimOpTriggerShortcut, kSimOpUntriggerShortcut, kSimOpForceRestockAllVendors,
                    kSimOpLoadoutBatch, kSimOpResolveAssets}) {
        req.op = op;
        CHECK(e.InvokeSimBridge(req, out, 1) == SimInvokeStatus::Cancelled);
    }
    switchMode(AccessMode::RiskAll);
    // Only the legacy 36880 profile permits this override. A shortcut
    // fixture has no game image, so explicitly exercise each F7 policy.
    CHECK(!e.simTargets.recovery.profile && !e.LocalUpgradeSession(f.world));
    e.simTargets.recovery.profile = &upgrade_costs::kBuild37072;
    CHECK(!e.LocalUpgradeSession(f.world));
    e.simTargets.recovery.profile = &upgrade_costs::kBuild37081;
    CHECK(!e.LocalUpgradeSession(f.world));
    e.simTargets.recovery.profile = &upgrade_costs::kBuild36880;
    CHECK(e.LocalUpgradeSession(f.world));
    e.simTargets.recovery.profile = nullptr;
    CHECK(e.EnsureSimBridgeInstalled());
    // Even in RiskAll, a personal grant cannot spill over into distributed loot.
    req.op = kSimOpGiveItem;
    req.fallback = kFallbackAllOrNothing;
    req.flags = 0;
    CHECK(e.InvokeSimBridge(req, out, 1) == SimInvokeStatus::Cancelled);
    req.flags = kTransferFlagsSkipDistributedLoot;
    req.fallback = kFallbackDropBag;
    CHECK(e.InvokeSimBridge(req, out, 1) == SimInvokeStatus::Cancelled);
    req.op = kSimOpTriggerShortcut;
    std::memcpy(&req.heroEntity, &f.info[2], sizeof(EntityRef)); // not the local hero
    CHECK(e.InvokeSimBridge(req, out, 1) == SimInvokeStatus::Cancelled);
    CHECK(f.scan().canClose && request(ShortcutAction::Close));
    execute();
    CHECK(f.resets == std::vector<int64_t>{ladder} && !f.scan().isOpen);
    CHECK(request(ShortcutAction::Open));
    execute();
    CHECK(f.triggers == std::vector<int64_t>{ladder});

    static int restocks, swaps;
    restocks = swaps = 0;
    auto& targets = e.simTargets;
    targets.vendorRestockReady = true;
    targets.fnForceRestockVendors = uintptr_t(+[](void* frame, void*) {
        CHECK(frame == &Fixture::current->frame);
        ++restocks;
    });
    CHECK(f.api.RequestRestockAllVendors(e.worldRevision));
    execute();
    CHECK(restocks == 1);

    targets.loadoutReady = true;
    auto swap = +[](void* frame, uint64_t, uint64_t slot, uint64_t core) {
        CHECK(frame == &Fixture::current->frame && slot == 0 && core == 123);
        ++swaps;
    };
    targets.loadoutFns[kLoadoutFnChangeEquipment] = uintptr_t(swap);
    targets.loadoutFns[kLoadoutFnSetAttributeCoreAtSlot] = uintptr_t(swap);
    LoadoutPreset preset{};
    preset.cores[0] = 123;
    CHECK(f.api.RequestApplyLoadout(e.worldRevision, preset));
    execute();
    CHECK(swaps == 1);

    // Parry uses the same dispatch path for asset resolution, without a queued command.
    static Bytes<0x80> plugin;
    plugin.put(e.offParryPluginStart, int64_t{100});
    plugin.put(e.offParryPluginEnd, int64_t{200});
    f.lookup = uintptr_t(+[](void*, int64_t guid, void*) -> uintptr_t {
        return guid == 2649344157635976578LL ? uintptr_t(&plugin) : 0;
    });
    e.qolParryWindowMult = 2.0f;
    f.withTicks([&] { e.ApplyRealTimeToggles(f.world); });
    CHECK(ReadSlot<int64_t>(plugin.data, e.offParryPluginEnd) == 300);

    CHECK(f.api.RequestRestockAllVendors(e.worldRevision));
    switchMode(AccessMode::ReadOnly);
    CHECK(e.commandQueue.empty() && !request(ShortcutAction::Open));
    CHECK(ReadSlot<int64_t>(plugin.data, e.offParryPluginEnd) == 200);
    switchMode(AccessMode::Default);
    CHECK(!f.api.RequestApplyLoadout(e.worldRevision, preset) && !request(ShortcutAction::Open));
    e.running = false;
    std::puts("PASS co-op RiskAll ladder close/open, restock, loadout, parry and mode reset");
}

void ShortcutFailureFeedback() {
    Fixture f;
    f.entity(0, -5, "LadderStaticInstanceData");
    f.objects[0].put(kOffLadderStaticType, 1);
    f.engine.simTargets.fnTriggerEntity = 0;
    CHECK(!f.run(ShortcutAction::Open, -5) && f.triggers.empty());
    const auto notReady = f.engine.snapshot.lastActionMessage;
    // A switch after admission but before dispatch cancels the action.
    f.engine.simTargets.fnTriggerEntity = uintptr_t(&Fixture::Trigger);
    f.api.SetAccessMode(AccessMode::ReadOnly);
    CHECK(!f.run(ShortcutAction::Open, -5) && f.triggers.empty());
    const auto& cancelled = f.engine.snapshot.lastActionMessage;
    CHECK(!notReady.empty() && !cancelled.empty() && notReady != cancelled);
}

void PreOpened() {
    Fixture f;
    CHECK(f.scan().isOpen);  // Lever == InitialState == 0, linked platform A.
    f.blocks[4].comps[1].put(0x1C, 1);
    CHECK(!f.scan().isOpen); // Reloaded lever, persisted closed platform B.
    CHECK(f.run(ShortcutAction::Open));
    CHECK(f.triggers == std::vector<int64_t>{platform} && f.resets.empty());
    CHECK(f.scan().isOpen);
    CHECK(f.run(ShortcutAction::Open));
    CHECK(f.triggers.empty() && f.resets.empty());
    CHECK(f.run(ShortcutAction::Close));
    CHECK(f.triggers == std::vector<int64_t>{platform} && f.resets.empty());
    CHECK(f.run(ShortcutAction::Close));
    CHECK(f.triggers.empty() && f.resets.empty());
    f.blocks[2].comps[0].put(0x20, 1);
    f.blocks[2].comps[0].put(0x24, uint8_t(1));
    CHECK(f.run(ShortcutAction::Open));
    CHECK(f.resets == std::vector<int64_t>{gate} && f.triggers == std::vector<int64_t>{platform});
    CHECK(f.scan().isOpen);
    f.blocks[2].comps[0].put(0x24, uint8_t(1));
    CHECK(f.scan().canOpen); // Repair even if the platform already recovered.
    CHECK(f.run(ShortcutAction::Open));
    CHECK(f.resets == std::vector<int64_t>{gate} && f.triggers.empty());
}

void PreOpenedStateMatrix(Fixture& f, int guid, int outputGuid) {
    // A realm reload can leave all three inputs independent. Try every state
    // with each action twice on the same live platform.
    auto& lever = f.blocks[2].comps[0];
    auto& output = f.blocks[4].comps[1];
    for (int flags = 0; flags < 8; ++flags) {
        const bool open = (flags & 4) == 0;
        const bool stuck = (flags & 3) != 0;
        for (const auto action : {ShortcutAction::Open, ShortcutAction::Close}) {
            const bool wantOpen = action == ShortcutAction::Open;
            lever.put(0x20, flags & 1);
            lever.put(0x24, uint8_t((flags >> 1) & 1));
            output.put(0x1C, open ? 0 : 1);
            const auto before = f.scan();
            CHECK(before.isOpen == open && before.canOpen == (!open || stuck) && before.canClose == open);
            CHECK(f.run(action, guid));
            CHECK(f.triggers.size() == size_t(open != wantOpen));
            if (!f.triggers.empty()) CHECK(f.triggers.front() == outputGuid);
            CHECK(f.resets.size() == size_t(stuck && (wantOpen || open)));
            if (!f.resets.empty()) CHECK(f.resets.front() == guid);
            const auto after = f.scan();
            CHECK(after.isOpen == wantOpen && after.canOpen == !wantOpen && after.canClose == wantOpen);
            CHECK(f.run(action, guid) && f.triggers.empty() && f.resets.empty());
        }
    }
}

void ChangedRealm() {
    Fixture f;
    f.engine.running = true;
    f.world.session = 10;
    f.world.game = 11;
    const auto row = f.scan();
    CHECK(f.api.RequestTriggerShortcut(f.engine.worldRevision, row.instanceGuid, row.entityIndex, row.entityVersion, ShortcutAction::Close));
    const auto cmd = f.engine.commandQueue.front();
    f.engine.commandQueue.clear();
    f.engine.running = false;
    // EntityRef and GUID can both be identical in the next realm.
    f.world.session = 12;
    f.world.game = 13;
    CHECK(f.scan().isOpen);
    CHECK(!f.dispatch(cmd));
    CHECK(f.triggers.empty() && f.resets.empty());
    f.engine.running = true;
    CHECK(!f.api.RequestTriggerShortcut(f.engine.worldRevision, row.instanceGuid, row.entityIndex, row.entityVersion, ShortcutAction::Close, row.worldId));
    const auto current = f.scan();
    CHECK(current.worldId && current.worldId != row.worldId);
    CHECK(f.api.RequestTriggerShortcut(f.engine.worldRevision, row.instanceGuid, row.entityIndex, row.entityVersion, ShortcutAction::Close, current.worldId));
    f.engine.BindShortcutWorld(nullptr);
    CHECK(!f.engine.cachedShortcuts);
    CHECK(!f.api.RequestTriggerShortcut(f.engine.worldRevision, row.instanceGuid, row.entityIndex, row.entityVersion));
    CHECK(f.scan().worldId != current.worldId); // Reloaded the same world with reused pointers.
    CHECK(!f.dispatch(f.engine.commandQueue.front()));
    f.engine.running = false;
}

void StopWithShortcutSelected() {
    Fixture f;
    f.engine.running = true;
    const auto row = f.scan();
    CHECK(row.canClose);
    CHECK(f.api.RequestTriggerShortcut(f.engine.worldRevision, row.instanceGuid, row.entityIndex, row.entityVersion,
                                       ShortcutAction::Close, row.worldId));
    const auto queued = f.engine.commandQueue.front();
    f.engine.commandQueue.clear();
    f.api.RequestStop();
    CHECK(!f.api.RequestTriggerShortcut(f.engine.worldRevision, row.instanceGuid, row.entityIndex, row.entityVersion,
                                        ShortcutAction::Close, row.worldId));
    CHECK(f.engine.commandQueue.empty());
    CHECK(!f.dispatch(queued));
    CHECK(f.triggers.empty() && f.resets.empty() && f.scan().isOpen);
    f.engine.running = false;
}

void MissingOrMovingCoordinates() {
    Fixture f;
    f.blocks[4].comps[1].put(0x1C, 1);
    f.blocks[3].comps[0].put(kOffTransformLPosition, int32_t(65536));
    CHECK(f.scan().distance == 1);
    f.blocks[3].comps[0].put(kOffTransformLPosition, int32_t(65536 * 71));
    CHECK(f.scan().distance == 71); // A stationary hero must see a change of radius.
    f.engine.RefreshShortcuts(f.world, false, 0, 0, 0);
    CHECK(!f.engine.cachedShortcuts || f.engine.cachedShortcuts->empty());
    f.blocks[3].lookup[1] = 0xFFFF;
    f.engine.RefreshShortcuts(f.world, true, 0, 0, 0);
    CHECK(!f.engine.cachedShortcuts || f.engine.cachedShortcuts->empty());
}

void StaleOrUnsafe() {
    Fixture f;
    CHECK(!f.run(ShortcutAction::Close, gate, INT32_MIN + 1));
    CHECK(!f.run(ShortcutAction::Open, 88));
    for (int badState : {-1, 2, 3, 4}) {
        f.blocks[4].comps[1].put(0x1C, badState);
        CHECK(f.scan().isDisabled && !f.scan().canOpen && !f.scan().canClose);
        CHECK(!f.run(ShortcutAction::Open));
        CHECK(!f.run(ShortcutAction::Close));
        CHECK(f.triggers.empty() && f.resets.empty());
    }
    f.blocks[4].comps[1].put(0x1C, 1);
    f.links.put(0x18, uint64_t(17));
    CHECK(!f.run(ShortcutAction::Open));
    f.links.put(0x18, uint64_t(1));
    f.blocks[4].lookup[2] = 0xFFFF;
    CHECK(!f.run(ShortcutAction::Open));
    f.blocks[4].lookup[2] = 1;
    f.blocks[2].comps[0].put(0x25, uint8_t(1));
    CHECK(!f.run(ShortcutAction::Open));
    f.blocks[2].comps[0].put(0x25, uint8_t(0));
    f.entity(2, platform, "MovingPlatformStaticInstanceData");
    CHECK(!f.run(ShortcutAction::Open));
}

void LinkedOutputs() {
    Fixture f;
    constexpr int lever = -1000360982;
    f.entity(0, lever, "LeverStaticInstanceData");
    f.objects[0].put(0x60, 1);
    f.objects[0].put(0x64, uint8_t(0));
    f.blocks[2].comps[0].put(0x20, 1);
    f.blocks[4].comps[1].put(0x1C, 1); // Platform B already open despite lever at initial position.
    CHECK(f.scan().isOpen && !f.scan().canOpen);
    CHECK(f.run(ShortcutAction::Open, lever));
    CHECK(f.triggers.empty() && f.resets.empty());
    f.entity(2, -2, "DoorStaticInstanceData");
    f.entity(3, -3, "LadderStaticInstanceData");
    f.links.put(0x18, uint64_t(4));
    f.links.put(0x24, -2);
    f.links.put(0x28, -3);
    f.links.put(0x2C, -2); // duplicate GUID
    CHECK(!f.scan().isOpen && f.scan().canClose);
    CHECK(f.run(ShortcutAction::Open, lever));
    CHECK(f.triggers == std::vector<int64_t>{-2} && f.resets.empty());
    f.blocks[2].comps[2].put(0x28, uint8_t(1));
    f.blocks[2].comps[3].put(0x29, uint8_t(1));
    f.blocks[2].comps[0].put(0x20, 0);
    f.blocks[2].comps[0].put(0x24, uint8_t(1));
    CHECK(f.run(ShortcutAction::Close, lever));
    CHECK(f.triggers == std::vector<int64_t>{platform});
    CHECK((f.resets == std::vector<int64_t>{lever, -2})); // Type 0 must be left alone.
    CHECK(!f.scan().isOpen && !f.scan().canClose);
    for (int type : {1, 2}) {
        f.objects[3].put(0x68, type);
        f.blocks[2].comps[3].put(0x29, uint8_t(1));
        CHECK(f.run(ShortcutAction::Close, lever));
        CHECK(f.triggers.empty() && f.resets == std::vector<int64_t>{-3});
    }
    f.links.put(0x18, uint64_t(1));
    f.blocks[2].comps[0].put(0x24, uint8_t(1));
    CHECK(f.run(ShortcutAction::Open, lever));
    CHECK(f.triggers == std::vector<int64_t>{lever} && f.resets == std::vector<int64_t>{lever});
}

void Standalone() {
    Fixture f;
    f.entity(0, -424225824, "LeverStaticInstanceData");
    f.entity(1, platform, "LadderStaticInstanceData");
    CHECK(f.scan().isOpen && !f.scan().canClose);
    CHECK(!f.run(ShortcutAction::Close, -424225824));
    CHECK(f.triggers.empty() && f.resets.empty());
    f.blocks[2].comps[0].put(0x20, 1);
    CHECK(f.run(ShortcutAction::Open, -424225824));
    CHECK(f.triggers.empty() && f.resets == std::vector<int64_t>{-424225824});
    f.entity(0, -5, "LadderStaticInstanceData");
    f.blocks[2].comps[0].put(0x29, uint8_t(1));
    for (int type : {0, 2, 3}) {
        f.objects[0].put(0x68, type);
        CHECK(!f.run(ShortcutAction::Close, -5));
        CHECK(f.resets.empty());
    }
    f.objects[0].put(0x68, 1);
    CHECK(f.run(ShortcutAction::Close, -5));
    CHECK(f.resets == std::vector<int64_t>{-5});
    CHECK(f.run(ShortcutAction::Close, -5) && f.resets.empty());
    f.entity(0, -5, "DoorStaticInstanceData");
    f.objects[0].put(0x128, 1);
    CHECK(f.run(ShortcutAction::Open, -5) && f.triggers == std::vector<int64_t>{-5});
    f.blocks[2].comps[0].put(0x28, uint8_t(1));
    CHECK(f.run(ShortcutAction::Open, -5) && f.triggers.empty());
    CHECK(f.run(ShortcutAction::Close, -5) && f.resets == std::vector<int64_t>{-5});
    f.entity(0, -6, "PushCogStaticInstanceData");
    f.objects[0].put(0x70, int64_t(16384)); // 1/4 rotation
    f.blocks[2].comps[0].put(0x50, int64_t(180 * 65536));
    CHECK(f.run(ShortcutAction::Close, -6) && f.resets.empty());
    int64_t target = 0;
    std::memcpy(&target, f.blocks[2].comps[0].data + 0x48, sizeof(target));
    CHECK(target == 90 * 65536);
}

void ChangedBeforeTick() {
    Fixture f;
    f.blocks[4].comps[1].put(0x1C, 1);
    // The player opens the gate after the trainer posts its request, before Update consumes it.
    f.beforeTick = [&] { f.blocks[4].comps[1].put(0x1C, 0); };
    f.run(ShortcutAction::Open);
    CHECK(f.triggers.empty() && f.scan().isOpen);
    f.blocks[4].comps[1].put(0x1C, 1);
    f.beforeTick = [&] { f.frame.put(0x220, uintptr_t(0)); };
    CHECK(!f.run(ShortcutAction::Open) && f.triggers.empty());
    f.frame.put(0x220, &f.storage);
    f.beforeTick = [&] { f.blocks[2].comps[0].put(0x25, uint8_t(1)); };
    CHECK(!f.run(ShortcutAction::Open) && f.triggers.empty());
    f.blocks[2].comps[0].put(0x25, uint8_t(0));
    f.entity(0, -77, "LeverStaticInstanceData");
    f.objects[0].put(0x64, uint8_t(0));
    f.blocks[4].comps[1].put(0x1C, 0);
    f.beforeTick = [&] { f.blocks[4].comps[1].put(0x1C, 1); };
    CHECK(!f.run(ShortcutAction::Open, -77) && f.triggers.empty());
    // The original platform still reports A but is no longer the target of this
    // lever. A native lever trigger could now close the replacement platform.
    f.blocks[4].comps[1].put(0x1C, 0);
    f.beforeTick = [&] { f.blocks[1].comps[1].put(0, int64_t(-78)); };
    CHECK(!f.run(ShortcutAction::Open, -77) && f.triggers.empty());
    f.blocks[1].comps[1].put(0, int64_t(platform));
    f.beforeTick = [&] { f.blocks[1].comps[1].put(8, 3); };
    CHECK(!f.run(ShortcutAction::Open, -77) && f.triggers.empty());
    // A newly linked normal ladder must never receive a close meant for a kickdown ladder.
    f.entity(0, -23, "LadderStaticInstanceData");
    f.entity(1, -24, "LadderStaticInstanceData");
    f.objects[0].put(0x68, 1);
    f.blocks[2].comps[0].put(0x29, uint8_t(1));
    f.beforeTick = [&] { f.blocks[1].comps[0].put(8, 2); };
    CHECK(!f.run(ShortcutAction::Close, -23) && f.resets.empty());
}

void LanRequests() {
    TrainerEngine engine;
    RemoteServer::Impl server(&engine, nullptr);
    engine.impl_->running = true;
    engine.impl_->shortcutWorldId.store(42);
    engine.impl_->snapshot.writeAllowed = engine.impl_->snapshot.realmWriteAllowed = true;
    engine.impl_->snapshot.worldRevision = engine.impl_->writableRevision = engine.impl_->realmRevision = 7;
    auto& queue = engine.impl_->commandQueue;
    auto post = [&](const char* path, const char* body) {
        queue.clear();
        HttpRequest req{};
        req.path = path;
        req.body = std::string(R"({"worldRevision":7,)") + (body + 1);
        server.HandleApiPost(INVALID_SOCKET, req); // Exercise the POST handler without opening any ports.
    };
    const char* trigger = "/api/shortcuts/trigger";
    const char* close = "/api/shortcuts/close";
    post(trigger, R"({"instanceGuid":-1567786910})");
    CHECK(queue.size() == 1 && queue.front().shortcutAction == ShortcutAction::Open);
    CHECK(queue.front().shortcutInstanceGuid == -1567786910);
    CHECK(queue.front().shortcutWorldId == 42);
    post(close, R"({"instanceGuid":7,"worldId":42})");
    CHECK(queue.size() == 1 && queue.front().shortcutWorldId == 42);
    post(close, R"({"instanceGuid":7,"worldId":40})");
    CHECK(queue.empty());
    post(trigger, R"({"instanceGuid":7,"entityIndex":3,"entityVersion":-2147483644,"action":"close"})");
    CHECK(queue.size() == 1 && queue.front().shortcutAction == ShortcutAction::Close);
    CHECK(queue.front().shortcutEntIndex == 3 && queue.front().shortcutEntVersion == -2147483644);
    post(trigger, R"({"instanceGuid":42,"action":"open"})");
    CHECK(queue.size() == 1 && queue.front().shortcutAction == ShortcutAction::Open);
    post(close, R"({"instanceGuid":42,"action":"close"})");
    CHECK(queue.size() == 1 && queue.front().shortcutAction == ShortcutAction::Close);
    post(close, R"({"instanceGuid":42})");
    CHECK(queue.size() == 1 && queue.front().shortcutAction == ShortcutAction::Close);
    post(close, R"({"instanceGuid":42,"action":"open"})");
    CHECK(queue.empty());
    for (const auto body : {R"({"instanceGuid":7,"worldId":0})", R"({"instanceGuid":7,"worldId":42,"worldId":42})",
             R"({"instanceGuid":7,"action":"toggle"})", R"({"instanceGuid":7,"action":true})",
             R"({"instanceGuid":7,"action":"close","action":"open"})", R"({"instanceGuid":7,"instanceGuid":8})",
             R"({"entityIndex":1})", R"({"instanceGuid":0})", R"({"instanceGuid":2147483648})",
             R"({"instanceGuid":7,"entityIndex":1})", R"({"instanceGuid":7,"entityIndex":1,"entityVersion":1})"}) {
        post(trigger, body);
        CHECK(queue.empty());
    }
    engine.impl_->running = false;
    Fixture f;
    f.scan();
    LiveSnapshot snap{};
    snap.shortcuts = f.engine.cachedShortcuts;
    JsonValue json;
    CHECK(ParseJson(SerializeSnapshot(snap, true), json));
    const auto* rows = json.Find("shortcuts");
    CHECK(rows && !rows->arrVal.empty());
    int64_t world = 0;
    CHECK(TryGetInt64(rows->arrVal[0], "worldId", world) && world > 0);
    bool open = true, canClose = false;
    CHECK(TryGetBool(rows->arrVal[0], "canOpen", open) && !open);
    CHECK(TryGetBool(rows->arrVal[0], "canClose", canClose) && canClose);
    bool refreshing = true;
    int64_t scanSeq = -1;
    CHECK(TryGetBool(json, "shortcutsRefreshing", refreshing) && !refreshing);
    CHECK(TryGetInt64(json, "shortcutsScanSeq", scanSeq) && scanSeq >= 0);

    JsonValue shortOnly;
    CHECK(ParseJson(SerializeShortcutsOnly(snap), shortOnly));
    const auto* shortRows = shortOnly.Find("shortcuts");
    CHECK(shortRows && shortRows->arrVal.size() == rows->arrVal.size());
    CHECK(TryGetBool(shortOnly, "shortcutsRefreshing", refreshing) && !refreshing);
}

void FinleyLiveLocations() {
    TrainerEngine trainer;
    auto& engine = *trainer.impl_;
    engine.proc.moonknightVenompoolProcessHandle_ = OpenProcess(PROCESS_VM_READ, FALSE, GetCurrentProcessId());
    CHECK(engine.proc.IsAttached());
    engine.compIds.activityAttachments = 2;
    Bytes<0x400> frame{}, data{}, realm{}, prime{}, list{}, array{};
    frame.put(kOffFrameNumber, 50);
    frame.put(kOffFrameVerified, uint8_t(1));
    frame.put(kOffFrameVerifiedData, &data);
    data.put(0x1e8, &realm);
    realm.put(0x28, &prime);
    prime.put(0x10, &list);
    list.put(0x10, &array);
    list.put(0x18, 1);
    array.put(0x18, uint64_t(1));
    array.put(0x20, int64_t(123)); // unrelated, no prison event yet

    SparseSetRaw sets[3]{};
    Bytes<0x70> entries[8]{};
    uintptr_t blocks[] = {uintptr_t(entries), uintptr_t(entries + 4)};
    auto& ss = sets[2];
    ss.componentId = 2;
    ss.componentStride = 0x70;
    ss.count = 8;
    ss.denseBlockCapacity = 4;
    ss.denseBlockArray = uintptr_t(blocks);
    ss.denseBlockArrayCount = 2;
    ActiveWorldContext world{};
    auto& ecs = world.verEcs;
    world.verifiedFrame = ecs.frame = uintptr_t(&frame);
    ecs.valid = true;
    ecs.capacity = 32;
    ecs.pSparseSets = uintptr_t(sets);
    ecs.ssLen = 3;
    auto read = [&]() {
        LiveSnapshot snap{};
        snap.inWorld = snap.heroPosValid = true;
        engine.nextFinleyReadMs = 0;
        engine.UpdateFinleyLocation(world, snap);
        return snap;
    };
    const auto* spots = GetFinleySpots();
    for (int i = 0; i < 7; ++i) {
        entries[7 - i].put(0x60, spots[i].activityGuid);
        entries[7 - i].put(0x6c, 40);
    }
    entries[0].put(0x68, 2); // a different activity type must be ignored
    entries[3].put(0x68, 1); // scheduled stop, still inactive
    auto trapped = read();
    CHECK(trapped.finley.LocationIndex() == 7 && trapped.finley.activeSpotIndex == -1);
    CHECK(trapped.finley.x == spots[7].x && !trapped.finley.trappedUnlockedBit);
    array.put(0x20, kFinleyInteractionStatesEventGuid);
    array.put(0x28, uint64_t(4096)); // key found, door not yet opened
    CHECK(read().finley.state == FinleyState::Trapped);
    array.put(0x28, uint64_t(4096 | kFinleyOpenedCellDoorMask));
    CHECK(read().finley.state == FinleyState::Absent);

    for (int i = 0; i < 7; ++i) {
        entries[7 - i].put(0x68, 2);
        auto snap = read();
        const auto& f = snap.finley;
        CHECK(f.LocationIndex() == i && f.activeActivityGuid == spots[i].activityGuid);
        CHECK(f.x == spots[i].x && f.y == spots[i].y && f.z == spots[i].z);
        CHECK(f.nearestWhisperId == spots[i].nearestWhisperId && f.distanceToHero > 0);
        for (bool full : {false, true}) {
            JsonValue json;
            CHECK(ParseJson(SerializeSnapshot(snap, full), json));
            const auto* payload = json.Find("finley");
            bool resolved = false;
            int32_t idx = -1;
            CHECK(payload && TryGetBool(*payload, "liveStateResolved", resolved) && resolved);
            CHECK(TryGetInt32(*payload, "activeSpotIndex", idx) && idx == i);
        }
        entries[7 - i].put(0x68, 0);
    }
    // Never mix readings from two worlds or aim at a stale, ambiguous stop.
    engine.TransitionTo(world, WorldAccess::Unverified);
    CHECK(!engine.nextFinleyReadMs && !engine.finleyLocation.spot);
    entries[2].put(0x68, 2);
    entries[4].put(0x68, 2);
    CHECK(read().finley.state == FinleyState::Unknown);
    entries[2].put(0x68, 0);
    frame.put(kOffFrameVerified, uint8_t(0));
    CHECK(!read().finley.liveStateResolved);
    frame.put(kOffFrameVerified, uint8_t(1));
    entries[4].put(0x68, 0);
    list.put(0x18, 3); // size greater than the underlying array
    CHECK(!read().finley.liveStateResolved);
    list.put(0x18, 1);
    ss.count = 7;
    CHECK(!read().finley.liveStateResolved);
    ss.count = 8;
    entries[7].put(0x60, spots[1].activityGuid);
    CHECK(!read().finley.liveStateResolved);
    std::puts("PASS: Finley prison, release, 7 roaming stops, missing/duplicate state, realm switch and LAN snapshots");
}

void RefreshCachingAndDemo() {
    Fixture f;
    const auto row1 = f.scan();
    CHECK(row1.isOpen);
    CHECK(!f.engine.staticObjKindCache.empty());
    const uint64_t rev1 = f.engine.shortcutsRevision;
    const uint64_t seq1 = f.engine.shortcutsScanSeq;
    CHECK(seq1 >= 1);

    // Repeating an identical periodic scan increments shortcutsScanSeq without bumping shortcutsRevision.
    f.engine.RefreshShortcuts(f.world, true, 0, 0, 0, false);
    CHECK(f.engine.shortcutsScanSeq == seq1 + 1);
    CHECK(f.engine.shortcutsRevision == rev1);

    // An explicit manual refresh always bumps both shortcutsScanSeq and shortcutsRevision.
    f.engine.RefreshShortcuts(f.world, true, 0, 0, 0, true);
    CHECK(f.engine.shortcutsScanSeq == seq1 + 2);
    CHECK(f.engine.shortcutsRevision == rev1 + 1);

    // Snapshot sequence notification for high-Hz UI and low-latency SSE.
    const uint64_t snapSeqBefore = f.api.GetSnapshotSeq();
    LiveSnapshot next{};
    next.inWorld = true;
    f.engine.CommitSnapshot(next);
    const uint64_t snapSeqAfter = f.api.GetSnapshotSeq();
    CHECK(snapSeqAfter == snapSeqBefore + 1);
    CHECK(f.api.WaitForSnapshotSeq(snapSeqBefore, 50) == snapSeqAfter);

    // Demo mode must grant solo local access so Open/Close shortcut buttons work in preview mode.
    TrainerEngine demo;
    demo.SetDemoMode(true);
    demo.impl_->running = true;
    demo.impl_->TickDemoOnce();
    const auto demoSnap = demo.GetSnapshot();
    CHECK(demoSnap.demoMode && demoSnap.inWorld && demoSnap.writeAllowed && demoSnap.realmWriteAllowed);
    CHECK(demoSnap.shortcutBridgeReady && demoSnap.shortcuts && !demoSnap.shortcuts->empty());
    const auto firstClosed = std::find_if(demoSnap.shortcuts->begin(), demoSnap.shortcuts->end(),
        [](const ShortcutSnapshot& s) { return !s.isOpen && s.canOpen && !s.isDisabled; });
    CHECK(firstClosed != demoSnap.shortcuts->end());
    CHECK(firstClosed->entityVersion < 0 && firstClosed->worldId > 0);
    CHECK(demo.RequestTriggerShortcut(demoSnap.worldRevision, firstClosed->instanceGuid,
        firstClosed->entityIndex, firstClosed->entityVersion, ShortcutAction::Open, firstClosed->worldId));
    demo.impl_->TickDemoOnce();
    const auto afterOpen = demo.GetSnapshot();
    CHECK(afterOpen.shortcutsRevision > demoSnap.shortcutsRevision);
    const auto opened = std::find_if(afterOpen.shortcuts->begin(), afterOpen.shortcuts->end(),
        [&](const ShortcutSnapshot& s) { return s.instanceGuid == firstClosed->instanceGuid; });
    CHECK(opened != afterOpen.shortcuts->end() && opened->isOpen && opened->canClose);
    demo.RequestRefreshShortcuts();
    demo.impl_->TickDemoOnce();
    const auto afterRefresh = demo.GetSnapshot();
    CHECK(!afterRefresh.shortcutsRefreshing && afterRefresh.shortcutsScanSeq > afterOpen.shortcutsScanSeq);
    demo.impl_->running = false;
}

void Catalog() {
    // Actual lever -> output pairs in the baked world. Negative GUIDs must stay
    // sign-extended all the way through the native method call.
    struct Variant { int lever, output; bool platform; };
    constexpr Variant variants[] = {
        {296468324, 1983798116, true}, {1552021497, -1702435714, true},
        {-1567786910, 1651367311, true}, {-999689919, 1590127624, true},
        {110605773, -615812765, true}, {-1762461910, 239299387, true},
        {597172309, -1151726935, true}, {320028924, 60754751, true},
        {-424225824, 2055600552, false}, {-1082057810, -1738039865, false},
        {232916542, 0, false}, {21599754, 0, false},
    };
    size_t count = 0;
    const auto* entries = GetShortcutCatalog(&count);
    CHECK(count == 235);
    CHECK(std::count_if(entries, entries + count, [](const auto& e) { return e.startsOpen; }) == 12);
    for (const auto& v : variants) {
        const auto* entry = FindShortcutByGuid(v.lever);
        CHECK(entry && entry->startsOpen);
        Fixture f;
        f.entity(0, v.lever, "LeverStaticInstanceData");
        if (v.output) {
            f.entity(1, v.output, v.platform ? "MovingPlatformStaticInstanceData" : "LadderStaticInstanceData");
            f.links.put(0x20, v.output);
        } else {
            f.links.put(0x18, uint64_t(0));
        }
        if (v.lever == 21599754) f.objects[0].put(0x65, uint8_t(1));
        const auto row = f.scan();
        CHECK(row.isOpen && !row.canOpen && row.canClose == v.platform);
        CHECK(f.run(ShortcutAction::Open, v.lever) && f.triggers.empty() && f.resets.empty());
        if (v.platform) {
            f.blocks[4].comps[1].put(0x1C, 1);
            CHECK(!f.scan().isOpen && f.scan().canOpen);
            CHECK(f.run(ShortcutAction::Open, v.lever) && f.triggers == std::vector<int64_t>{v.output});
            CHECK(f.scan().isOpen);
            PreOpenedStateMatrix(f, v.lever, v.output);
        } else {
            CHECK(!f.run(ShortcutAction::Close, v.lever) && f.triggers.empty() && f.resets.empty());
            f.blocks[2].comps[0].put(0x20, 1);
            f.blocks[2].comps[0].put(0x24, uint8_t(1));
            CHECK(f.scan().canOpen);
            CHECK(f.run(ShortcutAction::Open, v.lever) && f.triggers.empty());
            CHECK(f.resets == std::vector<int64_t>{v.lever} && f.scan().isOpen);
            CHECK(f.run(ShortcutAction::Open, v.lever) && f.triggers.empty() && f.resets.empty());
        }
    }
    std::puts("PASS: 128 gate state/action combinations with repeated requests");
    // Ordinary initial-zero drawbridge lever: the linked door determines its state.
    Fixture f;
    f.entity(0, 511435124, "LeverStaticInstanceData");
    f.entity(1, 332391321, "DoorStaticInstanceData");
    f.links.put(0x20, 332391321);
    CHECK(!f.scan().isOpen);
    f.blocks[2].comps[1].put(0x28, uint8_t(1));
    CHECK(f.scan().isOpen);
    CHECK(f.run(ShortcutAction::Open, 511435124) && f.triggers.empty());
    CHECK(f.run(ShortcutAction::Close, 511435124) && f.resets == std::vector<int64_t>{332391321});
}

void Overload() {
    Fixture f;
    // Build a minimal in-process IL2CPP assembly table containing Quantum.Frame and
    // Quantum.PureRefLinkedEntityInstanceData so ResolveShortcutTriggerTarget exercises
    // exact byval_arg.data matching (distinguishing PureRef from EntityRef, both code 0x11).
    uint32_t frameToken = 1, pureRefToken = 2, entityRefToken = 3;
    Bytes<0x130> frameCls, pureRefCls;
    frameCls.put(0x10, "Frame");
    frameCls.put(0x18, "Quantum");
    frameCls.put(0x20, &frameToken);
    frameCls.put(0x2A, uint8_t(0x12)); // IL2CPP_TYPE_CLASS
    pureRefCls.put(0x10, "PureRefLinkedEntityInstanceData");
    pureRefCls.put(0x18, "Quantum");
    pureRefCls.put(0x20, &pureRefToken);
    pureRefCls.put(0x2A, uint8_t(0x11)); // IL2CPP_TYPE_VALUETYPE

    uintptr_t typeInfoTable[2] = {uintptr_t(&frameCls), uintptr_t(&pureRefCls)};
    uintptr_t typeInfoTablePtr = uintptr_t(typeInfoTable);
    int32_t typeStart = 0;
    Bytes<0x30> img;
    img.put(0x00, "Quantum.Engine.dll");
    img.put(0x18, uint32_t(2));
    img.put(0x28, &typeStart);
    uintptr_t asmObj[1] = {uintptr_t(&img)};
    uintptr_t asmList[1] = {uintptr_t(asmObj)};

    Bytes<0x130> klass;
    Bytes<0x54> methods[3];
    Bytes<16> types[4];
    // [0]=Frame(0x12), [1]=PureRef(0x11), [2]=bool(0x02), [3]=EntityRef(0x11)
    types[0].put(0, &frameToken);     types[0].put(10, uint8_t(0x12));
    types[1].put(0, &pureRefToken);   types[1].put(10, uint8_t(0x11));
    types[2].put(10, uint8_t(0x02));
    types[3].put(0, &entityRefToken); types[3].put(10, uint8_t(0x11));
    void* params[3][3] = {{types, types + 3, types + 2},  // (Frame, EntityRef, bool) — must REJECT!
                          {types, types + 1, types + 3},  // (Frame, PureRef, EntityRef) — must REJECT!
                          {types, types + 1, types + 2}}; // (Frame, PureRef, bool) — must MATCH!
    void* ptrs[3]{};
    for (int i = 0; i < 3; ++i) {
        ptrs[i] = &methods[i];
        methods[i].put(0, &Fixture::Reset);
        methods[i].put(0x18, "UntriggerEntity");
        methods[i].put(0x30, params[i]);
        methods[i].put(0x52, uint8_t(3));
    }
    klass.put(0x98, ptrs);
    klass.put(0x120, uint16_t(3));
    auto& engine = f.engine;
    engine.il2cpp.moonknightResolverInitialized_ = true;
    uintptr_t asmBeginPtr = uintptr_t(asmList);
    uintptr_t asmEndPtr = uintptr_t(asmList + 1);
    engine.il2cpp.moonknightAssembliesBegin_ = uintptr_t(&asmBeginPtr);
    engine.il2cpp.venompoolAssembliesEnd_ = uintptr_t(&asmEndPtr);
    engine.il2cpp.venompoolTypeInfoTablePtr_ = uintptr_t(&typeInfoTablePtr);
    engine.simTargets.triggerApiClass = uintptr_t(&klass);
    engine.simTargets.shortcutReady = false;
    engine.simTargets.miUntriggerEntity = engine.simTargets.fnUntriggerEntity = 0;
    engine.ResolveShortcutTriggerTarget();
    CHECK(engine.simTargets.miUntriggerEntity == uintptr_t(&methods[2]));
}
} // namespace

int main() {
    {
        using namespace nrfw;
        CHECK(!InBlackTrench(74.f, 178.f)); // surface trapdoor
        CHECK(InBlackTrench(116.75f, -1059.89f)); // Wine Cellar
        CHECK(!InBlackTrench(116.75f, -1220.f));
        size_t count = 0;
        const auto* spots = GetFinleySpots(&count);
        CHECK(count > 6 && OnActiveMap(true, spots[6]) && !OnActiveMap(false, spots[6]));
        const auto* whispers = GetWhispers(&count);
        int trenchPins = 0;
        for (size_t i = 0; i < count; ++i) {
            const auto& w = whispers[i];
            if (!OnActiveMap(true, w)) continue;
            ++trenchPins;
            float u, v;
            ProjectActiveMap(true, w.x, w.z, u, v);
            CHECK(IsMapUvOnSurface(u, v) && !OnActiveMap(false, w));
            ProjectActiveMap(false, w.x, w.z, u, v);
            CHECK(!IsMapUvOnSurface(u, v));
        }
        CHECK(trenchPins == 4);
    }
    Catalog();
    Overload();
    CoopRiskActions();
    ShortcutFailureFeedback();
    PreOpened();
    MissingOrMovingCoordinates();
    ChangedRealm();
    StopWithShortcutSelected();
    StaleOrUnsafe();
    LinkedOutputs();
    Standalone();
    ChangedBeforeTick();
    LanRequests();
    FinleyLiveLocations();
    RefreshCachingAndDemo();
    std::puts("PASS: all 12 variants, native overloads, repair, idempotence, linked targets, races, caching, demo and LAN requests");
}
