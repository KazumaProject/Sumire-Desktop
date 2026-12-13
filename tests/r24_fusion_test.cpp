#include "AndroidFusion.h"
#include "AndroidBigramRank.h"
#include <cassert>
#include <iostream>
using namespace android_fusion;
int main(){
 const auto mk=[](const wchar_t* s,int cost,Channel ch=Clean,float edit=0){Input x;x.surface=s;x.reading=L"はし";x.cost=cost;x.channel=ch;x.edit=edit;return x;};
 std::vector<Input> c={mk(L"橋",1000),mk(L"箸",1100),mk(L"端",3500),mk(L"星",900,Flick),mk(L"梨",900,Neural,1)};
 assert(rank(c,{0,1,2,5,5},false,false,2).front()==0);assert(rank(c,{0,3,2,5,5},true,true,2).front()==1);assert(rank(c,{0,1,2,9,5},false,false,2).front()==3);
 c[4].pinned=true;assert(rank(c,{0,1,2,9,5},false,false,2).front()==4);c[4].pinned=false;c[0].standalone=true;c[1].extra=1;assert(rank(c,{0,10,2,0,0},true,true,2).front()==0);
 assert(rank(c,{0,1,2,3,std::numeric_limits<float>::quiet_NaN()},true,true,2).empty());assert(!context(L"東京。",L" "));assert(context(L"東京",L""));assert(context(L"東京。",L"に行く"));
 ConversionCandidate x;x.surface=L"橋";x.reading=x.resolvedReading=L"はし";x.leftId=x.rightId=1;x.totalCost=1000;auto y=x;y.surface=L"箸";y.totalCost=1200;auto z=x;z.surface=L"端";z.totalCost=1100;auto tail=x;tail.surface=L"橋へ";tail.correctionMask=4;std::vector<ConversionCandidate> v={x,tail,y,z};android_bigram::rerank(L"はし",v,{{L"箸",500}},false);assert(v[0].surface==L"箸"&&v[1].surface==L"橋へ"&&v[2].surface==L"橋");v={z,tail,x,y};android_bigram::rerank(L"はし",v,{{L"箸",500}},true);assert(v[0].surface==L"箸"&&v[2].surface==L"端"&&v[3].surface==L"橋");assert(android_bigram::bonus(1,100,100,3)==523);assert(android_bigram::bonus(1,100,100+21*86400,3)==261);assert(android_bigram::bonus(1,100,100,0)==0);
 x.neuralVerified=true;x.neuralEdits=2;x.neuralConfidence=.8f;auto f=from(x,L"はし");assert(f.cost==4600&&std::abs(f.edit-1.4f)<.0001f&&f.channel==Neural);
 auto kana=mk(L"はし",1000),word=mk(L"橋",1000);
 assert(rank({kana,word},{0.f,0.f},false,false,2,Style::Formal).front()==1);
 assert(rank({word,kana},{0.f,0.f},false,false,2,Style::Kana).front()==1);
 assert(rank({kana,word},{0.f,0.f},false,false,2).front()==0);
 assert(numeralPair(L"三週間",L"3週間",L"さんしゅうかん"));
 assert(!numeralPair(L"十分",L"10分",L"じゅうぶん"));
 assert(orthography(L"下さい")==orthography(L"ください"));
 std::cout<<"R24 fusion, context, metadata and learned bigram tests PASS\n";
}
