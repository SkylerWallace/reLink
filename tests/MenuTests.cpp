// Exercise the real menu coordinator with synchronous, recycled test widgets.
// No game assets, hooks, Unreal installation, or live process are required.
#include "Menu.h"
#include "Startup.h"
#include "ReportDisplay.h"
#include "LiveSettings.h"
#include "ModBrowser.h"
#include "Libraries.h"
#include "Icons.h"
#include "NativeIcons.h"
static std::wstring drawnSprite;
#include "MenuKeys.h"
#include "MenuNames.h"
#include "KeyboardHints.h"
#include "MenuPad.h"
#include "SettingRows.h"
#include "RegisteredPages.h"
#include "Widgets.h"
#include "rebirth_addr.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

namespace {
using namespace settings::mcm;
using settings::ui::Obj;
Obj menu = 1;
constexpr Obj categoryImage = 9000;
int batchDepth{}, outerBatches{};
int rowDepth{}, rowPasses{};
Origin origin = Origin::Title;
constexpr Obj list = 2, options = 3, heading = 4, cell = 5;
int count, focus, writes, modCount = 1, headerCount, slot, scrollRows;
bool restartMode{}, inventory{}, nativeDialogs{};
constexpr auto warningName=L"GameplayEnhancement_EnemyDensity_P_Alternate_Version_With_A_Distinct_Suffix_To_Show_On_Focus";
settings::ui::Answer answer{};
void Reply(int choice) {
    const auto done = answer;
    assert(done);
    answer = nullptr;
    done(menu, choice);
}
int categoryRefreshes{}, optionRefreshes{}, valueControlLookups{};
std::wstring valueText, rowLabel, guide, helpText;
constexpr auto navigation = L"<button=decide>\u00a0Confirm    <button=cancel>\u00a0Back";
constexpr Obj titleBox = 89;
constexpr Obj valueBox = 90;
bool scrollAvailable = true;
int fieldCount = 3, settingRows;
float listOffset, panelY;
std::wstring activeName;
constexpr Obj choices = 10, gauge = 11;
int committedValue = -1;
bool denseSlider{};
int gaugeRefreshes{},gaugeChildren{},footerWrites{};
int optionCount, choiceCount, optionFocus, choiceFocus, commits, gaugeCount;
Obj wheelOwner{}, mouseOwner{};
int restores{}, restarts{};
bool ready = true, failNextRefresh, input = true;
std::wstring caption = L"Options", row;

bool browserTestWidgets{},fieldFixture{};
Event Category(Kind kind, int index) {
    const Obj widget = ((kind == SetupCategory && browserTestWidgets) || kind == SetupOption) ? 500 + index : cell;
    return {kind, menu, widget, list, options, index, count, optionCount, origin};
}

void Begin(int stock) {
    optionCount = 7;
    count = stock;
    focus = 0;
    assert(Before(Category(SetupCategory, 0)) == Action::Stock);
    assert(Before(Category(SelectCategory, 0)) == Action::Stock);
    AfterStock(Category(SelectCategory, 0));
}
}

namespace rebirth_addr {
LiveReadBatch::LiveReadBatch() { if (!rowDepth++) ++rowPasses; }
LiveReadBatch::~LiveReadBatch() { --rowDepth; }
}

namespace settings {
void Trace(const char*, ...) {}
namespace mcm {
void BootMods() noexcept {}
bool frameworkTest{}, browserTest{}, groupedTest{}, orderNamesTest{};
Favorites savedFavorites;
bool failFavorites{};
Favorites ReadFavorites() noexcept { return savedFavorites; }
bool SaveFavorites(const Favorites& before, const Favorites& next) noexcept {
    assert(before == savedFavorites);
    if (failFavorites) return false;
    savedFavorites = next;
    return true;
}
int applied{};
std::vector<size_t> lastOrder;
bool reportTest{},dialogButtonTest{};
void LibraryPage::Insert(Registry& mods) {
    if (!frameworkTest) return;
    Mod page;
    page.framework = true;
    if (browserTest) page.id = L"@framework";
    page.name = L"reLink Settings";
    page.fields = {{L"", L"External Mod Directory", L"Browse", Control::Dropdown, {L"Not configured"}}};
    page.fields.front().column=reportTest ? ActionKind::Apply : ActionKind::Folder;
    if (dialogButtonTest) {
        for (const auto* label:{L"Apply",L"Confirm",L"OK",L"Schedule",L"Custom",L"Run diagnostics"}) {
            Field button{L"",label,L"Test",Control::Dropdown,{label}};
            button.column=ActionKind::Apply;
            button.presentation=Presentation::Button;
            page.fields.push_back(button);
        }
    }
    if (reportTest) {
        page.fields.front().choices={L"Open Report..."};
        page.fields.front().directory=-5;
    }
    mods.insert(mods.begin(), page);
}
static bool cacheTest{};
static int schedules{};
namespace startup {
shader_cache::Rebuild ShaderRebuild(const wchar_t* owner,bool schedule) noexcept {
    assert(cacheTest && !wcscmp(owner,L"lighting"));
    if (schedule) ++schedules;
    return schedules ? shader_cache::Rebuild::Scheduled : shader_cache::Rebuild::Available;
}
bool safe{}, recoveryShown{};
uintptr_t recoveryOwner{};
bool Safe() noexcept { return safe; }
bool normalTitle{};
bool TitleReady() noexcept {
    if (!safe) normalTitle = true;
    return safe && !recoveryShown;
}
void ShowRecovery(uintptr_t owner) noexcept {
    assert(!recoveryShown);
    recoveryShown = true;
    recoveryOwner = owner;
}
int requestedReport{};
bool OpenSupportReport(const Registry&,double fps) noexcept {
    assert(fps==60.0);
    ++requestedReport;
    return true;
}
}
bool LibraryPage::Propose(const Field&, int, std::wstring&) { question = L"Add directory?"; return true; }
bool LibraryPage::Save(Registry& pages, std::wstring&) {
    auto& page = pages.front();
    page.fields = {
        {L"", L"Enable External Mods", L"", Control::Dropdown, {L"Off",L"On"}, 1,1},
        {L"", L"Add External Mod Directory", L"", Control::Dropdown, {L"Browse..."}}
    };
    page.fields[0].directory = -2;
    page.fields[1].directory = -1;
    page.fields[1].column=ActionKind::Folder;
    page.libraryPending = true;
    pages.resize(16);
    return true;
}
bool Reconcile(const Registry&, Registry&, size_t, std::wstring&) { return browserTest; }
void CacheManagement(const Mod&) {}
bool SaveOrder(Registry&,const std::vector<size_t>& order,bool,std::wstring&) {
    ++applied;
    lastOrder = order;
    return true;
}
bool ScheduleExit(bool restart) { assert(restart); ++restarts; return true; }
MenuInput mouseInput;
void ListenForMouse(Obj owner, bool arrows, bool slider) {
    mouseInput={arrows,slider};
    mouseOwner = owner;
    wheelOwner = arrows || slider ? owner : 0;
}
bool ScrollWheel(int delta,bool shift=false) {
    return SliderWheel(wheelOwner,mouseInput.Wheel(delta,120,shift));
}
static bool varyingOptions{},startupTest{};
bool RenameStandalone(Mod&,bool,std::wstring&) noexcept { assert(false); return false; }
static int clientSaves{};
bool SaveClientStartup(Mod& page,bool enabled) noexcept {
    assert(page.client && page.fields.size()==3);
    page.client.saved=enabled;
    ++clientSaves;
    return true;
}
void RefreshClientOptions(Mod& mod) {
    if (!varyingOptions) return;
    mod.fields[1].unavailable=!mod.fields[0].saved;
    if (mod.fields[1].unavailable) mod.tabs.clear();
    else mod.tabs={{L"first",L"First",L"",{2,0}},{L"second",L"Second",L"",{1}}};
}
bool RestoreAllDefaults(Mod& mod,const std::wstring& scope) noexcept {
    for (auto& field : mod.fields) if (field.Within(scope)) field.saved = field.initial;
    ++restores;
    return true;
}
static bool floatingAvailable{};
static int floatingAttempts{};
bool OpenSteamKeyboard(uintptr_t,bool) { ++floatingAttempts; return floatingAvailable; }
bool BindKeys(Obj) { return input; }
static int fieldReads{},discoveryReads{};
static bool modern{},nested{},longList{},radioTest{},tabTest{},overflowTabs{};
static bool bindingTest{},listening{};
static int bound=45;
static const RF_PageField bindingFields[]={
    {L"open",L"Open",L"Choose a shortcut.",RF_PAGE_KEYBOARD,nullptr,0,45,
        [](int code,const wchar_t*,wchar_t*,uint32_t){ if (code>=0) bound=code; return bound; }}
};
static bool layoutTest{},missingStrip{};
static const RF_TabbedSettingsPage tabProvider=[] {
    RF_TabbedSettingsPage page{};
    auto& api=page.base.base;
    api.base.size=sizeof(page);
    api.base.version=RF_SETTINGS_PAGE_V2;
    api.base.id=L"test";
    api.base.preferences=3;
    api.treeLabel=L"Sections";
    page.tabs=[](const wchar_t* path)->int{return !*path;};
    api.describe=[](const wchar_t* path,RF_EmitRow emit,void* context)->int {
        static const wchar_t* labels[]={L"Low",L"High"};
        RF_TreeRow first{L"audio",L"Audio",L"Open",RF_NODE_LINK};
        RF_TreeRow second{L"display",L"Display",L"Open",RF_NODE_LINK};
        if (*path) first={L"volume",L"Volume",L"Adjust",RF_NODE_CHOICE,2,labels};
        emit(context,&first);
        if (!*path || !wcscmp(path,L"audio")) emit(context,&second);
        if (!*path && overflowTabs) for (int i=2;i<9;++i) {
            auto name=L"section"+std::to_wstring(i);
            RF_TreeRow extra{name.c_str(),name.c_str(),L"Open",RF_NODE_LINK};
            emit(context,&extra);
        }
        return RF_TREE_OK;
    };
    return page;
}();
Registry FieldMods() { ++fieldReads; return DiscoverMods(); }
Registry DiscoverMods(bool) noexcept {
    ++discoveryReads;
    if (browserTest) {
        Registry many(18);
        for (int i=0;i<18;++i) {
            auto& m = many[i];
            m.id = L"example." + std::to_wstring(i);
            m.name = L"Example " + std::to_wstring(i);
            m.author = i == 3 ? L"Author" : L"";
            m.manager.type = Package::Archive;
            m.fields = {{L"@enabled",L"Enabled",L"",Control::Toggle,{L"Off",L"On"}},
                        {L"@order",L"Load Order",L"",Control::Slider,{}},
                        {L"@variant",L"Variant",L"",Control::Dropdown,{L"A",L"B"}}};
            m.fields[0].command = Command::Enabled;
            m.fields[0].presentation = Presentation::Switch;
            m.fields[0].apply = Apply::Restart;
            m.fields[0].active = m.fields[0].saved = i != 17;
            m.fields[1].command = Command::Order;
            m.fields[1].saved = i;
            m.fields[2].command = Command::Variant;
        }
        if (groupedTest) {
            many.resize(5);
            for (int i=0; i<5; ++i) {
                many[i].manager.type = i==2 ? Package::Blueprint : Package::Native;
                many[i].manager.phase = i%2 ? RF_UI_READY : RF_GAME_READY;
            }
            return many;
        }
        if (orderNamesTest) {
            many[10].fileStem=L"z852_RenegadeCollar_EC_RubberCollar_P";
            many[10].menuName=labels::Words(many[10].fileStem,true);
            many[11].fileStem=std::wstring(100,L'W')+L"_End_P";
            many[11].menuName=labels::Words(many[11].fileStem,true);
        }
        many[2].manager.requiresIds = {many[0].id};
        return many;
    }
    Mod mod;
    mod.name = L"Sample Mod";
    mod.fields = {
        {L"hints", L"Hints", L"Tips", Control::Toggle, {L"Off",L"On"}, 1,1},
        {L"volume", L"Volume", L"Slider", Control::Slider, {L"0",L"1",L"2"}, 1,1},
        {L"theme", L"Theme", L"Color", Control::Dropdown, {L"A",L"B",L"C"}, 0,0}
    };
    if (denseSlider) {
        auto& volume=mod.fields[1];
        for (int i=3;i<=500;++i) volume.choices.push_back(std::to_wstring(i));
        volume.saved=volume.active=254;
    }
    if (radioTest) {
        mod.fields[2].presentation=Presentation::Radio;
        mod.fields[2].confirmNondefault=true;
    }
    if (longList) {
        auto& f=mod.fields[2];
        f.presentation=Presentation::Search;
        for (int i=3;i<30;++i) f.choices.push_back(L"Item "+std::to_wstring(i));
        f.saved=24;
    }
    if (modern) {
        auto& f=mod.fields;
        f[0].presentation=Presentation::Switch;
        f[1].presentation=Presentation::Number;
        f[1].parent=0;
        f[1].required=1;
        f[2].presentation=Presentation::Search;
        f[2].group=L"Optional";
        f.push_back({L"text",L"Text",L"Caption",Control::Dropdown,{L"Default"}});
        f.back().presentation=Presentation::Text;
    }
    if (nested) {
        mod.fields[1].page=L"Gear/Stats";
        mod.fields[2].page=L"Gear/Colors";
    }
    mod.readOnly = inventory;
    if (inventory) mod.fields[0].label=warningName;
    if (tabTest) mod.provider=&tabProvider.base.base.base;
    if (cacheTest) {
        static const RF_PageField rebuild{L"rebuild",nullptr,nullptr,RF_PAGE_REBUILD_SHADER_CACHE};
        static const RF_SettingsPage page{sizeof(RF_SettingsPage),RF_SETTINGS_PAGE_V1,L"lighting",L"Lighting",
            L"Adjust lighting",L"Author",L"1",L"graphics",&rebuild,0,1,
            [](int*,uint32_t){return 1;},[](const int*,const int*,uint32_t){return 1;}};
        mod.fields.clear();
        mod.provider=&page;
        return {mod};
    }
    if (bindingTest) {
        static RF_SettingsPage page{};
        page.fields=bindingFields;
        page.count=1;
        mod.provider=&page;
        mod.fixedStartup=mod.vortex=true;
        mod.fields[0]=pages::MakeField(bindingFields[0],true);
    }
    if (startupTest) {
        mod.client={L"test",true,true};
        mod.fileStem=blueprint::commandPlugin;
    }
    if (layoutTest) {
        mod.thumbnail=42;
        mod.fields[0].presentation=Presentation::Checkbox;
        mod.tabs={{L"first",L"First",L"",{2,0}},{L"second",L"Second",L"",{1}}};
    }
    if (fieldFixture) {
        mod.fields.front().apply=Apply::Live;
        mod.id = L"example.field";
        mod.thumbnail=42;
    }
    if (restartMode) mod.fields[1].apply = Apply::Restart;
    const auto templates = mod.fields;
    while (static_cast<int>(mod.fields.size()) < fieldCount)
        mod.fields.push_back(templates[mod.fields.size() % templates.size()]);
    Registry mods(modCount, mod);
    if (startupTest) {
        Mod dependent;
        dependent.name=L"Party Mod Manager";
        dependent.client={L"party",true,true,true};
        mods.push_back(dependent);
        dependent.name=L"Disabled dependency";
        dependent.client.saved=dependent.client.active=false;
        mods.push_back(dependent);
    }
    for (int i = 1; i < modCount; ++i) {
        mods[i].name = L"Mod " + std::to_wstring(i);
        mods[i].icon = i==11 ? L"native:U_Icon_Costume" : L"music";
        mods[i].fields.resize(1);
    }
    return mods;
}
bool Commit(Mod& mod, int index, int value) noexcept {
    if (bindingTest) return pages::Action(mod.fields[index],bindingFields[index],value,nullptr);
    assert(mod.Contains(index) && mod.fields[index].Contains(value));
    mod.fields[index].saved = value;
    if (varyingOptions) return true;
    committedValue = value;
    ++commits;
    return true;
}
}
namespace ui {
std::wstring KeyboardLabel(Obj,int code,const std::wstring& fallback) {
    return code=='W' ? L"\uF257" : fallback;
}
std::wstring KeyboardWarning(Obj owner,int code) {
    assert(owner==menu);
    return hotkeys::Warning(code=='W',L"Move Character Forward");
}
void CaptureBinding(bool active) { mcm::listening=active; }
bool acceptRight{};
bool NativeAcceptRight() { return acceptRight; }
std::wstring confirmLabel,confirmationText;
bool Question(Obj owner, const wchar_t* message, const wchar_t*, const wchar_t* confirm, Answer callback) {
    confirmationText=message;
    confirmLabel = confirm ? confirm : L"";
    if (!nativeDialogs) return false;
    assert(owner == menu && !answer);
    answer = callback;
    return true;
}
bool InDialog(Obj owner) { return owner == menu && answer != nullptr; }
std::wstring searchText;
int matches=-1,eligible=-1;
bool SearchBar::Show(Obj owner,float,float,const wchar_t* hint,const std::wstring& query,int found,int total) {
    assert(owner==menu && hint && *hint && found>=0 && found<=total);
    panel=998;
    searchText=query;
    matches=found;
    eligible=total;
    return true;
}
void SearchBar::Clear() { panel=0; matches=eligible=-1; searchText.clear(); }
DresscodeState InspectDresscode(Obj) { return DresscodeState::NoReunion; }
std::wstring fieldHelp;
void FieldHelp::Show(Obj,const std::wstring& value) {
    assert(fieldFixture);
    fieldHelp=value;
}
void FieldHelp::Clear() { fieldHelp.clear(); }
void Footer::Show(Obj, const wchar_t* keys) { ++footerWrites; guide = label = keys; }
void Footer::Clear() { guide.clear(); label.clear(); }
std::wstring noticeText;
void Notice(Obj, Obj& widget, const wchar_t* label, bool light) {
    noticeText=label ? label : L"";
    if (label) assert(light == (origin == mcm::Origin::System));
    widget = label ? 100 : 0;
}
Obj Child(Obj widget, int i) { if (widget==gauge) ++gaugeChildren; return widget == gauge && i < gaugeCount ? cell : 0; }
bool Move(Obj widget, float, float) { return widget != 0; }
bool ScrollRegion::Fit(Obj widget, int rows, int capacity, ScrollSide side) {
    assert((widget == ::list || widget == options) && capacity > 0);
    assert(side == (widget == options ? ScrollSide::Right : ScrollSide::Left));
    if (rows <= capacity) return true;
    if (!scrollAvailable) return false;
    list = widget;
    (widget == options ? settingRows : scrollRows) = capacity;
    return true;
}
bool ScrollRegion::Offset(float& value) const {
    value = list == options ? listOffset : 0;
    return true;
}
void ScrollRegion::Resume(float) const {}
int wrapSnaps{};
void ScrollRegion::Snap(bool end) const { wrapSnaps+=end ? 1 : 10; }
void ScrollRegion::Report(int) const {}
bool ScrollRegion::Restore() {
    if (list == options) settingRows = 0;
    if (list == ::list) scrollRows = 0;
    list = 0;
    return true;
}
bool EditorReady() { return true; }
bool Panel(Obj widget, bool show, float y) {
    if (show) panelY = y;
    return widget != 0;
}
bool Bound(Obj widget, const char*, Obj, const char*) { return widget != 0; }
bool Ready() { return ready; }
report::FrameSample SampleGameFrames() noexcept {
    static int calls{};
    ++calls;
    return {calls*120,std::chrono::steady_clock::time_point{}+std::chrono::seconds(calls*2)};
}
bool IsA(Obj widget, const char*) { return widget != 0; }
Obj Find(Obj widget, const char* name) {
    if (!widget) return 0;
    if (!std::strcmp(name,"Icon_SystemCategory")) return categoryImage;
    if (!std::strcmp(name,"Txt_Title")) return titleBox;
    if (!std::strcmp(name,"Txt_AbilityName")) { ++valueControlLookups; return valueBox; }
    if (!std::strcmp(name, "Txt_MainTitle")) return heading;
    if (!std::strcmp(name, "LeftMenu_ScrollBox")) return list;
    if (!std::strcmp(name, "SettingList")) return options;
    if (!std::strcmp(name, "SelectList")) return choices;
    if (!std::strcmp(name, "Gauge")) return gauge;
    return cell;
}
bool ReadText(Obj widget, wchar_t* value, int capacity) {
    assert(widget == heading);
    return !wcscpy_s(value, capacity, caption.c_str());
}
std::wstring tracked,trail,sectionTitle;
bool SetPath(Obj text,const std::vector<std::wstring>& parts,bool banner) {
    auto path=CompactPath(parts,[](const auto&){return true;});
    if (!banner) sectionTitle=path;
    return SetText(text,path.c_str());
}
bool shortenLabel{};
std::wstring HeaderTitle(const mcm::Mod& mod) { return mod.DisplayName(); }
bool CategoryLabel(Obj text,const std::wstring& label,bool& shortened) {
    shortened=shortenLabel;
    return SetText(text,shortened ? L"Short..." : label.c_str());
}
bool SettingLabel(Obj widgetCell,const std::wstring& label,bool,bool& shortened) {
    return CategoryLabel(Find(widgetCell,"Txt_Title"),label,shortened);
}
void TrackTitle(Obj, const std::wstring& full) { tracked=full; }
void RecycleTitle(Obj) { tracked.clear(); }
bool SetText(Obj widget, const wchar_t* value) {
    if (widget==99) trail=value;
    if (widget == titleBox) rowLabel = value;
    if (widget == valueBox) valueText = value;
    (widget == heading ? caption : row) = value;
    return true;
}
int ReadIcon(Obj) { return 0; }
void RestoreCategoryImage(Obj) { drawnSprite.clear(); }
bool SetCategoryImage(Obj, Obj icon, int index, int, const wchar_t* path) {
    drawnSprite=path ? path : L"";
    assert(icon == categoryImage && batchDepth > 0);
    slot = index;
    return true;
}
bool splitVisible{};
void TabStrip::Clear() { *this={}; }
void TabStrip::Prompts(bool,bool) {}
bool TabStrip::Scroll(float position,bool) { offset=target=Clamp(position);return true; }
bool TabStrip::Show(Obj,const mcm::Mod& links,int index,bool,bool) {
    if (mcm::missingStrip) return false;
    panel=997;
    count=int(links.fields.size());
    active=index;
    return true;
}
void SplitPreview::Recycle(Obj) {}
bool SplitPreview::FitCell(Obj) { return true; }
int splitIndex=-1,splitDraft=-1;
bool SplitPreview::Open(Obj,const mcm::Mod&,const std::wstring&) {
    assert(!splitVisible);
    panel=98;
    splitVisible=true;
    return true;
}
void SplitPreview::Clear(Obj) { panel=0; splitVisible=false; }
bool SplitPreview::Update(Obj,const mcm::Mod&,int index,int draft) {
    splitIndex=index;
    splitDraft=draft;
    return true;
}
bool ShowHeader(Obj, const mcm::Mod& mod, Obj (&widgets)[5], bool light,bool field,bool) {
    assert(light == (origin == mcm::Origin::System));
    assert(!field || light);
    widgets[4]=field ? 101 : 0;
    assert(!widgets[0] && !headerCount);
    activeName = mod.name;
    ++headerCount;
    widgets[0] = 99;
    return true;
}
void ChoiceBar::Clear() {}
void ChoiceBar::Draw(Obj,Obj,int first,int shown,int total,float) {
    assert(first>=0 && first+shown<=total && shown==6);
}
bool dropdownArrow{};
ValueStyle lastStyle{};
bool customValue{};
bool ControlValue(Obj widget,ValueStyle style,const std::wstring& captionText,bool) {
    customValue=true;
    lastStyle=style;
    dropdownArrow=style==ValueStyle::Dropdown;
    return SetText(Find(widget,"Txt_AbilityName"),captionText.c_str());
}
bool LabelIcon(Obj,const wchar_t* path,bool) { customValue=dropdownArrow=false; return path!=nullptr; }
bool ChoiceIcon(Obj,const wchar_t*) { return true; }
mcm::ActionKind lastColumn{};
int dialogLine=-1;
bool ActionValue(Obj widget,mcm::ActionKind kind,const std::wstring& captionText,bool,int line) {
    dialogLine=line;
    lastColumn=kind;
    return SetText(Find(widget,"Txt_AbilityName"),captionText.c_str());
}
void VortexBadge(Obj) {}
bool Indicator(Obj,mcm::Presentation,bool,bool) { return true; }
void Preview(Obj,const mcm::Mod&,Obj&,const std::wstring&) {}
void RemoveHeader(Obj (&widgets)[5]) {
    assert(widgets[0] == 99 && headerCount == 1);
    --headerCount;
    widgets[0] = widgets[4] = 0;
}
void Dim(Obj,bool) {}
RowStyle rowStyle{};
WidgetBatch::WidgetBatch() {
    if (!batchDepth++) ++outerBatches;
}
WidgetBatch::~WidgetBatch() { --batchDepth; }
int actionFocus = -1, ranks[64]{};
bool failComposition{};
bool PaintedBounds(Obj widget, Bounds& bounds) {
    if (widget==998) bounds={100,50,620,44,1};
    else if (widget==997) bounds={100,100,1296,overflowTabs ? 76.f : 60.f,1};
    else if (widget == list) bounds = {200,100,600,14*65,1.25f};
    else if (widget == menu) bounds = {0,0,1500,1200,1.25f};
    else if (widget == options) bounds = {200,100,600,12 * 65,1.25f};
    else if (widget >= 500 && widget < 564)
        bounds = {200,100 + 65.f * (widget-500) - listOffset*1.25f,580,65,1.25f};
    else return false;
    return true;
}
std::wstring orderNames[64];
bool ActionRow(Obj widget, int line, RowStyle style, int rank, const std::wstring& text,const wchar_t*,bool scrollName) {
    assert(rowDepth > 0);
    assert(widget >= 500 && line >= 0 && line < 64 && !text.empty());
    if (style == RowStyle::Heading) assert(rank == 0);
    orderNames[line]=scrollName ? text : L"";
    ranks[line] = rank;
    rowStyle = style;
    return !failComposition;
}
void FocusActionRow(Obj owner, int line) { assert(owner == options); actionFocus = line; }
void RestoreActionRow(Obj) {}
void RestoreActionRows() { actionFocus = -1; rowStyle = RowStyle::Default; }
bool Visibility(Obj, uint8_t) { return true; }
bool SetHelp(Obj, const wchar_t* value) {
    helpText = value;
    for (const auto* instruction : {L"Up/down", L"Left/right", L"wheel", L"Confirm to", L"Back to", L"<button="})
        assert(helpText.find(instruction) == std::wstring::npos);
    return true;
}
bool Count(Obj scroller, int size) {
    if (scroller == options || scroller == choices || scroller == gauge) {
        auto kind = scroller == options ? mcm::SetupOption :
                    scroller == choices ? mcm::SetupChoice : mcm::SetupGauge;
        (scroller == options ? optionCount : scroller == choices ? choiceCount : gaugeCount) = size;
        for (int i = 0; i < size; ++i) mcm::Before(Category(kind, i));
        return true;
    }
    assert(scroller == list);
    ++writes;
    count = size;
    // SetItemCount may immediately rebuild the list before returning.
    for (int i = 0; i < count; ++i) {
        const auto event = Category(SetupCategory, i);
        if (mcm::Before(event) == mcm::Action::Style) mcm::Style(event);
    }
    return true;
}
bool Refresh(Obj widget) {
    if (widget == gauge) ++gaugeRefreshes;
    if (widget == options) ++optionRefreshes;
    if (widget == list) ++categoryRefreshes;
    if (!failNextRefresh) return true;
    failNextRefresh = false;
    return false;
}
bool Select(Obj scroller, int index) {
    if (scroller == options || scroller == choices) {
        assert(index >= 0 && index < (scroller == options ? optionCount : choiceCount));
        (scroller == options ? optionFocus : choiceFocus) = index;
        mcm::Before(Category(scroller == options ? mcm::SelectOption : mcm::SelectChoice, index));
        return true;
    }
    assert(scroller == list && index >= 0 && index < count);
    focus = index;
    mcm::Before(Category(mcm::SelectCategory, index));
    return true;
}
}
}

int main() {
    {
        settings::mcm::KeyboardRequest request;
        request.Start(1);
        assert(!request.Retry(1000,false,true));
        assert(request.Retry(1001,false,true));
        assert(!request.Retry(2001,false,true) && !request.deadline);
        request.Start(3000);
        assert(!request.Retry(3050,true,true) && !request.deadline);
        assert(!request.Retry(4300,false,true)); // Dismissal cannot reopen it.
        request.Start(5000);
        assert(!request.Retry(6000,false,false) && !request.deadline);
    }
    {
        settings::mcm::SliderPad slider;
        assert(slider.Sample(false,true,0)==0);
        assert(slider.Sample(false,false,1)==0);
        assert(slider.Sample(false,true,2)==1);
        assert(slider.Sample(false,true,3)==0);
        assert(slider.Sample(false,true,332)==1);
        assert(slider.Sample(false,true,333)==0);
        assert(slider.Sample(true,false,340)==-1);
        assert(slider.Sample(false,false,350)==0);
        assert(slider.Sample(true,false,360)==-1);
        assert(slider.Sample(false,false,370,true,false)==10);
        assert(slider.Sample(false,false,400,true,false)==0);
        assert(slider.Sample(false,false,700,true,false)==10);
        assert(slider.Sample(true,false,730,true,false)==0);
        assert(slider.Sample(false,false,750,false,true)==-10);
    }
    {
        MenuPad pad;
        unsigned buttons{};
        bool connected=true, fallbackConnected=true;
        int reads{}, step{};
        auto native=[&](unsigned& mask) { mask=buttons; return connected; };
        auto fallback=[&](unsigned& mask) { ++reads; mask=MenuPad::left; return fallbackConnected; };
        assert(pad.Sample(native,fallback,true,0,step) && !step && !reads);
        buttons=MenuPad::right;
        assert(pad.Sample(native,fallback,true,5,step,buttons) && step==1);
        assert(pad.Sample(native,fallback,true,16,step) && !step); // timer after OnKey
        assert(pad.Sample(native,fallback,true,335,step) && step==1);
        assert(pad.Sample(native,fallback,true,336,step,buttons,true) && !step);
        buttons=MenuPad::up;
        assert(pad.Sample(native,fallback,false,350,step) && !step); // list owns vertical input
        assert(pad.Sample(native,fallback,true,375,step) && step==10);
        assert(pad.Sample(native,fallback,true,376,step,buttons) && !step && !reads);
        connected=false;
        assert(pad.Sample(native,fallback,true,400,step) && step==-1 && reads==1);
        assert(!pad.Sample(native,fallback,true,410,step,MenuPad::right) && !step);
        fallbackConnected=false;
        assert(!pad.Sample(native,fallback,true,420,step,MenuPad::left) && !step);
        connected=true;
        assert(pad.Sample(native,fallback,true,440,step) && !step); // held during reconnect
        assert(pad.Sample(native,fallback,true,455,step,buttons) && step==10);
    }
    {
        using namespace settings::mcm;
        Registry entries(2);
        auto& pack=entries.front();
        pack.id=L"sample";
        pack.name=L"Example Loader";
        pack.manager.type=Package::Native;
        pack.manager.dualBinary=L"example.dll";
        pack.fields.resize(2);
        pack.fields.front().command=Command::Enabled;
        pack.fields.front().saved=pack.fields.front().active=1;
        RF_SettingsPage provider{};
        provider.id=L"Sample";
        auto& page=entries.back();
        page.id=L"@sample";
        page.name=L"Example";
        page.icon=L"native:U_Icon_Costume";
        page.provider=&provider;
        page.fields.resize(3);
        page.fields[0].apply=Apply::Live;
        pages::LinkMenuPages(entries);
        assert(pack.DisplayName()==L"Example" && page.attachedPage && pack.menuPage==1);
        assert(pack.icon==page.icon);
        pack.icon=L"outfits";
        pages::LinkMenuPages(entries);
        assert(pack.icon==L"outfits");
        Browser menuList;
        menuList.favorites.insert(page.id);
        menuList.Build(entries);
        assert(menuList.rows.size()==1 && menuList.Favorite(pack));
        auto joined=pages::JoinedView(pack,page);
        assert(joined.manager.first==3 && joined.fields.size()==5 &&
               joined.fields[3].command==Command::Enabled);
        assert(pack.manager.first==0 && pack.fields.size()==2 && page.fields.size()==3);
        {
            auto locked=entries;
            auto& external=locked[0];
            external.manager.type=Package::External;
            external.proxy={L"dsound.dll",L"",true};
            external.readOnly=external.vortex=true;
            external.fields.resize(1);
            external.name=L"Manifest name";
            external.menuName.clear();
            pages::LinkMenuPages(locked);
            const auto view=pages::JoinedView(external,locked[1]);
            SettingRows visible;
            visible.Build(view);
            assert(external.menuPage==1 && !CanToggle(external) && EnabledPackage(external));
            assert(view.StartupLocked() && view.vortex && !view.readOnly && view.name==external.name);
            assert((visible.items==std::vector<int>{3,SettingRows::divider,0,1,2}));
        }
        SettingRows rows;
        rows.Build(joined);
        assert((rows.items==std::vector<int>{3,SettingRows::divider,0,1,2}));
        RF_SettingsPageV2 tree{};
        tree.base.version=RF_SETTINGS_PAGE_V2;
        tree.base.preferences=1;
        tree.treeLabel=L"Settings";
        joined.provider=&tree.base;
        rows.Build(joined);
        assert((rows.items==std::vector<int>{3,SettingRows::divider,0,SettingRows::linkBase,1,2}));
        tree.base.preferences=3;
        rows.Build(joined);
        assert((rows.items==std::vector<int>{3,SettingRows::divider,0,1,2,SettingRows::linkBase}));
        assert(rows.LinkCaption(SettingRows::linkBase)==L"Open");
        Mod nestedPage;
        nestedPage.fields.resize(3);
        nestedPage.fields[1].page=L"Camera";
        nestedPage.fields[2].page=L"Camera/Framing";
        nestedPage.fields[2].parent=0;
        nestedPage.fields[2].required=1;
        rows.Build(nestedPage);
        assert(rows.LinkCaption(SettingRows::linkBase)==L"1 setting");
        nestedPage.fields[0].saved=1;
        rows.Build(nestedPage);
        assert(rows.LinkCaption(SettingRows::linkBase)==L"2 settings");
        nestedPage.fields[2].unavailable=true;
        rows.Build(nestedPage);
        assert(rows.LinkCaption(SettingRows::linkBase)==L"1 setting");
        rows.Build(pack);
        assert((rows.items==std::vector<int>{0}));
        menuList.field=true;
        menuList.mode=Browser::Live;
        menuList.Build(entries);
        assert(menuList.rows.size()==3 && menuList.rows[2]==0);
        provider.id=L"Unrelated";
        pages::LinkMenuPages(entries);
        assert(!page.attachedPage && pack.menuPage<0);
        entries.pop_back(); // A disabled package did not register a settings page.
        pack.fields.front().saved=pack.fields.front().active=0;
        pages::LinkMenuPages(entries);
        menuList.field=false;
        menuList.mode=Browser::Disabled;
        menuList.Build(entries);
        assert(menuList.rows.size()==1 && menuList.At(0)==0 && menuList.Favorite(pack));
        assert(pack.DisplayName()==L"Example" && pack.fields.front().command==Command::Enabled);
    }
    settings::ui::OrderChoices buttons{{{100,30,400,40},{100,80,400,40},{100,130,400,40}}};
    assert(buttons.Hit(200,50) == 0 && buttons.Hit(200,100) == 1 && buttons.Hit(200,150) == 2);
    assert(buttons.Hit(55,100) == -1 && buttons.Hit(200,73) == -1);
    buttons.rows[1].y = 60;
    assert(buttons.Hit(200,65) == -1);
    buttons.rows[1] = {};
    assert(buttons.Hit(200,150) == -1);
    using settings::ui::FooterLayout;
    using settings::ui::GlassLayout;
    float offset=-14,span=-14;
    GlassLayout::InsetAxis(offset,span,true,0);
    assert(offset==0 && span==0);
    offset=12; span=120;
    GlassLayout::InsetAxis(offset,span,false,.5f);
    assert(offset==12 && span==92);
    assert(GlassLayout::y+GlassLayout::inset<110);
    assert(GlassLayout::y+GlassLayout::height-GlassLayout::inset>180);
    using settings::ui::FieldHelp;
    assert(FieldHelp::x+FieldHelp::width<FooterLayout::Fit(0).StripLeft());
    assert(FieldHelp::top+FieldHelp::lineHeight==FooterLayout::top);
    const auto single = FooterLayout::Fit(100), pair = FooterLayout::Fit(300);
    assert(FooterLayout::Fit(1320,true).width==1320 && FooterLayout::Fit(1320).width==970);
    assert(FooterLayout::Fit(3000,true).StripLeft()>0);
    assert(single.Left() > pair.Left() && single.StripLeft() > pair.StripLeft());
    for (auto layout : {single, pair, FooterLayout::Fit(0), FooterLayout::Fit(2000)}) {
        assert(layout.Left() + layout.width * layout.scale == 1860.f);
        assert(layout.StripLeft() < layout.Left() && layout.StripLeft() > 940.f);
    }
    assert(OptionsOrigin("GameInstance_2147482461")==Origin::Title);
    assert(OptionsOrigin("GameInstance_")==Origin::Unknown);
    assert(OptionsOrigin("GameInstance_1_extra")==Origin::Unknown);
    assert(OptionsOrigin("OtherGameInstance_1")==Origin::Unknown);
    assert(OptionsOrigin("EndGameInstance_2147482461")==Origin::Title);
    assert(OptionsOrigin("BP_EndGameInstance_C_2147482461")==Origin::Title);
    assert(OptionsOrigin("MenuRenderingWorld")==Origin::System);
    assert(OptionsOrigin("BP_EndGameInstance_C_")==Origin::Unknown);
    assert(OptionsOrigin("Fake_BP_EndGameInstance_C_1")==Origin::Unknown);
    assert(OptionsOrigin("BP_EndGameInstance_C_123_extra")==Origin::Unknown);
    optionCount = 7;
    count = 7;
    origin=OptionsOrigin("BP_EndGameInstance_C_2147482461");
    auto event = Category(SelectCategory, 0);
    assert(CanAttach(event));
    event.origin = Origin::Unknown;
    assert(!CanAttach(event));
    assert(Before(event) == Action::Stock);
    event.origin = Origin::System;
    assert(CanAttach(event));
    event.origin = Origin::Title;
    event.options = event.categories;
    assert(!CanAttach(event));
    event.options = options;
    event.left = -1;
    assert(!CanAttach(event));

    ready = false;
    Begin(7);
    assert(writes == 0);
    ready = true;
    input = false;
    Begin(7);
    assert(writes == 0);
    input = true;
    // Safe Mode without the stock title callback must never stage the
    // saved loadout as a restart. Only title Options can offer recovery.
    startup::safe = true;
    origin = Origin::System;
    Begin(7);
    assert(count == 7 && writes == 0 && !startup::recoveryShown);
    origin = Origin::Title;
    Begin(7);
    assert(count == 7 && writes == 0 && startup::recoveryOwner == menu);
    Begin(7);
    assert(count == 7 && writes == 0);
    startup::safe = false;
    assert(!startup::normalTitle);
    for (int stock : {7, 7, 8, 12}) {
        // Reopen the same instance with seven categories, then simulate
        // fresh instances on builds with additional native categories.
        origin = stock == 8 ? Origin::System : Origin::Title;
        if (stock != 7) menu = 100 + stock;
        Begin(stock);
        assert(startup::normalTitle);
        assert(count == stock + 1 && row == L"Mods");
        const int before = writes;
        // The native game also issues setup at zero with the *old*
        // extended count before reinstalling its stock count.
        assert(Before(Category(SetupCategory, 0)) == Action::Stock);
        assert(Before(Category(SetupCategory, stock)) == Action::Style);
        AfterStock(Category(SelectCategory, 0));
        assert(writes == before);
        for (int i = 0; i < stock; ++i) {
            assert(Before(Category(SetupCategory, i)) == Action::Stock);
            assert(Before(Category(SelectCategory, i)) == Action::Stock);
            assert(Before(Category(PressCategory, i)) == Action::Stock);
        }
        assert(Before(Category(SelectCategory, stock)) == Action::Consume);
        // Count synchronously calls back into Before and Style for each
        // recycled row. None should start a second reflection lifetime.
        const int opening = outerBatches;
        assert(Before(Category(PressCategory, stock)) == Action::Open);
        assert(batchDepth == 0 && outerBatches == opening + 1);
        assert(count == 1 && focus == 0 && caption == L"Mods");
        assert(row == L"No mod settings available");
        assert(!PageKey(menu + 1, true, false));
        assert(PageKey(menu, false, false));
        assert(PageKey(menu, true, true));
        assert(count == 1);
        const int closing = outerBatches;
        assert(PageKey(menu, true, false));
        assert(batchDepth == 0 && outerBatches == closing + 1);
        assert(count == stock + 1 && focus == stock && caption == L"Options");
        assert(!PageKey(menu, true, false));
        assert(Before(Category(PressCategory, stock)) == Action::Open);
        assert(Before(Category(PressCategory, 0)) == Action::Back);
        assert(count == stock + 1 && focus == stock);
        for (auto kind : {SetupOption, SelectOption, PressOption})
            assert(Before(Category(kind, 0)) == Action::Stock);
    }
    failNextRefresh = true;
    Begin(7);
    assert(count == 7 && focus == 0 && caption == L"Options");
    assert(Before(Category(PressCategory, 0)) == Action::Stock);
    EnableEditor(true);
    menu = 200;
    const int beforeOptions=discoveryReads;
    Begin(7);
    assert(discoveryReads==beforeOptions);
    assert(Before(Category(PressCategory, 7)) == Action::Open);
    assert(discoveryReads==beforeOptions+1);
    assert(row == L"Sample Mod");
    assert(guide == navigation);
    assert(Before(Category(PressCategory, 0)) == Action::Consume);
    assert(optionCount == 3 && optionFocus == 0);
    assert(guide.find(navigation) != std::wstring::npos && guide.find(L"Reset All") != std::wstring::npos);
    Before(Category(SetupOption,0));
    assert(helpText == L"Tips" && settings::ui::dropdownArrow);
    Before(Category(SetupOption,1));
    assert(!settings::ui::dropdownArrow);
    assert(!settings::ui::customValue && valueText==L"1");
    Before(Category(SetupOption,2));
    assert(settings::ui::dropdownArrow);
    settings::ui::shortenLabel=true;
    Before(Category(SetupOption,0));
    assert(settings::ui::tracked==L"Hints");
    Before(Category(SelectOption,1));
    assert(settings::ui::tracked.empty());
    assert(settings::ui::actionFocus==-1);
    Before(Category(SelectOption,0));
    assert(settings::ui::actionFocus==-1);
    assert(settings::ui::tracked==L"Hints");
    settings::ui::shortenLabel=false;
    Before(Category(SetupOption,0));
    assert(settings::ui::tracked.empty());
    assert(EditorKey(menu,"G",false) && choiceCount == 2 && guide == navigation);
    assert(PageKey(menu,true,false));
    assert(Before(Category(PressOption, 0)) == Action::Consume);
    assert(choiceCount == 2 && choiceFocus == 1);
    assert(guide.find(L"<button=vert>") == 0 && guide.find(L"Reset") == std::wstring::npos);
    assert(Before(Category(SelectChoice, 0)) == Action::Consume);
    assert(PageKey(menu, true, false));
    assert(commits == 0 && optionFocus == 0);
    assert(Before(Category(PressOption, 0)) == Action::Consume);
    assert(Before(Category(PressChoice, 0)) == Action::Consume);
    assert(commits == 1 && optionFocus == 0);
    assert(Before(Category(PressOption, 1)) == Action::Consume);
    assert(gaugeCount == 2 && wheelOwner == menu);
    assert(guide.find(L"<button=horz>") == 0 && guide.find(navigation) != std::wstring::npos);
    assert(guide.find(L"Shift + Mouse Wheel")!=guide.npos && guide.find(L"<button=vert>")==guide.npos);
    assert(!SliderWheel(menu + 1, 1));
    assert(SliderWheel(menu, 0) && SliderWheel(menu, -1));
    assert(EditorKey(menu, "Gamepad_DPad_Right", false));
    assert(guide.find(L"<button=vert>")!=guide.npos && guide.find(L"Shift")==guide.npos);
    const int controllerWrites=footerWrites;
    assert(EditorKey(menu, "Gamepad_DPad_Left", true));
    KeyboardMouseInput(menu+1);
    assert(footerWrites==controllerWrites);
    KeyboardMouseInput(menu);
    assert(footerWrites==controllerWrites+1 && guide.find(L"Shift + Mouse Wheel")!=guide.npos);
    KeyboardMouseInput(menu);
    assert(footerWrites==controllerWrites+1);
    assert(EditorKey(menu, "Gamepad_FaceButton_Bottom", true) && commits == 1);
    assert(SliderWheel(menu, 1));
    assert(Before(Category(SelectOption, 2)) == Action::Consume && optionFocus == 1);
    assert(!EditorKey(menu + 1, "Gamepad_LeftStick_Right", false));
    assert(EditorKey(menu, "Gamepad_LeftStick_Right", false));
    assert(EditorKey(menu, "Gamepad_LeftStick_Left", false));
    assert(PageKey(menu, true, false) && commits == 1 && optionFocus == 1);
    assert(!wheelOwner && !SliderWheel(menu, 1));
    assert(Before(Category(PressOption, 2)) == Action::Consume);
    assert(choiceFocus == 0 && choiceCount == 3);
    assert(Before(Category(PressChoice, 8)) == Action::Consume && commits == 1);
    assert(Before(Category(PressChoice, 2)) == Action::Consume && commits == 2);
    assert(optionFocus == 2);
    assert(PageKey(menu, true, false) && optionCount == 7 && focus == 0 && count == 1);
    assert(PageKey(menu, true, false) && focus == 7 && count == 8);
    assert(guide.empty());
    assert(Before(Category(PressOption, 0)) == Action::Stock);
    assert(Before(Category(PressChoice, 0)) == Action::Stock);
    assert(CategoryIcon(L"camera", 6) == 7 && CategoryIcon(L"unknown", 6) == 6);
    assert(CategoryIcon(L"outfits", 6) == 13 && CategoryIcon(L"music", 6) == 8);
    // Returning to Mods in the same Options instance retains the edited
    // snapshot, even if a subsequent discovery would yield different rows.
    nested=true;
    assert(Before(Category(PressCategory,7))==Action::Open);
    assert(discoveryReads==beforeOptions+1);
    assert(Before(Category(PressCategory,0))==Action::Consume && optionCount==3);
    assert(Before(Category(PressOption,2))==Action::Consume && choiceFocus==2);
    assert(PageKey(menu,true,false) && PageKey(menu,true,false) && PageKey(menu,true,false));
    assert(commits==2 && count==8);
    menu=819;
    Begin(7);
    assert(discoveryReads==beforeOptions+1);
    assert(Before(Category(PressCategory,7))==Action::Open);
    assert(discoveryReads==beforeOptions+2);
    Before(Category(PressCategory,0));
    assert(optionCount==2);
    Before(Category(SetupOption,1));
    assert(settings::ui::lastColumn==ActionKind::Page && valueText==L"2 settings");
    Before(Category(SelectOption,1));
    assert(guide.find(L"Open")!=guide.npos);
    Before(Category(PressOption,1));
    assert(optionCount==2 && optionFocus==0);
    Before(Category(SetupOption,0));
    assert(settings::ui::lastColumn==ActionKind::Page && valueText==L"1 setting");
    assert(settings::ui::trail==L"Sample Mod > Gear");
    Before(Category(PressOption,1));
    assert(optionCount==1);
    assert(settings::ui::trail==L"Sample Mod > Gear > Colors");
    assert(settings::ui::sectionTitle==L"Settings > Gear > Colors");
    const std::vector<std::wstring> path{L"Information",L"Conflict Inspector",L"Details"};
    auto fit=[&](size_t width) {
        return settings::ui::CompactPath(path,[&](const auto& line){return line.size()<=width;});
    };
    assert(fit(60)==L"Information > Conflict Inspector > Details");
    assert(fit(34)==L"... > Conflict Inspector > Details");
    assert(fit(13)==L"... > Details" && fit(7)==L"Details");
    Before(Category(PressOption,0));
    assert(PageKey(menu,true,false) && optionCount==1); // Cancel the draft first.
    assert(PageKey(menu,true,false) && optionCount==2 && optionFocus==1);
    assert(PageKey(menu,true,false) && optionCount==2 && optionFocus==1);
    assert(PageKey(menu,true,false) && optionCount==7);
    assert(PageKey(menu,true,false));
    nested=false;
    {
        using namespace settings::hotkeys;
        const auto glyph=[](uint8_t vk) { return wchar_t(0xF200+vk); };
        assert(Keycaps(RF_KEY_CTRL|RF_KEY_SHIFT|RF_KEY_ALT|'W',L"",glyph)==L"\uF211 + \uF210 + \uF212 + \uF257");
        assert(Keycaps(0,L"Unassigned",glyph)==L"Unassigned");
        assert(Keycaps(RF_KEY_CTRL|'Q',L"Ctrl + Q",[](uint8_t vk){ return vk==17 ? L'C' : wchar_t{}; })==L"Ctrl + Q");
        assert(MatchesKeyboard('W',{'W',0},{}) && MatchesKeyboard('P',{'W',0},{'P',0}));
        assert(!MatchesKeyboard(RF_KEY_CTRL|'W',{'W',0},{}) && !MatchesKeyboard('W',{'W',1},{'W',2}));
        assert(!MatchesKeyboard(0,{},{}) && Warning(0,L"").empty());
        assert(Warning(2,L"Run")==L"Also used for Run and other actions.");
        assert(Warning(1,L"$unknown")==L"This key is also assigned in the game.");
        bindingTest=nativeDialogs=true;
        Begin(7);
        assert(Before(Category(PressCategory,7))==Action::Open);
        Before(Category(PressCategory,0));
        Before(Category(PressOption,0));
        assert(!listening && !answer && optionCount==5);
        Before(Category(SetupOption,2));
        assert(settings::ui::lastStyle==settings::ui::ValueStyle::Shortcut);
        Before(Category(PressOption,2));
        assert(listening && !answer && bound==45);
        BindingKey('W',0,true,false);
        BindingKey('W',0,false,false);
        assert(answer && !listening && bound==45);
        assert(settings::ui::confirmationText==L"Open\n\uF257?\nAlso used for Move Character Forward.");
        Reply(0);
        assert(bound==45);
        nativeDialogs=false;
        Before(Category(PressOption,2));
        BindingKey('W',0,true,false);
        BindingKey('W',0,false,false);
        assert(!answer && rowLabel==L"Apply \uF257?" && settings::ui::noticeText==L"Also used for Move Character Forward.");
        Before(Category(PressChoice,0));
        assert(bound==45 && settings::ui::noticeText.empty());
        nativeDialogs=true;
        Before(Category(PressOption,2));
        BindingKey('Q',RF_KEY_CTRL,true,false);
        BindingKey('Q',0,false,false);
        assert(!listening && answer && bound==45);
        assert(settings::ui::confirmationText.find(L"Choose a shortcut.")!=std::wstring::npos);
        assert(settings::ui::confirmationText.find(L"Ctrl + Q")!=std::wstring::npos);
        Reply(1);
        assert(bound==(RF_KEY_CTRL|'Q'));
        Before(Category(PressOption,2));
        BindingKey(8,0,true,false);
        assert(answer && !listening);
        Reply(0);
        assert(bound==(RF_KEY_CTRL|'Q'));
        Before(Category(PressOption,2));
        BindingPad(0,RF_PAD_RIGHT_FACE,1000,true);
        BindingPad(0,RF_PAD_RIGHT_FACE,16000,true);
        assert(!answer && !listening && bound==(RF_KEY_CTRL|'Q'));
        assert(EditorKey(menu,"R",false) && bound==45);
        assert(PageKey(menu,true,false) && PageKey(menu,true,false));
        bindingTest=nativeDialogs=false;
    }
    {
        cacheTest=nativeDialogs=true;
        auto page=*DiscoverMods(false).front().provider;
        auto field=page.fields[0];
        page.fields=&field;
        field.initial=1;
        assert(!pages::Register(&page,true));
        field.initial=0;
        assert(pages::Register(&page,true));
        --pages::used;
        Begin(7);
        assert(Before(Category(PressCategory,7))==Action::Open);
        Before(Category(PressCategory,0));
        Before(Category(PressOption,0));
        assert(answer && settings::ui::confirmLabel==L"Schedule" && !schedules);
        assert(settings::ui::confirmationText.find(L"Rebuild Shader Cache on Next Launch?")==0);
        Reply(0);
        assert(!schedules);
        nativeDialogs=false;
        Before(Category(PressOption,0));
        assert(!answer && rowLabel==L"Rebuild shader cache on next launch?");
        Before(Category(PressChoice,0));
        assert(!schedules);
        nativeDialogs=true;
        Before(Category(PressOption,0));
        Reply(1);
        assert(schedules==1);
        Before(Category(PressOption,0));
        assert(!answer && schedules==1);
        assert(PageKey(menu,true,false) && PageKey(menu,true,false));
        cacheTest=nativeDialogs=false;
    }
    {
        settings::ui::TabStrip strip;
        strip.count=9;
        strip.offset=4;
        strip.active=8;
        assert(strip.Hit(-1)==-1 && strip.Hit(0)==7 && strip.Hit(strip.width-1)==0);
        assert(strip.Hit(strip.cap+1)==4 && strip.Hit(strip.width-strip.cap-1)==8);
        assert(strip.Height()==76 && strip.Maximum()==4);
        assert(strip.Reveal(4)==4 && strip.Reveal(3)==3 && strip.Reveal(0)==0);
        assert(strip.FromGrip(1500)==4 && strip.FromGrip(-20)==0);
        strip.offset=0;
        assert(strip.Reveal(4)==0 && strip.Reveal(5)==1 && strip.Reveal(8)==4);
        strip.offset=1.5f;
        assert(strip.Hit(strip.cap+1)==1 && strip.Hit(strip.width-strip.cap-1)==6);
        assert(std::abs(strip.FromGrip(strip.Grip().left)-1.5f)<.001f);
        strip.count=3;
        strip.offset=0;
        assert(strip.Maximum()==0 && strip.Grip().width==0 && strip.Height()==60);
        tabTest=true;
        Begin(7);
        assert(Before(Category(PressCategory,7))==Action::Open);
        Before(Category(PressCategory,0));
        assert(optionCount==4);
        Before(Category(PressOption,3));
        assert(optionCount==2 && panelY==172);
        TabDrag drag;
        assert(!TabPointer(menu,{420,120,1500,1200},TabInput::Wheel,drag,-1));
        assert(TabPointer(menu,{1160,130,1500,1200},TabInput::Press,drag) && optionCount==1);
        assert(TabPointer(menu,{390,130,1500,1200},TabInput::Press,drag) && optionCount==2);
        Before(Category(PressOption,1));
        assert(optionCount==1);
        assert(EditorKey(menu,"E",false) && optionCount==1);
        assert(EditorKey(menu,"E",true) && optionCount==1);
        assert(EditorKey(menu,"Gamepad_LeftShoulder",false) && optionCount==2 && optionFocus==1);
        Before(Category(PressOption,0));
        assert(!EditorKey(menu,"Q",false) && optionCount==2);
        assert(PageKey(menu,true,false) && optionCount==2);
        assert(EditorKey(menu,"Q",false) && optionCount==1);
        assert(PageKey(menu,true,false) && optionCount==4 && optionFocus==3 && panelY==96);
        assert(!EditorKey(menu,"E",false));
        overflowTabs=true;
        Before(Category(PressOption,3));
        assert(optionCount==2 && panelY==188);
        assert(TabPointer(menu,{360,169,1500,1200},TabInput::Press,drag) && drag.panel);
        assert(TabPointer(menu,{1200,169,1500,1200},TabInput::Drag,drag) && optionCount==2);
        assert(TabPointer(menu,{180,125,1500,1200},TabInput::Press,drag) && optionCount==1);
        assert(TabPointer(menu,{380,133,1500,1200},TabInput::Wheel,drag,-4) && optionCount==1);
        assert(TabPointer(menu,{180,125,1500,1200},TabInput::Press,drag) && optionCount==2);
        assert(PageKey(menu,true,false) && optionCount==4);
        overflowTabs=false;
        assert(PageKey(menu,true,false) && PageKey(menu,true,false));
        tabTest=false;
        layoutTest=true;
        Begin(7);
        assert(Before(Category(PressCategory,7))==Action::Open);
        Before(Category(PressCategory,0));
        assert(optionCount==2 && panelY==172 && settings::ui::splitVisible && settings::ui::splitIndex==2);
        Before(Category(SelectOption,1));
        assert(settings::ui::splitIndex==0);
        assert(EditorKey(menu,"E",false) && optionCount==1 && settings::ui::splitIndex==1);
        assert(EditorKey(menu,"Q",false) && optionFocus==1 && settings::ui::splitIndex==0);
        varyingOptions=true;
        Before(Category(PressOption,1));
        assert(optionCount==2 && panelY==96 && optionFocus==0 && settings::ui::splitIndex==0);
        Before(Category(PressOption,0));
        assert(optionCount==2 && panelY==172 && optionFocus==1 && settings::ui::splitIndex==0);
        varyingOptions=false;
        assert(PageKey(menu,true,false) && !settings::ui::splitVisible);
        missingStrip=true;
        Before(Category(PressCategory,0));
        assert(optionCount==3 && panelY==96 && settings::ui::splitVisible);
        assert(PageKey(menu,true,false) && PageKey(menu,true,false));
        missingStrip=false;
        startupTest=true;
        Begin(7);
        assert(Before(Category(PressCategory,7))==Action::Open);
        Before(Category(PressCategory,0));
        assert(optionCount==4 && settings::ui::splitIndex==3);
        Before(Category(SelectOption,1));
        assert(optionFocus==2 && settings::ui::splitIndex==2);
        assert(EditorKey(menu,"E",false) && optionCount==3 && settings::ui::splitIndex==1);
        Before(Category(SelectOption,0));
        Before(Category(PressOption,0));
        assert(choiceCount==2 && !clientSaves);
        assert(settings::ui::confirmationText.find(L"also disable Party Mod Manager")!=std::wstring::npos);
        assert(settings::ui::confirmationText.find(L"Disabled dependency")==std::wstring::npos);
        Before(Category(PressChoice,0));
        assert(!clientSaves);
        Before(Category(PressOption,0));
        Before(Category(PressChoice,1));
        assert(clientSaves==1 && optionCount==3 && settings::ui::splitIndex==3);
        assert(PageKey(menu,true,false) && PageKey(menu,true,false));
        assert(choiceCount==2 && choiceFocus==0);
        assert(Before(Category(PressChoice,0))==Action::Consume && count==8);
        startupTest=layoutTest=false;
    }
    {
        const int savedCommits=commits;
        browserTestWidgets=longList=true;
        menu=819;
        Begin(7);
        assert(Before(Category(PressCategory,7))==Action::Open);
        Before(Category(PressCategory,0));
        Before(Category(PressOption,2));
        assert(optionCount==3 && choiceCount==6 && choiceFocus==3 && wheelOwner==menu);
        assert(mouseInput.Wheel(120,120,true)==1); // Shift never accelerates lists.
        assert(EditorKey(menu,"Gamepad_DPad_Left",false) && choiceFocus==3); // 18
        assert(EditorKey(menu,"Gamepad_DPad_Right",false) && choiceFocus==3); // 24
        assert(settings::ui::Select(choices,4) && choiceFocus==4); // 25
        assert(settings::ui::Select(choices,5) && choiceFocus==4); // 26
        assert(SliderWheel(menu,-3) && choiceFocus==5); // 29 is now the last visible choice.
        assert(PageKey(menu,true,false) && optionCount==3 && optionFocus==2);
        assert(commits==savedCommits && !settingRows && !wheelOwner);
        Before(Category(PressOption,2));
        assert(guide.find(L"Steam Keyboard")!=std::wstring::npos);
        const auto priorAttempts=floatingAttempts;
        assert(EditorKey(menu,"Gamepad_RightThumbstick",false));
        assert(EditorKey(menu,"Gamepad_RightThumbstick",true));
        assert(floatingAttempts==priorAttempts+1 && choiceCount==6 && choiceFocus==3 && commits==savedCommits);
        assert(EditorKey(menu,"F2",false) && floatingAttempts==priorAttempts+2);
        floatingAttempts=priorAttempts;
        assert(settings::ui::matches==30 && settings::ui::searchText.empty());
        assert(ToolText(menu,L'9') && choiceCount==3 && settings::ui::matches==3);
        assert(ToolText(menu,L'z') && choiceCount==1 && settings::ui::matches==0);
        assert(PressSearch(menu,{200,60,1500,1200}) && settings::ui::searchText==L"9z");
        assert(PressSearch(menu,{710,60,1500,1200}) && settings::ui::matches==30);
        assert(ToolText(menu,L'9') && choiceCount==3);
        assert(guide.find(L"Steam Keyboard")!=std::wstring::npos);
        Before(Category(PressChoice,2));
        assert(committedValue==29 && commits==savedCommits+1 && optionCount==3);
        assert(settings::ui::matches==-1);
        assert(optionFocus==2 && PageKey(menu,true,false) && PageKey(menu,true,false));
        browserTestWidgets=longList=false;
        commits=savedCommits;
    }
    {
        const int prior=commits;
        const bool dialogs=nativeDialogs;
        nativeDialogs=radioTest=browserTestWidgets=true;
        menu=821;
        Begin(7);
        assert(Before(Category(PressCategory,7))==Action::Open);
        Before(Category(PressCategory,0));
        assert(optionCount==5);
        Before(Category(PressOption,4));
        assert(answer && commits==prior);
        Reply(0);
        assert(commits==prior);
        Before(Category(PressOption,4));
        Reply(1);
        assert(commits==prior+1 && optionFocus==4 && committedValue==2 && settings::ui::actionFocus==4);
        Before(Category(PressOption,2));
        assert(!answer && committedValue==0 && optionFocus==2);
        assert(PageKey(menu,true,false) && PageKey(menu,true,false));
        radioTest=browserTestWidgets=false;
        nativeDialogs=dialogs;
        commits=prior;
    }
    // Filtered rows and headings must never become persisted setting indices.
    const auto priorCommits=commits;
    modern=true;
    menu=820;
    Begin(7);
    assert(Before(Category(PressCategory,7))==Action::Open);
    Before(Category(PressCategory,0));
    assert(optionCount==5);
    Before(Category(SetupOption,0));
    assert(settings::ui::lastStyle==settings::ui::ValueStyle::Toggle);
    Before(Category(SetupOption,1));
    assert(settings::ui::lastStyle==settings::ui::ValueStyle::Number);
    Before(Category(SelectOption,1));
    assert(settings::ui::actionFocus==-1);
    Before(Category(SelectOption,0));
    Before(Category(SetupOption,3));
    assert(settings::ui::dropdownArrow);
    Before(Category(SetupOption,4));
    assert(settings::ui::lastStyle==settings::ui::ValueStyle::Text);
    Before(Category(PressOption,0));
    assert(optionCount==4 && committedValue==0);
    Before(Category(PressOption,1));
    assert(optionCount==3 && optionFocus==1);
    Before(Category(PressOption,1));
    Before(Category(PressOption,2));
    assert(ToolTyping(menu) && ToolText(menu,L'c') && choiceCount==1);
    assert(EditorKey(menu,"Gamepad_FaceButton_Left",false) && settings::ui::matches==3);
    assert(ToolText(menu,L'c') && settings::ui::matches==1);
    Before(Category(PressChoice,0));
    assert(!ToolTyping(menu) && committedValue==2 && optionFocus==2);
    assert(settings::ui::matches==-1);
    Before(Category(PressOption,3));
    assert(ToolText(menu,L'Z') && PageKey(menu,true,false) && committedValue==2);
    Before(Category(PressOption,3));
    assert(ToolText(menu,L'A'));
    Before(Category(PressChoice,0));
    assert(committedValue==1 && optionFocus==3 && !floatingAttempts);
    Before(Category(PressOption,3));
    Before(Category(PressChoice,2)); // Steam unavailable
    assert(floatingAttempts==1 && choiceCount==3);
    // Steam unavailable leaves the draft available for physical input.
    assert(ToolText(menu,L'A') && ToolText(menu,L'b'));
    assert(ToolTyping(menu) && committedValue==1);
    Before(Category(PressChoice,0));
    assert(committedValue==2);
    floatingAvailable=true;
    Before(Category(PressOption,3));
    Before(Category(PressChoice,2));
    assert(floatingAttempts==2 && choiceCount==3 && ToolTyping(menu));
    assert(ToolText(menu,L'C') && PageKey(menu,true,false) && committedValue==2);
    floatingAvailable=false;
    Before(Category(PressOption,0));
    assert(optionCount==5);
    Before(Category(PressOption,1));
    assert(ToolText(menu,L'9'));
    Before(Category(PressChoice,0));
    assert(ToolTyping(menu) && ToolText(menu,L'\b') && ToolText(menu,L'2'));
    Before(Category(PressChoice,0));
    assert(!ToolTyping(menu) && committedValue==2 && optionFocus==1);
    assert(PageKey(menu,true,false) && PageKey(menu,true,false));
    modern=false;
    assert(commits==priorCommits+6);
    commits=priorCommits;
    menu = 201;
    modCount = 25;
    Begin(7);
    assert(Before(Category(PressCategory, 7)) == Action::Open);
    assert(count == 25 && scrollRows == 14 && focus == 0);
    settings::ui::wrapSnaps=0;
    assert(settings::ui::Select(list,24) && settings::ui::wrapSnaps==1);
    settings::ui::shortenLabel=true;
    Style(Category(SetupCategory,24));
    assert(row==L"Short..." && settings::ui::tracked==L"Mod 24");
    settings::ui::shortenLabel=false;
    assert(settings::ui::Select(list,0) && settings::ui::wrapSnaps==11);
    Style(Category(SetupCategory,0));
    assert(row==L"Sample Mod" && settings::ui::tracked.empty());
    assert(settings::ui::Select(list,1) && settings::ui::Select(list,0) && settings::ui::wrapSnaps==11);
    assert(Before(Category(PressCategory, 25)) == Action::Consume && !headerCount);
    for (const auto& entry : nativeIcons)
        assert(entry.key.size()<=64 && NativeIconPath(entry.key)==entry.object);
    assert(!NativeIconPath(L"native:/Game/Other") && !NativeIconPath(L"native:U_CardGame_CostIcon_00"));
    assert(Before(Category(SetupCategory, 11)) == Action::Style);
    Style(Category(SetupCategory, 11));
    assert(drawnSprite==L"/Game/Menu/Resident/Texture/U_Icon_Costume.U_Icon_Costume");
    assert(Before(Category(SetupCategory, 12)) == Action::Style);
    assert(drawnSprite.empty());
    Style(Category(SetupCategory, 12));
    assert(row == L"Mod 12" && slot == 8 && drawnSprite.empty());
    for (int i : {0, 13, 14, 15, 24, 0}) {
        assert(Before(Category(SelectCategory, i)) == Action::Consume);
        assert(Before(Category(PressCategory, i)) == Action::Consume);
        assert(activeName == (i ? L"Mod " + std::to_wstring(i) : L"Sample Mod"));
        assert(optionCount == (i ? 1 : 3) && headerCount == 1);
        assert(PageKey(menu, true, false) && focus == i && optionCount == 7 && !headerCount);
        assert(count == 25 && scrollRows == 14);
    }
    assert(PageKey(menu, true, false) && count == 8 && focus == 7 && !scrollRows);
    for (int rows : {14, 15}) {
        ++menu;
        modCount = rows;
        Begin(7);
        assert(Before(Category(PressCategory, 7)) == Action::Open);
        assert(count == rows && scrollRows == (rows > 14 ? 14 : 0));
        assert(PageKey(menu, true, false) && !scrollRows);
    }
    // Borrow both scroll boxes together. Drafts and commits stay on the
    // absolute field even though its popup is in viewport coordinates.
    ++menu;
    fieldCount = 36;
    modCount = 25;
    Begin(7);
    assert(Before(Category(PressCategory, 7)) == Action::Open);
    assert(Before(Category(PressCategory, 0)) == Action::Consume);
    assert(optionCount == 36 && settingRows == 12 && scrollRows == 14);
    listOffset = 24 * 52.f;
    assert(Before(Category(PressOption, 34)) == Action::Consume);
    assert(panelY == -316.f + 96.f + 10 * 52.f);
    assert(EditorKey(menu, "Gamepad_LeftStick_Right", false));
    assert(EditorKey(menu, "Gamepad_FaceButton_Bottom", false));
    assert(commits == 3 && optionFocus == 34);
    assert(Before(Category(PressOption, 35)) == Action::Consume);
    assert(panelY <= -280.f + 96.f + 11 * 52.f);
    assert(PageKey(menu, true, false) && optionFocus == 35 && commits == 3);
    assert(PageKey(menu, true, false) && !settingRows && scrollRows == 14);
    assert(Before(Category(PressCategory, 1)) == Action::Consume);
    assert(optionCount == 1 && !settingRows && optionFocus == 0);
    assert(PageKey(menu, true, false) && focus == 1);
    assert(PageKey(menu, true, false) && !scrollRows && optionCount == 7);
    for (int fields : {12, 13, 128}) {
        ++menu;
        fieldCount = fields;
        modCount = 1;
        listOffset = 0;
        Begin(7);
        assert(Before(Category(PressCategory, 7)) == Action::Open);
        assert(Before(Category(PressCategory, 0)) == Action::Consume);
        assert(optionCount == fields && settingRows == (fields > 12 ? 12 : 0));
        // Press immediately during wrap, before the native offset catches up.
        assert(Before(Category(PressOption, fields - 1)) == Action::Consume);
        assert(panelY <= 395.f);
        assert(PageKey(menu, true, false) && optionFocus == fields - 1);
        assert(PageKey(menu, true, false) && !settingRows && optionCount == 7);
        assert(PageKey(menu, true, false));
    }
    // Defaults are actions on the highlighted field, never extra list rows.
    ++menu;
    fieldCount = 36;
    modCount = 1;
    Begin(7);
    assert(Before(Category(PressCategory, 7)) == Action::Open && !OpenDefaults(menu));
    assert(Before(Category(PressCategory, 0)) == Action::Consume && mouseOwner == menu);
    const int prior = commits;
    listOffset = 24 * 52.f;
    assert(Before(Category(SelectOption, 34)) == Action::Consume);
    assert(!OpenDefaults(menu + 1) && !EditorKey(menu, "Gamepad_DPad_Left", true));
    assert(!EditorKey(menu, "Gamepad_DPad_Left", false));
    assert(!EditorKey(menu, "Gamepad_FaceButton_Top", true));
    const int previousChoices = choiceCount;
    assert(EditorKey(menu, "Gamepad_FaceButton_Top", false));
    assert(choiceCount == previousChoices && !wheelOwner && !SliderWheel(menu, 1));
    assert(!EditorKey(menu, "Gamepad_FaceButton_Left", true));
    assert(optionFocus == 34 && committedValue == 1 && commits == prior + 1 && !restores);
    for (int confirm : {-1, 0, 1}) {
        assert(EditorKey(menu, "Gamepad_FaceButton_Left", false));
        assert(!OpenDefaults(menu));
        assert(choiceCount == 2 && !choiceFocus && !restores);
        assert(Before(Category(PressChoice, 2)) == Action::Consume && !restores);
        if (confirm < 0) assert(PageKey(menu, true, false));
        else assert(Before(Category(PressChoice, confirm)) == Action::Consume);
        assert(optionCount == 36 && optionFocus == 34 && commits == prior + 1);
        assert(restores == (confirm == 1 ? 1 : 0));
    }
    assert(Before(Category(PressOption, 34)) == Action::Consume && !OpenDefaults(menu));
    assert(PageKey(menu, true, false) && PageKey(menu, true, false) && !mouseOwner);
    assert(PageKey(menu, true, false) && !OpenDefaults(menu));
    listOffset = 0;

    // Change origins and reopen the same field menu. One wheel movement
    // can contain many notches. Direction changes start at the clamped value.
    origin = Origin::System;
    ++menu;
    fieldCount = 3;
    denseSlider=true;
    Begin(8);
    assert(Before(Category(PressCategory, 8)) == Action::Open);
    assert(Before(Category(PressCategory, 0)) == Action::Consume);
    assert(!EditorKey(menu,"Up",false));
    Before(Category(SetupOption,1));
    assert(!settings::ui::customValue && valueText==L"254");
    assert(Before(Category(PressOption, 1)) == Action::Consume && gaugeCount==10);
    assert(guide.find(L"Jump 10")!=std::wstring::npos);
    assert(guide.find(L"Shift + Mouse Wheel")!=guide.npos);
    const int refreshes=gaugeRefreshes, cells=gaugeChildren, beforeSlider=commits;
    assert(EditorKey(menu,"Right",false) && row==L"255");
    assert(EditorKey(menu,"Up",false) && row==L"265");
    assert(EditorKey(menu,"Gamepad_DPad_Down",false) && row==L"255");
    assert(gaugeChildren==cells && gaugeRefreshes==refreshes);
    assert(EditorKey(menu,"Gamepad_LeftStick_Down",false) && row==L"245");
    assert(guide.find(L"<button=vert>")!=guide.npos && guide.find(navigation)!=guide.npos);
    assert(gaugeChildren==cells+1 && gaugeRefreshes==refreshes);
    assert(ScrollWheel(120) && row==L"246");
    assert(guide.find(L"Shift + Mouse Wheel")!=guide.npos);
    assert(ScrollWheel(240,true) && row==L"266");
    assert(ScrollWheel(-120,true) && row==L"256");
    assert(ScrollWheel(-120) && row==L"255");
    assert(ScrollWheel(-60) && row==L"255");
    assert(ScrollWheel(-60,true) && row==L"255");
    assert(ScrollWheel(-60,true) && row==L"245");
    assert(EditorKey(menu,"Gamepad_DPad_Up",false) && row==L"255");
    assert(SliderWheel(menu,240) && EditorKey(menu,"Up",true) && row==L"500");
    assert(ScrollWheel(120,true) && row==L"500");
    assert(EditorKey(menu,"Down",false) && row==L"490");
    assert(ScrollWheel(-6000,true) && row==L"0");
    assert(PageKey(menu,true,false) && commits==beforeSlider);
    assert(Before(Category(PressOption, 1)) == Action::Consume);
    assert(EditorKey(menu,"Down",false) && row==L"244");
    assert(Before(Category(PressOption, 1)) == Action::Consume && committedValue==244);
    assert(PageKey(menu,true,false) && PageKey(menu,true,false));
    denseSlider=false;
    ++menu;
    for (int steps : {30, -30}) {
        Begin(8);
        assert(count == 9 && Before(Category(PressCategory, 8)) == Action::Open);
        assert(Before(Category(PressCategory, 0)) == Action::Consume);
        assert(!SliderWheel(menu, steps));
        assert(Before(Category(PressOption, 1)) == Action::Consume);
        assert(SliderWheel(menu, steps));
        const int previous = commits;
        assert(EditorKey(menu, "Gamepad_FaceButton_Bottom", true) && previous == commits);
        assert(Before(Category(PressOption, 1)) == Action::Consume);
        assert(committedValue == (steps > 0 ? 2 : 0) && commits == previous + 1);
        assert(!wheelOwner && !SliderWheel(menu, steps));
        assert(PageKey(menu, true, false) && optionCount == 7);
        assert(PageKey(menu, true, false) && count == 9 && focus == 8);
    }
    for (bool swapped : {true,false}) {
        settings::ui::acceptRight=swapped;
        Begin(8);
        assert(Before(Category(PressCategory, 8)) == Action::Open);
        assert(Before(Category(PressCategory, 0)) == Action::Consume);
        assert(Before(Category(PressOption, 1)) == Action::Consume);
        const int previous=commits;
        const auto accept=swapped ? "Gamepad_FaceButton_Right" : "Gamepad_FaceButton_Bottom";
        const auto back=swapped ? "Gamepad_FaceButton_Bottom" : "Gamepad_FaceButton_Right";
        assert(EditorKey(menu,"Gamepad_DPad_Right",false));
        assert(!EditorKey(menu,back,false) && commits==previous);
        assert(EditorKey(menu,accept,true) && commits==previous);
        assert(EditorKey(menu,accept,false) && commits==previous+1 && !wheelOwner);
        assert(PageKey(menu,true,false) && PageKey(menu,true,false));
    }
    origin = Origin::Title;
    ++menu;
    restartMode = true;
    Begin(7);
    assert(Before(Category(PressCategory, 7)) == Action::Open);
    assert(Before(Category(PressCategory, 0)) == Action::Consume);
    const int beforeRestart = commits;
    for (int confirm : {0, 1}) {
        assert(Before(Category(PressOption, 1)) == Action::Consume);
        assert(EditorKey(menu, "Gamepad_DPad_Right", false));
        assert(EditorKey(menu, "Gamepad_FaceButton_Bottom", false));
        assert(!wheelOwner && choiceCount == 2 && choiceFocus == 0 && commits == beforeRestart);
        assert(Before(Category(PressChoice, confirm)) == Action::Consume);
        assert(commits == beforeRestart + confirm && optionFocus == 1);
    }
    assert(committedValue == 2 && EditorKey(menu, "Gamepad_FaceButton_Left", false));
    assert(PageKey(menu, true, false) && restores == 1);
    assert(PageKey(menu, true, false) && PageKey(menu, true, false));
    assert(choiceCount == 2 && choiceFocus == 0 && !restarts);
    assert(PageKey(menu, true, false) && !restarts);
    assert(PageKey(menu, true, false) && !restarts);
    assert(Before(Category(PressChoice, 0)) == Action::Consume && !restarts && count == 8);
    assert(Before(Category(PressCategory, 7)) == Action::Open);
    assert(PageKey(menu, true, false));
    assert(Before(Category(PressChoice, 1)) == Action::Consume && restarts == 1);
    // The Changing Booth message owns input until it reports a result.
    nativeDialogs = true;
    assert(Before(Category(PressCategory, 7)) == Action::Open);
    assert(Before(Category(PressCategory, 0)) == Action::Consume);
    assert(EditorKey(menu, "Gamepad_FaceButton_Left", false) && answer);
    assert(PageKey(menu, true, false) && answer);
    assert(Before(Category(PressChoice, 1)) == Action::Consume && restores == 1);
    Reply(-1);
    assert(restores == 1 && optionFocus == 0);
    assert(EditorKey(menu, "Gamepad_FaceButton_Left", false) && answer);
    Reply(1);
    assert(restores == 2);
    assert(PageKey(menu, true, false) && PageKey(menu, true, false) && answer);
    assert(settings::ui::confirmLabel == L"Restart Game Now");
    Reply(2);
    assert(restarts == 1 && PageKey(menu, true, false) && answer);
    assert(settings::ui::confirmLabel == L"Restart Game Now");
    Reply(0);
    assert(restarts == 1 && count == 8);
    nativeDialogs = false;
    restartMode = false;
    inventory = true;
    ++menu;
    Begin(7);
    assert(Before(Category(PressCategory, 7)) == Action::Open);
    assert(Before(Category(PressCategory, 0)) == Action::Consume);
    settings::ui::shortenLabel=true;
    Before(Category(SetupOption,0));
    assert(settings::ui::tracked==warningName);
    settings::ui::shortenLabel=false;
    Before(Category(SetupOption,0));
    assert(settings::ui::tracked.empty() && rowLabel==warningName);
    assert(Before(Category(PressOption, 0)) == Action::Consume && !OpenDefaults(menu));
    assert(guide == L"<button=cancel>\u00a0Back");
    assert(PageKey(menu, true, false) && !mouseOwner && PageKey(menu, true, false));
    inventory = false;
    ++menu;
    modCount = 25;
    scrollAvailable = false;
    Begin(7);
    assert(Before(Category(PressCategory, 7)) == Action::Open);
    assert(!scrollRows && count == 7 && caption == L"Options" && focus == 0);
    scrollAvailable = true;
    frameworkTest = nativeDialogs = true;
    modCount = 0;
    dialogButtonTest=true;
    ++menu;
    Begin(7);
    assert(Before(Category(PressCategory,7))==Action::Open);
    assert(Before(Category(PressCategory,0))==Action::Consume);
    const wchar_t* expected[]={L"Browse...",L"Apply",L"Confirm",L"Apply",L"Schedule",L"Custom",L"Run diagnostics"};
    for (int i:{1,2,3,4,5,6,2,0}) {
        Before(Category(SelectOption,i));
        Before(Category(SetupOption,i));
        const int line=i;
        assert(!settings::ui::dropdownArrow);
        assert(settings::ui::dialogLine==line && settings::ui::actionFocus==line && valueText==expected[i]);
        assert(guide.find(i ? expected[i] : L"Browse")!=guide.npos);
    }
    assert(PageKey(menu,true,false) && PageKey(menu,true,false));
    dialogButtonTest=false;
    reportTest=true;
    ++menu;
    Begin(7);
    assert(Before(Category(PressCategory,7))==Action::Open);
    assert(Before(Category(PressCategory,0))==Action::Consume);
    Before(Category(SetupOption,0));
    assert(settings::ui::lastColumn==ActionKind::Apply && valueText==L"Create" && !startup::requestedReport);
    assert(settings::ui::dialogLine==0 && settings::ui::actionFocus==0 && guide.find(L"Create")!=guide.npos);
    assert(Before(Category(PressOption,0))==Action::Consume);
    assert(startup::requestedReport==1 && !answer);
    assert(PageKey(menu,true,false) && PageKey(menu,true,false));
    reportTest=false;
    ++menu;
    Begin(7);
    assert(Before(Category(PressCategory, 7)) == Action::Open && count == 1);
    assert(Before(Category(PressCategory, 0)) == Action::Consume && optionCount == 1);
    assert(settings::ui::lastColumn==ActionKind::Folder && valueText==L"Browse..." && guide.find(L"Browse")!=guide.npos);
    assert(!OpenDefaults(menu) && !EditorKey(menu, "Gamepad_FaceButton_Left", false));
    assert(Before(Category(PressOption, 0)) == Action::Consume && answer);
    Reply(0);
    assert(optionCount == 1 && Before(Category(PressOption, 0)) == Action::Consume && answer);
    Reply(1);
    assert(optionCount == 2 && optionFocus == 0);
    Before(Category(SetupOption,0));
    assert(rowLabel == L"Enable External Mods" && valueText == L"On");
    Before(Category(SetupOption,1));
    assert(rowLabel == L"Add External Mod Directory" && valueText==L"Browse...");
    assert(count == 16 && scrollRows == 14 && focus == 0);
    assert(PageKey(menu, true, false) && PageKey(menu, true, false) && answer);
    Reply(0);
    assert(count == 8);
    ++menu;
    browserTest = browserTestWidgets = true;
    {
        auto hidden = DiscoverMods();
        hidden[1].internal = true;
        Browser visible;
        visible.Build(hidden);
        const auto& startup = visible.plan.order;
        assert(std::find(startup.begin(),startup.end(),1) != startup.end());
        assert(visible.rows.size()==17 && std::find(visible.rows.begin(),visible.rows.end(),1)==visible.rows.end());
        OrderDraft order;
        order.Start(hidden);
        assert(order.Count()==17);
        for (int i=0; i<order.Count(); ++i) assert(order.PackageAt(i)!=1);

        // The hidden host must not hide individual clients or expose them to SaveOrder.
        Mod commands, dependent;
        commands.client={L"api",true,true,false,false,false,0};
        commands.fileStem=settings::blueprint::commandPlugin;
        dependent.client={L"dependent",true,true,true,false,false,1};
        Mod framework;
        framework.id=L"@framework";
        commands.id=L"@plugin/api";
        dependent.id=L"@plugin/dependent";
        Registry clients{framework,dependent,commands,hidden[1]};
        Browser clientsBrowser;
        clientsBrowser.Build(clients);
        assert(clientsBrowser.At(1)==Browser::Order);
        order.Start(clients);
        assert(order.rows.empty() && order.Count()==2 && order.LineCount()==3);
        assert(order.Position(0)==-1 && order.PackageAt(0)==2 && order.PackageAt(1)==1);
        assert(order.Fixed(0) && !order.CanPick(0) && order.Line(1)==2);
        clients.push_back(hidden[0]);
        order.Start(clients);
        assert(order.rows.size()==1 && order.LineCount()==5 && order.Position(2)==-1);
        for (int pos=0;pos<order.Count();++pos) assert(order.Position(order.Line(pos))==pos);
        order.Pick(clients,1);
        assert(!order.Moving() && !order.Dirty());
        clients[2].client.saved=false;
        UpdateClientDependencies(clients,clients[2]);
        order.Start(clients);
        assert(order.clients.empty() && order.inactive.size()==2 && order.LineCount()==4);
        assert(SwitchOn(clients[1]) && !EnabledPackage(clients[1]));
        clients[2].client.saved=true;
        clients[1].client.saved=false;
        UpdateClientDependencies(clients,clients[2]);
        order.Start(clients);
        assert(order.clients.size()==1 && order.inactive.size()==1 && order.LineCount()==6);
        for (int pos=0;pos<order.Count();++pos) assert(order.Position(order.Line(pos))==pos);

        auto disabled = DiscoverMods();
        for (auto& mod : disabled) mod.fields[0].saved = 0;
        OrderDraft draft;
        draft.Start(disabled);
        assert(draft.rows.empty() && draft.Count() == 18 && draft.LineCount() == 19);
        assert(!draft.CanPick(0));
        auto singlePhase = disabled;
        singlePhase[0].fields[0].saved = 1;
        OrderDraft only;
        only.Start(singlePhase);
        assert(only.Ranked(0) && !only.CanPick(0));
        only.Pick(singlePhase, 0);
        assert(!only.Moving());
        assert(draft.Position(0) == -1); // Only the Inactive heading is skipped.
        for (int pos = 0; pos < draft.Count(); ++pos) {
            assert(!draft.Ranked(pos) && draft.PackageAt(pos) == pos);
            assert(draft.Line(pos) == pos + 1 && draft.Position(pos + 1) == pos);
        }
    }
    Begin(7);
    assert(Before(Category(PressCategory,7)) == Action::Open && count == 22);
    // Directory, load order, search, divider, then 18 installed mods.
    Style(Category(SetupCategory,1));
    assert(drawnSprite == NativeIconPath(L"native:U_Icon_ChapterSelect"));
    Style(Category(SetupCategory,2));
    assert(drawnSprite == NativeIconPath(L"native:U_MainMenu_EnemyReport_LoupeIcon"));
    Style(Category(SetupCategory,4));
    assert(drawnSprite == NativeIconPath(L"native:U_Icon_Craft_Other"));
    assert(!EditorKey(menu,"G",false) && guide.find(L"Favorite") == std::wstring::npos);
    settings::ui::Select(list,21);
    assert(guide.find(L"<button=square>\u00a0Favorite") != std::wstring::npos);
    assert(guide.find(navigation) != std::wstring::npos);
    assert(EditorKey(menu,"G",false) && focus == 4 && count == 22);
    assert(savedFavorites.count(L"example.17") && guide.find(L"Unfavorite") != std::wstring::npos);
    assert(EditorKey(menu,"G",true) && focus == 4 && savedFavorites.size() == 1);
    Style(Category(SetupCategory,4));
    assert(rowLabel == L"\u2605 Example 17  [Off]");
    settings::ui::Select(list,8);
    assert(EditorKey(menu,"Gamepad_FaceButton_Left",false) && focus == 4);
    Style(Category(SetupCategory,4));
    assert(rowLabel == L"\u2605 Example 3" && savedFavorites.size() == 2);
    Style(Category(SetupCategory,5));
    assert(rowLabel == L"\u2605 Example 17  [Off]");
    failFavorites = true;
    assert(EditorKey(menu,"G",false) && savedFavorites.size() == 2 && focus == 4);
    failFavorites = false;
    assert(EditorKey(menu,"Gamepad_FaceButton_Left",false) && focus == 8);
    Style(Category(SetupCategory,8));
    assert(rowLabel == L"Example 3");
    settings::ui::Select(list,4);
    assert(EditorKey(menu,"G",false) && focus == 21 && savedFavorites.empty());
    assert(!applied && !answer);
    {
        Browser filtered;
        auto mods = DiscoverMods();
        LibraryPage{}.Insert(mods);
        filtered.query = L"Author";
        filtered.favorites = {L"example.17", L"example.3"};
        filtered.Build(mods);
        assert(filtered.rows.size() == 5 && filtered.At(4) == 4);
        assert(mods[4].id == L"example.3" && mods[18].id == L"example.17");
        // Only the All Mods view promotes failures. A failed favorite stays pinned once.
        {
            auto failures = mods;
            for (int i : {4, 8, 12}) {
                failures[i].manager.type = Package::Native;
                failures[i].manager.startupIssue = L"Test failure";
                failures[i].fields[0].active = 0;
            }
            Browser sortedMods;
            sortedMods.favorites = filtered.favorites;
            const auto plan = Resolve(failures);
            sortedMods.Build(failures);
            assert(sortedMods.At(4)==4 && sortedMods.At(5)==18 && sortedMods.At(6)==8 && sortedMods.At(7)==12 && sortedMods.At(8)==1);
            assert(sortedMods.plan.order == plan.order && std::count(sortedMods.rows.begin(),sortedMods.rows.end(),4)==1);
            sortedMods.mode = Browser::Enabled;
            sortedMods.Build(failures);
            assert(sortedMods.At(4)==4 && sortedMods.At(5)==1);
            sortedMods.mode = Browser::All;
            sortedMods.favorites.clear();
            sortedMods.Build(failures);
            assert(sortedMods.At(4)==4 && sortedMods.At(5)==8 && sortedMods.At(6)==12);
        }
        const auto originalOrder = filtered.plan.order;
        mods[18].menuName = L"Archive Pack";
        mods[18].fileStem = L"ZArchivePack_P";
        filtered.query.clear();
        filtered.Build(mods);
        assert(filtered.At(4) == 18 && filtered.At(5) == 4 && filtered.plan.order == originalOrder);
        for (auto query : {L"archive pack",L"zarchivepack_p",L"example.17"}) {
            filtered.query = query;
            filtered.Build(mods);
            assert(filtered.rows.size() == 5 && filtered.At(4) == 18);
        }
    }
    settings::ui::Select(list,2);
    settings::ui::Select(list,3);
    assert(focus == 4);
    settings::ui::Select(list,3);
    assert(focus == 2);
    assert(guide.find(L"Jump 10")==guide.npos);
    assert(EditorKey(menu,"Right",false) && focus == 13);
    assert(EditorKey(menu,"Gamepad_DPad_Left",false) && focus == 2);
    assert(EditorKey(menu,"Left",false) && focus == 0);
    assert(EditorKey(menu,"Gamepad_DPad_Right",false) && focus == 11);
    assert(MiddleBrowser(menu,{220,305,1500,1200}) && !answer); // divider
    assert(MiddleBrowser(menu,{220,570,1500,1200}) && answer && focus == 7);
    Reply(0);
    assert(MiddleBrowser(menu,{80,305,1500,1200}) && !answer && focus == 7);
    const int beforeValues = valueControlLookups, beforeCategories = categoryRefreshes;
    const int beforePaint = rowPasses;
    Before(Category(PressCategory,1));
    assert(rowDepth == 0 && rowPasses == beforePaint + 1);
    // A deferred row must validate independently of the opening callback.
    Before(Category(SetupOption, 10));
    assert(rowDepth == 0 && rowPasses == beforePaint + 2);
    assert(count == 22 && scrollRows == 14 && caption == L"Mods");
    assert(optionCount == 19 && settingRows == 12 && settings::ui::actionFocus == 0);
    assert(guide.find(L"Pick Up") != std::wstring::npos && guide.find(L"Reset Order") != std::wstring::npos);
    assert(categoryRefreshes == beforeCategories && settings::ui::ranks[16] == 17);
    assert(settings::ui::ranks[17] == 0 && settings::ui::ranks[18] == 0);
    // Pointer pickup must follow the rendered cell even when the native
    // selection is stale. Clipped rows and the divider cannot start a drag.
    listOffset = 0;
    OrderPress press;
    assert(!JumpOrder(menu,true) && !MiddleBrowser(menu,{220,570,1500,1200}));
    assert(PressOrder(menu,{100,340,1500,1200},false,press) && press.line == -1);
    assert(PressOrder(menu,{300,900,1500,1200},false,press) && press.line == -1);
    assert(PressOrder(menu,{300,315,1500,1200},false,press) && press.line == 3 && optionFocus == 3);
    assert(press.height == 65 && press.scale == 1.25f &&
           !JumpOrder(menu+1,true));
    assert(JumpOrder(menu,true) && optionFocus == 13);
    assert(guide.find(L"Position") != std::wstring::npos && guide.find(L"Undo") != std::wstring::npos);
    assert(EditorKey(menu,"Gamepad_DPad_Left",false) && optionFocus == 3);
    assert(EditorKey(menu,"Gamepad_LeftStick_Right",false) && optionFocus == 13);
    assert(EditorKey(menu,"Gamepad_DPad_Right",true) && optionFocus == 16);
    assert(EditorKey(menu,"Gamepad_LeftStick_Left",false) && optionFocus == 6);
    assert(JumpOrder(menu,false) && optionFocus == 0);
    assert(PageKey(menu,true,false) && optionFocus == 3 && !answer);
    listOffset = 7 * 52.f;
    assert(PressOrder(menu,{300,770,1500,1200},false,press) && press.line == -1);
    // A 1000 x 800 client rendering a 1500 x 1200 UI with a scrolled list.
    assert(PressOrder(menu,{200,80,1000,800},false,press) && press.line == 7 && optionFocus == 7);
    assert(press.height > 43 && press.height < 44);
    assert(PressOrder(menu,{300,120,1500,1200},false,press) && press.line == -1 && !JumpOrder(menu,true));
    assert(PressOrder(menu,{300,185,1500,1200},true,press) && answer && optionFocus == 8);
    assert(!JumpOrder(menu,true) && !PressOrder(menu,{300,315,1500,1200},false,press));
    Reply(0);
    listOffset = 0;
    assert(!OrderDrag(menu,18,1,true)); // inactive rows never enter SaveOrder
    settings::ui::Select(options,16);
    settings::ui::Select(options,17);
    assert(optionFocus == 18);
    assert(EditorKey(menu,"G",false) && answer);
    Reply(0);
    assert(optionCount == 19 && optionFocus == 18);
    assert(EditorKey(menu,"Gamepad_FaceButton_Left",false) && answer);
    Reply(1);
    assert(optionCount == 18 && optionFocus == 17 && settings::ui::ranks[17] == 18);
    assert(OpenDefaults(menu) && !answer); // revert a pending enable
    assert(optionCount == 19 && optionFocus == 18);
    settings::ui::Select(options,0);
    assert(EditorKey(menu,"G",false) && answer);
    Reply(1); // Example 2 still requires Example 0
    assert(optionCount == 19 && optionFocus == 0);
    assert(PageKey(menu,true,false) && focus == 1);
    const int refreshed = categoryRefreshes;
    Before(Category(PressCategory,1));
    assert(PageKey(menu,true,false) && focus == 1 && refreshed == categoryRefreshes);
    Before(Category(PressCategory,1));
    // Delayed callbacks from the mod list must never operate on a tool.
    assert(Before(Category(PressCategory,0)) == Action::Consume && !ToolTyping(menu));
    Before(Category(PressOption,0));
    settings::ui::Select(options,3);
    assert(optionFocus == 0); // requires Example 0
    settings::ui::Select(options,1);
    assert(PageKey(menu,true,false) && optionFocus == 0 && !answer);
    Before(Category(PressOption,3));
    const int beforeMove = optionRefreshes;
    settings::ui::Select(options,15);
    assert(beforeMove == optionRefreshes);
    Before(Category(PressOption,15));
    assert(EditorKey(menu,"G",false) && !answer); // protect a dirty draft
    assert(PageKey(menu,true,false) && answer);
    Reply(2);
    assert(optionCount == 19 && !applied);
    assert(PageKey(menu,true,false) && answer);
    Reply(0);
    assert(optionCount == 7 && settings::ui::actionFocus == -1);
    assert(!applied && focus == 1 && !settingRows && caption == L"Mods" && count == 22);
    Before(Category(PressCategory,1));
    assert(OrderDrag(menu,3,14,false) && OrderDrag(menu,3,14,true));
    assert(PageKey(menu,true,false) && answer);
    Reply(1);
    assert(applied == 1 && lastOrder[14] == 4);
    Before(Category(PressCategory,1));
    Before(Category(PressOption,3));
    assert(EditorKey(menu,"Gamepad_FaceButton_Left",false) && ToolTyping(menu));
    assert(ToolText(menu,L'1') && ToolText(menu,L'2'));
    Before(Category(PressOption,0));
    assert(optionFocus == 11);
    Before(Category(PressOption,11));
    assert(EditorKey(menu,"R",false));
    assert(PageKey(menu,true,false) && answer);
    Reply(0);
    assert(beforeValues == valueControlLookups);
    Before(Category(PressCategory,2));
    assert(optionCount==4 && optionFocus==0 && ToolTyping(menu));
    Before(Category(SelectOption,1));
    assert(optionFocus==2 && !ToolTyping(menu));
    Before(Category(SetupOption,2));
    assert(settings::ui::dropdownArrow);
    assert(rowLabel==L"Filter" && valueText==L"All Mods" && helpText==Browser::descriptions[Browser::All]);
    Before(Category(PressOption,2));
    assert(choiceCount==5 && choiceFocus==0);
    Before(Category(SelectChoice,Browser::Restart));
    assert(PageKey(menu,true,false) && optionCount==4 && optionFocus==2);
    Before(Category(SetupOption,2));
    assert(valueText==L"All Mods");
    Before(Category(SelectOption,1));
    assert(optionFocus==0 && ToolTyping(menu));
    Before(Category(PressOption,0));
    assert(settings::ui::matches==18 && settings::ui::eligible==18);
    assert(ToolText(menu,L'z') && count==5 && EditorKey(menu,"Delete",false) && count==22);
    const int beforeTyping=optionRefreshes;
    for (auto c:std::wstring(L"AUTHOR")) assert(ToolText(menu,c));
    assert(beforeTyping==optionRefreshes && ToolTyping(menu));
    assert(settings::ui::matches==1 && settings::ui::searchText==L"AUTHOR" && count==5);
    assert(PageKey(menu,true,false) && settings::ui::matches==-1 && count==5);
    Before(Category(PressCategory,4));
    assert(optionCount == 3 && activeName == L"Example 3");
    Before(Category(SetupOption,0));
    assert(settings::ui::rowStyle==settings::ui::RowStyle::Action);
    Before(Category(PressOption,0));
    assert(answer);
    Reply(0);
    Before(Category(SelectOption,1));
    assert(optionFocus==2);
    Before(Category(SelectOption,1));
    assert(optionFocus==0);
    Before(Category(PressOption,2));
    assert(choiceCount == 2); // variant, no priority slider
    PageKey(menu,true,false);
    PageKey(menu,true,false);
    assert(focus == 4 && EditorKey(menu,"Gamepad_FaceButton_Top",false) && answer);
    Reply(1);
    Before(Category(PressCategory,2));
    Before(Category(SetupOption,3));
    assert(!settings::ui::dropdownArrow);
    Before(Category(SelectOption,3));
    assert(settings::ui::dialogLine==3 && settings::ui::actionFocus==3);
    Before(Category(SelectOption,2));
    assert(settings::ui::actionFocus==-1);
    Before(Category(SelectOption,3));
    assert(rowLabel==L"Clear Search & Filters" && settings::ui::lastColumn==ActionKind::Apply && valueText==L"Clear");
    Before(Category(PressOption,3));
    assert(count == 22);
    Before(Category(PressCategory,2));
    Before(Category(PressOption,2));
    assert(choiceCount == 5 && choiceFocus == Browser::All);
    Before(Category(PressChoice,Browser::Restart));
    assert(count == 5);
    Before(Category(PressCategory,2));
    Before(Category(PressOption,2));
    assert(choiceFocus == Browser::Restart);
    assert(PageKey(menu,true,false) && PageKey(menu,true,false));
    assert(PageKey(menu,true,false) && answer);
    Reply(0);
    assert(count == 8);
    // Use an independent browser so the long names do not change the
    // alphabetical order in the favorites and pointer tests above.
    ++menu;
    orderNamesTest=true;
    Begin(7);
    Before(Category(PressCategory,7));
    Before(Category(PressCategory,1));
    assert(settings::ui::orderNames[10]==L"Renegade Collar EC Rubber Collar");
    assert(settings::ui::orderNames[11]==std::wstring(100,L'W')+L" End");
    assert(settings::ui::orderNames[17].empty());
    assert(settings::ui::orderNames[18].find(L"Example 17  [Off]")==0);
    assert(PageKey(menu,true,false) && PageKey(menu,true,false));
    orderNamesTest=false;
    ++menu;
    groupedTest = true;
    Begin(7);
    Before(Category(PressCategory,7));
    Before(Category(PressCategory,1));
    assert(settings::ui::ranks[0] == 0 && settings::ui::ranks[1] == 1);
    assert(settings::ui::ranks[4] == 0 && settings::ui::ranks[5] == 1);
    assert(optionCount == 7 && optionFocus == 1 && settings::ui::rowStyle == settings::ui::RowStyle::Action);
    const int beforeClose = optionRefreshes;
    assert(PageKey(menu,true,false));
    assert(optionRefreshes == beforeClose && Before(Category(SetupOption,0)) == Action::Consume);
    Before(Category(PressCategory,1));
    assert(optionFocus == 1 && settings::ui::ranks[1] == 1);
    Before(Category(PressOption,0)); // heading cannot pick up a package
    settings::ui::Select(options,3);
    settings::ui::Select(options,4);
    assert(optionFocus == 5 && settings::ui::actionFocus == 5);
    settings::ui::Select(options,4);
    assert(optionFocus == 3);
    const int initialRefreshes = optionRefreshes;
    Before(Category(PressOption,3));
    Before(Category(SetupOption,3));
    assert(settings::ui::rowStyle == settings::ui::RowStyle::Held);
    Before(Category(SetupOption,4));
    assert(settings::ui::rowStyle == settings::ui::RowStyle::Heading);
    Before(Category(SetupOption,5));
    assert(settings::ui::rowStyle == settings::ui::RowStyle::Muted);
    settings::ui::Select(options,4);
    assert(optionFocus == 3);
    settings::ui::Select(options,5);
    assert(optionFocus == 3);
    assert(PageKey(menu,true,false));
    assert(optionRefreshes == initialRefreshes);
    settings::ui::Select(options,5);
    Before(Category(PressOption,5));
    assert(EditorKey(menu,"G",false) && ToolText(menu,L'2'));
    Before(Category(PressOption,0));
    assert(optionFocus == 6);
    Before(Category(PressOption,6));
    assert(PageKey(menu,true,false) && answer);
    Reply(1);
    assert((lastOrder == std::vector<size_t>{1,3,5,4,2}));
    assert(settings::ui::rowStyle == settings::ui::RowStyle::Default);
    Before(Category(PressCategory,1));
    assert(OrderDrag(menu,1,6,true) && optionFocus == 3);
    assert(PageKey(menu,true,false) && answer);
    Reply(0);
    assert(PageKey(menu,true,false));
    Before(Category(PressCategory,7));
    settings::ui::failComposition = true;
    Before(Category(PressCategory,1));
    assert(optionCount == 7 && settings::ui::actionFocus == -1 && focus == 1 && caption == L"Mods");
    settings::ui::failComposition = false;
    const int beforeStock = optionRefreshes;
    assert(PageKey(menu,true,false));
    assert(optionRefreshes == beforeStock + 1 && Before(Category(SetupOption,0)) == Action::Stock);
    // A freshly constructed Options widget skips the stock category page in the field.
    using settings::live::Key;
    ++menu;
    origin=Origin::System;
    fieldFixture=true;
    denseSlider=true;
    browserTest=groupedTest=browserTestWidgets=inventory=restartMode=false;
    fieldCount=3;
    modCount=1;
    count=optionCount=7;
    assert(!OpenFieldOptions(menu));
    assert(Before(Category(SetupCategory,0))==Action::Stock);
    AfterStock(Category(SetupCategory,0));
    AfterStock(Category(SetupOption,0));
    assert(OpenFieldOptions(menu) && fieldReads==1 && caption==L"Mods" && count==3 && focus==2);
    assert(guide.find(L"All Mods") != std::wstring::npos && guide.find(navigation) != std::wstring::npos);
    assert(FieldKey(menu,Key::Reset) && savedFavorites.count(L"example.field"));
    assert(guide.find(L"Unfavorite") != std::wstring::npos);
    assert(FieldKey(menu,Key::Reset) && savedFavorites.empty());
    const auto beforeOpen=rowPasses;
    assert(FieldKey(menu,Key::Confirm) && optionCount==3);
    assert(rowDepth==0 && rowPasses==beforeOpen+1);
    assert(settings::ui::fieldHelp==L"Tips");
    std::wstring worldLabel,worldValue,worldKeys;
    assert(settings::ui::splitVisible && settings::ui::splitIndex==0);
    assert(FieldWorldLine(menu,worldLabel,worldValue,worldKeys) && worldLabel==L"Hints" && worldValue==L"On");
    assert(guide.find(L"Show World")!=guide.npos);
    const int previousCommits=commits;
    assert(FieldKey(menu,Key::Confirm) && FieldKey(menu,Key::Up));
    assert(settings::ui::fieldHelp.empty());
    assert(FieldKey(menu,Key::Back) && commits==previousCommits);
    assert(settings::ui::fieldHelp==L"Tips");
    assert(FieldKey(menu,Key::Confirm) && FieldKey(menu,Key::Up));
    assert(FieldKey(menu,Key::Confirm) && commits==previousCommits+1 && committedValue==0);
    assert(FieldKey(menu,Key::Down,true) && settings::ui::fieldHelp==L"Slider");
    assert(FieldKey(menu,Key::Confirm,true) && settings::ui::fieldHelp.empty());
    assert(wheelOwner==menu && mouseInput.slider && !mouseInput.arrows);
    assert(guide.find(L"<button=vert>")!=guide.npos && guide.find(L"Shift")==guide.npos);
    assert(ScrollWheel(120,true) && row==L"264");
    assert(guide.find(L"Shift + Mouse Wheel")!=guide.npos);
    assert(ScrollWheel(-120) && row==L"263");
    assert(ScrollWheel(-120,true) && row==L"253");
    assert(ScrollWheel(120) && row==L"254");
    assert(FieldKey(menu,Key::Up,true) && row==L"264");
    assert(settings::ui::splitIndex==1 && settings::ui::splitDraft==264);
    assert(FieldWorldLine(menu,worldLabel,worldValue,worldKeys) && worldValue==L"264" &&
           worldLabel.find(L"draft")!=worldLabel.npos);
    assert(guide.find(L"<button=vert>")!=guide.npos);
    assert(FieldKey(menu,Key::Left) && row==L"263");
    assert(guide.find(L"Shift + Mouse Wheel")!=guide.npos);
    assert(FieldKey(menu,Key::Down) && row==L"253");
    assert(FieldKey(menu,Key::Back) && commits==previousCommits+1);
    assert(!wheelOwner && !ScrollWheel(120,true));
    denseSlider=false;
    assert(FieldKey(menu,Key::Back) && focus==2);
    assert(!FieldWorldLine(menu,worldLabel,worldValue,worldKeys));
    assert(!settings::ui::splitVisible && settings::ui::fieldHelp.empty());
    assert(FieldKey(menu,Key::Up) && focus==0);
    assert(FieldKey(menu,Key::Down) && focus==2);
    assert(FieldKey(menu,Key::Up) && focus==0);
    assert(FieldKey(menu,Key::Confirm) && FieldKey(menu,Key::Down) && FieldKey(menu,Key::Confirm) && choiceCount==6);
    assert(FieldKey(menu,Key::Down) && FieldKey(menu,Key::Confirm));
    assert(!FieldKey(menu,Key::Back));
    CloseFieldOptions(menu);
    assert(guide.empty());
    assert(!FieldKey(menu,Key::Confirm));
    ++menu;
    Begin(7);
    assert(count==8);
    assert(Before(Category(PressCategory,7))==Action::Open);
    EditorKey(menu,"Gamepad_FaceButton_Bottom",false);
    assert(OverlayFromController());
    KeyboardMouseInput(menu);
    assert(!OverlayFromController());
    assert(LeaveModsForOverlay()==menu && !LeaveModsForOverlay());
    assert(Before(Category(SetupOption,0))==Action::Stock);
    std::puts("MCM navigation, recycling, fallback, and stock routing passed");
}
