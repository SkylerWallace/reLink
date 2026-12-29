#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#if defined(TEST_MISSING_IMPORT)
extern "C" __declspec(dllimport) unsigned StartCount();
extern "C" __declspec(dllexport) void InitializeASI() { StartCount(); }
#elif defined(TEST_REJECT)
BOOL WINAPI DllMain(HINSTANCE,DWORD reason,LPVOID) { return reason!=DLL_PROCESS_ATTACH; }
extern "C" __declspec(dllexport) void InitializeASI() {}
#else
// Recognition is by export presence only. Any call to this marker is a bug.
extern "C" __declspec(dllexport) bool WINAPI IsUltimateASILoader() {
    TerminateProcess(GetCurrentProcess(),42);
    return false;
}
#endif
