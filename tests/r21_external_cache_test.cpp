#include "AndroidEngine.h"
#include "AndroidTailPrediction.h"
#include "MozcSystemLexicon.h"
#include <cassert>
#include <thread>
#include "ILexicon.h"
#include <fstream>
#include <iostream>
#include <codecvt>
#include <locale>
static void equal(const ConversionResult& a,const ConversionResult& b){assert(a.bestBoundaries==b.bestBoundaries);assert(a.candidates.size()==b.candidates.size());for(size_t i=0;i<a.candidates.size();++i){const auto& x=a.candidates[i];const auto& y=b.candidates[i];assert(x.surface==y.surface&&x.totalCost==y.totalCost&&x.resolvedReading==y.resolvedReading&&x.correctionMask==y.correctionMask&&x.tailIncomplete==y.tailIncomplete&&x.sourceMask==y.sourceMask&&x.systemNgramMatched==y.systemNgramMatched&&x.leftId==y.leftId&&x.rightId==y.rightId);assert(x.bunsetsu.size()==y.bunsetsu.size());for(size_t j=0;j<x.bunsetsu.size();++j){const auto& u=x.bunsetsu[j];const auto& v=y.bunsetsu[j];assert(u.start==v.start&&u.length==v.length&&u.surface==v.surface&&u.alternatives==v.alternatives);}}}
class MutableLexicon final:public ILexicon{
public:
    std::vector<LexiconEntry> entries;
    DictionaryKind GetKind() const override{return DictionaryKind::User;}
    void LookupPrefix(const std::wstring& s,size_t start,std::vector<LexiconEntry>* out)const override{out->clear();for(auto& e:entries)if(s.compare(start,e.reading.size(),e.reading)==0)out->push_back(e);}
    void LookupExact(const std::wstring& s,std::vector<LexiconEntry>* out)const override{LookupPrefix(s,0,out);out->erase(std::remove_if(out->begin(),out->end(),[&](auto& e){return e.reading!=s;}),out->end());}
};
int main(int argc,char** argv){assert(argc>1);auto dir=std::filesystem::path(argv[1])/"mozc";std::ifstream f(dir/"connection_single_column.bin",std::ios::binary);std::vector<int16_t> m;char a,b;while(f.get(a)&&f.get(b))m.push_back(static_cast<int16_t>((static_cast<unsigned char>(a)<<8)|static_cast<unsigned char>(b)));AndroidEngine e;assert(e.Load(dir,m,2672));LexiconRegistry r;r.AddLexicon(std::make_shared<MozcSystemLexicon>(dir));auto custom=std::make_shared<MutableLexicon>();r.AddLexicon(custom);
    auto make=[](std::wstring y,std::wstring s,int cost,int l=0,int rr=0){LexiconEntry x;x.reading=y;x.surface=s;x.wordCost=cost;x.leftId=l;x.rightId=rr;x.dictionaryKind=DictionaryKind::User;return x;};
    int cases=0;auto check=[&](const std::wstring& q){auto cached=e.Convert(q,r,{});auto fresh=e.Convert(q,r,{},false,false,false);equal(cached,fresh);++cases;return cached;};
    custom->entries={make(L"きょう",L"特製今日",-20000),make(L"てんき",L"特製天気",-15000)};
    auto first=check(L"きょう");assert(!first.candidates.empty()&&first.candidates.front().surface==L"特製今日"&&(first.candidates.front().sourceMask&4));
    for(auto q:{L"きょうは",L"きょうはて",L"きょうはてんき",L"きょうはてん",L"きょうはてんき",L"きょう",L"きょ",L"きょう"})check(q);
    custom->entries[0].surface=L"変更今日";assert(check(L"きょう").candidates.front().surface==L"変更今日");custom->entries[0].wordCost=20000;check(L"きょう");custom->entries[0].leftId=1;custom->entries[0].rightId=2;check(L"きょう");custom->entries.clear();auto removed=check(L"きょう");assert(std::none_of(removed.candidates.begin(),removed.candidates.end(),[](auto& c){return c.surface==L"変更今日";}));
    custom->entries={make(L"きょう",L"再登録",-18000)};check(L"きょうはてんき");e.ClearSessionCache();check(L"きょうはてんき");
    int calls=0;auto result=e.Convert(L"きょうはてんきです",r,[&]{if(++calls==12){std::thread t([&]{e.ClearSessionCache();});t.join();}return false;});equal(result,e.Convert(L"きょうはてんきです",r,{},false,false,false));check(L"きょうはてんき");
    int cancels=0;assert(e.Convert(L"きょうはてんきです",r,[&]{return ++cancels>=15;}).candidates.empty());check(L"きょうはてんきです");
    std::cout<<"R21 external cache fresh/reused equivalence: "<<cases<<" edits, dictionary changes, reset and cancellation PASS\n";
}
