#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Management.h"
#include "ArchiveService.h"
#include "../sdk/Catalog.h"
#include "Layouts.h"
#include <cassert>
#include <fstream>
#include <cstdio>

namespace settings { void Trace(const char*, ...) {} }
using namespace settings::mcm;

namespace {
void Archive(const fs::path& folder, const char* name, uint64_t container, uint64_t asset) {
    fs::create_directories(folder);
    const auto base = folder / name;
    std::ofstream(fs::path(base).replace_extension(".pak")) << "pak";
    std::ofstream(fs::path(base).replace_extension(".ucas")) << "data";
    char h[166]{};
    memcpy(h, "-==--==--==--==-", 16);
    h[16] = 2;
    h[20] = static_cast<char>(144);
    h[24] = 1;
    h[32] = 12;
    memcpy(h+56, &container, 8);
    memcpy(h+144, &asset, 8);
    h[155] = 2;
    std::ofstream(fs::path(base).replace_extension(".utoc"),std::ios::binary).write(h,sizeof h);
}

void Legacy(const fs::path& root) {
    for (auto name : {"first", "second", "changed", "bad"}) {
        auto folder = root / name;
        fs::create_directories(folder);
        std::ofstream(folder / "reFramework.json")
            << "{\"id\":\"" << name << "\",\"name\":\"" << name
            << "\",\"description\":\"Fixture\",\"management\":{\"type\":\"native\",\"adapter\":\"initializeASI\",\"autoStart\":false"
            << (std::string(name) == "bad" ? ",\"hot\":true" : "") << "}}";
        fs::copy_file("LegacyExample.asi", folder / "plugin.asi");
    }
    auto mods = DiscoverMods();
    assert(mods.size() == 3);
    std::wstring error;
    for (int i=0; i<3; ++i) {
        assert(!mods[i].manager.hot && mods[i].manager.initializeAsi);
        assert(Manage(mods,i,0,1,error));
    }
    assert(PendingRestart(mods));
    std::ofstream(root / "changed/plugin.asi",std::ios::app) << "changed";
    BootMods();
    auto a = GetModuleHandleW((root / "first/plugin.asi").c_str());
    auto b = GetModuleHandleW((root / "second/plugin.asi").c_str());
    assert(a && b && a != b && !GetModuleHandleW((root / "changed/plugin.asi").c_str()));
    auto after = DiscoverMods();
    auto& changed = after.at(0);
    assert(changed.id == L"changed" && changed.FailedStartup());
    assert(changed.fields[0].saved && !changed.fields[0].active && changed.fields[0].blocked);
    assert(!PendingRestart(after) && changed.manager.status.find(L"DLL") != std::wstring::npos);
    auto snapshot = after;
    AddCompatibilityPage(snapshot, GameBin());
    assert(snapshot.front().menuName.find(L"[") != std::wstring::npos);
    bool found = false;
    for (const auto& row : snapshot.front().fields)
        if (row.label == changed.name && row.choices.front() == L"Failed") found = true;
    assert(found);
    assert(Manage(after,0,0,0,error) && !after[0].FailedStartup());
    assert(Manage(after,0,0,1,error) && PendingRestart(DiscoverMods()));
    assert(Manage(after,0,0,0,error) && !PendingRestart(DiscoverMods()));
    for (auto handle : {a,b}) {
        auto count = reinterpret_cast<unsigned(*)()>(GetProcAddress(handle,"StartCount"));
        assert(count && count()==1);
    }
}
}

void CheckLoadLibrary(const fs::path& bin, const std::string& stage) {
    const auto folder = bin.parent_path().parent_path() / "Mods/Attach";
    const auto dll = folder / "Example.dll";
    const auto manifest = folder / "reFramework.json";
    const auto write = [&](const char* adapter) {
        std::ofstream(manifest) << R"({"schema":2,"id":"attach","name":"Example","description":"Test.",
            "management":{"type":"native","phase":"preMount","adapter":")" << adapter <<
            R"(","binary":"Example.dll"}})";
    };
    if (stage == "load") {
        fs::create_directories(folder);
        fs::copy_file("LegacyExample.asi", dll);
        assert(DiscoverMods().empty() && !GetModuleHandleW(dll.c_str()));
        write("loadLibrary");
    }
    auto mods = DiscoverMods();
    assert(mods.size() == 1 && mods[0].manager.loadBinary == L"Example.dll");
    assert(!mods[0].manager.hot && mods[0].fields[0].apply == Apply::Restart);
    assert(!GetModuleHandleW(dll.c_str()));
    std::wstring error;
    if (stage == "load") {
        assert(mods[0].fields[0].saved && !mods[0].fields[0].active);
        auto copies = mods;
        copies.push_back(mods.front());
        copies[1].id = L"second";
        copies[1].manager.loadBinary = L"Other.dll";
        assert(Resolve(copies).order.empty()); // Same bytes under another name.
        copies[1].manager.digest = L"different";
        copies[1].manager.loadBinary = L"EXAMPLE.dll";
        assert(Resolve(copies).order.empty());
        copies[1].fields[0].saved = 0;
        assert(Resolve(copies).order.size() == 1);
        write("dualMode");
        assert(!Manage(mods,0,0,0,error)); // Stale adapter identity.
        write("loadLibrary");
    }
    if (stage == "collision") fs::copy_file(dll,bin / dll.filename());
    if (stage != "missed") settings::archives::Begin();
    BootMods();
    auto after = DiscoverMods();
    assert(after.size() == 1);
    const auto module = GetModuleHandleW(dll.c_str());
    if (stage == "load") {
        assert(module && after[0].fields[0].active);
        auto count = reinterpret_cast<unsigned(*)()>(GetProcAddress(module,"StartCount"));
        assert(count && count() == 0); // The adapter must never call InitializeASI.
        assert(Manage(after,0,0,0,error) && PendingRestart(after));
        assert(GetModuleHandleW(dll.c_str()) == module && count() == 0);
    } else if (stage == "missed") {
        assert(!module && after[0].FailedStartup() && !PendingRestart(after));
        assert(after[0].manager.status.find(L"pre-mount") != std::wstring::npos);
        assert(Manage(after,0,0,0,error) && !PendingRestart(after));
        assert(Manage(after,0,0,1,error) && PendingRestart(DiscoverMods()));
    } else if (stage == "off") {
        assert(!module && !after[0].fields[0].saved);
        assert(Manage(after,0,0,1,error) && PendingRestart(after) && !GetModuleHandleW(dll.c_str()));
    } else {
        assert(stage == "collision" && !module && after[0].FailedStartup());
        assert(after[0].manager.status.find(L"standalone") != std::wstring::npos);
    }
    std::printf("loadLibrary %s passed\n",stage.c_str());
}

int main(int argc, char** argv) {
    const auto bin = GameBin();
    if (argc == 2 && std::string(argv[1]) != "preloaded") {
        CheckLoadLibrary(bin,argv[1]);
        return 0;
    }
    if (argc == 2) {
        // Simulate another loader starting a manually approved ASI before gameReady.
        const auto folder = bin / "reFramework/Mods/AlreadyLoaded";
        fs::create_directories(folder);
        const auto dll = folder / "plugin.asi";
        fs::copy_file("LegacyExample.asi",dll);
        std::ofstream(folder/"reFramework.json") << R"({
            "id":"existing","name":"Existing","description":"Loader coexistence",
            "management":{"type":"native","adapter":"initializeASI","autoStart":false}})";
        auto mods = DiscoverMods();
        std::wstring error;
        assert(mods.size()==1 && Manage(mods,0,0,1,error));
        auto module = LoadLibraryW(dll.c_str());
        assert(module);
        auto start = reinterpret_cast<void(*)()>(GetProcAddress(module,"InitializeASI"));
        auto count = reinterpret_cast<unsigned(*)()>(GetProcAddress(module,"StartCount"));
        assert(start && count);
        start();
        BootMods();
        auto after = DiscoverMods();
        assert(after.size()==1 && after.front().FailedStartup() && !PendingRestart(after));
        assert(after.front().manager.status.find(L"already loaded") != std::wstring::npos);
        assert(GetModuleHandleW(dll.c_str())==module && count()==1);
        assert(Manage(after,0,0,0,error) && count()==1);
        std::puts("Preloaded ASI retained by original loader without duplicate initialization");
        return 0;
    }
    const auto root = bin / "reFramework/Mods";
    const auto paks = bin.parent_path().parent_path() / "Content/Paks";
    fs::create_directories(paks);
    Legacy(root);
    Archive(root / "A/Packages","One",10,100);
    Archive(root / "B/Packages","Two",11,100);
    Archive(root / "A/Patches/Basic","Basic",12,100);
    Archive(root / "A/Patches/Combined","Both",13,100);
    std::ofstream(root / "A/reFramework.json") << R"({
        "schema":2,"id":"a","name":"A","description":"Test",
        "management":{"type":"archive","contributions":[
           {"kind":"party","id":"hero","label":"Guest","reference":"GuestAsset"}],
          "patches":[
          {"id":"basic","path":"Patches/Basic","requires":["b"]},
          {"id":"combined","path":"Patches/Combined","requires":["b"],
           "versions":{"b":"2"},"supersedes":["basic"]}
        ]}})";
    std::ofstream(root / "B/reFramework.json") << R"({
        "schema":2,"id":"b","name":"B","description":"Test","version":"2",
        "management":{"type":"archive"}})";
    fs::create_directories(root / "Invalid");
    std::ofstream(root / "Invalid/reFramework.json") << R"({
        "id":"invalid","name":"Invalid","description":"Test",
        "management":{"type":"archive","patches":[
          {"id":"bad","path":"Patches/../x","requires":["b"]}]}})";
    auto mods = DiscoverMods();
    assert(mods.size() == 5 && mods[0].id==L"a" && mods[1].id==L"b");
    const auto* api = RF_GetCatalog(RF_CATALOG_V1);
    assert(api && !RF_GetCatalog(2) && api->installed(L"a") && !api->active(L"a"));
    assert(mods[0].fields[0].saved && mods[1].fields[0].saved);
    mods[1].fields[0].saved = 0; // Test the missing prerequisite first.
    assert(SelectPatches(mods, Resolve(mods)).empty());
    mods[1].fields[0].saved = 1;
    auto selected = SelectPatches(mods, Resolve(mods));
    assert(selected.size()==1 && selected[0].rule.id==L"combined");
    assert(ApplyArchives(bin,mods));
    auto page = mods;
    AddCompatibilityPage(page,bin);
    assert(page.front().readOnly && page.front().id==L"@compatibility");
    auto& rows = page.front().fields;
    assert(rows.size() == 8 && rows[0].choices.front()==L"3" && rows[2].choices.front()==L"1");
    assert(rows[4].help==L"combined" && rows[7].help.find(L"patch.combined")!=std::wstring::npos);
    // The malformed patch and the unsupported hot ASI remain visible.
    assert(rows[5].label == L"Invalid package" && rows[6].label == L"Invalid package");
    const auto skipped = rows[5].help + rows[6].help;
    assert(skipped.find(L"Invalid") != skipped.npos && skipped.find(L"bad") != skipped.npos);
    // A file in place of a directory must not hide results from later roots.
    std::ofstream(paks/"~mods") << "not a directory";
    auto partial = mods;
    AddCompatibilityPage(partial,bin);
    assert(partial.front().id==L"@compatibility" && partial.front().fields[0].choices.front()==L"3");
    assert(std::stoi(partial.front().fields[1].choices.front()) == std::stoi(rows[1].choices.front()) + 1);
    fs::remove(paks/"~mods");
    Archive(paks/"~mods/Left","Main",77,700);
    Archive(paks/"~mods/Right","Main",78,700);
    auto duplicatePage=mods;
    AddCompatibilityPage(duplicatePage,bin);
    const auto& collisions=duplicatePage.front().fields;
    assert(collisions[2].choices.front()==L"2");
    assert(collisions.back().help.find(L"Left/Main")!=std::wstring::npos);
    assert(collisions.back().help.find(L"Right/Main")!=std::wstring::npos);
    mods[0].manager.patches[0].supersedes = {L"combined"};
    assert(!ApplyArchives(bin,mods));
    mods[0].manager.patches[0].supersedes.clear();
    mods[1].version=L"1";
    selected=SelectPatches(mods,Resolve(mods));
    assert(selected.size()==1 && selected[0].rule.id==L"basic");
    assert(ApplyArchives(bin,mods));
    mods[1].fields[0].saved=0;
    assert(ApplyArchives(bin,mods));
    size_t count{};
    for (auto& file : fs::directory_iterator(paks / "~reFramework"))
        if (file.path().extension()==".pak") ++count;
    assert(count==1);
    for (int i : {0,1}) {
        auto& mod = mods[i];
        if (!i) assert(mod.manager.contributions.size()==1 && mod.manager.contributions[0].id==L"hero");
        else mod.manager.contributions.push_back({L"hero",L"party",L"Guest",L"GuestAsset"});
        mod.fields[0].active = 1;
        mod.fields[1].active = i;
        CacheManagement(mod);
    }
    RF_Contribution result[2]{};
    assert(api->list(L"party",result,2)==2 && std::wstring(result[0].identity)==L"a:hero");
    mods[0].fields[1].active = 3;
    CacheManagement(mods[0]);
    assert(api->list(nullptr,result,1)==2 && std::wstring(result[0].identity)==L"b:hero");
    mods[0].fields[0].active = 0;
    CacheManagement(mods[0]);
    assert(api->list(L"party",nullptr,0)==1 && !api->list(L"equipment",nullptr,0));
    std::puts("Legacy activation, conditional patches, cycle rollback, package overlap, and removal passed");
}
