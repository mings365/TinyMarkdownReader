#include "../core/language.h"
#include "../io/file_io.h"
#include "file_association.h"
#include <shellapi.h>
#include <shlobj.h>

namespace {
LSTATUS SetValue(HKEY root,const wchar_t* path,const wchar_t* name,const wchar_t* value,DWORD type=REG_SZ){
    HKEY key=nullptr;LSTATUS result=RegCreateKeyExW(root,path,0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr);
    if(result!=ERROR_SUCCESS)return result;
    result=RegSetValueExW(key,name,0,type,(const BYTE*)value,value?(DWORD)((wcslen(value)+1)*sizeof(wchar_t)):0);
    RegCloseKey(key);return result;
}
}

LSTATUS RegisterMarkdownFileType(HKEY userRoot,const wchar_t* executable){
    if(!userRoot||!executable||!*executable)return ERROR_INVALID_PARAMETER;
    for(const wchar_t* p=executable;*p;++p)if(*p==L'"')return ERROR_INVALID_NAME;
    WString command(L"\"");command.append(executable);command.append(L"\" \"%1\"");
    struct Value{const wchar_t* path;const wchar_t* name;const wchar_t* text;};
    const Value values[]={
        {L"Software\\Classes\\TinyMarkdownReader.Markdown",nullptr,Tr(L"Markdown 文档",L"Markdown document")},
        {L"Software\\Classes\\TinyMarkdownReader.Markdown\\Application",L"ApplicationName",L"Tiny Markdown Reader"},
        {L"Software\\Classes\\TinyMarkdownReader.Markdown\\shell\\open\\command",nullptr,command.c_str()},
        {L"Software\\TinyMarkdownReader\\Capabilities",L"ApplicationName",L"Tiny Markdown Reader"},
        {L"Software\\TinyMarkdownReader\\Capabilities",L"ApplicationDescription",Tr(L"小巧、高效的 Markdown 阅读与编辑工具。",L"A small, fast Markdown reader and editor.")},
        {L"Software\\TinyMarkdownReader\\Capabilities\\FileAssociations",L".md",L"TinyMarkdownReader.Markdown"}
    };
    for(const auto& value:values){LSTATUS result=SetValue(userRoot,value.path,value.name,value.text);if(result!=ERROR_SUCCESS)return result;}
    LSTATUS result=SetValue(userRoot,L"Software\\Classes\\.md\\OpenWithProgids",L"TinyMarkdownReader.Markdown",nullptr,REG_NONE);
    if(result!=ERROR_SUCCESS)return result;
    // Also advertise the executable to the native Open With picker.
    const wchar_t* name=FileName(executable);
    WString application(L"Software\\Classes\\Applications\\");application.append(name);
    result=SetValue(userRoot,application.c_str(),L"FriendlyAppName",L"Tiny Markdown Reader");
    if(result!=ERROR_SUCCESS)return result;
    WString open(application);open.append(L"\\shell\\open\\command");
    result=SetValue(userRoot,open.c_str(),nullptr,command.c_str());if(result!=ERROR_SUCCESS)return result;
    application.append(L"\\SupportedTypes");result=SetValue(userRoot,application.c_str(),L".md",L"");
    if(result!=ERROR_SUCCESS)return result;
    // Publish only after the command and capabilities exist. Existing .md defaults/UserChoice remain untouched.
    return SetValue(userRoot,L"Software\\RegisteredApplications",L"Tiny Markdown Reader",L"Software\\TinyMarkdownReader\\Capabilities");
}

bool OpenMarkdownDefaultSettings(HWND owner){
    WString executable=ProgramPath();
    if(executable.empty()){MessageBoxW(owner,Tr(L"无法获取程序位置。",L"Cannot locate the application."),L"Tiny Markdown Reader",MB_OK|MB_ICONERROR);return false;}
    if(RegisterMarkdownFileType(HKEY_CURRENT_USER,executable.c_str())!=ERROR_SUCCESS){
        MessageBoxW(owner,Tr(L"无法登记 .md 打开方式，请检查当前账户权限。",L"Cannot register the .md file type. Check your account permissions."),L"Tiny Markdown Reader",MB_OK|MB_ICONERROR);return false;
    }
    SHChangeNotify(SHCNE_ASSOCCHANGED,SHCNF_IDLIST,nullptr,nullptr);
    auto opened=ShellExecuteW(owner,L"open",L"ms-settings:defaultapps?registeredAppUser=Tiny%20Markdown%20Reader",nullptr,nullptr,SW_SHOWNORMAL);
    if((INT_PTR)opened<=32)opened=ShellExecuteW(owner,L"open",L"ms-settings:defaultapps",nullptr,nullptr,SW_SHOWNORMAL);
    if((INT_PTR)opened>32)return true;
    MessageBoxW(owner,Tr(L"无法打开系统设置。请手动进入 Windows“设置 → 应用 → 默认应用”，为 .md 选择 Tiny Markdown Reader。",L"Cannot open Settings. Go to Windows Settings > Apps > Default Apps and choose Tiny Markdown Reader for .md."),L"Tiny Markdown Reader",MB_OK|MB_ICONWARNING);
    return false;
}
