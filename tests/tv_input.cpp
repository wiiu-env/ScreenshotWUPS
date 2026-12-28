#include <initializer_list>
#include "tv_input.h"
#include <cassert>
int main() {
    ScreenshotInput::TvPress key;
    constexpr unsigned tv=0x10000, a=0x8000, zr=0x40;
    auto extra=[&](unsigned buttons){return key.extra(buttons,tv,a|zr);};
    for (unsigned held : {a,zr,a|zr}) {
        assert(!extra(held));
        assert(extra(held|tv));
        assert(!extra(held|tv));
        assert(!extra(tv));
        assert(!extra(tv|a));
        assert(!extra(0));
    }
    assert(!extra(tv));
    assert(!extra(tv|zr));
    assert(!extra(0));
    assert(!extra(tv|0x40000000));
}
