# MCM compatibility module

`dmui-mcm` maps Mod Configuration Menu configurations to `MappedRow`s, and `dmui-mcm-adapter`
draws them as host pages. Both are static libraries linked into `DearModdingUI.dll` and `dmui-preview`;
`dmui-tests` uses `dmui-mcm`. The bridge uses the host only through the client API, except for its
Health row, its sidebar heading, and the **MCM menus** setting.

| Path | Owns |
|---|---|
| `include`, `src` | Pure parsing, mapping, value caches, conditions, and page binding; no game or F4SE headers |
| `adapters` | Client registration and pages drawn through the client API |
| `runtime` | The bridge and its game-facing adapters; the only F4SE dependency |

The MCM library does not depend on `src/Platform` or Scaleform.

## Contracts

- **Total parsing.** `ParseConfig` and `LoadConfig` are `noexcept`: third-party JSON failures are
  diagnosed and skipped, never thrown.
- **Localization.** Mod text and bridge text resolve separately. The bridge checks the menu's own
  translations first, then the config folder's translations and finally the game's translation table.
  The bridge's own text (fallback labels, availability reasons, page notes) is a `Support::Message`
  rendered through a `Support::TextCatalog` against the host owner `DearModdingUI`; the library
  defaults to English and the runtime passes the host catalog. Identities, bindings, stored
  values, action arguments, diagnostics, and logs are never translated. Missing keys stay visible with
  bounded diagnostics.
- **MCM fidelity.** Text markup, slider ranges and quantization, `dropdownFiles` enumeration, and
  keybind matching follow the shipped MCM widgets, not the core settings API's conventions.
- **Snapshots.** `ValueSource::Read` returns a generation-stamped ready, pending, missing, or failed
  snapshot and never dispatches. Async sources discard completions older than their generation.
  Unready rows draw the typed default, disabled.
- **Game thread.** Every Papyrus VM operation goes through the `TaskScheduler` boundary.
- **Conditions fail open.** Unresolvable dependencies keep content visible and add a page diagnostic;
  no unresolved state is replaced with a configured default. A group that no row on the page controls
  is off, as in MCM, because authors use one to hide rows.
- **Reset values** come from the mod's `Config\<mod>\settings.ini`. Rows without a declared default
  have no reset button.

## FallUI menu translations

When a root content row declares `$fallUILanguageFile`, the bridge reads the menu's
tab-separated translations in the game language, with English fallback for each key.
It handles standalone `$Key` labels and inline references such as `- ${Key}` in display
text, including HTML text nodes. The `$text` and `$help` fields can supply keys for
literal captions and descriptions. Menus that set `$translateOnlyTextWith$` to `false`
can also translate a label such as `Time format` using `$Time_format`.

`LoadConfig` takes the language and UTF-8 file reader from the runtime. It accepts tables
under the declaring menu's `Translation` folder and the older `Interface/<mod>/Translation`
layout. `ParseConfig` reads no files.

The host and bridge read one `$Key` and value per line, separated by a tab.
Consecutive separator tabs count as one. Spaces around the key are ignored,
but spaces in the value are preserved. Legacy files can use spaces instead
when a line has no tab. The last valid entry for a key wins within each file.
Empty or malformed entries never replace a fallback. A warning summarizes
rejected and duplicate entries and identifies the first affected line.

## Images

For an image row's `libName` and `className`, the game's Scaleform opens the installed
`Data/MCM/Config/<libName>/lib.swf` and draws the named clip into a texture DMUI shows.
Timelines, masks, fonts and script-driven clips play as they do in MCM. Clips render
at display size. A clip with no artwork leaves its row empty.
Images are centered and scaled to fit the row, up to twice their original size.

`GameMovieClip` advances the movie in UI tasks and renders it inside the page's drawing
callback, while the game's UI pass has a Scaleform frame open. Scaleform output is
premultiplied; a compute pass converts it to the straight alpha the host expects.
Clips open with a copy of the game's image loader, which creates no bitmaps outside menus.

## Writing values

| Family | Path |
|---|---|
| `kGlobal` | assign `TESGlobal::value` |
| `kProperty` | write the Papyrus property slot |
| `kModSetting` | `root.mcm.SetModSetting*` with native readback, or `MCM.SetModSetting*` without MCM |

Every accepted write to a control with an `id` raises `OnMCMSettingChange`.
MCM is part of the pause menu, so some mods apply a change when that menu closes. When DearModdingUI closes
after such a write and the pause menu is not open, the bridge sends scripts that close event for `PauseMenu`.

Buttons have no value, dirty state, or reset. The runtime executes
`CallFunction`, `CallGlobalFunction`, and `CallExternalFunction`; console-command and event actions
are disabled. An action with an unreadable argument is dropped rather than called without it.
`{value}` keeps its source's type. Select a hotkey to record a new combination in the host's key capture.
Its clear button removes the binding and Escape cancels the edit. The bridge checks the saved bindings as well as
MCM's live registry so a mod that is currently disabled keeps its shortcuts.

## Runtime

The host's `src/Main.cpp` calls `Bridge::Initialize` while plugins load and forwards F4SE messages to
`Bridge::HandleMessage`. The bridge does nothing when **MCM menus** is off. It also stands aside when
the separate `DearModdingUI-MCM.dll` of 0.2 is loaded, because both would run the same hotkeys; Health
then asks the player to remove it.

When `mcm.dll` is absent, `Standalone` provides the `MCM` script functions, reads and writes the same
`Settings\<mod>.ini` and `Keybinds.json` files, and runs hotkeys. When it is loaded, MCM owns all three. At
`kGameLoaded` it registers each valid `Data\MCM\Config\*\config.json` as an independent client,
resolving any keys missing from the menu through the host's `resolveText` and then the game's
translation table. The bridge asks the game to load the config folder's matching
`Interface/Translations` file before resolving its keys. The bridge reads a page's values,
including hidden condition controls, on the first draw after activation or a save load.
It replaces MCM's native `RefreshMenu` to reread the open page, and still refreshes MCM's own menu.
Menu open and close events follow mod boundaries, not individual page changes.

At registration, `pluginRequirements` checks the active regular and light plugins, not files
on disk. A missing menu requirement replaces the whole menu with one explanation. A missing
page requirement affects only that page. `hideIfMissingReqs` hides the affected menu or page
instead, and `messageIfMissingReqs` adds the author's localized guidance to a visible notice.
The bridge checks `minMcmVersion` against the version code when F4SE reports one for `F4MCM`.
Offline scans leave these runtime requirements unevaluated.

Health receives parser diagnostics plus the actionable faults found afterward: unsupported
runtime actions and undeclared persisted settings.
