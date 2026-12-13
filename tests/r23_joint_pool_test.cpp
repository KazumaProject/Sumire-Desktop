#include "AndroidJointPool.h"
#include "AndroidTypoVerifier.h"
#include <cassert>
#include <iostream>
using namespace android_joint;
static ConversionCandidate c(std::wstring surface,int cost=1000,int mask=0,bool neural=false,int src=1,std::wstring reading=L"はい"){
    ConversionCandidate x;x.surface=surface;x.reading=x.resolvedReading=reading;x.totalCost=cost;x.correctionMask=mask;x.neuralVerified=neural;x.sourceMask=src;x.leftId=x.rightId=1;BunsetsuConversion b;b.length=static_cast<int>(reading.size());b.surface=surface;b.reading=reading;x.bunsetsu.push_back(b);return x;
}
int main(){
    assert(skeleton(L"直します")==skeleton(L"直しました"));assert(skeleton(L"友だち") == skeleton(L"友達"));
    std::vector<ConversionCandidate> v={c(L"台子で"),c(L"第ずで",1100,1),c(L"第ずデ",1100,1),c(L"大豆で",1200,1),c(L"台図で"),c(L"代図で"),c(L"題数で",1500,2,true),c(L"題数です",1501,4)};
    auto pool=build(v,5,4);assert(pool.size()==5);assert(pool.front()==0);assert(std::find(pool.begin(),pool.end(),6)!=pool.end());assert(std::count_if(pool.begin(),pool.end(),[&](auto i){return v[i].correctionMask==0;})>=3);
    auto dupe=v;dupe[6].surface=dupe[1].surface;auto dp=build(dupe,5,4);assert(dp.size()==5);
    auto literal=std::vector<ConversionCandidate>{c(L"はい"),c(L"肺"),c(L"灰")};auto p=build(literal);std::vector<double> scores={0,100,1};assert(apply(L"はい",literal,p,scores,false));assert(literal.front().surface==L"はい");
    literal={c(L"はい"),c(L"肺"),c(L"灰")};assert(apply(L"はい",literal,p,scores,true));assert(literal.front().surface==L"肺");
    literal={c(L"肺"),c(L"はい"),c(L"灰")};assert(apply(L"はい",literal,p,{100,0,1},false));assert(literal.front().surface==L"肺");
    literal={c(L"学習",1000,0,false,8),c(L"肺"),c(L"灰")};assert(apply(L"はい",literal,p,scores,true));assert(literal.front().surface==L"学習");
    auto utility=c(L"計算結果");utility.leftId=utility.rightId=-1;utility.resolvedReading.clear();literal={utility,c(L"肺"),c(L"灰")};p=build(literal);assert(p.size()==2&&p[0]==1);assert(apply(L"はい",literal,p,{0,1},false));assert(literal.front().surface==L"計算結果");
    assert(!apply(L"はい",literal,{1,1},{0,1},false));assert(!apply(L"はい",literal,{1},{std::numeric_limits<double>::quiet_NaN()},false));
    ConversionResult normal{{c(L"通常"),c(L"第一補正",1000,2,true),c(L"第二補正",1000,2,true),c(L"別候補")},{}};normal.candidates[2].neuralSecondary=true;auto protectedNormal=normal;mergeVerifiedWithoutAi(normal);assert(normal.candidates[0].surface==L"第一補正"&&normal.candidates[1].surface==L"通常"&&normal.candidates[2].surface==L"第二補正");mergeVerifiedWithoutAi(protectedNormal,true);assert(protectedNormal.candidates[0].surface==L"通常"&&protectedNormal.candidates[1].surface==L"第一補正");
    using namespace android_typo;Reading r{L"ありがとう",.99,.01,false,false,true,false,true,1};auto convert=[](const std::wstring& s){return ConversionResult{{c(s==L"ありがとう"?L"有難う":s,s==L"ありがとう"?1000:12000,0,false,1,s)}, {}};};auto paths=verifyPaths(L"ありがとうう",{r},convert);assert(paths.size()==1&&paths.front().neuralVerified&&paths.front().reading==L"ありがとうう"&&paths.front().resolvedReading==L"ありがとう"&&paths.front().bunsetsu.front().length==6&&paths.front().totalCost==1000);assert(full(paths.front(),L"ありがとうう"));
    std::cout<<"R23 joint pool, verified path metadata, exact priority, protected and utility retention: PASS\n";
}
