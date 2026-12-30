// Offline distribution checks for AuthorCheck.cpp. Scope discovery to the
// supplied tree. Sources() would also visit the player's external libraries.
bool SamePath(const fs::path& a,const fs::path& b) {
    return !_wcsicmp(a.lexically_normal().c_str(),b.lexically_normal().c_str());
}

struct Stage {
    fs::path root;
    fs::path bin=root/"End/Binaries/Win64";
    fs::path packages=bin/"reLink/Mods";
    fs::path previous=bin/names::oldRoot/"Mods";
    bool Dedicated(const fs::path& path) const { return SamePath(path,packages) || SamePath(path,previous); }
    fs::path plugins=root/"End/Mods";
    fs::path loose=root/"End/Content/Paks/~mods";
    std::vector<fs::path> files,managed,binaries;
    std::vector<Source> archives;
    std::vector<fs::path> contentRoots;

    void Inventory() {
        Plain(root,true);
        size_t count=0;
        for (fs::recursive_directory_iterator it(root),end;it!=end;++it) {
            Require(++count<=16384 && it.depth()<32,"Distribution exceeds 16384 entries or 32 levels.");
            const auto& file=it->path();
            const auto flags=GetFileAttributesW(file.c_str());
            Require(flags!=INVALID_FILE_ATTRIBUTES && !(flags&FILE_ATTRIBUTE_REPARSE_POINT),
                    "Remove links or inaccessible entries: "+file.u8string());
            const auto name=file.filename();
            Require(!SamePath(file,bin/names::oldRoot/"Data") && !Named(name,names::oldState) &&
                    !Named(name,names::oldLibrary) && !Named(name,names::oldPortable) &&
                    !SamePath(file,bin/"reLink/Data") && !Named(name,L"reLink.state.json") &&
                    !Named(name,L"reLink.next.sha256") && !Named(name,L"reLink.library.txt") &&
                    !Named(name,L"reLink.portable"),"Remove player state or approval: "+file.u8string());
            if (flags&FILE_ATTRIBUTE_DIRECTORY) continue;
            files.push_back(file);
            const auto ext=file.extension();
            if (Named(ext,L".dll") || Named(ext,L".asi")) binaries.push_back(file);
            if (Named(ext,L".pdb") || Named(ext,L".obj") || Named(ext,L".lib") || Named(ext,L".exp") ||
                Named(ext,L".cpp") || Named(ext,L".h") || Named(ext,L".hpp") || Named(name,L"reLinkCheck.exe") || Named(name,names::oldChecker))
                throw std::runtime_error("Exclude development file from the player package: "+file.u8string());
            if (Named(name,L"values.json"))
                std::cout<<"WARNING Check whether this is a player save or an intentional seed: "<<file.u8string()<<"\n";
        }
        FindArchives(loose,true,archives);
        FindArchives(packages,false,archives);
        FindArchives(previous,false,archives);
    }

    void Manifest(Check& check,const fs::path& file) {
        const auto dir=file.parent_path();
        const auto parent=dir.parent_path();
        const bool dedicated=Dedicated(parent);
        const bool shared=SamePath(parent,plugins);
        Require(dedicated || (shared && !Named(file.filename(),L"settings.json")),
                "Page will not be discovered at "+file.u8string()+
                ". Put one mod folder directly under End/Binaries/Win64/reLink/Mods or use End/Mods for a plugin or page.");
        auto mod=check.Inspect(file);
        check.review.section="distribution";
        const auto kind=mod.manager.type;
        Require(kind!=Package::Blueprint || shared,"Place the Blueprint plugin in End/Mods/"+dir.filename().u8string());
        Require(kind!=Package::Archive || dedicated,"Place the managed archive under End/Binaries/Win64/reLink/Mods.");
        if (kind==Package::Archive || kind==Package::Blueprint) contentRoots.push_back(dir);
        if (kind==Package::Native) {
            if (shared) for (const auto& item:fs::directory_iterator(dir))
                Require(!Named(item.path().extension(),L".uplugin"),"Give the native DLL its own folder without a .uplugin.");
            auto dll=mod.manager.standalone ? bin/mod.manager.dualBinary : NativeBinary(mod);
            if (mod.manager.standalone && !fs::exists(dll)) dll+=L".disabled";
            managed.push_back(dll);
        }
    }

    // Catch an ASI shipped for both a separate loader and the managed host,
    // including renamed copies. Only hash equal-sized candidates in this distribution.
    void Owners() const {
        std::map<uintmax_t,std::vector<fs::path>> clients;
        for (const auto& file:managed) clients[fs::file_size(file)].push_back(file);
        for (const auto& [size,group]:clients) {
            auto candidates=group;
            for (const auto& file:binaries) {
                if ((!Named(file.extension(),L".asi") && !SamePath(file.parent_path(),bin)) ||
                    fs::file_size(file)!=size) continue;
                candidates.push_back(file);
            }
            if (candidates.size()<2) continue;
            std::map<std::wstring,fs::path> owners;
            for (size_t i=0;i<candidates.size();++i) {
                const auto& file=candidates[i];
                const auto digest=Digest(file);
                Require(!digest.empty(),"Cannot compare "+file.u8string());
                auto found=owners.find(digest);
                if (found!=owners.end() && !SamePath(found->second,file))
                    throw std::runtime_error("Duplicate native ownership. Choose one loader for "+
                                             found->second.u8string()+" and "+file.u8string());
                if (i<group.size()) owners.emplace(digest,file);
            }
        }
    }
};

void CheckStage(Check& check,const fs::path& input) {
    check.review.section="distribution";
    auto root=fs::absolute(input).lexically_normal();
    if (!root.has_filename()) root=root.parent_path();
    Require(root.has_root_name() && root.root_name().wstring().size()==2 && root!=root.root_path(),
            "Supply a local staging folder containing End.");
    for (auto dir=root.parent_path();dir!=root.root_path();dir=dir.parent_path()) Plain(dir,true);
    Stage stage{root};
    stage.Inventory();
    Require(fs::is_directory(root/"End"),"Choose the distribution root containing End. Remove extra wrapper folders.");
    for (const auto& file:stage.files) {
        const auto name=file.filename();
        const auto dir=file.parent_path();
        if (Named(name,L"reLink.json") || Named(name,names::oldManifest) || (Named(name,L"settings.json") &&
            stage.Dedicated(dir.parent_path()) && !fs::exists(names::Manifest(dir))))
            stage.Manifest(check,file);
        else if (Sidecar(file)) {
            const auto pak=MatchingPak(file);
            Require(std::any_of(stage.archives.begin(),stage.archives.end(),
                    [&](const Source& a){return SamePath(a.path,pak);}),
                    "Expected a discoverable matching PAK at "+pak.u8string()+". Check End/Content/Paks/~mods.");
            check.Inspect(file);
        } else if (Named(file.extension(),L".utoc") || Named(file.extension(),L".ucas")) {
            auto pak=file;
            Plain(pak.replace_extension(".pak"));
        }
        check.review.section="distribution";
    }
    for (const auto& a:stage.archives) Companions(a.path,false);
    for (const auto& file:stage.files) {
        if (!Named(file.extension(),L".pak")) continue;
        if (std::any_of(stage.archives.begin(),stage.archives.end(),
                        [&](const Source& a){return SamePath(a.path,file);})) continue;
        const auto dir=file.parent_path();
        const auto child=dir.parent_path();
        const auto plugin=child.parent_path().parent_path();
        const bool cooked=SamePath(plugin.parent_path(),stage.plugins) &&
                          SamePath(dir,plugin/"Content/Paks/WindowsNoEditor") &&
                          fs::exists(plugin/(plugin.filename().wstring()+L".uplugin"));
        if (cooked) continue;
        Require(std::any_of(stage.contentRoots.begin(),stage.contentRoots.end(),[&](const auto& mod){
            return SamePath(dir,mod/"Packages") || SamePath(child,mod/"Packages") ||
                   SamePath(child,mod/"Patches");
        }),"Unrecognized PAK layout at "+file.u8string()+". Put loose archives in End/Content/Paks/~mods.");
    }
    Require(!check.ids.empty() || !stage.archives.empty(),
            "No reLink pages or automatic PAKs found. Check End/Mods/<mod> or End/Content/Paks/~mods.");
    stage.Owners();
    std::cout<<"OK distribution layout ("<<check.ids.size()<<" manifests, "<<stage.archives.size()
             <<" automatic PAKs). Verify activation and behavior in the game.\n";
}
