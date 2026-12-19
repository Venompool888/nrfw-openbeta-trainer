// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% free / not for sale. See LICENSE and NOTICE.

// In-process Quantum fixtures. No game is launched, located or modified.
#include "../src/memory_engine.cpp"
#ifdef NDEBUG
#error Session tests require assertions
#endif
#include <cassert>
#include <cstdio>

namespace nrfw {
void CheckHttp(TrainerEngine& engine);

struct Block {
    uint8_t data[0x1000]{};
    uintptr_t addr() { return reinterpret_cast<uintptr_t>(data); }
    template<class T> void put(size_t off, T value) {
        assert(off + sizeof(value) <= sizeof(data));
        std::memcpy(data + off, &value, sizeof(value));
    }
    void link(size_t off, Block& target) { put(off, target.addr()); }
    int number(size_t off) {
        int value;
        std::memcpy(&value, data + off, sizeof(value));
        return value;
    }
};

constexpr EntityRef localHero{2, -2147483647};
constexpr EntityRef peerHero{3, -2147483647};

struct FrameFixture {
    Block frame, info, masks, sets, lookup, blocks, controllers, hero, health, level;
    FrameFixture(bool verified) {
        frame.put(kOffFrameVerified, uint8_t(verified));
        frame.put(kOffFrameNumber, 10);
        frame.put(kOffFrameCapacity, 8);
        frame.link(kOffFrameInfo, info);
        frame.link(kOffFrameComponentMasks, masks);
        frame.link(kOffFrameSparseSets, sets);
        frame.put(kOffFrameSparseSetsLength, 5);
        frame.put(kOffFrameActivePlayers, 1);
        for (auto ref : {localHero, peerHero}) {
            info.put(ref.index * kEntityInfoStride, ref);
            masks.put(ref.index * 8, 0x1e);
        }
        auto component = [&](int id, Block& storage, int stride) {
            SparseSetRaw ss{};
            ss.componentId = id;
            ss.componentStride = stride;
            ss.count = 1;
            ss.denseBlockCapacity = 4;
            ss.denseBlockOffset = 32;
            ss.denseBlockArrayCount = 1;
            ss.lookupPtr = lookup.addr();
            blocks.link(id * 8, storage);
            ss.denseBlockArray = blocks.addr() + id * 8;
            sets.put(id * kSparseSetStride, ss);
            storage.put(0, localHero);
        };
        component(1, controllers, 0x258);
        component(2, hero, 0xd00);
        component(3, health, 0x80);
        component(4, level, 0x30);
        controllers.put(0, EntityRef{1, -2147483647});
        controllers.put(32 + kOffPlayerCtrlHero, localHero);
        controllers.put(32 + kOffPlayerCtrlPlayerRef, 1);
        hero.put(32 + kOffHeroCharacterRef, 7);
        health.put(32 + kOffHealthMaxAmount, int64_t(100 * kFpOne));
        level.put(32 + kOffLevelValue, 11);
    }
    int currentLevel() { return level.number(32 + kOffLevelValue); }
};

struct EngineFixture {
    TrainerEngine engine;
    TrainerEngine::Impl& worker = *engine.impl_;
    Block klass, statics, view, handler, session, game, frames, players, localView;
    Block quantum, net, localClass, map, list, refs;
    FrameFixture verified{true}, predicted{false};
    EngineFixture() {
        worker.proc.pid_ = GetCurrentProcessId();
        assert(DuplicateHandle(GetCurrentProcess(), GetCurrentProcess(), GetCurrentProcess(),
            &worker.proc.moonknightVenompoolProcessHandle_, 0, FALSE, DUPLICATE_SAME_ACCESS));
        assert(worker.proc.IsProcessAlive());
        worker.gameAssembly.base = 1;
        worker.running = true;
        worker.runtimeResolved = true;
        worker.compIds.playerController = 1;
        worker.compIds.hero = 2;
        worker.compIds.health = 3;
        worker.compIds.level = 4;
        worker.viewFrameClass = klass.addr();
        worker.localNetworkClass = localClass.addr();
        klass.link(0xb8, statics);
        statics.link(0x20, view);
        view.link(0x1b0, handler);
        view.link(0x70, players);
        handler.link(0x28, session);
        session.put(0x14, 4);
        session.put(0x400, uint8_t(1));
        session.put(0x2b4, 1);
        session.link(0x448, game);
        session.link(0x450, quantum);
        quantum.put(0x90, 1);
        quantum.link(0x108, game);
        quantum.link(0x48, net);
        net.link(0, localClass);
        net.link(0x18, quantum);
        quantum.link(0x10, map);
        map.link(0x10, list);
        list.link(0x10, refs);
        list.put(0x18, 1);
        refs.put(0x18, 4);
        refs.put(0x20, 1);
        players.link(0x18, game);
        game.link(0x10, frames);
        frames.link(0x10, verified.frame);
        frames.link(0x18, predicted.frame);
    }
    LiveSnapshot tick() {
        worker.lastSimBridgeAttemptMs = GetTickCount64();
        worker.TickOnce();
        return engine.GetSnapshot();
    }
    void checkRejected(uint64_t rev) {
        assert(!engine.SetLockHp(rev, true));
        assert(!engine.SetLockStamina(rev, true));
        assert(!engine.SetInfiniteFocus(rev, true));
        assert(!engine.SetInvincible(rev, true));
        assert(!engine.SetInvisible(rev, true));
        assert(!engine.SetInfiniteDurability(rev, true));
        assert(!engine.RequestSetLevel(rev, 50));
        assert(!engine.RequestSetCerimCoreCurrency(rev, 12));
        assert(!engine.RequestAddCerimCoreCurrency(rev, 1));
        assert(!engine.RequestSetClassInsight(rev, 1, 12));
        assert(!engine.RequestAddClassInsight(rev, 1, 1));
        assert(!engine.RequestAddAllClassesInsight(rev, 10000));
        assert(!engine.RequestUnlockAllClasses(rev));
        assert(!engine.RequestSetGold(rev, 100));
        assert(!engine.RequestAddGold(rev, 10));
        assert(!engine.RequestSetCrucibleCurrency(rev, 100));
        GiveItemRequest give{};
        give.itemGuid = 1;
        assert(!engine.RequestGiveItem(rev, give));
        TransformItemRequest transform{};
        transform.itemRef = {1, 1};
        transform.targetGuid = 1;
        assert(!engine.RequestTransformBagItem(rev, transform));
        EditItemStatsRequest stats{};
        stats.itemRef = {1, 1};
        assert(!engine.RequestEditBagItemStats(rev, stats));
        EditItemAffixesRequest affixes{};
        affixes.itemRef = {1, 1};
        assert(!engine.RequestSetBagItemAffixes(rev, affixes));
        assert(!engine.RequestUnlockAllScribeRecipes(rev));
        assert(!engine.RequestTriggerShortcut(rev, 1, 1, 1, ShortcutKind::PushCog, false));
        assert(!engine.RequestTriggerShortcut(rev, 1, 1, 1, ShortcutKind::Unknown, true));
        assert(!worker.unlockRecipesInFlight && worker.commandQueue.empty());
        assert(!engine.GetSnapshot().lastActionSuccess);
    }

    void checkReadOnly() {
        auto snap = tick();
        assert(snap.inWorld && !snap.writeAllowed && snap.level == 11 && snap.maxHp == 100);
        assert(!snap.simBridgeReady && !snap.shortcutBridgeReady);
        checkRejected(snap.worldRevision);
        engine.RequestRefreshBag();
        engine.RequestRefreshShortcuts();
        snap = tick();
        assert(!snap.lockHp && !snap.lockStamina && !snap.infiniteFocus && !snap.invincible);
        assert(!snap.invisible && !snap.infiniteDurability && !snap.unlockRecipesInFlight);
    }

    void run() {
        checkRejected(0);
        auto solo = tick();
        assert(solo.inWorld && solo.writeAllowed);
        refs.put(0x20, 2); // Only controller left is somebody else.
        assert(!tick().inWorld);
        for (auto* f : {&verified, &predicted}) f->frame.put(kOffFrameActivePlayers, 3);
        assert(!tick().inWorld); // A non-empty mask cannot prove ownership.
        // A local player in the second slot still owns their character.
        for (auto* f : {&verified, &predicted}) f->controllers.put(32 + kOffPlayerCtrlPlayerRef, 2);
        checkReadOnly();
        assert(worker.activeWorld.playerRef == 2 && worker.activeWorld.hero == localHero);
        for (auto* f : {&verified, &predicted}) f->controllers.put(32 + kOffPlayerCtrlPlayerRef, 1);
        refs.put(0x20, 1);
        checkReadOnly();
        // Place a peer first in the dense set. The local hero must still win.
        for (auto* f : {&verified, &predicted}) {
            f->sets.put(kSparseSetStride + offsetof(SparseSetRaw, count), 2);
            f->controllers.put(32 + kOffPlayerCtrlPlayerRef, 2);
            f->controllers.put(32 + kOffPlayerCtrlHero, peerHero);
            f->controllers.put(32 + 0x258 + kOffPlayerCtrlPlayerRef, 1);
            f->controllers.put(32 + 0x258 + kOffPlayerCtrlHero, localHero);
        }
        checkReadOnly();
        assert(worker.activeWorld.hero == localHero);
        verified.controllers.put(32 + kOffPlayerCtrlPlayerRef, 1);
        assert(!tick().inWorld); // ambiguous matches
        for (auto* f : {&verified, &predicted}) {
            f->sets.put(kSparseSetStride + offsetof(SparseSetRaw, count), 1);
            f->controllers.put(32 + kOffPlayerCtrlPlayerRef, 1);
            f->controllers.put(32 + kOffPlayerCtrlHero, localHero);
            f->frame.put(kOffFrameActivePlayers, 1);
        }

        players.link(0x48, localView);
        localView.put(0x20, 1);
        localView.put(0x18, peerHero);
        assert(!tick().inWorld);
        localView.put(0x18, localHero);
        assert(tick().writeAllowed);
        predicted.hero.put(32 + kOffHeroCharacterRef, 8);
        assert(!tick().inWorld);
        predicted.hero.put(32 + kOffHeroCharacterRef, 7);
        list.put(0x18, 0);
        assert(!tick().inWorld);
        list.put(0x18, 1);
        players.link(0x18, handler);
        assert(!tick().inWorld);
        players.link(0x18, game);
        // Each signal alone must veto edits, including a one-person shared realm.
        for (int mode : {0, 2, 3, -1, 42}) {
            quantum.put(0x90, mode);
            checkReadOnly();
        }
        quantum.put(0x90, 1);
        for (int type : {0, 2, 4, 7, 42}) {
            session.put(0x2b4, type);
            checkReadOnly();
        }
        session.put(0x2b4, 1);
        session.link(0x3d0, handler);
        checkReadOnly();
        session.put(0x3d0, uintptr_t{});
        net.link(0, view);
        checkReadOnly();
        net.link(0, localClass);
        net.link(0x18, handler);
        checkReadOnly();
        net.link(0x18, quantum);
        predicted.frame.put(kOffFrameActivePlayers, 3);
        checkReadOnly();
        predicted.frame.put(kOffFrameActivePlayers, 1);
        solo = tick();
        auto rev = solo.worldRevision;
        assert(solo.writeAllowed && engine.SetLockHp(rev, true));
        assert(tick().lockHp && verified.health.number(32 + kOffHealthAmount) == 100 * kFpOne);
        // v5 owns the flag directly. v6 delegates flag ownership to the simulation.
        if (kSimBridgeVersion == 5) assert(verified.health.data[32 + kOffHealthInfiniteEnabled] == 1);
        const auto previousFlag = verified.health.data[32 + kOffHealthInfiniteEnabled];
        assert(engine.RequestSetLevel(rev, 42));
        assert(engine.RequestUnlockAllScribeRecipes(rev));
        assert(!engine.RequestUnlockAllScribeRecipes(rev));
        worker.cachedGold = 42;
        worker.cachedCrucible = 123;
        worker.cachedHasRecipeProgress = true;
        worker.cachedLearnedRecipes = 888;
        worker.lastRecipeReadMs = GetTickCount64();

        // Exercise bridge cancellation/teardown using inert, non-executable test data.
        uint8_t mailbox[kSimBridgeAllocSz]{};
        SimBridgeMailbox initial{};
        initial.magic = kSimBridgeMagic;
        initial.stubVersion = kSimBridgeVersion;
        std::memcpy(mailbox + kSimBridgePageSz, &initial, sizeof(initial));
        uintptr_t slot = reinterpret_cast<uintptr_t>(mailbox);
        worker.simRemoteBase = slot;
        worker.simTargets.vtableSlotAddr = reinterpret_cast<uintptr_t>(&slot);
        worker.simTargets.origUpdate = localClass.addr();
        worker.simBridgeInstalled = true;
        quantum.put(0x90, 0);
        auto online = tick();
        assert(slot == localClass.addr() && mailbox[kSimBridgePageSz + offsetof(SimBridgeMailbox, cancelled)] == 1);
        assert(!online.writeAllowed && online.inWorld && !online.unlockRecipesInFlight && !online.lockHp);
        assert(online.worldRevision != rev && online.bagRevision > solo.bagRevision);
        assert(online.shortcutsRevision > solo.shortcutsRevision && !online.hasRecipeProgress);
        assert(online.gold == 0 && online.crucibleCurrency == 0 && online.learnedRecipeCount == 0);
        assert(worker.commandQueue.empty() && verified.currentLevel() == 11 && predicted.currentLevel() == 11);
        CheckHttp(engine);
        worker.RestoreAllToggledFlags();
        assert(verified.health.data[32 + kOffHealthInfiniteEnabled] == previousFlag); // no online cleanup writes
        quantum.put(0x90, 1);
        auto returned = tick();
        assert(returned.writeAllowed && !returned.lockHp);
        assert(verified.health.data[32 + kOffHealthInfiniteEnabled] == 0);
        checkRejected(rev);
        rev = returned.worldRevision;
        CheckHttp(engine);
        assert(tick().level == 12 && predicted.currentLevel() == 12);
        assert(engine.RequestSetLevel(rev, 42));
        session.put(0x18, 1); // new handle, identical addresses and entity indices
        auto other = tick();
        assert(other.writeAllowed && other.worldRevision != rev && other.level == 12);
        checkRejected(rev);
        assert(engine.RequestSetLevel(other.worldRevision, 42));
        for (auto* f : {&verified, &predicted}) f->hero.put(32 + kOffHeroCharacterRef, 9);
        assert(tick().level == 12);
        assert(engine.RequestSetLevel(engine.GetSnapshot().worldRevision, 42));
        session.put(0x14, 5);
        assert(!tick().inWorld);
        session.put(0x14, 4);
        assert(tick().level == 12 && worker.commandQueue.empty());
        // Lost world between tick and dispatch: destroy the whole pending batch.
        assert(engine.RequestSetLevel(engine.GetSnapshot().worldRevision, 42));
        ActiveWorldContext w{};
        quantum.put(0x90, 0);
        assert(!worker.ExecutePendingCommands(w));
        assert(verified.currentLevel() == 12 && predicted.currentLevel() == 12);
    }
};
}

int main() {
    nrfw::EngineFixture fixture;
    fixture.run();
    std::puts("session tests passed");
}
