#pragma once
#include "HookChain.h"
#include <dbghelp.h>
#include <cstring>
#include <filesystem>
#pragma comment(lib,"Dbghelp.lib")

namespace settings::archives {
// Unreal requests the index inside the native mount. Only its
// calling thread may see the no-container ID, never handlers or other DLLs.
class IndexRead {
    inline static thread_local IndexRead* active{};
    inline static decltype(&ReadFile) original{};
    HANDLE file{INVALID_HANDLE_VALUE};
    BY_HANDLE_FILE_INFORMATION identity{};
    uint64_t container{};
    bool applied{};

    bool Matches(HANDLE input) const {
        BY_HANDLE_FILE_INFORMATION info{};
        return GetFileInformationByHandle(input,&info) &&
            info.dwVolumeSerialNumber==identity.dwVolumeSerialNumber &&
            info.nFileIndexHigh==identity.nFileIndexHigh && info.nFileIndexLow==identity.nFileIndexLow;
    }

    static BOOL WINAPI Read(HANDLE input, LPVOID buffer, DWORD size, LPDWORD count, LPOVERLAPPED async) {
        auto scope=active;
        if (!scope || !buffer || size<64 || (async && (async->Offset || async->OffsetHigh)) ||
            !scope->Matches(input)) return original(input,buffer,size,count,async);

        // Steam 1.005 issues an overlapped 64 KiB read. Complete just this
        // index read inline before inspecting or handing back its buffer.
        auto ok=original(input,buffer,size,count,async);
        const auto error=GetLastError();
        DWORD bytesRead{};
        if (async && (ok || error==ERROR_IO_PENDING)) {
            ok=GetOverlappedResult(input,async,&bytesRead,TRUE);
            if (!ok) return FALSE;
            if (count) *count=bytesRead;
        } else if (ok && count) {
            LARGE_INTEGER end{};
            if (SetFilePointerEx(input,{},&end,FILE_CURRENT) && end.QuadPart==*count)
                bytesRead=*count;
        }
        auto bytes=static_cast<unsigned char*>(buffer);
        if (bytesRead>=64 && !std::memcmp(bytes,"-==--==--==--==-",16) &&
            !std::memcmp(bytes+56,&scope->container,8)) {
            std::memset(bytes+56,0xff,8);
            scope->applied=true;
        }
        SetLastError(ok && error==ERROR_IO_PENDING ? ERROR_SUCCESS : error);
        return ok;
    }

    static bool Connect() {
        auto base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
        ULONG size{};
        auto imports=static_cast<IMAGE_IMPORT_DESCRIPTOR*>(
            ImageDirectoryEntryToData(base,TRUE,IMAGE_DIRECTORY_ENTRY_IMPORT,&size));
        if (!imports) return false;
        auto expected=GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"ReadFile");
        void** match{};
        for (size_t i=0;i<size/sizeof(*imports) && imports[i].Name;++i) {
            if (!imports[i].OriginalFirstThunk ||
                _stricmp(reinterpret_cast<char*>(base+imports[i].Name),"kernel32.dll")) continue;
            auto slot=reinterpret_cast<void**>(base+imports[i].FirstThunk);
            auto names=reinterpret_cast<IMAGE_THUNK_DATA*>(base+imports[i].OriginalFirstThunk);
            for (size_t j=0;names[j].u1.AddressOfData;++j) {
                auto name=names[j].u1.AddressOfData;
                if (IMAGE_SNAP_BY_ORDINAL(name)) continue;
                auto entry=reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base+name);
                if (std::strcmp(entry->Name,"ReadFile")) continue;
                if (match || slot[j]!=reinterpret_cast<void*>(expected)) return false;
                match=slot+j;
            }
        }
        DWORD error{};
        return match && hooks::Install(match,reinterpret_cast<void*>(expected),&Read,original,false,error);
    }
public:
    IndexRead()=default;
    IndexRead(const IndexRead&)=delete;
    IndexRead& operator=(const IndexRead&)=delete;
    ~IndexRead() {
        if (active==this) active=nullptr;
        if (file!=INVALID_HANDLE_VALUE) CloseHandle(file);
    }
    bool Begin(const wchar_t* pak,uint64_t id) {
        static const bool connected=Connect();
        if (!connected || active) return false;
        const auto toc=std::filesystem::path(pak).replace_extension(L".utoc");
        file=CreateFileW(toc.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        if (file==INVALID_HANDLE_VALUE || !GetFileInformationByHandle(file,&identity) ||
            !(identity.nFileIndexHigh || identity.nFileIndexLow)) return false;
        container=id;
        active=this;
        return true;
    }
    bool Applied() const { return applied; }
};
}
