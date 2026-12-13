#include "AndroidDateCandidates.h"
#include <cassert>
#include <iostream>
int main(){std::tm t{};t.tm_year=126;t.tm_mon=9;t.tm_mday=4;t.tm_wday=0;
    using namespace android_date;
    assert(format(t)==(std::vector<std::wstring>{L"2026/10/04",L"10/4",L"10月4日(日)",L"令和8年10月4日",L"R8/10/04",L"日曜",L"日曜日"}));
    auto f=format(t,{"weekday_long","weekday_long","yyyy_mm_dd","bad"},{"m_d","m_month_d_day_weekday","reiwa_date","reiwa_short_date","weekday_short"});assert(f==(std::vector<std::wstring>{L"日曜日",L"2026/10/04"}));
    t.tm_mon=11;t.tm_mday=31;t.tm_hour=12;t.tm_isdst=-1;auto time=std::mktime(&t);assert(provide(L"あした",time).front()==L"2027/01/01");assert(provide(L"きのう",time).front()==L"2026/12/30");assert(provide(L"きょう",time).front()==L"2026/12/31");assert(provide(L"こんにちは",time).empty());
    assert(timeForms(14,5)==(std::vector<std::wstring>{L"14時5分",L"14:05",L"午後2時5分",L"2時5分",L"02:05"}));assert(timeForms(0,0).at(2)==L"午前12時0分");assert(timeForms(24,0).empty());assert(relativeYear(2026)==(std::vector<std::wstring>{L"2026年",L"午年",L"令和8年",L"R8"}));assert(era(2019)==(std::vector<std::wstring>{L"令和元年",L"平成31年"}));assert(era(1989)==(std::vector<std::wstring>{L"平成元年",L"昭和64年"}));assert(era(1867).empty());assert(other(L"２０１９ねん",t)==era(2019));assert(other(L"ことし",t)==relativeYear(2026));assert(other(L"らいねん",t)==relativeYear(2027));assert(other(L"きょねん",t)==relativeYear(2025));
    std::cout<<"Android daily-date formats, order, disabled formats and year boundary passed\n";
}
