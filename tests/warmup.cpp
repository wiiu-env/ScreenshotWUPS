#include "sd_warmup.h"
#include "direct.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <string>
namespace fs=std::filesystem;
int main(){
    using namespace SDWarmup;
    char dir[]="/tmp/sd-probe-XXXXXX";
    assert(mkdtemp(dir));
    const auto root=std::string(dir)+"/", log=root+"debug-v04.log";
    int64_t tick=30100;
    auto now=[&]{return tick++;};
    auto queue=[]{
        pending.arm(30);
        assert(!pending.due(100) && !pending.due(30099));
        assert(pending.due(30100) && !pending.due(30101));
    };
    // Disabled, early capture, queued cancellation, single claim and clock wrap.
    pending.arm(0);
    assert(!pending.due(0) && !pending.due(60000));
    pending.arm(30);
    assert(!pending.due(100));
    pending.cancel();
    assert(!pending.due(30100));
    queue();
    pending.cancel();
    run(now,root.c_str());
    assert(fs::is_empty(root));
    pending.arm(10);
    assert(!pending.due(UINT32_MAX-999) && !pending.due(8999) && pending.due(9000));
    assert(pending.claim() && !pending.claim());
    pending.cancel();
    std::string old=root+"existing.tmp";
    std::ofstream(old)<<"preserve";
    auto prior=probe(old.c_str(),now);
    assert(prior.error==EEXIST && fs::file_size(old)==8);
    fs::remove(old);
    assert(!probe((root+"missing/file").c_str(),now).ok());
    auto success=probe(old.c_str(),now);
    assert(success.ok() && fs::is_empty(root));
    queue();
    RuntimeOptions::setMode(RuntimeOptions::Off);
    run(now,root.c_str());
    assert(fs::is_empty(root));
    queue();
    RuntimeOptions::setMode(RuntimeOptions::On);
    FrameTrace::record(unsigned(tick-20));
    FrameTrace::record(unsigned(tick+3));
    run(now,root.c_str());
    run(now,root.c_str());
    std::ifstream f(log);
    std::string s;
    assert(getline(f,s) && s.find("event=sd_warmup build=071 ok=1")!=s.npos);
    assert(s.find("bytes=4096")!=s.npos && s.find("peak_ms=23 ")!=s.npos);
    assert(!getline(f,s));
    fs::remove(log);
    assert(fs::is_empty(root));
    fs::remove(root);
    Discord::Endpoint ep;
    auto parse=[&](const char *config, bool enabled, unsigned delay){
        auto *file=tmpfile();
        assert(file);
        fprintf(file,"[server]\n%s\n[destinations]\ndefault = 12345678-abcd-4321-8888-123456789abc\n",config);
        assert(ep.load(file) && ep.warmup==enabled && ep.warmupSeconds==delay);
        fclose(file);
    };
    parse("sd_warmup=true\nsd_warmup_delay=10",true,10);
    parse(";sd_warmup=false",true,30);
    parse("",true,30);
    parse("sd_warmup=false\nsd_warmup_delay=300",false,300);
    parse("sd_warmup=true\nsd_warmup_delay=900",true,30);
    parse("sd_warmup=true\nsd_warmup_delay=10x",true,30);
    puts("Warmup timing, cancellation, cleanup, log and configuration checks passed");
}
