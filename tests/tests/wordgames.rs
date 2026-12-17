use serde_json::{json, Value};
use xbnc_plugins_tests::*;

fn cfg(channels: &str) -> Value {
    json!({"channels": channels, "seconds": 60, "trigger": "", "lang": ""})
}

/// The words of the plugin's lists, read from its source.
fn words() -> Vec<String> {
    let src = std::fs::read_to_string(format!("{}/../plugins/wordgames/wordgames.c", env!("CARGO_MANIFEST_DIR"))).unwrap();
    let mut out = Vec::new();
    for list in ["WORDS_EN[] = {", "WORDS_ES[] = {"] {
        let body = src.split(list).nth(1).unwrap().split("};").next().unwrap();
        out.extend(body.split('"').skip(1).step_by(2).map(String::from));
    }
    out
}

/// The word behind "Anagram: \x02E-T-K\x02 (…".
fn solve(line: &str) -> String {
    let letters = line.split('\u{2}').nth(1).unwrap().replace('-', "").to_lowercase();
    let mut want: Vec<char> = letters.chars().collect();
    want.sort();
    words()
        .into_iter()
        .find(|w| {
            let mut c: Vec<char> = w.chars().collect();
            c.sort();
            c == want
        })
        .unwrap_or_else(|| panic!("no word for {letters}"))
}

fn start(p: &mut Plug, chan: &str, text: &str) -> String {
    let out = p.say("bob", chan, text);
    let m = messages_to(&out, chan);
    assert_eq!(m.len(), 1, "{:?}", out.actions);
    m[0].clone()
}

#[test]
fn a_round_is_won_by_the_first_right_answer() {
    let mut p = Plug::new("wordgames", "en", cfg(""));
    let line = start(&mut p, "#xbnc", "!anagram");
    assert!(line.starts_with("Anagram: \u{2}") && line.contains(" letters, 60 seconds). The first one to write the word wins!"), "{line}");
    let word = solve(&line);
    // The letters are mixed up, never the word itself.
    assert_ne!(line.split('\u{2}').nth(1).unwrap().replace('-', "").to_lowercase(), word);
    // A second !anagram repeats the round instead of starting another.
    assert!(start(&mut p, "#xbnc", "!anagram").starts_with("A round is on: "));
    // Wrong answers say nothing; the right one, in any case, wins.
    assert!(p.say("carol", "#xbnc", "no idea").actions.is_empty());
    let out = p.say("carol", "#xbnc", &format!("{}!", word.to_uppercase()));
    let m = messages_to(&out, "#xbnc");
    assert_eq!(m.len(), 1, "{:?}", out.actions);
    assert!(m[0].starts_with(&format!("carol got it: \u{2}{}\u{2} (", word.to_uppercase())), "{}", m[0]);
    assert!(m[0].ends_with("s). Points: 1."), "{}", m[0]);
    // The round is over: the word again is just a message.
    assert!(p.say("dave", "#xbnc", &word).actions.is_empty());
    // Points add up and the top shows them.
    let line = start(&mut p, "#xbnc", "!anagram");
    let out = p.say("Carol", "#xbnc", &solve(&line));
    assert!(messages_to(&out, "#xbnc")[0].ends_with("Points: 2."));
    let line = start(&mut p, "#xbnc", "!anagram");
    p.say("dave", "#xbnc", &solve(&line));
    assert_eq!(start(&mut p, "#xbnc", "!anagram top"), "Best in #xbnc: 1. Carol (2), 2. dave (1)");
    // Per channel.
    assert_eq!(start(&mut p, "#xbnc-dev", "!anagram top"), "No points in this channel yet. Start with !anagram.");
    assert_eq!(p.command("top #xbnc"), vec!["Best in #xbnc: 1. Carol (2), 2. dave (1)"]);
    assert_eq!(p.command("reset #xbnc"), vec!["Points cleared in #xbnc (2)."]);
    assert_eq!(start(&mut p, "#xbnc", "!anagram top"), "No points in this channel yet. Start with !anagram.");
}

#[test]
fn spanish_hint_stop_and_channels() {
    let mut p = Plug::new("wordgames", "es", cfg("#xbnc"));
    let line = start(&mut p, "#xbnc", "!anagrama");
    assert!(line.starts_with("Anagrama: \u{2}") && line.contains(" letras, 60 segundos). ¡El primero en escribir la palabra gana!"), "{line}");
    let word = solve(&line);
    let first = word[..1].to_uppercase();
    assert_eq!(start(&mut p, "#xbnc", "!anagrama pista"), format!("Pista: empieza por \u{2}{first}\u{2}."));
    // Only one hint per round.
    assert!(p.say("bob", "#xbnc", "!anagrama pista").actions.is_empty());
    // Only you can stop it.
    assert!(p.say("bob", "#xbnc", "!anagrama parar").actions.is_empty());
    let out = p.say("y2k", "#xbnc", "!anagrama parar");
    assert_eq!(messages_to(&out, "#xbnc"), vec![format!("Ronda terminada: era \u{2}{}\u{2}.", word.to_uppercase())]);
    // Accents do not matter in the answers.
    let line = start(&mut p, "#xbnc", "!anagrama");
    let w = solve(&line);
    let accented = w.replacen('a', "á", 1).replacen('o', "ó", 1);
    let out = p.say("ana", "#xbnc", &accented);
    assert!(messages_to(&out, "#xbnc")[0].starts_with("ana acierta: "), "{accented}: {:?}", out.actions);
    // Not in other channels, nor in private messages.
    assert!(p.say("bob", "#otro", "!anagrama").actions.is_empty());
    assert!(p.say("bob", "bob", "!anagrama").actions.is_empty());
    assert!(p.command("ayuda")[0].starts_with("Anagramas: "));
}

#[test]
fn rounds_end_when_the_time_is_up() {
    let mut p = Plug::new("wordgames", "en", json!({"channels": "", "seconds": 20, "trigger": "", "lang": ""}));
    let line = start(&mut p, "#xbnc", "!anagram");
    let word = solve(&line);
    assert!(p.timer().actions.is_empty(), "still running");
    std::thread::sleep(std::time::Duration::from_millis(20_200));
    let out = p.timer();
    assert_eq!(messages_to(&out, "#xbnc"), vec![format!("Time is up: it was \u{2}{}\u{2}.", word.to_uppercase())]);
    assert!(p.say("bob", "#xbnc", &word).actions.is_empty());
}
