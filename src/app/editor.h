#pragma once
#include "../core/types.h"
#include <richedit.h>
#include "../markdown/parser.h"

bool CopyUnicodeText(HWND owner, const WString& text);
constexpr LONG EditorLimit=64*1024*1024;
const wchar_t* SnapshotError();
bool FitsEditor(const wchar_t* text,size_t limit=EditorLimit,size_t* length=nullptr);
LRESULT EditorLength(HWND editor,bool crlf);
bool ReadEditorText(HWND editor,WString& result,DWORD flags=GT_USECRLF);
#ifdef MDREADER_TESTS
WString EditorText(HWND editor,DWORD flags=GT_USECRLF);
#endif
bool PasteFits(HWND editor,const wchar_t* text,size_t limit=EditorLimit);
bool SetEditorText(HWND editor,const wchar_t* text,size_t limit=EditorLimit);
bool StyleMarkdownEditor(HWND editor,bool visual,const WString* rawText=nullptr,const Vector<MarkdownBlock>* parsed=nullptr);
void VisibleEditorInsertion(HWND editor);
void FormatMarkdownSelection(HWND editor, int command);
void FormatMarkdownParagraph(HWND editor,int level);
struct EditorSelectionState {int heading=0;bool bold=false,italic=false;};
EditorSelectionState GetEditorSelectionState(HWND editor);
bool InsertMarkdownLink(HWND owner, HWND editor);
bool BuildMarkdownLink(const WString& title,const WString& address,WString& result);
LRESULT CALLBACK MarkdownEditorProc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
