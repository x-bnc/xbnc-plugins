# xBNC help

Answers questions about xBNC in your channels with a short text of the [xBNC wiki](https://xbnc.org/wiki/) and the link to the place where it is explained. *[Español](README.es.md)*

```
<bob> !xbnc I forgot my password
<y2k> Forgot your password: The administrator sets a mail server (Settings → E-mail (SMTP)) and the public address of the panel (public_url). — https://xbnc.org/wiki/use/#guides-9
<bob> !xbnc ¿funciona con docker?
<y2k> Docker: Abre https://bnc.ejemplo.org:8443/, escribe el código y crea tu cuenta. La terminal: docker compose exec xbnc xbncd user add admin --admin. Los datos viven en el volumen xbnc-data. — https://xbnc.org/wiki/es/#install-11
```

The title of the answer is in bold.

It never makes anything up: when no part of the wiki matches the question well enough, it says so and gives the link to the wiki.

## Usage

| Command | What it does |
| --- | --- |
| `!xbnc question` | Answers in the channel, in the language of the question (English or Spanish). |
| `/msg *xbnchelp question` | Answers only to you. |
| `/msg *xbnchelp version` | The version of the wiki it uses, and whether it is the copy it brings or a downloaded one. |

## Settings

| Setting | Default | What it does |
| --- | --- | --- |
| Channels | empty | Where `!xbnc` works, one per line. Empty: every channel. |
| Answer in private messages | on | Off: only in channels. |
| Answer questions about xBNC without !xbnc | off | A message in a channel that mentions xBNC and ends with a question mark is answered when the wiki has a clear answer, at most once a minute. |
| Keep up to date with the wiki | on | Once a day it downloads the current index of the wiki from xbnc.org. Off: it only uses the copy it brings. |
| Extra command | empty | Besides `!xbnc`. |
| Language of the answers | empty | Empty: the language of the question. Or `es` / `en`. |

## How it works

- The wiki's generator writes an index of every section, subsection, common problem and question of the intro page (`wiki/help-en.txt` and `wiki/help-es.txt` on xbnc.org). The plugin brings a copy, so it answers from the first moment, without internet.
- With *Keep up to date with the wiki*, the first question after starting and then once a day it downloads the current index from xbnc.org. It is checked before it is used: a damaged file is ignored and the copy in use stays. When the wiki changes, the answers change without a new version of the plugin.
- The search compares the words of the question with the titles and texts of the wiki, without accents or capitals, and also finds other forms of a word (*actualizo* finds *actualizar*, *logs* finds *log*). Rare words weigh more; the common problems come first when the question says something fails.

## Limits

- It only connects to `xbnc.org`, and only if *Keep up to date with the wiki* is on. A superadministrator approves the site the first time (*Plugins → Sites it may connect to*); until then it uses the copy it brings.
- English and Spanish, the languages of the wiki.
- In channels it answers at most one question every 5 seconds.
- The text, the title and the link fit in one IRC line: long texts are cut at a word, and the link always goes with the text.

## Updating the copy it brings

```sh
scripts/xbnchelp-data.py            # downloads https://xbnc.org/wiki/help-{en,es}.txt
scripts/xbnchelp-data.py SITE       # or takes them from a built copy of the website
```

It writes `plugins/xbnchelp/help_data.h` (the index already split, so the plugin spends no time on it) and keeps the files in `plugins/xbnchelp/wiki/`. Then raise the plugin's version.
