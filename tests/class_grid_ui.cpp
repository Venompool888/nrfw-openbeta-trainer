// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% FREE / NOT FOR SALE. See LICENSE and NOTICE.
// Exercise the native class controls without starting the game worker.
#include "../src/memory_engine.cpp"
#include "../src/ui_main.cpp"
#include <cstdlib>
#include <set>

#define CHECK(test) do { if (!(test)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); std::exit(1); } } while (false)

static LRESULT CALLBACK ForwardCommand(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR ref) {
    if (msg == WM_COMMAND) {
        reinterpret_cast<MoonKnightVenompoolTrainerWindow*>(ref)->OnCommand(wp);
        return 0;
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

// Check the actual text drawn below the name, including on unselected tiles.
static void CheckInsightLabels(MoonKnightVenompoolTrainerWindow& w) {
    w.dpi_ = 96;
    w.venompoolFonts_.CreateForDpi(w.dpi_);
    CHECK(MoveWindow(w.hwnd_, 0, 0, kDefaultClientW, kDefaultClientH, FALSE));
    w.LayoutControls();
    HDC screen = GetDC(nullptr);
    HDC dc = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, 128, 160);
    ReleaseDC(nullptr, screen);
    CHECK(dc && bitmap);
    HGDIOBJ old = SelectObject(dc, bitmap);
    enum Ink { None, Orange, Blue };
    auto check = [&](int id, int current, Ink expected, bool valid = true) {
        size_t i = 0;
        while (i < kPlayableClassCount && GridClass(i).classId != id) ++i;
        CHECK(i < kPlayableClassCount);
        w.snapshot_.classInsights[id] = {id, valid, true, current, 747};
        const auto& tile = w.layout_.classTiles[i];
        const int width = tile.right - tile.left, height = tile.bottom - tile.top;
        CHECK(width <= 128 && height <= 160);
        w.DrawClassTile(dc, i, width, height, 0, false, false);
        int orange = 0, blue = 0;
        for (int y = height - 24; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const auto pixel = GetPixel(dc, x, y);
                const int r = GetRValue(pixel), g = GetGValue(pixel), b = GetBValue(pixel);
                if (r > 190 && g < 140 && b < 100) ++orange;
                if (r < 140 && g > 150 && b > 190) ++blue;
            }
        }
        CHECK((orange > 2) == (expected == Orange));
        CHECK((blue > 2) == (expected == Blue));
    };
    w.snapshot_.inWorld = true;
    w.snapshot_.activeClassId = 40;
    w.OnCommand(MAKEWPARAM(ID_BTN_SELECT_ACTIVE, BN_CLICKED));
    CHECK(w.GetSelectedClassId() == 40);
    check(10, 78, Orange);
    check(34, 178, Blue);
    check(40, 197, Blue);
    check(9, 52, Orange);
    check(40, 99, Orange);
    check(40, 100, Blue);
    check(40, 0, None);
    check(40, 197, None, false);
    w.snapshot_.inWorld = false;
    check(40, 197, None);
    SelectObject(dc, old);
    DeleteObject(bitmap);
    DeleteDC(dc);
}

#include "forge_ui.hpp"

int main() {
    MoonKnightVenompoolTrainerWindow w;
    w.hInst_ = GetModuleHandleW(nullptr);
    w.hwnd_ = CreateWindowW(L"STATIC", L"Class grid", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, w.hInst_, nullptr);
    CHECK(w.hwnd_ && SetWindowSubclass(w.hwnd_, ForwardCommand, 1, reinterpret_cast<DWORD_PTR>(&w)));
    CHECK(w.moonknightAssets_.Initialize(w.hInst_, nrfw::kAssetPakResourceId));
    w.snapshot_ = nrfw::BuildDemoSnapshot(0, false);
    w.CreateClassTiles();
    w.hBtnActiveMax_ = w.CreateCustomButton(w.hwnd_, ID_BTN_ACTIVE_MAX, L"Max", ButtonStyle::Normal);
    w.hEditClassInsight_ = w.CreateDarkEdit(w.hwnd_, ID_EDIT_CLASS_INSIGHT, L"", ID_BTN_CLASS_SET, true, 6);
    w.hBtnGiveItem_ = w.CreateCustomButton(w.hwnd_, ID_BTN_GIVE_ITEM, L"Give", ButtonStyle::PrimaryGold);
    w.hBtnTransformItem_ = w.CreateCustomButton(w.hwnd_, ID_BTN_TRANSFORM_ITEM, L"Replace", ButtonStyle::Normal);
    w.hBtnItemRepair_ = w.CreateCustomButton(w.hwnd_, ID_BTN_ITEM_REPAIR, L"Repair All", ButtonStyle::Normal);
    w.hBtnOpenForge_ = w.CreateCustomButton(w.hwnd_, ID_BTN_OPEN_FORGE, L"Forge", ButtonStyle::AccentTonal);
    w.hBtnUnlockRecipes_ = w.CreateCustomButton(w.hwnd_, ID_BTN_UNLOCK_RECIPES, L"Recipes", ButtonStyle::AccentTonal);

    const int rows[4][6] = {
        { 4, 24, 17, 10, 15, 8 }, { 31, 22, 11, 2, 34, 40 },
        { 37, 21, 30, 3, 25, 7 }, { 12, 1, 27, 29, 16, 9 }
    };
    std::set<int> portraits;
    for (auto dpi : {72, 96, 120, 144, 192, 240}) {
        w.dpi_ = dpi;
        for (SIZE size : {SIZE{kMinClientW, kMinClientH}, SIZE{1020, 766}, SIZE{kDefaultClientW, kDefaultClientH}, SIZE{1651, 923}}) {
            CHECK(MoveWindow(w.hwnd_, 0, 0, w.S(size.cx), w.S(size.cy), FALSE));
            w.LayoutControls();
            const auto& layout = w.layout_;
            // Keep the first row below each painted divider, including in compact mode.
            CHECK(layout.hpBarTrack.top >= layout.vitalsCard.top + w.S(40));
            CHECK(layout.focusBarTrack.bottom + w.S(6) <= layout.vitalsCard.bottom);
            CHECK(layout.levelHeaderRc.top >= layout.levelCard.top + w.S(40));
            CHECK(layout.cerimHeaderRc.top == layout.levelHeaderRc.top);
            CHECK(layout.cerimDivider.bottom < layout.levelNoteRc.top);
            RECT maxButton{};
            CHECK(GetWindowRect(w.hBtnActiveMax_, &maxButton));
            MapWindowPoints(nullptr, w.hwnd_, reinterpret_cast<POINT*>(&maxButton), 2);
            const auto& banner = layout.activeBanner;
            CHECK(maxButton.right <= banner.right - (banner.right - banner.left) / 20);
            CHECK(layout.activeEditFrame.left >= banner.left + w.S(210));
            CHECK(layout.invPanel.right <= layout.rightDetailCard.left);
            CHECK(layout.catListFrame.bottom - layout.catListFrame.top >= w.S(80));
            CHECK(layout.catListFrame.bottom <= layout.favBarRc.top);
            CHECK(layout.favBarRc.bottom <= layout.giveCountFrame.top);
            CHECK(layout.giveCountFrame.bottom <= layout.selectedSlotBarRc.top);
            for (HWND button : {w.hBtnGiveItem_, w.hBtnTransformItem_}) {
                RECT bounds{};
                CHECK(GetWindowRect(button, &bounds));
                MapWindowPoints(nullptr, w.hwnd_, reinterpret_cast<POINT*>(&bounds), 2);
                CHECK(bounds.top >= layout.selectedSlotBarRc.top && bounds.bottom <= layout.selectedSlotBarRc.bottom);
                CHECK(bounds.right <= layout.selectedSlotBarRc.right);
            }
            for (HWND button : {w.hBtnItemRepair_, w.hBtnUnlockRecipes_}) {
                RECT bounds{};
                CHECK(GetWindowRect(button, &bounds));
                MapWindowPoints(nullptr, w.hwnd_, reinterpret_cast<POINT*>(&bounds), 2);
                CHECK(layout.invGridFrame.bottom < bounds.top);
                CHECK(bounds.bottom <= layout.invPanel.bottom);
            }
            CHECK(layout.levelCard.bottom <= layout.insightsCard.bottom);
            CHECK(layout.levelNoteRc.bottom <= layout.levelCard.bottom);
            CHECK(layout.classBoard.right <= layout.classDetails.left);
            CHECK(layout.classDetails.bottom < layout.classEditFrame.top);
            CHECK(layout.classBoard.top > layout.activeBanner.bottom);
            for (size_t i = 0; i < kPlayableClassCount; ++i) {
                RECT tile{};
                CHECK(GetWindowRect(w.hClassTiles_[i], &tile));
                MapWindowPoints(nullptr, w.hwnd_, reinterpret_cast<POINT*>(&tile), 2);
                CHECK(EqualRect(&tile, &layout.classTiles[i]));
                CHECK(tile.right <= layout.classBoard.right && tile.bottom <= layout.classBoard.bottom);
                CHECK(tile.left == layout.factionHeaders[i / 4].left && tile.top >= layout.factionHeaders[i / 4].bottom);
                CHECK(tile.right - tile.left >= w.S(55) && tile.bottom - tile.top >= w.S(68));
                for (size_t j = 0; j < i; ++j) {
                    RECT overlap{};
                    CHECK(!IntersectRect(&overlap, &tile, &layout.classTiles[j]));
                }
            }
        }
    }
    CHECK(w.moonknightAssets_.GetSprite(nrfw::class_art::Board));
    CHECK(w.moonknightAssets_.GetSprite(nrfw::class_art::Selection));
    for (const auto& col : kClassGrid) CHECK(w.moonknightAssets_.GetSprite(col.banner));
    for (size_t i = 0; i < kPlayableClassCount; ++i) {
        const int id = rows[i % 4][i / 4];
        SendMessageW(w.hClassTiles_[i], BM_CLICK, 0, 0);
        CHECK(w.GetSelectedClassId() == id && w.snapshot_.activeClassId == 12);
        CHECK(GetEditText(w.hEditClassInsight_) == std::to_wstring(w.snapshot_.FindClassInsight(id)->currentPoints));
        for (size_t j = 0; j < w.hClassTiles_.size(); ++j)
            CHECK(((GetWindowLongPtrW(w.hClassTiles_[j], GWL_STYLE) & WS_TABSTOP) != 0) == (i == j));
        const int portrait = nrfw::FindClassPortraitAssetIndex(id);
        CHECK(portrait >= 0 && portraits.insert(portrait).second);
        CHECK(w.moonknightAssets_.GetSprite(portrait));
        CHECK(w.moonknightAssets_.GetSprite(nrfw::FindClassBadgeAssetIndex(id)));
        CHECK(w.moonknightAssets_.GetSprite(nrfw::FindClassIconAssetIndex(id)));
    }
    auto key = [&](int vk) { SendMessageW(w.hClassTiles_[w.selectedClassIndex_], WM_KEYDOWN, vk, 0); };
    key(VK_HOME); key(VK_UP); key(VK_LEFT);
    CHECK(w.GetSelectedClassId() == 4);
    key(VK_RIGHT); key(VK_DOWN);
    CHECK(w.GetSelectedClassId() == 22);
    key(VK_END); key(VK_RIGHT); key(VK_DOWN);
    CHECK(w.GetSelectedClassId() == 9);
    w.OnCommand(MAKEWPARAM(ID_BTN_SELECT_ACTIVE, BN_CLICKED));
    CHECK(w.GetSelectedClassId() == 12 && GetEditText(w.hEditClassInsight_) == L"12000");
    w.snapshot_.inWorld = false;
    key(VK_HOME);
    CHECK(w.GetSelectedClassId() == 4 && GetEditText(w.hEditClassInsight_).empty());
    auto next = nrfw::BuildDemoSnapshot(1, false);
    w.RefreshClassGrid(next);
    CHECK(GetEditText(w.hEditClassInsight_) == L"6300");
    w.snapshot_ = next;
    SetWindowTextW(w.hEditClassInsight_, L"4321");
    ++next.classInsights[4].currentPoints;
    w.RefreshClassGrid(next);
    CHECK(GetEditText(w.hEditClassInsight_) == L"4321" && w.GetSelectedClassId() == 4);
    CheckInsightLabels(w);
    CheckForge(w);
    DestroyWindow(w.hwnd_);
    w.hwnd_ = nullptr;
    std::puts("PASS: 24 class tiles, Insight labels and colors, portraits, 24 layouts, affix buttons, selection, keyboard and active class");
}
