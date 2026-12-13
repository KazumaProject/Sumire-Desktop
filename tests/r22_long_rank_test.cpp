#include "AndroidEngine.h"
#include "AndroidLayer2Merge.h"
#include "AndroidLayer2.h"
#include "MozcSystemLexicon.h"
#include "LexiconRegistry.h"
#include <cassert>
#include <chrono>
#include <codecvt>
#include <fstream>
#include <iostream>
#include <locale>
#include <set>
static ConversionCandidate make(const std::wstring& s,int mask=0,int src=1){ConversionCandidate c;c.surface=s;c.correctionMask=mask;c.sourceMask=src;return c;}
int main(int argc,char** argv){
    using namespace android_layer2;
    assert(argc==2);auto dir=std::filesystem::path(argv[1])/"mozc";std::ifstream f(dir/"connection_single_column.bin",std::ios::binary);std::vector<int16_t> matrix;char a,b;while(f.get(a)&&f.get(b))matrix.push_back(static_cast<int16_t>((static_cast<unsigned char>(a)<<8)|static_cast<unsigned char>(b)));AndroidEngine e;assert(e.Load(dir,matrix,2672));LexiconRegistry reg;reg.AddLexicon(std::make_shared<MozcSystemLexicon>(dir));std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> cv;
    // Ported quota rules: clean incumbent, >=3 clean paths, defer duplicate omission stems.
    std::vector<ConversionCandidate> ranked={make(L"台子で"),make(L"第ずで",1),make(L"第ずデ",1),make(L"第ず出",1),make(L"大豆で",1),make(L"台図で"),make(L"代図で"),make(L"大図で",2)};
    prioritizeCleanOmission(ranked,5);std::vector<std::wstring> expected={L"台子で",L"第ずで",L"大豆で",L"台図で",L"代図で",L"第ずデ",L"第ず出",L"大図で"};for(size_t i=0;i<expected.size();++i)assert(ranked[i].surface==expected[i]);
    auto unchanged=ranked;unchanged.front().correctionMask=1;auto copy=unchanged;prioritizeCleanOmission(unchanged,5);for(size_t i=0;i<copy.size();++i)assert(unchanged[i].surface==copy[i].surface);
    ConversionResult literal{{make(L"肺"),make(L"はい"),make(L"灰"),make(L"学習",0,8),make(L"ユーザー",0,4)}, {}};promoteExactInput(L"はい",literal);assert(literal.candidates[0].surface==L"学習"&&literal.candidates[1].surface==L"ユーザー"&&literal.candidates[2].surface==L"はい"&&literal.candidates[3].surface==L"肺"&&literal.candidates[4].surface==L"灰");
    auto same=literal;promoteExactInput(L"はに",same);assert(same.candidates[0].surface==L"学習");
    struct Case{std::wstring input,surface,reading;bool corrected;};const std::vector<Case> cases={
      {L"しゆつちようのしゆんび",L"出張の準備",L"しゅっちょうのじゅんび",true},
      {L"しゅっちょうのじゅんび",L"出張の準備",L"しゅっちょうのじゅんび",false},
      {L"きょうはしゆつちようのしゆんびをします",L"今日は出張の準備をします",L"きょうはしゅっちょうのじゅんびをします",true},
      {L"わたしのなまえはなかのてす",L"私の名前は中野です",L"わたしのなまえはなかのです",true},
      {L"きょうはしゆつちようのしゆんびをしてあしたのあさはやくとうきょうへいきます",L"今日は出張の準備をして明日の朝早く東京へ行きます",L"きょうはしゅっちょうのじゅんびをしてあしたのあさはやくとうきょうへいきます",true},
      {L"しゅっちょうのじゅんびをしてあしたのあさはやくとうきょうへいきます",L"出張の準備をして明日の朝早く東京へ行きます",L"しゅっちょうのじゅんびをしてあしたのあさはやくとうきょうへいきます",false}};
    for(auto& q:cases){auto start=std::chrono::steady_clock::now();auto normal=e.Convert(q.input,reg,{}),corrected=e.Convert(q.input,reg,{},true);assert(!normal.candidates.empty()&&!corrected.candidates.empty());auto merged=normal;merge(q.input,merged,normal,corrected);assert(merged.candidates.front().surface==q.surface&&merged.candidates.front().resolvedReading==q.reading);assert((merged.candidates.front().correctionMask!=0)==q.corrected);std::set<std::wstring> surfaces;for(auto& c:merged.candidates){assert(surfaces.insert(c.surface).second);assert(!c.bunsetsu.empty());int pos=0;std::wstring surface;for(auto& b:c.bunsetsu){assert(b.start==pos&&b.length>0);pos+=b.length;surface+=b.surface;}assert(pos==static_cast<int>(q.input.size())&&surface==c.surface);}std::cout<<q.input.size()<<" chars: "<<cv.to_bytes(q.input)<<" => "<<cv.to_bytes(merged.candidates.front().surface)<<" cost="<<merged.candidates.front().totalCost<<" candidates="<<merged.candidates.size()<<" ms="<<std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count()<<"\n";}
    // Cancellation during LOUDS scan: a one-shot callback must not return a partial graph.
    const auto& longInput=cases[4].input;int calls=0;assert(e.Convert(longInput,reg,[&]{return ++calls==static_cast<int>(longInput.size()+5);},true).candidates.empty());assert(e.Convert(longInput,reg,{},true).candidates.front().surface==cases[4].surface);
    std::wstring input;for(int i=0;i<11;++i)input+=L"しゆつちようのしゆんび";input+=L"をしますねええ";assert(input.size()==128);
    auto start=std::chrono::steady_clock::now();auto longResult=e.Convert(input,reg,{},true);assert(!longResult.candidates.empty());std::wstring expectedLong;for(int i=0;i<11;++i)expectedLong+=L"しゅっちょうのじゅんび";expectedLong+=L"をしますねええ";assert(longResult.candidates.front().resolvedReading==expectedLong);for(const auto& c:longResult.candidates){size_t pos=0;std::wstring surface;for(const auto& b:c.bunsetsu){assert(static_cast<size_t>(b.start)==pos&&b.length>0);pos+=b.length;surface+=b.surface;}assert(pos==input.size()&&surface==c.surface);}
    std::cout<<"128 chars: "<<cv.to_bytes(longResult.candidates.front().surface)<<" resolved="<<cv.to_bytes(longResult.candidates.front().resolvedReading)<<" ms="<<std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count()<<"\n";
        const std::wstring punct=L"しゆつちようのしゆんび。あしたはとうきょうへいきます";assert(eligibleInput(punct));assert(alternatives(u'。').size()==1);auto punctResult=e.Convert(punct,reg,{},true);assert(!punctResult.candidates.empty());std::cout<<"punct: "<<cv.to_bytes(punctResult.candidates.front().surface)<<" resolved="<<cv.to_bytes(punctResult.candidates.front().resolvedReading)<<"\n";
    assert(punctResult.candidates.front().resolvedReading==L"しゅっちょうのじゅんび。あしたはとうきょうへいきます");
    assert(e.Convert(std::wstring(129,L'あ'),reg,{},true).candidates.empty());
    std::cout<<"R22 long and rank: 6 full paths, quota, literal priority, cancellation and limit PASS\n";
}
