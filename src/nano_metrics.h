#pragma once
#include <atomic>
#include <cstdint>
namespace NanoMetrics {
inline std::atomic<unsigned> swap{0},scan{0},gap{0};
inline std::atomic<uint32_t> lastExit{0};
inline uint32_t now(){return uint32_t(OSTicksToMilliseconds(OSGetSystemTime()));}
inline void reset(){ swap=0; scan=0; gap=0; lastExit=0; }
inline void peak(std::atomic<unsigned> &value,unsigned ms){
    auto old=value.load(std::memory_order_relaxed);
    while(old<ms && !value.compare_exchange_weak(old,ms,std::memory_order_relaxed)){}
}
inline void enter(uint32_t t){ auto last=lastExit.exchange(0); if(last && t-last<60000) peak(gap,t-last); }
inline void leave(){lastExit.store(now());}
}
