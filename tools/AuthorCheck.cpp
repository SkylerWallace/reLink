// Only --guide can create a manifest. Never discover installed mods, load a
// plugin DLL, mount an archive, or consult the player's profile.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Utf.h"
#include "AuthorReview.h"
#include "Names.h"
#include "AutoArchives.h"
#include <map>
#include <algorithm>
#include "Management.h"
#include "StandaloneDll.h"
#include "Libraries.h"
#include "ManifestDefaults.h"
#include <charconv>
#include <cmath>
#include <sstream>
#include <iomanip>
#include <iostream>
#include <set>
#include <string_view>

namespace settings { void Trace(const char*, ...) {} }

namespace {
namespace fs=std::filesystem;
using namespace settings::mcm;

void Require(bool ok,const std::string& why) {
    if (!ok) throw std::runtime_error(why);
}

void Plain(const fs::path& path,bool directory=false) {
    WIN32_FILE_ATTRIBUTE_DATA info{};
    Require(GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&info) &&
        !(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT) &&
        bool(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)==directory &&
        (directory || info.nFileSizeLow || info.nFileSizeHigh),
        "missing, empty, or linked " + path.u8string());
}

void Companions(fs::path pak,bool required) {
    Plain(pak);
    auto toc=fs::path(pak).replace_extension(".utoc");
    auto data=fs::path(pak).replace_extension(".ucas");
    if (required || fs::exists(toc) || fs::exists(data)) {
        Plain(toc);
        Plain(data);
    }
}

void Archive(const fs::path& dir,bool blueprint=false) {
    Plain(dir,true);
    fs::path pak;
    unsigned count=0;
    for (const auto& entry : fs::directory_iterator(dir)) {
        Require(++count<=3,"too many files in " + dir.u8string());
        if (!_wcsicmp(entry.path().extension().c_str(),L".pak")) pak=entry.path();
    }
    Require(!pak.empty(),"expected one PAK in " + dir.u8string());
    Companions(pak,blueprint);
    Require(count==(fs::exists(fs::path(pak).replace_extension(".utoc")) ? 3u : 1u),
            "unexpected archive companions in " + dir.u8string());
}

void CheckPackage(Mod& mod,const fs::path& dir) {
    Require(!fs::exists(dir/"reLink.state.json") && !fs::exists(dir/names::oldState),"remove player state reLink.state.json");
    if (mod.manager.type==Package::Native) {
        auto binary=dir / NativeBinary(mod).filename();
        if (!mod.manager.standaloneSha256.empty()) {
            const auto mods=dir.parent_path(),end=mods.parent_path();
            Require(!_wcsicmp(mods.filename().c_str(),L"Mods") && !_wcsicmp(end.filename().c_str(),L"End"),
                    "expected End/Mods/<package>");
            const auto sibling=end/"Binaries/Win64"/binary.filename();
            const fs::path disabled=sibling.wstring()+L".disabled";
            Require(fs::exists(binary) ? !StandaloneConflict(sibling,binary,mod.manager.standaloneSha256) :
                    fs::exists(sibling)!=fs::exists(disabled),
                    "install exactly one copy of the DLL");
            mod.manager.standalone=!fs::exists(binary);
            if (mod.manager.standalone) {
                Plain(end/"Binaries",true);
                Plain(end/"Binaries/Win64",true);
                binary=fs::exists(sibling) ? sibling : disabled;
            }
            Require(Digest(binary)==mod.manager.standaloneSha256,"DLL differs from standaloneSha256");
        }
        Plain(binary);
    } else if (mod.manager.type==Package::Blueprint) {
        Plain(dir/"Content",true);
        Plain(dir/"Content/Paks",true);
        Archive(dir/"Content/Paks/WindowsNoEditor",true);
    } else if (mod.manager.type==Package::Archive) {
        auto root=dir/"Packages";
        if (mod.fields.back().command==Command::Variant) {
            Plain(root,true);
            for (const auto& variant : mod.fields.back().choices) Archive(root/variant);
        } else Archive(root);
        if (!mod.manager.patches.empty()) Plain(dir/"Patches",true);
        for (const auto& patch : mod.manager.patches) Archive(dir/"Patches"/patch.folder);
    }
}

bool Named(const fs::path& name, const wchar_t* expected) {
    return !_wcsicmp(name.c_str(),expected);
}

bool Sidecar(const fs::path& path) {
    const auto name=path.filename().wstring();
    for (std::wstring_view suffix : {L".reLink.json",names::oldSidecar})
        if (name.size()>suffix.size() && !_wcsicmp(name.c_str()+name.size()-suffix.size(),suffix.data())) return true;
    return false;
}

fs::path MatchingPak(const fs::path& path) {
    auto stem=path.parent_path()/path.stem(); // Drop .json, then replace .reLink.
    return stem.replace_extension(".pak");
}

void Bindings(const AuthorReview& review, const Mod& mod, bool explain) {
    using State=AuthorReview::BindingState;
    for (size_t i=0;i<review.bindings.size();++i) {
        const auto& f=mod.fields[i];
        const auto& b=f.binding;
        const auto state=review.bindings[i];
        const bool warn=b.explicitFile && (state==State::NewKey || state==State::NewSection);
        if (!explain && !warn) continue;
        std::cout<<(warn?"WARNING ":"  ")<<utf::Bytes(f.id)<<" -> ";
        if (b.explicitFile) {
            std::cout<<utf::Bytes(b.file)<<" ";
            if (!b.section.empty()) std::cout<<"["<<utf::Bytes(b.section)<<"] ";
            std::cout<<utf::Bytes(b.key);
        } else std::cout<<"player settings ("<<utf::Bytes(b.key)<<")";
        if (warn) std::cout<<(state==State::NewKey ? " | Missing key" : " | Missing section")
                          <<". Saving creates it. Check the spelling if your mod reads an existing value.";
        else if (b.explicitFile && state==State::NewFile) std::cout<<" | No file supplied. Using defaults.";
        if (explain) {
            if (state==State::Present) std::cout<<" | sample="<<utf::Bytes(f.choices[f.saved]);
            std::cout<<" | default="<<utf::Bytes(f.choices[f.initial])
                     <<" | "<<(f.apply==Apply::Live ? "live" : f.apply==Apply::Restart ? "restart" : "stored");
        }
        std::cout<<"\n";
    }
}

struct Check {
    bool package{},explain{};
    std::set<std::wstring> ids;
    AuthorReview review;

    Mod Inspect(fs::path path) {
        review=AuthorReview{package};
        path=fs::absolute(path).lexically_normal();
        Require(!path.has_root_name() || path.root_name().wstring().size()==2,"use a local folder");
        for (auto dir=path.parent_path();dir!=dir.root_path();dir=dir.parent_path()) Plain(dir,true);
        if (fs::is_directory(path)) {
            Plain(path,true);
            if (fs::exists(names::Manifest(path))) path=names::Manifest(path);
            else if (fs::exists(path/"settings.json")) path/="settings.json";
            else {
                for (const auto& entry:fs::directory_iterator(path)) if (Sidecar(entry.path()))
                    throw std::runtime_error("Pass the archive metadata file directly using "+entry.path().u8string());
                throw std::runtime_error("Expected reLink.json or legacy settings.json in this folder.");
            }
        }
        Plain(path);
        const auto name=path.filename();
        const bool sidecar=Sidecar(path);
        Require(sidecar || Named(name,L"reLink.json") || Named(name,names::oldManifest) || Named(name,L"settings.json"),
                "expected reLink.json, settings.json, or <archive>.reLink.json");
        if (!sidecar) {
            const auto selected=names::Manifest(path.parent_path());
            if (Named(name,L"settings.json")) path=path.parent_path()/"settings.json";
            else {
                Require(Named(name,selected.filename().c_str()),"This manifest is shadowed by reLink.json.");
                path=selected;
            }
        }
        auto mod=review.Inspect(path,sidecar);
        review.section="package";
        if (sidecar) {
            if (package) Companions(MatchingPak(path),false);
            std::cout<<"OK "<<path.u8string()<<" (archive metadata)\n";
            return mod;
        }
        if (package) CheckPackage(mod,path.parent_path());
        Require(ids.insert(mod.id).second,"duplicate mod ID " + utf::Bytes(mod.id));
        std::cout<<"OK "<<path.u8string()<<" ("<<utf::Bytes(mod.id)<<", "<<review.bindings.size()<<" settings)\n";
        if (explain) std::cout<<"  Options > Mods > "<<utf::Bytes(mod.name)<<"\n";
        Bindings(review,mod,explain);
        if (mod.manager.settingsFunction) {
            std::cout<<"  RF_ApplySettings inputs\n";
            for (size_t i=0;i<mod.manager.first;++i) {
                const auto& f=mod.fields[i];
                const char* type=f.type==Control::Toggle ? "Boolean" : f.type==Control::Slider ? (f.decimal ? "Float" : "Integer") : "String";
                std::cout<<"    "<<utf::Bytes(f.id)<<"  "<<type<<"\n";
            }
        }
        return mod;
    }
};

#include "AuthorStage.h"
#include "ConfigGuide.h"
}

int wmain(int argc,wchar_t** argv) {
    if (argc>1 && std::wstring_view(argv[1])==L"--guide")
        return guide::Run(argc,argv);
    Check check;
    bool staged=false;
    int first=1;
    for (;first<argc;++first) {
        const std::wstring_view flag=argv[first];
        if (flag==L"--explain") check.explain=true;
        else if (flag==L"--package") check.package=true;
        else if (flag==L"--staged") staged=check.package=true;
        else break;
    }
    const bool help=first<argc && std::wstring_view(argv[first])==L"--help";
    if (first>=argc || help || (staged && argc-first!=1)) {
        std::cout<<"Usage: reLinkCheck [--explain] [--package] <file or mod directory> [...]\n"
                 <<"       reLinkCheck [--explain] --staged <distribution folder containing End>\n"
                 <<"       reLinkCheck --guide <file.ini or file.json> [new folder [mod.id \"Display Name\"]]\n"
                 <<"--guide previews settings and writes a new manifest only after confirmation.\n"
                 <<"--explain shows mapped sample values, defaults, and save policies.\n"
                 <<"--package checks required files. --staged also checks layout and ownership.\n";
        return help ? 0 : 2;
    }
    int failures=0;
    for (int i=first;i<argc;++i) {
        try {
            if (staged) CheckStage(check,argv[i]);
            else check.Inspect(argv[i]);
        } catch (const std::exception& e) {
            std::cerr<<utf::Bytes(argv[i])<<" ["<<check.review.section<<"] "<<e.what()<<"\n";
            ++failures;
        }
    }
    return failures ? 1 : 0;
}
