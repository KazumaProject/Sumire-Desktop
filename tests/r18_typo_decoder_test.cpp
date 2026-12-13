#include "AndroidTypoDecoder.h"
#include <cassert>
#include <iostream>
using namespace android_typo;
constexpr size_t tags=std::size(kTypoTags);
size_t id(const wchar_t* s){for(size_t i=0;i<tags;++i)if(std::wstring_view(kTypoTags[i])==s)return i;assert(false);return 0;}
std::vector<float> clean(const std::wstring& s){std::vector<float> x((s.size()+1)*tags,-30);for(size_t i=0;i<=s.size();++i)x[i*tags]=0;return x;}
void row(std::vector<float>& x,size_t pos,std::initializer_list<std::pair<const wchar_t*,double>> p){std::fill_n(x.begin()+pos*tags,tags,-30);for(auto a:p)x[pos*tags+id(a.first)]=static_cast<float>(std::log(a.second));}
int main(){
 std::wstring q=L"えひてたいをつる";auto x=clean(q);row(x,2,{{L"$KEEP",.02},{L"$REPLACE_び",.50},{L"$REPLACE_ぴ",.48}});auto d=decodeV4(q,x,true);assert(d.size()>=2&&d[0].twoAxis&&!d[0].branch&&d[0].text==L"えびてたいをつる");assert(std::any_of(d.begin(),d.end(),[](auto r){return r.branch&&r.twoAxis&&r.text==L"えぴてたいをつる"&&r.confidence<.49;}));
 auto a=d[0];assert(accept(q,a,10000,9700));a.branch=true;a.twoAxis=false;assert(!accept(q,a,10000,9700));
 x=clean(q);row(x,2,{{L"$KEEP",.34},{L"$REPLACE_び",.31},{L"$REPLACE_ぴ",.18},{L"$REPLACE_ひ",.17}});row(x,3,{{L"$KEEP",.34},{L"$REPLACE_で",.31},{L"$REPLACE_だ",.18},{L"$REPLACE_て",.17}});d=decodeV4(q,x,true);auto s=std::find_if(d.begin(),d.end(),[](auto r){return r.soft&&r.text==L"えびでたいをつる";});assert(s!=d.end());assert(accept(q,*s,12000,9500));assert(!accept(q,*s,12000,9500,11000));auto edge=*s;edge.trailing=true;assert(!accept(q,edge,20000,1000));
 x=clean(q);row(x,q.size(),{{L"$KEEP",.02},{L"$DELETE",.98}});assert(decodeV4(q,x,true).empty());x[0]=std::numeric_limits<float>::quiet_NaN();assert(decodeV4(q,x,true).empty());assert(decodeV4(q,{},true).empty());
 std::cout<<"R18 two-axis, alternate tag confidence, soft rescue baseline and trailing protection passed\n";
}
