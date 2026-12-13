#include "DeferredRequestScope.h"
#include "DeferredCandidateOrder.h"
#include <cassert>
#include <thread>
#include <iostream>
int main(){auto id=DeferredRequestScope::NewId();DeferredRequestScope scope(id);auto t=scope.token;assert(t&&!t->load());std::thread worker([t]{DeferredRequestScope::workerToken=t;assert(!DeferredRequestScope::Cancelled());t->store(true);assert(DeferredRequestScope::Cancelled());DeferredRequestScope::workerToken.reset();assert(!DeferredRequestScope::Cancelled());});worker.join();assert(t->load());DeferredRequestScope next(DeferredRequestScope::NewId());assert(!next.token->load());
 ConversionCandidate a,b,c;BunsetsuConversion a1,a2,b1,b2,c1;a1.start=0;a1.length=2;a1.surface=L"甲";a2.start=2;a2.length=3;a2.surface=L"乙";b1=a1;b1.surface=L"A";b2=a2;b2.surface=L"B";c1.start=0;c1.length=5;c1.surface=L"whole";a.bunsetsu={a1,a2};b.bunsetsu={b1,b2};c.bunsetsu={c1};assert(DeferredSegmentOrder({b,c,a},0,2)==(std::vector<std::wstring>{L"A",L"甲"}));assert(DeferredSegmentOrder({b,c,a},2,5)==(std::vector<std::wstring>{L"B",L"乙"}));std::vector<std::wstring> candidates={L"甲",L"C",L"A"};assert(ReorderDeferredAlternatives(candidates,1,DeferredSegmentOrder({b,a},0,2)));assert(candidates==(std::vector<std::wstring>{L"A",L"C",L"甲"}));std::cout<<"Cancellation token isolation and multi-segment order checks passed\n";}
