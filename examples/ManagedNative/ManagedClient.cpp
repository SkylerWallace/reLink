#include "reFramework.hpp"

// Restart-only example. Replace the trace with your startup behavior.
class ManagedClient {
public:
    bool Start(rf::Mod& mod) {
        OutputDebugStringW(mod.Get("hints", false) ? L"Hints on\n" : L"Hints off\n");
        return true;
    }
    void Stop() noexcept {}
};

RF_PLUGIN("example.managednative", ManagedClient)
