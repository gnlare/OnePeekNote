#pragma once
#include "ui/UiI18n.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <ole2.h>
#include <oleauto.h>
#include <richedit.h>
#include <richole.h>
#include <tom.h>
#include <string>
#include <vector>
#include <climits>

// RichEdit 의 ITextRange 를 감싼 "자동 추적 위치표". 본문을 편집해도 위치가 알아서 따라간다.
// 복사하면 GetDuplicate 로 별도 범위를 만든다. 에디터 창을 파괴하기 전에 Reset() 필요.
class Anchor {
public:
    Anchor() = default;
    Anchor(const Anchor& o) { if (o.m_r) o.m_r->GetDuplicate(&m_r); }
    Anchor(Anchor&& o) noexcept : m_r(o.m_r) { o.m_r = nullptr; }
    Anchor& operator=(const Anchor& o) {
        if (this != &o) { Reset(); if (o.m_r) o.m_r->GetDuplicate(&m_r); }
        return *this;
    }
    Anchor& operator=(Anchor&& o) noexcept {
        if (this != &o) { Reset(); m_r = o.m_r; o.m_r = nullptr; }
        return *this;
    }
    ~Anchor() { Reset(); }
    void Reset() { if (m_r) { m_r->Release(); m_r = nullptr; } }
    bool Valid() const { return m_r != nullptr; }
    bool Attach(ITextDocument* doc, long cp, long endCp = -1) {
        if (!doc) return false;
        if (endCp < cp) endCp = cp;
        ITextRange* r = nullptr;
        if (FAILED(doc->Range(cp, endCp, &r)) || !r) return false;
        Reset();
        m_r = r;
        return true;
    }
    bool GetPos(long& cp) const { return m_r && SUCCEEDED(m_r->GetStart(&cp)); }
    bool GetRange(long& startCp, long& endCp) const {
        return m_r && SUCCEEDED(m_r->GetStart(&startCp)) && SUCCEEDED(m_r->GetEnd(&endCp));
    }
    void SetPos(long cp) { if (m_r) m_r->SetRange(cp, cp); }
private:
    ITextRange* m_r = nullptr;
};

// 책갈피/메모 위치 = 문단 시작 문자 위치(cp). 화면 줄바꿈(창 너비)과 무관하다.
// anchor 가 유효하면 anchor 가 진짜 위치이고, cp 는 마지막으로 읽은 값(저장·정렬용)이다.
struct TocEntry {
    long cp = 0;
    long paraNum = 1;
    std::wstring title;
    bool expanded = false;
    std::vector<std::wstring> previewLines;
    Anchor anchor;
};

struct MemoEntry {
    long cp = 0;
    long wordCp = 0;
    long paraNum = 1;
    std::wstring word;
    std::wstring content;
    bool expanded = true;
    Anchor anchor;
    Anchor wordAnchor;
};

struct RefTabData {
    std::wstring title = Tr(L"참고 1");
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

    // --- 문서별 에디터 (탭 전환 시 RTF 를 다시 읽지 않도록 창을 유지한다. 활성화될 때 지연 생성) ---
    HWND edit = nullptr;
    ITextDocument* tdoc = nullptr;
    IRichEditOle* ole = nullptr;
    bool rtfDirty = false;      // edit 내용이 rtfContent 보다 새로움
    bool themeStale = false;    // 테마가 바뀐 뒤 아직 색 보정을 안 한 에디터

    // --- 변경 범위(dirtyRange) 누적: 겹치는 책갈피만 제목을 재조회 ---
    bool hasDirtyRange = false;
    long dirtyMinCp = LONG_MAX;
    long dirtyMaxCp = 0;
    long lastKnownSelMin = 0;
    long lastKnownSelMax = 0;

    DocumentData();
};

// 임시 파일에 쓴 뒤 교체한다 (저장 도중 문제가 생겨도 기존 파일이 보존됨)
bool WriteFileAtomic(const std::wstring& path, const std::string& data);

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
