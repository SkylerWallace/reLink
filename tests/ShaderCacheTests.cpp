#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "ShaderCache.h"
#include <cassert>
#include <fstream>
#include <cstdio>

namespace settings { void Trace(const char*, ...) {} }

int main() {
    using namespace settings::mcm;
    using namespace settings::mcm::shader_cache;
    const auto bin=GameBin();
    const auto root=bin/L"Test User";
    const auto saved=root/L"Saved";
    auto user=L"-UserDir="+root.wstring();
    wchar_t exe[]=L"test",relative[]=L"-UserDir=..";
    wchar_t* args[]={exe,user.data(),user.data()};
    assert(SavedFolder(2,args)==saved && SavedFolder(3,args).empty());
    args[1]=relative;
    assert(SavedFolder(2,args).empty());
    auto cache=saved/L"D3DDriverByteCodeBlob_V4098_D1_S2_R0.ushaderprecache";
    auto second=saved/L"D3DDriverByteCodeBlob_V4318_D11266_S546640094_R161.ushaderprecache";
    auto other=saved/L"other.ushaderprecache";
    auto state=saved/L"reLink/ShaderCache.txt";
    Owners a{{L"materials",{L"v1",L"proxy.dll"}}}, both=a;
    both[L"lighting"]={L"2",L""};
    assert(Transition{}.Prepare(saved,bin,{})==Action::Unchanged && !fs::exists(saved));
    fs::create_directories(saved);
    std::ofstream(other)<<"keep";
    std::ofstream(cache)<<"old";
    Transition install;
    assert(install.Prepare(saved,bin,a)==Action::Removed && !fs::exists(cache));
    assert(!install.Confirm());
    std::ofstream(cache)<<"recreated";
    Transition retry;
    assert(retry.Prepare(saved,bin,a)==Action::Resuming && retry.Confirm());
    assert(Transition{}.Prepare(saved,bin,a)==Action::Unchanged && fs::exists(cache));
    const auto applied=ReadConfig(state);
    assert(Request(saved,both,true)==Rebuild::Unavailable);
    assert(Request(saved,a,false)==Rebuild::Available && ReadConfig(state)==applied);
    assert(Request(saved,a,true)==Rebuild::Scheduled && ReadConfig(cache)=="recreated");
    const auto requested=ReadConfig(state);
    assert(requested=="RLSC1 requested\nmaterials v1 proxy.dll\n");
    assert(Request(saved,a,false)==Rebuild::Scheduled && Request(saved,a,true)==Rebuild::Scheduled);
    std::ofstream(second)<<"ambiguous";
    assert(Transition{}.Prepare(saved,bin,a)==Action::Deferred && ReadConfig(state)==requested);
    fs::remove(second);
    Transition manual;
    assert(manual.Prepare(saved,bin,a)==Action::Removed && !fs::exists(cache));
    std::ofstream(cache)<<"rebuilt";
    Transition resumed;
    assert(resumed.Prepare(saved,bin,a)==Action::Resuming && resumed.Confirm());
    assert(Transition{}.Prepare(saved,bin,a)==Action::Unchanged && ReadConfig(cache)=="rebuilt");
    assert(ReadConfig(state)==applied);
    both.at(L"materials").first=L"v2";
    std::ofstream(second)<<"another";
    auto original=ReadConfig(state);
    assert(Transition{}.Prepare(saved,bin,both)==Action::Deferred && fs::exists(second));
    fs::remove(second);
    auto link=saved/L"alias";
    fs::create_hard_link(cache,link);
    assert(Transition{}.Prepare(saved,bin,both)==Action::Deferred && fs::exists(cache));
    fs::remove(link);
    HANDLE held=CreateFileW(cache.c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,0,nullptr);
    assert(held!=INVALID_HANDLE_VALUE && Transition{}.Prepare(saved,bin,both)==Action::Deferred);
    CloseHandle(held);
    assert(ReadConfig(state)==original);
    assert(Request(saved,a,true)==Rebuild::Scheduled);
    Transition upgrade;
    assert(upgrade.Prepare(saved,bin,both)==Action::Removed && !fs::exists(cache));
    std::ofstream(cache)<<"updated";
    assert(upgrade.Confirm());
    std::ofstream(bin/L"proxy.dll")<<"still installed";
    assert(Transition{}.Prepare(saved,bin,{})==Action::Deferred && fs::exists(cache));
    fs::remove(bin/L"proxy.dll");
    Transition uninstall;
    assert(uninstall.Prepare(saved,bin,{})==Action::Removed && !fs::exists(cache));
    std::ofstream(cache)<<"stock";
    assert(uninstall.Confirm());
    assert(Transition{}.Prepare(saved,bin,{})==Action::Unchanged && fs::exists(cache));
    fs::remove(cache);
    Transition absent;
    assert(absent.Prepare(saved,bin,both)==Action::Absent && !absent.Confirm());
    std::ofstream(cache)<<"new";
    assert(absent.Confirm());
    assert(Request(saved,both,true)==Rebuild::Scheduled);
    fs::remove(cache);
    Transition missing;
    assert(missing.Prepare(saved,bin,both)==Action::Absent);
    std::ofstream(cache)<<"generated";
    assert(missing.Confirm());
    std::ofstream(state)<<"corrupt";
    assert(Request(saved,both,true)==Rebuild::Unavailable && ReadConfig(state)=="corrupt");
    assert(Transition{}.Prepare(saved,bin,a)==Action::Deferred && fs::exists(cache));
    assert(ReadConfig(other)=="keep");
    std::puts("Shader cache revisions, interrupted startup, safety checks, and uninstall passed");
}
