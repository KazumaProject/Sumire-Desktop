#include "AndroidLayer2.h"
#include "AndroidLayer2Merge.h"
#include "AndroidEngine.h"
#include "LexiconRegistry.h"
#include "MozcSystemLexicon.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <codecvt>
#include <locale>
int main(int argc,char** argv){
    using namespace android_layer2;
    auto has=[](uint16_t from,uint16_t to,int om,int slip){auto a=alternatives(from);return std::any_of(a.begin(),a.end(),[&](auto x){return x.ch==to&&x.omission==om&&x.slip==slip;});};
    assert(has(u'は',u'ぱ',1,0)&&has(u'は',u'ふ',0,100)&&has(u'は',u'ぷ',1,100)&&has(u'ば',u'は',0,160)&&has(u'を',u'ん',0,140)&&has(u'し',u'ひ',0,140));
    assert(alternatives(u'A').size()==1);auto p=pack({u'は',u'を'});assert(p.offsets.size()==3&&p.offsets.back()==static_cast<int>(p.chars.size())&&p.chars.size()==p.penalties.size());
    assert(argc>1);auto dir=std::filesystem::path(argv[1])/"mozc";std::ifstream f(dir/"connection_single_column.bin",std::ios::binary);std::vector<int16_t> m;char a,b;while(f.get(a)&&f.get(b))m.push_back(static_cast<int16_t>((static_cast<unsigned char>(a)<<8)|static_cast<unsigned char>(b)));
    AndroidEngine e;assert(e.Load(dir,m,2672));LexiconRegistry reg;reg.AddLexicon(std::make_shared<MozcSystemLexicon>(dir));std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> cv;
    int corrected=0,matched=0,clean=0;const std::vector<std::wstring> expected={L"おはよう",L"こんにちは",L"ありがとう",L"ありがとう",L"お疲れ様",L"大丈夫",L"ログイン",L"パスワード",L"アプリ",L"海老で鯛を釣る",L"出張の準備"};size_t index=0;for(const auto* q:{L"おはやう",L"こんにとは",L"ありがたう",L"ありかたう",L"おつかれさみ",L"だいじょうひ",L"ろくいん",L"はすわーと",L"あふり",L"えひてたいをつる",L"しゆつちようのしゆんび",L"ろくおん",L"かめら",L"たのしみ",L"かれがくるまでまつ"}){
        auto normal=e.Convert(q,reg,{}), layer=e.Convert(q,reg,{},true);const auto i=index++;if(layer.candidates.empty()){assert(i>=expected.size());std::cout<<cv.to_bytes(q)<<" layer2=(none)\n";continue;}
        auto merged=normal;merge(q,merged,normal,layer);if(i<expected.size()){assert(layer.candidates.front().surface==expected[i]);assert(merged.candidates.front().surface==expected[i]);++matched;if(i==0){auto protectedResult=normal;protectedResult.candidates.front().surface=L"既存の優先候補";merge(q,protectedResult,normal,layer);assert(protectedResult.candidates.front().surface==L"既存の優先候補");assert(std::any_of(protectedResult.candidates.begin(),protectedResult.candidates.end(),[&](const auto& c){return c.surface==expected[0];}));}}else if(i>=11){assert(!normal.candidates.empty()&&merged.candidates.front().surface==normal.candidates.front().surface);++clean;}
        for(const auto& c:normal.candidates)assert(!c.correctionMask&&c.resolvedReading==q);
        std::cout<<cv.to_bytes(q)<<" baseline="<<(normal.candidates.empty()?"(none)":cv.to_bytes(normal.candidates.front().surface))<<" layer2="<<cv.to_bytes(layer.candidates.front().surface)<<" corrections=";
        int n=0;for(const auto& c:layer.candidates){assert(c.reading==q&&c.resolvedReading.size()==c.reading.size());if(c.correctionMask&&c.resolvedReading!=q){++n;assert(c.leftId>=0&&c.rightId>=0);if(n<=5)std::cout<<cv.to_bytes(c.surface)<<"("<<cv.to_bytes(c.resolvedReading)<<","<<c.totalCost<<") ";}}corrected+=n;std::cout<<"\n";
    }
    assert(corrected>0&&matched==11&&clean==4);assert(e.Convert(L"おはやう",reg,[]{return true;},true).candidates.empty());
    std::cout<<"R19 Layer-2 native graph corrections="<<corrected<<" expected top1="<<matched<<" clean preserved="<<clean<<"\n";
}
