# Changelog

## Unreleased

- Grouped the three-dot menu by task. Narrow windows and Omarchy-A now open categories in a single panel with a back control.
- Switch between [four interface themes](README.md#themes) from the menu. Regular windows remember the selection. Private changes are temporary.

- The [Vela Engine development build](engine/README.md#live-tab) now uses an optional Cargo configuration to reduce time spent encoding PNG frames during scrolling. Rebuild `vela-tab` with the updated command. Regular Qt WebEngine tabs are unchanged.

- Added an optional [scroll guard](README.md#fast-scrolling) for blank tiles during fast vertical scrolling in regular tabs. Large wheel jumps cover less distance. Added a long-page visual stress test for both renderers.

- Scroll trusted local pages with the mouse wheel in the experimental Vela Engine tab. Click a text field to type, edit and submit a form with Enter.

- If the experimental renderer stops, choose **Restart Vela Engine** to reload the local URL in the same tab. The browser does not retry automatically or switch to Qt. Unsaved page state is lost.

- Added an experimental [Omarchy-A touch layout](README.md#omarchy-a-touch-layout) with bottom navigation and a full-width address field on narrow screens. Fixed Back remaining disabled after navigation. ([#5](https://github.com/forgoneops/vela/pull/5))
- Added an opt-in [Vela Engine tab](engine/README.md#live-tab) for trusted local test pages on Linux. It supports clicks, back, forward and reload. Regular tabs still use Qt WebEngine. ([#4](https://github.com/forgoneops/vela/pull/4))

- Updated the new tab page with a full-color lighthouse, a sunset skyline and blue reflections on the water. ([#3](https://github.com/forgoneops/vela/pull/3))
- Added `vela --help` and `vela -h`. Both work without a display or a user profile. ([#1](https://github.com/forgoneops/vela/pull/1))
- Added separate [browser](ROADMAP.md) and [engine](engine/ROADMAP.md) roadmaps and English contributor documentation. ([#2](https://github.com/forgoneops/vela/pull/2))
- The [scroll test](docs/TESTING.md#long-page-scrolling) now reports gaps between visible updates separately from screenshot timing and the final stationary period.

## 0.1.0-beta.1

First Linux desktop beta, built from source. Run `vela --version` to identify a build. There is no automatic updater.

- The new tab page includes a lighthouse illustration, clear and submit controls, and a narrow layout. A line marks the active tab and a separate outline shows keyboard focus.
- Search sleeping tabs, pin pages and manage bookmarks and history.
- Darken light websites, export pages as Markdown, filter requests with EasyList and EasyPrivacy, and optionally send Global Privacy Control.

### Known limitations

Extension support is partial. Only use extensions you trust. DRM, codecs and sign-in flows may vary by system and website. The DNS test verifies the start of a TLS handshake, not a complete DNS lookup. There has been no independent security audit or comparative memory benchmark. Keep backups of important data.
