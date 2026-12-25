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
        Remove, Pick, Save, Erase, Unlock, EditEffect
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
    RECT nameBox{}, queryBox{}, levelBox{}, pointBox{};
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
        right = width - width * 33 / 100;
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
        Move(choices, {right + S(10), S(page == Presets ? 169 : 195), width - S(10), height - S(62)});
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
            if (filter >= 0 && p.CategoryIndex() != filter) return;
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
                            b ? b->rarity : p.unique ? p.uniqueRarity : 0, b ? b->level : 0, b && b->equipped});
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
            if (slot >= 0 && slot < int(g.affixes.size())) {
                if (!rules.Editable(p, g.affixes[slot].guid, strict) || (p.unique && rules.Innate(p, id))) return false;
                g.affixes[slot].guid = id;
            } else if (!rules.AppendAffix(p, g, id, strict)) return false;
        } else if (page == Facets) {
            if (!p.CanSetFacet()) return false;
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
        const wchar_t* zh[] = {L"武器", L"盾牌", L"副手", L"身体护甲", L"头盔", L"护腿", L"手套", L"戒指", L"采集工具"};
        const wchar_t* english[] = {L"Weapon", L"Shield", L"Offhand", L"Chest", L"Helm", L"Legs", L"Gloves", L"Ring", L"Gathering tools"};
        return index < 0 || index >= int(std::size(zh)) ? T(L"全部", L"All") : T(zh[index], english[index]);
    }
    std::wstring Type(const Profile& p) const {
        const wchar_t* zh[] = {L"", L"布甲", L"皮甲", L"锁甲", L"板甲"};
        const wchar_t* english[] = {L"", L"Cloth", L"Leather", L"Mesh", L"Plate"};
        auto s = Category(p.CategoryIndex());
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
            auto matches = [&](Id id, const nrfw::forge::Named& row, const std::wstring& extra = {}, std::wstring* note = nullptr) {
                for (const auto& t : tokens) if (!Match(row, t) && !ContainsAsciiICase(extra.c_str(), t)) return false;
                Gear test = g;
                if (!Insert(test, *p, id)) return false;
                if (note && test.rarity != g.rarity)
                    *note = T(L"升为", L"Upgrade to ") + std::wstring(RarityName(uint8_t(test.rarity), en())) + L" · ";
                if (note && test.sockets < g.sockets)
                    *note += T(L"收回空孔 ×", L"Use empty sockets ×") + N(g.sockets - test.sockets) + L" · ";
                return true;
            };
            if (page == Affixes || page == Facets) {
                for (const auto& [id, a] : rules.affixes) {
                    std::wstring note;
                    if ((page == Facets ? a.type != 3 : !a.Selectable()) || !matches(id, a, {}, &note)) continue;
                    nrfw::EditAffixSpec roll{id, 0, int16_t(page == Facets ? 1 : 10)};
                    if (page == Affixes && slot >= 0 && slot < int(g.affixes.size())) {
                        roll.level = g.affixes[slot].level;
                        roll.exaltStacks = g.affixes[slot].exaltStacks;
                    }
                    auto sub = a.Detail(en());
                    if (sub.empty()) sub = std::wstring(en() ? nrfw::AffixTypeNameEn(a.type) : nrfw::AffixTypeNameZh(a.type))
                        + L"   ·   T" + N(roll.level) + (a.group ? L"   ·   " + std::wstring(T(L"互斥组 ", L"Group ")) + N(a.group) : L"");
                    options.push_back({id, rules.Format(*p, roll, en()), note + sub});
                }
                // Keep regular choices above the much larger class-trait pool.
                if (page == Affixes && slot < 0 && g.rarity < 2) {
                    std::stable_partition(options.begin(), options.end(), [&](const Option& o) {
                        const auto def = nrfw::forge::Lookup(rules.affixes, o.id);
                        return def && !def->Purple();
                    });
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
            if ((r.setAffixes && !p->Tool()) || r.hasFacet || r.setGems || r.setStoredPotential || r.setPotentialGemSlots || r.setFusionLinks)
                return T(L"该装备没有附魔数据", L"No enchantment data");
        }
        return draft.Validate(rules, *p, strict, en());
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
            if (Selected()->unique) g.rarity = draft.original.rarity;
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
            if (auto error = draft.Validate(rules, *p, strict, en())) { Say(error); return; }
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
            for (int i = -1; i <= 8; ++i) AppendMenuW(menu, MF_STRING | (filter == i ? MF_CHECKED : 0), i + 2, Category(i).c_str());
            POINT pos{nameBox.right, nameBox.bottom};
            ClientToScreen(hwnd, &pos);
            int choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, pos.x, pos.y, 0, hwnd, nullptr);
            DestroyMenu(menu);
            if (choice) { filter = choice - 2; RebuildRows(); PositionInputs(); Redraw(); }
            return;
        }
        case ConfigTab: ChangePage(Page(arg)); return;
        case EditEffect: ChangePage(Affixes, arg); return;
        case Strict:
            strict = !strict;
            if (page == Affixes && p && p->unique) slot = -1;
            Update();
            return;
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
            if (p->unique) return;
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
            if (arg >= 0 && arg < int(g.affixes.size()) && rules.Editable(*p, g.affixes[arg].guid, strict)) {
                g.affixes.erase(g.affixes.begin() + arg);
                slot = -1;
            }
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
        Label(dc, {x, S(476), end, S(502)}, T(L"点词条可以替换，点 T 调整阶级。", L"Select an effect to replace it. T changes tier."),
              Fonts().small, kTextSecondary);
        Label(dc, {x, S(501), end, S(525)}, T(L"点 + 调整升华，× 移除。悬停 T 或 + 查看各档数值。", L"Use + to exalt, × to remove. Hover T or + for values."),
              Fonts().small, kTextSecondary);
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
                (i == Affixes && p->bit && (p->unique || p->maxRarity >= 1)) || (i == Facets && p->CanSetFacet())));
            Button(dc, Segment(x, S(44), end, S(30), i, 6), tabs[i], ConfigTab, i, page == i, enabled);
        }
        if (page == Base) {
            if (p) PaintBase(dc, *p);
            return;
        }
        Well(dc, queryBox, query);
        const auto& g = draft.gear;
        bool selected = Index(choices) >= 0;
        std::wstring empty = T(L"没有匹配的选项", L"No matching options");
        if (page == Presets) {
            Button(dc, {x, S(124), end, S(156)}, T(L"保存当前预设", L"Save current design"), Save, 0, false, designsReady && p);
            empty = designsReady ? T(L"尚未保存预设", L"No saved designs") : T(L"无法读取预设文件", L"Cannot load saved designs");
            Button(dc, {x, height - S(48), x + S(88), height - S(14)}, T(L"删除", L"Delete"), Erase, 0, false, selected);
        } else if (p) {
            bool aff = page == Affixes, rune = page == Runes, gem = page == Gems;
            int count = aff ? int(g.affixes.size()) : rune ? p->runeSlots : gem ? int(g.gems.size()) : 0;
            bool add = (aff && count < rules.AffixCapacity(*p, g, strict)) || (gem && count < g.sockets);
            int n = count + int(add);
            for (int i = 0; i < n; ++i) {
                int pos = i == count ? -1 : i;
                Button(dc, Segment(x, S(123), end, S(28), i, n), pos < 0 ? L"+" : N(i + 1),
                       SelectSlot, pos, slot == pos, !aff || pos < 0 || rules.Editable(*p, g.affixes[pos].guid, strict));
            }
            bool removable = false;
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
            } else if (aff && p->unique && strict) {
                text = T(L"保留固有词条", L"Innate affixes locked");
                empty = T(L"切换到自由模式可编辑额外词条", L"Switch to Free mode to edit extra affixes");
            } else if (aff && !p->unique && g.links) empty = T(L"已有融合链接，请先在基础页调整品质", L"Fusion links present. Change rarity in Base first.");
            else if (aff && slot < 0 && !add)
                empty = !p->unique && !g.gems.empty() ? T(L"请先卸下宝石，或选择词条替换", L"Remove a gem or select an affix to replace") :
                    T(L"词条已满，选择已有词条可替换", L"Full. Select an affix to replace");
            else if (page == Facets) {
                removable = g.facet.guid != 0;
                text = removable ? rules.Format(*p, g.facet, en()) : T(L"未设置切面", L"No facet selected");
            }
            if (aff && !p->unique && slot < 0 && add && rules.Regular(g) == nrfw::kMaxNonPurplePotentialAffixes)
                text = T(L"可新增瘟疫词条", L"Add a Plagued affix");
            if (text.empty()) text = (slot < 0 ? T(L"新增", L"Add") : T(L"替换", L"Replace")) +
                std::wstring(L"   ·   ") + N(int(options.size())) + T(L" 个可选", L" available");
            Label(dc, {x, S(155), end - S(98), S(185)}, text, Fonts().body, kTextSection);
            if (removable) Button(dc, {end - S(80), S(156), end, S(184)}, T(L"移除", L"Remove"), ClearSlot);
        }
        if (options.empty()) Label(dc, {x, S(205), end, S(260)}, empty, Fonts().body, kTextSecondary, DT_CENTER);
        Button(dc, {page == Presets ? x + S(94) : x, height - S(48), end, height - S(14)},
            page == Presets ? T(L"载入预设", L"Load design") : T(L"选用此项", L"Use selection"), Pick, 0, false, selected);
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
        SpriteAt(dc, sprite, x, y + S(6), S(26));
        Label(dc, Box(x + S(32), y, w - S(34), S(17)), caption, Fonts().small, forge_ink::label);
        Label(dc, Box(x + S(32), y + S(16), w - S(34), S(23)), value, Fonts().title, forge_ink::white);
    }
    void PaintEffect(HDC dc, RECT rc, const Profile& p, int index, const nrfw::EditAffixSpec& a, bool expanded = false) {
        const bool facet = index == -1;
        const bool active = facet ? page == Facets : page == Affixes && slot == index;
        const bool canChange = facet ? p.CanSetFacet() : rules.Editable(p, a.guid, strict);
        const auto def = nrfw::forge::Lookup(rules.affixes, a.guid);
        const auto color = forge_ink::EffectColor(def);
        std::wstring detail = def ? def->Detail(en()) : L"";
        const int top = rc.top + S(2), bottom = rc.bottom - S(expanded ? 20 : 2);
        const int cy = (top + bottom) / 2;
        if (active) DrawRoundRect(dc, rc, S(6), RGB(23, 48, 61), RGB(74, 128, 146));
        DrawDiamond(dc, rc.left + S(10), cy, S(4), color);
        DrawDiamond(dc, rc.left + S(10), cy, S(2), forge_ink::white);
        int end = rc.right - S(5);
        auto control = [&](int size, const std::wstring& s, Action act, bool gold = false) {
            Button(dc, Box(end - S(size), cy - S(12), S(size), S(24)), s, act, index, gold);
            end -= S(size + 4);
        };
        if (canChange && !facet) control(25, L"×", Remove);
        control(33, L"+" + N(a.exaltStacks), Exalt, a.exaltStacks > 0);
        control(36, L"T" + N(a.level), Roll);
        RECT name{rc.left + S(21), top, end, bottom};
        if (canChange) targets.push_back({name, facet ? ConfigTab : EditEffect, facet ? int(Facets) : index});
        const auto text = rules.Format(p, a, en());
        hoverText.emplace_back(rc, detail.empty() ? text : text + L"\n" + detail);
        HFONT font = host.MeasureSingleLineWidth(dc, text.c_str(), Fonts().body) > W(name) ? Fonts().small : Fonts().body;
        forge_ink::Draw(dc, name, text, font, color, def, en());
        if (expanded) forge_ink::Draw(dc, {name.left, bottom, rc.right - S(5), rc.bottom},
                                     detail, Fonts().small, forge_ink::cyan, def, en(), true);
    }
    void PaintCard(HDC dc) {
        const auto* p = Selected();
        const auto& g = draft.gear;
        const int end = right - S(10), x = mid + S(15), last = end - S(15);
        const int w = last - x, half = w / 2;
        const RECT card{mid, 0, end, height};
        host.DrawPainterlySurface(dc, card, S(9), kBgCard, false);
        if (!p) {
            const int cx = (mid + end) / 2, cy = height / 2;
            SpriteAt(dc, Sprite::ExaltedTierCrest, cx - S(34), cy - S(90), S(68));
            Label(dc, Box(x, cy - S(13), w, S(30)), T(L"选择一件装备开始定制", L"Choose a piece of equipment"), Fonts().title, kTextPrimary, DT_CENTER);
            Label(dc, Box(x, cy + S(20), w, S(24)), T(L"可从图鉴选择新装备进行预览", L"Use New to preview catalog gear."), Fonts().body, kTextSecondary, DT_CENTER);
            Button(dc, Box(cx - S(74), cy + S(64), S(148), S(34)), T(L"浏览图鉴", L"Browse catalog"), SourceTab, Catalog);
            return;
        }
        const Sprite bg[] = {Sprite::TooltipPanelWhite, Sprite::TooltipPanelMagical,
                             Sprite::TooltipPanelPlagued, Sprite::TooltipPanelUnique};
        const int rarity = std::clamp(g.rarity, 0, 3);
        host.moonknightAssets_.DrawSpriteStretchRounded(dc, nrfw::GetUiSpriteAssetIndex(bg[rarity]),
            card, S(9), 246, true);
        Icon(dc, p->guid, Box(x, S(14), S(60), S(60)), rarity);
        hoverText.emplace_back(Box(x, S(12), w, S(62)), p->Name(en()) + L"\n" + Type(*p));
        Label(dc, {x + S(71), S(12), last - S(57), S(45)}, p->Name(en()), Fonts().title, forge_ink::white);
        Label(dc, {x + S(71), S(44), last - S(49), S(69)}, RarityName(uint8_t(rarity), en()) +
              std::wstring(L"  ·  ") + Type(*p), Fonts().body, forge_ink::label);
        const int cx = last - S(24);
        DrawDiamond(dc, cx, S(43), S(25), RGB(164, 155, 148));
        DrawDiamond(dc, cx, S(43), S(23), RGB(15, 25, 29));
        Label(dc, Box(cx - S(22), S(22), S(44), S(42)), N(g.level), Fonts().title, forge_ink::white, DT_CENTER);
        host.DrawPainterlyDivider(dc, {x, S(80), last, S(85)}, 184);
        int y = S(91);
        if (p->material) {
            CardStat(dc, x, y, half, Sprite::StatArmor, T(L"护甲", L"Armor"), N(p->Armor(g.level)));
            CardStat(dc, x + half, y, half, Sprite::StatPoiseDefense, T(L"韧性防御", L"Poise defense"), nrfw::forge::Decimal(p->poise));
            y += S(44);
        } else if (p->damage || p->poise) {
            CardStat(dc, x, y, half, Sprite::StatDamage, T(L"基础伤害", L"Base damage"), nrfw::forge::Decimal(p->damage));
            CardStat(dc, x + half, y, half, Sprite::StatPoiseDamage, T(L"削韧", L"Poise damage"), nrfw::forge::Decimal(p->poise));
            y += S(44);
        }
        if (p->sets.size() == 2) {
            host.DrawPainterlyDivider(dc, Box(x, y - S(3), w, S(4)), 145);
            for (int i = 0; i < 2; ++i) {
                if (auto bonus = nrfw::forge::Lookup(rules.sets, p->sets[i]))
                    CardStat(dc, x + half * i, y + S(3), half, StatIcon(bonus->stat), bonus->Name(en()).c_str(), bonus->Amount());
            }
            hoverText.emplace_back(Box(x, y, w, S(46)), rules.PieceBonuses(*p, en()));
            y += S(46);
        } else if (!p->sets.empty()) {
            forge_ink::Draw(dc, Box(x, y, w, S(26)), rules.PieceBonuses(*p, en()), Fonts().body, forge_ink::label, nullptr, en());
            y += S(28);
        } else if (p->focus || p->stamina) {
            forge_ink::Draw(dc, Box(x, y, w, S(25)), T(L"专注获取  ", L"Focus gain  ") + nrfw::forge::Decimal(p->focus)
                + T(L"     ·     体力消耗  ", L"     ·     Stamina cost  ") + nrfw::forge::Decimal(p->stamina),
                Fonts().body, forge_ink::label, nullptr, en());
            y += S(26);
        }
        auto condition = draft.Condition(Snap());
        if (draft.New() && p->durability) condition = N(p->durability);
        if (!condition.empty()) {
            SpriteAt(dc, Sprite::StatDurability, x, y + S(5), S(17));
            forge_ink::Draw(dc, Box(x + S(21), y, w / 3 - S(19), S(27)),
                  T(L"耐久 ", L"Dur ") + condition, Fonts().body, forge_ink::label, nullptr, en());
        }
        if (p->weight > 0) {
            SpriteAt(dc, Sprite::StatWeight, x + w / 3, y + S(5), S(17));
            forge_ink::Draw(dc, Box(x + w / 3 + S(21), y, w / 3 - S(20), S(27)),
                  T(L"重量 ", L"Wt ") + nrfw::forge::Decimal(p->weight, true), Fonts().body, forge_ink::label, nullptr, en());
        }
        const auto req = T(L"需要等级 ", L"Req. Lv. ") + N(rules.required[g.level]);
        const int reqW = std::min(w / 3, host.MeasureSingleLineWidth(dc, req.c_str(), Fonts().body) + S(2));
        forge_ink::Draw(dc, Box(last - reqW, y, reqW, S(27)), req, Fonts().body, forge_ink::label, nullptr, en());
        y += S(31);
        host.DrawPainterlyDivider(dc, Box(x, y, w, S(5)), 184);
        y += S(9);
        const int capacity = rules.AffixCapacity(*p, g, false);
        Label(dc, Box(x, y, half, S(26)), T(L"附魔   ", L"Enchantments   ") + N(int(g.affixes.size())) +
              L" / " + N(capacity), Fonts().bodyBold, forge_ink::white);
        if (p->bit && capacity > int(g.affixes.size()))
            Button(dc, Box(last - S(104), y, S(104), S(25)), p->unique && strict ?
                T(L"自由模式可加", L"Free mode only") : T(L"+ 添加词条", L"+ Add affix"), ConfigTab, Affixes);
        y += S(32);
        int details = 0;
        for (const auto& a : g.affixes)
            if (auto e = nrfw::forge::Lookup(rules.affixes, a.guid); e && !e->detailZh.empty()) ++details;
        int bottom = height - S(107);
        const int lines = int(g.affixes.size()) + int(g.facet.guid != 0);
        const bool expand = bottom - y >= S(30) * lines + S(19) * details;
        const int step = std::min((bottom - y - (expand ? S(19) * details : 0)) / std::max(1, lines), S(46));
        for (int i = 0; i < int(g.affixes.size()); ++i) {
            const auto& a = g.affixes[i];
            auto e = nrfw::forge::Lookup(rules.affixes, a.guid);
            bool show = expand && e && !e->detailZh.empty();
            int rh = step + (show ? S(19) : 0);
            PaintEffect(dc, Box(x, y, w, rh - S(3)), *p, i, a, show);
            y += rh;
        }
        if (g.facet.guid) {
            PaintEffect(dc, Box(x, y, w, step - S(3)), *p, -1, g.facet);
            y += step;
        }
        if (!lines && y + S(45) < bottom) {
            Label(dc, Box(x, y, w, S(39)), g.rarity == 0 && capacity ? T(L"添加词条时自动提升品质", L"Adding an affix raises rarity") :
                  T(L"暂无附魔", L"No enchantments"), Fonts().body, kTextSecondary, DT_CENTER);
            y += S(43);
        }
        for (int i = 0; i < g.links && y + S(25) <= bottom; ++i) {
            auto bonus = rules.Fusion(g, i, en());
            if (bonus.empty()) continue;
            forge_ink::Draw(dc, Box(x, y, w, S(25)), T(L"融合  ·  ", L"Fusion  ·  ") + bonus, Fonts().bodyBold, forge_ink::cyan, nullptr, en());
            y += S(25);
        }
        std::wstring gemInfo, runeInfo;
        for (const auto& m : g.gems) {
            auto gem = nrfw::forge::Lookup(rules.gems, m.gemGuid);
            if (!gem) continue;
            const auto effect = rules.Format(*p, {m.enchGuid, m.exaltStacks, m.level}, en());
            const auto line = gem->Name(en()) + L"  ·  " + effect;
            if (!gemInfo.empty()) gemInfo += L"\n";
            gemInfo += line;
            if (y + S(28) <= bottom) {
                Icon(dc, m.gemGuid, Box(x, y, S(25), S(25)));
                forge_ink::Draw(dc, Box(x + S(31), y, w - S(31), S(26)), line, Fonts().body, forge_ink::cyan, nullptr, en());
                hoverText.emplace_back(Box(x, y, w, S(27)), line);
                y += S(28);
            }
        }
        const int tabs = int(p->sockets) + int(p->runeSlots > 0) + int(p->CanSetFacet());
        int col = 0;
        auto link = [&](Page target, const std::wstring& title, const std::wstring& hint = {}) {
            const auto box = Segment(x, bottom + S(3), last, S(30), col++, tabs);
            Button(dc, box, title, ConfigTab, target, page == target);
            if (!hint.empty()) hoverText.emplace_back(box, hint);
        };
        if (p->CanSetFacet()) link(Facets, g.facet.guid ? T(L"已选切面", L"Facet ✓") : T(L"+ 切面", L"+ Facet"));
        if (p->sockets) link(Gems, T(L"宝石 ", L"Gems ") + N(int(g.gems.size())) + L"/" + N(g.sockets), gemInfo);
        if (p->runeSlots) {
            int used = 0;
            for (int i = 0; i < p->runeSlots; ++i) {
                const auto id = g.runes[i].runeGuid;
                if (!id) continue;
                ++used;
                if (auto rune = nrfw::forge::Lookup(rules.runes, id)) {
                    if (!runeInfo.empty()) runeInfo += L"\n";
                    runeInfo += N(i + 1) + L"  ·  " + rune->Name(en());
                }
            }
            link(Runes, T(L"符文 ", L"Runes ") + N(used) + L"/" + N(p->runeSlots), runeInfo);
        }
        const auto error = Blocker();
        const bool fresh = draft.New();
        const int btnW = en() ? S(130) : S(105);
        const int bx = last - btnW - S(76);
        if (error) hoverText.emplace_back(Box(x, height - S(56), w, S(43)), error);
        Button(dc, {bx, height - S(54), bx + S(68), height - S(15)}, T(L"重置", L"Reset"), Reset);
        Button(dc, {last - btnW, height - S(54), last, height - S(15)}, fresh ?
            T(L"锻造新装备", L"Forge new") : T(L"应用修改", L"Apply changes"), Submit, 0, false, !error, true);
        Label(dc, {x, height - S(56), bx - S(4), height - S(13)}, error ? error :
             (fresh ? T(L"新锻造 · 加入背包", L"New item") : T(L"改造中 · 未应用", L"Unsaved changes")),
             Fonts().smallBold, error ? (draft.stale ? kTextAlert : kTextSecondary) : kAccentGoldHover);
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
