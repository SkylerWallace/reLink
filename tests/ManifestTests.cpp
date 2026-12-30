#include "AutoArchives.h"
#include "Libraries.h"
#include "Management.h"
#include <cassert>
#include <cstdio>
#include <stdexcept>

namespace settings { void Trace(const char*, ...) {} }

namespace {
using namespace settings::mcm;
Mod& Find(Registry& mods, const wchar_t* id) {
    for (auto& mod : mods) if (mod.id == id) return mod;
    throw std::runtime_error("expected manifest");
}

void Put(const fs::path& file, const std::string& bytes) {
    fs::create_directories(file.parent_path());
    assert(WriteConfig(file, bytes));
}

void CheckSettings(const fs::path& examples) {
    auto bin = GameBin();
    auto root = bin / "reLink/Mods";
    fs::create_directories(root);
    auto camera = root / "QuickCamera";
    auto library = bin.parent_path().parent_path().parent_path().parent_path() / "Library";
    auto hud = library / "Mods/QuickHUD";
    fs::create_directories(hud.parent_path());
    fs::copy(examples / "QuickCamera", camera, fs::copy_options::recursive);
    fs::copy(examples / "QuickHUD", hud, fs::copy_options::recursive);
    Put(bin / "reLink.library.txt", library.u8string());
    const auto seed = ReadConfig(hud / "HUD.json");
    auto mods = DiscoverMods();
    auto& page = Find(mods, L"example.quickcamera");
    assert(page.name == L"Quick Camera" && page.icon == L"camera" && !page.description.empty());
    assert(page.fields.size() == 3 && page.fields[0].label == L"Show Guide" && !page.fields[0].help.empty());
    assert(page.fields[0].type == Control::Toggle && page.fields[0].saved == 1);
    assert(page.fields[1].type == Control::Slider && page.fields[1].saved == 6);
    assert(page.fields[2].type == Control::Dropdown && page.fields[2].saved == 1);
    auto ini = camera / "Camera.ini";
    assert(Commit(page, 0, 0) && page.fields[0].Pending());
    assert(ReadConfig(ini).find("Guide=0 ; show framing guides") != std::string::npos);
    assert(RestoreAllDefaults(page) && ReadConfig(ini).find("zoom=5") != std::string::npos);
    assert(ReadConfig(ini).find("Keep=unchanged") != std::string::npos);
    auto& json = Find(mods, L"example.quickhud");
    assert(json.live && json.restart && json.fields[0].saved == 0 && json.fields[1].saved == 1);
    assert(Commit(json, 0, 1) && !json.fields[0].Pending());
    assert(RestoreAllDefaults(json));
    auto saved = ReadConfig(library / "Settings/mod-example.quickhud/HUD.json");
    assert(saved.find("\"hints\":true") != std::string::npos && saved.find("\"accent\":\"Blue\"") != std::string::npos);
    assert(saved.find("\"scale\":2") != std::string::npos && ReadConfig(hud / "HUD.json") == seed);
    const auto manifest = camera / "reLink.json";
    auto text = ReadConfig(manifest);
    text.replace(text.find("\"Guide\""), 7, "\"OtherKey\"");
    Put(manifest, text);
    auto original = ReadConfig(ini);
    assert(!Commit(page, 0, 0) && original == ReadConfig(ini));
    Put(manifest, R"({"id":"short","settings":[{"id":"showHints","default":false}]})");
    mods = DiscoverMods();
    auto& simple = Find(mods, L"short");
    assert(simple.name == L"Short" && Commit(simple, 0, 1));
    assert(!fs::exists(camera / "values.json") && ReadConfig(simple.valuesPath).find("true") != std::string::npos);
    // Exercise the same parser used for embedded native clients, without a WinRT apartment.
    Put(manifest, "\xef\xbb\xbf" R"({"id":"unicode","name":"\u96ea\ud83c\udf1f","settings":[{"id":"x","default":true}]})");
    mods = DiscoverMods();
    assert(Find(mods, L"unicode").name == L"\u96ea\U0001f31f");
    Put(manifest,R"({"id":"material","name":"Materials","description":"Example","shaderCache":{"revision":"a.1"},"management":{"type":"native","phase":"preMount"}})");
    mods=DiscoverMods();
    assert(Find(mods,L"material").manager.shaderRevision==L"a.1");
    const char* invalid[] = {
        R"("shaderCache":{"revision":"1"},"settings":[{"id":"guide","default":true}])",
        R"("shaderCache":{"revision":"1"},"management":{"type":"native","phase":"gameReady"})",
        R"("shaderCache":{"revision":1},"management":{"type":"native","phase":"preMount"})",
        R"("shaderCache":{"revision":"../cache"},"management":{"type":"native","phase":"preMount"})",
        R"("shaderCache":{"revision":"a","path":"X"},"management":{"type":"native","phase":"preMount"})",
        R"("schema":true,"settings":[{"id":"x","default":true}])",
        R"("settings":{"id":"x","default":true})",
        R"("name":"\ud800","settings":[{"id":"x","default":true}])",
        R"("config":{"file":"../bad.json"},"settings":[{"id":"x","default":true}])",
        R"("config":{"file":"reLink.json"},"settings":[{"id":"x","default":true}])",
        R"("config":{"file":"x.ini"},"settings":[{"id":"x","default":true}])",
        R"("config":{"file":"x.ini","section":"A"},"settings":[{"id":"x","default":true},{"id":"X","default":true}])",
        R"("config":{"file":"x.json"},"settings":[{"id":"x","default":true,"binding":{}}])",
        R"("settings":[{"id":"x","default":true,"key":"other"}])",
        R"("settings":[{"id":"x","default":1}])",
        R"("settings":[{"id":"x","default":true,"choices":["a","b"]}])",
        R"("settings":[{"id":"x","default":1,"min":0,"max":20}])",
        R"("settings":[{"id":"x","default":"a","choices":["b","c"]}])"
    };
    for (auto bad : invalid) {
        Put(manifest, std::string(R"({"id":"bad",)") + bad + "}");
        mods = DiscoverMods();
        assert(mods.size() == 1 && mods.front().id == L"example.quickhud");
    }
    assert(ReadConfig(ini) == original && ReadConfig(hud / "HUD.json") == seed);
}

void CheckFirstSetting(const fs::path& examples) {
    auto folder=GameBin().parent_path().parent_path()/"Mods/FirstSetting";
    fs::create_directories(folder.parent_path());
    fs::copy(examples/"FirstSetting",folder,fs::copy_options::recursive);
    auto ini=folder/"Camera.ini";
    auto original=ReadConfig(ini);
    auto pages=DiscoverMods();
    auto& page=Find(pages,L"example.firstsetting");
    assert(page.name==L"First Setting" && page.fields.size()==1);
    assert(page.fields.front().saved==1 && page.fields.front().label==L"Show Guide");
    assert(Commit(page,0,0));
    auto expected=original;
    expected.replace(expected.find("GuideEnabled=1"),14,"GuideEnabled=0");
    assert(ReadConfig(ini)==expected);
    auto again=DiscoverMods();
    auto& changed=Find(again,L"example.firstsetting");
    assert(!changed.fields.front().saved && Commit(changed,0,1));
    assert(ReadConfig(ini)==original);
}

void CheckUpgrade() {
    const auto bin=GameBin();
    auto old=bin/"reFramework/Mods/OldCamera";
    auto manifest=old/"reFramework.json";
    Put(manifest,R"({"id":"upgrade.old","name":"Old","config":{"file":"Camera.ini","section":"Camera"},"settings":[{"id":"Guide","default":true}]})");
    Put(old/"Camera.ini","[Camera]\nGuide=1\n");
    auto pages=DiscoverMods();
    assert(Find(pages,L"example.firstsetting").name==L"First Setting");
    auto& page=Find(pages,L"upgrade.old");
    assert(page.manifest==L"reFramework.json" && Commit(page,0,0));
    assert(ReadConfig(old/"Camera.ini")=="[Camera]\nGuide=0\n");
    Put(old/"reLink.json",R"({"id":"upgrade.new","name":"New","settings":[{"id":"Other","default":true}]})");
    assert(!Commit(page,0,1));
    pages=DiscoverMods();
    assert(Find(pages,L"upgrade.new").name==L"New");
    for (auto& item:pages) assert(item.id!=L"upgrade.old");
    auto loose=bin.parent_path().parent_path()/"Content/Paks/~mods";
    Put(loose/"Other.reFramework.json",R"({"name":"Earlier label"})");
    pages=DiscoverMods();
    assert(Find(pages,L"loose.other").name==L"Earlier label");

    auto portable=bin/"Sandbox";
    Put(portable/"reFramework.portable","1");
    const auto data=portable/"reFramework/Data";
    const auto profile=data/"Profiles/Testing";
    Put(data/"profile.txt","Testing\nTesting");
    Put(profile/"reFramework.library.txt","seed");
    auto previous=ReadProfiles(portable);
    assert(previous.current==L"Testing" && previous.home==data);
    assert(ReadConfig(LibraryFile(previous,false))=="seed");
    auto state=profile/"Local/mod-old/reFramework.state.json";
    Put(state,"{}");
    assert(StateFile(portable,portable/"reFramework/Mods/Example",L"old",false,true)==state);
    assert(StateFile(portable,portable/"reLink/Mods/Example",L"old",true,true)==state);
    assert(!fs::exists(portable/"reLink/Data"));
}

void CheckMetadata(const fs::path& examples) {
    auto root = GameBin().parent_path().parent_path() / "Content/Paks/~mods";
    auto file = root / "TravelOutfit_P.reLink.json";
    Put(root / "TravelOutfit_P.pak", "original");
    Put(root / "Other.pak", "other");
    Put(file, ReadConfig(examples / "ArchiveMetadata" / file.filename()));
    BeginLooseDiscovery();
    auto mods = DiscoverMods();
    auto& mod = Find(mods, L"loose.traveloutfit_p");
    assert(mod.DisplayName() == L"Travel Outfit" && mod.menuName.empty());
    assert(mod.name == L"Travel Outfit" && mod.icon == L"outfits" && mod.author == L"Example");
    assert(mod.version == L"1.2" && mod.description == L"A travel outfit for the party.");
    assert(Find(mods, L"loose.other").name == L"Other");
    auto next = mod;
    next.fields[0].saved = 0;
    assert(SaveManagement(mod, next));
    for (auto bad : {"{", R"({"name":"spoof","id":"spoof"})", R"({"name":"spoof","author":"<tag>"})",
                     R"({"management":{"type":"native"}})", R"({"config":{"file":"bad.ini"}})"}) {
        Put(file, bad);
        auto again = DiscoverMods();
        auto& item = Find(again, L"loose.traveloutfit_p");
        assert(item.DisplayName() == L"Travel Outfit" && item.fileStem == L"TravelOutfit_P");
        assert(item.name == L"TravelOutfit" && item.author.empty() && item.Managed() && !item.fields[0].saved);
    }
    Put(file, R"({"name":"New name"})");
    mods = DiscoverMods();
    auto& renamed = Find(mods, L"loose.traveloutfit_p");
    assert(renamed.name == L"New name" && !renamed.fields[0].saved && renamed.icon == L"outfits");
    assert(ReadConfig(root / "TravelOutfit_P.pak") == "original");
}
}

int main(int argc, char** argv) {
    assert(argc == 2);
    CheckSettings(argv[1]);
    CheckMetadata(argv[1]);
    CheckFirstSetting(argv[1]);
    CheckUpgrade();
    std::puts("Compact manifests, bindings, persistence, isolation, and archive metadata passed");
}
