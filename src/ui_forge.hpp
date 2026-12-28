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
    enum ActionMode { ModeEdit, ModeSpawn, ModeTransform };
    enum Action {
        Refresh, SourceTab, FilterCat, FilterSub, FilterRarity, FilterWeaponClass, FilterCharClass, ClearFilters,
        ConfigTab, Strict, SetModeStrict, SetActionMode, PickTransformTarget, ToggleClearRunes,
        Reset, Submit, Maximize, Normalize, CopyBuild, PasteBuild,
        Level, SetLevel, CreationLevel, RandomSeed, DurabilityFull, StackCount, ToggleAdvanced,
        Rarity, Sockets, Links, Repair, Points,
        SelectSlot, ClearSlot, Roll, Exalt, TierStep, ExaltStar, Remove, CardRemove,
        GemTierStep, GemTierSet, GemExaltStar, GemRemove, ToggleGemCustomEnch, ResetGemEnch,
        FilterAffixType, FilterGemTier, FilterGemFamily, FilterRuneType, FilterPresetKind,
        ToggleShowIncompat, ToggleIncludeRetired, AcceptFreePrompt,
        RuneMove, Unlock,
        Pick, SaveDesignBtn, SaveTemplateBtn, Erase, ExportPresets, ImportPresets,
        EditEffect, EditRune, EditGem
    };
    enum Control {
        Search = 1, Query, Items, Options,
        LevelEdit, PointEdit, CreationLevelEdit, SeedEdit, DurabilityEdit, CountEdit,
        EnterSearch, EnterQuery, EnterNumber
    };
    struct Target { RECT rect; Action action; int arg = 0; int arg2 = 0; };
    struct Row {
        Id id = 0;
        nrfw::ItemRefHandle ref{};
        int rarity = 0, level = 0;
        bool worn = false;
        bool operator==(const Row&) const = default;
    };
    struct Option {
        Id id = 0;
        std::wstring title, sub, badge;
        bool incompatible = false;
        bool hardBlocked = false;
        int aux = 0;
        std::string presetId;
    };

    Host& host;
    HWND hwnd{}, search{}, query{}, list{}, choices{};
    HWND level{}, points{}, cLevelEdit{}, seedEdit{}, durEdit{}, countEdit{}, tips{};
    HFONT fCardTitle{}, fCardStat{}, fCardBody{}, fCardBold{};
    UINT cardFontDpi = 0;
    std::wstring tipText;
    std::vector<std::pair<RECT, std::wstring>> hoverText;
    ULONGLONG nextSubmit = 0;
    nrfw::forge::Catalog rules;
    nrfw::forge::Draft draft;
    nrfw::forge::Designs designs;
    std::optional<nrfw::forge::Design> clipboardDesign;
    bool designsReady = false, strict = true, updating = false, lockedSlot = false, needSelection = false;
    bool showAdvanced = false, showIncompatible = false, includeRetired = false;
    bool gemCustomEnchMode = false, clearIncompatRunes = true, pickingTransformTarget = false;
    Page page = Base;
    Source source = Worn;
    ActionMode actionMode = ModeEdit;
    int64_t transformTargetGuid = 0;
    int64_t pendingFreeId = 0;
    std::wstring pendingFreeLabel;

    // Rich discovery & picker filters (#35)
    int catFilter = -1;
    int subFilter = 0;       // 0=All; contextual by category (weapon/offhand/armor)
    int rarityFilter = -1;   // -1=All, 0..3
    int weaponClassFilter = 0; // 0=All, >0 Quantum.WeaponClass
    int charClassFilter = 0;   // 0=All, >0 Quantum.CharacterClass
    int affixTypeFilter = -1;  // -1=All, 0=Pos, 2=Curse, 10=Purple, 6=Trait, 4=Unique, 5=Gem
    int gemTierFilter = 0;     // 0=All, 1=Chipped(T0), 2=Mottled(T5), 3=Clear(T10)
    std::string gemFamilyFilter;
    int runeTypeFilter = 0;    // 0=All, 1=Compatible, 2=Active, 3=Passive, 4=Utility, 5=Cerim
    int presetKindFilter = 0;  // 0=All, 1=Designs, 2=Templates

    int slot = -1;
    int left = 0, mid = 0, right = 0, width = 0, height = 0;
    int hdrH = 0, warnH = 0, bodyTop = 0;
    RECT nameBox{}, queryBox{}, levelBox{}, pointBox{}, cLevelBox{}, seedBox{}, durBox{}, countBox{}, cardRect{};
    POINT mouse{-1, -1};
    std::vector<Row> rows;
    std::vector<Option> options;
    std::vector<Target> targets;
    std::vector<nrfw::forge::ValidationIssue> activeWarnings;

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
    static void Move(HWND h, RECT r) { MoveWindow(h, r.left, r.top, std::max(0, W(r)), std::max(0, H(r)), TRUE); }
    void Redraw() { if (hwnd) InvalidateRect(hwnd, nullptr, FALSE); }
    void Say(const std::wstring& msg, bool ok = false) { host.SetToast(msg, ok); }
    bool Picker() const { return page != Base && page != Presets; }

    static std::wstring ReadClipboardText(HWND owner) {
        std::wstring out;
        if (!OpenClipboard(owner)) return out;
        HANDLE hData = GetClipboardData(CF_UNICODETEXT);
        if (hData) {
            const SIZE_T bytes = GlobalSize(hData);
            const wchar_t* ptr = static_cast<const wchar_t*>(GlobalLock(hData));
            if (ptr && bytes >= sizeof(wchar_t)) {
                const size_t maxChars = std::min<size_t>(bytes / sizeof(wchar_t), 262144);
                size_t len = 0;
                while (len < maxChars && ptr[len] != L'\0') ++len;
                out.assign(ptr, len);
            }
            if (ptr) GlobalUnlock(hData);
        }
        CloseClipboard();
        return out;
    }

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
        cLevelEdit = host.CreateDarkEdit(hwnd, CreationLevelEdit, L"", EnterNumber, true, 2);
        seedEdit = host.CreateDarkEdit(hwnd, SeedEdit, L"", EnterNumber, false, 12);
        durEdit = host.CreateDarkEdit(hwnd, DurabilityEdit, L"", EnterNumber, true, 6);
        countEdit = host.CreateDarkEdit(hwnd, CountEdit, L"", EnterNumber, true, 4);
        SetPropW(search, kPropEscClear, reinterpret_cast<HANDLE>(1));
        SetPropW(query, kPropEscClear, reinterpret_cast<HANDLE>(1));
        SetPropW(search, kPropNavList, list);
        SetPropW(query, kPropNavList, choices);
        if (!search || !list || !query || !choices || !level || !points ||
            !cLevelEdit || !seedEdit || !durEdit || !countEdit) { Destroy(); return false; }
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

    void DestroyCardFonts() noexcept {
        auto del = [](HFONT& f) { if (f) { DeleteObject(f); f = nullptr; } };
        del(fCardTitle); del(fCardStat); del(fCardBody); del(fCardBold);
        cardFontDpi = 0;
    }
    void EnsureCardFonts() noexcept {
        if (cardFontDpi == host.dpi_ && fCardTitle && fCardStat && fCardBody && fCardBold) return;
        DestroyCardFonts();
        const wchar_t* face = L"Microsoft YaHei UI";
        fCardTitle = FontSet::MakeFont(S(19), FW_SEMIBOLD, face);
        fCardStat  = FontSet::MakeFont(S(16), FW_SEMIBOLD, face);
        fCardBody  = FontSet::MakeFont(S(14), FW_NORMAL,   face);
        fCardBold  = FontSet::MakeFont(S(14), FW_SEMIBOLD, face);
        cardFontDpi = host.dpi_;
    }
    HFONT CardTitleFont() const noexcept { return fCardTitle ? fCardTitle : Fonts().title; }
    HFONT CardStatFont()  const noexcept { return fCardStat  ? fCardStat  : Fonts().title; }
    HFONT CardBodyFont()  const noexcept { return fCardBody  ? fCardBody  : Fonts().body; }
    HFONT CardBoldFont()  const noexcept { return fCardBold  ? fCardBold  : Fonts().bodyBold; }

public:
    explicit NativeForge(Host& parent) : host(parent) {}
    ~NativeForge() { DestroyCardFonts(); }
    void Destroy() {
        DestroyCardFonts();
        if (hwnd) DestroyWindow(hwnd);
    }
    bool IsFreeMode() const { return !strict; }
    void ToggleFreeMode() {
        if (!hwnd) return;
        Click(SetModeStrict, strict ? 0 : 1);
    }
    void OpenPage(int pageIdx) {
        if (!hwnd) return;
        if (pageIdx >= 0 && pageIdx <= int(Presets)) ChangePage(Page(pageIdx));
    }
    void MaxAllCurrent() {
        if (!hwnd || !Selected()) return;
        Click(Maximize, 0);
    }
    void CopyCurrentBuild() {
        if (!hwnd || !Selected()) return;
        Click(CopyBuild, 0);
    }
    void PasteCurrentBuild() {
        if (!hwnd || !Selected()) return;
        Click(PasteBuild, 0);
    }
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
                ResetFilters();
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
        hdrH = S(36);
        RefreshWarnings();
        warnH = activeWarnings.empty() ? 0 : S(26);
        bodyTop = hdrH + S(4) + (warnH > 0 ? warnH + S(4) : 0);
        left = width * 22 / 100;
        mid = left + S(7);
        right = width - width * 33 / 100;
        Move(hwnd, rc);
        EnsureCardFonts();
        if (tips) SendMessageW(tips, TTM_SETMAXTIPWIDTH, 0, S(420));
        for (auto h : {search, query, level, points, cLevelEdit, seedEdit, durEdit, countEdit, list, choices})
            SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(Fonts().body), TRUE);
        SendMessageW(list, LB_SETITEMHEIGHT, 0, S(52));
        SendMessageW(choices, LB_SETITEMHEIGHT, 0, S(50));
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
        if (p) draft.Sync(*p, Snap(), strict);
        if (!draft.guid && source == Worn && !HasWorn()) source = Bag;
        RebuildRows();
        if (!draft.guid && !needSelection && !rows.empty()) { SelectRow(0); return; }
        const bool hadWarn = !activeWarnings.empty();
        RefreshWarnings();
        const bool warnChanged = hadWarn != !activeWarnings.empty();
        if (warnChanged) {
            warnH = activeWarnings.empty() ? 0 : S(24);
            bodyTop = hdrH + S(5) + (warnH > 0 ? warnH + S(4) : 0);
            PositionInputs();
        }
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
    void ResetFilters() {
        catFilter = -1;
        subFilter = 0;
        rarityFilter = -1;
        weaponClassFilter = 0;
        charClassFilter = 0;
    }
    bool HasActiveFilters() const {
        return catFilter >= 0 || subFilter != 0 || rarityFilter >= 0 || weaponClassFilter > 0 || charClassFilter > 0;
    }
    void RefreshWarnings() {
        activeWarnings.clear();
        const auto* p = Selected();
        if (!p) return;
        activeWarnings = rules.CollectWarnings(*p, draft.gear, Snap().heroActiveModifierCount, Snap().heroPassiveRuneModCount);
    }
    int FooterHeight() const {
        return actionMode == ModeTransform && !draft.New() ? S(124) : S(94);
    }
    void PositionInputs() {
        updating = true;
        const int pad = S(10), lEnd = left - pad;
        nameBox = {pad, bodyTop + S(66), lEnd, bodyTop + S(94)};
        Move(list, {S(8), bodyTop + S(156), left - S(8), std::max<LONG>(bodyTop + S(180), height - S(28))});

        const int rx = right + S(12), rEnd = width - S(12);
        queryBox = {rx, bodyTop + S(42), rEnd, bodyTop + S(70)};

        // Base tab numeric edit boxes
        const int baseY0 = bodyTop + S(42);
        levelBox = {rEnd - S(104), baseY0, rEnd - S(36), baseY0 + S(28)};
        pointBox = {rEnd - S(104), baseY0 + S(226), rEnd - S(36), baseY0 + S(254)};

        const int advTop = baseY0 + S(316);
        const int halfW = (rEnd - rx - S(8)) / 2;
        cLevelBox = {rx + halfW - S(72), advTop, rx + halfW - S(26), advTop + S(24)};
        seedBox   = {rx + halfW + S(44), advTop, rEnd - S(46), advTop + S(24)};
        durBox    = {rx + S(42), advTop + S(30), rx + halfW - S(44), advTop + S(54)};
        countBox  = {rx + halfW + S(76), advTop + S(30), rEnd - S(26), advTop + S(54)};

        auto place = [&](HWND edit, RECT r, bool show, const wchar_t* cue) {
            InflateRect(&r, -S(5), -S(4));
            Move(edit, r);
            SendMessageW(edit, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(cue));
            ShowWindow(edit, show ? SW_SHOW : SW_HIDE);
        };
        const auto* p = Selected();
        const auto& g = draft.gear;
        place(search, nameBox, true, pickingTransformTarget
            ? T(L"搜索目标底材 (点选替换)", L"Find target item to replace")
            : T(L"搜索装备 (Ctrl+F)", L"Find gear (Ctrl+F)"));
        place(query, queryBox, page != Base,
            page == Presets ? T(L"预设/模板名称", L"Design / template name")
            : (page == Gems && gemCustomEnchMode) ? T(L"搜索任意词条替换宝石效果", L"Search any affix for custom gem effect")
            : T(L"搜索名称、词条或效果", L"Search name or effect"));
        const bool onBase = page == Base && p != nullptr;
        place(level, levelBox, onBase, L"");
        place(points, pointBox, onBase && p->potential, L"");
        const bool showAdvBoxes = onBase && showAdvanced && (advTop + S(56) <= height - FooterHeight() - S(4));
        place(cLevelEdit, cLevelBox, showAdvBoxes, L"");
        place(seedEdit, seedBox, showAdvBoxes, L"0");
        place(durEdit, durBox, showAdvBoxes && !g.repair, L"");
        place(countEdit, countBox, showAdvBoxes, L"1");

        if (GetFocus() != level) SetWindowTextW(level, N(g.level).c_str());
        if (GetFocus() != points) SetWindowTextW(points, N(g.points).c_str());
        if (GetFocus() != cLevelEdit) SetWindowTextW(cLevelEdit, N(g.creationLevel).c_str());
        if (GetFocus() != seedEdit) SetWindowTextW(seedEdit, std::to_wstring(g.seed).c_str());
        if (GetFocus() != durEdit) SetWindowTextW(durEdit, N(g.durability).c_str());
        if (GetFocus() != countEdit) SetWindowTextW(countEdit, N(g.count).c_str());

        int choicesTop = bodyTop + S(168);
        if (page == Presets) choicesTop = bodyTop + S(142);
        else if (page == Facets) choicesTop = bodyTop + S(142);
        if (pendingFreeId != 0 && page != Base && page != Presets) choicesTop += S(30);
        const int choicesBot = height - FooterHeight() - S(36);
        Move(choices, {right + S(10), choicesTop, width - S(10), std::max<LONG>(choicesTop + S(40), choicesBot)});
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
        draft.Select(*p, Snap().worldRevision, b, strict);
        needSelection = false;
        pickingTransformTarget = false;
        transformTargetGuid = 0;
        pendingFreeId = 0;
        gemCustomEnchMode = false;
        actionMode = b ? ModeEdit : ModeSpawn;
        page = Base;
        slot = -1;
        ClearQuery();
    }
    void SelectRow(int i) {
        if (i < 0 || i >= int(rows.size())) return;
        const auto& row = rows[i];
        if (pickingTransformTarget && source == Catalog) {
            transformTargetGuid = row.id;
            pickingTransformTarget = false;
            actionMode = ModeTransform;
            if (auto tp = rules.Item(row.id)) {
                Say(std::wstring(T(L"已选替换目标：", L"Replace target: ")) + tp->Name(en()), true);
            }
            Update();
            return;
        }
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
        gemCustomEnchMode = false;
        pendingFreeId = 0;
        slot = index >= 0 ? index : (page == Runes ? 0 : -1);
        ClearQuery();
        if (page == Presets) designsReady = designs.LoadOpt(&rules);
        Update();
    }
    static bool Match(const nrfw::forge::Named& n, const std::wstring& token) {
        return ContainsAsciiICase(n.zh.c_str(), token) || ContainsAsciiICase(n.en.c_str(), token)
            || ContainsAsciiICase(n.key.c_str(), token);
    }

    bool MatchesSubFilter(const Profile& p) const {
        if (subFilter == 0) return true;
        if (catFilter == 0) { // Weapon
            switch (subFilter) {
            case 1: return p.hand == "1H" && p.subtype != L"wand";
            case 2: return p.hand == "2H" && p.subtype != L"staff";
            case 3: return p.hand == "DualWield";
            case 4: return p.hand == "Ranged" && p.subtype != L"bowgun";
            case 5: return p.subtype == L"staff";
            case 6: return p.subtype == L"wand";
            case 7: return p.subtype == L"bowgun";
            default: return true;
            }
        }
        if (catFilter == 1 || catFilter == 2) { // Shield / Offhand
            switch (subFilter) {
            case 1: return p.cat == "shield";
            case 2: return p.subtype == L"quiver";
            case 3: return p.subtype == L"tome";
            case 4: return p.subtype == L"pipe";
            case 5: return p.subtype == L"orb";
            case 6: return p.subtype == L"bowgun";
            case 7: return p.subtype == L"light" || p.subtype == L"trinket" || p.subtype == L"offhand";
            default: return true;
            }
        }
        if (catFilter >= 3 && catFilter <= 6) { // Armor material
            return p.material == subFilter;
        }
        // Global sub-filter when catFilter == -1
        switch (subFilter) {
        case 1: return p.hand == "1H";
        case 2: return p.hand == "2H";
        case 3: return p.hand == "DualWield";
        case 4: return p.hand == "Ranged";
        case 5: return p.subtype == L"staff";
        case 6: return p.subtype == L"wand";
        case 7: return p.cat == "shield";
        case 8: return p.subtype == L"quiver";
        case 9: return p.subtype == L"tome";
        case 10: return p.subtype == L"pipe";
        case 11: return p.subtype == L"orb";
        case 12: return p.subtype == L"bowgun";
        case 13: return p.material == 1;
        case 14: return p.material == 2;
        case 15: return p.material == 3;
        case 16: return p.material == 4;
        default: return true;
        }
    }

    std::wstring SubFilterLabel() const {
        if (subFilter == 0) return T(L"子类", L"Sub");
        if (catFilter == 0) {
            const wchar_t* zh[] = {L"子类", L"单手", L"双手", L"双持", L"弓箭", L"法杖", L"魔杖", L"手弩"};
            const wchar_t* enS[] = {L"Sub", L"1H", L"2H", L"Dual", L"Bow", L"Staff", L"Wand", L"Bowgun"};
            return subFilter < int(std::size(zh)) ? T(zh[subFilter], enS[subFilter]) : T(L"子类", L"Sub");
        }
        if (catFilter == 1 || catFilter == 2) {
            const wchar_t* zh[] = {L"子类", L"盾牌", L"箭袋", L"法典", L"烟斗", L"法球", L"手弩", L"灯/饰"};
            const wchar_t* enS[] = {L"Sub", L"Shield", L"Quiver", L"Tome", L"Pipe", L"Orb", L"Bowgun", L"Misc"};
            return subFilter < int(std::size(zh)) ? T(zh[subFilter], enS[subFilter]) : T(L"子类", L"Sub");
        }
        if (catFilter >= 3 && catFilter <= 6) {
            const wchar_t* zh[] = {L"材质", L"布甲", L"皮甲", L"锁甲", L"板甲"};
            const wchar_t* enS[] = {L"Mat", L"Cloth", L"Leather", L"Mesh", L"Plate"};
            return subFilter < int(std::size(zh)) ? T(zh[subFilter], enS[subFilter]) : T(L"材质", L"Mat");
        }
        const wchar_t* zh[] = {L"子类", L"单手", L"双手", L"双持", L"远程", L"法杖", L"魔杖",
                               L"盾牌", L"箭袋", L"法典", L"烟斗", L"法球", L"手弩", L"布甲", L"皮甲", L"锁甲", L"板甲"};
        const wchar_t* enS[] = {L"Sub", L"1H", L"2H", L"Dual", L"Ranged", L"Staff", L"Wand",
                                L"Shield", L"Quiver", L"Tome", L"Pipe", L"Orb", L"Bowgun", L"Cloth", L"Leather", L"Mesh", L"Plate"};
        return subFilter < int(std::size(zh)) ? T(zh[subFilter], enS[subFilter]) : T(L"子类", L"Sub");
    }

    void RebuildRows() {
        auto tokens = SplitSearchTokens(GetEditText(search));
        auto previous = std::move(rows);
        rows.clear();
        int selected = -1;
        auto add = [&](const Profile& p, const nrfw::BagItemSnapshot* b) {
            if (catFilter >= 0) {
                if (catFilter == 2 && subFilter == 1) {
                    if (p.cat != "shield") return;
                } else if (catFilter == 2 && subFilter == 6) {
                    if (p.subtype != L"bowgun") return;
                } else if (p.CategoryIndex() != catFilter) return;
            }
            if (!MatchesSubFilter(p)) return;
            const int effRarity = b ? b->rarity : (p.unique ? p.uniqueRarity : 0);
            if (rarityFilter >= 0) {
                if (b) { if (b->rarity != rarityFilter) return; }
                else {
                    if (rarityFilter == 3 && !p.unique) return;
                    if (rarityFilter < 3 && p.unique && p.uniqueRarity != rarityFilter) return;
                    if (rarityFilter < 3 && !p.unique && p.maxRarity < rarityFilter) return;
                }
            }
            if (weaponClassFilter > 0 && p.weaponClass != weaponClassFilter) return;
            if (charClassFilter > 0 && p.charClass != charClassFilter) return;
            for (const auto& t : tokens) {
                if (Match(p, t) || ContainsAsciiICase(p.subtype.c_str(), t)) continue;
                if (p.weaponClass > 0 && ContainsAsciiICase(rules.WeaponClassName(p.weaponClass, en()).c_str(), t)) continue;
                if (p.charClass > 0 && (ContainsAsciiICase(trainer::GetClassNameZh(p.charClass), t) ||
                                        ContainsAsciiICase(trainer::GetClassNameEn(p.charClass), t))) continue;
                const auto* item = nrfw::FindCatalogItemByGuid(p.guid);
                if (item && ContainsAsciiICase(item->subTag, t)) continue;
                bool found = false;
                if (b) for (size_t i = 0; i < std::min<size_t>(b->affixCount, nrfw::kMaxItemAffixes); ++i) {
                    auto a = nrfw::forge::Lookup(rules.affixes, b->affixes[i].guid);
                    if (a && Match(*a, t)) { found = true; break; }
                }
                if (!found) return;
            }
            if (!pickingTransformTarget && draft.guid == p.guid && (b ? draft.ref == b->itemRef : draft.New()))
                selected = int(rows.size());
            if (pickingTransformTarget && transformTargetGuid == p.guid)
                selected = int(rows.size());
            rows.push_back({p.guid, b ? b->itemRef : nrfw::ItemRefHandle{}, effRarity, b ? b->level : 0, b && b->equipped});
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

    int EditableRuneSlotCount(const Profile& p) const {
        if (p.runeSlots <= 0) return 0;
        return !strict ? int(nrfw::kMaxItemRunes) : std::min<int>(p.runeSlots, int(nrfw::kMaxItemRunes));
    }
    bool RuneStaticFlag(int index) const {
        const auto* b = draft.Live(Snap());
        return b && index >= 0 && index < int(b->runes.size()) && (b->runes[index].flags & 1);
    }
    bool RuneLocked(int index) const {
        return strict && RuneStaticFlag(index);
    }

    std::wstring ShortIssuePill(const std::string& code) const {
        if (code == "vanilla_dead_stub") return T(L"无效空词条", L"Dead stub");
        if (code == "vanilla_slot_noop") return T(L"原版该部位不生效", L"No-op on slot");
        if (code == "vanilla_exclusive_group") return T(L"同件互斥组覆盖", L"ExclGroup clash");
        if (code == "vanilla_dup_no_stack") return T(L"同件重复不叠加", L"No-stack dup");
        if (code == "gem_level_not_persistent") return T(L"重读档重置等级", L"Resets on reload");
        if (code == "vanilla_level_cap") return T(L"原版上限Lv34", L"Vanilla max Lv34");
        if (code == "not_enchantable") return T(L"引擎不可附魔", L"Not enchantable");
        if (code == "socket_limit") return T(L"引擎不可镶嵌", L"No sockets");
        if (code == "gems_exceed_sockets") return T(L"孔位已满", L"Sockets full");
        if (code == "affix_limit") return T(L"已满6词条", L"Max 6 affixes");
        if (code == "passive_rune_cap") return T(L"被动超16", L"Passive>16");
        if (code == "vanilla_socket_limit") return T(L"原版限3孔", L"Vanilla<=3");
        if (code == "rarity_affix_budget") return T(L"原版词条/孔上限", L"Vanilla budget");
        if (code == "facet_incompatible") return T(L"切面部位不符", L"Slot mismatch");
        if (code == "affix_retired") return T(L"已退役词条", L"Retired");
        if (code == "affix_mask_mismatch") return T(L"部位/池不符", L"Pool/Slot");
        if (code == "affix_group_conflict") return T(L"互斥组冲突", L"Group conflict");
        if (code == "affix_duplicate") return T(L"重复词条", L"Duplicate");
        if (code == "gem_family_conflict") return T(L"宝石族冲突", L"Family clash");
        if (code == "gem_duplicate") return T(L"重复宝石", L"Duplicate gem");
        if (code == "gem_custom_ench") return T(L"需自由模式", L"Free mode");
        if (code == "rune_weapon_mismatch") return T(L"武器不兼容", L"Class mismatch");
        if (code == "rune_duplicate") return T(L"重复符文", L"Duplicate rune");
        if (code == "unique_rarity_locked") return T(L"传奇锁定", L"Unique locked");
        return T(L"原版受限", L"Restricted");
    }

    bool InsertWithMode(Gear& g, const Profile& p, Id id, bool useStrict, std::wstring* outReason = nullptr, bool* outHard = nullptr) const {
        if (outReason) outReason->clear();
        if (outHard) *outHard = false;
        if (page == Gems && gemCustomEnchMode) {
            if (slot < 0 || slot >= int(g.gems.size())) {
                if (outReason) *outReason = T(L"未选中宝石", L"Select gem");
                if (outHard) *outHard = true;
                return false;
            }
            if (!nrfw::forge::Lookup(rules.affixes, id)) {
                if (outHard) *outHard = true;
                return false;
            }
            g.gems[slot].enchGuid = id;
        } else if (page == Affixes) {
            const auto def = nrfw::forge::Lookup(rules.affixes, id);
            if (!def) { if (outHard) *outHard = true; return false; }
            if (def->retired && !includeRetired) {
                if (outReason) *outReason = T(L"已退役", L"Retired");
                if (outHard) *outHard = useStrict;
                return false;
            }
            if (slot >= 0 && slot < int(g.affixes.size())) {
                if (!rules.Editable(p, g.affixes[slot].guid, useStrict)) {
                    if (outReason) *outReason = T(L"需自由模式", L"Free mode");
                    if (outHard) *outHard = !p.isSimEnchantable && !p.bit;
                    return false;
                }
                g.affixes[slot].guid = id;
            } else {
                if (g.affixes.size() >= nrfw::kMaxItemAffixes) {
                    if (outReason) *outReason = T(L"已满6词条", L"Max 6");
                    if (outHard) *outHard = true;
                    return false;
                }
                if (useStrict) {
                    if (p.unique) {
                        if (outReason) *outReason = T(L"需自由模式", L"Free mode");
                        if (outHard) *outHard = !p.isSimEnchantable && !p.bit;
                        return false;
                    }
                    if (!rules.AppendAffix(p, g, id, true)) {
                        if (outReason) *outReason = !p.bit ? T(L"引擎不可附魔", L"No enchants") : T(L"原版限制", L"Vanilla limit");
                        if (outHard) *outHard = !p.isSimEnchantable && !p.bit;
                        return false;
                    }
                } else {
                    if (!p.isSimEnchantable && !p.bit) {
                        if (outReason) *outReason = T(L"引擎不可附魔", L"Not enchantable");
                        if (outHard) *outHard = true;
                        return false;
                    }
                    g.affixes.push_back({id, 0, 10});
                }
            }
        } else if (page == Facets) {
            if (!p.CanSetFacet(useStrict)) {
                if (outReason) *outReason = p.CanSetFacet(false) ? T(L"需自由模式", L"Free mode") : T(L"引擎不可附魔", L"Not enchantable");
                if (outHard) *outHard = !p.CanSetFacet(false);
                return false;
            }
            g.facet = {id, 0, 1};
        } else if (page == Runes) {
            const int maxR = !useStrict ? int(nrfw::kMaxItemRunes) : p.runeSlots;
            if (slot < 0 || slot >= maxR) {
                if (outReason) *outReason = T(L"槽位不可用", L"Slot locked");
                if (outHard) *outHard = p.runeSlots <= 0;
                return false;
            }
            if (useStrict && RuneStaticFlag(slot)) {
                if (outReason) *outReason = T(L"固有锁定", L"Static slot");
                if (outHard) *outHard = false;
                return false;
            }
            g.runes[slot] = {uint8_t(slot), id, true};
        } else if (page == Gems) {
            auto gem = nrfw::forge::Lookup(rules.gems, id);
            if (!gem) { if (outHard) *outHard = true; return false; }
            if (!p.canHaveGems) {
                if (outReason) *outReason = T(L"引擎不可镶嵌", L"No gems");
                if (outHard) *outHard = true;
                return false;
            }
            nrfw::EditGemSpec m{id, gem->affix[p.GemIndex()], int16_t(gem->NativeEnchLevel()), 0};
            if (slot >= 0 && slot < int(g.gems.size())) {
                m.exaltStacks = g.gems[slot].exaltStacks;
                g.gems[slot] = m;
            } else {
                if (int(g.gems.size()) >= g.sockets) {
                    const int maxS = rules.MaxSockets(p, g, useStrict);
                    if (g.sockets < maxS) {
                        g.SetSockets(p, g.sockets + 1, useStrict);
                    } else {
                        const int hardMaxS = rules.MaxSockets(p, g, false);
                        if (outReason) *outReason = (g.sockets < hardMaxS) ? T(L"原版限3孔/满", L"Vanilla sock cap") : T(L"孔位已满", L"Sockets full");
                        if (outHard) *outHard = (g.sockets >= hardMaxS);
                        return false;
                    }
                }
                g.gems.push_back(m);
            }
        } else return false;

        auto hard = rules.CheckHardLimits(p, g);
        if (!hard.empty()) {
            if (outReason) *outReason = ShortIssuePill(hard.front().code);
            if (outHard) *outHard = true;
            return false;
        }
        if (useStrict) {
            auto soft = rules.CheckVanillaRules(p, g);
            if (!soft.empty()) {
                if (outReason) *outReason = ShortIssuePill(soft.front().code);
                if (outHard) *outHard = false;
                return false;
            }
        }
        return true;
    }

    bool Insert(Gear& g, const Profile& p, Id id) const {
        return InsertWithMode(g, p, id, strict);
    }

    std::wstring Category(int index) const {
        const wchar_t* zh[] = {L"武器", L"盾牌", L"副手", L"胸甲", L"头盔", L"护腿", L"手套", L"戒指", L"采集工具"};
        const wchar_t* english[] = {L"Weapon", L"Shield", L"Offhand", L"Chest", L"Helm", L"Legs", L"Gloves", L"Ring", L"Tool"};
        return index < 0 || index >= int(std::size(zh)) ? T(L"全部分类", L"All Cat") : T(zh[index], english[index]);
    }
    std::wstring Type(const Profile& p) const {
        const wchar_t* zh[] = {L"", L"布甲", L"皮甲", L"锁甲", L"板甲"};
        const wchar_t* english[] = {L"", L"Cloth", L"Leather", L"Mesh", L"Plate"};
        auto s = Category(p.CategoryIndex());
        if (p.weaponClass > 0) {
            if (auto cls = rules.WeaponClassName(p.weaponClass, en()); !cls.empty()) s = cls;
        }
        if (p.material) s = std::wstring(T(zh[p.material], english[p.material])) + L" · " + s;
        if (p.twoHanded) s += T(L" · 双手", L" · 2H");
        if (p.charClass > 0) {
            s += L" · ";
            s += en() ? trainer::GetClassNameEn(p.charClass) : trainer::GetClassNameZh(p.charClass);
        }
        return s;
    }

    bool MatchesAffixTypeFilter(const nrfw::forge::Effect& a) const {
        if (affixTypeFilter < 0) return true;
        switch (affixTypeFilter) {
        case 0: return a.type == 0 || (a.type == 1 && !a.Purple()); // 正面/常规
        case 2: return a.type == 2;                                // 诅咒/负面
        case 10: return a.Purple() && a.type != 6;                 // 紫词条
        case 6: return a.type == 6;                                // 职业特质
        case 4: return a.type == 4 || a.enchType == 3;             // 传奇
        case 5: return a.type == 5 || a.enchType == 5;             // 宝石词条
        default: return true;
        }
    }

    void BuildOptions() {
        options.clear();
        lockedSlot = page == Runes && RuneLocked(slot);
        const Profile* p = Selected();
        if (page == Presets && designsReady) {
            const auto tokens = SplitSearchTokens(GetEditText(query));
            for (int idx = 0; idx < int(designs.rows.size()); ++idx) {
                const auto& d = designs.rows[idx];
                if (presetKindFilter == 1 && d.IsTemplate()) continue;
                if (presetKindFilter == 2 && !d.IsTemplate()) continue;
                const auto item = d.IsTemplate() ? nullptr : rules.Item(d.guid);
                if (!d.IsTemplate() && !item) continue;
                std::wstring sub = d.IsTemplate()
                    ? (T(L"跨装模板 · ", L"Template · ") + N(int(d.gear.affixes.size())) + T(L"词条 ", L" aff ") +
                       N(int(d.gear.gems.size())) + T(L"宝石", L" gem"))
                    : (item->Name(en()) + L" · Lv." + N(d.gear.level));
                bool ok = true;
                for (const auto& t : tokens) {
                    if (!ContainsAsciiICase(d.name.c_str(), t) && !ContainsAsciiICase(sub.c_str(), t)) { ok = false; break; }
                }
                if (!ok) continue;
                std::wstring badge = d.IsTemplate() ? T(L"模板", L"TPL") : T(L"整装", L"GEAR");
                if (d.freeMode) badge += T(L"·自由", L"·FREE");
                options.push_back({d.guid, d.name, sub, badge, false, false, idx, d.id});
            }
        } else if (p && Picker()) {
            const auto tokens = SplitSearchTokens(GetEditText(query));
            const auto& g = draft.gear;
            auto textMatch = [&](const nrfw::forge::Named& row, const std::wstring& extra = {}) {
                for (const auto& t : tokens) {
                    if (!Match(row, t) && !ContainsAsciiICase(extra.c_str(), t)) return false;
                }
                return true;
            };
            if (page == Affixes || page == Facets || (page == Gems && gemCustomEnchMode)) {
                const bool forFacet = (page == Facets);
                const bool forCustomGem = (page == Gems && gemCustomEnchMode);
                for (const auto& [id, a] : rules.affixes) {
                    if (forFacet && a.type != 3) continue;
                    if (!forFacet && !forCustomGem) {
                        if (!MatchesAffixTypeFilter(a)) continue;
                        if (a.retired && !includeRetired && !showIncompatible) continue;
                        if (strict && !showIncompatible && !a.Selectable(true)) continue;
                        if (!strict && !a.Selectable(false, includeRetired || showIncompatible)) continue;
                    }
                    if (!textMatch(a, a.Detail(en()))) continue;

                    Gear test = g;
                    std::wstring reason;
                    bool hard = false;
                    const bool ok = InsertWithMode(test, *p, id, strict, &reason, &hard);
                    if (!ok && !showIncompatible) continue;
                    if (!ok && strict && !hard) {
                        Gear freeTest = g;
                        std::wstring freeReason;
                        bool freeHard = false;
                        if (!InsertWithMode(freeTest, *p, id, false, &freeReason, &freeHard)) {
                            hard = freeHard;
                            if (!freeReason.empty()) reason = freeReason;
                        }
                    }
                    std::wstring note;
                    if (ok && test.rarity != g.rarity)
                        note = T(L"升为", L"→ ") + std::wstring(RarityName(uint8_t(test.rarity), en())) + L" · ";
                    if (ok && test.sockets < g.sockets)
                        note += T(L"空孔-", L"Sock-") + N(g.sockets - test.sockets) + L" · ";

                    nrfw::EditAffixSpec roll{id, 0, int16_t(forFacet ? 1 : 10)};
                    if (page == Affixes && slot >= 0 && slot < int(g.affixes.size())) {
                        roll.level = g.affixes[slot].level;
                        roll.exaltStacks = g.affixes[slot].exaltStacks;
                    } else if (forCustomGem && slot >= 0 && slot < int(g.gems.size())) {
                        roll.level = g.gems[slot].level;
                        roll.exaltStacks = g.gems[slot].exaltStacks;
                    }
                    auto sub = a.Detail(en());
                    if (sub.empty()) {
                        sub = std::wstring(en() ? nrfw::AffixTypeNameEn(uint8_t(a.type)) : nrfw::AffixTypeNameZh(uint8_t(a.type)))
                            + L" · T" + N(roll.level)
                            + (a.group ? L" · " + std::wstring(T(L"组", L"G")) + N(a.group) : L"");
                    }
                    options.push_back({id, rules.Format(*p, roll, en()), note + sub, ok ? L"" : reason, !ok, hard, a.type, {}});
                }
                if (page == Affixes && slot < 0 && g.rarity < 2) {
                    std::stable_partition(options.begin(), options.end(), [&](const Option& o) {
                        if (o.incompatible) return false;
                        const auto def = nrfw::forge::Lookup(rules.affixes, o.id);
                        return def && !def->Purple();
                    });
                }
                if (showIncompatible) {
                    std::stable_partition(options.begin(), options.end(), [](const Option& o) { return !o.incompatible; });
                }
            } else if (page == Gems) {
                std::vector<const std::pair<const Id, nrfw::forge::Gem>*> sorted;
                sorted.reserve(rules.gems.size());
                for (const auto& kv : rules.gems) {
                    if (gemTierFilter > 0 && kv.second.tier != gemTierFilter) continue;
                    if (!gemFamilyFilter.empty() && kv.second.familyName != gemFamilyFilter) continue;
                    sorted.push_back(&kv);
                }
                std::sort(sorted.begin(), sorted.end(), [](const auto* a, const auto* b) {
                    if (a->second.familyName != b->second.familyName) return a->second.familyName < b->second.familyName;
                    return a->second.tier > b->second.tier; // Clear(3) -> Mottled(2) -> Chipped(1)
                });
                for (const auto* kv : sorted) {
                    const Id id = kv->first;
                    const auto& gem = kv->second;
                    const int nativeLv = gem.NativeEnchLevel();
                    const auto effect = rules.Format(*p, {gem.affix[p->GemIndex()], 0, int16_t(nativeLv)}, en());
                    const std::wstring famW = nrfw::detail_presets::Utf8ToWide(gem.familyName);
                    if (!textMatch(gem, effect + L" " + famW)) continue;
                    Gear test = g;
                    std::wstring reason;
                    bool hard = false;
                    const bool ok = InsertWithMode(test, *p, id, strict, &reason, &hard);
                    if (!ok && !showIncompatible) continue;
                    const wchar_t* tierTag = gem.tier == 1 ? T(L"碎裂 T0", L"Chipped T0")
                        : gem.tier == 2 ? T(L"斑驳 T5", L"Mottled T5") : T(L"纯净 T10", L"Clear T10");
                    options.push_back({id, gem.Name(en()), std::wstring(tierTag) + L" · " + effect, ok ? L"" : reason, !ok, hard, gem.tier, {}});
                }
                if (showIncompatible) {
                    std::stable_partition(options.begin(), options.end(), [](const Option& o) { return !o.incompatible; });
                }
            } else if (page == Runes) {
                for (const auto& [id, rune] : rules.runes) {
                    if (runeTypeFilter == 1 && !rune.Fits(*p)) continue;
                    if (runeTypeFilter == 2 && rune.hasEquippedModifier) continue;
                    if (runeTypeFilter == 3 && !rune.hasEquippedModifier) continue;
                    if (runeTypeFilter == 4 && !rune.isUtility) continue;
                    if (runeTypeFilter == 5 && !rune.isCerim) continue;
                    if (!textMatch(rune, rune.Desc(en()))) continue;

                    Gear test = g;
                    std::wstring reason;
                    bool hard = false;
                    const bool ok = InsertWithMode(test, *p, id, strict, &reason, &hard);
                    if (!ok && !showIncompatible) continue;
                    std::wstring sub = T(L"专注 ", L"Focus ") + nrfw::forge::Decimal(rune.focus);
                    if (rune.hasEquippedModifier) sub += T(L" · 被动", L" · Passive");
                    if (rune.isUtility) sub += T(L" · 功能", L" · Util");
                    if (rune.isCerim) sub += T(L" · 塞利姆", L" · Cerim");
                    if (!rune.Fits(*p)) sub += T(L" · ⚠跨武器类", L" · ⚠Cross-Class");
                    options.push_back({id, rune.Name(en()), sub, ok ? L"" : reason, !ok, hard, rune.hasEquippedModifier ? 1 : 0, {}});
                }
                if (showIncompatible) {
                    std::stable_partition(options.begin(), options.end(), [](const Option& o) { return !o.incompatible; });
                }
            }
        }
        SetList(choices, int(options.size()), options.empty() ? -1 : 0);
    }

    void Update() {
        targets.clear();
        RefreshWarnings();
        warnH = activeWarnings.empty() ? 0 : S(24);
        bodyTop = hdrH + S(5) + (warnH > 0 ? warnH + S(4) : 0);
        BuildOptions();
        PositionInputs();
        Redraw();
    }

    const wchar_t* Blocker() const {
        auto p = Selected();
        if (!p) return T(L"请选择一件装备", L"Select equipment");
        if (draft.stale || draft.world != Snap().worldRevision || (!draft.New() && !draft.Live(Snap())))
            return T(L"装备已变动，请重新选择", L"Gear changed. Reselect item.");
        if (draft.unresolved) return T(L"装备数据不完整，请刷新", L"Missing gear data. Refresh first.");
        if (!Snap().inWorld || !Snap().writeAllowed) return T(L"只读预览", L"Read only");

        if (actionMode == ModeSpawn || draft.New()) {
            if (!Snap().simBridgeReady && !Snap().coopAvailable)
                return T(L"等待原生桥就绪", L"Waiting for SimBridge");
            return draft.Validate(rules, *p, strict, en());
        }
        if (actionMode == ModeTransform) {
            if (!transformTargetGuid) return T(L"请先选择替换目标底材", L"Select target item template");
            const auto* tp = rules.Item(transformTargetGuid);
            if (!tp) return T(L"替换目标无效", L"Invalid target template");
            const auto* live = draft.Live(Snap());
            if (live && live->equipped) {
                if (p->cat == "weapon" || tp->cat != p->cat) {
                    return T(L"安全拦截(#23)：请先卸下已装备武器/跨类装备再替换模板",
                             L"Blocked (#23): Unequip weapon / cross-type gear before replacing template");
                }
            }
            // Validate target against Tier 0 hard limits (and Vanilla if strict)
            return rules.Check(*tp, draft.gear, strict, en());
        }
        // ModeEdit
        if (!draft.Dirty()) return T(L"尚未修改", L"No changes");
        if (const auto* b = draft.Live(Snap()); b && !b->hasEnchantment && !p->unique) {
            auto r = draft.Request(*p, !strict);
            if ((r.setAffixes && !p->Tool()) || r.hasFacet || r.setGems || r.setStoredPotential || r.setPotentialGemSlots || r.setFusionLinks)
                return T(L"该装备没有附魔数据", L"No enchantment data");
        }
        return draft.Validate(rules, *p, strict, en());
    }
    bool CanSubmit() const { return !Blocker(); }

    void Apply() {
        if (auto error = Blocker()) { Say(error); return; }
        if (GetTickCount64() < nextSubmit) return;
        const auto* p = Selected();
        if (!p) return;

        nrfw::CustomizeGearRequest req{};
        if (actionMode == ModeTransform && !draft.New() && transformTargetGuid != 0) {
            req = draft.Request(*p, !strict, true, transformTargetGuid);
            req.clearIncompatibleRunes = clearIncompatRunes;
        } else if (actionMode == ModeSpawn && !draft.New()) {
            // Blueprint spawn from a live item: build full grant_and_forge request
            req = draft.Request(*p, !strict, false, 0);
            req.mode = "grant_and_forge";
            req.itemRef = {};
            req.expectedGuid = req.targetGuid = draft.guid;
            req.setLevel = true;
            req.setRarity = !strict ? true : (!p->unique && p->maxRarity >= 0);
            req.setPotentialGemSlots = p->potential && p->canHaveGems;
            req.setExtraGemSlots = p->unique && p->canHaveGems && !p->IsRing();
            req.setFusionLinks = (!strict ? p->potential : p->links);
            req.setStoredPotential = p->potential;
            req.setAffixes = !draft.gear.affixes.empty() || (!p->unique && (!strict || p->maxRarity >= 1));
            req.affixes = draft.gear.affixes;
            req.hasFacet = draft.gear.facet.guid != 0;
            req.facet = draft.gear.facet;
            req.setGems = !draft.gear.gems.empty();
            req.gems = draft.gear.gems;
            req.runes.clear();
            for (const auto& r : draft.gear.runes) {
                if (r.runeGuid != 0 || r.unlocked) req.runes.push_back(r);
            }
            req.setRunes = !req.runes.empty();
        } else {
            req = draft.Request(*p, !strict, false, 0);
        }

        if (!host.moonknightEngine_.RequestCustomizeGear(draft.world, req)) {
            Say(T(L"提交失败，请检查当前角色和装备", L"Request rejected. Check character and item."));
            return;
        }
        nextSubmit = GetTickCount64() + GetDoubleClickTime();
        if (actionMode == ModeTransform) {
            Say(T(L"已提交模板替换请求（重开背包刷新图标）", L"Replace template queued (reopen bag to refresh icon)."), true);
        } else if (actionMode == ModeSpawn || draft.New()) {
            Say(T(L"已提交蓝图刷装请求，等待背包回读", L"Blueprint spawn queued. Waiting for inventory."), true);
        } else {
            Say(T(L"已提交工坊修改，等待背包回读", L"Forge request queued. Waiting for inventory."), true);
        }
    }

    void ApplyTemplateGear(const nrfw::forge::Design& d, bool fromPaste) {
        const auto* p = Selected();
        if (!p) { Say(T(L"请先选中一件装备再应用模板", L"Select an item before applying template")); return; }
        bool switchedFree = false;
        if (d.freeMode && strict) {
            strict = false;
            switchedFree = true;
        }
        Gear g = draft.gear;
        if (!p->unique && (!strict || d.gear.rarity <= p->maxRarity)) {
            g.rarity = std::clamp(d.gear.rarity, 0, strict ? std::max(0, p->maxRarity) : 3);
        }
        if (p->isSimEnchantable || p->bit) {
            g.affixes = d.gear.affixes;
            if (g.affixes.size() > nrfw::kMaxItemAffixes) g.affixes.resize(nrfw::kMaxItemAffixes);
            if (p->CanSetFacet(strict)) g.facet = d.gear.facet;
        }
        if (p->canHaveGems) {
            const int maxS = rules.MaxSockets(*p, g, strict);
            const int wantS = std::clamp(std::max<int>(d.gear.sockets, int(d.gear.gems.size())), 0, maxS);
            g.SetSockets(*p, wantS, strict);
            g.gems.clear();
            for (const auto& m : d.gear.gems) {
                if (int(g.gems.size()) >= g.sockets) break;
                auto gemDef = nrfw::forge::Lookup(rules.gems, m.gemGuid);
                if (!gemDef) continue;
                auto copy = m;
                copy.level = int16_t(gemDef->NativeEnchLevel());
                if (strict || !copy.enchGuid || !nrfw::forge::Lookup(rules.affixes, copy.enchGuid)) {
                    copy.enchGuid = gemDef->affix[p->GemIndex()];
                }
                g.gems.push_back(copy);
            }
            g.links = std::min(d.gear.links, g.MaxLinks(*p, strict));
        }
        draft.gear = std::move(g);
        if (strict && rules.Check(*p, draft.gear, true, en())) {
            FixConflicts(*p);
        }
        std::wstring msg = fromPaste ? T(L"已粘贴词条与宝石方案", L"Build pasted") : T(L"已应用跨装模板", L"Template applied");
        if (switchedFree) msg += T(L"（已自动切至深度自由模式）", L" (switched to Free Mode)");
        Say(msg, true);
        Update();
    }

    void PickOption() {
        int i = Index(choices);
        if (i < 0 || i >= int(options.size())) return;
        const auto opt = options[i];
        if (page == Presets) {
            if (opt.aux < 0 || opt.aux >= int(designs.rows.size())) return;
            const auto& d = designs.rows[opt.aux];
            if (d.IsTemplate()) {
                ApplyTemplateGear(d, false);
                ChangePage(Base);
                return;
            }
            if (d.freeMode && strict) strict = false;
            if (d.guid != draft.guid || draft.stale) {
                source = Catalog;
                Select(d.guid, nullptr);
                RebuildRows();
            }
            const auto live = draft.Live(Snap());
            auto g = d.gear;
            if (strict && Selected()->unique) g.rarity = draft.original.rarity;
            for (int j = 0; j < int(g.runes.size()); ++j) {
                if (RuneLocked(j) || j >= EditableRuneSlotCount(*Selected())) g.runes[j] = draft.original.runes[j];
            }
            g.repair = !live;
            draft.gear = std::move(g);
            Say(T(L"已载入整装预设", L"Design loaded"), true);
            ChangePage(Base);
            return;
        }
        const auto* p = Selected();
        if (!p) return;
        if (opt.incompatible) {
            if (!opt.hardBlocked && strict) {
                pendingFreeId = opt.id;
                pendingFreeLabel = opt.title;
                PositionInputs();
                Redraw();
                Say(std::wstring(T(L"原版规则限制：", L"Vanilla rule: ")) + opt.badge +
                    T(L" — 点上方按钮可一键切换自由模式", L" — click Switch to Free Mode above"));
            } else {
                Say(std::wstring(T(L"引擎硬限制：", L"Engine limit: ")) + opt.badge);
            }
            return;
        }
        Gear g = draft.gear;
        if (Insert(g, *p, opt.id)) {
            draft.gear = std::move(g);
            pendingFreeId = 0;
            if (page == Gems && gemCustomEnchMode) {
                gemCustomEnchMode = false;
                Say(T(L"已替换宝石自定义词条", L"Custom gem effect applied"), true);
            } else if (page == Runes) {
                const int nSlots = std::max(1, EditableRuneSlotCount(*p));
                slot = (slot + 1) % nSlots;
            } else {
                slot = -1;
            }
            ClearQuery();
            Update();
        }
    }

    void SavePreset(bool asTemplate) {
        if (!designsReady) designsReady = designs.LoadOpt(&rules);
        if (!designsReady) { Say(T(L"无法读取预设目录", L"Cannot open presets directory")); return; }
        const auto* p = Selected();
        if (!p) return;
        if (!rules.CheckHardLimits(*p, draft.gear).empty()) {
            Say(rules.CheckHardLimits(*p, draft.gear).front().Msg(en()));
            return;
        }
        auto name = GetEditText(query);
        if (name.empty()) {
            name = asTemplate
                ? (std::wstring(T(L"词条模板 · ", L"Template · ")) + p->Name(en()))
                : (p->Name(en()) + L" Lv." + N(draft.gear.level));
        }
        nrfw::forge::Design d{};
        d.name = name;
        d.kind = asTemplate ? "template" : "design";
        d.guid = asTemplate ? 0 : draft.guid;
        d.freeMode = !strict;
        d.gear = draft.gear;
        if (!designs.Upsert(std::move(d), &rules)) {
            Say(T(L"预设保存失败", L"Could not save preset"));
            return;
        }
        ClearQuery();
        Say(asTemplate ? T(L"跨装模板已保存", L"Cross-item template saved") : T(L"整装预设已保存", L"Item design saved"), true);
        Update();
    }

    void DeletePreset() {
        const int i = Index(choices);
        if (i < 0 || i >= int(options.size())) return;
        const auto& opt = options[i];
        if (MessageBoxW(hwnd, opt.title.c_str(), T(L"删除此预设？", L"Delete this preset?"),
            MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON2) != IDYES) return;
        if (!designs.RemoveById(opt.presetId, &rules)) {
            Say(T(L"删除失败", L"Could not delete preset"));
            return;
        }
        Say(T(L"预设已删除", L"Preset deleted"), true);
        Update();
    }

    void FixConflicts(const Profile& p) {
        auto& g = draft.gear;
        auto old = g;
        if (!p.unique) {
            g.rarity = std::clamp(g.rarity, 0, std::max(0, p.maxRarity));
            g.affixes.clear();
            g.facet = {};
        } else {
            g.rarity = p.uniqueRarity;
        }
        g.gems.clear();
        const int minS = (!p.unique && p.canHaveGems && !p.IsRing() && g.rarity == 0) ? 1 : 0;
        g.SetSockets(p, std::clamp(g.sockets, minS, rules.MaxSockets(p, g, true)), true);
        for (int i = 0; i < int(g.runes.size()); ++i) {
            if (!RuneStaticFlag(i)) g.runes[i] = {uint8_t(i), 0, old.runes[i].unlocked};
        }
        auto keep = [&](Gear trial) {
            if (!rules.Check(p, trial, true, en())) g = std::move(trial);
        };
        if (!p.unique) {
            auto trial = g;
            trial.facet = old.facet;
            keep(std::move(trial));
            for (auto a : old.affixes) { trial = g; trial.affixes.push_back(a); keep(std::move(trial)); }
        }
        for (auto gem : old.gems) {
            auto trial = g;
            if (auto gd = nrfw::forge::Lookup(rules.gems, gem.gemGuid)) gem.enchGuid = gd->affix[p.GemIndex()];
            trial.gems.push_back(gem);
            keep(std::move(trial));
        }
        for (int i = 0; i < p.runeSlots; ++i) {
            auto trial = g;
            trial.runes[i] = old.runes[i];
            keep(std::move(trial));
        }
    }

    void SmartSwitchRarity(const Profile& p, int targetRarity) {
        auto& g = draft.gear;
        if (!strict) {
            // Free Mode: allow any rarity 0..3 freely, keeping affixes & gems intact (clamping only Tier 0 hard socket bounds)
            g.rarity = std::clamp(targetRarity, 0, 3);
            const int hardMaxS = rules.MaxSockets(p, g, false);
            if (g.sockets > hardMaxS) g.sockets = hardMaxS;
            if (int(g.gems.size()) > g.sockets) g.gems.resize(size_t(g.sockets));
            g.links = std::min(g.links, g.MaxLinks(p, false));
            return;
        }
        if (p.unique || targetRarity < 0 || targetRarity > p.maxRarity) return;
        Gear trial = g;
        trial.rarity = targetRarity;
        int removedAffixes = 0, removedGems = 0;
        const int prevLinks = trial.links;
        if (targetRarity == 0) {
            removedAffixes = int(trial.affixes.size());
            trial.affixes.clear();
        } else if (targetRarity == 1) {
            const size_t before = trial.affixes.size();
            trial.affixes.erase(std::remove_if(trial.affixes.begin(), trial.affixes.end(), [&](const nrfw::EditAffixSpec& a) {
                const auto def = nrfw::forge::Lookup(rules.affixes, a.guid);
                return def && def->Purple();
            }), trial.affixes.end());
            removedAffixes = int(before - trial.affixes.size());
        }
        int newSock = std::min(trial.sockets, rules.MaxSockets(p, trial, true));
        if (p.canHaveGems && !p.IsRing() && targetRarity == 0) newSock = std::max(1, newSock);
        if (int(trial.gems.size()) > newSock) {
            removedGems = int(trial.gems.size()) - newSock;
            trial.gems.resize(size_t(newSock));
        }
        trial.SetSockets(p, newSock, true);
        const bool clearedLinks = prevLinks > trial.links;
        g = std::move(trial);
        if (removedAffixes > 0 || removedGems > 0 || clearedLinks) {
            std::wstring note = std::wstring(T(L"已切换为", L"Switched to ")) + RarityName(uint8_t(targetRarity), en()) + L" (";
            bool sep = false;
            if (removedAffixes > 0) { note += T(L"清理词条×", L"removed affixes ×") + N(removedAffixes); sep = true; }
            if (removedGems > 0) { if (sep) note += L", "; note += T(L"卸下宝石×", L"removed gems ×") + N(removedGems); sep = true; }
            if (clearedLinks) { if (sep) note += L", "; note += T(L"重置融合链", L"reset links"); }
            note += L")";
            Say(note, true);
        }
    }

    template<class Fn>
    void PopupMenuSelect(int x, int y, const std::vector<std::pair<int, std::wstring>>& items, int currentId, Fn onPick) {
        HMENU menu = CreatePopupMenu();
        if (!menu) return;
        for (const auto& [id, label] : items) {
            AppendMenuW(menu, MF_STRING | (id == currentId ? MF_CHECKED : 0), UINT_PTR(id + 100), label.c_str());
        }
        POINT pos{x, y};
        ClientToScreen(hwnd, &pos);
        const int chosen = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, pos.x, pos.y, 0, hwnd, nullptr);
        DestroyMenu(menu);
        if (chosen >= 100) onPick(chosen - 100);
    }

    void Click(Action action, int arg, int arg2 = 0) {
        auto p = Selected();
        auto& g = draft.gear;
        switch (action) {
        case Refresh: host.moonknightEngine_.RequestRefreshBag(); Sync(); return;
        case SourceTab:
            source = Source(arg);
            pickingTransformTarget = false;
            ResetFilters();
            SetWindowTextW(search, L"");
            RebuildRows();
            if (!rows.empty()) SelectRow(0);
            else { draft = {}; ChangePage(Base); }
            return;
        case ClearFilters:
            ResetFilters();
            RebuildRows(); PositionInputs(); Redraw();
            return;
        case FilterCat: {
            std::vector<std::pair<int, std::wstring>> items;
            for (int i = -1; i <= 8; ++i) items.emplace_back(i + 1, Category(i));
            PopupMenuSelect(S(10), bodyTop + S(124), items, catFilter + 1, [&](int picked) {
                catFilter = picked - 1;
                subFilter = 0;
                RebuildRows(); PositionInputs(); Redraw();
            });
            return;
        }
        case FilterSub: {
            std::vector<std::pair<int, std::wstring>> items;
            if (catFilter == 0) {
                const wchar_t* zh[] = {L"全部武器", L"单手 (1H)", L"双手 (2H)", L"双持 (Dual)", L"弓箭 (Bow)", L"法杖 (Staff)", L"魔杖 (Wand)", L"手弩 (Bowgun)"};
                const wchar_t* enS[] = {L"All Weapons", L"1H", L"2H", L"Dual Wield", L"Bow", L"Staff", L"Wand", L"Bowgun"};
                for (int i = 0; i < int(std::size(zh)); ++i) items.emplace_back(i, T(zh[i], enS[i]));
            } else if (catFilter == 1 || catFilter == 2) {
                const wchar_t* zh[] = {L"全部副手/盾", L"盾牌 (Shield)", L"箭袋 (Quiver)", L"法典 (Tome)", L"烟斗 (Pipe)", L"法球 (Orb)", L"手弩 (Bowgun)", L"灯/饰品"};
                const wchar_t* enS[] = {L"All Offhand", L"Shield", L"Quiver", L"Tome", L"Pipe", L"Orb", L"Bowgun", L"Light/Trinket"};
                for (int i = 0; i < int(std::size(zh)); ++i) items.emplace_back(i, T(zh[i], enS[i]));
            } else if (catFilter >= 3 && catFilter <= 6) {
                const wchar_t* zh[] = {L"全部护甲材质", L"布甲 (Cloth)", L"皮甲 (Leather)", L"锁甲 (Mesh)", L"板甲 (Plate)"};
                const wchar_t* enS[] = {L"All Materials", L"Cloth", L"Leather", L"Mesh", L"Plate"};
                for (int i = 0; i < int(std::size(zh)); ++i) items.emplace_back(i, T(zh[i], enS[i]));
            } else {
                const wchar_t* zh[] = {L"全部子类", L"单手 (1H)", L"双手 (2H)", L"双持 (Dual)", L"远程 (Ranged)", L"法杖 (Staff)", L"魔杖 (Wand)",
                                       L"盾牌 (Shield)", L"箭袋 (Quiver)", L"法典 (Tome)", L"烟斗 (Pipe)", L"法球 (Orb)", L"手弩 (Bowgun)",
                                       L"布甲 (Cloth)", L"皮甲 (Leather)", L"锁甲 (Mesh)", L"板甲 (Plate)"};
                const wchar_t* enS[] = {L"All Subtypes", L"1H", L"2H", L"Dual Wield", L"Ranged", L"Staff", L"Wand",
                                        L"Shield", L"Quiver", L"Tome", L"Pipe", L"Orb", L"Bowgun",
                                        L"Cloth", L"Leather", L"Mesh", L"Plate"};
                for (int i = 0; i < int(std::size(zh)); ++i) items.emplace_back(i, T(zh[i], enS[i]));
            }
            PopupMenuSelect(S(78), bodyTop + S(124), items, subFilter, [&](int picked) {
                subFilter = picked;
                RebuildRows(); PositionInputs(); Redraw();
            });
            return;
        }
        case FilterRarity: {
            std::vector<std::pair<int, std::wstring>> items;
            items.emplace_back(0, T(L"全部品质", L"All Rarities"));
            for (int r = 0; r < 4; ++r) items.emplace_back(r + 1, RarityName(uint8_t(r), en()));
            PopupMenuSelect(S(145), bodyTop + S(124), items, rarityFilter + 1, [&](int picked) {
                rarityFilter = picked - 1;
                RebuildRows(); PositionInputs(); Redraw();
            });
            return;
        }
        case FilterWeaponClass: {
            std::vector<std::pair<int, std::wstring>> items;
            items.emplace_back(0, T(L"全部武器类型", L"All Weapon Classes"));
            for (const auto& [wcId, named] : rules.weaponClasses) {
                if (wcId <= 0) continue;
                items.emplace_back(wcId, named.Name(en()));
            }
            PopupMenuSelect(S(10), bodyTop + S(152), items, weaponClassFilter, [&](int picked) {
                weaponClassFilter = picked;
                RebuildRows(); PositionInputs(); Redraw();
            });
            return;
        }
        case FilterCharClass: {
            std::vector<std::pair<int, std::wstring>> items;
            items.emplace_back(0, T(L"全部角色职业", L"All Character Classes"));
            for (const auto& cls : trainer::kPlayableClasses) {
                items.emplace_back(cls.classId, en() ? cls.nameEn : cls.nameZh);
            }
            PopupMenuSelect(S(105), bodyTop + S(152), items, charClassFilter, [&](int picked) {
                charClassFilter = picked;
                RebuildRows(); PositionInputs(); Redraw();
            });
            return;
        }
        case ConfigTab: ChangePage(Page(arg)); return;
        case EditEffect: ChangePage(Affixes, arg); return;
        case EditRune: ChangePage(Runes, arg); return;
        case EditGem: ChangePage(Gems, arg); return;
        case Strict:
            strict = !strict;
            pendingFreeId = 0;
            if (strict) gemCustomEnchMode = false;
            if (page == Affixes && p && p->unique) slot = -1;
            Update();
            return;
        case SetModeStrict:
            strict = (arg != 0);
            pendingFreeId = 0;
            if (strict) gemCustomEnchMode = false;
            if (page == Affixes && p && p->unique) slot = -1;
            Update();
            return;
        case SetActionMode:
            if (arg == ModeEdit && draft.New()) return;
            if (arg == ModeTransform && draft.New()) return;
            actionMode = ActionMode(arg);
            if (actionMode != ModeTransform) pickingTransformTarget = false;
            else if (transformTargetGuid == 0) {
                pickingTransformTarget = true;
                source = Catalog;
                RebuildRows();
                Say(T(L"请在左侧图鉴点击要替换成的目标底材（非幻化，属性与重量会变化）",
                      L"Click target item in left Catalog (replaces stats & weight; not transmog)"), true);
            }
            Update();
            return;
        case PickTransformTarget:
            pickingTransformTarget = !pickingTransformTarget;
            if (pickingTransformTarget) {
                source = Catalog;
                RebuildRows();
                Say(T(L"请在左侧图鉴点击替换目标底材", L"Click a target item in the left catalog"), true);
            }
            PositionInputs();
            Redraw();
            return;
        case ToggleClearRunes:
            clearIncompatRunes = !clearIncompatRunes;
            Redraw();
            return;
        case FilterAffixType:
            affixTypeFilter = arg;
            Update();
            return;
        case FilterGemTier:
            gemTierFilter = arg;
            Update();
            return;
        case FilterGemFamily: {
            std::map<std::string, std::wstring> famLabels;
            for (const auto& [gid, gm] : rules.gems) {
                if (gm.tier == 3 || famLabels.find(gm.familyName) == famLabels.end()) {
                    famLabels[gm.familyName] = gm.Name(en());
                }
            }
            std::vector<std::string> famKeys;
            std::vector<std::pair<int, std::wstring>> items;
            items.emplace_back(0, T(L"全部 21 种宝石族", L"All 21 Gem Families"));
            int idx = 1;
            int curIdx = 0;
            for (const auto& [fk, lbl] : famLabels) {
                if (fk == gemFamilyFilter) curIdx = idx;
                famKeys.push_back(fk);
                items.emplace_back(idx++, lbl);
            }
            PopupMenuSelect(width - S(160), bodyTop + S(104), items, curIdx, [&](int picked) {
                gemFamilyFilter = (picked > 0 && picked <= int(famKeys.size())) ? famKeys[size_t(picked - 1)] : std::string{};
                Update();
            });
            return;
        }
        case FilterRuneType:
            runeTypeFilter = arg;
            Update();
            return;
        case FilterPresetKind:
            presetKindFilter = arg;
            Update();
            return;
        case ToggleShowIncompat:
            showIncompatible = !showIncompatible;
            pendingFreeId = 0;
            Update();
            return;
        case ToggleIncludeRetired:
            includeRetired = !includeRetired;
            Update();
            return;
        case AcceptFreePrompt:
            if (pendingFreeId != 0 && p) {
                strict = false;
                Gear trial = draft.gear;
                if (InsertWithMode(trial, *p, pendingFreeId, false)) {
                    draft.gear = std::move(trial);
                    Say(T(L"已切换至深度自由模式并应用选项", L"Switched to Free Mode and applied option"), true);
                }
                pendingFreeId = 0;
                Update();
            }
            return;
        case ToggleGemCustomEnch:
            if (strict) {
                strict = false;
                Say(T(L"已切换自由模式以自定义宝石词条", L"Switched to Free Mode for custom gem effect"), true);
            }
            gemCustomEnchMode = !gemCustomEnchMode;
            ClearQuery();
            Update();
            return;
        case ResetGemEnch:
            if (p && slot >= 0 && slot < int(g.gems.size())) {
                if (auto gm = nrfw::forge::Lookup(rules.gems, g.gems[slot].gemGuid)) {
                    g.gems[slot].enchGuid = gm->affix[p->GemIndex()];
                    Say(T(L"已恢复该宝石默认词条", L"Restored native gem effect"), true);
                    Update();
                }
            }
            return;
        case Pick: PickOption(); return;
        case SaveDesignBtn: SavePreset(false); return;
        case SaveTemplateBtn: SavePreset(true); return;
        case Erase: DeletePreset(); return;
        case ExportPresets: {
            if (!designsReady) designsReady = designs.LoadOpt(&rules);
            const std::string json = designs.ExportAllJson();
            if (host.CopyTextToClipboard(nrfw::detail_presets::Utf8ToWide(json))) {
                Say(T(L"已导出全部预设 JSON 至剪贴板", L"Exported all presets JSON to clipboard"), true);
            } else {
                Say(T(L"导出剪贴板失败", L"Failed to copy JSON to clipboard"));
            }
            return;
        }
        case ImportPresets: {
            const std::wstring clipW = ReadClipboardText(hwnd);
            const std::string clipUtf8 = nrfw::detail_presets::WideToUtf8(clipW);
            size_t count = 0;
            if (!clipUtf8.empty() && designs.ImportJson(clipUtf8, &rules, true, &count)) {
                designsReady = true;
                Say(std::wstring(T(L"已从剪贴板导入预设：", L"Imported presets from clipboard: ")) + N(int(count)), true);
                Update();
            } else {
                Say(T(L"剪贴板中未检测到有效的工坊预设 JSON", L"No valid Forge preset JSON in clipboard"));
            }
            return;
        }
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
        case Maximize:
            rules.MaximizeGear(*p, g);
            Say(p->Upgradeable()
                ? T(L"已一键拉满至 Open Beta 上限 Lv34 / T10 / 3★（宝石升为纯净T10）",
                    L"Maxed to Open Beta Lv34 / T10 / 3★ (Clear T10 gems)")
                : T(L"已一键拉满词条 T10 / 3★（不可升级底材保留原等级）",
                    L"Maxed rolls T10 / 3★ (non-upgradeable level preserved)"), true);
            break;
        case Normalize:
            FixConflicts(*p);
            Say(T(L"已修正为原版合法配置", L"Normalized to Vanilla-valid build"), true);
            break;
        case CopyBuild: {
            nrfw::forge::Design d{};
            d.name = p->Name(en()) + L" Copy";
            d.kind = "template";
            d.guid = 0;
            d.freeMode = !strict;
            d.gear = g;
            clipboardDesign = d;
            host.CopyTextToClipboard(nrfw::detail_presets::Utf8ToWide(d.Encode()));
            Say(T(L"已复制词条与宝石方案（同时写入剪贴板）", L"Copied build (and JSON to clipboard)"), true);
            return;
        }
        case PasteBuild: {
            const std::string clipUtf8 = nrfw::detail_presets::WideToUtf8(ReadClipboardText(hwnd));
            nrfw::forge::Design parsed{};
            if (!clipUtf8.empty()) {
                nrfw::forge::Cursor c{clipUtf8.data(), clipUtf8.data() + clipUtf8.size()};
                if (parsed.DecodeOpt(c, &rules)) {
                    ApplyTemplateGear(parsed, true);
                    return;
                }
            }
            if (clipboardDesign.has_value()) {
                ApplyTemplateGear(*clipboardDesign, true);
            } else {
                Say(T(L"剪贴板暂无可粘贴的工坊方案", L"No build to paste"));
            }
            return;
        }
        case ToggleAdvanced:
            showAdvanced = !showAdvanced;
            PositionInputs();
            Redraw();
            return;
        case Level: {
            const int hi = strict ? nrfw::kNormalMaxItemLevel : nrfw::kMaxItemLevel;
            g.level = std::clamp(g.level + arg, nrfw::kMinItemLevel, hi);
            break;
        }
        case SetLevel: {
            const int hi = strict ? nrfw::kNormalMaxItemLevel : nrfw::kMaxItemLevel;
            const int lv = std::clamp(arg, nrfw::kMinItemLevel, hi);
            g.level = lv;
            if (draft.New()) g.creationLevel = lv;
            break;
        }
        case CreationLevel: {
            const int hi = strict ? nrfw::kNormalMaxItemLevel : nrfw::kMaxItemLevel;
            g.creationLevel = std::clamp(g.creationLevel + arg, nrfw::kMinItemLevel, hi);
            break;
        }
        case RandomSeed: {
            uint64_t t = GetTickCount64() ^ (uint64_t(g.seed) * 2654435761ULL) ^ 0x9E3779B97F4A7C15ULL;
            t ^= (t >> 30); t *= 0xBF58476D1CE4E5B9ULL; t ^= (t >> 27);
            g.seed = static_cast<int32_t>(t & 0x7FFFFFFFu);
            break;
        }
        case DurabilityFull:
            g.durability = std::max(1, g.maxDurability);
            g.repair = true;
            break;
        case StackCount: g.count = std::clamp(g.count + arg, 1, 9999); break;
        case Points: g.points = std::clamp(g.points + arg, 0, nrfw::kMaxStoredPotential); break;
        case Rarity: SmartSwitchRarity(*p, arg); break;
        case Sockets: {
            g.SetSockets(*p, arg, strict);
            if (int(g.gems.size()) > g.sockets) g.gems.resize(size_t(g.sockets));
            break;
        }
        case Links: g.links = std::clamp(arg, 0, g.MaxLinks(*p, strict)); break;
        case Repair: g.repair = !g.repair; break;
        case SelectSlot:
            slot = arg;
            gemCustomEnchMode = false;
            pendingFreeId = 0;
            break;
        case Unlock:
            if (slot >= 0 && slot < EditableRuneSlotCount(*p) && !RuneLocked(slot)) {
                g.runes[slot].unlocked = !g.runes[slot].unlocked;
                if (!g.runes[slot].unlocked) g.runes[slot].runeGuid = 0;
            }
            break;
        case RuneMove: {
            const int maxR = EditableRuneSlotCount(*p);
            const int dest = slot + arg;
            if (slot >= 0 && slot < maxR && dest >= 0 && dest < maxR && !RuneLocked(slot) && !RuneLocked(dest)) {
                std::swap(g.runes[slot].runeGuid, g.runes[dest].runeGuid);
                std::swap(g.runes[slot].unlocked, g.runes[dest].unlocked);
                g.runes[slot].slot = uint8_t(slot);
                g.runes[dest].slot = uint8_t(dest);
                slot = dest;
            }
            break;
        }
        case ClearSlot:
            if (page == Runes && slot >= 0 && slot < EditableRuneSlotCount(*p) && !RuneLocked(slot)) g.runes[slot].runeGuid = 0;
            if (page == Gems && slot >= 0 && slot < int(g.gems.size())) { g.gems.erase(g.gems.begin() + slot); slot = -1; gemCustomEnchMode = false; }
            if (page == Facets) g.facet = {};
            break;
        case Remove:
        case CardRemove:
            if (arg < 0) {
                if (p->CanSetFacet(strict)) g.facet = {};
            } else if (arg >= 0 && arg < int(g.affixes.size()) && rules.Editable(*p, g.affixes[arg].guid, strict)) {
                g.affixes.erase(g.affixes.begin() + arg);
                if (slot == arg) slot = -1;
                else if (slot > arg) --slot;
            }
            break;
        case TierStep: {
            if (arg < -1 || arg >= int(g.affixes.size())) return;
            auto& a = arg < 0 ? g.facet : g.affixes[arg];
            a.level = int16_t(std::clamp<int>(a.level + arg2, nrfw::kMinAffixTier, nrfw::kMaxAffixTier));
            break;
        }
        case ExaltStar: {
            if (arg < -1 || arg >= int(g.affixes.size())) return;
            auto& a = arg < 0 ? g.facet : g.affixes[arg];
            a.exaltStacks = int16_t(a.exaltStacks == arg2 ? arg2 - 1 : std::clamp(arg2, 0, nrfw::kMaxAffixExalt));
            break;
        }
        case Roll: case Exalt: {
            if (arg < -1 || arg >= int(g.affixes.size())) return;
            auto& a = arg < 0 ? g.facet : g.affixes[arg];
            if (action == Roll) a.level = int16_t(a.level % nrfw::kMaxAffixTier + 1);
            else a.exaltStacks = int16_t((a.exaltStacks + 1) % (nrfw::kMaxAffixExalt + 1));
            break;
        }
        case GemTierStep:
        case GemTierSet: {
            if (arg < 0 || arg >= int(g.gems.size())) return;
            auto& m = g.gems[arg];
            const auto* curGem = nrfw::forge::Lookup(rules.gems, m.gemGuid);
            const int curTier = curGem ? std::clamp(curGem->tier - 1, 0, 2) : 2;
            const int targetTier = (action == GemTierSet)
                ? std::clamp(arg2, 0, 2)
                : (arg2 == 0 ? (curTier + 1) % 3 : std::clamp(curTier + arg2, 0, 2));
            const int64_t nextGuid = rules.GemTierSibling(m.gemGuid, targetTier);
            if (const auto* nextGem = nrfw::forge::Lookup(rules.gems, nextGuid)) {
                const bool hadNativeEnch = !curGem || m.enchGuid == curGem->affix[p->GemIndex()];
                m.gemGuid = nextGuid;
                m.level = int16_t(nextGem->NativeEnchLevel());
                if (hadNativeEnch) m.enchGuid = nextGem->affix[p->GemIndex()];
            }
            break;
        }
        case GemExaltStar: {
            if (arg < 0 || arg >= int(g.gems.size())) return;
            auto& m = g.gems[arg];
            m.exaltStacks = int16_t(m.exaltStacks == arg2 ? arg2 - 1 : std::clamp(arg2, 0, nrfw::kMaxAffixExalt));
            break;
        }
        case GemRemove: {
            if (arg >= 0 && arg < int(g.gems.size())) {
                g.gems.erase(g.gems.begin() + arg);
                if (slot == arg) { slot = -1; gemCustomEnchMode = false; }
                else if (slot > arg) --slot;
            }
            break;
        }
        default: return;
        }
        Update();
    }

    void Label(HDC dc, RECT r, const std::wstring& s, HFONT font, COLORREF color, UINT align = DT_LEFT) const {
        if (r.right <= r.left || r.bottom <= r.top) return;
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
            Icon(dc, row.id, Box(r.left + S(7), r.top + S(5), S(38), S(38)), row.rarity);
            Label(dc, {r.left + S(51), r.top + S(3), r.right - S(5), r.top + S(25)}, p->Name(en()),
                Fonts().bodyBold, row.rarity ? RarityColor(uint8_t(row.rarity)) : kTextPrimary);
            std::wstring sub = Type(*p);
            if (row.level) sub = L"Lv." + N(row.level) + L" · " + sub;
            if (row.worn && source == Bag) sub += T(L" · 已穿戴", L" · Worn");
            Label(dc, {r.left + S(51), r.top + S(25), r.right - S(5), r.bottom - S(3)}, sub, Fonts().small, kTextSecondary);
        } else if (dis.CtlID == Options && i < int(options.size())) {
            const auto& opt = options[i];
            int x = r.left + S(9);
            if (page == Gems && !gemCustomEnchMode) {
                Icon(dc, opt.id, Box(x, r.top + S(6), S(34), S(34)));
                x += S(40);
            } else if (page == Runes || (page == Presets && opt.id != 0)) {
                Icon(dc, opt.id, Box(x, r.top + S(6), S(34), S(34)));
                x += S(40);
            } else if (page == Presets) {
                SpriteAt(dc, Sprite::ExaltedTierCrest, x + S(3), r.top + S(9), S(28));
                x += S(38);
            } else {
                auto e = nrfw::forge::Lookup(rules.affixes, opt.id);
                const auto icon = e && e->type == 2 ? Sprite::EnchantBadgeCurse :
                    page == Facets ? Sprite::EnchantBadgeGold : Sprite::EnchantBadgeBlue;
                SpriteAt(dc, icon, x, r.top + S(13), S(20));
                x += S(26);
            }
            int rightLimit = r.right - S(6);
            if (!opt.badge.empty()) {
                const int bw = std::min(S(112), std::max(S(56), int(opt.badge.size()) * S(10) + S(14)));
                const RECT pillRc{rightLimit - bw, r.top + S(12), rightLimit, r.bottom - S(12)};
                COLORREF pBg = opt.incompatible ? (opt.hardBlocked ? RGB(68, 24, 28) : RGB(66, 46, 18)) : RGB(36, 42, 48);
                COLORREF pBd = opt.incompatible ? (opt.hardBlocked ? kTextAlert : kStatusWaiting) : kBorderGold;
                COLORREF pTx = opt.incompatible ? (opt.hardBlocked ? kTextAlert : kStatusWaiting) : kAccentGoldHover;
                DrawRoundRect(dc, pillRc, S(4), pBg, pBd, 1);
                Label(dc, pillRc, opt.badge, Fonts().smallBold, pTx, DT_CENTER);
                rightLimit = pillRc.left - S(6);
            }
            const RECT title{x, r.top + S(3), std::max<LONG>(x + S(20), rightLimit), r.top + S(25)};
            const RECT sub{x, r.top + S(24), std::max<LONG>(x + S(20), rightLimit), r.bottom - S(3)};
            const auto def = (page == Affixes || page == Facets || (page == Gems && gemCustomEnchMode))
                ? nrfw::forge::Lookup(rules.affixes, opt.id) : nullptr;
            if (opt.incompatible) {
                Label(dc, title, opt.title, Fonts().body, kTextMuted);
                Label(dc, sub, opt.sub, Fonts().small, kTextMuted);
            } else if (def) {
                forge_ink::Draw(dc, title, opt.title, Fonts().body, forge_ink::EffectColor(def), def, en());
                if (!def->detailZh.empty())
                    forge_ink::Draw(dc, sub, opt.sub, Fonts().small, forge_ink::cyan, def, en(), true);
                else
                    Label(dc, sub, opt.sub, Fonts().small, kTextSecondary);
            } else {
                Label(dc, title, opt.title, Fonts().body, chosen ? kAccentGoldHover : kTextPrimary);
                if (page == Gems) forge_ink::Draw(dc, sub, opt.sub, Fonts().small, forge_ink::cyan, nullptr, en(), true);
                else Label(dc, sub, opt.sub, Fonts().small, kTextSecondary);
            }
        }
    }

    void Button(HDC dc, RECT r, const std::wstring& text, Action a, int arg = 0,
                bool selected = false, bool enabled = true, bool primary = false, int arg2 = 0) {
        const bool hot = enabled && PtInRect(&r, mouse);
        if (enabled) targets.push_back({r, a, arg, arg2});
        if (primary) DrawBurnishedBrassButton(dc, r, S(5), hot, false, !enabled);
        else DrawRoundRect(dc, r, S(4), selected ? kAccentGoldDim : hot ? kBtnHover : kBtnBg,
                selected ? kBorderGold : hot ? kBorderHover : kBorderSubtle);
        const HFONT btnFont = primary ? Fonts().bodyBold
            : (H(r) < S(25) || (en() && W(r) <= S(58))) ? Fonts().smallBold
            : (selected ? Fonts().bodyBold : Fonts().body);
        Label(dc, r, text, btnFont,
              !enabled ? kTextMuted : primary ? kTextDark : hot || selected ? kAccentGoldHover : kTextPrimary, DT_CENTER);
    }
    void MiniChip(HDC dc, RECT r, const std::wstring& text, Action a, int arg, int arg2,
                  COLORREF textCol, bool active = false, bool enabled = true) {
        const bool hot = enabled && PtInRect(&r, mouse);
        if (enabled) targets.push_back({r, a, arg, arg2});
        const COLORREF bg = active ? RGB(58, 44, 20) : hot ? RGB(48, 44, 38) : RGB(22, 24, 28);
        const COLORREF bd = active ? kBorderGold : hot ? kBorderHover : RGB(62, 68, 74);
        DrawRoundRect(dc, r, S(3), bg, bd, 1);
        Label(dc, r, text, Fonts().smallBold, !enabled ? kTextMuted : hot ? kAccentGoldHover : textCol, DT_CENTER);
    }
    void Well(HDC dc, RECT rect, HWND edit) {
        DrawInputWell(dc, rect, S(5), GetFocus() == edit);
    }
    RECT Segment(int x, int y, int end, int h, int i, int count) const {
        if (count <= 0) return {x, y, end, y + h};
        int step = end - x + S(3);
        return {x + i * step / count, y, x + (i + 1) * step / count - S(3), y + h};
    }

    void PaintHeaderStrip(HDC dc) {
        const RECT bar{0, 0, width, hdrH};
        host.DrawPainterlySurface(dc, bar, S(7), kBgCard, true, 18);
        const int y0 = S(4), y1 = hdrH - S(4);
        int x = S(10);
        SpriteAt(dc, Sprite::ExaltedTierCrest, x, S(5), S(21));
        x += S(28);
        const int titleW = en() ? S(116) : S(106);
        Label(dc, {x, y0, x + titleW, y1}, T(L"装备工坊 2.0", L"Gear Forge 2.0"), Fonts().section, kTextSection);
        x += titleW + S(8);

        // Segmented toggle: 原版规则 | 深度自由 (inactive half uses Action::Strict for 1-click toggle)
        const int segW = en() ? S(168) : S(156);
        const RECT segBox{x, y0, x + segW, y1};
        DrawRoundRect(dc, segBox, S(5), RGB(16, 15, 14), strict ? kBorderSubtle : kStatusWaiting, 1);
        const int half = segW / 2;
        const RECT rVan{x + 2, y0 + 2, x + half - 1, y1 - 2};
        const RECT rFree{x + half + 1, y0 + 2, x + segW - 2, y1 - 2};
        Button(dc, rVan, T(L"原版规则", L"Vanilla"), strict ? SetModeStrict : Strict, strict ? 1 : 0, strict);
        {
            const bool hot = PtInRect(&rFree, mouse);
            targets.push_back({rFree, strict ? Strict : SetModeStrict, 0, 0});
            DrawRoundRect(dc, rFree, S(4), !strict ? RGB(88, 42, 22) : hot ? kBtnHover : kBtnBg,
                          !strict ? kStatusWaiting : hot ? kBorderHover : kBorderSubtle, 1);
            Label(dc, rFree, T(L"深度自由", L"Free Mode"), Fonts().smallBold,
                  !strict ? RGB(255, 214, 130) : hot ? kAccentGoldHover : kTextSecondary, DT_CENTER);
        }
        x += segW + S(12);

        // Live Hero Active Modifiers Meter: X / 81 (#24)
        const int mods = Snap().heroActiveModifierCount;
        const int modCap = std::max(1, Snap().heroModifierCapacity);
        COLORREF modCol = mods >= modCap ? kTextAlert : mods >= 78 ? kTextAlert : mods >= 68 ? kStatusWaiting : kStatusConnected;
        COLORREF modBg = mods >= modCap ? RGB(76, 22, 24) : mods >= 78 ? RGB(64, 24, 24) : mods >= 68 ? RGB(62, 46, 16) : RGB(22, 40, 30);
        const int modW = en() ? S(110) : S(124);
        const RECT modRc{x, y0, x + modW, y1};
        DrawRoundRect(dc, modRc, S(5), modBg, modCol, mods >= modCap ? 2 : 1);
        Label(dc, modRc, (en() ? L"Mods " : L"全身效果 ") + N(mods) + L" / " + N(modCap), Fonts().smallBold, modCol, DT_CENTER);
        hoverText.emplace_back(modRc,
            std::wstring(T(L"角色全身活跃效果预算 (#24)\nBuild 37081 引擎硬上限 81 条（超过后第 82 条起静默失效）。\n当前来源：",
                           L"Hero Active Modifier Budget (#24)\nBuild 37081 hard cap: 81 modifiers (82nd+ dropped).\nSource: "))
            + (Snap().heroActiveModifierCountLive ? T(L"实时内存读取", L"Live ModifierComponent") : T(L"穿戴装备估算", L"Equipped estimate")));
        x += modW + S(6);

        // Live Hero Passive Runes Meter: Y / 16 (#23)
        const int pr = Snap().heroPassiveRuneModCount;
        const int prCap = std::max(1, Snap().heroPassiveRuneCapacity);
        COLORREF prCol = pr >= prCap ? kTextAlert : pr >= 14 ? kStatusWaiting : kTextSecondary;
        COLORREF prBg = pr >= prCap ? RGB(76, 22, 24) : pr >= 14 ? RGB(62, 46, 16) : RGB(24, 26, 30);
        const int prW = en() ? S(116) : S(118);
        const RECT prRc{x, y0, x + prW, y1};
        DrawRoundRect(dc, prRc, S(5), prBg, pr >= 14 ? prCol : kBorderSubtle, 1);
        Label(dc, prRc, (en() ? L"Passives " : L"被动符文 ") + N(pr) + L" / " + N(prCap), Fonts().smallBold, prCol, DT_CENTER);
        hoverText.emplace_back(prRc,
            T(L"全身被动修饰符文硬上限 16 枚 (#23)\n统计范围：工具栏(8) + 右手武器(8) + 左手武器(8) 去重。\n超过 16 枚会触发游戏引擎崩溃，修改器已做拦截保护。",
              L"Hero Passive-Modifier Rune Cap: 16 (#23)\nDistinct passive runes across Utility(8)+RH(8)+LH(8).\nExceeding 16 crashes the game; guarded by Tier 0."));

        // Right-aligned Quick Utility Actions: Copy | Paste | Max All
        const bool hasSel = Selected() != nullptr;
        const int wMax = en() ? S(86) : S(94);
        const int wPaste = en() ? S(58) : S(54);
        const int wCopy = en() ? S(56) : S(54);
        int rx = width - S(10);
        if (rx - (wMax + wPaste + wCopy + S(12)) > prRc.right + S(8)) {
            Button(dc, {rx - wMax, y0, rx, y1}, T(L"⚡ 一键拉满", L"⚡ Max All"), Maximize, 0, false, hasSel);
            rx -= wMax + S(5);
            Button(dc, {rx - wPaste, y0, rx, y1}, T(L"粘贴", L"Paste"), PasteBuild, 0, false, hasSel);
            rx -= wPaste + S(4);
            Button(dc, {rx - wCopy, y0, rx, y1}, T(L"复制", L"Copy"), CopyBuild, 0, false, hasSel);
        }

        // Contextual Amber Warning Bar (e.g. nonPurple + sockets > 4 NPC White-downgrade trap, #23, #24)
        if (warnH > 0 && !activeWarnings.empty()) {
            const RECT wRc{0, hdrH + S(4), width, hdrH + S(4) + warnH};
            const bool urgent = std::any_of(activeWarnings.begin(), activeWarnings.end(), [](const auto& w) {
                return w.code == "hero_mod_cap_reached" || w.code == "passive_rune_cap_high";
            });
            DrawRoundRect(dc, wRc, S(5), urgent ? RGB(72, 24, 24) : RGB(62, 44, 15),
                          urgent ? kTextAlert : kStatusWaiting, 1);
            std::wstring firstMsg = L"⚠  " + activeWarnings.front().Msg(en());
            if (activeWarnings.size() > 1) {
                firstMsg += L"  (+" + N(int(activeWarnings.size() - 1)) + T(L" 条提示，悬停查看)", L" more, hover)");
            }
            Label(dc, {wRc.left + S(10), wRc.top, wRc.right - S(10), wRc.bottom}, firstMsg, Fonts().smallBold,
                  urgent ? RGB(255, 165, 165) : RGB(255, 218, 132));
            std::wstring allTips;
            for (size_t i = 0; i < activeWarnings.size(); ++i) {
                if (i > 0) allTips += L"\n";
                allTips += L"• " + activeWarnings[i].Msg(en());
            }
            hoverText.emplace_back(wRc, std::move(allTips));
        }
    }

    void PaintSources(HDC dc) {
        const int pad = S(10), last = left - pad;
        host.DrawPainterlySurface(dc, {0, bodyTop, left, height}, S(8), kBgCard);
        SpriteAt(dc, Sprite::NavTabInventory, pad, bodyTop + S(7), S(20));
        Label(dc, {S(36), bodyTop + S(3), last - S(58), bodyTop + S(31)},
              pickingTransformTarget ? T(L"选替换目标", L"Pick Target") : T(L"选择装备", L"Equipment"),
              Fonts().bodyBold, pickingTransformTarget ? kAccentGoldHover : kTextSection);
        Button(dc, {last - S(56), bodyTop + S(5), last, bodyTop + S(29)}, T(L"刷新", L"Refresh"), Refresh);
        const wchar_t* sources[] = {T(L"穿戴", L"Worn"), T(L"背包", L"Bag"), T(L"图鉴", L"Catalog")};
        for (int i = 0; i < 3; ++i)
            Button(dc, Segment(pad, bodyTop + S(35), last, S(26), i, 3), sources[i], SourceTab, i, source == i);
        Well(dc, nameBox, search);

        // Discovery Filter Row 1: Category | Sub-Category | Rarity
        const int f1Y = bodyTop + S(99), fH = S(23);
        Button(dc, Segment(pad, f1Y, last, fH, 0, 3), Category(catFilter) + L" ▾", FilterCat, 0, catFilter >= 0);
        Button(dc, Segment(pad, f1Y, last, fH, 1, 3), SubFilterLabel() + L" ▾", FilterSub, 0, subFilter != 0);
        const std::wstring rarLbl = rarityFilter < 0 ? T(L"品质", L"Rarity") : RarityName(uint8_t(rarityFilter), en());
        Button(dc, Segment(pad, f1Y, last, fH, 2, 3), rarLbl + L" ▾", FilterRarity, 0, rarityFilter >= 0);

        // Discovery Filter Row 2: WeaponClass (#35) | CharacterClass (#35) | Clear
        const int f2Y = bodyTop + S(126);
        const bool anyF = HasActiveFilters();
        const int clearW = anyF ? S(24) : 0;
        const int f2End = last - (anyF ? clearW + S(3) : 0);
        const std::wstring wcLbl = weaponClassFilter > 0 ? rules.WeaponClassName(weaponClassFilter, en()) : T(L"武器类", L"WepCls");
        const std::wstring ccLbl = charClassFilter > 0
            ? (en() ? trainer::GetClassNameEn(charClassFilter) : trainer::GetClassNameZh(charClassFilter))
            : T(L"职业", L"Class");
        Button(dc, Segment(pad, f2Y, f2End, fH, 0, 2), wcLbl + L" ▾", FilterWeaponClass, 0, weaponClassFilter > 0);
        Button(dc, Segment(pad, f2Y, f2End, fH, 1, 2), ccLbl + L" ▾", FilterCharClass, 0, charClassFilter > 0);
        if (anyF) Button(dc, {last - clearW, f2Y, last, f2Y + fH}, L"✕", ClearFilters);

        if (rows.empty()) {
            Label(dc, {pad, bodyTop + S(180), last, bodyTop + S(225)}, T(L"未找到匹配装备", L"No matching gear"), Fonts().body, kTextSecondary, DT_CENTER);
            if (anyF) Button(dc, {pad, bodyTop + S(232), last, bodyTop + S(262)}, T(L"清除筛选条件", L"Clear filters"), ClearFilters);
            else Button(dc, {pad, bodyTop + S(232), last, bodyTop + S(262)}, T(L"浏览锻造图鉴", L"Browse catalog"), SourceTab, Catalog);
        }
        Label(dc, {pad, height - S(25), last - S(90), height - S(3)},
              N(int(rows.size())) + T(L" 件装备", rows.size() == 1 ? L" item" : L" items"), Fonts().small, kTextSecondary);
        Label(dc, {last - S(94), height - S(25), last, height - S(3)}, L"Ctrl+F · Ctrl+K", Fonts().small, kTextMutedLift, DT_RIGHT);
    }

    void PaintBase(HDC dc, const Profile& p) {
        const int x = right + S(12), end = width - S(12);
        const auto& g = draft.gear;
        const int y0 = bodyTop + S(42);
        auto heading = [&](int y, const std::wstring& s, const std::wstring& note = {}) {
            RECT line{x, y, end, y + S(22)};
            Label(dc, line, s, Fonts().bodyBold, kTextSection);
            Label(dc, line, note, Fonts().small, kTextSecondary, DT_RIGHT);
        };
        auto number = [&](RECT r, HWND h, Action a, int delta, const std::wstring& caption) {
            Label(dc, {x, r.top, r.left - S(38), r.bottom}, caption, Fonts().bodyBold, kTextSection);
            Well(dc, r, h);
            Button(dc, {r.left - S(34), r.top, r.left - S(4), r.bottom}, L"−", a, -delta);
            Button(dc, {r.right + S(4), r.top, end, r.bottom}, L"+", a, delta);
        };

        const int maxLv = strict ? nrfw::kNormalMaxItemLevel : nrfw::kMaxItemLevel;
        if (p.Upgradeable()) {
            const std::wstring lvCap = std::wstring(T(L"装备等级 (1–", L"Gear Lv (1–")) + N(maxLv) + L")";
            number(levelBox, level, Level, 1, lvCap);
            // Open Beta quick tier chips (T3 Lv11 / T5 Lv19 / T6 Lv34, + Lv40 in Free Mode)
            const int qY = y0 + S(32), qH = S(23);
            const int tiers[4] = {11, 19, 34, 40};
            const wchar_t* qZh[4] = {L"T3 · Lv11", L"T5 · Lv19", L"T6 · Lv34", L"极限 Lv40"};
            const wchar_t* qEn[4] = {L"T3 Lv11", L"T5 Lv19", L"T6 Lv34", L"Max Lv40"};
            const int nChips = strict ? 3 : 4;
            for (int i = 0; i < nChips; ++i) {
                Button(dc, Segment(x, qY, end, qH, i, nChips), T(qZh[i], qEn[i]), SetLevel, tiers[i], g.level == tiers[i]);
            }
        } else {
            number(levelBox, level, Level, 1, T(L"底材等级 (不强化)", L"Base Lv (fixed)"));
            Label(dc, {x, y0 + S(31), end, y0 + S(54)},
                  T(L"戒指/工具/副手原版无铁匠强化，一键拉满将保留原等级",
                    L"Rings/Tools/Offhands aren't upgraded; Max All preserves level"),
                  Fonts().small, kTextMuted);
        }

        // Rarity row (Smart Switch in Vanilla, Full 0..3 in Free Mode)
        heading(y0 + S(63), T(L"稀有度", L"Rarity"),
                !strict ? T(L"自由模式 · 全品质解锁", L"Free · all rarities")
                : (p.unique ? T(L"传奇固有品质", L"Unique innate") : T(L"降级自动整理", L"Auto-normalizes")));
        for (int i = 0; i < 4; ++i) {
            const bool canClick = !strict || (!p.unique && i <= p.maxRarity);
            Button(dc, Segment(x, y0 + S(87), end, S(28), i, 4), RarityName(uint8_t(i), en()), Rarity, i, g.rarity == i, canClick);
        }

        // Gem Sockets row (0..4)
        const int maxSock = rules.MaxSockets(p, g, strict);
        const std::wstring sockNote = !p.canHaveGems ? T(L"引擎不可镶嵌", L"Engine no-op")
            : (!strict ? T(L"自由模式 · 最多 ", L"Free · max ") + N(maxSock) + T(L" 孔", L" sock")
            : (p.IsRing() ? T(L"原版戒指 0 孔", L"Vanilla ring: 0")
            : (!p.unique && g.rarity ? T(L"常规词条+孔<=4", L"Shared w/ affixes") : T(L"最多 4 孔", L"Up to 4"))));
        heading(y0 + S(123), T(L"宝石孔位", L"Gem Sockets"), sockNote);
        for (int i = 0; i < 5; ++i) {
            const bool minOk = !strict || i > 0 || (g.rarity > 0 && !p.unique) || p.IsRing() || p.unique;
            const bool enabled = p.canHaveGems && i <= maxSock && minOk;
            Button(dc, Segment(x, y0 + S(147), end, S(28), i, 5), N(i), Sockets, i, i == g.sockets, enabled);
        }

        // Fusion Links row (0..2)
        const int maxLinks = g.MaxLinks(p, strict);
        Label(dc, {x, y0 + S(183), end - S(148), y0 + S(211)}, T(L"融合链接", L"Fusion Links"), Fonts().bodyBold, kTextSection);
        for (int i = 0; i <= 2; ++i) {
            const bool enabled = p.canHaveGems && (!p.unique) && i <= maxLinks;
            Button(dc, Segment(end - S(142), y0 + S(184), end, S(26), i, 3), N(i), Links, i, i == g.links, enabled);
        }
        if (p.unique && p.canHaveGems && !p.IsRing()) {
            Label(dc, {x + S(74), y0 + S(183), end - S(148), y0 + S(211)},
                  T(L"(传奇≥2孔自动)", L"(Auto ≥2 sock)"), Fonts().small, kTextMuted);
        }

        // Stored Potential
        if (p.potential) number(pointBox, points, Points, 10, T(L"存储潜能", L"Stored Potential"));
        else heading(y0 + S(228), T(L"存储潜能", L"Stored Potential"), T(L"不适用", L"N/A"));

        // Repair & Fix Conflicts row
        auto live = draft.Live(Snap());
        const bool hasDur = live ? live->hasDurability : p.durability > 0;
        Button(dc, Segment(x, y0 + S(262), end, S(27), 0, 2),
               (g.repair ? L"✓ " : L"") + std::wstring(T(L"应用时修满耐久", L"Repair on apply")), Repair, 0, g.repair, hasDur);
        Button(dc, Segment(x, y0 + S(262), end, S(27), 1, 2), T(L"修正原版冲突", L"Fix Vanilla"), Normalize);

        // Collapsible Advanced Base Params Strip
        const int advHdrY = y0 + S(293);
        const int bodyBot = height - FooterHeight() - S(6);
        if (advHdrY + S(22) <= bodyBot) {
            Button(dc, {x, advHdrY, end, advHdrY + S(22)},
                   (showAdvanced ? L"▾ " : L"▸ ") + std::wstring(T(L"高级底材参数 (生成等级 / 种子 / 耐久 / 数量)", L"Advanced Base (CreationLv / Seed / Dur / Qty)")),
                   ToggleAdvanced, 0, showAdvanced);
            if (showAdvanced && advHdrY + S(82) <= bodyBot) {
                const int halfW = (end - x - S(8)) / 2;
                Label(dc, {x, cLevelBox.top, cLevelBox.left - S(26), cLevelBox.bottom}, T(L"生成Lv", L"CrLv"), Fonts().small, kTextSecondary);
                Button(dc, {cLevelBox.left - S(24), cLevelBox.top, cLevelBox.left - S(2), cLevelBox.bottom}, L"−", CreationLevel, -1);
                Well(dc, cLevelBox, cLevelEdit);
                Button(dc, {cLevelBox.right + S(2), cLevelBox.top, x + halfW, cLevelBox.bottom}, L"+", CreationLevel, 1);

                Label(dc, {x + halfW + S(8), seedBox.top, seedBox.left - S(2), seedBox.bottom}, T(L"种子", L"Seed"), Fonts().small, kTextSecondary);
                Well(dc, seedBox, seedEdit);
                Button(dc, {seedBox.right + S(3), seedBox.top, end, seedBox.bottom}, T(L"随机", L"Roll"), RandomSeed);

                Label(dc, {x, durBox.top, durBox.left - S(2), durBox.bottom}, T(L"耐久", L"Dur"), Fonts().small, kTextSecondary);
                if (!g.repair) Well(dc, durBox, durEdit);
                else Label(dc, durBox, T(L"自动修满", L"Auto-full"), Fonts().small, kStatusConnected);
                Button(dc, {durBox.right + S(3), durBox.top, x + halfW, durBox.bottom}, T(L"满", L"Max"), DurabilityFull);

                Label(dc, {x + halfW + S(8), countBox.top, countBox.left - S(26), countBox.bottom}, T(L"数量", L"Qty"), Fonts().small, kTextSecondary);
                Button(dc, {countBox.left - S(24), countBox.top, countBox.left - S(2), countBox.bottom}, L"−", StackCount, -1);
                Well(dc, countBox, countEdit);
                Button(dc, {countBox.right + S(2), countBox.top, end, countBox.bottom}, L"+", StackCount, 1);
            }
        }
    }

    void PaintFooter(HDC dc, int x, int end) {
        const auto error = Blocker();
        const bool isLive = !draft.New();
        const int fTop = height - FooterHeight();
        host.DrawPainterlyDivider(dc, {x, fTop, end, fTop + S(4)}, 150);

        // Optional Transform Target Strip when in Replace Template mode (#29, #23)
        int modeRowY = height - S(88);
        if (actionMode == ModeTransform && isLive) {
            const int tY = fTop + S(7);
            const auto* tp = transformTargetGuid ? rules.Item(transformTargetGuid) : nullptr;
            const std::wstring tgtText = tp
                ? (std::wstring(T(L"目标底材: ", L"Target: ")) + tp->Name(en()))
                : T(L"点击选择替换目标底材…", L"Pick target template…");
            const int clrW = en() ? S(92) : S(84);
            Button(dc, {x, tY, end - clrW - S(4), tY + S(24)}, tgtText, PickTransformTarget, 0, pickingTransformTarget);
            Button(dc, {end - clrW, tY, end, tY + S(24)},
                   (clearIncompatRunes ? L"✓ " : L"") + std::wstring(T(L"清旧符文", L"Clr Runes")),
                   ToggleClearRunes, 0, clearIncompatRunes);
            hoverText.emplace_back(Box(x, tY, end - x, S(24)),
                T(L"替换物品模板（非幻化，底材基础属性与重量会同步变化）\n已装备武器禁止原地替换，请先卸下装备 (#23/#29)。",
                  L"Replace Item Template (NOT transmog — base stats & weight change).\nUnequip weapons before replacing (#23/#29)."));
        }

        // 3-Mode Unified Action Selector: Edit | Spawn | Replace Template
        Button(dc, Segment(x, modeRowY, end, S(24), 0, 3), T(L"编辑选中", L"Edit"), SetActionMode, ModeEdit, actionMode == ModeEdit, isLive);
        Button(dc, Segment(x, modeRowY, end, S(24), 1, 3), T(L"蓝图刷装", L"Spawn"), SetActionMode, ModeSpawn, actionMode == ModeSpawn, Selected() != nullptr);
        Button(dc, Segment(x, modeRowY, end, S(24), 2, 3), T(L"替换模板", L"Replace Tpl"), SetActionMode, ModeTransform, actionMode == ModeTransform, isLive);

        // Status / Blocker line
        const RECT stRc{x, height - S(60), end, height - S(42)};
        const std::wstring statusStr = error ? std::wstring(error)
            : (actionMode == ModeTransform ? T(L"非幻化 · 替换后基础属性与重量会变化", L"Not transmog · stats & weight change")
            : (actionMode == ModeSpawn || draft.New()) ? T(L"新锻造 · 直接生成至背包", L"Blueprint spawn → bag")
            : T(L"原地编辑 · 准备应用", L"Ready to apply changes"));
        if (error) hoverText.emplace_back(stRc, error);
        Label(dc, stRc, statusStr, Fonts().smallBold,
              error ? (draft.stale ? kTextAlert : kTextSecondary)
              : (actionMode == ModeTransform ? kStatusWaiting : kAccentGoldHover));

        // Reset + Primary Gold CTA
        const int btnW = en() ? S(132) : S(124);
        const int resetW = S(62);
        const int bx = end - btnW - S(6) - resetW;
        Button(dc, {bx, height - S(40), bx + resetW, height - S(8)}, T(L"重置", L"Reset"), Reset, 0, false, Selected() != nullptr);
        const wchar_t* cta = actionMode == ModeTransform ? T(L"替换物品模板", L"Replace Template")
            : (actionMode == ModeSpawn || draft.New()) ? T(L"锻造新装备", L"Forge New Gear")
            : T(L"应用修改", L"Apply Changes");
        Button(dc, {end - btnW, height - S(40), end, height - S(8)}, cta, Submit, 0, false, !error, true);
    }

    void PaintOptions(HDC dc) {
        const int x = right + S(12), end = width - S(12);
        host.DrawPainterlySurface(dc, {right, bodyTop, width, height}, S(8), kBgCard);
        const wchar_t* tabs[] = {T(L"基础", L"Base"), T(L"词条", L"Affix"), T(L"切面", L"Facet"),
            T(L"宝石", L"Gems"), T(L"符文", L"Runes"), T(L"预设", L"Saved")};
        auto p = Selected();
        for (int i = 0; i < 6; ++i) {
            bool enabled = i == Presets || (p && (i == Base ||
                (i == Gems && (p->canHaveGems || !strict)) ||
                (i == Runes && p->runeSlots > 0) ||
                (i == Affixes && (p->isSimEnchantable || p->bit || !draft.gear.affixes.empty())) ||
                (i == Facets && p->CanSetFacet(strict))));
            Button(dc, Segment(x, bodyTop + S(7), end, S(27), i, 6), tabs[i], ConfigTab, i, page == i, enabled);
        }
        if (page == Base) {
            if (p) PaintBase(dc, *p);
            PaintFooter(dc, x, end);
            return;
        }
        Well(dc, queryBox, query);
        const auto& g = draft.gear;
        const bool selected = Index(choices) >= 0;
        std::wstring empty = T(L"没有匹配的选项", L"No matching options");

        if (page == Presets) {
            // Kind Filter Row: All | Designs | Templates
            const int r1Y = bodyTop + S(75);
            Button(dc, Segment(x, r1Y, end, S(24), 0, 3), T(L"全部", L"All"), FilterPresetKind, 0, presetKindFilter == 0);
            Button(dc, Segment(x, r1Y, end, S(24), 1, 3), T(L"整装预设", L"Designs"), FilterPresetKind, 1, presetKindFilter == 1);
            Button(dc, Segment(x, r1Y, end, S(24), 2, 3), T(L"跨装模板", L"Templates"), FilterPresetKind, 2, presetKindFilter == 2);
            // Save Row
            const int r2Y = bodyTop + S(104);
            Button(dc, Segment(x, r2Y, end, S(26), 0, 2), T(L"存为整装预设", L"Save Design"), SaveDesignBtn, 0, false, designsReady && p);
            Button(dc, Segment(x, r2Y, end, S(26), 1, 2), T(L"存为跨装模板", L"Save Template"), SaveTemplateBtn, 0, false, designsReady && p);
            empty = designsReady ? T(L"尚未保存预设或模板", L"No saved designs/templates") : T(L"无法读取预设文件", L"Cannot load presets");
            const int actY = height - FooterHeight() - S(31);
            Button(dc, Segment(x, actY, end, S(26), 0, 4), T(L"载入", L"Load"), Pick, 0, false, selected);
            Button(dc, Segment(x, actY, end, S(26), 1, 4), T(L"删除", L"Delete"), Erase, 0, false, selected);
            Button(dc, Segment(x, actY, end, S(26), 2, 4), T(L"导出JSON", L"Export"), ExportPresets, 0, false, designsReady);
            Button(dc, Segment(x, actY, end, S(26), 3, 4), T(L"导入JSON", L"Import"), ImportPresets, 0, false, true);
        } else if (p) {
            const int filterY = bodyTop + S(75), fH = S(23);
            if (page == Affixes) {
                const int incW = en() ? S(64) : S(70);
                const int retW = !strict ? (en() ? S(50) : S(46)) : 0;
                const int fEnd = end - incW - (retW ? retW + S(3) : 0) - S(4);
                const int types[] = {-1, 0, 2, 10, 6, 4, 5};
                const wchar_t* zh[] = {L"全", L"正", L"咒", L"紫", L"特", L"传", L"宝"};
                const wchar_t* enS[] = {L"All", L"+", L"-", L"Plg", L"Trt", L"Unq", L"Gem"};
                for (int i = 0; i < 7; ++i) {
                    const bool enabled = !strict || showIncompatible || i <= 4;
                    Button(dc, Segment(x, filterY, fEnd, fH, i, 7), T(zh[i], enS[i]), FilterAffixType, types[i], affixTypeFilter == types[i], enabled);
                }
                if (retW > 0) Button(dc, {fEnd + S(4), filterY, fEnd + S(4) + retW, filterY + fH}, T(L"退役", L"Ret"), ToggleIncludeRetired, 0, includeRetired);
                Button(dc, {end - incW, filterY, end, filterY + fH}, T(L"不兼容", L"Locked"), ToggleShowIncompat, 0, showIncompatible);
            } else if (page == Facets) {
                Label(dc, {x, filterY, end - S(100), filterY + fH}, T(L"选择装备切面", L"Select Facet"), Fonts().small, kTextSecondary);
                Button(dc, {end - S(94), filterY, end, filterY + fH}, T(L"显示不兼容", L"Show Locked"), ToggleShowIncompat, 0, showIncompatible);
            } else if (page == Gems) {
                if (gemCustomEnchMode) {
                    Label(dc, {x, filterY, end - S(156), filterY + fH}, T(L"自由模式：自选宝石词条", L"Free: Custom Gem Effect"), Fonts().smallBold, kAccentGoldHover);
                    Button(dc, {end - S(152), filterY, end - S(78), filterY + fH}, T(L"恢复默认", L"Default"), ResetGemEnch);
                    Button(dc, {end - S(74), filterY, end, filterY + fH}, T(L"返回宝石", L"Back"), ToggleGemCustomEnch);
                } else {
                    const int incW = en() ? S(58) : S(58);
                    const int famW = en() ? S(64) : S(64);
                    const int fEnd = end - incW - famW - S(6);
                    Button(dc, Segment(x, filterY, fEnd, fH, 0, 4), T(L"全部", L"All"), FilterGemTier, 0, gemTierFilter == 0);
                    Button(dc, Segment(x, filterY, fEnd, fH, 1, 4), T(L"碎T0", L"Chp"), FilterGemTier, 1, gemTierFilter == 1);
                    Button(dc, Segment(x, filterY, fEnd, fH, 2, 4), T(L"斑T5", L"Mtl"), FilterGemTier, 2, gemTierFilter == 2);
                    Button(dc, Segment(x, filterY, fEnd, fH, 3, 4), T(L"纯T10", L"Clr"), FilterGemTier, 3, gemTierFilter == 3);
                    std::wstring famLbl = T(L"21族▾", L"Fam▾");
                    if (!gemFamilyFilter.empty()) {
                        famLbl = nrfw::detail_presets::Utf8ToWide(gemFamilyFilter);
                        if (famLbl.size() > 5) famLbl.resize(5);
                        famLbl += L"▾";
                    }
                    Button(dc, {fEnd + S(3), filterY, fEnd + S(3) + famW, filterY + fH},
                           famLbl, FilterGemFamily, 0, !gemFamilyFilter.empty());
                    Button(dc, {end - incW, filterY, end, filterY + fH}, T(L"不兼容", L"Lock"), ToggleShowIncompat, 0, showIncompatible);
                }
            } else if (page == Runes) {
                const int incW = en() ? S(56) : S(58);
                const int fEnd = end - incW - S(4);
                const wchar_t* zh[] = {L"全", L"兼容", L"主动", L"被动", L"功能", L"塞"};
                const wchar_t* enS[] = {L"All", L"Fit", L"Act", L"Pas", L"Utl", L"Crm"};
                for (int i = 0; i < 6; ++i)
                    Button(dc, Segment(x, filterY, fEnd, fH, i, 6), T(zh[i], enS[i]), FilterRuneType, i, runeTypeFilter == i);
                Button(dc, {end - incW, filterY, end, filterY + fH}, T(L"不兼容", L"Lock"), ToggleShowIncompat, 0, showIncompatible);
            }

            // Slot Strip (for Affixes / Gems / Runes)
            const bool aff = page == Affixes, rune = page == Runes, gem = page == Gems;
            if (aff || rune || gem) {
                const int slotY = bodyTop + S(103), slotH = S(24);
                const int count = aff ? int(g.affixes.size()) : rune ? EditableRuneSlotCount(*p) : int(g.gems.size());
                const bool canAdd = (aff && count < rules.AffixCapacity(*p, g, strict)) ||
                                    (gem && count < rules.MaxSockets(*p, g, strict));
                const int n = count + int(canAdd);
                for (int i = 0; i < n; ++i) {
                    const int pos = (canAdd && i == count) ? -1 : i;
                    std::wstring lbl = pos < 0 ? L"+" : N(i + 1);
                    if (rune && !p->twoHanded && i >= 4) lbl += L"*";
                    Button(dc, Segment(x, slotY, end, slotH, i, std::max(1, n)), lbl, SelectSlot, pos, slot == pos, true);
                }
            }

            // Selected Slot Action Header
            const int hdrY = page == Facets ? bodyTop + S(104) : bodyTop + S(132);
            const int hdrRowH = S(26);
            if (aff && slot >= 0 && slot < int(g.affixes.size())) {
                const auto& a = g.affixes[slot];
                int cx = end;
                if (rules.Editable(*p, a.guid, strict)) {
                    MiniChip(dc, {cx - S(26), hdrY, cx, hdrY + hdrRowH}, L"×", Remove, slot, 0, kTextAlert);
                    cx -= S(29);
                }
                MiniChip(dc, {cx - S(26), hdrY, cx, hdrY + hdrRowH}, L"+" + N(a.exaltStacks), Exalt, slot, 0,
                         a.exaltStacks > 0 ? forge_ink::gold : kTextSecondary, a.exaltStacks > 0);
                cx -= S(28);
                for (int st = 3; st >= 1; --st) {
                    MiniChip(dc, {cx - S(16), hdrY, cx, hdrY + hdrRowH}, L"★", ExaltStar, slot, st,
                             a.exaltStacks >= st ? forge_ink::gold : kTextMuted, a.exaltStacks >= st);
                    cx -= S(18);
                }
                cx -= S(2);
                MiniChip(dc, {cx - S(18), hdrY, cx, hdrY + hdrRowH}, L"+", TierStep, slot, 1, kTextPrimary);
                cx -= S(20);
                MiniChip(dc, {cx - S(28), hdrY, cx, hdrY + hdrRowH}, L"T" + N(a.level), Roll, slot, 0, forge_ink::green);
                cx -= S(30);
                MiniChip(dc, {cx - S(18), hdrY, cx, hdrY + hdrRowH}, L"−", TierStep, slot, -1, kTextPrimary);
                cx -= S(22);
                const auto txt = rules.Format(*p, a, en());
                Label(dc, {x, hdrY, std::max<LONG>(x + S(20), cx), hdrY + hdrRowH}, txt, Fonts().small, kTextSection);
                hoverText.emplace_back(RECT{x, hdrY, std::max<LONG>(x + S(20), cx), hdrY + hdrRowH}, txt);
            } else if (page == Facets) {
                if (g.facet.guid != 0) {
                    int cx = end;
                    MiniChip(dc, {cx - S(26), hdrY, cx, hdrY + hdrRowH}, L"×", ClearSlot, 0, 0, kTextAlert);
                    cx -= S(29);
                    MiniChip(dc, {cx - S(26), hdrY, cx, hdrY + hdrRowH}, L"+" + N(g.facet.exaltStacks), Exalt, -1, 0,
                             g.facet.exaltStacks > 0 ? forge_ink::gold : kTextSecondary, g.facet.exaltStacks > 0);
                    cx -= S(28);
                    for (int st = 3; st >= 1; --st) {
                        MiniChip(dc, {cx - S(16), hdrY, cx, hdrY + hdrRowH}, L"★", ExaltStar, -1, st,
                                 g.facet.exaltStacks >= st ? forge_ink::gold : kTextMuted, g.facet.exaltStacks >= st);
                        cx -= S(18);
                    }
                    cx -= S(2);
                    MiniChip(dc, {cx - S(18), hdrY, cx, hdrY + hdrRowH}, L"+", TierStep, -1, 1, kTextPrimary);
                    cx -= S(20);
                    MiniChip(dc, {cx - S(28), hdrY, cx, hdrY + hdrRowH}, L"T" + N(g.facet.level), Roll, -1, 0, forge_ink::green);
                    cx -= S(30);
                    MiniChip(dc, {cx - S(18), hdrY, cx, hdrY + hdrRowH}, L"−", TierStep, -1, -1, kTextPrimary);
                    cx -= S(22);
                    const auto txt = rules.Format(*p, g.facet, en());
                    Label(dc, {x, hdrY, std::max<LONG>(x + S(20), cx), hdrY + hdrRowH}, txt, Fonts().small, kTextSection);
                } else {
                    Label(dc, {x, hdrY, end, hdrY + hdrRowH}, T(L"未设置切面 · 从下方选取", L"No facet · pick below"), Fonts().small, kTextSecondary);
                }
            } else if (gem && slot >= 0 && slot < int(g.gems.size())) {
                const auto& m = g.gems[slot];
                auto gm = nrfw::forge::Lookup(rules.gems, m.gemGuid);
                int cx = end;
                MiniChip(dc, {cx - S(24), hdrY, cx, hdrY + hdrRowH}, L"×", GemRemove, slot, 0, kTextAlert);
                cx -= S(27);
                if (!gemCustomEnchMode) {
                    const int ceW = en() ? S(44) : S(48);
                    MiniChip(dc, {cx - ceW, hdrY, cx, hdrY + hdrRowH}, T(L"改词条", L"Fx"), ToggleGemCustomEnch, 0, 0, kAccentGoldHover, !strict);
                    cx -= ceW + S(4);
                }
                for (int st = 3; st >= 1; --st) {
                    MiniChip(dc, {cx - S(16), hdrY, cx, hdrY + hdrRowH}, L"★", GemExaltStar, slot, st,
                             m.exaltStacks >= st ? forge_ink::gold : kTextMuted, m.exaltStacks >= st);
                    cx -= S(18);
                }
                cx -= S(3);
                const int curGemTier = gm ? std::clamp(gm->tier - 1, 0, 2) : 2;
                const wchar_t* tierLblZh[3] = {L"碎T0", L"斑T5", L"纯T10"};
                const wchar_t* tierLblEn[3] = {L"Chp", L"Mtl", L"Clr"};
                for (int tIdx = 2; tIdx >= 0; --tIdx) {
                    const int tw = en() ? S(28) : S(34);
                    MiniChip(dc, {cx - tw, hdrY, cx, hdrY + hdrRowH}, T(tierLblZh[tIdx], tierLblEn[tIdx]),
                             GemTierSet, slot, tIdx, curGemTier == tIdx ? forge_ink::cyan : kTextSecondary, curGemTier == tIdx);
                    cx -= tw + S(2);
                }
                cx -= S(2);
                Label(dc, {x, hdrY, std::max<LONG>(x + S(20), cx), hdrY + hdrRowH},
                      gm ? gm->Name(en()) : T(L"宝石", L"Gem"), Fonts().smallBold, forge_ink::cyan);
            } else if (rune && slot >= 0 && slot < EditableRuneSlotCount(*p)) {
                const auto& rs = g.runes[slot];
                const auto* rn = rs.runeGuid ? nrfw::forge::Lookup(rules.runes, rs.runeGuid) : nullptr;
                int cx = end;
                if (RuneLocked(slot)) {
                    const int fw = en() ? S(104) : S(92);
                    Button(dc, {cx - fw, hdrY, cx, hdrY + hdrRowH}, T(L"⚡自由覆盖", L"⚡Free Edit"), SetModeStrict, 0);
                    cx -= fw + S(6);
                    Label(dc, {x, hdrY, std::max<LONG>(x + S(20), cx), hdrY + hdrRowH},
                          (rn ? rn->Name(en()) : T(L"固有槽位", L"Static slot")) + T(L" (锁定)", L" (Locked)"),
                          Fonts().small, kStatusWaiting);
                    empty = T(L"原版规则下固有符文锁定，点右上方切换自由模式可覆盖", L"Static rune locked in Vanilla. Switch to Free Mode above to overwrite.");
                } else {
                    if (rn) {
                        MiniChip(dc, {cx - S(34), hdrY, cx, hdrY + hdrRowH}, T(L"清空", L"Clr"), ClearSlot, 0, 0, kTextAlert);
                        cx -= S(37);
                    }
                    MiniChip(dc, {cx - S(20), hdrY, cx, hdrY + hdrRowH}, L"→", RuneMove, 1, 0, kTextPrimary, false, slot + 1 < EditableRuneSlotCount(*p));
                    cx -= S(22);
                    MiniChip(dc, {cx - S(20), hdrY, cx, hdrY + hdrRowH}, L"←", RuneMove, -1, 0, kTextPrimary, false, slot > 0);
                    cx -= S(24);
                    const int unW = en() ? S(58) : S(52);
                    Button(dc, {cx - unW, hdrY, cx, hdrY + hdrRowH},
                           rs.unlocked ? T(L"已解锁", L"Open") : T(L"未解锁", L"Lock"), Unlock, 0, rs.unlocked);
                    cx -= unW + S(6);
                    std::wstring rLbl = rn ? rn->Name(en()) : T(L"空槽位", L"Empty slot");
                    if (rn && !rn->Fits(*p)) rLbl += T(L" ⚠跨类", L" ⚠Cross");
                    if (!p->twoHanded && slot >= 4) rLbl += T(L" [1H隐藏]", L" [1H HUD]");
                    Label(dc, {x, hdrY, std::max<LONG>(x + S(20), cx), hdrY + hdrRowH}, rLbl,
                          Fonts().smallBold, (rn && !rn->Fits(*p)) ? kStatusWaiting : kTextSection);
                }
            } else {
                std::wstring summary = (slot < 0 ? T(L"新增 · ", L"Add · ") : T(L"替换 · ", L"Replace · ")) +
                    N(int(options.size())) + T(L" 项可选", L" options");
                if (gem && !p->canHaveGems) summary = T(L"引擎限制：该物品不支持宝石镶嵌", L"Engine limit: no gem sockets");
                Label(dc, {x, hdrY, end, hdrY + hdrRowH}, summary, Fonts().small, kTextSecondary);
            }

            // 1-Click "Switch to Free Mode" prompt strip when user clicked a Tier 1 soft-blocked option
            if (pendingFreeId != 0) {
                const int pY = (page == Facets ? bodyTop + S(136) : bodyTop + S(162));
                const RECT pRc{x, pY, end, pY + S(26)};
                DrawRoundRect(dc, pRc, S(4), RGB(66, 46, 16), kStatusWaiting, 1);
                const int bW = en() ? S(132) : S(124);
                Label(dc, {x + S(8), pY, end - bW - S(6), pY + S(26)},
                      T(L"原版规则限制此项：", L"Vanilla blocks: ") + pendingFreeLabel, Fonts().small, RGB(255, 224, 146));
                Button(dc, {end - bW, pY + S(2), end - S(2), pY + S(24)}, T(L"⚡ 切换自由模式", L"⚡ Switch Free"), AcceptFreePrompt, 0, false, true, true);
            }

            const int actY = height - FooterHeight() - S(31);
            Button(dc, {x, actY, end, actY + S(26)}, T(L"选用此项", L"Use selection"), Pick, 0, false, selected);
        }

        if (options.empty()) Label(dc, {x, bodyTop + S(205), end, bodyTop + S(260)}, empty, Fonts().body, kTextSecondary, DT_CENTER);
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
        if (p.cat == "ring") return T(L"指环", L"Ring");
        if (p.Tool()) return {}; // In-game Gathering Tools omit redundant subtitle line
        std::wstring prefix;
        if (p.hand == "2H") prefix = T(L"双手用", L"Two-Handed");
        else if (p.hand == "1H") prefix = T(L"单手用", L"One-Handed");
        else if (p.hand == "DualWield") prefix = T(L"双持", L"Dual Wield");
        else if (p.hand == "Ranged") prefix = T(L"远程", L"Ranged");
        else if (p.hand == "Shield") prefix = T(L"盾牌", L"Shield");
        else if (p.hand == "Offhand") prefix = T(L"副手", L"Off-Hand");
        std::wstring cls = p.weaponClass > 0 ? rules.WeaponClassName(p.weaponClass, en()) : std::wstring{};
        if (cls.empty()) return prefix.empty() ? Category(p.CategoryIndex()) : prefix;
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
        Label(dc, Box(x + ic + S(7), y + S(16), w - ic - S(9), S(23)), value, CardStatFont(), forge_ink::white);
    }

    // Draws row-aligned inline [−] [T#] [+] [★][★][★] [×] controls in the docked rail right beside the 1:1 tooltip card.
    void DrawDockedRowControls(HDC dc, int railLeft, int y, int h, int tierVal, int exaltVal,
                               bool isGem, int idx, bool canRemove) {
        const int ch = std::min(h - S(2), S(21));
        const int cy = y + (h - ch) / 2;
        int cx = railLeft;
        const int pmW = S(13), tW = S(23), sw = S(12), rw = S(14);
        MiniChip(dc, {cx, cy, cx + pmW, cy + ch}, L"−", isGem ? GemTierStep : TierStep, idx, -1, kTextPrimary);
        cx += pmW + S(1);
        MiniChip(dc, {cx, cy, cx + tW, cy + ch}, L"T" + N(tierVal), isGem ? GemTierStep : TierStep, idx, 0,
                 isGem ? forge_ink::cyan : forge_ink::green);
        cx += tW + S(1);
        MiniChip(dc, {cx, cy, cx + pmW, cy + ch}, L"+", isGem ? GemTierStep : TierStep, idx, 1, kTextPrimary);
        cx += pmW + S(2);
        for (int st = 1; st <= 3; ++st) {
            MiniChip(dc, {cx, cy, cx + sw, cy + ch}, L"★", isGem ? GemExaltStar : ExaltStar, idx, st,
                     exaltVal >= st ? forge_ink::gold : RGB(88, 92, 96), exaltVal >= st);
            cx += sw + S(1);
        }
        if (canRemove) {
            cx += S(1);
            MiniChip(dc, {cx, cy, cx + rw, cy + ch}, L"×", isGem ? GemRemove : CardRemove, idx, 0, kTextAlert);
        }
    }

    static void DrawExaltMarker(HDC dc, int cx, int cy, int r) {
        DrawDiamond(dc, cx, cy, r, RGB(255, 224, 96));
        DrawDiamond(dc, cx, cy, std::max(1, r - 2), RGB(22, 26, 30));
        DrawDiamond(dc, cx, cy, std::max(1, r - 4), RGB(255, 215, 114));
    }

    void PaintCard(HDC dc) {
        EnsureCardFonts();
        const auto* p = Selected();
        const auto& g = draft.gear;
        const int areaL = mid, areaR = right - S(8), areaW = areaR - areaL;
        cardRect = {};
        if (!p) {
            const RECT emptyRc{areaL, bodyTop, areaR, height};
            host.DrawPainterlySurface(dc, emptyRc, S(8), kBgCard, false);
            const int cx = (areaL + areaR) / 2, cy = (bodyTop + height) / 2;
            const int x = areaL + S(16), w = std::max(S(60), areaW - S(32));
            SpriteAt(dc, Sprite::ExaltedTierCrest, cx - S(34), cy - S(90), S(68));
            Label(dc, Box(x, cy - S(13), w, S(30)), T(L"选择一件装备开始定制", L"Choose a piece of equipment"), CardTitleFont(), kTextPrimary, DT_CENTER);
            Label(dc, Box(x, cy + S(20), w, S(26)), T(L"可从图鉴蓝图刷装，或原地精修穿戴/背包装备", L"Edit worn/bag gear or spawn from catalog."), CardBodyFont(), kTextSecondary, DT_CENTER);
            Button(dc, Box(cx - S(78), cy + S(64), S(156), S(34)), T(L"浏览图鉴", L"Browse catalog"), SourceTab, Catalog);
            return;
        }

        // Pass 1: Determine crisp card width + tightly shrink-wrapped content height (ZERO giant empty void!).
        const int topPad = S(8), botMargin = S(6);
        const int railW = S(108);
        const int railGap = S(4);
        const bool showRail = areaW >= S(360);
        const int cardMaxW = showRail ? std::max(S(240), areaW - railW - railGap) : areaW;
        const int availH = std::max(S(240), height - bodyTop - topPad - botMargin);
        const int cardW = std::min(cardMaxW, std::max(S(300), availH * 56 / 100));
        const int padX = std::max(S(14), cardW * 50 / 1000);
        const int w = cardW - padX * 2;
        const int half = w / 2;

        const int classBarH = p->charClass > 0 ? S(24) : 0;
        const auto subtitle = CardSubtitle(*p);
        const bool showDiamond = p->ShowLevelDiamond();
        const bool showSub = !subtitle.empty();
        const int headerTopPad = S(12);
        const int headerH = showDiamond ? S(48) : (showSub ? S(48) : S(32));

        // Core stats height
        int statsH = 0;
        bool weightInStats = false;
        if (p->material) {
            statsH += S(41);
            if (p->weight > 0) { statsH += S(44); weightInStats = true; }
        } else if (p->damage || p->damageBase || p->poise) {
            statsH += S(42) + S(44);
        }
        if (p->sets.size() == 2) statsH += S(43);
        else if (!p->sets.empty()) statsH += S(25);
        const int statsDividerH = statsH > 0 ? S(8) : S(4);

        // Runes height
        std::vector<int> usedRunes;
        for (int i = 0; i < int(g.runes.size()); ++i) {
            if (g.runes[i].runeGuid != 0) usedRunes.push_back(i);
        }
        const int runeRowsCount = (int(usedRunes.size()) + 1) / 2;
        int runeRowH = runeRowsCount >= 4 ? S(26) : S(29);
        int runesH = usedRunes.empty() ? 0 : (runeRowsCount * runeRowH + S(8));

        // Gems height
        const bool showGems = p->canHaveGems && (g.sockets > 0 || !g.gems.empty());
        int gemRowH = S(26);
        int gemsH = 0;
        if (showGems) {
            const int gRows = g.gems.empty() ? 1 : int(g.gems.size());
            gemsH = S(8) + S(20) + gRows * gemRowH + g.links * S(22) + S(6);
        }

        // Enchantments height
        const bool showEnchBand = g.rarity > 0 || !g.affixes.empty() || g.facet.guid != 0;
        const int lines = int(g.affixes.size()) + int(g.facet.guid != 0);
        int details = 0;
        for (const auto& a : g.affixes)
            if (auto e = nrfw::forge::Lookup(rules.affixes, a.guid); e && !e->detailZh.empty()) ++details;
        int enchRowH = S(28);
        int detailH = S(32);
        bool expandDetails = (lines > 0 && details > 0);
        const int enchHdrH = S(28);
        const int enchBotPad = S(10);
        auto calcEnchH = [&]() -> int {
            if (!showEnchBand) return 0;
            const int inner = lines > 0 ? (lines * enchRowH + (expandDetails ? details * detailH : 0)) : S(24);
            return enchHdrH + inner + enchBotPad;
        };

        // Footer sections: Flavor + Required Level (Build 37081 gated) + Durability/Weight row
        const std::wstring& flavor = p->Desc(en());
        int flavorTextH = 0;
        if (!flavor.empty()) {
            RECT calc{0, 0, w, 0};
            auto oldF = SelectObject(dc, CardBodyFont());
            DrawTextW(dc, flavor.c_str(), -1, &calc, DT_CALCRECT | DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
            TEXTMETRICW tm{};
            GetTextMetricsW(dc, &tm);
            SelectObject(dc, oldF);
            flavorTextH = std::min<int>(calc.bottom, tm.tmHeight * 3 + S(4));
        }
        int flavorSecH = flavorTextH > 0 ? (S(16) + flavorTextH) : 0;

        const int reqLv = rules.RequiredLevel(*p, g);
        const bool showReq = (reqLv > 0);
        const int reqSecH = showReq ? S(30) : 0;

        auto condition = draft.Condition(Snap());
        if (draft.New() && p->durability) condition = N(g.durability) + L"/" + N(std::max(1, g.maxDurability));
        const bool showFooterWeight = p->ShowWeight() && !weightInStats;
        const bool showDurWt = !condition.empty() || showFooterWeight;
        const int durWtSecH = showDurWt ? S(30) : 0;

        auto totalMeasured = [&]() -> int {
            return classBarH + headerTopPad + headerH + statsH + statsDividerH + runesH + gemsH +
                   calcEnchH() + flavorSecH + reqSecH + durWtSecH + S(10);
        };

        // Compress gracefully ONLY when a fully loaded weapon exceeds viewport height
        if (totalMeasured() > availH) {
            enchRowH = S(24);
            detailH = S(28);
            gemRowH = S(23);
            if (!usedRunes.empty()) { runeRowH = S(24); runesH = runeRowsCount * runeRowH + S(6); }
            if (showGems) {
                const int gRows = g.gems.empty() ? 1 : int(g.gems.size());
                gemsH = S(6) + S(18) + gRows * gemRowH + g.links * S(20) + S(4);
            }
        }
        if (totalMeasured() > availH && flavorSecH > 0 && totalMeasured() - flavorSecH <= availH) {
            // Keep flavor up to 2 lines first before hiding
            flavorTextH = std::min(flavorTextH, S(34));
            flavorSecH = S(12) + flavorTextH;
        }
        if (totalMeasured() > availH) {
            enchRowH = S(21);
            detailH = S(26);
        }
        if (totalMeasured() > availH && expandDetails) {
            expandDetails = false;
        }

        // Tight shrink-wrap: NEVER stretch short items (Rings/Tools) into a giant dead void!
        const int cardH = std::min(availH, std::max(S(180), totalMeasured()));
        const int totalGroupW = cardW + (showRail ? railGap + railW : 0);
        const int cardL = areaL + std::max(0, (areaW - totalGroupW) / 2);
        const int cardR = cardL + cardW;
        const int railL = cardR + railGap;
        const int cardT = bodyTop + topPad + (availH - cardH) / 2;
        const int cardB = cardT + cardH;
        cardRect = {cardL, cardT, cardR, cardB};

        const RECT bodyRc{cardL, cardT + classBarH, cardR, cardB};
        if (classBarH > 0) {
            FillSolidRect(dc, {cardL, cardT, cardR, cardT + classBarH}, RGB(11, 15, 18));
        }

        const Sprite bg[] = {Sprite::TooltipPanelWhite, Sprite::TooltipPanelMagical,
                             Sprite::TooltipPanelPlagued, Sprite::TooltipPanelUnique};
        const COLORREF frameColors[] = {RGB(88, 92, 96), RGB(62, 108, 132), RGB(110, 68, 124), RGB(148, 118, 62)};
        const COLORREF bandTints[] = {RGB(48, 52, 56), RGB(24, 74, 104), RGB(76, 36, 86), RGB(98, 72, 30)};
        const COLORREF bandEdges[] = {RGB(96, 102, 106), RGB(66, 124, 150), RGB(122, 64, 114), RGB(150, 114, 54)};
        const int rarity = std::clamp(g.rarity, 0, 3);
        host.moonknightAssets_.DrawSpriteStretchRounded(dc, nrfw::GetUiSpriteAssetIndex(bg[rarity]),
            bodyRc, S(2), 255, true);

        HBRUSH frameBrush = CreateSolidBrush(frameColors[rarity]);
        if (frameBrush) { FrameRect(dc, &bodyRc, frameBrush); DeleteObject(frameBrush); }

        if (classBarH > 0) {
            Hairline(dc, cardL, cardR, bodyRc.top, RGB(96, 114, 120), 210);
            const int clsIdx = nrfw::FindClassIconAssetIndex(p->charClass);
            const int iconSz = S(28);
            const int iconRight = cardR - S(4);
            const int textRight = clsIdx >= 0 ? iconRight - iconSz - S(4) : cardR - S(10);
            const wchar_t* clsName = en() ? trainer::GetClassNameEn(p->charClass) : trainer::GetClassNameZh(p->charClass);
            Label(dc, {cardL + S(10), cardT, textRight, bodyRc.top}, clsName, Fonts().small, RGB(222, 226, 228), DT_RIGHT);
            if (clsIdx >= 0) {
                const int iconTop = std::max(bodyTop, cardT - S(4));
                host.moonknightAssets_.DrawSprite(dc, uint32_t(clsIdx), Box(iconRight - iconSz, iconTop, iconSz, iconSz), 255, true);
            }
        }

        const int x = cardL + padX, last = cardR - padX;
        int y = bodyRc.top + headerTopPad;

        // Header: Title + optional Subtitle + Build-37081-gated Top-Right Level Diamond
        int titleRight = last;
        if (showDiamond) {
            const int diamR = S(19);
            const int cx = last - diamR, cy = y + diamR;
            DrawDiamond(dc, cx, cy, diamR, RGB(154, 158, 160));
            DrawDiamond(dc, cx, cy, diamR - S(2), RGB(14, 20, 23));
            Label(dc, Box(cx - diamR, cy - diamR, diamR * 2, diamR * 2), N(g.level), CardStatFont(), forge_ink::white, DT_CENTER);
            targets.push_back({Box(cx - diamR, cy - diamR, diamR * 2, diamR * 2), ConfigTab, Base});
            titleRight = cx - diamR - S(8);
        }
        Label(dc, {x, y, titleRight, y + S(26)}, p->Name(en()), CardTitleFont(), forge_ink::white);
        if (showSub) {
            Label(dc, {x, y + S(26), titleRight, y + S(44)}, subtitle, Fonts().body, RGB(165, 178, 184));
        }
        hoverText.emplace_back(Box(x, y, titleRight - x, headerH), p->Name(en()) + (showSub ? (L"\n" + subtitle) : L""));
        y += headerH;

        // Core stats block
        if (p->material) {
            CardStat(dc, x, y, half, Sprite::StatArmor, T(L"护甲", L"Armor"), N(p->Armor(g.level)));
            CardStat(dc, x + half, y, half, Sprite::StatPoiseDefense, T(L"韧性防御", L"Poise Defense"), N(int(std::lround(p->poise))));
            y += S(41);
            if (p->weight > 0) {
                Hairline(dc, x, last, y, RGB(60, 76, 82), 160);
                y += S(3);
                CardStat(dc, x, y, half, Sprite::StatWeight, T(L"重量", L"Weight"), nrfw::forge::Decimal(p->weight, true));
                y += S(41);
            }
        } else if (p->damage || p->damageBase || p->poise) {
            CardStat(dc, x, y, half, Sprite::StatDamage, T(L"攻击伤害", L"Attack Damage"), N(rules.WeaponDamage(*p, g.level)));
            CardStat(dc, x + half, y, half, Sprite::StatPoiseDamage, T(L"韧性伤害", L"Poise Damage"), N(int(std::lround(p->poise))));
            y += S(42);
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
            forge_ink::Draw(dc, Box(x, y, w, S(25)), rules.PieceBonuses(*p, en()), Fonts().body, forge_ink::label, nullptr, en());
            y += S(25);
        }
        if (statsH > 0) {
            Hairline(dc, x, last, y + S(2), RGB(70, 88, 96), 170);
        }
        y += statsDividerH;

        const int footerTotalH = flavorSecH + reqSecH + durWtSecH;
        const int contentBottom = bodyRc.bottom - S(8) - footerTotalH;

        // 1) Runes 2-column grid
        if (!usedRunes.empty()) {
            const int runeIconSz = runeRowH >= S(28) ? S(24) : S(20);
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
                const bool crossCls = !rune->Fits(*p);
                std::wstring rName = rune->Name(en());
                if (crossCls) rName = L"⚠ " + rName;
                Label(dc, {rx + runeIconSz + S(6), ry, rx + half - S(4), ry + runeRowH},
                      rName, Fonts().body, crossCls ? kStatusWaiting : forge_ink::white);
                const RECT hitRc = Box(rx, ry, half - S(2), runeRowH);
                targets.push_back({hitRc, EditRune, slotIdx});
                std::wstring rTip = rune->Name(en()) + T(L"\n槽位 ", L"\nSlot ") + N(slotIdx + 1);
                if (rune->hasEquippedModifier) rTip += T(L" · 被动修饰符文(计入16上限)", L" · Passive mod rune (16 cap)");
                if (crossCls) rTip += T(L"\n⚠ 跨武器职业符文：可能动作异常 (#23)", L"\n⚠ Cross-WeaponClass rune: animation risk (#23)");
                hoverText.emplace_back(hitRc, std::move(rTip));
            }
            y += runeRowsCount * runeRowH + S(6);
        }

        // 2) Gems section with docked inline controls & visual Fusion Link brackets
        if (showGems) {
            Hairline(dc, x, last, y, RGB(70, 88, 96), 160);
            y += S(5);
            const int gemTop = y;
            const int gRows = g.gems.empty() ? 1 : int(g.gems.size());
            const int gemEstH = S(20) + gRows * gemRowH + g.links * S(22);
            const int wmSz = std::min(w * 46 / 100, std::max(S(36), gemEstH + S(10)));
            host.DrawUiSprite(dc, Sprite::GemBgNotComplete, Box(last - wmSz, gemTop - S(2), wmSz, wmSz), 48, true);

            const RECT gemHdr = Box(x, y, w, S(19));
            forge_ink::Draw(dc, gemHdr, T(L"宝石 ", L"Gems ") + N(int(g.gems.size())) + L"/" + N(g.sockets)
                            + (g.links > 0 ? T(L"  ·  融合链 ×", L"  ·  Links ×") + N(g.links) : L""),
                            Fonts().body, forge_ink::label, nullptr, en());
            targets.push_back({gemHdr, ConfigTab, Gems});
            y += S(20);
            if (g.gems.empty() && g.sockets > 0) {
                const RECT emptyRow = Box(x, y, w, gemRowH);
                SpriteAt(dc, Sprite::GemSocket02, x, y + (gemRowH - S(16)) / 2, S(16));
                Label(dc, {x + S(22), y, last, y + gemRowH}, T(L"空孔 · 点击镶嵌宝石", L"Empty · click to socket"), CardBodyFont(), RGB(165, 175, 180));
                targets.push_back({emptyRow, ConfigTab, Gems});
                y += gemRowH;
            } else {
                int linkStartY[2]{-1, -1};
                for (int j = 0; j < int(g.gems.size()) && y + gemRowH <= contentBottom; ++j) {
                    const auto& m = g.gems[j];
                    auto gem = nrfw::forge::Lookup(rules.gems, m.gemGuid);
                    if (!gem) continue;
                    const bool active = page == Gems && slot == j;
                    if (active) BlendRect(dc, {cardL + 4, y, cardR - 4, y + gemRowH}, RGB(151, 253, 255), 24);
                    if ((j == 0 && g.links >= 1) || (j == 2 && g.links >= 2)) linkStartY[j / 2] = y + gemRowH / 2;
                    if ((j == 1 && g.links >= 1 && linkStartY[0] >= 0) || (j == 3 && g.links >= 2 && linkStartY[1] >= 0)) {
                        const int ly0 = linkStartY[j / 2], ly1 = y + gemRowH / 2;
                        const int lx = x - S(5);
                        FillSolidRect(dc, {lx, ly0, lx + S(2), ly1}, forge_ink::cyan);
                        FillSolidRect(dc, {lx, ly0, lx + S(4), ly0 + S(2)}, forge_ink::cyan);
                        FillSolidRect(dc, {lx, ly1 - S(1), lx + S(4), ly1 + S(1)}, forge_ink::cyan);
                    }
                    if (showRail) {
                        Hairline(dc, cardR, railL, y + gemRowH / 2, RGB(64, 96, 108), 160);
                        DrawDockedRowControls(dc, railL, y, gemRowH, m.level, m.exaltStacks, true, j, true);
                    }
                    const auto effect = rules.Format(*p, {m.enchGuid, m.exaltStacks, m.level}, en());
                    const auto line = gem->Name(en()) + L" · " + effect;
                    Icon(dc, m.gemGuid, Box(x, y + (gemRowH - S(18)) / 2, S(18), S(18)));
                    int textX = x + S(22);
                    if (m.exaltStacks > 0) {
                        DrawExaltMarker(dc, textX + S(5), y + gemRowH / 2, S(5));
                        textX += S(13);
                    }
                    const RECT textRc{textX, y, last, y + gemRowH};
                    forge_ink::Draw(dc, textRc, line, CardBodyFont(), forge_ink::cyan, nullptr, en());
                    targets.push_back({textRc, EditGem, j});
                    hoverText.emplace_back(textRc, line + L" (T" + N(m.level) + (m.exaltStacks > 0 ? L" ★" + N(m.exaltStacks) : L"") + L")");
                    y += gemRowH;
                }
            }
            for (int i = 0; i < g.links && y + S(21) <= contentBottom; ++i) {
                auto bonus = rules.Fusion(g, i, en());
                if (bonus.empty()) continue;
                const RECT fRc = Box(x, y, w, S(21));
                forge_ink::Draw(dc, fRc, T(L"⛓ 融合 · ", L"⛓ Fusion · ") + bonus, CardBodyFont(), forge_ink::cyan, nullptr, en());
                hoverText.emplace_back(fRc, T(L"融合预览（精确 FP 均值）：基于两颗配对宝石原生品质等级计算，不受单颗宝石 Tier 调整影响。",
                                              L"Fusion preview (exact FP mean): computed from paired gems' native DropLevel tier, independent of per-gem Tier edits."));
                y += S(22);
            }
            y += S(4);
        }

        // 3) Enchantments band (Build 37081 exact header: plain "附魔" on Unique, "附魔 3/3" on Blue Tool!)
        if (showEnchBand && y + enchHdrH <= contentBottom) {
            const int bandTop = y;
            const int bandH = std::min(contentBottom - bandTop, calcEnchH());
            const int bandBot = bandTop + bandH;

            BlendRect(dc, {cardL + 1, bandTop, cardR - 1, bandBot}, bandTints[rarity], rarity == 0 ? 75 : 135);
            Hairline(dc, cardL + 1, cardR - 1, bandTop, bandEdges[rarity], 220);
            Hairline(dc, cardL + 1, cardR - 1, bandBot - 1, bandEdges[rarity], 160);

            const int tipCap = rules.TooltipAffixCap(*p, g, strict);
            const std::wstring enchTitle = tipCap > 0
                ? (std::wstring(T(L"附魔 ", L"Enchantments ")) + N(int(g.affixes.size())) + L"/" + N(std::max(int(g.affixes.size()), tipCap)))
                : std::wstring(T(L"附魔", L"Enchantments"));
            const RECT hdrRc = Box(x, bandTop + S(4), w, S(22));
            Label(dc, hdrRc, enchTitle, CardBoldFont(), forge_ink::white, DT_CENTER);
            if (p->isSimEnchantable || p->bit) targets.push_back({hdrRc, ConfigTab, Affixes});
            y = bandTop + enchHdrH;

            auto drawEditableEffect = [&](int index, const nrfw::EditAffixSpec& a, bool showDetail) {
                const bool facet = (index == -1);
                const bool active = facet ? (page == Facets) : (page == Affixes && slot == index);
                const auto def = nrfw::forge::Lookup(rules.affixes, a.guid);
                const auto color = forge_ink::EffectColor(def);
                const std::wstring detail = def ? def->Detail(en()) : L"";
                const int rh = enchRowH + (showDetail ? detailH : 0);
                if (y + enchRowH > bandBot) return;
                if (active) BlendRect(dc, {cardL + 4, y, cardR - 4, y + rh}, RGB(255, 255, 255), 24);
                const bool canRem = facet ? p->CanSetFacet(strict) : rules.Editable(*p, a.guid, strict);
                if (showRail) {
                    Hairline(dc, cardR, railL, y + enchRowH / 2, bandEdges[rarity], 160);
                    DrawDockedRowControls(dc, railL, y, enchRowH, a.level, a.exaltStacks, false, index, canRem);
                }
                const int cyMid = y + enchRowH / 2;
                DrawDiamond(dc, x + S(5), cyMid, S(3), color);
                DrawDiamond(dc, x + S(5), cyMid, S(1), forge_ink::white);
                int textX = x + S(15);
                if (a.exaltStacks > 0) {
                    DrawExaltMarker(dc, textX + S(5), cyMid, S(5));
                    textX += S(14);
                }
                const RECT nameRc{textX, y, last, y + enchRowH};
                const auto text = rules.Format(*p, a, en());
                forge_ink::Draw(dc, nameRc, text, CardBodyFont(), color, def, en());
                if (showDetail && y + rh <= bandBot) {
                    forge_ink::Draw(dc, {x + S(15), y + enchRowH, last, y + rh},
                                    detail, Fonts().small, forge_ink::cyan, def, en(), true);
                }
                if (!facet || p->CanSetFacet(strict)) {
                    targets.push_back({nameRc, facet ? ConfigTab : EditEffect, facet ? int(Facets) : index});
                }
                std::wstring tip = text + L"  (T" + N(a.level) + (a.exaltStacks > 0 ? L" +" + N(a.exaltStacks) : L"") + L")";
                if (!detail.empty()) tip += L"\n" + detail;
                hoverText.emplace_back(Box(x, y, w, rh), std::move(tip));
                y += rh;
            };
            for (int i = 0; i < int(g.affixes.size()); ++i) {
                auto e = nrfw::forge::Lookup(rules.affixes, g.affixes[i].guid);
                drawEditableEffect(i, g.affixes[i], expandDetails && e && !e->detailZh.empty());
            }
            if (g.facet.guid != 0) drawEditableEffect(-1, g.facet, false);
            if (!lines) {
                Label(dc, Box(x, y, w, S(22)), T(L"暂无附魔 · 点右侧「词条」添加", L"No enchantments · add in Affix tab"), CardBodyFont(), kTextSecondary, DT_CENTER);
            }
            y = bandBot;
        }

        // Bottom footer sections — placed tightly right below content with crisp in-game hairline dividers!
        int footY = y;
        if (flavorSecH > 0 && footY + S(14) < bodyRc.bottom) {
            footY += S(8);
            const int fh = std::min<int>(flavorTextH, std::max<int>(S(16), bodyRc.bottom - footY - reqSecH - durWtSecH - S(8)));
            DrawTextStyled(dc, flavor.c_str(), Box(x, footY, w, fh), CardBodyFont(), RGB(220, 224, 226),
                           DT_LEFT | DT_TOP | DT_WORDBREAK | DT_END_ELLIPSIS | DT_NOPREFIX);
            footY += fh + S(8);
        }
        if (showReq && footY + S(24) <= bodyRc.bottom) {
            Hairline(dc, x, last, footY, RGB(78, 94, 102), 185);
            footY += S(4);
            forge_ink::Draw(dc, Box(x, footY, w, S(24)),
                            T(L"需要等级：", L"Required Level: ") + N(reqLv),
                            CardBodyFont(), forge_ink::label, nullptr, en());
            footY += S(26);
        }
        if (showDurWt && footY + S(24) <= bodyRc.bottom) {
            Hairline(dc, x, last, footY, RGB(78, 94, 102), 185);
            footY += S(4);
            int fx = x;
            if (!condition.empty()) {
                SpriteAt(dc, Sprite::StatDurability, fx, footY + S(4), S(16));
                Label(dc, Box(fx + S(21), footY, S(86), S(24)), condition, CardBodyFont(), forge_ink::white);
                fx += S(112);
            }
            if (showFooterWeight) {
                SpriteAt(dc, Sprite::StatWeight, fx, footY + S(4), S(16));
                Label(dc, Box(fx + S(21), footY, std::max(S(40), last - (fx + S(21))), S(24)),
                      nrfw::forge::Decimal(p->weight, true), CardBodyFont(), forge_ink::white);
            }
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
            PaintHeaderStrip(dc);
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
        for (int i = int(targets.size()) - 1; i >= 0; --i) if (PtInRect(&targets[i].rect, pt)) return i;
        return -1;
    }

    std::wstring RollHint(const Target& target) const {
        const auto p = Selected();
        const auto& g = draft.gear;
        if (!p) return {};
        const bool isGem = (target.action == GemTierStep || target.action == GemTierSet || target.action == GemExaltStar);
        if (isGem) {
            if (target.arg < 0 || target.arg >= int(g.gems.size())) return {};
            const auto& m = g.gems[target.arg];
            const auto def = nrfw::forge::Lookup(rules.affixes, m.enchGuid);
            if (!def || def->keys.empty()) return {};
            const bool tier = (target.action == GemTierStep || target.action == GemTierSet);
            auto text = rules.Format(*p, {m.enchGuid, m.exaltStacks, m.level}, en());
            if (tier) {
                text += T(L"\n原版持久宝石品质（自动切换同族宝石，重读档不重置） · ★",
                          L"\nPersistent Gem Tiers (swaps family sibling; survives reload) · ★") + N(m.exaltStacks);
                const int lvls[3] = {0, 5, 10};
                const wchar_t* namesZh[3] = {L"碎裂 T0", L"斑驳 T5", L"纯净 T10"};
                const wchar_t* namesEn[3] = {L"Chipped T0", L"Mottled T5", L"Clear T10"};
                const double scale = rules.Scale(*p, *def, m.exaltStacks);
                for (int i = 0; i < 3; ++i) {
                    text += L"\n";
                    text += T(namesZh[i], namesEn[i]);
                    text += L"  " + def->Amount(lvls[i], scale);
                }
            } else {
                text += T(L"\n宝石升华预览（重读档永久保留） · T", L"\nGem Exalt preview (persists on reload) · T") + N(m.level);
                for (int i = 0; i <= nrfw::kMaxAffixExalt; ++i) {
                    const double scale = rules.Scale(*p, *def, i);
                    text += i % 2 == 0 ? L"\n" : L"       ";
                    text += L"+" + N(i) + L"  " + def->Amount(m.level, scale);
                }
            }
            return text;
        }
        if (target.arg < -1 || target.arg >= int(g.affixes.size())) return {};
        const auto& a = target.arg < 0 ? g.facet : g.affixes[target.arg];
        const auto def = nrfw::forge::Lookup(rules.affixes, a.guid);
        if (!def || def->keys.empty() || (def->type == 6 && def->Name(en()).find(L"{0}") == std::wstring::npos)) return {};
        const bool tier = target.action == Roll || target.action == TierStep;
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
            if (h == choices && i < options.size()) {
                std::wstring t = options[i].title + L"\n" + options[i].sub;
                if (!options[i].badge.empty()) t += L"\n[" + options[i].badge + L"]";
                return t;
            }
            if (h == list && i < rows.size()) {
                if (auto p = rules.Item(rows[i].id)) return p->Name(en()) + L"\n" + Type(*p);
            }
        } else if (h == hwnd) {
            const int i = Hit(pt);
            if (i >= 0) {
                const auto act = targets[i].action;
                if (act == Roll || act == Exalt || act == TierStep || act == ExaltStar ||
                    act == GemTierStep || act == GemTierSet || act == GemExaltStar) {
                    auto preview = RollHint(targets[i]);
                    if (!preview.empty()) return preview;
                }
            }
            for (const auto& [rect, text] : hoverText) if (PtInRect(&rect, pt)) return text;
        }
        return {};
    }

    void Command(int id, int event) {
        if (updating) return;
        if (id == Search && event == EN_CHANGE) { RebuildRows(); PositionInputs(); Redraw(); }
        if (id == Query && event == EN_CHANGE && (Picker() || page == Presets)) Update();
        if (id == Items && event == LBN_SELCHANGE) SelectRow(Index(list));
        if (id == Options && event == LBN_DBLCLK) PickOption();
        if (id == EnterSearch) SelectRow(0);
        if (id == EnterQuery) { if (page == Presets) SavePreset(false); else PickOption(); }
        if (id == EnterNumber) SetFocus(hwnd);
        if ((id == LevelEdit || id == PointEdit || id == CreationLevelEdit || id == SeedEdit || id == DurabilityEdit || id == CountEdit) &&
            (event == EN_CHANGE || event == EN_KILLFOCUS)) {
            int32_t n = 0;
            HWND h = id == LevelEdit ? level : id == PointEdit ? points : id == CreationLevelEdit ? cLevelEdit
                   : id == SeedEdit ? seedEdit : id == DurabilityEdit ? durEdit : countEdit;
            if (id == SeedEdit) {
                const auto txt = GetEditText(seedEdit);
                wchar_t* stop = nullptr;
                const long long parsed = std::wcstoll(txt.c_str(), &stop, 10);
                if (stop && stop != txt.c_str()) draft.gear.seed = static_cast<int32_t>(parsed);
            } else if (ParseEditInt(h, n)) {
                const int maxLv = Selected() ? Selected()->MaxLevelForMode(strict) : nrfw::kMaxItemLevel;
                if (id == LevelEdit) draft.gear.level = std::clamp(n, nrfw::kMinItemLevel, maxLv);
                else if (id == PointEdit) draft.gear.points = std::clamp(n, 0, nrfw::kMaxStoredPotential);
                else if (id == CreationLevelEdit) draft.gear.creationLevel = std::clamp(n, nrfw::kMinItemLevel, maxLv);
                else if (id == DurabilityEdit) draft.gear.durability = std::clamp(n, 0, 100000);
                else if (id == CountEdit) draft.gear.count = std::clamp(n, 1, 9999);
            }
            if (event == EN_KILLFOCUS) {
                updating = true;
                if (id == LevelEdit) SetWindowTextW(h, N(draft.gear.level).c_str());
                else if (id == PointEdit) SetWindowTextW(h, N(draft.gear.points).c_str());
                else if (id == CreationLevelEdit) SetWindowTextW(h, N(draft.gear.creationLevel).c_str());
                else if (id == SeedEdit) SetWindowTextW(h, std::to_wstring(draft.gear.seed).c_str());
                else if (id == DurabilityEdit) SetWindowTextW(h, N(draft.gear.durability).c_str());
                else if (id == CountEdit) SetWindowTextW(h, N(draft.gear.count).c_str());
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
        case WM_MEASUREITEM: reinterpret_cast<MEASUREITEMSTRUCT*>(lp)->itemHeight = S(48); return TRUE;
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
                Click(hit.action, hit.arg, hit.arg2);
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
