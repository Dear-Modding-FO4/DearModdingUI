<div align="center">

<img src="assets/Cover.jpg" alt="DearModdingUI" width="640">

# DearModdingUI

**A shared Dear ImGui settings menu and overlay host for Fallout 4 mods.**

[![CI](https://img.shields.io/github/actions/workflow/status/Dear-Modding-FO4/DearModdingUI/xmake.yml?branch=main&style=for-the-badge&label=CI&logo=githubactions&logoColor=white)](https://github.com/Dear-Modding-FO4/DearModdingUI/actions/workflows/xmake.yml)
[![Release](https://img.shields.io/github/v/release/Dear-Modding-FO4/DearModdingUI?style=for-the-badge&label=release&color=orange)](https://github.com/Dear-Modding-FO4/DearModdingUI/releases/latest)
[![License](https://img.shields.io/badge/license-GPL--3.0-blue?style=for-the-badge)](LICENSE)

</div>

## Requirements

| Component | Requirement |
|---|---|
| **Fallout 4** | OG **1.10.163**, NG **1.10.984**, or AE **1.11.240**. One binary supports all three runtimes. |
| **[Fallout 4 Script Extender (F4SE)](https://f4se.silverlock.org/)** | Matching version for your game runtime. |
| **[Address Library for F4SE](https://www.nexusmods.com/fallout4/mods/47327)** | Matching database for your game runtime. |

## Installation and use

Install the package from [Releases](https://github.com/Dear-Modding-FO4/DearModdingUI/releases/latest)
with Mod Organizer 2 or Vortex, or extract it into Fallout 4's `Data` folder.
It also shows menus made for Mod Configuration Menu (MCM), with or without MCM installed.
Turn this off with **MCM menus** in Settings. Remove the separate DearModdingUI-MCM mod from older versions.

Press **End** to toggle the menu. **Escape** cancels an active edit, dismisses a
dialog, or closes the menu. The built-in Settings page controls appearance and
sidebar layout; Health provides host and client diagnostics.

**Preset** in Settings changes the look of the whole menu: Default, Light, Pip-Boy, or Fallout.
To add your own, copy a file in the `Presets` folder and [edit it](data/F4SE/Plugins/DearModdingUI/Presets/README.md).

| File under `Data\F4SE\Plugins\` | Purpose |
|---|---|
| `DearModdingUI.toml` | Host settings, including the menu toggle key. |
| `DearModdingUI\imgui.ini` | Saved window state and layout. |
| `DearModdingUI\Presets\` | One `.toml` file for each preset except Default. |

DMUI creates the first two files, and neither is in the release archive. If they or your own presets are
inside the mod's folder, update with Merge in Mod Organizer 2, because Replace deletes them.

## Architecture

| Component | Responsibility |
|---|---|
| **Host** | Shared menu, navigation, controls, rendering, input, fonts, and icons. |
| **Client API** | Versioned C ABI with a header-only C++ wrapper for mods. |
| **MCM bridge** | Shows legacy MCM menus in the host. |
| **Preview** | Desktop program that shows a mod's menu without the game. |

## Mod integration

Mods integrate through the [public API headers](https://github.com/Dear-Modding-FO4/DearModdingUI-API),
also included in the Dear Modding CommonLibF4 fork. The [guide](https://github.com/Dear-Modding-FO4/DearModdingUI-API#guide)
covers settings pages, custom drawing, overlays, and hotkeys. Mods built for ABI 2 work without a rebuild.

`DearModdingUI-Preview` on the [release page](https://github.com/Dear-Modding-FO4/DearModdingUI/releases/latest)
[shows a mod's menu without the game](https://github.com/Dear-Modding-FO4/DearModdingUI-API/blob/main/docs/preview.md).

## Development

See [CONTRIBUTING.md](CONTRIBUTING.md) for prerequisites, building, testing, and packaging.

## License

Licensed under [GPL-3.0](LICENSE). See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)
for dependency and font licenses.