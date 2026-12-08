#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <string>
#include <vector>

struct TocEntry {
    int lineIndex = 0;
    std::wstring title;
    bool expanded = false;
    std::vector<std::wstring> previewLines;
};

struct MemoEntry {
    int lineIndex = 0;
    std::wstring word;
    std::wstring content;
    bool expanded = true;
};

struct RefTabData {
    std::wstring title = L"참고 1";
    std::string rtfContent; // UTF-8 / RTF stream
    bool modified = false;
};

struct SidePanelSnapshot {
    std::vector<TocEntry> tocEntries;
    std::vector<MemoEntry> memos;
};

struct DocumentData {
    std::wstring filePath;       // empty if untitled
    std::wstring displayName;    // e.g., "Note1" or filename
    std::string rtfContent;      // RichEdit RTF bytes
    std::vector<TocEntry> tocEntries;
    std::vector<MemoEntry> memos;
    std::vector<SidePanelSnapshot> sideUndoStack;
    std::vector<RefTabData> refTabs;
    int activeRefTab = 0;
    int firstVisibleLine = 0;
    int selStart = 0;
    int selEnd = 0;
    bool showToc = false;
    bool showRef = false;
    bool showMemo = false;
    bool showMinimap = false;
    bool modified = false;

    DocumentData();
};

// Saves & loads unified .1pn container (RTF body + TOC list + Reference tabs)
bool SaveDocumentToFile(const DocumentData& doc, const std::wstring& path);
bool LoadDocumentFromFile(const std::wstring& path, DocumentData& outDoc);

// Session persistence
bool SaveSessionToFile(const std::wstring& path, const std::vector<DocumentData>& docs, int activeDoc);
bool LoadSessionFromFile(const std::wstring& path, std::vector<DocumentData>& outDocs, int& outActiveDoc);

// RichEdit RTF streaming helpers
std::string GetRichEditRtf(HWND hRichEdit);
void SetRichEditRtf(HWND hRichEdit, const std::string& rtf);
bool LooksLikeHtml(const std::wstring& text);
std::string HtmlToRtf(const std::wstring& html, const std::wstring& defaultFont, int defaultPtSize, COLORREF defaultColor);
