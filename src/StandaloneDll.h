#pragma once
#include "Controls.h"
#include "Vortex.h"

namespace settings::mcm {
bool StandaloneConflict(const fs::path& proxy, const fs::path& managed, const std::wstring& expectedHash);
void DiscoverStandalone(Registry& mods, const fs::path& bin, const Vortex& vortex);
}
