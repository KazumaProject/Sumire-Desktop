#pragma once
#include "ConversionTypes.h"
#include <algorithm>
#include <limits>
#include <optional>
#include <string_view>
namespace android_number {
using View=std::wstring_view; using Int=std::int64_t;
struct Entry {View text; int type; Int value; int order;};
inline constexpr Entry readings[]={
{L"ぜろ",0,0LL,1},
{L"れい",0,0LL,1},
{L"いち",0,1LL,1},
{L"いっ",0,1LL,1},
{L"に",0,2LL,1},
{L"さん",0,3LL,1},
{L"し",0,4LL,1},
{L"よん",0,4LL,1},
{L"よ",0,4LL,1},
{L"ご",0,5LL,1},
{L"ろく",0,6LL,1},
{L"ろっ",0,6LL,1},
{L"なな",0,7LL,1},
{L"しち",0,7LL,1},
{L"はち",0,8LL,1},
{L"はっ",0,8LL,1},
{L"きゅう",0,9LL,1},
{L"きゅー",0,9LL,1},
{L"く",0,9LL,1},
{L"じゅう",1,10LL,2},
{L"じゅー",1,10LL,2},
{L"じゅっ",1,10LL,2},
{L"じっ",1,10LL,2},
{L"ひゃく",1,100LL,3},
{L"ひゃっ",1,100LL,3},
{L"びゃく",1,100LL,3},
{L"びゃっ",1,100LL,3},
{L"ぴゃく",1,100LL,3},
{L"ぴゃっ",1,100LL,3},
{L"せん",1,1000LL,4},
{L"ぜん",1,1000LL,4},
{L"まん",2,10000LL,5},
{L"おく",2,100000000LL,9},
{L"おっ",2,100000000LL,9},
{L"ちょう",2,1000000000000LL,13}
};
inline std::optional<Int> parse(View input){
 if(input.empty()||input.size()>512)return {};
 Int total=0,section=-1;int small=-1,big=99;bool has=false;View restricted;
 for(size_t i=0;i<input.size();){
  const Entry* e=nullptr;for(auto& item:readings)if((!e||item.text.size()>e->text.size())&&input.substr(i,item.text.size())==item.text)e=&item;
  if(!e||restricted==L"よ"||restricted==L"く"||(restricted==L"し"&&e->text!=L"じゅう"))return {};
  restricted=e->type==0&&(e->text==L"し"||e->text==L"よ"||e->text==L"く")?e->text:View{};
  if(e->type==0){if((has&&e->value==0)||section==0||(section>=0&&section%10!=0))return {};section=section<0?e->value:section+e->value;}
  else if(e->type==1){if((small>1&&e->order>=small)||section==0)return {};section=section<0?e->value:section/10*10+(std::max)(Int(1),section%10)*e->value;small=e->order;}
  else {if(e->order>=big||section<=0||section>((std::numeric_limits<Int>::max)()-total)/e->value)return {};total+=section*e->value;section=-1;small=-1;big=e->order;}
  has=true;i+=e->text.size();
 }
 if(!has||section>((std::numeric_limits<Int>::max)()-total))return {};return total+(std::max)(Int(0),section);
}
inline std::wstring kanji(Int n){if(n==0)return L"〇";if(n<0)return {};constexpr View d=L"〇一二三四五六七八九",u[]={L"",L"十",L"百",L"千"},b[]={L"",L"万",L"億",L"兆",L"京"};std::wstring result;for(int group=0;n;n/=10000,++group){int v=static_cast<int>(n%10000);if(!v)continue;std::wstring part;for(int i=0;v;v/=10,++i){int digit=v%10;if(digit){std::wstring s;if(digit!=1||i==0)s+=d[digit];s+=u[i];part=s+part;}}part+=b[group];result=part+result;}return result;}
inline std::wstring mixed(Int n){std::wstring out;constexpr Int div[]={1000000000000LL,100000000,10000};constexpr wchar_t units[]=L"兆億万";for(int i=0;i<3;++i)if(n>=div[i]){out+=std::to_wstring(n/div[i]);out+=units[i];n%=div[i];}if(n||out.empty())out+=std::to_wstring(n);return out;}
struct Form{std::wstring surface;int score;};
inline std::vector<Form> forms(Int n,bool symbols=true){
 if(n<0)return {};std::vector<Form> out;auto add=[&](std::wstring s,int score){if(!s.empty()&&std::none_of(out.begin(),out.end(),[&](const auto& f){return f.surface==s;}))out.push_back({std::move(s),score});};
 auto half=std::to_wstring(n),full=half,comma=half;for(auto& c:full)c+=0xfee0;for(size_t i=half.size();i>3;){i-=3;comma.insert(i,1,L',');}
 add(kanji(n),8000);add(mixed(n),8000);add(full,8002);add(half,8002);add(comma,8001);
 if(n>=100000000){std::wstring e=L"10";for(auto c:std::to_wstring(half.size()-1))e+=L"⁰¹²³⁴⁵⁶⁷⁸⁹"[c-L'0'];add(e,8003);}
 if(symbols&&n<=50){auto glyph=[&](int c,int score){add(std::wstring(1,static_cast<wchar_t>(c)),score);};int v=static_cast<int>(n);if(!v){glyph(0x24ea,8500);glyph(0x24ff,8490);}else{glyph(v<=20?0x245f+v:v<=35?0x3251+v-21:0x32b1+v-36,8500);if(v<=10)glyph(0x2775+v,8490);if(v<=12||v==50){int offset=v==50?12:v-1;glyph(0x2160+offset,8480);glyph(0x2170+offset,8480);}if(v<=20){glyph(0x2487+v,8470);glyph(0x2473+v,8460);}}}
 return out;
}
inline std::vector<Form> counterForms(View reading){
 struct Counter{View suffix,unit;};constexpr Counter counters[]={{L"にん",L"人"},{L"えん",L"円"},{L"ぷん",L"分"},{L"ふん",L"分"},{L"じ",L"時"}};
 auto ends=[](View s,View tail){return s.size()>=tail.size()&&s.substr(s.size()-tail.size())==tail;};
 for(auto& c:counters){if(reading.size()<=c.suffix.size()||!ends(reading,c.suffix))continue;std::wstring n(reading.substr(0,reading.size()-c.suffix.size()));
  auto afterPlace=[&](View alias){if(n==alias)return true;if(!ends(n,alias))return false;View pre(n.data(),n.size()-alias.size());for(View place:{L"じゅう",L"ひゃく",L"せん",L"まん",L"おく",L"ちょう"})if(ends(pre,place))return true;return false;};
  if(afterPlace(L"し"))continue;if(c.suffix==L"じ"){if(afterPlace(L"よ")){n.pop_back();n+=L"よん";}else if(afterPlace(L"く")){n.pop_back();n+=L"きゅう";}}
  auto v=parse(n);if(!v)continue;auto half=std::to_wstring(*v),full=half;for(auto& ch:full)ch+=0xfee0;half+=c.unit;full+=c.unit;return {{half,8000},{full,8001}};
 }return {};
}
inline std::vector<Form> digitForms(View input){
 if(input.empty()||input.size()>512)return {};std::wstring half,full;Int n=0;bool overflow=false;for(auto c:input){if(c>=0xff10&&c<=0xff19)c-=0xfee0;if(c<L'0'||c>L'9')return {};half+=c;full+=static_cast<wchar_t>(c+0xfee0);if(!overflow){if(n>((std::numeric_limits<Int>::max)()-(c-L'0'))/10)overflow=true;else n=n*10+c-L'0';}}
 std::vector<Form> out;auto add=[&](std::wstring s,int score){if(std::none_of(out.begin(),out.end(),[&](const auto& f){return f.surface==s;}))out.push_back({std::move(s),score});};add(full,8000);add(half,8000);
 if(half.size()==4&&n<=2959&&n%100<=59){auto h=half.substr(0,2),m=half.substr(2);add(h+L":"+m,8000);add(h+L"時"+m+L"分",8000);}
 if((half.size()==3||half.size()==4)&&n/100>=1&&n/100<=12&&n%100>=1&&n%100<=31)add(std::to_wstring(n/100)+L"月"+std::to_wstring(n%100)+L"日",8000);
 if(!overflow){add(kanji(n),2000);auto comma=std::to_wstring(n);for(size_t i=comma.size();i>3;){i-=3;comma.insert(i,1,L',');}add(comma,8001);add(mixed(n),7900);}return out;
}
inline std::vector<Form> readingForms(View reading){if(auto n=parse(reading))return forms(*n);auto digits=digitForms(reading);if(!digits.empty())return digits;return counterForms(reading);}
inline void append(ConversionResult& result,const std::wstring& reading){for(auto& f:readingForms(reading)){if(std::any_of(result.candidates.begin(),result.candidates.end(),[&](const auto& c){return c.surface==f.surface;}))continue;ConversionCandidate c;c.reading=reading;c.surface=f.surface;c.totalCost=f.score;BunsetsuConversion b;b.length=static_cast<int>(reading.size());b.reading=reading;b.surface=f.surface;b.alternatives={f.surface,reading};c.bunsetsu.push_back(std::move(b));result.candidates.push_back(std::move(c));}}
}
