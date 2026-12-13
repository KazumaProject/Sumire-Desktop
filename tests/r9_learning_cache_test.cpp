#include "AndroidLearning.h"
#include <cassert>
#include <chrono>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <thread>
int main(){namespace fs=std::filesystem;auto p=fs::temp_directory_path()/ ("sumire-r9-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));fs::create_directories(p);struct Clean{fs::path p;~Clean(){std::error_code ec;fs::remove_all(p,ec);}} c{p};std::ofstream(p/"learning.enabled")<<"high";
 AndroidLearning a(p),b(p);std::vector<LexiconEntry> out;a.Remember(L"あ",L"A",true,L"");b.LookupExact(L"あ",&out);assert(out.size()==1);b.LookupExact(L"あ",&out);assert(out.size()==1);
 a.Remember(L"あ",L"B",true,L"");b.LookupExact(L"あ",&out);assert(out.size()==2);
 fs::remove(p/"learning-v2.tsv");b.LookupExact(L"あ",&out);assert(out.empty());
 a.Remember(L"あ",L"C",true,L"");b.LookupExact(L"あ",&out);assert(out.size()==1&&out[0].surface==L"C");
 // Same metadata replacement: bounded TTL must eventually refresh even when size and timestamp match.
 auto file=p/"learning-v2.tsv";auto stamp=fs::last_write_time(file);std::string text;{std::ifstream f(file);std::getline(f,text);if(text.rfind("#event-seq",0)==0)std::getline(f,text);}auto pos=text.find("0043");assert(pos!=std::string::npos);text.replace(pos,4,"0044");{std::ofstream f(file);f<<text<<'\n';}fs::last_write_time(file,stamp);std::this_thread::sleep_for(std::chrono::milliseconds(300));b.LookupExact(L"あ",&out);assert(out.size()==1&&out[0].surface==L"D");
 std::ofstream(p/"learning.enabled",std::ios::trunc)<<"off";b.LookupExact(L"あ",&out);assert(out.empty());std::cout<<"Learning cache multi-instance, reset, TTL and opt-out checks passed\n";}
