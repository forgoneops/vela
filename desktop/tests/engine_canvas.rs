use std::process::Command;

#[test]
fn engine_canvas_distinguishes_a_tap_from_a_drag() {
    let output = Command::new(env!("CARGO_BIN_EXE_vela"))
        .env("QT_QPA_PLATFORM", "offscreen")
        .env("VELA_ENGINE_CANVAS_TEST", "1")
        .output()
        .unwrap();
    assert!(
        output.status.success(),
        "stdout:\n{}\nstderr:\n{}",
        String::from_utf8_lossy(&output.stdout),
        String::from_utf8_lossy(&output.stderr)
    );
}
