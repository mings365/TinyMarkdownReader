#pragma once
#include "types.h"

enum class Language { System, Chinese, English };
extern bool g_english;
__attribute__((noinline)) inline const wchar_t* Tr(const wchar_t* chinese,const wchar_t* english){return g_english?english:chinese;}
Language GetLanguage();
bool IsEnglish(Language language,LANGID systemLanguage);
void SetLanguage(Language language);
Language ReadLanguage(const wchar_t* path);
bool WriteLanguage(const wchar_t* path,Language language);
WString ChooseSettingsPath(const wchar_t* executable,const wchar_t* localAppData);
void InitializeLanguage();
bool SaveLanguage();
