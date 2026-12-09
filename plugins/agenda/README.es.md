# Agenda

Una agenda para cada canal, con avisos antes de cada evento.

```
<bob> !evento añadir 12/24 20:00 Cena de Navidad
<y2k> Guardado: «Cena de Navidad» el 12/24/2026 8:00 PM (Europe/Madrid), en 15 d 23 h.
<bob> !eventos
<y2k> 1) 12/24 8:00 PM (en 15 d 23 h) Cena de Navidad
  … una hora antes, en el canal:
<y2k> [Evento] Cena de Navidad empieza en 1 h (12/24 8:00 PM).
```

Con el ajuste «Día antes que el mes» activado, las fechas salen como `24/12/2026 20:00`.

## Uso

| Comando | Qué hace |
| --- | --- |
| `!evento añadir <fecha> <hora> <título>` | Añade un evento. También `!event add`. |
| `!eventos` | Los próximos eventos del canal. También `!events`, `!agenda`. |
| `!evento <n>` | Detalles del evento número n. |
| `!evento borrar <n>` | Lo borra: quien lo añadió, o tú. También `!event del`. |
| `/msg *agenda list` | Tus eventos de todos los canales. |
| `/msg *agenda #canal add …` / `#canal del 2` | Lo mismo desde un privado. |

- **Fechas:** `12/24`, `12/24/2026`, `2026-12-24`, `hoy`, `mañana` o un día de la semana (`viernes`); en inglés `today`, `tomorrow`, `friday`. Primero el mes por defecto (ajuste «Día antes que el mes» para 24/12); un primer número mayor que 12 es siempre el día.
- **Horas:** `20:00`, `8pm`, `8:30 pm`.
- Llega un aviso al canal en cada uno de los minutos de «Avisos» (60 y 10 por defecto) y cuando empieza; después el evento desaparece. Si xBNC estaba apagado cuando empezó, se borra sin avisar (pasados 15 minutos).

## Ajustes

| Ajuste | Por defecto | Qué hace |
| --- | --- | --- |
| Zona horaria | Europe/Madrid | Para las fechas que se escriben y las que se muestran: capitales europeas, Estados Unidos y Canadá (con horario de verano), Latinoamérica y Asia, `UTC` o una diferencia como `-3`. |
| Día antes que el mes (24/12) | desactivado | Desactivado: primero el mes (12/24) con reloj de 12 horas. |
| Avisos (minutos antes) | 60, 10 | Separados por comas, hasta 6 (hasta una semana). |
| Otras personas pueden añadir eventos | activado | Desactivado: solo tú (y `/msg *agenda`). |
| Canales | vacío | Uno por línea. Vacío: todos tus canales. |
| Máximo de eventos por canal | 30 | De 1 a 100. |
| Comando adicional | vacío | Además de `!event`, `!evento`, `!events`, `!eventos` y `!agenda`. |
| Idioma de las respuestas | vacío | Vacío: tu idioma en xBNC. O `es` / `en`. |

Eventos hasta un año vista. No se conecta a internet.
