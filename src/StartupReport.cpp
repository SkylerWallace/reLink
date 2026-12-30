#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include "Startup.h"
#include "GameWindow.h"
#include "ReportDisplay.h"
#include "DllVersion.h"
#include "ReportRuntime.h"
#include "ReportScan.h"
#include "LegacyDiscovery.h"
#include <atomic>
#pragma comment(lib, "ole32.lib")
#include <memory>
#include "ArchiveService.h"
#include "Management.h"
#include "Libraries.h"
#include <fstream>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <sstream>
#include <vector>

namespace settings::mcm::startup {
// Use repeated frames from the crashing thread only. The engine can emit
// an empty stack hash for an overflow. Never include raw frames in reports.
bool GraphicsLoop(const std::string& error, const std::string& xml) {
    if (error.find("EXCEPTION_STACK_OVERFLOW") == std::string::npos) return false;
    auto start = xml.find("<PCallStack>");
    if (start == xml.npos) return false;
    start += sizeof("<PCallStack>") - 1;
    const auto end = xml.find("</PCallStack>", start);
    if (end == xml.npos || end-start > 65536) return false;
    std::istringstream stack(xml.substr(start,end-start));
    std::string frames[2], line;
    unsigned count = 0;
    int last = -1;
    while (std::getline(stack,line)) {
        std::istringstream frame(line);
        std::string name, base, plus, offset;
        if (!(frame >> name >> base >> plus >> offset) || plus!="+" ||
            base.compare(0,2,"0x") || offset.find_first_not_of("0123456789abcdefABCDEF")!=offset.npos) {
            count=0;
            continue;
        }
        const int module = !_stricmp(name.c_str(),"dsound") ? 0 : !_stricmp(name.c_str(),"d3d12") ? 1 : -1;
        if (module < 0) { count=0; continue; }
        if (last==module || (count>=2 && frames[module]!=offset)) count=0;
        last=module;
        frames[module]=offset;
        if (++count>=16) return true;
    }
    return false;
}

namespace {
fs::path CrashFolder() {
    int count{};
    auto args = CommandLineToArgvW(GetCommandLineW(), &count);
    fs::path user;
    if (args) {
        for (int i = 1; i < count; ++i)
            if (!_wcsnicmp(args[i], L"-UserDir=", 9)) user = args[i] + 9;
        LocalFree(args);
    }
    if (user.empty()) {
        wchar_t documents[MAX_PATH]{};
        if (FAILED(SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, 0, documents))) return {};
        user = fs::path(documents) / L"My Games/FINAL FANTASY VII REBIRTH";
    }
    if (!user.is_absolute() || user.lexically_normal() != user) return {};
    return user / L"Saved/Crashes";
}

// Include only a matching game's error and stack fingerprint. Never copy
// its command line, machine identifiers, environment, or crash dump.
std::string CrashSummary(const std::string& pid, const fs::path& marker, std::string* latest=nullptr, bool* graphics=nullptr) {
    try {
        auto root = CrashFolder();
        if (root.empty() || (!latest && pid.empty())) return {};
        CheckDataPath(root, false);
        auto when=latest ? fs::file_time_type::clock::now()-std::chrono::hours(24*14) : fs::last_write_time(marker);
        std::string summary;
        for (const auto& folder : fs::directory_iterator(root)) {
            if (!folder.is_directory() || folder.path().filename().wstring().find(L"UE4CC-") != 0) continue;
            CheckDataPath(folder.path(), false);
            auto file = folder.path() / L"CrashContext.runtime-xml";
            if (GetFileAttributesW(file.c_str()) & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) continue;
            const auto stamp=fs::last_write_time(file);
            if (latest ? stamp<=when || stamp>fs::file_time_type::clock::now() :
                std::chrono::abs(stamp-when)>std::chrono::minutes(5)) continue;
            const auto xml = ReadConfig(file);
            auto field = [&](std::string tag) {
                const auto start = xml.find("<" + tag + ">");
                if (start == xml.npos) return std::string{};
                const auto value = start + tag.size() + 2;
                const auto end = xml.find("</" + tag + ">", value);
                if (end == xml.npos || end - value > 300) return std::string{};
                auto s = xml.substr(value, end - value);
                return s.find_first_of("<>/\\\r\n") == s.npos ? s : std::string{};
            };
            const auto process=field("ProcessId");
            if (field("ExecutableName")!="ff7rebirth_" || (!latest && process!=pid) ||
                process.empty() || process.size()>10 || process.find_first_not_of("0123456789")!=process.npos) continue;
            if (latest) {
                *latest=process;
                when=stamp;
            }
            const auto error = field("ErrorMessage"), hash = field("PCallStackHash");
            summary="Rebirth crash report matched\r\nError: " + (error.empty() ? "omitted" : error) +
                   "\r\nStack hash: " + (hash.empty() ? "unavailable" : hash) + "\r\n";
            const bool loop = GraphicsLoop(error,xml);
            if (graphics) *graphics = loop;
            if (loop) summary +=
                "Repeated DSOUND and D3D12 calls match a Shader Injector and D3D12 wrapper conflict.\r\n"
                "Update Shader Injector and check compatibility with your D3D12 wrapper before retrying.\r\n"
                "If it repeats, save ShaderInjector.log before the next launch.\r\n";
            if (!latest) return summary;
            const auto version=field("BuildVersion");
            summary+="Build: "+version+"\r\n";
        }
        if (latest && !latest->empty()) {
            std::error_code ec;
            const auto temp=fs::temp_directory_path(ec);
            const auto log=temp/("reLink-Settings-"+*latest+".log");
            if (ec || !fs::is_regular_file(log,ec)) latest->clear();
            else if (const auto stamp=fs::last_write_time(log,ec);
                     ec || std::chrono::abs(stamp-when)>std::chrono::minutes(5))
                latest->clear();
        }
        return summary;
    } catch (...) { if (latest) latest->clear(); } // A forced close or missing crash context is also recoverable.
    return {};
}

// Read a bounded tail as text. Never execute or shell-open a marker path.
std::wstring DiagnosticText(const std::wstring& details, std::string& pid, bool& hasLog, fs::path* logPath=nullptr) {
    try {
        auto pos = details.rfind(L"\r\nLog: ");
        if (pos == details.npos) return details;
        fs::path path(details.substr(pos + 7, details.size() - pos - 9));
        const auto name = path.filename().u8string();
        const std::string prefix = "reLink-Settings-";
        if (name.compare(0, prefix.size(), prefix) || name.size() <= prefix.size() + 4 ||
            name.find_first_not_of("0123456789", prefix.size()) != name.size() - 4 ||
            path.extension() != L".log" || !path.is_absolute() || path.lexically_normal() != path)
            return details;
        pid = name.substr(prefix.size(), name.size() - prefix.size() - 4);
        CheckDataPath(path.parent_path(), false);
        if (GetFileAttributesW(path.c_str()) & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))
            return details;
        std::ifstream stream(path, std::ios::binary | std::ios::ate);
        if (!stream) return details;
        hasLog = true;
        if (logPath) *logPath=path;
        const auto count = std::min<std::streamoff>(12000, stream.tellg());
        if (count <= 0) return details;
        std::string bytes(size_t(count), '\0');
        const bool partial = stream.tellg() > count;
        stream.seekg(-count, std::ios::end);
        if (!stream.read(bytes.data(), count)) return details;
        if (partial) {
            auto newline = bytes.find('\n');
            if (newline == bytes.npos) return details;
            bytes.erase(0, newline + 1);
        }
        std::wstring tail(bytes.size(), L'\0');
        tail.resize(MultiByteToWideChar(CP_ACP, 0, bytes.data(), int(bytes.size()), tail.data(), int(tail.size())));
        return details + L"\r\nLast log entries\r\n" + tail;
    } catch (...) { return details; }
}

}

bool PreviousGraphicsLoop() noexcept {
    if (!Safe()) return false;
    try {
        std::string pid;
        bool hasLog=false, loop=false;
        DiagnosticText(Diagnostics(),pid,hasLog);
        CrashSummary(pid,ProfileHome(GameBin())/"Recovery/startup.txt",nullptr,&loop);
        return loop;
    } catch (...) { return false; }
}

// Build one reviewable attachment. Never include raw XML, save data,
// user-entered text, DLLs, dumps, absolute paths, or arbitrary file contents.
namespace {
// A busy Options session can displace the entire boot sequence from the
// tail. Keep lifecycle events separate from per-file and per-row traffic.
void ReportEvents(std::ostream& out, const fs::path& path, bool uiOnly=false) {
    CheckDataPath(path.parent_path(),false);
    if (GetFileAttributesW(path.c_str()) & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) {
        out << "Unavailable\r\n";
        return;
    }
    std::ifstream file(path,std::ios::binary | std::ios::ate);
    const std::streamoff size=file.tellg();
    if (size<=0) { out << "Unavailable\r\n"; return; }
    constexpr std::streamoff limit=1024*1024;
    const auto recent=std::max<std::streamoff>(0,size-12000);
    std::ostringstream startup, tail;
    unsigned kept=0, plugins=0, uiCount=0;
    std::ostringstream uiStart;
    std::vector<std::string> uiTail;
    auto read=[&](std::streamoff begin,std::streamoff end) {
        // Read one preceding byte so a boundary never creates a partial event.
        const auto offset=begin ? begin-1 : 0;
        std::string bytes(size_t(end-offset),'\0');
        file.seekg(offset);
        if (!file.read(bytes.data(),end-offset)) return;
        size_t pos=0;
        while (pos<bytes.size()) {
            const auto next=bytes.find('\n',pos);
            if (next==bytes.npos) break;
            const auto at=pos;
            pos=next+1;
            if ((begin && !at) || next-at>561) continue;
            auto line=bytes.substr(at,next-at);
            if (!line.empty() && line.back()=='\r') line.pop_back();
            if (line.find_first_of("\\/<>@")!=line.npos ||
                std::any_of(line.begin(),line.end(),[](unsigned char c){return c<32 || c==127;})) continue;
            const auto tick=line.find_first_not_of("0123456789");
            if (!tick || tick==line.npos || line.compare(tick,3," t=")) continue;
            const auto space=line.find_first_not_of("0123456789",tick+3);
            if (space==line.npos || space==tick+3 || line[space]!=' ') continue;
            auto matches=[&](std::initializer_list<const char*> prefixes) {
                for (auto prefix:prefixes)
                    if (line.compare(space+1,strlen(prefix),prefix)==0) return true;
                return false;
            };
            if (matches({"RebirthUI ["})) {
                // Only allow the UI's punctuation. Keep the path and contact filters.
                auto colon=line.find(':');
                while (colon!=line.npos && (line.compare(colon,2,": ")==0 || line.compare(colon,2,"::")==0))
                    colon=line.find(':',colon+2);
                if (colon!=line.npos || line.size()>560 ||
                    std::any_of(line.begin(),line.end(),[](unsigned char c){return c>126;})) continue;
                if (++uiCount<=8) uiStart << line << "\r\n";
                else {
                    if (uiTail.size()==8) uiTail.erase(uiTail.begin());
                    uiTail.push_back(line);
                }
                continue;
            }
            if (uiOnly || line.size()>300 || line.find(':')!=line.npos) continue;
            const bool boot=matches({"Archive discovery ","Archive routes ","Archive adapter ",
                "Archive pre-mount ","Archive loader ","Archive phase callback ",
                "MCM missed startup phase ","MCM DLL load failed ","MCM startup ","MCM plugin id=","MCM plugin unavailable ",
                "MCM editor ","EndStartMenu ","Game restart parent=","Restart handoff failed.",
                "Recovery automatic ","Recovery marker ","Recovery checkpoint ","Recovery title ",
                "Recovery restart","Recovery tracking "});
            if (!boot && (offset+std::streamoff(at)<recent || !matches({"Archive ","Blueprint registered ",
                "Blueprint field ","Recovery ","MCM commit ","MCM save-error ","MCM focus ",
                "UI equipment ","MCM restart "}))) continue;
            if (matches({"MCM plugin id=","MCM plugin unavailable "}) && ++plugins>24) continue;
            if (boot && ++kept>64) continue;
            std::wstring wide(line.size(),L'\0');
            wide.resize(MultiByteToWideChar(CP_ACP,0,line.data(),int(line.size()),wide.data(),int(wide.size())));
            (boot ? startup : tail) << fs::path(wide).u8string() << "\r\n";
        }
    };
    if (recent<=limit) read(0,size);
    else { read(0,limit); read(recent,size); }
    if (!uiOnly) {
        out << "Startup and recovery\r\n" << startup.str();
        if (!kept) out << "No matching startup events\r\n";
        if (plugins>24 || kept>64 || recent>limit) out << "Startup selection limited\r\n";
    }
    if (uiCount) {
        out << "RebirthUI (embedded, selected events)\r\n" << uiStart.str();
        if (uiCount>16) out << "RebirthUI selection limited\r\n";
        for (const auto& line:uiTail) out << line << "\r\n";
    }
    if (!uiOnly) out << "Recent events\r\n" << tail.str();
}

struct Snapshot {
    fs::path file, root;
    std::string summary, profile;
};
// Sample the calling game's window before handing the report to the scanner.
// Do not fall back to the foreground window or primary monitor on ambiguity.
report::Display GameDisplay() {
    report::Display display;
    const auto window=GameWindow();
    if (!window) return display;
    display.dpi=GetDpiForWindow(window);
    RECT client{};
    if (!IsIconic(window) && GetClientRect(window,&client) && client.right>0 && client.bottom>0) {
        display.clientWidth=client.right;
        display.clientHeight=client.bottom;
    }
    MONITORINFOEXW monitor{};
    monitor.cbSize=sizeof monitor;
    DEVMODEW mode{};
    mode.dmSize=sizeof mode;
    const auto screen=MonitorFromWindow(window,MONITOR_DEFAULTTONULL);
    if (screen && GetMonitorInfoW(screen,&monitor) &&
        EnumDisplaySettingsW(monitor.szDevice,ENUM_CURRENT_SETTINGS,&mode)) {
        display.width=mode.dmPelsWidth;
        display.height=mode.dmPelsHeight;
    }
    return display;
}

Snapshot CaptureSupportReport(const Registry& mods,double fps) noexcept {
    try {
        auto folder=ProfileHome(GameBin())/L"Reports";
        CheckDataPath(folder,true);
        std::ostringstream out;
        out << "\xef\xbb\xbf" "reLink " RF_VERSION_TEXT " | FINAL FANTASY VII REBIRTH\r\n"
               "Review before sharing. Nothing is uploaded.\r\n"
               "Chapter and location: \r\nWhat happened: \r\nSteps to reproduce: \r\n"
               "Does this happen every time? \r\n\r\n";
        out << GameDisplay().Summary(fps);
        auto clean=[](const std::wstring& s) {
            if (s.size()>128 || s.find_first_of(L"/\\:\t\r\n")!=s.npos) return std::string("[omitted]");
            return fs::path(s).u8string();
        };
#ifdef RF_DLL_ONLY
        for (const auto* file:{L"ff7rebirth_.exe",L"D3DCompiler_43.dll"}) {
#else
        for (const auto* file:{L"ff7rebirth_.exe",L"D3DCompiler_43.dll",L"reLinkHost.exe"}) {
#endif
            const auto path=GameBin()/file;
            std::error_code ec;
            const auto size=fs::file_size(path,ec);
            if (!ec) out << clean(file) << " bytes=" << size << "\r\n";
        }
        out << "Safe Mode=" << Safe() << " incomplete startup=" << Incomplete() << "\r\n";
        const bool registered=std::any_of(mods.begin(),mods.end(),[](const Mod& m){return m.id==L"@retrofits";});
        const auto count=[](int n){return n<0 ? std::string("unknown") : std::to_string(n);};
        out << "\r\nRuntime integration\r\nretroFITS running=" << report::running
            << " settingsRegistered=" << registered << " equipmentPaired=" << report::paired
            << "\r\nRebirthUI=" << report::equipment << " localHooks=" << report::hooks
            << "\r\nEquipment categories expected=" << count(report::expected)
            << " actual=" << count(report::actual) << " (" << report::refresh << ")\r\n";
        out << "Equipment callbacks refresh=" << report::refreshSeen << " tick=" << report::tickSeen
            << " layout attempts=" << report::layoutAttempts << "\r\n";
        if (report::firstFailure[0]) out << "First equipment failure: " << report::firstFailure << "\r\n";
        if (report::lastLayout[0]) out << "Latest equipment " << report::lastLayout << "\r\n";
        out << "Compact equipment list recoveries=" << report::compactRecoveries
            << " last check=" << report::compact << "\r\n";
        out << archives::ArchiveSummary();
        const auto plan=Resolve(mods);
        std::ostringstream inventory;
        inventory << "\r\nCurrent profile (may differ from the crashed session)\r\n";
        auto order=GroupedOrder(mods,plan);
        for (size_t i=0;i<mods.size();++i) {
            const auto& m=mods[i];
            if (m.id==L"@compatibility") {
                out << "\r\nConflict Inspector (installed IoStore packages)\r\n";
                for (const auto& finding:m.findings) out << clean(finding) << "\r\n";
                if (m.isolationLock) out << "Isolation mode=" << (m.libraryPending ? "restart queued" : "active") << "\r\n";
                continue;
            }
            if (m.framework) continue;
            inventory << clean(m.DisplayName()) << " " << clean(m.version) << " [" << clean(m.id) << "]";
            if (m.Managed()) {
                const auto& flag=m.fields.at(m.manager.first);
                inventory << " enabled=" << flag.saved << " active=" << flag.active << " blocked=" << flag.blocked;
                auto it=std::find(order.begin(),order.end(),i);
                if (it!=order.end()) inventory << " order=" << 1+(it-order.begin());
                if (m.isolated) inventory << " temporarilyPaused=1";
                if (m.FailedStartup()) inventory << " startupFailed=1 " << clean(m.manager.startupIssue);
                if (!plan.errors[i].empty()) inventory << " " << clean(plan.errors[i]);
            }
            inventory << "\r\n";
            for (const auto& f:m.fields) {
                if (m.readOnly || f.action || f.id.empty() || f.command!=Command::None ||
                    f.presentation==Presentation::Text || f.presentation==Presentation::Search) continue;
                inventory << "  " << clean(f.id) << " index=" << f.saved << " active=" << f.active << "\r\n";
            }
        }
        out << "\r\nMost recent Rebirth crash within 14 days (may be unrelated)\r\n";
        std::string crashed;
        auto crash=CrashSummary("",{},&crashed);
        out << (crash.empty() ? "No matching crash record found.\r\n" : crash);
        auto trace=[&](const std::string& pid, const char* label) {
            wchar_t temp[MAX_PATH]{};
            auto length=GetTempPathW(MAX_PATH,temp);
            if (!length || length>=MAX_PATH || pid.empty()) return;
            const auto path=fs::path(temp)/("reLink-Settings-"+pid+".log");
            out << "\r\n" << label << " (selected events)\r\n";
            try { ReportEvents(out,path); }
            catch (...) { out << "Unavailable\r\n"; }
        };
        trace(crashed,"Crash session");
        trace(std::to_string(GetCurrentProcessId()),"Current session");
        auto file=folder/(L"reLink-report-"+std::to_wstring(GetCurrentProcessId())+L"-"+
                          std::to_wstring(GetTickCount64())+L".txt");
        return {file,GameBin().parent_path().parent_path().parent_path(),out.str(),inventory.str()};
    } catch (...) { return {}; }
}

std::wstring Finish(const Snapshot& data) noexcept {
    if (data.file.empty()) return {};
    try {
        if (fs::exists(data.file)) return {};
        std::string bytes=data.summary;
        legacy::ReportHashes hashes;
        bytes+=legacy::LoaderReport(data.root/"End/Binaries/Win64",&hashes);
        try { bytes+=scan::Inventory(data.root,hashes); }
        catch (...) { bytes+="\r\nInstallation scan unavailable\r\n"; }
        bytes+=data.profile;
        if (WriteFullReport(data.file,bytes)) return data.file.wstring();
    } catch (...) {}
    return {};
}

std::atomic<bool> scanning{};
void CALLBACK Generate(PTP_CALLBACK_INSTANCE callback,void* context) noexcept {
    std::unique_ptr<Snapshot> data(static_cast<Snapshot*>(context));
    const auto path=Finish(*data);
    if (!path.empty()) {
        SHELLEXECUTEINFOW open{sizeof(open)};
        open.fMask=SEE_MASK_FLAG_NO_UI|SEE_MASK_NOASYNC;
        open.lpVerb=L"open";
        open.lpFile=path.c_str();
        open.nShow=SW_SHOWNORMAL;
        const auto com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
        ShellExecuteExW(&open);
        if (SUCCEEDED(com)) CoUninitialize();
    }
    scanning=false;
    (void)callback;
}
}

std::wstring SupportReport(const Registry& mods) noexcept {
    return Finish(CaptureSupportReport(mods,0));
}

bool OpenSupportReport(const Registry& mods,double fps) noexcept {
    if (scanning.exchange(true)) return false;
    // reLink stays loaded for the game lifetime. Only immutable values leave the game thread.
    auto data=new(std::nothrow) Snapshot(CaptureSupportReport(mods,fps));
    if (data && !data->file.empty() && TrySubmitThreadpoolCallback(Generate,data,nullptr)) return true;
    delete data;
    scanning=false;
    return false;
}

std::wstring SaveReport() noexcept {
    try {
        if (!Safe()) return {};
        const auto folder = ProfileHome(GameBin()) / L"Recovery";
        CheckDataPath(folder, true);
        std::string pid;
        bool hasLog = false;
        fs::path logPath;
        const auto details = DiagnosticText(Diagnostics(), pid, hasLog, &logPath);
        const auto crash = CrashSummary(pid, folder / L"startup.txt");
        std::string report = "\xef\xbb\xbf" "reLink startup report - FINAL FANTASY VII REBIRTH\r\n"
            "Review before sharing. This report may contain mod names and messages.\r\n"
            "Startup was interrupted before the title menu was ready.\r\n"
            "The last recorded step may be unrelated to the failure.\r\n\r\n";
        report += crash.empty() ? "No matching Rebirth crash report found.\r\n" : crash;
        if (hasLog) report += "Startup log: reLink-Settings-" + pid + ".log\r\n";
        else report += "Startup log: unavailable\r\n";
        if (hasLog) {
            try {
                std::ostringstream events;
                ReportEvents(events,logPath,true);
                report += events.str();
            } catch (...) {}
        }
        report += CanRestore() ? "Checkpoint available\r\n\r\n" : "No checkpoint\r\n\r\n";
        std::wistringstream lines(details);
        std::wstring line;
        while (std::getline(lines, line)) {
            if (!line.empty() && line.back() == L'\r') line.pop_back();
            if (line.rfind(L"Log: ", 0) == 0 || line.find(L" RebirthUI [")!=line.npos) continue;
            if (line.find_first_of(L"/\\") != line.npos) line = L"[path omitted]";
            report += fs::path(line).u8string() + "\r\n";
        }
        const auto file = folder / (L"Startup-" + std::to_wstring(GetCurrentProcessId()) +
                                    L"-" + std::to_wstring(GetTickCount64()) + L".txt");
        if (!fs::exists(file) && WriteConfig(file, report)) return file.wstring();
    } catch (...) {}
    return {};
}
}
