#pragma once
// Non-spatial, bounded desktop adaptation of TailLatticePredictor.kt (MIT).
#include "AndroidLayer2.h"
#include "LexiconRegistry.h"
#include <functional>
#include "BoundedTextFile.h"
#include <tuple>
namespace android_tail {
struct Spec { std::string id; std::vector<std::wstring> parts; };
struct Trigger { std::wstring suffix; std::string id; int omission,slip; };
#include "AndroidTailData.inc"
struct Node { int start,left,right,cost,mask; std::wstring surface,reading; };
inline bool less(const Node& a,const Node& b) {return std::tie(a.cost,a.start,a.surface,a.left,a.right,a.reading,a.mask)<std::tie(b.cost,b.start,b.surface,b.left,b.right,b.reading,b.mask);}
inline void trim(std::vector<Node>& nodes,size_t limit){if(!limit){nodes.clear();return;}std::sort(nodes.begin(),nodes.end(),less);std::vector<Node> unique;for(auto& n:nodes){if(std::any_of(unique.begin(),unique.end(),[&](const auto& a){return a.start==n.start&&a.surface==n.surface&&a.left==n.left&&a.right==n.right;}))continue;unique.push_back(std::move(n));if(unique.size()>=limit)break;}nodes=std::move(unique);}
inline int typoCost(int omission,int slip){return (omission?1045:0)+slip*1650/100;}
inline bool valid(const LexiconEntry& e,int dim){return e.dictionaryKind==DictionaryKind::System&&e.leftId>=0&&e.rightId>=0&&e.leftId<dim&&e.rightId<dim&&e.wordCost>=-32768&&e.wordCost<=32767&&!e.surface.empty()&&e.surface.size()<=128;}
inline std::vector<Node> compile(const Spec& s,const LexiconRegistry& reg,int dim,const std::function<int(int,int)>& connection){
    std::map<std::pair<int,int>,int> dp;std::wstring reading;
    for(const auto& part:s.parts){std::vector<LexiconEntry> tokens;reg.LookupExact(part,&tokens);tokens.erase(std::remove_if(tokens.begin(),tokens.end(),[&](const auto& e){return !valid(e,dim)||e.surface!=part||e.reading!=part;}),tokens.end());if(tokens.empty())return {};std::map<std::pair<int,int>,int> next;
        auto add=[&](std::pair<int,int> key,int cost){auto it=next.find(key);if(it==next.end()||cost<it->second)next[key]=cost;};
        if(s.parts.size()>1&&tokens.size()>8)tokens.resize(8);
        for(const auto& e:tokens){if(reading.empty())add({e.leftId,e.rightId},e.wordCost);else for(const auto& d:dp)add({d.first.first,e.rightId},d.second+connection(d.first.second,e.leftId)+e.wordCost);}
        reading+=part;dp=std::move(next);
    }
    std::vector<Node> nodes;for(auto& d:dp)nodes.push_back({0,d.first.first,d.first.second,d.second,4,reading,reading});
    auto rank=[&](const Node& n){return n.cost+(s.parts.size()>1?connection(n.right,0):0);};std::sort(nodes.begin(),nodes.end(),[&](const Node& a,const Node& b){return rank(a)==rank(b)?less(a,b):rank(a)<rank(b);});std::vector<Node> out;for(auto& n:nodes){if(std::none_of(out.begin(),out.end(),[&](const Node& a){return a.left==n.left;}))out.push_back(n);if(out.size()==2)break;}return out;
}
inline std::vector<Node> collect(const std::wstring& reading,int mask,const LexiconRegistry& reg,int dim,const std::function<int(int,int)>& conn,const std::function<bool()>& cancel){
    if(reading.size()<3||reading.size()>128||!std::all_of(reading.begin(),reading.end(),[](wchar_t c){return (c>=0x3041&&c<=0x3096)||c==0x30fc;}))return {};
    std::vector<Node> chains,exact,typos;std::map<std::string,std::vector<Node>> compiled;
    for(size_t len=1;len<=6&&len<reading.size();++len){if(cancel&&cancel())return {};if(!(mask&(1<<(len-1))))continue;int start=static_cast<int>(reading.size()-len);auto tail=reading.substr(start);
        if(len<=4)for(auto& t:triggers){if(t.suffix!=tail)continue;auto it=compiled.find(t.id);if(it==compiled.end()){auto s=std::find_if(specs.begin(),specs.end(),[&](auto& p){return p.id==t.id;});if(s==specs.end())continue;it=compiled.emplace(t.id,compile(*s,reg,dim,conn)).first;}for(auto n:it->second){if(n.reading.size()<=len)continue;n.start=start;n.cost+=static_cast<int>(n.reading.size()-len)*250+typoCost(t.omission,t.slip);n.mask|=(t.omission?1:0)|(t.slip?2:0);chains.push_back(std::move(n));}}
        if(len<2)continue;
        auto predict=[&](const std::wstring& prefix,int om,int slip,std::vector<Node>& out){std::vector<LexiconEntry> entries;reg.LookupPrediction(prefix,&entries);for(const auto& e:entries){if(!valid(e,dim)||e.reading.size()<=len||e.reading.size()>len+5||e.reading.compare(0,prefix.size(),prefix)!=0)continue;out.push_back({start,e.leftId,e.rightId,e.wordCost+700+static_cast<int>(e.reading.size()-len)*650+typoCost(om,slip),4|(om?1:0)|(slip?2:0),e.surface,e.reading});}};
        predict(tail,0,0,exact);
        // Bounded single-position alternatives; no Android touch geometry available.
        int visits=0;for(size_t i=0;i<len&&visits<12;++i){for(auto a:android_layer2::alternatives(static_cast<uint16_t>(tail[i]))){if(a.ch==tail[i]||a.omission>1||a.slip>100)continue;if(cancel&&cancel())return {};auto alt=tail;alt[i]=static_cast<wchar_t>(a.ch);predict(alt,a.omission,a.slip,typos);if(++visits==12)break;}}
    }
    trim(chains,14);trim(exact,6);trim(typos,4);exact.insert(exact.end(),typos.begin(),typos.end());trim(exact,std::min<size_t>(8,18-chains.size()));for(auto& n:exact){if(chains.size()>=18)break;if(std::none_of(chains.begin(),chains.end(),[&](const auto& a){return a.start==n.start&&a.surface==n.surface&&a.left==n.left&&a.right==n.right;}))chains.push_back(std::move(n));}return chains;
}
// Derived from Android TailPredictionPromotionPolicy.kt. Desktop preserves the original
// costs and existing ordered candidates. Conservative is the backward-compatible default.
enum class Aggressiveness { Conservative, Standard, Aggressive };
inline Aggressiveness loadAggressiveness(const std::filesystem::path& path){
    BoundedTextFile input(path,256);std::string line;if(!input.Next(line,32))return Aggressiveness::Conservative;
    if(!line.empty()&&line.back()=='\r')line.pop_back();
    if(line=="standard")return Aggressiveness::Standard;
    if(line=="aggressive")return Aggressiveness::Aggressive;
    return Aggressiveness::Conservative;
}
inline bool canPromote(Aggressiveness mode,const ConversionCandidate& base,const ConversionCandidate& tail,bool protectedBase){
    if(protectedBase||base.systemNgramMatched||(base.sourceMask&12)||mode==Aggressiveness::Conservative)return false;
    const int64_t margin=static_cast<int64_t>(base.totalCost)-tail.totalCost;
    if(mode==Aggressiveness::Standard)return (base.tailIncomplete&&margin>=100)||margin>=800;
    return (base.tailIncomplete&&margin>=-500)||margin>=0;
}
inline void merge(const std::wstring& reading,ConversionResult& target,const ConversionResult& tails,const ConversionResult& baseline,Aggressiveness mode=Aggressiveness::Conservative,bool exactProtected=false){
    std::vector<ConversionCandidate> added;for(auto c:tails.candidates){if(!(c.correctionMask&4)||(!baseline.candidates.empty()&&!baseline.candidates.front().tailIncomplete&&(c.correctionMask&3))||c.reading!=reading||c.resolvedReading.size()<=reading.size()||c.surface.empty()||c.bunsetsu.empty()||(!baseline.candidates.empty()&&static_cast<int64_t>(c.totalCost)>static_cast<int64_t>(baseline.candidates.front().totalCost)+3500)||(baseline.candidates.empty()&&(c.correctionMask!=4||c.resolvedReading.compare(0,reading.size(),reading)!=0)))continue;if(std::any_of(target.candidates.begin(),target.candidates.end(),[&](const auto& a){return a.surface==c.surface;})||std::any_of(added.begin(),added.end(),[&](const auto& a){return a.surface==c.surface;}))continue;added.push_back(std::move(c));if(added.size()==2)break;}
    if(added.empty())return;
    const bool protectedBase=exactProtected||(!target.candidates.empty()&&(target.candidates.front().sourceMask&12))||std::any_of(baseline.candidates.begin(),baseline.candidates.end(),[](const auto& c){return (c.sourceMask&12)!=0;});
    const bool sameBase=!baseline.candidates.empty()&&!target.candidates.empty()&&target.candidates.front().surface==baseline.candidates.front().surface&&target.candidates.front().totalCost==baseline.candidates.front().totalCost&&target.candidates.front().correctionMask==0;
    const bool promote=sameBase&&canPromote(mode,baseline.candidates.front(),added.front(),protectedBase);
    if(promote){target.candidates.insert(target.candidates.begin(),std::move(added.front()));if(added.size()>1)target.candidates.insert(target.candidates.begin()+2,std::move(added[1]));}
    else target.candidates.insert(target.candidates.begin()+(target.candidates.empty()?0:1),added.begin(),added.end());
    if(promote||target.bestBoundaries.empty()){target.bestBoundaries.clear();const auto& b=target.candidates.front().bunsetsu;for(size_t i=0;i+1<b.size();++i)target.bestBoundaries.push_back(b[i].start+b[i].length);}
}
}
