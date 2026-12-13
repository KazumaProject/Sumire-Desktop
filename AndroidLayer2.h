#pragma once
// Non-spatial adaptation of Android 1.7.182 KanaFlickLayout and LOUDSWithTermId (MIT).
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>
#include <utility>
namespace android_layer2 {
// Keep punctuation literal: no flick alternatives are generated for delimiters.
// A whole sentence with punctuation should not disable corrections on all kana.
inline bool kana(uint16_t c){return (c>=0x3041&&c<=0x3096)||c==0x30fc;}
inline bool literalDelimiter(uint16_t c){switch(c){case u'、':case u'。':case u'！':case u'？':case u'・':case u'「':case u'」':case u'（':case u'）':case u'　':case u' ':return true;default:return false;}}
template<class Text> inline bool eligibleInput(const Text& text){return text.size()>=3&&text.size()<=128&&std::all_of(text.begin(),text.end(),[](auto c){return static_cast<uint32_t>(c)<=0xffff&&(kana(static_cast<uint16_t>(c))||literalDelimiter(static_cast<uint16_t>(c)));})&&std::count_if(text.begin(),text.end(),[](auto c){return kana(static_cast<uint16_t>(c));})>=3;}
struct Alternative { uint16_t ch; int omission, slip; };
inline std::vector<Alternative> alternatives(uint16_t ch) {
    if(literalDelimiter(ch))return {{ch,0,0}};
    static const std::array<std::u16string,10> keys={u"あいうえお",u"かきくけこ",u"さしすせそ",u"たちつてと",u"なにぬねの",u"はひふへほ",u"まみむめも",u"や（ゆ）よ",u"らりるれろ",u"わをんー〜"};
    static const std::u16string vb=u"かきくけこさしすせそたちつてとはひふへほ", vv=u"がぎぐげござじずぜぞだぢづでどばびぶべぼ", hb=u"はひふへほ", hv=u"ぱぴぷぺぽ", sb=u"あいうえおつやゆよ", sv=u"ぁぃぅぇぉっゃゅょ";
    auto lookup=[](const std::u16string& a,const std::u16string& b,uint16_t c)->uint16_t{auto p=a.find(static_cast<char16_t>(c));return p==a.npos?0:b[p];};
    const bool voiced=vv.find(ch)!=vv.npos, hand=hv.find(ch)!=hv.npos, isSmallKana=sv.find(ch)!=sv.npos;
    uint16_t base=voiced?lookup(vv,vb,ch):hand?lookup(hv,hb,ch):isSmallKana?lookup(sv,sb,ch):ch==u'ゔ'?u'う':ch==u'ゎ'?u'わ':ch;
    size_t g=0,d=0;for(;g<keys.size();++g){d=keys[g].find(base);if(d!=std::u16string::npos)break;}
    std::map<uint16_t,int> raw;
    auto add=[&](uint16_t c,int p){if(!c||literalDelimiter(c)||c==u'〜')return;auto it=raw.find(c);if(it==raw.end()||p<it->second)raw[c]=p;};raw[ch]=0;
    auto omit=[&](uint16_t c,int p){add(lookup(vb,vv,c),p);add(lookup(hb,hv,c),p);add(lookup(sb,sv,c),p);};
    if(g<keys.size()){
        if(ch==base){omit(ch,60);for(size_t j=0;j<5;++j)if(j!=d){auto c=keys[g][j];add(c,ch==u'を'?140:100);omit(c,160);}
            auto xy=[](size_t n){return n==9?std::pair<int,int>{1,3}:std::pair<int,int>{static_cast<int>(n%3),static_cast<int>(n/3)};};auto p=xy(g);for(size_t k=0;k<keys.size();++k){auto q=xy(k);if(std::abs(p.first-q.first)+std::abs(p.second-q.second)==1)add(keys[k][d],140);}}
        else if(voiced||hand){add(base,160);add(voiced?lookup(hb,hv,base):lookup(vb,vv,base),140);for(size_t j=0;j<5;++j)if(j!=d){auto c=keys[g][j];add(voiced?lookup(vb,vv,c):lookup(hb,hv,c),100);if(voiced)add(c,160);}}
        else if(isSmallKana){add(base,140);for(size_t j=0;j<5;++j)if(j!=d)add(lookup(sb,sv,keys[g][j]),100);}
    }
    std::vector<Alternative> out;for(auto e:raw){int om=e.second==60||(e.second==160&&ch==base)?1:0;int slip=e.second==60?0:e.second==160&&ch==base?100:e.second;out.push_back({e.first,om,slip});}
    std::sort(out.begin(),out.end(),[](auto a,auto b){int x=a.slip+a.omission*45,y=b.slip+b.omission*45;return x!=y?x<y:a.ch<b.ch;});return out;
}
struct Packed { std::vector<int32_t> offsets, penalties; std::vector<uint16_t> chars; };
inline Packed pack(const std::vector<uint16_t>& input){Packed p;p.offsets.push_back(0);for(auto c:input){for(auto a:alternatives(c)){p.chars.push_back(a.ch);p.penalties.push_back((a.omission<<16)|(a.slip<<1));}p.offsets.push_back(static_cast<int32_t>(p.chars.size()));}return p;}
}
