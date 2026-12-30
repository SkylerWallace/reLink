// Run in a fresh disposable End/Binaries/Win64 tree. Optional real UAL
// runs use its dinput8 proxy and an ASI staged before process startup.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Management.h"
#include "Libraries.h"
#include "Startup.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <fstream>
#pragma comment(lib,"dinput8.lib")
#pragma comment(linker,"/include:__imp_DirectInput8Create")

namespace settings { void Trace(const char*, ...) {} }
using namespace settings::mcm;

static unsigned Starts(const fs::path& path) {
    const auto module=GetModuleHandleW(path.c_str());
    if (!module) return 0;
    auto count=reinterpret_cast<unsigned(*)()>(GetProcAddress(module,"StartCount"));
    assert(count);
    return count();
}

int main(int argc,char** argv) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
    const auto bin=GameBin();
    const bool real=argc==2;
    const bool disabled=real && std::string(argv[1])=="disabled";
    const auto nested=bin/"plugins/Fix/Renamed.asi";
    const auto proxy=bin/(real ? "dinput8.dll" : "testproxy.dll");
    if (!real) {
        fs::create_directories(nested.parent_path());
        fs::copy_file("LegacyExample.asi",nested);
        fs::copy_file("Marker.dll",proxy);
        assert(LoadLibraryW(proxy.c_str()));
        const auto owned=LoadLibraryW(nested.c_str());
        assert(owned);
        reinterpret_cast<void(*)()>(GetProcAddress(owned,"InitializeASI"))();
    }
    assert(Starts(nested)==(disabled ? 0u : 1u));
    std::ofstream(bin/"reLink.portable");
    auto root=bin/"reLink/Mods";
    // Exercise the rule-based startup scan against the actual loader's
    // decision before testing the independent manifest-based clients.
    const auto probe=root/"Probe/ManagedProbe.asi";
    const auto rule=bin/"reLink/Compatibility/probe.json";
    fs::create_directories(probe.parent_path());
    fs::create_directories(rule.parent_path());
    fs::copy_file(nested,probe);
    std::ofstream(rule) << R"({"schema":1,"adapter":"initializeASI","id":"probe","name":"Probe",)"
                        << R"("file":"ManagedProbe.asi","note":"Test","sha256":")"
                        << fs::path(Digest(probe)).u8string() << "\"}";
    auto candidates=DiscoverStartupMods();
    assert(candidates.size()==(disabled ? 1u : 0u));
    if (disabled) assert(candidates.front().id==L"legacy.probe" && ValidateStartupAdapter(candidates.front()));
    assert(!GetModuleHandleW(probe.c_str()));
    fs::remove(rule);
    fs::remove(probe);
    fs::remove(probe.parent_path());
    auto install=[&](const char* id,const char* binary) {
        const auto folder=root/id;
        fs::create_directories(folder);
        if (binary) fs::copy_file(binary,folder/"plugin.asi");
        else std::ofstream(folder/"plugin.asi") << "invalid image";
        std::ofstream(folder/"reLink.json") << "{\"id\":\"" << id << "\",\"name\":\"" << id
            << "\",\"description\":\"Fixture\",\"management\":{\"type\":\"native\","
               "\"adapter\":\"initializeASI\",\"autoStart\":true}}";
    };
    install("copy","LegacyExample.asi");
    install("missing","Missing.dll");
    install("rejected","Reject.dll");
    install("invalid",nullptr);
    install("noexport","Marker.dll");
    auto mods=DiscoverMods();
    assert(mods.size()==5);
    for (size_t i=0;i<mods.size();++i) {
        std::wstring error;
        if (!mods[i].fields.front().saved) assert(Manage(mods,static_cast<int>(i),0,1,error));
    }
    BootMods();
    // Stage a second copy after UAL startup to exercise both inventory sections
    // without asking an external loader to start the sample a second time.
    const auto alias=bin/"plugins/Fix/Second.asi";
    fs::copy_file(nested,alias);
    auto current=DiscoverMods(true);
    assert(current.size()==(real ? 6u : 5u));
    if (real) assert(std::count_if(current.begin(),current.end(),[](const auto& m){
        return m.proxy.file==L"dinput8.dll";
    })==1);
    unsigned duplicates{};
    for (const auto& row:CurrentDiscovery().legacyFiles.value())
        if (row.status==L"Duplicate ASI") ++duplicates;
    assert(duplicates==(disabled ? 0u : 2u));
    for (const auto& m:current) {
        if (m.proxy) continue;
        if (m.id==L"copy" && disabled) { assert(m.fields.front().active); continue; }
        const auto expected=m.id==L"copy" ? L"Identical external ASI" :
            m.id==L"missing" ? L"Windows 126" : m.id==L"invalid" ? L"Windows 193" :
            m.id==L"rejected" ? L"Windows 1114" : L"Missing InitializeASI";
        assert(m.FailedStartup() && m.manager.startupIssue.find(expected)!=std::wstring::npos);
    }
    const auto output=ReadConfig(startup::SupportReport(current));
    assert(output.find("Ultimate ASI Loader loaded Win64/")!=output.npos);
    if (real) assert(output.find("dinput8.dll version=")!=output.npos);
    assert(output.find(disabled ? "ASI on disk Win64/plugins/Fix/Renamed.asi" :
                                  "ASI loaded Win64/plugins/Fix/Renamed.asi")!=output.npos);
    assert((output.find("Win64/plugins/Fix/Second.asi (duplicate ASI)")!=output.npos)==!disabled);
    const auto digest=Digest(nested);
    assert(digest.size()==64);
    const auto stamp=" bytes="+std::to_string(fs::file_size(nested))+" sha256="+fs::path(digest).u8string();
    assert(output.find("Win64/plugins/Fix/Renamed.asi"+stamp)!=output.npos);
    assert(output.find("Win64/plugins/Fix/Second.asi"+stamp)!=output.npos);
    assert(!GetModuleHandleW(alias.c_str()));
    assert(output.find(bin.u8string())==output.npos && output.find("Windows 126")!=output.npos);
    AddCompatibilityPage(current,bin);
    bool loader=false;
    for (const auto& field:current.front().fields)
        if (field.label==L"Ultimate ASI Loader" && field.choices.front()==L"Loaded") loader=true;
    assert(loader);
    assert(Starts(nested)==(disabled ? 0u : 1u));
    assert(Starts(root/"copy/plugin.asi")==(disabled ? 1u : 0u));
    std::printf("Loader diagnostics passed. External starts=%u managed starts=%u\n",
        Starts(nested),Starts(root/"copy/plugin.asi"));
}
