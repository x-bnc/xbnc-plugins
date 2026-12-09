//! The published catalogue (docs/) and the plugin manifests are correct.

use serde_json::Value;
use std::path::PathBuf;

fn root() -> PathBuf {
    PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("..")
}

fn plugin_ids() -> Vec<String> {
    let mut ids: Vec<String> = std::fs::read_dir(root().join("plugins"))
        .unwrap()
        .filter_map(|e| e.ok())
        .filter(|e| e.path().is_dir())
        .map(|e| e.file_name().to_string_lossy().into_owned())
        .collect();
    ids.sort();
    ids
}

fn manifest(id: &str) -> Value {
    let p = root().join(format!("plugins/{id}/{id}.json"));
    serde_json::from_str(&std::fs::read_to_string(&p).unwrap()).unwrap_or_else(|e| panic!("{}: {e}", p.display()))
}

/// Every manifest: its id is its folder, it is complete in English and
/// Spanish, and its README exists in both languages.
#[test]
fn manifests_are_complete_in_english_and_spanish() {
    for id in plugin_ids() {
        let m = manifest(&id);
        assert_eq!(m["id"], id.as_str(), "{id}: the id must be the folder name");
        let v = m["version"].as_str().unwrap();
        assert!(v.split('.').count() == 3 && v.split('.').all(|x| x.parse::<u32>().is_ok()), "{id}: version {v} is not x.y.z");
        for k in ["name", "description", "usage", "author", "homepage"] {
            assert!(m[k].as_str().is_some_and(|s| !s.is_empty()), "{id}: {k} is missing");
        }
        assert_eq!(m["homepage"], format!("https://github.com/x-bnc/xbnc-plugins/tree/main/plugins/{id}").as_str());
        let es = &m["translations"]["es"];
        for k in ["name", "description", "usage"] {
            assert!(es[k].as_str().is_some_and(|s| !s.is_empty()), "{id}: translations.es.{k} is missing");
        }
        for s in m["settings"].as_array().unwrap() {
            let key = s["key"].as_str().unwrap();
            assert!(es["settings"][key]["label"].as_str().is_some_and(|s| !s.is_empty()), "{id}: the Spanish label of {key} is missing");
            if s.get("help").is_some() {
                assert!(es["settings"][key]["help"].as_str().is_some(), "{id}: the Spanish help of {key} is missing");
            }
        }
        // Every plugin answers in the user's language unless told otherwise.
        assert!(m["settings"].as_array().unwrap().iter().any(|s| s["key"] == "lang"), "{id}: needs the lang setting");
        for f in ["README.md", "README.es.md"] {
            assert!(root().join(format!("plugins/{id}/{f}")).exists(), "{id}: {f} is missing");
        }
        // The built file carries this manifest.
        let w = xbnc_plugins_tests::wasm(&id);
        let built = xbncd::plugins::read_manifest(&w).unwrap();
        assert_eq!(built.version, v, "{id}: dist/{id}.wasm is old: run make");
    }
}

/// When the catalogue is published: its signature is valid with
/// catalog.pub, every file is there with the signed hash and manifest, and
/// every plugin is in it at the version of its manifest.
#[test]
fn published_catalogue_is_signed_and_complete() {
    let index_path = root().join("docs/index.json");
    if !index_path.exists() {
        eprintln!("docs/index.json not published yet: nothing to check");
        return;
    }
    let index = std::fs::read(&index_path).unwrap();
    let sig = std::fs::read_to_string(root().join("docs/index.json.sig")).expect("docs/index.json.sig is missing");
    let public = std::fs::read_to_string(root().join("catalog.pub")).expect("catalog.pub is missing");
    let entries = xbncd::catalog::parse_index(&index, &sig, public.trim()).expect("the catalogue signature is not valid");
    for e in &entries {
        let name = e.url.rsplit('/').next().unwrap();
        assert_eq!(e.url, format!("https://x-bnc.github.io/xbnc-plugins/plugins/{name}"));
        let file = std::fs::read(root().join(format!("docs/plugins/{name}"))).unwrap_or_else(|_| panic!("docs/plugins/{name} is missing"));
        let entry = xbncd::catalog::entry_for(&file, &e.url).unwrap();
        assert_eq!(entry.sha256, e.sha256, "{name}: the file is not the signed one");
        assert_eq!(entry.size, e.size);
        assert_eq!(entry.manifest, e.manifest, "{name}: the signed manifest is not the file's");
    }
    for id in plugin_ids() {
        let v = manifest(&id)["version"].as_str().unwrap().to_string();
        assert!(
            entries.iter().any(|e| e.id == id && e.version == v),
            "{id} {v} is not in the published catalogue: run scripts/publish.sh"
        );
    }
}
