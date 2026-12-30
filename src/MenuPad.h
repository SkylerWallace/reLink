#pragma once
#include "SliderPad.h"

namespace settings::mcm {
struct MenuPad {
    // Both readers use the low four XInput direction bits.
    static constexpr unsigned up=1, down=2, left=4, right=8;
    SliderPad pad;

    // Options sometimes consumes the key before OnKey. Share one repeat
    // clock across the timer and any key callbacks that do arrive.
    template<class Native, class Fallback>
    bool Sample(Native native, Fallback fallback, bool slider, uint64_t now, int& step,
                unsigned key=0, bool repeat=false) {
        unsigned mask{};
        step=0;
        if (!native(mask) && !fallback(mask)) {
            pad={};
            return false;
        }
        // A different device may have sent the event. Leave it to the
        // regular callback if neither sampled direction matches it.
        if (key && !(mask&key)) return false;
        if (key && !repeat) pad.ready=true;
        step=pad.Sample((mask&left)!=0,(mask&right)!=0,now,
                        slider && (mask&up),slider && (mask&down));
        return true;
    }
};
}
