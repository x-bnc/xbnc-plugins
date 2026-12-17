use serde_json::{json, Value};
use xbnc_plugins_tests::*;

fn cfg() -> Value {
    json!({"repos": "#xbnc-dev x-bnc/xbnc\nx-bnc/xbnc-plugins #xbnc\n#bad not-a-repo\n#xbnc https://github.com/x-bnc/site",
           "interval": 10, "show_releases": true, "show_issues": true, "show_prs": true,
           "show_push": true, "show_stars": false, "in_queries": true, "trigger": "", "lang": ""})
}

fn ev(id: u64, kind: &str, actor: &str, payload: Value) -> Value {
    json!({"id": id.to_string(), "type": kind, "actor": {"id": 1, "login": actor},
           "repo": {"id": 1, "name": "x-bnc/xbnc"}, "payload": payload, "public": true,
           "created_at": "2026-12-08T20:00:00Z"})
}

/// The next poll: the request it makes, as (id, url).
fn poll(p: &mut Plug) -> (String, String) {
    let out = p.timer();
    let r = requests(&out);
    assert_eq!(r.len(), 1, "{:?}", out.actions);
    r[0].clone()
}

#[test]
fn activity_is_posted_once_and_oldest_first() {
    let mut p = Plug::new("github", "en", cfg());
    let (id, url) = poll(&mut p);
    assert_eq!(url, "https://api.github.com/repos/x-bnc/xbnc/events?per_page=10");
    // The first look only remembers.
    let first = json!([ev(100, "WatchEvent", "eve", json!({"action": "started"}))]);
    assert!(p.http(&id, 200, &first.to_string()).actions.is_empty());
    // Not again until the interval has passed; meanwhile the next repository.
    let (_, url2) = poll(&mut p);
    assert_eq!(url2, "https://api.github.com/repos/x-bnc/xbnc-plugins/events?per_page=10");
    let (_, url3) = poll(&mut p);
    assert_eq!(url3, "https://api.github.com/repos/x-bnc/site/events?per_page=10");
    assert!(p.timer().actions.is_empty(), "the 4th line is not valid; all three are waiting");
    // New activity (GitHub lists newest first).
    let news = json!([
        ev(106, "ReleaseEvent", "y2k", json!({"action": "published", "release": {"tag_name": "v1.1.4", "name": "xBNC 1.1.4", "html_url": "https://github.com/x-bnc/xbnc/releases/tag/v1.1.4"}})),
        ev(105, "PullRequestEvent", "carol", json!({"action": "closed", "number": 13, "pull_request": {"number": 13, "title": "Fix /list", "merged": true, "html_url": "https://github.com/x-bnc/xbnc/pull/13"}})),
        ev(104, "IssuesEvent", "bob", json!({"action": "opened", "issue": {"number": 12, "title": "Crash on /list\nwith 80k channels", "html_url": "https://github.com/x-bnc/xbnc/issues/12"}})),
        ev(103, "PushEvent", "y2k", json!({"ref": "refs/heads/main", "size": 3, "commits": [{"message": "First"}, {"message": "Second"}, {"message": "Fix the panel chat\n\nLonger text"}]})),
        ev(102, "WatchEvent", "eve", json!({"action": "started"})),
        ev(101, "IssueCommentEvent", "bob", json!({"action": "created"})),
        ev(100, "WatchEvent", "eve", json!({"action": "started"})),
    ]);
    let out = p.http(&id, 200, &news.to_string());
    assert_eq!(
        messages_to(&out, "#xbnc-dev"),
        vec![
            "[x-bnc/xbnc] y2k pushed 3 commits to main: \"Fix the panel chat\" \u{2014} https://github.com/x-bnc/xbnc/commits/main",
            "[x-bnc/xbnc] bob opened issue #12: Crash on /list \u{2014} https://github.com/x-bnc/xbnc/issues/12",
            "[x-bnc/xbnc] carol merged pull request #13: Fix /list \u{2014} https://github.com/x-bnc/xbnc/pull/13",
            "[x-bnc/xbnc] y2k published release v1.1.4: xBNC 1.1.4 \u{2014} https://github.com/x-bnc/xbnc/releases/tag/v1.1.4",
        ]
    );
    // The same answer again posts nothing.
    assert!(p.http(&id, 200, &news.to_string()).actions.is_empty());
}

#[test]
fn trimmed_payloads_too_many_and_spanish() {
    let mut p = Plug::new("github", "es", cfg());
    let (id, _) = poll(&mut p);
    p.http(&id, 200, "[]");
    // An empty first answer remembers nothing: the next one is still a first look.
    let (id, _) = poll(&mut p);
    let _ = id;
    let mut q = Plug::new("github", "es", cfg());
    let (id, _) = poll(&mut q);
    q.http(&id, 200, &json!([ev(10, "WatchEvent", "eve", json!({}))]).to_string());
    // Newer GitHub answers: no commits, no PR title.
    let mut list = vec![
        ev(20, "PushEvent", "y2k", json!({"ref": "refs/heads/dev", "head": "abc"})),
        ev(19, "PullRequestEvent", "bob", json!({"action": "opened", "number": 7, "pull_request": {"id": 1, "number": 7}})),
        ev(18, "PushEvent", "y2k", json!({"ref": "refs/tags/v2"})),
        ev(17, "ForkEvent", "eve", json!({"forkee": {"full_name": "eve/xbnc"}})),
    ];
    for n in 11..17 {
        list.push(ev(n, "IssuesEvent", "bob", json!({"action": "closed", "issue": {"number": n, "title": "Old", "html_url": format!("https://github.com/x-bnc/xbnc/issues/{n}")}})));
    }
    // In any order: shown oldest first.
    let out = q.http(&id, 200, &Value::Array(list).to_string());
    let m = messages_to(&out, "#xbnc-dev");
    assert_eq!(m.len(), 5, "{m:?}");
    assert_eq!(m[0], "[x-bnc/xbnc] bob cerró la issue #11: Old \u{2014} https://github.com/x-bnc/xbnc/issues/11");
    assert_eq!(m[4], "[x-bnc/xbnc] \u{2026} y 4 novedades más: https://github.com/x-bnc/xbnc");
    // Stars and forks are off by default; tags are left to the release.
    assert!(!m.iter().any(|l| l.contains("fork") || l.contains("refs/tags")));
}

#[test]
fn trimmed_push_and_pr_lines() {
    let mut p = Plug::new("github", "en", cfg());
    p.config["show_stars"] = json!(true);
    let (id, _) = poll(&mut p);
    p.http(&id, 200, &json!([ev(1, "WatchEvent", "eve", json!({}))]).to_string());
    let list = json!([
        ev(4, "ForkEvent", "eve", json!({"forkee": {"full_name": "eve/xbnc"}})),
        ev(3, "PullRequestEvent", "bob", json!({"action": "opened", "number": 7, "pull_request": {"id": 1, "number": 7}})),
        ev(2, "PushEvent", "y2k", json!({"ref": "refs/heads/dev", "head": "abc"})),
    ]);
    let out = p.http(&id, 200, &list.to_string());
    assert_eq!(
        messages_to(&out, "#xbnc-dev"),
        vec![
            "[x-bnc/xbnc] y2k pushed to dev \u{2014} https://github.com/x-bnc/xbnc/commits/dev",
            "[x-bnc/xbnc] bob opened pull request #7 \u{2014} https://github.com/x-bnc/xbnc/pull/7",
            "[x-bnc/xbnc] eve forked it: eve/xbnc",
        ]
    );
}

#[test]
fn lookups() {
    let mut p = Plug::new("github", "en", cfg());
    // A repository.
    let out = p.say("bob", "#xbnc", "!gh x-bnc/xbnc");
    let r = requests(&out);
    assert_eq!(r[0].1, "https://api.github.com/repos/x-bnc/xbnc");
    let repo = json!({"full_name": "x-bnc/xbnc", "description": "xBNC: modern IRC bouncer written in Rust, with a web panel.",
        "stargazers_count": 2, "forks_count": 0, "open_issues_count": 3, "language": "Rust", "archived": false,
        "html_url": "https://github.com/x-bnc/xbnc"});
    let out = p.http(&r[0].0, 200, &repo.to_string());
    assert_eq!(messages_to(&out, "#xbnc"), vec!["[x-bnc/xbnc] xBNC: modern IRC bouncer written in Rust, with a web panel. \u{2014} \u{2605} 2, 0 forks, 3 open issues, Rust \u{2014} https://github.com/x-bnc/xbnc".to_string()]);
    // An issue in the channel's repository (#xbnc has x-bnc/xbnc-plugins first).
    // Commands in a channel are limited to one every 5 seconds: use another
    // instance for the next one.
    let mut p = Plug::new("github", "en", cfg());
    let out = p.say("bob", "#xbnc", "!gh #12");
    let r = requests(&out);
    assert_eq!(r[0].1, "https://api.github.com/repos/x-bnc/xbnc-plugins/issues/12");
    let issue = json!({"number": 12, "title": "Add a dice plugin", "state": "open", "user": {"login": "bob"}, "comments": 1,
        "html_url": "https://github.com/x-bnc/xbnc-plugins/issues/12"});
    let out = p.http(&r[0].0, 200, &issue.to_string());
    assert_eq!(messages_to(&out, "#xbnc"), vec!["[x-bnc/xbnc-plugins#12] Issue (open): Add a dice plugin \u{2014} by bob, 1 comment \u{2014} https://github.com/x-bnc/xbnc-plugins/issues/12".to_string()]);
    // A merged pull request, asked privately (answers to you only).
    let r = requests(&p.send(json!({"event": "command", "text": "x-bnc/xbnc#13"})));
    let pr = json!({"number": 13, "title": "Fix /list", "state": "closed", "user": {"login": "carol"}, "comments": 4,
        "pull_request": {"merged_at": "2026-12-01T10:00:00Z"}, "html_url": "https://github.com/x-bnc/xbnc/pull/13"});
    let out = p.http(&r[0].0, 200, &pr.to_string());
    assert_eq!(out.actions, vec![Action::Tell("[x-bnc/xbnc#13] Pull request (merged): Fix /list \u{2014} by carol, 4 comments \u{2014} https://github.com/x-bnc/xbnc/pull/13".into())]);
    // Not found and rate limited.
    let r = requests(&p.send(json!({"event": "command", "text": "nobody/nothing"})));
    let out = p.http(&r[0].0, 404, "{\"message\":\"Not Found\"}");
    assert_eq!(out.actions, vec![Action::Tell("Can't find nobody/nothing on GitHub.".into())]);
    let r = requests(&p.send(json!({"event": "command", "text": "x-bnc/xbnc"})));
    let out = p.http(&r[0].0, 403, "{}");
    assert_eq!(out.actions, vec![Action::Tell("GitHub limits the queries made without signing in: try again in a few minutes.".into())]);
    // While limited, no new queries (and no polling).
    assert_eq!(p.command("x-bnc/xbnc"), vec!["GitHub limits the queries made without signing in: try again in a few minutes.".to_string()]);
    assert!(p.timer().actions.is_empty());
    // Bad input.
    let mut p = Plug::new("github", "en", cfg());
    assert_eq!(p.answer("#xbnc", "!gh not a repo"), "Write the repository as owner/repo, for example x-bnc/xbnc.");
    let mut p = Plug::new("github", "en", cfg());
    assert_eq!(p.answer("#other", "!gh #3"), "This channel has no repository: use !gh owner/repo#12.");
    let mut p = Plug::new("github", "en", cfg());
    assert_eq!(p.answer("#xbnc", "!gh"), "Usage: !gh owner/repo, !gh owner/repo#12, !gh #12. Here: x-bnc/xbnc-plugins, x-bnc/site");
}

#[test]
fn errors_list_and_rate_limit_in_channels() {
    let mut p = Plug::new("github", "en", cfg());
    let (id, _) = poll(&mut p);
    let out = p.http(&id, 404, "{}");
    assert_eq!(out.actions, vec![Action::Tell("Cannot read the activity of x-bnc/xbnc: does not exist or is private.".into())]);
    // Told once.
    let list = p.command("list");
    assert_eq!(list[0], "#xbnc-dev x-bnc/xbnc (error: does not exist or is private)");
    assert_eq!(list.len(), 3);
    // Two commands within 5 seconds in a channel: only the first is asked.
    assert_eq!(requests(&p.say("bob", "#xbnc", "!gh x-bnc/xbnc")).len(), 1);
    assert!(p.say("bob", "#xbnc", "!gh x-bnc/xbnc").actions.is_empty());
    // Private messages can be turned off.
    let mut p = Plug::new("github", "en", cfg());
    p.config["in_queries"] = json!(false);
    assert!(p.say("bob", "bob", "!gh x-bnc/xbnc").actions.is_empty());
    assert!(p.command("hello")[0].starts_with("GitHub activity in your channels"));
}

/// The first time, before a superadministrator approves the site.
#[test]
fn an_unapproved_site_is_explained() {
    let mut p = Plug::new("github", "en", cfg());
    let out = p.say("bob", "#xbnc", "!gh x-bnc/xbnc");
    let (id, _) = requests(&out)[0].clone();
    let out = p.send(json!({"event": "http", "id": id, "status": 0, "body": "",
        "error": "api.github.com is not an approved domain for this plugin"}));
    match &out.actions[..] {
        [Action::Tell(t), Action::Privmsg { target, text }] => {
            assert!(t.starts_with("The site api.github.com is not approved yet"), "{t}");
            assert_eq!(target, "#xbnc");
            assert_eq!(text, "GitHub is not turned on in this bouncer yet.");
        }
        other => panic!("{other:?}"),
    }
}
