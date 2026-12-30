#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Startup.h"
#include "ReportRuntime.h"
#include "ReportDisplay.h"
#include "DllVersion.h"
#include "ReportScan.h"
#include "ArchiveService.h"
#include "ArchiveFixture.h"
#include "StartupLoadout.h"
#include "Management.h"
#include <cassert>
#include <cstdio>
#include <fstream>

namespace settings { void Trace(const char*, ...) {} }
using namespace settings::mcm;
namespace {
bool Ready() { return true; }

void TestDisplay() {
    using namespace settings::report;
    const FrameSample first{100,{}};
    FrameSample last{220,first.time+std::chrono::seconds(2)};
    assert(last.RateSince(first)==60.0);
    assert(last.RateSince({})==0 && first.RateSince(last)==0);
    last.time=first.time+std::chrono::milliseconds(100);
    assert(last.RateSince(first)==0);
    last.time=first.time+std::chrono::seconds(2);
    last.count=100;
    assert(last.RateSince(first)==0);
    const Display ultrawide{3440,1440,1920,1080,144};
    const auto text=ultrawide.Summary(59.94);
    assert(text.find("Display resolution: 3440x1440 (aspect ratio 43:18)\r\n")!=text.npos);
    assert(text.find("Game client area: 1920x1080 (aspect ratio 16:9)\r\n")!=text.npos);
    assert(text.find("DPI scaling (game window): 150% (144 DPI)")!=text.npos);
    assert(text.find("Frame rate (reLink Settings average): 59.9 FPS")!=text.npos);
    const Display portrait{1080,1920,0,0,120};
    const auto partial=portrait.Summary(0);
    assert(partial.find("aspect ratio 9:16")!=partial.npos && partial.find("125%")!=partial.npos);
    assert(partial.find("Game client area: unknown")!=partial.npos);
}
}

int main(int argc, char** argv) {
    assert(argc == 2);
    const std::string overflow="Unhandled Exception: EXCEPTION_STACK_OVERFLOW";
    const std::string pair="DSOUND  0x00001234 + 2918f  \r\nd3d12 0x4444 + 288b8\n";
    std::string cycle;
    for (int i=0; i<8; ++i) cycle+=pair;
    auto frames=[](const std::string& body) {return "<PCallStack>\n"+body+"</PCallStack>";};
    assert(startup::GraphicsLoop(overflow, frames("DSOUND 0x1234 + 29165\n"+cycle)));
    assert(!startup::GraphicsLoop("EXCEPTION_ACCESS_VIOLATION",frames(cycle)));
    assert(!startup::GraphicsLoop(overflow,frames(pair)));
    assert(!startup::GraphicsLoop(overflow,frames("")+"<Thread>"+cycle+"</Thread>"));
    assert(!startup::GraphicsLoop(overflow,frames(cycle.substr(0,4*pair.size())+"other 0x1111 + 4444\n"+cycle.substr(4*pair.size()))));
    assert(!startup::GraphicsLoop(overflow,frames(cycle.replace(4*pair.size()+19,2,"ee"))));
    assert(!startup::PreviousGraphicsLoop());
    startup::Enable();
    std::string mode = argv[1];
    auto bin = GameBin();
    auto folder = bin / "reLink/Mods/Abort";
    auto recovery = ProfileHome(bin) / "Recovery";
    auto marker = recovery / "startup.txt";
    auto good = recovery / "last-good.txt";
    auto seed = folder / "reLink.state.json";
    if (mode == "clean") {
        TestDisplay();
        fs::create_directories(folder);
        auto dll = folder / "reLinkPlugin.dll";
        fs::copy_file("AbortStartup.dll", dll);
        std::ofstream(folder / "reLink.json") <<
            R"({"id":"test.abort","name":"Abort","description":"Recovery test","management":{"type":"native"}})";
        std::ofstream(seed) << R"({"id":"test.abort","@enabled":false,"@order":17})";
        settings::archives::Begin();
        // A checksum warning that Unreal accepts must allow the clean checkpoint below.
        const auto pak=bin/"warning.pak";
        archive_fixture::Container warning;
        warning.data.back() ^= 1;
        warning.Save(pak);
        RF_Request request{sizeof(RF_Request),RF_LOOSE_ARCHIVE,3,1,pak.c_str(),L"warning.pak",17};
        int outcome{};
        assert(settings::archives::Route(request,[](void*,const wchar_t*) -> uintptr_t {
            return 1;
        },nullptr,outcome) && outcome==RF_MOUNTED);
        assert(settings::archives::BlockedArchives().back().warning);
        BootMods();
        assert(!startup::Safe() && fs::file_size(marker));
        assert(startup::SaveReport().empty());
        Registry sample(1);
        sample.front().name=L"Example";
        sample.front().id=L"C:\\private\\user";
        sample.front().fields.push_back({L"text",L"",L"",Control::Dropdown,{L"secret"}});
        sample.front().fields.front().presentation=Presentation::Text;
        settings::archives::RecordBlock(L"sample.pak",L"Rejected by loader");
        settings::archives::RecordBlock(L"private/folder",L"Hidden");
        assert(scan::Lookup(L"end/binaries/win64/ff7rebirth_.exe",false)->size==124317952);
        assert(scan::Lookup(L"end/binaries/win64/ff7rebirth_.exe",true)->size==126263624);
        assert(!scan::Lookup(L"engine/plugins/fsrsubset/binaries/thirdparty/win64/amd_fidelityfx_upscaler_dx12.dll",true));
        assert(std::string(scan::Identify("64646bbb2928bcccc75d1e68f8905ba9f2fb14982f84fa632c65b6fad14e3ce9"))=="retroFITS 1.2.0");
        const auto stock=scan::Lookup(L"end/binaries/win64/dstorage.dll",false);
        assert(scan::Matches(stock,stock->size,stock->hash));
        assert(!scan::Matches(stock,stock->size,"different"));
        assert(!scan::Matches(stock,stock->size+1,stock->hash));
        for (const auto name:{"retroFITS-auto-stock-smoke","retroFITS-startup-smoke-held"}) {
            const auto backupDir=bin.parent_path()/name;
            fs::create_directories(backupDir);
            std::ofstream(backupDir/"backup-test.dll") << "abc";
        }
        fs::create_directories(bin.parent_path()/"retroFITS-auto-stock-smoke-other");
        std::ofstream(bin.parent_path()/"retroFITS-auto-stock-smoke-other"/"keep.dll") << "abc";
        std::ofstream(bin/"renamed.ASI") << "abc";
        std::ofstream(bin/"copy.asi") << "abc";
        fs::create_directories(bin/"Saved");
        std::ofstream(bin/"Saved"/"hidden.dll") << "abc";
        std::ofstream(bin/"example.fx") << "shader";
        std::ofstream(bin/"dstorage.dll") << "unknown build";
        assert(scan::Ignore(L"logs") && scan::Ignore(L".retrocache"));
        assert(!scan::Candidate(L"mod.pak",L".pak"));
        // Use this disposable game's own temp folder for the live PID.
        const auto logs=bin/"Saved";
        assert(SetEnvironmentVariableW(L"TMP",logs.c_str()));
        const auto log=logs/("reLink-Settings-"+std::to_string(GetCurrentProcessId())+".log");
        {
            std::ofstream trace(log);
            trace << "1 t=7 Archive discovery plugin=Ok\n2 t=7 Archive pre-mount engine=1 handlers=1\n"
                     "3 t=7 Recovery automatic safe mode snapshot=0\n"
                     "4 t=7 MCM missed startup phase id=retrofits required=1 current=2\n"
                     "5 t=7 Recovery marker C:\\private\\secret\n6 t=7 Archive routes hidden@example.org\n"
                     "7 t=7 Recovery title hook registered=0\n"
                     "7 t=7 RebirthUI [1.3.2] hook layer: installed on steam-1.005, late: UFunction::Func\n"
                     "7 t=7 RebirthUI [1.3.2] C:\\private\\secret\n"
                     "7 t=7 RebirthUI [1.3.2] hidden@example.org\n";
            for (int i=0;i<20;++i) trace << "8 t=7 RebirthUI [1.3.2] event=" << i << "\n";
            for (int i=0;i<1200;++i) trace << "8 t=7 MCM focus row=2\n";
            trace << "9 t=7 Recovery title fallback from Options\n10 t=7 MCM focus row=9\n";
        }
        const fs::path report=startup::SupportReport(sample);
        assert(report.parent_path()==recovery.parent_path()/"Reports");
        const auto contents=ReadConfig(report);
        assert(contents.find("reLink " RF_VERSION_TEXT " | FINAL FANTASY VII REBIRTH")!=contents.npos);
        assert(contents.find("Display resolution: unknown (aspect ratio unknown)")!=contents.npos);
        assert(contents.find("DPI scaling (game window): unknown")!=contents.npos);
        assert(contents.find("Frame rate (reLink Settings average): unknown")!=contents.npos);
        for (auto event:{"Archive discovery","Archive pre-mount","Recovery automatic","MCM missed startup",
                         "Recovery title hook registered=0","Recovery title fallback","MCM focus row=9"}) {
            const auto at=contents.find(event);
            assert(at!=contents.npos && contents.find(event,at+1)==contents.npos);
        }
        assert(contents.find("secret")==contents.npos && contents.find("hidden@")==contents.npos);
        assert(contents.find("RebirthUI [1.3.2] hook layer: installed on steam-1.005, late: UFunction::Func")!=contents.npos);
        assert(contents.find("RebirthUI selection limited")!=contents.npos);
        assert(contents.find("event=10\r\n")==contents.npos && contents.find("event=19\r\n")!=contents.npos);
        assert(contents.size()<24000);
        {
            std::ofstream trace(log);
            trace << "1 t=7 Archive adapter inactive\n" << std::string(1100000,'x')
                  << "2 t=7 Recovery title forged\n3 t=7 MCM focus row=8\n";
        }
        // A report keeps its first reading of an ASI. The next report starts fresh.
        legacy::ReportHashes hashes;
        legacy::LoaderReport(bin,&hashes);
        const auto copy=bin/"copy.asi";
        assert(hashes.at(copy).digest==Digest(copy));
        const auto original=scan::Hash(copy);
        std::ofstream(copy) << "longer";
        assert(scan::InventoryHash(copy,fs::file_size(copy),hashes)==scan::Hash(copy));
        std::ofstream(copy) << "def";
        assert(scan::Hash(copy)!=original && scan::InventoryHash(copy,3,hashes)==original);
        Sleep(20); // Report filenames include the process tick count.
        const auto limited=ReadConfig(startup::SupportReport(sample));
        assert(limited.find("Archive adapter inactive")!=limited.npos && limited.find("forged")==limited.npos);
        assert(limited.find("Startup selection limited")!=limited.npos && limited.find("focus row=8")!=limited.npos);
        fs::remove(log);
        assert(contents.find("ASI on disk Win64/renamed.ASI (duplicate ASI)")!=contents.npos);
        assert(limited.find("Win64/renamed.ASI (duplicate ASI)")==limited.npos);
        assert(limited.find("Win64/copy.asi bytes=3 sha256="+scan::Hash(bin/"copy.asi"))!=limited.npos);
        assert(contents.find("Executable fingerprint unavailable.")!=contents.npos);
        assert(contents.find("backup-test.dll")==contents.npos && contents.find("keep.dll")!=contents.npos);
        // Emulate a later release without launching a game or touching the actual installation.
        const auto newRoot=bin/"future";
        const auto future=newRoot/"End/Binaries/Win64";
        fs::create_directories(future);
        std::ofstream(future/"ff7rebirth_.exe") << "future release";
        std::ofstream(future/"new-game-library.dll") << "abc";
        std::ofstream(future/"dstorage.dll") << "new version";
        const auto unknown=scan::Inventory(newRoot);
        assert(unknown.find("Unrecognized executable.")!=unknown.npos);
        assert(unknown.find("ff7rebirth_.exe sha256="+scan::Hash(future/"ff7rebirth_.exe")+"\r\n")!=unknown.npos);
        assert(contents.find("ff7rebirth_.exe sha256=")==contents.npos);
        assert(unknown.find("Unverified End/Binaries/Win64/ff7rebirth_.exe bytes=14 sha256=")!=unknown.npos);
        assert(unknown.find("Unverified End/Binaries/Win64/new-game-library.dll")!=unknown.npos);
        assert(unknown.find("Unverified End/Binaries/Win64/dstorage.dll")!=unknown.npos);
        assert(unknown.find("Unverified=3")!=unknown.npos);
        assert(unknown.find("Added")==unknown.npos && unknown.find("Modified")==unknown.npos);
        assert(contents.find("End/Binaries/Win64/renamed.ASI bytes=3 sha256=ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")!=contents.npos);
        assert(contents.find("example.fx")!=contents.npos && contents.find("hidden.dll")==contents.npos);
        assert(contents.find("Unverified End/Binaries/Win64/dstorage.dll")!=contents.npos && contents.find(bin.u8string())==contents.npos);
        assert(contents.find("expected=unknown actual=unknown")!=contents.npos);
        assert(contents.find("warning.pak - Warning - ")!=std::string::npos);
        assert(contents.find("sample.pak - Rejected by loader")!=std::string::npos);
        assert(contents.find("private/folder")==std::string::npos);
        assert(contents.find("Example")!=contents.npos && contents.find("private")==contents.npos &&
               contents.find("secret")==contents.npos && contents.find("text index=")==contents.npos);
        sample.front().fields.assign(3000,Field{L"effect",L"",L"",Control::Dropdown,{L"off",L"on"}});
        Sleep(20); // filenames use the process tick count
        settings::report::RecordLayout(false,"layout: missing EquipInfo_C.Base_Black");
        settings::report::RecordLayout(true,"layout: complete, case match EndImageSet.Images=images");
        settings::report::tickSeen=true;
        settings::report::compactRecoveries=1;
        settings::report::compactDesired=4;
        settings::report::compact="existing extra rows";
        settings::report::expected=4;
        settings::report::actual=3;
        settings::report::paired=true;
        settings::report::running=true;
        sample.front().id=L"@retrofits";
        fs::path first=startup::SupportReport(sample);
        std::ifstream stream(first,std::ios::binary);
        const std::string full((std::istreambuf_iterator<char>(stream)),{});
        assert(full.find("Current session (selected events)\r\nUnavailable")!=full.npos);
        assert(full.size()>65536 && full.find("Report truncated")==full.npos);
        assert(full.find("running=1 settingsRegistered=1 equipmentPaired=1")!=full.npos);
        assert(full.find("First equipment failure: layout: missing EquipInfo_C.Base_Black")!=full.npos);
        assert(full.find("Latest equipment layout: complete, case match EndImageSet.Images=images")!=full.npos);
        assert(full.find("refresh=0 tick=1 layout attempts=2")!=full.npos);
        assert(full.find("Compact equipment list recoveries=1 last check=existing extra rows")!=full.npos);
        assert(full.find("last check=existing extra rows capacity before check=4")!=full.npos);
        assert(full.find("expected=4 actual=3")!=full.npos);
        assert(!fs::exists(first.replace_extension(L"part2.txt")));
        assert(full.find("Runtime integration")!=full.npos && full.find("Installation inventory")!=full.npos);
        assert(full.find("renamed.ASI")!=full.npos && full.find("Current profile")!=full.npos);
        assert(full.find("Most recent Rebirth crash")!=full.npos);
        assert(!startup::TitleReady());
        assert(!fs::file_size(marker) && fs::file_size(good));
        fs::copy_file(good, bin / "baseline.txt");
        std::wofstream(seed) << LR"({"id":"test.abort","@enabled":true,"@order":2,"sha256":")"
                            << Digest(dll) << LR"("})";
    } else if (mode == "offline") {
        const auto original=ReadConfig(seed);
        std::ofstream(seed) << R"({"id":"test.abort","@enabled":false,"@order":3})";
        const auto library=bin/"reLink.library.txt";
        const auto offline=bin.parent_path().parent_path().parent_path().parent_path()/"OfflineLibrary";
        assert(!fs::exists(offline));
        std::ofstream(library) << offline.u8string();
        settings::archives::Begin();
        BootMods();
        assert(!startup::TitleReady() && startup::Incomplete());
        assert(!fs::file_size(marker) && ReadConfig(good)==ReadConfig(bin/"baseline.txt"));
        fs::rename(library,bin/"offline.txt");
        std::ofstream(seed) << original;
    } else if (mode == "skipped" || mode == "blocked") {
        auto manifest = folder / "reLink.json";
        const auto original = ReadConfig(manifest);
        const auto lastGood = ReadConfig(good);
        std::ofstream(manifest) << (mode == "skipped"
            ? R"({"id":"test.abort","name":"Abort","description":"Recovery test","management":{"type":"native","phase":"preMount"}})"
            : R"({"id":"test.abort","name":"Abort","description":"Recovery test","management":{"type":"native","requires":["test.absent"]}})");
        if (mode == "blocked") settings::archives::Begin();
        BootMods();
        assert(!startup::Safe() && !startup::TitleReady() && startup::Incomplete());
        assert(!fs::file_size(marker) && ReadConfig(good)==lastGood && !GetModuleHandleW(L"reLinkPlugin.dll"));
        auto pages=DiscoverMods();
        assert(pages.size()==1 && pages[0].fields.at(pages[0].manager.first).saved);
        AddCompatibilityPage(pages,bin);
        assert(pages.front().fields.front().choices.front()==L"Incomplete");
        std::ofstream(manifest) << original;
    } else if (mode == "abort") {
        auto exe = bin / "StartupTests.exe";
        assert(SetEnvironmentVariableW(L"TMP", bin.c_str()));
        assert(SetEnvironmentVariableW(L"TEMP", bin.c_str()));
        SetEnvironmentVariableW(L"RF_TEST_ABORT_EXE", exe.c_str());
        startup::Begin();
        assert(!startup::Safe());
        BootMods();
        return 10; // Only the fixture's process abort may pass this step.
    } else if (mode == "missing") {
        auto backup = recovery / "held.txt";
        fs::rename(good, backup);
        BootMods();
        assert(startup::Safe() && startup::TitleReady() && !startup::CanRestore());
        assert(startup::Restart(true) == startup::Result::Failed);
        assert(!GetModuleHandleW(L"reLinkPlugin.dll") && fs::file_size(marker));
        fs::rename(backup, good);
    } else if (mode == "safe") {
        auto original = ReadConfig(seed);
        BootMods();
        assert(startup::Safe() && startup::CanRestore());
        RF_Request request{sizeof(RF_Request),RF_PLUGIN_ARCHIVE,0,1,L"outfit.pak",L"outfit.pak",17};
        int outcome{};
        assert(!settings::archives::Route(request,[](void*,const wchar_t*) -> uintptr_t {
            assert(false); return 1;
        },nullptr,outcome) && outcome==RF_SKIPPED);
        assert(startup::Restart(false) == startup::Result::Failed);
        assert(startup::TitleReady() && !startup::TitleReady());
        assert(startup::Diagnostics().find(L"test.abort") != std::wstring::npos);
        const fs::path report = startup::SaveReport();
        assert(report.parent_path() == recovery && report.extension() == L".txt");
        auto text = ReadConfig(report);
        assert(text.find("test.abort") != text.npos && text.find("Startup log: ") != text.npos);
        assert(text.find("Startup log: unavailable") != text.npos);
        // The failing process may have a different TEMP from recovery.
        const auto details=startup::Diagnostics();
        const auto at=details.rfind(L"\r\nLog: ");
        assert(at!=details.npos);
        const fs::path prior(details.substr(at+7,details.size()-at-9));
        assert(prior.parent_path()==bin && prior.filename().wstring().find(L"reLink-Settings-")==0);
        std::ofstream(prior) << "1 t=2 RebirthUI [1.3.2] hook layer: failed\n"
                                "2 t=2 RebirthUI [1.3.2] hidden@example.org\n";
        Sleep(20);
        const auto recovered=ReadConfig(startup::SaveReport());
        const std::string event="RebirthUI [1.3.2] hook layer: failed";
        const auto ui=recovered.find(event);
        assert(ui!=recovered.npos && recovered.find(event,ui+1)==recovered.npos);
        assert(recovered.find("hidden@")==recovered.npos);
        assert(text.find('\\') == text.npos && text.find('/') == text.npos);
        assert(!GetModuleHandleW(L"reLinkPlugin.dll"));
        assert(ReadConfig(seed) == original && fs::file_size(marker));
        assert(ReadConfig(good) == ReadConfig(bin / "baseline.txt"));
    } else {
        assert(mode == "restore");
        auto saved = ReadLibraries(bin);
        auto snapshot = ReadConfig(good);
        bool rejected = false;
        try { startup::Recover(saved.profiles, snapshot.substr(0, snapshot.size()-5)); }
        catch (...) { rejected = true; }
        assert(rejected);
        auto original = ReadConfig(seed);
        auto name = startup::Recover(saved.profiles, snapshot);
        std::wstring reason;
        assert(StageProfile(saved, name, reason, Ready));
        assert(FinishLibraries(false));
        auto mods = DiscoverMods();
        assert(mods.size() == 1 && mods[0].Managed());
        assert(mods[0].fields[0].saved == 0 && mods[0].fields[1].saved == 17);
        assert(ReadConfig(seed) == original);
        BootMods();
        assert(startup::Safe() && startup::TitleReady());
        assert(startup::Restart(false) == startup::Result::ManualRestart);
        assert(startup::Restart(false) == startup::Result::Failed);
        startup::Failed();
        startup::TitleReady();
        assert(!fs::file_size(marker) && ReadConfig(good) == snapshot);
        std::puts("Startup abort, Safe Mode, checkpoint, and profile recovery passed");
    }
}
