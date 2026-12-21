#pragma once
namespace settings::report {
    // Written and captured on the game thread. No game objects cross into the scanner.
    inline bool running{}, paired{};
    inline const char* equipment = "not attempted";
    inline const char* hooks = "unknown";
    inline int expected = -1, actual = -1;
    inline const char* refresh = "not observed";
}
