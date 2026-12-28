#pragma once
#include <atomic>
#include <cstdint>
#include <cstring>

namespace NanoPool {
// Exactly one ready slot per screen. The filesystem worker is the only producer.
// A timed-out copy may keep a separate, quarantined allocation.
struct Buffer {
    std::atomic<void *> ready{nullptr};
    uint32_t capacity;
    std::atomic<unsigned> preparationMs{0};
    explicit Buffer(uint32_t n):capacity(n){}
    void prepare(void *returned=nullptr) {
        if (ready.load(std::memory_order_acquire)) {
            if (returned) MEMFreeToMappedMemory(returned);
            return;
        }
        const auto start=OSGetSystemTime();
        auto *p=returned ? returned : MEMAllocFromMappedMemoryForGX2Ex(capacity,4096);
        if (!p) return;
        // Limit each fill/flush to 64 KiB, yielding periodically on the low-priority worker.
        for (uint32_t off=0;off<capacity;off+=65536u) {
            auto *block=static_cast<uint8_t *>(p)+off;
            std::memset(block,0xa5,65536);
            DCFlushRange(block,65536);
            if ((off & 0x7ffffu)==0x70000u) OSSleepTicks(OSMillisecondsToTicks(1));
        }
        preparationMs=unsigned(OSTicksToMilliseconds(OSGetSystemTime()-start));
        ready.store(p,std::memory_order_release);
    }
    void *take(uint32_t bytes,uint32_t alignment,unsigned &ms) {
        if (!bytes || bytes>capacity || !alignment || 4096u%alignment!=0) return nullptr;
        auto *p=ready.exchange(nullptr,std::memory_order_acq_rel);
        if(p) ms=preparationMs.load();
        return p;
    }
    void clear(){ if(auto *p=ready.exchange(nullptr)) MEMFreeToMappedMemory(p); }
};
inline Buffer tv{4u*1024*1024}, pad{4u*1024*1024};
inline Buffer &get(bool isTV){return isTV?tv:pad;}
inline void prepareBoth(){ tv.prepare(); pad.prepare(); }
inline void releaseBoth(){ tv.clear(); pad.clear(); }
}
