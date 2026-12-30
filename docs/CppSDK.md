# Native settings in C++17

Copy [reLink.hpp](../sdk/reLink.hpp) into your Windows x64 project.
That one file contains the versioned settings API and the C++ helpers.
No import library, linker changes, or extra runtime are required. Use the
[short manifest](Declarative.md#short-manifests) to declare the page.

## Ship one DLL for standalone and managed use

Use [DualMode.h](../sdk/DualMode.h) with `Archives.h` and `SettingsPage.h`.
Include `windows.h` first. Put the DLL and `reLink.json` together
in a dedicated folder such as `End/Mods/Example/`. Keep Unreal plugins in separate folders.

```json
{
  "schema": 2,
  "id": "example.dual",
  "name": "Example Loader",
  "description": "Prepares installed mod packs before mounting.",
  "management": {
    "type": "native", "phase": "preMount",
    "adapter": "dualMode", "binary": "D3DCompiler_43.dll"
  }
}
```

### Optional settings for an executable-side DLL

For a proxy that supports both locations, add `standaloneSha256` to
`management`. Use the 64 lowercase hexadecimal digits of the finalized
DLL's SHA-256. Keep one identical manifest under `End/Mods/<mod>/` in
both downloads. Put one copy of the named DLL there for managed startup
or in `End/Binaries/Win64/` for independent startup. Leave auto-start on
and use a registered page for settings. Check each extracted game-root
layout with `reLinkCheck --staged`. Update the hash whenever the DLL changes.

At startup, reLink checks the executable-side path first. It only calls
`extern "C" __declspec(dllexport) int RF_Attach(const RF_DualHost*)` on
an already loaded, matching module. Validate the host and standalone
location, register one static page with the manifest ID, and return 1.
The archive pointer is null. Keep the worker running independently, and
publish callbacks safely to any existing render and input threads.
The managed layout gets profile and order controls. The standalone layout
can use the [global startup switch](LegacyDiscovery.md#standalone-startup)
for supported manual installations. Safe Mode skips attachment. A disabled
sibling reserves its original proxy name. Duplicate copies or a mismatched
hash block integration.
A Vortex deployment must identify both files as the same package.

### Managed startup

Keep the existing proxy exports and forwarding required for standalone
use. In the process attach branch of DllMain check `RF_IsStandalone(self)`.
Only start the standalone path beside the executable. A nested copy should
record its module handle and await the exported entry point. Avoid loading
other modules or waiting during process attach.

```cpp
#include <windows.h>
#include "DualMode.h"

// Implement this with your own static descriptors and callbacks.
bool StartManaged(const RF_Archives*, RF_RegisterPage);

extern "C" __declspec(dllexport) int RF_StartDual(const RF_DualHost* host) {
    if (!host || host->version != RF_DUAL_V1 || host->size < sizeof(*host))
        return 0;
    return StartManaged(host->archives, host->registerPage) ? 1 : 0;
}
```

### Optional C++17 startup helper

Include [DualMode.hpp](../sdk/DualMode.hpp) alongside the C headers.
The helper is header-only and uses the existing `RF_DUAL_V1` host.
The C export above remains supported. In a managed copy, pass the module
handle recorded by DllMain and a callback that returns true after starting
the mod. Keep proxy forwarding, standalone initialization, and cleanup in
the mod. Never call the managed helper from DllMain.

```cpp
#include "DualMode.hpp"

extern "C" __declspec(dllexport) int RF_StartDual(const RF_DualHost* host) noexcept {
    return rf::StartDual(host, self, [&] {
        return StartManaged(host->archives, host->registerPage);
    });
}
```

For an optional editor, use an adapter with the same Register signature
as `rf::Overlay<Tag>`. The example uses the ImGui adapter. StartWorker
has signature `bool StartWorker()`. Supply process-lifetime strings.
The final help string is optional.

```cpp
#include "DualMode.hpp"
#include "ImGuiOverlay.hpp"

extern "C" __declspec(dllexport) int RF_StartDual(const RF_DualHost* host) noexcept {
    return rf::StartDual<rf::ImGuiOverlay>(host, self, StartWorker, {
        L"example.dual", L"Example Loader", L"Team", L"1.0", L"tools", L"Open Editor"
    });
}
```

The helper validates the host and rejects standalone, recursive, and
duplicate starts. Registration runs synchronously before the worker starts.
If the host lacks overlay support or rejects the page, the mod can still
start and use its hotkey. Use the basic overload for mandatory registration
and check its result in your callback. A false return or exception reports
failure to reLink, which rolls back registrations. A later call can retry,
so clean up any partial mod initialization on failure. The host pointer is
borrowed only for the call.

An installed native package starts automatically in the Default profile. Set
`"autoStart": false` in `management` for manual activation and approval of
each changed build. See [startup and updates](Management.md#native-startup-and-updates).

The host checks the enabled package against this launch’s file snapshot and loads the
declared file by absolute path before the first archive mount. Use a single
filename with a 1–64 character ASCII stem (letters, digits, underscores, or
hyphens) and a .dll extension. Paths, device names, and hot activation are
unsupported. Use `host->module` for optional host exports. Looking up a DLL
by basename is ambiguous when both modules share a name.

The context is borrowed for the call. Register archive handlers with
`host->archives->add` during startup. The host already owns the mount routes.
Optionally call `host->registerPage` once with a static page whose ID matches
the manifest. Its settings appear separately from the activation entry.
This callback works during RF_StartDual even after initial discovery.
A failed start rolls back new pages and handlers. Undo any other partial
work before returning 0. The DLL remains resident until exit.

Test both placements with identical bytes. Ship the nested package without
the framework, approval state, or a second DLL. Users can extract the DLL
alone for standalone use. Never activate both modes in one process.

### Open a custom editor from Mods

[Overlay.hpp](../sdk/Overlay.hpp) exposes a launcher for a process-lifetime
dual-mode DLL. reLink closes the field browser or returns title Options to its
stock category list before the first visible frame. Launching from Mods
with a controller starts a virtual pointer. Mouse movement leaves the
pointer and any drag alone. Back, a mouse button press, or scrolling
returns the controller to gameplay and leaves the editor open. Closing
the window, losing focus, or a rendering timeout also ends capture.
Reopen from Mods with a controller or use the optional editor button
to start another session. The lower-right guide uses game widgets.

For Win32 and Dear ImGui, include [ImGuiOverlay.hpp](../sdk/ImGuiOverlay.hpp)
in the mod. In `RF_StartDual`, pass persistent strings and the package ID.

```cpp
using Editor = rf::ImGuiOverlay;
Editor::Register(host,L"example",L"Example",L"Team",L"1.0",L"graphics",
                 L"Open Editor",L"Open the editor with the current input device.");
```

Call `Editor::Ready(canDraw)` before skipping a hidden frame. Draw when
`visible || Editor::Requested()`. After the backend frame calls, use
`bool open=Editor::BeginFrame(visible,focused)`. Between ImGui's NewFrame
and Render, draw only when open, pass &open to Begin, optionally call
`Editor::CenterWindow()` inside the main window, and finish with
`Editor::EndFrame(open,visible)`. Forward window messages before hotkeys
through `Editor::Handle(hwnd,msg,wParam,lParam,toggleKey,handler,result)`.
Return result if handled. Signal Ready(false) on shutdown or renderer failure.

For other renderers use `rf::Overlay<MyTag>` and the same Register, Ready,
and Requested methods. With an existing settings page, call Attach(host)
and append Button(id,label,help) to the actions only on success. Older hosts
can still start the mod and use its original hotkey. The host retains no
renderer pointers. See [OverlayUI.h](../sdk/OverlayUI.h) for the C ABI.

#### Editors with several windows

One session covers all windows sharing the same ImGui context and input
surface. Call BeginFrame and EndFrame once per group, including when the
last window closes. Track the open flags passed to ImGui::Begin. A false
return from Begin can mean the window is collapsed or clipped.

```cpp
// visible controls the group outside controller mode. The editor owns
// the persistent open flags and chooses which panels to open on launch.
const bool draw = Editor::BeginFrame(visible, focused);
ImGui::NewFrame();
if (draw) {
    if (mainOpen) {
        if (ImGui::Begin("Editor", &mainOpen)) {
            Editor::CenterWindow();
            drawControls();
        }
        ImGui::End();
    }
    if (paletteOpen) {
        if (ImGui::Begin("Palette", &paletteOpen)) drawPalette();
        ImGui::End();
    }
}
Editor::EndFrame({draw && mainOpen, draw && paletteOpen}, visible);
ImGui::Render();
```

Use `Editor::EndWindows(openCount, visible)` for a dynamic collection.
Count independent interactive windows. Exclude tooltips, background HUDs,
and child panels that cannot stay open by themselves. If closing the main
window should close the entire editor, pass only its open flag. When
reopening, initialize the desired panels once on launch. Separate native
windows or ImGui contexts need their own focus and coordinate routing.

#### Host-controlled input and drawing

The ImGui adapter automatically looks for `RF_GetOverlayBridge` on the
host module. A mod built with this adapter can receive changes to input
policy, button assignments, mouse handoff, and cursor styling through
reLink updates. New operations outside the supported callbacks may require
a newer adapter. Existing binaries can keep using `RF_GetOverlayUI` and
`RF_GetOverlayInput`. An older host still works through the snapshot path.

For another renderer, use `rf::Overlay<MyTag>` and check `HasBridge()`
after Attach. C clients request `RF_OVERLAY_BRIDGE_V1`, validate the size,
version, and three callbacks, and use the same token from the V1 UI service.

1. Supply an `RF_OverlayTarget` with its size, version, context, supported
   mouse button count, and move, button, and release callbacks. Release only
   synthetic inputs and tolerate repeated cleanup. Use null for unsupported
   callbacks. Wheel values are positive right and up. Key commands use Win32
   virtual keys, including modifiers. Return zero for unsupported keys.
   Text uses Unicode code points. Circle and line coordinates are logical
   display units. Without a circle callback, use the toolkit cursor.
2. Call `Input(view, target)` once before processing UI input. It returns
   the same states as Frame. Wait through PENDING. For CURSOR, draw the
   group and call `Finish(openCount, target)` before presenting. A zero
   count releases capture immediately. Never call Frame and Input together.
3. Classify physical mouse events with `Mouse(event)`. Suppress ignored
   events. On HANDOFF, release any virtual drag, restore the physical pointer
   position, forward the event once, and set mouseUsed for the next input
   call. FORWARD passes the event through without ending capture.

Callbacks run synchronously on the caller's thread. Keep the target valid
through each call, allow no exceptions across the ABI, and clean up held
inputs before destroying the renderer. The host never retains the target.
Use the following snapshot fallback when the bridge is unavailable.

```cpp
RF_OverlayView view{width,height,seconds,focused,mouseClickedOrScrolled};
RF_OverlayPointer p{};
switch (Editor::Frame(view,p)) { // Editor is rf::Overlay<MyTag>
case RF_OVERLAY_PENDING: return; // wait for the menu to close
case RF_OVERLAY_CURSOR:
    if (p.visible) movePointer(p.x,p.y);
    updateButtons(p.down,p.pressed,p.released);
    scroll(p.wheel);
    break;
case RF_OVERLAY_RELEASED: cancelDrag(); useNormalMouse(); break;
case RF_OVERLAY_CLOSED: cancelDrag(); hideWindow(); break;
}
```

On Win32, use `rf::OverlayMouseAction(msg,wParam)` to detect a button press
or nonzero wheel delta. Remember the event until the next Frame call.
Ignore mouse movement and button releases during capture. On handoff,
use the physical mouse position for the first click or scroll.

Call Frame once per requested frame, including during the handoff. Call
Close when the window closes. Never synthesize a system mouse event.
The host handles stick acceleration, precision, bounds, button transitions,
the opening press, and disconnection. The old raw service remains available.

### Request the controller cursor from an open editor

An editor already using the ImGui adapter can add this inside its visible window.

```cpp
rf::ImGuiOverlay::CursorButton();
```

The button defaults to **Use Controller Cursor**. Pass a translated label if
needed. It stays hidden without a compatible host or during a session.
Activating it explicitly requests capture without opening or closing Mods.
Back releases the controller and leaves the editor open for another request.

For a custom control, check `Editor::CanRequestCursor()` and call
`Editor::RequestCursor()` on activation from the drawing thread.
For C clients, resolve the optional `RF_RequestOverlayCursor` export using
`RF_RequestOverlayCursorFn` and pass `RF_OVERLAY_UI_V1`. Keep the editor
visible while pending, use the normal frame and end calls, and leave the
editor usable on rejection. Zero means the host declined the request.

### Temporarily route input to a mod overlay

Resolve `RF_GetOverlayInput` on the host module using
[OverlayInput.h](../sdk/OverlayInput.h) and request `RF_OVERLAY_INPUT_V1`.
Hide the launch button on older hosts. Check the table size and version.
Call `begin` on the menu thread only when the player activates the button.
A zero token means capture is unavailable. Keep the menu usable in that case.

Use `sample` on each frame the overlay draws. It returns the first controller's
XInput state before suppression. Ignore the opening press until release.
A disconnected device has `connected == 0`. A failed sample ends ownership.
When the overlay owns input, reLink pauses menu shortcuts and passes window
messages through to the mod. Handle keyboard and pointer input in the mod's
window handler and forward unrelated messages. Check `active` without renewing
the token there. Call `end` on close, rendering failure, or teardown. A token
expires after eight seconds without a sample. Never resume an expired session
without a new user action.

## Register a page from a process-lifetime module

Use [SettingsPage.h](../sdk/SettingsPage.h) when a native module already
owns its settings and needs to persist them itself. The host supplies the
editor, validates choice indices, and publishes successful changes through
the existing RF_API. Manifest pages and RF_GetAPI version 1 are unchanged.

Import RF_RegisterSettingsPage from the matched host or resolve that export
as RF_RegisterPage. Call once at startup before the first discovery pass.
Registration only checks and retains immutable static descriptors. It does
not call the read or save functions during registration. The module, its
strings, and callbacks must remain loaded until process exit. Use a manifest
for a hot-reloadable plugin. Registration returns zero for invalid, duplicate,
or late requests. Serialize registration with startup and discovery.

```cpp
#include "SettingsPage.h"

static const wchar_t* const states[] = {L"Off", L"On"};
static const RF_PageField fields[] = {
    {L"guide", L"Show Guide", L"Display the guide.", RF_PAGE_TOGGLE, states, 2, 1}
};
static int guide = 1; // Session-only example
static const RF_SettingsPage page = {
    sizeof(RF_SettingsPage), RF_SETTINGS_PAGE_V1, L"example.guide", L"Guide",
    L"Guide preferences.", L"Example", L"1.0", L"ui", fields, 1, 1,
    [](int* out, uint32_t) { out[0] = guide; return 1; },
    [](const int* before, const int* after, uint32_t) {
        if (guide != before[0]) return 0;
        guide = after[0];
        return 1;
    }
};
// During startup, check RF_RegisterSettingsPage(&page) for success.
```

The host prefixes page IDs with @. Read the example through RF_API as
`@example.guide` and `guide`. IDs use ASCII letters, digits, dots, underscores,
and hyphens, up to 40 characters. The framework and compatibility IDs are
reserved. Up to 64 pages can register. A page has 1 to 128 fields with 2 to 16
choices each. Choice labels are at most 24 UTF-16 units. All indices start at
zero. Use two choices for toggles. Dropdowns publish the selected string.

List preferences first. The read callback fills their saved indices at
discovery. The save callback receives the whole previous and proposed
preference arrays, including on Reset All. Validate stale values and commit
atomically. Return zero to reject without publishing. RF_PAGE_RESTART keeps
the prior active value until restart. Callbacks are synchronous. Never throw,
retain borrowed buffers, or reenter discovery.

Actions follow preferences and are excluded from resets and RF_API reads.
Their callback receives -1 for a query or the selected choice for an edit.
Return the displayed choice index or -1 on failure. Optionally write updated
help into the supplied buffer. Set bit i of folderMask to request a folder
before choice i, or immediateMask to skip its restart confirmation.
RF_PAGE_TITLE_LAST hides the final action choice outside the title menu.

## Add optional support to an existing DLL

Keep the mod's loader and call the helper from its game-thread startup
function outside `DllMain`. Use the mod ID and setting keys from the manifest.

```cpp
#include "reLink.hpp"

void Configure() {
    rf::Mod mod("example.optional");
    int detail = mod.Get("detail", 3);
    // Pass detail to the mod's usual initialization code.
}
```

The [Optional Client](../examples/OptionalClient/OptionalClient.cpp) uses
this pattern in an existing `InitializeASI` entry point. Its fallback is 3.
With the [example manifest](../examples/OptionalClient/reLink.json)
installed, the default is 6. A saved choice wins. The example writes the
result to the Windows debugger.

- The constructor checks already loaded `reLink.dll` and
  `D3DCompiler_43.dll` beside the game, in that order. It never loads a
  provider. Construct after the provider has initialized. If you already
  have its handle, pass `rf::Connect(handle)` as the second argument.
- `Connected()` reports a compatible provider. It cannot tell whether the
  mod has a settings page. Missing providers, pages, keys, and mismatched
  types return your fallback. Use the mod's existing configuration value
  as the fallback to preserve standalone behavior.
- Use `bool` for toggles, checkboxes, and switches. Use `int` for integer
  ranges and `float` or `double` for fractional ranges. V1 transports
  decimals using invariant text in RF_STRING. The C++ wrapper validates
  the entire value. Read text and single selections with `std::string` (UTF-8)
  or `std::wstring`. String literal fallbacks return owned
  strings. The slider value is the actual number. Restart settings expose
  the running value until a fresh launch.
- Standalone mods keep their own loading mechanism. To try the sample
  using the framework's [optional ASI adapter](Compatibility.md), install
  the example manifest with `plugin.asi`. Omit the management block if
  your loader already starts the mod. Never load the same DLL twice.

## Build a managed plugin

[Live Client](../examples/LiveClient/LiveClient.cpp) uses the host passed
to it. Its [manifest](../examples/LiveClient/reLink.json) declares a
live toggle and opts into hot activation.

```cpp
#include "reLink.hpp"

class Hints {
    bool enabled{};
public:
    bool Start(rf::Mod& mod) {
        enabled = mod.Get("hints", false);
        return mod.Watch<bool>("hints", [this](bool on) { enabled = on; });
    }
    void Stop() noexcept { enabled = false; }
};

RF_PLUGIN("example.live", Hints)
```

Use the macro once in one source file. It supplies the existing `RF_Start`
and `RF_Stop` exports. Each activation creates a fresh client. Returning
false or throwing during Start rolls back subscriptions and calls Stop
before destroying the client. Keep Stop safe after partial initialization.
The framework may keep a stopped DLL mapped and may exit without calling Stop.

### Subscription lifetime

- Read the initial state with Get. Watch listens for subsequent live
  updates to the named key. It returns false for a missing or mistyped
  field or a failed subscription. A page can mix live and restart fields.
  Only fields marked `"apply": "live"` send notifications.
- Callbacks run synchronously on the game thread. Keep them short and
  avoid throwing. `mod.Clear()` unsubscribes all callbacks for this client,
  including when called inside a callback.
- Managed plugins retain the client until stop and remove subscriptions
  before calling the mod's Stop. Independent DLLs must own the Mod for
  as long as they want updates and destroy it on the game thread before
  unloading the DLL or provider. Avoid globals that run this cleanup
  during loader teardown.
- Existing `rf::Read`, the C API, and the [explicit plugin interface](Management.md#native-plugins)
  remain supported. Use those interfaces for custom lifecycle needs.
  The macro targets ordinary settings plugins. Early archive handlers
  and shared UI extensions have separate SDKs.

## Try the examples

Run `TestBatch.cmd` or compile from the repository root using an x64
Visual Studio developer prompt and a writable build directory.

```bat
cl /std:c++17 /EHsc /LD /Isdk examples\OptionalClient\OptionalClient.cpp /link /OUT:build\OptionalClient.asi
cl /std:c++17 /EHsc /LD /Isdk examples\LiveClient\LiveClient.cpp /link /OUT:build\LiveClient.dll
```

The batch produces the normal binaries under `build\SdkSamples`. Copy
`OptionalClient.asi` as `plugin.asi` and `LiveClient.dll` as
`reLinkPlugin.dll`, each in a separate folder with its own example
manifest under `End\Binaries\Win64\reLink\Mods`. The batch also builds
instrumented test copies under the loader filenames. Use the normal
binaries for distribution. Never ship test state, approvals, or player data.

Check the installed examples in **Options → Mods**. ASI toggles need a restart.
Toggle Hints while Live Client is active, disable the plugin and enable it
again. Inspect the debugger for the initial value, each live change, and stop.

## Registered page controls

In [SettingsPage.h](../sdk/SettingsPage.h) combine RF_PAGE_TOGGLE with
RF_PAGE_CHECKBOX or RF_PAGE_SWITCH. Combine RF_PAGE_DROPDOWN with
RF_PAGE_RADIO for two to six mutually exclusive rows. Add
`RF_PAGE_CONFIRM_NONDEFAULT` to a preference to ask before saving a
different, nondefault value. Cancel leaves the original value intact.
Reset All keeps its single confirmation. For a one-press action, use
RF_PAGE_DROPDOWN | RF_PAGE_BUTTON on an action row with one label,
count 1, and initial 0. Return 0 on success. A query with -1 must have
no side effects. Perform the action only when invoked with 0. Reset All
does not run actions. Descriptor sizes and existing flags are unchanged.

### Bind an action to a shortcut

Append a keyboard or controller row after the preferences in a static
`RF_SettingsPage`. Both can call the same action with separate bindings.
The ABI and page size are unchanged. Older hosts reject unknown flags,
so retry registration without these rows and keep your previous input
handler enabled only on that fallback path.

```cpp
// LoadBinding, SaveBinding, and ToggleEditor belong to the example mod.
int Shortcut(int code, const wchar_t*, wchar_t*, uint32_t) noexcept {
    if (code == RF_HOTKEY_READ) return LoadBinding();
    if (code == RF_HOTKEY_PRESS) { ToggleEditor(); return 0; }
    return SaveBinding(code) ? code : -1;
}
const RF_PageField shortcut{L"editorKey", L"Editor Shortcut", L"Open the editor.",
    RF_PAGE_KEYBOARD, nullptr, 0, VK_INSERT, Shortcut};
```

Return the live code cheaply from memory. reLink queries it on input,
checks for conflicts, and saves only confirmed assignments or explicit
row resets. Zero clears a binding. Keyboard codes combine a Windows
virtual key with optional `RF_KEY_CTRL`, `RF_KEY_SHIFT`, and `RF_KEY_ALT`.
Use `RF_PAGE_CONTROLLER` for one or two physical `RF_PAD_*` buttons ORed
together. The dialog waits for release, honors the game's Back mapping,
and cancels after 15 seconds or loss of focus. Escape cancels and Backspace
clears. For a controller row, tap Back to cancel or hold it for one second
and release to clear.

For keyboard rows, reLink shows Rebirth's key icons where available and
falls back to the text label for the entire shortcut. At confirmation it
checks an unmodified key against both keyboard columns in the current
game settings. A match names the game action when possible. Cancel is
selected first. Apply saves only the mod shortcut and leaves the game's
bindings intact. Modified shortcuts, mouse buttons, controller inputs,
and unavailable game mappings get no game conflict warning. A shortcut
can still affect gameplay even if no warning appears.

Gameplay matching never waits for a second button. The first sample with
both buttons down fires the action in either order. Avoid common gameplay
actions because normal controller input still reaches the game. reLink
rejects duplicate assignments and single buttons that overlap registered
chords. It cannot detect private shortcuts in other mods.
Dispatch runs on the game thread. Queue renderer work on its owning thread.

### Action column

A one-press button displays its action label with a checkmark. Use a
short verb such as **Apply** or **Create**. The generic **OK** caption
displays as **Apply**. An action with a visible folder picker choice
gets a folder glyph automatically. Direct folder pickers show **Browse...** with one folder glyph. For an action
that opens Explorer itself, set `RF_PAGE_OPEN_FOLDER` on the action
field. This optional flag only changes the glyphs. The provider still
owns the callback. Older hosts that reject unknown flags require the
original descriptor. Nested links display a chevron. Dynamic pages
load only when opened.

## Dynamic pages

For a searchable dropdown with icons, create an `RF_IconSearchRow`.
Set `base.kind` to `RF_NODE_ICON_SEARCH` and fill the other base fields
as for `RF_NODE_SEARCH`. Supply one entry per choice in `icons`, either
a [native key](NativeIcons.md) such as `native:U_Icon_Materia_Green` or
`nullptr`. Call `emit(context, &row.base)`. The host copies labels and keys
and preserves their original indices when filtering. Use this extension
only with a host supporting it.

Keep your static V1 page. To add a branch, embed a copy as the first member of
[`RF_SettingsPageV2`](../sdk/SettingsPage.h), set the base size to
`sizeof(RF_SettingsPageV2)` and its version to `RF_SETTINGS_PAGE_V2`.
Pass `&descriptor.base` to your usual registration function. All descriptors
must live for the process. A client supporting older hosts may try its original
V1 page if V2 registration fails.

- `describe` receives an empty path at the branch root, then slash-separated
  row IDs. Emit links with zero choices. Give each sibling a unique stable
  ASCII ID of 1-64 letters, digits, dots, hyphens, or underscores. Each row
  is copied before emit returns. Stop if it returns zero. Limit the branch
  to eight levels including its root and 512 rows per page. Empty or invalid
  pages leave the previous page available.
- Emit a checkbox with two choices, a dropdown, slider, or searchable
  list with 2–512 choices. Pass the default, saved, and active
  zero-based indices. Labels and choices allow 64 characters, help allows 160.
  Return RF_TREE_OK and add RF_TREE_RESET only for pages supporting Reset All.
- `change` receives the path, field ID, and new index. Index -1 restores
  inheritance. A null ID requests a reset of just that subtree. Validate
  against the displayed options, save atomically, and return 1 on success.
  The editor asks for the page again. Keep IDs and choice ordering stable
  during an edit. The provider owns persistence and application.
- Omit `pending` for live changes. Otherwise it reports whether this branch
  has any saved changes awaiting restart, even after leaving the branch.
  Keep this callback cheap. Callbacks run synchronously on the menu thread
  and must not throw. Root Reset All still applies to V1 preferences only.
  Generated rows stay out of the V1 read and subscription interfaces.

### C++17 helper for generated settings

[DynamicSettings.hpp](../sdk/DynamicSettings.hpp) wraps the existing V2 ABI.
Include it alongside SettingsPage.h. Supply an ordinary registered base page
with at least one preference, then register the returned descriptor once.

```cpp
#include "DynamicSettings.hpp"

static float scale = 1.f;
static bool BuildControls(const std::wstring& path, rf::DynamicRows& rows) {
    if (path.empty()) return rows.Link(L"view", L"View", L"Adjust the view.");
    if (path != L"view") return false;
    return rows.Number(L"scale", L"Scale", L"Adjust the scale.",
        rf::NumberChoices(scale, 1.f, .05, .5f, 2.f), scale, 1.f,
        [](float value) { scale = value; return true; });
}
// Given a process-lifetime RF_SettingsPage named basePage
static const auto page = rf::DynamicPage<BuildControls>::Make(basePage, L"More settings");
// Pass &page.base to the host registration function.
```

Use a distinct builder per page. Loop over your model and call Link, Toggle,
Choice, or Number with stable V2 IDs. Setters report success and run on the
menu thread. Capture durable keys by value and reject stale edits. Build
from a snapshot if another thread owns your data. The helper retains the
last successfully described page's setters. A single reset uses the initial
value. Subtree reset and restart tracking require the lower-level API.

NumberChoices accepts int, float, or double. Specify a positive step and
optional inclusive bounds. Open or large ranges use a moving window of up
to 254 ticks each way. The exact current and default values are included.
Skip empty results for invalid or unusable ranges. A custom ordered vector
of 2–512 values also works. Emit separate rows for vector components.

The helper treats edits as live updates to the supplied model. For expensive
work, edit a draft, label it clearly, and put Apply and Discard actions on
the base page. The provider owns its draft, validation, persistence, and
handoff to any worker. Reopen the branch to refresh external changes.

### Tabs for sibling pages

Use `RF_TabbedSettingsPage` to present a set of links as tabs. The same
links work in the ordinary list on older hosts. Choose the pages that
request tabs by path. Supply stable IDs, labels, and help text through
the usual `RF_NODE_LINK` rows. For example, a root with links named
Audio, Display, and Interface can open `audio`, `display`, and `ui`.

```cpp
// settings is a static RF_SettingsPageV2 with a working link tree.
static const RF_TabbedSettingsPage sections=[] {
    RF_TabbedSettingsPage page{{settings, nullptr},
        [](const wchar_t* path) -> int { return !*path; }};
    page.base.base.base.size=sizeof(page);
    return page;
}();
// In startup code with an RF_RegisterPage callback
return registerPage(&sections.base.base.base) || registerPage(&settings.base);
```

For optional icons, replace `nullptr` with the row style callback below.
Text-only and illustrated links can share a strip. A sprite that cannot
load leaves its label in place. Invalid icon keys still fail validation.
An existing styled provider can wrap its static descriptor and try the
original styled registration if the host declines the larger size.

The strip needs at least two links and no values or scoped Reset All on
the link page. Each destination must describe a nonempty page. Omit links
to unavailable destinations. The host opens the first tab and keeps one
strip visible through its descendants. Other link pages within that branch
stay lists. Destinations are described on demand. Switching discards the
old navigation branch and remembers its top-level selection by row ID.
Back at a tab root returns to the page that opened the strip.

The host fits up to five tabs across the strip. Longer sets scroll
horizontally. Emit all links in display order without dividing them into
pages. Scrolling the strip alone leaves the current destination and its
settings in place.

### Native row icons and mixed live settings

Wrap the V2 page in `RF_StyledSettingsPage`, set `base.base.size` to
`sizeof(RF_StyledSettingsPage)`, and register `&page.base.base`. Keep the
V2 version. If the host declines, retry with the original V2 descriptor
and its original size.

The host calls `style(path, id, out)` during row emission. Set `out->icon`
to a native catalog key such as `L"native:U_Icon_PhysicalAttack"` for a
label icon. The string must survive until emission returns. Set
`RF_ROW_DIVIDER_BEFORE` in `out->flags` for a line above a row without
adding a navigation stop. Use `RF_ROW_SWITCH` on `RF_NODE_CHECK` for a
one-press On/Off switch. On a page with a `pending` callback, use
`RF_ROW_LIVE` for values your change callback applies immediately. Report
identical saved and active indices for those values, including after resets.
Leave link rows and restart-only values without the live flag.
