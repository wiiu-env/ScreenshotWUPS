#include "upload_order.h"
#include <cassert>
using namespace Discord;
int main() {
    NanoAdmission::beginSession();
    assert(NanoAdmission::available());
    Item a(new Job{"early",true,1}), b(new Job{"late",false,1});
    a->trackNano(); b->trackNano();
    auto writer=retain(*a);
    a.reset();
    assert(NanoAdmission::jobs==2 && !NanoAdmission::available());
    b.reset();
    assert(!NanoAdmission::available());
    writer.reset();
    assert(NanoAdmission::available() && NanoAdmission::refused==2);
    NanoAdmission::observe(854,480,30);
    NanoAdmission::observe(854,480,50);
    assert(!NanoAdmission::changes);
    NanoAdmission::observe(1280,720,80);
    assert(NanoAdmission::changes==1 && NanoAdmission::lastMs==80);
    NanoAdmission::beginSession();
    assert(!NanoAdmission::changes && !NanoAdmission::refused);
    UploadOrder q;
    std::string actual;
    auto add = [&](const char *label, bool tv, uint32_t id) {
        assert(!q.full());
        q.push(Item(new Job{label, tv, id}));
    };
    auto send = [&](const Job &j) { actual += j.path; return j.path != "fail"; };
    auto pause = [&] { actual += "|"; };
    auto run = [&](bool expired=false) { return q.dispatch(expired, send, pause); };
    for (bool tvFirst : {true, false}) {
        add(tvFirst?"T":"G",tvFirst,1);
        assert(!run() && actual == (tvFirst ? "T" : ""));
        assert(!run());
        add(tvFirst?"G":"T",!tvFirst,1);
        assert(run() && actual=="T|G" && q.empty());
        actual.clear();
    }
    add("G",false,0); assert(run());
    add("T",true,0); assert(run() && actual=="GT"); actual.clear();
    add("g1",false,2); add("t2",true,3);
    assert(!run());
    add("t1",true,2); add("g2",false,3);
    assert(run() && run() && actual=="t1|g1t2|g2"); actual.clear();
    add("solo",false,4); assert(!run() && run(true) && actual=="solo"); actual.clear();
    add("G",false,5); add("fail",true,5);
    assert(run() && actual=="failG"); actual.clear();
    for (int i=1;i<=5;++i) add("X",true,i);
    assert(q.full() && run());
    while (run(true)) {}
    assert(actual=="XXXXX" && q.empty());
}
