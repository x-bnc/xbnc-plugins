# Help queue (helpdesk)

A help queue for support channels: people join with `!helpme`, the channel operators are told, and helpers take them in order. *[Español](README.es.md)*

```
<bob> !helpme my bouncer does not connect
<y2k> bob, you are number 1 in the help queue. Someone will be with you soon. !cancel to leave it.
-y2k:@#xbnc- Help queue: bob is waiting (number 1): my bouncer does not connect
<ann> !next
<y2k> bob, ann is helping you now.
<ann> !done bob
<y2k> Done: bob.
```

## Use

| Command | Who | What it does |
| --- | --- | --- |
| `!helpme [reason]` | Anyone | Joins the queue. Also `!ayuda`, and the extra command of the settings. |
| `!queue` | Anyone | Shows who is waiting and for how long. Also `!cola`. |
| `!cancel` | Anyone | Leaves the queue. Also `!cancelar`. |
| `!next` | Helpers | Takes the first in line. Also `!siguiente`. |
| `!take nick` | Helpers | Takes someone in particular. Also `!atender`. |
| `!done nick` | Helpers | Finished with that person. Also `!hecho`. |
| `/msg *helpdesk` | You | Shows every queue. `clear #channel` (or `vaciar`) empties one. |

- **Helpers** are you and the full masks in the settings, such as `*!*@staff.example.org`. A nick alone is not enough, because anyone can take a nick.
- Whoever leaves the channel, is kicked or quits leaves the queue, and nick changes are followed.
- Someone already waiting who asks again is answered at most once a minute, so the channel is not flooded.
- Reasons are kept without colours or control characters, up to 150 bytes.
- Each channel has its own queue, kept in the plugin's store: it survives restarts.

## Settings

| Setting | Default | What it does |
| --- | --- | --- |
| Support channels | empty | Where the queue works, one per line. It does nothing until you list some. |
| Helpers | empty | Full masks, one per line. You are always a helper. |
| How to tell the helpers | `ops` | `ops`: a notice to the channel operators (`@#channel`). `channel`: a message in the channel. `none`: nothing. |
| Give voice while being helped | off | `+v` with `!next` and `!take`, `-v` with `!done` (you need to be a channel operator). |
| People in the queue at most | 20 | Per channel (up to 30). |
| Leave the queue after (minutes) | 60 | Whoever waits longer leaves the queue. 0: never. |
| Remind the helpers every (minutes) | 10 | While people wait, the queue is shown again to the helpers. 0: never. |
| Extra command | empty | Another command to join the queue, such as `!support`. |
| Language of the answers | empty | Empty: your language in xBNC. Or `es` / `en`. |

Permissions: send messages, IRC commands (`MODE +v`/`-v`), timer and presence (who leaves, quits or changes nick). It does not connect to the internet.
