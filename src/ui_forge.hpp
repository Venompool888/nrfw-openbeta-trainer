// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% FREE / NOT FOR SALE. See LICENSE and NOTICE.
#pragma once
#include "ui_forge_text.hpp"

// Included next to the trainer's Win32 drawing and edit helpers in ui_main.cpp.
template<class Host> class NativeForge {
    using Profile = nrfw::forge::Profile;
    using Gear = nrfw::forge::Gear;
    using Sprite = nrfw::UiSprite;
    using Id = int64_t;
    enum Page { Base, Affixes, Facets, Gems, Runes, Presets };
    enum Source { Worn, Bag, Catalog };
    enum Action {
        Refresh, SourceTab, Filter, ConfigTab, Strict, Reset, Submit, Maximize, Normalize,
        Level, Rarity, Sockets, Links, Repair, Points, SelectSlot, ClearSlot, Roll, Exalt,
        Remove, Pick, Save, Erase, Unlock, EditEffect, EditRune, EditGem
    };
    enum Control { Search = 1, Query, Items, Options, LevelEdit, PointEdit, EnterSearch, EnterQuery, EnterNumber };
    struct Target { RECT rect; Action action; int arg; };
    struct Row {
        Id id;
        nrfw::ItemRefHandle ref;
        int rarity, level;
        bool worn;
        bool operator==(const Row&) const = default;
    };
    struct Option {
        Id id;
        std::wstring title, sub;
    };
    Host& host;
    HWND hwnd{}, search{}, query{}, list{}, choices{}, level{}, points{}, tips{};
    std::wstring tipText;
    std::vector<std::pair<RECT, std::wstring>> hoverText;
    ULONGLONG nextSubmit = 0;
    nrfw::forge::Catalog rules;
    nrfw::forge::Draft draft;
    nrfw::forge::Designs designs;
    bool designsReady = false, strict = true, updating = false, lockedSlot = false, needSelection = false;
    Page page = Base;
    Source source = Worn;
    int filter = -1, slot = -1;
    int left = 0, mid = 0, right = 0, width = 0, height = 0;
    RECT nameBox{}, queryBox{}, levelBox{}, pointBox{}, cardRect{};
    POINT mouse{-1, -1};
    std::vector<Row> rows;
    std::vector<Option> options;
    std::vector<Target> targets;
    bool en() const { return host.isEn_; }
    const wchar_t* T(const wchar_t* zh, const wchar_t* english) const { return en() ? english : zh; }
    int S(int px) const { return host.S(px); }
    const FontSet& Fonts() const { return host.venompoolFonts_; }
    const auto& Snap() const { return host.snapshot_; }
    const Profile* Selected() const { return rules.Item(draft.guid); }
    static int W(RECT rc) { return int(rc.right - rc.left); }
    static int H(RECT rc) { return int(rc.bottom - rc.top); }
    static std::wstring N(int n) { return std::to_wstring(n); }
    static RECT Box(int x, int y, int w, int h) { return {x, y, x + w, y + h}; }
    static int Index(HWND lb) { return int(SendMessageW(lb, LB_GETCURSEL, 0, 0)); }
    static void Move(HWND h, RECT r) { MoveWindow(h, r.left, r.top, W(r), H(r), TRUE); }
    void Redraw() { if (hwnd) InvalidateRect(hwnd, nullptr, FALSE); }
    void Say(const std::wstring& msg, bool ok = false) { host.SetToast(msg, ok); }
    bool Picker() const { return page != Base && page != Presets; }

    static LRESULT CALLBACK Proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
        auto self = reinterpret_cast<NativeForge*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            self = static_cast<NativeForge*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            self->hwnd = h;
            SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        if (!self) return DefWindowProcW(h, msg, wp, lp);
        if (msg == WM_NCDESTROY) {
            SetWindowLongPtrW(h, GWLP_USERDATA, 0);
            self->hwnd = nullptr;
            return DefWindowProcW(h, msg, wp, lp);
        }
        return self->Message(msg, wp, lp);
    }
    static LRESULT CALLBACK ListProc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR ref) {
        auto& view = *reinterpret_cast<NativeForge*>(ref);
        if (msg == WM_KEYDOWN && wp == VK_RETURN && h == view.choices) {
            view.Click(Pick, 0);
            return 0;
        }
        return DefSubclassProc(h, msg, wp, lp);
    }
    HWND CreateList(int id) {
        auto h = CreateWindowExW(0, L"LISTBOX", nullptr,
            WS_CHILD | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NODATA | LBS_OWNERDRAWFIXED | LBS_NOINTEGRALHEIGHT,
            0, 0, 1, 1, hwnd, reinterpret_cast<HMENU>(intptr_t(id)), host.hInst_, nullptr);
        ApplyDarkControlTheme(h);
        SetWindowSubclass(h, ListProc, 1, reinterpret_cast<DWORD_PTR>(this));
        return h;
    }
    bool Create() {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.hInstance = host.hInst_;
        wc.lpfnWndProc = Proc;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"NRFWNativeForge";
        if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;
        if (!CreateWindowExW(WS_EX_CONTROLPARENT, wc.lpszClassName, L"",
            WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, 0, 0, 1, 1, host.hwnd_, nullptr, host.hInst_, this)) return false;
        search = host.CreateDarkEdit(hwnd, Search, L"", EnterSearch, false, 72);
        list = CreateList(Items);
        query = host.CreateDarkEdit(hwnd, Query, L"", EnterQuery, false, 72);
        choices = CreateList(Options);
        level = host.CreateDarkEdit(hwnd, LevelEdit, L"", EnterNumber, true, 2);
        points = host.CreateDarkEdit(hwnd, PointEdit, L"", EnterNumber, true, 3);
        SetPropW(search, kPropEscClear, reinterpret_cast<HANDLE>(1));
        SetPropW(query, kPropEscClear, reinterpret_cast<HANDLE>(1));
        SetPropW(search, kPropNavList, list);
        SetPropW(query, kPropNavList, choices);
        if (!search || !list || !query || !choices || !level || !points) { Destroy(); return false; }
        tips = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
            CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, hwnd, nullptr, host.hInst_, nullptr);
        if (tips) for (auto h : {hwnd, list, choices}) {
            TOOLINFOW t{};
            t.cbSize = sizeof(t);
            t.uFlags = TTF_SUBCLASS | TTF_IDISHWND;
            t.hwnd = hwnd;
            t.uId = reinterpret_cast<UINT_PTR>(h);
            t.lpszText = LPSTR_TEXTCALLBACKW;
            SendMessageW(tips, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&t));
        }
        return true;
    }

public:
    explicit NativeForge(Host& parent) : host(parent) {}
    void Destroy() { if (hwnd) DestroyWindow(hwnd); }
    void Hide() {
        if (!hwnd) return;
        if (tips) SendMessageW(tips, TTM_POP, 0, 0);
        if (IsChild(hwnd, GetFocus()) || GetFocus() == hwnd) SetFocus(host.hwnd_);
        ShowWindow(hwnd, SW_HIDE);
    }
    void Open(nrfw::ItemRefHandle requested = {}) {
        if (!hwnd && !Create()) {
            Say(T(L"无法创建工坊窗口", L"Could not create Forge controls"));
            return;
        }
        if (!rules.Load()) {
            Say(T(L"内置装备资料读取失败", L"Cannot read the equipment catalog"));
            return;
        }
        Layout();
        if (requested.Valid()) {
            auto b = Snap().FindBagItem(requested);
            if (b && rules.Item(b->itemGuid)) {
                source = b->equipped ? Worn : Bag;
                filter = -1;
                SetWindowTextW(search, L"");
                Select(b->itemGuid, b);
            } else {
                draft = {};
                page = Base;
                needSelection = true;
                Say(T(L"这件物品不支持精修", L"This item cannot be customized"));
            }
        }
        Sync(true);
        ShowWindow(hwnd, SW_SHOW);
        host.moonknightEngine_.RequestRefreshBag();
    }
    void Layout() {
        if (!hwnd) return;
        const auto rc = host.layout_.forgeHostRc;
        width = W(rc); height = H(rc);
        left = width * 24 / 100;
        mid = left + S(10);
        right = width - width * 34 / 100;
        Move(hwnd, rc);
        if (tips) SendMessageW(tips, TTM_SETMAXTIPWIDTH, 0, S(380));
        for (auto h : {search, query, level, points, list, choices})
            SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(Fonts().body), TRUE);
        SendMessageW(list, LB_SETITEMHEIGHT, 0, S(52));
        SendMessageW(choices, LB_SETITEMHEIGHT, 0, S(49));
        nameBox = {S(12), S(83), left - S(86), S(115)};
        queryBox = {right + S(13), S(83), width - S(13), S(115)};
        levelBox = {width - S(123), S(99), width - S(52), S(131)};
        pointBox = levelBox;
        OffsetRect(&pointBox, 0, S(224));
        Move(list, {S(9), S(125), left - S(9), height - S(33)});
        PositionInputs();
        Redraw();
    }
    bool FocusSearch(bool leftSide) {
        if (!hwnd) return false;
        auto h = leftSide || page == Base ? search : query;
        SetFocus(h);
        SendMessageW(h, EM_SETSEL, 0, -1);
        return true;
    }
    void Sync(bool reopening = false) {
        if (!hwnd || rules.items.empty()) return;
        const auto* p = Selected();
        const auto before = draft.gear;
        if (p) draft.Sync(*p, Snap());
        if (!draft.guid && source == Worn && !HasWorn()) source = Bag;
        RebuildRows();
        if (!draft.guid && !needSelection && !rows.empty()) { SelectRow(0); return; }
        // Inventory and durability updates must not move the user's cursor
        // in a long result list. Only rebuild when the editable gear changed.
        if (!reopening && p && draft.guid && before == draft.gear && (page != Runes || lockedSlot == RuneLocked(slot))) {
            ShowWindow(list, rows.empty() ? SW_HIDE : SW_SHOW);
            Redraw();
            return;
        }
        Update();
    }
    void Language() {
        if (!hwnd) return;
        RebuildRows();
        InvalidateRect(list, nullptr, FALSE);
        Update();
    }
    void Wheel(WPARAM wp, LPARAM lp) {
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(hwnd, &pt);
        HWND h = pt.x < left ? list : (pt.x >= right && page != Base ? choices : nullptr);
        if (h) {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            int index = int(SendMessageW(h, LB_GETTOPINDEX, 0, 0));
            SendMessageW(h, LB_SETTOPINDEX, std::max(0, index + (delta > 0 ? -3 : 3)), 0);
        }
    }

private:
    void PositionInputs() {
        updating = true;
        auto place = [&](HWND edit, RECT r, bool show, const wchar_t* cue) {
            InflateRect(&r, -S(7), -S(6));
            Move(edit, r);
            SendMessageW(edit, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(cue));
            ShowWindow(edit, show ? SW_SHOW : SW_HIDE);
        };
        place(search, nameBox, true, T(L"搜索装备", L"Find gear"));
        place(query, queryBox, page != Base, page == Presets ? T(L"预设名称", L"Design name") : T(L"搜索名称或效果", L"Search name or effect"));
        const auto* p = Selected();
        place(level, levelBox, page == Base && p, L"");
        place(points, pointBox, page == Base && p && p->potential, L"");
        if (GetFocus() != level) SetWindowTextW(level, N(draft.gear.level).c_str());
        if (GetFocus() != points) SetWindowTextW(points, N(draft.gear.points).c_str());
        Move(choices, {right + S(10), S(page == Presets ? 168 : 196), width - S(10), height - S(98)});
        ShowWindow(list, rows.empty() ? SW_HIDE : SW_SHOW);
        ShowWindow(choices, page != Base && !options.empty() ? SW_SHOW : SW_HIDE);
        updating = false;
    }
    bool HasWorn() const {
        for (const auto& b : Snap().bagItems) if (b.equipped && rules.Item(b.itemGuid)) return true;
        return false;
    }
    void Select(Id id, const nrfw::BagItemSnapshot* b) {
        auto p = rules.Item(id);
        if (!p || (b && (!b->itemRef.Valid() || b->itemGuid != id))) return;
        draft.Select(*p, Snap().worldRevision, b);
        needSelection = false;
        page = Base;
        slot = -1;
        ClearQuery();
    }
    void SelectRow(int i) {
        if (i < 0 || i >= int(rows.size())) return;
        const auto& row = rows[i];
        auto b = Snap().FindBagItem(row.ref);
        if (source != Catalog && (!b || row.id != b->itemGuid)) return;
        Select(row.id, source == Catalog ? nullptr : b);
        SendMessageW(list, LB_SETCURSEL, i, 0);
        Update();
    }
    void ClearQuery() {
        updating = true;
        SetWindowTextW(query, L"");
        updating = false;
    }
    void ChangePage(Page next, int index = -1) {
        page = next;
        slot = index >= 0 ? index : (page == Runes ? 0 : -1);
        ClearQuery();
        if (page == Presets) designsReady = designs.Load(rules);
        Update();
    }
    static bool Match(const nrfw::forge::Named& n, const std::wstring& token) {
        return ContainsAsciiICase(n.zh.c_str(), token) || ContainsAsciiICase(n.en.c_str(), token)
            || ContainsAsciiICase(n.key.c_str(), token);
    }
    void RebuildRows() {
        auto tokens = SplitSearchTokens(GetEditText(search));
        auto previous = std::move(rows);
        rows.clear();
        int selected = -1;
        auto add = [&](const Profile& p, const nrfw::BagItemSnapshot* b) {
            if (filter >= 0 && p.GemIndex() != filter) return;
            for (const auto& t : tokens) {
                if (Match(p, t) || ContainsAsciiICase(p.subtype.c_str(), t)) continue;
                const auto* item = nrfw::FindCatalogItemByGuid(p.guid);
                if (item && ContainsAsciiICase(item->subTag, t)) continue;
                bool found = false;
                if (b) for (size_t i = 0; i < std::min<size_t>(b->affixCount, nrfw::kMaxItemAffixes); ++i) {
                    auto a = nrfw::forge::Lookup(rules.affixes, b->affixes[i].guid);
                    if (a && Match(*a, t)) { found = true; break; }
                }
                if (!found) return;
            }
            if (draft.guid == p.guid && (b ? draft.ref == b->itemRef : draft.New())) selected = int(rows.size());
            rows.push_back({p.guid, b ? b->itemRef : nrfw::ItemRefHandle{},
                            b ? b->rarity : p.unique ? 3 : 0, b ? b->level : 0, b && b->equipped});
        };
        if (source == Catalog) {
            for (const auto& pair : rules.items) add(pair.second, nullptr);
        } else {
            for (const auto& b : Snap().bagItems) {
                if (!b.itemRef.Valid() || (source == Worn && !b.equipped)) continue;
                if (auto p = rules.Item(b.itemGuid)) add(*p, &b);
            }
        }
        if (previous != rows || Index(list) != selected) SetList(list, int(rows.size()), selected);
    }
    static void SetList(HWND h, int count, int index) {
        int top = int(SendMessageW(h, LB_GETTOPINDEX, 0, 0));
        SendMessageW(h, WM_SETREDRAW, FALSE, 0);
        SendMessageW(h, LB_SETCOUNT, count, 0);
        SendMessageW(h, LB_SETCURSEL, index, 0);
        RECT r{};
        GetClientRect(h, &r);
        int visible = H(r) / std::max(1, int(SendMessageW(h, LB_GETITEMHEIGHT, 0, 0)));
        if (index < 0 || (index >= top && index < top + visible))
            SendMessageW(h, LB_SETTOPINDEX, index < 0 ? 0 : top, 0);
        SendMessageW(h, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(h, nullptr, FALSE);
    }

    bool RuneLocked(int index) const {
        const auto* b = draft.Live(Snap());
        return b && index >= 0 && index < int(b->runes.size()) && (b->runes[index].flags & 1);
    }
    bool Insert(Gear& g, const Profile& p, Id id) const {
        if (page == Affixes) {
            if (p.unique || !g.rarity) return false;
            if (slot >= 0 && slot < int(g.affixes.size())) g.affixes[slot].guid = id;
            else g.affixes.push_back({id, 0, 10});
        } else if (page == Facets) {
            if (p.unique) return false;
            g.facet = {id, 0, 1};
        } else if (page == Runes) {
            if (slot < 0 || slot >= p.runeSlots || RuneLocked(slot)) return false;
            g.runes[slot] = {uint8_t(slot), id, true};
        } else if (page == Gems) {
            auto gem = nrfw::forge::Lookup(rules.gems, id);
            if (!gem) return false;
            nrfw::EditGemSpec m{id, gem->affix[p.GemIndex()], int16_t(std::min(g.level, 10)), 0};
            if (slot >= 0 && slot < int(g.gems.size())) g.gems[slot] = m;
            else g.gems.push_back(m);
        } else return false;
        return !rules.Check(p, g, strict, en());
    }
    std::wstring Category(int index) const {
        const wchar_t* zh[] = {L"武器", L"盾牌", L"副手", L"身体护甲", L"头盔", L"护腿", L"手套", L"戒指"};
        const wchar_t* english[] = {L"Weapon", L"Shield", L"Offhand", L"Chest", L"Helm", L"Legs", L"Gloves", L"Ring"};
        return index < 0 || index > 7 ? T(L"全部", L"All") : T(zh[index], english[index]);
    }
    std::wstring Type(const Profile& p) const {
        const wchar_t* zh[] = {L"", L"布甲", L"皮甲", L"锁甲", L"板甲"};
        const wchar_t* english[] = {L"", L"Cloth", L"Leather", L"Mesh", L"Plate"};
        auto s = Category(p.GemIndex());
        if (p.weaponClass > 0) {
            if (auto cls = rules.WeaponClassName(p.weaponClass, en()); !cls.empty()) s = cls;
        }
        if (p.material) s = std::wstring(T(zh[p.material], english[p.material])) + L"  ·  " + s;
        if (p.twoHanded) s += T(L"  ·  双手", L"  ·  2H");
        return s;
    }
    void BuildOptions() {
        options.clear();
        lockedSlot = page == Runes && RuneLocked(slot);
        const Profile* p = Selected();
        if (page == Presets && designsReady) {
            for (auto& d : designs.rows) {
                const auto item = rules.Item(d.guid);
                if (item) options.push_back({d.guid, d.name, item->Name(en()) + L"  ·  Lv." + N(d.gear.level)});
            }
        } else if (p && Picker()) {
            const auto tokens = SplitSearchTokens(GetEditText(query));
            const auto& g = draft.gear;
            auto matches = [&](Id id, const nrfw::forge::Named& row, const std::wstring& extra = {}) {
                for (const auto& t : tokens) if (!Match(row, t) && !ContainsAsciiICase(extra.c_str(), t)) return false;
                Gear test = g;
                return Insert(test, *p, id);
            };
            if (page == Affixes || page == Facets) {
                for (const auto& [id, a] : rules.affixes) {
                    if ((page == Facets ? a.type != 3 : !a.Selectable()) || !matches(id, a)) continue;
                    nrfw::EditAffixSpec roll{id, 0, int16_t(page == Facets ? 1 : 10)};
                    if (page == Affixes && slot >= 0 && slot < int(g.affixes.size())) {
                        roll.level = g.affixes[slot].level;
                        roll.exaltStacks = g.affixes[slot].exaltStacks;
                    }
                    auto sub = a.Detail(en());
                    if (sub.empty()) sub = std::wstring(en() ? nrfw::AffixTypeNameEn(a.type) : nrfw::AffixTypeNameZh(a.type))
                        + L"   ·   T" + N(roll.level) + (a.group ? L"   ·   " + std::wstring(T(L"互斥组 ", L"Group ")) + N(a.group) : L"");
                    options.push_back({id, rules.Format(*p, roll, en()), sub});
                }
            } else if (page == Gems) {
                for (const auto& [id, gem] : rules.gems) {
                    auto effect = rules.Format(*p, {gem.affix[p->GemIndex()], 0, int16_t(std::min(g.level, 10))}, en());
                    if (matches(id, gem, effect)) options.push_back({id, gem.Name(en()), effect});
                }
            } else if (page == Runes) {
                for (const auto& [id, rune] : rules.runes) {
                    if (matches(id, rune)) options.push_back({id, rune.Name(en()), T(L"专注消耗  ", L"Focus cost  ")
                        + nrfw::forge::Decimal(rune.focus)});
                }
            }
        }
        SetList(choices, int(options.size()), options.empty() ? -1 : 0);
    }
    void Update() {
        targets.clear();
        BuildOptions();
        PositionInputs();
        Redraw();
    }
    const wchar_t* Blocker() const {
        auto p = Selected();
        if (!p) return T(L"请选择一件装备", L"Select equipment");
        if (draft.stale || draft.world != Snap().worldRevision || (!draft.New() && !draft.Live(Snap())))
            return T(L"装备已变动，请重新选择", L"Gear changed. Reselect the item.");
        if (draft.unresolved) return T(L"装备数据不完整，请刷新", L"Missing gear data. Refresh first.");
        if (!Snap().inWorld || !Snap().writeAllowed) return T(L"只读预览", L"Read only");
        if (draft.New() && !Snap().simBridgeReady && !Snap().coopAvailable)
            return T(L"等待锻造就绪", L"Waiting for game");
        if (!draft.New() && !draft.Dirty()) return T(L"尚未修改", L"No changes");
        if (const auto* b = draft.Live(Snap()); b && !b->hasEnchantment && !p->unique) {
            auto r = draft.Request(*p);
            if (r.setAffixes || r.hasFacet || r.setGems || r.setStoredPotential || r.setPotentialGemSlots || r.setFusionLinks)
                return T(L"该装备没有附魔数据", L"No enchantment data");
        }
        return rules.Check(*p, draft.gear, strict, en());
    }
    bool CanSubmit() const { return !Blocker(); }
    void Apply() {
        if (auto error = Blocker()) { Say(error); return; }
        if (GetTickCount64() < nextSubmit) return;
        auto p = Selected();
        const auto req = draft.Request(*p);
        if (!host.moonknightEngine_.RequestCustomizeGear(draft.world, req)) {
            Say(T(L"提交失败，请检查当前角色和装备", L"Request rejected. Check the character and item."));
            return;
        }
        nextSubmit = GetTickCount64() + GetDoubleClickTime();
        Say(T(L"已提交工坊修改，等待背包回读", L"Forge request queued. Waiting for inventory."), true);
    }
    void PickOption() {
        int i = Index(choices);
        if (i < 0 || i >= int(options.size())) return;
        const auto id = options[i].id;
        if (page == Presets && i < int(designs.rows.size())) {
            const auto& d = designs.rows[i];
            if (d.guid != draft.guid || draft.stale) {
                source = Catalog;
                Select(id, nullptr);
                RebuildRows();
            }
            const auto live = draft.Live(Snap());
            auto g = d.gear;
            for (int j = 0; j < int(g.runes.size()); ++j) {
                if (RuneLocked(j) || j >= Selected()->runeSlots) g.runes[j] = draft.original.runes[j];
            }
            g.repair = !live;
            draft.gear = std::move(g);
            ChangePage(Base);
            return;
        }
        if (const auto* p = Selected()) {
            Gear g = draft.gear;
            if (Insert(g, *p, id)) {
                draft.gear = std::move(g);
                if (page == Runes) slot = (slot + 1) % std::max(1, p->runeSlots);
                else slot = -1;
                ClearQuery();
                Update();
            }
        }
    }
    void SaveDesign(bool erase) {
        if (!designsReady) return;
        auto rowsCopy = designs.rows;
        if (erase) {
            const int i = Index(choices);
            if (i < 0 || i >= int(rowsCopy.size())) return;
            if (MessageBoxW(hwnd, rowsCopy[i].name.c_str(), T(L"删除此预设？", L"Delete this design?"),
                MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON2) != IDYES) return;
            rowsCopy.erase(rowsCopy.begin() + i);
        } else if (auto p = Selected()) {
            if (auto error = rules.Check(*p, draft.gear, strict, en())) { Say(error); return; }
            auto name = GetEditText(query);
            if (name.empty()) name = p->Name(en()) + L"  Lv." + N(draft.gear.level);
            rowsCopy.insert(rowsCopy.begin(), {name, draft.guid, draft.gear});
        } else return;
        if (!designs.Save(std::move(rowsCopy), rules)) { Say(T(L"预设保存失败", L"Could not save designs")); return; }
        ClearQuery();
        Say(erase ? T(L"预设已删除", L"Design removed") : T(L"预设已保存", L"Design saved"), true);
        Update();
    }
    void FixConflicts(const Profile& p) {
        auto& g = draft.gear;
        auto old = g;
        if (!p.unique) {
            g.affixes.clear();
            g.facet = {};
        }
        g.gems.clear();
        g.SetSockets(p, std::clamp(g.sockets, p.sockets && (p.unique || !g.rarity) ? 1 : 0, rules.MaxSockets(p, g)));
        for (int i = 0; i < p.runeSlots; ++i)
            if (!RuneLocked(i)) g.runes[i] = {uint8_t(i), 0, old.runes[i].unlocked};
        auto keep = [&](Gear trial) {
            if (!rules.Check(p, trial, true, en())) g = std::move(trial);
        };
        if (!p.unique) {
            auto trial = g;
            trial.facet = old.facet;
            keep(std::move(trial));
            for (auto a : old.affixes) { trial = g; trial.affixes.push_back(a); keep(std::move(trial)); }
        }
        for (auto gem : old.gems) { auto trial = g; trial.gems.push_back(gem); keep(std::move(trial)); }
        for (int i = 0; i < p.runeSlots; ++i) {
            auto trial = g;
            trial.runes[i] = old.runes[i];
            keep(std::move(trial));
        }
    }
    void Click(Action action, int arg) {
        auto p = Selected();
        auto& g = draft.gear;
        switch (action) {
        case Refresh: host.moonknightEngine_.RequestRefreshBag(); Sync(); return;
        case SourceTab:
            source = Source(arg);
            filter = -1;
            SetWindowTextW(search, L"");
            RebuildRows();
            if (!rows.empty()) SelectRow(0);
            else { draft = {}; ChangePage(Base); }
            return;
        case Filter: {
            HMENU menu = CreatePopupMenu();
            if (!menu) return;
            for (int i = -1; i < 8; ++i) AppendMenuW(menu, MF_STRING | (filter == i ? MF_CHECKED : 0), i + 2, Category(i).c_str());
            POINT pos{nameBox.right, nameBox.bottom};
            ClientToScreen(hwnd, &pos);
            int choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, pos.x, pos.y, 0, hwnd, nullptr);
            DestroyMenu(menu);
            if (choice) { filter = choice - 2; RebuildRows(); PositionInputs(); Redraw(); }
            return;
        }
        case ConfigTab: ChangePage(Page(arg)); return;
        case EditEffect: ChangePage(Affixes, arg); return;
        case EditRune: ChangePage(Runes, arg); return;
        case EditGem: ChangePage(Gems, arg); return;
        case Strict: strict = !strict; Update(); return;
        case Pick: PickOption(); return;
        case Save: case Erase: SaveDesign(action == Erase); return;
        case Submit: Apply(); return;
        default: break;
        }
        if (!p) return;
        switch (action) {
        case Reset:
            if (auto b = draft.Live(Snap())) Select(p->guid, b);
            else if (draft.New()) Select(p->guid, nullptr);
            else { draft = {}; Sync(); }
            break;
        case Maximize: g.Maximize(); break;
        case Normalize: FixConflicts(*p); break;
        case Level: g.level = std::clamp(g.level + arg, 1, nrfw::kMaxItemLevel); break;
        case Points: g.points = std::clamp(g.points + arg, 0, nrfw::kMaxStoredPotential); break;
        case Rarity: {
            Gear trial = g;
            trial.rarity = arg;
            if (arg == 0 && !g.affixes.empty()) { Say(T(L"切回普通品质前请移除词条", L"Remove affixes before switching to Common.")); return; }
            if (arg == 1 && rules.Regular(g) != int(g.affixes.size())) { Say(T(L"请先移除染疫词条", L"Remove Plagued affixes first.")); return; }
            int count = std::min(g.sockets, rules.MaxSockets(*p, trial));
            if (p->sockets && arg == 0) count = std::max(1, count);
            if (count < int(g.gems.size())) { Say(T(L"请先移除多余宝石", L"Remove excess gems first.")); return; }
            trial.SetSockets(*p, count);
            g = std::move(trial);
            break;
        }
        case Sockets: g.SetSockets(*p, arg); break;
        case Links: g.links = arg; break;
        case Repair: g.repair = !g.repair; break;
        case SelectSlot: slot = arg; break;
        case Unlock:
            if (slot >= 0 && slot < p->runeSlots && !RuneLocked(slot) && !g.runes[slot].runeGuid)
                g.runes[slot].unlocked = !g.runes[slot].unlocked;
            break;
        case ClearSlot:
            if (page == Runes && slot >= 0 && slot < p->runeSlots && !RuneLocked(slot)) g.runes[slot].runeGuid = 0;
            if (page == Gems && slot >= 0 && slot < int(g.gems.size())) { g.gems.erase(g.gems.begin() + slot); slot = -1; }
            if (page == Facets) g.facet = {};
            break;
        case Remove:
            if (!p->unique && arg >= 0 && arg < int(g.affixes.size())) { g.affixes.erase(g.affixes.begin() + arg); slot = -1; }
            break;
        case Roll: case Exalt: {
            if (arg < -1 || arg >= int(g.affixes.size())) return;
            auto& a = arg < 0 ? g.facet : g.affixes[arg];
            if (action == Roll) a.level = int16_t(a.level % nrfw::kMaxAffixTier + 1);
            else a.exaltStacks = int16_t((a.exaltStacks + 1) % (nrfw::kMaxAffixExalt + 1));
            break;
        }
        default: return;
        }
        Update();
    }

    void Label(HDC dc, RECT r, const std::wstring& s, HFONT font, COLORREF color, UINT align = DT_LEFT) const {
        DrawTextStyled(dc, s.c_str(), r, font, color, align | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    }
    void SpriteAt(HDC dc, Sprite s, int x, int y, int size) {
        host.DrawUiSprite(dc, s, Box(x, y, size, size));
    }
    void Icon(HDC dc, Id id, RECT r, int rarity = -1) {
        if (rarity >= 0) {
            host.DrawUiSprite(dc, RaritySlotSprite(uint8_t(rarity)), r, 255, false);
            InflateRect(&r, -S(2), -S(2));
        }
        const int idx = nrfw::FindItemIconAssetIndex(id);
        if (idx >= 0) host.moonknightAssets_.DrawSprite(dc, uint32_t(idx), r, 255, true);
        else host.DrawUiSprite(dc, Sprite::PipDiamondOn, r);
    }
    void DrawRow(const DRAWITEMSTRUCT& dis) {
        const int i = int(dis.itemID);
        const auto dc = dis.hDC;
        const RECT r = dis.rcItem;
        const bool chosen = (dis.itemState & ODS_SELECTED) != 0;
        FillSolidRect(dc, r, chosen ? kBgRowSelected : (i & 1) ? kBgRowAlt : kBgCard);
        if (i < 0) return;
        if (chosen) FillSolidRect(dc, Box(r.left, r.top + S(4), S(2), H(r) - S(8)), kAccentGold);
        if (dis.CtlID == Items && i < int(rows.size())) {
            const auto& row = rows[i];
            auto p = rules.Item(row.id);
            if (!p) return;
            Icon(dc, row.id, Box(r.left + S(8), r.top + S(6), S(40), S(40)), row.rarity);
            Label(dc, {r.left + S(55), r.top + S(4), r.right - S(5), r.top + S(27)}, p->Name(en()),
                Fonts().bodyBold, row.rarity ? RarityColor(uint8_t(row.rarity)) : kTextPrimary);
            std::wstring sub = Type(*p);
            if (row.level) sub = L"Lv." + N(row.level) + L"   ·   " + sub;
            if (row.worn && source == Bag) sub += T(L"  ·  已穿戴", L"  ·  Worn");
            Label(dc, {r.left + S(55), r.top + S(26), r.right - S(5), r.bottom - S(4)}, sub, Fonts().small, kTextSecondary);
        } else if (dis.CtlID == Options && i < int(options.size())) {
            const auto& opt = options[i];
            int x = r.left + S(11);
            if (page == Gems || page == Runes || page == Presets) {
                Icon(dc, opt.id, Box(x, r.top + S(7), S(35), S(35)));
                x += S(42);
            } else {
                auto e = nrfw::forge::Lookup(rules.affixes, opt.id);
                const auto icon = e && e->type == 2 ? Sprite::EnchantBadgeCurse :
                    page == Facets ? Sprite::EnchantBadgeGold : Sprite::EnchantBadgeBlue;
                SpriteAt(dc, icon, x, r.top + S(14), S(21));
                x += S(28);
            }
            const RECT title{x, r.top + S(3), r.right - S(6), r.top + S(26)};
            const RECT sub{x, r.top + S(25), r.right - S(6), r.bottom - S(3)};
            const auto def = page == Affixes || page == Facets ? nrfw::forge::Lookup(rules.affixes, opt.id) : nullptr;
            if (def) forge_ink::Draw(dc, title, opt.title, Fonts().body, forge_ink::EffectColor(def), def, en());
            else Label(dc, title, opt.title, Fonts().body, chosen ? kAccentGoldHover : kTextPrimary);
            if (page == Gems || (def && !def->detailZh.empty()))
                forge_ink::Draw(dc, sub, opt.sub, Fonts().small, forge_ink::cyan, def, en(), true);
            else Label(dc, sub, opt.sub, Fonts().small, kTextSecondary);
        }
    }

    void Button(HDC dc, RECT r, const std::wstring& text, Action a, int arg = 0,
                bool selected = false, bool enabled = true, bool primary = false) {
        const bool hot = enabled && PtInRect(&r, mouse);
        if (enabled) targets.push_back({r, a, arg});
        if (primary) DrawBurnishedBrassButton(dc, r, S(6), hot, false, !enabled);
        else DrawRoundRect(dc, r, S(5), selected ? kAccentGoldDim : hot ? kBtnHover : kBtnBg,
                selected ? kBorderGold : hot ? kBorderHover : kBorderSubtle);
        Label(dc, r, text, primary ? Fonts().bodyBold : en() && W(r) <= S(62) ? Fonts().smallBold : Fonts().body,
              !enabled ? kTextMuted : primary ? kTextDark : hot || selected ? kAccentGoldHover : kTextPrimary, DT_CENTER);
    }
    void Well(HDC dc, RECT rect, HWND edit) {
        DrawInputWell(dc, rect, S(6), GetFocus() == edit);
    }
    RECT Segment(int x, int y, int end, int h, int i, int count) const {
        int step = end - x + S(3);
        return {x + i * step / count, y, x + (i + 1) * step / count - S(3), y + h};
    }
    void PaintSources(HDC dc) {
        const int pad = S(12), last = left - pad;
        host.DrawPainterlySurface(dc, Box(0, 0, left, height), S(9), kBgCard);
        SpriteAt(dc, Sprite::NavTabInventory, pad, S(11), S(21));
        Label(dc, {S(40), S(5), last - S(60), S(37)}, T(L"选择装备", L"Equipment"), Fonts().section, kTextSection);
        Button(dc, {last - S(60), S(9), last, S(35)}, T(L"刷新", L"Refresh"), Refresh);
        const wchar_t* sources[] = {T(L"穿戴", L"Worn"), T(L"背包", L"Bag"), T(L"新锻造", L"New")};
        for (int i = 0; i < 3; ++i)
            Button(dc, Segment(pad, S(44), last, S(30), i, 3), sources[i], SourceTab, i, source == i);
        Well(dc, nameBox, search);
        Button(dc, {nameBox.right + S(5), nameBox.top, last, nameBox.bottom}, Category(filter) + L" ▾", Filter, 0, filter >= 0);
        if (rows.empty()) {
            Label(dc, {pad, S(146), last, S(199)}, T(L"未找到装备", L"No equipment found"), Fonts().body, kTextSecondary, DT_CENTER);
            Button(dc, {pad, S(208), last, S(240)}, T(L"浏览锻造图鉴", L"Browse catalog"), SourceTab, Catalog);
        }
        Label(dc, {pad, height - S(30), last, height - S(3)}, N(int(rows.size())) +
              T(L" 件装备", rows.size() == 1 ? L" item" : L" items"), Fonts().small, kTextSecondary);
        Label(dc, {pad, height - S(30), last, height - S(3)}, L"Ctrl + F", Fonts().mono, kTextMutedLift, DT_RIGHT);
    }
    void PaintBase(HDC dc, const Profile& p) {
        const int x = right + S(14), end = width - S(14);
        const auto& g = draft.gear;
        auto heading = [&](int y, const std::wstring& s, const std::wstring& note = {}) {
            RECT line{x, S(y), end, S(y + 25)};
            Label(dc, line, s, Fonts().bodyBold, kTextSection);
            Label(dc, line, note, Fonts().small, kTextSecondary, DT_RIGHT);
        };
        auto number = [&](RECT r, HWND h, Action a, int delta, const wchar_t* caption) {
            Label(dc, {x, r.top, r.left - S(43), r.bottom}, caption, Fonts().bodyBold, kTextSection);
            Well(dc, r, h);
            Button(dc, {r.left - S(39), r.top, r.left - S(5), r.bottom}, L"−", a, -delta);
            Button(dc, {r.right + S(5), r.top, end, r.bottom}, L"+", a, delta);
        };
        number(levelBox, level, Level, 1, T(L"装备等级", L"Gear level"));
        heading(145, T(L"稀有度", L"Rarity"), p.unique ? T(L"固有品质", L"Innate") : L"");
        for (int i = 0; i < 4; ++i)
            Button(dc, Segment(x, S(174), end, S(31), i, 4), RarityName(uint8_t(i), en()), Rarity, i, g.rarity == i,
                   !p.unique && i <= p.maxRarity);
        const int max = rules.MaxSockets(p, g);
        heading(216, T(L"宝石孔位", L"Gem sockets"), !p.sockets ? T(L"不支持", L"Unavailable") :
                !p.unique && g.rarity ? T(L"常规词条与孔位共用 4 格", L"Shared with affixes") : T(L"最多 4 孔", L"Up to 4 sockets"));
        for (int i = 0; i < 5; ++i)
            Button(dc, Segment(x, S(245), end, S(31), i, 5), N(i), Sockets, i, i == g.sockets,
                   p.sockets && i <= max && i >= int(g.gems.size()) && (i || (g.rarity > 0 && !p.unique)));
        Label(dc, {x, S(282), end - S(151), S(315)}, T(L"融合链接", L"Fusion links"), Fonts().bodyBold, kTextSection);
        for (int i = 0; i <= 2; ++i)
            Button(dc, Segment(end - S(144), S(285), end, S(28), i, 3), N(i), Links, i, i == g.links,
                   p.links && !g.rarity && i <= g.MaxLinks(p));
        if (p.potential) number(pointBox, points, Points, 10, T(L"存储潜能", L"Potential"));
        else heading(325, T(L"存储潜能", L"Potential"), T(L"不适用", L"Unavailable"));
        auto live = draft.Live(Snap());
        Button(dc, {x, S(371), end, S(403)}, (g.repair ? L"✓  " : L"") + std::wstring(T(L"应用时修满耐久", L"Repair on apply")),
               Repair, 0, g.repair, live ? live->hasDurability : p.durability > 0);
        Button(dc, Segment(x, S(417), end, S(33), 0, 2), T(L"一键满强化", L"Max rolls"), Maximize);
        Button(dc, Segment(x, S(417), end, S(33), 1, 2), T(L"修正冲突", L"Fix conflicts"), Normalize);
        host.DrawPainterlyDivider(dc, {x, S(463), end, S(469)});
        if (height - S(64) >= S(496)) {
            Label(dc, {x, S(474), end, S(496)}, T(L"点左侧卡片词条、宝石或符文即可直接编辑。", L"Click affixes, gems or runes on the card to edit."),
                  Fonts().small, kTextSecondary);
        }
    }
    void PaintFooter(HDC dc, int x, int end) {
        const auto error = Blocker();
        const bool fresh = draft.New();
        const int btnW = en() ? S(116) : S(96);
        const int resetW = S(64);
        const int bx = end - btnW - S(6) - resetW;
        host.DrawPainterlyDivider(dc, {x, height - S(60), end, height - S(55)}, 150);
        if (error) hoverText.emplace_back(Box(x, height - S(52), std::max(0, bx - x - S(6)), S(40)), error);
        Button(dc, {bx, height - S(48), bx + resetW, height - S(12)}, T(L"重置", L"Reset"), Reset, 0, false, Selected() != nullptr);
        Button(dc, {end - btnW, height - S(48), end, height - S(12)}, fresh ?
            T(L"锻造新装备", L"Forge new") : T(L"应用修改", L"Apply changes"), Submit, 0, false, !error, true);
        Label(dc, {x, height - S(50), bx - S(6), height - S(12)}, error ? error :
             (fresh ? T(L"新锻造 · 加入背包", L"New item") : T(L"改造中 · 未应用", L"Unsaved changes")),
             Fonts().smallBold, error ? (draft.stale ? kTextAlert : kTextSecondary) : kAccentGoldHover);
    }
    void PaintOptions(HDC dc) {
        const int x = right + S(13), end = width - S(13);
        host.DrawPainterlySurface(dc, {right, 0, width, height}, S(9), kBgCard);
        SpriteAt(dc, Sprite::ExaltedTierCrest, x, S(8), S(24));
        Label(dc, {x + S(30), S(6), end - S(106), S(37)}, T(L"装备定制", L"Customize"), Fonts().section, kTextSection);
        Button(dc, {end - S(100), S(9), end, S(35)}, strict ? T(L"✓ 严格模式", L"✓ Strict") : T(L"自由模式", L"Free mode"), Strict, 0, strict);
        const wchar_t* tabs[] = {T(L"基础", L"Base"), T(L"词条", L"Affix"), T(L"切面", L"Facet"),
            T(L"宝石", L"Gems"), T(L"符文", L"Rune"), T(L"预设", L"Saved")};
        auto p = Selected();
        for (int i = 0; i < 6; ++i) {
            bool enabled = i == Presets || (p && (i == Base || (i == Gems && p->sockets) || (i == Runes && p->runeSlots) ||
                ((i == Affixes || i == Facets) && !p->unique && p->bit)));
            Button(dc, Segment(x, S(44), end, S(30), i, 6), tabs[i], ConfigTab, i, page == i, enabled);
        }
        if (page == Base) {
            if (p) PaintBase(dc, *p);
            PaintFooter(dc, x, end);
            return;
        }
        Well(dc, queryBox, query);
        const auto& g = draft.gear;
        bool selected = Index(choices) >= 0;
        std::wstring empty = T(L"没有匹配的选项", L"No matching options");
        if (page == Presets) {
            Button(dc, {x, S(124), end, S(156)}, T(L"保存当前预设", L"Save current design"), Save, 0, false, designsReady && p);
            empty = designsReady ? T(L"尚未保存预设", L"No saved designs") : T(L"无法读取预设文件", L"Cannot load saved designs");
            Button(dc, {x, height - S(92), x + S(88), height - S(62)}, T(L"删除", L"Delete"), Erase, 0, false, selected);
        } else if (p) {
            bool aff = page == Affixes, rune = page == Runes, gem = page == Gems;
            int count = aff ? int(g.affixes.size()) : rune ? p->runeSlots : gem ? int(g.gems.size()) : 0;
            bool add = aff || (gem && count < g.sockets);
            int n = count + int(add);
            for (int i = 0; i < n; ++i) {
                int pos = i == count ? -1 : i;
                Button(dc, Segment(x, S(123), end, S(28), i, n), pos < 0 ? L"+" : N(i + 1),
                       SelectSlot, pos, slot == pos);
            }
            bool removable = false;
            bool showRollControls = false;
            int rollIndex = 0;
            nrfw::EditAffixSpec rollSpec{};
            std::wstring text;
            if (gem || rune) {
                if (slot >= 0 && slot < count) {
                    const auto& tableId = gem ? g.gems[slot].gemGuid : g.runes[slot].runeGuid;
                    const nrfw::forge::Named* row = nullptr;
                    if (gem) row = nrfw::forge::Lookup(rules.gems, tableId);
                    else row = nrfw::forge::Lookup(rules.runes, tableId);
                    text = row ? row->Name(en()) : T(L"空槽位", L"Empty slot");
                    removable = row && (gem || !RuneLocked(slot));
                    if (rune && !row && !RuneLocked(slot))
                        Button(dc, {end - S(95), S(156), end, S(184)}, g.runes[slot].unlocked ? T(L"已解锁", L"Unlocked") :
                            T(L"解锁", L"Unlock"), Unlock, 0, g.runes[slot].unlocked);
                    if (rune && RuneLocked(slot)) empty = T(L"固有符文已锁定", L"Innate rune is locked");
                } else if (gem && !g.sockets) empty = T(L"请先在基础页开启宝石孔", L"Open a socket in Base first");
                else if (gem && !add) empty = T(L"选择一个孔位替换宝石", L"Select a socket to replace a gem");
            } else if (aff) {
                if (!g.rarity) empty = T(L"请先选择魔法或染疫品质", L"Choose Magic or Plagued first");
                else if (slot >= 0 && slot < int(g.affixes.size())) {
                    showRollControls = true;
                    rollIndex = slot;
                    rollSpec = g.affixes[slot];
                    text = rules.Format(*p, rollSpec, en());
                } else if (slot < 0 && options.empty() && GetWindowTextLengthW(query) == 0) {
                    empty = T(L"请先选择要替换的词条", L"Select an affix to replace");
                }
            } else if (page == Facets) {
                if (g.facet.guid != 0) {
                    showRollControls = true;
                    rollIndex = -1;
                    rollSpec = g.facet;
                    text = rules.Format(*p, g.facet, en());
                } else {
                    text = T(L"未设置切面", L"No facet selected");
                }
            }
            if (text.empty()) text = (slot < 0 ? T(L"新增", L"Add") : T(L"替换", L"Replace")) +
                std::wstring(L"   ·   ") + N(int(options.size())) + T(L" 个可选", L" available");
            if (showRollControls) {
                int cx = end;
                auto ctrl = [&](int sz, const std::wstring& s, Action act, bool gold = false) {
                    Button(dc, {cx - S(sz), S(156), cx, S(184)}, s, act, rollIndex, gold);
                    cx -= S(sz + 4);
                };
                if (!p->unique) ctrl(48, T(L"移除", L"Remove"), rollIndex < 0 ? ClearSlot : Remove);
                ctrl(34, L"+" + N(rollSpec.exaltStacks), Exalt, rollSpec.exaltStacks > 0);
                ctrl(38, L"T" + N(rollSpec.level), Roll);
                Label(dc, {x, S(155), std::max(x, cx - S(4)), S(185)}, text, Fonts().small, kTextSection);
                hoverText.emplace_back(RECT{x, S(155), std::max(x, cx - S(4)), S(185)}, text);
            } else {
                Label(dc, {x, S(155), end - S(98), S(185)}, text, Fonts().body, kTextSection);
                if (removable) Button(dc, {end - S(80), S(156), end, S(184)}, T(L"移除", L"Remove"), ClearSlot);
            }
        }
        if (options.empty()) Label(dc, {x, S(205), end, S(260)}, empty, Fonts().body, kTextSecondary, DT_CENTER);
        Button(dc, {page == Presets ? x + S(94) : x, height - S(92), end, height - S(62)},
            page == Presets ? T(L"载入预设", L"Load design") : T(L"选用此项", L"Use selection"), Pick, 0, false, selected);
        PaintFooter(dc, x, end);
    }

    static void BlendRect(HDC dc, RECT r, COLORREF color, BYTE alpha) {
        const int w = W(r), h = H(r);
        if (!dc || w <= 0 || h <= 0 || alpha == 0) return;
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = 1;
        bmi.bmiHeader.biHeight = -1;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        void* bits = nullptr;
        HBITMAP bmp = CreateDIBSection(dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bmp || !bits) { if (bmp) DeleteObject(bmp); return; }
        const uint32_t px = (uint32_t(0xFF) << 24) | (uint32_t(GetRValue(color)) << 16) |
                            (uint32_t(GetGValue(color)) << 8) | uint32_t(GetBValue(color));
        *static_cast<uint32_t*>(bits) = px;
        HDC mem = CreateCompatibleDC(dc);
        if (mem) {
            auto old = SelectObject(mem, bmp);
            BLENDFUNCTION bf{AC_SRC_OVER, 0, alpha, 0};
            GdiAlphaBlend(dc, r.left, r.top, w, h, mem, 0, 0, 1, 1, bf);
            SelectObject(mem, old);
            DeleteDC(mem);
        }
        DeleteObject(bmp);
    }
    static void Hairline(HDC dc, int x1, int x2, int y, COLORREF color, BYTE alpha = 190) {
        BlendRect(dc, {x1, y, x2, y + 1}, color, alpha);
    }
    std::wstring CardSubtitle(const Profile& p) const {
        if (p.material) {
            const wchar_t* zh[] = {L"", L"布甲", L"皮甲", L"锁甲", L"板甲"};
            const wchar_t* english[] = {L"", L"Cloth", L"Leather", L"Mesh", L"Plate"};
            return std::wstring(T(zh[p.material], english[p.material])) + L" | " + Category(p.GemIndex());
        }
        if (p.cat == "ring") return T(L"戒指", L"Ring");
        std::wstring prefix;
        if (p.hand == "2H") prefix = T(L"双手用", L"Two-Handed");
        else if (p.hand == "1H") prefix = T(L"单手用", L"One-Handed");
        else if (p.hand == "DualWield") prefix = T(L"双持", L"Dual Wield");
        else if (p.hand == "Ranged") prefix = T(L"远程", L"Ranged");
        else if (p.hand == "Shield") prefix = T(L"盾牌", L"Shield");
        else if (p.hand == "Offhand") prefix = T(L"副手", L"Off-Hand");
        std::wstring cls = p.weaponClass > 0 ? rules.WeaponClassName(p.weaponClass, en()) : std::wstring{};
        if (cls.empty()) return prefix.empty() ? Category(p.GemIndex()) : prefix;
        if (prefix.empty() || prefix == cls) return cls;
        return prefix + L" | " + cls;
    }

    static Sprite StatIcon(int stat) {
        switch (stat) {
        case 0: case 5: case 43: return Sprite::EnchantGroupH;
        case 1: case 41: return Sprite::StatStamina;
        case 2: return Sprite::StatFocus;
        case 21: case 23: return Sprite::EnchantGroupK;
        case 34: return Sprite::ElemFire;
        case 35: return Sprite::ElemCold;
        case 45: return Sprite::EnchantGroupJ;
        case 47: case 60: return Sprite::StatFocusGain;
        case 58: return Sprite::ElemLightning;
        case 59: return Sprite::ElemPlague;
        case 61: return Sprite::ElemPhysical;
        case 111: return Sprite::StatStaminaCost;
        default: return Sprite::StatDamage;
        }
    }
    void CardStat(HDC dc, int x, int y, int w, Sprite sprite, const wchar_t* caption, const std::wstring& value) {
        const int ic = S(24);
        SpriteAt(dc, sprite, x, y + S(7), ic);
        Label(dc, Box(x + ic + S(7), y + S(1), w - ic - S(9), S(16)), caption, Fonts().small, forge_ink::label);
        Label(dc, Box(x + ic + S(7), y + S(16), w - ic - S(9), S(22)), value, Fonts().title, forge_ink::white);
    }
    void PaintCard(HDC dc) {
        const auto* p = Selected();
        const auto& g = draft.gear;
        const int areaL = mid, areaR = right - S(10), areaW = areaR - areaL;
        cardRect = {};
        if (!p) {
            const RECT emptyRc{areaL, 0, areaR, height};
            host.DrawPainterlySurface(dc, emptyRc, S(9), kBgCard, false);
            const int cx = (areaL + areaR) / 2, cy = height / 2;
            const int x = areaL + S(16), w = std::max(S(60), areaW - S(32));
            SpriteAt(dc, Sprite::ExaltedTierCrest, cx - S(34), cy - S(90), S(68));
            Label(dc, Box(x, cy - S(13), w, S(30)), T(L"选择一件装备开始定制", L"Choose a piece of equipment"), Fonts().title, kTextPrimary, DT_CENTER);
            Label(dc, Box(x, cy + S(20), w, S(24)), T(L"可从图鉴选择新装备进行预览", L"Use New to preview catalog gear."), Fonts().body, kTextSecondary, DT_CENTER);
            Button(dc, Box(cx - S(74), cy + S(64), S(148), S(34)), T(L"浏览图鉴", L"Browse catalog"), SourceTab, Catalog);
            return;
        }
        // Exact in-game vertical tooltip aspect ratio (W / H ~= 0.58), centered with zero extra chrome.
        const int topOverhang = S(10), botMargin = S(4);
        const int availH = std::max(S(240), height - topOverhang - botMargin);
        const int cardH = std::min(availH, areaW * 172 / 100);
        const int cardW = std::min(areaW, cardH * 58 / 100);
        const int cardL = areaL + (areaW - cardW) / 2;
        const int cardR = cardL + cardW;
        const int cardT = topOverhang + (availH - cardH) / 2;
        const int cardB = cardT + cardH;
        cardRect = {cardL, cardT, cardR, cardB};

        const int classBarH = p->charClass > 0 ? S(24) : 0;
        const RECT bodyRc{cardL, cardT + classBarH, cardR, cardB};
        if (classBarH > 0) {
            FillSolidRect(dc, {cardL, cardT, cardR, cardT + classBarH}, RGB(11, 15, 18));
        }

        const Sprite bg[] = {Sprite::TooltipPanelWhite, Sprite::TooltipPanelMagical,
                             Sprite::TooltipPanelPlagued, Sprite::TooltipPanelUnique};
        const COLORREF frameColors[] = {RGB(78, 82, 84), RGB(58, 92, 106), RGB(88, 60, 96), RGB(118, 96, 58)};
        const COLORREF bandTints[] = {RGB(48, 52, 56), RGB(26, 78, 108), RGB(76, 36, 86), RGB(98, 72, 30)};
        const COLORREF bandEdges[] = {RGB(96, 102, 106), RGB(66, 124, 150), RGB(122, 64, 114), RGB(150, 114, 54)};
        const int rarity = std::clamp(g.rarity, 0, 3);
        host.moonknightAssets_.DrawSpriteStretchRounded(dc, nrfw::GetUiSpriteAssetIndex(bg[rarity]),
            bodyRc, S(2), 255, true);

        // Crisp 1px outer frame around tooltip body.
        HBRUSH frameBrush = CreateSolidBrush(frameColors[rarity]);
        if (frameBrush) { FrameRect(dc, &bodyRc, frameBrush); DeleteObject(frameBrush); }

        if (classBarH > 0) {
            Hairline(dc, cardL, cardR, bodyRc.top, RGB(96, 114, 120), 210);
            const int clsIdx = nrfw::FindClassIconAssetIndex(p->charClass);
            const int iconSz = S(32);
            const int iconRight = cardR - S(4);
            const int textRight = clsIdx >= 0 ? iconRight - iconSz - S(4) : cardR - S(10);
            const wchar_t* clsName = en() ? trainer::GetClassNameEn(p->charClass) : trainer::GetClassNameZh(p->charClass);
            Label(dc, {cardL + S(10), cardT, textRight, bodyRc.top}, clsName, Fonts().small, RGB(222, 226, 228), DT_RIGHT);
            if (clsIdx >= 0) {
                const int iconTop = std::max(0, cardT - S(7));
                host.moonknightAssets_.DrawSprite(dc, uint32_t(clsIdx), Box(iconRight - iconSz, iconTop, iconSz, iconSz), 255, true);
            }
        }

        const int padX = std::max(S(14), cardW * 55 / 1000);
        const int x = cardL + padX, last = cardR - padX;
        const int w = last - x, half = w / 2;

        // Header: Title + Subtitle + Level diamond (no left thumbnail).
        int y = bodyRc.top + S(11);
        const int diamR = S(20);
        const int cx = last - diamR, cy = y + diamR;
        DrawDiamond(dc, cx, cy, diamR, RGB(154, 158, 160));
        DrawDiamond(dc, cx, cy, diamR - S(2), RGB(14, 20, 23));
        Label(dc, Box(cx - diamR, cy - diamR, diamR * 2, diamR * 2), N(g.level), Fonts().title, forge_ink::white, DT_CENTER);
        targets.push_back({Box(cx - diamR, cy - diamR, diamR * 2, diamR * 2), ConfigTab, Base});

        const auto subtitle = CardSubtitle(*p);
        Label(dc, {x, y + S(1), cx - diamR - S(8), y + S(27)}, p->Name(en()), Fonts().title, forge_ink::white);
        Label(dc, {x, y + S(25), cx - diamR - S(8), y + S(43)}, subtitle, Fonts().small, RGB(165, 178, 184));
        hoverText.emplace_back(Box(x, y, w - diamR * 2 - S(6), S(44)), p->Name(en()) + L"\n" + subtitle);
        y += S(47);

        // Core stats block matching in-game 2x2 weapon grid or armor stats.
        if (p->material) {
            CardStat(dc, x, y, half, Sprite::StatArmor, T(L"护甲", L"Armor"), N(p->Armor(g.level)));
            CardStat(dc, x + half, y, half, Sprite::StatPoiseDefense, T(L"韧性防御", L"Poise Defense"), N(int(std::lround(p->poise))));
            y += S(40);
            if (p->weight > 0) {
                Hairline(dc, x, last, y, RGB(60, 76, 82), 160);
                y += S(3);
                CardStat(dc, x, y, half, Sprite::StatWeight, T(L"重量", L"Weight"), nrfw::forge::Decimal(p->weight, true));
                y += S(40);
            }
        } else if (p->damage || p->damageBase || p->poise) {
            CardStat(dc, x, y, half, Sprite::StatDamage, T(L"攻击伤害", L"Attack Damage"), N(rules.WeaponDamage(*p, g.level)));
            CardStat(dc, x + half, y, half, Sprite::StatPoiseDamage, T(L"韧性伤害", L"Poise Damage"), N(int(std::lround(p->poise))));
            y += S(41);
            Hairline(dc, x, last, y, RGB(52, 68, 74), 150);
            y += S(3);
            CardStat(dc, x, y, half, Sprite::StatStaminaCost, T(L"基础体力消耗", L"Base Stamina Cost"), N(int(std::lround(p->stamina))));
            CardStat(dc, x + half, y, half, Sprite::StatFocusGain, T(L"基础专注获取率", L"Base Focus Gain"), N(int(std::lround(p->focus))));
            y += S(41);
        }
        if (p->sets.size() == 2) {
            Hairline(dc, x, last, y, RGB(60, 76, 82), 160);
            y += S(3);
            for (int i = 0; i < 2; ++i) {
                if (auto bonus = nrfw::forge::Lookup(rules.sets, p->sets[i]))
                    CardStat(dc, x + half * i, y, half, StatIcon(bonus->stat), bonus->Name(en()).c_str(), bonus->Amount());
            }
            hoverText.emplace_back(Box(x, y, w, S(40)), rules.PieceBonuses(*p, en()));
            y += S(40);
        } else if (!p->sets.empty()) {
            forge_ink::Draw(dc, Box(x, y, w, S(24)), rules.PieceBonuses(*p, en()), Fonts().small, forge_ink::label, nullptr, en());
            y += S(24);
        }
        Hairline(dc, x, last, y, RGB(70, 88, 96), 170);
        y += S(6);

        // Pre-compute bottom footer anchored to bodyRc.bottom (Req Lv, Durability, Flavor text).
        auto condition = draft.Condition(Snap());
        if (draft.New() && p->durability) condition = N(p->durability) + L"/" + N(p->durability);
        const int durH = condition.empty() ? 0 : S(21);
        const int reqH = S(21);
        int footerTop = bodyRc.bottom - S(10) - durH - reqH;
        const std::wstring& flavor = p->Desc(en());
        int flavorH = 0;
        if (!flavor.empty()) {
            RECT calc{0, 0, w, 0};
            auto oldF = SelectObject(dc, Fonts().small);
            DrawTextW(dc, flavor.c_str(), -1, &calc, DT_CALCRECT | DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
            TEXTMETRICW tm{};
            GetTextMetricsW(dc, &tm);
            SelectObject(dc, oldF);
            const int maxFlavorH = tm.tmHeight * 3 + S(4);
            const int measured = std::min<int>(calc.bottom, maxFlavorH);
            if (footerTop - measured - S(12) > y + S(110)) {
                flavorH = measured;
            }
        }
        const int contentBottom = footerTop - (flavorH > 0 ? flavorH + S(12) : S(6));

        // 1) Runes 2-column grid (only socketed runes, matching in-game tooltip).
        std::vector<int> usedRunes;
        for (int i = 0; i < p->runeSlots; ++i) {
            if (g.runes[i].runeGuid != 0) usedRunes.push_back(i);
        }
        if (!usedRunes.empty()) {
            const int rowsCount = (int(usedRunes.size()) + 1) / 2;
            const int runeRowH = rowsCount >= 4 ? S(28) : S(32);
            const int runeIconSz = rowsCount >= 4 ? S(24) : S(28);
            for (size_t k = 0; k < usedRunes.size(); ++k) {
                const int slotIdx = usedRunes[k];
                auto rune = nrfw::forge::Lookup(rules.runes, g.runes[slotIdx].runeGuid);
                if (!rune) continue;
                const int col = int(k % 2), row = int(k / 2);
                const int rx = x + col * half;
                const int ry = y + row * runeRowH;
                if (ry + runeRowH > contentBottom) break;
                const int iy = ry + (runeRowH - runeIconSz) / 2;
                SpriteAt(dc, Sprite::RuneSlotBgDark, rx, iy, runeIconSz);
                Icon(dc, g.runes[slotIdx].runeGuid, Box(rx + S(2), iy + S(2), runeIconSz - S(4), runeIconSz - S(4)));
                Label(dc, {rx + runeIconSz + S(6), ry, rx + half - S(4), ry + runeRowH},
                      rune->Name(en()), Fonts().small, forge_ink::white);
                const RECT hitRc = Box(rx, ry, half - S(2), runeRowH);
                targets.push_back({hitRc, EditRune, slotIdx});
                hoverText.emplace_back(hitRc, rune->Name(en()) + T(L"\n点击编辑符文槽 ", L"\nClick to edit rune slot ") + N(slotIdx + 1));
            }
            y += rowsCount * runeRowH + S(4);
        }

        // 2) Gems section (with subtle watermark).
        if (p->sockets) {
            Hairline(dc, x, last, y, RGB(70, 88, 96), 160);
            y += S(5);
            const int gemTop = y;
            const int gemRows = g.gems.empty() ? (g.sockets > 0 ? 1 : 0) : int(g.gems.size());
            const int gemEstH = S(20) + gemRows * S(22) + g.links * S(20);
            const int wmSz = std::min(w * 52 / 100, std::max(S(36), gemEstH + S(12)));
            host.DrawUiSprite(dc, Sprite::GemBgNotComplete, Box(last - wmSz, gemTop - S(2), wmSz, wmSz), 55, true);

            const RECT gemHdr = Box(x, y, w, S(18));
            forge_ink::Draw(dc, gemHdr, T(L"宝石 ", L"Gems ") + N(int(g.gems.size())) + L"/" + N(g.sockets),
                            Fonts().small, forge_ink::label, nullptr, en());
            targets.push_back({gemHdr, ConfigTab, Gems});
            y += S(19);
            if (g.gems.empty() && g.sockets > 0) {
                const RECT emptyRow = Box(x, y, w, S(20));
                SpriteAt(dc, Sprite::GemSocket02, x, y + S(2), S(16));
                Label(dc, {x + S(21), y, last, y + S(20)}, T(L"空", L"Empty"), Fonts().small, RGB(165, 175, 180));
                targets.push_back({emptyRow, ConfigTab, Gems});
                y += S(22);
            } else {
                for (int j = 0; j < int(g.gems.size()) && y + S(21) <= contentBottom; ++j) {
                    const auto& m = g.gems[j];
                    auto gem = nrfw::forge::Lookup(rules.gems, m.gemGuid);
                    if (!gem) continue;
                    const auto effect = rules.Format(*p, {m.enchGuid, m.exaltStacks, m.level}, en());
                    const auto line = gem->Name(en()) + L" · " + effect;
                    const RECT rowRc = Box(x, y, w, S(21));
                    Icon(dc, m.gemGuid, Box(x, y + S(1), S(18), S(18)));
                    forge_ink::Draw(dc, {x + S(23), y, last, y + S(21)}, line, Fonts().small, forge_ink::cyan, nullptr, en());
                    targets.push_back({rowRc, EditGem, j});
                    hoverText.emplace_back(rowRc, line);
                    y += S(22);
                }
            }
            for (int i = 0; i < g.links && y + S(20) <= contentBottom; ++i) {
                auto bonus = rules.Fusion(g, i, en());
                if (bonus.empty()) continue;
                forge_ink::Draw(dc, Box(x, y, w, S(20)), T(L"融合 · ", L"Fusion · ") + bonus, Fonts().small, forge_ink::cyan, nullptr, en());
                y += S(20);
            }
            y += S(5);
        }

        // 3) Enchantments band (full width tinted strip matching in-game tooltip, ZERO inline buttons).
        const bool showEnchBand = g.rarity > 0 || !g.affixes.empty() || g.facet.guid != 0;
        if (showEnchBand && y + S(28) <= contentBottom) {
            const int capacity = p->unique ? int(g.affixes.size()) : !g.rarity ? 0 : (g.rarity == 2 ? 6 : 4) - g.sockets;
            const int lines = int(g.affixes.size()) + int(g.facet.guid != 0);
            int details = 0;
            for (const auto& a : g.affixes)
                if (auto e = nrfw::forge::Lookup(rules.affixes, a.guid); e && !e->detailZh.empty()) ++details;
            const int bandTop = y;
            const int rowBaseH = S(22);
            const int detailH = S(17);
            const int availLinesH = contentBottom - (bandTop + S(26));
            const bool expand = lines > 0 && details > 0 && availLinesH >= rowBaseH * lines + detailH * details;
            const int innerH = lines > 0
                ? std::min(availLinesH, std::max(rowBaseH * lines + (expand ? detailH * details : 0), S(26)))
                : S(22);
            const int bandBot = std::min(contentBottom, bandTop + S(26) + innerH + S(6));

            BlendRect(dc, {cardL + 1, bandTop, cardR - 1, bandBot}, bandTints[rarity], rarity == 0 ? 70 : 120);
            Hairline(dc, cardL + 1, cardR - 1, bandTop, bandEdges[rarity], 215);
            Hairline(dc, cardL + 1, cardR - 1, bandBot - 1, bandEdges[rarity], 145);

            const RECT hdrRc = Box(x, bandTop + S(4), w, S(18));
            Label(dc, hdrRc, T(L"附魔 ", L"Enchantments ") + N(int(g.affixes.size())) +
                  L"/" + N(std::max(0, capacity)), Fonts().smallBold, forge_ink::white, DT_CENTER);
            if (!p->unique && p->bit) targets.push_back({hdrRc, ConfigTab, Affixes});
            y = bandTop + S(25);

            const int rowStep = lines > 0
                ? std::min(S(26), std::max(S(18), (bandBot - S(4) - y - (expand ? detailH * details : 0)) / std::max(1, lines)))
                : S(22);
            auto drawPureEffect = [&](int index, const nrfw::EditAffixSpec& a, bool showDetail) {
                const bool facet = index == -1;
                const bool active = facet ? page == Facets : page == Affixes && slot == index;
                const auto def = nrfw::forge::Lookup(rules.affixes, a.guid);
                const auto color = forge_ink::EffectColor(def);
                const std::wstring detail = def ? def->Detail(en()) : L"";
                const int rh = rowStep + (showDetail ? detailH : 0);
                if (y + rowStep > bandBot) return;
                const RECT rowRc = Box(x, y, w, rh);
                if (active) BlendRect(dc, {cardL + 4, y, cardR - 4, y + rh}, RGB(255, 255, 255), 24);
                const int cy = y + rowStep / 2;
                DrawDiamond(dc, x + S(5), cy, S(3), color);
                DrawDiamond(dc, x + S(5), cy, S(1), forge_ink::white);
                const RECT nameRc{x + S(14), y, last, y + rowStep};
                const auto text = rules.Format(*p, a, en());
                forge_ink::Draw(dc, nameRc, text, Fonts().small, color, def, en());
                if (showDetail && y + rh <= bandBot) {
                    forge_ink::Draw(dc, {x + S(14), y + rowStep, last, y + rh},
                                    detail, Fonts().small, forge_ink::cyan, def, en(), true);
                }
                if (!p->unique && (facet || draft.gear.rarity)) {
                    targets.push_back({nameRc, facet ? ConfigTab : EditEffect, facet ? int(Facets) : index});
                }
                std::wstring tip = text + L"  (T" + N(a.level) + (a.exaltStacks > 0 ? L" +" + N(a.exaltStacks) : L"") + L")";
                if (!detail.empty()) tip += L"\n" + detail;
                hoverText.emplace_back(rowRc, tip);
                y += rh;
            };
            for (int i = 0; i < int(g.affixes.size()); ++i) {
                auto e = nrfw::forge::Lookup(rules.affixes, g.affixes[i].guid);
                drawPureEffect(i, g.affixes[i], expand && e && !e->detailZh.empty());
            }
            if (g.facet.guid != 0) drawPureEffect(-1, g.facet, false);
            if (!lines) {
                Label(dc, Box(x, y, w, S(18)), T(L"暂无附魔", L"No enchantments"), Fonts().small, kTextSecondary, DT_CENTER);
            }
        }

        // Bottom footer: Flavor text + Required level + Durability.
        if (flavorH > 0) {
            const int fy = footerTop - flavorH - S(4);
            Hairline(dc, x, last, fy - S(5), RGB(60, 74, 80), 140);
            DrawTextStyled(dc, flavor.c_str(), Box(x, fy, w, flavorH), Fonts().small, RGB(218, 222, 224),
                           DT_LEFT | DT_TOP | DT_WORDBREAK | DT_END_ELLIPSIS | DT_NOPREFIX);
        }
        int footY = footerTop;
        forge_ink::Draw(dc, Box(x, footY, w, reqH),
                        T(L"需要等级：", L"Required Level: ") + N(rules.required[g.level]),
                        Fonts().small, forge_ink::label, nullptr, en());
        footY += reqH;
        if (!condition.empty()) {
            SpriteAt(dc, Sprite::StatDurability, x, footY + S(3), S(15));
            Label(dc, Box(x + S(20), footY, w - S(20), durH), condition, Fonts().small, forge_ink::white);
        }
    }

    void Paint(HDC out) {
        if (!out || width <= 0 || height <= 0) return;
        HDC dc = CreateCompatibleDC(out);
        HBITMAP bmp = CreateCompatibleBitmap(out, width, height);
        if (dc && bmp) {
            auto old = SelectObject(dc, bmp);
            FillSolidRect(dc, Box(0, 0, width, height), kBgWindow);
            targets.clear();
            hoverText.clear();
            PaintSources(dc);
            PaintCard(dc);
            PaintOptions(dc);
            BitBlt(out, 0, 0, width, height, dc, 0, 0, SRCCOPY);
            SelectObject(dc, old);
        }
        if (bmp) DeleteObject(bmp);
        if (dc) DeleteDC(dc);
    }
    int Hit(POINT pt) const {
        for (int i = 0; i < int(targets.size()); ++i) if (PtInRect(&targets[i].rect, pt)) return i;
        return -1;
    }
    // Only calculate the table on hover. It uses the card's scaling and rounding
    // without changing the selected tier, the draft or the inventory.
    std::wstring RollHint(const Target& target) const {
        const auto p = Selected();
        const auto& g = draft.gear;
        if (!p || target.arg < -1 || target.arg >= int(g.affixes.size())) return {};
        const auto& a = target.arg < 0 ? g.facet : g.affixes[target.arg];
        const auto def = nrfw::forge::Lookup(rules.affixes, a.guid);
        if (!def || def->keys.empty() || (def->type == 6 && def->Name(en()).find(L"{0}") == std::wstring::npos)) return {};
        const bool tier = target.action == Roll;
        const int first = tier ? nrfw::kMinAffixTier : 0;
        const int last = tier ? nrfw::kMaxAffixTier : nrfw::kMaxAffixExalt;
        auto text = rules.Format(*p, a, en());
        text += tier ? T(L"\n各阶预览 · 升华 +", L"\nTier preview · Exalt +") + N(a.exaltStacks)
                     : T(L"\n升华预览 · T", L"\nExalt preview · T") + N(a.level);
        for (int i = first; i <= last; ++i) {
            const double scale = rules.Scale(*p, *def, tier ? a.exaltStacks : i);
            text += (i - first) % 2 == 0 ? L"\n" : L"       ";
            text += (tier ? L"T" : L"+") + N(i) + L"  " + def->Amount(tier ? i : a.level, scale);
        }
        return text;
    }
    std::wstring Hint(HWND h, POINT pt) const {
        if (h == list || h == choices) {
            const auto hit = SendMessageW(h, LB_ITEMFROMPOINT, 0, MAKELPARAM(pt.x, pt.y));
            const size_t i = LOWORD(hit);
            RECT r{};
            if (HIWORD(hit) || SendMessageW(h, LB_GETITEMRECT, i, reinterpret_cast<LPARAM>(&r)) == LB_ERR ||
                !PtInRect(&r, pt)) return {};
            if (h == choices && i < options.size()) return options[i].title + L"\n" + options[i].sub;
            if (h == list && i < rows.size()) {
                if (auto p = rules.Item(rows[i].id)) return p->Name(en()) + L"\n" + Type(*p);
            }
        } else if (h == hwnd) {
            const int i = Hit(pt);
            if (i >= 0 && (targets[i].action == Roll || targets[i].action == Exalt)) {
                auto preview = RollHint(targets[i]);
                if (!preview.empty()) return preview;
            }
            for (const auto& [rect, text] : hoverText) if (PtInRect(&rect, pt)) return text;
        }
        return {};
    }
    void Command(int id, int event) {
        if (updating) return;
        if (id == Search && event == EN_CHANGE) { RebuildRows(); PositionInputs(); Redraw(); }
        if (id == Query && event == EN_CHANGE && Picker()) Update();
        if (id == Items && event == LBN_SELCHANGE) SelectRow(Index(list));
        if (id == Options && event == LBN_DBLCLK) PickOption();
        if (id == EnterSearch) SelectRow(0);
        if (id == EnterQuery) { if (page == Presets) SaveDesign(false); else PickOption(); }
        if (id == EnterNumber) SetFocus(hwnd);
        if ((id == LevelEdit || id == PointEdit) && (event == EN_CHANGE || event == EN_KILLFOCUS)) {
            int32_t n = 0;
            auto h = id == LevelEdit ? level : points;
            if (ParseEditInt(h, n)) {
                if (id == LevelEdit) draft.gear.level = std::clamp(n, 1, nrfw::kMaxItemLevel);
                else draft.gear.points = std::clamp(n, 0, nrfw::kMaxStoredPotential);
            }
            if (event == EN_KILLFOCUS) {
                updating = true;
                SetWindowTextW(h, N(id == LevelEdit ? draft.gear.level : draft.gear.points).c_str());
                updating = false;
            }
            Redraw();
        }
        if (event == EN_SETFOCUS || event == EN_KILLFOCUS) Redraw();
    }
    LRESULT Message(UINT msg, WPARAM wp, LPARAM lp) {
        switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_NOTIFY: {
            auto header = reinterpret_cast<NMHDR*>(lp);
            if (!header || header->hwndFrom != tips || header->code != TTN_GETDISPINFOW) break;
            auto h = reinterpret_cast<HWND>(header->idFrom);
            POINT pt{};
            GetCursorPos(&pt);
            ScreenToClient(h, &pt);
            tipText = Hint(h, pt);
            reinterpret_cast<NMTTDISPINFOW*>(lp)->lpszText = tipText.data();
            return 0;
        }
        case WM_COMMAND: Command(LOWORD(wp), HIWORD(wp)); return 0;
        case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: {
            HDC dc = reinterpret_cast<HDC>(wp);
            SetTextColor(dc, kTextPrimary);
            SetBkColor(dc, msg == WM_CTLCOLOREDIT ? kBgInput : kBgCard);
            return reinterpret_cast<LRESULT>(msg == WM_CTLCOLOREDIT ? host.brushes_.bgInput : host.brushes_.bgCard);
        }
        case WM_DRAWITEM: DrawRow(*reinterpret_cast<DRAWITEMSTRUCT*>(lp)); return TRUE;
        case WM_MEASUREITEM: reinterpret_cast<MEASUREITEMSTRUCT*>(lp)->itemHeight = S(50); return TRUE;
        case WM_MOUSEWHEEL: Wheel(wp, lp); return 0;
        case WM_MOUSEMOVE: {
            if (mouse.x < 0) {
                TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, hwnd, 0};
                TrackMouseEvent(&t);
            }
            const int old = Hit(mouse);
            mouse = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            int hot = Hit(mouse);
            if (hot != old) {
                if (tips && IsWindowVisible(tips)) SendMessageW(tips, TTM_UPDATE, 0, 0);
                Redraw();
            }
            if (hot >= 0) SetCursor(LoadCursorW(nullptr, IDC_HAND));
            return 0;
        }
        case WM_MOUSELEAVE: mouse = {-1, -1}; Redraw(); return 0;
        case WM_LBUTTONDOWN: {
            SetFocus(hwnd);
            int i = Hit({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
            if (i >= 0) {
                auto hit = targets[i];
                Click(hit.action, hit.arg);
            }
            return 0;
        }
        case WM_PRINTCLIENT: Paint(reinterpret_cast<HDC>(wp)); return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd, &ps);
            Paint(dc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
};
