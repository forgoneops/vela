<p align="center"><img src="desktop/art/vela.png" width="84" alt="Vela icon"></p>
<h1 align="center">Vela</h1>
<p align="center">A native Linux browser built with Rust and Qt WebEngine</p>
<p align="center"><a href="https://github.com/forgoneops/vela/actions/workflows/desktop.yml"><img src="https://github.com/forgoneops/vela/actions/workflows/desktop.yml/badge.svg?branch=main" alt="Desktop build status"></a></p>

[Build the beta](#build-the-beta) · [Changelog](CHANGELOG.md#unreleased) · [Roadmap](ROADMAP.md) · [Project guide](AGENTS.md) · [Vela Engine](engine/README.md) · [Testing](docs/TESTING.md) · [Contributing](CONTRIBUTING.md)

![Vela's new tab page overlooking the Miami skyline](docs/desktop.png)

Vela lets you search a restored session without loading every page. Press **Ctrl+Shift+A**, type part of a title or tab group, and select the page you want. The other sleeping tabs stay asleep.

Use **Filter** or combine a search with `is:pinned`, `is:unloaded`, `is:grouped`, `is:muted` or `is:audio` (recently audible and not muted). For example, `research is:unloaded` finds matching restored tabs that have not loaded yet. Use the arrow keys to highlight a result. **Pin** and **Mute** act on that result without switching tabs. Mute is available only for loaded web tabs. Press Enter to switch or Escape to leave.

To organize a restored session, search for `is:unloaded is:ungrouped` and narrow the results by site. Choose **Group…** for the highlighted tab or **Group all…** for all matching browser tabs. Enter a name to create or join a group, or choose **Ungroup** to remove the label. **Undo** restores the previous groups for the last change while search stays open, even after you change the query. It skips closed or replaced tabs and tabs whose current group no longer matches the change. Groups are labels, not separate browsing profiles.

The **0.1.0-beta.1** desktop build uses the Chromium-based Qt WebEngine. [Vela Engine](engine/README.md), our experimental fork of Servo, also powers an [opt-in development tab](engine/README.md#live-tab) for local test pages. The goal is to keep browsing responsive on older laptops. We haven't published comparative performance results yet.

## Themes

Open **Menu → Themes** to switch between Miami Afterglow, Neon Current, Orchid Night and Signal Red. The palette changes immediately without replacing your wallpaper or recoloring websites. Use **Settings → Appearance** to mix backgrounds and accents. Private windows do not save theme changes.

![Neon Current and the grouped menu](docs/themes.png)

## Omarchy-A touch layout

Run `VELA_OMARCHY_A=1 QT_QPA_PLATFORM=wayland ./target/release/vela` from `desktop/` after building for the target system. Omit `VELA_OMARCHY_A` to keep the desktop layout. No compositor configuration changes are required.

Navigation moves to the bottom. Below 480 logical pixels the address field gets its own row, and Forward and the extensions shortcut leave the toolbar. Main navigation buttons have 44 × 44 logical pixel targets.

Tested in isolated x86_64 Wayland windows, not on ARM64 hardware. This is a Linux UI preview, not an Android build. Native Qt WebEngine availability, labwc, real touch input and the on-screen keyboard still need device verification.

![Omarchy-A layout preview in a 320 × 568 Wayland window](docs/touch.png)

## Build the beta

### Fast scrolling

If blank rectangles flash while scrolling quickly in regular tabs, close Vela and run `VELA_SCROLL_GUARD=1 ./target/release/vela` from `desktop/` after rebuilding. This opt-in workaround limits unusually large vertical wheel deltas. It trades distance per gesture for more time to draw new tiles. It does not change GPU settings or the experimental renderer. Restart without the variable to restore normal scrolling. See the [stress test](docs/TESTING.md#long-page-scrolling).

### Dependencies

Tested on Linux x86_64 with Wayland and Qt WebEngine 6.140.0. Use a current Rust toolchain with Cargo, a C++20 compiler, pkg-config, libsecret, Qt 6 WebEngine Widgets, Qt PDF and WebP support. On Arch Linux the relevant packages are `git`, `rust`, `base-devel`, `libsecret`, `qt6-webengine` and `qt6-imageformats`.

```sh
git clone https://github.com/forgoneops/vela.git
cd vela/desktop
cargo build --locked --release
target/release/vela --version
target/release/vela --private
```

Run `target/release/vela --help` for startup options. For a first look, use a separate test account. Without `--private`, Vela uses its local library and Qt WebEngine profile. Back up your data before importing anything. Importing a profile does not sync devices.

## See which tabs use resources

Press **Shift+Esc** to inspect Qt renderer processes. On Linux, RSS is resident memory in MiB and CPU is measured between samples about a second apart. One full core is 100%. Shared PIDs repeat the same numbers: do not add them up. These are not whole-browser or exclusive per-tab costs. A dash means unavailable or still sampling. Unloaded tabs stay asleep until you choose **Switch to tab**.

**Freeze tab** pauses an eligible hidden page without discarding it. Switching back resumes it. The control is disabled for visible, loading or recently audible pages, when Qt recommends keeping a page active or while a tracked download is running. Freezing pauses page work, including timers; it does not guarantee memory savings.

## Read a PDF offline

Press **Ctrl+O** to open a local PDF. For links, download the file first, then select **Preview PDF** in Downloads. You can also drop one local PDF on **Open or drop a PDF here** in Downloads. Preview reads the local file, not a verified copy of the server response. Vela checks for changes since it recorded completion. The reader opens in a separate window, not a browsing tab. It does not activate PDF links or send files to a conversion service.

Use Page Up and Page Down to turn pages, Ctrl+F and Enter to find text and advance through matches, and the zoom and Fit controls to resize the page. Ctrl+Shift+S saves an unchanged, owner-only copy under a new name. Existing files are never replaced. Choose a local filesystem supporting Linux unnamed temporary files and hard links. Escape closes the reader. Text search requires a text layer and stops at 10,000 hits. The reader accepts local files up to 64 MiB, does not prompt for passwords and rejects files that Qt cannot open without one. Page rendering is capped at 4096 pixels per side and 8 megapixels. Each browser process can open up to three readers. Private readers close with the browser. Opening a private PDF disables crash dumps for that browser process until exit. Qt PDF runs in a separate process, not a security sandbox. Use trusted files.

## Try it

<img src="docs/narrow.png" align="right" width="213" alt="Vela in a narrow Linux desktop window">

| Shortcut | Action |
| --- | --- |
| Ctrl+L | Select the address |
| Ctrl+Shift+E | Choose a search engine |
| Ctrl+Shift+A | Search, filter and group tabs |
| F10 or Alt+M | Open the browser menu |
| Ctrl+Alt+M | Toggle phone width in a web tab |
| Ctrl+O | [Open a local PDF](#read-a-pdf-offline) |
| Shift+Esc | [Inspect tab resources](#see-which-tabs-use-resources) |
| Ctrl+Shift+Y | Pin or unpin a tab |
| Ctrl+D | Add or remove a bookmark |
| Ctrl+Shift+O | Open the library |
| Ctrl+F | Find text on the page |
| Ctrl+Alt+D | Open network privacy settings |

On a new tab, press `Esc` to clear the field or `Enter` to open an address or run a search. You can also darken light websites in Settings and save the current page locally as Markdown.

<br clear="right">

## Inside the repository

| Directory | What it contains |
| --- | --- |
| [desktop/](desktop/) | Rust session, history and filtering logic, with a native C++ interface built using Qt Widgets |
| [engine/](engine/) | The Servo patch, additional source files and separate network and rendering tests for Vela Engine |
| [docs/](docs/TESTING.md) | Desktop test instructions and screenshots from isolated profiles |

The narrow screenshot shows a desktop window. There is no mobile release or cross-device sync yet. Extension support is partial. See the [changelog](CHANGELOG.md) for known limitations.

## Privacy and licensing

Searches go to your selected provider. Private windows do not hide your IP address. Filter lists ship with the source and do not update automatically.

Read the [security policy](SECURITY.md), [third-party notices](desktop/THIRD_PARTY.md), [filter list terms](desktop/filters/NOTICE.md) and [Servo license](engine/LICENSE). No separate redistribution license has been granted for the remaining original Vela code or artwork.
