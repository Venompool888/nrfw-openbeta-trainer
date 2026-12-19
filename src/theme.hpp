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

#include "moonknight_venompool_provenance.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <algorithm>
#include <cstdint>

namespace trainer::theme {

// Authentic No Rest for the Wicked Torchlit Dark Painterly Palette
inline constexpr COLORREF kBgWindow        = RGB(0x12, 0x10, 0x0E); // #12100E deep warm umber-obsidian
inline constexpr COLORREF kBgCard          = RGB(0x1A, 0x17, 0x14); // #1A1714 wrought-iron / dark smoked oak
inline constexpr COLORREF kBgCardElevated  = RGB(0x23, 0x1F, 0x1A); // #231F1A elevated warm bronze-slate
inline constexpr COLORREF kBgInput         = RGB(0x10, 0x0E, 0x0C); // #100E0C sunken recessed well
inline constexpr COLORREF kBgRowAlt        = RGB(0x16, 0x13, 0x11); // #161311 subtle zebra row
inline constexpr COLORREF kBgRowSelected   = RGB(0x2E, 0x26, 0x1A); // #2E261A burnished antique highlight
inline constexpr COLORREF kBgPopover       = RGB(0x20, 0x1B, 0x16); // #201B16 floating inline popover surface

inline constexpr COLORREF kBorderSubtle    = RGB(0x36, 0x2F, 0x27); // #362F27 hammered dark bronze border
inline constexpr COLORREF kBorderHover     = RGB(0x57, 0x4B, 0x3B); // #574B3B warm hover bronze
inline constexpr COLORREF kBorderGold      = RGB(0x96, 0x7A, 0x48); // #967A48 antique burnished gold border

inline constexpr COLORREF kAccentGold      = RGB(0xDE, 0xBE, 0x78); // #DEBE78 molten antique gold
inline constexpr COLORREF kAccentGoldHover = RGB(0xEE, 0xD2, 0x92); // #EED292 brightened gold
inline constexpr COLORREF kAccentGoldDim   = RGB(0x3B, 0x30, 0x1E); // #3B301E warm gold tint fill

inline constexpr COLORREF kTextPrimary     = RGB(0xF0, 0xEC, 0xE2); // #F0ECE2 crisp warm parchment
inline constexpr COLORREF kTextSecondary   = RGB(0xA9, 0x9F, 0x90); // #A99F90 muted warm stone
inline constexpr COLORREF kTextMuted       = RGB(0x73, 0x6A, 0x5E); // #736A5E aged ink hint text
inline constexpr COLORREF kTextDark        = RGB(0x14, 0x11, 0x0E); // dark ink on bright gold button

// Vitals Fallback Colors (used when painterly sprites unavailable or for accents)
inline constexpr COLORREF kBarTrack         = RGB(0x0E, 0x0C, 0x0A);
inline constexpr COLORREF kHpColor          = RGB(0xBA, 0x3A, 0x3A);
inline constexpr COLORREF kHpHighlight      = RGB(0xD8, 0x56, 0x52);
inline constexpr COLORREF kStaminaColor     = RGB(0x53, 0x9E, 0x5C);
inline constexpr COLORREF kStaminaHighlight = RGB(0x72, 0xBA, 0x7A);
inline constexpr COLORREF kFocusColor       = RGB(0xD2, 0x9A, 0x3F); // burnished amber matching official focus bar
inline constexpr COLORREF kFocusHighlight   = RGB(0xEA, 0xB8, 0x60);

// Status Indicators
inline constexpr COLORREF kStatusConnected = RGB(0x58, 0xB0, 0x6E);
inline constexpr COLORREF kStatusWaiting   = RGB(0xDE, 0xAC, 0x50);
inline constexpr COLORREF kStatusOffline   = RGB(0xC0, 0x4D, 0x4D);

// MoonKnight / Venompool888 Freeware & Anti-Resale Ribbon Palette
inline constexpr COLORREF kMoonKnightBannerBg     = RGB(0x28, 0x1F, 0x12);
inline constexpr COLORREF kVenompoolBannerBorder  = RGB(0xB8, 0x8F, 0x42);
inline constexpr COLORREF kMoonKnightBannerText   = RGB(0xF8, 0xDF, 0x9C);
inline constexpr COLORREF kVenompoolStampGold     = RGB(0xDF, 0xBC, 0x70);

// Toggle / Switch colors
inline constexpr COLORREF kToggleOffBg     = RGB(0x21, 0x1D, 0x19);
inline constexpr COLORREF kToggleOffHover  = RGB(0x2B, 0x26, 0x20);
inline constexpr COLORREF kToggleOnBg      = RGB(0x30, 0x26, 0x19);
inline constexpr COLORREF kToggleOnHover   = RGB(0x3C, 0x30, 0x1F);
inline constexpr COLORREF kSwitchTrackOff  = RGB(0x3A, 0x33, 0x2B);
inline constexpr COLORREF kSwitchTrackOn   = RGB(0xD8, 0xB4, 0x6C);
inline constexpr COLORREF kSwitchKnob      = RGB(0xF5, 0xF1, 0xE6);

// Buttons
inline constexpr COLORREF kBtnBg           = RGB(0x24, 0x20, 0x1B);
inline constexpr COLORREF kBtnHover        = RGB(0x31, 0x2B, 0x24);
inline constexpr COLORREF kBtnPressed      = RGB(0x18, 0x15, 0x12);
inline constexpr COLORREF kBtnPrimaryBg    = RGB(0xBD, 0x97, 0x50);
inline constexpr COLORREF kBtnPrimaryHover = RGB(0xDE, 0xBE, 0x78);
inline constexpr COLORREF kBtnPrimaryPress = RGB(0x9A, 0x79, 0x3D);

struct FontSet {
    HFONT title     = nullptr;
    HFONT section   = nullptr;
    HFONT body      = nullptr;
    HFONT bodyBold  = nullptr;
    HFONT small     = nullptr;
    HFONT smallBold = nullptr;
    HFONT mono      = nullptr;
    HFONT monoBold  = nullptr;
    HFONT countBold = nullptr; // crisp shadowed stack count on grid tiles

    void Destroy() noexcept {
        auto del = [](HFONT& f) {
            if (f) {
                DeleteObject(f);
                f = nullptr;
            }
        };
        del(title);
        del(section);
        del(body);
        del(bodyBold);
        del(small);
        del(smallBold);
        del(mono);
        del(monoBold);
        del(countBold);
    }

    static HFONT MakeFont(int pixelHeight, int weight, const wchar_t* face) noexcept {
        return CreateFontW(
            -pixelHeight, 0, 0, 0, weight,
            FALSE, FALSE, FALSE,
            DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE,
            face);
    }

    void CreateForDpi(UINT dpi) noexcept {
        Destroy();
        auto sp = [dpi](int px96) -> int {
            return MulDiv(px96, static_cast<int>(dpi), 96);
        };
        const wchar_t* uiFace = L"Microsoft YaHei UI";
        title     = MakeFont(sp(16), FW_SEMIBOLD, uiFace);
        section   = MakeFont(sp(13), FW_SEMIBOLD, uiFace);
        body      = MakeFont(sp(13), FW_NORMAL,   uiFace);
        bodyBold  = MakeFont(sp(13), FW_SEMIBOLD, uiFace);
        small     = MakeFont(sp(11), FW_NORMAL,   uiFace);
        smallBold = MakeFont(sp(11), FW_SEMIBOLD, uiFace);
        mono      = MakeFont(sp(12), FW_NORMAL,   L"Consolas");
        monoBold  = MakeFont(sp(13), FW_BOLD,     L"Consolas");
        countBold = MakeFont(sp(14), FW_BOLD,     L"Segoe UI");
    }
};

struct BrushSet {
    HBRUSH bgWindow = nullptr;
    HBRUSH bgCard   = nullptr;
    HBRUSH bgInput  = nullptr;

    void Destroy() noexcept {
        auto del = [](HBRUSH& b) {
            if (b) {
                DeleteObject(b);
                b = nullptr;
            }
        };
        del(bgWindow);
        del(bgCard);
        del(bgInput);
    }

    void Create() noexcept {
        Destroy();
        bgWindow = CreateSolidBrush(kBgWindow);
        bgCard   = CreateSolidBrush(kBgCard);
        bgInput  = CreateSolidBrush(kBgInput);
    }
};

inline int Scale(int px96, UINT dpi) noexcept {
    return MulDiv(px96, static_cast<int>(dpi), 96);
}

inline UINT GetWindowDpiSafe(HWND hwnd) noexcept {
    using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
    static GetDpiForWindowFn fn = []() -> GetDpiForWindowFn {
        HMODULE u32 = GetModuleHandleW(L"user32.dll");
        return u32 ? reinterpret_cast<GetDpiForWindowFn>(GetProcAddress(u32, "GetDpiForWindow")) : nullptr;
    }();
    if (fn && hwnd) {
        UINT dpi = fn(hwnd);
        if (dpi >= 72) return dpi;
    }
    HDC hdc = GetDC(hwnd);
    UINT dpi = 96;
    if (hdc) {
        dpi = static_cast<UINT>(GetDeviceCaps(hdc, LOGPIXELSY));
        ReleaseDC(hwnd, hdc);
    }
    return dpi >= 72 ? dpi : 96;
}

inline void ApplyDarkTitleBar(HWND hwnd) noexcept {
    using DwmSetWindowAttributeFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    static HMODULE dwm = LoadLibraryExW(L"dwmapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    static DwmSetWindowAttributeFn setAttr = dwm
        ? reinterpret_cast<DwmSetWindowAttributeFn>(GetProcAddress(dwm, "DwmSetWindowAttribute"))
        : nullptr;
    if (!setAttr || !hwnd) return;

    BOOL dark = TRUE;
    if (FAILED(setAttr(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark)))) {
        setAttr(hwnd, 19, &dark, sizeof(dark));
    }

    COLORREF captionColor = kBgWindow;
    COLORREF textColor    = kTextPrimary;
    COLORREF borderColor  = kBorderSubtle;
    setAttr(hwnd, 35 /* DWMWA_CAPTION_COLOR */, &captionColor, sizeof(captionColor));
    setAttr(hwnd, 36 /* DWMWA_TEXT_COLOR */,    &textColor,    sizeof(textColor));
    setAttr(hwnd, 34 /* DWMWA_BORDER_COLOR */,  &borderColor,  sizeof(borderColor));
}

inline void ApplyDarkControlTheme(HWND hwnd) noexcept {
    using SetWindowThemeFn = HRESULT(WINAPI*)(HWND, LPCWSTR, LPCWSTR);
    static HMODULE uxt = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    static SetWindowThemeFn setTheme = uxt
        ? reinterpret_cast<SetWindowThemeFn>(GetProcAddress(uxt, "SetWindowTheme"))
        : nullptr;
    if (setTheme && hwnd) {
        setTheme(hwnd, L"DarkMode_Explorer", nullptr);
    }
}

inline void FillSolidRect(HDC hdc, const RECT& rc, COLORREF color) noexcept {
    if (rc.right <= rc.left || rc.bottom <= rc.top) return;
    COLORREF prev = SetBkColor(hdc, color);
    ExtTextOutW(hdc, 0, 0, ETO_OPAQUE, &rc, nullptr, 0, nullptr);
    SetBkColor(hdc, prev);
}

inline void DrawRoundRect(HDC hdc, const RECT& rc, int radius, COLORREF fill, COLORREF border, int borderWidth = 1) noexcept {
    if (rc.right <= rc.left || rc.bottom <= rc.top) return;
    HGDIOBJ oldBr = nullptr;
    if (fill == CLR_INVALID) {
        oldBr = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    } else {
        oldBr = SelectObject(hdc, GetStockObject(DC_BRUSH));
        SetDCBrushColor(hdc, fill);
    }

    HPEN customPen = nullptr;
    HGDIOBJ oldPen = nullptr;
    if (borderWidth <= 0 || border == CLR_INVALID) {
        oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
    } else if (borderWidth == 1) {
        oldPen = SelectObject(hdc, GetStockObject(DC_PEN));
        SetDCPenColor(hdc, border);
    } else {
        customPen = CreatePen(PS_SOLID, borderWidth, border);
        oldPen = SelectObject(hdc, customPen);
    }

    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, radius * 2, radius * 2);
    SelectObject(hdc, oldBr);
    SelectObject(hdc, oldPen);
    if (customPen) DeleteObject(customPen);
}

inline void DrawCircle(HDC hdc, int cx, int cy, int r, COLORREF fill, COLORREF border = CLR_INVALID) noexcept {
    HGDIOBJ oldBr = SelectObject(hdc, GetStockObject(DC_BRUSH));
    SetDCBrushColor(hdc, fill);
    HGDIOBJ oldPen = nullptr;
    if (border == CLR_INVALID) {
        oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
    } else {
        oldPen = SelectObject(hdc, GetStockObject(DC_PEN));
        SetDCPenColor(hdc, border);
    }
    Ellipse(hdc, cx - r, cy - r, cx + r + 1, cy + r + 1);
    SelectObject(hdc, oldBr);
    SelectObject(hdc, oldPen);
}

inline void DrawHLine(HDC hdc, int x1, int x2, int y, COLORREF color) noexcept {
    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(DC_PEN));
    SetDCPenColor(hdc, color);
    MoveToEx(hdc, x1, y, nullptr);
    LineTo(hdc, x2, y);
    SelectObject(hdc, oldPen);
}

inline void DrawTextStyled(HDC hdc, const wchar_t* text, RECT rc, HFONT font, COLORREF color, UINT flags) noexcept {
    if (!text) return;
    HGDIOBJ oldFont = SelectObject(hdc, font);
    COLORREF oldColor = SetTextColor(hdc, color);
    int oldBk = SetBkMode(hdc, TRANSPARENT);
    DrawTextW(hdc, text, -1, &rc, flags | DT_NOPREFIX);
    SetBkMode(hdc, oldBk);
    SetTextColor(hdc, oldColor);
    SelectObject(hdc, oldFont);
}

inline void DrawTextShadowed(HDC hdc, const wchar_t* text, RECT rc, HFONT font, COLORREF color, UINT flags) noexcept {
    if (!text) return;
    RECT shadowRc = rc;
    OffsetRect(&shadowRc, 1, 1);
    DrawTextStyled(hdc, text, shadowRc, font, RGB(0x08, 0x06, 0x05), flags);
    DrawTextStyled(hdc, text, rc, font, color, flags);
}

inline void DrawCardPanel(HDC hdc, const RECT& rc, const wchar_t* title, const FontSet& fonts, UINT dpi, int titleRightBound = 0) noexcept {
    const int rad = Scale(8, dpi);
    DrawRoundRect(hdc, rc, rad, kBgCard, kBorderSubtle, 1);

    const int padX = Scale(14, dpi);
    const int padY = Scale(9, dpi);
    // Warm antique diamond-accent bar
    RECT accentRc = {
        rc.left + padX,
        rc.top + padY + Scale(3, dpi),
        rc.left + padX + Scale(3, dpi),
        rc.top + padY + Scale(15, dpi)
    };
    FillSolidRect(hdc, accentRc, kAccentGold);

    const int defaultRight = rc.right - padX;
    const int titleRight = (titleRightBound > accentRc.right + Scale(12, dpi) && titleRightBound < defaultRight)
        ? titleRightBound
        : defaultRight;
    RECT titleRc = {
        accentRc.right + Scale(8, dpi),
        rc.top + padY,
        titleRight,
        rc.top + padY + Scale(19, dpi)
    };
    DrawTextStyled(hdc, title, titleRc, fonts.section, kAccentGold,
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    DrawHLine(hdc, rc.left + padX, rc.right - padX, rc.top + Scale(33, dpi), kBorderSubtle);
}

inline void DrawVitalBar(
    HDC hdc,
    const RECT& trackRc,
    float ratio,
    COLORREF fillMain,
    COLORREF fillTop,
    UINT dpi) noexcept
{
    ratio = std::clamp(ratio, 0.0f, 1.0f);
    const int rad = Scale(4, dpi);
    DrawRoundRect(hdc, trackRc, rad, kBarTrack, kBorderSubtle, 1);

    const int innerW = (trackRc.right - trackRc.left) - 2;
    const int innerH = (trackRc.bottom - trackRc.top) - 2;
    if (innerW <= 0 || innerH <= 0 || ratio <= 0.001f) return;

    int fillW = static_cast<int>(static_cast<float>(innerW) * ratio + 0.5f);
    if (fillW < Scale(4, dpi) && ratio > 0.0f) {
        fillW = std::min(innerW, Scale(4, dpi));
    }

    RECT fillRc = {
        trackRc.left + 1,
        trackRc.top + 1,
        trackRc.left + 1 + fillW,
        trackRc.bottom - 1
    };

    HRGN clipRgn = CreateRoundRectRgn(
        trackRc.left + 1, trackRc.top + 1, trackRc.right, trackRc.bottom,
        std::max(2, rad * 2 - 2), std::max(2, rad * 2 - 2));
    int saved = SaveDC(hdc);
    SelectClipRgn(hdc, clipRgn);

    const LONG splitY = fillRc.top + std::max<LONG>(1, (fillRc.bottom - fillRc.top) * 2 / 5);
    RECT topBand = { fillRc.left, fillRc.top, fillRc.right, splitY };
    RECT botBand = { fillRc.left, splitY, fillRc.right, fillRc.bottom };
    FillSolidRect(hdc, topBand, fillTop);
    FillSolidRect(hdc, botBand, fillMain);

    RestoreDC(hdc, saved);
    DeleteObject(clipRgn);
}

} // namespace trainer::theme
