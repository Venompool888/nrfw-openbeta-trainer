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
    trainer::FinleyWorldView world;
    world.UpdateHeroPose(snap);
    CHECK(!world.trench_);
    snap.heroPosX = -142.52f;
    snap.heroPosZ = -1045.08f;
    world.UpdateHeroPose(snap);
    paint(1.31);
    CHECK(world.trench_ && radar.mapCached_ && radar.mapWasTrench_);
    CHECK(std::fabs(radar.mapSide_ * nrfw::kTrenchScale - 3.f) < 0.01f);
    snap.heroPosX = 258;
    snap.heroPosZ = 279;
    world.UpdateHeroPose(snap);
    paint(1.33);
    CHECK(!world.trench_ && radar.mapCached_ && !radar.mapWasTrench_ && GetPixel(dc, 254, 230) == movedTerrain);

    // Force identical left/top/side across Isola Sacra and Black Trench to verify mapWasTrench_ cache invalidation.
    {
        const float uTarget = 0.576f;
        const float vTarget = 0.5f;
        const float isolaRange = 50.0f;
        const float trenchRange = isolaRange * (nrfw::kIsolaMapScale / nrfw::kTrenchScale);
        snap.heroPosX = (uTarget - nrfw::kIsolaMapOffsetU) / nrfw::kIsolaMapScale;
        snap.heroPosZ = (nrfw::kIsolaMapOffsetV - vTarget) / nrfw::kIsolaMapScale;
        ++snap.worldRevision;
        paint(1.335, isolaRange);
        CHECK(radar.mapCached_ && !radar.mapWasTrench_);
        const int prevLeft = radar.mapLeft_;
        const int prevTop = radar.mapTop_;
        const float prevSide = radar.mapSide_;
        const auto isolaPxA = GetPixel(dc, 160, 210);
        const auto isolaPxB = GetPixel(dc, 230, 270);

        snap.heroPosX = 0.0f;
        snap.heroPosZ = nrfw::kTrenchCenterZ;
        ++snap.worldRevision;
        paint(1.34, trenchRange);
        CHECK(radar.mapCached_ && radar.mapWasTrench_);
        CHECK(radar.mapLeft_ == prevLeft && radar.mapTop_ == prevTop && std::fabs(radar.mapSide_ - prevSide) < 0.05f);
        CHECK(GetPixel(dc, 160, 210) != isolaPxA || GetPixel(dc, 230, 270) != isolaPxB);

        snap.heroPosX = (uTarget - nrfw::kIsolaMapOffsetU) / nrfw::kIsolaMapScale;
        snap.heroPosZ = (nrfw::kIsolaMapOffsetV - vTarget) / nrfw::kIsolaMapScale;
        ++snap.worldRevision;
        paint(1.345, isolaRange);
        CHECK(radar.mapCached_ && !radar.mapWasTrench_);
        CHECK(GetPixel(dc, 160, 210) == isolaPxA && GetPixel(dc, 230, 270) == isolaPxB);
        snap.heroPosX = 258;
        snap.heroPosZ = 279;
    }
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

static void CheckIsolaProjection() {
    using namespace nrfw;
    // All intersections of the packed Unity tiles, independent of the fitted landmarks.
    constexpr float xs[] = {-227.f, -10.5f, 206.f, 422.5f, 639.f};
    constexpr float zs[] = {614.f, 397.5f, 181.f, -35.5f, -252.f};
    for (int i = 0; i <= 4; ++i) {
        for (int j = 0; j <= 4; ++j) {
            float u, v, x, z;
            ProjectActiveMap(false, xs[i], zs[j], u, v);
            CHECK(std::fabs(u - i * .25f) < 1e-6f && std::fabs(v - j * .25f) < 1e-6f);
            CHECK(IsMapUvOnSurface(u, v));
            ProjectMapUvToWorld(i * .25f, j * .25f, x, z);
            CHECK(std::fabs(x - xs[i]) < 1e-4f && std::fabs(z - zs[j]) < 1e-4f);
        }
    }
    // The same rampart, dam and tower must track the terrain under zoom and pan.
    trainer::FinleyWorldView view;
    view.mapCanvasRc_ = {0, 0, 1000, 880};
    view.mapZoom_ = 4.5f;
    view.mapPanX_ = .25f;
    view.mapPanY_ = -.075f;
    for (const auto& pin : {std::pair{-21.164383f, 99.86987f}, std::pair{29.08f, 139.49f}, std::pair{61.71f, 89.66f}}) {
        int sx, sy;
        view.WorldToMapScreen(pin.first, pin.second, sx, sy);
        CHECK(std::fabs(sx - (500 + 4500 * ((pin.first + 227.) / 866 - .25))) <= .51);
        CHECK(std::fabs(sy - (440 + 4500 * ((614. - pin.second) / 866 - .575))) <= .51);
    }
    // StretchBlt rounds the destination out to (-576, -1801)..(3427, 2202).
    // Pins must use those exact edges even for fractional pan and zoom.
    view.mapCanvasRc_ = {0, 0, 931, 881};
    view.mapZoom_ = 4002.f / 931;
    view.mapPanX_ = .24f;
    view.mapPanY_ = -.06f;
    int sx, sy;
    view.WorldToMapScreen(-21.164383f, 99.86987f, sx, sy);
    CHECK(sx == 375 && sy == 576);
    std::puts("PASS: Isola Sacra Unity tile grid, inverse coordinates and zoomed Ramparts pins");
}

static void CheckBlackTrenchCatalogAndWorldView() {
    using namespace nrfw;
    // Exact Unity sewer_ortho anchor calibration checks
    float u = 0.0f, v = 0.0f;
    ProjectActiveMap(true, -38.0f, kTrenchCenterZ, u, v);
    CHECK(std::fabs(u - 0.5f) < 1e-4f && std::fabs(v - 0.5f) < 1e-4f);
    ProjectActiveMap(true, -288.0f, kTrenchCenterZ + 200.0f, u, v);
    CHECK(std::fabs(u - 0.0f) < 1e-4f && std::fabs(v - 0.1f) < 1e-4f);
    ProjectActiveMap(true, 212.0f, kTrenchCenterZ - 200.0f, u, v);
    CHECK(std::fabs(u - 1.0f) < 1e-4f && std::fabs(v - 0.9f) < 1e-4f);

    // Every Black Trench / Wine Cellar catalog shortcut must pass InBlackTrench and project inside [0,1]x[0.1,0.9].
    size_t scCount = 0;
    const auto* scCat = GetShortcutCatalog(&scCount);
    CHECK(scCat && scCount > 0);
    int trenchShortcuts = 0;
    for (size_t i = 0; i < scCount; ++i) {
        const auto& e = scCat[i];
        const bool namedTrench = e.zoneEn && std::wcsstr(e.zoneEn, L"Black Trench") != nullptr;
        CHECK(InBlackTrench(e.x, e.z) == namedTrench);
        if (namedTrench) {
            ++trenchShortcuts;
            ProjectActiveMap(true, e.x, e.z, u, v);
            CHECK(u >= 0.0f && u <= 1.0f && v >= 0.1f && v <= 0.9f);
        }
    }
    CHECK(trenchShortcuts >= 28);

    // All 4 Black Trench whispers + Finley spot #6 must match InBlackTrench and project cleanly.
    size_t wCount = 0;
    const auto* whispers = GetWhispers(&wCount);
    int trenchWhispers = 0;
    for (size_t i = 0; i < wCount; ++i) {
        const auto& w = whispers[i];
        const bool namedTrench = w.regionEn && std::wcsstr(w.regionEn, L"Black Trench") != nullptr;
        CHECK(InBlackTrench(w.x, w.z) == namedTrench);
        if (namedTrench) {
            ++trenchWhispers;
            ProjectActiveMap(true, w.x, w.z, u, v);
            CHECK(u >= 0.0f && u <= 1.0f && v >= 0.1f && v <= 0.9f);
            CHECK(OnActiveMap(true, w) && !OnActiveMap(false, w));
        }
    }
    CHECK(trenchWhispers == 4);

    size_t fCount = 0;
    const auto* spots = GetFinleySpots(&fCount);
    CHECK(spots && fCount >= 7);
    for (size_t i = 0; i < fCount; ++i) {
        const bool expectTrench = (i == 6);
        CHECK(InBlackTrench(spots[i].x, spots[i].z) == expectTrench);
        if (expectTrench) {
            ProjectActiveMap(true, spots[i].x, spots[i].z, u, v);
            CHECK(u >= 0.0f && u <= 1.0f && v >= 0.1f && v <= 0.9f);
            CHECK(OnActiveMap(true, spots[i]) && !OnActiveMap(false, spots[i]));
        }
    }

    // Exercise FinleyWorldView enter/exit Black Trench, manual toggle, inset strip restoration & negative Whisper ID chips.
    trainer::AssetLoader assets;
    CHECK(assets.Initialize(GetModuleHandleW(nullptr), kAssetPakResourceId));
    CHECK(assets.GetSprite(GetUiSpriteAssetIndex(UiSprite::MapBlackTrench)));
    trainer::theme::FontSet fonts;
    fonts.CreateForDpi(96);
    HDC screen = GetDC(nullptr);
    HDC dc = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, 1200, 760);
    ReleaseDC(nullptr, screen);
    auto old = SelectObject(dc, bmp);
    CHECK(dc && bmp && old);

    trainer::FinleyWorldView view;
    view.SetBounds({0, 0, 1200, 760});
    LiveSnapshot snap = BuildDemoSnapshot(0, false);
    snap.inWorld = snap.heroPosValid = true;
    snap.heroPosX = 225.59f;
    snap.heroPosZ = 150.72f;
    view.UpdateHeroPose(snap);
    view.Paint(dc, snap, 0.0, false, 96, fonts, assets);
    CHECK(!view.trench_ && view.mapCacheValid_ && !view.mapCacheTrench_);
    const LONG surfaceMapBottom = view.mapCanvasRc_.bottom;
    auto hasHitKind = [&](trainer::FinleyWorldView::HitRect::Kind k) {
        for (const auto& h : view.rightHits_) if (h.kind == k) return true;
        return false;
    };
    CHECK(hasHitKind(trainer::FinleyWorldView::HitRect::InsetChip));
    CHECK(hasHitKind(trainer::FinleyWorldView::HitRect::MapToggleTrench));

    // Click a negative-ID Black Trench Whisper inset chip (-278905769 Fungal Shrine) -> must switch to Trench & select whisper!
    RECT fungalChipRc{};
    for (const auto& h : view.rightHits_) {
        if (h.kind == trainer::FinleyWorldView::HitRect::InsetChip && h.id == -278905769) {
            fungalChipRc = h.rc;
            break;
        }
    }
    CHECK(fungalChipRc.right > fungalChipRc.left);
    view.OnLButtonDown((fungalChipRc.left + fungalChipRc.right) / 2, (fungalChipRc.top + fungalChipRc.bottom) / 2, snap, false);
    CHECK(view.trench_ && view.selectedWhisperId_ == -278905769 && !view.mapCacheValid_);
    for (int i = 0; i < 60 && view.IsMapMotionActive(); ++i) {
        bool mapDirty = false, offersDirty = false;
        view.StepAnimation(0.05f, mapDirty, offersDirty);
    }
    view.Paint(dc, snap, 0.1, false, 96, fonts, assets);
    CHECK(view.mapCacheValid_ && view.mapCacheTrench_);
    CHECK(view.mapCanvasRc_.bottom > surfaceMapBottom);
    CHECK(!hasHitKind(trainer::FinleyWorldView::HitRect::InsetChip));

    // Toggle back to Isola Sacra via toolbar MapToggleTrench button -> inset strip must restore cleanly.
    RECT toggleRc{};
    for (const auto& h : view.rightHits_) {
        if (h.kind == trainer::FinleyWorldView::HitRect::MapToggleTrench) {
            toggleRc = h.rc;
            break;
        }
    }
    CHECK(toggleRc.right > toggleRc.left);
    view.OnLButtonDown((toggleRc.left + toggleRc.right) / 2, (toggleRc.top + toggleRc.bottom) / 2, snap, false);
    CHECK(!view.trench_ && !view.mapCacheValid_);
    view.Paint(dc, snap, 0.2, false, 96, fonts, assets);
    CHECK(view.mapCacheValid_ && !view.mapCacheTrench_);
    CHECK(view.mapCanvasRc_.bottom == surfaceMapBottom);
    CHECK(hasHitKind(trainer::FinleyWorldView::HitRect::InsetChip));

    // Hero physically enters Black Trench -> auto-switches even after previous manual override.
    snap.heroPosX = -142.52f;
    snap.heroPosZ = -1045.08f;
    view.UpdateHeroPose(snap);
    CHECK(view.trench_ && !view.mapCacheValid_ && view.hoveredPinIdx_ == -1);
    view.Paint(dc, snap, 0.3, false, 96, fonts, assets);
    CHECK(view.mapCacheValid_ && view.mapCacheTrench_ && view.mapCanvasRc_.bottom > surfaceMapBottom);

    // Leaving world resets cleanly back to Isola Sacra.
    snap.inWorld = false;
    snap.heroPosValid = false;
    view.UpdateHeroPose(snap);
    CHECK(!view.trench_ && !view.mapCacheValid_);

    SelectObject(dc, old);
    DeleteObject(bmp);
    DeleteDC(dc);
    fonts.Destroy();
    std::puts("PASS: Black Trench catalog bounds, Unity ortho projection, FinleyWorldView map switch & inset restoration");
}

static void CheckWeatherStrip(trainer::AssetLoader& assets) {
    using View = trainer::FinleyWorldView;
    using Hit = View::HitRect;
    using Action = View::ActionKind;
    using namespace trainer::theme;
    View view;
    FontSet fonts;
    HDC screen = GetDC(nullptr);
    HDC dc = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, Scale(988, 240), Scale(300, 240));
    ReleaseDC(nullptr, screen);
    auto old = SelectObject(dc, bmp);
    CHECK(dc && bmp && old);
    nrfw::LiveSnapshot snap{};
    snap.inWorld = snap.realmTime.available = snap.realmTime.writable = true;
    for (UINT dpi : {96u, 120u, 144u, 240u}) {
        auto S = [dpi](int px) { return Scale(px, dpi); };
        fonts.CreateForDpi(dpi);
        view.SetBounds({0, 0, S(988), S(300)});
        for (bool en : {false, true}) {
            auto paint = [&] { view.Paint(dc, snap, 0, en, dpi, fonts, assets, nullptr, 0, true); };
            auto click = [&](RECT rc) {
                return view.OnLButtonDown((rc.left + rc.right) / 2, (rc.top + rc.bottom) / 2, snap, en);
            };
            snap.realmWriteAllowed = snap.weather.available = snap.weather.writable = true;
            snap.weather.dynamicEnabled = false;
            snap.weather.presetId = 6;
            paint();
            RECT cells[8]{};
            for (const auto& h : view.stripHits_) {
                if (h.kind != Hit::WeatherAuto && h.kind != Hit::WeatherChip) continue;
                CHECK(h.kind == Hit::WeatherAuto ? h.id == 0 : h.id >= 1 && h.id <= 7);
                CHECK(IsRectEmpty(&cells[h.id]) && !IsRectEmpty(&h.rc));
                cells[h.id] = h.rc;
                CHECK(h.rc.right < view.GetPlagueCardRect().left);
                CHECK(h.rc.top >= S(300) - S(74) && h.rc.bottom <= S(300));
                for (const auto& other : view.stripHits_) {
                    RECT overlap{};
                    CHECK(&other == &h || !IntersectRect(&overlap, &h.rc, &other.rc));
                }
            }
            for (int id = 0; id <= 7; ++id) {
                CHECK(!IsRectEmpty(&cells[id]));
                const auto ev = click(cells[id]);
                if (id == 0) CHECK(ev.kind == Action::ToggleDynamicWeather && ev.boolVal);
                else CHECK(ev.kind == Action::SetWeatherPreset && ev.intVal == id);
            }
            for (int id : {3, 6, 7}) {
                const auto& label = nrfw::kWeatherPresets[id];
                CHECK(cells[id].right - cells[id].left >= View::MeasureTextWidth(dc, en ? label.en : label.zh, fonts.smallBold) + S(4));
            }
            auto highlighted = [&](int id) { return GetPixel(dc, cells[id].left + S(9), cells[id].top + S(3)) == kAccentGoldDim; };
            CHECK(highlighted(6) && !highlighted(7));
            snap.weather.presetId = 7;
            snap.weather.dynamicEnabled = true;
            paint();
            CHECK(!highlighted(6) && highlighted(7));
            const auto freeze = click(cells[0]);
            CHECK(freeze.kind == Action::ToggleDynamicWeather && !freeze.boolVal);
            snap.weather.presetId = 0;
            paint();
            for (int id = 1; id <= 7; ++id) CHECK(!highlighted(id));
            // A click can race the repaint after changing realms or losing weather access.
            for (bool* gate : {&snap.realmWriteAllowed, &snap.weather.writable, &snap.weather.available}) {
                *gate = false;
                for (const auto& cell : cells) CHECK(click(cell).kind == Action::None);
                paint();
                for (const auto& h : view.stripHits_) CHECK(h.kind != Hit::WeatherAuto && h.kind != Hit::WeatherChip);
                *gate = true;
                paint();
            }
        }
    }
    SelectObject(dc, old);
    DeleteObject(bmp);
    DeleteDC(dc);
    fonts.Destroy();
    std::puts("PASS: bilingual weather strip, preset selection, dynamic toggle and read-only gating at 96-240 DPI");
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
    local.weather.available = local.weather.writable = true;
    local.qol.infinitePoiseAvailable = true;
    engine.CommitSnapshot(local);
    w.PollAllSnapshots();
    CHECK(w.snapshot_.realmWriteAllowed);
    auto runPalette = [&](const auto& commands, const char* id) {
        for (const auto& cmd : commands) {
            if (cmd.id == id) {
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
    runPalette(commands, "tod_night");
    CHECK(queue.size() == 1 && std::fabs(queue.back().floatVal - 1.f) < 0.001f);
    queue.clear();
    const char* weatherKeys[] = {"wx_auto", "wx_clear", "wx_rain", "wx_storm", "wx_fog", "wx_plague", "wx_snow", "wx_heavy_rain"};
    for (int id = 0; id <= 7; ++id) {
        runPalette(commands, weatherKeys[id]);
        CHECK(queue.size() == 1 && queue.back().type == TrainerCommand::Type::SetWeatherPreset && queue.back().value == id);
        queue.clear();
    }
    w.snapshot_.weather.writable = false;
    for (const auto& cmd : w.BuildPaletteCommands()) CHECK(cmd.id.find("wx_") != 0);
    runPalette(commands, "wx_snow");
    CHECK(queue.empty());
    ++engine.worldRevision;
    engine.CommitSnapshot(local);
    w.PollAllSnapshots();
    runPalette(commands, "tod_night");
    runPalette(commands, "wx_heavy_rain");
    CHECK(queue.empty());
    engine.running = false;
    DestroyWindow(w.hwnd_);
    w.hwnd_ = nullptr;
    std::puts("PASS: Win32 shortcut controls, stable selection, lost targets and nearest action");
    CheckWorldInputs();
    CheckIsolaProjection();
    CheckBlackTrenchCatalogAndWorldView();
    CheckPresets();

    // Verify Pestilence Cleanse button hit-rect, gating, and CoreSubTab::Rates zero-overlap layout at 100%/125%/150% DPI.
    {
        auto rectsOverlap = [](const RECT& a, const RECT& b) {
            return a.left < b.right && a.right > b.left && a.top < b.bottom && a.bottom > b.top;
        };
        for (UINT dpi : { 96u, 120u, 144u }) {
            MoonKnightVenompoolTrainerWindow rw;
            rw.hInst_ = GetModuleHandleW(nullptr);
            rw.dpi_ = dpi;
            rw.hwnd_ = CreateWindowW(L"STATIC", L"RatesDPI", WS_POPUP, 0, 0,
                                     rw.S(kMinClientW), rw.S(kMinClientH),
                                     nullptr, nullptr, rw.hInst_, nullptr);
            CHECK(rw.hwnd_);
            rw.LayoutControls();
            rw.hInvGrid_ = CreateWindowW(L"STATIC", L"", WS_CHILD, 0, 0, rw.S(460), rw.S(520),
                                         rw.hwnd_, nullptr, rw.hInst_, nullptr);
            CHECK(rw.hInvGrid_);
            rw.snapshot_.inWorld = true;
            rw.snapshot_.activeHandIndex = 1;
            rw.snapshot_.activeOffhandIndex = 2;
            auto worn = std::make_shared<std::vector<BagItemSnapshot>>();
            for (int slot : {26, 9, 10, 7, 0, 3, 14, 28, 33}) {
                BagItemSnapshot item{};
                item.itemRef = {slot + 1, 1};
                item.equipped = true;
                item.equipSlotIndex = slot;
                worn->push_back(item);
            }
            rw.snapshot_.bagItems = SharedBagList(worn);
            rw.RebuildBagFilter();
            CHECK(rw.filteredBagIndices_.size() == 15);
            CHECK(rw.filteredBagIndices_[0] == 2 && rw.filteredBagIndices_[1] == 3);
            CHECK(rw.filteredBagIndices_[2] == 4 && rw.filteredBagIndices_[5] == 5);
            CHECK(rw.filteredBagIndices_[8] == 6 && rw.filteredBagIndices_[9] == 7 && rw.filteredBagIndices_[14] == 8);
            CHECK(rw.selectedBagRef_ == (*worn)[2].itemRef);
            RECT prev{};
            for (int cell = 0; cell < 15; ++cell) {
                const auto tile = rw.CalcGridTileRect(cell, rw.S(460));
                const bool newRow = cell == 2 || cell == 4 || cell == 6 || cell == 9 || cell == 12;
                if (cell) CHECK(newRow ? tile.top > prev.bottom : tile.left > prev.right && tile.top == prev.top);
                CHECK(tile.bottom < rw.S(520));
                const int hit = rw.HitTestGridTile((tile.left + tile.right) / 2, (tile.top + tile.bottom) / 2);
                CHECK(hit == (rw.filteredBagIndices_[cell] == rw.kEmptyCell ? -1 : cell));
                prev = tile;
            }
            rw.snapshot_.activeHandIndex = 0;
            rw.RebuildBagFilter();
            CHECK(rw.selectedBagRef_ == (*worn)[1].itemRef);
            // Filter by equipped instance, never by model GUID. Hand slots
            // outside the current set, armour, rings and tools are all worn.
            auto copies = std::make_shared<std::vector<BagItemSnapshot>>(*worn);
            (*copies)[1].itemGuid = (*copies)[2].itemGuid = 231897934933291761LL;
            (*copies)[4].itemGuid = 244517363719738688LL;
            (*copies)[6].itemGuid = 794941576187610883LL;
            (*copies)[7].itemGuid = 4053533255464092146LL;
            auto spare = (*copies)[1];
            spare.itemRef = {55, 1};
            spare.equipped = false;
            spare.equipSlotIndex = -1;
            copies->push_back(spare);
            rw.snapshot_.bagItems = SharedBagList(copies);
            rw.bagFilterTab_ = BagFilterTab::Gear;
            rw.RebuildBagFilter();
            CHECK(rw.filteredBagIndices_.size() == 1 && rw.filteredBagIndices_[0] == copies->size() - 1);
            CHECK(rw.selectedBagRef_ == spare.itemRef);
            rw.snapshot_.bagItems = SharedBagList(worn);
            rw.RebuildBagFilter();
            CHECK(rw.filteredBagIndices_.empty() && !rw.selectedBagRef_.Valid());
            rw.bagFilterTab_ = BagFilterTab::Worn;
            rw.snapshot_.bagItems = {};
            rw.RebuildBagFilter();
            CHECK(!rw.selectedBagRef_.Valid());
            for (int i = 0; i < 3; ++i) {
                const auto& rr = rw.layout_.rateRows_[static_cast<size_t>(i)];
                CHECK(rr.cardRc.right > rr.cardRc.left && rr.cardRc.bottom > rr.cardRc.top);
                CHECK(rr.cardRc.bottom <= rw.layout_.parryRowRc.top - rw.S(6));
                CHECK(!rectsOverlap(rr.titleRc, rr.badgeRc));
                CHECK(!rectsOverlap(rr.badgeRc, rr.valueRc));
                CHECK(!rectsOverlap(rr.sliderRc, rr.chipRcs[0]));
                CHECK(rr.titleRc.bottom <= rr.sliderRc.top);
                for (int ci = 0; ci < 4; ++ci) {
                    CHECK(rr.chipRcs[static_cast<size_t>(ci)].right <= rr.chipRcs[static_cast<size_t>(ci + 1)].left);
                }
                if (i > 0) {
                    CHECK(rw.layout_.rateRows_[static_cast<size_t>(i - 1)].cardRc.bottom <= rr.cardRc.top);
                }
            }
            // Verify clamping math also guarantees zero overlap when protoBarH trims vertical budget at kMinClientH
            {
                const int normalAvail = rw.layout_.parryRowRc.top - rw.layout_.rateRows_[0].cardRc.top - rw.S(6);
                const int protoAvail = std::max(rw.S(96), normalAvail - rw.S(34));
                const int rGap = (protoAvail < rw.S(156)) ? rw.S(3) : rw.S(5);
                const int rH = std::min(rw.S(78), std::max(rw.S(1), (protoAvail - 2 * rGap) / 3));
                CHECK(3 * rH + 2 * rGap <= protoAvail);
            }
            DestroyWindow(rw.hwnd_);
            rw.hwnd_ = nullptr;
        }

        // Pestilence Cleanse hit-rect, co-op vs solo/RiskAll gating, and 1020x720 World Control Strip crowding checks
        trainer::AssetLoader assets;
        CHECK(assets.Initialize(GetModuleHandleW(nullptr), kAssetPakResourceId));
        CheckWeatherStrip(assets);
        trainer::theme::FontSet fonts;
        fonts.CreateForDpi(96);
        HDC screen = GetDC(nullptr);
        HDC dc = CreateCompatibleDC(screen);
        HBITMAP bmp = CreateCompatibleBitmap(screen, 1020, 720);
        ReleaseDC(nullptr, screen);
        auto old = SelectObject(dc, bmp);
        CHECK(dc && bmp && old);

        trainer::FinleyWorldView view;
        view.SetBounds({ 0, 0, 988, 574 });
        LiveSnapshot ps = BuildDemoSnapshot(0, false);
        ps.realmWriteAllowed = false;
        ps.pestilence.outbreakActive = true;
        ps.pestilence.activeOutbreakCount = 10;
        ps.pestilence.globalPlagueLevel = 10;
        ps.pestilence.cleanseAvailable = true;
        view.Paint(dc, ps, 0.0, false, 96, fonts, assets);
        const RECT cRc = view.GetCleansePestilenceRect();
        CHECK(cRc.right > cRc.left && cRc.bottom > cRc.top);
        const int cx = (cRc.left + cRc.right) / 2;
        const int cy = (cRc.top + cRc.bottom) / 2;
        CHECK(view.OnLButtonDown(cx, cy, ps, false).kind == trainer::FinleyWorldView::ActionKind::None);
        // ZH minimum-width layout assertions (Danos readable width, Plague badge containment, Trench button width)
        {
            const RECT dRc = view.GetDanosBoxRect();
            const RECT pRc = view.GetPlagueCardRect();
            const RECT obRc = view.GetPlagueOutbreakBadgeRect();
            const RECT trRc = view.GetTrenchToggleRect();
            CHECK(dRc.right - dRc.left >= 150);
            CHECK(pRc.right < dRc.left);
            CHECK(obRc.left >= pRc.left && obRc.right <= pRc.right);
            CHECK(obRc.top >= pRc.top && obRc.bottom <= pRc.bottom);
            CHECK(trRc.right - trRc.left == 58);
        }

        ps.realmWriteAllowed = true;
        view.Paint(dc, ps, 0.1, true, 96, fonts, assets);
        CHECK(view.OnLButtonDown(cx, cy, ps, true).kind == trainer::FinleyWorldView::ActionKind::CleansePestilence);
        // EN minimum-width layout assertions ("Outbreak ×10" unclipped, Danos roomy, "Trench" button 64px)
        {
            const RECT dRc = view.GetDanosBoxRect();
            const RECT pRc = view.GetPlagueCardRect();
            const RECT obRc = view.GetPlagueOutbreakBadgeRect();
            const RECT trRc = view.GetTrenchToggleRect();
            CHECK(dRc.right - dRc.left >= 150);
            CHECK(pRc.right < dRc.left);
            CHECK(obRc.left >= pRc.left && obRc.right <= pRc.right);
            CHECK(obRc.right - obRc.left >= 82);
            CHECK(trRc.right - trRc.left == 64);
        }

        // Engine queue check for CleansePestilence & co-op personal vs realm rate multipliers
        MoonKnightVenompoolTrainerWindow cw;
        cw.hwnd_ = CreateWindowW(L"STATIC", L"CleanseCheck", WS_POPUP, 0, 0, 400, 300,
                                 nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        CHECK(cw.hwnd_);
        auto& eng = *cw.moonknightEngine_.impl_;
        eng.running = true;
        eng.activeAccess = WorldAccess::Coop;
        eng.worldRevision = eng.writableRevision = 77;
        eng.realmRevision = 0;
        LiveSnapshot cs{};
        cs.connected = cs.inWorld = cs.writeAllowed = cs.coopAvailable = true;
        cs.realmWriteAllowed = false;
        cs.worldRevision = 77;
        cs.qol.gatherDropAvailable = true;
        cs.qol.expMultiplierAvailable = true;
        cs.qol.insightMultiplierAvailable = true;
        cs.pestilence.cleanseAvailable = true;
        eng.CommitSnapshot(cs);
        cw.snapshot_ = cs;
        cw.CommitRateMultiplier(0, 5.0f, false);
        CHECK(eng.qolGatherDropMult.load() == 1); // blocked in co-op default
        cw.CommitRateMultiplier(1, 3.5f, false);
        CHECK(std::fabs(eng.qolExpMult.load() - 3.5f) < 0.01f); // personal allowed in co-op
        cw.CommitRateMultiplier(2, 4.0f, false);
        CHECK(std::fabs(eng.qolInsightMult.load() - 4.0f) < 0.01f); // personal allowed in co-op

        trainer::FinleyWorldView::ActionEvent cleanseEv;
        cleanseEv.kind = trainer::FinleyWorldView::ActionKind::CleansePestilence;
        eng.commandQueue.clear();
        cw.HandleFinleyAction(cleanseEv);
        CHECK(eng.commandQueue.empty()); // blocked in co-op default

        eng.activeAccess = WorldAccess::Local;
        eng.realmRevision = 77;
        cs.coopAvailable = false;
        cs.realmWriteAllowed = true;
        eng.CommitSnapshot(cs);
        cw.snapshot_ = cs;
        cw.CommitRateMultiplier(0, 5.0f, false);
        CHECK(eng.qolGatherDropMult.load() == 5);
        cw.layout_.rateRows_[1].trackRc = {0, 0, 1000, 8};
        CHECK(cw.RateValFromClientX(1, 27) == 1.25f);
        for (int k = 20; k <= 200; ++k) {
            const float value = k / 20.0f;
            CHECK(SnapProgressionMultiplier(value) == value);
            CHECK(cw.FormatRateValue(1, value).size() == (k == 200 ? 5u : 4u));
        }
        cw.CommitRateMultiplier(1, 1.03f, false);
        CHECK(eng.qolExpMult.load() == 1.05f);
        CHECK(cw.FormatRateValue(1, SnapProgressionMultiplier(1.01)) == L"1.00");
        CHECK(cw.FormatRateValue(1, SnapProgressionMultiplier(2.38)) == L"2.40");
        HWND rateEdit = cw.hRateEdits_[2] = CreateWindowW(L"EDIT", L"2.37", WS_CHILD, 0, 0, 80, 20,
                                                           cw.hwnd_, nullptr, GetModuleHandleW(nullptr), nullptr);
        CHECK(rateEdit);
        SendMessageW(rateEdit, EM_SETMODIFY, TRUE, 0);
        cw.OnCommand(MAKEWPARAM(ID_BTN_RATE_COMMIT_FIRST + 2, BN_CLICKED));
        CHECK(eng.qolInsightMult.load() == 2.35f);
        SetWindowTextW(rateEdit, L"4.99");
        SendMessageW(rateEdit, EM_SETMODIFY, TRUE, 0);
        cw.OnCommand(MAKEWPARAM(ID_BTN_RATE_CANCEL_FIRST + 2, BN_CLICKED));
        CHECK(eng.qolInsightMult.load() == 2.35f);
        cw.HandleFinleyAction(cleanseEv);
        CHECK(eng.commandQueue.size() == 1 && eng.commandQueue.back().type == TrainerCommand::Type::CleansePestilence);
        eng.running = false;
        DestroyWindow(cw.hwnd_);
        cw.hwnd_ = nullptr;

        SelectObject(dc, old);
        DeleteObject(bmp);
        DeleteDC(dc);
        fonts.Destroy();
        std::puts("PASS: Win32 Rates 100%/125%/150% DPI zero-overlap layout, co-op personal/realm rate gating & Pestilence Cleanse");
    }
}
