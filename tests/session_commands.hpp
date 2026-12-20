// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% free / not for sale. See LICENSE and NOTICE.
#pragma once
#include <thread>

namespace nrfw {

// The engine uses its ordinary request queue, validation and acknowledgement
// logic. An in-process test peer reads a data buffer and supplies scripted
// results. No game binaries, executable pages, game APIs or network are used.
struct SessionReplies {
    EngineFixture& fixture;
    Block assetClass, statics, slot;
    std::array<uint8_t, kSimBridgeAllocSz> buffer{};
    uintptr_t fixtureSlot = reinterpret_cast<uintptr_t>(buffer.data());
    uintptr_t mailbox = reinterpret_cast<uintptr_t>(buffer.data()) + kSimBridgePageSz;

    explicit SessionReplies(EngineFixture& f) : fixture(f) {
        auto& worker = f.worker;
        SimBridgeMailbox idle{};
        idle.magic = kSimBridgeMagic;
        idle.stubVersion = kSimBridgeVersion;
        idle.layoutTag = kSimBridgeLayout;
        idle.origUpdate = worker.simTargets.origUpdate = slot.addr();
        worker.simTargets.vtableSlotAddr = uintptr_t(&fixtureSlot);
        assert(worker.proc.Write(mailbox, idle));
        assetClass.link(0xb8, statics);
        statics.link(0, slot);
        slot.link(0, assetClass);
        worker.simTargets.targetsResolved = true;
        worker.simTargets.assetOptClass = assetClass.addr();
        worker.simTargets.fnMarkItemKnown = slot.addr();
        worker.simBridgeInstalled = true;
        worker.simRemoteBase = reinterpret_cast<uintptr_t>(buffer.data());
    }
    ~SessionReplies() {
        fixture.worker.simBridgeInstalled = false;
        fixture.worker.simRemoteBase = 0;
        fixture.worker.simTargets = {};
    }

    template<class Reply>
    LiveSnapshot run(int expected, Reply reply) {
        auto& proc = fixture.worker.proc;
        std::atomic<bool> done{false};
        int calls = 0;
        std::thread simulator([&] {
            while (!done.load()) {
                SimBridgeMailbox req{};
                assert(proc.Read(mailbox, req));
                if (req.pendingSeq == req.handledSeq || req.cancelled) {
                    Sleep(1);
                    continue;
                }
                EntityRef target{};
                std::memcpy(&target, &req.heroEntity, sizeof(target));
                assert(target == localHero && target != peerHero && calls < expected);
                SimBridgeMailbox out{};
                out.resultCode = kSimResOk;
                reply(req, out, calls++);
                assert(proc.WriteBytes(mailbox + offsetof(SimBridgeMailbox, resultCode), &out.resultCode,
                    offsetof(SimBridgeMailbox, heroItemDataClass) - offsetof(SimBridgeMailbox, resultCode)));
                assert(proc.Write(mailbox + offsetof(SimBridgeMailbox, recipeProcessedCount), out.recipeProcessedCount));
                assert(proc.Write(mailbox + offsetof(SimBridgeMailbox, recipeLearnedCount), out.recipeLearnedCount));
                assert(proc.Write(mailbox + offsetof(SimBridgeMailbox, handledSeq), req.pendingSeq));
            }
        });
        const auto snapshot = fixture.tick();
        done.store(true);
        simulator.join();
        assert(calls == expected);
        return snapshot;
    }
};

void EngineFixture::commandCancellation(uint64_t rev) {
    // A delayed acknowledgement from an obsolete session must not cause
    // a fallback credit or allow the rest of the old queue to execute.
    SessionReplies replies(*this);
    auto& proc = worker.proc;
    const auto balance = verified.wallet.number(32 + kOffHeroInvGold);
    const auto level = verified.currentLevel();
    assert(engine.RequestAddGold(rev, 11));
    assert(engine.RequestSetLevel(rev, 42));
    auto disconnected = replies.run(1, [&](const auto& req, auto& out, int) {
        assert(req.op == kSimOpGold && req.goldDelta == 11);
        assert(proc.Write(session.addr() + kOffSessionDefinitionType, 7)); // reconnecting
        const auto start = GetTickCount64();
        uint32_t cancelled = 0;
        while (GetTickCount64() - start < 600) {
            assert(proc.Read(replies.mailbox + offsetof(SimBridgeMailbox, cancelled), cancelled));
            if (cancelled) break;
            Sleep(2);
        }
        assert(cancelled);
        out.goldResult = 1;
    });
    assert(!disconnected.writeAllowed && !disconnected.lastActionSuccess);
    assert(verified.wallet.number(32 + kOffHeroInvGold) == balance && predicted.wallet.number(32 + kOffHeroInvGold) == balance);
    assert(verified.currentLevel() == level && predicted.currentLevel() == level);
    assert(worker.commandQueue.empty());
    session.put(kOffSessionDefinitionType, 2);
    auto back = tick();
    assert(back.writeAllowed && back.worldRevision != rev && !engine.RequestAddGold(rev, 11));
    assert(back.gold == balance && back.level == level);
    std::puts("PASS co-op reconnect cancels an in-flight acknowledgement, no fallback credit or stale batch replay");
}

void EngineFixture::personalCommands(uint64_t rev) {
    SessionReplies replies(*this);
    constexpr size_t balance = 32 + kOffHeroInvGold;
    constexpr int64_t guid = 4447920109930538643LL;
    auto& proc = worker.proc;
    const auto walletBefore = verified.wallet;
    const auto walletBeforePred = predicted.wallet;
    auto wallet = [&](int delta, bool accepted, bool commit, bool success) {
        int origin = verified.wallet.number(balance);
        auto s = replies.run(1, [&](const auto& req, auto& out, int) {
            assert(req.op == kSimOpGold && req.goldDelta == delta);
            out.goldResult = accepted ? 1 : 0;
            if (commit) {
                for (auto* f : {&verified, &predicted})
                    assert(proc.Write(f->wallet.addr() + balance, origin + delta));
            }
        });
        assert(s.lastActionSuccess == success && s.gold == origin + (commit ? delta : 0));
        for (auto* f : {&verified, &predicted})
            assert(f->wallet.number(balance + 0x30) == 819);
    };

    assert(engine.RequestSetGold(rev, 1060));
    wallet(1060 - verified.wallet.number(balance), true, true, true);
    assert(engine.RequestAddGold(rev, 12));
    wallet(12, false, false, false);
    assert(engine.RequestAddGold(rev, 15));
    wallet(15, true, false, false);
    GiveItemRequest copper{};
    copper.itemGuid = kHeroGoldDataGuid;
    copper.count = 333;
    assert(engine.RequestGiveItem(rev, copper));
    wallet(333, true, true, true);
    assert(engine.RequestSetGold(rev, 0));
    wallet(-1393, true, true, true);
    // Hold a native response open until the continuously requested
    // resources have survived repeated costs, without a second worker tick.
    const auto oldHp = verified.health, oldSp = verified.stamina, oldFp = verified.focus;
    TogglePatch resources{};
    resources.lockHp = resources.lockStamina = resources.infiniteFocus = true;
    assert(engine.SetToggles(rev, resources));
    assert(engine.RequestAddGold(rev, 7));
    auto delayed = replies.run(1, [&](const auto& req, auto& out, int) {
        assert(req.op == kSimOpGold && req.goldDelta == 7);
        for (int round = 0; round < 3; ++round) {
            for (auto* f : {&verified, &predicted}) {
                for (auto* res : {&f->health, &f->stamina, &f->focus})
                    assert(proc.Write(res->addr() + 32, int64_t{3 * kFpOne}));
            }
            const auto start = GetTickCount64();
            auto restored = [&] {
                for (auto* f : {&verified, &predicted}) {
                    for (auto [res, amount] : {std::pair{&f->health, 75}, {&f->stamina, 123}, {&f->focus, 90}}) {
                        int64_t actual = 0;
                        assert(proc.Read(res->addr() + 32, actual));
                        if (actual != amount * kFpOne) return false;
                    }
                }
                return true;
            };
            while (!restored() && GetTickCount64() - start < 350) Sleep(2);
            assert(restored());
        }
        out.goldResult = 1;
        for (auto* f : {&verified, &predicted})
            assert(proc.Write(f->wallet.addr() + balance, int32_t{7}));
    });
    assert(delayed.lastActionSuccess && !delayed.pendingToggleMask && delayed.gold == 7);
    resources.lockHp = resources.lockStamina = resources.infiniteFocus = false;
    assert(engine.SetToggles(rev, resources));
    for (auto* f : {&verified, &predicted}) {
        f->health = oldHp;
        f->stamina = oldSp;
        f->focus = oldFp;
    }
    std::puts("PASS F1/F2/F3 continuous replenishment while personal command acknowledgement is delayed");
    verified.wallet = walletBefore;
    predicted.wallet = walletBeforePred;

    GiveItemRequest give{};
    give.itemGuid = guid;
    give.count = 6;
    auto grant = [&](int moved, int delta, bool ground, bool success) {
        assert(engine.RequestGiveItem(rev, give));
        const auto start = verified.items.number(kOffItemCount);
        const auto s = replies.run(1, [&](const auto& req, auto& out, int) {
            assert(req.op == kSimOpGiveItem && req.itemGuid == guid && req.count == 6);
            assert(req.fallback == kFallbackAllOrNothing && req.flags == kTransferFlagsSkipDistributedLoot);
            out.transferMoved = moved;
            out.transferStatus = moved == 6 ? 2 : moved ? 1 : 0;
            out.lastBagIndex = ground ? 73 : 0;
            for (auto* f : {&verified, &predicted})
                assert(proc.Write(f->items.addr() + kOffItemCount, uint16_t(start + delta)));
        });
        assert(s.lastActionSuccess == success);
        assert(s.bagItems.size() == 1 && s.bagItems[0].count == start + delta);
        assert(worker.commandQueue.empty());
    };
    grant(6, 6, false, true);
    grant(0, 0, false, false); // full
    grant(2, 2, false, false); // partial, no automatic retry
    grant(6, 0, false, false); // acknowledgement with no local increase
    grant(6, 6, true, false);  // unexpected ground bag in the reply
    for (auto* f : {&verified, &predicted}) f->items.put(kOffItemCount, uint16_t{2});
    std::puts("PASS co-op P2 native request simulation: money, copper, inventory deltas, full/partial/missing transfers");

    RecipeFixture recipes(verified);
    auto request = [&] {
        assert(engine.RequestUnlockAllScribeRecipes(rev));
        assert(!engine.RequestUnlockAllScribeRecipes(rev)); // one in flight
    };
    request();
    auto missing = replies.run(0, [](const auto&, auto&, int) { assert(false); });
    assert(!missing.lastActionSuccess && !missing.hasRecipeProgress); // only the peer is loaded

    recipes.verifiedData.put(kOffVerifiedDataCharList + 8, 2);
    const auto originalPeer = recipes.peer;
    std::vector<uint8_t> learned(kOffIl2CppArrData + kScribeRecipeCount * kSerializedKnownItemStride);
    const auto array = reinterpret_cast<uintptr_t>(learned.data());
    assert(proc.Write(array + kOffIl2CppArrLength, uint64_t{kScribeRecipeCount}));
    recipes.listData.put(kOffListItems, array);
    recipes.listData.put(kOffListSize, 0);
    constexpr auto batches = (kScribeRecipeCount + kSimBridgeMaxRecipeBatch - 1) / kSimBridgeMaxRecipeBatch;
    enum class Response { Short, Invalid, LostEntry, NoUpdate, Complete };
    auto unlock = [&](Response mode) {
        request();
        const auto s = replies.run(mode == Response::Complete || mode == Response::NoUpdate ? batches : 1,
            [&](const auto& req, auto& out, int step) {
                const auto offset = step * kSimBridgeMaxRecipeBatch;
                const auto n = std::min(kScribeRecipeCount - offset, kSimBridgeMaxRecipeBatch);
                assert(req.op == kSimOpLearnRecipe && req.recipeFlags == kKnownItemFlagRecipeLearned);
                assert(req.count == int(n));
                for (size_t i = 0; i < n; ++i) {
                    assert(req.recipeGuids[i] == kScribeRecipeGuids[offset + i]);
                    if (mode != Response::Complete) continue;
                    const auto addr = array + kOffIl2CppArrData + (offset + i) * kSerializedKnownItemStride;
                    assert(proc.Write(addr, req.recipeGuids[i]));
                    assert(proc.Write(addr + 8, uint8_t{kKnownItemFlagRecipeLearned}));
                }
                out.recipeProcessedCount = n - (mode == Response::Short ? 1 : 0);
                out.recipeLearnedCount = out.recipeProcessedCount + (mode == Response::Invalid ? 1 : 0);
                if (mode == Response::Complete)
                    assert(proc.Write(recipes.listData.addr() + kOffListSize, int32_t(offset + n)));
                if (mode == Response::LostEntry)
                    assert(proc.Write(recipes.local.addr() + kOffCharEntryRef, 17));
            });
        assert(!worker.unlockRecipesInFlight && worker.commandQueue.empty());
        assert(s.lastActionSuccess == (mode == Response::Complete));
        assert(std::memcmp(&recipes.peer, &originalPeer, sizeof(Block)) == 0);
        return s;
    };
    unlock(Response::Short);
    unlock(Response::Invalid);
    assert(!unlock(Response::LostEntry).hasRecipeProgress);
    recipes.local.put(kOffCharEntryRef, 7);
    assert(unlock(Response::NoUpdate).learnedRecipeCount == 1); // only the starter recipe
    auto updated = unlock(Response::Complete);
    assert(updated.hasRecipeProgress && updated.learnedRecipeCount == kScribeRecipeCount);
    request();
    assert(replies.run(0, [](const auto&, auto&, int) { assert(false); }).lastActionSuccess);
    worker.forceRecipeRefresh = true;
    std::printf("PASS co-op P2 %zu recipe IDs, %zu batches, short/invalid replies, lost owner, missing progress and repeat\n",
                kScribeRecipeCount, batches);
}
} // namespace nrfw
