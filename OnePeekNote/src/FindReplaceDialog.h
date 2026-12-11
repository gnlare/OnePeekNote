#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <string>
#include <functional>
#include "Theme.h"

class FindReplaceDialog {
public:
    bool Create(HWND hOwner, HINSTANCE hInst);
    void Show(bool focusReplace = false);
    void Hide();
    HWND GetHwnd() const { return m_hwnd; }
    void SetTheme(AppTheme theme);
    void RefreshTexts();        // 언어가 바뀌었을 때 제목/라벨/버튼 텍스트 갱신

    std::function<void(const std::wstring&)> onFindNext;
    std::function<void(const std::wstring&, const std::wstring&)> onReplace;
    std::function<void(const std::wstring&, const std::wstring&)> onReplaceAll;

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT HandleMessage(UINT msg, WPARAM wp, LPARAM lp);

    std::wstring GetEditText(HWND hEdit) const;

    HWND m_owner = nullptr;
    HWND m_hwnd = nullptr;
    HWND m_editFind = nullptr;
    HWND m_editReplace = nullptr;
    HWND m_lblFind = nullptr;
    HWND m_lblReplace = nullptr;
    HWND m_btnFind = nullptr;
    HWND m_btnReplace = nullptr;
    HWND m_btnReplaceAll = nullptr;
    HFONT m_font = nullptr;
    HBRUSH m_bgBrush = nullptr;
    HBRUSH m_editBrush = nullptr;
    AppTheme m_theme = AppTheme::Light;
};
