#pragma once
#include <atomic>
#include <cstdint>

namespace ScreenshotInput {
inline std::atomic<bool> configuring{false};

// Aroma owns TV by itself. Only supplement a fresh TV press with another
// physical gameplay button held. Ignore emulated stick directions and HOME.
struct TvPress {
    std::atomic<bool> down{false};
    bool extra(uint32_t held, uint32_t tv, uint32_t gameplay) {
        const bool pressed = (held & tv) != 0;
        const bool previous = down.exchange(pressed, std::memory_order_relaxed);
        return pressed && !previous && (held & gameplay) != 0;
    }
};
}
