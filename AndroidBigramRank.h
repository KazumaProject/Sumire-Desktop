#pragma once
#include "ConversionTypes.h"
#include <algorithm>
#include <cmath>
#include <map>
namespace android_bigram {
inline int bonus(int count,long long used,long long now,int strength){if(strength<1||strength>3)return 0;double days=used>0?std::max(0.0,(static_cast<double>(now)-used)/86400.):0.;double scale=strength==3?1.:strength==2?.6:.3;int cap=strength==3?900:strength==2?550:280;return std::clamp(static_cast<int>((350.+250.*std::log1p(std::max(1,count)))*scale*std::pow(.5,days/(strength==3?21.:strength==2?14.:7.))),0,cap);}
inline void rerank(const std::wstring& raw,std::vector<ConversionCandidate>& c,const std::map<std::wstring,int>& bonuses,bool preserve){
 if(raw.empty()||bonuses.empty()||c.size()<2)return;
 std::vector<size_t> slots,boosted,rest;auto b=[&](size_t i){auto it=bonuses.find(c[i].surface);return it==bonuses.end()?0:std::max(0,it->second);};auto cost=[&](size_t i){return static_cast<long long>(c[i].totalCost)-b(i);};
 for(size_t i=0;i<c.size();++i){auto& x=c[i];if(x.reading!=raw||(!x.resolvedReading.empty()&&x.resolvedReading!=raw)||(x.correctionMask&4)||x.neuralVerified||((x.leftId<0||x.rightId<0)&&!(x.sourceMask&12)&&x.surface!=raw&&
        !(x.surface.size()==raw.size()&&std::equal(raw.begin(),raw.end(),x.surface.begin(),[](wchar_t y,wchar_t s){
            return (y>=0x3041&&y<=0x3096?y+0x60:y)==s;
        }))))continue;slots.push_back(i);(b(i)>0?boosted:rest).push_back(i);}
 if(slots.size()<2||boosted.empty())return;std::vector<size_t> order;
 if(!preserve){order=slots;std::stable_sort(order.begin(),order.end(),[&](auto a,auto z){return cost(a)<cost(z);});}else{std::stable_sort(boosted.begin(),boosted.end(),[&](auto a,auto z){return cost(a)<cost(z);});size_t a=0,z=0;while(a<boosted.size()&&z<rest.size()){if(cost(boosted[a])<c[rest[z]].totalCost)order.push_back(boosted[a++]);else order.push_back(rest[z++]);}order.insert(order.end(),boosted.begin()+a,boosted.end());order.insert(order.end(),rest.begin()+z,rest.end());}
 std::vector<ConversionCandidate> copy;for(auto i:order)copy.push_back(c[i]);for(size_t i=0;i<slots.size();++i)c[slots[i]]=std::move(copy[i]);
}
}
