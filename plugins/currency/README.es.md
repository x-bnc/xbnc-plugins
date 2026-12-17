# Conversor de monedas

Convierte entre más de 200 monedas con los tipos de cambio diarios de los bancos centrales.

```
<bob> !fx 100 usd eur
<y2k> 100,00 USD = 87,39 EUR (1 USD = 0,8739 EUR, 17/12/2026)
<bob> !cambio 1.000,50 ars a usd
<y2k> 1.000,50 ARS = 0,68 USD (1 ARS = 0,00068 USD, 17/12/2026)
<bob> !fx 50€ a $
<y2k> 50,00 EUR = 57,22 USD (1 EUR = 1,1444 USD, 17/12/2026)
```

## Uso

| Comando | Qué hace |
| --- | --- |
| `!fx 100 usd eur` | Convierte 100 USD a EUR. También `!fx 100 usd a eur` (o `en`, `to`, `in`). |
| `!fx 50 € a $` | Con los símbolos `$ € £ ¥`, pegados o no a la cantidad (`50€`, `$20`). |
| `!fx usd` | 1 USD en tu **moneda por defecto**. |
| `!currency`, `!cambio` | Lo mismo que `!fx`. |
| `/msg *currency 100 usd eur` | Te responde solo a ti. |

Las monedas se escriben con su código de 3 letras: EUR, USD, GBP, MXN, ARS, COP, CLP, PEN… También valen `euros`, `dólares`, `libras` y `yenes`.

Las cantidades se escriben como en tu idioma: en español `1.000,50` es mil con cincuenta y `2.5` es dos y medio; en inglés, `1,000.50`.

## Ajustes

| Ajuste | Por defecto | Qué hace |
| --- | --- | --- |
| Moneda por defecto | EUR | La que se usa cuando solo escribes una moneda (`!fx usd`). |
| Responder en privados | activado | Desactivado: solo en canales. |
| Comando adicional | vacío | Además de `!fx`, `!currency` y `!cambio`. |
| Idioma de las respuestas | vacío | Vacío: tu idioma en xBNC. O `es` / `en`. |

## Límites

- Solo se conecta a `api.frankfurter.dev` ([Frankfurter](https://frankfurter.dev), gratuito y sin clave). Un superadministrador aprueba ese sitio la primera vez (*Plugins → Sitios a los que puede conectarse*).
- Son tipos de cambio de referencia que se publican **una vez al día**, no cotizaciones en tiempo real. Sirven para hacerse una idea, no para operar.
- Cada par de monedas se guarda una hora, así que un canal con mucha actividad solo lo consulta una vez. En los canales responde como mucho a una consulta nueva cada 3 segundos.
