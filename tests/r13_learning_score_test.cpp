#include "AndroidLearningScore.h"
#include "AndroidLearning.h"
#include <cassert>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <chrono>
using namespace android_learning_score;
int main(){auto t=100LL*86400;Stats e{5000,100,100,0,false,t,100};auto fresh=effective(e,3,t,100);assert(fresh==1450);assert(effective(e,3,t+30*86400,100)>fresh);assert(effective(e,2,t,900)>effective(e,2,t,100));e.penalty=2;assert(effective(e,3,t,100)>fresh);assert(!strong(e,2));e.penalty=0;assert(strong(e,2));assert(!strong(e,1));assert(base(100)==2500&&base(10000)==7500&&base(0)==4500);
 namespace fs=std::filesystem;auto p=fs::temp_directory_path()/ ("sumire-r13-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));fs::create_directories(p);struct Clean{fs::path p;~Clean(){std::error_code ec;fs::remove_all(p,ec);}} clean{p};std::ofstream(p/"learning.enabled")<<"high";auto now=std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();std::ofstream(p/"learning-v2.tsv")<<"3042\t0041\t-\t1\t1\t"<<now<<"\t1\n";
 AndroidLearning l(p);l.Remember(L"あ",L"B",true,L"",6500,true);assert(fs::exists(p/"learning-r9-backup.tsv"));std::vector<LexiconEntry> out;l.LookupExact(L"あ",&out);assert(out.size()==2);int oldCost=0;for(auto& x:out)if(x.surface==L"B")oldCost=x.wordCost;assert(oldCost>4000);l.Reject(L"あ",L"B",L"");AndroidLearning r(p);r.LookupExact(L"あ",&out);assert(out.size()==2);for(auto& x:out)if(x.surface==L"B")assert(x.wordCost>oldCost);r.Reject(L"あ",L"B",L"");r.LookupExact(L"あ",&out);assert(out.size()==1&&out[0].surface==L"A");std::cout<<"Android score policy, persisted penalty, base cost and R9 migration checks passed\n";}
