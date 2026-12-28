#pragma once
#include <atomic>
#include <cstdint>

// The first observation of each API call is a timestamp, not proof that a
// particular image was displayed. Only the player identifies the transition.
namespace NanoStartup {
constexpr uint32_t missing=UINT32_MAX;
inline std::atomic<uint32_t> tv{missing},pad{missing},swap{missing},player{missing};
inline std::atomic<uint32_t> origin{0};
inline std::atomic<bool> active{false};
inline void reset(uint32_t hook) {
    active.store(false);
    tv=missing; pad=missing; swap=missing; player=missing;
    origin=hook;
    active.store(true,std::memory_order_release);
}
inline void mark(std::atomic<uint32_t> &field,uint32_t now) {
    if(field.load(std::memory_order_relaxed)!=missing || !active.load(std::memory_order_acquire)) return;
    auto expected=missing;
    field.compare_exchange_strong(expected,now-origin.load(),std::memory_order_relaxed);
}
inline long long offset(const std::atomic<uint32_t> &field) {
    uint32_t v=field.load();
    return v==missing ? -1LL : static_cast<long long>(v);
}
}
