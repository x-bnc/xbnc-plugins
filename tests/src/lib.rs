//! Helpers to run a plugin of this repository (dist/<id>.wasm, built with
//! `make`) inside xBNC's own plugin sandbox, with its key-value store on a
//! temporary database, and feed it events as xBNC does.

use serde_json::{json, Value};
use std::sync::Arc;
pub use xbncd::plugins::Action;
use xbncd::plugins::{Output, Plugin, PluginInstance};

pub struct Plug {
    pub inst: PluginInstance,
    pub lang: String,
    pub config: Value,
    pub state: Value,
    db: xbncd::db::Db,
    nid: i64,
    id: String,
    _dir: tempfile::TempDir,
}

/// The built plugin file.
pub fn wasm(id: &str) -> Vec<u8> {
    let path = format!("{}/../dist/{id}.wasm", env!("CARGO_MANIFEST_DIR"));
    std::fs::read(&path).unwrap_or_else(|_| panic!("{path} is missing: run `make` first"))
}

impl Plug {
    pub fn new(id: &str, lang: &str, config: Value) -> Plug {
        let w = wasm(id);
        let dir = tempfile::tempdir().unwrap();
        let d = xbncd::db::Db::open(&dir.path().join("x.db")).unwrap();
        let manifest = xbncd::plugins::read_manifest(&w).unwrap();
        let nid = d
            .with(|c| {
                let uid = xbncd::db::create_user(c, "y2k", "x", false)?;
                let n = xbncd::db::NewNetwork {
                    name: "example".into(),
                    host: "irc.example.org".into(),
                    port: 6697,
                    tls: true,
                    nick: "y2k".into(),
                    username: "y2k".into(),
                    realname: "y2k".into(),
                    server_password_enc: None,
                    sasl_username: None,
                    sasl_password_enc: None,
                };
                let nid = xbncd::db::create_network(c, uid, &n, 10)?;
                xbncd::db::upsert_plugin(c, &manifest, "sha", w.len() as i64, "test")?;
                Ok(nid)
            })
            .unwrap();
        let e = xbncd::plugins::engine();
        let p = Arc::new(Plugin::compile(&e, &w).unwrap());
        let mut inst = PluginInstance::new(&e, p).unwrap();
        inst.attach_storage(d.clone(), nid);
        Plug { inst, lang: lang.into(), config, state: Value::Null, db: d, nid, id: id.into(), _dir: dir }
    }

    /// Writes straight into the plugin's store (to set up a test).
    pub fn kv_put(&self, key: &str, value: &str) {
        let (nid, id, key, value) = (self.nid, self.id.clone(), key.to_string(), value.to_string());
        self.db
            .with(move |c| {
                c.execute(
                    "INSERT OR REPLACE INTO plugin_kv (network_id, plugin_id, key, value, updated) VALUES (?1, ?2, ?3, ?4, 0)",
                    xbncd::params![nid, id, key, value.into_bytes()],
                )?;
                Ok(())
            })
            .unwrap();
    }

    /// The keys in the plugin's store that start with `prefix`.
    pub fn kv_keys(&self, prefix: &str) -> Vec<String> {
        let (nid, id, prefix) = (self.nid, self.id.clone(), prefix.to_string());
        self.db
            .with(move |c| {
                let mut st = c.prepare("SELECT key FROM plugin_kv WHERE network_id = ?1 AND plugin_id = ?2 ORDER BY key")?;
                let rows = st.query_map(xbncd::params![nid, id], |r| r.get::<String>(0))?;
                Ok(rows.filter_map(|r| r.ok()).filter(|k| k.starts_with(&prefix)).collect())
            })
            .unwrap()
    }

    /// Sends one event (the common fields are added) and keeps the state
    /// the plugin returns, as xBNC does.
    pub fn send(&mut self, mut ev: Value) -> Output {
        for (k, v) in [("network", json!("example")), ("nick", json!("y2k")), ("connected", json!(true)), ("clients", json!(1))] {
            if ev.get(k).is_none() {
                ev[k] = v;
            }
        }
        ev["lang"] = json!(self.lang);
        ev["config"] = self.config.clone();
        ev["state"] = self.state.clone();
        let out = self.inst.call(&ev).expect("the plugin failed");
        assert!(out.refused.is_empty(), "refused actions: {:?}", out.refused);
        if let Some(s) = &out.state {
            self.state = s.clone();
        }
        out
    }

    /// A channel message from `from`.
    pub fn say(&mut self, from: &str, conv: &str, text: &str) -> Output {
        self.send(json!({"event": "message", "command": "PRIVMSG", "conversation": conv,
            "channel": conv.starts_with('#'), "from": from, "from_mask": format!("{from}!u@host"),
            "text": text, "action": false, "outgoing": from == "y2k"}))
    }

    /// The single line answered to a channel message.
    pub fn answer(&mut self, conv: &str, text: &str) -> String {
        let out = self.say("bob", conv, text);
        match &out.actions[..] {
            [Action::Privmsg { target, text }] if target == conv => text.clone(),
            [Action::Reply(t)] => t.clone(),
            other => panic!("expected one answer to {text:?}, got {other:?}"),
        }
    }

    /// /msg *id text
    pub fn command(&mut self, text: &str) -> Vec<String> {
        let out = self.send(json!({"event": "command", "text": text}));
        out.actions
            .into_iter()
            .map(|a| match a {
                Action::Tell(t) => t,
                other => panic!("expected tells, got {other:?}"),
            })
            .collect()
    }

    pub fn timer(&mut self) -> Output {
        self.send(json!({"event": "timer"}))
    }

    pub fn http(&mut self, id: &str, status: u16, body: &str) -> Output {
        self.send(json!({"event": "http", "id": id, "status": status, "body": body, "error": null}))
    }
}

/// The web requests among some actions, as (id, url).
pub fn requests(out: &Output) -> Vec<(String, String)> {
    out.actions
        .iter()
        .filter_map(|a| match a {
            Action::Http { id, url, .. } => Some((id.clone(), url.clone())),
            _ => None,
        })
        .collect()
}

/// The messages to a channel among some actions (answers to the event's
/// own conversation count as messages to it).
pub fn messages_to(out: &Output, target: &str) -> Vec<String> {
    out.actions
        .iter()
        .filter_map(|a| match a {
            Action::Privmsg { target: t, text } if t == target => Some(text.clone()),
            Action::Reply(text) => Some(text.clone()),
            _ => None,
        })
        .collect()
}
