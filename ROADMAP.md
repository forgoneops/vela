# Vela roadmap

[Desktop beta](README.md) · [Engine milestones](engine/ROADMAP.md) · [How to contribute](CONTRIBUTING.md)

These are development priorities, not release dates. Desktop and mobile work run in parallel. Each milestone below includes a way to tell when it is ready.

## Available in the Linux beta

- Restore a session, search unloaded tabs and load a page on selection.
- Pin tabs, manage bookmarks and history, and export a page as Markdown.
- Filter requests with bundled EasyList and EasyPrivacy rules, opt into Global Privacy Control and darken light websites.
- Use a subset of extension APIs. Compatibility varies by extension.

## Where we want to be

Vela should be a daily browser on a laptop with integrated graphics. A user should be able to move from another browser, reopen a large session, read a document, work offline and pick up bookmarks on a phone. An agent should be able to read a page without taking control of the user’s window. These are targets, not beta claims.

[Working agreement](AGENTS.md) · [Open proposals](https://github.com/forgoneops/vela/pulls) · [Merged changes](CHANGELOG.md#unreleased)

## Delivery order

| Priority | User outcome | Acceptance test |
| --- | --- | --- |
| Now: rendering | Quickly scroll a long article without blank rectangles or a frozen page. | Recheck the reported page on affected hardware with consent. Compare the same input and the same distance separately. Log rendering mode, zoom, invalid frames and gaps between visible updates. The optional guard reduces distance; it is not a root fix. |
| Now: navigation | Find tools by category, switch palettes instantly and keep the Miami artwork. | Reach actions by keyboard and pointer, return from a category on a narrow screen, restart and verify the saved theme. Private changes must not persist. |
| Next: documents | Open a PDF from a link, file picker or drop, search it and save a copy. | Test offline, malformed, encrypted and large files, cancellation and private history. Keep downloads available. PDF export is not PDF viewing. Start Office support with an explicit external-app handoff; evaluate local preview separately. |
| Next: resource controls | See costly tabs, sleep an idle tab and restore it without losing work. | Measure memory, idle CPU and wake time. Protect active audio, downloads and unsaved forms. Never advertise limits that are only estimates. |
| Next: migration and agents | Import bookmarks from Brave and use an isolated reader without disturbing the current tab. | Preview import, check duplicates and rollback. Verify that reader cancellation stops work and that sharing page content requires a separate action. |
| Later: continuity | Use the same library on desktop and mobile. | Pass the device and encrypted sync checks below. Test recovery and deletion before accepting real data. |

## In development

| Work | Current state | Next checkpoint |
| --- | --- | --- |
| Vela Engine | [Experimental tab](engine/README.md#live-tab) with local navigation, manual restart, wheel scrolling and basic form input | Verify touch scrolling and field focus without accidental link activation. |
| Mobile | Android ARM64 toolchain checks and narrow desktop rendering tests | Build an APK and exercise navigation, text input and tab switching on a device. |
| Desktop reliability | Automated builds and local GUI tests | Reproduce restore, navigation and extension behavior on a clean installation with a published compatibility matrix. |

## Planned

- **Performance on older hardware.** Publish cold startup time, memory use and idle CPU for the same pages and restored sessions on the same machine. Include hardware, software versions and raw measurements.
- **Desktop and mobile sync.** Start with bookmarks. Define encryption, key recovery and deletion semantics before exchanging personal data. Test two-way edits, offline changes and conflicts across isolated profiles.
- **Dark mode on both platforms.** Test bright pages, sites with their own dark themes, forms, images and per-site exceptions. Check text contrast on each platform.
- **Extension compatibility.** Track supported APIs, permissions and known failures against reproducible fixtures. Keep unsupported extensions clearly identified.
- **Interface polish.** Validate keyboard navigation, focus, touch targets, text scaling and responsive layouts after each feature settles.

A successful desktop build does not count as a mobile release or an engine integration test. Update this page when a change ships and link to the evidence in its pull request.
