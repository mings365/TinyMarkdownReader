#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>

#include "../core/types.h"
#include "../markdown/parser.h"
#include "../io/file_io.h"

struct RenderBlock {
    struct Cell {
        ComPtr<IDWriteTextLayout> layout;
        WString text;
        size_t textStart = 0;
        float x=0,width=0;
    };
    Vector<Cell> cells;
    bool tableHeader=false;
    BlockType type = BlockType::Paragraph;
    D2D1_RECT_F bounds = { 0, 0, 0, 0 };
    ComPtr<IDWriteTextLayout> textLayout;
    WString text;
    size_t textStart = 0;
    size_t textEnd = 0;
    WString codeText;

    size_t BodyStart() const { return textStart + listPrefix.length(); }
    Vector<size_t> lineOffsets;
    bool hasHr = false;
    SourceSpan span;
    WString listPrefix;

    size_t firstLink=0,linkEnd=0;
};

struct RenderLink {
    WString url;
    Vector<D2D1_RECT_F> boxes;
    UINT target=InlineItem::None;
    float destination=-1;
};

struct LayoutResult {
    Vector<RenderLink> links;
    Vector<RenderBlock> blocks;
    float totalHeight = 0.0f;
    float contentWidth = 0.0f;

    void clear() {
        links.clear();blocks.clear();
        totalHeight = 0.0f;
        contentWidth = 0.0f;
    }
};

class D2DRenderer {
private:
    ID2D1Factory* m_d2dFactory = nullptr;
    IDWriteFactory* m_dwriteFactory = nullptr;
    ID2D1RenderTarget* m_renderTarget = nullptr;
    ID2D1HwndRenderTarget* m_windowTarget = nullptr; // Non-owning specialization of m_renderTarget.

    // Text formats
    IDWriteTextFormat* m_tfBody = nullptr;
    IDWriteTextFormat* m_tfH1 = nullptr;
    IDWriteTextFormat* m_tfH2 = nullptr;
    IDWriteTextFormat* m_tfH3 = nullptr;
    IDWriteTextFormat* m_tfH4 = nullptr;
    IDWriteTextFormat* m_tfH5 = nullptr;
    IDWriteTextFormat* m_tfH6 = nullptr;
    IDWriteTextFormat* m_tfCode = nullptr;

    // Direct2D brushes
    ID2D1SolidColorBrush* m_brushText = nullptr;
    ID2D1SolidColorBrush* m_brushHeading = nullptr;
    ID2D1SolidColorBrush* m_brushCodeText = nullptr;
    ID2D1SolidColorBrush* m_brushCodeBg = nullptr;
    ID2D1SolidColorBrush* m_brushCodeBorder = nullptr;
    ID2D1SolidColorBrush* m_brushQuoteBorder = nullptr;
    ID2D1SolidColorBrush* m_brushQuoteBg = nullptr;
    ID2D1SolidColorBrush* m_brushHr = nullptr;
    ID2D1SolidColorBrush* m_brushLink = nullptr;

    ID2D1SolidColorBrush* m_brushSelection = nullptr;

    LayoutResult m_layout;
    WString m_folder;
    float m_imageHeight=0;
    friend class InlineImage;
    struct ImageEntry {
        WString path;
        FileStamp stamp;
        ComPtr<ID2D1Bitmap> bitmap;
        UINT width=0,height=0;
        size_t bytes=0,lastUse=0;
    };
    Vector<ImageEntry> m_images;
    Vector<size_t> m_imageSlots;
    WString m_imageDocument;
    size_t m_bitmapBytes=0,m_clock=0;
    size_t ImageSlot(const WString& path) const;
    void ClearImages();
    ID2D1Bitmap* ImageBitmap(size_t index);
    size_t FirstBlock(float y) const;
#ifdef MDREADER_TESTS
    UINT m_decodes=0;
public:
    UINT ImageDecodes() const {return m_decodes;}
    void SimulateDeviceLoss(){m_layout.clear();DiscardDeviceResources();}
private:
#endif
    ComPtr<IDWriteInlineObject> LoadImageObject(const WString& url,float width,bool& allowed);
    size_t m_selectionAnchor = 0;
    size_t m_selectionEnd = 0;
    float m_scrollY = 0.0f;
    float m_viewportHeight = 600.0f;
    float m_dpiScale = 1.0f;
    HRESULT m_lastDrawResult = E_FAIL;

    bool CreateDeviceIndependentResources();
    bool CreateDeviceResources(HWND hwnd);
    bool CreateBrushes();
    void DiscardDeviceResources();
    void DrawRange(float top, float bottom, float left, float pageTop, bool showSelection);
    IDWriteTextLayout* InlineLayout(const Vector<InlineItem>& items,float width, bool bold, WString& fullText,
        float x,float y,IDWriteTextFormat* format=nullptr,int alignment=0);
    ComPtr<IDWriteTextLayout> CodeLineLayout(const RenderBlock& block, size_t line, size_t& start, size_t& end) const;
    ComPtr<IDWriteTextLayout> ListPrefixLayout(const RenderBlock& block) const;
    void DrawSelection(IDWriteTextLayout* layout, size_t start, size_t length, float x, float y);

public:
    D2DRenderer() = default;
    ~D2DRenderer();

    bool Initialize(HWND hwnd);
    bool InitializeTarget(ID2D1RenderTarget* target);
    void Shutdown();
    void Resize(UINT width, UINT height);

    void UpdateLayout(const Vector<MarkdownBlock>& blocks, float clientWidth,const wchar_t* sourcePath=nullptr,float imageHeight=0);
    const Vector<RenderLink>& Links() const {return m_layout.links;}
    const RenderLink* HitTestLink(int x,int y) const;
    Vector<RenderLink> TakeLinks(){return static_cast<Vector<RenderLink>&&>(m_layout.links);}
    void Render(HWND hwnd);
    HRESULT RenderPage(float top, float bottom, float margin);

    size_t HitTestText(int clientX, int clientY) const;
    void SetSelection(size_t anchor, size_t end) { m_selectionAnchor = anchor; m_selectionEnd = end; }
    void ExtendSelection(size_t end) { m_selectionEnd = end; }
    bool HasSelection() const { return m_selectionAnchor != m_selectionEnd; }
    void SelectAll();
    WString SelectedText() const;

    void SetScrollY(float y);
    float GetScrollY() const { return m_scrollY; }
    float GetTotalHeight() const { return m_layout.totalHeight; }
    float GetViewportHeight() const { return m_viewportHeight; }
    float GetDpiScale() const { return m_dpiScale; }
    HRESULT GetLastDrawResult() const { return m_lastDrawResult; }

    float GetBlockY(size_t blockIdx) const;
    size_t GetBlockCount() const { return m_layout.blocks.size(); }
    size_t FindBlockIndexAtOffset(size_t offset) const;
    const RenderBlock* GetBlock(size_t idx) const {
        return (idx < m_layout.blocks.size()) ? &m_layout.blocks[idx] : nullptr;
    }

};
