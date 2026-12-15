# Vela Engine roadmap

[Build and test](README.md) · [Browser roadmap](../ROADMAP.md)

The engine runs in a standalone shell and an opt-in desktop tab for trusted local pages. Regular tabs still use Qt WebEngine. These milestones describe acceptance criteria, not release dates.

## Working in the standalone shell

- Subresource filtering with bundled EasyList and EasyPrivacy rules, including redirects.
- Cross-site beacon controls that can be tested independently of list filtering.
- Opt-in Global Privacy Control for HTTP requests, windows and workers.
- Rendering checks at two viewport sizes and a toolchain check for Android ARM64.

## From local prototype to a browser engine

Vela Engine is a maintained fork based on Servo. Its first job is to make a local article readable, interactive and recoverable in the real browser window. Keep Qt WebEngine as the baseline and default while this work proceeds.

| Gate | Deliverable | Stop condition |
| --- | --- | --- |
| E1 · Input and motion | Tap a link once, drag across it without navigation, then focus, edit and submit a field in the same process. Exercise release without an intermediate move, cancellation and scaled viewports. | Any unintended request, stale click, blank band or stuck page blocks promotion. |
| E2 · Frame delivery | Measure paint, readback, encoding, payload size, transfer and visible change intervals. Compare the current PNG path with a bounded shared-memory prototype on identical workloads. | Reject pixel differences, unbounded queues, stale frames after resize, leaked resources on crash or a gain smaller than run-to-run variation. Keep the baseline available for comparison. |
| E3 · Compatibility and isolation | Publish a fixture matrix for navigation, fonts, forms, storage, media, downloads, redirects, privacy and permissions. Review process isolation and upstream security updates. | Keep untrusted sites out until the boundary is reviewed. Loopback checks alone are not a sandbox. |
| E4 · Opt-in pilot | After approval, allow a limited pilot with visible engine identity, clear errors and an explicit recovery path. | Do not silently switch renderers, migrate a real profile or change the default. Record failures and a tested rollback before expanding scope. |

## Parallel targets

### Experimental desktop tab

The [live tab](README.md#live-tab) supports clicks, back, forward, reload and close. A renderer failure shows an error and offers a manual restart without falling back to Qt.

The Wayland test checks scrolling in both directions, editing a Unicode value and submitting it to a local server in the same renderer process. Next, distinguish a tap from a drag and verify that scrolling across a link does not activate it.

### Android ARM64

Verify the required toolchain, build an APK and launch it on a physical device. Test touch scrolling, keyboard input, rotation, navigation and returning from the background. Record the device, Android version and engine revision.

## Before broader use

| Area | Evidence required |
| --- | --- |
| Web compatibility | Repeatable tests for forms, layout, JavaScript, media and storage, with unsupported cases listed. |
| Privacy | Verify redirect handling, origin boundaries, permissions, private storage and deletion across restarts. |
| Site appearance | Check contrast, images and forms on light pages and preserve sites that already supply a dark theme. |
| Performance | Compare startup, idle CPU, memory and scrolling with the same pages and hardware. Report regressions as well as improvements. |
| Upstream maintenance | Apply the patch and overlay to a fresh pinned checkout, review upstream security changes and rerun the engine suite before updating the pin. |

A change to the default renderer requires an explicit decision after these checks. A successful build alone is insufficient.
