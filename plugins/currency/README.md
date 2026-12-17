# Currency converter

Converts between more than 200 currencies with the daily rates of central banks.

```
<bob> !fx 100 usd eur
<y2k> 100.00 USD = 87.39 EUR (1 USD = 0.8739 EUR, 2026-12-17)
<bob> !fx 2,500 gbp to usd
<y2k> 2,500.00 GBP = 3,342.50 USD (1 GBP = 1.337 USD, 2026-12-17)
<bob> !fx 50€ to $
<y2k> 50.00 EUR = 57.22 USD (1 EUR = 1.1444 USD, 2026-12-17)
```

## Usage

| Command | What it does |
| --- | --- |
| `!fx 100 usd eur` | Converts 100 USD into EUR. Also `!fx 100 usd to eur` (or `in`). |
| `!fx 50 € to $` | With the symbols `$ € £ ¥`, next to the amount or not (`50€`, `$20`). |
| `!fx usd` | 1 USD in your **default currency**. |
| `!currency`, `!cambio` | The same as `!fx`. |
| `/msg *currency 100 usd eur` | Answers only to you. |

Currencies are written with their 3-letter code: EUR, USD, GBP, JPY, CAD, AUD, MXN… `euros`, `dollars`, `pounds` and `yen` work too.

Amounts are written as in your language: in English `1,000.50` is a thousand and a half; in Spanish, `1.000,50`.

## Settings

| Setting | Default | What it does |
| --- | --- | --- |
| Default currency | EUR | The one used when you write only one currency (`!fx usd`). |
| Answer in private messages | on | Off: only in channels. |
| Extra command | empty | Besides `!fx`, `!currency` and `!cambio`. |
| Language of the answers | empty | Empty: your language in xBNC. Or `es` / `en`. |

## Limits

- It only connects to `api.frankfurter.dev` ([Frankfurter](https://frankfurter.dev), free and with no key). A superadministrator approves that site the first time (*Plugins → Sites it may connect to*).
- These are reference rates published **once a day**, not live quotes. They give you an idea; do not trade with them.
- Each pair is kept for an hour, so a busy channel asks for it only once. In channels it answers at most one new question every 3 seconds.
