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
    CHECK(rules.items.size() == 761 && rules.affixes.size() == 1071);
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
    for (const auto& [id, p] : rules.items) {
        nrfw::forge::Draft fresh;
        fresh.Select(p, 1);
        auto request = fresh.Request(p);
        CHECK(request.mode == "grant_and_forge" && request.targetGuid == id);
        CHECK(!p.unique || (!request.setAffixes && !request.setRunes && !request.setGems));
        CHECK(!rules.Check(p, fresh.gear, true, false));
    }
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
    auto mixed = d.gear;
    mixed.gems[0].level = 2;
    mixed.gems[1].level = 8;
    CHECK(rules.Fusion(mixed, 0, false) == L"≈ 伤害增加7%");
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

    CHECK(!w.remoteServer_.IsRunning());
    w.SwitchTab(ActiveTab::Core);
    CHECK(!w.remoteServer_.IsRunning());
    std::puts("PASS: native Forge, cloak, affixes, durability, rules, edit scope and stale selection");
}
