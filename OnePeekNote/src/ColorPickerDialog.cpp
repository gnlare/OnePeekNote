#include "ColorPickerDialog.h"
#include <windowsx.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

static const wchar_t* kColorPickerClass = L"OnePeekColorPickerModal";

enum {
    IDC_CP_HEX = 5001,
    IDC_CP_R,
    IDC_CP_G,
    IDC_CP_B,
    IDC_CP_BTN_DEFAULT,
    IDC_CP_BTN_EYEDROP,
    IDC_CP_BTN_ADDCUSTOM,
    IDC_CP_BTN_OK,
    IDC_CP_BTN_CANCEL
};

static const int kClientW = 488;
static const int kClientH = 314;

static const COLORREF kPresets[35] = {
    RGB(0x00,0x00,0x00), RGB(0x40,0x40,0x40), RGB(0x80,0x80,0x80), RGB(0xBF,0xBF,0xBF), RGB(0xFF,0xFF,0xFF),
    RGB(0xFE,0xF3,0xC7), RGB(0x50,0xFA,0x7B), RGB(0x8B,0xE9,0xFD), RGB(0xBD,0x93,0xF9), RGB(0xFF,0x79,0xC6),
    RGB(0x1E,0x40,0xAF), RGB(0x25,0x63,0xEB), RGB(0x60,0xA5,0xFA), RGB(0x38,0xBD,0xF8), RGB(0x81,0x8C,0xF8),
    RGB(0x7C,0x3A,0xED), RGB(0x2D,0xD4,0xBF), RGB(0x16,0xA3,0x4A), RGB(0x15,0x80,0x3D), RGB(0xFF,0xB8,0x6C),
    RGB(0xFB,0xBF,0x24), RGB(0xF5,0x9E,0x0B), RGB(0xD9,0x77,0x06), RGB(0xB4,0x53,0x09), RGB(0xEA,0x58,0x0C),
    RGB(0xDC,0x26,0x26), RGB(0xE1,0x1D,0x48), RGB(0x88,0x13,0x37), RGB(0x4C,0x05,0x19), RGB(0x1A,0x1A,0x1A),
    RGB(0xFF,0x00,0x00), RGB(0x00,0xFF,0x00), RGB(0x00,0x00,0xFF), RGB(0x00,0xFF,0xFF), RGB(0xFF,0x00,0xFF)
};

static COLORREF g_customColors[5] = { 0, 0, 0, 0, 0 };
static bool g_customHas[5] = { false, false, false, false, false };
static int g_customNext = 0;

static void RgbToHsv(COLORREF c, double& h, double& s, double& v) {
    double r = GetRValue(c) / 255.0;
    double g = GetGValue(c) / 255.0;
    double b = GetBValue(c) / 255.0;
    double mx = std::max(r, std::max(g, b));
    double mn = std::min(r, std::min(g, b));
    double d = mx - mn;
    v = mx;
    s = (mx > 0.0) ? (d / mx) : 0.0;
    if (d == 0.0) {
        h = 0.0;
    } else if (mx == r) {
        h = 60.0 * std::fmod((g - b) / d + 6.0, 6.0);
    } else if (mx == g) {
        h = 60.0 * ((b - r) / d + 2.0);
    } else {
        h = 60.0 * ((r - g) / d + 4.0);
    }
}

static COLORREF HsvToRgb(double h, double s, double v) {
    h = std::fmod(h + 360.0, 360.0);
    double c = v * s;
    double x = c * (1.0 - std::fabs(std::fmod(h / 60.0, 2.0) - 1.0));
    double m = v - c;
    double r = 0, g = 0, b = 0;
    if (h < 60)       { r = c; g = x; b = 0; }
    else if (h < 120) { r = x; g = c; b = 0; }
    else if (h < 180) { r = 0; g = c; b = x; }
    else if (h < 240) { r = 0; g = x; b = c; }
    else if (h < 300) { r = x; g = 0; b = c; }
    else              { r = c; g = 0; b = x; }
    auto toB = [](double f) {
        int iv = (int)std::lround(f * 255.0);
        return (BYTE)std::max(0, std::min(255, iv));
    };
    return RGB(toB(r + m), toB(g + m), toB(b + m));
}

static const RECT kSvRect  = { 208, 18, 208 + 264, 18 + 156 };
static const RECT kHueRect = { 274, 188, 274 + 198, 188 + 12 };

static RECT GetPresetRect(int idx) {
    int r = idx / 5;
    int col = idx % 5;
    int x = 16 + col * 33;
    int y = 18 + r * 27;
    return { x, y, x + 28, y + 21 };
}

static RECT GetCustomRect(int idx) {
    int x = 16 + idx * 33;
    int y = 18 + 208;
    return { x, y, x + 28, y + 21 };
}

ColorPickerDialog::Result ColorPickerDialog::ShowModal(HWND hParent, HINSTANCE hInst, AppTheme theme, COLORREF initialColor, bool isBackColor) {
    m_parent = hParent;
    m_hInst = hInst;
    m_theme = theme;
    m_isBackColor = isBackColor;
    m_accepted = false;
    m_isDefault = false;
    m_closed = false;
    m_svHue = -1.0;

    SetRgb(initialColor, false);

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kColorPickerClass;
    RegisterClassExW(&wc);

    m_font = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, L"맑은 고딕");
    m_fontBold = CreateFontW(-13, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, L"맑은 고딕");
    m_fontMono = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        FIXED_PITCH | FF_MODERN, L"Consolas");

    RECT wr = { 0, 0, kClientW, kClientH };
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    DWORD exStyle = WS_EX_DLGMODALFRAME;
    AdjustWindowRectEx(&wr, style, FALSE, exStyle);
    int w = wr.right - wr.left;
    int h = wr.bottom - wr.top;

    RECT prc = {};
    GetWindowRect(hParent, &prc);
    int x = prc.left + ((prc.right - prc.left) - w) / 2;
    int y = prc.top + ((prc.bottom - prc.top) - h) / 2;

    m_hwnd = CreateWindowExW(
        exStyle,
        kColorPickerClass, L"색상 선택",
        style,
        x, y, w, h,
        hParent, nullptr, hInst, this);

    if (!m_hwnd) return {};

    ApplyWindowDarkTitleBar(m_hwnd, m_theme);
    ThemeColors c = GetThemeColors(m_theme);
    m_bgBrush = CreateSolidBrush(c.bgPanel);
    m_editBrush = CreateSolidBrush(c.bgControl);

    CreateControls(hInst);
    UpdateInputsFromColor();

    EnableWindow(hParent, FALSE);
    MSG msg;
    while (!m_closed && GetMessageW(&msg, nullptr, 0, 0)) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            if (m_eyedropper) {
                m_eyedropper = false;
                ReleaseCapture();
                SetCursor(LoadCursorW(nullptr, IDC_ARROW));
                continue;
            }
            m_accepted = false;
            m_closed = true;
            break;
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

    return Result{ m_accepted, m_isDefault, m_color };
}

void ColorPickerDialog::CreateControls(HINSTANCE hInst) {
    auto mkEdit = [&](int id, int x, int y, int w, int h, HFONT f) {
        HWND e = CreateWindowExW(0, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_CENTER | ES_AUTOHSCROLL,
            x + 2, y + 5, w - 4, h - 10, m_hwnd, reinterpret_cast<HMENU>((INT_PTR)id), hInst, nullptr);
        SendMessageW(e, WM_SETFONT, (WPARAM)f, TRUE);
        return e;
    };

    m_editHex = mkEdit(IDC_CP_HEX, 208, 216, 96, 28, m_fontMono);
    m_editR   = mkEdit(IDC_CP_R,   312, 216, 48, 28, m_font);
    m_editG   = mkEdit(IDC_CP_G,   366, 216, 48, 28, m_font);
    m_editB   = mkEdit(IDC_CP_B,   420, 216, 52, 28, m_font);

    auto mkBtn = [&](int id, const wchar_t* txt, int x, int y, int w, int h) {
        HWND b = CreateWindowExW(0, L"BUTTON", txt,
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
            x, y, w, h, m_hwnd, reinterpret_cast<HMENU>((INT_PTR)id), hInst, nullptr);
        SendMessageW(b, WM_SETFONT, (WPARAM)m_font, TRUE);
        AttachFlatButtonHover(b);
        return b;
    };

    m_btnDefault    = mkBtn(IDC_CP_BTN_DEFAULT,   L"기본값 / 색상 없음", 16,  266, 160, 28);
    m_btnEyedropper = mkBtn(IDC_CP_BTN_EYEDROP,   L"",                   240, 182, 24,  24);
    m_btnAddCustom  = mkBtn(IDC_CP_BTN_ADDCUSTOM, L"추가",               208, 266, 60,  28);
    m_btnOk         = mkBtn(IDC_CP_BTN_OK,        L"확인",               344, 266, 60,  28);
    m_btnCancel     = mkBtn(IDC_CP_BTN_CANCEL,    L"취소",               412, 266, 60,  28);
}

void ColorPickerDialog::SetRgb(COLORREF col, bool updateInputs) {
    m_color = col;
    RgbToHsv(col, m_h, m_s, m_v);
    if (updateInputs) UpdateInputsFromColor();
    if (m_hwnd) InvalidateRect(m_hwnd, nullptr, FALSE);
}

void ColorPickerDialog::SetHsv(double h, double s, double v, bool updateInputs) {
    m_h = std::fmod(h + 360.0, 360.0);
    m_s = std::max(0.0, std::min(1.0, s));
    m_v = std::max(0.0, std::min(1.0, v));
    m_color = HsvToRgb(m_h, m_s, m_v);
    if (updateInputs) UpdateInputsFromColor();
    if (m_hwnd) InvalidateRect(m_hwnd, nullptr, FALSE);
}

void ColorPickerDialog::UpdateInputsFromColor() {
    if (!m_editHex) return;
    m_suppressEdit = true;
    wchar_t hexBuf[16] = {};
    swprintf_s(hexBuf, L"#%02X%02X%02X", GetRValue(m_color), GetGValue(m_color), GetBValue(m_color));
    SetWindowTextW(m_editHex, hexBuf);
    SetWindowTextW(m_editR, std::to_wstring(GetRValue(m_color)).c_str());
    SetWindowTextW(m_editG, std::to_wstring(GetGValue(m_color)).c_str());
    SetWindowTextW(m_editB, std::to_wstring(GetBValue(m_color)).c_str());
    m_suppressEdit = false;
}

void ColorPickerDialog::UpdateColorFromHex() {
    if (m_suppressEdit) return;
    wchar_t buf[32] = {};
    GetWindowTextW(m_editHex, buf, 32);
    std::wstring s(buf);
    if (!s.empty() && s[0] == L'#') s = s.substr(1);
    if (s.size() == 6) {
        try {
            unsigned long v = std::stoul(s, nullptr, 16);
            m_color = RGB((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
            RgbToHsv(m_color, m_h, m_s, m_v);
            m_suppressEdit = true;
            SetWindowTextW(m_editR, std::to_wstring(GetRValue(m_color)).c_str());
            SetWindowTextW(m_editG, std::to_wstring(GetGValue(m_color)).c_str());
            SetWindowTextW(m_editB, std::to_wstring(GetBValue(m_color)).c_str());
            m_suppressEdit = false;
            InvalidateRect(m_hwnd, nullptr, FALSE);
        } catch (...) {}
    }
}

void ColorPickerDialog::UpdateColorFromRgb() {
    if (m_suppressEdit) return;
    auto readComp = [](HWND e) -> int {
        wchar_t buf[16] = {};
        GetWindowTextW(e, buf, 16);
        try { return std::max(0, std::min(255, std::stoi(buf))); } catch (...) { return 0; }
    };
    int r = readComp(m_editR);
    int g = readComp(m_editG);
    int b = readComp(m_editB);
    m_color = RGB(r, g, b);
    RgbToHsv(m_color, m_h, m_s, m_v);
    m_suppressEdit = true;
    wchar_t hexBuf[16] = {};
    swprintf_s(hexBuf, L"#%02X%02X%02X", r, g, b);
    SetWindowTextW(m_editHex, hexBuf);
    m_suppressEdit = false;
    InvalidateRect(m_hwnd, nullptr, FALSE);
}

void ColorPickerDialog::RebuildSvBitmap() {
    if (m_svBmp && std::fabs(m_svHue - m_h) < 0.05) return;
    if (m_svBmp) { DeleteObject(m_svBmp); m_svBmp = nullptr; }
    m_svHue = m_h;

    int w = kSvRect.right - kSvRect.left;
    int h = kSvRect.bottom - kSvRect.top;
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    DWORD* bits = nullptr;
    HDC screenDC = GetDC(nullptr);
    m_svBmp = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, reinterpret_cast<void**>(&bits), nullptr, 0);
    ReleaseDC(nullptr, screenDC);
    if (!m_svBmp || !bits) return;

    COLORREF pure = HsvToRgb(m_h, 1.0, 1.0);
    int pr = GetRValue(pure), pg = GetGValue(pure), pb = GetBValue(pure);

    for (int y = 0; y < h; ++y) {
        double val = 1.0 - (double)y / (h - 1);
        for (int x = 0; x < w; ++x) {
            double sat = (double)x / (w - 1);
            int r = (int)std::lround((255.0 * (1.0 - sat) + pr * sat) * val);
            int g = (int)std::lround((255.0 * (1.0 - sat) + pg * sat) * val);
            int b = (int)std::lround((255.0 * (1.0 - sat) + pb * sat) * val);
            bits[y * w + x] = (0xFFu << 24) | ((DWORD)r << 16) | ((DWORD)g << 8) | (DWORD)b;
        }
    }
}

void ColorPickerDialog::PaintAll(HDC hdc) {
    RECT rc = { 0, 0, kClientW, kClientH };
    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, kClientW, kClientH);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, bmp);

    ThemeColors c = GetThemeColors(m_theme);
    HBRUSH bgBr = CreateSolidBrush(c.bgPanel);
    FillRect(memDC, &rc, bgBr);
    DeleteObject(bgBr);

    HPEN bPen = CreatePen(PS_SOLID, 1, c.border);
    HPEN oldPen = (HPEN)SelectObject(memDC, bPen);
    HBRUSH oldBr = (HBRUSH)SelectObject(memDC, GetStockObject(NULL_BRUSH));
    MoveToEx(memDC, 192, 8, nullptr);
    LineTo(memDC, 192, kClientH - 8);

    // Preset swatches (35, flat rectangles)
    for (int i = 0; i < 35; ++i) {
        RECT sr = GetPresetRect(i);
        HBRUSH sb = CreateSolidBrush(kPresets[i]);
        bool isSel = (kPresets[i] == m_color);
        HPEN sp = CreatePen(PS_SOLID, isSel ? 2 : 1, isSel ? c.textPrimary : c.border);
        SelectObject(memDC, sb);
        SelectObject(memDC, sp);
        Rectangle(memDC, sr.left, sr.top, sr.right, sr.bottom);
        DeleteObject(sb);
        DeleteObject(sp);
    }

    // Left divider
    SelectObject(memDC, bPen);
    MoveToEx(memDC, 16, 18 + 196, nullptr);
    LineTo(memDC, 176, 18 + 196);

    // Custom swatches (5, flat rectangles)
    for (int i = 0; i < 5; ++i) {
        RECT cr = GetCustomRect(i);
        if (g_customHas[i]) {
            HBRUSH cb = CreateSolidBrush(g_customColors[i]);
            bool isSel = (g_customColors[i] == m_color);
            HPEN cp = CreatePen(PS_SOLID, isSel ? 2 : 1, isSel ? c.textPrimary : c.border);
            SelectObject(memDC, cb);
            SelectObject(memDC, cp);
            Rectangle(memDC, cr.left, cr.top, cr.right, cr.bottom);
            DeleteObject(cb);
            DeleteObject(cp);
        } else {
            HBRUSH cb = CreateSolidBrush(c.bgControl);
            HPEN cp = CreatePen(PS_DOT, 1, c.border);
            SelectObject(memDC, cb);
            SelectObject(memDC, cp);
            SetBkColor(memDC, c.bgPanel);
            Rectangle(memDC, cr.left, cr.top, cr.right, cr.bottom);
            DeleteObject(cb);
            DeleteObject(cp);
        }
    }

    // SV Gradient Box
    RebuildSvBitmap();
    if (m_svBmp) {
        HDC svDC = CreateCompatibleDC(memDC);
        HBITMAP oldSv = (HBITMAP)SelectObject(svDC, m_svBmp);
        BitBlt(memDC, kSvRect.left, kSvRect.top,
            kSvRect.right - kSvRect.left, kSvRect.bottom - kSvRect.top,
            svDC, 0, 0, SRCCOPY);
        SelectObject(svDC, oldSv);
        DeleteDC(svDC);
    }
    SelectObject(memDC, bPen);
    SelectObject(memDC, GetStockObject(NULL_BRUSH));
    Rectangle(memDC, kSvRect.left, kSvRect.top, kSvRect.right, kSvRect.bottom);

    // SV Handle
    int svX = kSvRect.left + (int)std::lround(m_s * (kSvRect.right - kSvRect.left - 1));
    int svY = kSvRect.top + (int)std::lround((1.0 - m_v) * (kSvRect.bottom - kSvRect.top - 1));
    HPEN wPen = CreatePen(PS_SOLID, 2, RGB(255, 255, 255));
    HPEN kPen = CreatePen(PS_SOLID, 1, RGB(0, 0, 0));
    SelectObject(memDC, wPen);
    Ellipse(memDC, svX - 6, svY - 6, svX + 7, svY + 7);
    SelectObject(memDC, kPen);
    Ellipse(memDC, svX - 5, svY - 5, svX + 6, svY + 6);
    DeleteObject(wPen);
    DeleteObject(kPen);

    // Preview Swatch (24x24 at 208, 182)
    RECT prevRc = { 208, 182, 232, 206 };
    HBRUSH prevBr = CreateSolidBrush(m_color);
    SelectObject(memDC, prevBr);
    SelectObject(memDC, bPen);
    Rectangle(memDC, prevRc.left, prevRc.top, prevRc.right, prevRc.bottom);
    DeleteObject(prevBr);

    // Hue Slider (182x12 at 290, 196)
    int hw = kHueRect.right - kHueRect.left;
    for (int x = 0; x < hw; ++x) {
        double hue = (double)x / (hw - 1) * 360.0;
        HPEN hp = CreatePen(PS_SOLID, 1, HsvToRgb(hue, 1.0, 1.0));
        SelectObject(memDC, hp);
        MoveToEx(memDC, kHueRect.left + x, kHueRect.top, nullptr);
        LineTo(memDC, kHueRect.left + x, kHueRect.bottom);
        DeleteObject(hp);
    }
    SelectObject(memDC, bPen);
    SelectObject(memDC, GetStockObject(NULL_BRUSH));
    Rectangle(memDC, kHueRect.left, kHueRect.top, kHueRect.right, kHueRect.bottom);

    int hx = kHueRect.left + (int)std::lround((m_h / 360.0) * (hw - 1));
    int hy = (kHueRect.top + kHueRect.bottom) / 2;
    HBRUSH hBr = CreateSolidBrush(HsvToRgb(m_h, 1.0, 1.0));
    HPEN hwPen = CreatePen(PS_SOLID, 2, RGB(255, 255, 255));
    SelectObject(memDC, hBr);
    SelectObject(memDC, hwPen);
    Ellipse(memDC, hx - 6, hy - 6, hx + 7, hy + 7);
    DeleteObject(hBr);
    DeleteObject(hwPen);

    // Input boxes flat borders
    HBRUSH eb = CreateSolidBrush(c.bgControl);
    HPEN hexPen = CreatePen(PS_SOLID, 1, c.textSecondary);
    SelectObject(memDC, eb);
    SelectObject(memDC, hexPen);
    Rectangle(memDC, 208, 216, 304, 244);
    SelectObject(memDC, bPen);
    Rectangle(memDC, 312, 216, 360, 244);
    Rectangle(memDC, 366, 216, 414, 244);
    Rectangle(memDC, 420, 216, 472, 244);
    DeleteObject(eb);
    DeleteObject(hexPen);

    SelectObject(memDC, oldBr);
    SelectObject(memDC, oldPen);
    DeleteObject(bPen);

    BitBlt(hdc, 0, 0, kClientW, kClientH, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDC);
}

LRESULT CALLBACK ColorPickerDialog::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    ColorPickerDialog* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = reinterpret_cast<ColorPickerDialog*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->m_hwnd = hwnd;
    } else {
        self = reinterpret_cast<ColorPickerDialog*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->HandleMessage(msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT ColorPickerDialog::HandleMessage(UINT msg, WPARAM wp, LPARAM lp) {
    ThemeColors c = GetThemeColors(m_theme);

    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(m_hwnd, &ps);
        PaintAll(hdc);
        EndPaint(m_hwnd, &ps);
        return 0;
    }
    case WM_CTLCOLOREDIT: {
        HDC hdc = (HDC)wp;
        SetTextColor(hdc, c.textPrimary);
        SetBkColor(hdc, c.bgControl);
        return (LRESULT)m_editBrush;
    }
    case WM_DRAWITEM: {
        auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
        if (!dis || dis->CtlType != ODT_BUTTON) break;

        if (dis->CtlID == IDC_CP_BTN_EYEDROP) {
            DrawFlatButtonBase(dis, m_theme, false, false, false);
            int cx = (dis->rcItem.left + dis->rcItem.right) / 2;
            int cy = (dis->rcItem.top + dis->rcItem.bottom) / 2;
            HPEN ip = CreatePen(PS_SOLID, 1, c.textPrimary);
            HPEN oip = (HPEN)SelectObject(dis->hDC, ip);
            MoveToEx(dis->hDC, cx - 5, cy + 5, nullptr);
            LineTo(dis->hDC, cx + 3, cy - 3);
            MoveToEx(dis->hDC, cx + 1, cy - 5, nullptr);
            LineTo(dis->hDC, cx + 5, cy - 1);
            MoveToEx(dis->hDC, cx + 3, cy - 3, nullptr);
            LineTo(dis->hDC, cx + 5, cy - 5);
            SelectObject(dis->hDC, oip);
            DeleteObject(ip);
        } else if (dis->CtlID == IDC_CP_BTN_DEFAULT) {
            DrawFlatButtonBase(dis, m_theme, false, false, false);
            int sy = (dis->rcItem.top + dis->rcItem.bottom) / 2 - 7;
            RECT sw = { dis->rcItem.left + 14, sy, dis->rcItem.left + 28, sy + 14 };
            HBRUSH sb = CreateSolidBrush(c.bgEditor);
            HPEN sp = CreatePen(PS_SOLID, 1, c.textSecondary);
            HBRUSH oldB = (HBRUSH)SelectObject(dis->hDC, sb);
            HPEN oldP = (HPEN)SelectObject(dis->hDC, sp);
            Rectangle(dis->hDC, sw.left, sw.top, sw.right, sw.bottom);
            SelectObject(dis->hDC, oldB);
            SelectObject(dis->hDC, oldP);
            DeleteObject(sb);
            DeleteObject(sp);

            HPEN rp = CreatePen(PS_SOLID, 1, RGB(220, 60, 60));
            oldP = (HPEN)SelectObject(dis->hDC, rp);
            MoveToEx(dis->hDC, sw.left + 1, sw.bottom - 2, nullptr);
            LineTo(dis->hDC, sw.right - 1, sw.top + 1);
            SelectObject(dis->hDC, oldP);
            DeleteObject(rp);

            // Re-draw full text cleanly over DrawFlatButtonBase
            SetBkMode(dis->hDC, TRANSPARENT);
            SetTextColor(dis->hDC, c.textPrimary);
            // Clear text area drawn by DrawFlatButtonBase first?
            // Instead draw flat base without text by filling and framing directly:
            bool hover = GetPropW(dis->hwndItem, L"OPN_HOVER") != nullptr;
            bool pressed = (dis->itemState & ODS_SELECTED) != 0;
            COLORREF bg = pressed ? c.closeHoverBg : (hover ? c.bgTabHover : c.bgControl);
            HBRUSH bgB = CreateSolidBrush(bg);
            FillRect(dis->hDC, &dis->rcItem, bgB);
            DeleteObject(bgB);
            HPEN frP = CreatePen(PS_SOLID, 1, c.border);
            oldP = (HPEN)SelectObject(dis->hDC, frP);
            oldB = (HBRUSH)SelectObject(dis->hDC, GetStockObject(NULL_BRUSH));
            Rectangle(dis->hDC, dis->rcItem.left, dis->rcItem.top, dis->rcItem.right, dis->rcItem.bottom);
            SelectObject(dis->hDC, oldB);
            SelectObject(dis->hDC, oldP);
            DeleteObject(frP);

            HBRUSH sb2 = CreateSolidBrush(c.bgEditor);
            HPEN sp2 = CreatePen(PS_SOLID, 1, c.textSecondary);
            oldB = (HBRUSH)SelectObject(dis->hDC, sb2);
            oldP = (HPEN)SelectObject(dis->hDC, sp2);
            Rectangle(dis->hDC, sw.left, sw.top, sw.right, sw.bottom);
            SelectObject(dis->hDC, oldB);
            SelectObject(dis->hDC, oldP);
            DeleteObject(sb2);
            DeleteObject(sp2);

            HPEN rp2 = CreatePen(PS_SOLID, 1, RGB(220, 60, 60));
            oldP = (HPEN)SelectObject(dis->hDC, rp2);
            MoveToEx(dis->hDC, sw.left + 1, sw.bottom - 2, nullptr);
            LineTo(dis->hDC, sw.right - 1, sw.top + 1);
            SelectObject(dis->hDC, oldP);
            DeleteObject(rp2);

            RECT tr = { dis->rcItem.left + 34, dis->rcItem.top, dis->rcItem.right - 6, dis->rcItem.bottom };
            DrawTextW(dis->hDC, L"기본값 / 색상 없음", -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        } else {
            bool isPrimary = (dis->CtlID == IDC_CP_BTN_OK);
            DrawFlatButtonBase(dis, m_theme, isPrimary, false, false);
        }
        return TRUE;
    }
    case WM_LBUTTONDOWN: {
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        if (m_eyedropper) {
            POINT spt = pt;
            ClientToScreen(m_hwnd, &spt);
            HDC sc = GetDC(nullptr);
            COLORREF picked = GetPixel(sc, spt.x, spt.y);
            ReleaseDC(nullptr, sc);
            m_eyedropper = false;
            ReleaseCapture();
            SetCursor(LoadCursorW(nullptr, IDC_ARROW));
            if (picked != CLR_INVALID) SetRgb(picked);
            return 0;
        }
        for (int i = 0; i < 35; ++i) {
            RECT r = GetPresetRect(i);
            if (PtInRect(&r, pt)) {
                SetRgb(kPresets[i]);
                return 0;
            }
        }
        for (int i = 0; i < 5; ++i) {
            RECT r = GetCustomRect(i);
            if (PtInRect(&r, pt) && g_customHas[i]) {
                SetRgb(g_customColors[i]);
                return 0;
            }
        }
        if (PtInRect(&kSvRect, pt)) {
            m_dragSv = true;
            SetCapture(m_hwnd);
            double s = (double)(pt.x - kSvRect.left) / (kSvRect.right - kSvRect.left - 1);
            double v = 1.0 - (double)(pt.y - kSvRect.top) / (kSvRect.bottom - kSvRect.top - 1);
            SetHsv(m_h, s, v);
            return 0;
        }
        if (PtInRect(&kHueRect, pt) || (pt.x >= kHueRect.left && pt.x <= kHueRect.right && pt.y >= kHueRect.top - 4 && pt.y <= kHueRect.bottom + 4)) {
            m_dragHue = true;
            SetCapture(m_hwnd);
            double h = (double)(pt.x - kHueRect.left) / (kHueRect.right - kHueRect.left - 1) * 360.0;
            SetHsv(h, m_s, m_v);
            return 0;
        }
        return 0;
    }
    case WM_MOUSEMOVE: {
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        if (m_dragSv) {
            int cx = std::max((int)kSvRect.left, std::min((int)kSvRect.right - 1, (int)pt.x));
            int cy = std::max((int)kSvRect.top, std::min((int)kSvRect.bottom - 1, (int)pt.y));
            double s = (double)(cx - kSvRect.left) / (kSvRect.right - kSvRect.left - 1);
            double v = 1.0 - (double)(cy - kSvRect.top) / (kSvRect.bottom - kSvRect.top - 1);
            SetHsv(m_h, s, v);
            return 0;
        }
        if (m_dragHue) {
            int cx = std::max((int)kHueRect.left, std::min((int)kHueRect.right - 1, (int)pt.x));
            double h = (double)(cx - kHueRect.left) / (kHueRect.right - kHueRect.left - 1) * 360.0;
            SetHsv(h, m_s, m_v);
            return 0;
        }
        return 0;
    }
    case WM_LBUTTONUP:
        if (m_dragSv || m_dragHue) {
            m_dragSv = false;
            m_dragHue = false;
            ReleaseCapture();
        }
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(wp);
        int code = HIWORD(wp);
        if (code == EN_CHANGE) {
            if (id == IDC_CP_HEX) UpdateColorFromHex();
            else if (id == IDC_CP_R || id == IDC_CP_G || id == IDC_CP_B) UpdateColorFromRgb();
            return 0;
        }
        if (id == IDC_CP_BTN_DEFAULT) {
            m_isDefault = true;
            m_accepted = true;
            m_closed = true;
            return 0;
        }
        if (id == IDC_CP_BTN_EYEDROP) {
            m_eyedropper = true;
            SetCapture(m_hwnd);
            SetCursor(LoadCursorW(nullptr, IDC_CROSS));
            return 0;
        }
        if (id == IDC_CP_BTN_ADDCUSTOM) {
            g_customColors[g_customNext] = m_color;
            g_customHas[g_customNext] = true;
            g_customNext = (g_customNext + 1) % 5;
            InvalidateRect(m_hwnd, nullptr, FALSE);
            return 0;
        }
        if (id == IDC_CP_BTN_OK) {
            m_isDefault = false;
            m_accepted = true;
            m_closed = true;
            return 0;
        }
        if (id == IDC_CP_BTN_CANCEL) {
            m_accepted = false;
            m_closed = true;
            return 0;
        }
        return 0;
    }
    case WM_CLOSE:
        m_accepted = false;
        m_closed = true;
        return 0;
    case WM_DESTROY:
        if (m_svBmp) { DeleteObject(m_svBmp); m_svBmp = nullptr; }
        if (m_font) { DeleteObject(m_font); m_font = nullptr; }
        if (m_fontBold) { DeleteObject(m_fontBold); m_fontBold = nullptr; }
        if (m_fontMono) { DeleteObject(m_fontMono); m_fontMono = nullptr; }
        if (m_bgBrush) { DeleteObject(m_bgBrush); m_bgBrush = nullptr; }
        if (m_editBrush) { DeleteObject(m_editBrush); m_editBrush = nullptr; }
        return 0;
    }
    return DefWindowProcW(m_hwnd, msg, wp, lp);
}
