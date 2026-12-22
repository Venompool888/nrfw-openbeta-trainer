// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% FREE / NOT FOR SALE. See LICENSE and NOTICE.
// Exercise the native virtual list and command handlers without starting the worker.
#include "../src/memory_engine.cpp"
// Exercise foreground checks without activating a window or reserving real keys.
static HWND fixtureForeground = nullptr;
static HWND fixtureFocus = nullptr;
#define GetForegroundWindow() fixtureForeground
#define GetFocus() fixtureFocus
#include "../src/ui_main.cpp"
#undef GetFocus
#undef GetForegroundWindow
#include <cstdio>
#include <cstdlib>

#define CHECK(test) do { if (!(test)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); std::exit(1); } } while (false)

static void CheckRadar() {
    trainer::AssetLoader assets;
    CHECK(assets.Initialize(GetModuleHandleW(nullptr), nrfw::kAssetPakResourceId));
    CHECK(assets.GetSprite(nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::MapPlayerArrow)));
    trainer::theme::FontSet fonts;
    fonts.CreateForDpi(96);
    HDC screen = GetDC(nullptr);
    HDC dc = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, 400, 500);
    ReleaseDC(nullptr, screen);
    auto old = SelectObject(dc, bitmap);
    CHECK(dc && bitmap && old);

    trainer::RadarWidget radar;
    radar.SetBounds({10, 10, 378, 490}); // center (194,242), radius 150 px at 96 DPI
    nrfw::LiveSnapshot snap;
    snap.inWorld = snap.heroPosValid = snap.heroYawValid = true;
    snap.heroPosX = 248;
    snap.heroPosZ = 279;
    auto rows = std::make_shared<std::vector<nrfw::ShortcutSnapshot>>(2);
    (*rows)[1].x = 258;
    (*rows)[1].z = 299;
    snap.shortcuts = rows;
    const std::vector<size_t> filtered = {1};
    auto paint = [&](double time, float range = 50) {
        radar.Paint(dc, snap, filtered, 0, range, time, false, 96, fonts, assets);
        CHECK(GetGraphicsMode(dc) == GM_COMPATIBLE);
    };
    auto gold = [&](int x, int y) {
        const auto color = GetPixel(dc, x, y);
        return GetRValue(color) > 220 && GetGValue(color) > 190 && GetBValue(color) < 120;
    };
    paint(0);
    CHECK(radar.mapCached_ && gold(194, 235) && !gold(201, 242));
    CHECK(radar.OnClick(224, 182, snap, filtered) == 0); // east 10m, north 20m, independent of stale dx/dz
    CHECK(radar.OnMouseMove(224, 182));
    const auto terrain = GetPixel(dc, 254, 230);
    snap.heroYaw = 1.5707963f;
    for (int i = 1; i <= 10; ++i) paint(i * 0.05);
    CHECK(gold(201, 242) && !gold(194, 235));
    CHECK(radar.OnClick(224, 182, snap, filtered) == 0 && GetPixel(dc, 254, 230) == terrain);

    snap.heroPosX += 10;
    paint(0.55);
    CHECK(radar.pose_.x > 248 && radar.pose_.x < 258 && radar.hoveredBlip_ == -1);
    for (int i = 1; i <= 10; ++i) paint(0.55 + i * 0.05);
    CHECK(radar.OnClick(194, 182, snap, filtered) == 0 && radar.OnClick(224, 182, snap, filtered) == -1);
    const auto movedTerrain = GetPixel(dc, 254, 230);
    CHECK(movedTerrain != terrain);
    paint(1.1, 100);
    CHECK(radar.OnClick(194, 212, snap, filtered) == 0);
    CHECK(!radar.OnMapToggle(194, 212) && radar.OnMapToggle(345, 25));
    paint(1.2);
    CHECK(!radar.mapCached_ && gold(201, 242) && radar.OnClick(194, 182, snap, filtered) == 0);
    CHECK(GetPixel(dc, 254, 230) != movedTerrain);
    CHECK(radar.OnMapToggle(345, 25));
    paint(1.3);
    CHECK(radar.mapCached_ && GetPixel(dc, 254, 230) == movedTerrain);
    snap.heroPosX = -nrfw::kIsolaMapOffsetU / nrfw::kIsolaMapScale + 0.1f;
    paint(1.35, 20);
    CHECK(radar.mapCached_ && GetPixel(dc, 130, 230) == RGB(0x0F, 0x0E, 0x0D));
    snap.heroPosX = -4000;
    paint(1.4);
    CHECK(!radar.mapCached_ && radar.pose_.x == -4000);

    snap.heroPosX = 248;
    snap.heroYaw = 3.13f;
    paint(1.5);
    snap.heroYaw = -3.13f;
    paint(1.53);
    CHECK(std::abs(radar.pose_.yaw) > 3.12f && gold(194, 249));
    snap.heroYawValid = false;
    ++snap.worldRevision;
    paint(1.6);
    CHECK(!radar.pose_.hasYaw);
    snap.heroPosX -= 0.1f;
    paint(1.65);
    CHECK(!radar.pose_.hasYaw);
    snap.heroPosX -= 0.2f;
    paint(1.7);
    CHECK(radar.pose_.hasYaw && gold(187, 242));
    radar.Paint(dc, snap, filtered, 0, 50, 1.71, false, 96, fonts, assets, false);
    CHECK(radar.mapCached_ && radar.blips_.empty());
    CHECK(!radar.FindFinley(snap, -1).spot); // never guess from proximity
    const auto candidate = radar.FindFinley(snap, 3);
    CHECK(candidate.spot && candidate.spot->index == 3 && !candidate.confirmed && candidate.canPoint);
    snap.finley.state = nrfw::FinleyState::ActiveAtSpot;
    snap.finley.activeSpotIndex = 3;
    CHECK(!radar.FindFinley(snap, -1).spot);
    snap.finley.liveStateResolved = true;
    const auto live = radar.FindFinley(snap, -1);
    CHECK(live.confirmed && live.canPoint && live.distance > 50 && live.distance < 60);
    radar.Paint(dc, snap, filtered, 0, 20, 1.72, false, 96, fonts, assets, true, &live);
    CHECK(radar.mapCached_ && radar.blips_.empty() && radar.staticBgMaxRad_ == 80);
    const auto cellar = radar.FindFinley(snap, 0);
    CHECK(!cellar.confirmed && cellar.via && cellar.canPoint && cellar.via->id == cellar.spot->nearestWhisperId);
    CHECK(!radar.FindFinley(snap, 6).canPoint); // no cross-scene bearing to the sewers
    CHECK(!radar.FindFinley(snap, 8).spot); // the lore sign is not a spawn
    snap.finley.state = nrfw::FinleyState::Trapped;
    CHECK(radar.FindFinley(snap, -1).spot->kind == nrfw::FinleySpotKind::TrappedCell);
    snap.finley.state = nrfw::FinleyState::Absent;
    CHECK(!radar.FindFinley(snap, -1).spot);
    std::puts("PASS: Win32 minimap layers, confirmed Finley tracking, manual preview and indoor directions");
    snap.inWorld = false;
    paint(1.75);
    CHECK(!radar.mapCached_ && !radar.pose_.hasYaw && radar.blips_.empty());

    // 5m scale + interactive hover popover checks (pure shortcut mode, no Finley)
    snap.inWorld = snap.heroPosValid = snap.realmWriteAllowed = true;
    snap.heroPosX = 0;
    snap.heroPosZ = 0;
    (*rows)[1].x = 2.0f;
    (*rows)[1].z = 1.5f;
    (*rows)[1].instanceGuid = 501;
    (*rows)[1].worldId = 7;
    (*rows)[1].entityIndex = 12;
    (*rows)[1].entityVersion = 3;
    (*rows)[1].isOpen = false;
    (*rows)[1].isReusable = true;
    (*rows)[1].isDisabled = false;
    paint(2.0, 5.0f);
    CHECK(radar.staticBgMaxRad_ == 5 && radar.blips_.size() == 1);
    const auto pBlip = radar.blips_[0];
    CHECK(radar.OnMouseMove(pBlip.cx, pBlip.cy) && radar.IsPointerInteractive());
    paint(2.05, 5.0f);
    CHECK(radar.popoverCardRc_.right > radar.popoverCardRc_.left && radar.popoverActionRc_.right > radar.popoverActionRc_.left);
    const int ax = (radar.popoverActionRc_.left + radar.popoverActionRc_.right) / 2;
    const int ay = (radar.popoverActionRc_.top + radar.popoverActionRc_.bottom) / 2;
    CHECK(radar.OnMouseMove(ax, ay) && radar.hoveredBlip_ >= 0 && radar.hoverPopoverAction_);
    int popRow = -1;
    CHECK(radar.OnPopoverActionClick(ax, ay, snap, filtered, popRow) == trainer::RadarWidget::PopoverClickResult::Open && popRow == 0);
    (*rows)[1].isOpen = true;
    paint(2.1, 5.0f);
    CHECK(radar.OnPopoverActionClick(ax, ay, snap, filtered, popRow) == trainer::RadarWidget::PopoverClickResult::Close && popRow == 0);
    radar.ClearHover();
    CHECK(!radar.IsPointerInteractive());

    SelectObject(dc, old);
    DeleteObject(bitmap);
    DeleteDC(dc);
    fonts.Destroy();
    std::puts("PASS: Win32 radar terrain, heading, movement, range (incl. 5m), hover popover, hit tests and fallback");
}

static void CheckOffersScrollbar(MoonKnightVenompoolTrainerWindow& w) {
    auto& view = w.finleyWorldView_;
    const RECT list = view.GetOffersListRect();
    const int x = list.right - w.S(4), y = list.top + w.S(9);
    CHECK(view.offersMaxScroll_ > 0);
    CHECK(view.OnMouseWheel(x, y, -WHEEL_DELTA));
    // Grabbing the thumb must stop the pending wheel animation without jumping.
    w.WndProc(w.hwnd_, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
    CHECK(view.IsDragging() && GetCapture() == w.hwnd_);
    CHECK(!view.IsOffersScrollActive() && view.offersScrollY_ == 0);
    CHECK(!view.OnMouseWheel(x, y, -WHEEL_DELTA));
    ValidateRect(w.hwnd_, nullptr);
    const int mid = (list.top + list.bottom) / 2;
    w.WndProc(w.hwnd_, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(list.left, mid));
    CHECK(view.offersScrollY_ > 0 && view.offersScrollY_ < view.offersMaxScroll_);
    RECT dirty{}, hit{};
    CHECK(GetUpdateRect(w.hwnd_, &dirty, FALSE) && IntersectRect(&hit, &dirty, &list));
    UpdateWindow(w.hwnd_);
    w.WndProc(w.hwnd_, WM_LBUTTONUP, 0, MAKELPARAM(list.left, list.bottom + 50));
    CHECK(!view.IsDragging() && GetCapture() != w.hwnd_);
    CHECK(view.offersScrollY_ == view.offersMaxScroll_ && !view.IsOffersScrollActive());
    UpdateWindow(w.hwnd_);

    // The margin beside the thin thumb should also be easy to grab.
    w.WndProc(w.hwnd_, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(list.right - w.S(7), list.bottom - w.S(9)));
    CHECK(view.IsDragging());
    w.WndProc(w.hwnd_, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x, list.top - 50));
    CHECK(view.offersScrollY_ == 0);
    w.WndProc(w.hwnd_, WM_CANCELMODE, 0, 0);
    CHECK(!view.IsDragging() && GetCapture() != w.hwnd_);
    CHECK(view.OnMouseWheel(x, y, -WHEEL_DELTA));

    // A second press on the track can jump and drag. Switching tabs cancels it.
    w.WndProc(w.hwnd_, WM_LBUTTONDBLCLK, MK_LBUTTON, MAKELPARAM(x, mid));
    CHECK(view.IsDragging() && !view.IsOffersScrollActive());
    CHECK(std::abs(view.offersScrollY_ - view.offersMaxScroll_ / 2) <= w.S(6));
    std::printf("PASS: Win32 offers scrollbar at %u DPI, drag, release, track and wheel\n", w.dpi_);
}

// Simulate a display with another animation tick ready after each parent paint.
// The radar must not monopolize WM_PAINT while its child windows show the old page.
static void CheckMapTabPaint(UINT dpi) {
    MoonKnightVenompoolTrainerWindow w;
    w.hInst_ = GetModuleHandleW(nullptr);
    w.dpi_ = dpi;
    // Keep a real paintable listbox surface without taking focus or displaying UI.
    w.hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT,
        L"STATIC", L"Map fixture", WS_POPUP | WS_CLIPCHILDREN, 0, 0, w.S(1260), w.S(840), nullptr, nullptr, w.hInst_, nullptr);
    CHECK(SetLayeredWindowAttributes(w.hwnd_, 0, 0, LWA_ALPHA));
    CHECK(w.hwnd_ && w.moonknightAssets_.Initialize(w.hInst_, nrfw::kAssetPakResourceId));
    w.brushes_.Create();
    w.venompoolFonts_.CreateForDpi(dpi);
    struct PaintLog {
        MoonKnightVenompoolTrainerWindow& ui;
        int parent = 0, nav = 0, filter = 0, rows = 0, world = 0;
    } log{w};
    CHECK(SetWindowSubclass(w.hwnd_, [](HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR ref) -> LRESULT {
        auto& log = *reinterpret_cast<PaintLog*>(ref);
        if (msg == WM_PAINT) ++log.parent;
        if (msg == WM_DRAWITEM) {
            if (wp == ID_MAP_SHORTCUTS && log.ui.IsWorldShortcutsActive()) ++log.nav;
            if (wp == ID_BTN_SC_REFRESH) ++log.filter;
            if (wp == ID_MAP_FINLEY && log.ui.IsWorldFinleyActive()) ++log.world;
            if (wp == ID_LIST_SHORTCUTS) {
                const UINT row = reinterpret_cast<DRAWITEMSTRUCT*>(lp)->itemID;
                if (row < 3) log.rows |= 1 << row;
            }
        }
        if (msg == WM_PAINT || msg == WM_DRAWITEM || msg == WM_MEASUREITEM || msg == WM_ERASEBKGND)
            return log.ui.WndProc(hwnd, msg, wp, lp);
        return DefSubclassProc(hwnd, msg, wp, lp);
    }, 1, reinterpret_cast<DWORD_PTR>(&log)));
    w.hTabFinley_ = w.CreateCustomButton(w.hwnd_, ID_TAB_FINLEY, L"World & Nav", ButtonStyle::NavTab);
    w.hMapFinley_ = w.CreateCustomButton(w.hwnd_, ID_MAP_FINLEY, L"Finley", ButtonStyle::SubTab);
    w.hMapShortcuts_ = w.CreateCustomButton(w.hwnd_, ID_MAP_SHORTCUTS, L"Shortcuts", ButtonStyle::SubTab);
    w.hBtnScRefresh_ = w.CreateCustomButton(w.hwnd_, ID_BTN_SC_REFRESH, L"Refresh", ButtonStyle::Normal);
    w.hListShortcuts_ = w.CreateVirtualListBox(ID_LIST_SHORTCUTS);
    w.shortcutControls_ = {w.hBtnScRefresh_, w.hListShortcuts_};
    w.snapshot_ = nrfw::BuildDemoSnapshot(0, false);
    auto rows = std::make_shared<std::vector<nrfw::ShortcutSnapshot>>(3);
    for (int i = 0; i < 3; ++i) {
        (*rows)[i].isCore = true;
        (*rows)[i].instanceGuid = i + 1;
        (*rows)[i].kind = nrfw::ShortcutKind::GateLever;
    }
    w.snapshot_.shortcuts = rows;
    w.lastSnapshotPollSec_ = w.lastUpdaterPollSec_ = 0; // no game worker in this fixture
    w.LayoutControls();
    w.SwitchTab(ActiveTab::Finley);
    ShowWindow(w.hwnd_, SW_SHOWNOACTIVATE);
    RedrawWindow(w.hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    CHECK(w.IsWorldFinleyActive() && !IsWindowVisible(w.hListShortcuts_));
    CheckOffersScrollbar(w);
    log.parent = log.nav = log.filter = log.rows = 0;
    w.OnCommand(MAKEWPARAM(ID_MAP_SHORTCUTS, BN_CLICKED));
    CHECK(!w.finleyWorldView_.IsDragging() && GetCapture() != w.hwnd_);
    CHECK(w.IsWorldShortcutsActive() && w.filteredShortcuts_.size() == 3 && IsWindowVisible(w.hListShortcuts_));
    CHECK(SendMessageW(w.hListShortcuts_, LB_GETCOUNT, 0, 0) == 3);
    auto frame = [&] {
        w.WndProc(w.hwnd_, kMsgRenderFrame, 0, 0);
        MSG msg{};
        if (PeekMessageW(&msg, w.hwnd_, WM_PAINT, WM_PAINT, PM_REMOVE)) DispatchMessageW(&msg);
    };
    for (int i = 0; i < 8; ++i) frame();
    std::printf("Map paints at %u DPI: parent=%d nav=%d filter=%d row mask=%d\n",
                dpi, log.parent, log.nav, log.filter, log.rows);
    CHECK(log.parent > 0 && log.nav > 0 && log.filter > 0 && log.rows == 0b111);
    log.world = 0;
    w.OnCommand(MAKEWPARAM(ID_MAP_FINLEY, BN_CLICKED));
    frame();
    CHECK(w.IsWorldFinleyActive() && log.world > 0 && !IsWindowVisible(w.hListShortcuts_) && !IsWindowVisible(w.hBtnScRefresh_));
    DestroyWindow(w.hwnd_);
    w.hwnd_ = nullptr;
}

static void CheckPresets() {
    using Store = nrfw::PresetsStore;
    wchar_t root[MAX_PATH]{};
    CHECK(GetTempPathW(MAX_PATH, root));
    const auto dir = std::wstring(root) + L"nrfw-ui-" + std::to_wstring(GetCurrentProcessId()) +
                     L"-" + std::to_wstring(GetTickCount64());
    CHECK(dir.size() < MAX_PATH - 100 && CreateDirectoryW(dir.c_str(), nullptr));
    CHECK(SetEnvironmentVariableW(L"LOCALAPPDATA", dir.c_str()));
    MoonKnightVenompoolTrainerWindow w;
    w.hwnd_ = CreateWindowW(L"STATIC", L"Presets", WS_POPUP, 0, 0, 500, 300,
                            nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    CHECK(w.hwnd_);
    w.hComboPresets_ = w.CreateDarkComboBox(ID_COMBO_PRESETS);
    CHECK(w.hComboPresets_);
    nrfw::BuildPreset sentinel;
    sentinel.id = "zz_last";
    sentinel.nameZh = sentinel.nameEn = std::wstring(300, L'W');
    CHECK(Store::SavePreset(sentinel));
    w.snapshot_ = nrfw::BuildDemoSnapshot(0, false);
    w.selectedBagRef_ = w.snapshot_.bagItems[0].itemRef;
    w.SaveCurrentItemAsPreset();
    auto selection = [&]() {
        const auto i = SendMessageW(w.hComboPresets_, CB_GETCURSEL, 0, 0);
        CHECK(i >= 0 && static_cast<size_t>(i) < w.presetsList_.size());
        return w.presetsList_[static_cast<size_t>(i)];
    };
    const auto saved = selection();
    CHECK(!saved.isBuiltin && saved.itemGuid == w.snapshot_.bagItems[0].itemGuid);
    sentinel.id = "aa_first";
    CHECK(Store::SavePreset(sentinel));
    w.RefreshPresetsCombo();
    CHECK(selection().id == saved.id);
    // Exercise WM_DRAWITEM routing, not just combo metadata. A preset is
    // visible only if its drop-down row paints both background and text.
    HDC screen = GetDC(nullptr);
    HDC dc = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, 200, 28);
    ReleaseDC(nullptr, screen);
    CHECK(dc && bmp);
    const auto old = SelectObject(dc, bmp);
    w.venompoolFonts_.CreateForDpi(96);
    DRAWITEMSTRUCT row{};
    row.CtlType = ODT_COMBOBOX;
    row.CtlID = ID_COMBO_PRESETS;
    row.itemAction = ODA_DRAWENTIRE;
    row.hDC = dc;
    row.hwndItem = w.hComboPresets_;
    row.rcItem = {0, 0, 200, 28};
    for (UINT i = 0; i < w.presetsList_.size(); ++i) {
        row.itemID = i;
        PatBlt(dc, 0, 0, 200, 28, BLACKNESS);
        w.OnDrawItem(&row);
        bool hasText = false;
        for (int x = 5; x < 196 && !hasText; ++x)
            for (int y = 0; y < 28 && !hasText; ++y)
                hasText = GetRValue(GetPixel(dc, x, y)) > 100;
        CHECK(hasText);
    }
    SelectObject(dc, old);
    DeleteObject(bmp);
    DeleteDC(dc);
    // A deliberately empty favorites list must survive a restart.
    w.SaveFavorites();
    w.EnsureFavoritesLoaded();
    CHECK(w.favItemGuids_.empty());
    w.hListCatalogItems_ = w.CreateVirtualListBox(ID_LIST_CATALOG_ITEMS);
    w.RebuildCatalogItemFilter();
    CHECK(w.GetSelectedCatalogItem());
    HANDLE locked = CreateFileW(w.GetFavoritesPath().c_str(), GENERIC_READ, FILE_SHARE_READ,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    CHECK(locked != INVALID_HANDLE_VALUE);
    w.ToggleFavoriteSelectedCatalogItem();
    CHECK(w.favItemGuids_.empty() && !w.toastSuccess_);
    CloseHandle(locked);
    w.ToggleFavoriteSelectedCatalogItem();
    CHECK(w.favItemGuids_.size() == 1 && w.toastSuccess_);
    CHECK(DeleteFileW(w.GetFavoritesPath().c_str()));
    for (const auto& p : Store::ListPresets(false)) CHECK(Store::DeletePreset(p.id));
    CHECK(RemoveDirectoryW(Store::GetPresetsDirectory().c_str()));
    CHECK(RemoveDirectoryW((dir + L"\\NRFWOpenBetaTrainer").c_str()));
    CHECK(RemoveDirectoryW(dir.c_str()));
    DestroyWindow(w.hwnd_);
    w.hwnd_ = nullptr;
    std::puts("PASS: Win32 preset selection by ID and empty favorites");
}

static void CheckWorldInputs() {
    using View = trainer::FinleyWorldView;
    using Action = View::ActionKind;
    MoonKnightVenompoolTrainerWindow w;
    w.hwnd_ = CreateWindowW(L"STATIC", L"World", WS_POPUP, 0, 0, 500, 300,
                            nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    CHECK(w.hwnd_);
    w.activeTab_ = ActiveTab::Finley;
    auto& view = w.finleyWorldView_;
    auto& snap = w.snapshot_;
    snap.inWorld = snap.realmTime.available = snap.weather.available = true;
    // Map image is square even when the window is wide. Drag and cursor zoom
    // should keep the same landmark under the pointer on both axes.
    view.mapCanvasRc_ = {0, 0, 800, 400};
    auto settleMap = [&] {
        for (int i = 0; i < 60 && view.IsMapMotionActive(); ++i) {
            bool mapDirty = false, offersDirty = false;
            view.StepAnimation(0.05f, mapDirty, offersDirty);
        }
    };
    view.FocusWorldPoint(200.f, 160.f, 2.f);
    settleMap();
    view.OnLButtonDown(400, 200, snap, false);
    CHECK(view.OnMouseMove(460, 240, snap, false));
    view.OnLButtonUp(460, 240);
    int x = 0, y = 0;
    view.WorldToMapScreen(200.f, 160.f, x, y);
    CHECK(x == 460 && y == 240);
    CHECK(view.OnMouseWheel(460, 240, WHEEL_DELTA));
    settleMap();
    view.WorldToMapScreen(200.f, 160.f, x, y);
    CHECK(x == 460 && y == 240);
    view.mapCanvasRc_ = {};
    view.timeSliderRc_ = {10, 5, 110, 20};
    CHECK(view.OnLButtonDown(35, 10, snap, false).kind == Action::None);
    CHECK(!view.IsDragging());
    snap.realmWriteAllowed = true;
    CHECK(view.OnLButtonDown(35, 10, snap, false).kind == Action::None);
    snap.realmTime.writable = true;
    // Scrubbing is a preview. Only mouse-up in the same world may commit it.
    CHECK(view.OnLButtonDown(35, 10, snap, false).kind == Action::None);
    CHECK(view.IsDragging());
    const auto noon = view.OnLButtonUp(60, 10);
    CHECK(noon.kind == Action::SetTimeNormalized && noon.floatVal == 0.5f);
    view.OnLButtonDown(35, 10, snap, false);
    w.SwitchTab(ActiveTab::Core);
    CHECK(view.OnLButtonUp(70, 10).kind == Action::None && !view.IsDragging());
    w.SwitchTab(ActiveTab::Finley);
    view.timeSliderRc_ = {10, 5, 110, 20};
    view.OnLButtonDown(35, 10, snap, false);
    w.WndProc(w.hwnd_, WM_CAPTURECHANGED, 0, 0);
    CHECK(view.OnLButtonUp(90, 10).kind == Action::None);
    view.OnLButtonDown(35, 10, snap, false);
    CHECK(view.IsDragging());
    ++snap.worldRevision;
    w.PollAllSnapshots();
    CHECK(view.OnLButtonUp(70, 10).kind == Action::None);
    DestroyWindow(w.hwnd_);
    w.hwnd_ = nullptr;
    std::puts("PASS: Win32 world time preview, read-only, capture loss, navigation and world changes");
}

int main() {
    CheckMapTabPaint(96);
    CheckMapTabPaint(240);
    CheckRadar();
    using namespace nrfw;
    MoonKnightVenompoolTrainerWindow w;
    w.hwnd_ = CreateWindowW(L"STATIC", L"Shortcut fixture", WS_POPUP, 0, 0, 500, 200,
                            nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    auto button = [&](int id) {
        w.buttonMeta_[id] = {};
        return CreateWindowW(L"BUTTON", L"", WS_CHILD, 0, 0, 100, 25, w.hwnd_,
                             HMENU(intptr_t(id)), nullptr, nullptr);
    };
    w.hBtnScTrigger_ = button(ID_BTN_SC_TRIGGER);
    w.hBtnScClose_ = button(ID_BTN_SC_CLOSE);
    w.hBtnScTriggerNearest_ = button(ID_BTN_SC_TRIGGER_NEAREST);
    w.hListShortcuts_ = w.CreateVirtualListBox(ID_LIST_SHORTCUTS);
    CHECK(w.hwnd_ && w.hBtnScTrigger_ && w.hBtnScClose_ && w.hListShortcuts_);
    w.snapshot_.inWorld = w.snapshot_.shortcutBridgeReady = true;
    auto rows = std::make_shared<std::vector<ShortcutSnapshot>>(4);
    for (int i = 0; i < 4; ++i) {
        auto& row = (*rows)[i];
        row.worldId = 3;
        row.kind = ShortcutKind::GateLever;
        row.instanceGuid = 101 + i;
        row.entityIndex = i;
        row.entityVersion = INT32_MIN + 6;
        row.isCore = true;
        row.isOpen = i != 2;
        row.canClose = i == 0 || i == 3;
        row.canOpen = i >= 2;
        row.isReusable = i == 0;
    }
    w.snapshot_.shortcuts = rows;
    auto& engine = *w.moonknightEngine_.impl_;
    auto& queue = engine.commandQueue;
    engine.shortcutWorldId.store(3);
    w.snapshot_.writeAllowed = w.snapshot_.realmWriteAllowed = true;
    w.snapshot_.worldRevision = engine.writableRevision = engine.realmRevision = 11;
    engine.running = true;
    auto select = [&](int i) {
        CHECK(SendMessageW(w.hListShortcuts_, LB_SETCURSEL, i, 0) == i);
        w.OnCommand(MAKEWPARAM(ID_LIST_SHORTCUTS, LBN_SELCHANGE));
    };
    w.RebuildShortcutFilter();
    for (int en : {0, 1}) {
        w.isEn_ = en;
        for (int i = 0; i < 4; ++i) {
            select(i);
            CHECK(bool(IsWindowEnabled(w.hBtnScTrigger_)) == (i >= 2));
            CHECK(bool(IsWindowEnabled(w.hBtnScClose_)) == (i == 0 || i == 3));
            CHECK(IsWindowEnabled(w.hBtnScTriggerNearest_));
            queue.clear();
            w.OnCommand(MAKEWPARAM(ID_LIST_SHORTCUTS, LBN_DBLCLK));
            CHECK(queue.size() == size_t(i >= 2));
            if (!queue.empty()) CHECK(queue.back().shortcutAction == ShortcutAction::Open);
            queue.clear();
            w.OnCommand(MAKEWPARAM(ID_BTN_SC_CLOSE, BN_CLICKED));
            CHECK(queue.size() == size_t(i == 0 || i == 3));
            if (!queue.empty()) CHECK(queue.back().shortcutAction == ShortcutAction::Close);
            w.OnCommand(MAKEWPARAM(ID_BTN_SC_TRIGGER_NEAREST, BN_CLICKED));
            CHECK(queue.back().shortcutAction == ShortcutAction::Open && queue.back().shortcutInstanceGuid == 103);
        }
    }

    // Clicks can arrive after a scan has resorted the list but before repaint.
    // The old blip and row must never activate the replacement.
    w.activeTab_ = ActiveTab::Finley;
    w.worldSubTab_ = WorldSubTab::Shortcuts;
    w.radarWidget_.SetBounds({0, 0, 400, 440});
    w.venompoolFonts_.CreateForDpi(96);
    HDC dc = CreateCompatibleDC(nullptr);
    CHECK(dc);
    (*rows)[2].dx = 25.f;
    w.radarWidget_.Paint(dc, w.snapshot_, w.filteredShortcuts_, 0, 50, 0, false, 96,
                         w.venompoolFonts_, w.moonknightAssets_);
    CHECK(w.radarWidget_.blips_.size() == 4);
    const auto& hit = w.radarWidget_.blips_[2];
    const LPARAM point = MAKELPARAM(hit.cx, hit.cy);
    queue.clear();
    w.WndProc(w.hwnd_, WM_LBUTTONDOWN, 0, point);
    w.WndProc(w.hwnd_, WM_LBUTTONDBLCLK, 0, point);
    CHECK(queue.size() == 1 && queue.back().shortcutInstanceGuid == 103);
    queue.clear();
    ++(*rows)[2].entityVersion;
    w.RebuildShortcutFilter();
    w.WndProc(w.hwnd_, WM_LBUTTONDBLCLK, 0, point);
    CHECK(queue.empty() && !w.GetSelectedShortcut());
    w.radarWidget_.Paint(dc, w.snapshot_, w.filteredShortcuts_, 0, 50, 0, false, 96,
                         w.venompoolFonts_, w.moonknightAssets_);
    w.WndProc(w.hwnd_, WM_LBUTTONDBLCLK, 0, point);
    CHECK(queue.empty() && !w.GetSelectedShortcut());
    --(*rows)[2].entityVersion;
    w.activeTab_ = ActiveTab::Core;
    DeleteDC(dc);

    // A rapid reorder must preserve the entity, not the row. Losing that entity
    // must never redirect a second click to the first remaining gate.
    select(3);
    std::swap((*rows)[3], (*rows)[1]);
    w.RebuildShortcutFilter();
    CHECK(w.GetSelectedShortcut() && w.GetSelectedShortcut()->instanceGuid == 104);
    auto expectNoSelection = [&] {
        w.RebuildShortcutFilter();
        CHECK(!w.GetSelectedShortcut() && !IsWindowEnabled(w.hBtnScTrigger_) && !IsWindowEnabled(w.hBtnScClose_));
        queue.clear();
        w.OnCommand(MAKEWPARAM(ID_BTN_SC_CLOSE, BN_CLICKED));
        w.OnCommand(MAKEWPARAM(ID_LIST_SHORTCUTS, LBN_DBLCLK));
        CHECK(queue.empty());
    };
    ++(*rows)[1].worldId;
    expectNoSelection();
    select(1);
    ++(*rows)[1].entityVersion;
    expectNoSelection();
    select(1);
    rows->erase(rows->begin() + 1);
    expectNoSelection();
    expectNoSelection();

    // A crank can still turn while the native bridge is unavailable.
    (*rows)[2].kind = ShortcutKind::PushCog;
    (*rows)[2].canOpen = true;
    (*rows)[2].isOpen = false;
    w.snapshot_.shortcutBridgeReady = false;
    w.SyncShortcutButtons();
    CHECK(IsWindowEnabled(w.hBtnScTriggerNearest_));
    w.OnCommand(MAKEWPARAM(ID_BTN_SC_TRIGGER_NEAREST, BN_CLICKED));
    CHECK(queue.size() == 1 && queue.back().shortcutInstanceGuid == 102);
    queue.clear();
    w.activeTab_ = ActiveTab::Finley;
    w.OnCommand(ID_MAP_FINLEY);
    CHECK(w.IsWorldFinleyActive() && !w.UpdateShortcutsScanState());
    w.OnCommand(MAKEWPARAM(ID_BTN_SC_TRIGGER_NEAREST, BN_CLICKED));
    w.OnCommand(MAKEWPARAM(ID_LIST_SHORTCUTS, LBN_DBLCLK));
    CHECK(queue.empty());
    w.OnCommand(ID_MAP_SHORTCUTS);
    CHECK(w.IsWorldShortcutsActive() && w.UpdateShortcutsScanState());
    queue.clear();
    w.snapshot_.realmWriteAllowed = false;
    w.snapshot_.coopAvailable = true;
    select(2); // self-only co-op, including bridge-independent cranks
    w.SyncShortcutButtons();
    CHECK(!IsWindowEnabled(w.hBtnScTrigger_) && !IsWindowEnabled(w.hBtnScClose_));
    CHECK(!IsWindowEnabled(w.hBtnScTriggerNearest_));
    for (int id : {ID_BTN_SC_TRIGGER, ID_BTN_SC_CLOSE, ID_BTN_SC_TRIGGER_NEAREST})
        w.OnCommand(MAKEWPARAM(id, BN_CLICKED));
    CHECK(queue.empty());

    // Use the real Win32 dispatch methods on hidden, unregistered controls.
    // Deliberately omit a worker tick between key and click: the second
    // input must cancel the first even while a native command is waiting.
    w.hToggleHp_ = button(ID_TOGGLE_HP);
    w.hToggleStamina_ = button(ID_TOGGLE_STAMINA);
    w.hToggleFocus_ = button(ID_TOGGLE_FOCUS);
    w.hToggleInvincible_ = button(ID_TOGGLE_INVINCIBLE);
    w.hToggleInvisible_ = button(ID_TOGGLE_INVISIBLE);
    w.hToggleDurability_ = button(ID_TOGGLE_DURABILITY);
    w.hToggleFreeUpgrades_ = button(ID_TOGGLE_FREE_UPGRADES);
    w.snapshot_.connected = true;
    engine.activeAccess = WorldAccess::Coop;
    engine.worldRevision = w.snapshot_.worldRevision;
    auto publish = [&](uint32_t confirmed) {
        LiveSnapshot next = w.snapshot_;
        engine.SampleControls(0x3fu);
        engine.confirmedControls = confirmed;
        engine.CommitSnapshot(next);
        w.PollAllSnapshots();
    };
    publish(0);
    constexpr int keys[] = {HK_LOCK_HP, HK_LOCK_STAMINA, HK_INFINITE_FOCUS,
                            HK_INVINCIBLE, HK_INVISIBLE, HK_INFINITE_DURABILITY};
    constexpr int tiles[] = {ID_TOGGLE_HP, ID_TOGGLE_STAMINA, ID_TOGGLE_FOCUS,
                             ID_TOGGLE_INVINCIBLE, ID_TOGGLE_INVISIBLE, ID_TOGGLE_DURABILITY};
    auto checkTiles = [&](uint32_t active, uint32_t pending) {
        CHECK(queue.empty() && engine.RequestedControls() == active);
        CHECK(w.snapshot_.pendingToggleMask == pending);
        for (int i = 0; i != 6; ++i) {
            const auto& tile = w.buttonMeta_.at(tiles[i]);
            CHECK(tile.active == bool(active & (1u << i)));
            CHECK(tile.pending == bool(pending & (1u << i)));
        }
    };
    for (int i = 0; i != 6; ++i) {
        const uint32_t mask = 1u << i;
        w.OnHotKey(keys[i]);
        checkTiles(mask, mask);
        w.OnCommand(MAKEWPARAM(tiles[i], BN_CLICKED));
        checkTiles(0, 0);
        w.OnCommand(MAKEWPARAM(tiles[i], BN_CLICKED));
        publish(0);
        checkTiles(mask, mask);
        publish(mask);
        checkTiles(mask, 0);
        w.OnHotKey(keys[i]);
        checkTiles(0, 0);
        publish(0);
    }
    w.OnHotKey(HK_LOCK_HP);
    publish(1);
    w.OnHotKey(HK_INVINCIBLE);
    checkTiles(9, 8);
    // An old result arriving after disabling and re-enabling F1 cannot
    // acknowledge the new request. A refill sample must not clear F4 either.
    w.OnHotKey(HK_LOCK_HP);
    w.OnHotKey(HK_LOCK_HP);
    LiveSnapshot late = w.snapshot_;
    engine.CommitSnapshot(late);
    w.PollAllSnapshots();
    checkTiles(9, 9);
    CHECK(engine.SampleControls(7u) == 1u);
    late = w.snapshot_;
    engine.CommitSnapshot(late);
    w.PollAllSnapshots();
    checkTiles(9, 8);
    w.OnHotKey(HK_LOCK_HP);
    checkTiles(8, 8);
    w.OnHotKey(HK_INVINCIBLE);
    checkTiles(0, 0);
    // Check all simultaneous combinations, mixing native hotkeys and clicks.
    // Partial readbacks alternate between odd and even function keys.
    uint32_t previous = 0;
    for (uint32_t pattern = 1; pattern <= 64; ++pattern) {
        const uint32_t active = pattern & 63u;
        const uint32_t delta = active ^ previous;
        for (int i = 0; i != 6; ++i) {
            if (!(delta & (1u << i))) continue;
            if (i % 2) w.OnCommand(MAKEWPARAM(tiles[i], BN_CLICKED));
            else w.OnHotKey(keys[i]);
        }
        checkTiles(active, active & delta);
        for (uint32_t subset : {0x15u, 0x2au, 0x3fu}) {
            publish(active & subset);
            checkTiles(active, active & ~subset);
        }
        previous = active;
    }
    std::puts("PASS: Win32 co-op all 64 combinations, independent pending and confirmed states");
    CHECK(!IsWindowEnabled(w.hToggleFreeUpgrades_));
    w.OnHotKey(HK_FREE_UPGRADES);
    checkTiles(0, 0);
    CHECK(engine.costRequest.load() == decltype(engine.costRequest.load())::None);
    ++engine.worldRevision;
    LiveSnapshot changed = w.snapshot_;
    engine.CommitSnapshot(changed);
    for (int key : keys) w.OnHotKey(key);
    checkTiles(0, 0);
    std::puts("PASS: Win32 co-op F1-F6 keys, tiles, fast cancellation, local confirmation and stale input");
    auto& q = w.snapshot_.qol;
    q = {};
    w.snapshot_.inWorld = true;
    w.hotkeysRegistered_ = true;
    fixtureForeground = w.hwnd_;
    w.OnHotKey(HK_QOL_FIRST);
    CHECK(!engine.qolInfinitePoise.load()); // unavailable
    q.infinitePoiseAvailable = q.ignoreItemReqsAvailable =
        q.forceTornDropsAvailable = q.losslessFishingAvailable =
        q.rareOnlyFishingAvailable = q.instagibAvailable = true;
    // Stale capability flags must not intercept numpad input or arm a toggle in co-op.
    CHECK(!w.WantsNumpad());
    w.OnHotKey(HK_QOL_FIRST);
    w.OnCommand(MAKEWPARAM(ID_QOL_FIRST, BN_CLICKED));
    CHECK(!engine.qolInfinitePoise.load());
    w.ToggleQolIndex(0);
    CHECK(!engine.qolInfinitePoise.load());
    w.QuickGiveFavorite(1803458902118588703LL);
    CHECK(!w.toastSuccess_ && queue.empty());
    trainer::FinleyWorldView::ActionEvent restock;
    restock.kind = trainer::FinleyWorldView::ActionKind::RestockAll;
    w.HandleFinleyAction(restock);
    CHECK(!w.toastSuccess_ && queue.empty());
    engine.activeAccess = WorldAccess::Local;
    ++engine.worldRevision;
    LiveSnapshot local = w.snapshot_;
    local.coopAvailable = false;
    local.realmTime.available = local.realmTime.writable = true;
    local.qol.infinitePoiseAvailable = true;
    engine.CommitSnapshot(local);
    w.PollAllSnapshots();
    CHECK(w.snapshot_.realmWriteAllowed);
    auto runNight = [&](const auto& commands) {
        for (const auto& cmd : commands) {
            if (cmd.id == "tod_night") {
                cmd.action();
                return;
            }
        }
        CHECK(false);
    };
    const auto commands = w.BuildPaletteCommands();
    w.ToggleQolIndex(0);
    CHECK(engine.qolInfinitePoise.load() && w.snapshot_.qol.infinitePoise);
    // An active request must still be cancellable after losing availability.
    local = w.snapshot_;
    local.qol.infinitePoiseAvailable = false;
    engine.CommitSnapshot(local);
    w.PollAllSnapshots();
    w.ToggleQolIndex(0);
    CHECK(!engine.qolInfinitePoise.load() && !w.snapshot_.qol.infinitePoise);
    runNight(commands);
    CHECK(queue.size() == 1 && std::fabs(queue.back().floatVal - 1.f) < 0.001f);
    queue.clear();
    ++engine.worldRevision;
    engine.CommitSnapshot(local);
    w.PollAllSnapshots();
    runNight(commands);
    CHECK(queue.empty());
    engine.running = false;
    DestroyWindow(w.hwnd_);
    w.hwnd_ = nullptr;
    std::puts("PASS: Win32 shortcut controls, stable selection, lost targets and nearest action");
    CheckWorldInputs();
    CheckPresets();
}
