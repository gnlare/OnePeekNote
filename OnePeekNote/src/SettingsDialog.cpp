#include "SettingsDialog.h"
#include <windowsx.h>
#include <algorithm>

static const wchar_t* kSettingsDlgClass = L"OnePeekNoteSettingsModal";
static const wchar_t* kShortcutGridClass = L"OnePeekNoteShortcutGrid";

enum {
    IDC_SET_TAB_GENERAL = 4001,
    IDC_SET_TAB_SHORTCUTS = 4002,
    IDC_SET_TAB_SIDEPANEL = 4013,
    IDC_SET_CMB_FONT = 4003,
    IDC_SET_CMB_SIZE = 4004,
    IDC_SET_CHK_LINENUM = 4005,
    IDC_SET_CHK_SAVESESSION = 4012,
    IDC_SET_RAD_THEME_SYSTEM = 4006,
    IDC_SET_RAD_THEME_LIGHT = 4007,
    IDC_SET_RAD_THEME_DARK = 4008,
    IDC_SET_CHK_BM_LINENUM = 4014,
    IDC_SET_CHK_BM_HIGHLIGHT = 4015,
    IDC_SET_CHK_MEMO_LINENUM = 4016,
    IDC_SET_CHK_MEMO_SYNCSCROLL = 4017,
    IDC_SET_CHK_MEMO_HIGHLIGHT = 4018,
    IDC_SET_BTN_RESET = 4009,
    IDC_SET_BTN_SAVE = 4010,
    IDC_SET_BTN_CANCEL = 4011
};

static const int kRowHeight = 34;
static const int kHeaderHeight = 0;
static const int kColNameW = 156;
static const int kColKeyW = 142;

bool SettingsDialog::ShowModal(HWND hParent, HINSTANCE hInst, AppSettings& inOutSettings) {
    m_parent = hParent;
    m_working = inOutSettings;
    m_conflicts.assign(m_working.shortcuts.size(), {});
    m_editRow = -1;
    m_editSlot = -1;
    m_activeTab = 0;
    m_saved = false;
    m_closed = false;

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kSettingsDlgClass;
    RegisterClassExW(&wc);

    WNDCLASSEXW gwc = {};
    gwc.cbSize = sizeof(gwc);
    gwc.lpfnWndProc = GridProc;
    gwc.hInstance = hInst;
    gwc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    gwc.lpszClassName = kShortcutGridClass;
    gwc.style = CS_HREDRAW | CS_VREDRAW;
    RegisterClassExW(&gwc);

    m_font = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, L"맑은 고딕");
    m_fontBold = CreateFontW(-13, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, L"맑은 고딕");

    RECT prc = {};
    GetWindowRect(hParent, &prc);
    int w = 620, h = 470;
    int x = prc.left + ((prc.right - prc.left) - w) / 2;
    int y = prc.top + ((prc.bottom - prc.top) - h) / 2;

    m_hwnd = CreateWindowExW(
        WS_EX_DLGMODALFRAME,
        kSettingsDlgClass, L"설정",
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        x, y, w, h,
        hParent, nullptr, hInst, this);

    if (!m_hwnd) return false;

    CreateControls(hInst);
    UpdateThemeBrushes();
    SwitchTab(0);

    EnableWindow(hParent, FALSE);

    MSG msg;
    while (!m_closed && GetMessageW(&msg, nullptr, 0, 0)) {
        // If capturing shortcut inside grid, deliver keydown directly to grid
        if (m_activeTab == 1 && m_editRow >= 0 &&
            (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN)) {
            SendMessageW(m_gridHwnd, msg.message, msg.wParam, msg.lParam);
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    EnableWindow(hParent, TRUE);
    SetForegroundWindow(hParent);

    if (m_hwnd) {
        DestroyWindow(m_hwnd);
        m_hwnd = nullptr;
    }

    if (m_saved) {
        inOutSettings = m_working;
        return true;
    }
    return false;
}

void SettingsDialog::CreateControls(HINSTANCE hInst) {
    auto setF = [&](HWND h) { SendMessageW(h, WM_SETFONT, (WPARAM)m_font, TRUE); };

    // Left vertical tabs (flat owner-draw)
    m_btnTabGeneral = CreateWindowExW(0, L"BUTTON", L"일반",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        12, 16, 110, 34, m_hwnd, (HMENU)IDC_SET_TAB_GENERAL, hInst, nullptr);
    m_btnTabShortcuts = CreateWindowExW(0, L"BUTTON", L"단축키",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        12, 56, 110, 34, m_hwnd, (HMENU)IDC_SET_TAB_SHORTCUTS, hInst, nullptr);
    m_btnTabSidePanel = CreateWindowExW(0, L"BUTTON", L"사이드 패널",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        12, 96, 110, 34, m_hwnd, (HMENU)IDC_SET_TAB_SIDEPANEL, hInst, nullptr);
    setF(m_btnTabGeneral);
    setF(m_btnTabShortcuts);
    setF(m_btnTabSidePanel);
    AttachFlatButtonHover(m_btnTabGeneral);
    AttachFlatButtonHover(m_btnTabShortcuts);
    AttachFlatButtonHover(m_btnTabSidePanel);

    // --- General Tab Controls (Right pane x=152) ---
    // 1. 글꼴 (1행: 왼쪽 글꼴, 오른쪽 크기)
    m_lblSectionFont = CreateWindowExW(0, L"STATIC", L"글꼴",
        WS_CHILD | WS_VISIBLE, 152, 20, 440, 20, m_hwnd, nullptr, hInst, nullptr);
    SendMessageW(m_lblSectionFont, WM_SETFONT, (WPARAM)m_fontBold, TRUE);

    m_cmbFont.Create(m_hwnd, hInst, IDC_SET_CMB_FONT, 152, 54, 240, 28, m_font);
    const wchar_t* fonts[] = { L"맑은 고딕", L"굴림", L"돋움", L"바탕", L"Consolas", L"Segoe UI", L"Arial", L"D2Coding" };
    for (const auto* f : fonts) m_cmbFont.AddItem(f);
    m_cmbFont.SelectByText(m_working.defaultFontName);
    m_cmbFont.onSelectionChanged = [this](int, const std::wstring& text) {
        m_working.defaultFontName = text;
    };

    m_cmbSize.Create(m_hwnd, hInst, IDC_SET_CMB_SIZE, 404, 54, 96, 28, m_font);
    const int sizes[] = { 9, 10, 11, 12, 14, 16, 18, 20, 24 };
    for (int s : sizes) m_cmbSize.AddItem(std::to_wstring(s));
    m_cmbSize.SelectByText(std::to_wstring(m_working.defaultFontSize));
    m_cmbSize.onSelectionChanged = [this](int, const std::wstring& text) {
        try { m_working.defaultFontSize = std::stoi(text); } catch (...) {}
    };

    // 2. 테마 (가로 1행 배열)
    m_lblSectionTheme = CreateWindowExW(0, L"STATIC", L"테마",
        WS_CHILD | WS_VISIBLE, 152, 102, 440, 20, m_hwnd, nullptr, hInst, nullptr);
    SendMessageW(m_lblSectionTheme, WM_SETFONT, (WPARAM)m_fontBold, TRUE);

    m_radThemeSystem = CreateWindowExW(0, L"BUTTON", L"윈도우 기본",
        WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP,
        152, 138, 115, 22, m_hwnd, (HMENU)IDC_SET_RAD_THEME_SYSTEM, hInst, nullptr);
    m_radThemeLight = CreateWindowExW(0, L"BUTTON", L"라이트",
        WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON,
        277, 138, 90, 22, m_hwnd, (HMENU)IDC_SET_RAD_THEME_LIGHT, hInst, nullptr);
    m_radThemeDark = CreateWindowExW(0, L"BUTTON", L"다크",
        WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON,
        377, 138, 90, 22, m_hwnd, (HMENU)IDC_SET_RAD_THEME_DARK, hInst, nullptr);

    SendMessageW(m_radThemeSystem, BM_SETCHECK, m_working.theme == AppTheme::System ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(m_radThemeLight,  BM_SETCHECK, m_working.theme == AppTheme::Light  ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(m_radThemeDark,   BM_SETCHECK, m_working.theme == AppTheme::Dark   ? BST_CHECKED : BST_UNCHECKED, 0);

    // 3. 기타
    m_lblSectionOther = CreateWindowExW(0, L"STATIC", L"기타",
        WS_CHILD | WS_VISIBLE, 152, 184, 440, 20, m_hwnd, nullptr, hInst, nullptr);
    SendMessageW(m_lblSectionOther, WM_SETFONT, (WPARAM)m_fontBold, TRUE);

    m_chkLineNumbers = CreateWindowExW(0, L"BUTTON", L"행 번호 표시",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP,
        152, 220, 160, 22, m_hwnd, (HMENU)IDC_SET_CHK_LINENUM, hInst, nullptr);

    m_chkSaveSession = CreateWindowExW(0, L"BUTTON", L"현재 세션 저장",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP,
        152, 248, 160, 22, m_hwnd, (HMENU)IDC_SET_CHK_SAVESESSION, hInst, nullptr);

    setF(m_chkLineNumbers);
    setF(m_chkSaveSession);
    setF(m_radThemeSystem); setF(m_radThemeLight); setF(m_radThemeDark);

    // --- Side Panel Tab Controls ---
    m_lblSectionBookmark = CreateWindowExW(0, L"STATIC", L"책갈피",
        WS_CHILD, 152, 20, 440, 20, m_hwnd, nullptr, hInst, nullptr);
    SendMessageW(m_lblSectionBookmark, WM_SETFONT, (WPARAM)m_fontBold, TRUE);
    m_chkBmLineNum = CreateWindowExW(0, L"BUTTON", L"행 번호 표시",
        WS_CHILD | BS_OWNERDRAW | WS_TABSTOP,
        152, 54, 180, 22, m_hwnd, (HMENU)IDC_SET_CHK_BM_LINENUM, hInst, nullptr);
    m_chkBmHighlight = CreateWindowExW(0, L"BUTTON", L"현재 위치 강조",
        WS_CHILD | BS_OWNERDRAW | WS_TABSTOP,
        152, 82, 180, 22, m_hwnd, (HMENU)IDC_SET_CHK_BM_HIGHLIGHT, hInst, nullptr);

    m_lblSectionMemo = CreateWindowExW(0, L"STATIC", L"메모",
        WS_CHILD, 152, 128, 440, 20, m_hwnd, nullptr, hInst, nullptr);
    SendMessageW(m_lblSectionMemo, WM_SETFONT, (WPARAM)m_fontBold, TRUE);
    m_chkMemoLineNum = CreateWindowExW(0, L"BUTTON", L"행 번호 표시",
        WS_CHILD | BS_OWNERDRAW | WS_TABSTOP,
        152, 162, 180, 22, m_hwnd, (HMENU)IDC_SET_CHK_MEMO_LINENUM, hInst, nullptr);
    m_chkMemoSyncScroll = CreateWindowExW(0, L"BUTTON", L"본문과 함께 스크롤",
        WS_CHILD | BS_OWNERDRAW | WS_TABSTOP,
        152, 190, 200, 22, m_hwnd, (HMENU)IDC_SET_CHK_MEMO_SYNCSCROLL, hInst, nullptr);
    m_chkMemoHighlight = CreateWindowExW(0, L"BUTTON", L"본문의 메모 강조",
        WS_CHILD | BS_OWNERDRAW | WS_TABSTOP,
        152, 218, 200, 22, m_hwnd, (HMENU)IDC_SET_CHK_MEMO_HIGHLIGHT, hInst, nullptr);

    setF(m_chkBmLineNum); setF(m_chkBmHighlight);
    setF(m_chkMemoLineNum); setF(m_chkMemoSyncScroll); setF(m_chkMemoHighlight);

    // --- Shortcuts Tab Controls (no header, no description, flat text boxes, thin scrollbar) ---
    m_gridHwnd = CreateWindowExW(0, kShortcutGridClass, L"",
        WS_CHILD | WS_TABSTOP,
        148, 16, 438, 352, m_hwnd, nullptr, hInst, this);
    m_shortcutScroll.Create(m_hwnd, hInst);
    MoveWindow(m_shortcutScroll.GetHwnd(), 586, 16, 12, 352, FALSE);
    m_shortcutScroll.onScrollTo = [this](int newPos) {
        m_scrollY = newPos;
        InvalidateRect(m_gridHwnd, nullptr, FALSE);
    };

    // --- Bottom Buttons (flat owner-draw) ---
    RECT crc = {};
    GetClientRect(m_hwnd, &crc);
    int footerY = crc.bottom - 52;
    int btnY = footerY + 11;
    int cancelX = crc.right - 16 - 84;
    int saveX = cancelX - 8 - 84;
    m_btnReset = CreateWindowExW(0, L"BUTTON", L"초기화",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        16, btnY, 84, 30, m_hwnd, (HMENU)IDC_SET_BTN_RESET, hInst, nullptr);
    m_btnSave = CreateWindowExW(0, L"BUTTON", L"확인",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        saveX, btnY, 84, 30, m_hwnd, (HMENU)IDC_SET_BTN_SAVE, hInst, nullptr);
    m_btnCancel = CreateWindowExW(0, L"BUTTON", L"취소",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        cancelX, btnY, 84, 30, m_hwnd, (HMENU)IDC_SET_BTN_CANCEL, hInst, nullptr);
    setF(m_btnReset); setF(m_btnSave); setF(m_btnCancel);
    AttachFlatButtonHover(m_btnReset);
    AttachFlatButtonHover(m_btnSave);
    AttachFlatButtonHover(m_btnCancel);
}

void SettingsDialog::SwitchTab(int tabIndex) {
    m_activeTab = tabIndex;
    m_editRow = -1;
    m_editSlot = -1;

    int showGen = (tabIndex == 0) ? SW_SHOW : SW_HIDE;
    int showSc  = (tabIndex == 1) ? SW_SHOW : SW_HIDE;
    int showSp  = (tabIndex == 2) ? SW_SHOW : SW_HIDE;

    ShowWindow(m_lblSectionFont, showGen);
    m_cmbFont.SetVisible(tabIndex == 0);
    m_cmbSize.SetVisible(tabIndex == 0);
    ShowWindow(m_lblSectionTheme, showGen);
    ShowWindow(m_radThemeSystem, showGen);
    ShowWindow(m_radThemeLight, showGen);
    ShowWindow(m_radThemeDark, showGen);
    ShowWindow(m_lblSectionOther, showGen);
    ShowWindow(m_chkLineNumbers, showGen);
    ShowWindow(m_chkSaveSession, showGen);

    ShowWindow(m_gridHwnd, showSc);
    ShowWindow(m_btnReset, showSc);
    if (tabIndex == 1) {
        SyncShortcutScrollbar();
    } else if (m_shortcutScroll.GetHwnd()) {
        ShowWindow(m_shortcutScroll.GetHwnd(), SW_HIDE);
    }

    ShowWindow(m_lblSectionBookmark, showSp);
    ShowWindow(m_chkBmLineNum, showSp);
    ShowWindow(m_chkBmHighlight, showSp);
    ShowWindow(m_lblSectionMemo, showSp);
    ShowWindow(m_chkMemoLineNum, showSp);
    ShowWindow(m_chkMemoSyncScroll, showSp);
    ShowWindow(m_chkMemoHighlight, showSp);

    SendMessageW(m_btnTabGeneral, WM_SETFONT, (WPARAM)(tabIndex == 0 ? m_fontBold : m_font), TRUE);
    SendMessageW(m_btnTabShortcuts, WM_SETFONT, (WPARAM)(tabIndex == 1 ? m_fontBold : m_font), TRUE);
    SendMessageW(m_btnTabSidePanel, WM_SETFONT, (WPARAM)(tabIndex == 2 ? m_fontBold : m_font), TRUE);
    InvalidateRect(m_btnTabGeneral, nullptr, FALSE);
    InvalidateRect(m_btnTabShortcuts, nullptr, FALSE);
    InvalidateRect(m_btnTabSidePanel, nullptr, FALSE);
    InvalidateRect(m_hwnd, nullptr, TRUE);
}

void SettingsDialog::UpdateThemeBrushes() {
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_contentBrush) DeleteObject(m_contentBrush);
    ThemeColors c = GetThemeColors(m_working.theme);
    m_bgBrush = CreateSolidBrush(c.bgPanel);
    m_contentBrush = CreateSolidBrush(c.bgEditor);
    m_cmbFont.SetTheme(m_working.theme);
    m_cmbSize.SetTheme(m_working.theme);
    m_shortcutScroll.SetTheme(m_working.theme, false);
    if (m_hwnd) {
        ApplyWindowDarkTitleBar(m_hwnd, m_working.theme);
        InvalidateRect(m_hwnd, nullptr, TRUE);
    }
    if (m_gridHwnd) InvalidateRect(m_gridHwnd, nullptr, TRUE);
}

void SettingsDialog::SyncShortcutScrollbar() {
    if (!m_gridHwnd || !m_shortcutScroll.GetHwnd()) return;
    if (m_activeTab != 1) {
        ShowWindow(m_shortcutScroll.GetHwnd(), SW_HIDE);
        return;
    }
    RECT rc = {};
    GetClientRect(m_gridHwnd, &rc);
    int visH = rc.bottom - rc.top;
    int totalH = (int)m_working.shortcuts.size() * kRowHeight;
    m_shortcutScroll.SetScrollInfo(totalH, visH, m_scrollY);
}

void SettingsDialog::ApplyCapturedKey(UINT mods, UINT vk) {
    if (m_editRow < 0 || m_editRow >= (int)m_working.shortcuts.size()) return;

    // Backspace clears the slot
    if (mods == 0 && vk == VK_BACK) {
        if (m_editSlot == 0) {
            m_working.shortcuts[m_editRow].key1 = {};
            m_conflicts[m_editRow].red1 = false;
        } else {
            m_working.shortcuts[m_editRow].key2 = {};
            m_conflicts[m_editRow].red2 = false;
        }
        m_editRow = -1;
        m_editSlot = -1;
        InvalidateRect(m_gridHwnd, nullptr, TRUE);
        return;
    }

    if (mods == 0 && vk == VK_ESCAPE) {
        m_editRow = -1;
        m_editSlot = -1;
        InvalidateRect(m_gridHwnd, nullptr, TRUE);
        return;
    }

    KeyChord newChord{ mods, vk };
    bool conflictFound = false;

    // Check duplicates across all entries and both slots
    for (size_t r = 0; r < m_working.shortcuts.size(); ++r) {
        if (!((int)r == m_editRow && m_editSlot == 0)) {
            if (!m_working.shortcuts[r].key1.IsEmpty() && m_working.shortcuts[r].key1 == newChord) {
                m_working.shortcuts[r].key1 = {};
                m_conflicts[r].red1 = true;
                conflictFound = true;
            }
        }
        if (!((int)r == m_editRow && m_editSlot == 1)) {
            if (!m_working.shortcuts[r].key2.IsEmpty() && m_working.shortcuts[r].key2 == newChord) {
                m_working.shortcuts[r].key2 = {};
                m_conflicts[r].red2 = true;
                conflictFound = true;
            }
        }
    }

    // Assign new key and highlight both old (cleared) and new cells red if conflict occurred
    if (m_editSlot == 0) {
        m_working.shortcuts[m_editRow].key1 = newChord;
        m_conflicts[m_editRow].red1 = conflictFound;
    } else {
        m_working.shortcuts[m_editRow].key2 = newChord;
        m_conflicts[m_editRow].red2 = conflictFound;
    }

    m_editRow = -1;
    m_editSlot = -1;
    InvalidateRect(m_gridHwnd, nullptr, TRUE);
}

void SettingsDialog::PaintGrid(HWND hwnd, HDC hdc) {
    RECT rc = {};
    GetClientRect(hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, bmp);

    ThemeColors c = GetThemeColors(m_working.theme);
    HBRUSH bgB = CreateSolidBrush(c.bgPanel);
    FillRect(memDC, &rc, bgB);
    DeleteObject(bgB);

    HFONT oldF = (HFONT)SelectObject(memDC, m_font);
    SetBkMode(memDC, TRANSPARENT);

    int y = -m_scrollY;
    for (size_t i = 0; i < m_working.shortcuts.size(); ++i) {
        if (y + kRowHeight > 0 && y < h) {
            const auto& sc = m_working.shortcuts[i];
            const auto& cf = m_conflicts[i];

            RECT rName = { 2, y, kColNameW - 8, y + kRowHeight };
            SetTextColor(memDC, c.textPrimary);
            DrawTextW(memDC, sc.name.c_str(), -1, &rName,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

            auto drawTextBox = [&](int left, int right, const std::wstring& txt, bool isRed, bool isEditing) {
                RECT box = { left, y + 4, right, y + kRowHeight - 4 };
                COLORREF boxBg = isEditing ? c.accent : (isRed ? c.conflictRed : c.bgControl);
                HBRUSH cb = CreateSolidBrush(boxBg);
                FillRect(memDC, &box, cb);
                DeleteObject(cb);

                HPEN bPen = CreatePen(PS_SOLID, 1, isEditing ? c.accent : c.border);
                HPEN oldBP = (HPEN)SelectObject(memDC, bPen);
                HBRUSH oldBB = (HBRUSH)SelectObject(memDC, GetStockObject(NULL_BRUSH));
                Rectangle(memDC, box.left, box.top, box.right, box.bottom);
                SelectObject(memDC, oldBB);
                SelectObject(memDC, oldBP);
                DeleteObject(bPen);

                COLORREF txtCol = isEditing ? RGB(255, 255, 255) : (isRed ? c.conflictText : c.textPrimary);
                SetTextColor(memDC, txtCol);
                RECT tr = box;
                tr.left += 8; tr.right -= 8;
                DrawTextW(memDC, txt.c_str(), -1, &tr,
                    DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            };

            bool ed1 = ((int)i == m_editRow && m_editSlot == 0);
            bool ed2 = ((int)i == m_editRow && m_editSlot == 1);
            int box1L = kColNameW;
            int box1R = kColNameW + kColKeyW - 8;
            int box2L = kColNameW + kColKeyW;
            int box2R = w - 6;
            drawTextBox(box1L, box1R, ed1 ? L"키 입력..." : KeyChordToString(sc.key1), cf.red1, ed1);
            drawTextBox(box2L, box2R, ed2 ? L"키 입력..." : KeyChordToString(sc.key2), cf.red2, ed2);
        }
        y += kRowHeight;
    }

    SelectObject(memDC, oldF);

    BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDC);
}

LRESULT CALLBACK SettingsDialog::GridProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    SettingsDialog* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = reinterpret_cast<SettingsDialog*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<SettingsDialog*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->HandleGridMessage(hwnd, msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT SettingsDialog::HandleGridMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        PaintGrid(hwnd, hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        SetFocus(hwnd);
        int x = GET_X_LPARAM(lp);
        int y = GET_Y_LPARAM(lp);
        if (x >= kColNameW) {
            int row = (y + m_scrollY) / kRowHeight;
            if (row >= 0 && row < (int)m_working.shortcuts.size()) {
                m_editRow = row;
                m_editSlot = (x < kColNameW + kColKeyW) ? 0 : 1;
                InvalidateRect(hwnd, nullptr, TRUE);
            }
        }
        return 0;
    }
    case WM_MOUSEWHEEL: {
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        RECT rc = {};
        GetClientRect(hwnd, &rc);
        int contentH = (int)m_working.shortcuts.size() * kRowHeight;
        int maxScroll = std::max<int>(0, contentH - ((rc.bottom - rc.top) - kHeaderHeight));
        m_scrollY = std::max(0, std::min(maxScroll, m_scrollY - (delta / 120) * kRowHeight));
        InvalidateRect(hwnd, nullptr, TRUE);
        SyncShortcutScrollbar();
        return 0;
    }
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN: {
        if (m_editRow >= 0) {
            UINT vk = (UINT)wp;
            // Ignore standalone modifier keys
            if (vk == VK_CONTROL || vk == VK_SHIFT || vk == VK_MENU ||
                vk == VK_LCONTROL || vk == VK_RCONTROL ||
                vk == VK_LSHIFT || vk == VK_RSHIFT ||
                vk == VK_LMENU || vk == VK_RMENU) {
                return 0;
            }
            UINT mods = 0;
            if (GetKeyState(VK_CONTROL) & 0x8000) mods |= MOD_CONTROL;
            if (GetKeyState(VK_MENU) & 0x8000)    mods |= MOD_ALT;
            if (GetKeyState(VK_SHIFT) & 0x8000)   mods |= MOD_SHIFT;
            ApplyCapturedKey(mods, vk);
            return 0;
        }
        break;
    }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK SettingsDialog::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    SettingsDialog* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = reinterpret_cast<SettingsDialog*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->m_hwnd = hwnd;
    } else {
        self = reinterpret_cast<SettingsDialog*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->HandleMessage(msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT SettingsDialog::HandleMessage(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_ERASEBKGND: {
        HDC hdc = (HDC)wp;
        RECT rc = {};
        GetClientRect(m_hwnd, &rc);
        int footerY = rc.bottom - 52;
        RECT sideRc = { 0, 0, 134, footerY };
        RECT contentRc = { 134, 0, rc.right, footerY };
        RECT footerRc = { 0, footerY, rc.right, rc.bottom };
        FillRect(hdc, &sideRc, m_bgBrush);
        FillRect(hdc, &contentRc, m_contentBrush ? m_contentBrush : m_bgBrush);
        FillRect(hdc, &footerRc, m_bgBrush);

        ThemeColors c = GetThemeColors(m_working.theme);
        HPEN pen = CreatePen(PS_SOLID, 1, c.border);
        HPEN oldP = (HPEN)SelectObject(hdc, pen);
        MoveToEx(hdc, 134, 0, nullptr);
        LineTo(hdc, 134, footerY);
        MoveToEx(hdc, 0, footerY, nullptr);
        LineTo(hdc, rc.right, footerY);
        if (m_activeTab == 0) {
            MoveToEx(hdc, 152, 43, nullptr);
            LineTo(hdc, 592, 43);
            MoveToEx(hdc, 152, 125, nullptr);
            LineTo(hdc, 592, 125);
            MoveToEx(hdc, 152, 207, nullptr);
            LineTo(hdc, 592, 207);
        } else if (m_activeTab == 2) {
            MoveToEx(hdc, 152, 43, nullptr);
            LineTo(hdc, 592, 43);
            MoveToEx(hdc, 152, 151, nullptr);
            LineTo(hdc, 592, 151);
        }
        SelectObject(hdc, oldP);
        DeleteObject(pen);
        return 1;
    }
    case WM_DRAWITEM: {
        auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
        if (dis && dis->CtlType == ODT_BUTTON) {
            auto getCheckPtr = [&](UINT cid) -> bool* {
                switch (cid) {
                case IDC_SET_CHK_LINENUM:         return &m_working.showLineNumbers;
                case IDC_SET_CHK_SAVESESSION:     return &m_working.saveSession;
                case IDC_SET_CHK_BM_LINENUM:      return &m_working.bookmarkShowLineNum;
                case IDC_SET_CHK_BM_HIGHLIGHT:    return &m_working.bookmarkHighlightCurrent;
                case IDC_SET_CHK_MEMO_LINENUM:    return &m_working.memoShowLineNum;
                case IDC_SET_CHK_MEMO_SYNCSCROLL: return &m_working.memoSyncScroll;
                case IDC_SET_CHK_MEMO_HIGHLIGHT:  return &m_working.memoHighlightText;
                default: return nullptr;
                }
            };
            if (bool* pChk = getCheckPtr(dis->CtlID)) {
                ThemeColors c = GetThemeColors(m_working.theme);
                HDC hdc = dis->hDC;
                RECT rc = dis->rcItem;
                HBRUSH bgBr = CreateSolidBrush(c.bgEditor);
                FillRect(hdc, &rc, bgBr);
                DeleteObject(bgBr);

                int by = (rc.top + rc.bottom - 15) / 2;
                RECT box = { rc.left + 1, by, rc.left + 16, by + 15 };
                COLORREF fillCol = (*pChk) ? c.accent : c.bgControl;
                COLORREF borderCol = (*pChk) ? c.accent : c.border;
                HBRUSH boxBr = CreateSolidBrush(fillCol);
                HPEN boxPen = CreatePen(PS_SOLID, 1, borderCol);
                HBRUSH oldB = (HBRUSH)SelectObject(hdc, boxBr);
                HPEN oldP = (HPEN)SelectObject(hdc, boxPen);
                RoundRect(hdc, box.left, box.top, box.right, box.bottom, 3, 3);
                SelectObject(hdc, oldB);
                SelectObject(hdc, oldP);
                DeleteObject(boxBr);
                DeleteObject(boxPen);

                if (*pChk) {
                    HPEN chkPen = CreatePen(PS_SOLID, 2, RGB(255, 255, 255));
                    HPEN oldCP = (HPEN)SelectObject(hdc, chkPen);
                    MoveToEx(hdc, box.left + 3, box.top + 7, nullptr);
                    LineTo(hdc, box.left + 6, box.top + 10);
                    LineTo(hdc, box.left + 11, box.top + 4);
                    SelectObject(hdc, oldCP);
                    DeleteObject(chkPen);
                }

                wchar_t text[128] = {};
                GetWindowTextW(dis->hwndItem, text, 128);
                SetBkMode(hdc, TRANSPARENT);
                SetTextColor(hdc, c.textPrimary);
                RECT textRc = { box.right + 7, rc.top, rc.right, rc.bottom };
                DrawTextW(hdc, text, -1, &textRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                return TRUE;
            }
            bool isPrimary = (dis->CtlID == IDC_SET_BTN_SAVE);
            bool isActiveTab = (dis->CtlID == IDC_SET_TAB_GENERAL && m_activeTab == 0) ||
                               (dis->CtlID == IDC_SET_TAB_SHORTCUTS && m_activeTab == 1) ||
                               (dis->CtlID == IDC_SET_TAB_SIDEPANEL && m_activeTab == 2);
            DrawFlatButtonBase(dis, m_working.theme, isPrimary, false, isActiveTab);
            return TRUE;
        }
        break;
    }
    case WM_CTLCOLORSTATIC: {
        HDC hdc = (HDC)wp;
        ThemeColors c = GetThemeColors(m_working.theme);
        SetTextColor(hdc, c.textPrimary);
        SetBkColor(hdc, c.bgEditor);
        return (LRESULT)(m_contentBrush ? m_contentBrush : m_bgBrush);
    }
    case WM_COMMAND: {
        int id = LOWORD(wp);
        int code = HIWORD(wp);
        if (id == IDC_SET_TAB_GENERAL) {
            SwitchTab(0);
            return 0;
        }
        if (id == IDC_SET_TAB_SHORTCUTS) {
            SwitchTab(1);
            return 0;
        }
        if (id == IDC_SET_TAB_SIDEPANEL) {
            SwitchTab(2);
            return 0;
        }
        auto toggleCheck = [&](UINT cid, bool& flag, HWND hChk) -> bool {
            if (id != cid) return false;
            flag = !flag;
            if (hChk) InvalidateRect(hChk, nullptr, FALSE);
            return true;
        };
        if (toggleCheck(IDC_SET_CHK_BM_LINENUM,      m_working.bookmarkShowLineNum,      m_chkBmLineNum))      return 0;
        if (toggleCheck(IDC_SET_CHK_BM_HIGHLIGHT,    m_working.bookmarkHighlightCurrent, m_chkBmHighlight))    return 0;
        if (toggleCheck(IDC_SET_CHK_MEMO_LINENUM,    m_working.memoShowLineNum,          m_chkMemoLineNum))    return 0;
        if (toggleCheck(IDC_SET_CHK_MEMO_SYNCSCROLL, m_working.memoSyncScroll,           m_chkMemoSyncScroll)) return 0;
        if (toggleCheck(IDC_SET_CHK_MEMO_HIGHLIGHT,  m_working.memoHighlightText,        m_chkMemoHighlight))  return 0;
        if (toggleCheck(IDC_SET_CHK_LINENUM,         m_working.showLineNumbers,          m_chkLineNumbers))    return 0;
        if (toggleCheck(IDC_SET_CHK_SAVESESSION,     m_working.saveSession,              m_chkSaveSession))    return 0;
        if (id == IDC_SET_RAD_THEME_SYSTEM || id == IDC_SET_RAD_THEME_LIGHT || id == IDC_SET_RAD_THEME_DARK) {
            if (id == IDC_SET_RAD_THEME_SYSTEM) m_working.theme = AppTheme::System;
            else if (id == IDC_SET_RAD_THEME_LIGHT) m_working.theme = AppTheme::Light;
            else m_working.theme = AppTheme::Dark;
            UpdateThemeBrushes();
            return 0;
        }
        if (id == IDC_SET_BTN_RESET) {
            m_working.ResetShortcutsToDefault();
            m_conflicts.assign(m_working.shortcuts.size(), {});
            m_editRow = -1;
            m_editSlot = -1;
            InvalidateRect(m_gridHwnd, nullptr, TRUE);
            return 0;
        }
        if (id == IDC_SET_BTN_SAVE) {
            m_saved = true;
            m_closed = true;
            return 0;
        }
        if (id == IDC_SET_BTN_CANCEL) {
            m_saved = false;
            m_closed = true;
            return 0;
        }
        return 0;
    }
    case WM_CLOSE:
        m_saved = false;
        m_closed = true;
        return 0;
    case WM_DESTROY:
        if (m_font) { DeleteObject(m_font); m_font = nullptr; }
        if (m_fontBold) { DeleteObject(m_fontBold); m_fontBold = nullptr; }
        if (m_bgBrush) { DeleteObject(m_bgBrush); m_bgBrush = nullptr; }
        if (m_contentBrush) { DeleteObject(m_contentBrush); m_contentBrush = nullptr; }
        return 0;
    }
    return DefWindowProcW(m_hwnd, msg, wp, lp);
}
