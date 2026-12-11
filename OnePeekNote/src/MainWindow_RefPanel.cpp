#include "MainWindowInternal.h"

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

void MainWindow::CmdAddRefTab() {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    if (m_docs[m_activeDoc].refTabs.size() >= 50) {
        ShowFlatMessageBox(m_hwnd, Tr(L"최대 50개의 참고 탭만 열 수 있습니다."), Tr(L"알림"), MB_ICONINFORMATION | MB_OK);
        return;
    }
    SyncCurrentRefFromEditor();
    auto& doc = m_docs[m_activeDoc];
    RefTabData rt;
    rt.title = Tr(L"참고 ") + std::to_wstring(doc.refTabs.size() + 1);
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

    fr->btnAttach = CreateWindowExW(0, L"BUTTON", Tr(L"붙이기"),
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
            const int sbW = self->m_refScroll.IsVisible() ? Sc(12) : 0;
            if (self->m_refTabBar.GetHwnd())
                MoveWindow(self->m_refTabBar.GetHwnd(), 0, 0, w, Sc(30), TRUE);
            if (self->m_refEditor)
                MoveWindow(self->m_refEditor, 0, Sc(30), (std::max)(0, w - sbW), (std::max)(0, h - Sc(30)), TRUE);
            if (self->m_refScroll.GetHwnd()) {
                MoveWindow(self->m_refScroll.GetHwnd(), (std::max)(0, w - Sc(12)), Sc(30), Sc(12), (std::max)(0, h - Sc(30)), TRUE);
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
            if (fr->editor) MoveWindow(fr->editor, 0, 32, (std::max)(0, w - 12), (std::max)(0, h - 32), TRUE);
            if (fr->scroll.GetHwnd()) MoveWindow(fr->scroll.GetHwnd(), (std::max)(0, w - 12), 32, 12, (std::max)(0, h - 32), TRUE);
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
                int pageLines = (std::max)(1, (int)((rc.bottom - rc.top) / Sc(14)));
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

void MainWindow::SyncRefScrollbar() {
    if (!m_refEditor || !m_refScroll.GetHwnd()) return;
    int totalLines = (int)SendMessageW(m_refEditor, EM_GETLINECOUNT, 0, 0);
    int firstLine = (int)SendMessageW(m_refEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
    RECT rc = {};
    GetClientRect(m_refEditor, &rc);
    int h = rc.bottom - rc.top;
    int lineH = (std::max)(14, (int)(m_settings.defaultFontSize * 1.6));
    int pageLines = (std::max)(1, h / lineH);
    if (m_refScroll.SetScrollInfo(totalLines, pageLines, firstLine) && m_refContainer) {
        RECT crc = {};
        GetClientRect(m_refContainer, &crc);
        SendMessageW(m_refContainer, WM_SIZE, 0, MAKELPARAM(crc.right - crc.left, crc.bottom - crc.top));
    }
}
