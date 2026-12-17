#pragma once
#include "d2d_renderer.h"

struct PrintPage { float top; float bottom; };
Vector<PrintPage> PaginateDocument(const D2DRenderer& renderer, float pageHeight);
WString DefaultPdfPath(const wchar_t* sourcePath);
// Dialog cancellation is S_FALSE. Failures never replace an existing PDF.
HRESULT PrintMarkdown(HWND owner, const WString& source, const wchar_t* title, bool pdf, WString& error,const wchar_t* sourcePath,const Vector<WString>& openPaths);
HRESULT ExportMarkdownPdf(const WString& source, const wchar_t* outputPath, const wchar_t* title, WString& error,const wchar_t* sourcePath, HWND owner=nullptr,const Vector<WString>* openPaths=nullptr);
