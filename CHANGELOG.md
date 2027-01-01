# reLink 2.3.3

- Fixed a false duplicate warning when unrelated mods use the same DLL filename. The reLink version of Shader Injector 3.0.1 now works alongside FF7RebirthFix without renaming either dsound.dll. Duplicate and unidentified copies remain blocked.

Download **reLink.zip**. See the [installation guide](docs/Installation.md).

# reLink 2.3.2

- Reduced background menu checks and spread HUD indexing across frames to help reduce stutter in free roam.
- Added dropdown arrows, clearer switches, full-width text and number fields, and keycap-style shortcut labels.
- Updated action buttons to use the rounded style throughout reLink, including custom mod actions, Browse, Create, and Clear.

Download **reLink.zip**. See the [installation guide](docs/Installation.md).

# reLink 2.3.1

- **Startup compatibility.** reLink now handles a damaged empty container header found in Enemy Density and StoryStepsCore. It applies the workaround in memory, leaving the original mod files and Vortex deployment untouched.
- **ModHeaderFix compatibility.** reLink recognizes previously marked archives when it can verify the empty header. Duplicate and mismatched container checks remain active. If you used ModHeaderFix, we recommend restoring the original mod files.

Download **reLink.zip**. See the [installation guide](docs/Installation.md).

# reLink 2.3.0

- **Load Order and Compatibility.** Load Order uses the full row for mod names. Focus a name that still overflows to scroll it while the rank stays fixed. Compatibility also keeps full names for scrolling.
- **Live settings.** Hold Pause in free roam to open settings. Pages open faster, use the game’s glass panels, and show help for the selected setting. Supported mods can offer tabs, previews, and a controller cursor for custom editors.
- **Shortcuts.** Assign keyboard and controller shortcuts in supported mods. Keyboard bindings show native key icons and warn about conflicts with game controls. Latency pings no longer trigger a shortcut assignment.
- **Standalone DLLs and Vortex.** reLink recognizes supported standalone DLLs beside the game executable. You can switch manual installs on or off for the next launch. Manage Vortex-deployed DLLs in that location through Vortex. A Vortex badge and lock explanations make ownership clearer.
- **Shader cache.** Participating mods can request a rebuild when their shaders change or when the mod is removed. They can also offer a confirmed rebuild on the next launch.
- **Compatibility and diagnostics.** Improved Reunion client controls, Get Lei’d support, FITS availability when returning to equipment, and duplicate ASI detection. Bug reports now include embedded RebirthUI events.
- **Author Kit.** Added setup templates, package validation, and C++ helpers for settings, overlays, and optional standalone integration.

Download **reLink.zip**. See the [installation guide](docs/Installation.md).

# reLink 2.2.0

- **Conflict Inspector.** Open **Options → Mods → Compatibility** to compare archives that share assets, check planned load order, and jump to a mod’s settings. Shared assets can be intentional.
- **Isolation Mode.** Choose which mods to keep enabled, restart, and tell reLink whether the problem is still there. Each round narrows the list without overwriting your loadout. You can restore it at any time.
- **FITS in Materia & Equipment.** When reLink can verify the three standard rows but cannot resolve the full layout, it can now fit the outfit row above Materia. Requires retroFITS.
- **Bug reports.** Reports include archive overlaps, isolation status, and details of equipment layout failures and recovery.

Download **reLink.zip**. See the [installation guide](docs/Installation.md).

# reLink 2.1.3

- **Steam Deck and Linux.** Fixed a Proton issue where the Mods menu could list outfit packs but omit Load Order and retroFITS. reLink now reads mod manifests, settings, and profiles without Windows Runtime JSON.
- **Vortex.** Hardlink detection is now optional. On Proton, a deployment can remain read-only if the system cannot verify the links. We recommend manual installation there.

A player confirmed the fix on Proton with both test builds. If you use retroFITS, update to [retroFITS 2.0.4](https://github.com/SkylerWallace/retroFITS/releases/tag/v2.0.4) or later as well.

Download **reLink.zip**. See the [installation guide](docs/Installation.md).

# reLink 2.1.2

- **Installation.** Install new versions with Vortex or replace the DLL manually with the game closed. The optional updater has been retired.
- **Missing FITS row.** If reLink misses the initial equipment refresh with retroFITS installed, it now checks the list when you select a character in Materia & Equipment. It restores the outfit row when only the three standard rows are present and leaves existing extra rows alone.
- **Bug reports.** Equipment diagnostics now indicate when this fallback restored the row.

Download **reLink.zip**. See the [installation guide](docs/Installation.md).

# reLink 2.1.1

- **Startup Recovery.** If the title screen skips the recovery window, open Options from the title screen and choose **Retry Loadout**. Safe Mode no longer presents paused mods as pending changes. A successful retry clears the startup marker when you reach title Options.
- **Bug reports.** Reports keep startup and recovery events separate from recent menu activity. This helps identify missed archive loading, skipped title callbacks, and failed restarts even after a long menu session.

Download **reLink.zip**. See the [installation guide](docs/Installation.md).

# reLink 2.1.0

- **Local Co-op compatibility.** You can now open Mods and Co-op in the same session. reLink preserves compatible input handlers installed earlier by other DLLs for Options and controller input.
- **Party scrolling.** Frontline and Backline show horizontal scrollbars when more than three cards are available. Combat Settings, Upgrade Weapons, Spells, and Party show a scrollbar beside the portraits when the list overflows. Healing item and spell targets scroll independently.
- **Better bug reports.** Reports now include a file inventory with SHA-256 hashes for binaries and shaders, plus details about retroFITS, menu hooks, and equipment categories. Create one under **Options → Mods → reLink Settings → Create Bug Report**.
- **Clearer startup failures.** If a mod needed to start before the first archive mount and missed that step, reLink reports it as inactive and leaves it unloaded for the session.
- **For mod authors.** The new `loadLibrary` manifest adapter supports compatible Windows x64 DLLs that initialize themselves when loaded. See the [author guide](docs/Management.md#author-contract).

Download **reLink.zip**. See the [installation guide](docs/Installation.md).
