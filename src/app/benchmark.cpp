#ifdef MDREADER_TESTS
#include "main_window.h"
#include "editor.h"
#include "../reader/d2d_renderer.h"
#include "../core/memory.h"
#include "../io/file_io.h"
#include "../reader/printing.h"
#include <d2d1helper.h>
#include <psapi.h>

int ProfileMarkdownFile(const wchar_t* path,const wchar_t* reportPath,bool wholeWindow){
    HANDLE report=CreateFileW(reportPath,GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(report==INVALID_HANDLE_VALUE)return 2;
    LARGE_INTEGER frequency,start;QueryPerformanceFrequency(&frequency);QueryPerformanceCounter(&start);
    auto stage=[&](const char* name){
        LARGE_INTEGER now;QueryPerformanceCounter(&now);PROCESS_MEMORY_COUNTERS_EX memory={};memory.cb=sizeof(memory);
        using MemoryInfo=BOOL(WINAPI*)(HANDLE,PROCESS_MEMORY_COUNTERS*,DWORD);
        auto getMemory=(MemoryInfo)(void*)GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"K32GetProcessMemoryInfo");
        if(getMemory)getMemory(GetCurrentProcess(),(PROCESS_MEMORY_COUNTERS*)&memory,sizeof(memory));
        char line[192];int count=wsprintfA(line,"%s_ms=%u private_kib=%u working_kib=%u\r\n",name,(UINT)((now.QuadPart-start.QuadPart)*1000/frequency.QuadPart),(UINT)(memory.PrivateUsage/1024),(UINT)(memory.WorkingSetSize/1024));
        DWORD written;WriteFile(report,line,count,&written,nullptr);FlushFileBuffers(report);QueryPerformanceCounter(&start);
    };
    stage("startup");
    if(wholeWindow){
        MainWindow window;bool okay=window.Create(SW_HIDE);stage("window_init");
        if(okay)okay=window.OpenFileDirect(path);stage("open_file");
        window.Teardown();CloseHandle(report);return okay?0:1;
    }
    DocumentData document;WString error;
    if(!ReadAndDecodeFile(path,document,error)){CloseHandle(report);return 1;}stage("read_decode");
    auto blocks=MarkdownParser::Parse(document.text.c_str(),document.text.length());stage("parse");
    HWND host=CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,1000,700,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    HMODULE rich=LoadLibraryExW(L"Msftedit.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    HWND editor=CreateWindowExW(0,MSFTEDIT_CLASS,L"",WS_CHILD|ES_MULTILINE,0,0,900,650,host,nullptr,GetModuleHandleW(nullptr),nullptr);
    bool okay=editor&&SetEditorText(editor,document.text.c_str());stage("editor_load");
    {D2DRenderer renderer;okay=okay&&renderer.Initialize(host);stage("renderer_init");
        if(okay){renderer.Resize(1000,700);renderer.UpdateLayout(blocks,1000,path);stage("layout");renderer.Render(host);stage("first_paint");okay=SUCCEEDED(renderer.GetLastDrawResult());
            UINT local=0,found=0;
            for(auto& link:renderer.Links())if(link.target==InlineItem::Local){
                ++local;WString resolved;
                if(!link.boxes.empty() && LocalDocumentLink(link.url.view(),&resolved,path) &&
                   GetFileAttributesW(resolved.c_str())!=INVALID_FILE_ATTRIBUTES)++found;
            }
            char summary[100];DWORD written;
            int len=wsprintfA(summary,"local_links=%u local_files_with_boxes=%u\r\n",local,found);
            WriteFile(report,summary,len,&written,nullptr);}
    }
    if(editor)DestroyWindow(editor);if(host)DestroyWindow(host);if(rich)FreeLibrary(rich);CloseHandle(report);return okay?0:1;
}

template<class F> DWORD MedianMicros(F operation,int repetitions){
    LARGE_INTEGER frequency;QueryPerformanceFrequency(&frequency);DWORD samples[7];
    operation();
    for(int i=0;i<7;++i){LARGE_INTEGER start,end;QueryPerformanceCounter(&start);for(int j=0;j<repetitions;++j)operation();QueryPerformanceCounter(&end);samples[i]=(DWORD)((end.QuadPart-start.QuadPart)*1000000/frequency.QuadPart/repetitions);}
    for(int i=1;i<7;++i)for(int j=i;j>0&&samples[j]<samples[j-1];--j){DWORD value=samples[j];samples[j]=samples[j-1];samples[j-1]=value;}
    return samples[3];
}
int RunNativeBenchmarks(const wchar_t* reportPath){
    if(!reportPath)return 2;
    HANDLE report=CreateFileW(reportPath,GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);if(report==INVALID_HANDLE_VALUE)return 1;
    auto metric=[&](const char* name,DWORD value){char line[160];int count=wsprintfA(line,"%s=%u\r\n",name,value);DWORD written;WriteFile(report,line,count,&written,nullptr);};
    WString prose;for(int i=0;i<1500;++i)prose.append(L"原生 Markdown **bold** paragraph with enough text for wrapping.\n\n");
    metric("parse_prose_us",MedianMicros([&](){auto blocks=MarkdownParser::Parse(prose.c_str(),prose.length());},5));
    WString unclosed;for(int i=0;i<16000;++i)unclosed.append(L'[');
    metric("parse_unclosed_links_us",MedianMicros([&](){auto items=MarkdownParser::ParseInlines(unclosed.c_str(),unclosed.length(),0);},1));
    // Differential corpus: text-node coalescing is allowed; formatted spans and their source positions must agree.
    uint32_t seed=731,checksum=2166136261u;auto hash=[&](uint32_t value){checksum=(checksum^value)*16777619u;};
    const wchar_t alphabet[]=L"abc []()$*_\\ce{}\n`";
    for(int sample=0;sample<5000;++sample){WString input;for(int i=0;i<96;++i){seed=seed*1664525u+1013904223u;input.append(alphabet[(seed>>16)%(sizeof(alphabet)/sizeof(wchar_t)-1)]);}
        auto items=MarkdownParser::ParseInlines(input.c_str(),input.length(),3);hash(sample);
        for(const auto& item:items){if(item.type==InlineType::Text){for(size_t i=0;i<item.text.length();++i){hash(0);hash((uint32_t)(item.span.start+i));hash(item.text[i]);}}
            else{hash((uint32_t)item.type);hash((uint32_t)item.span.start);hash((uint32_t)item.span.end);for(size_t i=0;i<item.text.length();++i)hash(item.text[i]);hash(0xffff);if(item.type==InlineType::Code){
                for(size_t i=item.span.start-3;i<item.span.end-3;++i)hash(input[i]);
            }else for(size_t i=0;i<item.extra.length();++i)hash(item.extra[i]);hash(0xfffe);}
        }
    }
    metric("inline_semantics_hash",checksum);
    WString encodedText;for(int i=0;i<16000;++i)encodedText.append(L"中文 \xD83D\xDE00\r\nline\rnext\n");
    metric("encode_utf32_us",MedianMicros([&](){uint8_t* bytes=nullptr;size_t size=0;EncodeDocument(encodedText.c_str(),encodedText.length(),EncodingType::UTF32BE,true,NewlineType::CRLF,&bytes,&size);MemFree(bytes);},5));
    WString code(L"```cpp\n");for(int i=0;i<8000;++i)code.append(L"int value = 123456; // native code\n");code.append(L"```\n");
    // A memory DC avoids compositor/vsync waits dominating CPU work in this benchmark.
    HDC dc=CreateCompatibleDC(nullptr);BITMAPINFO info={};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=900;info.bmiHeader.biHeight=-650;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
    void* pixels=nullptr;HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0);HGDIOBJ previous=bitmap?SelectObject(dc,bitmap):nullptr;
    ComPtr<ID2D1Factory> factory;ComPtr<ID2D1DCRenderTarget> target;
    const IID factoryId={0x06152247,0x6f50,0x465a,{0x92,0x45,0x11,0x8b,0xfd,0x3b,0x60,0x07}};
    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factoryId,nullptr,(void**)factory.put());
    auto properties=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE));
    if(factory)factory->CreateDCRenderTarget(&properties,target.put());RECT area={0,0,900,650};
    if(target&&dc&&bitmap)target->BindDC(dc,&area);else target.reset();
    bool okay=false;
    {D2DRenderer renderer;if(target&&renderer.InitializeTarget(target.get())){
        auto blocks=MarkdownParser::Parse(code.c_str(),code.length());renderer.Resize(900,650);
        metric("layout_code_us",MedianMicros([&](){renderer.UpdateLayout(blocks,900);},1));
        metric("paint_code_us",MedianMicros([&](){renderer.RenderPage(0,650,0);},2));okay=SUCCEEDED(renderer.GetLastDrawResult());
        auto paragraphs=MarkdownParser::Parse(prose.c_str(),prose.length());renderer.UpdateLayout(paragraphs,900);
        metric("paginate_prose_us",MedianMicros([&](){auto pages=PaginateDocument(renderer,650);},3));
    }}
    target.reset();if(previous)SelectObject(dc,previous);if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);
    HMODULE richEdit=LoadLibraryExW(L"Msftedit.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    HWND editor=CreateWindowExW(0,MSFTEDIT_CLASS,L"",WS_POPUP|ES_MULTILINE,0,0,600,500,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(editor){SetEditorText(editor,prose.c_str());SendMessageW(editor,EM_SETSEL,0,5);
        metric("selection_read_us",MedianMicros([&](){auto value=EditorText(editor,GT_SELECTION|GT_USECRLF);},64));DestroyWindow(editor);
    }else okay=false;
    if(richEdit)FreeLibrary(richEdit);CloseHandle(report);return okay?0:1;
}
#endif
