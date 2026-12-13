#include "../AndroidNgWords.h"
#include <iostream>
#include <cstdlib>
static void check(bool ok){if(!ok){std::cerr<<"FAIL\n";std::exit(1);}}
static ConversionCandidate make(const std::wstring& read,const std::wstring& surface){ConversionCandidate c;c.reading=read;c.surface=surface;BunsetsuConversion b;b.length=static_cast<int>(read.size());b.reading=read;b.surface=surface;b.alternatives={surface,L"blocked",read};c.bunsetsu.push_back(b);return c;}
int main(){std::vector<AndroidNgRule> rules={{false,{},L"blocked"}};ConversionResult r;r.candidates={make(L"よみ",L"blocked")};r.bestBoundaries={1};FilterAndroidCandidates(rules,L"よみ",r,true);check(r.candidates.size()==1&&r.candidates[0].surface==L"よみ"&&r.candidates[0].bunsetsu[0].length==2&&r.bestBoundaries.empty());r.candidates={make(L"よみ",L"blocked")};FilterAndroidCandidates(rules,L"よみ",r,false);check(r.candidates.empty());r.candidates={make(L"よみ",L"読み")};FilterAndroidCandidates(rules,L"よみ",r,true);check(r.candidates[0].bunsetsu[0].alternatives.size()==2);r.candidates.clear();FilterAndroidCandidates({},L"",r,true);check(r.candidates.empty());std::cout<<"4 fallback checks passed\n";}
