#pragma once
#include <atomic>
#include <cstdint>
namespace CaveTrace {
struct Display {
    std::atomic<unsigned> copies{0},marks{0},expired{0};
    std::atomic<uint32_t> width{0},height{0},format{0},aa{0};
    void reset(){copies=0;marks=0;expired=0;width=0;height=0;format=0;aa=0;}
    template<class Surface> void see(const Surface &s){
        if(!copies.load(std::memory_order_relaxed)){
            width=s.width; height=s.height; format=uint32_t(s.format); aa=uint32_t(s.aa);
        }
        copies.fetch_add(1,std::memory_order_relaxed);
    }
    // Cancel only a request that has not submitted GPU work.
    template<class Request,class State>
    void expire(Request &r,State pending,State ready,uint32_t t){
        if(r.state.load()!=pending) return;
        auto age=uint32_t(t-uint32_t(r.requestedMs));
        if(age>=500 && age<0x80000000u && r.state.compare_exchange_strong(pending,ready))
            ++expired;
    }
};
inline Display tv,pad;
}
