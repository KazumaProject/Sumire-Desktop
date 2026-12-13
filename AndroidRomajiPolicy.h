#pragma once
#include <string>
#include <algorithm>
#include <string_view>
#include <vector>
namespace android_romaji {
struct Flags { bool enabled=false, autoN=true, autoSokuon=true; };
inline wchar_t normalize(wchar_t c) { return c>=0xff01 && c<=0xff5e ? static_cast<wchar_t>(c-0xfee0) : c; }
inline wchar_t automatic(wchar_t c,wchar_t next,const Flags& f) {
    c=normalize(c); next=normalize(next);
    if(f.autoSokuon && c==next && std::wstring_view(L"kstcpbdfghljmqrvwxyz").find(c)!=std::wstring_view::npos) return L'っ';
    if(f.autoN && c==L'n' && next>=L'a' && next<=L'z' && std::wstring_view(L"aiueoyn").find(next)==std::wstring_view::npos) return L'ん';
    return 0;
}
inline bool parseHeader(const std::wstring& line,Flags& out) {
    const std::wstring prefix=L"# SUMIRE_ANDROID_ROMAJI_V1\t";
    if(line.compare(0,prefix.size(),prefix)!=0)return false;
    auto tail=line.substr(prefix.size());
    if(tail.size()!=3 || tail[1]!=L'\t' || (tail[0]!=L'0'&&tail[0]!=L'1') || (tail[2]!=L'0'&&tail[2]!=L'1'))return false;
    out={true,tail[0]==L'1',tail[2]==L'1'};return true;
}
// Android's software converter performs automatic rules before explicit mappings.
// Desktop maps are normalized to half-width keys so the physical keyboard can use them.
template<class Map,class Span> std::vector<Span> spans(const std::wstring& raw,const Map& map,size_t maxKey,const Flags& flags) {
    std::vector<Span> out;out.reserve(raw.size());
    for(size_t i=0;i<raw.size();) {
        if(i+1<raw.size())if(auto c=automatic(raw[i],raw[i+1],flags)){out.push_back({i,i+1,std::wstring(1,c)});++i;continue;}
        bool found=false;
        for(size_t len=std::min(maxKey,raw.size()-i);len;--len){
            auto it=map.find(raw.substr(i,len));if(it==map.end())continue;
            size_t n=std::min(static_cast<size_t>(std::max(1,it->second.consume)),raw.size()-i);
            out.push_back({i,i+n,it->second.kana});i+=n;found=true;break;
        }
        if(!found){out.push_back({i,i+1,std::wstring(1,raw[i])});++i;}
    }return out;
}
}
