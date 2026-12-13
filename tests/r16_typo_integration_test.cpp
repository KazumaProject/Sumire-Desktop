#include "AndroidExtras.h"
#include "AndroidDakutenRescue.h"
#include "AndroidEngine.h"
#include "LexiconRegistry.h"
#include "MozcSystemLexicon.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <codecvt>
#include <locale>
#include <algorithm>
int main(int argc,char** argv){
    assert(argc>1);auto root=std::filesystem::path(argv[1]);auto dir=root/"mozc";
    std::ifstream f(dir/"connection_single_column.bin",std::ios::binary);std::vector<int16_t> m;char a,b;while(f.get(a)&&f.get(b))m.push_back(static_cast<int16_t>((static_cast<unsigned char>(a)<<8)|static_cast<unsigned char>(b)));
    AndroidEngine engine;assert(engine.Load(dir,m,2672));LexiconRegistry registry;registry.AddLexicon(std::make_shared<MozcSystemLexicon>(dir));AndroidExtras extras(root);
    std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> cv;
    size_t proposed=0,accepted=0;for(const auto* query:{L"ありがとうう",L"こんにちわ",L"おはようごさいます",L"きょうはいいてんき",L"とうきょう",L"ぎゅうたん"}){
        auto details=extras.CorrectionDetails(query);proposed+=details.size();for(const auto& r:details){assert(r.edits>0&&r.confidence>=0&&r.confidence<=1&&r.maxKeep>=0&&r.maxKeep<=1&&r.text!=query);std::cout<<cv.to_bytes(query)<<" -> "<<cv.to_bytes(r.text)<<" confidence="<<r.confidence<<" keep="<<r.maxKeep<<" branch="<<r.branch<<" twoAxis="<<r.twoAxis<<" soft="<<r.soft<<"\n";}
        auto out=android_typo::verify(query,details,[&](const auto& s){return engine.Convert(s,registry,{});});accepted+=out.size();for(const auto& s:out)std::cout<<"  verified: "<<cv.to_bytes(s)<<"\n";
        assert(out.size()<=5);assert(std::none_of(out.begin(),out.end(),[&](const auto& s){return s==query;}));
    }
    for(const auto* query:{L"ろくいん",L"はすわーと",L"あふり",L"ろくおん",L"かめら",L"てすと"}){
        auto base=engine.Convert(query,registry,{});assert(!base.candidates.empty());
        auto out=android_typo::rescue(query,base,[&](const auto& text){return engine.Convert(text,registry,{});});
        auto merged=android_typo::verifiedWithRescue(query,extras.CorrectionDetails(query),[&](const auto& text){return engine.Convert(text,registry,{});});
        assert(out.size()<=5&&merged.size()<=5);if(base.candidates.front().totalCost<8000)assert(out.empty());
        const std::wstring q=query;const std::wstring expected=q==L"ろくいん"?L"ログイン":q==L"はすわーと"?L"パスワード":q==L"あふり"?L"アプリ":L"";
        if(expected.empty())assert(out.empty());else {assert(std::find(out.begin(),out.end(),expected)!=out.end());assert(std::find(merged.begin(),merged.end(),expected)!=merged.end());}
        std::cout<<"Rescue: "<<cv.to_bytes(query)<<" base="<<base.candidates.front().totalCost<<" candidates=";for(const auto& s:out)std::cout<<cv.to_bytes(s)<<" ";std::cout<<" merged=";for(const auto& s:merged)std::cout<<cv.to_bytes(s)<<" ";std::cout<<"\n";
    }
    // Inputs from Android KanaTypoViterbiEndToEndTest.kt. Record observations, not parity assertions.
    for(const auto* query:{L"わたしのなまえはなかのてす",L"わたしのなまえはなかのです",L"えひてたいをつる",L"えびでたいをつる",L"こうえんていぬかはしつたいる",L"ありかたう",L"きょうのゆうはんはかれーをつくます",L"かれがくるまでまつ"}){
        auto details=extras.CorrectionDetails(query);auto base=engine.Convert(query,registry,{});auto out=android_typo::verifiedWithRescue(query,details,[&](const auto& text){return engine.Convert(text,registry,{});});assert(out.size()<=5);
        std::cout<<"Android comparison: "<<cv.to_bytes(query)<<" baseline="<<(base.candidates.empty()?"(none)":cv.to_bytes(base.candidates.front().surface))<<" readings=";
        for(const auto& r:details)std::cout<<cv.to_bytes(r.text)<<"(axis="<<r.twoAxis<<",soft="<<r.soft<<") ";std::cout<<" verified=";for(const auto& surface:out)std::cout<<cv.to_bytes(surface)<<" ";std::cout<<"\n";
    }
    assert(proposed>0);assert(accepted>0);std::cout<<"Proposed="<<proposed<<" accepted surfaces="<<accepted<<"\n";
}
