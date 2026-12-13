#include "AndroidLearning.h"
#include <cassert>
#include <fstream>
#include <chrono>
#include <iostream>
int main(){namespace fs=std::filesystem;auto dir=fs::temp_directory_path()/("sumire-r18-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));fs::create_directories(dir);struct Clean{fs::path p;~Clean(){std::error_code ec;fs::remove_all(p,ec);}} clean{dir};std::ofstream(dir/"learning.enabled")<<"high";
 AndroidLearning l(dir);l.Remember(L"ねこ",L"猫",true,L"");l.Remember(L"にほんご",L"日本語",true,L"",4000,false,100,200);assert(fs::exists(dir/"learning-r17-backup.tsv"));l.Remember(L"にほんご",L"日本語",true,L"",4000,false,-1,-1);l.Remember(L"いぬ",L"犬",true,L"",4000,false,2672,100);
 AndroidLearning r(dir);std::vector<LexiconEntry> v;r.LookupExact(L"にほんご",&v);assert(v.size()==1&&v[0].leftId==100&&v[0].rightId==200);r.LookupPrediction(L"にほん",&v);assert(v.size()==1&&v[0].leftId==100&&v[0].rightId==200);r.LookupExact(L"ねこ",&v);assert(v.size()==1&&v[0].leftId==0&&v[0].rightId==0);r.LookupExact(L"いぬ",&v);assert(v.size()==1&&v[0].leftId==0&&v[0].rightId==0);
 std::cout<<"R18 learning connection IDs, legacy rows, backup, unknown and invalid IDs passed\n";}
