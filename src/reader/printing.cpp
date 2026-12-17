#include "../core/language.h"
#include <initguid.h>
#include "pdf_links.h"
#include "../io/file_io.h"
#include "../core/memory.h"
#include <d2d1_1.h>
#include <d2d1helper.h>
#include <d3d11.h>
#include <dxgi.h>
#include <wincodec.h>
#include <documenttarget.h>
#include <prntvpt.h>
#include <commdlg.h>
#include <winspool.h>
#include <shlwapi.h>

Vector<PrintPage> PaginateDocument(const D2DRenderer& renderer,float height) {
    Vector<PrintPage> pages;
    if(height<32 || !renderer.GetBlockCount())return pages;
    float end=renderer.GetBlock(renderer.GetBlockCount()-1)->bounds.bottom;
    float top=0;
    size_t firstBlock=0,measuredBlock=(size_t)-1,nextLine=0;
    Vector<DWRITE_LINE_METRICS> lines;
    float lineY=0;
    while(top<end){
        while(firstBlock<renderer.GetBlockCount()&&renderer.GetBlock(firstBlock)->bounds.bottom<=top)++firstBlock;
        float bottom=top+height;if(bottom>end)bottom=end;
        if(bottom<end)for(size_t i=firstBlock;i<renderer.GetBlockCount();++i){
            const auto& block=*renderer.GetBlock(i);
            if(block.bounds.top>=bottom)break;
            if(block.bounds.top<bottom && block.bounds.bottom>bottom){
                float cut=block.bounds.top;
                if(block.type==BlockType::FencedCode){
                    float first=block.bounds.top+10;
                    int complete=(int)((bottom-first)/20);if(complete>0)cut=first+complete*20;
                }else if(block.textLayout || (block.type==BlockType::Table && block.bounds.bottom-block.bounds.top>height)){
                    if(measuredBlock!=i){
                        measuredBlock=i;nextLine=0;lineY=block.bounds.top;
                        // Split an oversized row at line boundaries of its tallest cell.
                        auto layout=block.textLayout.get();
                        if(block.type==BlockType::Table){
                            lineY+=8;
                            float tallest=0;
                            for(const auto& cell:block.cells){
                                DWRITE_TEXT_METRICS metrics={};
                                if(cell.layout && SUCCEEDED(cell.layout->GetMetrics(&metrics)) && metrics.height>tallest){
                                    tallest=metrics.height;layout=cell.layout.get();
                                }
                            }
                        }
                        lines.clear();
                        if(layout){
                            UINT32 count=0;layout->GetLineMetrics(nullptr,0,&count);
                            lines.resize(count);
                            if(FAILED(layout->GetLineMetrics(lines.data(),count,&count)))lines.clear();
                        }
                    }
                    while(nextLine<lines.size() && lineY+lines[nextLine].height<=bottom+0.01f){
                        lineY+=lines[nextLine++].height;cut=lineY;
                    }
                }
                if(cut>top+1){
                    if(i==firstBlock && cut==block.bounds.top){
                        // Do not print an empty page containing only the leading margin.
                        top=cut;bottom=top;
                    }else bottom=cut;
                }
                break;
            }
        }
        if(bottom==top)continue;
        // A heading stays with the first line of its following block.
        for(size_t i=firstBlock+1;i+1<renderer.GetBlockCount();++i){
            const auto& b=*renderer.GetBlock(i);const auto& next=*renderer.GetBlock(i+1);
            if(b.bounds.top>bottom)break;
            if((b.type==BlockType::Heading||(b.type==BlockType::Table&&b.tableHeader)) && b.bounds.top>top+1 && b.bounds.bottom<=bottom && next.bounds.top>=bottom){bottom=b.bounds.top;break;}
        }
        if(bottom<=top)break;
        pages.push_back({top,bottom});top=bottom;
    }
    return pages;
}

namespace {
const IID UnknownId={0,0,0,{0xc0,0,0,0,0,0,0,0x46}};
class PrintStatus final : public IPrintDocumentPackageStatusEvent {
    LONG refs=1;
public:
    HANDLE done=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    HRESULT result=E_PENDING;
    ~PrintStatus(){if(done)CloseHandle(done);}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out) override {
        if(!out)return E_POINTER;*out=nullptr;
        if(!IsEqualIID(iid,UnknownId)&&!IsEqualIID(iid,IID_IDispatch)&&!IsEqualIID(iid,IID_IPrintDocumentPackageStatusEvent))return E_NOINTERFACE;
        *out=static_cast<IPrintDocumentPackageStatusEvent*>(this);AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return (ULONG)InterlockedIncrement(&refs);}
    ULONG STDMETHODCALLTYPE Release() override{LONG n=InterlockedDecrement(&refs);if(!n)delete this;return (ULONG)n;}
    HRESULT STDMETHODCALLTYPE GetTypeInfoCount(UINT* count) override{if(count)*count=0;return S_OK;}
    HRESULT STDMETHODCALLTYPE GetTypeInfo(UINT,LCID,ITypeInfo**) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE GetIDsOfNames(REFIID,LPOLESTR*,UINT,LCID,DISPID*) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE Invoke(DISPID,REFIID,LCID,WORD,DISPPARAMS*,VARIANT*,EXCEPINFO*,UINT*) override{return E_NOTIMPL;}
    HRESULT STDMETHODCALLTYPE PackageStatusUpdated(PrintDocumentPackageStatus* status) override {
        if(!status)return E_POINTER;
        if(status->Completion!=PrintDocumentPackageCompletion_InProgress){
            result=status->Completion==PrintDocumentPackageCompletion_Completed?S_OK:
                FAILED(status->PackageStatus)?status->PackageStatus:HRESULT_FROM_WIN32(ERROR_PRINT_CANCELLED);
            SetEvent(done);
        }
        return S_OK;
    }
};

HRESULT PrintTicket(const wchar_t* printer,DEVMODEW* mode,IStream** stream) {
    HPTPROVIDER provider=nullptr;
    HRESULT hr=PTOpenProvider(printer,1,&provider);if(FAILED(hr))return hr;
    hr=CreateStreamOnHGlobal(nullptr,TRUE,stream);
    if(SUCCEEDED(hr))hr=PTConvertDevModeToPrintTicket(provider,mode->dmSize+mode->dmDriverExtra,mode,kPTJobScope,*stream);
    PTCloseProvider(provider);
    if(SUCCEEDED(hr)){LARGE_INTEGER zero={};hr=(*stream)->Seek(zero,STREAM_SEEK_SET,nullptr);}
    return hr;
}

HRESULT RunPrintJob(const WString& source,const wchar_t* title,const wchar_t* printer,DEVMODEW* mode,IStream* output,WString& error,const wchar_t* sourcePath,PdfLayout* pdf) {
    const wchar_t* stage=Tr(L"准备打印",L"Preparing to print");
    ComPtr<ID3D11Device> d3d;ComPtr<IDXGIDevice> dxgi;ComPtr<ID2D1Factory1> factory;
    ComPtr<ID2D1Device> device;ComPtr<ID2D1DeviceContext> context;
    ComPtr<IWICImagingFactory> wic;ComPtr<IPrintDocumentPackageTargetFactory> packageFactory;
    ComPtr<IPrintDocumentPackageTarget> package;ComPtr<ID2D1PrintControl> control;
    ComPtr<IConnectionPointContainer> connections;ComPtr<IConnectionPoint> connection;
    ComPtr<IStream> ticket;ComPtr<PrintStatus> status(new PrintStatus());
    if(!status->done)return HRESULT_FROM_WIN32(GetLastError());
    HRESULT hr=D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,d3d.put(),nullptr,nullptr);
    if(SUCCEEDED(hr))hr=d3d->QueryInterface(IID_IDXGIDevice,dxgi.put_void());
    if(SUCCEEDED(hr))hr=D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,IID_ID2D1Factory1,nullptr,factory.put_void());
    if(SUCCEEDED(hr))hr=factory->CreateDevice(dxgi.get(),device.put());
    if(SUCCEEDED(hr))hr=device->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,context.put());
    if(SUCCEEDED(hr))hr=CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_IWICImagingFactory,wic.put_void());
    if(SUCCEEDED(hr)){stage=Tr(L"生成打印设置",L"Creating print settings");hr=PrintTicket(printer,mode,ticket.put());}
    if(SUCCEEDED(hr))stage=Tr(L"创建打印任务",L"Creating print job");
    if(SUCCEEDED(hr))hr=CoCreateInstance(CLSID_PrintDocumentPackageTargetFactory,nullptr,CLSCTX_INPROC_SERVER,IID_IPrintDocumentPackageTargetFactory,packageFactory.put_void());
    if(SUCCEEDED(hr))hr=packageFactory->CreateDocumentPackageTargetForPrintJob(printer,title,output,ticket.get(),package.put());
    DWORD subscription=0;
    if(SUCCEEDED(hr))hr=package->QueryInterface(IID_IConnectionPointContainer,connections.put_void());
    if(SUCCEEDED(hr))hr=connections->FindConnectionPoint(IID_IPrintDocumentPackageStatusEvent,connection.put());
    if(SUCCEEDED(hr))hr=connection->Advise(static_cast<IPrintDocumentPackageStatusEvent*>(status.get()),&subscription);
    if(SUCCEEDED(hr))hr=device->CreatePrintControl(wic.get(),package.get(),nullptr,control.put());
    if(SUCCEEDED(hr))stage=Tr(L"读取纸张设置",L"Reading page settings");
    HDC dc=nullptr;float width=0,height=0;
    if(SUCCEEDED(hr)){
        stage=Tr(L"生成页面",L"Rendering pages");
        dc=CreateDCW(L"WINSPOOL",printer,nullptr,mode);
        if(!dc)hr=HRESULT_FROM_WIN32(GetLastError());
        else{
            int dpiX=GetDeviceCaps(dc,LOGPIXELSX),dpiY=GetDeviceCaps(dc,LOGPIXELSY);
            if(dpiX<=0||dpiY<=0)hr=E_FAIL;
            else{width=GetDeviceCaps(dc,PHYSICALWIDTH)*96.0f/dpiX;height=GetDeviceCaps(dc,PHYSICALHEIGHT)*96.0f/dpiY;}
        }
    }
    if(dc)DeleteDC(dc);
    const float margin=48;
    if(SUCCEEDED(hr)&&(width<margin*2+64||height<margin*2+64))hr=E_INVALIDARG;
    if(SUCCEEDED(hr)){
        D2DRenderer renderer;
        if(!renderer.InitializeTarget(context.get()))hr=E_FAIL;
        if(SUCCEEDED(hr)){
            auto blocks=MarkdownParser::Parse(source.c_str(),source.length());
            renderer.UpdateLayout(blocks,width-margin*2,sourcePath,height-margin*2-48);
            auto pages=PaginateDocument(renderer,height-margin*2);
            if(pages.empty())hr=E_INVALIDARG;
            for(size_t i=0;i<pages.size()&&SUCCEEDED(hr);++i){
                ComPtr<ID2D1CommandList> commands;
                hr=context->CreateCommandList(commands.put());
                if(SUCCEEDED(hr)){
                    context->SetTarget(commands.get());hr=renderer.RenderPage(pages[i].top,pages[i].bottom,margin);
                    context->SetTarget(nullptr);
                    if(SUCCEEDED(hr))hr=commands->Close();
                    if(SUCCEEDED(hr))hr=control->AddPage(commands.get(),D2D1::SizeF(width,height),nullptr);
                }
            }
            if(pdf){
                pdf->height=height;pdf->margin=margin;
                pdf->links=renderer.TakeLinks();
                pdf->pages=static_cast<Vector<PrintPage>&&>(pages);
            }
        }
    }
    if(SUCCEEDED(hr)){stage=Tr(L"提交打印任务",L"Submitting print job");hr=control->Close();}
    if(SUCCEEDED(hr)){
        stage=Tr(L"等待打印任务完成",L"Waiting for print job");
        DWORD index=0;hr=CoWaitForMultipleHandles(COWAIT_DISPATCH_CALLS|COWAIT_DISPATCH_WINDOW_MESSAGES,120000,1,&status->done,&index);
        if(SUCCEEDED(hr))hr=status->result;
    }
    if(FAILED(hr)&&package)package->Cancel();
    if(subscription&&connection)connection->Unadvise(subscription);
    if(FAILED(hr))error=stage;
    return hr;
}

void Explain(HRESULT hr,WString& error){wchar_t code[32];wsprintfW(code,L"0x%08X",(UINT)hr);if(!error.empty())error.append(L"：");error.append(Tr(L"打印或导出失败（",L"Printing or export failed ("));error.append(code);error.append(Tr(L"）。请检查打印机和输出位置。",L"). Check the printer and output location."));}
HANDLE OpenCompletedOutput(const wchar_t* path){
    HANDLE timer=CreateEventW(nullptr,FALSE,FALSE,nullptr);if(!timer)return INVALID_HANDLE_VALUE;
    DWORD started=GetTickCount();HANDLE file=INVALID_HANDLE_VALUE;
    do{
        file=CreateFileW(path,GENERIC_READ|GENERIC_WRITE|DELETE,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        if(file!=INVALID_HANDLE_VALUE)break;
        DWORD error=GetLastError();if(error!=ERROR_SHARING_VIOLATION && error!=ERROR_ACCESS_DENIED)break;
        DWORD index=0;CoWaitForMultipleHandles(COWAIT_DISPATCH_CALLS|COWAIT_DISPATCH_WINDOW_MESSAGES,100,1,&timer,&index);
    }while(GetTickCount()-started<10000);
    CloseHandle(timer);return file;
}
}

HRESULT ExportMarkdownPdf(const WString& source,const wchar_t* outputPath,const wchar_t* title,WString& error,const wchar_t* sourcePath,HWND owner,const Vector<WString>* openPaths) {
    if(source.view().trim().empty()){
        error=Tr(L"文档没有可打印的内容。",L"The document has no printable content.");return E_INVALIDARG;
    }
    WString absolute=AbsolutePath(outputPath);
    FileStamp before;
    if(absolute.empty()||!ReadStamp(absolute.c_str(),before)){
        error=Tr(L"无法核实 PDF 输出位置。",L"Cannot verify the PDF destination.");return E_INVALIDARG;
    }
    auto protectedPath=[&](const wchar_t* path){
        if(!path||!*path)return false;
        FileStamp original;
        WString normalized=AbsolutePath(path);
        return normalized.empty() || SameAbsoluteName(normalized.c_str(),absolute.c_str()) ||
               !ReadStamp(path,original) || before.sameFile(original);
    };
    bool blocked=protectedPath(sourcePath);
    if(openPaths)for(const auto& path:*openPaths){
        if(path.c_str()!=sourcePath && protectedPath(path.c_str())){blocked=true;break;}
    }
    if(blocked){
        error=Tr(L"无法安全导出。请勿覆盖源文件或其他已打开的文档。",L"Cannot safely export over a source or open document.");return E_ACCESSDENIED;
    }
    if(owner && before.exists && MessageBoxW(owner,Tr(L"目标 PDF 已存在，是否替换？",L"Replace the existing PDF?"),
        absolute.c_str(),MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)!=IDYES)return S_FALSE;
    WString folder=ParentFolder(absolute.c_str());
    wchar_t temp[MAX_PATH];
    if(!GetTempFileNameW(folder.c_str(),L"mdr",0,temp)){HRESULT hr=HRESULT_FROM_WIN32(GetLastError());Explain(hr,error);return hr;}
    HANDLE printer=nullptr;const wchar_t* printerName=L"Microsoft Print to PDF";
    HRESULT hr=OpenPrinterW(const_cast<wchar_t*>(printerName),&printer,nullptr)?S_OK:HRESULT_FROM_WIN32(GetLastError());
    DEVMODEW* mode=nullptr;
    if(SUCCEEDED(hr)){
        LONG bytes=DocumentPropertiesW(nullptr,printer,const_cast<wchar_t*>(printerName),nullptr,nullptr,0);
        if(bytes<(LONG)sizeof(DEVMODEW))hr=E_FAIL;
        else{mode=(DEVMODEW*)MemAlloc((size_t)bytes);
            if(DocumentPropertiesW(nullptr,printer,const_cast<wchar_t*>(printerName),mode,nullptr,DM_OUT_BUFFER)!=IDOK)hr=E_FAIL;
            else{mode->dmFields|=DM_PAPERSIZE|DM_ORIENTATION|DM_COPIES;mode->dmPaperSize=DMPAPER_A4;mode->dmOrientation=DMORIENT_PORTRAIT;mode->dmCopies=1;}
        }
    }
    PdfLayout pdf;
    ComPtr<IStream> output;
    if(SUCCEEDED(hr))hr=SHCreateStreamOnFileEx(temp,STGM_READWRITE|STGM_SHARE_EXCLUSIVE,FILE_ATTRIBUTE_NORMAL,FALSE,nullptr,output.put());
    if(SUCCEEDED(hr))hr=RunPrintJob(source,title,printerName,mode,output.get(),error,sourcePath,&pdf);
    if(SUCCEEDED(hr))hr=output->Commit(STGC_DEFAULT);
    output.reset();if(mode)MemFree(mode);if(printer)ClosePrinter(printer);
    if(SUCCEEDED(hr)){
        HANDLE file=OpenCompletedOutput(temp);
        char signature[5]={};DWORD read=0;
        if(file==INVALID_HANDLE_VALUE || !ReadFile(file,signature,5,&read,nullptr)||read!=5||memcmp(signature,"%PDF-",5)){hr=E_FAIL;error=Tr(L"无法读取或验证生成的 PDF",L"Cannot read or verify the exported PDF");}
        if(SUCCEEDED(hr)&&!AppendPdfLinks(file,pdf)){
            hr=E_FAIL;error=Tr(L"无法写入 PDF 超链接，驱动输出格式可能不兼容。原目标未替换。",L"Could not write PDF links. The driver format may be unsupported. Destination not replaced.");
        }
        if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);
    }
    if(SUCCEEDED(hr)){
        FileStamp now;
        if(!ReadStamp(absolute.c_str(),now)||!before.matches(now)){
            hr=HRESULT_FROM_WIN32(ERROR_FILE_EXISTS);
            error=Tr(L"导出期间目标文件已变化。",L"Output changed during export.");
        }
        else if(before.exists){if(!ReplaceFileW(absolute.c_str(),temp,nullptr,0,nullptr,nullptr))hr=HRESULT_FROM_WIN32(GetLastError());}
        else if(!MoveFileExW(temp,absolute.c_str(),MOVEFILE_WRITE_THROUGH))hr=HRESULT_FROM_WIN32(GetLastError());
    }
    if(FAILED(hr)){DeleteFileW(temp);Explain(hr,error);}return hr;
}

WString DefaultPdfPath(const wchar_t* sourcePath){
    if(!sourcePath||!*sourcePath)return Tr(L"未命名.pdf",L"Untitled.pdf");
    const wchar_t* ext=PathFindExtensionW(sourcePath);
    WString path(sourcePath,ext-sourcePath);
    path.append(L".pdf");return path;
}

HRESULT PrintMarkdown(HWND owner,const WString& source,const wchar_t* title,bool pdf,WString& error,const wchar_t* sourcePath,const Vector<WString>& openPaths) {
    if(source.view().trim().empty()){error=Tr(L"当前文档为空。",L"The document is empty.");return E_INVALIDARG;}
    if(pdf){
        WString path=DefaultPdfPath(sourcePath);path.reserve(32768);OPENFILENAMEW dialog={sizeof(dialog)};dialog.hwndOwner=owner;
        dialog.lpstrFilter=Tr(L"PDF 文档\0*.pdf\0",L"PDF document\0*.pdf\0");dialog.lpstrDefExt=L"pdf";dialog.lpstrFile=path.data();dialog.nMaxFile=32768;
        dialog.Flags=OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
        if(!GetSaveFileNameW(&dialog))return S_FALSE;
        EnableWindow(owner,FALSE);HRESULT hr=ExportMarkdownPdf(source,path.data(),title,error,sourcePath,owner,&openPaths);EnableWindow(owner,TRUE);SetActiveWindow(owner);return hr;
    }
    PRINTDLGEXW dialog={sizeof(dialog)};dialog.hwndOwner=owner;dialog.nStartPage=START_PAGE_GENERAL;
    dialog.Flags=PD_NOPAGENUMS|PD_NOSELECTION|PD_NOCURRENTPAGE|PD_HIDEPRINTTOFILE|PD_USEDEVMODECOPIESANDCOLLATE;
    HRESULT hr=PrintDlgExW(&dialog);
    if(SUCCEEDED(hr)&&dialog.dwResultAction==PD_RESULT_PRINT){
        auto names=(DEVNAMES*)GlobalLock(dialog.hDevNames);auto mode=(DEVMODEW*)GlobalLock(dialog.hDevMode);
        if(!names||!mode)hr=E_FAIL;
        else{EnableWindow(owner,FALSE);hr=RunPrintJob(source,title,((wchar_t*)names)+names->wDeviceOffset,mode,nullptr,error,sourcePath,nullptr);EnableWindow(owner,TRUE);SetActiveWindow(owner);}
        if(names)GlobalUnlock(dialog.hDevNames);if(mode)GlobalUnlock(dialog.hDevMode);
    }else if(SUCCEEDED(hr))hr=S_FALSE;
    if(dialog.hDevNames)GlobalFree(dialog.hDevNames);if(dialog.hDevMode)GlobalFree(dialog.hDevMode);if(dialog.hDC)DeleteDC(dialog.hDC);
    if(FAILED(hr))Explain(hr,error);return hr;
}
