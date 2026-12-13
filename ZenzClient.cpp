#include "ZenzClient.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

#include "SumireSettingsStore.h"
#include "ZenzProtocol.h"
#include "ZenzPipeSecurity.h"

namespace
{
// Bounded overlapped I/O: a stalled backend must not block the TSF host.
struct PipeIo {
    HANDLE pipe; ULONGLONG deadline; std::function<bool()> cancel;
    bool Transfer(void* data,size_t size,bool write) const {
        auto* p=static_cast<BYTE*>(data);
        while(size) {
            if((cancel&&cancel())||GetTickCount64()>=deadline)return false;
            OVERLAPPED ov{};ov.hEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);if(!ov.hEvent)return false;
            DWORD done=0,count=static_cast<DWORD>((std::min)(size,size_t(32768)));
            BOOL ok=write?WriteFile(pipe,p,count,&done,&ov):ReadFile(pipe,p,count,&done,&ov);
            if(!ok&&GetLastError()==ERROR_IO_PENDING) {
                for(;;) {
                    if((cancel&&cancel())||GetTickCount64()>=deadline) {
                        CancelIoEx(pipe,&ov);GetOverlappedResult(pipe,&ov,&done,TRUE);CloseHandle(ov.hEvent);return false;
                    }
                    auto wait=WaitForSingleObject(ov.hEvent,10);
                    if(wait==WAIT_OBJECT_0){ok=GetOverlappedResult(pipe,&ov,&done,FALSE);break;}
                    if(wait!=WAIT_TIMEOUT){CancelIoEx(pipe,&ov);GetOverlappedResult(pipe,&ov,&done,TRUE);break;}
                }
            }
            CloseHandle(ov.hEvent);if(!ok||!done||done>count)return false;p+=done;size-=done;
        }return true;
    }
    bool Write(const void* p,size_t n)const{return Transfer(const_cast<void*>(p),n,true);}
    bool Read(void* p,size_t n)const{return Transfer(p,n,false);}
    bool WriteString(const std::wstring& s)const{return Write(s.data(),s.size()*sizeof(wchar_t));}
    bool ReadString(uint32_t n,std::wstring& s)const{if(n>4096)return false;s.resize(n);return Read(s.data(),s.size()*sizeof(wchar_t));}
};

std::filesystem::path GetCurrentModuleDirectory()
{
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&GetCurrentModuleDirectory),
            &module))
    {
        return std::filesystem::current_path();
    }

    std::wstring path(MAX_PATH, L'\0');
    for (;;)
    {
        const DWORD length = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
        if (length == 0)
        {
            return std::filesystem::current_path();
        }

        if (length < path.size() - 1)
        {
            path.resize(length);
            return std::filesystem::path(path).parent_path();
        }

        path.resize(path.size() * 2);
    }
}

bool IsServiceEnabledInSettings()
{
    return SumireSettingsStore::Load().zenzServiceEnabled;
}


}

ZenzClient::ZenzClient(Config config)
    : _config(std::move(config))
{
}

std::wstring ZenzClient::Generate(
    const std::wstring& reading,
    const std::wstring& leftContext,
    DWORD timeoutMs,
    const std::function<bool()>& shouldCancel,const std::wstring& rightContext) const
{
    const auto modelPath=ResolveModelPath();
    if(!_config.enabled||!IsServiceEnabledInSettings()||reading.empty()||modelPath.empty()||reading.size()>4096||leftContext.size()>4096||rightContext.size()>4096||modelPath.size()>32768||_config.modelRepo.size()>4096||!timeoutMs)return {};
    const auto deadline=GetTickCount64()+timeoutMs;
    if((shouldCancel&&shouldCancel())||!EnsureServiceRunning((std::min)(timeoutMs,DWORD{250})))return {};
    if((shouldCancel&&shouldCancel())||GetTickCount64()>=deadline)return {};
    HANDLE pipe=CreateFileW(ZenzPipeSecurity::PipeName().c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED|SECURITY_SQOS_PRESENT|SECURITY_IDENTIFICATION,nullptr);
    if(pipe==INVALID_HANDLE_VALUE)return {};
    DWORD mode=PIPE_READMODE_BYTE;if(!SetNamedPipeHandleState(pipe,&mode,nullptr,nullptr)){CloseHandle(pipe);return {};}
    PipeIo io{pipe,deadline,shouldCancel};ZenzProtocol::RequestHeader request;
    request.readingChars=static_cast<uint32_t>(reading.size());request.leftContextChars=static_cast<uint32_t>(leftContext.size());request.rightContextChars=static_cast<uint32_t>(rightContext.size());request.modelPathChars=static_cast<uint32_t>(modelPath.size());request.modelRepoChars=static_cast<uint32_t>(_config.modelRepo.size());
    const auto now=GetTickCount64();if(now>=deadline){CloseHandle(pipe);return {};}
    request.timeoutMs=static_cast<DWORD>(deadline-now);ZenzProtocol::ResponseHeader response;std::wstring generated;
    bool ok=io.Write(&request,sizeof(request))&&io.WriteString(reading)&&io.WriteString(leftContext)&&io.WriteString(rightContext)&&io.WriteString(modelPath)&&io.WriteString(_config.modelRepo)&&io.Read(&response,sizeof(response))&&response.version==ZenzProtocol::kVersion&&response.status==static_cast<uint32_t>(ZenzProtocol::Status::Ok)&&io.ReadString(response.resultChars,generated);
    CloseHandle(pipe);return ok?generated:std::wstring();
}

void ZenzClient::WarmUpAsync() const
{
    const std::wstring modelPath = ResolveModelPath();
    if (!_config.enabled || !IsServiceEnabledInSettings() || modelPath.empty())
    {
        return;
    }

    static std::mutex warmUpMutex;
    static std::unordered_set<std::wstring> warmingModels;
    {
        std::lock_guard<std::mutex> lock(warmUpMutex);
        if (warmingModels.find(modelPath) != warmingModels.end())
        {
            return;
        }
        warmingModels.insert(modelPath);
    }

    struct Task { std::wstring modelPath; Config config; HMODULE module; };
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&GetCurrentModuleDirectory), &module)) {
        std::lock_guard<std::mutex> lock(warmUpMutex); warmingModels.erase(modelPath); return;
    }
    std::unique_ptr<Task> task;
    try { task = std::make_unique<Task>(Task{modelPath, _config, module}); } catch (...) {
        std::lock_guard<std::mutex> lock(warmUpMutex); warmingModels.erase(modelPath); FreeLibrary(module); return;
    }
    auto callback = [](PTP_CALLBACK_INSTANCE instance, void* context) noexcept {
        std::unique_ptr<Task> task(static_cast<Task*>(context));
        FreeLibraryWhenCallbackReturns(instance, task->module);
        const auto& modelPath = task->modelPath;
        const auto& config = task->config;
        try {
        ZenzClient client(config);
        if (client.EnsureServiceRunning(1500))
        {
            HANDLE pipe = CreateFileW(
                ZenzPipeSecurity::PipeName().c_str(),
                GENERIC_READ | GENERIC_WRITE,
                0,
                nullptr,
                OPEN_EXISTING,
                FILE_FLAG_OVERLAPPED|SECURITY_SQOS_PRESENT|SECURITY_IDENTIFICATION,
                nullptr);
            if (pipe != INVALID_HANDLE_VALUE)
            {
                ZenzProtocol::RequestHeader request;
                request.command = static_cast<std::uint32_t>(ZenzProtocol::Command::WarmUp);
                request.modelPathChars = static_cast<std::uint32_t>(modelPath.size());
                request.modelRepoChars = static_cast<std::uint32_t>(config.modelRepo.size());

                DWORD mode=PIPE_READMODE_BYTE;
                PipeIo io{pipe,GetTickCount64()+60000,{}};ZenzProtocol::ResponseHeader response;
                (void)(SetNamedPipeHandleState(pipe,&mode,nullptr,nullptr)&&io.Write(&request,sizeof(request))&&io.WriteString(modelPath)&&io.WriteString(config.modelRepo)&&io.Read(&response,sizeof(response))&&response.version==ZenzProtocol::kVersion&&response.status==static_cast<uint32_t>(ZenzProtocol::Status::Ok)&&response.resultChars==0);

                CloseHandle(pipe);
            }
        }

        } catch (...) {}
        // Only deduplicate concurrent warmups; allow a later retry after service restart.
        {
            std::lock_guard<std::mutex> lock(warmUpMutex);
            warmingModels.erase(modelPath);
        }
    };
    auto raw = task.release();
    if (!TrySubmitThreadpoolCallback(callback, raw, nullptr)) {
        task.reset(raw); FreeLibrary(module);
        std::lock_guard<std::mutex> lock(warmUpMutex); warmingModels.erase(modelPath);
    }
}

bool ZenzClient::IsEnabled() const
{
    return _config.enabled && IsServiceEnabledInSettings();
}

bool ZenzClient::EnsureServiceRunning(DWORD timeoutMs) const
{
    if(!timeoutMs||ZenzPipeSecurity::PipeName().empty())return false;
    const auto deadline=GetTickCount64()+timeoutMs;
    if(WaitNamedPipeW(ZenzPipeSecurity::PipeName().c_str(),NMPWAIT_NOWAIT))return true;
    // A busy existing server is not a reason to start another model process.
    auto error=GetLastError();
    if(error!=ERROR_FILE_NOT_FOUND)return false;
    const std::wstring servicePath=GetServiceExecutablePath();if(servicePath.empty())return false;
    static std::timed_mutex startMutex;
    std::unique_lock<std::timed_mutex> lock(startMutex,std::defer_lock);
    const auto now=GetTickCount64();if(now>=deadline||!lock.try_lock_for(std::chrono::milliseconds(deadline-now)))return false;
    if(WaitNamedPipeW(ZenzPipeSecurity::PipeName().c_str(),NMPWAIT_NOWAIT))return true;
    if(GetLastError()!=ERROR_FILE_NOT_FOUND||GetTickCount64()>=deadline)return false;
    STARTUPINFOW startupInfo{};startupInfo.cb=sizeof(startupInfo);PROCESS_INFORMATION processInfo{};
    std::wstring commandLine=L"\""+servicePath+L"\"";
    if(!CreateProcessW(servicePath.c_str(),commandLine.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&startupInfo,&processInfo))return false;
    CloseHandle(processInfo.hThread);CloseHandle(processInfo.hProcess);
    // WaitNamedPipe returns immediately while no instance exists; poll briefly for startup.
    while(GetTickCount64()<deadline){if(WaitNamedPipeW(ZenzPipeSecurity::PipeName().c_str(),NMPWAIT_NOWAIT))return true;Sleep(5);}return false;
}

std::wstring ZenzClient::GetServiceExecutablePath() const
{
    const std::filesystem::path moduleDirectory = GetCurrentModuleDirectory();
    const std::filesystem::path candidate = moduleDirectory / L"SumireZenzService.exe";
    std::error_code ec;
    if (std::filesystem::exists(candidate, ec) && !ec)
    {
        return candidate.wstring();
    }

    return L"";
}

std::wstring ZenzClient::ResolveModelPath() const
{
    if (!_config.modelPath.empty())
    {
        return _config.modelPath;
    }

    const std::filesystem::path moduleDirectory = GetCurrentModuleDirectory();
    if (_config.modelPreset == L"small")
    {
        return (moduleDirectory / L"models" / L"zenz-v3.1-small-gguf" / L"ggml-model-Q5_K_M.gguf").wstring();
    }

    if (_config.modelPreset == L"custom")
    {
        return L"";
    }

    return (moduleDirectory / L"models" / L"zenz-v3.2-xsmall-gguf" / L"ggml-model-Q5_K_M.gguf").wstring();
}
