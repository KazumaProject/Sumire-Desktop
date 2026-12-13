#pragma once
// Desktop adaptation of Android ShortWordDakutenRescue.kt (1.7.182, MIT).
#include "AndroidTypoVerifier.h"
#include <utility>
#include <map>
namespace android_typo {
inline bool rescueReading(const std::wstring& reading){
    return reading.size()>=3&&reading.size()<=8&&std::all_of(reading.begin(),reading.end(),[](wchar_t c){return (c>=0x3041&&c<=0x3096)||c==0x30fc;});
}
inline std::wstring voiceAdditions(wchar_t c){
    switch(c){
    case L'か':return L"が";case L'き':return L"ぎ";case L'く':return L"ぐ";case L'け':return L"げ";case L'こ':return L"ご";
    case L'さ':return L"ざ";case L'し':return L"じ";case L'す':return L"ず";case L'せ':return L"ぜ";case L'そ':return L"ぞ";
    case L'た':return L"だ";case L'ち':return L"ぢ";case L'つ':return L"づ";case L'て':return L"で";case L'と':return L"ど";
    case L'は':return L"ぱば";case L'ひ':return L"ぴび";case L'ふ':return L"ぷぶ";case L'へ':return L"ぺべ";case L'ほ':return L"ぽぼ";
    default:return {};
    }
}
inline std::vector<std::wstring> rescueReadings(const std::wstring& original){
    std::vector<std::wstring> out;if(!rescueReading(original))return out;
    std::vector<std::pair<size_t,std::wstring>> positions;
    for(size_t i=0;i<original.size();++i){auto a=voiceAdditions(original[i]);if(!a.empty())positions.emplace_back(i,std::move(a));}
    for(const auto& p:positions)for(auto alt:p.second){auto s=original;s[p.first]=alt;out.push_back(std::move(s));if(out.size()==8)return out;}
    for(size_t a=0;a<positions.size();++a)for(size_t b=a+1;b<positions.size();++b){
        auto s=original;s[positions[b].first]=positions[b].second[0];
        for(auto alt:positions[a].second){s[positions[a].first]=alt;out.push_back(s);if(out.size()==8)return out;}
    }return out;
}
inline std::vector<std::wstring> rescue(const std::wstring& original,const ConversionResult& base,const std::function<ConversionResult(const std::wstring&)>& convert){
    if(!rescueReading(original)||!convert)return {};
    auto top=std::find_if(base.candidates.begin(),base.candidates.end(),[&](const auto& c){return full(c,original);});
    if(top==base.candidates.end()||top->totalCost<8000)return {};
    struct Ranked{int cost;std::wstring surface;};std::vector<Ranked> ranked;
    for(const auto& reading:rescueReadings(original)){
        auto result=convert(reading);size_t n=0;
        for(const auto& c:result.candidates){if(!full(c,reading))continue;if(n++==2)break;
            if(static_cast<int64_t>(top->totalCost)-c.totalCost<2500){if(n==1)break;continue;}
            if(c.surface!=original&&c.surface!=top->surface)ranked.push_back({c.totalCost,c.surface});
        }
    }
    std::stable_sort(ranked.begin(),ranked.end(),[](const auto& a,const auto& b){return a.cost<b.cost;});
    std::vector<std::wstring> out;for(const auto& r:ranked){if(std::find(out.begin(),out.end(),r.surface)==out.end())out.push_back(r.surface);if(out.size()==5)break;}return out;
}
// Shared entry point for desktop explicit conversion and portable integration tests.
inline std::vector<std::wstring> verifiedWithRescue(const std::wstring& original,const std::vector<Reading>& details,const std::function<ConversionResult(const std::wstring&)>& convert){
    if(!convert||(details.empty()&&rescueReadings(original).empty()))return {};
    std::map<std::wstring,ConversionResult> cache;
    auto cached=[&](const std::wstring& text){auto it=cache.find(text);if(it==cache.end())it=cache.emplace(text,convert(text)).first;return it->second;};
    const auto base=cached(original);
    auto corrections=verify(original,details,cached,&base);
    if(corrections.size()<5)for(const auto& surface:rescue(original,base,cached)){
        if(std::find(corrections.begin(),corrections.end(),surface)==corrections.end())corrections.push_back(surface);
        if(corrections.size()>=5)break;
    }
    return corrections;
}
}
