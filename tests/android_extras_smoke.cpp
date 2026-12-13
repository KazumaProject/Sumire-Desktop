#include "AndroidExtras.h"
#include <cassert>
#include <iostream>
#include <locale>
#include <codecvt>
#include <algorithm>
int main(int argc,char** argv){AndroidExtras e(argc>1?argv[1]:"dictionaries");std::wstring_convert<std::codecvt_utf8_utf16<wchar_t>> cv;auto dump=[&](const char* name,const auto& xs){std::cout<<name<<":";for(size_t i=0;i<std::min<size_t>(6,xs.size());++i)std::cout<<" "<<cv.to_bytes(xs[i]);std::cout<<"\n";};auto a=e.Auxiliary(L"ねこ");dump("aux",a);assert(!a.empty());auto z=e.ZeroQuery(L"12");dump("zero query",z);assert(!z.empty());auto en=e.English(L"hell");dump("English",en);assert(!en.empty());for(auto s:{L"ありがとうう",L"こんにちわ",L"おはようごさいます",L"きょうはいいてんき"}){auto t=e.CorrectReadings(s);dump("typo",t);}std::cout<<"extras smoke passed\n";}
