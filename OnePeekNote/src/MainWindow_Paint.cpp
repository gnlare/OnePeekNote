#include "MainWindowInternal.h"

void MainWindow::PaintMemoOverlay(HDC hdc) {
    if (!m_mainEditor || !m_settings.memoHighlightText) return;
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    const auto& memos = m_docs[m_activeDoc].memos;
    if (memos.empty()) return;

    RECT rc = {};
    GetClientRect(m_mainEditor, &rc);
    ITextDocument* tom = m_docs[m_activeDoc].tdoc;
    int firstVis = (int)SendMessageW(m_mainEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
    long firstCp = (long)SendMessageW(m_mainEditor, EM_LINEINDEX, firstVis, 0);
    POINTL bottomPt = { rc.right, rc.bottom - 1 };
    long lastCp = (long)SendMessageW(m_mainEditor, EM_CHARFROMPOS, 0, (LPARAM)&bottomPt);   // RichEdit 는 POINTL 포인터를 받는다
    long docLen = TextLengthOf(m_mainEditor);
    if (lastCp < firstCp || lastCp > docLen) lastCp = docLen;

    HPEN bracketPen = CreatePen(PS_SOLID, 2, RGB(234, 179, 8));
    HPEN oldPen = (HPEN)SelectObject(hdc, bracketPen);

    for (const auto& m : memos) {
        if (m.word.empty() || m.word == L"(메모)" || m.word == L"(memo)") continue;
        long ps = EntryCp(m.anchor, m.cp);
        if (ps > lastCp) continue;                       // 화면 아래
        long pe = ParaEndOf(tom, ps);
        if (pe < firstCp) continue;                      // 화면 위

        long wStart = m.wordCp;
        long wEnd = wStart + (long)m.word.size();
        if (m.wordAnchor.Valid()) {
            long as = 0, ae = 0;
            if (m.wordAnchor.GetRange(as, ae)) {
                wStart = as;
                wEnd = (ae > as) ? ae : (as + (long)m.word.size());
            }
        }
        if (wStart < ps) {
            wStart = ps;
            wEnd = wStart + (long)m.word.size();
        }
        if (wEnd > docLen || wEnd <= wStart) continue;
        if (wEnd < firstCp || wStart > lastCp) continue;

        // 실제 문서의 해당 위치 텍스트가 메모 단어와 일치하는지 확인 (단어가 지워졌거나 변형된 경우 오표시 방지)
        int wordLen = (int)(wEnd - wStart);
        if (wordLen != (int)m.word.size() || wordLen > 256) continue;
        std::wstring actual(wordLen + 1, 0);
        TEXTRANGEW tr = { { wStart, wEnd }, &actual[0] };
        LRESULT got = SendMessageW(m_mainEditor, EM_GETTEXTRANGE, 0, (LPARAM)&tr);
        actual.resize(std::max<int>(0, (int)got));
        if (actual != m.word) continue;

        POINTL pt1 = { -1, -1 }, pt2 = { -1, -1 };
        SendMessageW(m_mainEditor, EM_POSFROMCHAR, (WPARAM)&pt1, wStart);
        SendMessageW(m_mainEditor, EM_POSFROMCHAR, (WPARAM)&pt2, wEnd);

        // 단어가 줄 끝에 걸려 wEnd의 y좌표가 다음 줄로 넘어간 경우, 마지막 글자(wEnd - 1)의 우측 끝으로 보정
        if (pt1.y >= 0 && pt2.y != pt1.y && wEnd > wStart) {
            POINTL ptLast = { -1, -1 };
            SendMessageW(m_mainEditor, EM_POSFROMCHAR, (WPARAM)&ptLast, wEnd - 1);
            if (ptLast.y == pt1.y && ptLast.x >= pt1.x) {
                int charW = (wEnd - 1 > wStart)
                    ? (std::max)(4, (int)((ptLast.x - pt1.x) / (wEnd - 1 - wStart)))
                    : 8;
                pt2.x = ptLast.x + charW;
                pt2.y = ptLast.y;
            }
        }

        if (pt1.y < 0 || pt1.y >= rc.bottom) continue;
        if (pt2.y == pt1.y && pt2.x > pt1.x && pt2.x > rc.left && pt1.x < rc.right) {
            int rx = pt2.x + 2;
            int ry = pt1.y + 3;
            MoveToEx(hdc, rx - 6, ry, nullptr);
            LineTo(hdc, rx, ry);
            LineTo(hdc, rx, ry + 6);
        }
    }

    SelectObject(hdc, oldPen);
    DeleteObject(bracketPen);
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
    int h = (std::max)(1, (int)(rc.bottom - rc.top));
    int totalLines = (std::max)(1, (int)SendMessageW(m_mainEditor, EM_GETLINECOUNT, 0, 0));

    RECT edRc = {};
    GetClientRect(m_mainEditor, &edRc);
    int lineH = (std::max)(14, (int)(m_settings.defaultFontSize * 1.6));
    int pageLines = (std::max)(1, (int)((edRc.bottom - edRc.top) / lineH));

    int linePitch = 2;
    int maxVisLines = (std::max)(1, h / linePitch);
    int targetLine = 0;
    if (totalLines <= maxVisLines) {
        targetLine = y / linePitch;
    } else {
        targetLine = (int)((double)y / h * totalLines);
    }
    int desiredTop = (std::max)(0, (std::min)((std::max)(0, totalLines - pageLines), targetLine - pageLines / 2));
    int firstVis = (int)SendMessageW(m_mainEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
    if (desiredTop != firstVis) {
        SendMessageW(m_mainEditor, EM_LINESCROLL, 0, desiredTop - firstVis);
        SyncMainScrollbar();
        if (m_settings.showLineNumbers && m_lineNumGutter) InvalidateRect(m_lineNumGutter, nullptr, FALSE);
        InvalidateRect(m_minimapWnd, nullptr, FALSE);
    }
}

void MainWindow::InvalidateMinimapCache() {
    m_mapDirty = true;
    if (m_minimapWnd && IsWindowVisible(m_minimapWnd)) InvalidateRect(m_minimapWnd, nullptr, FALSE);
}

// 본문 막대 이미지는 문서가 바뀌었을 때만 다시 만들고, 스크롤 중에는 캐시 + 뷰포트 상자만 그린다.
void MainWindow::PaintMinimap(HDC hdc) {
    if (!m_minimapWnd || !m_mainEditor) return;
    RECT rc = {};
    GetClientRect(m_minimapWnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    ThemeColors c = GetThemeColors(m_settings.theme);
    int totalLines = (std::max)(1, (int)SendMessageW(m_mainEditor, EM_GETLINECOUNT, 0, 0));
    const int pitch = 2;
    double scale = (totalLines * pitch > h) ? ((double)h / (totalLines * pitch)) : 1.0;

    if (m_mapDirty || !m_mapCache || m_mapCacheW != w || m_mapCacheH != h) {
        if (m_mapCache) { DeleteObject(m_mapCache); m_mapCache = nullptr; }
        m_mapCache = CreateCompatibleBitmap(hdc, w, h);
        HDC cdc = CreateCompatibleDC(hdc);
        HBITMAP oldC = (HBITMAP)SelectObject(cdc, m_mapCache);

        HBRUSH bg = CreateSolidBrush(c.bgEditor);
        FillRect(cdc, &rc, bg);
        DeleteObject(bg);
        HPEN borderPen = CreatePen(PS_SOLID, 1, c.border);
        HPEN oldPen = (HPEN)SelectObject(cdc, borderPen);
        MoveToEx(cdc, 0, 0, nullptr);
        LineTo(cdc, 0, h);
        SelectObject(cdc, oldPen);
        DeleteObject(borderPen);

        HBRUSH lineBr = CreateSolidBrush(c.textSecondary);
        int step = (std::max)(1, (int)std::ceil(1.0 / scale));
        for (int ln = 0; ln < totalLines; ln += step) {
            int y = (int)(ln * pitch * scale);
            if (y >= h) break;
            int len = (int)SendMessageW(m_mainEditor, EM_LINELENGTH,
                SendMessageW(m_mainEditor, EM_LINEINDEX, ln, 0), 0);
            if (len <= 0) continue;
            int barW = (std::max)(4, (std::min)(w - 10, len * 2));
            RECT lr = { 5, y, 5 + barW, (std::min)(h, y + 1) };
            FillRect(cdc, &lr, lineBr);
        }
        DeleteObject(lineBr);
        SelectObject(cdc, oldC);
        DeleteDC(cdc);
        m_mapCacheW = w;
        m_mapCacheH = h;
        m_mapDirty = false;
    }

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, bmp);
    {
        HDC cdc = CreateCompatibleDC(hdc);
        HBITMAP oldC = (HBITMAP)SelectObject(cdc, m_mapCache);
        BitBlt(memDC, 0, 0, w, h, cdc, 0, 0, SRCCOPY);
        SelectObject(cdc, oldC);
        DeleteDC(cdc);
    }

    // 책갈피 표시 (문단 위치 → 화면 줄 → 미니맵 y)
    if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
        HBRUSH markBr = CreateSolidBrush(c.accent);
        for (const auto& t : m_docs[m_activeDoc].tocEntries) {
            int ln = (int)SendMessageW(m_mainEditor, EM_EXLINEFROMCHAR, 0, EntryCp(t.anchor, t.cp));
            int y = (int)(ln * pitch * scale);
            if (y >= h) continue;
            RECT mr = { 3, y, (std::min)(w - 3, 3 + 18), (std::min)(h, y + 2) };
            FillRect(memDC, &mr, markBr);
        }
        DeleteObject(markBr);
    }

    // 현재 보이는 범위 상자
    int firstVis = (int)SendMessageW(m_mainEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
    RECT edRc = {};
    GetClientRect(m_mainEditor, &edRc);
    int lineH = (std::max)(14, (int)(m_settings.defaultFontSize * 1.6 * m_dpi / 96.0));
    int pageLines = (std::max)(1, (int)((edRc.bottom - edRc.top) / lineH));
    int vpTop = (int)(firstVis * pitch * scale);
    int vpBot = (std::max)(vpTop + 8, (int)((firstVis + pageLines) * pitch * scale));
    vpBot = (std::min)(h, vpBot);
    HPEN vpPen = CreatePen(PS_SOLID, 1, c.accent);
    HPEN oldPen = (HPEN)SelectObject(memDC, vpPen);
    HBRUSH oldBr = (HBRUSH)SelectObject(memDC, GetStockObject(NULL_BRUSH));
    Rectangle(memDC, 1, vpTop, w, vpBot);
    SelectObject(memDC, oldBr);
    SelectObject(memDC, oldPen);
    DeleteObject(vpPen);

    BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDC);
}

int MainWindow::ComputeGutterIconWidth() const {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return 0;
    const auto& doc = m_docs[m_activeDoc];
    if (doc.tocEntries.empty() && doc.memos.empty()) return 0;
    std::unordered_set<long> tocCps;
    for (const auto& t : doc.tocEntries) tocCps.insert(t.cp);
    for (const auto& m : doc.memos) {
        if (tocCps.count(m.cp)) return Sc(22);   // 같은 문단에 책갈피와 메모가 함께 있으면 아이콘 2개 폭
    }
    return Sc(12);
}

int MainWindow::ComputeLineGutterWidth() const {
    int totalLines = m_mainEditor ? (int)SendMessageW(m_mainEditor, EM_GETLINECOUNT, 0, 0) : 1;
    int digits = std::max<int>(3, (int)std::to_wstring((std::max)(1, totalLines)).size());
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
    int digits = std::max<int>(3, (int)std::to_wstring((std::max)(1, totalLines)).size());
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
        ? RGB(190, 190, 190)
        : RGB(100, 100, 100);
    SetTextColor(memDC, lineNumCol);

    // 번호는 "Enter 로 나뉜 문단" 기준이다. 자동 줄바꿈된 이어지는 줄에는 번호를 붙이지 않는다.
    int firstLine = (int)SendMessageW(m_mainEditor, EM_GETFIRSTVISIBLELINE, 0, 0);
    int prevY = -1000;
    int defaultLineH = (std::max)(16, (int)std::lround(m_settings.defaultFontSize * m_dpi / 72.0 * 1.25));

    struct VisLine { long cp; int y; int h; };
    std::vector<VisLine> vis;
    for (int line = firstLine; line < totalLines; ++line) {
        long cp = (long)SendMessageW(m_mainEditor, EM_LINEINDEX, line, 0);
        if (cp < 0) break;
        POINTL pt = {};
        SendMessageW(m_mainEditor, EM_POSFROMCHAR, (WPARAM)&pt, cp);
        if (pt.y >= h) break;
        if (pt.y == prevY) continue;
        prevY = pt.y;
        vis.push_back({ cp, pt.y, defaultLineH });
    }
    for (size_t i = 0; i + 1 < vis.size(); ++i) {
        if (vis[i + 1].y > vis[i].y) vis[i].h = vis[i + 1].y - vis[i].y;
    }

    if (!vis.empty()) {
        ITextDocument* tom = (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) ? m_docs[m_activeDoc].tdoc : nullptr;

        // 보이는 범위의 텍스트를 한 번에 읽어 문단 시작(앞 글자가 \r)인지 판정
        long baseCp = (std::max)(0L, vis.front().cp - 1);
        long endCp = vis.back().cp + 1;
        std::wstring txt;
        if (endCp > baseCp && endCp - baseCp < (1 << 16)) {
            txt.assign((size_t)(endCp - baseCp) + 1, L'\0');
            TEXTRANGEW tr = {};
            tr.chrg.cpMin = baseCp;
            tr.chrg.cpMax = endCp;
            tr.lpstrText = &txt[0];
            LRESULT got = SendMessageW(m_mainEditor, EM_GETTEXTRANGE, 0, (LPARAM)&tr);
            txt.resize((size_t)std::max<LRESULT>(0, got));
        }
        auto isParaStart = [&](long cp) -> bool {
            if (cp <= 0) return true;
            size_t k = (size_t)(cp - 1 - baseCp);
            if (txt.empty()) return true;        // 판정 불가 시 번호를 모두 표시
            return k < txt.size() && txt[k] == L'\r';
        };

        std::unordered_set<long> bmSet, memoSet;
        if (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
            for (const auto& t : m_docs[m_activeDoc].tocEntries) bmSet.insert(EntryCp(t.anchor, t.cp));
            for (const auto& m : m_docs[m_activeDoc].memos) memoSet.insert(EntryCp(m.anchor, m.cp));
        }

        HPEN bmPen = CreatePen(PS_SOLID, 1, c.accent);
        HBRUSH bmBr = CreateSolidBrush(c.accent);
        COLORREF memoCol = RGB(234, 179, 8);
        HPEN mPen = CreatePen(PS_SOLID, 1, memoCol);
        HBRUSH mBr = CreateSolidBrush(memoCol);

        long cur = 0;
        if (!m_anchorSyncPending && m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) {
            const auto& doc = m_docs[m_activeDoc];
            auto itT = std::lower_bound(doc.tocEntries.begin(), doc.tocEntries.end(), vis.front().cp,
                [](const TocEntry& a, long cp) { return a.cp < cp; });
            if (itT != doc.tocEntries.end() && itT->cp == vis.front().cp && itT->paraNum > 0) {
                cur = itT->paraNum;
            } else {
                auto itM = std::lower_bound(doc.memos.begin(), doc.memos.end(), vis.front().cp,
                    [](const MemoEntry& a, long cp) { return a.cp < cp; });
                if (itM != doc.memos.end() && itM->cp == vis.front().cp && itM->paraNum > 0) {
                    cur = itM->paraNum;
                }
            }
        }
        if (cur <= 0) cur = ParaNumberOf(tom, vis.front().cp);
        if (cur <= 0) cur = 1;
        if (isParaStart(vis.front().cp)) --cur;      // 첫 문단 시작이면 아래 루프에서 +1 되어 cur 가 된다

        for (const auto& vl : vis) {
            const bool paraStart = isParaStart(vl.cp);
            if (paraStart) ++cur;
            if (vl.y + vl.h < 0) continue;

            const bool hasBm = bmSet.count(vl.cp) != 0;
            const bool hasMemo = memoSet.count(vl.cp) != 0;
            int iconX = 3;
            int iconCy = vl.y + vl.h / 2;
            if (hasBm) {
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
                iconX += 10;
            }
            if (hasMemo) {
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
            }

            if (paraStart) {
                std::wstring num = std::to_wstring(cur);
                int textY = vl.y + (vl.h - digitH) / 2 - tm.tmInternalLeading;
                RECT nr = { 2, textY, w - 6, textY + tm.tmHeight };
                DrawTextW(memDC, num.c_str(), -1, &nr, DT_RIGHT | DT_TOP | DT_SINGLELINE);
            }
        }
        DeleteObject(bmBr); DeleteObject(bmPen);
        DeleteObject(mBr); DeleteObject(mPen);
    }

    SelectObject(memDC, oldFont);
    BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDC);
}
