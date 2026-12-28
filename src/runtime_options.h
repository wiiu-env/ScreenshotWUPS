#pragma once
#include <atomic>
#include <string>
#include <cstdint>

namespace RuntimeOptions {
enum : uint32_t { FromFile=0, On=1, Off=2 };
inline std::atomic<uint32_t> logMode{FromFile};
// Set at application start, then read only until both workers have joined.
inline uint64_t titleId=0;
inline std::string game;
inline void identify(uint64_t id, const std::string &name) {
    titleId=id;
    game=name.empty() ? "unknown" : name;
    for (auto &c:game) if (c<=' ' || c=='=') c='_';
}
inline std::atomic<uint32_t> warmMode{FromFile}, warmDelay{0};
inline unsigned validDelay(unsigned seconds) {
    return seconds==15 || seconds==30 || seconds==45 || seconds==60 || seconds==90 ? seconds : 0;
}
inline unsigned delayFor(bool configured, unsigned seconds) {
    const auto mode=warmMode.load(), choice=validDelay(warmDelay.load());
    if (mode==Off || (mode!=On && !configured)) return 0;
    return choice ? choice : seconds;
}
inline std::atomic<bool> fileLogging{false};
inline void setMode(uint32_t mode) { logMode.store(mode<=Off ? mode : FromFile); }
// Match title IDs, never localized display names. Both games use deferred
// readback, but only Nano has evidence for socket library recovery.
inline bool isNano(uint64_t id) {
    return id==0x0005000010110100ULL || id==0x0005000010110600ULL || id==0x0005000010136400ULL;
}
inline bool isCave(uint64_t id) {
    return id==0x000500001010FA00ULL || id==0x000500001012B500ULL || id==0x0005000010135600ULL;
}
inline bool isCaveTitle(){ return isCave(titleId); }
inline bool asyncCapture(){ return isNano(titleId) || isCaveTitle(); }
inline bool isNanoTitle() { return isNano(titleId); }
#ifdef NANO_HOST_TEST
inline constexpr char nanoPath[]="nano071.log";
#else
inline constexpr char nanoPath[]="fs:/vol/external01/wiiu/nano071.log";
#endif
inline const char *captureLog(){
#ifdef NANO_HOST_TEST
    return isCaveTitle() ? "cave071.log" : nanoPath;
#else
    return isCaveTitle() ? "fs:/vol/external01/wiiu/cave071.log" : nanoPath;
#endif
}
inline bool logging() {
    const auto mode=logMode.load();
    return mode==On || (mode==FromFile && fileLogging.load());
}

// One writer on the swap hook. Ignore isolated stalls. Use the shorter
// success duration only after two consecutive slow frame intervals.
struct Cadence {
    uint32_t last=0;
    bool seen=false, previousSlow=false;
    std::atomic<bool> slow{false};
    void reset() {
        seen=previousSlow=false;
        slow.store(false);
    }
    void sample(uint32_t now) {
        const bool longGap=seen && now-last>=200;
        const bool compact=longGap && previousSlow;
        if (compact!=slow.load(std::memory_order_relaxed))
            slow.store(compact,std::memory_order_relaxed);
        previousSlow=longGap;
        last=now;
        seen=true;
    }
    float successSeconds() const { return slow.load(std::memory_order_relaxed) ? 0.5f : 2.0f; }
};
inline Cadence cadence;
}
