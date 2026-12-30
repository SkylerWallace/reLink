#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include "Names.h"
#include <windows.h>
#include "Json.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <filesystem>
#include <stdexcept>
#include "Controls.h"
#include "AuthorReview.h"
#include "AuthorKeys.h"
#include "ShaderCache.h"
#include "NativeIcons.h"
#include "RegisteredPages.h"
#include "Ini.h"
#include "ManifestDefaults.h"
#include "MenuNames.h"
#include "Libraries.h"
#include "Isolation.h"
#include "Profiles.h"
#include "Vortex.h"
#include "StandaloneDll.h"
#include "Management.h"
#include "AutoArchives.h"
#include "LegacyAdapter.h"
#include "LegacyDiscovery.h"
#include "Blueprints.h"
#include "BlueprintSettings.h"
#include "BlueprintConfig.h"
#include "Settings.h"

namespace settings::mcm {
namespace {
using namespace portable_json;
using Path = std::filesystem::path;

struct File {
    HANDLE handle;
    ~File() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }
};

std::string Bytes(const Path& path, bool optional, int limit) {
    File file{CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                         FILE_FLAG_OPEN_REPARSE_POINT, nullptr)};
    if (optional && file.handle == INVALID_HANDLE_VALUE) {
        auto error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) return {};
    }
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(file.handle, &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)))
        throw std::runtime_error("unsafe document");
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file.handle, &size) || size.QuadPart <= 0 || size.QuadPart > limit)
        throw std::runtime_error("unreadable or oversized document");
    std::string bytes(size.LowPart, '\0');
    DWORD read{};
    if (!ReadFile(file.handle, bytes.data(), size.LowPart, &read, nullptr) || read != size.LowPart)
        throw std::runtime_error("incomplete document");
    return bytes;
}

Json Read(const Path& path, bool optional = false) {
    auto bytes = Bytes(path, optional, 65536);
    if (bytes.empty()) return Json::object();
    // Some Unreal plugin descriptors are UTF-16LE with a BOM.
    if (path.extension()==L".uplugin" && bytes.compare(0,2,"\xff\xfe")==0) {
        if (bytes.size()%2) throw std::runtime_error("incomplete UTF-16 plugin descriptor");
        std::wstring text((bytes.size()-2)/2,L'\0');
        std::memcpy(text.data(),bytes.data()+2,bytes.size()-2);
        return ParseJson(utf::Bytes(text));
    }
    if (bytes.compare(0, 3, "\xef\xbb\xbf") == 0) bytes.erase(0, 3);
    return ParseJson(bytes);
}

PageLayout ReadLayout(const Json& data) {
    if (!data.contains("layout")) return PageLayout::Auto;
    const auto layout=JsonText(data.at("layout"));
    if (layout==L"split") return PageLayout::Split;
    if (layout==L"list") return PageLayout::List;
    if (layout==L"auto") return PageLayout::Auto;
    throw std::runtime_error("invalid settings layout");
}

std::wstring Text(const std::wstring& value, size_t limit) {
    if (value.empty() || value.size() > limit || value[0] == L'$' ||
        std::any_of(value.begin(), value.end(), [](wchar_t c) { return c < 32 || c == L'<'; }))
        throw std::runtime_error("invalid UI text");
    return value;
}

int Number(double value) {
    if (!std::isfinite(value) || std::trunc(value) != value || std::abs(value) > 100000)
        throw std::runtime_error("expected a bounded integer");
    return static_cast<int>(value);
}

// Integral ticks avoid accumulation errors and locale-dependent JSON/INI formatting.
constexpr int64_t scale = 10000;
int64_t Ticks(double value) {
    const double ticks=value*scale;
    if (!std::isfinite(value) || std::abs(value)>100000 || std::abs(ticks-std::round(ticks))>0.000001)
        throw std::runtime_error("number outside supported precision");
    return int64_t(std::round(ticks));
}

std::wstring DisplayNumber(int64_t ticks) {
    const auto magnitude=std::abs(ticks);
    auto result=(ticks<0 ? L"-" : L"")+std::to_wstring(magnitude/scale);
    if (magnitude%scale) {
        result+=L"."+std::to_wstring(scale+magnitude%scale).substr(1);
        while (result.back()==L'0') result.pop_back();
    }
    return result;
}

int IndexOf(Field& field, const Json& value) {
    if (field.command == Command::Order) return Number(JsonNumber(value));
    if (field.type == Control::Toggle) return value.get<bool>() ? 1 : 0;
    if (field.presentation==Presentation::Text) {
        const auto index=field.Stage(JsonText(value));
        if (index<0) throw std::runtime_error("invalid text value");
        return index;
    }
    const auto name = field.type == Control::Slider ? DisplayNumber(Ticks(JsonNumber(value)))
                                                    : Text(JsonText(value), 24);
    const auto found = std::find(field.choices.begin(), field.choices.end(), name);
    if (found == field.choices.end()) throw std::runtime_error("value outside choices");
    return static_cast<int>(found - field.choices.begin());
}

bool ArtworkName(const std::wstring& file) {
    if (file.size()<5 || file.size()>48 || file.compare(file.size()-4,4,L".png") ||
        file.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=file.size()-4)
        return false;
    const auto stem=file.substr(0,file.size()-4);
    return _wcsicmp(stem.c_str(),L"con") && _wcsicmp(stem.c_str(),L"nul") &&
        _wcsicmp(stem.c_str(),L"prn") && _wcsicmp(stem.c_str(),L"aux") &&
        !(stem.size()==4 && stem[3]>=L'0' && stem[3]<=L'9' &&
          (!_wcsnicmp(stem.c_str(),L"com",3) || !_wcsnicmp(stem.c_str(),L"lpt",3)));
}

Field ParseField(const Json& item) {
    Field field;
    field.id = Text(JsonText(item.at("id")), 40);
    field.label = Text(JsonText(item.at("label")), 32);
    field.help = Text(JsonText(item.at("help")), 128);
    const auto type = JsonText(item.at("type"));
    const auto control=utf::Wide(item.value("control", ""));
    if (item.contains("page")) {
        field.page=Text(JsonText(item.at("page")),160);
        size_t start=0;
        for (int depth=1;;++depth) {
            auto end=field.page.find(L'/',start);
            auto segment=field.page.substr(start,end-start);
            if (depth>6 || segment.empty() || segment.size()>32 || segment.front()==L' ' ||
                segment.back()==L' ' || segment==L"." || segment==L"..")
                throw std::runtime_error("invalid settings page path");
            if (end==std::wstring::npos) break;
            start=end+1;
        }
    }
    if (item.contains("group")) field.group=Text(JsonText(item.at("group")),32);
    if (item.contains("preview")) {
        field.preview=Text(JsonText(item.at("preview")),48);
        if (!ArtworkName(field.preview))
            throw std::runtime_error("expected a sibling preview PNG");
    }
    if (type == L"toggle") {
        if (control==L"checkbox") field.presentation=Presentation::Checkbox;
        else if (control==L"switch") field.presentation=Presentation::Switch;
        else if (!control.empty() && control!=L"toggle") throw std::runtime_error("expected boolean control");
        field.type = Control::Toggle;
        field.choices = {L"Off", L"On"};
    } else if (type == L"slider") {
        field.type = Control::Slider;
        if (control==L"number") field.presentation=Presentation::Number;
        else if (!control.empty() && control!=L"slider") throw std::runtime_error("expected numeric control");
        const auto low=Ticks(JsonNumber(item.at("min")));
        const auto high=Ticks(JsonNumber(item.at("max")));
        const auto step=Ticks(JsonNumber(item.at("step")));
        field.decimal=(low%scale || step%scale);
        const int limit=control.empty() && !field.decimal ? 10 : 1000;
        if (step<=0 || high<=low || (high-low)%step)
            throw std::runtime_error("Use min below max and a positive step that divides the range exactly.");
        const auto intervals=(high-low)/step;
        if (intervals>limit) {
            const auto hint=limit==10 && intervals<=1000 ?
                "Add \"control\": \"slider\" or \"control\": \"number\" for up to 1000 intervals." :
                "Increase step or reduce the range to at most 1000 intervals with an explicit control.";
            throw std::runtime_error(std::to_string(intervals)+" intervals exceed the limit of "+
                                     std::to_string(limit)+". "+hint);
        }
        for (auto tick=low;tick<=high;tick+=step) field.choices.push_back(DisplayNumber(tick));
    } else if (type==L"dropdown" && control==L"text") {
        if (item.contains("choices")) throw std::runtime_error("text cannot have choices");
        field.type=Control::Dropdown;
        field.presentation=Presentation::Text;
    } else if (type == L"dropdown") {
        field.type = Control::Dropdown;
        if (control==L"radio") field.presentation=Presentation::Radio;
        else if (control==L"search") field.presentation=Presentation::Search;
        else if (!control.empty() && control!=L"dropdown") throw std::runtime_error("expected choice control");
        const auto& choices = AsArray(item.at("choices"));
        if (choices.size() < 2 || choices.size() > (control==L"radio" ? 6u : 128u))
            throw std::runtime_error("choice count");
        for (auto value : choices) {
            auto choice = Text(JsonText(value), 24);
            if (std::find(field.choices.begin(), field.choices.end(), choice) != field.choices.end())
                throw std::runtime_error("duplicate choice");
            field.choices.push_back(choice);
        }
    } else throw std::runtime_error("unknown control");
    field.saved = field.initial = IndexOf(field, item.at("default"));
    return field;
}

// Publish only a fully written file. An interrupted write never truncates
// the previous settings. Never follow a pre-existing temporary file.
bool Write(const Path& path, const std::string& bytes) {
    const auto suffix = L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    auto temp = path.wstring() + suffix;
    // Deep portable profiles may fit the state file but not its suffix.
    // Keep the exclusive temporary file on the same volume for atomic rename.
    if (temp.size() >= MAX_PATH) temp = (path.parent_path() / (L"rf" + suffix)).wstring();
    bool complete = false;
    {
        File file{CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr)};
        if (file.handle == INVALID_HANDLE_VALUE) return false;
        DWORD n{};
        complete = WriteFile(file.handle, bytes.data(), static_cast<DWORD>(bytes.size()), &n, nullptr) &&
                   n == bytes.size() && FlushFileBuffers(file.handle);
    }
    if (complete && MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
    DeleteFileW(temp.c_str());
    return false;
}

std::wstring Identifier(const std::wstring& value) {
    auto id = Text(value, 64);
    for (auto& c : id) {
        if (c >= L'A' && c <= L'Z') c += L'a' - L'A';
        if (!(c >= L'a' && c <= L'z') && !(c >= L'0' && c <= L'9') && c != L'_' && c != L'-' && c != L'.')
            throw std::runtime_error("invalid mod ID");
    }
    if (id.front() == L'.') throw std::runtime_error("invalid mod ID");
    return id;
}

bool Same(const std::wstring& a, const std::wstring& b) {
    return !_wcsicmp(a.c_str(), b.c_str());
}

void ParseBinding(Field& f, const Json& item, bool legacy) {
    auto& b = f.binding;
    b.file = L"values.json";
    b.key = f.id;
    if (legacy) return;
    if (item.contains("variants")) throw std::runtime_error("variants require a mount provider");
    const auto apply = utf::Wide(item.value("apply", "restart"));
    if (apply == L"live") f.apply = Apply::Live;
    else if (apply == L"restart") f.apply = Apply::Restart;
    else throw std::runtime_error("unknown apply policy");
    if (!item.contains("binding")) return;
    b.explicitFile = true;
    const auto& target = AsObject(item.at("binding"));
    const auto format = JsonText(target.at("format"));
    b.ini = format == L"ini";
    if (!b.ini && format != L"json") throw std::runtime_error("unsupported binding");
    b.file = Text(JsonText(target.at("file")), 80);
    const Path file(b.file);
    if (b.file.front() == L'.' || b.file.find_first_of(L"/\\:*?\"<>|") != std::wstring::npos ||
        !Same(file.extension().wstring(), b.ini ? L".ini" : L".json"))
        throw std::runtime_error("Use a sibling .ini or .json filename without a path.");
    if (Same(b.file,names::oldState) || Same(b.file,names::oldManifest) ||
        Same(b.file, L"reLink.state.json") || Same(b.file, L"settings.json") || Same(b.file, L"reLink.json"))
        throw std::runtime_error(utf::Bytes(b.file)+" is reserved by reLink. Use another sibling filename "
                                 "such as config.json and point your mod reader at the same file.");
    // A Windows device name can have a normal-looking extension.
    const auto stem = b.file.substr(0, b.file.find_first_of(L". "));
    if (stem.empty() || Same(stem,L"con") || Same(stem,L"prn") || Same(stem,L"nul") ||
        Same(stem,L"aux") || (stem.size() == 4 && stem[3] >= L'0' && stem[3] <= L'9' && (Same(stem.substr(0,3),L"com") ||
                                                  Same(stem.substr(0,3),L"lpt"))))
        throw std::runtime_error("invalid configuration name");
    b.key = Text(JsonText(target.at("key")), 80);
    if (b.ini || target.contains("section")) b.section = Text(JsonText(target.at("section")), 80);
    if (b.ini) {
        for (const auto* name : {&b.section, &b.key})
            if (name->find_first_of(L"[];#=") != std::wstring::npos ||
                name->front() == L' ' || name->back() == L' ')
                throw std::runtime_error("invalid INI name");
        for (const auto& choice : f.choices)
            if (!choice.empty() && (choice.find_first_of(L";#") != std::wstring::npos || choice.front() == L' ' ||
                choice.back() == L' ')) throw std::runtime_error("ambiguous INI choice");
    }
}

// One document per page preserves atomic Restore All and prevents split saves.
void CheckMapping(const Field& f, const Field& previous) {
    const auto& a = f.binding;
    const auto& b = previous.binding;
    if (a.file != b.file) throw std::runtime_error("use one config file per mod");
    const bool duplicate = a.ini ? Same(a.section, b.section) && Same(a.key, b.key)
        : (a.section == b.section && a.key == b.key) ||
          (a.section.empty() && a.key == b.section) || (b.section.empty() && b.key == a.section);
    if (f.id == previous.id || duplicate) throw std::runtime_error("duplicate setting or binding");
}

struct Document {
    Json json = Json::object();
    Ini ini{L""};
    bool bom{}, custom{};

    Json& Section(const Binding& b) {
        if (b.section.empty()) return json;
        const auto key = utf::Bytes(b.section);
        if (!json.contains(key)) json[key] = Json::object();
        return AsObject(json.at(key));
    }

    // Add context for the checker without reading the config a second time.
    static void DescribeTarget(AuthorReview& review, const Field& f) {
        const auto& b=f.binding;
        review.section="configuration "+utf::Bytes(b.file)+" / "+utf::Bytes(f.id)+" -> "+
            (b.section.empty() ? "" : "["+utf::Bytes(b.section)+"] ")+utf::Bytes(b.key);
        if (f.type==Control::Slider)
            review.section+=" (expected "+utf::Bytes(f.choices.front())+" to "+utf::Bytes(f.choices.back())+")";
        else if (f.type==Control::Toggle)
            review.section+=b.ini ? " (expected true, false, 1, or 0)" : " (expected true or false)";
        else if (f.presentation!=Presentation::Text)
            review.section+=" (expected one of the declared choices)";
    }

    void Load(Mod& mod, AuthorReview* offline) {
        const auto& first = mod.fields.front().binding;
        const auto legacy = Path(mod.dataFolder) / first.file;
        custom = std::any_of(mod.fields.begin(), mod.fields.end(), [](auto& f) { return f.binding.explicitFile; });
        mod.valuesPath = (offline || custom ? legacy : ValuesFile(GameBin(), mod.id, false)).wstring();
        auto bytes = Bytes(offline ? legacy : ReadPath(mod.valuesPath, legacy), true, 65536);
        // A shipped config is a seed only. All subsequent edits stay with the player.
        if (bytes.empty() && mod.dataFolder != mod.folder)
            bytes = Bytes(Path(mod.folder) / first.file, true, 65536);
        bom = bytes.compare(0, 3, "\xef\xbb\xbf") == 0;
        if (bom) bytes.erase(0, 3);
        if (!bytes.empty()) {
            if (bytes.find('\0') != std::string::npos) throw std::runtime_error("unexpected NUL in configuration");
            if (first.ini) ini = Ini(utf::Wide(bytes));
            else json = ParseJson(bytes);
        }
        for (auto& f : mod.fields) {
            const auto& b = f.binding;
            using State=AuthorReview::BindingState;
            if (offline) DescribeTarget(*offline,f);
            auto state=State::Present;
            if (b.ini) {
                Ini::Location at{};
                f.saved=ini.Read(f,offline ? &at : nullptr);
                if (offline && !at.found) state=at.section ? State::NewKey : State::NewSection;
            } else if (offline && !b.section.empty() && !json.contains(utf::Bytes(b.section))) {
                // Section() would otherwise create an absent object for later fields.
                state=State::NewSection;
            } else {
                auto& section = Section(b);
                const auto key = utf::Bytes(b.key);
                if (section.contains(key)) f.saved = IndexOf(f, section.at(key));
                else state=State::NewKey;
            }
            if (offline) offline->bindings.push_back(bytes.empty() && !bom ? State::NewFile : state);
        }
    }

    bool Store(const Mod& mod, const Field* selected, const std::wstring& scope) {
        for (const auto& f : mod.fields) {
            if (f.command != Command::None) continue;
            if (!f.Within(scope)) continue;
            if (selected && !Same(f.binding.file, L"values.json") && f.id != selected->id) continue;
            const auto& b = f.binding;
            if (b.ini) { ini.Set(f); continue; }
            auto& section = Section(b);
            if (f.type == Control::Toggle)
                section[utf::Bytes(b.key)] = f.saved != 0;
            else if (f.type == Control::Slider)
                section[utf::Bytes(b.key)] = f.Numeric(f.saved);
            else section[utf::Bytes(b.key)] = utf::Bytes(f.choices[f.saved]);
        }
        const auto& first = mod.fields.front().binding;
        std::string bytes = bom ? "\xef\xbb\xbf" : "";
        bytes += first.ini ? utf::Bytes(ini.Text()) : json.dump();
        const auto output = custom ? DataFolder(GameBin(), mod.folder, mod.id, true) / first.file
                                   : ValuesFile(GameBin(), mod.id, true);
        return output == mod.valuesPath && WriteConfig(output, bytes);
    }
};

// Accept only one child below Patches. A rule can never select an
// arbitrary path, executable, or the contents of a sibling package.
ArchivePatch ParsePatch(const Json& rule) {
    ArchivePatch patch;
    patch.id = Identifier(JsonText(rule.at("id")));
    auto path = Text(JsonText(rule.at("path")), 72);
    if (path.compare(0, 8, L"Patches/") != 0) throw std::runtime_error("invalid patch root");
    patch.folder = path.substr(8);
    Identifier(patch.folder);
    if (patch.folder.back() == L'.') throw std::runtime_error("invalid patch folder");
    auto refs = [&](const wchar_t* key, auto& list) {
        for (const auto& item : AsArray(rule.at(utf::Bytes(key)))) {
            auto id = Identifier(JsonText(item));
            if (list.size() >= 32 || std::find(list.begin(), list.end(), id) != list.end())
                throw std::runtime_error("invalid patch reference");
            list.push_back(id);
        }
    };
    refs(L"requires", patch.requiresIds);
    if (patch.requiresIds.empty()) throw std::runtime_error("missing patch targets");
    if (rule.contains("supersedes")) refs(L"supersedes", patch.supersedes);
    if (rule.contains("versions")) for (const auto& item : AsObject(rule.at("versions")).items()) {
        auto id = Identifier(utf::Wide(item.key()));
        if (std::find(patch.requiresIds.begin(), patch.requiresIds.end(), id) == patch.requiresIds.end())
            throw std::runtime_error("version without target");
        patch.versions.emplace_back(id, Text(JsonText(item.value()), 64));
    }
    return patch;
}

Path ManagementFile(const Mod& mod, bool create) {
    if (!mod.manager.reunion.empty())
        return AdapterStateFile(GameBin(),Path(mod.folder)/L"FF7RML.uplugin",mod.id,create);
    if (!mod.manager.adapterFile.empty())
        return AdapterStateFile(GameBin(),Path(mod.folder)/mod.manager.adapterFile,mod.id,create);
    const auto& set = mod.manager.automatic;
    return set.Present() ? ArchiveStateFile(GameBin(), set.root, mod.id, create)
                         : StateFile(GameBin(), mod.folder, mod.id, create, mod.manager.type == Package::Native);
}

void AddManagementFields(Mod& mod, const Json& setup, bool offline=false);

void ManagementFields(Mod& mod, const Json& data, AuthorReview* offline) {
    if (!data.contains("management")) return;
    auto& m = mod.manager;
    const auto& setup = AsObject(data.at("management"));
    const auto kind = JsonText(setup.at("type"));
    if (kind != L"blueprint" && setup.contains("settingsFunction"))
        throw std::runtime_error("settingsFunction requires a Blueprint actor");
    if (!offline && kind != L"blueprint" && !DedicatedPackage(GameBin(), mod.folder) &&
        !(kind == L"native" && NativeEndPackage(GameBin(), mod.folder)))
        throw std::runtime_error("unsupported package location for this loader");
    if (kind == L"native") m.type = Package::Native;
    else if (kind == L"archive") m.type = Package::Archive;
    else if (kind == L"legacyParty") {
        if (offline || !names::Mods(GameBin(),Path(mod.folder).parent_path()) ||
            mod.id!=L"reframework.party" || setup.size()!=1)
            throw std::runtime_error("invalid legacy party group");
        m.type=Package::Blueprint;
        m.actor=L"BP_ModToolsAPISingleton";
        m.legacyParty=true;
        m.followWorld=true;
    }
    else if (kind == L"blueprint") {
        m.type=Package::Blueprint;
        m.actor=Text(JsonText(setup.at("actor")),64);
        if (setup.contains("settingsFunction")) m.settingsFunction=setup.at("settingsFunction").get<bool>();
        if (m.settingsFunction && !blueprint::ValidInputs(mod.fields))
            throw std::runtime_error("expected distinct Blueprint input names");
        m.followWorld=setup.value("followWorld", false);
        if (setup.contains("callbacks")) for (const auto& value : AsArray(setup.at("callbacks"))) {
            if (!blueprint::Add(m.events,Text(JsonText(value),32)))
                throw std::runtime_error("unknown or duplicate Blueprint callback");
        }
        const Path folder(mod.folder);
        if (offline) {
            if (!BlueprintName(m.actor) || (offline->package && !BlueprintName(folder.filename().wstring())))
                throw std::runtime_error("invalid Blueprint actor or plugin name");
            if (setup.contains("provider") && !BlueprintName(JsonText(setup.at("provider")).c_str()))
                throw std::runtime_error("invalid Blueprint provider name");
        } else if (!BlueprintEntry(folder,m.actor)) throw std::runtime_error("invalid Blueprint actor or root");
        const bool templateOnly=offline && !offline->package;
        const auto descriptorFile=folder/(folder.filename().wstring()+L".uplugin");
        if (offline && offline->package && !std::filesystem::exists(descriptorFile))
            throw std::runtime_error("Expected "+descriptorFile.filename().u8string()+
                " beside reLink.json. Match the descriptor name to the plugin folder.");
        const auto descriptor=templateOnly ? Json::object() : Read(descriptorFile);
        if (descriptor.contains("Modules")) throw std::runtime_error("expected a content plugin");
        if (descriptor.contains("Plugins")) for (const auto& entry : AsArray(descriptor.at("Plugins"))) {
            const auto& dep=AsObject(entry);
            if (!dep.value("Enabled", true)) continue;
            if (!m.provider.empty()) throw std::runtime_error("multiple Blueprint providers");
            m.provider=Text(JsonText(dep.at("Name")),64);
        }
        if (!templateOnly && utf::Wide(setup.value("provider", ""))!=m.provider)
            throw std::runtime_error("declare the Blueprint provider explicitly");
    }
    else throw std::runtime_error("unknown package type");
    if (setup.contains("contributions")) {
        for (const auto& value : AsArray(setup.at("contributions"))) {
            const auto& item = AsObject(value);
            Contribution entry{Identifier(JsonText(item.at("id"))), Identifier(JsonText(item.at("kind"))),
                Text(JsonText(item.at("label")), 28), Text(JsonText(item.at("reference")), 192)};
            if (entry.kind != L"ui" && entry.kind != L"party" && entry.kind != L"equipment" &&
                entry.kind != L"appearance" && entry.kind != L"ability" && entry.kind != L"dataobject" &&
                entry.kind != L"blueprint") throw std::runtime_error("unknown contribution kind");
            for (const auto& old : m.contributions)
                if (old.id == entry.id) throw std::runtime_error("duplicate contribution identity");
            if (m.contributions.size() == maxSettings) throw std::runtime_error("too many contributions");
            m.contributions.push_back(std::move(entry));
        }
    }
    if (setup.contains("autoStart") && m.type == Package::Archive)
        throw std::runtime_error("autoStart requires a native or Blueprint plugin");
    const bool automatic = setup.value("autoStart", true);
    m.automaticStartup = !offline && automatic && m.type != Package::Archive;
    if (setup.contains("binary")) {
        const auto adapter = utf::Wide(setup.value("adapter", ""));
        if (m.type != Package::Native || (adapter != L"dualMode" && adapter != L"loadLibrary") ||
            utf::Wide(setup.value("phase", "")) != L"preMount" || setup.value("hot", false))
            throw std::runtime_error("binary requires a startup-only preMount dualMode or loadLibrary plugin");
        const auto raw=JsonText(setup.at("binary"));
        const std::wstring file(raw.c_str(),raw.size());
        auto stem=Path(file).stem().wstring();
        if (file.size()>68 || file.size()<5 || _wcsicmp(file.c_str()+file.size()-4,L".dll") ||
            file.find_first_not_of(L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-.",0)!=std::wstring::npos ||
            file.front()==L'.' || file.find(L"..")!=std::wstring::npos || stem.empty() ||
            stem.find(L'.')!=std::wstring::npos || !_wcsicmp(stem.c_str(),L"CON") ||
            !_wcsicmp(stem.c_str(),L"AUX") || !_wcsicmp(stem.c_str(),L"NUL") || !_wcsicmp(stem.c_str(),L"PRN") ||
            (stem.size()==4 && stem[3]>=L'0' && stem[3]<=L'9' &&
             (!_wcsnicmp(stem.c_str(),L"COM",3) || !_wcsnicmp(stem.c_str(),L"LPT",3))))
            throw std::runtime_error("expected a plain DLL filename");
        if (adapter == L"loadLibrary") m.loadBinary = file;
        else m.dualBinary = file;
    } else if (setup.contains("adapter")) {
        if (m.type != Package::Native || JsonText(setup.at("adapter")) != L"initializeASI" ||
            setup.contains("phase") || setup.value("hot", false))
            throw std::runtime_error("unsupported adapter or phase");
        m.initializeAsi = true;
    }
    if (setup.contains("patches")) {
        if (m.type != Package::Archive) throw std::runtime_error("expected patch archive");
        for (const auto& item : AsArray(setup.at("patches"))) {
            if (m.patches.size() >= 32) throw std::runtime_error("too many patches");
            m.patches.push_back(ParsePatch(AsObject(item)));
        }
    }
    if (setup.contains("phase")) {
        if (m.type != Package::Native) throw std::runtime_error("phase requires a native plugin");
        const auto phase = JsonText(setup.at("phase"));
        if (phase == L"preMount") m.phase = RF_PRE_MOUNT;
        else if (phase == L"postMount") m.phase = RF_POST_MOUNT;
        else if (phase == L"gameReady") m.phase = RF_GAME_READY;
        else if (phase == L"uiReady") m.phase = RF_UI_READY;
        else throw std::runtime_error("unknown startup phase");
    }
    m.preserveName = setup.value("preserveName", false);
    if (m.preserveName && m.type != Package::Archive) throw std::runtime_error("expected archive");
    m.hot = setup.value("hot", false);
    // A request for live activation cannot override an elapsed boot phase.
    if (m.phase <= RF_POST_MOUNT) m.hot = false;
    if (m.hot && m.type != Package::Native) throw std::runtime_error("archive hot loading unsupported");
    auto ids = [&](const wchar_t* name, std::vector<std::wstring>& list) {
        if (!setup.contains(utf::Bytes(name))) return;
        for (const auto& item : AsArray(setup.at(utf::Bytes(name)))) {
            auto id = Identifier(JsonText(item));
            if (id == mod.id || list.size() == 128 || std::find(list.begin(), list.end(), id) != list.end())
                throw std::runtime_error("invalid package reference");
            list.push_back(id);
        }
    };
    ids(L"requires", m.requiresIds);
    ids(L"conflicts", m.conflicts);
    if (setup.contains("versions")) for (const auto& item : AsObject(setup.at("versions")).items()) {
        const auto id = Identifier(utf::Wide(item.key()));
        if (std::find(m.requiresIds.begin(), m.requiresIds.end(), id) == m.requiresIds.end() ||
            std::any_of(m.requiredVersions.begin(), m.requiredVersions.end(),
                [&](const auto& pair) { return pair.first == id; }))
            throw std::runtime_error("expected one version per required mod");
        m.requiredVersions.emplace_back(id, Text(JsonText(item.value()), 24));
    }
    if (setup.contains("standaloneSha256")) {
        m.standaloneSha256 = JsonText(setup.at("standaloneSha256"));
        if (m.dualBinary.empty() || !automatic || !mod.fields.empty() ||
            m.standaloneSha256.size()!=64 ||
            m.standaloneSha256.find_first_not_of(L"0123456789abcdef")!=std::wstring::npos ||
            (!offline && !NativeEndPackage(GameBin(),mod.folder)))
            throw std::runtime_error("standaloneSha256 requires a dualMode End/Mods package and a lowercase SHA-256");
        if (!offline) {
            const auto sibling = GameBin() / m.dualBinary;
            const Path disabled=sibling.wstring()+L".disabled";
            m.standalone = GetModuleHandleW(sibling.c_str()) ||
                GetFileAttributesW(disabled.c_str())!=INVALID_FILE_ATTRIBUTES || GetLastError()!=ERROR_FILE_NOT_FOUND ||
                GetFileAttributesW(sibling.c_str())!=INVALID_FILE_ATTRIBUTES || GetLastError()!=ERROR_FILE_NOT_FOUND;
            if (m.standalone) {
                // The executable owns startup, independently of any saved profile.
                const auto nested = Path(mod.folder) / m.dualBinary;
                const bool duplicate = GetFileAttributesW(nested.c_str())!=INVALID_FILE_ATTRIBUTES ||
                                       GetLastError()!=ERROR_FILE_NOT_FOUND;
                mod.readOnly = true;
                mod.description = duplicate ? L"Two copies found. Install only one version and restart." :
                    L"Standalone settings unavailable. Verify the installed version and restart.";
                mod.fields = {{L"", L"Startup", mod.description, Control::Dropdown, {L"Standalone"}}};
                return;
            }
        }
    }
    AddManagementFields(mod, setup, offline!=nullptr);
}

void AddManagementFields(Mod& mod, const Json& setup, bool offline) {
    auto& m = mod.manager;
    m.first = mod.fields.size();
    const auto profiles = offline ? Profiles{} : ActiveProfiles(GameBin());
    if (!offline) mod.profilePath = (profiles.home / L"Profiles" / profiles.current).wstring();
    const auto state = offline || !m.reunion.empty() ? Json::object() : Read(ManagementFile(mod, false), true);
    if (state.size() && JsonText(state.at("id")) != mod.id) throw std::runtime_error("state ID mismatch");
    if (state.contains("sha256")) m.digest = JsonText(state.at("sha256"));
    auto add = [&](Field field, Command command, int fallback) {
        for (const auto& prior : mod.fields)
            if (prior.id == field.id) throw std::runtime_error("reserved management key");
        field.command = command;
        if (command==Command::Enabled) field.presentation=Presentation::Switch;
        field.apply = command == Command::Enabled && m.hot ? Apply::Live : Apply::Restart;
        field.saved = field.initial = fallback;
        if (state.contains(utf::Bytes(field.id))) field.saved = IndexOf(field, state.at(utf::Bytes(field.id)));
        if (!field.Contains(field.saved) || !field.Contains(fallback)) throw std::runtime_error("invalid state");
        mod.fields.push_back(std::move(field));
    };
    // An installed update replaces the previous build. Keep the player's
    // choice, and snapshot today's bytes for the locked check at activation.
    if (m.automaticStartup)
        m.digest = m.type == Package::Blueprint ? BlueprintDigest(mod) : Digest(NativeBinary(mod));
    else if (!m.adapterHash.empty())
        m.digest = m.adapterHash;
    const bool installed = (m.automaticStartup || !m.adapterHash.empty()) && !m.digest.empty();
    add({L"@enabled", L"Enabled", m.automatic.loose ? L"Load this archive on the next launch. The installed files stay in place." : L"", Control::Toggle, {L"Off",L"On"}}, Command::Enabled,
        !m.reunion.empty() || ((installed || m.type == Package::Archive) && profiles.current == L"Default") ? 1 : 0);
    // Persist the priority for old installations and the deployment host.
    // Only the global editor exposes it, as a position in the resolved plan.
    add({L"@order", L"Load Order", L"", Control::Slider, {}}, Command::Order, Number(setup.contains("order") ? JsonNumber(setup.at("order")) : 5));
    if (setup.contains("variants")) {
        if (m.type != Package::Archive) throw std::runtime_error("expected archive variants");
        Field variants{L"@variant", L"Variant", L"Choose one archive set.", Control::Dropdown};
        for (const auto& item : AsArray(setup.at("variants"))) {
            auto id = Identifier(JsonText(item));
            if (id.size() > 24 || id.find(L'.') != std::wstring::npos ||
                std::find(variants.choices.begin(), variants.choices.end(), id) != variants.choices.end())
                throw std::runtime_error("invalid variant");
            variants.choices.push_back(id);
        }
        if (variants.choices.size() < 2 || variants.choices.size() > 6) throw std::runtime_error("variant count");
        add(std::move(variants), Command::Variant, 0);
    }
}

void ReadMetadata(Mod& mod, const Json& data) {
    if (data.contains("name")) mod.name = Text(JsonText(data.at("name")), 28);
    if (data.contains("description")) mod.description = Text(JsonText(data.at("description")), 128);
    if (data.contains("version")) mod.version = Text(JsonText(data.at("version")), 24);
    if (data.contains("author")) mod.author = Text(JsonText(data.at("author")), 40);
    if (data.contains("icon")) {
        const auto value=JsonText(data.at("icon"));
        mod.icon=Text(value,std::wstring_view(value.c_str(),value.size()).substr(0,7)==L"native:" ? 64 : 32);
    }
}

void CheckMetadataKeys(const Json& data) {
    for (const auto& entry : data.items()) {
        const auto key = utf::Wide(entry.key());
        if (key != L"name" && key != L"description" && key != L"version" &&
            key != L"author" && key != L"icon") throw std::runtime_error("unsupported archive metadata");
    }
}

// A bad optional sidecar must never remove an archive or forget a disabled
// choice. Reject partial overrides and keep its generated identity and paths.
void ArchiveMetadata(Mod& mod) {
    auto file = names::Sidecar(mod.manager.automatic.pak);
    try {
        const auto data = Read(file, true);
        if (!data.size()) return;
        CheckMetadataKeys(data);
        Mod updated;
        updated.name = mod.name;
        updated.description = mod.description;
        updated.icon = mod.icon;
        ReadMetadata(updated, data);
        if (data.contains("name")) mod.menuName.clear();
        mod.name.swap(updated.name);
        mod.description.swap(updated.description);
        mod.icon.swap(updated.icon);
        mod.author.swap(updated.author);
        mod.version.swap(updated.version);
        Trace("MCM archive metadata id=%ls", mod.id.c_str());
    } catch (...) { Trace("MCM ignored archive metadata id=%ls", mod.id.c_str()); }
}

Mod ParseManifest(const Path& manifest, Document& document, AuthorReview* offline, Json data) {
    if (manifest.filename() == embeddedClient) {
        // Only a self-describing dual-mode loader can use this path. It cannot
        // redirect activation to a sibling binary or bind local settings files.
        const auto& setup = AsObject(data.at("management"));
        if (data.contains("settings") || JsonText(setup.at("type")) != L"native" ||
            JsonText(setup.at("adapter")) != L"dualMode" || JsonText(setup.at("binary")) != embeddedClient)
            throw std::runtime_error("invalid embedded client manifest");
    }
    const auto folder = manifest.parent_path();
    const bool legacy = manifest.filename() == L"settings.json";
    if (offline) author::CheckKeys(data,legacy,offline->section);
    if (legacy ? JsonNumber(data.at("schema")) != 1 : data.contains("schema") && JsonNumber(data.at("schema")) != 2)
        throw std::runtime_error("unsupported schema");
    Mod next;
    next.manifest = manifest.filename().wstring();
    next.folder = folder.wstring();
    next.id = Identifier(JsonText(data.at("id")));
    next.dataFolder = offline ? next.folder : DataFolder(GameBin(), folder, next.id, false).wstring();
    if (!legacy) manifest::Expand(data, offline ? &offline->section : nullptr);
    if (offline) offline->section="metadata";
    ReadMetadata(next, data);
    if (next.name.empty() || next.description.empty()) throw std::runtime_error("missing metadata");
    // The only artwork source is a fixed sibling file. Never interpret paths or URLs.
    next.banner = data.value("banner", false);
    next.layout=ReadLayout(data);
    const bool managed = !legacy && data.contains("management");
    const auto empty = Json::array();
    const auto& fields = data.contains("settings") ? AsArray(data.at("settings")) : empty;
    if ((!managed && !fields.size()) || fields.size() > maxSettings) throw std::runtime_error("invalid field count");
    for (const auto& item : fields) {
        if (offline) offline->section="settings[" + std::to_string(next.fields.size()) + "]";
        const auto& spec = AsObject(item);
        if (offline && spec.contains("id")) offline->section+=" "+utf::Bytes(JsonText(spec.at("id")));
        auto field = ParseField(spec);
        ParseBinding(field, spec, legacy);
        if (spec.contains("visibleWhen")) {
            const auto& condition=AsObject(spec.at("visibleWhen"));
            if (condition.size()!=1) throw std::runtime_error("expected one visibility condition");
            for (const auto& entry : condition.items()) {
                for (auto& parent:next.fields) {
                    if (parent.id!=utf::Wide(entry.key()) || parent.presentation==Presentation::Text) continue;
                    field.parent=int(&parent-next.fields.data());
                    field.required=IndexOf(parent,entry.value());
                }
            }
            if (field.parent<0) throw std::runtime_error("visibleWhen needs an earlier fixed setting");
        }
        for (const auto& previous : next.fields) CheckMapping(field, previous);
        next.live |= field.apply == Apply::Live;
        next.restart |= field.apply == Apply::Restart;
        next.fields.push_back(std::move(field));
    }
    if (offline) offline->section="capabilities";
    if (!legacy && data.contains("capabilities")) {
        bool live = false, restart = false;
        for (const auto& cap : AsArray(data.at("capabilities"))) {
            if (JsonText(cap) == L"live") live = true;
            else if (JsonText(cap) == L"restart") restart = true;
            else throw std::runtime_error("unknown capability");
        }
        if (live != next.live || restart != next.restart)
            throw std::runtime_error("capabilities disagree with settings");
    }
    if (!next.fields.empty()) {
        if (offline) offline->section="configuration " + utf::Bytes(next.fields.front().binding.file);
        document.Load(next, offline);
    }
    if (offline) offline->section="management";
    if (managed) ManagementFields(next, data, offline);
    if (data.contains("shaderCache")) {
        if (offline) offline->section="shaderCache";
        auto& m=next.manager;
        const auto& request=AsObject(data.at("shaderCache"));
        if (!managed || m.type!=Package::Native || m.phase!=RF_PRE_MOUNT ||
            request.size()!=1 || !request.contains("revision"))
            throw std::runtime_error("shaderCache requires a preMount native plugin and only a revision");
        m.shaderRevision=JsonText(request.at("revision"));
        if (!shader_cache::ValidRevision(m.shaderRevision))
            throw std::runtime_error("expected a shader cache revision token");
    }
    if (next.fields.size() > maxSettings) throw std::runtime_error("too many rows");
    return next;
}

Mod LoadFrom(const Path& manifest, Document& document, AuthorReview* offline=nullptr) {
    return ParseManifest(manifest,document,offline,manifest.filename()==embeddedClient ?
                         ParseJson(EmbeddedManifest(manifest)) : Read(manifest));
}

// No manifest and no state fallback in the source folder. Only the
// selected profile may approve this exact module at this exact path.
Mod Adapted(const legacy::Adapter& adapter) {
    const auto& rule = adapter.rule;
    Mod mod;
    mod.id = L"legacy." + rule.id;
    mod.folder = adapter.binary.parent_path().wstring();
    mod.name = rule.name;
    mod.version = rule.version;
    mod.description = L"Legacy InitializeASI. Runs at startup until game exit. Disable to skip on next launch.";
    mod.manager.type = Package::Native;
    mod.manager.initializeAsi = true;
    mod.manager.adapterFile = adapter.binary.filename().wstring();
    mod.manager.adapterHash = rule.sha256;
    AddManagementFields(mod,Json::object());
    return mod;
}

bool RefreshAdapter(const Mod& before, Mod& current, legacy::AdapterScan mode) {
    bool matched{};
    for (const auto& adapter : legacy::Adapters(GameBin(),nullptr,nullptr,mode)) {
        if (L"legacy." + adapter.rule.id != before.id) continue;
        if (matched || adapter.binary != Path(before.folder)/before.manager.adapterFile ||
            adapter.rule.sha256 != before.manager.adapterHash) return false;
        current = Adapted(adapter);
        matched = true;
    }
    return matched;
}

// Per-client choices live in the profile. Keep the whole installed group
// in the ownership and compatibility checks, even for disabled clients.
Path ClientFile(const std::wstring& plugin,bool create) {
    const auto bin=GameBin();
    auto descriptor=bin.parent_path().parent_path()/L"Mods"/plugin/(plugin+L".uplugin");
    return AdapterStateFile(bin,descriptor,L"reunion",create);
}

ClientStartup ClientChoice(const std::wstring& plugin) {
    const auto file=ClientFile(plugin,false);
    bool enabled=true;
    if (!names::Missing(file)) {
        const auto state=Read(file);
        if (JsonText(state.at("plugin"))!=plugin || !state.at("enabled").is_boolean())
            throw std::runtime_error("invalid client state");
        enabled=state.at("enabled").get<bool>();
    }
    return {file.wstring(),enabled,enabled};
}

// Original Reunion, unlike the independent provider, starts its own
// actors. Reuse the profile switch but gate the content at mount time.
bool OriginalClientMount(const Vortex& vortex) {
    return vortex.complete && CanControlPluginArchive(OriginalLeidArchive(),vortex) &&
           OriginalLeidPair(vortex);
}

Mod ReunionGroup(const ReunionPlan& plan) {
    Mod mod;
    mod.id=L"reframework.reunion";
    mod.internal=true;
    mod.folder=(GameBin().parent_path().parent_path()/L"Mods/FF7RML").wstring();
    mod.name=L"Blueprint Compatibility";
    mod.description=L"Verified Blueprint clients start automatically.";
    auto& m=mod.manager;
    m.type=Package::Blueprint;
    m.legacyParty=true;
    m.followWorld=true;
    m.reunion=plan.clients;
    for (const auto& client:m.reunion) {
        const auto& plugin=client.plugin;
        if (!ClientChoice(plugin).saved) m.disabledClients.insert(plugin);
    }
    m.actor=m.reunion.front().actor;
    m.adapterHash=plan.digest;
    AddManagementFields(mod,Json::object());
    return mod;
}

Mod Inventory(const Path& file) {
    const bool pack = Same(file.extension().wstring(), L".pak");
    Mod mod;
    mod.readOnly = true;
    mod.name = Text(file.stem().wstring(), 255);
    mod.id = (pack ? L"@pak/" : L"@plugin/") + mod.name;
    mod.fileStem = mod.name;
    mod.name = labels::Fit(mod.fileStem);
    mod.description = pack ? L"Detected in ~mods. The game controls loading."
                           : L"Detected in End/Mods. The installed loader controls loading.";
    mod.fields.push_back({L"", L"Package type", mod.description, Control::Dropdown,
                          {pack ? L"PAK archive" : L"Unreal plugin"}});
    if (!pack) {
        try {
            auto plugin=Read(file);
            auto label=utf::Wide(plugin.value("FriendlyName", ""));
            if (!label.empty() && label.size()<=28) mod.name=Text(label,28);
            bool needsReunion=false, needsCommands=false;
            if (plugin.contains("Plugins")) for (const auto& v : AsArray(plugin.at("Plugins"))) {
                const auto& entry=AsObject(v);
                if (!entry.value("Enabled", true)) continue;
                auto name=JsonText(entry.at("Name"));
                if (Same(name.c_str(),L"FF7RML")) needsReunion=true;
                if (Same(name.c_str(),L"FF7RModToolsAPI")) needsCommands=true;
            }
            if (needsReunion || needsCommands) {
                mod.description=L"Reunion Blueprint client. Unrecognized builds stay under the original loader.";
                mod.fields.front().choices.front()=L"Reunion client";
                mod.fields.front().help=mod.description;
                Trace("Blueprint discovered plugin=%ls reunion=%d commands=%d",
                      file.stem().c_str(),needsReunion,needsCommands);
            }
            auto mods=file.parent_path().parent_path();
            auto dependency=[&](const wchar_t* labelText,const wchar_t* path) {
                bool present=std::filesystem::is_regular_file(mods/path);
                mod.fields.push_back({L"",labelText,
                    L"Descriptor only. A file on disk does not establish that a loader is running.",
                    Control::Dropdown,{present ? L"Installed" : L"Missing"}});
            };
            if (needsReunion) {
                constexpr auto provider=L"FF7RML/FF7RML.uplugin";
                bool independent=false;
                try {
                    const auto providerName=utf::Wide(Read(mods/provider).value("FriendlyName", ""));
                    independent=providerName==L"reLink experimental legacy provider" || providerName==names::oldProvider;
                } catch (...) {}
                dependency(independent ? L"Independent provider" : L"Reunion",provider);
            }
            if (needsCommands) dependency(L"Modded Command Menu",L"FF7RModToolsAPI/FF7RModToolsAPI.uplugin");
        } catch (...) { Trace("Blueprint descriptor unavailable"); }
        // Dresscode imports Reunion's data library and uses a custom UI.
        // Never infer editable controls or a startup actor for that package.
        if (Same(mod.fileStem,L"Dresscode") && std::filesystem::file_size(file)<=65536 &&
            Digest(file)==legacy::dresscodeHash) {
            mod.reunionWardrobe=true;
            mod.description=L"Use original Reunion for Dresscode. The independent provider lacks its data library.";
            mod.fields={{L"",L"Requires",mod.description,Control::Dropdown,{L"Reunion Mod Loader"}}};
        } else DescribeBlueprint(mod,file);
    }
    if (mod.name == labels::Fit(mod.fileStem)) mod.menuName = labels::Words(mod.fileStem, pack);
    return mod;
}
}

Receipt ReadReceipt(const fs::path& file) {
    auto bytes = Bytes(file, false, 8 * 1024 * 1024);
    if (bytes.compare(0, 3, "\xef\xbb\xbf") == 0) bytes.erase(0, 3);
    auto data = ParseJson(bytes);
    Receipt receipt;
    auto stringValue = [](const Json& object, const wchar_t* key) {
        return utf::Wide(object.value(utf::Bytes(key), ""));
    };
    receipt.staging = stringValue(data, L"stagingPath");
    receipt.target = stringValue(data, L"targetPath");
    receipt.hardlinks = (data.contains("version") ? JsonNumber(data.at("version")) : 0) == 1 &&
                       stringValue(data, L"gameId") == L"finalfantasy7rebirth" &&
                       stringValue(data, L"deploymentMethod") == L"hardlink_activator";
    for (const auto& row : AsArray(data.at("files"))) {
        const auto& entry = AsObject(row);
        Path fileName(stringValue(entry, L"relPath"));
        Path target(stringValue(entry, L"target"));
        if (fileName.empty() || fileName.has_root_path() || fileName.native().find(L'\0') != std::wstring::npos ||
            target.native().find(L'\0') != std::wstring::npos) throw std::runtime_error("invalid Vortex path");
        receipt.files.push_back({target / fileName, fileName, stringValue(entry, L"source")});
    }
    return receipt;
}

std::string ReadConfig(const fs::path& file) { return Bytes(file, true, 65536); }
// Support reports are output only. Keep the 64 KiB limit on configuration data.
bool WriteFullReport(const fs::path& file, const std::string& bytes) {
    return bytes.size() <= MAXDWORD && Write(file, bytes);
}

bool WriteConfig(const fs::path& file, const std::string& bytes) {
    return bytes.size() <= 65536 && Write(file, bytes);
}

namespace {
Favorites ParseFavorites(const std::string& bytes) {
    Favorites ids;
    if (!bytes.empty()) {
        for (const auto& value : ParseJson(bytes, Json::value_t::array))
            ids.insert(Text(JsonText(value), 512));
    }
    return ids;
}
}

Favorites ReadFavorites() noexcept {
    try {
        const auto home = ProfileHome(GameBin());
        CheckDataPath(home, false);
        return ParseFavorites(ReadConfig(home / L"favorites.json"));
    } catch (...) {
        Trace("MCM favorites unavailable");
        return {};
    }
}

bool SaveFavorites(const Favorites& before, const Favorites& next) noexcept {
    try {
        const auto home = ProfileHome(GameBin());
        CheckDataPath(home, true);
        const auto path = home / L"favorites.json";
        // Preserve invalid files and changes made since opening the browser.
        if (ParseFavorites(ReadConfig(path)) != before) return false;
        Json values = Json::array();
        for (const auto& id : next)
            values.push_back(utf::Bytes(Text(id, 512)));
        return WriteConfig(path, values.dump());
    } catch (...) { return false; }
}

static std::vector<unsigned char> BannerBytes(const Path& folder,const std::wstring& name=L"banner.png") {
    const auto bytes=Bytes(folder/name,false,524288);
    constexpr unsigned char png[]={137,80,78,71,13,10,26,10,0,0,0,13,'I','H','D','R'};
    if (bytes.size()<45 || std::memcmp(bytes.data(),png,sizeof png) ||
        bytes[24]!=8 || (bytes[25]!=2 && bytes[25]!=6)) return {};
    auto dimension=[&](int offset) {
        unsigned n=0;
        for (int i=0;i<4;++i) n=n*256+static_cast<unsigned char>(bytes[offset+i]);
        return n;
    };
    auto w=dimension(16),h=dimension(20);
    if ((w==512 && h==160) || (w==1024 && h==320) || (w==h && w>=64 && w<=512))
        return {bytes.begin(),bytes.end()};
    return {};
}

Mod AuthorReview::InspectDraft(const Path& config, const std::string& draft) {
    bindings.clear();
    section="manifest";
    auto data=ParseJson(draft);
    if (JsonText(data.at("config").at("file"))!=config.filename().wstring() || data.contains("management"))
        throw std::runtime_error("Expected settings bound to the selected configuration.");
    Document document;
    return ParseManifest(config.parent_path()/"reLink.json",document,this,std::move(data));
}

Mod AuthorReview::Inspect(const Path& path, bool metadata) {
    bindings.clear();
    const auto checkIcon=[](const Mod& mod) {
        if (mod.icon.compare(0,7,L"native:")==0 && !NativeIconPath(mod.icon))
            throw std::runtime_error("unknown native icon (see docs/NativeIcons.md)");
    };
    if (metadata) {
        section="archive metadata";
        const auto data=Read(path);
        if (!data.size()) throw std::runtime_error("empty archive metadata");
        CheckMetadataKeys(data);
        Mod mod;
        ReadMetadata(mod,data);
        checkIcon(mod);
        return mod;
    }
    Document document;
    auto mod=LoadFrom(path,document,this);
    checkIcon(mod);
    if (package) for (const auto& f:mod.fields) if (!f.preview.empty()) {
        section=utf::Bytes(f.preview);
        if (BannerBytes(path.parent_path(),f.preview).empty()) throw std::runtime_error("unsupported preview PNG");
    }
    if (package && mod.banner) {
        section="banner.png";
        if (BannerBytes(path.parent_path()).empty()) throw std::runtime_error("expected 512x160, 1024x320, or square 64-512 RGB or RGBA PNG");
    }
    return mod;
}

bool HasManifest() noexcept {
    try { return HasSources(GameBin()); } catch (...) { return false; }
}

namespace {
thread_local DiscoveryReport lastDiscovery;

// Management-only packages store their switches in the player profile.
// Content-only plugins can be skipped at the same mount boundary as loose
// PAKs. A loader or a client with its own startup protocol is not a skin.
bool ContentArchive(Mod& mod, const Path& descriptor, const Vortex& vortex) {
    if (!mod.readOnly || mod.reunionWardrobe || mod.fields.size()!=1) return false;
    const auto folder = descriptor.parent_path();
    const auto name = descriptor.stem().wstring();
    if (Same(name,L"Dresscode") || Same(name,L"FF7RML") || Same(name,L"GetLeid") ||
        Same(name,L"FF7RModToolsAPI") ||
        Same(name,L"PartyModMenu") || Same(name,L"FF7RModMenu") ||
        fs::exists(folder/L"Binaries") || fs::exists(folder/L"Scripts")) return false;
    try {
        auto info=Read(descriptor);
        if (!info.value("CanContainContent", false) || info.contains("Modules") ||
            info.contains("Plugins")) return false;
        const auto pak=folder/L"Content/Paks/WindowsNoEditor"/(name+L"End-WindowsNoEditor.pak");
        return DescribeArchive(mod,{pak,false,folder.parent_path(),true},vortex);
    } catch (...) { return false; }
}

// Allow reading a deployed pair without granting writes to Vortex files.
bool CompatibleSource(const Mod& mod, const Vortex& vortex) {
    const Path folder(mod.folder);
    if (mod.manager.standalone) {
        const auto sibling = GameBin() / mod.manager.dualBinary;
        if (vortex.Uncertain(sibling) || vortex.Staged(sibling)) return false;
        if (vortex.Owns(sibling) || vortex.Owns(folder)) {
            const auto* owner = vortex.Identify(folder / mod.manifest);
            return owner && vortex.Identify(sibling)==owner;
        }
    }
    if (vortex.Compatible(folder, mod.dataFolder, mod.manifest)) return true;
    if (mod.manager.type != Package::Native || !mod.manager.automaticStartup || mod.manager.first || mod.dataFolder != mod.folder ||
        vortex.Staged(folder) || vortex.Uncertain(folder)) return false;
    const auto* owner = vortex.Identify(folder / mod.manifest);
    return owner && vortex.Identify(NativeBinary(mod)) == owner;
}
}

const DiscoveryReport& CurrentDiscovery() { return lastDiscovery; }
void PublishDiscovery(DiscoveryReport report) { lastDiscovery = std::move(report); }

Registry ScanRoots(DiscoveryReport& report, legacy::AdapterScan mode) {
    Registry mods;
    std::map<std::wstring, int> counts;
    const auto bin = GameBin();
    const Vortex vortex(bin);
    if (!vortex.complete) report.cacheUncertain=true;
    // Verified clients retain their identity before registration and when disabled.
    const auto group=InspectReunion(bin);
    auto verifiedClient=[&](const Mod& page) {
        return std::any_of(group.clients.begin(),group.clients.end(),
            [&](const auto& client) { return page.id==L"@plugin/"+client.plugin; });
    };
    if (!Library(bin).empty()) Trace("MCM external library available=1");
    for (const auto& source : Sources(bin)) {
        if (vortex.Staged(source.path)) continue;
        const auto& folder = source.manifest ? source.path.parent_path() : source.path;
        auto skipped = [&] {
            if (!source.manifest && source.archiveRoot.empty()) return;
            auto label = folder.filename().wstring();
            for (auto& c : label) if (c < 32 || c == L'<' || c == L'>' || c == L'$') c = L' ';
            report.skipped.push_back(std::move(label));
        };
        try {
            Document document;
            auto mod = source.manifest ? LoadFrom(source.path, document) : Inventory(source.path);
            if (!source.archiveRoot.empty() && DescribeArchive(mod, source, vortex)) {
                ArchiveMetadata(mod);
                AddManagementFields(mod, Json::object());
                Trace("MCM detected archive id=%ls loose=%d", mod.id.c_str(), int(source.loose));
            }
            if (!source.manifest && source.archiveRoot.empty() && !verifiedClient(mod) &&
                ContentArchive(mod,source.path,vortex))
            {
                AddManagementFields(mod, Json::object());
                Trace("MCM content mount control id=%ls file=%ls", mod.id.c_str(),source.path.filename().c_str());
            }
            const bool unknown = vortex.Uncertain(folder) || vortex.Uncertain(mod.dataFolder);
            // An approved live Blueprint edits profile values only. Its
            // plugin still belongs to Vortex, including on reset.
            const bool clientSettings=!source.manifest && !mod.readOnly && mod.live &&
                IsBlueprintConfig(mod) && !vortex.Owns(mod.dataFolder) &&
                vortex.VerifiedBlueprintSource(mod.folder);
            const auto* package = unknown ? nullptr : vortex.Identify(source.path);
            mod.vortex=vortex.Owns(source.path) || (source.manifest && vortex.Owns(folder));
            if (package && !mod.menuName.empty() && package->name != mod.fileStem &&
                labels::UsefulTitle(package->name))
                mod.menuName = package->name.find(L'_') == std::wstring::npos ?
                    package->name : labels::Words(package->name, false);
            if (clientSettings && !unknown) {
                mod.description=L"Deployed by Vortex. Live settings are saved by reLink.";
            } else if (!unknown && mod.manager.automatic.loose && package) {
                mod.description=L"Deployed by Vortex. Changes apply on restart without moving files.";
                Trace("MCM Vortex mount control id=%ls file=%ls", mod.id.c_str(),source.path.filename().c_str());
            } else if (unknown || (source.manifest ? !CompatibleSource(mod, vortex) : vortex.Owns(folder))) {
                mod.description = unknown ? L"Cannot verify Vortex deployment. Check the receipt." :
                                            L"Managed by Vortex. Change deployment in Vortex.";
                if (package) {
                    mod.description = package->Description();
                    Trace("MCM Vortex package id=%ls name=%ls", mod.id.c_str(), package->name.c_str());
                }
                mod.readOnly = true;
                if (!mod.manager.shaderRevision.empty()) report.cacheUncertain=true;
                if (!mod.manager.standalone || !report.legacyFiles) mod.manager = {};
                else mod.proxy.locked=true;
                mod.live = mod.restart = false;
                mod.fields = {{L"", L"Managed by", mod.description, Control::Dropdown, {L"Vortex"}}};
                Trace("MCM Vortex ownership id=%ls", mod.id.c_str());
            } else if (source.manifest && mod.folder != mod.dataFolder)
                Trace("MCM external package id=%ls", mod.id.c_str());
            if (mod.id==L"@plugin/GetLeid" && !unknown && !verifiedClient(mod)) {
                try {
                    if (OriginalClientMount(vortex)) {
                        mod.client=ClientChoice(mod.fileStem);
                        mod.client.archive=OriginalLeidArchive().wstring();
                        mod.restart=true;
                        mod.description=L"Reunion loads this mod. reLink controls whether its content loads on the next launch.";
                    }
                } catch (...) { Trace("Original Reunion client startup unavailable"); }
            }
            if (mod.manager.standalone) {
                mod.manager.type = Package::External;
                mod.manager.automaticStartup = false;
            }
            ++counts[mod.id];
            mods.push_back(std::move(mod));
        } catch (const std::exception& error) {
            skipped();
            Trace("MCM skipped %ls (%s)", folder.filename().c_str(), error.what());
        } catch (...) {
            skipped();
            Trace("MCM skipped %ls (invalid manifest or values)", folder.filename().c_str());
        }
    }
    auto findings = report.legacyFiles ? &*report.legacyFiles : nullptr;
    for (const auto& adapter : legacy::Adapters(bin, &vortex, findings, mode)) {
        try {
            auto mod = Adapted(adapter);
            ++counts[mod.id];
            Trace("MCM adapter id=%ls approved=%d",mod.id.c_str(),mod.fields.front().saved);
            mods.push_back(std::move(mod));
        } catch (...) {
            report.skipped.push_back(adapter.rule.name);
            Trace("MCM adapter unavailable id=%ls",adapter.rule.id.c_str());
        }
    }
    if (!group.status.empty()) Trace("Blueprint automatic group status=%ls clients=%zu",group.status.c_str(),group.clients.size());
    if (!group.clients.empty() && !counts.count(L"reframework.party")) {
        try {
            auto mod=ReunionGroup(group);
            for (auto& page : mods) {
                if (page.readOnly && page.id==L"@plugin/FF7RML") page.internal=true;
                for (size_t i=0;i<group.clients.size();++i) {
                    const auto& client=group.clients[i];
                    if (page.id!=L"@plugin/"+client.plugin) continue;
                    const bool enabled=!mod.manager.disabledClients.count(client.plugin);
                    const bool paused=client.needsCommands && mod.manager.disabledClients.count(blueprint::commandPlugin);
                    page.client={ClientFile(client.plugin,false).wstring(),enabled,enabled,client.needsCommands,paused,paused,i};
                    page.restart=true;
                    if (!page.readOnly) {
                        if (page.description==L"Detected in End/Mods. The installed loader controls loading.")
                            page.description=L"Live settings are saved by reLink.";
                        continue;
                    }
                    page.description=!enabled ? L"Disabled. Enable this mod and restart to edit its settings." :
                        paused ? L"Paused. Enable Modded Command Menu and restart to use this mod." :
                        L"Starts automatically with reLink.";
                    page.fields.front().help=page.description;
                }
            }
            ++counts[mod.id];
            mods.push_back(std::move(mod));
        } catch (...) {
            report.skipped.push_back(L"Blueprint Compatibility");
            Trace("Blueprint group profile unavailable");
        }
    }
    GroupLooseCopies(mods, counts);
    // Ignore every conflicting definition. Filesystem order must never pick a winner.
    mods.erase(std::remove_if(mods.begin(), mods.end(), [&](const Mod& mod) {
        if (counts.at(mod.id) == 1) return false;
        if (counts[mod.id] > 1) {
            report.duplicates.push_back(mod.id);
            counts[mod.id] = 0;
        }
        Trace("MCM skipped %ls (duplicate ID %ls)", Path(mod.folder).filename().c_str(), mod.id.c_str());
        return true;
    }), mods.end());
    // The editor joins the switch to its provider. API snapshots keep just the provider.
    if (!report.legacyFiles) mods.erase(std::remove_if(mods.begin(),mods.end(),[](const Mod& mod) {
        if (mod.manager.standalone)
            for (unsigned i=0;i<pages::used;++i)
                if (!_wcsicmp(pages::providers[i]->id,mod.id.c_str())) return true;
        return false;
    }),mods.end());
    pages::Add(mods);
    if (report.legacyFiles) {
        DiscoverStandalone(mods,bin,vortex);
        // External mod status is an editor decoration, never an SDK field or a tool row.
        for (auto& mod:mods) mod.fixedStartup=!mod.Managed() && !mod.proxy && !mod.client &&
            !mod.framework && !mod.inspect && (mod.provider || !mod.folder.empty());
    }
    labels::Distinguish(mods);
    std::sort(mods.begin(), mods.end(), [](const Mod& a, const Mod& b) {
        const int order = CompareStringOrdinal(a.name.c_str(), -1, b.name.c_str(), -1, TRUE);
        return order == CSTR_EQUAL ? a.id < b.id : order == CSTR_LESS_THAN;
    });
    for (auto& mod : mods) if (!mod.proxy) for (auto& field : mod.fields) field.active = field.saved;
    ActiveArchives(mods, GameBin());
    return mods;
}

static Registry Discover(bool includeLegacy, legacy::AdapterScan mode) noexcept {
    try {
        DiscoveryReport report;
        if (includeLegacy) report.legacyFiles.emplace();
        auto mods = ScanPackages(report,mode);
        try { isolation::Current().Apply(mods); }
        catch (...) { report.cacheUncertain=true; Trace("Isolation state unreadable. Using the saved loadout."); }
        PublishDiscovery(std::move(report));
        SyncRuntime(mods);
        Describe(mods);
        return mods;
    } catch (...) { lastDiscovery = {}; lastDiscovery.failed = true; Trace("MCM discovery unavailable"); }
    return {};
}

Registry DiscoverMods(bool includeLegacy) noexcept {
    return Discover(includeLegacy,legacy::AdapterScan::Standard);
}

Registry DiscoverStartupMods() noexcept {
    return Discover(false,legacy::AdapterScan::Startup);
}

std::vector<unsigned char> ReadBanner(const Mod& mod) noexcept {
    return mod.banner ? ReadArtwork(mod,L"banner.png") : std::vector<unsigned char>{};
}

std::vector<unsigned char> ReadArtwork(const Mod& mod,const std::wstring& file) noexcept {
    try {
        if (mod.readOnly || !ArtworkName(file) || !SafeFolder(GameBin(),mod.folder)) return {};
        return BannerBytes(mod.folder,file);
    } catch (...) {}
    return {};
}

namespace {
// Stage a complete snapshot, including any unknown JSON keys. The editor
// sees the new indices only once a single replace of the configuration file succeeds.
bool Save(Mod& mod, const Field* changed, int index,const std::wstring& scope={}) noexcept {
    try {
        if (mod.readOnly || !SafeFolder(GameBin(), mod.folder)) return false;
        const Path folder(mod.folder);
        const auto file = names::Manifest(folder);
        const auto path = std::filesystem::exists(file) ? file : folder / L"settings.json";
        if (path.filename() != mod.manifest) return false;
        Document document;
        auto next = LoadFrom(path, document);
        const Vortex vortex(GameBin());
        if (vortex.Uncertain(folder) || vortex.Uncertain(mod.dataFolder)) return false;
        if (next.valuesPath != mod.valuesPath || next.dataFolder != mod.dataFolder || !vortex.Compatible(folder, mod.dataFolder, mod.manifest)) return false;
        if (next.manager.settingsFunction != mod.manager.settingsFunction ||
            (mod.manager.settingsFunction && (next.manager.actor != mod.manager.actor ||
             next.manager.digest != mod.manager.digest))) return false;
        if (next.id != mod.id || next.fields.size() != mod.fields.size()) return false;
        for (size_t i = 0; i < next.fields.size(); ++i) {
            const auto& previous = mod.fields[i];
            auto& field = next.fields[i];
            if (field.presentation!=previous.presentation || field.decimal!=previous.decimal ||
                field.page!=previous.page || field.parent!=previous.parent || field.required!=previous.required) return false;
            if (field.presentation==Presentation::Text) {
                if (field.choices[field.saved]!=previous.choices[previous.saved] ||
                    field.choices[field.initial]!=previous.choices[previous.initial]) return false;
                field.choices=previous.choices;
                field.saved=previous.saved;
            }
            if (field.id != previous.id || field.type != previous.type ||
                field.choices != previous.choices || field.initial != previous.initial ||
                field.saved != previous.saved || field.apply != previous.apply ||
                !(field.binding == previous.binding)) return false;
            if (field.command != Command::None) continue;
            if (!changed && field.Within(scope)) field.saved = field.initial;
            else if (changed == &previous) field.saved = index;
        }
        if (!document.Store(next, changed, scope)) return false;
        Publish(mod, next);
        return true;
    } catch (...) { return false; }
}
}

static bool WriteManagement(const Mod& after) {
    Json state = Json::object();
    if (!after.manager.digest.empty())
        state["sha256"] = utf::Bytes(after.manager.digest);
    state["id"] = utf::Bytes(after.id);
    for (size_t i = after.manager.first; i < after.fields.size(); ++i) {
        const auto& f = after.fields[i];
        if (f.command == Command::Enabled) state[utf::Bytes(f.id)] = f.saved != 0;
        if (f.command == Command::Order) state[utf::Bytes(f.id)] = f.saved;
        if (f.command == Command::Variant) state[utf::Bytes(f.id)] = utf::Bytes(f.choices[f.saved]);
    }
    auto output = ManagementFile(after, true);
    return WriteConfig(output, state.dump());
}

// Only used in a new, unpublished profile with already validated fields.
bool WriteRecoveryState(const Mod& mod) {
    return WriteManagement(mod);
}

static bool CheckManagement(const Mod& before, const Mod& after, bool validateOnly, legacy::AdapterScan mode) {
    try {
        if (!before.Managed()) return false;
        const auto& archive = before.manager.automatic;
        if (!archive.Present() && !SafeFolder(GameBin(), before.folder)) return false;
        const Path folder(before.folder);
        Document document;
        const Vortex vortex(GameBin());
        Mod current;
        if (!before.manager.reunion.empty()) {
            const auto group=InspectReunion(GameBin());
            if (group.clients!=before.manager.reunion || group.digest!=before.manager.adapterHash) return false;
            current=ReunionGroup(group);
            if (current.folder!=before.folder || (!after.manager.digest.empty() &&
                after.manager.digest!=group.digest)) return false;
        } else if (!before.manager.adapterFile.empty()) {
            if (!RefreshAdapter(before,current,mode)) return false;
            if (after.fields.at(before.manager.first).saved &&
                !after.manager.digest.empty() && after.manager.digest != before.manager.adapterHash) return false;
        } else if (archive.Present()) {
            const Source source{archive.pak, false, archive.root, archive.loose};
            if (source.loose && source.archiveRoot==GameBin().parent_path().parent_path()/L"Mods") {
                const auto plugin=folder.parent_path().parent_path().parent_path();
                const auto descriptor=plugin/(plugin.filename().wstring()+L".uplugin");
                current=Inventory(descriptor);
                if (!ContentArchive(current,descriptor,vortex)) return false;
            } else {
                current = Inventory(source.path);
                if (!DescribeArchive(current, source, vortex)) return false;
                ArchiveMetadata(current);
            }
            if (!archive.copies.empty() && !SameArchive(archive, vortex)) return false;
            if (current.manager.automatic.stamp != archive.stamp || current.folder != before.folder) return false;
            AddManagementFields(current, Json::object());
        } else {
            const auto path = before.manifest == embeddedClient ? folder / embeddedClient : names::Manifest(folder);
            if (path.filename()!=before.manifest) return false;
            current = LoadFrom(path, document);
            if (vortex.Uncertain(folder) || vortex.Uncertain(current.dataFolder)) return false;
            if (current.dataFolder != before.dataFolder || !CompatibleSource(current, vortex)) return false;
        }
        if (current.profilePath != before.profilePath) return false;
        if (before.manager.digest != current.manager.digest || before.id != current.id || before.manager.type != current.manager.type ||
            before.manager.first != current.manager.first || before.fields.size() != current.fields.size() ||
            before.manager.contributions != current.manager.contributions ||
            before.manager.actor != current.manager.actor || before.manager.provider != current.manager.provider ||
            before.manager.settingsFunction != current.manager.settingsFunction ||
            before.manager.legacyParty != current.manager.legacyParty || before.manager.events != current.manager.events || before.manager.followWorld != current.manager.followWorld ||
            before.manager.automaticStartup != current.manager.automaticStartup ||
            before.manager.shaderRevision != current.manager.shaderRevision ||
            before.manager.standaloneSha256 != current.manager.standaloneSha256 || current.manager.standalone ||
            before.manager.dualBinary != current.manager.dualBinary || before.manager.loadBinary != current.manager.loadBinary ||
            before.manager.initializeAsi != current.manager.initializeAsi || before.manager.patches != current.manager.patches ||
            before.manager.phase != current.manager.phase || before.manager.preserveName != current.manager.preserveName ||
            before.manager.hot != current.manager.hot || before.manager.requiresIds != current.manager.requiresIds ||
            before.version != current.version || before.manager.requiredVersions != current.manager.requiredVersions ||
            before.manager.conflicts != current.manager.conflicts) return false;
        for (size_t i = before.manager.first; i < before.fields.size(); ++i) {
            if (current.fields[i].saved != before.fields[i].saved ||
                current.fields[i].choices != before.fields[i].choices ||
                current.fields[i].initial != before.fields[i].initial) return false;
        }
        return validateOnly || WriteManagement(after);
    } catch (...) { return false; }
}

bool SaveManagement(const Mod& before, const Mod& after, bool validateOnly) {
    return CheckManagement(before,after,validateOnly,legacy::AdapterScan::Standard);
}

bool ValidateStartupAdapter(const Mod& mod) {
    return CheckManagement(mod,mod,true,legacy::AdapterScan::Startup);
}

bool SaveClientStartup(Mod& page,bool enabled) noexcept {
    try {
        if (!page.client || page.id!=L"@plugin/"+page.fileStem) return false;
        if (!page.client.archive.empty()) {
            if (page.fileStem!=L"GetLeid" || page.client.archive!=OriginalLeidArchive() ||
                !OriginalClientMount(Vortex(GameBin()))) return false;
        } else {
            const auto plan=InspectReunion(GameBin());
            if (plan.clients.empty() || std::none_of(plan.clients.begin(),plan.clients.end(),
                [&](const auto& c){return c.plugin==page.fileStem;})) return false;
        }
        auto current=ClientChoice(page.fileStem);
        if (current.file!=page.client.file || current.saved!=page.client.saved) return false;
        const auto file=ClientFile(page.fileStem,true);
        Json state={{"plugin",utf::Bytes(page.fileStem)},{"enabled",enabled}};
        if (file!=current.file || !WriteConfig(file,state.dump())) return false;
        page.client.saved=enabled;
        CacheManagement(page);
        return true;
    } catch (...) { return false; }
}

bool Commit(Mod& mod, int row, int index) noexcept {
    if (mod.provider) return row>=0 && pages::Save(mod,row,index,
        [](std::wstring& error){ return PickDirectory(error); });
    if (IsBlueprintConfig(mod)) return CommitBlueprintConfig(mod,row,index);
    return mod.Contains(row) && mod.fields[row].command == Command::None && mod.fields[row].Contains(index) && Save(mod, &mod.fields[row], index);
}

// Only called after registration validated the plugin basename and bound live fields.
void ApplyBlueprintLayout(Mod& mod,const std::wstring& plugin,
                          const std::vector<std::wstring>& previews) noexcept {
    mod.tabs.clear();
    mod.layout=PageLayout::Auto;
    try {
        // A single unique authored image can cover the page. Multiple
        // variants need an explicit link. Never infer one from a key prefix.
        std::wstring common;
        for (const auto& path:previews) if (!path.empty()) {
            if (!common.empty() && common!=path) { common.clear(); break; }
            common=path;
        }
        for (auto& field:mod.fields) field.previewTexture=common;
        const auto dir=names::Directory(GameBin(),L"Layouts");
        const auto file=dir/(plugin+L".json");
        if (names::Missing(file)) return;
        CheckDataPath(dir,false);
        const auto data=Read(file);
        author::Keys(AsObject(data),{L"schema",L"plugin",L"layout",L"tabs",L"previews"});
        if (JsonNumber(data.at("schema"))!=1 || JsonText(data.at("plugin"))!=plugin)
            throw std::runtime_error("layout target or schema mismatch");
        const auto layout=ReadLayout(data);
        std::vector<LayoutTab> tabs;
        auto image=[&](const Json& entry)->const std::wstring& {
            const auto n=JsonNumber(entry);
            if (n<1 || n>previews.size() || n!=std::floor(n) || previews[size_t(n)-1].empty())
                throw std::runtime_error("invalid preview entry");
            return previews[size_t(n)-1];
        };
        std::vector<std::wstring> mapped(mod.fields.size(),common);
        if (data.contains("tabs")) {
            const auto& specs=AsArray(data.at("tabs"));
            if (specs.size()<2 || specs.size()>mod.fields.size())
                throw std::runtime_error("invalid tab count");
            std::map<std::wstring,int> remaining;
            for (int i=0;mod.Contains(i);++i) remaining.emplace(mod.fields[i].id,i);
            for (const auto& spec:specs) {
                author::Keys(AsObject(spec),{L"id",L"label",L"icon",L"settings",L"preview"});
                LayoutTab tab;
                tab.id=Identifier(JsonText(spec.at("id")));
                if (std::any_of(tabs.begin(),tabs.end(),[&](const auto& t){return t.id==tab.id;}))
                    throw std::runtime_error("duplicate tab");
                tab.label=Text(JsonText(spec.at("label")),32);
                if (spec.contains("icon")) {
                    tab.icon=JsonText(spec.at("icon"));
                    if (!NativeIconPath(tab.icon)) throw std::runtime_error("invalid tab icon");
                }
                for (const auto& key:AsArray(spec.at("settings"))) {
                    const auto found=remaining.find(JsonText(key));
                    if (found==remaining.end()) throw std::runtime_error("unknown or repeated setting");
                    if (spec.contains("preview")) mapped[found->second]=image(spec.at("preview"));
                    if (!mod.fields[found->second].unavailable) tab.fields.push_back(found->second);
                    remaining.erase(found);
                }
                if (spec.at("settings").empty()) throw std::runtime_error("empty tab");
                tabs.push_back(std::move(tab));
            }
            if (!remaining.empty()) throw std::runtime_error("unmapped settings");
            // Validate the complete authored schema before projecting live rows.
            tabs.erase(std::remove_if(tabs.begin(),tabs.end(),
                [](const LayoutTab& t){return t.fields.empty();}),tabs.end());
            if (tabs.size()<2) tabs.clear();
        }
        if (data.contains("previews")) {
            for (const auto& pair:AsObject(data.at("previews")).items()) {
                const auto key=utf::Wide(pair.key());
                auto it=std::find_if(mod.fields.begin(),mod.fields.end(),[&](const Field& f){return f.id==key;});
                if (it==mod.fields.end()) throw std::runtime_error("unknown preview setting");
                mapped[it-mod.fields.begin()]=image(pair.value());
            }
        }
        for (size_t i=0;i<mapped.size();++i) mod.fields[i].previewTexture=std::move(mapped[i]);
        mod.tabs=std::move(tabs);
        mod.layout=layout;
        Trace("MCM layout plugin=%ls tabs=%zu",plugin.c_str(),mod.tabs.size());
    } catch (const std::exception& e) {
        Trace("MCM ignored layout plugin=%ls reason=%s",plugin.c_str(),e.what());
    } catch (...) { Trace("MCM ignored layout plugin=%ls",plugin.c_str()); }
}

bool RestoreAllDefaults(Mod& mod,const std::wstring& scope) noexcept {
    if (!scope.empty() && mod.provider) return false;
    if (mod.provider) return pages::Save(mod,-1,0,[](std::wstring&){ return std::wstring{}; });
    if (IsBlueprintConfig(mod)) return ResetBlueprintConfig(mod,scope);
    return (!mod.Managed() || mod.manager.first) && Save(mod, nullptr, 0,scope);
}
}
