#include "AndroidAi.h"
#include "AndroidJointPool.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <sstream>
#include <mutex>
#include <chrono>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "WindowsDeferredResult.h"
namespace {
struct H { HANDLE h=nullptr; ~H(){if(h&&h!=INVALID_HANDLE_VALUE)CloseHandle(h);} void close(){if(h&&h!=INVALID_HANDLE_VALUE)CloseHandle(h);h=nullptr;} };
std::wstring env(const wchar_t* key){DWORD n=GetEnvironmentVariableW(key,nullptr,0);if(!n)return {};std::wstring s(n,L'\0');DWORD len=GetEnvironmentVariableW(key,s.data(),n);if(!len||len>=n)return {};s.resize(len);return s;}
std::string utf8(const std::wstring& s){if(s.empty())return {};int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0,nullptr,nullptr);if(n<=0)return {};std::string out(n,'\0');WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),out.data(),n,nullptr,nullptr);return out;}
std::wstring wide(const std::string& s){if(s.empty())return {};int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0);if(n<=0)return {};std::wstring out(n,L'\0');MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),out.data(),n);return out;}
std::string hex(const std::string& s){static const char* d="0123456789abcdef";std::string out;for(unsigned char c:s){out+=d[c>>4];out+=d[c&15];}return out;}
int digit(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;}
std::string unhex(const std::string& s){if(s.size()%2||s.size()>32768)return {};std::string out;for(size_t i=0;i<s.size();i+=2){int a=digit(s[i]),b=digit(s[i+1]);if(a<0||b<0)return {};out+=char(a*16+b);}return out;}
// One resident child per host process, with a session-wide worker limit in the child.
// The static destructor only closes handles (no wait under DLL unload). EOF/idle releases the model.
struct ResidentWorker {
    std::timed_mutex mutex;
    H process, input, output;
    std::filesystem::path executable;
    ULONGLONG lastUsed=0;
    void stop(){if(process.h&&WaitForSingleObject(process.h,0)==WAIT_TIMEOUT)TerminateProcess(process.h,1);input.close();output.close();process.close();executable.clear();lastUsed=0;}
    bool start(const std::filesystem::path& exe){
        stop();SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};H readOut,writeOut,readIn,writeIn;
        if(!CreatePipe(&readOut.h,&writeOut.h,&sa,65536)||!CreatePipe(&readIn.h,&writeIn.h,&sa,65536)||!SetHandleInformation(readOut.h,HANDLE_FLAG_INHERIT,0)||!SetHandleInformation(writeIn.h,HANDLE_FLAG_INHERIT,0))return false;
        H nullErr;nullErr.h=CreateFileW(L"NUL",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);if(nullErr.h==INVALID_HANDLE_VALUE)return false;
        STARTUPINFOEXW si{};si.StartupInfo.cb=sizeof(si);si.StartupInfo.dwFlags=STARTF_USESTDHANDLES;si.StartupInfo.hStdInput=readIn.h;si.StartupInfo.hStdOutput=writeOut.h;si.StartupInfo.hStdError=nullErr.h;
        SIZE_T bytes=0;InitializeProcThreadAttributeList(nullptr,1,0,&bytes);if(!bytes)return false;std::vector<unsigned char> mem(bytes);si.lpAttributeList=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(mem.data());if(!InitializeProcThreadAttributeList(si.lpAttributeList,1,0,&bytes))return false;
        HANDLE handles[]={readIn.h,writeOut.h,nullErr.h};bool ok=UpdateProcThreadAttribute(si.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,handles,sizeof(handles),nullptr,nullptr)!=FALSE;
        PROCESS_INFORMATION pi{};std::wstring cmd=L"\""+exe.wstring()+L"\" --worker";
        if(ok)ok=CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW|EXTENDED_STARTUPINFO_PRESENT,nullptr,exe.parent_path().c_str(),&si.StartupInfo,&pi)!=FALSE;DeleteProcThreadAttributeList(si.lpAttributeList);if(!ok)return false;
        process.h=pi.hProcess;CloseHandle(pi.hThread);input.h=writeIn.h;writeIn.h=nullptr;output.h=readOut.h;readOut.h=nullptr;executable=exe;lastUsed=GetTickCount64();return true;
    }
    bool usable(const std::filesystem::path& exe){return process.h&&executable==exe&&GetTickCount64()-lastUsed<14000&&WaitForSingleObject(process.h,0)==WAIT_TIMEOUT;}
    std::string exchange(const std::filesystem::path& exe,const std::string& payload,DWORD timeout){
        const auto started=GetTickCount64();std::unique_lock<std::timed_mutex> lock(mutex,std::defer_lock);
        while(!lock.try_lock_for(std::chrono::milliseconds(25))){if(DeferredRequestScope::Cancelled()||GetTickCount64()-started>=timeout)return {};}
        if(DeferredRequestScope::Cancelled()||GetTickCount64()-started>=timeout)return {};
        if(!usable(exe)&&!start(exe))return {};
        // Fail closed on broken framing, deadline, or cancelled generation. Terminating the
        // worker also interrupts model loading and backend decode; next request starts fresh.
        std::string frame=std::to_string(payload.size())+"\n"+payload;DWORD sent=0;
        if(!WriteFile(input.h,frame.data(),static_cast<DWORD>(frame.size()),&sent,nullptr)||sent!=frame.size()){stop();return {};}
        std::string result;size_t size=0,offset=0;
        for(;;){if(DeferredRequestScope::Cancelled()||GetTickCount64()-started>=timeout){stop();return {};}
            DWORD available=0;if(!PeekNamedPipe(output.h,nullptr,0,nullptr,&available,nullptr)){stop();return {};}
            if(available){char buf[4096];DWORD got=0;if(!ReadFile(output.h,buf,(std::min)(available,static_cast<DWORD>(sizeof(buf))),&got,nullptr)||!got){stop();return {};}
                result.append(buf,got);if(result.size()>65544){stop();return {};}
                if(!offset){auto pos=result.find('\n');if(pos!=std::string::npos){if(!pos||pos>6||result.substr(0,pos).find_first_not_of("0123456789")!=std::string::npos){stop();return {};}size=std::stoul(result.substr(0,pos));offset=pos+1;if(!size||size>65536){stop();return {};}}else if(result.size()>6){stop();return {};}}
                if(offset&&result.size()>=offset+size){if(result.size()!=offset+size){stop();return {};}lastUsed=GetTickCount64();return result.substr(offset);}
            }else{
                const auto wait=WaitForSingleObject(process.h,10);
                if(wait==WAIT_TIMEOUT)continue;
                if(wait!=WAIT_OBJECT_0 || !PeekNamedPipe(output.h,nullptr,0,nullptr,&available,nullptr) || !available){
                    stop();
                    return {};
                }
            }
        }
    }
};
std::vector<std::string> requestBlocking(const std::filesystem::path& exe,const std::wstring& model,const std::vector<std::wstring>& fields,DWORD timeout){
    std::error_code ec;if(model.empty()||!std::filesystem::is_regular_file(model,ec)||!std::filesystem::is_regular_file(exe,ec))return {};
    std::string data;for(auto& field:fields){if(field.size()>4096)return {};auto encoded=utf8(field);if(!field.empty()&&encoded.empty())return {};data+=hex(encoded)+"\n";}if(data.size()>48000)return {};
    static ResidentWorker worker;auto result=worker.exchange(exe,data,timeout);
    std::vector<std::string> lines;std::istringstream stream(result);std::string line;while(std::getline(stream,line)){if(!line.empty()&&line.back()=='\r')line.pop_back();lines.push_back(line);}if(lines.empty()||lines[0]!="OK")return {};lines.erase(lines.begin());return lines;
}
// Independent bounded caches let grammar, translation and ranking retrieve their own results.
// A repeat explicit conversion consumes the completed result; no stale TSF edits are posted.
std::vector<std::string> request(const std::filesystem::path& exe,const std::wstring& model,const std::vector<std::wstring>& fields,DWORD timeout){
    if(fields.empty()||model.empty())return {};size_t total=0;for(const auto& field:fields){if(field.size()>4096)return {};total+=field.size();}if(total>16000)return {};
    using Cache=WindowsDeferredResult<std::vector<std::wstring>,std::vector<std::string>>;
    static Cache grammar,translation,ranking;
    Cache& cache=fields[0]==L"rerank"?ranking:fields[0]==L"grammar"?grammar:translation;
    auto key=fields;key.push_back(exe.wstring());key.push_back(model);key.push_back(std::to_wstring(timeout));
    return cache.Poll(key,[exe,model,fields,timeout]{return requestBlocking(exe,model,fields,timeout);});
}
std::wstring transform(const std::filesystem::path& exe,const std::wstring& mode,const std::wstring& text,const std::wstring& instruction,const std::wstring& target){auto model=env(L"SUMIRE_AI_MODEL");if(model.empty()||text.empty()||text.size()>1024)return {};auto r=request(exe,model,{mode,model,env(L"SUMIRE_AI_GPU"),text,instruction,target},12000);if(r.size()!=1)return {};auto out=wide(unhex(r[0]));if(out.empty()||out.size()>1024||out==text||out.find(L'\0')!=std::wstring::npos)return {};return out;}
}
std::wstring AndroidAiPrompt(const std::filesystem::path& exe,const std::wstring& text,const std::wstring& instruction){
    return transform(exe,L"generate",text,instruction,L"");
}
void AndroidAiRerank(const std::filesystem::path& exe,const std::wstring& reading,const std::wstring& context,std::vector<ConversionCandidate>& c,const std::wstring& rightContext,int strength){
    auto model=env(L"SUMIRE_RERANK_MODEL");if(model.empty()||c.size()<2)return;
    using android_fusion::Style;
    auto setting=env(L"SUMIRE_RERANK_STYLE");
    const auto style=setting==L"formal"||setting==L"硬め"?Style::Formal:
        setting==L"kana"||setting==L"かな"?Style::Kana:setting==L"none"?Style::Neutral:Style::Standard;
    bool swap=false;
    if(!android_fusion::target(style,c.front().surface)){
        for(size_t i=1;i<c.size()&&i<5;++i){
            auto& item=c[i];
            if(!item.correctionMask&&item.resolvedReading==reading&&
               static_cast<long long>(item.totalCost)-c.front().totalCost<=2000&&android_fusion::target(style,item.surface))swap=true;
        }
    }
    if(!swap&&context.empty()&&rightContext.empty()&&reading.size()<=3&&!c.front().correctionMask&&std::none_of(c.begin(),c.end(),[](const auto& x){return x.neuralVerified;}))return;
    const auto pool=android_joint::build(c);const size_t n=pool.size();if(n<2)return;
    std::vector<std::wstring> fields={L"rerank",model,env(L"SUMIRE_AI_GPU"),context.substr(context.size()>128?context.size()-128:0),rightContext.substr(0,128),reading,std::to_wstring(n)};
    for(auto i:pool)fields.push_back(c[i].surface);auto r=request(exe,model,fields,6000);if(r.size()!=n)return;
    std::vector<double> scores;try{for(auto& v:r){size_t used=0;auto x=std::stod(v,&used);if(used!=v.size()||!std::isfinite(x))return;scores.push_back(x);}}catch(...){return;}
    android_joint::apply(reading,c,pool,scores,!android_fusion::blank(rightContext),context,style,strength);
}
std::wstring AndroidAiTranslate(const std::filesystem::path& exe,const std::wstring& text){auto target=env(L"SUMIRE_AI_TRANSLATE_LANGUAGE");if(target.empty())return {};auto name=env(L"SUMIRE_AI_TRANSLATE_LANGUAGE_NAME");if(name.empty())name=target;return transform(exe,L"translate",text,L"Translate the input into "+name+L". Preserve names, numbers, URLs and formatting. Return only the translation.",target);}
std::wstring AndroidAiGrammar(const std::filesystem::path& exe,const std::wstring& text){if(env(L"SUMIRE_AI_GRAMMAR")!=L"1"||text.find(L' ')==std::wstring::npos)return {};return transform(exe,L"grammar",text,L"Correct English grammar and spelling without changing meaning. Return only the corrected text.",L"");}
#else
void AndroidAiRerank(const std::filesystem::path&,const std::wstring&,const std::wstring&,std::vector<ConversionCandidate>&,const std::wstring&,int){}
std::wstring AndroidAiTranslate(const std::filesystem::path&,const std::wstring&){return {};}
std::wstring AndroidAiGrammar(const std::filesystem::path&,const std::wstring&){return {};}
#endif
