#pragma once
#include <atomic>
#include <cstdint>
namespace NanoAdmission {
inline std::atomic<unsigned> jobs{0}, refused{0};
inline bool available(){
    if (!jobs.load(std::memory_order_acquire)) return true;
    refused.fetch_add(1,std::memory_order_relaxed);
    return false;
}
// Observe GamePad dimensions without retaining any pointers or querying GX2.
inline std::atomic<uint32_t> dimensions{0}, changes{0}, lastMs{0};
inline void observe(uint32_t w,uint32_t h,uint32_t now){
    if(!w || !h || w>65535 || h>65535) return;
    const uint32_t key=(w<<16)|h;
    if(dimensions.load(std::memory_order_relaxed)==key) return;
    const auto old=dimensions.exchange(key,std::memory_order_relaxed);
    if(old && old!=key){
        lastMs.store(now,std::memory_order_relaxed);
        changes.fetch_add(1,std::memory_order_relaxed);
    }
}
// No allocation, notification or file IO from repeated button presses.
struct Events {
    static constexpr unsigned limit=256;
    struct Row { std::atomic<uint32_t> at{0}, value{0}; };
    Row rows[limit]{};
    std::atomic<unsigned> used{0};
    void add(uint32_t t,uint32_t v){
        unsigned i=used.fetch_add(1,std::memory_order_relaxed);
        if(i>=limit) return;
        rows[i].at.store(t,std::memory_order_relaxed);
        rows[i].value.store(v,std::memory_order_release);
    }
    void reset(){
        used=0;
        for(auto &r:rows) r.value=0;
    }
};
inline Events presses,gaps;
enum Reason : uint32_t { accepted=1, saving=2, uploading=3 };
inline bool admit(bool busy,uint32_t now){
    auto reason=busy ? saving : (available()?accepted:uploading);
    presses.add(now,reason);
    return reason==accepted;
}
inline std::atomic<uint32_t> previous{0};
inline void swapAt(uint32_t now,uint32_t threshold=32){
    auto prev=previous.load(std::memory_order_relaxed);
    previous.store(now,std::memory_order_relaxed);
    auto delta=uint32_t(now-prev);
    if(prev && delta>=threshold && delta<60000) gaps.add(now,delta);
}
inline void beginSession(){
    presses.reset(); gaps.reset(); previous=0;
    refused=0; dimensions=0; changes=0; lastMs=0;
    // Only final release can retire a job.
}
}
