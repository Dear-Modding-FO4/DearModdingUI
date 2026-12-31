# Changelog

All notable changes to DearModdingUI will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added
- Ctrl+K opens the menu's search.

### Fixed
- MCM mods that apply changes when the pause menu closes now also apply them when DearModdingUI closes.
- Table rows line up when only some rows have clickable or wrapped text.
- Icons on filled buttons and on the lit row of the Fallout look are visible.

### Client Compatibility Notes
- ABI 3.1 adds `CloseMenu`, so a button on a mod's page can open an overlay at once.
- ABI 3.1 adds `keepGameRunning` to overlay options, so an overlay can take the keyboard and mouse without pausing the game.
- Bold and italic text spans draw bold and italic.

## [0.3.0] - 2026-12-30

### Added
- **Preset** in Settings changes the look of the whole menu to Light, Pip-Boy or Fallout, which looks like the pause menu. Pip-Boy and Fallout use the game's colors.
- MCM support is part of DearModdingUI. Remove the separate DearModdingUI-MCM mod; Health reminds you while it is installed.
- **MCM menus** in Settings turns MCM menus off. It applies after a restart.
- MCM menus, and mods updated for ABI 3, can be searched on each page. **Changed only** hides settings that still have their default value.
- Menu search finds single settings in those menus and scrolls to the one you pick.
- Pages, popups and highlights are animated. **Reduce animations** in Settings turns this off.
- Overlays placed in a corner can be moved while the menu is open, if the mod allows it. They stay near that corner when the resolution changes.
- Health lists plugins that DearModdingUI refused to load menus for, with the reason.
- Pages can be pinned to the top of the sidebar with the pin beside their title.
- The changelog can be read in the menu. **What's new** on Home opens it.

### Changed
- The menu has a new look: neutral grays, filled sliders, framed tables, and tabs for Home, Health and Settings above the mod list.
- Errors in rows and notifications are red instead of pink. Rows, Health and notifications share one info, one warning and one error color.
- Custom message colors reset once, because the three color settings have new names.
- Buttons that a mod adds for all its pages are in the title bar.
- Health lists problems first.
- Dear ImGui is updated to 1.93.1.

### Fixed
- Closing the menu while editing a setting on a mod's page saves the change.
- Home counts mods that reported a problem to Health.
- Dialogs with a long title no longer cut it off.
- Mod names that do not fit in the sidebar end with dots.
- Ctrl+Z, Ctrl+C and the other text editing keys no longer trigger a mod's hotkey while you type in a text field.
- Hotkey tooltips close when the pointer leaves, and show the key instructions only while you assign a key.

### Removed
- The **Command palette background** and **Command palette opacity** settings.

### Client Compatibility Notes
- **ABI 3.0**: The host draws rows, sections and controls, and mods declare their settings instead of placing widgets. [Moving from ABI 2](https://github.com/Dear-Modding-FO4/DearModdingUI-API/blob/main/docs/moving-from-abi-2.md) lists what each call became.
- Mods built for ABI 2 keep working without a rebuild, and their pages keep the ABI 2 look.
- `DearModdingUI-Preview` on the release page shows a mod's menu without the game. [Preview a menu](https://github.com/Dear-Modding-FO4/DearModdingUI-API/blob/main/docs/preview.md) explains how.

## [0.2.7] - 2026-12-28

### Fixed
- Screen Archer Menu receives keyboard input again.
- Updating no longer resets your settings. In Mod Organizer 2, update with Merge, because Replace deletes settings saved in the mod's folder.
- Closing the menu while editing a setting saves the change.
- The window layout saves when the game is in a folder with non-English characters.
- The window and movable overlays stay on screen after you lower the resolution.
- A link or folder that fails to open no longer disables the mod's page.
- A mod page that fails with its dialog open no longer blocks dialogs from other mods.
- Opening or closing the menu no longer cancels a freeze from `tfc 1` or another mod.
- The right stick moves the cursor when you use a controller in cursor mode.
- Assigning Enter to a hotkey no longer also assigns Numpad Enter.
- Menu search ignores upper and lower case in Cyrillic and other alphabets.
- Icons are correct when JetBrains Mono is the main font.
- Read-only text boxes no longer disable a mod's page.
- Reset on an MCM setting restores the mod's own default. Settings without a default have no Reset button.
- MCM pages no longer show rows that the mod author hid.
- MCM switches for number settings and dropdowns for on/off settings work.
- MCM settings that could not be saved are reported when the original MCM is not installed.

## [0.2.6] - 2026-12-27

### Added
- MCM menus and pages now explain missing plugin or version requirements, or stay hidden when the mod author requests it.
- MCM pages show their Flash artwork, including animated comparisons.
- MCM hotkeys can be assigned and cleared from the menu.
- MCM menus support number boxes and shared dropdown lists.
- MCM mods work without the original MCM installed, including their saved settings, hotkeys and scripts. If MCM is installed, it still handles them.
- An open MCM page updates when a script calls `MCM.RefreshMenu`.

### Changed
- The MCM bridge loads setting values on demand instead of reading every mod's settings when a save loads.
- Shared widgets, fonts, and settings rows now reject drawing from frame observers with `DMUI_RESULT_WRONG_THREAD`.
- The Settings page saves each change as you finish it. Apply and Revert are gone, and Reset asks for confirmation.
- DearModdingUI and MCM now accept extra tabs or spaces between translation keys and values. Both warn about malformed entries and duplicate keys, keeping the last valid translation for each key.

### Fixed
- MCM settings no longer stay stuck waiting for a value.
- FallSouls mode keeps the game and scripts running while the menu is open.
- Mods are told when MCM settings stored in globals and script properties change.
- MCM actions pass form IDs, switches and dropdown values in the types their scripts expect. Buttons with an unreadable value are disabled.
- Rows controlled by an MCM dropdown show and hide as they do in MCM.
- MCM hotkeys show the right key names.
- FallUI menus show their translated text.
- MCM menus resolve text markup, and long captions and hover text wrap.
- MCM settings that exist only in a mod's saved settings file are no longer disabled.
- Health no longer reports valid MCM menus that have only named pages, repeat a setting, or write their minimum version as text.
- Assigning a hotkey you already gave to another action no longer takes it away from that action.
- MCM menus load even when their folder names use characters outside the Windows system code page.
- Rejected dialog submissions now reopen with the original text after the menu was hidden.
- Leaving Settings cancels hotkey capture so the next key press cannot change a binding on a hidden page.
- The host archive now includes the bundled fonts' licenses.
- Settings and hotkey changes no longer overwrite a `DearModdingUI.toml` that could not be read; the menu shows the error instead.
- Numpad, arrow, and navigation keys work as hotkeys under Wine and Proton.

## [0.2.5] - 2026-12-04

### Fixed
- Non-English characters (such as Cyrillic) work in text fields again.
- On the 1.10.163 runtime, the menu key, hotkeys, and overlays work in gameplay again instead of only while a game menu shows the cursor.
- On the 1.10.163 runtime, typing in text fields and the menu's cursor shapes work.
- The mouse lines up with the menu when the game renders below the window size and is upscaled, such as High FPS Physics Fix's borderless upscale.
- MCM menus show their translated text again when the translation file is named after the mod's plugin rather than its MCM folder.

## [0.2.4] - 2026-12-01

### Changed
- **Drawing follows the game's UI pass**: upscalers, frame generation, ReShade, and ENB can no longer detach DMUI, and the game cursor draws on top.
- Clients can register during `kGameLoaded` even when another plugin displaces F4SE's hook.
- Frame observers and queued hotkey callbacks run once per UI pass, before the host draws, instead of after `Present`.
- `attachSwapChain` succeeds without doing anything; the host needs no swapchain.
- Overlays appear in game screenshots, like the game's own UI.

### Fixed
- The menu no longer closes in a loop when the swapchain's `Present` reports device loss.
- The menu no longer closes itself when the game cursor is not drawn for two seconds.
- The first-launch hint is recorded as shown only once the host can draw it.

## [0.2.3] - 2026-11-16

### Added
- **Monospace font**: The monospace role uses the bundled JetBrains Mono. The built-in vector font is the fallback when the face is missing.
- **Toggle hint**: The first launch shows a toast naming the menu key and the game Settings row; `bToggleHintShown` records that it was shown.
- **Game menu entries**: A DMUI row in the game's Settings menu (`bSettingsMenuEntry`) and optional pause and main menu rows (`sPauseMenuEntry` = `add`/`replace`/`off`, `bMainMenuEntry`, `iPauseMenuEntryPosition`, `iMainMenuEntryPosition`) open the menu.

### Changed
- **Dear ImGui 1.93.0**: Lines drawn through the draw list are no longer shifted half a pixel, outlines stroke inside their rectangle, and fractional thicknesses render at their exact width, so host rules and client draw-list strokes are slightly thinner and sit on the coordinates given.
- Mods, categories, pages, and actions named with translation keys get automatic icons from the key's English text.
- **Icons are host-only**: The Phosphor icon vocabulary, its generator, and the resolver moved from the API headers into the host. `IconGlyphs.h` keeps the `PhosphorGlyph` constants and `IsRepresentableIconGlyph`; `IconResolver`, `ResolveIconSelection`, `ResolveAutomaticIconGlyph`, and the other lookup functions are no longer available to clients, which ask the host with `Client::ResolveIconGlyph`. The ABI is unchanged.
- **Input source**: The menu toggle, hotkeys, mouse, wheel, and gamepad are read from the game's input queue, so they work from game-data-ready regardless of other window subclasses.
- While the menu is open, player controls, the console, the Pip-Boy, and game menus underneath ignore keys, mouse buttons, and the gamepad.
- The game menu DMUI opens is now registered as `DearModdingUI_Menu`.
- Held keys are released when the engine clears its input state, such as on Alt+Tab.
- With NumLock off, numpad cursor keys act as digits.
- The menu toggle log names the reason a press was dropped, and Health lists the message tap as "Text input".

### Fixed
- Non-English games no longer get stuck in English when a mod asks for translated text while it loads.
- Escape closes only DMUI when it was opened from the Settings, pause, or main menu, instead of also closing the game menu underneath.
- Unlabeled full-span rows leave their width to the client, and Reset stays on the first line of a tall row.

## [0.2.2] - 2026-11-01

### Added
- **Localization (ABI 2.2)**: `$KEY` registration text is translated from `Interface\Translations\<client id>_<language>.txt`, falling back to `_en`; `resolveText` translates drawn text.
- **Pointer state (ABI 2.2)**: `getPointerState` reports clicks, wheel input, and cursor position that no DMUI window took to the focused overlay; ImGui does not see those clicks.
- **Table sorting and backgrounds (ABI 2.2)**: `tableGetSortSpecs` reads the current table's active sort, primary column first, and `tableSetBgColor` colors rows or cells with packed RGBA.
- **Screen-position overlays (ABI 2.2)**: `DMUI_OVERLAY_ANCHOR_SCREEN_POSITION` places a managed overlay's top-left at `offset` in screen pixels, the units of its size, at any UI scale.
- **Translatable host interface**: The host's own text is translated by `DearModdingUI_<language>.txt`, falling back to English. Health subsystem descriptions, settings save errors, and the MCM bridge's own labels and notes are translated on screen, while copied reports and logs stay English. Counts follow each language's plural rules.
- **Non-Latin text**: Cyrillic, Greek, Chinese, Japanese, and Korean text renders through Windows system fallback fonts, ordered for the game language.

### Changed
- ABI mismatch warnings name the plugin that requested the API.
- **MCM bridge**: Translates MCM text through the host's translation files, named after each mod's config folder, instead of the game translator.
- Built-in settings pages translate their search hint, "Modified only" filter, Reset all, Revert, and Apply controls, and their fallback labels.
- Collapsible headings, FAQ entries, and Health reports show their state by brightness instead of arrows: expanded is bright, collapsed is dim. In every sidebar layout, a mod is bright while its pages are shown.
- `beginField` / `FieldScope` accept an empty label and a description without a label, matching settings rows.
- Declarative settings pages use the host search input and space groups by the theme's section gap.

### Fixed
- Declarative settings search no longer truncates queries longer than 255 bytes.
- Clients built with newer headers connect to older hosts of the same major; newer-minor operations report `UNSUPPORTED_ABI`.
- Keys DMUI acts on (hotkeys, Escape, controller B) no longer reach the game or type into text fields, and held game actions release when DMUI takes input.
- Imported D3D11 images are accepted when a proxy such as ReShade reports the wrapped device from views.
- MCM buttons no longer keep a stale "hidden by its condition" or "Waiting" description after their condition changes.
- Host dialogs are centered and sized to fit the screen.
- Each page opens scrolled to the top instead of keeping the previous page's scroll position.
- MCM values refresh on the main thread after a save loads.
- Font folders named outside the system code page, such as in Chinese or Cyrillic, no longer crash the game at startup, and a game folder with accented characters keeps its bundled fonts and icons.

## [0.2.1] - 2026-10-05

### Added
- **Input text editor (ABI 2.1)**: `ui::InputTextEditor` reports per-frame history, completion, submit, cancel, and edit events, along with cursor, selection, and caret screen position. It can reload client-replaced text at a chosen cursor and keep focus after submit, which suits consoles and autocompleting fields. `ui::BeginTooltipAt` places a non-focusable popup, such as a suggestion list, at a screen position.
- **Focused overlays (ABI 2.1)**: `requestOverlayFocus` makes a demanded managed overlay interactive while the shell stays closed, for consoles, palettes, and inspectors. The host blocks game input, pauses unless Fall Souls mode is enabled, and routes keyboard, mouse, and wheel input to the overlay. Escape and controller B leave an active widget, close a client popup, and then end focus, unless an input text editor captures the cancel. One overlay holds focus at a time, and a second request returns `BUSY`. `queryOverlayFocus` reports whether the overlay is still focused and why focus ended: release, cancel, the shell opening, a game interruption, host unavailability, or a failed callback.

### Changed
- **ABI versioning**: The ABI is now versioned as major.minor. Minor versions only append table slots and new types, and the host serves every older minor of its major, so host updates no longer require client rebuilds. Breaking changes and removals are batched into major versions. Existing ABI 2 clients keep working unchanged as ABI 2.0. A client built for a newer minor than the installed host fails to connect, and the host logs both versions. `DMUI_HostAPI::abiVersion` and `DMUI_HostReadyInfo::abiVersion` are renamed `abiMajor`. Clients that compare them in source must compare against `DMUI_ABI_MAJOR`.

## [0.2.0] - 2026-10-03

### Added
- **Managed overlay placement**: The host persists arranged position and size by stable client/page ID; clients supply defaults and can reset placement.
- **Themed panels**: Clipped client panels use the host section tint and provide default page gaps and inner padding, optional scrolling, scoped style-var overrides, and callback recovery.
- **Custom drawing**: Immediate window, foreground, and background draw lists expose geometry, concave polygons, text, images, and callback-isolated clip scopes through ABI 2.
- **File images**: Any-thread `loadImageFile` loads WIC formats and mipmapped DDS asynchronously, with queryable failures, bounded work, safe cancellation, and automatic device reload.
- **Client popups and modals**: Page-scoped popup UI operations and RAII scopes share one modal owner with host dialogs, including nested modals and single-level Escape/controller-B dismissal.
- **Dialog sessions**: `dmui::DialogSession` runs a host confirm or text-entry dialog from one `Open` call and a per-frame `Poll`, keeping it open while submission fails.
- **Host title logo**: Added a resolution-independent Dear Modding vector logo with original colors or an accent-color appearance setting.
- **Controller navigation**: Left-stick and D-pad focus by default; LS or RS toggles a cursor centered on the focused item, which the right stick moves as in the game while the left stick scrolls. A clicks, and the D-pad returns to navigation. Shared B/Escape dismissal, pane switching, scrolling, row reset, search, and compact controller hints are supported. Desktop preview uses XInput.
- **Input bindings**: Host toggle and client hotkeys support keyboard/mouse and gamepad slots, up to three-key or three-button combos, and Ctrl/Alt/Shift modifiers for keyboard/mouse chords. The gamepad menu toggle defaults to LB+RB+View (Back).
- **Shared read-only text viewer**: Added a host-owned, clipped text viewport with independent scrolling, monospace rendering, overlapping literal-match highlighting, wrap navigation helpers, and exact byte-offset reveal.

### Changed
- **Actions**: `AddAction` callbacks run with the same UI context and failure isolation as page callbacks, so they can draw and use the clipboard. C action callbacks now return `DMUI_Result`.
- **Notifications**: Replaced the single banner with attributed, severity-colored toast stacks, bounded queuing, duplicate counts, and hover-paused expiry. The notification descriptor now accepts an optional title.
- **BREAKING: ABI 2**: One exact-match ABI covers all tables and descriptors; clients must rebuild. Replace `Client::DrawImage` with `ui::Image` and `Client::DrawAnnotatedPlot` with `ui::PlotAnnotated`. Removed descriptor sizes, table-prefix/revision negotiation, service bits, and minimum-version client options. The host table exposes its UI table directly.
- **Growable search input**: Restored the three-argument C++ search helper with automatic growth during edits. An optional byte limit remains available; client-owned resize callbacks share the fixed-buffer input mechanism.

### Fixed
- **Periodic frame-time spikes**: Renderer monitoring no longer takes the engine renderer lock while the renderer binding is unchanged. It previously waited up to about 11 ms on the game thread four times per second during gameplay.
- **Menu hitches**: Blur shaders are compiled at build time instead of on first menu open. MCM file-list scans run off the render thread, and closing the menu no longer rewrites an unchanged window layout. Packages no longer ship `Shaders` HLSL files.
- **Search input capacity**: Removed the host's fixed 256-byte temporary buffer. Search controls now honor the caller's explicit UTF-8 byte capacity without partial-sequence truncation.

## [0.1.3] - 2026-09-14

### Added
- **Game color accent synchronization**: Added one-click accent color synchronization in Appearance settings to copy the active HUD (`iHUDColor`) or Pip-Boy (`fPipboyEffectColor`) color configuration from game preferences.
- **Configurable field feedback presentation**: Added configurable field-level feedback presentation for mod settings. Mod pages can provide frame-local Info, Warning, and Error messages on fields and setting rows. Users can configure feedback placement (`sFieldFeedbackLayout`: `strip`, `label`, or `control`) and custom palette colors (`sFieldFeedbackInfoColor`, `sFieldFeedbackWarningColor`, `sFieldFeedbackErrorColor`) in `DearModdingUI.toml` or the in-game Appearance settings.
- **Field layout API**: Extended the host C ABI and C++ client wrapper with `beginField` and `endField` (`FieldScope`), supporting standalone field geometry, full-span row layouts, and declarative setting feedback while maintaining binary compatibility with existing settings row implementations.

### Changed
- **Unified test release distribution**: Consolidated development test packages into a single unified archive containing the host plugin, MCM bridge, diagnostic test client, and test game fixtures.
- **Automatic heading icons**: Expanded the authored icon vocabulary for common interface roles and gameplay sections, including overview, status, character resources, damage, skills, and companions. Specific headings such as *Sleep Tuning* and *Damage Done* select their core subject rather than incidental search tags.

### Fixed
- **Rendering pipeline state preservation**: Preserved D3D11 render targets and Unordered Access Views (UAVs) across background blur passes, restoring bound UAV slots and structure counters to prevent display interference with graphics mods and third-party render hooks.
- **Frame submission synchronization**: Retained frame submissions across failed or deferred `Present` calls and indexed submissions by sequence numbers, preventing delayed present events from prematurely releasing newer frame submissions on the same attachment.
- **Device switching during modal capture**: Preserved gamepad and keyboard/mouse device connect events while the modal menu is open, allowing seamless input device switching during modal input capture.
- **Expandable sidebar rows**: Unified whole-row expand and collapse interactions across origin groups, multi-page mods, and category headers. Toggling a mod row no longer inadvertently triggers page navigation or forces disclosure open; single-page mods and flat mod lists retain direct navigation.

## [0.1.2] - 2026-09-11

### Added
- **Two-pane sidebar layout**: Two-pane navigation now displays mods and their pages side by side in a resizable, independently scrolling two-column layout (`twopane`). The divider position is remembered with window layout.
- **Icon rail sidebar layout**: Added a compact sidebar layout (`iconrail`) featuring an independently scrolling icon rail on the left and mod pages on the right, with hover tooltips displaying mod names.
- **Collapsible origin sections**: Mod origin groups (such as Native and MCM) can now be collapsed or expanded, preserving their disclosure state during navigation.
- **Host-owned icon resolution**: Added the `resolveIconGlyph` host API entry, migrating automatic setting-group icon inference from client heuristics to a centralized host catalog. The host indexes full Phosphor icon names, semantic tags, and domain vocabulary with deterministic whole-word matching, English singularization fallback, and lowest-codepoint tie breaking.

### Changed
- **Fallout 4 native menu cursor**: Replaced software and OS cursor rendering with Fallout 4's native hardware menu cursor during modal menu display, matching in-game cursor appearance, speed, and scaling.
- **Cursor and platform isolation**: Isolated ImGui Win32 window message handling and cursor ownership from game state to prevent mouse capture conflicts and cursor leaks.
- **Tree layout refinement**: Single-page mods now open directly without rendering redundant nested child page rows or disclosure arrows.
- **Subtle disclosure arrows**: Navigation tree disclosure markers use reduced scaling (0.6x) and muted text coloring, rendering only when hovered, focused, active, or expanded.
- **Visual centering**: Icon glyphs in sidebar rows and the icon rail are centered.
- **Appearance defaults**: Increased default window background opacity (`fMenuWindowOpacity`) from 0.55 to 0.75 and default background blur strength (`fMenuBackgroundBlurStrength`) from 0.30 to 0.50. Existing user configurations in `DearModdingUI.toml` and `imgui.ini` are preserved across updates; new defaults can be restored with the in-menu Reset button.
- **Focus handling**: Modal menu remains visible on window focus loss while suspending input interception. Modal rendering occurs before the native cursor pass on the attached backbuffer.
- **MCM user keybind snapshot**: Global user keybind configuration (`Keybinds.json`) is read once per discovery pass as an immutable snapshot across discovered mods.
- **Internal modularization**: Reorganized monolithic source files across the host, presentation, platform, settings, and MCM parser into focused component modules (`host`, `controls`, `navigation`, `pages`, `settings`, `presentation`, `Platform/rendering`, `Platform/input`).
- **Test suite reorganization**: Restructured tests into domain-specific suites (`tests/host`, `tests/mcm`, `tests/platform`, `tests/presentation`, `tests/support`), adding tests for cursor ownership, Win32 integration, and icon resolution. Factored synthetic preview and test-client exercises into `tools/shared`.

### Fixed
- **OG runtime stability (Fallout 4 1.10.163)**: Resolved crashes in the MCM bridge and fixed settings persistence failures on OG runtimes.
- **OG Papyrus callable marshaling**: Fixed marshaling for Papyrus callables on OG runtime virtual machines.
- **Runtime-aware menu visibility**: Updated menu visibility and input interception to query runtime-specific UI and timer layout accessors across OG, NG, and AE game versions.
- **Collapsible row hover consistency**: Unified hover and interaction highlight states on collapsible controls.
- **Redundant captions**: Removed redundant origin captions from individual mod rows when categorized under origin headings.

### Removed
- **Scaleform context probe**: Removed experimental Scaleform spike implementation and test state from the MCM bridge.

### Client Compatibility Notes
- **Automatic icon resolution rebuild**: Client plugins using automatic `SettingGroup` headers (zero glyph) must rebuild once against the updated C ABI (`dearmoddingui-api` commit `9cfc079` / CommonLibF4 `987aedc8`) to query `resolveIconGlyph`. Subsequent host vocabulary improvements are host-only updates and require no further client rebuilds.
- **Host version requirement**: Clients calling `resolveIconGlyph` require DearModdingUI host >= 0.1.2. Older hosts lacking the appended table entry reject the call, and host callback isolation disables the calling page to prevent invalid draw operations.
- **UI contract migration**: Clients using legacy ImGui forwarding must continue migrating to the stable, versioned `dmui::ui` contract (`Client.h`).

## [0.1.1] - 2026-09-09

### Fixed
- Fixed renderer compatibility on Fallout 4 OG (1.10.163) runtimes.
- Fixed MCM menu localization and shared settings rendering.
- Reported transient swapchain attachment failures cleanly.

### Changed
- Consolidated automated test suites and behavioral coverage.
- Updated documentation and added the CONTRIBUTING guide.

## [0.1.0] - 2026-09-09

### Added
- Initial release of DearModdingUI standalone F4SE host plugin.
- Shared in-game Dear ImGui overlay hosted via a versioned C ABI.
- Navigation with Tree and Drill-down sidebar browsing layouts.
- Dynamic theme styling, Phosphor typography, and D3D11 background blur shaders.
- Live host subsystem and client health monitoring.
- Optional `DearModdingUI-MCM` bridge translating legacy MCM JSON configurations.
- In-game diagnostic test client and standalone desktop UI preview (`dmui-preview`).

[Unreleased]: https://github.com/Dear-Modding-FO4/DearModdingUI/compare/v0.3.0...HEAD
[0.3.0]: https://github.com/Dear-Modding-FO4/DearModdingUI/compare/v0.2.7...v0.3.0
[0.2.7]: https://github.com/Dear-Modding-FO4/DearModdingUI/compare/v0.2.6...v0.2.7
[0.2.6]: https://github.com/Dear-Modding-FO4/DearModdingUI/compare/v0.2.5...v0.2.6
[0.2.5]: https://github.com/Dear-Modding-FO4/DearModdingUI/compare/v0.2.4...v0.2.5
[0.2.4]: https://github.com/Dear-Modding-FO4/DearModdingUI/compare/v0.2.3...v0.2.4
[0.2.3]: https://github.com/Dear-Modding-FO4/DearModdingUI/compare/v0.2.2...v0.2.3
[0.2.2]: https://github.com/Dear-Modding-FO4/DearModdingUI/compare/v0.2.1...v0.2.2
[0.2.1]: https://github.com/Dear-Modding-FO4/DearModdingUI/compare/v0.2.0...v0.2.1
[0.2.0]: https://github.com/Dear-Modding-FO4/DearModdingUI/compare/v0.1.3...v0.2.0
[0.1.3]: https://github.com/Dear-Modding-FO4/DearModdingUI/compare/v0.1.2...v0.1.3
[0.1.2]: https://github.com/Dear-Modding-FO4/DearModdingUI/compare/v0.1.1...v0.1.2
[0.1.1]: https://github.com/Dear-Modding-FO4/DearModdingUI/compare/v0.1.0...v0.1.1
[0.1.0]: https://github.com/Dear-Modding-FO4/DearModdingUI/releases/tag/v0.1.0
