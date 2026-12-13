#pragma once
#include "ConversionTypes.h"
#include <algorithm>
#include <cstdint>
#include <set>
#include <utility>
namespace android_layer2 {
// Android 1.7.182 CleanOmissionQuotaPolicy.kt (MIT), adapted to desktop candidates.
inline void prioritizeCleanOmission(std::vector<ConversionCandidate>& c,size_t slots,size_t minClean=3){
    if(c.size()<=2||slots<=2||c.front().correctionMask!=0)return;
    slots=std::min(slots,c.size());minClean=std::max<size_t>(1,std::min(minClean,slots));
    std::vector<bool> chosen(c.size());std::set<std::wstring> surfaces,stems;size_t count=0;
    auto select=[&](size_t i){if(count>=slots||chosen[i]||!surfaces.insert(c[i].surface).second)return false;chosen[i]=true;++count;return true;};
    select(0);size_t clean=1;for(size_t i=1;i<c.size()&&clean<minClean&&count<slots;++i)if(c[i].correctionMask==0&&select(i))++clean;
    std::vector<size_t> deferred,other;
    for(size_t i=1;i<c.size()&&count<slots;++i){if(chosen[i])continue;auto& x=c[i];if(x.correctionMask==0)select(i);else if(x.correctionMask==1){if(x.surface.size()>=3&&!stems.insert(x.surface.substr(0,x.surface.size()-1)).second)deferred.push_back(i);else select(i);}else other.push_back(i);}
    for(auto i:deferred)if(count<slots)select(i);for(auto i:other)if(count<slots)select(i);
    std::vector<ConversionCandidate> out;out.reserve(c.size());for(size_t i=0;i<c.size();++i)if(chosen[i])out.push_back(std::move(c[i]));for(size_t i=0;i<c.size();++i)if(!chosen[i])out.push_back(std::move(c[i]));c=std::move(out);
}
inline void updateBoundaries(ConversionResult& target){target.bestBoundaries.clear();if(target.candidates.empty())return;const auto& b=target.candidates.front().bunsetsu;for(size_t i=0;i+1<b.size();++i)target.bestBoundaries.push_back(b[i].start+b[i].length);}
// Android ExactInputCandidatePromotionPolicy.kt (MIT), adapted to user/learned origins.
inline void promoteExactInput(const std::wstring& reading,ConversionResult& target){
    static const std::set<std::wstring> inputs={L"ての",L"か？",L"なにこれ？",L"はい",L"え",L"き",L"く",L"け",L"こ",L"さ",L"し",L"せ",L"そ",L"た",L"ち",L"て",L"ひ",L"ふ",L"ほ",L"み",L"む",L"め",L"ゆ",L"り",L"ぎ",L"ぐ",L"げ",L"ご",L"ざ",L"じ",L"ず",L"ど",L"ば",L"び",L"ぶ",L"ぼ",L"ぴ",L"ぷ"};
    auto& c=target.candidates;if(c.size()<=1||!inputs.count(reading))return;
    auto it=std::find_if(c.begin(),c.end(),[&](const auto& x){return x.surface==reading;});if(it==c.end())return;
    const size_t exact=static_cast<size_t>(it-c.begin());std::vector<ConversionCandidate> out;out.reserve(c.size());
    for(size_t i=0;i<c.size();++i)if(c[i].sourceMask&12)out.push_back(std::move(c[i]));
    if(!(c[exact].sourceMask&12))out.push_back(std::move(c[exact]));
    for(size_t i=0;i<c.size();++i)if(i!=exact&&!(c[i].sourceMask&12))out.push_back(std::move(c[i]));
    c=std::move(out);updateBoundaries(target);
}
// Preserve the corrected lattice's ranking rather than appending every correction
// behind the normal homophones, while retaining independent AI/user/learned priorities.
inline void merge(const std::wstring& reading,ConversionResult& target,const ConversionResult& baseline,const ConversionResult& corrected,bool exactProtected=false){
    if(corrected.candidates.empty())return;
    auto valid=[&](const ConversionCandidate& c){return !(c.correctionMask&4)&&c.reading==reading&&c.resolvedReading.size()==reading.size()&&!c.surface.empty()&&!c.bunsetsu.empty()&&(c.correctionMask==0?c.resolvedReading==reading:c.resolvedReading!=reading);};
    auto protectedPath=[](const auto& c){return (c.sourceMask&12)!=0;};
    const bool protectedBase=exactProtected||(!target.candidates.empty()&&protectedPath(target.candidates.front()))||std::any_of(baseline.candidates.begin(),baseline.candidates.end(),protectedPath);
    const bool sameBase=target.candidates.empty()||(!baseline.candidates.empty()&&target.candidates.front().surface==baseline.candidates.front().surface&&target.candidates.front().totalCost==baseline.candidates.front().totalCost);
    auto pool=corrected.candidates;pool.erase(std::remove_if(pool.begin(),pool.end(),[&](const auto& c){return !valid(c);}),pool.end());if(pool.empty())return;
    const bool correctedBetter=baseline.candidates.empty()||pool.front().surface==baseline.candidates.front().surface||(!baseline.candidates.front().systemNgramMatched&&pool.front().systemNgramMatched)||((pool.front().systemNgramMatched==baseline.candidates.front().systemNgramMatched)&&pool.front().totalCost<baseline.candidates.front().totalCost);
    auto offer=[](std::vector<ConversionCandidate>& out,const ConversionCandidate& c){if(std::none_of(out.begin(),out.end(),[&](const auto& a){return a.surface==c.surface;}))out.push_back(c);};
    if(!protectedBase&&sameBase&&correctedBetter){
        prioritizeCleanOmission(pool,5);std::vector<ConversionCandidate> merged;merged.reserve(pool.size()+target.candidates.size());
        for(const auto& c:pool)offer(merged,c);for(const auto& c:target.candidates)offer(merged,c);target.candidates=std::move(merged);updateBoundaries(target);
    }else{
        size_t added=0;for(const auto& c:pool){if(added>=5)break;if(c.correctionMask&&c.surface!=reading){const auto n=target.candidates.size();offer(target.candidates,c);added+=target.candidates.size()!=n;}}
    }
}
}
