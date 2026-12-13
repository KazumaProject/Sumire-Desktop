#include "AndroidNativeUtility.h"
#include <cassert>
#include <iostream>
#include <vector>
#include <string>
int main(){using S=std::wstring;using V=std::vector<S>;struct Case{S input;V expected;};
 const Case cases[]={
 {L"1250*1.13=",{L"1412.5",L"1250×1.13=1412.5"}},
 {L"411in",{L"10.4394m",L"1043.94cm",L"34.25ft"}},
 {L"32f",{L"0°C",L"273.15K"}},
 {L"5ft3in",{L"1.6002m",L"160.02cm",L"5.25ft",L"63in"}},
 {L"1h30min",{L"5400s",L"90min",L"1.5h",L"0.0625day"}},
 {L"1h30m",{L"5400s",L"90min",L"1.5h",L"0.0625day"}},
 {L"1m",{L"100cm",L"3.2808ft",L"39.37in"}},
 {L"3ft+6in>m",{L"1.0668m"}},{L"1m+2s",{}},{L"20°C+10°C",{}},
 {L"32°F",{L"0°C",L"273.15K"}},{L"華氏32度",{L"0°C",L"273.15K"}},{L"摂氏20度",{L"68°F",L"293.15K"}},
 {L"1m2>ft2",{L"10.764ft²"}},{L"1m^2>ft²",{L"10.764ft²"}},{L"1L>mL",{L"1000mL"}},{L"1KiB>B",{L"1024B"}},{L"1kB>B",{L"1000B"}},
 {L"1cup>mL",{L"200mL"}},{L"1galUS>mL",{L"3785.41mL"}},{L"１２３÷３＋２×２－３８＝",{L"7",L"123÷3+2×2-38=7"}},{L"1,200+34.5=",{L"1234.5",L"1,200+34.5=1234.5"}},
 {L"1/0=",{}},{L"sqrt(-1)=",{}},{L"log(0)=",{}},{L"(-1)^0.5=",{}},
 {L"x^2",{L"x²",L"x^{2}"}},{L"x_1",{L"x₁",L"x_{1}"}},{L"a^{12}",{L"a¹²",L"a^{12}"}},
 {L"100km",{L"100000m",L"10000000cm",L"328080ft",L"3937000in"}},
 {L"1+2=",{L"3",L"1+2=3"}},{L"2^3^2=",{L"512",L"2^3^2=512"}},{L"-2^2=",{L"-4",L"-2²=-4"}},
 {L"100+10%=",{L"110",L"100+10%=110"}},{L"sin(30)=",{L"0.5",L"sin(30)=0.5"}},{L"5!",{}},{L"=3+4",{L"7",L"7=3+4"}},
 {L"2m*3m",{}},{L"100km/2h",{}},{L"1寸",{L"0.030303m",L"3.0303cm",L"0.099419ft",L"1.193in"}},
 {L"5'3\"",{L"1.6002m",L"160.02cm",L"5.25ft",L"63in"}},{L"1e3m",{L"100000cm",L"3280.8ft",L"39370in"}},
 {L"20km/h",{L"5.55556m/s",L"12.427mph",L"10.799kn"}},{L"1MiB",{L"1048580B",L"1048.58kB",L"1.04858MB",L"0.00104858GB"}},
 {L"1秒",{L"0.0166667min",L"0.000277778h",L"0.0000115741day"}},{L"2+2",{}},{L"1.2m to cm",{L"120cm"}}
 };size_t i=0;for(const auto& c:cases){auto result=AndroidNativeUtilityCandidates(c.input);if(result!=c.expected){std::cerr<<"candidate mismatch at fixture "<<i<<"\n";return 1;}++i;}
 assert(AndroidNativeUtilityCandidates(S(200,L'(')).empty());assert(AndroidNativeUtilityCandidates(S(201,L'1')).empty());
 std::cout<<i<<" Android reference candidate-list comparisons + 2 bounds checks passed\n";
}
