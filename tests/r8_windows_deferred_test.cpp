#ifdef _WIN32
#include "WindowsDeferredResult.h"
#include "AndroidUtility.h"
#include "AndroidAi.h"
#include <fcntl.h>
#include <io.h>
#include <Windows.h>
#include <chrono>
#include <thread>
#include <stdexcept>
#include <iostream>
#include <string>
#include <vector>
#include <algorithm>
static void check(bool c,const char* m){if(!c)throw std::runtime_error(m);}
int main(int argc,char**argv) try {
 if(argc==2&&std::string(argv[1])=="--worker"){
     _setmode(_fileno(stdin),_O_BINARY);_setmode(_fileno(stdout),_O_BINARY);
     std::string size;
     if(!std::getline(std::cin,size))return 2;
     std::string data(std::stoul(size),'\0');
     if(!std::cin.read(data.data(),data.size()))return 3;
     if(data.find("\n6669727374\n")!=std::string::npos){
         wchar_t name[128]{};
         GetEnvironmentVariableW(L"SUMIRE_TEST_STARTED",name,128);
         auto event=OpenEventW(EVENT_MODIFY_STATE,FALSE,name);
         if(!event)return 4;
         SetEvent(event);
         CloseHandle(event);
         Sleep(10000);
         return 5;
     }
     std::string result="OK\n6e6577\n";
     std::cout<<result.size()<<"\n"<<result<<std::flush;
     return 0;
 }
 using namespace std::chrono; WindowsDeferredResult<std::wstring,std::vector<int>> cache;
 auto begin=steady_clock::now();auto first=cache.Poll(L"a",[]{Sleep(600);return std::vector<int>{42};});
 check(first.empty()&&steady_clock::now()-begin<milliseconds(400),"helper blocked caller");
 auto until=steady_clock::now()+seconds(5);std::vector<int> v;
 while(steady_clock::now()<until&&v.empty()){Sleep(20);v=cache.Poll(L"a",[]{return std::vector<int>{99};});}
 check(v==std::vector<int>{42},"background result missing or wrong");
 auto old=DeferredRequestScope::NewId(),fresh=DeferredRequestScope::NewId();
 auto token=std::make_shared<std::atomic<bool>>(false);
 auto stopped=std::make_shared<std::atomic<bool>>(false);
 {
     DeferredRequestScope request(old,false,token);
     auto started=std::make_shared<std::atomic<bool>>(false);
     cache.Poll(L"old",[stopped,started]{
         *started=true;
         for(int i=0;i<100&&!DeferredRequestScope::Cancelled();i++)Sleep(10);
         *stopped=DeferredRequestScope::Cancelled();
         return std::vector<int>{-1};
     });
     until=steady_clock::now()+seconds(3);
     while(!*started && steady_clock::now()<until)Sleep(5);
     check(*started,"first request not running");
     *token=true;
 }
 {
     DeferredRequestScope request(fresh);
     cache.Poll(L"new",[]{return std::vector<int>{11};});
     check(request.pending,"replacement request lost");
     until=steady_clock::now()+seconds(3);
     v.clear();
     do{
         Sleep(10);
         if(v.empty())v=cache.Poll(L"new",[]{return std::vector<int>{-9};});
     }while((v.empty()||!*stopped)&&steady_clock::now()<until);
     check(v==std::vector<int>{11}&&*stopped,"stale request not cancelled");
 }
 {
     auto exe=std::filesystem::absolute(argv[0]);
     auto eventName=L"Local\\SumireTestWorker"+std::to_wstring(GetCurrentProcessId());
     HANDLE event=CreateEventW(nullptr,TRUE,FALSE,eventName.c_str());
     check(event!=nullptr,"worker event unavailable");
     SetEnvironmentVariableW(L"SUMIRE_TEST_STARTED",eventName.c_str());
     SetEnvironmentVariableW(L"SUMIRE_AI_MODEL",exe.c_str());
     DeferredRequestScope firstRequest(DeferredRequestScope::NewId());
     AndroidAiPrompt(exe,L"first",L"instruction");
     check(WaitForSingleObject(event,3000)==WAIT_OBJECT_0,"mock worker not running");
     firstRequest.token->store(true);
     CloseHandle(event);
     DeferredRequestScope replacement(DeferredRequestScope::NewId());
     AndroidAiPrompt(exe,L"second",L"instruction");
     until=steady_clock::now()+seconds(3);
     std::wstring result;
     do{
         Sleep(20);
         DeferredRequestScope poll(replacement.id,true,replacement.token);
         result=AndroidAiPrompt(exe,L"second",L"instruction");
     }while(result.empty()&&steady_clock::now()<until);
     check(result==L"new","cancelled worker blocked its replacement");
     std::cout<<"AI worker interruption and replacement passed\n";
 }
 if(argc==2){wchar_t home[32768];auto n=GetEnvironmentVariableW(L"JAVA_HOME",home,32768);if(n&&n<32768){
     auto java=std::filesystem::path(home)/L"bin"/L"java.exe";std::error_code ec;
     if(std::filesystem::is_regular_file(java,ec)){
       auto jar=std::filesystem::path(argv[1]);auto start=steady_clock::now();auto r=AndroidUtilityCandidates(jar,L"1+2=");check(r.empty()&&steady_clock::now()-start<milliseconds(400),"utility blocked caller");
       until=steady_clock::now()+seconds(8);while(r.empty()&&steady_clock::now()<until){Sleep(100);r=AndroidUtilityCandidates(jar,L"1+2=");}check(std::find(r.begin(),r.end(),L"3")!=r.end(),"utility output missing");
       auto expect=[&](const std::wstring& input,const std::wstring& expected){
           auto deadline=steady_clock::now()+seconds(6);
           do {
               auto candidates=AndroidUtilityCandidates(jar,input);
               if(std::find(candidates.begin(),candidates.end(),expected)!=candidates.end())return;
               Sleep(25);
           }while(steady_clock::now()<deadline);
           throw std::runtime_error("advanced utility output missing");
       };
       expect(std::wstring(55,L'9')+L"+1=",L"1"+std::wstring(55,L'0'));
       expect(L"0.1+0.2=",L"0.3");
       expect(L"vec(x)",L"\\vec{x}");
       expect(L"\\frac{\\sqrt{x^2+1}}{y}",L"\\frac{\\sqrt{x^{2}+1}}{y}");
       expect(L"\\binom{n}{k}",L"C(n, k)");
       expect(L"\\begin{pmatrix}a&b\\\\c&d\\end{pmatrix}",L"(a, b; c, d)");
       expect(L"\\int_0^1 x^2 dx",L"∫[0, 1] x² dx");
     }
 }}
 std::cout<<"Windows deferred helper checks passed\n";
 return 0;
} catch(const std::exception& error) {
 std::cerr << error.what() << "\n";
 return 1;
}
#endif
