#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <ole2.h>
#include <commctrl.h>
#include "MainWindow.h"
#include "Theme.h"
#include "ui/UiI18n.h"
#include "Strings_en.h"

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "uuid.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "msimg32.lib")

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmdShow) {
    // 시스템 DPI 인식: 주 모니터 배율에 맞춰 모든 크기를 Sc() 로 한 번만 키운다.
    // (모니터를 옮길 때의 재배치는 지원하지 않는 대신 레이아웃이 항상 일관된다)
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
    InitUiDpi();

    // 번역표 등록 + 임시로 윈도우 언어 적용 (설정 파일을 읽은 뒤 MainWindow::Create 에서 최종 언어로 다시 설정)
    RegisterAppTranslations();
    UiSetLanguage(UiDetectSystemLanguage());

    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_WIN95_CLASSES | ICC_BAR_CLASSES | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

    // RichEdit 의 TOM(ITextRange 앵커)·클립보드·드래그 처리를 위해 OLE 초기화
    OleInitialize(nullptr);

    // Load RichEdit 4.1 (MSFTEDIT_CLASS)
    HMODULE hRichEdit = LoadLibraryW(L"Msftedit.dll");
    if (!hRichEdit) {
        MessageBoxW(nullptr, Tr(L"Msftedit.dll을 로드할 수 없습니다."), Tr(L"오류"), MB_ICONERROR);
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
    OleUninitialize();
    return (int)msg.wParam;
}
