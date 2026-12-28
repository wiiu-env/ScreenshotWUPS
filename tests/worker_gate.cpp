#include "worker_gate.h"
#include <cassert>
#include <thread>
int main(){
    WorkerGate gate;
    assert(!WorkerGate::Lease(gate));
    for(int i=0;i<100;i++){
        gate.open();
        {
            WorkerGate::Lease active(gate);
            assert(active && gate.busy());
            std::thread closer([&]{gate.close();});
            closer.join();
            assert(gate.busy() && !WorkerGate::Lease(gate));
        }
        assert(!gate.busy() && !WorkerGate::Lease(gate));
    }
}
