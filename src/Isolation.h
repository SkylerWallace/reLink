#pragma once
#include "Libraries.h"
#include "Management.h"
#include <algorithm>
#include <iomanip>
#include <map>
#include <sstream>

namespace settings::mcm::isolation {
using Ids = std::set<std::wstring>;

// Never rewrite management files. The startup scan and all later Options
// scans in this process use the same exclusion set, even after an answer.
struct Trial {
    Ids candidates;
    Ids Paused() const {
        auto middle=candidates.begin();
        std::advance(middle,(candidates.size()+1)/2);
        return {candidates.begin(),middle};
    }
    Trial Answer(bool persists) const {
        const auto paused=Paused();
        if (!persists) return {paused};
        auto next=*this;
        for (const auto& id:paused) next.candidates.erase(id);
        return next;
    }
};

inline Ids Eligible(const Registry& mods) {
    Ids required, options;
    const auto plan=Resolve(mods);
    for (auto index:plan.order) {
        const auto& mod=mods[index];
        const auto& m=mod.manager;
        required.insert(m.requiresIds.begin(),m.requiresIds.end());
        if (!mod.internal && !mod.readOnly)
            options.insert(mod.id);
    }
    for (const auto& id:required) options.erase(id);
    return options;
}

// Match the complete saved management inventory on launch. Never resolve
// a path, approve a plugin, or turn on a disabled mod from this file.
inline std::string Encode(const Registry& mods,const Trial& trial) {
    if (trial.candidates.empty()) return {};
    std::map<std::wstring,const Mod*> sorted;
    for (const auto& m:mods) if (m.Managed() && !m.internal) sorted.emplace(m.id,&m);
    std::ostringstream out;
    out<<"RFI1\n";
    for (const auto& [id,mod]:sorted) {
        const auto& m=mod->manager;
        out<<trial.candidates.count(id)<<' '<<std::quoted(fs::path(id).u8string())<<' '
           <<std::quoted(fs::path(mod->version).u8string())<<' '<<int(m.type);
        for (const auto& field:mod->fields)
            if (field.command!=Command::None) out<<' '<<field.saved;
        out<<'\n';
    }
    return out.str();
}

inline bool Decode(const Registry& mods,const std::string& bytes,Trial& result) {
    Trial next;
    std::istringstream in(bytes);
    std::string line;
    if (!std::getline(in,line) || line!="RFI1") return false;
    while (std::getline(in,line)) {
        std::istringstream row(line);
        std::string id;
        int selected{};
        if (!(row>>selected>>std::quoted(id))) return false;
        if (selected) next.candidates.insert(fs::u8path(id).wstring());
    }
    if (next.candidates.size()<2 || Encode(mods,next)!=bytes) return false;
    auto eligible=Eligible(mods);
    for (const auto& id:next.candidates) if (!eligible.count(id)) return false;
    result=std::move(next);
    return true;
}

inline std::string ReadTrial(const fs::path& path) {
    auto value=ReadConfig(path);
    return value=="off\n" ? std::string{} : value;
}

struct Session {
    fs::path path;
    std::string original;
    Trial round;
    Ids paused;
    bool started{}, stale{}, queued{};
    std::wstring suspect;
    bool Locked() const { return queued || !original.empty(); }

    void Apply(Registry& mods) {
        if (!started) {
            started=true;
            auto book=ReadProfiles(GameBin());
            path=LibraryFile(book,false).parent_path()/L"isolation.txt";
            original=ReadTrial(path);
            if (!original.empty()) {
                stale=true;
                if (book.Pending() || !Decode(mods,original,round)) return;
                paused=round.Paused();
                stale=false;
            }
        }
        if (paused.empty()) return;
        for (auto& mod:mods) if (mod.Managed() && paused.count(mod.id)) {
            auto& flag=mod.fields.at(mod.manager.first);
            flag.saved=0;
            for (auto& field:mod.fields)
                if (field.command!=Command::None) field.active=field.saved;
            mod.isolated=true;
        }
    }
    Registry Baseline(const Registry& mods) const {
        Registry result;
        for (const auto& mod:mods) if (mod.Managed()) {
            result.push_back(mod);
            if (mod.isolated) result.back().fields.at(mod.manager.first).saved=1;
        }
        return result;
    }
    bool Stage(const Registry& mods,const Trial& next) {
        if (!started || queued || path.empty()) return false;
        const auto book=ReadProfiles(GameBin());
        if (book.Pending() || LibraryFile(book,true).parent_path()!=path.parent_path() ||
            ReadTrial(path)!=original) return false;
        const auto baseline=Baseline(mods);
        std::string bytes;
        if (!next.candidates.empty()) {
            if (stale || (round.candidates.empty() && next.candidates.size()<2) || PendingRestart(mods) || Encode(baseline,round)!=original) return false;
            const auto eligible=Eligible(baseline);
            for (const auto& id:next.candidates) if (!eligible.count(id)) return false;
            if (next.candidates.size()>1) bytes=Encode(baseline,next);
        }
        if (!WriteConfig(path,bytes.empty() ? "off\n" : bytes)) return false;
        queued=true;
        if (next.candidates.size()==1) suspect=*next.candidates.begin();
        return true;
    }
};
inline Session& Current() {
    static Session session;
    return session;
}
}
