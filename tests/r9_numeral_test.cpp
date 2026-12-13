#include "AndroidNumeralCandidates.h"
#include <cassert>
#include <iostream>
using namespace android_numeral;
int main(){
 assert(variants(L"一週間",L"いっしゅうかん")==std::vector<std::wstring>{L"1週間"});
 assert(variants(L"2週間",L"にしゅうかん")==std::vector<std::wstring>{L"二週間"});
 assert(variants(L"十二月二十五日")==std::vector<std::wstring>{L"12月25日"});
 assert(variants(L"4時5分")==std::vector<std::wstring>{L"四時五分"});
 assert(variants(L"午前一時")==std::vector<std::wstring>{L"午前1時"});
 assert(variants(L"一時的").empty());assert(variants(L"二時限").empty());assert(variants(L"一番").empty());assert(variants(L"十分",L"じゅうぶん").empty());assert(variants(L"二人").empty());assert(variants(L"一本道").empty());assert(variants(L"三位一体").empty());assert(variants(L"100週間").empty());assert(variants(L"１２週間").empty());
 ConversionResult r;ConversionCandidate c;c.surface=L"一週間";c.totalCost=123;r.candidates.push_back(c);append(r,L"いっしゅうかん");assert(r.candidates.size()==2&&r.candidates[0].surface==L"一週間"&&r.candidates[1].surface==L"1週間"&&r.candidates[1].totalCost==123);append(r,L"いっしゅうかん");assert(r.candidates.size()==2);
 std::cout<<"Numeral/counter and time/date orthography checks passed\n";
}
