#include <Windows.h>
#include <urlmon.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cwctype>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

#include "DesktopZenz.h"
#include "../ZenzProtocol.h"
#include "../ZenzPipeSecurity.h"

namespace
{
// One absolute deadline per read/write phase. All pipe handles are overlapped.
thread_local ULONGLONG ioDeadline=0;
bool Transfer(HANDLE handle,void* data,size_t bytes,bool write){
    auto p=static_cast<BYTE*>(data);
    while(bytes){
        const auto now=GetTickCount64();if(now>=ioDeadline)return false;
        OVERLAPPED ov{};ov.hEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);if(!ov.hEvent)return false;
        DWORD done=0;const DWORD count=static_cast<DWORD>((std::min)(bytes,size_t(32768)));
        BOOL ok=write?WriteFile(handle,p,count,&done,&ov):ReadFile(handle,p,count,&done,&ov);
        if(!ok&&GetLastError()==ERROR_IO_PENDING){
            const auto tick=GetTickCount64();auto remaining=tick<ioDeadline?ioDeadline-tick:0;
            if(WaitForSingleObject(ov.hEvent,static_cast<DWORD>((std::min)(remaining,ULONGLONG(60000))))==WAIT_OBJECT_0)ok=GetOverlappedResult(handle,&ov,&done,FALSE);
            else {CancelIoEx(handle,&ov);GetOverlappedResult(handle,&ov,&done,TRUE);ok=FALSE;}
        }
        CloseHandle(ov.hEvent);if(!ok||!done||done>count)return false;p+=done;bytes-=done;
    }return true;
}
bool ReadAll(HANDLE h,void* d,size_t n){return Transfer(h,d,n,false);}
bool WriteAll(HANDLE h,const void* d,size_t n){return Transfer(h,const_cast<void*>(d),n,true);}
bool ReadWideString(HANDLE handle, std::uint32_t charCount, std::wstring* value)
{
    value->clear();
    if (charCount == 0)
    {
        return true;
    }

    value->resize(charCount);
    if(!ReadAll(handle, value->data(), static_cast<size_t>(charCount) * sizeof(wchar_t)))return false;
    for(size_t i=0;i<value->size();++i){unsigned c=(*value)[i];if(!c)return false;if(c>=0xd800&&c<=0xdbff){if(++i==value->size()||(*value)[i]<0xdc00||(*value)[i]>0xdfff)return false;}else if(c>=0xdc00&&c<=0xdfff)return false;}return true;
}

bool WriteWideString(HANDLE handle, const std::wstring& value)
{
    if (value.empty())
    {
        return true;
    }

    return WriteAll(handle, value.data(), value.size() * sizeof(wchar_t));
}

bool WriteResponse(HANDLE pipe, ZenzProtocol::Status status, const std::wstring& value)
{
    ioDeadline=GetTickCount64()+1000;
    if(value.size()>4096)return false;
    ZenzProtocol::ResponseHeader response;
    response.status = static_cast<std::uint32_t>(status);
    response.resultChars = static_cast<std::uint32_t>(value.size());
    return WriteAll(pipe, &response, sizeof(response)) && WriteWideString(pipe, value);
}

constexpr unsigned kMaxClients=4;
std::atomic<unsigned> activeClients{0};
bool ClientGone(HANDLE pipe){DWORD available=0;return !PeekNamedPipe(pipe,nullptr,0,nullptr,&available,nullptr);}

std::wstring TrimWide(const std::wstring& value)
{
    size_t start = 0;
    while (start < value.size() && iswspace(value[start]) != 0)
    {
        ++start;
    }

    size_t end = value.size();
    while (end > start && iswspace(value[end - 1]) != 0)
    {
        --end;
    }

    return value.substr(start, end - start);
}

bool StartsWithInsensitive(const std::wstring& value, const std::wstring& prefix)
{
    return value.size() >= prefix.size() &&
        CompareStringOrdinal(
            value.c_str(),
            static_cast<int>(prefix.size()),
            prefix.c_str(),
            static_cast<int>(prefix.size()),
            TRUE) == CSTR_EQUAL;
}

bool ContainsInsensitive(const std::wstring& value, const std::wstring& fragment)
{
    if (fragment.empty() || value.size() < fragment.size())
    {
        return false;
    }

    for (size_t index = 0; index + fragment.size() <= value.size(); ++index)
    {
        if (CompareStringOrdinal(
                value.c_str() + index,
                static_cast<int>(fragment.size()),
                fragment.c_str(),
                static_cast<int>(fragment.size()),
                TRUE) == CSTR_EQUAL)
        {
            return true;
        }
    }

    return false;
}

std::string WideToUtf8(const std::wstring& value)
{
    if (value.empty())
    {
        return std::string();
    }

    const int size = WideCharToMultiByte(CP_UTF8, 0, value.c_str(), static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if (size <= 0)
    {
        return std::string();
    }

    std::string utf8(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.c_str(), static_cast<int>(value.size()), utf8.data(), size, nullptr, nullptr);
    return utf8;
}

std::wstring Utf8ToWide(const std::string& value)
{
    if (value.empty())
    {
        return std::wstring();
    }

    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.c_str(), static_cast<int>(value.size()), nullptr, 0);
    if (size <= 0)
    {
        return std::wstring();
    }

    std::wstring wide(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.c_str(), static_cast<int>(value.size()), wide.data(), size);
    return wide;
}

std::wstring Utf8ToWideLossy(const std::string& value)
{
    if (value.empty())
    {
        return std::wstring();
    }

    const int size = MultiByteToWideChar(CP_UTF8, 0, value.c_str(), static_cast<int>(value.size()), nullptr, 0);
    if (size <= 0)
    {
        return std::wstring();
    }

    std::wstring wide(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, value.c_str(), static_cast<int>(value.size()), wide.data(), size);
    return wide;
}

std::wstring UrlEncodePathComponent(const std::wstring& value)
{
    static constexpr char kHex[] = "0123456789ABCDEF";

    const std::string utf8 = WideToUtf8(value);
    std::string encoded;
    encoded.reserve(utf8.size() * 3);
    for (unsigned char byte : utf8)
    {
        if ((byte >= 'A' && byte <= 'Z') ||
            (byte >= 'a' && byte <= 'z') ||
            (byte >= '0' && byte <= '9') ||
            byte == '-' ||
            byte == '_' ||
            byte == '.' ||
            byte == '~')
        {
            encoded.push_back(static_cast<char>(byte));
        }
        else
        {
            encoded.push_back('%');
            encoded.push_back(kHex[(byte >> 4) & 0x0F]);
            encoded.push_back(kHex[byte & 0x0F]);
        }
    }

    return Utf8ToWideLossy(encoded);
}

void ReplaceFirstInsensitive(std::wstring* value, const std::wstring& from, const std::wstring& to)
{
    if (value == nullptr || from.empty() || value->size() < from.size())
    {
        return;
    }

    for (size_t index = 0; index + from.size() <= value->size(); ++index)
    {
        if (CompareStringOrdinal(
                value->c_str() + index,
                static_cast<int>(from.size()),
                from.c_str(),
                static_cast<int>(from.size()),
                TRUE) == CSTR_EQUAL)
        {
            value->replace(index, from.size(), to);
            return;
        }
    }
}

std::wstring ResolveModelDownloadUrl(const std::wstring& modelPath, const std::wstring& modelRepo)
{
    std::wstring url = TrimWide(modelRepo);
    if (url.empty())
    {
        return L"";
    }

    const std::wstring fileName = std::filesystem::path(modelPath).filename().wstring();
    if (fileName.empty())
    {
        return L"";
    }

    while (!url.empty() && url.back() == L'/')
    {
        url.pop_back();
    }

    ReplaceFirstInsensitive(&url, L"/blob/", L"/resolve/");
    ReplaceFirstInsensitive(&url, L"/tree/", L"/resolve/");

    if (ContainsInsensitive(url, L".gguf"))
    {
        return url;
    }

    if (ContainsInsensitive(url, L"/resolve/"))
    {
        return url + L"/" + UrlEncodePathComponent(fileName) + L"?download=true";
    }

    if (StartsWithInsensitive(url, L"http://") || StartsWithInsensitive(url, L"https://"))
    {
        return url + L"/resolve/main/" + UrlEncodePathComponent(fileName) + L"?download=true";
    }

    return L"";
}

bool DownloadFileToPath(const std::wstring& url, const std::filesystem::path& destination)
{
    if (url.empty() || destination.empty())
    {
        return false;
    }

    std::error_code ec;
    std::filesystem::create_directories(destination.parent_path(), ec);
    if (ec)
    {
        return false;
    }

    const std::filesystem::path tempPath = destination.wstring() + L".download";
    std::filesystem::remove(tempPath, ec);
    ec.clear();

    const HRESULT hr = URLDownloadToFileW(nullptr, url.c_str(), tempPath.c_str(), 0, nullptr);
    if (FAILED(hr))
    {
        std::filesystem::remove(tempPath, ec);
        return false;
    }

    if (!MoveFileExW(tempPath.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        std::filesystem::remove(tempPath, ec);
        return false;
    }

    return std::filesystem::exists(destination, ec) && !ec;
}

bool EnsureModelFileExists(const std::wstring& modelPath, const std::wstring& modelRepo)
{
    std::error_code ec;
    const std::filesystem::path path(modelPath);
    if (std::filesystem::exists(path, ec) && !ec)
    {
        return true;
    }

    const std::wstring downloadUrl = ResolveModelDownloadUrl(modelPath, modelRepo);
    if (downloadUrl.empty())
    {
        return false;
    }

    return DownloadFileToPath(downloadUrl, path);
}

std::string PreprocessText(std::string text)
{
    std::string out;
    out.reserve(text.size() + 8);
    for (char ch : text)
    {
        if (ch == ' ')
        {
            out.append("\xE3\x80\x80");
        }
        else if (ch != '\r' && ch != '\n')
        {
            out.push_back(ch);
        }
    }

    return out;
}

std::string HiraganaToKatakanaUtf8(const std::string& utf8)
{
    std::string out;
    out.reserve(utf8.size());

    const unsigned char* p = reinterpret_cast<const unsigned char*>(utf8.data());
    const size_t n = utf8.size();
    size_t i = 0;

    auto appendUtf8 = [&](uint32_t cp)
    {
        if (cp <= 0x7F)
        {
            out.push_back(static_cast<char>(cp));
        }
        else if (cp <= 0x7FF)
        {
            out.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
        else if (cp <= 0xFFFF)
        {
            out.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
        else
        {
            out.push_back(static_cast<char>(0xF0 | ((cp >> 18) & 0x07)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    };

    auto decodeOne = [&](uint32_t& cp, size_t& adv) -> bool
    {
        adv = 0;
        if (i >= n)
        {
            return false;
        }

        const unsigned char c0 = p[i];
        if (c0 < 0x80)
        {
            cp = c0;
            adv = 1;
            return true;
        }
        if ((c0 & 0xE0) == 0xC0 && i + 1 < n)
        {
            cp = ((c0 & 0x1F) << 6) | (p[i + 1] & 0x3F);
            adv = 2;
            return true;
        }
        if ((c0 & 0xF0) == 0xE0 && i + 2 < n)
        {
            cp = ((c0 & 0x0F) << 12) | ((p[i + 1] & 0x3F) << 6) | (p[i + 2] & 0x3F);
            adv = 3;
            return true;
        }
        if ((c0 & 0xF8) == 0xF0 && i + 3 < n)
        {
            cp = ((c0 & 0x07) << 18) | ((p[i + 1] & 0x3F) << 12) | ((p[i + 2] & 0x3F) << 6) | (p[i + 3] & 0x3F);
            adv = 4;
            return true;
        }
        return false;
    };

    while (i < n)
    {
        uint32_t cp = 0;
        size_t adv = 0;
        if (!decodeOne(cp, adv) || adv == 0)
        {
            out.push_back(static_cast<char>(p[i]));
            ++i;
            continue;
        }

        if (0x3041 <= cp && cp <= 0x3096)
        {
            cp += 0x60;
        }

        appendUtf8(cp);
        i += adv;
    }

    return out;
}

std::string BuildPrompt(const std::string& leftContextUtf8, const std::string& inputHiraUtf8)
{
    const std::string inputTag = "\xEE\xB8\x80";
    const std::string outputTag = "\xEE\xB8\x81";
    const std::string contextTag = "\xEE\xB8\x82";

    std::string prompt;
    if (!leftContextUtf8.empty())
    {
        prompt = contextTag + leftContextUtf8 + inputTag + HiraganaToKatakanaUtf8(inputHiraUtf8) + outputTag;
    }
    else
    {
        prompt = inputTag + HiraganaToKatakanaUtf8(inputHiraUtf8) + outputTag;
    }

    return PreprocessText(prompt);
}

struct ModelRuntime {
    std::wstring currentModelPath;
    std::timed_mutex mutex;
    ~ModelRuntime(){desktop_zenz::close();}
    bool LoadLocked(const std::wstring& modelPath) {
        if (!currentModelPath.empty() && currentModelPath==modelPath) return true;
        currentModelPath.clear();
        std::error_code ec; if(!std::filesystem::is_regular_file(modelPath,ec)) return false;
        auto threads=static_cast<int>((std::min)(DWORD{8},(std::max)(DWORD{1},GetActiveProcessorCount(ALL_PROCESSOR_GROUPS))));
        if (!desktop_zenz::load(WideToUtf8(modelPath),threads,0)) return false;
        currentModelPath=modelPath;return true;
    }
    bool EnsureLoaded(const std::wstring& modelPath,const std::wstring&) {std::unique_lock<std::timed_mutex> lock(mutex,std::defer_lock);return lock.try_lock_for(std::chrono::milliseconds(200))&&LoadLocked(modelPath);}
    std::wstring Generate(const std::wstring& modelPath,const std::wstring&,const std::wstring& leftContext,const std::wstring& rightContext,const std::wstring& reading,HANDLE pipe,DWORD timeoutMs) {
        const auto start=GetTickCount64();
        auto cancel=[=]{return GetTickCount64()-start>=timeoutMs||ClientGone(pipe);};
        std::unique_lock<std::timed_mutex> lock(mutex,std::defer_lock); while(!lock.try_lock_for(std::chrono::milliseconds(10))){if(cancel())return {};} if(cancel()||!LoadLocked(modelPath)||cancel())return {};
        auto output=desktop_zenz::generate(WideToUtf8(leftContext),WideToUtf8(rightContext),WideToUtf8(reading),{},{},{},{},cancel);
        return cancel()?std::wstring():Utf8ToWide(output);
    }
};

ModelRuntime& GetRuntime()
{
    static ModelRuntime runtime;
    return runtime;
}

bool HandleClient(HANDLE pipe)
{
    ioDeadline=GetTickCount64()+2000;
    ZenzProtocol::RequestHeader request = {};
    if (!ReadAll(pipe, &request, sizeof(request)) || request.version != ZenzProtocol::kVersion ||
        request.readingChars>4096 || request.leftContextChars>4096 || request.rightContextChars>4096 || request.modelPathChars>32768 || request.modelRepoChars>4096 ||
        (request.command!=static_cast<uint32_t>(ZenzProtocol::Command::Generate) && request.command!=static_cast<uint32_t>(ZenzProtocol::Command::WarmUp)))
    {
        return false;
    }

    std::wstring reading;
    std::wstring leftContext;
    std::wstring rightContext;
    std::wstring modelPath;
    std::wstring modelRepo;
    if (!ReadWideString(pipe, request.readingChars, &reading) ||
        !ReadWideString(pipe, request.leftContextChars, &leftContext) ||
        !ReadWideString(pipe, request.rightContextChars, &rightContext) ||
        !ReadWideString(pipe, request.modelPathChars, &modelPath) ||
        !ReadWideString(pipe, request.modelRepoChars, &modelRepo))
    {
        return false;
    }

    const std::wstring trimmedModelPath = TrimWide(modelPath);
    const std::wstring trimmedModelRepo = TrimWide(modelRepo);

    if (request.command == static_cast<std::uint32_t>(ZenzProtocol::Command::WarmUp))
    {
        return WriteResponse(
            pipe,
            GetRuntime().EnsureLoaded(trimmedModelPath, trimmedModelRepo) ? ZenzProtocol::Status::Ok : ZenzProtocol::Status::Error,
            std::wstring());
    }

    if(reading.empty()||request.timeoutMs==0||request.timeoutMs>60000)return false;
    const std::wstring generated = GetRuntime().Generate(
        trimmedModelPath,
        trimmedModelRepo,
        leftContext,
        rightContext,
        reading,
        pipe,
        request.timeoutMs);
    return WriteResponse(
        pipe,
        generated.empty() ? ZenzProtocol::Status::Error : ZenzProtocol::Status::Ok,
        generated);
}
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    // Do not let simultaneous launches create multiple inference runtimes in this session.
    const auto pipeName=ZenzPipeSecurity::PipeName(), mutexName=ZenzPipeSecurity::MutexName();
    ZenzPipeSecurity::UserOnlySecurity security;
    if(pipeName.empty()||mutexName.empty()||!security.Get())return 1;
    HANDLE singleton=CreateMutexW(security.Get(),FALSE,mutexName.c_str());
    if(!singleton)return 1;
    if(GetLastError()==ERROR_ALREADY_EXISTS){CloseHandle(singleton);return 0;}
    struct SingletonGuard{HANDLE h;~SingletonGuard(){CloseHandle(h);}} guard{singleton};
    for (;;)
    {
        HANDLE pipe = CreateNamedPipeW(
            pipeName.c_str(),
            PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
            kMaxClients+1,
            32768,
            32768,
            0,
            security.Get());
        if (pipe == INVALID_HANDLE_VALUE)
        {
            if(GetLastError()==ERROR_PIPE_BUSY){Sleep(10);continue;}
            return 1;
        }

        OVERLAPPED ov{};ov.hEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        if(!ov.hEvent){CloseHandle(pipe);return 1;}
        BOOL connected=ConnectNamedPipe(pipe,&ov);if(!connected){const auto error=GetLastError();if(error==ERROR_PIPE_CONNECTED)connected=TRUE;else if(error==ERROR_IO_PENDING){DWORD transferred=0;connected=GetOverlappedResult(pipe,&ov,&transferred,TRUE);}}
        CloseHandle(ov.hEvent);
        if (connected && activeClients.load()<kMaxClients)
        {
            ++activeClients;
            try { std::thread([pipe]()
            {
                bool sent=false;try { sent=HandleClient(pipe); } catch (...) {}
                // FlushFileBuffers can wait indefinitely for a client that never reads.
                // Give a successful client a bounded opportunity to read and close.
                if(sent){auto until=GetTickCount64()+1000;while(GetTickCount64()<until&&!ClientGone(pipe))Sleep(5);}
                DisconnectNamedPipe(pipe);CloseHandle(pipe);--activeClients;
            }).detach(); } catch (...) { DisconnectNamedPipe(pipe);CloseHandle(pipe);--activeClients; }
            continue;
        }
        if(connected)DisconnectNamedPipe(pipe);CloseHandle(pipe);
        if(activeClients.load()>=kMaxClients)Sleep(10);
    }
}
