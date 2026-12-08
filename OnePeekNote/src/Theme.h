#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>

enum class AppTheme {
    System = 0,
    Light = 1,
    Dark = 2
};

inline bool IsSystemDarkTheme() {
    DWORD value = 1;
    DWORD size = sizeof(value);
    if (RegGetValueW(
            HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            L"AppsUseLightTheme",
            RRF_RT_REG_DWORD,
            nullptr,
            &value,
            &size) == ERROR_SUCCESS) {
        return value == 0;
    }
    return false;
}

inline AppTheme ResolveTheme(AppTheme theme) {
    if (theme == AppTheme::System) {
        return IsSystemDarkTheme() ? AppTheme::Dark : AppTheme::Light;
    }
    return theme;
}

struct ThemeColors {
    COLORREF bgMain;
    COLORREF bgToolbar;
    COLORREF bgTabBar;
    COLORREF bgTabActive;
    COLORREF bgTabInactive;
    COLORREF bgTabHover;
    COLORREF bgPanel;
    COLORREF bgPanelHeader;
    COLORREF bgEditor;
    COLORREF bgControl;
    COLORREF textPrimary;
    COLORREF textSecondary;
    COLORREF border;
    COLORREF accent;
    COLORREF closeHoverBg;
    COLORREF dirtyDot;
    COLORREF conflictRed;
    COLORREF conflictText;
    COLORREF editorTextDefault;
};

inline ThemeColors GetThemeColors(AppTheme theme) {
    if (ResolveTheme(theme) == AppTheme::Dark) {
        return ThemeColors{
            RGB(30, 30, 30),      // bgMain
            RGB(37, 37, 38),      // bgToolbar
            RGB(32, 32, 32),      // bgTabBar
            RGB(45, 45, 48),      // bgTabActive
            RGB(32, 32, 32),      // bgTabInactive
            RGB(52, 52, 56),      // bgTabHover
            RGB(37, 37, 38),      // bgPanel
            RGB(48, 48, 52),      // bgPanelHeader
            RGB(28, 28, 30),      // bgEditor
            RGB(45, 45, 48),      // bgControl
            RGB(235, 235, 235),   // textPrimary
            RGB(165, 165, 165),   // textSecondary
            RGB(68, 68, 72),      // border
            RGB(0, 122, 204),     // accent
            RGB(75, 75, 80),      // closeHoverBg
            RGB(220, 220, 220),   // dirtyDot
            RGB(185, 45, 45),     // conflictRed
            RGB(255, 255, 255),   // conflictText
            RGB(255, 255, 255)    // editorTextDefault
        };
    }
    return ThemeColors{
        RGB(243, 243, 243),   // bgMain
        RGB(248, 248, 248),   // bgToolbar
        RGB(232, 232, 232),   // bgTabBar
        RGB(255, 255, 255),   // bgTabActive
        RGB(232, 232, 232),   // bgTabInactive
        RGB(220, 220, 220),   // bgTabHover
        RGB(246, 246, 246),   // bgPanel
        RGB(230, 230, 234),   // bgPanelHeader
        RGB(255, 255, 255),   // bgEditor
        RGB(255, 255, 255),   // bgControl
        RGB(25, 25, 25),      // textPrimary
        RGB(100, 100, 100),   // textSecondary
        RGB(204, 204, 204),   // border
        RGB(0, 103, 192),     // accent
        RGB(210, 210, 215),   // closeHoverBg
        RGB(45, 45, 45),      // dirtyDot
        RGB(245, 120, 120),   // conflictRed
        RGB(25, 25, 25),      // conflictText
        RGB(0, 0, 0)          // editorTextDefault
    };
}

inline void ApplyWindowDarkTitleBar(HWND hwnd, AppTheme theme) {
    BOOL dark = (ResolveTheme(theme) == AppTheme::Dark) ? TRUE : FALSE;
    constexpr DWORD DWMWA_IMMERSIVE_DARK = 20;
    DwmSetWindowAttribute(hwnd, DWMWA_IMMERSIVE_DARK, &dark, sizeof(dark));
}

inline LRESULT CALLBACK FlatButtonHoverProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    WNDPROC orig = reinterpret_cast<WNDPROC>(GetPropW(hwnd, L"OPN_ORIG_PROC"));
    switch (msg) {
    case WM_MOUSEMOVE: {
        if (!GetPropW(hwnd, L"OPN_HOVER")) {
            SetPropW(hwnd, L"OPN_HOVER", reinterpret_cast<HANDLE>(1));
            TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
            TrackMouseEvent(&tme);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        break;
    }
    case WM_MOUSELEAVE:
        if (GetPropW(hwnd, L"OPN_HOVER")) {
            RemovePropW(hwnd, L"OPN_HOVER");
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        break;
    case WM_NCDESTROY:
        RemovePropW(hwnd, L"OPN_HOVER");
        RemovePropW(hwnd, L"OPN_ORIG_PROC");
        if (orig) SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(orig));
        break;
    }
    return orig ? CallWindowProcW(orig, hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

inline void AttachFlatButtonHover(HWND hwnd) {
    if (!hwnd || GetPropW(hwnd, L"OPN_ORIG_PROC")) return;
    WNDPROC orig = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(FlatButtonHoverProc)));
    SetPropW(hwnd, L"OPN_ORIG_PROC", reinterpret_cast<HANDLE>(orig));
}

inline void DrawFlatButtonBase(const DRAWITEMSTRUCT* dis, AppTheme theme,
                               bool isPrimary = false, bool isToolbar = false, bool isActiveTab = false) {
    if (!dis) return;
    ThemeColors c = GetThemeColors(theme);
    bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    bool hover = GetPropW(dis->hwndItem, L"OPN_HOVER") != nullptr;
    bool disabled = (dis->itemState & ODS_DISABLED) != 0;

    COLORREF bg = isToolbar ? c.bgToolbar : c.bgControl;
    COLORREF borderCol = c.border;

    if (isActiveTab) {
        bg = c.bgTabActive;
    } else if (isPrimary) {
        bg = c.accent;
        borderCol = c.accent;
        if (pressed || hover) {
            // Subtle brightness shift on hover/press
            int d = pressed ? -24 : 18;
            auto clamp = [](int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); };
            bg = RGB(clamp(GetRValue(c.accent) + d),
                     clamp(GetGValue(c.accent) + d),
                     clamp(GetBValue(c.accent) + d));
        }
    } else if (pressed) {
        bg = c.closeHoverBg;
    } else if (hover) {
        bg = c.bgTabHover;
    } else if (isToolbar) {
        bg = c.bgToolbar;
    }

    HBRUSH br = CreateSolidBrush(bg);
    FillRect(dis->hDC, &dis->rcItem, br);
    DeleteObject(br);

    if (isActiveTab) {
        HBRUSH acc = CreateSolidBrush(c.accent);
        RECT accR = { dis->rcItem.left, dis->rcItem.top + 4, dis->rcItem.left + 3, dis->rcItem.bottom - 4 };
        FillRect(dis->hDC, &accR, acc);
        DeleteObject(acc);
    } else if (!isToolbar || hover || pressed) {
        HPEN pen = CreatePen(PS_SOLID, 1, isToolbar ? c.border : borderCol);
        HPEN oldP = (HPEN)SelectObject(dis->hDC, pen);
        HBRUSH oldB = (HBRUSH)SelectObject(dis->hDC, GetStockObject(NULL_BRUSH));
        Rectangle(dis->hDC, dis->rcItem.left, dis->rcItem.top, dis->rcItem.right, dis->rcItem.bottom);
        SelectObject(dis->hDC, oldB);
        SelectObject(dis->hDC, oldP);
        DeleteObject(pen);
    }

    if (!isToolbar) {
        wchar_t text[128] = {};
        GetWindowTextW(dis->hwndItem, text, 128);
        SetBkMode(dis->hDC, TRANSPARENT);
        SetTextColor(dis->hDC, isPrimary ? RGB(255, 255, 255) : (disabled ? c.textSecondary : c.textPrimary));
        RECT tr = dis->rcItem;
        DrawTextW(dis->hDC, text, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}
