// Build with tests/check-watch.sh. All resolver and socket calls are simulated.
#define NANO_HOST_TEST
#include <malloc.h>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>
#include <cerrno>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
struct OSThread {int x;};
using BOOL=int;
struct NNResult{int value;};
static unsigned long long ticks=500;
static int initializations,finalizations,queries,addressQueries,sockets,closes,resolutions,released,waits,limit,initRC;
static int failAt,allocs;
void *testAlloc(size_t align, size_t bytes){
    assert(align==32 && bytes==sizeof(OSThread));
    if(++allocs==failAt) return nullptr;
    return memalign(align,bytes);
}
static int32_t (*entry)(int,void*);
static unsigned long long OSGetSystemTime(){return ticks;}
#define OSTicksToMilliseconds(x) (x)
#define OSMillisecondsToTicks(x) (x)
#define OS_THREAD_ATTRIB_AFFINITY_ANY 7
bool OSCreateThread(OSThread*,int32_t (*fn)(int,void*),int,void*,void*,unsigned,int,int){
    entry=fn; assert(false); return false;
}
void OSSetThreadName(OSThread*,const char*){assert(false);}
void OSResumeThread(OSThread*){assert(false);}
void OSJoinThread(OSThread*,int*){assert(false);}
void OSSleepTicks(unsigned);
bool NNResult_IsSuccess(NNResult x){return x.value>=0;}
NNResult ACInitialize(){++initializations; return {initRC};}
void ACFinalize(){++finalizations;}
NNResult ACIsApplicationConnected(BOOL *b){*b=queries++!=0;return {0};}
NNResult ACGetAssignedAddress(uint32_t *ip){++addressQueries;*ip=queries<=2 ? 0xC0A80110 : 0xC0A80111;return {0};}
int fakeSocket(int,int,int){if(++sockets==2){errno=EMFILE;return -1;}return 100;}
int fakeClose(int fd){assert(fd==100);++closes;return 0;}
int fakeResolve(const char *host,const char *,const addrinfo *hints,addrinfo **result){
    assert(hints->ai_family==AF_INET && hints->ai_socktype==SOCK_STREAM);
    ++resolutions;
    if (!strcmp(host,"screenuploader.bakatrouble.me")) return 8;
    assert(!strcmp(host,"discord.com"));
    static sockaddr_in ip{};
    static addrinfo a{};
    a.ai_family=AF_INET;a.ai_addrlen=sizeof(ip);a.ai_addr=reinterpret_cast<sockaddr*>(&ip);
    *result=&a;return 0;
}
void fakeFree(addrinfo*){++released;}
#include "frame_trace.h"
#include "runtime_options.h"
#define RPLWRAP(fn) fakeLast
int fakeLast(){return 51;}
#define socket fakeSocket
#define close fakeClose
#define getaddrinfo fakeResolve
#define freeaddrinfo fakeFree
#define memalign testAlloc
#include "../src/nano_watch.cpp"
#undef memalign
#undef socket
#undef close
#undef getaddrinfo
#undef freeaddrinfo
void OSSleepTicks(unsigned ms){
    assert(ms==50);ticks+=ms;FrameTrace::record(ticks);
    if(++waits==0) NanoWatch::requestStop();
}
std::string readLog(){
    std::ifstream in(RuntimeOptions::nanoPath);
    return std::string(std::istreambuf_iterator<char>(in),{});
}
int main(){
    using namespace NanoWatch;
    std::remove(RuntimeOptions::nanoPath);
    assert(!start() && finish());
    RuntimeOptions::identify(0x0005000010110100ULL,"Nano");
    RuntimeOptions::setMode(RuntimeOptions::On);
    failAt=0;allocs=0;
    NanoStartup::reset(UINT32_MAX-5);
    NanoStartup::mark(NanoStartup::tv,14);
    NanoStartup::mark(NanoStartup::tv,15);
    assert(NanoStartup::offset(NanoStartup::tv)==20);
    NanoStartup::reset(400);
    NanoStartup::mark(NanoStartup::swap,401);
    NanoStartup::mark(NanoStartup::tv,430);
    NanoStartup::mark(NanoStartup::player,4870);
    NanoStartup::mark(NanoStartup::player,4871);
    limit=321;
    assert(start() && !start());assert(!entry && recording); assert(!start()); ticks+=16050;
    using namespace NanoAdmission;
    assert(admit(false,410));
    assert(!admit(true,415));
    jobs=1;
    for(unsigned i=0;i<300;i++) assert(!admit(false,420+i));
    jobs=0;
    assert(admit(false,750));
    swapAt(400); swapAt(417); swapAt(455);
    assert(readLog().empty() && finish());
    auto log=readLog();
    for(auto term:{"trace=press count=303 overflow=47","press_ms=10 decision=admitted","press_ms=15 decision=save_busy","press_ms=20 decision=upload_busy","gap_end_ms=55 gap_ms=38"})
        assert(log.find(term)!=std::string::npos);
    assert(queries==0 && addressQueries==0 && sockets==0 && closes==0 && resolutions==0 && released==0);
    assert(waits==0 && initializations==0 && finalizations==0);
    for(auto term:{"net_begin=071","net_end=071","duration_ms=16050","first_tv_ms=30 first_pad_ms=-1 first_swap_ms=1 player_y_ms=4470"})
        assert(log.find(term)!=std::string::npos);
    assert(log.find("net_sample=")==std::string::npos && log.find("pair=")==std::string::npos);
    NanoStartup::reset(uint32_t(ticks));
    waits=0;limit=200+60*90+1;initRC=-10;
    assert(start()); assert(sessionStart==int64_t(ticks)); ticks+=17; assert(!entry && recording); ticks+=280050; assert(finish());
    log=readLog();
    assert(waits==0 && log.find("player_y_ms=-1")!=std::string::npos);
    assert(log.find("duration_ms=280067")!=std::string::npos && log.find("net_sample=")==std::string::npos);
    assert(initializations==0 && finalizations==0);
    assert(start()); requestStop(); assert(!entry && recording); assert(finish() && finish());
    assert(queries==0 && addressQueries==0 && sockets==0 && closes==0 && resolutions==0 && released==0);
    assert(initializations==0 && finalizations==0);
    assert(allocs==0 && !recording && !entry);
    RuntimeOptions::identify(0x000500001010FA00ULL,"The Cave");
    std::remove(RuntimeOptions::captureLog());
    NanoStartup::reset(uint32_t(ticks));
    assert(start());
    struct Request {std::atomic<int> state{1}; int64_t requestedMs=100; } r;
    struct Surface {unsigned width=1280,height=720,format=26,aa=0;} src;
    CaveTrace::tv.see(src); ++CaveTrace::pad.marks;
    CaveTrace::pad.expire(r,1,0,599); assert(r.state==1);
    CaveTrace::pad.expire(r,1,0,600); assert(r.state==0);
    r.state=2; CaveTrace::pad.expire(r,1,0,700); assert(r.state==2);
    ticks+=1000; assert(finish());
    std::ifstream in(RuntimeOptions::captureLog());
    std::string report((std::istreambuf_iterator<char>(in)),{});
    for(auto key:{"net_begin=071","net_end=071","display=TV copies=1 marks=0 expired=0 first_width=1280","display=GamePad copies=0 marks=1 expired=1","socket_recovery=off"})
        assert(report.find(key)!=std::string::npos);
    assert(report.find("lifecycle=")==std::string::npos);
    RuntimeOptions::setMode(RuntimeOptions::Off);
    assert(start() && finish());
    assert(std::ifstream(RuntimeOptions::captureLog(),std::ios::ate).tellg()==std::streampos(report.size()));
    puts("Cave local log and missing-display timeout passed");
    puts("071 no thread storage or creation, cleanup and lifecycle passed");
}
