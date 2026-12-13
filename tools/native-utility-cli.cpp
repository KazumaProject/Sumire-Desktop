#include "AndroidNativeUtility.h"
#include <iostream>
#include <locale>
#include <codecvt>
int main(){std::wstring_convert<std::codecvt_utf8<wchar_t>> c;std::string s;while(std::getline(std::cin,s)){auto out=AndroidNativeUtilityCandidates(c.from_bytes(s));for(size_t i=0;i<out.size();++i){if(i)std::cout<<'\t';std::cout<<c.to_bytes(out[i]);}std::cout<<'\n';}}
