#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <vector>
#include <string>
#include "Theme.h"

class ColorPickerDialog {
public:
    struct Result {
        bool accepted = false;
        bool isDefaultOrNone = false;
        COLORREF color = RGB(0, 0, 0);
    };

    Result ShowModal(HWND hParent, HINSTANCE hInst, AppTheme theme, COLORREF initialColor, bool isBackColor);

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT HandleMessage(UINT msg, WPARAM wp, LPARAM lp);

    void CreateControls(HINSTANCE hInst);
    void PaintAll(HDC hdc);
    void RebuildSvBitmap();
    void UpdateInputsFromColor();
    void UpdateColorFromHex();
    void UpdateColorFromRgb();
    void SetRgb(COLORREF col, bool updateInputs = true);
    void SetHsv(double h, double s, double v, bool updateInputs = true);

    HWND m_hwnd = nullptr;
    HWND m_parent = nullptr;
    HINSTANCE m_hInst = nullptr;
    AppTheme m_theme = AppTheme::Light;
    bool m_isBackColor = false;

    HFONT m_font = nullptr;
    HFONT m_fontBold = nullptr;
    HFONT m_fontMono = nullptr;
    HBRUSH m_bgBrush = nullptr;
    HBRUSH m_editBrush = nullptr;

    HWND m_editHex = nullptr;
    HWND m_editR = nullptr;
    HWND m_editG = nullptr;
    HWND m_editB = nullptr;
    HWND m_btnDefault = nullptr;
    HWND m_btnEyedropper = nullptr;
    HWND m_btnAddCustom = nullptr;
    HWND m_btnOk = nullptr;
    HWND m_btnCancel = nullptr;

    HBITMAP m_svBmp = nullptr;
    double m_svHue = -1.0;

    double m_h = 224.0; // 0..360
    double m_s = 0.82;  // 0..1
    double m_v = 0.69;  // 0..1
    COLORREF m_color = RGB(30, 64, 175);

    bool m_dragSv = false;
    bool m_dragHue = false;
    bool m_dragTitle = false;
    bool m_eyedropper = false;
    POINT m_dragOffset = {};

    bool m_suppressEdit = false;
    bool m_accepted = false;
    bool m_isDefault = false;
    bool m_closed = false;
};

