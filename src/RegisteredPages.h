#pragma once
#include "../sdk/SettingsPage.h"
#include "Controls.h"
#include "Hotkeys.h"
#include <cwchar>
#include <iterator>
#include <string_view>

namespace settings::mcm::pages {
// Like the archive handler registry, process attach only stores static data.
// Discovery and edits are serialized on the game thread.
inline const RF_SettingsPage* providers[64]{};
inline unsigned used{};
inline bool sealed{};
inline unsigned devices{};

inline bool Hotkey(unsigned flags) {
    return flags==RF_PAGE_KEYBOARD || flags==RF_PAGE_CONTROLLER;
}

// Read the current binding on a fresh input edge. An editor outside
// reLink can change it at any time. Never call a provider at registration.
inline const RF_PageField* Match(unsigned device,int code,const RF_PageField* editing=nullptr,
                                const wchar_t** owner=nullptr) {
    if (!code) return nullptr;
    const RF_PageField* match=nullptr;
    for (unsigned i=0;i<used;++i) {
        const auto& page=*providers[i];
        for (auto j=page.preferences;j<page.count;++j) {
            const auto& f=page.fields[j];
            if (f.flags!=device || &f==editing) continue;
            const int bound=f.action(RF_HOTKEY_READ,nullptr,nullptr,0);
            if (!hotkeys::Valid(device,bound) || !hotkeys::Overlap(device,bound,code)) continue;
            if (editing) { if (owner) *owner=page.name; return &f; }
            if (bound!=code) continue;
            if (match) return nullptr; // Ambiguous external edits never dispatch twice.
            match=&f;
        }
    }
    return match;
}

inline bool Trigger(unsigned device,int code) {
    const auto f=Match(device,code);
    return f && f->action(RF_HOTKEY_PRESS,nullptr,nullptr,0)>=0;
}

inline bool Text(const wchar_t* s, unsigned limit) {
    if (!s || !*s) return false;
    for (unsigned i=0; s[i]; ++i)
        if (i>=limit || s[i]<32 || s[i]==L'<') return false;
    return true;
}

inline bool Identifier(const wchar_t* s, unsigned limit=40) {
    if (!Text(s,limit)) return false;
    for (; *s; ++s)
        if (!((*s>=L'a' && *s<=L'z') || (*s>=L'A' && *s<=L'Z') ||
              (*s>=L'0' && *s<=L'9') || *s==L'_' || *s==L'-' || *s==L'.')) return false;
    return true;
}

inline bool Descriptor(const RF_SettingsPage* p) {
    if (!p) return false;
    if (p->version==RF_SETTINGS_PAGE_V1) return p->size==sizeof(*p);
    if (p->version!=RF_SETTINGS_PAGE_V2) return false;
    if (p->size==sizeof(RF_TabbedSettingsPage)) {
        if (!reinterpret_cast<const RF_TabbedSettingsPage*>(p)->tabs) return false;
    } else if (p->size==sizeof(RF_StyledSettingsPage)) {
        if (!reinterpret_cast<const RF_StyledSettingsPage*>(p)->style) return false;
    } else if (p->size!=sizeof(RF_SettingsPageV2)) return false;
    const auto tree=reinterpret_cast<const RF_SettingsPageV2*>(p);
    return Text(tree->treeLabel,32) && tree->describe && tree->change;
}

inline bool Register(const RF_SettingsPage* p, bool duringStartup=false) {
    if ((sealed && !duringStartup) || used>=std::size(providers) || !Descriptor(p) || !Identifier(p->id) ||
        !_wcsicmp(p->id,L"framework") || !_wcsicmp(p->id,L"compatibility") ||
        !Text(p->name,40) || !Text(p->description,160) || !Text(p->author,40) ||
        !Text(p->productVersion,32) || !Text(p->icon,64) || !p->fields || !p->read ||
        !p->save || p->preferences>p->count || p->count>maxSettings) return false;
    // An external editor can expose a single launch button without a
    // synthetic preference. Keep ordinary page validation below.
    if (!p->preferences && (p->version!=RF_SETTINGS_PAGE_V1 || !p->count ||
        (!Hotkey(p->fields[0].flags) && p->fields[0].flags!=RF_PAGE_REBUILD_SHADER_CACHE && (p->count!=1 ||
        p->fields[0].flags!=(RF_PAGE_DROPDOWN|RF_PAGE_BUTTON))))) return false;
    for (unsigned i=0;i<used;++i) if (!_wcsicmp(providers[i]->id,p->id)) return false;
    for (unsigned i=0;i<p->count;++i) {
        const auto& f=p->fields[i];
        for (unsigned j=0;j<i;++j) if (!_wcsicmp(p->fields[j].id,f.id ? f.id : L"")) return false;
        if (f.flags==RF_PAGE_REBUILD_SHADER_CACHE) {
            if (i<p->preferences || !Identifier(f.id) || f.label || f.help || f.action ||
                f.choices || f.count || f.initial || f.folderMask || f.immediateMask) return false;
            for (unsigned j=0;j<i;++j) if (p->fields[j].flags==f.flags) return false;
            continue;
        }
        if (Hotkey(f.flags)) {
            if (i<p->preferences || !f.action || !Identifier(f.id) || !Text(f.label,32) ||
                !Text(f.help,160) || f.choices || f.count || f.folderMask || f.immediateMask ||
                !hotkeys::Valid(f.flags,int(f.initial))) return false;
            continue;
        }
        const bool toggle=(f.flags&RF_PAGE_TOGGLE)!=0;
        const auto style=f.flags&~(15u|RF_PAGE_CONFIRM_NONDEFAULT|RF_PAGE_OPEN_FOLDER);
        if ((f.flags&RF_PAGE_OPEN_FOLDER) && !f.action) return false;
        if ((f.flags&RF_PAGE_CONFIRM_NONDEFAULT) && f.action) return false;
        const bool button=style==RF_PAGE_BUTTON;
        if (style && !(toggle && (style==RF_PAGE_CHECKBOX || style==RF_PAGE_SWITCH)) &&
            !(style==RF_PAGE_RADIO && !toggle && !f.action && f.count<=6) &&
            !(button && f.action && f.count==1 && !(f.flags&RF_PAGE_TITLE_LAST))) return false;
        if (!Identifier(f.id) || !Text(f.label,32) || !Text(f.help,160) ||
            toggle==bool(f.flags&RF_PAGE_DROPDOWN) ||
            bool(f.action)!=(i>=p->preferences) ||
            (!f.action && (f.folderMask || f.immediateMask || (f.flags&RF_PAGE_TITLE_LAST))) ||
            (toggle && (f.action || f.count!=2)) || !f.choices || (!button && f.count<2) || f.count>16 ||
            ((f.folderMask|f.immediateMask)>>f.count) ||
            f.initial>=f.count-unsigned(bool(f.flags&RF_PAGE_TITLE_LAST))) return false;
        for (unsigned j=0;j<f.count;++j) if (!Text(f.choices[j],24)) return false;
    }
    providers[used++]=p;
    for (unsigned i=p->preferences;i<p->count;++i)
        if (Hotkey(p->fields[i].flags)) devices|=p->fields[i].flags;
    return true;
}

inline Field MakeField(const RF_PageField& spec, bool title) {
    Field field;
    field.id=spec.id;
    if (spec.flags==RF_PAGE_REBUILD_SHADER_CACHE) {
        field.label=L"Rebuild Shader Cache on Next Launch";
        field.help=L"The game will rebuild its shared shader cache the next time you start it. Startup may take longer.";
        field.action=field.rebuildShaderCache=true;
        field.type=Control::Dropdown;
        field.presentation=Presentation::Button;
        field.column=ActionKind::Apply;
        field.choices={L"Schedule",L"Scheduled",L"Unavailable"};
        return field;
    }
    field.label=spec.label;
    field.help=spec.help;
    field.type=(spec.flags&RF_PAGE_TOGGLE) ? Control::Toggle : Control::Dropdown;
    field.apply=(spec.flags&RF_PAGE_RESTART) ? Apply::Restart : Apply::Live;
    field.initial=static_cast<int>(spec.initial);
    field.action=spec.action!=nullptr;
    if (Hotkey(spec.flags)) {
        field.hotkey=spec.flags;
        field.keyCode=int(spec.initial);
        field.initial=0;
        field.choices={hotkeys::Label(spec.flags,field.keyCode)};
        return field;
    }
    if (spec.flags&RF_PAGE_CHECKBOX) field.presentation=Presentation::Checkbox;
    if (spec.flags&RF_PAGE_SWITCH) field.presentation=Presentation::Switch;
    if (spec.flags&RF_PAGE_RADIO) field.presentation=Presentation::Radio;
    if (spec.flags&RF_PAGE_BUTTON) field.presentation=Presentation::Button;
    field.confirmNondefault=(spec.flags&RF_PAGE_CONFIRM_NONDEFAULT)!=0;
    field.immediateMask=spec.immediateMask;
    const auto count=spec.count-unsigned(!title && (spec.flags&RF_PAGE_TITLE_LAST));
    if (spec.action && ((spec.flags&RF_PAGE_OPEN_FOLDER) || (spec.folderMask & ((1u<<count)-1))))
        field.column=ActionKind::Folder;
    else if (field.presentation==Presentation::Button) field.column=ActionKind::Apply;
    field.choices.assign(spec.choices,spec.choices+count);
    return field;
}

inline void Add(Registry& mods) {
    sealed=true;
    for (unsigned i=0;i<used;++i) {
        const auto& p=*providers[i];
        Mod mod;
        mod.id=std::wstring(L"@")+p.id;
        bool duplicate=false;
        for (const auto& other:mods) if (!_wcsicmp(other.id.c_str(),mod.id.c_str())) duplicate=true;
        int values[maxSettings]{};
        if (duplicate || !p.read(values,p.preferences)) continue;
        mod.provider=&p;
        mod.name=p.name;
        mod.description=p.description;
        mod.author=p.author;
        mod.version=p.productVersion;
        mod.icon=p.icon;
        for (unsigned j=0;j<p.preferences;++j) {
            auto field=MakeField(p.fields[j],true);
            if (!field.Contains(values[j])) break;
            field.saved=field.active=values[j];
            mod.restart|=field.apply==Apply::Restart;
            mod.live|=field.apply==Apply::Live;
            mod.fields.push_back(std::move(field));
        }
        if (mod.fields.size()==p.preferences) mods.push_back(std::move(mod));
    }
}

inline bool Action(Field& field, const RF_PageField& spec, int choice, const wchar_t* folder) {
    if (!spec.action) return false;
    wchar_t help[256]{};
    if (field.hotkey && choice>=0 && (!hotkeys::Valid(field.hotkey,choice) ||
        Match(field.hotkey,choice,&spec))) return false;
    const auto result=spec.action(choice,folder,help,256);
    if (field.hotkey) {
        if (!hotkeys::Valid(field.hotkey,result) || (choice>=0 && result!=choice)) return false;
        field.keyCode=result;
        field.choices={hotkeys::Label(field.hotkey,result)};
        field.saved=field.active=0;
        return true;
    }
    if (!field.Contains(result)) return false;
    help[255]=0;
    if (*help) field.help=help;
    field.saved=result;
    if (field.apply==Apply::Live) field.active=result;
    return true;
}

// Actions are visible only in the editor, never in RF_API read/subscribe.
inline void Actions(Registry& mods, bool title) {
    for (auto& mod:mods) if (mod.provider) {
        const auto& p=*mod.provider;
        if (mod.fields.size()!=p.preferences) continue;
        for (unsigned j=p.preferences;j<p.count;++j) {
            auto field=MakeField(p.fields[j],title);
            // The shipped paired module predates RF_PAGE_OPEN_FOLDER and
            // calls Explorer directly, without a host folder picker.
            if (!_wcsicmp(p.id,L"retrofits") && field.id==L"openCache")
                field.column=ActionKind::Folder;
            field.saved=field.initial;
            field.active=field.initial;
            if (!field.rebuildShaderCache) Action(field,p.fields[j],-1,nullptr);
            mod.restart|=field.apply==Apply::Restart;
            mod.fields.push_back(std::move(field));
        }
    }
}

// A dual-mode plugin registers its page synchronously under its package
// ID. Keep both SDK records intact. Only the browser and editor join them.
inline void LinkMenuPages(Registry& mods) {
    for (auto& m:mods) {
        m.menuPage=-1;
        m.attachedPage=false;
    }
    for (auto& package:mods) {
        if (package.manager.dualBinary.empty() || package.manager.first || (package.readOnly && !package.proxy)) continue;
        constexpr std::wstring_view suffix=L" Loader";
        if (!package.proxy && package.manager.standaloneSha256.empty() &&
            package.name.size()>suffix.size() && package.name.compare(package.name.size()-suffix.size(),suffix.size(),suffix)==0)
            package.menuName=package.name.substr(0,package.name.size()-suffix.size());
        for (int i=0;i<int(mods.size());++i) {
            auto& page=mods[i];
            if (!page.provider || page.attachedPage || _wcsicmp(page.provider->id,package.id.c_str())) continue;
            package.menuPage=i;
            page.attachedPage=true;
            if (!package.proxy && package.manager.standaloneSha256.empty()) {
                package.menuName=page.name;
                package.description=page.description;
            }
            if (package.icon.empty()) package.icon=page.icon;
            break;
        }
    }
}

// Keep the provider's field numbers unchanged. Management has its own
// persisted snapshot and only receives indices relative to its own fields.
inline Mod JoinedView(const Mod& package,const Mod& page) {
    Mod view=page;
    view.manager=package.manager;
    view.fixedStartup=false;
    view.proxy=package.proxy;
    view.vortex=package.vortex;
    if (package.proxy || !package.manager.standaloneSha256.empty()) {
        view.name=package.name;
        view.author=package.author;
        view.version=package.version;
        if (package.proxy) view.description=package.description;
    }
    view.manager.first=view.fields.size();
    view.fields.insert(view.fields.end(),package.fields.begin(),package.fields.end());
    return view;
}

template<class Picker>
bool Save(Mod& mod,int row,int value,Picker pick) noexcept {
    try {
        if (!mod.provider || mod.readOnly || mod.Managed() || row< -1 ||
            (row>=0 && (!mod.Contains(row) || (!mod.fields[row].hotkey && !mod.fields[row].Contains(value))))) return false;
        const auto& p=*mod.provider;
        if (mod.fields.size()<p.preferences || mod.fields.size()>p.count) return false;
        for (size_t i=0;i<mod.fields.size();++i)
            if (mod.fields[i].id!=p.fields[i].id) return false;
        if (row>=int(p.preferences)) {
            const auto& spec=p.fields[row];
            if (Hotkey(spec.flags)) return value>=0 && Action(mod.fields[row],spec,value,nullptr);
            std::wstring folder,error;
            if (spec.folderMask & (1u<<value)) {
                folder=pick(error);
                if (folder.empty()) return error.empty();
            }
            return Action(mod.fields[row],spec,value,folder.empty()?nullptr:folder.c_str());
        }
        auto next=mod;
        int before[maxSettings]{},after[maxSettings]{};
        for (unsigned j=0;j<p.preferences;++j) {
            auto& f=next.fields[j];
            before[j]=f.saved;
            if (row==-1) f.saved=f.initial;
            else if (row==int(j)) f.saved=value;
            after[j]=f.saved;
        }
        if (!p.save(before,after,p.preferences)) return false;
        Publish(mod,next);
        return true;
    } catch (...) { return false; }
}
}
