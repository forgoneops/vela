use adblock::{request::Request, Engine};
use std::{
    ffi::{c_char, CStr},
    sync::OnceLock,
};
static ENGINE: OnceLock<Option<Engine>> = OnceLock::new();
fn engine() -> Option<&'static Engine> {
    ENGINE
        .get_or_init(|| {
            let mut e = Engine::default();
            e.deserialize(include_bytes!(concat!(env!("OUT_DIR"), "/network.dat")))
                .ok()?;
            Some(e)
        })
        .as_ref()
}
fn decide(url: &str, source: &str, kind: &str, method: &str) -> i32 {
    let Some(e) = engine() else { return -1 };
    let Ok(request) = Request::new(url, source, kind, method) else {
        return 0;
    };
    i32::from(e.check_network_request(&request).should_block())
}
#[no_mangle]
pub extern "C" fn network_rules_ready() -> bool {
    engine().is_some()
}
#[no_mangle]
/// # Safety
/// Inputs are non-null, NUL-terminated Qt buffers valid for this call.
pub unsafe extern "C" fn network_block(
    url: *const c_char,
    source: *const c_char,
    kind: *const c_char,
    method: *const c_char,
) -> i32 {
    std::panic::catch_unwind(|| {
        let values = [url, source, kind, method]
            .map(|p| unsafe { CStr::from_ptr(p) }.to_str().unwrap_or_default());
        decide(values[0], values[1], values[2], values[3])
    })
    .unwrap_or(-1)
}
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn filter_payload() {
        assert!(network_rules_ready());
        assert_eq!(
            decide(
                "https://ad.doubleclick.net/pixel",
                "https://news.example/",
                "image",
                "GET"
            ),
            1
        );
    }
    #[test]
    fn clean_resource() {
        assert_eq!(
            decide(
                "https://example.org/article.css",
                "https://example.org/",
                "stylesheet",
                "GET"
            ),
            0
        );
        assert_eq!(
            decide(
                "https://notdoubleclick.net/site.png",
                "https://news.example/",
                "image",
                "GET"
            ),
            0
        );
    }
    #[test]
    fn tracker() {
        assert_eq!(
            decide(
                "https://www.google-analytics.com/analytics.js",
                "https://example.org/",
                "script",
                "GET"
            ),
            1
        );
    }
    #[test]
    fn concurrent() {
        let workers: Vec<_> = (0..4)
            .map(|_| {
                std::thread::spawn(|| {
                    for _ in 0..100 {
                        assert_eq!(
                            decide(
                                "https://ad.doubleclick.net/pixel",
                                "https://news.example/",
                                "image",
                                "GET"
                            ),
                            1
                        );
                    }
                })
            })
            .collect();
        for worker in workers {
            worker.join().unwrap();
        }
    }
}
// Only simple class/id selectors cross into the renderer. Never execute list scripts.
fn simple(s: &str) -> bool {
    let b = s.as_bytes();
    (2..=128).contains(&b.len())
        && matches!(b[0], b'.' | b'#')
        && (b[1].is_ascii_alphabetic() || b[1] == b'_')
        && b[1..]
            .iter()
            .all(|c| c.is_ascii_alphanumeric() || matches!(c, b'-' | b'_'))
}
const GENERIC: &str = include_str!(concat!(env!("OUT_DIR"), "/generic.txt"));
// The bundled list does not change between pages. simple() is applied once.
fn accepted_generic() -> &'static [&'static str] {
    static CACHE: OnceLock<Vec<&'static str>> = OnceLock::new();
    CACHE.get_or_init(|| {
        GENERIC
            .lines()
            .filter(|selector| simple(selector))
            .collect()
    })
}
fn append_selector(css: &mut String, count: &mut usize, selector: &str) {
    if *count != 0 {
        css.push(',');
    }
    css.push_str(selector);
    *count += 1;
    if *count == 128 {
        css.push_str("{display:none!important}");
        *count = 0;
    }
}
// `generic` has already passed simple(). Hide selectors are checked here.
fn stylesheet<'a>(e: &Engine, url: &str, generic: impl Iterator<Item = &'a str>) -> String {
    let rules = e.url_cosmetic_resources(url);
    let mut css = String::new();
    let mut count = 0;
    for selector in rules.hide_selectors.iter().map(String::as_str) {
        if !simple(selector) || rules.exceptions.contains(selector) {
            continue;
        }
        append_selector(&mut css, &mut count, selector);
    }
    if !rules.generichide {
        for selector in generic {
            if rules.exceptions.contains(selector) {
                continue;
            }
            append_selector(&mut css, &mut count, selector);
        }
    }
    if count != 0 {
        css.push_str("{display:none!important}");
    }
    css
}
fn cosmetic_cached(e: &Engine, url: &str) -> String {
    stylesheet(e, url, accepted_generic().iter().copied())
}
#[cfg(test)]
fn cosmetic(e: &Engine, url: &str, generic: &str) -> String {
    stylesheet(e, url, generic.lines().filter(|selector| simple(selector)))
}
/// # Safety
/// url is a live NUL-terminated buffer; out has cap writable bytes.
#[no_mangle]
pub unsafe extern "C" fn cosmetic_css(url: *const c_char, out: *mut u8, cap: usize) -> usize {
    std::panic::catch_unwind(|| {
        let Some(e) = engine() else { return 0 };
        let css = cosmetic_cached(
            e,
            unsafe { CStr::from_ptr(url) }.to_str().unwrap_or_default(),
        );
        if css.len() > cap {
            return 0;
        }
        unsafe { std::ptr::copy_nonoverlapping(css.as_ptr(), out, css.len()) };
        css.len()
    })
    .unwrap_or(0)
}
#[cfg(test)]
mod cosmetic_tests {
    use super::*;
    #[test]
    fn safe_selectors() {
        for bad in [".x{}", "#x,body", ".x:has(*)", ".x\n", "body", ".9", ""] {
            assert!(!simple(bad));
        }
        assert!(simple("#ad_123"));
    }
    #[test]
    fn site_exception() {
        let mut set = adblock::lists::FilterSet::new(false);
        set.add_filter_list(
            "##.ad-slot\nexample.org#@#.ad-slot\nexample.org###sponsor".to_string(),
            Default::default(),
        );
        let e = Engine::new_with_filter_set(set);
        assert_eq!(
            cosmetic(&e, "https://example.org/", ".ad-slot"),
            "#sponsor{display:none!important}"
        );
        assert_eq!(
            cosmetic(&e, "https://example.net/", ".ad-slot"),
            ".ad-slot{display:none!important}"
        );
    }
    #[test]
    fn bundled_rule() {
        let e = engine().unwrap();
        assert!(cosmetic(e, "http://127.0.0.1:8080/article", GENERIC).is_empty());
        let css = cosmetic(e, "http://127.0.0.2:8080/article", GENERIC);
        assert!(css.len() < 1048576);
        let keys: Vec<_> = css
            .split("{display:none!important}")
            .flat_map(|group| group.split(','))
            .collect();
        for key in [".ad-slot", "#ad_slot", ".ad-slot--inline"] {
            assert!(keys.contains(&key));
        }
    }
    fn kept_selectors(css: &str) -> Vec<&str> {
        css.split("{display:none!important}")
            .flat_map(|group| group.split(','))
            .filter(|selector| !selector.is_empty())
            .collect()
    }
    #[test]
    fn cached_generic_repeats_and_honors_exceptions() {
        let mut set = adblock::lists::FilterSet::new(false);
        set.add_filter_list("example.org#@#.ad-slot".to_string(), Default::default());
        let e = Engine::new_with_filter_set(set);
        let blocked = "https://example.org/article";
        let open = "https://example.net/article";
        assert!(e.url_cosmetic_resources(blocked).hide_selectors.is_empty());
        assert!(!e.url_cosmetic_resources(blocked).generichide);
        let first = cosmetic_cached(&e, blocked);
        let second = cosmetic_cached(&e, blocked);
        assert_eq!(first, second);
        assert_eq!(first, cosmetic(&e, blocked, GENERIC));
        assert!(!kept_selectors(&first).contains(&".ad-slot"));
        let shown = cosmetic_cached(&e, open);
        assert_eq!(shown, cosmetic_cached(&e, open));
        assert_eq!(shown, cosmetic(&e, open, GENERIC));
        assert!(kept_selectors(&shown).contains(&".ad-slot"));
        let bundled = engine().unwrap();
        assert!(cosmetic_cached(bundled, "http://127.0.0.1:8080/article").is_empty());
    }
}
