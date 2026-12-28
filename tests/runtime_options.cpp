#include "runtime_options.h"
#include <cassert>
#include <initializer_list>
int main() {
    using namespace RuntimeOptions;
    assert(!logging());
    assert(delayFor(true,30)==30 && !delayFor(false,30));
    warmMode=On; warmDelay=45;
    assert(delayFor(false,30)==45);
    warmDelay=1000;
    assert(delayFor(true,87)==87);
    warmMode=Off;
    assert(!delayFor(true,30));
    identify(42,"Game = title\n");
    assert(game=="Game___title_" && titleId==42);
    identify(1,"");
    assert(game=="unknown");
    fileLogging.store(true);
    assert(logging());
    setMode(Off);
    assert(!logging());
    fileLogging.store(false);
    setMode(On);
    assert(logging());
    setMode(100);
    assert(!logging() && logMode==FromFile);
    for (unsigned interval: {16u, 33u, 100u}) {
        cadence.reset();
        for (unsigned i=0; i<120; ++i) cadence.sample(i*interval);
        assert(cadence.successSeconds()==2.0f);
    }
    cadence.reset();
    cadence.sample(0xfffffff0u);
    cadence.sample(984);
    assert(cadence.successSeconds()==2.0f);
    cadence.sample(1984);
    assert(cadence.successSeconds()==0.5f);
    cadence.sample(2001);
    assert(cadence.successSeconds()==2.0f);
}
