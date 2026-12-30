#pragma once
#include <cstdio>
namespace settings::report {
    // Written and captured on the game thread. No game objects cross into the scanner.
    inline bool running{}, paired{};
    inline const char* equipment = "not attempted";
    inline const char* hooks = "unknown";
    inline bool refreshSeen{}, tickSeen{};
    inline int layoutAttempts{}, compactRecoveries{}, compactDesired = -1;
    inline char firstFailure[640]{}, lastLayout[640]{};
    inline const char* compact = "not needed";
    inline void RecordLayout(bool ready, const char* status) {
        ++layoutAttempts;
        std::snprintf(lastLayout,sizeof lastLayout,"%s",status);
        if (!ready && !firstFailure[0])
            std::snprintf(firstFailure,sizeof firstFailure,"%s",status);
    }
    inline int expected = -1, actual = -1;
    inline const char* refresh = "not observed";
}
