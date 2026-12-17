use serde_json::{json, Value};
use xbnc_plugins_tests::*;
use xbncd::plugins::Output;

fn cfg(allowed: &str) -> Value {
    json!({"channels": "", "allowed": allowed, "separator": "|", "max_length": 300, "trigger": "", "lang": ""})
}

/// The TOPIC lines among some actions.
fn topics(out: &Output) -> Vec<String> {
    out.actions
        .iter()
        .filter_map(|a| match a {
            Action::Raw(l) => Some(l.clone()),
            _ => None,
        })
        .collect()
}

fn me(p: &mut Plug, text: &str) -> Output {
    p.say("y2k", "#xbnc", text)
}

#[test]
fn parts_are_added_removed_and_undone() {
    let mut p = Plug::new("topic", "en", cfg(""));
    assert_eq!(topics(&me(&mut p, "!topic set Welcome to   #xbnc")), vec!["TOPIC #xbnc :Welcome to #xbnc"]);
    assert_eq!(topics(&me(&mut p, "!topic add Meeting on Friday 20:00")), vec!["TOPIC #xbnc :Welcome to #xbnc | Meeting on Friday 20:00"]);
    assert_eq!(
        topics(&me(&mut p, "!topic add v1.1.7 is out")),
        vec!["TOPIC #xbnc :Welcome to #xbnc | Meeting on Friday 20:00 | v1.1.7 is out"]
    );
    assert_eq!(topics(&me(&mut p, "!topic del 1")), vec!["TOPIC #xbnc :Welcome to #xbnc | v1.1.7 is out"]);
    // The base changes, the parts stay.
    assert_eq!(topics(&me(&mut p, "!topic set Hello")), vec!["TOPIC #xbnc :Hello | v1.1.7 is out"]);
    let out = me(&mut p, "!topic");
    assert_eq!(messages_to(&out, "#xbnc"), vec!["Base: Hello | 1: v1.1.7 is out"]);
    // Undo goes back one change at a time.
    assert_eq!(topics(&me(&mut p, "!topic undo")), vec!["TOPIC #xbnc :Welcome to #xbnc | v1.1.7 is out"]);
    assert_eq!(topics(&me(&mut p, "!topic undo")), vec!["TOPIC #xbnc :Welcome to #xbnc | Meeting on Friday 20:00 | v1.1.7 is out"]);
    assert_eq!(topics(&me(&mut p, "!topic clear")), vec!["TOPIC #xbnc :Welcome to #xbnc"]);
    // Each channel has its own.
    let out = p.say("y2k", "#xbnc-dev", "!topic");
    assert_eq!(messages_to(&out, "#xbnc-dev"), vec!["No topic kept for #xbnc-dev. Start with !topic set text."]);
    // Through /msg *topic.
    let out = p.send(json!({"event": "command", "text": "#xbnc-dev add Builds are green"}));
    assert_eq!(topics(&out), vec!["TOPIC #xbnc-dev :Builds are green"]);
    assert!(p.command("hello")[0].starts_with("Topic in parts: "));
}

#[test]
fn who_may_use_it() {
    let mut p = Plug::new("topic", "en", cfg("*!*@staff.example.org\nbob"));
    me(&mut p, "!topic set Welcome");
    // Others are ignored, also when only their nick is listed.
    assert!(p.say("bob", "#xbnc", "!topic add spam").actions.is_empty());
    let out = p.send(json!({"event": "message", "command": "PRIVMSG", "conversation": "#xbnc", "channel": true,
        "from": "carol", "from_mask": "carol!c@Staff.Example.org", "text": "!topic add Release today", "action": false, "outgoing": false}));
    assert_eq!(topics(&out), vec!["TOPIC #xbnc :Welcome | Release today"]);
    // Only the listed channels.
    let mut q = Plug::new("topic", "en", json!({"channels": "#xbnc-dev", "allowed": "", "separator": "", "max_length": 300, "trigger": "", "lang": ""}));
    assert!(me(&mut q, "!topic set x").actions.is_empty());
    assert_eq!(topics(&q.say("y2k", "#xbnc-dev", "!topic set a")), vec!["TOPIC #xbnc-dev :a"]);
    // An empty separator is " | ".
    assert_eq!(topics(&q.say("y2k", "#xbnc-dev", "!topic add b")), vec!["TOPIC #xbnc-dev :a | b"]);
    // Not in private messages.
    assert!(q.say("y2k", "bob", "!topic set x").actions.is_empty());
}

#[test]
fn limits_and_spanish() {
    let mut p = Plug::new("topic", "es", json!({"channels": "", "allowed": "", "separator": "-", "max_length": 80, "trigger": "", "lang": ""}));
    assert_eq!(topics(&me(&mut p, "!tema poner Bienvenidos")), vec!["TOPIC #xbnc :Bienvenidos"]);
    assert_eq!(topics(&me(&mut p, "!tema añadir Reunión el viernes")), vec!["TOPIC #xbnc :Bienvenidos - Reunión el viernes"]);
    // Too long for the limit: nothing changes.
    let out = me(&mut p, &format!("!tema añadir {}", "x".repeat(70)));
    assert!(topics(&out).is_empty());
    assert_eq!(messages_to(&out, "#xbnc"), vec!["El tema quedaría demasiado largo (máximo 80 letras): quita alguna parte."]);
    let out = me(&mut p, "!tema quitar 7");
    assert_eq!(messages_to(&out, "#xbnc"), vec!["Indica el número de la parte (1 a 1)."]);
    assert_eq!(topics(&me(&mut p, "!tema deshacer")), vec!["TOPIC #xbnc :Bienvenidos"]);
    // The topic before the first change is not known: undo stops there.
    let out = me(&mut p, "!tema deshacer");
    assert_eq!(messages_to(&out, "#xbnc"), vec!["No hay un tema anterior."]);
    // Six parts at most; a long part is cut without breaking a character.
    let mut q = Plug::new("topic", "en", json!({"channels": "", "allowed": "", "separator": "|", "max_length": 390, "trigger": "", "lang": ""}));
    for i in 1..=6 {
        assert_eq!(topics(&me(&mut q, &format!("!topic add p{i}"))).len(), 1);
    }
    let out = me(&mut q, "!topic add p7");
    assert_eq!(messages_to(&out, "#xbnc"), vec!["There are 6 parts already: remove one with !topic del number."]);
    me(&mut q, "!topic clear");
    let out = me(&mut q, &format!("!topic set {}", "ñ".repeat(150)));
    let t = &topics(&out)[0];
    assert!(t.len() <= "TOPIC #xbnc :".len() + 200 && t.ends_with('ñ'), "{t}");
    let out = me(&mut q, "!topic del 1");
    assert_eq!(messages_to(&out, "#xbnc"), vec!["The topic has no parts to remove."]);
    let out = me(&mut q, "!topic dance");
    assert!(messages_to(&out, "#xbnc")[0].starts_with("Usage: !topic"));
}
