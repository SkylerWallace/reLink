#pragma once
#include "Management.h"
#include <string_view>

namespace settings::mcm::shader_compatibility {

// Only these two releases reproduced the startup loop. Proxy names alone
// cannot distinguish other mods or a newer build of Shader Injector.
inline bool KnownPair(std::wstring_view injector, std::wstring_view wrapper) noexcept {
    return injector == L"546786137989358ffc37548f81f3576740add699c799637bae65e903f425723f" &&
           wrapper == L"f12dbe3e59a135838811a421d851bf15f219ca4d3247cbc92dbcb547ab618f88";
}

inline bool Installed(const std::filesystem::path& bin) noexcept {
    try {
        namespace fs = std::filesystem;
        if (!bin.is_absolute()) return false;
        const auto injector = bin / L"dsound.dll", wrapper = bin / L"d3d12.dll";
        std::error_code ec;
        if (fs::file_size(injector, ec) != 2012672 || fs::file_size(wrapper, ec) != 812755)
            return false;
        return KnownPair(Digest(injector), Digest(wrapper));
    } catch (...) { return false; }
}

inline constexpr auto advice =
    L"Update Shader Injector. Version 2.2.1 can crash at startup with Async Shader Compile 0.7.0.";
}
