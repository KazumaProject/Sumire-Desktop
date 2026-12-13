#include "AndroidNgWords.h"
#include "AndroidEnglishGrammar.h"
#include "AndroidLearning.h"
#include "LexiconRegistry.h"
#include "AndroidEngine.h"
#include "AndroidExtras.h"
#include "BoundedTextFile.h"
#include <filesystem>
#include <fstream>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <limits>
#include <algorithm>
static void check(bool x,const char* m){if(!x)throw std::runtime_error(m);}
class Fake final: public ILexicon {
public:
 DictionaryKind GetKind()const override{return DictionaryKind::User;}
 void LookupPrefix(const std::wstring&,size_t,std::vector<LexiconEntry>* out)const override{out->clear();}
 void LookupExact(const std::wstring&,std::vector<LexiconEntry>* out)const override{out->clear();}
 void LookupPrediction(const std::wstring&,std::vector<LexiconEntry>* out)const override{LexiconEntry a,b;a.reading=L"あい";a.surface=L"bad";a.wordCost=std::numeric_limits<int>::max();b.reading=L"あう";b.surface=L"good";b.wordCost=1;*out={a,b};}
};
int main(int argc,char**argv){
 if(argc!=2)return 1;const auto dir=std::filesystem::temp_directory_path()/("sumire-r8-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));std::filesystem::create_directories(dir);struct Cleanup{std::filesystem::path p;~Cleanup(){std::error_code ec;std::filesystem::remove_all(p,ec);}} cleanup{dir};
 LexiconRegistry registry;registry.AddLexicon(std::make_shared<Fake>());std::vector<LexiconEntry> v;registry.LookupPrediction(L"あ",&v);check(v.size()==2&&v.front().surface==L"good","prediction score overflow");
 auto ng=dir/"ng.tsv";{std::ofstream f(ng,std::ios::binary);f<<"PARTIAL\t"<<std::string(10000,'x')<<"\nPARTIAL\tgood\nEXACT\treading\tword";}auto rules=LoadAndroidNgRules(ng);check(rules.size()==2&&IsAndroidNgWord(rules,L"reading",L"word"),"bounded NG parser dropped next valid line");
 std::filesystem::resize_file(ng,5*1024*1024);check(LoadAndroidNgRules(ng).empty(),"oversized NG file accepted");
 auto verbs=dir/"verbs.tsv";{std::ofstream f(verbs);f<<"go\tgo\t\tgo\twent\twent\n";}check(!AndroidGrammarSuggest(verbs,L"He Go",true),"empty grammar replacement accepted");
 {std::ofstream f(verbs);f<<"go\tgo\tgoes\tgo\twent\twent\n";}auto rule=AndroidGrammarSuggest(verbs,L"He Go",true);check(rule&&rule->replacement==L"Goes","valid grammar replacement lost");check(!AndroidGrammarSuggest(verbs,L"He "+std::wstring(100000,L'a'),true),"oversized grammar input accepted");
 auto flag=dir/"learning.enabled";{std::ofstream f(flag);f<<"high\n";}AndroidLearning learning(dir);learning.Remember(L"あ",L"亜",true,L"");learning.LookupExact(L"あ",&v);check(v.size()==1,"normal learning disabled");std::filesystem::resize_file(flag,1024*1024);learning.LookupExact(L"あ",&v);check(v.empty(),"oversized learning marker accepted");
 AndroidExtras extras(argv[1]);auto z=extras.ZeroQuery(L"12");check(!z.empty(),"zero-query regression");auto large=extras.ZeroQuery(std::wstring(200000,L'1')+L"12");check(!large.empty(),"long numeric context lost default candidates");
 std::cout<<"R8 boundary checks passed\n";
}
