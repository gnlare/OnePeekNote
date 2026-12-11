#include "MainWindowInternal.h"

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
    AppendMenuW(hMenu, MF_STRING, IDM_TEXTCOLOR_DEFAULT, Tr(L"기본값 (자동)"));
    AppendMenuW(hMenu, MF_STRING, IDM_TEXTCOLOR_PICK, Tr(L"색상 선택..."));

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
        ShowFlatMessageBox(m_findDlg.GetHwnd(), Tr(L"일치하는 텍스트를 찾을 수 없습니다."), Tr(L"찾기"), MB_ICONINFORMATION | MB_OK);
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
    const bool prevSuppress = m_suppressChange;
    m_suppressChange = true;                       // 건마다 책갈피 동기화·탭 갱신이 돌지 않게 한다
    SendMessageW(m_mainEditor, WM_SETREDRAW, FALSE, 0);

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
    SendMessageW(m_mainEditor, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(m_mainEditor, nullptr, FALSE);
    m_suppressChange = prevSuppress;
    if (count > 0 && m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
        m_docs[m_activeDoc].rtfDirty = true;
        MarkDocDirtyRange(m_docs[m_activeDoc], 0, LONG_MAX);
        if (!m_docs[m_activeDoc].modified) { m_docs[m_activeDoc].modified = true; RefreshDocTabBar(); }
        ScheduleAnchorSync();
    }

    std::wstring msg = std::to_wstring(count) + Tr(L"개 항목을 바꾸었습니다.");
    ShowFlatMessageBox(m_findDlg.GetHwnd(), msg.c_str(), Tr(L"모두 바꾸기"), MB_ICONINFORMATION | MB_OK);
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
        AppendMenuW(hMenu, MF_STRING, IDM_EDITOR_CLEAR_FORMAT, Tr(L"서식 제거"));
        AppendMenuW(hMenu, MF_STRING, IDM_EDITOR_ADD_MEMO, Tr(L"메모 추가\tCtrl+M"));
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
        self->m_tocHighlightByCaret = false;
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

void MainWindow::SyncMainScrollbar() {
    if (!m_mainEditor || !m_mainScroll.GetHwnd()) return;
    int totalLines = (int)SendMessageW(m_mainEditor, EM_GETLINECOUNT, 0, 0);
    int firstLine = (int)SendMessageW(m_mainEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
    RECT rc = {};
    GetClientRect(m_mainEditor, &rc);
    int h = rc.bottom - rc.top;
    int lineH = (std::max)(14, (int)(m_settings.defaultFontSize * 1.6));
    int pageLines = (std::max)(1, h / lineH);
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
