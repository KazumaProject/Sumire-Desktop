#include "AndroidEngine.h"
#include "AndroidTailPrediction.h"
#include "MozcSystemLexicon.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <codecvt>
#include <locale>
static void equal(const ConversionResult& a,const ConversionResult& b){assert(a.bestBoundaries==b.bestBoundaries);assert(a.candidates.size()==b.candidates.size());for(size_t i=0;i<a.candidates.size();++i){const auto& x=a.candidates[i];const auto& y=b.candidates[i];assert(x.surface==y.surface&&x.totalCost==y.totalCost&&x.resolvedReading==y.resolvedReading&&x.correctionMask==y.correctionMask&&x.tailIncomplete==y.tailIncomplete&&x.leftId==y.leftId&&x.rightId==y.rightId);assert(x.bunsetsu.size()==y.bunsetsu.size());for(size_t j=0;j<x.bunsetsu.size();++j){const auto& u=x.bunsetsu[j];const auto& v=y.bunsetsu[j];assert(u.start==v.start&&u.length==v.length&&u.surface==v.surface&&u.alternatives==v.alternatives);}}}
int main(int argc,char** argv){assert(argc>1);auto dir=std::filesystem::path(argv[1])/"mozc";std::ifstream f(dir/"connection_single_column.bin",std::ios::binary);std::vector<int16_t> m;char a,b;while(f.get(a)&&f.get(b))m.push_back(static_cast<int16_t>((static_cast<unsigned char>(a)<<8)|static_cast<unsigned char>(b)));AndroidEngine e;assert(e.Load(dir,m,2672));LexiconRegistry r;r.AddLexicon(std::make_shared<MozcSystemLexicon>(dir));std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> cv;
assert(android_tail::specs.size()==32&&android_tail::triggers.size()==80);assert(android_tail::typoCost(1,100)==2695);assert(android_tail::collect(L"あいう",0,r,2672,[](int,int){return 0;},{}).empty());
for(auto q:{L"き",L"きょ",L"きょう",L"きょうは",L"きょうはいい",L"きょうはいいてんき",L"きょうはいいてんきです",L"きょうはいいてんき",L"きょうはいいてんき",L"きょうはいいてんきだ",L"きょうは",L"きょうも",L"とうきょう",L"とうきょうと",L"とうきょ",L"とうきょう"}){std::cout<<"incremental "<<cv.to_bytes(q)<<std::endl;equal(e.Convert(q,r,{}),e.Convert(q,r,{},false,false,false));}
for(int flags=1;flags<=3;++flags){
    const bool layer=(flags&1)!=0,tail=(flags&2)!=0;
    std::wstring sentence;
    for(int repeat=0;repeat<6;++repeat)sentence+=L"きょうはいいてんきです";
    for(auto input:{sentence,sentence+L"ね",sentence.substr(0,44)+L"くもり",sentence.substr(0,44),
                    sentence,L"きょうは"+sentence,L"きょう"+std::wstring(),std::wstring(L"きょうもあめ")}){
        const auto incremental=e.Convert(input,r,{},layer,tail);
        const auto full=e.Convert(input,r,{},layer,tail,false);
        equal(incremental,full);
    }
}
int cancel=0;assert(e.Convert(L"とうきょうとしんじゅく",r,[&]{return ++cancel>=15;}).candidates.empty());equal(e.Convert(L"とうきょうとしんじゅく",r,{}),e.Convert(L"とうきょうとしんじゅく",r,{},false,false,false));
int found=0;for(auto q:{L"よろしくおねがいしま",L"おはようございま",L"きょうはいいてんきで",L"おつかれさまでし",L"あしたいきま",L"かれがくるまでまつ",L"にほんご"}){auto base=e.Convert(q,r,{}),tail=e.Convert(q,r,{},false,true);auto merged=base;android_tail::merge(q,merged,tail,base);if(!base.candidates.empty())assert(merged.candidates.front().surface==base.candidates.front().surface);else if(std::wstring(q)==L"おはようございま"||std::wstring(q)==L"よろしくおねがいしま"){assert(!merged.candidates.empty()&&merged.candidates.front().surface==std::wstring(q)+L"す");ConversionResult fallback;ConversionCandidate raw;raw.reading=raw.surface=q;fallback.candidates.push_back(raw);android_tail::merge(q,fallback,tail,base);assert(fallback.candidates.front().surface==q&&fallback.candidates.size()>1);}std::cout<<"base="<<base.candidates.size()<<" ";std::cout<<cv.to_bytes(q)<<":";for(auto& c:tail.candidates){if(!(c.correctionMask&4))continue;assert(c.resolvedReading.size()>c.reading.size());assert(c.bunsetsu.front().start==0&&c.bunsetsu.back().start+c.bunsetsu.back().length==static_cast<int>(c.reading.size()));std::cout<<" "<<cv.to_bytes(c.surface)<<"/"<<c.totalCost;++found;}std::cout<<" merged="<<merged.candidates.size()<<std::endl;equal(e.Convert(q,r,{}),base);}assert(found>0);assert(e.Convert(L"おはようございま",r,[]{return true;},false,true).candidates.empty());std::cout<<"Tail candidate paths: "<<found<<"\n";}
