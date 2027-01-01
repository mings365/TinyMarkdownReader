#include "d2d_renderer.h"
#include "../core/memory.h"
#include <wincodec.h>
#include <shlwapi.h>

class InlineImage final : public IDWriteInlineObject {
    LONG refs=1;
    D2DRenderer& owner;
    size_t index;
    float width,height;
public:
    InlineImage(D2DRenderer& renderer,size_t image,float w,float h):owner(renderer),index(image),width(w),height(h){}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out) override {
        if(!out)return E_POINTER;
        *out=nullptr;
        const IID unknown={0,0,0,{0xc0,0,0,0,0,0,0,0x46}};
        if(!IsEqualIID(id,unknown)&&!IsEqualIID(id,IID_IDWriteInlineObject))return E_NOINTERFACE;
        *out=this;AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override{return InterlockedIncrement(&refs);}
    ULONG STDMETHODCALLTYPE Release() override{LONG n=InterlockedDecrement(&refs);if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE Draw(void*,IDWriteTextRenderer*,FLOAT x,FLOAT y,BOOL,BOOL rtl,IUnknown*) override {
        if(rtl)x-=width;
        D2D1_RECT_F rect={x,y,x+width,y+height};
        auto bitmap=owner.ImageBitmap(index);
        if(!bitmap)return E_FAIL;
        owner.m_renderTarget->DrawBitmap(bitmap,&rect);return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetMetrics(DWRITE_INLINE_OBJECT_METRICS* m) override{
        *m={width,height,height,FALSE};return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetOverhangMetrics(DWRITE_OVERHANG_METRICS* m) override{*m={};return S_OK;}
    HRESULT STDMETHODCALLTYPE GetBreakConditions(DWRITE_BREAK_CONDITION* before,DWRITE_BREAK_CONDITION* after) override{
        *before=*after=DWRITE_BREAK_CONDITION_CAN_BREAK;return S_OK;
    }
};

static bool LocalPath(WStringView url,const WString& folder,WString& path,bool image){
    WString name=url;
    if(name.length()>=8 && CompareStringOrdinal(name.c_str(),8,L"file:///",8,TRUE)==CSTR_EQUAL)
        name=name.view().substr(8);
    if(name.empty())return false;
    if(FAILED(UrlUnescapeW(name.data(),nullptr,nullptr,URL_UNESCAPE_INPLACE|URL_UNESCAPE_AS_UTF8)))return false;
    name.setLength(wcslen(name.c_str()));
    if(name.empty())return false;
    if(!image && (name[0]==L'#' || StrPBrkW(name.c_str(),L"<>\"|?*")))return false;
    for(size_t i=0;i<name.length();++i)if(name[i]==L'/')name[i]=L'\\';
    bool absolute=name.length()>2 && name[1]==L':' && name[2]==L'\\' && PathGetDriveNumberW(name.c_str())>=0;
    if(!absolute && (name[0]==L'\\'))return false;
    for(size_t i=absolute?2:0;i<name.length();++i)if(name[i]==L':'||name[i]<32)return false;
    if(!absolute)path=folder;
    path.append(name);
    if(PathIsUNCW(path.c_str()))return false;
    const wchar_t* ext=PathFindExtensionW(path.c_str());
    const wchar_t* types[]={L".png",L".jpg",L".jpeg",L".bmp",L".gif",L".tif",L".tiff"};
    const wchar_t* docs[]={L".pdf",L".epub",L".mp3",L".txt",L".md",L".markdown"};
    bool allowed=false;
    for(auto type:types)if(!lstrcmpiW(type,ext))allowed=true;
    if(!image)for(auto type:docs)if(!lstrcmpiW(type,ext))allowed=true;
    if(allowed){
        if(!absolute && folder.empty())path.clear();
        else path=AbsolutePath(path.c_str());
        return true;
    }
    return false;
}
bool LocalDocumentLink(WStringView url,WString* path,const wchar_t* document){
    if(!url.length || url[0]==L'#')return false;
    for(size_t i=0;i+2<url.length;i++)
        if(url[i]==L'%' && url[i+1]==L'0' && url[i+2]==L'0')return false;
    WString folder,local;
    if(document && *document)folder=ParentFolder(AbsolutePath(document).c_str());
    if(!LocalPath(url,folder,local,false))return false;
    if(path)*path=static_cast<WString&&>(local);
    return true;
}

void D2DRenderer::ClearImages(){
    m_images.clear();m_imageSlots.clear();m_bitmapBytes=0;m_clock=0;
}

size_t D2DRenderer::ImageSlot(const WString& path) const{
    size_t hash=0;
    for(size_t i=0;i<path.length();++i)hash=hash*131+path[i];
    size_t mask=m_imageSlots.size()-1,slot=hash&mask;
    while(m_imageSlots[slot] && !m_images[m_imageSlots[slot]-1].path.equals(path))slot=(slot+1)&mask;
    return slot;
}

// Only the renderer owns decoded bitmaps. Evicted images can be decoded on draw.
ID2D1Bitmap* D2DRenderer::ImageBitmap(size_t index){
    auto entry=&m_images[index];
    entry->lastUse=++m_clock;
    if(!entry->bitmap){
        ComPtr<IWICImagingFactory> factory;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICFormatConverter> converter;
        if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_IWICImagingFactory,factory.put_void())) ||
           FAILED(factory->CreateDecoderFromFilename(entry->path.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,decoder.put())) ||
           FAILED(decoder->GetFrame(0,frame.put())) || FAILED(frame->GetSize(&entry->width,&entry->height)) ||
           !entry->width || !entry->height || (uint64_t)entry->width*entry->height>100000000)return {};
        ComPtr<IWICBitmapScaler> scaler;
        IWICBitmapSource* source=frame.get();
        UINT w=entry->width,h=entry->height;
        while(w>3072||h>3072){w=(w+1)/2;h=(h+1)/2;}
        if(w!=entry->width||h!=entry->height){
            if(FAILED(factory->CreateBitmapScaler(scaler.put()))||
               FAILED(scaler->Initialize(source,w,h,WICBitmapInterpolationModeFant)))return {};
            source=scaler.get();
        }
        constexpr size_t budget=96*1024*1024;
        size_t bytes=(size_t)w*h*4;
        while(m_bitmapBytes+bytes>budget){
            ImageEntry* oldest=nullptr;
            for(auto& image:m_images)if(image.bitmap && (!oldest || image.lastUse<oldest->lastUse))oldest=&image;
            if(!oldest)return nullptr;
            m_bitmapBytes-=oldest->bytes;oldest->bitmap.reset();
        }
        if(FAILED(factory->CreateFormatConverter(converter.put())) ||
           FAILED(converter->Initialize(source,GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)) ||
           FAILED(m_renderTarget->CreateBitmapFromWicBitmap(converter.get(),nullptr,entry->bitmap.put())))return {};
        entry->bytes=bytes;m_bitmapBytes+=bytes;
#ifdef MDREADER_TESTS
        ++m_decodes;
#endif
    }
    return entry->bitmap.get();
}

ComPtr<IDWriteInlineObject> D2DRenderer::LoadImageObject(const WString& url,float width,bool& allowed){
    WString path;
    allowed=LocalPath(url.view(),m_folder,path,true);
    if(!m_renderTarget||!allowed||path.empty())return {};
    FileStamp stamp;
    if(!ReadStamp(path.c_str(),stamp)||!stamp.exists)return {};
    size_t slot=ImageSlot(path);
    if(!m_imageSlots[slot]){
        m_images.push_back(ImageEntry());
        m_imageSlots[slot]=m_images.size();
    }
    size_t index=m_imageSlots[slot]-1;
    auto& image=m_images[index];
    if(!image.stamp.matches(stamp)){
        if(image.bitmap)m_bitmapBytes-=image.bytes;
        image=ImageEntry();image.path=static_cast<WString&&>(path);image.stamp=stamp;
    }
    if(!image.width && !ImageBitmap(index)){image.width=0;return {};}
    float scale=width<image.width?width/image.width:1;
    if(m_imageHeight>0 && image.height*scale>m_imageHeight)scale=m_imageHeight/image.height;
    return new InlineImage(*this,index,image.width*scale,image.height*scale);
}
