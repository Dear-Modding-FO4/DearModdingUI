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

PNG and JPEG use the host file-image service. GIFs use their own frame delays and loop
count. Images are centred and scaled down to the available width and the MCM
690 by 400 display bounds. A GIF is limited to 4096 frames, 8192 pixels per axis,
64 MiB on disk and 64 MiB of retained RGBA frames after adjacent duplicates are
combined. Page changes release the decoded frames and textures.

Existing MCM configs can keep their `libName` and `className` entries. To prepare a
decorative SWF library, use Python 3, Java and a portable FFDec installation:

```powershell
python tools/export-mcm-media.py C:\Tools\ffdec\ffdec.jar .\lib.swf .\DMUI
```

Install the resulting folder as `Data/MCM/Config/<libName>/DMUI/`. The bridge
looks for `<className>.png`, `.gif`, then `.jpg` there. Static sprites export as
lossless PNGs and multi-frame sprite timelines as GIFs. The original SWF stays
available to MCM. Interactive ActionScript and script-driven animation require
their original Scaleform runtime. The exporter is an authoring tool and is not
needed on the player's PC.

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
resolving `$KEY` text through the host's `resolveText`, then the game's translation table, which holds
F4SE's plugin-named files. Page activity refreshes values and emits
MCM's menu and setting-change events at mod boundaries.

Health receives parser diagnostics plus the actionable faults found afterward: unsupported
runtime actions and undeclared persisted settings. The preview accepts
`DMUI_PREVIEW_MCM_INSTALLED=0` and `DMUI_PREVIEW_GAME_LOADED=0` for the missing-MCM and main-menu
states.
