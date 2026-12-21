#pragma once
#include <windows.h>
#include <cstdint>

namespace settings::hooks {
// The caller must independently identify the slot and its ABI. A DLL
// address alone cannot establish either. Hold the owner while publishing
// the callback, then retain that reference for the process-long chain.
class Owner {
    HMODULE module{};
public:
    Owner() = default;
    Owner(const Owner&) = delete;
    Owner& operator=(const Owner&) = delete;
    ~Owner() { if (module) FreeLibrary(module); }

    bool Acquire(void* address) {
        MEMORY_BASIC_INFORMATION page{}, self{};
        if (module || !address ||
            !VirtualQuery(address, &page, sizeof page) ||
            !VirtualQuery(reinterpret_cast<void*>(&CurrentImage), &self, sizeof self) ||
            page.AllocationBase == self.AllocationBase ||
            page.AllocationBase == GetModuleHandleW(nullptr) ||
            page.Type != MEM_IMAGE || page.State != MEM_COMMIT ||
            page.Protect != PAGE_EXECUTE_READ) return false;
        return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                   reinterpret_cast<LPCWSTR>(address), &module) && module == page.AllocationBase;
    }
    void Retain() { module = nullptr; }
private:
    static void CurrentImage() {}
};

inline bool External(void* address) {
    Owner owner;
    return owner.Acquire(address);
}

// Single installer per slot. Publish the next callback before our handler
// becomes reachable. Never retry a changed slot or overwrite a later owner.
template<class Callback>
bool Install(void** slot, void* observed, Callback replacement, Callback& next,
             bool external, DWORD& restoreError) {
    restoreError = ERROR_SUCCESS;
    if (!slot || reinterpret_cast<uintptr_t>(slot) % alignof(void*) || !observed ||
        !replacement || next || observed == reinterpret_cast<void*>(replacement)) return false;
    Owner owner;
    if (external && !owner.Acquire(observed)) return false;
    DWORD old{}, ignored{};
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) return false;
    next = reinterpret_cast<Callback>(observed);
    const bool installed = InterlockedCompareExchangePointer(slot,
        reinterpret_cast<void*>(replacement), observed) == observed;
    if (!VirtualProtect(slot, sizeof(void*), old, &ignored)) restoreError = GetLastError();
    if (installed) owner.Retain();
    else next = nullptr;
    return installed;
}
}
