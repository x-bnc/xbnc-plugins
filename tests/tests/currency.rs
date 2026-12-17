use serde_json::{json, Value};
use xbnc_plugins_tests::*;

fn cfg(to: &str) -> Value {
    json!({"to": to, "in_queries": true, "trigger": "", "lang": ""})
}

fn rate(base: &str, quote: &str, r: f64) -> String {
    json!({"date": "2026-12-17", "base": base, "quote": quote, "rate": r}).to_string()
}

/// Asks in #xbnc and returns the single request it makes.
fn ask(p: &mut Plug, text: &str) -> (String, String) {
    let out = p.say("bob", "#xbnc", text);
    let r = requests(&out);
    assert_eq!(r.len(), 1, "{text}: {:?}", out.actions);
    r[0].clone()
}

#[test]
fn converts_and_keeps_the_rate_for_an_hour() {
    let mut p = Plug::new("currency", "en", cfg("EUR"));
    let (id, url) = ask(&mut p, "!fx 100 usd eur");
    assert_eq!(url, "https://api.frankfurter.dev/v2/rate/USD/EUR");
    let out = p.http(&id, 200, &rate("USD", "EUR", 0.8739));
    assert_eq!(messages_to(&out, "#xbnc"), vec!["100.00 USD = 87.39 EUR (1 USD = 0.8739 EUR, 2026-12-17)"]);
    // The same pair again is answered at once, without asking.
    let out = p.say("bob", "#xbnc", "!fx 2,500.5 usd to eur");
    assert!(requests(&out).is_empty());
    assert_eq!(messages_to(&out, "#xbnc"), vec!["2,500.50 USD = 2,185.19 EUR (1 USD = 0.8739 EUR, 2026-12-17)"]);
}

#[test]
fn forms_symbols_and_default_currency() {
    let mut p = Plug::new("currency", "en", cfg("mxn"));
    assert_eq!(ask(&mut p, "!fx 50\u{20ac} to $").1, "https://api.frankfurter.dev/v2/rate/EUR/USD");
    let mut p = Plug::new("currency", "en", cfg("mxn"));
    assert_eq!(ask(&mut p, "!currency $20 £").1, "https://api.frankfurter.dev/v2/rate/USD/GBP");
    let mut p = Plug::new("currency", "en", cfg("mxn"));
    assert_eq!(ask(&mut p, "!fx usd").1, "https://api.frankfurter.dev/v2/rate/USD/MXN");
    // Only the default currency written: the other side is USD.
    let mut p = Plug::new("currency", "en", cfg("mxn"));
    assert_eq!(ask(&mut p, "!fx 10 mxn").1, "https://api.frankfurter.dev/v2/rate/MXN/USD");
    let mut p = Plug::new("currency", "en", cfg("mxn"));
    assert_eq!(ask(&mut p, "!fx 3 euros in dollars").1, "https://api.frankfurter.dev/v2/rate/EUR/USD");
    // The same currency on both sides needs no question.
    let out = p.say("bob", "#xbnc", "!fx 5 eur eur");
    assert!(requests(&out).is_empty());
    assert_eq!(messages_to(&out, "#xbnc"), vec!["5.00 EUR = 5.00 EUR (1 EUR = 1 EUR)"]);
}

#[test]
fn spanish_numbers_and_answers() {
    let mut p = Plug::new("currency", "es", cfg("EUR"));
    let (id, url) = ask(&mut p, "!cambio 1.000,5 ars a usd");
    assert_eq!(url, "https://api.frankfurter.dev/v2/rate/ARS/USD");
    let out = p.http(&id, 200, &rate("ARS", "USD", 0.00068));
    assert_eq!(messages_to(&out, "#xbnc"), vec!["1.000,50 ARS = 0,68 USD (1 ARS = 0,00068 USD, 17/12/2026)"]);
    // "1.000" is a thousand in Spanish and "2.5" is two and a half.
    let mut p = Plug::new("currency", "es", cfg("EUR"));
    let (id, _) = ask(&mut p, "!fx 1.000 usd eur");
    let out = p.http(&id, 200, &rate("USD", "EUR", 0.5));
    assert_eq!(messages_to(&out, "#xbnc"), vec!["1.000,00 USD = 500,00 EUR (1 USD = 0,5 EUR, 17/12/2026)"]);
    let out = p.say("bob", "#xbnc", "!fx 2.5 usd eur");
    assert_eq!(messages_to(&out, "#xbnc"), vec!["2,50 USD = 1,25 EUR (1 USD = 0,5 EUR, 17/12/2026)"]);
}

#[test]
fn errors_and_wrong_input() {
    let mut p = Plug::new("currency", "en", cfg("EUR"));
    let (id, _) = ask(&mut p, "!fx 10 abc eur");
    let out = p.http(&id, 422, r#"{"status":422,"message":"invalid currency: ABC"}"#);
    assert_eq!(messages_to(&out, "#xbnc"), vec!["Unknown currency: ABC or EUR. Use 3-letter codes, such as EUR, USD or GBP."]);
    // One question every 3 seconds per channel: a new instance for the next.
    let mut p = Plug::new("currency", "en", cfg("EUR"));
    let (id, _) = ask(&mut p, "!fx 10 usd jpy");
    let out = p.http(&id, 503, "");
    assert_eq!(messages_to(&out, "#xbnc"), vec!["The exchange rate service is not answering right now (503)."]);
    // A late or unknown answer is ignored.
    assert!(p.http("q0", 200, &rate("USD", "JPY", 150.0)).actions.is_empty());
    assert!(p.http("zz", 200, "{}").actions.is_empty());
    for bad in ["!fx", "!fx hello world", "!fx 10 usd eur gbp", "!fx 10 20 usd", "!fx 1a2 usd"] {
        let out = p.say("bob", "#xbnc", bad);
        assert!(requests(&out).is_empty(), "{bad}");
        let m = messages_to(&out, "#xbnc");
        assert_eq!(m.len(), 1, "{bad}: {m:?}");
        assert!(m[0].starts_with("Usage: !fx"), "{bad}: {m:?}");
    }
    let out = p.say("bob", "#xbnc", "!fx 0 usd");
    assert_eq!(messages_to(&out, "#xbnc"), vec!["Write an amount between 0 and a trillion."]);
    // Other messages are not for it.
    assert!(p.say("bob", "#xbnc", "!fxx 1 usd").actions.is_empty());
    assert!(p.say("bob", "#xbnc", "fx 1 usd").actions.is_empty());
}

#[test]
fn channels_are_not_flooded_and_private_messages() {
    let mut p = Plug::new("currency", "en", cfg("EUR"));
    ask(&mut p, "!fx 1 usd eur");
    // A second question within 3 seconds in a channel waits.
    assert!(p.say("bob", "#xbnc", "!fx 1 gbp eur").actions.is_empty());
    // /msg *currency is not limited and answers only to you.
    let out = p.send(json!({"event": "command", "text": "1 gbp eur"}));
    let (id, url) = requests(&out)[0].clone();
    assert_eq!(url, "https://api.frankfurter.dev/v2/rate/GBP/EUR");
    let out = p.http(&id, 200, &rate("GBP", "EUR", 1.2));
    assert!(matches!(&out.actions[..], [Action::Tell(t)] if t == "1.00 GBP = 1.20 EUR (1 GBP = 1.2 EUR, 2026-12-17)"), "{:?}", out.actions);
    assert!(p.command("help")[0].starts_with("Currency converter"));
    // Private messages can be turned off.
    let mut q = Plug::new("currency", "en", json!({"to": "EUR", "in_queries": false, "trigger": "", "lang": ""}));
    assert!(q.say("bob", "bob", "!fx 1 usd").actions.is_empty());
    let mut q = Plug::new("currency", "en", json!({"to": "EUR", "in_queries": true, "trigger": "!money", "lang": ""}));
    assert_eq!(requests(&q.say("bob", "#xbnc", "!money 1 usd")).len(), 1);
}

/// The first time, before a superadministrator approves the site.
#[test]
fn an_unapproved_site_is_explained() {
    let mut p = Plug::new("currency", "en", cfg("EUR"));
    let (id, _) = ask(&mut p, "!fx 1 usd eur");
    let out = p.send(json!({"event": "http", "id": id, "status": 0, "body": "",
        "error": "api.frankfurter.dev is not an approved domain for this plugin"}));
    match &out.actions[..] {
        [Action::Tell(t), Action::Privmsg { target, text }] => {
            assert!(t.starts_with("The site api.frankfurter.dev is not approved yet"), "{t}");
            assert_eq!(target, "#xbnc");
            assert_eq!(text, "The currency converter is not turned on in this bouncer yet.");
        }
        other => panic!("{other:?}"),
    }
}
