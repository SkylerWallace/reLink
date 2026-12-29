// Disposable End/Binaries/Win64 tree. No game, UE4SS, or other loader required.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "LegacyAdapter.h"
#include "Libraries.h"
#include "Management.h"
#include "Profiles.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <fstream>

namespace settings { void Trace(const char*, ...) {} }

namespace {
using namespace settings::mcm;

void Write(const fs::path& file, const std::string& data) {
    fs::create_directories(file.parent_path());
    std::ofstream out(file,std::ios::binary);
    out << data;
    assert(out.good());
}

std::string Hex(const std::wstring& hash) {
    std::string text;
    for (auto c : hash) text += static_cast<char>(c);
    return text;
}

std::string Definition(const fs::path& file, const std::string& id) {
    const auto hash = Digest(file);
    assert(hash.size()==64);
    return R"({"schema":1,"adapter":"initializeASI","id":")" + id +
        R"(","name":")" + id + R"(","note":"Test","file":")" + file.filename().string() +
        R"(","sha256":")" + Hex(hash) + "\"}";
}

void CheckStartupCopies(const fs::path& bin, const fs::path& client, const Mod& approved) {
    const auto alias=bin/"plugins/Fix/Startup.asi";
    fs::create_directories(alias.parent_path());
    fs::copy_file(client,alias);
    const auto stamp=fs::last_write_time(alias);
    auto flip=[&] {
        std::fstream file(alias,std::ios::in|std::ios::out|std::ios::binary);
        file.seekg(-1,std::ios::end);
        const auto last=file.get();
        assert(last!=EOF);
        file.seekp(-1,std::ios::end);
        file.put(static_cast<char>(last^1));
        file.close();
        assert(file.good());
        fs::last_write_time(alias,stamp);
    };
    assert(DiscoverStartupMods().empty());
    flip();
    assert(DiscoverStartupMods().size()==1 && ValidateStartupAdapter(approved));
    const auto lock=CreateFileW(alias.c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,0,nullptr);
    assert(lock!=INVALID_HANDLE_VALUE);
    assert(!ValidateStartupAdapter(approved));
    CloseHandle(lock);
    flip();
    assert(!ValidateStartupAdapter(approved) && !GetModuleHandleW(client.c_str()));
    fs::remove(alias);
}

// Give each sample distinct trailing data. The same external copy must
// block only its owner on either side of the eight-client comparison limit.
void CheckSizeGroup(const fs::path& bin, const fs::path& sample) {
    const auto rules=bin/"reFramework/Compatibility";
    const auto mods=bin/"reFramework/Mods";
    const auto alias=bin/"scripts/GroupCopy.asi";
    fs::create_directories(alias.parent_path());
    for (int i=0;i<9;++i) {
        const auto id="group"+std::to_string(i);
        const auto file=mods/id/(id+".asi");
        fs::create_directories(file.parent_path());
        fs::copy_file(sample,file);
        std::ofstream(file,std::ios::binary|std::ios::app).put(char(i));
        Write(rules/(id+".json"),Definition(file,id));
        if (i==4) fs::copy_file(file,alias);
        if (i<7) continue;
        const auto adapters=legacy::Adapters(bin,nullptr,nullptr,legacy::AdapterScan::Startup);
        assert(adapters.size()==size_t(i));
        assert(std::none_of(adapters.begin(),adapters.end(),[](const auto& a){return a.rule.id==L"group4";}));
    }
    fs::remove(alias);
    for (int i=0;i<9;++i) {
        const auto id="group"+std::to_string(i);
        fs::remove(rules/(id+".json"));
        fs::remove(mods/id/(id+".asi"));
        fs::remove(mods/id);
    }
}

void Run() {
    const auto bin = GameBin();
    const auto rules = bin / "reFramework/Compatibility";
    const auto mods = bin / "reFramework/Mods";
    const auto library = bin.parent_path().parent_path().parent_path().parent_path() / "Library451";
    const auto client = library / "Mods/Test Client/AdapterCounter.dll";
    const auto sample = mods / "Optional/LegacyExample.asi";
    fs::create_directories(client.parent_path());
    fs::create_directories(sample.parent_path());
    fs::create_directories(library/"Settings");
    Write(bin/"reFramework.portable","");
    Write(bin/"reFramework.library.txt",library.u8string());
    fs::copy_file("AdapterCounter.dll",client);
    fs::copy_file("LegacyExample.asi",sample);
    assert(legacy::HasAsiEntry(client) && legacy::HasAsiEntry(sample));
    assert(!legacy::HasAsiEntry(bin/"LegacyAdapterTests.exe"));
    assert(DiscoverMods().empty());
    CheckSizeGroup(bin,sample);
    const auto rule = rules/"counter.json";
    const auto def = Definition(client,"counter");
    Write(rule,def);
    auto first = DiscoverMods();
    assert(first.size()==1 && first.front().id==L"legacy.counter");
    assert(first.front().fields.front().saved && !first.front().manager.hot);
    auto help = first.front().fields.front().help;
    assert(help.find(L"AdapterCounter.dll") != help.npos && help.find(L"SHA-256") != help.npos);
    assert(help.find(L"Restart required") == help.npos); // editor already supplies policy
    assert(!GetModuleHandleW(L"AdapterCounter.dll"));

    CheckStartupCopies(bin,client,first.front());
    for (const auto* folder : {"scripts","plugins","asi"}) {
        auto external = bin / folder / client.filename();
        fs::create_directories(external.parent_path());
        fs::copy_file(client,external);
        assert(DiscoverMods().empty() && !GetModuleHandleW(external.c_str()));
        fs::remove(external);
        assert(DiscoverMods().size()==1);
    }
    for (const auto* folder : {"plugins/Fix","scripts/Fix","update","update/Fix"}) {
        const auto other=bin/folder/"Renamed.asi";
        fs::create_directories(other.parent_path());
        fs::copy_file(client,other);
        assert(DiscoverMods().empty() && !GetModuleHandleW(other.c_str()));
        const auto direct=legacy::Inspect(bin);
        assert(std::any_of(direct.begin(),direct.end(),[](const auto& f){ return f.status==L"Duplicate ASI"; }));
        assert(DiscoverMods(true).empty());
        const auto& rows=CurrentDiscovery().legacyFiles.value();
        assert(std::any_of(rows.begin(),rows.end(),[](const auto& f){ return f.status==L"Duplicate ASI"; }));
        // Same size is only a filter. Different bytes must leave the adapter eligible.
        Write(other,std::string(fs::file_size(client),'x'));
        assert(DiscoverMods().size()==1);
        assert(DiscoverMods(true).size()==1);
        const auto& changed=CurrentDiscovery().legacyFiles.value();
        assert(std::none_of(changed.begin(),changed.end(),[](const auto& f){ return f.status==L"Duplicate ASI"; }));
        fs::remove(other);
    }
    // Unrelated oversized ASIs limit the display scan only.
    for (auto name:{"one.asi","two.asi"}) {
        Write(bin/name,"x");
        fs::resize_file(bin/name,33*1024*1024);
    }
    assert(DiscoverMods(true).size()==1);
    const auto& partial=CurrentDiscovery().legacyFiles.value();
    assert(std::any_of(partial.begin(),partial.end(),[](const auto& f){ return f.status==L"Incomplete"; }));
    for (auto name:{"one.asi","two.asi"}) fs::remove(bin/name);
    Write(rules/"duplicate.json",def);
    assert(DiscoverMods().empty());
    fs::remove(rules/"duplicate.json");
    const auto copy = mods/"Copy"/client.filename();
    fs::create_directories(copy.parent_path());
    fs::copy_file(client,copy);
    assert(DiscoverMods().empty());
    fs::remove(copy);

    const auto extra = client.parent_path()/"helper.dll";
    Write(extra,"unknown");
    assert(!legacy::HasAsiEntry(extra) && DiscoverMods().empty());
    fs::remove(extra);
    auto owned = library/"Mods/vortex.deployment.test.json";
    Write(owned,R"({"files":[{"relPath":"Test Client/AdapterCounter.dll"}]})");
    assert(DiscoverMods().empty());
    fs::remove(owned);
    auto proxy = mods/"Copy/dxgi.dll";
    fs::copy_file(client,proxy);
    Write(rules/"proxy.json",Definition(proxy,"proxy"));
    fs::remove(rule);
    assert(DiscoverMods().empty());
    fs::remove(proxy);
    fs::remove(rules/"proxy.json");
    Write(rule,def);

    std::wstring error;
    Write(rule,def.substr(0,def.size()-1) + R"(,"requires":["missing"]})");
    assert(DiscoverMods().empty());
    Write(rule,def);
    auto original = Digest(client);
    std::ofstream(client,std::ios::app) << "updated";
    assert(!Manage(first,0,0,0,error) && DiscoverMods().empty());
    fs::copy_file("AdapterCounter.dll",client,fs::copy_options::overwrite_existing);
    Write(client.parent_path()/"reFramework.state.json",
        R"({"id":"legacy.counter","@enabled":true,"sha256":")" + Hex(original) + "\"}");
    auto modsNow = DiscoverMods();
    assert(modsNow.size()==1 && modsNow.front().fields.front().saved);
    assert(Manage(modsNow,0,0,1,error) && PendingRestart(modsNow));
    assert(!GetModuleHandleW(L"AdapterCounter.dll"));
    auto approved = DiscoverMods();
    assert(approved.front().fields.front().saved && !approved.front().fields.front().active);
    {
        auto second = ActiveProfiles(bin);
        second.current = L"Alternate";
        ProfilePreview preview(second);
        assert(!DiscoverMods().front().fields.front().saved);
    }
    const auto moved = library/"Mods/Moved";
    fs::rename(client.parent_path(),moved);
    assert(DiscoverMods().front().fields.front().saved);
    fs::rename(moved,client.parent_path());

    std::ofstream(client,std::ios::app) << "new revision";
    Write(rule,Definition(client,"counter"));
    assert(DiscoverMods().front().fields.front().saved);
    fs::copy_file("AdapterCounter.dll",client,fs::copy_options::overwrite_existing);
    Write(rule,def);
    Write(rules/"sample.json",Definition(sample,"sample"));
    auto both = DiscoverMods();
    assert(both.size()==2 && both[0].fields.front().saved);
    assert(Manage(both,1,0,1,error));
    assert(GroupOf(both[0]) == LoadGroup::GameReady && GroupOf(both[1]) == LoadGroup::GameReady);
    assert(SaveOrder(both,{1,0},false,error));
    auto plan = Resolve(DiscoverMods());
    assert(plan.order.size()==2 && plan.order.front()==1);

    // Remove the adapter rule between early discovery and gameReady.
    StartPhase(RF_PRE_MOUNT);
    fs::remove(rules/"sample.json");
    StartPhase(RF_GAME_READY);
    StartPhase(RF_GAME_READY);
    assert(!GetModuleHandleW(L"LegacyExample.asi"));
    auto module = GetModuleHandleW(L"AdapterCounter.dll");
    assert(module);
    auto count = reinterpret_cast<unsigned(*)()>(GetProcAddress(module,"StartCount"));
    assert(count && count()==1);
    auto active = DiscoverMods();
    assert(active.size()==1 && active.front().fields.front().active);
    assert(Manage(active,0,0,0,error) && PendingRestart(active));
    assert(GetModuleHandleW(L"AdapterCounter.dll")==module && count()==1);
    assert(Digest(client)==original && !fs::exists(client.parent_path()/"reFramework.json"));
    assert(!DiscoverMods().front().fields.front().saved);
    std::puts("Legacy DLL approvals, isolation, restart, load order, and original files passed");
}
}

int main() { Run(); }
