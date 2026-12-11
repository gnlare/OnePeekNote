#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <vector>
#include "Settings.h"
#include "ui/UiDialog.h"
#include "ui/UiFlatControls.h"
#include "ui/UiShortcutGrid.h"

// 설정창. 틀(프레임/모달 루프/DPI/테마)은 UiDialog, 단축키 편집은 UiShortcutGrid, 체크박스는 UiDrawCheckBox 를 쓴다.
// 이 클래스는 "어떤 항목을 보여주고 AppSettings 의 어느 필드에 연결할지"만 안다.
class SettingsDialog : public UiDialog {
public:

    // Returns true if user clicked OK and settings were updated
    bool ShowModal(HWND hParent, HINSTANCE hInst, AppSettings& inOutSettings);

protected:
    void OnCreateControls() override;
    void OnPaintContent(HDC hdc, const RECT& content) override;
    bool OnMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) override;
    bool OnKey(UINT vk) override;
    void OnThemeChanged() override;
    void OnDestroyResources() override;
    bool IsPrimaryButton(int id) const override;

private:
    void SwitchTab(int tabIndex); // 0 = General, 1 = Shortcuts, 2 = Side panel
    void RebuildShortcutRows();
    bool* CheckFlagFor(int id);
    void RebuildContentBrush();
    // 언어 전환 지원: 텍스트를 가진 컨트롤을 (HWND, 한국어 원문)으로 등록해 두고, 언어가 바뀌면 다시 설정한다
    HWND Txt(HWND h, const wchar_t* ko);
    void ApplyTexts();

    HBRUSH m_contentBrush = nullptr;

    // Left vertical tabs
    HWND m_btnTabGeneral = nullptr;
    HWND m_btnTabShortcuts = nullptr;
    HWND m_btnTabSidePanel = nullptr;
    int m_activeTab = 0;

    // General controls
    HWND m_lblSectionFont = nullptr;
    FlatComboBox m_cmbFont;
    FlatComboBox m_cmbSize;
    HWND m_lblSectionTheme = nullptr;
    HWND m_radThemeSystem = nullptr;
    HWND m_radThemeLight = nullptr;
    HWND m_radThemeDark = nullptr;
    HWND m_lblSectionOther = nullptr;
    HWND m_chkLineNumbers = nullptr;
    HWND m_chkSaveSession = nullptr;
    HWND m_lblSectionLang = nullptr;
    HWND m_btnLangKo = nullptr;
    HWND m_btnLangEn = nullptr;
    std::vector<std::pair<HWND, const wchar_t*>> m_texts;

    // Side panel controls
    HWND m_lblSectionBookmark = nullptr;
    HWND m_chkBmLineNum = nullptr;
    HWND m_chkBmHighlight = nullptr;
    HWND m_lblSectionMemo = nullptr;
    HWND m_chkMemoLineNum = nullptr;
    HWND m_chkMemoSyncScroll = nullptr;
    HWND m_chkMemoHighlight = nullptr;

    // Shortcut controls
    UiShortcutGrid m_grid;
    std::vector<UiShortcutRow> m_rows;

    // Bottom buttons
    HWND m_btnReset = nullptr;

    // Working copy (applied ONLY when OK is clicked)
    AppSettings m_working;
};
