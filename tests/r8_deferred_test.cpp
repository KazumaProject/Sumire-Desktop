#include "DeferredResultCache.h"
#include <string>
#include <vector>
#include <thread>
#include <atomic>
#include <stdexcept>
#include <iostream>
static void ck(bool c,const char*m){if(!c)throw std::runtime_error(m);}
int main(){DeferredResultCache<std::wstring,std::vector<int>> c;
 ck(c.Poll(L"a").launch,"first request not started");ck(!c.Poll(L"a").launch&&!c.Poll(L"b").launch,"extra job while busy");c.Complete({1,2});auto r=c.Poll(L"a");ck(!r.launch&&r.value&&r.value->size()==2,"result missing");ck(c.Poll(L"a").launch,"result not consumed");c.Complete({3});auto b=c.Poll(L"b");ck(b.launch&&!b.value,"old result reused for another key");c.Abandon();
 std::atomic<int> started{0};std::vector<std::thread> workers;for(int i=0;i<16;++i)workers.emplace_back([&]{if(c.Poll(L"concurrent").launch)++started;});for(auto& t:workers)t.join();ck(started==1,"concurrent requests scheduled multiple jobs");c.Abandon();ck(c.Poll(L"retry").launch,"abandon did not release slot");c.Complete({});auto empty=c.Poll(L"retry");ck(empty.value&&empty.value->empty()&&!empty.launch,"empty completion lost");std::cout<<"R8 deferred queue checks passed\n";}
