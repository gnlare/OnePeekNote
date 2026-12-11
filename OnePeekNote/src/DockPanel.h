#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <string>
#include <functional>
#include "Theme.h"

enum class DockSide {
    Left = 0,
    Right = 1,
    Floating = 2
};

enum class DockIconType {
    None = 0,
    Bookmark,
    Reference,
    Memo
};

// Dockable / Movable panel that explicitly cannot be tab-merged with other panels.
class DockPanel {
public:
    bool Create(HWND hMainOwner, HINSTANCE hInst, const std::wstring& title, DockSide initialSide, int defaultWidth);
    HWND GetHwnd() const { return m_hwnd; }
    HWND GetContentHost() const { return m_hwnd; }

    void SetChildContent(HWND hChild);
    void SetVisible(bool visible);
    bool IsVisible() const { return m_visible; }

    DockSide GetDockSide() const { return m_side; }
    void SetTitle(const std::wstring& title) { m_title = title; if (m_hwnd) InvalidateRect(m_hwnd, nullptr, FALSE); }
    int GetWidth() const { return m_dockWidth; }
    void SetWidth(int w) { m_dockWidth = w; }
    void SetDockSide(DockSide side, const RECT* floatRect = nullptr);
    void SetTheme(AppTheme theme);
    void SetIconType(DockIconType iconType) { m_iconType = iconType; }
    void SetShowMenuButton(bool show) { m_showMenuBtn = show; }
    void SetShowAddButton(bool show) { m_showAddBtn = show; }
    void SetShowFindButton(bool show) { m_showFindBtn = show; }
    void SetSearchChild(HWND hSearch) { m_searchChild = hSearch; }
    void SetSearchVisible(bool visible);
    bool IsSearchVisible() const { return m_topReserved > 0; }

    // Called by MainWindow during layout when docked
    void LayoutDocked(const RECT& rc);
    RECT GetContentRect() const;

    std::function<void()> onLayoutChanged;
    std::function<void()> onCloseRequested;
    std::function<void(RECT btnScreenRect)> onMenuRequested;
    std::function<void()> onAddRequested;
    std::function<void()> onFindRequested;
    // Asks MainWindow where to dock when user finishes dragging floating/docked panel
    std::function<DockSide(POINT screenPt, DockPanel* self)> onDropCheck;
    std::function<void(POINT screenPt, DockPanel* self)> onDragMove;
    std::function<void()> onDragEnd;

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT HandleMessage(UINT msg, WPARAM wp, LPARAM lp);

    void UpdateChildLayout();
    void PaintHeader(HDC hdc);

    HWND m_mainOwner = nullptr;
    HWND m_hwnd = nullptr;
    HWND m_child = nullptr;
    HWND m_searchChild = nullptr;
    HFONT m_font = nullptr;
    std::wstring m_title;
    DockSide m_side = DockSide::Left;
    DockIconType m_iconType = DockIconType::None;
    AppTheme m_theme = AppTheme::Light;
    bool m_visible = false;
    int m_dockWidth = 240;
    const int m_headerHeight = Sc(28);
    int m_topReserved = 0;

    RECT m_btnDockToggle = {};
    RECT m_btnClose = {};
    RECT m_btnMenu = {};
    RECT m_btnFind = {};
    RECT m_btnAdd = {};
    int m_titleRight = 0;
    bool m_showMenuBtn = false;
    bool m_showFindBtn = false;
    bool m_showAddBtn = false;
    bool m_dragging = false;
    bool m_resizing = false;
    POINT m_dragStartScreen = {};
    POINT m_dragOffset = {};
    int m_resizeStartWidth = 0;
};
