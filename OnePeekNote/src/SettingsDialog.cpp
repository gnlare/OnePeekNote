#include "SettingsDialog.h"
#include "ui/UiControls.h"
#include <windowsx.h>
#include <algorithm>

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
    IDC_SET_BTN_CANCEL = 4011,
    IDC_SET_BTN_LANG_KO = 4019,
    IDC_SET_BTN_LANG_EN = 4020
};

// 논리 크기 (96dpi). 실제 값은 Sc() 로 변환한다.
static const int kLogicalW = 604;
static const int kLogicalH = 431;
static const int kSideW = 134;
static const int kFooterH = 52;

bool SettingsDialog::ShowModal(HWND hParent, HINSTANCE, AppSettings& inOutSettings) {
    m_working = inOutSettings;
    m_activeTab = 0;
    m_texts.clear();
    RebuildShortcutRows();

    SetTitle(Tr(L"설정"));
    SetTheme(m_working.theme);
    SetContentSize(Sc(kLogicalW), Sc(kLogicalH));
    int r = RunModal(hParent);

    if (r == IDOK) {
        for (size_t i = 0; i < m_rows.size() && i < m_working.shortcuts.size(); ++i) {
            m_working.shortcuts[i].key1 = m_rows[i].key1;
            m_working.shortcuts[i].key2 = m_rows[i].key2;
        }
        inOutSettings = m_working;
        return true;
    }
    UiSetLanguage(inOutSettings.language);   // 취소: 미리보기로 바꿨던 언어를 되돌린다
    return false;
}

void SettingsDialog::RebuildShortcutRows() {
    m_rows.clear();
    for (const auto& sc : m_working.shortcuts) {
        UiShortcutRow row;
        row.name = TrDyn(sc.name);        // 단축키 이름은 한국어 원문으로 저장되어 있고, 표시할 때 번역한다
        row.key1 = sc.key1;
        row.key2 = sc.key2;
        m_rows.push_back(row);
    }
}

bool SettingsDialog::IsPrimaryButton(int id) const { return id == IDC_SET_BTN_SAVE; }

HWND SettingsDialog::Txt(HWND h, const wchar_t* ko) {
    if (h) {
        m_texts.emplace_back(h, ko);
        SetWindowTextW(h, Tr(ko));
    }
    return h;
}

void SettingsDialog::ApplyTexts() {
    for (const auto& t : m_texts) SetWindowTextW(t.first, Tr(t.second));
    if (m_hwnd) SetWindowTextW(m_hwnd, Tr(L"설정"));
    for (size_t i = 0; i < m_rows.size() && i < m_working.shortcuts.size(); ++i)
        m_rows[i].name = TrDyn(m_working.shortcuts[i].name);
    m_grid.Refresh();
    if (m_hwnd) InvalidateRect(m_hwnd, nullptr, TRUE);
}

void SettingsDialog::RebuildContentBrush() {
    if (m_contentBrush) DeleteObject(m_contentBrush);
    m_contentBrush = CreateSolidBrush(Colors().bgEditor);
}

void SettingsDialog::OnDestroyResources() {
    if (m_contentBrush) { DeleteObject(m_contentBrush); m_contentBrush = nullptr; }
}

void SettingsDialog::OnCreateControls() {
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    const int hdr = 0;   // 제목 표시줄은 OS 가 그리므로 클라이언트 원점이 곧 콘텐츠 원점

    // 왼쪽 세로 탭
    m_btnTabGeneral   = Txt(AddButton(IDC_SET_TAB_GENERAL,   L"", Sc(12), Sc(16), Sc(110), Sc(34)), L"일반");
    m_btnTabShortcuts = Txt(AddButton(IDC_SET_TAB_SHORTCUTS, L"", Sc(12), Sc(56), Sc(110), Sc(34)), L"단축키");
    m_btnTabSidePanel = Txt(AddButton(IDC_SET_TAB_SIDEPANEL, L"", Sc(12), Sc(96), Sc(110), Sc(34)), L"사이드 패널");

    auto label = [&](const wchar_t* ko, int y) {
        return Txt(AddChild(L"STATIC", L"", 0, Sc(152), Sc(y), Sc(440), Sc(20), 0, FontBold()), ko);
    };
    auto check = [&](const wchar_t* ko, int id, int y, int w) {
        return Txt(AddChild(L"BUTTON", L"", BS_OWNERDRAW | WS_TABSTOP, Sc(152), Sc(y), Sc(w), Sc(22), id, FontNormal()), ko);
    };

    // --- 일반 ---
    m_lblSectionFont = label(L"글꼴", 20);
    m_cmbFont.Create(m_hwnd, hInst, IDC_SET_CMB_FONT, Sc(152), Sc(54) + hdr, Sc(240), Sc(28), FontNormal());
    const wchar_t* fonts[] = { L"맑은 고딕", L"돋움", L"바탕", L"Consolas", L"Segoe UI", L"Arial", L"D2Coding" };
    for (const auto* f : fonts) m_cmbFont.AddItem(f);
    m_cmbFont.SelectByText(m_working.defaultFontName);
    m_cmbFont.onSelectionChanged = [this](int, const std::wstring& text) { m_working.defaultFontName = text; };

    m_cmbSize.Create(m_hwnd, hInst, IDC_SET_CMB_SIZE, Sc(404), Sc(54) + hdr, Sc(96), Sc(28), FontNormal());
    const int sizes[] = { 9, 10, 11, 12, 14, 16, 18, 20, 24 };
    for (int s : sizes) m_cmbSize.AddItem(std::to_wstring(s));
    m_cmbSize.SelectByText(std::to_wstring(m_working.defaultFontSize));
    m_cmbSize.onSelectionChanged = [this](int, const std::wstring& text) {
        try { m_working.defaultFontSize = std::stoi(text); } catch (...) {}
    };

    m_lblSectionTheme = label(L"테마", 102);
    m_radThemeSystem = Txt(AddChild(L"BUTTON", L"", BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP,
        Sc(152), Sc(138), Sc(125), Sc(22), IDC_SET_RAD_THEME_SYSTEM, FontNormal()), L"윈도우 기본");
    m_radThemeLight = Txt(AddChild(L"BUTTON", L"", BS_AUTORADIOBUTTON,
        Sc(287), Sc(138), Sc(90), Sc(22), IDC_SET_RAD_THEME_LIGHT, FontNormal()), L"라이트");
    m_radThemeDark = Txt(AddChild(L"BUTTON", L"", BS_AUTORADIOBUTTON,
        Sc(387), Sc(138), Sc(90), Sc(22), IDC_SET_RAD_THEME_DARK, FontNormal()), L"다크");
    SendMessageW(m_radThemeSystem, BM_SETCHECK, m_working.theme == AppTheme::System ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(m_radThemeLight,  BM_SETCHECK, m_working.theme == AppTheme::Light  ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(m_radThemeDark,   BM_SETCHECK, m_working.theme == AppTheme::Dark   ? BST_CHECKED : BST_UNCHECKED, 0);

    m_lblSectionOther = label(L"기타", 184);
    m_chkLineNumbers = check(L"줄 번호 표시", IDC_SET_CHK_LINENUM, 220, 200);
    m_chkSaveSession = check(L"현재 세션 저장", IDC_SET_CHK_SAVESESSION, 248, 200);

    // 언어: 라디오 버튼처럼 하나만 선택되는 두 버튼 (표시 이름은 각 언어의 자국어 표기라 번역하지 않는다)
    m_lblSectionLang = label(L"언어", 290);
    m_btnLangKo = AddButton(IDC_SET_BTN_LANG_KO, L"한국어",  Sc(152), Sc(326), Sc(110), Sc(30));
    m_btnLangEn = AddButton(IDC_SET_BTN_LANG_EN, L"English", Sc(272), Sc(326), Sc(110), Sc(30));

    // --- 사이드 패널 ---
    m_lblSectionBookmark = label(L"책갈피", 20);
    m_chkBmLineNum   = check(L"줄 번호 표시",  IDC_SET_CHK_BM_LINENUM,   54, 220);
    m_chkBmHighlight = check(L"현재 위치 강조",  IDC_SET_CHK_BM_HIGHLIGHT, 82, 240);
    {   // 두 번째 섹션 제목은 y 가 달라서 직접 만든다
        m_lblSectionMemo = Txt(AddChild(L"STATIC", L"", 0, Sc(152), Sc(128), Sc(440), Sc(20), 0, FontBold()), L"메모");
    }
    m_chkMemoLineNum    = check(L"줄 번호 표시",     IDC_SET_CHK_MEMO_LINENUM,    162, 220);
    m_chkMemoSyncScroll = check(L"본문과 함께 스크롤", IDC_SET_CHK_MEMO_SYNCSCROLL, 190, 240);
    m_chkMemoHighlight  = check(L"본문의 메모 강조",   IDC_SET_CHK_MEMO_HIGHLIGHT,  218, 240);

    // --- 단축키 ---
    m_grid.Create(m_hwnd, Sc(148), Sc(16) + hdr, Sc(438) + Sc(12), Sc(352), FontNormal());
    m_grid.SetRows(&m_rows);

    // --- 하단 버튼 ---
    const int footerY = Sc(kLogicalH) - Sc(kFooterH);
    const int btnY = footerY + Sc(11);
    const int cancelX = Sc(kLogicalW) - Sc(16) - Sc(84);
    const int saveX = cancelX - Sc(8) - Sc(84);
    m_btnReset = Txt(AddButton(IDC_SET_BTN_RESET,  L"", Sc(16), btnY, Sc(84), Sc(30)), L"초기화");
    Txt(AddButton(IDC_SET_BTN_SAVE,   L"", saveX,   btnY, Sc(84), Sc(30)), L"확인");
    Txt(AddButton(IDC_SET_BTN_CANCEL, L"", cancelX, btnY, Sc(84), Sc(30)), L"취소");

    RebuildContentBrush();
    OnThemeChanged();
    SwitchTab(0);
}

void SettingsDialog::OnThemeChanged() {
    RebuildContentBrush();
    m_cmbFont.SetTheme(Theme());
    m_cmbSize.SetTheme(Theme());
    m_grid.SetTheme(Theme());
}

void SettingsDialog::SwitchTab(int tabIndex) {
    m_activeTab = tabIndex;

    int showGen = (tabIndex == 0) ? SW_SHOW : SW_HIDE;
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
    ShowWindow(m_lblSectionLang, showGen);
    ShowWindow(m_btnLangKo, showGen);
    ShowWindow(m_btnLangEn, showGen);

    m_grid.SetVisible(tabIndex == 1);
    ShowWindow(m_btnReset, tabIndex == 1 ? SW_SHOW : SW_HIDE);

    ShowWindow(m_lblSectionBookmark, showSp);
    ShowWindow(m_chkBmLineNum, showSp);
    ShowWindow(m_chkBmHighlight, showSp);
    ShowWindow(m_lblSectionMemo, showSp);
    ShowWindow(m_chkMemoLineNum, showSp);
    ShowWindow(m_chkMemoSyncScroll, showSp);
    ShowWindow(m_chkMemoHighlight, showSp);

    InvalidateRect(m_btnTabGeneral, nullptr, FALSE);
    InvalidateRect(m_btnTabShortcuts, nullptr, FALSE);
    InvalidateRect(m_btnTabSidePanel, nullptr, FALSE);
    InvalidateRect(m_hwnd, nullptr, TRUE);
}

void SettingsDialog::OnPaintContent(HDC hdc, const RECT& content) {
    const ThemeColors& c = Colors();
    const int sideW = Sc(kSideW);
    const int footerY = content.bottom - Sc(kFooterH);

    // 오른쪽 내용 영역은 에디터 색, 사이드바/푸터는 패널 색(기본 배경)
    RECT contentRc = { sideW, 0, content.right, footerY };
    HBRUSH cb = CreateSolidBrush(c.bgEditor);
    FillRect(hdc, &contentRc, cb);
    DeleteObject(cb);

    HPEN pen = CreatePen(PS_SOLID, 1, c.border);
    HPEN oldP = (HPEN)SelectObject(hdc, pen);
    MoveToEx(hdc, sideW, 0, nullptr);          LineTo(hdc, sideW, footerY);
    MoveToEx(hdc, 0, footerY, nullptr);        LineTo(hdc, content.right, footerY);

    auto hline = [&](int y) { MoveToEx(hdc, Sc(152), Sc(y), nullptr); LineTo(hdc, Sc(592), Sc(y)); };
    if (m_activeTab == 0) { hline(43); hline(125); hline(207); hline(313); }
    else if (m_activeTab == 2) { hline(43); hline(151); }

    SelectObject(hdc, oldP);
    DeleteObject(pen);
}

bool* SettingsDialog::CheckFlagFor(int id) {
    switch (id) {
    case IDC_SET_CHK_LINENUM:         return &m_working.showLineNumbers;
    case IDC_SET_CHK_SAVESESSION:     return &m_working.saveSession;
    case IDC_SET_CHK_BM_LINENUM:      return &m_working.bookmarkShowLineNum;
    case IDC_SET_CHK_BM_HIGHLIGHT:    return &m_working.bookmarkHighlightCurrent;
    case IDC_SET_CHK_MEMO_LINENUM:    return &m_working.memoShowLineNum;
    case IDC_SET_CHK_MEMO_SYNCSCROLL: return &m_working.memoSyncScroll;
    case IDC_SET_CHK_MEMO_HIGHLIGHT:  return &m_working.memoHighlightText;
    default: return nullptr;
    }
}

bool SettingsDialog::OnKey(UINT vk) {
    if (m_activeTab == 1 && m_grid.IsCapturing()) return m_grid.HandleKey(vk);   // 단축키 입력 중에는 Esc 도 "입력 취소"
    return UiDialog::OnKey(vk);
}

bool SettingsDialog::OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) {
    result = 0;
    switch (msg) {
    case WM_DRAWITEM: {
        auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
        if (!dis || dis->CtlType != ODT_BUTTON) return false;

        if (bool* flag = CheckFlagFor((int)dis->CtlID)) {
            HFONT of = (HFONT)SelectObject(dis->hDC, FontNormal());
            UiDrawCheckBox(dis, Theme(), *flag, Colors().bgEditor);
            SelectObject(dis->hDC, of);
            result = TRUE;
            return true;
        }
        if (dis->CtlID == IDC_SET_BTN_LANG_KO || dis->CtlID == IDC_SET_BTN_LANG_EN) {
            bool selected = (dis->CtlID == IDC_SET_BTN_LANG_KO) == (m_working.language == UiLang::Korean);
            HFONT of = (HFONT)SelectObject(dis->hDC, selected ? FontBold() : FontNormal());
            DrawFlatButtonBase(dis, Theme(), selected, false, false);
            SelectObject(dis->hDC, of);
            result = TRUE;
            return true;
        }
        bool isTab = (dis->CtlID == IDC_SET_TAB_GENERAL || dis->CtlID == IDC_SET_TAB_SHORTCUTS || dis->CtlID == IDC_SET_TAB_SIDEPANEL);
        if (isTab) {
            bool active = (dis->CtlID == IDC_SET_TAB_GENERAL && m_activeTab == 0) ||
                          (dis->CtlID == IDC_SET_TAB_SHORTCUTS && m_activeTab == 1) ||
                          (dis->CtlID == IDC_SET_TAB_SIDEPANEL && m_activeTab == 2);
            HFONT of = (HFONT)SelectObject(dis->hDC, active ? FontBold() : FontNormal());
            DrawFlatButtonBase(dis, Theme(), false, false, active, true);
            SelectObject(dis->hDC, of);
            result = TRUE;
            return true;
        }
        return false;       // 초기화/확인/취소 는 기반 클래스의 기본 플랫 버튼
    }

    case WM_CTLCOLORSTATIC: {
        HDC hdc = (HDC)wp;
        const ThemeColors& c = Colors();
        SetTextColor(hdc, c.textPrimary);
        SetBkColor(hdc, c.bgEditor);
        result = (LRESULT)(m_contentBrush ? m_contentBrush : nullptr);
        return m_contentBrush != nullptr;
    }

    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id == IDC_SET_TAB_GENERAL)   { SwitchTab(0); return true; }
        if (id == IDC_SET_TAB_SHORTCUTS) { SwitchTab(1); return true; }
        if (id == IDC_SET_TAB_SIDEPANEL) { SwitchTab(2); return true; }

        if (bool* flag = CheckFlagFor(id)) {              // 체크박스 토글
            *flag = !*flag;
            InvalidateRect(reinterpret_cast<HWND>(lp), nullptr, FALSE);
            return true;
        }
        if (id == IDC_SET_RAD_THEME_SYSTEM || id == IDC_SET_RAD_THEME_LIGHT || id == IDC_SET_RAD_THEME_DARK) {
            AppTheme t = (id == IDC_SET_RAD_THEME_SYSTEM) ? AppTheme::System
                       : (id == IDC_SET_RAD_THEME_LIGHT ? AppTheme::Light : AppTheme::Dark);
            m_working.theme = t;
            ChangeTheme(t);                               // 저장 전에도 설정창 색을 바로 바꿔 보여준다
            return true;
        }
        if (id == IDC_SET_BTN_RESET) {
            m_working.ResetShortcutsToDefault();
            RebuildShortcutRows();
            m_grid.SetRows(&m_rows);
            return true;
        }
        if (id == IDC_SET_BTN_LANG_KO || id == IDC_SET_BTN_LANG_EN) {
            UiLang lang = (id == IDC_SET_BTN_LANG_KO) ? UiLang::Korean : UiLang::English;
            if (lang != m_working.language) {
                m_working.language = lang;
                UiSetLanguage(lang);             // 설정창도 바로 선택한 언어로 바뀐다 (취소하면 되돌림)
                ApplyTexts();
            }
            InvalidateRect(m_btnLangKo, nullptr, FALSE);
            InvalidateRect(m_btnLangEn, nullptr, FALSE);
            return true;
        }
        if (id == IDC_SET_BTN_SAVE)   { EndModal(IDOK); return true; }
        if (id == IDC_SET_BTN_CANCEL) { EndModal(IDCANCEL); return true; }
        return false;
    }
    }
    return false;
}
