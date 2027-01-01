#define WIN32_LEAN_AND_MEAN
#include "Names.h"
#include <windows.h>
#include <bcrypt.h>
#include "Management.h"
#include "LegacyDiscovery.h"
#include "StandaloneDll.h"
#include "ReportRuntime.h"
#include "RegisteredPages.h"
#include "../sdk/DualMode.h"
#include "AutoArchives.h"
#include "Blueprints.h"
#include "PluginContext.h"
#include "BlueprintConfig.h"
#include "ArchiveService.h"
#include "Settings.h"
#include "Libraries.h"
#include "Startup.h"
#ifdef RF_DLL_ONLY
#include "CompilerChain.h"
#include "ShaderCompatibility.h"
#endif
#include "../sdk/reLink.h"
#include <fstream>
#include <map>
#include <algorithm>
#pragma comment(lib, "bcrypt.lib")

namespace settings::mcm {
std::wstring Digest(const fs::path& file, std::vector<unsigned char>* copy) {
    auto flags = GetFileAttributesW(file.c_str());
    if (flags & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) return {};
    std::ifstream input(file, std::ios::binary);
    if (!input) return {};
    struct Hash {
        BCRYPT_HASH_HANDLE h{};
        ~Hash() { if (h) BCryptDestroyHash(h); }
    } hash;
    if (BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE, &hash.h, nullptr, 0, nullptr, 0, 0)) return {};
    unsigned char bytes[32768];
    size_t offset{};
    while (input.read(reinterpret_cast<char*>(bytes), sizeof bytes) || input.gcount()) {
        if (BCryptHashData(hash.h, bytes, ULONG(input.gcount()), 0)) return {};
        if (copy) {
            const auto n = size_t(input.gcount());
            if (n > copy->size() - offset) return {};
            memcpy(copy->data() + offset, bytes, n);
            offset += n;
        }
    }
    if (copy && offset != copy->size()) return {};
    if (!input.eof() || input.bad() || BCryptFinishHash(hash.h, bytes, 32, 0)) return {};
    std::wstring result;
    for (int i = 0; i < 32; ++i) {
        constexpr auto hex = L"0123456789abcdef";
        result += hex[bytes[i] >> 4];
        result += hex[bytes[i] & 15];
    }
    return result;
}

fs::path NativeBinary(const Mod& mod) {
    if (!mod.manager.loadBinary.empty()) return fs::path(mod.folder) / mod.manager.loadBinary;
    if (!mod.manager.dualBinary.empty()) return fs::path(mod.folder) / mod.manager.dualBinary;
    if (!mod.manager.adapterFile.empty()) return fs::path(mod.folder) / mod.manager.adapterFile;
    const fs::path folder(mod.folder);
    if (mod.manager.initializeAsi) return folder / L"plugin.asi";
    return names::Prefer(folder / L"reLinkPlugin.dll",folder / names::oldPlugin);
}

namespace {
struct Plugin {
    HMODULE module{};
    int (*start)(const RF_API*){};
    void (*stop)(){};
    RF_PreMountFn preMount{};
    bool running{};
    std::wstring digest;
    fs::path binary;
};

std::map<std::wstring, Plugin>& Plugins() {
    static std::map<std::wstring, Plugin> plugins;
    return plugins;
}

// Only the synchronous pre-mount call can register after initial discovery.
thread_local const wchar_t* startingDual{};
int RegisterDualPage(const RF_SettingsPage* page) {
    if (!startingDual || !page || !pages::Descriptor(page) || !pages::Identifier(page->id) ||
        _wcsicmp(page->id,startingDual)) return 0;
    return pages::Register(page,true);
}

bool StartDual(const Mod& mod, HMODULE dll, std::wstring* issue) {
    const bool attach=mod.manager.standalone;
    auto start=reinterpret_cast<RF_StartDualFn>(GetProcAddress(dll,attach ? "RF_Attach" : "RF_StartDual"));
    HMODULE owner{};
    if (attach && (!start || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(start),&owner) || owner!=dll))
        return false;
    HMODULE self{};
    if (!start && issue) *issue=L"Inactive. Missing RF_StartDual export. Check the mod version";
    if (!start || startingDual || mod.manager.phase!=RF_PRE_MOUNT || mod.manager.hot ||
        !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&RegisterDualPage),&self) || self==dll) return false;
    const RF_DualHost host{sizeof(RF_DualHost),RF_DUAL_V1,self,attach ? nullptr : RF_GetArchives(RF_ARCHIVES_V1),RegisterDualPage};
    const auto handlers=archives::Count();
    const auto registered=pages::used;
    const auto devices=pages::devices;
    startingDual=mod.id.c_str();
    bool ok{};
    try { ok=start(&host)==1; } catch (...) {}
    startingDual=nullptr;
    if (attach && pages::used!=registered+1) ok=false;
    if (!ok) {
        pages::devices=devices;
        archives::Rollback(handlers);
        while (pages::used>registered) pages::providers[--pages::used]=nullptr;
        DropBlueprintConfigs(dll);
    }
    return ok;
}

// Never load an executable-side proxy. Retain a module reference for the
// lifetime of the registered callbacks, just as for a managed startup DLL.
bool AttachStandalone(const Mod& mod) {
    const auto nested=NativeBinary(mod);
    if (GetFileAttributesW(nested.c_str())!=INVALID_FILE_ATTRIBUTES || GetLastError()!=ERROR_FILE_NOT_FOUND)
        return false;
    auto path=GameBin()/mod.manager.dualBinary;
    path.make_preferred();
    const fs::path disabled=path.wstring()+L".disabled";
    if (GetFileAttributesW(disabled.c_str())!=INVALID_FILE_ATTRIBUTES || GetLastError()!=ERROR_FILE_NOT_FOUND)
        return false;
    const auto lock=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                                FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if (lock==INVALID_HANDLE_VALUE) return false;
    struct Close { HANDLE h; ~Close() { CloseHandle(h); } } guard{lock};
    HMODULE module{};
    if (Digest(path)!=mod.manager.standaloneSha256 || !GetModuleHandleExW(0,path.c_str(),&module)) return false;
    wchar_t loaded[1024]{};
    const auto n=GetModuleFileNameW(module,loaded,1024);
    if (n && n<1024 && !_wcsicmp(loaded,path.c_str()) && StartDual(mod,module,nullptr)) return true;
    FreeLibrary(module);
    return false;
}

std::wstring LoadFailure(DWORD code) {
    const wchar_t* reason=L"Could not load the DLL. Check the mod requirements";
    switch (code) {
    case ERROR_MOD_NOT_FOUND: reason=L"Module or dependency missing. Check required files"; break;
    case ERROR_BAD_EXE_FORMAT: reason=L"Invalid binary format. Check for a damaged file or a non-x64 build"; break;
    case ERROR_PROC_NOT_FOUND: reason=L"Required procedure missing. Check dependency versions"; break;
    case ERROR_DLL_INIT_FAILED: reason=L"DLL initialization failed. Check the mod log"; break;
    case ERROR_ACCESS_DENIED: reason=L"Access denied. Check file permissions"; break;
    case ERROR_SXS_CANT_GEN_ACTCTX: reason=L"Side-by-side configuration error. Check runtime requirements"; break;
    }
    return L"Inactive. " + std::wstring(reason) + L" (Windows " + std::to_wstring(code) + L")";
}

// Only compare against external locations. Independent managed clients may
// legitimately have identical names or bytes. Rule-based adapters already
// repeat their external check in SaveManagement immediately before loading.
std::map<size_t,std::wstring> AsiConflicts(const Registry& mods,const Plan& plan) {
    std::vector<legacy::AsiClient> clients;
    std::vector<size_t> indices;
    for (auto i:plan.order) {
        const auto& m=mods[i];
        if (!m.manager.initializeAsi || !m.manager.adapterFile.empty() ||
            !m.fields[m.manager.first].saved) continue;
        std::error_code ec;
        const auto size=fs::file_size(NativeBinary(m),ec);
        if (ec) continue; // Switch reports missing or changed files.
        clients.push_back({size,m.manager.digest});
        indices.push_back(i);
    }
    std::map<size_t,std::wstring> issues;
    if (!clients.empty()) legacy::CheckExternalAsis(GameBin(),clients);
    for (size_t n=0;n<clients.size();++n) {
        if (clients[n].duplicate)
            issues[indices[n]]=L"Inactive. Identical external ASI found. Keep one copy and restart";
        else if (clients[n].uncertain)
            issues[indices[n]]=L"Inactive. Could not verify external ASI ownership. Check scan limits and file access";
    }
    return issues;
}

// Game-thread only. Keep modules resident even after RF_Stop. No library
// discovery by filename outside the explicitly enabled package.
bool Switch(const Mod& mod, bool enable, std::wstring* issue = nullptr) {
    if (mod.manager.type==Package::Blueprint) return enable && StartBlueprint(mod);
    auto& p = Plugins()[mod.id];
    if (enable == p.running) return true;
    try {
        if (enable) {
            auto dll = NativeBinary(mod);
            dll.make_preferred();
            // Keep the file stable between the final identity check and load.
            // A live toggle has already validated the previous state in Reconcile.
            struct ReadLock {
                HANDLE handle{INVALID_HANDLE_VALUE};
                ~ReadLock() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }
            } lock;
            const bool dual=!mod.manager.dualBinary.empty();
            const bool loadOnly = !mod.manager.loadBinary.empty();
            if (loadOnly && (mod.manager.hot || mod.manager.phase != RF_PRE_MOUNT || dual ||
                             mod.manager.initializeAsi || !mod.manager.adapterFile.empty())) return false;
            if (loadOnly || dual || (mod.manager.automaticStartup && !p.module)) {
                if (!dll.is_absolute() || p.module) return false;
                lock.handle=CreateFileW(dll.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                                        FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
                if (lock.handle==INVALID_HANDLE_VALUE ||
                    (!mod.manager.hot && !SaveManagement(mod,mod,true))) return false;
            }
            if (!mod.manager.adapterFile.empty()) {
                if (mod.manager.digest != mod.manager.adapterHash || !mod.manager.initializeAsi ||
                    mod.manager.hot || mod.manager.phase != RF_GAME_READY || p.module)
                    return false;
                lock.handle = CreateFileW(dll.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,
                    OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
                if (lock.handle == INVALID_HANDLE_VALUE || !ValidateStartupAdapter(mod)) return false;
            }
            if (mod.manager.digest.empty() || Digest(dll) != mod.manager.digest ||
                (!mod.manager.standaloneSha256.empty() && mod.manager.digest!=mod.manager.standaloneSha256)) {
                if (issue) *issue = L"Inactive. DLL missing or changed. Verify the installed mod before enabling it again";
                return false;
            }
            if (!p.module) {
                // Check the full path. Two packages can legitimately use the same DLL name.
                // Only our own cached module may be reused after a live stop.
                if (!dll.is_absolute()) return false;
                if (GetModuleHandleW(dll.c_str())) {
                    if (issue) *issue = L"DLL already loaded outside this entry. Use one loader and disable the duplicate";
                    Trace("MCM skipped already loaded module id=%ls", mod.id.c_str());
                    return false;
                }
                // An executable-side proxy can start independently, even after this phase.
                if (loadOnly || !mod.manager.standaloneSha256.empty()) {
                    const auto sibling = GameBin() / dll.filename();
                    const bool conflict = loadOnly ?
                        (GetModuleHandleW(sibling.c_str()) || GetFileAttributesW(sibling.c_str()) != INVALID_FILE_ATTRIBUTES ||
                         GetLastError() != ERROR_FILE_NOT_FOUND) :
                        StandaloneConflict(sibling,dll,mod.manager.standaloneSha256);
                    if (conflict) {
                        if (issue) *issue = L"Check for a standalone copy of " + dll.filename().wstring() +
                                            L" beside the game. Keep only one installation and restart";
                        Trace("MCM skipped possible standalone DLL conflict id=%ls", mod.id.c_str());
                        return false;
                    }
                }
                p.module = LoadLibraryExW(dll.c_str(), nullptr,
                    LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
                if (!p.module) {
                    const DWORD code=GetLastError();
                    if (issue) *issue=LoadFailure(code);
                    Trace("MCM DLL load failed id=%ls phase=%u error=%lu",mod.id.c_str(),mod.manager.phase,code);
                    return false;
                }
                if (GetModuleHandleW(dll.c_str()) != p.module)
                    return false;
                p.digest = mod.manager.digest;
                p.binary = dll;
                if (!loadOnly) {
                    p.start = reinterpret_cast<decltype(p.start)>(GetProcAddress(p.module, "RF_Start"));
                    p.preMount = reinterpret_cast<RF_PreMountFn>(GetProcAddress(p.module, "RF_PreMount"));
                    p.stop = reinterpret_cast<decltype(p.stop)>(GetProcAddress(p.module, "RF_Stop"));
                }
            }
            if (p.binary != dll || p.digest != mod.manager.digest) return false;
            if (loadOnly) {
                // Windows has called DllMain. The DLL owns any asynchronous initialization.
                Trace("MCM loadLibrary loaded id=%ls file=%ls", mod.id.c_str(), mod.manager.loadBinary.c_str());
            } else if (dual) {
                if (!StartDual(mod,p.module,issue)) {
                    if (issue && issue->empty()) *issue=L"Inactive. RF_StartDual failed. Check the mod and framework versions";
                    return false;
                }
            } else if (mod.manager.initializeAsi) {
                // Explicit startup-only ABI. Do not guess at UE4SS, proxy, or
                // DllMain-only entry points. The module remains resident.
                auto init = reinterpret_cast<void(*)()>(GetProcAddress(p.module, "InitializeASI"));
                if (!init && issue) *issue=L"Inactive. Missing InitializeASI export. Check the ASI adapter";
                if (!init || mod.manager.hot || mod.manager.phase != RF_GAME_READY) return false;
                init();
            } else if (mod.manager.phase == RF_PRE_MOUNT) {
                const auto mark = archives::Count();
                bool ok{};
                try { ok = p.preMount && p.preMount(RF_GetArchives(RF_ARCHIVES_V1)) == 1; }
                catch (...) { ok = false; }
                if (!ok) {
                    if (issue) *issue=p.preMount ? L"Inactive. RF_PreMount failed. Check the mod log" :
                        L"Inactive. Missing RF_PreMount export. Check the mod version";
                    archives::Rollback(mark);
                    DropBlueprintConfigs(p.module);
                    return false;
                }
            } else {
                PluginContext context(mod);
                if (!p.start || !p.stop || p.start(RF_GetAPI(RF_V1)) != 1) {
                    if (issue) *issue=!p.start ? L"Inactive. Missing RF_Start export" :
                        !p.stop ? L"Inactive. Missing RF_Stop export" : L"Inactive. RF_Start failed. Check the mod log";
                    DropStartupListeners(mod.id);
                    DropBlueprintConfigs(p.module);
                    return false;
                }
                context.Commit();
            }
        } else {
            if (!p.stop || mod.manager.initializeAsi) return false;
            p.stop();
            DropStartupListeners(mod.id);
            DropBlueprintConfigs(p.module);
            if (removeActions) removeActions(mod.id);
        }
        p.running = enable;
        if (mod.id == L"retrofits") report::running = enable;
        Trace("MCM plugin id=%ls running=%d", mod.id.c_str(), enable);
        return true;
    } catch (...) {
        DropStartupListeners(mod.id);
        if (p.module) DropBlueprintConfigs(p.module);
        if (removeActions) removeActions(mod.id);
        return false;
    }
}

Plan Effective(Registry current) {
    for (auto& m : current) if (m.Managed())
        for (auto& f : m.fields) if (f.command != Command::None) f.saved = f.active;
    return Resolve(current);
}
}

bool NeedsStartup(const Mod& mod) {
    if (!mod.manager.hot) return true;
    const auto it = Plugins().find(mod.id);
    if (it == Plugins().end() || !it->second.module) return false;
    return it->second.binary != NativeBinary(mod) ||
           (!mod.manager.digest.empty() && it->second.digest != mod.manager.digest);
}

namespace {
const Mod* SamePackage(const Registry& mods, const Mod& mod) {
    for (const auto& m : mods)
        if (m.id == mod.id && m.folder == mod.folder && m.manager.type == mod.manager.type &&
            m.manager.automaticStartup == mod.manager.automaticStartup &&
            m.manager.dualBinary == mod.manager.dualBinary && m.manager.loadBinary == mod.manager.loadBinary &&
            m.manager.adapterFile == mod.manager.adapterFile && m.manager.adapterHash == mod.manager.adapterHash) return &m;
    return nullptr;
}
}

// Keep an active startup-only module and its prerequisites available
// until exit. Never switch the binary behind an already running ID.
bool CanRemoveLive(const Registry& current, const Registry& next) {
    for (const auto& mod : current) {
        if (!mod.Managed() || !mod.fields[mod.manager.first].active || SamePackage(next, mod)) continue;
        if (mod.manager.type == Package::Archive || NeedsStartup(mod)) return false;
        for (const auto& other : next) if (other.id == mod.id) return false;
        // A pending disable may already have removed the dependent from
        // the saved plan, while its startup-only code is still running.
        for (const auto& client : current) {
            if (!client.Managed() || !client.fields[client.manager.first].active ||
                !SamePackage(next, client)) continue;
            const auto& ids = client.manager.requiresIds;
            if (std::find(ids.begin(), ids.end(), mod.id) != ids.end()) return false;
        }
    }
    return true;
}

bool SwitchLive(Registry& current, Registry next, const std::function<bool()>& commit, std::wstring& error) {
    Registry previous;
    for (const auto& m : current) if (!m.framework) previous.push_back(m);
    const auto oldPlan = Effective(previous);
    const auto newPlan = Resolve(next);
    std::vector<size_t> started, stopped;
    started.reserve(next.size());
    stopped.reserve(previous.size());
    // Explicitly mark newly seen native plugins inactive. A persisted
    // preference is not evidence that this process has called RF_Start.
    for (auto& mod : next) if (mod.manager.type == Package::Native) {
        auto* old = SamePackage(previous, mod);
        auto& enabled = mod.fields[mod.manager.first];
        enabled.active = old ? old->fields[old->manager.first].active : 0;
        if (NeedsStartup(mod)) enabled.apply = Apply::Restart;
    }
    auto rollback = [&] {
        for (auto it = started.rbegin(); it != started.rend(); ++it)
            if (!Switch(next[*it], false)) Trace("MCM plugin rollback stop failed");
        SyncRuntime(previous);
        for (auto it = stopped.rbegin(); it != stopped.rend(); ++it)
            if (!Switch(previous[*it], true)) Trace("MCM plugin rollback start failed");
        return false;
    };
    try {
        for (auto i = oldPlan.order.rbegin(); i != oldPlan.order.rend(); ++i) {
            auto& m = previous[*i];
            if (m.manager.type != Package::Native || SamePackage(next, m)) continue;
            if (!Switch(m, false)) {
                error = L"Cannot stop " + m.name;
                return rollback();
            }
            stopped.push_back(*i);
        }
        // Publish the candidate settings before RF_Start can read them.
        SyncRuntime(next);
        for (auto i : newPlan.order) {
            auto& m = next[i];
            if (m.manager.type != Package::Native || SamePackage(previous, m)) continue;
            if (m.manager.hot && (m.manager.digest.empty() || Digest(NativeBinary(m)) != m.manager.digest)) {
                error = L"Unverified plugin: " + m.name;
                return rollback();
            }
            if (NeedsStartup(m)) continue;
            auto& enabled = m.fields[m.manager.first];
            enabled.active = 1;
            if (!Effective(next).errors[i].empty()) {
                enabled.active = 0;
                enabled.apply = Apply::Restart;
                CacheManagement(m);
                continue;
            }
            if (!SaveManagement(m, m, true) || !Switch(m, true)) {
                error = L"Cannot activate " + m.name + L". Check the DLL";
                return rollback();
            }
            started.push_back(i);
            CacheManagement(m);
        }
        Describe(next);
        if (!commit()) {
            error = L"Cannot save directories";
            return rollback();
        }
        current = std::move(next);
        Trace("MCM live registry count=%zu started=%zu stopped=%zu", current.size(), started.size(), stopped.size());
        return true;
    } catch (...) {
        error = L"Cannot apply directory changes";
        return rollback();
    }
}

namespace {
std::map<std::wstring, std::wstring> deployedNames;
void IndexName(const Mod& mod) {
    if (mod.manager.type != Package::Archive || !mod.fields[mod.manager.first].active) return;
    if (mod.manager.automatic.Present()) {
        if (!mod.manager.automatic.loose)
            deployedNames[mod.id] = fs::path(mod.manager.automatic.pak).filename().wstring();
        return;
    }
    auto root = fs::path(mod.folder) / L"Packages";
    if (mod.fields.back().command == Command::Variant)
        root /= mod.fields.back().choices.at(mod.fields.back().active);
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(root, ec))
        if (!_wcsicmp(entry.path().extension().c_str(), L".pak"))
            deployedNames[mod.id] = entry.path().filename().wstring();
    auto patches = fs::path(mod.folder) / L"Patches";
    if (GetFileAttributesW(patches.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) return;
    for (const auto& rule : mod.manager.patches) {
        const auto folder = patches / rule.folder;
        if (GetFileAttributesW(folder.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) continue;
        for (const auto& entry : fs::directory_iterator(folder, ec))
            if (!_wcsicmp(entry.path().extension().c_str(), L".pak"))
                deployedNames[L"patch." + rule.id] = entry.path().filename().wstring();
    }
}
}
std::wstring OriginalArchiveName(const std::wstring& name) {
    // Only used as a display hint. Load the actual deployed bytes, never
    // the newer source tree when a variant or update is still pending.
    if (name.compare(0, 3, L"rf_") || name.size() <= 15 ||
        name[8] != L'_' || name.compare(name.size()-6, 6, L"_P.pak")) return name;
    auto it = deployedNames.find(name.substr(9, name.size()-15));
    return it == deployedNames.end() ? name : it->second;
}

namespace {
Registry& StartupMods() {
    static Registry mods;
    return mods;
}
}

void MountStartupArchives(const MountSource& mount) noexcept {
    if (startup::Safe()) return;
    try {
        auto& mods = StartupMods();
        MountInstalledArchives(mods, mount);
    } catch (const wchar_t* reason) {
        startup::Failed();
        archives::RecordBlock(L"Managed archives", reason);
        Trace("Installed archive startup blocked: %ls", reason);
    } catch (...) {
        startup::Failed();
        Trace("Installed archive startup failed");
    }
}

#ifdef RF_DLL_ONLY
// Offer pre-mount preparation independently of graphics mods. The host still approves each pack.
static bool useParallelOutfitCache{};
extern "C" __declspec(dllexport) int RF_UseParallelOutfitCache() noexcept {
    return useParallelOutfitCache;
}
#endif

void StartPhase(uint32_t phase) noexcept {
    if (phase == RF_RUNTIME) return;
    auto& mods = StartupMods();
    static bool ready{};
    try {
        if (!ready) {
            startup::Begin();
#ifdef RF_DLL_ONLY
            if (phase == RF_PRE_MOUNT) {
                useParallelOutfitCache = !startup::Safe();
                if (shader_compatibility::Installed(GameBin()))
                    Trace("Compatibility warning: %ls", shader_compatibility::advice);
                compiler::Start(startup::Safe());
            }
#endif
            // A restore still needs the verified loose inventory for profile validation.
            if (phase == RF_PRE_MOUNT) BeginLooseDiscovery();
            if (startup::Safe()) return;
#ifdef RF_DLL_ONLY
            // Only switch once, outside DllMain, before resolving startup clients.
            // Retain the old selection and checkpoint if validation fails.
            if (ReadLibraries(GameBin()).Pending() && !FinishLibraries(false)) {
                startup::Failed();
                Trace("Pending library or profile switch rejected");
            }
#endif
            mods = DiscoverStartupMods();
            for (auto& mod : mods) if (mod.manager.standalone) {
                const bool attached=mod.manager.attached=AttachStandalone(mod);
                Trace("MCM standalone settings id=%ls attached=%d",mod.id.c_str(),int(attached));
            }
            const auto& discovery = CurrentDiscovery();
            if (discovery.failed || !discovery.skipped.empty() || !discovery.duplicates.empty())
                startup::Failed();
            if (phase == RF_PRE_MOUNT) FreezeArchiveChoices(mods);
            for (const auto& mod : mods) {
                try { IndexName(mod); } catch (...) { Trace("Archive name unavailable"); }
            }
            for (auto& mod : mods) if (mod.manager.StartupPlugin()) {
                auto& enabled = mod.fields[mod.manager.first];
                enabled.active = 0;
                // Advance can start discovery after the game's first mount.
                // A missed phase cannot be replayed safely from Options.
                if (enabled.saved && mod.manager.phase < phase) {
                    mod.manager.startupIssue =
                        L"Inactive. Missed the pre-mount phase. Check the archive loader and other startup mods.";
                    startup::Failed();
                    Trace("MCM missed startup phase id=%ls required=%u current=%u", mod.id.c_str(), mod.manager.phase, phase);
                }
                CacheManagement(mod);
            }
            ready = true;
        }
#ifndef RF_DLL_ONLY
        if (phase == RF_GAME_READY && ReadLibraries(GameBin()).Pending() && !ScheduleLibraries())
            Trace("MCM library switch needs reLinkHost.exe");
#endif
        const auto plan = Resolve(mods);
        std::map<size_t,std::wstring> conflicts;
        if (phase == RF_GAME_READY) {
            Trace("MCM startup planned=%zu", plan.order.size());
            conflicts=AsiConflicts(mods,plan);
        }
        for (auto i : plan.order) {
            auto& m = mods[i];
            if (!m.manager.StartupPlugin() || m.manager.phase != phase) continue;
            auto& enabled = m.fields[m.manager.first];
            enabled.active = 1;
            startup::Note(L"Plugin", m.id.c_str());
            auto& issue = m.manager.startupIssue;
            issue = Effective(mods).errors[i];
            if (!issue.empty()) issue = L"Inactive at startup. " + issue;
            else if (auto conflict=conflicts.find(i); conflict!=conflicts.end()) issue=conflict->second;
            if (!issue.empty() || !Switch(m, true, &issue)) {
                if (issue.empty()) issue = L"Inactive. Startup failed. Check the mod version and requirements or disable it";
                startup::Failed();
                enabled.active = 0;
                Trace("MCM plugin unavailable id=%ls phase=%u reason=%.128ls", m.id.c_str(), phase, issue.c_str());
            }
            CacheManagement(m);
        }
        if (phase==RF_PRE_MOUNT && std::all_of(plan.errors.begin(),plan.errors.end(),
                [](const auto& error) { return error.empty(); }))
            startup::PrepareShaderCache(mods);
        if (phase == RF_UI_READY) {
            // Blocked dependencies never enter plan.order. Verify every
            // enabled package before publishing the recovery candidate.
            for (size_t i=0; i<mods.size(); ++i) {
                const auto& mod=mods[i];
                if (!mod.Managed()) continue;
                const auto& enabled=mod.fields[mod.manager.first];
                if (!plan.errors[i].empty() || (enabled.saved && !enabled.active)) {
                    startup::Failed();
                    Trace("Recovery checkpoint withheld id=%ls reason=%ls", mod.id.c_str(),
                          plan.errors[i].empty() ? L"not active" : plan.errors[i].c_str());
                }
            }
            startup::Capture(mods);
            mods.clear();
        }
    } catch (...) { startup::Failed(); Trace("MCM startup failed phase=%u", phase); }
}

void BootMods() noexcept {
    try { archives::Advance(RF_RUNTIME); }
    catch (...) { Trace("MCM startup failed"); }
}

bool Reconcile(const Registry& previous, Registry& next, size_t index, std::wstring& reason) {
    auto& m = next[index];
    const auto& old = previous[index];
    const auto first = m.manager.first;
    auto& enabled = m.fields[first];
    const bool toggle = enabled.saved != old.fields[first].saved;
    const bool hot = toggle && !NeedsStartup(m) && enabled.saved != enabled.active;
    try {
        const auto bin = GameBin();
        // Reject a stale menu snapshot before executing any plugin code.
        // Save repeats this check after activation to catch intervening edits.
        if (!SaveManagement(old, m, true)) {
            reason = L"Package changed. Reopen Options";
            return false;
        }
        if (m.manager.type == Package::Archive) {
            if (!m.manager.automatic.loose && !CheckArchives(bin, next, reason)) return false;
            if (!m.manager.automatic.loose && !ScheduleExit(false)) {
                reason = L"Cannot schedule changes for the next launch";
                return false;
            }
        } else if (toggle && enabled.saved) {
            const bool blueprint=m.manager.type==Package::Blueprint;
            m.manager.digest = blueprint ? BlueprintDigest(m) : Digest(NativeBinary(m));
            if (m.manager.digest.empty()) {
                reason = !m.manager.reunion.empty() ? L"Check Blueprint files and duplicate packages" :
                         blueprint ? L"Invalid Blueprint content bundle" : L"Missing plugin DLL";
                return false;
            }
        }
        if (hot) {
            enabled.active = enabled.saved;
            const auto live = Effective(next);
            for (const auto& error : live.errors) if (!error.empty()) {
                reason = L"Restart first. " + error;
                return false;
            }
            std::wstring issue;
            if (!Switch(m, enabled.saved != 0, &issue)) {
                reason = issue.empty() ? L"Plugin could not change state" : issue;
                return false;
            }
        }
        if (SaveManagement(old, m)) {
            Trace("MCM management id=%ls enabled=%d order=%d hot=%d", m.id.c_str(),
                  enabled.saved, m.fields[first + 1].saved, hot);
            return true;
        }
        if (hot && !Switch(old, old.fields[first].active != 0))
            Trace("MCM plugin rollback failed id=%ls", m.id.c_str());
    } catch (...) {}
    reason = L"Package changed or unavailable";
    return false;
}

// Reorder enabled packages as a single draft. Reuse each package's
// optimistic state validation and atomic replacement, including Vortex
// checks. Reverse completed replacements if a later one fails.
bool SaveOrder(Registry& mods, const std::vector<size_t>& order, bool defaults, std::wstring& error) {
    for (const auto& page:mods) if (page.isolationLock) {
        error = L"Restore your loadout in Compatibility > Isolation Mode first.";
        return false;
    }
    const auto original = GroupedOrder(mods, Resolve(mods));
    auto before = original;
    auto sorted = order;
    std::sort(sorted.begin(), sorted.end());
    std::sort(before.begin(), before.end());
    if (sorted != before || order.size() > 100000) {
        error = L"Loadout changed. Reopen Options.";
        return false;
    }
    for (const auto& page : mods) if (page.libraryPending) {
        error = L"Restart to apply pending library changes first.";
        return false;
    }
    // No divider can be crossed, even by a caller bypassing the menu.
    for (size_t i = 0; i < order.size(); ++i) {
        if (GroupOf(mods[order[i]]) != GroupOf(mods[original[i]])) {
            error = L"Keep mods in their startup phase.";
            return false;
        }
    }
    auto next = mods;
    auto rank = [&](size_t pos) -> Field& {
        auto& m = next[order[pos]];
        return m.fields[m.manager.first + 1];
    };
    // Preserve unchanged phases, including their original priority ties.
    // First try the running ranks so moving back clears pending changes.
    for (size_t first = 0, end; first < order.size(); first = end) {
        end = first + 1;
        while (end < order.size() && GroupOf(mods[order[first]]) == GroupOf(mods[order[end]])) ++end;
        if (!defaults && std::equal(order.begin()+first, order.begin()+end, original.begin()+first)) continue;
        for (auto i = first; i < end; ++i) rank(i).saved = defaults ? rank(i).initial : rank(i).active;
        if (defaults) continue;
        const auto running = GroupedOrder(next, Resolve(next));
        if (!std::equal(order.begin()+first, order.begin()+end, running.begin()+first))
            for (auto i = first; i < end; ++i) rank(i).saved = int(i - first);
    }
    // A cross-phase prerequisite can delay a row in the shared graph.
    // Assign unique ranks only when local numbering cannot express the draft.
    if (!defaults && GroupedOrder(next, Resolve(next)) != order)
        for (size_t i = 0; i < order.size(); ++i) rank(i).saved = int(i);
    if (GroupedOrder(next, Resolve(next)) != order) {
        error = L"Keep required mods before their dependants.";
        return false;
    }
    std::vector<size_t> changed;
    bool archives = false;
    for (auto i : order) {
        const auto& m = mods[i];
        const auto row = m.manager.first + 1;
        if (m.readOnly || !SaveManagement(m, next[i], true)) {
            error = L"Package changed. Reopen Options.";
            return false;
        }
        archives |= m.manager.type == Package::Archive && !m.manager.automatic.loose;
        if (m.fields[row].saved != next[i].fields[row].saved) changed.push_back(i);
    }
    if (changed.empty()) return true;
    if (archives) {
        if (!CheckArchives(GameBin(), next, error)) return false;
        if (!ScheduleExit(false)) {
            error = L"Cannot schedule changes for the next launch";
            return false;
        }
    }
    size_t written = 0;
    for (auto i : changed) {
        if (!SaveManagement(mods[i], next[i])) {
            bool restored = true;
            while (written) {
                auto previous = changed[--written];
                if (!SaveManagement(next[previous], mods[previous])) restored = false;
            }
            error = restored ? L"Could not save. Order unchanged." : L"Rollback failed. Reopen Options to review.";
            Trace("MCM order rollback restored=%d", restored);
            return false;
        }
        ++written;
    }
    for (auto i : changed) {
        const auto row = mods[i].manager.first + 1;
        mods[i].fields[row].saved = next[i].fields[row].saved;
    }
    Describe(mods);
    for (auto i : changed) CacheManagement(mods[i]);
    Trace("MCM order saved changes=%zu defaults=%d", written, defaults);
    return true;
}
}
