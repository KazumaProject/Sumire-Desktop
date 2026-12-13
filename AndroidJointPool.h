#pragma once
// Desktop adaptation of Android 1.7.182 JointCandidatePoolBuilder.kt (MIT).
#include "AndroidLayer2Merge.h"
#include "AndroidFusion.h"
#include <map>
#include <limits>
#include <cmath>
namespace android_joint {
inline std::wstring skeleton(std::wstring s){
    if(s.size()<=2)return s;
    static const std::pair<std::wstring,std::wstring> pairs[]={{L"良く",L"よく"},{L"良い",L"いい"},{L"友だち",L"友達"},{L"ともだち",L"友達"},{L"越え",L"超え"},{L"下さい",L"ください"},{L"出来る",L"できる"},{L"分かる",L"わかる"},{L"行く",L"いく"},{L"行か",L"いか"},{L"見る",L"みる"},{L"見ら",L"みら"},{L"来る",L"くる"},{L"言う",L"いう"},{L"事",L"こと"},{L"為",L"ため"}};
    for(const auto& p:pairs){size_t at=0;while((at=s.find(p.first,at))!=s.npos){s.replace(at,p.first.size(),p.second);at+=p.second.size();}}
    for(const std::wstring suffix:{L"ていません",L"ていました",L"ています",L"ませんでした",L"ました",L"ません",L"ます",L"でした",L"です"})if(s.size()>suffix.size()+1&&s.compare(s.size()-suffix.size(),suffix.size(),suffix)==0){s.resize(s.size()-suffix.size());s+=L'§';break;}return s;
}
inline bool protectedPath(const ConversionCandidate& c){return (c.sourceMask&12)!=0;}
inline bool eligible(const ConversionCandidate& c){return !c.surface.empty()&&!c.resolvedReading.empty()&&(c.leftId>=0&&c.rightId>=0||protectedPath(c)||c.neuralVerified);}
inline std::vector<size_t> quota(const std::vector<ConversionCandidate>& c,const std::vector<size_t>& ids,size_t count){
    std::vector<ConversionCandidate> copy;for(auto i:ids)copy.push_back(c[i]);android_layer2::prioritizeCleanOmission(copy,count);
    std::vector<size_t> out;std::set<size_t> seen;for(auto& v:copy)for(auto i:ids)if(!seen.count(i)&&c[i].surface==v.surface){out.push_back(i);seen.insert(i);break;}return out;
}
inline std::vector<size_t> build(const std::vector<ConversionCandidate>& c,size_t maxPool=12,size_t per=4){
    if(!maxPool||!per)return {};std::vector<size_t> base,tail,neural;
    for(size_t i=0;i<c.size();++i){if(!eligible(c[i]))continue;if(c[i].neuralVerified){if(neural.size()<per)neural.push_back(i);}else if(c[i].correctionMask&4)tail.push_back(i);else base.push_back(i);}
    const bool topTail=!tail.empty()&&(base.empty()||tail.front()<base.front());const bool clean=!topTail&&!base.empty()&&!c[base.front()].correctionMask;
    if(clean)tail.erase(std::remove_if(tail.begin(),tail.end(),[&](size_t i){return static_cast<int64_t>(c[i].totalCost)>static_cast<int64_t>(c[base.front()].totalCost)+500;}),tail.end());
    const size_t unreserved=tail.empty()?maxPool:std::min(per,maxPool);auto ordered=clean?quota(c,base,unreserved):base;
    std::set<std::wstring> prefix;for(size_t j=0;j<std::min(unreserved,ordered.size());++j)prefix.insert(c[ordered[j]].surface);
    std::set<std::wstring> newNeural;for(auto i:neural)if(!prefix.count(c[i].surface))newNeural.insert(c[i].surface);
    const size_t reserve=std::min(newNeural.size(),maxPool<3?size_t(0):maxPool<=5?size_t(1):std::min(size_t(2),per));
    const size_t cap=maxPool-reserve,target=tail.empty()?cap:std::min(per,cap);if(clean&&target!=unreserved)ordered=quota(c,base,target);
    std::vector<size_t> out,deferred;std::set<std::wstring> seen,skels;
    auto offer=[&](size_t i,bool diverse){if(seen.count(c[i].surface)||out.size()>=maxPool)return false;auto key=skeleton(c[i].surface);if(diverse&&!protectedPath(c[i])&&!c[i].systemNgramMatched&&skels.count(key)){deferred.push_back(i);return false;}seen.insert(c[i].surface);skels.insert(key);out.push_back(i);return true;};
    size_t tb=0,bb=0;if(topTail&&!tail.empty())tb+=offer(tail.front(),true);
    for(auto i:ordered){if(bb>=per||out.size()>=cap)break;bb+=offer(i,true);}for(auto i:tail){if(tb>=per||out.size()>=cap)break;tb+=offer(i,true);}for(auto i:neural)offer(i,true);
    for(size_t j=0;j<std::max(tail.size(),ordered.size())&&out.size()<maxPool;++j){if(j<tail.size())offer(tail[j],true);if(j<ordered.size())offer(ordered[j],true);}for(auto i:deferred)offer(i,false);return out;
}
// KanaTypoCandidateMerger.kt: in the no-Layer-C route, primary corrections lead,
// secondary corrections follow the original incumbent; a protected incumbent stays first.
inline void mergeVerifiedWithoutAi(ConversionResult& result,bool forceProtect=false){
    auto& c=result.candidates;std::vector<ConversionCandidate> ordinary,verified;for(const auto& v:c)(v.neuralVerified?verified:ordinary).push_back(v);if(verified.empty())return;
    const bool protectedFirst=forceProtect||(!ordinary.empty()&&(protectedPath(ordinary.front())||(ordinary.front().correctionMask&4)||!eligible(ordinary.front())));
    std::vector<ConversionCandidate> out;std::set<std::wstring> seen;auto add=[&](const ConversionCandidate& v){if(seen.insert(v.surface).second)out.push_back(v);};
    if(!protectedFirst)for(const auto& v:verified)if(!v.neuralSecondary)add(v);
    if(!ordinary.empty())add(ordinary.front());
    for(const auto& v:verified)if(protectedFirst||v.neuralSecondary)add(v);
    for(const auto& v:ordinary)add(v);
    c=std::move(out);android_layer2::updateBoundaries(result);
}
// Apply scored pool, keep non-pool candidates in original order. Preserve the user/learned
// incumbent and explicit exact-input precedence (Android finalizeRerankedCandidates).
inline bool apply(const std::wstring& reading,std::vector<ConversionCandidate>& c,const std::vector<size_t>& pool,const std::vector<double>& scores,bool hasRightContext,const std::wstring& leftContext=L"",android_fusion::Style style=android_fusion::Style::Standard,int strength=3){
    if(pool.empty()||pool.size()!=scores.size())return false;std::set<size_t> used;for(size_t i=0;i<pool.size();++i)if(pool[i]>=c.size()||!used.insert(pool[i]).second||!std::isfinite(scores[i]))return false;
    bool exactAhead=true;auto exact=std::find_if(c.begin(),c.end(),[&](const auto& x){return x.surface==reading;});if(exact!=c.end())exactAhead=std::all_of(c.begin(),exact,protectedPath);
    std::vector<android_fusion::Input> features;
    std::vector<float> lm;
    std::vector<const ConversionCandidate*> routes;
    const bool external=hasRightContext||android_fusion::context(leftContext,L"");
    auto include=[&](const ConversionCandidate& path,size_t i,bool alternate){
        auto input=android_fusion::from(path,reading);
        input.alternate=alternate;
        if(external&&strength!=3&&(path.sourceMask&12)==8)input.pinned=false;
        features.push_back(input);
        routes.push_back(&path);
        lm.push_back(static_cast<float>(scores[i]));
    };
    for(size_t i=0;i<pool.size();++i)include(c[pool[i]],i,false);
    for(size_t i=0;i<pool.size();++i)for(const auto& route:c[pool[i]].alternatePaths)
        if(route.surface==c[pool[i]].surface)include(route,i,true);
    auto order=android_fusion::rank(features,lm,external,hasRightContext,reading.size(),style);
    if(order.empty())return false;
    ConversionResult result;
    std::set<std::wstring> surfaces;
    auto add=[&](const auto& candidate){
        if(surfaces.insert(candidate.surface).second)result.candidates.push_back(candidate);
    };
    if(!c.empty()&&(!eligible(c.front())||(protectedPath(c.front())&&
        (!external||strength==3||(c.front().sourceMask&4)))))add(c.front());
    for(auto i:order)add(*routes[i]);
    for(auto& path:c)add(path);
    if(!hasRightContext&&exactAhead&&style!=android_fusion::Style::Formal)
        android_layer2::promoteExactInput(reading,result);
    c=std::move(result.candidates);return true;
}
}
