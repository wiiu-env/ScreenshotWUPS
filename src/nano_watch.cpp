#include "nano_admission.h"
#include "cave_trace.h"
#include "nano_lifecycle.h"
#include "nano_startup.h"
#include "nano_watch.h"
#include "runtime_options.h"
#include <atomic>
#include <cstdio>
#ifndef NANO_HOST_TEST
#include <coreinit/thread.h>
#include <coreinit/time.h>
#endif

namespace NanoWatch {
namespace {
// Only application callbacks read or update this session timestamp.
int64_t sessionStart=0;
bool recording=false;
std::atomic<bool> stopping{true};
int64_t now(){ return OSTicksToMilliseconds(OSGetSystemTime()); }

bool writeReport(int64_t startMs,uint32_t exitMs) {
    auto *f=std::fopen(RuntimeOptions::captureLog(),"a");
    if (!f) return false;
    bool ok=std::fprintf(f,"net_begin=%s start_ms=%lld title_id=%016llX\n",
        "071",(long long)startMs,(unsigned long long)RuntimeOptions::titleId)>0;
    const auto startOffset=uint32_t(startMs)-NanoStartup::origin.load();
    const auto player=NanoStartup::offset(NanoStartup::player);
    if(ok) ok=std::fprintf(f,"startup=%s hook_ms=%lld recorder_ms=%u first_tv_ms=%lld first_pad_ms=%lld first_swap_ms=%lld player_y_ms=%lld\n",
        "071",(long long)startMs-startOffset,unsigned(startOffset),NanoStartup::offset(NanoStartup::tv),
        NanoStartup::offset(NanoStartup::pad),NanoStartup::offset(NanoStartup::swap),player)>0;
    const auto size=NanoAdmission::dimensions.load();
    const auto count=NanoAdmission::changes.load();
    if(ok) ok=std::fprintf(f,"admission=%s upload_busy=%u active_jobs=%u pad_changes=%u last_pad_change_ms=%lld pad_width=%u pad_height=%u\n",
        "071",NanoAdmission::refused.load(),NanoAdmission::jobs.load(),unsigned(count),
        count ? (long long)uint32_t(NanoAdmission::lastMs.load()-NanoStartup::origin.load()) : -1LL,
        unsigned(size>>16),unsigned(size&65535))>0;
    auto emit=[&](const NanoAdmission::Events &events, bool input){
        const auto n=events.used.load();
        const auto cap=NanoAdmission::Events::limit;
        if(ok) ok=std::fprintf(f,"trace=%s count=%u overflow=%u\n",input?"press":"gap",n,n>cap?n-cap:0u)>0;
        for(unsigned i=0;ok && i<n && i<cap;++i){
            auto v=events.rows[i].value.load(std::memory_order_acquire);
            if(!v) continue;
            auto ms=unsigned(events.rows[i].at.load()-NanoStartup::origin.load());
            if(input) ok=std::fprintf(f,"press_ms=%u decision=%s\n",ms,
                v==NanoAdmission::saving?"save_busy":v==NanoAdmission::uploading?"upload_busy":"admitted")>0;
            else ok=std::fprintf(f,"gap_end_ms=%u gap_ms=%u\n",ms,unsigned(v))>0;
        }
    };
    emit(NanoAdmission::presses,true);
    emit(NanoAdmission::gaps,false);
    if(RuntimeOptions::isCaveTitle()){
        auto display=[&](const char *name,const CaveTrace::Display &d){
            if(ok) ok=std::fprintf(f,"display=%s copies=%u marks=%u expired=%u first_width=%u first_height=%u format=%u aa=%u socket_recovery=off\n",
                name,d.copies.load(),d.marks.load(),d.expired.load(),unsigned(d.width.load()),unsigned(d.height.load()),unsigned(d.format.load()),unsigned(d.aa.load()))>0;
        };
        display("TV",CaveTrace::tv); display("GamePad",CaveTrace::pad);
    } else if(ok) ok=NanoLife::report(f,player,exitMs);
    if(ok) ok=std::fprintf(f,"net_end=%s start_ms=%lld duration_ms=%lld\n",
        "071",(long long)startMs,(long long)(now()-startMs))>0;
    return std::fclose(f)==0 && ok;
}
}

bool start() {
    if(recording || !RuntimeOptions::asyncCapture()) return false;
    // Busy checks and display expiry must work even with logging disabled.
    NanoAdmission::beginSession();
    CaveTrace::tv.reset(); CaveTrace::pad.reset();
    sessionStart=now();
    recording=true;
    stopping.store(false);
    return true;
}
static uint32_t stopMs=0;
void requestStop(){ if(!stopping.exchange(true)) stopMs=uint32_t(now()); }
bool finish() {
    if(!recording) return true;
    requestStop();
    // Called only after the SD producer has joined, so capture rows never interleave.
    bool ok=!RuntimeOptions::logging() || writeReport(sessionStart,stopMs);
    recording=false;
    return ok;
}
}
