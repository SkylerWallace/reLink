// Author-only inventory. The game parser rechecks the selected bindings
// against the original file before the guide can publish a manifest.
using portable_json::Json;
using std::string;
using std::wstring;

void Show(const string& message) {
    DWORD mode{},written{};
    auto output=GetStdHandle(STD_OUTPUT_HANDLE);
    if (GetConsoleMode(output,&mode)) {
        const auto text=utf::Wide(message);
        WriteConsoleW(output,text.data(),DWORD(text.size()),&written,nullptr);
    } else std::cout<<message<<std::flush;
}

string Trim(const string& value) {
    auto first=value.find_first_not_of(" \t\r");
    if (first==string::npos) return {};
    return value.substr(first,value.find_last_not_of(" \t\r")-first+1);
}

bool Displayable(const string& value,size_t limit) {
    return !value.empty() && value.front()!='$' && utf::Wide(value).size()<=limit &&
        value.find_first_of("<\x7f")==string::npos &&
        std::none_of(value.begin(),value.end(),[](unsigned char c){return c<32;});
}

bool Numeric(string text,double& result) {
    if (!text.empty() && text.front()=='+') text.erase(0,1);
    if (text.empty() || text.find_first_not_of("-.0123456789")!=string::npos) return false;
    const auto last=text.data()+text.size();
    const auto parsed=std::from_chars(text.data(),last,result,std::chars_format::fixed);
    return parsed.ec==std::errc{} && parsed.ptr==last && std::abs(result)<=100000 &&
           std::abs(result*10000-std::round(result*10000))<=0.000001;
}

string Lower(string s) {
    for (auto& c:s) if (c>='A' && c<='Z') c+=32;
    return s;
}

struct Entry {
    string section,key,sample;
    bool toggle{},numeric{},text{};

    string Name() const { return section.empty() ? key : "["+section+"] "+key; }
    string Suggest() const { return toggle ? "toggle" : numeric ? "slider" : "text"; }
};

struct Inventory {
    std::vector<Entry> items;

    void Add(const string& section,const string& key,const Json& value,bool ini=false) {
        auto valid=[ini](const string& name){
            return Displayable(name,80) && (!ini || name.find_first_of("[];#=")==string::npos);
        };
        if (!valid(key) || (!section.empty() && !valid(section))) {
            Show("Skipped an unsupported key or section name.\n");
            return;
        }
        Entry e{section,key,{}};
        if (value.is_string()) {
            e.sample=value.get<string>();
            e.text=e.sample.empty() || (Displayable(e.sample,24) && e.sample.front()!=' ' && e.sample.back()!=' ');
            if (ini) {
                const auto word=Lower(e.sample);
                e.toggle=word=="true" || word=="false" || word=="0" || word=="1";
                double number{};
                e.numeric=Numeric(e.sample,number);
            }
        } else if (value.is_boolean()) {
            e.toggle=true;
            e.sample=value.dump();
        } else if (value.is_number()) {
            const double n=value.get<double>();
            e.numeric=std::abs(n)<=100000 && std::abs(n*10000-std::round(n*10000))<=0.000001;
            if (e.numeric) {
                std::ostringstream out;
                out<<std::fixed<<std::setprecision(4)<<n;
                e.sample=out.str();
                while (e.sample.back()=='0') e.sample.pop_back();
                if (e.sample.back()=='.') e.sample.pop_back();
            }
        }
        if (!e.toggle && !e.numeric && !e.text) {
            Show("Skipped "+e.Name()+" (use a Boolean, a supported number, or plain text up to 24 characters).\n");
            return;
        }
        items.push_back(std::move(e));
    }

    void ReadJson(const string& bytes) {
        // Reject duplicate names before deserialization can silently keep the last value.
        std::vector<std::set<string>> objects;
        const auto root=Json::parse(bytes,[&](int depth,Json::parse_event_t event,Json& item) {
            Require(depth<=64,"JSON nesting exceeds 64 levels.");
            using Event=Json::parse_event_t;
            if (event==Event::object_start) objects.emplace_back();
            if (event==Event::object_end) objects.pop_back();
            if (event==Event::key)
                Require(objects.back().insert(item.get<string>()).second,"Duplicate JSON key. Keep one value per key.");
            return true;
        });
        Require(root.is_object(),"Expected a JSON object with named settings.");
        for (const auto& [name,value]:root.items()) {
            if (!value.is_object()) Add("",name,value);
            else if (name.empty()) Show("Skipped an unnamed JSON section.\n");
            else for (const auto& [key,child]:value.items()) Add(name,key,child);
        }
    }

    void ReadIni(const string& bytes) {
        struct IgnoreCase {
            bool operator()(const wstring& a,const wstring& b) const { return _wcsicmp(a.c_str(),b.c_str())<0; }
        };
        std::set<wstring,IgnoreCase> sections,keys;
        std::istringstream file(bytes);
        string section,line;
        unsigned row=0;
        while (std::getline(file,line)) {
            ++row;
            line=Trim(line);
            if (line.empty() || line.front()==';' || line.front()=='#') continue;
            if (line.front()=='[') {
                const auto end=line.find(']');
                Require(end!=line.npos,"Missing ] on INI line "+std::to_string(row));
                section=Trim(line.substr(1,end-1));
                Require(!section.empty() && sections.insert(utf::Wide(section)).second,
                        "Empty or duplicate INI section on line "+std::to_string(row));
                keys.clear();
                continue;
            }
            const auto eq=line.find('=');
            if (section.empty() || eq==line.npos) {
                Show("Skipped INI line "+std::to_string(row)+". Use [Section] and Key=Value.\n");
                continue;
            }
            const auto key=Trim(line.substr(0,eq));
            Require(keys.insert(utf::Wide(key)).second,"Duplicate INI key on line "+std::to_string(row));
            const auto tail=line.substr(eq+1);
            Add(section,key,Trim(tail.substr(0,tail.find_first_of(";#"))),true);
        }
    }

    void Read(const fs::path& file,string bytes) {
        const bool ini=Named(file.extension(),L".ini");
        Require(ini || Named(file.extension(),L".json"),"Select an existing .ini or .json file.");
        const auto name=file.filename();
        Require(!Named(name,L"settings.json") && !Named(name,L"reLink.json") &&
                !Named(name,names::oldManifest) && !Named(name,names::oldState) && !Named(name,L"reLink.state.json"),
                "This filename is reserved by reLink. Choose a different configuration name and update your reader.");
        Require(Displayable(name.u8string(),80) && name.wstring().front()!=L'.' && name.wstring().find(L':')==wstring::npos,
                "Use a plain configuration filename of at most 80 characters.");
        if (bytes.compare(0,3,"\xef\xbb\xbf")==0) bytes.erase(0,3);
        Require(bytes.find('\0')==string::npos,"Save the configuration as UTF-8 without NUL bytes.");
        utf::Wide(bytes);
        if (ini) ReadIni(bytes);
        else try { ReadJson(bytes); }
        catch (const Json::parse_error& error) {
            throw std::runtime_error("Invalid JSON near byte "+std::to_string(error.byte)+". Check quotes, commas, and braces.");
        }
        Require(!items.empty(),"No supported settings found. Check the file format and section names.");
        Show("\nSelect only settings you want players to edit. Values appear after selection.\n");
        for (size_t i=0;i<items.size();++i)
            Show("  "+std::to_string(i+1)+". "+items[i].Name()+" ("+items[i].Suggest()+")\n");
    }
};
