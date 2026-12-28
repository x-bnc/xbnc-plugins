use serde_json::{json, Value};
use xbnc_plugins_tests::*;
use xbncd::plugins::Output;

fn cfg(extra: Value) -> Value {
    let mut c = json!({"channels": "#xbnc\n#xbnc-dev", "helpers": "*!*@staff.example.org\ncarol", "notify": "ops",
        "voice": false, "max_queue": 20, "max_wait": 60, "remind": 10, "trigger": "", "lang": ""});
    for (k, v) in extra.as_object().unwrap() {
        c[k] = v.clone();
    }
    c
}

fn notices(out: &Output, target: &str) -> Vec<String> {
    out.actions
        .iter()
        .filter_map(|a| match a {
            Action::Notice { target: t, text } if t == target => Some(text.clone()),
            _ => None,
        })
        .collect()
}

fn raws(out: &Output) -> Vec<String> {
    out.actions
        .iter()
        .filter_map(|a| match a {
            Action::Raw(l) => Some(l.clone()),
            _ => None,
        })
        .collect()
}

/// A channel message from someone with a mask of our choosing.
fn from(p: &mut Plug, mask: &str, chan: &str, text: &str) -> Output {
    let nick = mask.split('!').next().unwrap();
    p.send(json!({"event": "message", "command": "PRIVMSG", "conversation": chan, "channel": true,
        "from": nick, "from_mask": mask, "text": text, "action": false, "outgoing": nick == "y2k"}))
}

#[test]
fn people_wait_in_order_and_helpers_take_them() {
    let mut p = Plug::new("helpdesk", "en", cfg(json!({})));
    let out = p.say("bob", "#xbnc", "!helpme my bouncer does not connect");
    assert_eq!(
        messages_to(&out, "#xbnc"),
        ["bob, you are number 1 in the help queue. Someone will be with you soon. !cancel to leave it."]
    );
    assert_eq!(notices(&out, "@#xbnc"), ["Help queue: bob is waiting (number 1): my bouncer does not connect"]);
    let out = p.say("dave", "#xbnc", "!ayuda");
    assert_eq!(messages_to(&out, "#xbnc")[0], "dave, you are number 2 in the help queue. Someone will be with you soon. !cancel to leave it.");
    assert_eq!(notices(&out, "@#xbnc"), ["Help queue: dave is waiting (number 2)"]);
    // Asking again: answered once, then quiet for a minute (no flood).
    assert_eq!(messages_to(&p.say("bob", "#xbnc", "!helpme"), "#xbnc"), ["bob, you are already in the queue: number 1."]);
    assert!(p.say("bob", "#xbnc", "!helpme").actions.is_empty());
    // Anyone sees the queue.
    let q = p.answer("#xbnc", "!queue");
    assert!(q.starts_with("Help queue (2): 1. bob (<1 min): my bouncer does not connect | 2. dave (<1 min)"), "{q}");
    // Not a helper (a nick alone is not enough): ignored.
    assert!(p.say("eve", "#xbnc", "!next").actions.is_empty());
    assert!(from(&mut p, "carol!c@elsewhere", "#xbnc", "!next").actions.is_empty());
    // You are always a helper.
    let out = p.say("y2k", "#xbnc", "!next");
    assert_eq!(messages_to(&out, "#xbnc"), ["bob, y2k is helping you now."]);
    assert!(raws(&out).is_empty(), "no voice unless it is turned on");
    // A helper by mask takes someone in particular.
    let out = from(&mut p, "ann!a@staff.example.org", "#xbnc", "!take DAVE");
    assert_eq!(messages_to(&out, "#xbnc"), ["dave, ann is helping you now."]);
    assert_eq!(p.answer("#xbnc", "!queue"), "The help queue is empty.");
    assert_eq!(messages_to(&p.say("y2k", "#xbnc", "!next"), "#xbnc"), ["Nobody is waiting."]);
    assert_eq!(messages_to(&p.say("y2k", "#xbnc", "!take nobody"), "#xbnc"), ["nobody is not in the queue."]);
    assert_eq!(messages_to(&p.say("y2k", "#xbnc", "!done bob"), "#xbnc"), ["Done: bob."]);
    // Each channel has its own queue; other channels are not served.
    assert_eq!(messages_to(&p.say("bob", "#xbnc-dev", "!helpme"), "#xbnc-dev")[0].split(',').next(), Some("bob"));
    assert!(p.answer("#xbnc-dev", "!queue").starts_with("Help queue (1): 1. bob"));
    assert!(p.say("bob", "#other", "!helpme").actions.is_empty());
    // !cancel
    assert_eq!(messages_to(&p.say("bob", "#xbnc-dev", "!cancel"), "#xbnc-dev"), ["bob, you have left the queue."]);
    assert!(p.say("bob", "#xbnc-dev", "!cancel").actions.is_empty());
}

#[test]
fn leaving_and_nick_changes_are_followed() {
    let mut p = Plug::new("helpdesk", "en", cfg(json!({})));
    for (n, c) in [("bob", "#xbnc"), ("bob", "#xbnc-dev"), ("dave", "#xbnc"), ("eve", "#xbnc"), ("fred", "#xbnc")] {
        p.say(n, c, "!helpme");
    }
    p.send(json!({"event": "nick", "from": "bob", "new": "bobby", "channels": ["#xbnc", "#xbnc-dev"], "self": false}));
    assert!(p.answer("#xbnc", "!queue").starts_with("Help queue (4): 1. bobby"));
    p.send(json!({"event": "part", "channel": "#xbnc", "from": "dave", "from_mask": "dave!d@host", "text": "", "self": false}));
    p.send(json!({"event": "kick", "channel": "#xbnc", "target": "eve", "from": "y2k", "text": "", "self": false}));
    // A quit takes them out of every queue.
    p.send(json!({"event": "quit", "from": "bobby", "from_mask": "bobby!u@host", "text": "bye", "channels": ["#xbnc"]}));
    assert!(p.answer("#xbnc", "!queue").starts_with("Help queue (1): 1. fred"), "{:?}", p.kv_keys(""));
    assert_eq!(p.answer("#xbnc-dev", "!queue"), "The help queue is empty.");
    // Our own part does not empty the queue.
    p.send(json!({"event": "part", "channel": "#xbnc", "from": "y2k", "from_mask": "y2k!y@host", "text": "", "self": true}));
    assert!(p.answer("#xbnc", "!queue").starts_with("Help queue (1)"));
}

#[test]
fn long_waits_leave_and_helpers_are_reminded() {
    let mut p = Plug::new("helpdesk", "en", cfg(json!({})));
    // Kept in the store: bob waited 2 hours, carol 5 minutes; the last
    // reminder was 20 minutes ago.
    let now = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).unwrap().as_millis() as i64;
    p.kv_put(
        "q:#xbnc",
        &format!("#xbnc\n{}\tbob\tbob!u@host\told question\n{}\tcarol\tcarol!u@host\tnew question", now - 7_200_000, now - 300_000),
    );
    p.kv_put("r:#xbnc", &(now - 1_200_000).to_string());
    let out = p.timer();
    assert_eq!(notices(&out, "@#xbnc"), ["Help queue (1): 1. carol (5 min): new question"]);
    // Not again until 10 more minutes.
    assert!(p.timer().actions.is_empty());
    // An empty queue is not stored.
    p.say("carol", "#xbnc", "!cancel");
    assert!(p.kv_keys("q:").is_empty(), "{:?}", p.kv_keys(""));
    p.timer();
    assert!(p.kv_keys("r:").is_empty());
    // /msg *helpdesk
    p.say("dave", "#xbnc-dev", "!helpme");
    assert_eq!(p.command(""), ["#xbnc-dev: Help queue (1): 1. dave (<1 min)"]);
    assert_eq!(p.command("clear #xbnc-dev"), ["Queue of #xbnc-dev cleared."]);
    assert_eq!(p.command(""), ["Nobody is waiting in the help queues."]);
}

#[test]
fn options_and_spanish() {
    let mut p = Plug::new(
        "helpdesk",
        "es",
        cfg(json!({"voice": true, "max_queue": 2, "notify": "channel", "trigger": "!Soporte", "remind": 0})),
    );
    let out = p.say("bob", "#xbnc", "!soporte \u{3}4colores\u{3} y\ttabulador");
    assert_eq!(
        messages_to(&out, "#xbnc"),
        [
            "bob, eres el número 1 en la cola de ayuda. Enseguida te atiende alguien. !cancelar para salir de ella.",
            "Cola de ayuda: bob está esperando (número 1): 4colores ytabulador",
        ]
    );
    p.say("dave", "#xbnc", "!ayuda");
    assert_eq!(
        messages_to(&p.say("eve", "#xbnc", "!helpme"), "#xbnc"),
        ["eve, la cola de ayuda está llena. Prueba dentro de un rato."]
    );
    let out = p.say("y2k", "#xbnc", "!siguiente");
    assert_eq!(messages_to(&out, "#xbnc"), ["bob, te atiende ahora y2k."]);
    assert_eq!(raws(&out), ["MODE #xbnc +v bob"]);
    let out = p.say("y2k", "#xbnc", "!hecho bob");
    assert_eq!(raws(&out), ["MODE #xbnc -v bob"]);
    assert_eq!(messages_to(&out, "#xbnc"), ["Atendido: bob."]);
    assert_eq!(p.answer("#xbnc", "!cola"), "Cola de ayuda (1): 1. dave (<1 min)");
    // A long reason with accents is cut at a whole character.
    let long = "á".repeat(200);
    p.say("y2k", "#xbnc", "!siguiente");
    let out = p.say("fred", "#xbnc", &format!("!ayuda {long}"));
    let reason = messages_to(&out, "#xbnc")[1].rsplit(": ").next().unwrap().to_string();
    assert!(reason.chars().all(|c| c == 'á') && reason.len() <= 150, "{reason}");
    assert_eq!(p.command("ayuda")[0].split(':').next(), Some("En el canal"));
}
