#pragma once
#include <filesystem>

// New installs use reLink. Keep existing player files and packages in place.
// These helpers select names only. Callers still validate paths and ownership.
namespace settings::mcm::names {
namespace fs = std::filesystem;
inline constexpr auto oldRoot = L"reFramework";
inline constexpr auto oldManifest = L"reFramework.json";
inline constexpr auto oldPlugin = L"reFrameworkPlugin.dll";
inline constexpr auto oldState = L"reFramework.state.json";
inline constexpr auto oldLibrary = L"reFramework.library.txt";
inline constexpr auto oldPortable = L"reFramework.portable";
inline constexpr auto oldValues = L"reFramework.values";
inline constexpr auto oldSidecar = L".reFramework.json";
inline constexpr auto oldCore = L"reFramework.dll";
inline constexpr auto oldResource = L"REFRAMEWORK_MANIFEST";
inline constexpr auto oldProvider = L"reFramework experimental legacy provider";
inline constexpr auto oldDeployment = L"~reFramework";
inline constexpr auto oldChecker = L"reFrameworkCheck.exe";

inline bool Missing(const fs::path& file) {
    std::error_code ec;
    return fs::symlink_status(file,ec).type()==fs::file_type::not_found;
}

inline fs::path Prefer(const fs::path& current, const fs::path& previous) {
    return Missing(current) && !Missing(previous) ? previous : current;
}

inline fs::path Manifest(const fs::path& folder) {
    return Prefer(folder / L"reLink.json", folder / oldManifest);
}

inline fs::path Sidecar(fs::path pak) {
    auto current=pak;
    return Prefer(current.replace_extension(L".reLink.json"),pak.replace_extension(oldSidecar));
}

inline fs::path Directory(const fs::path& bin, const fs::path& relative) {
    return Prefer(bin / L"reLink" / relative, bin / oldRoot / relative);
}

inline bool Local(const fs::path& bin, const fs::path& library) {
    return library==bin / L"reLink" || library==bin / oldRoot;
}

inline bool Mods(const fs::path& bin, const fs::path& root) {
    return root.filename()==L"Mods" && Local(bin,root.parent_path());
}

inline fs::path Deployment(const fs::path& paks) {
    return Prefer(paks / L"~reLink",paks / oldDeployment);
}
}
