#pragma once
#include "BlueprintEvents.h"
#include <string>
#include <set>
#include <vector>

namespace settings::blueprint {
// Only audited classes enter this list. Runtime order is provider first,
// commands next, then clients in dependency order.
struct Client {
    std::wstring plugin, actor;
    bool needsGraph{}, needsCommands{};
    bool operator==(const Client& other) const {
        return plugin==other.plugin && actor==other.actor && needsGraph==other.needsGraph &&
               needsCommands==other.needsCommands;
    }
};
using Clients=std::vector<Client>;
inline constexpr auto commandPlugin=L"FF7RModToolsAPI";
inline Clients PartyClients() {
    return {{commandPlugin,L"BP_ModToolsAPISingleton"},
            {L"PartyModMenu",L"PartyModMenu_Singleton",false,true}};
}

// Filter only after validating the complete package set. Pausing a
// dependency never rewrites the client's own startup preference.
inline Clients StartupClients(const Clients& verified,const std::set<std::wstring>& disabled) {
    Clients active;
    const bool commands=!disabled.count(commandPlugin);
    for (const auto& client:verified)
        if (!disabled.count(client.plugin) && (commands || !client.needsCommands))
            active.push_back(client);
    return active;
}

// All active actors and any command extension must be registered before
// the first callback. Finish a phase for everyone before advancing.
template<class Call>
bool ActivateClients(size_t count,Call call) {
    if (!count) return false;
    for (auto event : {Event::PostGameInstanceInit,Event::PostInit,Event::LoadData,
                       Event::BindEvents,Event::Activate})
        for (size_t i=0;i<count;++i) if (!call(i,event)) return false;
    return true;
}
}
