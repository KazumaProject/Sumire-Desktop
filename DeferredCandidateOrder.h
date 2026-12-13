#pragma once
#include <algorithm>
#include <vector>
#include <string>
#include "ConversionTypes.h"
inline bool ReorderDeferredAlternatives(std::vector<std::wstring>& candidates,int selected,const std::vector<std::wstring>& ranked){
    if(selected<0||static_cast<size_t>(selected)>=candidates.size())return false;
    auto result=candidates;const auto index=static_cast<size_t>(selected);
    std::vector<std::wstring> alternatives;
    auto append=[&](const std::wstring& s){if(s!=candidates[index]&&std::find(candidates.begin(),candidates.end(),s)!=candidates.end()&&std::find(alternatives.begin(),alternatives.end(),s)==alternatives.end())alternatives.push_back(s);};
    for(const auto& s:ranked)append(s);for(const auto& s:candidates)append(s);
    if(alternatives.size()+1!=result.size())return false;
    size_t j=0;for(size_t i=0;i<result.size();++i)if(i!=index)result[i]=alternatives[j++];
    if(result==candidates)return false;candidates.swap(result);return true;
}

inline std::vector<std::wstring> DeferredSegmentOrder(const std::vector<ConversionCandidate>& ranked,int start,int end){
    std::vector<std::wstring> result;
    if(start<0||end<=start)return result;
    for(const auto& path:ranked){for(const auto& b:path.bunsetsu){if(b.start==start&&b.length==end-start&&!b.surface.empty()&&std::find(result.begin(),result.end(),b.surface)==result.end())result.push_back(b.surface);}}
    return result;
}
