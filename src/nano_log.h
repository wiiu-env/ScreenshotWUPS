#pragma once
#include <atomic>
#ifndef NANO_HOST_TEST
#include <coreinit/thread.h>
#include <coreinit/time.h>
#endif
// A discarded partner can be logged by the SD worker while the other
// screen finishes uploading. Serialize append/close only on these workers.
struct NanoLogGuard {
    inline static std::atomic_flag busy=ATOMIC_FLAG_INIT;
    bool held;
    explicit NanoLogGuard(bool nano):held(nano) {
        if (held) while (busy.test_and_set(std::memory_order_acquire))
            OSSleepTicks(OSMillisecondsToTicks(1));
    }
    ~NanoLogGuard(){ if (held) busy.clear(std::memory_order_release); }
};
