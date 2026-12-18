# MCM compatibility module

`dmui-mcm` maps Mod Configuration Menu configurations onto the settings vocabulary in `Client.h`.
It is a static library used by `dmui-tests`, `dmui-preview`, and the `DearModdingUI-MCM` plugin;
the host links no MCM or JSON code.

| Path | Owns |
|---|---|
| `include`, `src` | Pure parsing, mapping, value caches, conditions, and page binding; no game or F4SE headers |
| `adapters` | Consumer rendering through stable `dmui::ui` calls (`AttachTextRendering`) |
| `runtime` | The bridge plugin and game-facing adapters; the only F4SE dependency |

## Contracts

- **Total parsing.** `ParseConfig` and `LoadConfig` are `noexcept`: third-party JSON failures are
  diagnosed and skipped, never thrown.
- **Localization.** Mod text and bridge text resolve separately. The bridge checks the menu's own
  translations first, then the config folder's translations and finally the game's translation table.
  The bridge's own text (fallback labels, availability reasons, page notes) is a `Support::Message`
  rendered through a `Support::TextCatalog` against the host owner `DearModdingUI`; the library
  defaults to English and the runtime plugin passes the host catalog. Identities, bindings, stored
  values, action arguments, diagnostics, and logs are never translated. Missing keys stay visible with
  bounded diagnostics.
- **MCM fidelity.** Text markup, slider ranges and quantization, `dropdownFiles` enumeration, and
  keybind matching follow the shipped MCM widgets, not the core settings API's conventions.
- **Snapshots.** `ValueSource::Read` returns a generation-stamped ready, pending, missing, or failed
  snapshot and never dispatches. Async sources discard completions older than their generation.
  Unready rows draw the typed default, disabled.
- **Game thread.** Every Papyrus VM operation goes through the `TaskScheduler` boundary.
- **Conditions fail open.** Unresolvable dependencies keep content visible and add a page diagnostic;
  no unresolved state is replaced with a configured default.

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

## Writing values

| Family | Path | Raises `OnMCMSettingChange` |
|---|---|---|
| `kGlobal` | assign `TESGlobal::value` | no |
| `kProperty` | write the Papyrus property slot | no |
| `kModSetting` | `MCM.SetModSetting*` through the Papyrus VM | yes |

Buttons are `SettingsActionRow`s with no value, dirty state, or reset. The runtime executes
`CallFunction`, `CallGlobalFunction`, and `CallExternalFunction`; console-command and event actions
are disabled rather than ignored. Hotkeys are read-only, because MCM dispatches from its own
in-memory map.

## Runtime plugin

`DearModdingUI-MCM` detects MCM at `kPostPostLoad` by checking whether `mcm.dll` is loaded. At
`kGameLoaded` it registers each valid `Data\MCM\Config\*\config.json` as an independent client,
resolving any keys missing from the menu through the host's `resolveText` and then the game's
translation table. The bridge asks the game to load the config folder's matching
`Interface/Translations` file before resolving its keys. The bridge reads a page's values,
including hidden condition controls, on the first draw after activation or a save load.
Menu open and close events follow mod boundaries, not individual page changes.

At registration, `pluginRequirements` checks the active regular and light plugins, not files
on disk. A missing menu requirement replaces the whole menu with one explanation. A missing
page requirement affects only that page. `hideIfMissingReqs` hides the affected menu or page
instead, and `messageIfMissingReqs` adds the author's localized guidance to a visible notice.
The bridge checks `minMcmVersion` against the version code when F4SE reports one for `F4MCM`.
Offline scans leave these runtime requirements unevaluated.

Health receives parser diagnostics plus the actionable faults found afterward: unsupported
runtime actions and undeclared persisted settings. The preview accepts
`DMUI_PREVIEW_MCM_INSTALLED=0` and `DMUI_PREVIEW_GAME_LOADED=0` for the missing-MCM and main-menu
states.
