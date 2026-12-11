#include "MainWindowInternal.h"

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

void MainWindow::RefreshTocList() {
    int topIdx = (int)SendMessageW(m_tocList, LB_GETTOPINDEX, 0, 0);
    SendMessageW(m_tocList, LB_RESETCONTENT, 0, 0);
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    for (const auto& t : m_docs[m_activeDoc].tocEntries) {
        SendMessageW(m_tocList, LB_ADDSTRING, 0, (LPARAM)t.title.c_str());
    }
    if (topIdx > 0) SendMessageW(m_tocList, LB_SETTOPINDEX, topIdx, 0);
    SyncTocScrollbar();
}

void MainWindow::UpdateTocPreview(TocEntry& entry, long nextBookmarkCp) const {
    entry.previewLines.clear();
    if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size() && m_docs[m_activeDoc].tdoc && m_mainEditor) {
        ITextDocument* tom = m_docs[m_activeDoc].tdoc;
        long len = TextLengthOf(m_mainEditor);
        long cp = ParaEndOf(tom, entry.cp);
        while (cp < nextBookmarkCp && cp < len && (int)entry.previewLines.size() < 2) {
            std::wstring text = ParaTextOf(tom, cp);
            bool hasNonSpace = false;
            for (wchar_t ch : text) {
                if (!iswspace(ch)) {
                    hasNonSpace = true;
                    break;
                }
            }
            if (hasNonSpace) {
                entry.previewLines.push_back(std::move(text));
            }
            long nx = ParaEndOf(tom, cp);
            if (nx <= cp) break;
            cp = nx;
        }
    }
    if (entry.previewLines.empty()) entry.previewLines.push_back(L"");
}

void MainWindow::CmdNavigateBookmark(bool next) {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size() || !m_mainEditor) return;
    SyncAnchors(false);
    const auto& tocs = m_docs[m_activeDoc].tocEntries;
    if (tocs.empty()) return;

    CHARRANGE cr = {};
    SendMessageW(m_mainEditor, EM_EXGETSEL, 0, (LPARAM)&cr);
    int caretLine = (int)SendMessageW(m_mainEditor, EM_EXLINEFROMCHAR, 0, cr.cpMin);
    int firstVis = (int)SendMessageW(m_mainEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
    RECT rc = {};
    GetClientRect(m_mainEditor, &rc);
    int defaultLineH = (std::max)(16, (int)std::lround(m_settings.defaultFontSize * m_dpi / 72.0 * 1.25));
    int visLines = (std::max)(1, (int)((rc.bottom - rc.top) / defaultLineH));
    int refLine = (caretLine >= firstVis && caretLine < firstVis + visLines) ? caretLine : firstVis;

    long refStart = (long)SendMessageW(m_mainEditor, EM_LINEINDEX, refLine, 0);
    long refNextStart = (long)SendMessageW(m_mainEditor, EM_LINEINDEX, refLine + 1, 0);
    if (refNextStart < 0) refNextStart = LONG_MAX;     // 마지막 줄

    int targetIdx = -1;
    if (!next) {
        for (int i = (int)tocs.size() - 1; i >= 0; --i) {
            if (tocs[i].cp < refStart) { targetIdx = i; break; }
        }
        if (targetIdx < 0) targetIdx = 0;
    } else {
        for (int i = 0; i < (int)tocs.size(); ++i) {
            if (tocs[i].cp >= refNextStart) { targetIdx = i; break; }
        }
        if (targetIdx < 0) targetIdx = (int)tocs.size() - 1;
    }
    if (m_tocList) {
        SendMessageW(m_tocList, LB_SETCURSEL, targetIdx, 0);
        SyncTocScrollbar();
    }
    JumpToCp(tocs[targetIdx].cp, true);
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
    int sbW = m_memoScroll.IsVisible() ? Sc(12) : 0;
    int ex = Sc(22);
    int totalEditW = (std::max)(Sc(40), (int)(listRc.right - ex - sbW - Sc(4)));
    int ey = itemRc.top + Sc(25);
    int eh = (std::max)(Sc(24), (int)(itemRc.bottom - ey - Sc(4)));
    MoveWindow(m_memoEdit, ex, ey, totalEditW, eh, TRUE);
    if (!IsWindowVisible(m_memoEdit) || m_loadedMemoEditDoc != m_activeDoc || m_loadedMemoEditIdx != m_activeMemoEditIdx) {
        SetWindowTextW(m_memoEdit, m_docs[m_activeDoc].memos[m_activeMemoEditIdx].content.c_str());
        m_loadedMemoEditDoc = m_activeDoc;
        m_loadedMemoEditIdx = m_activeMemoEditIdx;
    }
    ShowWindow(m_memoEdit, SW_SHOW);
    SyncMemoEditScrollbar();
    if (m_memoEditScroll.GetHwnd()) {
        int editSbW = m_memoEditScroll.IsVisible() ? Sc(12) : 0;
        if (editSbW > 0) {
            MoveWindow(m_memoEdit, ex, ey, (std::max)(30, totalEditW - editSbW), eh, TRUE);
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
    int pageLines = (std::max)(1, (int)((rc.bottom - rc.top) / Sc(16)));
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
    SyncAnchors(false);

    m_activeMemoEditIdx = -1;
    m_loadedMemoEditIdx = -1;
    if (m_memoEdit) ShowWindow(m_memoEdit, SW_HIDE);
    for (size_t i = 0; i < doc.tocEntries.size(); ++i) {
        if (doc.tocEntries[i].expanded) {
            long nextLn = (i + 1 < doc.tocEntries.size()) ? doc.tocEntries[i + 1].cp : LONG_MAX;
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
    lineLen = (std::max)(0, (std::min)(lineLen, 510));
    while (lineLen > 0 && (buf[lineLen - 1] == L'\r' || buf[lineLen - 1] == L'\n')) --lineLen;
    if (lineLen == 0) return L"";

    auto isSep = [](wchar_t ch) {
        return iswspace(ch) || ch == L',' || ch == L'.' || ch == L'!' || ch == L'?' ||
               ch == L':' || ch == L';' || ch == L'(' || ch == L')' || ch == L'[' || ch == L']' ||
               ch == L'"' || ch == L'\'';
    };

    int col = (std::max)(0, (std::min)(lineLen - 1, (int)(cr.cpMin - lineStart)));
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

void MainWindow::CmdAddMemo() {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size() || !m_mainEditor) return;
    CommitMemoEdit();
    SyncAnchors(false);

    std::wstring word = SelectNearestWordAtCaret();
    if (word.empty()) word = Tr(L"(메모)");
    CHARRANGE cr = {};
    SendMessageW(m_mainEditor, EM_EXGETSEL, 0, (LPARAM)&cr);
    const long wordCp = cr.cpMin;
    const long wordEndCp = (std::max)(wordCp, (long)cr.cpMax);
    const long paraCp = ParagraphStartCp(wordCp);
    ITextDocument* tom = m_docs[m_activeDoc].tdoc;

    auto& memos = m_docs[m_activeDoc].memos;
    PushSideUndo();
    int targetIdx = -1;
    const long paraNum = (std::max)(1L, ParagraphNumberAtCp(paraCp));
    for (size_t i = 0; i < memos.size(); ++i) {
        if (memos[i].word == word && memos[i].cp == paraCp && memos[i].wordCp == wordCp) {
            targetIdx = (int)i;
            memos[i].wordCp = wordCp;
            memos[i].paraNum = paraNum;
            memos[i].anchor.Attach(tom, paraCp);
            memos[i].wordAnchor.Attach(tom, wordCp, wordEndCp);
            memos[i].expanded = true;
            break;
        }
    }
    if (targetIdx < 0) {
        MemoEntry me;
        me.cp = paraCp;
        me.wordCp = wordCp;
        me.paraNum = paraNum;
        me.word = word;
        me.expanded = true;
        me.anchor.Attach(tom, paraCp);
        me.wordAnchor.Attach(tom, wordCp, wordEndCp);
        memos.push_back(std::move(me));
    }

    std::stable_sort(memos.begin(), memos.end(), [](const MemoEntry& a, const MemoEntry& b) {
        if (a.cp != b.cp) return a.cp < b.cp;
        return a.wordCp < b.wordCp;
    });
    for (size_t i = 0; i < memos.size(); ++i) {
        if (memos[i].word == word && memos[i].cp == paraCp && memos[i].wordCp == wordCp) {
            targetIdx = (int)i;
            break;
        }
    }

    m_activeMemoEditIdx = targetIdx;
    m_loadedMemoEditIdx = -1;
    m_docs[m_activeDoc].modified = true;
    if (!m_memoPanel.IsVisible()) {
        for (auto& d : m_docs) d.showMemo = true;
        m_memoPanel.SetVisible(true);
    }
    RefreshMemoList();
    RefreshDocTabBar();
    LayoutAll();
    UpdateMemoHighlights();
    if (m_memoEdit && IsWindowVisible(m_memoEdit)) {
        SetFocus(m_memoEdit);
        SendMessageW(m_memoEdit, EM_SETSEL, 0, -1);
    }
}

// F9: 현재 문단을 책갈피로 추가. 이미 책갈피인 문단에서 다시 누르면 해제(토글).
void MainWindow::CmdAddTocHeading() {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size() || !m_mainEditor) return;
    DocumentData& doc = m_docs[m_activeDoc];
    if (!doc.tdoc) return;
    SyncAnchors(false);

    CHARRANGE cr = {};
    SendMessageW(m_mainEditor, EM_EXGETSEL, 0, (LPARAM)&cr);
    const long ps = ParagraphStartCp(cr.cpMin);

    auto& tocs = doc.tocEntries;
    PushSideUndo();
    auto it = std::find_if(tocs.begin(), tocs.end(), [&](const TocEntry& e) { return e.cp == ps; });
    if (it != tocs.end()) {
        tocs.erase(it);
    } else {
        std::wstring heading = ParagraphTextAtCp(ps);
        if (heading.empty()) heading = Tr(L"(빈 줄)");
        TocEntry te;
        te.cp = ps;
        te.paraNum = (std::max)(1L, ParagraphNumberAtCp(ps));
        te.title = heading;
        te.anchor.Attach(doc.tdoc, ps);
        tocs.push_back(std::move(te));
        std::stable_sort(tocs.begin(), tocs.end(), [](const TocEntry& a, const TocEntry& b) { return a.cp < b.cp; });
    }

    doc.modified = true;
    RefreshTocList();
    RefreshDocTabBar();
    LayoutAll();
}

void MainWindow::ShowBookmarkMenu(const RECT& btnRect) {
    HMENU hMenu = CreatePopupMenu();
    AppendMenuW(hMenu, MF_STRING, IDM_BM_EXPAND_ALL, Tr(L"모두 펼치기"));
    AppendMenuW(hMenu, MF_STRING, IDM_BM_COLLAPSE_ALL, Tr(L"모두 접기"));
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING | (m_settings.bookmarkShowLineNum ? MF_CHECKED : 0),
        IDM_BM_TOGGLE_LINENUM, Tr(L"행 번호 표시"));
    AppendMenuW(hMenu, MF_STRING | (m_settings.bookmarkHighlightCurrent ? MF_CHECKED : 0),
        IDM_BM_TOGGLE_HIGHLIGHT, Tr(L"현재 위치 강조"));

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
                    long nextLn = (i + 1 < tocs.size()) ? tocs[i + 1].cp : LONG_MAX;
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
    AppendMenuW(hMenu, MF_STRING, IDM_MEMO_EXPAND_ALL, Tr(L"모두 펼치기"));
    AppendMenuW(hMenu, MF_STRING, IDM_MEMO_COLLAPSE_ALL, Tr(L"모두 접기"));
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING | (m_settings.memoShowLineNum ? MF_CHECKED : 0),
        IDM_MEMO_TOGGLE_LINENUM, Tr(L"행 번호 표시"));
    AppendMenuW(hMenu, MF_STRING | (m_settings.memoSyncScroll ? MF_CHECKED : 0),
        IDM_MEMO_TOGGLE_SYNCSCROLL, Tr(L"본문과 함께 스크롤"));
    AppendMenuW(hMenu, MF_STRING | (m_settings.memoHighlightText ? MF_CHECKED : 0),
        IDM_MEMO_TOGGLE_HIGHLIGHT, Tr(L"본문의 메모 강조"));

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
    int lineH = (std::max)(14, (int)(m_settings.defaultFontSize * 1.6 * m_dpi / 96.0));
    int pageLines = (std::max)(1, (int)((edRc.bottom - edRc.top) / lineH));
    long firstCp = (long)SendMessageW(m_mainEditor, EM_LINEINDEX, firstVis, 0);
    long lastCp = (long)SendMessageW(m_mainEditor, EM_LINEINDEX, firstVis + pageLines + 1, 0);
    if (lastCp < 0) lastCp = LONG_MAX;

    // Pick the topmost memo visible in the current viewport
    int bestMemoIdx = -1;
    long bestCp = LONG_MAX;
    for (size_t i = 0; i < memos.size(); ++i) {
        long c = memos[i].cp;
        if (c >= firstCp && c < lastCp && c < bestCp) {
            bestCp = c;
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

void MainWindow::SyncTocScrollbar() {
    if (!m_tocList || !m_tocScroll.GetHwnd()) return;
    ShowScrollBar(m_tocList, SB_VERT, FALSE);
    int count = (int)SendMessageW(m_tocList, LB_GETCOUNT, 0, 0);
    int topIdx = (int)SendMessageW(m_tocList, LB_GETTOPINDEX, 0, 0);
    int totalH = 0, topPx = 0;
    for (int i = 0; i < count; ++i) {
        int ih = (int)SendMessageW(m_tocList, LB_GETITEMHEIGHT, i, 0);
        if (ih <= 0) ih = Sc(24);
        if (i < topIdx) topPx += ih;
        totalH += ih;
    }
    RECT rc = {};
    GetClientRect(m_tocList, &rc);
    int visH = (std::max)(1, (int)(rc.bottom - rc.top));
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
        if (ih <= 0) ih = Sc(24);
        if (i < topIdx) topPx += ih;
        totalH += ih;
    }
    RECT rc = {};
    GetClientRect(m_memoList, &rc);
    int visH = (std::max)(1, (int)(rc.bottom - rc.top));
    m_memoScroll.SetScrollInfo(totalH, visH, topPx);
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
                if (pt.x < Sc(22) && pt.y < itemRc.top + Sc(24)) {
                    tocs[idx].expanded = !tocs[idx].expanded;
                    if (tocs[idx].expanded) {
                        long nextLn = (idx + 1 < (int)tocs.size()) ? tocs[idx + 1].cp : LONG_MAX;
                        self->UpdateTocPreview(tocs[idx], nextLn);
                    }
                    self->RefreshTocList();
                    return 0;
                }
                if (pt.y < itemRc.top + Sc(24)) {
                    const long targetCp = self->EntryCp(tocs[idx].anchor, tocs[idx].cp);
                    self->JumpToCp(targetCp, true);
                    SendMessageW(hwnd, LB_SETCURSEL, (WPARAM)-1, 0);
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
                    AppendMenuW(hMenu, MF_STRING, IDM_TOC_DELETE, Tr(L"삭제"));
                    AppendMenuW(hMenu, MF_STRING, IDM_TOC_SELECT_RANGE, Tr(L"영역 선택"));
                    POINT spt = pt;
                    ClientToScreen(hwnd, &spt);
                    int cmd = TrackPopupMenu(hMenu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD,
                        spt.x, spt.y, 0, self->m_hwnd, nullptr);
                    DestroyMenu(hMenu);
                    if (cmd == IDM_TOC_SELECT_RANGE) {
                        long startChar = self->EntryCp(tocs[idx].anchor, tocs[idx].cp);
                        long endChar = -1;
                        if (idx + 1 < (int)tocs.size()) {
                            endChar = self->EntryCp(tocs[idx + 1].anchor, tocs[idx + 1].cp);
                        } else {
                            endChar = GetWindowTextLengthW(self->m_mainEditor);
                        }
                        if (startChar >= 0) {
                            CHARRANGE cr = { startChar, (std::max)(startChar, endChar) };
                            SendMessageW(self->m_mainEditor, EM_EXSETSEL, 0, (LPARAM)&cr);
                            int startLine = (int)SendMessageW(self->m_mainEditor, EM_EXLINEFROMCHAR, 0, startChar);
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
        int newTop = (std::max)(0, (std::min)((std::max)(0, count - 1), top + step));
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
                if (pt.x < Sc(22) && pt.y < itemRc.top + Sc(24)) {
                    self->CommitMemoEdit();
                    memos[idx].expanded = !memos[idx].expanded;
                    self->m_activeMemoEditIdx = memos[idx].expanded ? idx : -1;
                    self->RefreshMemoList();
                    if (memos[idx].expanded && self->m_memoEdit && IsWindowVisible(self->m_memoEdit)) {
                        SetFocus(self->m_memoEdit);
                    }
                    return 0;
                }
                if (memos[idx].expanded && pt.y >= itemRc.top + Sc(24)) {
                    self->CommitMemoEdit();
                    self->m_activeMemoEditIdx = idx;
                    self->PositionMemoEdit();
                    if (self->m_memoEdit && IsWindowVisible(self->m_memoEdit)) {
                        SetFocus(self->m_memoEdit);
                    }
                    return 0;
                }
                if (pt.y < itemRc.top + Sc(24)) {
                    SendMessageW(hwnd, LB_SETCURSEL, idx, 0);
                    self->JumpToCp(self->EntryCp(memos[idx].anchor, memos[idx].cp));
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
                AppendMenuW(hMenu, MF_STRING, IDM_MEMO_DELETE, Tr(L"삭제"));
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
        int newTop = (std::max)(0, (std::min)((std::max)(0, count - 1), top + step));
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
                        JumpToCp(EntryCp(tocs[idx].anchor, tocs[idx].cp), false);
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
