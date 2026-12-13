#include "AndroidRomajiPolicy.h"
#include <cassert>
#include <unordered_map>
#include <iostream>
struct Entry{std::wstring kana;int consume;};
struct Span{size_t rawStart,rawEnd;std::wstring text;};
using Map=std::unordered_map<std::wstring,Entry>;
int main(){using namespace android_romaji; Flags f;
assert(parseHeader(L"# SUMIRE_ANDROID_ROMAJI_V1\t0\t1",f)&&f.enabled&&!f.autoN&&f.autoSokuon);
assert(!parseHeader(L"# SUMIRE_ANDROID_ROMAJI_V1\t2\t0",f));
Map m={{L"ka",{L"か",2}},{L"ta",{L"た",2}},{L"pp",{L"★",2}},{L"pa",{L"ぱ",2}},{L"a",{L"あ",1}},{L"nn",{L"☆",2}},{L"abcdef",{L"独自",6}}};
auto convert=[&](std::wstring in,Flags flags){std::wstring o;size_t end=0;for(auto& s:spans<Map,Span>(in,m,6,flags)){assert(s.rawStart==end&&s.rawEnd>s.rawStart);end=s.rawEnd;o+=s.text;}assert(end==in.size());return o;};
for(bool n:{false,true})for(bool s:{false,true}){Flags flags{true,n,s};assert(convert(L"kanta",flags)==(n?L"かんた":L"かnた"));assert(convert(L"ppa",flags)==(s?L"っぱ":L"★あ"));assert(convert(L"nn",flags)==L"☆");assert(convert(L"abcdef",flags)==L"独自");assert(convert(L"n",flags)==L"n");}
assert(automatic(L'ｎ',L'k',{true,true,true})==L'ん');assert(automatic(L'p',L'ｐ',{true,true,true})==L'っ');assert(!automatic(L'n',L'!',{true,true,true}));assert(!automatic(L'n',L'y',{true,true,true}));
m[L"a"].consume=2147483647;assert(convert(L"!a",{true,true,true})==L"!あ");std::cout<<"romaji policy PASS\n";}
