use serde_json::json;
use xbnc_plugins_tests::*;

fn en() -> Plug {
    Plug::new("calc", "en", json!({"trigger": "", "in_queries": true, "lang": ""}))
}
fn es() -> Plug {
    Plug::new("calc", "es", json!({"trigger": "", "in_queries": true, "lang": ""}))
}

#[test]
fn arithmetic() {
    let mut p = en();
    for (q, a) in [
        ("2+2", "2+2 = 4"),
        ("2*(3+4)^2", "2*(3+4)^2 = 98"),
        ("2^3^2", "2^3^2 = 512"),
        ("-3^2", "-3^2 = 9"),
        ("10/4", "10/4 = 2.5"),
        ("1/3", "1/3 = 0.333333333333"),
        ("7 mod 3", "7 mod 3 = 1"),
        ("1e3 + 0.5", "1e3 + 0.5 = 1000.5"),
        ("sqrt(2)", "sqrt(2) = 1.41421356237"),
        ("round(2.567, 2)", "round(2.567, 2) = 2.57"),
        ("max(1, 9, 4)", "max(1, 9, 4) = 9"),
        ("pi", "pi = 3.14159265359"),
        ("ln(e)", "ln(e) = 1"),
        ("log(1000)", "log(1000) = 3"),
        ("2**10", "2**10 = 1024"),
        ("0.1+0.2", "0.1+0.2 = 0.3"),
        ("10^20", "10^20 = 1e+20"),
        ("sin(pi/2)", "sin(pi/2) = 1"),
        ("cos(0)", "cos(0) = 1"),
        ("pow(2, 0.5)", "pow(2, 0.5) = 1.41421356237"),
    ] {
        assert_eq!(p.answer("#xbnc", &format!("!calc {q}")), a, "{q}");
    }
}

#[test]
fn percentages() {
    let mut p = en();
    assert_eq!(p.answer("#xbnc", "!calc 15% of 230"), "15% of 230 = 34.5");
    assert_eq!(p.answer("#xbnc", "!calc 200 + 10%"), "200 + 10% = 220");
    assert_eq!(p.answer("#xbnc", "!calc 200 - 25%"), "200 - 25% = 150");
    assert_eq!(p.answer("#xbnc", "!calc 50%"), "50% = 0.5");
    let mut p = es();
    assert_eq!(p.answer("#xbnc", "!calc 15% de 230"), "15% de 230 = 34,5");
}

#[test]
fn spanish_decimal_comma() {
    let mut p = es();
    assert_eq!(p.answer("#xbnc", "!calc 2,5 * 2"), "2,5 * 2 = 5");
    assert_eq!(p.answer("#xbnc", "!calc 10/4"), "10/4 = 2,5");
    // Between function arguments a comma separates them.
    assert_eq!(p.answer("#xbnc", "!calc max(1,5)"), "max(1,5) = 5");
    assert_eq!(p.answer("#xbnc", "!calcula 1+1"), "1+1 = 2");
}

#[test]
fn units() {
    let mut p = en();
    assert_eq!(p.answer("#xbnc", "!calc 5 km in mi"), "5 km = 3.10685596119 mi");
    assert_eq!(p.answer("#xbnc", "!calc 100 f to c"), "100 °F = 37.7777777778 °C");
    assert_eq!(p.answer("#xbnc", "!calc 0 c to k"), "0 °C = 273.15 K");
    assert_eq!(p.answer("#xbnc", "!calc 2*3 kg in lb"), "6 kg = 13.2277357311 lb");
    assert_eq!(p.answer("#xbnc", "!calc 1 gib in mb"), "1 GiB = 1073.741824 MB");
    assert_eq!(p.answer("#xbnc", "!calc 90 min in h"), "90 min = 1.5 h");
    assert_eq!(p.answer("#xbnc", "!calc 1 kg in km"), "Can't convert kg to km.");
    assert!(p.answer("#xbnc", "!calc 3 km in parsecs").starts_with("I don't know the unit \"parsecs\""));
    let mut p = es();
    assert_eq!(p.answer("#xbnc", "!calc 10 millas en km"), "10 mi = 16,09344 km");
    assert_eq!(p.answer("#xbnc", "!calc 30 °C a f"), "30 °C = 86 °F");
    assert_eq!(p.answer("#xbnc", "!calc 1 litro a ml"), "1 l = 1000 ml");
}

#[test]
fn errors_are_explained() {
    let mut p = en();
    assert_eq!(p.answer("#xbnc", "!calc 1/0"), "division by zero");
    assert_eq!(p.answer("#xbnc", "!calc sqrt(-1)"), "the result is not a real number");
    assert!(p.answer("#xbnc", "!calc 2 +* 3").starts_with("I can't read that expression"));
    assert!(p.answer("#xbnc", "!calc hello(2)").starts_with("I can't read that expression"));
    let deep = format!("!calc {}1{}", "(".repeat(60), ")".repeat(60));
    assert_eq!(p.answer("#xbnc", &deep), "the expression is too complex");
    let long = format!("!calc {}", "1+".repeat(120));
    assert_eq!(p.answer("#xbnc", &long), "The expression is too long.");
    assert!(p.answer("#xbnc", "!calc").starts_with("Calculator:"));
    let mut p = es();
    assert_eq!(p.answer("#xbnc", "!calc 1/0"), "no se puede dividir entre cero");
}

#[test]
fn private_messages_commands_and_other_text() {
    let mut p = en();
    // Other messages are ignored.
    assert!(p.say("bob", "#xbnc", "calc 2+2").actions.is_empty());
    assert!(p.say("bob", "#xbnc", "!calculator").actions.is_empty());
    // /msg *calc answers only to the user.
    assert_eq!(p.command("6*7"), vec!["6*7 = 42".to_string()]);
    // Private messages, unless turned off.
    assert_eq!(p.answer("bob", "!calc 3*3"), "3*3 = 9");
    p.config["in_queries"] = json!(false);
    assert!(p.say("bob", "bob", "!calc 3*3").actions.is_empty());
    // An extra command.
    p.config["trigger"] = json!("!c");
    assert_eq!(p.answer("#xbnc", "!c 1+2"), "1+2 = 3");
    // The language setting wins over the user's.
    p.config["lang"] = json!("es");
    assert_eq!(p.answer("#xbnc", "!calc 1/2"), "1/2 = 0,5");
}
