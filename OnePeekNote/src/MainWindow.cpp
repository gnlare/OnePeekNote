#include "MainWindow.h"
#include "SettingsDialog.h"
#include "ColorPickerDialog.h"
#include "../res/resource.h"
#include <commctrl.h>
#include <commdlg.h>
#include <richedit.h>
#include <shellapi.h>
#include <shlobj.h>
#include <ole2.h>
#include <algorithm>
#include <cmath>

static const wchar_t* kMainWndClass = L"OnePeekNoteMainWindow";
static const wchar_t* kRefContainerClass = L"OnePeekNoteRefContainer";
static const wchar_t* kLineGutterClass = L"OnePeekNoteLineGutter";
static const wchar_t* kFloatingRefClass = L"OnePeekNoteFloatingRef";
static const wchar_t* kMinimapClass = L"OnePeekNoteMinimap";

enum {
    IDC_TB_FILE = 1001,
    IDC_TB_NEW,
    IDC_TB_OPEN,
    IDC_TB_SAVE,
    IDC_TB_FIND,
    IDC_TB_TOC,
    IDC_TB_REF,
    IDC_TB_MEMO,
    IDC_TB_MINIMAP,
    IDC_TB_SETTINGS,
    IDC_TB_FONT,
    IDC_TB_SIZE,
    IDC_TB_BOLD,
    IDC_TB_ITALIC,
    IDC_TB_TEXTCOLOR,
    IDC_TB_BACKCOLOR,

    IDC_DOC_TABBAR = 1100,
    IDC_MAIN_EDITOR,
    IDC_TOC_LIST,
    IDC_REF_TABBAR,
    IDC_REF_EDITOR,
    IDC_MEMO_LIST,
    IDC_MEMO_EDIT,
    IDC_TOC_SEARCH_EDIT,
    IDC_MEMO_SEARCH_EDIT,
    IDC_REF_SEARCH_EDIT,

    IDM_FILE_NEW = 2001,
    IDM_FILE_OPEN,
    IDM_FILE_REOPEN,
    IDM_FILE_SAVE,
    IDM_FILE_SAVEAS,
    IDM_FILE_CLOSE,
    IDM_FILE_CLOSEALL,
    IDM_FILE_EXIT,
    IDM_TEXTCOLOR_DEFAULT,
    IDM_TEXTCOLOR_PICK,
    IDM_TOC_SELECT_RANGE,
    IDM_TOC_DELETE,
    IDM_EDITOR_CLEAR_FORMAT,
    IDM_EDITOR_ADD_MEMO,
    IDM_MEMO_DELETE,
    IDM_BM_EXPAND_ALL,
    IDM_BM_COLLAPSE_ALL,
    IDM_BM_TOGGLE_LINENUM,
    IDM_BM_TOGGLE_HIGHLIGHT,
    IDM_MEMO_EXPAND_ALL,
    IDM_MEMO_COLLAPSE_ALL,
    IDM_MEMO_TOGGLE_LINENUM,
    IDM_MEMO_TOGGLE_SYNCSCROLL,
    IDM_MEMO_TOGGLE_HIGHLIGHT,
    IDC_FLOAT_REF_ATTACH = 2050,
    IDC_FLOAT_REF_EDITOR = 2051,
    IDM_RECENT_BASE = 2100 // up to 2109
};

static std::wstring GetSessionFilePath() {
    std::wstring cfg = GetSettingsFilePath();
    size_t dot = cfg.find_last_of(L'.');
    if (dot != std::wstring::npos) return cfg.substr(0, dot) + L".session";
    return cfg + L".session";
}

static const int kToolbarHeight = 40;
static const int kTabBarHeight = 32;

static HHOOK g_msgBoxHook = nullptr;
static HWND g_msgBoxParent = nullptr;

static LRESULT CALLBACK CenteredMsgBoxCbtProc(int nCode, WPARAM wp, LPARAM lp) {
    if (nCode == HCBT_ACTIVATE && g_msgBoxParent && IsWindow(g_msgBoxParent)) {
        HWND hBox = reinterpret_cast<HWND>(wp);
        RECT pr = {}, mr = {};
        GetWindowRect(g_msgBoxParent, &pr);
        GetWindowRect(hBox, &mr);
        int x = pr.left + ((pr.right - pr.left) - (mr.right - mr.left)) / 2;
        int y = pr.top + ((pr.bottom - pr.top) - (mr.bottom - mr.top)) / 2;
        SetWindowPos(hBox, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        UnhookWindowsHookEx(g_msgBoxHook);
        g_msgBoxHook = nullptr;
        g_msgBoxParent = nullptr;
    }
    return CallNextHookEx(g_msgBoxHook, nCode, wp, lp);
}

static int CenteredMessageBox(HWND hParent, const wchar_t* text, const wchar_t* caption, UINT type) {
    g_msgBoxParent = hParent;
    g_msgBoxHook = SetWindowsHookExW(WH_CBT, CenteredMsgBoxCbtProc, nullptr, GetCurrentThreadId());
    int res = MessageBoxW(hParent, text, caption, type);
    if (g_msgBoxHook) {
        UnhookWindowsHookEx(g_msgBoxHook);
        g_msgBoxHook = nullptr;
        g_msgBoxParent = nullptr;
    }
    return res;
}

static void RegisterOnePeekFileAssociation() {
    wchar_t exePath[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, exePath, MAX_PATH) == 0) return;

    auto setRegStr = [](const wchar_t* subKey, const std::wstring& val, bool& changed) {
        HKEY hKey = nullptr;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, subKey, 0, nullptr, 0, KEY_READ | KEY_WRITE, nullptr, &hKey, nullptr) == ERROR_SUCCESS) {
            wchar_t existing[MAX_PATH * 2] = {};
            DWORD sz = sizeof(existing);
            DWORD type = 0;
            bool same = (RegQueryValueExW(hKey, nullptr, nullptr, &type, reinterpret_cast<LPBYTE>(existing), &sz) == ERROR_SUCCESS &&
                         type == REG_SZ && val == existing);
            if (!same) {
                RegSetValueExW(hKey, nullptr, 0, REG_SZ,
                    reinterpret_cast<const BYTE*>(val.c_str()),
                    static_cast<DWORD>((val.size() + 1) * sizeof(wchar_t)));
                changed = true;
            }
            RegCloseKey(hKey);
        }
    };

    bool changed = false;
    setRegStr(L"Software\\Classes\\.1pn", L"OnePeekNote.Document", changed);
    setRegStr(L"Software\\Classes\\OnePeekNote.Document", L"OnePeek Note 문서", changed);
    setRegStr(L"Software\\Classes\\OnePeekNote.Document\\DefaultIcon",
        std::wstring(L"\"") + exePath + L"\",-" + std::to_wstring(IDI_FILE_ICON), changed);
    setRegStr(L"Software\\Classes\\OnePeekNote.Document\\shell\\open\\command",
        std::wstring(L"\"") + exePath + L"\" \"%1\"", changed);

    if (changed) {
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    }
}

bool MainWindow::Create(HINSTANCE hInst, int nCmdShow) {
    m_hInst = hInst;
    m_settings.Load(GetSettingsFilePath());
    RegisterOnePeekFileAssociation();

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON,
        32, 32, LR_SHARED);
    wc.hIconSm = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON,
        32, 32, LR_SHARED);
    wc.lpszClassName = kMainWndClass;
    wc.style = CS_HREDRAW | CS_VREDRAW;
    RegisterClassExW(&wc);

    WNDCLASSEXW rwc = {};
    rwc.cbSize = sizeof(rwc);
    rwc.lpfnWndProc = RefContainerProc;
    rwc.hInstance = hInst;
    rwc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    rwc.lpszClassName = kRefContainerClass;
    rwc.style = CS_HREDRAW | CS_VREDRAW;
    RegisterClassExW(&rwc);

    WNDCLASSEXW lwc = {};
    lwc.cbSize = sizeof(lwc);
    lwc.lpfnWndProc = LineGutterProc;
    lwc.hInstance = hInst;
    lwc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    lwc.lpszClassName = kLineGutterClass;
    lwc.style = CS_HREDRAW | CS_VREDRAW;
    RegisterClassExW(&lwc);

    WNDCLASSEXW fwc = {};
    fwc.cbSize = sizeof(fwc);
    fwc.lpfnWndProc = FloatingRefProc;
    fwc.hInstance = hInst;
    fwc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    fwc.lpszClassName = kFloatingRefClass;
    fwc.style = CS_HREDRAW | CS_VREDRAW;
    RegisterClassExW(&fwc);

    WNDCLASSEXW mwc = {};
    mwc.cbSize = sizeof(mwc);
    mwc.lpfnWndProc = MinimapProc;
    mwc.hInstance = hInst;
    mwc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    mwc.lpszClassName = kMinimapClass;
    mwc.style = CS_HREDRAW | CS_VREDRAW;
    RegisterClassExW(&mwc);

    std::wstring sysFont = GetSystemDefaultFontName();
    m_uiFont = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, sysFont.c_str());
    m_iconFont = CreateFontW(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, L"Segoe UI Symbol");
    {
        HDC hdcScreen = GetDC(nullptr);
        int dpiY = GetDeviceCaps(hdcScreen, LOGPIXELSY);
        ReleaseDC(nullptr, hdcScreen);
        m_lineNumFont = CreateFontW(-MulDiv(6, dpiY, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_SWISS, L"맑은 고딕");
    }

    int initX = CW_USEDEFAULT, initY = CW_USEDEFAULT, initW = 1280, initH = 820;
    int initShowCmd = nCmdShow;
    {
        POINT curPt = {};
        GetCursorPos(&curPt);
        HMONITOR hCurMon = MonitorFromPoint(curPt, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFOEXW curMi = {};
        curMi.cbSize = sizeof(curMi);
        if (GetMonitorInfoW(hCurMon, &curMi)) {
            RECT work = curMi.rcWork;
            int monW = work.right - work.left;
            int monH = work.bottom - work.top;
            if (m_settings.hasWindowPlacement) {
                initW = std::max(800, std::min(monW, m_settings.winW));
                initH = std::max(400, std::min(monH, m_settings.winH));
                if (m_settings.winMonitorName == curMi.szDevice) {
                    initX = std::max((int)work.left, std::min((int)work.right - initW, m_settings.winX));
                    initY = std::max((int)work.top, std::min((int)work.bottom - initH, m_settings.winY));
                } else {
                    initX = work.left + (monW - initW) / 2;
                    initY = work.top + (monH - initH) / 2;
                }
                if (m_settings.winMaximized) {
                    initShowCmd = SW_SHOWMAXIMIZED;
                }
            }
        }
    }

    m_hwnd = CreateWindowExW(
        0, kMainWndClass, L"OnePeek Note",
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        initX, initY, initW, initH,
        nullptr, nullptr, hInst, this);

    if (!m_hwnd) return false;

    CreateToolbar();
    CreatePanelsAndEditors();
    DragAcceptFiles(m_hwnd, TRUE);

    m_findDlg.Create(m_hwnd, hInst);
    m_findDlg.onFindNext = [this](const std::wstring& q) { DoFindNext(q); };
    m_findDlg.onReplace = [this](const std::wstring& q, const std::wstring& r) { DoReplace(q, r); };
    m_findDlg.onReplaceAll = [this](const std::wstring& q, const std::wstring& r) { DoReplaceAll(q, r); };

    // Restore previous session if enabled, otherwise start with 1 empty document
    if (m_settings.saveSession && LoadSessionFromFile(GetSessionFilePath(), m_docs, m_activeDoc) && !m_docs.empty()) {
        for (const auto& d : m_docs) {
            if (d.displayName.rfind(L"Note", 0) == 0 && d.displayName.size() > 4) {
                try {
                    int n = std::stoi(d.displayName.substr(4));
                    if (n >= m_untitledCounter) m_untitledCounter = n + 1;
                } catch (...) {}
            }
        }
        LoadActiveDocToEditor();
        RefreshDocTabBar();
        UpdateWindowTitle();
    } else {
        CmdNewFile();
    }
    ApplyTheme();
    LayoutAll();
    m_prevLineCount = (int)SendMessageW(m_mainEditor, EM_GETLINECOUNT, 0, 0);
    if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
        const auto& d = m_docs[m_activeDoc];
        CHARRANGE cr = { d.selStart, d.selEnd };
        SendMessageW(m_mainEditor, EM_EXSETSEL, 0, (LPARAM)&cr);
        int curFirst = (int)SendMessageW(m_mainEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
        if (d.firstVisibleLine != curFirst) {
            SendMessageW(m_mainEditor, EM_LINESCROLL, 0, d.firstVisibleLine - curFirst);
        }
        SyncMainScrollbar();
    }

    // Open any file passed via command line (e.g. double-clicking a .1pn file)
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            if (argv[i] && argv[i][0] != L'-' && GetFileAttributesW(argv[i]) != INVALID_FILE_ATTRIBUTES) {
                OpenFilePath(argv[i]);
            }
        }
        LocalFree(argv);
    }

    ShowWindow(m_hwnd, initShowCmd);
    UpdateWindow(m_hwnd);
    return true;
}

void MainWindow::CreateToolbar() {
    m_tooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
        WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
        CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
        m_hwnd, nullptr, m_hInst, nullptr);

    auto addTooltip = [&](HWND ctrl, const wchar_t* text) {
        TOOLINFOW ti = {};
        ti.cbSize = sizeof(ti);
        ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
        ti.hwnd = m_hwnd;
        ti.uId = reinterpret_cast<UINT_PTR>(ctrl);
        ti.lpszText = const_cast<LPWSTR>(text);
        SendMessageW(m_tooltip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
    };

    int x = 6;
    const int y = 5;
    const int h = 30;
    auto mkBtn = [&](int id, const wchar_t* glyph, const wchar_t* tip, int w = 32, bool useUiFont = false) {
        HWND b = CreateWindowExW(0, L"BUTTON", glyph,
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            x, y, w, h, m_hwnd, reinterpret_cast<HMENU>((INT_PTR)id), m_hInst, nullptr);
        SendMessageW(b, WM_SETFONT, (WPARAM)(useUiFont ? m_uiFont : m_iconFont), TRUE);
        AttachFlatButtonHover(b);
        addTooltip(b, tip);
        x += w + 2;
        return b;
    };

    // Icon toolbar buttons (left -> right matching spec)
    m_tbFile     = mkBtn(IDC_TB_FILE,     L"☰",  L"파일 메뉴");
    m_tbNew      = mkBtn(IDC_TB_NEW,      L"📄", L"새 파일");
    m_tbOpen     = mkBtn(IDC_TB_OPEN,     L"📂", L"열기");
    m_tbSave     = mkBtn(IDC_TB_SAVE,     L"💾", L"저장");
    m_tbFind     = mkBtn(IDC_TB_FIND,     L"🔍", L"찾기 / 바꾸기");
    m_tbToc      = mkBtn(IDC_TB_TOC,      L"📑", L"책갈피 보기");
    m_tbRef      = mkBtn(IDC_TB_REF,      L"📌", L"참고 보기");
    m_tbMemo     = mkBtn(IDC_TB_MEMO,     L"",   L"메모 보기");
    m_tbMinimap  = mkBtn(IDC_TB_MINIMAP,  L"",   L"미니맵 보기");
    m_tbSettings = mkBtn(IDC_TB_SETTINGS, L"⚙",  L"설정");

    x += 8;

    // Font family flat dropdown
    m_cmbFont.Create(m_hwnd, m_hInst, IDC_TB_FONT, x, y + 2, 130, 26, m_uiFont);
    const wchar_t* fonts[] = { L"맑은 고딕", L"굴림", L"돋움", L"바탕", L"Consolas", L"Segoe UI", L"Arial", L"D2Coding" };
    for (const auto* f : fonts) m_cmbFont.AddItem(f);
    m_cmbFont.SelectByText(m_settings.defaultFontName);
    m_cmbFont.onSelectionChanged = [this](int, const std::wstring& text) {
        ApplyFontFamily(text);
    };
    addTooltip(m_cmbFont.GetHwnd(), L"글꼴");
    x += 134;

    // Font size flat dropdown
    m_cmbSize.Create(m_hwnd, m_hInst, IDC_TB_SIZE, x, y + 2, 58, 26, m_uiFont);
    const int sizes[] = { 8, 9, 10, 11, 12, 14, 16, 18, 20, 24, 28, 36 };
    for (int s : sizes) {
        m_cmbSize.AddItem(std::to_wstring(s));
    }
    m_cmbSize.SelectByText(std::to_wstring(m_settings.defaultFontSize));
    m_cmbSize.onSelectionChanged = [this](int, const std::wstring& text) {
        try { ApplyFontSize(std::stoi(text)); } catch (...) {}
    };
    addTooltip(m_cmbSize.GetHwnd(), L"글꼴 크기");
    x += 64;

    m_tbBold      = mkBtn(IDC_TB_BOLD,      L"B",  L"굵게 (Bold)", 30, true);
    m_tbItalic    = mkBtn(IDC_TB_ITALIC,    L"I",  L"기울임 (Italic)", 30, true);
    m_tbTextColor = mkBtn(IDC_TB_TEXTCOLOR, L"A",  L"글자색", 32, true);
    m_tbBackColor = mkBtn(IDC_TB_BACKCOLOR, L"🖍", L"배경색", 34, false);
}

void MainWindow::CreatePanelsAndEditors() {
    // 1. Main Document Tab Bar (max tab width = 200px)
    m_docTabBar.Create(m_hwnd, m_hInst, IDC_DOC_TABBAR, false, 200);
    m_docTabBar.onSelectTab = [this](int idx) {
        if (idx == m_activeDoc || idx < 0 || idx >= (int)m_docs.size()) return;
        SyncCurrentDocFromEditor();
        m_activeDoc = idx;
        LoadActiveDocToEditor();
        RefreshDocTabBar();
        UpdateWindowTitle();
    };
    m_docTabBar.onCloseTab = [this](int idx) { CmdCloseTab(idx); };
    m_docTabBar.onReorderTab = [this](int from, int to) {
        if (from < 0 || from >= (int)m_docs.size() || to < 0 || to >= (int)m_docs.size() || from == to) return;
        SyncCurrentDocFromEditor();
        DocumentData moved = std::move(m_docs[from]);
        m_docs.erase(m_docs.begin() + from);
        m_docs.insert(m_docs.begin() + to, std::move(moved));
        if (m_activeDoc == from) m_activeDoc = to;
        else if (from < m_activeDoc && to >= m_activeDoc) --m_activeDoc;
        else if (from > m_activeDoc && to <= m_activeDoc) ++m_activeDoc;
        RefreshDocTabBar();
    };

    // 2. Line number gutter & Main RichEdit 4.1 Editor (word-wrap enabled)
    m_lineNumGutter = CreateWindowExW(
        0, kLineGutterClass, L"",
        WS_CHILD | (m_settings.showLineNumbers ? WS_VISIBLE : 0),
        0, 0, 44, 400, m_hwnd, nullptr, m_hInst, this);

    m_mainEditor = CreateWindowExW(
        0, MSFTEDIT_CLASS, L"",
        WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL | ES_NOHIDESEL | ES_WANTRETURN,
        0, 0, 400, 400, m_hwnd, (HMENU)IDC_MAIN_EDITOR, m_hInst, nullptr);
    SendMessageW(m_mainEditor, EM_SETEVENTMASK, 0, ENM_CHANGE | ENM_SELCHANGE | ENM_SCROLL | ENM_UPDATE);
    SendMessageW(m_mainEditor, EM_EXLIMITTEXT, 0, 0x7FFFFFFE);
    SendMessageW(m_mainEditor, EM_SETTARGETDEVICE, 0, 0);
    SendMessageW(m_mainEditor, EM_SHOWSCROLLBAR, SB_VERT, FALSE);
    {
        LRESULT lo = SendMessageW(m_mainEditor, EM_GETLANGOPTIONS, 0, 0);
        SendMessageW(m_mainEditor, EM_SETLANGOPTIONS, 0, lo & ~(IMF_AUTOFONT | IMF_DUALFONT));
    }
    RevokeDragDrop(m_mainEditor);
    DragAcceptFiles(m_mainEditor, TRUE);
    SetPropW(m_mainEditor, L"OPN_MAIN", this);
    m_origMainEditorProc = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(m_mainEditor, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(MainEditorSubclassProc)));
    m_lastActiveEditor = m_mainEditor;

    m_mainScroll.Create(m_hwnd, m_hInst);
    m_mainScroll.onScrollTo = [this](int newPos) {
        int firstVis = (int)SendMessageW(m_mainEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
        SendMessageW(m_mainEditor, EM_LINESCROLL, 0, newPos - firstVis);
        if (m_settings.showLineNumbers && m_lineNumGutter) InvalidateRect(m_lineNumGutter, nullptr, FALSE);
    };

    m_minimapWnd = CreateWindowExW(
        0, kMinimapClass, L"",
        WS_CHILD | WS_CLIPSIBLINGS,
        0, 0, 88, 400, m_hwnd, nullptr, m_hInst, this);

    // 3. Bookmark Panel (책갈피, default Left)
    DockSide tocSide = (m_settings.tocDockSide == 1) ? DockSide::Right : DockSide::Left;
    m_tocPanel.Create(m_hwnd, m_hInst, L"책갈피", tocSide, m_settings.tocDockWidth);
    m_tocPanel.SetIconType(DockIconType::Bookmark);
    m_tocPanel.SetShowMenuButton(true);
    m_tocPanel.SetShowFindButton(true);
    m_tocPanel.SetShowAddButton(true);
    m_tocPanel.onAddRequested = [this]() { CmdAddTocHeading(); };
    m_tocPanel.onFindRequested = [this]() { TogglePanelSearch(0); };
    m_tocPanel.onMenuRequested = [this](RECT sr) { ShowBookmarkMenu(sr); };
    auto makePanelSearchEdit = [&](HWND parent, UINT cid) -> HWND {
        HWND ed = CreateWindowExW(0, L"EDIT", L"",
            WS_CHILD | WS_BORDER | ES_AUTOHSCROLL,
            0, 0, 100, 22, parent, (HMENU)(UINT_PTR)cid, m_hInst, nullptr);
        SendMessageW(ed, WM_SETFONT, (WPARAM)m_uiFont, TRUE);
        SendMessageW(ed, EM_SETCUEBANNER, FALSE, (LPARAM)L"검색어 입력 후 Enter");
        SetPropW(ed, L"OPN_MAIN", this);
        WNDPROC origP = reinterpret_cast<WNDPROC>(
            SetWindowLongPtrW(ed, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(PanelSearchEditSubclassProc)));
        if (!m_origPanelSearchProc) m_origPanelSearchProc = origP;
        return ed;
    };
    m_tocSearchEdit = makePanelSearchEdit(m_tocPanel.GetContentHost(), IDC_TOC_SEARCH_EDIT);
    m_tocPanel.SetSearchChild(m_tocSearchEdit);
    m_tocList = CreateWindowExW(0, L"LISTBOX", L"",
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_CLIPCHILDREN | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | LBS_OWNERDRAWVARIABLE | LBS_HASSTRINGS,
        0, 0, 200, 300, m_tocPanel.GetContentHost(), (HMENU)IDC_TOC_LIST, m_hInst, nullptr);
    ShowScrollBar(m_tocList, SB_VERT, FALSE);
    SendMessageW(m_tocList, WM_SETFONT, (WPARAM)m_uiFont, TRUE);
    SetPropW(m_tocList, L"OPN_MAIN", this);
    m_origTocListProc = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(m_tocList, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(TocListSubclassProc)));
    m_tocScroll.Create(m_tocList, m_hInst);
    m_tocScroll.onScrollTo = [this](int newPos) {
        int count = (int)SendMessageW(m_tocList, LB_GETCOUNT, 0, 0);
        int acc = 0, targetIdx = 0;
        for (int i = 0; i < count; ++i) {
            int ih = (int)SendMessageW(m_tocList, LB_GETITEMHEIGHT, i, 0);
            if (ih <= 0) ih = 24;
            if (acc + ih / 2 >= newPos) { targetIdx = i; break; }
            acc += ih;
            targetIdx = i;
        }
        SendMessageW(m_tocList, LB_SETTOPINDEX, targetIdx, 0);
        ShowScrollBar(m_tocList, SB_VERT, FALSE);
    };
    m_tocPanel.SetChildContent(m_tocList);
    m_tocPanel.onLayoutChanged = [this]() { LayoutAll(); };

    // 4. Reference Panel (default Right) with its own tab bar (+ button on right, close/dirty buttons on tabs)
    DockSide refSide = (m_settings.refDockSide == 0) ? DockSide::Left : DockSide::Right;
    m_refPanel.Create(m_hwnd, m_hInst, L"참고", refSide, m_settings.refDockWidth);
    m_refPanel.SetIconType(DockIconType::Reference);
    m_refPanel.SetShowFindButton(true);
    m_refPanel.onFindRequested = [this]() { TogglePanelSearch(2); };
    m_refSearchEdit = makePanelSearchEdit(m_refPanel.GetContentHost(), IDC_REF_SEARCH_EDIT);
    m_refPanel.SetSearchChild(m_refSearchEdit);
    m_refContainer = CreateWindowExW(0, kRefContainerClass, L"",
        WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
        0, 0, 260, 300, m_refPanel.GetContentHost(), nullptr, m_hInst, this);

    m_refTabBar.Create(m_refContainer, m_hInst, IDC_REF_TABBAR, true, 200);
    m_refTabBar.onSelectTab = [this](int idx) { CmdSelectRefTab(idx); };
    m_refTabBar.onCloseTab  = [this](int idx) { CmdCloseRefTab(idx); };
    m_refTabBar.onAddTab    = [this]() { CmdAddRefTab(); };
    m_refTabBar.onRenameTab = [this](int idx, const std::wstring& newTitle) {
        if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
        auto& doc = m_docs[m_activeDoc];
        if (idx >= 0 && idx < (int)doc.refTabs.size()) {
            doc.refTabs[idx].title = newTitle;
            doc.modified = true;
            std::vector<TabItemInfo> items;
            for (const auto& r : doc.refTabs) items.push_back({ r.title, r.modified });
            m_refTabBar.SetTabs(items, doc.activeRefTab);
            RefreshDocTabBar();
        }
    };
    m_refTabBar.onDetachTab = [this](int idx, POINT screenPt) {
        CmdDetachRefTab(idx, screenPt);
    };
    m_refTabBar.onReorderTab = [this](int from, int to) {
        if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
        auto& doc = m_docs[m_activeDoc];
        if (from < 0 || from >= (int)doc.refTabs.size() || to < 0 || to >= (int)doc.refTabs.size() || from == to) return;
        SyncCurrentRefFromEditor();
        RefTabData moved = std::move(doc.refTabs[from]);
        doc.refTabs.erase(doc.refTabs.begin() + from);
        doc.refTabs.insert(doc.refTabs.begin() + to, std::move(moved));
        if (doc.activeRefTab == from) doc.activeRefTab = to;
        else if (from < doc.activeRefTab && to >= doc.activeRefTab) --doc.activeRefTab;
        else if (from > doc.activeRefTab && to <= doc.activeRefTab) ++doc.activeRefTab;
        doc.modified = true;
        RefreshRefPanel();
        RefreshDocTabBar();
    };

    m_refEditor = CreateWindowExW(
        0, MSFTEDIT_CLASS, L"",
        WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL | ES_NOHIDESEL | ES_WANTRETURN,
        0, 0, 260, 260, m_refContainer, (HMENU)IDC_REF_EDITOR, m_hInst, nullptr);
    SendMessageW(m_refEditor, EM_SETEVENTMASK, 0, ENM_CHANGE | ENM_SELCHANGE | ENM_SCROLL | ENM_UPDATE);
    SendMessageW(m_refEditor, EM_SETTARGETDEVICE, 0, 0);
    SendMessageW(m_refEditor, EM_SHOWSCROLLBAR, SB_VERT, FALSE);
    {
        LRESULT lo = SendMessageW(m_refEditor, EM_GETLANGOPTIONS, 0, 0);
        SendMessageW(m_refEditor, EM_SETLANGOPTIONS, 0, lo & ~(IMF_AUTOFONT | IMF_DUALFONT));
    }
    RevokeDragDrop(m_refEditor);
    SetPropW(m_refEditor, L"OPN_MAIN", this);
    m_origRefEditorProc = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(m_refEditor, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(RefEditorSubclassProc)));

    m_refScroll.Create(m_refContainer, m_hInst);
    m_refScroll.onScrollTo = [this](int newPos) {
        int firstVis = (int)SendMessageW(m_refEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
        SendMessageW(m_refEditor, EM_LINESCROLL, 0, newPos - firstVis);
    };

    m_refPanel.SetChildContent(m_refContainer);
    m_refPanel.onLayoutChanged = [this]() { LayoutAll(); };

    // 5. Memo Panel (default Right, hidden by default)
    DockSide memoSide = (m_settings.memoDockSide == 0) ? DockSide::Left : DockSide::Right;
    m_memoPanel.Create(m_hwnd, m_hInst, L"메모", memoSide, m_settings.memoDockWidth);
    m_memoPanel.SetIconType(DockIconType::Memo);
    m_memoPanel.SetShowMenuButton(true);
    m_memoPanel.SetShowFindButton(true);
    m_memoPanel.SetShowAddButton(true);
    m_memoPanel.onAddRequested = [this]() { CmdAddMemo(); };
    m_memoPanel.onFindRequested = [this]() { TogglePanelSearch(1); };
    m_memoPanel.onMenuRequested = [this](RECT sr) { ShowMemoMenu(sr); };
    m_memoSearchEdit = makePanelSearchEdit(m_memoPanel.GetContentHost(), IDC_MEMO_SEARCH_EDIT);
    m_memoPanel.SetSearchChild(m_memoSearchEdit);
    m_memoList = CreateWindowExW(0, L"LISTBOX", L"",
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_CLIPCHILDREN | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | LBS_OWNERDRAWVARIABLE | LBS_HASSTRINGS,
        0, 0, 240, 300, m_memoPanel.GetContentHost(), (HMENU)IDC_MEMO_LIST, m_hInst, nullptr);
    ShowScrollBar(m_memoList, SB_VERT, FALSE);
    SendMessageW(m_memoList, WM_SETFONT, (WPARAM)m_uiFont, TRUE);
    SetPropW(m_memoList, L"OPN_MAIN", this);
    m_origMemoListProc = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(m_memoList, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(MemoListSubclassProc)));

    m_memoEdit = CreateWindowExW(0, L"EDIT", L"",
        WS_CHILD | WS_BORDER | ES_MULTILINE | ES_AUTOVSCROLL | ES_NOHIDESEL | ES_WANTRETURN,
        0, 0, 200, 60, m_memoList, (HMENU)IDC_MEMO_EDIT, m_hInst, nullptr);
    SendMessageW(m_memoEdit, WM_SETFONT, (WPARAM)m_uiFont, TRUE);
    SetPropW(m_memoEdit, L"OPN_MAIN", this);
    m_origMemoEditProc = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(m_memoEdit, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(MemoEditSubclassProc)));

    m_memoEditScroll.Create(m_memoList, m_hInst);
    m_memoEditScroll.onScrollTo = [this](int newPos) {
        if (!m_memoEdit) return;
        int firstVis = (int)SendMessageW(m_memoEdit, EM_GETFIRSTVISIBLELINE, 0, 0);
        SendMessageW(m_memoEdit, EM_LINESCROLL, 0, newPos - firstVis);
    };

    m_memoScroll.Create(m_memoList, m_hInst);
    m_memoScroll.onScrollTo = [this](int newPos) {
        int count = (int)SendMessageW(m_memoList, LB_GETCOUNT, 0, 0);
        int acc = 0, targetIdx = 0;
        for (int i = 0; i < count; ++i) {
            int ih = (int)SendMessageW(m_memoList, LB_GETITEMHEIGHT, i, 0);
            if (ih <= 0) ih = 24;
            if (acc + ih / 2 >= newPos) { targetIdx = i; break; }
            acc += ih;
            targetIdx = i;
        }
        SendMessageW(m_memoList, LB_SETTOPINDEX, targetIdx, 0);
        ShowScrollBar(m_memoList, SB_VERT, FALSE);
        PositionMemoEdit();
    };
    m_memoPanel.SetChildContent(m_memoList);
    m_memoPanel.onLayoutChanged = [this]() { LayoutAll(); };

    m_dockOrder = { &m_tocPanel, &m_refPanel, &m_memoPanel };

    // Layered translucent highlight window for dockable edge preview
    WNDCLASSEXW pwc = {};
    pwc.cbSize = sizeof(pwc);
    pwc.lpfnWndProc = DefWindowProcW;
    pwc.hInstance = m_hInst;
    pwc.lpszClassName = L"OnePeekDockPreview";
    RegisterClassExW(&pwc);
    m_dockPreviewWnd = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        L"OnePeekDockPreview", L"",
        WS_POPUP,
        0, 0, 100, 100, m_hwnd, nullptr, m_hInst, nullptr);
    if (m_dockPreviewWnd) {
        SetLayeredWindowAttributes(m_dockPreviewWnd, 0, 95, LWA_ALPHA);
    }

    auto dropCheck = [this](POINT screenPt, DockPanel* self) -> DockSide {
        HideDockPreview();
        DockSide side = DockSide::Floating;
        int orderIdx = 0;
        RECT prevRc = {};
        if (!ComputeDockDrop(screenPt, self, side, orderIdx, prevRc)) {
            return DockSide::Floating;
        }
        m_dockOrder.erase(std::remove(m_dockOrder.begin(), m_dockOrder.end(), self), m_dockOrder.end());
        orderIdx = std::max(0, std::min((int)m_dockOrder.size(), orderIdx));
        m_dockOrder.insert(m_dockOrder.begin() + orderIdx, self);
        return side;
    };
    auto dragMove = [this](POINT screenPt, DockPanel* self) {
        DockSide side = DockSide::Floating;
        int orderIdx = 0;
        RECT prevRc = {};
        if (ComputeDockDrop(screenPt, self, side, orderIdx, prevRc)) {
            ShowDockPreview(prevRc);
        } else {
            HideDockPreview();
        }
    };
    auto dragEnd = [this]() {
        HideDockPreview();
    };
    m_tocPanel.onDropCheck = dropCheck;
    m_refPanel.onDropCheck = dropCheck;
    m_memoPanel.onDropCheck = dropCheck;
    m_tocPanel.onDragMove = dragMove;
    m_refPanel.onDragMove = dragMove;
    m_memoPanel.onDragMove = dragMove;
    m_tocPanel.onDragEnd = dragEnd;
    m_refPanel.onDragEnd = dragEnd;
}

void MainWindow::LayoutAll() {
    if (!m_hwnd) return;
    RECT rc = {};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    int yTab = kToolbarHeight;
    MoveWindow(m_docTabBar.GetHwnd(), 0, yTab, w, kTabBarHeight, TRUE);

    int workTop = yTab + kTabBarHeight;
    int leftX = 0;
    int rightX = w;

    for (DockPanel* p : m_dockOrder) {
        if (!p || !p->IsVisible() || p->GetDockSide() != DockSide::Left) continue;
        int pw = p->GetWidth();
        RECT pr = { leftX, workTop, leftX + pw, h };
        p->LayoutDocked(pr);
        leftX += pw;
    }
    for (auto it = m_dockOrder.rbegin(); it != m_dockOrder.rend(); ++it) {
        DockPanel* p = *it;
        if (!p || !p->IsVisible() || p->GetDockSide() != DockSide::Right) continue;
        int pw = p->GetWidth();
        RECT pr = { rightX - pw, workTop, rightX, h };
        p->LayoutDocked(pr);
        rightX -= pw;
    }

    int edW = std::max(100, rightX - leftX);
    int edH = std::max(100, h - workTop);
    const bool showMap = (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size() && m_docs[m_activeDoc].showMinimap);
    const int mapW = showMap ? 88 : 0;
    const int sbW = m_mainScroll.IsVisible() ? 12 : 0;
    int edRight = rightX - mapW;

    if (m_settings.showLineNumbers && m_lineNumGutter) {
        const int gutterW = ComputeLineGutterWidth();
        ShowWindow(m_lineNumGutter, SW_SHOW);
        MoveWindow(m_lineNumGutter, leftX, workTop, gutterW, edH, TRUE);
        MoveWindow(m_mainEditor, leftX + gutterW, workTop, std::max(80, edW - gutterW - sbW - mapW), edH, TRUE);
    } else {
        if (m_lineNumGutter) ShowWindow(m_lineNumGutter, SW_HIDE);
        MoveWindow(m_mainEditor, leftX, workTop, std::max(80, edW - sbW - mapW), edH, TRUE);
    }
    if (m_mainScroll.GetHwnd()) {
        MoveWindow(m_mainScroll.GetHwnd(), edRight - 12, workTop, 12, edH, TRUE);
        SyncMainScrollbar();
    }
    if (m_minimapWnd) {
        if (showMap) {
            ShowWindow(m_minimapWnd, SW_SHOW);
            MoveWindow(m_minimapWnd, edRight, workTop, mapW, edH, TRUE);
            InvalidateRect(m_minimapWnd, nullptr, FALSE);
        } else {
            ShowWindow(m_minimapWnd, SW_HIDE);
        }
    }
    if (m_tocList && m_tocScroll.GetHwnd()) {
        RECT trc = {};
        GetClientRect(m_tocList, &trc);
        MoveWindow(m_tocScroll.GetHwnd(), std::max(0, (int)(trc.right - 12)), 0, 12, trc.bottom - trc.top, TRUE);
        SyncTocScrollbar();
    }
    if (m_memoList && m_memoScroll.GetHwnd()) {
        RECT mrc = {};
        GetClientRect(m_memoList, &mrc);
        MoveWindow(m_memoScroll.GetHwnd(), std::max(0, (int)(mrc.right - 12)), 0, 12, mrc.bottom - mrc.top, TRUE);
        PositionMemoEdit();
    }
    if (m_mainEditor) {
        m_prevLineCount = (int)SendMessageW(m_mainEditor, EM_GETLINECOUNT, 0, 0);
        SyncLineIndicesAfterRelayout();
    }
}

static void AdaptRichEditDefaultTextColor(HWND hRe, AppTheme theme) {
    if (!hRe) return;
    GETTEXTLENGTHEX gtl = { GTL_DEFAULT, 1200 };
    int totalLen = (int)SendMessageW(hRe, EM_GETTEXTLENGTHEX, (WPARAM)&gtl, 0);
    if (totalLen <= 0) return;

    ThemeColors c = GetThemeColors(theme);
    COLORREF otherDefault = (ResolveTheme(theme) == AppTheme::Dark) ? RGB(0, 0, 0) : RGB(255, 255, 255);

    CHARRANGE oldSel = {};
    SendMessageW(hRe, EM_EXGETSEL, 0, (LPARAM)&oldSel);
    int firstVis = (int)SendMessageW(hRe, EM_GETFIRSTVISIBLELINE, 0, 0);
    SendMessageW(hRe, WM_SETREDRAW, FALSE, 0);

    CHARFORMAT2W upd = {};
    upd.cbSize = sizeof(upd);
    upd.dwMask = CFM_COLOR;
    upd.dwEffects = 0;
    upd.crTextColor = c.editorTextDefault;

    int cp = 0;
    while (cp < totalLen) {
        CHARRANGE r = { cp, totalLen };
        SendMessageW(hRe, EM_EXSETSEL, 0, (LPARAM)&r);
        CHARFORMAT2W cf = {};
        cf.cbSize = sizeof(cf);
        SendMessageW(hRe, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);

        int runEnd = totalLen;
        if (!(cf.dwMask & CFM_COLOR)) {
            int lo = cp + 1, hi = totalLen;
            while (lo < hi) {
                int mid = lo + (hi - lo + 1) / 2;
                CHARRANGE tr = { cp, mid };
                SendMessageW(hRe, EM_EXSETSEL, 0, (LPARAM)&tr);
                CHARFORMAT2W tcf = {};
                tcf.cbSize = sizeof(tcf);
                SendMessageW(hRe, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&tcf);
                if (tcf.dwMask & CFM_COLOR) lo = mid;
                else hi = mid - 1;
            }
            runEnd = lo;
            CHARRANGE rr = { cp, runEnd };
            SendMessageW(hRe, EM_EXSETSEL, 0, (LPARAM)&rr);
            cf = {};
            cf.cbSize = sizeof(cf);
            SendMessageW(hRe, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
        }

        if ((cf.dwMask & CFM_COLOR) && ((cf.dwEffects & CFE_AUTOCOLOR) || cf.crTextColor == otherDefault)) {
            SendMessageW(hRe, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&upd);
        }
        cp = std::max(cp + 1, runEnd);
    }

    SendMessageW(hRe, EM_EXSETSEL, 0, (LPARAM)&oldSel);
    int curVis = (int)SendMessageW(hRe, EM_GETFIRSTVISIBLELINE, 0, 0);
    if (curVis != firstVis) {
        SendMessageW(hRe, EM_LINESCROLL, 0, firstVis - curVis);
    }
    SendMessageW(hRe, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(hRe, nullptr, FALSE);
}

void MainWindow::ApplyTheme() {
    ThemeColors c = GetThemeColors(m_settings.theme);

    if (m_toolbarBrush) DeleteObject(m_toolbarBrush);
    if (m_panelBrush) DeleteObject(m_panelBrush);
    m_toolbarBrush = CreateSolidBrush(c.bgToolbar);
    m_panelBrush = CreateSolidBrush(c.bgPanel);

    ApplyWindowDarkTitleBar(m_hwnd, m_settings.theme);
    m_docTabBar.SetTheme(m_settings.theme);
    m_refTabBar.SetTheme(m_settings.theme);
    m_tocPanel.SetTheme(m_settings.theme);
    m_refPanel.SetTheme(m_settings.theme);
    m_memoPanel.SetTheme(m_settings.theme);
    m_findDlg.SetTheme(m_settings.theme);
    m_cmbFont.SetTheme(m_settings.theme);
    m_cmbSize.SetTheme(m_settings.theme);
    m_mainScroll.SetTheme(m_settings.theme, true);
    m_refScroll.SetTheme(m_settings.theme, true);
    m_tocScroll.SetTheme(m_settings.theme, false);
    m_memoScroll.SetTheme(m_settings.theme, false);
    m_memoEditScroll.SetTheme(m_settings.theme, false);

    // Apply background & default text color to RichEdit controls
    auto styleRichEdit = [&](HWND hRe, int ptSize) {
        bool prevSuppress = m_suppressChange;
        m_suppressChange = true;
        SendMessageW(hRe, EM_SETBKGNDCOLOR, 0, (LPARAM)c.bgEditor);
        CHARFORMAT2W cf = {};
        cf.cbSize = sizeof(cf);
        cf.dwMask = CFM_FACE | CFM_SIZE | CFM_COLOR;
        wcsncpy_s(cf.szFaceName, m_settings.defaultFontName.c_str(), LF_FACESIZE - 1);
        cf.yHeight = ptSize * 20;
        cf.crTextColor = c.editorTextDefault;
        cf.dwEffects = 0;
        SendMessageW(hRe, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&cf);
        if (GetWindowTextLengthW(hRe) == 0) {
            SendMessageW(hRe, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
        } else {
            AdaptRichEditDefaultTextColor(hRe, m_settings.theme);
        }
        m_suppressChange = prevSuppress;
    };
    styleRichEdit(m_mainEditor, m_settings.defaultFontSize);
    styleRichEdit(m_refEditor, 8);
    for (auto& fr : m_floatingRefs) {
        if (fr && fr->hwnd) {
            ApplyWindowDarkTitleBar(fr->hwnd, m_settings.theme);
            if (fr->editor) styleRichEdit(fr->editor, 8);
            fr->scroll.SetTheme(m_settings.theme, true);
            InvalidateRect(fr->hwnd, nullptr, TRUE);
        }
    }

    InvalidateRect(m_hwnd, nullptr, TRUE);
    InvalidateRect(m_tocList, nullptr, TRUE);
    if (m_memoList) InvalidateRect(m_memoList, nullptr, TRUE);
    if (m_minimapWnd) InvalidateRect(m_minimapWnd, nullptr, TRUE);
    if (m_lineNumGutter) InvalidateRect(m_lineNumGutter, nullptr, TRUE);
    UpdateMemoHighlights();
    HWND tbBtns[] = { m_tbFile, m_tbNew, m_tbOpen, m_tbSave, m_tbFind, m_tbToc, m_tbRef,
                      m_tbMemo, m_tbMinimap, m_tbSettings, m_tbBold, m_tbItalic, m_tbTextColor, m_tbBackColor };
    for (HWND b : tbBtns) {
        if (b) InvalidateRect(b, nullptr, FALSE);
    }
}

void MainWindow::SyncCurrentDocFromEditor() {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    CommitMemoEdit();
    m_docs[m_activeDoc].rtfContent = GetRichEditRtf(m_mainEditor);
    CHARRANGE cr = {};
    SendMessageW(m_mainEditor, EM_EXGETSEL, 0, (LPARAM)&cr);
    m_docs[m_activeDoc].selStart = cr.cpMin;
    m_docs[m_activeDoc].selEnd = cr.cpMax;
    m_docs[m_activeDoc].firstVisibleLine = (int)SendMessageW(m_mainEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
    m_docs[m_activeDoc].showToc = m_tocPanel.IsVisible();
    m_docs[m_activeDoc].showRef = m_refPanel.IsVisible();
    m_docs[m_activeDoc].showMemo = m_memoPanel.IsVisible();
    SyncCurrentRefFromEditor();
}

void MainWindow::LoadActiveDocToEditor() {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    m_activeMemoEditIdx = -1;
    if (m_memoEdit) ShowWindow(m_memoEdit, SW_HIDE);
    bool prevSuppress = m_suppressChange;
    m_suppressChange = true;
    SetRichEditRtf(m_mainEditor, m_docs[m_activeDoc].rtfContent);
    // Ensure default font is applied on empty docs
    if (m_docs[m_activeDoc].rtfContent.empty() || GetWindowTextLengthW(m_mainEditor) == 0) {
        ThemeColors c = GetThemeColors(m_settings.theme);
        CHARFORMAT2W cf = {};
        cf.cbSize = sizeof(cf);
        cf.dwMask = CFM_FACE | CFM_SIZE | CFM_COLOR;
        wcsncpy_s(cf.szFaceName, m_settings.defaultFontName.c_str(), LF_FACESIZE - 1);
        cf.yHeight = m_settings.defaultFontSize * 20;
        cf.crTextColor = c.editorTextDefault;
        cf.dwEffects = 0;
        SendMessageW(m_mainEditor, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&cf);
        SendMessageW(m_mainEditor, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
        m_cmbFont.SelectByText(m_settings.defaultFontName);
        m_cmbSize.SelectByText(std::to_wstring(m_settings.defaultFontSize));
    } else {
        AdaptRichEditDefaultTextColor(m_mainEditor, m_settings.theme);
        SendMessageW(m_mainEditor, EM_EMPTYUNDOBUFFER, 0, 0);
    }
    m_suppressChange = prevSuppress;
    m_prevLineCount = (int)SendMessageW(m_mainEditor, EM_GETLINECOUNT, 0, 0);
    m_tocPanel.SetVisible(m_docs[m_activeDoc].showToc);
    m_refPanel.SetVisible(m_docs[m_activeDoc].showRef);
    m_memoPanel.SetVisible(m_docs[m_activeDoc].showMemo);
    auto& tocs = m_docs[m_activeDoc].tocEntries;
    for (size_t i = 0; i < tocs.size(); ++i) {
        if (tocs[i].expanded) {
            int nextLn = (i + 1 < tocs.size()) ? tocs[i + 1].lineIndex : INT_MAX;
            UpdateTocPreview(tocs[i], nextLn);
        }
    }
    RefreshTocList();
    RefreshMemoList();
    RefreshRefPanel();
    LayoutAll();
    UpdateMemoHighlights();
    {
        const auto& d = m_docs[m_activeDoc];
        CHARRANGE cr = { d.selStart, d.selEnd };
        SendMessageW(m_mainEditor, EM_EXSETSEL, 0, (LPARAM)&cr);
        int curFirst = (int)SendMessageW(m_mainEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
        if (d.firstVisibleLine != curFirst) {
            SendMessageW(m_mainEditor, EM_LINESCROLL, 0, d.firstVisibleLine - curFirst);
        }
    }
    SyncMainScrollbar();
    if (m_mainEditor) {
        InvalidateRect(m_mainEditor, nullptr, FALSE);
        UpdateWindow(m_mainEditor);
    }
    if (m_settings.showLineNumbers && m_lineNumGutter) {
        InvalidateRect(m_lineNumGutter, nullptr, FALSE);
        UpdateWindow(m_lineNumGutter);
    }
}

void MainWindow::RefreshDocTabBar() {
    std::vector<TabItemInfo> items;
    items.reserve(m_docs.size());
    for (const auto& d : m_docs) {
        items.push_back({ d.displayName, d.modified });
    }
    m_docTabBar.SetTabs(items, m_activeDoc);
}

void MainWindow::RefreshTocList() {
    int topIdx = (int)SendMessageW(m_tocList, LB_GETTOPINDEX, 0, 0);
    SendMessageW(m_tocList, LB_RESETCONTENT, 0, 0);
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    for (const auto& t : m_docs[m_activeDoc].tocEntries) {
        std::wstring label = L"[" + std::to_wstring(t.lineIndex + 1) + L"] " + t.title;
        SendMessageW(m_tocList, LB_ADDSTRING, 0, (LPARAM)label.c_str());
    }
    if (topIdx > 0) SendMessageW(m_tocList, LB_SETTOPINDEX, topIdx, 0);
    SyncTocScrollbar();
}

std::wstring MainWindow::GetEditorLineText(int lineIdx) const {
    if (!m_mainEditor || lineIdx < 0) return L"";
    int total = (int)SendMessageW(m_mainEditor, EM_GETLINECOUNT, 0, 0);
    if (lineIdx >= total) return L"";
    wchar_t lineBuf[512] = {};
    *reinterpret_cast<WORD*>(lineBuf) = 510;
    int len = (int)SendMessageW(m_mainEditor, EM_GETLINE, lineIdx, (LPARAM)lineBuf);
    lineBuf[std::max(0, std::min(len, 510))] = 0;
    std::wstring s(lineBuf);
    while (!s.empty() && (s.back() == L'\r' || s.back() == L'\n' || s.back() == L' ' || s.back() == L'\t'))
        s.pop_back();
    size_t start = 0;
    while (start < s.size() && (s[start] == L' ' || s[start] == L'\t')) ++start;
    return s.substr(start);
}

void MainWindow::UpdateTocPreview(TocEntry& entry, int nextBookmarkLine) const {
    entry.previewLines.clear();
    if (!m_mainEditor) return;
    int total = (int)SendMessageW(m_mainEditor, EM_GETLINECOUNT, 0, 0);
    int limit = std::min(total, nextBookmarkLine);
    for (int i = 1; i <= 3; ++i) {
        int ln = entry.lineIndex + i;
        if (ln >= limit) break;
        entry.previewLines.push_back(GetEditorLineText(ln));
    }
    if (entry.previewLines.empty()) {
        entry.previewLines.push_back(L"");
    }
}

void MainWindow::SyncTocOnEdit() {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size() || !m_mainEditor) return;
    int newLineCount = (int)SendMessageW(m_mainEditor, EM_GETLINECOUNT, 0, 0);
    int delta = newLineCount - m_prevLineCount;
    m_prevLineCount = newLineCount;

    auto& tocs = m_docs[m_activeDoc].tocEntries;
    if (tocs.empty()) return;

    CHARRANGE cr = {};
    SendMessageW(m_mainEditor, EM_EXGETSEL, 0, (LPARAM)&cr);
    int curLine = (int)SendMessageW(m_mainEditor, EM_EXLINEFROMCHAR, 0, cr.cpMin);

    auto findLineByTitle = [&](const std::wstring& title) -> int {
        if (title.empty()) return -1;
        FINDTEXTEXW ft = {};
        ft.chrg.cpMin = 0;
        ft.chrg.cpMax = -1;
        ft.lpstrText = title.c_str();
        while (SendMessageW(m_mainEditor, EM_FINDTEXTEXW, FR_DOWN | FR_MATCHCASE, (LPARAM)&ft) != -1) {
            int ln = (int)SendMessageW(m_mainEditor, EM_EXLINEFROMCHAR, 0, ft.chrgText.cpMin);
            if (GetEditorLineText(ln) == title) return ln;
            ft.chrg.cpMin = ft.chrgText.cpMax;
        }
        return -1;
    };

    std::vector<TocEntry> updated;
    updated.reserve(tocs.size());
    for (auto& e : tocs) {
        std::wstring curAtOld = (e.lineIndex >= 0 && e.lineIndex < newLineCount) ? GetEditorLineText(e.lineIndex) : L"";
        int shiftedIdx = e.lineIndex + delta;
        std::wstring curAtShift = (delta != 0 && shiftedIdx >= 0 && shiftedIdx < newLineCount) ? GetEditorLineText(shiftedIdx) : L"";

        if (!curAtOld.empty() && curAtOld == e.title) {
            // Unchanged line & text
        } else if (delta != 0 && !curAtShift.empty() && curAtShift == e.title) {
            e.lineIndex = shiftedIdx;
        } else if (curLine == e.lineIndex) {
            // User is actively editing this heading line
            if (curAtOld.empty()) continue; // Deleted text on heading line
            e.title = curAtOld;
        } else {
            // Line may have shifted due to wrap/unwrap or multi-line edit: search by title
            int found = findLineByTitle(e.title);
            if (found >= 0) {
                e.lineIndex = found;
            } else {
                continue; // Removed from document
            }
        }

        updated.push_back(std::move(e));
    }

    std::sort(updated.begin(), updated.end(), [](const TocEntry& a, const TocEntry& b) {
        return a.lineIndex < b.lineIndex;
    });
    updated.erase(std::unique(updated.begin(), updated.end(), [](const TocEntry& a, const TocEntry& b) {
        return a.lineIndex == b.lineIndex;
    }), updated.end());

    for (size_t i = 0; i < updated.size(); ++i) {
        if (updated[i].expanded) {
            int nextLn = (i + 1 < updated.size()) ? updated[i + 1].lineIndex : INT_MAX;
            UpdateTocPreview(updated[i], nextLn);
        }
    }

    auto& memos = m_docs[m_activeDoc].memos;
    if (!memos.empty()) {
        for (auto& m : memos) {
            std::wstring curAtOld = (m.lineIndex >= 0 && m.lineIndex < newLineCount) ? GetEditorLineText(m.lineIndex) : L"";
            int shiftedIdx = m.lineIndex + delta;
            std::wstring curAtShift = (delta != 0 && shiftedIdx >= 0 && shiftedIdx < newLineCount) ? GetEditorLineText(shiftedIdx) : L"";
            if (!m.word.empty() && curAtOld.find(m.word) != std::wstring::npos) {
                // stays on same line
            } else if (delta != 0 && !m.word.empty() && curAtShift.find(m.word) != std::wstring::npos) {
                m.lineIndex = shiftedIdx;
            } else if (!m.word.empty()) {
                FINDTEXTEXW ft = {};
                ft.chrg.cpMin = 0;
                ft.chrg.cpMax = -1;
                ft.lpstrText = m.word.c_str();
                if (SendMessageW(m_mainEditor, EM_FINDTEXTEXW, FR_DOWN | FR_MATCHCASE, (LPARAM)&ft) != -1) {
                    m.lineIndex = (int)SendMessageW(m_mainEditor, EM_EXLINEFROMCHAR, 0, ft.chrgText.cpMin);
                }
            }
        }
    }

    tocs = std::move(updated);
    RefreshTocList();
    if (m_settings.showLineNumbers && m_lineNumGutter) InvalidateRect(m_lineNumGutter, nullptr, FALSE);
}

void MainWindow::CmdNavigateBookmark(bool next) {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size() || !m_mainEditor) return;
    const auto& tocs = m_docs[m_activeDoc].tocEntries;
    if (tocs.empty()) return;

    CHARRANGE cr = {};
    SendMessageW(m_mainEditor, EM_EXGETSEL, 0, (LPARAM)&cr);
    int caretLine = (int)SendMessageW(m_mainEditor, EM_EXLINEFROMCHAR, 0, cr.cpMin);
    int firstVis = (int)SendMessageW(m_mainEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
    RECT rc = {};
    GetClientRect(m_mainEditor, &rc);
    int defaultLineH = std::max(16, (int)std::lround(m_settings.defaultFontSize * 96.0 / 72.0 * 1.25));
    int visLines = std::max(1, (int)((rc.bottom - rc.top) / defaultLineH));
    int refLine = (caretLine >= firstVis && caretLine < firstVis + visLines) ? caretLine : firstVis;

    int targetIdx = -1;
    if (!next) {
        for (int i = (int)tocs.size() - 1; i >= 0; --i) {
            if (tocs[i].lineIndex < refLine) { targetIdx = i; break; }
        }
        if (targetIdx < 0) targetIdx = 0;
    } else {
        for (int i = 0; i < (int)tocs.size(); ++i) {
            if (tocs[i].lineIndex > refLine) { targetIdx = i; break; }
        }
        if (targetIdx < 0) targetIdx = (int)tocs.size() - 1;
    }
    if (m_tocList) {
        SendMessageW(m_tocList, LB_SETCURSEL, targetIdx, 0);
        SyncTocScrollbar();
    }
    JumpToEditorLine(tocs[targetIdx].lineIndex, true);
}

void MainWindow::SyncLineIndicesAfterRelayout() {
    if (!m_mainEditor || m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    auto& doc = m_docs[m_activeDoc];
    if (doc.tocEntries.empty() && doc.memos.empty()) return;

    int totalLines = (int)SendMessageW(m_mainEditor, EM_GETLINECOUNT, 0, 0);
    bool tocChanged = false;
    for (size_t i = 0; i < doc.tocEntries.size(); ++i) {
        auto& e = doc.tocEntries[i];
        std::wstring cur = (e.lineIndex >= 0 && e.lineIndex < totalLines) ? GetEditorLineText(e.lineIndex) : L"";
        if (cur != e.title && !e.title.empty()) {
            FINDTEXTEXW ft = {};
            ft.chrg.cpMin = 0;
            ft.chrg.cpMax = -1;
            ft.lpstrText = e.title.c_str();
            while (SendMessageW(m_mainEditor, EM_FINDTEXTEXW, FR_DOWN | FR_MATCHCASE, (LPARAM)&ft) != -1) {
                int ln = (int)SendMessageW(m_mainEditor, EM_EXLINEFROMCHAR, 0, ft.chrgText.cpMin);
                if (GetEditorLineText(ln) == e.title) {
                    if (e.lineIndex != ln) {
                        e.lineIndex = ln;
                        tocChanged = true;
                    }
                    break;
                }
                ft.chrg.cpMin = ft.chrgText.cpMax;
            }
        }
    }
    if (tocChanged) {
        std::sort(doc.tocEntries.begin(), doc.tocEntries.end(), [](const TocEntry& a, const TocEntry& b) {
            return a.lineIndex < b.lineIndex;
        });
        for (size_t i = 0; i < doc.tocEntries.size(); ++i) {
            if (doc.tocEntries[i].expanded) {
                int nextLn = (i + 1 < doc.tocEntries.size()) ? doc.tocEntries[i + 1].lineIndex : INT_MAX;
                UpdateTocPreview(doc.tocEntries[i], nextLn);
            }
        }
        RefreshTocList();
    }

    bool memoChanged = false;
    for (auto& m : doc.memos) {
        if (m.word.empty()) continue;
        std::wstring cur = (m.lineIndex >= 0 && m.lineIndex < totalLines) ? GetEditorLineText(m.lineIndex) : L"";
        if (cur.find(m.word) == std::wstring::npos) {
            FINDTEXTEXW ft = {};
            ft.chrg.cpMin = 0;
            ft.chrg.cpMax = -1;
            ft.lpstrText = m.word.c_str();
            if (SendMessageW(m_mainEditor, EM_FINDTEXTEXW, FR_DOWN | FR_MATCHCASE, (LPARAM)&ft) != -1) {
                int ln = (int)SendMessageW(m_mainEditor, EM_EXLINEFROMCHAR, 0, ft.chrgText.cpMin);
                if (m.lineIndex != ln) {
                    m.lineIndex = ln;
                    memoChanged = true;
                }
            }
        }
    }
    if (memoChanged) {
        std::stable_sort(doc.memos.begin(), doc.memos.end(), [](const MemoEntry& a, const MemoEntry& b) {
            return a.lineIndex < b.lineIndex;
        });
        RefreshMemoList();
    }
    if ((tocChanged || memoChanged) && m_settings.showLineNumbers && m_lineNumGutter) {
        InvalidateRect(m_lineNumGutter, nullptr, FALSE);
    }
}

void MainWindow::RefreshMemoList() {
    if (!m_memoList) return;
    int topIdx = (int)SendMessageW(m_memoList, LB_GETTOPINDEX, 0, 0);
    SendMessageW(m_memoList, LB_RESETCONTENT, 0, 0);
    if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
        for (const auto& m : m_docs[m_activeDoc].memos) {
            SendMessageW(m_memoList, LB_ADDSTRING, 0, (LPARAM)m.word.c_str());
        }
    }
    if (topIdx > 0) SendMessageW(m_memoList, LB_SETTOPINDEX, topIdx, 0);
    SyncMemoScrollbar();
    PositionMemoEdit();
}

void MainWindow::PositionMemoEdit() {
    if (!m_memoEdit || !m_memoList) return;
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size() ||
        m_activeMemoEditIdx < 0 || m_activeMemoEditIdx >= (int)m_docs[m_activeDoc].memos.size() ||
        !m_docs[m_activeDoc].memos[m_activeMemoEditIdx].expanded) {
        m_loadedMemoEditIdx = -1;
        ShowWindow(m_memoEdit, SW_HIDE);
        if (m_memoEditScroll.GetHwnd()) ShowWindow(m_memoEditScroll.GetHwnd(), SW_HIDE);
        return;
    }
    RECT itemRc = {};
    if (SendMessageW(m_memoList, LB_GETITEMRECT, m_activeMemoEditIdx, (LPARAM)&itemRc) == LB_ERR) {
        ShowWindow(m_memoEdit, SW_HIDE);
        if (m_memoEditScroll.GetHwnd()) ShowWindow(m_memoEditScroll.GetHwnd(), SW_HIDE);
        return;
    }
    RECT listRc = {};
    GetClientRect(m_memoList, &listRc);
    if (itemRc.bottom <= 0 || itemRc.top >= listRc.bottom) {
        ShowWindow(m_memoEdit, SW_HIDE);
        if (m_memoEditScroll.GetHwnd()) ShowWindow(m_memoEditScroll.GetHwnd(), SW_HIDE);
        return;
    }
    int sbW = m_memoScroll.IsVisible() ? 12 : 0;
    int ex = 22;
    int totalEditW = std::max(40, (int)(listRc.right - ex - sbW - 4));
    int ey = itemRc.top + 25;
    int eh = std::max(24, (int)(itemRc.bottom - ey - 4));
    MoveWindow(m_memoEdit, ex, ey, totalEditW, eh, TRUE);
    if (!IsWindowVisible(m_memoEdit) || m_loadedMemoEditDoc != m_activeDoc || m_loadedMemoEditIdx != m_activeMemoEditIdx) {
        SetWindowTextW(m_memoEdit, m_docs[m_activeDoc].memos[m_activeMemoEditIdx].content.c_str());
        m_loadedMemoEditDoc = m_activeDoc;
        m_loadedMemoEditIdx = m_activeMemoEditIdx;
    }
    ShowWindow(m_memoEdit, SW_SHOW);
    SyncMemoEditScrollbar();
    if (m_memoEditScroll.GetHwnd()) {
        int editSbW = m_memoEditScroll.IsVisible() ? 12 : 0;
        if (editSbW > 0) {
            MoveWindow(m_memoEdit, ex, ey, std::max(30, totalEditW - editSbW), eh, TRUE);
            MoveWindow(m_memoEditScroll.GetHwnd(), ex + totalEditW - editSbW, ey, editSbW, eh, TRUE);
        }
    }
}

void MainWindow::SyncMemoEditScrollbar() {
    if (!m_memoEdit || !m_memoEditScroll.GetHwnd() || !IsWindowVisible(m_memoEdit)) {
        if (m_memoEditScroll.GetHwnd()) ShowWindow(m_memoEditScroll.GetHwnd(), SW_HIDE);
        return;
    }
    int totalLines = (int)SendMessageW(m_memoEdit, EM_GETLINECOUNT, 0, 0);
    int firstVis = (int)SendMessageW(m_memoEdit, EM_GETFIRSTVISIBLELINE, 0, 0);
    RECT rc = {};
    GetClientRect(m_memoEdit, &rc);
    int pageLines = std::max(1, (int)((rc.bottom - rc.top) / 16));
    m_memoEditScroll.SetScrollInfo(totalLines, pageLines, firstVis);
}

void MainWindow::CommitMemoEdit() {
    if (!m_memoEdit || !IsWindowVisible(m_memoEdit)) return;
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    auto& memos = m_docs[m_activeDoc].memos;
    if (m_activeMemoEditIdx >= 0 && m_activeMemoEditIdx < (int)memos.size()) {
        int len = GetWindowTextLengthW(m_memoEdit);
        std::wstring txt(len, 0);
        if (len > 0) GetWindowTextW(m_memoEdit, &txt[0], len + 1);
        if (memos[m_activeMemoEditIdx].content != txt) {
            PushSideUndo();
            memos[m_activeMemoEditIdx].content = std::move(txt);
            m_docs[m_activeDoc].modified = true;
            RefreshDocTabBar();
        }
    }
}

void MainWindow::PushSideUndo() {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    auto& doc = m_docs[m_activeDoc];
    doc.sideUndoStack.push_back({ doc.tocEntries, doc.memos });
    if (doc.sideUndoStack.size() > 50) {
        doc.sideUndoStack.erase(doc.sideUndoStack.begin());
    }
}

void MainWindow::UndoSidePanel() {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    auto& doc = m_docs[m_activeDoc];
    if (doc.sideUndoStack.empty()) return;

    SidePanelSnapshot snap = std::move(doc.sideUndoStack.back());
    doc.sideUndoStack.pop_back();
    doc.tocEntries = std::move(snap.tocEntries);
    doc.memos = std::move(snap.memos);
    doc.modified = true;

    m_activeMemoEditIdx = -1;
    m_loadedMemoEditIdx = -1;
    if (m_memoEdit) ShowWindow(m_memoEdit, SW_HIDE);
    for (size_t i = 0; i < doc.tocEntries.size(); ++i) {
        if (doc.tocEntries[i].expanded) {
            int nextLn = (i + 1 < doc.tocEntries.size()) ? doc.tocEntries[i + 1].lineIndex : INT_MAX;
            UpdateTocPreview(doc.tocEntries[i], nextLn);
        }
    }
    RefreshTocList();
    RefreshMemoList();
    RefreshDocTabBar();
    UpdateMemoHighlights();
    LayoutAll();
    if (m_settings.showLineNumbers && m_lineNumGutter) {
        InvalidateRect(m_lineNumGutter, nullptr, FALSE);
    }
}

std::wstring MainWindow::SelectNearestWordAtCaret() {
    if (!m_mainEditor) return L"";
    CHARRANGE cr = {};
    SendMessageW(m_mainEditor, EM_EXGETSEL, 0, (LPARAM)&cr);
    if (cr.cpMax > cr.cpMin) {
        int len = std::min<int>(256, cr.cpMax - cr.cpMin);
        std::wstring sel(len + 1, 0);
        TEXTRANGEW tr = { { cr.cpMin, cr.cpMin + len }, &sel[0] };
        LRESULT got = SendMessageW(m_mainEditor, EM_GETTEXTRANGE, 0, (LPARAM)&tr);
        sel.resize(std::max<int>(0, (int)got));
        return sel;
    }

    int lineIdx = (int)SendMessageW(m_mainEditor, EM_EXLINEFROMCHAR, 0, cr.cpMin);
    int lineStart = (int)SendMessageW(m_mainEditor, EM_LINEINDEX, lineIdx, 0);
    wchar_t buf[512] = {};
    *reinterpret_cast<WORD*>(buf) = 510;
    int lineLen = (int)SendMessageW(m_mainEditor, EM_GETLINE, lineIdx, (LPARAM)buf);
    lineLen = std::max(0, std::min(lineLen, 510));
    while (lineLen > 0 && (buf[lineLen - 1] == L'\r' || buf[lineLen - 1] == L'\n')) --lineLen;
    if (lineLen == 0) return L"";

    auto isSep = [](wchar_t ch) {
        return iswspace(ch) || ch == L',' || ch == L'.' || ch == L'!' || ch == L'?' ||
               ch == L':' || ch == L';' || ch == L'(' || ch == L')' || ch == L'[' || ch == L']' ||
               ch == L'"' || ch == L'\'';
    };

    int col = std::max(0, std::min(lineLen - 1, (int)(cr.cpMin - lineStart)));
    if (isSep(buf[col])) {
        int left = col - 1, right = col + 1;
        while (left >= 0 || right < lineLen) {
            if (left >= 0 && !isSep(buf[left])) { col = left; break; }
            if (right < lineLen && !isSep(buf[right])) { col = right; break; }
            --left; ++right;
        }
        if (isSep(buf[col])) return L"";
    }

    int wStart = col, wEnd = col + 1;
    while (wStart > 0 && !isSep(buf[wStart - 1])) --wStart;
    while (wEnd < lineLen && !isSep(buf[wEnd])) ++wEnd;

    CHARRANGE wordCr = { lineStart + wStart, lineStart + wEnd };
    SendMessageW(m_mainEditor, EM_EXSETSEL, 0, (LPARAM)&wordCr);
    return std::wstring(buf + wStart, wEnd - wStart);
}

void MainWindow::SyncCurrentRefFromEditor() {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    auto& doc = m_docs[m_activeDoc];
    if (doc.activeRefTab >= 0 && doc.activeRefTab < (int)doc.refTabs.size()) {
        doc.refTabs[doc.activeRefTab].rtfContent = GetRichEditRtf(m_refEditor);
    }
}

void MainWindow::LoadActiveRefToEditor() {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    auto& doc = m_docs[m_activeDoc];
    if (doc.refTabs.empty()) {
        doc.refTabs.push_back(RefTabData{});
        doc.activeRefTab = 0;
    }
    if (doc.activeRefTab < 0 || doc.activeRefTab >= (int)doc.refTabs.size()) doc.activeRefTab = 0;

    m_suppressChange = true;
    const std::string& rawRef = doc.refTabs[doc.activeRefTab].rtfContent;
    if (!rawRef.empty() && rawRef.compare(0, 5, "{\\rtf") != 0) {
        int wsz = MultiByteToWideChar(CP_UTF8, 0, rawRef.c_str(), (int)rawRef.size(), nullptr, 0);
        std::wstring wref(wsz, 0);
        if (wsz > 0) MultiByteToWideChar(CP_UTF8, 0, rawRef.c_str(), (int)rawRef.size(), &wref[0], wsz);
        if (LooksLikeHtml(wref)) {
            ThemeColors c = GetThemeColors(m_settings.theme);
            SetRichEditRtf(m_refEditor, HtmlToRtf(wref, m_settings.defaultFontName, 8, c.editorTextDefault));
        } else {
            SetRichEditRtf(m_refEditor, rawRef);
        }
    } else {
        SetRichEditRtf(m_refEditor, rawRef);
    }
    if (doc.refTabs[doc.activeRefTab].rtfContent.empty() || GetWindowTextLengthW(m_refEditor) == 0) {
        ThemeColors c = GetThemeColors(m_settings.theme);
        CHARFORMAT2W cf = {};
        cf.cbSize = sizeof(cf);
        cf.dwMask = CFM_FACE | CFM_SIZE | CFM_COLOR;
        wcsncpy_s(cf.szFaceName, m_settings.defaultFontName.c_str(), LF_FACESIZE - 1);
        cf.yHeight = 8 * 20;
        cf.crTextColor = c.editorTextDefault;
        cf.dwEffects = 0;
        SendMessageW(m_refEditor, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&cf);
        SendMessageW(m_refEditor, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
    } else {
        AdaptRichEditDefaultTextColor(m_refEditor, m_settings.theme);
        SendMessageW(m_refEditor, EM_EMPTYUNDOBUFFER, 0, 0);
    }
    m_suppressChange = false;
    SyncRefScrollbar();
}

void MainWindow::RefreshRefPanel() {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    auto& doc = m_docs[m_activeDoc];
    std::vector<TabItemInfo> items;
    for (const auto& r : doc.refTabs) {
        items.push_back({ r.title, r.modified });
    }
    m_refTabBar.SetTabs(items, doc.activeRefTab);
    LoadActiveRefToEditor();
}

void MainWindow::CmdNewFile() {
    if (m_docs.size() >= 50) {
        CenteredMessageBox(m_hwnd, L"최대 50개의 탭만 열 수 있습니다.", L"알림", MB_ICONINFORMATION | MB_OK);
        return;
    }
    if (!m_docs.empty()) SyncCurrentDocFromEditor();
    DocumentData doc;
    doc.displayName = L"Note" + std::to_wstring(m_untitledCounter++);
    m_docs.push_back(std::move(doc));
    m_activeDoc = (int)m_docs.size() - 1;
    LoadActiveDocToEditor();
    RefreshDocTabBar();
    UpdateWindowTitle();
}

void MainWindow::CmdOpenFile() {
    wchar_t fileBuf[MAX_PATH] = {};
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = m_hwnd;
    ofn.lpstrFilter = L"OnePeek Note 문서 (*.1pn)\0*.1pn\0RTF / 텍스트 (*.rtf;*.txt)\0*.rtf;*.txt\0모든 파일 (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameW(&ofn)) {
        OpenFilePath(fileBuf);
    }
}

void MainWindow::OpenFilePath(const std::wstring& path) {
    // Check if already open
    for (size_t i = 0; i < m_docs.size(); ++i) {
        if (_wcsicmp(m_docs[i].filePath.c_str(), path.c_str()) == 0) {
            SyncCurrentDocFromEditor();
            m_activeDoc = (int)i;
            LoadActiveDocToEditor();
            RefreshDocTabBar();
            UpdateWindowTitle();
            return;
        }
    }

    if (m_docs.size() >= 50) {
        CenteredMessageBox(m_hwnd, L"최대 50개의 탭만 열 수 있습니다.", L"알림", MB_ICONINFORMATION | MB_OK);
        return;
    }
    DocumentData loaded;
    if (!LoadDocumentFromFile(path, loaded)) {
        CenteredMessageBox(m_hwnd, L"파일을 열 수 없습니다.", L"오류", MB_ICONERROR | MB_OK);
        return;
    }

    SyncCurrentDocFromEditor();
    m_docs.push_back(std::move(loaded));
    m_activeDoc = (int)m_docs.size() - 1;
    m_settings.AddRecentFile(path);
    m_settings.Save(GetSettingsFilePath());

    LoadActiveDocToEditor();
    RefreshDocTabBar();
    UpdateWindowTitle();
}

void MainWindow::CmdReopenFile() {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    const auto& path = m_docs[m_activeDoc].filePath;
    if (path.empty()) {
        CenteredMessageBox(m_hwnd, L"저장된 파일 경로가 없어 다시 열 수 없습니다.", L"다시 열기", MB_ICONINFORMATION | MB_OK);
        return;
    }
    int ans = CenteredMessageBox(m_hwnd,
        L"현재 문서를 디스크에서 다시 읽어옵니다.\n저장하지 않은 내용은 모두 사라집니다. 계속하시겠습니까?",
        L"다시 열기 경고", MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2);
    if (ans != IDYES) return;

    DocumentData reloaded;
    if (LoadDocumentFromFile(path, reloaded)) {
        m_docs[m_activeDoc] = std::move(reloaded);
        LoadActiveDocToEditor();
        RefreshDocTabBar();
        UpdateWindowTitle();
    } else {
        CenteredMessageBox(m_hwnd, L"파일을 다시 읽어오는 데 실패했습니다.", L"오류", MB_ICONERROR | MB_OK);
    }
}

void MainWindow::CmdSaveFile(bool saveAs) {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    SyncCurrentDocFromEditor();
    auto& doc = m_docs[m_activeDoc];

    std::wstring targetPath = doc.filePath;
    if (saveAs || targetPath.empty()) {
        wchar_t fileBuf[MAX_PATH] = {};
        wcsncpy_s(fileBuf, doc.displayName.c_str(), MAX_PATH - 1);
        OPENFILENAMEW ofn = {};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = m_hwnd;
        ofn.lpstrFilter = L"OnePeek Note 문서 (*.1pn)\0*.1pn\0모든 파일 (*.*)\0*.*\0";
        ofn.lpstrFile = fileBuf;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrDefExt = L"1pn";
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
        if (!GetSaveFileNameW(&ofn)) return;
        targetPath = fileBuf;
    }

    if (SaveDocumentToFile(doc, targetPath)) {
        doc.filePath = targetPath;
        size_t slash = targetPath.find_last_of(L"\\/");
        std::wstring fname = (slash == std::wstring::npos) ? targetPath : targetPath.substr(slash + 1);
        size_t dot = fname.find_last_of(L'.');
        doc.displayName = (dot != std::wstring::npos && dot > 0) ? fname.substr(0, dot) : fname;
        doc.modified = false;
        for (auto& r : doc.refTabs) r.modified = false;
        m_settings.AddRecentFile(targetPath);
        m_settings.Save(GetSettingsFilePath());
        RefreshDocTabBar();
        RefreshRefPanel();
        UpdateWindowTitle();
    } else {
        CenteredMessageBox(m_hwnd, L"파일 저장에 실패했습니다.", L"오류", MB_ICONERROR | MB_OK);
    }
}

bool MainWindow::IsUntitledEmptyDoc(int index) const {
    if (index < 0 || index >= (int)m_docs.size()) return false;
    const auto& doc = m_docs[index];
    if (!doc.filePath.empty()) return false;
    if (!doc.tocEntries.empty()) return false;
    if (index == m_activeDoc) {
        if (GetWindowTextLengthW(m_mainEditor) > 0) return false;
        if (GetWindowTextLengthW(m_refEditor) > 0) return false;
        return doc.refTabs.size() <= 1;
    }
    return !doc.modified || doc.rtfContent.empty();
}

void MainWindow::CmdCloseTab(int index) {
    if (index < 0 || index >= (int)m_docs.size()) return;
    if (index == m_activeDoc) SyncCurrentDocFromEditor();

    bool isEmptyUntitled = IsUntitledEmptyDoc(index);
    if (m_docs.size() == 1 && isEmptyUntitled) {
        PostMessageW(m_hwnd, WM_CLOSE, 0, 0);
        return;
    }

    if (!isEmptyUntitled && m_docs[index].modified) {
        std::wstring msg = L"'" + m_docs[index].displayName + L"' 문서에 저장하지 않은 변경사항이 있습니다.\n저장하지 않고 닫으시겠습니까?";
        if (CenteredMessageBox(m_hwnd, msg.c_str(), L"탭 닫기", MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES) {
            return;
        }
    }

    m_docs.erase(m_docs.begin() + index);
    if (m_docs.empty()) {
        m_activeDoc = -1;
        CmdNewFile();
        return;
    }
    if (m_activeDoc >= (int)m_docs.size()) m_activeDoc = (int)m_docs.size() - 1;
    LoadActiveDocToEditor();
    RefreshDocTabBar();
    UpdateWindowTitle();
}

void MainWindow::CmdCloseAll() {
    int ans = CenteredMessageBox(m_hwnd,
        L"현재 열린 모든 탭을 닫고 빈 탭 1개만 남깁니다.\n저장하지 않은 변경사항은 사라집니다. 계속하시겠습니까?",
        L"모두 닫기 경고", MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2);
    if (ans != IDYES) return;

    m_docs.clear();
    m_activeDoc = -1;
    CmdNewFile();
}

void MainWindow::CmdToggleToc() {
    bool next = !m_tocPanel.IsVisible();
    m_tocPanel.SetVisible(next);
    if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
        m_docs[m_activeDoc].showToc = next;
        m_docs[m_activeDoc].modified = true;
        RefreshDocTabBar();
    }
}

void MainWindow::CmdToggleRef() {
    bool next = !m_refPanel.IsVisible();
    m_refPanel.SetVisible(next);
    if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
        m_docs[m_activeDoc].showRef = next;
        m_docs[m_activeDoc].modified = true;
        RefreshDocTabBar();
    }
}

void MainWindow::CmdToggleMemo() {
    bool next = !m_memoPanel.IsVisible();
    m_memoPanel.SetVisible(next);
    if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
        m_docs[m_activeDoc].showMemo = next;
    }
    if (!next && m_memoEdit) ShowWindow(m_memoEdit, SW_HIDE);
}

void MainWindow::CmdToggleMinimap() {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    m_docs[m_activeDoc].showMinimap = !m_docs[m_activeDoc].showMinimap;
    LayoutAll();
}

void MainWindow::CmdAddMemo() {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    CommitMemoEdit();
    std::wstring word = SelectNearestWordAtCaret();
    if (word.empty()) word = L"(메모)";
    CHARRANGE cr = {};
    SendMessageW(m_mainEditor, EM_EXGETSEL, 0, (LPARAM)&cr);
    int lineIdx = (int)SendMessageW(m_mainEditor, EM_EXLINEFROMCHAR, 0, cr.cpMin);

    if (!m_memoPanel.IsVisible()) {
        m_docs[m_activeDoc].showMemo = true;
        m_memoPanel.SetVisible(true);
    }

    auto& memos = m_docs[m_activeDoc].memos;
    PushSideUndo();
    int targetIdx = -1;
    for (size_t i = 0; i < memos.size(); ++i) {
        if (memos[i].word == word) {
            targetIdx = (int)i;
            memos[i].lineIndex = lineIdx;
            memos[i].expanded = true;
            break;
        }
    }
    if (targetIdx < 0) {
        memos.push_back({ lineIdx, word, L"", true });
        targetIdx = (int)memos.size() - 1;
    }

    std::stable_sort(memos.begin(), memos.end(), [](const MemoEntry& a, const MemoEntry& b) {
        return a.lineIndex < b.lineIndex;
    });
    for (size_t i = 0; i < memos.size(); ++i) {
        if (memos[i].word == word && memos[i].lineIndex == lineIdx) {
            targetIdx = (int)i;
            break;
        }
    }

    m_activeMemoEditIdx = targetIdx;
    m_docs[m_activeDoc].modified = true;
    RefreshMemoList();
    RefreshDocTabBar();
    LayoutAll();
    UpdateMemoHighlights();
    if (m_memoEdit && IsWindowVisible(m_memoEdit)) {
        SetFocus(m_memoEdit);
        SendMessageW(m_memoEdit, EM_SETSEL, 0, -1);
    }
}

void MainWindow::CmdAddTocHeading() {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;

    CHARRANGE cr = {};
    SendMessageW(m_mainEditor, EM_EXGETSEL, 0, (LPARAM)&cr);
    int lineIdx = (int)SendMessageW(m_mainEditor, EM_EXLINEFROMCHAR, 0, cr.cpMin);

    wchar_t lineBuf[512] = {};
    *reinterpret_cast<WORD*>(lineBuf) = 510;
    int len = (int)SendMessageW(m_mainEditor, EM_GETLINE, lineIdx, (LPARAM)lineBuf);
    lineBuf[std::max(0, std::min(len, 510))] = 0;

    std::wstring heading(lineBuf);
    while (!heading.empty() && (heading.back() == L'\r' || heading.back() == L'\n' || heading.back() == L' '))
        heading.pop_back();
    if (heading.empty()) heading = L"(빈 책갈피 - " + std::to_wstring(lineIdx + 1) + L"행)";

    auto& tocs = m_docs[m_activeDoc].tocEntries;
    PushSideUndo();
    auto it = std::find_if(tocs.begin(), tocs.end(), [&](const TocEntry& e) { return e.lineIndex == lineIdx; });
    if (it != tocs.end()) {
        it->title = heading; // update existing line title
    } else {
        tocs.push_back({ lineIdx, heading });
        std::sort(tocs.begin(), tocs.end(), [](const TocEntry& a, const TocEntry& b) {
            return a.lineIndex < b.lineIndex;
        });
    }

    m_docs[m_activeDoc].modified = true;
    RefreshTocList();
    RefreshDocTabBar();
    LayoutAll();
}

void MainWindow::CmdOpenSettings() {
    SettingsDialog dlg;
    if (dlg.ShowModal(m_hwnd, m_hInst, m_settings)) {
        m_settings.Save(GetSettingsFilePath());
        ApplyTheme();
        LayoutAll();
        RefreshTocList();
        RefreshMemoList();
        UpdateMemoHighlights();
    }
}

void MainWindow::ShowBookmarkMenu(const RECT& btnRect) {
    HMENU hMenu = CreatePopupMenu();
    AppendMenuW(hMenu, MF_STRING, IDM_BM_EXPAND_ALL, L"모두 펼치기");
    AppendMenuW(hMenu, MF_STRING, IDM_BM_COLLAPSE_ALL, L"모두 접기");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING | (m_settings.bookmarkShowLineNum ? MF_CHECKED : 0),
        IDM_BM_TOGGLE_LINENUM, L"행 번호 표시");
    AppendMenuW(hMenu, MF_STRING | (m_settings.bookmarkHighlightCurrent ? MF_CHECKED : 0),
        IDM_BM_TOGGLE_HIGHLIGHT, L"현재 위치 강조");

    int cmd = TrackPopupMenu(hMenu, TPM_RIGHTALIGN | TPM_TOPALIGN | TPM_RETURNCMD,
        btnRect.right, btnRect.bottom, 0, m_hwnd, nullptr);
    DestroyMenu(hMenu);

    if (cmd == IDM_BM_EXPAND_ALL || cmd == IDM_BM_COLLAPSE_ALL) {
        if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
            bool exp = (cmd == IDM_BM_EXPAND_ALL);
            auto& tocs = m_docs[m_activeDoc].tocEntries;
            for (size_t i = 0; i < tocs.size(); ++i) {
                tocs[i].expanded = exp;
                if (exp) {
                    int nextLn = (i + 1 < tocs.size()) ? tocs[i + 1].lineIndex : INT_MAX;
                    UpdateTocPreview(tocs[i], nextLn);
                }
            }
            RefreshTocList();
        }
    } else if (cmd == IDM_BM_TOGGLE_LINENUM) {
        m_settings.bookmarkShowLineNum = !m_settings.bookmarkShowLineNum;
        m_settings.Save(GetSettingsFilePath());
        if (m_tocList) InvalidateRect(m_tocList, nullptr, TRUE);
    } else if (cmd == IDM_BM_TOGGLE_HIGHLIGHT) {
        m_settings.bookmarkHighlightCurrent = !m_settings.bookmarkHighlightCurrent;
        m_settings.Save(GetSettingsFilePath());
        if (m_tocList) InvalidateRect(m_tocList, nullptr, TRUE);
    }
}

void MainWindow::ShowMemoMenu(const RECT& btnRect) {
    HMENU hMenu = CreatePopupMenu();
    AppendMenuW(hMenu, MF_STRING, IDM_MEMO_EXPAND_ALL, L"모두 펼치기");
    AppendMenuW(hMenu, MF_STRING, IDM_MEMO_COLLAPSE_ALL, L"모두 접기");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING | (m_settings.memoShowLineNum ? MF_CHECKED : 0),
        IDM_MEMO_TOGGLE_LINENUM, L"행 번호 표시");
    AppendMenuW(hMenu, MF_STRING | (m_settings.memoSyncScroll ? MF_CHECKED : 0),
        IDM_MEMO_TOGGLE_SYNCSCROLL, L"본문과 함께 스크롤");
    AppendMenuW(hMenu, MF_STRING | (m_settings.memoHighlightText ? MF_CHECKED : 0),
        IDM_MEMO_TOGGLE_HIGHLIGHT, L"본문의 메모 강조");

    int cmd = TrackPopupMenu(hMenu, TPM_RIGHTALIGN | TPM_TOPALIGN | TPM_RETURNCMD,
        btnRect.right, btnRect.bottom, 0, m_hwnd, nullptr);
    DestroyMenu(hMenu);

    if (cmd == IDM_MEMO_EXPAND_ALL || cmd == IDM_MEMO_COLLAPSE_ALL) {
        if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
            CommitMemoEdit();
            bool exp = (cmd == IDM_MEMO_EXPAND_ALL);
            for (auto& m : m_docs[m_activeDoc].memos) m.expanded = exp;
            if (!exp) {
                m_activeMemoEditIdx = -1;
                if (m_memoEdit) ShowWindow(m_memoEdit, SW_HIDE);
            }
            RefreshMemoList();
        }
    } else if (cmd == IDM_MEMO_TOGGLE_LINENUM) {
        m_settings.memoShowLineNum = !m_settings.memoShowLineNum;
        m_settings.Save(GetSettingsFilePath());
        if (m_memoList) InvalidateRect(m_memoList, nullptr, TRUE);
    } else if (cmd == IDM_MEMO_TOGGLE_SYNCSCROLL) {
        m_settings.memoSyncScroll = !m_settings.memoSyncScroll;
        m_settings.Save(GetSettingsFilePath());
        if (m_settings.memoSyncScroll) SyncMemoScrollWithEditor();
    } else if (cmd == IDM_MEMO_TOGGLE_HIGHLIGHT) {
        m_settings.memoHighlightText = !m_settings.memoHighlightText;
        m_settings.Save(GetSettingsFilePath());
        UpdateMemoHighlights();
    }
}

void MainWindow::SyncMemoScrollWithEditor() {
    if (!m_settings.memoSyncScroll || !m_memoPanel.IsVisible() || !m_memoList || !m_mainEditor) return;
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    const auto& memos = m_docs[m_activeDoc].memos;
    if (memos.empty()) return;

    int firstVis = (int)SendMessageW(m_mainEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
    RECT edRc = {};
    GetClientRect(m_mainEditor, &edRc);
    int lineH = std::max(14, (int)(m_settings.defaultFontSize * 1.6));
    int pageLines = std::max(1, (int)((edRc.bottom - edRc.top) / lineH));
    int lastVis = firstVis + pageLines;

    // Pick the topmost memo visible in the current viewport
    int bestMemoIdx = -1;
    int bestLine = INT_MAX;
    for (size_t i = 0; i < memos.size(); ++i) {
        int ln = memos[i].lineIndex;
        if (ln >= firstVis && ln <= lastVis && ln < bestLine) {
            bestLine = ln;
            bestMemoIdx = (int)i;
        }
    }
    if (bestMemoIdx >= 0) {
        int curTop = (int)SendMessageW(m_memoList, LB_GETTOPINDEX, 0, 0);
        if (curTop != bestMemoIdx) {
            SendMessageW(m_memoList, LB_SETTOPINDEX, bestMemoIdx, 0);
            PositionMemoEdit();
            SyncMemoScrollbar();
        }
    }
}

void MainWindow::UpdateMemoHighlights() {
    if (m_mainEditor) {
        InvalidateRect(m_mainEditor, nullptr, FALSE);
    }
}

void MainWindow::PaintMemoOverlay(HDC hdc) {
    if (!m_mainEditor || !m_settings.memoHighlightText) return;
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    const auto& memos = m_docs[m_activeDoc].memos;
    if (memos.empty()) return;

    RECT rc = {};
    GetClientRect(m_mainEditor, &rc);
    int totalLines = (int)SendMessageW(m_mainEditor, EM_GETLINECOUNT, 0, 0);
    int firstVis = (int)SendMessageW(m_mainEditor, EM_GETFIRSTVISIBLELINE, 0, 0);

    HPEN bracketPen = CreatePen(PS_SOLID, 2, RGB(234, 179, 8));
    HPEN oldPen = (HPEN)SelectObject(hdc, bracketPen);

    for (const auto& m : memos) {
        if (m.word.empty() || m.lineIndex < 0 || m.lineIndex >= totalLines) continue;
        if (m.lineIndex < firstVis) continue;
        int lineStart = (int)SendMessageW(m_mainEditor, EM_LINEINDEX, m.lineIndex, 0);
        int lineLen = (int)SendMessageW(m_mainEditor, EM_LINELENGTH, lineStart, 0);
        if (lineStart < 0 || lineLen <= 0) continue;

        FINDTEXTEXW ft = {};
        ft.chrg.cpMin = lineStart;
        ft.chrg.cpMax = lineStart + lineLen;
        ft.lpstrText = m.word.c_str();
        if (SendMessageW(m_mainEditor, EM_FINDTEXTEXW, FR_DOWN | FR_MATCHCASE, (LPARAM)&ft) != -1) {
            POINTL pt1 = {}, pt2 = {};
            SendMessageW(m_mainEditor, EM_POSFROMCHAR, (WPARAM)&pt1, ft.chrgText.cpMin);
            SendMessageW(m_mainEditor, EM_POSFROMCHAR, (WPARAM)&pt2, ft.chrgText.cpMax);
            if (pt1.y >= rc.bottom) continue;

            if (pt2.y == pt1.y && pt2.x > pt1.x) {
                int rx = pt2.x + 2;
                int ry = pt1.y + 3;
                MoveToEx(hdc, rx - 6, ry, nullptr);
                LineTo(hdc, rx, ry);
                LineTo(hdc, rx, ry + 6);
            }
        }
    }

    SelectObject(hdc, oldPen);
    DeleteObject(bracketPen);
}

void MainWindow::JumpToEditorLine(int targetLine, bool focusEditor) {
    if (!m_mainEditor) return;
    int total = (int)SendMessageW(m_mainEditor, EM_GETLINECOUNT, 0, 0);
    if (total <= 0) return;
    targetLine = std::max(0, std::min(total - 1, targetLine));
    int charIdx = (int)SendMessageW(m_mainEditor, EM_LINEINDEX, targetLine, 0);
    if (charIdx < 0) return;

    if (focusEditor) SetFocus(m_mainEditor);
    CHARRANGE cr = { charIdx, charIdx };
    SendMessageW(m_mainEditor, EM_EXSETSEL, 0, (LPARAM)&cr);
    int firstVis = (int)SendMessageW(m_mainEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
    if (targetLine != firstVis) {
        SendMessageW(m_mainEditor, EM_LINESCROLL, 0, targetLine - firstVis);
    }
    SyncMainScrollbar();
    if (m_settings.showLineNumbers && m_lineNumGutter) {
        InvalidateRect(m_lineNumGutter, nullptr, FALSE);
    }
    if (m_minimapWnd && IsWindowVisible(m_minimapWnd)) {
        InvalidateRect(m_minimapWnd, nullptr, FALSE);
    }
    if (m_settings.bookmarkHighlightCurrent && m_tocPanel.IsVisible() && m_tocList) {
        InvalidateRect(m_tocList, nullptr, FALSE);
    }
}

void MainWindow::ShowFileMenu() {
    HMENU hMenu = CreatePopupMenu();
    AppendMenuW(hMenu, MF_STRING, IDM_FILE_NEW, L"새 파일");

    HMENU hRecent = CreatePopupMenu();
    if (m_settings.recentFiles.empty()) {
        AppendMenuW(hRecent, MF_STRING | MF_GRAYED, 0, L"(최근 파일 없음)");
    } else {
        for (size_t i = 0; i < m_settings.recentFiles.size() && i < 10; ++i) {
            std::wstring label = std::to_wstring(i + 1) + L". " + m_settings.recentFiles[i];
            AppendMenuW(hRecent, MF_STRING, IDM_RECENT_BASE + i, label.c_str());
        }
    }
    AppendMenuW(hMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hRecent), L"최근 파일");
    AppendMenuW(hMenu, MF_STRING, IDM_FILE_OPEN, L"열기");
    AppendMenuW(hMenu, MF_STRING, IDM_FILE_REOPEN, L"다시 열기");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING, IDM_FILE_SAVE, L"저장");
    AppendMenuW(hMenu, MF_STRING, IDM_FILE_SAVEAS, L"새 파일로 저장");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING, IDM_FILE_CLOSE, L"현재 탭 닫기\tCtrl+W");
    AppendMenuW(hMenu, MF_STRING, IDM_FILE_CLOSEALL, L"모두 닫기");
    AppendMenuW(hMenu, MF_STRING, IDM_FILE_EXIT, L"종료");

    RECT rc = {};
    GetWindowRect(m_tbFile, &rc);
    TrackPopupMenu(hMenu, TPM_LEFTALIGN | TPM_TOPALIGN, rc.left, rc.bottom, 0, m_hwnd, nullptr);
    DestroyMenu(hMenu);
}

void MainWindow::CmdAddRefTab() {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    if (m_docs[m_activeDoc].refTabs.size() >= 50) {
        CenteredMessageBox(m_hwnd, L"최대 50개의 참고 탭만 열 수 있습니다.", L"알림", MB_ICONINFORMATION | MB_OK);
        return;
    }
    SyncCurrentRefFromEditor();
    auto& doc = m_docs[m_activeDoc];
    RefTabData rt;
    rt.title = L"참고 " + std::to_wstring(doc.refTabs.size() + 1);
    doc.refTabs.push_back(std::move(rt));
    doc.activeRefTab = (int)doc.refTabs.size() - 1;
    doc.modified = true;
    RefreshRefPanel();
    RefreshDocTabBar();
}

void MainWindow::CmdSelectRefTab(int index) {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    auto& doc = m_docs[m_activeDoc];
    if (index < 0 || index >= (int)doc.refTabs.size() || index == doc.activeRefTab) return;
    SyncCurrentRefFromEditor();
    doc.activeRefTab = index;
    RefreshRefPanel();
}

void MainWindow::CmdCloseRefTab(int index) {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    auto& doc = m_docs[m_activeDoc];
    if (index < 0 || index >= (int)doc.refTabs.size()) return;
    if (index == doc.activeRefTab) SyncCurrentRefFromEditor();

    doc.refTabs.erase(doc.refTabs.begin() + index);
    if (doc.refTabs.empty()) {
        doc.refTabs.push_back(RefTabData{});
        doc.activeRefTab = 0;
    } else if (doc.activeRefTab >= (int)doc.refTabs.size()) {
        doc.activeRefTab = (int)doc.refTabs.size() - 1;
    }
    doc.modified = true;
    RefreshRefPanel();
    RefreshDocTabBar();
}

void MainWindow::CmdDetachRefTab(int index, POINT screenPt) {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    auto& doc = m_docs[m_activeDoc];
    if (index < 0 || index >= (int)doc.refTabs.size()) return;
    if (index == doc.activeRefTab) SyncCurrentRefFromEditor();

    RefTabData detached = std::move(doc.refTabs[index]);
    doc.refTabs.erase(doc.refTabs.begin() + index);
    if (doc.refTabs.empty()) {
        doc.refTabs.push_back(RefTabData{});
        doc.activeRefTab = 0;
    } else if (doc.activeRefTab >= (int)doc.refTabs.size()) {
        doc.activeRefTab = (int)doc.refTabs.size() - 1;
    }
    doc.modified = true;
    RefreshRefPanel();
    RefreshDocTabBar();

    auto fr = std::make_unique<FloatingRefWindow>();
    fr->data = std::move(detached);

    int w = 360, h = 420;
    int x = screenPt.x - w / 2;
    int y = screenPt.y - 16;

    fr->hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        kFloatingRefClass, fr->data.title.c_str(),
        WS_POPUP | WS_THICKFRAME | WS_CAPTION | WS_SYSMENU | WS_VISIBLE | WS_CLIPCHILDREN,
        x, y, w, h,
        m_hwnd, nullptr, m_hInst, this);
    if (!fr->hwnd) return;

    SetPropW(fr->hwnd, L"OPN_FLOAT_REF", fr.get());
    ApplyWindowDarkTitleBar(fr->hwnd, m_settings.theme);

    fr->btnAttach = CreateWindowExW(0, L"BUTTON", L"붙이기",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        8, 4, 68, 24, fr->hwnd, (HMENU)IDC_FLOAT_REF_ATTACH, m_hInst, nullptr);
    SendMessageW(fr->btnAttach, WM_SETFONT, (WPARAM)m_uiFont, TRUE);
    AttachFlatButtonHover(fr->btnAttach);

    fr->editor = CreateWindowExW(
        0, MSFTEDIT_CLASS, L"",
        WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL | ES_NOHIDESEL | ES_WANTRETURN,
        0, 32, w, h - 32, fr->hwnd, (HMENU)IDC_FLOAT_REF_EDITOR, m_hInst, nullptr);
    SendMessageW(fr->editor, EM_SETEVENTMASK, 0, ENM_CHANGE | ENM_SCROLL | ENM_UPDATE);
    SendMessageW(fr->editor, EM_SETTARGETDEVICE, 0, 0);
    SendMessageW(fr->editor, EM_SHOWSCROLLBAR, SB_VERT, FALSE);
    RevokeDragDrop(fr->editor);
    SetPropW(fr->editor, L"OPN_MAIN", this);
    fr->origEdProc = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(fr->editor, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(RefEditorSubclassProc)));

    fr->scroll.Create(fr->hwnd, m_hInst);
    HWND edHwnd = fr->editor;
    fr->scroll.onScrollTo = [edHwnd](int newPos) {
        int firstVis = (int)SendMessageW(edHwnd, EM_GETFIRSTVISIBLELINE, 0, 0);
        SendMessageW(edHwnd, EM_LINESCROLL, 0, newPos - firstVis);
    };
    fr->scroll.SetTheme(m_settings.theme, true);

    ThemeColors c = GetThemeColors(m_settings.theme);
    SendMessageW(fr->editor, EM_SETBKGNDCOLOR, 0, (LPARAM)c.bgEditor);
    CHARFORMAT2W cf = {};
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_FACE | CFM_SIZE | CFM_COLOR;
    wcsncpy_s(cf.szFaceName, m_settings.defaultFontName.c_str(), LF_FACESIZE - 1);
    cf.yHeight = 8 * 20;
    cf.crTextColor = c.editorTextDefault;
    cf.dwEffects = 0;
    SendMessageW(fr->editor, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&cf);

    SetRichEditRtf(fr->editor, fr->data.rtfContent);
    if (fr->data.rtfContent.empty() || GetWindowTextLengthW(fr->editor) == 0) {
        SendMessageW(fr->editor, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
    }

    RECT crc = {};
    GetClientRect(fr->hwnd, &crc);
    SendMessageW(fr->hwnd, WM_SIZE, 0, MAKELPARAM(crc.right - crc.left, crc.bottom - crc.top));
    m_floatingRefs.push_back(std::move(fr));
}

void MainWindow::ReattachFloatingRef(HWND floatHwnd) {
    for (size_t i = 0; i < m_floatingRefs.size(); ++i) {
        if (m_floatingRefs[i] && m_floatingRefs[i]->hwnd == floatHwnd) {
            auto& fr = m_floatingRefs[i];
            if (fr->editor && IsWindow(fr->editor)) {
                fr->data.rtfContent = GetRichEditRtf(fr->editor);
            }
            if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
                auto& doc = m_docs[m_activeDoc];
                doc.refTabs.push_back(std::move(fr->data));
                doc.activeRefTab = (int)doc.refTabs.size() - 1;
                doc.modified = true;
                RefreshRefPanel();
                RefreshDocTabBar();
            }
            RemovePropW(floatHwnd, L"OPN_FLOAT_REF");
            DestroyWindow(floatHwnd);
            m_floatingRefs.erase(m_floatingRefs.begin() + i);
            return;
        }
    }
}

bool MainWindow::PasteHtmlInRichEdit(HWND hRe) {
    if (!hRe || !OpenClipboard(m_hwnd)) return false;
    UINT cfHtml = RegisterClipboardFormatW(L"HTML Format");
    std::wstring htmlText;
    if (cfHtml && IsClipboardFormatAvailable(cfHtml)) {
        HANDLE hData = GetClipboardData(cfHtml);
        if (hData) {
            const char* raw = static_cast<const char*>(GlobalLock(hData));
            if (raw) {
                std::string s(raw);
                GlobalUnlock(hData);
                size_t sf = s.find("<!--StartFragment-->");
                size_t ef = s.find("<!--EndFragment-->");
                std::string frag = (sf != std::string::npos && ef != std::string::npos && ef > sf + 20)
                    ? s.substr(sf + 20, ef - (sf + 20))
                    : s;
                int wsz = MultiByteToWideChar(CP_UTF8, 0, frag.c_str(), (int)frag.size(), nullptr, 0);
                htmlText.resize(wsz);
                if (wsz > 0) MultiByteToWideChar(CP_UTF8, 0, frag.c_str(), (int)frag.size(), &htmlText[0], wsz);
            }
        }
    } else if (IsClipboardFormatAvailable(CF_UNICODETEXT)) {
        HANDLE hData = GetClipboardData(CF_UNICODETEXT);
        if (hData) {
            const wchar_t* raw = static_cast<const wchar_t*>(GlobalLock(hData));
            if (raw) {
                std::wstring candidate(raw);
                GlobalUnlock(hData);
                if (LooksLikeHtml(candidate)) {
                    htmlText = std::move(candidate);
                }
            }
        }
    }
    CloseClipboard();

    if (htmlText.empty()) return false;
    ThemeColors c = GetThemeColors(m_settings.theme);
    std::string rtf = HtmlToRtf(htmlText, m_settings.defaultFontName, 8, c.editorTextDefault);

    struct StreamCtx { const std::string* rtf; size_t pos; } ctx{ &rtf, 0 };
    EDITSTREAM es = {};
    es.dwCookie = reinterpret_cast<DWORD_PTR>(&ctx);
    es.pfnCallback = [](DWORD_PTR cookie, LPBYTE buf, LONG cb, LONG* pcb) -> DWORD {
        auto* sc = reinterpret_cast<StreamCtx*>(cookie);
        size_t rem = sc->rtf->size() - sc->pos;
        LONG n = (LONG)(rem < (size_t)cb ? rem : (size_t)cb);
        if (n > 0) {
            memcpy(buf, sc->rtf->data() + sc->pos, n);
            sc->pos += n;
        }
        *pcb = n;
        return 0;
    };
    SendMessageW(hRe, EM_STREAMIN, SF_RTF | SFF_SELECTION, reinterpret_cast<LPARAM>(&es));
    return true;
}

HWND MainWindow::GetActiveEditor() const {
    if (m_lastActiveEditor == m_refEditor && m_refPanel.IsVisible() && IsWindowVisible(m_refEditor)) {
        return m_refEditor;
    }
    for (const auto& fr : m_floatingRefs) {
        if (fr && fr->editor == m_lastActiveEditor && IsWindow(fr->editor)) {
            return fr->editor;
        }
    }
    return m_mainEditor;
}

void MainWindow::SyncToolbarFormatFromEditor() {
    HWND ed = GetActiveEditor();
    if (!ed) return;
    CHARFORMAT2W cf = {};
    cf.cbSize = sizeof(cf);
    SendMessageW(ed, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
    if ((cf.dwMask & CFM_FACE) && cf.szFaceName[0] != 0) {
        m_cmbFont.SelectByText(cf.szFaceName);
    }
    if ((cf.dwMask & CFM_SIZE) && cf.yHeight > 0) {
        m_cmbSize.SelectByText(std::to_wstring(cf.yHeight / 20));
    }
}

void MainWindow::ApplyFontFamily(const std::wstring& fontName) {
    HWND ed = GetActiveEditor();
    CHARFORMAT2W cf = {};
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_FACE;
    wcsncpy_s(cf.szFaceName, fontName.c_str(), LF_FACESIZE - 1);
    if (GetWindowTextLengthW(ed) == 0) {
        SendMessageW(ed, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&cf);
        SendMessageW(ed, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
    } else {
        SendMessageW(ed, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
    }
    SetFocus(ed);
}

void MainWindow::ApplyFontSize(int ptSize) {
    HWND ed = GetActiveEditor();
    CHARFORMAT2W cf = {};
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_SIZE;
    cf.yHeight = ptSize * 20;
    if (GetWindowTextLengthW(ed) == 0) {
        SendMessageW(ed, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&cf);
        SendMessageW(ed, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
    } else {
        SendMessageW(ed, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
    }
    SetFocus(ed);
}

void MainWindow::ClearFormattingAtSelectionOrBlock() {
    if (!m_mainEditor) return;
    CHARRANGE savedSel = {};
    SendMessageW(m_mainEditor, EM_EXGETSEL, 0, (LPARAM)&savedSel);
    bool noSel = (savedSel.cpMin == savedSel.cpMax);
    if (noSel) {
        int lineIdx = (int)SendMessageW(m_mainEditor, EM_EXLINEFROMCHAR, 0, savedSel.cpMin);
        int lineStart = (int)SendMessageW(m_mainEditor, EM_LINEINDEX, lineIdx, 0);
        int lineLen = (int)SendMessageW(m_mainEditor, EM_LINELENGTH, lineStart, 0);
        if (lineStart >= 0 && lineLen > 0) {
            CHARRANGE blockCr = { lineStart, lineStart + lineLen };
            SendMessageW(m_mainEditor, EM_EXSETSEL, 0, (LPARAM)&blockCr);
        }
    }

    ThemeColors c = GetThemeColors(m_settings.theme);
    CHARFORMAT2W cf = {};
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_FACE | CFM_SIZE | CFM_COLOR | CFM_BACKCOLOR |
                CFM_BOLD | CFM_ITALIC | CFM_UNDERLINE | CFM_STRIKEOUT | CFM_UNDERLINETYPE;
    wcsncpy_s(cf.szFaceName, m_settings.defaultFontName.c_str(), LF_FACESIZE - 1);
    cf.yHeight = m_settings.defaultFontSize * 20;
    cf.crTextColor = c.editorTextDefault;
    cf.dwEffects = CFE_AUTOBACKCOLOR;
    cf.bUnderlineType = CFU_UNDERLINENONE;
    SendMessageW(m_mainEditor, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);

    if (noSel) {
        SendMessageW(m_mainEditor, EM_EXSETSEL, 0, (LPARAM)&savedSel);
    }
    SyncToolbarFormatFromEditor();
    SetFocus(m_mainEditor);
}

void MainWindow::ToggleCharEffect(DWORD mask, DWORD effect) {
    HWND ed = GetActiveEditor();
    CHARFORMAT2W cf = {};
    cf.cbSize = sizeof(cf);
    SendMessageW(ed, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
    cf.dwMask = mask;
    cf.dwEffects ^= effect;
    SendMessageW(ed, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
    SetFocus(ed);
}

void MainWindow::ShowTextColorMenu() {
    HMENU hMenu = CreatePopupMenu();
    AppendMenuW(hMenu, MF_STRING, IDM_TEXTCOLOR_DEFAULT, L"기본값 (자동)");
    AppendMenuW(hMenu, MF_STRING, IDM_TEXTCOLOR_PICK, L"색상 선택...");

    RECT rc = {};
    GetWindowRect(m_tbTextColor, &rc);
    TrackPopupMenu(hMenu, TPM_LEFTALIGN | TPM_TOPALIGN, rc.left, rc.bottom, 0, m_hwnd, nullptr);
    DestroyMenu(hMenu);
}

void MainWindow::SetDefaultTextColor() {
    HWND ed = GetActiveEditor();
    ThemeColors c = GetThemeColors(m_settings.theme);
    CHARFORMAT2W cf = {};
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_COLOR;
    cf.dwEffects = 0;
    cf.crTextColor = c.editorTextDefault;
    SendMessageW(ed, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
    SetFocus(ed);
}

void MainWindow::PickTextColor() {
    HWND ed = GetActiveEditor();
    ThemeColors c = GetThemeColors(m_settings.theme);
    CHARFORMAT2W cur = {};
    cur.cbSize = sizeof(cur);
    SendMessageW(ed, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&cur);
    COLORREF initCol = (cur.dwMask & CFM_COLOR) && !(cur.dwEffects & CFE_AUTOCOLOR)
        ? cur.crTextColor : c.editorTextDefault;

    ColorPickerDialog dlg;
    auto res = dlg.ShowModal(m_hwnd, m_hInst, m_settings.theme, initCol, false);
    if (res.accepted) {
        if (res.isDefaultOrNone) {
            SetDefaultTextColor();
        } else {
            CHARFORMAT2W cf = {};
            cf.cbSize = sizeof(cf);
            cf.dwMask = CFM_COLOR;
            cf.dwEffects = 0;
            cf.crTextColor = res.color;
            SendMessageW(ed, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
            SetFocus(ed);
        }
    }
}

void MainWindow::PickBackColor() {
    HWND ed = GetActiveEditor();
    CHARFORMAT2W cur = {};
    cur.cbSize = sizeof(cur);
    SendMessageW(ed, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&cur);
    COLORREF initCol = (cur.dwMask & CFM_BACKCOLOR) && !(cur.dwEffects & CFE_AUTOBACKCOLOR)
        ? cur.crBackColor : RGB(254, 243, 199);

    ColorPickerDialog dlg;
    auto res = dlg.ShowModal(m_hwnd, m_hInst, m_settings.theme, initCol, true);
    if (res.accepted) {
        CHARFORMAT2W cf = {};
        cf.cbSize = sizeof(cf);
        cf.dwMask = CFM_BACKCOLOR;
        if (res.isDefaultOrNone) {
            cf.dwEffects = CFE_AUTOBACKCOLOR;
        } else {
            cf.dwEffects = 0;
            cf.crBackColor = res.color;
        }
        SendMessageW(ed, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
        SetFocus(ed);
    }
}

void MainWindow::DoFindNext(const std::wstring& query) {
    if (query.empty()) return;
    CHARRANGE sel = {};
    SendMessageW(m_mainEditor, EM_EXGETSEL, 0, (LPARAM)&sel);

    FINDTEXTEXW ft = {};
    ft.chrg.cpMin = sel.cpMax;
    ft.chrg.cpMax = -1;
    ft.lpstrText = query.c_str();

    LRESULT pos = SendMessageW(m_mainEditor, EM_FINDTEXTEXW, FR_DOWN, (LPARAM)&ft);
    if (pos == -1) {
        // Wrap around to top
        ft.chrg.cpMin = 0;
        ft.chrg.cpMax = -1;
        pos = SendMessageW(m_mainEditor, EM_FINDTEXTEXW, FR_DOWN, (LPARAM)&ft);
    }
    if (pos != -1) {
        SendMessageW(m_mainEditor, EM_EXSETSEL, 0, (LPARAM)&ft.chrgText);
        SendMessageW(m_mainEditor, EM_SCROLLCARET, 0, 0);
    } else {
        CenteredMessageBox(m_findDlg.GetHwnd(), L"일치하는 텍스트를 찾을 수 없습니다.", L"찾기", MB_ICONINFORMATION | MB_OK);
    }
}

void MainWindow::DoReplace(const std::wstring& query, const std::wstring& replacement) {
    if (query.empty()) return;
    CHARRANGE sel = {};
    SendMessageW(m_mainEditor, EM_EXGETSEL, 0, (LPARAM)&sel);

    if (sel.cpMax > sel.cpMin) {
        std::wstring selected(sel.cpMax - sel.cpMin + 1, 0);
        TEXTRANGEW tr = {};
        tr.chrg = sel;
        tr.lpstrText = &selected[0];
        LRESULT got = SendMessageW(m_mainEditor, EM_GETTEXTRANGE, 0, (LPARAM)&tr);
        selected.resize(got);
        if (_wcsicmp(selected.c_str(), query.c_str()) == 0) {
            SendMessageW(m_mainEditor, EM_REPLACESEL, TRUE, (LPARAM)replacement.c_str());
        }
    }
    DoFindNext(query);
}

void MainWindow::DoReplaceAll(const std::wstring& query, const std::wstring& replacement) {
    if (query.empty()) return;
    int count = 0;
    LONG startPos = 0;

    while (true) {
        FINDTEXTEXW ft = {};
        ft.chrg.cpMin = startPos;
        ft.chrg.cpMax = -1;
        ft.lpstrText = query.c_str();
        LRESULT pos = SendMessageW(m_mainEditor, EM_FINDTEXTEXW, FR_DOWN, (LPARAM)&ft);
        if (pos == -1) break;
        SendMessageW(m_mainEditor, EM_EXSETSEL, 0, (LPARAM)&ft.chrgText);
        SendMessageW(m_mainEditor, EM_REPLACESEL, TRUE, (LPARAM)replacement.c_str());
        startPos = ft.chrgText.cpMin + (LONG)replacement.size();
        ++count;
    }

    std::wstring msg = std::to_wstring(count) + L"개 항목을 바꾸었습니다.";
    CenteredMessageBox(m_findDlg.GetHwnd(), msg.c_str(), L"모두 바꾸기", MB_ICONINFORMATION | MB_OK);
}

void MainWindow::ExecuteAction(ActionId action) {
    switch (action) {
    case ActionId::NewFile:       CmdNewFile(); break;
    case ActionId::OpenFile:      CmdOpenFile(); break;
    case ActionId::ReopenFile:    CmdReopenFile(); break;
    case ActionId::SaveFile:      CmdSaveFile(false); break;
    case ActionId::SaveAsFile:    CmdSaveFile(true); break;
    case ActionId::CloseTab:      CmdCloseTab(m_activeDoc); break;
    case ActionId::CloseAll:      CmdCloseAll(); break;
    case ActionId::Find: {
        HWND focus = GetFocus();
        auto isInPanel = [&](const DockPanel& p) {
            HWND ph = p.GetHwnd();
            return ph && p.IsVisible() && (focus == ph || IsChild(ph, focus));
        };
        if (isInPanel(m_tocPanel)) {
            if (!m_tocPanel.IsSearchVisible()) TogglePanelSearch(0);
            else if (m_tocSearchEdit) { SetFocus(m_tocSearchEdit); SendMessageW(m_tocSearchEdit, EM_SETSEL, 0, -1); }
        } else if (isInPanel(m_refPanel)) {
            if (!m_refPanel.IsSearchVisible()) TogglePanelSearch(2);
            else if (m_refSearchEdit) { SetFocus(m_refSearchEdit); SendMessageW(m_refSearchEdit, EM_SETSEL, 0, -1); }
        } else if (isInPanel(m_memoPanel)) {
            if (!m_memoPanel.IsSearchVisible()) TogglePanelSearch(1);
            else if (m_memoSearchEdit) { SetFocus(m_memoSearchEdit); SendMessageW(m_memoSearchEdit, EM_SETSEL, 0, -1); }
        } else {
            m_findDlg.Show(false);
        }
        break;
    }
    case ActionId::Replace:       m_findDlg.Show(true); break;
    case ActionId::ToggleToc:     CmdToggleToc(); break;
    case ActionId::ToggleRef:     CmdToggleRef(); break;
    case ActionId::ToggleMemo:    CmdToggleMemo(); break;
    case ActionId::AddMemo:       CmdAddMemo(); break;
    case ActionId::ToggleMinimap: CmdToggleMinimap(); break;
    case ActionId::AddTocHeading: CmdAddTocHeading(); break;
    case ActionId::PrevBookmark:  CmdNavigateBookmark(false); break;
    case ActionId::NextBookmark:  CmdNavigateBookmark(true); break;
    case ActionId::ToggleBold:    ToggleCharEffect(CFM_BOLD, CFE_BOLD); break;
    case ActionId::ToggleItalic:  ToggleCharEffect(CFM_ITALIC, CFE_ITALIC); break;
    case ActionId::OpenSettings:  CmdOpenSettings(); break;
    default: break;
    }
}

bool MainWindow::HandleShortcutMessage(const MSG& msg) {
    if (msg.message != WM_KEYDOWN && msg.message != WM_SYSKEYDOWN) return false;
    // Do not intercept keys meant for the Find dialog
    if (m_findDlg.GetHwnd() && (msg.hwnd == m_findDlg.GetHwnd() || IsChild(m_findDlg.GetHwnd(), msg.hwnd))) {
        return false;
    }

    UINT vk = (UINT)msg.wParam;
    if (vk == VK_CONTROL || vk == VK_SHIFT || vk == VK_MENU) return false;
    if (vk == VK_ESCAPE && msg.message == WM_KEYDOWN) {
        HWND focus = GetFocus();
        auto isInPanel = [&](const DockPanel& p) {
            HWND ph = p.GetHwnd();
            return ph && p.IsVisible() && (focus == ph || IsChild(ph, focus));
        };
        if (isInPanel(m_tocPanel) && m_tocPanel.IsSearchVisible()) {
            ClosePanelSearch(0);
            return true;
        }
        if (isInPanel(m_memoPanel) && m_memoPanel.IsSearchVisible()) {
            ClosePanelSearch(1);
            return true;
        }
        if (isInPanel(m_refPanel) && m_refPanel.IsSearchVisible()) {
            ClosePanelSearch(2);
            return true;
        }
    }

    UINT mods = 0;
    if (GetKeyState(VK_CONTROL) & 0x8000) mods |= MOD_CONTROL;
    if (GetKeyState(VK_MENU) & 0x8000)    mods |= MOD_ALT;
    if (GetKeyState(VK_SHIFT) & 0x8000)   mods |= MOD_SHIFT;

    if (mods == MOD_CONTROL && vk == 'Z') {
        HWND focus = GetFocus();
        if (focus == m_mainEditor) {
            if (SendMessageW(m_mainEditor, EM_CANUNDO, 0, 0)) {
                SendMessageW(m_mainEditor, EM_UNDO, 0, 0);
                SyncMainScrollbar();
                if (m_settings.showLineNumbers && m_lineNumGutter) {
                    InvalidateRect(m_lineNumGutter, nullptr, FALSE);
                }
                return true;
            }
            UndoSidePanel();
            return true;
        }
        if (focus == m_refEditor) {
            SendMessageW(m_refEditor, EM_UNDO, 0, 0);
            SyncRefScrollbar();
            return true;
        }
        for (const auto& fr : m_floatingRefs) {
            if (fr && fr->editor == focus) {
                SendMessageW(focus, EM_UNDO, 0, 0);
                return true;
            }
        }
        if (focus == m_memoEdit) {
            if (SendMessageW(m_memoEdit, EM_CANUNDO, 0, 0)) {
                SendMessageW(m_memoEdit, EM_UNDO, 0, 0);
                SyncMemoEditScrollbar();
                return true;
            }
            UndoSidePanel();
            return true;
        }
        if (focus == m_tocSearchEdit || focus == m_memoSearchEdit || focus == m_refSearchEdit) {
            SendMessageW(focus, EM_UNDO, 0, 0);
            return true;
        }
        auto isInPanel = [&](const DockPanel& p) {
            HWND ph = p.GetHwnd();
            return ph && p.IsVisible() && (focus == ph || IsChild(ph, focus));
        };
        if (isInPanel(m_tocPanel) || isInPanel(m_memoPanel)) {
            UndoSidePanel();
            return true;
        }
    }

    ActionId action;
    if (m_settings.MatchAction(mods, vk, action)) {
        ExecuteAction(action);
        return true;
    }
    return false;
}

void MainWindow::UpdateWindowTitle() {
    if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
        std::wstring t = m_docs[m_activeDoc].displayName + L" - OnePeek Note";
        SetWindowTextW(m_hwnd, t.c_str());
    } else {
        SetWindowTextW(m_hwnd, L"OnePeek Note");
    }
}

LRESULT CALLBACK MainWindow::RefContainerProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    MainWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = reinterpret_cast<MainWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) {
        if (msg == WM_SIZE) {
            RECT rc = {};
            GetClientRect(hwnd, &rc);
            int w = rc.right - rc.left;
            int h = rc.bottom - rc.top;
            const int sbW = self->m_refScroll.IsVisible() ? 12 : 0;
            if (self->m_refTabBar.GetHwnd())
                MoveWindow(self->m_refTabBar.GetHwnd(), 0, 0, w, 30, TRUE);
            if (self->m_refEditor)
                MoveWindow(self->m_refEditor, 0, 30, std::max(0, w - sbW), std::max(0, h - 30), TRUE);
            if (self->m_refScroll.GetHwnd()) {
                MoveWindow(self->m_refScroll.GetHwnd(), std::max(0, w - 12), 30, 12, std::max(0, h - 30), TRUE);
                self->SyncRefScrollbar();
            }
            return 0;
        }
        if (msg == WM_NOTIFY) {
            auto* nm = reinterpret_cast<NMHDR*>(lp);
            if (nm && nm->idFrom == IDC_REF_EDITOR && nm->code == EN_SELCHANGE) {
                self->SyncToolbarFormatFromEditor();
            }
            return 0;
        }
        if (msg == WM_COMMAND && LOWORD(wp) == IDC_REF_EDITOR && (HIWORD(wp) == EN_VSCROLL || HIWORD(wp) == EN_UPDATE)) {
            self->SyncRefScrollbar();
            return 0;
        }
        if (msg == WM_COMMAND && LOWORD(wp) == IDC_REF_EDITOR && HIWORD(wp) == EN_CHANGE) {
            if (!self->m_suppressChange && self->m_activeDoc >= 0 && self->m_activeDoc < (int)self->m_docs.size()) {
                auto& doc = self->m_docs[self->m_activeDoc];
                if (doc.activeRefTab >= 0 && doc.activeRefTab < (int)doc.refTabs.size()) {
                    if (!doc.refTabs[doc.activeRefTab].modified) {
                        doc.refTabs[doc.activeRefTab].modified = true;
                        doc.modified = true;
                        // Refresh tab indicators without reloading editor content
                        std::vector<TabItemInfo> items;
                        for (const auto& r : doc.refTabs) items.push_back({ r.title, r.modified });
                        self->m_refTabBar.SetTabs(items, doc.activeRefTab);
                        self->RefreshDocTabBar();
                    }
                }
            }
            self->SyncRefScrollbar();
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK MainWindow::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    MainWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = reinterpret_cast<MainWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->m_hwnd = hwnd;
    } else {
        self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->HandleMessage(msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static size_t FindCaseInsensitive(const std::wstring& haystack, const std::wstring& needle, size_t start = 0) {
    if (needle.empty() || start >= haystack.size()) return std::wstring::npos;
    std::wstring h = haystack, n = needle;
    CharLowerBuffW(&h[0], (DWORD)h.size());
    CharLowerBuffW(&n[0], (DWORD)n.size());
    return h.find(n, start);
}

static void DrawHighlightedSingleLine(HDC hdc, const std::wstring& text, const std::wstring& query,
                                      RECT rc, COLORREF hlBg) {
    if (!query.empty()) {
        size_t pos = FindCaseInsensitive(text, query);
        if (pos != std::wstring::npos) {
            SIZE preSz = {}, matchSz = {};
            if (pos > 0) GetTextExtentPoint32W(hdc, text.c_str(), (int)pos, &preSz);
            GetTextExtentPoint32W(hdc, text.c_str() + pos, (int)query.size(), &matchSz);
            int hlLeft = rc.left + preSz.cx;
            int hlRight = std::min<int>(rc.right, hlLeft + matchSz.cx);
            if (hlRight > hlLeft && hlLeft < rc.right) {
                RECT hlRc = { hlLeft, rc.top + 3, hlRight, rc.bottom - 3 };
                HBRUSH hlBr = CreateSolidBrush(hlBg);
                FillRect(hdc, &hlRc, hlBr);
                DeleteObject(hlBr);
            }
        }
    }
    DrawTextW(hdc, text.c_str(), -1, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
}

static void DrawExpandTriangleButton(HDC hdc, const RECT& itemRc, bool expanded, COLORREF col) {
    RECT btnRc = { itemRc.left + 4, itemRc.top + 5, itemRc.left + 18, itemRc.top + 19 };
    HPEN pen = CreatePen(PS_SOLID, 1, col);
    HPEN oldP = (HPEN)SelectObject(hdc, pen);
    HBRUSH oldB = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
    Rectangle(hdc, btnRc.left, btnRc.top, btnRc.right, btnRc.bottom);

    int bcx = (btnRc.left + btnRc.right) / 2;
    int bcy = (btnRc.top + btnRc.bottom) / 2;
    HBRUSH triBr = CreateSolidBrush(col);
    SelectObject(hdc, triBr);
    if (expanded) {
        POINT pts[3] = { { bcx - 4, bcy - 2 }, { bcx + 4, bcy - 2 }, { bcx, bcy + 3 } };
        Polygon(hdc, pts, 3);
    } else {
        POINT pts[3] = { { bcx - 2, bcy - 4 }, { bcx + 3, bcy }, { bcx - 2, bcy + 4 } };
        Polygon(hdc, pts, 3);
    }
    SelectObject(hdc, oldB);
    SelectObject(hdc, oldP);
    DeleteObject(triBr);
    DeleteObject(pen);
}

LRESULT MainWindow::HandleMessage(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_GETMINMAXINFO: {
        auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
        mmi->ptMinTrackSize.x = 800;
        mmi->ptMinTrackSize.y = 400;
        return 0;
    }
    case WM_SIZE:
        LayoutAll();
        return 0;
    case WM_ERASEBKGND: {
        HDC hdc = (HDC)wp;
        RECT rc = {};
        GetClientRect(m_hwnd, &rc);
        if (m_toolbarBrush) {
            RECT tbRc = { 0, 0, rc.right, kToolbarHeight };
            FillRect(hdc, &tbRc, m_toolbarBrush);
        }
        return 1;
    }
    case WM_MEASUREITEM: {
        auto* mis = reinterpret_cast<MEASUREITEMSTRUCT*>(lp);
        if (mis && mis->CtlID == IDC_TOC_LIST) {
            int h = 24;
            if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
                const auto& tocs = m_docs[m_activeDoc].tocEntries;
                if (mis->itemID < tocs.size() && tocs[mis->itemID].expanded) {
                    h += (int)tocs[mis->itemID].previewLines.size() * 18 + 4;
                }
            }
            mis->itemHeight = h;
            return TRUE;
        }
        if (mis && mis->CtlID == IDC_MEMO_LIST) {
            int h = 24;
            if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
                const auto& memos = m_docs[m_activeDoc].memos;
                if (mis->itemID < memos.size() && memos[mis->itemID].expanded) {
                    h += 68;
                }
            }
            mis->itemHeight = h;
            return TRUE;
        }
        break;
    }
    case WM_DRAWITEM: {
        auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
        if (dis && dis->CtlID == IDC_MEMO_LIST) {
            if ((int)dis->itemID < 0 || m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return TRUE;
            const auto& memos = m_docs[m_activeDoc].memos;
            if (dis->itemID >= memos.size()) return TRUE;
            const auto& entry = memos[dis->itemID];
            ThemeColors c = GetThemeColors(m_settings.theme);

            bool selected = (dis->itemState & ODS_SELECTED) != 0;
            HBRUSH bg = CreateSolidBrush(selected ? c.bgTabHover : c.bgPanel);
            FillRect(dis->hDC, &dis->rcItem, bg);
            DeleteObject(bg);

            DrawExpandTriangleButton(dis->hDC, dis->rcItem, entry.expanded, c.textSecondary);

            HFONT oldF = (HFONT)SelectObject(dis->hDC, m_uiFont);
            SetBkMode(dis->hDC, TRANSPARENT);
            SetTextColor(dis->hDC, c.textPrimary);
            std::wstring memoTitle = m_settings.memoShowLineNum
                ? (L"[" + std::to_wstring(entry.lineIndex + 1) + L"] " + entry.word)
                : entry.word;
            RECT titleRc = { dis->rcItem.left + 22, dis->rcItem.top, dis->rcItem.right - 4, dis->rcItem.top + 24 };
            COLORREF hlBg = (ResolveTheme(m_settings.theme) == AppTheme::Dark) ? RGB(140, 100, 15) : RGB(255, 224, 102);
            DrawHighlightedSingleLine(dis->hDC, memoTitle, m_memoSearchQuery, titleRc, hlBg);

            if (entry.expanded && (int)dis->itemID != m_activeMemoEditIdx) {
                int sbW = m_memoScroll.IsVisible() ? 12 : 0;
                RECT boxRc = { dis->rcItem.left + 22, dis->rcItem.top + 25, dis->rcItem.right - sbW - 4, dis->rcItem.bottom - 4 };
                HBRUSH cb = CreateSolidBrush(c.bgControl);
                FillRect(dis->hDC, &boxRc, cb);
                DeleteObject(cb);
                HPEN bPen = CreatePen(PS_SOLID, 1, c.border);
                HPEN oldBP = (HPEN)SelectObject(dis->hDC, bPen);
                HBRUSH oldBB = (HBRUSH)SelectObject(dis->hDC, GetStockObject(NULL_BRUSH));
                Rectangle(dis->hDC, boxRc.left, boxRc.top, boxRc.right, boxRc.bottom);
                SelectObject(dis->hDC, oldBB);
                SelectObject(dis->hDC, oldBP);
                DeleteObject(bPen);

                SetTextColor(dis->hDC, c.textSecondary);
                RECT tr = { boxRc.left + 5, boxRc.top + 3, boxRc.right - 5, boxRc.bottom - 3 };
                DrawTextW(dis->hDC, entry.content.empty() ? L"(클릭하여 메모 입력)" : entry.content.c_str(),
                    -1, &tr, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);
            }
            SelectObject(dis->hDC, oldF);
            return TRUE;
        }
        if (dis && dis->CtlID == IDC_TOC_LIST) {
            if ((int)dis->itemID < 0 || m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return TRUE;
            const auto& tocs = m_docs[m_activeDoc].tocEntries;
            if (dis->itemID >= tocs.size()) return TRUE;
            const auto& entry = tocs[dis->itemID];
            ThemeColors c = GetThemeColors(m_settings.theme);

            int firstVis = m_mainEditor ? (int)SendMessageW(m_mainEditor, EM_GETFIRSTVISIBLELINE, 0, 0) : -1;
            int activeBmIdx = -1;
            if (m_settings.bookmarkHighlightCurrent && firstVis >= 0) {
                for (size_t i = 0; i < tocs.size(); ++i) {
                    if (tocs[i].lineIndex <= firstVis) activeBmIdx = (int)i;
                    else break;
                }
            }
            bool isCurrentPos = m_settings.bookmarkHighlightCurrent && ((int)dis->itemID == activeBmIdx);
            bool selected = (dis->itemState & ODS_SELECTED) != 0;
            COLORREF rowBg = isCurrentPos ? c.bgTabActive : (selected ? c.bgTabHover : c.bgPanel);
            HBRUSH bg = CreateSolidBrush(rowBg);
            FillRect(dis->hDC, &dis->rcItem, bg);
            DeleteObject(bg);
            if (isCurrentPos) {
                HBRUSH acc = CreateSolidBrush(c.accent);
                RECT accR = { dis->rcItem.left, dis->rcItem.top + 2, dis->rcItem.left + 3, dis->rcItem.top + 22 };
                FillRect(dis->hDC, &accR, acc);
                DeleteObject(acc);
            }

            // Expand/collapse button on the leftmost side
            DrawExpandTriangleButton(dis->hDC, dis->rcItem, entry.expanded, c.textSecondary);

            HFONT oldF = (HFONT)SelectObject(dis->hDC, m_uiFont);
            SetBkMode(dis->hDC, TRANSPARENT);
            SetTextColor(dis->hDC, c.textPrimary);
            std::wstring label = m_settings.bookmarkShowLineNum
                ? (L"[" + std::to_wstring(entry.lineIndex + 1) + L"] " + entry.title)
                : entry.title;
            RECT titleRc = { dis->rcItem.left + 22, dis->rcItem.top, dis->rcItem.right - 4, dis->rcItem.top + 24 };
            COLORREF hlBg = (ResolveTheme(m_settings.theme) == AppTheme::Dark) ? RGB(140, 100, 15) : RGB(255, 224, 102);
            DrawHighlightedSingleLine(dis->hDC, label, m_tocSearchQuery, titleRc, hlBg);

            if (entry.expanded) {
                SetTextColor(dis->hDC, c.textSecondary);
                int py = dis->rcItem.top + 24;
                for (const auto& pl : entry.previewLines) {
                    RECT pr = { dis->rcItem.left + 22, py, dis->rcItem.right - 6, py + 18 };
                    DrawHighlightedSingleLine(dis->hDC, pl.empty() ? L" " : pl, m_tocSearchQuery, pr, hlBg);
                    py += 18;
                }
            }
            SelectObject(dis->hDC, oldF);
            return TRUE;
        }
        if (dis && dis->CtlType == ODT_BUTTON) {
            DrawFlatButtonBase(dis, m_settings.theme, false, true, false);
            DrawToolbarIcon(dis);
            return TRUE;
        }
        break;
    }
    case WM_DROPFILES: {
        HDROP hDrop = reinterpret_cast<HDROP>(wp);
        UINT count = DragQueryFileW(hDrop, 0xFFFFFFFF, nullptr, 0);
        for (UINT i = 0; i < count; ++i) {
            wchar_t path[MAX_PATH] = {};
            if (DragQueryFileW(hDrop, i, path, MAX_PATH) > 0) {
                OpenFilePath(path);
            }
        }
        DragFinish(hDrop);
        return 0;
    }
    case WM_SETTINGCHANGE:
        if (m_settings.theme == AppTheme::System) {
            ApplyTheme();
        }
        return 0;
    case WM_NOTIFY: {
        auto* nm = reinterpret_cast<NMHDR*>(lp);
        if (nm && nm->idFrom == IDC_MAIN_EDITOR && nm->code == EN_SELCHANGE) {
            SyncToolbarFormatFromEditor();
        }
        return 0;
    }
    case WM_CTLCOLORLISTBOX: {
        HDC hdc = (HDC)wp;
        ThemeColors c = GetThemeColors(m_settings.theme);
        SetTextColor(hdc, c.textPrimary);
        SetBkColor(hdc, c.bgPanel);
        return (LRESULT)m_panelBrush;
    }
    case WM_CTLCOLOREDIT: {
        HDC hdc = (HDC)wp;
        ThemeColors c = GetThemeColors(m_settings.theme);
        SetTextColor(hdc, c.textPrimary);
        SetBkColor(hdc, c.bgControl);
        static HBRUSH s_searchBrush = nullptr;
        static COLORREF s_searchCol = 0;
        if (!s_searchBrush || s_searchCol != c.bgControl) {
            if (s_searchBrush) DeleteObject(s_searchBrush);
            s_searchCol = c.bgControl;
            s_searchBrush = CreateSolidBrush(c.bgControl);
        }
        return (LRESULT)s_searchBrush;
    }
    case WM_COMMAND: {
        int id = LOWORD(wp);
        int code = HIWORD(wp);

        if (id == IDC_MAIN_EDITOR && code == EN_CHANGE) {
            if (!m_suppressChange && m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
                if (!m_docs[m_activeDoc].modified) {
                    m_docs[m_activeDoc].modified = true;
                    RefreshDocTabBar();
                }
                SyncTocOnEdit();
            }
            if (m_settings.showLineNumbers && m_lineNumGutter) {
                InvalidateRect(m_lineNumGutter, nullptr, FALSE);
            }
            if (m_minimapWnd && IsWindowVisible(m_minimapWnd)) {
                InvalidateRect(m_minimapWnd, nullptr, FALSE);
            }
            SyncMainScrollbar();
            return 0;
        }
        if (id == IDC_MAIN_EDITOR && (code == EN_VSCROLL || code == EN_UPDATE)) {
            if (m_settings.showLineNumbers && m_lineNumGutter) {
                InvalidateRect(m_lineNumGutter, nullptr, FALSE);
            }
            if (m_minimapWnd && IsWindowVisible(m_minimapWnd)) {
                InvalidateRect(m_minimapWnd, nullptr, FALSE);
            }
            SyncMainScrollbar();
            return 0;
        }
        if (id == IDC_MEMO_EDIT && code == EN_CHANGE) {
            CommitMemoEdit();
            SyncMemoEditScrollbar();
            return 0;
        }

        if (id == IDC_TOC_LIST && code == LBN_SELCHANGE) {
            int sel = (int)SendMessageW(m_tocList, LB_GETCURSEL, 0, 0);
            if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
                const auto& tocs = m_docs[m_activeDoc].tocEntries;
                if (sel >= 0 && sel < (int)tocs.size()) {
                    JumpToEditorLine(tocs[sel].lineIndex);
                }
            }
            return 0;
        }

        if (id == IDC_MEMO_LIST && code == LBN_SELCHANGE) {
            int sel = (int)SendMessageW(m_memoList, LB_GETCURSEL, 0, 0);
            if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
                const auto& memos = m_docs[m_activeDoc].memos;
                if (sel >= 0 && sel < (int)memos.size()) {
                    JumpToEditorLine(memos[sel].lineIndex);
                }
            }
            return 0;
        }

        // Toolbar & Menu commands
        switch (id) {
        case IDC_TB_FILE:     ShowFileMenu(); break;
        case IDC_TB_NEW:
        case IDM_FILE_NEW:    CmdNewFile(); break;
        case IDC_TB_OPEN:
        case IDM_FILE_OPEN:   CmdOpenFile(); break;
        case IDM_FILE_REOPEN: CmdReopenFile(); break;
        case IDC_TB_SAVE:
        case IDM_FILE_SAVE:   CmdSaveFile(false); break;
        case IDM_FILE_SAVEAS: CmdSaveFile(true); break;
        case IDM_FILE_CLOSE:  CmdCloseTab(m_activeDoc); break;
        case IDM_FILE_CLOSEALL: CmdCloseAll(); break;
        case IDM_FILE_EXIT:   PostMessageW(m_hwnd, WM_CLOSE, 0, 0); break;
        case IDC_TB_FIND:     m_findDlg.Show(); break;
        case IDC_TB_TOC:      CmdToggleToc(); break;
        case IDC_TB_REF:      CmdToggleRef(); break;
        case IDC_TB_MEMO:     CmdToggleMemo(); break;
        case IDC_TB_MINIMAP:  CmdToggleMinimap(); break;
        case IDC_TB_SETTINGS: CmdOpenSettings(); break;
        case IDC_TB_BOLD:     ToggleCharEffect(CFM_BOLD, CFE_BOLD); break;
        case IDC_TB_ITALIC:   ToggleCharEffect(CFM_ITALIC, CFE_ITALIC); break;
        case IDC_TB_TEXTCOLOR: PickTextColor(); break;
        case IDM_TEXTCOLOR_DEFAULT: SetDefaultTextColor(); break;
        case IDM_TEXTCOLOR_PICK: PickTextColor(); break;
        case IDC_TB_BACKCOLOR: PickBackColor(); break;
        default:
            if (id >= IDM_RECENT_BASE && id < IDM_RECENT_BASE + 10) {
                int rIdx = id - IDM_RECENT_BASE;
                if (rIdx >= 0 && rIdx < (int)m_settings.recentFiles.size()) {
                    OpenFilePath(m_settings.recentFiles[rIdx]);
                }
            }
            break;
        }
        return 0;
    }
    case WM_CLOSE: {
        while (!m_floatingRefs.empty()) {
            ReattachFloatingRef(m_floatingRefs.back()->hwnd);
        }
        auto saveWindowPlacement = [&]() {
            WINDOWPLACEMENT wp = { sizeof(wp) };
            GetWindowPlacement(m_hwnd, &wp);
            HMONITOR hMon = MonitorFromWindow(m_hwnd, MONITOR_DEFAULTTONEAREST);
            MONITORINFOEXW mi = {};
            mi.cbSize = sizeof(mi);
            GetMonitorInfoW(hMon, &mi);
            m_settings.hasWindowPlacement = true;
            m_settings.winMaximized = (wp.showCmd == SW_SHOWMAXIMIZED);
            m_settings.winMonitorName = mi.szDevice;
            if (wp.showCmd == SW_SHOWNORMAL) {
                RECT wr = {};
                GetWindowRect(m_hwnd, &wr);
                m_settings.winX = wr.left;
                m_settings.winY = wr.top;
                m_settings.winW = wr.right - wr.left;
                m_settings.winH = wr.bottom - wr.top;
            } else {
                int offX = mi.rcWork.left - mi.rcMonitor.left;
                int offY = mi.rcWork.top - mi.rcMonitor.top;
                m_settings.winX = wp.rcNormalPosition.left + offX;
                m_settings.winY = wp.rcNormalPosition.top + offY;
                m_settings.winW = wp.rcNormalPosition.right - wp.rcNormalPosition.left;
                m_settings.winH = wp.rcNormalPosition.bottom - wp.rcNormalPosition.top;
            }
            m_settings.tocDockSide = (m_tocPanel.GetDockSide() == DockSide::Right) ? 1 : 0;
            m_settings.tocDockWidth = m_tocPanel.GetWidth();
            m_settings.refDockSide = (m_refPanel.GetDockSide() == DockSide::Left) ? 0 : 1;
            m_settings.refDockWidth = m_refPanel.GetWidth();
            m_settings.memoDockSide = (m_memoPanel.GetDockSide() == DockSide::Left) ? 0 : 1;
            m_settings.memoDockWidth = m_memoPanel.GetWidth();
            m_settings.Save(GetSettingsFilePath());
        };
        if (m_settings.saveSession) {
            SyncCurrentDocFromEditor();
            SaveSessionToFile(GetSessionFilePath(), m_docs, m_activeDoc);
            saveWindowPlacement();
            DestroyWindow(m_hwnd);
            return 0;
        }
        DeleteFileW(GetSessionFilePath().c_str());
        bool anyDirty = false;
        for (size_t i = 0; i < m_docs.size(); ++i) {
            if (m_docs[i].modified && !IsUntitledEmptyDoc((int)i)) { anyDirty = true; break; }
        }
        if (anyDirty) {
            if (CenteredMessageBox(m_hwnd, L"저장하지 않은 문서가 있습니다. 종료하시겠습니까?",
                L"종료 확인", MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES) {
                return 0;
            }
        }
        saveWindowPlacement();
        DestroyWindow(m_hwnd);
        return 0;
    }
    case WM_DESTROY:
        if (m_dockPreviewWnd && IsWindow(m_dockPreviewWnd)) { DestroyWindow(m_dockPreviewWnd); m_dockPreviewWnd = nullptr; }
        if (m_uiFont) DeleteObject(m_uiFont);
        if (m_iconFont) DeleteObject(m_iconFont);
        if (m_lineNumFont) DeleteObject(m_lineNumFont);
        if (m_toolbarBrush) DeleteObject(m_toolbarBrush);
        if (m_panelBrush) DeleteObject(m_panelBrush);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(m_hwnd, msg, wp, lp);
}

LRESULT CALLBACK MainWindow::MainEditorSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    MainWindow* self = reinterpret_cast<MainWindow*>(GetPropW(hwnd, L"OPN_MAIN"));
    if (self && msg == WM_DROPFILES) {
        return SendMessageW(self->m_hwnd, WM_DROPFILES, wp, lp);
    }
    if (self && msg == WM_SETFOCUS) {
        self->m_lastActiveEditor = hwnd;
        self->SyncToolbarFormatFromEditor();
    }
    if (self && msg == WM_RBUTTONUP) {
        HMENU hMenu = CreatePopupMenu();
        AppendMenuW(hMenu, MF_STRING, IDM_EDITOR_CLEAR_FORMAT, L"서식 제거");
        AppendMenuW(hMenu, MF_STRING, IDM_EDITOR_ADD_MEMO, L"메모 추가\tCtrl+M");
        POINT spt = {};
        GetCursorPos(&spt);
        int cmd = TrackPopupMenu(hMenu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD,
            spt.x, spt.y, 0, self->m_hwnd, nullptr);
        DestroyMenu(hMenu);
        if (cmd == IDM_EDITOR_CLEAR_FORMAT) {
            self->ClearFormattingAtSelectionOrBlock();
        } else if (cmd == IDM_EDITOR_ADD_MEMO) {
            self->CmdAddMemo();
        }
        return 0;
    }
    if (self && msg == WM_MOUSEWHEEL && !(GetKeyState(VK_CONTROL) & 0x8000)) {
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        int lines = -(delta / 120) * 3;
        if (lines != 0) {
            SendMessageW(hwnd, EM_LINESCROLL, 0, lines);
            self->SyncMainScrollbar();
            if (self->m_settings.showLineNumbers && self->m_lineNumGutter) {
                InvalidateRect(self->m_lineNumGutter, nullptr, FALSE);
            }
            if (self->m_minimapWnd && IsWindowVisible(self->m_minimapWnd)) {
                InvalidateRect(self->m_minimapWnd, nullptr, FALSE);
            }
        }
        return 0;
    }
    WNDPROC orig = self ? self->m_origMainEditorProc : nullptr;
    LRESULT res = orig ? CallWindowProcW(orig, hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
    if (self) {
        if (msg == WM_PAINT && self->m_settings.memoHighlightText) {
            HDC hdc = GetDC(hwnd);
            self->PaintMemoOverlay(hdc);
            ReleaseDC(hwnd, hdc);
        }
        if (msg == WM_VSCROLL || msg == WM_PAINT || msg == WM_SIZE) {
            if (self->m_settings.showLineNumbers && self->m_lineNumGutter) {
                InvalidateRect(self->m_lineNumGutter, nullptr, FALSE);
            }
            if (msg != WM_PAINT) {
                self->SyncMainScrollbar();
                if (self->m_minimapWnd && IsWindowVisible(self->m_minimapWnd)) {
                    InvalidateRect(self->m_minimapWnd, nullptr, FALSE);
                }
            }
        }
    }
    return res;
}

LRESULT CALLBACK MainWindow::RefEditorSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    MainWindow* self = reinterpret_cast<MainWindow*>(GetPropW(hwnd, L"OPN_MAIN"));
    if (self && msg == WM_SETFOCUS) {
        self->m_lastActiveEditor = hwnd;
        self->SyncToolbarFormatFromEditor();
    }
    if (self && msg == WM_PASTE) {
        if (self->PasteHtmlInRichEdit(hwnd)) return 0;
    }
    if (self && msg == WM_KEYDOWN && wp == 'V' && (GetKeyState(VK_CONTROL) & 0x8000)) {
        if (self->PasteHtmlInRichEdit(hwnd)) return 0;
    }
    if (self && msg == WM_MOUSEWHEEL && !(GetKeyState(VK_CONTROL) & 0x8000)) {
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        int lines = -(delta / 120) * 3;
        if (lines != 0) {
            SendMessageW(hwnd, EM_LINESCROLL, 0, lines);
            if (hwnd == self->m_refEditor) self->SyncRefScrollbar();
        }
        return 0;
    }
    WNDPROC orig = self ? self->m_origRefEditorProc : nullptr;
    if (hwnd != self->m_refEditor) {
        for (const auto& fr : self->m_floatingRefs) {
            if (fr && fr->editor == hwnd) { orig = fr->origEdProc; break; }
        }
    }
    LRESULT res = orig ? CallWindowProcW(orig, hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
    if (self && (msg == WM_VSCROLL || msg == WM_SIZE) && hwnd == self->m_refEditor) {
        self->SyncRefScrollbar();
    }
    return res;
}

LRESULT CALLBACK MainWindow::FloatingRefProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    MainWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = reinterpret_cast<MainWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    FloatingRefWindow* fr = reinterpret_cast<FloatingRefWindow*>(GetPropW(hwnd, L"OPN_FLOAT_REF"));
    if (self && fr) {
        switch (msg) {
        case WM_ERASEBKGND: {
            HDC hdc = (HDC)wp;
            RECT rc = {};
            GetClientRect(hwnd, &rc);
            ThemeColors c = GetThemeColors(self->m_settings.theme);
            HBRUSH bg = CreateSolidBrush(c.bgPanelHeader);
            RECT topRc = { 0, 0, rc.right, 32 };
            FillRect(hdc, &topRc, bg);
            DeleteObject(bg);
            HPEN pen = CreatePen(PS_SOLID, 1, c.border);
            HPEN oldP = (HPEN)SelectObject(hdc, pen);
            MoveToEx(hdc, 0, 31, nullptr);
            LineTo(hdc, rc.right, 31);
            SelectObject(hdc, oldP);
            DeleteObject(pen);
            return 1;
        }
        case WM_SIZE: {
            RECT rc = {};
            GetClientRect(hwnd, &rc);
            int w = rc.right - rc.left;
            int h = rc.bottom - rc.top;
            if (fr->editor) MoveWindow(fr->editor, 0, 32, std::max(0, w - 12), std::max(0, h - 32), TRUE);
            if (fr->scroll.GetHwnd()) MoveWindow(fr->scroll.GetHwnd(), std::max(0, w - 12), 32, 12, std::max(0, h - 32), TRUE);
            return 0;
        }
        case WM_DRAWITEM: {
            auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
            if (dis && dis->CtlType == ODT_BUTTON) {
                DrawFlatButtonBase(dis, self->m_settings.theme, false, false, false);
                return TRUE;
            }
            break;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == IDC_FLOAT_REF_ATTACH) {
                self->ReattachFloatingRef(hwnd);
                return 0;
            }
            if (LOWORD(wp) == IDC_FLOAT_REF_EDITOR && (HIWORD(wp) == EN_CHANGE || HIWORD(wp) == EN_VSCROLL || HIWORD(wp) == EN_UPDATE)) {
                if (HIWORD(wp) == EN_CHANGE) fr->data.modified = true;
                int totalLines = (int)SendMessageW(fr->editor, EM_GETLINECOUNT, 0, 0);
                int firstLine = (int)SendMessageW(fr->editor, EM_GETFIRSTVISIBLELINE, 0, 0);
                RECT rc = {};
                GetClientRect(fr->editor, &rc);
                int pageLines = std::max(1, (int)((rc.bottom - rc.top) / 14));
                fr->scroll.SetScrollInfo(totalLines, pageLines, firstLine);
                return 0;
            }
            break;
        case WM_CLOSE:
            self->ReattachFloatingRef(hwnd);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void MainWindow::SyncMainScrollbar() {
    if (!m_mainEditor || !m_mainScroll.GetHwnd()) return;
    int totalLines = (int)SendMessageW(m_mainEditor, EM_GETLINECOUNT, 0, 0);
    int firstLine = (int)SendMessageW(m_mainEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
    RECT rc = {};
    GetClientRect(m_mainEditor, &rc);
    int h = rc.bottom - rc.top;
    int lineH = std::max(14, (int)(m_settings.defaultFontSize * 1.6));
    int pageLines = std::max(1, h / lineH);
    if (m_mainScroll.SetScrollInfo(totalLines, pageLines, firstLine)) {
        LayoutAll();
    }
    if (m_settings.bookmarkHighlightCurrent && m_tocPanel.IsVisible() && m_tocList) {
        InvalidateRect(m_tocList, nullptr, FALSE);
    }
    if (m_settings.memoSyncScroll && m_memoPanel.IsVisible()) {
        if (firstLine != m_lastSyncedEditorFirstVis) {
            m_lastSyncedEditorFirstVis = firstLine;
            SyncMemoScrollWithEditor();
        }
    }
}

void MainWindow::SyncRefScrollbar() {
    if (!m_refEditor || !m_refScroll.GetHwnd()) return;
    int totalLines = (int)SendMessageW(m_refEditor, EM_GETLINECOUNT, 0, 0);
    int firstLine = (int)SendMessageW(m_refEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
    RECT rc = {};
    GetClientRect(m_refEditor, &rc);
    int h = rc.bottom - rc.top;
    int lineH = std::max(14, (int)(m_settings.defaultFontSize * 1.6));
    int pageLines = std::max(1, h / lineH);
    if (m_refScroll.SetScrollInfo(totalLines, pageLines, firstLine) && m_refContainer) {
        RECT crc = {};
        GetClientRect(m_refContainer, &crc);
        SendMessageW(m_refContainer, WM_SIZE, 0, MAKELPARAM(crc.right - crc.left, crc.bottom - crc.top));
    }
}

void MainWindow::SyncTocScrollbar() {
    if (!m_tocList || !m_tocScroll.GetHwnd()) return;
    ShowScrollBar(m_tocList, SB_VERT, FALSE);
    int count = (int)SendMessageW(m_tocList, LB_GETCOUNT, 0, 0);
    int topIdx = (int)SendMessageW(m_tocList, LB_GETTOPINDEX, 0, 0);
    int totalH = 0, topPx = 0;
    for (int i = 0; i < count; ++i) {
        int ih = (int)SendMessageW(m_tocList, LB_GETITEMHEIGHT, i, 0);
        if (ih <= 0) ih = 24;
        if (i < topIdx) topPx += ih;
        totalH += ih;
    }
    RECT rc = {};
    GetClientRect(m_tocList, &rc);
    int visH = std::max(1, (int)(rc.bottom - rc.top));
    m_tocScroll.SetScrollInfo(totalH, visH, topPx);
}

void MainWindow::SyncMemoScrollbar() {
    if (!m_memoList || !m_memoScroll.GetHwnd()) return;
    ShowScrollBar(m_memoList, SB_VERT, FALSE);
    int count = (int)SendMessageW(m_memoList, LB_GETCOUNT, 0, 0);
    int topIdx = (int)SendMessageW(m_memoList, LB_GETTOPINDEX, 0, 0);
    int totalH = 0, topPx = 0;
    for (int i = 0; i < count; ++i) {
        int ih = (int)SendMessageW(m_memoList, LB_GETITEMHEIGHT, i, 0);
        if (ih <= 0) ih = 24;
        if (i < topIdx) topPx += ih;
        totalH += ih;
    }
    RECT rc = {};
    GetClientRect(m_memoList, &rc);
    int visH = std::max(1, (int)(rc.bottom - rc.top));
    m_memoScroll.SetScrollInfo(totalH, visH, topPx);
}

LRESULT CALLBACK MainWindow::LineGutterProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    MainWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = reinterpret_cast<MainWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) {
        if (msg == WM_ERASEBKGND) return 1;
        if (msg == WM_PAINT) {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            self->PaintLineGutter(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void StripNativeVScroll(HWND hwnd) {
    LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    if (style & WS_VSCROLL) {
        SetWindowLongPtrW(hwnd, GWL_STYLE, style & ~WS_VSCROLL);
    }
}

static LRESULT CallListBoxNoNativeScroll(WNDPROC orig, HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, bool suppressRedraw) {
    bool wasVisible = suppressRedraw && ((GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_VISIBLE) != 0);
    if (wasVisible) SendMessageW(hwnd, WM_SETREDRAW, FALSE, 0);
    LRESULT r = orig ? CallWindowProcW(orig, hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
    ShowScrollBar(hwnd, SB_VERT, FALSE);
    StripNativeVScroll(hwnd);
    if (wasVisible) {
        SendMessageW(hwnd, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(hwnd, nullptr, FALSE);
    }
    return r;
}

LRESULT CALLBACK MainWindow::TocListSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    MainWindow* self = reinterpret_cast<MainWindow*>(GetPropW(hwnd, L"OPN_MAIN"));
    if (msg == WM_NCCALCSIZE) {
        StripNativeVScroll(hwnd);
    } else if (msg == WM_NCPAINT) {
        StripNativeVScroll(hwnd);
        return 0;
    }
    if (self && msg == WM_LBUTTONDOWN) {
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        LRESULT hit = SendMessageW(hwnd, LB_ITEMFROMPOINT, 0, MAKELPARAM(pt.x, pt.y));
        if (HIWORD(hit) != 0) {
            SetFocus(hwnd);
            return 0;
        }
        if (self->m_activeDoc >= 0 && self->m_activeDoc < (int)self->m_docs.size()) {
            int idx = LOWORD(hit);
            auto& tocs = self->m_docs[self->m_activeDoc].tocEntries;
            if (idx >= 0 && idx < (int)tocs.size()) {
                RECT itemRc = {};
                if (SendMessageW(hwnd, LB_GETITEMRECT, idx, (LPARAM)&itemRc) == LB_ERR || !PtInRect(&itemRc, pt)) {
                    SetFocus(hwnd);
                    return 0;
                }
                if (pt.x < 22 && pt.y < itemRc.top + 24) {
                    tocs[idx].expanded = !tocs[idx].expanded;
                    if (tocs[idx].expanded) {
                        int nextLn = (idx + 1 < (int)tocs.size()) ? tocs[idx + 1].lineIndex : INT_MAX;
                        self->UpdateTocPreview(tocs[idx], nextLn);
                    }
                    self->RefreshTocList();
                    return 0;
                }
                if (pt.y < itemRc.top + 24) {
                    SendMessageW(hwnd, LB_SETCURSEL, idx, 0);
                    self->JumpToEditorLine(tocs[idx].lineIndex);
                    return 0;
                }
            }
        }
        SetFocus(hwnd);
        return 0;
    }
    if (self && msg == WM_RBUTTONUP) {
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        LRESULT hit = SendMessageW(hwnd, LB_ITEMFROMPOINT, 0, MAKELPARAM(pt.x, pt.y));
        if (HIWORD(hit) == 0) {
            int idx = LOWORD(hit);
            if (self->m_activeDoc >= 0 && self->m_activeDoc < (int)self->m_docs.size()) {
                auto& tocs = self->m_docs[self->m_activeDoc].tocEntries;
                RECT itemRc = {};
                if (idx >= 0 && idx < (int)tocs.size() &&
                    SendMessageW(hwnd, LB_GETITEMRECT, idx, (LPARAM)&itemRc) != LB_ERR &&
                    PtInRect(&itemRc, pt)) {
                    SendMessageW(hwnd, LB_SETCURSEL, idx, 0);
                    HMENU hMenu = CreatePopupMenu();
                    AppendMenuW(hMenu, MF_STRING, IDM_TOC_DELETE, L"삭제");
                    AppendMenuW(hMenu, MF_STRING, IDM_TOC_SELECT_RANGE, L"영역 선택");
                    POINT spt = pt;
                    ClientToScreen(hwnd, &spt);
                    int cmd = TrackPopupMenu(hMenu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD,
                        spt.x, spt.y, 0, self->m_hwnd, nullptr);
                    DestroyMenu(hMenu);
                    if (cmd == IDM_TOC_SELECT_RANGE) {
                        int startLine = tocs[idx].lineIndex;
                        int startChar = (int)SendMessageW(self->m_mainEditor, EM_LINEINDEX, startLine, 0);
                        int endChar = -1;
                        if (idx + 1 < (int)tocs.size()) {
                            int nextLine = tocs[idx + 1].lineIndex;
                            endChar = (int)SendMessageW(self->m_mainEditor, EM_LINEINDEX, nextLine, 0);
                        } else {
                            endChar = GetWindowTextLengthW(self->m_mainEditor);
                        }
                        if (startChar >= 0) {
                            CHARRANGE cr = { startChar, std::max(startChar, endChar) };
                            SendMessageW(self->m_mainEditor, EM_EXSETSEL, 0, (LPARAM)&cr);
                            int firstVis = (int)SendMessageW(self->m_mainEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
                            SendMessageW(self->m_mainEditor, EM_LINESCROLL, 0, startLine - firstVis);
                            SetFocus(self->m_mainEditor);
                            self->SyncMainScrollbar();
                        }
                    } else if (cmd == IDM_TOC_DELETE) {
                        self->PushSideUndo();
                        tocs.erase(tocs.begin() + idx);
                        self->m_docs[self->m_activeDoc].modified = true;
                        self->RefreshTocList();
                        self->RefreshDocTabBar();
                        self->LayoutAll();
                    }
                }
            }
        }
        return 0;
    }
    if (self && msg == LB_SETTOPINDEX) {
        return CallListBoxNoNativeScroll(self->m_origTocListProc, hwnd, msg, wp, lp, true);
    }
    if (self && msg == WM_MOUSEWHEEL) {
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        int step = (delta > 0) ? -1 : 1;
        int count = (int)SendMessageW(hwnd, LB_GETCOUNT, 0, 0);
        int top = (int)SendMessageW(hwnd, LB_GETTOPINDEX, 0, 0);
        int newTop = std::max(0, std::min(std::max(0, count - 1), top + step));
        SendMessageW(hwnd, LB_SETTOPINDEX, newTop, 0);
        self->SyncTocScrollbar();
        return 0;
    }
    WNDPROC orig = self ? self->m_origTocListProc : nullptr;
    if (self && (msg == WM_VSCROLL || msg == WM_KEYDOWN || msg == WM_LBUTTONDOWN)) {
        LRESULT r = CallListBoxNoNativeScroll(orig, hwnd, msg, wp, lp, false);
        self->SyncTocScrollbar();
        return r;
    }
    return orig ? CallWindowProcW(orig, hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK MainWindow::MemoListSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    MainWindow* self = reinterpret_cast<MainWindow*>(GetPropW(hwnd, L"OPN_MAIN"));
    if (msg == WM_NCCALCSIZE) {
        StripNativeVScroll(hwnd);
    } else if (msg == WM_NCPAINT) {
        StripNativeVScroll(hwnd);
        return 0;
    }
    if (self && msg == WM_CTLCOLOREDIT) {
        HDC hdc = (HDC)wp;
        ThemeColors c = GetThemeColors(self->m_settings.theme);
        SetTextColor(hdc, c.textPrimary);
        SetBkColor(hdc, c.bgControl);
        static HBRUSH s_memoEditBrush = nullptr;
        static COLORREF s_memoEditCol = 0;
        if (!s_memoEditBrush || s_memoEditCol != c.bgControl) {
            if (s_memoEditBrush) DeleteObject(s_memoEditBrush);
            s_memoEditCol = c.bgControl;
            s_memoEditBrush = CreateSolidBrush(c.bgControl);
        }
        return (LRESULT)s_memoEditBrush;
    }
    if (self && msg == WM_LBUTTONDOWN) {
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        LRESULT hit = SendMessageW(hwnd, LB_ITEMFROMPOINT, 0, MAKELPARAM(pt.x, pt.y));
        if (HIWORD(hit) != 0) {
            self->CommitMemoEdit();
            SetFocus(hwnd);
            return 0;
        }
        if (self->m_activeDoc >= 0 && self->m_activeDoc < (int)self->m_docs.size()) {
            int idx = LOWORD(hit);
            auto& memos = self->m_docs[self->m_activeDoc].memos;
            if (idx >= 0 && idx < (int)memos.size()) {
                RECT itemRc = {};
                if (SendMessageW(hwnd, LB_GETITEMRECT, idx, (LPARAM)&itemRc) == LB_ERR || !PtInRect(&itemRc, pt)) {
                    self->CommitMemoEdit();
                    SetFocus(hwnd);
                    return 0;
                }
                if (pt.x < 22 && pt.y < itemRc.top + 24) {
                    self->CommitMemoEdit();
                    memos[idx].expanded = !memos[idx].expanded;
                    self->m_activeMemoEditIdx = memos[idx].expanded ? idx : -1;
                    self->RefreshMemoList();
                    if (memos[idx].expanded && self->m_memoEdit && IsWindowVisible(self->m_memoEdit)) {
                        SetFocus(self->m_memoEdit);
                    }
                    return 0;
                }
                if (memos[idx].expanded && pt.y >= itemRc.top + 24) {
                    self->CommitMemoEdit();
                    self->m_activeMemoEditIdx = idx;
                    self->PositionMemoEdit();
                    if (self->m_memoEdit && IsWindowVisible(self->m_memoEdit)) {
                        SetFocus(self->m_memoEdit);
                    }
                    return 0;
                }
                if (pt.y < itemRc.top + 24) {
                    SendMessageW(hwnd, LB_SETCURSEL, idx, 0);
                    self->JumpToEditorLine(memos[idx].lineIndex);
                    return 0;
                }
            }
        }
        self->CommitMemoEdit();
        SetFocus(hwnd);
        return 0;
    }
    if (self && msg == WM_RBUTTONUP) {
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        LRESULT hit = SendMessageW(hwnd, LB_ITEMFROMPOINT, 0, MAKELPARAM(pt.x, pt.y));
        if (HIWORD(hit) != 0) {
            self->CommitMemoEdit();
            SetFocus(hwnd);
            return 0;
        }
        if (self->m_activeDoc >= 0 && self->m_activeDoc < (int)self->m_docs.size()) {
            int idx = LOWORD(hit);
            auto& memos = self->m_docs[self->m_activeDoc].memos;
            RECT itemRc = {};
            if (idx >= 0 && idx < (int)memos.size() &&
                SendMessageW(hwnd, LB_GETITEMRECT, idx, (LPARAM)&itemRc) != LB_ERR &&
                PtInRect(&itemRc, pt)) {
                SendMessageW(hwnd, LB_SETCURSEL, idx, 0);
                HMENU hMenu = CreatePopupMenu();
                AppendMenuW(hMenu, MF_STRING, IDM_MEMO_DELETE, L"삭제");
                POINT spt = pt;
                ClientToScreen(hwnd, &spt);
                int cmd = TrackPopupMenu(hMenu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD,
                    spt.x, spt.y, 0, self->m_hwnd, nullptr);
                DestroyMenu(hMenu);
                if (cmd == IDM_MEMO_DELETE) {
                    self->PushSideUndo();
                    if (self->m_activeMemoEditIdx == idx) {
                        self->m_activeMemoEditIdx = -1;
                        if (self->m_memoEdit) ShowWindow(self->m_memoEdit, SW_HIDE);
                    } else if (self->m_activeMemoEditIdx > idx) {
                        --self->m_activeMemoEditIdx;
                    }
                    memos.erase(memos.begin() + idx);
                    self->m_docs[self->m_activeDoc].modified = true;
                    self->RefreshMemoList();
                    self->RefreshDocTabBar();
                    self->LayoutAll();
                    self->UpdateMemoHighlights();
                }
            }
        }
        return 0;
    }
    if (self && msg == LB_SETTOPINDEX) {
        return CallListBoxNoNativeScroll(self->m_origMemoListProc, hwnd, msg, wp, lp, true);
    }
    if (self && msg == WM_MOUSEWHEEL) {
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        int step = (delta > 0) ? -1 : 1;
        int count = (int)SendMessageW(hwnd, LB_GETCOUNT, 0, 0);
        int top = (int)SendMessageW(hwnd, LB_GETTOPINDEX, 0, 0);
        int newTop = std::max(0, std::min(std::max(0, count - 1), top + step));
        SendMessageW(hwnd, LB_SETTOPINDEX, newTop, 0);
        self->SyncMemoScrollbar();
        self->PositionMemoEdit();
        return 0;
    }
    WNDPROC orig = self ? self->m_origMemoListProc : nullptr;
    if (self && (msg == WM_VSCROLL || msg == WM_KEYDOWN || msg == WM_LBUTTONDOWN)) {
        LRESULT r = CallListBoxNoNativeScroll(orig, hwnd, msg, wp, lp, false);
        self->SyncMemoScrollbar();
        self->PositionMemoEdit();
        return r;
    }
    return orig ? CallWindowProcW(orig, hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK MainWindow::MemoEditSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    MainWindow* self = reinterpret_cast<MainWindow*>(GetPropW(hwnd, L"OPN_MAIN"));
    if (self && msg == WM_MOUSEWHEEL) {
        if (self->m_memoEditScroll.IsVisible()) {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            int lines = -(delta / 120) * 2;
            if (lines != 0) {
                SendMessageW(hwnd, EM_LINESCROLL, 0, lines);
                self->SyncMemoEditScrollbar();
            }
            return 0;
        }
        return SendMessageW(self->m_memoList, WM_MOUSEWHEEL, wp, lp);
    }
    WNDPROC orig = self ? self->m_origMemoEditProc : nullptr;
    LRESULT r = orig ? CallWindowProcW(orig, hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
    if (self && (msg == WM_VSCROLL || msg == WM_KEYDOWN)) {
        self->SyncMemoEditScrollbar();
    }
    return r;
}

void MainWindow::TogglePanelSearch(int panelKind) {
    DockPanel* panel = (panelKind == 0) ? &m_tocPanel : ((panelKind == 1) ? &m_memoPanel : &m_refPanel);
    HWND ed = (panelKind == 0) ? m_tocSearchEdit : ((panelKind == 1) ? m_memoSearchEdit : m_refSearchEdit);
    if (!ed) return;
    if (panel->IsSearchVisible()) {
        ClosePanelSearch(panelKind);
    } else {
        panel->SetSearchVisible(true);
        LayoutAll();
        SetFocus(ed);
        SendMessageW(ed, EM_SETSEL, 0, -1);
    }
}

void MainWindow::ClosePanelSearch(int panelKind) {
    DockPanel* panel = (panelKind == 0) ? &m_tocPanel : ((panelKind == 1) ? &m_memoPanel : &m_refPanel);
    HWND ed = (panelKind == 0) ? m_tocSearchEdit : ((panelKind == 1) ? m_memoSearchEdit : m_refSearchEdit);
    bool hadFocus = (ed && GetFocus() == ed);
    panel->SetSearchVisible(false);
    if (panelKind == 0) {
        m_tocSearchQuery.clear();
        m_tocSearchIdx = -1;
        if (m_tocList) InvalidateRect(m_tocList, nullptr, FALSE);
        if (hadFocus && m_tocList) SetFocus(m_tocList);
    } else if (panelKind == 1) {
        m_memoSearchQuery.clear();
        m_memoSearchIdx = -1;
        if (m_memoList) InvalidateRect(m_memoList, nullptr, FALSE);
        if (hadFocus && m_memoList) SetFocus(m_memoList);
    } else {
        m_refSearchQuery.clear();
        if (hadFocus && m_refEditor) SetFocus(m_refEditor);
    }
    LayoutAll();
}

void MainWindow::ExecutePanelSearch(int panelKind) {
    HWND ed = (panelKind == 0) ? m_tocSearchEdit : ((panelKind == 1) ? m_memoSearchEdit : m_refSearchEdit);
    if (!ed) return;
    wchar_t buf[256] = {};
    GetWindowTextW(ed, buf, 256);
    std::wstring query(buf);

    if (panelKind == 0) {
        if (query.empty()) {
            m_tocSearchQuery.clear();
            m_tocSearchIdx = -1;
            if (m_tocList) InvalidateRect(m_tocList, nullptr, FALSE);
            return;
        }
        bool isNew = (query != m_tocSearchQuery);
        m_tocSearchQuery = query;
        if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
            const auto& tocs = m_docs[m_activeDoc].tocEntries;
            int n = (int)tocs.size();
            if (n > 0) {
                int startIdx = isNew ? 0 : (m_tocSearchIdx + 1);
                for (int k = 0; k < n; ++k) {
                    int idx = (startIdx + k) % n;
                    bool matched = (FindCaseInsensitive(tocs[idx].title, query) != std::wstring::npos);
                    if (!matched) {
                        for (const auto& pl : tocs[idx].previewLines) {
                            if (FindCaseInsensitive(pl, query) != std::wstring::npos) { matched = true; break; }
                        }
                    }
                    if (matched) {
                        m_tocSearchIdx = idx;
                        SendMessageW(m_tocList, LB_SETCURSEL, idx, 0);
                        SendMessageW(m_tocList, LB_SETTOPINDEX, idx, 0);
                        SyncTocScrollbar();
                        JumpToEditorLine(tocs[idx].lineIndex, false);
                        break;
                    }
                }
            }
        }
        if (m_tocList) InvalidateRect(m_tocList, nullptr, FALSE);
    } else if (panelKind == 1) {
        if (query.empty()) {
            m_memoSearchQuery.clear();
            m_memoSearchIdx = -1;
            if (m_memoList) InvalidateRect(m_memoList, nullptr, FALSE);
            return;
        }
        bool isNew = (query != m_memoSearchQuery);
        m_memoSearchQuery = query;
        if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
            auto& memos = m_docs[m_activeDoc].memos;
            int n = (int)memos.size();
            if (n > 0) {
                int startIdx = isNew ? 0 : (m_memoSearchIdx + 1);
                for (int k = 0; k < n; ++k) {
                    int idx = (startIdx + k) % n;
                    bool wordHit = (FindCaseInsensitive(memos[idx].word, query) != std::wstring::npos);
                    size_t contentPos = FindCaseInsensitive(memos[idx].content, query);
                    if (wordHit || contentPos != std::wstring::npos) {
                        m_memoSearchIdx = idx;
                        if (contentPos != std::wstring::npos) {
                            if (!memos[idx].expanded) memos[idx].expanded = true;
                            m_activeMemoEditIdx = idx;
                            RefreshMemoList();
                            SendMessageW(m_memoList, LB_SETCURSEL, idx, 0);
                            SendMessageW(m_memoList, LB_SETTOPINDEX, idx, 0);
                            SyncMemoScrollbar();
                            PositionMemoEdit();
                            if (m_memoEdit && IsWindowVisible(m_memoEdit)) {
                                SendMessageW(m_memoEdit, EM_SETSEL, (WPARAM)contentPos, (LPARAM)(contentPos + query.size()));
                                SendMessageW(m_memoEdit, EM_SCROLLCARET, 0, 0);
                                SyncMemoEditScrollbar();
                            }
                        } else {
                            SendMessageW(m_memoList, LB_SETCURSEL, idx, 0);
                            SendMessageW(m_memoList, LB_SETTOPINDEX, idx, 0);
                            SyncMemoScrollbar();
                            PositionMemoEdit();
                        }
                        break;
                    }
                }
            }
        }
        if (m_memoList) InvalidateRect(m_memoList, nullptr, FALSE);
    } else if (panelKind == 2) {
        if (query.empty()) {
            m_refSearchQuery.clear();
            return;
        }
        bool isNew = (query != m_refSearchQuery);
        m_refSearchQuery = query;
        if (m_refEditor) {
            CHARRANGE cur = {};
            SendMessageW(m_refEditor, EM_EXGETSEL, 0, (LPARAM)&cur);
            FINDTEXTEXW ft = {};
            ft.chrg.cpMin = isNew ? 0 : cur.cpMax;
            ft.chrg.cpMax = -1;
            ft.lpstrText = query.c_str();
            LRESULT found = SendMessageW(m_refEditor, EM_FINDTEXTEXW, FR_DOWN, (LPARAM)&ft);
            if (found == -1 && ft.chrg.cpMin > 0) {
                ft.chrg.cpMin = 0;
                found = SendMessageW(m_refEditor, EM_FINDTEXTEXW, FR_DOWN, (LPARAM)&ft);
            }
            if (found != -1) {
                SendMessageW(m_refEditor, EM_EXSETSEL, 0, (LPARAM)&ft.chrgText);
                SendMessageW(m_refEditor, EM_SCROLLCARET, 0, 0);
                SyncRefScrollbar();
            }
        }
    }
}

LRESULT CALLBACK MainWindow::PanelSearchEditSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    MainWindow* self = reinterpret_cast<MainWindow*>(GetPropW(hwnd, L"OPN_MAIN"));
    if (self) {
        int kind = (hwnd == self->m_tocSearchEdit) ? 0 : ((hwnd == self->m_memoSearchEdit) ? 1 : 2);
        if (msg == WM_KEYDOWN) {
            if (wp == VK_RETURN) {
                self->ExecutePanelSearch(kind);
                return 0;
            }
            if (wp == VK_ESCAPE) {
                self->ClosePanelSearch(kind);
                return 0;
            }
        }
        if (msg == WM_CHAR && (wp == L'\r' || wp == L'\n' || wp == 27)) {
            return 0;
        }
    }
    WNDPROC orig = self ? self->m_origPanelSearchProc : nullptr;
    return orig ? CallWindowProcW(orig, hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK MainWindow::MinimapProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    MainWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = reinterpret_cast<MainWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) {
        switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            self->PaintMinimap(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_LBUTTONDOWN:
            self->m_minimapDragging = true;
            SetCapture(hwnd);
            self->ScrollEditorFromMinimapY(GET_Y_LPARAM(lp));
            return 0;
        case WM_MOUSEMOVE:
            if (self->m_minimapDragging) {
                self->ScrollEditorFromMinimapY(GET_Y_LPARAM(lp));
            }
            return 0;
        case WM_LBUTTONUP:
            if (self->m_minimapDragging) {
                self->m_minimapDragging = false;
                ReleaseCapture();
            }
            return 0;
        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            int lines = -(delta / 120) * 3;
            if (lines != 0 && self->m_mainEditor) {
                SendMessageW(self->m_mainEditor, EM_LINESCROLL, 0, lines);
                self->SyncMainScrollbar();
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void MainWindow::ScrollEditorFromMinimapY(int y) {
    if (!m_mainEditor || !m_minimapWnd) return;
    RECT rc = {};
    GetClientRect(m_minimapWnd, &rc);
    int h = std::max(1, (int)(rc.bottom - rc.top));
    int totalLines = std::max(1, (int)SendMessageW(m_mainEditor, EM_GETLINECOUNT, 0, 0));

    RECT edRc = {};
    GetClientRect(m_mainEditor, &edRc);
    int lineH = std::max(14, (int)(m_settings.defaultFontSize * 1.6));
    int pageLines = std::max(1, (int)((edRc.bottom - edRc.top) / lineH));

    int linePitch = 2;
    int maxVisLines = std::max(1, h / linePitch);
    int targetLine = 0;
    if (totalLines <= maxVisLines) {
        targetLine = y / linePitch;
    } else {
        targetLine = (int)((double)y / h * totalLines);
    }
    int desiredTop = std::max(0, std::min(std::max(0, totalLines - pageLines), targetLine - pageLines / 2));
    int firstVis = (int)SendMessageW(m_mainEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
    if (desiredTop != firstVis) {
        SendMessageW(m_mainEditor, EM_LINESCROLL, 0, desiredTop - firstVis);
        SyncMainScrollbar();
        if (m_settings.showLineNumbers && m_lineNumGutter) InvalidateRect(m_lineNumGutter, nullptr, FALSE);
        InvalidateRect(m_minimapWnd, nullptr, FALSE);
    }
}

void MainWindow::PaintMinimap(HDC hdc) {
    if (!m_minimapWnd || !m_mainEditor) return;
    RECT rc = {};
    GetClientRect(m_minimapWnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, bmp);

    ThemeColors c = GetThemeColors(m_settings.theme);
    HBRUSH bg = CreateSolidBrush(c.bgEditor);
    FillRect(memDC, &rc, bg);
    DeleteObject(bg);

    HPEN borderPen = CreatePen(PS_SOLID, 1, c.border);
    HPEN oldPen = (HPEN)SelectObject(memDC, borderPen);
    MoveToEx(memDC, 0, 0, nullptr);
    LineTo(memDC, 0, h);
    SelectObject(memDC, oldPen);
    DeleteObject(borderPen);

    int totalLines = std::max(1, (int)SendMessageW(m_mainEditor, EM_GETLINECOUNT, 0, 0));
    int firstVis = (int)SendMessageW(m_mainEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
    RECT edRc = {};
    GetClientRect(m_mainEditor, &edRc);
    int lineH = std::max(14, (int)(m_settings.defaultFontSize * 1.6));
    int pageLines = std::max(1, (int)((edRc.bottom - edRc.top) / lineH));

    // Draw viewport highlight box
    const int pitch = 2;
    double scale = (totalLines * pitch > h) ? ((double)h / (totalLines * pitch)) : 1.0;
    int vpTop = (int)(firstVis * pitch * scale);
    int vpBot = std::max(vpTop + 8, (int)((firstVis + pageLines) * pitch * scale));
    vpBot = std::min(h, vpBot);
    RECT vpRc = { 1, vpTop, w, vpBot };
    HBRUSH vpBr = CreateSolidBrush(c.bgTabHover);
    FillRect(memDC, &vpRc, vpBr);
    DeleteObject(vpBr);

    HBRUSH lineBr = CreateSolidBrush(c.textSecondary);
    HBRUSH markBr = CreateSolidBrush(c.accent);
    int step = std::max(1, (int)std::ceil(1.0 / scale));
    for (int ln = 0; ln < totalLines; ln += step) {
        int y = (int)(ln * pitch * scale);
        if (y >= h) break;
        int len = (int)SendMessageW(m_mainEditor, EM_LINELENGTH,
            SendMessageW(m_mainEditor, EM_LINEINDEX, ln, 0), 0);
        if (len <= 0) continue;
        bool isBookmark = false;
        if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
            for (const auto& t : m_docs[m_activeDoc].tocEntries) {
                if (t.lineIndex == ln) { isBookmark = true; break; }
            }
        }
        int barW = std::max(4, std::min(w - 10, len * 2));
        RECT lr = { 5, y, 5 + barW, std::min(h, y + 1) };
        FillRect(memDC, &lr, isBookmark ? markBr : lineBr);
    }
    DeleteObject(lineBr);
    DeleteObject(markBr);

    BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDC);
}

bool MainWindow::ComputeDockDrop(POINT screenPt, DockPanel* self, DockSide& outSide, int& outOrderIdx, RECT& outPreviewRect) const {
    outSide = DockSide::Floating;
    outOrderIdx = 0;
    SetRectEmpty(&outPreviewRect);

    RECT wr = {};
    GetWindowRect(m_hwnd, &wr);
    if (!PtInRect(&wr, screenPt)) return false;

    POINT tl = { 0, kToolbarHeight + kTabBarHeight };
    ClientToScreen(m_hwnd, &tl);
    RECT cr = {};
    GetClientRect(m_hwnd, &cr);
    POINT br = { cr.right, cr.bottom };
    ClientToScreen(m_hwnd, &br);

    int selfW = self->GetWidth();
    int totalLeftW = 0;
    int totalRightW = 0;
    for (DockPanel* p : m_dockOrder) {
        if (!p || p == self || !p->IsVisible()) continue;
        if (p->GetDockSide() == DockSide::Left) totalLeftW += p->GetWidth();
        else if (p->GetDockSide() == DockSide::Right) totalRightW += p->GetWidth();
    }

    const int edgeZone = 140;
    if (screenPt.x - wr.left < totalLeftW + edgeZone) {
        outSide = DockSide::Left;
        int curX = tl.x;
        outOrderIdx = 0;
        for (size_t i = 0; i < m_dockOrder.size(); ++i) {
            DockPanel* p = m_dockOrder[i];
            if (!p || p == self || !p->IsVisible() || p->GetDockSide() != DockSide::Left) continue;
            RECT prc = {};
            GetWindowRect(p->GetHwnd(), &prc);
            int mid = (prc.left + prc.right) / 2;
            if (screenPt.x < mid) break;
            curX += p->GetWidth();
            outOrderIdx = (int)i + 1;
        }
        outPreviewRect = { curX, tl.y, curX + selfW, br.y };
        return true;
    }

    if (wr.right - screenPt.x < totalRightW + edgeZone) {
        outSide = DockSide::Right;
        int curRight = br.x;
        outOrderIdx = (int)m_dockOrder.size();
        for (int i = (int)m_dockOrder.size() - 1; i >= 0; --i) {
            DockPanel* p = m_dockOrder[i];
            if (!p || p == self || !p->IsVisible() || p->GetDockSide() != DockSide::Right) continue;
            RECT prc = {};
            GetWindowRect(p->GetHwnd(), &prc);
            int mid = (prc.left + prc.right) / 2;
            if (screenPt.x >= mid) break;
            curRight -= p->GetWidth();
            outOrderIdx = i;
        }
        outPreviewRect = { curRight - selfW, tl.y, curRight, br.y };
        return true;
    }

    return false;
}

void MainWindow::ShowDockPreview(const RECT& screenRect) {
    if (!m_dockPreviewWnd) return;
    ThemeColors c = GetThemeColors(m_settings.theme);
    HBRUSH br = CreateSolidBrush(c.accent);
    HBRUSH oldBr = reinterpret_cast<HBRUSH>(
        SetClassLongPtrW(m_dockPreviewWnd, GCLP_HBRBACKGROUND, reinterpret_cast<LONG_PTR>(br)));
    if (oldBr) DeleteObject(oldBr);
    SetWindowPos(m_dockPreviewWnd, HWND_TOPMOST,
        screenRect.left, screenRect.top,
        screenRect.right - screenRect.left, screenRect.bottom - screenRect.top,
        SWP_SHOWWINDOW | SWP_NOACTIVATE);
    InvalidateRect(m_dockPreviewWnd, nullptr, TRUE);
}

void MainWindow::HideDockPreview() {
    if (m_dockPreviewWnd) {
        ShowWindow(m_dockPreviewWnd, SW_HIDE);
    }
}

int MainWindow::ComputeGutterIconWidth() const {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return 0;
    const auto& doc = m_docs[m_activeDoc];
    if (doc.tocEntries.empty() && doc.memos.empty()) return 0;
    for (const auto& t : doc.tocEntries) {
        for (const auto& m : doc.memos) {
            if (t.lineIndex == m.lineIndex) return 22;
        }
    }
    return 12;
}

int MainWindow::ComputeLineGutterWidth() const {
    int totalLines = m_mainEditor ? (int)SendMessageW(m_mainEditor, EM_GETLINECOUNT, 0, 0) : 1;
    int digits = std::max<int>(3, (int)std::to_wstring(std::max(1, totalLines)).size());
    std::wstring sample(digits, L'8');
    HDC hdc = GetDC(m_hwnd);
    HFONT oldF = (HFONT)SelectObject(hdc, m_lineNumFont ? m_lineNumFont : m_uiFont);
    SIZE sz = {};
    GetTextExtentPoint32W(hdc, sample.c_str(), (int)sample.size(), &sz);
    SelectObject(hdc, oldF);
    ReleaseDC(m_hwnd, hdc);
    // 2px left padding + optional icon area + digits + 5px right padding + 1px right border
    return 2 + ComputeGutterIconWidth() + sz.cx + 6;
}

void MainWindow::PaintLineGutter(HDC hdc) {
    RECT rc = {};
    GetClientRect(m_lineNumGutter, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0 || !m_mainEditor) return;

    int totalLines = (int)SendMessageW(m_mainEditor, EM_GETLINECOUNT, 0, 0);
    int digits = std::max<int>(3, (int)std::to_wstring(std::max(1, totalLines)).size());
    if (digits != m_lastGutterDigits) {
        m_lastGutterDigits = digits;
        LayoutAll();
        InvalidateRect(m_lineNumGutter, nullptr, FALSE);
        return;
    }

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, bmp);

    ThemeColors c = GetThemeColors(m_settings.theme);
    HBRUSH bg = CreateSolidBrush(c.bgPanel);
    FillRect(memDC, &rc, bg);
    DeleteObject(bg);

    HPEN borderPen = CreatePen(PS_SOLID, 1, c.border);
    HPEN oldPen = (HPEN)SelectObject(memDC, borderPen);
    MoveToEx(memDC, w - 1, 0, nullptr);
    LineTo(memDC, w - 1, h);
    SelectObject(memDC, oldPen);
    DeleteObject(borderPen);

    HFONT oldFont = (HFONT)SelectObject(memDC, m_lineNumFont ? m_lineNumFont : m_uiFont);
    TEXTMETRICW tm = {};
    GetTextMetricsW(memDC, &tm);
    int digitH = std::max<int>(1, tm.tmAscent - tm.tmInternalLeading);
    SetBkMode(memDC, TRANSPARENT);
    COLORREF lineNumCol = (ResolveTheme(m_settings.theme) == AppTheme::Dark)
        ? RGB(115, 115, 120)
        : RGB(165, 165, 165);
    SetTextColor(memDC, lineNumCol);

    int firstLine = (int)SendMessageW(m_mainEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
    int prevY = -1000;
    int defaultLineH = std::max(16, (int)std::lround(m_settings.defaultFontSize * 96.0 / 72.0 * 1.25));

    for (int line = firstLine; line < totalLines; ++line) {
        int cp = (int)SendMessageW(m_mainEditor, EM_LINEINDEX, line, 0);
        if (cp < 0) break;
        POINTL pt = {};
        SendMessageW(m_mainEditor, EM_POSFROMCHAR, (WPARAM)&pt, cp);
        if (pt.y >= h) break;
        if (pt.y == prevY) continue;
        prevY = pt.y;

        int lineH = defaultLineH;
        if (line + 1 < totalLines) {
            int cpNext = (int)SendMessageW(m_mainEditor, EM_LINEINDEX, line + 1, 0);
            if (cpNext >= 0) {
                POINTL ptNext = {};
                SendMessageW(m_mainEditor, EM_POSFROMCHAR, (WPARAM)&ptNext, cpNext);
                if (ptNext.y > pt.y) lineH = ptNext.y - pt.y;
            }
        }

        if (pt.y + lineH >= 0) {
            bool hasBm = false, hasMemo = false;
            if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
                for (const auto& t : m_docs[m_activeDoc].tocEntries) {
                    if (t.lineIndex == line) { hasBm = true; break; }
                }
                for (const auto& m : m_docs[m_activeDoc].memos) {
                    if (m.lineIndex == line) { hasMemo = true; break; }
                }
            }
            int iconX = 3;
            int iconCy = pt.y + lineH / 2;
            if (hasBm) {
                HPEN bmPen = CreatePen(PS_SOLID, 1, c.accent);
                HBRUSH bmBr = CreateSolidBrush(c.accent);
                HPEN oldP = (HPEN)SelectObject(memDC, bmPen);
                HBRUSH oldB = (HBRUSH)SelectObject(memDC, bmBr);
                POINT bpts[] = {
                    { iconX, iconCy - 4 }, { iconX + 7, iconCy - 4 },
                    { iconX + 7, iconCy + 5 }, { iconX + 3, iconCy + 2 },
                    { iconX, iconCy + 5 }
                };
                Polygon(memDC, bpts, 5);
                SelectObject(memDC, oldB);
                SelectObject(memDC, oldP);
                DeleteObject(bmBr);
                DeleteObject(bmPen);
                iconX += 10;
            }
            if (hasMemo) {
                COLORREF memoCol = RGB(234, 179, 8);
                HPEN mPen = CreatePen(PS_SOLID, 1, memoCol);
                HBRUSH mBr = CreateSolidBrush(memoCol);
                HPEN oldP = (HPEN)SelectObject(memDC, mPen);
                HBRUSH oldB = (HBRUSH)SelectObject(memDC, mBr);
                int l = iconX, r = iconX + 8, t = iconCy - 4, b = iconCy + 4;
                POINT bodyPts[] = {
                    { l, t }, { r, t }, { r, b - 3 },
                    { r - 3, b - 3 }, { r - 3, b }, { l, b }
                };
                Polygon(memDC, bodyPts, 6);
                MoveToEx(memDC, r - 3, b, nullptr);
                LineTo(memDC, r, b - 3);
                SelectObject(memDC, oldB);
                SelectObject(memDC, oldP);
                DeleteObject(mBr);
                DeleteObject(mPen);
            }

            std::wstring num = std::to_wstring(line + 1);
            int textY = pt.y + (lineH - digitH) / 2 - tm.tmInternalLeading;
            RECT nr = { 2, textY, w - 6, textY + tm.tmHeight };
            DrawTextW(memDC, num.c_str(), -1, &nr, DT_RIGHT | DT_TOP | DT_SINGLELINE);
        }
    }

    SelectObject(memDC, oldFont);
    BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDC);
}

void MainWindow::DrawToolbarIcon(const DRAWITEMSTRUCT* dis) {
    ThemeColors c = GetThemeColors(m_settings.theme);
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    int cx = (rc.left + rc.right) / 2;
    int cy = (rc.top + rc.bottom) / 2;

    HPEN pen = CreatePen(PS_SOLID, 1, c.textPrimary);
    HPEN oldPen = (HPEN)SelectObject(hdc, pen);
    HBRUSH oldBrush = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
    SetBkMode(hdc, TRANSPARENT);

    switch (dis->CtlID) {
    case IDC_TB_FILE: {
        for (int dy = -4; dy <= 4; dy += 4) {
            MoveToEx(hdc, cx - 6, cy + dy, nullptr);
            LineTo(hdc, cx + 7, cy + dy);
        }
        break;
    }
    case IDC_TB_NEW: {
        // Flat document with folded corner
        POINT pts[] = {
            { cx - 5, cy - 7 }, { cx + 2, cy - 7 }, { cx + 6, cy - 3 },
            { cx + 6, cy + 7 }, { cx - 5, cy + 7 }, { cx - 5, cy - 7 }
        };
        Polyline(hdc, pts, 6);
        MoveToEx(hdc, cx + 2, cy - 7, nullptr);
        LineTo(hdc, cx + 2, cy - 3);
        LineTo(hdc, cx + 6, cy - 3);
        break;
    }
    case IDC_TB_OPEN: {
        // Flat folder
        POINT pts[] = {
            { cx - 7, cy - 5 }, { cx - 2, cy - 5 }, { cx, cy - 3 },
            { cx + 7, cy - 3 }, { cx + 7, cy + 6 }, { cx - 7, cy + 6 }, { cx - 7, cy - 5 }
        };
        Polyline(hdc, pts, 7);
        break;
    }
    case IDC_TB_SAVE: {
        // Flat floppy disk
        Rectangle(hdc, cx - 6, cy - 6, cx + 7, cy + 7);
        Rectangle(hdc, cx - 3, cy - 6, cx + 4, cy - 1);
        Rectangle(hdc, cx - 3, cy + 2, cx + 4, cy + 7);
        break;
    }
    case IDC_TB_FIND: {
        // Flat magnifying glass
        Ellipse(hdc, cx - 6, cy - 6, cx + 3, cy + 3);
        MoveToEx(hdc, cx + 2, cy + 2, nullptr);
        LineTo(hdc, cx + 7, cy + 7);
        break;
    }
    case IDC_TB_TOC: {
        // Flat bookmark ribbon icon
        POINT pts[] = {
            { cx - 5, cy - 7 }, { cx + 5, cy - 7 }, { cx + 5, cy + 7 },
            { cx, cy + 2 }, { cx - 5, cy + 7 }, { cx - 5, cy - 7 }
        };
        Polyline(hdc, pts, 6);
        break;
    }
    case IDC_TB_REF: {
        // Flat side panel / reference note icon
        Rectangle(hdc, cx - 6, cy - 6, cx + 7, cy + 7);
        MoveToEx(hdc, cx + 1, cy - 6, nullptr);
        LineTo(hdc, cx + 1, cy + 7);
        break;
    }
    case IDC_TB_MEMO: {
        // Flat sticky note / memo icon
        POINT pts[] = {
            { cx - 6, cy - 6 }, { cx + 6, cy - 6 }, { cx + 6, cy + 2 },
            { cx + 2, cy + 6 }, { cx - 6, cy + 6 }, { cx - 6, cy - 6 }
        };
        Polyline(hdc, pts, 6);
        MoveToEx(hdc, cx + 2, cy + 6, nullptr);
        LineTo(hdc, cx + 2, cy + 2);
        LineTo(hdc, cx + 6, cy + 2);
        MoveToEx(hdc, cx - 3, cy - 2, nullptr);
        LineTo(hdc, cx + 3, cy - 2);
        MoveToEx(hdc, cx - 3, cy + 1, nullptr);
        LineTo(hdc, cx + 2, cy + 1);
        break;
    }
    case IDC_TB_MINIMAP: {
        // Flat minimap icon
        Rectangle(hdc, cx - 6, cy - 6, cx + 7, cy + 7);
        MoveToEx(hdc, cx + 2, cy - 6, nullptr);
        LineTo(hdc, cx + 2, cy + 7);
        for (int dy = -3; dy <= 3; dy += 2) {
            MoveToEx(hdc, cx + 3, cy + dy, nullptr);
            LineTo(hdc, cx + 6, cy + dy);
        }
        break;
    }
    case IDC_TB_SETTINGS: {
        // Flat gear (톱니바퀴) icon
        Ellipse(hdc, cx - 5, cy - 5, cx + 6, cy + 6);
        Ellipse(hdc, cx - 2, cy - 2, cx + 3, cy + 3);
        const double pi = 3.14159265358979;
        for (int i = 0; i < 8; ++i) {
            double ang = i * (pi / 4.0);
            int x1 = cx + (int)std::lround(std::cos(ang) * 5.0);
            int y1 = cy + (int)std::lround(std::sin(ang) * 5.0);
            int x2 = cx + (int)std::lround(std::cos(ang) * 7.5);
            int y2 = cy + (int)std::lround(std::sin(ang) * 7.5);
            MoveToEx(hdc, x1, y1, nullptr);
            LineTo(hdc, x2, y2);
        }
        break;
    }
    case IDC_TB_BOLD: {
        HFONT f = CreateFontW(-14, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_SWISS, L"맑은 고딕");
        HFONT oldF = (HFONT)SelectObject(hdc, f);
        SetTextColor(hdc, c.textPrimary);
        RECT tr = rc;
        DrawTextW(hdc, L"B", -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(hdc, oldF);
        DeleteObject(f);
        break;
    }
    case IDC_TB_ITALIC: {
        HFONT f = CreateFontW(-14, 0, 0, 0, FW_NORMAL, TRUE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_SWISS, L"맑은 고딕");
        HFONT oldF = (HFONT)SelectObject(hdc, f);
        SetTextColor(hdc, c.textPrimary);
        RECT tr = rc;
        DrawTextW(hdc, L"I", -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(hdc, oldF);
        DeleteObject(f);
        break;
    }
    case IDC_TB_TEXTCOLOR: {
        HFONT oldF = (HFONT)SelectObject(hdc, m_uiFont);
        SetTextColor(hdc, c.textPrimary);
        RECT tr = { rc.left, rc.top + 1, rc.right, rc.bottom - 5 };
        DrawTextW(hdc, L"A", -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(hdc, oldF);
        HBRUSH bar = CreateSolidBrush(c.accent);
        RECT br = { cx - 7, cy + 6, cx + 7, cy + 9 };
        FillRect(hdc, &br, bar);
        DeleteObject(bar);
        break;
    }
    case IDC_TB_BACKCOLOR: {
        // Flat highlighter pen tip + color bar
        POINT pts[] = {
            { cx - 2, cy + 3 }, { cx - 4, cy + 1 }, { cx + 2, cy - 6 },
            { cx + 5, cy - 3 }, { cx - 2, cy + 3 }
        };
        Polyline(hdc, pts, 5);
        HBRUSH bar = CreateSolidBrush(RGB(235, 190, 40));
        RECT br = { cx - 7, cy + 6, cx + 7, cy + 9 };
        FillRect(hdc, &br, bar);
        DeleteObject(bar);
        break;
    }
    default:
        break;
    }

    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);
    DeleteObject(pen);
}
