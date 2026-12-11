#pragma once
#include "ui/UiI18n.h"
// MainWindow 구현 파일들이 공유하는 내부 헤더 (외부에 노출하지 않는다)
#include "MainWindow.h"
#include "ui/UiMessageBox.h"
#include "SettingsDialog.h"
#include "ColorPickerDialog.h"
#include "../res/resource.h"
#include <commctrl.h>
#include <commdlg.h>
#include <richedit.h>
#include <shellapi.h>
#include <shlobj.h>
#include <ole2.h>
#include <algorithm>
#include <unordered_set>
#include <climits>
#include <cmath>

inline constexpr const wchar_t* kMainWndClass = L"OnePeekNoteMainWindow";
inline constexpr const wchar_t* kRefContainerClass = L"OnePeekNoteRefContainer";
inline constexpr const wchar_t* kLineGutterClass = L"OnePeekNoteLineGutter";
inline constexpr const wchar_t* kFloatingRefClass = L"OnePeekNoteFloatingRef";
inline constexpr const wchar_t* kMinimapClass = L"OnePeekNoteMinimap";

enum {
    IDC_TB_FILE = 1001,
    IDC_TB_NEW,
    IDC_TB_OPEN,
    IDC_TB_SAVE,
    IDC_TB_FIND,
    IDC_TB_TOC,
    IDC_TB_REF,
    IDC_TB_MEMO,
    IDC_TB_MINIMAP,
    IDC_TB_SETTINGS,
    IDC_TB_FONT,
    IDC_TB_SIZE,
    IDC_TB_BOLD,
    IDC_TB_ITALIC,
    IDC_TB_TEXTCOLOR,
    IDC_TB_BACKCOLOR,

    IDC_DOC_TABBAR = 1100,
    IDC_MAIN_EDITOR,
    IDC_TOC_LIST,
    IDC_REF_TABBAR,
    IDC_REF_EDITOR,
    IDC_MEMO_LIST,
    IDC_MEMO_EDIT,
    IDC_TOC_SEARCH_EDIT,
    IDC_MEMO_SEARCH_EDIT,
    IDC_REF_SEARCH_EDIT,

    IDM_FILE_NEW = 2001,
    IDM_FILE_OPEN,
    IDM_FILE_REOPEN,
    IDM_FILE_SAVE,
    IDM_FILE_SAVEAS,
    IDM_FILE_CLOSE,
    IDM_FILE_CLOSEALL,
    IDM_FILE_EXIT,
    IDM_TEXTCOLOR_DEFAULT,
    IDM_TEXTCOLOR_PICK,
    IDM_TOC_SELECT_RANGE,
    IDM_TOC_DELETE,
    IDM_EDITOR_CLEAR_FORMAT,
    IDM_EDITOR_ADD_MEMO,
    IDM_MEMO_DELETE,
    IDM_BM_EXPAND_ALL,
    IDM_BM_COLLAPSE_ALL,
    IDM_BM_TOGGLE_LINENUM,
    IDM_BM_TOGGLE_HIGHLIGHT,
    IDM_MEMO_EXPAND_ALL,
    IDM_MEMO_COLLAPSE_ALL,
    IDM_MEMO_TOGGLE_LINENUM,
    IDM_MEMO_TOGGLE_SYNCSCROLL,
    IDM_MEMO_TOGGLE_HIGHLIGHT,
    IDC_FLOAT_REF_ATTACH = 2050,
    IDC_FLOAT_REF_EDITOR = 2051,
    IDM_RECENT_BASE = 2100 // up to 2109
};

inline constexpr UINT_PTR kTimerAnchor   = 101;   // 편집 후 250ms 동안 입력이 멈추면 책갈피/메모 동기화
inline constexpr UINT_PTR kTimerAutoSave = 102;   // 30초마다 변경 여부 확인 후 세션 자동 저장
#define kToolbarHeight Sc(40)
#define kTabBarHeight Sc(32)

inline std::wstring GetSessionFilePath() {
    std::wstring cfg = GetSettingsFilePath();
    size_t dot = cfg.find_last_of(L'.');
    if (dot != std::wstring::npos) return cfg.substr(0, dot) + L".session";
    return cfg + L".session";
}

inline void AdaptRichEditDefaultTextColor(HWND hRe, AppTheme theme) {
    if (!hRe) return;
    GETTEXTLENGTHEX gtl = { GTL_DEFAULT, 1200 };
    int totalLen = (int)SendMessageW(hRe, EM_GETTEXTLENGTHEX, (WPARAM)&gtl, 0);
    if (totalLen <= 0) return;

    ThemeColors c = GetThemeColors(theme);
    COLORREF otherDefault = (ResolveTheme(theme) == AppTheme::Dark) ? RGB(0, 0, 0) : RGB(255, 255, 255);

    CHARRANGE oldSel = {};
    SendMessageW(hRe, EM_EXGETSEL, 0, (LPARAM)&oldSel);
    int firstVis = (int)SendMessageW(hRe, EM_GETFIRSTVISIBLELINE, 0, 0);
    SendMessageW(hRe, WM_SETREDRAW, FALSE, 0);

    CHARFORMAT2W upd = {};
    upd.cbSize = sizeof(upd);
    upd.dwMask = CFM_COLOR;
    upd.dwEffects = 0;
    upd.crTextColor = c.editorTextDefault;

    int cp = 0;
    while (cp < totalLen) {
        CHARRANGE r = { cp, totalLen };
        SendMessageW(hRe, EM_EXSETSEL, 0, (LPARAM)&r);
        CHARFORMAT2W cf = {};
        cf.cbSize = sizeof(cf);
        SendMessageW(hRe, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);

        int runEnd = totalLen;
        if (!(cf.dwMask & CFM_COLOR)) {
            int lo = cp + 1, hi = totalLen;
            while (lo < hi) {
                int mid = lo + (hi - lo + 1) / 2;
                CHARRANGE tr = { cp, mid };
                SendMessageW(hRe, EM_EXSETSEL, 0, (LPARAM)&tr);
                CHARFORMAT2W tcf = {};
                tcf.cbSize = sizeof(tcf);
                SendMessageW(hRe, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&tcf);
                if (tcf.dwMask & CFM_COLOR) lo = mid;
                else hi = mid - 1;
            }
            runEnd = lo;
            CHARRANGE rr = { cp, runEnd };
            SendMessageW(hRe, EM_EXSETSEL, 0, (LPARAM)&rr);
            cf = {};
            cf.cbSize = sizeof(cf);
            SendMessageW(hRe, EM_GETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
        }

        if ((cf.dwMask & CFM_COLOR) && ((cf.dwEffects & CFE_AUTOCOLOR) || cf.crTextColor == otherDefault)) {
            SendMessageW(hRe, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&upd);
        }
        cp = (std::max)(cp + 1, runEnd);
    }

    SendMessageW(hRe, EM_EXSETSEL, 0, (LPARAM)&oldSel);
    int curVis = (int)SendMessageW(hRe, EM_GETFIRSTVISIBLELINE, 0, 0);
    if (curVis != firstVis) {
        SendMessageW(hRe, EM_LINESCROLL, 0, firstVis - curVis);
    }
    SendMessageW(hRe, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(hRe, nullptr, FALSE);
}

inline std::wstring ParaTextOf(ITextDocument* tom, long cp) {
    std::wstring out;
    if (!tom) return out;
    ITextRange* r = nullptr;
    if (FAILED(tom->Range(cp, cp, &r)) || !r) return out;
    long delta = 0, st = cp, en = cp;
    r->Expand(4, &delta);
    r->GetStart(&st);
    r->GetEnd(&en);
    if (en - st > 200) r->SetEnd(st + 200);     // 아주 긴 문단도 앞부분만 읽는다
    BSTR b = nullptr;
    if (SUCCEEDED(r->GetText(&b)) && b) { out = b; SysFreeString(b); }
    r->Release();
    size_t cutAt = out.find_first_of(L"\r\n\v\f");
    if (cutAt != std::wstring::npos) out.erase(cutAt);
    size_t a = out.find_first_not_of(L" \t\u3000");
    if (a == std::wstring::npos) return L"";
    size_t z = out.find_last_not_of(L" \t\u3000");
    return out.substr(a, z - a + 1);
}

inline long ParaEndOf(ITextDocument* tom, long cp) {
    if (!tom) return cp;
    ITextRange* r = nullptr;
    if (FAILED(tom->Range(cp, cp, &r)) || !r) return cp;
    long delta = 0, en = cp;
    r->Expand(4, &delta);
    r->GetEnd(&en);
    r->Release();
    return en;
}

inline long ParaNumberOf(ITextDocument* tom, long cp) {
    if (!tom) return 0;
    ITextRange* r = nullptr;
    if (FAILED(tom->Range(cp, cp, &r)) || !r) return 0;
    long idx = 0;
    r->GetIndex(4, &idx);
    r->Release();
    return idx;   // 1부터 시작
}

inline long TextLengthOf(HWND edit) {
    GETTEXTLENGTHEX gtl = { GTL_DEFAULT, 1200 };
    return (long)SendMessageW(edit, EM_GETTEXTLENGTHEX, (WPARAM)&gtl, 0);
}

inline size_t FindCaseInsensitive(const std::wstring& haystack, const std::wstring& needle, size_t start = 0) {
    if (needle.empty() || start >= haystack.size()) return std::wstring::npos;
    std::wstring h = haystack, n = needle;
    CharLowerBuffW(&h[0], (DWORD)h.size());
    CharLowerBuffW(&n[0], (DWORD)n.size());
    return h.find(n, start);
}

