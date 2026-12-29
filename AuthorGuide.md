# Add reLink support to a Rebirth mod

## Your first setting in five minutes

Try one real file edit before choosing a template. You need a test copy of
Rebirth with reLink installed. This example has two text files, no code, and
no camera effect. The INI is how you verify the integration.

1. With the game closed, copy the [FirstSetting folder](examples/FirstSetting)
   to `End\Mods\FirstSetting` in the test copy. Use a fresh folder. Check that
   `Camera.ini` and `reFramework.json` sit directly inside it.
2. Open **Options → Mods → First Setting** at the title screen. Turn
   **Show Guide** off and choose **Save for Next Launch**.
3. In the installed `Camera.ini`, check that `GuideEnabled=1` changed to
   `GuideEnabled=0` and `FOV=90` stayed intact. Restart and check the setting.
   Turn it back on, save, and check for `GuideEnabled=1`. Close the game
   and remove only the new sample folder when done.

**No game handy?** From the extracted Author Kit in PowerShell, inspect
the mapping without installing anything.

```powershell
.\reFrameworkCheck.exe --explain --package .\examples\FirstSetting
```

Expect `GuideEnabled -> Camera.ini [Camera] GuideEnabled` with sample and
default both On. To try your own INI, work on a copy. Match the manifest's
`config.file` and `section` to the file your mod reads. Set the setting
`id` to your key or specify `key` separately. Give the mod a unique, stable
ID. Recheck the mapping and verify the mod actually reads the changed file.

## Choose an integration

reLink was previously called reFramework. Existing mods need no changes.
Keep using `reFramework.json`, the `REFRAMEWORK_MANIFEST` resource,
the original SDK header names, and the `RF_` exports. Existing native
clients can keep their compiled binaries.

| Your mod | Go straight to |
| --- | --- |
| Blueprint Actor | [Expose settings](docs/BlueprintConfig.md#direct-actor-settings) · [Step-by-step port](docs/Porting.md#walk-through-one-blueprint-port) |
| Reunion plugin | [Check loader and client support](docs/ReunionClients.md) |
| DLL | [Manage a self-initializing DLL](docs/Management.md#self-initializing-dlls) · [Keep your existing loader](docs/CppSDK.md#add-optional-support-to-an-existing-dll) · [Use reLink as the host](docs/CppSDK.md#build-a-managed-plugin) |
| PAK or IoStore | [Automatic discovery and optional metadata](docs/AutomaticArchives.md) |
| INI or JSON settings | [Bind existing keys](docs/Declarative.md#short-manifests) |

For a first port, follow the [porting walkthrough](docs/Porting.md).
It includes a Blueprint example, a test checklist, and a prompt for an
assistant working in your mod's repository.

Start with your existing package. You can keep your normal cooking, build,
and distribution steps. The Windows x64 author kit is optional. Players
never need the checker, the starter script, an editor, or a compiler.

The kit includes offline guides, example source, and the RFSettings
editor recipe. Building the editor module and running framework tests
requires the source checkout. Keep the kit outside the game directory.

Use [nested pages](docs/Declarative.md#nested-settings) for settings known
at authoring time. For lists built from installed content, a native client
can [generate pages on demand](docs/CppSDK.md#dynamic-pages).

## Choose a mod icon

Extract the kit and open [the offline icon catalog](docs/IconBrowser.html)
to search all 1,192 keys. Select a tile and click **Copy JSON field**.
Check the artwork in Options > Mods with the mod installed.
See the [icon guide](docs/NativeIcons.md) for manifest and sidecar examples.

## Choose how much to integrate

| What your mod already does | What to add | Starter |
| --- | --- | --- |
| Replaces assets with a conventional PAK or IoStore set | Nothing for automatic detection. Optionally give it a display name with a [sidecar](docs/AutomaticArchives.md#optional-archive-metadata). | `-Pak MyOutfit_P.pak` |
| Needs a stable ID, dependencies, or variants | Use a [managed archive](docs/Management.md) with one archive set under Packages. | Archive |
| Reads its own INI or JSON | Map the keys in a sibling [manifest](docs/Declarative.md#short-manifests). Keep the mod's existing reader. | Ini or Json |
| Needs a settings page and will read values through an SDK | Declare settings. Connect them to your mod's behavior. | Settings |
| Keeps its current ASI or DLL loader | Add [optional SDK reads](docs/CppSDK.md#add-optional-support-to-an-existing-dll) with standalone fallbacks. | OptionalASI or OptionalDLL |
| Needs reLink to start a C++ plugin | Use the [restart-only example](examples/ManagedNative/ManagedClient.cpp) first. | ManagedNative |
| Can undo every change on Stop | Use [live activation](examples/LiveClient/LiveClient.cpp) and settings callbacks. | Native |
| Already cooks an Actor Blueprint | Add one [RF_ApplySettings function](docs/BlueprintConfig.md#direct-actor-settings) to the Actor. | Blueprint |

Use one route per package. Keep the mod ID stable across releases. Setting
IDs are persistent keys. Change the display labels when renaming controls.

## Generate a draft

Open PowerShell in the extracted kit. Choose a fresh destination. Each
starter prints the next command. You can also copy examples manually.

```powershell
.\tools\New-Mod.ps1 -Template Ini -Id myname.camera -Name "Camera Guide" -Destination .\CameraGuide
.\reFrameworkCheck.exe --explain .\CameraGuide
```

This creates only **reFramework.json**. The generator refuses to overwrite
files. It uses [QuickCamera](examples/QuickCamera) as a starting point.
For the INI starter, change the file,
section, defaults, and keys to match your existing configuration. Copy your
own sample INI into the folder to check it. A missing config uses defaults.
For JSON see [QuickHUD](examples/QuickHUD).

A Boolean default makes a toggle. An integer with min and max makes a
slider. A string with choices makes a dropdown. Use `"apply": "live"`
only when the mod already reacts to a change. Otherwise restart is the
default. A settings page alone cannot change a cooked asset or implement
gameplay behavior.

For a checkbox, add `"control": "checkbox"` beside the Boolean default.
See the [control reference](docs/Declarative.md#setting-controls) and
[working example](examples/SettingControls/reFramework.json) for switches,
radio choices, numbers, editable text, filtering, groups, and artwork.

## Who starts your DLL?

**Another loader already starts it.** Choose one of these commands.

```powershell
.\tools\New-Mod.ps1 -Template OptionalASI -Id studio.detail -Name "Detail" -Destination .\AsiDraft
.\tools\New-Mod.ps1 -Template OptionalDLL -Id studio.detail -Name "Detail" -Destination .\DllDraft
```

- For an ASI, adapt the generated `OptionalClient.cpp` in your existing
  `InitializeASI`. For a DLL, include `OptionalSettings.h` and call
  `ReadDetail(configuredDetail)` after initialization on the game thread.
  Include `sdk` in your compiler's include paths. Keep calls outside `DllMain`.
- Keep the original binary with its loader. Put only `reFramework.json`
  in `End\Mods\Detail`. Neither starter declares management. Keep one
  entry point. The older `examples\OptionalClient` manifest **does** ask
  reLink to start an ASI and serves a different purpose.
- Confirm the original fallback with reLink absent. With the page available,
  check for default 6, then save a different value and verify it after
  restart. The ASI example logs to the debugger. Pass your original
  configuration value as the fallback in your real mod.
- A manifest directly under `Win64\plugins` will not create a page. If
  your INI must stay beside the ASI, the SDK route avoids a second INI.

**reLink should start it.** From an x64 Visual Studio developer shell
in the kit folder, build the restart-only starter.

```powershell
.\tools\New-Mod.ps1 -Template ManagedNative -Id studio.hints -Name "Hints" -Destination .\Hints
cl /std:c++17 /EHsc /LD /Isdk .\Hints\ManagedClient.cpp /link /OUT:Hints\reFrameworkPlugin.dll
.\reFrameworkCheck.exe --package .\Hints
```

Stage only the manifest and DLL in `End\Mods\Hints`. In the Default
profile check the debugger for `Hints off`, then change Hints, save, and
restart to see `Hints on`. Replace this trace with your initialization.

## Fit the package to the mod

- For a loose archive, run
  `.\tools\New-Mod.ps1 -Pak MyOutfit_P.pak -Name "My Outfit" -Destination .\Outfits`.
  Place MyOutfit_P.reFramework.json beside MyOutfit_P.pak, keeping the
  complete matching stem. Supply the sidecar path directly to the checker.
- For managed archives see [Palette](examples/Palette) for two variants.
  A single archive uses Packages directly. Keep companions together.
- For Native, the generated LiveClient.cpp uses the same ID as the
  manifest. From an x64 Visual Studio developer shell in the kit root,
  build with `cl /std:c++17 /EHsc /LD /Isdk .\MyMod\LiveClient.cpp /link /OUT:MyMod\reFrameworkPlugin.dll`.
  Replace the example behavior. Keep hot activation only if Stop reverses
  all registered behavior. Existing DLLs can use [OptionalClient](examples/OptionalClient).
- For Blueprint, replace BP_RFSettings with your concrete Actor asset name.
  Run the checker to print the exact input names and types. Cook with your
  existing project. The descriptor must match the plugin folder name.
  The starter generates a manifest only.

## Validate the distribution

```powershell
.\reFrameworkCheck.exe --package .\CameraGuide
.\reFrameworkCheck.exe --package .\Outfits\MyOutfit_P.reFramework.json
```

Supply one or more mod directories or explicit manifest paths. Directory
mode selects reFramework.json first, then legacy settings.json. Checking
several together detects duplicate IDs. Exit codes are 0 for success,
1 for invalid input, and 2 for missing arguments. The tool continues after
a bad file. In diagnostics, settings[0] refers to the first control.

The checker shares the game's parser and checks sibling configuration
values, binding rules, control ranges, and management options. It flags
unknown properties more strictly than the game. Package mode also checks
declared banners, required filenames, archive companions, and variants.
It checks file layout only. It cannot verify DLL exports, cooked Blueprint
signatures, actual asset compatibility, installed dependencies, or live
callbacks. It never runs mod code. Use the game for those checks.

### Check what a setting changes

`--explain` shows each mapped sample value, the reset default, and when it
applies. Review output before sharing. Missing files use defaults. A
missing key or section in an existing file produces a warning because
saving can create it. If you expected an existing key, fix the mapping
and run the checker again. INI names ignore case. JSON keys match exactly.
`settings.json` is reserved for legacy manifests. Use another sibling
filename such as `config.json` only if your mod also reads that file.

### Check the player layout

Use a staging folder containing `End`, without the game or the kit.
For example, copy `examples\FirstSetting` to `Stage\End\Mods\FirstSetting`.
Check the folder before compressing its contents, then check the ZIP.

```powershell
.\reFrameworkCheck.exe --staged .\Stage
.\tools\Test-Distribution.ps1 .\FirstSetting.zip
```

Use `--explain` with the checker or `-Explain` with the script. These checks cover
manifest placement, automatic archives and companions, duplicate mod IDs,
identical managed binaries shipped with competing loaders, common build
files, and player state. They cannot see a player's other mods, verify a
cooked Actor, or prove initialization. The ZIP helper expands ordinary
files in a private temporary folder and removes it afterward. For more
than 1 GiB of expanded files, check the staged folder directly. Use up to
16,384 entries and 32 levels. Keep source distributions separate.

## Test and ship

1. Use an isolated game profile. Install configurable and managed packages
   under `End\Binaries\Win64\reFramework\Mods\MyMod`. Native DLLs with
   a native manifest can also use `End\Mods\MyMod`. Give each Blueprint
   plugin its own folder under `End\Mods`. Place automatic archives in
   `End\Content\Paks\~mods`. See [external libraries](docs/ExternalLibrary.md)
   for other supported layouts.
2. Verify [local native startup](docs/Management.md#native-startup-and-updates)
   in Default. Check Options → Mods and enable any manual packages.
   Check the page, preview and cancel, save one edit, and reset it. Confirm
   live changes reach the mod and deferred changes survive a fresh launch.
3. Ship your original assets, required binaries, and the manifest or sidecar.
   Exclude loadout approvals, generated player values, development binaries,
   test saves, and the author kit itself. Preserve existing player config on
   updates. See [profiles and portable mode](docs/Profiles.md).
