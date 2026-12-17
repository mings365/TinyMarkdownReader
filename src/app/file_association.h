#pragma once
#include "../core/types.h"

// Paths are relative to a user hive; tests supply a disposable subtree instead of HKCU.
LSTATUS RegisterMarkdownFileType(HKEY userRoot, const wchar_t* executable);
bool OpenMarkdownDefaultSettings(HWND owner);
