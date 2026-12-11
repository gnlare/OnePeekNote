#include "FindReplaceDialog.h"
#include "ui/UiI18n.h"

static const wchar_t* kFindDlgClass = L"OnePeekNoteFindReplacePopup";

enum {
    IDC_FR_FIND_EDIT = 3001,
    IDC_FR_REPLACE_EDIT = 3002,
    IDC_FR_BTN_FIND = 3003,
    IDC_FR_BTN_REPLACE = 3004,
    IDC_FR_BTN_REPLACE_ALL = 3005
};

bool FindReplaceDialog::Create(HWND hOwner, HINSTANCE hInst) {
    m_owner = hOwner;
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kFindDlgClass;
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClassExW(&wc);

    m_font = CreateFontW(-Sc(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, L"맑은 고딕");

    // Modeless owned popup window: user can freely drag it and continue editing the document
    m_hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_CONTROLPARENT,
        kFindDlgClass, Tr(L"찾기 및 바꾸기"),
        WS_POPUP | WS_CAPTION | WS_SYSMENU,
        Sc(240), Sc(180), Sc(490), Sc(138),
        hOwner, nullptr, hInst, this);

    if (!m_hwnd) return false;

    auto setF = [&](HWND h) { SendMessageW(h, WM_SETFONT, (WPARAM)m_font, TRUE); };

    // Top row: Find text + [찾기] button
    m_lblFind = CreateWindowExW(0, L"STATIC", Tr(L"찾기"),
        WS_CHILD | WS_VISIBLE, Sc(12), Sc(16), Sc(44), Sc(22), m_hwnd, nullptr, hInst, nullptr);
    m_editFind = CreateWindowExW(0, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
        Sc(62), Sc(16), Sc(240), Sc(21), m_hwnd, (HMENU)IDC_FR_FIND_EDIT, hInst, nullptr);
    m_btnFind = CreateWindowExW(0, L"BUTTON", Tr(L"찾기"),
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
        Sc(312), Sc(12), Sc(152), Sc(27), m_hwnd, (HMENU)IDC_FR_BTN_FIND, hInst, nullptr);

    // Bottom row: Replace text + [바꾸기] + [모두 바꾸기] buttons
    m_lblReplace = CreateWindowExW(0, L"STATIC", Tr(L"교체"),
        WS_CHILD | WS_VISIBLE, Sc(12), Sc(54), Sc(44), Sc(22), m_hwnd, nullptr, hInst, nullptr);
    m_editReplace = CreateWindowExW(0, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
        Sc(62), Sc(54), Sc(240), Sc(21), m_hwnd, (HMENU)IDC_FR_REPLACE_EDIT, hInst, nullptr);
    m_btnReplace = CreateWindowExW(0, L"BUTTON", Tr(L"바꾸기"),
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
        Sc(312), Sc(50), Sc(72), Sc(27), m_hwnd, (HMENU)IDC_FR_BTN_REPLACE, hInst, nullptr);
    m_btnReplaceAll = CreateWindowExW(0, L"BUTTON", Tr(L"모두 바꾸기"),
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
        Sc(388), Sc(50), Sc(76), Sc(27), m_hwnd, (HMENU)IDC_FR_BTN_REPLACE_ALL, hInst, nullptr);

    setF(m_lblFind); setF(m_editFind); setF(m_btnFind);
    setF(m_lblReplace);  setF(m_editReplace); setF(m_btnReplace); setF(m_btnReplaceAll);
    AttachFlatButtonHover(m_btnFind);
    AttachFlatButtonHover(m_btnReplace);
    AttachFlatButtonHover(m_btnReplaceAll);

    SetTheme(m_theme);
    return true;
}

void FindReplaceDialog::Show(bool focusReplace) {
    if (!m_hwnd) return;
    if (m_owner && IsWindow(m_owner)) {
        RECT pr = {}, mr = {};
        GetWindowRect(m_owner, &pr);
        GetWindowRect(m_hwnd, &mr);
        int x = pr.left + ((pr.right - pr.left) - (mr.right - mr.left)) / 2;
        int y = pr.top + ((pr.bottom - pr.top) - (mr.bottom - mr.top)) / 2;
        SetWindowPos(m_hwnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    ShowWindow(m_hwnd, SW_SHOW);
    HWND target = (focusReplace && m_editReplace) ? m_editReplace : m_editFind;
    SetFocus(target);
    SendMessageW(target, EM_SETSEL, 0, -1);
}

void FindReplaceDialog::Hide() {
    if (m_hwnd) ShowWindow(m_hwnd, SW_HIDE);
}

void FindReplaceDialog::SetTheme(AppTheme theme) {
    m_theme = theme;
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_editBrush) DeleteObject(m_editBrush);
    ThemeColors c = GetThemeColors(theme);
    m_bgBrush = CreateSolidBrush(c.bgPanel);
    m_editBrush = CreateSolidBrush(c.bgControl);
    if (m_hwnd) {
        ApplyWindowDarkTitleBar(m_hwnd, theme);
        InvalidateRect(m_hwnd, nullptr, TRUE);
    }
}

std::wstring FindReplaceDialog::GetEditText(HWND hEdit) const {
    int len = GetWindowTextLengthW(hEdit);
    std::wstring s(len, 0);
    if (len > 0) GetWindowTextW(hEdit, &s[0], len + 1);
    return s;
}

LRESULT CALLBACK FindReplaceDialog::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    FindReplaceDialog* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = reinterpret_cast<FindReplaceDialog*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->m_hwnd = hwnd;
    } else {
        self = reinterpret_cast<FindReplaceDialog*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->HandleMessage(msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT FindReplaceDialog::HandleMessage(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_DRAWITEM: {
        auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
        if (dis && dis->CtlType == ODT_BUTTON) {
            DrawFlatButtonBase(dis, m_theme, dis->CtlID == IDC_FR_BTN_FIND, false, false);
            return TRUE;
        }
        break;
    }
    case WM_CTLCOLORSTATIC: {
        HDC hdc = (HDC)wp;
        ThemeColors c = GetThemeColors(m_theme);
        SetTextColor(hdc, c.textPrimary);
        SetBkColor(hdc, c.bgPanel);
        return (LRESULT)m_bgBrush;
    }
    case WM_CTLCOLOREDIT: {
        HDC hdc = (HDC)wp;
        ThemeColors c = GetThemeColors(m_theme);
        SetTextColor(hdc, c.textPrimary);
        SetBkColor(hdc, c.bgControl);
        return (LRESULT)m_editBrush;
    }
    case WM_ERASEBKGND: {
        HDC hdc = (HDC)wp;
        RECT rc = {};
        GetClientRect(m_hwnd, &rc);
        FillRect(hdc, &rc, m_bgBrush);
        ThemeColors c = GetThemeColors(m_theme);
        HPEN pen = CreatePen(PS_SOLID, 1, c.border);
        HPEN oldP = (HPEN)SelectObject(hdc, pen);
        HBRUSH oldB = (HBRUSH)SelectObject(hdc, m_editBrush ? m_editBrush : GetStockObject(NULL_BRUSH));
        Rectangle(hdc, 58, 13, 306, 40);
        Rectangle(hdc, 58, 51, 306, 78);
        SelectObject(hdc, oldB);
        SelectObject(hdc, oldP);
        DeleteObject(pen);
        return 1;
    }
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id == IDC_FR_BTN_FIND || id == IDOK) {
            if (onFindNext) onFindNext(GetEditText(m_editFind));
            return 0;
        }
        if (id == IDC_FR_BTN_REPLACE) {
            if (onReplace) onReplace(GetEditText(m_editFind), GetEditText(m_editReplace));
            return 0;
        }
        if (id == IDC_FR_BTN_REPLACE_ALL) {
            if (onReplaceAll) onReplaceAll(GetEditText(m_editFind), GetEditText(m_editReplace));
            return 0;
        }
        if (id == IDCANCEL) {
            Hide();
            return 0;
        }
        return 0;
    }
    case WM_CLOSE:
        Hide();
        return 0;
    case WM_DESTROY:
        if (m_font) { DeleteObject(m_font); m_font = nullptr; }
        if (m_bgBrush) { DeleteObject(m_bgBrush); m_bgBrush = nullptr; }
        if (m_editBrush) { DeleteObject(m_editBrush); m_editBrush = nullptr; }
        return 0;
    }
    return DefWindowProcW(m_hwnd, msg, wp, lp);
}

void FindReplaceDialog::RefreshTexts() {
    if (!m_hwnd) return;
    SetWindowTextW(m_hwnd, Tr(L"찾기 및 바꾸기"));
    SetWindowTextW(m_lblFind, Tr(L"찾기"));
    SetWindowTextW(m_lblReplace, Tr(L"교체"));
    SetWindowTextW(m_btnFind, Tr(L"찾기"));
    SetWindowTextW(m_btnReplace, Tr(L"바꾸기"));
    SetWindowTextW(m_btnReplaceAll, Tr(L"모두 바꾸기"));
    InvalidateRect(m_hwnd, nullptr, TRUE);
}
