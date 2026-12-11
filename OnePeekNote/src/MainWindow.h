#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <vector>
#include <memory>
#include <string>
#include "Theme.h"
#include "Settings.h"
#include "DocumentModel.h"
#include "CustomTabBar.h"
#include "DockPanel.h"
#include "FindReplaceDialog.h"
#include "FlatControls.h"

class MainWindow {
public:
    bool Create(HINSTANCE hInst, int nCmdShow);
    HWND GetHwnd() const { return m_hwnd; }
    HWND GetFindDialogHwnd() const { return m_findDlg.GetHwnd(); }
    bool HandleShortcutMessage(const MSG& msg);

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK RefContainerProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK LineGutterProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK MainEditorSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK RefEditorSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK TocListSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK MemoListSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK MemoEditSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK PanelSearchEditSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK MinimapProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK FloatingRefProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT HandleMessage(UINT msg, WPARAM wp, LPARAM lp);

    void CreateToolbar();
    void CreatePanelsAndEditors();
    void LayoutAll();
    void ApplyTheme();
    void PaintLineGutter(HDC hdc);
    int ComputeGutterIconWidth() const;
    int ComputeLineGutterWidth() const;
    void DrawToolbarIcon(const DRAWITEMSTRUCT* dis);
    // --- 문서별 에디터 / 위치표(앵커) ---
    HWND CreateMainEditorWindow();
    void EnsureDocEditor(int index);
    void DestroyDocEditor(DocumentData& d);
    void DestroyAllEditors();
    void SyncDocRtf(DocumentData& d);
    void SyncAllDocRtf();
    void BindAnchors(DocumentData& d);
    void SyncAnchors(bool refreshUi);
    void ScheduleAnchorSync();
    void MarkDocDirtyRange(DocumentData& doc, long minCp, long maxCp);
    long ParagraphStartCp(long cp) const;
    std::wstring ParagraphTextAtCp(long cp) const;
    long ParagraphNumberAtCp(long cp) const;
    long EntryCp(const Anchor& a, long fallback) const;
    void JumpToCp(long cp, bool focusEditor = true);
    bool ConfirmCloseDoc(int index);
    bool SaveDocAt(int index, bool saveAs);
    void RemoveDocAt(int index);
    void DoAutoSave();
    void InvalidateMinimapCache();
    void OnDpiInit();
    void ApplyLanguage();      // 언어 변경 후 이미 만들어진 창의 텍스트를 다시 설정
    void SyncMainScrollbar();
    void SyncRefScrollbar();
    void SyncTocScrollbar();
    void SyncMemoScrollbar();
    void SyncMemoEditScrollbar();
    void PushSideUndo();
    void UndoSidePanel();
    void TogglePanelSearch(int panelKind);
    void ExecutePanelSearch(int panelKind);
    void ClosePanelSearch(int panelKind);
    bool ComputeDockDrop(POINT screenPt, DockPanel* self, DockSide& outSide, int& outOrderIdx, RECT& outPreviewRect) const;
    void ShowDockPreview(const RECT& screenRect);
    void HideDockPreview();

    // Document management
    void SyncCurrentDocFromEditor();
    void LoadActiveDocToEditor();
    void RefreshDocTabBar();
    void RefreshTocList();
    void RefreshMemoList();
    void RefreshRefPanel();
    void UpdateTocPreview(TocEntry& entry, long nextBookmarkCp) const;
    void ShowBookmarkMenu(const RECT& btnRect);
    void ShowMemoMenu(const RECT& btnRect);
    void SyncMemoScrollWithEditor();
    void UpdateMemoHighlights();
    void PaintMemoOverlay(HDC hdc);
    void PaintMinimap(HDC hdc);
    void ScrollEditorFromMinimapY(int y);
    void PositionMemoEdit();
    void CommitMemoEdit();
    std::wstring SelectNearestWordAtCaret();

    void CmdNewFile();
    void CmdOpenFile();
    void OpenFilePath(const std::wstring& path);
    void CmdReopenFile();
    void CmdSaveFile(bool saveAs);
    bool IsUntitledEmptyDoc(int index) const;
    void CmdCloseTab(int index);
    void CmdCloseAll();
    void CmdToggleToc();
    void CmdToggleRef();
    void CmdToggleMemo();
    void CmdToggleMinimap();
    void CmdAddTocHeading();
    void CmdNavigateBookmark(bool next);
    void CmdAddMemo();
    void CmdOpenSettings();
    int ShowFlatMessageBox(HWND hParent, const wchar_t* text, const wchar_t* caption, UINT type);
    void ShowFileMenu();

    // Reference tab management
    void SyncCurrentRefFromEditor();
    void LoadActiveRefToEditor();
    void CmdAddRefTab();
    void CmdSelectRefTab(int index);
    void CmdCloseRefTab(int index);
    void CmdDetachRefTab(int index, POINT screenPt);
    void ReattachFloatingRef(HWND floatHwnd);
    bool PasteHtmlInRichEdit(HWND hRe);

    // Formatting
    HWND GetActiveEditor() const;
    void SyncToolbarFormatFromEditor();
    void ApplyFontFamily(const std::wstring& fontName);
    void ApplyFontSize(int ptSize);
    void ToggleCharEffect(DWORD mask, DWORD effect);
    void ClearFormattingAtSelectionOrBlock();
    void ShowTextColorMenu();
    void SetDefaultTextColor();
    void PickTextColor();
    void PickBackColor();

    // Find & Replace
    void DoFindNext(const std::wstring& query);
    void DoReplace(const std::wstring& query, const std::wstring& replacement);
    void DoReplaceAll(const std::wstring& query, const std::wstring& replacement);

    void ExecuteAction(ActionId action);
    void UpdateWindowTitle();

    HINSTANCE m_hInst = nullptr;
    HWND m_hwnd = nullptr;
    HFONT m_uiFont = nullptr;
    HFONT m_iconFont = nullptr;
    HFONT m_lineNumFont = nullptr;
    HBRUSH m_toolbarBrush = nullptr;
    HBRUSH m_panelBrush = nullptr;

    // Toolbar controls
    HWND m_tbFile = nullptr;
    HWND m_tbNew = nullptr;
    HWND m_tbOpen = nullptr;
    HWND m_tbSave = nullptr;
    HWND m_tbFind = nullptr;
    HWND m_tbToc = nullptr;
    HWND m_tbRef = nullptr;
    HWND m_tbMemo = nullptr;
    HWND m_tbMinimap = nullptr;
    HWND m_tbSettings = nullptr;
    FlatComboBox m_cmbFont;
    FlatComboBox m_cmbSize;
    HWND m_tbBold = nullptr;
    HWND m_tbItalic = nullptr;
    HWND m_tbTextColor = nullptr;
    HWND m_tbBackColor = nullptr;
    HWND m_tooltip = nullptr;
    std::vector<std::pair<HWND, const wchar_t*>> m_tips;   // (툴바 컨트롤, 한국어 원문 툴팁)

    // Main document tab bar & editor
    CustomTabBar m_docTabBar;
    HWND m_lineNumGutter = nullptr;
    HWND m_mainEditor = nullptr;
    FlatScrollbar m_mainScroll;
    WNDPROC m_origMainEditorProc = nullptr;
    HWND m_lastActiveEditor = nullptr;

    // Dock panels
    DockPanel m_tocPanel;
    HWND m_tocList = nullptr;
    HWND m_tocSearchEdit = nullptr;
    FlatScrollbar m_tocScroll;
    WNDPROC m_origTocListProc = nullptr;
    std::wstring m_tocSearchQuery;
    int m_tocSearchIdx = -1;

    DockPanel m_memoPanel;
    HWND m_memoList = nullptr;
    HWND m_memoEdit = nullptr;
    HWND m_memoSearchEdit = nullptr;
    FlatScrollbar m_memoScroll;
    FlatScrollbar m_memoEditScroll;
    WNDPROC m_origMemoListProc = nullptr;
    WNDPROC m_origMemoEditProc = nullptr;
    WNDPROC m_origPanelSearchProc = nullptr;
    std::wstring m_memoSearchQuery;
    int m_memoSearchIdx = -1;
    int m_activeMemoEditIdx = -1;
    int m_loadedMemoEditDoc = -1;
    int m_loadedMemoEditIdx = -1;
    int m_lastSyncedEditorFirstVis = -1;

    HWND m_minimapWnd = nullptr;
    bool m_minimapDragging = false;

    DockPanel m_refPanel;
    HWND m_refContainer = nullptr;
    HWND m_refSearchEdit = nullptr;
    CustomTabBar m_refTabBar;
    HWND m_refEditor = nullptr;
    FlatScrollbar m_refScroll;
    WNDPROC m_origRefEditorProc = nullptr;
    std::wstring m_refSearchQuery;
    std::vector<DockPanel*> m_dockOrder;
    HWND m_dockPreviewWnd = nullptr;

    struct FloatingRefWindow {
        HWND hwnd = nullptr;
        HWND editor = nullptr;
        HWND btnAttach = nullptr;
        FlatScrollbar scroll;
        WNDPROC origEdProc = nullptr;
        RefTabData data;
    };
    std::vector<std::unique_ptr<FloatingRefWindow>> m_floatingRefs;

    // Modeless Find/Replace dialog
    FindReplaceDialog m_findDlg;

    // State
    AppSettings m_settings;
    std::vector<DocumentData> m_docs;
    int m_activeDoc = 0;
    int m_untitledCounter = 1;
    int m_lastGutterDigits = 3;
    int m_prevLineCount = 1;
    bool m_suppressChange = false;

    // 성능: 미니맵 비트맵 캐시, 타이머
    HBITMAP m_mapCache = nullptr;
    int m_mapCacheW = 0, m_mapCacheH = 0;
    bool m_mapDirty = true;
    bool m_anchorSyncPending = false;
    bool m_tocHighlightByCaret = false;
    bool m_autoSaveDirty = false;
    ULONGLONG m_lastEditTick = 0;
    int m_dpi = 96;
};
