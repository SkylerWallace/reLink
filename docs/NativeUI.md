# Native UI for mod authors

Use a manifest for MCM toggles, sliders, dropdowns, reset, and help. The
framework manages selection, recycling, and native scrollbars. Mod lists
scroll on the left and settings on the right. See [Registry](Registry.md).

## Add an equipment page

Enable **Equipment Preview** in the MCM. In a loaded game, open Materia &
Equipment and look for **Preset Preview** below the stock rows. The
example changes a selection marker in memory and leaves gear and saves
alone. See `examples/Equipment/Equipment.cpp` and the matching manifest
in the Equipment package. Build.cmd builds the example with the framework.

1. Include `sdk/Plugin.h` and `sdk/NativeUI.hpp`. Add the directory
   containing `rebirth_ui.h` to your include path. The source checkout
   provides it under `third_party/RebirthUI/include`.
2. In RF_Start, find the module that owns the supplied API's read function
   and query RF_GetUI(RF_UI_V1). Check version, size, and the equipment
   pointer. A UI-only plugin can decline startup if the feature is missing.
3. Keep an rf::EquipmentPage, its labels, and its RuiPageRow array alive.
   Call Attach with a unique ID, title, sort order, rows, count, help,
   and a callback taking the current party member and zero-based index.
   Refresh after edits. Detach in RF_Stop before releasing data.

The shared RebirthUI 1.x registry has 16 extension row slots. Use a
scrolling page for collections of up to 64 items per entry. The raw
RuiApi also exposes member changes, selection, help, chain entries,
custom cell setup, and key events. Use only documented native surfaces.
There is no universal injection point for arbitrary game screens.

## Combine rows from multiple mods

Use [SharedLists.h](../sdk/SharedLists.h) when mods should share a scrolling
category. See [the sample](../examples/SharedLists/SharedLists.cpp). The
embedded provider supports **256 rows total per category**. The original
64-row authoring limit above remains portable to older RebirthUI providers.

| Surface | Materia & Equipment row |
| --- | --- |
| RF_EQUIPMENT_LIST | Equipment Mods |
| RF_PARTY_LIST | Party Members |
| RF_APPEARANCE_LIST | Appearance |

Each active category consumes one of the 16 slots. These categories live
in Materia & Equipment. Selecting a row calls its owner. Party registration
alone never changes the playable roster, story flags, or battle arrays.

1. Resolve RF_GetLists(RF_LISTS_V1) from the same module as RF_GetUI.
   Check the API size. A missing provider leaves the surface unavailable.
2. During RF_Start, call attach once per category. Save each nonzero
   token. The host copies items in registration order. Managed plugins
   register at startup in load order. Identical IDs in different mods
   are fine. Make IDs stable and unique within each contribution.
3. Supply plain text. Length limits in UTF-16 units are 64 for IDs,
   63 for titles, 31 for values, and 767 for help. Set members to zero
   for all characters or set bit N for member index N.
4. In pick, return RF_KEEP_OPEN, RF_CLOSE_LIST, or RF_SELECT_ITEM.
   Selection is local to the owner and member. Disabled rows do not
   dispatch. Return before any call to attach, replace, or detach.
5. Use replace on the game thread with a complete new snapshot. The host
   retains focus by token and ID for each party member while the page is
   open. If that row disappears, selecting the member again starts at the
   first available row. Detach before freeing callback state.
   The manager also removes registrations on failed startup and stop.

On the supported compact Attributes layout, Materia & Equipment uses
the extra height for up to eleven character portraits and ten picker rows.
Set Materia keeps both columns, the category rows, and the socket
panel in their overview positions. The game changes focus and prompts.
The roster and picker have separate native scroll boxes. Only complete
extra rows count. Older or unfamiliar layouts keep their stock dimensions.
When the roster overflows, the native bar appears to the left of the
portraits. The stock black thumb turns white for contrast on blue.
The picker keeps its right scrollbar. In the Party menu, battle and
reserve lists show a horizontal scroll indicator below each overflowing
row. Each thumb follows the native offset and leaves input to the game.
Vertical lists use the native right scrollbar on overflow.
When Change Party Members reports no size limit, reLink gives Frontline
and Backline independent three-card viewports on overflow. It restores the
stock limit when the members fit again. Changing Room support remains
vertical only. Existing custom scrollbar placement is preserved. The [matched retroFITS
pair](retroFITS.md) supports these pages after the native FITS row.

Combat Settings, Party, Upgrade Weapons, and Spells share the vertical
member list. Its left scrollbar stays beside the portraits when the list overflows.
Items and Spells have separate recovery target lists. Each
list keeps its own selection and scroll position. Explicit row limits
take precedence. Unbounded lists use the eight-row base roster capacity.
Materia & Equipment retains its measured layout.

## Widget helpers

Query RF_GetUI separately from RF_GetAPI. Keep all UI calls on the game
thread and outside DLL initialization. Use find, text, and help on verified
live widgets. A question callback receives the menu and selected button
(0 cancels, 1 accepts). Keep callbacks alive until the dialog closes.

Call fit once per owned EndVirtualScrollBox with the total row count,
visible capacity, and RF_SCROLL_LEFT or RF_SCROLL_RIGHT. A zero handle
indicates failure. Call restore with the returned handle before refitting,
leaving the screen, or stopping. Never retain a recycled cell or take over
a list managed by another mod. The screen owner still supplies row data.

## Integration and ownership

reLink provides the shared UI in the player DLL. Authors can continue to
use the bundled headers and the RebirthUI 1.x registry. No separate download
is required. The embedded copy sends versioned events to the reLink session
trace. Use [Create Bug Report](../README.md#support-reports) to collect
selected events. Independent providers retain their own logging behavior.

The embedded MIT RebirthUI 1.3.2 source comes from the retroFITS
rebirth-ui tree at c52c742f02f301824afb4d9071f5c6d4687ad530. The local
screen layout also requests two columns on supported stock screens with
room. The framework expands Changing Room description space only after
validating the native widgets and layout. These improvements are automatic.
Current pairs request the same geometry before the FITS adapter moves
the description into its scroll widget. The legacy fixture below delegates
the Changing Room to retroFITS.

To build a compatibility fixture, first run TestBatch.cmd. Then run
`./bridges/retroFITS/Build.ps1 -RetroFits <path-to-retroFITS-repository>`
in PowerShell. It builds an isolated export of that pinned revision under
build, with retroFITS as the single D3DCompiler_43.dll and reLink.dll
as a sibling import. The two clients participate in the same RebirthUI
provider election. Use the matching host. This is a development fixture,
not an update for an installed copy of retroFITS. The standalone framework
requires neither retroFITS nor UE4SS. Do not overwrite another proxy.

The [dual-mode retroFITS client](Archives.md) registers its equipment shortcut during preMount.
The host reserves the fourth row for FITS, then appends shared pages.
The native three-row count stays intact until the host measures the
available space. The same two-column Attributes, character roster,
category overflow, picker, and Set Materia transitions apply with or
without FITS. The client supplies its labels, comparisons, shortcuts,
outfit picker content, booth portraits, and variant actions.
Older clients without the pairing handshake keep exclusive equipment
ownership. Plugins must check availability before registering a row.

## Sharing input hooks

Use `hooks::Install` in `src/HookChain.h` for a process-lifetime pointer slot
with an independently established signature and a single installer. Identify
the slot before reading its callback. Pass the same observed value to the
installer. It publishes the next callback before swapping the pointer and
holds a Windows loader reference to an earlier DLL on success. The earlier
handler must remain callable and must forward directly to its saved target.
Re-reading the shared slot from a handler can cause recursion.

Options verifies its class table and recovers the original Back comparison
from game code. Field input recognizes a replaced XInputGetState by its
import name or by matching its ordinal to the loaded provider export by name.
A missing name table requires the original callback.
Forward each unconsumed call once. Decline self-hooks, private trampolines,
writable code, and changes during installation. A later owner must preserve
the chain too. Keep grouped native registration, instruction patches, and
unloadable callbacks on their own installation paths.
