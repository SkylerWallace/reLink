#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Management.h"
#include "Libraries.h"
#include "Startup.h"
#include <cassert>
#include <cstdio>
#include <fstream>

namespace settings { void Trace(const char*, ...) {} }
using namespace settings::mcm;

int main() {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
    const auto bin=GameBin();
    std::ofstream(bin/"reFramework.portable");
    auto root=bin/"reFramework/Mods";
    auto install=[&](const char* id,const char* binary) {
        const auto folder=root/id;
        fs::create_directories(folder);
        if (binary) fs::copy_file(binary,folder/"plugin.asi");
        else std::ofstream(folder/"plugin.asi") << "invalid image";
        std::ofstream(folder/"reFramework.json") << "{\"id\":\"" << id << "\",\"name\":\"" << id
            << "\",\"description\":\"Fixture\",\"management\":{\"type\":\"native\","
               "\"adapter\":\"initializeASI\",\"autoStart\":true}}";
    };
    install("missing","Missing.dll");
    install("rejected","Reject.dll");
    install("invalid",nullptr);
    install("noexport","Marker.dll");
    auto mods=DiscoverMods();
    assert(mods.size()==4);
    for (size_t i=0;i<mods.size();++i) {
        std::wstring error;
        if (!mods[i].fields.front().saved) assert(Manage(mods,static_cast<int>(i),0,1,error));
    }
    BootMods();
    auto current=DiscoverMods(true);
    assert(current.size()==4);
    for (const auto& m:current) {
        const auto expected=m.id==L"missing" ? L"Windows 126" : m.id==L"invalid" ? L"Windows 193" :
            m.id==L"rejected" ? L"Windows 1114" : L"Missing InitializeASI";
        assert(m.FailedStartup() && m.manager.startupIssue.find(expected)!=std::wstring::npos);
    }
    const auto output=ReadConfig(startup::SupportReport(current));
    assert(output.find(bin.u8string())==output.npos && output.find("Windows 126")!=output.npos);
}
