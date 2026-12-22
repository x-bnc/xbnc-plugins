use serde_json::{json, Value};
use xbnc_plugins_tests::*;

fn cfg() -> Value {
    json!({"channels": "", "in_queries": true, "auto": false, "update": true, "trigger": "", "lang": ""})
}

fn with(k: &str, v: Value) -> Value {
    let mut c = cfg();
    c[k] = v;
    c
}

/// The index files of the wiki the plugin carries (the same files
/// scripts/xbnchelp-data.py turned into help_data.h).
fn builtin(lang: &str) -> String {
    std::fs::read_to_string(format!("{}/../plugins/xbnchelp/wiki/help-{lang}.txt", env!("CARGO_MANIFEST_DIR"))).unwrap()
}

/// Delivers a downloaded index and lets the plugin split it (a little with
/// each event).
fn deliver(p: &mut Plug, id: &str, status: u16, body: &str) {
    p.http(id, status, body);
    for _ in 0..40 {
        p.timer();
    }
}

/// A question in private (no channel pause between questions).
fn ask(p: &mut Plug, q: &str) -> String {
    let out = p.say("bob", "bob", &format!("!xbnc {q}"));
    let m = messages_to(&out, "bob");
    assert_eq!(m.len(), 1, "{q}: {:?}", out.actions);
    m[0].clone()
}

fn link(answer: &str) -> &str {
    answer.rsplit(' ').next().unwrap()
}

#[test]
fn answers_with_a_text_of_the_wiki_and_its_link() {
    let mut p = Plug::new("xbnchelp", "en", with("update", json!(false)));
    let a = p.answer("#xbnc", "!xbnc how do I update xBNC?");
    assert!(a.starts_with("\x02Versions and updates\x02: "), "{a}");
    assert!(a.contains(" \u{2014} https://xbnc.org/wiki/"), "{a}");
    assert!(a.len() <= 400, "{}", a.len());
    // The first question also asks xbnc.org for the current index.
    let mut p = Plug::new("xbnchelp", "en", cfg());
    let out = p.say("bob", "#xbnc", "!xbnc forgot my password");
    assert_eq!(requests(&out), vec![("h-en".to_string(), "https://xbnc.org/wiki/help-en.txt".to_string())]);
    let m = messages_to(&out, "#xbnc");
    assert!(m[0].starts_with("\x02Forgot your password\x02: "), "{}", m[0]);
    assert!(link(&m[0]).starts_with("https://xbnc.org/wiki/use/#"), "{}", m[0]);
}

#[test]
fn answers_in_the_language_of_the_question() {
    let mut p = Plug::new("xbnchelp", "en", cfg());
    let a = ask(&mut p, "¿cómo añado una red?");
    assert!(link(&a).starts_with("https://xbnc.org/wiki/es/"), "{a}");
    assert!(a.contains("Añade tu red"), "{a}");
    let a = ask(&mut p, "olvidé mi contraseña");
    assert!(a.starts_with("\x02Has olvidado tu contraseña\x02: "), "{a}");
    let a = ask(&mut p, "how do I add a network");
    assert!(link(&a).starts_with("https://xbnc.org/wiki/") && !link(&a).contains("/es/"), "{a}");
    // The setting wins.
    let mut p = Plug::new("xbnchelp", "en", with("lang", json!("es")));
    assert!(link(&ask(&mut p, "how do I add a network")).contains("/wiki/es/"));
}

#[test]
fn common_questions_find_the_right_place() {
    let mut p = Plug::new("xbnchelp", "es", cfg());
    for (q, want) in [
        ("como actualizo xbnc", "#updates"),
        ("como instalo xbnc en una raspberry pi", "#install"),
        ("como hago una copia de seguridad", "#data"),
        ("where are the logs", "#history-5"),
        ("how do I write a plugin", "#plugin-development"),
        ("olvide mi contraseña", "#guides-9"),
        ("que es el ident", "#install-ident"),
        ("puedo importar desde otro bouncer", "#data-5"),
        ("el panel no carga", "#troubleshooting-5"),
        ("como uso fish", "#guides-5"),
        ("como recibo avisos en el movil", "#guides-1"),
        ("funciona con docker", "#install-11"),
        ("how do I update xbnc", "#updates"),
        ("can I import from another bouncer", "#data-5"),
        ("the panel does not load", "#troubleshooting-5"),
        ("how do I get push notifications on my phone", "#guides-1"),
        ("my client cannot connect", "#troubleshooting-2"),
    ] {
        let a = ask(&mut p, q);
        assert!(link(&a).ends_with(want), "{q}: {a}");
    }
}

#[test]
fn says_when_it_does_not_know() {
    let mut p = Plug::new("xbnchelp", "es", cfg());
    assert_eq!(
        ask(&mut p, "receta de paella valenciana"),
        "No encuentro eso en la wiki de xBNC. Prueba con otras palabras o búscalo aquí: https://xbnc.org/wiki/es/"
    );
    assert_eq!(
        ask(&mut p, "how to bake a chocolate cake"),
        "I cannot find that in the xBNC wiki. Try other words or search it here: https://xbnc.org/wiki/"
    );
    // Without a question: how to use it.
    assert!(ask(&mut p, "").starts_with("Ayuda de xBNC: !xbnc"));
}

#[test]
fn private_command_and_version() {
    let mut p = Plug::new("xbnchelp", "en", with("update", json!(false)));
    let t = p.command("backups");
    assert_eq!(t.len(), 1);
    assert!(t[0].contains("https://xbnc.org/wiki/admin/#data"), "{t:?}");
    assert!(p.command("help")[0].starts_with("xBNC help: !xbnc"));
    let v = p.command("version");
    assert!(v[0].starts_with("en: 1.") && v[0].contains("(built in)") && v[0].contains(" | es: 1."), "{v:?}");
}

#[test]
fn a_downloaded_index_replaces_the_built_in_one_only_when_it_is_good() {
    let mut p = Plug::new("xbnchelp", "en", cfg());
    let out = p.say("bob", "bob", "!xbnc backups");
    let (id, _) = requests(&out)[0].clone();
    // A foreign or damaged file is ignored.
    deliver(&mut p, &id, 200, "<html>not found</html>");
    deliver(&mut p, &id, 200, &builtin("es"));
    deliver(&mut p, &id, 404, "");
    assert!(p.command("version")[0].contains("(built in)"));
    // The current wiki: a new section is found at once.
    let mut idx = builtin("en").replacen("\t1.1.", "\t9.9.", 1);
    idx.push_str("quantum\twiki/admin/\tQuantum bouncing\t\tThe bouncer bounces in many universes at once.\tquantum bouncing|universes bounces\n");
    deliver(&mut p, &id, 200, &idx);
    let v = p.command("version");
    assert!(v[0].starts_with("en: 9.9.") && v[0].contains("(downloaded)"), "{v:?}");
    assert_eq!(
        ask(&mut p, "quantum bouncing"),
        "\x02Quantum bouncing\x02: The bouncer bounces in many universes at once. \u{2014} https://xbnc.org/wiki/admin/#quantum"
    );
    // A later bad file keeps the good one.
    deliver(&mut p, &id, 200, "xbnc-help\t1\ten\t1.0\nbroken");
    assert!(ask(&mut p, "quantum bouncing").contains("#quantum"));
}

#[test]
fn checks_the_wiki_once_a_day_and_only_when_allowed() {
    let mut p = Plug::new("xbnchelp", "en", cfg());
    // Nobody asked yet: nothing to download.
    assert!(requests(&p.timer()).is_empty());
    let out = p.say("bob", "bob", "!xbnc backups");
    assert_eq!(requests(&out).len(), 1);
    // Already checked today.
    assert!(requests(&p.timer()).is_empty());
    assert!(requests(&p.say("bob", "bob", "!xbnc ident")).is_empty());
    // Turned off: never.
    let mut p = Plug::new("xbnchelp", "en", with("update", json!(false)));
    assert!(requests(&p.say("bob", "bob", "!xbnc backups")).is_empty());
    assert!(requests(&p.timer()).is_empty());
}

#[test]
fn automatic_answers_only_when_turned_on_and_clear() {
    let q = "does xbnc work with docker?";
    let mut p = Plug::new("xbnchelp", "en", cfg());
    assert!(messages_to(&p.say("bob", "#xbnc", q), "#xbnc").is_empty());
    let mut p = Plug::new("xbnchelp", "en", with("auto", json!(true)));
    // Not a question, or not about xBNC, or vague: nothing.
    assert!(messages_to(&p.say("bob", "#xbnc", "xbnc works with docker"), "#xbnc").is_empty());
    assert!(messages_to(&p.say("bob", "#xbnc", "does it work with docker?"), "#xbnc").is_empty());
    assert!(messages_to(&p.say("bob", "#xbnc", "xbnc is nice, right?"), "#xbnc").is_empty());
    let m = messages_to(&p.say("bob", "#xbnc", q), "#xbnc");
    assert_eq!(m.len(), 1);
    assert!(m[0].starts_with("\x02Docker\x02: ") && m[0].ends_with("#install-11"), "{}", m[0]);
    // At most once a minute.
    assert!(messages_to(&p.say("bob", "#xbnc", "how do I update xbnc?"), "#xbnc").is_empty());
}

#[test]
fn channels_setting_and_extra_command() {
    let mut p = Plug::new("xbnchelp", "en", with("channels", json!("#xbnc-dev")));
    assert!(p.say("bob", "#xbnc", "!xbnc backups").actions.is_empty());
    assert!(!p.say("bob", "#xbnc-dev", "!xbnc backups").actions.is_empty());
    let mut p = Plug::new("xbnchelp", "en", with("trigger", json!("!help")));
    assert!(messages_to(&p.say("bob", "#xbnc", "!help backups"), "#xbnc")[0].contains("#data"));
    let mut p = Plug::new("xbnchelp", "en", with("in_queries", json!(false)));
    assert!(p.say("bob", "bob", "!xbnc backups").actions.is_empty());
}

#[test]
fn every_title_of_the_wiki_is_answered_in_one_line() {
    // Each title of both indexes as a question: the plugin never runs out of
    // its time budget and every answer fits in 400 bytes.
    for lang in ["en", "es"] {
        let mut p = Plug::new("xbnchelp", lang, with("update", json!(false)));
        for line in builtin(lang).lines().skip(1) {
            let title = line.split('\t').nth(2).unwrap();
            let a = ask(&mut p, title);
            assert!(a.len() <= 400, "{title}: {} bytes", a.len());
            assert!(!a.contains('\n') && !a.contains('\r'));
        }
    }
}

#[test]
fn a_downloaded_index_answers_like_the_built_in_one() {
    // The same wiki downloaded and split by the plugin, and split beforehand
    // by scripts/xbnchelp-data.py: every title gives the same answer.
    for lang in ["en", "es"] {
        let mut a = Plug::new("xbnchelp", lang, cfg());
        let out = a.say("bob", "bob", "!xbnc backups");
        let (id, _) = requests(&out)[0].clone();
        deliver(&mut a, &id, 200, &builtin(lang).replacen("\t1.1.", "\t8.8.", 1));
        assert!(a.command("version")[0].contains("8.8."));
        let mut b = Plug::new("xbnchelp", lang, with("update", json!(false)));
        for line in builtin(lang).lines().skip(1).step_by(3) {
            let title = line.split('\t').nth(2).unwrap();
            assert_eq!(ask(&mut a, title), ask(&mut b, title), "{title}");
        }
    }
}
