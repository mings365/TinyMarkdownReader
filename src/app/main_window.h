#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <commctrl.h>
#include <richedit.h>

#include "../core/types.h"
#include "../io/file_io.h"
#include "../markdown/parser.h"
#include "../reader/d2d_renderer.h"

enum class ViewMode {
    Read,
    Split,
    Edit
};

struct DocumentTab {
    DocumentData document;
    HWND editor = nullptr;
    ViewMode mode = ViewMode::Read;
    float scrollY = 0;
    WString search;
    bool welcome = false;
    bool visual = false;
};

// Command IDs
#define ID_FILE_NEW             1001
#define ID_FILE_OPEN            1002
#define ID_FILE_SAVE            1003
#define ID_FILE_SAVEAS          1004
#define ID_FILE_RELOAD          1005
#define ID_FILE_PRINT           1006
#define ID_FILE_EXIT            1007
#define ID_FILE_CLOSE           1008
#define ID_FILE_PDF             1009

#define ID_EDIT_UNDO            1011
#define ID_EDIT_REDO            1012
#define ID_EDIT_CUT             1013
#define ID_EDIT_COPY            1014
#define ID_EDIT_PASTE           1015
#define ID_EDIT_SELECTALL       1016
#define ID_EDIT_FIND            1017
#define ID_EDIT_FINDNEXT        1018

#define ID_VIEW_READ            1021
#define ID_VIEW_SPLIT           1022
#define ID_VIEW_EDIT            1023
#define ID_VIEW_OUTLINE         1024
#define ID_VIEW_STATUSBAR       1025
#define ID_VIEW_VISUAL          1026
#define ID_VIEW_SOURCE          1027
#define ID_INSERT_LINK          1044

#define ID_INSERT_H1            1037
#define ID_INSERT_H2            1038
#define ID_INSERT_BOLD          1039
#define ID_INSERT_ITALIC        1040
#define ID_INSERT_CODE          1041

#define ID_TOOLS_STATS          1051
#define ID_TOOLS_DEFAULT_APP     1053
#define ID_LANGUAGE_SYSTEM       1071
#define ID_LANGUAGE_CHINESE      1072
#define ID_LANGUAGE_ENGLISH      1073

#define ID_HELP_TOPICS          1061
#define ID_HELP_ABOUT           1062

#define ID_FIND_EDIT            1101
#define ID_FIND_NEXT_BTN        1102
#define ID_FIND_CLOSE_BTN       1103
#define ID_TOOLBAR_MORE         1201
#define ID_EDITOR_STYLE         1203
#define ID_PARAGRAPH_STYLE      1204

#define TIMER_PREVIEW           1

class MainWindow {
private:
    HWND m_hwndMain = nullptr;
    HWND m_hwndToolbar = nullptr;
    HWND m_hwndFormatbar = nullptr;
    HWND m_hwndEditorStyle = nullptr;
    HWND m_hwndParagraphStyle = nullptr;
    HWND m_hwndStatus = nullptr;
    HWND m_hwndOutline = nullptr;
    HWND m_hwndOutlineTitle = nullptr;
    HWND m_hwndTabs = nullptr;
    HWND m_hwndEditor = nullptr;
    HWND m_hwndCanvas = nullptr;
    HWND m_hwndFindBar = nullptr;
    HWND m_hwndFindEdit = nullptr;

    HMODULE m_hRichEdit = nullptr;
    D2DRenderer m_renderer;
    POINT m_linkDown={};
    WString m_pressedLink;

    Vector<DocumentTab*> m_tabs;
    size_t m_activeTab = (size_t)-1;
    HIMAGELIST m_toolbarImages = nullptr;
    DocumentData& Document() { return m_tabs[m_activeTab]->document; }
    Vector<MarkdownBlock> m_blocks;

    ViewMode m_mode = ViewMode::Read;
    bool m_showOutline = true;
    bool m_showStatusBar = true;
    bool m_showFindBar = false;
    bool m_loading = true;
    bool m_compactToolbar = false;
    bool m_previewDirty = true;
    bool m_stylePending = false;
    int m_layoutWidth = -1;
    int m_dpi = 96;

    float m_splitRatio = 0.5f;
    bool m_isDraggingSplitter = false;
    int m_splitterX = 0;
    int m_splitterWidth = 5;

    HFONT m_hEditorFont = nullptr;
    HFONT m_hUiFont = nullptr;
    WString m_lastSearchText;

    static LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK CanvasWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK FindBarWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK TabSubclassProc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);

    void CreateMainMenu();
    void ApplyLanguage();
    void CreateToolbar();
    void UpdateToolbarState();
    void ShowToolbarMenu();
    void CreateStatusBar();
    void CreateOutline();
    HWND MakeEditor(DocumentTab* tab);
    bool CreateEditor(const wchar_t* initial=L"");
    void LeaveTab();
    HWND EditTarget() const;
    WString DocumentTitle();
    void CreateCanvas();
    void CreateFindBar();
    void SwitchTab(size_t index);
    bool CloseActiveTab();
    bool ConfirmAllChanges();
    void UpdateTabTitle();

    void UpdateLayoutPositions();
    void UpdateStatusBarText();
    void UpdateOutlineTree();
    void SetViewMode(ViewMode mode);
    void SetEditorVisual(bool visual);
    bool ApplyEditorStyle();
    void ToggleOutline();
    void ToggleFindBar();

    void RefreshPreview();
    void OnEditorChange();

    bool ConfirmDiscardChanges();
    void NewDocument();
    void OpenDocumentDialog();
    bool LoadDocument(const wchar_t* path, bool newTab = false);
    bool SaveDocument(bool saveAs = false);
    void ReloadDocument();
    void InsertSnippet(const wchar_t* snippet, int cursorOffset);

    void DoFindNext(bool reverse = false);
    void ShowStatistics();
    void ShowAboutDialog();
    void ShowHelpDialog();

public:
    MainWindow() = default;
    ~MainWindow();

    bool Create(int nCmdShow = SW_SHOWMAXIMIZED);
    void RunMessageLoop();

    bool OpenFileDirect(const wchar_t* path);
    void Teardown();
    bool SmokeTest(const wchar_t* imagePath);
};
