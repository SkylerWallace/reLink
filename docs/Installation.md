# Install, upgrade, or remove reLink

From [GitHub Releases](https://github.com/SkylerWallace/reLink/releases/latest),
download **reLink.zip** under Assets.
Keep existing mods, profiles, and manifests in place during an upgrade.
Both generations of local mod folders are scanned. Install each mod only
once. If a package contains both manifest names, `reLink.json` wins.
Older profile files stay in their original locations.
GitHub's
source archives contain the project files. The standalone ZIP includes
`D3DCompiler_43.dll` with embedded third-party notices. For a source checkout,
follow the [development build instructions](../README.md#test-the-development-build).

Close the game. Use a copied Steam
installation and backed-up saves while testing. Keep the release ZIP and
compare its SHA-256 with the published checksums. Use trusted packages
only. The helper checks file identity, not publisher authenticity.

If another mod uses `D3DCompiler_43.dll`, [check its folder first](#another-mod-uses-d3dcompiler_43dll).

**Vortex**

On Nexus, choose **Mod Manager Download**, enable reLink, and deploy.

**Manual**

Extract `reLink.zip` into your `FINAL FANTASY VII REBIRTH` game folder.
Merge the `End` folders when prompted. You should see `D3DCompiler_43.dll`
beside `ff7rebirth_.exe` in `End\Binaries\Win64`.

Launch Rebirth and open **Options → Mods**.

![Mods highlighted at the bottom of the title screen Options menu](screenshots/mods.png)

See [Using Mods](UsingMods.md) for load order, profiles, and examples.
**Dresscode** users should keep [original Reunion and its menu](ReunionClients.md#dresscode-with-original-reunion).

To check a download in PowerShell, run
`Get-FileHash -Algorithm SHA256 .\reLink.zip` in its
folder. Compare the result with the matching filename in the release notes. Stop if they differ. Keep the AuthorKit ZIP outside the game.

The DLL handles restarts on its own.
If replacing an older deployment, follow the [migration steps](DllOnly.md#installing-and-reverting).
A leftover managed deployment under `End\Content\Paks` can block direct
mounts. The Compatibility page names the folder to move.

## Another mod uses D3DCompiler_43.dll

Keep reLink's DLL beside `ff7rebirth_.exe`. Install the current
[retroFITS ZIP](retroFITS.md) into the game folder. Its DLL belongs in
`End\Mods\retroFITS` and includes the loader manifest. For other compatible
mods, keep the supplied manifest and client DLL together in a dedicated
folder under `End\Mods`, `End\Binaries\Win64\reLink\Mods`, or `Mods` in
an [enabled external directory](ExternalLibrary.md).

When upgrading, move the old copy outside the game first or uninstall it
through the manager that installed it. Duplicate IDs are skipped. Keep the
framework DLL and retroFITS.ini next to the executable.

If the other mod only ships a standalone DLL, check its author's install
instructions before moving it. Keep just one active copy.

### Enable or disable a standalone DLL

Open **Options → Mods** at the title screen. Select the mod and use its
**Enabled** switch. For a supported manual installation, confirm the exact
filename and restart. This changes startup for every profile. Re-enable a
disabled DLL before updating or uninstalling it manually. A Vortex icon
identifies a deployment. Use Vortex to change a locked deployment.
See [standalone startup](LegacyDiscovery.md#standalone-startup) for details.

## Using other DLL loaders

Leave FFVIIHook, UE4SS, and other loaders in their documented locations.
Different proxy filenames can coexist. Check **Options > Mods > Compatibility**
for [loader findings](LegacyDiscovery.md#other-dll-loaders). If two downloads
both need the same Win64 filename, keep the working installation intact
and check for a managed version or a supported alternative from the author.
Renaming a DLL does not change which functions it exports.

## Automatic startup and upgrades

For manual updates, close the game and replace the player files using the
same installation method. Vortex users should deploy the new package and
disable the previous one. Keep original mod sources available.

[Local PAK and IoStore sets](AutomaticArchives.md) load on first launch.
Install only trusted packages and updates. Native mods in their own
`End/Mods/<package>/` or `End/Binaries/Win64/reLink/Mods/<package>/` folder with a native
manifest [start automatically](Management.md#native-startup-and-updates)
in Default. Close the game before replacing files. A saved Off setting
survives updates. Check **Options → Mods** to change it.

## Scripted installation and rollback

Use [Manage-Install.ps1](../tools/Manage-Install.ps1) from the checkout.
Run these commands in PowerShell from the folder containing the script
and the ZIPs, or substitute their actual paths. Point `$game` at the directory
containing End and Engine.

```powershell
$game = 'E:\SteamLibrary\steamapps\common\FINAL FANTASY VII REBIRTH'
$old = '.\previous-release.zip'
$new = '.\reLink.zip'
```

Choose **one** command for the operation you want.

```powershell
# Clean install
.\Manage-Install.ps1 -GameRoot $game -Package $new

# Upgrade an existing 0.3.0 install
.\Manage-Install.ps1 -GameRoot $game -InstalledPackage $old -Package $new

# Remove the current version
.\Manage-Install.ps1 -GameRoot $game -InstalledPackage $new -Remove

# Undo an operation using its printed recovery ID
.\Manage-Install.ps1 -GameRoot $game -Rollback 'replace-with-the-32-character-id'
```

For older External or retroFITS installs, use the corresponding installed ZIP. Supply the exact
installed ZIP when upgrading or removing. The helper also handles manual
installs if every loader file matches. It refuses unknown or mixed files.
Resolve any existing proxy conflict independently.

The helper installs only the player DLL or recognized legacy loader files in End/Binaries/Win64. It leaves example mods, external directories,
saves, settings, priorities, and retroFITS.ini alone. Add optional examples
separately. Before removing retroFITS, disable any legacy packs that rely
on its conversion. Check original mods in End/Mods and any other loaders
separately. Removing reLink does not disable those.

## Shader Injector and Async Shader Compile

Shader Injector 2.2.1 can crash at startup with Async Shader Compile 0.7.0.
Check **Options → Mods → Compatibility** for the warning. Shader Injector
3.0.0 is expected to fix this conflict. Update to 3.0.0 or later when available.

If you use **retroFITS** with an older version of Shader Injector, you can
try building the outfit cache first. This can shorten the next startup.

1. Close the game and disable **only Shader Injector**. Leave Async Shader
   Compile, reLink, retroFITS, and your outfit packs enabled.
2. Launch the game with your usual mod profile. If **Startup Recovery**
   appears, select **Retry Loadout** and confirm the restart while Shader
   Injector stays disabled. Safe Mode skips the mods that build the cache.
3. Wait for outfit preparation to finish and the title menu with **Options**
   to appear. Quit the game normally.
4. Re-enable Shader Injector and launch again with the same profile.
   Keep the outfit cache intact.

This workaround depends on startup timing. If you add or update outfits
or clear the cache, you may need to repeat it. If crashes continue or you
don't use retroFITS, leave Shader Injector disabled until you can update.

## Startup recovery

If the game is still on **Press Any Button to Continue**, bring its
window to the foreground. Press a button if the prompt remains. Wait
until you see the title menu with **Options** before closing the game.

If the previous launch ended before the title menu finished loading,
reLink enters Safe Mode automatically. An early exit, a forced close,
and a crash can all leave the same marker. The framework skips managed
plugins, the Mods editor, routed IoStore packs in `End/Mods`, and
routed archives in `~reLink` and `~mods`
before Rebirth reads them. Once the title menu is ready, use the game's
**Startup Recovery** window. If the title list never opened recovery,
open Options from the title screen. Choose **Retry Loadout** after fixing
the startup problem. An ordinary restart keeps Safe Mode active.

- **Continue in Safe Mode** returns to the title menu. Back does the same.
  The original files and saved choices stay in place. Recovery appears
  again on the next launch.
- **Restore Last Known Good** creates a separate `Recovered N` profile
  after you confirm Restart. The companion switches profiles on exit and
  relaunches Rebirth. The original profile remains available.
- **Retry Loadout** restarts with the current choices after confirmation.
  Use this after fixing a problem or closing the game early on purpose.
- **Open Diagnostics** saves a UTF-8 text report in
  `Recovery/Startup-<process>-<tick>.txt` under the profile home and opens
  the default text editor. Return to the game to choose a recovery action.
  If the editor cannot open, the game displays the report location.

The report includes the last recorded step and, when available, the
previous log filename and up to 12 KB of recent entries. If the temporary
folder cannot hold the log, startup continues and the report marks the
log unavailable. For a small local Rebirth
crash record matching the process and startup time, it includes the error
and stack hash. An early exit can leave no crash record. The last recorded
mod may be unrelated to a delayed failure. The report omits path-bearing
log lines, raw crash XML, and memory dumps. Review mod names and messages
before sharing. reLink never uploads the report.

The separate **Create Bug Report** action in reLink Settings keeps selected
startup and recovery events for the current session and a matching crash
session. It checks the first 1 MiB and the last 12,000 bytes of each log
and marks limited selections. It lists recent activity separately. Missing
events alone cannot confirm that a callback failed.

The header identifies the running reLink build. The report lists the current
resolution of the monitor containing the game and the size of the game's
client area, each with its exact aspect ratio. DPI scaling is the effective
scale Windows reports for the game window. Frame rate averages Unreal frames
from opening reLink Settings or the previous report request. This sample
excludes frames added by frame generation. Unavailable readings and frame
samples shorter than a quarter second appear as **unknown**.

For a missing outfit row, select a character in **Materia & Equipment**,
then create the report before restarting the game. The report records which
equipment callbacks ran, the first layout failure, the most recent layout
result, and how often reLink restored the outfit row. If the full layout is
unavailable, reLink can fit four rows above Materia while keeping Attributes
in one column. This requires retroFITS and a verifiable three-row list.

Both restart choices default to Cancel. Follow the in-game instructions
if you need to exit and relaunch manually. Rebirth may still show its own
fatal error at the time of a crash. If the game stays closed, launch Rebirth
manually when Steam shows Play.

If **Options → Mods → Compatibility** shows **Startup Incomplete**,
reLink kept the previous checkpoint. Check for blocked mods,
missing dependencies, and unavailable external directories. Correct the
problem and restart. Reaching the title clears the interrupted-startup
marker even when some mods could not start. A [blocked archive](Archives.md#archive-integrity-before-mounting)
is skipped for this launch. Update or disable it through your mod manager.
Features that depend on the archive may be unavailable.

The checkpoint records the directory list, managed activation, order, and
archive variants when the title menu initializes successfully. It depends
on the original packages and approvals. It cannot roll back changed mod
files, private INIs, individual mod settings, or game saves. Profile-specific
settings stay with the original profile. Back up your saves before using a
different mod list and avoid saving gameplay in Safe Mode.

The installation's [profile home](Profiles.md#storage) contains
`Recovery/startup.txt` and `Recovery/last-good.txt`. A missing checkpoint
hides Restore. If validation fails, check that the original libraries
are connected and all required packages are intact.

Independent proxies, native End/Mods content, other loaders, and failures
before the framework's first startup callback can still prevent recovery.
If the game cannot reach the dialog, use the offline steps below.

## Recovery

The old loader files and transaction record stay under
End/reLink-recovery/<id>. The proxy is installed last. If a swap
fails, the helper attempts to restore the original set. After an
interruption, close the game and use the printed ID before relaunching.
Undo the latest operation first. Keep recovery folders until satisfied
that rollback is no longer needed. Use only records created on your own
installation.

If archives appeared or changed after a clean install, use `-Remove` with
the exact installed ZIP. Undoing the install would leave those archives
active without their loader. For older recovery records, use `-Remove`
whenever a deployment is present. A new clean install records any existing
validated deployment so undo can leave that same deployment in place.

Removal checks the RF1 receipt and file hashes in End/Content/Paks/~reLink,
including the optional `merged.txt` report from Data Object merging.
It moves the complete matching deployment outside Paks for rollback.
Unknown or changed files block removal. Compare them with the mod manager
or restore a known-good deployment before retrying. Undo removal to recover
the previous deployment together with its loaders. A fresh installation
does not automatically restore parked archives.

Back up [profile data](Profiles.md) before upgrading or rolling back.
Versions predating
profile storage cannot see edits saved in Local AppData or portable Data.

If a mod disappears, check the reLink settings log for a skipped
package. With the game closed, back up the affected mod folder and its
settings. Restore a known-good values.json or reLink.state.json, or
move the damaged file out of the folder and reopen Options to use defaults.
Check the library’s Settings folder for external file bindings and legacy seeds. A reset management
file loses saved rank and activation, so prefer restoring the backup.
The framework never guesses which DLL to trust from corrupt state.

If a plugin returns failure from RF_Start, reLink drops its startup
settings subscriptions. Repair the plugin before re-enabling. Authors
remain responsible for unsubscribing later registrations, undoing their
own changes, and releasing resources. A native crash in a plugin can
still terminate the game.
