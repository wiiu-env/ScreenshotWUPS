#include "frame_trace.h"
#include <cassert>
int main() {
    using namespace FrameTrace;

    const uint32_t request=0xfffffffeu;
    for (unsigned n=3000;n;n--) record(request-16*n);
    record(request+17); record(request+33); record(request+67); record(request+83);
    Discord::CaptureTiming timing{};
    timing.convertBegin=17;
    timing.convertEnd=67;
    auto pixels=read(request,request+50,request+90,&timing);
    assert(pixels.converting.samples==2 && pixels.converting.peak==34);
    assert(pixels.converting.at==67 && pixels.converting.over25==1);
    timing.convertBegin=18;
    timing.convertEnd=66;
    assert(read(request,request+50,request+90,&timing).converting.samples==0);
    timing.pngBytes=1;
    timing.encoded=80;
    timing.writes=1;
    timing.spans[0]={38,40};
    assert(timing.writeDuration(0)==2 && timing.writeDuration(1)==0);
    auto t=read(request,request+50,request+80,&timing);
    assert(t.withWrite.samples==1 && t.withWrite.peak==34 && t.withWrite.over25==1);
    assert(t.withoutWrite.samples==1 && t.withoutWrite.peak==16);
    assert(t.before.samples==125 && t.before.peak==16);
    assert(t.during.samples==3 && t.during.peak==34 && t.during.at==67 && t.during.over25==2);
    assert(t.after.samples==1 && t.after.peak==34 && t.after.at==17);
}
