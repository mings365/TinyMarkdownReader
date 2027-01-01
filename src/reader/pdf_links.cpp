#include "pdf_links.h"
#include "../core/memory.h"

namespace {
// Microsoft Print to PDF writes a single classic xref and a flat /Kids array.
// Follow object offsets, never search compressed image/font streams for page markers.
struct Cursor {
    const char* p;
    const char* end;
    void space(){while(p<end && *p>0 && *p<=32)++p;}
    bool take(const char* token){
        space();size_t n=strlen(token);
        if(n>(size_t)(end-p)||memcmp(p,token,n))return false;
        p+=n;return true;
    }
    bool find(const char* token){
        while(p<end){if(take(token))return true;if(p<end)++p;}
        return false;
    }
    bool number(UINT& n){
        space();n=0;const char* start=p;
        while(p<end && *p>='0' && *p<='9'){
            UINT digit=*p++-'0';
            if(n>(UINT_MAX-digit)/10)return false;
            n=n*10+digit;
        }
        return p>start;
    }
    bool ref(UINT& n){return number(n)&&take("0")&&take("R");}
};

struct Buffer {
    Vector<char> bytes;
    void add(const char* s,size_t n){for(size_t i=0;i<n;++i)bytes.push_back(s[i]);}
    __attribute__((noinline)) void add(const char* s){add(s,strlen(s));}
    void num(UINT n){char temp[16];add(temp,wsprintfA(temp,"%u",n));}
    void point(float dip){
        UINT v=(UINT)(dip*75+0.5f);
        char temp[24];add(temp,wsprintfA(temp,"%u.%02u ",v/100,v%100));
    }
    void uri(const WString& url){
        int n=WideCharToMultiByte(CP_UTF8,0,url.c_str(),(int)url.length(),nullptr,0,nullptr,nullptr);
        Vector<BYTE> data;data.resize(n);
        WideCharToMultiByte(CP_UTF8,0,url.c_str(),(int)url.length(),(char*)data.data(),n,nullptr,nullptr);
        add("/A << /S /URI /URI (");
        const char* hex="0123456789ABCDEF";
        for(BYTE c:data){
            if(c>=128){bytes.push_back('%');bytes.push_back(hex[c>>4]);bytes.push_back(hex[c&15]);}
            else {if(c=='('||c==')'||c=='\\')bytes.push_back('\\');bytes.push_back(c);}
        }
        add(") >>");
    }
};

struct Page {
    UINT id=0;
    Buffer refs;
};
bool BuildUpdate(const char* data,UINT length,const PdfLayout& pdf,Buffer& out){
    if(length<64)return false;
    const char* end=data+length;
    Cursor tail={end-64,end};
    UINT prev,count;
    if(!tail.find("startxref")||!tail.number(prev)||prev>=length)return false;
    Cursor xref={data+prev,end};
    if(!xref.take("xref")||!xref.take("0")||!xref.number(count)||count<3||count>length/16)return false;
    Vector<UINT> offsets;offsets.resize(count);
    for(UINT i=0;i<count;++i){
        UINT gen;
        if(!xref.number(offsets[i])||!xref.number(gen))return false;
        if(xref.take("f"))offsets[i]=0;
        else if(!xref.take("n")||gen||offsets[i]>=prev)return false;
    }
    if(!xref.take("trailer")||!xref.take("<<"))return false;
    Cursor trailer=xref;
    UINT root,tree;
    if(!xref.find("/Root")||!xref.ref(root))return false;
    auto object=[&](UINT id,Cursor& body){
        if(id>=count||!offsets[id])return false;
        body={data+offsets[id],data+prev};
        UINT actual;
        if(!body.number(actual)||id!=actual||!body.take("0")||!body.take("obj")||!body.take("<<"))return false;
        Cursor close=body;
        if(!close.find(">>"))return false;
        body.end=close.p-2;
        if(!close.take("endobj"))return false;
        return true;
    };
    Cursor catalog={},kids={};
    if(!object(root,catalog)||!catalog.find("/Pages")||!catalog.ref(tree)||
       !object(tree,kids)||!kids.find("/Kids")||!kids.take("["))return false;
    Vector<Page> pages;pages.resize(pdf.pages.size());
    for(auto& page:pages)if(!kids.ref(page.id))return false;
    if(!kids.take("]"))return false;

    Buffer entries;UINT next=count;
    auto beginObject=[&](UINT id){
        char line[64];
        entries.add(line,wsprintfA(line,"%u 1\n%010u 00000 n\r\n",id,length+(UINT)out.bytes.size()));
        out.num(id);out.add(" 0 obj\n<<");
    };
    auto pageAt=[&](float y){
        size_t lo=0,hi=pages.size();
        while(lo<hi){size_t mid=(lo+hi)/2;if(y>=pdf.pages[mid].bottom)lo=mid+1;else hi=mid;}
        return lo;
    };
    out.add("\n");
    for(const auto& link:pdf.links){
        if(link.target==InlineItem::Local)continue;
        bool anchor=link.url[0]==L'#';
        size_t dest=pageAt(link.destination);
        if(anchor && (link.destination<0||dest==pages.size()))continue;
        for(auto box:link.boxes){
            for(size_t i=pageAt(box.top);i<pages.size()&&box.bottom>pdf.pages[i].top;++i){
                auto page=pdf.pages[i];
                float top=box.top>page.top?box.top:page.top;
                float bottom=box.bottom<page.bottom?box.bottom:page.bottom;
                if(bottom-top<0.1f)continue;
                pages[i].refs.num(next);pages[i].refs.add(" 0 R ");
                beginObject(next++);
                out.add(" /Type /Annot /Subtype /Link /Border [0 0 0] /Rect [");
                float base=pdf.height-pdf.margin+page.top;
                out.point(pdf.margin+box.left);out.point(base-bottom);
                out.point(pdf.margin+box.right);out.point(base-top);
                out.add("] ");
                if(anchor){
                    out.add("/Dest [");out.num(pages[dest].id);out.add(" 0 R /XYZ 0 ");
                    out.point(pdf.height-(link.destination-pdf.pages[dest].top));out.add("null]");
                }else out.uri(link.url);
                out.add(" >>\nendobj\n");
            }
        }
    }
    if(next==count){out.bytes.clear();return true;}
    for(auto& page:pages)if(!page.refs.bytes.empty()){
        Cursor dict={};if(!object(page.id,dict))return false;
        Cursor check=dict,type=dict;
        if(check.find("/Annots")||!type.find("/Type")||!type.take("/Page"))return false;
        beginObject(page.id);out.add(dict.p,dict.end-dict.p);
        out.add("/Annots [ ");out.add(page.refs.bytes.data(),page.refs.bytes.size());out.add("]\n>>\nendobj\n");
    }
    UINT start=length+(UINT)out.bytes.size();
    out.add("xref\n");out.add(entries.bytes.data(),entries.bytes.size());
    out.add("trailer\n<< /Size ");out.num(next);out.add(" /Root ");out.num(root);out.add(" 0 R");
    UINT info;
    if(trailer.find("/Info")&&trailer.ref(info)){out.add(" /Info ");out.num(info);out.add(" 0 R");}
    out.add(" /Prev ");out.num(prev);out.add(" >>\nstartxref\n");out.num(start);out.add("\n%%EOF\n");
    return out.bytes.size()<=UINT_MAX-length;
}
}

bool AppendPdfLinks(HANDLE file,const PdfLayout& pdf){
    if(pdf.links.empty())return true;
    LARGE_INTEGER size;
    if(!GetFileSizeEx(file,&size)||size.HighPart)return false;
    HANDLE mapping=CreateFileMappingW(file,nullptr,PAGE_READONLY,0,0,nullptr);
    if(!mapping)return false;
    const char* view=(const char*)MapViewOfFile(mapping,FILE_MAP_READ,0,0,0);
    Buffer update;
    bool ok=view && BuildUpdate(view,size.LowPart,pdf,update);
    if(view)UnmapViewOfFile(view);
    CloseHandle(mapping);
    if(!ok || update.bytes.empty())return ok;
    DWORD written=0;
    return SetFilePointerEx(file,size,nullptr,FILE_BEGIN) &&
        WriteFile(file,update.bytes.data(),(DWORD)update.bytes.size(),&written,nullptr) && written==update.bytes.size();
}
