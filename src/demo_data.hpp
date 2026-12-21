// ============================================================================
// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/1815c6081126
// Free non-commercial sharing & derivative works are permitted ONLY if 100%
// free with full MoonKnight / Venompool888 attribution preserved. Commercial
// use, monetization, resale, paid bundling, or removing author attribution
// (manually or via automated/AI tools) is strictly prohibited.
// See LICENSE and NOTICE in the repository root.
// ============================================================================
#pragma once

#include "moonknight_venompool_provenance.hpp"
#include "trainer_api.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace nrfw {

// Opt-in deterministic --demo snapshot builder.
// NEVER invoked unless --demo is passed explicitly on the command line.
// NEVER opens any process handle or calls ReadProcessMemory / WriteProcessMemory.
inline LiveSnapshot BuildDemoSnapshot(uint64_t tickMs, bool englishUi) {
    LiveSnapshot s;
    s.demoMode = true;
    s.connected = true;
    s.inWorld = true;
    s.hasVerifiedFrame = true;
    s.hasPredictedFrame = true;
    s.pid = 0;
    s.isSoloRealm = true;
    s.attachError = AttachError::None;
    s.discoveredExeName = L"[DEMO]";
    s.statusMessage = englishUi
        ? L"[DEMO] Simulated World · Sacrament / Marin Woods"
        : L"[演示模式] 模拟世界 · 圣城 / 马林森林";

    // Subtle alive oscillation for vitals (deterministic from tickMs)
    const double phase = static_cast<double>(tickMs) * 0.0014;
    s.maxHp = 480.0f;
    s.hp = static_cast<float>(392.0 + std::sin(phase) * 28.0);
    s.maxStamina = 165.0f;
    s.stamina = static_cast<float>(138.0 + std::cos(phase * 1.3) * 16.0);
    s.maxFocus = 240.0f;
    s.focus = static_cast<float>(186.0 + std::sin(phase * 0.8 + 1.1) * 22.0);

    // Character progression
    s.level = 42;
    s.experience = 842500LL;
    s.activeClassId = 12; // Paladin
    s.hasCerimCore = true;
    s.cerimCoreCurrency = 24;
    s.gold = 248650; // 24g 86s 50c
    s.crucibleCurrency = 680;
    s.hasRecipeProgress = true;
    s.learnedRecipeCount = 612;
    s.totalScribeRecipeCount = 943;
    s.itemTablesReady = true;
    s.simBridgeReady = true;
    s.shortcutBridgeReady = true;

    for (size_t i = 0; i < kMaxClassCount; ++i) {
        s.classInsights[i].classId = static_cast<int32_t>(i);
    }
    const auto setCls = [&](int32_t id, bool disc, int32_t cur, int32_t tot) {
        if (id >= 0 && static_cast<size_t>(id) < kMaxClassCount) {
            s.classInsights[id] = {id, true, disc, cur, tot};
        }
    };
    setCls(1, true, 4200, 12000);
    setCls(2, true, 2100, 12000);
    setCls(3, true, 8400, 12000);
    setCls(4, true, 6300, 12000);
    setCls(7, true, 9200, 12000);
    setCls(8, true, 3100, 12000);
    setCls(9, true, 1500, 12000);
    setCls(10, true, 5400, 12000);
    setCls(11, true, 10800, 12000);
    setCls(12, true, 12000, 12000);
    setCls(15, true, 7800, 12000);
    setCls(16, true, 2400, 12000);
    setCls(17, true, 4900, 12000);
    setCls(21, true, 6100, 12000);
    setCls(22, true, 1200, 12000);
    setCls(24, true, 3800, 12000);
    setCls(25, true, 5500, 12000);
    setCls(27, true, 7200, 12000);
    setCls(29, true, 0, 12000);
    setCls(30, true, 11400, 12000);
    setCls(31, true, 6700, 12000);
    setCls(34, false, 0, 12000);
    setCls(37, true, 2900, 12000);
    setCls(40, true, 8100, 12000);

    // Hero position in Marin Woods approaching River West (Finley spot #3)
    s.heroPosValid = true;
    s.heroPosX = 248.4f;
    s.heroPosY = 39.2f;
    s.heroPosZ = 278.9f;

    // Combat Telemetry
    s.combat.available = true;
    s.combat.armor = 618.0f;
    s.combat.physicalArmor = 462.0f;
    s.combat.elementalArmor = 156.0f;
    s.combat.fireArmor = 148.0f;
    s.combat.iceArmor = 132.0f;
    s.combat.lightningArmor = 124.0f;
    s.combat.plagueArmor = 195.0f;
    s.combat.damageReduction = 42.5f;
    s.combat.poise = 72.0f;
    s.combat.maxPoise = 100.0f;
    s.combat.poiseDefense = 64.0f;
    s.combat.equipLoad = 21.8f;
    s.combat.maxEquipLoad = 92.0f;
    s.combat.equipLoadRatio = 0.237f;
    s.combat.weightClass = 0; // Fast / Light
    s.combat.weightClassValid = true;
    s.combat.critChancePct = 38.0f;
    s.combat.critMultiplier = 2.15f;
    s.combat.attackSpeed = 1.18f;
    s.combat.moveSpeed = 5.6f;
    s.combat.moveSpeedMult = 1.12f;
    s.combat.expMult = 1.25f;
    s.combat.damage = 284.0f;
    s.combat.incomingExpBonus = 25.0f;
    s.combat.itemDropBonus = 18.0f;
    s.combat.realmDifficulty = 1; // Path of Cinders
    s.combat.gameTimeScale = 1.0f;
    s.combat.simTick = static_cast<int32_t>(142800 + (tickMs / 16ULL));
    s.combat.activeZoneZh = L"马林森林";
    s.combat.activeZoneEn = L"Marin Woods";

    // Realm Time-of-Day: 18:42 Dusk
    s.realmTime.available = true;
    s.realmTime.writable = true;
    s.realmTime.paused = false;
    s.realmTime.hourOfDay = 18.7f; // 18:42
    s.realmTime.normalizedTime = 18.7f / 24.0f;
    s.realmTime.dayIndex = 14;
    s.realmTime.phaseZh = L"黄昏";
    s.realmTime.phaseEn = L"Dusk";

    // Dynamic Weather: Light Rain
    s.weather.available = true;
    s.weather.writable = true;
    s.weather.dynamicEnabled = true;
    s.weather.cloudCover = 0.68f;
    s.weather.fogginess = 0.24f;
    s.weather.plagued = 0.08f;
    s.weather.precipitation = 0.36f;
    s.weather.temperature = 0.42f;
    s.weather.thunderness = 0.12f;
    s.weather.windDirection = 0.35f;
    s.weather.windStrength = 0.44f;
    s.weather.presetNameZh = L"小雨";
    s.weather.presetNameEn = L"Light Rain";

    // Pestilence: Active in Orban Glades + Global Plague Lv3
    s.pestilence.available = true;
    s.pestilence.active = true;
    s.pestilence.globalPlagueLevel = 3;
    s.pestilence.globalPlagueLevelExact = 3.42f;
    s.pestilence.lastSpreadTickTime = 638900000000000000LL;
    s.pestilence.zoneZh = L"欧尔班沼泽地";
    s.pestilence.zoneEn = L"Orban Glades";
    s.pestilence.stage = 2;
    s.pestilence.corruptionPct = 68.5f;
    s.pestilence.bossAlive = true;

    // Finley Active at Spot #3: River West (Marin Woods), ticking countdown from 02:14:35
    const int32_t baseCountdown = 2 * 3600 + 14 * 60 + 35;
    const int32_t elapsedSec = static_cast<int32_t>((tickMs / 1000ULL) % baseCountdown);
    s.finley.dataReady = true;
    s.finley.liveStateResolved = true;
    s.finley.liveStockReadOnly = true;
    s.finley.canRelocate = false;
    s.finley.canRestock = true;
    s.finley.canTeleportTo = false;
    s.finley.state = FinleyState::ActiveAtSpot;
    s.finley.activeSpotIndex = 3; // River West (Marin Woods)
    s.finley.trappedUnlockedBit = true;
    s.finley.activeActivityGuid = 4426893602374120126LL;
    s.finley.x = 201.830f;
    s.finley.y = 40.790f;
    s.finley.z = 311.330f;
    s.finley.dx = s.finley.x - s.heroPosX;
    s.finley.dy = s.finley.y - s.heroPosY;
    s.finley.dz = s.finley.z - s.heroPosZ;
    s.finley.distanceToHero = std::sqrt(s.finley.dx * s.finley.dx + s.finley.dy * s.finley.dy + s.finley.dz * s.finley.dz);
    s.finley.nearestWhisperId = 0; // Resolved by catalog
    s.finley.dailyResetSecondsRemaining = baseCountdown - elapsedSec;
    s.finley.timerIsLocalClock = true;
    s.finley.rotationGroup = 4;
    s.finley.statusNoteZh = L"芬利现已现身于马林森林 · 西河畔（演示数据）";
    s.finley.statusNoteEn = L"Finley is active at River West, Marin Woods (Demo)";

    // 6 active barter offers + 16 fixed offers (22 preview entries with real GUIDs)
    const struct OfferSeed {
        int64_t offerGuid;
        int64_t groupGuid;
        int64_t itemGuid;
        int32_t qty;
        int64_t costGuid;
        bool isFixed;
    } kOfferSeeds[] = {
        // 6 rotating barter offers
        {3877527721965738269LL, 424188624313359738LL,  1255347419677630554LL, 2, 4520916697016207423LL, false},
        {2772279996463111666LL, 880056098080619197LL,  4058128398977305389LL, 1, 1762362617097416628LL, false},
        {3859538232432488887LL, 1483688469586787650LL, 1570082056291742367LL, 1, 822011053905181307LL,  false},
        {3484228451633133192LL, 2923851166265414765LL, 794941576187610883LL,  1, 1910752876664805995LL, false},
        {1909169021981110220LL, 894991111194621549LL,  4373770882628519412LL, 1, 2517677117627270782LL, false},
        {3371365048308961548LL, 2545305891413037523LL, 4058128398977305389LL, 1, 544349896121637962LL,  false},
        // 16 fixed offers
        {3598589797925450585LL, 0LL, 2115566134291842841LL, 1, 4520916697016207423LL, true},
        {4144398374133991174LL, 0LL, 1023879036496948721LL, 1, 1762362617097416628LL, true},
        {1746013864660641936LL, 0LL, 3950237475393754292LL, 1, 1762362617097416628LL, true},
        {1111888845243402006LL, 0LL, 1248413328891240530LL, 1, 822011053905181307LL,  true},
        {673727325190280452LL,  0LL, 2635424158047053292LL, 1, 1910752876664805995LL, true},
        {4557566720097483624LL, 0LL, 3291219142694842875LL, 1, 1910752876664805995LL, true},
        {2157619624879572610LL, 0LL, 1519088681411431713LL, 1, 2517677117627270782LL, true},
        {1644256474787004443LL, 0LL, 3824734634523281862LL, 1, 4530510588768001980LL, true},
        {1472933116302693274LL, 0LL, 1803458902118588703LL, 1, 4530510588768001980LL, true},
        {1407565566855571939LL, 0LL, 4122807307564987065LL, 1, 544349896121637962LL,  true},
        {2730309249973398496LL, 0LL, 948075017379076618LL,  1, 544349896121637962LL,  true},
        {3416772788572064804LL, 0LL, 2848412716860606663LL, 1, 4161795787226745529LL, true},
        {2174647602523251079LL, 0LL, 753144774349284762LL,  1, 4161795787226745529LL, true},
        {3609740788232235386LL, 0LL, 3826051451315813769LL, 1, 4598962199426386063LL, true},
        {356506153290803825LL,  0LL, 2390614373992292558LL, 1, 3430732565352786266LL, true},
        {2050570843980625369LL, 0LL, 4292325459385536380LL, 1, 3430732565352786266LL, true},
    };
    s.finley.offers.reserve(22);
    for (const auto& o : kOfferSeeds) {
        FinleyShopOffer fo;
        fo.offerGuid = o.offerGuid;
        fo.rotationGroupGuid = o.groupGuid;
        fo.itemGuid = o.itemGuid;
        fo.quantity = o.qty;
        fo.remainingStock = 1;
        fo.costItemGuid = o.costGuid;
        fo.costAmount = 1;
        fo.isBarter = true;
        fo.isFixed = o.isFixed;
        s.finley.offers.push_back(fo);
    }

    // 31 active Whispers (18 unlocked)
    auto whispers = std::make_shared<std::vector<WhisperStateEntry>>();
    whispers->reserve(31);
    for (int32_t i = 0; i < 31; ++i) {
        WhisperStateEntry w;
        w.catalogIndex = i;
        w.whisperId = 1000 + i;
        w.guid = 900000000000000000LL + i;
        w.unlocked = (i < 18);
        w.unlockStateKnown = true;
        w.distanceToHero = 18.0f + static_cast<float>(i * 19);
        whispers->push_back(w);
    }
    s.whispers = std::move(whispers);
    s.whispersRevision = 1;
    s.whispersCanUnlockAll = false;
    s.whispersCanTeleport = false;

    // 3 Danos construction projects (1 building)
    auto danos = std::make_shared<std::vector<DanosProjectEntry>>();
    danos->push_back({1001LL, L"铁匠铺 · 三阶扩建", L"Smithy · Tier III Expansion",
                      std::max(0, 1480 - static_cast<int32_t>(tickMs / 1000ULL)), 2, false});
    danos->push_back({1002LL, L"炼金工房 · 药剂台升级", L"Alchemist · Brewing Bench", 0, 3, true});
    danos->push_back({1003LL, L"裁缝铺 · 织布机翻新", L"Tailor · Loom Renovation", 0, 1, false});
    s.danosProjects = std::move(danos);
    s.worldRevision = 1;
    s.danosCanInstantFinish = false;
    s.vendorsCanRestock = true;

    // 12 nearby shortcuts (mix of Closed / Open / Reusable)
    auto sc = std::make_shared<std::vector<ShortcutSnapshot>>();
    const struct ScSeed {
        int32_t guid;
        ShortcutKind kind;
        bool open, reusable, disabled;
        float dx, dy, dz;
        const wchar_t* zZh; const wchar_t* zEn;
        const wchar_t* dZh; const wchar_t* dEn;
    } kSc[] = {
        {101, ShortcutKind::OneWayDoor,     false, false, false,  14.2f,  0.0f,  -8.4f, L"马林森林", L"Marin Woods",   L"河畔铁门", L"Riverbank Iron Gate"},
        {102, ShortcutKind::BridgeLever,    false, true,  false, -22.5f,  1.2f,  15.6f, L"马林森林", L"Marin Woods",   L"吊桥机关", L"Drawbridge Lever"},
        {103, ShortcutKind::KickdownLadder, true,  false, false,  31.0f, -4.5f,  12.1f, L"马林森林", L"Marin Woods",   L"悬崖木梯", L"Cliffside Ladder"},
        {104, ShortcutKind::PushCog,        false, true,  false, -12.8f,  0.0f, -26.3f, L"圣城",     L"Sacrament",     L"水闸齿轮", L"Sluice Wheel"},
        {105, ShortcutKind::OneWayDoor,     true,  false, false,  44.1f,  2.1f, -19.0f, L"圣城",     L"Sacrament",     L"墓园侧门", L"Cemetery Side Gate"},
        {106, ShortcutKind::GateLever,      true,  true,  false, -38.4f, -1.8f,  28.7f, L"马林森林", L"Marin Woods",   L"哨塔闸杆", L"Watchtower Gate Lever"},
        {107, ShortcutKind::KickdownRope,   false, false, false,  52.6f,  6.4f,   9.2f, L"无名山口", L"Nameless Pass", L"矿井吊绳", L"Quarry Rope Ladder"},
        {108, ShortcutKind::KeyLockedDoor,  false, false, true,  -19.3f,  0.4f,  42.0f, L"黑沟渠",   L"Black Trench",  L"排水铁栅", L"Drainage Grate"},
        {109, ShortcutKind::PushCog,        true,  true,  false,  26.9f, -0.6f, -35.8f, L"低地草甸", L"Lowland Meadows", L"磨坊绞盘", L"Mill Winch"},
        {110, ShortcutKind::MechanismLever, false, false, false, -49.2f,  3.0f, -14.5f, L"欧尔班沼泽地", L"Orban Glades", L"石桥开关", L"Stone Bridge Switch"},
        {111, ShortcutKind::KickdownLadder, true,  false, false,   8.5f,  2.2f,  31.4f, L"马林森林", L"Marin Woods",   L"树屋软梯", L"Treehouse Ladder"},
        {112, ShortcutKind::Trapdoor,       false, false, false, -28.0f, -2.5f, -41.2f, L"浅滩",     L"The Shallows",  L"地窖暗门", L"Cellar Trapdoor"},
    };
    for (int i = 0; i < 12; ++i) {
        ShortcutSnapshot e;
        e.worldId = 1;
        e.entityIndex = 200 + i;
        e.entityVersion = 1;
        e.instanceGuid = kSc[i].guid;
        e.kind = kSc[i].kind;
        e.isCore = true;
        e.isOpen = kSc[i].open;
        e.isReusable = kSc[i].reusable;
        e.isDisabled = kSc[i].disabled;
        e.canOpen = !kSc[i].open && !kSc[i].disabled;
        e.canClose = kSc[i].open && kSc[i].reusable && !kSc[i].disabled;
        e.isMatchedCatalog = true;
        e.dx = kSc[i].dx;
        e.dy = kSc[i].dy;
        e.dz = kSc[i].dz;
        e.x = s.heroPosX + e.dx;
        e.y = s.heroPosY + e.dy;
        e.z = s.heroPosZ + e.dz;
        e.distance = std::sqrt(e.dx * e.dx + e.dy * e.dy + e.dz * e.dz);
        e.zoneZh = kSc[i].zZh;
        e.zoneEn = kSc[i].zEn;
        e.descZh = kSc[i].dZh;
        e.descEn = kSc[i].dEn;
        sc->push_back(std::move(e));
    }
    s.shortcuts = std::move(sc);
    s.shortcutsRevision = 1;

    // 22 realistic bag items using real GUIDs from item_catalog.cpp
    auto bag = std::make_shared<std::vector<BagItemSnapshot>>();
    bag->reserve(22);
    auto addItem = [&](int32_t slot, int64_t guid, uint8_t lv, uint8_t rar, uint16_t cnt,
                       bool eq, int32_t eqSlot, bool gear,
                       std::initializer_list<ItemAffixEntry> affixes = {}) {
        BagItemSnapshot it;
        it.slotIndex = slot;
        it.itemRef = {100 + slot, 1};
        it.itemGuid = guid;
        it.creationLevel = lv;
        it.level = lv;
        it.rarity = rar;
        it.count = cnt;
        it.equipped = eq;
        it.equipSlotIndex = eqSlot;
        it.hasStats = gear;
        it.hasDurability = gear;
        if (gear) {
            it.durability = 96;
            it.maxDurability = 100;
            it.hasEnchantment = true;
            it.potentialGemSlots = (rar == 3) ? 0 : 2;
            it.storedPotential = (rar == 3) ? 0 : 320;
            size_t idx = 0;
            for (const auto& a : affixes) {
                if (idx < kMaxItemAffixes) it.affixes[idx++] = a;
            }
            it.affixCount = static_cast<uint8_t>(idx);
        }
        bag->push_back(std::move(it));
    };

    addItem(0,  1803458902118588703LL, 40, 2, 1, true,  9, true, {
        {2322257165694503480LL, 1, 3, 10}, {1497191308546585326LL, 2, 2, 9},
        {1454564697787309264LL, 3, 3, 10}, {3492237639222721057LL, 4, 1, 8}
    }); // Mayhem (Greatsword -> RightHand1)
    addItem(1,  2115566134291842841LL, 38, 1, 1, true,  5, true, {
        {972873567230501813LL, 5, 2, 9}, {2234997734381874343LL, 6, 1, 8}
    }); // Arcane Sentinel Shield (-> LeftHand1)
    addItem(2,  3981274507471537368LL, 40, 2, 1, true,  0, true, {
        {3702441068638687988LL, 7, 2, 9}, {703214062522711711LL, 8, 3, 10}
    }); // Bolein Knight Helmet (-> Helm)
    addItem(3,  2066066066216851746LL, 40, 2, 1, true,  1, true, {
        {703214062522711711LL, 9, 3, 10}, {1289996960710132261LL, 10, 2, 9}
    }); // Bolein Cloak (-> Body)
    addItem(4,  3540398148196568207LL, 39, 1, 1, true,  3, true, {
        {106301669951071304LL, 11, 1, 8}
    }); // Bolein Rebel's Fists (-> Gloves)
    addItem(5,  4515753179627809944LL, 40, 2, 1, true,  2, true, {
        {3702441068638687988LL, 12, 2, 9}, {451295366120013860LL, 13, 1, 8}
    }); // Bolein Rebel's Stance (-> Pants)
    addItem(6,  4058128398977305389LL, 35, 3, 1, true,  12, true); // Scarlet Ring (Unique -> Ring1)
    addItem(7,  1570082056291742367LL, 35, 1, 1, true,  13, true, {
        {3591911619662366882LL, 14, 1, 8}, {4577071161778875774LL, 15, 2, 9}
    }); // Rune Ring (-> Ring2)
    addItem(8,  2501040380264599726LL, 40, 2, 1, false, -1, true, {
        {2322257165694503480LL, 16, 3, 10}, {4425643603318192696LL, 17, 2, 9}
    }); // Braided Anelaces
    addItem(9,  663141184411472710LL,  40, 2, 1, false, -1, true, {
        {3585996220352672570LL, 18, 3, 10}, {4129145915823256658LL, 19, 2, 9}
    }); // Cursed Crone
    addItem(10, 948075017379076618LL,  40, 3, 1, false, -1, true); // Falstead's Fury (Unique)
    addItem(11, 2848412716860606663LL, 36, 1, 1, false, -1, true); // Brutal Maul
    addItem(12, 3950237475393754292LL, 40, 3, 1, false, -1, true); // Proud Lance (Unique)
    addItem(13, 1454470839509911847LL, 21, 0, 1, false, -1, true); // Silver Woodcutter's Axe
    addItem(14, 3927900663353098849LL, 21, 0, 1, false, -1, true); // Birch Fishing Rod
    addItem(15, 744077238790708544LL,  31, 0, 1, false, -1, false); // Umbral Strike (Rune)
    addItem(16, 2780074053918989949LL, 11, 0, 1, false, -1, false); // Shadow Double (Rune)
    addItem(17, 3422367516077842578LL, 40, 3, 6, false, -1, false); // Clear Jewel (Gem)
    addItem(18, 1255347419677630554LL, 40, 3, 18, false, -1, false); // Sublime Ember
    addItem(19, 2016688082556250269LL, 31, 1, 12, false, -1, false); // Charged Essence Ember
    addItem(20, 2083450584907814403LL, 21, 0, 15, false, -1, false); // Forager's Blue (Food)
    addItem(21, 2391658866876106711LL, 40, 0, 42, false, -1, false); // Obsidian Ingot (Material)
    s.bagItems = SharedBagList(std::move(bag));
    s.bagRevision = 1;

    // QoL capability flags (all verified toggles marked available in demo!)
    s.qol.infinitePoiseAvailable = true;
    s.qol.ignoreItemReqsAvailable = true;
    s.qol.ignoreTraitReqsAvailable = true;
    s.qol.keepItemsOnDeathAvailable = true;
    s.qol.forceTornDropsAvailable = true;
    s.qol.losslessFishingAvailable = true;
    s.qol.rareOnlyFishingAvailable = true;
    s.qol.instagibAvailable = true;
    s.qol.weightlessAvailable = true;
    s.qol.speedMultAvailable = true;
    s.qol.speedMultiplier = 1.0f;
    s.qol.noFallDamageAvailable = true;
    s.qol.parryWindowAvailable = true;
    s.qol.parryWindowMultiplier = 1.0f;
    s.freeUpgradesAvailable = true;

    // P2: Loadout MVP demo snapshot state
    s.loadoutsAvailable = true;
    s.inCombat = false;
    s.activeHandIndex = 0;
    s.equippedCores = {
        310001000000000001LL,
        310001000000000002LL,
        310001000000000003LL,
        310001000000000004LL,
        0LL,
        0LL
    };
    s.utilityRunes = {
        744077238790708544LL,
        2780074053918989949LL,
        0LL, 0LL, 0LL, 0LL, 0LL, 0LL
    };
    s.classTraits = {
        6976721160919060LL,
        2322257165694503480LL,
        1497191308546585326LL,
        703214062522711711LL,
        0LL,
        0LL
    };

    return s;
}

} // namespace nrfw
