#include "../core/language.h"
#include "main_window.h"
#include "editor.h"
#include "../core/memory.h"
#include <tom.h>

const wchar_t* SnapshotError(){
    return Tr(L"无法完整读取编辑内容，可能超过编辑上限。原文件未修改。",
              L"Could not read the entire document. Check the editor size limit. File unchanged.");
}

bool FitsEditor(const wchar_t* text,size_t limit,size_t* length){
    size_t n=0;
    while(*text){
        wchar_t c=*text++;
        if(c==L'\r' && *text==L'\n')++text;
        n+=c==L'\r'||c==L'\n'?2:1;
        if(n>limit)return false;
    }
    if(length)*length=n;
    return true;
}

LRESULT EditorLength(HWND editor,bool crlf){
    GETTEXTLENGTHEX length={(DWORD)(GTL_PRECISE|GTL_NUMCHARS|(crlf?GTL_USECRLF:0)),1200};
    return SendMessageW(editor,EM_GETTEXTLENGTHEX,(WPARAM)&length,0);
}

bool ReadEditorText(HWND editor,WString& result,DWORD flags){
    if(!IsWindow(editor))return false;
    LRESULT count;
    bool selection=flags&GT_SELECTION;
    if(selection){
        CHARRANGE range={};SendMessageW(editor,EM_EXGETSEL,0,(LPARAM)&range);
        count=range.cpMax-range.cpMin;
        if(flags&GT_USECRLF)count*=2;
    }else count=EditorLength(editor,flags&GT_USECRLF);
    if(count<0 || count>(selection?2*EditorLimit:EditorLimit))return false;
    WString text;text.reserve((size_t)count+1);
    GETTEXTEX get={(DWORD)((count+2)*sizeof(wchar_t)),flags,1200,nullptr,nullptr};
    LRESULT copied=SendMessageW(editor,EM_GETTEXTEX,(WPARAM)&get,(LPARAM)text.data());
    if(copied<0||copied>count||copied>EditorLimit)return false;
    if(!selection && !(flags&GT_NOHIDDENTEXT) && copied!=count)return false;
    text.setLength((size_t)copied);
    result=static_cast<WString&&>(text);return true;
}

#ifdef MDREADER_TESTS
WString EditorText(HWND editor,DWORD flags){
    WString result;ReadEditorText(editor,result,flags);return result;
}
#endif

namespace {
struct PlainInput {const wchar_t* text;size_t bytes,offset=0;};
DWORD CALLBACK ReadPlainInput(DWORD_PTR cookie,LPBYTE buffer,LONG capacity,LONG* copied){
    auto input=(PlainInput*)cookie;size_t size=input->bytes-input->offset;if(size>(size_t)capacity)size=capacity;
    memcpy(buffer,(const char*)input->text+input->offset,size);input->offset+=size;*copied=(LONG)size;return 0;
}
ComPtr<ITextDocument> TextDocument(HWND editor){
    ComPtr<IUnknown> ole;ComPtr<ITextDocument> document;
    const IID iid={0x8cc497c0,0xa1df,0x11ce,{0x80,0x98,0,0xaa,0,0x47,0xbe,0x5d}};
    if(SendMessageW(editor,EM_GETOLEINTERFACE,0,(LPARAM)ole.put()))ole->QueryInterface(iid,document.put_void());
    return document;
}
void CharacterStyle(HWND editor,LONG first,LONG last,DWORD mask,DWORD effects,int size=0,COLORREF color=0,const wchar_t* face=nullptr){
    CHARRANGE range={first,last};SendMessageW(editor,EM_EXSETSEL,0,(LPARAM)&range);
    CHARFORMAT2W format={};format.cbSize=sizeof(format);format.dwMask=mask;format.dwEffects=effects;
    format.yHeight=size;format.crTextColor=color;
    if(face)for(size_t i=0;face[i]&&i<LF_FACESIZE-1;++i)format.szFaceName[i]=face[i];
    SendMessageW(editor,EM_SETCHARFORMAT,SCF_SELECTION,(LPARAM)&format);
}
void ReplaceSelection(HWND editor,CHARRANGE range,const WString& replacement,LONG start,LONG end){
    SendMessageW(editor,EM_STOPGROUPTYPING,0,0);
    SendMessageW(editor,EM_EXSETSEL,0,(LPARAM)&range);
    SendMessageW(editor,EM_REPLACESEL,TRUE,(LPARAM)replacement.c_str());
    CHARRANGE selected={range.cpMin+start,range.cpMin+end};SendMessageW(editor,EM_EXSETSEL,0,(LPARAM)&selected);
    SendMessageW(editor,EM_STOPGROUPTYPING,0,0);SetFocus(editor);
}
}

bool PasteFits(HWND editor,const wchar_t* text,size_t limit){
    size_t incoming=0;
    if(!FitsEditor(text,limit,&incoming))return false;
    LRESULT current=EditorLength(editor,true);
    if(current<0)return false;
    if(incoming+(size_t)current<=limit)return true;
    WString selected;
    return ReadEditorText(editor,selected,GT_SELECTION|GT_USECRLF) &&
        incoming+(size_t)current<=limit+selected.length();
}

bool SetEditorText(HWND editor,const wchar_t* text,size_t limit){
    size_t expected=0;
    if(!editor||!FitsEditor(text,limit,&expected))return false;
    PlainInput input={text,wcslen(text)*sizeof(wchar_t)};EDITSTREAM stream={};stream.dwCookie=(DWORD_PTR)&input;stream.pfnCallback=ReadPlainInput;
    SendMessageW(editor,EM_STREAMIN,SF_TEXT|SF_UNICODE,(LPARAM)&stream);return !stream.dwError&&input.offset==input.bytes&&EditorLength(editor,true)==(LRESULT)expected;
}

bool StyleMarkdownEditor(HWND editor,bool visual,const WString* rawText,const Vector<MarkdownBlock>* parsed){
    WString local;
    Vector<MarkdownBlock> localBlocks;
    if(visual && (!parsed||!rawText)){
        if(!ReadEditorText(editor,local,GT_RAWTEXT))return false;
        localBlocks=MarkdownParser::Parse(local.c_str(),local.length());
        rawText=&local;parsed=&localBlocks;
    }
    bool visible=(GetWindowLongW(editor,GWL_STYLE)&WS_VISIBLE)!=0;
    auto document=TextDocument(editor);if(!document||FAILED(document->Undo(tomSuspend,nullptr)))return false;
    CHARRANGE selected;POINT scroll;SendMessageW(editor,EM_EXGETSEL,0,(LPARAM)&selected);SendMessageW(editor,EM_GETSCROLLPOS,0,(LPARAM)&scroll);
    bool modified=SendMessageW(editor,EM_GETMODIFY,0,0)!=0;
    if(visible)SendMessageW(editor,WM_SETREDRAW,FALSE,0);
    CharacterStyle(editor,0,-1,CFM_BOLD|CFM_ITALIC|CFM_UNDERLINE|CFM_HIDDEN|CFM_STRIKEOUT|CFM_FACE|CFM_SIZE|CFM_COLOR,
        CFE_AUTOCOLOR,visual?240:220,0,visual?L"Segoe UI":L"Consolas");
    PARAFORMAT2 para={};para.cbSize=sizeof(para);para.dwMask=PFM_SPACEBEFORE|PFM_SPACEAFTER;para.dySpaceBefore=0;para.dySpaceAfter=0;
    SendMessageW(editor,EM_SETPARAFORMAT,0,(LPARAM)&para);
    if(visual){
        const auto& raw=*rawText;const auto& blocks=*parsed;
        auto hide=[&](size_t start,size_t end){if(end>start)CharacterStyle(editor,(LONG)start,(LONG)end,CFM_HIDDEN,CFE_HIDDEN);};
        for(const auto& block:blocks){
            if(block.type==BlockType::Heading){
                size_t start=block.span.start;while(start<block.span.end&&(raw[start]==L' '||raw[start]==L'#'||raw[start]==L'\t'))++start;
                hide(block.span.start,start);CharacterStyle(editor,(LONG)start,(LONG)block.span.end,CFM_SIZE|CFM_BOLD,CFE_BOLD,block.level==1?400:block.level==2?340:280);
            }
            if(block.type==BlockType::FencedCode){
                CharacterStyle(editor,(LONG)block.span.start,(LONG)block.span.end,CFM_FACE|CFM_COLOR,0,0,RGB(80,90,110),L"Consolas");continue;
            }
            for(const auto& item:block.inlines){
                size_t first=item.span.start,last=item.span.end;if(last>raw.length()||first>=last)continue;
                DWORD effect=0;size_t delimiter=0;
                if(item.type==InlineType::Bold){effect=CFE_BOLD;delimiter=2;}
                if(item.type==InlineType::Italic){effect=CFE_ITALIC;delimiter=1;}
                if(delimiter&&last-first>=delimiter*2){hide(first,first+delimiter);hide(last-delimiter,last);CharacterStyle(editor,(LONG)(first+delimiter),(LONG)(last-delimiter),effect,effect);}
                if(item.type==InlineType::Code){hide(first,first+1);hide(last-1,last);CharacterStyle(editor,(LONG)first+1,(LONG)last-1,CFM_FACE,0,0,0,L"Consolas");}
                if(item.type==InlineType::Link){
                    if(item.strong && first>=2 && last+2<=raw.length()){
                        hide(first-2,first);hide(last,last+2);CharacterStyle(editor,(LONG)first,(LONG)last,CFM_BOLD,CFE_BOLD);
                    }
                    size_t labelEnd=first+1+item.text.length();hide(first,first+1);hide(labelEnd,last);if(item.clickable())CharacterStyle(editor,(LONG)first+1,(LONG)labelEnd,CFM_COLOR|CFM_UNDERLINE,CFE_UNDERLINE,0,RGB(20,90,180));}
            }
        }
    }
    SendMessageW(editor,EM_EXSETSEL,0,(LPARAM)&selected);
    if(selected.cpMin==selected.cpMax)CharacterStyle(editor,selected.cpMin,selected.cpMax,CFM_HIDDEN,0);
    SendMessageW(editor,EM_SETSCROLLPOS,0,(LPARAM)&scroll);SendMessageW(editor,EM_SETMODIFY,modified,0);
    document->Undo(tomResume,nullptr);
    if(visible){SendMessageW(editor,WM_SETREDRAW,TRUE,0);InvalidateRect(editor,nullptr,TRUE);}
    return true;
}

void VisibleEditorInsertion(HWND editor){
    CHARRANGE range;SendMessageW(editor,EM_EXGETSEL,0,(LPARAM)&range);if(range.cpMin!=range.cpMax)return;
    CHARFORMAT2W current={};current.cbSize=sizeof(current);SendMessageW(editor,EM_GETCHARFORMAT,SCF_SELECTION,(LPARAM)&current);
    if(!(current.dwEffects&CFE_HIDDEN))return;
    auto document=TextDocument(editor);if(!document||FAILED(document->Undo(tomSuspend,nullptr)))return;
    CharacterStyle(editor,range.cpMin,range.cpMax,CFM_HIDDEN,0);document->Undo(tomResume,nullptr);
}

EditorSelectionState GetEditorSelectionState(HWND editor){
    EditorSelectionState state;CHARRANGE selected;SendMessageW(editor,EM_EXGETSEL,0,(LPARAM)&selected);
    auto document=TextDocument(editor);ComPtr<ITextRange> paragraph;
    if(!document||FAILED(document->Range(selected.cpMin,selected.cpMin,paragraph.put())))return state;
    long changed=0,first=0,last=0;paragraph->Expand(tomParagraph,&changed);paragraph->GetStart(&first);paragraph->GetEnd(&last);
    if(selected.cpMax>last){state.heading=-1;return state;}
    // Skip style detection above 64 KiB per paragraph; use an incremental span index if that case matters.
    if(last-first>65536){state.heading=-1;return state;}
    WString text;text.reserve(last-first+1);TEXTRANGEW read={{first,last},text.data()};LRESULT count=SendMessageW(editor,EM_GETTEXTRANGE,0,(LPARAM)&read);if(count<0)return state;text.setLength(count);
    size_t offset=0;while(offset<text.length()&&text[offset]==L' '&&offset<3)++offset;
    size_t hashes=offset;while(hashes<text.length()&&text[hashes]==L'#')++hashes;
    if(hashes>offset&&hashes-offset<=6&&(hashes==text.length()||text[hashes]==L' '||text[hashes]==L'\t'||text[hashes]==L'\r'))state.heading=(int)(hashes-offset);
    auto inlines=MarkdownParser::ParseInlines(text.c_str(),text.length(),first);
    for(const auto& item:inlines)if(selected.cpMin>=(LONG)item.span.start&&selected.cpMax<=(LONG)item.span.end){if(item.type==InlineType::Bold)state.bold=true;if(item.type==InlineType::Italic)state.italic=true;}
    return state;
}

void FormatMarkdownParagraph(HWND editor,int level){
    if(level<0||level>6)return;
    WString raw;if(!ReadEditorText(editor,raw,GT_RAWTEXT))return;
    CHARRANGE range;SendMessageW(editor,EM_EXGETSEL,0,(LPARAM)&range);
    if(range.cpMin<0||range.cpMax>(LONG)raw.length())return;
    while(range.cpMin>0&&raw[range.cpMin-1]!=L'\r')--range.cpMin;
    LONG end=range.cpMax;if(end>range.cpMin&&raw[end-1]==L'\r')--end;
    while(end<(LONG)raw.length()&&raw[end]!=L'\r')++end;range.cpMax=end;
    WString result;size_t line=range.cpMin;
    while(line<=(size_t)range.cpMax){size_t stop=line;while(stop<(size_t)range.cpMax&&raw[stop]!=L'\r')++stop;
        size_t text=line,count=0;while(text<stop&&raw[text]==L' '&&text-line<3)++text;
        while(text<stop&&raw[text]==L'#'&&count<6){++text;++count;}
        if(!count||(text<stop&&raw[text]!=L' '&&raw[text]!=L'\t'))text=line;
        else while(text<stop&&(raw[text]==L' '||raw[text]==L'\t'))++text;
        for(int h=0;h<level;++h)result.append(L'#');if(level)result.append(L' ');result.append(raw.c_str()+text,stop-text);
        if(stop==(size_t)range.cpMax)break;result.append(L'\r');line=stop+1;
    }
    ReplaceSelection(editor,range,result,level?level+1:0,(LONG)result.length());
}

void FormatMarkdownSelection(HWND editor,int command){
    if(command==ID_INSERT_H1||command==ID_INSERT_H2){FormatMarkdownParagraph(editor,command==ID_INSERT_H1?1:2);return;}
    WString raw;if(!ReadEditorText(editor,raw,GT_RAWTEXT))return;
    CHARRANGE range;SendMessageW(editor,EM_EXGETSEL,0,(LPARAM)&range);
    if(range.cpMin<0||range.cpMax>(LONG)raw.length())return;
    const wchar_t* marker=command==ID_INSERT_BOLD?L"**":L"*";size_t count=command==ID_INSERT_BOLD?2:1;
    auto blocks=MarkdownParser::Parse(raw.c_str(),raw.length());
    for(const auto& b:blocks)for(const auto& item:b.inlines){
        InlineType type=command==ID_INSERT_BOLD?InlineType::Bold:InlineType::Italic;
        if(item.type==type&&range.cpMin>=(LONG)(item.span.start+count)&&range.cpMax<=(LONG)(item.span.end-count)){
            CHARRANGE full={(LONG)item.span.start,(LONG)item.span.end};ReplaceSelection(editor,full,item.text,0,(LONG)item.text.length());return;
        }
    }
    WString result(marker);result.append(raw.c_str()+range.cpMin,range.cpMax-range.cpMin);
    if(range.cpMin==range.cpMax)result.append(command==ID_INSERT_BOLD?Tr(L"粗体",L"Bold"):Tr(L"斜体",L"Italic"));result.append(marker);
    LONG end=(LONG)(result.length()-count);ReplaceSelection(editor,range,result,(LONG)count,end);
}

bool BuildMarkdownLink(const WString& title,const WString& address,WString& result){
    auto url=address.view().trim();bool valid=!title.empty()&&!url.empty();
    WStringView values[]={title.view(),url};for(auto value:values)for(size_t i=0;i<value.length;++i)if(value[i]<L' '||value[i]==L'['||value[i]==L']')valid=false;
    if(!valid)return false;
    result=L"[";result.append(title);result.append(L"](");
    for(size_t i=0;i<url.length;++i){wchar_t c=url[i];result.append(c==L' '?L"%20":c==L'('?L"%28":c==L')'?L"%29":L"");if(c!=L' '&&c!=L'('&&c!=L')')result.append(c);}
    result.append(L')');return true;
}

namespace {
struct LinkDialog { HWND label=nullptr,url=nullptr,error=nullptr;bool done=false,accepted=false;WString title,address,result; };
WString ControlText(HWND control){int length=GetWindowTextLengthW(control);WString value;value.reserve(length);GetWindowTextW(control,value.data(),length+1);value.setLength(length);return value;}
LRESULT CALLBACK LinkProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    auto d=(LinkDialog*)GetWindowLongPtrW(hwnd,GWLP_USERDATA);
    if(msg==WM_NCCREATE){d=(LinkDialog*)((CREATESTRUCTW*)lp)->lpCreateParams;SetWindowLongPtrW(hwnd,GWLP_USERDATA,(LONG_PTR)d);}
    if(!d)return DefWindowProcW(hwnd,msg,wp,lp);
    if(msg==WM_COMMAND){
        if(LOWORD(wp)==IDCANCEL){DestroyWindow(hwnd);return 0;}
        if(LOWORD(wp)==IDOK){
            d->title=ControlText(d->label);d->address=ControlText(d->url);
            if(!BuildMarkdownLink(d->title,d->address,d->result)){SetWindowTextW(d->error,Tr(L"请填写文字与地址；暂不支持换行或方括号。",L"Enter text and an address without line breaks or square brackets."));return 0;}
            size_t start=d->title.length()+3;
            auto address=d->result.view().substr(start,d->result.length()-start-1);
            if(!IsWebLink(address) && !LocalDocumentLink(address) && !(address.length>1 && address[0]==L'#') &&
               MessageBoxW(hwnd,Tr(L"该地址只会显示为普通文字。仍要插入吗？",L"This address will appear as plain text. Insert anyway?"),
                L"Tiny Markdown Reader",MB_YESNO|MB_ICONINFORMATION|MB_DEFBUTTON2)!=IDYES)return 0;
            d->accepted=true;DestroyWindow(hwnd);return 0;
        }
    }
    if(msg==WM_CLOSE){DestroyWindow(hwnd);return 0;}
    if(msg==WM_DESTROY){d->done=true;return 0;}
    return DefWindowProcW(hwnd,msg,wp,lp);
}
}

bool InsertMarkdownLink(HWND owner,HWND editor){
    WString raw;if(!ReadEditorText(editor,raw,GT_RAWTEXT))return false;
    CHARRANGE range;SendMessageW(editor,EM_EXGETSEL,0,(LPARAM)&range);
    LinkDialog d;d.title=WString(raw.c_str()+range.cpMin,range.cpMax-range.cpMin);
    auto blocks=MarkdownParser::Parse(raw.c_str(),raw.length());
    for(const auto& b:blocks)for(const auto& item:b.inlines)if(item.type==InlineType::Link&&range.cpMin>=(LONG)item.span.start&&range.cpMax<=(LONG)item.span.end){
        range={(LONG)item.span.start,(LONG)item.span.end};d.title=item.text;d.address=item.extra;
    }
    if(d.title.empty())d.title=Tr(L"链接文字",L"Link text");
    WNDCLASSW wc={};wc.lpfnWndProc=LinkProc;wc.hInstance=GetModuleHandleW(nullptr);wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);wc.lpszClassName=L"NativeMarkdownReader.Link";RegisterClassW(&wc);
    HDC dc=GetDC(owner);int dpi=GetDeviceCaps(dc,LOGPIXELSY);ReleaseDC(owner,dc);auto px=[&](int value){return MulDiv(value,dpi,96);};
    RECT parent;GetWindowRect(owner,&parent);
    HWND dialog=CreateWindowExW(WS_EX_DLGMODALFRAME|WS_EX_CONTROLPARENT,wc.lpszClassName,Tr(L"插入 / 编辑超链接",L"Insert / Edit Link"),WS_CAPTION|WS_SYSMENU,
        parent.left+px(60),parent.top+px(90),px(460),px(255),owner,nullptr,wc.hInstance,&d);if(!dialog)return false;
    HFONT font=CreateFontW(-MulDiv(10,dpi,72),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    auto child=[&](const wchar_t* cls,const wchar_t* text,int x,int y,int w,int h,DWORD style,int id){
        HWND item=CreateWindowExW(cls[0]==L'E'?WS_EX_CLIENTEDGE:0,cls,text,WS_CHILD|WS_VISIBLE|style,px(x),px(y),px(w),px(h),dialog,(HMENU)(INT_PTR)id,wc.hInstance,nullptr);
        SendMessageW(item,WM_SETFONT,(WPARAM)font,TRUE);return item;
    };
    child(L"STATIC",Tr(L"显示文字",L"Link text"),14,12,80,22,0,0);d.label=child(L"EDIT",d.title.c_str(),98,10,330,27,WS_TABSTOP|ES_AUTOHSCROLL,301);
    child(L"STATIC",Tr(L"链接地址",L"Address"),14,55,80,22,0,0);d.url=child(L"EDIT",d.address.c_str(),98,53,330,27,WS_TABSTOP|ES_AUTOHSCROLL,302);
    d.error=child(L"STATIC",L"",14,94,414,42,0,0);
    child(L"BUTTON",Tr(L"确定",L"OK"),230,157,92,30,WS_TABSTOP|BS_DEFPUSHBUTTON,IDOK);child(L"BUTTON",Tr(L"取消",L"Cancel"),336,157,92,30,WS_TABSTOP,IDCANCEL);
    EnableWindow(owner,FALSE);ShowWindow(dialog,SW_SHOW);SetFocus(d.address.empty()?d.url:d.label);MSG msg;
    while(!d.done){BOOL result=GetMessageW(&msg,nullptr,0,0);if(result<=0){if(!result)PostQuitMessage((int)msg.wParam);DestroyWindow(dialog);break;}
        if(msg.message==WM_KEYDOWN&&(msg.wParam==VK_RETURN||msg.wParam==VK_ESCAPE)){int id=msg.wParam==VK_ESCAPE||GetDlgCtrlID(msg.hwnd)==IDCANCEL?IDCANCEL:IDOK;SendMessageW(dialog,WM_COMMAND,id,0);continue;}
        if(!IsDialogMessageW(dialog,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}
    }
    EnableWindow(owner,TRUE);SetActiveWindow(owner);if(font)DeleteObject(font);
    if(!d.accepted)return false;
    ReplaceSelection(editor,range,d.result,1,(LONG)d.title.length()+1);return true;
}

bool CopyUnicodeText(HWND owner, const WString& text) {
    size_t bytes = (text.length()+1)*sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!memory) return false;
    void* target = GlobalLock(memory);
    if (!target) {
        GlobalFree(memory);
        return false;
    }
    memcpy(target, text.c_str(), bytes);
    GlobalUnlock(memory);

    bool copied = false;
    if (OpenClipboard(owner)) {
        copied = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, memory);
        CloseClipboard();
    }
    if (!copied) GlobalFree(memory);
    return copied;
}

LRESULT CALLBACK MarkdownEditorProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data){
    if(msg==WM_PASTE){
        if(!OpenClipboard(hwnd))return 0;
        HANDLE clip=GetClipboardData(CF_UNICODETEXT);
        auto text=clip?(const wchar_t*)GlobalLock(clip):nullptr;
        if(!text){CloseClipboard();return 0;}
        size_t bound=GlobalSize(clip)/sizeof(wchar_t),n=0;
        while(n<bound && n<=EditorLimit && text[n])++n;
        bool fits=n<bound && n<=EditorLimit && PasteFits(hwnd,text);
        WString copy;
        if(fits)copy.append(text,n);
        GlobalUnlock(clip);CloseClipboard();
        if(!fits){MessageBoxW(hwnd,SnapshotError(),L"Tiny Markdown Reader",MB_ICONWARNING);return 0;}
        return SendMessageW(hwnd,EM_REPLACESEL,TRUE,(LPARAM)copy.c_str());
    }
    if(msg==WM_DROPFILES)return SendMessageW(GetParent(hwnd),msg,wp,lp);
    auto tab=(DocumentTab*)data;
    if((msg==WM_COPY||msg==WM_CUT)&&tab&&tab->visual){
        CHARRANGE range;SendMessageW(hwnd,EM_EXGETSEL,0,(LPARAM)&range);if(range.cpMin==range.cpMax)return 0;
        WString value;if(!ReadEditorText(hwnd,value,GT_SELECTION|GT_NOHIDDENTEXT|GT_USECRLF))return 0;
        if (CopyUnicodeText(hwnd, value) && msg == WM_CUT) SendMessageW(hwnd,EM_REPLACESEL,TRUE,(LPARAM)L"");
        return 0;
    }
    return DefSubclassProc(hwnd,msg,wp,lp);
}
