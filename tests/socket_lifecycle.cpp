#define NANO_HOST_TEST
#include <atomic>
#include <cassert>
#include <thread>
#include <string>
#include <cstdio>
#include <vector>
static std::atomic<unsigned> ticks{100},initCount{0},finishCount{0};
static thread_local int current;
static const void *OSGetCurrentThread(){return &current;}
static unsigned OSGetSystemTime(){return ticks.load();}
#define OSTicksToMilliseconds(t) (t)
#define DECL_FUNCTION(res,name,...) res (*real_##name)(__VA_ARGS__); res my_##name(__VA_ARGS__)
#define WUPS_MUST_REPLACE_FOR_PROCESS(...)
#include "../src/nano_socket_hooks.cpp"
static int fakeInit(){++initCount; ++ticks;return 37;}
static int fakeFinish(){++finishCount; ++ticks;return -43;}
static std::string dump(long long y){
    FILE *file=std::tmpfile();assert(file);
    assert(NanoLife::report(file,y,ticks));
    std::rewind(file);
    std::string s; char line[512];
    while(std::fgets(line,sizeof(line),file)) s+=line;
    std::fclose(file);
    return s;
}
int main(){
    using namespace NanoLife;
    real_socket_lib_init=fakeInit; real_socket_lib_finish=fakeFinish;
    assert(my_socket_lib_init()==37);assert(my_socket_lib_finish()==-43);
    assert(initCount==1 && finishCount==1 && count==0);
    open(100,OSGetCurrentThread());
    firstSwap(OSGetCurrentThread());
    assert(my_socket_lib_init()==37);
    ticks=5385;
    std::thread t([]{
        NanoLife::diagnostic=OSGetCurrentThread();
        assert(my_socket_lib_finish()==-43);
    });
    t.join();
    stop();assert(!gate.busy());
    auto s=dump(4004);
    assert(s.find("calls=2 retained=2 dropped=0")!=std::string::npos);
    assert(s.find("op=init since_hook_ms=2 from_y_ms=-4002 end_ms=3 thread_tag=0 on_probe=0 on_startup=1 on_first_swap=1 observed_result=37")!=std::string::npos);
    assert(s.find("op=finish since_hook_ms=5285 from_y_ms=1281 end_ms=5286 thread_tag=1 on_probe=1 on_startup=0 on_first_swap=0 observed_result=-43")!=std::string::npos);
    open(0,nullptr);
    auto pending=enter(true,nullptr,0);
    stop(); assert(!gate.busy());
    assert(dump(-1).find("from_y_ms=missing end_ms=-1")!=std::string::npos);
    open(0,nullptr);
    assert(my_socket_lib_init()==37);
    leave(pending,42,0);
    assert(rows[0].end!=42);
    std::vector<std::thread> pool;
    for(unsigned j=0;j<8;++j) pool.emplace_back([]{
        for(unsigned k=0;k<100;++k){ assert(my_socket_lib_init()==37);assert(my_socket_lib_finish()==-43); }
    });
    for(auto &t:pool)t.join();
    stop();assert(!gate.busy());
    assert(initCount==803 && finishCount==802 && count==1601);
    assert(dump(-1).find("calls=1601 retained=128 dropped=1473")!=std::string::npos);
    for(auto &row:rows) assert(row.end!=unset);
    open(0,nullptr);stop();
    assert(dump(-1).find("calls=0 retained=0 dropped=0")!=std::string::npos);
    real_socket_lib_init=[](){return 0;};
    real_socket_lib_finish=[](){return 0x12345678;};
    open(0,nullptr);
    assert(my_socket_lib_init()==0 && my_socket_lib_finish()==0x12345678);
    stop();
    assert(dump(-1).find("observed_result=0")!=std::string::npos);
    assert(dump(-1).find("observed_result=other")!=std::string::npos);
    puts("071 result preservation, hook forwarding, thread labels, timing, exit, concurrent calls and capacity passed");
}
