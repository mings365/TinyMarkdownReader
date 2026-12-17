#include "parser.h"
#include <shlwapi.h>
#include "../core/memory.h"

// Line structure for line-by-line scanning
struct LineInfo {
    const wchar_t* ptr;
    size_t length;
    size_t offset; // UTF-16 offset in original text
};

static Vector<LineInfo> SplitLines(const wchar_t* text, size_t length) {
    Vector<LineInfo> lines;
    size_t start = 0;
    for (size_t i = 0; i < length; ++i) {
        if (text[i] == L'\r') {
            size_t lineLen = i - start;
            if (i + 1 < length && text[i + 1] == L'\n') {
                lines.push_back({ text + start, lineLen, start });
                i++;
                start = i + 1;
            } else {
                lines.push_back({ text + start, lineLen, start });
                start = i + 1;
            }
        } else if (text[i] == L'\n') {
            lines.push_back({ text + start, i - start, start });
            start = i + 1;
        }
    }
    if (start <= length) {
        lines.push_back({ text + start, length - start, start });
    }
    return lines;
}

static Vector<WStringView> TableCells(const LineInfo& line){
    Vector<WStringView> cells;auto text=WStringView(line.ptr,line.length).trim();
    if(text.empty())return cells;
    size_t begin=text[0]==L'|'?1:0,start=begin;bool pipe=false;size_t code=0;
    for(size_t i=begin;i<text.length;++i){
        if(text[i]==L'\\'&&i+1<text.length){++i;continue;}
        if(text[i]==L'`'){size_t n=1;while(i+n<text.length&&text[i+n]==L'`')++n;if(!code)code=n;else if(code==n)code=0;i+=n-1;continue;}
        if(text[i]==L'|'&&!code){cells.push_back(text.substr(start,i-start).trim());start=i+1;pipe=true;}
    }
    if(start<text.length)cells.push_back(text.substr(start).trim());
    else if(!pipe&&begin)cells.push_back(text.substr(begin).trim());
    return cells;
}
static bool TableStart(const LineInfo& header,const LineInfo& separator,Vector<WStringView>& heads,Vector<WStringView>& parts){
    bool pipe=false;for(size_t i=0;i<header.length;++i)if(header.ptr[i]==L'|'){pipe=true;break;}
    if(!pipe)return false;
    heads=TableCells(header);parts=TableCells(separator);
    if(heads.empty()||heads.size()!=parts.size())return false;
    for(auto part:parts){size_t a=0,b=part.length;if(a<b&&part[a]==L':')++a;if(a<b&&part[b-1]==L':')--b;
        if(b-a<3)return false;for(size_t i=a;i<b;++i)if(part[i]!=L'-')return false;
    }return true;
}

static bool IsBlankLine(const LineInfo& li) {
    for (size_t i = 0; i < li.length; ++i) {
        if (li.ptr[i] != L' ' && li.ptr[i] != L'\t') return false;
    }
    return true;
}

static bool CheckHr(const LineInfo& li) {
    if (li.length < 3) return false;
    size_t count = 0;
    wchar_t hrChar = 0;
    for (size_t i = 0; i < li.length; ++i) {
        wchar_t ch = li.ptr[i];
        if (ch == L' ' || ch == L'\t') continue;
        if (ch == L'-' || ch == L'*' || ch == L'_') {
            if (hrChar == 0) {
                hrChar = ch;
            } else if (hrChar != ch) {
                return false;
            }
            count++;
        } else {
            return false;
        }
    }
    return count >= 3;
}

static bool Prefix(WStringView s,const wchar_t* prefix){
    int n=(int)wcslen(prefix);
    return s.length>=(size_t)n && CompareStringOrdinal(s.data,n,prefix,n,TRUE)==CSTR_EQUAL;
}

bool IsWebLink(WStringView url){
    size_t host=Prefix(url,L"https://")?8:Prefix(url,L"http://")?7:0;
    if(!host || host>=url.length || url[host]==L'/' || url[host]==L'?' || url[host]==L'#')return false;
    for(size_t i=host;i<url.length;++i){
        wchar_t c=url[i];
        if(c<=32||c==127||c==L'\\'||c==L'"'||c==L'<'||c==L'>')return false;
    }
    // Apply the same policy to the reader and exported annotations.
    size_t end=host;
    while(end<url.length && url[end]!=L'?' && url[end]!=L'#')++end;
    size_t slash=host;while(slash<end && url[slash]!=L'/')++slash;
    if(slash==end)return true;
    WString path(url.substr(slash,end-slash));
    if(FAILED(UrlUnescapeW(path.data(),nullptr,nullptr,URL_UNESCAPE_INPLACE)))return false;
    size_t n=wcslen(path.c_str());
    while(n && (path[n-1]==L' ' || path[n-1]==L'.' || path[n-1]==L'/'))--n;
    path.setLength(n);
    const wchar_t* ext=PathFindExtensionW(path.c_str());
    const wchar_t* blocked[]={L".exe",L".com",L".bat",L".cmd",L".ps1",L".vbs",L".js",L".jse",L".msi",L".scr",L".lnk",L".hta",L".reg",L".dll",L".pif",L".cpl",L".wsf",L".url",L".vbe",L".msp",L".msc",L".jar",L".sh",L".py",L".psm1",L".wsh",L".appx",L".msix"};
    for(auto suffix:blocked)if(lstrcmpiW(ext,suffix)==0)return false;
    return true;
}

static WStringView Destination(WStringView value){
    value=value.trim();
    if(value.length>=2 && (value[value.length-1]==L'"'||value[value.length-1]==L'\'')){
        for(size_t i=value.length-1;i>1;--i){
            if(value[i-1]==value[value.length-1] && value[i-2]==L' '){
                value=value.substr(0,i-1).trim();break;
            }
        }
    }
    if(value.startsWith(L"<")&&value.endsWith(L">"))return value.substr(1,value.length-2);
    return value;
}

Vector<InlineItem> MarkdownParser::ParseInlines(const wchar_t* text, size_t length, size_t baseOffset) {
    Vector<InlineItem> items;
    if (!text || length == 0) return items;

    size_t i = 0;
    size_t textStart = 0;
    size_t noLinkBefore = 0;

    auto flushText = [&](size_t endIdx) {
        if (endIdx > textStart) {
            WStringView s(text + textStart, endIdx - textStart);
            SourceSpan sp(baseOffset + textStart, baseOffset + endIdx);
            items.push_back(InlineItem(InlineType::Text, s, sp));
        }
        textStart = endIdx;
    };

    while (i < length) {
        wchar_t ch = text[i];

        if(ch==L'\\'&&i+1<length&&text[i+1]==L'|'){
            flushText(i);items.push_back(InlineItem(InlineType::Text,WStringView(text+i+1,1),SourceSpan(baseOffset+i,baseOffset+i+2)));i+=2;textStart=i;continue;
        }
        // Inline Code: `...`
        if (ch == L'`') {
            size_t start = i;
            size_t j = i + 1;
            while (j < length && text[j] != L'`') {
                j++;
            }
            if (j < length && text[j] == L'`') {
                j++;
                WStringView inner(text + start + 1, j - start - 2);
                flushText(i);
                items.push_back(InlineItem(InlineType::Code, inner, SourceSpan(baseOffset + start, baseOffset + j)));
                i = j;
                textStart = i;
                continue;
            }
        }

        // Bold: **...** or __...__
        if ((ch == L'*' && i + 1 < length && text[i + 1] == L'*') ||
            (ch == L'_' && i + 1 < length && text[i + 1] == L'_')) {
            wchar_t delim = ch;
            size_t start = i;
            size_t j = i + 2;
            while (j + 1 < length && !(text[j] == delim && text[j + 1] == delim)) {
                j++;
            }
            if (j + 1 < length && text[j] == delim && text[j + 1] == delim) {
                j += 2;
                WStringView inner(text + start + 2, j - start - 4);
                flushText(i);
                if(inner.startsWith(L"[") && inner.endsWith(L")")){
                    auto nested=ParseInlines(inner.data,inner.length,baseOffset+start+2);
                    if(nested.size()==1 && nested[0].type==InlineType::Link){
                        nested[0].strong=true;
                        items.push_back(static_cast<InlineItem&&>(nested[0]));
                        textStart=i=j;continue;
                    }
                }
                items.push_back(InlineItem(InlineType::Bold, inner, SourceSpan(baseOffset + start, baseOffset + j)));
                i = j;
                textStart = i;
                continue;
            }
        }

        // Italic: *...* or _..._
        if (ch == L'*' || (ch == L'_' && (i == 0 || text[i - 1] == L' ' || text[i - 1] == L'\t'))) {
            wchar_t delim = ch;
            size_t start = i;
            size_t j = i + 1;
            while (j < length && text[j] != delim && text[j] != L'\n') {
                j++;
            }
            if (j < length && text[j] == delim) {
                j++;
                WStringView inner(text + start + 1, j - start - 2);
                flushText(i);
                items.push_back(InlineItem(InlineType::Italic, inner, SourceSpan(baseOffset + start, baseOffset + j)));
                i = j;
                textStart = i;
                continue;
            }
        }

        // Only explicit Markdown autolinks, never bare URLs.
        if(ch==L'<' && i+1<length){
            size_t end=i+1;
            while(end<length && text[end]>32 && text[end]!=L'>' && text[end]!=L'<')++end;
            WStringView url(text+i+1,end-i-1);
            if(end<length && text[end]==L'>' && (Prefix(url,L"http://")||Prefix(url,L"https://"))){
                flushText(i);
                items.push_back(InlineItem(InlineType::Link,url,{baseOffset+i,baseOffset+end+1},url));
                textStart=i=end+1;continue;
            }
        }
        bool image=ch==L'!' && i+1<length && text[i+1]==L'[';
        if((image || ch==L'[') && i>=noLinkBefore){
            size_t label=i+(image?2:1),j=label;
            while(j<length && text[j]!=L']' && text[j]!=L'\n' && text[j]!=L'[')++j;
            size_t open=j+1;
            if(image && open<length && text[open]==L'\\')++open;
            if(open<length && text[j]==L']' && text[open]==L'('){
                size_t start=open+1,k=start,depth=1;
                for(;k<length && text[k]!=L'\n';++k){
                    if(text[k]==L'(')++depth;
                    if(text[k]==L')' && !--depth)break;
                }
                if(!depth){
                    size_t end=k;
                    if(image && end>start && text[end-1]==L'\\')--end;
                    WStringView url=Destination({text+start,end-start});
                    flushText(i);
                    items.push_back(InlineItem(image?InlineType::Image:InlineType::Link,
                        WStringView(text+label,j-label),{baseOffset+i,baseOffset+k+1},url));
                    textStart=i=k+1;continue;
                }
                noLinkBefore=k;
            }else noLinkBefore=j;
        }

        i++;
    }

    flushText(length);
    return items;
}

static size_t ListStart(const LineInfo& line,size_t i){
    if(i>=line.length)return 0;
    auto s=line.ptr;
    if(s[i]==L'-'||s[i]==L'*'||s[i]==L'+')++i;
    else{
        size_t start=i;
        while(i<line.length && s[i]>=L'0' && s[i]<=L'9')++i;
        if(i==start || i>=line.length || s[i++]!=L'.')return 0;
    }
    return i<line.length && (s[i]==L' '||s[i]==L'\t')?i+1:0;
}

static WString Anchor(WStringView text){
    WString key;
    for(size_t i=0;i<text.length;++i){
        wchar_t c=text[i];
        if(c==L' '||c==L'\t')c=L'-';
        if(c>=128 || (c>=L'a'&&c<=L'z') || (c>=L'A'&&c<=L'Z') || (c>=L'0'&&c<=L'9') || c==L'-'||c==L'_')key.append(c);
    }
    return key;
}

// Resolve once per parse. A resize only changes the target block's position.
static void ResolveAnchors(Vector<MarkdownBlock>& blocks){
    size_t headings=0;
    Vector<InlineItem*> refs;
    auto collect=[&](Vector<InlineItem>& items){
        for(auto& item:items)if(item.type==InlineType::Link && item.extra.length()>1 && item.extra[0]==L'#')
            refs.push_back(&item);
    };
    for(auto& block:blocks){
        if(block.type==BlockType::Heading)++headings;
        collect(block.inlines);for(auto& cell:block.cells)collect(cell);
    }
    if(!headings||refs.empty())return;
    struct Entry{WString key;UINT block=InlineItem::None,serial=0;};
    size_t capacity=8;while(capacity<4*headings)capacity*=2;
    Vector<Entry> index;index.resize(capacity);
    auto lookup=[&](WString& key)->Entry&{
        if(!key.empty())CharLowerBuffW(key.data(),(DWORD)key.length());
        UINT hash=2166136261u;
        for(size_t i=0;i<key.length();++i)hash=(hash^key[i])*16777619u;
        size_t slot=hash&(capacity-1);
        while(index[slot].block!=InlineItem::None && !index[slot].key.equals(key))slot=(slot+1)&(capacity-1);
        return index[slot];
    };
    // Reserve literal names first, including punctuation, before assigning slugs.
    for(int pass=0;pass<2;++pass)for(UINT i=0;i<blocks.size();++i){
        if(blocks[i].type!=BlockType::Heading)continue;
        WString name;for(auto& part:blocks[i].inlines)name.append(part.text);
        if(pass)name=Anchor(name.view());
        if(name.empty())continue;
        Entry* e=&lookup(name);
        if(e->block==i)continue;
        if(e->block!=InlineItem::None){
            if(!pass)continue;
            Entry& base=*e;
            WString suffix;
            do{
                wchar_t digits[20];wsprintfW(digits,L"-%u",++base.serial);
                suffix=name;suffix.append(digits);e=&lookup(suffix);
            }while(e->block!=InlineItem::None);
            name=static_cast<WString&&>(suffix);
        }
        e->key=static_cast<WString&&>(name);e->block=i;
    }
    for(auto item:refs){
        WString key(item->extra.view().substr(1));
        if(FAILED(UrlUnescapeW(key.data(),nullptr,nullptr,URL_UNESCAPE_INPLACE|URL_UNESCAPE_AS_UTF8)))continue;
        key.setLength(wcslen(key.c_str()));
        item->destination=lookup(key).block;
        if(!item->clickable()){
            key=Anchor(key.view());
            item->destination=lookup(key).block;
        }
    }
}

Vector<MarkdownBlock> MarkdownParser::Parse(const wchar_t* text, size_t length) {
    Vector<MarkdownBlock> blocks;
    if (!text || length == 0) return blocks;

    Vector<LineInfo> lines = SplitLines(text, length);
    size_t numLines = lines.size();
    Vector<WStringView> heads,separators;
    size_t detectedTable=numLines;
    size_t lineIdx = 0;

    while (lineIdx < numLines) {
        const LineInfo& li = lines[lineIdx];

        if (IsBlankLine(li)) {
            lineIdx++;
            continue;
        }

        // Check Fenced Code Block
        // Must start with 0-3 spaces, then 3+ backticks or 3+ tildes
        size_t indent = 0;
        while (indent < li.length && (li.ptr[indent] == L' ' || li.ptr[indent] == L'\t')) indent++;
        if (indent <= 3 && indent + 3 <= li.length) {
            wchar_t fenceChar = li.ptr[indent];
            if (fenceChar == L'`' || fenceChar == L'~') {
                size_t fenceLen = 0;
                while (indent + fenceLen < li.length && li.ptr[indent + fenceLen] == fenceChar) {
                    fenceLen++;
                }
                if (fenceLen >= 3) {
                    // This is a fenced code block!
                    MarkdownBlock cb;
                    cb.type = BlockType::FencedCode;
                    cb.span.start = li.offset;

                    lineIdx++;
                    bool closed = false;
                    while (lineIdx < numLines) {
                        const LineInfo& cur = lines[lineIdx];
                        size_t curIndent = 0;
                        while (curIndent < cur.length && (cur.ptr[curIndent] == L' ' || cur.ptr[curIndent] == L'\t')) curIndent++;

                        if (curIndent <= 3 && curIndent + fenceLen <= cur.length) {
                            size_t curFenceLen = 0;
                            while (curIndent + curFenceLen < cur.length && cur.ptr[curIndent + curFenceLen] == fenceChar) {
                                curFenceLen++;
                            }
                            if (curFenceLen >= fenceLen) {
                                // Check if rest of closing line is whitespace only
                                size_t rest = curIndent + curFenceLen;
                                bool allSpace = true;
                                while (rest < cur.length) {
                                    if (cur.ptr[rest] != L' ' && cur.ptr[rest] != L'\t') {
                                        allSpace = false;
                                        break;
                                    }
                                    rest++;
                                }
                                if (allSpace) {
                                    cb.span.end = cur.offset + cur.length;
                                    lineIdx++;
                                    closed = true;
                                    break;
                                }
                            }
                        }

                        // Code line
                        cb.codeLines.push_back(WString(cur.ptr, cur.length));
                        lineIdx++;
                    }

                    if (!closed) {
                        cb.span.end = length;
                    }
                    blocks.push_back(static_cast<MarkdownBlock&&>(cb));
                    continue;
                }
            }
        }

        if(detectedTable==lineIdx || (lineIdx+1<numLines&&TableStart(li,lines[lineIdx+1],heads,separators))){
            size_t columns=separators.size();
            Vector<int> align;Vector<float> weights;weights.resize(columns);
            for(auto part:separators)align.push_back(part[0]==L':'?(part[part.length-1]==L':'?1:0):(part[part.length-1]==L':'?2:0));
            size_t first=blocks.size(),row=0;
            while(lineIdx<numLines){
                const auto& current=lines[lineIdx];if(row&&IsBlankLine(current))break;
                bool hasPipe=false;for(size_t k=0;k<current.length;++k)if(current.ptr[k]==L'|')hasPipe=true;
                if(row&&!hasPipe)break;
                auto values=row?TableCells(current):static_cast<Vector<WStringView>&&>(heads);
                MarkdownBlock table;table.tableStart=first;table.type=BlockType::Table;table.tableHeader=row==0;
                table.span={current.offset,current.offset+current.length};
                for(size_t c=0;c<columns;++c){
                    if(c<values.size()){
                        auto value=values[c];table.cells.push_back(ParseInlines(value.data,value.length,(size_t)(value.data-text)));
                        float units=0;for(size_t k=0;k<value.length;++k)units+=value[k]>=0x2e80?2:1;
                        if(units>60)units=60;if(units>weights[c])weights[c]=units;
                    }else table.cells.push_back(Vector<InlineItem>());
                }
                blocks.push_back(static_cast<MarkdownBlock&&>(table));lineIdx+=row?1:2;++row;
            }
            blocks[first].alignments=static_cast<Vector<int>&&>(align);
            for(auto& w:weights)w+=1;
            blocks[first].columnWeights=static_cast<Vector<float>&&>(weights);
            continue;
        }

        // Check ATX Headings: # ... ######
        if (indent <= 3 && indent < li.length && li.ptr[indent] == L'#') {
            size_t hCount = 0;
            while (indent + hCount < li.length && li.ptr[indent + hCount] == L'#') {
                hCount++;
            }
            if (hCount >= 1 && hCount <= 6 &&
                (indent + hCount == li.length || li.ptr[indent + hCount] == L' ' || li.ptr[indent + hCount] == L'\t')) {
                MarkdownBlock hb;
                hb.type = BlockType::Heading;
                hb.level = (int)hCount;
                hb.span.start = li.offset;
                hb.span.end = li.offset + li.length;

                size_t headTextStart = indent + hCount;
                while (headTextStart < li.length && (li.ptr[headTextStart] == L' ' || li.ptr[headTextStart] == L'\t')) {
                    headTextStart++;
                }

                // Strip trailing '#'
                size_t headTextEnd = li.length;
                while (headTextEnd > headTextStart && (li.ptr[headTextEnd - 1] == L' ' || li.ptr[headTextEnd - 1] == L'\t')) headTextEnd--;
                size_t trailingHashes = 0;
                while (headTextEnd - trailingHashes > headTextStart && li.ptr[headTextEnd - trailingHashes - 1] == L'#') {
                    trailingHashes++;
                }
                if (trailingHashes > 0 && (headTextEnd - trailingHashes == headTextStart || li.ptr[headTextEnd - trailingHashes - 1] == L' ')) {
                    headTextEnd -= trailingHashes;
                    while (headTextEnd > headTextStart && (li.ptr[headTextEnd - 1] == L' ' || li.ptr[headTextEnd - 1] == L'\t')) headTextEnd--;
                }

                if (headTextEnd > headTextStart) {
                    hb.inlines = ParseInlines(li.ptr + headTextStart, headTextEnd - headTextStart, li.offset + headTextStart);
                }
                blocks.push_back(static_cast<MarkdownBlock&&>(hb));
                lineIdx++;
                continue;
            }
        }

        // Check Horizontal Rule
        if (CheckHr(li)) {
            MarkdownBlock hrb;
            hrb.type = BlockType::HorizontalRule;
            hrb.span.start = li.offset;
            hrb.span.end = li.offset + li.length;
            blocks.push_back(static_cast<MarkdownBlock&&>(hrb));
            lineIdx++;
            continue;
        }

        // Check Blockquote: > ...
        if (indent < li.length && li.ptr[indent] == L'>') {
            size_t curP = indent;
            while (curP < li.length && li.ptr[curP] == L'>') {
                curP++;
                if (curP < li.length && li.ptr[curP] == L' ') curP++;
            }
            MarkdownBlock qb;
            qb.type = BlockType::BlockQuote;
            qb.span.start = li.offset;
            qb.span.end = li.offset + li.length;

            if (curP < li.length) {
                qb.inlines = ParseInlines(li.ptr + curP, li.length - curP, li.offset + curP);
            }
            blocks.push_back(static_cast<MarkdownBlock&&>(qb));
            lineIdx++;
            continue;
        }

        size_t listTextStart=ListStart(li,indent);
        if (listTextStart) {
            WString prefix;
            if(li.ptr[indent]>=L'0' && li.ptr[indent]<=L'9'){
                prefix.append(li.ptr+indent,listTextStart-indent-1);prefix.append(L' ');
            }else prefix=L"• ";
            MarkdownBlock lb;
            lb.type = BlockType::List;
            lb.listPrefix = static_cast<WString&&>(prefix);
            lb.level = (int)(indent / 2); // 2 spaces per indent level
            lb.span.start = li.offset;
            lb.span.end = li.offset + li.length;

            while (listTextStart < li.length && (li.ptr[listTextStart] == L' ' || li.ptr[listTextStart] == L'\t')) {
                listTextStart++;
            }
            if (listTextStart < li.length) {
                lb.inlines = ParseInlines(li.ptr + listTextStart, li.length - listTextStart, li.offset + listTextStart);
            }
            blocks.push_back(static_cast<MarkdownBlock&&>(lb));
            lineIdx++;
            continue;
        }

        // Normal Paragraph: combine consecutive non-blank lines
        MarkdownBlock pb;
        pb.type = BlockType::Paragraph;
        pb.span.start = li.offset;
        pb.span.end = li.offset + li.length;

        // Collect lines for paragraph
        WString paraText;
        paraText.append(li.ptr, li.length);
        lineIdx++;

        while (lineIdx < numLines) {
            const LineInfo& nextLi = lines[lineIdx];
            if (IsBlankLine(nextLi)) break;
            if(lineIdx+1<numLines&&TableStart(nextLi,lines[lineIdx+1],heads,separators)){detectedTable=lineIdx;break;}

            // Stop paragraph if next line is heading, fence, hr, list, or quote
            size_t nextIndent = 0;
            while (nextIndent < nextLi.length && (nextLi.ptr[nextIndent] == L' ' || nextLi.ptr[nextIndent] == L'\t')) nextIndent++;
            if (nextIndent <= 3 && nextIndent < nextLi.length && nextLi.ptr[nextIndent] == L'#') break;
            if (nextIndent <= 3 && nextIndent + 3 <= nextLi.length && (nextLi.ptr[nextIndent] == L'`' || nextLi.ptr[nextIndent] == L'~')) break;
            if (CheckHr(nextLi)) break;
            if (nextIndent < nextLi.length && nextLi.ptr[nextIndent] == L'>') break;
            if(ListStart(nextLi,nextIndent))break;

            paraText.append(L"\n");
            paraText.append(nextLi.ptr, nextLi.length);
            pb.span.end = nextLi.offset + nextLi.length;
            lineIdx++;
        }

        pb.inlines = ParseInlines(paraText.c_str(), paraText.length(), pb.span.start);
        // Text layout uses LF. Map each half-open span back to original UTF-16 coordinates.
        if(pb.span.end-pb.span.start!=paraText.length()){
            size_t src=pb.span.start,logical=src;
            auto original=[&](size_t offset){
                while(logical<offset && src<pb.span.end){
                    if(text[src++]==L'\r' && src<pb.span.end && text[src]==L'\n')++src;
                    ++logical;
                }
                return src;
            };
            for(auto& item:pb.inlines){
                item.span.start=original(item.span.start);
                item.span.end=original(item.span.end);
            }
        }
        blocks.push_back(static_cast<MarkdownBlock&&>(pb));
    }

    ResolveAnchors(blocks);
    return blocks;
}
