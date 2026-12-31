#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <xinput.h>
#include <commctrl.h>
#include <dbghelp.h>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include "LiveSettings.h"
#include "RegisteredPages.h"
#include "OverlayCursor.h"
#include "OverlayBridge.h"
#include "NativePad.h"
#include <mutex>
#include <vector>
#include "MenuKeys.h"
#include "HookChain.h"
#include "CallSite.h"
#include "Startup.h"
#include "Widgets.h"
#include "rebirth_addr.h"

#pragma comment(lib,"Comctl32.lib")
#pragma comment(lib,"Dbghelp.lib")

namespace settings::ui {
static void ServiceCursorRequest();
namespace {
using namespace live;
using Action=bool(*)();
struct NativeKey { uint64_t name{}, details{}, reference{}; };
using Down=bool(*)(NativeKey);
mcm::PauseBinding binding{};

using ReadPad=decltype(&XInputGetState);
ReadPad readPad{};
std::atomic<bool> capturePad{},keyboardPad{};
std::atomic<bool> bindingPad{};
std::atomic<int> fallbackButtons{};
std::atomic<ULONGLONG> fallbackSample{};
hotkeys::Edges shortcuts;

int PhysicalButtons(const XINPUT_GAMEPAD& pad) {
    int mask=pad.wButtons&~(RF_PAD_L2|RF_PAD_R2);
    if (pad.bLeftTrigger>128) mask|=RF_PAD_L2;
    if (pad.bRightTrigger>128) mask|=RF_PAD_R2;
    return mask;
}
// All XInput buttons fit in a WORD. Distinguish a neutral sample from
// a paused input stream when the game stops polling in the background.
constexpr unsigned noSample=0x10000;
constexpr unsigned previousTab=0x20000, nextTab=0x40000;
std::atomic<unsigned> buttons{noSample};

// One temporary owner, using the same device and suppression path as
// field settings. An overlay that stops drawing cannot strand the menu.
struct OverlaySession {
    static constexpr uint64_t timeout=8000;
    std::mutex mutex;
    uint64_t token{};
    std::atomic<uint64_t> until{};
    RF_OverlayPad pad{};
    uint64_t disconnectedAt{};
    ControllerCursor cursor{};
    float height{};
    bool pending{};
    std::atomic<bool> controller{}, raw{};

    bool Active() const {
        const auto deadline=until.load();
        return deadline && GetTickCount64()<deadline;
    }
    bool Record(const XINPUT_GAMEPAD* input,bool disconnected=false) {
        if (!Active()) return false;
        std::lock_guard<std::mutex> lock(mutex);
        if (!Active() || !controller) return false;
        if (input) disconnectedAt=0;
        else if (disconnected && !disconnectedAt && pad.connected) disconnectedAt=GetTickCount64();
        pad=input ? RF_OverlayPad{1,input->wButtons,input->bLeftTrigger,input->bRightTrigger,
            input->sThumbLX,input->sThumbLY,input->sThumbRX,input->sThumbRY} : RF_OverlayPad{};
        return true;
    }
} overlay;

// Requests can originate on a renderer thread. Only the game thread may
// resolve a controller, touch a widget, or change a menu.
std::atomic<bool> cursorPump{};
std::atomic<uint64_t> cursorRequest{};
thread_local Obj titleOwner{};

unsigned MenuButtons(const XINPUT_GAMEPAD& pad) {
    unsigned mask=pad.wButtons;
    if (pad.bLeftTrigger>128) mask|=previousTab;
    if (pad.bRightTrigger>128) mask|=nextTab;
    if (pad.sThumbLY>18000) mask|=XINPUT_GAMEPAD_DPAD_UP;
    if (pad.sThumbLY<-18000) mask|=XINPUT_GAMEPAD_DPAD_DOWN;
    if (pad.sThumbLX>18000) mask|=XINPUT_GAMEPAD_DPAD_RIGHT;
    if (pad.sThumbLX<-18000) mask|=XINPUT_GAMEPAD_DPAD_LEFT;
    return mask;
}

using AnalogEvent=bool(*)(void*,uint64_t,int,float);
using ButtonEvent=bool(*)(void*,uint64_t,int,bool);
AnalogEvent sendAnalog{};
ButtonEvent sendPress{},sendRelease{};
mcm::VirtualKeys virtualKeys;
NativePad native;
std::atomic<bool> nativeReady{}, nativeCapture{};

bool NativeAnalog(void*,uint64_t,int,float);
bool NativePress(void*,uint64_t,int,bool);
bool NativeRelease(void*,uint64_t,int,bool);
void** controllerSlots{};

bool NativeAvailable() {
    if (!nativeReady) return false;
    if (controllerSlots && (controllerSlots[0]!=reinterpret_cast<void*>(NativeAnalog) ||
        controllerSlots[1]!=reinterpret_cast<void*>(NativePress) ||
        controllerSlots[2]!=reinterpret_cast<void*>(NativeRelease))) {
        nativeReady=false;
        nativeCapture=false;
        Trace("Controller dispatch changed, using XInput");
        return false;
    }
    return true;
}

bool Capturing() {
    return capturePad || keyboardPad || bindingPad || (overlay.Active() && overlay.controller && !overlay.raw);
}

void PublishNative() {
    const auto pad=MappedPad(native.pad,NativeAcceptRight());
    const bool typing=bindingPad || keyboardPad || overlay.Record(&pad);
    buttons=typing ? noSample : MenuButtons(pad);
}

// Only the game thread reads Slate state. The XInput import needs just
// the routing flag, and the render thread gets the locked overlay sample.
void StartNativeCapture() {
    nativeCapture=NativeAvailable() && (native.Recent(GetTickCount64()) || (nativeCapture && overlay.Active() && capturePad));
    if (nativeCapture) PublishNative();
}

NativePad::Control* Lookup(uint64_t id) {
    if (!id) return nullptr;
    for (auto& key:native.controls) {
        if (key.name==id) return &key;
        if (key.name) continue;
        char name[96]{};
        if (!rebirth_addr::live_name(uint32_t(id),uint32_t(id>>32),name,sizeof name)) return nullptr;
        key=NativePad::Decode(id,name);
        return &key;
    }
    return nullptr;
}

bool RouteController(void* self,uint64_t id,int user,float value,bool analog,bool repeat) {
    if (!NativeAvailable() || user<0 || (overlay.Active() && overlay.raw)) return false;
    if (!std::isfinite(value)) return Capturing();
    const bool capture=Capturing();
    if (!capture) nativeCapture=false;
    if (capture && nativeCapture && native.owner!=user) return false;
    auto key=Lookup(id);
    if (!key) return capture;
    const bool known=analog ? key->axis!=NativePad::None : key->button!=0;
    if (native.owner!=user) {
        if (!known || (analog ? std::abs(value)<.25f : !value || repeat)) return capture;
        native.owner=user;
        native.pad={};
        for (auto& control:native.controls) control.held=control.blocked=control.forwarded=false;
    }
    const bool first=!native.last;
    if (known) native.last=GetTickCount64();
    if (first && native.last) Trace("Native controller events received user=%d",user);
    if (capture && !nativeCapture && known) nativeCapture=true;
    if (capture) {
        // Cancel only states that actually reached Slate before capture.
        // Never forward a release for a press owned entirely by reLink.
        for (auto& held:native.controls) {
            if (!held.forwarded) continue;
            held.forwarded=false;
            held.blocked=held.held;
            if (held.axis!=NativePad::None) sendAnalog(self,held.name,user,0);
            else sendRelease(self,held.name,user,false);
        }
    }
    if (known) native.Update(*key,value);
    else key->held=analog ? std::abs(value)>.1f : value!=0;
    const bool consume=native.Consume(*key,capture);
    if (!consume) key->forwarded=known && value!=0;
    if (capture && known) PublishNative();
    return consume;
}

bool NativeAnalog(void* self,uint64_t name,int user,float value) {
    return RouteController(self,name,user,value,true,false) || sendAnalog(self,name,user,value);
}
bool NativePress(void* self,uint64_t name,int user,bool repeat) {
    return RouteController(self,name,user,1,false,repeat) || sendPress(self,name,user,repeat);
}
bool NativeRelease(void* self,uint64_t name,int user,bool repeat) {
    return RouteController(self,name,user,0,false,repeat) || sendRelease(self,name,user,repeat);
}

bool InstallController() {
    const auto route=mcm::FindController();
    if (!route) return false;
    if (route.external) Trace("Controller input chaining existing native callbacks");
    controllerSlots=route.slots;
    DWORD error{};
    auto install=[&](int i,void* expected,auto callback,auto& next) {
        const bool ok=hooks::Install(route.slots+i,expected,callback,next,route.external,error);
        if (error) Trace("Could not restore native input protection error=%lu",error);
        return ok && !error;
    };
    // Partially installed callbacks only forward to their original handlers.
    return install(0,route.analog,NativeAnalog,sendAnalog) &&
           install(1,route.press,NativePress,sendPress) &&
           install(2,route.release,NativeRelease,sendRelease);
}

// PauseMenu is owned by the game. Only isolate input while browsing, then
// wait for the closing press to clear so it cannot also trigger a field action.
DWORD WINAPI FieldPad(DWORD index,XINPUT_STATE* state) noexcept {
    const auto result=readPad(index,state);
    if (index || !state) return result;
    fallbackButtons=result==ERROR_SUCCESS ? PhysicalButtons(state->Gamepad) : 0;
    fallbackSample=GetTickCount64();
    // Leave hardware samples intact upstream when Slate owns suppression.
    if (nativeCapture && Capturing() && NativeAvailable()) return result;
    thread_local WORD heldButtons{};
    thread_local bool left{},right{},lt{},rt{};
    thread_local DWORD packet{};
    if (result!=ERROR_SUCCESS) {
        overlay.Record(nullptr,result==ERROR_DEVICE_NOT_CONNECTED);
        heldButtons=0;
        left=right=lt=rt=false;
        buttons=noSample;
        return result;
    }
    const bool mappedInput=capturePad || (overlay.Active() && !overlay.raw);
    const auto mapped=MappedPad(state->Gamepad,mappedInput && NativeAcceptRight());
    const bool typing=bindingPad || keyboardPad.load() || overlay.Record(&mapped);
    const bool active=typing || capturePad.load();
    auto& pad=state->Gamepad;
    if (active) {
        buttons=typing ? noSample : MenuButtons(mapped);
        heldButtons=pad.wButtons;
        left=right=lt=rt=true;
    }
    if (active || heldButtons || left || right || lt || rt) {
        // Suppress only controls still held across dismissal. A drifting
        // stick must never prevent a fresh button press from reaching play.
        heldButtons&=pad.wButtons;
        pad.wButtons&=WORD(~heldButtons);
        auto stick=[](bool& held,SHORT& x,SHORT& y,int deadzone) {
            if (!held) return;
            held=std::abs(int(x))>deadzone || std::abs(int(y))>deadzone;
            x=y=0;
        };
        stick(left,pad.sThumbLX,pad.sThumbLY,XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
        stick(right,pad.sThumbRX,pad.sThumbRY,XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE);
        auto trigger=[](bool& held,BYTE& value) {
            if (!held) return;
            held=value>XINPUT_GAMEPAD_TRIGGER_THRESHOLD;
            value=0;
        };
        trigger(lt,pad.bLeftTrigger);
        trigger(rt,pad.bRightTrigger);
        ++packet;
    }
    state->dwPacketNumber+=packet;
    return result;
}

// Steam imports XInput by ordinal. Match against the loaded provider's
// export instead of assuming every proxy uses the same ordinal.
bool PadImport(HMODULE module, FARPROC expected, const unsigned char* base, ULONG_PTR name) {
    if (IMAGE_SNAP_BY_ORDINAL(name))
        return expected && GetProcAddress(module,MAKEINTRESOURCEA(IMAGE_ORDINAL(name)))==expected;
    const auto entry = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base+name);
    return !std::strcmp(entry->Name,"XInputGetState");
}

bool ConnectPad() {
    auto module=GetModuleHandleW(L"xinput1_3.dll");
    if (!module) return false;
    const auto expected=GetProcAddress(module,"XInputGetState");
    auto base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    ULONG bytes{};
    auto imports=static_cast<IMAGE_IMPORT_DESCRIPTOR*>(
        ImageDirectoryEntryToData(base,TRUE,IMAGE_DIRECTORY_ENTRY_IMPORT,&bytes));
    if (!imports || !expected) return false;
    void** match{};
    void* observed{};
    for (size_t i=0;i<bytes/sizeof(*imports) && imports[i].Name;++i) {
        if (_stricmp(reinterpret_cast<char*>(base+imports[i].Name),"XINPUT1_3.dll")) continue;
        auto slot=reinterpret_cast<void**>(base+imports[i].FirstThunk);
        const auto names = imports[i].OriginalFirstThunk ?
            reinterpret_cast<const IMAGE_THUNK_DATA*>(base+imports[i].OriginalFirstThunk) : nullptr;
        for (int j=0;j<64;++j) {
            auto current = slot[j];
            if (!current) break;
            if (names) {
                const auto name = names[j].u1.AddressOfData;
                if (!name) break;
                if (!PadImport(module,expected,base,name)) continue;
            } else if (current!=reinterpret_cast<void*>(expected)) continue;
            if (match) return false;
            match=slot+j;
            observed=current;
        }
    }
    if (!match) return false;
    const bool external = observed != reinterpret_cast<void*>(expected);
    DWORD error{};
    const bool installed = hooks::Install(match, observed, &FieldPad, readPad, external, error);
    if (error) Trace("Could not restore XInput protection error=%lu", error);
    if (installed && external) Trace("Field input chained through existing XInput callback");
    return installed;
}

Key Button(unsigned mask) {
    if (mask&XINPUT_GAMEPAD_START) return Key::Close;
    if (mask&XINPUT_GAMEPAD_B) return Key::Back;
    if (mask&XINPUT_GAMEPAD_A) return Key::Confirm;
    if (mask&XINPUT_GAMEPAD_RIGHT_THUMB) return Key::Keyboard;
    if (mask&XINPUT_GAMEPAD_LEFT_SHOULDER) return Key::World;
    if (mask&XINPUT_GAMEPAD_X) return Key::Reset;
    if (mask&XINPUT_GAMEPAD_Y) return Key::View;
    if (mask&XINPUT_GAMEPAD_DPAD_UP) return Key::Up;
    if (mask&XINPUT_GAMEPAD_DPAD_DOWN) return Key::Down;
    if (mask&XINPUT_GAMEPAD_DPAD_LEFT) return Key::Left;
    if (mask&XINPUT_GAMEPAD_DPAD_RIGHT) return Key::Right;
    const auto triggers=mask&(previousTab|nextTab);
    if (triggers==previousTab) return Key::PreviousTab;
    if (triggers==nextTab) return Key::NextTab;
    return Key::None;
}

Key Keyboard(WPARAM key) {
    switch (key) {
        case VK_ESCAPE: return Key::Back;
        case VK_RETURN: return Key::Confirm;
        case VK_F2: return Key::Keyboard;
        case VK_F3: return Key::World;
        case 'Q': return Key::PreviousTab;
        case 'E': return Key::NextTab;
        case 'G': return Key::Reset;
        case 'R':
        case VK_TAB: return Key::View;
        case VK_LEFT: return Key::Left;
        case VK_RIGHT: return Key::Right;
        case VK_UP: return Key::Up;
        case VK_DOWN: return Key::Down;
        default: return Key::None;
    }
}

struct FieldSession {
    HWND window{};
    bool neutral{};
    Key previous{};
    uint64_t repeat{};
    UINT_PTR timer{};
    Obj owner{},map{},menu{},combat{},options{};
    std::string identity;
    uint64_t layout{},check{};
    bool busy{},showing{},wantOpen{},restartIndex{},indexing{};
    Pause pause;
    WorldStrip strip;
    std::wstring title,value,hint;
    void RestoreMenu() {
        strip.Clear(options);
        if (showing && !layout) FieldHud(owner,options,true);
        Trace("Live settings Show World off");
    }
    void RefreshStrip(bool opening=false) {
        if (!showing || layout || (!opening && !strip.panel)) return;
        std::wstring nextTitle,nextValue,nextHint;
        if (!mcm::FieldWorldLine(options,nextTitle,nextValue,nextHint)) {
            if (strip.panel) RestoreMenu();
            return;
        }
        if (!opening && title==nextTitle && value==nextValue && hint==nextHint) return;
        title=std::move(nextTitle);
        value=std::move(nextValue);
        hint=std::move(nextHint);
        if (opening) FieldHud(owner,options,false);
        if (!strip.Show(owner,options,title,value,hint)) {
            Trace("Live settings Show World unavailable");
            RestoreMenu();
        } else if (opening) Trace("Live settings Show World on");
    }
    bool Available() {
        // Validate the owner and read current game state on each request.
        rebirth_addr::FieldReadBatch reads;
        WidgetBatch widgets;
        if (!owner || !IsA(owner,"EndFieldCommandMenu") || identity!=Name(owner)) return false;
        uint8_t field{},closed{},during{},battle{};
        return Invoke(map,"EndFieldAPI","IsEnableFieldFullScreenMainMenu",&field,1) && field &&
            Invoke(menu,"EndMenuAPI","IsPauseMenuClosed",&closed,1) && closed &&
            Invoke(map,"EndFieldAPI","IsDuringBattle",&during,1) && !during &&
            Invoke(combat,"EndBattleAPI","IsInBattle",&battle,1) && !battle;
    }
    void Close() {
        wantOpen=false;
        pause={};
        if (showing) {
            showing=false;
            capturePad=false;
            if (strip.panel) strip.Clear(options);
            mcm::CloseFieldOptions(options);
            FieldHud(owner,options,false);
            RemoveFieldOptions(options);
            layout=0;
            Trace("Live settings closed");
        }
    }
    void Open() {
        wantOpen=false;
        if (showing || !Available()) return;
        neutral=false;
        previous=Key::None;
        buttons=noSample;
        capturePad=true;
        StartNativeCapture();
        showing=true;
        rebirth_addr::LiveReadBatch reads;
        WidgetBatch widgets;
        using Clock=std::chrono::steady_clock;
        const auto start=Clock::now();
        const bool created=CreateFieldOptions(owner,options);
        const auto ready=Clock::now();
        if (!created || !mcm::OpenFieldOptions(options)) {
            Trace("Live settings unavailable created=%d",created);
            return Close();
        }
        layout=GetTickCount64()+100;
        using Ms=std::chrono::duration<double,std::milli>;
        Trace("Live settings opened native create=%.2fms browser=%.2fms",
              Ms(ready-start).count(),Ms(Clock::now()-ready).count());
    }
    void Press(Key key,bool controller) {
        if (!showing || key==Key::None) return;
        if (!Available() || key==Key::Close) return Close();
        if (key==Key::World && strip.panel) return RestoreMenu();
        if (!mcm::FieldKey(options,key,controller)) return Close();
        RefreshStrip(key==Key::World);
    }
    void Tick() {
        const auto now=GetTickCount64();
        if (!owner) return Close();
        // Field setup starts one incremental scan. No state queries or
        // object walks are needed once the HUD is ready and input is idle.
        if (restartIndex || indexing) {
            indexing=IndexFieldHud(restartIndex,showing && !layout && !strip.panel);
            restartIndex=false;
        }
        if (wantOpen) {
            Open(); // Revalidate immediately before creating the menu.
            check=now+100;
        } else if ((showing || pause.pending) && now>=check) {
            check=now+100;
            if (!Available()) return Close();
        }
        if (!showing) return;
        if (layout && now>=layout) {
            layout=0;
            Bounds bounds{};
            auto list=Find(Find(options,"LeftMenu"),"LeftMenu_ScrollBox");
            bool drawn=PaintedBounds(list,bounds);
            Trace("Live settings painted=%d x=%.1f y=%.1f w=%.1f h=%.1f",drawn,bounds.x,bounds.y,bounds.width,bounds.height);
            if (!drawn || bounds.x+bounds.width<=0 || bounds.y+bounds.height<=0) return Close();
            const auto before=std::chrono::steady_clock::now();
            rebirth_addr::LiveReadBatch reads;
            FieldHud(owner,options,true);
            Trace("Live settings HUD %.2fms",std::chrono::duration<double,std::milli>(
                  std::chrono::steady_clock::now()-before).count());
        }
        // Mouse-wheel slider updates can arrive outside the field key path.
        if (strip.panel) RefreshStrip();
        if (OverlayActive() || bindingPad) { neutral=false; previous=Key::None; return; }
        const auto sample=nativeCapture && NativeAvailable() && !keyboardPad ?
            MenuButtons(MappedPad(native.pad,NativeAcceptRight())) : buttons.exchange(noSample);
        if (sample==noSample) return;
        const auto key=Button(sample);
        if (key==Key::None) neutral=true;
        const bool arrow=key>=Key::Up && key<=Key::Right;
        if (neutral && (key!=previous || (arrow && now>=repeat))) {
            repeat=now+(key==previous ? 100 : 350);
            Press(key,true);
        }
        previous=key;
    }
};
thread_local FieldSession hud;

// Called from the game's field update. Only defer a request Rebirth has
// already accepted. Return it to that same branch once on a short release.
bool FieldPause() {
    const auto request=reinterpret_cast<Action>(binding.pressed)();
    if (!hud.owner) return request;
    if (hud.showing || hud.wantOpen) return false;
#ifdef RF_FIELD_MENU_TEST
    // Test DLL only. Ask the game to take its own short-press branch once,
    // after the field has settled. Never generate a system key or pad event.
    static const auto ready=GetTickCount64()+5500;
    static bool sent{};
    if (!sent && GetTickCount64()>=ready && hud.Available()) {
        sent=true;
        Trace("FieldMenu test: requested game menu");
        return true;
    }
#endif
    if (!request && !hud.pause.pending) return false;
    if (OverlayActive()) return false;
    if (!hud.pause.pending) {
        // Only defer a real native Pause event in an eligible field.
        // A failed lookup must leave the original game request intact.
        try {
            if (hud.busy || !hud.Available()) return request;
        } catch (...) { return request; }
        hud.check=GetTickCount64()+100;
    }
    NativeKey key{};
    std::memcpy(&key.name,reinterpret_cast<const void*>(binding.key),sizeof key.name);
    const bool down=reinterpret_cast<Down>(binding.down)(key);
    const auto result=hud.pause.Sample(request,down,GetTickCount64());
    if (result==Gesture::Open) hud.wantOpen=true;
    return result==Gesture::Pause;
}

bool InstallPause() {
    if (binding) return true;
    auto route=mcm::FindPauseAction();
    if (!route) return false;
    uint32_t name[2]{};
    char label[64]{};
    std::memcpy(name,reinterpret_cast<const void*>(route.key),sizeof name);
    if (!rebirth_addr::live_name(name[0],name[1],label,sizeof label) || std::strcmp(label,"PauseMenu")) {
        Trace("Live pause action mismatch name=%s",label);
        return false;
    }
    PrepareNativePad();
    if (!readPad && !ConnectPad() && !nativeReady) return false;
    auto relay=AllocateRelay();
    if (!relay) return false;
    CallSite call{route.site,5};
    DWORD old{};
    if (call.Prepare(relay,reinterpret_cast<uintptr_t>(FieldPause)) &&
        VirtualProtect(relay,4096,PAGE_EXECUTE_READ,&old) &&
        FlushInstructionCache(GetCurrentProcess(),relay,16) && call.Open()) {
        int32_t displacement{};
        std::memcpy(&displacement,call.before+1,4);
        if (call.before[0]==0xe8 && route.site+5+displacement==route.pressed &&
            rebirth_addr::bytes_are(route.site,call.before,5)) {
            binding=route;
            call.Publish();
        }
        call.Close();
    }
    if (!binding) VirtualFree(relay,0,MEM_RELEASE);
    return bool(binding);
}

// The field browser follows the highlighted row. Match the native mouse
// glyphs for Confirm and Back only while the overlay owns foreground input.
Key MouseButton(UINT message) {
    if (message == WM_LBUTTONDOWN) return Key::Confirm;
    if (message == WM_RBUTTONDOWN) return Key::Back;
    return Key::None;
}

bool ShortcutsAllowed() {
    return !bindingPad && !keyboardPad && !hud.showing && !hud.wantOpen && !OverlayActive() &&
        hud.window && GetForegroundWindow()==hud.window && !mcm::ModsOpenForOverlay();
}

int Modifiers() {
    return ((GetKeyState(VK_CONTROL)&0x8000) ? RF_KEY_CTRL : 0) |
        ((GetKeyState(VK_SHIFT)&0x8000) ? RF_KEY_SHIFT : 0) |
        ((GetKeyState(VK_MENU)&0x8000) ? RF_KEY_ALT : 0);
}

// Streamline 2.8 PCLStatsPingThreadProc posts F13-F15 with no scan code.
// Leave those latency markers with the game, even during shortcut capture.
bool LatencyPing(UINT msg,WPARAM key,LPARAM data) {
    if (key<VK_F13 || key>VK_F15) return false;
    const auto bits=static_cast<uint32_t>(data);
    return (msg==WM_KEYDOWN && bits==0x00000001u) ||
           (msg==WM_KEYUP && bits==0xc0000001u);
}

// Let releases reach the game, including the key that opened the menu.
// Ignore repeats after dismissal until a fresh down event.
LRESULT CALLBACK FieldKeys(HWND hwnd,UINT msg,WPARAM key,LPARAM data,UINT_PTR id,DWORD_PTR) {
    if (LatencyPing(msg,key,data)) {
        static thread_local bool reported{};
        if (!reported && msg==WM_KEYDOWN) {
            reported=true;
            Trace("MCM bypassed scanless F%u latency marker",unsigned(key-VK_F1+1));
        }
        return DefSubclassProc(hwnd,msg,key,data);
    }
    static thread_local bool consumed[256]{};
    if (msg==WM_NCDESTROY || msg==WM_KILLFOCUS) {
        std::memset(consumed,0,sizeof consumed);
        if (msg==WM_NCDESTROY) {
            RemoveWindowSubclass(hwnd,FieldKeys,id);
            hud.window=nullptr;
            hud.Close();
            hud.owner=0;
        }
    }
    const bool down=msg==WM_KEYDOWN || msg==WM_SYSKEYDOWN;
    const bool up=msg==WM_KEYUP || msg==WM_SYSKEYUP;
    if (up && key<256) consumed[key]=false;
    const bool repeat=(data&(1LL<<30))!=0;
    if (bindingPad && GetForegroundWindow()==hwnd) {
        if (msg==WM_CHAR || msg==WM_SYSCHAR) return 0;
        if ((down || up) && key<256 && !(msg==WM_SYSKEYDOWN && key==VK_F4)) {
            try { mcm::BindingKey(int(key),Modifiers(),down,down && repeat); }
            catch (...) { CaptureBinding(false); hud.Close(); }
            if (down) { consumed[key]=true; return 0; }
        }
    }
    if (down && key<256 && !hud.showing) {
        if (consumed[key] && repeat) return 0;
        consumed[key]=false;
        if (!repeat && (mcm::pages::devices&RF_PAGE_KEYBOARD) && ShortcutsAllowed() &&
            mcm::pages::Trigger(RF_PAGE_KEYBOARD,int(key)|Modifiers())) {
            consumed[key]=true;
            return 0;
        }
    }
    if (OverlayActive()) return DefSubclassProc(hwnd,msg,key,data);
    if (hud.showing && GetForegroundWindow()==hwnd) {
        Key input=Key::None;
        if (msg==WM_KEYDOWN) {
            if (!hud.busy && mcm::ToolTyping(hud.options)) {
                BYTE state[256]{};
                wchar_t value[8]{};
                if (key==VK_BACK || (GetKeyboardState(state) && !(state[VK_CONTROL]&128) &&
                    !(state[VK_MENU]&128) && ToUnicode(UINT(key),UINT(data>>16)&255,state,value,8,4)==1 &&
                    value[0]>=32 && value[0]!=127)) {
                    hud.busy=true;
                    try { mcm::ToolText(hud.options,key==VK_BACK ? L'\b' : value[0]); } catch (...) { hud.Close(); }
                    hud.busy=false;
                    return 0;
                }
            }
            if (key<256) consumed[key]=true;
            input=Keyboard(key);
            if (repeat && (input<Key::Up || input>Key::Right)) return 0;
        } else if (msg==WM_CHAR || (msg>=WM_LBUTTONDOWN && msg<=WM_MOUSELAST)) {
            input=MouseButton(msg);
            if (msg==WM_MOUSEWHEEL) input=GET_WHEEL_DELTA_WPARAM(key)>0 ? Key::Up : Key::Down;
        } else return DefSubclassProc(hwnd,msg,key,data);
        if (!hud.busy && input!=Key::None) {
            hud.busy=true;
            try { hud.Press(input,false); } catch (...) { hud.Close(); }
            hud.busy=false;
        }
        return 0;
    }
    return DefSubclassProc(hwnd,msg,key,data);
}

void AttachKeyboard() {
    if (hud.window) return;
    auto window=GetActiveWindow();
    if (window && GetForegroundWindow()==window &&
        GetWindowThreadProcessId(window,nullptr)==GetCurrentThreadId() &&
        SetWindowSubclass(window,FieldKeys,1,0)) hud.window=window;
}

void CALLBACK PollField(HWND,UINT,UINT_PTR,DWORD) {
    if (hud.busy) return;
    hud.busy=true;
    try {
        if (cursorRequest.load()) ServiceCursorRequest();
        if (mcm::pages::devices || bindingPad) {
            AttachKeyboard();
            const auto now=GetTickCount64();
            const int mask=NativeAvailable() && (nativeCapture || native.Recent(now)) ?
                PhysicalButtons(native.pad) : fallbackButtons.load();
            const int edge=shortcuts.Sample(mask,!bindingPad);
            if (bindingPad) mcm::BindingPad(mask,NativeAcceptRight() ? RF_PAD_BOTTOM : RF_PAD_RIGHT_FACE,
                now,hud.window && GetForegroundWindow()==hud.window);
            else if (edge && (mcm::pages::devices&RF_PAGE_CONTROLLER) && ShortcutsAllowed())
                mcm::pages::Trigger(RF_PAGE_CONTROLLER,edge);
        }
        if (hud.owner) {
            AttachKeyboard();
            if (hud.restartIndex || hud.indexing || hud.pause.pending || hud.wantOpen || hud.showing)
                hud.Tick();
        }
    } catch (...) { hud.Close(); }
    hud.busy=false;
}

}

void PrepareNativePad() {
    static std::once_flag once;
    std::call_once(once,[] {
        virtualKeys=mcm::FindVirtualKeys();
        nativeReady=InstallController();
        Trace("Controller input native=%d virtualKeys=%d",int(nativeReady.load()),int(bool(virtualKeys)));
    });
}

bool GamePadDirections(unsigned& mask) {
    // A stale sample is neutral so a lost release cannot keep paging.
    mask=GetTickCount64()-fallbackSample.load()<150 ? fallbackButtons.load()&0xf : 0;
    return true;
}

bool NativePadDirections(unsigned& mask) {
    if (!NativeAvailable() || !native.Recent(GetTickCount64())) return false;
    mask=native.pad.wButtons&0xf;
    return true;
}

bool NativeAcceptRight() {
    if (!virtualKeys) return false;
    auto name=[](uintptr_t address) {
        uint64_t value{};
        std::memcpy(&value,reinterpret_cast<const void*>(address),sizeof value);
        return value;
    };
    const auto right=name(virtualKeys.right), bottom=name(virtualKeys.bottom);
    return right && bottom && right!=bottom && name(virtualKeys.accept)==right &&
           name(virtualKeys.back)==bottom;
}

bool OverlayActive() { return overlay.Active(); }

static uint64_t ReserveOverlay(bool pending,bool controller,bool requested=false) {
    std::lock_guard<std::mutex> lock(overlay.mutex);
    if (keyboardPad || bindingPad || overlay.Active()) return 0;
    overlay.pad={};
    overlay.disconnectedAt=0;
    overlay.cursor={};
    overlay.height=0;
    overlay.pending=pending;
    overlay.controller=controller;
    overlay.raw=!pending;
    buttons=noSample;
    ++overlay.token;
    overlay.until=GetTickCount64()+OverlaySession::timeout;
    if (requested) cursorRequest=overlay.token;
    return overlay.token;
}

static void StartPointerCapture() {
    StartNativeCapture();
    Trace("Overlay controller native=%d acceptRight=%d",int(nativeCapture.load()),int(NativeAcceptRight()));
}

static uint64_t AcquireOverlay(bool pending,bool controller) {
    if (keyboardPad || (controller && !readPad && !ConnectPad() && !(pending && nativeReady))) return 0;
    const auto token=ReserveOverlay(pending,controller);
    if (token) hud.neutral=false;
    if (token && pending && controller) StartPointerCapture();
    return token;
}

extern "C" __declspec(dllexport) uint64_t RF_RequestOverlayCursor(uint32_t version) {
    if (version!=RF_OVERLAY_UI_V1 || !cursorPump || capturePad) return 0;
    return ReserveOverlay(true,false,true);
}

static uint64_t BeginOverlay() { return AcquireOverlay(false,true); }

static int SampleOverlay(uint64_t token, RF_OverlayPad* pad) {
    if (!token || !pad) return 0;
    std::lock_guard<std::mutex> lock(overlay.mutex);
    if (overlay.token!=token || !overlay.Active()) return 0;
    *pad=overlay.pad;
    overlay.until=GetTickCount64()+OverlaySession::timeout;
    return 1;
}

static int OwnsOverlay(uint64_t token) {
    std::lock_guard<std::mutex> lock(overlay.mutex);
    return token && overlay.token==token && overlay.Active();
}

static void EndOverlay(uint64_t token) {
    std::lock_guard<std::mutex> lock(overlay.mutex);
    if (token && overlay.token==token) overlay.until=0;
}

// Native input reports changes, so an idle pad is indistinguishable from
// a silent one. Confirm that the last gamepad left the Windows device list.
// No raw input registration is needed, and we never read device reports.
static int GamepadCount() {
    UINT count{};
    if (GetRawInputDeviceList(nullptr,&count,sizeof(RAWINPUTDEVICELIST))!=0 || count>4096) return -1;
    if (!count) return 0;
    std::vector<RAWINPUTDEVICELIST> devices(count);
    const auto found=GetRawInputDeviceList(devices.data(),&count,sizeof(RAWINPUTDEVICELIST));
    if (found>devices.size()) return -1;
    int pads=0;
    for (UINT i=0;i<found;++i) {
        if (devices[i].dwType!=RIM_TYPEHID) continue;
        RID_DEVICE_INFO info{};
        UINT size=info.cbSize=sizeof(info);
        if (GetRawInputDeviceInfoW(devices[i].hDevice,RIDI_DEVICEINFO,&info,&size)==UINT(-1)) return -1;
        if (info.hid.usUsagePage==1 && (info.hid.usUsage==4 || info.hid.usUsage==5)) ++pads;
    }
    return pads;
}

struct DevicePresence {
    bool seen{};
    uint64_t check{},missing{};
    bool Lost(int count,uint64_t now) {
        check=now+500;
        if (count>0) seen=true;
        if (!seen || count!=0) { missing=0; return false; }
        if (!missing) missing=now;
        return now-missing>=500;
    }
};

// Only the game thread owns native widgets. Defer teardown until after
// the action returns, and keep the renderer waiting until Mods has closed.
struct OverlayGuide {
    UINT_PTR timer{};
    uint64_t token{};
    bool field{}, controller{}, opened{};
    Obj editorOwner{};
    DevicePresence devices;
    Footer footer;
    void Clear() {
        if (timer) KillTimer(nullptr,timer);
        footer.Clear();
        *this={};
    }
};
static thread_local OverlayGuide guide;

static void CALLBACK UpdateOverlay(HWND,UINT,UINT_PTR timer,DWORD) {
    if (!timer || timer!=guide.timer) return;
    try {
        if (!OwnsOverlay(guide.token)) return guide.Clear();
        const auto now=GetTickCount64();
        if (guide.controller && now>=guide.devices.check && guide.devices.Lost(GamepadCount(),now) && nativeCapture) {
            // Clear stale held inputs before a controller can reconnect.
            native={};
            nativeCapture=false;
            std::lock_guard<std::mutex> lock(overlay.mutex);
            if (overlay.token==guide.token) overlay.controller=false;
        }
        if (guide.editorOwner && (guide.editorOwner!=(hud.owner ? hud.owner : titleOwner) ||
            (!guide.opened && !IsA(guide.editorOwner,hud.owner ? "EndFieldCommandMenu" : "EndStartMenu")))) {
            EndOverlay(guide.token);
            return guide.Clear();
        }
        if (guide.opened || hud.busy) return;
        const auto menu=guide.editorOwner ? 0 : guide.field ? hud.options : mcm::LeaveModsForOverlay();
        if ((!guide.editorOwner && !menu) || (guide.field && !hud.showing)) {
            EndOverlay(guide.token);
            return guide.Clear();
        }
        if (guide.controller) {
            guide.footer.ShowOn(menu,guide.editorOwner ? guide.editorOwner : guide.field ? hud.owner : 0,
                L"<button=LS>\u00a0Move   <button=L2>\u00a0Slow   <button=RS>\u00a0Scroll   "
                L"<button=R3>\u00a0Middle-click   <button=decide>\u00a0Click/Drag   "
                L"<button=square>\u00a0Right-click   <button=cancel>\u00a0Release",true);
        }
        if (guide.field) hud.Close();
        guide.opened=true;
        std::lock_guard<std::mutex> lock(overlay.mutex);
        if (overlay.token==guide.token) overlay.pending=false;
    } catch (...) {
        EndOverlay(guide.token);
        guide.Clear();
    }
}

static uint64_t StartGuide(uint64_t token,bool controller,Obj editorOwner=0) {
    if (!token) return 0;
    guide.Clear();
    guide.token=token;
    guide.editorOwner=editorOwner;
    guide.field=!editorOwner && hud.showing;
    guide.controller=controller;
    guide.timer=SetTimer(nullptr,0,16,UpdateOverlay);
    if (!guide.timer) {
        if (!editorOwner) EndOverlay(token);
        return 0;
    }
    return token;
}

static uint64_t BeginPointer() {
    const bool controller=mcm::OverlayFromController();
    return StartGuide(AcquireOverlay(true,controller),controller);
}

static void ServiceCursorRequest() {
    const auto token=cursorRequest.exchange(0);
    if (!OwnsOverlay(token)) return;
    const auto owner=hud.owner ? hud.owner : titleOwner;
    bool accepted=false;
    try {
        accepted=!keyboardPad && !hud.showing && !hud.wantOpen && !mcm::ModsOpenForOverlay() &&
            IsA(owner,hud.owner ? "EndFieldCommandMenu" : "EndStartMenu") &&
            (readPad || ConnectPad() || nativeReady) && StartGuide(token,true,owner);
    } catch (...) {}
    {
        std::lock_guard<std::mutex> lock(overlay.mutex);
        if (overlay.token!=token || !overlay.Active()) return;
        // A declined request releases the cursor without closing the editor.
        overlay.controller=accepted;
        if (!accepted) overlay.pending=false;
    }
    if (accepted) StartPointerCapture();
}

static int PointerFrame2D(uint64_t token, const RF_OverlayView* view, RF_OverlayPointer* out, int32_t* wheelX) {
    if (wheelX) *wheelX=0;
    std::lock_guard<std::mutex> lock(overlay.mutex);
    if (!token || overlay.token!=token || !overlay.Active()) return 0;
    if (!view || !out || !view->focused) {
        overlay.until=0;
        return RF_OVERLAY_CLOSED;
    }
    if (overlay.pending) return RF_OVERLAY_PENDING;
    // A transient poll error already releases drags. Sustained device
    // loss hands the editor back to the mouse until an explicit restart.
    if (!overlay.controller || view->mouseUsed ||
        (overlay.disconnectedAt && GetTickCount64()-overlay.disconnectedAt>=750)) {
        overlay.until=0;
        return RF_OVERLAY_RELEASED;
    }
    overlay.height=view->height;
    if (!overlay.cursor.Frame(overlay.pad,*view,*out,wheelX)) {
        overlay.until=0;
        return overlay.cursor.close ? RF_OVERLAY_RELEASED : RF_OVERLAY_CLOSED;
    }
    overlay.until=GetTickCount64()+OverlaySession::timeout;
    return RF_OVERLAY_CURSOR;
}

static int PointerFrame(uint64_t token, const RF_OverlayView* view, RF_OverlayPointer* out) {
    return PointerFrame2D(token,view,out,nullptr);
}

// The service shares the original session, native input owner, and guide.
// Keep calls into the mod outside the lock, including on close and timeout.
static int BridgeInput(uint64_t token,const RF_OverlayView* view,const RF_OverlayTarget* target) {
    if (!bridge::Valid(target)) {
        EndOverlay(token);
        return RF_OVERLAY_CLOSED;
    }
    RF_OverlayPointer point{};
    int32_t wheelX{};
    const int result=PointerFrame2D(token,view,&point,&wheelX);
    if (result==RF_OVERLAY_CURSOR) bridge::Input(*target,point,wheelX);
    else if (result!=RF_OVERLAY_PENDING) target->release(target->context);
    return result;
}

static int BridgeFinish(uint64_t token,uint32_t openWindows,const RF_OverlayTarget* target) {
    if (!bridge::Valid(target)) {
        EndOverlay(token);
        return 0;
    }
    ControllerCursor cursor{};
    float height{};
    bool active{};
    {
        std::lock_guard<std::mutex> lock(overlay.mutex);
        if (token && token==overlay.token && overlay.Active()) {
            if (!openWindows) overlay.until=0;
            else {
                active=true;
                cursor=overlay.cursor;
                height=overlay.height;
            }
        }
    }
    if (!active) target->release(target->context);
    else if (cursor.visible) bridge::Draw(*target,cursor.x,cursor.y,height,cursor.Buttons()!=0);
    return active;
}

static int BridgeMouse(uint64_t token,const RF_OverlayMouse* event) {
    if (!event || event->size<sizeof(*event) || !OwnsOverlay(token)) return RF_MOUSE_FORWARD;
    return bridge::Mouse(*event);
}

extern "C" __declspec(dllexport) const RF_OverlayBridge* RF_GetOverlayBridge(uint32_t version) {
    static const RF_OverlayBridge api{sizeof(api),RF_OVERLAY_BRIDGE_V1,BridgeInput,BridgeFinish,BridgeMouse};
    return version==api.version ? &api : nullptr;
}

extern "C" __declspec(dllexport) const RF_OverlayUI* RF_GetOverlayUI(uint32_t version) {
    static const RF_OverlayUI api{sizeof(RF_OverlayUI),RF_OVERLAY_UI_V1,
        BeginPointer,PointerFrame,OwnsOverlay,EndOverlay,PointerFrame2D};
    return version==api.version ? &api : nullptr;
}

extern "C" __declspec(dllexport) const RF_OverlayInput* RF_GetOverlayInput(uint32_t version) {
    static const RF_OverlayInput api{sizeof(RF_OverlayInput),RF_OVERLAY_INPUT_V1,
        BeginOverlay,SampleOverlay,OwnsOverlay,EndOverlay};
    return version==api.version ? &api : nullptr;
}

// Reuse the same input owner for title Options and the live field menu.
// A keyboard dismissal must not also choose a result or leave the menu.
bool BindingActive() { return bindingPad; }

void CaptureBinding(bool active) {
    if (active && !readPad) ConnectPad();
    bindingPad=active;
    if (active) {
        AttachKeyboard();
        if (!hud.timer) hud.timer=SetTimer(nullptr,0,16,PollField);
        StartNativeCapture();
    }
    buttons=noSample;
    hud.neutral=false;
}

void CaptureKeyboardPad(bool active) {
    if (active && !readPad && !ConnectPad() && !nativeReady) {
        Trace("MCM Steam keyboard controller capture unavailable");
        return;
    }
    keyboardPad=active;
    if (active) StartNativeCapture();
    buttons=noSample;
    if (hud.showing) hud.neutral=false;
}

void LiveField(Obj context) noexcept {
    try {
        if (IsA(context,"EndStartMenu")) {
            if (!titleOwner && !readPad && (mcm::pages::devices&RF_PAGE_CONTROLLER)) ConnectPad();
            titleOwner=context;
            if (!hud.timer) hud.timer=SetTimer(nullptr,0,16,PollField);
            cursorPump=hud.timer!=0;
            PrepareNativePad();
            hud.Close();
            hud.owner=0;
            return;
        }
        if (mcm::startup::Safe() || !IsA(context,"EndFieldCommandMenu")) return;
        titleOwner=0;
        static const bool connected=[] {
            if (InstallPause()) {
                Trace("Live settings native PauseMenu connected");
                return true;
            }
            Trace("Live native pause or input capture unavailable");
            return false;
        }();
        if (!connected) return;
        if (!hud.timer) {
            hud.timer=SetTimer(nullptr,0,16,PollField);
            if (!hud.timer) return;
        }
        cursorPump=true;
        AttachKeyboard();
        if (hud.owner==context && hud.identity==Name(context)) {
            // The command widget can survive a rebuilt party or map HUD.
            if (!hud.indexing) hud.restartIndex=true;
            return;
        }
        hud.Close();
        hud.restartIndex=true;
        hud.check=0;
        hud.owner=context;
        hud.identity=Name(context);
        auto api=[](const char* type,const char* name) {
            int cursor{};
            return rebirth_addr::live_find_instance(type,name,cursor);
        };
        hud.map=api("EndFieldAPI","Default__EndFieldAPI");
        hud.menu=api("EndMenuAPI","Default__EndMenuAPI");
        hud.combat=api("EndBattleAPI","Default__EndBattleAPI");
        Trace("Live settings field ready owner=%s",Name(context));
    } catch (...) { hud.owner=0; hud.pause={}; }
}
}
