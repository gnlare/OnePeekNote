#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <vector>
#include "Settings.h"
#include "FlatControls.h"

class SettingsDialog {
public:
    // Returns true if user clicked Save/OK and settings were updated
    bool ShowModal(HWND hParent, HINSTANCE hInst, AppSettings& inOutSettings);

private:
    struct ConflictFlags {
        bool red1 = false;
        bool red2 = false;
    };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK GridProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT HandleMessage(UINT msg, WPARAM wp, LPARAM lp);
    LRESULT HandleGridMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

    void CreateControls(HINSTANCE hInst);
    void SwitchTab(int tabIndex); // 0 = General, 1 = Shortcuts
    void ApplyCapturedKey(UINT mods, UINT vk);
    void PaintGrid(HWND hwnd, HDC hdc);
    void UpdateThemeBrushes();
    void SyncShortcutScrollbar();

    HWND m_hwnd = nullptr;
    HWND m_parent = nullptr;
    HFONT m_font = nullptr;
    HFONT m_fontBold = nullptr;
    HBRUSH m_bgBrush = nullptr;
    HBRUSH m_contentBrush = nullptr;

    // Left vertical tabs
    HWND m_btnTabGeneral = nullptr;
    HWND m_btnTabShortcuts = nullptr;
    HWND m_btnTabSidePanel = nullptr;
    int m_activeTab = 0;

    // General controls
    HWND m_lblSectionFont = nullptr;
    FlatComboBox m_cmbFont;
    FlatComboBox m_cmbSize;

    HWND m_lblSectionTheme = nullptr;
    HWND m_radThemeSystem = nullptr;
    HWND m_radThemeLight = nullptr;
    HWND m_radThemeDark = nullptr;

    HWND m_lblSectionOther = nullptr;
    HWND m_chkLineNumbers = nullptr;
    HWND m_chkSaveSession = nullptr;

    // Side panel controls
    HWND m_lblSectionBookmark = nullptr;
    HWND m_chkBmLineNum = nullptr;
    HWND m_chkBmHighlight = nullptr;
    HWND m_lblSectionMemo = nullptr;
    HWND m_chkMemoLineNum = nullptr;
    HWND m_chkMemoSyncScroll = nullptr;
    HWND m_chkMemoHighlight = nullptr;

    // Shortcut controls
    HWND m_gridHwnd = nullptr;
    FlatScrollbar m_shortcutScroll;

    // Bottom buttons
    HWND m_btnReset = nullptr;
    HWND m_btnSave = nullptr;
    HWND m_btnCancel = nullptr;

    // Working copy (applied ONLY when Save is clicked)
    AppSettings m_working;
    std::vector<ConflictFlags> m_conflicts;
    int m_editRow = -1;
    int m_editSlot = -1; // 0 = key1, 1 = key2
    int m_scrollY = 0;

    bool m_saved = false;
    bool m_closed = false;
};
