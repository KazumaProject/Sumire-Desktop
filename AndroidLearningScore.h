#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace android_learning_score {
struct Profile{int minimum;double wordDays,phraseDays,wordEvents,phraseEvents,explicitBase,implicitBase,freqWeight,explicitWeight;int wordCap,phraseCap,recent,minimumUsage,penalty;};
inline Profile profile(int strength){switch(strength){case 3:return {800,30,14,0,0,900,250,550,650,3400,2600,150,1,900};case 2:return {1400,14,7,400,150,450,120,400,400,2100,1500,80,2,1100};default:return {2000,7,3,150,60,180,50,240,220,1050,650,0,2147483647,1300};}}
inline int base(int score){return std::clamp(score>0?score:4500,2500,7500);}
struct Stats{int baseScore=4500,usage=1,explicitCount=0,penalty=0;bool phrase=false;std::int64_t timestamp=0,event=0;};
inline int effective(const Stats& e,int strength,std::int64_t nowSeconds,std::int64_t currentEvent){
    auto p=profile(strength);double days=e.timestamp>0?std::max(0.0,(static_cast<double>(nowSeconds)-static_cast<double>(e.timestamp))/86400.0):0.0;double decay=std::pow(.5,days/(e.phrase?p.phraseDays:p.wordDays));double eventHalf=e.phrase?p.phraseEvents:p.wordEvents;
    if(eventHalf>0&&currentEvent>0&&e.event>0)decay=std::min(decay,std::pow(.5,std::max(0.0,static_cast<double>(currentEvent)-static_cast<double>(e.event))/eventHalf));
    int usage=std::max(1,e.usage),explicitCount=std::max(0,e.explicitCount);double raw=(explicitCount?p.explicitBase:p.implicitBase)+p.freqWeight*std::log1p(usage)+p.explicitWeight*std::log1p(explicitCount);
    int bonus=std::clamp(static_cast<int>(raw*decay),0,e.phrase?p.phraseCap:p.wordCap);int recent=p.recent>0&&usage>=p.minimumUsage&&e.timestamp>0&&days<1&&e.penalty==0?static_cast<int>((1-days)*p.recent):0;
    auto net=std::max<std::int64_t>(0,static_cast<std::int64_t>(bonus)+recent-static_cast<std::int64_t>(p.penalty)*std::max(0,e.penalty));return std::max(p.minimum,base(e.baseScore)-static_cast<int>(net));
}
inline bool strong(const Stats& e,int strength){return strength==3?(e.explicitCount>=1||e.usage>=2):strength==2?(e.penalty==0&&e.usage>=3&&e.explicitCount>=2):false;}
}
