#include "MainWindowInternal.h"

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
    setRegStr(L"Software\\Classes\\OnePeekNote.Document", Tr(L"OnePeek Note 문서"), changed);
    setRegStr(L"Software\\Classes\\OnePeekNote.Document\\DefaultIcon",
        std::wstring(L"\"") + exePath + L"\",-" + std::to_wstring(IDI_FILE_ICON), changed);
    setRegStr(L"Software\\Classes\\OnePeekNote.Document\\shell\\open\\command",
        std::wstring(L"\"") + exePath + L"\" \"%1\"", changed);

    if (changed) {
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    }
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
    RECT btnRc = { itemRc.left + Sc(4), itemRc.top + Sc(5), itemRc.left + Sc(18), itemRc.top + Sc(19) };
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

bool MainWindow::Create(HINSTANCE hInst, int nCmdShow) {
    OnDpiInit();
    m_hInst = hInst;
    m_settings.Load(GetSettingsFilePath());
    UiSetLanguage(m_settings.language);       // 이후 모든 Tr() 이 선택한 언어를 따른다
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
    m_uiFont = CreateFontW(-Sc(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, sysFont.c_str());
    m_iconFont = CreateFontW(-Sc(15), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, L"Segoe UI Symbol");
    {
        HDC hdcScreen = GetDC(nullptr);
        int dpiY = GetDeviceCaps(hdcScreen, LOGPIXELSY);
        ReleaseDC(nullptr, hdcScreen);
        m_lineNumFont = CreateFontW(-MulDiv(6, UiDpi(), 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_SWISS, L"맑은 고딕");
    }

    int initX = CW_USEDEFAULT, initY = CW_USEDEFAULT, initW = 1024, initH = 768;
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
                initW = (std::max)(500, (std::min)(monW, m_settings.winW));
                initH = (std::max)(400, (std::min)(monH, m_settings.winH));
                if (m_settings.winMonitorName == curMi.szDevice) {
                    initX = (std::max)((int)work.left, (std::min)((int)work.right - initW, m_settings.winX));
                    initY = (std::max)((int)work.top, (std::min)((int)work.bottom - initH, m_settings.winY));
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
        if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
            m_tocPanel.SetVisible(m_docs[m_activeDoc].showToc);
            m_refPanel.SetVisible(m_docs[m_activeDoc].showRef);
            m_memoPanel.SetVisible(m_docs[m_activeDoc].showMemo);
        }
        LoadActiveDocToEditor();
        RefreshDocTabBar();
        UpdateWindowTitle();
    } else {
        CmdNewFile();
    }
    ApplyTheme();
    LayoutAll();
    if (m_mainEditor && m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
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

    SetTimer(m_hwnd, kTimerAutoSave, 30000, nullptr);
    ShowWindow(m_hwnd, initShowCmd);
    UpdateWindow(m_hwnd);
    return true;
}

// 메시지 박스 구현은 재사용 가능한 UI 계층(ui/UiMessageBox)으로 이동했다.
int MainWindow::ShowFlatMessageBox(HWND hParent, const wchar_t* text, const wchar_t* caption, UINT type) {
    return UiMessageBox(hParent, text, caption, type, m_settings.theme);
}

// 패널 표시/숨김은 "보기 상태"이므로 문서를 수정됨으로 표시하지 않고, 모든 탭에 동일하게 적용한다.
void MainWindow::CmdToggleToc() {
    bool next = !m_tocPanel.IsVisible();
    m_tocPanel.SetVisible(next);
    for (auto& d : m_docs) d.showToc = next;
    LayoutAll();
}

void MainWindow::CmdToggleRef() {
    bool next = !m_refPanel.IsVisible();
    m_refPanel.SetVisible(next);
    for (auto& d : m_docs) d.showRef = next;
    LayoutAll();
}

void MainWindow::CmdToggleMemo() {
    bool next = !m_memoPanel.IsVisible();
    m_memoPanel.SetVisible(next);
    for (auto& d : m_docs) d.showMemo = next;
    if (!next && m_memoEdit) ShowWindow(m_memoEdit, SW_HIDE);
    LayoutAll();
}

void MainWindow::CmdToggleMinimap() {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    bool next = !m_docs[m_activeDoc].showMinimap;
    for (auto& d : m_docs) d.showMinimap = next;
    LayoutAll();
}

void MainWindow::ApplyLanguage() {
    UiSetLanguage(m_settings.language);

    // 툴바 툴팁
    for (const auto& t : m_tips) {
        TOOLINFOW ti = {};
        ti.cbSize = sizeof(ti);
        ti.uFlags = TTF_IDISHWND;
        ti.hwnd = m_hwnd;
        ti.uId = reinterpret_cast<UINT_PTR>(t.first);
        ti.lpszText = const_cast<LPWSTR>(Tr(t.second));
        SendMessageW(m_tooltip, TTM_UPDATETIPTEXTW, 0, reinterpret_cast<LPARAM>(&ti));
    }

    // 패널 제목 / 검색창 안내 문구 / 찾기 창
    m_tocPanel.SetTitle(Tr(L"책갈피"));
    m_refPanel.SetTitle(Tr(L"참고"));
    m_memoPanel.SetTitle(Tr(L"메모"));
    const wchar_t* cue = Tr(L"검색어 입력 후 Enter");
    for (HWND e : { m_tocSearchEdit, m_refSearchEdit, m_memoSearchEdit }) {
        if (e) SendMessageW(e, EM_SETCUEBANNER, FALSE, reinterpret_cast<LPARAM>(cue));
    }
    m_findDlg.RefreshTexts();

    RegisterOnePeekFileAssociation();     // 탐색기에 표시되는 파일 형식 설명도 현재 언어로
    UpdateWindowTitle();
    RefreshTocList();
    RefreshMemoList();
    RedrawWindow(m_hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

void MainWindow::CmdOpenSettings() {
    SettingsDialog dlg;
    const UiLang oldLang = m_settings.language;
    if (dlg.ShowModal(m_hwnd, m_hInst, m_settings)) {
        m_settings.Save(GetSettingsFilePath());
        if (m_settings.language != oldLang) ApplyLanguage();
        ApplyTheme();
        LayoutAll();
        RefreshTocList();
        RefreshMemoList();
        UpdateMemoHighlights();
    }
}

void MainWindow::ShowFileMenu() {
    HMENU hMenu = CreatePopupMenu();
    AppendMenuW(hMenu, MF_STRING, IDM_FILE_NEW, Tr(L"새 파일"));

    HMENU hRecent = CreatePopupMenu();
    if (m_settings.recentFiles.empty()) {
        AppendMenuW(hRecent, MF_STRING | MF_GRAYED, 0, Tr(L"(최근 파일 없음)"));
    } else {
        for (size_t i = 0; i < m_settings.recentFiles.size() && i < 10; ++i) {
            std::wstring label = std::to_wstring(i + 1) + L". " + m_settings.recentFiles[i];
            AppendMenuW(hRecent, MF_STRING, IDM_RECENT_BASE + i, label.c_str());
        }
    }
    AppendMenuW(hMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hRecent), Tr(L"최근 파일"));
    AppendMenuW(hMenu, MF_STRING, IDM_FILE_OPEN, Tr(L"열기"));
    AppendMenuW(hMenu, MF_STRING, IDM_FILE_REOPEN, Tr(L"다시 열기"));
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING, IDM_FILE_SAVE, Tr(L"저장"));
    AppendMenuW(hMenu, MF_STRING, IDM_FILE_SAVEAS, Tr(L"새 파일로 저장"));
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING, IDM_FILE_CLOSE, Tr(L"현재 탭 닫기\tCtrl+W"));
    AppendMenuW(hMenu, MF_STRING, IDM_FILE_CLOSEALL, Tr(L"모두 닫기"));
    AppendMenuW(hMenu, MF_STRING, IDM_FILE_EXIT, Tr(L"종료"));

    RECT rc = {};
    GetWindowRect(m_tbFile, &rc);
    TrackPopupMenu(hMenu, TPM_LEFTALIGN | TPM_TOPALIGN, rc.left, rc.bottom, 0, m_hwnd, nullptr);
    DestroyMenu(hMenu);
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
                if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
                    MarkDocDirtyRange(m_docs[m_activeDoc], 0, LONG_MAX);
                }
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

LRESULT MainWindow::HandleMessage(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_GETMINMAXINFO: {
        auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
        mmi->ptMinTrackSize.x = 500;
        mmi->ptMinTrackSize.y = 400;
        return 0;
    }
    case WM_SIZE:
        LayoutAll();
        return 0;
    case WM_TIMER:
        if (wp == kTimerAnchor) { SyncAnchors(true); return 0; }
        if (wp == kTimerAutoSave) { DoAutoSave(); return 0; }
        break;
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
            int h = Sc(24);
            if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
                const auto& tocs = m_docs[m_activeDoc].tocEntries;
                if (mis->itemID < tocs.size() && tocs[mis->itemID].expanded) {
                    h += (int)tocs[mis->itemID].previewLines.size() * Sc(18) + Sc(4);
                }
            }
            mis->itemHeight = h;
            return TRUE;
        }
        if (mis && mis->CtlID == IDC_MEMO_LIST) {
            int h = Sc(24);
            if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
                const auto& memos = m_docs[m_activeDoc].memos;
                if (mis->itemID < memos.size() && memos[mis->itemID].expanded) {
                    h += Sc(68);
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
            long memoParaNum = (entry.paraNum > 0) ? entry.paraNum : ParagraphNumberAtCp(entry.cp);
            std::wstring memoTitle = m_settings.memoShowLineNum
                ? (L"[" + std::to_wstring(memoParaNum) + L"] " + entry.word)
                : entry.word;
            RECT titleRc = { dis->rcItem.left + Sc(22), dis->rcItem.top, dis->rcItem.right - Sc(4), dis->rcItem.top + Sc(24) };
            COLORREF hlBg = (ResolveTheme(m_settings.theme) == AppTheme::Dark) ? RGB(140, 100, 15) : RGB(255, 224, 102);
            DrawHighlightedSingleLine(dis->hDC, memoTitle, m_memoSearchQuery, titleRc, hlBg);

            if (entry.expanded && (int)dis->itemID != m_activeMemoEditIdx) {
                int sbW = m_memoScroll.IsVisible() ? Sc(12) : 0;
                RECT boxRc = { dis->rcItem.left + Sc(22), dis->rcItem.top + Sc(25), dis->rcItem.right - sbW - Sc(4), dis->rcItem.bottom - Sc(4) };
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
                RECT tr = { boxRc.left + Sc(5), boxRc.top + Sc(3), boxRc.right - Sc(5), boxRc.bottom - Sc(3) };
                DrawTextW(dis->hDC, entry.content.empty() ? L"" : entry.content.c_str(),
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
            if (m_settings.bookmarkHighlightCurrent && m_mainEditor) {
                long refCp = -1;
                if (m_tocHighlightByCaret) {
                    CHARRANGE cr = {};
                    SendMessageW(m_mainEditor, EM_EXGETSEL, 0, (LPARAM)&cr);
                    refCp = cr.cpMin;
                }
                if (refCp < 0 && firstVis >= 0) {
                    refCp = (long)SendMessageW(m_mainEditor, EM_LINEINDEX, firstVis, 0);
                }
                if (refCp >= 0) {
                    for (size_t i = 0; i < tocs.size(); ++i) {
                        if (tocs[i].cp <= refCp) activeBmIdx = (int)i;
                        else break;
                    }
                }
            }
            bool isCurrentPos = m_settings.bookmarkHighlightCurrent && ((int)dis->itemID == activeBmIdx);
            bool selected = (dis->itemState & ODS_SELECTED) != 0;
            COLORREF rowBg = isCurrentPos ? c.bgTabActive2 : (selected ? c.bgTabHover : c.bgPanel);
            HBRUSH bg = CreateSolidBrush(rowBg);
            FillRect(dis->hDC, &dis->rcItem, bg);
            DeleteObject(bg);
            if (isCurrentPos) {
                HBRUSH acc = CreateSolidBrush(c.accent);
                RECT accR = { dis->rcItem.left+Sc(1), dis->rcItem.top + Sc(2), dis->rcItem.left + Sc(5), dis->rcItem.top + Sc(22)};
                FillRect(dis->hDC, &accR, acc);
                DeleteObject(acc);
            }

            // Expand/collapse button on the leftmost side
            DrawExpandTriangleButton(dis->hDC, dis->rcItem, entry.expanded, c.textSecondary);

            HFONT oldF = (HFONT)SelectObject(dis->hDC, m_uiFont);
            SetBkMode(dis->hDC, TRANSPARENT);
            SetTextColor(dis->hDC, c.textPrimary);
            long tocParaNum = (entry.paraNum > 0) ? entry.paraNum : ParagraphNumberAtCp(entry.cp);
            std::wstring label = m_settings.bookmarkShowLineNum
                ? (L"[" + std::to_wstring(tocParaNum) + L"] " + entry.title)
                : entry.title;
            RECT titleRc = { dis->rcItem.left + Sc(22), dis->rcItem.top, dis->rcItem.right - Sc(4), dis->rcItem.top + Sc(24) };
            COLORREF hlBg = (ResolveTheme(m_settings.theme) == AppTheme::Dark) ? RGB(140, 100, 15) : RGB(255, 224, 102);
            DrawHighlightedSingleLine(dis->hDC, label, m_tocSearchQuery, titleRc, hlBg);

            if (entry.expanded) {
                SetTextColor(dis->hDC, c.textSecondary);
                int py = dis->rcItem.top + Sc(24);
                for (const auto& pl : entry.previewLines) {
                    RECT pr = { dis->rcItem.left + Sc(22), py, dis->rcItem.right - Sc(6), py + Sc(18) };
                    DrawHighlightedSingleLine(dis->hDC, pl.empty() ? L" " : pl, m_tocSearchQuery, pr, hlBg);
                    py += Sc(18);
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
            UINT n = DragQueryFileW(hDrop, i, nullptr, 0);
            if (n > 0) {
                std::wstring path(n + 1, L'\0');
                DragQueryFileW(hDrop, i, &path[0], n + 1);
                path.resize(n);
                OpenFilePath(path);
            }
        }
        DragFinish(hDrop);
        return 0;
    }
    case WM_SETTINGCHANGE:
        InvalidateThemeCache();                  // 시스템 다크/라이트 캐시 무효화 (다음 조회 때 1회만 레지스트리를 읽음)
        if (m_settings.theme == AppTheme::System) {
            ApplyTheme();
        }
        return 0;
    case WM_NOTIFY: {
        auto* nm = reinterpret_cast<NMHDR*>(lp);
        if (nm && nm->idFrom == IDC_MAIN_EDITOR && nm->code == EN_SELCHANGE) {
            if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size() && m_mainEditor) {
                CHARRANGE cr = {};
                SendMessageW(m_mainEditor, EM_EXGETSEL, 0, (LPARAM)&cr);
                m_docs[m_activeDoc].lastKnownSelMin = cr.cpMin;
                m_docs[m_activeDoc].lastKnownSelMax = cr.cpMax;
            }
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
                auto& doc = m_docs[m_activeDoc];
                if (m_mainEditor) {
                    CHARRANGE cr = {};
                    SendMessageW(m_mainEditor, EM_EXGETSEL, 0, (LPARAM)&cr);
                    long editMin = (std::max)(0L, (std::min)(doc.lastKnownSelMin, cr.cpMin) - 1);
                    long editMax = (std::max)(doc.lastKnownSelMax, cr.cpMax) + 1;
                    MarkDocDirtyRange(doc, editMin, editMax);
                    doc.lastKnownSelMin = cr.cpMin;
                    doc.lastKnownSelMax = cr.cpMax;
                }
                doc.rtfDirty = true;
                m_autoSaveDirty = true;
                m_lastEditTick = GetTickCount64();
                if (!doc.modified) {
                    doc.modified = true;
                    RefreshDocTabBar();
                }
                ScheduleAnchorSync();      // 등록 수에 따른 디바운스 후 앵커·미니맵 캐시 1회 동기화
            }
            if (m_settings.showLineNumbers && m_lineNumGutter) {
                InvalidateRect(m_lineNumGutter, nullptr, FALSE);
            }
            SyncMainScrollbar();
            return 0;
        }
        if (id == IDC_MAIN_EDITOR && (code == EN_VSCROLL || code == EN_UPDATE)) {
            if (code == EN_VSCROLL) {
                m_tocHighlightByCaret = false;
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
                    JumpToCp(EntryCp(tocs[sel].anchor, tocs[sel].cp));
                }
            }
            return 0;
        }

        if (id == IDC_MEMO_LIST && code == LBN_SELCHANGE) {
            int sel = (int)SendMessageW(m_memoList, LB_GETCURSEL, 0, 0);
            if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
                const auto& memos = m_docs[m_activeDoc].memos;
                if (sel >= 0 && sel < (int)memos.size()) {
                    JumpToCp(EntryCp(memos[sel].anchor, memos[sel].cp));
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
            SyncAllDocRtf();
            SaveSessionToFile(GetSessionFilePath(), m_docs, m_activeDoc);
            saveWindowPlacement();
            DestroyWindow(m_hwnd);
            return 0;
        }
        DeleteFileW(GetSessionFilePath().c_str());
        SyncCurrentDocFromEditor();
        // 저장하지 않은 문서마다 저장 / 저장 안 함 / 취소 를 묻는다
        for (size_t i = 0; i < m_docs.size(); ++i) {
            if (m_docs[i].modified && !IsUntitledEmptyDoc((int)i)) {
                if (m_activeDoc != (int)i) {
                    SyncCurrentDocFromEditor();
                    m_activeDoc = (int)i;
                    LoadActiveDocToEditor();
                    RefreshDocTabBar();
                    UpdateWindowTitle();
                }
                if (!ConfirmCloseDoc((int)i)) return 0;
            }
        }
        saveWindowPlacement();
        DestroyWindow(m_hwnd);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(m_hwnd, kTimerAnchor);
        KillTimer(m_hwnd, kTimerAutoSave);
        DestroyAllEditors();                  // ITextRange 해제 → 에디터 창 파괴 순서 보장
        if (m_mapCache) { DeleteObject(m_mapCache); m_mapCache = nullptr; }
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
