#pragma once
#ifdef _WIN32
#include "DeferredResultCache.h"
#include "DeferredRequestScope.h"
#include <Windows.h>
#include <memory>
#include <functional>
// Execute helpers outside the TSF edit session. A DLL reference is held until the callback returns.
template<class Key,class Value> class WindowsDeferredResult {
    using Cache=DeferredResultCache<std::pair<std::uint64_t,Key>,Value>;
    std::shared_ptr<Cache> cache_=std::make_shared<Cache>();
    std::mutex gate_;
    std::weak_ptr<std::atomic<bool>> previous_;
    struct Task{std::shared_ptr<Cache> cache;std::function<Value()> work;HMODULE module;DeferredRequestScope::Token token;};
    static void CALLBACK Run(PTP_CALLBACK_INSTANCE instance,void* context) noexcept {
        std::unique_ptr<Task> task(static_cast<Task*>(context));
        FreeLibraryWhenCallbackReturns(instance,task->module);
        DeferredRequestScope::workerToken=task->token;
        try {if(DeferredRequestScope::Cancelled())task->cache->Abandon();else {auto value=task->work();if(DeferredRequestScope::Cancelled())task->cache->Abandon();else task->cache->Complete(std::move(value));}}catch(...){task->cache->Abandon();}
        DeferredRequestScope::workerToken.reset();
    }
public:
    Value Poll(const Key& key,std::function<Value()> work){
        auto* scope=DeferredRequestScope::current;
        std::lock_guard<std::mutex> guard(gate_);
        if(scope && scope->token->load())return {};
        if(auto prior=previous_.lock();prior && prior->load()){
            cache_=std::make_shared<Cache>();
            previous_.reset();
        }
        auto found=cache_->Poll({scope?scope->id:0,key},!scope||!scope->pollOnly);
        if(found.value)return std::move(*found.value);
        if(!found.launch){if(scope&&found.pending)scope->pending=true;return {};}
        if(scope)previous_=scope->token;
        HMODULE module=nullptr;
        if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(&Run),&module)){cache_->Abandon();return {};}
        std::unique_ptr<Task> task;
        try{task=std::make_unique<Task>(Task{cache_,std::move(work),module,scope?scope->token:DeferredRequestScope::Token{}});}catch(...){cache_->Abandon();FreeLibrary(module);return {};}
        Task* raw=task.release();if(!TrySubmitThreadpoolCallback(&Run,raw,nullptr)){task.reset(raw);cache_->Abandon();FreeLibrary(module);}
        else if(scope)scope->pending=true;
        return {};
    }
};
#endif
