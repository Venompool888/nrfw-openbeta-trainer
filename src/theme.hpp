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
#include <cmath>
#include <cstdint>

namespace trainer::theme {

// Authentic No Rest for the Wicked Calm Painterly Sacrament Obsidian/Umber Palette
// 4-level warm tonal hierarchy designed for low visual fatigue and border-light grouping
inline constexpr COLORREF kBgWindow        = RGB(0x13, 0x12, 0x11); // #131211 Level 0: deep matte umber-obsidian canvas
inline constexpr COLORREF kBgCard          = RGB(0x1A, 0x18, 0x16); // #1A1816 Level 1: calm borderless tonal surface
inline constexpr COLORREF kBgCardElevated  = RGB(0x21, 0x1E, 0x1B); // #211E1B Level 2: gently elevated warm slate-oak
inline constexpr COLORREF kBgInput         = RGB(0x14, 0x12, 0x10); // #141210 recessed dark-stone well
inline constexpr COLORREF kBgRowAlt        = RGB(0x17, 0x15, 0x13); // #171513 subtle zebra row tint (replaces row lines)
inline constexpr COLORREF kBgRowSelected   = RGB(0x29, 0x23, 0x19); // #292319 warm torchlit umber selection
inline constexpr COLORREF kBgPopover       = RGB(0x22, 0x1E, 0x1A); // #221E1A floating inline popover surface
inline constexpr COLORREF kBgSubtleStrip   = RGB(0x17, 0x15, 0x13); // #171513 quiet borderless whisper/toast strip
inline constexpr COLORREF kBgPlagueTint    = RGB(0x26, 0x1C, 0x30); // #261C30 subtle amethyst wash for Pestilence badges

inline constexpr COLORREF kBorderWindow    = RGB(0x26, 0x22, 0x1E); // #26221E calm outer OS frame hairline
inline constexpr COLORREF kBorderSubtle    = RGB(0x28, 0x24, 0x20); // #282420 ultra-soft recessed hairline (used sparingly)
inline constexpr COLORREF kBorderHover     = RGB(0x4A, 0x40, 0x34); // #4A4034 gentle warm bronze on hover
inline constexpr COLORREF kBorderGold      = RGB(0x8C, 0x72, 0x44); // #8C7244 muted antique brass focus/highlight edge

inline constexpr COLORREF kAccentGold      = RGB(0xCF, 0xA6, 0x5B); // #CFA65B antique Cerim gold (focal points only)
inline constexpr COLORREF kAccentGoldHover = RGB(0xDF, 0xB9, 0x6F); // #DFB96F soft brightened gold
inline constexpr COLORREF kAccentGoldDim   = RGB(0x2F, 0x26, 0x19); // #2F2619 subtle warm brass wash
inline constexpr COLORREF kAccentPlague    = RGB(0xB8, 0x7F, 0xD6); // #B87FD6 amethyst plague / corruption accent
inline constexpr COLORREF kAccentCyan      = RGB(0x76, 0xE7, 0xCE); // #76E7CE unlocked Whisper / reusable cyan
inline constexpr COLORREF kAccentSage      = RGB(0x63, 0xAD, 0x77); // #63AD77 open / safe sage green
inline constexpr COLORREF kAccentAmber     = RGB(0xE5, 0xB8, 0x60); // #E5B860 amber caution / countdown
inline constexpr COLORREF kTextSection     = RGB(0xDC, 0xD2, 0xC1); // #DCD2C1 calm champagne-ivory card heading

inline constexpr COLORREF kTextPrimary     = RGB(0xE8, 0xE0, 0xD2); // #E8E0D2 soft warm ivory (low-fatigue primary)
inline constexpr COLORREF kTextSecondary   = RGB(0xA3, 0x98, 0x89); // #A39889 calm weathered stone
inline constexpr COLORREF kTextMutedLift   = RGB(0x8A, 0x80, 0x72); // #8A8072 WCAG AA (4.56:1 on #1A1816) active hint/caption
inline constexpr COLORREF kTextMuted       = RGB(0x73, 0x6A, 0x5F); // #736A5F quiet ash hint text (decorative/disabled)
inline constexpr COLORREF kTextDark        = RGB(0x14, 0x11, 0x0D); // #14110D crisp deep-obsidian ink on burnished brass CTA
inline constexpr COLORREF kTextAlert       = RGB(0xDF, 0x80, 0x80); // #DF8080 calm muted crimson alert text

// Vitals Fallback Colors (used when painterly sprites unavailable or for smooth progress tracks)
inline constexpr COLORREF kBarTrack         = RGB(0x12, 0x10, 0x0E);
inline constexpr COLORREF kHpColor          = RGB(0xBD, 0x46, 0x44);
inline constexpr COLORREF kHpHighlight      = RGB(0xD6, 0x5F, 0x5B);
inline constexpr COLORREF kHpTrail          = RGB(0xE8, 0xC6, 0xB0); // trailing damage-delta ghost
inline constexpr COLORREF kStaminaColor     = RGB(0x55, 0x9B, 0x61);
inline constexpr COLORREF kStaminaHighlight = RGB(0x70, 0xB4, 0x7B);
inline constexpr COLORREF kStaminaTrail     = RGB(0xC8, 0xE0, 0xCC);
inline constexpr COLORREF kFocusColor       = RGB(0xC9, 0x97, 0x44); // warm burnished amber matching official focus bar
inline constexpr COLORREF kFocusHighlight   = RGB(0xDF, 0xB2, 0x62);
inline constexpr COLORREF kFocusTrail       = RGB(0xF0, 0xD5, 0x9C);

// Status Indicators (softened for long-session eye comfort)
inline constexpr COLORREF kStatusConnected = RGB(0x63, 0xAD, 0x77);
inline constexpr COLORREF kStatusWaiting   = RGB(0xD4, 0xA4, 0x54);
inline constexpr COLORREF kStatusOffline   = RGB(0xC2, 0x5A, 0x5A);

// MoonKnight / Venompool888 Freeware & Anti-Resale Quiet Whisper Strip Palette
inline constexpr COLORREF kMoonKnightBannerBg     = RGB(0x17, 0x15, 0x12);
inline constexpr COLORREF kVenompoolBannerBorder  = RGB(0x2D, 0x26, 0x1C);
inline constexpr COLORREF kMoonKnightBannerText   = RGB(0xBF, 0xA4, 0x75);
inline constexpr COLORREF kVenompoolStampGold     = RGB(0xB8, 0x9C, 0x6A);

// Toggle / Switch colors (borderless sleek tonal rows)
inline constexpr COLORREF kToggleOffBg     = RGB(0x16, 0x14, 0x12);
inline constexpr COLORREF kToggleOffHover  = RGB(0x21, 0x1E, 0x1A);
inline constexpr COLORREF kToggleOnBg      = RGB(0x25, 0x20, 0x17);
inline constexpr COLORREF kToggleOnHover   = RGB(0x2E, 0x27, 0x1C);
inline constexpr COLORREF kSwitchTrackOff  = RGB(0x2E, 0x2A, 0x25);
inline constexpr COLORREF kSwitchTrackOn   = RGB(0xBA, 0x94, 0x4E);
inline constexpr COLORREF kSwitchKnob      = RGB(0xEC, 0xE5, 0xD8);

// Buttons (borderless tonal at rest, gentle warm lift on hover)
inline constexpr COLORREF kBtnBg                 = RGB(0x23, 0x20, 0x1C);
inline constexpr COLORREF kBtnHover              = RGB(0x2E, 0x29, 0x23);
inline constexpr COLORREF kBtnPressed            = RGB(0x19, 0x17, 0x14);
inline constexpr COLORREF kBtnPrimaryBg          = RGB(0xB4, 0x90, 0x4C);
inline constexpr COLORREF kBtnPrimaryHover       = RGB(0xC5, 0xA1, 0x5B);
inline constexpr COLORREF kBtnPrimaryPress       = RGB(0x80, 0x63, 0x2E);

// Burnished Sacrament Brass Primary CTA vertical gradient tokens
inline constexpr COLORREF kBtnPrimaryTop         = RGB(0xC9, 0xA4, 0x5A); // #C9A45A warm burnished brass top
inline constexpr COLORREF kBtnPrimaryBot         = RGB(0x9F, 0x7D, 0x3E); // #9F7D3E rich antique bronze bottom
inline constexpr COLORREF kBtnPrimaryHoverTop    = RGB(0xD8, 0xB6, 0x6D); // #D8B66D lifted brass hover top
inline constexpr COLORREF kBtnPrimaryHoverBot    = RGB(0xB1, 0x8C, 0x49); // #B18C49 lifted bronze hover bottom
inline constexpr COLORREF kBtnPrimaryPressTop    = RGB(0x8C, 0x6D, 0x34); // #8C6D34 recessed pressed top
inline constexpr COLORREF kBtnPrimaryPressBot    = RGB(0x74, 0x59, 0x29); // #745929 recessed pressed bottom
inline constexpr COLORREF kBtnPrimarySpecular    = RGB(0xDF, 0xC2, 0x80); // #DFC280 1px warm top inner specular highlight
inline constexpr COLORREF kBtnPrimaryEdge        = RGB(0x7A, 0x5F, 0x30); // #7A5F30 subtle cast-brass bevel edge

// Secondary Accent Tonal (elevated warm bronze-umber with calm gold text)
inline constexpr COLORREF kBtnAccentBg           = RGB(0x28, 0x22, 0x19); // #282219 warm bronze-umber surface
inline constexpr COLORREF kBtnAccentHover        = RGB(0x33, 0x2B, 0x1F); // #332B1F gently lifted bronze
inline constexpr COLORREF kBtnAccentPress        = RGB(0x1D, 0x19, 0x13); // #1D1913 pressed bronze
inline constexpr COLORREF kBtnAccentBorder       = RGB(0x5A, 0x4A, 0x2F); // #5A4A2F muted antique brass rim
inline constexpr COLORREF kBtnAccentBorderHover  = RGB(0x80, 0x69, 0x40); // #806940 warm hover rim
inline constexpr COLORREF kBtnAccentText         = RGB(0xD8, 0xB4, 0x6A); // #D8B46A calm warm gold label

// Subtle Crimson Danger Tonal (for active Stop Server action)
inline constexpr COLORREF kBtnDangerBg           = RGB(0x2B, 0x1B, 0x1A); // #2B1B1A muted oxblood-umber
inline constexpr COLORREF kBtnDangerHover        = RGB(0x38, 0x22, 0x21); // #382221 lifted muted crimson
inline constexpr COLORREF kBtnDangerPress        = RGB(0x20, 0x14, 0x13); // #201413 pressed crimson
inline constexpr COLORREF kBtnDangerBorder       = RGB(0x66, 0x36, 0x34); // #663634 subtle crimson rim
inline constexpr COLORREF kBtnDangerText         = RGB(0xE6, 0x90, 0x8C); // #E6908C calm coral-crimson text

// Tab 4 Sleek Hairline Status Bar Tones (softened desaturated palette)
inline constexpr COLORREF kUpdateBarOk           = RGB(0x4E, 0x94, 0x60); // #4E9460 calm desaturated sage
inline constexpr COLORREF kUpdateBarAvail        = RGB(0xC4, 0x9A, 0x4E); // #C49A4E calm desaturated brass-gold
inline constexpr COLORREF kUpdateBarChecking     = RGB(0x9E, 0x7E, 0x46); // #9E7E46 muted checking brass
inline constexpr COLORREF kUpdateBarErr          = RGB(0xA6, 0x4E, 0x4E); // #A64E4E calm muted crimson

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
    COLORREF borderColor  = kBorderWindow;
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

inline void DrawDiamond(HDC hdc, int cx, int cy, int r, COLORREF fill) noexcept {
    if (r <= 0) return;
    POINT pts[4] = {
        { cx, cy - r },
        { cx + r, cy },
        { cx, cy + r },
        { cx - r, cy }
    };
    HGDIOBJ oldBr  = SelectObject(hdc, GetStockObject(DC_BRUSH));
    HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
    SetDCBrushColor(hdc, fill);
    Polygon(hdc, pts, 4);
    SelectObject(hdc, oldBr);
    SelectObject(hdc, oldPen);
}

inline void DrawInputWell(HDC hdc, const RECT& rc, int radius, bool focused, bool enabled = true) noexcept {
    if (rc.right <= rc.left || rc.bottom <= rc.top) return;
    const COLORREF fill = enabled ? kBgInput : RGB(0x16, 0x14, 0x12);
    const COLORREF edge = (focused && enabled) ? kBorderGold : CLR_INVALID;
    DrawRoundRect(hdc, rc, radius, fill, edge, (focused && enabled) ? 1 : 0);
    if (!focused) {
        // Ultra-quiet bottom accent underline instead of a full 4-sided harsh box
        const int inset = std::max(2, radius);
        if (rc.right - rc.left > inset * 2) {
            DrawHLine(hdc, rc.left + inset, rc.right - inset, rc.bottom - 1,
                      enabled ? RGB(0x2B, 0x26, 0x20) : RGB(0x20, 0x1D, 0x19));
        }
    }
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

inline void DrawCardPanel(HDC hdc, const RECT& rc, const wchar_t* title, const FontSet& fonts, UINT dpi, int titleRightBound = 0, bool drawFallbackDivider = true) noexcept {
    const int rad = Scale(10, dpi);
    // Borderless soft tonal surface (pure luminance separation, zero 1px cage!)
    DrawRoundRect(hdc, rc, rad, kBgCard, CLR_INVALID, 0);

    const int padX = Scale(14, dpi);
    const int padY = Scale(9, dpi);
    const int dRad = std::max(3, Scale(3, dpi));
    const int dCx  = rc.left + padX + dRad;
    const int dCy  = rc.top + padY + Scale(9, dpi);
    DrawDiamond(hdc, dCx, dCy, dRad, kAccentGold);

    const int defaultRight = rc.right - padX;
    const int titleLeft = dCx + dRad + Scale(7, dpi);
    const int titleRight = (titleRightBound > titleLeft + Scale(12, dpi) && titleRightBound < defaultRight)
        ? titleRightBound
        : defaultRight;
    RECT titleRc = {
        titleLeft,
        rc.top + padY,
        titleRight,
        rc.top + padY + Scale(19, dpi)
    };
    DrawTextStyled(hdc, title, titleRc, fonts.section, kTextSection,
                   DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    if (drawFallbackDivider) {
        DrawHLine(hdc, rc.left + padX, rc.right - padX, rc.top + Scale(33, dpi), RGB(0x25, 0x21, 0x1D));
    }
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
    const int trackH = std::max(1, static_cast<int>(trackRc.bottom - trackRc.top));
    const int rad = std::min(Scale(5, dpi), trackH / 2);
    // Borderless recessed pill track
    DrawRoundRect(hdc, trackRc, rad, kBarTrack, CLR_INVALID, 0);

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

inline void AlphaFillRect(HDC hdc, const RECT& rc, COLORREF color, BYTE alpha) noexcept {
    const int w = rc.right - rc.left;
    const int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0 || alpha == 0) return;

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth       = 1;
    bmi.bmiHeader.biHeight      = -1;
    bmi.bmiHeader.biPlanes      = 1;
    bmi.bmiHeader.biBitCount    = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    uint32_t* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, reinterpret_cast<void**>(&bits), nullptr, 0);
    if (!bmp || !bits) {
        if (bmp) DeleteObject(bmp);
        return;
    }
    const uint32_t r = GetRValue(color);
    const uint32_t g = GetGValue(color);
    const uint32_t b = GetBValue(color);
    bits[0] = (0xFFu << 24) | (r << 16) | (g << 8) | b;

    HDC srcDc = CreateCompatibleDC(hdc);
    if (srcDc) {
        HGDIOBJ old = SelectObject(srcDc, bmp);
        BLENDFUNCTION bf{};
        bf.BlendOp             = AC_SRC_OVER;
        bf.BlendFlags          = 0;
        bf.SourceConstantAlpha = alpha;
        bf.AlphaFormat         = 0;
        AlphaBlend(hdc, rc.left, rc.top, w, h, srcDc, 0, 0, 1, 1, bf);
        SelectObject(srcDc, old);
        DeleteDC(srcDc);
    }
    DeleteObject(bmp);
}

inline void DrawBurnishedBrassButton(
    HDC hdc,
    const RECT& rc,
    int radius,
    bool hovered,
    bool pressed,
    bool disabled) noexcept
{
    if (rc.right <= rc.left || rc.bottom <= rc.top) return;
    if (disabled) {
        DrawRoundRect(hdc, rc, radius, RGB(0x1D, 0x1A, 0x17), CLR_INVALID, 0);
        return;
    }

    const COLORREF topCol = pressed ? kBtnPrimaryPressTop : (hovered ? kBtnPrimaryHoverTop : kBtnPrimaryTop);
    const COLORREF botCol = pressed ? kBtnPrimaryPressBot : (hovered ? kBtnPrimaryHoverBot : kBtnPrimaryBot);

    HRGN clipRgn = CreateRoundRectRgn(rc.left, rc.top, rc.right + 1, rc.bottom + 1, radius * 2, radius * 2);
    int saved = SaveDC(hdc);
    if (clipRgn) SelectClipRgn(hdc, clipRgn);

    TRIVERTEX verts[2]{};
    verts[0].x     = rc.left;
    verts[0].y     = rc.top;
    verts[0].Red   = static_cast<COLOR16>(GetRValue(topCol) << 8);
    verts[0].Green = static_cast<COLOR16>(GetGValue(topCol) << 8);
    verts[0].Blue  = static_cast<COLOR16>(GetBValue(topCol) << 8);
    verts[0].Alpha = 0xFF00;

    verts[1].x     = rc.right;
    verts[1].y     = rc.bottom;
    verts[1].Red   = static_cast<COLOR16>(GetRValue(botCol) << 8);
    verts[1].Green = static_cast<COLOR16>(GetGValue(botCol) << 8);
    verts[1].Blue  = static_cast<COLOR16>(GetBValue(botCol) << 8);
    verts[1].Alpha = 0xFF00;

    GRADIENT_RECT gRect = { 0, 1 };
    GradientFill(hdc, verts, 2, &gRect, 1, GRADIENT_FILL_RECT_V);

    if (!pressed && (rc.bottom - rc.top) >= 6) {
        // Subtle 1px inner warm top specular highlight for hammered-brass sheen
        const int inset = std::max(2, radius / 2);
        RECT specRc = { rc.left + inset, rc.top + 1, rc.right - inset, rc.top + 2 };
        AlphaFillRect(hdc, specRc, kBtnPrimarySpecular, hovered ? 125 : 95);
    }

    RestoreDC(hdc, saved);
    if (clipRgn) DeleteObject(clipRgn);

    const COLORREF rimCol = pressed ? RGB(0x63, 0x4B, 0x22)
                                    : (hovered ? RGB(0x9E, 0x7F, 0x45) : kBtnPrimaryEdge);
    DrawRoundRect(hdc, rc, radius, CLR_INVALID, rimCol, 1);
}

inline void DrawSleekStatusBar(
    HDC hdc,
    const RECT& trackRc,
    float ratio,
    COLORREF fillCol) noexcept
{
    if (trackRc.right <= trackRc.left || trackRc.bottom <= trackRc.top) return;
    ratio = std::clamp(ratio, 0.0f, 1.0f);
    const int trackH = std::max(1, static_cast<int>(trackRc.bottom - trackRc.top));
    const int rad = std::max(2, trackH / 2);

    DrawRoundRect(hdc, trackRc, rad, kBarTrack, CLR_INVALID, 0);
    if (ratio <= 0.001f) return;

    const int trackW = trackRc.right - trackRc.left;
    int fillW = static_cast<int>(static_cast<float>(trackW) * ratio + 0.5f);
    if (fillW < trackH && ratio > 0.0f) {
        fillW = std::min(trackW, trackH);
    }
    RECT fillRc = { trackRc.left, trackRc.top, trackRc.left + fillW, trackRc.bottom };
    DrawRoundRect(hdc, fillRc, rad, fillCol, CLR_INVALID, 0);
}

inline void AlphaRoundRect(HDC hdc, const RECT& rc, int radius, COLORREF color, BYTE alpha) noexcept {
    const int w = rc.right - rc.left;
    const int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0 || alpha == 0) return;
    HRGN rgn = CreateRoundRectRgn(rc.left, rc.top, rc.right + 1, rc.bottom + 1, radius * 2, radius * 2);
    if (!rgn) {
        AlphaFillRect(hdc, rc, color, alpha);
        return;
    }
    int saved = SaveDC(hdc);
    SelectClipRgn(hdc, rgn);
    AlphaFillRect(hdc, rc, color, alpha);
    RestoreDC(hdc, saved);
    DeleteObject(rgn);
}

inline void DrawPillBadge(HDC hdc, const RECT& rc, const wchar_t* text, HFONT font,
                          COLORREF bg, COLORREF fg, COLORREF border = CLR_INVALID, int radius = 0) noexcept {
    if (rc.right <= rc.left || rc.bottom <= rc.top) return;
    const int h = rc.bottom - rc.top;
    const int rad = (radius > 0) ? radius : std::max(4, h / 2);
    DrawRoundRect(hdc, rc, rad, bg, border, (border != CLR_INVALID) ? 1 : 0);
    if (text && text[0] != L'\0') {
        DrawTextStyled(hdc, text, rc, font, fg, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
}

// Smooth translucent concentric ring drawn via 32bpp premultiplied DIBSection (zero aliasing)
inline void DrawAlphaRing(HDC hdc, int cx, int cy, float radius, float thickness, COLORREF color, BYTE alpha) noexcept {
    if (radius <= 1.0f || thickness <= 0.25f || alpha == 0) return;
    const int pad = static_cast<int>(radius + thickness + 2.0f);
    const int dim = pad * 2 + 1;
    if (dim <= 0 || dim > 512) return;

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth       = dim;
    bmi.bmiHeader.biHeight      = -dim;
    bmi.bmiHeader.biPlanes      = 1;
    bmi.bmiHeader.biBitCount    = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    uint32_t* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, reinterpret_cast<void**>(&bits), nullptr, 0);
    if (!bmp || !bits) {
        if (bmp) DeleteObject(bmp);
        return;
    }

    const float halfT = thickness * 0.5f;
    const float cr = static_cast<float>(GetRValue(color));
    const float cg = static_cast<float>(GetGValue(color));
    const float cb = static_cast<float>(GetBValue(color));
    const float baseA = static_cast<float>(alpha) / 255.0f;

    for (int y = 0; y < dim; ++y) {
        const float dy = static_cast<float>(y - pad);
        uint32_t* row = bits + y * dim;
        for (int x = 0; x < dim; ++x) {
            const float dx = static_cast<float>(x - pad);
            const float d = std::sqrt(dx * dx + dy * dy);
            const float edgeDist = std::fabs(d - radius);
            if (edgeDist <= halfT + 1.0f) {
                float cov = std::clamp(halfT + 0.5f - edgeDist, 0.0f, 1.0f);
                float a = cov * baseA;
                uint32_t ai = static_cast<uint32_t>(a * 255.0f + 0.5f);
                uint32_t ri = static_cast<uint32_t>(cr * a + 0.5f);
                uint32_t gi = static_cast<uint32_t>(cg * a + 0.5f);
                uint32_t bi = static_cast<uint32_t>(cb * a + 0.5f);
                row[x] = (ai << 24) | (ri << 16) | (gi << 8) | bi;
            } else {
                row[x] = 0;
            }
        }
    }

    HDC srcDc = CreateCompatibleDC(hdc);
    if (srcDc) {
        HGDIOBJ old = SelectObject(srcDc, bmp);
        BLENDFUNCTION bf{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        AlphaBlend(hdc, cx - pad, cy - pad, dim, dim, srcDc, 0, 0, dim, dim, bf);
        SelectObject(srcDc, old);
        DeleteDC(srcDc);
    }
    DeleteObject(bmp);
}

// Smooth translucent filled glow circle via 32bpp premultiplied DIBSection
inline void DrawAlphaGlowDisc(HDC hdc, int cx, int cy, float radius, COLORREF color, BYTE centerAlpha) noexcept {
    if (radius <= 1.0f || centerAlpha == 0) return;
    const int pad = static_cast<int>(radius + 2.0f);
    const int dim = pad * 2 + 1;
    if (dim <= 0 || dim > 512) return;

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth       = dim;
    bmi.bmiHeader.biHeight      = -dim;
    bmi.bmiHeader.biPlanes      = 1;
    bmi.bmiHeader.biBitCount    = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    uint32_t* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, reinterpret_cast<void**>(&bits), nullptr, 0);
    if (!bmp || !bits) {
        if (bmp) DeleteObject(bmp);
        return;
    }

    const float cr = static_cast<float>(GetRValue(color));
    const float cg = static_cast<float>(GetGValue(color));
    const float cb = static_cast<float>(GetBValue(color));
    const float baseA = static_cast<float>(centerAlpha) / 255.0f;
    const float invR = 1.0f / radius;

    for (int y = 0; y < dim; ++y) {
        const float dy = static_cast<float>(y - pad);
        uint32_t* row = bits + y * dim;
        for (int x = 0; x < dim; ++x) {
            const float dx = static_cast<float>(x - pad);
            const float t = std::sqrt(dx * dx + dy * dy) * invR;
            if (t < 1.0f) {
                float falloff = (1.0f - t);
                float a = falloff * falloff * baseA;
                uint32_t ai = static_cast<uint32_t>(a * 255.0f + 0.5f);
                uint32_t ri = static_cast<uint32_t>(cr * a + 0.5f);
                uint32_t gi = static_cast<uint32_t>(cg * a + 0.5f);
                uint32_t bi = static_cast<uint32_t>(cb * a + 0.5f);
                row[x] = (ai << 24) | (ri << 16) | (gi << 8) | bi;
            } else {
                row[x] = 0;
            }
        }
    }

    HDC srcDc = CreateCompatibleDC(hdc);
    if (srcDc) {
        HGDIOBJ old = SelectObject(srcDc, bmp);
        BLENDFUNCTION bf{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        AlphaBlend(hdc, cx - pad, cy - pad, dim, dim, srcDc, 0, 0, dim, dim, bf);
        SelectObject(srcDc, old);
        DeleteDC(srcDc);
    }
    DeleteObject(bmp);
}

// Smooth anti-aliased CW circular countdown / progress ring starting at 12 o'clock
inline void DrawProgressRing(HDC hdc, int cx, int cy, float radius, float thickness,
                             float progress, COLORREF trackCol, COLORREF arcCol, BYTE trackAlpha = 140) noexcept {
    if (radius <= 2.0f || thickness <= 0.5f) return;
    progress = std::clamp(progress, 0.0f, 1.0f);
    const int pad = static_cast<int>(radius + thickness + 2.0f);
    const int dim = pad * 2 + 1;
    if (dim <= 0 || dim > 512) return;

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth       = dim;
    bmi.bmiHeader.biHeight      = -dim;
    bmi.bmiHeader.biPlanes      = 1;
    bmi.bmiHeader.biBitCount    = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    uint32_t* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, reinterpret_cast<void**>(&bits), nullptr, 0);
    if (!bmp || !bits) {
        if (bmp) DeleteObject(bmp);
        return;
    }

    const float halfT = thickness * 0.5f;
    const float tr = static_cast<float>(GetRValue(trackCol));
    const float tg = static_cast<float>(GetGValue(trackCol));
    const float tb = static_cast<float>(GetBValue(trackCol));
    const float taBase = static_cast<float>(trackAlpha) / 255.0f;

    const float ar = static_cast<float>(GetRValue(arcCol));
    const float ag = static_cast<float>(GetGValue(arcCol));
    const float ab = static_cast<float>(GetBValue(arcCol));
    constexpr float kTwoPi = 6.28318530717958647692f;
    constexpr float kHalfPi = 1.57079632679489661923f;
    const float arcAngle = progress * kTwoPi;

    for (int y = 0; y < dim; ++y) {
        const float dy = static_cast<float>(y - pad);
        uint32_t* row = bits + y * dim;
        for (int x = 0; x < dim; ++x) {
            const float dx = static_cast<float>(x - pad);
            const float d = std::sqrt(dx * dx + dy * dy);
            const float edgeDist = std::fabs(d - radius);
            if (edgeDist <= halfT + 1.0f) {
                const float cov = std::clamp(halfT + 0.5f - edgeDist, 0.0f, 1.0f);
                // Angle CW from 12 o'clock (dx=0, dy=-1)
                float ang = std::atan2(dy, dx) + kHalfPi;
                if (ang < 0.0f) ang += kTwoPi;
                const bool inArc = (progress >= 0.999f) || (progress > 0.001f && ang <= arcAngle);
                const float a = cov * (inArc ? 1.0f : taBase);
                const float rr = inArc ? ar : tr;
                const float gg = inArc ? ag : tg;
                const float bb = inArc ? ab : tb;
                uint32_t ai = static_cast<uint32_t>(a * 255.0f + 0.5f);
                uint32_t ri = static_cast<uint32_t>(rr * a + 0.5f);
                uint32_t gi = static_cast<uint32_t>(gg * a + 0.5f);
                uint32_t bi = static_cast<uint32_t>(bb * a + 0.5f);
                row[x] = (ai << 24) | (ri << 16) | (gi << 8) | bi;
            } else {
                row[x] = 0;
            }
        }
    }

    HDC srcDc = CreateCompatibleDC(hdc);
    if (srcDc) {
        HGDIOBJ old = SelectObject(srcDc, bmp);
        BLENDFUNCTION bf{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        AlphaBlend(hdc, cx - pad, cy - pad, dim, dim, srcDc, 0, 0, dim, dim, bf);
        SelectObject(srcDc, old);
        DeleteDC(srcDc);
    }
    DeleteObject(bmp);
}

} // namespace trainer::theme
