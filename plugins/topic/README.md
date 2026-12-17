# Topic in parts

A channel topic made of parts: change one part (an event, a version, a notice) without retyping the whole topic, and undo the last change.

```
<y2k> !topic set Welcome to #xbnc
  * y2k changes topic to: Welcome to #xbnc
<y2k> !topic add Meeting on Friday at 20:00
  * y2k changes topic to: Welcome to #xbnc | Meeting on Friday at 20:00
<y2k> !topic add v1.1.7 is out
  * y2k changes topic to: Welcome to #xbnc | Meeting on Friday at 20:00 | v1.1.7 is out
<y2k> !topic del 1
  * y2k changes topic to: Welcome to #xbnc | v1.1.7 is out
<y2k> !topic undo
  * y2k changes topic to: Welcome to #xbnc | Meeting on Friday at 20:00 | v1.1.7 is out
```

## Usage

| Command | What it does |
| --- | --- |
| `!topic set text` | Changes the base of the topic. The parts stay. |
| `!topic add text` | Adds a part at the end (up to 6). |
| `!topic del 2` | Removes part 2. |
| `!topic clear` | Removes all the parts; the base stays. |
| `!topic undo` | Goes back to the topic before the last change (up to 10 changes back). |
| `!topic` | Shows the base and the numbered parts. |
| `/msg *topic #channel add text` | The same from outside the channel. |

`!tema` and the Spanish words work too: `poner`, `añadir`, `quitar`, `limpiar` and `deshacer`.

## Who can use it

- **You**, always.
- **Other people**, only if their `nick!user@host` matches a line of **Allowed masks**, for example `*!*@staff.example.org`. A nick alone is not enough, because anyone can take that nick.

The topic is changed with `TOPIC`, so you need to be able to change it in the channel (usually, being a channel operator). If you cannot, the server refuses it.

## Settings

| Setting | Default | What it does |
| --- | --- | --- |
| Channels | empty | Where it works, one per line. Empty: everywhere. |
| Allowed masks | empty | Other people who may use it. Empty: only you. |
| Separator | `\|` | Between the parts. |
| Longest topic | 300 | In bytes, from 80 to 390. A change that would go over it is not made. |
| Extra command | empty | Besides `!topic` and `!tema`. |
| Language of the answers | empty | Empty: your language in xBNC. Or `es` / `en`. |

## Limits

- The plugin only knows the topics it sets: undo does not go back past the first change made with the plugin.
- If someone changes the topic by hand, the next change made with the plugin puts its base and parts back.
- It needs no internet.
