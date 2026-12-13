#include "AndroidUtility.h"
#include "AndroidNativeUtility.h"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include "WindowsDeferredResult.h"
#include <algorithm>
#include <sstream>
#include <cwctype>
#include <cstdlib>
namespace {
bool looksLikeUtility(const std::wstring& text){
    if(text.find(L"://")!=std::wstring::npos||text.find(L'@')!=std::wstring::npos)return false;
    for(wchar_t c:text)if((c>=L'0'&&c<=L'9')||(c>=0xff10&&c<=0xff19)||c==L'='||c==0xff1d||c==L'\\'||c==L'^'||c==L'_'||c==L'√'||c==L'∑'||c==L'∫'||(c>=0x03b1&&c<=0x03c9))return true;
    if(text.find(L'(')==text.npos && text.find(L'{')==text.npos)return false;
    for(auto name:{L"sqrt",L"root",L"nroot",L"sum",L"sigma",L"prod",L"product",L"int",L"integral",
        L"iint",L"iiint",L"oint",L"lim",L"limit",L"abs",L"absolute",L"norm",L"floor",L"ceil",
        L"ceiling",L"vec",L"vector",L"hat",L"bar",L"overline",L"dot",L"ddot",L"tilde",L"underline",L"bold",L"frac"})
        if(text.find(name)!=text.npos)return true;
    return false;
}
struct Handle { HANDLE h=nullptr; ~Handle(){if(h&&h!=INVALID_HANDLE_VALUE)CloseHandle(h);} };
struct ChildGuard { HANDLE h; ~ChildGuard(){if(WaitForSingleObject(h,0)!=WAIT_OBJECT_0){TerminateProcess(h,1);WaitForSingleObject(h,100);}} };
std::wstring env(const wchar_t* name){DWORD n=GetEnvironmentVariableW(name,nullptr,0);if(!n)return {};std::wstring s(n,L'\0');DWORD len=GetEnvironmentVariableW(name,s.data(),n);if(!len||len>=n)return {};s.resize(len);return s;}
std::wstring hex(const std::wstring& s){static const wchar_t* digits=L"0123456789abcdef";std::wstring out;for(auto c:s){unsigned u=static_cast<unsigned>(c);for(int i=12;i>=0;i-=4)out+=digits[(u>>i)&15];}return out;}
int digit(char c){if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;return -1;}
std::wstring unhex(const std::string& s){if(s.empty()||s.size()%4||s.size()>16384)return {};std::wstring out;for(size_t i=0;i<s.size();i+=4){unsigned n=0;for(size_t j=i;j<i+4;++j){int d=digit(s[j]);if(d<0)return {};n=n*16+d;}if(n==0)return {};out+=static_cast<wchar_t>(n);}for(size_t i=0;i<out.size();++i){unsigned c=out[i];if(c>=0xd800&&c<=0xdbff){if(++i==out.size()||out[i]<0xdc00||out[i]>0xdfff)return {};}else if(c>=0xdc00&&c<=0xdfff)return {};}return out;}
}
static std::vector<std::wstring> UtilityBlocking(const std::filesystem::path& jar,const std::wstring& text,const std::wstring& home,const std::filesystem::path& native){
    std::vector<std::wstring> out;std::error_code error;if(text.empty()||text.size()>512||(!std::filesystem::is_regular_file(native,error)&&!std::filesystem::is_regular_file(jar,error)))return out;
    // Normal Japanese conversion must never start a JVM. Explicit arithmetic, quantities and formula syntax only.
    if(!looksLikeUtility(text))return out;
    bool isNative=!native.empty()&&std::filesystem::is_regular_file(native,error);
    if(!isNative&&home.empty())return out;auto exe=isNative?native:std::filesystem::path(home)/L"bin"/L"java.exe";if(!std::filesystem::is_regular_file(exe,error))return out;
    std::wstring command=L"\""+exe.wstring()+L"\"";
    if(!isNative)command+=L" -Xmx128m -cp \""+jar.wstring()+L"\" com.kazumaproject.markdownhelperkeyboard.converter.utility.UtilityStdin";
    SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};Handle rd,wr,inRd,inWr; if(!CreatePipe(&rd.h,&wr.h,&sa,65536)||!CreatePipe(&inRd.h,&inWr.h,&sa,4096)||!SetHandleInformation(rd.h,HANDLE_FLAG_INHERIT,0)||!SetHandleInformation(inWr.h,HANDLE_FLAG_INHERIT,0))return out;
    Handle nullIn;nullIn.h=CreateFileW(L"NUL",GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);if(nullIn.h==INVALID_HANDLE_VALUE)return out;
    STARTUPINFOEXW si{};si.StartupInfo.cb=sizeof(si);si.StartupInfo.dwFlags=STARTF_USESTDHANDLES;si.StartupInfo.hStdOutput=wr.h;si.StartupInfo.hStdError=nullIn.h;si.StartupInfo.hStdInput=inRd.h;
    SIZE_T sz=0;InitializeProcThreadAttributeList(nullptr,1,0,&sz);std::vector<unsigned char> attr(sz);si.lpAttributeList=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attr.data());if(!InitializeProcThreadAttributeList(si.lpAttributeList,1,0,&sz))return out;
    HANDLE inherit[]={wr.h,nullIn.h,inRd.h};bool ok=UpdateProcThreadAttribute(si.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,inherit,sizeof(inherit),nullptr,nullptr)!=FALSE;
    PROCESS_INFORMATION pi{};if(ok)ok=CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW|EXTENDED_STARTUPINFO_PRESENT,nullptr,nullptr,&si.StartupInfo,&pi)!=FALSE;DeleteProcThreadAttributeList(si.lpAttributeList);if(!ok)return out;
    Handle proc{pi.hProcess},thread{pi.hThread};ChildGuard child{proc.h};CloseHandle(wr.h);wr.h=nullptr;CloseHandle(inRd.h);inRd.h=nullptr;
    auto wideHex=hex(text);std::string payload(wideHex.begin(),wideHex.end());payload+='\n';DWORD written=0;
    if(!WriteFile(inWr.h,payload.data(),static_cast<DWORD>(payload.size()),&written,nullptr)||written!=payload.size())return {};
    CloseHandle(inWr.h);inWr.h=nullptr;
    std::string output;DWORD start=GetTickCount();while(true){if(DeferredRequestScope::Cancelled()){TerminateProcess(proc.h,1);return {};}DWORD available=0;if(PeekNamedPipe(rd.h,nullptr,0,nullptr,&available,nullptr)&&available){char buf[4096];DWORD got=0;if(!ReadFile(rd.h,buf,std::min<DWORD>(available,sizeof(buf)),&got,nullptr))break;output.append(buf,got);if(output.size()>65536){TerminateProcess(proc.h,1);return {};}}else {auto wait=WaitForSingleObject(proc.h,10);if(wait==WAIT_OBJECT_0){if(!PeekNamedPipe(rd.h,nullptr,0,nullptr,&available,nullptr)||!available)break;}else if(wait!=WAIT_TIMEOUT){TerminateProcess(proc.h,1);return {};}}if(GetTickCount()-start>2500){TerminateProcess(proc.h,1);return {};}}
    DWORD code=1;if(!GetExitCodeProcess(proc.h,&code)||code!=0)return {};std::istringstream lines(output);std::string line;if(!std::getline(lines,line))return {};if(!line.empty()&&line.back()=='\r')line.pop_back();if(line!="FORMULA"&&line!="EXPLICIT_CALCULATION"&&line!="EXPLICIT_UNIT_CONVERSION"&&line!="AUTOMATIC_UNIT_CONVERSION")return {};while(std::getline(lines,line)&&out.size()<24){if(!line.empty()&&line.back()=='\r')line.pop_back();auto s=unhex(line);if(!s.empty()&&std::find(out.begin(),out.end(),s)==out.end())out.push_back(std::move(s));}return out;
}
std::vector<std::wstring> AndroidUtilityCandidates(const std::filesystem::path& jar,const std::wstring& text){
    if(text.empty()||text.size()>512||!looksLikeUtility(text))return {};
    // An installer may carry a private OpenJDK runtime; otherwise use the user's JAVA_HOME.
    std::error_code ec;
    auto bundled=jar.parent_path()/L"jre";
    auto home=std::filesystem::is_regular_file(bundled/L"bin"/L"java.exe",ec)?bundled.wstring():env(L"JAVA_HOME");
    auto native=jar.parent_path()/L"SumireUtility.exe";if(!std::filesystem::is_regular_file(native,ec))native.clear();
    if(native.empty()&&(home.empty()||!std::filesystem::is_regular_file(std::filesystem::path(home)/L"bin"/L"java.exe",ec)))return AndroidNativeUtilityCandidates(text);
    static WindowsDeferredResult<std::vector<std::wstring>,std::vector<std::wstring>> cache;
    return cache.Poll({jar.wstring(),home,native.wstring(),text},[jar,home,native,text]{auto result=UtilityBlocking(jar,text,home,native);return result;});
}

#else
std::vector<std::wstring> AndroidUtilityCandidates(const std::filesystem::path&,const std::wstring& text){return AndroidNativeUtilityCandidates(text);}
#endif
