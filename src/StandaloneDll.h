#pragma once
#include "Controls.h"
#include "Vortex.h"

namespace settings::mcm {
void DiscoverStandalone(Registry& mods, const fs::path& bin, const Vortex& vortex);
}
