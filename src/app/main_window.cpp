#include "../core/language.h"
#include "main_window.h"
#include "../core/memory.h"
#include <commdlg.h>
#include <shellapi.h>
#include <windowsx.h>
#include "../reader/printing.h"
#include "editor.h"
#include "file_association.h"

static const wchar_t* MAIN_CLASS = L"NativeMarkdownReader.Main";
static const wchar_t* CANVAS_CLASS = L"NativeMarkdownReader.Canvas";
static const wchar_t* FIND_CLASS = L"NativeMarkdownReader.Find";

static const wchar_t* ToolbarTip(UINT id){
    switch(id){
    case ID_FILE_NEW:return Tr(L"新建标签 (Ctrl+N)",L"New tab (Ctrl+N)");case ID_FILE_OPEN:return Tr(L"打开文件 (Ctrl+O)",L"Open file (Ctrl+O)");case ID_FILE_SAVE:return Tr(L"保存当前文档 (Ctrl+S)",L"Save document (Ctrl+S)");
    case ID_EDIT_UNDO:return Tr(L"撤销 (Ctrl+Z)",L"Undo (Ctrl+Z)");case ID_EDIT_REDO:return Tr(L"重做 (Ctrl+Y)",L"Redo (Ctrl+Y)");
    case ID_VIEW_READ:return Tr(L"阅读布局 (Ctrl+1)",L"Reading view (Ctrl+1)");case ID_VIEW_SPLIT:return Tr(L"双栏布局 (Ctrl+2)",L"Split view (Ctrl+2)");case ID_VIEW_EDIT:return Tr(L"编辑布局 (Ctrl+3)",L"Editing view (Ctrl+3)");
    case ID_VIEW_OUTLINE:return Tr(L"显示或隐藏文档大纲 (Ctrl+Shift+O)",L"Show or hide outline (Ctrl+Shift+O)");case ID_EDIT_FIND:return Tr(L"查找 (Ctrl+F)",L"Find (Ctrl+F)");
    case ID_INSERT_BOLD:return Tr(L"粗体 (Ctrl+B)",L"Bold (Ctrl+B)");case ID_INSERT_ITALIC:return Tr(L"斜体 (Ctrl+I)",L"Italic (Ctrl+I)");case ID_INSERT_LINK:return Tr(L"插入或编辑超链接 (Ctrl+K)",L"Insert or edit link (Ctrl+K)");
    case ID_TOOLBAR_MORE:return Tr(L"更多：另存为、打印、PDF 与文档信息",L"More: Save As, Print, PDF and document info");
    }return nullptr;
}

static void ErrorBox(HWND owner, const wchar_t* message) {
    MessageBoxW(owner, message, L"Tiny Markdown Reader", MB_OK | MB_ICONERROR);
}

static void UpdateScroll(HWND canvas, D2DRenderer& renderer) {
    SCROLLINFO si = { sizeof(si), SIF_RANGE | SIF_PAGE | SIF_POS };
    si.nMax = (int)renderer.GetTotalHeight();
    si.nPage = (UINT)renderer.GetViewportHeight();
    si.nPos = (int)renderer.GetScrollY();
    SetScrollInfo(canvas, SB_VERT, &si, TRUE);
    InvalidateRect(canvas, nullptr, FALSE);
}

MainWindow::~MainWindow() { Teardown(); }

static HIMAGELIST ToolbarImages(int size) {
    HIMAGELIST images = ImageList_Create(size, size, ILC_COLOR32 | ILC_MASK, 13, 0);
    HDC dc = CreateCompatibleDC(nullptr);
    BITMAPINFO info = {}; info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=size; info.bmiHeader.biHeight=-size;
    info.bmiHeader.biPlanes=1; info.bmiHeader.biBitCount=32;
    void* bits=nullptr; HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    if (!images || !dc || !bitmap) { if(images)ImageList_Destroy(images);if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);return nullptr; }
    HGDIOBJ oldBitmap=SelectObject(dc,bitmap);
    SetMapMode(dc,MM_ANISOTROPIC);SetWindowExtEx(dc,20,20,nullptr);SetViewportExtEx(dc,size,size,nullptr);
    HPEN pen=CreatePen(PS_SOLID,1,GetSysColor(COLOR_BTNTEXT));HGDIOBJ oldPen=SelectObject(dc,pen);
    HBRUSH clear=CreateSolidBrush(RGB(255,0,255));HGDIOBJ oldBrush=SelectObject(dc,GetStockObject(NULL_BRUSH));
    auto line=[&](int x,int y,int xx,int yy){MoveToEx(dc,x,y,nullptr);LineTo(dc,xx,yy);};
    for(int icon=0;icon<13;++icon){
        RECT all={0,0,20,20};FillRect(dc,&all,clear);
        switch(icon){
        case 0: Rectangle(dc,3,2,15,18);line(10,2,15,7);line(10,2,10,7);line(10,7,15,7);break;
        case 1: {POINT folder[]={{2,7},{2,4},{8,4},{10,7},{18,7},{15,17},{2,17},{2,7}};Polyline(dc,folder,8);line(2,9,16,9);break;}
        case 2: Rectangle(dc,3,2,17,18);Rectangle(dc,6,2,13,8);Rectangle(dc,6,12,14,18);break;
        case 3: Rectangle(dc,4,2,16,18);line(6,6,14,6);line(6,10,14,10);line(6,14,12,14);break;
        case 4: Rectangle(dc,2,3,18,17);line(10,3,10,17);line(4,6,8,6);line(12,6,16,6);line(4,10,8,10);line(12,10,16,10);break;
        case 5: {POINT pencil[]={{3,17},{4,12},{14,2},{18,6},{8,16},{3,17}};Polyline(dc,pencil,6);line(12,4,16,8);break;}
        case 6: line(3,3,3,16);line(3,6,8,6);line(3,13,8,13);Rectangle(dc,8,4,18,8);Rectangle(dc,8,11,18,15);break;
        case 7: Ellipse(dc,2,2,14,14);line(12,12,18,18);break;
        case 8: case 9:{bool undo=icon==8;POINT arc[]={{undo?4:16,8},{10,8},{undo?16:4,12},{undo?16:4,17}};Polyline(dc,arc,4);int x=undo?4:16;line(x,8,undo?8:12,4);line(x,8,undo?8:12,12);break;}
        case 10: case 11:{HFONT font=CreateFontW(-17,0,0,0,icon==10?FW_BOLD:FW_NORMAL,icon==11,FALSE,FALSE,DEFAULT_CHARSET,0,0,NONANTIALIASED_QUALITY,0,L"Segoe UI");HGDIOBJ old=SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,GetSysColor(COLOR_BTNTEXT));TextOutW(dc,5,1,icon==10?L"B":L"I",1);SelectObject(dc,old);DeleteObject(font);break;}
        case 12:RoundRect(dc,2,4,12,12,5,5);RoundRect(dc,8,9,18,17,5,5);line(7,8,13,13);break;
        }
        GdiFlush();auto pixels=(uint32_t*)bits;
        for(int p=0;p<size*size;++p)if((pixels[p]&0xffffff)!=0xff00ff)pixels[p]|=0xff000000;
        SelectObject(dc,oldBitmap);ImageList_AddMasked(images,bitmap,RGB(255,0,255));SelectObject(dc,bitmap);
    }
    SelectObject(dc,oldBrush);SelectObject(dc,oldPen);SelectObject(dc,oldBitmap);
    DeleteObject(pen);DeleteObject(clear);DeleteObject(bitmap);DeleteDC(dc);return images;
}

void MainWindow::CreateMainMenu() {
    HMENU menu = CreateMenu();
    auto submenu = [&](const wchar_t* label) { HMENU sub = CreatePopupMenu(); AppendMenuW(menu, MF_POPUP, (UINT_PTR)sub, label); return sub; };
    auto item = [](HMENU sub, UINT id, const wchar_t* label) { AppendMenuW(sub, MF_STRING, id, label); };
    HMENU file = submenu(Tr(L"文件(&F)",L"&File"));
    item(file, ID_FILE_NEW, Tr(L"新建\tCtrl+N",L"New\tCtrl+N")); item(file, ID_FILE_OPEN, Tr(L"打开…\tCtrl+O",L"Open…\tCtrl+O"));
    item(file, ID_FILE_SAVE, Tr(L"保存\tCtrl+S",L"Save\tCtrl+S")); item(file, ID_FILE_SAVEAS, Tr(L"另存为…\tCtrl+Shift+S",L"Save As…\tCtrl+Shift+S"));
    item(file, ID_FILE_RELOAD, Tr(L"重新加载\tF5",L"Reload\tF5"));
    item(file, ID_FILE_CLOSE, Tr(L"关闭当前标签\tCtrl+W",L"Close Tab\tCtrl+W"));
    AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
    item(file, ID_FILE_PRINT, Tr(L"打印…\tCtrl+P",L"Print…\tCtrl+P"));item(file, ID_FILE_PDF, Tr(L"导出 PDF…\tCtrl+Shift+P",L"Export PDF…\tCtrl+Shift+P"));
    item(file, ID_FILE_EXIT, Tr(L"退出\tAlt+F4",L"Exit\tAlt+F4"));
    HMENU edit = submenu(Tr(L"编辑(&E)",L"&Edit"));
    item(edit, ID_EDIT_UNDO, Tr(L"撤销\tCtrl+Z",L"Undo\tCtrl+Z")); item(edit, ID_EDIT_REDO, Tr(L"重做\tCtrl+Y",L"Redo\tCtrl+Y"));
    AppendMenuW(edit, MF_SEPARATOR, 0, nullptr);
    item(edit, ID_EDIT_CUT, Tr(L"剪切\tCtrl+X",L"Cut\tCtrl+X")); item(edit, ID_EDIT_COPY, Tr(L"复制\tCtrl+C",L"Copy\tCtrl+C"));
    item(edit, ID_EDIT_PASTE, Tr(L"粘贴\tCtrl+V",L"Paste\tCtrl+V")); item(edit, ID_EDIT_SELECTALL, Tr(L"全选\tCtrl+A",L"Select All\tCtrl+A"));
    item(edit, ID_EDIT_FIND, Tr(L"查找…\tCtrl+F",L"Find…\tCtrl+F")); item(edit, ID_EDIT_FINDNEXT, Tr(L"查找下一项\tF3",L"Find Next\tF3"));
    HMENU view = submenu(Tr(L"视图(&V)",L"&View"));
    item(view, ID_VIEW_READ, Tr(L"阅读\tCtrl+1",L"Read\tCtrl+1")); item(view, ID_VIEW_SPLIT, Tr(L"双栏\tCtrl+2",L"Split\tCtrl+2"));
    item(view, ID_VIEW_EDIT, Tr(L"编辑\tCtrl+3",L"Edit\tCtrl+3"));
    item(view, ID_VIEW_VISUAL, Tr(L"可视化编辑\tCtrl+4",L"Visual Editing\tCtrl+4"));item(view, ID_VIEW_SOURCE, Tr(L"源码编辑\tCtrl+5",L"Source Editing\tCtrl+5"));
    AppendMenuW(view, MF_SEPARATOR, 0, nullptr);
    item(view, ID_VIEW_OUTLINE, Tr(L"文档大纲\tCtrl+Shift+O",L"Outline\tCtrl+Shift+O")); item(view, ID_VIEW_STATUSBAR, Tr(L"状态栏",L"Status Bar"));
    HMENU insert = submenu(Tr(L"插入(&I)",L"&Insert"));
    item(insert, ID_INSERT_H1, Tr(L"一级标题",L"Heading 1")); item(insert, ID_INSERT_H2, Tr(L"二级标题",L"Heading 2"));
    item(insert, ID_INSERT_BOLD, Tr(L"粗体\tCtrl+B",L"Bold\tCtrl+B")); item(insert, ID_INSERT_ITALIC, Tr(L"斜体\tCtrl+I",L"Italic\tCtrl+I"));item(insert,ID_INSERT_LINK,Tr(L"超链接…\tCtrl+K",L"Link…\tCtrl+K")); item(insert, ID_INSERT_CODE, Tr(L"代码块",L"Code Block"));
    HMENU tools = submenu(Tr(L"工具(&T)",L"&Tools"));
    item(tools, ID_TOOLS_STATS, Tr(L"文档信息",L"Document Info"));
    item(tools, ID_TOOLS_DEFAULT_APP, Tr(L"设置 .md 默认程序…",L"Set Default App for .md…"));
    HMENU languages=CreatePopupMenu();
    AppendMenuW(tools,MF_POPUP,(UINT_PTR)languages,Tr(L"语言 / Language",L"Language / 语言"));
    item(languages,ID_LANGUAGE_SYSTEM,Tr(L"跟随系统",L"Follow System"));
    item(languages,ID_LANGUAGE_CHINESE,L"中文");item(languages,ID_LANGUAGE_ENGLISH,L"English");
    CheckMenuRadioItem(languages,ID_LANGUAGE_SYSTEM,ID_LANGUAGE_ENGLISH,ID_LANGUAGE_SYSTEM+(UINT)GetLanguage(),MF_BYCOMMAND);
    HMENU help = submenu(Tr(L"帮助(&H)",L"&Help"));
    item(help, ID_HELP_TOPICS, Tr(L"使用帮助\tF1",L"Help Topics\tF1")); item(help, ID_HELP_ABOUT, Tr(L"关于 Tiny Markdown Reader",L"About Tiny Markdown Reader"));
    HMENU old=GetMenu(m_hwndMain);SetMenu(m_hwndMain, menu);if(old)DestroyMenu(old);
}

void MainWindow::ApplyLanguage(){
    HWND focus=GetFocus();
    CreateMainMenu();DrawMenuBar(m_hwndMain);
    // Only recreate the small toolbar controls; document editors keep text and undo history.
    DestroyWindow(m_hwndToolbar);DestroyWindow(m_hwndFormatbar);
    DestroyWindow(m_hwndEditorStyle);DestroyWindow(m_hwndParagraphStyle);
    if(m_toolbarImages)ImageList_Destroy(m_toolbarImages);m_toolbarImages=nullptr;
    CreateToolbar();m_compactToolbar=false;
    SetWindowTextW(m_hwndOutlineTitle,Tr(L"  文档大纲",L"  Outline"));
    SetDlgItemTextW(m_hwndFindBar,ID_FIND_NEXT_BTN,Tr(L"下一项",L"Next"));
    SetDlgItemTextW(m_hwndFindBar,ID_FIND_CLOSE_BTN,Tr(L"关闭",L"Close"));
    size_t active=m_activeTab;
    for(size_t i=0;i<m_tabs.size();++i){m_activeTab=i;UpdateTabTitle();}m_activeTab=active;
    HMENU menu=GetMenu(m_hwndMain);
    CheckMenuRadioItem(menu,ID_VIEW_READ,ID_VIEW_EDIT,m_mode==ViewMode::Read?ID_VIEW_READ:m_mode==ViewMode::Split?ID_VIEW_SPLIT:ID_VIEW_EDIT,MF_BYCOMMAND);
    CheckMenuRadioItem(menu,ID_VIEW_VISUAL,ID_VIEW_SOURCE,m_tabs[active]->visual?ID_VIEW_VISUAL:ID_VIEW_SOURCE,MF_BYCOMMAND);
    CheckMenuItem(menu,ID_VIEW_OUTLINE,MF_BYCOMMAND|(m_showOutline?MF_CHECKED:MF_UNCHECKED));
    CheckMenuItem(menu,ID_VIEW_STATUSBAR,MF_BYCOMMAND|(m_showStatusBar?MF_CHECKED:MF_UNCHECKED));
    UpdateLayoutPositions();UpdateStatusBarText();
    if(IsWindow(focus))SetFocus(focus);
}

void MainWindow::CreateToolbar(){
    int dpi=m_dpi;
    auto px=[&](int n){return MulDiv(n,dpi,96);};m_toolbarImages=ToolbarImages(px(20));
    auto bar=[&]() __attribute__((noinline)) {HWND window=CreateWindowExW(0,TOOLBARCLASSNAMEW,nullptr,WS_CHILD|WS_VISIBLE|TBSTYLE_FLAT|TBSTYLE_LIST|TBSTYLE_TOOLTIPS|CCS_NORESIZE|CCS_NOPARENTALIGN,0,0,0,0,m_hwndMain,nullptr,GetModuleHandleW(nullptr),nullptr);
        SendMessageW(window,TB_BUTTONSTRUCTSIZE,sizeof(TBBUTTON),0);SendMessageW(window,TB_SETIMAGELIST,0,(LPARAM)m_toolbarImages);SendMessageW(window,WM_SETFONT,(WPARAM)m_hUiFont,TRUE);
        SendMessageW(window,TB_SETEXTENDEDSTYLE,0,TBSTYLE_EX_MIXEDBUTTONS|TBSTYLE_EX_DRAWDDARROWS);SendMessageW(window,TB_SETBUTTONSIZE,0,MAKELPARAM(px(28),px(30)));return window;};
    m_hwndToolbar=bar();m_hwndFormatbar=bar();
    struct Button{int id;const wchar_t* name;int image;BYTE style;};
    Button main[]={
        {ID_FILE_NEW,Tr(L"新建",L"New"),0,0},{ID_FILE_OPEN,Tr(L"打开",L"Open"),1,0},{ID_FILE_SAVE,Tr(L"保存",L"Save"),2,0},{0,L"",px(8),BTNS_SEP},
        {ID_EDIT_UNDO,Tr(L"撤销",L"Undo"),8,0},{ID_EDIT_REDO,Tr(L"重做",L"Redo"),9,0},{0,L"",px(8),BTNS_SEP},
        {ID_VIEW_READ,Tr(L"阅读",L"Read"),3,BTNS_CHECKGROUP|BTNS_SHOWTEXT},{ID_VIEW_SPLIT,Tr(L"双栏",L"Split"),4,BTNS_CHECKGROUP|BTNS_SHOWTEXT},{ID_VIEW_EDIT,Tr(L"编辑",L"Edit"),5,BTNS_CHECKGROUP|BTNS_SHOWTEXT},{0,L"",px(8),BTNS_SEP},
        {ID_VIEW_OUTLINE,Tr(L"大纲",L"Outline"),6,BTNS_CHECK|BTNS_SHOWTEXT},{ID_EDIT_FIND,Tr(L"查找",L"Find"),7,BTNS_SHOWTEXT},{0,L"",px(8),BTNS_SEP},{ID_TOOLBAR_MORE,Tr(L"更多",L"More"),I_IMAGENONE,BTNS_WHOLEDROPDOWN|BTNS_SHOWTEXT}};
    Button format[]={{0,L"",px(g_english?254:200),BTNS_SEP},{ID_INSERT_BOLD,Tr(L"粗体",L"Bold"),10,BTNS_CHECK},{ID_INSERT_ITALIC,Tr(L"斜体",L"Italic"),11,BTNS_CHECK},{ID_INSERT_LINK,Tr(L"超链接",L"Link"),12,0}};
    auto add=[&](HWND window,const Button& item){TBBUTTON button={};button.idCommand=item.id;button.iBitmap=item.image;button.fsState=TBSTATE_ENABLED;button.fsStyle=item.style|(item.id?BTNS_AUTOSIZE:0);button.iString=(INT_PTR)item.name;SendMessageW(window,TB_ADDBUTTONSW,1,(LPARAM)&button);};
    for(const auto& button:main)add(m_hwndToolbar,button);for(const auto& button:format)add(m_hwndFormatbar,button);
    auto combo=[&](int id) __attribute__((noinline)) {HWND window=CreateWindowExW(0,L"COMBOBOX",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|CBS_DROPDOWNLIST,0,0,0,0,m_hwndMain,(HMENU)(INT_PTR)id,GetModuleHandleW(nullptr),nullptr);SendMessageW(window,WM_SETFONT,(WPARAM)m_hUiFont,TRUE);return window;};
    m_hwndEditorStyle=combo(ID_EDITOR_STYLE);m_hwndParagraphStyle=combo(ID_PARAGRAPH_STYLE);
    SendMessageW(m_hwndEditorStyle,CB_ADDSTRING,0,(LPARAM)Tr(L"可视化编辑",L"Visual Editing"));SendMessageW(m_hwndEditorStyle,CB_ADDSTRING,0,(LPARAM)Tr(L"源码编辑",L"Source Editing"));
    const wchar_t* paragraphs[]={Tr(L"正文",L"Normal"),Tr(L"标题 1",L"Heading 1"),Tr(L"标题 2",L"Heading 2"),Tr(L"标题 3",L"Heading 3"),Tr(L"标题 4",L"Heading 4"),Tr(L"标题 5",L"Heading 5"),Tr(L"标题 6",L"Heading 6")};for(auto name:paragraphs)SendMessageW(m_hwndParagraphStyle,CB_ADDSTRING,0,(LPARAM)name);
}

HWND MainWindow::EditTarget() const{
    HWND focus=GetFocus();
    if(m_showFindBar && focus==m_hwndFindEdit)return focus;
    if(m_mode==ViewMode::Read || (m_mode==ViewMode::Split && focus==m_hwndCanvas))return m_hwndCanvas;
    return m_hwndEditor;
}

void MainWindow::UpdateToolbarState(){
    if(m_activeTab>=m_tabs.size()||m_loading)return;
    bool editing=m_mode!=ViewMode::Read;
    auto enable=[&](UINT id,bool value){SendMessageW(m_hwndToolbar,TB_ENABLEBUTTON,id,MAKELONG(value,0));EnableMenuItem(GetMenu(m_hwndMain),id,MF_BYCOMMAND|(value?MF_ENABLED:MF_GRAYED));};
    HWND target=EditTarget();bool writable=target!=m_hwndCanvas;
    enable(ID_FILE_SAVE,Document().isDirty||Document().filePath.empty());
    enable(ID_EDIT_UNDO,writable && SendMessageW(target,EM_CANUNDO,0,0));
    enable(ID_EDIT_REDO,target==m_hwndEditor && SendMessageW(target,EM_CANREDO,0,0));
    enable(ID_EDIT_CUT,writable);enable(ID_EDIT_PASTE,writable);
    CheckMenuItem(GetMenu(m_hwndMain),ID_VIEW_STATUSBAR,MF_BYCOMMAND|(m_showStatusBar?MF_CHECKED:MF_UNCHECKED));
    for(UINT id=ID_VIEW_READ;id<=ID_VIEW_EDIT;++id)SendMessageW(m_hwndToolbar,TB_CHECKBUTTON,id,MAKELONG(id==(m_mode==ViewMode::Read?ID_VIEW_READ:m_mode==ViewMode::Split?ID_VIEW_SPLIT:ID_VIEW_EDIT),0));
    SendMessageW(m_hwndToolbar,TB_CHECKBUTTON,ID_VIEW_OUTLINE,MAKELONG(m_showOutline,0));
    if(editing){auto state=GetEditorSelectionState(m_hwndEditor);SendMessageW(m_hwndFormatbar,TB_CHECKBUTTON,ID_INSERT_BOLD,MAKELONG(state.bold,0));SendMessageW(m_hwndFormatbar,TB_CHECKBUTTON,ID_INSERT_ITALIC,MAKELONG(state.italic,0));
        if(!SendMessageW(m_hwndParagraphStyle,CB_GETDROPPEDSTATE,0,0))SendMessageW(m_hwndParagraphStyle,CB_SETCURSEL,state.heading,0);
        if(!SendMessageW(m_hwndEditorStyle,CB_GETDROPPEDSTATE,0,0))SendMessageW(m_hwndEditorStyle,CB_SETCURSEL,m_tabs[m_activeTab]->visual?0:1,0);
    }
}

void MainWindow::ShowToolbarMenu(){
    HMENU menu=CreatePopupMenu();
    const UINT ids[]={ID_FILE_SAVEAS,ID_FILE_RELOAD,0,ID_FILE_PRINT,ID_FILE_PDF,0,ID_TOOLS_STATS,ID_VIEW_STATUSBAR};
    for(auto id:ids){
        if(!id){AppendMenuW(menu,MF_SEPARATOR,0,nullptr);continue;}
        wchar_t label[128]={};
        GetMenuStringW(GetMenu(m_hwndMain),id,label,128,MF_BYCOMMAND);
        AppendMenuW(menu,MF_STRING|(id==ID_VIEW_STATUSBAR&&m_showStatusBar?MF_CHECKED:0),id,label);
    }
    HWND bar=m_hwndToolbar;RECT rect={};SendMessageW(bar,TB_GETRECT,ID_TOOLBAR_MORE,(LPARAM)&rect);MapWindowPoints(bar,nullptr,(POINT*)&rect,2);
    UINT command=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_LEFTALIGN|TPM_TOPALIGN,rect.left,rect.bottom,0,m_hwndMain,nullptr);DestroyMenu(menu);if(command)SendMessageW(m_hwndMain,WM_COMMAND,command,0);
}
void MainWindow::CreateStatusBar() {
    m_hwndStatus = CreateWindowExW(0, STATUSCLASSNAMEW, nullptr, WS_CHILD | WS_VISIBLE,
        0, 0, 0, 0, m_hwndMain, nullptr, GetModuleHandleW(nullptr), nullptr);
}

void MainWindow::CreateOutline() {
    m_hwndOutlineTitle=CreateWindowExW(0,L"STATIC",Tr(L"  文档大纲",L"  Outline"),WS_CHILD|WS_VISIBLE|SS_CENTERIMAGE,0,0,0,0,m_hwndMain,nullptr,GetModuleHandleW(nullptr),nullptr);
    SendMessageW(m_hwndOutlineTitle,WM_SETFONT,(WPARAM)m_hUiFont,TRUE);
    m_hwndOutline = CreateWindowExW(WS_EX_CLIENTEDGE, WC_TREEVIEWW, nullptr,
        WS_CHILD | WS_VISIBLE | TVS_HASLINES | TVS_LINESATROOT | TVS_SHOWSELALWAYS | TVS_HASBUTTONS,
        0, 0, 0, 0, m_hwndMain, nullptr, GetModuleHandleW(nullptr), nullptr);
    SendMessageW(m_hwndOutline, WM_SETFONT, (WPARAM)m_hUiFont, TRUE);
}

void MainWindow::LeaveTab(){
    if(m_activeTab>=m_tabs.size())return;
    auto old=m_tabs[m_activeTab];old->mode=m_mode;old->scrollY=m_renderer.GetScrollY();old->search=m_lastSearchText;
    ShowWindow(m_hwndEditor,SW_HIDE);
}

HWND MainWindow::MakeEditor(DocumentTab* tab){
    HWND editor = CreateWindowExW(WS_EX_CLIENTEDGE, MSFTEDIT_CLASS, L"",
        WS_CHILD | WS_TABSTOP | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | ES_NOHIDESEL | WS_VSCROLL,
        0, 0, 0, 0, m_hwndMain, (HMENU)1200, GetModuleHandleW(nullptr), nullptr);
    if(!editor)return nullptr;
    SendMessageW(editor, EM_SETTEXTMODE, TM_RICHTEXT, 0);
    RevokeDragDrop(editor);DragAcceptFiles(editor,TRUE);
    SetWindowSubclass(editor,MarkdownEditorProc,1,(DWORD_PTR)tab);
    SendMessageW(editor, EM_EXLIMITTEXT, 0, EditorLimit);
    SendMessageW(editor, EM_SETEVENTMASK, 0, ENM_CHANGE | ENM_SELCHANGE);
    SendMessageW(editor, WM_SETFONT, (WPARAM)m_hEditorFont, TRUE);
    SendMessageW(editor, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(12,12));
    return editor;
}

bool MainWindow::CreateEditor(const wchar_t* initial) {
    auto tab=new DocumentTab();
    HWND editor=MakeEditor(tab);
    if(!editor || !SetEditorText(editor,initial)){
        if(editor)DestroyWindow(editor);
        delete tab;return false;
    }
    bool loading=m_loading;m_loading=true;LeaveTab();
    m_hwndEditor=editor;
    tab->editor=m_hwndEditor;m_tabs.push_back(tab);m_activeTab=m_tabs.size()-1;
    TCITEMW item={};item.mask=TCIF_TEXT;item.pszText=const_cast<wchar_t*>(Tr(L"新文档  ×",L"Untitled  ×"));
    SendMessageW(m_hwndTabs,TCM_INSERTITEMW,m_activeTab,(LPARAM)&item);TabCtrl_SetCurSel(m_hwndTabs,(int)m_activeTab);
    m_mode=ViewMode::Read;m_renderer.SetScrollY(0);m_lastSearchText.clear();m_previewDirty=true;m_loading=loading;return true;
}

void MainWindow::CreateCanvas() {
    m_hwndCanvas = CreateWindowExW(0, CANVAS_CLASS, nullptr,
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL, 0, 0, 0, 0,
        m_hwndMain, nullptr, GetModuleHandleW(nullptr), this);
}

void MainWindow::CreateFindBar() {
    m_hwndFindBar = CreateWindowExW(0, FIND_CLASS, nullptr, WS_CHILD,
        0, 0, 0, 0, m_hwndMain, nullptr, GetModuleHandleW(nullptr), this);
    m_hwndFindEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
        8, 5, 260, 26, m_hwndFindBar, (HMENU)ID_FIND_EDIT, GetModuleHandleW(nullptr), nullptr);
    HWND next = CreateWindowExW(0, L"BUTTON", Tr(L"下一项",L"Next"), WS_CHILD | WS_VISIBLE | WS_TABSTOP,
        276, 5, 85, 26, m_hwndFindBar, (HMENU)ID_FIND_NEXT_BTN, GetModuleHandleW(nullptr), nullptr);
    HWND close = CreateWindowExW(0, L"BUTTON", Tr(L"关闭",L"Close"), WS_CHILD | WS_VISIBLE | WS_TABSTOP,
        368, 5, 65, 26, m_hwndFindBar, (HMENU)ID_FIND_CLOSE_BTN, GetModuleHandleW(nullptr), nullptr);
    SendMessageW(m_hwndFindEdit, WM_SETFONT, (WPARAM)m_hUiFont, TRUE);
    SendMessageW(next, WM_SETFONT, (WPARAM)m_hUiFont, TRUE);
    SendMessageW(close, WM_SETFONT, (WPARAM)m_hUiFont, TRUE);
}

bool MainWindow::Create(int show) {
    m_hRichEdit = LoadLibraryExW(L"Msftedit.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!m_hRichEdit) return false;
    HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc = { sizeof(wc) };
    wc.hInstance = instance; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = (HICON)LoadImageW(instance,MAKEINTRESOURCEW(1),IMAGE_ICON,GetSystemMetrics(SM_CXICON),GetSystemMetrics(SM_CYICON),LR_SHARED); wc.hIconSm=(HICON)LoadImageW(instance,MAKEINTRESOURCEW(1),IMAGE_ICON,GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED); wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpfnWndProc = MainWndProc; wc.lpszClassName = MAIN_CLASS; RegisterClassExW(&wc);
    wc.lpfnWndProc = CanvasWndProc; wc.lpszClassName = CANVAS_CLASS; wc.hbrBackground = nullptr; RegisterClassExW(&wc);
    wc.lpfnWndProc = FindBarWndProc; wc.lpszClassName = FIND_CLASS; wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); RegisterClassExW(&wc);
    m_hwndMain = CreateWindowExW(0, MAIN_CLASS, L"Tiny Markdown Reader", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, 1120, 800, nullptr, nullptr, instance, this);
    if (!m_hwndMain) return false;
    m_loading = true;
    Document().text = Tr(L"# Tiny Markdown Reader\r\n\r\n打开或拖入 Markdown 文件开始阅读。\r\n\r\nCtrl+O 打开文件，Ctrl+N 新建文档。\r\n",L"# Tiny Markdown Reader\r\n\r\nOpen or drop a Markdown file to start reading.\r\n\r\nCtrl+O opens a file. Ctrl+N creates a document.\r\n");
    SetEditorText(m_hwndEditor, Document().text.c_str());
    SendMessageW(m_hwndEditor, EM_EMPTYUNDOBUFFER, 0, 0);
    m_loading = false;
    RefreshPreview(); SetViewMode(ViewMode::Read); UpdateStatusBarText();
    m_tabs[m_activeTab]->welcome=true;
    DragAcceptFiles(m_hwndMain, TRUE);
    ShowWindow(m_hwndMain, show);
    if (show != SW_HIDE) UpdateWindow(m_hwndMain);
    return true;
}

void MainWindow::UpdateLayoutPositions() {
    if (!m_hwndEditor || !m_hwndCanvas) return;
    RECT rc; GetClientRect(m_hwndMain, &rc);
    int w = rc.right, h = rc.bottom;
    int dpi=m_dpi;auto px=[&](int n){return MulDiv(n,dpi,96);};
    bool compact=w<px(g_english?850:720);
    if(compact!=m_compactToolbar){m_compactToolbar=compact;UINT ids[]={ID_VIEW_READ,ID_VIEW_SPLIT,ID_VIEW_EDIT,ID_VIEW_OUTLINE,ID_EDIT_FIND};
        for(UINT id:ids){TBBUTTONINFOW info={sizeof(info),TBIF_STYLE};info.fsStyle=BTNS_AUTOSIZE|(compact?0:BTNS_SHOWTEXT)|(id==ID_VIEW_OUTLINE?BTNS_CHECK:id==ID_EDIT_FIND?0:BTNS_CHECKGROUP);SendMessageW(m_hwndToolbar,TB_SETBUTTONINFOW,id,(LPARAM)&info);}}
    SendMessageW(m_hwndToolbar,TB_AUTOSIZE,0,0);MoveWindow(m_hwndToolbar,0,0,w,px(36),TRUE);
    bool editing=m_mode!=ViewMode::Read;int top=px(36);
    ShowWindow(m_hwndFormatbar,editing?SW_SHOWNA:SW_HIDE);ShowWindow(m_hwndEditorStyle,editing?SW_SHOWNA:SW_HIDE);ShowWindow(m_hwndParagraphStyle,editing?SW_SHOWNA:SW_HIDE);
    if(editing){SendMessageW(m_hwndFormatbar,TB_AUTOSIZE,0,0);MoveWindow(m_hwndFormatbar,0,top,w,px(36),TRUE);MoveWindow(m_hwndEditorStyle,px(8),top+px(3),px(g_english?126:92),px(180),TRUE);MoveWindow(m_hwndParagraphStyle,px(g_english?142:108),top+px(3),px(g_english?104:84),px(210),TRUE);top+=px(36);}
    int tabHeight=MulDiv(29,dpi,96);
    MoveWindow(m_hwndTabs,0,top,w,tabHeight,TRUE);top+=tabHeight;
    int bottom = 0;
    ShowWindow(m_hwndStatus, m_showStatusBar ? SW_SHOWNA : SW_HIDE);
    if (m_showStatusBar) {
        SendMessageW(m_hwndStatus, WM_SIZE, 0, 0);
        RECT status; GetWindowRect(m_hwndStatus, &status); bottom = status.bottom - status.top;
    }
    ShowWindow(m_hwndFindBar, m_showFindBar ? SW_SHOWNA : SW_HIDE);
    if (m_showFindBar) { MoveWindow(m_hwndFindBar, 0, top, w, 36, TRUE); top += 36; }
    int height = h - top - bottom; if (height < 0) height = 0;
    int outline = m_showOutline ? MulDiv(w >= MulDiv(760,dpi,96) ? 205 : 145,dpi,96) : 0;
    if (outline > w / 3) outline = w / 3;
    ShowWindow(m_hwndOutline, m_showOutline ? SW_SHOWNA : SW_HIDE);
    ShowWindow(m_hwndOutlineTitle,m_showOutline?SW_SHOWNA:SW_HIDE);
    int headingHeight=MulDiv(24,dpi,96);if(headingHeight>height)headingHeight=height;
    MoveWindow(m_hwndOutlineTitle,0,top,outline,headingHeight,TRUE);
    MoveWindow(m_hwndOutline, 0, top+headingHeight, outline, height-headingHeight, TRUE);
    int available = w - outline;
    ShowWindow(m_hwndEditor, m_mode == ViewMode::Read ? SW_HIDE : SW_SHOWNA);
    ShowWindow(m_hwndCanvas, m_mode == ViewMode::Edit ? SW_HIDE : SW_SHOWNA);
    if (m_mode == ViewMode::Split) {
        int left = (int)(available * m_splitRatio);
        if (left < 80) left = 80;
        if (left > available - 85) left = available - 85;
        if (left < 0) left = 0;
        m_splitterX = outline + left;
        MoveWindow(m_hwndEditor, outline, top, left, height, TRUE);
        MoveWindow(m_hwndCanvas, m_splitterX + m_splitterWidth, top, available - left - m_splitterWidth, height, TRUE);
    } else {
        MoveWindow(m_hwndEditor, outline, top, available, height, TRUE);
        MoveWindow(m_hwndCanvas, outline, top, available, height, TRUE);
    }
    RECT canvas; GetClientRect(m_hwndCanvas, &canvas);
    m_renderer.Resize(canvas.right, canvas.bottom);
    if(!m_previewDirty&&m_layoutWidth!=canvas.right){m_renderer.UpdateLayout(m_blocks,(float)canvas.right,Document().filePath.c_str());m_layoutWidth=canvas.right;}
    UpdateScroll(m_hwndCanvas, m_renderer);
}

void MainWindow::UpdateStatusBarText() {
    if(m_activeTab>=m_tabs.size())return;
    UpdateTabTitle();
    WString title=DocumentTitle();title.append(L" — Tiny Markdown Reader");
    SetWindowTextW(m_hwndMain, title.c_str());
    WString status(Document().isDirty ? Tr(L"未保存",L"Unsaved") : Tr(L"已保存",L"Saved")); status.append(L"   |   ");
    status.append(GetEncodingName(Document().encoding, Document().hasBOM)); status.append(L"   |   ");
    status.append(Document().newline == NewlineType::CRLF ? L"CRLF" : L"LF");
    status.append(L"   |   "); status.append(m_mode == ViewMode::Read ? Tr(L"阅读",L"Read") : m_mode == ViewMode::Split ? Tr(L"双栏",L"Split") : Tr(L"编辑",L"Edit"));
    if(m_mode!=ViewMode::Read)status.append(m_tabs[m_activeTab]->visual?Tr(L" · 可视化",L" · Visual"):Tr(L" · 源码",L" · Source"));
    SendMessageW(m_hwndStatus, SB_SETTEXTW, 0, (LPARAM)status.c_str());
    UpdateToolbarState();
}

void MainWindow::UpdateOutlineTree() {
    SendMessageW(m_hwndOutline, WM_SETREDRAW, FALSE, 0);
    TreeView_DeleteAllItems(m_hwndOutline);
    HTREEITEM levels[6] = {};
    for (size_t i = 0; i < m_blocks.size(); ++i) {
        const auto& b = m_blocks[i]; if (b.type != BlockType::Heading) continue;
        WString text; for (const auto& in : b.inlines) text.append(in.text);
        int level = b.level - 1; if (level < 0) level = 0; if (level > 5) level = 5;
        HTREEITEM parent = TVI_ROOT;
        for (int n = level - 1; n >= 0; --n) if (levels[n]) { parent = levels[n]; break; }
        TVINSERTSTRUCTW entry = {}; entry.hParent = parent; entry.hInsertAfter = TVI_LAST;
        entry.item.mask = TVIF_TEXT | TVIF_PARAM; entry.item.pszText = const_cast<wchar_t*>(text.c_str()); entry.item.lParam = (LPARAM)i;
        levels[level] = (HTREEITEM)SendMessageW(m_hwndOutline, TVM_INSERTITEMW, 0, (LPARAM)&entry);
        for (int n = level + 1; n < 6; ++n) levels[n] = nullptr;
        if (parent != TVI_ROOT) TreeView_Expand(m_hwndOutline, parent, TVE_EXPAND);
    }
    SendMessageW(m_hwndOutline, WM_SETREDRAW, TRUE, 0); InvalidateRect(m_hwndOutline, nullptr, TRUE);
}

void MainWindow::SetViewMode(ViewMode mode) {
    if (mode == ViewMode::Edit && GetCapture() == m_hwndCanvas) ReleaseCapture();
    m_mode = mode;
    CheckMenuRadioItem(GetMenu(m_hwndMain), ID_VIEW_READ, ID_VIEW_EDIT,
        mode == ViewMode::Read ? ID_VIEW_READ : mode == ViewMode::Split ? ID_VIEW_SPLIT : ID_VIEW_EDIT, MF_BYCOMMAND);
    CheckMenuItem(GetMenu(m_hwndMain), ID_VIEW_OUTLINE, MF_BYCOMMAND | (m_showOutline ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuRadioItem(GetMenu(m_hwndMain),ID_VIEW_VISUAL,ID_VIEW_SOURCE,m_tabs[m_activeTab]->visual?ID_VIEW_VISUAL:ID_VIEW_SOURCE,MF_BYCOMMAND);
    UpdateLayoutPositions();
    if(mode!=ViewMode::Edit || m_tabs[m_activeTab]->visual)RefreshPreview();
    if(mode!=ViewMode::Read && m_stylePending && !m_previewDirty)ApplyEditorStyle();
    UpdateStatusBarText();
    SetFocus(mode == ViewMode::Read ? m_hwndCanvas : m_hwndEditor);
}

bool MainWindow::ApplyEditorStyle(){
    bool loading=m_loading;m_loading=true;bool okay=StyleMarkdownEditor(m_hwndEditor,m_tabs[m_activeTab]->visual,&Document().text,&m_blocks);
    m_loading=loading;if(okay)m_stylePending=false;return okay;
}
void MainWindow::SetEditorVisual(bool visual){
    if(m_previewDirty)RefreshPreview();
    if(m_previewDirty)return;
    bool previous=m_tabs[m_activeTab]->visual;m_tabs[m_activeTab]->visual=visual;
    if(!ApplyEditorStyle()){m_tabs[m_activeTab]->visual=previous;ErrorBox(m_hwndMain,Tr(L"无法设置可视化编辑样式。",L"Cannot apply visual editing styles."));return;}
    SetViewMode(m_mode==ViewMode::Read?ViewMode::Edit:m_mode);
}

void MainWindow::ToggleOutline() { m_showOutline = !m_showOutline; SetViewMode(m_mode); }
WString MainWindow::DocumentTitle(){
    WString title(Document().isDirty?L"* ":L"");
    const wchar_t* name=FileName(Document().filePath.c_str());
    title.append(*name?name:Tr(L"新文档",L"Untitled"));
    return title;
}

void MainWindow::UpdateTabTitle() {
    WString title=DocumentTitle();title.append(L"   ×");
    TCITEMW item={};item.mask=TCIF_TEXT;item.pszText=const_cast<wchar_t*>(title.c_str());
    SendMessageW(m_hwndTabs,TCM_SETITEMW,m_activeTab,(LPARAM)&item);
}

void MainWindow::SwitchTab(size_t index) {
    if(index>=m_tabs.size()||index==m_activeTab)return;
    KillTimer(m_hwndMain,TIMER_PREVIEW);
    LeaveTab();
    m_activeTab=index;m_hwndEditor=m_tabs[index]->editor;m_lastSearchText=m_tabs[index]->search;
    TabCtrl_SetCurSel(m_hwndTabs,(int)index);
    m_previewDirty=true;SetViewMode(m_tabs[index]->mode);if(m_previewDirty)RefreshPreview();
    m_renderer.SetScrollY(m_tabs[index]->scrollY);UpdateScroll(m_hwndCanvas,m_renderer);
}

bool MainWindow::CloseActiveTab() {
    if(!ConfirmDiscardChanges())return false;
    KillTimer(m_hwndMain,TIMER_PREVIEW);
    size_t closed=m_activeTab;DestroyWindow(m_hwndEditor);delete m_tabs[closed];
    for(size_t i=closed+1;i<m_tabs.size();++i)m_tabs[i-1]=m_tabs[i];
    m_tabs.resize(m_tabs.size()-1);TabCtrl_DeleteItem(m_hwndTabs,(int)closed);
    m_activeTab=(size_t)-1;m_hwndEditor=nullptr;
    if(m_tabs.empty()){if(!CreateEditor()){DestroyWindow(m_hwndMain);return false;}RefreshPreview();SetViewMode(ViewMode::Read);}
    else SwitchTab(closed<m_tabs.size()?closed:m_tabs.size()-1);
    return true;
}

bool MainWindow::ConfirmAllChanges() {
    size_t original=m_activeTab;
    for(size_t i=0;i<m_tabs.size();++i)if(m_tabs[i]->document.isDirty){SwitchTab(i);if(!ConfirmDiscardChanges())return false;}
    SwitchTab(original);return true;
}

LRESULT CALLBACK MainWindow::TabSubclassProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data) {
    auto self=(MainWindow*)data;
    if(msg==WM_LBUTTONDOWN||msg==WM_MBUTTONDOWN){
        TCHITTESTINFO hit={};hit.pt={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        int index=TabCtrl_HitTest(hwnd,&hit);
        if(index>=0){RECT rect;TabCtrl_GetItemRect(hwnd,index,&rect);
            HDC dc=GetDC(hwnd);int closeWidth=MulDiv(24,GetDeviceCaps(dc,LOGPIXELSX),96);ReleaseDC(hwnd,dc);
            if(msg==WM_MBUTTONDOWN || hit.pt.x>=rect.right-closeWidth){self->SwitchTab((size_t)index);self->CloseActiveTab();return 0;}
        }
    }
    return DefSubclassProc(hwnd,msg,wp,lp);
}

void MainWindow::ToggleFindBar() {
    m_showFindBar = !m_showFindBar; UpdateLayoutPositions();
    if (m_showFindBar) SetFocus(m_hwndFindEdit);
    else SetFocus(m_mode == ViewMode::Read ? m_hwndCanvas : m_hwndEditor);
}

void MainWindow::RefreshPreview() {
    KillTimer(m_hwndMain, TIMER_PREVIEW);
    if (!m_hwndEditor||!m_previewDirty) return;
    if (GetCapture() == m_hwndCanvas) ReleaseCapture();
    m_renderer.SetSelection(0, 0);
    if(!ReadEditorText(m_hwndEditor,Document().text,GT_RAWTEXT)){ErrorBox(m_hwndMain,SnapshotError());return;}
    m_blocks = MarkdownParser::Parse(Document().text.c_str(), Document().text.length());
    RECT rc; GetClientRect(m_hwndCanvas, &rc);
    m_renderer.UpdateLayout(m_blocks, (float)rc.right,Document().filePath.c_str());
    m_layoutWidth=rc.right;m_previewDirty=false;
    UpdateOutlineTree(); UpdateScroll(m_hwndCanvas, m_renderer);
    m_stylePending=m_tabs[m_activeTab]->visual;
    if(m_stylePending && m_mode!=ViewMode::Read)ApplyEditorStyle();
}

void MainWindow::OnEditorChange() {
    if (m_loading) return;
    m_previewDirty=true;Document().isDirty = true; UpdateStatusBarText();
    m_tabs[m_activeTab]->welcome=false;
    if (m_mode != ViewMode::Edit || m_tabs[m_activeTab]->visual) SetTimer(m_hwndMain, TIMER_PREVIEW, 220, nullptr);
}

bool MainWindow::ConfirmDiscardChanges() {
    if (!Document().isDirty) return true;
    int result = MessageBoxW(m_hwndMain, Tr(L"当前文档有未保存的修改。是否保存？",L"This document has unsaved changes. Save them?"), Tr(L"保存修改",L"Save Changes"), MB_YESNOCANCEL | MB_ICONQUESTION);
    if (result == IDCANCEL) return false;
    return result != IDYES || SaveDocument();
}

void MainWindow::NewDocument() {
    if(!CreateEditor()){ErrorBox(m_hwndMain,SnapshotError());return;}
    m_loading = true;
    SendMessageW(m_hwndEditor, EM_EMPTYUNDOBUFFER, 0, 0); m_loading = false;
    m_renderer.SetScrollY(0);SetViewMode(ViewMode::Split);
}

void MainWindow::OpenDocumentDialog() {
    WString path; path.reserve(32768);
    OPENFILENAMEW dlg = { sizeof(dlg) }; dlg.hwndOwner = m_hwndMain;
    dlg.lpstrFilter = Tr(L"Markdown / 文本\0*.md;*.markdown;*.mdown;*.txt\0所有文件\0*.*\0",L"Markdown / Text\0*.md;*.markdown;*.mdown;*.txt\0All Files\0*.*\0");
    dlg.lpstrFile = path.data(); dlg.nMaxFile = 32768; dlg.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_ALLOWMULTISELECT;
    if (GetOpenFileNameW(&dlg)) {
        const wchar_t* next=path.data()+wcslen(path.data())+1;
        if(!*next)OpenFileDirect(path.data());
        else for(;*next;next+=wcslen(next)+1){WString file(path.data());file.append(L"\\");file.append(next);OpenFileDirect(file.c_str());}
    }
}

bool MainWindow::LoadDocument(const wchar_t* path, bool newTab) {
    DocumentData next; WString error;
    if (!ReadAndDecodeFile(path, next, error)) { ErrorBox(m_hwndMain, error.c_str()); return false; }
    if(newTab){
        if(!CreateEditor(next.text.c_str())){ErrorBox(m_hwndMain,SnapshotError());return false;}
    }else{
        // Stage reloads off-screen so a stream failure preserves the old text and undo history.
        auto tab=m_tabs[m_activeTab];HWND staged=MakeEditor(tab);
        if(!staged||!SetEditorText(staged,next.text.c_str())){
            if(staged)DestroyWindow(staged);
            ErrorBox(m_hwndMain,SnapshotError());return false;
        }
        HWND old=m_hwndEditor;tab->editor=m_hwndEditor=staged;DestroyWindow(old);
    }
    m_loading = true;
    Document() = static_cast<DocumentData&&>(next);m_previewDirty=true;
    m_tabs[m_activeTab]->welcome=false;
    SendMessageW(m_hwndEditor, EM_EMPTYUNDOBUFFER, 0, 0); m_loading = false;
    m_renderer.SetScrollY(0);UpdateLayoutPositions();RefreshPreview();UpdateStatusBarText(); return true;
}

bool MainWindow::OpenFileDirect(const wchar_t* path) {
    WString absolute=AbsolutePath(path);
    if(absolute.empty())return false;
    for(size_t i=0;i<m_tabs.size();++i)if(SamePath(absolute.c_str(),m_tabs[i]->document.filePath.c_str())){SwitchTab(i);return true;}
    bool reuse=m_tabs[m_activeTab]->welcome && !Document().isDirty;
    bool loaded=LoadDocument(absolute.c_str(),!reuse);
    if(loaded)SetViewMode(ViewMode::Read);
    return loaded;
}

bool MainWindow::SaveDocument(bool saveAs) {
    WString path(Document().filePath);
    if (saveAs || path.empty()) {
        WString chosen; chosen.reserve(32768);
        if (!path.empty() && path.length() < 32768) { memcpy(chosen.data(), path.c_str(), (path.length() + 1) * sizeof(wchar_t)); }
        OPENFILENAMEW dlg = { sizeof(dlg) }; dlg.hwndOwner = m_hwndMain;
        dlg.lpstrFilter = Tr(L"Markdown\0*.md\0所有文件\0*.*\0",L"Markdown\0*.md\0All Files\0*.*\0");
        dlg.lpstrFile = chosen.data(); dlg.nMaxFile = 32768; dlg.lpstrDefExt = L"md";
        dlg.Flags = OFN_PATHMUSTEXIST | OFN_EXPLORER | OFN_NOCHANGEDIR;
        if (!GetSaveFileNameW(&dlg)) return false;
        path = WString(chosen.data());
    }
    bool samePath=SamePath(path.c_str(),Document().filePath.c_str());
    for(size_t i=0;i<m_tabs.size();++i)if(i!=m_activeTab && SamePath(path.c_str(),m_tabs[i]->document.filePath.c_str())){
        ErrorBox(m_hwndMain,Tr(L"目标文件已在另一个标签中打开。",L"That file is open in another tab."));return false;
    }
    DocumentData pending;
    if(!ReadEditorText(m_hwndEditor,pending.text)){ErrorBox(m_hwndMain,SnapshotError());return false;}
    pending.encoding=Document().encoding;pending.hasBOM=Document().hasBOM;pending.newline=Document().newline;
    pending.filePath=path;
    if(!ReadStamp(path.c_str(),pending.stamp)){
        ErrorBox(m_hwndMain,Tr(L"无法核实目标文件状态。",L"Cannot verify the destination."));return false;
    }
    const wchar_t* question=nullptr;
    if(samePath && !pending.stamp.matches(Document().stamp))
        question=Tr(L"文件已被修改、替换或删除。是否仍保存当前内容？",L"The file changed or was deleted. Save the current contents anyway?");
    else if(!samePath && pending.stamp.exists)
        question=Tr(L"目标文件已存在，是否替换？",L"Replace the existing file?");
    if(question && MessageBoxW(m_hwndMain,question,path.c_str(),MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)!=IDYES)return false;
    WString error;
    if(!TransactionalSaveFile(path.c_str(),pending,nullptr,error)){ErrorBox(m_hwndMain,error.c_str());return false;}
    // Keep the preview's RichEdit offsets. The CRLF save buffer has different coordinates.
    Document().filePath=static_cast<WString&&>(pending.filePath);
    Document().stamp=pending.stamp;Document().isDirty=false;
    if(!samePath||saveAs){m_previewDirty=true;RefreshPreview();}
    m_tabs[m_activeTab]->welcome=false;
    SendMessageW(m_hwndEditor, EM_SETMODIFY, FALSE, 0); UpdateStatusBarText(); return true;
}

void MainWindow::ReloadDocument() {
    if (Document().filePath.empty() || !ConfirmDiscardChanges()) return;
    WString path(Document().filePath); LoadDocument(path.c_str());
}

void MainWindow::InsertSnippet(const wchar_t* snippet, int cursorOffset) {
    if (m_mode == ViewMode::Read) SetViewMode(ViewMode::Split);
    CHARRANGE range; SendMessageW(m_hwndEditor, EM_EXGETSEL, 0, (LPARAM)&range);
    SendMessageW(m_hwndEditor, EM_REPLACESEL, TRUE, (LPARAM)snippet);
    if (cursorOffset >= 0) { range.cpMin += cursorOffset; range.cpMax = range.cpMin; SendMessageW(m_hwndEditor, EM_EXSETSEL, 0, (LPARAM)&range); }
    SetFocus(m_hwndEditor);
}

void MainWindow::DoFindNext(bool reverse) {
    if (!m_showFindBar) { ToggleFindBar(); return; }
    int len = GetWindowTextLengthW(m_hwndFindEdit);
    if (!len) { SetFocus(m_hwndFindEdit); return; }
    WString term; term.reserve(len); GetWindowTextW(m_hwndFindEdit, term.data(), len + 1); term.setLength(len);
    bool changed = !term.equals(m_lastSearchText); m_lastSearchText = term;
    CHARRANGE current; SendMessageW(m_hwndEditor, EM_EXGETSEL, 0, (LPARAM)&current);
    FINDTEXTEXW find = {}; find.lpstrText = const_cast<wchar_t*>(term.c_str());
    find.chrg.cpMin = reverse ? (changed ? -1 : current.cpMin) : (changed ? 0 : current.cpMax);
    find.chrg.cpMax = reverse ? 0 : -1;
    DWORD flags = reverse ? 0 : FR_DOWN;
    LRESULT pos = SendMessageW(m_hwndEditor, EM_FINDTEXTEXW, flags, (LPARAM)&find);
    if (pos == -1) { find.chrg.cpMin = reverse ? -1 : 0; pos = SendMessageW(m_hwndEditor, EM_FINDTEXTEXW, flags, (LPARAM)&find); }
    if (pos == -1) { SendMessageW(m_hwndStatus, SB_SETTEXTW, 0, (LPARAM)Tr(L"没有找到匹配内容",L"No match found")); return; }
    SendMessageW(m_hwndEditor, EM_EXSETSEL, 0, (LPARAM)&find.chrgText); SendMessageW(m_hwndEditor, EM_SCROLLCARET, 0, 0);
    if (m_mode != ViewMode::Edit) {
        RefreshPreview();
        size_t sourceOffset=(size_t)find.chrgText.cpMin;
        m_renderer.SetScrollY(m_renderer.GetBlockY(m_renderer.FindBlockIndexAtOffset(sourceOffset)));
        UpdateScroll(m_hwndCanvas, m_renderer);
    }
}

void MainWindow::ShowStatistics() {
    LRESULT count=EditorLength(m_hwndEditor,true);if(count<0)return;
    wchar_t line[128];
    wsprintfW(line, Tr(L"字符数：%u\n",L"Characters: %u\n"), (UINT)count);
    WString info(line); info.append(Tr(L"编码：",L"Encoding: ")); info.append(GetEncodingName(Document().encoding, Document().hasBOM));
    MessageBoxW(m_hwndMain, info.c_str(), Tr(L"文档信息",L"Document Info"), MB_OK);
}
void MainWindow::ShowAboutDialog() {
    MessageBoxW(m_hwndMain,
        Tr(L"Tiny Markdown Reader 1.2.1\n\n"
        L"小巧、高效的 Markdown 阅读与编辑工具。\n\n"
        L"支持多标签、文档大纲、打印和 PDF 导出。\n\n"
        L"基于 Windows 原生组件，无需安装额外运行库。\n"
        L"Windows 10 / 11 · 64 位\n\n"
        L"项目主页：https://github.com/mings365/TinyApp",L"Tiny Markdown Reader 1.2.1\n\nA small, fast Markdown reader and editor.\n\nTabs, document outline, printing and PDF export.\n\nBuilt with native Windows components. No extra runtime required.\nWindows 10 / 11 · 64-bit\n\nHomepage: https://github.com/mings365/TinyApp"),
        Tr(L"关于 Tiny Markdown Reader",L"About Tiny Markdown Reader"), MB_OK);
}
void MainWindow::ShowHelpDialog() {
    MessageBoxW(m_hwndMain,
        Tr(L"Ctrl+O 打开，Ctrl+S 保存，Ctrl+Shift+S 另存为，F5 重新加载\n"
        L"Ctrl+1 阅读，Ctrl+2 双栏，Ctrl+3 编辑\n"
        L"Ctrl+F 查找，F3 下一项，Shift+F3 上一项\n"
        L"在阅读区拖动选择文字，Ctrl+A 全选，Ctrl+C 复制。方向键、PageUp/PageDown、Home/End 可滚动。\n\n"
        L"Ctrl+N 新建，Ctrl+Tab / Ctrl+Shift+Tab 切换标签，Ctrl+W 关闭。点击大纲标题可跳转。\n\n"
        L"Ctrl+4 可视化编辑，Ctrl+5 源码编辑。Ctrl+B 粗体，Ctrl+I 斜体，Ctrl+K 链接。\n\n"
        L"Ctrl+P 打印，Ctrl+Shift+P 导出 PDF（需启用 Microsoft Print to PDF）。\n\n"
        L"工具 → 设置 .md 默认程序：在系统设置中完成选择。",L"Ctrl+O Open, Ctrl+S Save, Ctrl+Shift+S Save As, F5 Reload\nCtrl+1 Read, Ctrl+2 Split, Ctrl+3 Edit\nCtrl+F Find, F3 Next, Shift+F3 Previous\nDrag to select text in the reading pane. Ctrl+A selects all, and Ctrl+C copies. Scroll with arrow keys, PageUp/PageDown and Home/End.\n\nCtrl+N New, Ctrl+Tab / Ctrl+Shift+Tab Switch Tabs, Ctrl+W Close. Click an outline heading to jump to it.\n\nCtrl+4 Visual Editing, Ctrl+5 Source Editing. Ctrl+B Bold, Ctrl+I Italic, Ctrl+K Link.\n\nCtrl+P Print, Ctrl+Shift+P Export PDF (requires Microsoft Print to PDF).\n\nTools > Set Default App for .md: finish the selection in Windows Settings."),
        Tr(L"使用帮助",L"Help Topics"), MB_OK);
}

LRESULT CALLBACK MainWindow::FindBarWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto self = (MainWindow*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (msg == WM_NCCREATE) { self = (MainWindow*)((CREATESTRUCTW*)lp)->lpCreateParams; SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)self); }
    if (self && msg == WM_COMMAND) {
        if (LOWORD(wp) == ID_FIND_NEXT_BTN) self->DoFindNext();
        else if (LOWORD(wp) == ID_FIND_CLOSE_BTN) self->ToggleFindBar();
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static bool ScrollPosition(const D2DRenderer& renderer,int action,float& y){
    switch(action){
        case SB_LINEUP:y-=32;break;
        case SB_LINEDOWN:y+=32;break;
        case SB_PAGEUP:y-=renderer.GetViewportHeight()*0.9f;break;
        case SB_PAGEDOWN:y+=renderer.GetViewportHeight()*0.9f;break;
        case SB_TOP:y=0;break;
        case SB_BOTTOM:y=renderer.GetTotalHeight();break;
        default:return false;
    }
    return true;
}

static constexpr UINT_PTR TIMER_READER_DRAG = 1;

LRESULT CALLBACK MainWindow::CanvasWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto self = (MainWindow*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (msg == WM_NCCREATE) { self = (MainWindow*)((CREATESTRUCTW*)lp)->lpCreateParams; SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)self); }
    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
    auto& render = self->m_renderer;
    switch (msg) {
    case WM_SETFOCUS: self->UpdateToolbarState();break;
    case WM_PAINT: { PAINTSTRUCT ps; BeginPaint(hwnd, &ps); render.Render(hwnd); EndPaint(hwnd, &ps);
        if(render.GetLastDrawResult()==D2DERR_RECREATE_TARGET){
            render.Initialize(hwnd);self->m_previewDirty=true;self->RefreshPreview();
        } return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_SETCURSOR:
        if (LOWORD(lp) != HTCLIENT) break;
        {
            POINT p={};GetCursorPos(&p);ScreenToClient(hwnd,&p);
            SetCursor(LoadCursorW(nullptr,render.HitTestLink(p.x,p.y)?IDC_HAND:IDC_IBEAM));
        }
        return TRUE;
    case WM_LBUTTONDOWN: {
        SetFocus(hwnd);
        self->m_linkDown={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        auto link=render.HitTestLink(self->m_linkDown.x,self->m_linkDown.y);
        self->m_pressedLink=link && !(wp&MK_SHIFT)?link->url.c_str():L"";
        size_t position = render.HitTestText(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        if (wp & MK_SHIFT) render.ExtendSelection(position);
        else render.SetSelection(position, position);
        SetCapture(hwnd);
        if (GetCapture() == hwnd) SetTimer(hwnd, TIMER_READER_DRAG, 30, nullptr);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_MOUSEMOVE:
    case WM_LBUTTONUP:
        if (GetCapture() != hwnd) break;
        render.ExtendSelection(render.HitTestText(GET_X_LPARAM(lp), GET_Y_LPARAM(lp)));
        InvalidateRect(hwnd, nullptr, FALSE);
        if(!self->m_pressedLink.empty()){
            int dx=GET_X_LPARAM(lp)-self->m_linkDown.x,dy=GET_Y_LPARAM(lp)-self->m_linkDown.y;
            int w=GetSystemMetrics(SM_CXDRAG),h=GetSystemMetrics(SM_CYDRAG);
            if(dx>=w||dx<=-w||dy>=h||dy<=-h)self->m_pressedLink.clear();
        }
        if(msg==WM_LBUTTONUP){
            auto link=render.HitTestLink(GET_X_LPARAM(lp),GET_Y_LPARAM(lp));
            bool click=link && !render.HasSelection() && self->m_pressedLink.equals(link->url);
            WString url=click?link->url.c_str():L"";
            bool linkIsLocal=click && link->target==InlineItem::Local;
            float dest=click?link->destination:-1;
            ReleaseCapture();
            if(dest>=0){render.SetScrollY(dest);UpdateScroll(hwnd,render);}
            else if(click && linkIsLocal){
                WString path;
                if(LocalDocumentLink(url.view(),&path,self->Document().filePath.c_str())){
                    DWORD attrs=path.empty()?INVALID_FILE_ATTRIBUTES:GetFileAttributesW(path.c_str());
                    if(attrs==INVALID_FILE_ATTRIBUTES || (attrs&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) ||
                       (INT_PTR)ShellExecuteW(hwnd,L"open",path.c_str(),nullptr,nullptr,SW_SHOWNORMAL)<=32)
                        ErrorBox(hwnd,Tr(L"无法打开本地文件，请检查文档位置、文件路径和默认应用。",L"Cannot open local file. Check the document location, file path and default app."));
                }
            }
            else if(IsWebLink(url.view()) && (INT_PTR)ShellExecuteW(hwnd,L"open",url.c_str(),nullptr,nullptr,SW_SHOWNORMAL)<=32)
                ErrorBox(hwnd,Tr(L"无法打开网页。",L"Could not open the web page."));
        }
        return 0;
    case WM_TIMER: {
        if (wp != TIMER_READER_DRAG || GetCapture() != hwnd) break;
        POINT mouse;
        RECT client;
        if (!GetCursorPos(&mouse) || !ScreenToClient(hwnd, &mouse) || !GetClientRect(hwnd, &client) || client.bottom <= 0) return 0;
        int outside = mouse.y < 0 ? mouse.y : mouse.y - (client.bottom-1);
        if (mouse.y >= 0 && outside <= 0) return 0;
        float speed = outside / render.GetDpiScale() / 3;
        if (speed < -64) speed = -64;
        if (speed > 64) speed = 64;
        render.SetScrollY(render.GetScrollY() + speed + (speed < 0 ? -4 : 4));
        render.ExtendSelection(render.HitTestText(mouse.x, mouse.y < 0 ? 0 : client.bottom-1));
        UpdateScroll(hwnd, render);
        return 0;
    }
    case WM_CANCELMODE:
        if (GetCapture() == hwnd) ReleaseCapture();
        break;
    case WM_CAPTURECHANGED:
        self->m_pressedLink.clear();
        KillTimer(hwnd, TIMER_READER_DRAG);
        return 0;
    case WM_COPY:
        if (render.HasSelection()) return CopyUnicodeText(hwnd, render.SelectedText());
        return 0;
    case WM_CONTEXTMENU: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        SetFocus(hwnd);
        if (x == -1 && y == -1) {
            RECT client;
            GetClientRect(hwnd, &client);
            POINT point = {client.right/2, client.bottom/2};
            ClientToScreen(hwnd, &point);
            x = point.x;
            y = point.y;
        }
        HMENU menu = CreatePopupMenu();
        if (!menu) return 0;
        AppendMenuW(menu, MF_STRING | (render.HasSelection() ? MF_ENABLED : MF_GRAYED), ID_EDIT_COPY, Tr(L"复制",L"Copy"));
        AppendMenuW(menu, MF_STRING, ID_EDIT_SELECTALL, Tr(L"全选",L"Select All"));
        UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, x, y, 0, hwnd, nullptr);
        DestroyMenu(menu);
        if (command) SendMessageW(self->m_hwndMain, WM_COMMAND, command, 0);
        return 0;
    }
    case WM_MOUSEWHEEL: render.SetScrollY(render.GetScrollY() - GET_WHEEL_DELTA_WPARAM(wp) * 0.6f); UpdateScroll(hwnd, render); return 0;
    case WM_VSCROLL: {
        SCROLLINFO si = { sizeof(si), SIF_ALL }; GetScrollInfo(hwnd, SB_VERT, &si);
        float y=render.GetScrollY();
        if(LOWORD(wp)==SB_THUMBTRACK || LOWORD(wp)==SB_THUMBPOSITION)y=(float)si.nTrackPos;
        else if(!ScrollPosition(render,LOWORD(wp),y))break;
        render.SetScrollY(y); UpdateScroll(hwnd, render); return 0;
    }
    case WM_KEYDOWN: {
        if (GetKeyState(VK_CONTROL) & 0x8000) {
            if (wp == 'C' || wp == VK_INSERT) return SendMessageW(hwnd, WM_COPY, 0, 0);
            if (wp == 'A') {
                render.SelectAll();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
        }
        if (wp == VK_ESCAPE && render.HasSelection()) {
            render.SetSelection(0, 0);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        float y=render.GetScrollY();
        int action=wp==VK_UP?SB_LINEUP:wp==VK_DOWN?SB_LINEDOWN:wp==VK_PRIOR?SB_PAGEUP:
            (wp==VK_NEXT||wp==VK_SPACE)?SB_PAGEDOWN:wp==VK_HOME?SB_TOP:wp==VK_END?SB_BOTTOM:-1;
        if(!ScrollPosition(render,action,y))return DefWindowProcW(hwnd,msg,wp,lp);
        render.SetScrollY(y); UpdateScroll(hwnd, render); return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK MainWindow::MainWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto self = (MainWindow*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (msg == WM_NCCREATE) { self = (MainWindow*)((CREATESTRUCTW*)lp)->lpCreateParams; self->m_hwndMain = hwnd; SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)self); }
    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
    switch (msg) {
    case WM_CREATE: {
        HDC dc = GetDC(hwnd); int dpi = GetDeviceCaps(dc, LOGPIXELSY); ReleaseDC(hwnd, dc);
        self->m_dpi=dpi;
        self->m_hEditorFont = CreateFontW(-MulDiv(11, dpi, 72), 0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY, FIXED_PITCH, L"Consolas");
        self->m_hUiFont = CreateFontW(-MulDiv(10, dpi, 72), 0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        self->CreateMainMenu(); self->CreateToolbar(); self->CreateStatusBar(); self->CreateOutline();
        self->m_hwndTabs=CreateWindowExW(0,WC_TABCONTROLW,L"",WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS|TCS_TOOLTIPS|TCS_FOCUSNEVER|TCS_OWNERDRAWFIXED,0,0,0,0,hwnd,nullptr,GetModuleHandleW(nullptr),nullptr);
        SendMessageW(self->m_hwndTabs,WM_SETFONT,(WPARAM)self->m_hUiFont,TRUE);
        SetWindowSubclass(self->m_hwndTabs,TabSubclassProc,1,(DWORD_PTR)self);
        if(!self->CreateEditor())return -1; self->CreateCanvas(); self->CreateFindBar();
        if (!self->m_hwndEditor || !self->m_hwndOutline || !self->m_renderer.Initialize(self->m_hwndCanvas)) return -1;
        self->UpdateLayoutPositions(); return 0;
    }
    case WM_INITMENU: self->UpdateToolbarState();return 0;
    case WM_SIZE: self->UpdateLayoutPositions(); return 0;
    case WM_DRAWITEM:{
        auto item=(DRAWITEMSTRUCT*)lp;if(item->CtlType!=ODT_TAB||item->hwndItem!=self->m_hwndTabs)break;
        bool active=(int)item->itemID==TabCtrl_GetCurSel(self->m_hwndTabs);
        FillRect(item->hDC,&item->rcItem,GetSysColorBrush(active?COLOR_HIGHLIGHT:COLOR_BTNFACE));
        wchar_t label[512]={};TCITEMW tab={};tab.mask=TCIF_TEXT;tab.pszText=label;tab.cchTextMax=512;
        SendMessageW(self->m_hwndTabs,TCM_GETITEMW,item->itemID,(LPARAM)&tab);
        int saved=SaveDC(item->hDC);SelectObject(item->hDC,self->m_hUiFont);SetBkMode(item->hDC,TRANSPARENT);
        SetTextColor(item->hDC,GetSysColor(active?COLOR_HIGHLIGHTTEXT:COLOR_BTNTEXT));
        RECT text=item->rcItem;int padding=MulDiv(8,self->m_dpi,96);text.left+=padding;text.right-=padding;
        DrawTextW(item->hDC,label,-1,&text,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
        if((item->itemState&ODS_FOCUS)&&!(item->itemState&ODS_NOFOCUSRECT))DrawFocusRect(item->hDC,&text);
        RestoreDC(item->hDC,saved);return TRUE;
    }
    case WM_GETMINMAXINFO:{auto info=(MINMAXINFO*)lp;info->ptMinTrackSize={MulDiv(600,self->m_dpi,96),MulDiv(400,self->m_dpi,96)};
        MONITORINFO monitor={sizeof(monitor)};if(GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&monitor)){int w=monitor.rcWork.right-monitor.rcWork.left,h=monitor.rcWork.bottom-monitor.rcWork.top;if(info->ptMinTrackSize.x>w)info->ptMinTrackSize.x=w;if(info->ptMinTrackSize.y>h)info->ptMinTrackSize.y=h;}return 0;}
    case WM_DPICHANGED: { auto r = (RECT*)lp; SetWindowPos(hwnd,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE); return 0; }
    case WM_TIMER: if (wp == TIMER_PREVIEW) self->RefreshPreview(); return 0;
    case WM_CLOSE: if (self->ConfirmAllChanges()) DestroyWindow(hwnd); return 0;
    case WM_DESTROY: KillTimer(hwnd, TIMER_PREVIEW); PostQuitMessage(0); return 0;
    case WM_NCDESTROY: self->m_hwndMain = nullptr; SetWindowLongPtrW(hwnd,GWLP_USERDATA,0); break;
    case WM_DROPFILES: {
        HDROP drop = (HDROP)wp;UINT files=DragQueryFileW(drop,0xffffffff,nullptr,0);
        for(UINT i=0;i<files;++i){UINT count = DragQueryFileW(drop,i,nullptr,0);
            WString path;path.reserve(count);DragQueryFileW(drop,i,path.data(),count+1);path.setLength(count);
            if(count)self->OpenFileDirect(path.c_str());}
        DragFinish(drop);return 0;
    }
    case WM_NOTIFY: {
        auto note = (NMHDR*)lp;
        if(note->code==TTN_GETDISPINFOW){auto tip=(NMTTDISPINFOW*)lp;auto text=ToolbarTip((UINT)tip->hdr.idFrom);if(text){tip->lpszText=const_cast<wchar_t*>(text);return 0;}}
        if(note->code==TBN_DROPDOWN){auto button=(NMTOOLBARW*)lp;if(button->iItem==ID_TOOLBAR_MORE){self->ShowToolbarMenu();return TBDDRET_NODEFAULT;}}
        if(note->hwndFrom==self->m_hwndEditor&&note->code==EN_SELCHANGE&&!self->m_loading){
            if(self->m_tabs[self->m_activeTab]->visual){self->m_loading=true;VisibleEditorInsertion(self->m_hwndEditor);self->m_loading=false;}self->UpdateToolbarState();return 0;
        }
        if(note->hwndFrom==self->m_hwndTabs && note->code==TCN_SELCHANGE){self->SwitchTab((size_t)TabCtrl_GetCurSel(self->m_hwndTabs));return 0;}
        if (note->hwndFrom == self->m_hwndOutline && note->code == TVN_SELCHANGEDW) {
            size_t index = (size_t)((NMTREEVIEWW*)lp)->itemNew.lParam;
            self->m_renderer.SetScrollY(self->m_renderer.GetBlockY(index)); UpdateScroll(self->m_hwndCanvas,self->m_renderer);
        }
        return 0;
    }
    case WM_LBUTTONDOWN:
        if (self->m_mode == ViewMode::Split && GET_X_LPARAM(lp) >= self->m_splitterX && GET_X_LPARAM(lp) < self->m_splitterX + self->m_splitterWidth) { self->m_isDraggingSplitter=true; SetCapture(hwnd); } return 0;
    case WM_MOUSEMOVE:
        if (self->m_isDraggingSplitter) {
            RECT rc,outlineRect; GetClientRect(hwnd,&rc);GetWindowRect(self->m_hwndOutline,&outlineRect);
            int outline = self->m_showOutline ? outlineRect.right-outlineRect.left : 0;
            if(rc.right<=outline)return 0;
            float ratio = (float)(GET_X_LPARAM(lp)-outline)/(float)(rc.right-outline);
            self->m_splitRatio = ratio < 0.15f ? 0.15f : ratio > 0.85f ? 0.85f : ratio; self->UpdateLayoutPositions();
        } return 0;
    case WM_LBUTTONUP: if (self->m_isDraggingSplitter) { self->m_isDraggingSplitter=false; ReleaseCapture(); } return 0;
    case WM_CAPTURECHANGED: self->m_isDraggingSplitter=false; return 0;
    case WM_COMMAND: {
        UINT id = LOWORD(wp);
        if((HWND)lp==self->m_hwndEditor && HIWORD(wp)==EN_SETFOCUS){self->UpdateToolbarState();return 0;}
        if ((HWND)lp == self->m_hwndEditor && HIWORD(wp) == EN_CHANGE) { self->OnEditorChange(); return 0; }
        if(id==ID_EDITOR_STYLE&&HIWORD(wp)==CBN_SELCHANGE){self->SetEditorVisual(SendMessageW(self->m_hwndEditorStyle,CB_GETCURSEL,0,0)==0);return 0;}
        if(id==ID_PARAGRAPH_STYLE&&HIWORD(wp)==CBN_SELCHANGE){int level=(int)SendMessageW(self->m_hwndParagraphStyle,CB_GETCURSEL,0,0);FormatMarkdownParagraph(self->m_hwndEditor,level);self->RefreshPreview();self->UpdateToolbarState();return 0;}
        HWND target=self->EditTarget();
        switch (id) {
            case ID_LANGUAGE_SYSTEM:case ID_LANGUAGE_CHINESE:case ID_LANGUAGE_ENGLISH:
                SetLanguage((Language)(id-ID_LANGUAGE_SYSTEM));self->ApplyLanguage();
                if(!SaveLanguage())MessageBoxW(hwnd,Tr(L"语言已切换，但无法保存设置。请检查 setting.ini 所在文件夹的写入权限。",L"Language changed, but settings could not be saved. Check write permission for the setting.ini folder."),L"Tiny Markdown Reader",MB_OK|MB_ICONWARNING);
                break;
            case ID_TOOLBAR_MORE:self->ShowToolbarMenu();break;
            case ID_FILE_NEW: self->NewDocument(); break; case ID_FILE_OPEN: self->OpenDocumentDialog(); break;
            case ID_FILE_SAVE: self->SaveDocument(); break; case ID_FILE_SAVEAS: self->SaveDocument(true); break;
            case ID_FILE_RELOAD: self->ReloadDocument(); break; case ID_FILE_EXIT: SendMessageW(hwnd,WM_CLOSE,0,0); break;
            case ID_FILE_CLOSE: self->CloseActiveTab(); break;
            case ID_FILE_PRINT:case ID_FILE_PDF:{
                WString snapshot,error;
                if(!ReadEditorText(self->m_hwndEditor,snapshot)){ErrorBox(hwnd,SnapshotError());break;}
                Vector<WString> paths;
                for(auto tab:self->m_tabs)paths.push_back(tab->document.filePath);
                SendMessageW(self->m_hwndStatus,SB_SETTEXTW,0,(LPARAM)(id==ID_FILE_PDF?Tr(L"正在导出 PDF…",L"Exporting PDF…"):Tr(L"正在打印…",L"Printing…")));
                HRESULT hr=PrintMarkdown(hwnd,snapshot,L"Tiny Markdown Reader",id==ID_FILE_PDF,error,paths[self->m_activeTab].c_str(),paths);
                self->UpdateStatusBarText();if(FAILED(hr))ErrorBox(hwnd,error.c_str());
                else if(hr==S_OK)SendMessageW(self->m_hwndStatus,SB_SETTEXTW,0,(LPARAM)(id==ID_FILE_PDF?Tr(L"PDF 已导出",L"PDF exported"):Tr(L"已提交打印任务",L"Print job submitted")));
                break;
            }
            case ID_VIEW_READ: self->SetViewMode(ViewMode::Read); break; case ID_VIEW_SPLIT: self->SetViewMode(ViewMode::Split); break;
            case ID_VIEW_EDIT: self->SetViewMode(ViewMode::Edit); break; case ID_VIEW_OUTLINE: self->ToggleOutline(); break;
            case ID_VIEW_VISUAL:self->SetEditorVisual(true);break;case ID_VIEW_SOURCE:self->SetEditorVisual(false);break;
            case ID_VIEW_STATUSBAR: self->m_showStatusBar=!self->m_showStatusBar; self->UpdateLayoutPositions();self->UpdateToolbarState(); break;
            case ID_EDIT_FIND: if (!self->m_showFindBar) self->ToggleFindBar(); else SetFocus(self->m_hwndFindEdit); break;
            case ID_EDIT_FINDNEXT: self->DoFindNext(); break;
            case ID_EDIT_UNDO:case ID_EDIT_REDO:case ID_EDIT_CUT:case ID_EDIT_PASTE:
                if(target!=self->m_hwndCanvas && (id!=ID_EDIT_REDO||target==self->m_hwndEditor)){
                    UINT action=id==ID_EDIT_UNDO?EM_UNDO:id==ID_EDIT_REDO?EM_REDO:id==ID_EDIT_CUT?WM_CUT:WM_PASTE;
                    SendMessageW(target,action,0,0);self->UpdateToolbarState();
                }
                break;
            case ID_EDIT_COPY: SendMessageW(target,WM_COPY,0,0);break;
            case ID_EDIT_SELECTALL:
                if(target==self->m_hwndCanvas){
                    self->m_renderer.SelectAll();InvalidateRect(target,nullptr,FALSE);
                }else SendMessageW(target,EM_SETSEL,0,-1);
                break;
            case ID_INSERT_H1:case ID_INSERT_H2:case ID_INSERT_BOLD:case ID_INSERT_ITALIC:
                if(self->m_mode==ViewMode::Read)self->SetViewMode(ViewMode::Edit);
                FormatMarkdownSelection(self->m_hwndEditor,id);self->RefreshPreview();break;
            case ID_INSERT_LINK:
                if(self->m_mode==ViewMode::Read)self->SetViewMode(ViewMode::Edit);
                if(InsertMarkdownLink(hwnd,self->m_hwndEditor))self->RefreshPreview();break;
            case ID_INSERT_CODE: self->InsertSnippet(Tr(L"\r\n```\r\n代码\r\n```\r\n",L"\r\n```\r\ncode\r\n```\r\n"),5); break;
            case ID_TOOLS_STATS: self->ShowStatistics(); break;
            case ID_TOOLS_DEFAULT_APP:
                if(OpenMarkdownDefaultSettings(hwnd))SendMessageW(self->m_hwndStatus,SB_SETTEXTW,0,(LPARAM)Tr(L"打开方式已登记；默认程序仍需在系统设置中确认。",L"File type registered; confirm the default app in Windows Settings."));
                break;
            case ID_HELP_TOPICS: self->ShowHelpDialog(); break; case ID_HELP_ABOUT: self->ShowAboutDialog(); break;
        }
        return 0;
    }
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}

void MainWindow::RunMessageLoop() {
    MSG msg;
    while (GetMessageW(&msg,nullptr,0,0)>0) {
        bool key = msg.message == WM_KEYDOWN;
        bool ctrl = (GetKeyState(VK_CONTROL)&0x8000)!=0, shift = (GetKeyState(VK_SHIFT)&0x8000)!=0;
        UINT command = 0;
        if (key && ctrl) switch(msg.wParam) {
            case 'N': command=ID_FILE_NEW; break; case 'O': command=shift?ID_VIEW_OUTLINE:ID_FILE_OPEN; break;
            case 'S': command=shift?ID_FILE_SAVEAS:ID_FILE_SAVE; break; case 'F': command=ID_EDIT_FIND; break;
            case '1': command=ID_VIEW_READ; break; case '2': command=ID_VIEW_SPLIT; break; case '3': command=ID_VIEW_EDIT; break;
            case '4':command=ID_VIEW_VISUAL;break;case '5':command=ID_VIEW_SOURCE;break;
            case 'B':command=ID_INSERT_BOLD;break;case 'I':command=ID_INSERT_ITALIC;break;case 'K':command=ID_INSERT_LINK;break;
            case 'W': command=ID_FILE_CLOSE;break;
            case 'P':command=shift?ID_FILE_PDF:ID_FILE_PRINT;break;
        }
        if(key && ctrl && msg.wParam==VK_TAB){size_t count=m_tabs.size();SwitchTab((m_activeTab+count+(shift?-1:1))%count);continue;}
        if (key && msg.wParam==VK_F1) command=ID_HELP_TOPICS;
        if (key && msg.wParam==VK_F5) command=ID_FILE_RELOAD;
        if (command) { SendMessageW(m_hwndMain,WM_COMMAND,command,0); continue; }
        if (key && (msg.wParam==VK_F3 || (msg.wParam==VK_RETURN && GetFocus()==m_hwndFindEdit))) { DoFindNext(shift); continue; }
        if (key && msg.wParam==VK_ESCAPE && m_showFindBar) { ToggleFindBar(); continue; }
        TranslateMessage(&msg); DispatchMessageW(&msg);
    }
}

#ifdef MDREADER_TESTS
bool MainWindow::SmokeTest(const wchar_t* imagePath) {
    SetLanguage(Language::Chinese);
    if (!Create(SW_HIDE)) return false;
    SetViewMode(ViewMode::Split);
    RECT toolbar,formatbar,tabs,editor,canvas,status;
    GetWindowRect(m_hwndToolbar,&toolbar); GetWindowRect(m_hwndEditor,&editor);
    GetWindowRect(m_hwndFormatbar,&formatbar);GetWindowRect(m_hwndTabs,&tabs);
    GetWindowRect(m_hwndCanvas,&canvas); GetWindowRect(m_hwndStatus,&status);
    bool okay = formatbar.top>=toolbar.bottom && tabs.top>=formatbar.bottom && editor.top>=tabs.bottom && canvas.left >= editor.right && canvas.bottom <= status.top;
    okay=okay && (GetWindowLongW(m_hwndFormatbar,GWL_STYLE)&WS_VISIBLE) && SendMessageW(m_hwndToolbar,TB_ISBUTTONCHECKED,ID_VIEW_SPLIT,0);
    WString original = EditorText(m_hwndEditor);
    okay = okay && EditorText(m_hwndEditor,GT_RAWTEXT).equals(Document().text) && !Document().isDirty && m_renderer.GetBlockCount()>0;
    SendMessageW(m_hwndEditor,EM_SETSEL,0,0);
    SendMessageW(m_hwndEditor,EM_REPLACESEL,TRUE,(LPARAM)L"测试");
    okay = okay && Document().isDirty;
    RefreshPreview(); okay = okay && Document().text.view().startsWith(L"测试");
    SetViewMode(ViewMode::Edit); okay = okay && m_mode==ViewMode::Edit;
    SetViewMode(ViewMode::Read); okay = okay && m_mode==ViewMode::Read;
    okay=okay && !(GetWindowLongW(m_hwndFormatbar,GWL_STYLE)&WS_VISIBLE) && !SendMessageW(m_hwndToolbar,TB_ISBUTTONENABLED,ID_EDIT_UNDO,0);
    SendMessageW(m_hwndMain, WM_COMMAND, ID_EDIT_SELECTALL, 0);
    okay=okay && m_mode==ViewMode::Read && m_renderer.HasSelection() && m_renderer.SelectedText().view().startsWith(L"测试");
    SendMessageW(m_hwndCanvas, WM_KEYDOWN, VK_ESCAPE, 0);
    okay=okay && !m_renderer.HasSelection();
    auto cached=m_renderer.GetBlock(0)->textLayout.get();if(cached)cached->AddRef();
    SetViewMode(ViewMode::Edit);SetViewMode(ViewMode::Read);
    okay=okay && m_renderer.GetBlock(0)->textLayout.get()==cached;if(cached)cached->Release();
    SetWindowPos(m_hwndMain,nullptr,0,0,MulDiv(640,m_dpi,96),MulDiv(600,m_dpi,96),SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    RECT lastButton={},barClient={};SendMessageW(m_hwndToolbar,TB_GETRECT,ID_TOOLBAR_MORE,(LPARAM)&lastButton);GetClientRect(m_hwndToolbar,&barClient);
    okay=okay && m_compactToolbar && lastButton.right<=barClient.right && lastButton.bottom<=barClient.bottom;
    m_renderer.Render(m_hwndCanvas);okay=okay && SUCCEEDED(m_renderer.GetLastDrawResult());
    HWND firstEditor=m_hwndEditor;CHARRANGE selection={1,3};SendMessageW(firstEditor,EM_EXSETSEL,0,(LPARAM)&selection);
    NewDocument();okay=okay && m_tabs.size()==2 && !Document().isDirty && m_hwndEditor!=firstEditor;
    SendMessageW(m_hwndEditor,EM_REPLACESEL,TRUE,(LPARAM)L"second document");SetViewMode(ViewMode::Split);
    SwitchTab(0);CHARRANGE restored={};SendMessageW(m_hwndEditor,EM_EXGETSEL,0,(LPARAM)&restored);
    okay=okay && m_hwndEditor==firstEditor && Document().isDirty && restored.cpMin==1 && restored.cpMax==3 && EditorText(m_hwndEditor).view().startsWith(L"测试");
    WString unchanged=EditorText(firstEditor),second=EditorText(m_tabs[1]->editor);
    float scroll=m_renderer.GetScrollY();LRESULT undo=SendMessageW(firstEditor,EM_CANUNDO,0,0);
    Language languages[]={Language::English,Language::Chinese}; for(Language language:languages){
        SetLanguage(language);ApplyLanguage();
        wchar_t label[128]={};SendMessageW(m_hwndToolbar,TB_GETBUTTONTEXTW,ID_VIEW_READ,(LPARAM)label);
        CHARRANGE range={};SendMessageW(firstEditor,EM_EXGETSEL,0,(LPARAM)&range);
        okay=okay&&wcscmp(label,Tr(L"阅读",L"Read"))==0&&m_activeTab==0&&m_hwndEditor==firstEditor&&m_mode==ViewMode::Read;
        okay=okay&&EditorText(firstEditor).equals(unchanged)&&EditorText(m_tabs[1]->editor).equals(second)&&Document().isDirty;
        okay=okay&&range.cpMin==1&&range.cpMax==3&&SendMessageW(firstEditor,EM_CANUNDO,0,0)==undo&&m_renderer.GetScrollY()==scroll;
        okay=okay&&(GetMenuState(GetMenu(m_hwndMain),ID_LANGUAGE_SYSTEM+(UINT)language,MF_BYCOMMAND)&MF_CHECKED);
        TCITEMW tab={};tab.mask=TCIF_TEXT;tab.pszText=label;tab.cchTextMax=128;SendMessageW(m_hwndTabs,TCM_GETITEMW,1,(LPARAM)&tab);
        okay=okay&&WStringView(label).substr(2).startsWith(Tr(L"新文档",L"Untitled"));
        RECT button={},client={};SendMessageW(m_hwndToolbar,TB_GETRECT,ID_TOOLBAR_MORE,(LPARAM)&button);GetClientRect(m_hwndToolbar,&client);
        okay=okay&&button.right<=client.right;
    }
    SetEditorVisual(true);okay=okay&&m_tabs[m_activeTab]->visual;
    SetEditorVisual(false);SendMessageW(m_hwndEditor,EM_UNDO,0,0);okay=okay && EditorText(m_hwndEditor).equals(original);
    SwitchTab(1);okay=okay && EditorText(m_hwndEditor).equals(L"second document") && Document().isDirty && m_mode==ViewMode::Split;
    Document().isDirty=false;okay=okay && CloseActiveTab() && m_tabs.size()==1 && m_hwndEditor==firstEditor;
    okay=okay && m_toolbarImages && ImageList_GetImageCount(m_toolbarImages)==13;
    HICON icon=ImageList_GetIcon(m_toolbarImages,0,ILD_TRANSPARENT);ICONINFO iconInfo={};
    bool iconAlpha=false;if(icon&&GetIconInfo(icon,&iconInfo)){
        BITMAP bitmap={};GetObjectW(iconInfo.hbmColor,sizeof(bitmap),&bitmap);BITMAPINFO format={};format.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);format.bmiHeader.biWidth=bitmap.bmWidth;format.bmiHeader.biHeight=bitmap.bmHeight;format.bmiHeader.biPlanes=1;format.bmiHeader.biBitCount=32;
        size_t count=(size_t)bitmap.bmWidth*bitmap.bmHeight;auto pixels=(uint32_t*)MemAlloc(count*4);HDC dc=CreateCompatibleDC(nullptr);
        if(GetDIBits(dc,iconInfo.hbmColor,0,bitmap.bmHeight,pixels,&format,DIB_RGB_COLORS)){size_t opaque=0;for(size_t i=0;i<count;++i)if(pixels[i]>>24)++opaque;iconAlpha=opaque>0&&opaque<count;}
        DeleteDC(dc);MemFree(pixels);DeleteObject(iconInfo.hbmColor);DeleteObject(iconInfo.hbmMask);
    }
    if(icon)DestroyIcon(icon);okay=okay&&iconAlpha;
    wchar_t menuLabel[128]={};
    okay=okay && GetMenuStringW(GetMenu(m_hwndMain),ID_FILE_PDF,menuLabel,128,MF_BYCOMMAND)>0;
    SetEditorVisual(true);
    SetEditorText(m_hwndEditor,L"# Heading\r\n\r\n[Jump](#heading)");m_previewDirty=true;
    SetViewMode(ViewMode::Read);
    RECT area;GetWindowRect(m_hwndCanvas,&area);
    POINT center={(area.left+area.right)/2,(area.top+area.bottom)/2};ScreenToClient(m_hwndMain,&center);
    okay=okay && !(GetWindowLongW(m_hwndEditor,GWL_STYLE)&WS_VISIBLE) &&
        ChildWindowFromPointEx(m_hwndMain,center,CWP_SKIPINVISIBLE)==m_hwndCanvas;
    SetViewMode(ViewMode::Split);
    okay=okay && !m_stylePending && EditorText(m_hwndEditor,GT_NOHIDDENTEXT|GT_USECRLF).equals(L"Heading\r\n\r\nJump");
    SetEditorVisual(false);
    SendMessageW(m_hwndEditor,EM_SETSEL,0,4);
    SetFocus(m_hwndCanvas);
    WString before=EditorText(m_hwndEditor);
    if(EditTarget()==m_hwndCanvas){
        SendMessageW(m_hwndMain,WM_COMMAND,ID_EDIT_CUT,0);
        SendMessageW(m_hwndMain,WM_COMMAND,ID_EDIT_UNDO,0);
        okay=okay && before.equals(EditorText(m_hwndEditor));
    }else okay=false;
    SendMessageW(m_hwndMain,WM_COMMAND,ID_VIEW_STATUSBAR,0);
    okay=okay && !(GetMenuState(GetMenu(m_hwndMain),ID_VIEW_STATUSBAR,MF_BYCOMMAND)&MF_CHECKED);
    SendMessageW(m_hwndMain,WM_COMMAND,ID_VIEW_STATUSBAR,0);
    SetFocus(m_hwndEditor);
    SetEditorText(m_hwndEditor,L"");SendMessageW(m_hwndMain,WM_COMMAND,ID_INSERT_CODE,0);
    CHARRANGE caret={};SendMessageW(m_hwndEditor,EM_EXGETSEL,0,(LPARAM)&caret);
    okay=okay && caret.cpMin==5 && caret.cpMax==5;
    SetViewMode(ViewMode::Read);
    if(imagePath){
        WString sample=L"![figure]\\(";sample.append(imagePath);sample.append(L")");
        SetEditorText(m_hwndEditor,sample.c_str());m_previewDirty=true;RefreshPreview();
        m_renderer.SetScrollY(0);m_renderer.Render(m_hwndCanvas);
        auto block=m_renderer.GetBlock(0);
        ComPtr<IDWriteInlineObject> image;
        DWRITE_INLINE_OBJECT_METRICS dimensions={};
        okay=okay && SUCCEEDED(m_renderer.GetLastDrawResult()) && block && block->textLayout &&
            SUCCEEDED(block->textLayout->GetInlineObject(0,image.put(),nullptr)) && image &&
            SUCCEEDED(image->GetMetrics(&dimensions)) && dimensions.height>0 &&
            dimensions.width>0 && dimensions.width<=block->bounds.right-block->bounds.left+0.01f;
        image.reset();
        UINT previousDecodes=m_renderer.ImageDecodes();
        m_renderer.UpdateLayout(m_blocks,400);
        okay=okay&&previousDecodes>0&&previousDecodes==m_renderer.ImageDecodes();
        m_renderer.SimulateDeviceLoss();
        okay=okay&&m_renderer.Initialize(m_hwndCanvas);
        m_renderer.UpdateLayout(m_blocks,400);m_renderer.Render(m_hwndCanvas);
        okay=okay&&m_renderer.ImageDecodes()==previousDecodes+1&&SUCCEEDED(m_renderer.GetLastDrawResult());
        WString relative=L"![](";relative.append(FileName(imagePath));relative.append(L')');
        auto images=MarkdownParser::Parse(relative.c_str(),relative.length());
        m_renderer.UpdateLayout(images,400);
        okay=okay && m_renderer.GetBlock(0) && !m_renderer.GetBlock(0)->text.empty();
        m_renderer.UpdateLayout(images,400,imagePath);
        block=m_renderer.GetBlock(0);
        okay=okay && block && block->textLayout && SUCCEEDED(block->textLayout->GetInlineObject(0,image.put(),nullptr)) && image;
    }
    // Exercise actual mouse delivery on a hidden canvas without launching a browser.
    WString markdown=L"[Jump](#target)\r\n\r\n";
    for(int i=0;i<80;++i)markdown.append(L"Line\r\n\r\n");
    markdown.append(L"# Target");
    SetEditorText(m_hwndEditor,markdown.c_str());m_previewDirty=true;RefreshPreview();m_renderer.SetScrollY(0);
    const auto& links=m_renderer.Links();
    if(links.size()!=1||links[0].boxes.empty())okay=false;
    else {
        auto r=links[0].boxes[0];float scale=m_renderer.GetDpiScale();
        int x=(int)((r.left+r.right)*scale/2),y=(int)((r.top+r.bottom)*scale/2);
        SendMessageW(m_hwndCanvas,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));
        SendMessageW(m_hwndCanvas,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(x+40,y));
        SendMessageW(m_hwndCanvas,WM_LBUTTONUP,0,MAKELPARAM(x+40,y));
        okay=okay && m_renderer.HasSelection() && m_renderer.GetScrollY()==0;
        SendMessageW(m_hwndCanvas,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));
        SendMessageW(m_hwndCanvas,WM_LBUTTONUP,0,MAKELPARAM(x,y));
        okay=okay && !m_renderer.HasSelection() && m_renderer.GetScrollY()>0;
    }
    Document().isDirty=false; Teardown(); return okay;
}
#endif

void MainWindow::Teardown() {
    if (m_hwndMain && IsWindow(m_hwndMain)) DestroyWindow(m_hwndMain);
    m_hwndMain=nullptr; m_renderer.Shutdown();
    for(auto tab:m_tabs)delete tab;m_tabs.clear();m_activeTab=(size_t)-1;
    if(m_toolbarImages){ImageList_Destroy(m_toolbarImages);m_toolbarImages=nullptr;}
    if (m_hEditorFont) { DeleteObject(m_hEditorFont); m_hEditorFont=nullptr; }
    if (m_hUiFont) { DeleteObject(m_hUiFont); m_hUiFont=nullptr; }
    if (m_hRichEdit) { FreeLibrary(m_hRichEdit); m_hRichEdit=nullptr; }
}
