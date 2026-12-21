# reLink 2.1.0

- **Local Co-op compatibility.** You can now open Mods and Co-op in the same session. reLink preserves compatible input handlers installed earlier by other DLLs for Options and controller input.
- **Party scrolling.** Frontline and Backline show horizontal scrollbars when more than three cards are available. Combat Settings, Upgrade Weapons, Spells, and Party show a scrollbar beside the portraits when the list overflows. Healing item and spell targets scroll independently.
- **Better bug reports.** Reports now include a file inventory with SHA-256 hashes for binaries and shaders, plus details about retroFITS, menu hooks, and equipment categories. Create one under **Options → Mods → reLink Settings → Create Bug Report**.
- **Clearer startup failures.** If a mod needed to start before the first archive mount and missed that step, reLink reports it as inactive and leaves it unloaded for the session.
- **For mod authors.** The new `loadLibrary` manifest adapter supports compatible Windows x64 DLLs that initialize themselves when loaded. See the [author guide](docs/Management.md#author-contract).

Download **reLink.zip**. The identical **reFramework.zip** supports existing updaters. Install only one. See the [installation guide](docs/Installation.md).
