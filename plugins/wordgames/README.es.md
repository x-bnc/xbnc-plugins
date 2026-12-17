# Anagramas

Un juego de anagramas para tus canales, con puntos: aparecen las letras de una palabra desordenadas y gana quien la escriba antes.

```
<bob> !anagrama
<y2k> Anagrama: T-E-C-O-H-E (6 letras, 60 segundos). ¡El primero en escribir la palabra gana!
<carol> techo?
<dave> cohete
<y2k> dave acierta: COHETE (9 s). Puntos: 3.
<bob> !anagrama top
<y2k> Mejores en #xbnc: 1. dave (3), 2. carol (2), 3. bob (1)
```

## Uso

| Comando | Qué hace |
| --- | --- |
| `!anagrama` | Empieza una ronda en el canal. Quien escriba antes la palabra gana un punto (da igual las mayúsculas y los acentos). También `!anagram`. |
| `!anagrama pista` | La primera letra. Una vez por ronda. |
| `!anagrama top` | Los 5 mejores del canal. |
| `!anagrama parar` | Termina la ronda y dice la palabra. Solo tú. |
| `/msg *wordgames top #canal` | Los 5 mejores de un canal, solo para ti. |
| `/msg *wordgames borrar #canal` | Borra los puntos de un canal. |

Si nadie acierta, al acabar el tiempo se dice la palabra. Solo hay una ronda a la vez en cada canal.

## Ajustes

| Ajuste | Por defecto | Qué hace |
| --- | --- | --- |
| Canales | vacío | Dónde se puede jugar, uno por línea. Vacío: en todos. |
| Segundos por ronda | 60 | De 20 a 300. |
| Comando adicional | vacío | Además de `!anagrama` y `!anagram`. |
| Idioma de las palabras y las respuestas | vacío | Vacío: tu idioma en xBNC. O `es` / `en`. |

## Límites

- Más de 100 palabras en español y otras tantas en inglés, de 4 a 10 letras. Las palabras en español se muestran sin tildes ni eñes.
- Los puntos se guardan por canal en el almacén del plugin, así que siguen ahí aunque xBNC se reinicie. Una ronda en marcha sí se pierde al reiniciar.
- No necesita internet.
