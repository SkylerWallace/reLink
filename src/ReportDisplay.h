#pragma once
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <numeric>
#include <sstream>

namespace settings::report {
// Two game-thread samples cover the time spent in reLink Settings. A menu
// timer or monitor refresh rate cannot tell us how many frames Unreal ran.
struct FrameSample {
    int64_t count=-1;
    std::chrono::steady_clock::time_point time{};
    double RateSince(const FrameSample& start) const {
        const double seconds=std::chrono::duration<double>(time-start.time).count();
        if (start.count<0 || count<=start.count || seconds<0.25) return 0;
        return double(count-start.count)/seconds;
    }
};

struct Display {
    unsigned width{}, height{}, clientWidth{}, clientHeight{}, dpi{};

    std::string Summary(double fps) const {
        std::ostringstream out;
        auto dimensions=[&](unsigned w,unsigned h) {
            if (!w || !h) {
                out << "unknown (aspect ratio unknown)\r\n";
                return;
            }
            const auto divisor=std::gcd(w,h);
            out << w << 'x' << h << " (aspect ratio " << w/divisor << ':' << h/divisor << ")\r\n";
        };
        out << "Display resolution: ";
        dimensions(width,height);
        out << "Game client area: ";
        dimensions(clientWidth,clientHeight);
        out << "DPI scaling (game window): ";
        if (dpi) out << (dpi*100+48)/96 << "% (" << dpi << " DPI)";
        else out << "unknown";
        out << "\r\nFrame rate (reLink Settings average): ";
        if (fps>0) out << std::fixed << std::setprecision(1) << fps << " FPS";
        else out << "unknown";
        out << "\r\n";
        return out.str();
    }
};
}
