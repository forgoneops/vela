# Vela Engine

Vela Engine is an experimental browser engine based on [Servo at `de9da00dea`](https://github.com/servo/servo/tree/de9da00dea77dee45444a07f1091dc27a291379a). It runs in a standalone shell or in an experimental tab on the development branch. The released [Linux beta](../README.md) uses Qt WebEngine.

## Live tab

After building the matching helper, run `python3 engine/test_navigation.py /path/to/vela-tab` from the Vela repository root (Linux, Pillow). The test holds a local response open during resize, checks the first destination pixels after a link click and exercises Back during loading, history boundaries, reload, redirects, stopped documents, iframe links and HTTP 204/205 responses on an existing tab. The history tests check the first visible frame after Back and Forward from an anchor, a nonzero starting offset and repeated URLs. They cover the viewport of a live document, not nested scrolling areas or restoration after a reload. Each entry keeps its own `history.scrollRestoration` mode. A `popstate` handler can switch to `manual` to keep its own scroll position. Pushing a new entry in that handler cancels the previous entry’s pending restoration, while replacing its state in `auto` mode retains it. These event-ordering choices can differ from Qt WebEngine.

If the renderer exits unexpectedly, the tab clears the last frame and displays an error. **Restart Vela Engine** starts a fresh process and requests the local URL again. It does not restore form values, JavaScript state or navigation history. Close the tab instead if you do not want to repeat the request.

After following the Linux build instructions below, run this in the patched Servo checkout:

```sh
CARGO_PROFILE_DEV_DEBUG=0 CARGO_INCREMENTAL=0 cargo --config vela/frame-dev.toml build --locked -p servoshell --bin vela-tab -j3
```

The config optimizes `png` and `fdeflate` in the development build without changing the frame format. The first build may recompile dependent crates. Omit `--config vela/frame-dev.toml` to compare with the standard development build. Keep separate copies of the helpers because both commands write the same path. Compare them with the [long-page test](../docs/TESTING.md#long-page-scrolling).

Build Vela Desktop from the same Vela revision. The desktop sends a `nav_id` with each load, reload and history command. Only a matching frame releases the input lock. A history no-op also returns a fresh frame, so the tab cannot accept clicks on stale pixels. A missing response after 30 seconds stops the helper and offers manual restart, not an automatic retry. From `desktop/`, point the helper at a trusted local test page you already serve:

```sh
VELA_ENGINE_BIN="$PWD/../../vela-engine-lab/target/debug/vela-tab" \
VELA_ENGINE_TAB=http://127.0.0.1:8080/ target/release/vela
```

The extra tab displays a Vela Engine label, title and URL. Scroll with the wheel or drag with the left mouse button. Click a field to type. A click activates on release; dragging across a link does not open it. Basic editing keys and Enter go to the focused WebView. Ctrl+W closes the tab. The tab is not restored. A missing helper shows an error rather than loading the page in Qt.

Input travels over private pipes to a persistent Servo WebView. Use only a trusted binary, synthetic data and trusted local content. This prototype is not a sandbox for untrusted sites. IME composition, clipboard shortcuts and touch gestures are not covered by this input path.

[Engine roadmap](ROADMAP.md) · [Desktop roadmap](../ROADMAP.md) · [MPL 2.0](LICENSE)

## What changes in the engine

To test the live tab on Linux, set `WLR_POINTER_XML` to the path of `wlr-virtual-pointer-unstable-v1.xml` from wlr-protocols and `VELA_ENGINE_BIN` to the absolute path of the built `vela-tab`. With the [GUI test dependencies](../docs/TESTING.md), Wayland development files and `wayland-scanner` installed, run from `desktop/`:

```sh
set -e
out=$(mktemp -d)
wayland-scanner client-header "$WLR_POINTER_XML" "$out/pointer.h"
wayland-scanner private-code "$WLR_POINTER_XML" "$out/protocol.c"
cc -I"$out" tests/bar_pointer.c "$out/protocol.c" -lwayland-client -o "$out/seat"
/usr/bin/python3 tests/headless.py /usr/bin/python3 tests/release_engine.py "$PWD/target/release/vela" "$VELA_ENGINE_BIN" "$out/seat"
```

- **Network filtering:** The build compiles EasyList and EasyPrivacy into a network index. The HTTP loader checks subresources before service workers and CORS preflights, including redirect targets. Top-level documents skip this filter.
- **Beacon control:** A separate policy blocks cross-site `sendBeacon` requests by default. EasyPrivacy also includes `*$ping,third-party`, so turning off only the beacon policy may still block the request.
- **Global Privacy Control:** An opt-in preference controls the `Sec-GPC` request header and the JavaScript signal in windows and workers.

## Build on Linux

`servo.patch` modifies upstream files. `overlay/` holds new source files and tests. The build reuses the [bundled filter lists](../desktop/filters/NOTICE.md) without a second download.

Install the [Servo build dependencies](https://book.servo.org/building/building.html). Start at the root of the Vela repository. Use a fresh sibling directory named `vela-engine-lab` so you do not overwrite an existing checkout.

```sh
set -e
repo=$PWD
git clone --filter=blob:none --no-checkout https://github.com/servo/servo.git ../vela-engine-lab
cd ../vela-engine-lab
git checkout --detach de9da00dea77dee45444a07f1091dc27a291379a
git apply --check "$repo/engine/servo.patch" && git apply "$repo/engine/servo.patch"
cp -R "$repo/engine/overlay/." .
cp "$repo/desktop/filters/easylist.txt" "$repo/desktop/filters/easyprivacy.txt" vela/filters/
CARGO_PROFILE_DEV_DEBUG=0 CARGO_INCREMENTAL=0 cargo build --locked -p servoshell --bin servoshell -j3
```

## Verify the engine

From `vela-engine-lab`, use Python 3 and ImageMagick (`magick`) to run the tests against `target/debug/servoshell`:

```sh
for suite in filters beacons gpc render; do
  python3 "vela/test_$suite.py" || exit 1
done
```

| Test | Expected result |
| --- | --- |
| `filters` | The server receives the control script but not the blocked scripts or the blocked redirect target. Disabling the filter restores all requests. |
| `beacons` | Same-site beacons and the control fetch work. Cross-site beacons reach the test server only when both blocking mechanisms are off. |
| `gpc` | The HTTP header and JavaScript values agree with the selected preference in the page and worker. |
| `render` | The 960 × 480 and 390 × 480 outputs match the expected responsive layout at the sampled pixels. |

## Runtime preferences

Pass `--pref=name=value` to `servoshell`. These are engine flags, not options for the desktop beta.

| Preference | Default |
| --- | --- |
| `vela_network_filters` | `true` |
| `vela_block_cross_site_beacons` | `true` |
| `vela_global_privacy_control` | `false` |

## Android readiness

Run `python3 vela/android_preflight.py --help` with Python 3.11 or later. Run it without arguments to inspect the local SDK, NDK, JDK and Rust target. A missing dependency results in a nonzero exit code. This check does not build an APK. A narrow desktop render is not an Android device test.
