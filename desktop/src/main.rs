mod cookie_metadata;
mod filters;
mod history;
use serde_json::Value;
use std::{
    cell::RefCell,
    ffi::{c_char, CStr, CString},
    fs,
    os::unix::fs::DirBuilderExt,
    path::PathBuf,
};
use url::Url;
extern "C" {
    fn register_font(data: *const u8, size: usize);
    fn ui(private: bool, smoke: bool) -> i32;
    fn vela_pdf_snapshot() -> i32;
    fn action(code: i32, id: i32, text: *const c_char);
}
fn send(c: i32, i: i32, s: &str) {
    if let Ok(t) = CString::new(s) {
        unsafe { action(c, i, t.as_ptr()) }
    }
}
fn web(s: &str) -> bool {
    Url::parse(s).is_ok_and(|u| {
        matches!(u.scheme(), "http" | "https")
            && u.host().is_some()
            && u.username().is_empty()
            && u.password().is_none()
    })
}
const ENGINES: [(&str, &str); 6] = [
    ("DuckDuckGo", "https://duckduckgo.com/"),
    ("Brave Search", "https://search.brave.com/search"),
    ("Google", "https://www.google.com/search"),
    ("Bing", "https://www.bing.com/search"),
    ("Startpage", "https://www.startpage.com/sp/search"),
    ("Ecosia", "https://www.ecosia.org/search"),
];
fn engine_index(name: &str) -> usize {
    ENGINES
        .iter()
        .position(|(id, _)| *id == name)
        .unwrap_or_default()
}
fn target(s: &str, engine: usize) -> Option<String> {
    let s = s.trim();
    if s.is_empty() {
        return None;
    }
    if web(s) {
        return Some(s.to_owned());
    }
    if s.contains("://") || s.starts_with("javascript:") || s.starts_with("data:") {
        return None;
    }
    let a = format!("https://{s}");
    if !s.contains(char::is_whitespace)
        && (s.contains('.') || s.starts_with("localhost"))
        && web(&a)
    {
        return Some(a);
    }
    let mut u = Url::parse(ENGINES.get(engine).unwrap_or(&ENGINES[0]).1).ok()?;
    u.query_pairs_mut()
        .append_pair(if engine == 4 { "query" } else { "q" }, s);
    Some(u.into())
}
#[derive(Default)]
struct Browser {
    tabs: Vec<i32>,
    closed: Vec<String>,
    session: Vec<String>,
    next: i32,
    private: bool,
    marks: Vec<String>,
    history: Vec<String>,
    dir: PathBuf,
    engine: usize,
    initial: String,
}
thread_local! {static APP:RefCell<Browser>=RefCell::default();}
fn collect(v: &Value, out: &mut Vec<String>) {
    if let Some(s) = v["url"].as_str().filter(|s| web(s)) {
        if !out.iter().any(|u| u == s) {
            out.push(s.to_string())
        }
    }
    if let Some(xs) = v["children"].as_array() {
        for x in xs {
            collect(x, out)
        }
    }
}
fn workspace(s: &str) -> Vec<String> {
    s.lines().filter(|x| web(x)).map(String::from).collect()
}
impl Browser {
    fn save(&self, key: &str, list: &[String]) {
        if self.private {
            return;
        }
        let tmp = self.dir.join(format!("{key}.tmp"));
        if let Err(e) = fs::write(&tmp, serde_json::to_vec(list).unwrap())
            .and_then(|_| fs::rename(tmp, self.dir.join(key)))
        {
            eprintln!("{key}: {e}")
        }
    }
    fn open(&mut self, url: &str) {
        self.next += 1;
        self.tabs.push(self.next);
        send(1, self.next, url)
    }
    fn publish_marks(&self) {
        if !self.private {
            let end = self.marks.len().min(64);
            send(15, self.marks.len() as i32, &self.marks[..end].join("\n"));
        }
    }
    fn event(&mut self, c: i32, i: i32, s: &str) {
        match c {
            0 => {
                send(14, self.engine as i32, &ENGINES.map(|x| x.0).join("\n"));
                self.publish_marks();
                self.open(&self.initial.clone())
            }
            14 if (i as usize) < ENGINES.len() => {
                self.engine = i as usize;
                self.save("engine", &[ENGINES[self.engine].0.to_owned()]);
                send(14, i, "");
            }
            15 => self.publish_marks(),
            1 => self.open(""),
            2 => {
                if !self.tabs.contains(&i) {
                    return;
                }
                if web(s) {
                    self.closed.insert(0, s.into());
                    self.closed.truncate(20);
                }
                self.tabs.retain(|n| *n != i);
                send(2, i, "");
                if self.tabs.is_empty() {
                    self.open("")
                }
            }
            3 => {
                if let Some(u) = target(s, self.engine) {
                    send(3, i, &u)
                }
            }
            4 if web(s) && !self.private => {
                if self.visit(s).is_err() {
                    send(9, 0, "Could not save browsing history");
                }
            }
            5 if web(s) && !self.private => {
                if self.marks.iter().any(|v| v == s) {
                    self.marks.retain(|v| v != s)
                } else {
                    self.marks.insert(0, s.into())
                }
                self.save("marks", &self.marks);
                self.publish_marks();
                send(
                    9,
                    i,
                    if self.marks.iter().any(|v| v == s) {
                        "Bookmark added"
                    } else {
                        "Bookmark removed"
                    },
                )
            }
            6 => send(6, i, &self.marks.join("\n")),
            7 if !self.private => {
                if self.refresh_history().is_ok() {
                    send(7, i, &serde_json::to_string(&self.history).unwrap())
                } else {
                    send(9, 0, "Could not read history")
                }
            }
            8 if web(s) => self.open(s),
            16 if !self.private && web(s) => {
                self.next += 1;
                self.tabs.push(self.next);
                send(16, self.next, s);
            }
            10 => {
                if !self.closed.is_empty() {
                    let u = self.closed.remove(0);
                    self.open(&u)
                } else {
                    send(9, i, "No recently closed tabs")
                }
            }
            11 if !self.private => {
                let urls = workspace(s);
                if urls.is_empty() {
                    send(9, i, "No web pages to save");
                    return;
                }
                self.session = urls;
                self.save("workspace", &self.session);
                send(9, i, "Workspace saved")
            }
            12 if !self.private => {
                let urls = workspace(&self.session.join("\n"));
                if urls.is_empty() {
                    send(9, i, "No saved workspace")
                }
                for u in urls {
                    self.open(&u)
                }
            }
            13 => {
                let _ = self.refresh_history();
                let mut items = self.marks.clone();
                for url in &self.history {
                    if items.len() >= 1000 {
                        break;
                    }
                    if !items.contains(url) {
                        items.push(url.clone())
                    }
                }
                send(13, i, &items.join("\n"))
            }
            _ => {}
        }
    }
}
#[no_mangle]
pub unsafe extern "C" fn event(c: i32, i: i32, t: *const c_char) {
    let s = CStr::from_ptr(t).to_string_lossy();
    APP.with(|a| a.borrow_mut().event(c, i, &s))
}
mod agent;
mod migration;
#[no_mangle]
unsafe extern "C" fn icon_bytes(length: *mut usize) -> *const u8 {
    static ART: &[u8] = include_bytes!("../art/vela.png");
    *length = ART.len();
    ART.as_ptr()
}
#[no_mangle]
unsafe extern "C" fn coast_bytes(length: *mut usize) -> *const u8 {
    static ART: &[u8] = include_bytes!("../art/coast.webp");
    *length = ART.len();
    ART.as_ptr()
}
static PDF_FAILURE: std::sync::atomic::AtomicBool = std::sync::atomic::AtomicBool::new(false);

#[no_mangle]
extern "C" fn pdf_failed() -> bool {
    PDF_FAILURE.swap(false, std::sync::atomic::Ordering::Relaxed)
}

// Pass a snapshot, never a document path. Start the supervising thread first
// so every successfully spawned child has a waiter.
#[no_mangle]
unsafe extern "C" fn launch_pdf(data: *const u8, len: usize, private: bool) -> bool {
    use std::io::Write;
    use std::process::{Command, Stdio};
    if data.is_null() || len == 0 || len > 64 * 1024 * 1024 {
        return false;
    }
    let Ok(exe) = std::env::current_exe() else {
        return false;
    };
    use std::sync::atomic::{AtomicUsize, Ordering};
    static READERS: AtomicUsize = AtomicUsize::new(0);
    struct Slot;
    impl Drop for Slot {
        fn drop(&mut self) {
            READERS.fetch_sub(1, Ordering::Relaxed);
        }
    }
    if READERS.fetch_add(1, Ordering::Relaxed) >= 3 {
        READERS.fetch_sub(1, Ordering::Relaxed);
        return false;
    }
    let slot = Slot;
    // The caller owns a QByteArray for the duration of this call only.
    let bytes = unsafe { std::slice::from_raw_parts(data, len) }.to_vec();
    std::thread::Builder::new()
        .spawn(move || {
            let _slot = slot;
            let failed = || PDF_FAILURE.store(true, std::sync::atomic::Ordering::Relaxed);
            let Ok(mut child) = Command::new(exe)
                .arg("--pdf-snapshot")
                .stdin(Stdio::piped())
                .spawn()
            else {
                return failed();
            };
            if let Some(mut pipe) = child.stdin.take() {
                let owner = if private { std::process::id() } else { 0 };
                if pipe.write_all(&owner.to_be_bytes()).is_err()
                    || pipe.write_all(&(len as u64).to_be_bytes()).is_err()
                    || pipe.write_all(&bytes).is_err()
                {
                    failed();
                }
            }
            drop(bytes);
            if !child.wait().is_ok_and(|s| s.success()) {
                failed();
            }
        })
        .is_ok()
}

fn main() {
    let args: Vec<_> = std::env::args().skip(1).collect();
    match args.first().map(String::as_str) {
        Some("--help" | "-h") => {
            println!(
                "Vela {} (Qt WebEngine)\n\n\
                 Usage: vela [--private] [URL]\n\
                 Open an HTTP or HTTPS address, or start with a new tab.\n\n\
                 --private     Open a private window. This does not hide your IP.\n\
                 -V, --version Show the installed version.\n\
                 -h, --help    Show this help without opening a window.\n\n\
                 For the separate reader, run: vela agent --help",
                env!("CARGO_PKG_VERSION")
            );
            return;
        }
        Some("--version" | "-V") => {
            println!("Vela {} (Qt WebEngine)", env!("CARGO_PKG_VERSION"));
            return;
        }
        Some("--pdf-snapshot") => std::process::exit(unsafe { vela_pdf_snapshot() }),
        Some("agent") => agent::run(),
        _ => {}
    }
    let private = args.iter().any(|s| s == "--private");
    let smoke = args.iter().any(|s| s == "--smoke");
    let home = PathBuf::from(std::env::var_os("HOME").unwrap());
    let dir = home.join(".local/share/vela-rs");
    if !private && !smoke {
        fs::DirBuilder::new()
            .recursive(true)
            .mode(0o700)
            .create(&dir)
            .unwrap()
    }
    let load = |k: &str| -> Vec<String> {
        if private || smoke {
            return vec![];
        }
        match fs::read(dir.join(k)) {
            Ok(b) => serde_json::from_slice(&b).expect("Could not read the library"),
            Err(e) if e.kind() == std::io::ErrorKind::NotFound => vec![],
            Err(e) => panic!("{e}"),
        }
    };
    let mut b = Browser {
        private: private || smoke,
        marks: load("marks"),
        session: load("workspace"),
        history: Vec::new(),
        dir: dir.clone(),
        engine: if smoke {
            0
        } else {
            fs::read(dir.join("engine"))
                .ok()
                .and_then(|v| serde_json::from_slice::<Vec<String>>(&v).ok())
                .and_then(|v| v.first().map(|name| engine_index(name)))
                .unwrap_or_default()
        },
        initial: args.iter().find(|s| web(s)).cloned().unwrap_or_default(),
        ..Default::default()
    };
    if args.iter().any(|s| s == "--import-bookmarks") && !b.private {
        let v: Value = serde_json::from_slice(
            &fs::read(home.join(".config/BraveSoftware/Brave-Browser/Default/Bookmarks")).unwrap(),
        )
        .unwrap();
        let n = b.marks.len();
        for x in v["roots"].as_object().unwrap().values() {
            collect(x, &mut b.marks)
        }
        b.save("marks", &b.marks);
        println!("Added: {}. Total: {}.", b.marks.len() - n, b.marks.len());
        return;
    }
    APP.with(|a| a.replace(b));
    std::process::exit(unsafe { ui(private || smoke, smoke) })
}
#[test]
fn urls() {
    assert_eq!(target("example.org", 0).unwrap(), "https://example.org");
    assert!(target("file:///a", 0).is_none());
    assert!(!web("javascript:alert(1)"));
    assert!(target("a & b", 0).unwrap().ends_with("q=a+%26+b"))
}
#[test]
fn bookmarks() {
    let mut v = vec![];
    collect(
        &serde_json::json!({"children":[{"url":"https://x.org"},{"url":"https://x.org"},{"url":"file:///x"}]}),
        &mut v,
    );
    assert_eq!(v.len(), 1)
}
#[test]
fn workspace_order() {
    assert_eq!(
        workspace("about:blank\nhttps://example.org/a\nfile:///x\nhttps://example.org/b"),
        vec!["https://example.org/a", "https://example.org/b"]
    );
}
#[no_mangle]
pub extern "C" fn load_fonts() {
    for font in [
        include_bytes!("../fonts/adwaita/regular.ttf").as_slice(),
        include_bytes!("../fonts/gloock/regular.ttf").as_slice(),
        include_bytes!("../fonts/schibstedgrotesk/regular.ttf").as_slice(),
        include_bytes!("../fonts/martianmono/regular.ttf").as_slice(),
    ] {
        unsafe { register_font(font.as_ptr(), font.len()) }
    }
}
#[test]
fn providers() {
    for (i, (name, base)) in ENGINES.iter().enumerate() {
        assert_eq!(engine_index(name), i);
        let s = target("café & +", i).unwrap();
        assert!(s.starts_with(base));
        let u = Url::parse(&s).unwrap();
        let pairs = u.query_pairs().collect::<Vec<_>>();
        assert_eq!(pairs.len(), 1);
        assert_eq!(pairs[0].1, "café & +");
        assert_eq!(pairs[0].0, if *name == "Startpage" { "query" } else { "q" });
        assert_eq!(
            target("https://example.org/a", i).unwrap(),
            "https://example.org/a"
        );
    }
    assert_eq!(engine_index("unknown"), 0);
}
