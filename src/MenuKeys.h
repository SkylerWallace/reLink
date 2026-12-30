#pragma once
#include <cstdint>

namespace settings::mcm {
struct KeyBinding {
    void** slot{};
    void* original{};
    uintptr_t back{};
    uintptr_t handled{};
    bool external{};
    explicit operator bool() const { return slot && original && back && handled; }
};

// Shared by offline inspection and runtime. Resolves an entry in the actual
// Options table. No absolute address or per-version vtable number.
bool PrepareKeys();
// Stable addresses of four FKey globals. Read their FNames on the game
// thread whenever the current mapping is needed. Never cache the swap.
struct VirtualKeys {
    uintptr_t accept{}, back{}, bottom{}, right{};
    explicit operator bool() const { return accept && back && bottom && right; }
};
VirtualKeys FindVirtualKeys();
struct ControllerBinding {
    void** slots{};
    void* analog{};
    void* press{};
    void* release{};
    bool external{};
    explicit operator bool() const { return slots && analog && press && release; }
};
ControllerBinding FindController();
struct PauseBinding {
    uintptr_t site{}, pressed{}, key{}, down{};
    explicit operator bool() const { return site && pressed && key && down; }
};
PauseBinding FindPauseAction();
struct KeyboardLayout {
    uintptr_t format{},release{},mapper{},table{};
    int options{};
};
KeyboardLayout FindKeyboardLayout();
KeyBinding FindKeys(uintptr_t table);
bool BindKeys(uintptr_t menu);
// Middle-click resets the highlighted value on a settings page. Gauges and scrolling dropdowns borrow the wheel.
// Field menus route arrows separately, but share slider wheel handling.
void ListenForMouse(uintptr_t menu, bool arrows = false, bool slider = false);
struct MenuInput {
    bool arrows{},slider{};
    int remainder{};
    bool coarse{};

    int Wheel(int delta,int notch,bool shift) {
        // Don't promote a partial fine scroll to a jump on precision wheels.
        const bool jump=slider && shift;
        if (jump!=coarse) remainder=0;
        coarse=jump;
        const int distance=remainder+delta;
        remainder=distance%notch;
        return (distance/notch)*(jump ? 10 : 1);
    }
};
// Steam may acknowledge an open request without showing the desktop
// keyboard. Retry once, only while the editor is still open.
struct KeyboardRequest {
    uint64_t deadline{};
    bool retried{};
    void Start(uint64_t now) { deadline=now+1000; retried=false; }
    bool Retry(uint64_t now,bool visible,bool editing) {
        if (visible || !editing) deadline=0;
        if (!deadline || now<deadline) return false;
        deadline=retried ? 0 : now+1000;
        if (retried) return false;
        retried=true;
        return true;
    }
};

// A successful desktop request means Windows accepted the command.
bool OpenSteamKeyboard(uintptr_t field,bool numeric);
bool ToolTyping(uintptr_t menu);
bool ToolText(uintptr_t menu, wchar_t c);
struct OrderPress {
    int line{-1};
    float height{}, scale{}, offset{};
};
// Pointer coordinates are relative to the game client. Its rendered UI
// may be supersampled or scaled independently of the Windows desktop.
struct Pointer {
    float x, y, width, height;
};
struct TabDrag {
    uintptr_t panel{};
    float grab{};
};
enum class TabInput { Press, Drag, Wheel };
bool TabPointer(uintptr_t menu, Pointer point, TabInput input, TabDrag& drag, float delta=0);
bool PressSearch(uintptr_t menu, Pointer point);
bool MiddleBrowser(uintptr_t menu, Pointer point);
bool PressOrder(uintptr_t menu, Pointer point, bool middle, OrderPress& press);
bool OrderOffset(uintptr_t menu, float& offset);
bool JumpOrder(uintptr_t menu, bool right);
bool OrderDrag(uintptr_t menu, int from, int to, bool release);
bool OpenDefaults(uintptr_t menu);
void KeyboardMouseInput(uintptr_t menu);
bool SliderWheel(uintptr_t menu, int steps);
bool EditorKey(uintptr_t menu, const char* name, bool repeat);
bool PageKey(uintptr_t menu, bool back, bool repeat);
}
