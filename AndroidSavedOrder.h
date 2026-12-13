#pragma once
// Desktop UTF-8 rule storage; ordering semantics adapted from CandidateOrderOverrideSorter.kt.
#include "ConversionTypes.h"
#include "BoundedTextFile.h"
#include <algorithm>
#include <map>
#include <limits>
#include <codecvt>
#include <locale>
namespace android_saved_order {
struct Rule {std::wstring input,surface;int rank=0;bool lexical=false;};
inline std::wstring decode(const std::string& s){
#ifdef _WIN32
 return std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>>().from_bytes(s);
#else
 return std::wstring_convert<std::codecvt_utf8<wchar_t>>().from_bytes(s);
#endif
}
inline std::vector<Rule> load(const std::filesystem::path& file){BoundedTextFile f(file,1024*1024);std::vector<Rule> out;std::string line;while(out.size()<4096&&f.Next(line,4096)){if(line.empty()||line.find('\0')!=line.npos)continue;if(line.back()=='\r')line.pop_back();if(line.compare(0,3,"\xef\xbb\xbf")==0)line.erase(0,3);size_t a=line.find('\t'),b=a==line.npos?line.npos:line.find('\t',a+1),c=b==line.npos?line.npos:line.find('\t',b+1);if(c==line.npos||line.find('\t',c+1)!=line.npos)continue;auto scope=line.substr(0,a);if(scope!="EXACT_INPUT"&&scope!="LEXICAL_UNIT")continue;try{auto rankText=line.substr(c+1);size_t used=0;int rank=std::stoi(rankText,&used);auto input=decode(line.substr(a+1,b-a-1)),surface=decode(line.substr(b+1,c-b-1));if(used!=rankText.size()||rank<0||rank>1000000||input.empty()||input.size()>512||surface.empty()||surface.size()>1024)continue;out.push_back({std::move(input),std::move(surface),rank,scope=="LEXICAL_UNIT"});}catch(const std::exception&){}}return out;}
inline std::vector<int> signature(const ConversionCandidate& c,size_t len){std::vector<int> sig;int at=0;for(const auto& s:c.exactSegments){if(s.start!=at||s.end<=at||static_cast<size_t>(s.end)>len)return {};at=s.end;sig.push_back(at);}if(static_cast<size_t>(at)!=len)return {};return sig;}
inline std::wstring leading(const ConversionCandidate& c,size_t len){int at=0;std::wstring out;for(const auto& s:c.exactSegments){if(s.start!=at||s.end<=at||static_cast<size_t>(s.end)>len)return {};out+=s.surface;at=s.end;if(static_cast<size_t>(at)==len)return out;}return {};}
inline void apply(const std::wstring& raw,std::vector<ConversionCandidate>& candidates,const std::vector<Rule>& rules){if(candidates.size()<2||rules.empty()||raw.empty())return;std::map<std::wstring,int> exact;std::map<std::wstring,std::map<std::wstring,int>> lexical;for(const auto& r:rules){if(!r.lexical){if(r.input==raw)exact[r.surface]=r.rank;}else if(!r.input.empty()&&r.input.size()<=raw.size()&&raw.compare(0,r.input.size(),r.input)==0)lexical[r.input][r.surface]=r.rank;}
 auto rank=[](const auto& m,const std::wstring& s){auto i=m.find(s);return i==m.end()?std::numeric_limits<int>::max():i->second;};
 if(!exact.empty()){std::stable_sort(candidates.begin(),candidates.end(),[&](const auto& a,const auto& b){return rank(exact,a.surface)<rank(exact,b.surface);});return;}
 auto sig=signature(candidates.front(),raw.size());if(sig.empty())return;std::vector<decltype(lexical)::const_iterator> prefixes;for(auto i=lexical.cbegin();i!=lexical.cend();++i)prefixes.push_back(i);std::sort(prefixes.begin(),prefixes.end(),[](auto a,auto b){return a->first.size()>b->first.size();});for(auto p:prefixes){size_t len=p->first.size();if(!p->second.count(leading(candidates.front(),len)))continue;std::vector<size_t> slots;std::vector<ConversionCandidate> copy;for(size_t i=0;i<candidates.size();++i)if(signature(candidates[i],raw.size())==sig){slots.push_back(i);copy.push_back(candidates[i]);}if(slots.size()<2)continue;std::stable_sort(copy.begin(),copy.end(),[&](const auto& a,const auto& b){return rank(p->second,leading(a,len))<rank(p->second,leading(b,len));});for(size_t i=0;i<slots.size();++i)candidates[slots[i]]=std::move(copy[i]);return;}}
}
