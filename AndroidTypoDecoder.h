#pragma once
// Desktop adaptation of KanaTypoDecoder.kt and v4FlickPreset (Android 1.7.182, MIT).
// No physical touch priors; only kana input reaches this adapter.
#include "AndroidTypoVerifier.h"
#include "android-native/typo_vocab.h"
#include <iterator>
#include <string_view>
#include <utility>
namespace android_typo {
inline bool sameGroup(wchar_t a,wchar_t b,const wchar_t* group){std::wstring_view g(group);return a!=b&&g.find(a)!=g.npos&&g.find(b)!=g.npos;}
inline double softMinimum(wchar_t a,wchar_t b){
    for(auto g:{L"かが",L"きぎ",L"くぐ",L"けげ",L"こご",L"さざ",L"しじ",L"すず",L"せぜ",L"そぞ",L"ただ",L"ちぢ",L"つづ",L"てで",L"とど",L"はばぱ",L"ひびぴ",L"ふぶぷ",L"へべぺ",L"ほぼぽ",L"うゔ"})if(sameGroup(a,b,g))return .30;
    for(auto g:{L"あいうえお",L"かきくけこ",L"さしすせそ",L"たちつてと",L"なにぬねの",L"はひふへほ",L"まみむめも",L"やゆよ",L"らりるれろ",L"わをんー",L"つっ",L"やゃ",L"ゆゅ",L"よょ",L"あぁ",L"いぃ",L"うぅ",L"えぇ",L"おぉ"})if(sameGroup(a,b,g))return .50;
    return 2;
}
inline std::vector<Reading> decodeV4(const std::wstring& input,const std::vector<float>& logits,bool branching){
    constexpr size_t tags=std::size(kTypoTags);const size_t n=input.size();
    if(n<2||n>64||logits.size()!=(n+1)*tags)return {};
    struct Edit{size_t id=0;double p=0;bool axis=false;};
    struct Pos{double keep=1;std::vector<Edit> top;Edit primary;};
    std::vector<Pos> positions(n+1);std::vector<Edit> primary(n+1);
    auto append=[](size_t id){return std::wstring_view(kTypoTags[id]).rfind(L"$APPEND_",0)==0;};
    auto forbidden=[&](size_t i,size_t id){std::wstring_view t(kTypoTags[id]);if(!id)return false;if(i==0)return !append(id);if(i==n){if(t==L"$SWAP_NEXT"||(input.back()==L'つ'&&t==L"$REPLACE_っ"))return true;if(t==L"$DELETE"&&input[n-1]!=input[n-2])return true;}return t.rfind(L"$REPLACE_",0)==0&&t.size()==10&&t[9]==input[i-1];};
    for(size_t i=0;i<=n;++i){auto& a=positions[i];const auto* row=logits.data()+i*tags;if(!std::all_of(row,row+tags,[](float v){return std::isfinite(v);}))continue;
        double mx=*std::max_element(row,row+tags),z=0;for(size_t j=0;j<tags;++j)z+=std::exp(double(row[j])-mx);a.keep=std::exp(double(row[0])-mx)/z;
        for(size_t j=1;j<tags;++j){if((i==0&&!append(j))||(i==n&&std::wstring_view(kTypoTags[j])==L"$SWAP_NEXT"))continue;a.top.push_back({j,std::exp(double(row[j])-mx)/z,false});}
        std::stable_sort(a.top.begin(),a.top.end(),[](auto x,auto y){return x.p>y.p;});if(a.top.size()>3)a.top.resize(3);if(a.top.empty())continue;
        auto e=a.top.front();if(forbidden(i,e.id))continue;const bool trailing=i==n&&append(e.id);double tau=std::wstring_view(kTypoTags[e.id])==L"$DELETE"?.84:.80;
        if(e.p>=tau&&a.keep<=.14)primary[i]=e;else if(!trailing&&a.keep<=.04&&e.p>=.42){e.axis=true;primary[i]=e;}a.primary=primary[i];
    }
    std::vector<Reading> out;
    auto apply=[&](const std::vector<Edit>& edits,bool branch,bool soft){
        if(out.size()>=5)return;Reading r;r.branch=branch;r.soft=soft;r.confidence=1;r.maxKeep=0;
        auto mark=[&](size_t i){++r.edits;r.confidence=std::min(r.confidence,edits[i].p);r.maxKeep=std::max(r.maxKeep,positions[i].keep);r.leading|=i==0;r.trailing|=i==n;r.twoAxis|=edits[i].axis;};
        if(append(edits[0].id)){r.text+=std::wstring_view(kTypoTags[edits[0].id]).substr(8);mark(0);}
        for(size_t i=0;i<n;++i){std::wstring_view t(kTypoTags[edits[i+1].id]);if(t==L"$DELETE"){mark(i+1);r.deletion=true;continue;}if(t==L"$SWAP_NEXT"&&i+1<n){mark(i+1);r.swap=true;r.trailing|=i+2==n;r.text+=input[i+1];r.text+=input[i];++i;continue;}if(t.rfind(L"$REPLACE_",0)==0){mark(i+1);r.text+=t.substr(9);}else{r.text+=input[i];if(append(edits[i+1].id)){mark(i+1);r.text+=t.substr(8);}}}
        if(r.edits&&!r.text.empty()&&r.text.size()<=64&&r.text!=input&&std::none_of(out.begin(),out.end(),[&](const auto& x){return x.text==r.text;}))out.push_back(std::move(r));
    };
    apply(primary,false,false);if(!branching)return out;
    auto branchAllowed=[&](size_t i,Edit e){const auto k=positions[i].keep;return !forbidden(i,e.id)&&!(i==n&&append(e.id)&&(e.p<.80||k>.14))&&!(i==0&&append(e.id)&&(e.p<.45||k>.22));};
    size_t best=n+1;double score=-1;
    for(size_t i=0;i<=n;++i){auto& a=positions[i];if(a.keep>.32||a.top.empty())continue;for(auto e:a.top){if(e.id==a.primary.id||e.p<.20||!branchAllowed(i,e))continue;if(a.primary.id&&e.p<.22&&a.top.front().p-e.p>.35&&a.keep>.04)continue;double s=1-a.keep+e.p;if(s>score){score=s;best=i;}break;}}
    if(best<=n){auto& a=positions[best];for(auto e:a.top){if(e.id==a.primary.id||e.p<.20||!branchAllowed(best,e)||(e.p<.22&&a.top.front().p-e.p>.35&&a.keep>.04))continue;e.axis=a.keep<=.04;auto edits=primary;edits[best]=e;apply(edits,true,false);}}
    struct Option{size_t pos;Edit edit;double score;};std::vector<Option> opts,soft;
    for(size_t i=0;i<=n;++i){auto& a=positions[i];for(auto e:a.top){if(!branchAllowed(i,e))continue;bool swap=std::wstring_view(kTypoTags[e.id])==L"$SWAP_NEXT"&&a.keep<=.48&&e.p>=.35&&e.p>a.keep;
        if((swap||a.keep<=.36)&&e.p>=.28&&e.p>=a.keep){e.axis=a.keep<=.04;opts.push_back({i,e,.7*e.p/std::max(a.keep,.05)+2*e.p});}}
        if(!i||a.primary.id||a.keep>.35)continue;for(auto e:a.top){std::wstring_view t(kTypoTags[e.id]);if(t.rfind(L"$REPLACE_",0)!=0||t.size()!=10||forbidden(i,e.id))continue;if(e.p>=softMinimum(input[i-1],t[9])){soft.push_back({i,e,-a.keep});break;}}
    }
    auto sort=[](auto& v){std::stable_sort(v.begin(),v.end(),[](auto a,auto b){return a.score>b.score;});};sort(opts);sort(soft);
    for(auto o:opts){if(out.size()>=5)break;std::vector<Edit> edits(n+1);edits[o.pos]=o.edit;apply(edits,true,false);}
    if(!soft.empty()&&soft.size()<=3&&out.size()<5){auto edits=primary;for(size_t i=0;i<std::min<size_t>(2,soft.size());++i)edits[soft[i].pos]=soft[i].edit;apply(edits,true,true);}
    return out;
}
}
