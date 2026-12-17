#include "../core/language.h"
#include "../io/file_io.h"
#include <shlobj.h>

bool g_english=false;
static Language selected=Language::System;
// Process-lifetime storage: no global string constructor or CRT startup.
static const wchar_t* settingsPath=nullptr;
Language GetLanguage(){return selected;}
bool IsEnglish(Language language,LANGID systemLanguage){
    return language==Language::English||(language==Language::System&&PRIMARYLANGID(systemLanguage)!=LANG_CHINESE);
}
void SetLanguage(Language language){selected=language;g_english=IsEnglish(language,GetUserDefaultUILanguage());}
Language ReadLanguage(const wchar_t* path){
    wchar_t value[32]={};
    if(path&&*path)GetPrivateProfileStringW(L"General",L"Language",L"system",value,32,path);
    if(lstrcmpiW(value,L"zh")==0)return Language::Chinese;
    if(lstrcmpiW(value,L"en")==0)return Language::English;
    return Language::System;
}
bool WriteLanguage(const wchar_t* path,Language language){
    return path&&*path&&WritePrivateProfileStringW(L"General",L"Language",language==Language::Chinese?L"zh":language==Language::English?L"en":L"system",path);
}
WString ChooseSettingsPath(const wchar_t* executable,const wchar_t* localAppData){
    WString path=ParentFolder(executable);
    if(!path.empty()){path.append(L"setting.ini");DWORD attr=GetFileAttributesW(path.c_str());
        if(attr!=INVALID_FILE_ATTRIBUTES&&!(attr&FILE_ATTRIBUTE_DIRECTORY))return path;
    }
    if(!localAppData||!*localAppData)return WString();
    path=localAppData;path.append(L"\\TinyMarkdownReader\\setting.ini");return path;
}
void InitializeLanguage(){
    WString executable=ProgramPath();
    const GUID localAppDataId={0xf1b32785,0x6fba,0x4fcf,{0x9d,0x55,0x7b,0x8e,0x7f,0x15,0x70,0x91}};
    PWSTR local=nullptr;SHGetKnownFolderPath(localAppDataId,KF_FLAG_DONT_VERIFY,nullptr,&local);
    WString path=ChooseSettingsPath(executable.c_str(),local);if(local)CoTaskMemFree(local);
    // app_start terminates with ExitProcess; free explicitly when reinitializing.
    MemFree((void*)settingsPath);auto owned=(wchar_t*)MemAlloc((path.length()+1)*sizeof(wchar_t));
    memcpy(owned,path.c_str(),(path.length()+1)*sizeof(wchar_t));settingsPath=owned;
    SetLanguage(ReadLanguage(settingsPath));
}
bool SaveLanguage(){
    if(!settingsPath||!*settingsPath)return false;
    WString folder=ParentFolder(settingsPath);
    if(!folder.empty()){folder.setLength(folder.length()-1);DWORD attr=GetFileAttributesW(folder.c_str());
        if(attr==INVALID_FILE_ATTRIBUTES&&!CreateDirectoryW(folder.c_str(),nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS)return false;
    }
    return WriteLanguage(settingsPath,selected);
}
