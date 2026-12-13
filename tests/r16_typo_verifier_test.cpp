#include "AndroidTypoVerifier.h"
#include <cassert>
#include <limits>
#include <iostream>
using namespace android_typo;
ConversionCandidate c(std::wstring r,std::wstring s,int cost){ConversionCandidate x;x.reading=r;x.surface=s;x.totalCost=cost;BunsetsuConversion b;b.length=static_cast<int>(r.size());b.reading=r;b.surface=s;x.bunsetsu.push_back(b);return x;}
int main(){
    Reading r{L"きょうはいいてんき",.55,.15,true,false,false,false,false,1};assert(!accept(L"きょうはいいでんき",r,11000,10000));assert(accept(L"きょうはいいでんき",r,14000,10000));
    Reading d{L"つもり",.92,.01,false,false,false,false,true,1};assert(!accept(L"まつもり",d,18000,4000));d.confidence=.96;assert(accept(L"まつもり",d,18000,4000));
    Reading t{L"こんにちは",.80,.1,false,false,true,false,false,1};assert(!accept(L"こんにちわ",t,8000,7000));assert(accept(L"こんにちわ",t,11000,7000));
    Reading q{L"こんにちは",.99,.01,false,false,true,false,false,1};assert(accept(L"こんにちわ",q,8000,9000));assert(!accept(L"こんにちわ",q,8000,10000));q.confidence=std::numeric_limits<double>::quiet_NaN();assert(!accept(L"こんにちわ",q,8000,0));q.confidence=.99;assert(accept(L"こんにちわ",q,std::numeric_limits<int>::max(),std::numeric_limits<int>::min()));
    assert(bounceDelete(L"ありがとうう",L"ありがとう"));assert(!bounceDelete(L"まつもり",L"つもり"));
    auto converter=[](const std::wstring& x){ConversionResult z;if(x==L"こんにちわ")z.candidates={c(x,L"こんにちわ",9000)};else if(x==L"こんにちは"){auto partial=c(x,L"不正",1);partial.bunsetsu[0].length=1;z.candidates={partial,c(x,L"今日は",5000),c(x,L"こんにちは",5100),c(x,L"余分",5200)};}return z;};
    auto out=verify(L"こんにちわ",{q,q},converter);assert((out==std::vector<std::wstring>{L"今日は",L"こんにちは"}));assert(verify(L"未変換",{q},converter).empty());assert(verify(L"こんにちわ",{},converter).empty());std::cout<<"R16 typo verifier passed\n";
}
