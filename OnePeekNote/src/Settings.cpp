#include "Settings.h"
#include <fstream>
#include <sstream>
#include <algorithm>

static std::string WStringToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int sz = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string out(sz, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &out[0], sz, nullptr, nullptr);
    return out;
}

static std::wstring Utf8ToWString(const std::string& s) {
    if (s.empty()) return {};
    int sz = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring out(sz, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &out[0], sz);
    return out;
}

std::wstring GetSystemDefaultFontName() {
    NONCLIENTMETRICSW ncm = {};
    ncm.cbSize = sizeof(ncm);
    if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0) &&
        ncm.lfMessageFont.lfFaceName[0] != 0) {
        return ncm.lfMessageFont.lfFaceName;
    }
    return L"맑은 고딕";
}

AppSettings::AppSettings() {
    defaultFontName = GetSystemDefaultFontName();
    ResetShortcutsToDefault();
}

void AppSettings::ResetShortcutsToDefault() {
    shortcuts = {
        { ActionId::NewFile,       L"새 파일",           { MOD_CONTROL, 'N' }, {} },
        { ActionId::OpenFile,      L"열기",              { MOD_CONTROL, 'O' }, {} },
        { ActionId::ReopenFile,    L"다시 열기",         { MOD_CONTROL | MOD_SHIFT, 'R' }, {} },
        { ActionId::SaveFile,      L"저장",              { MOD_CONTROL, 'S' }, {} },
        { ActionId::SaveAsFile,    L"새 파일로 저장",    { MOD_CONTROL | MOD_SHIFT, 'S' }, {} },
        { ActionId::CloseAll,      L"모두 닫기",         { MOD_CONTROL | MOD_SHIFT, 'W' }, {} },
        { ActionId::Find,          L"찾기",              { MOD_CONTROL, 'F' }, {} },
        { ActionId::Replace,       L"바꾸기",            { MOD_CONTROL, 'H' }, {} },
        { ActionId::ToggleToc,     L"책갈피 보기",       { MOD_ALT, '2' }, { 0, VK_F2 } },
        { ActionId::ToggleRef,     L"참고 보기",         { MOD_ALT, '3' }, { 0, VK_F3 } },
        { ActionId::AddTocHeading, L"책갈피 추가",       { 0, VK_F9 }, {} },
        { ActionId::PrevBookmark,  L"이전 책갈피 이동",  { MOD_ALT, VK_PRIOR }, { MOD_ALT, VK_UP } },
        { ActionId::NextBookmark,  L"다음 책갈피 이동",  { MOD_ALT, VK_NEXT },  { MOD_ALT, VK_DOWN } },
        { ActionId::ToggleMemo,    L"메모 보기",         { MOD_ALT, '4' }, { 0, VK_F4 } },
        { ActionId::AddMemo,       L"메모 추가",         { MOD_CONTROL, 'M' }, {} },
        { ActionId::ToggleMinimap, L"미니맵 보기",       { MOD_ALT, '5' }, { 0, VK_F5 } },
        { ActionId::ToggleBold,    L"굵게 (Bold)",       { MOD_CONTROL, 'B' }, {} },
        { ActionId::ToggleItalic,  L"기울임 (Italic)",   { MOD_CONTROL, 'I' }, {} },
        { ActionId::OpenSettings,  L"설정 열기",         { MOD_CONTROL, VK_OEM_COMMA }, {} },
        { ActionId::CloseTab,      L"현재 탭 닫기",      { MOD_CONTROL, 'W' }, {} }
    };
}

void AppSettings::AddRecentFile(const std::wstring& path) {
    if (path.empty()) return;
    recentFiles.erase(std::remove(recentFiles.begin(), recentFiles.end(), path), recentFiles.end());
    recentFiles.insert(recentFiles.begin(), path);
    if (recentFiles.size() > 10) {
        recentFiles.resize(10);
    }
}

bool AppSettings::MatchAction(UINT modifiers, UINT vk, ActionId& outAction) const {
    if (vk == 0) return false;
    KeyChord target{ modifiers, vk };
    for (const auto& sc : shortcuts) {
        if ((!sc.key1.IsEmpty() && sc.key1 == target) ||
            (!sc.key2.IsEmpty() && sc.key2 == target)) {
            outAction = sc.id;
            return true;
        }
    }
    return false;
}

std::wstring KeyChordToString(const KeyChord& chord) {
    if (chord.IsEmpty()) return L"";
    std::wstring res;
    if (chord.modifiers & MOD_CONTROL) res += L"Ctrl+";
    if (chord.modifiers & MOD_ALT)     res += L"Alt+";
    if (chord.modifiers & MOD_SHIFT)   res += L"Shift+";

    UINT vk = chord.vk;
    if (vk >= 'A' && vk <= 'Z') {
        res += (wchar_t)vk;
    } else if (vk >= '0' && vk <= '9') {
        res += (wchar_t)vk;
    } else if (vk >= VK_F1 && vk <= VK_F12) {
        res += L"F" + std::to_wstring(vk - VK_F1 + 1);
    } else {
        switch (vk) {
        case VK_OEM_COMMA:  res += L","; break;
        case VK_OEM_PERIOD: res += L"."; break;
        case VK_SPACE:      res += L"Space"; break;
        case VK_TAB:        res += L"Tab"; break;
        case VK_RETURN:     res += L"Enter"; break;
        case VK_ESCAPE:     res += L"Esc"; break;
        case VK_DELETE:     res += L"Del"; break;
        case VK_INSERT:     res += L"Ins"; break;
        case VK_HOME:       res += L"Home"; break;
        case VK_END:        res += L"End"; break;
        case VK_PRIOR:      res += L"PgUp"; break;
        case VK_NEXT:       res += L"PgDn"; break;
        case VK_UP:         res += L"Up"; break;
        case VK_DOWN:       res += L"Down"; break;
        case VK_LEFT:       res += L"Left"; break;
        case VK_RIGHT:      res += L"Right"; break;
        default: {
            UINT scan = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
            wchar_t buf[64] = {};
            if (GetKeyNameTextW((LONG)(scan << 16), buf, 64) > 0) {
                res += buf;
            } else {
                res += L"VK_" + std::to_wstring(vk);
            }
            break;
        }
        }
    }
    return res;
}

std::wstring GetSettingsFilePath() {
    wchar_t buf[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    std::wstring path(buf);
    size_t pos = path.find_last_of(L"\\/");
    if (pos != std::wstring::npos) path = path.substr(0, pos + 1);
    return path + L"OnePeekNote.cfg";
}

void AppSettings::Save(const std::wstring& filePath) const {
    std::ofstream ofs(filePath, std::ios::binary | std::ios::trunc);
    if (!ofs) return;
    ofs << "CFG_VER=3\n";
    ofs << "FONT=" << WStringToUtf8(defaultFontName) << "\n";
    ofs << "SIZE=" << defaultFontSize << "\n";
    ofs << "LINENUM=" << (showLineNumbers ? 1 : 0) << "\n";
    ofs << "SAVESESSION=" << (saveSession ? 1 : 0) << "\n";
    ofs << "BM_LINENUM=" << (bookmarkShowLineNum ? 1 : 0) << "\n";
    ofs << "BM_HIGHLIGHT=" << (bookmarkHighlightCurrent ? 1 : 0) << "\n";
    ofs << "MEMO_LINENUM=" << (memoShowLineNum ? 1 : 0) << "\n";
    ofs << "MEMO_SYNCSCROLL=" << (memoSyncScroll ? 1 : 0) << "\n";
    ofs << "MEMO_HIGHLIGHT=" << (memoHighlightText ? 1 : 0) << "\n";
    ofs << "THEME=" << (int)theme << "\n";
    ofs << "WIN_HAS=" << (hasWindowPlacement ? 1 : 0) << "\n";
    ofs << "WIN_X=" << winX << "\n";
    ofs << "WIN_Y=" << winY << "\n";
    ofs << "WIN_W=" << winW << "\n";
    ofs << "WIN_H=" << winH << "\n";
    ofs << "WIN_MAX=" << (winMaximized ? 1 : 0) << "\n";
    ofs << "WIN_MON=" << WStringToUtf8(winMonitorName) << "\n";
    ofs << "TOC_SIDE=" << tocDockSide << "\n";
    ofs << "TOC_W=" << tocDockWidth << "\n";
    ofs << "REF_SIDE=" << refDockSide << "\n";
    ofs << "REF_W=" << refDockWidth << "\n";
    ofs << "MEMO_SIDE=" << memoDockSide << "\n";
    ofs << "MEMO_W=" << memoDockWidth << "\n";
    for (const auto& sc : shortcuts) {
        ofs << "SC=" << (int)sc.id << ","
            << sc.key1.modifiers << "," << sc.key1.vk << ","
            << sc.key2.modifiers << "," << sc.key2.vk << "\n";
    }
    for (const auto& rf : recentFiles) {
        ofs << "RECENT=" << WStringToUtf8(rf) << "\n";
    }
}

void AppSettings::Load(const std::wstring& filePath) {
    std::ifstream ifs(filePath, std::ios::binary);
    if (!ifs) return;
    recentFiles.clear();
    int cfgVer = 1;
    std::string line;
    while (std::getline(ifs, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = line.substr(0, eq);
        std::string val = line.substr(eq + 1);
        if (key == "CFG_VER") {
            try { cfgVer = std::stoi(val); } catch (...) {}
        } else if (key == "FONT") {
            defaultFontName = Utf8ToWString(val);
        } else if (key == "SIZE") {
            try { defaultFontSize = std::max(8, std::min(72, std::stoi(val))); } catch (...) {}
        } else if (key == "LINENUM") {
            showLineNumbers = (val == "1");
        } else if (key == "SAVESESSION") {
            saveSession = (val == "1");
        } else if (key == "BM_LINENUM") {
            bookmarkShowLineNum = (val == "1");
        } else if (key == "BM_HIGHLIGHT") {
            bookmarkHighlightCurrent = (val == "1");
        } else if (key == "MEMO_LINENUM") {
            memoShowLineNum = (val == "1");
        } else if (key == "MEMO_SYNCSCROLL") {
            memoSyncScroll = (val == "1");
        } else if (key == "MEMO_HIGHLIGHT") {
            memoHighlightText = (val == "1");
        } else if (key == "THEME") {
            if (val == "1") theme = AppTheme::Light;
            else if (val == "2") theme = AppTheme::Dark;
            else theme = AppTheme::System;
        } else if (key == "WIN_HAS") {
            hasWindowPlacement = (val == "1");
        } else if (key == "WIN_X") {
            try { winX = std::stoi(val); } catch (...) {}
        } else if (key == "WIN_Y") {
            try { winY = std::stoi(val); } catch (...) {}
        } else if (key == "WIN_W") {
            try { winW = std::stoi(val); } catch (...) {}
        } else if (key == "WIN_H") {
            try { winH = std::stoi(val); } catch (...) {}
        } else if (key == "WIN_MAX") {
            winMaximized = (val == "1");
        } else if (key == "WIN_MON") {
            winMonitorName = Utf8ToWString(val);
        } else if (key == "TOC_SIDE") {
            try { tocDockSide = std::stoi(val); } catch (...) {}
        } else if (key == "TOC_W") {
            try { tocDockWidth = std::max(140, std::min(520, std::stoi(val))); } catch (...) {}
        } else if (key == "REF_SIDE") {
            try { refDockSide = std::stoi(val); } catch (...) {}
        } else if (key == "REF_W") {
            try { refDockWidth = std::max(140, std::min(520, std::stoi(val))); } catch (...) {}
        } else if (key == "MEMO_SIDE") {
            try { memoDockSide = std::stoi(val); } catch (...) {}
        } else if (key == "MEMO_W") {
            try { memoDockWidth = std::max(140, std::min(520, std::stoi(val))); } catch (...) {}
        } else if (key == "RECENT") {
            if (recentFiles.size() < 10 && !val.empty()) {
                recentFiles.push_back(Utf8ToWString(val));
            }
        } else if (key == "SC") {
            std::stringstream ss(val);
            std::string tok;
            std::vector<int> nums;
            while (std::getline(ss, tok, ',')) {
                try { nums.push_back(std::stoi(tok)); } catch (...) { nums.push_back(0); }
            }
            if (nums.size() == 5) {
                ActionId id = (ActionId)nums[0];
                for (auto& sc : shortcuts) {
                    if (sc.id == id) {
                        sc.key1 = { (UINT)nums[1], (UINT)nums[2] };
                        sc.key2 = { (UINT)nums[3], (UINT)nums[4] };
                        if (id == ActionId::Find && sc.key2 == KeyChord{ MOD_CONTROL, 'H' }) {
                            sc.key2 = {};
                        }
                        if (cfgVer < 2 && id == ActionId::ToggleToc && sc.key2.IsEmpty()) {
                            sc.key2 = { 0, VK_F2 };
                        }
                        if (cfgVer < 2 && id == ActionId::ToggleRef && sc.key2.IsEmpty()) {
                            sc.key2 = { 0, VK_F3 };
                        }
                        if (cfgVer < 3 && id == ActionId::ToggleToc && sc.key1 == KeyChord{ MOD_ALT, '1' }) {
                            sc.key1 = { MOD_ALT, '2' };
                        }
                        if (cfgVer < 3 && id == ActionId::ToggleRef && sc.key1 == KeyChord{ MOD_ALT, '2' }) {
                            sc.key1 = { MOD_ALT, '3' };
                        }
                        break;
                    }
                }
            }
        }
    }
}
