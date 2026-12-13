#include "AndroidEngine.h"
#include "AndroidLearning.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <cstdint>
static void check(bool b,const char* what){if(!b)throw std::runtime_error(what);}
int main(){
    auto p=std::filesystem::temp_directory_path()/ ("sumire-r5-corruption-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(p);
    struct Cleanup{std::filesystem::path p;~Cleanup(){std::error_code ec;std::filesystem::remove_all(p,ec);}} cleanup{p};
    std::ofstream(p/"learning.enabled")<<"high";
    const auto now=std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    {std::ofstream f(p/"learning-v2.tsv");f<<"3042\t0041\t-\t1\t1\t"<<std::numeric_limits<long long>::min()<<"\t1\n";
    f<<"3042\t0042\t-\t1\t1\t"<<std::numeric_limits<long long>::max()<<"\t2\n";
    f<<"3042\t0043\t-\t1\t1\t"<<now<<"\t1000000000000\n";}
    AndroidLearning learning(p); std::vector<LexiconEntry> entries;learning.LookupExact(L"あ",&entries);
    check(entries.size()==1&&entries[0].surface==L"C","invalid timestamps accepted");
    learning.Remember(L"あ",L"D",true,L"");learning.LookupExact(L"あ",&entries);
    check(entries.size()==2,"sequence rollover lost data");
    learning.Remember(L"あ",std::wstring(L"A\0B",3),true,L"");learning.LookupExact(L"あ",&entries);
    check(entries.size()==2,"embedded NUL accepted");
    auto dict=p/"mozc";std::filesystem::create_directories(dict); AndroidEngine e;
    check(!e.Load(dict,{},1),"missing dictionary accepted");
    auto write=[](std::ofstream& f,uint64_t x){f.write(reinterpret_cast<const char*>(&x),sizeof(x));};
    {std::ofstream f(dict/"yomi_termid.louds",std::ios::binary);write(f,64);write(f,30000000);}
    check(!e.Load(dict,{},1),"truncated giant array accepted");
    {std::ofstream f(dict/"yomi_termid.louds",std::ios::binary);write(f,1);write(f,1);write(f,~uint64_t(0));}
    check(!e.Load(dict,{},1),"bad bit padding accepted");
    std::cout<<"R5: six corruption and recovery checks passed\n";
}
