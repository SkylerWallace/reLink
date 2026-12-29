namespace guide {
#include "ConfigKeys.h"

struct Cancel {};
struct Skip {};

string Ask(const string& question,const string& fallback={},bool canSkip=false) {
    Show(question+(fallback.empty() ? "" : " ["+fallback+"]")+" > ");
    string line;
    DWORD mode{};
    auto input=GetStdHandle(STD_INPUT_HANDLE);
    if (GetConsoleMode(input,&mode)) {
        wchar_t buffer[4096];
        DWORD count{};
        if (!ReadConsoleW(input,buffer,4096,&count,nullptr) || !count) throw Cancel{};
        line=utf::Bytes({buffer,count});
        Require(line.back()=='\n',"Input too long.");
        line.pop_back();
    } else if (!std::getline(std::cin,line)) throw Cancel{};
    line=Trim(line);
    if (line==":quit") throw Cancel{};
    if (canSkip && line==":skip") throw Skip{};
    return line.empty() ? fallback : line;
}

std::vector<size_t> Select(size_t count) {
    for (;;) {
        auto answer=Ask("Key numbers, separated by commas (or all)");
        std::replace(answer.begin(),answer.end(),',',' ');
        std::istringstream input(answer);
        std::vector<size_t> order;
        std::set<size_t> seen;
        bool valid=true;
        if (Lower(answer)=="all" && count<=maxSettings) {
            for (size_t i=0;i<count;++i) order.push_back(i);
        } else for (string part;input>>part;) {
            size_t index{};
            const auto end=part.data()+part.size();
            const auto n=std::from_chars(part.data(),end,index);
            if (n.ec!=std::errc{} || n.ptr!=end || !index || index>count || !seen.insert(index).second) {
                valid=false;
                break;
            }
            order.push_back(index-1);
        }
        if (valid && !order.empty() && order.size()<=maxSettings) return order;
        Show("Choose 1 to 128 distinct numbers from the list, for example 1,3.\n");
    }
}

string Choose(const string& title,const std::vector<string>& options,const string& fallback) {
    string prompt=title;
    for (const auto& opt:options) prompt+=" "+opt;
    for (;;) {
        const auto answer=Lower(Ask(prompt,fallback,true));
        if (std::find(options.begin(),options.end(),answer)!=options.end()) return answer;
        Show("Enter one of the listed options.\n");
    }
}

void ConfigureNumber(Json& item,const Entry& e) {
    for (;;) {
        std::istringstream input(Ask("Minimum maximum step, e.g. 60 120 1",{},true));
        string a,b,c,extra;
        double low{},high{},step{};
        if ((input>>a>>b>>c) && !(input>>extra) && Numeric(a,low) && Numeric(b,high) && Numeric(c,step)
            && low<high && step>0) {
            const auto ticks=[](double x){ return std::llround(x*10000); };
            const auto span=ticks(high)-ticks(low),unit=ticks(step);
            double sample{};
            if (unit>0 && span>0 && !(span%unit) && span/unit<=1000 && Numeric(e.sample,sample) &&
                ticks(sample)>=ticks(low) && ticks(sample)<=ticks(high) && !((ticks(sample)-ticks(low))%unit)) {
                item["min"]=low;
                item["max"]=high;
                item["step"]=step;
                for (;;) {
                    double value{};
                    if (Numeric(Ask("Reset default",e.sample,true),value) && ticks(value)>=ticks(low) &&
                        ticks(value)<=ticks(high) && !((ticks(value)-ticks(low))%unit)) {
                        item["default"]=value;
                        return;
                    }
                    Show("The default must be inside the range on an allowed step.\n");
                }
            }
        }
        Show("Include the current value and both endpoints on the step grid. Use up to 1000 intervals, "
             "numbers between -100000 and 100000, and up to four decimal places.\n");
    }
}

void ConfigureString(Json& item,const Entry& e,bool dropdown) {
    std::vector<string> choices;
    if (dropdown) {
        for (;;) {
            std::istringstream input(Ask("Choices separated by |, including the current value",{},true));
            choices.clear();
            for (string word;std::getline(input,word,'|');) {
                word=Trim(word);
                if (!Displayable(word,24) || std::find(choices.begin(),choices.end(),word)!=choices.end()) {
                    choices.clear();
                    break;
                }
                choices.push_back(word);
            }
            if (choices.size()>=2 && choices.size()<=128 &&
                std::find(choices.begin(),choices.end(),e.sample)!=choices.end()) break;
            Show("Use 2 to 128 unique choices of at most 24 characters. Match the sample exactly.\n");
        }
        item["choices"]=choices;
    }
    for (;;) {
        auto value=Ask(dropdown ? "Reset default" : "Reset default (:empty for blank)",e.sample,true);
        if (!dropdown && value==":empty") value.clear();
        if (dropdown ? std::find(choices.begin(),choices.end(),value)!=choices.end() :
            (value.empty() || Displayable(value,24))) {
            item["default"]=value;
            return;
        }
        Show(dropdown ? "Choose one of the listed values.\n" : "Use up to 24 characters of plain text.\n");
    }
}

string SuggestId(const Entry& e,const std::set<string>& used) {
    string base=e.key;
    for (auto& c:base) if (!(c>='a' && c<='z') && !(c>='A' && c<='Z') &&
                           !(c>='0' && c<='9') && c!='-' && c!='.') c='_';
    if (base.find_first_not_of("_.-")==string::npos) base="setting";
    base.resize(std::min<size_t>(36,base.size()));
    string id=base;
    for (int i=2;used.count(Lower(id));++i) id=base+"_"+std::to_string(i);
    return id;
}

Json Configure(const Entry& e,const std::set<string>& used) {
    Show("\n"+e.Name()+"  |  current value = "+(e.sample.empty()?"(empty)":e.sample)+"\n");
    std::vector<string> options;
    if (e.toggle) options.push_back("toggle");
    if (e.numeric) { options.push_back("slider"); options.push_back("number"); }
    if (e.text) {
        options.push_back("text");
        if (!e.sample.empty() && e.sample.find('|')==string::npos) options.push_back("dropdown");
    }
    const auto control=Choose("Control:",options,e.Suggest());
    const auto id=Ask("Stable setting ID",SuggestId(e,used),true);
    Require(Displayable(id,40) && !used.count(Lower(id)),"Choose a unique setting ID up to 40 characters.");
    auto label=utf::Bytes(manifest::Label(utf::Wide(e.key),32));
    label=Ask("Menu label",label.empty()?id:label,true);
    Require(Displayable(label,32),"Use a menu label of at most 32 characters.");
    Json item={{"id",id},{"label",label},{"control",control}};
    if (id!=e.key) item["key"]=e.key;
    if (!e.section.empty()) item["section"]=e.section;
    if (control=="toggle") {
        const bool on=e.sample=="1" || Lower(e.sample)=="true";
        item["default"]=Choose("Reset default:",{"on","off"},on?"on":"off")=="on";
    } else if (control=="slider" || control=="number") ConfigureNumber(item,e);
    else ConfigureString(item,e,control=="dropdown");
    if (Choose("Apply (live requires a mod that reloads changes):",{"restart","live"},"restart")=="live")
        item["apply"]="live";
    return item;
}

fs::path LocalPath(const fs::path& path) {
    Require(!path.empty(),"Choose a local path.");
    auto full=fs::absolute(path).lexically_normal();
    if (!full.has_filename()) full=full.parent_path();
    Require(full.root_name().wstring().size()==2 && full!=full.root_path() &&
            full.relative_path().wstring().find(L':')==wstring::npos,"Choose an ordinary local path.");
    for (auto p=full.parent_path();p!=p.root_path();p=p.parent_path())
        if (fs::exists(p)) Plain(p,true);
    return full;
}

void CheckDestination(const fs::path& dir) {
    if (fs::exists(dir)) {
        Plain(dir,true);
        Require(fs::is_empty(dir),"Use a new or empty draft folder. Existing files will not be overwritten.");
    }
}

void Publish(const fs::path& dir,const string& bytes) {
    CheckDestination(dir);
    fs::create_directories(dir);
    LocalPath(dir);
    Plain(dir,true);
    auto output=dir/L"reFramework.json";
    auto handle=CreateFileW(output.c_str(),GENERIC_WRITE|DELETE,0,nullptr,CREATE_NEW,
                            FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    Require(handle!=INVALID_HANDLE_VALUE,"Could not create reFramework.json. Choose a writable, fresh folder.");
    DWORD written{};
    const bool ok=WriteFile(handle,bytes.data(),DWORD(bytes.size()),&written,nullptr) && written==bytes.size();
    if (!ok) {
        FILE_DISPOSITION_INFO remove{TRUE};
        SetFileInformationByHandle(handle,FileDispositionInfo,&remove,sizeof(remove));
    }
    CloseHandle(handle);
    Require(ok,"Failed to write the complete manifest.");
}

Mod Validate(const fs::path& source,const string& draft) {
    Require(draft.size()<=65536,"Manifest exceeds 64 KiB. Choose fewer settings.");
    AuthorReview review;
    auto mod=review.InspectDraft(source,draft);
    for (auto state:review.bindings)
        Require(state==AuthorReview::BindingState::Present,"A binding no longer matches the sample. Check the source.");
    return mod;
}

bool ValidId(const string& id) {
    return !id.empty() && id.size()<=64 && id.front()!='.' && id.back()!='.' &&
        id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")==string::npos;
}

bool ConfigureAt(Json& data,const fs::path& source,const string& original,const Entry& entry,size_t index) {
    auto& settings=data.at("settings");
    std::set<string> used;
    for (size_t i=0;i<settings.size();++i)
        if (i!=index) used.insert(Lower(settings[i].at("id").get<string>()));
    for (;;) {
        try {
            auto item=Configure(entry,used);
            Json one={{"id",data.at("id")},{"name",data.at("name")},{"config",data.at("config")},
                      {"settings",Json::array({item})}};
            Validate(source,one.dump());
            settings[index]=std::move(item);
            return true;
        } catch (const Skip&) { return false; }
        catch (const std::runtime_error& error) {
            Require(ReadConfig(source)==original,"Configuration changed. Restart the guide.");
            Show(string(error.what())+" Try this setting again or type :skip.\n");
        }
    }
}

string Review(Json& data,const fs::path& source,const string& original,const Inventory& inventory,
              std::vector<size_t>& selected) {
    for (;;) {
        if (selected.empty()) throw Cancel{};
        const auto draft=data.dump(2)+"\n";
        const auto mod=Validate(source,draft);
        Show("\n"+draft);
        Show("\nReview  |  Options > Mods > "+utf::Bytes(mod.name)+"  ("+utf::Bytes(mod.id)+")\n");
        for (size_t i=0;i<mod.fields.size();++i) {
            const auto& f=mod.fields[i];
            Show("  "+std::to_string(i+1)+". "+utf::Bytes(f.label)+" -> "+inventory.items[selected[i]].Name()+
                 " | current="+utf::Bytes(f.choices[f.saved])+" | reset="+utf::Bytes(f.choices[f.initial])+
                 (f.apply==Apply::Live ? " | live\n" : " | restart\n"));
        }
        const auto answer=Lower(Ask("Type write to create reFramework.json, edit N, remove N, or Enter to cancel"));
        if (answer.empty()) throw Cancel{};
        if (answer=="write") return draft;
        std::istringstream command(answer);
        string action,extra;
        size_t number{};
        if (!(command>>action>>number) || (command>>extra) || number<1 || number>selected.size() ||
            (action!="edit" && action!="remove")) {
            Show("Use a row number from the review, e.g. edit 1.\n");
            continue;
        }
        const auto i=number-1;
        if (action=="edit") {
            Show("Reconfigure from the original sample. :skip keeps the previous draft.\n");
            ConfigureAt(data,source,original,inventory.items[selected[i]],i);
        } else {
            data.at("settings").erase(i);
            selected.erase(selected.begin()+i);
        }
    }
}

int Run(int argc,wchar_t** argv) {
    if (argc!=3 && argc!=4 && argc!=6) {
        Show("Usage: reFrameworkCheck --guide <file.ini or file.json> [new folder [mod.id \"Display Name\"]]\n");
        return 2;
    }
    try {
        const auto source=LocalPath(argv[2]);
        Plain(source);
        Require(fs::file_size(source)<=65536,"Choose a configuration up to 64 KiB.");
        const auto original=ReadConfig(source);
        const auto dir=LocalPath(argc>=4 ? fs::path(argv[3]) : fs::path(L"reLinkDraft"));
        CheckDestination(dir);
        Show("reLink | "+source.filename().u8string()+"\nOnly a manifest will be created in "+dir.u8string()+
             "\nEnter accepts a bracketed suggestion. :quit cancels without writing.\n");
        Inventory inventory;
        inventory.Read(source,original);
        string id,name;
        if (argc==6) {
            id=utf::Bytes(argv[4]);
            name=utf::Bytes(argv[5]);
            Require(ValidId(id) && Displayable(name,28),"Choose a stable mod ID and a plain display name up to 28 characters.");
        } else {
            do {
                id=Ask("Stable mod ID, e.g. studio.camera");
                if (!ValidId(id)) Show("Use 1 to 64 letters, digits, underscores, hyphens, or internal dots.\n");
            } while (!ValidId(id));
            auto suggested=utf::Bytes(manifest::Label(source.stem().wstring(),28));
            do {
                name=Ask("Mod name",suggested);
                if (!Displayable(name,28)) Show("Use plain text up to 28 characters.\n");
            } while (!Displayable(name,28));
        }
        Json data={{"id",Lower(id)},{"name",name},{"config",{{"file",source.filename().u8string()}}},
                   {"settings",Json::array()}};
        const auto selection=Select(inventory.items.size());
        Show("Use :skip to omit a setting. Keep IDs stable across updates. Reset defaults ship to players.\nUse slider for dragging, number for typing, and dropdown for a fixed list.\n");
        std::vector<size_t> selected;
        for (auto index:selection)
            if (ConfigureAt(data,source,original,inventory.items[index],selected.size())) selected.push_back(index);
        const auto draft=Review(data,source,original,inventory,selected);
        Require(ReadConfig(source)==original,"Configuration changed. Restart the guide.");
        Publish(dir,draft);
        Show("Created "+(dir/L"reFramework.json").u8string()+"\n"
             "The original config was checked and left in place. Stage a test copy of "+
             source.filename().u8string()+" beside the manifest in End\\Mods\\<mod>. Your mod must read that file.\n"
             "Run .\\reFrameworkCheck.exe --explain --package \""+dir.u8string()+"\" after adding the copy.\n"
             "Confirm one change in Options > Mods and verify the mod reacts. Preserve player configs on upgrades.\n");
        return 0;
    } catch (const Cancel&) {
        Show("Cancelled. No manifest written.\n");
        return 1;
    } catch (const std::exception& e) {
        std::cerr<<"Guide: "<<e.what()<<"\n";
        return 1;
    }
}
} // namespace guide
