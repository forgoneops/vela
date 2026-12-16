/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/. */

use std::io::{self, Write};

use serde_json::{Value, json};
use url::{Host, Url};

pub(crate) const DEFAULT_VIEWPORT_WIDTH: u32 = 800;
pub(crate) const DEFAULT_VIEWPORT_HEIGHT: u32 = 500;
pub(crate) const MAX_VIEWPORT_DIMENSION: u32 = 8192;
pub(crate) const MAX_COORDINATE: f64 = MAX_VIEWPORT_DIMENSION as f64;
pub(crate) const MAX_WHEEL_DELTA: f64 = 32_768.0;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) enum KeyInput {
    Character(char),
    Enter,
    Backspace,
    Delete,
    ArrowLeft,
    ArrowRight,
    ArrowUp,
    ArrowDown,
    Home,
    End,
}

#[derive(Debug, PartialEq)]
pub(crate) enum HostCommand {
    Load(String, Option<i64>),
    Back(Option<i64>),
    Forward(Option<i64>),
    Reload(Option<i64>),
    Close,
    Resize { width: u32, height: u32 },
    Click { x: f32, y: f32 },
    Wheel { x: f32, y: f32, dx: f64, dy: f64 },
    Key { key: KeyInput, shift: bool },
}

/// Parse a single NDJSON line from the host.
/// Returns `Ok(None)` for blank lines, `Ok(Some(cmd))` for valid commands,
/// and `Err(message)` for malformed JSON or invalid command payloads.
pub(crate) fn parse_command_line(line: &str) -> Result<Option<HostCommand>, String> {
    let trimmed = line.trim();
    if trimmed.is_empty() {
        return Ok(None);
    }

    let value: Value =
        serde_json::from_str(trimmed).map_err(|err| format!("invalid command JSON: {err}"))?;
    let object = value
        .as_object()
        .ok_or_else(|| "command payload must be a JSON object".to_owned())?;
    let cmd = object
        .get("cmd")
        .and_then(Value::as_str)
        .ok_or_else(|| "command missing string field 'cmd'".to_owned())?;

    let nav_id = match object.get("nav_id") {
        None => None,
        Some(value) => Some(
            value
                .as_i64()
                .filter(|id| *id > 0)
                .ok_or_else(|| "invalid navigation id".to_owned())?,
        ),
    };

    match cmd {
        "load" => {
            let url = object
                .get("url")
                .and_then(Value::as_str)
                .ok_or_else(|| "load command missing string field 'url'".to_owned())?;
            Ok(Some(HostCommand::Load(url.to_owned(), nav_id)))
        },
        "back" => Ok(Some(HostCommand::Back(nav_id))),
        "forward" => Ok(Some(HostCommand::Forward(nav_id))),
        "reload" => Ok(Some(HostCommand::Reload(nav_id))),
        "close" => Ok(Some(HostCommand::Close)),
        "resize" => {
            let width = parse_dimension(object.get("width"), "width")?;
            let height = parse_dimension(object.get("height"), "height")?;
            Ok(Some(HostCommand::Resize { width, height }))
        },
        "click" => {
            let x = parse_coordinate(object.get("x"), "click", "x")?;
            let y = parse_coordinate(object.get("y"), "click", "y")?;
            Ok(Some(HostCommand::Click { x, y }))
        },
        "wheel" => {
            let x = parse_coordinate(object.get("x"), "wheel", "x")?;
            let y = parse_coordinate(object.get("y"), "wheel", "y")?;
            let dx = parse_wheel_delta(object.get("dx"), "dx")?;
            let dy = parse_wheel_delta(object.get("dy"), "dy")?;
            Ok(Some(HostCommand::Wheel { x, y, dx, dy }))
        },
        "key" => {
            let key = parse_key_input(object.get("key"))?;
            let shift = object
                .get("shift")
                .and_then(Value::as_bool)
                .ok_or_else(|| "key command missing boolean field 'shift'".to_owned())?;
            Ok(Some(HostCommand::Key { key, shift }))
        },
        other => Err(format!("unknown command '{other}'")),
    }
}

fn parse_dimension(value: Option<&Value>, field: &str) -> Result<u32, String> {
    let Some(value) = value else {
        return Err(format!("resize command missing numeric field '{field}'"));
    };

    let raw = if let Some(u) = value.as_u64() {
        u
    } else if let Some(f) = value.as_f64() {
        if !f.is_finite() || f <= 0.0 || f.fract() != 0.0 {
            return Err(format!("resize '{field}' must be a positive integer"));
        }
        f as u64
    } else {
        return Err(format!("resize '{field}' must be a positive integer"));
    };

    if raw == 0 || raw > u64::from(MAX_VIEWPORT_DIMENSION) {
        return Err(format!(
            "resize '{field}' out of range (1..={MAX_VIEWPORT_DIMENSION}): {raw}"
        ));
    }

    Ok(raw as u32)
}

fn parse_coordinate(value: Option<&Value>, cmd: &str, field: &str) -> Result<f32, String> {
    let Some(raw) = value.and_then(Value::as_f64) else {
        return Err(format!("{cmd} command missing numeric field '{field}'"));
    };
    if !raw.is_finite() || !(0.0..=MAX_COORDINATE).contains(&raw) {
        return Err(format!(
            "{cmd} '{field}' out of range (0..={MAX_COORDINATE})"
        ));
    }
    Ok(raw as f32)
}

fn parse_wheel_delta(value: Option<&Value>, field: &str) -> Result<f64, String> {
    let Some(raw) = value.and_then(Value::as_f64) else {
        return Err(format!("wheel command missing numeric field '{field}'"));
    };
    if !raw.is_finite() || !(-MAX_WHEEL_DELTA..=MAX_WHEEL_DELTA).contains(&raw) {
        return Err(format!(
            "wheel '{field}' out of range (-{MAX_WHEEL_DELTA}..={MAX_WHEEL_DELTA})"
        ));
    }
    Ok(raw)
}

fn parse_key_input(value: Option<&Value>) -> Result<KeyInput, String> {
    let Some(raw) = value.and_then(Value::as_str) else {
        return Err("key command missing string field 'key'".to_owned());
    };

    match raw {
        "Enter" => Ok(KeyInput::Enter),
        "Backspace" => Ok(KeyInput::Backspace),
        "Delete" => Ok(KeyInput::Delete),
        "ArrowLeft" => Ok(KeyInput::ArrowLeft),
        "ArrowRight" => Ok(KeyInput::ArrowRight),
        "ArrowUp" => Ok(KeyInput::ArrowUp),
        "ArrowDown" => Ok(KeyInput::ArrowDown),
        "Home" => Ok(KeyInput::Home),
        "End" => Ok(KeyInput::End),
        _ => {
            let mut chars = raw.chars();
            let Some(ch) = chars.next() else {
                return Err("key command 'key' must not be empty".to_owned());
            };
            if chars.next().is_some() || !is_printable_scalar(ch) {
                return Err(
                    "key command 'key' must be a single printable character or supported named key"
                        .to_owned(),
                );
            }
            Ok(KeyInput::Character(ch))
        },
    }
}

fn is_printable_scalar(ch: char) -> bool {
    !ch.is_control() && (ch == ' ' || !ch.is_whitespace())
}

/// Returns `true` iff `url` uses `http` or `https` and targets a loopback host
/// (`127.0.0.0/8`, `::1`, or `localhost`).
pub(crate) fn is_loopback_url(url: &Url) -> bool {
    if !matches!(url.scheme(), "http" | "https") {
        return false;
    }

    match url.host() {
        Some(Host::Ipv4(ip)) => ip.is_loopback(),
        Some(Host::Ipv6(ip)) => ip.is_loopback(),
        Some(Host::Domain(domain)) => domain.eq_ignore_ascii_case("localhost"),
        None => false,
    }
}

pub(crate) fn parse_loopback_url(raw: &str) -> Result<Url, String> {
    let url = Url::parse(raw).map_err(|err| format!("invalid URL '{raw}': {err}"))?;
    if !is_loopback_url(&url) {
        return Err(format!("blocked non-loopback URL: {url}"));
    }
    Ok(url)
}

/// Standard RFC 4648 base64 encoder with `=` padding.
pub(crate) fn encode_base64(input: &[u8]) -> String {
    const TABLE: &[u8; 64] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

    let mut out = String::with_capacity(input.len().div_ceil(3) * 4);
    for chunk in input.chunks(3) {
        let b0 = chunk[0];
        let b1 = if chunk.len() > 1 { chunk[1] } else { 0 };
        let b2 = if chunk.len() > 2 { chunk[2] } else { 0 };

        let triple = (u32::from(b0) << 16) | (u32::from(b1) << 8) | u32::from(b2);

        out.push(TABLE[((triple >> 18) & 0x3f) as usize] as char);
        out.push(TABLE[((triple >> 12) & 0x3f) as usize] as char);
        if chunk.len() > 1 {
            out.push(TABLE[((triple >> 6) & 0x3f) as usize] as char);
        } else {
            out.push('=');
        }
        if chunk.len() > 2 {
            out.push(TABLE[(triple & 0x3f) as usize] as char);
        } else {
            out.push('=');
        }
    }

    out
}

/// Exclusive NDJSON event writer for `stdout`.
#[derive(Clone, Default)]
pub(crate) struct ProtocolWriter;

impl ProtocolWriter {
    pub(crate) fn new() -> Self {
        Self
    }

    pub(crate) fn emit_history(&self, id: i64, back: bool, forward: bool) {
        self.write_json(&json!({
            "event": "history",
            "nav_id": id,
            "can_go_back": back,
            "can_go_forward": forward,
        }));
    }

    pub(crate) fn emit_navigation(&self, id: i64) {
        self.write_json(&json!({"event": "navigation", "nav_id": id}));
    }

    pub(crate) fn emit_state(&self, nav_id: Option<i64>, url: &str, title: &str) {
        self.write_json(&json!({
            "event": "state",
            "nav_id": nav_id,
            "url": url,
            "title": title,
        }));
    }

    pub(crate) fn emit_frame(&self, nav_id: Option<i64>, png_base64: &str) {
        self.write_json(&json!({
            "event": "frame",
            "nav_id": nav_id,
            "png": png_base64,
        }));
    }

    pub(crate) fn emit_error(&self, message: &str) {
        self.write_json(&json!({
            "event": "error",
            "message": message,
        }));
    }

    fn write_json(&self, value: &Value) {
        let Ok(line) = serde_json::to_string(value) else {
            return;
        };
        let stdout = io::stdout();
        let mut handle = stdout.lock();
        if writeln!(handle, "{line}").is_ok() {
            let _ = handle.flush();
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn navigation_ids_are_positive_integers() {
        assert_eq!(
            parse_command_line(r#"{"cmd":"reload","nav_id":7}"#).unwrap(),
            Some(HostCommand::Reload(Some(7)))
        );
        assert!(parse_command_line(r#"{"cmd":"back","nav_id":0}"#).is_err());
        assert!(parse_command_line(r#"{"cmd":"forward","nav_id":"7"}"#).is_err());
    }

    #[test]
    fn parses_all_host_commands() {
        assert_eq!(parse_command_line("   ").unwrap(), None);
        assert_eq!(
            parse_command_line(r#"{"cmd":"load","url":"http://127.0.0.1:8080/a"}"#).unwrap(),
            Some(HostCommand::Load("http://127.0.0.1:8080/a".to_owned(), None))
        );
        assert_eq!(
            parse_command_line(r#"{"cmd":"back"}"#).unwrap(),
            Some(HostCommand::Back(None))
        );
        assert_eq!(
            parse_command_line(r#"{"cmd":"forward"}"#).unwrap(),
            Some(HostCommand::Forward(None))
        );
        assert_eq!(
            parse_command_line(r#"{"cmd":"reload"}"#).unwrap(),
            Some(HostCommand::Reload(None))
        );
        assert_eq!(
            parse_command_line(r#"{"cmd":"close"}"#).unwrap(),
            Some(HostCommand::Close)
        );
        assert_eq!(
            parse_command_line(r#"{"cmd":"resize","width":1024,"height":640}"#).unwrap(),
            Some(HostCommand::Resize {
                width: 1024,
                height: 640,
            })
        );
        assert_eq!(
            parse_command_line(r#"{"cmd":"click","x":42.5,"y":100}"#).unwrap(),
            Some(HostCommand::Click { x: 42.5, y: 100.0 })
        );
        assert_eq!(
            parse_command_line(r#"{"cmd":"wheel","x":120,"y":240.5,"dx":-12.5,"dy":60}"#).unwrap(),
            Some(HostCommand::Wheel {
                x: 120.0,
                y: 240.5,
                dx: -12.5,
                dy: 60.0,
            })
        );
        assert_eq!(
            parse_command_line(r#"{"cmd":"key","key":"a","shift":false}"#).unwrap(),
            Some(HostCommand::Key {
                key: KeyInput::Character('a'),
                shift: false,
            })
        );
    }

    #[test]
    fn parses_wheel_and_key_variants() {
        assert_eq!(
            parse_command_line(r#"{"cmd":"wheel","x":0,"y":8192,"dx":-32768,"dy":32768}"#).unwrap(),
            Some(HostCommand::Wheel {
                x: 0.0,
                y: 8192.0,
                dx: -32768.0,
                dy: 32768.0,
            })
        );
        assert_eq!(
            parse_command_line(r#"{"cmd":"key","key":" ","shift":false}"#).unwrap(),
            Some(HostCommand::Key {
                key: KeyInput::Character(' '),
                shift: false,
            })
        );
        assert_eq!(
            parse_command_line(r#"{"cmd":"key","key":"A","shift":true}"#).unwrap(),
            Some(HostCommand::Key {
                key: KeyInput::Character('A'),
                shift: true,
            })
        );
        assert_eq!(
            parse_command_line(r#"{"cmd":"key","key":"é","shift":false}"#).unwrap(),
            Some(HostCommand::Key {
                key: KeyInput::Character('é'),
                shift: false,
            })
        );
        assert_eq!(
            parse_command_line(r#"{"cmd":"key","key":"🦀","shift":false}"#).unwrap(),
            Some(HostCommand::Key {
                key: KeyInput::Character('🦀'),
                shift: false,
            })
        );

        let named_cases = [
            ("Enter", KeyInput::Enter),
            ("Backspace", KeyInput::Backspace),
            ("Delete", KeyInput::Delete),
            ("ArrowLeft", KeyInput::ArrowLeft),
            ("ArrowRight", KeyInput::ArrowRight),
            ("ArrowUp", KeyInput::ArrowUp),
            ("ArrowDown", KeyInput::ArrowDown),
            ("Home", KeyInput::Home),
            ("End", KeyInput::End),
        ];
        for (raw, expected) in named_cases {
            let line = format!(r#"{{"cmd":"key","key":"{raw}","shift":true}}"#);
            assert_eq!(
                parse_command_line(&line).unwrap(),
                Some(HostCommand::Key {
                    key: expected,
                    shift: true,
                })
            );
        }
    }

    #[test]
    fn rejects_invalid_commands() {
        assert!(parse_command_line("not json").is_err());
        assert!(parse_command_line(r#"{"cmd":"unknown"}"#).is_err());
        assert!(parse_command_line(r#"{"cmd":"load"}"#).is_err());
        assert!(parse_command_line(r#"{"cmd":"resize","width":0,"height":500}"#).is_err());
        assert!(parse_command_line(r#"{"cmd":"click","x":"10","y":20}"#).is_err());
        assert!(parse_command_line(r#"{"cmd":"click","x":-1,"y":20}"#).is_err());
        assert!(parse_command_line(r#"{"cmd":"click","x":10,"y":8193}"#).is_err());

        assert!(parse_command_line(r#"{"cmd":"wheel","x":10,"y":20,"dx":0}"#).is_err());
        assert!(parse_command_line(r#"{"cmd":"wheel","x":-1,"y":20,"dx":0,"dy":10}"#).is_err());
        assert!(parse_command_line(r#"{"cmd":"wheel","x":10,"y":9000,"dx":0,"dy":10}"#).is_err());
        assert!(
            parse_command_line(r#"{"cmd":"wheel","x":10,"y":20,"dx":32769,"dy":0}"#).is_err()
        );
        assert!(
            parse_command_line(r#"{"cmd":"wheel","x":10,"y":20,"dx":0,"dy":-32769}"#).is_err()
        );
        assert!(parse_command_line(r#"{"cmd":"wheel","x":10,"y":20,"dx":"0","dy":10}"#).is_err());

        assert!(parse_command_line(r#"{"cmd":"key","key":"","shift":false}"#).is_err());
        assert!(parse_command_line(r#"{"cmd":"key","key":"ab","shift":false}"#).is_err());
        assert!(parse_command_line(r#"{"cmd":"key","key":"Escape","shift":false}"#).is_err());
        assert!(parse_command_line(r#"{"cmd":"key","key":"Tab","shift":false}"#).is_err());
        assert!(parse_command_line(r#"{"cmd":"key","key":"\n","shift":false}"#).is_err());
        assert!(parse_command_line(r#"{"cmd":"key","key":"\t","shift":false}"#).is_err());
        assert!(parse_command_line(r#"{"cmd":"key","key":"\u0000","shift":false}"#).is_err());
        assert!(parse_command_line(r#"{"cmd":"key","key":"\u007f","shift":false}"#).is_err());
        assert!(parse_command_line(r#"{"cmd":"key","key":"\u2028","shift":false}"#).is_err());
        assert!(parse_command_line(r#"{"cmd":"key","key":"a"}"#).is_err());
        assert!(parse_command_line(r#"{"cmd":"key","key":"a","shift":"false"}"#).is_err());
        assert!(parse_command_line(r#"{"cmd":"key","shift":false}"#).is_err());

        let err = parse_command_line(r#"{"cmd":"key","key":"secret-password","shift":false}"#)
            .unwrap_err();
        assert!(!err.contains("secret-password"));
    }

    #[test]
    fn enforces_loopback_urls() {
        assert!(parse_loopback_url("http://127.0.0.1:12345/a").is_ok());
        assert!(parse_loopback_url("https://localhost:8443/test").is_ok());
        assert!(parse_loopback_url("http://[::1]:8080/").is_ok());
        assert!(parse_loopback_url("https://example.com/").is_err());
        assert!(parse_loopback_url("http://192.168.1.1/").is_err());
        assert!(parse_loopback_url("file:///etc/passwd").is_err());
        assert!(parse_loopback_url("data:text/html,<h1>hi</h1>").is_err());
        assert!(parse_loopback_url("javascript:alert(1)").is_err());
    }

    #[test]
    fn encodes_base64_rfc4648() {
        assert_eq!(encode_base64(b""), "");
        assert_eq!(encode_base64(b"f"), "Zg==");
        assert_eq!(encode_base64(b"fo"), "Zm8=");
        assert_eq!(encode_base64(b"foo"), "Zm9v");
        assert_eq!(encode_base64(b"foob"), "Zm9vYg==");
        assert_eq!(encode_base64(b"fooba"), "Zm9vYmE=");
        assert_eq!(encode_base64(b"foobar"), "Zm9vYmFy");
    }
}
