<!-- omh:agent-instructions:begin -->
# Vela | Working agreement

Read this before taking a task. Codex and Hermes use this root file. Give other contributors this file explicitly. Keep product priorities in the [browser roadmap](ROADMAP.md) and renderer decisions in the [engine roadmap](engine/ROADMAP.md). Use the [changelog](CHANGELOG.md#unreleased) for merged work, not proposals.

## Build and test

Linux with the [desktop prerequisites](README.md#build-the-beta), cached dependencies and the pinned [engine checkout](engine/README.md#build-on-linux). Run in the directory indicated. Verification refers to local execution, not CI.

| Directory | Command | Evidence |
| --- | --- | --- |
| `desktop/` | `cargo fmt --check` | verified (exit 0, 2026-12-15) |
| `desktop/` | `cargo test --locked --offline` | verified (exit 0, 2026-12-15) |
| `desktop/` | `cargo build --release --locked --offline -j3 -q` | verified (exit 0, 2026-12-15) |
| Patched Servo root | `CARGO_PROFILE_DEV_DEBUG=0 CARGO_INCREMENTAL=0 cargo test --locked --offline -j3 -p servoshell --bin vela-tab -q` | verified (exit 0, 2026-12-15) |

## Generated files and sources

Never hand-edit build output. The desktop build above regenerates `OUT_DIR/generic.txt` and `OUT_DIR/network.dat` from the bundled lists through `desktop/build.rs`. The desktop test command exercises selector and network behavior. For filter updates compare the source lists byte for byte with the engine copies, preserve notices and run the [engine checks](engine/README.md#verify-the-engine).

The tracked patch represents changes to upstream files. New files belong in the overlay. Recreate the checkout from the pinned revision in a fresh directory, not over a contributor’s working fork. Check patch application, compare overlay files byte for byte and test the rebuilt helper. Never push Vela work to Servo upstream by default.

## Direction and next work

Build an everyday browser for modest hardware, with optional tools for agents. Keep ordinary browsing usable while Vela Engine develops independently from its Servo base. The goal is a renderer we can maintain, not a race to change the default.

- **Now:** reproduce the fast-scroll report on real hardware. Measure missing content and motion separately. Close the tap-versus-drag gap on a live engine page. Keep the compact menu and theme work independent of renderer changes.
- **Next:** local PDF reading, then controlled document opening and resource controls. In parallel, compare a bounded frame transport against the current path. Keep the simpler path if the proposed replacement loses on real pages.
- **Later:** trusted browsing beyond fixtures only after the engine gates. Validate physical mobile input before sync. Require an explicit release decision for a default renderer change, new network service or redistribution terms.

## Work and handoff

Start from current main. Check open pull requests and assign non-overlapping files before parallel work. Review fork changes at their exact head in isolation, without credentials or personal data. Do not mix a contributor’s changes into another PR. Use English throughout the repository. Follow [contribution rules](CONTRIBUTING.md) and update Unreleased in the same PR. Preserve other pending entries when integrating branches.

Record the failing case, narrow change, tested revision and binary, environment, measured result, remaining gaps and rollback in the PR. Report local, CI, merged, installed and released states separately. Use the [isolated GUI tests](docs/TESTING.md) with synthetic profiles. Keep private tabs, credentials and real browsing data out of fixtures and artifacts.

## Mistakes to avoid

- A clean screenshot after scrolling hid blank tiles during motion. Capture the movement; a clean but frozen frame also fails.
- Faster compression settings produced larger messages and slower delivery. Compare encoding, bytes, transfer and visible updates together; do not infer FPS from unique positions.
- Desktop CI did not exercise the Servo helper. Verify visible pixels, actual form values and process identity. Never silently retry a failed renderer in Qt.
- A narrow desktop window did not establish mobile readiness. Test touch, rotation and the on-screen keyboard on the target device.
- Keep an independent agent reader separate from sharing a live tab. Require a preview, explicit scope and cancellation before any handoff. No external document upload by default.
<!-- omh:agent-instructions:end -->
