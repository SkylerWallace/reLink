#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include "ShaderCache.h"
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace settings::mcm::shader_cache {
bool ValidRevision(const std::wstring& value) {
    return !value.empty() && value.size()<=64 && value.front()!=L'.' &&
        value.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-")==value.npos;
}

fs::path SavedFolder(int count, wchar_t** args) {
    if (!args || count<1) return {};
    fs::path user;
    for (int i=1;i<count;++i) {
        if (_wcsnicmp(args[i],L"-UserDir",8)) continue;
        if (!user.empty() || args[i][8]!=L'=' || !args[i][9]) return {};
        user=args[i]+9;
    }
    if (user.empty()) {
        wchar_t docs[MAX_PATH]{};
        if (SHGetFolderPathW(nullptr,CSIDL_PERSONAL,nullptr,SHGFP_TYPE_CURRENT,docs)!=S_OK || !*docs) return {};
        user=fs::path(docs)/L"My Games/FINAL FANTASY VII REBIRTH";
    }
    if (!user.is_absolute() || user.root_name().native().size()!=2 || user==user.root_path() ||
        user.lexically_normal()!=user) return {};
    return user/L"Saved";
}

fs::path SavedFolder() {
    int count{};
    auto args=CommandLineToArgvW(GetCommandLineW(),&count);
    struct Release { wchar_t** p; ~Release() { LocalFree(p); } } release{args};
    return SavedFolder(count,args);
}

namespace {
void Require(bool condition) {
    if (!condition) throw std::runtime_error("unsafe shader cache state");
}

bool Matches(std::wstring_view name) {
    for (std::wstring_view part:{L"D3DDriverByteCodeBlob_V",L"_D",L"_S",L"_R"}) {
        if (name.substr(0,part.size())!=part) return false;
        name.remove_prefix(part.size());
        auto n=name.find_first_not_of(L"0123456789");
        if (!n || n>10) return false;
        name.remove_prefix(n);
    }
    return name==L".ushaderprecache";
}

fs::path Candidate(const fs::path& saved) {
    fs::path path;
    for (const auto& entry:fs::directory_iterator(saved)) {
        const auto name=entry.path().filename().wstring();
        if (name.find(L"D3DDriverByteCodeBlob_")!=0 || entry.path().extension()!=L".ushaderprecache") continue;
        Require(path.empty() && Matches(name));
        path=entry.path();
    }
    return path;
}

struct Handle {
    HANDLE value;
    ~Handle() { if (value!=INVALID_HANDLE_VALUE) CloseHandle(value); }
    BY_HANDLE_FILE_INFORMATION Check() const {
        BY_HANDLE_FILE_INFORMATION info{};
        Require(value!=INVALID_HANDLE_VALUE && GetFileInformationByHandle(value,&info) &&
                info.nNumberOfLinks==1 && !(info.dwFileAttributes &
                    (FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_READONLY)));
        return info;
    }
};

bool Missing(const fs::path& path) {
    return GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES && GetLastError()==ERROR_FILE_NOT_FOUND;
}

std::string Encode(const Owners& owners, const std::string& phase) {
    std::ostringstream out;
    out<<"RLSC1 "<<phase<<'\n';
    for (const auto& [id,request]:owners) {
        const auto& [revision,proxy]=request;
        Require(ValidRevision(id) && ValidRevision(revision));
        Require(proxy.empty() || (proxy.size()<=68 && proxy.size()>4 &&
            !_wcsicmp(proxy.c_str()+proxy.size()-4,L".dll") && ValidRevision(proxy.substr(0,proxy.size()-4))));
        out<<fs::path(id).u8string()<<' '<<fs::path(revision).u8string()<<' '
           <<(proxy.empty() ? "-" : fs::path(proxy).u8string())<<'\n';
    }
    Require(out.good());
    return out.str();
}

Owners Decode(const std::string& bytes, std::string& phase) {
    Owners owners;
    std::istringstream in(bytes);
    std::string header,id,revision,proxy;
    Require(bool(in>>header>>phase) && header=="RLSC1" && (phase=="applied" || phase=="pending" || phase=="requested"));
    while (in>>id>>revision>>proxy)
        Require(owners.emplace(fs::u8path(id).wstring(),std::make_pair(fs::u8path(revision).wstring(),
                proxy=="-" ? std::wstring{} : fs::u8path(proxy).wstring())).second);
    Require(bytes==Encode(owners,phase));
    return owners;
}

std::string ReadState(const fs::path& path) {
    if (Missing(path)) return {};
    Handle file{CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                            FILE_FLAG_OPEN_REPARSE_POINT,nullptr)};
    file.Check();
    return ReadConfig(path);
}
}

Rebuild Request(const fs::path& saved, const Owners& active, bool schedule) noexcept {
    try {
        Require(saved.filename()==L"Saved" && !active.empty());
        const auto folder=saved/L"reLink";
        CheckDataPath(folder,false);
        Handle lock{CreateFileW((folder/L"ShaderCache.lock").c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,
                                FILE_FLAG_OPEN_REPARSE_POINT,nullptr)};
        lock.Check();
        const auto file=folder/L"ShaderCache.txt";
        std::string phase;
        Require(Decode(ReadState(file),phase)==active);
        if (phase=="requested") return Rebuild::Scheduled;
        if (!schedule) return Rebuild::Available;
        Require(WriteConfig(file,Encode(active,"requested")));
        return Rebuild::Scheduled;
    } catch (...) { return Rebuild::Unavailable; }
}

Action Transition::Prepare(const fs::path& saved,const fs::path& bin,const Owners& owners) noexcept {
    try {
        Require(state.empty() && saved.filename()==L"Saved");
        auto folder=saved/L"reLink";
        auto file=folder/L"ShaderCache.txt";
        if (owners.empty() && GetFileAttributesW(file.c_str())==INVALID_FILE_ATTRIBUTES) {
            auto error=GetLastError();
            if (error==ERROR_FILE_NOT_FOUND || error==ERROR_PATH_NOT_FOUND) return Action::Unchanged;
        }
        CheckDataPath(folder,true);
        Handle lock{CreateFileW((folder/L"ShaderCache.lock").c_str(),GENERIC_READ,0,nullptr,OPEN_ALWAYS,
                                FILE_FLAG_OPEN_REPARSE_POINT,nullptr)};
        lock.Check();
        auto before=ReadState(file);
        std::string phase;
        auto prior=before.empty() ? Owners{} : Decode(before,phase);
        if (prior==owners && (before.empty() || phase=="applied")) return Action::Unchanged;
        // Losing only the manifest does not unload an executable-side DLL.
        for (const auto& [id,request]:prior) {
            if (owners.count(id) || request.second.empty()) continue;
            const auto sibling=bin/request.second;
            Require(Missing(sibling) && !GetModuleHandleW(sibling.c_str()));
        }
        pending=Encode(owners,"pending");
        applied=Encode(owners,"applied");
        if (before==pending) {
            state=file;
            return Action::Resuming;
        }
        const auto path=Candidate(saved);
        Handle cache{path.empty() ? INVALID_HANDLE_VALUE :
            CreateFileW(path.c_str(),DELETE|FILE_READ_ATTRIBUTES,0,nullptr,OPEN_EXISTING,
                        FILE_FLAG_OPEN_REPARSE_POINT,nullptr)};
        if (!path.empty()) cache.Check();
        // Record a pending transition before touching the blob. If the game
        // exits before confirmation, the next launch checks for a rebuild
        // without deleting a second time.
        Require(WriteConfig(file,pending));
        if (!path.empty()) {
            FILE_DISPOSITION_INFO remove{TRUE};
            if (!SetFileInformationByHandle(cache.value,FileDispositionInfo,&remove,sizeof(remove))) {
                WriteConfig(file,before.empty() ? Encode({},"applied") : before);
                return Action::Deferred;
            }
            Require(CloseHandle(cache.value)!=FALSE);
            cache.value=INVALID_HANDLE_VALUE;
            Require(Missing(path));
        }
        state=file;
        return path.empty() ? Action::Absent : Action::Removed;
    } catch (...) { return Action::Deferred; }
}

bool Transition::Confirm() noexcept {
    try {
        if (state.empty()) return false;
        const auto folder=state.parent_path();
        CheckDataPath(folder,false);
        Handle lock{CreateFileW((folder/L"ShaderCache.lock").c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,
                                FILE_FLAG_OPEN_REPARSE_POINT,nullptr)};
        lock.Check();
        Require(ReadState(state)==pending);
        const auto path=Candidate(folder.parent_path());
        Require(!path.empty());
        Handle cache{CreateFileW(path.c_str(),0,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                                 nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr)};
        auto info=cache.Check();
        Require(info.nFileSizeHigh || info.nFileSizeLow);
        return WriteConfig(state,applied);
    } catch (...) { return false; }
}
}
