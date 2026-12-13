#include "AndroidNgWords.h"
#include "BoundedTextFile.h"
#include <algorithm>
#include <fstream>
#include <locale>
#include <codecvt>
namespace {
std::wstring decode(const std::string& s){
#ifdef _WIN32
return std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>>().from_bytes(s);
#else
return std::wstring_convert<std::codecvt_utf8<wchar_t>>().from_bytes(s);
#endif
}
}
std::vector<AndroidNgRule> LoadAndroidNgRules(const std::filesystem::path& p){BoundedTextFile f(p,4*1024*1024);std::string line;std::vector<AndroidNgRule> out;while(out.size()<4096&&f.Next(line,4096)){if(line.find('\0')!=std::string::npos)continue;if(!line.empty()&&line.back()=='\r')line.pop_back();if(line.compare(0,3,"\xef\xbb\xbf")==0)line.erase(0,3);auto a=line.find('\t');if(a==std::string::npos)continue;auto mode=line.substr(0,a);try{if(mode=="PARTIAL"&&a+1<line.size())out.push_back({false,{},decode(line.substr(a+1))});else if(mode=="EXACT"){auto b=line.find('\t',a+1);if(b!=std::string::npos&&b+1<line.size())out.push_back({true,decode(line.substr(a+1,b-a-1)),decode(line.substr(b+1))});}}catch(...){}}return out;}
bool IsAndroidNgWord(const std::vector<AndroidNgRule>& rules,const std::wstring& reading,const std::wstring& surface){return std::any_of(rules.begin(),rules.end(),[&](const auto& r){return !r.surface.empty()&&(r.exact?(r.reading==reading&&r.surface==surface):surface.find(r.surface)!=std::wstring::npos);});}

void FilterAndroidCandidates(const std::vector<AndroidNgRule>& rules,const std::wstring& reading,ConversionResult& r,bool preserveReading){
    
    auto blocked=[&](const auto& read,const auto& text){return text!=read&&IsAndroidNgWord(rules,read,text);};
    auto& c=r.candidates;c.erase(std::remove_if(c.begin(),c.end(),[&](const auto& item){return blocked(reading,item.surface)||std::any_of(item.bunsetsu.begin(),item.bunsetsu.end(),[&](const auto& b){return blocked(b.reading,b.surface);});}),c.end());
    for(auto& item:c)for(auto& b:item.bunsetsu)b.alternatives.erase(std::remove_if(b.alternatives.begin(),b.alternatives.end(),[&](const auto& a){return blocked(b.reading,a);}),b.alternatives.end());
    if(c.empty()&&preserveReading&&!reading.empty()){ ConversionCandidate raw;raw.reading=raw.surface=reading;BunsetsuConversion b;b.length=static_cast<int>(reading.size());b.reading=b.surface=reading;b.alternatives={reading};raw.bunsetsu.push_back(std::move(b));c.push_back(std::move(raw)); }
    r.bestBoundaries.clear();if(!c.empty())for(size_t i=0;i+1<c.front().bunsetsu.size();i++)r.bestBoundaries.push_back(c.front().bunsetsu[i].start+c.front().bunsetsu[i].length);
}
