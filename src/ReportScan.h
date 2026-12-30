#pragma once
#include "Management.h"
#include "LegacyDiscovery.h"
#include <algorithm>
#include <cwctype>
#include <sstream>
#include <vector>

namespace settings::mcm::scan {
namespace fs = std::filesystem;
struct Stock { const wchar_t* path; long long size; const char* hash; };
struct Known { const char* hash; const char* label; };
#include "ReportStock.inc"

inline std::wstring Lower(std::wstring s) {
    for (auto& c:s) c=static_cast<wchar_t>(std::towlower(c));
    return s;
}
inline bool In(const std::wstring& s, std::initializer_list<const wchar_t*> values) {
    return std::find(values.begin(),values.end(),s)!=values.end();
}
inline const Stock* Lookup(const std::wstring& name, bool legacy) {
    if (legacy) for (auto& f:changes104) if (name==f.path) return f.size<0 ? nullptr : &f;
    for (auto& f:steam105) if (name==f.path) return &f;
    return nullptr;
}
inline bool Matches(const Stock* stock, uintmax_t size, const std::string& hash) {
    return stock && size==static_cast<uintmax_t>(stock->size) && hash==stock->hash;
}
inline const char* Identify(const std::string& hash) {
    for (auto& entry:known) if (hash==entry.hash) return entry.label;
    return "";
}
inline std::string Hex(const std::wstring& digest) {
    // Digest produces lowercase ASCII hex digits.
    std::string hex;
    hex.reserve(digest.size());
    for (auto digit:digest) hex.push_back(static_cast<char>(digit));
    return hex;
}
inline std::string Hash(const fs::path& path) { return Hex(Digest(path)); }
inline std::string InventoryHash(const fs::path& path, uintmax_t size, const legacy::ReportHashes& hashes) {
    const auto it=hashes.find(path);
    if (it!=hashes.end() && it->second.size==size) return Hex(it->second.digest);
    return Hash(path);
}
inline bool Ignore(const std::wstring& dir) {
    return dir.empty() || dir.front()==L'.' || In(dir,{L"saved",L"save",L"saves",L"savegame",L"savegames",
        L"savedata",L"logs",L"log",L"crash",L"crashes",L"dumps",L"cache",L"caches",L"shadercache",
        L"pipelinecache",L"dxcache",L"d3dcache",L"temp",L"profiles",L"profile",L"backups",L"backup",
        L"disabled",L"screenshots",L"reports",L"shadertargets",L"uncapturedpsos",L"retrofits-cache",
        L"retrofits-auto-stock-smoke",L"retrofits-startup-smoke-held"});
}
inline bool Candidate(const std::wstring& name,const std::wstring& ext) {
    return In(ext,{L".dll",L".asi",L".exe",L".addon",L".addon64",L".hlsl",L".hlsli",L".blob",
        L".cso",L".dxil",L".fx",L".fxh",L".usf",L".ush"}) ||
        (In(ext,{L".json",L".bin"}) && name.find(L"shaderinjector/modifiedshaders/")!=name.npos);
}
inline std::string Inventory(const fs::path& root, const legacy::ReportHashes& hashes = {}) {
    // Never follow a linked directory, including the path to the game executable.
    std::vector<fs::path> pending{root}, files;
    size_t skipped=0, visited=0;
    constexpr size_t limit=200000;
    std::error_code ec;
    while (!pending.empty() && visited<limit) {
        const auto dir=pending.back();
        pending.pop_back();
        const auto flags=GetFileAttributesW(dir.c_str());
        if (flags & FILE_ATTRIBUTE_REPARSE_POINT) { ++skipped; continue; }
        fs::directory_iterator it(dir,ec), end;
        for (; !ec && it!=end && visited<limit; it.increment(ec)) {
            ++visited;
            const auto& p=it->path();
            const auto attr=GetFileAttributesW(p.c_str());
            if (attr & FILE_ATTRIBUTE_REPARSE_POINT) { ++skipped; continue; }
            if (attr & FILE_ATTRIBUTE_DIRECTORY) {
                const auto folder=Lower(p.filename().wstring());
                if (Ignore(folder)) continue;
                if (dir==root && !In(folder,{L"end",L"engine",L"mods",L"plugins",L"scripts",L"binaries",
                    L"shaderinjector",L"reshade-shaders",L"ue4ss"})) continue;
                pending.push_back(p);
            } else if (Candidate(Lower(p.lexically_relative(root).generic_wstring()),Lower(p.extension().wstring()))) {
                files.push_back(p);
            }
        }
        if (ec) ++skipped;
    }
    std::sort(files.begin(),files.end());
    const std::wstring exe=L"end/binaries/win64/ff7rebirth_.exe";
    std::string buildHash;
    for (const auto& p:files)
        if (Lower(p.lexically_relative(root).generic_wstring())==exe) { buildHash=Hash(p); break; }
    const bool legacy=buildHash==Lookup(exe,true)->hash;
    const bool matched=legacy || buildHash==Lookup(exe,false)->hash;
    std::ostringstream out;
    out << "\r\nInstallation inventory (binaries and shaders, SHA-256)\r\n";
    if (!buildHash.empty()) out << "ff7rebirth_.exe sha256=" << buildHash << "\r\n";
    if (matched) out << (legacy ? "Steam 1.004" : "Steam 1.005") << "\r\n";
    else {
        out << (buildHash.empty() ? "Executable fingerprint unavailable." : "Unrecognized executable.")
            << " No matching stock inventory. Unverified files may be part of the game.\r\n";
    }
    size_t extra=0, modified=0, unverified=0, unreadable=0;
    for (const auto& p:files) {
        const auto relative=p.lexically_relative(root);
        const auto name=Lower(relative.generic_wstring());
        const auto stock=Lookup(name,legacy);
        auto path=relative.generic_u8string();
        if (path.size()>1024 || path.find_first_of("\r\n\t:")!=path.npos) { ++skipped; continue; }
        const auto size=fs::file_size(p,ec);
        if (ec) { ++unreadable; continue; }
        const auto hash=name==exe ? buildHash : InventoryHash(p,size,hashes);
        if (hash.empty()) { ++unreadable; continue; }
        // On a new release, a known path alone cannot identify the file. Suppress
        // exact matches from either inventory and make no claims about the rest.
        if (Matches(stock,size,hash) || (!matched && Matches(Lookup(name,true),size,hash))) continue;
        if (!matched) { ++unverified; out << "Unverified "; }
        else if (stock) { ++modified; out << "Modified "; }
        else { ++extra; out << "Added "; }
        out << path << " bytes=" << size << " sha256=" << hash;
        const auto label=Identify(hash);
        if (*label) out << " (" << label << ")";
        out << "\r\n";
    }
    if (matched) out << "Added=" << extra << " modified=" << modified;
    else out << "Unverified=" << unverified;
    out << " unreadable=" << unreadable
        << " skipped=" << skipped << (visited>=limit ? " incomplete (entry limit)" : "") << "\r\n";
    return out.str();
}
}
