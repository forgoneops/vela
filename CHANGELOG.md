# Changelog

[Build Vela](README.md#build-the-beta) · [Browser roadmap](ROADMAP.md) · [Engine roadmap](engine/ROADMAP.md) · [Open proposals](https://github.com/forgoneops/vela/pulls)

## Unreleased

Changes on `main` since the source beta. Rebuild to use them. Open pull requests are not included.

### Desktop

- **Tab resources.** Shift+Esc shows renderer RSS and sampled CPU on Linux, labels shared processes and lets you freeze an eligible background page or switch to a tab. [#24](https://github.com/forgoneops/vela/pull/24)
- **Offline PDF reader.** Open a local document with Ctrl+O, preview a completed PDF download or drop one file in Downloads. Search text, change pages, zoom and save a copy. Requires Qt PDF. Files over 64 MiB and PDFs requiring a password are not supported. [#23](https://github.com/forgoneops/vela/pull/23)
- **Tab groups.** In tab search, group one result or all matching browser tabs without opening them. Ungroup explicitly, find ungrouped tabs with `is:ungrouped`, or undo the last group change before closing search. [#22](https://github.com/forgoneops/vela/pull/22)
- **Tab search.** Filter by pinned, unloaded, grouped, muted or recently audible tabs. Pin or unpin a result without loading it, or mute a background web tab without switching to it. [#21](https://github.com/forgoneops/vela/pull/21)
- **Keyboard menu.** Press Alt+M or F10 to open the browser menu. In the compact menu, Right opens a category and Left or Escape returns to the same entry. Escape at the top closes the menu. [#20](https://github.com/forgoneops/vela/pull/20)
- **Phone width preview.** Press Ctrl+Alt+M in a web tab to center the page at up to 390 logical pixels without reloading it. Press again to restore the full width. This does not emulate a phone. [#19](https://github.com/forgoneops/vela/pull/19)
- **Menu and themes.** Browse actions by task, navigate categories in one panel on narrow screens and switch between [four themes](README.md#themes). Regular windows remember the selection. Private changes are temporary. [#11](https://github.com/forgoneops/vela/pull/11)
- **Fast scrolling.** [Scroll Guard](README.md#fast-scrolling) can reduce blank tiles in regular tabs by limiting large vertical jumps. It is off by default and reduces the distance covered per gesture. [#8](https://github.com/forgoneops/vela/pull/8)
- **New tab.** The Miami skyline now has a full-color lighthouse, sunset and reflections on the water. [#3](https://github.com/forgoneops/vela/pull/3)
- **Command line.** `vela --help` and `vela -h` work without a display or profile. [#1](https://github.com/forgoneops/vela/pull/1)

### Vela Engine · experimental

- **Window resizing.** The experimental Linux tab waits for the page to update its layout before showing the first frame at a new size. During rapid resizing it can skip intermediate sizes. Rebuild `vela-tab` to use the fix. [#18](https://github.com/forgoneops/vela/pull/18)

- **Reload tests.** Linux tests now check that resizing a tab during a slow reload does not expose the old page as the new one. They cover delays before headers and before the response body. No runtime change. [#17](https://github.com/forgoneops/vela/pull/17)

- **Scroll position.** On local pages, Back and Forward now restore the viewport after fragment jumps and `pushState` calls, including separate entries with identical URLs. Pages can opt out with `history.scrollRestoration = "manual"`. This applies to the current document, not nested scroll areas or a restarted tab. [#16](https://github.com/forgoneops/vela/pull/16)

- **Pointer gestures.** On Linux, drag to scroll a local page without following a link under the pointer. A click activates on release. Changing frame dimensions cancels a pending gesture. During load, reload and history traversal, the tab ignores input until the matching frame arrives, even at the end of the history list. Opening or reloading a local URL that returns HTTP 204 or 205 now leaves the existing page usable. Rebuild both Vela and `vela-tab`. [#15](https://github.com/forgoneops/vela/pull/15)

- **Frame encoding.** Rebuild the helper with the [optional Cargo settings](engine/README.md#live-tab) to reduce PNG encoding time during development. Regular Qt tabs are unchanged. [#9](https://github.com/forgoneops/vela/pull/9)
- **Input.** Scroll, edit a text field and submit it with Enter in a local test page. [#7](https://github.com/forgoneops/vela/pull/7)
- **Recovery.** Restart a failed renderer in the same tab by choice. This reloads the URL without restoring form values, script state or history. [#6](https://github.com/forgoneops/vela/pull/6)
- **Live tab.** Open trusted local pages in the [opt-in engine tab](engine/README.md#live-tab), follow links, go back or forward and reload. Ordinary tabs still use Qt WebEngine. [#4](https://github.com/forgoneops/vela/pull/4)

### Omarchy-A · Linux preview

- **Touch layout.** Enable [bottom navigation](README.md#omarchy-a-touch-layout) and a full-width address field on narrow screens. Back now becomes available after navigation. This is not an Android release. [#5](https://github.com/forgoneops/vela/pull/5)

### Project and testing

- The [browser roadmap](ROADMAP.md#merged-since-the-source-beta) now lists shortcuts for changes on `main`. The [engine roadmap](engine/ROADMAP.md#experimental-desktop-tab) links to the gesture tests and distinguishes desktop results from hardware checks.

- Added a [project guide](AGENTS.md), browser priorities and engine acceptance gates. The [long-page test](docs/TESTING.md#long-page-scrolling) reports gaps between visible updates separately from screenshot timing and the final stationary period on both rendering paths. [#14](https://github.com/forgoneops/vela/pull/14)
- Added separate [browser](ROADMAP.md) and [engine](engine/ROADMAP.md) roadmaps and English contributor documentation. ([#2](https://github.com/forgoneops/vela/pull/2))

## 0.1.0-beta.1

First Linux desktop beta, built from source. Run `vela --version` to identify a build. There is no automatic updater.

- The new tab page includes a lighthouse illustration, clear and submit controls, and a narrow layout. A line marks the active tab and a separate outline shows keyboard focus.
- Search sleeping tabs, pin pages and manage bookmarks and history.
- Darken light websites, export pages as Markdown, filter requests with EasyList and EasyPrivacy, and optionally send Global Privacy Control.

### Known limitations

Extension support is partial. Only use extensions you trust. DRM, codecs and sign-in flows may vary by system and website. The DNS test verifies the start of a TLS handshake, not a complete DNS lookup. There has been no independent security audit or comparative memory benchmark. Keep backups of important data.
