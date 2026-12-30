# Presets

Each `.toml` file here is one choice under **Preset** in Settings. To add one, copy a file and rename
it, and change `Name` if the copy sets one. The file name is its identity. Omitted keys keep the
Default look. Health lists files that could not be read, unknown keys, and values of the wrong type.

A color is `"#RRGGBB"`, `"#RRGGBBAA"`, or `{ color = "#RRGGBB", accent = 0.5 }`, which mixes in that
share of the player's accent color. Sizes are pixels at 1080p. Opacities and shares run from 0 to 1.

| Table | Keys |
|---|---|
| top level | `Name` (defaults to the file name), `Description`. Text that starts with `$` is a translation key. |
| `[Settings]` | Starting values the player can change: `bMenuMonochromeIcons`, `sMenuAccentColor`, `fMenuWindowOpacity`, `bMenuBackgroundBlur`, `fMenuBackgroundBlurStrength`, `fMenuUiScale`, `sMenuBodyFontFamily`, `sMenuInfoColor`, `sMenuWarningColor`, `sMenuErrorColor`, `sMenuLogoColors`. `sGameAccent` is `"hud"` or `"pipboy"` and takes the accent from the game. |
| `[Colors]` | [Dear ImGui color names](https://github.com/ocornut/imgui/blob/master/imgui.h) without `ImGuiCol_`, such as `Text` or `WindowBg`. |
| `[Text]` | Colors `Muted`, `Success`, `Heading`, `HeadingHovered`; opacities `RestOpacity` (headings at rest) and `SummaryOpacity` (the line under a page title); `PlainHeadings` (no rules or icons), `CapitalHeadings`. |
| `[Style]` | `ControlBorder`, `WindowPadding` (`[x, y]`), `WindowRounding`, `PanelRounding`, `PopupRounding`, `ControlRounding`, `SliderRounding`, `ScrollbarRounding`, `RowGap`, `HairlineOpacity`. |
| `[Selection]` | `Fill`, `Shade` (brightness of the fill), `HoverShare` (of `Fill`), `BarWidth`, `TabFill`, `TabOutline`. |
| `[Shapes]` | `Layout`: `"window"`, `"tabs"` (pages across the top) or `"boxes"` (the pause menu). `SolidSliders`, `SquareChecks`, `BracketButtons`. |
| `[Screen]` | Opacities `ScanLines`, `Vignette`, `TextShadow`. |
| `[Fonts]` | Files under `Fonts` for `title`, `heading`, `subheading`, `subtext`, `monospace`. The body font is `sMenuBodyFontFamily`. |
