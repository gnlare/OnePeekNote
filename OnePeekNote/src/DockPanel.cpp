#include "DockPanel.h"
#include <windowsx.h>

static const wchar_t* kDockPanelClass = L"OnePeekNoteDockPanel";

bool DockPanel::Create(HWND hMainOwner, HINSTANCE hInst, const std::wstring& title, DockSide initialSide, int defaultWidth) {
    m_mainOwner = hMainOwner;
    m_title = title;
    m_side = initialSide;
    m_dockWidth = defaultWidth;

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kDockPanelClass;
    wc.style = CS_HREDRAW | CS_VREDRAW;
    RegisterClassExW(&wc);

    m_font = CreateFontW(-Sc(13), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, L"맑은 고딕");

    DWORD style = (m_side == DockSide::Floating)
        ? (WS_POPUP | WS_THICKFRAME | WS_CLIPCHILDREN | (m_visible ? WS_VISIBLE : 0))
        : (WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS | (m_visible ? WS_VISIBLE : 0));

    m_hwnd = CreateWindowExW(
        (m_side == DockSide::Floating) ? WS_EX_TOOLWINDOW : 0,
        kDockPanelClass, m_title.c_str(), style,
        0, 0, m_dockWidth, 400,
        m_mainOwner, nullptr, hInst, this);

    return m_hwnd != nullptr;
}

void DockPanel::SetChildContent(HWND hChild) {
    m_child = hChild;
    if (m_child) {
        SetParent(m_child, m_hwnd);
        UpdateChildLayout();
    }
}

void DockPanel::SetVisible(bool visible) {
    m_visible = visible;
    if (m_hwnd) {
        ShowWindow(m_hwnd, visible ? SW_SHOW : SW_HIDE);
    }
    if (onLayoutChanged) onLayoutChanged();
}

void DockPanel::SetTheme(AppTheme theme) {
    m_theme = theme;
    if (m_hwnd) {
        ApplyWindowDarkTitleBar(m_hwnd, theme);
        InvalidateRect(m_hwnd, nullptr, TRUE);
    }
}

void DockPanel::SetDockSide(DockSide side, const RECT* floatRect) {
    if (m_side == side && side != DockSide::Floating) return;
    m_side = side;

    if (side == DockSide::Floating) {
        SetParent(m_hwnd, nullptr);
        SetWindowLongPtrW(m_hwnd, GWL_STYLE, WS_POPUP | WS_THICKFRAME | WS_CLIPCHILDREN | (m_visible ? WS_VISIBLE : 0));
        SetWindowLongPtrW(m_hwnd, GWL_EXSTYLE, WS_EX_TOOLWINDOW);
        SetWindowLongPtrW(m_hwnd, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(m_mainOwner));
        RECT rc = { 200, 150, 200 + m_dockWidth + 40, 600 };
        if (floatRect) rc = *floatRect;
        SetWindowPos(m_hwnd, HWND_TOP, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top,
            SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    } else {
        SetParent(m_hwnd, m_mainOwner);
        SetWindowLongPtrW(m_hwnd, GWL_STYLE, WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS | (m_visible ? WS_VISIBLE : 0));
        SetWindowLongPtrW(m_hwnd, GWL_EXSTYLE, 0);
        SetWindowPos(m_hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
    UpdateChildLayout();
    InvalidateRect(m_hwnd, nullptr, TRUE);
    if (onLayoutChanged) onLayoutChanged();
}

void DockPanel::LayoutDocked(const RECT& rc) {
    if (!m_hwnd || m_side == DockSide::Floating) return;
    MoveWindow(m_hwnd, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top, TRUE);
    UpdateChildLayout();
}

RECT DockPanel::GetContentRect() const {
    RECT rc = {};
    if (m_hwnd) GetClientRect(m_hwnd, &rc);
    rc.top += m_headerHeight + m_topReserved;
    if (m_side == DockSide::Left && rc.right > rc.left + Sc(5)) rc.right -= Sc(5);
    else if (m_side == DockSide::Right && rc.right > rc.left + Sc(5)) rc.left += Sc(5);
    return rc;
}

void DockPanel::SetSearchVisible(bool visible) {
    m_topReserved = visible ? Sc(28) : 0;
    if (m_searchChild) {
        ShowWindow(m_searchChild, visible ? SW_SHOW : SW_HIDE);
    }
    UpdateChildLayout();
    if (m_hwnd) InvalidateRect(m_hwnd, nullptr, FALSE);
}

void DockPanel::UpdateChildLayout() {
    if (!m_hwnd) return;
    RECT rc = {};
    GetClientRect(m_hwnd, &rc);
    int w = rc.right - rc.left;
    m_btnClose = { w - Sc(24), Sc(4), w - Sc(4), m_headerHeight - Sc(4) };
    m_btnDockToggle = { w - Sc(48), Sc(4), w - Sc(28), m_headerHeight - Sc(4) };
    int nextRight = w - 52;
    if (m_showMenuBtn) {
        m_btnMenu = { nextRight - Sc(20), Sc(4), nextRight, m_headerHeight - Sc(4) };
        nextRight -= Sc(24);
    } else {
        m_btnMenu = {};
    }
    if (m_showFindBtn) {
        m_btnFind = { nextRight - Sc(20), Sc(4), nextRight, m_headerHeight - Sc(4) };
        nextRight -= Sc(24);
    } else {
        m_btnFind = {};
    }
    if (m_showAddBtn) {
        m_btnAdd = { nextRight - Sc(20), Sc(4), nextRight, m_headerHeight - Sc(4) };
        nextRight -= Sc(24);
    } else {
        m_btnAdd = {};
    }
    m_titleRight = nextRight;

    if (m_searchChild && m_topReserved > 0) {
        int sx = (m_side == DockSide::Right) ? Sc(9) : Sc(4);
        int sr = (m_side == DockSide::Left) ? (w - Sc(9)) : (w - Sc(4));
        MoveWindow(m_searchChild, sx, m_headerHeight + Sc(3), std::max(Sc(40), sr - sx), Sc(22), TRUE);
    }

    if (m_child) {
        RECT cr = GetContentRect();
        MoveWindow(m_child, cr.left, cr.top, cr.right - cr.left, cr.bottom - cr.top, TRUE);
    }
}

void DockPanel::PaintHeader(HDC hdc) {
    RECT rc = {};
    GetClientRect(m_hwnd, &rc);
    ThemeColors c = GetThemeColors(m_theme);

    RECT hdr = { 0, 0, rc.right, m_headerHeight };
    HBRUSH hb = CreateSolidBrush(c.bgPanelHeader);
    FillRect(hdc, &hdr, hb);
    DeleteObject(hb);

    // Bottom border of header + panel border
    HPEN pen = CreatePen(PS_SOLID, 1, c.border);
    HPEN oldPen = (HPEN)SelectObject(hdc, pen);
    MoveToEx(hdc, 0, m_headerHeight - 1, nullptr);
    LineTo(hdc, rc.right, m_headerHeight - 1);

    HFONT oldF = (HFONT)SelectObject(hdc, m_font);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, c.textPrimary);

    int titleLeft = Sc(8);
    if (m_iconType != DockIconType::None) {
        int icx = Sc(14);
        int icy = m_headerHeight / 2;
        if (m_iconType == DockIconType::Bookmark) {
            HPEN p = CreatePen(PS_SOLID, 1, c.accent);
            HBRUSH b = CreateSolidBrush(c.accent);
            HPEN oldP2 = (HPEN)SelectObject(hdc, p);
            HBRUSH oldB2 = (HBRUSH)SelectObject(hdc, b);
            POINT pts[] = {
                { icx - 4, icy - 5 }, { icx + 4, icy - 5 }, { icx + 4, icy + 6 },
                { icx, icy + 2 }, { icx - 4, icy + 6 }
            };
            Polygon(hdc, pts, 5);
            SelectObject(hdc, oldB2);
            SelectObject(hdc, oldP2);
            DeleteObject(b);
            DeleteObject(p);
        } else if (m_iconType == DockIconType::Reference) {
            HPEN p = CreatePen(PS_SOLID, 1, c.textPrimary);
            HPEN oldP2 = (HPEN)SelectObject(hdc, p);
            HBRUSH oldB2 = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
            Rectangle(hdc, icx - 5, icy - 5, icx + 6, icy + 6);
            MoveToEx(hdc, icx + 1, icy - 5, nullptr);
            LineTo(hdc, icx + 1, icy + 6);
            SelectObject(hdc, oldB2);
            SelectObject(hdc, oldP2);
            DeleteObject(p);
        } else if (m_iconType == DockIconType::Memo) {
            COLORREF memoCol = RGB(234, 179, 8);
            HPEN p = CreatePen(PS_SOLID, 1, memoCol);
            HBRUSH b = CreateSolidBrush(memoCol);
            HPEN oldP2 = (HPEN)SelectObject(hdc, p);
            HBRUSH oldB2 = (HBRUSH)SelectObject(hdc, b);
            POINT bodyPts[] = {
                { icx - 5, icy - 5 }, { icx + 5, icy - 5 }, { icx + 5, icy + 2 },
                { icx + 2, icy + 2 }, { icx + 2, icy + 5 }, { icx - 5, icy + 5 }
            };
            Polygon(hdc, bodyPts, 6);
            MoveToEx(hdc, icx + 2, icy + 5, nullptr);
            LineTo(hdc, icx + 5, icy + 2);
            SelectObject(hdc, oldB2);
            SelectObject(hdc, oldP2);
            DeleteObject(b);
            DeleteObject(p);
        }
        titleLeft = Sc(24);
    }

    int titleRight = (m_titleRight > titleLeft) ? m_titleRight : (m_btnDockToggle.left - Sc(4));
    RECT titleRc = { titleLeft, 0, titleRight, m_headerHeight };
    DrawTextW(hdc, m_title.c_str(), -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    // Flat vector Menu (...), Dock/Float toggle & Close icons
    HPEN iconPen = CreatePen(PS_SOLID, 1, c.textPrimary);
    HPEN oldIconPen = (HPEN)SelectObject(hdc, iconPen);
    HBRUSH oldIconBrush = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));

    if (m_showAddBtn) {
        int acx = (m_btnAdd.left + m_btnAdd.right) / 2;
        int acy = (m_btnAdd.top + m_btnAdd.bottom) / 2;
        MoveToEx(hdc, acx - 4, acy, nullptr);
        LineTo(hdc, acx + 5, acy);
        MoveToEx(hdc, acx, acy - 4, nullptr);
        LineTo(hdc, acx, acy + 5);
    }

    if (m_showFindBtn) {
        COLORREF fCol = (m_topReserved > 0) ? c.accent : c.textPrimary;
        HPEN fPen = CreatePen(PS_SOLID, 1, fCol);
        HPEN prevFP = (HPEN)SelectObject(hdc, fPen);
        int fcx = (m_btnFind.left + m_btnFind.right) / 2;
        int fcy = (m_btnFind.top + m_btnFind.bottom) / 2;
        Ellipse(hdc, fcx - 5, fcy - 5, fcx + 3, fcy + 3);
        MoveToEx(hdc, fcx + 2, fcy + 2, nullptr);
        LineTo(hdc, fcx + 6, fcy + 6);
        SelectObject(hdc, prevFP);
        DeleteObject(fPen);
    }

    if (m_showMenuBtn) {
        int mcx = (m_btnMenu.left + m_btnMenu.right) / 2;
        int mcy = (m_btnMenu.top + m_btnMenu.bottom) / 2;
        HBRUSH dotBr = CreateSolidBrush(c.textPrimary);
        HBRUSH prevB = (HBRUSH)SelectObject(hdc, dotBr);
        for (int dx = -4; dx <= 4; dx += 4) {
            Ellipse(hdc, mcx + dx - 1, mcy - 1, mcx + dx + 2, mcy + 2);
        }
        SelectObject(hdc, prevB);
        DeleteObject(dotBr);
    }

    int dcx = (m_btnDockToggle.left + m_btnDockToggle.right) / 2;
    int dcy = (m_btnDockToggle.top + m_btnDockToggle.bottom) / 2;
    if (m_side == DockSide::Floating) {
        Rectangle(hdc, dcx - 5, dcy - 4, dcx + 6, dcy + 5);
        MoveToEx(hdc, dcx - 1, dcy - 4, nullptr);
        LineTo(hdc, dcx - 1, dcy + 5);
    } else {
        Rectangle(hdc, dcx - 5, dcy - 3, dcx + 3, dcy + 5);
        MoveToEx(hdc, dcx - 2, dcy - 5, nullptr);
        LineTo(hdc, dcx + 5, dcy - 5);
        LineTo(hdc, dcx + 5, dcy + 2);
    }

    int ccx = (m_btnClose.left + m_btnClose.right) / 2;
    int ccy = (m_btnClose.top + m_btnClose.bottom) / 2;
    MoveToEx(hdc, ccx - 4, ccy - 4, nullptr);
    LineTo(hdc, ccx + 5, ccy + 5);
    MoveToEx(hdc, ccx + 4, ccy - 4, nullptr);
    LineTo(hdc, ccx - 5, ccy + 5);

    SelectObject(hdc, oldIconBrush);
    SelectObject(hdc, oldIconPen);
    DeleteObject(iconPen);

    SelectObject(hdc, oldF);
    SelectObject(hdc, oldPen);
    DeleteObject(pen);
}

LRESULT CALLBACK DockPanel::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    DockPanel* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = reinterpret_cast<DockPanel*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->m_hwnd = hwnd;
    } else {
        self = reinterpret_cast<DockPanel*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->HandleMessage(msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT DockPanel::HandleMessage(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_COMMAND:
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLOREDIT:
    case WM_MEASUREITEM:
    case WM_DRAWITEM:
        if (m_mainOwner) return SendMessageW(m_mainOwner, msg, wp, lp);
        break;
    case WM_SIZE:
        UpdateChildLayout();
        InvalidateRect(m_hwnd, nullptr, FALSE);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(m_hwnd, &ps);
        RECT rc = {};
        GetClientRect(m_hwnd, &rc);
        ThemeColors c = GetThemeColors(m_theme);
        HBRUSH bg = CreateSolidBrush(c.bgPanel);
        FillRect(hdc, &rc, bg);
        DeleteObject(bg);
        PaintHeader(hdc);
        if (m_side == DockSide::Left || m_side == DockSide::Right) {
            HPEN pen = CreatePen(PS_SOLID, 1, c.border);
            HPEN oldP = (HPEN)SelectObject(hdc, pen);
            int xLine = (m_side == DockSide::Left) ? (rc.right - 1) : 0;
            MoveToEx(hdc, xLine, 0, nullptr);
            LineTo(hdc, xLine, rc.bottom);
            SelectObject(hdc, oldP);
            DeleteObject(pen);
        }
        EndPaint(m_hwnd, &ps);
        return 0;
    }
    case WM_SETCURSOR: {
        if (LOWORD(lp) == HTCLIENT && m_side != DockSide::Floating) {
            POINT pt = {};
            GetCursorPos(&pt);
            ScreenToClient(m_hwnd, &pt);
            RECT rc = {};
            GetClientRect(m_hwnd, &rc);
            bool onEdge = (m_side == DockSide::Left && pt.x >= rc.right - Sc(5)) ||
                          (m_side == DockSide::Right && pt.x <= Sc(5));
            if (onEdge) {
                SetCursor(LoadCursorW(nullptr, IDC_SIZEWE));
                return TRUE;
            }
        }
        break;
    }
    case WM_LBUTTONDOWN: {
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        RECT rc = {};
        GetClientRect(m_hwnd, &rc);
        if (m_side != DockSide::Floating) {
            bool onEdge = (m_side == DockSide::Left && pt.x >= rc.right - Sc(5)) ||
                          (m_side == DockSide::Right && pt.x <= Sc(5));
            if (onEdge) {
                m_resizing = true;
                GetCursorPos(&m_dragStartScreen);
                m_resizeStartWidth = m_dockWidth;
                SetCapture(m_hwnd);
                return 0;
            }
        }
        if (m_showAddBtn && PtInRect(&m_btnAdd, pt)) {
            if (onAddRequested) onAddRequested();
            return 0;
        }
        if (m_showFindBtn && PtInRect(&m_btnFind, pt)) {
            if (onFindRequested) onFindRequested();
            return 0;
        }
        if (m_showMenuBtn && PtInRect(&m_btnMenu, pt)) {
            if (onMenuRequested) {
                RECT sr = m_btnMenu;
                MapWindowPoints(m_hwnd, nullptr, reinterpret_cast<LPPOINT>(&sr), 2);
                onMenuRequested(sr);
            }
            return 0;
        }
        if (PtInRect(&m_btnClose, pt)) {
            SetVisible(false);
            if (onCloseRequested) onCloseRequested();
            return 0;
        }
        if (PtInRect(&m_btnDockToggle, pt)) {
            if (m_side == DockSide::Floating) {
                // Re-dock to whichever side (left or right) the floating panel is closest to
                RECT wr = {}, fwr = {};
                GetWindowRect(m_mainOwner, &wr);
                GetWindowRect(m_hwnd, &fwr);
                int mainCx = (wr.left + wr.right) / 2;
                int floatCx = (fwr.left + fwr.right) / 2;
                POINT nearPt = {
                    (floatCx >= mainCx) ? (wr.right - 30) : (wr.left + 30),
                    (wr.top + wr.bottom) / 2
                };
                DockSide target = onDropCheck ? onDropCheck(nearPt, this) : ((floatCx >= mainCx) ? DockSide::Right : DockSide::Left);
                if (target == DockSide::Floating) target = (floatCx >= mainCx) ? DockSide::Right : DockSide::Left;
                SetDockSide(target);
            } else {
                RECT wr = {};
                GetWindowRect(m_hwnd, &wr);
                OffsetRect(&wr, 20, 20);
                SetDockSide(DockSide::Floating, &wr);
            }
            return 0;
        }
        if (pt.y < m_headerHeight) {
            m_dragging = true;
            GetCursorPos(&m_dragStartScreen);
            RECT wr = {};
            GetWindowRect(m_hwnd, &wr);
            m_dragOffset.x = m_dragStartScreen.x - wr.left;
            m_dragOffset.y = m_dragStartScreen.y - wr.top;
            SetCapture(m_hwnd);
            return 0;
        }
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (m_resizing) {
            POINT cur = {};
            GetCursorPos(&cur);
            int dx = cur.x - m_dragStartScreen.x;
            int newW = (m_side == DockSide::Left) ? (m_resizeStartWidth + dx) : (m_resizeStartWidth - dx);
            newW = (newW < 140) ? 140 : ((newW > 520) ? 520 : newW);
            if (newW != m_dockWidth) {
                m_dockWidth = newW;
                if (onLayoutChanged) onLayoutChanged();
            }
            return 0;
        }
        if (m_dragging) {
            POINT cur = {};
            GetCursorPos(&cur);
            if (m_side != DockSide::Floating) {
                if (abs(cur.x - m_dragStartScreen.x) > 12 || abs(cur.y - m_dragStartScreen.y) > 12) {
                    RECT wr = { cur.x - m_dragOffset.x, cur.y - m_dragOffset.y,
                                cur.x - m_dragOffset.x + m_dockWidth + 20, cur.y - m_dragOffset.y + 420 };
                    SetDockSide(DockSide::Floating, &wr);
                    SetCapture(m_hwnd);
                }
            } else {
                SetWindowPos(m_hwnd, nullptr, cur.x - m_dragOffset.x, cur.y - m_dragOffset.y,
                    0, 0, SWP_NOSIZE | SWP_NOZORDER);
                if (onDragMove) onDragMove(cur, this);
            }
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        if (m_resizing) {
            m_resizing = false;
            ReleaseCapture();
            return 0;
        }
        if (m_dragging) {
            m_dragging = false;
            ReleaseCapture();
            if (onDragEnd) onDragEnd();
            if (m_side == DockSide::Floating && onDropCheck) {
                POINT cur = {};
                GetCursorPos(&cur);
                DockSide target = onDropCheck(cur, this);
                if (target != DockSide::Floating) {
                    SetDockSide(target);
                }
            }
        }
        return 0;
    }
    case WM_DESTROY:
        if (m_font) { DeleteObject(m_font); m_font = nullptr; }
        return 0;
    }
    return DefWindowProcW(m_hwnd, msg, wp, lp);
}
