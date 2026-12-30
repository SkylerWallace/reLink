#pragma once
#include "Controls.h"
#include "ShaderCache.h"

namespace settings::mcm::startup {
enum class Result { Restarting, ManualRestart, Failed };
void Enable() noexcept;
void Begin() noexcept;
bool Safe() noexcept;
void Note(const wchar_t* kind, const wchar_t* name) noexcept;
void Capture(const Registry& mods) noexcept;
void Failed() noexcept;
shader_cache::Rebuild ShaderRebuild(const wchar_t* owner, bool schedule) noexcept;
void PrepareShaderCache(const Registry& mods) noexcept;
bool Incomplete() noexcept;
// True exactly once when the game can present the safe-mode menu.
bool TitleReady() noexcept;
bool CanRestore() noexcept;
std::wstring Diagnostics();
bool GraphicsLoop(const std::string& error, const std::string& xml);
bool PreviousGraphicsLoop() noexcept;
std::wstring SaveReport() noexcept;
std::wstring SupportReport(const Registry& mods) noexcept;
bool OpenSupportReport(const Registry& mods,double fps) noexcept;
Result Restart(bool restore, bool automatic = true) noexcept;
void ShowRecovery(uintptr_t title) noexcept;
}
