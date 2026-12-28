#include "worker_gate.h"
WorkerGate captureGate;
using GX2ScanTarget=int;
using GX2SurfaceFormat=int;
using OSCalendarTime=SaveScreenshotMessage::Calendar;
constexpr int GX2_AA_MODE1X=0,GX2_SURFACE_DIM_TEXTURE_2D=1,GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8=26,GX2_SURFACE_FORMAT_SRGB_R8_G8_B8_A8=1050;
constexpr int GX2_INVALIDATE_MODE_COLOR_BUFFER=4, SCREENSHOT_STATE_REQUESTED=1, SCREENSHOT_STATE_SAVING=2;
struct Request { int state; int uploadPair; int64_t requestedMs; } gTakeScreenshotTV,gTakeScreenshotDRC;
struct Surface {
    uint32_t width=8,height=2,pitch=8,imageSize=64;
    uint32_t alignment=256; int use=0,tileMode=0,depth=1,mipLevels=1,aa=0,dim=1,format=26;
    void *image=nullptr;
};
struct GX2ColorBuffer { Surface surface; int viewNumSlices=1,viewMip=0,viewFirstSlice=0; };
int OSGetCoreId(){return 1;}
int GX2GetMainCoreId(){return 1;}
bool GX2GetDisplayListWriteStatus(){return false;}
int64_t submitted=20,retired=19;
int64_t GX2GetLastSubmittedTimeStamp(){return submitted;}
int64_t GX2GetRetiredTimeStamp(){return retired;}
void GX2Invalidate(int,void*,uint32_t){}
void DCInvalidateRange(void*,uint32_t){}
using GX2SurfaceUse=int;
constexpr int GX2_SURFACE_USE_COLOR_BUFFER=1,GX2_SURFACE_USE_TEXTURE=2,GX2_TILE_MODE_LINEAR_ALIGNED=1,GX2_INVALIDATE_MODE_CPU=1;
void GX2CalcSurfaceSizeAndAlignment(Surface *s){
    if(s->width>8){
        s->pitch=(s->width+63u)&~63u;
        s->imageSize=s->pitch*s->height*4;
    }
}
void GX2InitColorBufferRegs(GX2ColorBuffer*){}
void GX2CopySurface(Surface*,int,int,Surface *out,int,int){
    assert(out->image && ((uint32_t*)out->image)[0]==0xa5a5a5a5u);
}
std::deque<SaveScreenshotMessage*> delivered;
bool sendMessageToThread(SaveScreenshotMessage *m){delivered.push_back(m);return true;}
// ASYNC_CODE
void testAsync(){
    // Reset the preceding paired-upload fixture before exercising local-only saves.
    holdSD=failSD=false;
    RuntimeOptions::setMode(RuntimeOptions::On);
    submitted=20; retired=19;
    remove(RuntimeOptions::captureLog());
    captureGate.open();
    Discord::setEnabled(false);
    assert(!Discord::enabled());
    GX2ColorBuffer src{};
    auto submit=[&](int screen){
        auto &r=screen==1?gTakeScreenshotTV:gTakeScreenshotDRC;
        r={1,9,OSGetSystemTime()};
        assert(queueNano(&src,screen,26,{12,58,18,880}));
    };
    auto finish=[&](bool valid,const char *reason){
        assert(!delivered.empty());
        Frame frame{delivered.front()}; delivered.pop_front();
        assert(frame.prepare()==valid);
        if(!valid)assert(!strcmp(frame.m->timing.nanoDrop,reason));
        frame.finish();
    };
    NanoMetrics::reset();
    NanoMetrics::peak(NanoMetrics::swap,1010);
    NanoMetrics::peak(NanoMetrics::swap,1);
    assert(NanoMetrics::swap.load()==1010);
    NanoMetrics::reset();
    oom=true; NanoPool::prepareBoth(); oom=false;
    assert(!NanoPool::tv.ready && !NanoPool::pad.ready);
    submit(1); finish(false,"pool_empty");
    NanoPool::prepareBoth();
    const auto count=allocations;
    auto *tvPtr=NanoPool::tv.ready.load();
    unsigned ms=0;
    assert(!NanoPool::tv.take(4096,8192,ms));
    assert(!NanoPool::tv.take(NanoPool::tv.capacity+1,256,ms));
    assert(NanoPool::tv.ready.load()==tvPtr);
    submit(1); submit(2);
    assert(!NanoPool::tv.ready && !NanoPool::pad.ready && allocations==count);
    retired=20; pollNanoCapture(); assert(delivered.empty());
    submitted=21; pollNanoCapture(); assert(delivered.empty());
    memset(nanoSlots[0].held,'T',64);
    memset(nanoSlots[1].held,'G',64);
    submitted=22; retired=21; pollNanoCapture();
    finish(true,""); finish(true,"");
    assert(NanoPool::tv.ready==tvPtr && allocations==count);
    assert(*(uint32_t*)tvPtr==0xa5a5a5a5u);
    submit(1); ++submitted; retired=submitted; pollNanoCapture();
    finish(false,"unchanged_pixels");
    submit(2); auto *held=nanoSlots[1].held;
    for(int i=0;i<33;i++)pollNanoCapture();
    finish(false,"no_submission");
    assert(nanoSlots[1].held==held && NanoPool::pad.ready.load()!=held);
    submit(2); finish(false,"previous_pending");
    ++submitted; pollNanoCapture(); assert(nanoSlots[1].held==held);
    retired=submitted; pollNanoCapture(); assert(!nanoSlots[1].held);
    submit(1); ++submitted; nanoSlots[0].ticket.started-=501; pollNanoCapture();
    finish(false,"late_retirement"); assert(nanoSlots[0].held);
    retired=submitted; pollNanoCapture(); assert(!nanoSlots[0].held);
    submit(1); ++submitted; retired=submitted;
    NanoMetrics::peak(NanoMetrics::swap,1013);
    nanoSlots[0].ticket.started-=1013;
    pollNanoCapture();
    assert(!delivered.empty() && delivered.front()->timing.targetReached && delivered.front()->timing.swapMs==1013);
    finish(false,"late_retirement");
    assert(!nanoSlots[0].held);
    // Reproduce the Game Over transition. No render-side reallocation.
    const auto beforeTransition=allocations;
    for (unsigned w : {854u,1280u,854u}) {
        src.surface.width=w; src.surface.height=w==854?480:720;
        submit(2);
        assert(nanoSlots[1].held && nanoSlots[1].bytes>=w*src.surface.height*4);
        memset(nanoSlots[1].held,'G',nanoSlots[1].bytes);
        retired=++submitted; pollNanoCapture(); finish(true,"");
    }
    assert(allocations==beforeTransition);
    src.surface.width=1920; src.surface.height=1080;
    submit(2); finish(false,"layout");
    src.surface.aa=1; submit(1); finish(false,"unsupported_surface_or_context");
    assert(delivered.empty() && Discord::queue.items.empty());
    std::ifstream log(RuntimeOptions::captureLog()); std::string row; int n=0,success=0;
    while(getline(log,row)){ ++n; assert(row.find("upload=off")!=std::string::npos); success+=row.find("sd_ok=1")!=std::string::npos; }
    assert(n==13 && success==5);
    captureGate.close(); endNanoCapture();
    assert(!NanoPool::tv.ready && !NanoPool::pad.ready);
    Discord::setEnabled(false);
}
