# MCM compatibility module

`dmui-mcm` maps Mod Configuration Menu configurations onto the settings vocabulary in `Client.h`.
It is a static library used by `dmui-tests`, `dmui-preview`, and the `DearModdingUI-MCM` plugin;
the host links no MCM or JSON code.

| Path | Owns |
|---|---|
| `include`, `src` | Pure parsing, mapping, value caches, conditions, and page binding; no game or F4SE headers |
| `adapters` | Text and image rows drawn through the client API |
| `runtime` | The bridge plugin and game-facing adapters; the only F4SE dependency |

The bridge supplies the animation decoders and file operations from `src/Platform`.
The MCM library has no dependency on GDI+ or zlib.

## Contracts

- **Total parsing.** `ParseConfig` and `LoadConfig` are `noexcept`: third-party JSON failures are
  diagnosed and skipped, never thrown.
- **Localization.** Mod text and bridge text resolve separately. An optional resolver translates exact
  `$KEY` display text from the mod, including HTML text nodes, against the config-folder owner, then
  the game's translation table. Text
  the bridge writes itself (fallback labels, availability reasons, page notes) is a `Support::Message`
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

With `libName` and `className`, the bridge opens the installed
`Data/MCM/Config/<libName>/lib.swf` and renders the named MovieClip in memory.
It supports uncompressed and zlib-compressed SWFs, solid vector fills and curved outlines,
32-bit lossless bitmap fills and frame-driven placements. The original library
supplies the pixels, placement and frame timing. Script-driven clips and more
complex Flash artwork still require Scaleform. If the library is missing or the clip
cannot be decoded, the bridge looks for `DMUI/<className>` beside the library,
trying `.png`, `.gif`, `.jpg`, `.jpeg`, `.bmp`, `.dds`, `.tif` and `.tiff` in that order.
To export loose copies with JPEXS Free Flash
Decompiler, run `python tools/ExportMCMMedia.py <ffdec.jar> <lib.swf> <new DMUI folder>`.

To check a local menu that uses only MovieClips, set `DMUI_TEST_NATIVE_MCM_CONFIG`
to the path of its `config.json` before running `dmui-tests`. The test decodes each
distinct symbol from the installed SWF.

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
resolving `$KEY` text through the host's `resolveText`, then the game's translation table, which holds
F4SE's plugin-named files. Page activity refreshes values and emits
MCM's menu and setting-change events at mod boundaries.

Health receives parser diagnostics plus the actionable faults found afterward: unsupported
runtime actions and undeclared persisted settings. The preview accepts
`DMUI_PREVIEW_MCM_INSTALLED=0` and `DMUI_PREVIEW_GAME_LOADED=0` for the missing-MCM and main-menu
states.
