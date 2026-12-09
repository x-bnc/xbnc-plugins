use serde_json::json;
use std::time::{SystemTime, UNIX_EPOCH};
use xbnc_plugins_tests::*;

fn now_ms() -> i64 {
    SystemTime::now().duration_since(UNIX_EPOCH).unwrap().as_millis() as i64
}

/// (year, month, day, hour, minute) of a UTC moment.
fn civil(ms: i64) -> (i64, i64, i64, i64, i64) {
    let days = ms.div_euclid(86_400_000);
    let mins = ms.rem_euclid(86_400_000) / 60_000;
    let z = days + 719_468;
    let era = z.div_euclid(146_097);
    let doe = z - era * 146_097;
    let yoe = (doe - doe / 1460 + doe / 36524 - doe / 146_096) / 365;
    let doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    let mp = (5 * doy + 2) / 153;
    let d = doy - (153 * mp + 2) / 5 + 1;
    let m = if mp < 10 { mp + 3 } else { mp - 9 };
    let y = yoe + era * 400 + i64::from(m <= 2);
    (y, m, d, mins / 60, mins % 60)
}

/// "MM/DD/YYYY HH:MM" (UTC) of a moment `ahead_min` minutes from now.
fn when(ahead_min: i64) -> String {
    let (y, m, d, h, mi) = civil(now_ms() + ahead_min * 60_000);
    format!("{m:02}/{d:02}/{y} {h:02}:{mi:02}")
}

fn cfg() -> serde_json::Value {
    json!({"timezone": "UTC", "day_first": false, "remind_before": "60, 10", "public": true,
           "channels": "", "max_events": 30, "trigger": "", "lang": ""})
}

#[test]
fn add_list_detail_and_remove() {
    let mut p = Plug::new("agenda", "en", cfg());
    let a = p.answer("#xbnc", &format!("!event add {} Release party", when(3 * 1440)));
    assert!(a.starts_with("Saved: \"Release party\" on "), "{a}");
    assert!(a.contains("(UTC), in 2 d 23 h") || a.contains("(UTC), in 3 d"), "{a}");
    p.answer("#xbnc", &format!("!event add {} Weekly meeting", when(1440)));
    // Listed by time, numbered.
    let out = p.say("bob", "#xbnc", "!events");
    let lines = messages_to(&out, "#xbnc");
    assert_eq!(lines.len(), 2, "{lines:?}");
    assert!(lines[0].starts_with("1) ") && lines[0].ends_with(" Weekly meeting"), "{}", lines[0]);
    assert!(lines[1].starts_with("2) ") && lines[1].ends_with(" Release party"), "{}", lines[1]);
    // Details.
    let d = p.answer("#xbnc", "!event 2");
    assert!(d.starts_with("Release party \u{2014} ") && d.ends_with(". Added by bob."), "{d}");
    // Only who added it, or the owner, can remove it.
    let out = p.say("carol", "#xbnc", "!event del 1");
    assert_eq!(messages_to(&out, "#xbnc"), vec!["Only who added it can remove it (bob).".to_string()]);
    let out = p.say("y2k", "#xbnc", "!event del 1");
    assert_eq!(messages_to(&out, "#xbnc"), vec!["Removed: Weekly meeting".to_string()]);
    assert_eq!(p.answer("#xbnc", "!event del 5"), "There is no event 5. See them with !events.");
    // Another channel has its own calendar.
    assert!(p.answer("#xbnc-dev", "!events").starts_with("No events in #xbnc-dev."));
    assert_eq!(p.kv_keys("e/#xbnc/").len(), 1);
}

#[test]
fn dates_people_write() {
    let mut p = Plug::new("agenda", "en", cfg());
    for q in ["tomorrow 8pm Dinner", "tomorrow 8:30 pm Dinner", "friday 18:30 Match", "today 23:59 Late"] {
        let a = p.answer("#xbnc", &format!("!event add {q}"));
        // "today 23:59" may already have passed when the test runs late at night.
        assert!(a.starts_with("Saved: ") || (q.starts_with("today") && a == "That date has already passed."), "{q}: {a}");
    }
    // Month first by default; a first number above 12 is the day.
    let (y, _, _, _, _) = civil(now_ms() + 40 * 86_400_000);
    let (_, m, d, _, _) = civil(now_ms() + 40 * 86_400_000);
    let a = p.answer("#xbnc", &format!("!event add {d}/{m}/{y} 10:00 Day first"));
    if d > 12 {
        assert!(a.contains(&format!("on {m:02}/{d:02}/{y} 10:00 AM")), "{a}");
    }
    let iso = p.answer("#xbnc", &format!("!event add {y}-{m:02}-{d:02} 10:00 ISO"));
    assert!(iso.contains(&format!("on {m:02}/{d:02}/{y} 10:00 AM")), "{iso}");
    // With day_first the answers use day/month and a 24-hour clock.
    p.config["day_first"] = json!(true);
    let a = p.answer("#xbnc", &format!("!event add {d:02}/{m:02}/{y} 22:15 Night"));
    assert!(a.contains(&format!("on {d:02}/{m:02}/{y} 22:15")), "{a}");
    // Wrong dates.
    for (q, err) in [
        ("02/31/2027 10:00 Never", "I can't read the date."),
        ("tomorrow 25:00 Never", "I can't read the date."),
        ("tomorrow 13pm Never", "I can't read the date."),
        ("someday 10:00 Never", "I can't read the date."),
        ("tomorrow 10:00", "The event needs a title."),
    ] {
        let a = p.answer("#xbnc", &format!("!event add {q}"));
        assert!(a.starts_with(err), "{q}: {a}");
    }
    let past = { let (y, m, d, _, _) = civil(now_ms() - 3 * 86_400_000); format!("{d:02}/{m:02}/{y} 10:00 Old") };
    assert_eq!(p.answer("#xbnc", &format!("!event add {past}")), "That date has already passed.");
    let far = { let (y, m, d, _, _) = civil(now_ms() + 400 * 86_400_000); format!("{d:02}/{m:02}/{y} 10:00 Far") };
    assert_eq!(p.answer("#xbnc", &format!("!event add {far}")), "Events can only be added up to a year ahead.");
}

#[test]
fn reminders_and_start() {
    let mut p = Plug::new("agenda", "en", cfg());
    p.answer("#xbnc", &format!("!event add {} Standup", when(66)));
    // 60 and 10 minutes before: nothing yet.
    assert!(p.timer().actions.is_empty());
    // A reminder at 70 minutes is already due: sent once, with the time left.
    p.config["remind_before"] = json!("70, 30");
    let out = p.timer();
    let lines = messages_to(&out, "#xbnc");
    assert_eq!(lines.len(), 1, "{:?}", out.actions);
    assert!(lines[0].starts_with("[Event] Standup starts in 1 h 5 min (") || lines[0].starts_with("[Event] Standup starts in 1 h 6 min ("), "{}", lines[0]);
    assert!(p.timer().actions.is_empty(), "sent only once");
    // An event that started a minute ago is announced and removed; one that
    // started an hour ago (xBNC was off) is only removed.
    let start = now_ms() - 60_000;
    p.kv_put(&format!("e/#xbnc/{start:013}/1"), "Lunch\tbob\t#xbnc\t1000000");
    let old = now_ms() - 3_600_000;
    p.kv_put(&format!("e/#xbnc-dev/{old:013}/2"), "Old\tbob\t#xbnc-dev\t1000000");
    let out = p.timer();
    assert_eq!(messages_to(&out, "#xbnc"), vec!["[Event] Lunch is starting now.".to_string()]);
    assert!(messages_to(&out, "#xbnc-dev").is_empty());
    let keys = p.kv_keys("e/");
    assert_eq!(keys.len(), 1, "{keys:?}");
    assert!(keys[0].starts_with("e/#xbnc/"));
    // Not while the network is disconnected.
    p.kv_put(&format!("e/#xbnc/{start:013}/3"), "Again\tbob\t#xbnc\t1000000");
    assert!(p.send(json!({"event": "timer", "connected": false})).actions.is_empty());
    assert_eq!(p.kv_keys("e/").len(), 2, "kept for when it connects");
}

#[test]
fn spanish_permissions_channels_and_commands() {
    let mut p = Plug::new("agenda", "es", cfg());
    let a = p.answer("#xbnc", "!evento añadir mañana 20:00 Cena");
    assert!(a.starts_with("Guardado: «Cena» el "), "{a}");
    assert!(p.answer("#xbnc", "!eventos").ends_with(" Cena"));
    assert!(p.answer("#xbnc", "!evento añadir mañana Cena").starts_with("No entiendo la fecha."));
    // Only you add events when "public" is off.
    p.config["public"] = json!(false);
    assert!(p.say("bob", "#xbnc", "!evento añadir mañana 21:00 Copa").actions.is_empty());
    let out = p.say("y2k", "#xbnc", "!evento añadir mañana 21:00 Copa");
    assert!(messages_to(&out, "#xbnc")[0].starts_with("Guardado: «Copa»"));
    // Only the listed channels.
    p.config["channels"] = json!("#xbnc-dev");
    assert!(p.say("bob", "#xbnc", "!eventos").actions.is_empty());
    // /msg *agenda
    let t = p.command("list");
    assert_eq!(t.len(), 2, "{t:?}");
    assert!(t[0].starts_with("#xbnc ") && t[0].ends_with(" Cena"), "{t:?}");
    let t = p.command("#xbnc-dev add mañana 10:00 Revisión");
    assert!(t[0].starts_with("Guardado: «Revisión»"), "{t:?}");
    let t = p.command("#xbnc-dev del 1");
    assert_eq!(t, vec!["Borrado: Revisión".to_string()]);
    assert!(p.command("ayuda")[0].starts_with("Agenda por canal."));
}

#[test]
fn time_zones() {
    let mut p = Plug::new("agenda", "en", cfg());
    // 8 PM in Buenos Aires (UTC-3) is 23:00 UTC: shown back in that zone.
    p.config["timezone"] = json!("America/Argentina/Buenos_Aires");
    let a = p.answer("#xbnc", "!event add tomorrow 8pm Asado");
    assert!(a.contains(" 8:00 PM (America/Argentina/Buenos_Aires)"), "{a}");
    let k = p.kv_keys("e/#xbnc/");
    let start: i64 = k[0].split('/').nth(2).unwrap().parse().unwrap();
    assert_eq!(civil(start).3, 23, "stored in UTC");
    // An unknown zone falls back to UTC.
    p.config["timezone"] = json!("Mars/Olympus");
    let a = p.answer("#xbnc", "!event add tomorrow 8pm Rover");
    assert!(a.contains(" 8:00 PM (UTC)"), "{a}");
}
