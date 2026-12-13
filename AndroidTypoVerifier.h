#pragma once
// Desktop adapter for Android 1.7.182 ViterbiCorrectionVerifier.kt.
// Physical touch priors, ASCII residue and Android-specific Layer-2 metadata are not available here.
#include "ConversionTypes.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <vector>
namespace android_typo {
struct Reading {
    std::wstring text;
    double confidence=0, maxKeep=1;
    bool branch=false, leading=false, trailing=false, swap=false, deletion=false;
    int edits=0;
    bool twoAxis=false,soft=false;
};
inline bool bounceDelete(const std::wstring& a,const std::wstring& b){
    if(a.size()!=b.size()+1)return false;
    for(size_t i=0;i<a.size();++i)if((a[i]==L'っ'||(i&&a[i]==a[i-1])||(i+1<a.size()&&a[i]==a[i+1]))&&a.substr(0,i)+a.substr(i+1)==b)return true;
    return false;
}
inline bool accept(const std::wstring& original,const Reading& r,int origCost,int newCost,int softBaseline=std::numeric_limits<int>::max()){
    if(original.empty()||r.text.empty()||original==r.text||r.edits<=0||!std::isfinite(r.confidence)||!std::isfinite(r.maxKeep)||r.confidence<0||r.confidence>1||r.maxKeep<0||r.maxKeep>1)return false;
    const auto delta=static_cast<std::int64_t>(r.text.size())-static_cast<std::int64_t>(original.size());
    const auto improvement=static_cast<std::int64_t>(origCost)-newCost;
    const auto op=static_cast<std::int64_t>(origCost)/static_cast<std::int64_t>(original.size());
    const auto cp=static_cast<std::int64_t>(newCost)/static_cast<std::int64_t>(r.text.size());
    const bool primary=!r.branch&&!r.twoAxis&&r.confidence>=.80;
    const bool shortWord=original.size()<=6;
    const bool completion=delta==1&&r.text.compare(0,original.size(),original)==0&&!r.swap&&!r.deletion;
    if(r.soft)return !r.trailing&&!shortWord&&static_cast<std::int64_t>(std::min(origCost,softBaseline))-newCost>=2400;
    if(r.leading&&r.confidence<.90&&op<=1750)return improvement>=2200;
    if(r.trailing&&!completion&&(!primary||r.confidence<.92))return r.confidence>=.68&&improvement>=3400&&(delta>=0||op-cp>=185);
    if(shortWord&&delta<0&&!bounceDelete(original,r.text))return r.confidence>=.94&&improvement>=2600&&op-cp>=220;
    if(shortWord&&!(primary&&r.confidence>=(original.size()<=4?.90:.84)&&r.maxKeep<=.12))return r.confidence>=.40&&improvement>=2800&&(delta>=0||op-cp>=185);
    if(delta<0){const int perChar=primary&&r.confidence>=.88?60:!r.branch&&r.confidence>=.80?130:r.confidence>=.60?185:240;const int raw=primary?200:r.confidence>=.60?1100:2500;return improvement>=raw&&op-cp>=perChar;}
    if(r.branch&&!r.twoAxis&&r.confidence<.78&&op<=1550)return improvement>=2600;
    if(r.branch&&!r.twoAxis&&r.confidence<.60)return improvement>=2500;
    if(r.branch&&!r.twoAxis&&r.confidence<.80)return improvement>=1100;
    if(improvement>=200)return true;
    if(delta>0&&r.confidence>=.45&&r.maxKeep<=.22&&improvement>=-120*delta&&op-cp>=90)return true;
    return !r.branch&&!r.twoAxis&&r.confidence>=.90&&improvement>=-1200;
}
inline bool full(const ConversionCandidate& c,const std::wstring& reading){
    if(c.surface.empty()||c.bunsetsu.empty()||c.reading!=reading)return false;
    size_t covered=0;for(const auto& b:c.bunsetsu){if(b.start<0||b.length<=0||static_cast<size_t>(b.start)!=covered||static_cast<size_t>(b.length)>reading.size()-covered)return false;covered+=static_cast<size_t>(b.length);}return covered==reading.size();
}
inline std::vector<ConversionCandidate> verifyPaths(const std::wstring& original,const std::vector<Reading>& readings,const std::function<ConversionResult(const std::wstring&)>& convert,const ConversionResult* originalResult=nullptr){
    if(readings.empty()||original.empty()||!convert)return {};
    const auto computed=originalResult?ConversionResult{}:convert(original);const auto& base=originalResult?*originalResult:computed;const auto best=std::find_if(base.candidates.begin(),base.candidates.end(),[&](const auto& c){return full(c,original);});
    // Do not invent an original score when native conversion has failed.
    if(best==base.candidates.end())return {};
    struct Ranked{ConversionCandidate path;std::int64_t score;};std::vector<Ranked> ranked;
    struct Evaluated{const Reading* reading;ConversionResult result;};std::vector<Evaluated> evaluated;
    int softBaseline=best->totalCost;
    for(const auto& r:readings){if(r.text.empty()||r.text==original||r.text.size()>64)continue;auto converted=convert(r.text);auto top=std::find_if(converted.candidates.begin(),converted.candidates.end(),[&](const auto& c){return full(c,r.text);});if(top==converted.candidates.end())continue;if(!r.soft)softBaseline=std::min(softBaseline,top->totalCost);evaluated.push_back({&r,std::move(converted)});}
    for(const auto& e:evaluated){const auto& r=*e.reading;const auto& converted=e.result;auto top=std::find_if(converted.candidates.begin(),converted.candidates.end(),[&](const auto& c){return full(c,r.text);});if(!accept(original,r,best->totalCost,top->totalCost,softBaseline))continue;
        size_t n=0;for(auto it=top;it!=converted.candidates.end()&&n<2;++it){if(!full(*it,r.text))continue;const bool secondary=n++>0;if(it->surface==original||it->surface==best->surface)continue;if(secondary&&(it->totalCost>=best->totalCost||static_cast<std::int64_t>(it->totalCost)-top->totalCost>1500))continue;auto path=*it;path.reading=original;path.resolvedReading=r.text;path.exactSegments.clear();path.neuralVerified=true;path.neuralEdits=r.edits;path.neuralConfidence=static_cast<float>(r.confidence);const int64_t improvement=static_cast<int64_t>(best->totalCost)-it->totalCost;const bool sameLen=r.text.size()==original.size();const bool confidentTrailing=(sameLen&&!r.swap&&!r.branch&&r.confidence>=.95&&improvement>=1800)||(r.swap&&!r.branch&&r.confidence>=.98&&improvement>=2800)||(sameLen&&r.deletion&&!r.branch&&r.confidence>=.90&&improvement>=2200);path.neuralSecondary=r.soft||(r.branch&&!r.twoAxis&&r.confidence<.78&&improvement<(sameLen?1600:2400))||(r.trailing&&!confidentTrailing);path.correctionMask|=2;path.sourceMask&=~12; // corrected text is not a personal exact-reading hit
            if(r.text.size()!=original.size()){BunsetsuConversion b;b.length=static_cast<int>(original.size());b.reading=original;b.surface=path.surface;b.alternatives={path.surface,original};path.bunsetsu={std::move(b)};}
            else for(auto& b:path.bunsetsu)b.reading=original.substr(b.start,b.length);
            ranked.push_back({std::move(path),static_cast<std::int64_t>(it->totalCost)-static_cast<int>(r.confidence*1500)+(r.soft?300:r.branch?150:0)});}
    }
    std::stable_sort(ranked.begin(),ranked.end(),[](const auto& a,const auto& b){return a.score<b.score;});std::vector<ConversionCandidate> out;for(auto& v:ranked){if(std::none_of(out.begin(),out.end(),[&](const auto& c){return c.surface==v.path.surface;}))out.push_back(std::move(v.path));if(out.size()>=5)break;}return out;
}
inline std::vector<std::wstring> verify(const std::wstring& original,const std::vector<Reading>& readings,const std::function<ConversionResult(const std::wstring&)>& convert,const ConversionResult* originalResult=nullptr){
    std::vector<std::wstring> out;for(auto& p:verifyPaths(original,readings,convert,originalResult))out.push_back(std::move(p.surface));return out;
}
}
