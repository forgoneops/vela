# Vela roadmap

[Desktop beta](README.md) · [Engine milestones](engine/ROADMAP.md) · [How to contribute](CONTRIBUTING.md)

These are development priorities, not release dates. Regular tabs use Qt WebEngine. The experimental renderer and mobile targets have separate acceptance tests. Each milestone below includes a way to tell when it is ready.

## Available in the Linux beta

- Restore a session, search unloaded tabs and load a page on selection.
- Pin tabs, manage bookmarks and history, and export a page as Markdown.
- Filter requests with bundled EasyList and EasyPrivacy rules, opt into Global Privacy Control and darken light websites.
- Use a subset of extension APIs. Compatibility varies by extension.

## Merged since the source beta

Build from `main` for these changes. See the [changelog](CHANGELOG.md#unreleased) for limits and dependencies.

| Task | How to try it | Merged in |
| --- | --- | --- |
| Check a narrow layout | Press Ctrl+Alt+M to limit the current page to 390 logical pixels. This does not emulate a phone. | [#19](https://github.com/forgoneops/vela/pull/19) |
| Navigate the compact menu | Press F10 or Alt+M. Right opens a category and Left returns to the same entry. | [#20](https://github.com/forgoneops/vela/pull/20) |
| Organize tabs without loading them | Press Ctrl+Shift+A to filter, pin, mute or group results. Undo the last group change before closing search. | [#21](https://github.com/forgoneops/vela/pull/21), [#22](https://github.com/forgoneops/vela/pull/22) |
| [Read a PDF offline](README.md#read-a-pdf-offline) | Press Ctrl+O or preview a completed download in a separate window. Download linked files first. | [#23](https://github.com/forgoneops/vela/pull/23) |
| [Inspect tab resources](README.md#see-which-tabs-use-resources) | Press Shift+Esc to see renderer memory and sampled CPU or freeze an eligible background page. Several tabs can share a renderer. | [#24](https://github.com/forgoneops/vela/pull/24) |

## Where we want to be

Vela should be a daily browser on a laptop with integrated graphics. A user should be able to move from another browser, reopen a large session, read a document, work offline and pick up bookmarks on a phone. An agent should be able to read a page without taking control of the user’s window. These are targets, not beta claims.

[Working agreement](AGENTS.md) · [Open proposals](https://github.com/forgoneops/vela/pulls) · [Merged changes](CHANGELOG.md#unreleased)

## Delivery order

| Priority | User outcome | Acceptance test |
| --- | --- | --- |
| Now: rendering | Quickly scroll a long article without blank rectangles or a frozen page. | Recheck the reported page on affected hardware with consent. Compare the same input and the same distance separately. Log rendering mode, zoom, invalid frames and gaps between visible updates. The optional guard reduces distance; it is not a root fix. |
| Now: navigation | Keep the menu usable at large text sizes and narrow widths. | Reach actions by keyboard and pointer, return from a category on a narrow screen, restart and verify the saved theme. Private changes must not persist. |
| Next: documents | Open linked PDFs by choice and hand Office files to a local application. | Test offline, malformed, encrypted and large files, cancellation and private history. Keep downloads available. PDF export is not PDF viewing. Start Office support with an explicit external-app handoff; evaluate local preview separately. |
| Next: resource controls | Verify freeze and resume on modest hardware without losing work. | Measure memory, idle CPU and wake time. Protect active audio, downloads and unsaved forms. Never advertise limits that are only estimates. |
| Next: migration and agents | Import bookmarks from Brave and use an isolated reader without disturbing the current tab. | Preview import, check duplicates and rollback. Verify that reader cancellation stops work and that sharing page content requires a separate action. |
| Later: continuity | Use the same library on desktop and mobile. | Pass the device and encrypted sync checks below. Test recovery and deletion before accepting real data. |

### Known issue: blank tiles during fast scrolling

The [long-page test](docs/TESTING.md#long-page-scrolling) reproduced blank areas during motion in regular Qt tabs on Linux with software rendering. The page looked correct after it stopped. Check when the next viewport becomes ready on affected hardware before changing defaults. [Scroll Guard](README.md#fast-scrolling) is an optional workaround, not a fix.

## In development

| Work | Current state | Next checkpoint |
| --- | --- | --- |
| Vela Engine | [Experimental tab](engine/README.md#live-tab) with local navigation, manual restart, pointer dragging, history scroll restoration and basic form input | Verify touch scrolling and field focus without accidental link activation. |
| Mobile | Android ARM64 toolchain checks and narrow desktop rendering tests | Build an APK and exercise navigation, text input and tab switching on a device. |
| Desktop reliability | Automated builds and local GUI tests | Reproduce restore, navigation and extension behavior on a clean installation with a published compatibility matrix. |

## Planned

- **Performance on older hardware.** Publish cold startup time, memory use and idle CPU for the same pages and restored sessions on the same machine. Include hardware, software versions and raw measurements.
- **Desktop and mobile sync.** Start with bookmarks. Define encryption, key recovery and deletion semantics before exchanging personal data. Test two-way edits, offline changes and conflicts across isolated profiles.
- **Dark mode on both platforms.** Test bright pages, sites with their own dark themes, forms, images and per-site exceptions. Check text contrast on each platform.
- **Extension compatibility.** Track supported APIs, permissions and known failures against reproducible fixtures. Keep unsupported extensions clearly identified.
- **Interface polish.** Validate keyboard navigation, focus, touch targets, text scaling and responsive layouts after each feature settles.

A successful desktop build does not count as a mobile release or an engine integration test. Update this page when a change ships and link to the evidence in its pull request.
