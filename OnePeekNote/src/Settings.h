#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <string>
#include <vector>
#include "Theme.h"
#include "ui/UiKeyChord.h"

enum class ActionId {
    NewFile = 0,
    OpenFile,
    ReopenFile,
    SaveFile,
    SaveAsFile,
    CloseAll,
    Find,
    ToggleToc,
    ToggleRef,
    AddTocHeading,
    ToggleBold,
    ToggleItalic,
    OpenSettings,
    CloseTab,
    Replace,
    ToggleMemo,
    AddMemo,
    ToggleMinimap,
    PrevBookmark,
    NextBookmark,
    Count
};

struct ShortcutEntry {
    ActionId id;
    std::wstring name;
    KeyChord key1;
    KeyChord key2;
};

struct AppSettings {
    std::wstring defaultFontName = L"맑은 고딕";
    int defaultFontSize = 11;
    bool showLineNumbers = false;
    bool saveSession = true;
    bool bookmarkShowLineNum = false;
    bool bookmarkHighlightCurrent = true;
    bool memoShowLineNum = false;
    bool memoSyncScroll = false;
    bool memoHighlightText = false;
    AppTheme theme = AppTheme::System;
    bool hasWindowPlacement = false;
    int winX = 0;
    int winY = 0;
    int winW = 1024;
    int winH = 768;
    bool winMaximized = false;
    std::wstring winMonitorName;
    int tocDockSide = 0;   // 0=Left, 1=Right
    int tocDockWidth = 220;
    int refDockSide = 1;   // 0=Left, 1=Right
    int refDockWidth = 280;
    int memoDockSide = 1;  // 0=Left, 1=Right
    int memoDockWidth = 260;
    std::vector<ShortcutEntry> shortcuts;
    std::vector<std::wstring> recentFiles; // max 10

    AppSettings();
    void ResetShortcutsToDefault();
    void AddRecentFile(const std::wstring& path);
    bool MatchAction(UINT modifiers, UINT vk, ActionId& outAction) const;

    void Load(const std::wstring& filePath);
    void Save(const std::wstring& filePath) const;
};

std::wstring GetSettingsFilePath();
std::wstring GetSystemDefaultFontName();
