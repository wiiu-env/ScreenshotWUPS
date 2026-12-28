#define NANO_HOST_TEST
#include "sd_warmup.h"
#include "nano_async.h"
#include "discord.h"
#include "runtime_options.h"
#include "direct.h"
#include "frame_trace.h"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstring>
#include <deque>
#include <fstream>
#include <mutex>
#include <thread>
#include <vector>

struct OSThread {};
struct OSMessage { void *message{}; unsigned args[3]{}; };
struct OSMessageQueue { std::mutex lock; std::deque<OSMessage> items; };
constexpr int OS_MESSAGE_FLAGS_NONE=0, OS_MESSAGE_FLAGS_BLOCKING=1;
constexpr int FS_IO_QUEUE_COMMAND_STOP=1, FS_IO_QUEUE_COMMAND_PROCESS_FS_COMMAND=2;
struct FSIOThreadData { OSMessageQueue queue; };
static std::atomic<int> reject{0};
bool OSSendMessage(OSMessageQueue *q,OSMessage *m,int flags){
    std::lock_guard guard(q->lock);
    if(!flags && reject.load()>0){--reject;return false;}
    q->items.push_back(*m);
    return true;
}
bool OSReceiveMessage(OSMessageQueue *q,OSMessage *m,int flags){
    for(;;){
        {
            std::lock_guard guard(q->lock);
            if(!q->items.empty()){ *m=q->items.front(); q->items.pop_front(); return true; }
        }
        if(!flags)return false;
        std::this_thread::yield();
    }
}
int64_t OSGetSystemTime(){
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}
#define OSTicksToMilliseconds(x) (x)
#define OSMillisecondsToTicks(x) (x)
void OSSleepTicks(int){std::this_thread::sleep_for(std::chrono::milliseconds(1));}
#define DEBUG_FUNCTION_LINE_ERR(...) assert(false)
struct NMColor {int a,b,c,d;};
static std::atomic<int> greens{0},reds{0},saveErrors{0},saved{0},released{0};
template<class... T> void NotificationModule_AddInfoNotificationEx(T...){++greens;}
void NotificationModule_AddInfoNotification(const char*){}
void NotificationModule_AddErrorNotification(const char*){++reds;}
static std::string sent;
static bool netFail=false, dnsFail=false;
static int socketChecks=0,closedChecks=0;
namespace Discord {
PairConnection::~PairConnection()=default;
void PairConnection::clear(){}
int upload(const Endpoint&,FILE *f,const char *ext,bool tv,const std::atomic<bool>&,
    int64_t(*)(),const char*,PairConnection*,bool,Metrics*,const char *data,long length){
    assert(!f && !strcmp(ext,"jpg") && length==1 && *data==(tv?'T':'G'));
    sent+=*data;
    return dnsFail ? DNS : netFail ? 503:200;
}
}
#include "nano_log.h"
#include "nano_lifecycle.h"
#include <sys/socket.h>
#include <cerrno>
static int recoveryMode=0,initCalls=0,preChecks=0,preCloses=0;
static void socket_lib_init(){++initCalls;}
static int mockSocket(int af,int type,int protocol){
    if(recoveryMode) {
        ++preChecks;
        if(recoveryMode==2 || (recoveryMode==1 && initCalls)) return 321;
        if(recoveryMode==5) NanoLife::enter(true,nullptr,30);
        errno=recoveryMode==3 ? EMFILE : EBUSY;
        return -1;
    }
    assert(dnsFail && af==AF_INET && type==SOCK_STREAM && protocol==0);
    if(++socketChecks%2){errno=EBUSY;return -1;}
    return 123;
}
static int mockClose(int fd){if(fd==321){++preCloses;return 0;}assert(fd==123);++closedChecks;return 0;}
static int mockNative(){return recoveryMode==4 ? 41 : 43;}
#define socket mockSocket
#define close mockClose
#define RPLWRAP(fn) mockNative
// BODY_UPLOAD
#undef socket
#undef close
#undef RPLWRAP

constexpr int GX2_SCAN_TARGET_TV=1,IMAGE_OUTPUT_FORMAT_PNG=1,COLOR_RED=0;
struct SaveScreenshotMessage {
    bool hasNotification;
    uint32_t width,height,pitch; int scanTarget,format,outputFormat,convertRGBtoSRGB,quality,notificationHandle; struct Calendar {int tm_hour,tm_min,tm_sec,tm_msec;} time;
    uint32_t uploadPair;
    uint8_t *sourceBuffer;
    Discord::CaptureTiming timing;
};
using gdImagePtr=char*;
int destroyed=0,unmapped=0;
void gdImageDestroy(char *p){++destroyed;free(p);}
void MEMFreeToMappedMemory(void *p){++unmapped;free(p);}
bool getPath(int screen,int,std::string &p,SaveScreenshotMessage::Calendar){p=screen==1?"tv.png":"pad.png";return true;}
static bool allocationFailure=false;
char *preparePicture(uint8_t *buf,int,int,int,int,int,int,Discord::CaptureTiming &t){
    if(allocationFailure && *buf=='G'){allocationFailure=false;return nullptr;}
    t.convertEnd=OSGetSystemTime();
    return strndup((char*)buf,1);
}
void prepareJpeg(char *p,Discord::UploadImage &jpeg){
    jpeg.size=1;
    jpeg.data=decltype(jpeg.data)(strdup(p),[](void *ptr){free(ptr);++released;});
}
static bool failSD=false,holdSD=false;
bool writePicture(const std::string&,char *im,int,int,int,int,Discord::CaptureTiming &t){
    t.encoding=OSGetSystemTime();
    if(holdSD && *im=='T'){
        const auto start=OSGetSystemTime();
        while(greens+reds<2 && OSGetSystemTime()-start<2000) OSSleepTicks(1);
        assert(greens+reds==2 && !saved && released==2);
    }
    OSSleepTicks(5);
    t.closed=OSGetSystemTime();
    return !failSD || *im!='T';
}
std::string string_format(const char *s,const char*){return s;}
void NotificationModule_UpdateDynamicNotificationText(int,const char*){}
void NotificationModule_FinishDynamicNotification(int,double){++saved;}
void NotificationModule_UpdateDynamicNotificationBackgroundColor(int,int){++saveErrors;}
void NotificationModule_FinishDynamicNotificationWithShake(int,double,double){}
static int completed=0;
void markSaveComplete(int){++completed;}
static unsigned allocations=0;
static bool oom=false;
void *MEMAllocFromMappedMemoryForGX2Ex(unsigned n,unsigned align){
    if(oom)return nullptr;
    ++allocations;
    return std::aligned_alloc(align,n);
}
void DCFlushRange(void*,uint32_t){}
#include "nano_pool.h"
#include "nano_metrics.h"
// BODY_FILES

void check(bool reversed,bool early,bool diskError,bool networkError,bool retry,bool lowMemory,bool logging=true,bool overlay=true){
    using namespace Discord;
    (void)slots;
    completed=destroyed=unmapped=0;
    RuntimeOptions::fileLogging.store(true);
    RuntimeOptions::setMode(logging?RuntimeOptions::FromFile:RuntimeOptions::Off);
    sent.clear();
    greens=reds=saveErrors=saved=released=0;
    failSD=diskError;netFail=networkError;allocationFailure=lowMemory;
    holdSD=early && !retry && !lowMemory;
    const char *logPath=RuntimeOptions::asyncCapture()?RuntimeOptions::captureLog():"debug-v04.log";
    remove(logPath);
    OSThread mock;
    worker=&mock;stopping=false;setEnabled(true);
    endpoint.early=early;endpoint.log=true;
    endpoint.forward=RuntimeOptions::asyncCapture() && reversed;
    endpoint.gap=5;
    if (RuntimeOptions::asyncCapture()) assert(warmupDelay()==0);
    FSIOThreadData fs;
    for(int i=0;i<2;i++){
        auto *m=static_cast<SaveScreenshotMessage*>(calloc(1,sizeof(SaveScreenshotMessage)));
        m->time={12,58,18,880};
        m->scanTarget= i==int(reversed)?1:2;
        m->width=i?854:1920; m->height=i?480:1080;
        m->pitch=m->width;
        m->sourceBuffer=(uint8_t*)calloc(m->width*m->height,4);
        *m->sourceBuffer=m->scanTarget==1?'T':'G';
        m->hasNotification=overlay;
        m->outputFormat=1;m->uploadPair=8;m->timing.request=OSGetSystemTime();
        OSMessage msg{m,{2}};OSSendMessage(&fs.queue,&msg,1);
    }
    OSMessage stopFS{nullptr,{1}};OSSendMessage(&fs.queue,&stopFS,1);
    reject=retry?1:0;
    std::thread uploader([]{run(0,0);});
    fsIOThreadCallback(0,&fs);
    for(int i=0;i<2500 && greens+reds!=2;++i) OSSleepTicks(1);
    stopping=true;OSMessage stop{};OSSendMessage(&queue,&stop,1);
    uploader.join();
    assert(NanoAdmission::jobs.load()==0);
    assert(sent=="TG" && released==2);
    assert(destroyed==2 && unmapped==2);
    assert(saved==(overlay ? 2-int(failSD) : 0) && saveErrors==int(failSD));
    assert(greens==(netFail?0:2) && reds==(netFail?2:0));
    std::ifstream f(logPath);
    std::string row;int rows=0;
    while(getline(f,row)){
        assert(row.find("ram_jpeg=1 ")!=std::string::npos);
        assert(row.find("build=071 ")!=std::string::npos);
        assert(row.find("open_first_ms=")!=std::string::npos && row.find("seed_close_ms=")!=std::string::npos);
        assert(row.find(RuntimeOptions::isCaveTitle()?"game=The_Cave ":RuntimeOptions::asyncCapture()?"game=Nano ":"title_id=0005000012345678 game=Example_Game ")!=std::string::npos);
        assert(row.find("width=1920 height=1080 ")!=std::string::npos || row.find("width=854 height=480 ")!=std::string::npos);
        if(RuntimeOptions::asyncCapture()){
            assert(row.find(dnsFail?"probe=071 upload=queued stage=dns ":"probe=071 upload=queued stage=http ")!=std::string::npos);
            assert(row.find(reversed?"mode=forward ":"mode=direct ")!=std::string::npos);
            assert(row.find(dnsFail?"status=-4 ":networkError?"status=503 ":"status=200 ")!=std::string::npos);
            if(dnsFail && !RuntimeOptions::isCaveTitle()) {
                if(row.find("screen=TV ")!=std::string::npos) {
                    assert(row.find("after_dns_socket=0 after_dns_errno="+std::to_string(EBUSY)+" after_dns_native=43")!=std::string::npos);
                } else assert(row.find("after_dns_socket=1 after_dns_errno=0 after_dns_native=-99999 after_dns_close=0")!=std::string::npos);
            } else assert(row.find("after_dns_socket=-1")!=std::string::npos);
            assert(row.find("capture_clock=12.58.18.880 ")!=std::string::npos);
            assert(row.find("net_peak_ms=")!=std::string::npos);
        }
        ++rows;
        bool tv=row.find("screen=TV ")!=std::string::npos;
        assert(row.find(tv && failSD?"sd_ok=0 ":"sd_ok=1 ")!=std::string::npos);
        if(!retry) assert(row.find(early?"early=1 ":"early=0 ")!=std::string::npos);
        if(holdSD && !failSD && !netFail) assert(row.find("accepted_before_save=1 ")!=std::string::npos);
    }
    assert(rows==(logging?2:0) && completed==2);
    if(!logging)assert(!f.is_open());
    assert(queue.items.empty() && fs.queue.items.empty());
    for(const auto &entry:logs) assert(!entry.job);
    worker=nullptr;
}
void verifyWarmupQueue(bool cancel){
    const char *logPath=RuntimeOptions::asyncCapture()?RuntimeOptions::captureLog():"debug-v04.log";
    remove(logPath);
    RuntimeOptions::setMode(RuntimeOptions::On);
    FSIOThreadData fs;
    SDWarmup::pending.arm(30);
    assert(!SDWarmup::pending.due(42) && SDWarmup::pending.due(30042));
    OSMessage warm{nullptr,{SDWarmup::command}},stop{nullptr,{1}};
    OSSendMessage(&fs.queue,&warm,1);
    if(cancel) SDWarmup::pending.cancel();
    OSSendMessage(&fs.queue,&stop,1);
    fsIOThreadCallback(0,&fs);
    assert(fs.queue.items.empty());
    std::ifstream log(logPath);
    if(cancel) assert(!log.is_open());
    else {
        std::string row;
        assert(getline(log,row) && row.find("event=sd_warmup build=071 ok=1")!=std::string::npos);
        assert(!getline(log,row));
    }
}
void verifyExit(){
    using namespace Discord;
    OSThread mock;
    worker=&mock;
    stopping=false;
    setEnabled(true);
    sent.clear();
    released=0;
    CaptureTiming t{};
    UploadImage img{};
    char pixel[]="T";
    prepareJpeg(pixel,img);
    auto held=enqueue("tv.png",true,47,t,img,true);
    assert(held && !img.data);
    requestStop();
    assert(!enqueue("tv.png",true,48,t,img,false));
    held->publish(t,true);
    held.reset();
    OSMessage stop{};
    OSSendMessage(&queue,&stop,1);
    run(0,0);
    assert(sent.empty() && released==1 && queue.items.empty());
    worker=nullptr;
}
// TEST_ASYNC
int main(){
    verifyExit();
    for (auto id:{0x0005000010110100ULL,0x0005000010110600ULL,0x0005000010136400ULL}) {
        RuntimeOptions::identify(id,"Nano");
        assert(RuntimeOptions::isNanoTitle());
        testAsync();
        check(true,true,false,false,false,false,false,false);
        check(false,false,false,true,false,false);
        check(true,true,true,false,false,false);
        check(false,true,false,false,true,false);
        dnsFail=true;
        check(false,true,false,true,false,false);
        check(false,false,false,true,false,false);
        dnsFail=false;
        for(int mode=1;mode<=6;++mode) {
            NanoLife::open(0,nullptr);
            auto ticket=NanoLife::enter(false,nullptr,10);
            assert(!NanoLife::cleanupToken());
            NanoLife::leave(ticket,20,0);
            assert(NanoLife::cleanupToken());
            recoveryMode=mode;initCalls=preChecks=preCloses=0;
            check(false,false,false,false,false,false,mode!=1);
            assert(initCalls==(mode==1 || mode==6));
            assert(preChecks==1+initCalls && preCloses==(mode==1 || mode==2));
            NanoLife::stop();
            assert(!NanoLife::cleanupToken());
            recoveryMode=0;
        }
        NanoPool::releaseBoth();
    }
    for(auto id:{0x000500001010FA00ULL,0x000500001012B500ULL,0x0005000010135600ULL}){
        RuntimeOptions::identify(id,"The Cave");
        assert(RuntimeOptions::asyncCapture() && !RuntimeOptions::isNanoTitle());
        assert(!strcmp(RuntimeOptions::captureLog(),"cave071.log"));
        testAsync();
        const auto prior=socketChecks;
        check(true,true,false,false,false,false);
        check(false,false,false,false,false,false);
        dnsFail=true;
        check(true,false,false,true,false,false);
        dnsFail=false;
        check(false,true,false,false,false,false,false);
        assert(socketChecks==prior);
        NanoPool::releaseBoth();
    }
    puts("Cave local saves, forwarding, direct upload and DNS failure without recovery passed for 3 regions");
    assert(!RuntimeOptions::isNanoTitle());
    puts("Nano asynchronous copy checks passed for all 3 regions");
    RuntimeOptions::identify(0x0005000012345678ULL,"Example Game");
    verifyWarmupQueue(false);
    verifyWarmupQueue(true);
    Discord::Endpoint parsed;
    for (const auto *option: {"early_upload = false","sd_warmup = true","early_upload = true"}) {
        FILE *ini=tmpfile();
        assert(ini);
        fprintf(ini,"[server]\n%s\n[destinations]\ndefault = 12345678-abcd-4321-8888-123456789abc\n",option);
        assert(parsed.load(ini) && parsed.early==(strcmp(option,"early_upload = false")!=0));
        fclose(ini);
    }
    check(false,true,false,false,false,false);
    check(true,true,false,false,false,false);
    check(false,true,true,false,false,false);
    check(false,true,false,true,false,false);
    check(false,false,false,false,false,false);
    check(false,true,false,false,true,false);
    check(false,true,false,false,false,true);
    check(true,true,false,false,false,false,false);
    check(false,true,false,false,false,false,true,false);
    for(int i=0;i<30;i++)check(i%2,true,i%5==0,i%3==0,false,false,i%2);
    assert(socketChecks==12 && closedChecks==6);
    puts("87 paired captures passed, including logging off and 30 stress cases");
}
