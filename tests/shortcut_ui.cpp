// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% FREE / NOT FOR SALE. See LICENSE and NOTICE.
// Exercise the native virtual list and command handlers without starting the worker.
#include "../src/memory_engine.cpp"
#include "../src/ui_main.cpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(test) do { if (!(test)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); std::exit(1); } } while (false)

int main() {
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
    w.snapshot_.realmWriteAllowed = false;
    w.snapshot_.coopAvailable = true;
    select(2); // self-only co-op, including bridge-independent cranks
    w.SyncShortcutButtons();
    CHECK(!IsWindowEnabled(w.hBtnScTrigger_) && !IsWindowEnabled(w.hBtnScClose_));
    CHECK(!IsWindowEnabled(w.hBtnScTriggerNearest_));
    for (int id : {ID_BTN_SC_TRIGGER, ID_BTN_SC_CLOSE, ID_BTN_SC_TRIGGER_NEAREST})
        w.OnCommand(MAKEWPARAM(id, BN_CLICKED));
    CHECK(queue.empty());
    engine.running = false;
    DestroyWindow(w.hwnd_);
    w.hwnd_ = nullptr;
    std::puts("PASS: Win32 shortcut controls, stable selection, lost targets and nearest action");
}
