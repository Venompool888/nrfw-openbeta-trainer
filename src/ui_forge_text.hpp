// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// Non-commercial attribution license. 100% FREE / NOT FOR SALE. See LICENSE and NOTICE.
#pragma once

// The equipment tooltip has its own palette, independent of the brass editor.
namespace forge_ink {
inline constexpr COLORREF white = RGB(255, 255, 255);
inline constexpr COLORREF label = RGB(207, 206, 210);
inline constexpr COLORREF cyan = RGB(151, 253, 255);
inline constexpr COLORREF green = RGB(140, 231, 152);
inline constexpr COLORREF gold = RGB(255, 215, 114);
inline constexpr COLORREF curse = RGB(242, 158, 169);
inline constexpr COLORREF plagued = RGB(226, 184, 255);

inline COLORREF EffectColor(const nrfw::forge::Effect* def) {
    if (!def) return cyan;
    if (def->type == 2) return curse;
    if (def->type == 3 || def->type == 4) return gold;
    return def->Purple() ? plagued : cyan;
}

// Measure the complete line first so that changing ink never changes the
// line breaks or the spacing between a number, its sign and the percent mark.
inline void Draw(HDC dc, RECT box, std::wstring_view text, HFONT font, COLORREF base,
                 const nrfw::forge::Effect* def, bool english, bool detail = false) {
    const int width = box.right - box.left, height = box.bottom - box.top;
    if (text.empty() || width <= 0 || height <= 0) return;
    const auto oldFont = SelectObject(dc, font);
    const auto oldColor = SetTextColor(dc, base);
    const int oldMode = SetBkMode(dc, TRANSPARENT);
    const auto keyword = def ? std::wstring_view(def->Keyword(english)) : std::wstring_view{};
    const auto* stats = def && detail ? &(english ? def->detailStatsEn : def->detailStatsZh) : nullptr;
    const auto number = base == label ? white : base == curse ? curse : green;
    std::vector<int> dx(text.size());
    SIZE size{}, dots{};
    GetTextExtentPoint32W(dc, L"…", 1, &dots);
    GetTextExtentExPointW(dc, text.data(), int(text.size()), INT_MAX, nullptr, dx.data(), &size);
    const int lines = size.cx > width && size.cy * 2 <= height ? 2 : 1;
    int y = box.top + (height - size.cy * lines) / 2;
    auto offset = [&](size_t i) { return i ? dx[i - 1] : 0; };
    auto digit = [](wchar_t ch) { return ch >= L'0' && ch <= L'9'; };
    size_t start = 0;
    for (int line = 0; line < lines && start < text.size(); ++line) {
        const int left = offset(start);
        size_t end = start;
        while (end < text.size() && offset(end + 1) - left <= width) ++end;
        const bool ellipsis = end < text.size() && line == lines - 1;
        if (ellipsis) {
            while (end > start && offset(end) - left + dots.cx > width) --end;
        } else if (end < text.size()) {
            // Prefer a word boundary for English and keep Chinese rolls intact.
            const size_t space = text.rfind(L' ', end);
            if (english && space != text.npos && space > start) end = space;
            else {
                size_t cut = end;
                while (cut > start && (digit(text[cut]) || text[cut] == L'%' || text[cut] == L'.') &&
                       (digit(text[cut - 1]) || text[cut - 1] == L'.')) --cut;
                if (cut > start) end = cut;
            }
        }
        auto run = [&](size_t i, size_t len, COLORREF color) {
            if (!len) return;
            SetTextColor(dc, color);
            ExtTextOutW(dc, box.left + offset(i) - left, y, ETO_CLIPPED, &box, text.data() + i, UINT(len), nullptr);
        };
        size_t plain = start;
        for (size_t i = start; i < end;) {
            size_t len = 0;
            COLORREF color = white;
            const auto rest = text.substr(i);
            if (!keyword.empty() && rest.starts_with(keyword)) {
                len = keyword.size();
                color = gold;
            } else if (digit(text[i]) || ((text[i] == L'+' || text[i] == L'-') && i + 1 < end && digit(text[i + 1]))) {
                color = number;
                len = 1;
                while (i + len < end && digit(text[i + len])) ++len;
                if (i + len + 1 < end && text[i + len] == L'.' && digit(text[i + len + 1])) {
                    ++len;
                    while (i + len < end && digit(text[i + len])) ++len;
                }
                if (i + len < end && (text[i + len] == L'%' || text[i + len] == L'％')) ++len;
            } else if (stats) {
                for (const auto& stat : *stats) if (rest.starts_with(stat)) len = std::max(len, stat.size());
            }
            if (!len) { ++i; continue; }
            run(plain, i - plain, base);
            len = std::min(len, end - i);
            run(i, len, color);
            i += len;
            plain = i;
        }
        run(plain, end - plain, base);
        if (ellipsis) {
            SetTextColor(dc, base);
            ExtTextOutW(dc, box.left + offset(end) - left, y, ETO_CLIPPED, &box, L"…", 1, nullptr);
        }
        start = end;
        while (start < text.size() && text[start] == L' ') ++start;
        y += size.cy;
    }
    SetBkMode(dc, oldMode);
    SetTextColor(dc, oldColor);
    SelectObject(dc, oldFont);
}
} // namespace forge_ink
