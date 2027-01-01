#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "StandaloneDll.h"
#include "LegacyAdapter.h"
#include "Management.h"
#include "Settings.h"
#include <algorithm>
#include <cwctype>
#include <map>

namespace settings::mcm {
namespace {
using Text=std::wstring;

// The system version reader must not start a local version.dll proxy.
struct VersionApi {
    HMODULE module{};
    decltype(&GetFileVersionInfoSizeW) size{};
    decltype(&GetFileVersionInfoW) read{};
    decltype(&VerQueryValueW) query{};
    VersionApi() {
        wchar_t system[MAX_PATH]{};
        const auto n=GetSystemDirectoryW(system,MAX_PATH);
        if (!n || n>=MAX_PATH) return;
        module=LoadLibraryExW((Text(system)+L"\\version.dll").c_str(),nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!module) return;
        size=reinterpret_cast<decltype(size)>(GetProcAddress(module,"GetFileVersionInfoSizeW"));
        read=reinterpret_cast<decltype(read)>(GetProcAddress(module,"GetFileVersionInfoW"));
        query=reinterpret_cast<decltype(query)>(GetProcAddress(module,"VerQueryValueW"));
    }
    ~VersionApi() { if (module) FreeLibrary(module); }
};

void Properties(Mod& mod,const fs::path& path) {
    VersionApi api;
    if (!api.size || !api.read || !api.query) return;
    DWORD unused{};
    const auto bytes=api.size(path.c_str(),&unused);
    if (!bytes || bytes>1024*1024) return;
    std::vector<unsigned char> block(bytes);
    if (!api.read(path.c_str(),0,bytes,block.data())) return;
    struct Language { WORD id,code; };
    Language* langs{};
    UINT length{};
    std::vector<Language> tables;
    if (api.query(block.data(),L"\\VarFileInfo\\Translation",reinterpret_cast<void**>(&langs),&length))
        for (UINT i=0;i<length/sizeof(Language) && i<32;++i) tables.push_back(langs[i]);
    tables.push_back({0x409,1200});
    tables.push_back({0x409,1252});
    auto fill=[&](Text& field,const wchar_t* key,size_t limit) {
        if (!field.empty()) return;
        for (const auto& table:tables) {
            wchar_t sub[80]{};
            swprintf_s(sub,L"\\StringFileInfo\\%04x%04x\\%ls",table.id,table.code,key);
            wchar_t* value{};
            UINT count{};
            if (!api.query(block.data(),sub,reinterpret_cast<void**>(&value),&count) || !count) continue;
            Text text(value,wcsnlen_s(value,std::min<size_t>(count,limit)));
            for (auto& c:text)
                if (c<32 || c==L'<' || c==L'>' || c==L'$' || (c>=0xd800 && c<=0xdfff)) c=L' ';
            while (!text.empty() && iswspace(text.back())) text.pop_back();
            if (text.empty()) continue;
            field=text.substr(text.find_first_not_of(L" "));
            return;
        }
    };
    fill(mod.name,L"ProductName",48);
    fill(mod.author,L"CompanyName",40);
    fill(mod.version,L"ProductVersion",32);
    fill(mod.version,L"FileVersion",32);
    VS_FIXEDFILEINFO* fixed{};
    if (mod.version.empty() && api.query(block.data(),L"\\",reinterpret_cast<void**>(&fixed),&length) &&
        length>=sizeof(*fixed) && fixed->dwSignature==VS_FFI_SIGNATURE) {
        auto high=fixed->dwProductVersionMS,low=fixed->dwProductVersionLS;
        if (!high && !low) { high=fixed->dwFileVersionMS; low=fixed->dwFileVersionLS; }
        if (high || low) mod.version=std::to_wstring(HIWORD(high))+L"."+std::to_wstring(LOWORD(high))+
            L"."+std::to_wstring(HIWORD(low))+L"."+std::to_wstring(LOWORD(low));
    }
}

bool Absent(const fs::path& path) {
    return GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES && GetLastError()==ERROR_FILE_NOT_FOUND;
}

bool Supported(const Text& name) {
    return legacy::IsProxy(name) && _wcsicmp(name.c_str(),embeddedClient);
}

struct Handle {
    HANDLE h;
    ~Handle() { if (h!=INVALID_HANDLE_VALUE) CloseHandle(h); }
};

// Use the same open file for the final identity check and no-replace rename.
// A filename, version resource, or receipt alone cannot prove a manual install.
Text Stamp(HANDLE h) {
    BY_HANDLE_FILE_INFORMATION info{};
    if (h==INVALID_HANDLE_VALUE || !GetFileInformationByHandle(h,&info) ||
        info.nNumberOfLinks!=1 || !(info.nFileIndexHigh || info.nFileIndexLow) ||
        info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_READONLY|FILE_ATTRIBUTE_REPARSE_POINT)) return {};
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    DWORD n{};
    if (!ReadFile(h,&dos,sizeof dos,&n,nullptr) || n!=sizeof dos || dos.e_magic!=IMAGE_DOS_SIGNATURE ||
        dos.e_lfanew<0 || SetFilePointer(h,dos.e_lfanew,nullptr,FILE_BEGIN)==INVALID_SET_FILE_POINTER ||
        !ReadFile(h,&nt,sizeof nt,&n,nullptr) || n!=sizeof nt || nt.Signature!=IMAGE_NT_SIGNATURE ||
        nt.FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64 || !(nt.FileHeader.Characteristics&IMAGE_FILE_DLL) ||
        nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC) return {};
    Text stamp;
    for (auto value:{info.dwVolumeSerialNumber,info.nFileIndexHigh,info.nFileIndexLow,
                     info.nFileSizeHigh,info.nFileSizeLow,info.ftLastWriteTime.dwHighDateTime,
                     info.ftLastWriteTime.dwLowDateTime,info.ftCreationTime.dwHighDateTime,info.ftCreationTime.dwLowDateTime})
        stamp+=std::to_wstring(value)+L"/";
    return stamp;
}

bool PlainFolder(fs::path dir) {
    for (;dir.has_relative_path();dir=dir.parent_path()) {
        const auto attr=GetFileAttributesW(dir.c_str());
        if (attr==INVALID_FILE_ATTRIBUTES || !(attr&FILE_ATTRIBUTE_DIRECTORY) || attr&FILE_ATTRIBUTE_REPARSE_POINT)
            return false;
    }
    return true;
}

bool Claimed(const Vortex& vortex,const Mod& mod,const fs::path& on,const fs::path& off) {
    return vortex.Owns(on) || vortex.Owns(off) || (mod.manager.standalone && vortex.Owns(mod.folder));
}

bool Manual(const Vortex& vortex,const Mod& mod,const fs::path& on,const fs::path& off) {
    if (!vortex.complete || Claimed(vortex,mod,on,off) || !PlainFolder(on.parent_path())) return false;
    if (mod.manager.standalone && (!PlainFolder(mod.folder) || !Absent(fs::path(mod.folder)/mod.proxy.file) ||
        Absent(fs::path(mod.folder)/mod.manifest)))
        return false;
    return true;
}

void Inspect(Mod& mod,const fs::path& bin,const Vortex& vortex,bool ambiguous) {
    auto& proxy=mod.proxy;
    const auto on=bin/proxy.file;
    const fs::path off=on.wstring()+L".disabled";
    const bool enabled=!Absent(on);
    const auto& file=enabled ? on : off;
    const auto flags=GetFileAttributesW(file.c_str());
    const bool plain=flags!=INVALID_FILE_ATTRIBUTES && !(flags&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT));
    mod.vortex|=Claimed(vortex,mod,on,off);
    if (plain) {
        Handle handle{CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                                  FILE_FLAG_OPEN_REPARSE_POINT,nullptr)};
        proxy.stamp=Stamp(handle.h);
        Properties(mod,file);
    }
    if (mod.name.empty()) mod.name=L"[UNKNOWN DLL] "+proxy.file;
    mod.menuName.clear();
    const bool conflict=ambiguous || (enabled && !Absent(off)) ||
        (mod.manager.standalone && !Absent(fs::path(mod.folder)/proxy.file));
    const bool mismatch=mod.manager.standalone && (!plain || Digest(file)!=mod.manager.standaloneSha256);
    proxy.locked|=conflict || mismatch || proxy.stamp.empty() || !Supported(proxy.file) ||
        !Manual(vortex,mod,on,off) || mod.vortex;
    mod.readOnly=proxy.locked;
    mod.restart=true;
    mod.description=mod.vortex ? L"Disable this DLL in Vortex. reLink would need to rename a file beside the game executable." :
        conflict ? L"Multiple copies or manifests found. Resolve the conflict and restart." :
        mismatch ? L"Standalone DLL differs from the manifest. Check the installed version." :
        proxy.locked ? L"Cannot verify a manual installation. Startup is locked." :
        L"Standalone DLL. Changes affect all profiles on the next launch.";
    Field field{L"@enabled",L"Enabled",proxy.file+L"  "+mod.description,Control::Toggle,{L"Off",L"On"}};
    field.presentation=Presentation::Switch;
    field.command=Command::Enabled;
    field.apply=Apply::Restart;
    field.saved=field.initial=enabled;
    // A proxy may be installed but never imported. Only a changed launch
    // choice should trigger a restart prompt in that case.
    proxy.loaded=GetModuleHandleW(on.c_str())!=nullptr;
    field.active=enabled || proxy.loaded;
    mod.manager.first=0;
    mod.fields={std::move(field)};
    Trace("MCM standalone file=%ls name=%ls enabled=%d loaded=%d locked=%d vortex=%d",proxy.file.c_str(),
          mod.name.c_str(),int(enabled),int(proxy.loaded),int(proxy.locked),int(mod.vortex));
}
}

bool StandaloneConflict(const fs::path& proxy, const fs::path& managed, const std::wstring& expectedHash) {
    const fs::path disabled=proxy.wstring()+L".disabled";
    const bool enabled=!Absent(proxy);
    if (!enabled && GetModuleHandleW(proxy.c_str())) return true;
    if (Absent(disabled)) {
        if (!enabled) return false;
    } else if (enabled) return true;

    // A digest mismatch alone could be an older standalone release. Compare
    // both products without loading either DLL, and keep ambiguous pairs locked.
    const auto& sibling=enabled ? proxy : disabled;
    const auto hash=Digest(sibling);
    if (hash.empty() || hash==expectedHash || Digest(managed)!=expectedHash) return true;
    Mod external,client;
    Properties(external,sibling);
    Properties(client,managed);
    auto distinct=[](const Text& a,const Text& b) {
        return !a.empty() && !b.empty() && _wcsicmp(a.c_str(),b.c_str())!=0;
    };
    return !distinct(external.name,client.name) || !distinct(external.author,client.author);
}

void DiscoverStandalone(Registry& mods,const fs::path& bin,const Vortex& vortex) {
    std::map<Text,Text> files;
    auto key=[](Text name) {
        for (auto& c:name) c=wchar_t(towlower(c));
        return name;
    };
    std::error_code ec;
    for (fs::directory_iterator it(bin,ec),end; !ec && it!=end; it.increment(ec)) {
        auto file=it->path().filename();
        if (!_wcsicmp(file.extension().c_str(),L".disabled")) file=file.stem();
        if (Supported(file.wstring())) files[key(file.wstring())]=file.wstring();
    }
    std::map<Text,unsigned> claims;
    for (auto& mod:mods) {
        if (mod.manager.standalone) ++claims[key(mod.manager.dualBinary)];
        else if (!mod.manager.standaloneSha256.empty() && mod.author.empty()) {
            // A managed version participates in dependency resolution. Only fill the missing author.
            Mod properties;
            Properties(properties,NativeBinary(mod));
            mod.author=std::move(properties.author);
        }
    }
    for (auto& mod:mods) if (mod.manager.standalone) {
        const auto id=key(mod.manager.dualBinary);
        files.erase(id);
        mod.proxy.file=mod.manager.dualBinary;
        Inspect(mod,bin,vortex,claims[id]!=1);
    }
    for (const auto& [id,name]:files) {
        Mod mod;
        mod.id=L"@dll/"+id;
        mod.folder=bin.wstring();
        mod.proxy.file=name;
        Inspect(mod,bin,vortex,false);
        mods.push_back(std::move(mod));
    }
}

bool RenameStandalone(Mod& mod,bool enable,Text& reason) noexcept {
    try {
        reason=L"Cannot verify the DLL or deployment. Reopen Options.";
        if (mod.StartupLocked() || !Supported(mod.proxy.file) || mod.fields.size()!=1 ||
            mod.fields.front().command!=Command::Enabled || mod.proxy.stamp.empty()) return false;
        auto& field=mod.fields.front();
        if (field.saved==int(enable)) { reason.clear(); return true; }
        const auto bin=GameBin(), on=bin/mod.proxy.file;
        const fs::path off=on.wstring()+L".disabled";
        const auto& from=enable ? off : on;
        const auto& to=enable ? on : off;
        if (!Absent(to)) { reason=L"Destination occupied. No files were replaced."; return false; }
        Handle handle{CreateFileW(from.c_str(),GENERIC_READ|DELETE,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                                  FILE_FLAG_OPEN_REPARSE_POINT,nullptr)};
        if (Stamp(handle.h)!=mod.proxy.stamp) return false;
        const Vortex current(bin);
        if (!Manual(current,mod,on,off)) return false;
        const DWORD bytes=DWORD(to.native().size()*sizeof(wchar_t));
        std::vector<unsigned char> buffer(sizeof(FILE_RENAME_INFO)+bytes);
        auto& rename=*reinterpret_cast<FILE_RENAME_INFO*>(buffer.data());
        rename.ReplaceIfExists=FALSE;
        rename.FileNameLength=bytes;
        memcpy(rename.FileName,to.c_str(),bytes);
        if (!SetFileInformationByHandle(handle.h,FileRenameInfo,&rename,DWORD(buffer.size()))) {
            Trace("MCM standalone rename failed file=%ls error=%lu",mod.proxy.file.c_str(),GetLastError());
            reason=L"Could not rename the DLL. Check permissions and other installers.";
            return false;
        }
        field.saved=enable;
        reason.clear();
        Trace("MCM standalone renamed file=%ls enabled=%d",mod.proxy.file.c_str(),int(enable));
        return true;
    } catch (...) { return false; }
}
}
