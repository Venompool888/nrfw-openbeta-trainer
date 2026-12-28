// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% FREE / NOT FOR SALE. See LICENSE and NOTICE.
// Called by the native UI fixture. Never starts the game worker or a LAN server.
static void CheckForge(MoonKnightVenompoolTrainerWindow& w) {
    using namespace nrfw;
    constexpr int64_t cloak = 2305769958957602402LL;
    BagItemSnapshot item{};
    item.itemRef = {314, 7};
    item.itemGuid = cloak;
    item.equipped = item.hasDurability = item.hasEnchantment = true;
    item.equipSlotIndex = 1;
    item.level = 10;
    item.rarity = 1;
    item.durability = 77;
    item.maxDurability = 100;
    item.affixCount = 4;
    item.affixes[0] = {106301669951071304LL, 1, 0, 2};
    item.affixes[1] = {876805194641067341LL, 2, 0, 4};
    item.affixes[2] = {451295366120013860LL, 3, 0, 3};
    item.affixes[3] = {1497191308546585326LL, 4, 0, 3};

    auto refresh = [&] {
        w.snapshot_.bagItems = SharedBagList(std::make_shared<std::vector<BagItemSnapshot>>(1, item));
        ++w.snapshot_.bagRevision;
    };
    w.snapshot_.inWorld = w.snapshot_.writeAllowed = true;
    refresh();
    w.selectedBagRef_ = item.itemRef;
    w.OpenSelectedItemInForge();
    auto& panel = w.forge_;
    CHECK(panel.hwnd && panel.search && !w.remoteServer_.IsRunning());
    CHECK(w.activeTab_ == ActiveTab::Forge && panel.draft.ref == item.itemRef);
    auto& rules = panel.rules;
    CHECK(rules.affixes.size() == 1071);
    CHECK(rules.gems.size() == 63 && rules.runes.size() == 535 && rules.fusions.size() == 93);
    CHECK(!rules.Item(98486518596493540LL)); // unarmed
    CHECK(rules.Item(3937520191132810478LL) && rules.Item(4155523027755074818LL));
    const auto* retired = nrfw::forge::Lookup(rules.affixes, 3193470189492116414LL);
    CHECK(retired && retired->retired && !retired->Selectable());
    auto* profile = rules.Item(cloak);
    CHECK(profile && profile->Armor(10) == 156 && profile->Armor(11) == 168);
    CHECK(profile->poise == 4 && profile->weight == 40 && rules.required[10] == 22);
    CHECK(rules.PieceBonuses(*profile, false) == L"暴击伤害 +10%   ·   最大体力 +4%");
    auto& d = panel.draft;
    CHECK(d.Condition(w.snapshot_) == L"77/100");
    CHECK(rules.Format(*profile, d.gear.affixes[0], false) == L"最大体力增加7");
    CHECK(rules.Format(*profile, d.gear.affixes[1], false) == L"受到伤害时有14%几率获得棱堡");
    CHECK(rules.Format(*profile, d.gear.affixes[2], false) == L"最大专注增加16");
    CHECK(rules.Format(*profile, d.gear.affixes[3], false) == L"暴击伤害增加13%");
    CHECK(rules.Format(*profile, d.gear.affixes[3], true).find(L"13%") != std::wstring::npos);
    CHECK(rules.Format(*profile, {58366624331873129LL, 0, 4}, false) == L"硬直抗性增加14%");
    CHECK(rules.Format(*profile, {661899410690664436LL, 0, 5}, false) == L"受到伤害后，伤害增加15%，持续10秒");
    CHECK(rules.Format(*profile, {144520586260710420LL, 0, 1}, false) == L"成功格挡时损失10体力");
    using UI = std::remove_reference_t<decltype(panel)>;
    auto render = [&](bool checkInk = false) {
        HDC screen = GetDC(nullptr);
        HDC dc = CreateCompatibleDC(screen);
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = panel.width;
        info.bmiHeader.biHeight = -panel.height;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        void* data = nullptr;
        HBITMAP bmp = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &data, nullptr, 0);
        CHECK(dc && bmp && data);
        auto old = SelectObject(dc, bmp);
        SendMessageW(panel.hwnd, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT);
        if (checkInk) {
            GdiFlush();
            auto contains = [&](RECT box, uint32_t rgb) {
                const auto* pixels = static_cast<const uint32_t*>(data);
                for (int y = box.top; y < box.bottom; ++y)
                    for (int x = box.left; x < box.right; ++x)
                        if ((pixels[y * panel.width + x] & 0xffffff) == rgb) return true;
                return false;
            };
            auto name = [&](int i) {
                for (const auto& t : panel.targets) if (t.action == UI::EditEffect && t.arg == i) return t.rect;
                return RECT{};
            };
            const auto chance = name(1);
            CHECK(contains(chance, 0x97fdff)); // enchantment
            CHECK(contains(chance, 0x8ce798)); // probability
            CHECK(contains(chance, 0xffd772)); // localized status name
            RECT detail{chance.left, chance.bottom, panel.right - w.S(25), name(2).top};
            CHECK(contains(detail, 0xffffff) && contains(detail, 0x8ce798) && contains(detail, 0xffd772));
            CHECK(contains(name(3), 0x8ce798));
            RECT stats{panel.cardRect.left + w.S(12), panel.cardRect.top + w.S(60),
                       panel.cardRect.right - w.S(12), panel.cardRect.top + w.S(170)};
            CHECK(contains(stats, 0xcfced2) && contains(stats, 0xffffff));
        }
        SelectObject(dc, old);
        DeleteObject(bmp);
        DeleteDC(dc);
        ReleaseDC(nullptr, screen);
        CHECK(!panel.targets.empty());
        for (const auto& t : panel.targets) {
            CHECK(t.rect.top >= 0 && t.rect.bottom <= panel.height);
            CHECK(t.rect.left >= 0 && t.rect.right <= panel.width);
            CHECK(t.rect.right > t.rect.left && t.rect.bottom > t.rect.top);
        }
    };
    for (int dpi : {72, 96, 144, 192}) {
        w.dpi_ = dpi;
        w.venompoolFonts_.CreateForDpi(dpi);
        CHECK(MoveWindow(w.hwnd_, 0, 0, w.S(kMinClientW), w.S(kMinClientH), FALSE));
        w.LayoutControls();
        render(dpi == 192);
    }
    w.isEn_ = true;
    panel.Language();
    render(true);
    w.isEn_ = false;
    panel.Language();
    auto press = [&](UI::Action a, int arg) {
        render();
        auto it = std::find_if(panel.targets.begin(), panel.targets.end(),
            [&](const auto& t) { return t.action == a && t.arg == arg; });
        CHECK(it != panel.targets.end());
        const auto r = it->rect;
        SendMessageW(panel.hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM((r.left + r.right) / 2, (r.top + r.bottom) / 2));
    };
    auto hint = [&](UI::Action a, int arg) {
        render();
        for (const auto& t : panel.targets) if (t.action == a && t.arg == arg)
            return panel.Hint(panel.hwnd, {t.rect.left + 1, t.rect.top + 1});
        return std::wstring{};
    };
    press(UI::EditEffect, 3);
    const auto tiers = hint(UI::Roll, 3);
    CHECK(tiers.find(L"T1  11%") != tiers.npos && tiers.find(L"T10  20%") != tiers.npos);
    CHECK(hint(UI::Exalt, 3).find(L"+3  26%") != tiers.npos);
    CHECK(!d.Dirty());
    auto pick = [&](int64_t id) {
        auto it = std::find_if(panel.options.begin(), panel.options.end(), [&](const auto& o) { return o.id == id; });
        CHECK(it != panel.options.end());
        SendMessageW(panel.choices, LB_SETCURSEL, it - panel.options.begin(), 0);
        press(UI::Pick, 0);
    };
    // A full Magic cloak still has room for two Plagued effects. Browsing
    // suggestions must not change the draft until a choice is made.
    press(UI::ConfigTab, UI::Affixes);
    CHECK(!panel.options.empty() && !d.Dirty());
    for (const auto& o : panel.options) CHECK(nrfw::forge::Lookup(rules.affixes, o.id)->Purple());
    pick(296866293315070988LL);
    CHECK(d.gear.rarity == 2 && d.gear.affixes.size() == 5 && panel.CanSubmit());
    pick(87294062165085640LL);
    auto six = d.Request(*profile);
    CHECK(six.setRarity && six.rarity == 2 && six.setAffixes && six.affixes.size() == 6);
    CHECK(six.affixes[0].guid == item.affixes[0].guid && panel.options.empty() && panel.CanSubmit());
    // The last empty socket can be traded for a fourth regular affix.
    item.affixCount = 3;
    item.potentialGemSlots = 1;
    refresh();
    panel.Open(item.itemRef);
    press(UI::ConfigTab, UI::Affixes);
    pick(item.affixes[3].guid);
    CHECK(d.gear.sockets == 0 && d.gear.rarity == 1 && d.Request(*profile).setPotentialGemSlots);
    press(UI::Reset, 0);
    press(UI::ConfigTab, UI::Gems);
    press(UI::Pick, 0);
    CHECK(d.gear.gems.size() == 1);
    auto socketed = d.gear.gems;
    press(UI::ConfigTab, UI::Affixes);
    for (const auto& o : panel.options) CHECK(o.id != item.affixes[3].guid);
    pick(296866293315070988LL);
    CHECK(d.gear.sockets == 1 && d.gear.gems == socketed && panel.CanSubmit());
    item.affixCount = 4;
    item.potentialGemSlots = 0;
    refresh();
    panel.Open(item.itemRef);
    press(UI::EditEffect, 1);
    press(UI::Roll, 1);
    CHECK(hint(UI::EditEffect, 1).find(L"15%") != tiers.npos);
    CHECK(hint(UI::EditEffect, 1).find(L"20%。持续8秒") != tiers.npos);
    press(UI::Reset, 0);
    press(UI::EditEffect, 0);
    press(UI::Roll, 0);
    CHECK(d.gear.affixes[0].level == 3 && panel.CanSubmit());
    press(UI::Reset, 0);
    CHECK(d.gear.affixes[0].level == 2 && !d.Dirty());
    press(UI::EditEffect, 1);
    CHECK(panel.page == UI::Affixes && panel.slot == 1);
    CHECK(panel.tips);
    CHECK(hint(UI::EditEffect, 1).find(L"20%。持续8秒") != tiers.npos);
    SetWindowTextW(panel.query, L"清明");
    CHECK(panel.options.empty()); // Clarity on damage is restricted to the helm.
    SetWindowTextW(panel.query, L"硬直抗性");
    CHECK(!panel.options.empty());
    press(UI::Pick, 0);
    CHECK(d.gear.affixes[1].guid == 58366624331873129LL);
    press(UI::Reset, 0);
    CHECK(!rules.Check(*profile, d.gear, true, false));
    auto trait = d.gear;
    trait.affixes[0].guid = 6976721160919060LL;
    CHECK(rules.Check(*profile, trait, true, false));
    trait.rarity = 2;
    CHECK(!rules.Check(*profile, trait, true, false));
    d.gear.sockets = 1;
    CHECK(rules.Check(*profile, d.gear, true, false));
    d.gear.sockets = 0;
    d.gear.level = 11;
    item.durability = 0;
    refresh();
    panel.Sync();
    CHECK(d.Condition(w.snapshot_) == L"0/100" && d.gear.level == 11);
    auto req = d.Request(*profile);
    CHECK(req.mode == "edit" && req.expectedGuid == cloak && req.itemRef == item.itemRef);
    CHECK(req.setLevel && req.level == 11 && !req.setAffixes && !req.setGems && !req.setRunes && !req.hasFacet);
    d.gear.affixes[0].level = 8;
    CHECK(d.Request(*profile).setAffixes);
    w.snapshot_.writeAllowed = false;
    CHECK(!panel.CanSubmit());
    w.snapshot_.writeAllowed = true;
    CHECK(panel.CanSubmit());
    ++item.itemRef.version;
    refresh();
    panel.Sync();
    CHECK(!d.ref.Valid() || d.ref != item.itemRef);
    CHECK(!panel.CanSubmit());
    ++w.snapshot_.worldRevision;
    panel.Sync();
    CHECK(!d.Dirty());
    int fixedColors[4]{};
    for (const auto& [id, p] : rules.items) {
        nrfw::forge::Draft fresh;
        fresh.Select(p, 1);
        auto request = fresh.Request(p);
        CHECK(request.mode == "grant_and_forge" && request.targetGuid == id);
        CHECK(!p.unique || (!request.setAffixes && !request.setRunes && !request.setGems));
        if (p.unique) {
            const auto* catalog = FindCatalogItemByGuid(id);
            CHECK(catalog && catalog->isUnique && request.rarity == catalog->uniqueRarity);
            CHECK(request.rarity < 4 && !request.setRarity);
            ++fixedColors[request.rarity];
        }
        CHECK(!rules.Check(p, fresh.gear, true, false));
    }
    CHECK(fixedColors[0] == 1 && fixedColors[1] == 15 && fixedColors[2] == 7 && fixedColors[3] == 21);
    press(UI::SourceTab, UI::Catalog);
    SetWindowTextW(panel.search, L"snout cloak");
    CHECK(panel.rows.size() == 1 && panel.rows[0].id == cloak);
    panel.SelectRow(0);
    CHECK(d.New() && d.guid == cloak);
    press(UI::Rarity, 0);
    press(UI::Sockets, 4);
    press(UI::Links, 2);
    press(UI::ConfigTab, UI::Gems);
    CHECK(panel.options.size() > 3);
    SendMessageW(panel.choices, LB_SETCURSEL, 3, 0);
    refresh();
    panel.Sync();
    CHECK(UI::Index(panel.choices) == 3);
    for (auto id : {2248649211323206320LL, 4477757756196945340LL}) {
        auto it = std::find_if(panel.options.begin(), panel.options.end(), [&](const auto& o) { return o.id == id; });
        CHECK(it != panel.options.end());
        SendMessageW(panel.choices, LB_SETCURSEL, it - panel.options.begin(), 0);
        press(UI::Pick, 0);
    }
    CHECK(d.gear.gems.size() == 2 && d.gear.links == 2 && d.Request(*profile).setGems);
    CHECK(rules.Fusion(d.gear, 0, false).find(L"10%") != std::wstring::npos);
    // Build 37081 GetGemFusionInfo uses FP mean of paired gems' DropLevel-derived level
    // (Chipped=0, Mottled=5, Clear=10), independent of per-gem Enchantment.Level edits.
    auto mixed = d.gear;
    mixed.gems[0].level = 2;
    mixed.gems[1].level = 8;
    CHECK(rules.Fusion(mixed, 0, false) == L"伤害增加10%");
    nrfw::forge::Design design{L"设计 \"A\"", d.guid, d.gear}, decoded;
    design.gear.repair = false;
    std::string data = design.Encode();
    nrfw::forge::Cursor cursor{data.data(), data.data() + data.size()};
    CHECK(decoded.Decode(cursor, rules) && decoded.name == design.name && decoded.gear == design.gear);
    auto staff = rules.Item(3044636054273618990LL);
    CHECK(staff);
    item.itemGuid = staff->guid;
    item.rarity = 3;
    item.affixCount = 0;
    item.extraGemSlots = 1;
    item.potentialGemSlots = 4;
    item.runes[0].flags = 1;
    refresh();
    panel.Open(item.itemRef);
    CHECK(d.gear.sockets == 2 && d.gear.links == 1);
    press(UI::Sockets, 4);
    auto gold = d.Request(*staff);
    CHECK(gold.setExtraGemSlots && gold.extraGemSlots == 3 && !gold.setPotentialGemSlots && !gold.setFusionLinks);
    CHECK(!gold.setAffixes && !gold.setGems && !gold.setRunes);
    press(UI::ConfigTab, UI::Runes);
    CHECK(panel.options.empty());
    press(UI::SelectSlot, 1);
    CHECK(!panel.options.empty());
    press(UI::Pick, 0);
    CHECK(d.Request(*staff).runes.size() == 1 && d.Request(*staff).runes[0].slot == 1);
    for (const auto& opt : panel.options) CHECK(opt.id != d.gear.runes[1].runeGuid);
    CHECK(rules.items.size() == 773);
    for (const auto& [id, p] : rules.items) {
        if (p.cat != "tool") continue;
        const auto caps = QueryItemCapabilities(id, ItemCat::Tool);
        CHECK(caps.isEnchantable && caps.maxSafeForcedRarity == p.maxRarity);
        CHECK(!caps.usesPotential && !caps.canHaveSockets && !caps.canAddFusionLinks);
    }
    item = {};
    item.itemGuid = 4493727730268945488LL; // Plain iron pickaxe without an enchantment component
    item.itemRef = {415, 1};
    item.level = 8;
    item.hasStats = item.hasDurability = true;
    refresh();
    w.SwitchTab(ActiveTab::Items);
    w.selectedBagRef_ = item.itemRef;
    w.SyncSelectedSlotBarControls();
    CHECK(GetWindowLongPtrW(w.hBtnOpenForge_, GWL_STYLE) & WS_VISIBLE);
    w.OpenSelectedItemInForge();
    CHECK(d.guid == item.itemGuid && !d.New() && panel.Type(*panel.Selected()) == L"采集工具");
    press(UI::ConfigTab, UI::Affixes);
    CHECK(!panel.options.empty() && !nrfw::forge::Lookup(rules.affixes, panel.options.front().id)->Purple());
    for (const auto& opt : panel.options) CHECK(opt.id != 229540490301892281LL); // Rod only
    pick(4071462994323852596LL);
    CHECK(panel.CanSubmit());
    const auto tool = d.Request(*panel.Selected());
    CHECK(tool.setAffixes && tool.affixes.size() == 1 && tool.setRarity && tool.rarity == 1);
    CHECK(!tool.setPotentialGemSlots && !tool.setGems && !tool.setRunes && !tool.hasFacet);
    // A golden spear and two fixed rings. Keep real rolls, rarity, sockets
    // and fusion, even when the draft reaches the sixth affix.
    for (auto id : {3950237475393754292LL, 1422090269706676108LL, 806096773973871765LL}) {
        auto p = rules.Item(id);
        CHECK(p && p->unique && p->bit && !p->innate.empty());
        item = {};
        item.itemGuid = id;
        item.itemRef = {416, 1};
        item.level = 8;
        item.hasEnchantment = true;
        item.rarity = FindCatalogItemByGuid(id)->uniqueRarity;
        item.extraGemSlots = p->sockets ? 1 : 0;
        for (auto effect : p->innate) item.affixes[item.affixCount++] = {effect, 1, 2, 8};
        refresh();
        panel.Open(item.itemRef);
        CHECK(panel.strict && d.gear.rarity == item.rarity);
        press(UI::ConfigTab, UI::Affixes);
        CHECK(panel.options.empty());
        press(UI::Strict, 0);
        CHECK(!panel.options.empty());
        render();
        // Gear Forge 2.0 Free Mode unlocks editing, replacing, and removing Unique innate affixes.
        press(UI::EditEffect, 0);
        render();
        CHECK(!panel.options.empty());
        CHECK(std::any_of(panel.targets.begin(), panel.targets.end(), [](const auto& t) { return t.action == UI::Remove && t.arg == 0; }));
        press(UI::SelectSlot, -1);
        const auto count = d.gear.affixes.size();
        for (size_t i = count; i < kMaxItemAffixes; ++i) {
            press(UI::Pick, 0);
            CHECK(d.gear.affixes.size() == i + 1 && panel.CanSubmit());
        }
        CHECK(panel.options.empty());
        const auto edit = d.Request(*p, !panel.strict);
        CHECK(edit.freeMode && edit.setAffixes && !edit.setRarity && edit.rarity == item.rarity && edit.affixes.size() == kMaxItemAffixes);
        CHECK(!edit.setExtraGemSlots && !edit.setGems && !edit.setFusionLinks && !edit.setPotentialGemSlots);
        CHECK(std::equal(d.original.affixes.begin(), d.original.affixes.end(), edit.affixes.begin()));
        auto preset = d;
        preset.gear.affixes.erase(preset.gear.affixes.begin());
        CHECK(!preset.Validate(rules, *p, false, false)); // Allowed in Free Mode
        CHECK(preset.Validate(rules, *p, true, false));   // Still blocked in Vanilla Mode
        press(UI::EditEffect, int(count));
        CHECK(!panel.options.empty());
        press(UI::Pick, 0);
        press(UI::EditEffect, int(count));
        press(UI::Remove, int(count));
        CHECK(d.gear.affixes.size() == kMaxItemAffixes - 1);
        press(UI::Strict, 0);
        CHECK(!panel.CanSubmit() && panel.options.empty());
        press(UI::Reset, 0);
        press(UI::EditEffect, 0);
        press(UI::Roll, 0);
        CHECK(panel.CanSubmit() && d.Request(*p).affixes[0].level == 9);
    }
    // A level change in Strict mode must not rewrite, or be blocked by,
    // same-group extras previously applied in Free mode.
    item.affixes[item.affixCount++] = {2876905323560435701LL, 3, 0, 7};
    item.affixes[item.affixCount++] = {4125349338389302559LL, 4, 0, 9};
    refresh();
    panel.Open(item.itemRef);
    press(UI::Level, 1);
    CHECK(panel.strict && panel.CanSubmit() && !d.Request(*panel.Selected()).setAffixes);

    // Spliced Hammer (2H Great Hammer) regression: level-scaled dmg, 10x poise, rounded stamina, no 2H affix doubling, 8 rune slots.
    constexpr int64_t hammerGuid = 4220696937069008185LL;
    auto hammer = rules.Item(hammerGuid);
    CHECK(hammer);
    CHECK(rules.WeaponDamage(*hammer, 11) == 90);
    CHECK(std::lround(hammer->poise) == 30);
    CHECK(std::lround(hammer->stamina) == 23);
    CHECK(std::lround(hammer->focus) == 10);
    CHECK(hammer->runeSlots == 8);
    CHECK(hammer->charClass == 31 && !hammer->Desc(false).empty());
    CHECK(rules.WeaponClassName(hammer->weaponClass, false) == L"巨锤");
    CHECK(rules.Format(*hammer, {4425643603318192696LL, 0, 2}, false) == L"背刺时获得14体力");
    CHECK(rules.Format(*hammer, {106301669951071304LL, 0, 4}, false) == L"最大体力增加9");
    // Build 37081 Open Beta level caps, tooltip visibility, tool 3/3 cap, 30% formatting & 17% Q16.16 precision (#38/#41).
    CHECK(hammer->ShowLevelDiamond() && hammer->ShowRequiredLevel() && hammer->ShowWeight());
    CHECK(hammer->Upgradeable() && hammer->normalMaxLevel == 34);
    {
        nrfw::forge::Gear maxH{};
        maxH.level = 11;
        rules.MaximizeGear(*hammer, maxH);
        CHECK(maxH.level == 34);
        CHECK(!rules.Check(*hammer, maxH, true, false));
        maxH.level = 40;
        CHECK(rules.Check(*hammer, maxH, true, false) != nullptr);  // Vanilla blocks >34
        CHECK(rules.Check(*hammer, maxH, false, false) == nullptr); // Free Mode allows 35..40
    }
    const auto* rod = rules.Item(519310767279555426LL); // 云杉钓竿
    CHECK(rod && rod->Tool() && rod->dropLevel == 8 && !rod->Upgradeable());
    CHECK(!rod->ShowLevelDiamond() && rod->ShowRequiredLevel() && !rod->ShowWeight());
    CHECK(rod->maxAffixes == 3 && rod->maxNonPurple == 3);
    CHECK(rules.Format(*rod, {442516742511064750LL, 0, 6}, false) == L"稀有鱼咬钩几率增加30%");
    CHECK(rules.Format(*rod, {839627911448432948LL, 0, 6}, false) == L"金色区域扩大30%");
    CHECK(rules.Format(*rod, {901108175084073593LL, 0, 6}, false) == L"鱼线张力降低30%");
    {
        nrfw::forge::Draft rodDraft;
        rodDraft.Select(*rod, 1);
        CHECK(rodDraft.gear.level == 8 && rules.RequiredLevel(*rod, rodDraft.gear) == 8);
        CHECK(rules.TooltipAffixCap(*rod, rodDraft.gear, true) == 3);
        rules.MaximizeGear(*rod, rodDraft.gear);
        CHECK(rodDraft.gear.level == 8); // Non-upgradeable tool level untouched by MaximizeGear
    }
    const auto* calmRing = rules.Item(354700320897262116LL); // 冷静扳指
    CHECK(calmRing && calmRing->IsRing() && !calmRing->Upgradeable());
    CHECK(!calmRing->ShowLevelDiamond() && !calmRing->ShowRequiredLevel() && calmRing->ShowWeight());
    CHECK(rules.Format(*calmRing, {72764995111685221LL, 0, 10}, false) == L"附近每有一个敌人，伤害增加17%");
    {
        nrfw::forge::Gear rg{};
        rg.level = 10;
        CHECK(rules.RequiredLevel(*calmRing, rg) == 0);
        CHECK(rules.TooltipAffixCap(*calmRing, rg, true) == 0); // Unique shows plain "附魔"
        rules.MaximizeGear(*calmRing, rg);
        CHECK(rg.level == 10); // Non-upgradeable ring level untouched by MaximizeGear
    }
    item.itemGuid = hammerGuid;
    item.level = 11;
    item.rarity = 1;
    item.extraGemSlots = 0;
    item.potentialGemSlots = 1;
    item.affixCount = 2;
    item.affixes[0] = {4425643603318192696LL, 10, 0, 2};
    item.affixes[1] = {106301669951071304LL, 11, 0, 4};
    for (uint8_t r = 0; r < kMaxItemRunes; ++r) item.runes[r] = {r, 0, 0, 2};
    item.runes[0].runeGuid = 1216265613624828253LL;
    item.runes[1].runeGuid = 845996656867224042LL;
    item.runes[2].runeGuid = 1008936242857187937LL;
    item.runes[3].runeGuid = 905004433513745083LL;
    item.runes[4].runeGuid = 969122126482669651LL;
    item.runes[5].runeGuid = 841940324454559628LL;
    refresh();
    panel.Open(item.itemRef);
    CHECK(d.gear.level == 11 && d.gear.affixes.size() == 2);
    render();
    // 1:1 in-game tooltip aspect ratio and zero extra editor controls on the card.
    const double ratio = double(UI::W(panel.cardRect)) / double(std::max(1, UI::H(panel.cardRect)));
    CHECK(ratio >= 0.54 && ratio <= 0.62);
    for (const auto& t : panel.targets) {
        if (t.action == UI::Roll || t.action == UI::Exalt || t.action == UI::Remove ||
            t.action == UI::Reset || t.action == UI::Submit) {
            RECT hit{};
            CHECK(!IntersectRect(&hit, &t.rect, &panel.cardRect));
        }
    }
    // 6 socketed runes arranged in a 2-column x 3-row grid inside the tooltip card.
    std::vector<RECT> runeHits;
    std::vector<int> runeXs, runeYs;
    for (const auto& t : panel.targets) {
        if (t.action != UI::EditRune) continue;
        CHECK(t.rect.left >= panel.cardRect.left && t.rect.right <= panel.cardRect.right);
        CHECK(t.rect.top >= panel.cardRect.top && t.rect.bottom <= panel.cardRect.bottom);
        runeHits.push_back(t.rect);
        if (std::find(runeXs.begin(), runeXs.end(), t.rect.left) == runeXs.end()) runeXs.push_back(t.rect.left);
        if (std::find(runeYs.begin(), runeYs.end(), t.rect.top) == runeYs.end()) runeYs.push_back(t.rect.top);
    }
    CHECK(runeHits.size() == 6 && runeXs.size() == 2 && runeYs.size() == 3);
    press(UI::EditRune, 5);
    CHECK(panel.page == UI::Runes && panel.slot == 5 && d.gear.runes[5].runeGuid == 841940324454559628LL);
    for (int dpi : {72, 96, 144, 192}) {
        w.dpi_ = dpi;
        w.venompoolFonts_.CreateForDpi(dpi);
        CHECK(MoveWindow(w.hwnd_, 0, 0, w.S(kMinClientW), w.S(kMinClientH), FALSE));
        w.LayoutControls();
        render();
        for (int s = 0; s < 8; ++s) {
            auto it = std::find_if(panel.targets.begin(), panel.targets.end(),
                [&](const auto& t) { return t.action == UI::SelectSlot && t.arg == s; });
            CHECK(it != panel.targets.end());
        }
    }
    press(UI::SelectSlot, 5);
    CHECK(panel.slot == 5 && d.gear.runes[5].runeGuid == 841940324454559628LL);
    press(UI::SelectSlot, 6);
    CHECK(panel.slot == 6 && d.gear.runes[6].runeGuid == 0);
    press(UI::SelectSlot, 7);
    CHECK(panel.slot == 7 && d.gear.runes[7].runeGuid == 0);
    w.dpi_ = 96;
    w.venompoolFonts_.CreateForDpi(96);
    CHECK(MoveWindow(w.hwnd_, 0, 0, w.S(kMinClientW), w.S(kMinClientH), FALSE));
    w.LayoutControls();
    CHECK(!w.remoteServer_.IsRunning());
    w.SwitchTab(ActiveTab::Core);
    CHECK(!w.remoteServer_.IsRunning());
    std::puts("PASS: native Forge, cloak, affixes, durability, rules, edit scope and stale selection");
}
