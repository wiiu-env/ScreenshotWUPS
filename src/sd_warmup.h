#pragma once
#include "frame_trace.h"
#include "runtime_options.h"
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>

namespace SDWarmup {
constexpr uint32_t command=0x5741524d;
struct Schedule {
    enum Phase : uint32_t { Idle, Armed, Waiting, Queued, Running };
    std::atomic<uint32_t> phase{Idle};
    std::atomic<uint32_t> first{0}, delay{0};
    void arm(unsigned seconds) {
        delay.store(seconds * 1000u);
        phase.store(seconds ? Armed : Idle);
    }
    void cancel() { phase.store(Idle); }
    // Only the swap hook schedules. No timers, sleeps or file access here.
    bool due(uint32_t now) {
        uint32_t p=phase.load(std::memory_order_relaxed);
        if (p==Armed) {
            first.store(now);
            phase.compare_exchange_strong(p,Waiting);
        } else if (p==Waiting && now-first.load()>=delay.load()) {
            return phase.compare_exchange_strong(p,Queued);
        }
        return false;
    }
    bool claim() {
        uint32_t p=Queued;
        return phase.compare_exchange_strong(p,Running);
    }
};
inline Schedule pending;
struct Result {
    int64_t start=0, opened=0, written=0, flushed=0, closed=0, end=0;
    int error=0, cleanup=0;
    size_t bytes=0;
    bool ok() const { return !error && !cleanup && bytes==4096; }
};
template<class Clock>
Result probe(const char *path, Clock now) {
    Result r;
    r.start=now();
    const int fd=::open(path,O_WRONLY|O_CREAT|O_EXCL,0600);
    if (fd<0) {
        r.error=errno ? errno : EIO;
        r.opened=r.written=r.flushed=r.closed=r.end=now();
        return r;
    }
    FILE *file=::fdopen(fd,"wb");
    if (!file) {
        r.error=errno ? errno : EIO;
        r.opened=r.written=r.flushed=now();
        ::close(fd);
    } else {
        r.opened=now();
        alignas(64) unsigned char data[4096]{};
        r.bytes=std::fwrite(data,1,sizeof(data),file);
        if (r.bytes!=sizeof(data)) r.error=errno ? errno : EIO;
        r.written=now();
        if (std::fflush(file) && !r.error) r.error=errno ? errno : EIO;
        r.flushed=now();
        if (std::fclose(file) && !r.error) r.error=errno ? errno : EIO;
    }
    r.closed=now();
    if (::unlink(path)) r.cleanup=errno ? errno : EIO;
    r.end=now();
    return r;
}
inline void report(FILE *f, const Result &r, uint32_t first, uint32_t delay) {
    const auto t=FrameTrace::read(uint32_t(r.start),uint32_t(r.end),uint32_t(r.end));
    // A stall may still be in progress at close, before the next recorded swap.
    const auto head=FrameTrace::head.load(std::memory_order_acquire);
    const auto tail=head ? int32_t(uint32_t(r.end)-FrameTrace::ticks[(head-1)%FrameTrace::capacity].load()) : 0;
    std::fprintf(f,"event=sd_warmup build=071 ok=%d error=%d cleanup_errno=%d bytes=%u delay_ms=%u start_ms=%u "
                   "open_ms=%u write_ms=%u flush_ms=%u close_ms=%u unlink_ms=%u total_ms=%u "
                   "base_n=%u base_peak_ms=%u base_over25=%u swaps=%u peak_ms=%u over25=%u last_swap_age_ms=%u title_id=%016llX game=%s\n",
        int(r.ok()),r.error,r.cleanup,unsigned(r.bytes),unsigned(delay),unsigned(uint32_t(r.start)-first),
        unsigned(r.opened-r.start),unsigned(r.written-r.opened),unsigned(r.flushed-r.written),
        unsigned(r.closed-r.flushed),unsigned(r.end-r.closed),unsigned(r.end-r.start),
        unsigned(t.before.samples),unsigned(t.before.peak),unsigned(t.before.over25),
        unsigned(t.during.samples),unsigned(t.during.peak),unsigned(t.during.over25),unsigned(tail>0 ? tail : 0),
        (unsigned long long)RuntimeOptions::titleId,RuntimeOptions::game.c_str());
}
template<class Clock>
void run(Clock now, const char *directory) {
    if (!pending.claim()) return;
    char path[192];
    std::snprintf(path,sizeof(path),"%swarmup-%08x.tmp",directory,unsigned(now()));
    const auto result=probe(path,now);
    pending.cancel();
    if (RuntimeOptions::logging()) {
        std::snprintf(path,sizeof(path),"%sdebug-v04.log",directory);
        if (auto *f=std::fopen(RuntimeOptions::isNanoTitle() ? RuntimeOptions::nanoPath : path,"a")) {
            report(f,result,pending.first.load(),pending.delay.load());
            std::fclose(f);
        }
    }
}
}
