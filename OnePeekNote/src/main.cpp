#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commctrl.h>
#include "MainWindow.h"

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "msimg32.lib")

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmdShow) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_WIN95_CLASSES | ICC_BAR_CLASSES | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

    // Load RichEdit 4.1 (MSFTEDIT_CLASS)
    HMODULE hRichEdit = LoadLibraryW(L"Msftedit.dll");
    if (!hRichEdit) {
        MessageBoxW(nullptr, L"Msftedit.dll을 로드할 수 없습니다.", L"오류", MB_ICONERROR);
        return -1;
    }

    MainWindow mainWnd;
    if (!mainWnd.Create(hInst, nCmdShow)) {
        FreeLibrary(hRichEdit);
        return -1;
    }

    MSG msg = {};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        // Check customizable global shortcuts first
        if (mainWnd.HandleShortcutMessage(msg)) {
            continue;
        }
        // Allow Tab/Enter/Esc inside modeless Find/Replace dialog while keeping main window interactive
        HWND hFind = mainWnd.GetFindDialogHwnd();
        if (hFind && IsWindowVisible(hFind) && IsDialogMessageW(hFind, &msg)) {
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    FreeLibrary(hRichEdit);
    return (int)msg.wParam;
}
