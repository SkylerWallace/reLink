#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "MenuKeys.h"
#include "HookChain.h"
#include "GameWindow.h"
#include "MenuPad.h"
#include <xinput.h>
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")
#include "Widgets.h"
#include "Settings.h"
#include "rebirth_addr.h"
#include <cstring>
#include <algorithm>
#include <cmath>
#pragma comment(lib, "user32.lib")

namespace settings::mcm {
namespace {
using KeyDown = void* (*)(uintptr_t, void*, const void*, const unsigned char*);
using Handled = void* (*)(void*);

struct Listener {
    KeyBinding keys;
    KeyDown stock;
    uintptr_t table;
} listener{};

// Rebirth maps the wheel to vertical list navigation before OnKey runs.
// Listen on this window thread only while a mod settings page is open.
// Never capture pointer input outside the game or generate OS input.
struct Mouse {
    HWND window{};
    HHOOK hook{};
    uintptr_t menu{};
    MenuInput input;
    OrderPress press{};
    TabDrag tabDrag{};
    bool dragging{},searchPress{};
    int last{}, startY{};
    POINT cursor{};
};
thread_local Mouse mouse;

// The desktop keyboard is a non-activating Steam window. The game stays
// focused and keeps polling the controller even when Guide + X opened it.
struct KeyboardWatch {
    UINT_PTR timer{};
    HWND verified{};
    KeyboardRequest request;
    bool active{};

    void Capture(bool value) {
        if (active==value) return;
        active=value;
        ui::CaptureKeyboardPad(value);
        Trace("MCM Steam keyboard input guard=%d",value);
    }

    bool Visible() {
        if (verified && IsWindowVisible(verified)) return true;
        verified=nullptr;
        auto window=FindWindowW(L"SDL_app",L"Steam Input On-screen Keyboard");
        if (!window || !IsWindowVisible(window)) return false;
        DWORD pid{};
        GetWindowThreadProcessId(window,&pid);
        const auto process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
        if (!process) return false;
        wchar_t path[MAX_PATH]{};
        DWORD size=MAX_PATH;
        const auto name=QueryFullProcessImageNameW(process,0,path,&size) ? wcsrchr(path,L'\\') : nullptr;
        CloseHandle(process);
        if (!name || _wcsicmp(name+1,L"steamwebhelper.exe")) return false;
        verified=window;
        return true;
    }
};
thread_local KeyboardWatch keyboard;

bool RequestDesktopKeyboard() {
    SHELLEXECUTEINFOW open{sizeof(open)};
    open.fMask=SEE_MASK_FLAG_NO_UI | SEE_MASK_ASYNCOK;
    open.lpVerb=L"open";
    open.lpFile=L"steam://open/keyboard";
    open.nShow=SW_SHOWNORMAL;
    const bool requested=ShellExecuteExW(&open)!=FALSE;
    Trace("MCM Steam keyboard desktop requested=%d",requested);
    return requested;
}

void CALLBACK CheckKeyboard(HWND,UINT,UINT_PTR timer,DWORD) {
    if (!timer || timer!=keyboard.timer) return;
    const bool visible=keyboard.Visible();
    auto& request=keyboard.request;
    if (request.deadline) {
        // Steam can briefly move focus away while creating the keyboard.
        // Only the initial user action requires foreground focus.
        const bool editing=mouse.menu && ToolTyping(mouse.menu) && !IsIconic(mouse.window);
        if (request.Retry(GetTickCount64(),visible,editing) && !RequestDesktopKeyboard())
            request.deadline=0;
    }
    keyboard.Capture(visible || request.deadline!=0);
}

void WatchKeyboard(bool open) {
    if (!open) {
        if (keyboard.timer) KillTimer(nullptr,keyboard.timer);
        keyboard.Capture(false);
        keyboard={};
    } else if (!keyboard.timer && GetModuleHandleW(L"steam_api64.dll")) {
        keyboard.timer=SetTimer(nullptr,0,50,CheckKeyboard);
        CheckKeyboard(nullptr,0,keyboard.timer,0);
    }
}

// Watch directions only for a regular Options slider, long Mods list, or scrolling dropdown.
// The field browser already receives these events through FieldPad.
static_assert(MenuPad::up==XINPUT_GAMEPAD_DPAD_UP && MenuPad::down==XINPUT_GAMEPAD_DPAD_DOWN &&
              MenuPad::left==XINPUT_GAMEPAD_DPAD_LEFT && MenuPad::right==XINPUT_GAMEPAD_DPAD_RIGHT);
struct GaugeInput {
    uintptr_t menu{};
    UINT_PTR timer{};
    decltype(&XInputGetState) read{};
    MenuPad pad;
};
thread_local GaugeInput gauge;

bool ReadXInput(unsigned& mask) {
    XINPUT_STATE state{};
    if (!gauge.read || gauge.read(0,&state)!=ERROR_SUCCESS) return false;
    mask=state.Gamepad.wButtons;
    return true;
}

bool SampleGauge(unsigned key=0, bool repeat=false) {
    const bool foreground=mouse.window && GetForegroundWindow()==mouse.window;
    if (ui::OverlayActive() || ui::BindingActive() || keyboard.active ||
        (!foreground && (mouse.input.slider || (mouse.window && IsIconic(mouse.window))))) {
        gauge.pad={};
        return true;
    }
    int step{};
    // When unfocused, follow only directions delivered to the game. Do
    // not poll another application's controller or change slider values.
    if (!gauge.pad.Sample(ui::NativePadDirections,foreground ? ReadXInput : ui::GamePadDirections,
                          mouse.input.slider,GetTickCount64(),
                          step,key,repeat)) return false;
    if (step) EditorKey(gauge.menu,step==10 ? "Gamepad_DPad_Up" : step==-10 ? "Gamepad_DPad_Down" :
                        step>0 ? "Gamepad_DPad_Right" : "Gamepad_DPad_Left",false);
    return true;
}

void CALLBACK PollGauge(HWND,UINT,UINT_PTR timer,DWORD) {
    if (gauge.timer && timer==gauge.timer) SampleGauge();
}

unsigned GaugeKey(const char* key) {
    if (!_stricmp(key,"Gamepad_DPad_Right")) return MenuPad::right;
    if (!_stricmp(key,"Gamepad_DPad_Left")) return MenuPad::left;
    if (mouse.input.slider && !_stricmp(key,"Gamepad_DPad_Up")) return MenuPad::up;
    if (mouse.input.slider && !_stricmp(key,"Gamepad_DPad_Down")) return MenuPad::down;
    return 0;
}

void WatchGauge(uintptr_t menu) {
    if (menu==gauge.menu) return;
    if (gauge.timer) KillTimer(nullptr,gauge.timer);
    gauge={};
    if (!menu) return;
    auto module=GetModuleHandleW(L"xinput1_3.dll");
    auto read=module ? reinterpret_cast<decltype(gauge.read)>(GetProcAddress(module,"XInputGetState")) : nullptr;
    const auto timer=SetTimer(nullptr,0,16,PollGauge);
    if (timer) gauge={menu,timer,read,{}};
    Trace("MCM D-pad polling=%d",gauge.timer!=0);
}

// Only translate printable key presses while our own input row is active.
// Leave the game's bindings, modifiers, IME, and system shortcuts alone.
bool TypeInTool(const MSG& msg) {
    if (msg.message==WM_CHAR && msg.wParam>=32 && msg.wParam<0xffff && ToolTyping(mouse.menu))
        return ToolText(mouse.menu,wchar_t(msg.wParam));
    if (msg.message != WM_KEYDOWN || !ToolTyping(mouse.menu)) return false;
    if (msg.wParam==VK_F2) return EditorKey(mouse.menu,"F2",(msg.lParam&(1LL<<30))!=0);
    if (msg.wParam==VK_PACKET) return false; // TranslateMessage supplies WM_CHAR.
    if (msg.wParam==VK_DELETE) return EditorKey(mouse.menu,"Delete",false);
    if (msg.wParam == VK_BACK) return ToolText(mouse.menu, L'\b');
    BYTE state[256]{};
    if (!GetKeyboardState(state) || (state[VK_CONTROL] & 128) || (state[VK_MENU] & 128)) return false;
    wchar_t value[8]{};
    if (ToUnicode(UINT(msg.wParam), UINT(msg.lParam >> 16) & 255, state, value, 8, 4) != 1 ||
        value[0] < 32 || value[0] == 127) return false;
    return ToolText(mouse.menu, value[0]);
}

// Track displacement from the actual button, including native scroll
// motion. A plain click leaves the row held for a second click or keys.
bool DragOrder(const MSG& msg) {
    auto& press = mouse.press;
    if (msg.message == WM_CANCELMODE || msg.message == WM_KILLFOCUS || msg.message == WM_RBUTTONDOWN) {
        press = {};
        mouse.tabDrag={};
        mouse.searchPress=false;
        return false;
    }
    const bool wheel=msg.message==WM_MOUSEWHEEL || msg.message==WM_MOUSEHWHEEL;
    if (msg.message==WM_LBUTTONDOWN) mouse.tabDrag={};
    if (mouse.tabDrag.panel && msg.message==WM_MOUSEMOVE && !(msg.wParam&MK_LBUTTON))
        mouse.tabDrag={};
    if (wheel || (mouse.tabDrag.panel && (msg.message==WM_MOUSEMOVE || msg.message==WM_LBUTTONUP))) {
        POINT cursor=msg.pt;
        RECT area{};
        const auto delta=float(GET_WHEEL_DELTA_WPARAM(msg.wParam))/WHEEL_DELTA;
        const bool handled=ScreenToClient(mouse.window,&cursor) && GetClientRect(mouse.window,&area) &&
            TabPointer(mouse.menu,{float(cursor.x),float(cursor.y),float(area.right),float(area.bottom)},
                       wheel ? TabInput::Wheel : TabInput::Drag,mouse.tabDrag,
                       msg.message==WM_MOUSEHWHEEL ? delta : -delta);
        if (msg.message==WM_LBUTTONUP || (!wheel && !handled)) mouse.tabDrag={};
        if (handled || wheel) return handled;
    }
    if (msg.message==WM_LBUTTONUP && mouse.searchPress) {
        mouse.searchPress=false;
        return true;
    }
    if (msg.message == WM_LBUTTONDOWN || msg.message == WM_MBUTTONDOWN) {
        const bool middle = msg.message == WM_MBUTTONDOWN;
        OrderPress hit{};
        RECT area{};
        if (!GetClientRect(mouse.window,&area)) return false;
        const Pointer point{float(short(LOWORD(msg.lParam))),float(short(HIWORD(msg.lParam))),
                            float(area.right),float(area.bottom)};
        if (!middle && point.width > 0 && point.height > 0 && ui::InDialog(mouse.menu)) {
            ui::OrderDialogClick(mouse.menu,point.x/point.width,point.y/point.height);
            return false; // the game still owns the window and its close animation
        }
        if (!middle && (PressSearch(mouse.menu,point) ||
            TabPointer(mouse.menu,point,TabInput::Press,mouse.tabDrag))) {
            mouse.searchPress=!mouse.tabDrag.panel;
            return true;
        }
        if (middle && MiddleBrowser(mouse.menu,point)) return true;
        if (!PressOrder(mouse.menu,point,middle,hit)) return false;
        if (!middle) {
            press = hit;
            mouse.startY = msg.pt.y;
            mouse.last = press.line;
            mouse.dragging = false;
        }
        return true;
    }
    const bool up = msg.message == WM_LBUTTONUP;
    if (press.line < 0 || (!up && msg.message != WM_MOUSEMOVE)) return false;
    float offset{};
    if ((!up && !(msg.wParam & MK_LBUTTON)) || !OrderOffset(mouse.menu,offset)) {
        press = {};
        return false;
    }
    const auto start = press;
    if (up) press = {};
    const float delta = float(msg.pt.y - mouse.startY) + (offset - start.offset) * start.scale;
    const int to = start.line + int(std::round(delta / start.height));
    if (!mouse.dragging && to == start.line) return true;
    if (!up && to == mouse.last) return true;
    mouse.last = to;
    mouse.dragging = !up;
    return OrderDrag(mouse.menu, start.line, to, up);
}

// Options can consume horizontal arrows before the reflected key callback.
// Only an open slider owns vertical arrows. Lists still use them for navigation.
bool ArrowJump(const MSG& msg) {
    if (msg.message != WM_KEYDOWN || msg.wParam < VK_LEFT || msg.wParam > VK_DOWN ||
        ((GetKeyState(VK_CONTROL) | GetKeyState(VK_SHIFT) | GetKeyState(VK_MENU)) & 0x8000)) return false;
    if (msg.wParam==VK_UP || msg.wParam==VK_DOWN)
        return mouse.input.arrows && mouse.input.slider && EditorKey(mouse.menu,msg.wParam==VK_UP ? "Up" : "Down",false);
    const bool right = msg.wParam == VK_RIGHT;
    return mouse.input.arrows ? EditorKey(mouse.menu,right ? "Right" : "Left",false) : JumpOrder(mouse.menu,right);
}

LRESULT CALLBACK OnMouse(int code, WPARAM action, LPARAM data) {
    const auto message = reinterpret_cast<MSG*>(data);
    if (code == HC_ACTION && action == PM_REMOVE && mouse.menu && message->hwnd == mouse.window &&
        GetForegroundWindow() == mouse.window && !ui::OverlayActive() && !ui::BindingActive()) {
        // Native navigation can consume a key or click before OnKey.
        // Ignore repeated cursor notifications at the same location.
        const auto msg=message->message;
        const bool moved=msg==WM_MOUSEMOVE &&
            (mouse.cursor.x!=message->pt.x || mouse.cursor.y!=message->pt.y);
        if (moved) mouse.cursor=message->pt;
        if (!keyboard.active && (moved || msg==WM_KEYDOWN || msg==WM_LBUTTONDOWN ||
            msg==WM_RBUTTONDOWN || msg==WM_MBUTTONDOWN || msg==WM_MOUSEWHEEL))
            KeyboardMouseInput(mouse.menu);
        if (TypeInTool(*message)) message->message=WM_NULL;
        else if (keyboard.active && message->message==WM_KEYDOWN && message->wParam!=VK_PACKET)
            message->message=WM_NULL;
        else if (msg==WM_KEYDOWN && (message->wParam=='Q' || message->wParam=='E') &&
                 !((GetKeyState(VK_CONTROL)|GetKeyState(VK_MENU)|GetKeyState(VK_SHIFT)) & 0x8000) &&
                 EditorKey(mouse.menu,message->wParam=='Q' ? "Q" : "E",(message->lParam&(1LL<<30))!=0))
            message->message=WM_NULL;
        else if (ArrowJump(*message) || DragOrder(*message)) message->message = WM_NULL;
        else if (message->message == WM_MBUTTONDOWN) {
            if (OpenDefaults(mouse.menu)) message->message = WM_NULL;
        } else if ((mouse.input.arrows || mouse.input.slider) && message->message == WM_MOUSEWHEEL) {
            const auto keys=message->wParam;
            const int steps=mouse.input.Wheel(GET_WHEEL_DELTA_WPARAM(keys),WHEEL_DELTA,
                                              (GET_KEYSTATE_WPARAM(keys)&MK_SHIFT)!=0);
            if (SliderWheel(mouse.menu,steps)) message->message=WM_NULL;
        }
    }
    return CallNextHookEx(nullptr, code, action, data);
}

void* OnKey(uintptr_t menu, void* reply, const void* geometry, const unsigned char* event) {
    if (reply && ui::OverlayActive())
        return reinterpret_cast<Handled>(listener.keys.handled)(reply);
    if (event && reply) {
        uint64_t name, back;
        std::memcpy(&name, event + 0x18, sizeof name);
        std::memcpy(&back, reinterpret_cast<const void*>(listener.keys.back), sizeof back);
        const bool repeat = event[0x0A] != 0;
        char key[80]{};
        const bool named=name!=back &&
            rebirth_addr::live_name(uint32_t(name),uint32_t(name>>32),key,sizeof key);
        const auto direction=named && gauge.menu==menu ? GaugeKey(key) : 0;
        if ((direction && SampleGauge(direction,repeat)) || (named && EditorKey(menu,key,repeat)) ||
            PageKey(menu,back && name==back,repeat))
            return reinterpret_cast<Handled>(listener.keys.handled)(reply);
    }
    return listener.stock(menu, reply, geometry, event);
}
}

// The game owns Steam initialization and callbacks. Both keyboard paths
// send ordinary key events to the focused game. Never pass the draft to Steam.
static bool FloatingKeyboard(HMODULE module,uintptr_t field,bool numeric,const RECT& client) {
    using Utils=void* (*)();
    using Enabled=bool (*)(void*);
    using Show=bool (*)(void*,int,int,int,int,int);
    const auto utils=reinterpret_cast<Utils>(GetProcAddress(module,"SteamAPI_SteamUtils_v010"));
    const auto enabled=reinterpret_cast<Enabled>(GetProcAddress(module,"SteamAPI_ISteamUtils_IsOverlayEnabled"));
    const auto show=reinterpret_cast<Show>(GetProcAddress(module,"SteamAPI_ISteamUtils_ShowFloatingGamepadTextInput"));
    const auto api=utils && show ? utils() : nullptr;
    if (!api) return false;

    // Overlay status alone does not tell us whether the keyboard can open.
    ui::Bounds box{};
    if (!ui::PaintedBounds(field,box) || box.x<0 || box.y<0 || box.width<1 || box.height<1 ||
        box.x+box.width>client.right || box.y+box.height>client.bottom)
        box={0,0,float(client.right),float(client.bottom)/4};
    const bool shown=show(api,numeric ? 3 : 0,int(box.x),int(box.y),int(box.width),int(box.height));
    Trace("MCM Steam keyboard overlay=%d floating=%d",enabled && enabled(api),shown);
    return shown;
}

bool OpenSteamKeyboard(uintptr_t field,bool numeric) {
    const auto window=GameWindow();
    const auto module=GetModuleHandleW(L"steam_api64.dll");
    RECT client{};
    if (!module || !window || window!=GetForegroundWindow() || !GetClientRect(window,&client) ||
        client.right<=0 || client.bottom<=0) return false;
    if (keyboard.active || FloatingKeyboard(module,field,numeric,client)) return true;

    // Desktop Steam can provide its Guide + X keyboard even when the
    // overlay declines the floating keyboard. Only request it on demand.
    if (window!=GetForegroundWindow() || !GetModuleHandleW(L"steamclient64.dll") ||
        !keyboard.timer || !RequestDesktopKeyboard()) return false;
    keyboard.request.Start(GetTickCount64());
    keyboard.Capture(true);
    return true;
}

void ListenForMouse(uintptr_t menu, bool arrows, bool slider) {
    WatchKeyboard(menu!=0);
    WatchGauge(arrows ? menu : 0);
    if (menu && mouse.menu == menu && mouse.hook) {
        mouse.input = {arrows,slider};
        return;
    }
    if (mouse.hook) UnhookWindowsHookEx(mouse.hook);
    mouse = {};
    if (!menu) return;
    const auto window = GameWindow();
    const auto thread = GetCurrentThreadId();
    if (window && GetWindowThreadProcessId(window, nullptr) == thread) {
        mouse = {window, SetWindowsHookExW(WH_GETMESSAGE, OnMouse, nullptr, thread), menu, {arrows,slider}};
        GetCursorPos(&mouse.cursor);
    }
    if (!mouse.hook) Trace("MCM mouse shortcuts unavailable on this window thread");
}

bool BindKeys(uintptr_t menu) {
    ui::PrepareNativePad();
    const auto table = *reinterpret_cast<uintptr_t*>(menu);
    if (listener.stock) {
        const bool same = listener.keys.slot && *listener.keys.slot == reinterpret_cast<void*>(&OnKey) &&
                          listener.table == table;
        if (!same) Trace("MCM input unavailable: previously installed Options slot changed");
        return same;
    }
    const auto keys = FindKeys(table);
    if (!keys) return false;
    listener.keys = keys;
    listener.table = table;
    DWORD error{};
    const bool installed = hooks::Install(keys.slot, keys.original, &OnKey, listener.stock,
                                          keys.external, error);
    if (error) Trace("MCM warning: could not restore key table protection error=%lu", error);
    if (!installed) {
        listener = {};
        Trace("MCM input unavailable: could not install Options callback");
    } else if (keys.external) Trace("MCM input chained through existing Options callback");
    return installed;
}
}
