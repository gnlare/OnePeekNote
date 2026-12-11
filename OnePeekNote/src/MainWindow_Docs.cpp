#include "MainWindowInternal.h"

// ---- TOM(ITextRange) 보조 ----
static long ParaStartOf(ITextDocument* tom, long cp) {
    if (!tom) return cp;
    ITextRange* r = nullptr;
    if (FAILED(tom->Range(cp, cp, &r)) || !r) return cp;
    long delta = 0, s = cp;
    r->Expand(4 /*tomParagraph*/, &delta);
    r->GetStart(&s);
    r->Release();
    return s;
}

long MainWindow::ParagraphStartCp(long cp) const {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return cp;
    return ParaStartOf(m_docs[m_activeDoc].tdoc, cp);
}

std::wstring MainWindow::ParagraphTextAtCp(long cp) const {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return L"";
    return ParaTextOf(m_docs[m_activeDoc].tdoc, cp);
}

long MainWindow::ParagraphNumberAtCp(long cp) const {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return 0;
    return ParaNumberOf(m_docs[m_activeDoc].tdoc, cp);
}

long MainWindow::EntryCp(const Anchor& a, long fallback) const {
    long c = fallback;
    if (a.GetPos(c)) return c;
    return fallback;
}

HWND MainWindow::CreateMainEditorWindow() {
    HWND ed = CreateWindowExW(
        0, MSFTEDIT_CLASS, L"",
        WS_CHILD | ES_MULTILINE | ES_AUTOVSCROLL | ES_NOHIDESEL | ES_WANTRETURN,
        0, 0, 400, 400, m_hwnd, (HMENU)IDC_MAIN_EDITOR, m_hInst, nullptr);
    if (!ed) return nullptr;
    SendMessageW(ed, EM_SETEVENTMASK, 0, ENM_CHANGE | ENM_SELCHANGE | ENM_SCROLL | ENM_UPDATE);
    SendMessageW(ed, EM_EXLIMITTEXT, 0, 0x7FFFFFFE);
    SendMessageW(ed, EM_SETTARGETDEVICE, 0, 0);
    SendMessageW(ed, EM_SHOWSCROLLBAR, SB_VERT, FALSE);
    {
        LRESULT lo = SendMessageW(ed, EM_GETLANGOPTIONS, 0, 0);
        SendMessageW(ed, EM_SETLANGOPTIONS, 0, lo & ~(IMF_AUTOFONT | IMF_DUALFONT));
    }
    RevokeDragDrop(ed);
    DragAcceptFiles(ed, TRUE);
    SetPropW(ed, L"OPN_MAIN", this);
    WNDPROC orig = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(ed, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(MainEditorSubclassProc)));
    if (!m_origMainEditorProc) m_origMainEditorProc = orig;
    return ed;
}

// 문서의 에디터 창을 (아직 없으면) 만들고 RTF 를 한 번만 읽어 넣는다. 이후 탭 전환은 창 보이기/숨기기만 한다.
void MainWindow::EnsureDocEditor(int index) {
    if (index < 0 || index >= (int)m_docs.size()) return;
    DocumentData& d = m_docs[index];
    if (d.edit && IsWindow(d.edit)) return;

    d.edit = CreateMainEditorWindow();
    if (!d.edit) return;
    d.ole = nullptr; d.tdoc = nullptr;
    SendMessageW(d.edit, EM_GETOLEINTERFACE, 0, (LPARAM)&d.ole);
    if (d.ole) d.ole->QueryInterface(__uuidof(ITextDocument), (void**)&d.tdoc);

    bool prevSuppress = m_suppressChange;
    m_suppressChange = true;
    ThemeColors c = GetThemeColors(m_settings.theme);
    SendMessageW(d.edit, EM_SETBKGNDCOLOR, 0, (LPARAM)c.bgEditor);
    CHARFORMAT2W cf = {};
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_FACE | CFM_SIZE | CFM_COLOR;
    wcsncpy_s(cf.szFaceName, m_settings.defaultFontName.c_str(), LF_FACESIZE - 1);
    cf.yHeight = m_settings.defaultFontSize * 20;
    cf.crTextColor = c.editorTextDefault;
    cf.dwEffects = 0;
    SendMessageW(d.edit, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&cf);

    SetRichEditRtf(d.edit, d.rtfContent);
    if (d.rtfContent.empty() || GetWindowTextLengthW(d.edit) == 0) {
        SendMessageW(d.edit, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
    } else {
        AdaptRichEditDefaultTextColor(d.edit, m_settings.theme);
    }
    SendMessageW(d.edit, EM_EMPTYUNDOBUFFER, 0, 0);
    SendMessageW(d.edit, EM_SETMODIFY, FALSE, 0);
    m_suppressChange = prevSuppress;
    d.themeStale = false;
    d.rtfDirty = false;
    BindAnchors(d);
}

void MainWindow::DestroyDocEditor(DocumentData& d) {
    // ITextRange 는 창을 파괴하기 전에 반드시 해제해야 한다 (되돌리기 스냅샷의 복제본 포함)
    for (auto& e : d.tocEntries) e.anchor.Reset();
    for (auto& m : d.memos) {
        m.anchor.Reset();
        m.wordAnchor.Reset();
    }
    d.sideUndoStack.clear();
    if (d.tdoc) { d.tdoc->Release(); d.tdoc = nullptr; }
    if (d.ole) { d.ole->Release(); d.ole = nullptr; }
    if (d.edit) {
        if (d.edit == m_mainEditor) m_mainEditor = nullptr;
        if (d.edit == m_lastActiveEditor) m_lastActiveEditor = nullptr;
        RemovePropW(d.edit, L"OPN_MAIN");
        DestroyWindow(d.edit);
        d.edit = nullptr;
    }
}

void MainWindow::DestroyAllEditors() {
    for (auto& d : m_docs) DestroyDocEditor(d);
    m_mainEditor = nullptr;
}

// 저장·세션 직전에만 RTF 를 뽑는다 (편집된 문서만)
void MainWindow::SyncDocRtf(DocumentData& d) {
    if (!d.edit || !IsWindow(d.edit)) return;
    if (d.rtfDirty || SendMessageW(d.edit, EM_GETMODIFY, 0, 0)) {
        d.rtfContent = GetRichEditRtf(d.edit);
        d.rtfDirty = false;
        SendMessageW(d.edit, EM_SETMODIFY, FALSE, 0);
    }
}

void MainWindow::SyncAllDocRtf() {
    for (auto& d : m_docs) SyncDocRtf(d);
}

// 에디터가 만들어진 직후: 저장된 위치(cp, wordCp)를 ITextRange 앵커로 바꾼다
void MainWindow::BindAnchors(DocumentData& d) {
    if (!d.edit || !d.tdoc) return;
    ITextDocument* tom = d.tdoc;
    long len = TextLengthOf(d.edit);

    for (auto& e : d.tocEntries) {
        long cp = (std::max)(0L, (std::min)(e.cp, len));
        e.cp = ParaStartOf(tom, cp);
        e.paraNum = (std::max)(1L, ParaNumberOf(tom, e.cp));
        e.anchor.Attach(tom, e.cp);
    }
    for (auto& m : d.memos) {
        long cp = (std::max)(0L, (std::min)(m.cp, len));
        m.cp = ParaStartOf(tom, cp);
        m.paraNum = (std::max)(1L, ParaNumberOf(tom, m.cp));
        m.anchor.Attach(tom, m.cp);

        m.wordCp = (std::max)(m.cp, (std::min)(m.wordCp, len));
        long wEnd = (std::min)(len, m.wordCp + (long)m.word.size());
        m.wordAnchor.Attach(tom, m.wordCp, wEnd);
    }
    d.hasDirtyRange = false;
    d.dirtyMinCp = LONG_MAX;
    d.dirtyMaxCp = 0;
    std::stable_sort(d.tocEntries.begin(), d.tocEntries.end(),
        [](const TocEntry& a, const TocEntry& b) { return a.cp < b.cp; });
    d.tocEntries.erase(std::unique(d.tocEntries.begin(), d.tocEntries.end(),
        [](const TocEntry& a, const TocEntry& b) { return a.cp == b.cp; }), d.tocEntries.end());
    std::stable_sort(d.memos.begin(), d.memos.end(),
        [](const MemoEntry& a, const MemoEntry& b) {
            if (a.cp != b.cp) return a.cp < b.cp;
            return a.wordCp < b.wordCp;
        });
}

void MainWindow::OnDpiInit() { m_dpi = UiDpi(); }

void MainWindow::MarkDocDirtyRange(DocumentData& doc, long minCp, long maxCp) {
    if (minCp > maxCp) std::swap(minCp, maxCp);
    minCp = (std::max)(0L, minCp);
    if (!doc.hasDirtyRange) {
        doc.hasDirtyRange = true;
        doc.dirtyMinCp = minCp;
        doc.dirtyMaxCp = maxCp;
    } else {
        doc.dirtyMinCp = (std::min)(doc.dirtyMinCp, minCp);
        doc.dirtyMaxCp = (std::max)(doc.dirtyMaxCp, maxCp);
    }
}

void MainWindow::ScheduleAnchorSync() {
    m_anchorSyncPending = true;
    UINT delayMs = 400;
    if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
        const auto& doc = m_docs[m_activeDoc];
        size_t maxItems = (std::max)(doc.tocEntries.size(), doc.memos.size());
        if (maxItems >= 200) {
            delayMs = 800;
        } else if (maxItems > 100) {
            delayMs = 600;
        }
    }
    SetTimer(m_hwnd, kTimerAnchor, delayMs, nullptr);   // 같은 ID 로 다시 호출하면 타이머가 재시작됨 = 디바운스
}

// 위치표(앵커)에서 최신 위치·제목을 읽어 목록을 갱신한다. 문서 전체 검색은 하지 않는다.
void MainWindow::SyncAnchors(bool refreshUi) {
    const bool wasPending = m_anchorSyncPending;
    m_anchorSyncPending = false;
    KillTimer(m_hwnd, kTimerAnchor);
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    DocumentData& doc = m_docs[m_activeDoc];
    ITextDocument* tom = doc.tdoc;
    if (!tom) return;

    const bool checkDirtyOnly = doc.hasDirtyRange;
    const long dMin = doc.dirtyMinCp;
    const long dMax = doc.dirtyMaxCp;
    doc.hasDirtyRange = false;
    doc.dirtyMinCp = LONG_MAX;
    doc.dirtyMaxCp = 0;

    bool tocChanged = false, memoChanged = false;
    for (auto& e : doc.tocEntries) {
        long c = e.cp;
        e.anchor.GetPos(c);
        long ps = ParaStartOf(tom, c);
        if (ps != c) e.anchor.SetPos(ps);

        long pnum = ParaNumberOf(tom, ps);
        if (pnum <= 0) pnum = 1;

        bool titleChanged = false;
        std::wstring newTitle;
        bool overlapsDirty = !checkDirtyOnly || (ps <= dMax && ParaEndOf(tom, ps) >= dMin);
        if (overlapsDirty) {
            newTitle = ParaTextOf(tom, ps);
            if (newTitle.empty()) newTitle = Tr(L"(빈 줄)");
            titleChanged = (newTitle != e.title);
        }

        if (ps != e.cp || pnum != e.paraNum || titleChanged) {
            e.cp = ps;
            e.paraNum = pnum;
            if (titleChanged) e.title = std::move(newTitle);
            tocChanged = true;
        }
    }
    auto tocLess = [](const TocEntry& a, const TocEntry& b) { return a.cp < b.cp; };
    if (!std::is_sorted(doc.tocEntries.begin(), doc.tocEntries.end(), tocLess)) {
        std::stable_sort(doc.tocEntries.begin(), doc.tocEntries.end(), tocLess);
        tocChanged = true;
    }
    {
        size_t before = doc.tocEntries.size();
        doc.tocEntries.erase(std::unique(doc.tocEntries.begin(), doc.tocEntries.end(),
            [](const TocEntry& a, const TocEntry& b) { return a.cp == b.cp; }), doc.tocEntries.end());
        if (doc.tocEntries.size() != before) tocChanged = true;
    }
    for (size_t i = 0; i < doc.tocEntries.size(); ++i) {
        if (!doc.tocEntries[i].expanded) continue;
        long nextCp = (i + 1 < doc.tocEntries.size()) ? doc.tocEntries[i + 1].cp : LONG_MAX;
        if (checkDirtyOnly && (doc.tocEntries[i].cp > dMax || nextCp < dMin)) continue;
        std::vector<std::wstring> old = doc.tocEntries[i].previewLines;
        UpdateTocPreview(doc.tocEntries[i], nextCp);
        if (old != doc.tocEntries[i].previewLines) tocChanged = true;
    }

    for (auto& m : doc.memos) {
        long c = m.cp;
        m.anchor.GetPos(c);
        long ps = ParaStartOf(tom, c);
        if (ps != c) m.anchor.SetPos(ps);

        long wc = m.wordCp;
        if (m.wordAnchor.Valid()) {
            long ws = wc, we = wc;
            if (m.wordAnchor.GetRange(ws, we)) {
                wc = ws;
                long expectedEnd = (std::min)(TextLengthOf(doc.edit), ws + (long)m.word.size());
                if (we != expectedEnd) {
                    m.wordAnchor.Attach(tom, ws, expectedEnd);
                }
            }
        }
        if (wc < ps) wc = ps;

        long pnum = ParaNumberOf(tom, ps);
        if (pnum <= 0) pnum = 1;

        if (ps != m.cp || wc != m.wordCp || pnum != m.paraNum) {
            m.cp = ps;
            m.wordCp = wc;
            m.paraNum = pnum;
            memoChanged = true;
        }
    }
    auto memoLess = [](const MemoEntry& a, const MemoEntry& b) {
        if (a.cp != b.cp) return a.cp < b.cp;
        return a.wordCp < b.wordCp;
    };
    if (!std::is_sorted(doc.memos.begin(), doc.memos.end(), memoLess)) {
        long editCp = -1, editWordCp = -1;
        std::wstring editWord;
        if (m_activeMemoEditIdx >= 0 && m_activeMemoEditIdx < (int)doc.memos.size()) {
            editCp = doc.memos[m_activeMemoEditIdx].cp;
            editWordCp = doc.memos[m_activeMemoEditIdx].wordCp;
            editWord = doc.memos[m_activeMemoEditIdx].word;
        }
        std::stable_sort(doc.memos.begin(), doc.memos.end(), memoLess);
        if (editCp >= 0) {
            for (size_t i = 0; i < doc.memos.size(); ++i) {
                if (doc.memos[i].cp == editCp && doc.memos[i].wordCp == editWordCp && doc.memos[i].word == editWord) {
                    m_activeMemoEditIdx = (int)i;
                    m_loadedMemoEditIdx = -1;
                    break;
                }
            }
        }
        memoChanged = true;
    }

    if (tocChanged) RefreshTocList();
    if (memoChanged) RefreshMemoList();
    if ((tocChanged || memoChanged || refreshUi) && m_settings.showLineNumbers && m_lineNumGutter) {
        InvalidateRect(m_lineNumGutter, nullptr, FALSE);
    }
    if (tocChanged || memoChanged || wasPending || checkDirtyOnly) {
        InvalidateMinimapCache();
    }
}

void MainWindow::SyncCurrentDocFromEditor() {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size() || !m_mainEditor) return;
    CommitMemoEdit();
    SyncAnchors(false);      // 탭을 떠나기 전에 책갈피/메모 위치를 최신으로 (디바운스 타이머 대기 중일 수 있음)
    auto& doc = m_docs[m_activeDoc];
    CHARRANGE cr = {};
    SendMessageW(m_mainEditor, EM_EXGETSEL, 0, (LPARAM)&cr);
    doc.selStart = cr.cpMin;
    doc.selEnd = cr.cpMax;
    doc.firstVisibleLine = (int)SendMessageW(m_mainEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
    doc.showToc = m_tocPanel.IsVisible();
    doc.showRef = m_refPanel.IsVisible();
    doc.showMemo = m_memoPanel.IsVisible();
    SyncCurrentRefFromEditor();
}

void MainWindow::LoadActiveDocToEditor() {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    m_activeMemoEditIdx = -1;
    if (m_memoEdit) ShowWindow(m_memoEdit, SW_HIDE);

    const bool created = !(m_docs[m_activeDoc].edit && IsWindow(m_docs[m_activeDoc].edit));
    EnsureDocEditor(m_activeDoc);
    DocumentData& doc = m_docs[m_activeDoc];
    if (!doc.edit) return;

    HWND prev = m_mainEditor;
    if (prev && prev != doc.edit && IsWindow(prev)) ShowWindow(prev, SW_HIDE);
    m_mainEditor = doc.edit;

    if (doc.themeStale) {       // 숨겨져 있는 동안 테마가 바뀐 문서는 활성화될 때 한 번만 보정
        bool prevSuppress = m_suppressChange;
        m_suppressChange = true;
        ThemeColors c = GetThemeColors(m_settings.theme);
        SendMessageW(m_mainEditor, EM_SETBKGNDCOLOR, 0, (LPARAM)c.bgEditor);
        CHARFORMAT2W cf = {};
        cf.cbSize = sizeof(cf);
        cf.dwMask = CFM_COLOR;
        cf.crTextColor = c.editorTextDefault;
        SendMessageW(m_mainEditor, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&cf);
        if (GetWindowTextLengthW(m_mainEditor) > 0) AdaptRichEditDefaultTextColor(m_mainEditor, m_settings.theme);
        m_suppressChange = prevSuppress;
        doc.themeStale = false;
    }
    if (created && GetWindowTextLengthW(m_mainEditor) == 0) {
        m_cmbFont.SelectByText(m_settings.defaultFontName);
        m_cmbSize.SelectByText(std::to_wstring(m_settings.defaultFontSize));
    }
    ShowWindow(m_mainEditor, SW_SHOW);
    SyncAnchors(false);
    RefreshTocList();
    RefreshMemoList();
    RefreshRefPanel();
    LayoutAll();
    if (created) {              // 처음 만든 에디터만 저장돼 있던 커서/스크롤 위치를 복원 (이후엔 창이 그대로 유지)
        long len = TextLengthOf(m_mainEditor);
        CHARRANGE cr = { std::min<long>(doc.selStart, len), std::min<long>(doc.selEnd, len) };
        SendMessageW(m_mainEditor, EM_EXSETSEL, 0, (LPARAM)&cr);
        int curFirst = (int)SendMessageW(m_mainEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
        if (doc.firstVisibleLine != curFirst) {
            SendMessageW(m_mainEditor, EM_LINESCROLL, 0, doc.firstVisibleLine - curFirst);
        }
    }
    UpdateMemoHighlights();
    SyncMainScrollbar();
    SyncToolbarFormatFromEditor();
    InvalidateMinimapCache();
    InvalidateRect(m_mainEditor, nullptr, FALSE);
    if (m_settings.showLineNumbers && m_lineNumGutter) InvalidateRect(m_lineNumGutter, nullptr, FALSE);
}

void MainWindow::RefreshDocTabBar() {
    m_autoSaveDirty = true;                  // 상태가 바뀔 때마다 호출되므로 자동 저장 대상 표시로 재사용
    m_lastEditTick = GetTickCount64();
    std::vector<TabItemInfo> items;
    items.reserve(m_docs.size());
    for (const auto& d : m_docs) {
        items.push_back({ d.displayName, d.modified });
    }
    m_docTabBar.SetTabs(items, m_activeDoc);
}

void MainWindow::JumpToCp(long cp, bool focusEditor) {
    if (!m_mainEditor) return;
    long len = TextLengthOf(m_mainEditor);
    cp = (std::max)(0L, (std::min)(cp, len));
    int targetLine = (int)SendMessageW(m_mainEditor, EM_EXLINEFROMCHAR, 0, cp);

    if (focusEditor) SetFocus(m_mainEditor);
    CHARRANGE cr = { cp, cp };
    SendMessageW(m_mainEditor, EM_EXSETSEL, 0, (LPARAM)&cr);
    int firstVis = (int)SendMessageW(m_mainEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
    if (targetLine != firstVis) {
        SendMessageW(m_mainEditor, EM_LINESCROLL, 0, targetLine - firstVis);
    }
    int afterFirstVis = (int)SendMessageW(m_mainEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
    // 문서 하단이나 짧은 문서라 대상 줄을 화면 1행까지 올릴 수 없는 경우에만 캐럿 기준 강조 사용
    m_tocHighlightByCaret = (afterFirstVis != targetLine);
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
