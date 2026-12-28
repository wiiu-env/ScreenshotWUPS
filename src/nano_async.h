#pragma once
#include <cstdint>
#include <cstddef>
namespace NanoAsync {
// The timestamp sampled after recording the copy may refer to earlier work.
// Demand a strictly later submission and retirement of that fixed target.
enum class State { Pending, Ready, Expired };
struct Ticket {
    int64_t baseline, started, target=0;
    unsigned checks=0;
    State poll(int64_t submitted,int64_t retired,int64_t now) {
        ++checks;
        if (!target && submitted>baseline && submitted>0) target=submitted;
        if (now-started>=500 || checks>32) return State::Expired;
        if (target && retired>=target) return State::Ready;
        return State::Pending;
    }
};
// Detect a region that still contains the poison fill. Only inspect visible pixels.
inline bool overwritten(const uint32_t *pixels,unsigned width,unsigned height,unsigned pitch) {
    if (!pixels || !width || !height || width>pitch) return false;
    for(unsigned y=0;y<height;++y) {
        const auto *row=pixels+size_t(y)*pitch;
        unsigned consecutive=0;
        for(unsigned x=0;x<width;++x) {
            if (row[x]!=0xa5a5a5a5u) consecutive=0;
            else if (++consecutive>=4) return false;
        }
    }
    return true;
}
}
