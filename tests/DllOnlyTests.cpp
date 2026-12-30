#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <chrono>
#include "CompatibilityTools.h"
#include "Startup.h"
#include "ArchiveService.h"
#include "Libraries.h"
#include "Management.h"
#include "Restart.h"
#include "AutoArchives.h"
#include "ShaderCompatibility.h"
#include <cassert>
#include <fstream>
#include <cstdio>

namespace settings { void Trace(const char*, ...) {} }
using namespace settings::mcm;
extern "C" int RF_UseParallelOutfitCache() noexcept;

static void CheckShaderCompatibility(const fs::path& bin) {
    using namespace shader_compatibility;
    const auto injector = L"546786137989358ffc37548f81f3576740add699c799637bae65e903f425723f";
    const auto wrapper = L"f12dbe3e59a135838811a421d851bf15f219ca4d3247cbc92dbcb547ab618f88";
    assert(KnownPair(injector, wrapper));
    assert(!KnownPair(L"newer injector", wrapper));
    assert(!KnownPair(injector, L"different wrapper"));
    assert(!KnownPair(wrapper, injector));
    assert(std::wstring_view(advice).find(L"Update Shader Injector") == 0);

    fs::create_directories(bin);
    assert(!Installed(bin));
    std::ofstream(bin / "dsound.dll") << "unrelated";
    fs::resize_file(bin / "dsound.dll", 2012672);
    assert(!Installed(bin));
    std::ofstream(bin / "d3d12.dll") << "unrelated";
    fs::resize_file(bin / "d3d12.dll", 812755);
    assert(!Installed(bin));
    assert(fs::file_size(bin / "dsound.dll") == 2012672);
    assert(fs::file_size(bin / "d3d12.dll") == 812755);
}

static void CheckCompatibilityTools(const Registry& installed) {
    using namespace isolation;
    auto baseline=installed;
    auto& session=Current();
    session=Session{};
    session.Apply(baseline);
    assert(session.started && !session.Locked() && !PendingRestart(baseline));
    auto trial=Trial{{L"a",L"b",L"c",L"d",L"e"}};
    assert(trial.Paused()==Ids({L"a",L"b",L"c"}));
    assert(trial.Answer(true).candidates==Ids({L"d",L"e"}));
    assert(trial.Answer(false).candidates==trial.Paused());
    auto required=baseline;
    required[1].manager.requiresIds.push_back(L"a");
    assert(Eligible(required)==Ids({L"b"}));
    Trial decoded;
    const auto encoded=Encode(baseline,Trial{{L"a",L"b"}});
    assert(Decode(baseline,encoded,decoded));
    assert(!Decode(required,encoded,decoded) && !Decode(baseline,encoded+"extra",decoded));
    auto changed=baseline;
    changed.front().fields[0].saved=0;
    assert(!Decode(changed,encoded,decoded));

    compatibility::Owners owners;
    for (auto id:{8,9}) for (const auto& mod:baseline)
        owners[id].insert((fs::path(mod.folder)/"Packages/Main.utoc").wstring());
    Registry pages=baseline;
    pages[1].fileStem=L"Cloud_Murasame_Battle_Garb_with_custom_weapon_and_accessories_P";
    pages[1].menuName=labels::Words(pages[1].fileStem,true);
    const auto full=labels::FullWords(pages[1].fileStem,true);
    assert(full.size()>32 && pages[1].DisplayName()!=full);
    Mod page;
    page.id=L"@compatibility";
    page.readOnly=true;
    compatibility::Install(page,pages,owners,Resolve(pages));
    pages.insert(pages.begin(),page);
    auto& menu=pages.front();
    auto press=[&](std::wstring action) {
        for (size_t i=0;i<menu.fields.size();++i)
            if (menu.fields[i].id==action) return menu.inspect(menu,pages,int(i));
        assert(false);
        return -1;
    };
    press(L"groups");
    assert(menu.informationPath==std::vector<std::wstring>({L"Conflict Inspector"}));
    assert(menu.fields.size()==2 && menu.fields[1].choices[0]==L"Possible conflict");
    assert(menu.fields[1].label.find(full)==0);
    press(L"group:0");
    assert(menu.informationPath==std::vector<std::wstring>({L"Conflict Inspector",L"Details"}));
    assert(menu.fields.size()==6 && menu.fields[2].id==L"open:b");
    assert(menu.fields[2].label==full);
    assert(press(L"open:a")==1 && press(L"open:b")==2);
    assert(menu.findings.size()==4 && menu.findings[1].find(L"packages=2")!=std::wstring::npos);
    auto report=startup::SupportReport(pages);
    assert(!report.empty() && ReadConfig(report).find("Possible conflict packages=2")!=std::string::npos);
    press(L"groups");
    press(L"home");
    assert(menu.informationPath.empty());
    press(L"isolate");
    assert(menu.informationPath==std::vector<std::wstring>({L"Isolation Mode"}));
    press(L"pin:a");
    assert(menu.fields[1].id.empty());
    press(L"pin:a");
    press(L"start");
    assert(menu.informationPath==std::vector<std::wstring>({L"Isolation Mode",L"Confirm"}));
    press(L"isolate"); // Cancel.
    assert(menu.informationPath==std::vector<std::wstring>({L"Isolation Mode"}));
    assert(!session.Locked());
    press(L"start");
    press(L"apply");
    assert(menu.isolationLock && PendingRestart(pages) && !session.Stage(pages,{}));
    std::wstring error;
    assert(!Manage(pages,1,0,0,error));
    auto same=baseline;
    session.Apply(same);
    assert(!same.front().isolated);
    Session restart;
    auto isolated=baseline;
    restart.Apply(isolated);
    assert(isolated.front().isolated && !isolated.front().fields[0].active && isolated[1].fields[0].active);
    assert(!PendingRestart(isolated) && restart.round.candidates.size()==2);
    assert(restart.Stage(isolated,restart.round.Answer(false)) && restart.suspect==L"a");
    Session restored;
    same=baseline;
    restored.Apply(same);
    assert(!restored.Locked() && same[0].fields[0].active && same[1].fields[0].active);
    assert(restored.Stage(same,Trial{{L"a",L"b"}}));
    Session stale;
    stale.Apply(changed);
    assert(stale.stale && !changed.front().isolated && stale.Stage(changed,{}));
    session=Session{};
    session.Apply(same);
    assert(!session.Locked());
}

int main() {
    auto bin = GameBin();
    CheckShaderCompatibility(bin / "Graphics");
    auto paks = bin.parent_path().parent_path() / "Content/Paks";
    auto root = bin / "reLink/Mods";
    fs::create_directories(paks);
    std::ofstream(bin / "reLink.portable");
    fs::create_directories(root / "A/Packages");
    fs::create_directories(root / "A/Patches/Fix");
    fs::create_directories(root / "B/Packages");
    std::ofstream(root / "A/Packages/A.pak") << "a";
    std::ofstream(root / "A/Patches/Fix/Fix.pak") << "patch";
    std::ofstream(root / "B/Packages/B.pak") << "b";
    std::ofstream(root / "B/Packages/B.ucas") << "data";
    std::string header = "-==--==--==--==-";
    header.resize(64);
    header[56] = 7;
    std::ofstream(root / "B/Packages/B.utoc",std::ios::binary) << header;
    std::ofstream(root / "A/reLink.json") << R"({
      "schema":2,"id":"a","name":"A","description":"Test",
      "management":{"type":"archive","patches":[
      {"id":"fix","path":"Patches/Fix","requires":["b"]}]}})";
    std::ofstream(root / "B/reLink.json") << R"({
      "schema":2,"id":"b","name":"B","description":"Test","management":{"type":"archive"}})";
    auto book = ReadLibraries(bin);
    fs::create_directory(ProfilesFolder(book.profiles,true) / "Testing");
    std::wstring error;
    assert(StageProfile(book,L"Testing",error) && ReadProfiles(bin).current == L"Default");
    fs::create_directory(paks / "~reLink");
    assert(!FinishLibraries(false) && ReadProfiles(bin).current == L"Default");
    fs::remove(paks / "~reLink");
    // A rejected parent must stop before its dependent patch.
    DiscoveryReport report;
    auto rejected = ScanPackages(report);
    // The second package explicitly depends on the first in this case.
    rejected[1].manager.requiresIds.push_back(L"a");
    unsigned calls = 0;
    try {
        MountInstalledArchives(rejected,[&](const fs::path&,unsigned,uint64_t){ ++calls; return false; });
        assert(false);
    } catch (const wchar_t*) { assert(calls == 1 && !rejected[0].fields[0].active); }
    // Independent packages survive failures in either direction. A patch
    // needs both its owner and every input to have succeeded.
    for (auto bad : {"A.pak","B.pak"}) {
        auto independent = ScanPackages(report);
        calls = 0;
        try {
            MountInstalledArchives(independent,[&](const fs::path& path,unsigned,uint64_t) {
                ++calls;
                assert(path.filename() != "Fix.pak");
                return path.filename() != bad;
            });
            assert(false);
        } catch (const wchar_t*) {
            assert(calls == 2);
            assert((independent[0].fields[0].active != 0) == (std::string(bad) != "A.pak"));
            assert((independent[1].fields[0].active != 0) == (std::string(bad) != "B.pak"));
        }
    }
    // A foreign broken index, an empty merge folder, and a bad patch
    // must not prevent either independent base package from starting.
    fs::create_directories(bin/"reLink/Merges");
    std::ofstream(paks/"unrelated.utoc") << "short";
    const auto fix=root/"A/Patches/Fix/Fix.pak";
    fs::rename(fix,bin/"saved.pak");
    auto isolated=ScanPackages(report);
    calls=0;
    try {
        MountInstalledArchives(isolated,[&](const fs::path& file,unsigned,uint64_t) {
            assert(file.filename()=="A.pak" || file.filename()=="B.pak");
            ++calls;
            return true;
        });
        assert(false);
    } catch (const wchar_t*) { assert(calls==2); }
    fs::rename(bin/"saved.pak",fix);
    fs::remove(paks/"unrelated.utoc");
    fs::remove(bin/"reLink/Merges");
    // Give C the same source filename as B, with a separate destination.
    const auto extra=root/"C";
    fs::create_directories(extra/"Packages");
    std::ofstream(extra/"reLink.json") << R"({
      "schema":2,"id":"c","name":"C","description":"Test","management":{"type":"archive"}})";
    for (auto ext : {".pak",".utoc",".ucas"}) {
        const auto name=std::string("B")+ext;
        fs::copy_file(root/"B/Packages"/name,extra/"Packages"/name);
    }
    auto checkMounts=[&](bool expectFailure, unsigned expected) {
        auto packages=ScanPackages(report);
        assert(packages.size()==3);
        unsigned attempts=0;
        bool failed=false;
        try {
            MountInstalledArchives(packages,[&](const fs::path& file,unsigned,uint64_t) {
                if (expected==1) assert(file.filename()=="A.pak");
                ++attempts;
                return true;
            });
        } catch (const wchar_t*) { failed=true; }
        assert(attempts==expected && failed==expectFailure);
    };
    checkMounts(false,3); // Identical sets share a single mount.
    std::ofstream(extra/"Packages/B.ucas") << "different";
    checkMounts(true,3); // Same ID, distinct payload. A and its patch survive.
    header[56]=8;
    std::ofstream(extra/"Packages/B.utoc",std::ios::binary) << header;
    checkMounts(false,4); // Distinct IDs can share the filename.
    const auto rules=bin/"reLink/Merges";
    fs::create_directories(rules);
    std::ofstream(rules/"pair.txt") << std::string(64,'0') << " b c";
    checkMounts(true,1); // Failed merge blocks B, C, and the dependent patch.
    fs::remove(rules/"pair.txt");
    fs::remove(rules);
    fs::rename(extra,bin/"held-C");
    assert(FinishLibraries(false) && ReadProfiles(bin).current == L"Testing");
    auto disabled = ScanPackages(report);
    assert(disabled.size()==2 && !disabled[0].fields[0].saved && !disabled[1].fields[0].saved);
    book = ReadLibraries(bin);
    assert(StageProfile(book,L"Default",error));
    assert(!RF_UseParallelOutfitCache());
    StartPhase(RF_PRE_MOUNT);
    assert(RF_UseParallelOutfitCache()); // No graphics mods in this fixture.
    assert(ReadProfiles(bin).current == L"Default" && !ReadLibraries(bin).Pending());
    std::vector<fs::path> seen;
    unsigned rank = 0;
    MountStartupArchives([&](const fs::path& file, unsigned priority, uint64_t id) {
        assert(priority > rank && id == (file.filename()=="B.pak" ? 7 : 0));
        rank = priority;
        seen.push_back(file.filename());
        return true;
    });
    assert((seen == std::vector<fs::path>{"A.pak","B.pak","Fix.pak"}));
    MountStartupArchives([](const fs::path&,unsigned,uint64_t){ assert(false); return false; });
    auto mods = DiscoverMods();
    assert(mods.size()==2 && mods[0].fields[0].active && mods[1].fields[0].active);
    CheckCompatibilityTools(mods);
    assert(Manage(mods,1,0,0,error) && PendingRestart(mods));
    assert(!fs::exists(paks / "~reLink") && ReadConfig(root / "B/Packages/B.pak")=="b");
    assert(!RestartAvailable() && ScheduleExit(false) && !ScheduleExit(true));
    assert(!CloseForRestart(true));
    assert(WaitForPreviousGame());
    SetEnvironmentVariableW(L"RF_RESTART_PARENT",L"invalid");
    assert(!WaitForPreviousGame() && WaitForPreviousGame());
    auto loose = paks/"~mods"/"Stock_P.pak";
    fs::create_directories(loose.parent_path());
    std::ofstream(loose) << "stock";
    std::ofstream(root/"Independent.pak") << "addon";
    std::ofstream(paks/"Independent.ucas") << "orphan";
    auto mixed = ScanPackages(report);
    FreezeArchiveChoices(mixed);
    unsigned priority = 3;
    assert(AllowArchive(loose,priority) && priority == 3);
    calls = 0;
    try {
        MountInstalledArchives(mixed,[&](const fs::path& file,unsigned,uint64_t) {
            ++calls;
            assert(file.filename()=="A.pak");
            return true;
        });
        assert(false);
    } catch (const wchar_t*) { assert(calls == 1); }
    // The overview builds its warning rows separately from Conflict Inspector.
    const std::wstring warning=L"GameplayEnhancement_EnemyDensity_P";
    const auto blocked=warning+L"_Alternate_Version_With_A_Distinct_Suffix_To_Show_On_Focus";
    settings::archives::RecordBlock(warning+L".pak",L"Check archive",true);
    settings::archives::RecordBlock(blocked+L".pak",L"Cannot mount");
    Registry overview;
    AddCompatibilityPage(overview,bin);
    assert(!overview.empty() && overview.front().id==L"@compatibility");
    auto has=[&](const std::wstring& name,const wchar_t* status) {
        const auto& rows=overview.front().fields;
        return std::any_of(rows.begin(),rows.end(),[&](const Field& f) {
            return f.label==name && f.choices.front()==status;
        });
    };
    assert(has(warning,L"Warning") && has(blocked,L"Blocked"));
    std::puts("Full compatibility warning and blocked archive labels passed");
    std::puts("DLL-only profile validation, direct mounts, patch priority, and restart guards passed");
}
