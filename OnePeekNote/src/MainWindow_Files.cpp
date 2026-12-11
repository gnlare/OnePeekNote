#include "MainWindowInternal.h"

// OPENFILENAME 필터 문자열: "설명\0패턴\0설명\0패턴\0\0" 형식을 만든다 (설명은 현재 언어로 번역된 것)
static std::wstring MakeFileFilter(std::initializer_list<std::pair<std::wstring, std::wstring>> items) {
    std::wstring f;
    for (const auto& it : items) {
        f += it.first;  f.push_back(L'\0');
        f += it.second; f.push_back(L'\0');
    }
    f.push_back(L'\0');      // c_str() 의 종료 NUL 과 합쳐 이중 NUL
    return f;
}

static void CopyViewFlags(DocumentData& to, bool toc, bool ref, bool memo, bool map) {
    to.showToc = toc; to.showRef = ref; to.showMemo = memo; to.showMinimap = map;
}

void MainWindow::CmdNewFile() {
    if (m_docs.size() >= 50) {
        ShowFlatMessageBox(m_hwnd, Tr(L"최대 50개의 탭만 열 수 있습니다."), Tr(L"알림"), MB_ICONINFORMATION | MB_OK);
        return;
    }
    bool map = (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) ? m_docs[m_activeDoc].showMinimap : false;
    if (!m_docs.empty()) SyncCurrentDocFromEditor();
    DocumentData doc;
    doc.displayName = L"Note" + std::to_wstring(m_untitledCounter++);
    CopyViewFlags(doc, m_tocPanel.IsVisible(), m_refPanel.IsVisible(), m_memoPanel.IsVisible(), map);
    m_docs.push_back(std::move(doc));
    m_activeDoc = (int)m_docs.size() - 1;
    LoadActiveDocToEditor();
    RefreshDocTabBar();
    UpdateWindowTitle();
}

void MainWindow::CmdOpenFile() {
    std::vector<wchar_t> buf(32768, 0);          // 긴 경로 + 여러 파일 선택
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = m_hwnd;
    const std::wstring filter = MakeFileFilter({
        { Tr(L"OnePeek Note 문서 (*.1pn)"), L"*.1pn" },
        { Tr(L"RTF / 텍스트 (*.rtf;*.txt)"), L"*.rtf;*.txt" },
        { Tr(L"모든 파일 (*.*)"), L"*.*" } });
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = buf.data();
    ofn.nMaxFile = (DWORD)buf.size();
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_ALLOWMULTISELECT | OFN_EXPLORER;
    if (!GetOpenFileNameW(&ofn)) return;

    std::wstring first = buf.data();
    const wchar_t* next = buf.data() + first.size() + 1;
    if (*next == L'\0') {                         // 파일 1개 = 전체 경로
        OpenFilePath(first);
        return;
    }
    while (*next) {                               // 폴더 + 파일명 여러 개
        std::wstring name = next;
        OpenFilePath(first + L"\\" + name);
        next += name.size() + 1;
    }
}

void MainWindow::OpenFilePath(const std::wstring& path) {
    // Check if already open
    for (size_t i = 0; i < m_docs.size(); ++i) {
        if (_wcsicmp(m_docs[i].filePath.c_str(), path.c_str()) == 0) {
            if ((int)i != m_activeDoc) {
                SyncCurrentDocFromEditor();
                m_activeDoc = (int)i;
                LoadActiveDocToEditor();
                RefreshDocTabBar();
                UpdateWindowTitle();
            }
            return;
        }
    }

    DocumentData loaded;
    if (!LoadDocumentFromFile(path, loaded)) {
        ShowFlatMessageBox(m_hwnd, Tr(L"파일을 열 수 없습니다."), Tr(L"오류"), MB_ICONERROR | MB_OK);
        return;
    }
    // 패널 표시 상태는 문서마다 바뀌지 않고 현재 화면 상태를 따른다
    bool map = (m_activeDoc >= 0 && m_activeDoc < (int)m_docs.size()) ? m_docs[m_activeDoc].showMinimap : loaded.showMinimap;
    CopyViewFlags(loaded, m_tocPanel.IsVisible(), m_refPanel.IsVisible(), m_memoPanel.IsVisible(), map);

    SyncCurrentDocFromEditor();
    // 비어 있는 새 문서 탭 1개뿐이면 그 탭을 재사용
    if (m_docs.size() == 1 && IsUntitledEmptyDoc(0)) {
        DestroyDocEditor(m_docs[0]);
        m_mainEditor = nullptr;
        m_docs[0] = std::move(loaded);
        m_activeDoc = 0;
    } else {
        if (m_docs.size() >= 50) {
            ShowFlatMessageBox(m_hwnd, Tr(L"최대 50개의 탭만 열 수 있습니다."), Tr(L"알림"), MB_ICONINFORMATION | MB_OK);
            return;
        }
        m_docs.push_back(std::move(loaded));
        m_activeDoc = (int)m_docs.size() - 1;
    }
    m_settings.AddRecentFile(path);
    m_settings.Save(GetSettingsFilePath());

    LoadActiveDocToEditor();
    RefreshDocTabBar();
    UpdateWindowTitle();
}

void MainWindow::CmdReopenFile() {
    if (m_activeDoc < 0 || m_activeDoc >= (int)m_docs.size()) return;
    const auto& path = m_docs[m_activeDoc].filePath;
    if (path.empty()) {
        ShowFlatMessageBox(m_hwnd, Tr(L"저장된 파일 경로가 없어 다시 열 수 없습니다."), Tr(L"다시 열기"), MB_ICONINFORMATION | MB_OK);
        return;
    }
    int ans = ShowFlatMessageBox(m_hwnd,
        Tr(L"현재 문서를 디스크에서 다시 읽어옵니다.\n저장하지 않은 내용은 모두 사라집니다. 계속하시겠습니까?"),
        Tr(L"다시 열기 경고"), MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2);
    if (ans != IDYES) return;

    DocumentData reloaded;
    if (LoadDocumentFromFile(path, reloaded)) {
        const DocumentData& old = m_docs[m_activeDoc];
        CopyViewFlags(reloaded, old.showToc, old.showRef, old.showMemo, old.showMinimap);
        DestroyDocEditor(m_docs[m_activeDoc]);
        m_mainEditor = nullptr;
        m_docs[m_activeDoc] = std::move(reloaded);
        LoadActiveDocToEditor();
        RefreshDocTabBar();
        UpdateWindowTitle();
    } else {
        ShowFlatMessageBox(m_hwnd, Tr(L"파일을 다시 읽어오는 데 실패했습니다."), Tr(L"오류"), MB_ICONERROR | MB_OK);
    }
}

void MainWindow::CmdSaveFile(bool saveAs) {
    SaveDocAt(m_activeDoc, saveAs);
}

// index 문서를 저장한다. 성공하면 true (저장 대화상자를 취소하면 false)
bool MainWindow::SaveDocAt(int index, bool saveAs) {
    if (index < 0 || index >= (int)m_docs.size()) return false;
    if (index == m_activeDoc) SyncCurrentDocFromEditor();
    auto& doc = m_docs[index];
    SyncDocRtf(doc);

    std::wstring targetPath = doc.filePath;
    if (saveAs || targetPath.empty()) {
        std::vector<wchar_t> fileBuf(32768, 0);
        wcsncpy_s(fileBuf.data(), fileBuf.size(), doc.displayName.c_str(), _TRUNCATE);
        OPENFILENAMEW ofn = {};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = m_hwnd;
        const std::wstring filter = MakeFileFilter({
            { Tr(L"OnePeek Note 문서 (*.1pn)"), L"*.1pn" },
            { Tr(L"모든 파일 (*.*)"), L"*.*" } });
        ofn.lpstrFilter = filter.c_str();
        ofn.lpstrFile = fileBuf.data();
        ofn.nMaxFile = (DWORD)fileBuf.size();
        ofn.lpstrDefExt = L"1pn";
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
        if (!GetSaveFileNameW(&ofn)) return false;
        targetPath = fileBuf.data();
    }

    if (SaveDocumentToFile(doc, targetPath)) {
        doc.filePath = targetPath;
        size_t slash = targetPath.find_last_of(L"\\/");
        std::wstring fname = (slash == std::wstring::npos) ? targetPath : targetPath.substr(slash + 1);
        size_t dot = fname.find_last_of(L'.');
        doc.displayName = (dot != std::wstring::npos && dot > 0) ? fname.substr(0, dot) : fname;
        doc.modified = false;
        for (auto& r : doc.refTabs) r.modified = false;
        m_settings.AddRecentFile(targetPath);
        m_settings.Save(GetSettingsFilePath());
        RefreshDocTabBar();
        if (index == m_activeDoc) RefreshRefPanel();
        UpdateWindowTitle();
        return true;
    }
    ShowFlatMessageBox(m_hwnd, Tr(L"파일 저장에 실패했습니다."), Tr(L"오류"), MB_ICONERROR | MB_OK);
    return false;
}

bool MainWindow::IsUntitledEmptyDoc(int index) const {
    if (index < 0 || index >= (int)m_docs.size()) return false;
    const auto& doc = m_docs[index];
    if (!doc.filePath.empty()) return false;
    if (!doc.tocEntries.empty()) return false;
    if (index == m_activeDoc) {
        if (m_mainEditor && GetWindowTextLengthW(m_mainEditor) > 0) return false;
        if (GetWindowTextLengthW(m_refEditor) > 0) return false;
        return doc.refTabs.size() <= 1;
    }
    if (doc.edit && IsWindow(doc.edit)) {
        if (GetWindowTextLengthW(doc.edit) > 0) return false;
        return doc.refTabs.size() <= 1;
    }
    return !doc.modified || doc.rtfContent.empty();
}

// 30초마다 호출: 변경이 있고 입력이 2초 이상 멈춰 있을 때만 세션 파일을 임시 파일+교체 방식으로 저장
void MainWindow::DoAutoSave() {
    if (!m_settings.saveSession || !m_autoSaveDirty) return;
    if (GetTickCount64() - m_lastEditTick < 2000) return;
    m_autoSaveDirty = false;
    SyncCurrentDocFromEditor();
    SyncAllDocRtf();
    SaveSessionToFile(GetSessionFilePath(), m_docs, m_activeDoc);
}

// 저장 / 저장 안 함 / 취소. 닫아도 되면 true.
bool MainWindow::ConfirmCloseDoc(int index) {
    if (index < 0 || index >= (int)m_docs.size()) return true;
    std::wstring msg = L"'" + m_docs[index].displayName + Tr(L"'에 저장하지 않은 변경사항이 있습니다.\n저장하시겠습니까?");
    int ans = ShowFlatMessageBox(m_hwnd, msg.c_str(), Tr(L"저장 확인"), MB_ICONWARNING | MB_YESNOCANCEL);
    if (ans == IDCANCEL) return false;
    if (ans == IDYES) return SaveDocAt(index, false);
    return true;      // 저장 안 함
}

void MainWindow::RemoveDocAt(int index) {
    if (index < 0 || index >= (int)m_docs.size()) return;
    const bool wasActive = (index == m_activeDoc);
    DestroyDocEditor(m_docs[index]);
    m_docs.erase(m_docs.begin() + index);
    if (m_docs.empty()) {
        m_activeDoc = -1;
        m_mainEditor = nullptr;
        CmdNewFile();
        return;
    }
    if (index < m_activeDoc) {
        --m_activeDoc;                       // 앞쪽 탭을 닫으면 활성 인덱스도 하나 당겨진다
    } else if (wasActive) {
        m_activeDoc = (std::min)(index, (int)m_docs.size() - 1);
    }
    if (wasActive) LoadActiveDocToEditor();
    RefreshDocTabBar();
    UpdateWindowTitle();
}

void MainWindow::CmdCloseTab(int index) {
    if (index < 0 || index >= (int)m_docs.size()) return;
    if (index == m_activeDoc) SyncCurrentDocFromEditor();

    bool isEmptyUntitled = IsUntitledEmptyDoc(index);
    if (m_docs.size() == 1 && isEmptyUntitled) {
        PostMessageW(m_hwnd, WM_CLOSE, 0, 0);
        return;
    }
    if (!isEmptyUntitled && m_docs[index].modified && !ConfirmCloseDoc(index)) return;
    RemoveDocAt(index);
}

void MainWindow::CmdCloseAll() {
    int ans = ShowFlatMessageBox(m_hwnd,
        Tr(L"현재 열린 모든 탭을 닫고 빈 탭 1개만 남깁니다.\n저장하지 않은 변경사항은 사라집니다. 계속하시겠습니까?"),
        Tr(L"모두 닫기 경고"), MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2);
    if (ans != IDYES) return;

    DestroyAllEditors();
    m_docs.clear();
    m_activeDoc = -1;
    CmdNewFile();
}
