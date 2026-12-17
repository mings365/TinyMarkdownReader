#include "../core/language.h"
#include "file_io.h"
#include "../core/memory.h"
#include <limits.h>

static bool ValidateUtf16Surrogates(const wchar_t* text, size_t len, size_t* pairs = nullptr) {
    size_t count = 0;
    for (size_t i = 0; i < len; ++i) {
        wchar_t ch = text[i];
        if (ch >= 0xD800 && ch <= 0xDBFF) {
            if (i + 1 >= len) return false;
            wchar_t low = text[i + 1];
            if (low < 0xDC00 || low > 0xDFFF) return false;
            ++count;
            i++;
        } else if (ch >= 0xDC00 && ch <= 0xDFFF) {
            return false; // Unpaired low surrogate
        }
    }
    if(pairs)*pairs=count;
    return true;
}

bool DecodeBytes(const uint8_t* data,size_t size,DocumentData& outDoc,WString& outError){
    outDoc.text.clear();outDoc.encoding=EncodingType::UTF8;outDoc.hasBOM=false;outDoc.newline=NewlineType::CRLF;
    if((!data&&size)||size>INT_MAX){outError=Tr(L"输入内容无效或超出大小限制。",L"Invalid input or size limit exceeded.");return false;}
    size_t offset=0;
    if(size>=4&&data[0]==0xff&&data[1]==0xfe&&data[2]==0&&data[3]==0){outDoc.encoding=EncodingType::UTF32LE;offset=4;}
    else if(size>=4&&data[0]==0&&data[1]==0&&data[2]==0xfe&&data[3]==0xff){outDoc.encoding=EncodingType::UTF32BE;offset=4;}
    else if(size>=3&&data[0]==0xef&&data[1]==0xbb&&data[2]==0xbf)offset=3;
    else if(size>=2&&data[0]==0xff&&data[1]==0xfe){outDoc.encoding=EncodingType::UTF16LE;offset=2;}
    else if(size>=2&&data[0]==0xfe&&data[1]==0xff){outDoc.encoding=EncodingType::UTF16BE;offset=2;}
    outDoc.hasBOM=offset!=0;if(size==offset)return true;
    const uint8_t* content=data+offset;size_t bytes=size-offset;
    if(outDoc.encoding==EncodingType::UTF8){
        // Windows 10/11 validate Unicode scalar values, overlong sequences and truncation.
        int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,(const char*)content,(int)bytes,nullptr,0);
        if(count<=0){outError=Tr(L"文件不是有效的 UTF-8，请转换为 UTF-8 后重试。",L"Invalid UTF-8 file. Convert it to UTF-8 and try again.");return false;}
        outDoc.text.reserve(count);
        if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,(const char*)content,(int)bytes,outDoc.text.data(),count)!=count){outError=Tr(L"UTF-8 解码失败。",L"UTF-8 decoding failed.");return false;}
        outDoc.text.setLength(count);
    }else if(outDoc.encoding==EncodingType::UTF16LE||outDoc.encoding==EncodingType::UTF16BE){
        if(bytes%2){outError=Tr(L"UTF-16 文件不完整或编码无效。",L"Incomplete or invalid UTF-16 file.");return false;}
        size_t count=bytes/2;outDoc.text.reserve(count);bool big=outDoc.encoding==EncodingType::UTF16BE;
        for(size_t i=0;i<count;++i){auto p=content+i*2;outDoc.text.data()[i]=(wchar_t)(big?((unsigned)p[0]<<8)|p[1]:((unsigned)p[1]<<8)|p[0]);}
        outDoc.text.setLength(count);
        if(!ValidateUtf16Surrogates(outDoc.text.c_str(),count)){outError=Tr(L"UTF-16 编码无效。",L"Invalid UTF-16 encoding.");outDoc.text.clear();return false;}
    }else{
        if(bytes%4){outError=Tr(L"UTF-32 文件不完整或编码无效。",L"Incomplete or invalid UTF-32 file.");return false;}
        outDoc.text.reserve(bytes/2);bool big=outDoc.encoding==EncodingType::UTF32BE;
        for(size_t i=0;i<bytes;i+=4){auto p=content+i;
            uint32_t scalar=big?((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3]:((uint32_t)p[3]<<24)|((uint32_t)p[2]<<16)|((uint32_t)p[1]<<8)|p[0];
            if(scalar>0x10ffff||(scalar>=0xd800&&scalar<=0xdfff)){outError=Tr(L"UTF-32 编码无效。",L"Invalid UTF-32 encoding.");outDoc.text.clear();return false;}
            if(scalar<=0xffff)outDoc.text.append((wchar_t)scalar);
            else{scalar-=0x10000;outDoc.text.append((wchar_t)(0xd800+(scalar>>10)));outDoc.text.append((wchar_t)(0xdc00+(scalar&0x3ff)));}
        }
    }
    bool crlf=false;
    for(size_t i=0;i<outDoc.text.length();++i){wchar_t c=outDoc.text[i];if(!c){outError=Tr(L"文件包含不支持的空字符。",L"The file contains unsupported null characters.");outDoc.text.clear();return false;}if(c==L'\r'&&i+1<outDoc.text.length()&&outDoc.text[i+1]==L'\n')crlf=true;}
    outDoc.newline=crlf?NewlineType::CRLF:NewlineType::LF;return true;
}
bool EncodeDocument(const wchar_t* text, size_t len, EncodingType enc, bool hasBOM, NewlineType newline, uint8_t** outData, size_t* outSize) {
    if (!outData || !outSize) return false;
    *outData = nullptr;
    *outSize = 0;

    if ((!text && len > 0) || len > INT_MAX) {
        return false;
    }

    size_t pairs=0;
    if (len > 0 && !ValidateUtf16Surrogates(text, len, &pairs)) {
        return false;
    }

    bool convert=false;
    for(size_t i=0;i<len;++i){
        if(text[i]==L'\r'){
            if(newline==NewlineType::LF||i+1==len||text[i+1]!=L'\n'){convert=true;break;}
            ++i;
        }else if(text[i]==L'\n'&&newline==NewlineType::CRLF){convert=true;break;}
    }
    // Most editor snapshots already have the requested line endings; keep them as a view.
    Vector<wchar_t> normalized;
    if(convert){
        normalized.reserve(len + len / 10 + 4);

        for (size_t i = 0; i < len; ++i) {
            wchar_t ch = text[i];
            if (ch == L'\r' || ch == L'\n') {
                if (ch == L'\r' && i + 1 < len && text[i + 1] == L'\n') {
                    i++;
                }
                if (newline == NewlineType::CRLF) {
                    normalized.push_back(L'\r');
                }
                normalized.push_back(L'\n');
            } else {
                normalized.push_back(ch);
            }
        }
        }

    const wchar_t* normPtr = convert?normalized.data():text;
    size_t normLen = convert?normalized.size():len;
    if (normLen > INT_MAX) return false;

    if (enc == EncodingType::UTF8) {
        int utf8Len = 0;
        if (normLen > 0) {
            utf8Len = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, normPtr, (int)normLen, NULL, 0, NULL, NULL);
            if (utf8Len <= 0) return false;
        }
        size_t bomSize = hasBOM ? 3 : 0;
        size_t total = bomSize + (size_t)utf8Len;
        uint8_t* buf = (uint8_t*)MemAlloc(total ? total : 1);
        if (hasBOM) {
            buf[0] = 0xEF; buf[1] = 0xBB; buf[2] = 0xBF;
        }
        if (utf8Len > 0) {
            int ret = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, normPtr, (int)normLen, (char*)(buf + bomSize), utf8Len, NULL, NULL);
            if (ret <= 0) {
                MemFree(buf);
                return false;
            }
        }
        *outData = buf;
        *outSize = total;
        return true;
    }

    bool utf32=enc==EncodingType::UTF32LE||enc==EncodingType::UTF32BE;
    if(!utf32&&enc!=EncodingType::UTF16LE&&enc!=EncodingType::UTF16BE)return false;
    bool big=enc==EncodingType::UTF16BE||enc==EncodingType::UTF32BE;
    size_t units=utf32?normLen-pairs:normLen;
    size_t width=utf32?4:2,total=(units+(hasBOM?1:0))*width;
    auto buffer=(uint8_t*)MemAlloc(total?total:1);auto cursor=buffer;
    if(hasBOM){for(size_t i=0;i<width;++i)buffer[big?width-i-1:i]=(uint8_t)(0xfeffu>>(i*8));cursor+=width;}
    if(!utf32){
        if(!big){if(normLen)memcpy(cursor,normPtr,normLen*2);}
        else for(size_t i=0;i<normLen;++i){uint16_t value=(uint16_t)((normPtr[i]>>8)|(normPtr[i]<<8));memcpy(cursor,&value,2);cursor+=2;}
    }else for(size_t i=0;i<normLen;++i){uint32_t scalar=normPtr[i];
        if(scalar>=0xd800&&scalar<=0xdbff){wchar_t low=normPtr[++i];scalar=0x10000+((scalar-0xd800)<<10)+(low-0xdc00);}
        uint32_t value=big?((scalar>>24)|((scalar>>8)&0xff00)|((scalar<<8)&0xff0000)|(scalar<<24)):scalar;
        memcpy(cursor,&value,4);cursor+=4;
    }
    *outData=buffer;*outSize=total;return true;
}
const wchar_t* FileName(const wchar_t* path){
    const wchar_t* name=path;
    for(auto p=path;*p;++p)if(*p==L'\\'||*p==L'/')name=p+1;
    return name;
}

WString ParentFolder(const wchar_t* path){return WString(path,FileName(path)-path);}

WString ProgramPath(){
    WString path;path.reserve(32768);
    DWORD n=GetModuleFileNameW(nullptr,path.data(),32768);
    if(n && n<32768)path.setLength(n);else path.clear();
    return path;
}

WString AbsolutePath(const wchar_t* path){
    if(!path||!*path)return {};
    DWORD n=GetFullPathNameW(path,0,nullptr,nullptr);
    if(!n)return {};
    WString result;result.reserve(n);
    DWORD len=GetFullPathNameW(path,n,result.data(),nullptr);
    if(!len||len>=n)return {};
    result.setLength(len);return result;
}

static bool HandleStamp(HANDLE file,FileStamp& stamp){
    BY_HANDLE_FILE_INFORMATION info={};
    if(!GetFileInformationByHandle(file,&info) || (info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY))return false;
    stamp={true,info.dwVolumeSerialNumber,((uint64_t)info.nFileIndexHigh<<32)|info.nFileIndexLow,
        ((uint64_t)info.nFileSizeHigh<<32)|info.nFileSizeLow,info.ftLastWriteTime};
    return true;
}

bool ReadStamp(const wchar_t* path,FileStamp& stamp){
    stamp={};
    HANDLE file=CreateFileW(path,FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
        nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE){
        DWORD error=GetLastError();
        return error==ERROR_FILE_NOT_FOUND||error==ERROR_PATH_NOT_FOUND;
    }
    bool ok=HandleStamp(file,stamp);CloseHandle(file);return ok;
}

bool FileStamp::sameFile(const FileStamp& s) const{
    return exists && s.exists && volume==s.volume && id==s.id;
}
bool FileStamp::matches(const FileStamp& s) const{
    if(!exists)return !s.exists;
    return sameFile(s) && size==s.size && !CompareFileTime(&modified,&s.modified);
}
bool SameAbsoluteName(const wchar_t* a,const wchar_t* b){
    return a && *a && b && *b && CompareStringOrdinal(a,-1,b,-1,TRUE)==CSTR_EQUAL;
}
bool SamePath(const wchar_t* a,const wchar_t* b){
    if(!a||!*a||!b||!*b)return false;
    WString x=AbsolutePath(a),y=AbsolutePath(b);
    if(SameAbsoluteName(x.c_str(),y.c_str()))return true;
    FileStamp left,right;
    return ReadStamp(a,left)&&ReadStamp(b,right)&&left.sameFile(right);
}

bool ReadAndDecodeFile(const wchar_t* path, DocumentData& outDoc, WString& outError) {
    HANDLE hFile = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        outError = Tr(L"无法打开文件进行读取。",L"Cannot open the file for reading.");
        return false;
    }

    FileStamp initial;
    if (!HandleStamp(hFile,initial)) {
        CloseHandle(hFile);
        outError = Tr(L"无法获取文件大小。",L"Cannot read the file size.");
        return false;
    }

    // Reject extremely large files to prevent OOM
    if (initial.size > 128 * 1024 * 1024) { // 128MB limit
        CloseHandle(hFile);
        outError = Tr(L"文件过大（超过 128MB）。",L"The file exceeds the 128 MB limit.");
        return false;
    }

    size_t fileSize = (size_t)initial.size;
    uint8_t* buffer = (uint8_t*)MemAlloc(fileSize ? fileSize : 1);
    DWORD bytesRead = 0;
    BOOL readSuccess = TRUE;
    if (fileSize > 0) {
        readSuccess = ReadFile(hFile, buffer, (DWORD)fileSize, &bytesRead, NULL);
    }

    FileStamp finalStamp;
    if(!HandleStamp(hFile,finalStamp)||!initial.matches(finalStamp))readSuccess=FALSE;
    CloseHandle(hFile);

    if (!readSuccess || bytesRead != (DWORD)fileSize) {
        MemFree(buffer);
        outError = Tr(L"读取文件内容失败。",L"Cannot read the file.");
        return false;
    }

    bool decoded = DecodeBytes(buffer, fileSize, outDoc, outError);
    MemFree(buffer);

    if (!decoded) {
        return false;
    }

    outDoc.stamp = initial;
    outDoc.filePath = WString(path);
    outDoc.isDirty = false;
    return true;
}

#ifdef MDREADER_TESTS
void (*beforeSaveCommit)(const wchar_t*)=nullptr;
#endif

bool TransactionalSaveFile(const wchar_t* targetPath, DocumentData& doc, bool* outConflictDetected, WString& outError) {
    if(outConflictDetected)*outConflictDetected=false;
    auto unchanged=[&](){
        FileStamp now;
        if(!ReadStamp(targetPath,now)){
            outError=Tr(L"无法核实目标文件状态，保存已取消。",L"Cannot verify the destination. Save cancelled.");
            return false;
        }
        if(doc.stamp.matches(now))return true;
        if(outConflictDetected)*outConflictDetected=true;
        outError=Tr(L"目标文件已变化，请重新确认。",L"The destination changed. Please confirm again.");
        return false;
    };
    if(!unchanged())return false;

    // Generate temp file name in the same directory as targetPath
    WString tempPath(targetPath);
    tempPath.append(L".~tmp");
    DWORD tick = GetTickCount();
    wchar_t tickBuf[32];
    // Simple hex formatter
    for (int i = 7; i >= 0; --i) {
        int nibble = (tick >> (i * 4)) & 0xF;
        tickBuf[7 - i] = (wchar_t)(nibble < 10 ? (L'0' + nibble) : (L'A' + nibble - 10));
    }
    tickBuf[8] = L'\0';
    tempPath.append(tickBuf);

    HANDLE hTemp = CreateFileW(tempPath.c_str(), GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hTemp == INVALID_HANDLE_VALUE) {
        outError = Tr(L"创建用于保存的临时文件失败。",L"Cannot create a temporary file for saving.");
        return false;
    }

    uint8_t* encData = nullptr;
    size_t encSize = 0;
    if (!EncodeDocument(doc.text.c_str(), doc.text.length(), doc.encoding, doc.hasBOM, doc.newline, &encData, &encSize)) {
        CloseHandle(hTemp);
        DeleteFileW(tempPath.c_str());
        outError = Tr(L"文档编码失败。",L"Cannot encode the document.");
        return false;
    }

    DWORD written = 0;
    BOOL writeOk = TRUE;
    if (encSize > 0) {
        writeOk = WriteFile(hTemp, encData, (DWORD)encSize, &written, NULL);
    }
    BOOL flushOk = FlushFileBuffers(hTemp);
    CloseHandle(hTemp);
    MemFree(encData);

    if (!writeOk || written != (DWORD)encSize || !flushOk) {
        DeleteFileW(tempPath.c_str());
        outError = Tr(L"写入临时文件失败。",L"Cannot write the temporary file.");
        return false;
    }

    FileStamp writtenStamp;
#ifdef MDREADER_TESTS
    if(beforeSaveCommit)beforeSaveCommit(targetPath);
#endif
    if(!ReadStamp(tempPath.c_str(),writtenStamp)||!writtenStamp.exists){
        DeleteFileW(tempPath.c_str());
        outError=Tr(L"临时文件状态异常。",L"Cannot verify the temporary file.");return false;
    }
    if(!unchanged()){DeleteFileW(tempPath.c_str());return false;}
    if (doc.stamp.exists) {
        // Atomic ReplaceFileW preserves target security and fails gracefully if locked
        if (!ReplaceFileW(targetPath, tempPath.c_str(), NULL, REPLACEFILE_IGNORE_MERGE_ERRORS, NULL, NULL)) {
            DeleteFileW(tempPath.c_str());
            outError = Tr(L"无法保存文件，目标文件可能被占用或没有写入权限。",L"Cannot save the file. It may be in use or you may lack write permission.");
            return false;
        }
    } else {
        // Do not replace a file created after the last check.
        if (!MoveFileExW(tempPath.c_str(), targetPath, MOVEFILE_WRITE_THROUGH)) {
            DeleteFileW(tempPath.c_str());
            outError = Tr(L"无法保存到目标位置，请检查文件夹权限。",L"Cannot save to this location. Check folder permissions.");
            return false;
        }
    }

    doc.stamp=writtenStamp;
    return true;
}

const wchar_t* GetEncodingName(EncodingType enc, bool hasBOM) {
    switch (enc) {
        case EncodingType::UTF8:
            return hasBOM ? L"UTF-8 BOM" : L"UTF-8";
        case EncodingType::UTF16LE:
            return hasBOM ? L"UTF-16 LE BOM" : L"UTF-16 LE";
        case EncodingType::UTF16BE:
            return hasBOM ? L"UTF-16 BE BOM" : L"UTF-16 BE";
        case EncodingType::UTF32LE:
            return hasBOM ? L"UTF-32 LE BOM" : L"UTF-32 LE";
        case EncodingType::UTF32BE:
            return hasBOM ? L"UTF-32 BE BOM" : L"UTF-32 BE";
        default:
            return Tr(L"未知",L"Unknown");
    }
}
