// Run as ff7rebirth_.exe in a private fixture folder. Only the discovery
// boundary is stubbed. Exercise the same bootstrap as the diagnostic DLL.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "Settings.h"
#include "MenuDiscovery.h"
#include <set>
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <string>

namespace settings {
void Start();
void Stop();
static unsigned attempts{};
const char* MenuDiscovery::Discover(Group, Sites&) {
    ++attempts;
    return "fixture: no native table";
}
bool Register(Group, const Sites&, const Callbacks&) {
    assert(false);
    return false;
}
}

static void CheckMenuDiscovery() {
    using namespace settings;
    static_assert(!SharedRosterEvent(costumeClothes) && !SharedRosterEvent(std::size(events)));
    const char* expected[]={"EndBattleSettingWindow","EndStatusWindow","EndWeaponStatusWindow",
                            "EndMagicWindow","EndMagicWindow","EndItemWindow"};
    size_t checked=0;
    for (const auto& group:groups) if (SharedRosterEvent(group.begin)) {
        assert(checked<std::size(expected) && group.end==group.begin+1);
        assert(std::string_view(group.owner)==expected[checked]);
        const auto& event=events[group.begin];
        assert(event.args==Args::Row && RecoveryEvent(group.begin)==(checked>=4));
        assert(std::string_view(event.name)==(checked>=4 ? "OnRecoverListSetupItem" : "OnMemberListSetupItem"));
        ++checked;
    }
    assert(checked==std::size(expected));
    std::set<std::string> owners;
    unsigned lookups = 0;
    auto resolve = [&](const char* name) {
        ++lookups;
        rebirth_addr::ClassSites cls{};
        cls.class_global = lookups;
        cls.detail = name;
        return cls;
    };
    MenuDiscovery pass;
    for (const auto& group : groups) {
        owners.insert(group.owner);
        const auto first = pass.Lookup(group.owner, resolve);
        const std::string copy(group.owner);
        const auto again = pass.Lookup(copy.c_str(), resolve);
        assert(first.class_global == again.class_global);
        assert(first.detail == again.detail);
    }
    assert(lookups == owners.size() && lookups < std::size(groups));
    MenuDiscovery next;
    next.Lookup(groups[0].owner, resolve);
    assert(lookups == owners.size() + 1);

    MenuDiscovery batch;
    unsigned calls = 0;
    auto prepare = [&](const char* const* names, size_t count, rebirth_addr::ClassSites* out) {
        ++calls;
        assert(count == owners.size());
        std::set<std::string> seen;
        for (size_t i = 0; i < count; ++i) {
            assert(seen.insert(names[i]).second);
            out[i].detail = names[i]; // A failed lookup must also be cached.
        }
        assert(seen == owners);
    };
    batch.Prepare(prepare);
    batch.Prepare(prepare);
    assert(calls == 1);
    for (const auto& group : groups) {
        const auto result = batch.Lookup(group.owner, resolve);
        assert(!result && std::string_view(result.detail) == group.owner);
    }
    assert(lookups == owners.size() + 1);
}

int main() {
    CheckMenuDiscovery();
    namespace fs=std::filesystem;
    const auto missing=fs::current_path()/L"missing-temp-for-observer";
    assert(!fs::exists(missing));
    for (const auto& temp : {missing.native(), missing.native()+std::wstring(300,L'x')}) {
        assert(SetEnvironmentVariableW(L"TMP",temp.c_str()));
        assert(SetEnvironmentVariableW(L"TEMP",temp.c_str()));
        settings::attempts=0;
        settings::Start();
        assert(settings::attempts>0);
        settings::Stop();
    }
    std::puts("Menu discovery survived unavailable and oversized temporary directories");
}
