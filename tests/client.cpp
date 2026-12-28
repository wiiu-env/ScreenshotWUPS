#include "direct.h"
#include <chrono>
#include <fstream>
#include <iterator>
#include <cstdlib>
#include <thread>
int testPort;
std::string testCA;
int64_t clockMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}
int main(int argc, char **argv) {
    if (argc != 7) return 2;
    testPort = atoi(argv[1]);
    std::ifstream ca(argv[2]);
    testCA.assign(std::istreambuf_iterator<char>(ca), {});
    Discord::Endpoint ep;
    FILE *config = fopen("config.ini", "rb");
    FILE *image = fopen("test.img", "rb");
    if (!config || !image) return 3;
    std::atomic<bool> stop{argv[5][0]=='1'};
    if (argv[4][0]=='P' && ep.load(config)) {
        Discord::PairConnection link;
        Discord::Metrics tv, pad;
        int a=Discord::upload(ep,image,argv[3],true,stop,clockMs,argv[6],&link,true,&tv);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        int b=Discord::upload(ep,image,argv[3],false,stop,clockMs,argv[6],&link,false,&pad);
        printf("%d %d %d %d %d %d\n",a,b,int(tv.kept),int(pad.reused),int(pad.stale),ep.gap);
        fclose(config);
        fclose(image);
        return 0;
    }
    if (argv[4][0]=='M' && ep.load(config)) {
        std::ifstream input("test.img", std::ios::binary);
        std::string bytes(std::istreambuf_iterator<char>(input), {});
        int result=Discord::upload(ep,nullptr,"jpg",true,stop,clockMs,argv[6],nullptr,false,nullptr,bytes.data(),bytes.size());
        printf("%d\n",result);
        fclose(config);
        fclose(image);
        return 0;
    }
    int rc = ep.load(config) ? Discord::upload(ep, image, argv[3], argv[4][0]=='T', stop, clockMs, argv[6]) : Discord::Config;
    printf("%d\n", rc);
    fclose(config);
    fclose(image);
}
