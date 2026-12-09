# Calculadora (calc)

Calculadora y conversor de unidades para tus canales y privados.

```
<bob> !calc 2*(3+4)^2
<y2k> 2*(3+4)^2 = 98
<bob> !calc 15% de 230
<y2k> 15% de 230 = 34,5
<bob> !calc 5 km en mi
<y2k> 5 km = 3,10685596119 mi
```

## Uso

| Comando | Qué hace |
| --- | --- |
| `!calc <expresión>` | Calcula. También `!calcula`. |
| `!calc <número> <unidad> en <unidad>` | Convierte (también `a`, `in`, `to`). |
| `/msg *calc <expresión>` | Te responde solo a ti. |

- **Operadores:** `+ - * /`, `^` o `**` (potencia), `mod`, `%` y paréntesis. `200 + 10%` es 220, como en una calculadora; `15% de 230` es 34,5.
- **Funciones:** `sqrt abs round floor ceil min max pow ln log exp sin cos tan` (ángulos en radianes); constantes `pi` y `e`.
- **Unidades:** longitud (mm, cm, m, km, in, ft, yd, mi, nmi), peso (mg, g, kg, t, lb, oz), volumen (ml, cl, l, gal, floz, m3), temperatura (c, f, k), velocidad (kmh, mph, m/s, kn), datos (b, kb, mb, gb, tb, kib, mib, gib, tib), tiempo (ms, s, min, h, d, semana, año) y superficie (m2, km2, ha, acre, ft2). También valen los nombres en español e inglés (`millas`, `kilos`, `litros`…).
- En español responde con coma decimal, y `2,5` se lee como 2.5 (salvo entre los argumentos de una función: `max(1,5)` es 5).

## Ajustes

| Ajuste | Por defecto | Qué hace |
| --- | --- | --- |
| Comando adicional | vacío | Otro comando además de `!calc` y `!calcula`. |
| Responder en privados | activado | Desactivado: solo en canales. |
| Idioma de las respuestas | vacío | Vacío: tu idioma en xBNC. O `es` / `en`. |

No se conecta a internet.
