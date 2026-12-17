#include "../core/language.h"
// Co-locate read-only metadata without removing unwind/debug information.
#pragma comment(linker, "/merge:.pdata=.rdata")
#pragma comment(linker, "/merge:.buildid=.rdata")
#include "main_window.h"
#include "../core/memory.h"
#include <shellapi.h>
#include "../reader/printing.h"

#ifdef MDREADER_TESTS
int RunSelfTests(const wchar_t* reportPath);
int RunNativeBenchmarks(const wchar_t* reportPath);
int ProfileMarkdownFile(const wchar_t* path,const wchar_t* reportPath,bool wholeWindow);
#endif
extern "C" int _fltused = 0;

extern "C" void WINAPI app_start() {
    // Explicit lifetime: no CRT startup, static constructors or exit handlers.
    SetProcessDPIAware();
    HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX controls = { sizeof(controls), ICC_BAR_CLASSES | ICC_TREEVIEW_CLASSES | ICC_STANDARD_CLASSES | ICC_TAB_CLASSES };
    InitCommonControlsEx(&controls);
    int argc = 0; wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
#ifdef MDREADER_TESTS
    if(argc>1&&(wcscmp(argv[1],L"--self-test")==0||wcscmp(argv[1],L"--smoke-test")==0||wcscmp(argv[1],L"--benchmark")==0||wcscmp(argv[1],L"--profile-file")==0||wcscmp(argv[1],L"--profile-open")==0))SetLanguage(Language::System);
    else InitializeLanguage();
#else
    InitializeLanguage();
#endif
    int exitCode = 0;
    if(argc>1 && wcscmp(argv[1],L"--export-pdf")==0){
        if(argc!=4)exitCode=2;
        else{DocumentData document;WString error;
            if(!ReadAndDecodeFile(argv[2],document,error)||FAILED(ExportMarkdownPdf(document.text,argv[3],L"Tiny Markdown Reader PDF",error,argv[2]))){
                int count=WideCharToMultiByte(CP_UTF8,0,error.c_str(),(int)error.length(),nullptr,0,nullptr,nullptr);
                auto bytes=(char*)MemAlloc(count+1);WideCharToMultiByte(CP_UTF8,0,error.c_str(),(int)error.length(),bytes,count,nullptr,nullptr);
                DWORD written;WriteFile(GetStdHandle(STD_ERROR_HANDLE),bytes,count,&written,nullptr);MemFree(bytes);exitCode=1;
            }
        }
    }else if (argc > 1 && wcscmp(argv[1], L"--self-test") == 0) {
#ifdef MDREADER_TESTS
        exitCode = RunSelfTests(argc > 2 ? argv[2] : nullptr);
#else
        exitCode=2;
#endif
#ifdef MDREADER_TESTS
    }else if(argc>1&&(wcscmp(argv[1],L"--profile-file")==0||wcscmp(argv[1],L"--profile-open")==0)){
        exitCode=argc==4?ProfileMarkdownFile(argv[2],argv[3],wcscmp(argv[1],L"--profile-open")==0):2;
    }else if(argc>1&&wcscmp(argv[1],L"--benchmark")==0){
        exitCode=RunNativeBenchmarks(argc>2?argv[2]:nullptr);
#endif
    } else {
        MainWindow window;
        if (argc > 1 && wcscmp(argv[1], L"--smoke-test") == 0) {
#ifdef MDREADER_TESTS
            exitCode = window.SmokeTest(argc>2?argv[2]:nullptr) ? 0 : 1;
#else
            exitCode=2;
#endif
        } else if (!window.Create()) {
            MessageBoxW(nullptr, Tr(L"无法初始化图形界面组件。",L"Cannot initialize the graphical interface."), L"Tiny Markdown Reader", MB_OK | MB_ICONERROR);
            exitCode = 1;
        } else {
            for(int i=1;i<argc;++i)window.OpenFileDirect(argv[i]);
            window.RunMessageLoop();
        }
    }
    if (argv) LocalFree(argv);
    if (SUCCEEDED(initialized)) CoUninitialize();
    ExitProcess(exitCode);
}
