# MCM compatibility module

`dmui-mcm` maps Mod Configuration Menu configurations onto the settings vocabulary in `Client.h`.
It is a static library used by `dmui-tests`, `dmui-preview`, and the `DearModdingUI-MCM` plugin;
the host links no MCM or JSON code.

| Path | Owns |
|---|---|
| `include`, `src` | Pure parsing, mapping, value caches, conditions, and page binding; no game or F4SE headers |
| `adapters` | Text and image rows drawn through the client API |
| `runtime` | The bridge plugin and game-facing adapters; the only F4SE dependency |

The bridge supplies the GIF decoder and file operations from `src/Platform`, and draws
library clips with the game's Scaleform. The MCM library depends on neither.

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

## Photos and animations

A bridge image row can load a loose photo or GIF relative to its mod's MCM config folder.
For example, place `preview.gif` under `Data/MCM/Config/MyMod/images/` and include
this entry in the page's `content` array:

```json
{ "type": "image", "imagePath": "images/preview.gif" }
```

The bridge uses `Client::LoadImageFile()` for PNG, JPEG, BMP, TIFF, DDS and single-frame
GIFs. The host reads only the first frame of a GIF, so the bridge checks the frame
count on a worker thread and plays animated GIFs with their own delays and loop
counts. Images are centred and scaled to fit the row. Larger artwork can scale up
to twice its original size. A GIF is limited to 4096 frames, 8192 pixels per axis,
64 MiB on disk and 64 MiB of retained RGBA frames after adjacent duplicates are
combined. Page changes release the decoded frames and textures.

With `libName` and `className`, the game's Scaleform opens the installed
`Data/MCM/Config/<libName>/lib.swf` and draws the named clip into a texture DMUI shows.
Timelines, masks, fonts and script-driven clips play as they do in MCM. The clip is drawn
at the size shown, so text stays sharp. A clip with no artwork leaves its row empty.
If the library is missing or the game cannot open the clip, the bridge looks for
`DMUI/<className>` beside the library, trying `.png`, `.gif`, `.jpg`, `.jpeg`, `.bmp`,
`.dds`, `.tif` and `.tiff` in that order.

`GameMovieClip` advances the movie in UI tasks and renders it inside the page's drawing
callback, while the game's UI pass has a Scaleform frame open. Scaleform output is
premultiplied; a compute pass converts it to the straight alpha the host expects.
The game's image loader makes no bitmaps outside menus, so clips open with a copy that
always does. Otherwise their pictures would be flat rectangles with the game unpaused.

## Writing values

| Family | Path | Raises `OnMCMSettingChange` |
|---|---|---|
| `kGlobal` | assign `TESGlobal::value` | no |
| `kProperty` | write the Papyrus property slot | no |
| `kModSetting` | `root.mcm.SetModSetting*` with native readback | yes |

If the main menu movie has no MCM API, the bridge uses the Papyrus dispatcher for mod settings.

Buttons are `SettingsActionRow`s with no value, dirty state, or reset. The runtime executes
`CallFunction`, `CallGlobalFunction`, and `CallExternalFunction`; console-command and event actions
are disabled. Select a hotkey to record a new combination. Tab clears the binding
and Escape cancels the edit. The bridge checks the saved bindings as well as
MCM's live registry so a mod that is currently disabled keeps its shortcuts.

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
