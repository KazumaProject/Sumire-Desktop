#pragma once
#include <array>
#include <algorithm>
#include <ctime>
#include <string>
#include <vector>
#include "BoundedTextFile.h"
// Port of Android DateCandidateProvider / DateCandidateConfig. Gregorian local date.
namespace android_date {
inline constexpr std::array<const char*,7> ids={"yyyy_mm_dd","m_d","m_month_d_day_weekday","reiwa_date","reiwa_short_date","weekday_short","weekday_long"};
inline std::vector<std::wstring> format(const std::tm& date,const std::vector<std::string>& order={},const std::vector<std::string>& disabled={}) {
    int y=date.tm_year+1900,m=date.tm_mon+1,d=date.tm_mday,w=date.tm_wday;
    if(y<1||m<1||m>12||d<1||d>31||w<0||w>6)return {};
    const std::wstring ws(1,L"日月火水木金土"[w]);
    const auto ys=std::to_wstring(y),ms=std::to_wstring(m),ds=std::to_wstring(d),r=std::to_wstring(y-2018);
    const auto m2=(m<10?L"0":L"")+ms,d2=(d<10?L"0":L"")+ds;
    const std::array<std::wstring,7> values={ys+L"/"+m2+L"/"+d2,ms+L"/"+ds,ms+L"月"+ds+L"日("+ws+L")",L"令和"+r+L"年"+ms+L"月"+ds+L"日",L"R"+r+L"/"+m2+L"/"+d2,ws+L"曜",ws+L"曜日"};
    std::vector<std::wstring> out;std::array<bool,7> seen{};
    auto append=[&](const std::string& id){auto it=std::find(ids.begin(),ids.end(),id);if(it==ids.end())return;auto i=static_cast<size_t>(it-ids.begin());if(seen[i])return;seen[i]=true;if(std::find(disabled.begin(),disabled.end(),id)==disabled.end()&&(!(i==3||i==4)||y>2019||(y==2019&&m>=5)))out.push_back(values[i]);};
    for(const auto& id:order)append(id);for(const auto* id:ids)append(id);return out;
}
struct Config {std::vector<std::string> order,disabled;};
inline Config loadConfig(const std::filesystem::path& file){Config c;BoundedTextFile input(file,4096);std::string line;while(input.Next(line,128)){if(!line.empty()&&line.back()=='\r')line.pop_back();auto tab=line.find('\t');auto id=line.substr(0,tab);if(std::find(ids.begin(),ids.end(),id)==ids.end()||std::find(c.order.begin(),c.order.end(),id)!=c.order.end())continue;c.order.push_back(id);if(tab!=std::string::npos&&line.substr(tab+1)=="off")c.disabled.push_back(id);}return c;}
// Android createTemporalDictionaryCandidates/createCandidatesForEra.
inline std::vector<std::wstring> era(int year){
    struct Era{const wchar_t* name;int start,end;};constexpr Era eras[]={{L"令和",2019,9999},{L"平成",1989,2019},{L"昭和",1926,1989},{L"大正",1912,1926},{L"明治",1868,1912}};
    std::vector<std::wstring> out;for(auto& e:eras)if(year>=e.start&&year<=e.end)out.push_back(std::wstring(e.name)+(year==e.start?L"元年":std::to_wstring(year-e.start+1)+L"年"));return out;
}
inline std::vector<std::wstring> relativeYear(int year){if(year<1||year>9999)return {};std::vector<std::wstring> out={std::to_wstring(year)+L"年",std::wstring(1,L"子丑寅卯辰巳午未申酉戌亥"[((year-4)%12+12)%12])+L"年"};if(year>=2019){out.push_back(L"令和"+std::to_wstring(year-2018)+L"年");out.push_back(L"R"+std::to_wstring(year-2018));}return out;}
inline std::vector<std::wstring> timeForms(int h,int m){if(h<0||h>23||m<0||m>59)return {};auto pad=[](int n){return (n<10?L"0":L"")+std::to_wstring(n);};int h12=h%12?h%12:12;auto text=[&](int n){return std::to_wstring(n)+L"時"+std::to_wstring(m)+L"分";};std::vector<std::wstring> out={text(h),pad(h)+L":"+pad(m),(h<12?L"午前":L"午後")+text(h12),text(h12),pad(h12)+L":"+pad(m)};std::vector<std::wstring> unique;for(auto& v:out)if(std::find(unique.begin(),unique.end(),v)==unique.end())unique.push_back(v);return unique;}
inline std::vector<std::wstring> other(const std::wstring& input,const std::tm& t){if(input==L"いま")return timeForms(t.tm_hour,t.tm_min);int y=t.tm_year+1900;if(input==L"ことし")return relativeYear(y);if(input==L"きょねん")return relativeYear(y-1);if(input==L"らいねん")return relativeYear(y+1);if(input.size()>=3&&input.size()<=6&&input.substr(input.size()-2)==L"ねん"){int n=0;for(size_t i=0;i<input.size()-2;++i){auto c=input[i];if(c>=0xff10&&c<=0xff19)c-=0xfee0;if(c<L'0'||c>L'9')return {};n=n*10+c-L'0';}return era(n);}return {};}
inline std::vector<std::wstring> provide(const std::wstring& input,std::time_t now=std::time(nullptr),const std::vector<std::string>& order={},const std::vector<std::string>& disabled={}) {
    int offset=input==L"きょう"?0:input==L"きのう"?-1:input==L"あした"?1:99;
    std::tm t{};
#ifdef _WIN32
    if(localtime_s(&t,&now)!=0)return {};
#else
    if(!localtime_r(&now,&t))return {};
#endif
    if(offset==99)return other(input,t);
    t.tm_mday+=offset;t.tm_hour=12;t.tm_min=t.tm_sec=0;t.tm_isdst=-1;
    if(std::mktime(&t)==std::time_t(-1))return {};return format(t,order,disabled);
}
}
