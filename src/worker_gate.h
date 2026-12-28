#pragma once
#include <atomic>
#include <cstdint>

// Prevent new work from arriving behind the stop message. Only the exit
// callback waits. A render hook that races with shutdown simply declines.
class WorkerGate {
    static constexpr uint32_t closed=0x80000000u;
    std::atomic<uint32_t> state{closed};
public:
    void open(){ state.store(0); }
    void close(){ state.fetch_or(closed); }
    bool busy() const { return (state.load() & ~closed)!=0; }
    class Lease {
        WorkerGate *owner=nullptr;
    public:
        explicit Lease(WorkerGate &gate) {
            auto n=gate.state.load();
            while (!(n & closed)) {
                if (gate.state.compare_exchange_weak(n,n+1)) { owner=&gate; break; }
            }
        }
        explicit operator bool() const { return owner!=nullptr; }
        ~Lease(){ if (owner) owner->state.fetch_sub(1); }
        Lease(const Lease&)=delete;
        Lease& operator=(const Lease&)=delete;
    };
};
