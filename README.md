# xBNC plugins

Plugins for [xBNC](https://xbnc.org), the IRC bouncer, that are installed separately: they get new versions on their own schedule, without waiting for a new xBNC. *[Español](README.es.md)*

| Plugin | What it does | Internet |
| --- | --- | --- |
| [agenda](plugins/agenda) | A calendar for each channel, with reminders before each event: `!event add 12/24 8pm Dinner`. | No |
| [calc](plugins/calc) | Calculator and unit converter: `!calc 15% of 230`, `!calc 5 km in mi`. | No |
| [currency](plugins/currency) | Currency converter with the daily rates of central banks: `!fx 100 usd eur`. | api.frankfurter.dev |
| [github](plugins/github) | GitHub activity in your channels and `!gh owner/repo#12`. | api.github.com |
| [helpdesk](plugins/helpdesk) | A help queue for support channels: `!helpme`, and helpers take people in order with `!next`. | No |
| [topic](plugins/topic) | A channel topic made of parts, with undo: `!topic add Meeting on Friday`. | No |
| [wiki](plugins/wiki) | The start of a Wikipedia article: `!wiki Madrid`. | *.wikipedia.org |
| [wordgames](plugins/wordgames) | An anagram game with points: `!anagram`. | No |
| [xbnchelp](plugins/xbnchelp) | Answers questions about xBNC with a text of the xBNC wiki and its link: `!xbnc how do I update?`. | xbnc.org (optional) |

The 18 official plugins (trivia, polls, reminders, weather…) come with xBNC itself, in [x-bnc/xbnc](https://github.com/x-bnc/xbnc).

## Installing a plugin

Plugins are installed by a **superadministrator** and then each user turns them on for their networks in *Networks → the network → Modules*. Two ways:

**From the catalogue (one click, with updates).** From xBNC **1.1.5** on, this catalogue is turned on already: open *Plugins → Catalog* and install. A number next to *Plugins* in the menu tells you when there are new plugins or new versions.

With xBNC **1.1.4**, turn it on once: add this to `/etc/xbnc/xbnc.toml` and restart xBNC (`sudo systemctl restart xbnc`). The public key is in [catalog.pub](catalog.pub) and on the [catalogue page](https://x-bnc.github.io/xbnc-plugins/).

```toml
[catalog]
url = "https://x-bnc.github.io/xbnc-plugins/index.json"
public_key = "THE KEY IN catalog.pub"
```

Then the **Catalog** of the panel's *Plugins* page lists these plugins and installs them with one click. xBNC checks the catalogue's signature and each file's SHA-256 before installing it, and updates the installed plugins when there is a new version.

**By hand.** Download the `.wasm` from the [catalogue page](https://x-bnc.github.io/xbnc-plugins/) and install it in *Plugins → Install plugin*.

Plugins that go out to the internet only reach the sites they list; a superadministrator approves them the first time (*Plugins → Sites it may connect to*).

## Requirements

xBNC **1.1.4** or later. Each plugin runs in xBNC's sandbox: no access to files, the system or other networks, with limits on memory, time and messages.

## Building and testing

You need `clang` and `lld` (LLVM 15 or later), and `xbncd` (installed, or downloaded with `make tools`).

```sh
make tools        # downloads xbncd 1.1.4 for Linux into .tools/ and checks its SHA-256
make check        # builds every plugin into dist/ and checks it with xbncd
cd tests && cargo test   # runs every plugin inside xBNC 1.1.4's real sandbox
```

To try a plugin on your own xBNC while you write it, turn on *Plugins → Plugin development* and copy `dist/<id>.wasm` to `/var/lib/xbnc/plugins/dev/`: it is reloaded each time it changes.

Writing a plugin: [CONTRIBUTING.md](CONTRIBUTING.md) and the [plugin guide](https://xbnc.org/wiki/develop/#plugin-development).

## Publishing the catalogue (maintainers)

The catalogue is signed on the maintainer's computer; the key never goes to GitHub.

```sh
scripts/keygen.sh     # once: the key in ~/.config/xbnc-plugins/catalog.key, the public half in catalog.pub
scripts/publish.sh    # builds, checks, copies the new versions to docs/, writes and signs docs/index.json
git add docs catalog.pub && git commit -m "Publish the catalogue" && git push
```

GitHub Pages serves `docs/` (*Settings → Pages → Deploy from a branch → main, /docs*). A published version is never replaced: raise `version` in the plugin's `.json` to publish a change.

## Support the project

xBNC and these plugins are free software. If they are useful to you, a [donation with PayPal](https://www.paypal.com/donate/?hosted_button_id=F5QRSQMDFXL28) helps keep them going.

## License

[Apache-2.0](LICENSE). xBNC - https://xbnc.org
