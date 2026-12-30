#pragma once
#include "Libraries.h"
#include <map>

namespace settings::mcm::shader_cache {
// A proxy name is evidence for incomplete standalone removals. It never
// selects a file to change. Both layouts declare the same name.
using Owners = std::map<std::wstring,std::pair<std::wstring,std::wstring>>;
bool ValidRevision(const std::wstring& value);
fs::path SavedFolder(int count, wchar_t** args);
fs::path SavedFolder();

// Scheduling only edits the revision record. Prepare owns cache removal.
enum class Rebuild { Available, Scheduled, Unavailable };
Rebuild Request(const fs::path& saved, const Owners& active, bool schedule) noexcept;

enum class Action { Unchanged, Removed, Absent, Resuming, Deferred };
struct Transition {
    fs::path state;
    std::string pending, applied;
    // Called once after successful pre-mount activation, then at healthy title.
    Action Prepare(const fs::path& saved, const fs::path& bin, const Owners& owners) noexcept;
    bool Confirm() noexcept;
};
}
