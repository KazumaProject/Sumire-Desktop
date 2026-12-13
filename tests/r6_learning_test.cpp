#include "AndroidLearning.h"
#include <filesystem>
#include <fstream>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <atomic>
static void check(bool x,const char* m){if(!x)throw std::runtime_error(m);}
int main(){
 auto dir=std::filesystem::temp_directory_path()/("sumire-r6-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 std::filesystem::create_directories(dir);struct Cleanup{std::filesystem::path p;~Cleanup(){std::error_code ec;std::filesystem::remove_all(p,ec);}} cleanup{dir};
 std::ofstream(dir/"learning.enabled")<<"high";auto file=dir/"learning-v2.tsv";
 const auto now=std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
 const std::wstring emoji=L"\U0001F431";
 AndroidLearning a(dir);a.Remember(L"ねこ",emoji,true,L"");std::vector<LexiconEntry> v;AndroidLearning b(dir);b.LookupExact(L"ねこ",&v);check(v.size()==1&&v[0].surface==emoji,"supplementary Unicode roundtrip");
 {std::ifstream f(file);std::string line;std::getline(f,line);if(line.rfind("#event-seq",0)==0)std::getline(f,line);check(line.find("d83ddc31")!=std::string::npos,"not UTF16 on disk");}
 {std::ofstream f(file);f<<"3042\t0041\tbad\t1\t1\t"<<now<<"\t1\n";f<<"3042\t0042\t-\t1\t1\t"<<now<<"\t2\n";f<<"3042\td800\t-\t1\t1\t"<<now<<"\t3\n";f<<"3042\t0043\t-\t1\t1\t"<<now<<"\t4 extra\n";f<<std::string(9000,'x')<<'\n';f<<"3042\t0044\t-\t1\t1\t"<<now<<"\t5";}
 b.LookupExact(L"あ",&v);check(v.size()==2,"invalid records/oversized line/EOF mishandled");
 std::filesystem::resize_file(file,17*1024*1024);b.Remember(L"あ",L"Z",true,L"");check(std::filesystem::file_size(file)==17*1024*1024,"NUL-filled database overwritten");b.LookupExact(L"あ",&v);check(v.empty(),"NUL-filled database accepted");
 {std::ofstream f(file,std::ios::binary);const std::string block(1024*1024,'x');for(int i=0;i<65;++i)f<<block;}b.Remember(L"あ",L"Z",true,L"");check(std::filesystem::file_size(file)==65*1024*1024,"oversized database overwritten");b.LookupExact(L"あ",&v);check(v.empty(),"oversized database accepted");
 std::filesystem::remove(file);a.Remember(L"あ",L"A",true,L"");
 // Two independent learning objects must serialize access to the same data file.
 std::atomic<bool> start{false};auto worker=[&](const std::wstring& text){AndroidLearning l(dir);while(!start.load())std::this_thread::yield();for(int i=0;i<20;++i)l.Remember(L"あ",text,true,L"");};std::thread t1(worker,L"B"),t2(worker,L"C");start=true;t1.join();t2.join();b.LookupExact(L"あ",&v);check(v.size()==3,"concurrent updates lost a record");
 std::cout<<"R6 learning: 8 checks passed\n";
}
