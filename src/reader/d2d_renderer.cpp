#include "d2d_renderer.h"
#include "../core/language.h"
#include "../core/memory.h"
#include <d2d1helper.h>

static const IID IID_ID2D1Factory_local = { 0x06152247, 0x6f50, 0x465a, { 0x92, 0x45, 0x11, 0x8b, 0xfd, 0x3b, 0x60, 0x07 } };
static const IID IID_IDWriteFactory_local = { 0xb859ee5a, 0xd838, 0x4b5b, { 0xa2, 0xe8, 0x1a, 0xdc, 0x7d, 0x93, 0xdb, 0x48 } };

template<class T> static void safeRelease(T** ptr){
    if(*ptr){(*ptr)->Release();*ptr=nullptr;}
}

D2DRenderer::~D2DRenderer() {
    Shutdown();
}

bool D2DRenderer::CreateDeviceIndependentResources() {
    if (!m_d2dFactory) {
        HRESULT hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, IID_ID2D1Factory_local, NULL, (void**)&m_d2dFactory);
        if (FAILED(hr)) return false;
        float dpiX = 96.0f, dpiY = 96.0f;
        m_d2dFactory->GetDesktopDpi(&dpiX, &dpiY);
        m_dpiScale = dpiX / 96.0f;
    }

    if (!m_dwriteFactory) {
        HRESULT hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, IID_IDWriteFactory_local, (IUnknown**)&m_dwriteFactory);
        if (FAILED(hr)) return false;
    }

    // Create Text Formats
    if (!m_tfBody) {
        m_dwriteFactory->CreateTextFormat(L"Microsoft YaHei UI", NULL, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 15.5f, L"zh-cn", &m_tfBody);
    }
    if (!m_tfH1) {
        m_dwriteFactory->CreateTextFormat(L"Microsoft YaHei UI", NULL, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 26.0f, L"zh-cn", &m_tfH1);
    }
    if (!m_tfH2) {
        m_dwriteFactory->CreateTextFormat(L"Microsoft YaHei UI", NULL, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 21.0f, L"zh-cn", &m_tfH2);
    }
    if (!m_tfH3) {
        m_dwriteFactory->CreateTextFormat(L"Microsoft YaHei UI", NULL, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 18.0f, L"zh-cn", &m_tfH3);
    }
    if (!m_tfH4) {
        m_dwriteFactory->CreateTextFormat(L"Microsoft YaHei UI", NULL, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 16.0f, L"zh-cn", &m_tfH4);
    }
    if (!m_tfH5) {
        m_dwriteFactory->CreateTextFormat(L"Microsoft YaHei UI", NULL, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 15.0f, L"zh-cn", &m_tfH5);
    }
    if (!m_tfH6) {
        m_dwriteFactory->CreateTextFormat(L"Microsoft YaHei UI", NULL, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 14.0f, L"zh-cn", &m_tfH6);
    }
    if (!m_tfCode) {
        m_dwriteFactory->CreateTextFormat(L"Consolas", NULL, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 14.0f, L"en-us", &m_tfCode);
    }
    return true;
}

bool D2DRenderer::CreateDeviceResources(HWND hwnd) {
    if (m_renderTarget) return true;
    if (!m_d2dFactory) return false;

    RECT rc;
    GetClientRect(hwnd, &rc);
    D2D1_SIZE_U size = D2D1::SizeU((UINT32)(rc.right - rc.left), (UINT32)(rc.bottom - rc.top));
    if (size.width == 0) size.width = 1;
    if (size.height == 0) size.height = 1;

    D2D1_RENDER_TARGET_PROPERTIES rtProps = D2D1::RenderTargetProperties();
    D2D1_HWND_RENDER_TARGET_PROPERTIES hwndProps = D2D1::HwndRenderTargetProperties(hwnd, size);

    HRESULT hr = m_d2dFactory->CreateHwndRenderTarget(&rtProps, &hwndProps, &m_windowTarget);
    if (FAILED(hr)) return false;
    m_renderTarget=m_windowTarget;
    return CreateBrushes();
}

bool D2DRenderer::CreateBrushes() {

    // Brushes
    m_renderTarget->CreateSolidColorBrush(D2D1::ColorF(0.12f, 0.16f, 0.23f), &m_brushText);        // #1e293b
    m_renderTarget->CreateSolidColorBrush(D2D1::ColorF(0.06f, 0.09f, 0.16f), &m_brushHeading);     // #0f172a
    m_renderTarget->CreateSolidColorBrush(D2D1::ColorF(0.78f, 0.14f, 0.31f), &m_brushCodeText);    // #c7254e
    m_renderTarget->CreateSolidColorBrush(D2D1::ColorF(0.96f, 0.97f, 0.98f), &m_brushCodeBg);      // #f6f8fa
    m_renderTarget->CreateSolidColorBrush(D2D1::ColorF(0.88f, 0.91f, 0.94f), &m_brushCodeBorder);  // #e2e8f0
    m_renderTarget->CreateSolidColorBrush(D2D1::ColorF(0.23f, 0.51f, 0.96f), &m_brushQuoteBorder); // #3b82f6
    m_renderTarget->CreateSolidColorBrush(D2D1::ColorF(0.97f, 0.98f, 0.99f), &m_brushQuoteBg);     // #f8fafc
    m_renderTarget->CreateSolidColorBrush(D2D1::ColorF(0.88f, 0.91f, 0.94f), &m_brushHr);          // #e2e8f0
    m_renderTarget->CreateSolidColorBrush(D2D1::ColorF(0.15f, 0.39f, 0.92f), &m_brushLink);        // #2563eb

    m_renderTarget->CreateSolidColorBrush(D2D1::ColorF(0.65f, 0.81f, 0.99f), &m_brushSelection);

    return m_brushSelection && m_brushText && m_brushHeading && m_brushCodeText && m_brushCodeBg && m_brushCodeBorder &&
        m_brushQuoteBorder && m_brushQuoteBg && m_brushHr && m_brushLink;
}

void D2DRenderer::DiscardDeviceResources() {
    ClearImages();
    safeRelease(&m_brushText);
    safeRelease(&m_brushSelection);
    safeRelease(&m_brushHeading);
    safeRelease(&m_brushCodeText);
    safeRelease(&m_brushCodeBg);
    safeRelease(&m_brushCodeBorder);
    safeRelease(&m_brushQuoteBorder);
    safeRelease(&m_brushQuoteBg);
    safeRelease(&m_brushHr);
    safeRelease(&m_brushLink);
    safeRelease(&m_renderTarget);
    m_windowTarget=nullptr;
}

void D2DRenderer::Shutdown() {
    m_layout.clear();
    SetSelection(0, 0);
    DiscardDeviceResources();

    safeRelease(&m_tfBody);
    safeRelease(&m_tfH1);
    safeRelease(&m_tfH2);
    safeRelease(&m_tfH3);
    safeRelease(&m_tfH4);
    safeRelease(&m_tfH5);
    safeRelease(&m_tfH6);
    safeRelease(&m_tfCode);
    safeRelease(&m_dwriteFactory);
    safeRelease(&m_d2dFactory);

}

bool D2DRenderer::Initialize(HWND hwnd) {
    if (!CreateDeviceIndependentResources()) return false;
    return CreateDeviceResources(hwnd);
}

bool D2DRenderer::InitializeTarget(ID2D1RenderTarget* target) {
    if(!target || !CreateDeviceIndependentResources())return false;
    m_layout.clear();DiscardDeviceResources();m_renderTarget=target;target->AddRef();
    target->SetDpi(96,96);m_dpiScale=1;return CreateBrushes();
}

void D2DRenderer::Resize(UINT width, UINT height) {
    m_viewportHeight = (float)height / m_dpiScale;
    SetScrollY(m_scrollY);
    if (m_windowTarget) {
        D2D1_SIZE_U size = D2D1::SizeU(width ? width : 1, height ? height : 1);
        m_windowTarget->Resize(size);
    }
}

void D2DRenderer::SetScrollY(float y) {
    float maxScroll = (m_layout.totalHeight > m_viewportHeight) ? (m_layout.totalHeight - m_viewportHeight) : 0.0f;
    if (y < 0.0f) y = 0.0f;
    if (y > maxScroll) y = maxScroll;
    m_scrollY = y;
}

float D2DRenderer::GetBlockY(size_t blockIdx) const {
    if (blockIdx < m_layout.blocks.size()) {
        return m_layout.blocks[blockIdx].bounds.top;
    }
    return 0.0f;
}

size_t D2DRenderer::FindBlockIndexAtOffset(size_t offset) const {
    for (size_t i = 0; i < m_layout.blocks.size(); ++i) {
        const RenderBlock& b = m_layout.blocks[i];
        if (offset >= b.span.start && offset <= b.span.end) {
            return i;
        }
    }
    return 0;
}

const RenderLink* D2DRenderer::HitTestLink(int clientX,int clientY) const {
    float x=clientX/m_dpiScale,y=clientY/m_dpiScale+m_scrollY;
    size_t index=FirstBlock(y);
    if(index==m_layout.blocks.size())return nullptr;
    const auto& block=m_layout.blocks[index];
    for(size_t i=block.firstLink;i<block.linkEnd;++i){
        const auto& link=m_layout.links[i];
        if(link.url[0]==L'#' && link.destination<0)continue;
        for(auto r:link.boxes)if(x>=r.left && x<r.right && y>=r.top && y<r.bottom)return &link;
    }
    return nullptr;
}

IDWriteTextLayout* D2DRenderer::InlineLayout(const Vector<InlineItem>& items,float width,bool bold,WString& fullText,
    float x,float y,IDWriteTextFormat* format,int alignment){
    struct Run { DWRITE_TEXT_RANGE range; ComPtr<IDWriteInlineObject> image; };
    Vector<Run> runs;
    runs.reserve(items.size());
    for(const auto& item:items){
        Run run={};run.range.startPosition=(UINT32)fullText.length();
        if(item.type==InlineType::Image){
            bool allowed=false;
            run.image=LoadImageObject(item.extra,width,allowed);
            if(allowed && !run.image)fullText.append(Tr(L"[图片加载失败] ",L"[Image unavailable] "));
            else if(run.image && item.text.empty())fullText.append(L'\xfffc');
        }
        fullText.append(item.text);
        run.range.length=(UINT32)fullText.length()-run.range.startPosition;
        runs.push_back(static_cast<Run&&>(run));
    }
    IDWriteTextLayout* layout=nullptr;
    if(fullText.empty() || FAILED(m_dwriteFactory->CreateTextLayout(fullText.c_str(),(UINT32)fullText.length(),
        format?format:m_tfBody,width,10000,&layout)))return nullptr;
    auto active=[&](const InlineItem& item){
        return item.clickable() && (item.destination!=InlineItem::Local || !m_imageHeight);
    };
    if(bold)layout->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD,{0,UINT32_MAX});
    if(items.size()==1 && runs[0].image)alignment=1;
    if(alignment)layout->SetTextAlignment(alignment==1?DWRITE_TEXT_ALIGNMENT_CENTER:DWRITE_TEXT_ALIGNMENT_TRAILING);
    for(size_t i=0;i<items.size();++i){
        auto range=runs[i].range;
        if(!range.length)continue;
        if(items[i].strong)layout->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD,range);
        switch(items[i].type){
        case InlineType::Bold: layout->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD,range);break;
        case InlineType::Italic: layout->SetFontStyle(DWRITE_FONT_STYLE_ITALIC,range);break;
        case InlineType::Code: layout->SetFontFamilyName(L"Consolas",range);break;
        case InlineType::Image: if(runs[i].image)layout->SetInlineObject(runs[i].image.get(),range);break;
        case InlineType::Link:
            if(active(items[i])){
                layout->SetUnderline(TRUE,range);
                if(m_brushLink)layout->SetDrawingEffect(m_brushLink,range);
            }
            break;
        default:break;
        }
    }
    // Measure after styling, alignment and image sizing have finalized the line breaks.
    for(size_t i=0;i<items.size();++i){
        auto range=runs[i].range;
        if(!range.length || !active(items[i]))continue;
        UINT32 count=0;
        layout->HitTestTextRange(range.startPosition,range.length,x,y,nullptr,0,&count);
        Vector<DWRITE_HIT_TEST_METRICS> metrics;metrics.resize(count);
        if(!count||FAILED(layout->HitTestTextRange(range.startPosition,range.length,x,y,metrics.data(),count,&count)))continue;
        RenderLink link;link.url=items[i].extra;link.target=items[i].destination;
        for(auto& box:metrics)if(box.width>0)link.boxes.push_back({box.left,box.top,box.left+box.width,box.top+box.height});
        m_layout.links.push_back(static_cast<RenderLink&&>(link));
    }
    return layout;
}

ComPtr<IDWriteTextLayout> D2DRenderer::CodeLineLayout(const RenderBlock& block, size_t line, size_t& start, size_t& end) const {
    start = block.lineOffsets[line];
    end = line + 1 < block.lineOffsets.size() ? block.lineOffsets[line + 1] - 1 : block.codeText.length();
    ComPtr<IDWriteTextLayout> layout;
    if (end > start) {
        m_dwriteFactory->CreateTextLayout(block.codeText.c_str()+start, (UINT32)(end-start), m_tfCode, 10000, 25, layout.put());
    }
    return layout;
}

ComPtr<IDWriteTextLayout> D2DRenderer::ListPrefixLayout(const RenderBlock& block) const {
    ComPtr<IDWriteTextLayout> layout;
    if (!block.listPrefix.empty()) {
        m_dwriteFactory->CreateTextLayout(block.listPrefix.c_str(), (UINT32)block.listPrefix.length(), m_tfBody, 100, 100, layout.put());
    }
    return layout;
}

size_t D2DRenderer::FirstBlock(float y) const {
    const auto& blocks=m_layout.blocks;
    size_t first = 0, last = blocks.size();
    while (first < last) {
        size_t middle = first + (last-first)/2;
        if (blocks[middle].bounds.bottom < y) first = middle + 1;
        else last = middle;
    }
    return first;
}

size_t D2DRenderer::HitTestText(int clientX, int clientY) const {
    const auto& blocks = m_layout.blocks;
    if (blocks.empty()) return 0;
    float x = clientX / m_dpiScale;
    float y = clientY / m_dpiScale + m_scrollY;

    size_t first=FirstBlock(y);
    if (first == blocks.size()) return blocks[first-1].textEnd;
    const auto& block = blocks[first];
    if (y < block.bounds.top) return block.textStart;

    auto hit = [](IDWriteTextLayout* layout, float x, float y, size_t length) -> size_t {
        DWRITE_HIT_TEST_METRICS metrics = {};
        BOOL trailing = FALSE, inside = FALSE;
        if (!layout || FAILED(layout->HitTestPoint(x, y, &trailing, &inside, &metrics))) return 0;
        size_t offset = metrics.textPosition + (trailing ? metrics.length : 0);
        return offset < length ? offset : length;
    };

    x -= block.bounds.left;
    y -= block.bounds.top;
    if (block.type == BlockType::FencedCode && !block.lineOffsets.empty()) {
        if (y < 10) return block.textStart;
        size_t line = (size_t)((y-10)/20);
        if (line >= block.lineOffsets.size()) return block.textEnd;
        size_t start, end;
        auto layout = CodeLineLayout(block, line, start, end);
        return block.textStart + start + hit(layout.get(), x-14, y-10-line*20, end-start);
    }
    if (block.type == BlockType::Table) {
        if (y < 8) return block.textStart;
        if (y > block.bounds.bottom-block.bounds.top-8) return block.textEnd;
        x += block.bounds.left;
        for (const auto& cell : block.cells) {
            if (x < cell.x + cell.width) {
                return cell.textStart + hit(cell.layout.get(), x-cell.x-8, y-8, cell.text.length());
            }
        }
        return block.textEnd;
    }
    if (x < 0 && !block.listPrefix.empty() && y < 20) {
        auto layout = ListPrefixLayout(block);
        return block.textStart + hit(layout.get(), x+18, y, block.listPrefix.length());
    }
    return block.BodyStart() + hit(block.textLayout.get(), x, y, block.text.length());
}

void D2DRenderer::SelectAll() {
    SetSelection(0, m_layout.blocks.empty() ? 0 : m_layout.blocks[m_layout.blocks.size()-1].textEnd);
}

WString D2DRenderer::SelectedText() const {
    WString result;
    size_t first = m_selectionAnchor < m_selectionEnd ? m_selectionAnchor : m_selectionEnd;
    size_t end = m_selectionAnchor < m_selectionEnd ? m_selectionEnd : m_selectionAnchor;
    if (first == end) return result;
    auto append = [&](WStringView text, size_t start) {
        if (start >= end || start + text.length <= first) return;
        size_t begin = first > start ? first - start : 0;
        size_t limit = end - start < text.length ? end - start : text.length;
        for (size_t i = begin; i < limit; ++i) {
            if (text[i] != L'\n' || (i > begin && text[i-1] == L'\r')) continue;
            result.append(text.substr(begin, i-begin));
            result.append(L'\r');
            begin = i;
        }
        result.append(text.substr(begin, limit-begin));
    };
    for (const auto& block : m_layout.blocks) {
        if (block.textEnd < first) continue;
        if (block.textStart >= end) break;
        if (block.type == BlockType::Table) {
            for (const auto& cell : block.cells) {
                append(cell.text.view(), cell.textStart);
                if (cell.textStart + cell.text.length() < block.textEnd) {
                    append(L"\t", cell.textStart + cell.text.length());
                }
            }
        } else if (block.type == BlockType::FencedCode) {
            append(block.codeText.view(), block.textStart);
        } else {
            append(block.listPrefix.view(), block.textStart);
            append(block.text.view(), block.BodyStart());
        }
        append(L"\n", block.textEnd);
    }
    return result;
}

void D2DRenderer::DrawSelection(IDWriteTextLayout* layout, size_t start, size_t length, float x, float y) {
    size_t first = m_selectionAnchor < m_selectionEnd ? m_selectionAnchor : m_selectionEnd;
    size_t end = m_selectionAnchor < m_selectionEnd ? m_selectionEnd : m_selectionAnchor;
    if (first == end || start >= end || start + length <= first) return;

    size_t begin = first > start ? first - start : 0;
    size_t limit = end - start < length ? end - start : length;
    UINT32 count = 0;
    DWRITE_HIT_TEST_METRICS local[8];
    auto fill = [&](const DWRITE_HIT_TEST_METRICS* metrics) {
        for (UINT32 i = 0; i < count; ++i) {
            const auto& box = metrics[i];
            m_renderTarget->FillRectangle(D2D1::RectF(box.left, box.top, box.left+box.width, box.top+box.height), m_brushSelection);
        }
    };
    HRESULT hr = layout->HitTestTextRange((UINT32)begin, (UINT32)(limit-begin), x, y, local, 8, &count);
    if (SUCCEEDED(hr)) {
        fill(local);
    } else if (hr == E_NOT_SUFFICIENT_BUFFER) {
        Vector<DWRITE_HIT_TEST_METRICS> boxes;
        boxes.resize(count);
        if (SUCCEEDED(layout->HitTestTextRange((UINT32)begin, (UINT32)(limit-begin), x, y, boxes.data(), count, &count))) fill(boxes.data());
    }
}

void D2DRenderer::UpdateLayout(const Vector<MarkdownBlock>& blocks, float clientWidth,const wchar_t* sourcePath,float imageHeight) {
    if (!CreateDeviceIndependentResources()) return;
    // Win32 client bounds are physical pixels; DirectWrite/Direct2D use 96-DPI DIPs.
    clientWidth /= m_dpiScale;
    if (clientWidth < 1.0f) clientWidth = 1.0f;

    m_layout.clear();
    m_imageHeight=imageHeight;
    WString document=AbsolutePath(sourcePath);
    if(!m_imageDocument.equals(document)){
        ClearImages();m_imageDocument=static_cast<WString&&>(document);
    }
    m_folder=ParentFolder(m_imageDocument.c_str());
    // Use stable indices: inline objects must survive vector growth.
    size_t count=0;
    for(const auto& block:blocks){
        for(const auto& item:block.inlines)if(item.type==InlineType::Image)++count;
        for(const auto& cell:block.cells)for(const auto& item:cell)if(item.type==InlineType::Image)++count;
    }
    if(!count)ClearImages();
    else if(m_imageSlots.empty() || (m_images.size()+count)*2>m_imageSlots.size()){
        if(m_images.size()>count*2)ClearImages();
        size_t capacity=8;while(capacity<4*(count+m_images.size()))capacity*=2;
        m_imageSlots.clear();m_imageSlots.resize(capacity);
        for(size_t k=0;k<m_images.size();++k)m_imageSlots[ImageSlot(m_images[k].path)]=k+1;
    }
    m_layout.contentWidth = clientWidth;

    float paddingX = clientWidth < 200.0f ? clientWidth * 0.08f : 32.0f;
    float paddingTop = 24.0f;
    float contentW = clientWidth - paddingX * 2.0f;
    if (contentW > 740.0f) contentW = 740.0f;
    paddingX = (clientWidth - contentW) / 2.0f;

    float curY = paddingTop;
    size_t textOffset = 0;

    for (size_t b = 0; b < blocks.size(); ++b) {
        const MarkdownBlock& mb = blocks[b];
        RenderBlock rb;
        rb.firstLink=m_layout.links.size();
        rb.type = mb.type;
        rb.span = mb.span;
        rb.listPrefix = mb.listPrefix;

        switch (mb.type) {
            case BlockType::Heading: {
                IDWriteTextFormat* hfmt = m_tfH1;
                float topMargin = 22.0f;
                if (mb.level == 2) { hfmt = m_tfH2; topMargin = 18.0f; }
                else if (mb.level == 3) { hfmt = m_tfH3; topMargin = 15.0f; }
                else if (mb.level == 4) { hfmt = m_tfH4; topMargin = 12.0f; }
                else if (mb.level == 5) { hfmt = m_tfH5; topMargin = 10.0f; }
                else if (mb.level >= 6) { hfmt = m_tfH6; topMargin = 10.0f; }

                curY += topMargin;
                float startY = curY;

                rb.textLayout=InlineLayout(mb.inlines,contentW,false,rb.text,paddingX,startY,hfmt);
                if(rb.textLayout){
                    DWRITE_TEXT_METRICS tm={};rb.textLayout->GetMetrics(&tm);curY+=tm.height;
                }else curY+=24;

                if (mb.level <= 2) {
                    curY += 6.0f;
                    rb.hasHr = true;
                    curY += 10.0f;
                } else {
                    curY += 8.0f;
                }

                rb.bounds = D2D1::RectF(paddingX, startY, paddingX + contentW, curY);
                break;
            }

            case BlockType::HorizontalRule: {
                curY += 12.0f;
                rb.bounds = D2D1::RectF(paddingX, curY, paddingX + contentW, curY + 2.0f);
                curY += 14.0f;
                break;
            }

            case BlockType::FencedCode: {
                curY += 10.0f;
                float startY = curY;
                size_t length=mb.codeLines.size();for(const auto& line:mb.codeLines)length+=line.length();
                rb.codeText.reserve(length);rb.lineOffsets.reserve(mb.codeLines.size());
                for (size_t i = 0; i < mb.codeLines.size(); ++i) {
                    if(i)rb.codeText.append(L'\n');rb.lineOffsets.push_back(rb.codeText.length());rb.codeText.append(mb.codeLines[i]);
                }
                float codeH = mb.codeLines.size() * 20.0f + 20.0f;
                curY += codeH;
                rb.bounds = D2D1::RectF(paddingX, startY, paddingX + contentW, curY);
                curY += 12.0f;
                break;
            }

            case BlockType::Table: {
                if(mb.tableHeader)curY+=12;
                const auto& columns=blocks[mb.tableStart];
                rb.tableHeader=mb.tableHeader;float sum=0;for(auto weight:columns.columnWeights)sum+=weight;
                float minimum=contentW/(float)mb.cells.size();if(minimum>48)minimum=48;
                float remaining=contentW-minimum*mb.cells.size(),x=paddingX,height=32;
                for(size_t c=0;c<mb.cells.size();++c){
                    RenderBlock::Cell cell;cell.x=x;cell.width=minimum+(sum>0?remaining*columns.columnWeights[c]/sum:0);
                    cell.layout=ComPtr<IDWriteTextLayout>(InlineLayout(mb.cells[c],cell.width>16?cell.width-16:1,mb.tableHeader,cell.text,cell.x+8,curY+8,nullptr,columns.alignments[c]));
                    if(cell.layout){
                        DWRITE_TEXT_METRICS metrics={};cell.layout->GetMetrics(&metrics);if(metrics.height+16>height)height=metrics.height+16;
                    }
                    x+=cell.width;rb.cells.push_back(static_cast<RenderBlock::Cell&&>(cell));
                }
                rb.bounds=D2D1::RectF(paddingX,curY,paddingX+contentW,curY+height);curY+=height;
                break;
            }

            case BlockType::Paragraph:
            case BlockType::BlockQuote:
            case BlockType::List: {
                float blockStartX = paddingX;
                if (mb.type == BlockType::BlockQuote) {
                    blockStartX += 16.0f;
                    curY += 6.0f;
                } else if (mb.type == BlockType::List) {
                    blockStartX += 18.0f + (mb.level * 16.0f);
                } else {
                    curY += 6.0f;
                }

                float availW = paddingX + contentW - blockStartX;
                if (availW < 1.0f) availW = 1.0f;
                float startY = curY;

                rb.textLayout=InlineLayout(mb.inlines,availW,false,rb.text,blockStartX,startY);
                if(rb.textLayout){DWRITE_TEXT_METRICS metrics={};rb.textLayout->GetMetrics(&metrics);curY+=metrics.height;}else curY+=16;

                curY += 8.0f;
                rb.bounds = D2D1::RectF(blockStartX, startY, blockStartX + availW, curY);
                break;
            }
        }
        rb.linkEnd=m_layout.links.size();
        rb.textStart = textOffset;
        if (rb.type == BlockType::Table) {
            for (auto& cell : rb.cells) {
                cell.textStart = textOffset;
                textOffset += cell.text.length() + 1; // Tab between cells.
            }
            rb.textEnd = rb.cells.empty() ? rb.textStart : textOffset - 1;
        } else {
            rb.textEnd = rb.BodyStart() + rb.text.length() + rb.codeText.length();
        }
        textOffset = rb.textEnd + 1; // Line break between blocks.
        m_layout.blocks.push_back(static_cast<RenderBlock&&>(rb));
    }

    curY += 32.0f;
    m_layout.totalHeight = curY;

    for(auto& link:m_layout.links)if(link.target<m_layout.blocks.size())
        link.destination=m_layout.blocks[link.target].bounds.top;

    // Clamp scroll
    SetScrollY(m_scrollY);
}

void D2DRenderer::Render(HWND hwnd) {
    if (!CreateDeviceResources(hwnd)) { m_lastDrawResult=E_FAIL;return; }

    m_renderTarget->BeginDraw();
    m_renderTarget->Clear(D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f));
    DrawRange(m_scrollY,m_scrollY+m_viewportHeight,0,0,true);
    HRESULT hr = m_renderTarget->EndDraw();
    m_lastDrawResult=hr;
    if (hr == D2DERR_RECREATE_TARGET) {m_layout.clear();DiscardDeviceResources();}
}

HRESULT D2DRenderer::RenderPage(float top,float bottom,float margin) {
    if(!m_renderTarget)return E_UNEXPECTED;
    m_renderTarget->BeginDraw();m_renderTarget->SetTransform(D2D1::Matrix3x2F::Identity());
    m_renderTarget->Clear(D2D1::ColorF(1,1,1,1));DrawRange(top,bottom,margin,margin,false);
    return m_lastDrawResult=m_renderTarget->EndDraw();
}

void D2DRenderer::DrawRange(float top,float bottom,float left,float pageTop, bool showSelection) {

    // Scroll transform
    m_renderTarget->SetTransform(D2D1::Matrix3x2F::Translation(left,pageTop-top));
    m_renderTarget->PushAxisAlignedClip(D2D1::RectF(0,top,m_layout.contentWidth,bottom),D2D1_ANTIALIAS_MODE_ALIASED);

    float minY = top;
    float maxY = bottom;

    for (size_t i = FirstBlock(minY); i < m_layout.blocks.size(); ++i) {
        const RenderBlock& b = m_layout.blocks[i];

        // Frustum culling
        if (b.bounds.bottom <= minY) continue;
        if (b.bounds.top >= maxY) break;

        auto drawText = [&](IDWriteTextLayout* layout, size_t start, size_t length, float x, float y,
                            ID2D1SolidColorBrush* brush, D2D1_DRAW_TEXT_OPTIONS options = D2D1_DRAW_TEXT_OPTIONS_NONE) {
            if (!layout) return;
            if (showSelection) DrawSelection(layout, start, length, x, y);
            m_renderTarget->DrawTextLayout(D2D1::Point2F(x,y), layout, brush, options);
        };
        switch (b.type) {
            case BlockType::Table: {
                if(b.tableHeader)m_renderTarget->FillRectangle(b.bounds,m_brushCodeBg);
                for(const auto& cell:b.cells){
                    auto rect=D2D1::RectF(cell.x,b.bounds.top,cell.x+cell.width,b.bounds.bottom);
                    m_renderTarget->DrawRectangle(rect,m_brushCodeBorder,1);
                    drawText(cell.layout.get(), cell.textStart, cell.text.length(), cell.x+8, b.bounds.top+8, m_brushText, D2D1_DRAW_TEXT_OPTIONS_CLIP);
                }break;
            }
            case BlockType::Heading: {
                drawText(b.textLayout.get(), b.BodyStart(), b.text.length(), b.bounds.left, b.bounds.top, m_brushHeading);
                if (b.hasHr) {
                    float lineY = b.bounds.bottom - 4.0f;
                    m_renderTarget->DrawLine(D2D1::Point2F(b.bounds.left, lineY), D2D1::Point2F(b.bounds.right, lineY), m_brushHr, 1.2f);
                }
                break;
            }

            case BlockType::HorizontalRule: {
                float lineY = (b.bounds.top + b.bounds.bottom) / 2.0f;
                m_renderTarget->DrawLine(D2D1::Point2F(b.bounds.left, lineY), D2D1::Point2F(b.bounds.right, lineY), m_brushHr, 1.5f);
                break;
            }

            case BlockType::BlockQuote: {
                // Background & left accent border
                D2D1_RECT_F bgRc = D2D1::RectF(b.bounds.left - 12.0f, b.bounds.top - 4.0f, b.bounds.right, b.bounds.bottom - 4.0f);
                m_renderTarget->FillRectangle(bgRc, m_brushQuoteBg);
                m_renderTarget->DrawLine(D2D1::Point2F(b.bounds.left - 12.0f, b.bounds.top - 4.0f),
                                         D2D1::Point2F(b.bounds.left - 12.0f, b.bounds.bottom - 4.0f),
                                         m_brushQuoteBorder, 3.5f);
                drawText(b.textLayout.get(), b.BodyStart(), b.text.length(), b.bounds.left, b.bounds.top, m_brushText);
                break;
            }

            case BlockType::List: {
                auto prefix = ListPrefixLayout(b);
                drawText(prefix.get(), b.textStart, b.listPrefix.length(), b.bounds.left-18, b.bounds.top, m_brushLink);
                drawText(b.textLayout.get(), b.BodyStart(), b.text.length(), b.bounds.left, b.bounds.top, m_brushText);
                break;
            }

            case BlockType::FencedCode: {
                D2D1_ROUNDED_RECT rrc = D2D1::RoundedRect(b.bounds, 6.0f, 6.0f);
                m_renderTarget->FillRoundedRectangle(rrc, m_brushCodeBg);
                m_renderTarget->DrawRoundedRectangle(rrc, m_brushCodeBorder, 1.0f);

                float origin=b.bounds.top+10;size_t first=top>origin?(size_t)((top-origin)/20):0;
                size_t last=bottom>origin?(size_t)((bottom-origin)/20)+1:0;if(last>b.lineOffsets.size())last=b.lineOffsets.size();
                for (size_t c = first; c < last; ++c) {
                    size_t start, end;
                    auto line = CodeLineLayout(b, c, start, end);
                    drawText(line.get(), b.textStart+start, end-start, b.bounds.left+14, origin+c*20, m_brushCodeText);
                }
                break;
            }

            default: { // Paragraph
                drawText(b.textLayout.get(), b.BodyStart(), b.text.length(), b.bounds.left, b.bounds.top, m_brushText);
                break;
            }
        }
    }

    m_renderTarget->PopAxisAlignedClip();
}
