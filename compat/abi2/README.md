# ABI 2 compatibility

`DearModdingUI-ABI2.dll` lets mods built against ABI 2 run on the ABI 3 host without a rebuild.
The host loads it from `F4SE\Plugins\DearModdingUI` the first time a plugin asks for major 2.

| Path | Holds |
|---|---|
| `host` | Submodule: this repository at release 0.2.6, never edited |
| `api` | Submodule: the ABI 2.2 kit |
| `include` | What `DearModdingUI.dll` lends the DLL |
| `src/Host2.cpp` | The ABI 2 table: each slot draws with the 0.2 code or calls `Host3` |
| `src/Host3.cpp` | Calls into the ABI 3 table, the only file that includes the ABI 3 kit |
| `src/Platform2.cpp`, `src/Theme2.cpp` | Stand-ins for the 0.2 input, graphics and theme files |

The ABI 3 host owns the menu, pages, fonts, style, input, overlays, dialogs, notifications and
hotkeys. The 0.2 code keeps the widgets, settings tables and images that ABI 2 draw calls use.

To drop ABI 2, delete this folder, `HostLegacyAbi.*`, and the `DearModdingUI-ABI2` target. Its use
is logged once per plugin as `uses ABI 2.x`.
