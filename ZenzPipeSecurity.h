#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <sddl.h>
#include <string>
#include <vector>
#ifdef _MSC_VER
#pragma comment(lib,"Advapi32.lib")
#endif
namespace ZenzPipeSecurity {
inline std::wstring UserSid(){
    HANDLE token=nullptr;if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token))return {};
    struct Guard {HANDLE h;~Guard(){CloseHandle(h);}} guard{token};
    DWORD bytes=0;GetTokenInformation(token,TokenUser,nullptr,0,&bytes);if(!bytes||bytes>65536)return {};
    std::vector<BYTE> data(bytes);if(!GetTokenInformation(token,TokenUser,data.data(),bytes,&bytes))return {};
    auto sid=reinterpret_cast<TOKEN_USER*>(data.data())->User.Sid;
    LPWSTR text=nullptr;if(!IsValidSid(sid)||!ConvertSidToStringSidW(sid,&text))return {};
    struct LocalGuard {HLOCAL p;~LocalGuard(){LocalFree(p);}} freeText{text};return text;
}
inline std::wstring Suffix(){
    auto sid=UserSid();DWORD session=0;if(sid.empty()||!ProcessIdToSessionId(GetCurrentProcessId(),&session))return {};
    return sid+L"-"+std::to_wstring(session);
}
inline std::wstring PipeName(){auto suffix=Suffix();return suffix.empty()?std::wstring():L"\\\\.\\pipe\\SumireZenzService-R9-"+suffix;}
inline std::wstring MutexName(){auto suffix=Suffix();return suffix.empty()?std::wstring():L"Local\\SumireZenzService-R9-"+suffix;}
class UserOnlySecurity {
    PSECURITY_DESCRIPTOR descriptor_=nullptr;
    SECURITY_ATTRIBUTES attr_{};
public:
    UserOnlySecurity(){auto sid=UserSid();if(sid.empty())return;auto sddl=L"D:P(A;;GA;;;"+sid+L")";if(ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(),SDDL_REVISION_1,&descriptor_,nullptr))attr_={sizeof(attr_),descriptor_,FALSE};}
    ~UserOnlySecurity(){if(descriptor_)LocalFree(descriptor_);}
    UserOnlySecurity(const UserOnlySecurity&)=delete;UserOnlySecurity& operator=(const UserOnlySecurity&)=delete;
    SECURITY_ATTRIBUTES* Get(){return descriptor_?&attr_:nullptr;}
};
}
#endif
