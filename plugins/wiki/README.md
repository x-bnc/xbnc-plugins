# Wikipedia

The start of a Wikipedia article in your channels.

```
<bob> !wiki Madrid
<y2k> Madrid: Madrid is the capital and largest city of Spain. The city has almost 3.5 million inhabitants and a metropolitan area population of approximately 7 million. — https://en.wikipedia.org/wiki/Madrid
<bob> !wiki es:Rust lenguaje de programación
<y2k> Rust (lenguaje de programación): Rust es un lenguaje de programación compilado, de propósito general y multiparadigma… — https://es.wikipedia.org/wiki/Rust_(lenguaje_de_programaci%C3%B3n)
```

## Usage

| Command | What it does |
| --- | --- |
| `!wiki words` | Searches Wikipedia and answers with the first sentences of the best match and its link. Also `!wp`. |
| `!wiki es:words` | Searches the Wikipedia of another language this time only: `en`, `es`, `pt`, `fr`, `de`, `it`, `ca`, `eu`, `gl`… |
| `/msg *wiki words` | Answers only to you. |

## Settings

| Setting | Default | What it does |
| --- | --- | --- |
| Wikipedia language | empty | The code of the Wikipedia to search (`en`, `es`, `de`…). Empty: the language of the answers. |
| Answer in private messages | on | Off: only in channels. |
| Extra command | empty | Besides `!wiki` and `!wp`. |
| Language of the answers | empty | Empty: your language in xBNC. Or `es` / `en`. |

## Limits

- It only connects to the Wikipedias (`*.wikipedia.org`). A superadministrator approves those sites the first time (*Plugins → Sites it may connect to*).
- One request per question. In channels it answers at most one question every 5 seconds.
- It shows the start of the article, cut at a word, so the title, the text and the link fit in one IRC line.
- Wikipedia's text is published under [CC BY-SA](https://creativecommons.org/licenses/by-sa/4.0/); the link to the article always goes with the text.
