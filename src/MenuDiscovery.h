#pragma once

#include "Settings.h"
#include "rebirth_addr.h"
#include <string_view>

namespace settings {
// One pass ends before registration changes the native tables. Cache the
// class result (including failures), but validate each group's own events.
class MenuDiscovery {
    struct Entry {
        std::string_view owner;
        rebirth_addr::ClassSites sites;
    };
    std::array<Entry, std::size(groups)> entries{};
    size_t used{};

public:
    // The player build installs all groups. Resolve their distinct owners
    // together before any group can change a registration table.
    template<class Resolve = decltype(&rebirth_addr::class_sites_batch)>
    void Prepare(Resolve resolve = rebirth_addr::class_sites_batch) {
        if (used) return;
        std::array<const char*, std::size(groups)> owners{};
        std::array<rebirth_addr::ClassSites, std::size(groups)> results{};
        size_t count = 0;
        for (const auto& group : groups) {
            size_t i = 0;
            while (i < count && std::string_view(owners[i]) != group.owner) ++i;
            if (i == count) owners[count++] = group.owner;
        }
        resolve(owners.data(), count, results.data());
        for (size_t i = 0; i < count; ++i)
            entries[used++] = {owners[i], results[i]};
    }

    // Owners come from the static group table and outlive the pass.
    template<class Resolve = decltype(&rebirth_addr::class_sites)>
    rebirth_addr::ClassSites Lookup(const char* owner, Resolve resolve = rebirth_addr::class_sites) {
        for (size_t i = 0; i < used; ++i)
            if (entries[i].owner == owner) return entries[i].sites;
        const auto sites = resolve(owner);
        if (used < entries.size()) entries[used++] = {owner, sites};
        return sites;
    }

    const char* Discover(Group group, Sites& sites);
};
}
