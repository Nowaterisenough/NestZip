# Magpie UI source

The Qt Widgets theme is taken from the user's JX3DPS repository:

- Repository: https://github.com/Nowaterisenough/JX3DPS
- Branch: `develop`
- Commit: `2686421e38144c4a3740e43722f2fcbce7825857`
- Source directory: `apps/desktop/controls/theme`
- License: MIT, Copyright (c) 2021 NoWats; full notice in `licenses/JX3DPS-MIT.txt`.

## NestZip tray panel

The application uses one frameless Qt tool window. Its six pages stay alive in
a QStackedWidget. The main action sits outside the scroll area so long lists
and smaller screens keep it in reach. The target size is 438 × 651 logical
pixels with an 18 pixel inset inside a 1 pixel frame. Queue rows use 41 pixels,
with a second line reserved for actionable warnings. The password picker,
quick settings and cancel confirmation share an in-panel overlay. Closing it
restores focus without changing the current page.

The Magpie navigation and segmented controls retain their keyboard handling
and easing. The primary navigation now uses an animated underline with icon
labels. The tray controls implement the file queue, switches, and action
button. A shared palette in `theme/workbench_theme.h` drives paint code and
stylesheets. Typography uses the screen's logical DPI to keep text at a
consistent size across Cocoa, Windows, and offscreen rendering.

The blue N and nested folder artwork live in `art/`. The small variant
is used for the tray and icon frames up to 32 px. `ExportAppIcon` regenerates
the Windows PNG and ICO assets. CMake bundles the multi-resolution
`Package/Assets/AppIcon.icns` in macOS builds.

## Visual verification

Build the `RenderUiReferences` target and pass an output directory to its
executable. It runs the production widgets with temporary data and captures
the six pages, expanded queue, settings and password overlays, light theme, and reduced viewport. The
`render-info.json` file records platform, font, logical DPI and image sizes.
Qt's offscreen plugin is useful for behavioral tests. Check native rendering
on each desktop platform when reviewing font and spacing changes.

`VisualReferenceProbe` and `CompareReferenceText.py` retain the original
Magpie font comparisons. `cmake/DeployWindowsRuntime.cmake` was also
adapted from the commit above.
