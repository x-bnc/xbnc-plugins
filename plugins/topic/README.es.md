# Tema por partes

Un tema de canal hecho por partes: cambia una parte (un evento, una versión, un aviso) sin volver a escribir todo el tema, y deshaz el último cambio.

```
<y2k> !tema poner Bienvenidos a #xbnc
  * y2k cambia el tema a: Bienvenidos a #xbnc
<y2k> !tema añadir Reunión el viernes a las 20:00
  * y2k cambia el tema a: Bienvenidos a #xbnc | Reunión el viernes a las 20:00
<y2k> !tema añadir Ya salió la v1.1.7
  * y2k cambia el tema a: Bienvenidos a #xbnc | Reunión el viernes a las 20:00 | Ya salió la v1.1.7
<y2k> !tema quitar 1
  * y2k cambia el tema a: Bienvenidos a #xbnc | Ya salió la v1.1.7
<y2k> !tema deshacer
  * y2k cambia el tema a: Bienvenidos a #xbnc | Reunión el viernes a las 20:00 | Ya salió la v1.1.7
```

## Uso

| Comando | Qué hace |
| --- | --- |
| `!tema poner texto` | Cambia la base del tema. Las partes se quedan. |
| `!tema añadir texto` | Añade una parte al final (hasta 6). |
| `!tema quitar 2` | Quita la parte 2. |
| `!tema limpiar` | Quita todas las partes; se queda la base. |
| `!tema deshacer` | Vuelve al tema de antes del último cambio (hasta 10 cambios atrás). |
| `!tema` | Muestra la base y las partes numeradas. |
| `/msg *topic #canal añadir texto` | Lo mismo desde fuera del canal. |

También funcionan `!topic` y las palabras en inglés: `set`, `add`, `del`, `clear` y `undo`.

## Quién puede usarlo

- **Tú**, siempre.
- **Otras personas**, solo si su `nick!usuario@host` coincide con una línea de **Máscaras permitidas**, por ejemplo `*!*@staff.ejemplo.org`. Un nick solo no basta, porque cualquiera puede ponerse ese nick.

El tema se cambia con `TOPIC`, así que necesitas poder cambiarlo en el canal (normalmente, ser operador). Si no puedes, el servidor lo rechaza.

## Ajustes

| Ajuste | Por defecto | Qué hace |
| --- | --- | --- |
| Canales | vacío | Dónde funciona, uno por línea. Vacío: en todos. |
| Máscaras permitidas | vacío | Otras personas que pueden usarlo. Vacío: solo tú. |
| Separador | `\|` | Entre las partes. |
| Tema más largo | 300 | En bytes, de 80 a 390. Si un cambio lo pasaría, no se hace. |
| Comando adicional | vacío | Además de `!tema` y `!topic`. |
| Idioma de las respuestas | vacío | Vacío: tu idioma en xBNC. O `es` / `en`. |

## Límites

- El plugin solo conoce los temas que pone él: deshacer no vuelve más atrás del primer cambio hecho con el plugin.
- Si alguien cambia el tema a mano, el siguiente cambio con el plugin vuelve a poner su base y sus partes.
- No necesita internet.
