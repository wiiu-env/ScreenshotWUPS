#pragma once
#include "worker_gate.h"
#include <atomic>
#include <cstdint>
#include <cstdio>

// Fixed storage. Hooks never allocate, perform I/O or wait for the original
// routine to return while holding a lease. Only the report reader drains.
namespace NanoLife {
constexpr unsigned limit=128;
constexpr uint32_t unset=UINT32_MAX;
struct Call {
    uint32_t begin, end;
    bool init;
    const void *thread;
    int result;
};
struct Ticket { unsigned id=limit, epoch=0; };
inline WorkerGate gate;
inline std::atomic<bool> armed{false};
inline Call rows[limit]{};
// Publish only completed cleanup calls. Any later entry invalidates the token.
inline std::atomic<unsigned> completedFinish{0};
inline std::atomic<unsigned> count{0}, epoch{0};
inline std::atomic<const void*> render{nullptr}, diagnostic{nullptr};
inline const void *startup=nullptr;
inline uint32_t origin=0;
inline void open(uint32_t start,const void *thread) {
    origin=start;
    startup=thread;
    render=nullptr;
    diagnostic=nullptr;
    completedFinish=0;
    count=0;
    ++epoch;
    gate.open();
    armed.store(true);
}
inline void stop(){ armed.store(false); gate.close(); }
inline void firstSwap(const void *thread) {
    const void *empty=nullptr;
    render.compare_exchange_strong(empty,thread);
}
inline Ticket enter(bool init,const void *thread,uint32_t t) {
    WorkerGate::Lease lease(gate);
    if(!lease) return {};
    const unsigned id=count.fetch_add(1);
    if(id>=limit) return {};
    rows[id]={t-origin,unset,init,thread,0};
    return {id,epoch.load()};
}
inline void leave(Ticket ticket,uint32_t t,int result) {
    if(ticket.id>=limit) return;
    WorkerGate::Lease lease(gate);
    if(lease && ticket.epoch==epoch.load()) {
        rows[ticket.id].result=result;
        rows[ticket.id].end=t-origin;
        if(!rows[ticket.id].init) completedFinish.store(ticket.id+1);
    }
}
inline unsigned cleanupToken() {
    const unsigned token=completedFinish.load();
    return armed.load() && token && count.load()==token ? token : 0;
}
inline bool report(FILE *f,long long y,uint32_t exitMs) {
    const auto n=count.load();
    const unsigned kept=n<limit?n:limit;
    if(std::fprintf(f,"lifecycle=071 calls=%u retained=%u dropped=%u exit_ms=%u\n",
                    n,kept,n-kept,unsigned(exitMs-origin))<0) return false;
    for(unsigned i=0;i<kept;++i) {
        const auto &c=rows[i];
        unsigned tag=0;
        while(tag<i && rows[tag].thread!=c.thread) ++tag;
        char relative[32]="missing";
        if(y>=0) std::snprintf(relative,sizeof(relative),"%lld",(long long)c.begin-y);
        // This may be an unspecified register value. Only log small numbers.
        char result[32]="missing";
        if(c.end!=unset) {
            if(c.result>=-4096 && c.result<=4096) std::snprintf(result,sizeof(result),"%d",c.result);
            else std::snprintf(result,sizeof(result),"other");
        }
        if(std::fprintf(f,"socket_call=%u op=%s since_hook_ms=%u from_y_ms=%s end_ms=%lld thread_tag=%u on_probe=%d on_startup=%d on_first_swap=%d observed_result=%s\n",
                       i,c.init?"init":"finish",unsigned(c.begin),relative,
                       c.end==unset?-1LL:(long long)c.end,tag,
                       int(c.thread && c.thread==diagnostic.load()),int(c.thread && c.thread==startup),
                       int(c.thread && c.thread==render.load()),result)<0) return false;
    }
    return true;
}
}
