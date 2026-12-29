#pragma once
#include <cstdint>

namespace settings::mcm {
// D-pad events can be consumed by the native Options menu before OnKey.
// Start from neutral and repeat at a predictable rate while editing a gauge.
struct SliderPad {
    int direction{};
    uint64_t next{};
    bool ready{};

    int Sample(bool left,bool right,uint64_t now,bool up=false,bool down=false) {
        if (!left && !right && !up && !down) {
            ready=true;
            direction=0;
            return 0;
        }
        // Ignore diagonals so a fine adjustment cannot become a jump.
        if (!ready || int(left)+right+up+down!=1) return 0;
        const int step=up ? 10 : down ? -10 : right ? 1 : -1;
        if (direction!=step) {
            direction=step;
            next=now+330;
        } else {
            if (now<next) return 0;
            next=now+95;
        }
        return step;
    }
};
}
