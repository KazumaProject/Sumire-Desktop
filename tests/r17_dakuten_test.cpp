#include "AndroidDakutenRescue.h"
#include <cassert>
#include <iostream>
using namespace android_typo;
ConversionCandidate make(const std::wstring& r,const std::wstring& s,int cost){ConversionCandidate c;c.reading=r;c.surface=s;c.totalCost=cost;BunsetsuConversion b;b.length=static_cast<int>(r.size());b.reading=r;b.surface=s;c.bunsetsu.push_back(b);return c;}
int main(){
 assert((rescueReadings(L"あふり")==std::vector<std::wstring>{L"あぷり",L"あぶり"}));
 assert((rescueReadings(L"はすわーと")==std::vector<std::wstring>{L"ぱすわーと",L"ばすわーと",L"はずわーと",L"はすわーど",L"ぱずわーと",L"ばずわーと",L"ぱすわーど",L"ばすわーど"}));
 assert(rescueReadings(L"はひふへほ").size()==8);assert(rescueReadings(L"かき").empty());assert(rescueReadings(L"1234").empty());
 ConversionResult base;base.candidates={make(L"あふり",L"あふり",8000)};int calls=0;
 auto conv=[&](const std::wstring& r){++calls;ConversionResult z;if(r==L"あぷり"){auto partial=make(r,L"不正",0);partial.bunsetsu[0].length=1;z.candidates={partial,make(r,L"アプリ",4000),make(r,L"あぷり",5501)};}else z.candidates={make(r,L"炙り",5500)};return z;};
 assert((rescue(L"あふり",base,conv)==std::vector<std::wstring>{L"アプリ",L"炙り"}));assert(calls==2);
 base.candidates[0].totalCost=7999;assert(rescue(L"あふり",base,conv).empty()&&calls==2);assert(rescue(L"あふり",{},conv).empty()&&calls==2);
 calls=0;auto counted=[&](const std::wstring& r){if(r==L"あふり"){++calls;ConversionResult x;x.candidates={make(r,r,8000)};return x;}return conv(r);};Reading detail{L"あぷり",.99,.01,false,false,false,false,false,1};auto merged=verifiedWithRescue(L"あふり",{detail},counted);assert(!merged.empty()&&calls==3);assert(verifiedWithRescue(L"あいう",{},counted).empty()&&calls==3);
 std::cout<<"R17 dakuten reading order, limits and cost threshold tests passed\n";
}
