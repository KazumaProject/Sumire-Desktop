#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <utility>
// Scoped on the TSF apartment thread. No document pointers are retained by workers.
struct DeferredRequestScope {
    inline static std::atomic<std::uint64_t> sequence{0};
    inline static thread_local DeferredRequestScope* current=nullptr;
    static std::uint64_t NewId() noexcept { return sequence.fetch_add(1,std::memory_order_relaxed)+1; }
    using Token=std::shared_ptr<std::atomic<bool>>;
    inline static thread_local Token workerToken;
    static bool Cancelled() noexcept {return workerToken&&workerToken->load(std::memory_order_relaxed);}
    const std::uint64_t id;
    Token token;
    const bool pollOnly;
    bool pending=false;
    DeferredRequestScope* const previous;
    explicit DeferredRequestScope(std::uint64_t i,bool poll=false,Token t={}):id(i),token(t?std::move(t):std::make_shared<std::atomic<bool>>(false)),pollOnly(poll),previous(current){current=this;}
    ~DeferredRequestScope(){current=previous;}
    DeferredRequestScope(const DeferredRequestScope&)=delete;
    DeferredRequestScope& operator=(const DeferredRequestScope&)=delete;
};
