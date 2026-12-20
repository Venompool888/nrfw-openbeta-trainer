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
    Block klass, statics, view, handler, session, game, frames, players, localView;
    Block quantum, net, localClass, map, list, refs;
    FrameFixture verified{true}, predicted{false};
    ~EngineFixture() {
        engine.Stop();
        DestroyWindow(window);
    }
    HWND window = CreateWindowW(L"STATIC", L"Session test", WS_POPUP,
        0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    EngineFixture() {
        assert(window);
        worker.ownerWindow = uintptr_t(window);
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

    void inventoryIsolation(uint64_t rev) {
        EditItemStatsRequest change{};
        change.itemRef = {5, 1};
        change.setCount = true;
        change.count = 12;
        constexpr int64_t guid = 4447920109930538643LL;
        change.expectedGuid = guid;
        for (auto* f : {&verified, &predicted}) f->items.put(kOffItemHasDurability, uint8_t{0});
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
        constexpr size_t stride = kInventoryItemStride;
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
                f->items.put(off + kOffItemHasDurability, uint8_t{1});
                f->items.put(off + kOffItemDurability, 4);
                f->items.put(off + kOffItemMaxDurability,
                    ReadSlot<ItemRefHandle>(f->items.data + off, kOffItemRef) == change.itemRef ? 98 : 72);
            }
        }
        assert(engine.SetInfiniteDurability(rev, true));
        predicted.items.put(kOffItemRef, change.itemRef);
        assert(tick().pendingToggleMask & 32);
        assert(verified.items.number(kOffItemDurability) == 4 && predicted.items.number(stride + kOffItemDurability) == 4);
        predicted.items.put(kOffItemRef, ItemRefHandle{9, 2});
        // A freshly reused inventory still contains identical item bytes.
        predicted.inventory.put(32 + kOffInvCompInventoryRef, InventoryRef{0, 2});
        predicted.entries.put(kOffIl2CppArrData, uint64_t{4});
        assert(tick().pendingToggleMask & 32);
        assert(verified.items.number(kOffItemDurability) == 4);
        predicted.inventory.put(32 + kOffInvCompInventoryRef, InventoryRef{});
        predicted.entries.put(kOffIl2CppArrData, uint64_t{0});
        assert(!(tick().pendingToggleMask & 32));
        assert(verified.items.number(kOffItemDurability) == 98 && predicted.items.number(stride + kOffItemDurability) == 98);
        assert(verified.items.number(stride + kOffItemDurability) == 72 && predicted.items.number(kOffItemDurability) == 72);
        assert(engine.SetInfiniteDurability(rev, false));
        std::memcpy(predicted.items.data, predicted.items.data + stride, stride);
        for (auto* f : {&verified, &predicted}) {
            f->entries.put(kOffIl2CppArrData + 0x18, 1);
            f->entries.put(kOffIl2CppArrData + 0x1c, 1);
        }
        for (auto* f : {&verified, &predicted}) {
            f->items.put(kOffItemHasDurability, uint8_t{1});
            f->items.put(kOffItemDurability, 7);
        }
        assert(engine.SetInfiniteDurability(rev, true));
        predicted.items.put(kOffItemRef, ItemRefHandle{7, 1});
        s = tick();
        assert(verified.items.number(kOffItemDurability) == 7 && predicted.items.number(kOffItemDurability) == 7);
        assert(s.pendingToggleMask & 32);
        predicted.items.put(kOffItemRef, change.itemRef);
        s = tick();
        assert(!(s.pendingToggleMask & 32));
        assert(verified.items.number(kOffItemDurability) == 98 && predicted.items.number(kOffItemDurability) == 98);
        assert(engine.SetInfiniteDurability(rev, false));
        for (auto* f : {&verified, &predicted}) {
            f->items.put(kOffItemDurability, 11);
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
            f->items.put(kOffItemHasEnchantment, uint8_t{1});
            f->items.put(kOffItemPotentialGemSlots, uint8_t{1});
            f->items.put(kOffItemLevel, uint8_t{6});
            f->items.put(kOffItemHasInventory, uint8_t{1});
            f->items.put(kOffItemInventoryOwner, localHero);
            f->items.put(kOffItemLastTransfer, int64_t{85});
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
            assert(verified.items.data[kOffItemLevel] == 6 && verified.items.number(kOffItemDurability) == 11);
        };
        predicted.items.put(kOffItemLastTransfer, int64_t{86});
        reject();
        predicted.items.put(kOffItemLastTransfer, int64_t{85});
        predicted.items.put(kOffItemInventoryOwner, peerHero);
        reject();
        // Both copies can still list the item during handover even after
        // the explicit owner in both has changed to another controller.
        verified.items.put(kOffItemInventoryOwner, peerHero);
        reject();
        assert(engine.SetInfiniteDurability(rev, true));
        engine.RequestRefreshBag();
        const auto handover = tick();
        assert(handover.bagItems.empty() && (handover.pendingToggleMask & 32));
        assert(verified.items.number(kOffItemDurability) == 11 && predicted.items.number(kOffItemDurability) == 11);
        assert(engine.SetInfiniteDurability(rev, false));
        verified.items.put(kOffItemInventoryOwner, localHero);
        predicted.items.put(kOffItemInventoryOwner, localHero);
        predicted.items.put(kOffItemPotentialGemSlots, uint8_t{2});
        reject();
        predicted.items.put(kOffItemPotentialGemSlots, uint8_t{1});
        predicted.items.put(kOffItemMaxDurability, 57);
        reject();
        predicted.items.put(kOffItemMaxDurability, 98);
        predicted.equipment.put(32 + kOffEquipCompItems + 26 * 8, ItemRefHandle{});
        reject();
        predicted.equipment.put(32 + kOffEquipCompItems + 26 * 8, edit.itemRef);
        assert(engine.RequestEditBagItemStats(rev, edit));
        assert(tick().lastActionSuccess);
        for (auto* f : {&verified, &predicted}) {
            assert(f->items.data[kOffItemLevel] == 28 && f->items.number(kOffItemDurability) == 98);
            assert(f->items.data[kOffItemPotentialGemSlots] == 4 && f->items.data[kOffItemPotentialFusionLinks] == 2);
            assert(f->items.number(kOffItemPotentialStoredPoints) == 321);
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
            const auto affix = ReadSlot<RawEnchantment>(slot, kOffItemEnchantments);
            const auto facet = ReadSlot<RawEnchantment>(slot, kOffItemFacet);
            assert(affix.smallRefId == 91 && affix.level == 10 && affix.exaltStacks == 3);
            assert(facet.smallRefId == 94 && facet.level == 8 && facet.exaltStacks == 1);
            assert(slot[kOffItemRarity] == 1 && slot[kOffItemEnchantCount] == 1);
            assert(slot[kOffItemPotentialGemSlots] == 3 && slot[kOffItemPotentialFusionLinks] == 0);
        }
        ench.affixes.clear();
        ench.facet = {};
        assert(engine.RequestSetBagItemAffixes(rev, ench));
        assert(tick().lastActionSuccess);
        assert(!predicted.items.data[kOffItemEnchantCount] && !verified.items.number(kOffItemFacet));

        TransformItemRequest swap{};
        swap.itemRef = edit.itemRef;
        swap.expectedGuid = weapon;
        swap.targetGuid = uniqueWeapon;
        swap.level = 35;
        swap.resetAffixes = true;
        assert(engine.RequestTransformBagItem(rev, swap));
        assert(tick().lastActionSuccess);
        for (auto* f : {&verified, &predicted}) {
            assert(ReadSlot<int64_t>(f->items.data, kOffItemDataGuid) == uniqueWeapon);
            assert(f->items.data[kOffItemRarity] == 3 && f->items.data[kOffItemLevel] == 35);
            assert(ItemIdentity::From(f->items.data).owner == localHero);
            assert(f->items.number(kOffItemWeaponArmamentIdx) == 18);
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
        assert(predicted.items.data[kOffItemExtraGemSlots] == 3 && verified.items.data[kOffItemExtraGemSlots] == 3);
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
            assert(f->stats.data[32 + kOffStatsUpdateRequested] == 1);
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
            f->items.put(kOffItemHasDurability, uint8_t{1});
            f->items.put(kOffItemDurability, 11);
            f->items.put(kOffItemMaxDurability, 98);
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
            assert(f->items.number(kOffItemDurability) == 11);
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
        assert(!online.simBridgeReady && !online.shortcutBridgeReady);
        auto rev = online.worldRevision;
        CheckHttp(engine);
        assert(tick().lastActionSuccess && verified.items.number(kOffItemCount) == 4);
        assert(predicted.items.number(kOffItemCount) == 4);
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
        assert(!back.coopAvailable && back.writeAllowed);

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

        // The third failed sample must drop the old batch and controls.
        assert(engine.RequestSetLevel(before.worldRevision, 40));
        verified.frame.put(kOffFrameVerified, uint8_t{0});
        yields = 0;
        worker.TickOnce([&] { ++yields; });
        const auto exhausted = engine.GetSnapshot();
        assert(yields == 2 && !exhausted.inWorld && !exhausted.lockHp);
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
        // Writes still invalidate on the first inconsistent read.
        ActiveWorldContext world{};
        verified.frame.put(kOffFrameVerified, uint8_t{0});
        assert(!worker.RefreshWritableWorld(world));
        verified.frame.put(kOffFrameVerified, uint8_t{1});
        assert(!worker.RefreshWritableWorld(world) && worker.writeInvalidated);
        std::puts("PASS transient poll resampling, bounded failure, definite exit, rebound and strict write checks");
    }

    void soloControls() {
        Block globalsV, globalsP;
        verified.frame.link(kOffFrameGlobals, globalsV);
        const auto partial = tick();
        assert(partial.realmTime.available && partial.weather.available);
        assert(!partial.realmTime.writable && !partial.weather.writable && !partial.qol.losslessFishingAvailable);
        assert(!engine.SetLosslessFishing(partial.worldRevision, true));
        predicted.frame.link(kOffFrameGlobals, globalsP);
        globalsP.put(kOffGlobalsRareOnlyFishing, uint8_t{1});
        auto solo = tick();
        assert(solo.realmWriteAllowed && solo.qol.ignoreTraitReqsAvailable);
        TogglePatch mixed{};
        mixed.lockHp = mixed.losslessFishing = mixed.infinitePoise = true;
        assert(!engine.SetToggles(solo.worldRevision, mixed)); // unsupported poise vetoes the entire request
        const auto rejected = tick();
        assert(!rejected.lockHp && !rejected.qol.losslessFishing && !rejected.qol.infinitePoise);
        assert(globalsV.data[kOffGlobalsLosslessFishing] == 0);
        assert(engine.SetIgnoreTraitReqs(solo.worldRevision, true));
        assert(engine.SetLosslessFishing(solo.worldRevision, true));
        assert(engine.SetRareOnlyFishing(solo.worldRevision, true));
        const auto on = tick();
        assert(on.qol.ignoreTraitReqs && on.qol.losslessFishing && on.qol.rareOnlyFishing);
        for (auto* block : {&globalsV, &globalsP}) {
            assert(block->data[kOffGlobalsIgnoreTraitReqs] == 1);
            assert(block->data[kOffGlobalsLosslessFishing] == 1);
            assert(block->data[kOffGlobalsRareOnlyFishing] == 1);
        }
        assert(engine.SetIgnoreTraitReqs(solo.worldRevision, false));
        assert(engine.SetLosslessFishing(solo.worldRevision, false));
        assert(engine.SetRareOnlyFishing(solo.worldRevision, false));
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
        assert(!engine.SetLosslessFishing(shared.worldRevision, true));
        assert(!engine.GetSnapshot().lastActionSuccess && !tick().qol.losslessFishing);
        net.link(0, localClass);
        quantum.put(kOffQuantumMode, 1);
        session.put(kOffSessionDefinitionType, 1);
        const auto returned = tick();
        assert(returned.realmWriteAllowed && returned.worldRevision != solo.worldRevision);
        assert(!engine.SetLosslessFishing(solo.worldRevision, true));
        assert(!engine.RequestSetTimeOfDayHour(solo.worldRevision, 6));
        assert(!engine.RequestSetWeatherPreset(solo.worldRevision, 3));
        assert(!engine.RequestRestockAllVendors(solo.worldRevision));
        assert(worker.commandQueue.empty());
        mixed.infinitePoise.reset();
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
            f->items.put(kOffItemHasEnchantment, uint8_t{1});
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
            assert(f->items.data[kOffItemLevel] == 25 && f->items.data[kOffItemEnchantCount] == 1);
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
};
}

#include "session_commands.hpp"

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
    assert(!worker.proc.IsAttached());
    engine.Stop();
    std::puts("PASS demo controls and snapshot revisions work without a game session");
}

int main() {
    std::make_unique<nrfw::EngineFixture>()->pollFrameChanges();
    std::make_unique<nrfw::EngineFixture>()->soloControls();
    std::make_unique<nrfw::EngineFixture>()->forgedItemIdentity();
    checkDemo();
    std::make_unique<nrfw::EngineFixture>()->fourPlayers();
    std::make_unique<nrfw::EngineFixture>()->sharedHero();
    nrfw::EngineFixture fixture;
    fixture.run();
    std::puts("session tests passed");
}
