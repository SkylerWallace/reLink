#pragma once
#include "Controls.h"
#include <filesystem>

namespace settings::mcm {
// Offline review has no installed package root, player profile, or loadout.
// The CLI owns this context and discards the parsed page after inspection.
struct AuthorReview {
    enum class BindingState { Present, NewFile, NewSection, NewKey };
    bool package{};
    std::vector<BindingState> bindings; // One per setting, excluding management rows.
    std::string section{"manifest"};
    Mod Inspect(const std::filesystem::path& path, bool metadata);
};
}
