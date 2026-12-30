#pragma once
#include "Isolation.h"
#include "MenuNames.h"
#include <memory>

namespace settings::mcm::compatibility {
using Text=std::wstring;
using Rows=std::vector<Field>;
using Owners=std::map<uint64_t,std::set<Text>>;

inline Text Label(Text value,size_t limit=0) {
    for (auto& c:value) if (c<32 || c==L'<' || c==L'>' || c==L'$') c=L' ';
    if (limit && value.size()>limit) {
        value.resize(limit-3);
        if (value.back()>=0xd800 && value.back()<=0xdbff) value.pop_back();
        value+=L"...";
    }
    return value;
}
inline Field Row(Text label,Text value,Text help,Text action={}) {
    Field row{action,Label(label),Label(help,240),Control::Dropdown,{Label(value,38)}};
    // These are the inspector's own commands. Pin rows display their state.
    if (action==L"apply") row.column=ActionKind::Apply;
    else if (!action.empty() && action.rfind(L"pin:",0)!=0) row.column=ActionKind::Page;
    return row;
}

inline Text Key(fs::path path) {
    auto s=path.lexically_normal().wstring();
    CharLowerBuffW(s.data(),DWORD(s.size()));
    return s;
}

struct Source {
    Text id, name, file, status;
    int rank{};
    bool loose{}, blocked{};
};
struct Group {
    std::vector<Source> sources;
    std::vector<Text> packages;
    Text status, help;
};

class Inspector {
    std::map<Text,size_t> exact,folders;
    std::vector<int> ranks;
    bool ordered{};
public:
    Inspector(const Registry& mods,const Plan& plan): ranks(mods.size()) {
        int rank{};
        for (auto index:plan.order) {
            const auto& m=mods[index];
            if (m.manager.type!=Package::Archive) continue;
            const auto& order=m.fields.at(m.manager.first+1);
            ordered|=order.initial!=order.saved;
            ranks[index]=++rank;
        }
        for (size_t i=0;i<mods.size();++i) {
            const auto& m=mods[i];
            if (!m.Managed() || m.internal) continue;
            const auto& set=m.manager.automatic;
            if (set.Present()) {
                exact.emplace(Key(fs::path(set.pak).replace_extension(L".utoc")),i);
                for (const auto& copy:set.copies)
                    exact.emplace(Key(fs::path(copy.first).replace_extension(L".utoc")),i);
            } else if (!m.folder.empty()) folders.emplace(Key(m.folder),i);
        }
    }
    Source Find(const Registry& mods,const Plan& plan,const fs::path& path) const {
        size_t i=mods.size();
        if (auto found=exact.find(Key(path));found!=exact.end()) i=found->second;
        else for (auto p=path.parent_path();!p.empty() && p!=p.root_path();p=p.parent_path()) {
            auto dir=folders.find(Key(p));
            if (dir!=folders.end()) { i=dir->second; break; }
        }
        auto file=Label(path.filename().wstring());
        if (i==mods.size()) return {{},file,file,L"Unmanaged"};
        const auto& m=mods[i];
        const bool loose=m.manager.automatic.loose;
        const bool blocked=!plan.errors[i].empty();
        auto rank=ranks[i];
        const Text status=m.isolated ? L"Paused" : !m.fields[m.manager.first].saved ? L"Disabled" :
            blocked ? L"Blocked" : !rank ? L"Plugin controlled" :
            loose && !ordered ? L"Game priority" : L"Planned #"+std::to_wstring(rank);
        return {m.id,labels::FullName(m),file,status,rank,loose,blocked};
    }

    std::vector<Group> Build(const Owners& owners,const Registry& mods,const Plan& plan,Mod& page) const {
        std::map<std::set<Text>,size_t> seen;
        std::vector<Group> results;
        for (const auto& [id,files]:owners) if (files.size()>1) {
            const auto [it,first]=seen.emplace(files,results.size());
            if (first) {
                auto& g=results.emplace_back();
                int active{},loose{};
                bool blocked{},unknown{};
                for (const auto& path:files) {
                    auto& s=g.sources.emplace_back(Find(mods,plan,path));
                    if (s.rank) { ++active; loose+=s.loose; }
                    blocked|=s.blocked;
                    unknown|=s.id.empty() || s.status==L"Plugin controlled";
                }
                std::stable_sort(g.sources.begin(),g.sources.end(),[](const Source& a,const Source& b){
                    return a.rank>b.rank;
                });
                g.status=blocked ? L"Blocked" : unknown ? L"Check loader" :
                    active<2 ? L"Inactive overlap" : L"Possible conflict";
                g.help=L"Shared packages can be intentional. ";
                if (active>=2 && !unknown && !blocked && (!loose || (loose==active && ordered)) &&
                    g.sources[0].rank!=g.sources[1].rank)
                    g.help+=L"Highest planned priority is "+g.sources.front().name+L". The game may also apply patches.";
                else g.help+=L"File presence alone cannot determine which asset wins.";
            }
            wchar_t hex[20]{};
            swprintf_s(hex,L"%016llX",static_cast<unsigned long long>(id));
            results[it->second].packages.emplace_back(hex);
        }
        page.findings.push_back(L"Archive groups with shared packages="+std::to_wstring(results.size()));
        for (const auto& g:results) {
            if (page.findings.size()>=120) { page.findings.push_back(L"More overlaps in Compatibility"); break; }
            page.findings.push_back(g.status+L" packages="+std::to_wstring(g.packages.size())+L" first="+g.packages.front());
            for (const auto& s:g.sources) {
                if (page.findings.size()>=120) break;
                page.findings.push_back(L"  "+s.status+L" "+Label(s.id,40)+L" "+Label(s.file,56));
            }
        }
        return results;
    }
};

struct Tools {
    Rows overview;
    std::vector<Group> groups;
    isolation::Ids keep;
    enum class View { Overview, Groups, Detail, Isolation, Confirm } view{};
    size_t group{},offset{};
    static constexpr size_t batch=32;
    Text confirm, error;
    static int Find(const Registry& mods,const Text& id) {
        for (size_t i=0;i<mods.size();++i)
            if (mods[i].Managed() && mods[i].id==id) return int(i);
        return -1;
    }
    static Text Name(const Registry& mods,const Text& id) {
        const auto i=Find(mods,id);
        return i<0 ? id : labels::FullName(mods[i]);
    }
    void List(Rows& rows,Rows& items) {
        if (offset>=items.size()) offset=0;
        if (offset) rows.push_back(Row(L"Previous page",L"Back",L"Show previous entries.",L"prev"));
        if (items.size()>offset+batch) rows.push_back(Row(L"Next page",std::to_wstring(offset/batch+2)+L" of "+
            std::to_wstring((items.size()+batch-1)/batch),L"Show more entries.",L"next"));
        rows.insert(rows.end(),items.begin()+offset,items.begin()+(std::min)(offset+batch,items.size()));
    }
    void Conflicts(Rows& rows,const Registry& mods) {
        Rows items;
        if (view==View::Groups) {
            rows.push_back(Row(L"Conflict Inspector",L"Back to Compatibility",
                L"Installed IoStore archives. Shared package IDs alone do not prove incompatibility.",L"home"));
            auto plan=Resolve(mods);
            for (size_t i=0;i<mods.size();++i) if (!plan.errors[i].empty() && !mods[i].internal)
                items.push_back(Row(labels::FullName(mods[i]),L"Blocked",plan.errors[i],L"open:"+mods[i].id));
            for (size_t i=0;i<groups.size();++i) {
                const auto& g=groups[i];
                const auto& a=g.sources[0];
                const auto& b=g.sources[1];
                auto label=a.name+L" + "+b.name;
                items.push_back(Row(label,g.status,a.name+L" and "+b.name+L". "+std::to_wstring(g.packages.size())+L" shared. "+g.help,L"group:"+std::to_wstring(i)));
            }
            if (items.empty()) rows.push_back(Row(L"No overlaps detected",L"Scanned files only",
                L"PAK-only archives and unsupported files require separate review."));
        } else {
            const auto& g=groups.at(group);
            rows.push_back(Row(L"Conflict Inspector",L"Back to results",g.help,L"groups"));
            rows.push_back(Row(g.status,std::to_wstring(g.packages.size())+(g.packages.size()==1 ? L" shared package" : L" shared packages"),g.help));
            for (const auto& s:g.sources) {
                auto help=s.name+L" / "+s.file+L". "+(s.id.empty() ? L"Check the original loader." : L"Confirm to open mod settings.");
                items.push_back(Row(s.name,s.status,help,s.id.empty() ? L"" : L"open:"+s.id));
            }
            for (const auto& id:g.packages) items.push_back(Row(L"Package ID",id,L"Shared cooked asset package in these archives."));
        }
        List(rows,items);
    }
    isolation::Trial Selection(const Registry& mods) const {
        isolation::Trial t{isolation::Eligible(mods)};
        for (const auto& id:keep) t.candidates.erase(id);
        return t;
    }
    void Isolation(Rows& rows,const Registry& mods) {
        const auto& s=isolation::Current();
        rows.push_back(Row(L"Isolation Mode",L"Back to Compatibility",
            L"Only managed mods are tested. Dependencies stay on. Avoid saving your game during a test.",L"home"));
        if (!error.empty()) rows.push_back(Row(L"Test unchanged",L"Check profile",error));
        if (!s.suspect.empty()) rows.push_back(Row(L"Likely cause",Name(mods,s.suspect),
            Name(mods,s.suspect)+L". Verify separately. Interactions between several mods can give misleading results."));
        if (s.queued) {
            rows.push_back(Row(L"Restart required",L"Exit and relaunch",L"Return here after testing the same problem. Your saved settings are unchanged."));
            return;
        }
        Rows items;
        if (!s.original.empty()) {
            if (s.stale) rows.push_back(Row(L"Loadout changed",L"Test suspended",L"Restore and start again with the current inventory."));
            else {
                rows.push_back(Row(L"Problem still happens",L"Test other half",L"Rule out the paused group. Answer only after reproducing the same steps.",L"persists"));
                rows.push_back(Row(L"Problem went away",L"Narrow paused group",L"Keep the paused group as candidates for the next test.",L"gone"));
            }
            rows.push_back(Row(L"Restore original loadout",L"End test",L"Remove the temporary exclusions on the next launch.",L"restore"));
            for (const auto& id:s.round.candidates) items.push_back(Row(Name(mods,id),s.paused.count(id) ? L"Paused" : L"Testing",id));
        } else {
            const auto trial=Selection(mods);
            const bool ready=trial.candidates.size()>=2 && !PendingRestart(mods);
            rows.push_back(Row(L"Start isolation",ready ? std::to_wstring(trial.candidates.size())+L" candidates" :
                PendingRestart(mods) ? L"Restart first" : L"Choose at least two",
                L"Select mods below to keep them enabled. Each round pauses half the candidates. Avoid saving during a test.",ready ? L"start" : L""));
            const auto eligible=isolation::Eligible(mods);
            for (const auto& m:mods) if (m.Managed() && !m.internal && m.fields[m.manager.first].saved) {
                const bool locked=!eligible.count(m.id);
                items.push_back(Row(labels::FullName(m),locked ? L"Protected" : keep.count(m.id) ? L"Keep enabled" : L"Candidate",
                    locked ? L"Required, blocked, or controlled outside this test." : m.name+L". Confirm to switch between testing and keeping enabled.",
                    locked ? L"" : L"pin:"+m.id));
            }
        }
        List(rows,items);
    }

    int Act(Mod& page,Registry& mods,const Text& action) {
        auto& s=isolation::Current();
        if (action.rfind(L"open:",0)==0) return Find(mods,action.substr(5));
        error.clear();
        if (action==L"next") offset+=batch;
        else if (action==L"prev") offset-=batch;
        else if (action.rfind(L"pin:",0)==0) {
            auto id=action.substr(4);
            if (!keep.erase(id)) keep.insert(id);
        } else {
            offset=0;
            if (action==L"home") view=View::Overview;
            else if (action==L"groups") view=View::Groups;
            else if (action.rfind(L"group:",0)==0) {
                group=std::stoul(action.substr(6));
                view=View::Detail;
            } else if (action==L"isolate") view=View::Isolation;
            else if (action==L"apply") {
                auto trial=confirm==L"restore" ? isolation::Trial{} : confirm==L"start" ?
                    Selection(mods) : s.round.Answer(confirm==L"persists");
                try {
                    if (s.Stage(mods,trial)) {
                        page.libraryPending=page.isolationLock=true;
                    } else error=L"Check pending changes, restart, and try again.";
                } catch (...) { error=L"Unable to save this test. Check access to the profile folder."; }
                if (s.queued) for (auto& field:overview) if (field.id==L"isolate")
                    field.choices.front()=L"Restart required";
                view=View::Isolation;
            } else {
                confirm=action;
                view=View::Confirm;
            }
        }
        Rows rows;
        if (view==View::Overview) rows=overview;
        else if (view==View::Isolation) Isolation(rows,mods);
        else if (view==View::Confirm) {
            rows.push_back(Row(L"Cancel",L"Back to Isolation Mode",L"Leave this loadout unchanged.",L"isolate"));
            rows.push_back(Row(confirm==L"start" ? L"Start isolation" : confirm==L"restore" ? L"Restore loadout" :
                confirm==L"persists" ? L"Problem still happens" : L"Problem went away",
                L"Confirm and restart later",L"Changes apply at the next launch. Return to Isolation Mode after testing.",L"apply"));
        } else Conflicts(rows,mods);
        switch (view) {
            case View::Overview: page.informationPath.clear(); break;
            case View::Groups: page.informationPath={L"Conflict Inspector"}; break;
            case View::Detail: page.informationPath={L"Conflict Inspector",L"Details"}; break;
            case View::Isolation: page.informationPath={L"Isolation Mode"}; break;
            case View::Confirm: page.informationPath={L"Isolation Mode",L"Confirm"}; break;
        }
        page.fields.swap(rows);
        return -1;
    }
};

inline void Install(Mod& page,Registry& mods,const Owners& owners,const Plan& plan) {
    auto tools=std::make_shared<Tools>();
    tools->groups=Inspector(mods,plan).Build(owners,mods,plan,page);
    const auto& s=isolation::Current();
    for (const auto& mod:mods) if (mod.Managed() && mod.manager.type!=Package::Archive)
        tools->keep.insert(mod.id);
    page.libraryPending|=s.queued;
    page.isolationLock=s.Locked();
    // Keep loader warnings first, including when no archives are installed.
    auto first=page.fields.begin();
    while (first!=page.fields.end() && (first->label==L"Shader Injector" || first->label==L"Compiler loader" ||
            first->label==L"Old deployment" || first->label==L"Startup")) tools->overview.push_back(*first++);
    tools->overview.push_back(Row(L"Conflict Inspector",std::to_wstring(tools->groups.size())+(tools->groups.size()==1 ? L" overlap group" : L" overlap groups"),
        L"Compare archives, planned priority, and shared package IDs. Open the affected mod directly.",L"groups"));
    tools->overview.push_back(Row(L"Isolation Mode",s.queued ? L"Restart required" : s.Locked() ? L"Resume test" : L"Set up test",
        L"Temporarily pause half the candidates and narrow down a problem. Your saved loadout stays intact.",L"isolate"));
    tools->overview.insert(tools->overview.end(),first,page.fields.end());
    if (tools->overview.size()>maxSettings) tools->overview.resize(maxSettings);
    page.fields=tools->overview;
    page.inspect=[tools](Mod& p,Registry& registry,int index) {
        const auto action=p.fields.at(index).id;
        return tools->Act(p,registry,action);
    };
}
}
