# Contributing to DearModdingUI

## Prerequisites

- Windows 10 or 11 (x64)
- Visual Studio 2022 with the v143 C++ build tools
- [xmake](https://xmake.io/)
- Python 3 (for contract generation and script tests)
- Git with submodule support

## Setting up

Clone the repository, then initialize its submodules:

```powershell
git clone https://github.com/Dear-Modding-FO4/DearModdingUI.git
cd DearModdingUI
git submodule update --init
git -C Depends/commonlibf4 submodule update --init --recursive
```

Skip `--recurse-submodules`: `compat/abi2/host` is release 0.2.7 of this repository, and its own
submodules are not used.

## Building

Configure and build the release binaries:

```powershell
$projectRoot = (Resolve-Path -LiteralPath '.').Path
xmake f -P "$projectRoot" -m release --test-release=n -y
xmake build -P "$projectRoot" -y
xmake package-release -P "$projectRoot"
```

Release builds produce `.Build/packages/DearModdingUI-<version>-release.zip`, with the host DLL,
the ABI 2 compatibility DLL, fonts, translations, and the MCM script.

Package versions come from `plugin_version` in `xmake.lua`.
CI publishes each push to `main` as an `X.Y.Z-dev.N` prerelease and keeps only the newest;
a stable release is published by running the workflow with `release_version`.
Release notes are the matching `CHANGELOG.md` section.
Packaging reads runtime assets from the working tree under `data\F4SE\Plugins`, `data\Interface\Translations`, and `data\Scripts`.

## Local fixtures

The test plugin, test images, MCM test menus, and the ABI 2 test mods live in the
gitignored `fixtures\` folder. When present, xmake includes them in local builds.
With `--test-release=y`, packaging produces one `DearModdingUI-<version>-test.zip`
containing the host, test plugin, and test data. This option requires
local fixtures. CI and public releases do not use them.

## Editor integration

Optional project generation, run from the repository root:

| Editor | Command | Output |
|---|---|---|
| Visual Studio | `xmake project -k vsxmake` | `vsxmakeXXXX\` solution directory. |
| clangd | `xmake project -k compile_commands` | `compile_commands.json`. |

## Repository layout

| Path | Purpose |
|---|---|
| `src\DearModdingUI\`, `include\DearModdingUI\` | Matching `host`, `controls`, `navigation`, `pages`, `settings`, `presentation`, and `localization` components. |
| `src\Platform\`, `include\Platform\` | Native input, UI-pass drawing, external-file, system-font, and game-text adapters. |
| `src\Support\`, `include\Support\` | Shared runtime, bounded-string, task, and health primitives. |
| `mcm\src\`, `mcm\include\` | Game-independent configuration decoding, mapping, and bindings. |
| `mcm\adapters\` | Stable-UI rendering adapters shared by MCM consumers. |
| `mcm\runtime\` | MCM bridge inside the host DLL and its game adapters. |
| `compat\abi2\` | Runs mods built for ABI 2; see its [README](compat/abi2/README.md). |
| `data\F4SE\Plugins\DearModdingUI\Presets\` | Looks for the whole menu; see the [preset keys](data/F4SE/Plugins/DearModdingUI/Presets/README.md). |
| `tests\` | Subsystem suites under `host`, `presentation`, `platform`, and `mcm`; typed helpers under `support`. |
| `tools\preview\` | Desktop host preview and capture support. |
| `tools\build-support\include\` | Compatibility stubs used only by tests and preview builds. |

`xmake.lua` declares shared source sets once for every target.

## Running tests

Run the test suite locally with xmake:

```powershell
$projectRoot = (Resolve-Path -LiteralPath '.').Path
xmake build -P "$projectRoot" -y dmui-tests
.\.Build\Tests\dmui-tests.exe
```

To check installed or extracted menus without launching Fallout 4, run
`.\.Build\Tests\dmui-tests.exe --mcm-scan "D:\Fallout 4\Data\MCM\Config"`.
This reads each `<mod>\config.json`, local English menu translations, setting declarations,
and keybinds, including `MCM\Settings\Keybinds.json` if present. It does not check game
translations, plugin or MCM version requirements, live values, or runtime actions. Exit codes: 0 for a completed
scan without errors, 1 for diagnostic errors, 2 for invalid arguments or an inaccessible or
empty config directory.

## Standalone preview

The standalone preview runs the host UI in a desktop window without launching
Fallout 4. It shows the host pages, a catalog of every control, and the API
repository's example mod, or one mod's menu from a DLL (see
[Preview a menu](https://github.com/Dear-Modding-FO4/DearModdingUI-API/blob/main/docs/preview.md)):

```powershell
$projectRoot = (Resolve-Path -LiteralPath '.').Path
xmake build -P "$projectRoot" -y dmui-preview
.\.Build\Preview\dmui-preview.exe
```

Useful arguments:

- `<menu.dll>`: Shows that menu in place of the examples.
- `--screenshot <path>`: Captures a PNG image headlessly and exits.
- `--scroll-y <pixels>`: Scrolls page content before capture.
- `--page <client-id/page-id>`: Navigates directly to a registered settings page.
- `--host-page <home|health|settings|changelog>`: Opens a host page.
- `--sidebar <tree|twopane|drilldown|iconrail>`: Selects a sidebar presentation layout.
- `--menu-closed`: Hides the shell for overlay-only notification captures.
- `--frames <count>`: Renders more frames before capture if a page needs time to load.
- `--help`: Lists every argument.

For example:

```powershell
.\.Build\Preview\dmui-preview.exe --page preview_catalog/controls --frames 12 --screenshot .Build\Preview\Controls.png
```

## Stable UI contract

The API dependency owns `schema\ui-contract.json` and its baseline manifest,
`schema\ui-contract.manifest.json`. They generate the stable C UI table and check
the UI table and `API.h` against the published ABI version: additions require a
`DMUI_ABI_MINOR` bump, and changes or removals require a `DMUI_ABI_MAJOR` bump.

To regenerate contract bindings after updating the schema:

```powershell
$api = 'Depends/commonlibf4/lib/dearmoddingui-api'
python "$api/Tools/generate-ui-contract.py" `
  --schema "$api/schema/ui-contract.json" `
  --baseline-manifest "$api/schema/ui-contract.manifest.json" `
  --c-header "$api/include/DearModdingUI/CUIAPI.h" `
  --checked-header "$api/include/DearModdingUI/UIChecked.generated.h" `
  --host-bindings include/DearModdingUI/UIBindings.generated.h `
  --layout-checks "$api/Tests/CompileStructLayout.generated.cpp"
```

Use `--update-baseline` to record a new version's manifest, or to refresh an
unreleased minor during development. Never edit
the generated headers directly: CI regenerates and compares them.

The host-only icon vocabulary (`include\DearModdingUI\presentation\PhosphorGlyphs.generated.h`)
comes from pinned Phosphor snapshots (see `tools\phosphor-icons\UPSTREAM.md`):

```powershell
python tools/phosphor-icons/GeneratePhosphorGlyphs.py
python tools/phosphor-icons/GeneratePhosphorGlyphs.py --check
```

## Guidelines

- Use American English in code, comments, and documentation.
- Use PascalCase for first-party source, header, script, and authored asset filenames, preserving established acronyms such as `MCM` and `ImGui`. Conventional tool/metadata names, generated filenames, upstream resources, and externally defined runtime paths are exceptions. Use lowercase directory names within components.
- Group implementations and internal headers by responsibility. Keep implementation-private headers with their component; use a consistent include path for headers shared across components.
- Remove dead code and forwarding layers that add no behavior. Put reused logic in its owning component rather than copying it or adding a miscellaneous utility collection.
- Treat a handwritten file exceeding 1,000 lines as an ownership warning, not a reason to split it arbitrarily. Extract cohesive responsibilities and keep their state with them.
- Keep game-independent MCM logic separate from game adapters, and diagnostic-only implementations out of production source sets.
- Test behavior through production code, including failure paths, rather than snapshots of defaults, fixtures, or source text.
- Commits use `type(scope): summary` convention.
- Avoid em-dashes in documentation and strings; use clean punctuation or parentheses instead.
- Fail closed: Invalid or malformed client data must be skipped safely with diagnostic logging, never causing a crash.
