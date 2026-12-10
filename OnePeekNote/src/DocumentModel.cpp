#include "DocumentModel.h"
#include <richedit.h>
#include <fstream>
#include <sstream>
#include <cstdint>
#include <algorithm>
#include <cwctype>

static std::string WToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int sz = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string out(sz, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &out[0], sz, nullptr, nullptr);
    return out;
}

static std::wstring Utf8ToW(const std::string& s) {
    if (s.empty()) return {};
    int sz = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring out(sz, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &out[0], sz);
    return out;
}

DocumentData::DocumentData() {
    RefTabData defRef;
    defRef.title = L"참고 1";
    refTabs.push_back(defRef);
    activeRefTab = 0;
}

// Binary container format (magic "FDOC", version 1)
static void WriteU32(std::ostream& ofs, uint32_t v) {
    ofs.write(reinterpret_cast<const char*>(&v), sizeof(v));
}

static bool ReadU32(std::ifstream& ifs, uint32_t& v) {
    return (bool)ifs.read(reinterpret_cast<char*>(&v), sizeof(v));
}

static void WriteString(std::ostream& ofs, const std::string& s) {
    WriteU32(ofs, (uint32_t)s.size());
    if (!s.empty()) ofs.write(s.data(), s.size());
}

static bool ReadString(std::ifstream& ifs, std::string& s) {
    uint32_t len = 0;
    if (!ReadU32(ifs, len)) return false;
    if (len > 100 * 1024 * 1024) return false;
    s.resize(len);
    if (len > 0 && !ifs.read(&s[0], len)) return false;
    return true;
}

bool WriteFileAtomic(const std::wstring& path, const std::string& data) {
    std::wstring tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    size_t done = 0;
    bool ok = true;
    while (done < data.size()) {
        DWORD chunk = (DWORD)std::min<size_t>(data.size() - done, 16u * 1024 * 1024);
        DWORD n = 0;
        if (!WriteFile(h, data.data() + done, chunk, &n, nullptr) || n == 0) { ok = false; break; }
        done += n;
    }
    if (ok) ok = FlushFileBuffers(h) != FALSE;
    CloseHandle(h);
    if (!ok) { DeleteFileW(tmp.c_str()); return false; }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    return true;
}

bool SaveDocumentToFile(const DocumentData& doc, const std::wstring& path) {
    std::ostringstream ofs(std::ios::binary);

    const char magic[4] = { 'F', 'D', 'O', 'C' };
    ofs.write(magic, 4);
    WriteU32(ofs, 5); // version 5: 책갈피/메모 위치를 화면 줄 번호 대신 문단 시작 문자 위치(cp)로 저장

    // 1. Body RTF
    WriteString(ofs, doc.rtfContent);

    // 2. TOC entries
    WriteU32(ofs, (uint32_t)doc.tocEntries.size());
    for (const auto& t : doc.tocEntries) {
        WriteU32(ofs, (uint32_t)std::max(0L, t.cp));
        WriteString(ofs, WToUtf8(t.title));
    }

    // 3. Reference tabs
    WriteU32(ofs, (uint32_t)doc.refTabs.size());
    for (const auto& r : doc.refTabs) {
        WriteString(ofs, WToUtf8(r.title));
        WriteString(ofs, r.rtfContent);
    }

    // 4. Panel visibility (v2+)
    WriteU32(ofs, doc.showToc ? 1u : 0u);
    WriteU32(ofs, doc.showRef ? 1u : 0u);

    // 5. Memos & extra view flags (v3+)
    WriteU32(ofs, (uint32_t)doc.memos.size());
    for (const auto& m : doc.memos) {
        WriteU32(ofs, (uint32_t)std::max(0L, m.cp));
        WriteString(ofs, WToUtf8(m.word));
        WriteString(ofs, WToUtf8(m.content));
    }
    WriteU32(ofs, doc.showMemo ? 1u : 0u);
    WriteU32(ofs, doc.showMinimap ? 1u : 0u);

    if (!ofs) return false;
    return WriteFileAtomic(path, ofs.str());
}

bool LoadDocumentFromFile(const std::wstring& path, DocumentData& outDoc) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) return false;

    char magic[4] = {};
    if (!ifs.read(magic, 4)) return false;

    DocumentData doc;
    doc.filePath = path;
    size_t slash = path.find_last_of(L"\\/");
    std::wstring fname = (slash == std::wstring::npos) ? path : path.substr(slash + 1);
    size_t dot = fname.find_last_of(L'.');
    doc.displayName = (dot != std::wstring::npos && dot > 0) ? fname.substr(0, dot) : fname;

    if (magic[0] == 'F' && magic[1] == 'D' && magic[2] == 'O' && magic[3] == 'C') {
        uint32_t ver = 0;
        if (!ReadU32(ifs, ver) || (ver < 1 || ver > 5)) return false;

        if (!ReadString(ifs, doc.rtfContent)) return false;

        uint32_t tocCount = 0;
        if (!ReadU32(ifs, tocCount)) return false;
        doc.tocEntries.clear();
        for (uint32_t i = 0; i < tocCount; ++i) {
            uint32_t lineIdx = 0;
            std::string titleUtf8;
            if (!ReadU32(ifs, lineIdx) || !ReadString(ifs, titleUtf8)) return false;
            TocEntry te;
            te.title = Utf8ToW(titleUtf8);
            if (ver >= 5) te.cp = (long)lineIdx; else { te.cp = -1; te.legacyLine = (int)lineIdx; }
            doc.tocEntries.push_back(std::move(te));
        }

        uint32_t refCount = 0;
        if (!ReadU32(ifs, refCount)) return false;
        doc.refTabs.clear();
        for (uint32_t i = 0; i < refCount; ++i) {
            std::string titleUtf8, rtf;
            if (!ReadString(ifs, titleUtf8) || !ReadString(ifs, rtf)) return false;
            RefTabData rt;
            rt.title = Utf8ToW(titleUtf8);
            rt.rtfContent = rtf;
            rt.modified = false;
            doc.refTabs.push_back(rt);
        }
        if (doc.refTabs.empty()) {
            doc.refTabs.push_back(RefTabData{});
        }
        if (ver >= 2) {
            uint32_t sToc = 0, sRef = 0;
            if (ReadU32(ifs, sToc) && ReadU32(ifs, sRef)) {
                doc.showToc = (sToc != 0);
                doc.showRef = (sRef != 0);
            }
        }
        if (ver >= 3) {
            uint32_t memoCount = 0;
            if (ReadU32(ifs, memoCount) && memoCount <= 50000) {
                for (uint32_t i = 0; i < memoCount; ++i) {
                    uint32_t ln = 0;
                    if (ver >= 4 && !ReadU32(ifs, ln)) break;
                    std::string w, c;
                    if (!ReadString(ifs, w) || !ReadString(ifs, c)) break;
                    MemoEntry me;
                    me.word = Utf8ToW(w);
                    me.content = Utf8ToW(c);
                    me.expanded = true;
                    if (ver >= 5) me.cp = (long)ln; else { me.cp = -1; me.legacyLine = (ver >= 4) ? (int)ln : 0; }
                    doc.memos.push_back(std::move(me));
                }
            }
            uint32_t sMemo = 0, sMap = 0;
            if (ReadU32(ifs, sMemo) && ReadU32(ifs, sMap)) {
                doc.showMemo = (sMemo != 0);
                doc.showMinimap = (sMap != 0);
            }
        }
        doc.activeRefTab = 0;
        doc.modified = false;
        outDoc = std::move(doc);
        return true;
    } else {
        // Fallback: load plain text or raw RTF
        ifs.seekg(0, std::ios::beg);
        std::string raw((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
        doc.rtfContent = raw;
        doc.modified = false;
        outDoc = std::move(doc);
        return true;
    }
}

static DWORD CALLBACK StreamOutCb(DWORD_PTR dwCookie, LPBYTE pbBuff, LONG cb, LONG* pcb) {
    auto* out = reinterpret_cast<std::string*>(dwCookie);
    out->append(reinterpret_cast<const char*>(pbBuff), cb);
    *pcb = cb;
    return 0;
}

struct StreamInState {
    const std::string* data;
    size_t pos;
};

static DWORD CALLBACK StreamInCb(DWORD_PTR dwCookie, LPBYTE pbBuff, LONG cb, LONG* pcb) {
    auto* st = reinterpret_cast<StreamInState*>(dwCookie);
    size_t remain = st->data->size() - st->pos;
    LONG toCopy = (LONG)((remain < (size_t)cb) ? remain : (size_t)cb);
    if (toCopy > 0) {
        memcpy(pbBuff, st->data->data() + st->pos, toCopy);
        st->pos += toCopy;
    }
    *pcb = toCopy;
    return 0;
}

std::string GetRichEditRtf(HWND hRichEdit) {
    std::string out;
    EDITSTREAM es = {};
    es.dwCookie = reinterpret_cast<DWORD_PTR>(&out);
    es.pfnCallback = StreamOutCb;
    SendMessageW(hRichEdit, EM_STREAMOUT, SF_RTF, reinterpret_cast<LPARAM>(&es));
    return out;
}

void SetRichEditRtf(HWND hRichEdit, const std::string& rtf) {
    if (rtf.empty()) {
        SetWindowTextW(hRichEdit, L"");
        return;
    }
    bool isRtf = (rtf.size() >= 5 && rtf.compare(0, 5, "{\\rtf") == 0);
    if (isRtf) {
        StreamInState st{ &rtf, 0 };
        EDITSTREAM es = {};
        es.dwCookie = reinterpret_cast<DWORD_PTR>(&st);
        es.pfnCallback = StreamInCb;
        SendMessageW(hRichEdit, EM_STREAMIN, SF_RTF, reinterpret_cast<LPARAM>(&es));
    } else {
        std::wstring w = Utf8ToW(rtf);
        SetWindowTextW(hRichEdit, w.c_str());
    }
}

bool SaveSessionToFile(const std::wstring& path, const std::vector<DocumentData>& docs, int activeDoc) {
    std::ostringstream ofs(std::ios::binary);
    const char magic[4] = { '1', 'P', 'N', 'S' };
    ofs.write(magic, 4);
    WriteU32(ofs, 5);
    WriteU32(ofs, (uint32_t)(activeDoc < 0 ? 0 : activeDoc));
    WriteU32(ofs, (uint32_t)docs.size());
    for (const auto& doc : docs) {
        WriteString(ofs, WToUtf8(doc.filePath));
        WriteString(ofs, WToUtf8(doc.displayName));
        WriteString(ofs, doc.rtfContent);
        WriteU32(ofs, (uint32_t)doc.tocEntries.size());
        for (const auto& t : doc.tocEntries) {
            WriteU32(ofs, (uint32_t)std::max(0L, t.cp));
            WriteString(ofs, WToUtf8(t.title));
        }
        WriteU32(ofs, (uint32_t)doc.refTabs.size());
        for (const auto& r : doc.refTabs) {
            WriteString(ofs, WToUtf8(r.title));
            WriteString(ofs, r.rtfContent);
            WriteU32(ofs, r.modified ? 1u : 0u);
        }
        WriteU32(ofs, (uint32_t)doc.activeRefTab);
        WriteU32(ofs, doc.showToc ? 1u : 0u);
        WriteU32(ofs, doc.showRef ? 1u : 0u);
        WriteU32(ofs, doc.modified ? 1u : 0u);
        WriteU32(ofs, (uint32_t)doc.memos.size());
        for (const auto& m : doc.memos) {
            WriteU32(ofs, (uint32_t)std::max(0L, m.cp));
            WriteString(ofs, WToUtf8(m.word));
            WriteString(ofs, WToUtf8(m.content));
        }
        WriteU32(ofs, doc.showMemo ? 1u : 0u);
        WriteU32(ofs, doc.showMinimap ? 1u : 0u);
        WriteU32(ofs, (uint32_t)doc.firstVisibleLine);
        WriteU32(ofs, (uint32_t)doc.selStart);
        WriteU32(ofs, (uint32_t)doc.selEnd);
    }
    if (!ofs) return false;
    return WriteFileAtomic(path, ofs.str());
}

bool LoadSessionFromFile(const std::wstring& path, std::vector<DocumentData>& outDocs, int& outActiveDoc) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) return false;
    char magic[4] = {};
    if (!ifs.read(magic, 4)) return false;
    if (magic[0] != '1' || magic[1] != 'P' || magic[2] != 'N' || magic[3] != 'S') return false;
    uint32_t ver = 0, active = 0, count = 0;
    if (!ReadU32(ifs, ver) || (ver < 1 || ver > 5) || !ReadU32(ifs, active) || !ReadU32(ifs, count)) return false;
    if (count == 0 || count > 200) return false;

    std::vector<DocumentData> docs;
    docs.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        DocumentData doc;
        std::string fp, dn;
        if (!ReadString(ifs, fp) || !ReadString(ifs, dn) || !ReadString(ifs, doc.rtfContent)) return false;
        doc.filePath = Utf8ToW(fp);
        doc.displayName = Utf8ToW(dn);
        if (!doc.filePath.empty()) {
            size_t dot = doc.displayName.find_last_of(L'.');
            if (dot != std::wstring::npos && dot > 0) doc.displayName = doc.displayName.substr(0, dot);
        }

        uint32_t tocCount = 0;
        if (!ReadU32(ifs, tocCount) || tocCount > 50000) return false;
        doc.tocEntries.clear();
        for (uint32_t j = 0; j < tocCount; ++j) {
            uint32_t lineIdx = 0;
            std::string titleUtf8;
            if (!ReadU32(ifs, lineIdx) || !ReadString(ifs, titleUtf8)) return false;
            TocEntry te;
            te.title = Utf8ToW(titleUtf8);
            if (ver >= 5) te.cp = (long)lineIdx; else { te.cp = -1; te.legacyLine = (int)lineIdx; }
            doc.tocEntries.push_back(std::move(te));
        }

        uint32_t refCount = 0;
        if (!ReadU32(ifs, refCount) || refCount > 200) return false;
        doc.refTabs.clear();
        for (uint32_t j = 0; j < refCount; ++j) {
            std::string titleUtf8, rtf;
            uint32_t rmod = 0;
            if (!ReadString(ifs, titleUtf8) || !ReadString(ifs, rtf) || !ReadU32(ifs, rmod)) return false;
            RefTabData rt;
            rt.title = Utf8ToW(titleUtf8);
            rt.rtfContent = rtf;
            rt.modified = (rmod != 0);
            doc.refTabs.push_back(rt);
        }
        if (doc.refTabs.empty()) doc.refTabs.push_back(RefTabData{});

        uint32_t actRef = 0, sToc = 0, sRef = 0, mod = 0;
        if (!ReadU32(ifs, actRef) || !ReadU32(ifs, sToc) || !ReadU32(ifs, sRef) || !ReadU32(ifs, mod)) return false;
        doc.activeRefTab = (actRef < doc.refTabs.size()) ? (int)actRef : 0;
        doc.showToc = (sToc != 0);
        doc.showRef = (sRef != 0);
        doc.modified = (mod != 0);
        if (ver >= 2) {
            uint32_t memoCount = 0;
            if (!ReadU32(ifs, memoCount) || memoCount > 50000) return false;
            for (uint32_t j = 0; j < memoCount; ++j) {
                uint32_t ln = 0;
                if (ver >= 3 && !ReadU32(ifs, ln)) return false;
                std::string w, c;
                if (!ReadString(ifs, w) || !ReadString(ifs, c)) return false;
                MemoEntry me;
                me.word = Utf8ToW(w);
                me.content = Utf8ToW(c);
                me.expanded = true;
                if (ver >= 5) me.cp = (long)ln; else { me.cp = -1; me.legacyLine = (ver >= 3) ? (int)ln : 0; }
                doc.memos.push_back(std::move(me));
            }
            uint32_t sMemo = 0, sMap = 0;
            if (!ReadU32(ifs, sMemo) || !ReadU32(ifs, sMap)) return false;
            doc.showMemo = (sMemo != 0);
            doc.showMinimap = (sMap != 0);
        }
        if (ver >= 4) {   // v5 도 동일 (firstVisibleLine/selStart/selEnd)
            uint32_t fvl = 0, ss = 0, se = 0;
            if (!ReadU32(ifs, fvl) || !ReadU32(ifs, ss) || !ReadU32(ifs, se)) return false;
            doc.firstVisibleLine = (int)fvl;
            doc.selStart = (int)ss;
            doc.selEnd = (int)se;
        }
        docs.push_back(std::move(doc));
    }

    outDocs = std::move(docs);
    outActiveDoc = (active < outDocs.size()) ? (int)active : 0;
    return true;
}

static std::wstring ToLowerW(std::wstring s) {
    for (auto& ch : s) ch = (wchar_t)towlower(ch);
    return s;
}

bool LooksLikeHtml(const std::wstring& text) {
    std::wstring low = ToLowerW(text);
    const wchar_t* tags[] = {
        L"<html", L"<!doctype", L"<body", L"<p>", L"<p ", L"<div", L"<span",
        L"<br", L"<b>", L"<strong>", L"<i>", L"<em>", L"<u>", L"<h1", L"<h2", L"<h3",
        L"<ul", L"<ol", L"<li", L"<a ", L"<table"
    };
    for (const auto* t : tags) {
        if (low.find(t) != std::wstring::npos) return true;
    }
    return false;
}

static void AppendRtfUnicode(std::string& out, const std::wstring& text) {
    for (wchar_t ch : text) {
        if (ch == L'\\' || ch == L'{' || ch == L'}') {
            out.push_back('\\');
            out.push_back((char)ch);
        } else if (ch == L'\n') {
            out += "\\line ";
        } else if (ch == L'\r') {
            // ignore
        } else if (ch < 128) {
            out.push_back((char)ch);
        } else {
            int16_t signedVal = (int16_t)ch;
            out += "\\u" + std::to_string((int)signedVal) + "?";
        }
    }
}

static wchar_t DecodeHtmlEntity(const std::wstring& ent) {
    if (ent == L"amp") return L'&';
    if (ent == L"lt") return L'<';
    if (ent == L"gt") return L'>';
    if (ent == L"quot") return L'"';
    if (ent == L"apos" || ent == L"#39") return L'\'';
    if (ent == L"nbsp") return L' ';
    if (ent.size() >= 2 && ent[0] == L'#') {
        try {
            if (ent[1] == L'x' || ent[1] == L'X') {
                return (wchar_t)std::stoul(ent.substr(2), nullptr, 16);
            }
            return (wchar_t)std::stoul(ent.substr(1), nullptr, 10);
        } catch (...) {}
    }
    return 0;
}

std::string HtmlToRtf(const std::wstring& html, const std::wstring& defaultFont, int defaultPtSize, COLORREF defaultColor) {
    std::string rtfBody;
    std::vector<COLORREF> colorTable = { defaultColor, RGB(0, 102, 204) }; // 1=default, 2=link blue

    auto getColorIdx = [&](COLORREF col) -> int {
        for (size_t i = 0; i < colorTable.size(); ++i) {
            if (colorTable[i] == col) return (int)i + 1;
        }
        colorTable.push_back(col);
        return (int)colorTable.size();
    };

    bool skipBlock = false;
    bool inPre = false;
    bool lastWasSpace = false;
    std::wstring pending;

    auto flushPending = [&]() {
        if (!pending.empty()) {
            AppendRtfUnicode(rtfBody, pending);
            pending.clear();
        }
    };

    size_t i = 0;
    while (i < html.size()) {
        wchar_t ch = html[i];
        if (ch == L'<') {
            size_t close = html.find(L'>', i + 1);
            if (close == std::wstring::npos) {
                if (!skipBlock) pending.push_back(ch);
                ++i;
                continue;
            }
            flushPending();
            std::wstring tagRaw = html.substr(i + 1, close - i - 1);
            i = close + 1;

            // Trim & parse tag name
            size_t t0 = 0;
            while (t0 < tagRaw.size() && iswspace(tagRaw[t0])) ++t0;
            bool isClose = false;
            if (t0 < tagRaw.size() && tagRaw[t0] == L'/') { isClose = true; ++t0; }
            size_t t1 = t0;
            while (t1 < tagRaw.size() && !iswspace(tagRaw[t1]) && tagRaw[t1] != L'/') ++t1;
            std::wstring tag = ToLowerW(tagRaw.substr(t0, t1 - t0));

            if (tag == L"head" || tag == L"style" || tag == L"script" || tag == L"title") {
                skipBlock = !isClose;
                continue;
            }
            if (skipBlock) continue;

            if (tag == L"b" || tag == L"strong") {
                rtfBody += isClose ? "\\b0 " : "\\b ";
            } else if (tag == L"i" || tag == L"em") {
                rtfBody += isClose ? "\\i0 " : "\\i ";
            } else if (tag == L"u") {
                rtfBody += isClose ? "\\ulnone " : "\\ul ";
            } else if (tag == L"s" || tag == L"del" || tag == L"strike") {
                rtfBody += isClose ? "\\strike0 " : "\\strike ";
            } else if (tag == L"a") {
                if (!isClose) rtfBody += "\\ul\\cf2 ";
                else rtfBody += "\\ulnone\\cf1 ";
            } else if (tag == L"code") {
                rtfBody += isClose ? "\\f0 " : "\\f1 ";
            } else if (tag == L"pre") {
                inPre = !isClose;
                rtfBody += isClose ? "\\f0\\par " : "\\par\\f1 ";
            } else if (tag == L"br") {
                rtfBody += "\\line ";
                lastWasSpace = true;
            } else if (tag == L"p" || tag == L"div" || tag == L"tr" || tag == L"blockquote") {
                if (isClose) rtfBody += "\\par ";
                lastWasSpace = true;
            } else if (tag == L"li") {
                if (!isClose) rtfBody += "\\par \\u8226? ";
                lastWasSpace = true;
            } else if (tag == L"h1" || tag == L"h2" || tag == L"h3" || tag == L"h4") {
                int hSize = defaultPtSize + (tag == L"h1" ? 6 : (tag == L"h2" ? 4 : 2));
                if (!isClose) {
                    rtfBody += "\\par\\b\\fs" + std::to_string(hSize * 2) + " ";
                } else {
                    rtfBody += "\\b0\\fs" + std::to_string(defaultPtSize * 2) + "\\par ";
                }
                lastWasSpace = true;
            } else if ((tag == L"span" || tag == L"font") && !isClose) {
                std::wstring lowRaw = ToLowerW(tagRaw);
                size_t hashPos = lowRaw.find(L'#');
                if (hashPos != std::wstring::npos && hashPos + 7 <= lowRaw.size()) {
                    try {
                        unsigned long rgb = std::stoul(lowRaw.substr(hashPos + 1, 6), nullptr, 16);
                        COLORREF col = RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
                        int cid = getColorIdx(col);
                        rtfBody += "\\cf" + std::to_string(cid) + " ";
                    } catch (...) {}
                }
            } else if ((tag == L"span" || tag == L"font") && isClose) {
                rtfBody += "\\cf1 ";
            }
        } else if (!skipBlock && ch == L'&') {
            size_t semi = html.find(L';', i + 1);
            if (semi != std::wstring::npos && semi - i <= 10) {
                wchar_t dec = DecodeHtmlEntity(html.substr(i + 1, semi - i - 1));
                if (dec != 0) {
                    pending.push_back(dec);
                    lastWasSpace = (dec == L' ');
                    i = semi + 1;
                    continue;
                }
            }
            pending.push_back(ch);
            lastWasSpace = false;
            ++i;
        } else {
            if (!skipBlock) {
                if (!inPre && iswspace(ch)) {
                    if (!lastWasSpace) {
                        pending.push_back(L' ');
                        lastWasSpace = true;
                    }
                } else {
                    pending.push_back(ch);
                    lastWasSpace = false;
                }
            }
            ++i;
        }
    }
    flushPending();

    std::wstring rtfFont = (defaultFont == L"맑은 고딕" || defaultFont.empty()) ? L"Malgun Gothic" : defaultFont;
    int cpSz = WideCharToMultiByte(949, 0, rtfFont.c_str(), (int)rtfFont.size(), nullptr, 0, nullptr, nullptr);
    std::string fontAnsi(cpSz, 0);
    if (cpSz > 0) WideCharToMultiByte(949, 0, rtfFont.c_str(), (int)rtfFont.size(), &fontAnsi[0], cpSz, nullptr, nullptr);

    std::string header = "{\\rtf1\\ansi\\ansicpg949\\deff0{\\fonttbl{\\f0\\fnil\\fcharset129 " + fontAnsi + ";}{\\f1\\fmodern\\fcharset0 Consolas;}}{\\colortbl;";
    for (COLORREF col : colorTable) {
        header += "\\red" + std::to_string(GetRValue(col))
                + "\\green" + std::to_string(GetGValue(col))
                + "\\blue" + std::to_string(GetBValue(col)) + ";";
    }
    header += "}\\f0\\cf1\\fs" + std::to_string(defaultPtSize * 2) + " ";
    return header + rtfBody + "}";
}
