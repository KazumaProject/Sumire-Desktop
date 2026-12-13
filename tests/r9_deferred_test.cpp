#include "DeferredResultCache.h"
#include "DeferredRequestScope.h"
#include "DeferredCandidateOrder.h"
#include "ZenzProtocol.h"
#include <cassert>
#include <string>
#include <vector>
#include <iostream>
#include <thread>
#include <cstddef>
int main(){
 using Key=std::pair<std::uint64_t,std::wstring>;DeferredResultCache<Key,std::vector<int>> cache;
 auto a=DeferredRequestScope::NewId(),b=DeferredRequestScope::NewId();assert(a!=b);
 assert(cache.Poll({a,L"same"}).launch);assert(cache.Poll({a,L"same"},false).pending);assert(!cache.Poll({b,L"same"},false).pending);
 cache.Complete({7});assert(!cache.Poll({b,L"same"},false).value);auto r=cache.Poll({a,L"same"},false);assert(r.value&&*r.value==std::vector<int>{7});assert(!cache.Poll({a,L"same"},false).launch);assert(cache.Poll({b,L"same"}).launch);cache.Abandon();
 {DeferredRequestScope x(a);assert(DeferredRequestScope::current==&x);{DeferredRequestScope y(b,true);assert(DeferredRequestScope::current==&y&&y.pollOnly);std::thread t([]{assert(!DeferredRequestScope::current);});t.join();}assert(DeferredRequestScope::current==&x);}assert(!DeferredRequestScope::current);
 std::vector<std::wstring> v={L"a",L"b",L"c",L"d"};assert(ReorderDeferredAlternatives(v,1,{L"d",L"b",L"c",L"x"}));assert(v==(std::vector<std::wstring>{L"d",L"b",L"c",L"a"}));assert(!ReorderDeferredAlternatives(v,9,{L"b"}));
 static_assert(sizeof(ZenzProtocol::RequestHeader)==32);static_assert(offsetof(ZenzProtocol::RequestHeader,rightContextChars)==16);static_assert(offsetof(ZenzProtocol::RequestHeader,timeoutMs)==28);static_assert(ZenzProtocol::kVersion==4);
 std::cout<<"Generation isolation, poll-only, selection preservation, Zenz v4 layout checks passed\n";
}
