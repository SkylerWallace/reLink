// Exercise the real game-thread input path with an in-memory player and
// native menu stand-ins. No game, window, or physical controller required.
#include "../src/LiveSettings.cpp"
#include "../src/RegisteredPages.h"
#include "../src/ModBrowser.h"
#include "../sdk/Overlay.hpp"
#include <cstring>
#include <cassert>
#include <cstdio>
#include <thread>
using namespace settings::live;
namespace {
bool launchByPad{},guideVisible{};
bool modsOpen{};
int leaveCalls{};
bool battle{},worldAllowed=true,worldReady=true,hudHidden{},indexHidden{};
int opens{},closes{},readDepth{},widgetDepth{},checks{};
Key last{};
bool fromController{};
XINPUT_GAMEPAD player{};
bool request{},held{};
bool Request() { return request; }
DWORD WINAPI ReadPlayer(DWORD,XINPUT_STATE* state) noexcept {
    *state={};
    state->Gamepad=player;
    return ERROR_SUCCESS;
}
}
namespace rebirth_addr {
bool bytes_are(uintptr_t,const void*,size_t) { return false; }
bool live_name(uint32_t id,uint32_t,char* name,size_t size) {
    const char* keys[]{"","Gamepad_FaceButton_Bottom","Gamepad_FaceButton_Right","Gamepad_DPad_Left",
        "Gamepad_LeftX","Gamepad_RightTriggerAxis","Gamepad_RightY","Custom_Touch","Gamepad_RightThumbstick","Gamepad_RightX"};
    if (!id || id>=std::size(keys)) return false;
    strcpy_s(name,size,keys[id]);
    return true;
}
LiveReadBatch::LiveReadBatch() { ++readDepth; }
LiveReadBatch::~LiveReadBatch() { --readDepth; }
FieldReadBatch::FieldReadBatch() = default;
FieldReadBatch::~FieldReadBatch() = default;
uintptr_t live_find_instance(const char*,const char*,int32_t&) { return 1; }
}
namespace settings {
void Trace(const char*,...) {}
namespace mcm {
bool ToolTyping(uintptr_t) { return false; }
bool ToolText(uintptr_t,wchar_t) { return false; }
VirtualKeys FindVirtualKeys() { return {}; }
ControllerBinding FindController() { return {}; }
PauseBinding FindPauseAction() { return {}; }
namespace startup { bool Safe() noexcept { return false; } }
bool OverlayFromController() { return launchByPad; }
bool ModsOpenForOverlay() { return modsOpen; }
void BindingKey(int,int,bool,bool) {}
void BindingPad(int,int,uint64_t,bool) {}
uintptr_t LeaveModsForOverlay() { ++leaveCalls; return 99; }
bool OpenFieldOptions(uintptr_t) { ++opens; return true; }
bool FieldWorldLine(uintptr_t,std::wstring& title,std::wstring& value,std::wstring& hint) {
    title=L"Volume"; value=L"7"; hint=L"Show Menu"; return worldAllowed;
}
void CloseFieldOptions(uintptr_t) { ++closes; }
bool FieldKey(uintptr_t,Key key,bool controller) { last=key; fromController=controller; return key!=Key::Back; }
}
namespace ui {
WidgetBatch::WidgetBatch() { ++widgetDepth; }
WidgetBatch::~WidgetBatch() { --widgetDepth; }
bool IsA(Obj object,const char* type) {
    return object && !std::strcmp(type,object==91 ? "EndStartMenu" : "EndFieldCommandMenu");
}
const char* Name(Obj) { return "Command"; }
bool Invoke(Obj,const char*,const char* function,void* args,unsigned) {
    assert(readDepth && widgetDepth);
    ++checks;
    *static_cast<uint8_t*>(args)=!std::strcmp(function,"IsEnableFieldFullScreenMainMenu") ||
        !std::strcmp(function,"IsPauseMenuClosed") || battle;
    return true;
}
bool CreateFieldOptions(Obj,Obj& widget) { widget=2; return true; }
void RemoveFieldOptions(Obj& widget) { widget=0; }
void Footer::ShowOn(Obj menu,Obj field,const wchar_t* keys,bool cursor) {
    assert(cursor && wcsstr(keys,L"<button=LS>\u00a0Move") && wcsstr(keys,L"<button=RS>\u00a0Scroll"));
    assert(wcsstr(keys,L"<button=R3>\u00a0Middle-click") && !wcsstr(keys,L"Stick"));
    if (menu) assert(field==1);
    else assert(field==1 || field==91);
    assert(wcsstr(keys,L"<button=cancel>") && wcsstr(keys,L"<button=decide>"));
    guideVisible=true;
}
void Footer::Clear() { guideVisible=false; }
int slices{}, restarts{};
bool IndexFieldHud(bool restart,bool hide) {
    if (restart) ++restarts;
    indexHidden=hide;
    return ++slices%2!=0;
}
void FieldHud(Obj,Obj,bool hide) { hudHidden=hide; }
bool WorldStrip::Show(Obj,Obj,const std::wstring&,const std::wstring&,const std::wstring&) {
    panel=42;
    return worldReady;
}
void WorldStrip::Clear(Obj) { panel=0; }
Obj Find(Obj,const char*) { return 3; }
bool PaintedBounds(Obj,Bounds& bounds) { bounds.width=bounds.height=1; return true; }

bool IsDown(NativeKey key) { assert(key.name==99); return held; }

void NativeControllerTests() {
    static int presses{},releases{},moves{},zeros{};
    sendAnalog=[](void*,uint64_t,int,float x) { if (x) ++moves; else ++zeros; return false; };
    sendPress=[](void*,uint64_t,int,bool) { ++presses; return false; };
    sendRelease=[](void*,uint64_t,int,bool) { ++releases; return false; };
    auto down=[](int key,bool repeat=false) { return NativePress(nullptr,key,2,repeat); };
    auto up=[](int key) { return NativeRelease(nullptr,key,2,false); };
    auto axis=[](int key,float x) { return NativeAnalog(nullptr,key,2,x); };
    uint64_t accept=2,back=1,bottom=1,right=2;
    virtualKeys={uintptr_t(&accept),uintptr_t(&back),uintptr_t(&bottom),uintptr_t(&right)};
    assert(NativeAcceptRight());
    back=2;
    assert(!NativeAcceptRight()); // Inconsistent assignment during a swap.
    back=1;
    assert(!down(1) && !up(1)); // Partial installation is pass-through.
    nativeReady=true;
    unsigned mask{};
    fallbackButtons=XINPUT_GAMEPAD_DPAD_RIGHT | XINPUT_GAMEPAD_A;
    fallbackSample=GetTickCount64();
    assert(GamePadDirections(mask) && mask==XINPUT_GAMEPAD_DPAD_RIGHT);
    fallbackSample=GetTickCount64()-200;
    assert(GamePadDirections(mask) && !mask);
    fallbackButtons=0;
    assert(!NativePadDirections(mask));
    assert(!down(3) && NativePadDirections(mask) && mask==XINPUT_GAMEPAD_DPAD_LEFT);
    assert(!up(3) && NativePadDirections(mask) && !mask);
    assert(!axis(4,.75f) && !down(2));
    capturePad=true;
    StartNativeCapture();
    assert(nativeCapture && (buttons&XINPUT_GAMEPAD_A));
    assert(up(2) && releases==3 && zeros==1);
    assert(axis(4,0) && down(2) && buttons==XINPUT_GAMEPAD_A && up(2));
    assert(axis(5,.9f) && buttons==nextTab && axis(5,0));
    assert(!NativePress(nullptr,2,0,false)); // A different controller.
    assert(down(7) && up(7)); // Unknown controller buttons are also isolated.
    assert(moves==1 && presses==4 && releases==3);

    const auto session=AcquireOverlay(true,true);
    assert(session);
    capturePad=false;
    overlay.pending=false;
    RF_OverlayPointer point{};
    RF_OverlayView view{800,600,.016f,1};
    auto frame=[&] { return PointerFrame(session,&view,&point); };
    assert(frame()==RF_OVERLAY_CURSOR && overlay.cursor.armed);
    assert(down(2) && frame()==RF_OVERLAY_CURSOR && overlay.cursor.click);
    assert(up(2) && axis(4,1) && axis(6,-1));
    player={};
    player.wButtons=XINPUT_GAMEPAD_Y;
    XINPUT_STATE state{};
    assert(FieldPad(0,&state)==ERROR_SUCCESS && state.Gamepad.wButtons==player.wButtons);
    assert(frame()==RF_OVERLAY_CURSOR && point.x>400 && !overlay.cursor.click);
    int32_t wheelX{};
    auto twoAxes=[&] { return PointerFrame2D(session,&view,&point,&wheelX); };
    assert(axis(9,1) && axis(6,.4f));
    int totalX=0;
    for (int i=0;i<12;++i) {
        assert(twoAxes()==RF_OVERLAY_CURSOR && !point.wheel && wheelX>=0);
        totalX+=wheelX;
    }
    assert(totalX>0 && axis(9,-1));
    totalX=0;
    for (int i=0;i<12;++i) {
        assert(twoAxes()==RF_OVERLAY_CURSOR && !point.wheel && wheelX<=0);
        totalX+=wheelX;
    }
    assert(totalX<0 && axis(9,.12f) && axis(6,0));
    for (int i=0;i<12;++i) assert(twoAxes()==RF_OVERLAY_CURSOR && !wheelX && !point.wheel);
    assert(axis(9,0) && axis(6,-1));
    assert(down(8) && frame()==RF_OVERLAY_CURSOR && point.pressed==RF_POINTER_MIDDLE);
    int scrolled=0;
    for (int i=0;i<10;++i) {
        assert(frame()==RF_OVERLAY_CURSOR && point.down==RF_POINTER_MIDDLE && !point.pressed);
        scrolled+=point.wheel;
    }
    assert(scrolled<0 && up(8) && frame()==RF_OVERLAY_CURSOR && point.released==RF_POINTER_MIDDLE);
    assert(down(8) && frame()==RF_OVERLAY_CURSOR);
    assert(down(1) && frame()==RF_OVERLAY_RELEASED && !OverlayActive());
    assert(down(8,true) && up(8));
    assert(down(1,true) && axis(4,.7f) && axis(6,-.8f));
    assert(moves==1 && presses==4 && releases==3);
    assert(!down(2) && !up(2)); // Unrelated fresh input works immediately.
    assert(up(1) && axis(4,.02f) && axis(6,0));
    assert(!down(1) && !up(1) && !axis(4,.75f));
    assert(moves==2 && presses==6 && releases==5);
    assert(!axis(4,0));
    CaptureKeyboardPad(true);
    assert(down(2) && buttons==noSample);
    CaptureKeyboardPad(false);
    assert(up(2));
    native.last=GetTickCount64()-3000;
    assert(!NativePadDirections(mask));
    nativeReady=false;
    capturePad=true;
    StartNativeCapture();
    player.wButtons=XINPUT_GAMEPAD_B;
    assert(FieldPad(0,&state)==ERROR_SUCCESS && !state.Gamepad.wButtons && buttons==XINPUT_GAMEPAD_A);
    capturePad=false;
    player={};
    FieldPad(0,&state);
    virtualKeys={};
}

void BackgroundController() {
    const auto module = GetModuleHandleW(L"kernel32.dll");
    const auto first = GetProcAddress(module,MAKEINTRESOURCEA(1));
    assert(first && PadImport(module,first,nullptr,IMAGE_ORDINAL_FLAG64|1));
    assert(!PadImport(module,first,nullptr,IMAGE_ORDINAL_FLAG64|2));
    alignas(IMAGE_IMPORT_BY_NAME) unsigned char entry[] = "\0\0XInputGetState";
    assert(PadImport(module,first,entry,0));
    entry[8]='S';
    assert(!PadImport(module,first,entry,0));
    assert(MouseButton(WM_LBUTTONDOWN)==Key::Confirm && MouseButton(WM_RBUTTONDOWN)==Key::Back);
    assert(MouseButton(WM_LBUTTONUP)==Key::None && MouseButton(WM_RBUTTONUP)==Key::None);
    assert(Keyboard(VK_RETURN)==Key::Confirm && Keyboard(VK_ESCAPE)==Key::Back);
    assert(Keyboard('R')==Key::View && Keyboard('G')==Key::Reset);
    assert(Keyboard('Q')==Key::PreviousTab && Keyboard('E')==Key::NextTab);
    assert(Button(previousTab)==Key::PreviousTab && Button(nextTab)==Key::NextTab);
    assert(Button(previousTab|nextTab)==Key::None);
    assert(Button(previousTab|XINPUT_GAMEPAD_DPAD_DOWN)==Key::Down);
    readPad=ReadPlayer;
    uint64_t name=99;
    binding={1,uintptr_t(Request),uintptr_t(&name),uintptr_t(IsDown)};
    LiveField(1);
    assert(hud.timer && !hud.window);
    auto poll=[](WORD value,DWORD index=0) {
        player.wButtons=value;
        XINPUT_STATE state{};
        assert(FieldPad(index,&state)==ERROR_SUCCESS);
        return state.Gamepad;
    };
    assert(Button(XINPUT_GAMEPAD_RIGHT_THUMB)==Key::Keyboard && Keyboard(VK_F2)==Key::Keyboard);
    assert(!RF_GetOverlayInput(0));
    const auto api=RF_GetOverlayInput(RF_OVERLAY_INPUT_V1);
    assert(api && api->size==sizeof(*api));
    const auto firstSession=api->begin();
    assert(firstSession && OverlayActive() && !api->begin());
    RF_OverlayPad snapshot{};
    assert(api->sample(firstSession,&snapshot) && !snapshot.connected);
    player.sThumbLX=-21000;
    player.sThumbRY=25000;
    player.bRightTrigger=140;
    const auto captured=poll(XINPUT_GAMEPAD_A);
    assert(!captured.wButtons && !captured.sThumbLX && !captured.sThumbRY && !captured.bRightTrigger);
    assert(api->sample(firstSession,&snapshot) && snapshot.connected && snapshot.buttons==XINPUT_GAMEPAD_A);
    assert(snapshot.leftX==-21000 && snapshot.rightY==25000 && snapshot.rightTrigger==140);
    assert(buttons==noSample && poll(XINPUT_GAMEPAD_A,1).wButtons==XINPUT_GAMEPAD_A);
    api->end(firstSession);
    assert(!OverlayActive() && !api->sample(firstSession,&snapshot));
    assert(!poll(XINPUT_GAMEPAD_A).wButtons);
    player={};
    poll(0);
    const auto secondSession=api->begin();
    api->end(firstSession);
    assert(api->active(secondSession) && !api->active(firstSession));
    overlay.until=1;
    assert(!OverlayActive() && !api->sample(secondSession,&snapshot));
    CaptureKeyboardPad(true);
    assert(!api->begin());
    player.sThumbLY=25000;
    auto typing=poll(XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_DPAD_DOWN);
    assert(!typing.wButtons && !typing.sThumbLY && buttons==noSample);
    CaptureKeyboardPad(false);
    assert(!poll(XINPUT_GAMEPAD_A).wButtons);
    player={};
    poll(0);
    assert(poll(XINPUT_GAMEPAD_A).wButtons==XINPUT_GAMEPAD_A);
    hud.Tick();
    assert(hud.indexing && !hud.showing && !checks);
    hud.Tick();
    assert(!hud.indexing && slices==2 && restarts==1);
    for (int i=0;i<100;++i) {
        hud.check=0;
        PollField(nullptr,0,hud.timer,0);
        assert(!FieldPause());
    }
    assert(!checks && slices==2);
    LiveField(1);
    hud.Tick();
    assert(restarts==2 && hud.indexing);
    // The native game sees Start unmodified and decides if it maps to Pause.
    assert(poll(XINPUT_GAMEPAD_START).wButtons==XINPUT_GAMEPAD_START);
    assert(!FieldPause());
    request=held=true;
    assert(!FieldPause());
    assert(checks==4 && !readDepth && !widgetDepth);
    request=false;
    hud.pause.start-=holdMs;
    assert(!FieldPause() && hud.wantOpen);
    hud.Tick();
    assert(hud.showing && capturePad && opens==1 && !hud.wantOpen);
    const auto checksBeforeTick=checks;
    hud.check=0;
    hud.Tick();
    assert(checks==checksBeforeTick+4 && hud.showing);
    const auto fieldSession=api->begin();
    assert(fieldSession && !poll(XINPUT_GAMEPAD_B).wButtons);
    hud.Tick();
    assert(hud.showing && !hud.neutral);
    api->end(fieldSession);
    poll(XINPUT_GAMEPAD_B);
    hud.Tick();
    assert(hud.showing && last==Key::None);
    assert(Button(XINPUT_GAMEPAD_LEFT_SHOULDER)==Key::World && Keyboard(VK_F3)==Key::World);
    hud.layout=1;
    hud.Tick();
    assert(hudHidden);
    hud.Press(Key::World,false);
    hud.Tick();
    assert(hud.strip.panel && !hudHidden && !indexHidden && capturePad);
    hud.Press(Key::World,true);
    assert(!hud.strip.panel && hudHidden);
    worldReady=false;
    hud.Press(Key::World,false);
    assert(!hud.strip.panel && hudHidden);
    worldReady=true;
    hud.Press(Key::World,false);
    worldAllowed=false;
    hud.Tick();
    assert(!hud.strip.panel && hudHidden);
    worldAllowed=true;
    last=Key::None;
    assert(!poll(XINPUT_GAMEPAD_START).wButtons);
    hud.Tick();
    assert(hud.showing);
    held=false;
    poll(0);
    hud.Tick();
    CaptureKeyboardPad(true);
    poll(XINPUT_GAMEPAD_DPAD_DOWN);
    hud.Tick();
    assert(last==Key::None && hud.showing);
    CaptureKeyboardPad(false);
    poll(XINPUT_GAMEPAD_B);
    hud.Tick();
    assert(hud.showing && last==Key::None);
    poll(0);
    hud.Tick();
    // Exercise movement, camera, actions, and navigation in a single sample.
    player.sThumbLX=5000;
    player.sThumbLY=-26000;
    player.sThumbRX=25000;
    player.sThumbRY=-18000;
    player.bRightTrigger=player.bLeftTrigger=255;
    const auto blocked=poll(XINPUT_GAMEPAD_RIGHT_SHOULDER);
    assert(!blocked.wButtons && !blocked.sThumbLX && !blocked.sThumbLY &&
           !blocked.sThumbRX && !blocked.sThumbRY && !blocked.bLeftTrigger && !blocked.bRightTrigger);
    assert(poll(XINPUT_GAMEPAD_A,1).wButtons==XINPUT_GAMEPAD_A);
    hud.Tick();
    assert(last==Key::Down && hud.showing && fromController);
    hud.Press(Keyboard(VK_LEFT),false);
    assert(last==Key::Left && !fromController);
    last=Key::None;
    hud.repeat=0;
    hud.Tick();
    assert(last==Key::None);
    player={};
    assert(!poll(XINPUT_GAMEPAD_DPAD_DOWN).wButtons);
    hud.Tick();
    assert(last==Key::Down);
    player.sThumbRX=25000;
    assert(!poll(XINPUT_GAMEPAD_B).wButtons);
    hud.Tick();
    assert(!hud.showing && !capturePad && closes==1);
    assert(!poll(XINPUT_GAMEPAD_B).wButtons);
    const auto fresh=poll(XINPUT_GAMEPAD_B|XINPUT_GAMEPAD_A);
    assert(fresh.wButtons==XINPUT_GAMEPAD_A && !fresh.sThumbRX);
    player={};
    poll(0);
    player.sThumbRX=25000;
    assert(poll(0).sThumbRX==25000);
    player={};
    assert(poll(XINPUT_GAMEPAD_A).wButtons==XINPUT_GAMEPAD_A);
    request=held=true;
    assert(!FieldPause());
    request=held=false;
    assert(FieldPause() && !FieldPause());
    request=held=true;
    assert(!FieldPause() && hud.pause.pending);
    battle=true;
    hud.check=0;
    hud.Tick();
    assert(!hud.pause.pending && !hud.wantOpen);
    assert(FieldPause() && poll(XINPUT_GAMEPAD_START).wButtons==XINPUT_GAMEPAD_START);
    battle=false;
    assert(!FieldPause() && hud.pause.pending);
    request=held=false;
    hud.pause.start-=holdMs;
    assert(!FieldPause() && hud.wantOpen);
    battle=true;
    hud.Tick();
    assert(!hud.showing && !hud.wantOpen && !capturePad);
    battle=false;
    hud.Open();
    assert(hud.showing);
    battle=true;
    hud.check=0;
    hud.Tick();
    assert(!hud.showing && !hudHidden && !capturePad);
    // A renderer with its own rectangular hit target, independent of ImGui.
    using Canvas=rf::Overlay<struct TestCanvas>;
    assert(!RF_GetOverlayUI(0) && !Canvas::Attach(nullptr));
    RF_DualHost host{sizeof(host),RF_DUAL_V1,GetModuleHandleW(nullptr),nullptr,
        [](const RF_SettingsPage* page) { return int(mcm::pages::Register(page)); }};
    assert(Canvas::Register(&host,L"canvas",L"Canvas",L"Example",L"1",L"graphics",L"Open",L"Open canvas"));
    auto bad=*mcm::pages::providers[0];
    bad.id=L"empty";
    bad.count=0;
    assert(!mcm::pages::Register(&bad));
    mcm::Registry mods;
    mcm::pages::Add(mods);
    assert(mods.size()==1 && mods.front().fields.empty());
    mcm::pages::Actions(mods,false);
    mcm::Browser browser;
    browser.mode=mcm::Browser::Live;
    assert(browser.InFilter(mods.front(),0) && !Canvas::Requested());
    const auto open=mods.front().provider->fields[0].action;
    assert(open(0,nullptr,nullptr,0)==-1);
    assert(!Canvas::CanRequestCursor() && !Canvas::RequestCursor());
    Canvas::Ready(true);
    battle=request=held=false;
    player={};
    hud.Open();
    launchByPad=true;
    assert(hud.showing && open(0,nullptr,nullptr,0)==0 && !api->begin());
    RF_OverlayView view{800,600,.016f,1};
    RF_OverlayPointer point{};
    auto frame=[&] { return Canvas::Frame(view,point); };
    auto tick=[] { UpdateOverlay(nullptr,0,guide.timer,0); };
    assert(frame()==RF_OVERLAY_PENDING);
    tick();
    assert(!hud.showing && !capturePad && guideVisible && Canvas::Active());
    poll(XINPUT_GAMEPAD_A);
    assert(frame()==RF_OVERLAY_CURSOR && !point.down && point.visible);
    poll(XINPUT_GAMEPAD_RIGHT_THUMB);
    assert(frame()==RF_OVERLAY_CURSOR && !point.down && !overlay.cursor.armed);
    poll(0);
    frame();
    player.sThumbLX=3500;
    poll(XINPUT_GAMEPAD_A);
    frame();
    bool selected=point.x>=390 && point.x<=410 && point.y>=290 && point.y<=310 &&
                  (point.pressed & RF_POINTER_PRIMARY);
    assert(selected);
    // Moving a physical mouse or releasing a stale button during a drag
    // keeps the same pointer, button, native guide, and input owner.
    for (UINT msg : {WM_MOUSEMOVE,WM_MOUSELEAVE,WM_LBUTTONUP,WM_RBUTTONUP,
                     WM_MBUTTONUP,WM_XBUTTONUP,WM_MOUSEWHEEL,WM_MOUSEHWHEEL}) {
        view.mouseUsed=rf::OverlayMouseAction(msg,0);
        assert(frame()==RF_OVERLAY_CURSOR && point.down==RF_POINTER_PRIMARY);
        assert(point.x==400 && point.y==300 && guideVisible && Canvas::Active());
    }
    for (UINT msg : {WM_LBUTTONDOWN,WM_RBUTTONDOWN,WM_MBUTTONDOWN,WM_XBUTTONDOWN,
                     WM_LBUTTONDBLCLK,WM_RBUTTONDBLCLK,WM_MBUTTONDBLCLK,WM_XBUTTONDBLCLK})
        assert(rf::OverlayMouseAction(msg,0));
    assert(rf::OverlayMouseAction(WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA)));
    assert(rf::OverlayMouseAction(WM_MOUSEHWHEEL,MAKEWPARAM(0,-WHEEL_DELTA)));
    player.sThumbLX=32767;
    player.bLeftTrigger=255;
    poll(XINPUT_GAMEPAD_A);
    frame();
    const auto fine=point.x-400;
    assert(fine>0 && !point.pressed && point.down);
    player.bLeftTrigger=0;
    player.sThumbRY=-32767;
    poll(XINPUT_GAMEPAD_A);
    frame();
    assert(point.x>400+2*fine);
    int wheel=0;
    for (int i=0;i<100;++i) { frame(); wheel+=point.wheel; }
    assert(point.x==799 && wheel<0);
    overlay.Record(nullptr);
    frame();
    assert(!point.visible && point.released==RF_POINTER_PRIMARY);
    player={};
    poll(0);
    frame();
    poll(XINPUT_GAMEPAD_X);
    frame();
    assert(point.pressed==RF_POINTER_SECONDARY);
    player.sThumbRX=32767;
    assert(!poll(XINPUT_GAMEPAD_RIGHT_THUMB).wButtons);
    assert(frame()==RF_OVERLAY_CURSOR && point.pressed==RF_POINTER_MIDDLE &&
           point.released==RF_POINTER_SECONDARY && !point.wheel);
    assert(frame()==RF_OVERLAY_CURSOR && !point.pressed && point.down==RF_POINTER_MIDDLE);
    int32_t horizontal{}, horizontalSteps{};
    for (int i=0;i<12;++i) {
        assert(Canvas::Frame(view,point,&horizontal)==RF_OVERLAY_CURSOR &&
               point.down==RF_POINTER_MIDDLE && !point.wheel);
        horizontalSteps+=horizontal;
    }
    assert(horizontalSteps>0);
    player.sThumbRX=0;
    overlay.Record(nullptr);
    assert(frame()==RF_OVERLAY_CURSOR && point.released==RF_POINTER_MIDDLE && !point.down);
    poll(0);
    assert(frame()==RF_OVERLAY_CURSOR && overlay.cursor.armed);
    poll(XINPUT_GAMEPAD_B);
    assert(frame()==RF_OVERLAY_RELEASED && !OverlayActive());
    tick();
    assert(!guideVisible && !poll(XINPUT_GAMEPAD_B).wButtons);
    poll(0);
    assert(poll(XINPUT_GAMEPAD_A).wButtons==XINPUT_GAMEPAD_A);
    for (int mode=0;mode<4;++mode) {
        launchByPad=mode!=0;
        hud.Open();
        assert(open(0,nullptr,nullptr,0)==0);
        tick();
        assert(!hud.showing && guideVisible==launchByPad);
        view.mouseUsed=mode==1 && rf::OverlayMouseAction(WM_LBUTTONDOWN,0);
        view.focused=mode!=2;
        if (mode==3) Canvas::Close();
        else assert(frame()==(mode==2 ? RF_OVERLAY_CLOSED : RF_OVERLAY_RELEASED));
        tick();
        assert(!OverlayActive() && !guideVisible);
    }
    // The same launch token drives the generic callback path. Legacy
    // snapshot clients above continue to work without using this service.
    assert(Canvas::HasBridge() && !RF_GetOverlayBridge(0));
    struct Renderer {
        unsigned down{},moves{},circles{},releases{};
        float wheelX{},wheelY{};
        bool normal{};
    } renderer;
    RF_OverlayTarget target{sizeof(target),RF_OVERLAY_TARGET_V1,&renderer,5,
        [](void* p,float x,float y) {
            assert(x==400 && y==300 && Canvas::Active()); // callbacks are outside the session lock
            ++static_cast<Renderer*>(p)->moves;
        },
        [](void* p,uint32_t button,int down) {
            auto& mask=static_cast<Renderer*>(p)->down;
            if (down) mask|=1u<<button;
            else mask&=~(1u<<button);
        },
        [](void* p) {
            auto& r=*static_cast<Renderer*>(p);
            r.down=0;
            ++r.releases;
        },
        [](void* p,float x,float y) {
            auto& r=*static_cast<Renderer*>(p);
            r.wheelX+=x;
            r.wheelY+=y;
        },nullptr,nullptr,
        [](void* p,int normal) { static_cast<Renderer*>(p)->normal=normal!=0; },
        [](void* p,float x,float y,float radius,uint32_t,float) {
            assert(Canvas::Active() && x==400 && y==300 && radius>0);
            ++static_cast<Renderer*>(p)->circles;
        },nullptr};
    auto start=[&] {
        player={};
        view={800,600,.016f,1};
        launchByPad=true;
        hud.Open();
        assert(open(0,nullptr,nullptr,0)==0);
        assert(Canvas::Input(view,target)==RF_OVERLAY_PENDING);
        tick();
        poll(0);
        assert(Canvas::Input(view,target)==RF_OVERLAY_CURSOR && guideVisible);
    };
    start();
    assert(renderer.moves==1 && !renderer.normal && Canvas::Finish(2,target));
    assert(renderer.circles==4 && !renderer.releases);
    RF_OverlayMouse mouse{sizeof(mouse),RF_MOUSE_MOVE};
    assert(Canvas::Mouse(mouse)==RF_MOUSE_SUPPRESS);
    mouse.kind=RF_MOUSE_UP;
    assert(Canvas::Mouse(mouse)==RF_MOUSE_SUPPRESS);
    mouse.kind=RF_MOUSE_WHEEL;
    assert(Canvas::Mouse(mouse)==RF_MOUSE_SUPPRESS);
    mouse.wheelX=1;
    assert(Canvas::Mouse(mouse)==RF_MOUSE_HANDOFF);
    mouse.kind=RF_MOUSE_DOWN;
    assert(Canvas::Mouse(mouse)==RF_MOUSE_HANDOFF);
    player.sThumbRX=32767;
    for (int i=0;i<10;++i) {
        assert(!poll(XINPUT_GAMEPAD_RIGHT_THUMB).wButtons);
        assert(Canvas::Input(view,target)==RF_OVERLAY_CURSOR && renderer.down==4);
        assert(Canvas::Finish(1,target));
    }
    assert(renderer.wheelX>0 && renderer.wheelY==0 && !renderer.releases);
    assert(!Canvas::Finish(0,target) && !renderer.down && renderer.releases==1);
    assert(!Canvas::Active() && !OverlayActive() && !Canvas::Requested());
    assert(!poll(XINPUT_GAMEPAD_RIGHT_THUMB).wButtons);
    tick();
    assert(!guideVisible);
    poll(0);
    assert(poll(XINPUT_GAMEPAD_RIGHT_THUMB).wButtons==XINPUT_GAMEPAD_RIGHT_THUMB);
    poll(0);

    // An adapter without a draw list, wheel, or secondary buttons keeps
    // its toolkit pointer and basic clicks. Releasing capture frees drags.
    target.circle=nullptr;
    target.wheel=nullptr;
    target.buttonCount=1;
    start();
    assert(renderer.normal);
    poll(XINPUT_GAMEPAD_X);
    assert(Canvas::Input(view,target)==RF_OVERLAY_CURSOR && !renderer.down);
    poll(XINPUT_GAMEPAD_A);
    assert(Canvas::Input(view,target)==RF_OVERLAY_CURSOR && renderer.down==1);
    view.mouseUsed=1;
    assert(Canvas::Input(view,target)==RF_OVERLAY_RELEASED && !renderer.down && !OverlayActive());
    tick();
    start();
    view.focused=0;
    assert(Canvas::Input(view,target)==RF_OVERLAY_CLOSED && !OverlayActive());
    tick();
    start();
    target.size=0;
    assert(Canvas::Input(view,target)==RF_OVERLAY_CLOSED && !OverlayActive());
    tick();

    // An opt-in renderer action can start and restart the cursor without
    // opening Mods, changing the stock menu, or touching widgets off-thread.
    assert(!RF_RequestOverlayCursor(0));
    keyboardPad=true;
    assert(!Canvas::RequestCursor());
    keyboardPad=false;
    view.focused=1;
    view.mouseUsed=0;
    launchByPad=false;
    const int before=closes, leaves=leaveCalls;
    target.size=sizeof(target);
    assert(Canvas::RequestCursor() && Canvas::Input(view,target)==RF_OVERLAY_PENDING);
    PollField(nullptr,0,hud.timer,0);
    tick();
    poll(0);
    assert(Canvas::Input(view,target)==RF_OVERLAY_CURSOR && Canvas::Finish(2,target));
    assert(Canvas::Finish(1,target) && !Canvas::Finish(0,target));
    tick();
    assert(!guideVisible && !OverlayActive());
    for (int title=0;title<2;++title) {
        if (title) LiveField(91);
        for (int pass=0;pass<2;++pass) {
            assert(Canvas::CanRequestCursor());
            std::thread renderThread([] { assert(Canvas::RequestCursor()); });
            renderThread.join();
            assert(!Canvas::RequestCursor() && !api->begin());
            assert(frame()==RF_OVERLAY_PENDING && !guideVisible);
            PollField(nullptr,0,hud.timer,0);
            tick();
            assert(guideVisible && !hud.showing && !capturePad);
            poll(0);
            assert(frame()==RF_OVERLAY_CURSOR && point.visible);
            assert(!poll(XINPUT_GAMEPAD_A).wButtons && frame()==RF_OVERLAY_CURSOR && point.down);
            poll(0);
            frame();
            if (!pass) poll(XINPUT_GAMEPAD_B);
            else view.mouseUsed=1;
            assert(frame()==RF_OVERLAY_RELEASED && !Canvas::Requested());
            view.mouseUsed=0;
            poll(0);
            tick();
            assert(!guideVisible && !OverlayActive());
        }
    }
    assert(closes==before && leaveCalls==leaves);
    DevicePresence devices;
    assert(!devices.Lost(0,1000) && !devices.Lost(2,2000));
    assert(!devices.Lost(1,3000) && !devices.Lost(1,60000));
    assert(!devices.Lost(0,61000) && !devices.Lost(-1,61500));
    assert(!devices.Lost(0,62000) && devices.Lost(0,62500));
    assert(!devices.Lost(1,63000));
    assert(Canvas::RequestCursor());
    PollField(nullptr,0,hud.timer,0);
    tick();
    poll(0);
    assert(frame()==RF_OVERLAY_CURSOR);
    overlay.Record(nullptr,true);
    assert(overlay.disconnectedAt && frame()==RF_OVERLAY_CURSOR);
    poll(0);
    assert(!overlay.disconnectedAt && frame()==RF_OVERLAY_CURSOR);
    poll(XINPUT_GAMEPAD_A);
    assert(Canvas::Input(view,target)==RF_OVERLAY_CURSOR && renderer.down);
    overlay.Record(nullptr,true);
    overlay.disconnectedAt-=751;
    assert(Canvas::Input(view,target)==RF_OVERLAY_RELEASED && !renderer.down && !Canvas::Requested());
    tick();
    poll(0);
    assert(!OverlayActive() && !guideVisible && poll(XINPUT_GAMEPAD_A).wButtons);
    modsOpen=true;
    assert(Canvas::RequestCursor());
    PollField(nullptr,0,hud.timer,0);
    assert(frame()==RF_OVERLAY_RELEASED && !guideVisible);
    modsOpen=false;
    assert(Canvas::RequestCursor());
    Canvas::Ready(false);
    PollField(nullptr,0,hud.timer,0);
    assert(!OverlayActive() && !guideVisible && !Canvas::Requested());
    KillTimer(nullptr,hud.timer);
}
}
}
static void Shortcuts() {
    using namespace settings;
    using namespace settings::mcm;
    using hotkeys::Capture;
    // Replay the posted PCL messages before and during a genuine shortcut.
    Capture capture{RF_PAGE_KEYBOARD};
    auto press=[&](UINT msg,int vk,LPARAM data) {
        if (ui::LatencyPing(msg,vk,data)) return Capture::waiting;
        return capture.Keyboard(vk,0,msg==WM_KEYDOWN,false);
    };
    for (int key=VK_F13;key<=VK_F15;++key) {
        assert(press(WM_KEYDOWN,key,1)==Capture::waiting);
        assert(press(WM_KEYUP,key,0xc0000001u)==Capture::waiting);
    }
    assert(press(WM_KEYDOWN,VK_F13,0x00640001)==Capture::waiting);
    assert(press(WM_KEYDOWN,VK_F13,1)==Capture::waiting);
    assert(press(WM_KEYUP,VK_F13,0xc0000001u)==Capture::waiting);
    assert(press(WM_KEYUP,VK_F13,0xc0640001u)==VK_F13);
    assert(!ui::LatencyPing(WM_KEYDOWN,VK_F12,1));
    assert(!ui::LatencyPing(WM_KEYDOWN,VK_F16,1));
    assert(!ui::LatencyPing(WM_CHAR,VK_F13,1));
    assert(!ui::LatencyPing(WM_SYSKEYDOWN,VK_F13,1));
    Capture keyboard{RF_PAGE_KEYBOARD};
    assert(keyboard.Keyboard(17,0,true,false)==Capture::waiting);
    assert(keyboard.Keyboard('A',RF_KEY_CTRL|RF_KEY_ALT,true,false)==Capture::waiting);
    assert(keyboard.Keyboard('A',0,true,true)==Capture::waiting);
    assert(keyboard.Keyboard('A',0,false,false)==('A'|RF_KEY_CTRL|RF_KEY_ALT));
    constexpr int a=RF_PAD_BOTTOM,b=RF_PAD_RIGHT_FACE,combo=RF_PAD_L1|a;
    Capture pad{RF_PAGE_CONTROLLER};
    assert(pad.Pad(a,b)==Capture::waiting && pad.Pad(0,b)==Capture::waiting);
    assert(pad.Pad(a,b)==Capture::waiting && pad.Pad(combo,b)==Capture::waiting);
    assert(pad.Pad(RF_PAD_L1,b)==Capture::waiting && pad.Pad(0,b)==combo);
    pad={RF_PAGE_CONTROLLER};
    pad.Pad(0,a);
    pad.Pad(a,a);
    assert(pad.Pad(0,a)==Capture::cancel);
    pad={RF_PAGE_CONTROLLER};
    pad.Pad(0,a,1);
    pad.Pad(a,a,2);
    assert(pad.Pad(0,a,1002)==0);
    pad={RF_PAGE_CONTROLLER};
    pad.Pad(0,b);
    pad.Pad(combo|b,b);
    assert(pad.Pad(0,b)==Capture::invalid);
    hotkeys::Edges edges;
    assert(edges.Sample(a,true)==a && edges.Sample(combo,true)==combo);
    assert(!edges.Sample(combo,true) && !edges.Sample(a,true) && !edges.Sample(0,true));
    assert(!edges.Sample(combo,false) && !edges.Sample(combo,true));
    XINPUT_GAMEPAD sample{};
    sample.wButtons=a;
    sample.bLeftTrigger=200;
    assert(ui::PhysicalButtons(sample)==(a|RF_PAD_L2));
    static int saved=combo,pressed{};
    static const RF_PageField fields[]={
        {L"open",L"Open",L"Choose buttons.",RF_PAGE_CONTROLLER,nullptr,0,0,
            [](int code,const wchar_t*,wchar_t*,uint32_t) {
                if (code==RF_HOTKEY_PRESS) ++pressed;
                if (code>=0) saved=code;
                return saved;
            }},
        {L"close",L"Close",L"Choose buttons.",RF_PAGE_CONTROLLER,nullptr,0,0,
            [](int,const wchar_t*,wchar_t*,uint32_t){return int(RF_PAD_L2);}}
    };
    static const RF_SettingsPage page{sizeof(RF_SettingsPage),1,L"tests",L"Tests",L"Example",L"Tests",L"1",L"graphics",
        fields,0,2,[](int*,uint32_t){return 1;},[](const int*,const int*,uint32_t){return 1;}};
    pages::used=0;
    assert(pages::Register(&page,true));
    assert(!pages::Trigger(RF_PAGE_CONTROLLER,a) && !pressed);
    assert(pages::Trigger(RF_PAGE_CONTROLLER,combo) && pressed==1);
    assert(pages::Match(RF_PAGE_CONTROLLER,a,&fields[1])==&fields[0]);
    auto field=pages::MakeField(fields[0],true);
    assert(!pages::Action(field,fields[0],a|RF_PAD_L2,nullptr) && saved==combo);
    assert(pages::Action(field,fields[0],0,nullptr) && field.choices.front()==L"Unassigned");
    assert(!pages::Trigger(RF_PAGE_CONTROLLER,combo));
}
int main() {
    settings::ui::BackgroundController();
    settings::ui::NativeControllerTests();
    Shortcuts();
    Pause h;
    assert(h.Sample(false,true,0)==Gesture::None);
    assert(h.Sample(true,false,1)==Gesture::Pause);
    assert(h.Sample(true,true,10)==Gesture::None);
    assert(h.Sample(false,false,559)==Gesture::Pause);
    h.Sample(true,true,600);
    assert(h.Sample(false,true,1150)==Gesture::Open);
    assert(h.Sample(false,true,3000)==Gesture::None);
    assert(h.Sample(false,false,3010)==Gesture::None);
    h.Sample(true,true,4000);
    h={}; // Context change while held.
    assert(h.Sample(false,true,5000)==Gesture::None);
    h.Sample(true,true,5200);
    assert(h.Sample(false,false,6000)==Gesture::Open);
    assert(Step(0,3,-1)==2 && Step(2,3,1)==0);
    std::puts("Live settings native pause, background input isolation, and list wrapping passed");
}
