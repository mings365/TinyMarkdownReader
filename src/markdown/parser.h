#pragma once
#include "../core/types.h"

enum class BlockType {
    Heading,
    Paragraph,
    FencedCode,
    HorizontalRule,
    List,
    BlockQuote,
    Table
};

enum class InlineType {
    Text,
    Bold,
    Italic,
    Code,
    Link,
    Image
};

bool LocalDocumentLink(WStringView url,WString* path=nullptr,const wchar_t* document=nullptr);
bool IsWebLink(WStringView url);

struct InlineItem {
    InlineType type = InlineType::Text;
    WString text;
    WString extra;
    SourceSpan span;

    static constexpr UINT None=UINT_MAX, Web=UINT_MAX-1, Local=UINT_MAX-2;
    UINT destination=None;
    bool strong=false;
    bool clickable() const {return destination!=None;}
    InlineItem(InlineType t, WStringView txt, SourceSpan sp = {}, WStringView ex = {})
        : type(t), text(txt), extra(ex), span(sp) {
        if(t==InlineType::Link){
            if(IsWebLink(ex))destination=Web;
            else if(LocalDocumentLink(ex))destination=Local;
        }
    }
};

struct MarkdownBlock {
    Vector<Vector<InlineItem>> cells;
    Vector<int> alignments;
    Vector<float> columnWeights;
    bool tableHeader=false;
    size_t tableStart=0;
    BlockType type = BlockType::Paragraph;
    int level = 1; // 1-6 for heading, indent depth for list/quote
    SourceSpan span;
    Vector<InlineItem> inlines;
    Vector<WString> codeLines;
    WString listPrefix;

    MarkdownBlock() = default;
};

class MarkdownParser {
public:
    static Vector<MarkdownBlock> Parse(const wchar_t* text, size_t length);
    static Vector<InlineItem> ParseInlines(const wchar_t* text, size_t length, size_t baseOffset);
};
