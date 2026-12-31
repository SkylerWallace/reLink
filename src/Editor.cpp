#include "Editor.h"
#include "BlueprintConfig.h"
#include "SettingsLayout.h"
#include "NativeIcons.h"
#include "LiveSettings.h"
#include "Startup.h"
#include "rebirth_addr.h"
#include "RegisteredPages.h"
#include "Management.h"
#include "ModBrowser.h"
#include "MenuKeys.h"
#include "KeyboardHints.h"
#include "Widgets.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <cwchar>

namespace settings::mcm {
namespace {
using ui::Obj;

// Keep the rounded button, list focus, and footer on the same command.
const wchar_t* DialogButton(const Mod& mod,const Field& field) {
    // Folder dropdowns still display their authored value and use Choose.
    if (field.column==ActionKind::Folder)
        return mod.framework || field.presentation==Presentation::Button ? L"Browse" : nullptr;
    if (field.column!=ActionKind::Apply || !field.Contains(field.saved)) return nullptr;
    if (mod.framework && field.directory==-5) return L"Create";
    const auto caption=field.choices[field.saved].c_str();
    if (!_wcsicmp(caption,L"Confirm")) return L"Confirm";
    if (!_wcsicmp(caption,L"Apply") || !_wcsicmp(caption,L"OK")) return L"Apply";
    return caption;
}
// Native Options uses 52 design units per setting and 49 per choice.
constexpr int visibleSettings = 12;
constexpr float rowHeight = 52.f;
constexpr float choiceHeight = 49.f;
// Relative to the select panel's native anchor, clear of the help strip.
constexpr float choiceBottom = 780.f;
bool editorsRegistered = false;

const std::wstring& SettingHelp(const Field& field) {
    static const std::wstring scheduled=L"Scheduled. Close the game and start it again with reLink to rebuild the shared shader cache.";
    static const std::wstring unknown=L"Cannot verify shader cache ownership. Check the reLink log and restart the game.";
    if (field.rebuildShaderCache && field.saved) return field.saved==1 ? scheduled : unknown;
    return field.help;
}

bool Preference(const Field& field) {
    return !field.action && field.command == Command::None;
}

}

bool Editor::CanReset(bool all) const {
    const auto& mod=Current();
    if (mod.framework || mod.readOnly) return false;
    if (!all) return mod.Contains(focused) && (Preference(mod.fields[focused]) || mod.fields[focused].hotkey);
    if (tree.api) return tree.reset;
    return std::any_of(mod.fields.begin(),mod.fields.end(),[&](const auto& field){
        return field.Within(rows.scope) && Preference(field);
    });
}

int Editor::VisibleRows() const { return visibleSettings-(tabs.panel ? 2 : 0); }

std::wstring Editor::Caption() const {
    if (tabs.panel && parents.size()==tabDepth) return tabLinks.view.fields[tabs.active].label;
    if (Nested()) return parents.back().label;
    return inset ? L"Settings" : Current().DisplayName();
}

bool Editor::WriteHeading(bool banner) const {
    const auto& mod=Current();
    if (!Nested() && !banner) {
        if (!mod.inspect && !(inset && mod.readOnly)) return ui::SetText(title,Caption().c_str());
        std::vector<std::wstring> path{L"Information"};
        path.insert(path.end(),mod.informationPath.begin(),mod.informationPath.end());
        return ui::SetPath(title,path);
    }
    const auto& root=joined.provider ? joined : mods[selected];
    if (!Nested()) return ui::SetPath(header[0],{ui::HeaderTitle(root)},true);
    std::vector<std::wstring> path{banner || !inset ? root.DisplayName() : L"Settings"};
    for (size_t i=0;i<parents.size();++i) {
        path.push_back(parents[i].label);
        if (tabs.panel && i+1==tabDepth) path.push_back(tabLinks.view.fields[tabs.active].label);
    }
    return ui::SetPath(banner ? header[0] : title,path,banner);
}

bool Editor::ShowPage(int key) {
    busy=true;
    split.Clear(menu);
    artwork.clear();
    if (inset && !tabs.panel && WantsSplit(Current(),rows.scope)) split.Open(menu,Current(),rows.scope);
    if (inset && header[2]) ui::Visibility(header[2],split.panel ? 2 : 3);
    if (tree.api) Current().name=Caption();
    rows.items.clear(); // Always restore the old viewport, even for equal counts.
    if (inset) inset=96.f+(tabs.panel ? tabs.Height()+16.f : 0.f);
    const bool ok=ui::Panel(titlePanel,true,inset) && ui::Panel(listPanel,true,inset) &&
        (!inset || WriteHeading(true)) &&
        WriteHeading() && Relayout(key);
    busy=false;
    Trace("MCM nested depth=%zu rows=%d focus=%d ok=%d",parents.size(),rows.Count(),focused,ok);
    Hints(true);
    return ok && !failed;
}

bool Editor::SelectTab(int index) {
    if (!visible || busy || !tabs.panel || edit.Active() || !tabLinks.view.Contains(index)) return false;
    if (index==tabs.active) return tabs.Scroll(tabs.Reveal(index),true);
    busy=true;
    const int old=tabs.active;
    if (rows.tab>=0) {
        const auto& mod=Current();
        if (tabs.Show(menu,tabLinks.view,index,controller,fieldMode)) {
            if (mod.Contains(focused)) tabFocus[old]=mod.fields[focused].id;
            rows.tab=index;
            int target=mod.tabs[index].fields.front();
            for (int i:mod.tabs[index].fields)
                if (mod.fields[i].id==tabFocus[index]) target=i;
            if (!WriteHeading() || !Relayout(target)) failed=true;
            Trace("MCM layout tab=%d row=%d",index,focused);
        }
        busy=false;
        Hints(true);
        return true;
    }
    pages::TreePage child;
    if (!child.Load(tabLinks.api,tabLinks.ChildPath(index)) ||
        !tabs.Show(menu,tabLinks.view,index,controller,fieldMode)) {
        busy=false;
        ui::SetText(title,L"Page unavailable");
        return true;
    }
    // A switch leaves the nested branch. Remember the root row by ID so
    // providers can reorder or remove entries between visits.
    const auto& root=parents.size()==tabDepth ? tree : parents[tabDepth].tree;
    const int focus=parents.size()==tabDepth ? focused : parents[tabDepth].focus;
    if (root.view.Contains(focus)) tabFocus[old]=root.view.fields[focus].id;
    parents.resize(tabDepth);
    rows={};
    tree=std::move(child);
    int target=0;
    for (int i=0;tree.view.Contains(i);++i)
        if (tree.view.fields[i].id==tabFocus[index]) target=i;
    if (!ShowPage(target)) failed=true;
    return true;
}

bool Editor::Navigate(int key) {
    const auto& mod=Current();
    const bool dynamic=tree.api || (mod.provider && mod.provider->version==RF_SETTINGS_PAGE_V2);
    const auto label=rows.Link(key) ? rows.Label(key) : mod.fields[key].label;
    SettingRows next;
    pages::TreePage child;
    if (dynamic) {
        auto api=tree.api ? tree.api : reinterpret_cast<const RF_SettingsPageV2*>(mod.provider);
        const auto route=tree.api ? tree.ChildPath(key) : std::wstring{};
        if (parents.size()>=8 || !child.Load(api,route)) {
            Trace("MCM unavailable child page depth=%zu",parents.size());
            return ui::SetText(title,L"Page unavailable");
        }
        if (child.tabs && inset && !tabs.panel && parents.size()+1<8) {
            pages::TreePage first;
            if (first.Load(api,child.ChildPath(0)) && tabs.Show(menu,child.view,0,controller,fieldMode)) {
                tabDepth=parents.size()+1;
                tabFocus.assign(child.view.fields.size(),{});
                tabLinks=std::move(child);
                child=std::move(first);
            }
        }
    } else next.scope=rows.scope.empty() ? label : rows.scope+L"/"+label;
    float offset{};
    scroll.Offset(offset);
    parents.push_back({std::move(rows),std::move(tree),key,offset,label});
    rows=std::move(next);
    tree=std::move(child);
    rows.Build(Current());
    return !rows.items.empty() && ShowPage(rows.items.front());
}

bool Editor::Change(int row,int value,bool all,bool restore) {
    if (!tree.api) {
        auto& target=mods[selected].menuPage>=0 ? mods[mods[selected].menuPage] : mods[selected];
        if (!all && target.provider && target.Contains(row) && target.fields[row].rebuildShaderCache) {
            if (mode!=Mode::ConfirmValue || restore ||
                startup::ShaderRebuild(target.provider->id,true)!=shader_cache::Rebuild::Scheduled) return false;
            target.fields[row].saved=target.fields[row].active=1;
            UpdateJoinedView();
            return true;
        }
        const auto& scope=rows.tab>=0 ? target.tabs[rows.tab].id : rows.scope;
        const bool saved=all ? RestoreAllDefaults(target,scope) : Commit(target,row,value);
        RefreshClientOptions(target);
        if (joined.client || (saved && (joined.provider || joined.fixedStartup))) UpdateJoinedView();
        return saved;
    }
    const auto& field=Current().fields[row];
    if (!tree.api->change(tree.path.c_str(),all ? nullptr : field.id.c_str(),restore || all ? -1 : value))
        return false;
    // Re-read dependent choices and the active snapshot after every commit.
    if (!tree.Load(tree.api,tree.path)) {
        failed=true;
        return false;
    }
    Current().name=Caption();
    return true;
}
void EnableEditor(bool available) { editorsRegistered = available; }

// Original Reunion owns the wardrobe and its settings. Preserve Vortex's
// deployment row while distinguishing installed files from a live actor.
static void DresscodePage(Mod& mod,Obj menu) {
    const auto state=ui::InspectDresscode(menu);
    const bool loaded=state==ui::DresscodeState::Present;
    const bool reunion=state!=ui::DresscodeState::NoReunion;
    Trace("Blueprint external Reunion instance=%d Dresscode actor=%d",reunion,loaded);
    mod.description=loaded ? L"Open Dresscode in Reunion Mod Menu to change outfits." :
        reunion ? L"Reunion is active. Check Dresscode in the field after loading a save." :
                  L"Dresscode needs original Reunion and its data library. Check Reunion startup.";
    if (!mod.fields.empty() && mod.fields.front().label==L"Requires") mod.fields.clear();
    mod.fields.push_back({L"",L"Reunion",mod.description,Control::Dropdown,
                          {reunion ? L"Active" : L"Not detected"}});
    mod.fields.push_back({L"",L"Dresscode",mod.description,Control::Dropdown,
                          {loaded ? L"Loaded" : L"Not detected"}});
}

bool Editor::Prepare(Obj owner, Obj options) {
    if (!editorsRegistered) return false;
    menu = owner;
    listPanel = ui::Find(owner, "Options_List");
    list = ui::Find(listPanel, "SettingList");
    titlePanel = ui::Find(owner, "Pnl_Title");
    title = ui::Find(owner, "Txt_Title");
    popup = ui::Find(owner, "Options_SelectList");
    choices = ui::Find(popup, "SelectList");
    gaugePanel = ui::Find(owner, "Options_Gauge");
    gauge = ui::Find(gaugePanel, "Gauge");
    const bool validRows = list == options && ui::Bound(list, "EndVirtualScrollBox", menu, "OnOptionListSetupItem");
    const bool select = ui::Bound(choices, "EndListBox", menu, "OnSelectListSetupItem");
    const bool range = ui::Bound(gauge, "EndVirtualScrollBox", menu, "OnSetupGaugeItem");
    const bool panels = ui::EditorReady() && titlePanel && ui::IsA(title, "EndTextBlock") &&
                        ui::IsA(ui::Find(gaugePanel, "Txt_Setting"), "EndTextBlock");
    if (!validRows || !select || !range || !panels) {
        Trace("MCM editor unavailable rows=%d select=%d range=%d panels=%d", validRows, select, range, panels);
        return false;
    }
    const auto start=std::chrono::steady_clock::now();
    mods = fieldMode ? FieldMods() : DiscoverMods(/*includeLegacy=*/true);
    const auto discovered=std::chrono::steady_clock::now();
    for (auto& mod:mods)
        if (mod.readOnly && mod.reunionWardrobe) DresscodePage(mod,menu);
    pages::Actions(mods,!lightBackground);
    if (!fieldMode) libraries.Insert(mods);
    pages::LinkMenuPages(mods);
    if (fieldMode) for (auto& mod:mods) if (mod.proxy && !mod.proxy.locked) {
        mod.proxy.locked=true;
        mod.fields.front().help=L"Use title Options to change standalone startup.";
    }
    Trace("MCM registry count=%zu discovery_us=%lld total_us=%lld",mods.size(),
          static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(discovered-start).count()),
          static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count()));
    for (const auto& mod : mods) {
        Trace("MCM registered id=%ls fields=%zu", mod.id.c_str(), mod.fields.size());
        if (mod.restart || mod.live || mod.readOnly)
            Trace("MCM capabilities live=%d restart=%d inventory=%d", mod.live, mod.restart, mod.readOnly);
        for (size_t i = 0; i < mod.fields.size(); ++i)
            Trace("MCM value row=%zu index=%d", i, mod.fields[i].saved);
    }
    return fieldMode || !mods.empty();
}

void Editor::SliderHints() {
    std::wstring extra=controller ?
        L"<button=horz>\u00a0Adjust    <button=vert>\u00a0Jump 10" :
        L"<button=horz>\u00a0Adjust    Shift + Mouse Wheel\u00a0Jump 10";
    if (fieldMode) extra+=controller ? L"    LB\u00a0Show World" : L"    F3\u00a0Show World";
    shortcut.Actions(menu,extra.c_str());
}

void Editor::SetController(bool active) {
    if (controller==active) return;
    controller=active;
    if (visible && tabs.panel) tabs.Prompts(controller,fieldMode);
    if (visible && !busy && edit.Active() && mode==Mode::Value && ActiveField().type==Control::Slider)
        SliderHints();
    else if (visible && fieldMode && !busy && !edit.Active()) Hints(true);
}

bool Editor::WorldLine(std::wstring& label,std::wstring& value,std::wstring& hint) const {
    if (!visible || !fieldMode || failed || busy || mode!=Mode::Value) return false;
    const auto& mod=Current();
    const auto key=edit.Active() ? edit.row : focused;
    if (mod.framework || mod.readOnly || !mod.Contains(key)) return false;
    const auto& f=mod.fields[key];
    if (f.action || f.command!=Command::None || f.presentation==Presentation::Button ||
        f.presentation==Presentation::Radio || f.presentation==Presentation::Search ||
        f.presentation==Presentation::Text || f.presentation==Presentation::Number) return false;
    const int choice=edit.Active() ? edit.draft : f.saved;
    if (!f.Contains(choice)) return false;
    label=f.label;
    value=f.choices[choice];
    if (edit.Active()) label+=L"  (draft)";
    else if (f.Pending()) label+=L"  (pending restart)";
    else if (f.apply==Apply::Restart) label+=L"  (requires restart)";
    hint=controller ? L"LB  Show Menu      A  Confirm      B  Back" :
                      L"F3  Show Menu      Enter  Confirm      Esc  Back";
    return true;
}

void Editor::Hints(bool open) {
    const bool page = open && visible && !edit.Active();
    if (visible && !busy) TrackLabel();
    const bool reset = page && CanReset(false);
    const bool all = page && CanReset(true);
    const auto keys = reset && !all ? L"<button=triangle>\u00a0Reset" : reset ? L"<button=triangle>\u00a0Reset    <button=square>\u00a0Reset All" :
                      all ? L"<button=square>\u00a0Reset All" : nullptr;
    if (!open) {
        helpStrip.Clear();
        shortcut.Clear();
    }
    else if (visible) {
        const auto& mod = Current();
        const auto* row=mod.Contains(focused) ? &mod.fields[focused] : nullptr;
        const auto dialog=page && row ? DialogButton(mod,*row) : nullptr;
        if (page) {
            const bool action=row && (row->presentation==Presentation::Radio ||
                row->command==Command::Enabled || dialog);
            ui::FocusActionRow(list,action ? rows.Position(focused)+radioChoice : -1);
        }
        if (fieldMode) helpStrip.Show(menu,page && row ? SettingHelp(*row) : L"");
        const bool report=mod.framework && row && row->directory==-5;
        const bool info=(row && row->rebuildShaderCache && row->saved) || (row && row->command==Command::Enabled && mod.StartupLocked()) ||
            (mod.readOnly && !report && !(mod.inspect && row && !row->id.empty())) ||
            (mod.framework && row && row->directory==-3);
        const wchar_t* confirm=L"Confirm";
        if (page) {
            if (rows.Link(focused) || (row && row->column==ActionKind::Page)) confirm=L"Open";
            else if (dialog) confirm=dialog;
            else if (row && row->column==ActionKind::Folder) confirm=L"Choose";
        }
        if (Capturing()) shortcut.Actions(menu,capture.device==RF_PAGE_CONTROLLER ?
            L"<button=cancel>  Cancel    Hold <button=cancel> 1s  Clear" : L"Backspace  Clear    Esc  Cancel");
        else if (Typing() && mod.fields[edit.row].presentation==Presentation::Search)
            shortcut.Actions(menu, ActiveField().choices.size()>popupRows ?
                L"<button=vert>\u00a0Choose    <button=horz>\u00a0Jump    <button=R3>\u00a0Steam Keyboard" :
                L"<button=vert>\u00a0Choose    <button=R3>\u00a0Steam Keyboard");
        else if (edit.Active() && mode==Mode::Value && ActiveField().type==Control::Slider)
            SliderHints();
        else if (edit.Active() && (mode == Mode::Value || longChoices))
            shortcut.Actions(menu, longChoices && ActiveField().choices.size()>popupRows ?
                L"<button=vert>\u00a0Choose    <button=horz>\u00a0Jump" : L"<button=vert>\u00a0Choose");
        else if (fieldMode && page && !info) {
            std::wstring label,value,hint;
            std::wstring extra=keys ? keys : L"";
            if (WorldLine(label,value,hint)) {
                if (!extra.empty()) extra+=L"    ";
                extra+=controller ? L"LB\u00a0Show World" : L"F3\u00a0Show World";
            }
            shortcut.Actions(menu,extra.empty() ? nullptr : extra.c_str(),confirm);
        } else shortcut.Actions(menu, keys, info ? nullptr : confirm);
    }
    ui::Notice(menu, notice, open && PendingRestart(mods) ? L"Restart pending" : nullptr, lightBackground);
}

void Editor::UpdateJoinedView() {
    const auto& package=mods[selected];
    if (package.fixedStartup) {
        joined=package;
        Field field{L"@enabled",L"Enabled",
            package.reunionWardrobe || package.id==L"@plugin/GetLeid" ?
                L"Reunion controls startup. reLink could not verify a separate content switch for this mod." :
            package.vortex ? L"reLink cannot control startup for this deployment. Enable or disable it in Vortex." :
                L"Startup is controlled outside reLink.",Control::Toggle,{L"Off",L"On"}};
        field.command=Command::Enabled;
        field.presentation=Presentation::Switch;
        field.active=field.saved=field.initial=1;
        joined.manager.first=joined.fields.size();
        joined.fields.push_back(std::move(field));
        return;
    }
    if (!package.client) {
        joined=package.menuPage<0 ? Mod{} : pages::JoinedView(package,mods[package.menuPage]);
        return;
    }
    // Never append a management row to the provider's indexed snapshot.
    joined=package;
    if (package.readOnly) {
        joined.fields.clear();
        joined.tabs.clear();
        joined.readOnly=false;
        joined.description=package.client.paused ? L"Enable Modded Command Menu and restart to use this mod." :
            package.client.active ? L"Live settings are unavailable." :
            L"Enable this mod and restart to edit its settings.";
    }
    Field field{L"@enabled",L"Enabled",L"Start this mod with reLink on the next launch.",
                Control::Toggle,{L"Off",L"On"}};
    if (!package.client.archive.empty())
        field.help=L"Reunion loads this mod. Turn it off to skip its content on the next launch without moving any files.";
    else if (package.fileStem==blueprint::commandPlugin)
        field.help=L"Turning this off also disables mods that require Modded Command Menu until you turn it back on.";
    else if (package.client.paused)
        field.help=L"This preference is saved. The mod also needs Modded Command Menu to start.";
    field.presentation=Presentation::Switch;
    field.command=Command::Enabled;
    field.apply=Apply::Restart;
    field.initial=1;
    field.saved=package.client.saved;
    field.active=package.client.active;
    joined.manager.first=joined.fields.size();
    joined.fields.push_back(std::move(field));
}

bool Editor::ChangeManagement(int row,int value,std::wstring& error) {
    if (joined.client) {
        if (row!=int(joined.manager.first) || !SaveClientStartup(mods[selected],value!=0)) return false;
        UpdateClientDependencies(mods,mods[selected]);
        UpdateJoinedView();
        return true;
    }
    if (!joined.provider) return Manage(mods,selected,row,value,error);
    const int local=row-int(joined.manager.first);
    if (!mods[selected].Contains(local)) return false;
    const bool saved=Manage(mods,selected,local,value,error);
    if (saved) UpdateJoinedView();
    return saved;
}

void Editor::LayoutTabs(const Mod& mod,const std::wstring& active) {
    if (inset && !mod.readOnly && !mod.tabs.empty()) {
        int index=0;
        for (const auto& tab:mod.tabs) {
            if (tab.id==active) index=int(tabLinks.view.fields.size());
            Field link;
            link.id=tab.id;
            link.label=tab.label;
            link.labelIcon=tab.icon;
            tabLinks.view.fields.push_back(std::move(link));
        }
        if (tabs.Show(menu,tabLinks.view,index,controller,fieldMode) &&
            (!split.panel || ui::Move(split.panel,0,tabs.Height()+16.f))) {
            inset+=tabs.Height()+16.f;
            rows.tab=index;
            tabFocus.resize(mod.tabs.size());
        } else {
            tabs.Clear();
            tabLinks={};
        }
    }
}

bool Editor::Open(int count, int index) {
    using Clock=std::chrono::steady_clock;
    const auto start=Clock::now();
    if (visible || count <= 0 || index < 0 || index >= static_cast<int>(mods.size()) ||
        list != ui::Find(listPanel, "SettingList")) return false;
    parents.clear();
    tree={};
    rows={};
    selected = index;
    RefreshClientOptions(mods[selected]);
    auto& page=mods[selected].menuPage>=0 ? mods[mods[selected].menuPage] : mods[selected];
    if (page.provider) for (auto& field:page.fields) if (field.rebuildShaderCache) {
        const auto status=startup::ShaderRebuild(page.provider->id,false);
        field.saved=field.active=status==shader_cache::Rebuild::Scheduled ? 1 :
            status==shader_cache::Rebuild::Available ? 0 : 2;
    }
    UpdateJoinedView();
    // Share validated memory regions through synchronous row setup and
    // selection. Start after provider calls, and release before returning.
    rebirth_addr::LiveReadBatch reads;
    ui::WidgetBatch draw;
    const auto ready=Clock::now();
    focused = 0;
    const auto& mod = Current();
    stockCount = count;
    // SetItemCount and SetSelectedIndex can call back before returning.
    visible = busy = true;
    failed = false;
    if (WantsSplit(mod,rows.scope)) split.Open(menu,mod,rows.scope);
    inset = ui::ShowHeader(menu, mod, header, lightBackground,fieldMode,!!split.panel) ? 96.f : 0.f;
    if (!inset) split.Clear(menu);
    LayoutTabs(mod);
    Trace("MCM page id=%ls header=%d banner=%d", mod.id.c_str(), inset > 0, header[2] != 0);
    rows.folded.clear();
    rows.Build(mod);
    artwork.clear();
    if (!rows.Count()) { busy=false; return false; }
    radioChoice=0;
    focused=rows.items.front();
    const bool ok = scroll.Fit(list, rows.Count(), VisibleRows(), ui::ScrollSide::Right) &&
                    WriteHeading() &&
                    ui::Panel(titlePanel, true, inset) && ui::Panel(listPanel, true, inset) &&
                    ui::Count(list, rows.Count()) && ui::Refresh(list) && ui::Select(list, 0);
    busy = false;
    if (ok && !failed) { ListenForMouse(menu); Artwork(focused); Hints(true); }
    if (ok && !failed && mod.framework) reportStart=ui::SampleGameFrames();
    using Ms=std::chrono::duration<double,std::milli>;
    Trace("MCM settings open ok=%d fields=%zu prepare=%.2fms draw=%.2fms", ok && !failed, mod.fields.size(),
          Ms(ready-start).count(),Ms(Clock::now()-ready).count());
    return ok && !failed;
}

bool Editor::Close() {
    if (!visible) return true;
    busy = true;
    if (edit.Active()) Finish(false);
    // Return ownership before stock setup runs. Do not select a stock
    // option or dispatch a change while restoring the original count.
    ListenForMouse(0);
    visible = false;
    ui::TrackTitle();
    longLabels.clear();
    parents.clear();
    tabs.Clear();
    tabLinks={};
    tabFocus.clear();
    tabDepth=0;
    tree={};
    shortcut.Actions(menu);
    split.Clear(menu);
    ui::RestoreActionRows();
    helpStrip.Clear();
    ui::RemoveHeader(header);
    const bool hidden = ui::Panel(listPanel, false) && ui::Panel(titlePanel, false);
    const bool layout = scroll.Restore();
    // Let the browser repopulate stock controls only once it hands back
    // the screen. Refreshing here reattaches Gameplay's button prompts.
    const bool restored = ui::Count(list, stockCount) && layout;
    busy = false;
    Trace("MCM settings back restored=%d", hidden && restored);
    return hidden && restored;
}

bool Editor::Relayout(int key) {
    auto previous=rows.items;
    const auto& mod=Current();
    // An edit can remove the last available option on a tab or bring it
    // back. Rebuild the strip only when its membership changes.
    if (!tree.api && inset && (rows.tab>=0 || !mod.tabs.empty()) &&
        !std::equal(mod.tabs.begin(),mod.tabs.end(),tabLinks.view.fields.begin(),tabLinks.view.fields.end(),
            [](const LayoutTab& tab,const Field& link){return tab.id==link.id;})) {
        const auto active=rows.tab>=0 ? tabLinks.view.fields[rows.tab].id : std::wstring{};
        tabs.Clear();
        tabLinks={};
        tabFocus.clear();
        rows.tab=-1;
        inset=96.f;
        LayoutTabs(mod,active);
        if ((split.panel && rows.tab<0 && !ui::Move(split.panel,0,0)) ||
            !ui::Panel(titlePanel,true,inset) || !ui::Panel(listPanel,true,inset)) return false;
        previous.clear();
    }
    rows.Build(Current());
    if (!rows.Count()) return false;
    int index=rows.Position(key);
    focused=rows.items[index];
    if (mod.Contains(focused) && mod.fields[focused].presentation==Presentation::Radio) {
        radioChoice=mod.fields[focused].saved;
        index+=radioChoice;
    } else radioChoice=0;
    ui::TrackTitle();
    longLabels.clear();
    if (previous!=rows.items && (!scroll.Restore() ||
        !scroll.Fit(list,rows.Count(),VisibleRows(),ui::ScrollSide::Right) ||
        !ui::Count(list,rows.Count()))) return false;
    Artwork(focused);
    return ui::Refresh(list) && ui::Select(list,index);
}

void Editor::Artwork(int key) {
    const auto& mod=Current();
    if (split.panel) {
        if (split.Update(menu,mod,key,edit.Active() && mode==Mode::Value ? edit.draft : -1)) return;
        split.Clear(menu);
        artwork.clear();
    }
    const auto name=mod.Contains(key) ? mod.fields[key].preview : L"";
    if (!inset || name==artwork) return;
    artwork=name;
    ui::Preview(menu,mod,header[2],name);
}

void Editor::TrackLabel() {
    if (!edit.Active()) for (const auto& label:longLabels) if (label.row==focused) {
        ui::TrackTitle(label.cell,label.full);
        return;
    }
    ui::TrackTitle();
}

bool Editor::RowLabel(Obj cell,int row,const std::wstring& label) {
    bool shortened{};
    if (!ui::SettingLabel(cell,label,split.panel!=0,shortened)) return false;
    if (shortened) {
        longLabels.push_back({cell,row,label});
        if (row==focused && !busy) TrackLabel();
    }
    return true;
}

bool Editor::Render(const Event& e) {
    auto& mod = Current();
    bool labelIcon=false;
    if (e.kind==SetupOption) {
        const auto* row=mod.Contains(e.index) ? &mod.fields[e.index] : nullptr;
        labelIcon=ui::LabelIcon(e.cell,row ? NativeIconPath(row->labelIcon) : nullptr,row && row->dividerBefore);
        const bool divider=e.index==SettingRows::divider;
        const bool enabled=mod.Contains(e.index) && mod.fields[e.index].command==Command::Enabled;
        if (divider || enabled) {
            rebirth_addr::LiveReadBatch reads;
            ui::Indicator(e.cell,Presentation::Native,false);
            if (divider) return ui::ActionRow(e.cell,rows.Position(e.index),
                                              ui::RowStyle::Heading,0,
                                              L"\u2014\u2014   Mod Settings   \u2014\u2014");
            const auto& field=mod.fields[e.index];
            std::wstring label=field.saved ? L"Enabled" : L"Disabled";
            if (field.blocked) label+=L" (blocked)";
            else if (field.Pending()) label+=L" (pending restart)";
            else if (field.saved && mod.client.paused) label+=L" (paused)";
            else if (field.saved && (!field.active || (mod.proxy && !mod.proxy.loaded))) label+=L" (inactive)";
            if (mod.StartupLocked()) label+=mod.proxy && mod.vortex ? L" (managed by Vortex)" : L" (locked)";
            else if (mod.vortex) label+=L" (Vortex)";
            if (!ui::ActionRow(e.cell,0,mod.StartupLocked() ? ui::RowStyle::Muted : ui::RowStyle::Action,0,label))
                return false;
            if (mod.vortex) ui::VortexBadge(e.cell);
            ui::Indicator(e.cell,Presentation::Switch,field.saved!=0);
            return ui::SetHelp(ui::Find(e.cell,"BattleSetting_Btn"),field.help.c_str());
        }
        ui::RestoreActionRow(e.cell);
    }
    if (e.kind==SetupOption && rows.Link(e.index)) {
        const auto& label=rows.Label(e.index);
        ui::Indicator(e.cell,Presentation::Native,false);
        return RowLabel(e.cell,e.index,label) &&
               ui::ActionValue(e.cell,ActionKind::Page,rows.LinkCaption(e.index),!!split.panel) &&
               ui::SetHelp(ui::Find(e.cell,"BattleSetting_Btn"),label.c_str());
    }
    if (e.kind==SetupOption && e.index<0 && mod.Contains(~e.index)) {
        const auto& group=mod.fields[~e.index].group;
        const bool closed=rows.folded.count(group)!=0;
        ui::Indicator(e.cell,Presentation::Native,false);
        return ui::SetText(ui::Find(e.cell,"Txt_Title"),(L"\u2500\u2500  "+group+L"  \u2500\u2500").c_str()) &&
               ui::SetText(ui::Find(e.cell,"Txt_AbilityName"),closed ? L"Expand" : L"Collapse") &&
               ui::SetHelp(ui::Find(e.cell,"BattleSetting_Btn"),group.c_str());
    }
    if (e.kind == SetupOption && mod.Contains(e.index)) {
        const auto& field = mod.fields[e.index];
        ui::Dim(ui::Find(e.cell, "Txt_Title"), false);
        ui::Dim(ui::Find(e.cell, "Txt_AbilityName"), false);
        const auto button = ui::Find(e.cell, "BattleSetting_Btn");
        ui::Indicator(e.cell,field.presentation,field.saved!=0);
        // Every settings page uses the native label/value columns, including
        // the directory picker, toggles, and read-only package information.
        auto draw = [&](const std::wstring& value) {
            const auto label=(labelIcon ? L"        " : L"")+field.label;
            if (!RowLabel(e.cell,e.index,label)) return false;
            if (field.column==ActionKind::None) {
                using ui::ValueStyle;
                const bool compact=!!split.panel;
                if (mod.readOnly || (mod.inspect && !field.id.empty()) || (mod.framework && field.directory==-3))
                    return ui::SetText(ui::Find(e.cell,"Txt_AbilityName"),value.c_str());
                if (field.hotkey) {
                    const auto caption=field.hotkey==RF_PAGE_KEYBOARD && !field.blocked && !field.Pending()
                        ? ui::KeyboardLabel(ui::Find(e.cell,"Txt_AbilityName"),field.keyCode,value) : value;
                    return ui::ControlValue(e.cell,ValueStyle::Shortcut,caption,compact);
                }
                switch (field.presentation) {
                case Presentation::Number: return ui::ControlValue(e.cell,ValueStyle::Number,value,compact);
                case Presentation::Text: return ui::ControlValue(e.cell,ValueStyle::Text,value,compact);
                case Presentation::Checkbox:
                case Presentation::Switch: return ui::ControlValue(e.cell,ValueStyle::Toggle,value,compact);
                case Presentation::Native:
                    // Only the native popup draws the slider track.
                    if (field.type==Control::Slider)
                        return ui::SetText(ui::Find(e.cell,"Txt_AbilityName"),value.c_str());
                    // Native On/Off rows also open a choice list.
                    [[fallthrough]];
                case Presentation::Search: return ui::ControlValue(e.cell,ValueStyle::Dropdown,value,compact);
                default: return ui::SetText(ui::Find(e.cell,"Txt_AbilityName"),value.c_str());
                }
            }
            auto caption=value;
            if (field.column==ActionKind::Page && tree.api) caption=L"Open";
            const auto dialog=DialogButton(mod,field);
            if (dialog && field.column==ActionKind::Folder) caption=L"Browse...";
            else if (dialog && ((mod.framework && field.directory==-5) || !_wcsicmp(value.c_str(),L"OK")))
                caption=dialog;
            return ui::ActionValue(e.cell,field.column,caption,!!split.panel,
                                   dialog ? rows.Position(e.index) : -1);
        };
        if (mod.framework || mod.readOnly) {
            return draw(field.choices[field.saved]) &&
                   ui::SetHelp(button, field.help.c_str());
        }
        if (field.rebuildShaderCache && field.saved)
            return draw(field.choices[field.saved]) && ui::SetHelp(button,SettingHelp(field).c_str());
        const auto policy = field.blocked ? L"Blocked. " : field.Pending() ? L"Restart pending. " :
            field.apply == Apply::Restart ? L"Requires restart. " : field.apply == Apply::Live ? L"Live. " : L"";
        const auto help = policy + field.help;
        const auto& value=field.choices[field.saved];
        const auto display = (value.empty() ? std::wstring(L"(empty)") : value) +
            (field.blocked ? L" (blocked)" : field.Pending() ? L" (pending restart)" : L"");
        return draw(display) &&
               ui::SetHelp(button, help.c_str());
    }
    if (!edit.Active()) return true;
    const auto& field = ActiveField();
    if (e.kind == SetupChoice && field.Contains(e.index)) {
        const auto& target = mod.fields[edit.row];
        if (mode==Mode::Directory) ui::ChoiceIcon(e.cell,nullptr);
        if (mode == Mode::Directory)
            return ui::SetText(ui::Find(e.cell, "Txt_Name"), field.choices[e.index].c_str()) &&
                   ui::SetHelp(ui::Find(e.cell, "SelectBtn"), libraries.question.c_str());
        const int original=mode==Mode::Input && e.index<int(input.map.size()) ? input.map[e.index] : e.index;
        const auto path=(mode==Mode::Value || mode==Mode::Input) && original>=0 &&
            size_t(original)<target.choiceIcons.size() ? NativeIconPath(target.choiceIcons[original]) : nullptr;
        const bool icon=ui::ChoiceIcon(e.cell,path);
        if (mode==Mode::Restart && !clientPrompt.empty())
            return ui::SetText(ui::Find(e.cell,"Txt_Name"),field.choices[e.index].c_str()) &&
                   ui::SetHelp(ui::Find(e.cell,"SelectBtn"),clientPrompt.c_str());
        if (mode==Mode::Input || mode==Mode::Capture || icon) {
            const auto text=(icon ? L"       " : L"")+field.choices[e.index];
            return ui::SetText(ui::Find(e.cell,"Txt_Name"),text.c_str()) &&
                ui::SetHelp(ui::Find(e.cell,"SelectBtn"),target.help.c_str());
        }
        wchar_t prompt[192]{};
        if (mode==Mode::ConfirmValue && target.rebuildShaderCache)
            _snwprintf_s(prompt,_TRUNCATE,L"%s? %s",target.label.c_str(),target.help.c_str());
        else if (mode==Mode::ConfirmValue)
            _snwprintf_s(prompt,_TRUNCATE,L"Apply %s? %s",(target.hotkey ? bindingLabel : target.choices[requested]).c_str(),
                         (target.hotkey && !bindingWarning.empty() ? bindingWarning : target.help).c_str());
        else if (mode == Mode::Restart) {
            if (resetAll) swprintf_s(prompt, L"Restore all defaults for %s? Live changes apply now. Others require restarting the game.", (Nested() || rows.tab>=0) ? Caption().c_str() : mod.DisplayName().c_str());
            else swprintf_s(prompt, L"Save %s as %s? Restart the game to apply it.", target.label.c_str(),
                            target.choices[requested].c_str());
        } else if (mode == Mode::ConfirmAll)
            swprintf_s(prompt, L"Restore all settings for %s?", (Nested() || rows.tab>=0) ? Caption().c_str() : mod.DisplayName().c_str());

        return ui::SetText(ui::Find(e.cell, "Txt_Name"), field.choices[e.index].c_str()) &&
               ui::SetHelp(ui::Find(e.cell, "SelectBtn"), mode == Mode::Value ? field.help.c_str() : prompt);
    }
    if (e.kind == SetupGauge) {
        const bool lit = e.index >= 0 && e.index < GaugePosition(field,edit.draft);
        return ui::Visibility(ui::Find(e.cell, "CellOff"), lit ? 2 : 3) &&
               ui::Visibility(ui::Find(e.cell, "CellOn"), lit ? 3 : 2);
    }
    return true;
}

bool Editor::DrawSlider(int previous) {
    rebirth_addr::LiveReadBatch reads;
    ui::WidgetBatch draw;
    auto& mod = Current();
    const auto& field = mod.fields[edit.row];
    const auto head = ui::Find(gaugePanel, "Img_Gauge_Head");
    if (!ui::SetText(ui::Find(gaugePanel, "Txt_Setting"), field.choices[edit.draft].c_str()) ||
        !ui::Move(head, 28.f * GaugePosition(field,edit.draft), 0)) return false;
    // The stock gauge may have no setup delegate until a stock slider
    // has been opened. Initialize every cell once, then update only cells
    // whose lit state changed. The scroll box size is fixed while editing.
    if (previous < 0 && !ui::Refresh(gauge)) return false;
    if (split.panel) Artwork(edit.row);
    for (int i = 0; i < GaugeCells(field); ++i) {
        if (previous >= 0 && (i < GaugePosition(field,previous)) ==
                             (i < GaugePosition(field,edit.draft))) continue;
        const auto cell = ui::Child(gauge, i);
        if (!cell || !Render({SetupGauge, menu, cell, 0, 0, i})) return false;
    }
    return true;
}

// Reuse the native choice popup without adding synthetic settings to the
// manifest or changing any scroll indices. Both prompts start on Cancel.
const Field& Editor::ActiveField() const {
    static const Field confirm{L"", L"", L"", Control::Dropdown,
                               {L"Cancel", L"Yes"}};
    static const Field restart{L"", L"", L"", Control::Dropdown, {L"Cancel", L"Save for Next Launch"}};
    static const Field reset{L"", L"", L"", Control::Dropdown, {L"Cancel", L"Yes, Save for Next Launch"}};
    static const Field apply{L"", L"", L"", Control::Dropdown, {L"Cancel", L"Apply"}};
    static const Field add{L"", L"", L"", Control::Dropdown, {L"Add Disabled", L"Add and Enable", L"Cancel"}};
    if (mode == Mode::Input || mode==Mode::Capture) return input.view;
    static const Field schedule{L"", L"", L"", Control::Dropdown, {L"Cancel", L"Schedule"}};
    if (mode == Mode::ConfirmValue) return Current().fields[edit.row].rebuildShaderCache ? schedule : apply;
    if (mode == Mode::Directory) return libraries.adding ? add : apply;
    if (mode == Mode::Restart) return resetAll ? reset : restart;
    if (mode == Mode::ConfirmAll) return confirm;
    return Current().fields[edit.row];
}

bool Editor::Defaults(bool all) {
    if (!visible || busy || edit.Active()) return false;
    auto& mod = Current();
    if (!CanReset(all)) return false;
    const int row=mod.Contains(focused) ? focused : 0;
    const auto& target = mod.fields[row];
    restoring=true;
    resetAll = all;
    requested = target.initial;
    if (target.hotkey && !all) requested=int(mod.provider->fields[row].initial);
    // Only subtree links can hide staged changes from the field scan.
    bool restart = all && tree.api && tree.api->pending &&
        std::any_of(mod.fields.begin(),mod.fields.end(),[](const Field& f){return f.action;});
    for (const auto& f : mod.fields) {
        if ((!all && &f != &target) || !f.Within(rows.scope)) continue;
        if (!f.action && f.command == Command::None && f.apply == Apply::Restart &&
            f.initial != f.saved && f.initial != f.active) restart = true;
    }
    if (all || restart) {
        if (!Begin(row, restart ? Mode::Restart : Mode::ConfirmAll)) failed = true;
    } else {
        busy = true;
        const bool ok = Change(focused, requested,false,true);
        Trace("MCM restore id=%ls row=%d all=0 ok=%d", mod.id.c_str(), focused, ok);
        if (!Relayout(focused) ||
            !(ok ? WriteHeading() : ui::SetText(title,L"Could not reset"))) failed = true;
        busy = false;
        Hints(true);
    }
    return true;
}

void Editor::BindingResult(int code) {
    if (!Capturing() || busy || code==hotkeys::Capture::waiting) return;
    const int row=edit.row;
    auto& mod=Current();
    const auto& spec=mod.provider->fields[row];
    const wchar_t* owner=nullptr;
    std::wstring error;
    if (code==hotkeys::Capture::invalid) error=L"Invalid shortcut. Try again.";
    if (code>=0) {
        if (auto conflict=pages::Match(spec.flags,code,&spec,&owner))
            error=std::wstring(L"Already used by ")+owner+L" / "+conflict->label;
    }
    if (code<0 || !error.empty()) {
        failed=!Finish(false);
        if (!error.empty()) ui::Notice(menu,notice,error.c_str(),lightBackground);
        return;
    }
    ui::CaptureBinding(false);
    resetAll=false;
    requested=code;
    bindingLabel=hotkeys::Label(spec.flags,code);
    bindingWarning.clear();
    if (spec.flags==RF_PAGE_KEYBOARD) {
        bindingLabel=ui::KeyboardLabel(title,code,bindingLabel);
        bindingWarning=ui::KeyboardWarning(menu,code);
    }
    failed=!Begin(row,Mode::ConfirmValue);
}

bool Editor::Begin(int row, Mode next) {
    float scrolled{};
    if (!scroll.Offset(scrolled)) return false;
    scroll.Report(rows.Position(row));
    if (next==Mode::Value) focused = row;
    mode = next;
    clientPrompt.clear();
    if (next==Mode::Value) restoring=false;
    edit.row = row;
    const auto& original=Current().fields[row];
    const auto style=original.presentation;
    if (next==Mode::Value && original.hotkey) {
        mode=Mode::Capture;
        capture={original.hotkey};
        input.view={L"",L"",L"",Control::Dropdown,
            {original.hotkey==RF_PAGE_KEYBOARD ? L"Press a key or shortcut" : L"Press one or two buttons"}};
    }
    if (next==Mode::Value && (style==Presentation::Checkbox || style==Presentation::Switch ||
                             style==Presentation::Button)) {
        edit.draft=style==Presentation::Button ? 0 : !original.saved;
        return Finish(true);
    }
    if (next==Mode::Value && (style==Presentation::Number || style==Presentation::Text ||
                             style==Presentation::Search)) {
        mode=Mode::Input;
        input.Open(original);
    }
    const auto& field = ActiveField();
    const bool slider = field.type == Control::Slider;
    const int count = static_cast<int>(field.choices.size());
    // EndListBox owns selection and click targets for six visible cells.
    // The draft stays absolute even when the visible range changes.
    longChoices=!slider && count>popupRows;
    firstChoice=0;
    // Keep storage indices absolute. Only the native popup follows the
    // visible row. Lift a tall choice list clear of the bottom help strip.
    // Confirm can arrive while the native wrap animation is still moving.
    // Keep the popup in the viewport, allowing for three units of slot padding.
    const float lastRow = inset + (VisibleRows() - 1) * rowHeight + 3.f;
    const int displayRow = rows.Position(row);
    float y = rowHeight * displayRow + inset - scrolled;
    if (y < inset) y = inset;
    if (y > lastRow) y = lastRow;
    if (!slider) {
        const float lastTop = choiceBottom - (std::min)(count,popupRows) * choiceHeight;
        if (y > lastTop) y = lastTop;
    }
    if (mode==Mode::Input) {
        if (y>choiceBottom-popupRows*choiceHeight) y=choiceBottom-popupRows*choiceHeight;
        if (!ui::Panel(popup,true,-280.f+y)) return false;
        // Match the native select panel's top edge, including its bottom clamp.
        searchTop=151.f+y-ui::SearchBar::height-5.f;
        return RefreshInput();
    }
    const float offset = (slider ? -316.f : -280.f) + y;
    Trace("MCM popup row=%d y=%.1f", row, y);
    edit.Begin(row, field);
    Hints(true);
    busy = true;
    if (mode==Mode::Capture) {
        const bool ok=ui::Panel(popup,true,offset) && ShowChoices();
        busy=false;
        if (ok && !failed) ui::CaptureBinding(true);
        return ok && !failed;
    }
    if (mode != Mode::Value) {
        auto& mod = Current();
        auto& target = mod.fields[row];
        std::wstring prompt;
        if (mode==Mode::ConfirmValue && target.rebuildShaderCache)
            prompt=target.label+L"?\n"+target.help;
        else if (mode==Mode::ConfirmValue)
            prompt=target.label+L"\n"+(target.hotkey ? bindingLabel : target.choices[requested])+L"?\n"+
                   (target.hotkey && !bindingWarning.empty() ? bindingWarning : target.help);
        else prompt=mode == Mode::Directory ? libraries.question : resetAll ? L"Restore all settings for " + ((Nested() || rows.tab>=0) ? Caption() : mod.DisplayName()) + L"?" :
            L"Save " + target.label + L" as " + target.choices[requested] + L"?";
        if (mode==Mode::Restart && !resetAll && target.command==Command::Enabled &&
            mod.proxy) {
            prompt=ProxyQuestion(mod,requested!=0);
        } else if (mode==Mode::Restart && !resetAll && target.command==Command::Enabled &&
                   mod.client && mod.fileStem==blueprint::commandPlugin) {
            clientPrompt=ClientQuestion(mods,mod,requested!=0);
            prompt=clientPrompt;
        } else if (mode == Mode::Restart) prompt += L"\nRestart the game to apply pending changes.";
        if (mode == Mode::Directory && libraries.profile.empty()) prompt += L"\nCompatible changes apply now. Others require a restart.";
        ui::Panel(popup, false);
        const auto accept = mode == Mode::Directory || mode==Mode::ConfirmValue ? field.choices[1].c_str() :
                            resetAll ? L"Reset All" : L"Save for Next Launch";
        if (!fieldMode && ui::Question(menu, prompt.c_str(), field.choices[0].c_str(), accept,
                         ConfirmEdit)) {
            busy = false;
            return true;
        }
    }
    // The live field menu has no stock help strip. Keep the proposed key
    // and any game conflict visible while either inline choice is selected.
    const bool keyboard=mode==Mode::ConfirmValue && original.hotkey==RF_PAGE_KEYBOARD;
    if (keyboard && !bindingWarning.empty()) ui::Notice(menu,notice,bindingWarning.c_str(),lightBackground);
    const bool rebuild=mode==Mode::ConfirmValue && original.rebuildShaderCache;
    if (rebuild) ui::Notice(menu,notice,original.help.c_str(),lightBackground);
    const bool heading = mode == Mode::Value ||
        ui::SetText(title, rebuild ? L"Rebuild shader cache on next launch?" : keyboard ? (L"Apply "+bindingLabel+L"?").c_str() :
            mode == Mode::Directory || mode==Mode::ConfirmValue ? L"Apply changes?" :
            mode == Mode::Restart ? L"Restart required" : L"Restore all settings?");
    const bool ok = heading && (slider
        ? ui::Panel(gaugePanel, true, offset) && ui::Count(gauge, GaugeCells(field)) && DrawSlider()
        : ui::Panel(popup, true, offset) && ShowChoices());
    busy = false;
    if (slider && ok && !failed) ListenForMouse(menu, !fieldMode, true);
    if (mode == Mode::Restart) Trace("MCM restart prompt row=%d all=%d", row, resetAll);
    else if (mode != Mode::Value) Trace("MCM defaults row=%d confirm=%d", row, mode == Mode::ConfirmAll);
    Trace("MCM edit row=%d index=%d ok=%d", row, edit.draft, ok && !failed);
    return ok && !failed;
}

// Closing a directory action may rebuild the whole list. Release the
// choice popup and all references to the old fields before refreshing.
bool Editor::DirectoryEdit(int row, int choice, bool confirm, bool save) {
    busy = true;
    edit.Cancel();
    mode = Mode::Value;
    resetAll = false;
    std::wstring error;
    if (!ui::Panel(popup, false)) { busy = false; return false; }
    bool resized = false;
    try {
        if (save && !confirm && libraries.Propose(Current().fields[row], choice, error)) {
            busy = false;
            return Begin(row, Mode::Directory);
        }
        if (save && confirm) {
            if (libraries.adding && choice == 0) libraries.draft.entries.back().enabled = false;
            resized = libraries.Save(mods, error);
        }
    } catch (...) { error = L"Directory unavailable"; }
    if (!error.empty()) Trace("MCM directory error=%ls", error.c_str());
    if (resized) pages::LinkMenuPages(mods);
    const auto& mod = Current();
    rows.Build(mod);
    const int focus = row < rows.Count() ? row : rows.Count() - 1;
    const bool layout = !resized || (RefreshCategories(menu) && scroll.Restore() &&
        scroll.Fit(list, rows.Count(), visibleSettings, ui::ScrollSide::Right) && ui::Count(list, rows.Count()));
    focused = focus;
    const bool ok = layout && ui::Refresh(list) && ui::Select(list, focus) &&
        (error.empty() ? WriteHeading() : ui::SetText(title,error.c_str()));
    busy = false;
    Hints(true);
    return ok && !failed;
}

bool Editor::ShowChoices() {
    const int count=int(ActiveField().choices.size());
    const int shown=(std::min)(count,popupRows);
    firstChoice=std::clamp(edit.draft-shown/2,0,count-shown);
    choiceBar.Clear();
    const bool ok=ui::Count(choices,shown) && ui::Refresh(choices) &&
        ui::Select(choices,edit.draft-firstChoice);
    if (longChoices) {
        ListenForMouse(menu,!fieldMode && count>shown);
        Trace("MCM dropdown count=%d first=%d selected=%d ok=%d",count,firstChoice,edit.draft,ok);
    }
    return ok;
}

bool Editor::MoveChoice(int target) {
    const int count=int(ActiveField().choices.size());
    const int previous=firstChoice;
    const int distance=target-edit.draft;
    edit.draft=std::clamp(target,0,count-1);
    // Leave a neighbor on either side so the stock cursor never hits
    // an artificial end while more options remain in that direction.
    if (count>popupRows) {
        if (std::abs(distance)==popupRows) firstChoice+=distance;
        firstChoice=std::clamp(firstChoice,edit.draft-popupRows+2,edit.draft-1);
        firstChoice=std::clamp(firstChoice,0,count-popupRows);
    }
    busy=true;
    const bool ok=(previous==firstChoice || ui::Refresh(choices)) &&
        ui::Select(choices,edit.draft-firstChoice);
    busy=false;
    Trace("MCM dropdown scroll first=%d selected=%d ok=%d",firstChoice,edit.draft,ok);
    if (ok && split.panel && mode==Mode::Value) Artwork(edit.row);
    return ok;
}

void Editor::CloseChoices() {
    search.Clear();
    if (!longChoices) return;
    longChoices=false;
    firstChoice=0;
    choiceBar.Clear();
    ListenForMouse(menu);
}

bool Editor::RefreshInput(int select) {
    busy=true;
    const auto& f=Current().fields[edit.row];
    input.Build(f);
    edit.draft=select>=0 ? select : input.view.saved;
    auto label=f.presentation==Presentation::Search ? f.label :
        f.presentation==Presentation::Number ? (f.type==Control::Dropdown ? f.label :
            f.choices.front()+L"  to  "+f.choices.back()) : L"Enter Text";
    if (f.presentation==Presentation::Search) {
        const int matches=input.map.front()==ValuePopup::Empty ? 0 : int(input.map.size());
        if (!search.Show(menu,1250.f-(split.panel ? ui::SplitPreview::popupShift : 0.f),searchTop,
                         L"Search choices...",input.buffer,matches,int(f.choices.size())))
            label=L"Search: "+input.buffer+L"_";
    }
    const bool ok=ui::SetText(title,label.c_str()) && ShowChoices();
    busy=false;
    Hints(true);
    return ok && !failed;
}

bool Editor::Text(wchar_t c) {
    if (!Typing()) return false;
    auto& text=input.buffer;
    const auto& field=Current().fields[edit.row];
    if (c==L'\b') {
        if (!text.empty()) text.pop_back();
    } else {
        if (c<32 || c==L'<' || c==127 || (c>=0xd800 && c<=0xdfff) ||
            (field.presentation==Presentation::Number && !std::wcschr(L"0123456789.-",c))) return true;
        if (input.replace) text.clear();
        if (text.size()<24 && !(text.empty() && c==L'$')) text.push_back(c);
    }
    input.replace=false;
    if (!RefreshInput()) failed=true;
    return true;
}

bool Editor::Back() {
    if (!edit.Active() && Nested()) {
        auto parent=std::move(parents.back());
        parents.pop_back();
        if (tabs.panel && parents.size()<tabDepth) {
            tabs.Clear();
            tabLinks={};
            tabFocus.clear();
            tabDepth=0;
        }
        rows=std::move(parent.rows);
        tree=std::move(parent.tree);
        // Returning from a child can change a parent's links or values.
        // Reselect by ID even if the provider has reordered the collection.
        if (tree.api) {
            const auto id=tree.view.fields[parent.focus].id;
            if (!tree.Load(tree.api,tree.path)) return false;
            parent.focus=0;
            for (int i=0;tree.view.Contains(i);++i)
                if (tree.view.fields[i].id==id) parent.focus=i;
        }
        if (!ShowPage(parent.focus)) return false;
        scroll.Resume(parent.offset);
        return true;
    }
    return Finish(false);
}

bool Editor::ClearSearch() {
    if (!Typing() || Current().fields[edit.row].presentation!=Presentation::Search) return false;
    input.buffer.clear();
    if (!RefreshInput()) failed=true;
    return true;
}

bool Editor::SearchKeyboard() {
    if (!Typing() || Current().fields[edit.row].presentation!=Presentation::Search) return false;
    if (!OpenSteamKeyboard(search.panel ? search.panel : title,false)) ui::SetText(title,L"Steam keyboard unavailable");
    return true;
}

bool Editor::InputCommand() {
    if (!input.view.Contains(edit.draft)) return false;
    auto& target=Current().fields[edit.row];
    int index=input.map[edit.draft];
    if (index==ValuePopup::Keyboard) {
        const bool numeric=target.presentation==Presentation::Number;
        // Only a deliberate request can open an overlay. Physical typing
        // stays available regardless of which device opened the page.
        if (!RefreshInput()) return false;
        return OpenSteamKeyboard(popup,numeric) || ui::SetText(title,L"Steam keyboard unavailable");
    }
    if (index==ValuePopup::Empty) return true;
    if (index==ValuePopup::Clear) {
        input.buffer.clear();
        return RefreshInput();
    }
    if (index==ValuePopup::More || index==ValuePopup::Less) {
        const int current=input.NumberIndex(target);
        int next=current+(index==ValuePopup::More ? 1 : -1);
        if (current<0) next=target.saved;
        if (target.Contains(next)) input.buffer=target.choices[next];
        input.replace=true;
        return RefreshInput(edit.draft);
    }
    if (index==ValuePopup::Accept) {
        index=target.presentation==Presentation::Number ? input.NumberIndex(target) : target.Stage(input.buffer);
        if (index<0) return ui::SetText(title,L"Invalid value");
    }
    CloseChoices();
    mode=Mode::Value;
    edit.draft=index;
    if (!ui::Panel(popup,false)) return false;
    return Finish(true);
}

bool Editor::Finish(bool save) {
    if (!edit.Active()) return true;
    if (mode==Mode::Capture) {
        ui::CaptureBinding(false);
        save=false;
    }
    if (save && mode==Mode::Input) return InputCommand();
    auto& mod = Current();
    busy = true;
    const auto row = edit.row;
    CloseChoices();
    if (mod.framework) return DirectoryEdit(row, edit.draft, mode == Mode::Directory,
                                            save && (mode != Mode::Directory || edit.draft == 1 || (libraries.adding && edit.draft == 0)));
    const auto& field = ActiveField();
    const auto& target = mod.fields[row];
    if (field.type == Control::Slider) ListenForMouse(menu);
    if (mode != Mode::Value && edit.draft != 1) save = false;
    if (save && mode != Mode::Restart && mode != Mode::ConfirmValue) {
        resetAll = mode == Mode::ConfirmAll;
        requested = mode == Mode::Value ? edit.draft : target.initial;
        // Restore All has already presented a confirmation. Its restart
        // variant is chosen when opening that prompt.
        const bool commands=mod.client && mod.fileStem==blueprint::commandPlugin && target.command==Command::Enabled;
        if (!resetAll && !target.Immediate(requested) && target.apply == Apply::Restart && requested != target.saved &&
            (requested != target.active || commands || mod.proxy)) {
            if (field.type == Control::Slider && !ui::Panel(gaugePanel, false)) {
                busy = false;
                return false;
            }
            busy = false;
            return Begin(row, Mode::Restart);
        }
        if (!resetAll && (target.rebuildShaderCache ||
            (target.confirmNondefault && requested!=target.saved && requested!=target.initial))) {
            if (field.type==Control::Slider && !ui::Panel(gaugePanel,false)) { busy=false; return false; }
            busy=false;
            return Begin(row,Mode::ConfirmValue);
        }
    }
    std::wstring error;
    const auto panel = field.type == Control::Slider ? gaugePanel : popup;
    const auto focus=resetAll && !mod.Contains(focused) ? focused : row;
    const auto fieldId=tree.api ? target.id : std::wstring{};
    const bool saved = save && (!resetAll && target.command != Command::None ?
        ChangeManagement(row,requested,error) : Change(row,requested,resetAll,restoring));
    if (!error.empty()) Trace("MCM management error=%ls", error.c_str());
    if (save && resetAll)
        Trace("MCM restore id=%ls row=%d all=%d ok=%d", mod.id.c_str(), row, resetAll, saved);
    Trace("MCM %s row=%d index=%d", saved ? "commit" : save ? "save-error" : "cancel", row,
          saved && mod.Contains(row) ? mod.fields[row].saved : edit.draft);
    if (saved && mod.restart && mod.Contains(row)) Trace("MCM restart row=%d pending=%d", row, mod.fields[row].Pending());
    edit.Cancel();
    mode = Mode::Value;
    int nextFocus=focus;
    if (saved && tree.api) {
        for (int i=0;mod.Contains(i);++i)
            if (mod.fields[i].id==fieldId) nextFocus=i;
    }
    const bool ok = ui::Panel(panel, false) && Relayout(nextFocus) &&
                    (!error.empty() ? ui::SetText(title,error.c_str()) : save && !saved ? ui::SetText(title,L"Could not save settings") : WriteHeading());
    busy = false;
    Hints(true);
    return ok && !failed;
}

void Editor::Option(const Event& native) {
    auto& mod = Current();
    // Keep the stored field indices stable. The priority between Enabled
    // and Variant has no row on an individual mod's page.
    auto e = native;
    if (e.kind>=SetupOption && e.kind<=PressOption) {
        if (native.index<0 || native.index>=rows.Count()) return;
        e.index=rows.items[native.index];
    }
    if (e.kind==SetupOption) {
        ui::RecycleTitle(e.cell);
        longLabels.erase(std::remove_if(longLabels.begin(),longLabels.end(),
            [&](const LongLabel& entry){return entry.cell==e.cell || entry.row==e.index;}),longLabels.end());
        if (split.panel) split.Recycle(e.cell);
    }
    // Multiple visible radio choices share one field, save key, and reset target.
    if (e.kind>=SetupOption && e.kind<=PressOption && mod.Contains(e.index) &&
        mod.fields[e.index].presentation==Presentation::Radio) {
        const auto& field=mod.fields[e.index];
        const int choice=native.index-rows.Position(e.index);
        if (!field.Contains(choice)) return;
        if (e.kind==SetupOption) {
            rebirth_addr::LiveReadBatch reads;
            const auto& label=field.choices[choice];
            ui::LabelIcon(e.cell,nullptr);
            const auto group=choice ? L"" : field.label.c_str();
            ui::Indicator(e.cell,Presentation::Native,false);
            failed |= !ui::ActionRow(e.cell,native.index,ui::RowStyle::Action,0,label,group);
            if (!ui::Indicator(e.cell,Presentation::Radio,choice==field.saved))
                failed |= !ui::ActionRow(e.cell,native.index,ui::RowStyle::Action,0,
                    (choice==field.saved ? L"(o)   " : L"( )   ")+label,group);
            failed |= !ui::SetHelp(ui::Find(e.cell,"BattleSetting_Btn"),field.help.c_str());
            if (split.panel && !split.FitCell(e.cell)) split.Clear(menu);
            return;
        }
        if (!busy && !edit.Active() && e.kind==PressOption) {
            if (!mod.readOnly && field.saved!=choice) {
                focused=e.index;
                radioChoice=choice;
                mode=Mode::Value;
                restoring=false;
                edit.row=e.index;
                edit.draft=choice;
                failed=!Finish(true);
            }
            return;
        }
    }
    if (longChoices && e.kind>=SetupChoice && e.kind<=PressChoice) {
        if (e.index<0 || e.index>=popupRows) return;
        if (e.kind==SetupChoice && e.index==popupRows-1)
            choiceBar.Draw(list,e.cell,firstChoice,popupRows,int(ActiveField().choices.size()),choiceHeight);
        e.index+=firstChoice;
    }
    if (e.kind == SetupOption || e.kind == SetupChoice || e.kind == SetupGauge) {
        if (!Render(e)) {
            failed = true;
            Trace("MCM render failure kind=%zu index=%d", e.kind, e.index);
        }
        if (e.kind==SetupOption && split.panel && !split.FitCell(e.cell)) split.Clear(menu);
        return;
    }
    if (busy || Capturing()) return;
    if (e.index==SettingRows::divider && (e.kind==SelectOption || e.kind==PressOption)) {
        if (e.kind==SelectOption && !edit.Active()) {
            const int next=rows.Position(focused)<native.index ? native.index+1 : native.index-1;
            busy=true;
            failed=!ui::Select(list,next);
            busy=false;
            if (!failed) Option({SelectOption,menu,0,0,list,next});
        }
        return;
    }
    if (e.kind == SelectOption) {
        // Some devices move the underlying list even with a popup open.
        // Keep the draft attached to its original row until Confirm/Back.
        if (edit.Active() && e.index != edit.row) {
            busy = true;
            if (ActiveField().type == Control::Slider)
                failed = !ui::Select(list, rows.Position(edit.row));
            else
                failed = !ui::Select(choices, edit.draft-firstChoice);
            busy = false;
        } else {
            if (mod.Contains(e.index) || e.index<0) {
                focused = e.index;
                radioChoice=native.index-rows.Position(focused);
                Artwork(focused);
                Hints(true);
            }
            scroll.Report(native.index);
            Trace("MCM focus row=%d", e.index);
        }
        return;
    }
    if (e.kind==PressOption && !edit.Active() && (rows.Link(e.index) ||
        (tree.api && mod.Contains(e.index) && mod.fields[e.index].action))) {
        failed=!Navigate(e.index);
        return;
    }
    if (e.kind==PressOption && !edit.Active() && e.index<0 && mod.Contains(~e.index)) {
        const auto& group=mod.fields[~e.index].group;
        if (!rows.folded.erase(group)) rows.folded.insert(group);
        busy=true;
        failed=!Relayout(e.index);
        busy=false;
        Hints(true);
        return;
    }
    if (e.kind == PressOption && !edit.Active() && mod.Contains(e.index)) {
        // Reports remain available even when directory configuration is read-only.
        if (mod.framework && mod.fields[e.index].directory==-5) {
            busy=true;
            const auto now=ui::SampleGameFrames();
            const bool ok=startup::OpenSupportReport(mods,now.RateSince(reportStart));
            reportStart=now;
            busy=false;
            ui::SetText(title,ok ? L"Report requested" : L"Report busy or unavailable");
            return;
        }
        if (mod.inspect && !mod.fields[e.index].id.empty()) {
            const auto row=mod.fields[e.index].id;
            const auto count=stockCount;
            busy=true;
            int target=-1;
            try { target=mod.inspect(mod,mods,e.index); }
            catch (...) {
                busy=false;
                ui::SetText(title,L"Reopen Options and try again");
                return;
            }
            busy=false;
            Trace("MCM compatibility action=%ls target=%d",row.c_str(),target);
            if (target<0) {
                busy=true;
                failed=!WriteHeading() ||
                       !Relayout(mod.Contains(e.index) && mod.fields[e.index].id==row ? e.index : 0);
                busy=false;
                Hints(true);
            } else failed=!Close() || !Open(count,target);
            return;
        }
        if (mod.framework || mod.fields[e.index].command!=Command::None)
            for (const auto& page:mods) if (page.isolationLock) {
                ui::SetText(title,L"Restore your loadout in Isolation Mode first");
                return;
            }
        if (mod.readOnly || (mod.fields[e.index].command==Command::Enabled && mod.StartupLocked())) return;
        if (mod.fields[e.index].rebuildShaderCache && mod.fields[e.index].saved) return;
        if (mod.framework && mod.fields[e.index].directory == -3) return;
        if (mod.framework && mod.fields[e.index].directory == -1)
            failed = !DirectoryEdit(e.index, 0, false, true);
        else if (!Begin(e.index)) failed = true;
    } else if (edit.Active()) {
        const auto& field = ActiveField();
        if (field.type != Control::Slider && field.Contains(e.index) &&
            (e.kind == SelectChoice || e.kind == PressChoice)) {
            if (longChoices && e.kind==SelectChoice && (native.index==0 || native.index==popupRows-1)) {
                if (!MoveChoice(e.index)) failed=true;
                return;
            }
            edit.draft = e.index;
            if (split.panel && mode==Mode::Value) Artwork(edit.row);
            Trace("MCM preview row=%d index=%d", edit.row, edit.draft);
            if (e.kind == PressChoice) {
                if (!Finish(true)) failed = true;
            }
        }
        if (field.type == Control::Slider && e.kind == PressOption &&
            e.index == edit.row && !Finish(true)) failed = true;
    }
}

bool Editor::Adjust(int steps) {
    if (!visible || !edit.Active() || busy) return false;
    const auto& field = ActiveField();
    if (longChoices) {
        if (!MoveChoice(edit.draft-steps)) failed=true;
        return true;
    }
    if (field.type != Control::Slider) return false;
    const int direction = steps > 0 ? 1 : -1;
    const int initial = edit.draft;
    while (steps && edit.Move(field, direction)) steps -= direction;
    if (initial != edit.draft) {
        busy = true;
        if (!DrawSlider(initial)) failed = true;
        busy = false;
    }
    return true;
}

bool Editor::Key(const char* name, bool repeat) {
    if (!visible || busy) return false;
    const bool right = !std::strcmp(name, "Gamepad_DPad_Right") || !std::strcmp(name, "Gamepad_LeftStick_Right");
    const bool left = !std::strcmp(name, "Gamepad_DPad_Left") || !std::strcmp(name, "Gamepad_LeftStick_Left");
    if (!edit.Active()) {
        if (tabs.panel) {
            const bool previous=!std::strcmp(name,"Q") || (!fieldMode && !std::strcmp(name,"Gamepad_LeftShoulder"));
            const bool next=!std::strcmp(name,"E") || (!fieldMode && !std::strcmp(name,"Gamepad_RightShoulder"));
            if (previous || next) return repeat || SelectTab(tabs.Step(previous ? -1 : 1));
        }
        if (repeat) return false;
        if (!std::strcmp(name, "R") || !std::strcmp(name, "Gamepad_FaceButton_Top")) return Defaults();
        if (!std::strcmp(name, "G") || !std::strcmp(name, "Gamepad_FaceButton_Left")) return Defaults(true);
        return false;
    }
    if (Typing() && (!std::strcmp(name,"Gamepad_RightThumbstick") || !std::strcmp(name,"F2")))
        return repeat || SearchKeyboard();
    const int side=right || !std::strcmp(name,"Right") ? 1 :
                   left || !std::strcmp(name,"Left") ? -1 : 0;
    if (longChoices && side) {
        if (!MoveChoice(edit.draft+side*popupRows)) failed=true;
        return true;
    }
    if (ActiveField().type != Control::Slider) return false;
    if (side) return Adjust(side);
    if (!std::strcmp(name,"Up") || !std::strcmp(name,"Gamepad_DPad_Up") ||
        !std::strcmp(name,"Gamepad_LeftStick_Up")) return Adjust(10);
    if (!std::strcmp(name,"Down") || !std::strcmp(name,"Gamepad_DPad_Down") ||
        !std::strcmp(name,"Gamepad_LeftStick_Down")) return Adjust(-10);
    if (!std::strcmp(name, ui::NativeAcceptRight() ? "Gamepad_FaceButton_Right" : "Gamepad_FaceButton_Bottom")) {
        if (!repeat && !Finish(true)) failed = true;
        return true;
    }
    return false;
}

bool Editor::FieldKey(int move,int side,bool enter) {
    if (edit.Active()) {
        const auto& field=ActiveField();
        if (enter) return Finish(true);
        if (field.type==Control::Slider) return (!move && !side) || Adjust(move ? -10*move : side);
        if (!move && !side) return true;
        if (longChoices) return MoveChoice(edit.draft+(move ? move : side*popupRows));
        edit.draft=live::Step(edit.draft,int(field.choices.size()),move ? move : side);
        return ui::Select(choices,edit.draft);
    }
    int row=rows.Position(focused)+radioChoice;
    if (move) {
        row=live::Step(row,rows.Count(),move);
        if (rows.items[row]==SettingRows::divider) row=live::Step(row,rows.Count(),move);
        if (!ui::Select(list,row)) return false;
        Option({SelectOption,menu,0,0,list,row});
    } else if (enter) Option({PressOption,menu,0,0,list,row});
    return !failed;
}
}
