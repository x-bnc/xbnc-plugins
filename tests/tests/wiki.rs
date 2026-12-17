use serde_json::{json, Value};
use xbnc_plugins_tests::*;

fn cfg(wiki_lang: &str) -> Value {
    json!({"wiki_lang": wiki_lang, "in_queries": true, "trigger": "", "lang": ""})
}

fn page(title: &str, extract: &str, url: &str) -> String {
    json!({"batchcomplete": true, "query": {"pages": [{"pageid": 1, "ns": 0, "title": title, "index": 1,
        "extract": extract, "fullurl": url, "canonicalurl": url}]}})
    .to_string()
}

fn ask(p: &mut Plug, text: &str) -> (String, String) {
    let out = p.say("bob", "#xbnc", text);
    let r = requests(&out);
    assert_eq!(r.len(), 1, "{text}: {:?}", out.actions);
    r[0].clone()
}

const Q: &str = "&prop=extracts%7Cinfo&exintro=1&explaintext=1&exsentences=2&inprop=url&redirects=1";

#[test]
fn searches_and_answers_with_the_first_sentences() {
    let mut p = Plug::new("wiki", "en", cfg(""));
    let (id, url) = ask(&mut p, "!wiki rust programming language");
    assert_eq!(
        url,
        format!("https://en.wikipedia.org/w/api.php?action=query&format=json&formatversion=2&generator=search&gsrlimit=1&gsrsearch=rust%20programming%20language{Q}")
    );
    let out = p.http(
        &id,
        200,
        &page("Rust (programming language)", "Rust is a general-purpose programming language.\nIt emphasizes performance.", "https://en.wikipedia.org/wiki/Rust_(programming_language)"),
    );
    assert_eq!(
        messages_to(&out, "#xbnc"),
        vec!["Rust (programming language): Rust is a general-purpose programming language. It emphasizes performance. \u{2014} https://en.wikipedia.org/wiki/Rust_(programming_language)"]
    );
}

#[test]
fn language_from_setting_answer_and_prefix() {
    // Spanish answers search the Spanish Wikipedia.
    let mut p = Plug::new("wiki", "es", cfg(""));
    assert!(ask(&mut p, "!wp Madrid").1.starts_with("https://es.wikipedia.org/w/api.php?"));
    // The setting wins over the language of the answers.
    let mut p = Plug::new("wiki", "es", cfg("CA"));
    assert!(ask(&mut p, "!wiki Barcelona").1.starts_with("https://ca.wikipedia.org/"));
    // A prefix for one question; an unknown word before a colon is searched.
    let mut p = Plug::new("wiki", "es", cfg(""));
    let url = ask(&mut p, "!wiki en: Madrid").1;
    assert!(url.starts_with("https://en.wikipedia.org/") && url.contains("gsrsearch=Madrid&"), "{url}");
    let mut p = Plug::new("wiki", "en", cfg(""));
    let url = ask(&mut p, "!wiki Re:Zero").1;
    assert!(url.starts_with("https://en.wikipedia.org/") && url.contains("gsrsearch=Re%3AZero&"), "{url}");
    // A setting that is not a language code is ignored.
    let mut p = Plug::new("wiki", "en", cfg("../evil"));
    assert!(ask(&mut p, "!wiki x").1.starts_with("https://en.wikipedia.org/"));
}

#[test]
fn long_extracts_are_cut_and_nothing_found() {
    let mut p = Plug::new("wiki", "es", cfg(""));
    let (id, _) = ask(&mut p, "!wiki madrid");
    let long = "Madrid es la capital de España. ".repeat(30);
    let out = p.http(&id, 200, &page("Madrid", &long, "https://es.wikipedia.org/wiki/Madrid"));
    let m = messages_to(&out, "#xbnc");
    assert_eq!(m.len(), 1);
    assert!(m[0].starts_with("Madrid: Madrid es la capital de España."), "{}", m[0]);
    assert!(m[0].ends_with("\u{2026} \u{2014} https://es.wikipedia.org/wiki/Madrid"), "{}", m[0]);
    assert!(m[0].len() <= 400 && m[0].len() > 300, "{}", m[0].len());
    // A long title and link still fit in the 400 bytes xBNC sends.
    let mut p = Plug::new("wiki", "en", cfg(""));
    let (id, _) = ask(&mut p, "!wiki long");
    let title = "Very long title ".repeat(12);
    let url = format!("https://en.wikipedia.org/wiki/{}", "Very_long_title_".repeat(10));
    let out = p.http(&id, 200, &page(&title, &"Some words here. ".repeat(40), &url));
    let m = messages_to(&out, "#xbnc");
    assert_eq!(m.len(), 1, "{:?}", out.actions);
    assert!(m[0].len() <= 400, "{}", m[0].len());
    // Nothing found.
    let mut p = Plug::new("wiki", "es", cfg(""));
    let (id, _) = ask(&mut p, "!wiki xqzvw");
    let out = p.http(&id, 200, r#"{"batchcomplete":true}"#);
    assert_eq!(messages_to(&out, "#xbnc"), vec!["No encuentro nada sobre «xqzvw» en Wikipedia."]);
    // Errors.
    let mut p = Plug::new("wiki", "en", cfg(""));
    let (id, _) = ask(&mut p, "!wiki Madrid");
    let out = p.http(&id, 503, "");
    assert_eq!(messages_to(&out, "#xbnc"), vec!["Wikipedia is not answering right now (503)."]);
    assert!(p.http(&id, 200, &page("x", "y", "https://en.wikipedia.org/wiki/X")).actions.is_empty(), "answered once");
}

#[test]
fn usage_flood_and_private_messages() {
    let mut p = Plug::new("wiki", "en", cfg(""));
    let out = p.say("bob", "#xbnc", "!wiki");
    assert_eq!(messages_to(&out, "#xbnc"), vec!["Usage: !wiki Madrid, !wiki es:Rust (in another language). Also !wp."]);
    ask(&mut p, "!wiki Madrid");
    assert!(p.say("bob", "#xbnc", "!wiki Paris").actions.is_empty(), "one every 5 seconds");
    let out = p.send(json!({"event": "command", "text": "Paris"}));
    let (id, _) = requests(&out)[0].clone();
    let out = p.http(&id, 200, &page("Paris", "Paris is the capital of France.", "https://en.wikipedia.org/wiki/Paris"));
    assert!(matches!(&out.actions[..], [Action::Tell(t)] if t.starts_with("Paris: Paris is the capital")), "{:?}", out.actions);
    let mut q = Plug::new("wiki", "en", json!({"wiki_lang": "", "in_queries": false, "trigger": "", "lang": ""}));
    assert!(q.say("bob", "bob", "!wiki Paris").actions.is_empty());
    assert!(q.say("bob", "#xbnc", "!wikipedia Paris").actions.is_empty());
}

/// The first time, before a superadministrator approves the site, xBNC
/// refuses the request: the plugin says so, with the details only for you.
#[test]
fn an_unapproved_site_is_explained() {
    let mut p = Plug::new("wiki", "es", cfg(""));
    let (id, _) = ask(&mut p, "!wiki Madrid");
    let out = p.send(json!({"event": "http", "id": id, "status": 0, "body": "",
        "error": "es.wikipedia.org is not an approved domain for this plugin"}));
    match &out.actions[..] {
        [Action::Tell(t), Action::Privmsg { target, text }] => {
            assert!(t.starts_with("Falta aprobar el sitio *.wikipedia.org"), "{t}");
            assert_eq!(target, "#xbnc");
            assert_eq!(text, "Wikipedia todavía no está activada en este bouncer.");
        }
        other => panic!("{other:?}"),
    }
    // Another failure: the channel gets the short answer, you the reason.
    let mut p = Plug::new("wiki", "en", cfg(""));
    let (id, _) = ask(&mut p, "!wiki Madrid");
    let out = p.send(json!({"event": "http", "id": id, "status": 0, "body": "", "error": "connection timed out"}));
    assert_eq!(messages_to(&out, "#xbnc"), vec!["Wikipedia is not answering right now."]);
    assert!(out.actions.iter().any(|a| matches!(a, Action::Tell(t) if t == "Wikipedia: connection timed out")));
}
