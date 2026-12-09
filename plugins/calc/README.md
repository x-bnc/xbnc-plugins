# Calculator (calc)

Calculator and unit converter for your channels and private messages.

```
<bob> !calc 2*(3+4)^2
<y2k> 2*(3+4)^2 = 98
<bob> !calc 15% of 230
<y2k> 15% of 230 = 34.5
<bob> !calc 5 km in mi
<y2k> 5 km = 3.10685596119 mi
```

## Use

| Command | What it does |
| --- | --- |
| `!calc <expression>` | Calculates. Also `!calcula`. |
| `!calc <number> <unit> in <unit>` | Converts (also `to`, `en`, `a`). |
| `/msg *calc <expression>` | Answers only to you. |

- **Operators:** `+ - * /`, `^` or `**` (power), `mod`, `%` and parentheses. `200 + 10%` is 220, as on a calculator; `15% of 230` is 34.5.
- **Functions:** `sqrt abs round floor ceil min max pow ln log exp sin cos tan` (angles in radians); constants `pi` and `e`.
- **Units:** length (mm, cm, m, km, in, ft, yd, mi, nmi), mass (mg, g, kg, t, lb, oz), volume (ml, cl, l, gal, floz, m3), temperature (c, f, k), speed (kmh, mph, m/s, kn), data (b, kb, mb, gb, tb, kib, mib, gib, tib), time (ms, s, min, h, d, week, year) and area (m2, km2, ha, acre, ft2). English and Spanish names work too (`miles`, `millas`, `kilos`…).
- Answers in Spanish use a decimal comma, and `2,5` is read as 2.5 (except between function arguments: `max(1,5)` is 5).

## Settings

| Setting | Default | What it does |
| --- | --- | --- |
| Extra command | empty | Another command besides `!calc` and `!calcula`. |
| Answer in private messages | on | Off: only in channels. |
| Language of the answers | empty | Empty: your language in xBNC. Or `es` / `en`. |

It does not connect to the internet.
