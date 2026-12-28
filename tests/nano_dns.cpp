// Linux host only. The linker replaces DNS and socket creation so this
// exercises the production resolver without making a network connection.
#include "direct.h"
#include <netdb.h>
#include <cerrno>
#include <cassert>
#include <unistd.h>
#include <cstdlib>
using namespace Discord;
static int lookups, sockets, mode, freed;
static int64_t tick(){ static int64_t ms; return ++ms; }
extern "C" int __wrap_getaddrinfo(const char*,const char*,const addrinfo*,addrinfo **out) {
    ++lookups;
    if (mode==1) {errno=EAGAIN; return EAI_AGAIN;}
    static sockaddr_in ip{};
    static addrinfo empty{},valid{};
    valid.ai_family=AF_INET; valid.ai_addrlen=sizeof(ip);
    valid.ai_addr=reinterpret_cast<sockaddr*>(&ip);
    empty.ai_next=mode==2 ? nullptr : &valid;
    *out=&empty;
    return 0;
}
extern "C" void __wrap_freeaddrinfo(addrinfo*) { ++freed; }
extern "C" int __wrap_socket(int,int,int) { ++sockets; errno=ENETDOWN; return -1; }
int main(){
    char path[]="/tmp/nano-seed-XXXXXX";
    int fd=mkstemp(path); assert(fd>=0);
    char seed[64]={1,2,3}; assert(write(fd,seed,64)==64); close(fd);
    for(mode=0;mode<3;++mode) {
        lookups=sockets=freed=0;
        Endpoint e; e.path="/test"; e.forward=true;
        Metrics m;

        std::atomic<bool> stop=false;
        int result=upload(e,nullptr,"jpg",true,stop,tick,path,nullptr,false,&m,"x",1);
        assert(m.dnsAttempts==1 && lookups==1);
        if(mode==1) assert(m.dnsErr==EAGAIN);
        assert(freed==(mode==0 || mode==2));
        assert(sockets==(mode==0));
        if(!mode) assert(result==Connect && m.socketError==ENETDOWN && m.dnsRc==0);
        else assert(result==DNS && m.dnsRc==(mode==2?-10002:EAI_AGAIN));
    }
    unlink(path);
    puts("3 single-attempt resolver and connection tests passed");
}
