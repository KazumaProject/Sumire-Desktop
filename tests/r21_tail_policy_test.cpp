#include "AndroidTailPrediction.h"
#include "AndroidLayer2Merge.h"
#include <cassert>
#include <climits>
#include <iostream>
int main(int argc,char** argv){
    using namespace android_tail;
    assert(argc==2);auto cfg=std::filesystem::path(argv[1]);
    std::filesystem::remove(cfg);assert(loadAggressiveness(cfg)==Aggressiveness::Conservative);
    auto set=[&](const std::string& s){std::ofstream f(cfg,std::ios::binary|std::ios::trunc);f<<s;};
    set("standard\r\n");assert(loadAggressiveness(cfg)==Aggressiveness::Standard);set("aggressive\n");assert(loadAggressiveness(cfg)==Aggressiveness::Aggressive);set(std::string(300,'a'));assert(loadAggressiveness(cfg)==Aggressiveness::Conservative);std::filesystem::remove(cfg);
    ConversionCandidate base;base.reading=base.resolvedReading=L"あいう";base.surface=L"基準";base.totalCost=1000;base.bunsetsu={{0,3,L"あいう",L"基準",{}}};
    auto tail=base;tail.resolvedReading=L"あいうえ";tail.surface=L"補完";tail.correctionMask=4;tail.bunsetsu={{0,1,L"あ",L"補",{}},{1,2,L"いう",L"完",{}}};
    tail.totalCost=900;assert(!canPromote(Aggressiveness::Standard,base,tail,false));base.tailIncomplete=true;assert(canPromote(Aggressiveness::Standard,base,tail,false));tail.totalCost=901;assert(!canPromote(Aggressiveness::Standard,base,tail,false));
    tail.totalCost=1500;assert(canPromote(Aggressiveness::Aggressive,base,tail,false));tail.totalCost=1501;assert(!canPromote(Aggressiveness::Aggressive,base,tail,false));base.tailIncomplete=false;tail.totalCost=200;assert(canPromote(Aggressiveness::Standard,base,tail,false));tail.totalCost=201;assert(!canPromote(Aggressiveness::Standard,base,tail,false));tail.totalCost=1000;assert(canPromote(Aggressiveness::Aggressive,base,tail,false));
    tail.totalCost=INT_MIN;base.totalCost=INT_MAX;assert(canPromote(Aggressiveness::Standard,base,tail,false));assert(!canPromote(Aggressiveness::Conservative,base,tail,false));assert(!canPromote(Aggressiveness::Aggressive,base,tail,true));base.systemNgramMatched=true;assert(!canPromote(Aggressiveness::Aggressive,base,tail,false));base.systemNgramMatched=false;base.sourceMask=8;assert(!canPromote(Aggressiveness::Aggressive,base,tail,false));
    base.totalCost=1000;base.sourceMask=1;tail.totalCost=100;ConversionResult normal{{base},{}},tails{{tail},{}};auto target=normal;merge(base.reading,target,tails,normal,Aggressiveness::Standard);assert(target.candidates.size()==2&&target.candidates[0].surface==tail.surface&&target.candidates[1].surface==base.surface&&target.bestBoundaries==std::vector<int>{1}&&target.candidates[0].totalCost==100);
    target=normal;merge(base.reading,target,tails,normal,Aggressiveness::Conservative);assert(target.candidates[0].surface==base.surface);target=normal;merge(base.reading,target,tails,normal,Aggressiveness::Aggressive,true);assert(target.candidates[0].surface==base.surface);
    target=normal;target.candidates[0].surface=L"AI優先";merge(base.reading,target,tails,normal,Aggressiveness::Aggressive);assert(target.candidates[0].surface==L"AI優先");
    auto learned=base;learned.sourceMask=8;learned.surface=L"学習";normal.candidates.push_back(learned);target=normal;merge(base.reading,target,tails,normal,Aggressiveness::Aggressive);assert(target.candidates.front().surface==base.surface);
    auto corrected=tail;corrected.resolvedReading=L"あいえ";corrected.correctionMask=2;ConversionResult corrections{{corrected},{}};target=normal;android_layer2::merge(base.reading,target,normal,corrections);assert(target.candidates.front().surface==base.surface);
    std::cout<<"R21 tail policy: thresholds, overflow, settings, provenance, original rank and boundaries PASS\n";
}
