#include "main_window.h"
#include "../core/memory.h"
#include "../reader/pdf_links.h"
#include "editor.h"
#include "file_association.h"
#include <commdlg.h>
#include "../core/language.h"

struct TestLog {
    HANDLE file; int failures = 0; int checks = 0;
    void check(bool okay, const char* name) {
        ++checks; if (!okay) ++failures;
        DWORD written;
        const char* prefix = okay ? "PASS " : "FAIL ";
        WriteFile(file,prefix,5,&written,nullptr); WriteFile(file,name,(DWORD)strlen(name),&written,nullptr); WriteFile(file,"\r\n",2,&written,nullptr);
    }
};

int RunSelfTests(const wchar_t* reportPath) {
    SetLanguage(Language::Chinese);
    TestLog test = { reportPath ? CreateFileW(reportPath,GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_ALWAYS,0,nullptr) : GetStdHandle(STD_OUTPUT_HANDLE) };
    if (test.file == INVALID_HANDLE_VALUE) return 2;
    WString error; DocumentData doc;
    {
        size_t chars=0;
        test.check(FitsEditor(L"A\nB\rC\r\n",9,&chars) && chars==9 && !FitsEditor(L"A\nB\rC\r\n",8),
            "Editor preflight counts mixed line endings in CRLF units");
        test.check(FitsEditor(L"\xD83D\xDE00",2) && !FitsEditor(L"\xD83D\xDE00",1) && !FitsEditor(L"\n",1),
            "Editor preflight checks UTF-16 pairs and expanded LF at the exact limit");
        WString previous=L"unchanged";
        test.check(!ReadEditorText(nullptr,previous) && previous.equals(L"unchanged"),
            "Snapshot failure cannot silently supply empty replacement text");
        auto blank=ExportMarkdownPdf(L" \r\n\t",L"",L"",error,nullptr);
        test.check(blank==E_INVALIDARG && !error.empty(),"Whitespace rejected before printer initialization");
        WString source=L"one\r\n[two](https://example.com)\r\n**[go](#c%2B%2B)**\r\n1. one\r\n2. two\r\n\r\n# C\r\n# C++\r\n# Next\r\n# Next\r\n[again](#next-1) [none](#gone)";
        auto blocks=MarkdownParser::Parse(source.c_str(),source.length());
        bool correct=blocks.size()==8 && blocks[0].inlines.size()==4;
        test.check(correct && blocks[0].inlines[1].span.start==5 && blocks[0].inlines[3].strong &&
            source[blocks[0].inlines[3].span.start]==L'[',"Multiline original offsets and bold Markdown link");
        test.check(correct && blocks[1].type==BlockType::List && blocks[2].type==BlockType::List,
            "Ordered list interrupts a preceding paragraph");
        D2DRenderer renderer;renderer.UpdateLayout(blocks,500);
        const auto& links=renderer.Links();
        test.check(links.size()==3 && links[1].destination==renderer.GetBlockY(4) && links[2].destination==renderer.GetBlockY(6),
            "Exact punctuation and numbered duplicate headings resolve to distinct blocks");
        BOOL underline=TRUE;auto last=renderer.GetBlock(7);
        if(last && last->textLayout)last->textLayout->GetUnderline(7,&underline,nullptr);
        test.check(!underline,"Unresolved anchors have no underline or click target");
        renderer.UpdateLayout(blocks,270);
        test.check(links.size()==3 && links[2].destination==renderer.GetBlockY(6),"Resize refreshes destination without reparsing");
        const wchar_t* code=L"\x60literal\x60";
        auto items=MarkdownParser::ParseInlines(code,wcslen(code),0);
        test.check(items.size()==1 && items[0].extra.empty() && items[0].span.end==wcslen(code) && items[0].text.equals(L"literal"),
            "Inline code retains its source span without duplicating raw text");
    }
    {
        test.check(DefaultPdfPath(L"D:\\说明.v2.markdown").equals(L"D:\\说明.v2.pdf") &&
            DefaultPdfPath(L"").equals(L"未命名.pdf"),"PDF name keeps document folder and base name");
        WString sample=L"![图3]\\(D:/1.jpg) ![图](D:\\1.jpg) ![](./A (1).png \"title\")";
        auto images=MarkdownParser::ParseInlines(sample.c_str(),sample.length(),0);
        test.check(images.size()==5 && images[0].type==InlineType::Image && images[0].extra.equals(L"D:/1.jpg") &&
            images[2].extra.equals(L"D:\\1.jpg") && images[4].extra.equals(L"./A (1).png"),
            "Image paths, balanced parentheses and compatibility syntax");
        WString path;
        test.check(LocalDocumentLink(L"./books/a%20b.PDF",&path,L"D:\\notes\\list.md") &&
            path.equals(L"D:\\notes\\books\\a b.PDF") && LocalDocumentLink(L"file:///D:/story.epub") &&
            LocalDocumentLink(L"../audio/test.mp3"),"Local document links resolve against the Markdown directory");
        test.check(!LocalDocumentLink(L"file:///D:/a.exe") && !LocalDocumentLink(L"bad.pdf.lnk") &&
            !LocalDocumentLink(L"javascript:bad.pdf") && !LocalDocumentLink(L"//server/share/a.pdf") &&
            !LocalDocumentLink(L"a.exe%00.pdf") && !LocalDocumentLink(L"a.pdf:bad.mp3"),"Unsafe local targets stay plain");
        test.check(!IsWebLink(L"javascript:alert(1)")&&!IsWebLink(L"file:///D:/1.exe")&&
            !IsWebLink(L"https://example.com/bin%2eEXE?dl=1") && !IsWebLink(L"http://a/b.cmd") &&
            IsWebLink(L"HTTPS://example.com") && IsWebLink(L"http://example.org/path"),
            "Only web URLs without executable targets are allowed");
        WString md=L"[A](https://example.com/a(b)) <https://example.org> https://plain.org "
            L"[bad](javascript:alert(1)) [file](file:///D:/a.exe) [blocked](https://x/a.bat) "
            L"[go](#hello-world) \x60[code](https://example.org)\x60\n\n# Hello World";
        auto blocks=MarkdownParser::Parse(md.c_str(),md.length());
        D2DRenderer renderer;renderer.UpdateLayout(blocks,550);
        const auto& links=renderer.Links();
        renderer.SelectAll();
        test.check(links.size()==3 && links[0].url.equals(L"https://example.com/a(b)") &&
            links[2].destination==renderer.GetBlockY(1) && renderer.SelectedText().view().startsWith(
            L"A https://example.org https://plain.org bad file blocked go [code]"),
            "Bare URLs, blocked links and code are plain text; heading links resolve");
        if(!links.empty()&&!links[0].boxes.empty()){
            auto r=links[0].boxes[0];float dpi=renderer.GetDpiScale();
            test.check(renderer.HitTestLink((int)((r.left+r.right)*dpi/2),(int)((r.top+r.bottom)*dpi/2))==&links[0] &&
                !renderer.HitTestLink(0,0),"Link hit testing excludes blank areas");
        }else test.check(false,"Expected a clickable text rectangle");
    }
    {
        const wchar_t* table=L"前言\n| 年份 | 书名 | 备注 |\n|---:|:---|:---:|\n| 1930 | **长书名** | 很长的备注内容，用于检查单元格自动换行及表格分页。 |\n| 1931 | a\\|b | `x|y` |\n| 1932 | 空备注 |\n\n后文";
        auto blocks=MarkdownParser::Parse(table,wcslen(table));
        test.check(blocks.size()==6&&blocks[0].type==BlockType::Paragraph&&blocks[1].type==BlockType::Table&&blocks[1].tableHeader&&blocks[5].type==BlockType::Paragraph,"Pipe table interrupts paragraphs and preserves surrounding blocks");
        test.check(blocks[1].cells.size()==3&&blocks[1].alignments[0]==2&&blocks[1].alignments[1]==0&&blocks[1].alignments[2]==1,"Table delimiter specifies column alignment");
        WString escaped;for(auto& item:blocks[3].cells[1])escaped.append(item.text);
        test.check(escaped.equals(L"a|b")&&blocks[3].cells[2].size()==1&&blocks[3].cells[2][0].type==InlineType::Code&&blocks[3].cells[2][0].text.equals(L"x|y"),"Table splitting respects escaped pipes and inline code");
        test.check(blocks[4].cells.size()==3&&blocks[4].cells[2].empty(),"Short table rows receive empty trailing cells");
        const wchar_t* invalid=L"a | b\n--|---\n";auto bad=MarkdownParser::Parse(invalid,wcslen(invalid));
        test.check(!bad.empty()&&bad[0].type!=BlockType::Table,"Invalid table separator remains plain Markdown");
        const wchar_t* fenced=L"```\n|a|b|\n|---|---|\n```";auto code=MarkdownParser::Parse(fenced,wcslen(fenced));
        test.check(code.size()==1&&code[0].type==BlockType::FencedCode,"Pipe syntax inside code fences stays literal");
        D2DRenderer renderer;renderer.UpdateLayout(blocks,380);
        auto header=renderer.GetBlock(1),row=renderer.GetBlock(2);DWRITE_TEXT_METRICS metrics={};
        bool fits=row&&row->cells.size()==3;for(auto& cell:row->cells){if(cell.layout){cell.layout->GetMetrics(&metrics);fits=fits&&metrics.height+15.9f<=row->bounds.bottom-row->bounds.top;}}
        test.check(header&&header->tableHeader&&fits&&row->cells[0].layout->GetTextAlignment()==DWRITE_TEXT_ALIGNMENT_TRAILING,"Native table cells wrap within row bounds and retain alignment");
        auto pages=PaginateDocument(renderer,160);bool contiguous=!pages.empty();float end=0;
        for(auto page:pages){contiguous=contiguous&&page.top==end&&page.bottom>page.top;end=page.bottom;}
        test.check(contiguous&&end==renderer.GetBlock(renderer.GetBlockCount()-1)->bounds.bottom,"Table pagination covers all document rows");
        WString tall=L"| A | B |\n|---|---|\n| ";
        for(int j=0;j<400;++j)tall.append(L"word ");
        tall.append(L"| short |\n");
        auto tallBlocks=MarkdownParser::Parse(tall.c_str(),tall.length());
        renderer.UpdateLayout(tallBlocks,380);
        auto tallPages=PaginateDocument(renderer,160);
        auto tallRow=renderer.GetBlock(1);
        test.check(tallPages.size()>2 && tallRow && tallPages[0].bottom>tallRow->bounds.top+8 &&
            tallPages[tallPages.size()-1].bottom==tallRow->bounds.bottom,
            "Oversized first table row starts on page one and spans all pages");
        HICON icon=(HICON)LoadImageW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1),IMAGE_ICON,16,16,LR_SHARED);
        test.check(icon!=nullptr,"Application icon is embedded and available at small sizes");
    }
    {
        test.check(!IsEnglish(Language::System,0x0804)&&!IsEnglish(Language::System,0x0404)&&!IsEnglish(Language::System,0x0c04),"Chinese system UI locales select Chinese");
        test.check(IsEnglish(Language::System,0x0409)&&IsEnglish(Language::System,0x0411)&&IsEnglish(Language::English,0x0804)&&!IsEnglish(Language::Chinese,0x0409),"Other UI locales use English and explicit choices override system");
        wchar_t temp[MAX_PATH]={},folder[MAX_PATH]={};GetTempPathW(MAX_PATH,temp);
        bool owned=GetTempFileNameW(temp,L"tln",0,folder)&&DeleteFileW(folder)&&CreateDirectoryW(folder,nullptr);
        test.check(owned,"Disposable language settings directory");
        if(owned){
            WString ini(folder);ini.append(L"\\setting.ini");
            WString executable(folder);executable.append(L"\\TinyMarkdownReader.exe");
            WString fallback(folder);fallback.append(L"\\TinyMarkdownReader\\setting.ini");
            test.check(ReadLanguage(ini.c_str())==Language::System&&ChooseSettingsPath(executable.c_str(),folder).equals(fallback),"Missing INI follows system and selects per-user path");
            bool preserved=WritePrivateProfileStringW(L"Other",L"Keep",L"unchanged",ini.c_str())!=FALSE;
            Language languages[]={Language::System,Language::Chinese,Language::English};for(Language language:languages){
                preserved=WriteLanguage(ini.c_str(),language)&&ReadLanguage(ini.c_str())==language&&preserved;
            }
            wchar_t keep[32]={};GetPrivateProfileStringW(L"Other",L"Keep",L"",keep,32,ini.c_str());
            test.check(preserved&&wcscmp(keep,L"unchanged")==0,"Language INI round trips preserve unrelated settings");
            test.check(ChooseSettingsPath(executable.c_str(),folder).equals(ini),"Existing adjacent INI selects portable settings");
            WritePrivateProfileStringW(L"General",L"Language",L"invalid",ini.c_str());
            test.check(ReadLanguage(ini.c_str())==Language::System,"Invalid language setting falls back to system");
            WString invalid(ini);invalid.append(L"\\blocked.ini");
            test.check(!WriteLanguage(invalid.c_str(),Language::English)&&!WriteLanguage(nullptr,Language::English),"Settings write failures are reported");
            WritePrivateProfileStringW(nullptr,nullptr,nullptr,ini.c_str());
            test.check(DeleteFileW(ini.c_str())&&RemoveDirectoryW(folder),"Disposable language settings are removed");
        }
    }
    {
        wchar_t path[160];wsprintfW(path,L"Software\\TinyMarkdownReader.Tests\\%u-%u",GetCurrentProcessId(),GetTickCount());
        HKEY root=nullptr;DWORD disposition=0;
        LSTATUS created=RegCreateKeyExW(HKEY_CURRENT_USER,path,0,nullptr,REG_OPTION_NON_VOLATILE,KEY_ALL_ACCESS,nullptr,&root,&disposition);
        bool owned=created==ERROR_SUCCESS&&disposition==REG_CREATED_NEW_KEY;
        test.check(owned,"Disposable association registry fixture");
        if(owned){
            auto read=[&](const wchar_t* key,const wchar_t* name,const wchar_t* expected){wchar_t value[512]={};DWORD bytes=sizeof(value);return RegGetValueW(root,key,name,RRF_RT_REG_SZ,nullptr,value,&bytes)==ERROR_SUCCESS&&wcscmp(value,expected)==0;};
            HKEY choice=nullptr;RegCreateKeyExW(root,L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\FileExts\\.md\\UserChoice",0,nullptr,REG_OPTION_NON_VOLATILE,KEY_SET_VALUE,nullptr,&choice,nullptr);
            const wchar_t old[]=L"Existing.Markdown";if(choice){RegSetValueExW(choice,L"ProgId",0,REG_SZ,(const BYTE*)old,sizeof(old));RegCloseKey(choice);}
            HKEY extension=nullptr;RegCreateKeyExW(root,L"Software\\Classes\\.md",0,nullptr,REG_OPTION_NON_VOLATILE,KEY_SET_VALUE,nullptr,&extension,nullptr);
            if(extension){RegSetValueExW(extension,nullptr,0,REG_SZ,(const BYTE*)old,sizeof(old));RegCloseKey(extension);}
            bool okay=RegisterMarkdownFileType(root,L"C:\\Tiny Folder\\TinyMarkdownReader.exe")==ERROR_SUCCESS;
            test.check(okay&&read(L"Software\\Classes\\TinyMarkdownReader.Markdown\\shell\\open\\command",nullptr,L"\"C:\\Tiny Folder\\TinyMarkdownReader.exe\" \"%1\""),"Association command quotes executable and document paths");
            test.check(read(L"Software\\TinyMarkdownReader\\Capabilities\\FileAssociations",L".md",L"TinyMarkdownReader.Markdown")&&read(L"Software\\RegisteredApplications",L"Tiny Markdown Reader",L"Software\\TinyMarkdownReader\\Capabilities"),"Association advertises the registered Markdown capability");
            test.check(read(L"Software\\Classes\\Applications\\TinyMarkdownReader.exe",L"FriendlyAppName",L"Tiny Markdown Reader")&&read(L"Software\\Classes\\Applications\\TinyMarkdownReader.exe\\shell\\open\\command",nullptr,L"\"C:\\Tiny Folder\\TinyMarkdownReader.exe\" \"%1\"")&&read(L"Software\\Classes\\Applications\\TinyMarkdownReader.exe\\SupportedTypes",L".md",L""),"Executable is advertised to the Open With picker with Markdown support");
            test.check(read(L"Software\\Classes\\.md",nullptr,old)&&read(L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\FileExts\\.md\\UserChoice",L"ProgId",old),"Registration preserves existing defaults and protected user choice");
            test.check(RegisterMarkdownFileType(root,L"D:\\Portable\\TinyMarkdownReader.exe")==ERROR_SUCCESS&&read(L"Software\\Classes\\TinyMarkdownReader.Markdown\\shell\\open\\command",nullptr,L"\"D:\\Portable\\TinyMarkdownReader.exe\" \"%1\""),"Repeated registration refreshes the portable executable path");
            test.check(read(L"Software\\Classes\\Applications\\TinyMarkdownReader.exe\\shell\\open\\command",nullptr,L"\"D:\\Portable\\TinyMarkdownReader.exe\" \"%1\"")&&RegisterMarkdownFileType(root,L"D:\\Portable\\Tiny Renamed.exe")==ERROR_SUCCESS&&read(L"Software\\Classes\\Applications\\Tiny Renamed.exe\\shell\\open\\command",nullptr,L"\"D:\\Portable\\Tiny Renamed.exe\" \"%1\""),"Open With registration refreshes moved paths and supports renamed executables");
            test.check(RegisterMarkdownFileType(root,L"bad\"path.exe")==ERROR_INVALID_NAME&&RegisterMarkdownFileType(root,nullptr)==ERROR_INVALID_PARAMETER,"Invalid association paths are rejected before registry writes");
            LSTATUS removed=RegDeleteTreeW(root,nullptr);RegCloseKey(root);root=nullptr;
            test.check(removed==ERROR_SUCCESS&&RegDeleteKeyW(HKEY_CURRENT_USER,path)==ERROR_SUCCESS,"Disposable association registration is removed");
        }
        if(root)RegCloseKey(root);
    }
    const wchar_t* unicode = L"Hello 中文 \xD83D\xDE00\nnext";
    EncodingType encodings[] = {EncodingType::UTF8,EncodingType::UTF16LE,EncodingType::UTF16BE,EncodingType::UTF32LE,EncodingType::UTF32BE};
    for (auto encoding : encodings) {
        uint8_t* bytes = nullptr; size_t size = 0;
        bool encoded = EncodeDocument(unicode,wcslen(unicode),encoding,true,NewlineType::LF,&bytes,&size);
        test.check(encoded && DecodeBytes(bytes,size,doc,error) && doc.text.equals(unicode) && doc.encoding==encoding && doc.hasBOM,"Unicode BOM scalar round trip");
        MemFree(bytes);
    }
    const uint8_t badUtf8[] = {0xed,0xa0,0x80};
    test.check(!DecodeBytes(badUtf8,sizeof(badUtf8),doc,error),"Reject UTF8 surrogate encoding");
    const uint8_t overlong2[]={0xc0,0xaf},overlong3[]={0xe0,0x80,0xaf},tooHigh[]={0xf4,0x90,0x80,0x80},partial[]={0xf0,0x9f,0x98},continuation[]={0x80};
    test.check(!DecodeBytes(overlong2,sizeof(overlong2),doc,error)&&!DecodeBytes(overlong3,sizeof(overlong3),doc,error),"Native UTF8 conversion rejects overlong encodings");
    test.check(!DecodeBytes(tooHigh,sizeof(tooHigh),doc,error)&&!DecodeBytes(partial,sizeof(partial),doc,error)&&!DecodeBytes(continuation,sizeof(continuation),doc,error),"Native UTF8 conversion rejects invalid scalars and truncated sequences");
    test.check(!DecodeBytes(nullptr,1,doc,error)&&!DecodeBytes(badUtf8,(size_t)0x80000000,doc,error),"Unicode decoder rejects invalid and oversized input before reading");
    const uint8_t invalid32le[]={0xff,0xfe,0,0,0,0,0x11,0},invalid32be[]={0,0,0xfe,0xff,0,0x11,0,0};
    test.check(!DecodeBytes(invalid32le,sizeof(invalid32le),doc,error)&&!DecodeBytes(invalid32be,sizeof(invalid32be),doc,error),"Both UTF32 byte orders reject values above Unicode range");
    const uint8_t truncated[] = {0xff,0xfe,0x61};
    test.check(!DecodeBytes(truncated,sizeof(truncated),doc,error),"Reject odd UTF16 byte count");
    const uint8_t nul[] = {'a',0,'b'};
    test.check(!DecodeBytes(nul,sizeof(nul),doc,error),"Reject embedded NUL before RichEdit");
    wchar_t surrogate[] = {0xd800}; uint8_t* bytes=nullptr; size_t size=0;
    test.check(!EncodeDocument(surrogate,1,EncodingType::UTF8,false,NewlineType::LF,&bytes,&size),"Reject unpaired surrogate on save");
    test.check(!EncodeDocument(nullptr,1,EncodingType::UTF32LE,false,NewlineType::LF,&bytes,&size)&&!bytes&&!size&&!EncodeDocument(L"x",(size_t)0x80000000,EncodingType::UTF8,false,NewlineType::LF,&bytes,&size)&&!bytes&&!size,"Encoder rejects null and oversized input without returning partial output");
    test.check(DecodeBytes(nullptr,0,doc,error) && doc.text.empty(),"Empty file");
    for(auto encoding:encodings)for(int crlf=0;crlf<2;++crlf)for(int bom=0;bom<2;++bom)for(int mixed=0;mixed<2;++mixed){
        const wchar_t* expected=crlf?L"A\r\nB\r\nC\r\n\xD83D\xDE00":L"A\nB\nC\n\xD83D\xDE00";
        const wchar_t* input=mixed?L"A\rB\nC\r\n\xD83D\xDE00":expected;
        uint8_t* output=nullptr;size_t length=0;auto newline=crlf?NewlineType::CRLF:NewlineType::LF;
        bool okay=EncodeDocument(input,wcslen(input),encoding,bom,newline,&output,&length);
        // DecodeBytes deliberately requires BOMs for UTF16/32; validate no-BOM output by supplying the known BOM.
        uint8_t* marker=nullptr;size_t markerSize=0;EncodeDocument(nullptr,0,encoding,true,newline,&marker,&markerSize);
        Vector<uint8_t> withBom;if(!bom)for(size_t i=0;i<markerSize;++i)withBom.push_back(marker[i]);
        for(size_t i=0;i<length;++i)withBom.push_back(output[i]);
        okay=okay&&DecodeBytes(withBom.data(),withBom.size(),doc,error)&&doc.text.equals(expected)&&doc.encoding==encoding;
        if(encoding==EncodingType::UTF32LE||encoding==EncodingType::UTF32BE){
            const uint8_t little[]={0,0xf6,1,0},big[]={0,1,0xf6,0};
            okay=okay&&length==(wcslen(expected)-1)*4+(bom?4:0)&&memcmp(output+length-4,encoding==EncodingType::UTF32LE?little:big,4)==0;
        }
        test.check(okay,"All encodings preserve exact newline, BOM and supplementary scalar output");MemFree(marker);MemFree(output);
    }
    {
        auto blocks=MarkdownParser::Parse(L"first\nsecond",12);
        test.check(blocks.size()==1 && blocks[0].type==BlockType::Paragraph,"Soft breaks remain one paragraph");
        WString brackets;for(int i=0;i<16000;++i)brackets.append(L'[');
        auto literal=MarkdownParser::ParseInlines(brackets.c_str(),brackets.length(),7);
        test.check(literal.size()==1&&literal[0].type==InlineType::Text&&literal[0].text.equals(brackets)&&literal[0].span.start==7&&literal[0].span.end==16007,"Unclosed links remain one lossless text span");
        const wchar_t* links=L"[bad] [yes](ok) [missing](url\n[next](fine)";
        auto recovered=MarkdownParser::ParseInlines(links,wcslen(links),0);size_t linkCount=0;bool yes=false,next=false;
        for(const auto& item:recovered)if(item.type==InlineType::Link){++linkCount;yes=yes||item.text.equals(L"yes");next=next||item.text.equals(L"next");}
        test.check(linkCount==2&&yes&&next,"Failed link scans preserve later links and recover at newlines");
        const wchar_t* mixed=L"[oops **bold** $x$ `code`";auto formatted=MarkdownParser::ParseInlines(mixed,wcslen(mixed),0);
        bool bold=false,literalDollars=false,codeSpan=false;for(const auto& item:formatted){bold|=item.type==InlineType::Bold;literalDollars|=item.type==InlineType::Text&&item.text.equals(L" $x$ ");codeSpan|=item.type==InlineType::Code;}
        test.check(bold&&literalDollars&&codeSpan,"Failed link lookahead preserves other inline syntax");
        const wchar_t* fenced=L"````cpp\n```\nvalue\n````\n# Heading";
        auto code=MarkdownParser::Parse(fenced,wcslen(fenced));
        test.check(code.size()==2 && code[0].type==BlockType::FencedCode && code[0].codeLines.size()==2 && code[1].type==BlockType::Heading,"Fence length and following heading");
        const wchar_t* tilde=L"~~~\n$$\n~~~";
        auto t=MarkdownParser::Parse(tilde,wcslen(tilde));
        test.check(t.size()==1 && t[0].type==BlockType::FencedCode && t[0].codeLines[0].equals(L"$$"),"Math delimiter inside tilde fence");
        const wchar_t* oldSyntax=L"$$\n\\ce{H2O}\n$$\n# Heading";
        auto oldBlocks=MarkdownParser::Parse(oldSyntax,wcslen(oldSyntax));
        test.check(oldBlocks.size()==2&&oldBlocks[0].type==BlockType::Paragraph&&
            oldBlocks[0].inlines[0].text.equals(L"$$\n\\ce{H2O}\n$$")&&oldBlocks[1].type==BlockType::Heading,
            "Former formula syntax is text and does not absorb Markdown headings");
    }
    {
        D2DRenderer renderer;
        renderer.Resize(300,80);
        // Layout creates only device-independent DWrite resources; no visible window/GPU needed.
        WString chinese; for(int i=0;i<100;++i)chinese.append(L'中');
        auto blocks=MarkdownParser::Parse(chinese.c_str(),chinese.length());
        renderer.UpdateLayout(blocks,300);
        const RenderBlock* block=renderer.GetBlock(0); DWRITE_TEXT_METRICS metrics={};
        if(block && block->textLayout)block->textLayout->GetMetrics(&metrics);
        test.check(block && block->textLayout && metrics.height>40 && metrics.width<=240,"DirectWrite wraps long CJK paragraph");
        renderer.SetScrollY(30); float before=renderer.GetScrollY();renderer.UpdateLayout(blocks,300);
        test.check(renderer.GetScrollY()==before,"Relayout preserves scroll offset");
        renderer.UpdateLayout(blocks,1920);
        block=renderer.GetBlock(0);
        float viewport=1920.0f/renderer.GetDpiScale();
        test.check(block && block->bounds.right<=viewport && block->bounds.right-block->bounds.left<=740.01f && block->bounds.left>=0,"Wide-screen layout is centered and fits DPI-scaled viewport");
        WString longText;for(int i=0;i<3000;++i)longText.append(L'中');
        blocks=MarkdownParser::Parse(longText.c_str(),longText.length());renderer.UpdateLayout(blocks,400);
        auto pages=PaginateDocument(renderer,150);bool contiguous=pages.size()>1;
        float previous=0;for(const auto& page:pages){contiguous=contiguous&&page.top==previous&&page.bottom>page.top&&page.bottom-page.top<=150.01f;previous=page.bottom;}
        test.check(contiguous&&previous==renderer.GetBlock(renderer.GetBlockCount()-1)->bounds.bottom,"Print pagination covers text without gaps or overlap");
        block=renderer.GetBlock(0);UINT32 lineCount=0;block->textLayout->GetLineMetrics(nullptr,0,&lineCount);
        Vector<DWRITE_LINE_METRICS> lines;lines.resize(lineCount);block->textLayout->GetLineMetrics(lines.data(),lineCount,&lineCount);
        bool aligned=true;for(size_t i=0;i+1<pages.size();++i){float y=block->bounds.top;bool found=false;for(const auto& line:lines){y+=line.height;if(y-pages[i].bottom<0.01f&&pages[i].bottom-y<0.01f)found=true;}aligned=aligned&&found;}
        test.check(aligned,"Print page breaks preserve complete text lines");
        const wchar_t* codeText=L"```cpp\nfirst\n\nthird\n```";blocks=MarkdownParser::Parse(codeText,wcslen(codeText));renderer.UpdateLayout(blocks,500);block=renderer.GetBlock(0);
        test.check(block&&block->codeText.equals(L"first\n\nthird")&&block->lineOffsets.size()==3&&block->lineOffsets[1]==6&&block->lineOffsets[2]==7,"Code block stores text once and preserves blank line offsets");
        auto codePages=PaginateDocument(renderer,65);bool codeAligned=codePages.size()>1;
        for(size_t i=0;i+1<codePages.size();++i){float lines=(codePages[i].bottom-block->bounds.top-10)/20;codeAligned=codeAligned&&lines==(int)lines;}
        test.check(codeAligned,"Code pagination respects content padding and complete lines");
    }
    {
        const wchar_t* source = L"# 中文\n\none **two** [three](https://example.org)\n\n"
            L"| A | B |\n| --- | --- |\n| | C |\n\n"
            L"1. List\n\n"
            L"```\nfirst\n\nthird\n```";
        auto blocks = MarkdownParser::Parse(source, wcslen(source));
        D2DRenderer renderer;
        renderer.Resize(600, 100);
        renderer.UpdateLayout(blocks, 600);
        renderer.SelectAll();
        test.check(renderer.SelectedText().equals(L"中文\r\none two three\r\nA\tB\r\n\tC\r\n1. List\r\nfirst\r\n\r\nthird"),
            "Select All copies rendered Markdown, table columns and code line breaks");

        const auto* body = renderer.GetBlock(1);
        const auto* table = renderer.GetBlock(2);
        renderer.SetScrollY(body->bounds.top-5);
        const float scroll = renderer.GetScrollY();
        const float dpi = renderer.GetDpiScale();
        const auto& secondCell = table->cells[1];
        size_t from = renderer.HitTestText((int)((body->bounds.left-1)*dpi), (int)((body->bounds.top+10-scroll)*dpi));
        size_t to = renderer.HitTestText((int)((secondCell.x+secondCell.width-2)*dpi), (int)((table->bounds.top+15-scroll)*dpi));
        renderer.SetSelection(to, from);
        test.check(renderer.SelectedText().equals(L"one two three\r\nA\tB"),
            "Reverse mouse selection uses scrolled DirectWrite coordinates across blocks and cells");
        renderer.UpdateLayout(blocks, 450);
        test.check(renderer.SelectedText().equals(L"one two three\r\nA\tB"),"Width changes preserve the selected text");
        const auto* code = renderer.GetBlock(renderer.GetBlockCount()-1);
        renderer.SetScrollY(code->bounds.top);
        const float codeOffset = code->bounds.top-renderer.GetScrollY();
        size_t codeStart = renderer.HitTestText((int)((code->bounds.left+12)*dpi), (int)((codeOffset+32)*dpi));
        size_t codeEnd = renderer.HitTestText((int)((code->bounds.right-2)*dpi), (int)((codeOffset+53)*dpi));
        renderer.SetSelection(codeStart, codeEnd);
        test.check(renderer.SelectedText().equals(L"\r\nthird"),"Mouse selection across a blank code line preserves the line break");
        renderer.SetSelection(0,0);
        test.check(!renderer.HasSelection() && renderer.SelectedText().empty(),"Cleared selections have no clipboard text");
    }
    {
        HMODULE richEdit=LoadLibraryExW(L"Msftedit.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        HWND editor=CreateWindowExW(0,MSFTEDIT_CLASS,L"",WS_POPUP|ES_MULTILINE,0,0,600,500,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        test.check(richEdit&&editor,"Native visual editor is available");
        if(editor){
            const wchar_t* sample=L"# Heading\r\n\r\nplain\r\nnext\r\n\r\n**bold** *italic* [label](https://example.org/a)\r\n\r\n$$\\frac{a}{b}$$";
            SetEditorText(editor,sample);
            SendMessageW(editor,EM_EMPTYUNDOBUFFER,0,0);SendMessageW(editor,EM_SETMODIFY,FALSE,0);
            WString original=EditorText(editor);
            bool styled=StyleMarkdownEditor(editor,true);
            test.check(styled&&EditorText(editor).equals(original)&&!SendMessageW(editor,EM_GETMODIFY,0,0),"Visual styling preserves Markdown and saved state");
            test.check(EditorText(editor,GT_USECRLF|GT_NOHIDDENTEXT).equals(L"Heading\r\n\r\nplain\r\nnext\r\n\r\nbold italic label\r\n\r\n$$\\frac{a}{b}$$"),"Visual editor hides only supported Markdown delimiters");
            auto select=[&](const wchar_t* token){FINDTEXTEXW find={};find.chrg={0,-1};find.lpstrText=const_cast<wchar_t*>(token);bool found=SendMessageW(editor,EM_FINDTEXTEXW,FR_DOWN,(LPARAM)&find)>=0;if(found)SendMessageW(editor,EM_EXSETSEL,0,(LPARAM)&find.chrgText);return found;};
            select(L"bold");CHARFORMAT2W format={};format.cbSize=sizeof(format);SendMessageW(editor,EM_GETCHARFORMAT,SCF_SELECTION,(LPARAM)&format);
            test.check((format.dwEffects&CFE_BOLD)&&!(format.dwEffects&CFE_HIDDEN),"Visual bold text has native bold formatting");
            select(L"plain");FormatMarkdownSelection(editor,ID_INSERT_BOLD);bool changed=select(L"**plain**");StyleMarkdownEditor(editor,true);
            StyleMarkdownEditor(editor,false);StyleMarkdownEditor(editor,true);SendMessageW(editor,EM_UNDO,0,0);
            test.check(changed&&EditorText(editor).equals(original),"Style switching preserves the text undo history");
            SendMessageW(editor,EM_REDO,0,0);select(L"plain");FormatMarkdownSelection(editor,ID_INSERT_BOLD);
            test.check(EditorText(editor).equals(original),"Bold command toggles an existing Markdown span off");
            select(L"plain\rnext");FormatMarkdownSelection(editor,ID_INSERT_H2);
            test.check(select(L"## plain\r## next"),"Heading command formats every selected paragraph");
            select(L"plain");test.check(GetEditorSelectionState(editor).heading==2,"Toolbar paragraph state follows the Markdown heading");
            FormatMarkdownParagraph(editor,6);test.check(GetEditorSelectionState(editor).heading==6,"Paragraph dropdown supports heading six");
            FormatMarkdownParagraph(editor,0);test.check(GetEditorSelectionState(editor).heading==0,"Paragraph dropdown restores body text");
            select(L"bold");test.check(GetEditorSelectionState(editor).bold&&!GetEditorSelectionState(editor).italic,"Toolbar detects bold selection without querying the whole document");
            select(L"italic");test.check(GetEditorSelectionState(editor).italic,"Toolbar detects italic selection");
            test.check(EditorText(editor,GT_SELECTION|GT_USECRLF).equals(L"italic"),"Selection snapshot contains only the selected Unicode text");
            SetEditorText(editor,L"  ## indented\r\nnext");SendMessageW(editor,EM_SETSEL,5,8);FormatMarkdownParagraph(editor,3);
            test.check(EditorText(editor).equals(L"### indented\r\nnext"),"Heading replacement handles the allowed three-space indentation");
            SetEditorText(editor,L"abc\r\ndef");SendMessageW(editor,EM_SETSEL,0,0);
            test.check(!PasteFits(editor,L"\r\n",9) && PasteFits(editor,L"\n",10),
                "Oversized paste is rejected before altering the selection");
            SendMessageW(editor,EM_SETSEL,0,4);
            test.check(PasteFits(editor,L"ABCD\n",9) && !PasteFits(editor,L"ABCDE\n",9),
                "Paste capacity credits selected CRLF characters");
            test.check(!SetEditorText(editor,L"abc\ndef\n",9) && EditorText(editor).equals(L"abc\r\ndef"),
                "Load preflight preserves prior document on overflow");
            const wchar_t* literal=L"{\\rtf1 literal Markdown}";SetEditorText(editor,literal);
            test.check(EditorText(editor).equals(literal),"RichEdit loads RTF-looking source as literal Unicode text");
            WString link;test.check(BuildMarkdownLink(L"链接",L" https://example.org/a (b) ",link)&&link.equals(L"[链接](https://example.org/a%20%28b%29)"),"Hyperlink command escapes URL delimiters");
            test.check(!BuildMarkdownLink(L"label",L"\r\n",link)&&!BuildMarkdownLink(L"[label]",L"https://example.org",link),"Hyperlink command rejects malformed Markdown input");
            DestroyWindow(editor);
        }
        if(richEdit)FreeLibrary(richEdit);
    }
    {
        wchar_t temp[512], suffix[96]; GetTempPathW(512,temp);
        wsprintfW(suffix,L"mdreader-tests-%u-%u",GetCurrentProcessId(),GetTickCount());
        WString dir(temp);dir.append(suffix);
        bool created=CreateDirectoryW(dir.c_str(),nullptr)!=FALSE;
        test.check(created,"Disposable test directory");
        if(created){
            WString path(dir);path.append(L"\\document.md");DocumentData saved;saved.text=L"original\n中文";saved.newline=NewlineType::LF;
            bool conflict=false;
            test.check(TransactionalSaveFile(path.c_str(),saved,&conflict,error),"Transactional create");
            DocumentData loaded;test.check(ReadAndDecodeFile(path.c_str(),loaded,error)&&loaded.text.equals(saved.text),"Saved content readback");
            loaded.text=L"updated";
            test.check(TransactionalSaveFile(path.c_str(),loaded,&conflict,error),"Transactional replace");
            DocumentData current;ReadAndDecodeFile(path.c_str(),current,error);
            HANDLE lock=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
            loaded=current;loaded.text=L"should not overwrite locked file";
            bool failed=!TransactionalSaveFile(path.c_str(),loaded,nullptr,error);
            if(lock!=INVALID_HANDLE_VALUE)CloseHandle(lock);
            DocumentData after;bool read=ReadAndDecodeFile(path.c_str(),after,error);
            test.check(failed && read && after.text.equals(current.text),"Failed replacement preserves original");
            HANDLE change=CreateFileW(path.c_str(),FILE_WRITE_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
            ULARGE_INTEGER time;time.LowPart=current.stamp.modified.dwLowDateTime;time.HighPart=current.stamp.modified.dwHighDateTime;time.QuadPart+=10000000;
            FILETIME changed={time.LowPart,time.HighPart};bool stamped=change!=INVALID_HANDLE_VALUE && SetFileTime(change,nullptr,nullptr,&changed);
            if(change!=INVALID_HANDLE_VALUE)CloseHandle(change);
            test.check(stamped && !TransactionalSaveFile(path.c_str(),current,&conflict,error) && conflict,"External edit conflict blocks overwrite");
            ReadAndDecodeFile(path.c_str(),current,error);
            WString alias(dir);alias.append(L"\\alias.md");
            bool hardLink=CreateHardLinkW(alias.c_str(),path.c_str(),nullptr)!=FALSE;
            if(hardLink){
                test.check(SamePath(path.c_str(),alias.c_str())&&
                    ExportMarkdownPdf(current.text,alias.c_str(),L"test",error,path.c_str())==E_ACCESSDENIED,
                    "Hard link alias of source cannot be a PDF target");
                DeleteFileW(alias.c_str());
            }
            Vector<WString> open;open.push_back(path);
            test.check(ExportMarkdownPdf(current.text,path.c_str(),L"test",error,nullptr,nullptr,&open)==E_ACCESSDENIED,
                "PDF target in another open tab is protected");
            test.check(ExportMarkdownPdf(current.text,path.c_str(),L"test",error,path.c_str())==E_ACCESSDENIED,
                "PDF target cannot equal source");
            beforeSaveCommit=[](const wchar_t* target){
                HANDLE f=CreateFileW(target,GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,0,nullptr);
                if(f!=INVALID_HANDLE_VALUE){DWORD written;WriteFile(f,"external",8,&written,nullptr);CloseHandle(f);}
            };
            current.text=L"do not write";
            test.check(!TransactionalSaveFile(path.c_str(),current,&conflict,error)&&conflict&&
                ReadAndDecodeFile(path.c_str(),after,error)&&after.text.equals(L"external"),
                "Mid-save changes preserve the external version");
            beforeSaveCommit=[](const wchar_t* target){
                WString other(target);other.append(L".other");
                HANDLE f=CreateFileW(other.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,0,nullptr);
                if(f!=INVALID_HANDLE_VALUE){
                    FileStamp state;ReadStamp(target,state);DWORD count;WriteFile(f,"replaced",8,&count,nullptr);
                    SetFileTime(f,nullptr,nullptr,&state.modified);CloseHandle(f);
                    MoveFileExW(other.c_str(),target,MOVEFILE_REPLACE_EXISTING);
                }
            };
            test.check(!TransactionalSaveFile(path.c_str(),after,&conflict,error)&&conflict&&
                ReadAndDecodeFile(path.c_str(),current,error)&&current.text.equals(L"replaced"),
                "Replacement with equal length and timestamp is detected by file identity");
            beforeSaveCommit=[](const wchar_t* target){DeleteFileW(target);};
            test.check(!TransactionalSaveFile(path.c_str(),current,&conflict,error)&&conflict&&
                GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES,"Mid-save deletion is not silently recreated");
            beforeSaveCommit=nullptr;
            test.check(!TransactionalSaveFile(path.c_str(),current,&conflict,error)&&conflict,"Missing original requires confirmation");
            current.stamp={};
            test.check(TransactionalSaveFile(path.c_str(),current,nullptr,error)&&TransactionalSaveFile(path.c_str(),current,nullptr,error),
                "Two successive commits use the post-save identity");
            beforeSaveCommit=[](const wchar_t* target){DeleteFileW(target);CreateDirectoryW(target,nullptr);};
            test.check(!TransactionalSaveFile(path.c_str(),current,&conflict,error)&&!conflict&&
                RemoveDirectoryW(path.c_str()),"Unverifiable destination cancels the commit");
            beforeSaveCommit=nullptr;
            HANDLE invalid=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,CREATE_NEW,0,nullptr);
            if(invalid!=INVALID_HANDLE_VALUE){
                char sample[96]="%PDF-1.7\n1 0 obj << /Type /XRef >>\nstream\nendstream\nendobj\nstartxref\n9\n%%EOF\n";
                DWORD count;WriteFile(invalid,sample,sizeof(sample),&count,nullptr);
                PdfLayout pdf;pdf.links.push_back(RenderLink());
                test.check(!AppendPdfLinks(invalid,pdf)&&GetFileSize(invalid,nullptr)==sizeof(sample),
                    "Unsupported driver xref format is rejected without appending bytes");
                CloseHandle(invalid);
            }else test.check(false,"Create unsupported PDF fixture");
            DeleteFileW(path.c_str());RemoveDirectoryW(dir.c_str());
        }
    }
    if(reportPath)CloseHandle(test.file);
    return test.failures ? 1 : 0;
}
