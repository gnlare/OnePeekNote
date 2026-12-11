#include "MainWindowInternal.h"

void MainWindow::CreateToolbar() {
    m_tooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
        WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
        CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
        m_hwnd, nullptr, m_hInst, nullptr);

    // text 는 한국어 원문(리터럴). 현재 언어로 번역해서 넣고, 언어가 바뀌면 ApplyLanguage() 가 m_tips 로 다시 갱신한다.
    auto addTooltip = [&](HWND ctrl, const wchar_t* text) {
        TOOLINFOW ti = {};
        ti.cbSize = sizeof(ti);
        ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
        ti.hwnd = m_hwnd;
        ti.uId = reinterpret_cast<UINT_PTR>(ctrl);
        ti.lpszText = const_cast<LPWSTR>(Tr(text));
        SendMessageW(m_tooltip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
        m_tips.emplace_back(ctrl, text);
    };

    int x = Sc(6);
    const int y = Sc(5);
    const int h = Sc(30);
    auto mkBtn = [&](int id, const wchar_t* glyph, const wchar_t* tip, int w = 32, bool useUiFont = false) {
        HWND b = CreateWindowExW(0, L"BUTTON", glyph,
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            x, y, Sc(w), h, m_hwnd, reinterpret_cast<HMENU>((INT_PTR)id), m_hInst, nullptr);
        SendMessageW(b, WM_SETFONT, (WPARAM)(useUiFont ? m_uiFont : m_iconFont), TRUE);
        AttachFlatButtonHover(b);
        addTooltip(b, tip);
        x += Sc(w) + Sc(2);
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

    x += Sc(8);

    // Font family flat dropdown
    m_cmbFont.Create(m_hwnd, m_hInst, IDC_TB_FONT, x, y + Sc(2), Sc(100), Sc(26), m_uiFont);
    const wchar_t* fonts[] = { L"맑은 고딕", L"굴림", L"돋움", L"바탕", L"Consolas", L"Segoe UI", L"Arial", L"D2Coding" };
    for (const auto* f : fonts) m_cmbFont.AddItem(f);
    m_cmbFont.SelectByText(m_settings.defaultFontName);
    m_cmbFont.onSelectionChanged = [this](int, const std::wstring& text) {
        ApplyFontFamily(text);
    };
    addTooltip(m_cmbFont.GetHwnd(), L"글꼴");
    x += Sc(104);

    // Font size flat dropdown
    m_cmbSize.Create(m_hwnd, m_hInst, IDC_TB_SIZE, x, y + Sc(2), Sc(50), Sc(26), m_uiFont);
    const int sizes[] = { 8, 9, 10, 11, 12, 14, 16, 18, 20, 24, 28, 36 };
    for (int s : sizes) {
        m_cmbSize.AddItem(std::to_wstring(s));
    }
    m_cmbSize.SelectByText(std::to_wstring(m_settings.defaultFontSize));
    m_cmbSize.onSelectionChanged = [this](int, const std::wstring& text) {
        try { ApplyFontSize(std::stoi(text)); } catch (...) {}
    };
    addTooltip(m_cmbSize.GetHwnd(), L"글꼴 크기");
    x += Sc(56);

    m_tbBold      = mkBtn(IDC_TB_BOLD,      L"B",  L"굵게 (Bold)", 30, true);
    m_tbItalic    = mkBtn(IDC_TB_ITALIC,    L"I",  L"기울임 (Italic)", 30, true);
    m_tbTextColor = mkBtn(IDC_TB_TEXTCOLOR, L"A",  L"글자색", 32, true);
    m_tbBackColor = mkBtn(IDC_TB_BACKCOLOR, L"🖍", L"배경색", 34, false);
}

void MainWindow::CreatePanelsAndEditors() {
    // 1. Main Document Tab Bar (max tab width = 200px)
    m_docTabBar.Create(m_hwnd, m_hInst, IDC_DOC_TABBAR, false, Sc(200));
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

    m_mainEditor = nullptr;          // 문서별 에디터는 EnsureDocEditor() 에서 지연 생성
    m_lastActiveEditor = nullptr;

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
    m_tocPanel.Create(m_hwnd, m_hInst, Tr(L"책갈피"), tocSide, m_settings.tocDockWidth);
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
        SendMessageW(ed, EM_SETCUEBANNER, FALSE, (LPARAM)Tr(L"검색어 입력 후 Enter"));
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
            if (ih <= 0) ih = Sc(24);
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
    m_refPanel.Create(m_hwnd, m_hInst, Tr(L"참고"), refSide, m_settings.refDockWidth);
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
    m_memoPanel.Create(m_hwnd, m_hInst, Tr(L"메모"), memoSide, m_settings.memoDockWidth);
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
            if (ih <= 0) ih = Sc(24);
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
        orderIdx = (std::max)(0, (std::min)((int)m_dockOrder.size(), orderIdx));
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

    int edW = (std::max)(100, rightX - leftX);
    int edH = (std::max)(100, h - workTop);
    const bool showMap = (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size() && m_docs[m_activeDoc].showMinimap);
    const int mapW = showMap ? Sc(88) : 0;
    const int sbW = m_mainScroll.IsVisible() ? Sc(12) : 0;
    int edRight = rightX - mapW;

    if (m_settings.showLineNumbers && m_lineNumGutter) {
        const int gutterW = ComputeLineGutterWidth();
        ShowWindow(m_lineNumGutter, SW_SHOW);
        MoveWindow(m_lineNumGutter, leftX, workTop, gutterW, edH, TRUE);
        MoveWindow(m_mainEditor, leftX + gutterW, workTop, (std::max)(80, edW - gutterW - sbW - mapW), edH, TRUE);
        InvalidateRect(m_lineNumGutter, nullptr, FALSE);
    } else {
        if (m_lineNumGutter) ShowWindow(m_lineNumGutter, SW_HIDE);
        MoveWindow(m_mainEditor, leftX, workTop, (std::max)(80, edW - sbW - mapW), edH, TRUE);
    }
    if (m_mainEditor) {
        InvalidateRect(m_mainEditor, nullptr, FALSE);
        UpdateWindow(m_mainEditor);
    }
    if (m_mainScroll.GetHwnd()) {
        MoveWindow(m_mainScroll.GetHwnd(), edRight - Sc(12), workTop, Sc(12), edH, TRUE);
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
        MoveWindow(m_tocScroll.GetHwnd(), (std::max)(0, (int)(trc.right - Sc(12))), 0, Sc(12), trc.bottom - trc.top, TRUE);
        SyncTocScrollbar();
    }
    if (m_memoList && m_memoScroll.GetHwnd()) {
        RECT mrc = {};
        GetClientRect(m_memoList, &mrc);
        MoveWindow(m_memoScroll.GetHwnd(), (std::max)(0, (int)(mrc.right - Sc(12))), 0, Sc(12), mrc.bottom - mrc.top, TRUE);
        PositionMemoEdit();
    }
    // 창 너비가 바뀌어도 책갈피/메모는 앵커(문단 위치)이므로 보정이 필요 없다.
    InvalidateMinimapCache();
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
    for (auto& dd : m_docs) {
        if (!dd.edit) continue;
        if (dd.edit == m_mainEditor) {
            styleRichEdit(dd.edit, m_settings.defaultFontSize);
            dd.themeStale = false;
        } else {
            SendMessageW(dd.edit, EM_SETBKGNDCOLOR, 0, (LPARAM)c.bgEditor);
            dd.themeStale = true;      // 활성화될 때 글자색 보정 (전 문서를 매번 훑지 않는다)
        }
    }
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

void MainWindow::DrawToolbarIcon(const DRAWITEMSTRUCT* dis) {
    ThemeColors c = GetThemeColors(m_settings.theme);
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    int cx = (rc.left + rc.right) / 2;
    int cy = (rc.top + rc.bottom) / 2;

    int penW = (std::max)(1, Sc(1));
    HPEN pen = CreatePen(PS_SOLID, penW, c.textPrimary);
    HPEN oldPen = (HPEN)SelectObject(hdc, pen);
    HBRUSH oldBrush = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
    SetBkMode(hdc, TRANSPARENT);

    switch (dis->CtlID) {
    case IDC_TB_FILE: {
        for (int dy : { -Sc(4), 0, Sc(4) }) {
            MoveToEx(hdc, cx - Sc(6), cy + dy, nullptr);
            LineTo(hdc, cx + Sc(7), cy + dy);
        }
        break;
    }
    case IDC_TB_NEW: {
        // Flat document with folded corner
        POINT pts[] = {
            { cx - Sc(5), cy - Sc(7) },{ cx + Sc(2), cy - Sc(7) },{ cx + Sc(6), cy - Sc(3) },
            { cx + Sc(6), cy + Sc(7) },{ cx - Sc(5), cy + Sc(7) },{ cx - Sc(5), cy - Sc(7) }
        };
        Polyline(hdc, pts, 6);
        MoveToEx(hdc, cx + Sc(2), cy - Sc(7), nullptr);
        LineTo(hdc, cx + Sc(2), cy - Sc(3));
        LineTo(hdc, cx + Sc(6), cy - Sc(3));
        break;
    }
    case IDC_TB_OPEN: {
        // Flat folder
        POINT pts[] = {
            { cx - Sc(7), cy - Sc(5) }, { cx - Sc(2), cy - Sc(5) }, { cx, cy - Sc(3) },
            { cx + Sc(7), cy - Sc(3) }, { cx + Sc(7), cy + Sc(6) }, { cx - Sc(7), cy + Sc(6) }, { cx - Sc(7), cy - Sc(5) }
        };
        Polyline(hdc, pts, 7);
        break;
    }
    case IDC_TB_SAVE: {
        // Flat floppy disk
        Rectangle(hdc, cx - Sc(6), cy - Sc(6), cx + Sc(7), cy + Sc(7));
        Rectangle(hdc, cx - Sc(3), cy - Sc(6), cx + Sc(4), cy - Sc(1));
        Rectangle(hdc, cx - Sc(3), cy + Sc(2), cx + Sc(4), cy + Sc(7));
        break;
    }
    case IDC_TB_FIND: {
        // Flat magnifying glass
        Ellipse(hdc, cx - Sc(6), cy - Sc(6), cx + Sc(3), cy + Sc(3));
        MoveToEx(hdc, cx + Sc(2), cy + Sc(2), nullptr);
        LineTo(hdc, cx + Sc(7), cy + Sc(7));
        break;
    }
    case IDC_TB_TOC: {
        // Flat bookmark ribbon icon
        POINT pts[] = {
            { cx - Sc(5), cy - Sc(7) }, { cx + Sc(5), cy - Sc(7) }, { cx + Sc(5), cy + Sc(7) },
            { cx, cy + Sc(2) }, { cx - Sc(5), cy + Sc(7) }, { cx - Sc(5), cy - Sc(7) }
        };
        Polyline(hdc, pts, 6);
        break;
    }
    case IDC_TB_REF: {
        // Flat side panel / reference note icon
        Rectangle(hdc, cx - Sc(6), cy - Sc(6), cx + Sc(7), cy + Sc(7));
        MoveToEx(hdc, cx + Sc(1), cy - Sc(6), nullptr);
        LineTo(hdc, cx + Sc(1), cy + Sc(7));
        break;
    }
    case IDC_TB_MEMO: {
        // Flat sticky note / memo icon
        POINT pts[] = {
            { cx - Sc(6), cy - Sc(6) }, { cx + Sc(6), cy - Sc(6) }, { cx + Sc(6), cy + Sc(2) },
            { cx + Sc(2), cy + Sc(6) }, { cx - Sc(6), cy + Sc(6) }, { cx - Sc(6), cy - Sc(6) }
        };
        Polyline(hdc, pts, 6);
        MoveToEx(hdc, cx + Sc(2), cy + Sc(6), nullptr);
        LineTo(hdc, cx + Sc(2), cy + Sc(2));
        LineTo(hdc, cx + Sc(6), cy + Sc(2));
        MoveToEx(hdc, cx - Sc(3), cy - Sc(2), nullptr);
        LineTo(hdc, cx + Sc(3), cy - Sc(2));
        MoveToEx(hdc, cx - Sc(3), cy + Sc(1), nullptr);
        LineTo(hdc, cx + Sc(2), cy + Sc(1));
        break;
    }
    case IDC_TB_MINIMAP: {
        // Flat minimap icon
        Rectangle(hdc, cx - Sc(6), cy - Sc(6), cx + Sc(7), cy + Sc(7));
        MoveToEx(hdc, cx + Sc(2), cy - Sc(6), nullptr);
        LineTo(hdc, cx + Sc(2), cy + Sc(7));
        for (int dy : { -3, -1, 1, 3 }) {
            MoveToEx(hdc, cx + Sc(3), cy + Sc(dy), nullptr);
            LineTo(hdc, cx + Sc(6), cy + Sc(dy));
        }
        break;
    }
    case IDC_TB_SETTINGS: {
        // Flat gear (톱니바퀴) icon
        Ellipse(hdc, cx - Sc(5), cy - Sc(5), cx + Sc(6), cy + Sc(6));
        Ellipse(hdc, cx - Sc(2), cy - Sc(2), cx + Sc(3), cy + Sc(3));
        const double pi = 3.14159265358979;
        const double dpiScale = m_dpi / 96.0;
        for (int i = 0; i < 8; ++i) {
            double ang = i * (pi / 4.0);
            int x1 = cx + (int)std::lround(std::cos(ang) * 5.0 * dpiScale);
            int y1 = cy + (int)std::lround(std::sin(ang) * 5.0 * dpiScale);
            int x2 = cx + (int)std::lround(std::cos(ang) * 7.5 * dpiScale);
            int y2 = cx + (int)std::lround(std::sin(ang) * 7.5 * dpiScale);
            MoveToEx(hdc, x1, y1, nullptr);
            LineTo(hdc, x2, y2);
        }
        break;
    }
    case IDC_TB_BOLD: {
        HFONT f = CreateFontW(-Sc(14), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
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
        HFONT f = CreateFontW(-Sc(14), 0, 0, 0, FW_NORMAL, TRUE, FALSE, FALSE,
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
        RECT tr = { rc.left, rc.top + Sc(1), rc.right, rc.bottom - Sc(5) };
        DrawTextW(hdc, L"A", -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(hdc, oldF);
        HBRUSH bar = CreateSolidBrush(c.accent);
        RECT br = { cx - Sc(7), cy + Sc(6), cx + Sc(7), cy + Sc(9) };
        FillRect(hdc, &br, bar);
        DeleteObject(bar);
        break;
    }
    case IDC_TB_BACKCOLOR: {
        // Flat highlighter pen tip + color bar
        POINT pts[] = {
            { cx - Sc(2), cy + Sc(3) }, { cx - Sc(4), cy + Sc(1) }, { cx + Sc(2), cy - Sc(6) },
            { cx + Sc(5), cy - Sc(3) }, { cx - Sc(2), cy + Sc(3) }
        };
        Polyline(hdc, pts, 5);
        HBRUSH bar = CreateSolidBrush(RGB(235, 190, 40));
        RECT br = { cx - Sc(7), cy + Sc(6), cx + Sc(7), cy + Sc(9) };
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
