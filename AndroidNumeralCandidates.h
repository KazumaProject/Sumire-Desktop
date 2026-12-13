#pragma once
#include "ConversionTypes.h"
#include <algorithm>
#include <optional>
#include <string_view>
#include <vector>
// Windows adapter for Android NumeralCounterOrthography. Synthesize only equivalent
// surface forms; do not change scores or displace user/learned dictionary entries.
namespace android_numeral {
using View=std::wstring_view;
inline constexpr View digits=L"零一二三四五六七八九";
inline constexpr View counters[]={
#include "AndroidCounterList.inc"
};
inline bool starts(View s,size_t p,View a){return p<=s.size()&&s.substr(p,a.size())==a;}
inline bool contains(View s,View a){return s.find(a)!=View::npos;}
inline bool numeric(wchar_t c){return (c>=L'0'&&c<=L'9')||(c>=0xff10&&c<=0xff19)||contains(L"〇零一二三四五六七八九十百千万億",View(&c,1));}
inline bool cjk(wchar_t c){return c>=0x3400&&c<=0x9fff;}
inline std::optional<int> value(View n){
    if(n.empty()||n.size()>3)return {};
    if(n[0]>=L'0'&&n[0]<=L'9'){
        if(n.size()>2||(n.size()>1&&n[0]==L'0'))return {};int v=0;for(auto c:n){if(c<L'0'||c>L'9')return {};v=v*10+c-L'0';}return v;
    }
    auto digit=[](wchar_t c)->int{auto p=digits.find(c);return p==View::npos?-1:static_cast<int>(p);};
    if(n.size()==1){if(n[0]==L'十')return 10;int d=digit(n[0]);return d<0?std::optional<int>{}:std::optional<int>{d};}
    size_t p=n.find(L'十');if(p==View::npos||p>1||n.size()>p+2)return {};int a=p?digit(n[0]):1,b=p+1<n.size()?digit(n[p+1]):0;
    if(a<1||a>9||(p&&a==1)||b<0||(p+1<n.size()&&b==0))return {};return a*10+b;
}
inline std::wstring kanji(int n){if(n<10)return std::wstring(1,digits[n]);return (n>=20?std::wstring(1,digits[n/10]):L"")+std::wstring(L"十")+(n%10?std::wstring(1,digits[n%10]):L"");}
struct Number{size_t start,end;int v;};
inline std::optional<Number> numberAt(View s,size_t p){if(p>=s.size()||!numeric(s[p])||(p&&numeric(s[p-1])))return {};size_t e=p;while(e<s.size()&&numeric(s[e]))++e;auto v=value(s.substr(p,e-p));if(!v)return {};return Number{p,e,*v};}
inline bool idiom(View text,const Number& n,View counter,size_t end,View reading){
    const wchar_t prev=n.start?text[n.start-1]:0,next=end<text.size()?text[end]:0;const int v=n.v;
    if(counter==L"度")return v==1||(v==2&&next==L'と');
    if(counter==L"杯")return v==1;
    if(counter==L"番")return v==1||(v==2&&next==L'煎')||(v==18&&contains(reading,L"おはこ"));
    if(counter==L"人")return v==1||v==2||next==L'称'||(v==10&&starts(text,end,L"十色"));
    if(counter==L"月")return v>12||(!reading.empty()&&!contains(reading,L"がつ"));
    if(counter==L"つ")return v>9||cjk(next)||next==L'ん';
    if(counter==L"つ目")return v>9||(v==1&&next==L'小');
    if(counter==L"位")return (v==3&&starts(text,end,L"一体"))||(v==1&&(prev==L'正'||prev==L'従'));
    if(counter==L"行")return contains(reading,L"いっこう")||(!reading.empty()&&!contains(reading,L"ぎょう"));
    if(counter==L"文字")return v==1&&(contains(reading,L"いちもんじ")||prev==L'真');
    if(counter==L"通り")return v==1&&(reading.empty()||contains(reading,L"ひととおり"));
    if(counter==L"問")return v==1&&starts(text,end,L"一答");
    if(counter==L"点")return v==1&&(next==L'張'||next==L'突'||next==L'集'||next==L'物'||starts(text,end,L"の曇"));
    if(counter==L"歳"||counter==L"才")return v==20&&contains(reading,L"はたち");
    if(counter==L"分")return (v==10&&(reading.empty()||(!contains(reading,L"ぷん")&&!contains(reading,L"ふん"))))||(v==1&&contains(reading,L"いちぶ"))||(v==5&&(contains(reading,L"ごぶ")||starts(text,end,L"五分")||starts(text,end,L"5分")))||(contains(reading,L"ぶん")&&!contains(reading,L"ふん")&&!contains(reading,L"ぷん"))||starts(text,end,L"の一")||starts(text,end,L"の二")||starts(text,end,L"の三");
    if(counter==L"万")return v==10&&next==L'億';
    if(counter==L"軒")return v==1&&next==L'家';
    if(counter==L"件")return v==1&&next==L'落';
    if(counter==L"足")return v==1&&next==L'先';
    if(counter==L"本")return v==1&&contains(L"道化気調締",View(&next,1));
    return false;
}
inline std::vector<std::wstring> variants(View s,View reading={}){
    if(s.size()<2||s.size()>512)return {};
    std::vector<Number> spans;
    auto add=[&](const Number& n){if(std::none_of(spans.begin(),spans.end(),[&](auto& e){return n.start<e.end&&e.start<n.end;}))spans.push_back(n);};
    for(size_t i=0;i<s.size();++i){auto n=numberAt(s,i);if(!n)continue;
        const size_t e=n->end;const int v=n->v;
        if(starts(s,e,L"時")&&v<=24){
            auto m=numberAt(s,e+1);if(m&&m->v>=1&&m->v<=59&&starts(s,m->end,L"分")){add(*n);add(*m);continue;}
            if(starts(s,e+1,L"半")||(i>=2&&(s.substr(i-2,2)==L"午前"||s.substr(i-2,2)==L"午後"))){add(*n);continue;}
            if(v!=1&&(e+1==s.size()||!cjk(s[e+1])||contains(L"前後頃過台代半分間",s.substr(e+1,1)))){add(*n);continue;}
        }
        if(starts(s,e,L"月")&&v>=1&&v<=12){auto day=numberAt(s,e+1);if(day&&day->v>=1&&day->v<=31&&starts(s,day->end,L"日")){add(*n);add(*day);continue;}}
        if(v<1||v>99)continue;
        for(const auto counter:counters)if(starts(s,e,counter)){if(!idiom(s,*n,counter,e+counter.size(),reading))add(*n);break;}
    }
    if(spans.empty())return {};
    std::sort(spans.begin(),spans.end(),[](auto& a,auto& b){return a.start<b.start;});
    std::wstring a,k;size_t pos=0;for(const auto& n:spans){a+=s.substr(pos,n.start-pos);k+=s.substr(pos,n.start-pos);a+=std::to_wstring(n.v);k+=kanji(n.v);pos=n.end;}a+=s.substr(pos);k+=s.substr(pos);
    std::vector<std::wstring> out;if(a!=s)out.push_back(std::move(a));if(k!=s&&k!=a)out.push_back(std::move(k));return out;
}
inline void append(ConversionResult& result,const std::wstring& reading){
    const size_t count=(std::min)(size_t(8),result.candidates.size());size_t added=0;
    for(size_t i=0;i<count&&added<4;++i){auto surfaces=variants(result.candidates[i].surface,reading);int cost=result.candidates[i].totalCost;
        for(const auto& surface:surfaces){if(std::any_of(result.candidates.begin(),result.candidates.end(),[&](auto& c){return c.surface==surface;}))continue;
            ConversionCandidate c;c.reading=reading;c.surface=surface;c.totalCost=cost;BunsetsuConversion b;b.reading=reading;b.surface=surface;b.length=static_cast<int>(reading.size());b.alternatives={surface};c.bunsetsu.push_back(std::move(b));result.candidates.push_back(std::move(c));if(++added>=4)break;
        }
    }
}
}
