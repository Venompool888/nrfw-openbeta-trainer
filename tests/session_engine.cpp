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
    Block inventory, wallet, equipment, shared, inventories, entries, items, stamina, focus;
    FrameFixture(bool verified) {
        frame.put(kOffFrameVerified, uint8_t(verified));
        frame.put(kOffFrameNumber, 10);
        frame.put(kOffFrameCapacity, 8);
        frame.link(kOffFrameInfo, info);
        frame.link(kOffFrameComponentMasks, masks);
        frame.link(kOffFrameSparseSets, sets);
        frame.put(kOffFrameSparseSetsLength, 10);
        frame.put(kOffFrameActivePlayers, 1);
        for (auto ref : {localHero, peerHero}) {
            info.put(ref.index * kEntityInfoStride, ref);
            masks.put(ref.index * 8, 0x3fe);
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
        component(5, inventory, 0x30);
        component(6, wallet, 0x30);
        component(7, equipment, 0x140);
        component(8, stamina, 0x80);
        component(9, focus, 0x80);
        frame.link(kOffFrameSharedPredictedData, shared);
        shared.link(0x18, inventories);
        inventories.link(0x10, entries);
        entries.put(kOffIl2CppArrLength, uint64_t{1});
        entries.link(kOffIl2CppArrData + 0x10, items);
        entries.put(kOffIl2CppArrData + 0x18, 1);
        entries.put(kOffIl2CppArrData + 0x1c, 1);
        items.put(kOffItemRef, ItemRefHandle{5, 1});
        items.put(kOffItemDataGuid, int64_t{4447920109930538643LL});
        items.put(kOffItemCount, uint16_t{2});
        equipment.put(32 + kOffEquipCompItems + 26 * 8, ItemRefHandle{5, 1});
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

    void recipeOwnership() {
        Block defaults, defaultList, starter, verifiedData, entries, peer, local, contents, known, listData, items;
        verified.frame.link(kOffFrameRuntimeConfig, defaults);
        defaults.link(kOffRuntimeCfgDefaultRecipes, defaultList);
        defaultList.link(0x10, starter);
        starter.put(kOffIl2CppArrLength, uint64_t{1});
        starter.put(kOffIl2CppArrData, kScribeRecipeGuids[0]);
        verified.frame.link(kOffFrameVerifiedData, verifiedData);
        verifiedData.link(kOffVerifiedDataCharList, entries);
        verifiedData.put(kOffVerifiedDataCharList + 8, 1);
        entries.put(kOffIl2CppArrLength, uint64_t{2});
        entries.link(kOffIl2CppArrData, peer);
        entries.link(kOffIl2CppArrData + 8, local);
        peer.put(kOffCharEntryRef, 9);
        local.put(kOffCharEntryRef, 7);
        local.link(kOffCharEntryContents, contents);
        contents.link(kOffCharContentsKnownItems, known);
        known.link(kOffKnownItemsList, listData);
        listData.link(kOffListItems, items);
        listData.put(kOffListSize, 2);
        items.put(kOffIl2CppArrLength, uint64_t{2});
        for (int i = 0; i < 2; ++i) {
            const auto off = kOffIl2CppArrData + i * kSerializedKnownItemStride;
            items.put(off, kScribeRecipeGuids[i]);
            items.put(off + 8, uint8_t{kKnownItemFlagRecipeLearned});
        }
        auto read = [&] { worker.forceRecipeRefresh = true; return tick(); };
        assert(!read().hasRecipeProgress); // peer only, no personal list yet
        verifiedData.put(kOffVerifiedDataCharList + 8, 2);
        auto ok = read();
        assert(ok.hasRecipeProgress && ok.learnedRecipeCount == 2);
        peer.put(kOffCharEntryRef, 7);
        assert(!read().hasRecipeProgress); // duplicate
        peer.put(kOffCharEntryRef, 9);
        items.put(kOffIl2CppArrLength, uint64_t{1});
        auto bad = read();
        assert(!bad.hasRecipeProgress && bad.learnedRecipeCount == 0);
        verified.frame.put(kOffFrameVerifiedData, uintptr_t{});
        verified.frame.put(kOffFrameRuntimeConfig, uintptr_t{});
    }

    // Two independent player slots and two separate frame images. P1 is
    // first in both dense controller lists. Only P2 belongs to this trainer.
    void sharedHero() {
        session.put(kOffSessionDefinitionType, 2);
        quantum.put(kOffQuantumMode, 0);
        net.link(0, view);
        refs.put(0x20, 2);
        localView.put(kOffPlayerViewPlayerRef, 2);
        worker.compIds.stamina = 8;
        worker.compIds.focus = 9;
        worker.compIds.inventory = 5;
        worker.compIds.heroInventory = 6;
        worker.compIds.equipment = 7;
        for (auto* f : {&verified, &predicted}) {
            f->frame.put(kOffFrameActivePlayers, 3);
            f->sets.put(kSparseSetStride + offsetof(SparseSetRaw, count), 2);
            f->controllers.put(32 + kOffPlayerCtrlHero, peerHero);
            f->controllers.put(32 + kOffPlayerCtrlPlayerRef, 1);
            f->controllers.put(32 + 0x258 + kOffPlayerCtrlPlayerRef, 2);
            f->controllers.put(32 + 0x258 + kOffPlayerCtrlHero, localHero);
            // Simulate a separate peer component following each owned slot.
            for (auto pair : {std::pair{3, &f->health}, {4, &f->level}, {8, &f->stamina}, {9, &f->focus}}) {
                f->sets.put(pair.first * kSparseSetStride + offsetof(SparseSetRaw, count), 2);
                pair.second->put(8, peerHero);
            }
            f->lookup.put(peerHero.index * sizeof(uint16_t), uint16_t{1});
            f->health.put(32 + kOffHealthCap, int64_t{3 * kFpOne / 4});
            f->health.put(32, int64_t{24 * kFpOne});
            f->stamina.put(32, int64_t{9 * kFpOne});
            f->focus.put(32, int64_t{6 * kFpOne});
            f->stamina.put(32 + kOffStaminaMaxAmount, int64_t{123 * kFpOne});
            f->focus.put(32 + kOffFocusMaxAmount, int64_t{90 * kFpOne});
            f->stamina.put(32 + kOffStaminaCap, int64_t{kFpOne});
            f->focus.put(32 + kOffFocusCap, int64_t{kFpOne});
            f->items.put(kOffItemHasDurability, uint8_t{1});
            f->items.put(kOffItemDurability, 11);
            f->items.put(kOffItemMaxDurability, 98);
            for (auto* res : {&f->health, &f->stamina, &f->focus})
                res->put(32 + 0x80, int64_t{37 * kFpOne});
            f->level.put(32 + 0x30 + kOffLevelValue, 19);
        }
        auto snap = tick();
        assert(snap.coopAvailable && snap.writeAllowed && snap.localPlayer == 2);
        const auto rev = snap.worldRevision;
        assert(!engine.SetFreeUpgrades(rev, true));
        assert(!engine.RequestTriggerShortcut(rev, 1, 1, -2, ShortcutKind::PushCog, false));
        TogglePatch mixed{};
        mixed.lockHp = mixed.freeUpgrades = true;
        assert(!engine.SetToggles(rev, mixed));
        assert(!tick().lockHp);
        assert(engine.SetInvincible(rev, true));
        assert(tick().pendingToggleMask == 8); // no active simulation hook
        assert(engine.SetInvincible(rev, false));
        assert(engine.SetLockHp(rev, true));
        assert(!tick().pendingToggleMask);
        for (auto* f : {&verified, &predicted}) {
            assert(f->health.number(32) == 75 * kFpOne);
            assert(f->stamina.number(32) == 9 * kFpOne && f->focus.number(32) == 6 * kFpOne);
            assert(f->health.data[32 + kOffHealthPreventDeath] == 0);
            assert(f->items.number(kOffItemDurability) == 11);
        }
        assert(engine.SetLockStamina(rev, true));
        assert(engine.SetInfiniteFocus(rev, true));
        assert(engine.SetInfiniteDurability(rev, true));
        assert(engine.RequestSetLevel(rev, 24));
        for (int i = 0; i < 5; ++i) {
            // Simulate repeated damage, costs and rollback rewriting local resources.
            for (auto* f : {&verified, &predicted}) {
                f->health.put(32, int64_t{1 + i});
                f->stamina.put(32, int64_t{0});
                f->focus.put(32, int64_t{0});
                f->items.put(kOffItemDurability, 3);
            }
            snap = tick();
            assert(snap.hp == 75 && snap.stamina == 123 && snap.focus == 90);
            for (auto* f : {&verified, &predicted}) {
                assert(f->health.number(32) == 75 * kFpOne);
                assert(f->stamina.number(32) == 123 * kFpOne);
                assert(f->focus.number(32) == 90 * kFpOne);
                assert(f->items.number(kOffItemDurability) == 98);
                assert(f->currentLevel() == 24);
                assert(f->level.number(32 + 0x30 + kOffLevelValue) == 19);
                for (auto* res : {&f->health, &f->stamina, &f->focus})
                    assert(res->number(32 + 0x80) == 37 * kFpOne);
                assert(f->items.number(kOffItemCount) == 2);
            }
        }
        assert(engine.SetLockHp(rev, false));
        predicted.health.put(32, int64_t{23 * kFpOne});
        tick();
        assert(predicted.health.number(32) == 23 * kFpOne);
        assert(engine.SetLockHp(rev, true));
        verified.controllers.put(32 + kOffPlayerCtrlHero, localHero); // two owners
        assert(!tick().inWorld);
        assert(predicted.health.number(32) == 23 * kFpOne);
        checkRejected(rev);
        verified.controllers.put(32 + kOffPlayerCtrlHero, peerHero);
        snap = tick();
        assert(snap.worldRevision != rev && !snap.lockHp && !snap.lockStamina && !snap.infiniteFocus);
        assert(!snap.infiniteDurability && !snap.freeUpgradesAvailable);
        assert(engine.RequestSetLevel(snap.worldRevision, 50));
        session.put(kOffSessionDefinitionType, 7);
        assert(!tick().writeAllowed && verified.currentLevel() == 24);
        std::puts("PASS co-op P2 F1/F2/F3/F6 repeated costs, two frames, peer isolation and stale edits");
    }

    void cooperativeControls() {
        session.put(0x2b4, 2);
        quantum.put(0x90, 0);
        net.link(0, view);
        worker.compIds.inventory = 5;
        worker.compIds.heroInventory = 6;
        worker.compIds.equipment = 7;
        verified.health.put(32 + kOffHealthAmount, int64_t{90 * kFpOne});
        auto online = tick();
        assert(online.coopAvailable && online.writeAllowed && !online.realmWriteAllowed && online.inWorld);
        assert(online.localPlayer == 1 && online.playerCount == 1);
        assert(!online.simBridgeReady && !online.shortcutBridgeReady);
        auto rev = online.worldRevision;
        CheckHttp(engine);
        assert(online.bagItems.size() == 1 && online.bagItems[0].equipped);
        verified.wallet.put(32 + kOffHeroInvGold, 447);
        verified.entries.put(kOffIl2CppArrData + 0x18, 2); // temporary count > capacity
        engine.RequestRefreshBag();
        auto trade = tick();
        assert(trade.gold == 447 && trade.bagItems.empty());
        verified.wallet.put(32 + kOffHeroInvGold, 0);
        verified.entries.put(kOffIl2CppArrData + 0x18, 1);
        worker.compIds.inventory = worker.compIds.heroInventory = worker.compIds.equipment = 0;


        assert(!engine.SetFreeUpgrades(rev, true));
        assert(!engine.RequestTriggerShortcut(rev, 1, 1, 1, ShortcutKind::PushCog, false));
        assert(worker.commandQueue.empty());
        for (auto* f : {&verified, &predicted}) f->frame.put(kOffFrameActivePlayers, 3);
        online = tick();
        assert(online.playerCount == 2 && online.coopAvailable);
        // Membership changes do not change local identity.
        assert(online.worldRevision == rev);
        quantum.put(0x90, 2); // replay even when realm type remains shared
        auto replay = tick();
        assert(!replay.coopAvailable && !replay.writeAllowed);

        for (auto* f : {&verified, &predicted}) f->frame.put(kOffFrameActivePlayers, 1);
        session.put(0x2b4, 1);
        quantum.put(0x90, 1);
        net.link(0, localClass);
        auto back = tick();
        assert(!back.coopAvailable && back.writeAllowed);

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
        recipeOwnership();
        cooperativeControls();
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
    std::make_unique<nrfw::EngineFixture>()->sharedHero();
    nrfw::EngineFixture fixture;
    fixture.run();
    std::puts("session tests passed");
}
