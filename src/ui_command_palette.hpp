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

#include "asset_loader.hpp"
#include "asset_manifest.hpp"
#include "moonknight_venompool_provenance.hpp"
#include "theme.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cwctype>
#include <functional>
#include <string>
#include <vector>

namespace trainer {

struct PaletteCommand {
    std::string id;
    std::wstring groupZh;
    std::wstring groupEn;
    std::wstring titleZh;
    std::wstring titleEn;
    std::wstring subtitleZh;
    std::wstring subtitleEn;
    std::wstring keywords; // extra lowercase search keywords (EN/pinyin/hotkeys)
    std::wstring badge;    // e.g. L"F1", L"Tab 2"
    std::function<void()> action;
};

class CommandPalette {
public:
    static constexpr wchar_t kClassName[] = L"MoonKnight_Venompool888_NRFW_CmdPaletteWnd";
    static constexpr int kIdEdit = 9101;
    static constexpr int kIdList = 9102;

    ~CommandPalette() { Destroy(); }

    void Destroy() {
        if (hwnd_) {
            DestroyWindow(hwnd_);
            hwnd_ = nullptr;
        }
        if (bgBrush_) {
            DeleteObject(bgBrush_);
            bgBrush_ = nullptr;
        }
        hEdit_ = nullptr;
        hList_ = nullptr;
    }

    bool IsOpen() const noexcept { return hwnd_ != nullptr && IsWindowVisible(hwnd_); }

    void Open(HINSTANCE hInst, HWND owner, UINT dpi, bool isEn,
              const theme::FontSet* fonts, AssetLoader* assets,
              std::vector<PaletteCommand> commands) {
        hInst_ = hInst;
        owner_ = owner;
        dpi_ = dpi;
        isEn_ = isEn;
        fonts_ = fonts;
        assets_ = assets;
        allCommands_ = std::move(commands);
        searchHaystacks_.clear();
        searchHaystacks_.reserve(allCommands_.size());
        for (const auto& c : allCommands_) {
            searchHaystacks_.push_back(ToLower(c.titleZh + L" " + c.titleEn + L" " +
                                               c.groupZh + L" " + c.groupEn + L" " +
                                               c.subtitleZh + L" " + c.subtitleEn + L" " +
                                               c.keywords + L" " + c.badge));
        }

        RegisterClassIfNeeded();

        RECT ownerRc{};
        GetWindowRect(owner_, &ownerRc);
        const int ow = ownerRc.right - ownerRc.left;
        const int oh = ownerRc.bottom - ownerRc.top;
        const int w = std::min(ow - S(40), S(590));
        const int h = std::min(oh - S(60), S(420));
        const int x = ownerRc.left + (ow - w) / 2;
        const int y = ownerRc.top + std::max(S(54), oh / 7);

        if (!hwnd_) {
            hwnd_ = CreateWindowExW(
                WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
                kClassName, L"",
                WS_POPUP | WS_CLIPCHILDREN,
                x, y, w, h,
                owner_, nullptr, hInst_, this);
            if (!hwnd_) return;

            hEdit_ = CreateWindowExW(
                0, L"EDIT", L"",
                WS_CHILD | WS_VISIBLE | ES_LEFT | ES_AUTOHSCROLL,
                S(42), S(14), w - S(64), S(26),
                hwnd_, reinterpret_cast<HMENU>(static_cast<intptr_t>(kIdEdit)), hInst_, nullptr);
            SendMessageW(hEdit_, EM_SETCUEBANNER, TRUE,
                         reinterpret_cast<LPARAM>(isEn_
                             ? L"Search tabs, toggles, Finley, Whispers, presets..."
                             : L"搜索页签、开关、芬利、低语、时间天气或锻造预设..."));

            hList_ = CreateWindowExW(
                0, L"LISTBOX", L"",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL |
                LBS_OWNERDRAWFIXED | LBS_NODATA | LBS_NOINTEGRALHEIGHT | LBS_NOTIFY,
                S(10), S(56), w - S(20), h - S(86),
                hwnd_, reinterpret_cast<HMENU>(static_cast<intptr_t>(kIdList)), hInst_, nullptr);
            theme::ApplyDarkControlTheme(hList_);

            origEditProc_ = reinterpret_cast<WNDPROC>(
                SetWindowLongPtrW(hEdit_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(EditSubclassProc)));
            SetPropW(hEdit_, L"NRFW_PALETTE_SELF", this);
        } else {
            SetWindowPos(hwnd_, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE);
            MoveWindow(hEdit_, S(42), S(14), w - S(64), S(26), TRUE);
            MoveWindow(hList_, S(10), S(56), w - S(20), h - S(86), TRUE);
            SendMessageW(hEdit_, EM_SETCUEBANNER, TRUE,
                         reinterpret_cast<LPARAM>(isEn_
                             ? L"Search tabs, toggles, Finley, Whispers, presets..."
                             : L"搜索页签、开关、芬利、低语、时间天气或锻造预设..."));
        }

        if (fonts_) {
            SendMessageW(hEdit_, WM_SETFONT, reinterpret_cast<WPARAM>(fonts_->body), TRUE);
            SendMessageW(hList_, LB_SETITEMHEIGHT, 0, S(38));
        }

        // Apply crisp rounded region
        HRGN rgn = CreateRoundRectRgn(0, 0, w + 1, h + 1, S(12), S(12));
        SetWindowRgn(hwnd_, rgn, TRUE);

        SetWindowTextW(hEdit_, L"");
        RebuildFilter(L"");
        openedTickMs_ = GetTickCount64();
        ShowWindow(hwnd_, SW_SHOW);
        SetForegroundWindow(hwnd_);
        SetFocus(hEdit_);
        InvalidateRect(hwnd_, nullptr, TRUE);
    }

    void Close() {
        if (hwnd_ && IsWindowVisible(hwnd_)) {
            ShowWindow(hwnd_, SW_HIDE);
            if (owner_) SetForegroundWindow(owner_);
        }
    }

    void Toggle(HINSTANCE hInst, HWND owner, UINT dpi, bool isEn,
                const theme::FontSet* fonts, AssetLoader* assets,
                std::function<std::vector<PaletteCommand>()> commandBuilder) {
        if (IsOpen()) {
            Close();
        } else {
            Open(hInst, owner, dpi, isEn, fonts, assets, commandBuilder());
        }
    }

private:
    int S(int px) const noexcept { return theme::Scale(px, dpi_); }

    static std::wstring ToLower(std::wstring s) {
        for (auto& ch : s) ch = static_cast<wchar_t>(std::towlower(ch));
        return s;
    }

    void RegisterClassIfNeeded() {
        static bool registered = false;
        if (registered) return;
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_DROPSHADOW;
        wc.lpfnWndProc = StaticWndProc;
        wc.hInstance = hInst_;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = nullptr;
        wc.lpszClassName = kClassName;
        if (RegisterClassExW(&wc)) registered = true;
    }

    void RebuildFilter(const std::wstring& rawQuery) {
        const std::wstring q = ToLower(rawQuery);
        filteredIndices_.clear();
        filteredIndices_.reserve(allCommands_.size());
        for (size_t i = 0; i < allCommands_.size(); ++i) {
            if (q.empty() ||
                (i < searchHaystacks_.size() && searchHaystacks_[i].find(q) != std::wstring::npos)) {
                filteredIndices_.push_back(i);
            }
        }
        if (hList_) {
            SendMessageW(hList_, LB_SETCOUNT, static_cast<WPARAM>(filteredIndices_.size()), 0);
            if (!filteredIndices_.empty()) {
                SendMessageW(hList_, LB_SETCURSEL, 0, 0);
            }
            InvalidateRect(hList_, nullptr, FALSE);
        }
    }

    void ExecuteSelected() {
        if (!hList_) return;
        const int sel = static_cast<int>(SendMessageW(hList_, LB_GETCURSEL, 0, 0));
        if (sel < 0 || static_cast<size_t>(sel) >= filteredIndices_.size()) return;
        const size_t cmdIdx = filteredIndices_[static_cast<size_t>(sel)];
        if (cmdIdx >= allCommands_.size()) return;
        auto fn = allCommands_[cmdIdx].action;
        Close();
        if (fn) fn();
    }

    static LRESULT CALLBACK EditSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        auto* self = reinterpret_cast<CommandPalette*>(GetPropW(hwnd, L"NRFW_PALETTE_SELF"));
        if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);
        if (msg == WM_KEYDOWN) {
            if (wParam == VK_ESCAPE) {
                self->Close();
                return 0;
            }
            if (wParam == VK_RETURN) {
                self->ExecuteSelected();
                return 0;
            }
            if (wParam == VK_DOWN || wParam == VK_UP) {
                const int cnt = static_cast<int>(self->filteredIndices_.size());
                if (cnt > 0 && self->hList_) {
                    int cur = static_cast<int>(SendMessageW(self->hList_, LB_GETCURSEL, 0, 0));
                    if (wParam == VK_DOWN) cur = (cur + 1) % cnt;
                    else cur = (cur - 1 + cnt) % cnt;
                    SendMessageW(self->hList_, LB_SETCURSEL, cur, 0);
                    InvalidateRect(self->hList_, nullptr, FALSE);
                }
                return 0;
            }
        }
        return self->origEditProc_
            ? CallWindowProcW(self->origEditProc_, hwnd, msg, wParam, lParam)
            : DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        CommandPalette* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            self = reinterpret_cast<CommandPalette*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            self->hwnd_ = hwnd;
        } else {
            self = reinterpret_cast<CommandPalette*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        return self ? self->WndProc(hwnd, msg, wParam, lParam) : DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    LRESULT WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        using namespace theme;
        switch (msg) {
            case WM_COMMAND: {
                const int id = LOWORD(wParam);
                const int code = HIWORD(wParam);
                if (id == kIdEdit && code == EN_CHANGE && hEdit_) {
                    const int len = GetWindowTextLengthW(hEdit_);
                    std::wstring q(static_cast<size_t>(std::max(0, len)), L'\0');
                    if (len > 0) GetWindowTextW(hEdit_, q.data(), len + 1);
                    RebuildFilter(q);
                    return 0;
                }
                if (id == kIdList && code == LBN_DBLCLK) {
                    ExecuteSelected();
                    return 0;
                }
                return 0;
            }
            case WM_ACTIVATE:
                if (LOWORD(wParam) == WA_INACTIVE) {
                    if (GetTickCount64() - openedTickMs_ >= 350ULL) {
                        Close();
                    }
                }
                return 0;
            case WM_CTLCOLOREDIT:
            case WM_CTLCOLORLISTBOX: {
                HDC hdc = reinterpret_cast<HDC>(wParam);
                SetTextColor(hdc, kTextPrimary);
                SetBkColor(hdc, kBgPopover);
                if (!bgBrush_) bgBrush_ = CreateSolidBrush(kBgPopover);
                return reinterpret_cast<LRESULT>(bgBrush_);
            }
            case WM_MEASUREITEM: {
                auto* mis = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
                if (mis && mis->CtlID == kIdList) {
                    mis->itemHeight = static_cast<UINT>(S(38));
                    return TRUE;
                }
                break;
            }
            case WM_DRAWITEM: {
                const auto* dis = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
                if (dis && dis->CtlID == kIdList && dis->itemID != static_cast<UINT>(-1) &&
                    dis->itemID < filteredIndices_.size()) {
                    const auto& c = allCommands_[filteredIndices_[dis->itemID]];
                    const bool sel = (dis->itemState & ODS_SELECTED) != 0;
                    const RECT& rc = dis->rcItem;
                    const int w = rc.right - rc.left;
                    const int h = rc.bottom - rc.top;
                    FillSolidRect(dis->hDC, rc, sel ? kBgRowSelected : kBgPopover);
                    if (sel) {
                        FillSolidRect(dis->hDC, { rc.left, rc.top + S(4), rc.left + S(3), rc.bottom - S(4) }, kAccentGold);
                        if (assets_ && assets_->IsLoaded()) {
                            assets_->DrawSprite(dis->hDC, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::RowSelectedLines),
                                                rc, 110, false, true);
                        }
                    }
                    int rightEdge = rc.right - S(10);
                    if (!c.badge.empty() && fonts_) {
                        const int bw = S(58);
                        RECT bRc = { rightEdge - bw, rc.top + (h - S(20)) / 2, rightEdge, rc.top + (h + S(20)) / 2 };
                        DrawPillBadge(dis->hDC, bRc, c.badge.c_str(), fonts_->monoBold,
                                      sel ? kAccentGoldDim : RGB(0x18, 0x16, 0x14),
                                      sel ? kAccentGold : kTextMutedLift, CLR_INVALID, S(4));
                        rightEdge = bRc.left - S(8);
                    }
                    const std::wstring& title = isEn_ ? c.titleEn : c.titleZh;
                    const std::wstring& sub = isEn_ ? c.subtitleEn : c.subtitleZh;
                    const std::wstring& grp = isEn_ ? c.groupEn : c.groupZh;
                    std::wstring metaLine = grp + (sub.empty() ? L"" : (L" · " + sub));
                    if (fonts_) {
                        DrawTextStyled(dis->hDC, title.c_str(),
                                       { rc.left + S(12), rc.top + S(3), rightEdge, rc.top + S(22) },
                                       sel ? fonts_->bodyBold : fonts_->body,
                                       sel ? kAccentGold : kTextPrimary,
                                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                        DrawTextStyled(dis->hDC, metaLine.c_str(),
                                       { rc.left + S(12), rc.top + S(20), rightEdge, rc.bottom - S(2) },
                                       fonts_->small, kTextMutedLift,
                                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                    }
                    (void)w;
                    return TRUE;
                }
                break;
            }
            case WM_ERASEBKGND:
                return 1;
            case WM_PAINT: {
                PAINTSTRUCT ps{};
                HDC hdc = BeginPaint(hwnd, &ps);
                RECT cr{};
                GetClientRect(hwnd, &cr);
                DrawRoundRect(hdc, cr, S(12), kBgPopover, kBorderGold, 1);
                if (assets_ && assets_->IsLoaded()) {
                    assets_->DrawSprite(hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::IconSearch),
                                        { S(14), S(16), S(34), S(36) }, 225, true, true);
                    assets_->DrawSprite(hdc, nrfw::GetUiSpriteAssetIndex(nrfw::UiSprite::WhisperToastOrnament),
                                        { S(12), S(45), cr.right - S(12), S(54) }, 95, false, true);
                } else {
                    DrawHLine(hdc, S(12), cr.right - S(12), S(48), kBorderSubtle);
                }
                // Footer keyboard hints
                RECT footRc = { S(14), cr.bottom - S(26), cr.right - S(14), cr.bottom - S(4) };
                DrawHLine(hdc, S(12), cr.right - S(12), cr.bottom - S(28), RGB(0x2B, 0x26, 0x20));
                if (fonts_) {
                    DrawTextStyled(hdc,
                                   isEn_ ? L"↑↓ Select    Enter Execute    Esc Close    Ctrl+K Toggle"
                                         : L"↑↓ 选择    Enter 执行    Esc 关闭    Ctrl+K 呼出",
                                   footRc, fonts_->small, kTextMutedLift,
                                   DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                }
                EndPaint(hwnd, &ps);
                return 0;
            }
            case WM_NCDESTROY:
                if (hEdit_ && origEditProc_) {
                    RemovePropW(hEdit_, L"NRFW_PALETTE_SELF");
                    SetWindowLongPtrW(hEdit_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(origEditProc_));
                    origEditProc_ = nullptr;
                }
                hwnd_ = nullptr;
                hEdit_ = nullptr;
                hList_ = nullptr;
                break;
            default:
                break;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    HINSTANCE hInst_ = nullptr;
    HWND owner_ = nullptr;
    HWND hwnd_ = nullptr;
    HWND hEdit_ = nullptr;
    HWND hList_ = nullptr;
    WNDPROC origEditProc_ = nullptr;
    UINT dpi_ = 96;
    bool isEn_ = false;
    ULONGLONG openedTickMs_ = 0;
    const theme::FontSet* fonts_ = nullptr;
    AssetLoader* assets_ = nullptr;
    HBRUSH bgBrush_ = nullptr;
    std::vector<PaletteCommand> allCommands_;
    std::vector<std::wstring> searchHaystacks_;
    std::vector<size_t> filteredIndices_;
};

} // namespace trainer
