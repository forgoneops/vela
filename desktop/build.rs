fn main() {
    println!("cargo:rerun-if-changed=insight.hpp");
    println!("cargo:rerun-if-changed=markdown.hpp");
    println!("cargo:rerun-if-changed=network_privacy.hpp");
    println!("cargo:rerun-if-changed=tab_search.hpp");
    println!("cargo:rerun-if-changed=hostcookies.hpp");
    println!("cargo:rerun-if-changed=origin.hpp");
    println!("cargo:rerun-if-changed=history.hpp");
    println!("cargo:rerun-if-changed=player.hpp");
    println!("cargo:rerun-if-changed=findbar.hpp");
    println!("cargo:rerun-if-changed=zoom.hpp");
    println!("cargo:rerun-if-changed=tests/shields.hpp");
    println!("cargo:rerun-if-changed=cosmetic.hpp");
    use adblock::lists::{FilterSet, ParseOptions, RuleTypes};
    let mut set = FilterSet::new(false);
    let mut keys = std::collections::BTreeSet::new();
    for path in ["filters/easylist.txt", "filters/easyprivacy.txt"] {
        println!("cargo:rerun-if-changed={path}");
        let source = std::fs::read_to_string(path).expect("missing offline filters");
        assert!(source.starts_with("[Adblock Plus") && source.lines().count() > 10000);
        for key in source.lines().filter_map(|line| line.strip_prefix("##")) {
            if key.starts_with(['#', '.'])
                && key.len() <= 128
                && key[1..]
                    .bytes()
                    .all(|c| c.is_ascii_alphanumeric() || matches!(c, b'-' | b'_'))
            {
                keys.insert(key.to_owned());
            }
        }
        set.add_filter_list(
            source,
            ParseOptions {
                rule_types: RuleTypes::All,
                ..Default::default()
            },
        );
    }
    // Resolve the generic index once, not by walking every page's DOM.
    let engine = adblock::Engine::new_with_filter_set(set);
    let mut generic = engine.hidden_class_id_selectors(
        keys.iter().filter_map(|k| k.strip_prefix('.')),
        keys.iter().filter_map(|k| k.strip_prefix('#')),
        &Default::default(),
    );
    generic.sort_unstable();
    generic.dedup();
    std::fs::write(
        std::path::PathBuf::from(std::env::var_os("OUT_DIR").unwrap()).join("generic.txt"),
        generic.join("\n"),
    )
    .unwrap();
    let data = engine.serialize();
    std::fs::write(
        std::path::PathBuf::from(std::env::var_os("OUT_DIR").unwrap()).join("network.dat"),
        data,
    )
    .unwrap();
    println!("cargo:rerun-if-changed=daily.hpp");
    println!("cargo:rerun-if-changed=tests/daily.hpp");
    println!("cargo:rerun-if-changed=tabs_api.hpp");
    println!("cargo:rerun-if-changed=extensions.hpp");
    println!("cargo:rerun-if-changed=tests/extensions.hpp");
    println!("cargo:rerun-if-changed=bookmarks.hpp");
    println!("cargo:rerun-if-changed=library.hpp");
    println!("cargo:rerun-if-changed=facets.hpp");
    println!("cargo:rerun-if-changed=preferences.hpp");
    println!("cargo:rerun-if-changed=controls.hpp");
    println!("cargo:rerun-if-changed=engine_tab.hpp");
    println!("cargo:rerun-if-changed=agent.cpp");
    let qt = pkg_config::Config::new()
        .cargo_metadata(false)
        .probe("Qt6WebEngineWidgets")
        .unwrap();
    println!("cargo:rerun-if-changed=home.hpp");
    println!("cargo:rerun-if-changed=tests/browser.hpp");
    println!("cargo:rerun-if-changed=vault.cpp");
    println!("cargo:rerun-if-changed=resources.hpp");
    println!("cargo:rerun-if-changed=documents.hpp");
    let mut native = cc::Build::new();
    native.includes(pkg_config::probe_library("Qt6Pdf").unwrap().include_paths);
    if std::env::var_os("CARGO_FEATURE_UI_TESTS").is_some() {
        native
            .includes(pkg_config::probe_library("Qt6Test").unwrap().include_paths)
            .define("QT_GUI_LIB", None)
            .define("QT_WIDGETS_LIB", None)
            .define("VELA_UI_TESTS", None);
    }
    if std::env::var("CARGO_CFG_TARGET_OS").as_deref() == Ok("linux") {
        let secret = pkg_config::probe_library("libsecret-1").unwrap();
        native
            .includes(secret.include_paths)
            .file("vault.cpp")
            .define("VELA_KEYRING", None);
    }
    native
        .cpp(true)
        .std("c++20")
        .includes(qt.include_paths)
        .file("qt.cpp")
        .file("agent.cpp")
        .compile("qt");
    pkg_config::probe_library("Qt6Pdf").unwrap();
    pkg_config::probe_library("Qt6WebEngineWidgets").unwrap();
    println!("cargo:rerun-if-changed=qt.cpp");
}
