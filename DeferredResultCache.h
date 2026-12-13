#pragma once
#include <mutex>
#include <optional>
#include <chrono>
#include <vector>
#include <utility>
// Single in-flight operation; one transient result. No disk storage or unbounded queue.
template<class Key,class Value> class DeferredResultCache {
    using Clock=std::chrono::steady_clock;
    std::mutex mutex_; bool busy_=false;
    std::optional<Key> key_; std::optional<Value> result_;
    Clock::time_point expires_{};
public:
    struct Lookup { bool launch=false; std::optional<Value> value; bool pending=false; };
    Lookup Poll(const Key& key,bool allowLaunch=true){
        std::lock_guard<std::mutex> lock(mutex_);
        if(result_&&Clock::now()>=expires_){result_.reset();key_.reset();}
        if(result_&&key_&&*key_==key){auto v=std::move(result_);result_.reset();key_.reset();return {false,std::move(v)};}
        if(busy_)return {false,{},key_&&*key_==key};
        if(!allowLaunch)return {};
        // Copy before claiming the slot so an allocation failure cannot strand it.
        key_=key;result_.reset();busy_=true;return {true,{}};
    }
    void Complete(Value value){std::lock_guard<std::mutex> lock(mutex_);try{result_=std::move(value);expires_=Clock::now()+std::chrono::seconds(20);}catch(...){result_.reset();key_.reset();}busy_=false;}
    void Abandon(){std::lock_guard<std::mutex> lock(mutex_);busy_=false;key_.reset();result_.reset();}
};
