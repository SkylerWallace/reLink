#pragma once
#include "reFramework.hpp"

// Call on the game thread after initialization, outside DllMain. Pass your
// own config value so the DLL works with or without a reLink settings page.
inline int ReadDetail(int configuredDetail) {
    rf::Mod mod("example.optionaldll");
    return mod.Get("detail", configuredDetail);
}
