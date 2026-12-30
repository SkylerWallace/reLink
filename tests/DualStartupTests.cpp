// Exercise both kinds of clients without starting a game. Run each
// successful startup scenario in a fresh process, as a real DLL would.
#include "../sdk/DualMode.hpp"
#include "../sdk/Overlay.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cwchar>

namespace {
using Editor=rf::Overlay<struct TestEditor>;
bool supported{}, reject{}, failWorker{};
int starts{}, registrations{};
const RF_SettingsPage* registeredPage{};
bool Worker() { ++starts; return !failWorker; }
int Register(const RF_SettingsPage* value) {
    ++registrations;
    if (reject) return 0;
    registeredPage=value;
    return 1;
}
}

extern "C" __declspec(dllexport) const RF_OverlayUI* RF_GetOverlayUI(uint32_t version) {
    static const RF_OverlayUI ui{sizeof(ui),RF_OVERLAY_UI_V1,
        []() -> uint64_t { return 9; },
        [](uint64_t,const RF_OverlayView*,RF_OverlayPointer*) { return int(RF_OVERLAY_CURSOR); },
        [](uint64_t token) { return int(token==9); },
        [](uint64_t) {},nullptr};
    return supported && version==ui.version ? &ui : nullptr;
}

int main(int argc,char** argv) {
    assert(argc==2);
    // A module outside the executable directory models the nested client.
    const auto exe=GetModuleHandleW(nullptr);
    const auto nested=GetModuleHandleW(L"kernel32.dll");
    assert(nested && !RF_IsStandalone(nested) && RF_IsStandalone(exe));
    RF_DualHost host{sizeof(host),RF_DUAL_V1,exe,nullptr,Register};
    auto invalid=host;
    assert(!rf::StartDual(nullptr,nested,Worker));
    assert(!rf::StartDual(&host,nullptr,Worker));
    assert(!rf::StartDual(&host,exe,Worker));
    invalid.module=nested;
    assert(!rf::StartDual(&invalid,exe,Worker));
    invalid.module=nullptr;
    assert(!rf::StartDual(&invalid,nested,Worker));
    invalid=host;
    --invalid.size;
    assert(!rf::StartDual(&invalid,nested,Worker));
    invalid=host;
    ++invalid.version;
    assert(!rf::StartDual(&invalid,nested,Worker));
    bool (*empty)()=nullptr;
    assert(!rf::StartDual(&host,nested,empty));
    assert(!starts && !registrations);
    assert(!rf::StartDual(&host,nested,[&]() -> bool {
        assert(!rf::StartDual(&host,nested,Worker));
        throw 1;
    }));
    assert(!starts);
    failWorker=true;
    assert(!rf::StartDual(&host,nested,Worker) && starts==1);
    failWorker=false;

    supported=std::strcmp(argv[1],"older")!=0;
    reject=!std::strcmp(argv[1],"rejected");
    if (!std::strcmp(argv[1],"no-page")) host.registerPage=nullptr;
    auto launch=[&] {
        return rf::StartDual<Editor>(&host,nested,Worker,
            {L"example",L"Editor",L"Team",L"1",L"tools",L"Open Editor"});
    };
    if (!std::strcmp(argv[1],"basic")) {
        assert(rf::StartDual(&host,nested,Worker));
        assert(!registrations);
    } else {
        assert(launch());
        assert(registrations==int(supported && host.registerPage));
        assert(bool(registeredPage)==(supported && host.registerPage && !reject));
        if (registeredPage) {
            assert(!std::wcscmp(registeredPage->id,L"example") && !std::wcscmp(registeredPage->productVersion,L"1"));
            assert(registeredPage->fields[0].action(0,nullptr,nullptr,0)==-1);
            Editor::Ready(true);
            assert(registeredPage->fields[0].action(0,nullptr,nullptr,0)==0 && Editor::Active());
            Editor::Close();
        }
    }
    const int before=registrations;
    assert(!launch() && !rf::StartDual(&host,nested,Worker));
    assert(starts==2 && registrations==before);
    std::printf("StartDual %s passed\n",argv[1]);
}
