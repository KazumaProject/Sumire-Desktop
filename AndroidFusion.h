#pragma once
// Desktop adaptation of Android JointCandidateFusion.kt (MIT).
#include "ConversionTypes.h"
#include "AndroidNumeralCandidates.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <set>
#include <cwctype>
namespace android_fusion {
enum class Style {Standard,Formal,Kana,Neutral};
inline bool target(Style style,const std::wstring& s);
inline std::wstring orthography(std::wstring text) {
    struct Rule {const wchar_t* from;const wchar_t* to;bool isolated;};
    static const Rule rules[]={
        {L"分かりやすい",L"わかりやすい",false},
        {L"分かりやすく",L"わかりやすく",false},
        {L"分かりにくい",L"わかりにくい",false},
        {L"折り畳んで",L"折りたたんで",false},
        {L"折り畳む",L"折りたたむ",false},
        {L"打ち合わせ",L"打合せ",false},
        {L"組み合わせ",L"組合せ",false},
        {L"問い合わせ",L"問合せ",false},
        {L"取り扱い",L"取扱",false},
        {L"申し込み",L"申込",false},
        {L"取り組み",L"取組",false},
        {L"手続き",L"手続",false},
        {L"片付ける",L"片づける",false},
        {L"片付け",L"片づけ",false},
        {L"出来ません",L"できません",false},
        {L"出来ました",L"できました",false},
        {L"出来ます",L"できます",false},
        {L"出来ない",L"できない",false},
        {L"出来れば",L"できれば",false},
        {L"出来た",L"できた",false},
        {L"出来て",L"できて",false},
        {L"出来る",L"できる",false},
        {L"頂いた",L"いただいた",false},
        {L"頂いて",L"いただいて",false},
        {L"頂く",L"いただく",false},
        {L"頂き",L"いただき",false},
        {L"貰った",L"もらった",false},
        {L"貰って",L"もらって",false},
        {L"貰える",L"もらえる",false},
        {L"貰う",L"もらう",false},
        {L"下さい",L"ください",false},
        {L"欲しい",L"ほしい",false},
        {L"欲しく",L"ほしく",false},
        {L"有難う",L"ありがとう",false},
        {L"宜しく",L"よろしく",false},
        {L"分かった",L"わかった",false},
        {L"分かる",L"わかる",false},
        {L"分かり",L"わかり",false},
        {L"美味しい",L"おいしい",false},
        {L"面白い",L"おもしろい",false},
        {L"難しい",L"むずかしい",false},
        {L"大丈夫",L"だいじょうぶ",false},
        {L"可愛い",L"かわいい",false},
        {L"嬉しい",L"うれしい",false},
        {L"楽しい",L"たのしい",false},
        {L"優しい",L"やさしい",false},
        {L"お願い",L"おねがい",false},
        {L"お勧め",L"おすすめ",false},
        {L"綺麗",L"きれい",false},
        {L"凄い",L"すごい",false},
        {L"大変",L"たいへん",false},
        {L"挨拶",L"あいさつ",false},
        {L"全て",L"すべて",false},
        {L"既に",L"すでに",false},
        {L"是非",L"ぜひ",false},
        {L"更に",L"さらに",false},
        {L"殆ど",L"ほとんど",false},
        {L"全く",L"まったく",false},
        {L"多分",L"たぶん",false},
        {L"上手く",L"うまく",false},
        {L"及び",L"および",false},
        {L"但し",L"ただし",false},
        {L"漸く",L"ようやく",false},
        {L"珈琲",L"コーヒー",false},
        {L"煙草",L"タバコ",false},
        {L"眼鏡",L"メガネ",false},
        {L"駄目",L"ダメ",false},
        {L"隙間",L"すき間",false},
        {L"友だち",L"友達",false},
        {L"良い",L"いい",false},
        {L"良く",L"よく",false},
        {L"鞄",L"カバン",false},
        {L"髭",L"ヒゲ",false},
        {L"嘘",L"ウソ",false},
        {L"噂",L"ウワサ",false},
        {L"無い",L"ない",true},
        {L"無く",L"なく",true},
        {L"無し",L"なし",true},
        {L"事",L"こと",true},
        {L"物",L"もの",true},
        {L"為",L"ため",true},
        {L"所",L"ところ",true},
        {L"訳",L"わけ",true},
        {L"程",L"ほど",true},
    };
    for(auto rule:rules){
        auto len=std::wstring_view(rule.from).size();
        size_t pos=0;
        while((pos=text.find(rule.from,pos))!=text.npos){
            if(rule.isolated&&((pos&&android_numeral::cjk(text[pos-1]))||
               (pos+len<text.size()&&android_numeral::cjk(text[pos+len])))){pos+=len;continue;}
            text.replace(pos,len,rule.to);
            pos+=std::wstring_view(rule.to).size();
        }
    }
    return text;
}
inline bool numeralPair(const std::wstring& a,const std::wstring& b,const std::wstring& reading){
    if(a==b)return false;
    using android_numeral::contains;
    if(!contains(a,L"時十分")&&!contains(b,L"時十分")&&
        ((contains(a,L"十分")&&contains(b,L"10分"))||(contains(b,L"十分")&&contains(a,L"10分"))))return false;
    const auto forms=android_numeral::variants(a,reading);
    return std::find(forms.begin(),forms.end(),b)!=forms.end();
}
enum Channel {Clean,Omission,Flick,Neural};
struct Input {std::wstring surface,reading;int cost=0;float edit=0;int extra=0;Channel channel=Clean;bool pinned=false,standalone=false,alternate=false;};
inline bool blank(const std::wstring& s){return std::all_of(s.begin(),s.end(),[](wchar_t c){return c==0x3000||std::iswspace(c)!=0;});}
inline bool context(const std::wstring& l,const std::wstring& r){return !blank(r)||(!blank(l)&&!blank(l.substr(l.size()-1))&&std::wstring(L"。、．，.,！!？?：:；;・…「『（([［【<＜{｛\"“”'").find(l.back())==std::wstring::npos);}
inline bool hira(const std::wstring& s){return !s.empty()&&std::all_of(s.begin(),s.end(),[](wchar_t c){return (c>=0x3041&&c<=0x3096)||c==0x30fc;});}
inline bool kanji(const std::wstring& s){return std::any_of(s.begin(),s.end(),[](wchar_t c){return (c>=0x4e00&&c<=0x9fff)||c==0x3005;});}
inline Input from(const ConversionCandidate& c,const std::wstring& raw){Input x;x.surface=c.surface;x.reading=c.resolvedReading.empty()?raw:c.resolvedReading;x.cost=c.totalCost;x.extra=(c.correctionMask&4)&&x.reading.size()>raw.size()?static_cast<int>(x.reading.size()-raw.size()):0;x.channel=c.neuralVerified?Neural:(c.correctionMask&1)&&!(c.correctionMask&6)?Omission:c.correctionMask?Flick:Clean;x.pinned=!c.neuralVerified&&(c.sourceMask&12)&&x.reading==raw;x.standalone=!c.neuralVerified&&c.standaloneUnigram;
 if(c.neuralVerified){const int edits=std::clamp(c.neuralEdits,1,128);x.cost=static_cast<int>(std::clamp(static_cast<long long>(x.cost)+1800LL*edits,static_cast<long long>(std::numeric_limits<int>::min()),static_cast<long long>(std::numeric_limits<int>::max())));x.edit=edits*.55f+(1.f-std::clamp(c.neuralConfidence,0.f,1.f))*1.5f;}return x;}
inline bool target(Style style,const std::wstring& s){
    return style==Style::Formal?kanji(s):style==Style::Kana&&hira(s);
}
inline std::vector<size_t> rank(const std::vector<Input>& c,const std::vector<float>& lm,bool external,bool right,size_t rawLength,Style style=Style::Standard){
 if(c.empty()||c.size()!=lm.size()||std::any_of(lm.begin(),lm.end(),[](float f){return !std::isfinite(f);}))return {};
 const size_t n=c.size();size_t inc=n;for(size_t i=0;i<n;++i)if(!c[i].pinned){inc=i;break;}const bool clean=inc<n&&c[inc].channel==Clean;
 float best=clean?lm[inc]:-std::numeric_limits<float>::infinity(),second=-std::numeric_limits<float>::infinity();std::wstring bestSurface=clean?c[inc].surface:L"";int minClean=std::numeric_limits<int>::max();
 if(clean)for(size_t i=0;i<n;++i)if(c[i].channel==Clean){minClean=std::min(minClean,c[i].cost);if(lm[i]>best){if(bestSurface!=c[i].surface)second=std::max(second,best);best=lm[i];bestSurface=c[i].surface;}else if(bestSurface!=c[i].surface)second=std::max(second,lm[i]);}
 std::vector<size_t> active,suppressed,pinned,ordinary;int minVit=std::numeric_limits<int>::max();
 for(size_t i=0;i<n;++i){auto& x=c[i];float competing=x.surface==bestSurface?second:best;bool rescue=inc<n&&std::isfinite(competing)&&lm[i]>=competing+6.5f&&static_cast<long long>(x.cost)<=static_cast<long long>(c[inc].cost)+500;bool strong=inc<n&&x.channel==Neural&&minClean!=std::numeric_limits<int>::max()&&static_cast<long long>(x.cost)<=static_cast<long long>(minClean)-1500&&std::isfinite(competing)&&lm[i]>=competing+.5f;if((clean&&x.alternate&&x.surface==c[inc].surface)||(clean&&!x.pinned&&x.channel!=Clean&&!(external&&x.channel==Omission)&&!rescue&&!strong))suppressed.push_back(i);else{active.push_back(i);minVit=std::min(minVit,x.cost);}}
 std::vector<float> score(n);for(auto i:active){auto& x=c[i];float delta=static_cast<float>(static_cast<long long>(x.cost)-minVit)/1000.f;float beta=external?(x.channel==Clean?.35f:.25f):clean?.4f:1.f;const bool prefer=clean&&x.channel==Clean&&delta<=2.f&&x.reading==c[inc].reading&&
     !target(style,c[inc].surface)&&target(style,x.surface);
 score[i]=lm[i]+(prefer?.95f:0.f)-beta*delta-(x.channel==Clean&&delta>1.8f?.8f*(delta-1.8f):0.f)-(x.channel==Neural?2.5f*x.edit:0.f);if(!std::isfinite(score[i]))return {}; (x.pinned?pinned:ordinary).push_back(i);}
 std::stable_sort(ordinary.begin(),ordinary.end(),[&](auto a,auto b){return score[a]>score[b];});
 auto pos=std::find(ordinary.begin(),ordinary.end(),inc);if(pos!=ordinary.end()&&pos!=ordinary.begin()){size_t win=inc;bool blocked=false;for(auto it=ordinary.begin();it!=pos;++it){size_t j=*it;auto& a=c[j];auto& b=c[inc];bool same=a.reading==b.reading;if(blocked&&a.channel==Clean&&same&&!kanji(a.surface))continue;const bool numeric=numeralPair(a.surface,b.surface,a.reading);
 bool script=same&&a.channel==Clean&&static_cast<long long>(a.cost)-minVit<=2000&&
     target(style,a.surface)&&!target(style,b.surface)&&(style!=Style::Formal||lm[j]-lm[inc]>=-.6f);
 bool pair=numeric||script||(style!=Style::Standard&&a.surface!=b.surface&&orthography(a.surface)==orthography(b.surface));
 bool longGuard=style==Style::Standard&&!numeric&&clean&&a.channel==Clean&&same&&!right&&rawLength>3&&b.surface==b.reading&&hira(b.surface)&&kanji(a.surface);
 bool shortGuard=!pair&&clean&&!right&&rawLength>=1&&rawLength<=3&&b.surface==b.reading&&hira(b.surface);
 bool cleanGate=!pair&&(clean||same)&&!external;
 bool omission=!pair&&clean&&external&&a.channel==Omission;
 float margin=script?.05f:pair?.80f:.5f,floor=-std::numeric_limits<float>::infinity();
 if(cleanGate){margin=1.25f;floor=1.8f;}else if(!pair&&(clean||same)&&external&&a.channel==Clean)margin=.75f;if(shortGuard){margin=std::max(margin,.95f);floor=std::max(floor,1.15f);}if(longGuard){margin=std::max(margin,3.5f);floor=std::max(floor,4.2f);}if(omission){margin=std::max(margin,right?1.5f:3.f);floor=std::max(floor,right?2.f:3.5f);}if(lm[j]-lm[inc]>=floor&&score[j]>=score[inc]+margin){win=j;break;}if(longGuard)blocked=true;}auto w=std::find(ordinary.begin(),ordinary.end(),win);std::rotate(ordinary.begin(),w,w+1);}
 auto standalone=std::find_if(ordinary.begin(),ordinary.end(),[&](auto i){return c[i].standalone;});if(standalone!=ordinary.end()&&standalone!=ordinary.begin()&&c[ordinary.front()].extra>0)std::rotate(ordinary.begin(),standalone,standalone+1);
 std::stable_sort(suppressed.begin(),suppressed.end(),[&](auto a,auto b){return c[a].cost<c[b].cost;});pinned.insert(pinned.end(),ordinary.begin(),ordinary.end());pinned.insert(pinned.end(),suppressed.begin(),suppressed.end());return pinned;
}
}
