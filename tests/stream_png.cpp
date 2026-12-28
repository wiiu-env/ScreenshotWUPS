#include "stream_png.h"
#include <cassert>
#include <vector>
#include <random>
#include <chrono>
#include <string>
static int64_t clockMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}
void check(unsigned w, unsigned h, bool noisy) {
    std::mt19937 random(1234);
    std::vector<int> image(w*h);
    std::vector<int *> rows(h);
    std::vector<unsigned char> expected;
    for (unsigned y=0; y<h; ++y) {
        rows[y]=image.data()+w*y;
        for (unsigned x=0; x<w; ++x) {
            unsigned c = noisy ? random()&0xffffff : (x%256)*65536+(y%256)*256+((x+y)%256);
            rows[y][x]=c;
            expected.push_back(c>>16);
            expected.push_back(c>>8);
            expected.push_back(c);
        }
    }
    FILE *f=tmpfile();
    assert(f && !setvbuf(f,nullptr,_IONBF,0));
    Discord::CaptureTiming t{};
    t.request=clockMs();
    assert(ScreenshotPNG::save(f,rows.data(),w,h,t,clockMs,[](){}));
    assert(ftell(f)==long(t.pngBytes) && t.writes==(t.pngBytes+65535)/65536);
    assert(t.writes<=t.maxSpans && t.slowestIndex>0 && t.slowestIndex<=t.writes);
    assert(t.writeDuration(t.slowestIndex-1)==t.longestWriteMs);
    int64_t sum=0;
    for (unsigned i=0;i<t.writes;++i) sum+=t.writeDuration(i);
    assert(sum==t.writeMs);
    rewind(f);
    png_image read{};
    read.version=PNG_IMAGE_VERSION;
    assert(png_image_begin_read_from_stdio(&read,f));
    assert(read.width==w && read.height==h);
    read.format=PNG_FORMAT_RGB;
    std::vector<unsigned char> data(PNG_IMAGE_SIZE(read));
    assert(png_image_finish_read(&read,nullptr,data.data(),0,nullptr));
    assert(expected==data);
    png_image_free(&read);
    fclose(f);
    printf("%ux%u %u bytes, %u writes, RGB matched\n",w,h,t.pngBytes,t.writes);
    if (noisy && (f=fopen("/dev/full","wb"))) {
        assert(!setvbuf(f,nullptr,_IONBF,0));
        assert(!ScreenshotPNG::save(f,rows.data(),w,h,t,clockMs,[](){}));
        fclose(f);
    }
}
int main(){
    check(1,1,false);
    check(854,480,true);
    check(1280,720,false);
    check(1920,1080,true);
}
