// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% free / not for sale. See LICENSE and NOTICE.

// In-process Quantum fixtures. No game is launched, located or modified.
#include "../src/memory_engine.cpp"
#include "../src/coop_trace.hpp"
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

// Fixed enchantments and gold rarity are independent in the 37081 catalog.
constexpr int64_t fixedRings[] = {
    3169469747012599685LL, // Common Ring
    1422090269706676108LL, // Silver Ring
    806096773973871765LL,  // Thistle Ring
    4058128398977305389LL, // Scarlet Ring
};

struct FrameFixture {
    Block frame, info, masks, sets, lookup, blocks, controllers, hero, health, level;
    Block inventory, wallet, equipment, shared, inventories, entries, items, stamina, focus, classes, attribute, stats;
    FrameFixture(bool verified) {
        frame.put(kOffFrameVerified, uint8_t(verified));
        frame.put(kOffFrameNumber, 10);
        frame.put(kOffFrameCapacity, 8);
        frame.link(kOffFrameInfo, info);
        frame.link(kOffFrameComponentMasks, masks);
        frame.link(kOffFrameSparseSets, sets);
        frame.put(kOffFrameSparseSetsLength, 13);
        frame.put(kOffFrameActivePlayers, 1);
        for (auto ref : {localHero, peerHero}) {
            info.put(ref.index * kEntityInfoStride, ref);
            masks.put(ref.index * 8, 0x1ffe);
        }
        auto component = [&](int id, Block& storage, int stride) {
            SparseSetRaw ss{};
            ss.componentId = id;
            ss.componentStride = stride;
            ss.count = 1;
            ss.denseBlockCapacity = 4;
            ss.denseBlockOffset = 32;
            ss.denseBlockSize = ss.denseBlockOffset + ss.denseBlockCapacity * stride;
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
        component(10, classes, kClassComponentSize);
        component(11, attribute, 0x80);
        component(12, stats, 0x500);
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

struct RecipeFixture {
    FrameFixture& verified;
    Block defaults, defaultList, starter, verifiedData, entries, peer, local, contents, known, listData, items;
    explicit RecipeFixture(FrameFixture& frame) : verified(frame) {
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
    }
    ~RecipeFixture() {
        verified.frame.put(kOffFrameVerifiedData, uintptr_t{});
        verified.frame.put(kOffFrameRuntimeConfig, uintptr_t{});
    }
};

struct EngineFixture {
    TrainerEngine engine;
    TrainerEngine::Impl& worker = *engine.impl_;
    const InventoryLayout& itemLayout = worker.itemLayout;
    Block klass, statics, view, handler, session, game, frames, players, localView;
    Block quantum, net, localClass, map, list, refs;
    FrameFixture verified{true}, predicted{false};
    ~EngineFixture() {
        engine.Stop();
        DestroyWindow(window);
    }
    HWND window = CreateWindowW(L"STATIC", L"Session test", WS_POPUP,
        0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    explicit EngineFixture(const upgrade_costs::Profile& build = upgrade_costs::kBuild36880) {
        assert(window);
        worker.ownerWindow = uintptr_t(window);
        worker.proc.pid_ = GetCurrentProcessId();
        assert(DuplicateHandle(GetCurrentProcess(), GetCurrentProcess(), GetCurrentProcess(),
            &worker.proc.moonknightVenompoolProcessHandle_, 0, FALSE, DUPLICATE_SAME_ACCESS));
        assert(worker.proc.IsProcessAlive());
        worker.gameAssembly.base = 1;
        worker.ConfigureInventoryLayout(&build, 0);
        if (&build == &upgrade_costs::kBuild37072 || &build == &upgrade_costs::kBuild37081) {
            for (auto* f : {&verified, &predicted}) {
                f->sets.put(12 * kSparseSetStride + offsetof(SparseSetRaw, componentStride), 0x518);
                f->sets.put(12 * kSparseSetStride + offsetof(SparseSetRaw, denseBlockSize), 32 + 4 * 0x518);
            }
        }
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
        assert(!engine.RequestTriggerShortcut(rev, 1, 1, 1, ShortcutAction::Open));
        assert(!engine.RequestTriggerShortcut(rev, 1, 1, 1, ShortcutAction::Close));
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
        RecipeFixture data(verified);
        auto read = [&] { worker.forceRecipeRefresh = true; return tick(); };
        assert(!read().hasRecipeProgress); // peer only, no personal list yet
        data.verifiedData.put(kOffVerifiedDataCharList + 8, 2);
        auto ok = read();
        assert(ok.hasRecipeProgress && ok.learnedRecipeCount == 2);
        data.peer.put(kOffCharEntryRef, 7);
        assert(!read().hasRecipeProgress); // duplicate
        data.peer.put(kOffCharEntryRef, 9);
        data.items.put(kOffIl2CppArrLength, uint64_t{1});
        auto bad = read();
        assert(!bad.hasRecipeProgress && bad.learnedRecipeCount == 0);
    }

    void soloExpandedInventory() {
        // Independent fixture offsets from the 37072 and 37081 metadata. The old
        // durability fields now fall inside the expanded stats payload.
        assert(itemLayout.stride == 504 && worker.offStatsUpdateRequestedDyn == 0x514);
        worker.compIds.inventory = 5;
        worker.compIds.heroInventory = 6;
        worker.compIds.equipment = 7;
        worker.compIds.stats = 12;
        for (auto* f : {&verified, &predicted}) {
            f->entries.put(kOffIl2CppArrData + 0x18, 2);
            f->entries.put(kOffIl2CppArrData + 0x1c, 2);
            f->items.put(0x108, uint8_t{1});
            f->items.put(0x10c, 7);
            f->items.put(0x110, 500);
            f->items.put(0x148, uint8_t{1});
            f->items.put(0x14c, 11);
            f->items.put(0x150, 98);
            f->items.put(0x1e0, uint8_t{1});
            f->items.put(0x1e4, uint32_t{0xA5A5A5A5}); // nullable padding
            f->items.put(0x1e8, localHero);
            f->items.put(0x1f0, int64_t{0x10000004D});
            const auto identity = ItemIdentity::From(f->items.data, itemLayout);
            assert(identity.hasOwner && identity.owner == localHero);
            assert(identity.lastTransfer == 0x10000004D);
            f->items.put(0x1f0, int64_t{0x20000004D});
            assert(!VerifyItemIdentity(worker.proc, itemLayout, f->items.addr(), identity));
            f->items.put(0x1f0, identity.lastTransfer);
            assert(VerifyItemIdentity(worker.proc, itemLayout, f->items.addr(), identity));
            f->items.put(504 + 4, ItemRefHandle{9, 2});
            f->items.put(504 + 0x20, int64_t{3531758029158791863LL});
            f->items.put(504 + 0x1c, uint16_t{1});
            f->items.put(504 + 0x154, uint8_t{1});
            f->items.put(504 + 0x15c, 321);
            f->items.put(504 + 0x161, uint8_t{3});
            f->items.put(504 + 0x1b4, uint8_t{1});
            f->items.put(504 + 0x1d8, 18);
            f->stats.put(32 + 0x4dc, uint8_t{0x5a});
        }
        const auto s = tick();
        assert(s.inWorld && s.realmWriteAllowed && s.bagItems.size() == 2);
        assert(s.bagItems[0].durability == 11 && s.bagItems[0].maxDurability == 98);
        assert(s.bagItems[1].storedPotential == 321 && s.bagItems[1].potentialGemSlots == 3);
        assert(s.bagItems[1].hasWeapon && s.bagItems[1].armamentIdx == 18);
        assert(engine.SetInfiniteDurability(s.worldRevision, true));
        assert(!(tick().pendingToggleMask & 32));
        for (auto* f : {&verified, &predicted}) {
            assert(f->items.number(0x14c) == 98 && f->items.number(0x10c) == 7);
            assert(f->stats.data[32 + 0x514] == 1 && f->stats.data[32 + 0x4dc] == 0x5a);
            assert(f->items.number(504 + 0x15c) == 321 && f->items.number(504 + 0x1d8) == 18);
        }
        assert(engine.SetInfiniteDurability(s.worldRevision, false));
        tick();
        worker.ConfigureInventoryLayout(nullptr, 0x148);
        assert(itemLayout.stride == 504);
        worker.ConfigureInventoryLayout(&upgrade_costs::kBuild36880, 0);
        assert(itemLayout.stride == 440 && worker.offStatsUpdateRequestedDyn == 0x4dc);
        std::puts("PASS solo inventory stride, owner, transfer time, F6, legacy bytes, stat refresh, sockets and weapon index");
    }

    void inventoryIsolation(uint64_t rev) {
        EditItemStatsRequest change{};
        change.itemRef = {5, 1};
        change.setCount = true;
        change.count = 12;
        constexpr int64_t guid = 4447920109930538643LL;
        change.expectedGuid = guid;
        for (auto* f : {&verified, &predicted}) f->items.put(itemLayout.hasDurability, uint8_t{0});
        assert(engine.RequestEditBagItemStats(rev, change));
        auto s = tick();
        assert(s.lastActionSuccess && s.bagItems[0].count == 12);
        assert(predicted.items.number(kOffItemCount) == 12);

        // The second frame has traded the item. A stale slot in the first one
        // is still readable and contains the exact old handle and GUID.
        change.count = 17;
        assert(engine.RequestEditBagItemStats(rev, change));
        predicted.items.put(kOffItemRef, ItemRefHandle{7, 1});
        s = tick();
        assert(!s.lastActionSuccess && verified.items.number(kOffItemCount) == 12);
        predicted.items.put(kOffItemRef, change.itemRef);
        predicted.items.put(kOffItemDataGuid, guid + 1);
        assert(engine.RequestEditBagItemStats(rev, change));
        assert(!tick().lastActionSuccess && verified.items.number(kOffItemCount) == 12);
        predicted.items.put(kOffItemDataGuid, guid);
        // Both arrays contain an equally valid second stack of the same type.
        // Matching by position or by asset GUID would hit the wrong stack.
        const size_t stride = itemLayout.stride;
        for (auto* f : {&verified, &predicted}) {
            f->entries.put(kOffIl2CppArrData + 0x18, 2);
            f->entries.put(kOffIl2CppArrData + 0x1c, 2);
            std::memcpy(f->items.data + stride, f->items.data, stride);
        }
        assert(engine.RequestEditBagItemStats(rev, change));
        assert(!tick().lastActionSuccess && verified.items.number(kOffItemCount) == 12); // duplicate handle
        verified.items.put(stride + kOffItemRef, ItemRefHandle{9, 2});
        predicted.items.put(kOffItemRef, ItemRefHandle{9, 2});
        assert(engine.RequestEditBagItemStats(rev, change));
        assert(tick().lastActionSuccess);
        assert(verified.items.number(kOffItemCount) == 17 && predicted.items.number(stride + kOffItemCount) == 17);
        assert(predicted.items.number(kOffItemCount) == 12 && verified.items.number(stride + kOffItemCount) == 12);
        for (auto* f : {&verified, &predicted}) {
            for (size_t off : {size_t{0}, stride}) {
                f->items.put(off + itemLayout.hasDurability, uint8_t{1});
                f->items.put(off + itemLayout.durability, 4);
                f->items.put(off + itemLayout.maxDurability,
                    ReadSlot<ItemRefHandle>(f->items.data + off, kOffItemRef) == change.itemRef ? 98 : 72);
            }
        }
        assert(engine.SetInfiniteDurability(rev, true));
        predicted.items.put(kOffItemRef, change.itemRef);
        assert(tick().pendingToggleMask & 32);
        assert(verified.items.number(itemLayout.durability) == 4 && predicted.items.number(stride + itemLayout.durability) == 4);
        predicted.items.put(kOffItemRef, ItemRefHandle{9, 2});
        // A freshly reused inventory still contains identical item bytes.
        predicted.inventory.put(32 + kOffInvCompInventoryRef, InventoryRef{0, 2});
        predicted.entries.put(kOffIl2CppArrData, uint64_t{4});
        assert(tick().pendingToggleMask & 32);
        assert(verified.items.number(itemLayout.durability) == 4);
        predicted.inventory.put(32 + kOffInvCompInventoryRef, InventoryRef{});
        predicted.entries.put(kOffIl2CppArrData, uint64_t{0});
        assert(!(tick().pendingToggleMask & 32));
        assert(verified.items.number(itemLayout.durability) == 98 && predicted.items.number(stride + itemLayout.durability) == 98);
        assert(verified.items.number(stride + itemLayout.durability) == 72 && predicted.items.number(itemLayout.durability) == 72);
        assert(engine.SetInfiniteDurability(rev, false));
        std::memcpy(predicted.items.data, predicted.items.data + stride, stride);
        for (auto* f : {&verified, &predicted}) {
            f->entries.put(kOffIl2CppArrData + 0x18, 1);
            f->entries.put(kOffIl2CppArrData + 0x1c, 1);
        }
        for (auto* f : {&verified, &predicted}) {
            f->items.put(itemLayout.hasDurability, uint8_t{1});
            f->items.put(itemLayout.durability, 7);
        }
        assert(engine.SetInfiniteDurability(rev, true));
        predicted.items.put(kOffItemRef, ItemRefHandle{7, 1});
        s = tick();
        assert(verified.items.number(itemLayout.durability) == 7 && predicted.items.number(itemLayout.durability) == 7);
        assert(s.pendingToggleMask & 32);
        predicted.items.put(kOffItemRef, change.itemRef);
        s = tick();
        assert(!(s.pendingToggleMask & 32));
        assert(verified.items.number(itemLayout.durability) == 98 && predicted.items.number(itemLayout.durability) == 98);
        assert(engine.SetInfiniteDurability(rev, false));
        for (auto* f : {&verified, &predicted}) {
            f->items.put(itemLayout.durability, 11);
            f->items.put(kOffItemCount, uint16_t{2});
        }
        std::puts("PASS co-op stack edits, traded items and F6 ownership across both frames");
    }

    void equipmentEdits(uint64_t rev) {
        // Exercise the catalog and the actual item edit path. Only the
        // runtime SmallRefIds and the two owner inventories are fixtures.
        Block beforeV = verified.items, beforeP = predicted.items;
        size_t count = 0;
        constexpr int64_t weapon = 3531758029158791863LL;       // Weeping Earth
        constexpr int64_t uniqueWeapon = 3950237475393754292LL; // Proud Lance
        assert(!FindCatalogItemByGuid(weapon)->isUnique && FindCatalogItemByGuid(uniqueWeapon)->isUnique);
        for (auto* f : {&verified, &predicted}) {
            f->items.put(kOffItemDataGuid, weapon);
            f->items.put(kOffItemCount, uint16_t{1});
            f->items.put(kOffItemHasStats, uint8_t{1});
            f->items.put(itemLayout.hasEnchantment, uint8_t{1});
            f->items.put(itemLayout.potentialGemSlots, uint8_t{1});
            f->items.put(kOffItemLevel, uint8_t{6});
            f->items.put(itemLayout.hasInventory, uint8_t{1});
            f->items.put(itemLayout.inventoryOwner, localHero);
            f->items.put(itemLayout.lastTransfer, int64_t{85});
        }
        auto& tables = worker.itemTables;
        verified.frame.link(kOffFrameArmamentSystem, game);
        tables.cachedGame = game.addr();
        tables.cachedArmamentSys = game.addr();
        tables.weaponGuidToArmamentIdx[uniqueWeapon] = 18;
        tables.ready = true;
        const auto affixes = GetCatalogAffixes(count);
        auto mapAffix = [&](int type, uint16_t id) -> int64_t {
            for (size_t i = 0; i < count; ++i) {
                if (affixes[i].enchType != type) continue;
                const auto guid = affixes[i].guid;
                tables.enchGuidToId[guid] = id;
                tables.enchIdToGuid[id] = guid;
                return guid;
            }
            assert(false);
            return 0;
        };
        EditItemStatsRequest edit{};
        edit.itemRef = {5, 1};
        edit.expectedGuid = weapon;
        edit.setLevel = edit.repairDurability = true;
        edit.level = 28;
        edit.setPotentialGemSlots = edit.setFusionLinks = edit.setStoredPotential = true;
        edit.potentialGemSlots = 4;
        edit.fusionLinks = 2;
        edit.storedPotential = 321;

        auto reject = [&] {
            assert(engine.RequestEditBagItemStats(rev, edit));
            assert(!tick().lastActionSuccess);
            assert(verified.items.data[kOffItemLevel] == 6 && verified.items.number(itemLayout.durability) == 11);
        };
        predicted.items.put(itemLayout.lastTransfer, int64_t{86});
        reject();
        predicted.items.put(itemLayout.lastTransfer, int64_t{85});
        predicted.items.put(itemLayout.inventoryOwner, peerHero);
        reject();
        // Both copies can still list the item during handover even after
        // the explicit owner in both has changed to another controller.
        verified.items.put(itemLayout.inventoryOwner, peerHero);
        reject();
        assert(engine.SetInfiniteDurability(rev, true));
        engine.RequestRefreshBag();
        const auto handover = tick();
        assert(handover.bagItems.empty() && (handover.pendingToggleMask & 32));
        assert(verified.items.number(itemLayout.durability) == 11 && predicted.items.number(itemLayout.durability) == 11);
        assert(engine.SetInfiniteDurability(rev, false));
        verified.items.put(itemLayout.inventoryOwner, localHero);
        predicted.items.put(itemLayout.inventoryOwner, localHero);
        predicted.items.put(itemLayout.potentialGemSlots, uint8_t{2});
        reject();
        predicted.items.put(itemLayout.potentialGemSlots, uint8_t{1});
        predicted.items.put(itemLayout.maxDurability, 57);
        reject();
        predicted.items.put(itemLayout.maxDurability, 98);
        predicted.equipment.put(32 + kOffEquipCompItems + 26 * 8, ItemRefHandle{});
        reject();
        predicted.equipment.put(32 + kOffEquipCompItems + 26 * 8, edit.itemRef);
        assert(engine.RequestEditBagItemStats(rev, edit));
        assert(tick().lastActionSuccess);
        for (auto* f : {&verified, &predicted}) {
            assert(f->items.data[kOffItemLevel] == 28 && f->items.number(itemLayout.durability) == 98);
            assert(f->items.data[itemLayout.potentialGemSlots] == 4 && f->items.data[itemLayout.potentialFusionLinks] == 2);
            assert(f->items.number(itemLayout.potentialStoredPoints) == 321);
        }

        EditItemAffixesRequest ench{};
        ench.itemRef = edit.itemRef;
        ench.expectedGuid = weapon;
        ench.affixes.push_back({mapAffix(0, 91), 3, 10});
        ench.setFacet = true;
        ench.facet = {mapAffix(3, 94), 1, 8};
        assert(engine.RequestSetBagItemAffixes(rev, ench));
        assert(tick().lastActionSuccess);
        for (auto* f : {&verified, &predicted}) {
            const auto* slot = f->items.data;
            const auto affix = ReadSlot<RawEnchantment>(slot, itemLayout.enchantments);
            const auto facet = ReadSlot<RawEnchantment>(slot, itemLayout.facet);
            assert(affix.smallRefId == 91 && affix.level == 10 && affix.exaltStacks == 3);
            assert(facet.smallRefId == 94 && facet.level == 8 && facet.exaltStacks == 1);
            assert(slot[kOffItemRarity] == 1 && slot[itemLayout.enchantCount] == 1);
            assert(slot[itemLayout.potentialGemSlots] == 3 && slot[itemLayout.potentialFusionLinks] == 0);
        }
        ench.affixes.clear();
        ench.facet = {};
        assert(engine.RequestSetBagItemAffixes(rev, ench));
        assert(tick().lastActionSuccess);
        assert(!predicted.items.data[itemLayout.enchantCount] && !verified.items.number(itemLayout.facet));

        TransformItemRequest swap{};
        swap.itemRef = edit.itemRef;
        swap.expectedGuid = weapon;
        swap.targetGuid = uniqueWeapon;
        swap.level = 35;
        swap.resetAffixes = true;
        // #23 Tier 0 guard: transforming a currently equipped weapon in-place must be rejected.
        assert(engine.RequestTransformBagItem(rev, swap));
        assert(!tick().lastActionSuccess && ReadSlot<int64_t>(verified.items.data, kOffItemDataGuid) == weapon);
        for (auto* f : {&verified, &predicted}) {
            f->equipment.put(32 + kOffEquipCompItems + 26 * 8, ItemRefHandle{});
        }
        assert(engine.RequestTransformBagItem(rev, swap));
        assert(tick().lastActionSuccess);
        for (auto* f : {&verified, &predicted}) {
            assert(ReadSlot<int64_t>(f->items.data, kOffItemDataGuid) == uniqueWeapon);
            assert(f->items.data[kOffItemRarity] == 3 && f->items.data[kOffItemLevel] == 35);
            assert(ItemIdentity::From(f->items.data, itemLayout).owner == localHero);
            assert(f->items.number(itemLayout.weaponArmamentIdx) == 18);
        }
        // A previous editor holds the same handle and world revision.
        assert(engine.RequestEditBagItemStats(rev, edit));
        assert(!tick().lastActionSuccess && verified.items.data[kOffItemLevel] == 35);
        EditItemStatsRequest extra{};
        extra.itemRef = edit.itemRef;
        extra.expectedGuid = uniqueWeapon;
        extra.setExtraGemSlots = true;
        extra.extraGemSlots = 3;
        assert(engine.RequestEditBagItemStats(rev, extra));
        assert(tick().lastActionSuccess);
        assert(predicted.items.data[itemLayout.extraGemSlots] == 3 && verified.items.data[itemLayout.extraGemSlots] == 3);
        for (auto* f : {&verified, &predicted}) {
            f->equipment.put(32 + kOffEquipCompItems + 26 * 8, edit.itemRef);
        }
        verified.items = beforeV;
        predicted.items = beforeP;
        verified.frame.put(kOffFrameArmamentSystem, uintptr_t{});
        worker.itemTables = {};
        worker.forceBagRefresh = true;
        std::puts("PASS co-op gear repair, level, potential, sockets, links, affixes, facet, transform and stale edits");
    }

    void progression(uint64_t rev) {
        worker.compIds.classComp = 10;
        worker.compIds.attribute = 11;
        worker.compIds.stats = 12;
        worker.offAttrCerimCoreCurrency = 0x28;
        worker.minAttrCompStride = 0x2C;
        worker.attrFieldResolved = true;
        const auto off = 32 + kClassSlotStride;
        for (auto* f : {&verified, &predicted}) {
            // Preserve each frame's unrelated bits. P1 has its own balance and points.
            f->classes.put(off, f == &verified ? uint64_t{13} : uint64_t{47});
            f->classes.put(off + kClassComponentSize + kOffClassCurrentPoints, uint16_t{488});
            f->wallet.put(32 + 0x30 + kOffHeroInvGold, 819);
            f->wallet.put(32 + 0x30 + kOffHeroInvCrucible, 301);
            f->attribute.put(32 + 0x80 + 0x28, 45);
            f->level.put(32 + kOffLevelExperience, int64_t{88 * kFpOne});
        }
        assert(engine.RequestSetLevel(rev, 24));
        assert(engine.RequestSetCerimCoreCurrency(rev, 12));
        assert(engine.RequestAddCerimCoreCurrency(rev, -3));
        assert(engine.RequestSetGold(rev, 800));
        assert(engine.RequestAddGold(rev, 104));
        assert(engine.RequestSetCrucibleCurrency(rev, 88));
        auto s = tick();
        assert(s.level == 24 && s.experience == 0 && s.hasCerimCore && s.cerimCoreCurrency == 9);
        assert(s.gold == 904 && s.crucibleCurrency == 88);
        assert(engine.RequestSetClassInsight(rev, 1, 400, false));
        s = tick();
        assert(s.classInsights[1].currentPoints == 400 && !s.classInsights[1].discovered);
        assert(engine.RequestAddClassInsight(rev, 1, 200));
        assert(engine.RequestAddClassInsight(rev, 1, -50));
        assert(engine.RequestUnlockAllClasses(rev));
        s = tick();
        for (const auto i : kPlayableOpenBetaClassIds) assert(s.classInsights[i].discovered);
        assert(s.classInsights[1].currentPoints == 550 && s.classInsights[1].totalPoints == 600);
        assert(engine.RequestAddAllClassesInsight(rev, 10000));
        s = tick();
        for (const auto i : kPlayableOpenBetaClassIds)
            assert(s.classInsights[i].currentPoints == (i == 1 ? 10550 : 10000));
        assert(!s.classInsights[5].discovered && !s.classInsights[5].currentPoints);
        for (auto* f : {&verified, &predicted}) {
            assert(f->classes.data[off] == (f == &verified ? 13 : 47));
            assert(f->classes.data[32 + kOffClassRefresh] == 1);
            assert(f->classes.number(off + kClassComponentSize + kOffClassCurrentPoints) == 488);
            assert(f->stats.data[32 + worker.offStatsUpdateRequestedDyn] == 1);
            assert(f->wallet.number(32 + kOffHeroInvGold) == 904);
            assert(f->wallet.number(32 + kOffHeroInvCrucible) == 88);
            assert(f->wallet.number(32 + 0x30 + kOffHeroInvGold) == 819);
            assert(f->wallet.number(32 + 0x30 + kOffHeroInvCrucible) == 301);
            assert(f->attribute.number(32 + 0x28) == 9 && f->attribute.number(32 + 0x80 + 0x28) == 45);
        }
        // A missing predicted component cannot turn a one-frame write into a success.
        predicted.level.put(0, peerHero);
        assert(engine.RequestSetLevel(rev, 55));
        s = tick();
        assert(s.level == 24 && !s.lastActionSuccess);
        predicted.level.put(0, localHero);
        predicted.classes.put(0, peerHero);
        assert(engine.RequestAddAllClassesInsight(rev, 20));
        s = tick();
        assert(s.classInsights[1].currentPoints == 10550 && !s.lastActionSuccess);
        predicted.classes.put(0, localHero);
        predicted.wallet.put(0, peerHero);
        assert(engine.RequestSetCrucibleCurrency(rev, 55));
        s = tick();
        assert(verified.wallet.number(32 + kOffHeroInvCrucible) == 88 && !s.lastActionSuccess);
        predicted.wallet.put(0, localHero);
        assert(engine.RequestAddClassInsight(rev, 1, INT32_MAX));
        assert(tick().classInsights[1].currentPoints == kMaxInsightPoints);
        assert(engine.RequestAddCerimCoreCurrency(rev, INT32_MAX));
        assert(tick().cerimCoreCurrency == kMaxCerimCoreCurrency);
        std::puts("PASS co-op level/XP, cores, wallet, Gloamseed, discovery and all 24 classes");
    }

    void shortcutRadar(uint64_t rev) {
        auto& f = verified;
        Block locations, inst, links, txMap, instMap, storage, holder, list, array, scene, cls, name;
        constexpr EntityRef ladder{4, INT32_MIN + 1};
        worker.compIds.transformComp = 13;
        worker.compIds.entityInstData128 = 14;
        worker.compIds.linkedEntity = 15;
        f.frame.put(kOffFrameSparseSetsLength, 16);
        f.masks.put(localHero.index * 8, 0x3ffe);
        f.info.put(ladder.index * kEntityInfoStride, ladder);
        auto registerSet = [&](int id, Block& data, Block& indices, int count, int stride) {
            auto set = ReadSlot<SparseSetRaw>(f.sets.data, kSparseSetStride);
            set.componentId = id;
            set.count = count;
            set.lookupPtr = indices.addr();
            set.componentStride = stride;
            f.blocks.link(id * 8, data);
            set.denseBlockArray = f.blocks.addr() + id * 8;
            f.sets.put(id * kSparseSetStride, set);
        };
        registerSet(13, locations, txMap, 3, 32);
        registerSet(14, inst, instMap, 1, kEntityInstData128Size);
        registerSet(15, links, instMap, 1, 16);
        txMap.put(localHero.index * 2, uint16_t{1});
        txMap.put(ladder.index * 2, uint16_t{2});
        locations.put(0, peerHero);
        locations.put(8, localHero);
        locations.put(16, ladder);
        locations.put(32, int32_t{100 * kFpOne});
        locations.put(64, int32_t{10 * kFpOne});
        locations.put(96, int32_t{13 * kFpOne});
        locations.put(100, int32_t{4 * kFpOne});
        inst.put(0, ladder);
        links.put(0, ladder);
        links.put(32 + kOffLinkedCompId, int64_t{12222});
        links.put(32 + kOffLinkedCompDataIndex, 1);
        f.frame.link(kOffFrameInstanceDataStorage, storage);
        storage.link(kOffStorageLinkedEntityData, holder);
        holder.link(0x10, list);
        list.link(0x10, array);
        list.put(0x18, 1);
        array.put(kOffIl2CppArrLength, uint64_t{1});
        array.link(kOffIl2CppArrData, scene);
        scene.link(0, cls);
        cls.link(0x10, name);
        const char type[] = "LadderStaticInstanceData";
        std::memcpy(name.data, type, sizeof(type));
        scene.put(kOffLadderStaticType, 1);

        auto scan = [&] { engine.RequestRefreshShortcuts(); return tick(); };
        cls.put(0x10, uintptr_t{}); // class name not resident during scene load
        auto unavailable = scan();
        assert(unavailable.shortcuts && unavailable.shortcuts->empty());
        cls.link(0x10, name);
        auto s = scan();
        assert(s.heroPosX == 10 && s.shortcuts && s.shortcuts->size() == 1);
        assert(s.shortcuts->front().distance == 5 && !s.shortcuts->front().isOpen);
        for (auto action : {ShortcutAction::Open, ShortcutAction::Close})
            assert(!engine.RequestTriggerShortcut(rev, 12222, ladder.index, ladder.version, action, s.shortcuts->front().worldId));
        inst.put(32 + kOffLadderInstKickedDown, uint8_t{1}); // peer opened it
        assert(scan().shortcuts->front().isOpen);
        // Rollback moves the target, keeping the same reference and state.
        locations.put(96, int32_t{10 * kFpOne});
        assert(scan().shortcuts->front().distance == 4);
        list.put(0x18, 2); // list resized before backing storage arrived
        assert(!scan().shortcuts);
        list.put(0x18, 1);
        assert(scan().shortcuts->size() == 1);
        locations.put(16, EntityRef{});
        assert(scan().shortcuts->empty());
        locations.put(16, ladder);
        assert(scan().shortcuts->size() == 1);
        locations.put(8, peerHero);
        s = scan();
        assert(!s.heroPosValid && !s.shortcuts);
        f.frame.put(kOffFrameInstanceDataStorage, uintptr_t{});
        f.frame.put(kOffFrameSparseSetsLength, 13);
        f.masks.put(localHero.index * 8, 0x1ffe);
        worker.compIds.transformComp = worker.compIds.entityInstData128 = worker.compIds.linkedEntity = 0;
        worker.staticClassKindCache.clear();
        std::puts("PASS co-op P2 radar, peer-opened ladder, target movement, missing positions and trigger scope");
    }

    void commandCancellation(uint64_t rev);
    void personalCommands(uint64_t rev);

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
            for (auto pair : {std::pair{3, &f->health}, {4, &f->level}, {8, &f->stamina}, {9, &f->focus},
                              {6, &f->wallet}, {10, &f->classes}, {11, &f->attribute}, {12, &f->stats}}) {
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
            f->items.put(itemLayout.hasDurability, uint8_t{1});
            f->items.put(itemLayout.durability, 11);
            f->items.put(itemLayout.maxDurability, 98);
            for (auto* res : {&f->health, &f->stamina, &f->focus})
                res->put(32 + 0x80, int64_t{37 * kFpOne});
            f->level.put(32 + 0x30 + kOffLevelValue, 19);
        }
        auto snap = tick();
        assert(snap.coopAvailable && snap.writeAllowed && snap.localPlayer == 2);
        assert(snap.statusMessage.find(L"实验性") != std::wstring::npos ||
               snap.statusMessage.find(L"Experimental") != std::wstring::npos);
        const auto rev = snap.worldRevision;
        progression(rev);
        inventoryIsolation(rev);
        equipmentEdits(rev);
        personalCommands(rev);
        shortcutRadar(rev);
        assert(!engine.SetFreeUpgrades(rev, true));
        assert(!engine.RequestTriggerShortcut(rev, 1, 1, -2, ShortcutAction::Open));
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
            assert(f->items.number(itemLayout.durability) == 11);
        }
        assert(engine.SetLockStamina(rev, true));
        assert(engine.SetInfiniteFocus(rev, true));
        assert(engine.SetInfiniteDurability(rev, true));
        assert(engine.RequestSetLevel(rev, 24));
        for (int i = 0; i < 5; ++i) {
            // Overwrite local values between ticks. This does not replay confirmed inputs.
            for (auto* f : {&verified, &predicted}) {
                f->health.put(32, int64_t{1 + i});
                f->stamina.put(32, int64_t{0});
                f->focus.put(32, int64_t{0});
                f->items.put(itemLayout.durability, 3);
            }
            snap = tick();
            assert(snap.hp == 75 && snap.stamina == 123 && snap.focus == 90);
            for (auto* f : {&verified, &predicted}) {
                assert(f->health.number(32) == 75 * kFpOne);
                assert(f->stamina.number(32) == 123 * kFpOne);
                assert(f->focus.number(32) == 90 * kFpOne);
                assert(f->items.number(itemLayout.durability) == 98);
                assert(f->currentLevel() == 24);
                assert(f->level.number(32 + 0x30 + kOffLevelValue) == 19);
                for (auto* res : {&f->health, &f->stamina, &f->focus})
                    assert(res->number(32 + 0x80) == 37 * kFpOne);
                assert(f->items.number(kOffItemCount) == 2);
            }
        }
        // A prediction can carry a different cap or lose a component during
        // rollback. The other personal controls must remain independent.
        predicted.health.put(32 + kOffHealthCap, int64_t{kFpOne / 2});
        verified.stamina.put(32, int64_t{21 * kFpOne});
        predicted.stamina.put(0, peerHero);
        predicted.focus.put(32, int64_t{2 * kFpOne});
        snap = tick();
        assert(snap.pendingToggleMask == 2);
        assert(verified.health.number(32) == 75 * kFpOne && predicted.health.number(32) == 50 * kFpOne);
        assert(verified.stamina.number(32) == 21 * kFpOne && predicted.stamina.number(32) == 123 * kFpOne);
        assert(predicted.focus.number(32) == 90 * kFpOne);
        predicted.stamina.put(0, localHero);
        predicted.health.put(32 + kOffHealthCap, int64_t{3 * kFpOne / 4});
        assert(!tick().pendingToggleMask);
        assert(verified.stamina.number(32) == 123 * kFpOne && predicted.health.number(32) == 75 * kFpOne);

        // Force actual slot recycling between resolution and a stale write.
        ActiveWorldContext resolved{};
        assert(worker.RefreshWritableWorld(resolved));
        predicted.health.put(0, peerHero);
        assert(!WriteComponentField(worker.proc, resolved.predHealthLoc, 0, int64_t{77 * kFpOne}));
        assert(predicted.health.number(32) == 75 * kFpOne);
        predicted.health.put(0, localHero);
        assert(!ComputeEffectiveMax(INT64_MAX, INT64_MAX));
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
        session.put(kOffSessionDefinitionType, 2);
        commandCancellation(tick().worldRevision);
        std::puts("PASS local P2 F1/F2/F3/F6 repeated costs, both local frames, P1 unchanged and stale edits rejected");
    }

    void fourPlayers() {
        session.put(kOffSessionDefinitionType, 2);
        quantum.put(kOffQuantumMode, 0);
        net.link(0, view);
        refs.put(0x20, 4);
        players.link(kOffPlayersLocalPlayerState, localView);
        localView.put(kOffPlayerViewPlayerRef, 4);
        localView.put(kOffPlayerViewHeroEnt, localHero);
        auto order = [&](FrameFixture& f, std::initializer_list<int> players) {
            f.sets.put(kSparseSetStride + offsetof(SparseSetRaw, count), int(players.size()));
            int mask = 0, i = 0;
            for (int id : players) {
                mask |= 1 << (id - 1);
                size_t offset = 32 + i++ * 0x258;
                f.controllers.put(offset + kOffPlayerCtrlPlayerRef, id);
                f.controllers.put(offset + kOffPlayerCtrlHero, id == 4 ? localHero : EntityRef{id + 2, peerHero.version});
            }
            f.frame.put(kOffFrameActivePlayers, mask);
        };
        order(verified, {2, 1, 3, 4});
        order(predicted, {3, 4, 1, 2});
        auto s = tick();
        assert(s.coopAvailable && s.playerCount == 4 && s.localPlayer == 4);
        const auto rev = s.worldRevision;
        assert(engine.SetLockHp(rev, true));
        order(predicted, {4, 1, 3});
        s = tick();
        assert(s.worldRevision == rev && s.lockHp && s.hp == 100 && s.playerCount == 3);
        for (auto* f : {&verified, &predicted}) {
            order(*f, {4});
            f->health.put(32, int64_t{20 * kFpOne});
        }
        s = tick();
        assert(s.worldRevision == rev && s.coopAvailable && s.playerCount == 1 && !s.realmWriteAllowed && s.hp == 100);
        assert(engine.RequestSetLevel(rev, 44));
        // The remote player table has changed, but the local view has not.
        refs.put(0x20, 1);
        order(verified, {4, 1});
        order(predicted, {4, 1});
        assert(!tick().writeAllowed && verified.currentLevel() == 11);
        refs.put(0x20, 4);
        s = tick();
        assert(s.worldRevision != rev && !s.lockHp && !engine.SetLockHp(rev, true));
        assert(engine.SetLockHp(s.worldRevision, true));
        Block anotherTransport;
        anotherTransport.link(0, view);
        quantum.link(kOffQuantumNetwork, anotherTransport);
        verified.health.put(32, int64_t{12 * kFpOne});
        auto rebound = tick();
        assert(rebound.worldRevision != s.worldRevision && !rebound.lockHp && rebound.hp == 12);
        std::puts("PASS co-op P4 controller reorder, peer departures, one remaining player, rebind and stale queue");
    }

    void cooperativeControls() {
        session.put(0x2b4, 2);
        quantum.put(0x90, 0);
        net.link(0, view);
        worker.compIds.inventory = 5;
        worker.compIds.heroInventory = 6;
        worker.compIds.equipment = 7;
        verified.health.put(32 + kOffHealthAmount, int64_t{90 * kFpOne});
        worker.localNetworkClass = 0;
        worker.lastNetworkLookupMs = GetTickCount64();
        assert(!tick().writeAllowed); // network class not resolved yet
        worker.localNetworkClass = localClass.addr();
        auto online = tick();
        assert(online.coopAvailable && online.writeAllowed && !online.realmWriteAllowed && online.inWorld);
        assert(online.localPlayer == 1 && online.playerCount == 1);
        assert(online.predictionLead == 0 && !online.rosterPending);
        predicted.frame.put(kOffFrameNumber, 13);
        predicted.frame.put(kOffFrameActivePlayers, 3);
        auto joining = tick();
        assert(joining.rosterPending && joining.playerCount == 1 && joining.predictionLead == 3);
        assert(joining.worldRevision == online.worldRevision && !joining.isSoloRealm);
        predicted.frame.put(kOffFrameActivePlayers, 1);
        predicted.frame.put(kOffFrameNumber, 9);
        assert(!tick().predictionLead);
        predicted.frame.put(kOffFrameNumber, 10);
        online = tick();
        assert(!online.isSoloRealm && !online.realmTime.writable && !online.weather.writable);
        assert(!online.vendorsCanRestock && !online.finley.canRestock && !online.qol.losslessFishingAvailable);
        assert(!online.simBridgeReady && !online.shortcutBridgeReady);
        auto rev = online.worldRevision;
        CheckHttp(engine);
        assert(tick().lastActionSuccess && verified.items.number(kOffItemCount) == 4);
        assert(predicted.items.number(kOffItemCount) == 4);
        assert(online.bagItems.size() == 1 && online.bagItems[0].equipped);
        const auto& item = online.bagItems[0];
        assert(!engine.RequestForgeGodRoll(rev - 1, item.itemRef, item.itemGuid, 1, 0, 0, 0, {}));
        assert(!engine.RequestForgeGodRoll(rev, item.itemRef, item.itemGuid + 1, 1, 0, 0, 0, {}));
        assert(worker.commandQueue.empty());
        assert(engine.RequestForgeGodRoll(rev, item.itemRef, item.itemGuid, 1, 0, 0, 0, {}));
        assert(worker.commandQueue.size() == 1 &&
               worker.commandQueue.front().type == TrainerCommand::Type::ForgeGodRoll &&
               worker.commandQueue.front().statsReq.expectedGuid == item.itemGuid &&
               worker.commandQueue.front().affixesReq.expectedGuid == item.itemGuid);
        worker.commandQueue.clear(); // Admission only. No simulated item changes here.
        verified.wallet.put(32 + kOffHeroInvGold, 447);
        verified.entries.put(kOffIl2CppArrData + 0x18, 2); // temporary count > capacity
        engine.RequestRefreshBag();
        auto trade = tick();
        assert(trade.gold == 447 && trade.bagItems.empty());
        verified.wallet.put(32 + kOffHeroInvGold, 0);
        verified.entries.put(kOffIl2CppArrData + 0x18, 1);
        worker.compIds.inventory = worker.compIds.heroInventory = worker.compIds.equipment = 0;


        assert(!engine.SetFreeUpgrades(rev, true));
        assert(!engine.RequestTriggerShortcut(rev, 1, 1, 1, ShortcutAction::Open));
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
        assert(!back.coopAvailable && back.writeAllowed && back.realmWriteAllowed && back.isSoloRealm);
        assert(!back.predictionLead && !back.rosterPending);
        assert(!engine.RequestSetClockPaused(rev, true) && !engine.RequestRestockFinley(rev));
        assert(!engine.RequestSetWeatherPreset(rev, 1) && worker.commandQueue.empty());
        TogglePatch stale{};
        stale.qol.emplace().infinitePoise = true;
        assert(!engine.SetToggles(rev, stale) && !worker.qolInfinitePoise);
        std::puts("PASS shared P1, roster changes, local prediction lead and stale realm requests");

    }

    void pollFrameChanges() {
        const auto before = tick();
        assert(before.writeAllowed && before.inWorld);
        assert(engine.SetLockHp(before.worldRevision, true));
        assert(engine.RequestSetLevel(before.worldRevision, 33));
        // Advance the in-process frame pair at the scheduler yield, without
        // timing races or changing the application's session checks.
        int yields = 0;
        verified.frame.put(kOffFrameVerified, uint8_t{0});
        worker.TickOnce([&] {
            ++yields;
            verified.frame.put(kOffFrameVerified, uint8_t{1});
        });
        const auto recovered = engine.GetSnapshot();
        assert(recovered.inWorld && recovered.worldRevision == before.worldRevision);
        assert(yields == 1 && recovered.lockHp && recovered.level == 33);
        assert(recovered.bagRevision == before.bagRevision);

        frames.link(kOffFramesPredicted, verified.frame);
        yields = 0;
        worker.TickOnce([&] {
            if (++yields == 2) frames.link(kOffFramesPredicted, predicted.frame);
        });
        assert(yields == 2 && engine.GetSnapshot().worldRevision == before.worldRevision);
        assert(engine.GetSnapshot().lockHp);

        // Exhausted transient samples respect solo grace, then drop the old batch and controls.
        assert(engine.RequestSetLevel(before.worldRevision, 40));
        verified.frame.put(kOffFrameVerified, uint8_t{0});
        for (uint32_t g = 0; g < TrainerEngine::Impl::kMaxTransientGraceTicks; ++g) {
            yields = 0;
            worker.TickOnce([&] { ++yields; });
            const auto graced = engine.GetSnapshot();
            assert(yields == TrainerEngine::Impl::kResolveMaxAttempts - 1);
            assert(graced.inWorld && graced.worldRevision == before.worldRevision && graced.lockHp);
            assert(verified.currentLevel() == 33 && predicted.currentLevel() == 33);
        }
        yields = 0;
        worker.TickOnce([&] { ++yields; });
        const auto exhausted = engine.GetSnapshot();
        assert(yields == TrainerEngine::Impl::kResolveMaxAttempts - 1 && !exhausted.inWorld && !exhausted.lockHp);
        assert(exhausted.worldRevision != before.worldRevision && worker.commandQueue.empty());
        assert(verified.currentLevel() == 33 && predicted.currentLevel() == 33);

        verified.frame.put(kOffFrameVerified, uint8_t{1});
        const auto again = tick();
        assert(again.writeAllowed && engine.SetLockHp(again.worldRevision, true));
        session.put(kOffSessionState, 5);
        yields = 0;
        worker.TickOnce([&] { ++yields; });
        assert(yields == 0 && !engine.GetSnapshot().inWorld && !engine.GetSnapshot().lockHp);

        // A rebound session after a transient sample must not inherit edits.
        session.put(kOffSessionState, kSessionStateRunning);
        const auto previous = tick();
        assert(engine.RequestSetLevel(previous.worldRevision, 40));
        verified.frame.put(kOffFrameVerified, uint8_t{0});
        worker.TickOnce([&] {
            verified.frame.put(kOffFrameVerified, uint8_t{1});
            session.put(kOffSessionHandleId, 77);
        });
        const auto rebound = engine.GetSnapshot();
        assert(rebound.inWorld && rebound.worldRevision != previous.worldRevision);
        assert(rebound.level == 33 && worker.commandQueue.empty());
        // Transient reads still block writes; non-graceable identity changes invalidate immediately.
        ActiveWorldContext world{};
        verified.frame.put(kOffFrameVerified, uint8_t{0});
        assert(!worker.RefreshWritableWorld(world));
        verified.frame.put(kOffFrameVerified, uint8_t{1});
        session.put(kOffSessionHandleId, 78);
        assert(!worker.RefreshWritableWorld(world) && worker.writeInvalidated);
        session.put(kOffSessionHandleId, 77);
        assert(!worker.RefreshWritableWorld(world) && worker.writeInvalidated);
        std::puts("PASS transient poll resampling, bounded failure, definite exit, rebound and strict write checks");
    }

    void soloLoadingRecovery() {
        Block globalsV, globalsP;
        verified.frame.link(kOffFrameGlobals, globalsV);
        predicted.frame.link(kOffFrameGlobals, globalsP);
        auto checkFishing = [&](bool enabled) {
            for (auto* g : {&globalsV, &globalsP}) {
                assert(g->data[kOffGlobalsLosslessFishing] == uint8_t(enabled));
                assert(g->data[kOffGlobalsRareOnlyFishing] == uint8_t(enabled));
            }
        };
        auto enable = [&] {
            const auto solo = tick();
            assert(solo.realmWriteAllowed && solo.accessMode == AccessMode::Default);
            TogglePatch patch{};
            patch.lockHp = true;
            patch.qol.emplace().losslessFishing = true;
            patch.qol->rareOnlyFishing = true;
            assert(engine.SetToggles(solo.worldRevision, patch));
            const auto on = tick();
            assert(on.lockHp && on.qol.losslessFishing && on.qol.rareOnlyFishing);
            checkFishing(true);
            assert(engine.RequestSetLevel(solo.worldRevision, 44));
            worker.simBridgeInstalled = true; // Inert teardown sentinel, as in resolveTransientRetry.
            return solo.worldRevision;
        };
        auto interrupt = [&] {
            const auto revision = enable();
            verified.frame.put(kOffFrameVerified, uint8_t{0});
            constexpr auto grace = TrainerEngine::Impl::kMaxTransientGraceTicks;
            for (uint32_t i = 0; i < grace + 2; ++i) {
                worker.TickOnce([] {}); // Exhaust retries without sleeping.
                if (i < grace) continue;
                const auto paused = engine.GetSnapshot();
                assert(!paused.inWorld && !paused.writeAllowed && !paused.realmWriteAllowed);
                assert(paused.worldRevision != revision && !worker.simBridgeInstalled);
                assert(!paused.lockHp && !paused.qol.losslessFishing && !paused.qol.rareOnlyFishing);
                assert(worker.commandQueue.empty() && !engine.RequestSetLevel(revision, 55));
                checkFishing(false);
            }
            verified.frame.put(kOffFrameVerified, uint8_t{1});
            return revision;
        };
        auto checkReturn = [&](bool resume) {
            const auto back = tick();
            assert(back.inWorld && back.realmWriteAllowed);
            assert(back.lockHp == resume && back.qol.losslessFishing == resume && back.qol.rareOnlyFishing == resume);
            const auto settled = tick();
            assert(settled.lockHp == resume && settled.qol.losslessFishing == resume && settled.qol.rareOnlyFishing == resume);
            checkFishing(resume);
            assert(worker.commandQueue.empty() && verified.currentLevel() == 11 && predicted.currentLevel() == 11);
        };

        const auto oldRev = interrupt();
        checkReturn(true);
        assert(!engine.RequestSetLevel(oldRev, 55));

        // Scene unload observed on 2026-12-22: both frames remain valid
        // throughout Local -> Unverified -> Local, without a resolve failure.
        auto unverify = [&] {
            const auto rev = enable();
            session.put(kOffSessionDefinitionType, 0);
            const auto ro = tick();
            assert(ro.inWorld && ro.hasVerifiedFrame && ro.hasPredictedFrame);
            assert(worker.activeAccess == WorldAccess::Unverified && !ro.writeAllowed && !ro.realmWriteAllowed);
            assert(!ro.lockHp && !ro.qol.losslessFishing && !ro.qol.rareOnlyFishing);
            assert(!worker.simBridgeInstalled && worker.commandQueue.empty() && worker.pausedSolo);
            assert(!engine.SetLockHp(rev, true) && !engine.RequestSetLevel(ro.worldRevision, 55));
            checkFishing(false);
            const auto deadline = worker.pausedSolo->expiresMs;
            for (int i = 0; i < 5; ++i) assert(!tick().writeAllowed);
            assert(worker.pausedSolo && worker.pausedSolo->expiresMs == deadline);
            session.put(kOffSessionDefinitionType, 1);
        };
        unverify();
        checkReturn(true);
        unverify();
        worker.pausedSolo->expiresMs = 0;
        session.put(kOffSessionDefinitionType, 0);
        assert(!tick().writeAllowed && !worker.pausedSolo);
        session.put(kOffSessionDefinitionType, 1);
        checkReturn(false);
        unverify();
        const int originalHandle = session.number(kOffSessionHandleId);
        session.put(kOffSessionHandleId, originalHandle + 1);
        checkReturn(false);
        session.put(kOffSessionHandleId, originalHandle);
        unverify();
        session.put(kOffSessionDefinitionType, 2);
        assert(!tick().writeAllowed && !worker.pausedSolo);
        session.put(kOffSessionDefinitionType, 1);
        checkReturn(false);
        // Changing transport during the unknown interval invalidates the pause,
        // even if the original transport is later reattached.
        unverify();
        Block replacement;
        replacement.link(0, localClass);
        replacement.link(kOffLocalNetworkSession, quantum);
        quantum.link(kOffQuantumNetwork, replacement);
        session.put(kOffSessionDefinitionType, 0);
        assert(!tick().writeAllowed && !worker.pausedSolo);
        quantum.link(kOffQuantumNetwork, net);
        session.put(kOffSessionDefinitionType, 1);
        checkReturn(false);
        // A write-side check can see the loss before the next full poll.
        enable();
        session.put(kOffSessionDefinitionType, 0);
        ActiveWorldContext transient{};
        assert(!worker.RefreshWritableWorld(transient) && worker.writeInvalidated && worker.unverifiedDuringWrite);
        session.put(kOffSessionDefinitionType, 1);
        assert(!tick().writeAllowed && worker.pausedSolo && worker.commandQueue.empty());
        checkReturn(true);
        // Switching between unavailable frames and an unresolved access type
        // must not extend the original pause window or lose the saved intent.
        unverify();
        const auto expires = worker.pausedSolo->expiresMs;
        verified.frame.put(kOffFrameVerified, uint8_t{0});
        worker.TickOnce([] {});
        assert(!engine.GetSnapshot().inWorld && worker.pausedSolo && worker.pausedSolo->expiresMs == expires);
        verified.frame.put(kOffFrameVerified, uint8_t{1});
        session.put(kOffSessionDefinitionType, 0);
        assert(!tick().writeAllowed && worker.pausedSolo && worker.pausedSolo->expiresMs == expires);
        session.put(kOffSessionDefinitionType, 1);
        checkReturn(true);
        std::puts("PASS transient unverified solo access pauses writes, preserves intent and rejects changed bindings");

        // An unreadable access sample is not a confirmed non-local binding.
        const auto currentRev = worker.worldRevision;
        quantum.put(kOffQuantumNetwork, uintptr_t{0});
        worker.TickOnce([] {});
        assert(engine.GetSnapshot().worldRevision == currentRev && worker.lockHp);
        quantum.link(kOffQuantumNetwork, net);
        checkReturn(true);

        // Empty controller storage while loading is distinct from conflicting owners.
        const auto countOffset = kSparseSetStride + offsetof(SparseSetRaw, count);
        predicted.sets.put(countOffset, 0);
        ActiveWorldContext empty{};
        assert(!worker.RefreshWritableWorld(empty) && !worker.writeInvalidated);
        worker.TickOnce([] {});
        assert(!engine.GetSnapshot().writeAllowed);
        predicted.sets.put(countOffset, 1);
        checkReturn(true);

        interrupt();
        assert(worker.pausedSolo.has_value());
        worker.pausedSolo->expiresMs = 0;
        checkReturn(false);
        interrupt();
        const auto pauseSeq = engine.GetSnapshot().lastActionSeq;
        worker.pausedSolo->expiresMs = 0;
        verified.frame.put(kOffFrameVerified, uint8_t{0});
        worker.TickOnce([] {});
        assert(!worker.pausedSolo && engine.GetSnapshot().lastActionSeq > pauseSeq);
        verified.frame.put(kOffFrameVerified, uint8_t{1});
        checkReturn(false);
        interrupt();
        engine.SetAccessMode(AccessMode::ReadOnly);
        engine.SetAccessMode(AccessMode::Default);
        checkReturn(false);
        interrupt();
        verified.frame.put(kOffFrameVerified, uint8_t{0});
        const int savedHandle = session.number(kOffSessionHandleId);
        session.put(kOffSessionHandleId, savedHandle + 1);
        worker.TickOnce([] {});
        verified.frame.put(kOffFrameVerified, uint8_t{1});
        session.put(kOffSessionHandleId, savedHandle);
        checkReturn(false);
        interrupt();
        verified.frame.put(kOffFrameVerified, uint8_t{0});
        session.put(kOffSessionDefinitionType, 2);
        quantum.put(kOffQuantumMode, 0);
        worker.TickOnce([] {});
        verified.frame.put(kOffFrameVerified, uint8_t{1});
        session.put(kOffSessionDefinitionType, 1);
        quantum.put(kOffQuantumMode, 1);
        checkReturn(false);
        interrupt();
        for (auto* f : {&verified, &predicted}) f->hero.put(32 + kOffHeroCharacterRef, 8);
        checkReturn(false);
        interrupt();
        session.put(kOffSessionHandleId, 77);
        checkReturn(false);
        interrupt();
        session.put(kOffSessionState, 5);
        assert(!tick().inWorld);
        session.put(kOffSessionState, kSessionStateRunning);
        checkReturn(false);
        interrupt();
        engine.SetAccessMode(AccessMode::ReadOnly);
        const auto ro = tick();
        assert(!ro.writeAllowed && !ro.lockHp && !ro.qol.losslessFishing && !ro.qol.rareOnlyFishing);
        engine.SetAccessMode(AccessMode::Default);
        checkReturn(false);
        interrupt();
        session.put(kOffSessionDefinitionType, 2);
        quantum.put(kOffQuantumMode, 0);
        net.link(0, view);
        const auto shared = tick();
        assert(shared.coopAvailable && !shared.lockHp && !shared.qol.losslessFishing && !shared.qol.rareOnlyFishing);
        net.link(0, localClass);
        quantum.put(kOffQuantumMode, 1);
        session.put(kOffSessionDefinitionType, 1);
        checkReturn(false);
        std::puts("PASS solo loading recovery keeps toggle intent only for the same uninterrupted identity");
    }

    void soloTeleportAndHeroRecreation() {
        Block globalsV, globalsP;
        verified.frame.link(kOffFrameGlobals, globalsV);
        predicted.frame.link(kOffFrameGlobals, globalsP);
        auto setHeroEntity = [&](FrameFixture& f, EntityRef ref) {
            f.info.put(ref.index * kEntityInfoStride, ref);
            f.masks.put(ref.index * 8, uint64_t{0x1ffe});
            f.lookup.put(ref.index * 2, uint16_t{0});
            f.controllers.put(32 + kOffPlayerCtrlHero, ref);
            for (Block* comp : {&f.hero, &f.health, &f.level, &f.inventory, &f.wallet,
                                &f.equipment, &f.stamina, &f.focus, &f.classes, &f.attribute, &f.stats}) {
                comp->put(0, ref);
            }
        };
        auto enableToggles = [&] {
            const auto solo = tick();
            assert(solo.inWorld && solo.realmWriteAllowed && solo.accessMode == AccessMode::Default);
            TogglePatch patch{};
            patch.lockHp = true;
            patch.qol.emplace().losslessFishing = true;
            assert(engine.SetToggles(solo.worldRevision, patch));
            const auto on = tick();
            assert(on.lockHp && on.qol.losslessFishing);
            assert(engine.RequestSetLevel(solo.worldRevision, 44));
            return solo.worldRevision;
        };

        // 1) Direct Local -> Local hero EntityRef version bump & index change (same characterRef + session):
        // preserves toggles while clearing queued commands and bumping worldRevision.
        const auto rev1 = enableToggles();
        constexpr EntityRef respawnedVer{2, -2147483646};
        setHeroEntity(verified, respawnedVer);
        setHeroEntity(predicted, respawnedVer);
        const auto afterVer = tick();
        assert(afterVer.inWorld && afterVer.realmWriteAllowed && afterVer.worldRevision != rev1);
        assert(afterVer.lockHp && afterVer.qol.losslessFishing);
        assert(worker.commandQueue.empty() && verified.currentLevel() == 11 && predicted.currentLevel() == 11);

        assert(engine.RequestSetLevel(afterVer.worldRevision, 45));
        constexpr EntityRef teleportedIdx{4, -2147483645};
        setHeroEntity(verified, teleportedIdx);
        setHeroEntity(predicted, teleportedIdx);
        const auto afterIdx = tick();
        assert(afterIdx.inWorld && afterIdx.realmWriteAllowed && afterIdx.worldRevision != afterVer.worldRevision);
        assert(afterIdx.lockHp && afterIdx.qol.losslessFishing);
        assert(worker.commandQueue.empty() && verified.currentLevel() == 11 && predicted.currentLevel() == 11);

        // Direct characterRef change on same session must still hard-reset toggles.
        for (auto* f : {&verified, &predicted}) f->hero.put(32 + kOffHeroCharacterRef, 8);
        const auto diffChar = tick();
        assert(diffChar.inWorld && !diffChar.lockHp && !diffChar.qol.losslessFishing);
        for (auto* f : {&verified, &predicted}) f->hero.put(32 + kOffHeroCharacterRef, 7);
        setHeroEntity(verified, localHero);
        setHeroEntity(predicted, localHero);
        assert(tick().inWorld);

        // 2) Solo loading recovery (Unverified and Unavailable) across hero EntityRef recreation.
        const auto revUnv = enableToggles();
        session.put(kOffSessionDefinitionType, 0);
        const auto unvPaused = tick();
        assert(unvPaused.inWorld && !unvPaused.writeAllowed && !unvPaused.lockHp && worker.pausedSolo);
        assert(worker.commandQueue.empty() && unvPaused.worldRevision != revUnv);
        setHeroEntity(verified, respawnedVer);
        setHeroEntity(predicted, respawnedVer);
        assert(!tick().writeAllowed && worker.pausedSolo);
        session.put(kOffSessionDefinitionType, 1);
        const auto unvBack = tick();
        assert(unvBack.inWorld && unvBack.realmWriteAllowed && unvBack.lockHp && unvBack.qol.losslessFishing);
        assert(verified.currentLevel() == 11 && predicted.currentLevel() == 11);

        const auto revUna = enableToggles();
        verified.frame.put(kOffFrameVerified, uint8_t{0});
        for (uint32_t i = 0; i < TrainerEngine::Impl::kMaxTransientGraceTicks + 1; ++i) worker.TickOnce([] {});
        assert(!engine.GetSnapshot().inWorld && !engine.GetSnapshot().lockHp && worker.pausedSolo);
        assert(engine.GetSnapshot().worldRevision != revUna && worker.commandQueue.empty());
        setHeroEntity(verified, teleportedIdx);
        setHeroEntity(predicted, teleportedIdx);
        verified.frame.put(kOffFrameVerified, uint8_t{1});
        const auto unaBack = tick();
        assert(unaBack.inWorld && unaBack.realmWriteAllowed && unaBack.lockHp && unaBack.qol.losslessFishing);

        // 3) PlayerNotInserted (sessionState == Running, insertedPlayer == 0) pauses safely and resumes.
        const auto revPni = enableToggles();
        session.put(kOffSessionInsertedPlayer, uint8_t{0});
        worker.TickOnce([] {});
        const auto pniPaused = engine.GetSnapshot();
        assert(!pniPaused.inWorld && !pniPaused.lockHp && worker.pausedSolo && worker.commandQueue.empty());
        assert(pniPaused.worldRevision != revPni);
        setHeroEntity(verified, localHero);
        setHeroEntity(predicted, localHero);
        session.put(kOffSessionInsertedPlayer, uint8_t{1});
        const auto pniBack = tick();
        assert(pniBack.inWorld && pniBack.lockHp && pniBack.qol.losslessFishing);

        // PlayerNotInserted with handleId change must reject resume.
        enableToggles();
        const int origHandle = session.number(kOffSessionHandleId);
        session.put(kOffSessionInsertedPlayer, uint8_t{0});
        worker.TickOnce([] {});
        assert(worker.pausedSolo.has_value());
        session.put(kOffSessionHandleId, origHandle + 1);
        worker.TickOnce([] {});
        assert(!worker.pausedSolo.has_value());
        session.put(kOffSessionHandleId, origHandle);
        session.put(kOffSessionInsertedPlayer, uint8_t{1});
        assert(!tick().lockHp);

        // 4) Solo HeroMismatch and LocalViewMismatch pause safely and resume on return.
        enableToggles();
        setHeroEntity(verified, respawnedVer);
        // predicted still has localHero -> HeroMismatch
        worker.TickOnce([] {});
        assert(!engine.GetSnapshot().inWorld && !engine.GetSnapshot().lockHp && worker.pausedSolo);
        setHeroEntity(predicted, respawnedVer);
        const auto hmBack = tick();
        assert(hmBack.inWorld && hmBack.lockHp && hmBack.qol.losslessFishing);

        players.link(kOffPlayersLocalPlayerState, localView);
        localView.put(kOffPlayerViewPlayerRef, 1);
        localView.put(kOffPlayerViewHeroEnt, respawnedVer);
        enableToggles();
        setHeroEntity(verified, teleportedIdx);
        setHeroEntity(predicted, teleportedIdx);
        // localView still points to respawnedVer -> LocalViewMismatch
        worker.TickOnce([] {});
        assert(!engine.GetSnapshot().inWorld && !engine.GetSnapshot().lockHp && worker.pausedSolo);
        localView.put(kOffPlayerViewHeroEnt, teleportedIdx);
        const auto lvmBack = tick();
        assert(lvmBack.inWorld && lvmBack.lockHp && lvmBack.qol.losslessFishing);
        players.put(kOffPlayersLocalPlayerState, uintptr_t{0});

        // 5) Mid-tick RefreshWritableWorld catching Local -> Local hero recreation (#34):
        //    must still set writeInvalidated=true, set loadingDuringWrite=true (not unverifiedDuringWrite),
        //    abort the in-flight command, pause toggles cleanly on CommitSnapshot, and resume on the next tick.
        {
            const auto midRev = enableToggles();
            struct MidHook {
                EngineFixture* self;
                int calls = 0;
                bool changeChar = false;
                EntityRef targetHero{};
            } hook{this, 0, false, respawnedVer};
            worker.resolveAttemptHookCtx = &hook;
            worker.resolveAttemptHook = [](void* raw, int) {
                auto* h = static_cast<MidHook*>(raw);
                ++h->calls;
                if (h->calls == 2) {
                    if (h->changeChar) {
                        for (auto* f : {&h->self->verified, &h->self->predicted}) {
                            f->hero.put(32 + kOffHeroCharacterRef, 8);
                        }
                    } else {
                        for (auto* f : {&h->self->verified, &h->self->predicted}) {
                            f->info.put(h->targetHero.index * kEntityInfoStride, h->targetHero);
                            f->masks.put(h->targetHero.index * 8, uint64_t{0x1ffe});
                            f->lookup.put(h->targetHero.index * 2, uint16_t{0});
                            f->controllers.put(32 + kOffPlayerCtrlHero, h->targetHero);
                            for (Block* comp : {&f->hero, &f->health, &f->level, &f->inventory, &f->wallet,
                                                &f->equipment, &f->stamina, &f->focus, &f->classes, &f->attribute, &f->stats}) {
                                comp->put(0, h->targetHero);
                            }
                        }
                    }
                }
            };
            const auto midOut = tick();
            worker.resolveAttemptHook = nullptr;
            worker.resolveAttemptHookCtx = nullptr;
            assert(hook.calls >= 2);
            assert(!midOut.inWorld && midOut.worldRevision != midRev && !midOut.lockHp);
            assert(worker.pausedSolo && worker.commandQueue.empty());
            assert(verified.currentLevel() == 11 && predicted.currentLevel() == 11);
            const auto midResumed = tick();
            assert(midResumed.inWorld && midResumed.realmWriteAllowed && midResumed.lockHp && midResumed.qol.losslessFishing);

            // Contrast: mid-tick characterRef change must NOT set loadingDuringWrite and must hard-reset.
            enableToggles();
            hook.calls = 0;
            hook.changeChar = true;
            worker.resolveAttemptHookCtx = &hook;
            worker.resolveAttemptHook = [](void* raw, int) {
                auto* h = static_cast<MidHook*>(raw);
                ++h->calls;
                if (h->calls == 2) {
                    for (auto* f : {&h->self->verified, &h->self->predicted}) {
                        f->hero.put(32 + kOffHeroCharacterRef, 8);
                    }
                }
            };
            const auto diffOut = tick();
            worker.resolveAttemptHook = nullptr;
            worker.resolveAttemptHookCtx = nullptr;
            assert(hook.calls >= 2);
            assert(!diffOut.inWorld && !diffOut.lockHp && !worker.pausedSolo && worker.commandQueue.empty());
            for (auto* f : {&verified, &predicted}) f->hero.put(32 + kOffHeroCharacterRef, 7);
            setHeroEntity(verified, localHero);
            setHeroEntity(predicted, localHero);
            assert(!tick().lockHp);
        }

        // 6) sessionState == 5 still hard-resets immediately with 0 retries and no pausedSolo.
        enableToggles();
        session.put(kOffSessionState, 5);
        int yields = 0;
        worker.TickOnce([&] { ++yields; });
        assert(yields == 0 && !engine.GetSnapshot().inWorld && !engine.GetSnapshot().lockHp && !worker.pausedSolo);
        session.put(kOffSessionState, kSessionStateRunning);
        assert(!tick().lockHp);
        std::puts("PASS solo Whisper teleport hero recreation, PlayerNotInserted, HeroMismatch and LocalViewMismatch recovery");
    }

    void soloWeather() {
        Block globalsV, globalsP;
        verified.frame.link(kOffFrameGlobals, globalsV);
        predicted.frame.link(kOffFrameGlobals, globalsP);
        for (auto* g : {&globalsV, &globalsP}) {
            g->put(0xADC, uint8_t{1});
            g->put(0xAD0, 12345); // WeatherSeed, directly after the snapshot
            g->put(0xADD, uint8_t{1}); // ProjectSplashActive
        }
        const auto solo = tick();
        assert(solo.weather.writable && solo.weather.dynamicEnabled);
        const auto rev = solo.worldRevision;
        assert(!engine.RequestSetWeatherPreset(rev, -1));
        assert(!engine.RequestSetWeatherPreset(rev, 8));
        assert(!engine.RequestSetWeatherPreset(rev + 1, 6));
        assert(worker.commandQueue.empty());

        // Independent Q16.16 values from the two builds' WeatherPresetData.
        auto check = [&](int32_t id, const wchar_t* zh, const wchar_t* en, std::array<int32_t, 8> raw) {
            assert(engine.RequestSetWeatherPreset(rev, id));
            const auto w = tick().weather;
            assert(!w.dynamicEnabled && w.presetId == id);
            assert(w.presetNameZh == zh && w.presetNameEn == en);
            for (auto* g : {&globalsV, &globalsP}) {
                assert(g->data[0xADC] == 0 && g->data[0xADD] == 1 && g->number(0xAD0) == 12345);
                for (size_t i = 0; i < raw.size(); ++i)
                    assert(g->number(0xAB0 + 4 * i) == raw[i]);
            }
        };
        check(3, L"雷暴", L"Storm",      {65536, 0, 0, 65536, 65536, 65536, 44315, 58982});
        check(6, L"雪天", L"Snow",       {32768, 0, 0, 16384,     0,     0, 44315, 22938});
        check(2, L"小雨", L"Light Rain", {32768, 0, 0, 16384, 65536,     0, 44315, 22938});
        check(7, L"暴雨", L"Heavy Rain", {32768, 0, 0, 49152, 65536,     0, 44315, 22938});
        assert(engine.RequestSetWeatherPreset(rev, 0));
        assert(tick().weather.dynamicEnabled);
        for (auto* g : {&globalsV, &globalsP})
            assert(g->data[0xADC] == 1 && g->number(0xABC) == 49152);

        // Read back natural conditions independently of the last requested preset.
        globalsV.put(0xAC0, 32767);
        assert(tick().weather.presetId == 6);
        globalsV.put(0xAC0, 32768);
        assert(tick().weather.presetId == 7);
        globalsV.put(0xAC0, 0);
        globalsV.put(0xABC, 0);
        assert(tick().weather.presetId == 1);
        for (int32_t id : {1, 4, 5}) {
            assert(engine.RequestSetWeatherPreset(rev, id));
            assert(tick().weather.presetId == id);
        }
        engine.SetAccessMode(AccessMode::ReadOnly);
        const auto ro = tick();
        assert(!ro.weather.writable && !engine.RequestSetWeatherPreset(ro.worldRevision, 7));
        assert(worker.commandQueue.empty());
        std::puts("PASS solo snow, heavy rain, storm and light rain in both frames, weather readback and auto");
    }

    void soloControls() {
        auto setLossless = [&](uint64_t rev, bool on) {
            TogglePatch p{};
            p.qol.emplace().losslessFishing = on;
            return engine.SetToggles(rev, p);
        };
        auto setIgnoreTrait = [&](uint64_t rev, bool on) {
            TogglePatch p{};
            p.qol.emplace().ignoreTraitReqs = on;
            return engine.SetToggles(rev, p);
        };
        auto setRareOnly = [&](uint64_t rev, bool on) {
            TogglePatch p{};
            p.qol.emplace().rareOnlyFishing = on;
            return engine.SetToggles(rev, p);
        };
        Block globalsV, globalsP;
        verified.frame.link(kOffFrameGlobals, globalsV);
        const auto partial = tick();
        assert(partial.realmTime.available && partial.weather.available);
        assert(!partial.realmTime.writable && !partial.weather.writable && !partial.qol.losslessFishingAvailable);
        assert(!setLossless(partial.worldRevision, true));
        predicted.frame.link(kOffFrameGlobals, globalsP);
        globalsP.put(kOffGlobalsRareOnlyFishing, uint8_t{1});
        auto solo = tick();
        assert(solo.realmWriteAllowed && solo.qol.ignoreTraitReqsAvailable);
        TogglePatch mixed{};
        mixed.lockHp = true;
        auto& mixedQol = mixed.qol.emplace();
        mixedQol.losslessFishing = true;
        mixedQol.infinitePoise = true;
        assert(!engine.SetToggles(solo.worldRevision, mixed)); // unsupported poise vetoes the entire request
        const auto rejected = tick();
        assert(!rejected.lockHp && !rejected.qol.losslessFishing && !rejected.qol.infinitePoise);
        assert(globalsV.data[kOffGlobalsLosslessFishing] == 0);
        assert(setIgnoreTrait(solo.worldRevision, true));
        assert(setLossless(solo.worldRevision, true));
        assert(setRareOnly(solo.worldRevision, true));
        const auto on = tick();
        assert(on.qol.ignoreTraitReqs && on.qol.losslessFishing && on.qol.rareOnlyFishing);
        for (auto* block : {&globalsV, &globalsP}) {
            assert(block->data[kOffGlobalsIgnoreTraitReqs] == 1);
            assert(block->data[kOffGlobalsLosslessFishing] == 1);
            assert(block->data[kOffGlobalsRareOnlyFishing] == 1);
        }
        assert(setIgnoreTrait(solo.worldRevision, false));
        assert(setLossless(solo.worldRevision, false));
        assert(setRareOnly(solo.worldRevision, false));
        const auto off = tick();
        assert(!off.qol.ignoreTraitReqs && !off.qol.losslessFishing && !off.qol.rareOnlyFishing);
        for (auto* block : {&globalsV, &globalsP}) {
            assert(block->data[kOffGlobalsIgnoreTraitReqs] == 0);
            assert(block->data[kOffGlobalsLosslessFishing] == 0);
        }
        assert(globalsV.data[kOffGlobalsRareOnlyFishing] == 0);
        assert(globalsP.data[kOffGlobalsRareOnlyFishing] == 1);
        session.put(kOffSessionDefinitionType, 2);
        const auto readOnly = tick();
        assert(!readOnly.writeAllowed && !readOnly.isSoloRealm);
        assert(!readOnly.realmTime.writable && !readOnly.weather.writable && !readOnly.qol.losslessFishingAvailable);
        quantum.put(kOffQuantumMode, 0);
        net.link(0, view);
        const auto shared = tick();
        assert(shared.coopAvailable && shared.writeAllowed && !shared.realmWriteAllowed);
        assert(!shared.isSoloRealm && !shared.realmTime.writable && !shared.weather.writable);
        assert(!shared.qol.ignoreTraitReqsAvailable && !shared.qol.losslessFishingAvailable);
        assert(!setLossless(shared.worldRevision, true));
        assert(!engine.GetSnapshot().lastActionSuccess && !tick().qol.losslessFishing);
        net.link(0, localClass);
        quantum.put(kOffQuantumMode, 1);
        session.put(kOffSessionDefinitionType, 1);
        const auto returned = tick();
        assert(returned.realmWriteAllowed && returned.worldRevision != solo.worldRevision);
        assert(!setLossless(solo.worldRevision, true));
        assert(!engine.RequestSetTimeOfDayHour(solo.worldRevision, 6));
        assert(!engine.RequestSetWeatherPreset(solo.worldRevision, 3));
        assert(!engine.RequestRestockAllVendors(solo.worldRevision));
        assert(worker.commandQueue.empty());
        mixedQol.infinitePoise.reset();
        assert(engine.SetToggles(returned.worldRevision, mixed));
        const auto accepted = engine.GetSnapshot();
        assert(accepted.lockHp && accepted.qol.losslessFishing && accepted.toggleRevision > returned.toggleRevision);
        assert(tick().qol.losslessFishing && globalsV.data[kOffGlobalsLosslessFishing] == 1);
        session.put(kOffSessionDefinitionType, 2);
        const auto disconnected = tick();
        assert(!disconnected.lockHp && !disconnected.qol.losslessFishing);
        assert(globalsV.data[kOffGlobalsLosslessFishing] == 0 && globalsP.data[kOffGlobalsLosslessFishing] == 0);
        std::puts("PASS solo-only capabilities and independent frame restoration after switching off the last control");
    }

    void forgedItemIdentity() {
        worker.compIds.inventory = 5;
        worker.compIds.heroInventory = 6;
        worker.compIds.equipment = 7;
        constexpr int64_t weapon = 3531758029158791863LL;
        constexpr int64_t other = 3950237475393754292LL;
        for (auto* f : {&verified, &predicted}) {
            f->items.put(kOffItemDataGuid, weapon);
            f->items.put(kOffItemCount, uint16_t{1});
            f->items.put(kOffItemHasStats, uint8_t{1});
            f->items.put(itemLayout.hasEnchantment, uint8_t{1});
            f->items.put(kOffItemLevel, uint8_t{12});
        }
        const auto snap = tick();
        assert(snap.bagItems.size() == 1 && snap.bagItems[0].itemGuid == weapon);
        const auto ref = snap.bagItems[0].itemRef;
        assert(!engine.RequestForgeGodRoll(snap.worldRevision + 1, ref, weapon, 25, 2, 1, 0, {}));
        assert(!engine.RequestForgeGodRoll(snap.worldRevision, ref, other, 25, 2, 1, 0, {}));
        assert(worker.commandQueue.empty());
        // The attributes half of a preset must stay untouched when the
        // enchantment table cannot resolve an affix.
        verified.frame.link(kOffFrameArmamentSystem, game);
        worker.itemTables.cachedGame = game.addr();
        worker.itemTables.cachedArmamentSys = game.addr();
        worker.itemTables.ready = true;
        assert(engine.RequestForgeGodRoll(snap.worldRevision, ref, weapon, 25, 2, 1, 0, {{91, 1, 5}}));
        assert(!tick().lastActionSuccess);
        for (auto* f : {&verified, &predicted}) assert(f->items.data[kOffItemLevel] == 12);
        worker.itemTables.enchGuidToId[91] = 12;
        worker.itemTables.enchIdToGuid[12] = 91;
        assert(engine.RequestForgeGodRoll(snap.worldRevision, ref, weapon, 25, 2, 1, 0, {{91, 1, 5}}));
        const auto forged = tick();
        assert(forged.lastActionSuccess && forged.bagItems[0].level == 25);
        assert(forged.bagItems[0].affixCount == 1 && forged.bagItems[0].affixes[0].guid == 91);
        assert(engine.RequestForgeGodRoll(snap.worldRevision, ref, weapon, 27, 2, 1, 0, {}));
        for (auto* f : {&verified, &predicted}) f->items.put(kOffItemDataGuid, other);
        assert(!tick().lastActionSuccess);
        for (auto* f : {&verified, &predicted}) {
            assert(f->items.data[kOffItemLevel] == 25 && f->items.data[itemLayout.enchantCount] == 1);
            f->items.put(kOffItemDataGuid, weapon);
        }
        engine.RequestRefreshBag();
        assert(tick().itemTablesReady);
        // A registry replacement within the reload backoff window must
        // invalidate old small IDs before either display or mutation.
        worker.lastTablesAttemptMs = GetTickCount64();
        verified.frame.link(kOffFrameArmamentSystem, view);
        assert(engine.RequestForgeGodRoll(snap.worldRevision, ref, weapon, 30, 2, 1, 0, {{91, 1, 5}}));
        engine.RequestRefreshBag();
        const auto reloaded = tick();
        assert(!reloaded.lastActionSuccess && !reloaded.itemTablesReady);
        assert(reloaded.bagItems[0].level == 25 && reloaded.bagItems[0].affixes[0].guid == 0);
        verified.entries.put(kOffIl2CppArrData + 0x10, uintptr_t{0});
        engine.RequestRefreshBag();
        const auto unavailable = tick();
        assert(unavailable.bagItems.empty() && unavailable.bagRevision > reloaded.bagRevision);
        assert(!engine.RequestForgeGodRoll(snap.worldRevision, ref, weapon, 25, 2, 1, 0, {}));
        verified.entries.link(kOffIl2CppArrData + 0x10, verified.items);
        assert(tick().bagItems.size() == 1);
        std::puts("PASS forge preflight, stale item handles and changed affix registry during backoff");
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
        initial.layoutTag = kSimBridgeLayout;
        initial.origUpdate = localClass.addr();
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

    void resolveTransientRetry() {
        auto snap = tick();
        assert(snap.inWorld);
        const uint64_t rev = snap.worldRevision;
        const uint64_t bagRev = snap.bagRevision;
        const bool hadBridge = worker.simBridgeInstalled;
        assert(engine.SetLockHp(rev, true));
        assert(engine.RequestSetLevel(rev, 33));
        worker.simBridgeInstalled = true; // Sentinel: must not be torn down on transient retry

        // (a) Single transient FrameFlagsMismatch: retry succeeds, session preserved.
        struct HookCtx {
            EngineFixture* self = nullptr;
            int attempts = 0;
            int mode = 0;
        } ctx{this, 0, 0};
        worker.resolveAttemptHookCtx = &ctx;
        worker.resolveAttemptHook = [](void* raw, int /*attempt*/) {
            auto* c = static_cast<HookCtx*>(raw);
            ++c->attempts;
            if (c->mode == 0) {
                c->self->predicted.frame.put(kOffFrameVerified, uint8_t(c->attempts == 1 ? 1 : 0));
            } else if (c->mode == 1) {
                const uintptr_t target = (c->attempts <= 2)
                    ? c->self->verified.frame.addr()
                    : c->self->predicted.frame.addr();
                c->self->frames.put(kOffFramesPredicted, target);
            } else if (c->mode == 2) {
                c->self->verified.frame.put(kOffFrameVerified, uint8_t(0));
            } else if (c->mode == 3) {
                // Transient DetectAccess read failure (null network ptr on attempts 1..2)
                if (c->attempts <= 2) c->self->quantum.put(kOffQuantumNetwork, uintptr_t{0});
                else c->self->quantum.link(kOffQuantumNetwork, c->self->net);
            } else if (c->mode == 4) {
                // Transient local predictedPlayers multi-bit tear on attempts 1..2
                c->self->predicted.frame.put(kOffFrameActivePlayers, uint32_t(c->attempts <= 2 ? 3 : 1));
            }
        };

        auto afterSingle = tick();
        assert(ctx.attempts >= 2);
        assert(afterSingle.inWorld && afterSingle.worldRevision == rev && afterSingle.bagRevision == bagRev);
        assert(afterSingle.lockHp && afterSingle.level == 33 && worker.simBridgeInstalled);
        assert(afterSingle.traceResolveRetries == 1 && afterSingle.traceResolveFailures == 0);
        assert(std::string(afterSingle.traceLastResolveFailure) == "FrameFlagsMismatch");

        // (a1) RefreshWritableWorld itself must retry transient FrameFlagsMismatch without TransitionTo.
        ctx.attempts = 0;
        ctx.mode = 0;
        ActiveWorldContext refreshed{};
        assert(worker.RefreshWritableWorld(refreshed));
        assert(ctx.attempts == 2 && worker.lockHp && worker.worldRevision == rev && worker.simBridgeInstalled);
        assert(worker.traceResolveRetries == 2);

        // (a2) Two transient FramesInvalid swaps: succeeds on 3rd attempt.
        ctx.attempts = 0;
        ctx.mode = 1;
        auto afterDouble = tick();
        assert(ctx.attempts >= 3);
        assert(afterDouble.inWorld && afterDouble.worldRevision == rev && afterDouble.bagRevision == bagRev);
        assert(afterDouble.lockHp && worker.simBridgeInstalled);
        assert(afterDouble.traceResolveRetries == 4 && afterDouble.traceResolveFailures == 0);
        assert(std::string(afterDouble.traceLastResolveFailure) == "FramesInvalid");

        // (a3) DetectAccess transient read failure -> AccessReadTorn retries without TransitionTo or toggle reset.
        ctx.attempts = 0;
        ctx.mode = 3;
        auto afterAccessReadTorn = tick();
        assert(ctx.attempts >= 3);
        assert(afterAccessReadTorn.inWorld && afterAccessReadTorn.worldRevision == rev && afterAccessReadTorn.lockHp);
        assert(afterAccessReadTorn.isSoloRealm && worker.simBridgeInstalled);
        assert(std::string(afterAccessReadTorn.traceLastResolveFailure) == "AccessReadTorn");

        // (a4) Local predictedPlayers transient multi-bit tear -> AccessReadTorn retries without dropping to Multiplayer.
        ctx.attempts = 0;
        ctx.mode = 4;
        auto afterSoleTear = tick();
        assert(ctx.attempts >= 3);
        assert(afterSoleTear.inWorld && afterSoleTear.worldRevision == rev && afterSoleTear.lockHp);
        assert(afterSoleTear.isSoloRealm && worker.simBridgeInstalled);
        assert(std::string(afterSoleTear.traceLastResolveFailure) == "AccessReadTorn");

        // (b) Exhausted transient FrameFlagsMismatch in Local mode:
        // Graced for up to kMaxTransientGraceTicks (3) consecutive ticks (skips writes, keeps toggles/rev),
        // recovers cleanly if next tick succeeds, and fails closed once consecutive misses exceed grace.
        ctx.attempts = 0;
        ctx.mode = 2;
        assert(engine.RequestSetLevel(rev, 44));
        const uint64_t retriesBeforeGrace = engine.GetSnapshot().traceResolveRetries;
        const uint64_t failuresBeforeGrace = engine.GetSnapshot().traceResolveFailures;
        auto grace1 = tick();
        assert(ctx.attempts == TrainerEngine::Impl::kResolveMaxAttempts);
        assert(grace1.inWorld && grace1.worldRevision == rev && grace1.lockHp && worker.simBridgeInstalled);
        assert(verified.currentLevel() == 33 && predicted.currentLevel() == 33); // write skipped during grace
        assert(grace1.traceResolveRetries == retriesBeforeGrace + static_cast<uint64_t>(TrainerEngine::Impl::kResolveMaxAttempts - 1));
        assert(grace1.traceResolveFailures == failuresBeforeGrace + 1);
        assert(std::string(grace1.traceLastResolveFailure) == "FrameFlagsMismatch");

        // Recover on next tick: consecutiveTransientMisses resets and queued level write completes.
        verified.frame.put(kOffFrameVerified, uint8_t(1));
        worker.resolveAttemptHook = [](void* raw, int) {
            ++static_cast<HookCtx*>(raw)->attempts;
        };
        auto recovered = tick();
        assert(recovered.inWorld && recovered.worldRevision == rev && recovered.lockHp && worker.simBridgeInstalled);
        assert(recovered.level == 44 && verified.currentLevel() == 44);

        // Exceeding kMaxTransientGraceTicks (4th consecutive exhausted tick) must fail closed.
        worker.resolveAttemptHook = [](void* raw, int) {
            auto* c = static_cast<HookCtx*>(raw);
            ++c->attempts;
            c->self->verified.frame.put(kOffFrameVerified, uint8_t(0));
        };
        assert(engine.RequestSetLevel(rev, 50));
        for (uint32_t g = 0; g < TrainerEngine::Impl::kMaxTransientGraceTicks; ++g) {
            ctx.attempts = 0;
            auto gr = tick();
            assert(ctx.attempts == TrainerEngine::Impl::kResolveMaxAttempts);
            assert(gr.inWorld && gr.worldRevision == rev && gr.lockHp && worker.simBridgeInstalled);
            assert(verified.currentLevel() == 44);
        }
        ctx.attempts = 0;
        auto afterExhausted = tick();
        assert(ctx.attempts == TrainerEngine::Impl::kResolveMaxAttempts);
        assert(!afterExhausted.inWorld && afterExhausted.worldRevision != rev);
        assert(!afterExhausted.lockHp && worker.commandQueue.empty() && !worker.simBridgeInstalled);
        assert(verified.currentLevel() == 44 && predicted.currentLevel() == 44);
        assert(std::string(afterExhausted.traceLastResolveFailure) == "FrameFlagsMismatch");

        // Restore valid frame and re-enter world for definite-exit checks.
        verified.frame.put(kOffFrameVerified, uint8_t(1));
        worker.resolveAttemptHook = [](void* raw, int) {
            ++static_cast<HookCtx*>(raw)->attempts;
        };
        auto reentered = tick();
        assert(reentered.inWorld);

        // (c) Definite exits must fail closed immediately with zero retries.
        auto expectImmediateExit = [&](auto mutate, auto restore, const char* expectedReason) {
            const uint64_t r = engine.GetSnapshot().worldRevision;
            assert(engine.SetLockHp(r, true));
            assert(engine.RequestSetLevel(r, 55));
            const uint64_t prevRetries = engine.GetSnapshot().traceResolveRetries;
            const uint64_t prevFailures = engine.GetSnapshot().traceResolveFailures;
            ctx.attempts = 0;
            mutate();
            auto out = tick();
            assert(ctx.attempts == 1);
            assert(!out.inWorld && out.worldRevision != r);
            assert(!out.lockHp && worker.commandQueue.empty());
            assert(out.traceResolveRetries == prevRetries && out.traceResolveFailures == prevFailures + 1);
            assert(std::string(out.traceLastResolveFailure) == expectedReason);
            restore();
            assert(tick().inWorld);
        };
        expectImmediateExit(
            [&] { session.put(kOffSessionState, 5); },
            [&] { session.put(kOffSessionState, kSessionStateRunning); },
            "SessionNotRunning");
        expectImmediateExit(
            [&] { handler.put(kOffSessionHandlerBoundHandle, uintptr_t{0}); },
            [&] { handler.link(kOffSessionHandlerBoundHandle, session); },
            "SessionUnavailable");

        // (c2) PlayerNotInserted (sessionState == Running, insertedPlayer == 0) is a
        // loading-transient failure: retries, fails closed with 0 multi-tick write-grace,
        // pauses solo toggles cleanly, and resumes on return.
        {
            const uint64_t r = engine.GetSnapshot().worldRevision;
            assert(engine.SetLockHp(r, true));
            assert(engine.RequestSetLevel(r, 55));
            const uint64_t prevRetries = engine.GetSnapshot().traceResolveRetries;
            const uint64_t prevFailures = engine.GetSnapshot().traceResolveFailures;
            ctx.attempts = 0;
            session.put(kOffSessionInsertedPlayer, uint8_t(0));
            auto out = tick();
            assert(ctx.attempts == TrainerEngine::Impl::kResolveMaxAttempts);
            assert(!out.inWorld && out.worldRevision != r);
            assert(!out.lockHp && worker.commandQueue.empty() && worker.pausedSolo);
            assert(out.traceResolveRetries == prevRetries + static_cast<uint64_t>(TrainerEngine::Impl::kResolveMaxAttempts - 1));
            assert(out.traceResolveFailures == prevFailures + 1);
            assert(std::string(out.traceLastResolveFailure) == "PlayerNotInserted");
            session.put(kOffSessionInsertedPlayer, uint8_t(1));
            auto resumed = tick();
            assert(resumed.inWorld && resumed.lockHp && worker.commandQueue.empty());
            assert(engine.SetLockHp(resumed.worldRevision, false));
            assert(!tick().lockHp);
        }

        // Verify classification invariants for recheck, access-torn & loading-pause branches.
        assert(TrainerEngine::Impl::IsTransientWorldResolveFailure(
            TrainerEngine::Impl::WorldResolveFailure::PlayerNotInserted));
        assert(!TrainerEngine::Impl::IsSoloGraceableFailure(
            TrainerEngine::Impl::WorldResolveFailure::PlayerNotInserted));
        assert(TrainerEngine::Impl::IsSoloLoadingPauseFailure(
            TrainerEngine::Impl::WorldResolveFailure::PlayerNotInserted));
        assert(TrainerEngine::Impl::IsSoloLoadingPauseFailure(
            TrainerEngine::Impl::WorldResolveFailure::HeroMismatch));
        assert(TrainerEngine::Impl::IsSoloLoadingPauseFailure(
            TrainerEngine::Impl::WorldResolveFailure::LocalViewMismatch));
        assert(!TrainerEngine::Impl::IsSoloLoadingPauseFailure(
            TrainerEngine::Impl::WorldResolveFailure::SessionNotRunning));
        assert(!TrainerEngine::Impl::IsSoloLoadingPauseFailure(
            TrainerEngine::Impl::WorldResolveFailure::PlayerLinkMismatch));
        assert(!TrainerEngine::Impl::IsSoloLoadingPauseFailure(
            TrainerEngine::Impl::WorldResolveFailure::SessionChanged));
        assert(TrainerEngine::Impl::IsTransientWorldResolveFailure(
            TrainerEngine::Impl::WorldResolveFailure::RecheckFramesChanged));
        assert(TrainerEngine::Impl::IsTransientWorldResolveFailure(
            TrainerEngine::Impl::WorldResolveFailure::AccessReadTorn));
        assert(TrainerEngine::Impl::IsSoloGraceableFailure(
            TrainerEngine::Impl::WorldResolveFailure::AccessReadTorn));
        assert(!TrainerEngine::Impl::IsTransientWorldResolveFailure(
            TrainerEngine::Impl::WorldResolveFailure::SessionChanged));

        worker.resolveAttemptHook = nullptr;
        worker.resolveAttemptHookCtx = nullptr;
        worker.simBridgeInstalled = hadBridge;
        std::puts("PASS ResolveActiveWorld transient retries, AccessReadTorn, grace window, exhausted fail-closed and definite exits");
    }

    void potentialAffixCapAndSockets() {
        auto solo = tick();
        assert(solo.inWorld && solo.writeAllowed && solo.realmWriteAllowed);
        worker.compIds.inventory = 5;
        worker.compIds.heroInventory = 6;
        worker.compIds.equipment = 7;

        // Real Open Beta GUIDs from item_catalog.cpp:
        // - 3 regular (enchType=0)
        // - 1 class trait (enchType=6 in catalog, rawType=1 in game)
        // - 1 plagued curse (enchType=2, rawType=2)
        // - 1 unknown GUID not in catalog (runtime rawType=1)
        constexpr int64_t kItemMayhem   = 1803458902118588703LL; // Non-unique Greatsword (usesPotential=true)
        constexpr int64_t kReg1         = 2322257165694503480LL; // enchType=0
        constexpr int64_t kReg2         = 1497191308546585326LL; // enchType=0
        constexpr int64_t kReg3         = 1454564697787309264LL; // enchType=0
        constexpr int64_t kReg4         = 3492237639222721057LL; // enchType=0
        constexpr int64_t kClassTrait   = 6976721160919060LL;    // enchType=6 (rawType=1)
        constexpr int64_t kCurse        = 2059140138951548617LL; // enchType=2 (or fallback rawType=2)
        constexpr int64_t kUnknownBuff  = 987654321098765432LL;  // absent from static catalog

        // Verify static fallback excludes enchType=6 (Class Trait).
        assert(CountsTowardPotentialAffixCap(kReg1));
        assert(!CountsTowardPotentialAffixCap(kClassTrait));
        assert(IsPurpleAffixStaticFallback(kClassTrait));

        // Populate RuntimeItemTables (also caching authoritative rawTypes).
        verified.frame.link(kOffFrameArmamentSystem, game);
        worker.itemTables.Reset();
        worker.itemTables.cachedGame = game.addr();
        worker.itemTables.cachedArmamentSys = game.addr();
        worker.itemTables.ready = true;
        worker.lastTablesAttemptMs = GetTickCount64();
        auto addEnch = [&](uint16_t sid, int64_t guid, int32_t rawType, bool storeRawType) {
            worker.itemTables.enchIdToGuid[sid] = guid;
            worker.itemTables.enchGuidToId[guid] = sid;
            if (storeRawType) {
                worker.itemTables.enchIdToRawType[sid] = rawType;
                worker.itemTables.enchGuidToRawType[guid] = rawType;
            }
        };
        addEnch(1, kReg1, 0, true);
        addEnch(2, kReg2, 0, true);
        addEnch(3, kReg3, 0, true);
        addEnch(4, kReg4, 0, true);
        addEnch(5, kClassTrait, 1, false); // test static fallback for ui=6 without rawType first!
        addEnch(6, kCurse, 2, true);
        addEnch(7, kUnknownBuff, 1, true); // unknown GUID, authoritative runtime rawType=1

        // Helper to seed an item in both frames' inventory slot 0.
        auto seedItem = [&](uint8_t rarity, uint8_t potSlots, std::initializer_list<uint16_t> sids) {
            for (auto* f : {&verified, &predicted}) {
                std::memset(f->items.data, 0, itemLayout.stride);
                f->items.put(kOffItemRef, ItemRefHandle{1, 1});
                f->items.put(kOffItemDataGuid, kItemMayhem);
                f->items.put(kOffItemCreationLevel, uint8_t(40));
                f->items.put(kOffItemLevel, uint8_t(40));
                f->items.put(kOffItemRarity, rarity);
                f->items.put(kOffItemCount, uint16_t(1));
                f->items.put(itemLayout.hasEnchantment, uint8_t(1));
                f->items.put(itemLayout.potentialGemSlots, potSlots);
                f->items.put(itemLayout.enchantCount, static_cast<uint8_t>(sids.size()));
                size_t idx = 0;
                for (uint16_t sid : sids) {
                    RawEnchantment raw{};
                    raw.exaltStacks = 1;
                    raw.level = 10;
                    raw.smallRefId = sid;
                    f->items.put(itemLayout.enchantments + idx * sizeof(RawEnchantment), raw);
                    ++idx;
                }
            }
        };

        // Case 1: 3 regular + 1 class trait (ui=6) + 1 curse (raw=2) -> nonPurple == 3 -> 1 gem slot allowed!
        seedItem(2, 0, {1, 2, 3, 5, 6});
        std::vector<uint8_t> rawSlot(verified.items.data, verified.items.data + itemLayout.stride);
        assert(CountNonPurpleAffixesInRawSlot(itemLayout, rawSlot, worker.itemTables) == 3);

        // EditBagItemStats(potentialGemSlots=1) must write 1 without clamping.
        ActiveWorldContext w{};
        assert(worker.RefreshWritableWorld(w));
        EditItemStatsRequest req1{};
        req1.itemRef = {1, 1};
        req1.expectedGuid = kItemMayhem;
        req1.setPotentialGemSlots = true;
        req1.potentialGemSlots = 1;
        worker.ExecuteEditBagItemStats(w, req1);
        assert(verified.items.data[itemLayout.potentialGemSlots] == 1);
        assert(predicted.items.data[itemLayout.potentialGemSlots] == 1);

        // EditBagItemStats(potentialGemSlots=2) must clamp to 1 (4 - 3 = 1).
        EditItemStatsRequest req2 = req1;
        req2.potentialGemSlots = 2;
        worker.ExecuteEditBagItemStats(w, req2);
        assert(verified.items.data[itemLayout.potentialGemSlots] == 1);
        assert(predicted.items.data[itemLayout.potentialGemSlots] == 1);

        // Case 2: 4 regular + 1 class trait (ui=6) + 1 curse = 6 affixes -> accepted & potentialGemSlots clamped to 0.
        EditItemAffixesRequest affixReq{};
        affixReq.itemRef = {1, 1};
        affixReq.expectedGuid = kItemMayhem;
        affixReq.autoUpgradeRarity = true;
        affixReq.affixes = {
            {kReg1, 3, 10}, {kReg2, 3, 10}, {kReg3, 3, 10}, {kReg4, 3, 10},
            {kClassTrait, 0, 10}, {kCurse, 0, 10}
        };
        worker.ExecuteSetBagItemAffixes(w, affixReq);
        assert(verified.items.data[itemLayout.enchantCount] == 6);
        assert(predicted.items.data[itemLayout.enchantCount] == 6);
        assert(verified.items.data[itemLayout.potentialGemSlots] == 0);
        assert(verified.items.data[kOffItemRarity] == 2);

        // Case 3: Unknown GUID (not in catalog) with runtime enchIdToRawType == 1 does NOT count toward cap.
        assert(CountsTowardPotentialAffixCap(kUnknownBuff)); // static fallback conservatively true
        assert(!CountsTowardPotentialAffixCapRuntime(7, kUnknownBuff, worker.itemTables));
        assert(IsPurpleAffixRuntime(7, kUnknownBuff, worker.itemTables));
        seedItem(2, 0, {1, 2, 3, 7});
        rawSlot.assign(verified.items.data, verified.items.data + itemLayout.stride);
        assert(CountNonPurpleAffixesInRawSlot(itemLayout, rawSlot, worker.itemTables) == 3);

        // Adding the fourth regular affix may reclaim an empty socket. Reject
        // the entire edit if a gem was inserted after the draft was opened.
        CustomizeGearRequest promote{};
        promote.mode = "edit";
        promote.itemRef = {1, 1};
        promote.expectedGuid = kItemMayhem;
        promote.setPotentialGemSlots = promote.setRarity = promote.setAffixes = true;
        promote.potentialGemSlots = 0;
        promote.rarity = 2;
        promote.affixes = affixReq.affixes;
        seedItem(1, 1, {1, 2, 3});
        for (auto* f : {&verified, &predicted}) f->items.put(itemLayout.gemCount, uint8_t(1));
        assert(!worker.ApplyCustomizeGearToRef(w, promote.itemRef, kItemMayhem, promote, false));
        for (auto* f : {&verified, &predicted}) {
            assert(f->items.data[kOffItemRarity] == 1 && f->items.data[itemLayout.enchantCount] == 3);
            assert(f->items.data[itemLayout.potentialGemSlots] == 1 && f->items.data[itemLayout.gemCount] == 1);
        }
        for (uint8_t color : {1, 2}) {
            seedItem(color, 0, {1, 2, 3, 4});
            promote.setRarity = color == 1;
            promote.setPotentialGemSlots = false;
            assert(worker.ApplyCustomizeGearToRef(w, promote.itemRef, kItemMayhem, promote, false));
            for (auto* f : {&verified, &predicted}) {
                assert(f->items.data[kOffItemRarity] == 2 && f->items.data[itemLayout.enchantCount] == 6);
            }
            const auto updated = tick();
            assert(updated.bagItems.size() == 1 && updated.bagItems[0].affixCount == 6);
            assert(updated.bagItems[0].affixes[4].guid == kClassTrait && updated.bagItems[0].affixes[5].guid == kCurse);
        }

        // A plain gathering tool starts without an enchantment component.
        // Apply the same request that the Forge emits for the first affix.
        constexpr int64_t pickaxe = 4493727730268945488LL, toolDamage = 4071462994323852596LL;
        const auto pickCaps = QueryItemCapabilities(pickaxe, ItemCat::Tool);
        assert(pickCaps.isEnchantable && pickCaps.hasStatsAndDurability && pickCaps.maxSafeForcedRarity == 2);
        assert(!pickCaps.isStackable && !pickCaps.usesPotential && !pickCaps.canHaveSockets && !pickCaps.canAddFusionLinks);
        assert(QueryItemCapabilities(3281884552852974859LL, ItemCat::Tool).maxSafeForcedRarity == 1); // Rod
        assert(!QueryItemCapabilities(749825899546659772LL, ItemCat::Tool).isEnchantable); // Hoe
        assert(!QueryItemCapabilities(0, ItemCat::Tool).isEnchantable);
        addEnch(10, toolDamage, 0, true);
        CustomizeGearRequest tool{};
        tool.mode = "edit";
        tool.itemRef = {1, 1};
        tool.expectedGuid = pickaxe;
        tool.setRarity = tool.setAffixes = true;
        tool.rarity = 1;
        tool.affixes = {{toolDamage, 0, 10}};
        seedItem(0, 0, {});
        for (auto* f : {&verified, &predicted}) {
            f->items.put(kOffItemDataGuid, pickaxe);
            f->items.put(itemLayout.hasEnchantment, uint8_t(0));
            f->items.put(itemLayout.gemCount, uint8_t(3)); // unused bytes must be reset
        }
        assert(worker.ApplyCustomizeGearToRef(w, tool.itemRef, pickaxe, tool, false));
        for (auto* f : {&verified, &predicted}) {
            assert(f->items.data[kOffItemRarity] == 1 && f->items.data[itemLayout.hasEnchantment] == 1);
            assert(f->items.data[itemLayout.enchantCount] == 1 && f->items.data[itemLayout.gemCount] == 0);
            RawEnchantment first{};
            std::memcpy(&first, f->items.data + itemLayout.enchantments, sizeof(first));
            assert(first.smallRefId == 10 && first.level == 10);
        }

        // Preserve the actual roll on edits, including copies from older
        // builds whose rarity differs from today's template.
        for (uint8_t rarity = 0; rarity < std::size(fixedRings); ++rarity) {
            const auto id = fixedRings[rarity];
            const auto other = uint8_t((rarity + 1) % std::size(fixedRings));
            const auto source = fixedRings[other];
            auto seedRing = [&](int64_t guid, uint8_t color) {
                seedItem(color, 0, {1});
                for (auto* f : {&verified, &predicted}) f->items.put(kOffItemDataGuid, guid);
            };
            auto checkRing = [&](uint8_t color) {
                for (auto* f : {&verified, &predicted}) {
                    assert(ReadSlot<int64_t>(f->items.data, kOffItemDataGuid) == id);
                    assert(f->items.data[kOffItemRarity] == color);
                    assert(f->items.data[itemLayout.enchantCount] == 1);
                    assert(ReadSlot<RawEnchantment>(f->items.data, itemLayout.enchantments).smallRefId == 1);
                }
            };
            CustomizeGearRequest fixed{};
            fixed.itemRef = {1, 1};
            fixed.targetGuid = id;
            fixed.setRarity = false;
            fixed.level = 38;
            fixed.mode = "edit";
            for (const auto color : {rarity, other}) {
                seedRing(id, color);
                assert(worker.ApplyCustomizeGearToRef(w, fixed.itemRef, id, fixed, false));
                checkRing(color);
                assert(verified.items.data[kOffItemLevel] == fixed.level);
            }
            fixed.mode = "grant_and_forge";
            seedRing(id, other);
            assert(worker.ApplyCustomizeGearToRef(w, fixed.itemRef, id, fixed, false));
            checkRing(rarity);
            fixed.mode = "transform";
            seedRing(source, other);
            assert(worker.ApplyCustomizeGearToRef(w, fixed.itemRef, source, fixed, true));
            checkRing(rarity);
            seedRing(source, other);
            TransformItemRequest swap{};
            swap.itemRef = fixed.itemRef;
            swap.expectedGuid = source;
            swap.targetGuid = id;
            worker.ExecuteTransformBagItem(w, swap);
            checkRing(rarity);
        }
        std::puts("PASS Fixed Common/Magic/Plagued/Unique rolls on edit, grant and transform");

        // Falling Sky uses one base socket plus extras, even when the nullable
        // enchantment component needs to be initialized by this same edit.
        constexpr int64_t fallingSky = 3044636054273618990LL;
        CustomizeGearRequest forge{};
        forge.mode = "edit";
        forge.itemRef = {1, 1};
        forge.expectedGuid = fallingSky;
        forge.rarity = 3;
        forge.setExtraGemSlots = true;
        forge.extraGemSlots = 2;
        forge.setAffixes = true;
        forge.affixes = {{kReg1, 0, 10}};
        for (uint8_t hasEnch : {1, 0}) {
            seedItem(3, 0, {});
            for (auto* f : {&verified, &predicted}) {
                f->items.put(kOffItemDataGuid, fallingSky);
                f->items.put(itemLayout.hasEnchantment, hasEnch);
            }
            assert(worker.ApplyCustomizeGearToRef(w, forge.itemRef, fallingSky, forge, false));
            for (auto* f : {&verified, &predicted}) {
                assert(f->items.data[itemLayout.hasEnchantment] == 1);
                assert(f->items.data[itemLayout.enchantCount] == 1);
                assert(f->items.data[itemLayout.potentialGemSlots] == 0);
                assert(f->items.data[itemLayout.extraGemSlots] == 2);
            }
        }
        // Reject a shrink with too many gems without partially applying it.
        worker.itemTables.gemGuidToId[1001] = 1;
        worker.itemTables.gemGuidToId[1002] = 2;
        forge.extraGemSlots = 0;
        forge.setGems = true;
        forge.gems = {{1001, kReg1}, {1002, kReg2}};
        assert(!worker.ApplyCustomizeGearToRef(w, forge.itemRef, fallingSky, forge, false));
        assert(verified.items.data[itemLayout.extraGemSlots] == 2 && predicted.items.data[itemLayout.extraGemSlots] == 2);

        // Midnight Blade: 2 ordinary sockets + 1 automatic link. The two
        // Potential bytes must not be needed to activate the first pair.
        constexpr int64_t midnightBlade = 3220022798894100568LL;
        constexpr int64_t amethyst = 2248649211323206320LL, ruby = 4477757756196945340LL;
        constexpr int64_t amethystEnch = 1792526894503115817LL, rubyEnch = 677874019925330239LL;
        addEnch(8, amethystEnch, 0, true);
        addEnch(9, rubyEnch, 0, true);
        worker.itemTables.gemGuidToId[amethyst] = 3;
        worker.itemTables.gemGuidToId[ruby] = 4;
        worker.itemTables.gemIdToGuid[3] = amethyst;
        worker.itemTables.gemIdToGuid[4] = ruby;
        constexpr int64_t innate[] = {1758728209324592189LL, 678290240872653236LL, 691658876148210236LL};
        for (uint16_t i = 0; i < 3; ++i) addEnch(11 + i, innate[i], 3, true);
        seedItem(3, 0, {11, 12, 13});
        for (auto* f : {&verified, &predicted}) f->items.put(kOffItemDataGuid, midnightBlade);
        forge.expectedGuid = midnightBlade;
        forge.setAffixes = false;
        forge.setGems = false;
        forge.extraGemSlots = 1;
        assert(worker.ApplyCustomizeGearToRef(w, forge.itemRef, midnightBlade, forge, false));
        const auto emptyPair = tick();
        assert(emptyPair.bagItems.size() == 1 && emptyPair.bagItems[0].itemGuid == midnightBlade);
        assert(emptyPair.bagItems[0].gemCount == 0 && emptyPair.bagItems[0].fusionLinks == 1);
        forge.setGems = true;
        forge.gems = {{amethyst, amethystEnch, 10}, {ruby, rubyEnch, 10}};
        for (uint8_t extras : {1, 2, 3}) {
            forge.extraGemSlots = extras;
            assert(worker.ApplyCustomizeGearToRef(w, forge.itemRef, midnightBlade, forge, false));
            for (auto* f : {&verified, &predicted}) {
                assert(f->items.data[itemLayout.extraGemSlots] == extras);
                assert(f->items.data[itemLayout.potentialFusionLinks] == 0);
                assert(f->items.data[itemLayout.potentialGemSlots] == 0);
                assert(f->items.data[itemLayout.gemCount] == 2 && f->items.data[itemLayout.enchantCount] == 3);
            }
            const auto updated = tick();
            assert(updated.bagItems.size() == 1);
            const auto& item = updated.bagItems[0];
            assert(item.extraGemSlots == extras && item.fusionLinks == 1 && item.rarity == 3);
            assert(item.gems[0].gemGuid == amethyst && item.gems[1].gemGuid == ruby);
            assert(item.gems[0].enchantment.guid == amethystEnch && item.gems[1].enchantment.guid == rubyEnch);
        }
        // Add three regular effects to a linked pair with three innate effects.
        // No quality, socket or gem fields are sent by the native Forge.
        auto extend = forge;
        extend.setRarity = extend.setExtraGemSlots = extend.setGems = false;
        extend.setAffixes = true;
        extend.affixes = {{innate[0], 1, 10}, {innate[1], 1, 10}, {innate[2], 1, 10},
                          {kReg1, 0, 8}, {kReg2, 0, 7}, {kReg3, 0, 6}};
        assert(worker.ApplyCustomizeGearToRef(w, extend.itemRef, midnightBlade, extend, false));
        const auto six = tick();
        assert(six.bagItems.size() == 1);
        const auto& blade = six.bagItems[0];
        assert(blade.rarity == 3 && blade.affixCount == 6 && blade.extraGemSlots == 3);
        assert(blade.fusionLinks == 1 && blade.gemCount == 2);
        assert(blade.gems[0].gemGuid == amethyst && blade.gems[1].gemGuid == ruby);
        for (size_t i = 0; i < extend.affixes.size(); ++i) {
            assert(blade.affixes[i].guid == extend.affixes[i].guid && blade.affixes[i].level == extend.affixes[i].level);
            assert(blade.affixes[i].exaltStacks == extend.affixes[i].exaltStacks);
        }
        std::puts("PASS Forge six-affix readback for Magic, Plagued and linked Unique equipment");
        forge.extraGemSlots = 0;
        forge.setGems = false;
        assert(!worker.ApplyCustomizeGearToRef(w, forge.itemRef, midnightBlade, forge, false));
        forge.setGems = true;
        forge.gems.clear();
        assert(worker.ApplyCustomizeGearToRef(w, forge.itemRef, midnightBlade, forge, false));
        const auto single = tick();
        assert(single.bagItems.size() == 1 && single.bagItems[0].fusionLinks == 0);
        // Inventory editor, without an existing enchantment component. Ignore
        // stale bytes in its missing value when checking for occupied sockets.
        for (auto* f : {&verified, &predicted}) {
            f->items.put(itemLayout.hasEnchantment, uint8_t(0));
            f->items.put(itemLayout.gemCount, uint8_t(4));
        }
        EditItemStatsRequest extra{};
        extra.itemRef = forge.itemRef;
        extra.expectedGuid = midnightBlade;
        extra.setExtraGemSlots = true;
        extra.extraGemSlots = 1;
        worker.ExecuteEditBagItemStats(w, extra);
        for (auto* f : {&verified, &predicted}) {
            assert(f->items.data[itemLayout.hasEnchantment] == 1 && f->items.data[itemLayout.gemCount] == 0);
            assert(f->items.data[itemLayout.extraGemSlots] == 1 && f->items.data[itemLayout.potentialFusionLinks] == 0);
        }
        assert(EffectiveFusionLinks(FindCatalogItemByGuid(midnightBlade), 0, 2) == 0);
        assert(EffectiveFusionLinks(FindCatalogItemByGuid(3000207142235992474LL), 1, 0) == 1); // Shield
        assert(EffectiveFusionLinks(FindCatalogItemByGuid(121817498378425601LL), 1, 2) == 0); // Ring
        assert(EffectiveFusionLinks(FindCatalogItemByGuid(21730459505635335LL), 1, 2) == 0); // Trinket
        assert(EffectiveFusionLinks(FindCatalogItemByGuid(kItemMayhem), 0, 2) == 2);
        std::puts("PASS Unique 2+1 socket edit, two-frame gem pair, automatic link readback and shrink");

        // Restore fixture inventory slot 0 and compIds.
        worker.itemTables.Reset();
        worker.compIds.inventory = worker.compIds.heroInventory = worker.compIds.equipment = 0;
        std::puts("PASS Bug 2 potential affix cap (ui=6 class trait, 6-affix purple gear, runtime rawType=1)");
    }

    void coreUnlockAndParry() {
        auto solo = tick();
        assert(solo.inWorld && solo.writeAllowed);
        const uint64_t rev = solo.worldRevision;

        // Core Unlock All rejects stale revision and non-writable/read-only state.
        assert(!engine.RequestUnlockAllCerimCores(rev + 1));
        assert(worker.commandQueue.empty());

        refs.put(0x20, 2); // Another player controls the entity -> Waiting/ReadOnly
        auto noWrite = tick();
        assert(!noWrite.writeAllowed);
        assert(!engine.RequestUnlockAllCerimCores(noWrite.worldRevision));
        assert(worker.commandQueue.empty());

        refs.put(0x20, 1);
        auto backSolo = tick();
        assert(backSolo.inWorld && backSolo.writeAllowed && backSolo.realmWriteAllowed);
        const uint64_t r = backSolo.worldRevision;

        // Parry window multiplier clamping, NaN rejection, solo gating, and session reset.
        {
            SrwExclusiveLock lk(worker.snapshotLock);
            worker.snapshot.qol.parryWindowAvailable = true;
        }
        TogglePatch nanPatch{};
        nanPatch.qol.emplace().parryWindowMultiplier = std::numeric_limits<float>::quiet_NaN();
        assert(!engine.SetToggles(r, nanPatch));

        TogglePatch hiPatch{};
        hiPatch.qol.emplace().parryWindowMultiplier = 5.0f;
        assert(engine.SetToggles(r, hiPatch));
        assert(std::fabs(worker.qolParryWindowMult.load() - 3.0f) < 0.001f);

        TogglePatch loPatch{};
        loPatch.qol.emplace().parryWindowMultiplier = 0.25f;
        assert(engine.SetToggles(r, loPatch));
        assert(std::fabs(worker.qolParryWindowMult.load() - 1.0f) < 0.001f);

        TogglePatch midPatch{};
        midPatch.qol.emplace().parryWindowMultiplier = 2.25f;
        assert(engine.SetToggles(r, midPatch));
        assert(std::fabs(worker.qolParryWindowMult.load() - 2.25f) < 0.001f);

        // Switching to shared/co-op realm resets parry multiplier back to 1.0x and rejects changes.
        session.put(0x2b4, 2);
        auto online = tick();
        assert(online.worldRevision != r);
        assert(std::fabs(worker.qolParryWindowMult.load() - 1.0f) < 0.001f);
        assert(!online.qol.parryWindowAvailable);
        assert(!engine.SetToggles(online.worldRevision, midPatch));
        assert(std::fabs(worker.qolParryWindowMult.load() - 1.0f) < 0.001f);

        session.put(0x2b4, 1);
        assert(tick().realmWriteAllowed);
        std::puts("PASS Cerim core unlock validation and parry window clamp/reset");
    }

    void accessModeOverrides() {
        Block globalsV, globalsP;
        verified.frame.link(kOffFrameGlobals, globalsV);
        predicted.frame.link(kOffFrameGlobals, globalsP);

        // EngineFixture starts in a solo local realm.
        auto solo = tick();
        assert(solo.inWorld && solo.writeAllowed && solo.realmWriteAllowed);
        assert(solo.accessMode == AccessMode::Default && !solo.riskModeActive && !solo.readOnlyForced);

        // Force ReadOnly in solo: blocks writes, clears active toggles, bumps worldRevision.
        assert(engine.SetLockHp(solo.worldRevision, true));
        engine.SetAccessMode(AccessMode::ReadOnly);
        auto ro = tick();
        assert(ro.worldRevision != solo.worldRevision);
        assert(ro.readOnlyForced && !ro.riskModeActive && ro.accessMode == AccessMode::ReadOnly);
        assert(!ro.writeAllowed && !ro.realmWriteAllowed && !ro.isSoloRealm && !ro.coopAvailable);
        assert(!ro.lockHp);
        assert(!engine.SetLockHp(ro.worldRevision, true));
        assert(!engine.RequestSetLevel(ro.worldRevision, 20));

        // Switch to a multiplayer/shared realm (read-only by default).
        engine.SetAccessMode(AccessMode::Default);
        session.put(0x2b4, 2);
        auto mp = tick();
        assert(mp.inWorld && !mp.writeAllowed && !mp.realmWriteAllowed && !mp.riskModeActive);

        // Enable RiskAll: unlocks hero & realm edits, clears coopAvailable, bumps worldRevision.
        engine.SetAccessMode(AccessMode::RiskAll);
        auto risk = tick();
        assert(risk.worldRevision != mp.worldRevision);
        assert(risk.riskModeActive && !risk.readOnlyForced && risk.accessMode == AccessMode::RiskAll);
        assert(risk.writeAllowed && risk.realmWriteAllowed && risk.isSoloRealm && !risk.coopAvailable);
        assert(engine.SetLockHp(risk.worldRevision, true));
        assert(engine.SetFreeUpgrades(risk.worldRevision, true));
        TogglePatch qolPatch{};
        qolPatch.qol.emplace().ignoreTraitReqs = true;
        assert(engine.SetToggles(risk.worldRevision, qolPatch));
        assert(engine.RequestSetTimeOfDayHour(risk.worldRevision, 12.0f));
        assert(engine.RequestRestockAllVendors(risk.worldRevision));

        // Restoring Default re-locks the multiplayer realm and clears risk flags.
        engine.SetAccessMode(AccessMode::Default);
        auto back = tick();
        assert(back.worldRevision != risk.worldRevision);
        assert(back.accessMode == AccessMode::Default && !back.riskModeActive && !back.readOnlyForced);
        assert(!back.writeAllowed && !back.realmWriteAllowed);

        // Unlike the unverified session above, this is a recognized co-op transport.
        // Exercise the queued changes and check both frame images.
        quantum.put(kOffQuantumMode, 0);
        net.link(0, view);
        const auto shared = tick();
        assert(shared.coopAvailable && !shared.realmWriteAllowed);
        engine.SetAccessMode(AccessMode::RiskAll);
        const auto online = tick();
        assert(worker.activeAccess == WorldAccess::Coop && online.riskModeActive && online.realmWriteAllowed);
        assert(online.realmTime.writable && online.weather.writable && online.qol.ignoreTraitReqsAvailable);
        assert(engine.RequestSetTimeOfDayHour(online.worldRevision, 12.0f));
        assert(engine.RequestSetWeatherEnabled(online.worldRevision, true));
        assert(engine.SetToggles(online.worldRevision, qolPatch));
        assert(tick().lastActionSuccess);
        for (auto* globals : {&globalsV, &globalsP}) {
            assert(ReadSlot<int64_t>(globals->data, kOffGlobalsPersistentClock + kOffClockGameTimeBase)
                   == 12 * kDotNetTicksPerHour);
            assert(globals->data[kOffGlobalsWeatherState + kOffWeatherEnabled] == 1);
            assert(globals->data[kOffGlobalsIgnoreTraitReqs] == 1);
        }
        engine.SetAccessMode(AccessMode::Default);
        assert(!tick().realmWriteAllowed);
        assert(!engine.RequestSetTimeOfDayHour(online.worldRevision, 8.0f));
        assert(!globalsV.data[kOffGlobalsIgnoreTraitReqs] && !globalsP.data[kOffGlobalsIgnoreTraitReqs]);
        std::puts("PASS AccessMode ReadOnly/RiskAll/Default overrides and lifecycle");
    }
};
}

#include "session_commands.hpp"

static void CheckCoopTrace() {
    auto countCommas = [](const std::string& row) {
        return std::count(row.begin(), row.end(), ',');
    };
    nrfw::CoopTrace trace;
    nrfw::LiveSnapshot s{};
    assert(trace.Sample(s, 0).empty());
    s.connected = s.inWorld = s.writeAllowed = true;
    s.worldRevision = 23;
    s.lastActionMessage = L"PrivateName";
    s.hp = 55;
    s.maxHp = 100;
    assert(trace.Sample(s, 100).empty()); // Solo
    s.coopAvailable = true;
    s.localPlayer = 1;
    s.playerCount = 2;
    s.combat.simTick = 104;
    auto worldRow = trace.Sample(s, 200);
    assert(worldRow.starts_with("world,1,1,2,104,55.00,100.00,off,off,"));
    assert(countCommas(worldRow) == 16);
    assert(trace.Sample(s, 250).empty());
    s.lockHp = true;
    s.pendingToggleMask = 1;
    assert(trace.Sample(s, 300).find(",pending,off,") != std::string::npos);
    s.pendingToggleMask = 0;
    s.hp = 100;
    assert(trace.Sample(s, 315).find(",100.00,100.00,local,off,") != std::string::npos);
    s.hp = 55;
    assert(trace.Sample(s, 330).find(",55.00,100.00,local,off,") != std::string::npos);
    s.playerCount = 1;
    assert(trace.Sample(s, 345).starts_with("sample,1,1,1,"));
    s.traceResolveRetries = 2;
    s.traceLastResolveFailure = "FrameFlagsMismatch";
    auto retryRow = trace.Sample(s, 350);
    assert(countCommas(retryRow) == 16 && retryRow.ends_with(",2,0,FrameFlagsMismatch"));
    s.worldRevision++;
    auto changed = trace.Sample(s, 360);
    assert(changed.starts_with("world,2,") && changed.find("PrivateName") == std::string::npos);
    s.inWorld = false;
    s.traceResolveFailures = 1;
    s.traceLastResolveFailure = "SessionNotRunning";
    auto leaveRow = trace.Sample(s, 380);
    assert(leaveRow.starts_with("leave,2,") && countCommas(leaveRow) == 16);
    assert(leaveRow.ends_with(",2,1,SessionNotRunning"));
    assert(trace.Sample(s, 390).empty());
    std::puts("PASS local trace: co-op only, pending vs local, HP changes, membership, retries and session boundaries");
}

static void CheckSimBridgeRestockAndLoadoutStub() {
    using namespace nrfw;
    struct FakeCallCapture {
        int restockCount = 0;
        uintptr_t restockFrame = 0;
        uintptr_t restockMi = 0;
        int loadoutCount = 0;
        struct Rec {
            uint64_t rcx, rdx, r8, r9, a4, a5, a6, a7;
        } recs[8]{};
    };
    static FakeCallCapture gCap{};
    gCap = {};

    auto fnRestock = +[](uintptr_t f, uintptr_t mi) {
        ++gCap.restockCount;
        gCap.restockFrame = f;
        gCap.restockMi = mi;
    };
    auto fnLoadout7 = +[](uint64_t rcx, uint64_t rdx, uint64_t r8, uint64_t r9,
                          uint64_t a4, uint64_t a5, uint64_t a6, uint64_t a7) {
        if (gCap.loadoutCount < 8) {
            gCap.recs[gCap.loadoutCount++] = {rcx, rdx, r8, r9, a4, a5, a6, a7};
        }
    };
    auto fnOrig = +[](void*, void*, void*) {};

    const auto stub = BuildSimBridgeStub();
    assert(!stub.empty() && stub.size() <= kSimBridgeCodeSz);
    auto* page = static_cast<uint8_t*>(VirtualAlloc(
        nullptr, kSimBridgeAllocSz, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    assert(page != nullptr);
    std::memset(page, 0xCC, kSimBridgeCodeSz);
    std::memcpy(page, stub.data(), stub.size());
    std::memset(page + kSimBridgePageSz, 0, kSimBridgeDataSz);

    auto& mb = *reinterpret_cast<SimBridgeMailbox*>(page + kSimBridgePageSz);
    mb.magic = kSimBridgeMagic;
    mb.stubVersion = kSimBridgeVersion;
    mb.layoutTag = kSimBridgeLayout;
    mb.origUpdate = reinterpret_cast<uintptr_t>(fnOrig);
    mb.fnForceRestockVendors = reinterpret_cast<uintptr_t>(fnRestock);
    mb.miForceRestockVendors = 0x1122334455667788ULL;
    mb.loadoutFns[kLoadoutFnChangeEquipment] = reinterpret_cast<uintptr_t>(fnLoadout7);
    mb.loadoutFns[kLoadoutFnSetAttributeCoreAtSlot] = reinterpret_cast<uintptr_t>(fnLoadout7);

    // Construct a minimal Verified Frame with 1 live heroEntity {index=1, version=INT32_MIN+7}
    alignas(8) uint8_t fakeFrame[0x400]{};
    EntityRef info[4]{};
    const EntityRef validHero{1, INT32_MIN + 7};
    info[2] = validHero; // index 1 -> slot 1*16 bytes = 2 EntityRefs
    fakeFrame[kOffFrameVerified] = 1;
    const int32_t cap = 2;
    const uintptr_t pInfo = reinterpret_cast<uintptr_t>(info);
    std::memcpy(fakeFrame + 0x94, &cap, sizeof(cap));
    std::memcpy(fakeFrame + 0xA0, &pInfo, sizeof(pInfo));

    using HookFn = void (*)(void*, void*, void*);
    auto hook = reinterpret_cast<HookFn>(page);

    // Bug 3 (a): heroEntity == 0 reproduces kSimResInvalidEnt (-5) and never calls restock.
    mb.op = kSimOpForceRestockAllVendors;
    mb.heroEntity = 0;
    mb.resultCode = 0;
    mb.pendingSeq = 1;
    hook(nullptr, fakeFrame, nullptr);
    assert(mb.handledSeq == 1 && mb.resultCode == kSimResInvalidEnt && gCap.restockCount == 0);

    // Bug 3 (b): valid heroEntity calls fnForceRestockVendors(frame, mi) once and returns kSimResOk (1).
    std::memcpy(&mb.heroEntity, &validHero, sizeof(validHero));
    mb.resultCode = 0;
    mb.pendingSeq = 2;
    hook(nullptr, fakeFrame, nullptr);
    assert(mb.handledSeq == 2 && mb.resultCode == kSimResOk && gCap.restockCount == 1);
    assert(gCap.restockFrame == reinterpret_cast<uintptr_t>(fakeFrame));
    assert(gCap.restockMi == 0x1122334455667788ULL);

    // P2: kSimOpLoadoutBatch packs 3 entries (2 valid + 1 out-of-range fnIdx skipped).
    mb.op = kSimOpLoadoutBatch;
    mb.count = 3;
    std::memset(mb.recipeGuids, 0, sizeof(mb.recipeGuids));
    // Entry 0: ChangeEquipment(f, slot=9, makeCurrent=1, hero, itemRef, mode=3, force=0, mi=0)
    uint64_t heroRaw = 0;
    std::memcpy(&heroRaw, &validHero, sizeof(heroRaw));
    mb.recipeGuids[0] = kLoadoutFnChangeEquipment;
    mb.recipeGuids[1] = 9;
    mb.recipeGuids[2] = 1;
    mb.recipeGuids[3] = static_cast<int64_t>(heroRaw);
    mb.recipeGuids[4] = 0x0000000100000064LL; // itemRef
    mb.recipeGuids[5] = 3;
    mb.recipeGuids[6] = 0;
    mb.recipeGuids[7] = 0;
    // Entry 1: SetAttributeCoreAtSlot(f, hero, slot=2, coreGuid)
    mb.recipeGuids[8]  = kLoadoutFnSetAttributeCoreAtSlot;
    mb.recipeGuids[9]  = static_cast<int64_t>(heroRaw);
    mb.recipeGuids[10] = 2;
    mb.recipeGuids[11] = 310001000000000009LL;
    // Entry 2: out-of-range fnIdx=9 -> safely skipped
    mb.recipeGuids[16] = 9;
    mb.resultCode = 0;
    mb.pendingSeq = 3;
    hook(nullptr, fakeFrame, nullptr);
    assert(mb.handledSeq == 3 && mb.resultCode == kSimResOk && mb.recipeProcessedCount == 2);
    assert(gCap.loadoutCount == 2);
    assert(gCap.recs[0].rcx == reinterpret_cast<uintptr_t>(fakeFrame));
    assert(gCap.recs[0].rdx == 9 && gCap.recs[0].r8 == 1 && gCap.recs[0].r9 == heroRaw);
    assert(gCap.recs[0].a4 == 0x0000000100000064ULL && gCap.recs[0].a5 == 3 && gCap.recs[0].a6 == 0 && gCap.recs[0].a7 == 0);
    assert(gCap.recs[1].rcx == reinterpret_cast<uintptr_t>(fakeFrame));
    assert(gCap.recs[1].rdx == heroRaw && gCap.recs[1].r8 == 2 && gCap.recs[1].r9 == 310001000000000009ULL);

    VirtualFree(page, 0, MEM_RELEASE);
    std::puts("PASS SimBridge stub kSimOpForceRestockAllVendors (Bug 3) & kSimOpLoadoutBatch (P2)");
}

static void CheckLoadoutStoreMatchingAndDemo() {
    using namespace nrfw;
    // 1) Atomic loadouts.json save/load/rename/delete with 64-bit GUID decimal strings.
    wchar_t tmpDir[MAX_PATH]{};
    assert(GetTempPathW(MAX_PATH, tmpDir) > 0);
    const std::wstring testPath = std::wstring(tmpDir) + L"nrfw_test_loadouts_" +
        std::to_wstring(GetCurrentProcessId()) + L".json";
    DeleteFileW(testPath.c_str());

    LiveSnapshot demo = BuildDemoSnapshot(0, false);
    assert(demo.loadoutsAvailable && !demo.inCombat);
    LoadoutPreset p1 = CaptureLoadoutFromSnapshot(demo, L"圣骑主力", "paladin_main", true);
    assert(p1.equipment.size() == kLoadoutCoreEquipSlots.size());
    assert(p1.cores[0] == 310001000000000001LL);
    assert(p1.utilityRunes[0] == 744077238790708544LL);
    assert(p1.classTraits[0] == 6976721160919060LL);

    std::string savedId;
    assert(SaveLoadout(p1, &savedId, testPath) && savedId == "paladin_main");
    auto loaded = LoadLoadouts(testPath);
    assert(loaded.size() == 1 && loaded[0].id == "paladin_main" && loaded[0].name == L"圣骑主力");
    assert(loaded[0].cores == p1.cores && loaded[0].utilityRunes == p1.utilityRunes && loaded[0].classTraits == p1.classTraits);
    assert(loaded[0].equipment.size() == p1.equipment.size());
    for (size_t i = 0; i < p1.equipment.size(); ++i) {
        assert(loaded[0].equipment[i].slot == p1.equipment[i].slot);
        assert(loaded[0].equipment[i].empty == p1.equipment[i].empty);
        assert(loaded[0].equipment[i].itemGuid == p1.equipment[i].itemGuid);
        assert(loaded[0].equipment[i].affixSig == p1.equipment[i].affixSig);
    }
    assert(RenameLoadout("paladin_main", L"圣骑终局", testPath));
    loaded = LoadLoadouts(testPath);
    assert(loaded.size() == 1 && loaded[0].name == L"圣骑终局");
    assert(DeleteLoadout("paladin_main", testPath));
    assert(LoadLoadouts(testPath).empty());
    DeleteFileW(testPath.c_str());

    // 2) 3-tier bag item matching fallback + no duplicate binding.
    std::vector<BagItemSnapshot> bag(4);
    bag[0].slotIndex = 0; bag[0].itemRef = {10, 1}; bag[0].itemGuid = 1803458902118588703LL;
    bag[0].level = 30; bag[0].rarity = 2; bag[0].affixCount = 1; bag[0].affixes[0] = {111LL, 1, 1, 5};
    bag[1].slotIndex = 1; bag[1].itemRef = {20, 2}; bag[1].itemGuid = 1803458902118588703LL;
    bag[1].level = 40; bag[1].rarity = 2; bag[1].affixCount = 1; bag[1].affixes[0] = {222LL, 2, 3, 10};
    bag[2].slotIndex = 2; bag[2].itemRef = {30, 3}; bag[2].itemGuid = 1803458902118588703LL;
    bag[2].level = 40; bag[2].rarity = 2; bag[2].affixCount = 1; bag[2].affixes[0] = {333LL, 3, 3, 10};
    bag[3].slotIndex = 3; bag[3].itemRef = {40, 4}; bag[3].itemGuid = 4058128398977305389LL;
    bag[3].level = 35; bag[3].rarity = 3;

    LoadoutEquipmentSlot target{};
    target.slot = 9;
    target.empty = false;
    target.itemRef = {10, 1};
    target.itemGuid = 1803458902118588703LL;
    target.level = 30;
    target.rarity = 2;
    target.affixSig = ComputeBagItemAffixSignature(bag[0]);

    std::vector<ItemRefHandle> used;
    // Tier 1: exact itemRef + itemGuid
    auto m1 = MatchLoadoutItemInBag(target, bag.data(), bag.size(), used);
    assert(m1.tier == LoadoutMatchTier::ExactRef && m1.resolvedRef == ItemRefHandle({10, 1}));

    // Tier 2: itemRef changed (relog), exact guid+rarity+level+affixSig picks bag[1] (222) over bag[2] (333)
    target.itemRef = {999, 9};
    target.level = 40;
    target.affixSig = ComputeBagItemAffixSignature(bag[1]);
    auto m2 = MatchLoadoutItemInBag(target, bag.data(), bag.size(), used);
    assert(m2.tier == LoadoutMatchTier::ExactRoll && m2.resolvedRef == ItemRefHandle({20, 2}));

    // Tier 3: affixSig changed too -> fallback to highest level unclaimed item (bag[2] lv40 over bag[0] lv30)
    used.push_back(m2.resolvedRef);
    target.affixSig = 0xDEADBEEFULL;
    auto m3 = MatchLoadoutItemInBag(target, bag.data(), bag.size(), used);
    assert(m3.tier == LoadoutMatchTier::FallbackBestLv && m3.resolvedRef == ItemRefHandle({30, 3}));

    // Missing item returns None
    target.itemGuid = 777777777777777777LL;
    auto m4 = MatchLoadoutItemInBag(target, bag.data(), bag.size(), used);
    assert(m4.tier == LoadoutMatchTier::None);

    // 3) Demo mode RequestApplyLoadout updates demoSnap cleanly.
    TrainerEngine demoEngine;
    demoEngine.SetDemoMode(true);
    demoEngine.impl_->running.store(true);
    demoEngine.impl_->TickDemoOnce();
    const LiveSnapshot before = demoEngine.GetSnapshot();
    assert(before.demoMode && before.loadoutsAvailable && before.worldRevision > 0);

    LoadoutPreset alt = CaptureLoadoutFromSnapshot(before, L"暗影双匕", "shadow_dagger", true);
    alt.boundClassId = 15; // Assassin
    alt.activeHandIndex = 1;
    alt.cores = {990001LL, 990002LL, 0LL, 0LL, 0LL, 0LL};
    alt.utilityRunes = {880001LL, 0LL, 0LL, 0LL, 0LL, 0LL, 0LL, 0LL};
    alt.classTraits = {770001LL, 770002LL, 0LL, 0LL, 0LL, 0LL};
    // Swap RightHand1 (slot 9) to Braided Anelaces (bag index 8)
    for (auto& eq : alt.equipment) {
        if (eq.slot == 9) {
            eq.empty = false;
            eq.itemRef = before.bagItems[8].itemRef;
            eq.itemGuid = before.bagItems[8].itemGuid;
            eq.level = before.bagItems[8].level;
            eq.rarity = before.bagItems[8].rarity;
            eq.affixSig = ComputeBagItemAffixSignature(before.bagItems[8]);
        }
    }
    assert(demoEngine.RequestApplyLoadout(before.worldRevision, alt));
    demoEngine.impl_->TickDemoOnce();
    const LiveSnapshot after = demoEngine.GetSnapshot();
    assert(after.activeClassId == 15 && after.activeHandIndex == 1);
    assert(after.equippedCores == alt.cores);
    assert(after.utilityRunes == alt.utilityRunes);
    assert(after.classTraits == alt.classTraits);
    bool foundDaggerEquipped = false;
    for (const auto& it : after.bagItems) {
        if (it.itemGuid == before.bagItems[8].itemGuid && it.equipped && it.equipSlotIndex == 9) {
            foundDaggerEquipped = true;
        }
    }
    assert(foundDaggerEquipped);
    demoEngine.impl_->running.store(false);
    std::puts("PASS loadout_store atomic JSON, 3-tier bag fallback matching, and demo RequestApplyLoadout");
}

void checkDemo() {
    nrfw::TrainerEngine engine;
    engine.SetDemoMode(true);
    auto& worker = *engine.impl_;
    worker.running = true;
    worker.TickDemoOnce();
    const auto demo = engine.GetSnapshot();
    assert(demo.demoMode && demo.writeAllowed && demo.realmWriteAllowed && demo.isSoloRealm);
    assert(demo.bagRevision && demo.shortcutsRevision);
    assert(!worker.proc.IsAttached());
    assert(engine.RequestSetLevel(demo.worldRevision, 23));
    assert(engine.SetLockHp(demo.worldRevision, true));
    assert(engine.SetFreeUpgrades(demo.worldRevision, true));
    assert(engine.RequestUnlockAllScribeRecipes(demo.worldRevision));
    worker.TickDemoOnce();
    const auto updated = engine.GetSnapshot();
    assert(updated.level == 23 && updated.lockHp && updated.freeUpgrades);
    assert(!updated.pendingToggleMask && !updated.unlockRecipesInFlight);
    assert(!updated.bagItems.empty());
    {
        const auto& targetItem = updated.bagItems[0];
        const uint64_t prevBagRev = updated.bagRevision;
        nrfw::EditItemStatsRequest es{};
        es.itemRef = targetItem.itemRef;
        es.expectedGuid = targetItem.itemGuid;
        es.setLevel = true;
        es.level = 16;
        es.repairDurability = true;
        assert(engine.RequestEditBagItemStats(updated.worldRevision, es));
        worker.TickDemoOnce();
        const auto edited = engine.GetSnapshot();
        assert(edited.bagRevision > prevBagRev && !edited.bagItems.empty());
        assert(edited.bagItems[0].level == 16);
    }
    assert(!worker.proc.IsAttached());
    for (uint8_t rarity = 0; rarity < std::size(nrfw::fixedRings); ++rarity) {
        nrfw::CustomizeGearRequest req{};
        req.mode = "grant_and_forge";
        req.targetGuid = nrfw::fixedRings[rarity];
        req.setRarity = false;
        assert(engine.RequestCustomizeGear(demo.worldRevision, req));
        worker.TickDemoOnce();
        const auto bag = engine.GetSnapshot().bagItems;
        assert(bag.size() == demo.bagItems.size() + rarity + 1);
        const auto& ring = bag[bag.size() - 1];
        assert(ring.itemGuid == req.targetGuid && ring.rarity == rarity);
    }
    engine.Stop();
    std::puts("PASS demo controls and snapshot revisions work without a game session");
}

void CheckNewFeaturesRiskLockAndDemo() {
    using namespace nrfw;
    // 1) Solo vs Co-op vs ReadOnly vs RiskAll gating for CleansePestilence, gatherDropMultiplier,
    //    expMultiplier, and insightMultiplier.
    auto fx = std::make_unique<EngineFixture>();
    auto solo = fx->tick();
    assert(solo.inWorld && solo.writeAllowed && solo.realmWriteAllowed);
    {
        SrwExclusiveLock lk(fx->worker.snapshotLock);
        fx->worker.snapshot.qol.gatherDropAvailable = true;
        fx->worker.snapshot.qol.expMultiplierAvailable = true;
        fx->worker.snapshot.qol.insightMultiplierAvailable = true;
    }

    // Stale revision rejected for all new controls
    assert(!fx->engine.RequestCleansePestilence(solo.worldRevision + 1));
    {
        TogglePatch p{};
        p.qol.emplace().gatherDropMultiplier = 3;
        assert(!fx->engine.SetToggles(solo.worldRevision + 1, p));
    }

    // Solo accepts gatherDropMultiplier (clamped 1..10), expMultiplier & insightMultiplier (clamped 1..10), and CleansePestilence
    {
        TogglePatch p{};
        auto& q = p.qol.emplace();
        q.gatherDropMultiplier = 99;
        q.expMultiplier = 25.0f;
        q.insightMultiplier = 3.5f;
        assert(fx->engine.SetToggles(solo.worldRevision, p));
        assert(fx->worker.qolGatherDropMult.load() == kMaxGatherDropMultiplier);
        assert(std::fabs(fx->worker.qolExpMult.load() - kMaxExpMultiplier) < 0.001f);
        assert(std::fabs(fx->worker.qolInsightMult.load() - 3.5f) < 0.001f);
    }
    assert(fx->engine.RequestCleansePestilence(solo.worldRevision));
    {
        SrwExclusiveLock lk(fx->worker.commandLock);
        fx->worker.commandQueue.clear();
    }

    // NaN rejected for expMultiplier / insightMultiplier
    {
        TogglePatch nanExp{};
        nanExp.qol.emplace().expMultiplier = std::numeric_limits<float>::quiet_NaN();
        assert(!fx->engine.SetToggles(solo.worldRevision, nanExp));
        TogglePatch nanIns{};
        nanIns.qol.emplace().insightMultiplier = std::numeric_limits<float>::quiet_NaN();
        assert(!fx->engine.SetToggles(solo.worldRevision, nanIns));
    }

    // Switch to recognized co-op transport (Default mode):
    //   - CleansePestilence & gatherDropMultiplier (realm-wide) are REJECTED
    //   - expMultiplier & insightMultiplier (personal local hero) are ALLOWED
    //   - Mixed realm + personal patch is atomically REJECTED without mutating personal multipliers
    fx->session.put(0x2b4, 2); // shared realm
    fx->quantum.put(0x90, 0);  // live online mode
    fx->net.link(0, fx->view); // recognized co-op transport
    fx->worker.localNetworkClass = fx->localClass.addr();
    auto online = fx->tick();
    assert(online.coopAvailable && online.writeAllowed && !online.realmWriteAllowed);
    assert(!fx->engine.RequestCleansePestilence(online.worldRevision));
    {
        TogglePatch realmOnly{};
        realmOnly.qol.emplace().gatherDropMultiplier = 2;
        assert(!fx->engine.SetToggles(online.worldRevision, realmOnly));
    }
    {
        {
            SrwExclusiveLock lk(fx->worker.snapshotLock);
            fx->worker.snapshot.qol.expMultiplierAvailable = true;
            fx->worker.snapshot.qol.insightMultiplierAvailable = true;
            fx->worker.snapshot.qol.gatherDropAvailable = false;
        }
        TogglePatch mixed{};
        mixed.qol.emplace().gatherDropMultiplier = 3;
        mixed.qol->expMultiplier = 4.0f;
        assert(!fx->engine.SetToggles(online.worldRevision, mixed));
        assert(std::fabs(fx->worker.qolExpMult.load() - 1.0f) < 0.001f);

        TogglePatch personal{};
        personal.qol.emplace().expMultiplier = 2.5f;
        personal.qol->insightMultiplier = 5.0f;
        assert(fx->engine.SetToggles(online.worldRevision, personal));
        assert(std::fabs(fx->worker.qolExpMult.load() - 2.5f) < 0.001f);
        assert(std::fabs(fx->worker.qolInsightMult.load() - 5.0f) < 0.001f);
    }

    // RiskAll unlocks realm-wide CleansePestilence & gatherDropMultiplier on shared realm
    fx->engine.SetAccessMode(AccessMode::RiskAll);
    auto risk = fx->tick();
    assert(risk.realmWriteAllowed && risk.riskModeActive);
    {
        SrwExclusiveLock lk(fx->worker.snapshotLock);
        fx->worker.snapshot.qol.gatherDropAvailable = true;
    }
    assert(fx->engine.RequestCleansePestilence(risk.worldRevision));
    {
        TogglePatch p{};
        p.qol.emplace().gatherDropMultiplier = 5;
        assert(fx->engine.SetToggles(risk.worldRevision, p));
        assert(fx->worker.qolGatherDropMult.load() == 5);
    }

    // NIT 5: Leaving RiskAll -> Default on non-Local (Coop) IMMEDIATELY zeroes realmRevision before worker tick!
    fx->engine.SetAccessMode(AccessMode::Default);
    assert(!fx->engine.RequestCleansePestilence(risk.worldRevision));
    {
        TogglePatch realmPatch{};
        realmPatch.qol.emplace().gatherDropMultiplier = 2;
        assert(!fx->engine.SetToggles(risk.worldRevision, realmPatch));
        // Personal multiplier on Coop stays allowed in Default.
        TogglePatch personalPatch{};
        personalPatch.qol.emplace().expMultiplier = 2.0f;
        assert(fx->engine.SetToggles(risk.worldRevision, personalPatch));
    }
    fx->tick();

    // M3: Unverified and Multiplayer sessions block personal multipliers in Default, UNLOCK them in RiskAll,
    // and NIT 5 immediately revokes both realm + personal admission on RiskAll -> Default!
    fx->session.put(kOffSessionDefinitionType, 0); // Unverified
    fx->quantum.put(0x90, 1);
    fx->net.link(0, fx->localClass);
    fx->worker.compIds.stats = 12;
    auto unvDef = fx->tick();
    assert(fx->worker.activeAccess == WorldAccess::Unverified);
    assert(!unvDef.writeAllowed && !unvDef.qol.expMultiplierAvailable && !unvDef.qol.insightMultiplierAvailable);
    fx->engine.SetAccessMode(AccessMode::RiskAll);
    auto unvRisk = fx->tick();
    assert(unvRisk.writeAllowed && unvRisk.realmWriteAllowed);
    assert(unvRisk.qol.expMultiplierAvailable && unvRisk.qol.insightMultiplierAvailable);
    fx->engine.SetAccessMode(AccessMode::Default);
    assert(!fx->engine.RequestCleansePestilence(unvRisk.worldRevision));
    {
        TogglePatch p{};
        p.qol.emplace().expMultiplier = 3.0f;
        assert(!fx->engine.SetToggles(unvRisk.worldRevision, p));
    }
    fx->tick();

    // Also test WorldAccess::Multiplayer (type==2 with mode==1 local transport) in Default vs RiskAll!
    fx->session.put(0x2b4, 2);
    fx->quantum.put(0x90, 1);
    fx->net.link(0, fx->localClass);
    auto mp2Def = fx->tick();
    assert(fx->worker.activeAccess == WorldAccess::Multiplayer);
    assert(!mp2Def.writeAllowed && !mp2Def.qol.expMultiplierAvailable && !mp2Def.qol.insightMultiplierAvailable);
    fx->engine.SetAccessMode(AccessMode::RiskAll);
    auto mp2Risk = fx->tick();
    assert(mp2Risk.writeAllowed && mp2Risk.realmWriteAllowed);
    assert(mp2Risk.qol.expMultiplierAvailable && mp2Risk.qol.insightMultiplierAvailable);
    fx->engine.SetAccessMode(AccessMode::Default);
    assert(!fx->engine.RequestCleansePestilence(mp2Risk.worldRevision));
    {
        TogglePatch p{};
        p.qol.emplace().insightMultiplier = 2.0f;
        assert(!fx->engine.SetToggles(mp2Risk.worldRevision, p));
    }
    fx->quantum.put(0x90, 0);
    fx->net.link(0, fx->view);
    fx->tick();

    // M2: ReadActiveOutbreakCount returns true with outCount==0 when ActivityAttachments sparse set count==0.
    {
        auto fxZero = std::make_unique<EngineFixture>();
        constexpr int kActId = 13;
        fxZero->verified.frame.put(kOffFrameSparseSetsLength, 14);
        SparseSetRaw emptyAct{};
        emptyAct.componentId = kActId;
        emptyAct.componentStride = 0x70;
        emptyAct.count = 0;
        emptyAct.denseBlockArray = 0;
        fxZero->verified.sets.put(kActId * kSparseSetStride, emptyAct);
        fxZero->worker.compIds.activityAttachments = kActId;
        bool ver = false, pred = false;
        ActiveWorldContext w{};
        assert(fxZero->worker.ResolveActiveWorld(w, ver, pred));
        int32_t activeCount = 99;
        assert(fxZero->worker.ReadActiveOutbreakCount(w, activeCount));
        assert(activeCount == 0);
    }

    // C4: ApplyGatherDropMultiplier two-phase validation & mid-loop write-failure rollback + catalog checks.
    static_assert(kResourceLootSourceCount == 49u, "Expected 49 Build 37081 resource LootSources");
    static_assert(IsResourceLootSourceGuid(1147639769189290294LL), "horseshoeCrabLootSourceData must be whitelisted");
    static_assert(IsResourceLootSourceGuid(4555293537027968619LL), "copperOreLootSourceData must be whitelisted");
    static_assert(!IsResourceLootSourceGuid(0LL) && !IsResourceLootSourceGuid(201659223859094910LL),
                  "Non-resource LootSources must not be whitelisted");
    {
        auto fxG = std::make_unique<EngineFixture>();
        auto soloW = fxG->tick();
        (void)soloW;
        ActiveWorldContext w{};
        bool ver = false, pred = false;
        assert(fxG->worker.ResolveActiveWorld(w, ver, pred));

        struct IntPair { int32_t minVal; int32_t maxVal; };
        IntPair t0{1, 2}, t1{2, 4}, t2{3, 5};
        // 1) Pass 1 validation rejects mid-loop mismatch BEFORE mutating t0 or t1!
        fxG->worker.gatherLootTargets = {
            {reinterpret_cast<uintptr_t>(&t0), 1, 2, 1, 2},
            {reinterpret_cast<uintptr_t>(&t1), 2, 4, 2, 4},
            {reinterpret_cast<uintptr_t>(&t2), 3, 5, 3, 5},
        };
        fxG->worker.gatherLootTargetsResolved = true;
        fxG->worker.gatherLootAppliedMult = 1;
        t2.minVal = 9; // corrupted/reloaded target #2
        fxG->worker.qolGatherDropMult.store(3);
        fxG->worker.ApplyGatherDropMultiplier(w, true);
        assert(t0.minVal == 1 && t0.maxVal == 2); // t0 MUST remain untouched!
        assert(t1.minVal == 2 && t1.maxVal == 4); // t1 MUST remain untouched!
        assert(!fxG->worker.gatherLootTargetsResolved && fxG->worker.gatherLootTargets.empty());
        assert(fxG->worker.gatherLootAppliedMult == 1);

        // 2) Pass 2 rollback when WriteProcessMemory fails mid-loop (target #2 on PAGE_READONLY page)!
        auto* roPage = static_cast<IntPair*>(VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        assert(roPage != nullptr);
        roPage[0] = {3, 5};
        DWORD oldProt = 0;
        assert(VirtualProtect(roPage, 4096, PAGE_READONLY, &oldProt));
        t0 = {1, 2};
        t1 = {2, 4};
        fxG->worker.gatherLootTargets = {
            {reinterpret_cast<uintptr_t>(&t0), 1, 2, 1, 2},
            {reinterpret_cast<uintptr_t>(&t1), 2, 4, 2, 4},
            {reinterpret_cast<uintptr_t>(&roPage[0]), 3, 5, 3, 5},
        };
        fxG->worker.gatherLootTargetsResolved = true;
        fxG->worker.gatherLootAppliedMult = 1;
        fxG->worker.qolGatherDropMult.store(4);
        fxG->worker.ApplyGatherDropMultiplier(w, true);
        assert(t0.minVal == 1 && t0.maxVal == 2); // rolled back!
        assert(t1.minVal == 2 && t1.maxVal == 4); // rolled back!
        assert(!fxG->worker.gatherLootTargetsResolved && fxG->worker.gatherLootTargets.empty());
        assert(fxG->worker.gatherLootAppliedMult == 1);
        VirtualFree(roPage, 0, MEM_RELEASE);
    }

    // Restore recognized co-op transport before ReadOnly block
    fx->net.link(0, fx->view);

    // ReadOnly blocks EVERYTHING and resets all multipliers to 1x
    fx->engine.SetAccessMode(AccessMode::ReadOnly);
    auto ro = fx->tick();
    assert(!ro.writeAllowed && !ro.realmWriteAllowed);
    assert(fx->worker.qolGatherDropMult.load() == 1);
    assert(std::fabs(fx->worker.qolExpMult.load() - 1.0f) < 0.001f);
    assert(std::fabs(fx->worker.qolInsightMult.load() - 1.0f) < 0.001f);
    assert(!fx->engine.RequestCleansePestilence(ro.worldRevision));
    {
        TogglePatch p{};
        p.qol.emplace().expMultiplier = 2.0f;
        assert(!fx->engine.SetToggles(ro.worldRevision, p));
    }

    // 2) Demo mode end-to-end check for CleansePestilence & all new multipliers
    TrainerEngine demo;
    demo.SetDemoMode(true);
    demo.impl_->running = true;
    demo.impl_->TickDemoOnce();
    const auto d0 = demo.GetSnapshot();
    assert(d0.pestilence.outbreakActive && d0.pestilence.activeOutbreakCount == 1 && d0.pestilence.cleanseAvailable);
    assert(d0.qol.gatherDropAvailable && d0.qol.gatherDropMultiplier == 1);
    assert(d0.qol.expMultiplierAvailable && std::fabs(d0.qol.expMultiplier - 1.0f) < 0.001f);
    assert(d0.qol.insightMultiplierAvailable && std::fabs(d0.qol.insightMultiplier - 1.0f) < 0.001f);

    assert(demo.RequestCleansePestilence(d0.worldRevision));
    {
        TogglePatch p{};
        auto& q = p.qol.emplace();
        q.gatherDropMultiplier = 3;
        q.expMultiplier = 4.0f;
        q.insightMultiplier = 5.0f;
        assert(demo.SetToggles(d0.worldRevision, p));
    }
    demo.impl_->TickDemoOnce();
    const auto d1 = demo.GetSnapshot();
    assert(!d1.pestilence.outbreakActive && d1.pestilence.activeOutbreakCount == 0);
    assert(d1.qol.gatherDropMultiplier == 3);
    assert(std::fabs(d1.qol.expMultiplier - 4.0f) < 0.001f);
    assert(std::fabs(d1.qol.insightMultiplier - 5.0f) < 0.001f);
    demo.Stop();
    std::puts("PASS CleansePestilence, gatherDropMultiplier, expMultiplier & insightMultiplier Risk-Lock and demo");
}

int main() {
    CheckCoopTrace();
    CheckSimBridgeRestockAndLoadoutStub();
    CheckLoadoutStoreMatchingAndDemo();
    CheckNewFeaturesRiskLockAndDemo();
    std::make_unique<nrfw::EngineFixture>()->resolveTransientRetry();
    std::make_unique<nrfw::EngineFixture>()->potentialAffixCapAndSockets();
    std::make_unique<nrfw::EngineFixture>()->coreUnlockAndParry();
    std::make_unique<nrfw::EngineFixture>()->pollFrameChanges();
    std::make_unique<nrfw::EngineFixture>()->soloLoadingRecovery();
    std::make_unique<nrfw::EngineFixture>()->soloTeleportAndHeroRecreation();
    std::make_unique<nrfw::EngineFixture>()->soloControls();
    std::make_unique<nrfw::EngineFixture>()->soloWeather();
    std::make_unique<nrfw::EngineFixture>()->accessModeOverrides();
    std::make_unique<nrfw::EngineFixture>()->forgedItemIdentity();
    checkDemo();
    std::make_unique<nrfw::EngineFixture>()->fourPlayers();
    std::make_unique<nrfw::EngineFixture>()->sharedHero();
    for (const auto* build : {&nrfw::upgrade_costs::kBuild37072, &nrfw::upgrade_costs::kBuild37081}) {
        std::puts(build == &nrfw::upgrade_costs::kBuild37081 ? "Session build 37081" : "Session build 37072");
        std::make_unique<nrfw::EngineFixture>(*build)->soloWeather();
        std::make_unique<nrfw::EngineFixture>(*build)->soloExpandedInventory();
        std::make_unique<nrfw::EngineFixture>(*build)->potentialAffixCapAndSockets();
        std::make_unique<nrfw::EngineFixture>(*build)->forgedItemIdentity();
        std::make_unique<nrfw::EngineFixture>(*build)->sharedHero();
    }
    nrfw::EngineFixture fixture;
    fixture.run();
    std::puts("session tests passed");
}
