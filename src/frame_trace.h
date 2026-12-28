#pragma once
#include <atomic>
#include "capture_timing.h"
#include <cstdint>

namespace FrameTrace {
// One writer (GX2 swap thread). The upload worker reads a bounded history.
// Use low 32 bits of monotonic milliseconds, including across wrap.
constexpr uint32_t capacity = 2048;
inline std::atomic<uint32_t> ticks[capacity]{};
inline std::atomic<uint32_t> head{0};
inline void record(uint32_t now) {
    const auto i = head.load(std::memory_order_relaxed);
    ticks[i % capacity].store(now, std::memory_order_relaxed);
    head.store(i+1, std::memory_order_release);
}
struct Window {
    uint32_t samples=0, peak=0, at=0, over25=0;
    void add(uint32_t gap, uint32_t offset) {
        ++samples;
        if (gap > peak) { peak=gap; at=offset; }
        if (gap > 25) ++over25;
    }
};
struct Trace { Window before, during, after, converting, withWrite, withoutWrite; };
inline Trace read(uint32_t request, uint32_t finish, uint32_t until, const Discord::CaptureTiming *t=nullptr) {
    uint32_t cursor = 0;
    Trace r{};
    const auto end = head.load(std::memory_order_acquire);
    if (end < 2) return r;
    auto previous = ticks[(end>capacity ? end-capacity : 0)%capacity].load();
    for (uint32_t n = end>capacity ? capacity-1 : end-1; n; --n) {
        const auto stamp=ticks[(end-n)%capacity].load();
        const uint32_t gap=stamp-previous;
        previous=stamp;
        if (gap>60000) continue;
        if (request-stamp>0 && request-stamp<=2000) r.before.add(gap,0);
        else if (stamp-request<=until-request) {
            r.during.add(gap,stamp-request);
            // Count intervals wholly within the pixel loop, on the upload
            // worker. Leave the GX2 hook unchanged.
            if (t && t->convertEnd > t->convertBegin) {
                const auto stop = stamp-request;
                if (stop >= gap && stop-gap >= uint32_t(t->convertBegin-t->request)
                    && stop <= uint32_t(t->convertEnd-t->request))
                    r.converting.add(gap,stop);
            }
            // Compare gaps entirely within this screen's PNG stream. A gap
            // can include both scheduling and I/O. Overlap is not causation.
            if (t && t->pngBytes && t->writes <= t->maxSpans) {
                const uint32_t stop = stamp-request;
                if (stop >= gap && stop-gap >= uint32_t(t->buffered-t->request)
                    && stop <= uint32_t(t->encoded-t->request-t->flushMs)) {
                    while (cursor<t->writes && t->spans[cursor].end <= stop-gap) ++cursor;
                    const bool overlap = cursor<t->writes && t->spans[cursor].start < stop;
                    (overlap ? r.withWrite : r.withoutWrite).add(gap,stop);
                }
            }
            if (stamp-finish<=until-finish) r.after.add(gap,stamp-finish);
        }
    }
    return r;
}
}
