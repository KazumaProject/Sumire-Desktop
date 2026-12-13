#include "AndroidNumberReading.h"
#include <cassert>
#include <iostream>
using namespace android_number;
int main(){struct Case{const wchar_t* reading;Int n;};const Case cases[]={{L"いち",1LL},{L"し",4LL},{L"よ",4LL},{L"く",9LL},{L"じゅう",10LL},{L"いちじゅう",10LL},{L"にじゅう",20LL},{L"ひゃく",100LL},{L"せん",1000LL},{L"いちまん",10000LL},{L"にせんごひゃくじゅう",2510LL},{L"いちまんにせんさんびゃくよんじゅうご",12345LL},{L"さんびゃく",300LL},{L"ろっぴゃく",600LL},{L"はっぴゃく",800LL},{L"さんぜん",3000LL},{L"はっせん",8000LL},{L"じゅうまん",100000LL},{L"いっちょう",1000000000000LL},{L"しじゅう",40LL},{L"じゅうし",14LL},{L"じゅうよ",14LL},{L"じゅうく",19LL},{L"さんひゃく",300LL},{L"はちせん",8000LL}};for(auto& c:cases)assert(parse(c.reading)==c.n);
 for(auto s:{L"さんぜろいち",L"いちいち",L"さんさん",L"よしよし",L"しせん",L"くちょう",L"ちょうせん",L"ごご",L"さんご",L"しえん",L"しじ",L"よせん",L"しせん",L"くせん",L"しけい",L"しがいせん",L"じゅうひゃく",L"せんせん",L"いちまんにおく",L"いちまんにまん"})assert(!parse(s));assert(!parse(L""));assert(parse(L"ぜろ")==0);assert(parse(L"れい")==0);std::wstring repeated;for(int i=0;i<20;++i)repeated+=L"きゅう";assert(!parse(repeated));
 assert(kanji(12345)==L"一万二千三百四十五");assert(mixed(12345)==L"1万2345");assert(kanji(1000000000000LL)==L"一兆");assert(kanji(9223372036854775807LL)==L"九百二十二京三千三百七十二兆三百六十八億五千四百七十七万五千八百七");
 auto find=[](const auto& fs,const auto& text){return std::any_of(fs.begin(),fs.end(),[&](auto& f){return f.surface==text;});};auto f=forms(12345);assert(find(f,L"12,345")&&find(f,L"１２３４５"));assert(find(forms(100000000),L"10⁸"));assert(find(forms(1),L"①")&&find(forms(1),L"❶")&&find(forms(1),L"Ⅰ")&&find(forms(1),L"⒈")&&find(forms(1),L"⑴"));assert(find(forms(50),L"㊿")&&find(forms(50),L"Ⅼ"));assert(find(forms(0),L"⓿"));assert(!find(forms(4294967297LL),L"①"));assert(!find(forms(1,false),L"①"));
 assert(find(digitForms(L"０１０５"),L"01:05")&&find(digitForms(L"0105"),L"1月5日"));assert(find(digitForms(L"2959"),L"29:59"));assert(!find(digitForms(L"2960"),L"29:60"));assert(digitForms(L"1a").empty());assert(digitForms(L"9999999999999999999999999999999").size()==2);assert(find(counterForms(L"よじ"),L"4時")&&find(counterForms(L"くじ"),L"９時")&&find(counterForms(L"さんぜんえん"),L"3000円"));assert(counterForms(L"しえん").empty()&&counterForms(L"しじ").empty());
 const std::vector<std::wstring> symbols[] = {
{L"⓪",L"⓿"},
{L"①",L"❶",L"Ⅰ",L"ⅰ",L"⒈",L"⑴"},
{L"②",L"❷",L"Ⅱ",L"ⅱ",L"⒉",L"⑵"},
{L"③",L"❸",L"Ⅲ",L"ⅲ",L"⒊",L"⑶"},
{L"④",L"❹",L"Ⅳ",L"ⅳ",L"⒋",L"⑷"},
{L"⑤",L"❺",L"Ⅴ",L"ⅴ",L"⒌",L"⑸"},
{L"⑥",L"❻",L"Ⅵ",L"ⅵ",L"⒍",L"⑹"},
{L"⑦",L"❼",L"Ⅶ",L"ⅶ",L"⒎",L"⑺"},
{L"⑧",L"❽",L"Ⅷ",L"ⅷ",L"⒏",L"⑻"},
{L"⑨",L"❾",L"Ⅸ",L"ⅸ",L"⒐",L"⑼"},
{L"⑩",L"❿",L"Ⅹ",L"ⅹ",L"⒑",L"⑽"},
{L"⑪",L"Ⅺ",L"ⅺ",L"⒒",L"⑾"},
{L"⑫",L"Ⅻ",L"ⅻ",L"⒓",L"⑿"},
{L"⑬",L"⒔",L"⒀"},
{L"⑭",L"⒕",L"⒁"},
{L"⑮",L"⒖",L"⒂"},
{L"⑯",L"⒗",L"⒃"},
{L"⑰",L"⒘",L"⒄"},
{L"⑱",L"⒙",L"⒅"},
{L"⑲",L"⒚",L"⒆"},
{L"⑳",L"⒛",L"⒇"},
{L"㉑"},
{L"㉒"},
{L"㉓"},
{L"㉔"},
{L"㉕"},
{L"㉖"},
{L"㉗"},
{L"㉘"},
{L"㉙"},
{L"㉚"},
{L"㉛"},
{L"㉜"},
{L"㉝"},
{L"㉞"},
{L"㉟"},
{L"㊱"},
{L"㊲"},
{L"㊳"},
{L"㊴"},
{L"㊵"},
{L"㊶"},
{L"㊷"},
{L"㊸"},
{L"㊹"},
{L"㊺"},
{L"㊻"},
{L"㊼"},
{L"㊽"},
{L"㊾"},
{L"㊿",L"Ⅼ",L"ⅼ"}
};
 for(Int n=0;n<=50;++n){std::vector<std::wstring> actual;for(auto& f:forms(n))if(f.score>=8460)actual.push_back(f.surface);assert(actual==symbols[n]);}
 ConversionResult r;ConversionCandidate c;c.surface=L"壱";r.candidates.push_back(c);auto before=r.candidates.size();append(r,L"いち");auto size=r.candidates.size();assert(size>5&&r.candidates[0].surface==L"壱");append(r,L"いち");assert(r.candidates.size()==size);for(size_t i=before;i<size;++i)assert(r.candidates[i].bunsetsu[0].length==2);
 std::cout<<"Android number-reading fixtures and format/dedup/bounds tests passed\n";
}
