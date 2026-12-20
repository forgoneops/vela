# Testing Vela Desktop

Run these commands from `desktop/` on Linux. GUI tests use a separate Sway compositor, D-Bus, `grim`, `wtype`, `at-spi2-core` and system Python with `python-gobject` and `python-pillow`. Install `desktop-file-utils` for launcher validation. Paths assume Arch Linux. Never run these tests as root or against a personal profile.

```sh
set -e
out=$(mktemp -d)
c++ -fPIC -std=c++17 tests/engine_gesture.cpp $(pkg-config --cflags --libs Qt6Widgets) -o "$out/gesture"
QT_QPA_PLATFORM=offscreen "$out/gesture"
c++ -fPIC -std=c++17 tests/engine_navigation.cpp $(pkg-config --cflags --libs Qt6Widgets) -o "$out/navigation"
QT_QPA_PLATFORM=offscreen timeout 15 "$out/navigation"
cargo fmt --check
cargo test --locked
cargo build --release --locked
desktop-file-validate vela.desktop
target/release/vela --version
mkdir -p ../port
for t in quick network tabsearch find pins night markdown styles history addons; do
  /usr/bin/python3 tests/headless.py /usr/bin/python3 "tests/release_$t.py" "$PWD/target/release/vela"
done
/usr/bin/python3 tests/headless.py /usr/bin/python3 tests/release_bar.py "$PWD/target/release/vela" "$PWD/../port/home-"
/usr/bin/python3 tests/headless.py /usr/bin/python3 tests/release_bar.py "$PWD/target/release/vela" "$PWD/../port/empty-" empty
```

## Menu and themes

Run `/usr/bin/python3 tests/headless.py /usr/bin/python3 tests/release_resources.py "$PWD/target/release/vela"` from `desktop/` with AT-SPI and wtype. Repeat with `--narrow` after the binary path. Compile `c++ -std=c++20 -fPIC tests/no_auto_sleep.cpp $(pkg-config --cflags --libs Qt6Core) -o "$out/noauto"` and append `--no-auto "$out/noauto"` to check manual freeze with the idle timer disabled. The synthetic session checks live renderer readings, unloaded pages, selection across refreshes and freeze/resume without reloading. The time to the resumed animation-frame beacon includes accessibility and loopback overhead, not just rendering.

For the PDF reader, run `/usr/bin/python3 tests/headless.py /usr/bin/python3 tests/release_documents.py "$PWD/target/release/vela"` from `desktop/` with Ghostscript, Pillow and AT-SPI. Repeat with `--private` after the binary path. The local fixture verifies page colors, search highlight, zoom, copy bytes, cancellation and a completed download. Compile `c++ -std=c++20 -fPIC tests/document_errors.cpp $(pkg-config --cflags --libs Qt6Pdf Qt6Widgets) -o "$out/errors"` and run `QT_QPA_PLATFORM=offscreen timeout 20 "$out/errors"` with qpdf installed for rejection and synthetic drop checks.

Build the [virtual pointer](../engine/README.md#what-changes-in-the-engine) first. From `desktop/`, run `/usr/bin/python3 tests/headless.py /usr/bin/python3 tests/release_themes.py "$PWD/target/release/vela" "$out/seat"`. The test uses the default desktop layout, checks all four theme palettes, then restarts in a 390 × 844 touch layout to check persistence, back navigation and theme selection. It uses a virtual pointer, not a physical touchscreen.

## Long-page scrolling

Build the virtual pointer as in the [engine guide](../engine/README.md#what-changes-in-the-engine). From `desktop/`, use the same release binary and 1280 × 800 isolated display for each run:

```sh
scroll_test() {
  /usr/bin/python3 tests/headless.py /usr/bin/python3 tests/release_scroll.py "$PWD/target/release/vela" "$out/seat" "$@"
}
scroll_test --evidence "$out/normal.png"
scroll_test --guard --evidence "$out/guard.png"
scroll_test --engine "$VELA_ENGINE_BIN" --evidence "$out/engine.png"
```

The test sends 480 large wheel events over a local page of 6,000 colored bands. It checks stripe order and continuity during motion and after settling. An invalid sample fails the run and saves the first affected frame if requested. The unguarded comparison can fail on slower systems. Distinct band positions are a movement check, not FPS. The test timestamps each completed capture and reports median, nearest-rank p95 and worst gaps between observed band changes. Invalid frames break the sequence. Compare capture cadence and the final stationary interval separately. These are not compositor timings or input latency; the page may have reached an edge. The guard reduces distance, so this is not an equal-speed benchmark. A pass cannot exclude artifacts on other hardware or between samples.

## What to check

Run `/usr/bin/python3 tests/headless.py /usr/bin/python3 tests/release_touch.py "$PWD/target/release/vela"` from `desktop/` to compare desktop and touch layouts. The test resizes the window to simulate reduced space, navigates between two local pages, goes back and opens a tab. It does not emulate a physical touchscreen or launch a virtual keyboard.

- **Isolation:** Confirm `HEADLESS-1`, a successful exit code and the expected assertions. Opening a window alone does not count as a pass.
- **New tab:** The test uses a loopback server. Clearing the input and pressing Escape must not send requests. Submitting the test address must load `/read`.
- **Network:** Check Global Privacy Control, pausing filters and the start of a TLS handshake after restart. The handshake alone does not prove DNS resolution.
- **Markdown:** Check cancellation, Unicode preservation, dynamic text and exclusion of private fields.
- **Extensions:** The sample extension tests selected APIs, not the entire Chrome Web Store.

Compare the 420, 760, 799, 800 and 1280 px screenshots and the short window. Check the search field, lighthouse, layout transition and active tab outline. Never publish personal bookmarks or profile data.

The desktop workflow builds the app and runs Rust tests. Run GUI checks separately. For the standalone renderer, follow the [Vela Engine test guide](../engine/README.md#verify-the-engine).
