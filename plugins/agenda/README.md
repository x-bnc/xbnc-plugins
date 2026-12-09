# Agenda

A calendar for each channel, with reminders before each event.

```
<bob> !event add 12/24 8pm Christmas dinner
<y2k> Saved: "Christmas dinner" on 12/24/2026 8:00 PM (Europe/Madrid), in 15 d 23 h.
<bob> !events
<y2k> 1) 12/24 8:00 PM (in 15 d 23 h) Christmas dinner
  … an hour before, in the channel:
<y2k> [Event] Christmas dinner starts in 1 h (12/24 8:00 PM).
```

## Use

| Command | What it does |
| --- | --- |
| `!event add <date> <time> <title>` | Adds an event. Also `!evento añadir`. |
| `!events` | The next events of the channel. Also `!eventos`, `!agenda`. |
| `!event <n>` | Details of event number n. |
| `!event del <n>` | Removes it: whoever added it, or you. Also `!evento borrar`. |
| `/msg *agenda list` | Your events in every channel. |
| `/msg *agenda #channel add …` / `#channel del 2` | The same from a private message. |

- **Dates:** `12/24`, `12/24/2026`, `2026-12-24`, `today`, `tomorrow` or a weekday (`friday`); in Spanish `hoy`, `mañana`, `viernes`. Month first by default (setting “Day before month” for 24/12); a first number above 12 is always the day.
- **Times:** `20:00`, `8pm`, `8:30 pm`.
- A reminder reaches the channel at each of the minutes set in “Reminders” (60 and 10 by default) and when it starts; then the event goes away. If xBNC was off when it started, it is removed without a message (after 15 minutes).

## Settings

| Setting | Default | What it does |
| --- | --- | --- |
| Time zone | Europe/Madrid | For the dates people write and the ones shown: European capitals, United States and Canada (with summer time), Latin America and Asia, `UTC` or a difference such as `-3`. |
| Day before month (24/12) | off | Off: month first (12/24) with a 12-hour clock. |
| Reminders (minutes before) | 60, 10 | Separated by commas, up to 6 (up to a week). |
| Other people can add events | on | Off: only you (and `/msg *agenda`). |
| Channels | empty | One per line. Empty: all your channels. |
| Most events per channel | 30 | 1 to 100. |
| Extra command | empty | Besides `!event`, `!evento`, `!events`, `!eventos` and `!agenda`. |
| Language of the answers | empty | Empty: your language in xBNC. Or `es` / `en`. |

Events up to a year ahead. It does not connect to the internet.
