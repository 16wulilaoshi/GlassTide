<p align="center">
  <a href="assets/GlassTide.png"><img src="docs/preview/mark.png" width="112" height="112" alt="GlassTide: a wave curling inside a glass droplet"></a>
</p>

<h1 align="center">GlassTide · 璃汐</h1>

<p align="center"><strong>English</strong> / <a href="README.md">简体中文</a></p>

<p align="center">
  <strong>A liquid glass control center for Windows 11</strong><br>
  Hover over the network or volume icon for half a second to skip a track, adjust brightness, or launch an app.
</p>

<p align="center">
  <a href="https://github.com/16wulilaoshi/GlassTide/releases/download/v0.1.0/GlassTide-win-x64.zip"><strong>Download v0.1.0 for Windows x64 ↓</strong></a> ·
  <a href="https://github.com/16wulilaoshi/GlassTide/releases/tag/v0.1.0">Release notes</a> ·
  <a href="#quick-start">Quick start</a> ·
  <a href="#build-from-source">Build from source</a>
</p>

<p align="center">
  <img src="docs/preview/liquid-glass.gif" width="100%" alt="Two glass buttons stretch apart, separate, then merge and spring back as the pointer moves">
</p>

<p align="center"><sub>Slow motion with the Viscous preset. Each button remains clickable even when the two surfaces merge.</sub></p>

## Quick start

**Windows 11 x64 · Portable · No administrator access or Windhawk required.** The control panel uses Simplified Chinese labels. This guide includes the labels you'll see on screen.

1. Download [GlassTide-win-x64.zip](https://github.com/16wulilaoshi/GlassTide/releases/download/v0.1.0/GlassTide-win-x64.zip). The executable is unsigned. You can compare the ZIP's SHA-256 hash with [SHA256SUMS.txt](https://github.com/16wulilaoshi/GlassTide/releases/download/v0.1.0/SHA256SUMS.txt) before extracting it.
2. Quit any running instance of GlassTide or Atrium. Extract the entire archive, keeping `Atrium.exe` and the `locales` folder together. Double-click **`Atrium.exe`**. GlassTide keeps the upstream filename for compatibility.
3. Hover over or click the **network or volume icon** on the primary monitor's taskbar. Move the pointer into the panel to keep it open. By default, it closes half a second after you leave. <kbd>Win</kbd> + <kbd>A</kbd> still opens Windows Quick Settings.
4. If a full-screen app or a custom taskbar gets in the way, click the GlassTide droplet in the system tray or launch the same executable again. To quit, right-click the droplet and choose **Quit GlassTide** (退出璃汐 GlassTide).

GlassTide doesn't replace the taskbar, add a startup entry, or install drivers, fonts, or services. To remove it, quit and delete the extracted folder. [Your settings](#compatibility-and-privacy) are stored separately.

## Make it yours

<p align="center">
  <a href="docs/preview/control-center.png"><img src="docs/preview/control-center.png" width="32%" alt="Main panel with media, network, brightness, volume, and shortcuts"></a>
  <a href="docs/preview/layout-editor.png"><img src="docs/preview/layout-editor.png" width="32%" alt="Layout editor with a compact player, resize handles, and undo controls"></a>
  <a href="docs/preview/preferences.png"><img src="docs/preview/preferences.png" width="32%" alt="Preferences for droplet interaction, motion, and hover delays"></a>
</p>

<p align="center"><sub>Left to right: main panel · layout editor · preferences. Click an image to enlarge it.</sub></p>

To try the effect in the GIF, open **＋ → 偏好** (Preferences) and select **黏稠** (Viscous). Move the pointer along the gap between two tiles, or press and hold one tile, drag it toward another, then slowly pull them apart.

| Task | How |
| --- | --- |
| Add apps and controls | Open **＋ → 应用** (Apps) or **系统控制** (System controls). Search by name or pinyin initials. Manage or remove items under **已添加** (Added). |
| Arrange tiles | Press and hold a tile or click the pencil. Drag a tile to move it or pull its bottom-right handle to resize it. Choose **完成** (Done) to save or **取消** (Cancel) to discard changes. |
| Undo and redo | Use the arrows at the top, or press <kbd>Ctrl</kbd> + <kbd>Z</kbd> to undo and <kbd>Ctrl</kbd> + <kbd>Y</kbd> or <kbd>Ctrl</kbd> + <kbd>Shift</kbd> + <kbd>Z</kbd> to redo. Each editing session keeps up to 32 steps. |
| Scale the panel | Drag the top-left handle, hold <kbd>Ctrl</kbd> while scrolling, or use the zoom buttons at the top of the **＋** page. The panel fits within the available workspace. |
| Tune the glass effect | Under **＋ → 偏好**, choose **轻盈** (Light), **自然** (Natural), or **黏稠** (Viscous). Enable merging on hover and drag, limit it to dragging, or turn it off. |
| Change the timing | Open on click only or after hovering for 0.3, 0.5, or 1 second. Close immediately, after 0.5 or 1 second, or manually. Resetting preferences preserves apps, zoom, and layout. |

<details>
<summary>See the Add Controls panel</summary>

<p align="center">
  <img src="docs/preview/add-controls.png" width="340" alt="Search for a system control, choose an app, or manage existing shortcuts">
</p>

</details>

## Compatibility and privacy

> **Upgrading?** Quit the previous version before extracting the new one. The executable name and data directory are unchanged. Your apps, layout, zoom, and preferences carry over without migration.

- **Local data:** Settings live in `%LOCALAPPDATA%\Atrium-GlassCenter-Community`. The download contains no personal shortcuts or settings. Add local apps again when switching computers. Avoid sharing this directory, logs, crash dumps, or screenshots containing account details or listening history.
- **Taskbar and devices:** GlassTide uses Explorer accessibility information to locate the network and volume icons and handles mouse input on those two targets. The app picker lists installed apps and local shortcuts. Brightness, wireless, and audio controls depend on Windows and hardware support.
- **Media:** GlassTide uses Windows media sessions first. Playback, track changes, and seeking depend on what the player exposes. For versions of NetEase Cloud Music without native session support, GlassTide may use the window title, player audio levels, the visible playback bar, and local metadata for the current queue. Loading artwork may contact NetEase's image servers over HTTPS.
- **Playback limits:** Without a system timeline, progress and seeking may be unavailable when the player is minimized or hidden in the tray. Restore its window or use a player that exposes a native media session. GlassTide doesn't invent playback progress. This community build doesn't read WeChat databases, scan NetEase process memory for playback time, or read liked-song lists.
- **Standalone mode:** Automatic updates, notification monitoring, and upstream desktop components are disabled. GlassTide shares Atrium's single-instance check, so the two cannot run side by side.

## Build from source

Use Windows 11 x64, Visual Studio 2022 with **Desktop development with C++** and MSVC v143, CMake 3.25 or newer, and a Windows SDK that includes `fxc.exe`. You don't need GoogleTest or the separate upstream settings app.

Open Developer PowerShell for VS 2022 in the repository root. A short local path is recommended.

```powershell
.\build.ps1 -Test
.\build\Release\Atrium.exe
```

- The script builds x64 Release. Omit `-Test` to build just the app. Use `-CMake` for the full path to `cmake.exe` and `-BuildDir` for a separate build directory. Start with a new empty build directory if you move the source or change toolchains.
- If CMake can't find `fxc.exe`, check your Windows SDK installation and `WindowsSdkVerBinPath`.
- The tests use temporary directories, synthetic graphics, and simulated input. They don't change tracks, adjust system volume, or send real mouse clicks. Graphics tests require D3D11 WARP and DirectComposition.
- For distribution, include only `Release/Atrium.exe`, `Release/locales/`, the license, attribution, and usage instructions. Don't ship the full build tree, debug symbols, or local data.

To run with an isolated data directory, first quit any running GlassTide or Atrium instance:

```powershell
& .\build\Release\Atrium.exe --development --data-dir (Join-Path $PWD 'local-data') --control-center
# Quit the instance launched from this executable path:
& .\build\Release\Atrium.exe --exit
```

To build the main executable directly with CMake:

```powershell
cmake -S native -B build -G "Visual Studio 17 2022" -A x64 -DATRIUM_DEVELOPMENT=ON -DATRIUM_BUILD_TESTS=OFF
cmake --build build --config Release --target atrium_core --parallel 2
```

## Droplet rendering and tests

<details>
<summary>Rendering comparisons, regression tests, and source files</summary>

![Round buttons and elongated controls shown apart, joined, and pulled apart again](docs/fusion.png)

The production HLSL shader rendered these frames offscreen against a synthetic background, not a user's desktop. The top row shows round buttons; the bottom row shows elongated controls. Each row shows separate, joined, and pulled-apart states. Run `.\build.ps1 -Test` to regenerate the color and alpha images under `neck-proof/` in the build directory.

| Component | Files relative to `native/` |
| --- | --- |
| Tile contact, damped springs, stretching, and separation | `core/ui/deck_droplet.h` |
| Glass surface, blending contours, and text decoration masks | `core/render/shaders/glass.hlsl`, `core/ui/deck_neck_mask.h` |
| Layout and edit history | `core/ui/deck_grid.h`, `core/ui/deck_history.h`, `core/ui/deck_editor.cpp` |
| Preferences and hover boundaries | `core/ui/deck_preferences.h`, `core/ui/control_deck.cpp`, `core/shell/quick_button.cpp` |
| Offscreen graphics, grid, and input regression tests | `tools/neck.cpp`, `core/deck_items_check.cpp`, `core/quick_button_check.cpp` |
| Device and media integration | `core/ui/deck_media.cpp`, `core/shell/deck_player.cpp` |

The effect approximates droplets with springs and implicit surfaces rather than simulating fluid dynamics. Tests compare the response at 60, 120, and 240 Hz time steps. They don't guarantee those frame rates on every device.

</details>

## Feedback and contributions

When [reporting an issue](https://github.com/16wulilaoshi/GlassTide/issues/new), include your Windows version, display scaling, monitor count, taskbar auto-hide setting, motion preset, steps to reproduce, and expected behavior. For media issues, include the player's name and version and whether it was visible, minimized, or in the tray. You don't need to share personal track names or logs.

Before submitting UI changes, run `.\build.ps1 -Test` and check different DPI settings, reversing a drag, and canceling an edit. Never commit local data, unauthorized assets, or third-party credentials.

## Credits and license

GlassTide is an independent community fork of [Atrium Desktop v3.3.0](https://github.com/wynter-yaxley/atrium-desktop/tree/3b4d6c652678f12058641a01b257fe44728778d1), not an official upstream release. The code and modifications are available under the [MIT License](LICENSE), with upstream copyright notices preserved. See [NOTICE.md](NOTICE.md) for attribution.

The screenshots use the community build's native rendering code with sample backgrounds, network names, and media information. The GIF uses GlassTide's droplet algorithm and glass shader with a simulated drag path at 0.55× speed.
