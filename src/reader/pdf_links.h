#pragma once
#include "printing.h"

struct PdfLayout {
    Vector<RenderLink> links;
    Vector<PrintPage> pages;
    float height=0,margin=0;
};

// Only accepts a fresh Microsoft Print to PDF output, before the atomic replacement.
bool AppendPdfLinks(HANDLE file,const PdfLayout& pdf);
