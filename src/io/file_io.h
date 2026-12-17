#pragma once
#include "../core/types.h"

enum class EncodingType {
    UTF8,
    UTF16LE,
    UTF16BE,
    UTF32LE,
    UTF32BE
};

enum class NewlineType {
    CRLF,
    LF
};

WString AbsolutePath(const wchar_t* path);
WString ProgramPath();
WString ParentFolder(const wchar_t* path);
const wchar_t* FileName(const wchar_t* path);

struct FileStamp {
    bool exists=false;
    DWORD volume=0;
    uint64_t id=0,size=0;
    FILETIME modified={};
    bool sameFile(const FileStamp& other) const;
    bool matches(const FileStamp& other) const;
};
// Success with exists=false means missing. Failure means the state is unknown.
bool ReadStamp(const wchar_t* path,FileStamp& stamp);
bool SamePath(const wchar_t* a,const wchar_t* b);
bool SameAbsoluteName(const wchar_t* a,const wchar_t* b);

struct DocumentData {
    WString text;
    EncodingType encoding = EncodingType::UTF8;
    bool hasBOM = false;
    NewlineType newline = NewlineType::CRLF;
    FileStamp stamp;
    bool isDirty = false;
    WString filePath;
};

// Pure buffer decode and validate
bool DecodeBytes(const uint8_t* data, size_t size, DocumentData& outDoc, WString& outError);

// Pure buffer encode
bool EncodeDocument(const wchar_t* text, size_t len, EncodingType enc, bool hasBOM, NewlineType newline, uint8_t** outData, size_t* outSize);

// File I/O
bool ReadAndDecodeFile(const wchar_t* path, DocumentData& outDoc, WString& outError);
bool TransactionalSaveFile(const wchar_t* targetPath, DocumentData& doc, bool* outConflictDetected, WString& outError);
#ifdef MDREADER_TESTS
extern void (*beforeSaveCommit)(const wchar_t*);
#endif

const wchar_t* GetEncodingName(EncodingType enc, bool hasBOM);
